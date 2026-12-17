// TlsJsse.java covers JSSE TLS sockets/engines, trust/key stores and HTTPS.
import java.io.BufferedReader;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.PrintWriter;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;
import java.nio.ByteBuffer;
import java.security.KeyStore;
import java.security.Principal;
import java.security.cert.Certificate;
import java.security.cert.X509Certificate;
import javax.net.ssl.HostnameVerifier;
import javax.net.ssl.KeyManagerFactory;
import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLEngine;
import javax.net.ssl.SSLEngineResult;
import javax.net.ssl.SSLServerSocket;
import javax.net.ssl.SSLSession;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;
import javax.net.ssl.TrustManagerFactory;
import javax.net.ssl.X509KeyManager;
import javax.net.ssl.X509TrustManager;

public class TlsJsse {
  static final String PROTO = "TLSv1.2";
  static final String CIPHER = "TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256";

  static byte[] read(String res) throws Exception {
    InputStream in = TlsJsse.class.getResourceAsStream(res);
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    byte[] buf = new byte[4096];
    int n;
    while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
    in.close();
    return b.toByteArray();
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
    X509Certificate[] issuers = ((X509TrustManager) tmf.getTrustManagers()[0]).getAcceptedIssuers();
    System.out.println("stores km=" + kmf.getKeyManagers().length + " tm=" + tmf.getTrustManagers().length
        + " issuers=" + issuers.length + " ca=" + issuers[0].getSubjectX500Principal().getName());
    SSLContext ctx = SSLContext.getInstance(PROTO);
    ctx.init(kmf.getKeyManagers(), tmf.getTrustManagers(), null);
    return ctx;
  }

  static SSLSocket configure(SSLSocket s) {
    s.setEnabledProtocols(new String[]{PROTO});
    s.setEnabledCipherSuites(new String[]{CIPHER});
    return s;
  }

  static String tmCheck(X509TrustManager tm, X509Certificate[] chain, boolean server) {
    try {
      if (server) tm.checkServerTrusted(chain, "RSA");
      else tm.checkClientTrusted(chain, "RSA");
      return "ok";
    } catch (Throwable t) {
      return t.getClass().getSimpleName();
    }
  }

  static void testTrustManager() throws Exception {
    KeyStore ks = KeyStore.getInstance("PKCS12");
    ks.load(new ByteArrayInputStream(read("/server.p12")), "changeit".toCharArray());
    X509Certificate[] chain = (X509Certificate[]) ks.getCertificateChain("server");
    KeyStore ts = KeyStore.getInstance("JKS");
    ts.load(new ByteArrayInputStream(read("/trust.jks")), "changeit".toCharArray());
    TrustManagerFactory tmf = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
    tmf.init(ts);
    X509TrustManager tm = (X509TrustManager) tmf.getTrustManagers()[0];
    KeyStore empty = KeyStore.getInstance("JKS");
    empty.load(null, "changeit".toCharArray());
    TrustManagerFactory emptyTmf = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
    emptyTmf.init(empty);
    X509TrustManager emptyTm = (X509TrustManager) emptyTmf.getTrustManagers()[0];
    System.out.println("tm server=" + tmCheck(tm, chain, true)
        + " client=" + tmCheck(tm, chain, false)
        + " null=" + tmCheck(tm, null, true)
        + " empty=" + tmCheck(tm, new X509Certificate[0], true)
        + " nullClient=" + tmCheck(tm, null, false)
        + " emptyClient=" + tmCheck(tm, new X509Certificate[0], false)
        + " untrusted=" + tmCheck(emptyTm, chain, true));
  }

  static void testUninitializedContext() throws Exception {
    SSLContext fresh = SSLContext.getInstance("TLS");
    String[] results = new String[4];
    try { fresh.getSocketFactory(); results[0] = "ok"; }
    catch (Throwable t) { results[0] = t.getClass().getSimpleName(); }
    try { fresh.getServerSocketFactory(); results[1] = "ok"; }
    catch (Throwable t) { results[1] = t.getClass().getSimpleName(); }
    try { fresh.createSSLEngine(); results[2] = "ok"; }
    catch (Throwable t) { results[2] = t.getClass().getSimpleName(); }
    try { fresh.getSupportedSSLParameters(); results[3] = "ok"; }
    catch (Throwable t) { results[3] = t.getClass().getSimpleName(); }
    System.out.println("ctx uninit sf=" + results[0] + " ssf=" + results[1]
        + " engine=" + results[2] + " params=" + results[3]);
  }

  static void testKeyManager() throws Exception {
    KeyStore ks = KeyStore.getInstance("PKCS12");
    ks.load(new ByteArrayInputStream(read("/server.p12")), "changeit".toCharArray());
    KeyManagerFactory kmf = KeyManagerFactory.getInstance(KeyManagerFactory.getDefaultAlgorithm());
    kmf.init(ks, "changeit".toCharArray());
    X509KeyManager km = (X509KeyManager) kmf.getKeyManagers()[0];
    String[] aliases = km.getClientAliases("RSA", null);
    String chosen = km.chooseClientAlias(new String[]{"RSA"}, null, null);
    System.out.println("km aliases=" + aliases.length + " alias=" + aliases[0]
        + " chosen=" + chosen + " match=" + aliases[0].equals(chosen));
  }

  static void testSocket(final SSLContext ctx) throws Exception {
    final SSLServerSocket server = (SSLServerSocket) ctx.getServerSocketFactory().createServerSocket(0);
    server.setEnabledProtocols(new String[]{PROTO});
    server.setEnabledCipherSuites(new String[]{CIPHER});
    final int port = server.getLocalPort();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          SSLSocket s = configure((SSLSocket) server.accept());
          s.startHandshake();
          BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
          String line = in.readLine();
          PrintWriter out = new PrintWriter(new java.io.OutputStreamWriter(s.getOutputStream(), "UTF-8"));
          out.println("echo:" + line);
          out.flush();
          System.out.println("server proto=" + s.getSession().getProtocol()
              + " cipher=" + s.getSession().getCipherSuite());
          s.close();
        } catch (Exception e) {
          System.out.println("server err " + e.getClass().getSimpleName());
        }
      }
    });
    worker.start();
    SSLSocket client = configure((SSLSocket) ctx.getSocketFactory().createSocket("localhost", port));
    client.startHandshake();
    SSLSession sess = client.getSession();
    System.out.println("client proto=" + sess.getProtocol() + " cipher=" + sess.getCipherSuite()
        + " principal=" + sess.getPeerPrincipal().getName()
        + " certs=" + sess.getPeerCertificates().length);
    PrintWriter out = new PrintWriter(new java.io.OutputStreamWriter(client.getOutputStream(), "UTF-8"));
    out.println("ping");
    out.flush();
    BufferedReader in = new BufferedReader(new InputStreamReader(client.getInputStream(), "UTF-8"));
    System.out.println("reply=" + in.readLine());
    client.close();
    worker.join();
    server.close();
    SSLSocketFactory def = (SSLSocketFactory) SSLSocketFactory.getDefault();
    System.out.println("default sf=" + (def != null) + " supported=" + (def.getSupportedCipherSuites().length > 0)
        + " protocols=" + java.util.Arrays.asList(SSLContext.getDefault().getSupportedSSLParameters().getProtocols()).contains(PROTO));
  }

  static void testMtls(final SSLContext ctx) throws Exception {
    final SSLServerSocket server = (SSLServerSocket) ctx.getServerSocketFactory().createServerSocket(0);
    server.setEnabledProtocols(new String[]{PROTO});
    server.setEnabledCipherSuites(new String[]{CIPHER});
    server.setNeedClientAuth(true);
    final int port = server.getLocalPort();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          SSLSocket s = configure((SSLSocket) server.accept());
          s.startHandshake();
          BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
          PrintWriter out = new PrintWriter(new java.io.OutputStreamWriter(s.getOutputStream(), "UTF-8"));
          Certificate[] slc = s.getSession().getLocalCertificates();
          Principal slp = s.getSession().getLocalPrincipal();
          System.out.println("mtls server peer=" + s.getSession().getPeerPrincipal().getName()
              + " local=" + (slc != null ? slc.length : -1)
              + " lp=" + (slp != null ? slp.getName() : "null"));
          out.println("mutual:" + in.readLine());
          out.flush();
          s.close();
        } catch (Exception e) {
          System.out.println("mtls server err " + e.getClass().getSimpleName());
        }
      }
    });
    worker.start();
    SSLSocket client = configure((SSLSocket) ctx.getSocketFactory().createSocket("localhost", port));
    client.startHandshake();
    PrintWriter out = new PrintWriter(new java.io.OutputStreamWriter(client.getOutputStream(), "UTF-8"));
    out.println("ok");
    out.flush();
    BufferedReader in = new BufferedReader(new InputStreamReader(client.getInputStream(), "UTF-8"));
    String mtlsReply = in.readLine();
    Certificate[] clc = client.getSession().getLocalCertificates();
    Principal clp = client.getSession().getLocalPrincipal();
    System.out.println("mtls reply=" + mtlsReply + " proto=" + client.getSession().getProtocol()
        + " local=" + (clc != null ? clc.length : -1)
        + " lp=" + (clp != null ? clp.getName() : "null"));
    client.close();
    worker.join();
    server.close();
  }

  static void testHttps(final SSLContext ctx) throws Exception {
    final SSLServerSocket server = (SSLServerSocket) ctx.getServerSocketFactory().createServerSocket(0);
    server.setEnabledProtocols(new String[]{PROTO});
    server.setEnabledCipherSuites(new String[]{CIPHER});
    server.setNeedClientAuth(true);
    final int port = server.getLocalPort();
    final StringBuilder log = new StringBuilder();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 2; i++) {
            SSLSocket s = configure((SSLSocket) server.accept());
            BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
            String line = r.readLine();
            String h;
            while ((h = r.readLine()) != null && h.length() > 0) {
            }
            log.append(line).append("\n");
            String body = "secure" + i;
            OutputStream os = s.getOutputStream();
            os.write(("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: " + body.length()
                + "\r\nConnection: close\r\n\r\n" + body).getBytes("UTF-8"));
            os.flush();
            s.close();
          }
        } catch (Exception e) {
          System.out.println("https server err " + e.getClass().getSimpleName());
        }
      }
    });
    worker.start();
    HttpsURLConnectionDefault.set(ctx);
    javax.net.ssl.HttpsURLConnection conn =
        (javax.net.ssl.HttpsURLConnection) new URL("https://localhost:" + port + "/secure?q=1").openConnection();
    conn.setConnectTimeout(5000);
    conn.setReadTimeout(5000);
    System.out.println("https code=" + conn.getResponseCode() + " type=" + conn.getContentType()
        + " len=" + conn.getContentLength());
    BufferedReader in = new BufferedReader(new InputStreamReader(conn.getInputStream(), "UTF-8"));
    System.out.println("https body=" + in.readLine());
    Certificate[] hlc = conn.getLocalCertificates();
    Principal hlp = conn.getLocalPrincipal();
    System.out.println("https cipher=" + conn.getCipherSuite()
        + " certs=" + conn.getServerCertificates().length
        + " cert=" + ((X509Certificate) conn.getServerCertificates()[0]).getSubjectX500Principal().getName()
        + " local=" + (hlc != null ? hlc.length : -1)
        + " lp=" + (hlp != null ? hlp.getName() : "null"));
    conn.disconnect();

    javax.net.ssl.HttpsURLConnection c2 =
        (javax.net.ssl.HttpsURLConnection) new URL("https://127.0.0.1:" + port + "/two").openConnection();
    c2.setSSLSocketFactory(ctx.getSocketFactory());
    c2.setHostnameVerifier(new HostnameVerifier() {
      public boolean verify(String host, SSLSession session) {
        return "127.0.0.1".equals(host);
      }
    });
    System.out.println("https ip=" + c2.getResponseCode() + " body="
        + new BufferedReader(new InputStreamReader(c2.getInputStream(), "UTF-8")).readLine()
        + " verify=" + c2.getHostnameVerifier().verify("127.0.0.1", null));
    c2.disconnect();
    worker.join();
    server.close();
    System.out.print("https log:\n" + log);
  }

  public static void testEngine(final SSLContext ctx) throws Exception {
    SSLEngine pre = ctx.createSSLEngine("localhost", 443);
    SSLSession preSession = pre.getSession();
    System.out.println("engine pre=" + (preSession != null)
        + " proto=" + preSession.getProtocol()
        + " cipher=" + preSession.getCipherSuite()
        + " app=" + (preSession.getApplicationBufferSize() > 0)
        + " hs=" + (pre.getHandshakeSession() == null));
    SSLEngine client = ctx.createSSLEngine("localhost", 443);
    SSLEngine server = ctx.createSSLEngine();
    client.setUseClientMode(true);
    server.setUseClientMode(false);
    client.setEnabledProtocols(new String[]{PROTO});
    server.setEnabledProtocols(new String[]{PROTO});
    client.setEnabledCipherSuites(new String[]{CIPHER});
    server.setEnabledCipherSuites(new String[]{CIPHER});
    ByteBuffer empty = ByteBuffer.allocate(0);
    client.beginHandshake();
    server.beginHandshake();
    for (int i = 0; i < 100; i++) {
      SSLEngineResult.HandshakeStatus ch = client.getHandshakeStatus();
      SSLEngineResult.HandshakeStatus sh = server.getHandshakeStatus();
      if (ch == SSLEngineResult.HandshakeStatus.NOT_HANDSHAKING
          && sh == SSLEngineResult.HandshakeStatus.NOT_HANDSHAKING) break;
      boolean progress = false;
      if (ch == SSLEngineResult.HandshakeStatus.NEED_TASK) {
        Runnable t;
        while ((t = client.getDelegatedTask()) != null) t.run();
        progress = true;
      }
      if (sh == SSLEngineResult.HandshakeStatus.NEED_TASK) {
        Runnable t;
        while ((t = server.getDelegatedTask()) != null) t.run();
        progress = true;
      }
      if (client.getHandshakeStatus() == SSLEngineResult.HandshakeStatus.NEED_WRAP) {
        ByteBuffer out = ByteBuffer.allocate(20000);
        SSLEngineResult r = client.wrap(empty, out);
        out.flip();
        if (r.bytesProduced() > 0) {
          server.unwrap(out, ByteBuffer.allocate(20000));
          progress = true;
        }
      }
      if (server.getHandshakeStatus() == SSLEngineResult.HandshakeStatus.NEED_WRAP) {
        ByteBuffer out = ByteBuffer.allocate(20000);
        SSLEngineResult r = server.wrap(empty, out);
        out.flip();
        if (r.bytesProduced() > 0) {
          client.unwrap(out, ByteBuffer.allocate(20000));
          progress = true;
        }
      }
      if (!progress) break;
    }
    System.out.println("engine client=" + client.getHandshakeStatus() + " proto="
        + client.getSession().getProtocol() + " cipher=" + client.getSession().getCipherSuite());
    System.out.println("engine server=" + server.getHandshakeStatus() + " proto="
        + server.getSession().getProtocol() + " cipher=" + server.getSession().getCipherSuite());
    ByteBuffer src = ByteBuffer.allocate(20000);
    ByteBuffer net = ByteBuffer.allocate(20000);
    ByteBuffer dst = ByteBuffer.allocate(20000);
    src.put("hello-engine".getBytes("UTF-8"));
    src.flip();
    SSLEngineResult wr = client.wrap(src, net);
    net.flip();
    SSLEngineResult ur = server.unwrap(net, dst);
    dst.flip();
    byte[] got = new byte[dst.remaining()];
    dst.get(got);
    System.out.println("engine wrap=" + wr.getStatus() + " " + wr.getHandshakeStatus()
        + " unwrap=" + ur.getStatus() + " " + ur.getHandshakeStatus()
        + " app=" + new String(got, "UTF-8"));
  }

  static class HttpsURLConnectionDefault {
    static void set(SSLContext ctx) { javax.net.ssl.HttpsURLConnection.setDefaultSSLSocketFactory(ctx.getSocketFactory()); }
  }

  public static void main(String[] args) throws Exception {
    final SSLContext ctx = context();
    testTrustManager();
    testUninitializedContext();
    testKeyManager();
    testSocket(ctx);
    testMtls(ctx);
    testHttps(ctx);
    testEngine(ctx);
  }
}
