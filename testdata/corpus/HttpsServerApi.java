// release: 21
import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpHandler;
import com.sun.net.httpserver.HttpsConfigurator;
import com.sun.net.httpserver.HttpsParameters;
import com.sun.net.httpserver.HttpsServer;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.InetSocketAddress;
import java.net.URL;
import java.security.KeyStore;
import java.util.concurrent.atomic.AtomicInteger;
import javax.net.ssl.HostnameVerifier;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.KeyManagerFactory;
import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSession;
import javax.net.ssl.TrustManagerFactory;

// HttpsServerApi.java covers HttpsServer, HttpsConfigurator/HttpsParameters
// and real TLS serving over the loopback interface.
public class HttpsServerApi {
  static final String PROTO = "TLSv1.2";
  static final String CIPHER = "TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256";

  static byte[] read(String res) throws Exception {
    InputStream in = HttpsServerApi.class.getResourceAsStream(res);
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    byte[] buf = new byte[4096];
    int n;
    while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
    in.close();
    return b.toByteArray();
  }

  static String readStream(InputStream in) throws Exception {
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    byte[] buf = new byte[4096];
    int n;
    while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
    in.close();
    return new String(b.toByteArray(), "UTF-8");
  }

  static SSLContext context() throws Exception {
    KeyStore ks = KeyStore.getInstance("PKCS12");
    ks.load(new ByteArrayInputStream(read("/server.p12")), "changeit".toCharArray());
    KeyManagerFactory kmf = KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm());
    kmf.init(ks, "changeit".toCharArray());
    KeyStore ts = KeyStore.getInstance("JKS");
    ts.load(new ByteArrayInputStream(read("/trust.jks")), "changeit".toCharArray());
    TrustManagerFactory tmf = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
    tmf.init(ts);
    SSLContext ctx = SSLContext.getInstance(PROTO);
    ctx.init(kmf.getKeyManagers(), tmf.getTrustManagers(), null);
    return ctx;
  }

  public static void main(String[] args) throws Exception {
    final SSLContext ctx = context();
    final AtomicInteger configured = new AtomicInteger();
    HttpsServer server = HttpsServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
    server.setHttpsConfigurator(new HttpsConfigurator(ctx) {
      public void configure(HttpsParameters params) {
        configured.incrementAndGet();
        SSLParameters p = getSSLContext().getDefaultSSLParameters();
        p.setProtocols(new String[]{PROTO});
        p.setCipherSuites(new String[]{CIPHER});
        params.setSSLParameters(p);
      }
    });
    server.createContext("/secure", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        String out = "secure:" + ex.getRequestURI().getQuery() + ":" + ex.getProtocol();
        byte[] b = out.getBytes("UTF-8");
        ex.getResponseHeaders().set("X-TLS", "yes");
        ex.sendResponseHeaders(200, b.length);
        ex.getResponseBody().write(b);
        ex.close();
      }
    });
    server.start();
    int port = server.getAddress().getPort();
    HttpsURLConnection conn = (HttpsURLConnection) new URL(
        "https://127.0.0.1:" + port + "/secure?q=1").openConnection();
    conn.setSSLSocketFactory(ctx.getSocketFactory());
    conn.setHostnameVerifier(new HostnameVerifier() {
      public boolean verify(String host, SSLSession session) { return true; }
    });
    conn.setConnectTimeout(5000);
    conn.setReadTimeout(5000);
    System.out.println("https=" + conn.getResponseCode() + ","
        + conn.getHeaderField("X-TLS") + "," + readStream(conn.getInputStream())
        + ",configured=" + configured.get());
    conn.disconnect();
    server.stop(0);
  }
}
