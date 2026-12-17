import java.security.*;
import java.security.cert.*;
import java.util.*;
import javax.net.ssl.*;

// SecurityData.java covers bundled java.security properties and the default
// cacerts TrustManagerFactory trust anchors.
public class SecurityData {
    public static void main(String[] args) throws Exception {
        System.out.println("prov=" + Security.getProperty("security.provider.1") + "|"
                + Security.getProperty("security.provider.5") + "|"
                + Security.getProperty("security.provider.8"));
        System.out.println("config=" + Security.getProperty("keystore.type") + "|"
                + KeyStore.getDefaultType() + "|"
                + Security.getProperty("ssl.TrustManagerFactory.algorithm") + "|"
                + TrustManagerFactory.getDefaultAlgorithm());
        System.out.println("tls=" + Security.getProperty("jdk.tls.disabledAlgorithms").startsWith("SSLv3, TLSv1"));
        Security.setProperty("jc.securityData.test", "42");
        System.out.println("set=" + Security.getProperty("jc.securityData.test"));
        Security.setProperty("", "v");
        System.out.println("emptykey=" + Security.getProperty(""));

        TrustManagerFactory tmf = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
        tmf.init((KeyStore) null);
        TrustManager[] managers = tmf.getTrustManagers();
        X509TrustManager tm = (X509TrustManager) managers[0];
        X509Certificate[] anchors = tm.getAcceptedIssuers();
        int named = 0;
        for (X509Certificate c : anchors) {
            if (c.getSubjectX500Principal().getName().length() > 0) named++;
        }
        System.out.println("tmf=" + managers.length + "|" + (managers[0] instanceof X509TrustManager) + "|"
                + tmf.getAlgorithm() + "|" + (anchors.length > 50) + "|" + (named == anchors.length));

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
            tm.checkServerTrusted(null, "RSA");
        } catch (Throwable t) {
            nullChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String emptyChain = "unexpected";
        try {
            tm.checkServerTrusted(new X509Certificate[0], "RSA");
        } catch (Throwable t) {
            emptyChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String nullClientChain = "unexpected";
        try {
            tm.checkClientTrusted(null, "RSA");
        } catch (Throwable t) {
            nullClientChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        String emptyClientChain = "unexpected";
        try {
            tm.checkClientTrusted(new X509Certificate[0], "RSA");
        } catch (Throwable t) {
            emptyClientChain = t.getClass().getSimpleName() + ":" + t.getMessage();
        }
        System.out.println("chains=" + nullChain + "|" + emptyChain + "|"
                + nullClientChain + "|" + emptyClientChain);
    }
}
