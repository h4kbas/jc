// release: 11
import java.io.*;
import java.net.*;
import java.net.http.*;
import java.nio.charset.StandardCharsets;
import java.time.Duration;
import java.util.*;
import java.util.concurrent.CompletableFuture;

// HttpClientBasics.java covers java.net.http HttpClient sync/async requests,
// headers, body handlers/publishers, redirects, cookies, proxies and versions.
public class HttpClientBasics {
  static String readLine(InputStream in) throws Exception {
    StringBuilder sb = new StringBuilder();
    int c;
    while ((c = in.read()) >= 0) {
      if (c == '\n') break;
      if (c != '\r') sb.append((char) c);
    }
    return sb.length() == 0 && c < 0 ? null : sb.toString();
  }

  static void respond(OutputStream out, String status, String headers, String body) throws Exception {
    byte[] b = body.getBytes(StandardCharsets.UTF_8);
    String resp = "HTTP/1.1 " + status + "\r\n" + headers + "Content-Length: " + b.length
        + "\r\nConnection: close\r\n\r\n";
    out.write(resp.getBytes(StandardCharsets.UTF_8));
    out.write(b);
    out.flush();
  }

  public static void main(String[] args) throws Exception {
    final ServerSocket origin = new ServerSocket(0);
    final int port = origin.getLocalPort();
    final List<String> proxyLines = new ArrayList<String>();
    Thread server = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 12; i++) {
            Socket s = origin.accept();
            InputStream in = new BufferedInputStream(s.getInputStream());
            String line = readLine(in);
            String[] parts = line.split(" ");
            String method = parts[0];
            String path = parts[1];
            int len = 0;
            String xtest = "-";
            String cookie = "-";
            String h;
            while ((h = readLine(in)) != null && !h.isEmpty()) {
              if (h.startsWith("Content-Length:")) len = Integer.parseInt(h.substring(15).trim());
              if (h.startsWith("X-Test:")) xtest = h.substring(7).trim();
              if (h.startsWith("Cookie:")) cookie = h.substring(7).trim();
            }
            StringBuilder body = new StringBuilder();
            for (int k = 0; k < len; k++) body.append((char) in.read());
            OutputStream out = s.getOutputStream();
            if (path.equals("/hello")) {
              respond(out, "200 OK",
                  "Content-Type: text/plain; charset=UTF-8\r\nX-Multi: one\r\nX-Multi: two\r\n",
                  "hello world");
            } else if (path.equals("/echo")) {
              respond(out, "201 Created", "Content-Type: text/plain; charset=UTF-8\r\n",
                  method + "|" + path + "|" + xtest + "|" + body);
            } else if (path.equals("/redir")) {
              respond(out, "302 Found", "Location: /final\r\n", "");
            } else if (path.equals("/final")) {
              respond(out, "200 OK", "Content-Type: text/plain; charset=UTF-8\r\n", "final");
            } else if (path.equals("/cookie-set")) {
              respond(out, "200 OK", "Set-Cookie: sid=abc; Path=/\r\nContent-Type: text/plain\r\n", "set");
            } else if (path.equals("/cookie-check")) {
              respond(out, "200 OK", "Content-Type: text/plain\r\n", cookie);
            } else if (path.equals("/async")) {
              respond(out, "200 OK", "Content-Type: text/plain\r\n", "async-body");
            } else if (path.equals("/lines")) {
              respond(out, "200 OK", "Content-Type: text/plain; charset=UTF-8\r\n", "a\nb\n");
            } else if (path.equals("/direct")) {
              respond(out, "200 OK", "Content-Type: text/plain\r\n", "direct");
            } else {
              respond(out, "404 Not Found", "Content-Type: text/plain\r\n", "missing");
            }
            s.close();
          }
        } catch (Exception e) {
          System.out.println("server-error:" + e.getClass().getSimpleName());
        }
      }
    });
    server.start();

    HttpClient client = HttpClient.newBuilder()
        .connectTimeout(Duration.ofSeconds(2))
        .followRedirects(HttpClient.Redirect.NORMAL)
        .version(HttpClient.Version.HTTP_2)
        .build();
    System.out.println("client=" + client.version() + "|" + client.followRedirects()
        + "|" + client.connectTimeout().isPresent() + "|"
        + (client.sslContext() != null) + "|" + (client.sslParameters() != null));

    URI helloUri = URI.create("http://127.0.0.1:" + port + "/hello");
    HttpRequest get = HttpRequest.newBuilder(helloUri)
        .GET()
        .header("X-Test", "get-hdr")
        .timeout(Duration.ofSeconds(5))
        .build();
    System.out.println("req=" + get.method() + "|" + get.uri().getPath()
        + "|" + get.headers().firstValue("X-Test").orElse("-")
        + "|" + get.bodyPublisher().isPresent() + "|" + get.timeout().isPresent());
    HttpResponse<String> r1 = client.send(get, HttpResponse.BodyHandlers.ofString());
    System.out.println("get=" + r1.statusCode() + "|" + r1.body() + "|" + r1.uri().getPath()
        + "|" + r1.version() + "|" + r1.headers().firstValue("Content-Type").orElse("-"));
    System.out.println("multi=" + r1.headers().allValues("X-Multi").size()
        + "|" + r1.headers().allValues("X-Multi"));

    String payload = "body-data";
    HttpRequest post = HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/echo"))
        .header("X-Test", "post-hdr")
        .POST(HttpRequest.BodyPublishers.ofString(payload))
        .build();
    System.out.println("pub=" + post.bodyPublisher().isPresent() + "|"
        + post.bodyPublisher().get().contentLength());
    HttpResponse<String> r2 = client.send(post, HttpResponse.BodyHandlers.ofString());
    System.out.println("post=" + r2.statusCode() + "|" + r2.body());

    byte[] binary = "bin-body".getBytes(StandardCharsets.UTF_8);
    HttpRequest put = HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/echo"))
        .header("X-Test", "put-hdr")
        .PUT(HttpRequest.BodyPublishers.ofByteArray(binary, 0, 3))
        .build();
    HttpResponse<String> rPut = client.send(put, HttpResponse.BodyHandlers.ofString());
    System.out.println("put=" + rPut.statusCode() + "|" + rPut.body());
    HttpResponse<byte[]> r3 = client.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/redir")).GET().build(),
        HttpResponse.BodyHandlers.ofByteArray());
    System.out.println("redir=" + r3.statusCode() + "|"
        + new String(r3.body(), StandardCharsets.UTF_8) + "|" + r3.uri().getPath());

    HttpClient never = HttpClient.newBuilder().followRedirects(HttpClient.Redirect.NEVER).build();
    HttpResponse<String> r4 = never.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/redir")).GET().build(),
        HttpResponse.BodyHandlers.ofString());
    System.out.println("never=" + r4.statusCode() + "|" + r4.uri().getPath());

    CookieManager cookies = new CookieManager();
    HttpClient cookieClient = HttpClient.newBuilder().cookieHandler(cookies).build();
    HttpResponse<String> r5 = cookieClient.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/cookie-set")).GET().build(),
        HttpResponse.BodyHandlers.ofString());
    HttpResponse<String> r6 = cookieClient.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/cookie-check")).GET().build(),
        HttpResponse.BodyHandlers.ofString());
    System.out.println("cookie=" + r5.body() + "|" + r6.body() + "|"
        + cookies.getCookieStore().getCookies().size());

    CompletableFuture<HttpResponse<String>> af = client.sendAsync(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/async")).GET().build(),
        HttpResponse.BodyHandlers.ofString());
    HttpResponse<String> ar = af.get();
    System.out.println("async=" + ar.statusCode() + "|" + ar.body());

    HttpResponse<InputStream> streamResp = client.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/hello")).GET().build(),
        HttpResponse.BodyHandlers.ofInputStream());
    ByteArrayOutputStream baos = new ByteArrayOutputStream();
    InputStream respIn = streamResp.body();
    int b;
    while ((b = respIn.read()) >= 0) baos.write(b);
    System.out.println("stream=" + new String(baos.toByteArray(), StandardCharsets.UTF_8));

    HttpResponse<java.util.stream.Stream<String>> linesResp = client.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/lines")).GET().build(),
        HttpResponse.BodyHandlers.ofLines());
    List<String> lines = new ArrayList<String>();
    linesResp.body().forEach(v -> lines.add(v));
    System.out.println("lines=" + lines.size() + "|" + lines);

    HttpClient direct = HttpClient.newBuilder().proxy(HttpClient.Builder.NO_PROXY).build();
    HttpResponse<String> rDirect = direct.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/direct")).GET().build(),
        HttpResponse.BodyHandlers.ofString());
    System.out.println("direct=" + rDirect.statusCode() + "|" + rDirect.body());

    final ServerSocket proxy = new ServerSocket(0);
    final int proxyPort = proxy.getLocalPort();
    Thread proxyThread = new Thread(new Runnable() {
      public void run() {
        try {
          Socket s = proxy.accept();
          InputStream in = new BufferedInputStream(s.getInputStream());
          String first = readLine(in);
          proxyLines.add(first);
          String h;
          while ((h = readLine(in)) != null && !h.isEmpty()) { }
          respond(s.getOutputStream(), "200 OK", "Content-Type: text/plain\r\n", "via-proxy");
          s.close();
        } catch (Exception e) {
          System.out.println("proxy-error:" + e.getClass().getSimpleName());
        }
      }
    });
    proxyThread.start();
    HttpClient proxied = HttpClient.newBuilder()
        .proxy(ProxySelector.of(new InetSocketAddress("127.0.0.1", proxyPort))).build();
    HttpResponse<String> rp = proxied.send(
        HttpRequest.newBuilder(URI.create("http://target.example/via-proxy")).GET().build(),
        HttpResponse.BodyHandlers.ofString());
    proxyThread.join();
    proxy.close();
    System.out.println("proxy=" + rp.statusCode() + "|" + rp.body() + "|" + proxyLines);

    server.join();
    origin.close();
    System.out.println("values=" + HttpClient.Redirect.values().length + "|"
        + HttpClient.Version.valueOf("HTTP_1_1").ordinal() + "|"
        + HttpClient.Builder.NO_PROXY.select(helloUri));
  }
}
