import java.net.InetSocketAddress;
import java.nio.ByteBuffer;
import java.nio.channels.SelectionKey;
import java.nio.channels.Selector;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.util.Iterator;

// NettyEcho.java exercises the same nonblocking NIO selector/socket-channel
// surface an embedded Netty echo server relies on: accept, read, write and
// interest-op changes on a shared event loop.
public class NettyEcho {
  public static void main(String[] args) throws Exception {
    Selector selector = Selector.open();
    ServerSocketChannel server = ServerSocketChannel.open();
    server.bind(new InetSocketAddress("127.0.0.1", 0), 8);
    server.configureBlocking(false);
    SelectionKey acceptKey = server.register(selector, SelectionKey.OP_ACCEPT);

    SocketChannel client = SocketChannel.open();
    client.configureBlocking(false);
    boolean connected = client.connect(server.getLocalAddress());
    SelectionKey clientKey = client.register(selector, connected ? 0 : SelectionKey.OP_CONNECT);
    boolean sent = false;
    if (connected) {
      client.write(ByteBuffer.wrap("hello-netty-style".getBytes("UTF-8")));
      clientKey.interestOps(SelectionKey.OP_READ);
      sent = true;
    }

    SocketChannel peer = null;
    SelectionKey peerKey = null;
    String received = "";
    long deadline = System.currentTimeMillis() + 5000;
    while (received.length() == 0 && System.currentTimeMillis() < deadline) {
      selector.select(200);
      Iterator<SelectionKey> it = selector.selectedKeys().iterator();
      while (it.hasNext()) {
        SelectionKey key = it.next();
        it.remove();
        if (key == clientKey && key.isConnectable()) {
          client.finishConnect();
          clientKey.interestOps(SelectionKey.OP_READ);
          client.write(ByteBuffer.wrap("hello-netty-style".getBytes("UTF-8")));
          sent = true;
        } else if (key == acceptKey && key.isAcceptable()) {
          peer = server.accept();
          if (peer != null) {
            peer.configureBlocking(false);
            peerKey = peer.register(selector, SelectionKey.OP_READ);
          }
        } else if (key == peerKey && key.isReadable()) {
          ByteBuffer in = ByteBuffer.allocate(64);
          int n = peer.read(in);
          in.flip();
          byte[] data = new byte[in.remaining()];
          in.get(data);
          String msg = new String(data, 0, n, "UTF-8");
          peer.write(ByteBuffer.wrap(("echo:" + msg).getBytes("UTF-8")));
          peerKey.interestOps(0);
        } else if (key == clientKey && key.isReadable()) {
          ByteBuffer in = ByteBuffer.allocate(64);
          int n = client.read(in);
          in.flip();
          byte[] data = new byte[in.remaining()];
          in.get(data);
          received = new String(data, 0, n, "UTF-8");
        }
      }
    }
    System.out.println("echo=" + received + ",sent=" + sent
        + ",connected=" + client.isConnected() + ",peer=" + (peer != null));
    if (peer != null) peer.close();
    client.close();
    server.close();
    selector.close();
  }
}
