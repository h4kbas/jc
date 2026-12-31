package android.net.http;

import java.security.cert.CertificateException;
import java.security.cert.X509Certificate;
import java.util.Arrays;
import java.util.List;
import javax.net.ssl.X509TrustManager;

/** Minimal Android X509TrustManagerExtensions stub for OkHttp tests. */
public class X509TrustManagerExtensions {
    public X509TrustManagerExtensions(X509TrustManager trustManager) {
    }

    public List<X509Certificate> checkServerTrusted(X509Certificate[] chain,
            String authType, String host) throws CertificateException {
        return Arrays.asList(chain);
    }
}
