// release: 11
import java.io.*;
import java.net.*;
import java.net.http.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

// HttpClientHttp2.java covers cleartext h2c upgrade, HTTP/2 framing,
// HPACK response decoding and HTTP/2 response version reporting.
public class HttpClientHttp2 {
  static String readLine(InputStream in) throws Exception {
    StringBuilder sb = new StringBuilder();
    int c;
    while ((c = in.read()) >= 0) {
      if (c == '\n') break;
      if (c != '\r') sb.append((char) c);
    }
    return sb.length() == 0 && c < 0 ? null : sb.toString();
  }

  static void readFully(InputStream in, byte[] buf) throws Exception {
    int off = 0;
    while (off < buf.length) {
      int n = in.read(buf, off, buf.length - off);
      if (n < 0) throw new EOFException();
      off += n;
    }
  }

  static void writeFrame(OutputStream out, int type, int flags, int stream, byte[] payload)
      throws Exception {
    int len = payload.length;
    out.write(new byte[] {
        (byte) ((len >> 16) & 0xff), (byte) ((len >> 8) & 0xff), (byte) (len & 0xff),
        (byte) type, (byte) flags,
        (byte) ((stream >> 24) & 0x7f), (byte) ((stream >> 16) & 0xff),
        (byte) ((stream >> 8) & 0xff), (byte) (stream & 0xff)
    });
    out.write(payload);
    out.flush();
  }

  public static void main(String[] args) throws Exception {
    final ServerSocket server = new ServerSocket(0);
    final int port = server.getLocalPort();
    final List<String> notes = new ArrayList<String>();
    final CountDownLatch responseReceived = new CountDownLatch(1);
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          Socket s = server.accept();
          InputStream in = new BufferedInputStream(s.getInputStream());
          OutputStream out = s.getOutputStream();
          String first = readLine(in);
          String[] parts = first.split(" ");
          String method = parts[0];
          String path = parts[1];
          String xtest = "-";
          String upgrade = "-";
          String settings = "-";
          String line;
          while ((line = readLine(in)) != null && !line.isEmpty()) {
            if (line.startsWith("X-Test:")) xtest = line.substring(7).trim();
            if (line.startsWith("Upgrade:")) upgrade = line.substring(8).trim();
            if (line.startsWith("HTTP2-Settings:")) settings = line.substring(15).trim();
          }
          notes.add("upgrade=" + upgrade + "|settings=" + (settings.length() > 0));
          out.write(("HTTP/1.1 101 Switching Protocols\r\nConnection: Upgrade\r\n"
              + "Upgrade: h2c\r\n\r\n").getBytes(StandardCharsets.US_ASCII));
          out.flush();
          byte[] preface = new byte[24];
          readFully(in, preface);
          notes.add("preface=" + new String(preface, StandardCharsets.US_ASCII)
              .replace("\r", "\\r").replace("\n", "\\n"));
          writeFrame(out, 4, 0, 0, new byte[0]);
          boolean gotSettings = false;
          for (int i = 0; i < 8 && !gotSettings; i++) {
            byte[] hdr = new byte[9];
            readFully(in, hdr);
            int len = ((hdr[0] & 0xff) << 16) | ((hdr[1] & 0xff) << 8) | (hdr[2] & 0xff);
            int type = hdr[3] & 0xff;
            int flags = hdr[4] & 0xff;
            byte[] payload = new byte[len];
            readFully(in, payload);
            if (type == 4 && (flags & 1) == 0) {
              gotSettings = true;
              writeFrame(out, 4, 1, 0, new byte[0]);
            }
          }
          notes.add("clientSettings=" + gotSettings);
          ByteArrayOutputStream hb = new ByteArrayOutputStream();
          hb.write(0x88); // :status 200
          // literal without indexing: content-type: text/plain (Huffman value)
          hb.write(0x00);
          hb.write(12);
          hb.write("content-type".getBytes(StandardCharsets.US_ASCII));
          hb.write(0x87);
          hb.write(new byte[] {0x49, 0x7c, (byte) 0xa5, (byte) 0x8a, (byte) 0xe8, 0x19, (byte) 0xaa});
          // literal without indexing: x-http2: yes (Huffman value)
          hb.write(0x00);
          hb.write(7);
          hb.write("x-http2".getBytes(StandardCharsets.US_ASCII));
          hb.write(0x83);
          hb.write(new byte[] {(byte) 0xf4, 0x54, 0x7f});
          writeFrame(out, 1, 0x04, 1, hb.toByteArray());
          byte[] body = (method + "|" + path + "|" + xtest).getBytes(StandardCharsets.UTF_8);
          writeFrame(out, 0, 0x01, 1, body);
          out.flush();
          // Keep the connection open until the client has consumed the
          // response; closing immediately can race the JVM HTTP/2 reader and
          // turn a completed exchange into an EOF failure.
          responseReceived.await(5, TimeUnit.SECONDS);
          s.setSoTimeout(200);
          try {
            byte[] drain = new byte[256];
            while (in.read(drain) >= 0) {}
          } catch (Exception ignored) {}
          s.close();
        } catch (Exception e) {
          notes.add("server-error=" + e.getClass().getSimpleName());
        }
      }
    });
    worker.start();

    HttpClient client = HttpClient.newBuilder().version(HttpClient.Version.HTTP_2).build();
    HttpResponse<String> r = client.send(
        HttpRequest.newBuilder(URI.create("http://127.0.0.1:" + port + "/h2"))
            .header("X-Test", "h2-hdr").GET().build(),
        HttpResponse.BodyHandlers.ofString());
    System.out.println("h2=" + r.statusCode() + "|" + r.body() + "|" + r.version()
        + "|" + r.uri().getPath());
    System.out.println("h2hdr=" + r.headers().firstValue("x-http2").orElse("-")
        + "|" + r.headers().firstValue("Content-Type").orElse("-"));
    responseReceived.countDown();
    worker.join(5000);
    server.close();
    System.out.println("notes=" + notes);
  }
}
