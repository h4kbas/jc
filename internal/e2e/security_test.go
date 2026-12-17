package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestLegacySecurityManager compares legacy SecurityManager installation and
// dispatch with HotSpot (with the JDK 21 allow flag).
func TestLegacySecurityManager(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "SM.java")
	if err := os.WriteFile(src, []byte(`import java.security.*;
public class SM {
    static class MySM extends SecurityManager {
        public void checkPermission(Permission p) {
            System.out.println("sm.check " + p.getClass().getSimpleName() + " " + p.getName());
            if (p instanceof RuntimePermission && p.getName().equals("exitVM.7"))
                throw new SecurityException("denied");
        }
        public void checkRead(String file) { System.out.println("sm.read " + file); }
    }
    public static void main(String[] a) {
        System.out.println("before=" + System.getSecurityManager());
        SecurityManager sm = new MySM();
        System.setSecurityManager(sm);
        System.out.println("after=" + (System.getSecurityManager() == sm));
        System.out.println("priv=" + AccessController.doPrivileged((PrivilegedAction<String>) () -> "ok"));
        AccessController.checkPermission(new RuntimePermission("exitVM.7"));
        System.out.println("ac=allowed");
        sm.checkRead("/tmp/x");
        System.setSecurityManager(null);
        System.out.println("clear=" + System.getSecurityManager());
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-Djava.security.manager=allow", "-cp", classes, "SM")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "sm")
	if r := run(t, "", jc, "build", "-release", "8", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("mismatch code got=%d want=%d\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s", got.code, want.code, want.out, got.out, got.err)
	}
}

// TestSignedJarTamperedSignature verifies that a signed jar whose signature
// file or PKCS#7 signature block has been modified is rejected.
func TestSignedJarTamperedSignature(t *testing.T) {
	need(t, "javac", "java", "jar", "keytool", "jarsigner")
	jc := buildJC(t)
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "A.java"), "package p; public class A { public String hi(){return \"signed\";} }")
	javac(t, "--release", "8", "-d", classes, filepath.Join(tmp, "A.java"))
	plain := filepath.Join(tmp, "plain.jar")
	run(t, classes, "jar", "cf", plain, "p/A.class")
	ks := filepath.Join(tmp, "ks.jks")
	if r := run(t, "", "keytool", "-genkeypair", "-keystore", ks, "-storepass", "changeit",
		"-keypass", "changeit", "-alias", "test", "-keyalg", "RSA", "-keysize", "2048",
		"-validity", "3650", "-dname", "CN=Test Signer,O=JC,C=US"); r.code != 0 {
		t.Fatalf("keytool failed: %s", r.err)
	}
	if r := run(t, "", "jarsigner", "-keystore", ks, "-storepass", "changeit", "-keypass",
		"changeit", plain, "test"); r.code != 0 {
		t.Fatalf("jarsigner failed: %s", r.err)
	}
	// Extract original signed jar, then produce two modified jars: one with a
	// corrupted .SF digest and one with a corrupted PKCS#7 signature block.
	unz := filepath.Join(tmp, "unz")
	if err := os.MkdirAll(unz, 0o755); err != nil {
		t.Fatal(err)
	}
	run(t, unz, "jar", "xf", plain)
	meta := filepath.Join(unz, "META-INF")
	entries, err := os.ReadDir(meta)
	if err != nil {
		t.Fatal(err)
	}
	var sfPath, blockPath string
	for _, e := range entries {
		name := e.Name()
		switch {
		case strings.HasSuffix(name, ".SF"):
			sfPath = filepath.Join(meta, name)
		case strings.HasSuffix(name, ".RSA") || strings.HasSuffix(name, ".EC") || strings.HasSuffix(name, ".DSA"):
			blockPath = filepath.Join(meta, name)
		}
	}
	if sfPath == "" || blockPath == "" {
		t.Fatalf("missing signature files: sf=%q block=%q", sfPath, blockPath)
	}
	origSF, err := os.ReadFile(sfPath)
	if err != nil {
		t.Fatal(err)
	}
	tamperedSF := append([]byte(nil), origSF...)
	// Flip one base64 character in the first digest value after a colon.
	flipped := false
	text := string(tamperedSF)
	for pos := 0; pos+1 < len(tamperedSF); {
		idx := strings.Index(text[pos:], ": ")
		if idx < 0 {
			break
		}
		colon := pos + idx
		lineStart := strings.LastIndexAny(text[:colon], "\r\n") + 1
		key := text[lineStart:colon]
		if strings.Contains(key, "Digest") {
			j := colon + 2
			if j < len(tamperedSF) && tamperedSF[j] >= 'A' && tamperedSF[j] <= 'Z' {
				tamperedSF[j] = 'A'
				if origSF[j] == 'A' {
					tamperedSF[j] = 'B'
				}
				flipped = true
				break
			}
		}
		pos = colon + 2
	}
	if !flipped {
		t.Fatal("could not tamper .SF digest")
	}
	if err := os.WriteFile(sfPath, tamperedSF, 0o644); err != nil {
		t.Fatal(err)
	}
	badSF := filepath.Join(tmp, "badsf.jar")
	run(t, unz, "jar", "cfM", badSF, ".")
	// Restore SF and corrupt the PKCS#7 signature block.
	if err := os.WriteFile(sfPath, origSF, 0o644); err != nil {
		t.Fatal(err)
	}
	origBlock, err := os.ReadFile(blockPath)
	if err != nil {
		t.Fatal(err)
	}
	badBlock := append([]byte(nil), origBlock...)
	badBlock[len(badBlock)-1] ^= 0xff
	if err := os.WriteFile(blockPath, badBlock, 0o644); err != nil {
		t.Fatal(err)
	}
	badBlockJar := filepath.Join(tmp, "badblock.jar")
	run(t, unz, "jar", "cfM", badBlockJar, ".")
	// Restore the signed jar and check original / tampered jars with both runtimes.
	mainSrc := `import java.net.*;
public class Main {
    static String load(String jar) {
        try {
            URLClassLoader l = new URLClassLoader(new URL[]{new URL("file:" + jar)}, null);
            Class<?> c = l.loadClass("p.A");
            Object o = c.getDeclaredConstructor().newInstance();
            String v = "" + c.getMethod("hi").invoke(o);
            l.close();
            return v;
        } catch (Throwable e) {
            return e.getClass().getSimpleName();
        }
    }
    public static void main(String[] a) {
        System.out.println("orig=" + load(a[0]));
        System.out.println("sf=" + load(a[1]));
        System.out.println("sig=" + load(a[2]));
    }
}`
	writeFileT(t, filepath.Join(tmp, "Main.java"), mainSrc)
	javac(t, "--release", "8", "-d", classes, filepath.Join(tmp, "Main.java"))
	args := []string{plain, badSF, badBlockJar}
	want := run(t, "", "java", append([]string{"-cp", classes, "Main"}, args...)...)
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "main")
	if r := run(t, "", jc, "build", "-release", "8", "-main", "Main", "-o", bin, classes); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin, args...)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("mismatch code got=%d want=%d\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s", got.code, want.code, want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "orig=signed") || !strings.Contains(got.out, "sf=SecurityException") ||
		!strings.Contains(got.out, "sig=SecurityException") {
		t.Fatalf("unexpected output:\n%s", got.out)
	}
}
