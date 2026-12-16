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
