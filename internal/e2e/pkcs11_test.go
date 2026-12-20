package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestPkcs11Provider probes the host-backed jdk.crypto.cryptoki provider,
// unconfigured provider metadata, SunPKCS11 configuration errors and the
// wrapper token/session/value surfaces against HotSpot.
func TestPkcs11Provider(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "P11.java")
	source := `import java.lang.module.ModuleFinder;
import java.security.*;
import sun.security.pkcs11.SunPKCS11;
import sun.security.pkcs11.wrapper.*;
public class P11 {
    public static void main(String[] args) {
        System.out.println(ModuleFinder.ofSystem().find("jdk.crypto.cryptoki").isPresent());
        Provider p = Security.getProvider("SunPKCS11");
        System.out.println(p.getName() + "|" + p.getInfo() + "|" + p.getVersionStr() + "|" + p.getServices().size());
        System.out.println(p.getClass().getName());
        SunPKCS11 sp = new SunPKCS11();
        System.out.println("configured=" + sp.isConfigured());
        try { sp.configure("/no/such/pkcs11.cfg"); } catch (Exception e) { System.out.println("badcfg=" + e.getClass().getName()); }
        CK_VERSION v = new CK_VERSION(2, 40);
        System.out.println("ver=" + v.major + "." + v.minor);
        CK_ATTRIBUTE at = new CK_ATTRIBUTE(PKCS11Constants.CKA_CLASS, PKCS11Constants.CKO_SECRET_KEY);
        System.out.println("attr=" + at.type + "/" + at.getLong());
        try { PKCS11.getInstance("/no/such/pkcs11.so", null, null, false); } catch (Exception e) { System.out.println("nolib=" + e.getClass().getName()); }
        CK_MECHANISM m = new CK_MECHANISM(PKCS11Constants.CKM_SHA256, new byte[]{1, 2, 3});
        System.out.println("mech=" + m.mechanism + "/" + ((byte[]) m.pParameter).length);
    }
}`
	if err := os.WriteFile(src, []byte(source), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javacArgs := []string{"--add-modules", "jdk.crypto.cryptoki",
		"--add-exports", "jdk.crypto.cryptoki/sun.security.pkcs11=ALL-UNNAMED",
		"--add-exports", "jdk.crypto.cryptoki/sun.security.pkcs11.wrapper=ALL-UNNAMED"}
	javac(t, append(javacArgs, "-d", classes, src)...)
	javaArgs := append([]string{}, javacArgs...)
	javaArgs = append(javaArgs, "-cp", classes, "P11")
	want := run(t, tmp, "java", javaArgs...)
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "p11")
	if r := run(t, tmp, jc, "build", "-cp", classes, "-o", bin, filepath.Join(classes, "P11.class")); r.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("pkcs11 mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "SunPKCS11") || !strings.Contains(got.out, "configured=false") {
		t.Fatalf("unexpected pkcs11 probe output:\n%s", got.out)
	}
}
