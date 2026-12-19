package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestManagementRemote runs the remote JMX connector over the native RMI
// transport (the JVM reference requires an external RMI registry, so this is
// a native-only API test).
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

// TestManagementRmiMBean exercises a remote MBean query and notification
// end-to-end over the native RMI transport.
func TestManagementRmiMBean(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "RemoteMBeanProbe.java")
	if err := os.WriteFile(src, []byte(`import javax.management.*;
import javax.management.remote.*;
import java.util.*;

public class RemoteMBeanProbe {
  public interface ThingMBean { String getName(); int ping(); }
  public static class Thing extends NotificationBroadcasterSupport implements ThingMBean {
    private long seq = 0;
    public String getName() { return "remote"; }
    public int ping() { return 7; }
    public void fire() { sendNotification(new Notification("test.event", this, ++seq, "hello")); }
  }
  public static void main(String[] a) throws Exception {
    int port = Integer.parseInt(a[0]);
    MBeanServer mbs = MBeanServerFactory.newMBeanServer("R");
    ObjectName n = new ObjectName("R:type=Thing");
    Thing impl = new Thing();
    mbs.registerMBean(impl, n);
    JMXServiceURL url = new JMXServiceURL("service:jmx:rmi:///jndi/rmi://127.0.0.1:" + port + "/jmxrmi");
    Map<String,Object> env = new HashMap<String,Object>();
    JMXConnectorServer cs = JMXConnectorServerFactory.newJMXConnectorServer(url, env, mbs);
    cs.start();
    JMXConnector c = JMXConnectorFactory.connect(url, env);
    MBeanServerConnection conn = c.getMBeanServerConnection();
    System.out.println("q=" + conn.queryNames(new ObjectName("R:*"), null).size());
    System.out.println("attr=" + conn.getAttribute(n, "Name"));
    System.out.println("inv=" + conn.invoke(n, "ping", new Object[0], new String[0]));
    final List<String> events = new ArrayList<String>();
    NotificationListener l = new NotificationListener() {
      public void handleNotification(Notification x, Object h) {
        events.add(x.getType() + ":" + x.getSequenceNumber() + ":" + x.getMessage() + ":" + x.getSource());
      }
    };
    conn.addNotificationListener(n, l, null, "hb");
    impl.fire();
    System.out.println("ev=" + events.size() + ":" + (events.size() > 0 && events.get(0).startsWith("test.event:1:hello:R:type=Thing")));
    conn.removeNotificationListener(n, l);
    impl.fire();
    System.out.println("ev2=" + events.size());
    c.close();
    cs.stop();
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	port := freeTCPPort(t)
	bin := filepath.Join(tmp, "rmimbean")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin, port)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	want := "q=1\nattr=remote\ninv=7\nev=1:true\nev2=1\n"
	if got.out != want {
		t.Fatalf("stdout mismatch\n--- want ---\n%s--- got ---\n%s", want, got.out)
	}
}

// TestManagementRmiProviders verifies JMXConnectorFactory and
// JMXConnectorServerFactory dispatch through protocol provider packages.
func TestManagementRmiProviders(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	pkg := filepath.Join(tmp, "src", "pkg", "rmi")
	if err := os.MkdirAll(pkg, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	client := `package pkg.rmi;
import javax.management.remote.*;
import java.util.*;
public class ClientProvider implements JMXConnectorProvider {
  public JMXConnector newJMXConnector(JMXServiceURL url, Map<String,?> env) throws java.io.IOException {
    System.out.println("clientProvider=yes");
    return new javax.management.remote.rmi.RMIConnector(url, env);
  }
}`
	server := `package pkg.rmi;
import javax.management.*;
import javax.management.remote.*;
import java.util.*;
public class ServerProvider implements JMXConnectorServerProvider {
  public JMXConnectorServer newJMXConnectorServer(JMXServiceURL url, Map<String,?> env, MBeanServer mbs) throws java.io.IOException {
    System.out.println("serverProvider=yes");
    return new javax.management.remote.rmi.RMIConnectorServer(url, env, mbs);
  }
}`
	main := `import javax.management.*;
import javax.management.remote.*;
import java.util.*;
public class Main {
  public static void main(String[] a) throws Exception {
    int port = Integer.parseInt(a[0]);
    MBeanServer mbs = MBeanServerFactory.newMBeanServer("R");
    JMXServiceURL url = new JMXServiceURL("service:jmx:rmi:///jndi/rmi://127.0.0.1:" + port + "/jmxrmi");
    Map<String,Object> env = new HashMap<String,Object>();
    env.put(JMXConnectorFactory.PROTOCOL_PROVIDER_PACKAGES, "pkg");
    JMXConnectorServer cs = JMXConnectorServerFactory.newJMXConnectorServer(url, env, mbs);
    cs.start();
    JMXConnector c = JMXConnectorFactory.connect(url, env);
    System.out.println("domains=" + c.getMBeanServerConnection().getDefaultDomain());
    c.close();
    cs.stop();
  }
}`
	for name, body := range map[string]string{
		filepath.Join(pkg, "ClientProvider.java"): client,
		filepath.Join(pkg, "ServerProvider.java"): server,
		filepath.Join(tmp, "Main.java"):           main,
	} {
		if err := os.WriteFile(name, []byte(body), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	javac := run(t, tmp, "javac", "-d", classes,
		filepath.Join(pkg, "ClientProvider.java"), filepath.Join(pkg, "ServerProvider.java"),
		filepath.Join(tmp, "Main.java"))
	if javac.code != 0 {
		t.Fatalf("javac failed: %s", javac.err)
	}
	bin := filepath.Join(tmp, "providers")
	run(t, "", jc, "build", "-cp", classes, "-main", "Main", "-o", bin, filepath.Join(classes, "Main.class"))
	port := freeTCPPort(t)
	got := run(t, "", bin, port)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	want := "serverProvider=yes\nclientProvider=yes\ndomains=R\n"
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

// TestManagementOpenDataDifferential compares Open MBean and management
// composite-data edge cases against the Java 21 reference implementation.
func TestManagementOpenDataDifferential(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(tmp, "OpenDataProbe.java")
	if err := os.WriteFile(src, []byte(`import javax.management.*;
import javax.management.openmbean.*;
import java.lang.management.*;
import java.util.*;

public class OpenDataProbe {
  interface R { void run() throws Exception; }
  static void ex(String label, R r) {
    try { r.run(); System.out.println(label + "=ok"); }
    catch (Throwable t) { System.out.println(label + "=" + t.getClass().getName()); }
  }
  public static void main(String[] args) throws Exception {
    CompositeType ct = new CompositeType("T", "D",
        new String[]{"a", "b"}, new String[]{"da", "db"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING});
    ex("cdsWrongType", () -> new CompositeDataSupport(ct,
        new String[]{"a", "b"}, new Object[]{Integer.valueOf(123), "x"}));
    ex("cdsMissing", () -> new CompositeDataSupport(ct,
        new String[]{"a"}, new Object[]{"x"}));
    ex("cdsNullMap", () -> new CompositeDataSupport(ct, (Map<String, Object>) null));
    Map<String, Object> bad = new HashMap<String, Object>();
    bad.put("a", Integer.valueOf(1)); bad.put("b", "y");
    ex("cdsMapWrongType", () -> new CompositeDataSupport(ct, bad));
    Map<String, Object> shortMap = new HashMap<String, Object>();
    shortMap.put("a", "x");
    ex("cdsMapMissing", () -> new CompositeDataSupport(ct, shortMap));
    CompositeDataSupport cd = new CompositeDataSupport(ct,
        new String[]{"b", "a"}, new Object[]{"y", "x"});
    ex("cdsGetMissing", () -> cd.get("c"));
    ex("cdsGetNull", () -> cd.get(null));
    ex("cdsGetEmpty", () -> cd.get(" "));
    ex("cdsGetAllMissing", () -> cd.getAll(new String[]{"a", "c"}));
    System.out.println("cdsGetTrim=" + cd.get(" a ") + ":" + cd.containsKey(null)
        + ":" + cd.values());

    CompositeType ordered = new CompositeType("T", "D",
        new String[]{"b", "a"}, new String[]{"db", "da"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING});
    CompositeType sorted = new CompositeType("T", "D",
        new String[]{"a", "b"}, new String[]{"da", "db"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING});
    System.out.println("ctOrder=" + ordered.keySet() + ":" + ordered.equals(sorted)
        + ":" + sorted.equals(ordered) + ":" + (ordered.hashCode() == sorted.hashCode()));
    System.out.println("ctMissing=" + ordered.containsKey(null) + ":"
        + ordered.getDescription(null) + ":" + ordered.getType("missing"));
    ex("ctNullName", () -> new CompositeType("T", "D",
        new String[]{"a", null}, new String[]{"da", "db"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING}));
    ex("ctEmptyName", () -> new CompositeType("T", "D",
        new String[]{"a", " "}, new String[]{"da", "db"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING}));
    ex("ctNullDesc", () -> new CompositeType("T", "D",
        new String[]{"a", "b"}, new String[]{"da", null},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING}));
    ex("ctEmptyDesc", () -> new CompositeType("T", "D",
        new String[]{"a", "b"}, new String[]{"da", ""},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING}));
    ex("ctNullType", () -> new CompositeType("T", "D",
        new String[]{"a", "b"}, new String[]{"da", "db"},
        new OpenType[]{SimpleType.STRING, null}));
    ex("ctUnequal", () -> new CompositeType("T", "D",
        new String[]{"a", "b"}, new String[]{"da"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING}));
    ex("ctNullArrays", () -> new CompositeType("T", "D", null, null, null));
    ex("ctNullTypeName", () -> new CompositeType(null, "D",
        new String[]{"a"}, new String[]{"da"}, new OpenType[]{SimpleType.STRING}));
    ex("ctNullTopDesc", () -> new CompositeType("T", null,
        new String[]{"a"}, new String[]{"da"}, new OpenType[]{SimpleType.STRING}));
    ex("ctDuplicate", () -> new CompositeType("T", "D",
        new String[]{"a", "a"}, new String[]{"da", "db"},
        new OpenType[]{SimpleType.STRING, SimpleType.STRING}));

    System.out.println("voidNull=" + SimpleType.VOID.isValue(null)
        + ":" + SimpleType.STRING.isValue(null));

    CompositeType stringUsage = new CompositeType("X", "X",
        new String[]{"init", "used", "committed", "max"},
        new String[]{"init", "used", "committed", "max"},
        new OpenType[]{SimpleType.STRING, SimpleType.LONG, SimpleType.LONG, SimpleType.LONG});
    CompositeData stringCd = new CompositeDataSupport(stringUsage,
        new String[]{"init", "used", "committed", "max"},
        new Object[]{"x", 2L, 3L, 4L});
    ex("muWrongType", () -> MemoryUsage.from(stringCd));
    CompositeType shortUsage = new CompositeType("Y", "Y",
        new String[]{"init", "used", "committed"},
        new String[]{"init", "used", "committed"},
        new OpenType[]{SimpleType.LONG, SimpleType.LONG, SimpleType.LONG});
    CompositeData shortCd = new CompositeDataSupport(shortUsage,
        new String[]{"init", "used", "committed"},
        new Object[]{1L, 2L, 3L});
    ex("muMissing", () -> MemoryUsage.from(shortCd));
    System.out.println("muNull=" + (MemoryUsage.from(null) == null));
    System.out.println("muNeg=" + new MemoryUsage(-1, 0, 0, -1));
    System.out.println("muNegMax=" + new MemoryUsage(0, 0, 0, -1));

    ex("lockNullCtor", () -> new LockInfo(null, 1));
    System.out.println("lockFromNull=" + (LockInfo.from(null) == null));
    CompositeType wrongLock = new CompositeType("Z", "Z",
        new String[]{"className", "identityHashCode"},
        new String[]{"className", "identityHashCode"},
        new OpenType[]{SimpleType.INTEGER, SimpleType.INTEGER});
    CompositeData wrongLockCd = new CompositeDataSupport(wrongLock,
        new String[]{"className", "identityHashCode"},
        new Object[]{Integer.valueOf(1), Integer.valueOf(2)});
    ex("lockFromWrongType", () -> LockInfo.from(wrongLockCd));
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	javac(t, "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "OpenDataProbe")
	if want.code != 0 {
		t.Fatalf("java reference failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "probe")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s", got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s", want.out, got.out)
	}
}
