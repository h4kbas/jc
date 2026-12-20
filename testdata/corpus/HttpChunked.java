// HttpChunked.java covers chunked and fixed-length streaming request bodies,
// chunked response decoding and HEAD responses without a body.
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;

public class HttpChunked {
  static String readChunked(BufferedReader r) throws Exception {
    StringBuilder b = new StringBuilder();
    while (true) {
      String line = r.readLine();
      int semi = line.indexOf(';');
      if (semi >= 0) line = line.substring(0, semi);
      int n = Integer.parseInt(line.trim(), 16);
      if (n == 0) {
        while ((line = r.readLine()) != null && line.length() > 0) {
        }
        break;
      }
      for (int i = 0; i < n; i++) b.append((char) r.read());
      r.read();
      r.read();
    }
    return b.toString();
  }

  public static void main(String[] a) throws Exception {
    final ServerSocket server = new ServerSocket(0);
    final int port = server.getLocalPort();
    final StringBuilder log = new StringBuilder();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 4; i++) {
            Socket s = server.accept();
            BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
            String line = r.readLine();
            String path = line.split(" ")[1];
            String h;
            boolean chunked = false;
            int len = -1;
            while ((h = r.readLine()) != null && h.length() > 0) {
              if (h.toLowerCase().startsWith("transfer-encoding:") && h.toLowerCase().contains("chunked")) {
                chunked = true;
              }
              if (h.toLowerCase().startsWith("content-length:")) {
                len = Integer.parseInt(h.substring(15).trim());
              }
            }
            String body = "";
            if (chunked) {
              body = readChunked(r);
            } else if (len > 0) {
              StringBuilder b = new StringBuilder();
              for (int j = 0; j < len; j++) b.append((char) r.read());
              body = b.toString();
            }
            log.append(path).append("|chunked=").append(chunked).append("|cl=").append(len)
                .append("|body=").append(body).append("\n");
            OutputStream os = s.getOutputStream();
            if (path.equals("/chunkresp")) {
              os.write("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5;ext=1\r\nhello\r\n6\r\n world\r\n0\r\n\r\n"
                  .getBytes("UTF-8"));
            } else if (path.equals("/head")) {
              os.write("HTTP/1.1 200 OK\r\nContent-Length: 123\r\n\r\n".getBytes("UTF-8"));
            } else {
              os.write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok".getBytes("UTF-8"));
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

    HttpURLConnection chunked = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/chunk").openConnection();
    chunked.setRequestMethod("POST");
    chunked.setDoOutput(true);
    chunked.setChunkedStreamingMode(5);
    OutputStream co = chunked.getOutputStream();
    co.write("hel".getBytes("UTF-8"));
    co.write("lo world".getBytes("UTF-8"));
    co.close();
    System.out.println("chunked code=" + chunked.getResponseCode() + " body="
        + new BufferedReader(new InputStreamReader(chunked.getInputStream(), "UTF-8")).readLine());

    HttpURLConnection fixed = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/fixed").openConnection();
    fixed.setRequestMethod("POST");
    fixed.setDoOutput(true);
    fixed.setFixedLengthStreamingMode(11);
    OutputStream fo = fixed.getOutputStream();
    fo.write("hello world".getBytes("UTF-8"));
    fo.close();
    System.out.println("fixed code=" + fixed.getResponseCode() + " body="
        + new BufferedReader(new InputStreamReader(fixed.getInputStream(), "UTF-8")).readLine());

    HttpURLConnection chunkresp = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/chunkresp").openConnection();
    System.out.println("chunkresp code=" + chunkresp.getResponseCode() + " len=" + chunkresp.getContentLength()
        + " body=" + new BufferedReader(new InputStreamReader(chunkresp.getInputStream(), "UTF-8")).readLine());

    HttpURLConnection head = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/head").openConnection();
    head.setRequestMethod("HEAD");
    int headCode = head.getResponseCode();
    int n = head.getInputStream().read();
    System.out.println("head code=" + headCode + " read=" + n);

    worker.join();
    server.close();
    System.out.print(log.toString());
  }
}
