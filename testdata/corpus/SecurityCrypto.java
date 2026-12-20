import java.io.*;
import java.math.BigInteger;
import java.security.*;
import java.security.cert.*;
import java.security.interfaces.*;
import java.security.spec.*;
import java.util.*;
import javax.crypto.*;
import javax.crypto.spec.*;
import javax.security.auth.x500.X500Principal;

public class SecurityCrypto {
    static String hex(byte[] b) {
        StringBuilder s = new StringBuilder();
        for (byte x : b) {
            int v = x & 255;
            s.append("0123456789abcdef".charAt(v >> 4));
            s.append("0123456789abcdef".charAt(v & 15));
        }
        return s.toString();
    }

    static byte[] read(String resource) throws Exception {
        InputStream in = SecurityCrypto.class.getResourceAsStream(resource);
        ByteArrayOutputStream b = new ByteArrayOutputStream();
        byte[] buf = new byte[4096];
        int n;
        while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
        in.close();
        return b.toByteArray();
    }

    static String err(Throwable t) { return t.getClass().getSimpleName(); }

    public static void main(String[] args) throws Exception {
        // MessageDigest
        for (String alg : new String[]{"MD5", "SHA-1", "SHA-256", "SHA-384", "SHA-512"}) {
            MessageDigest md = MessageDigest.getInstance(alg);
            md.update((byte) 'a');
            md.update("bc".getBytes("UTF-8"));
            byte[] d = md.digest();
            System.out.println("md " + alg + " " + md.getAlgorithm() + " " + md.getDigestLength() + " " + hex(d));
        }
        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] d1 = md.digest("abc".getBytes("UTF-8"));
        byte[] d2 = md.digest("abc".getBytes("UTF-8"));
        System.out.println("md eq=" + MessageDigest.isEqual(d1, d2) + " len=" + d1.length);
        byte[] out = new byte[40];
        int n = md.digest(out, 2, 32);
        System.out.println("md into=" + n + " " + hex(Arrays.copyOfRange(out, 2, 34)));
        MessageDigest clone = (MessageDigest) md.clone();
        md.update((byte) 1);
        clone.update((byte) 1);
        System.out.println("md clone=" + MessageDigest.isEqual(md.digest(), clone.digest()));
        try { MessageDigest.getInstance("NOPE"); } catch (Exception e) { System.out.println("md bad=" + err(e)); }

        // Mac
        for (String alg : new String[]{"HmacSHA1", "HmacSHA256", "HmacSHA512"}) {
            Mac mac = Mac.getInstance(alg);
            mac.init(new SecretKeySpec("secret".getBytes("UTF-8"), alg));
            mac.update((byte) 'a');
            mac.update("bc".getBytes("UTF-8"));
            byte[] m = mac.doFinal();
            System.out.println("mac " + alg + " " + mac.getAlgorithm() + " " + mac.getMacLength() + " " + hex(m));
        }
        Mac mac = Mac.getInstance("HmacSHA256");
        mac.init(new SecretKeySpec("secret".getBytes("UTF-8"), "HmacSHA256"));
        System.out.println("mac input=" + hex(mac.doFinal("abc".getBytes("UTF-8"))));
        mac.reset();
        mac.update("abc".getBytes("UTF-8"));
        byte[] mo = new byte[32];
        mac.doFinal(mo, 0);
        System.out.println("mac out=" + hex(mo));
        try {
            Mac emptyMac = Mac.getInstance("HmacSHA256");
            emptyMac.init(new SecretKeySpec(new byte[0], "HmacSHA256"));
            System.out.println("mac empty=ok");
        } catch (Exception e) { System.out.println("mac empty=" + err(e)); }

        // SecureRandom
        SecureRandom sr = new SecureRandom();
        byte[] rnd = new byte[16];
        sr.nextBytes(rnd);
        int r = sr.nextInt(100);
        System.out.println("sr " + rnd.length + " " + sr.generateSeed(8).length + " " + (r >= 0 && r < 100));
        System.out.println("sr2 " + SecureRandom.getSeed(8).length + " " + (SecureRandom.getInstanceStrong() != null));

        // AES Cipher
        SecretKeySpec aes = new SecretKeySpec("0123456789abcdef".getBytes("UTF-8"), "AES");
        byte[] iv = "1234567890abcdef".getBytes("UTF-8");
        Cipher c = Cipher.getInstance("AES/CBC/PKCS5Padding");
        c.init(Cipher.ENCRYPT_MODE, aes, new IvParameterSpec(iv));
        byte[] ct = c.doFinal("hello world".getBytes("UTF-8"));
        System.out.println("cbc " + hex(ct) + " " + hex(c.getIV()) + " " + c.getBlockSize() + " " + c.getAlgorithm());
        Cipher cd = Cipher.getInstance("AES/CBC/PKCS5Padding");
        cd.init(Cipher.DECRYPT_MODE, aes, new IvParameterSpec(iv));
        System.out.println("cbc pt=" + new String(cd.doFinal(ct), "UTF-8"));
        Cipher cs = Cipher.getInstance("AES/CBC/PKCS5Padding");
        cs.init(Cipher.ENCRYPT_MODE, aes, new IvParameterSpec(iv));
        byte[] p1 = cs.update("hello ".getBytes("UTF-8"));
        byte[] p2 = cs.doFinal("world".getBytes("UTF-8"));
        System.out.println("cbc stream=" + hex(p1) + "/" + hex(p2));

        Cipher ecb = Cipher.getInstance("AES/ECB/PKCS5Padding");
        ecb.init(Cipher.ENCRYPT_MODE, aes);
        byte[] ect = ecb.doFinal("block".getBytes("UTF-8"));
        System.out.println("ecb " + hex(ect));
        Cipher ecd = Cipher.getInstance("AES/ECB/PKCS5Padding");
        ecd.init(Cipher.DECRYPT_MODE, aes);
        System.out.println("ecb pt=" + new String(ecd.doFinal(ect), "UTF-8"));

        Cipher ctr = Cipher.getInstance("AES/CTR/NoPadding");
        ctr.init(Cipher.ENCRYPT_MODE, aes, new IvParameterSpec(iv));
        byte[] cct = ctr.doFinal("hello world".getBytes("UTF-8"));
        System.out.println("ctr " + hex(cct));
        Cipher ctrd = Cipher.getInstance("AES/CTR/NoPadding");
        ctrd.init(Cipher.DECRYPT_MODE, aes, new IvParameterSpec(iv));
        System.out.println("ctr pt=" + new String(ctrd.doFinal(cct), "UTF-8"));

        byte[] giv = new byte[12];
        for (int i = 0; i < 12; i++) giv[i] = (byte) i;
        Cipher g = Cipher.getInstance("AES/GCM/NoPadding");
        g.init(Cipher.ENCRYPT_MODE, aes, new GCMParameterSpec(128, giv));
        g.updateAAD("aad".getBytes("UTF-8"));
        byte[] gct = g.doFinal("gcm text".getBytes("UTF-8"));
        System.out.println("gcm " + hex(gct) + " " + ((GCMParameterSpec) g.getParameters().getParameterSpec(GCMParameterSpec.class)).getTLen());
        Cipher gd = Cipher.getInstance("AES/GCM/NoPadding");
        gd.init(Cipher.DECRYPT_MODE, aes, new GCMParameterSpec(128, giv));
        gd.updateAAD("aad".getBytes("UTF-8"));
        System.out.println("gcm pt=" + new String(gd.doFinal(gct), "UTF-8"));
        byte[] bad = gct.clone();
        bad[bad.length - 1] ^= 1;
        Cipher gb = Cipher.getInstance("AES/GCM/NoPadding");
        gb.init(Cipher.DECRYPT_MODE, aes, new GCMParameterSpec(128, giv));
        gb.updateAAD("aad".getBytes("UTF-8"));
        try { gb.doFinal(bad); } catch (Exception e) { System.out.println("gcm bad=" + err(e)); }

        try {
            Cipher badKey = Cipher.getInstance("AES/CBC/PKCS5Padding");
            badKey.init(Cipher.ENCRYPT_MODE, new SecretKeySpec(new byte[7], "AES"));
        } catch (Exception e) { System.out.println("cipher badkey=" + err(e)); }
        try { Cipher.getInstance("AES/CBC/BogusPadding"); } catch (Exception e) { System.out.println("cipher badpad=" + err(e)); }

        KeyGenerator kg = KeyGenerator.getInstance("AES");
        kg.init(128);
        SecretKey gk = kg.generateKey();
        System.out.println("kg " + gk.getAlgorithm() + " " + gk.getFormat() + " " + gk.getEncoded().length);
        Cipher round = Cipher.getInstance("AES/CBC/PKCS5Padding");
        round.init(Cipher.ENCRYPT_MODE, gk, new IvParameterSpec(iv));
        byte[] rct = round.doFinal("round".getBytes("UTF-8"));
        Cipher roundd = Cipher.getInstance("AES/CBC/PKCS5Padding");
        roundd.init(Cipher.DECRYPT_MODE, gk, new IvParameterSpec(iv));
        System.out.println("kg round=" + new String(roundd.doFinal(rct), "UTF-8"));

        // RSA
        KeyPairGenerator rk = KeyPairGenerator.getInstance("RSA");
        rk.initialize(1024);
        KeyPair kp = rk.generateKeyPair();
        RSAPublicKey rpub = (RSAPublicKey) kp.getPublic();
        RSAPrivateKey rpriv = (RSAPrivateKey) kp.getPrivate();
        System.out.println("rsa " + rpub.getAlgorithm() + " " + rpub.getFormat() + " " + rpub.getModulus().bitLength() + " " + rpub.getPublicExponent().intValue() + " " + rpriv.getModulus().equals(rpub.getModulus()) + " " + (rpub.getEncoded().length > 0));
        Signature s = Signature.getInstance("SHA256withRSA");
        s.initSign(rpriv);
        s.update("message".getBytes("UTF-8"));
        byte[] sig = s.sign();
        Signature v = Signature.getInstance("SHA256withRSA");
        v.initVerify(rpub);
        v.update("message".getBytes("UTF-8"));
        System.out.println("rsa sig=" + v.verify(sig) + " len=" + sig.length);
        byte[] mod = sig.clone();
        mod[0] ^= 1;
        v.initVerify(rpub);
        v.update("message".getBytes("UTF-8"));
        System.out.println("rsa bad=" + v.verify(mod));
        Signature vshort = Signature.getInstance("SHA256withRSA");
        vshort.initVerify(rpub);
        vshort.update("message".getBytes("UTF-8"));
        try { System.out.println("rsa short=" + vshort.verify(new byte[]{1, 2, 3})); }
        catch (Exception e) { System.out.println("rsa short=" + err(e)); }

        KeyFactory rkf = KeyFactory.getInstance("RSA");
        PublicKey rpub2 = rkf.generatePublic(new X509EncodedKeySpec(rpub.getEncoded()));
        PrivateKey rpriv2 = rkf.generatePrivate(new PKCS8EncodedKeySpec(rpriv.getEncoded()));
        PublicKey rpubSpec = rkf.generatePublic(new RSAPublicKeySpec(rpub.getModulus(), rpub.getPublicExponent()));
        System.out.println("rsa kf=" + rpub2.getAlgorithm() + " " + rpriv2.getFormat() + " " + rpubSpec.getAlgorithm());
        Signature v2 = Signature.getInstance("SHA256withRSA");
        v2.initVerify(rpub2);
        v2.update("message".getBytes("UTF-8"));
        System.out.println("rsa kf ver=" + v2.verify(sig));
        try {
            rkf.generatePublic(new X509EncodedKeySpec(new byte[]{1, 2, 3}));
        } catch (Exception e) { System.out.println("rsa badspec=" + err(e)); }

        PSSParameterSpec pssSpec = new PSSParameterSpec("SHA-256", "MGF1", MGF1ParameterSpec.SHA256, 32, 1);
        Signature ps = Signature.getInstance("RSASSA-PSS");
        ps.setParameter(pssSpec);
        ps.initSign(rpriv);
        ps.update("pss".getBytes("UTF-8"));
        byte[] pssSig = ps.sign();
        Signature pv = Signature.getInstance("RSASSA-PSS");
        pv.setParameter(pssSpec);
        pv.initVerify(rpub);
        pv.update("pss".getBytes("UTF-8"));
        System.out.println("pss=" + pv.verify(pssSig) + " " + pssSpec.getSaltLength() + " " + pssSpec.getDigestAlgorithm() + " " + ((MGF1ParameterSpec) pssSpec.getMGFParameters()).getDigestAlgorithm());
        Signature pvshort = Signature.getInstance("RSASSA-PSS");
        pvshort.setParameter(pssSpec);
        pvshort.initVerify(rpub);
        pvshort.update("pss".getBytes("UTF-8"));
        try { System.out.println("pss short=" + pvshort.verify(new byte[]{1, 2, 3})); }
        catch (Exception e) { System.out.println("pss short=" + err(e)); }

        Cipher rsae = Cipher.getInstance("RSA/ECB/PKCS1Padding");
        rsae.init(Cipher.ENCRYPT_MODE, rpub);
        byte[] rsaCt = rsae.doFinal("rsa secret".getBytes("UTF-8"));
        Cipher rsad = Cipher.getInstance("RSA/ECB/PKCS1Padding");
        rsad.init(Cipher.DECRYPT_MODE, rpriv);
        System.out.println("rsa cipher=" + new String(rsad.doFinal(rsaCt), "UTF-8"));
        Cipher oaep = Cipher.getInstance("RSA/ECB/OAEPWithSHA-1AndMGF1Padding");
        oaep.init(Cipher.ENCRYPT_MODE, rpub);
        byte[] oaepCt = oaep.doFinal("oaep secret".getBytes("UTF-8"));
        Cipher oaepd = Cipher.getInstance("RSA/ECB/OAEPWithSHA-1AndMGF1Padding");
        oaepd.init(Cipher.DECRYPT_MODE, rpriv);
        System.out.println("oaep=" + new String(oaepd.doFinal(oaepCt), "UTF-8"));

        // EC
        KeyPairGenerator ek = KeyPairGenerator.getInstance("EC");
        ek.initialize(new ECGenParameterSpec("secp256r1"));
        KeyPair ecp = ek.generateKeyPair();
        ECPublicKey epub = (ECPublicKey) ecp.getPublic();
        ECPrivateKey epriv = (ECPrivateKey) ecp.getPrivate();
        System.out.println("ec " + epub.getAlgorithm() + " " + epub.getFormat() + " " + (epub.getW() != null) + " " + (epub.getParams().getCurve() != null) + " " + (epriv.getS().bitLength() <= 256) + " " + (epub.getEncoded().length > 0));
        Signature es = Signature.getInstance("SHA256withECDSA");
        es.initSign(epriv);
        es.update("ec".getBytes("UTF-8"));
        byte[] esig = es.sign();
        Signature ev = Signature.getInstance("SHA256withECDSA");
        ev.initVerify(epub);
        ev.update("ec".getBytes("UTF-8"));
        System.out.println("ec ver=" + ev.verify(esig));
        Signature evshort = Signature.getInstance("SHA256withECDSA");
        evshort.initVerify(epub);
        evshort.update("ec".getBytes("UTF-8"));
        try { System.out.println("ec short=" + evshort.verify(new byte[]{1, 2, 3})); }
        catch (Exception e) { System.out.println("ec short=" + err(e)); }
        KeyFactory ekf = KeyFactory.getInstance("EC");
        PublicKey epub2 = ekf.generatePublic(new X509EncodedKeySpec(epub.getEncoded()));
        PrivateKey epriv2 = ekf.generatePrivate(new PKCS8EncodedKeySpec(epriv.getEncoded()));
        Signature es2 = Signature.getInstance("SHA256withECDSA");
        es2.initSign(epriv2);
        es2.update("ec".getBytes("UTF-8"));
        byte[] esig2 = es2.sign();
        Signature ev2 = Signature.getInstance("SHA256withECDSA");
        ev2.initVerify(epub2);
        ev2.update("ec".getBytes("UTF-8"));
        System.out.println("ec kf=" + ev2.verify(esig2));
        KeyPairGenerator ek384 = KeyPairGenerator.getInstance("EC");
        ek384.initialize(384);
        KeyPair kp384 = ek384.generateKeyPair();
        Signature es384 = Signature.getInstance("SHA384withECDSA");
        es384.initSign(kp384.getPrivate());
        es384.update("p384".getBytes("UTF-8"));
        byte[] sig384 = es384.sign();
        Signature ev384 = Signature.getInstance("SHA384withECDSA");
        ev384.initVerify(kp384.getPublic());
        ev384.update("p384".getBytes("UTF-8"));
        System.out.println("ec384=" + ev384.verify(sig384));

        // Certificates and X500Principal
        CertificateFactory cf = CertificateFactory.getInstance("X.509");
        X509Certificate cert = (X509Certificate) cf.generateCertificate(new ByteArrayInputStream(read("/cert.pem")));
        X509Certificate cert2 = (X509Certificate) cf.generateCertificate(new ByteArrayInputStream(read("/cert.der")));
        System.out.println("cert " + cert.equals(cert2) + " " + cert.getType() + " " + cert.getVersion() + " " + cert.getSerialNumber().toString(16));
        System.out.println("cert subj=" + cert.getSubjectX500Principal().getName() + " iss=" + cert.getIssuerX500Principal().getName());
        System.out.println("cert alg=" + cert.getSigAlgName() + " " + cert.getSigAlgOID() + " pub=" + cert.getPublicKey().getAlgorithm());
        System.out.println("cert time=" + cert.getNotBefore().getTime() + "/" + cert.getNotAfter().getTime() + " der=" + cert.getEncoded().length + " tbs=" + cert.getTBSCertificate().length + " sig=" + cert.getSignature().length);
        System.out.println("cert bc=" + cert.getBasicConstraints() + " ku=" + (cert.getKeyUsage() == null));
        cert.verify(cert.getPublicKey());
        System.out.println("cert verify=true");
        Date valid = new Date((cert.getNotBefore().getTime() + cert.getNotAfter().getTime()) / 2);
        cert.checkValidity(valid);
        try { cert.checkValidity(new Date(0)); } catch (Exception e) { System.out.println("cert old=" + err(e)); }
        try { cert.checkValidity(new Date(cert.getNotAfter().getTime() + 100000)); } catch (Exception e) { System.out.println("cert future=" + err(e)); }

        X500Principal needed = new X500Principal("CN=Test,O=Example,C=US");
        System.out.println("x500 eq=" + needed.equals(cert.getSubjectX500Principal()) + " " + needed.getName() + " " + needed.getEncoded().length + " rfc=" + cert.getSubjectX500Principal().getName("RFC2253"));

        X509Certificate sanCert = (X509Certificate) cf.generateCertificate(new ByteArrayInputStream(read("/san.pem")));
        ArrayList<String> san = new ArrayList<>();
        for (List<?> l : sanCert.getSubjectAlternativeNames()) san.add(l.get(0) + ":" + l.get(1));
        Collections.sort(san);
        System.out.println("san=" + san);

        byte[] two = new byte[read("/cert.der").length * 2];
        byte[] one = read("/cert.der");
        System.arraycopy(one, 0, two, 0, one.length);
        System.arraycopy(one, 0, two, one.length, one.length);
        Collection<? extends java.security.cert.Certificate> certs = cf.generateCertificates(new ByteArrayInputStream(two));
        System.out.println("certs=" + certs.size());

        // KeyStore reading and writing
        KeyStore p12 = KeyStore.getInstance("PKCS12");
        p12.load(new ByteArrayInputStream(read("/store.p12")), "changeit".toCharArray());
        System.out.println("p12 " + p12.size() + " " + p12.getType() + " " + p12.getProvider().getName() + " " + p12.isKeyEntry("test") + " " + p12.isCertificateEntry("test"));
        X509Certificate pcert = (X509Certificate) p12.getCertificate("test");
        System.out.println("p12 cert=" + pcert.getSubjectX500Principal().getName() + " " + pcert.getSigAlgName() + " " + pcert.getEncoded().length);
        Key pkey = p12.getKey("test", "changeit".toCharArray());
        System.out.println("p12 key=" + pkey.getAlgorithm() + " " + pkey.getFormat() + " " + pkey.getEncoded().length + " chain=" + p12.getCertificateChain("test").length);
        Signature pv2 = Signature.getInstance("SHA256withRSA");
        pv2.initVerify(pcert.getPublicKey());
        pv2.update("store".getBytes("UTF-8"));
        Signature ps2 = Signature.getInstance("SHA256withRSA");
        ps2.initSign((PrivateKey) pkey);
        ps2.update("store".getBytes("UTF-8"));
        System.out.println("p12 sign=" + pv2.verify(ps2.sign()));

        KeyStore jks = KeyStore.getInstance("JKS");
        jks.load(new ByteArrayInputStream(read("/store.jks")), "changeit".toCharArray());
        Key jkey = jks.getKey("test", "changeit".toCharArray());
        X509Certificate jcert = (X509Certificate) jks.getCertificate("test");
        System.out.println("jks " + jks.size() + " " + jks.getType() + " " + jkey.getAlgorithm() + " " + jkey.getFormat() + " " + jkey.getEncoded().length + " " + jks.getCertificateChain("test").length);
        Signature jv = Signature.getInstance("SHA256withECDSA");
        jv.initVerify(jcert.getPublicKey());
        jv.update("jks".getBytes("UTF-8"));
        Signature js = Signature.getInstance("SHA256withECDSA");
        js.initSign((PrivateKey) jkey);
        js.update("jks".getBytes("UTF-8"));
        System.out.println("jks sign=" + jv.verify(js.sign()));

        try { KeyStore.getInstance("JKS").load(new ByteArrayInputStream(read("/store.jks")), "wrong".toCharArray()); } catch (Exception e) { System.out.println("jks badpw=" + err(e)); }
        try { KeyStore.getInstance("PKCS12").load(new ByteArrayInputStream(read("/store.p12")), "wrong".toCharArray()); } catch (Exception e) { System.out.println("p12 badpw=" + err(e)); }

        for (String type : new String[]{"PKCS12", "JKS", "pkcs12"}) {
            KeyStore ks = KeyStore.getInstance(type);
            ks.load(null, "changeit".toCharArray());
            ks.setKeyEntry("alias1", pkey, "changeit".toCharArray(), p12.getCertificateChain("test"));
            ks.setCertificateEntry("trusted", pcert);
            ByteArrayOutputStream bout = new ByteArrayOutputStream();
            ks.store(bout, "changeit".toCharArray());
            KeyStore ks2 = KeyStore.getInstance(type);
            ks2.load(new ByteArrayInputStream(bout.toByteArray()), "changeit".toCharArray());
            ArrayList<String> al = new ArrayList<>();
            for (Enumeration<String> e = ks2.aliases(); e.hasMoreElements();) al.add(e.nextElement());
            Collections.sort(al);
            System.out.println("ks " + type + " size=" + ks2.size() + " aliases=" + al + " key=" + ks2.isKeyEntry("alias1") + " cert=" + ks2.isCertificateEntry("trusted") + " keyalg=" + ks2.getKey("alias1", "changeit".toCharArray()).getAlgorithm());
            ks2.deleteEntry("trusted");
            System.out.println("ks delete=" + ks2.size() + " " + ks2.containsAlias("trusted"));
        }
        System.out.println("ks default=" + KeyStore.getDefaultType() + " prov=" + KeyStore.getInstance("PKCS12").getProvider().getName());
        try { KeyStore.getInstance("Bogus"); } catch (Exception e) { System.out.println("ks bad=" + err(e)); }

        // Providers
        Provider[] provs = Security.getProviders();
        StringBuilder names = new StringBuilder();
        for (Provider p : provs) { if (names.length() > 0) names.append(','); names.append(p.getName()); }
        System.out.println("provs=" + provs.length + " " + names + " " + Security.getProvider("SunJCE").getName() + " " + (int) Security.getProvider("SunJCE").getVersion());
        System.out.println("prov " + MessageDigest.getInstance("SHA-256").getProvider().getName() + " " + Cipher.getInstance("AES/CBC/PKCS5Padding").getProvider().getName() + " " + Signature.getInstance("SHA256withRSA").getProvider().getName() + " " + Signature.getInstance("SHA256withECDSA").getProvider().getName() + " " + KeyPairGenerator.getInstance("EC").getProvider().getName() + " " + CertificateFactory.getInstance("X.509").getProvider().getName());
        System.out.println("filter " + Security.getProviders("Cipher.AES")[0].getName() + " " + Security.getProviders("Signature.SHA256withRSA")[0].getName() + " " + Security.getAlgorithms("KeyStore").contains("JKS") + " " + Security.getAlgorithms("MessageDigest").contains("SHA-256"));
        System.out.println("svc " + Security.getProvider("SunJCE").getService("Cipher", "AES").getAlgorithm() + " " + Security.getProvider("SunJCE").getService("Cipher", "AES").getType());
    }
}
