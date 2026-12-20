// release: 21
import com.sun.net.httpserver.BasicAuthenticator;
import com.sun.net.httpserver.Filter;
import com.sun.net.httpserver.HttpContext;
import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.Headers;
import com.sun.net.httpserver.HttpHandler;
import com.sun.net.httpserver.HttpServer;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.URL;
import java.util.Arrays;
import java.util.concurrent.Executor;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicInteger;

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
    Headers headers = new Headers();
    headers.add("X-A", "1");
    headers.add("X-A", "2");
    headers.add("X-B", "3");
    Headers headersCopy = new Headers();
    headersCopy.putAll(headers);
    System.out.println("headers=" + headers.containsValue(Arrays.asList("1", "2"))
        + "," + headers.containsValue(Arrays.asList("2", "1"))
        + "," + headersCopy.equals(headers) + "," + headers.equals(headersCopy));
    headersCopy.add("x-c", "4");
    System.out.println("headersExtra=" + headers.equals(headersCopy));
    headersCopy.remove("x-c");
    headersCopy.set("X-A", "2");
    System.out.println("headersChanged=" + headers.equals(headersCopy));

    HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
    ExecutorService pool = Executors.newFixedThreadPool(2);
    server.setExecutor(pool);
    HttpContext echo = server.createContext("/echo", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        String body = read(ex.getRequestBody());
        String out = ex.getRequestMethod() + "|" + ex.getRequestURI().getPath()
            + "|" + ex.getRequestURI().getQuery()
            + "|" + ex.getRequestHeaders().getFirst("X-Test")
            + "|" + body + "|" + ex.getProtocol();
        ex.getResponseHeaders().add("X-Method", ex.getRequestMethod());
        byte[] b = out.getBytes("UTF-8");
        ex.sendResponseHeaders(201, b.length);
        ex.getResponseBody().write(b);
        ex.close();
      }
    });
    echo.getFilters().add(new Filter() {
      public String description() { return "test"; }
      public void doFilter(HttpExchange ex, Chain chain) throws IOException {
        ex.getResponseHeaders().set("X-Filter", "active");
        chain.doFilter(ex);
      }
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
      public boolean checkCredentials(String user, String pass) {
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

    System.out.println("filters=" + echo.getFilters().size());
    server.stop(0);
    pool.shutdown();

    final AtomicInteger dispatches = new AtomicInteger();
    HttpServer quick = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0, "/quick",
        new HttpHandler() {
          public void handle(HttpExchange ex) throws IOException {
            byte[] b = "quick".getBytes("UTF-8");
            ex.sendResponseHeaders(200, b.length);
            ex.getResponseBody().write(b);
            ex.close();
          }
        },
        new Filter() {
          public String description() { return "quick-filter"; }
          public void doFilter(HttpExchange ex, Chain chain) throws IOException {
            ex.getResponseHeaders().set("X-Quick", "active");
            chain.doFilter(ex);
          }
        });
    quick.setExecutor(new Executor() {
      public void execute(Runnable r) {
        dispatches.incrementAndGet();
        Thread t = new Thread(r);
        t.start();
      }
    });
    quick.start();
    int quickPort = quick.getAddress().getPort();
    HttpURLConnection q = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + quickPort + "/quick").openConnection();
    System.out.println("quick=" + q.getResponseCode() + ","
        + read(q.getInputStream()) + "," + q.getHeaderField("X-Quick")
        + "," + (dispatches.get() > 0));
    q.disconnect();
    quick.stop(0);
  }
}
