// HttpProxy.java covers system proxy properties (http.proxyHost/Port,
// http.nonProxyHosts), explicit Proxy construction and Proxy.NO_PROXY.
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.Proxy;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;

public class HttpProxy {
  static String readAll(BufferedReader r) throws Exception {
    String line = r.readLine();
    return line == null ? "" : line;
  }

  static void respond(Socket s, String body) throws Exception {
    OutputStream os = s.getOutputStream();
    os.write(("HTTP/1.1 200 OK\r\nContent-Length: " + body.length() + "\r\n\r\n" + body)
        .getBytes("UTF-8"));
    os.flush();
    s.close();
  }

  static String readRequestLine(Socket s, StringBuilder log, boolean logHost) throws Exception {
    BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
    String line = r.readLine();
    String host = "-";
    String h;
    while ((h = r.readLine()) != null && h.length() > 0) {
      if (h.startsWith("Host:")) host = h.substring(5).trim();
    }
    log.append(line);
    if (logHost) log.append("|host=").append(host);
    log.append("\n");
    return line;
  }

  public static void main(String[] a) throws Exception {
    final ServerSocket proxyServer = new ServerSocket(0);
    final ServerSocket targetServer = new ServerSocket(0);
    final int proxyPort = proxyServer.getLocalPort();
    final int targetPort = targetServer.getLocalPort();
    final StringBuilder proxyLog = new StringBuilder();
    final StringBuilder targetLog = new StringBuilder();

    Thread proxyThread = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 2; i++) {
            Socket s = proxyServer.accept();
            String line = readRequestLine(s, proxyLog, true);
            respond(s, line.contains("/hello") ? "via-proxy" : "explicit");
          }
        } catch (Exception e) {
          System.out.println("proxy error " + e);
        }
      }
    });
    Thread targetThread = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 2; i++) {
            Socket s = targetServer.accept();
            String line = readRequestLine(s, targetLog, false);
            respond(s, line.contains("/direct") ? "direct1" : "direct2");
          }
        } catch (Exception e) {
          System.out.println("target error " + e);
        }
      }
    });
    proxyThread.start();
    targetThread.start();

    System.setProperty("http.proxyHost", "127.0.0.1");
    System.setProperty("http.proxyPort", String.valueOf(proxyPort));
    HttpURLConnection via = (HttpURLConnection) new URL("http://proxy-target.test:8081/hello?x=1").openConnection();
    System.out.println("system proxy=" + via.getResponseCode() + " body="
        + readAll(new BufferedReader(new InputStreamReader(via.getInputStream(), "UTF-8")))
        + " using=" + via.usingProxy());

    Proxy explicit = new Proxy(Proxy.Type.HTTP, new InetSocketAddress("127.0.0.1", proxyPort));
    HttpURLConnection ep = (HttpURLConnection) new URL("http://explicit.test/path")
        .openConnection(explicit);
    System.out.println("explicit proxy=" + ep.getResponseCode() + " body="
        + readAll(new BufferedReader(new InputStreamReader(ep.getInputStream(), "UTF-8")))
        + " using=" + ep.usingProxy() + " type=" + explicit.type()
        + " addrOk=" + (((InetSocketAddress) explicit.address()).getPort() > 0));

    System.setProperty("http.nonProxyHosts", "127.0.0.1|localhost");
    HttpURLConnection bypass = (HttpURLConnection) new URL("http://127.0.0.1:" + targetPort + "/direct")
        .openConnection();
    System.out.println("nonproxy=" + bypass.getResponseCode() + " body="
        + readAll(new BufferedReader(new InputStreamReader(bypass.getInputStream(), "UTF-8")))
        + " using=" + bypass.usingProxy());

    System.clearProperty("http.nonProxyHosts");
    HttpURLConnection noProxy = (HttpURLConnection) new URL("http://127.0.0.1:" + targetPort + "/noproxy")
        .openConnection(Proxy.NO_PROXY);
    System.out.println("no_proxy=" + noProxy.getResponseCode() + " body="
        + readAll(new BufferedReader(new InputStreamReader(noProxy.getInputStream(), "UTF-8")))
        + " using=" + noProxy.usingProxy());

    proxyThread.join();
    targetThread.join();
    proxyServer.close();
    targetServer.close();
    System.out.print("proxy log:\n" + proxyLog);
    System.out.print("target log:\n" + targetLog);

    System.out.println("prop old=" + System.setProperty("x.jc", "one") + " next="
        + System.setProperty("x.jc", "two") + " cleared=" + System.clearProperty("x.jc")
        + " after=" + System.getProperty("x.jc", "none"));
    System.clearProperty("http.proxyHost");
    System.clearProperty("http.proxyPort");
    System.out.println("proxy cleared=" + System.getProperty("http.proxyHost", "none"));
  }
}
