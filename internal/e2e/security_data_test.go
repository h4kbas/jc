package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestSecurityDataBundle verifies the embedded JDK security data files
// (java.security, policy files and the default cacerts truststore), their
// built-in resource/URL access, and trust-manager behavior.
func TestSecurityDataBundle(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "SecurityBundle.java")
	code := `import java.io.*;
import java.net.URL;
import java.security.*;
import java.security.cert.*;
import java.util.*;
import javax.net.ssl.*;

public class SecurityBundle {
    static int readAll(InputStream in) throws Exception {
        if (in == null) return -1;
        byte[] buf = new byte[4096];
        int total = 0, n;
        while ((n = in.read(buf)) > 0) total += n;
        in.close();
        return total;
    }
    static String err(Throwable t) { return t.getClass().getSimpleName(); }
    public static void main(String[] args) throws Exception {
        int sec = readAll(SecurityBundle.class.getResourceAsStream("/conf/security/java.security"));
        int pol = readAll(SecurityBundle.class.getResourceAsStream("/conf/security/java.policy"));
        int def = readAll(SecurityBundle.class.getResourceAsStream("/lib/security/default.policy"));
        int lim = readAll(SecurityBundle.class.getResourceAsStream("/conf/security/policy/limited/default_local.policy"));
        int cac = readAll(SecurityBundle.class.getResourceAsStream("/lib/security/cacerts"));
        System.out.println("files=" + (sec > 70000) + "|" + (pol > 2000) + "|" + (def > 10000) + "|" + (lim > 500) + "|" + (cac > 100000));

        URL url = ClassLoader.getSystemResource("lib/security/cacerts");
        System.out.println("url=" + (url != null) + "|" + url.getProtocol() + "|" + (readAll(url.openStream()) == cac));

        KeyStore ks = KeyStore.getInstance("PKCS12");
        ks.load(SecurityBundle.class.getResourceAsStream("/lib/security/cacerts"), "changeit".toCharArray());
        int certs = 0;
        Enumeration<String> e = ks.aliases();
        while (e.hasMoreElements()) if (ks.isCertificateEntry(e.nextElement())) certs++;
        System.out.println("cacerts=" + ks.size() + "|" + (certs == ks.size()));

        CertificateFactory cf = CertificateFactory.getInstance("X.509");
        X509Certificate leaf = (X509Certificate) cf.generateCertificate(SecurityBundle.class.getResourceAsStream("/cert.pem"));
        KeyStore custom = KeyStore.getInstance("PKCS12");
        custom.load(null, "changeit".toCharArray());
        custom.setCertificateEntry("fixture", leaf);
        TrustManagerFactory customTmf = TrustManagerFactory.getInstance("SunX509");
        customTmf.init(custom);
        X509TrustManager customTm = (X509TrustManager) customTmf.getTrustManagers()[0];
        customTm.checkServerTrusted(new X509Certificate[]{leaf}, "RSA");
        System.out.println("custom=" + customTm.getAcceptedIssuers().length + "|ok");

        TrustManagerFactory defTmf = TrustManagerFactory.getInstance("PKIX");
        defTmf.init((KeyStore) null);
        X509TrustManager defTm = (X509TrustManager) defTmf.getTrustManagers()[0];
        try {
            defTm.checkServerTrusted(new X509Certificate[]{leaf}, "RSA");
            System.out.println("default=unexpected");
        } catch (Exception ex) {
            System.out.println("default=" + err(ex));
        }
        try {
            TrustManagerFactory.getInstance("Bogus");
            System.out.println("badalg=unexpected");
        } catch (Exception ex) {
            System.out.println("badalg=" + err(ex));
        }

        Security.setProperty("", "v");
        System.out.println("emptykey=" + Security.getProperty(""));
        String nullAlg = "unexpected";
        try {
            TrustManagerFactory.getInstance((String) null);
        } catch (Throwable t) {
            nullAlg = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String nullProvStr = "unexpected";
        try {
            TrustManagerFactory.getInstance("PKIX", (String) null);
        } catch (Throwable t) {
            nullProvStr = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String nullProvObj = "unexpected";
        try {
            TrustManagerFactory.getInstance("PKIX", (Provider) null);
        } catch (Throwable t) {
            nullProvObj = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String emptyProv = "unexpected";
        try {
            TrustManagerFactory.getInstance("PKIX", "");
        } catch (Throwable t) {
            emptyProv = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        System.out.println("tmfArgs=" + nullAlg + "|" + nullProvStr + "|" + nullProvObj + "|" + emptyProv);
        String nullChain = "unexpected";
        try {
            defTm.checkServerTrusted(null, "RSA");
        } catch (Throwable t) {
            nullChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String emptyChain = "unexpected";
        try {
            defTm.checkServerTrusted(new X509Certificate[0], "RSA");
        } catch (Throwable t) {
            emptyChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String nullClientChain = "unexpected";
        try {
            defTm.checkClientTrusted(null, "RSA");
        } catch (Throwable t) {
            nullClientChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String emptyClientChain = "unexpected";
        try {
            defTm.checkClientTrusted(new X509Certificate[0], "RSA");
        } catch (Throwable t) {
            emptyClientChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        System.out.println("chains=" + nullChain + "|" + emptyChain + "|"
                + nullClientChain + "|" + emptyClientChain);
    }
}
`
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	resources := filepath.Join(root, "testdata/corpus/SecurityCrypto.resources")
	javac(t, "--release", "8", "-cp", resources, "-d", classes, src)
	bin := filepath.Join(tmp, "bundle")
	r := run(t, "", jc, "build", "-release", "8", "-cp", classes+string(os.PathListSeparator)+resources, "-o", bin, src)
	if r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("run failed: %s\n%s", got.err, got.out)
	}
	want := strings.Join([]string{
		"files=true|true|true|true|true",
		"url=true|jrt|true",
		"cacerts=117|true",
		"custom=1|ok",
		"default=CertificateException",
		"badalg=NoSuchAlgorithmException",
		"emptykey=v",
		"tmfArgs=NullPointerException:null algorithm name|IllegalArgumentException:missing provider|IllegalArgumentException:missing provider|IllegalArgumentException:missing provider",
		"chains=IllegalArgumentException:null or zero-length certificate chain|IllegalArgumentException:null or zero-length certificate chain|IllegalArgumentException:null or zero-length certificate chain|IllegalArgumentException:null or zero-length certificate chain",
	}, "\n") + "\n"
	if got.out != want {
		t.Fatalf("output mismatch\n--- got ---\n%s--- want ---\n%s", got.out, want)
	}
}
