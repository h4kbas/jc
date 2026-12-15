// HttpRedirects.java covers HttpURLConnection redirect following, 4xx error
// streams and the URLConnection/HttpURLConnection getter/setter surface.
import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;
import java.net.URLConnection;
import java.util.List;
import java.util.Map;

public class HttpRedirects {
  static String readAll(BufferedReader r) throws Exception {
    String line = r.readLine();
    return line == null ? "" : line;
  }

  static String request(BufferedReader r, StringBuilder log) throws Exception {
    String line = r.readLine();
    String h;
    int len = 0;
    String xtest = "-";
    while ((h = r.readLine()) != null && h.length() > 0) {
      if (h.startsWith("Content-Length:")) len = Integer.parseInt(h.substring(15).trim());
      if (h.startsWith("X-Test:")) xtest = h.substring(7).trim();
    }
    StringBuilder body = new StringBuilder();
    for (int i = 0; i < len; i++) body.append((char) r.read());
    log.append(line).append("|").append(xtest).append("|").append(body).append("\n");
    return line == null ? "" : line;
  }

  public static void main(String[] a) throws Exception {
    final ServerSocket server = new ServerSocket(0);
    final int port = server.getLocalPort();
    final StringBuilder log = new StringBuilder();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 8; i++) {
            Socket s = server.accept();
            BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
            String line = request(r, log);
            String path = line.split(" ")[1];
            OutputStream os = s.getOutputStream();
            if (path.equals("/start")) {
              os.write("HTTP/1.1 302 Found\r\nLocation: /final?x=1\r\nContent-Length: 0\r\n\r\n"
                  .getBytes("UTF-8"));
            } else if (path.equals("/final?x=1")) {
              os.write(("HTTP/1.1 200 OK\r\nX-Multi: one\r\nX-Multi: two\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n\r\nfinal")
                  .getBytes("UTF-8"));
            } else if (path.equals("/post302")) {
              os.write("HTTP/1.1 302 Found\r\nLocation: /dest\r\nContent-Length: 0\r\n\r\n"
                  .getBytes("UTF-8"));
            } else if (path.equals("/dest")) {
              os.write("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\ndest".getBytes("UTF-8"));
            } else if (path.equals("/post307")) {
              os.write("HTTP/1.1 307 Temporary Redirect\r\nLocation: /put\r\nContent-Length: 0\r\n\r\n"
                  .getBytes("UTF-8"));
            } else if (path.equals("/put")) {
              os.write("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nput".getBytes("UTF-8"));
            } else if (path.equals("/nofollow")) {
              os.write("HTTP/1.1 302 Found\r\nLocation: /never\r\nContent-Length: 5\r\n\r\nredir"
                  .getBytes("UTF-8"));
            } else if (path.equals("/notfound")) {
              os.write("HTTP/1.1 404 Not Found\r\nContent-Type: application/octet-stream\r\nContent-Length: 7\r\n\r\nmissing"
                  .getBytes("UTF-8"));
            }
            os.flush();
            s.close();
          }
        } catch (Exception e) {
          System.out.println("server error " + e);
        }
      }
    });
    worker.start();

    URL start = new URL("http://127.0.0.1:" + port + "/start");
    HttpURLConnection get = (HttpURLConnection) start.openConnection();
    get.setRequestProperty("X-Test", "keep");
    get.setConnectTimeout(1234);
    get.setReadTimeout(2345);
    System.out.println("get code=" + get.getResponseCode() + " url=" + get.getURL().getPath()
        + "?" + get.getURL().getQuery() + " method=" + get.getRequestMethod());
    System.out.println("get headers=" + get.getHeaderField("X-Multi")
        + " key1=" + get.getHeaderFieldKey(1) + " f1=" + get.getHeaderField(1)
        + " key2=" + get.getHeaderFieldKey(2) + " f2=" + get.getHeaderField(2)
        + " f0=" + get.getHeaderField(0));
    Map<String, List<String>> fields = get.getHeaderFields();
    List<String> multi = fields.get("X-Multi");
    System.out.println("fields=" + multi.size() + ":" + multi.get(0) + "," + multi.get(1));
    System.out.println("get body=" + readAll(new BufferedReader(new InputStreamReader(get.getInputStream(), "UTF-8"))));
    System.out.println("cfg=" + get.getConnectTimeout() + "," + get.getReadTimeout() + ","
        + get.getDoInput() + "," + get.getDoOutput() + "," + get.getUseCaches() + ","
        + get.getAllowUserInteraction() + "," + get.getContentType() + ","
        + get.getContentLength() + "," + get.getContentLengthLong());

    HttpURLConnection post = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/post302").openConnection();
    post.setRequestMethod("POST");
    post.setDoOutput(true);
    post.setRequestProperty("X-Test", "drop");
    OutputStream po = post.getOutputStream();
    po.write("data".getBytes("UTF-8"));
    po.close();
    System.out.println("post302=" + post.getResponseCode() + " url=" + post.getURL().getPath()
        + " body=" + readAll(new BufferedReader(new InputStreamReader(post.getInputStream(), "UTF-8"))));

    HttpURLConnection keep = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/post307").openConnection();
    keep.setRequestMethod("POST");
    keep.setDoOutput(true);
    keep.setRequestProperty("X-Test", "stay");
    OutputStream ko = keep.getOutputStream();
    ko.write("payload".getBytes("UTF-8"));
    ko.close();
    System.out.println("post307=" + keep.getResponseCode() + " url=" + keep.getURL().getPath()
        + " body=" + readAll(new BufferedReader(new InputStreamReader(keep.getInputStream(), "UTF-8"))));

    HttpURLConnection nofollow = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/nofollow").openConnection();
    nofollow.setInstanceFollowRedirects(false);
    System.out.println("nofollow=" + nofollow.getResponseCode() + " url=" + nofollow.getURL().getPath()
        + " follow=" + nofollow.getInstanceFollowRedirects() + " body="
        + readAll(new BufferedReader(new InputStreamReader(nofollow.getInputStream(), "UTF-8"))));

    HttpURLConnection missing = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/notfound").openConnection();
    missing.setRequestProperty("X-Test", "req");
    missing.setUseCaches(false);
    missing.setAllowUserInteraction(true);
    Map<String, List<String>> reqProps = missing.getRequestProperties();
    System.out.println("reqProps=" + reqProps.size() + ":" + reqProps.get("X-Test").get(0));
    System.out.println("404=" + missing.getResponseCode() + " msg=" + missing.getResponseMessage()
        + " req=" + missing.getRequestProperty("X-Test") + " cache=" + missing.getUseCaches()
        + " interact=" + missing.getAllowUserInteraction()
        + " cl=" + missing.getHeaderFieldInt("Content-Length", -9)
        + " cll=" + missing.getHeaderFieldLong("Content-Length", -9L)
        + " date=" + missing.getHeaderFieldDate("Missing", -5L));
    System.out.println("error=" + readAll(new BufferedReader(new InputStreamReader(missing.getErrorStream(), "UTF-8"))));
    try {
      missing.getInputStream();
      System.out.println("404 input=unexpected");
    } catch (IOException e) {
      System.out.println("404 input=" + e.getClass().getSimpleName());
    }

    worker.join();
    server.close();
    System.out.print(log.toString());

    URL base = new URL("http://h:8080/a/b/c?x=1#f");
    System.out.println("base=" + base + " port=" + base.getPort() + " file=" + base.getFile()
        + " path=" + base.getPath() + " query=" + base.getQuery() + " ref=" + base.getRef()
        + " auth=" + base.getAuthority());
    System.out.println("r1=" + new URL(base, "next") + " r2=" + new URL(base, "/root")
        + " r3=" + new URL(base, "../up") + " r4=" + new URL(base, "//other:99/z"));
    URL queryOnly = new URL("http://h?x=1");
    URL queryPort = new URL("http://h:81?x=1#f");
    System.out.println("qonly=" + queryOnly.getHost() + "|" + queryOnly.getFile() + "|"
        + queryOnly.getPath() + "|" + queryOnly.getQuery() + "|" + queryOnly);
    System.out.println("qport=" + queryPort.getHost() + "|" + queryPort.getPort() + "|"
        + queryPort.getFile() + "|" + queryPort.getQuery() + "|" + queryPort.getRef()
        + "|" + queryPort);
    URL relBase = new URL("http://h/a/b?x=1");
    System.out.println("rel=" + new URL(relBase, "") + "|" + new URL(relBase, "?y=2"));
    URL p1 = new URL("http", "host", "/p");
    URL p2 = new URL("http", "host", 99, "/p");
    System.out.println("parts=" + p1 + ":" + p1.getPort() + "," + p2 + ":" + p2.getPort()
        + " same=" + new URL("http://h/a").sameFile(new URL("http://h:80/a"))
        + " eq=" + new URL("http://h/a").equals(new URL("http://h:80/a")));
    System.out.println("follow=" + HttpURLConnection.getFollowRedirects() + "->");
    HttpURLConnection.setFollowRedirects(false);
    System.out.println("followNow=" + HttpURLConnection.getFollowRedirects());
    HttpURLConnection.setFollowRedirects(true);
    System.out.println("followBack=" + HttpURLConnection.getFollowRedirects());
    URLConnection.setDefaultAllowUserInteraction(true);
    HttpURLConnection defaultInteraction =
        (HttpURLConnection) new URL("http://127.0.0.1:1/").openConnection();
    System.out.println("defaultInteraction=" + defaultInteraction.getAllowUserInteraction());
    URLConnection.setDefaultAllowUserInteraction(false);
    System.out.println("defaultInteractionOff="
        + new URL("http://127.0.0.1:1/").openConnection().getAllowUserInteraction());
  }
}
