import java.io.*;
import java.net.URL;
import java.security.*;
import java.security.cert.Certificate;
import java.util.*;
import javax.security.auth.*;
import javax.security.auth.callback.*;
import javax.security.auth.kerberos.*;
import javax.security.auth.login.*;
import javax.security.auth.spi.*;
import javax.security.sasl.*;
import org.ietf.jgss.*;

public class SecurityRuntime {
    static String hex(byte[] b) {
        StringBuilder s = new StringBuilder();
        for (byte x : b) {
            int v = x & 255;
            s.append("0123456789abcdef".charAt(v >> 4));
            s.append("0123456789abcdef".charAt(v & 15));
        }
        return s.toString();
    }

    static String err(Throwable t) { return t.getClass().getSimpleName(); }

    static class MyPerm extends Permission {
        MyPerm(String n) { super(n); }
        public boolean implies(Permission p) {
            return p instanceof MyPerm && ((MyPerm) p).getName().equals(getName());
        }
        public boolean equals(Object o) {
            return o instanceof MyPerm && ((MyPerm) o).getName().equals(getName());
        }
        public int hashCode() { return getName().hashCode(); }
        public String getActions() { return ""; }
    }

    static class MyCollection extends PermissionCollection {
        final ArrayList<Permission> items = new ArrayList<>();
        public void add(Permission p) {
            if (isReadOnly()) throw new SecurityException("read only");
            items.add(p);
        }
        public boolean implies(Permission p) {
            for (Permission q : items) if (q.implies(p)) return true;
            return false;
        }
        public Enumeration<Permission> elements() {
            return new Enumeration<Permission>() {
                int i = 0;
                public boolean hasMoreElements() { return i < items.size(); }
                public Permission nextElement() { return items.get(i++); }
            };
        }
    }

    static class MyPolicy extends java.security.Policy {
        public PermissionCollection getPermissions(CodeSource cs) {
            Permissions ps = new Permissions();
            ps.add(new MyPerm("ok"));
            return ps;
        }
        public boolean implies(ProtectionDomain pd, Permission p) {
            System.out.println("policy " + p.getName() + " " + p.getClass().getSimpleName());
            return p instanceof MyPerm && p.getName().equals("ok");
        }
    }

    public static class TestModule implements LoginModule {
        Subject subject;
        CallbackHandler handler;
        Map<String, ?> options;
        boolean ok;

        public void initialize(Subject s, CallbackHandler c, Map<String, ?> shared, Map<String, ?> opts) {
            subject = s; handler = c; options = opts;
            System.out.println("init " + opts.get("user"));
        }
        public boolean login() throws LoginException {
            if (handler != null) {
                NameCallback nc = new NameCallback("user?");
                PasswordCallback pc = new PasswordCallback("pass?", false);
                try {
                    handler.handle(new Callback[]{nc, pc});
                } catch (Exception e) {
                    throw new LoginException(e.toString());
                }
                System.out.println("callback " + nc.getName() + " " + new String(pc.getPassword()));
            }
            ok = !"fail".equals(options.get("mode"));
            return ok;
        }
        public boolean commit() {
            if (ok) subject.getPrincipals().add(new KerberosPrincipal("login@EXAMPLE.COM"));
            return true;
        }
        public boolean abort() { return true; }
        public boolean logout() {
            subject.getPrincipals().clear();
            return true;
        }
    }

    static class MyConfig extends Configuration {
        public AppConfigurationEntry[] getAppConfigurationEntry(String name) {
            Map<String, String> opts = new HashMap<>();
            opts.put("user", "alice");
            if (name.equals("fail")) opts.put("mode", "fail");
            return new AppConfigurationEntry[]{
                new AppConfigurationEntry(TestModule.class.getName(),
                    AppConfigurationEntry.LoginModuleControlFlag.REQUIRED, opts)
            };
        }
    }

    public static void main(String[] args) throws Exception {
        // Permission, PermissionCollection and ProtectionDomain
        Permissions ps = new Permissions();
        ps.add(new MyPerm("ok"));
        System.out.println("perm=" + ps.implies(new MyPerm("ok")) + ":" + ps.implies(new MyPerm("no"))
            + ":" + new MyPerm("ok").implies(new MyPerm("ok")));
        MyCollection mc = new MyCollection();
        mc.add(new MyPerm("one"));
        System.out.println("coll=" + mc.implies(new MyPerm("one")) + ":" + mc.implies(new MyPerm("two"))
            + ":" + mc.elements().nextElement().getName());
        mc.setReadOnly();
        try { mc.add(new MyPerm("x")); } catch (Exception e) { System.out.println("coll ro=" + err(e)); }
        ProtectionDomain pd = new ProtectionDomain(null, ps);
        System.out.println("pd=" + pd.implies(new MyPerm("ok")) + ":" + pd.implies(new MyPerm("no"))
            + ":" + pd.getCodeSource() + ":" + pd.getPrincipals().length);
        URL url = new URL("file:/tmp/app");
        Certificate[] certs = new Certificate[0];
        CodeSource cs = new CodeSource(url, certs);
        System.out.println("cs=" + cs.getLocation() + ":" + cs.getCertificates().length + ":" + cs.equals(new CodeSource(url, certs)));

        // AccessController and Policy
        System.out.println("priv=" + AccessController.doPrivileged((PrivilegedAction<String>) () -> "hello"));
        try {
            AccessController.doPrivileged((PrivilegedExceptionAction<String>) () -> {
                throw new IOException("io");
            });
        } catch (PrivilegedActionException e) {
            System.out.println("pae=" + err(e.getException()) + ":" + e.getException().getMessage());
        }
        java.security.Policy.setPolicy(new MyPolicy());
        try {
            AccessController.checkPermission(new MyPerm("ok"));
            System.out.println("policy ok");
        } catch (Throwable t) { System.out.println("policy ok=" + err(t)); }
        try {
            AccessController.checkPermission(new MyPerm("no"));
            System.out.println("policy no=allowed");
        } catch (Throwable t) {
            System.out.println("policy no=" + err(t) + ":" + ((AccessControlException) t).getPermission().getName());
        }

        // Subject and callbacks
        Subject subject = new Subject();
        KerberosPrincipal kp = new KerberosPrincipal("alice@EXAMPLE.COM");
        subject.getPrincipals().add(kp);
        subject.getPublicCredentials().add("pub");
        subject.getPrivateCredentials().add("priv");
        Object seen = Subject.doAs(subject, (PrivilegedAction<Object>) () -> Subject.getSubject(AccessController.getContext()));
        System.out.println("subject=" + (seen == subject) + ":" + subject.getPrincipals().iterator().next().getName()
            + ":" + subject.getPrincipals(KerberosPrincipal.class).size()
            + ":" + subject.getPrincipals(java.security.Principal.class).size()
            + ":" + subject.getPublicCredentials().contains("pub")
            + ":" + subject.getPrivateCredentials().contains("priv"));
        Subject ro = new Subject();
        ro.setReadOnly();
        System.out.println("readonly=" + ro.isReadOnly());
        NameCallback nc = new NameCallback("user?", "default");
        nc.setName("alice");
        PasswordCallback pc = new PasswordCallback("pass?", false);
        pc.setPassword("secret".toCharArray());
        System.out.println("namecb=" + nc.getPrompt() + ":" + nc.getDefaultName() + ":" + nc.getName());
        System.out.println("passcb=" + pc.getPrompt() + ":" + pc.isEchoOn() + ":" + new String(pc.getPassword()));
        TextOutputCallback to = new TextOutputCallback(TextOutputCallback.WARNING, "warn");
        System.out.println("textcb=" + to.getMessageType() + ":" + to.getMessage());
        ChoiceCallback ch = new ChoiceCallback("pick", new String[]{"a", "b"}, 1, true);
        ch.setSelectedIndexes(new int[]{0, 1});
        System.out.println("choicecb=" + ch.getPrompt() + ":" + Arrays.toString(ch.getChoices())
            + ":" + ch.getDefaultChoice() + ":" + ch.allowMultipleSelections()
            + ":" + Arrays.toString(ch.getSelectedIndexes()));
        ConfirmationCallback cc = new ConfirmationCallback(ConfirmationCallback.INFORMATION,
            ConfirmationCallback.OK_CANCEL_OPTION, ConfirmationCallback.OK);
        System.out.println("confcb=" + cc.getMessageType() + ":" + cc.getOptionType() + ":"
            + cc.getDefaultOption() + ":" + cc.getSelectedIndex());

        // LoginContext success and failure
        Configuration.setConfiguration(new MyConfig());
        System.out.println("flag=" + AppConfigurationEntry.LoginModuleControlFlag.REQUIRED + ":"
            + AppConfigurationEntry.LoginModuleControlFlag.OPTIONAL + ":"
            + (AppConfigurationEntry.LoginModuleControlFlag.REQUIRED
                == AppConfigurationEntry.LoginModuleControlFlag.REQUIRED));
        CallbackHandler handler = cbs -> {
            for (Callback cb : cbs) {
                if (cb instanceof NameCallback) ((NameCallback) cb).setName("alice");
                else if (cb instanceof PasswordCallback) ((PasswordCallback) cb).setPassword("secret".toCharArray());
            }
        };
        Subject loginSubject = new Subject();
        LoginContext lc = new LoginContext("ok", loginSubject, handler);
        lc.login();
        System.out.println("login=" + loginSubject.getPrincipals().size() + ":"
            + loginSubject.getPrincipals().iterator().next().getName());
        lc.logout();
        System.out.println("logout=" + loginSubject.getPrincipals().size());
        try {
            new LoginContext("fail", new Subject(), handler).login();
            System.out.println("login fail=none");
        } catch (Exception e) {
            System.out.println("login fail=" + err(e));
        }

        // SASL
        SaslClient plain = Sasl.createSaslClient(new String[]{"PLAIN"}, "bob", "test", "localhost",
            null, handler);
        byte[] plainResp = plain.evaluateChallenge(new byte[0]);
        System.out.println("plain=" + plain.getMechanismName() + ":" + plain.hasInitialResponse() + ":"
            + hex(plainResp) + ":" + plain.isComplete());
        SaslClient cram = Sasl.createSaslClient(new String[]{"CRAM-MD5"}, null, "mail", "server",
            null, cbs -> {
                for (Callback cb : cbs) {
                    if (cb instanceof NameCallback) ((NameCallback) cb).setName("tim");
                    else if (cb instanceof PasswordCallback)
                        ((PasswordCallback) cb).setPassword("tanstaaftanstaaf".toCharArray());
                }
            });
        byte[] cramResp = cram.evaluateChallenge(
            "<1896.697170952@postoffice.reston.mci.net>".getBytes("UTF-8"));
        System.out.println("cram=" + cram.hasInitialResponse() + ":" + new String(cramResp, "UTF-8")
            + ":" + cram.isComplete());
        SaslServer cramServer = Sasl.createSaslServer("CRAM-MD5", "mail", "server", null, cbs -> {
            for (Callback cb : cbs) {
                if (cb instanceof NameCallback) ((NameCallback) cb).setName("tim");
                else if (cb instanceof PasswordCallback)
                    ((PasswordCallback) cb).setPassword("tanstaaftanstaaf".toCharArray());
                else if (cb instanceof AuthorizeCallback) {
                    AuthorizeCallback ac = (AuthorizeCallback) cb;
                    ac.setAuthorized(true);
                    ac.setAuthorizedID(ac.getAuthenticationID());
                }
            }
        });
        byte[] challenge = cramServer.evaluateResponse(new byte[0]);
        SaslClient cramClient = Sasl.createSaslClient(new String[]{"CRAM-MD5"}, null, "mail", "server",
            null, cbs -> {
                for (Callback cb : cbs) {
                    if (cb instanceof NameCallback) ((NameCallback) cb).setName("tim");
                    else if (cb instanceof PasswordCallback)
                        ((PasswordCallback) cb).setPassword("tanstaaftanstaaf".toCharArray());
                }
            });
        byte[] serverResp = cramServer.evaluateResponse(cramClient.evaluateChallenge(challenge));
        System.out.println("cramserver=" + cramServer.isComplete() + ":"
            + cramServer.getAuthorizationID() + ":" + (serverResp == null));
        SaslClient unknown = Sasl.createSaslClient(new String[]{"NOPE"}, null, "p", "s", null, null);
        System.out.println("unknown=" + unknown);

        // Kerberos and GSS
        System.out.println("kp=" + kp.getName() + ":" + kp.getRealm() + ":" + kp.getNameType()
            + ":" + kp.equals(new KerberosPrincipal("alice@EXAMPLE.COM")));
        byte[] keyBytes = new byte[32];
        for (int i = 0; i < keyBytes.length; i++) keyBytes[i] = (byte) i;
        KerberosKey kk = new KerberosKey(kp, keyBytes, 18, 3);
        System.out.println("kk=" + kk.getAlgorithm() + ":" + kk.getFormat() + ":" + kk.getKeyType()
            + ":" + kk.getVersionNumber() + ":" + kk.getEncoded().length + ":" + kk.isDestroyed());
        kk.destroy();
        System.out.println("kkd=" + kk.isDestroyed());
        try { kk.getEncoded(); } catch (Exception e) { System.out.println("kkd enc=" + err(e)); }
        GSSManager gm = GSSManager.getInstance();
        GSSName gn = gm.createName("alice@EXAMPLE.COM", GSSName.NT_USER_NAME);
        System.out.println("gssname=" + gn + ":" + gn.getStringNameType() + ":" + gn.isAnonymous()
            + ":" + gn.export().length + ":"
            + gn.canonicalize(new Oid("1.2.840.113554.1.2.2")));
        System.out.println("nt=" + GSSName.NT_USER_NAME + ":" + GSSName.NT_HOSTBASED_SERVICE
            + ":" + GSSName.NT_EXPORT_NAME);
        Oid oid = new Oid("1.2.840.113554.1.2.2");
        System.out.println("oid=" + oid + ":" + oid.getDER().length + ":"
            + oid.equals(new Oid(new byte[]{6, 9, 42, (byte) 0x86, 72, (byte) 0x86, (byte) 0xf7, 18, 1, 2, 2})));
        MessageProp mp = new MessageProp(0, true);
        mp.setQOP(1);
        mp.setPrivacy(false);
        System.out.println("msgprop=" + mp.getQOP() + ":" + mp.getPrivacy());
    }
}
