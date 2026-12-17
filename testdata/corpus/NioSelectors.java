// NioSelectors.java covers NIO selectors and selection keys, nonblocking
// SocketChannel/ServerSocketChannel connect/accept/read/write readiness, and
// FileChannel.open with memory-mapped buffers.
import java.net.InetSocketAddress;
import java.nio.ByteBuffer;
import java.nio.MappedByteBuffer;
import java.nio.channels.CancelledKeyException;
import java.nio.channels.ClosedSelectorException;
import java.nio.channels.FileChannel;
import java.nio.channels.IllegalBlockingModeException;
import java.nio.channels.SelectionKey;
import java.nio.channels.Selector;
import java.nio.channels.ServerSocketChannel;
import java.nio.channels.SocketChannel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardOpenOption;
import java.util.Iterator;

public class NioSelectors {
  public static void main(String[] args) throws Exception {
    Selector selector = Selector.open();
    ServerSocketChannel server = ServerSocketChannel.open();
    server.bind(new InetSocketAddress("127.0.0.1", 0), 8);
    server.configureBlocking(false);
    System.out.println("server=" + server.isBlocking() + "," + server.validOps());
    SelectionKey acceptKey = server.register(selector, SelectionKey.OP_ACCEPT);
    System.out.println("register=" + acceptKey.isValid() + "," + acceptKey.interestOps()
        + "," + (acceptKey.channel() == server) + "," + (acceptKey.selector() == selector)
        + "," + server.isRegistered() + "," + (server.keyFor(selector) == acceptKey));
    System.out.println("idle=" + (server.accept() == null) + "," + selector.selectNow());

    SocketChannel client = SocketChannel.open();
    client.configureBlocking(false);
    boolean immediate = client.connect(server.getLocalAddress());
    SelectionKey connectKey = client.register(selector, SelectionKey.OP_CONNECT, "connect");
    SelectionKey serverKey = null;
    boolean connected = immediate;
    boolean accepted = false;
    boolean gotServerRead = false;
    boolean gotClientRead = false;
    int loops = 0;
    while ((!connected || !accepted || !gotServerRead || !gotClientRead) && loops < 50) {
      loops++;
      int n = selector.select(500);
      if (n == 0) break;
      Iterator<SelectionKey> it = selector.selectedKeys().iterator();
      while (it.hasNext()) {
        SelectionKey key = it.next();
        it.remove();
        if (key == connectKey && key.isConnectable()) {
          boolean ok = client.finishConnect();
          connected = ok && client.isConnected();
          System.out.println("connect=" + ok + "," + connected + ","
              + client.isConnectionPending() + "," + key.isValid());
          key.interestOps(0);
        } else if (key == acceptKey && key.isAcceptable()) {
          SocketChannel acceptedChannel = server.accept();
          accepted = acceptedChannel != null;
          acceptedChannel.configureBlocking(false);
          serverKey = acceptedChannel.register(selector, SelectionKey.OP_READ, "client");
          System.out.println("accept=" + accepted + "," + acceptedChannel.isBlocking()
              + "," + serverKey.attachment());
        } else if (key == serverKey && key.isReadable()) {
          ByteBuffer in = ByteBuffer.allocate(32);
          int r = key.channel() instanceof SocketChannel
              ? ((SocketChannel) key.channel()).read(in) : -1;
          in.flip();
          byte[] data = new byte[in.remaining()];
          in.get(data);
          String msg = new String(data, "UTF-8");
          gotServerRead = true;
          System.out.println("serverRead=" + r + "," + msg + "," + key.attachment());
          ByteBuffer out = ByteBuffer.wrap(("echo:" + msg).getBytes("UTF-8"));
          ((SocketChannel) key.channel()).write(out);
          key.interestOps(0);
        } else if (key == connectKey && key.isReadable()) {
          ByteBuffer in = ByteBuffer.allocate(32);
          int r = client.read(in);
          in.flip();
          byte[] data = new byte[in.remaining()];
          in.get(data);
          gotClientRead = true;
          System.out.println("clientRead=" + r + "," + new String(data, "UTF-8"));
          key.interestOps(0);
        }
      }
      if (connected && accepted && !gotServerRead && connectKey.interestOps() == 0) {
        // No pending data before the write; nonblocking read must return 0.
        ByteBuffer probe = ByteBuffer.allocate(4);
        System.out.println("nonblockingRead=" + client.read(probe));
        connectKey.interestOps(SelectionKey.OP_READ);
        client.write(ByteBuffer.wrap("hello".getBytes("UTF-8")));
      }
    }
    System.out.println("selectedEmpty=" + selector.selectedKeys().isEmpty()
        + ",connected=" + client.isConnected());

    Object oldAttach = connectKey.attach("swapped");
    connectKey.interestOps(connectKey.interestOps() | SelectionKey.OP_WRITE);
    System.out.println("attach=" + oldAttach + "," + connectKey.attachment()
        + "," + connectKey.interestOps());

    serverKey.cancel();
    connectKey.cancel();
    System.out.println("cancelled=" + !serverKey.isValid() + "," + !connectKey.isValid());
    boolean cancelledThrows = false;
    try {
      serverKey.readyOps();
    } catch (CancelledKeyException e) {
      cancelledThrows = true;
    }
    System.out.println("cancelledThrows=" + cancelledThrows);
    selector.selectNow();
    System.out.println("keysAfterCancel=" + selector.keys().size());

    server.close();
    client.close();
    selector.close();
    System.out.println("closed=" + !selector.isOpen() + "," + !acceptKey.isValid());
    boolean closedSelect = false;
    try {
      selector.selectNow();
    } catch (ClosedSelectorException e) {
      closedSelect = true;
    }
    System.out.println("closedSelect=" + closedSelect);

    Selector s2 = Selector.open();
    ServerSocketChannel blocking = ServerSocketChannel.open();
    boolean blockingRejected = false;
    try {
      blocking.register(s2, SelectionKey.OP_ACCEPT);
    } catch (IllegalBlockingModeException e) {
      blockingRejected = true;
    }
    blocking.close();
    SocketChannel invalidOps = SocketChannel.open();
    invalidOps.configureBlocking(false);
    boolean opsRejected = false;
    try {
      invalidOps.register(s2, 1 << 20);
    } catch (IllegalArgumentException e) {
      opsRejected = true;
    }
    invalidOps.close();
    s2.close();
    System.out.println("reject=" + blockingRejected + "," + opsRejected);

    Selector s3 = Selector.open();
    s3.wakeup();
    System.out.println("wakeup=" + s3.select(1000));
    s3.close();

    Selector s4 = Selector.open();
    ServerSocketChannel idleServer = ServerSocketChannel.open();
    idleServer.bind(new InetSocketAddress("127.0.0.1", 0), 4);
    idleServer.configureBlocking(false);
    idleServer.register(s4, SelectionKey.OP_ACCEPT);
    long start = System.currentTimeMillis();
    int timed = s4.select(50);
    long elapsed = System.currentTimeMillis() - start;
    System.out.println("timeout=" + timed + "," + (elapsed >= 20));
    idleServer.close();
    s4.close();

    Path path = Paths.get("nio_map_test.bin");
    Files.deleteIfExists(path);
    FileChannel fc = FileChannel.open(path, StandardOpenOption.CREATE,
        StandardOpenOption.TRUNCATE_EXISTING, StandardOpenOption.READ,
        StandardOpenOption.WRITE);
    fc.write(ByteBuffer.wrap("abcdef".getBytes("UTF-8")));
    MappedByteBuffer mb = fc.map(FileChannel.MapMode.READ_WRITE, 0, 6);
    mb.put(1, (byte) 'Z');
    mb.put(4, (byte) 'Y');
    mb.force();
    MappedByteBuffer ro = fc.map(FileChannel.MapMode.READ_ONLY, 0, 6);
    byte[] data = Files.readAllBytes(path);
    System.out.println("map=" + new String(data, "UTF-8") + "," + mb.capacity()
        + "," + mb.isReadOnly() + "," + ro.isReadOnly() + "," + (char) ro.get(0)
        + (char) ro.get(1) + "," + fc.size() + "," + fc.isOpen());
    fc.close();
    System.out.println("fcClosed=" + !fc.isOpen());
    boolean missing = false;
    try {
      FileChannel.open(path.resolveSibling("nio_missing_local.bin"),
          StandardOpenOption.READ);
    } catch (Exception e) {
      missing = e.getClass().getSimpleName().equals("NoSuchFileException");
    }
    System.out.println("missing=" + missing);
    Files.deleteIfExists(path);
  }
}
