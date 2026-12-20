// HttpPost.java covers POST/PUT request bodies with HttpURLConnection against a
// loopback ServerSocket, custom request headers and response bodies.
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.ServerSocket;
import java.net.Socket;
import java.net.URL;

public class HttpPost {
  static void serve(final ServerSocket server, final int count) {
    Thread t = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < count; i++) {
            Socket s = server.accept();
            BufferedReader r = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
            String method = r.readLine();
            String hdr;
            int len = 0;
            String custom = "-";
            while ((hdr = r.readLine()) != null && hdr.length() > 0) {
              if (hdr.startsWith("Content-Length:")) len = Integer.parseInt(hdr.substring(15).trim());
              if (hdr.startsWith("X-Test:")) custom = hdr.substring(7).trim();
            }
            StringBuilder body = new StringBuilder();
            for (int j = 0; j < len; j++) body.append((char) r.read());
            String reply = method + " | " + custom + " | " + body;
            OutputStream os = s.getOutputStream();
            byte[] bytes = reply.getBytes("UTF-8");
            String head = "HTTP/1.1 200 OK\r\nContent-Length: " + bytes.length + "\r\n\r\n";
            os.write(head.getBytes("UTF-8"));
            os.write(bytes);
            os.flush();
            s.close();
          }
        } catch (Exception e) {
          System.out.println("server error " + e);
        }
      }
    });
    t.start();
  }

  public static void main(String[] a) throws Exception {
    ServerSocket server = new ServerSocket(0);
    serve(server, 2);
    int port = server.getLocalPort();

    URL url = new URL("http://127.0.0.1:" + port + "/hello");
    HttpURLConnection post = (HttpURLConnection) url.openConnection();
    post.setRequestMethod("POST");
    post.setDoOutput(true);
    post.setRequestProperty("X-Test", "abc");
    byte[] payload = "name=jc&n=2".getBytes("UTF-8");
    OutputStream os = post.getOutputStream();
    os.write(payload);
    os.close();
    System.out.println("post code=" + post.getResponseCode() + " msg=" + post.getResponseMessage());
    System.out.println("post body=" + read(post));

    HttpURLConnection put = (HttpURLConnection) new URL("http://127.0.0.1:" + port + "/put").openConnection();
    put.setRequestMethod("PUT");
    put.setDoOutput(true);
    put.getOutputStream().write("raw-bytes".getBytes("UTF-8"));
    System.out.println("put code=" + put.getResponseCode() + " body=" + read(put));
    server.close();
    System.out.println("done");
  }

  static String read(HttpURLConnection c) throws Exception {
    BufferedReader r = new BufferedReader(new InputStreamReader(c.getInputStream(), "UTF-8"));
    String line = r.readLine();
    return line == null ? "" : line;
  }
}
