package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestGSSKerberosProviderSurface exercises the built-in JGSS Kerberos provider:
// credential setup, mutual-auth context token exchange, context flags, wrap /
// unwrap integrity and privacy, MIC verification, replay detection, context
// export/import, extended credentials and the GSSUtil JAAS bridge.
func TestGSSKerberosProviderSurface(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "GssMain.java")
	javaSrc := `import com.sun.security.jgss.GSSUtil;
import com.sun.security.jgss.InquireType;
import com.sun.security.jgss.ExtendedGSSContext;
import com.sun.security.jgss.ExtendedGSSCredential;
import javax.security.auth.Subject;
import org.ietf.jgss.*;

public class GssMain {
    public static void main(String[] args) throws Exception {
        GSSManager m = GSSManager.getInstance();
        Oid krb5 = m.getMechs()[0];
        GSSName client = m.createName("alice@EXAMPLE.COM", GSSName.NT_USER_NAME);
        GSSName server = m.createName("nfs@EXAMPLE.COM", GSSName.NT_HOSTBASED_SERVICE);
        GSSCredential cc = m.createCredential(client, GSSCredential.INITIATE_AND_ACCEPT, krb5, 3600);
        GSSCredential sc = m.createCredential(server, GSSCredential.INITIATE_AND_ACCEPT, krb5, 3600);
        System.out.println("cred=" + cc.getName() + ":" + cc.getUsage() + ":"
            + cc.getRemainingLifetime() + ":" + cc.getMechs().length);

        GSSContext init = m.createContext(server, krb5, cc, 3600);
        ExtendedGSSContext ectx = (ExtendedGSSContext) init;
        init.requestMutualAuth(true);
        init.requestConf(true);
        init.requestInteg(true);
        init.requestReplayDet(true);
        init.requestSequenceDet(true);
        init.requestCredDeleg(true);
        ectx.requestDelegPolicy(true);
        init.setChannelBinding(new ChannelBinding(new byte[]{9, 8, 7}));
        GSSContext acc = m.createContext(sc);
        acc.setChannelBinding(new ChannelBinding(new byte[]{9, 8, 7}));

        byte[] t1 = init.initSecContext(new byte[0], 0, 0);
        byte[] t2 = acc.acceptSecContext(t1, 0, t1.length);
        init.initSecContext(t2, 0, t2.length);
        System.out.println("context=" + init.isEstablished() + ":" + acc.isEstablished()
            + ":" + init.isInitiator() + ":" + acc.isInitiator());
        System.out.println("names=" + init.getSrcName() + ":" + init.getTargName()
            + ":" + acc.getSrcName() + ":" + acc.getTargName());
        System.out.println("flags=" + init.getMutualAuthState() + ":" + init.getConfState()
            + ":" + init.getIntegState() + ":" + init.getReplayDetState() + ":"
            + init.getSequenceDetState() + ":" + init.getCredDelegState() + ":"
            + ectx.getDelegPolicyState());

        byte[] plain = "hello gss".getBytes("UTF-8");
        MessageProp p = new MessageProp(0, false);
        byte[] wrapped = init.wrap(plain, 0, plain.length, p);
        MessageProp up = new MessageProp(0, false);
        byte[] unwrapped = acc.unwrap(wrapped, 0, wrapped.length, up);
        System.out.println("integrity=" + new String(unwrapped, "UTF-8") + ":" + up.getPrivacy());

        p.setPrivacy(true);
        byte[] encrypted = init.wrap(plain, 0, plain.length, p);
        MessageProp up2 = new MessageProp(0, false);
        byte[] decrypted = acc.unwrap(encrypted, 0, encrypted.length, up2);
        System.out.println("privacy=" + new String(decrypted, "UTF-8") + ":" + up2.getPrivacy());

        try {
            byte[] tampered = encrypted.clone();
            tampered[20] ^= 1;
            acc.unwrap(tampered, 0, tampered.length, new MessageProp(0, false));
            System.out.println("tamper=none");
        } catch (GSSException e) {
            System.out.println("tamper=" + e.getMajor());
        }

        try {
            acc.unwrap(wrapped, 0, wrapped.length, new MessageProp(0, false));
            System.out.println("replay=none");
        } catch (GSSException e) {
            System.out.println("replay=" + e.getMajor());
        }

        byte[] data = "mic data".getBytes("UTF-8");
        MessageProp mp = new MessageProp(0, false);
        byte[] mic = init.getMIC(data, 0, data.length, mp);
        acc.verifyMIC(data, 0, data.length, mic, 0, mic.length, new MessageProp(0, false));
        System.out.println("mic=" + mic.length);
        try {
            byte[] bad = mic.clone();
            bad[20] ^= 1;
            acc.verifyMIC(data, 0, data.length, bad, 0, bad.length, new MessageProp(0, false));
            System.out.println("badmic=none");
        } catch (GSSException e) {
            System.out.println("badmic=" + e.getMajor());
        }

        byte[] exported = init.export();
        GSSContext imported = m.createContext(exported);
        System.out.println("export=" + imported.isEstablished() + ":" + imported.isTransferable());
        MessageProp ip = new MessageProp(0, false);
        byte[] wrapped2 = imported.wrap(plain, 0, plain.length, ip);
        byte[] unwrapped2 = acc.unwrap(wrapped2, 0, wrapped2.length, new MessageProp(0, false));
        System.out.println("imported=" + new String(unwrapped2, "UTF-8"));

        ExtendedGSSCredential ec = (ExtendedGSSCredential) cc;
        GSSCredential impersonated = ec.impersonate(m.createName("bob@EXAMPLE.COM", GSSName.NT_USER_NAME));
        System.out.println("impersonate=" + impersonated.getName());

        Object key = ectx.inquireSecContext(InquireType.KRB5_GET_SESSION_KEY);
        System.out.println("inquire=" + (key != null));

        Subject subject = GSSUtil.createSubject(client, cc);
        System.out.println("subject=" + subject.getPrincipals().size() + ":"
            + subject.getPrivateCredentials().size() + ":"
            + subject.getPrincipals().iterator().next());
    }
}`
	if err := os.WriteFile(src, []byte(javaSrc), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "gssmain")
	if r := run(t, tmp, jc, "build", "-release", "8", "-main", "GssMain", "-o", bin, classes); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("native GSS program failed (exit %d):\n%s\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"cred=alice@EXAMPLE.COM:0:3600:1",
		"context=true:true:true:false",
		"names=alice@EXAMPLE.COM:nfs@EXAMPLE.COM:alice@EXAMPLE.COM:nfs@EXAMPLE.COM",
		"flags=true:true:true:true:true:true:true",
		"integrity=hello gss:false",
		"privacy=hello gss:true",
		"tamper=6",
		"replay=20",
		"mic=48",
		"badmic=6",
		"export=true:true",
		"imported=hello gss",
		"impersonate=bob@EXAMPLE.COM",
		"inquire=true",
		"subject=1:1:alice@EXAMPLE.COM",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("missing %q in output:\n%s", want, got.out)
		}
	}
}
