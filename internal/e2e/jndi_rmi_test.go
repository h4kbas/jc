package e2e

import (
	"net"
	"strconv"
	"testing"
)

// TestJndiNamesReferencesAndProviders differentially checks JNDI names,
// references, attributes and URL-provider contexts against HotSpot.
func TestJndiNamesReferencesAndProviders(t *testing.T) {
	need(t, "javac", "java", "clang")
	jc := buildJC(t)
	src := `import javax.naming.*;
import javax.naming.directory.*;
import javax.naming.spi.*;
import javax.naming.ldap.*;

public class Main {
  public static void main(String[] args) throws Exception {
    Reference r = new Reference("java.lang.String", "java.lang.String", "http://example/");
    System.out.println("ref3=" + r.getClassName() + "|" + r.getFactoryClassName() + "|" +
        r.getFactoryClassLocation() + "|" + r.size());
    System.out.println("ref3str=" + r.toString().replace("\n", "\\n"));

    Reference r2 = new Reference("C");
    r2.add(new StringRefAddr("k", "v"));
    System.out.println("ref2=" + r2.size() + ":" + r2.get("k") + ":" + r2.get(0).getType());

    Rdn rdn = new Rdn("uid=7+cn=foo");
    System.out.println("rdn=" + rdn.getType() + "|" + rdn.getValue() + "|" + rdn.size() + "|" + rdn);
    Rdn esc = new Rdn("cn=foo\\+bar");
    System.out.println("rdnEsc=" + esc.getType() + "|" + esc.getValue() + "|" + esc.size() + "|" + esc);
    System.out.println("rdnEq=" + new Rdn("CN", "Foo").equals(new Rdn("cn", "foo")));

    LdapName ln = new LdapName("cn=foo,ou=bar,dc=example,dc=com");
    System.out.println("ln=" + ln + " size=" + ln.size() + " r0=" + ln.getRdn(0) + " r3=" + ln.getRdn(3));
    System.out.println("lnGet=" + ln.get(0) + "|" + ln.get(3) + " prefix=" + ln.getPrefix(2) +
        " suffix=" + ln.getSuffix(2));
    System.out.println("lnEq=" + ln.equals(new LdapName("CN=foo,OU=bar,DC=example,DC=com")));
    System.out.println("lnSw=" + new LdapName("cn=a,ou=b,dc=c").startsWith(new LdapName("dc=c")) +
        " ew=" + new LdapName("cn=a,ou=b,dc=c").endsWith(new LdapName("cn=a")));

    BasicAttribute attr = new BasicAttribute("cn");
    attr.add("a");
    attr.add("b");
    System.out.println("attr=" + attr);
    BasicAttributes attrs = new BasicAttributes();
    attrs.put(attr);
    System.out.println("attrs=" + attrs + " size=" + attrs.size() + " id=" + attrs.get("cn").getID());
    BasicAttributes ci = new BasicAttributes(true);
    ci.put("CN", "x");
    System.out.println("ci=" + ci.get("cn").getID() + ":" + ci.isCaseIgnored());

    System.out.println("ncp=" + new NameClassPair("nm", "java.lang.String"));
    System.out.println("binding=" + new Binding("nm", "obj"));
    System.out.println("bindingRel=" + new Binding("nm", "C", "obj", false));
    System.out.println("sr=" + new SearchResult("nm", "obj", attrs));

    for (String scheme : new String[] {"dns", "ldap", "rmi"}) {
      Context c = (Context) NamingManager.getURLContext(scheme, new java.util.Hashtable<String, Object>());
      System.out.println("ctx=" + scheme + ":" + (c != null) + ":" + (c == null ? "null" : c.getNameInNamespace()));
      if (c != null) c.close();
    }
  }
}`
	buildAndCompare(t, jc, nil, "", "Main", t.TempDir(), src, nil, nil, "")
}

func freeTCPPort(t *testing.T) string {
	t.Helper()
	l, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Skipf("cannot reserve local port: %v", err)
	}
	port := l.Addr().(*net.TCPAddr).Port
	if err := l.Close(); err != nil {
		t.Fatal(err)
	}
	return strconv.Itoa(port)
}

// TestJndiRmiProviderAndTransport differentially checks the RMI registry,
// remote proxy dispatch, JNDI RMI provider, distributed-GC types,
// MarshalledObject and RMIClassLoader against HotSpot.
func TestJndiRmiProviderAndTransport(t *testing.T) {
	need(t, "javac", "java", "clang")
	jc := buildJC(t)
	src := `import java.rmi.*;
import java.rmi.registry.*;
import java.rmi.server.*;
import java.rmi.dgc.*;
import java.rmi.MarshalledObject;
import javax.naming.*;
import java.util.*;

public class Main {
  public interface Echo extends Remote {
    String echo(String s) throws RemoteException;
    int add(int a, int b) throws RemoteException;
  }
  public static class EchoImpl extends UnicastRemoteObject implements Echo {
    public EchoImpl() throws RemoteException { super(); }
    public String echo(String s) { return "echo:" + s; }
    public int add(int a, int b) { return a + b; }
  }
  public static void main(String[] args) throws Exception {
    int port = Integer.parseInt(args[0]);
    Registry reg = LocateRegistry.createRegistry(port);
    EchoImpl impl = new EchoImpl();
    reg.rebind("echo", impl);
    String[] list = reg.list();
    System.out.println("list=" + list.length + ":" + list[0]);
    Echo stub = (Echo) reg.lookup("echo");
    System.out.println("stub=" + stub.echo("hi") + ":" + stub.add(2, 3));

    Hashtable<String, Object> env = new Hashtable<>();
    env.put(Context.INITIAL_CONTEXT_FACTORY, "com.sun.jndi.rmi.registry.RegistryContextFactory");
    env.put(Context.PROVIDER_URL, "rmi://127.0.0.1:" + port);
    Context ctx = new InitialContext(env);
    System.out.println("jndiLookup=" + ((Echo) ctx.lookup("echo")).echo("jndi"));
    ctx.rebind("alias", impl);
    System.out.println("jndiAlias=" + ((Echo) ctx.lookup("alias")).add(4, 5));
    ctx.unbind("alias");
    System.out.println("listAfterAlias=" + reg.list().length);

    MarshalledObject<String> mo = new MarshalledObject<>("payload");
    MarshalledObject<String> mo2 = new MarshalledObject<>("payload");
    System.out.println("mo=" + mo.get() + ":" + mo.equals(mo2) + ":" + (mo.hashCode() == mo2.hashCode()));
    VMID vmid = new VMID();
    Lease lease = new Lease(vmid, 60000);
    System.out.println("lease=" + (lease.getValue() == 60000) + ":" + (lease.getVMID() != null));
    System.out.println("load=" + RMIClassLoader.loadClass("java.lang.String").getName());

    reg.unbind("echo");
    System.out.println("listAfter=" + reg.list().length);
    System.exit(0);
  }
}`
	port := freeTCPPort(t)
	buildAndCompare(t, jc, nil, "", "Main", t.TempDir(), src, []string{port}, []string{port}, "")
}
