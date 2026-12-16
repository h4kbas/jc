// release: 16
// UnixDomainSockets.java covers JDK 16 Unix domain SocketChannel and
// ServerSocketChannel with UnixDomainSocketAddress and ByteBuffer I/O.
import java.net.*;
import java.nio.*;
import java.nio.channels.*;
import java.nio.file.*;

public class UnixDomainSockets {
  public static void main(String[] a) throws Exception {
    Path path = Path.of("/tmp/jc-corpus-unix.sock");
    Files.deleteIfExists(path);
    UnixDomainSocketAddress addr = UnixDomainSocketAddress.of(path);
    System.out.println("addr=" + addr.toString() + "," + addr.equals(UnixDomainSocketAddress.of(path))
        + "," + addr.getPath().toString());

    ServerSocketChannel server = ServerSocketChannel.open(StandardProtocolFamily.UNIX);
    server.bind(addr, 8);
    System.out.println("bound=" + server.isOpen()
        + "," + server.getLocalAddress().equals(addr));
    final boolean[] acceptedLocalOk = new boolean[1];
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          SocketChannel s = server.accept();
          acceptedLocalOk[0] = s.getLocalAddress().equals(addr);
          ByteBuffer buf = ByteBuffer.allocate(64);
          int n = s.read(buf);
          buf.flip();
          byte[] data = new byte[n];
          buf.get(data);
          String msg = "echo:" + new String(data, "UTF-8");
          s.write(ByteBuffer.wrap(msg.getBytes("UTF-8")));
          s.close();
        } catch (Exception e) {
          System.out.println("worker=" + e.getClass().getSimpleName());
        }
      }
    });
    worker.start();

    SocketChannel client = SocketChannel.open(StandardProtocolFamily.UNIX);
    boolean connected = client.connect(addr);
    System.out.println("client=" + connected + "," + client.isConnected()
        + "," + (client.getRemoteAddress() instanceof UnixDomainSocketAddress));
    client.write(ByteBuffer.wrap("unix-hello".getBytes("UTF-8")));
    ByteBuffer in = ByteBuffer.allocate(64);
    int n = client.read(in);
    in.flip();
    byte[] data = new byte[n];
    in.get(data);
    System.out.println("reply=" + new String(data, "UTF-8"));
    client.close();
    worker.join();
    System.out.println("accepted=" + acceptedLocalOk[0]);
    server.close();
    System.out.println("closed=" + !client.isOpen() + "," + !server.isOpen());

    Files.deleteIfExists(path);
  }
}
