import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;

// HttpBasics.java covers the HTTP client subset: URL parsing,
// HttpURLConnection status/headers/body, URL.openStream and InetAddress.
public class HttpBasics {
  public static void main(String[] a) throws Exception {
    final ServerSocket server = new ServerSocket(0);
    final int port = server.getLocalPort();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 2; i++) {
          Socket s = server.accept();
          BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream()));
          String line = in.readLine();
          while (true) {
            String h = in.readLine();
            if (h == null || h.isEmpty()) break;
          }
          String body = "{\"path\":\"" + line + "\"}";
          OutputStream out = s.getOutputStream();
          String resp = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
              + body.length() + "\r\nConnection: close\r\n\r\n" + body;
          out.write(resp.getBytes("UTF-8"));
          out.flush();
          s.close();
          }
        } catch (Exception e) {
          System.out.println("server error " + e);
        }
      }
    });
    worker.start();

    URL url = new URL("http://127.0.0.1:" + port + "/hello?x=1");
    System.out.println("url=" + url.getProtocol() + "://" + url.getHost() + url.getPath()
        + "?" + url.getQuery() + " port=" + (url.getPort() > 0) + " default=" + url.getDefaultPort());
    HttpURLConnection conn = (HttpURLConnection) url.openConnection();
    conn.setRequestMethod("GET");
    conn.setConnectTimeout(2000);
    conn.setReadTimeout(2000);
    System.out.println("code=" + conn.getResponseCode() + " msg=" + conn.getResponseMessage());
    System.out.println("type=" + conn.getHeaderField("Content-Type")
        + " len=" + conn.getContentLength());
    BufferedReader reader = new BufferedReader(new InputStreamReader(conn.getInputStream()));
    System.out.println("body=" + reader.readLine());
    reader.close();
    conn.disconnect();

    BufferedReader direct = new BufferedReader(new InputStreamReader(new URL("http://127.0.0.1:" + port + "/direct").openStream()));
    System.out.println("direct=" + direct.readLine());
    direct.close();
    worker.join();
    server.close();

    InetAddress addr = InetAddress.getByName("127.0.0.1");
    System.out.println("inet=" + addr.getHostAddress() + " loop=" + addr.isLoopbackAddress());
  }
}
