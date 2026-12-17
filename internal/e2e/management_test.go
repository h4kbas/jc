package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestManagementRemote runs the remote JMX connector in-process (the JVM
// reference requires an RMI registry, so this is a native-only API test).
func TestManagementRemote(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "RemoteProbe.java")
	if err := os.WriteFile(src, []byte(`import javax.management.*;
import javax.management.remote.*;
import java.util.*;

public class RemoteProbe {
  public interface ThingMBean { String getName(); }
  public static class Thing implements ThingMBean { public String getName() { return "native"; } }
  public static void main(String[] a) throws Exception {
    MBeanServer mbs = MBeanServerFactory.newMBeanServer("R");
    ObjectName n = new ObjectName("R:type=Thing");
    mbs.registerMBean(new StandardMBean(new Thing(), ThingMBean.class), n);
    JMXServiceURL url = new JMXServiceURL("service:jmx:rmi:///jndi/rmi://localhost:20222/jmxrmi");
    Map<String,String> env = new HashMap<String,String>(); env.put("k", "v");
    JMXConnectorServer cs = JMXConnectorServerFactory.newJMXConnectorServer(url, env, mbs);
    System.out.println("cs0=" + cs.isActive());
    cs.start();
    System.out.println("cs1=" + cs.isActive() + ":" + cs.getAddress().equals(url) + ":" + cs.getConnectionIds().length + ":" + cs.getAttributes().get("k"));
    JMXConnector c = JMXConnectorFactory.newJMXConnector(url, null);
    final List<String> ev = new ArrayList<String>();
    c.addConnectionNotificationListener(new NotificationListener() {
      public void handleNotification(Notification x, Object h) { ev.add(x.getType()); }
    }, null, null);
    c.connect();
    System.out.println("conn=" + c.getMBeanServerConnection().getAttribute(n, "Name") + ":" + c.getConnectionId().length());
    JMXConnector c2 = cs.toJMXConnector(null);
    System.out.println("to=" + c2.getMBeanServerConnection().getAttribute(n, "Name"));
    c.close();
    try { c.getMBeanServerConnection(); System.out.println("closed=no"); }
    catch (java.io.IOException e) { System.out.println("closed=yes"); }
    System.out.println("events=" + ev);
    cs.stop();
    System.out.println("cs2=" + cs.isActive());
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "remote")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	want := "cs0=false\ncs1=true:true:1:v\nconn=native:" +
		"1\nto=native\nclosed=yes\nevents=[jmx.remote.connection.opened, jmx.remote.connection.closed]\ncs2=false\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s", want, got.out)
	}
}

// TestManagementAgent compiles a class against the JDK's internal agent
// package (using --add-exports), then compiles the resulting class file with
// jc and checks the native jdk.management.agent implementation.
func TestManagementAgent(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "AgentProbe.java")
	if err := os.WriteFile(src, []byte(`import jdk.internal.agent.Agent;
import jdk.internal.agent.ConnectorAddressLink;
import jdk.internal.agent.AgentConfigurationError;
import sun.management.jmxremote.ConnectorBootstrap;
import javax.management.remote.JMXConnectorServer;
import java.util.*;
public class AgentProbe {
  public static void main(String[] a) throws Exception {
    System.setProperty("com.sun.management.jmxremote.port", "20223");
    Agent.startAgent();
    String addr = ConnectorAddressLink.importFrom(0);
    System.out.println("addr=" + (addr != null && addr.contains(":20223/")));
    Map<String,String> m = new HashMap<String,String>(); m.put("x", "y");
    ConnectorAddressLink.exportRemote(m);
    System.out.println("remote=" + ConnectorAddressLink.importRemoteFrom(0).get("x"));
    AgentConfigurationError err = new AgentConfigurationError("BAD", new String[]{"a", "b"});
    System.out.println("err=" + err.getError() + ":" + err.getParams().length + ":" + err.getMessage());
    JMXConnectorServer local = ConnectorBootstrap.startLocalConnectorServer();
    System.out.println("local=" + local.isActive() + ":" + (ConnectorAddressLink.importFrom(0) != null));
    Agent.error("ignored");
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac := run(t, tmp, "javac",
		"--add-exports", "jdk.management.agent/jdk.internal.agent=ALL-UNNAMED",
		"--add-exports", "jdk.management.agent/sun.management.jmxremote=ALL-UNNAMED",
		"-d", classes, src)
	if javac.code != 0 {
		t.Skipf("javac cannot access jdk.management.agent internals: %s", javac.err)
	}
	bin := filepath.Join(tmp, "agent")
	run(t, "", jc, "build", "-cp", classes, "-main", "AgentProbe", "-o", bin, filepath.Join(classes, "AgentProbe.class"))
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	want := "addr=true\nremote=y\nerr=BAD:2:BAD\nlocal=true:true\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s", want, got.out)
	}
	if strings.Contains(got.err, "ignored") {
		t.Fatalf("Agent.error should not print: %s", got.err)
	}
}

// TestManagementHooks checks the platform MXBean monitoring hooks:
// MemoryNotificationInfo/CompositeData conversion, memory and GC
// notification emitters, platform MBeanServer listener delivery, and the
// consolidated ThreadInfo/LockInfo metadata paths.
func TestManagementHooks(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "HooksProbe.java")
	if err := os.WriteFile(src, []byte(`import java.lang.management.*;
import javax.management.*;
import javax.management.openmbean.*;
import com.sun.management.GcInfo;
import java.util.*;

public class HooksProbe {
  public static void main(String[] a) throws Exception {
    System.out.println("consts=" + MemoryNotificationInfo.MEMORY_THRESHOLD_EXCEEDED + ":"
        + MemoryNotificationInfo.MEMORY_COLLECTION_THRESHOLD_EXCEEDED);
    MemoryNotificationInfo mni = new MemoryNotificationInfo("pool", new MemoryUsage(1, 2, 3, 4), 7);
    System.out.println("mni=" + mni.getPoolName() + ":" + mni.getUsage() + ":" + mni.getCount());

    CompositeType usageType = new CompositeType("MemoryUsage", "MemoryUsage",
        new String[]{"init", "used", "committed", "max"}, new String[]{"init", "used", "committed", "max"},
        new OpenType[]{SimpleType.LONG, SimpleType.LONG, SimpleType.LONG, SimpleType.LONG});
    CompositeData usageCd = new CompositeDataSupport(usageType,
        new String[]{"init", "used", "committed", "max"}, new Object[]{1L, 2L, 3L, 4L});
    System.out.println("muFrom=" + MemoryUsage.from(usageCd) + ":" + usageType.getTypeName()
        + ":" + usageType.containsKey("used") + ":" + usageType.keySet().size()
        + ":" + SimpleType.LONG.isValue(Long.valueOf(1)) + ":" + SimpleType.STRING.isValue("x"));

    CompositeType mniType = new CompositeType("MemoryNotificationInfo", "MemoryNotificationInfo",
        new String[]{"poolName", "usage", "count"}, new String[]{"poolName", "usage", "count"},
        new OpenType[]{SimpleType.STRING, usageType, SimpleType.LONG});
    CompositeData mniCd = new CompositeDataSupport(mniType,
        new String[]{"poolName", "usage", "count"}, new Object[]{"p", usageCd, 9L});
    MemoryNotificationInfo fromCd = MemoryNotificationInfo.from(mniCd);
    System.out.println("mniFrom=" + fromCd.getPoolName() + ":" + fromCd.getUsage().getUsed() + ":" + fromCd.getCount()
        + ":" + mniCd.containsKey("count") + ":" + mniCd.containsValue("p") + ":" + mniCd.values().size()
        + ":" + mniCd.getAll(new String[]{"count"}).length);

    NotificationEmitter mem = (NotificationEmitter) ManagementFactory.getMemoryMXBean();
    NotificationEmitter gc = (NotificationEmitter) ManagementFactory.getGarbageCollectorMXBeans().get(0);
    System.out.println("emitters=" + (mem != null) + ":" + (gc != null)
        + ":" + mem.getNotificationInfo().length + ":" + mem.getNotificationInfo()[0].getNotifTypes().length
        + ":" + gc.getNotificationInfo().length + ":" + gc.getNotificationInfo()[0].getNotifTypes()[0]);
    final List<String> memEv = new ArrayList<String>();
    mem.addNotificationListener(new NotificationListener() {
      public void handleNotification(Notification n, Object h) {
        try {
          MemoryNotificationInfo info = MemoryNotificationInfo.from((CompositeData) n.getUserData());
          memEv.add(n.getType() + ":" + info.getPoolName() + ":" + (info.getCount() > 0)
              + ":" + (info.getUsage().getUsed() >= 0) + ":" + (n.getSource() instanceof ObjectName));
        } catch (Throwable t) { memEv.add("ERR:" + t); }
      }
    }, null, null);
    MemoryPoolMXBean pool = ManagementFactory.getMemoryPoolMXBeans().get(0);
    pool.setUsageThreshold(1);
    pool.setCollectionUsageThreshold(1);
    System.gc();
    System.out.println("memEv=" + memEv.contains("java.management.memory.threshold.exceeded:"
        + pool.getName() + ":true:true:true") + ":" + memEv.contains("java.management.memory.collection.threshold.exceeded:"
        + pool.getName() + ":true:true:true") + ":" + (pool.getUsageThresholdCount() > 0)
        + ":" + (pool.getCollectionUsageThresholdCount() > 0));

    final List<String> gcEv = new ArrayList<String>();
    gc.addNotificationListener(new NotificationListener() {
      public void handleNotification(Notification n, Object h) {
        try {
          GcInfo gi = (GcInfo) n.getUserData();
          GcInfo from = GcInfo.from((CompositeData) n.getUserData());
          gcEv.add(n.getType() + ":" + (gi.getId() > 0) + ":" + (from.getDuration() >= 0)
              + ":" + (gi.getMemoryUsageBeforeGc().size() > 0) + ":" + gi.getCompositeType().getTypeName());
        } catch (Throwable t) { gcEv.add("ERR:" + t); }
      }
    }, null, null);
    System.gc();
    com.sun.management.GarbageCollectorMXBean gcx = (com.sun.management.GarbageCollectorMXBean) ManagementFactory.getGarbageCollectorMXBeans().get(0);
    System.out.println("gcEv=" + (gcEv.size() > 0) + ":" + (gcx.getLastGcInfo() != null)
        + ":" + (gcx.getLastGcInfo() != null && gcx.getLastGcInfo().getEndTime() >= gcx.getLastGcInfo().getStartTime()));

    MBeanServer p = ManagementFactory.getPlatformMBeanServer();
    ObjectName mon = new ObjectName(ManagementFactory.MEMORY_MXBEAN_NAME);
    final List<String> serverEv = new ArrayList<String>();
    p.addNotificationListener(mon, new NotificationListener() {
      public void handleNotification(Notification n, Object h) { serverEv.add(n.getType()); }
    }, null, null);
    pool.setUsageThreshold(2);
    System.gc();
    System.out.println("platform=" + p.isRegistered(mon) + ":" + p.getMBeanInfo(mon).getNotifications().length
        + ":" + ManagementFactory.getMemoryMXBean().getObjectName().equals(mon)
        + ":" + serverEv.contains("java.management.memory.threshold.exceeded"));

    ThreadMXBean tm = ManagementFactory.getThreadMXBean();
    ThreadInfo ti0 = tm.getThreadInfo(Thread.currentThread().getId(), 0);
    ThreadInfo ti2 = tm.getThreadInfo(Thread.currentThread().getId(), 2);
    System.out.println("tiDepth=" + (ti0.getStackTrace().length == 0) + ":" + (ti2.getStackTrace().length <= 2)
        + ":" + (ti0.getThreadId() == Thread.currentThread().getId()));
    LockInfo li = new LockInfo("A", 5);
    LockInfo lf = LockInfo.from(new CompositeDataSupport(
        new CompositeType("LockInfo", "LockInfo", new String[]{"className", "identityHashCode"},
            new String[]{"className", "identityHashCode"}, new OpenType[]{SimpleType.STRING, SimpleType.INTEGER}),
        new String[]{"className", "identityHashCode"}, new Object[]{"java.lang.Object", 123}));
    System.out.println("lock=" + li + ":" + lf.getClassName() + ":" + lf.getIdentityHashCode());
    System.out.println("done");
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	bin := filepath.Join(tmp, "hooks")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	want := "consts=java.management.memory.threshold.exceeded:java.management.memory.collection.threshold.exceeded\n" +
		"mni=pool:init = 1(0K) used = 2(0K) committed = 3(0K) max = 4(0K):7\n" +
		"muFrom=init = 1(0K) used = 2(0K) committed = 3(0K) max = 4(0K):MemoryUsage:true:4:true:true\n" +
		"mniFrom=p:2:9:true:true:3:1\n" +
		"emitters=true:true:1:2:1:com.sun.management.gc.notification\n" +
		"memEv=true:true:true:true\n" +
		"gcEv=true:true:true\n" +
		"platform=true:1:true:true\n" +
		"tiDepth=true:true:true\n" +
		"lock=A@5:java.lang.Object:123\n" +
		"done\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s", want, got.out)
	}
}
