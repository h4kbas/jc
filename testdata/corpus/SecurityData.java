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

        TrustManagerFactory tmf = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
        tmf.init((KeyStore) null);
        TrustManager[] managers = tmf.getTrustManagers();
        X509Certificate[] anchors = ((X509TrustManager) managers[0]).getAcceptedIssuers();
        int named = 0;
        for (X509Certificate c : anchors) {
            if (c.getSubjectX500Principal().getName().length() > 0) named++;
        }
        System.out.println("tmf=" + managers.length + "|" + (managers[0] instanceof X509TrustManager) + "|"
                + tmf.getAlgorithm() + "|" + (anchors.length > 50) + "|" + (named == anchors.length));
    }
}
