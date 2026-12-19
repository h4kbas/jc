package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestProviderConfigurationHardening checks dynamic provider registration,
// ordering/removal, custom provider properties and provider-specific lookup
// errors against HotSpot.
func TestProviderConfigurationHardening(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "ProvConfig.java")
	code := `import java.security.*;
public class ProvConfig {
    static String err(Throwable t) { return t.getClass().getSimpleName(); }
    static String tryMD(String alg, String prov) {
        try { MessageDigest.getInstance(alg, prov); return "ok"; }
        catch (Throwable t) { return err(t); }
    }
    static String tryMD(String alg, Provider prov) {
        try { MessageDigest.getInstance(alg, prov); return "ok"; }
        catch (Throwable t) { return err(t); }
    }
    public static void main(String[] a) throws Exception {
        Provider custom = new Provider("MyProv", 1.0, "test provider") {};
        custom.put("MessageDigest.MYHASH", "com.example.MyHash");
        System.out.println("prop=" + custom.getProperty("MessageDigest.MYHASH"));
        Provider.Service svc = custom.getService("MessageDigest", "MYHASH");
        System.out.println("svc=" + svc.getClassName() + ":" + svc.getType() + ":" + svc.getAlgorithm());
        int p1 = Security.insertProviderAt(custom, 1);
        System.out.println("insert=" + p1 + " first=" + Security.getProviders()[0].getName()
            + " filter=" + Security.getProviders("MessageDigest.MYHASH")[0].getName()
            + " get=" + Security.getProvider("MyProv").getName());
        int p2 = Security.addProvider(custom);
        System.out.println("again=" + p2);
        Security.removeProvider("MyProv");
        Security.removeProvider("Nope");
        Provider[] none = Security.getProviders("MessageDigest.MYHASH");
        System.out.println("gone=" + (Security.getProvider("MyProv") == null)
            + " filterNull=" + (none == null)
            + " removeMissing=ok");
        int p3 = Security.addProvider(custom);
        int p4 = Security.insertProviderAt(custom, 99);
        Provider[] ps = Security.getProviders();
        System.out.println("add=" + p3 + ":" + p4 + " last=" + ps[ps.length - 1].getName());
        Security.removeProvider("MyProv");
        System.out.println("errs=" + tryMD("SHA-256", (String) null) + "|"
            + tryMD("SHA-256", "") + "|" + tryMD("SHA-256", "Nope") + "|"
            + tryMD("SHA-256", "SunJCE") + "|"
            + tryMD("SHA-256", Security.getProvider("SunJCE")));
        try { Security.getProviders(""); System.out.println("badfilter=none"); }
        catch (Throwable t) { System.out.println("badfilter=" + err(t)); }
        System.out.println("case=" + Security.getProvider("sunjce"));
    }
}
`
	writeFileT(t, src, code)
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "ProvConfig")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "prov")
	if r := run(t, "", jc, "build", "-release", "8", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("mismatch code got=%d want=%d\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			got.code, want.code, want.out, got.out, got.err)
	}
}

// TestSecurityManagerSandboxChecks verifies that runtime file, process,
// property, exit and class-loader operations consult the installed
// SecurityManager, matching HotSpot.
func TestSecurityManagerSandboxChecks(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Sandbox.java")
	code := `import java.io.*;
import java.net.*;
import java.security.*;
import java.util.*;
public class Sandbox {
    static class DenySM extends SecurityManager {
        public void checkPermission(Permission p) {
            if (p instanceof FilePermission) throw new SecurityException("file");
            if (p instanceof PropertyPermission && p.getName().equals("sandbox.prop"))
                throw new SecurityException("property");
            if (p instanceof RuntimePermission) {
                String n = p.getName();
                if (n.startsWith("exitVM.") || n.equals("createClassLoader"))
                    throw new SecurityException("runtime:" + n);
            }
        }
        public void checkPermission(Permission p, Object ctx) { checkPermission(p); }
    }
    static String prop() {
        try { System.getProperty("sandbox.prop"); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    static String setprop() {
        try { System.setProperty("sandbox.prop", "x"); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    static String read(String path) {
        try { new FileInputStream(path).close(); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    static String write(String path) {
        try { new FileOutputStream(path).close(); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    static String exec() {
        try { Runtime.getRuntime().exec(new String[]{"true"}); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    static String exit() {
        try { System.exit(0); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    static String loader() {
        try { new URLClassLoader(new URL[0], null).close(); return "ok"; }
        catch (Throwable t) { return t.getClass().getSimpleName(); }
    }
    public static void main(String[] a) throws Exception {
        System.setSecurityManager(new DenySM());
        System.out.println("prop=" + prop());
        System.out.println("setprop=" + setprop());
        System.out.println("read=" + read(a[0]));
        System.out.println("write=" + write(a[1]));
        System.out.println("exec=" + exec());
        System.out.println("exit=" + exit());
        System.out.println("loader=" + loader());
        System.setSecurityManager(null);
        System.out.println("cleared=" + (System.getSecurityManager() == null));
    }
}
`
	writeFileT(t, src, code)
	readPath := filepath.Join(tmp, "input.txt")
	writePath := filepath.Join(tmp, "output.txt")
	writeFileT(t, readPath, "data")
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-Djava.security.manager=allow", "-cp", classes, "Sandbox", readPath, writePath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "sandbox")
	if r := run(t, "", jc, "build", "-release", "8", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin, readPath, writePath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("mismatch code got=%d want=%d\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			got.code, want.code, want.out, got.out, got.err)
	}
	if strings.Contains(got.out, "=ok") {
		t.Fatalf("expected all sandbox operations denied:\n%s", got.out)
	}
}
