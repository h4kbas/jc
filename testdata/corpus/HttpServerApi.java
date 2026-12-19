import com.sun.net.httpserver.BasicAuthenticator;
import com.sun.net.httpserver.Filter;
import com.sun.net.httpserver.HttpContext;
import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpHandler;
import com.sun.net.httpserver.HttpServer;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.URL;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

// HttpServerApi.java covers com.sun.net.httpserver: context routing, filters,
// request/response headers and bodies, BasicAuthenticator and HttpURLConnection.
public class HttpServerApi {
  static String read(InputStream in) throws IOException {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[256];
    int n;
    while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
    in.close();
    return new String(out.toByteArray(), "UTF-8");
  }

  public static void main(String[] args) throws Exception {
    HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
    ExecutorService pool = Executors.newFixedThreadPool(2);
    server.setExecutor(pool);
    final int[] initCount = new int[1];
    server.createContext("/echo", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        String body = read(ex.getRequestBody());
        String out = ex.getRequestMethod() + "|" + ex.getRequestURI().getPath()
            + "|" + ex.getRequestURI().getQuery()
            + "|" + ex.getRequestHeaders().getFirst("X-Test")
            + "|" + body;
        ex.getResponseHeaders().add("X-Method", ex.getRequestMethod());
        byte[] b = out.getBytes("UTF-8");
        ex.sendResponseHeaders(201, b.length);
        ex.getResponseBody().write(b);
        ex.close();
      }
    }, new Filter() {
      String state = "init";
      public void init(HttpContext ctx) { state = "ready"; initCount[0]++; }
      public void doFilter(HttpExchange ex, Chain chain) throws IOException {
        ex.getResponseHeaders().set("X-Filter", state);
        chain.doFilter(ex);
      }
      public void destroy() {}
    });
    HttpContext secret = server.createContext("/secret", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        String out = "principal=" + ex.getPrincipal().getName();
        byte[] b = out.getBytes("UTF-8");
        ex.sendResponseHeaders(200, b.length);
        ex.getResponseBody().write(b);
        ex.close();
      }
    });
    secret.setAuthenticator(new BasicAuthenticator("realm") {
      protected boolean checkCredentials(String user, String pass) {
        return user.equals("u") && pass.equals("p");
      }
    });
    server.start();
    int port = server.getAddress().getPort();

    HttpURLConnection post = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/echo?x=1").openConnection();
    post.setRequestMethod("POST");
    post.setDoOutput(true);
    post.setRequestProperty("X-Test", "abc");
    post.getOutputStream().write("hello".getBytes("UTF-8"));
    post.getOutputStream().close();
    System.out.println("post=" + post.getResponseCode() + ","
        + post.getHeaderField("X-Method") + "," + post.getHeaderField("X-Filter"));
    System.out.println("body=" + read(post.getInputStream()));
    post.disconnect();

    HttpURLConnection missing = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/missing").openConnection();
    System.out.println("missing=" + missing.getResponseCode());
    missing.disconnect();

    HttpURLConnection denied = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/secret").openConnection();
    System.out.println("denied=" + denied.getResponseCode()
        + "," + (denied.getHeaderField("WWW-Authenticate") != null));
    denied.disconnect();

    HttpURLConnection allowed = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/secret").openConnection();
    allowed.setRequestProperty("Authorization", "Basic dTpw");
    System.out.println("allowed=" + allowed.getResponseCode() + ","
        + read(allowed.getInputStream()));
    allowed.disconnect();

    server.removeContext(secret);
    HttpURLConnection gone = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/secret").openConnection();
    gone.setRequestProperty("Authorization", "Basic dTpw");
    System.out.println("removed=" + gone.getResponseCode());
    gone.disconnect();

    System.out.println("filterInit=" + initCount[0] + ",protocol=" + server.getProtocol());
    server.stop(0);
    pool.shutdown();
  }
}
