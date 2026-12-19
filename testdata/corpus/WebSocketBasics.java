// release: 11
import java.io.*;
import java.net.*;
import java.net.http.*;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.*;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.TimeUnit;

// WebSocketBasics.java covers WebSocket handshake, subprotocol selection,
// text receive/echo, listener callbacks and close handshake.
public class WebSocketBasics {
  static final String GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  static String acceptKey(String key) throws Exception {
    MessageDigest sha1 = MessageDigest.getInstance("SHA-1");
    byte[] dig = sha1.digest((key + GUID).getBytes(StandardCharsets.UTF_8));
    return Base64.getEncoder().encodeToString(dig);
  }
  static int readByte(InputStream in) throws Exception { return in.read(); }
  static byte[] readFrame(InputStream in, int[] opcodeOut) throws Exception {
    int b0 = readByte(in);
    int b1 = readByte(in);
    if (b0 < 0 || b1 < 0) return null;
    opcodeOut[0] = b0 & 0x0f;
    if (opcodeOut.length > 1) opcodeOut[1] = (b0 & 0x80) != 0 ? 1 : 0;
    int len = b1 & 0x7f;
    if (len == 126) len = (readByte(in) << 8) | readByte(in);
    byte[] mask = new byte[4];
    if ((b1 & 0x80) != 0) for (int i = 0; i < 4; i++) mask[i] = (byte) readByte(in);
    byte[] data = new byte[len];
    for (int i = 0; i < len; i++) data[i] = (byte) readByte(in);
    if ((b1 & 0x80) != 0) for (int i = 0; i < len; i++) data[i] ^= mask[i & 3];
    return data;
  }
  static void writeFrame(OutputStream out, int opcode, byte[] data) throws Exception {
    out.write(0x80 | opcode);
    if (data.length < 126) out.write(data.length);
    else { out.write(126); out.write((data.length >> 8) & 0xff); out.write(data.length & 0xff); }
    out.write(data);
    out.flush();
  }

  public static void main(String[] args) throws Exception {
    final ServerSocket server = new ServerSocket(0);
    final int port = server.getLocalPort();
    final List<String> seen = new ArrayList<String>();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          Socket s = server.accept();
          InputStream in = new BufferedInputStream(s.getInputStream());
          OutputStream out = s.getOutputStream();
          String key = "";
          String proto = "";
          String line;
          StringBuilder all = new StringBuilder();
          while ((line = readCompatible(in)) != null && !line.isEmpty()) {
            all.append(line).append("\n");
            if (line.startsWith("Sec-WebSocket-Key:")) key = line.substring(18).trim();
            if (line.startsWith("Sec-WebSocket-Protocol:")) proto = line.substring(23).trim();
          }
          int comma = proto.indexOf(',');
          if (comma >= 0) proto = proto.substring(0, comma).trim();
          String resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
              + "Sec-WebSocket-Accept: " + acceptKey(key) + "\r\n"
              + (proto.isEmpty() ? "" : "Sec-WebSocket-Protocol: " + proto + "\r\n") + "\r\n";
          out.write(resp.getBytes(StandardCharsets.UTF_8));
          out.flush();
          int[] op1 = new int[2];
          byte[] echo = readFrame(in, op1);
          seen.add("op=" + op1[0] + "|fin=" + op1[1] + "|"
              + new String(echo, StandardCharsets.UTF_8));
          writeFrame(out, 1, echo);
          StringBuilder frag = new StringBuilder();
          for (int k = 0; k < 3; k++) {
            int[] op = new int[2];
            byte[] part = readFrame(in, op);
            String text = new String(part, StandardCharsets.UTF_8);
            seen.add("frag=" + op[0] + ":" + op[1] + ":" + text);
            frag.append(text);
          }
          writeFrame(out, 1, frag.toString().getBytes(StandardCharsets.UTF_8));
          int[] op2 = new int[2];
          readFrame(in, op2);
          writeFrame(out, 8, new byte[] {3, (byte) 232, 'o', 'k'});
          s.close();
        } catch (Exception e) {
          System.out.println("ws-server-error:" + e.getClass().getSimpleName());
        }
      }
    });
    worker.start();

    final CompletableFuture<String> received = new CompletableFuture<String>();
    final CompletableFuture<String> fragmented = new CompletableFuture<String>();
    WebSocket.Listener listener = new WebSocket.Listener() {
      final StringBuilder sb = new StringBuilder();
      final StringBuilder fragSb = new StringBuilder();
      boolean firstDone = false;
      public void onOpen(WebSocket ws) { ws.request(1); }
      public java.util.concurrent.CompletionStage<?> onText(WebSocket ws, CharSequence data, boolean last) {
        if (!firstDone) {
          sb.append(data);
          if (last) {
            firstDone = true;
            received.complete(sb.toString());
          }
        } else {
          fragSb.append(data);
          if (last) fragmented.complete(fragSb.toString());
        }
        ws.request(1);
        return null;
      }
      public java.util.concurrent.CompletionStage<?> onClose(WebSocket ws, int code, String reason) {
        return null;
      }
      public void onError(WebSocket ws, Throwable err) {
        received.completeExceptionally(err);
      }
    };
    HttpClient client = HttpClient.newHttpClient();
    WebSocket ws = client.newWebSocketBuilder()
        .subprotocols("chat", new String[] {"other"})
        .connectTimeout(java.time.Duration.ofSeconds(5))
        .buildAsync(URI.create("ws://127.0.0.1:" + port + "/echo"), listener)
        .get(5, TimeUnit.SECONDS);
    System.out.println("open=" + ws.getSubprotocol() + "|" + ws.isInputClosed() + "|" + ws.isOutputClosed());
    ws.sendText("hello ws", true).get(5, TimeUnit.SECONDS);
    System.out.println("echo=" + received.get(5, TimeUnit.SECONDS));
    ws.sendText("frag-", false).get(5, TimeUnit.SECONDS);
    ws.sendText("ment-", false).get(5, TimeUnit.SECONDS);
    ws.sendText("ok", true).get(5, TimeUnit.SECONDS);
    System.out.println("frag=" + fragmented.get(5, TimeUnit.SECONDS));
    ws.sendClose(WebSocket.NORMAL_CLOSURE, "bye").get(5, TimeUnit.SECONDS);
    worker.join(5000);
    server.close();
    System.out.println("seen=" + seen);
  }

  static String readCompatible(InputStream in) throws Exception {
    StringBuilder sb = new StringBuilder();
    int c;
    while ((c = in.read()) >= 0) {
      if (c == '\n') break;
      if (c != '\r') sb.append((char) c);
    }
    return sb.length() == 0 && c < 0 ? null : sb.toString();
  }
}
