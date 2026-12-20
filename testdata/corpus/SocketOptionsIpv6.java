// release: 16
// SocketOptionsIpv6.java covers socket options, IPv6 addresses and loopback,
// IPv6 TCP/UDP, and NetworkInterface on the local host.
import java.net.*;
import java.nio.channels.*;
import java.util.Enumeration;
import java.util.List;

public class SocketOptionsIpv6 {
  public static void main(String[] a) throws Exception {
    InetAddress v4 = InetAddress.getByName("127.0.0.1");
    InetAddress v6 = InetAddress.getByName("::1");
    InetAddress mc = InetAddress.getByName("224.0.0.1");
    System.out.println("v4=" + v4.getHostAddress() + " " + (v4 instanceof Inet4Address)
        + " " + v4.isLoopbackAddress() + " " + v4.equals(InetAddress.getByAddress(new byte[]{127, 0, 0, 1})));
    System.out.println("v6=" + v6.getHostAddress() + " " + (v6 instanceof Inet6Address)
        + " " + v6.getAddress().length + " " + v6.isLoopbackAddress()
        + " " + v6.isAnyLocalAddress() + " " + v6.isMulticastAddress());
    System.out.println("mc=" + mc.isMulticastAddress() + " " + mc.isMCLinkLocal()
        + " " + InetAddress.getByName("ff02::1").isMulticastAddress());

    ServerSocket ss = new ServerSocket(0);
    int port = ss.getLocalPort();
    Socket client = new Socket("127.0.0.1", port);
    Socket server = ss.accept();
    System.out.println("conn=" + client.isConnected() + " " + client.isBound()
        + " " + (client.getLocalPort() > 0) + " " + (client.getPort() == port)
        + " " + client.getInetAddress().getHostAddress()
        + " " + client.getLocalAddress().isLoopbackAddress());
    client.setTcpNoDelay(true);
    client.setReuseAddress(true);
    client.setKeepAlive(true);
    client.setOOBInline(true);
    client.setSendBufferSize(8192);
    client.setReceiveBufferSize(8192);
    client.setSoLinger(true, 3);
    client.setTrafficClass(0x10);
    client.setSoTimeout(1500);
    System.out.println("opts=" + client.getTcpNoDelay() + "," + client.getReuseAddress()
        + "," + client.getKeepAlive() + "," + client.getOOBInline()
        + "," + (client.getSendBufferSize() >= 8192) + "," + (client.getReceiveBufferSize() >= 8192)
        + "," + client.getSoLinger() + "," + client.getTrafficClass() + "," + client.getSoTimeout());
    client.setSoLinger(false, 0);
    client.setOption(StandardSocketOptions.SO_KEEPALIVE, Boolean.FALSE);
    System.out.println("opt=" + client.getOption(StandardSocketOptions.TCP_NODELAY)
        + "," + client.getOption(StandardSocketOptions.SO_LINGER)
        + "," + client.getKeepAlive()
        + "," + client.supportedOptions().contains(StandardSocketOptions.TCP_NODELAY));
    ss.setReuseAddress(false);
    ss.setReceiveBufferSize(8192);
    ss.setSoTimeout(1200);
    System.out.println("ss=" + ss.isBound() + "," + ss.getReuseAddress()
        + "," + (ss.getReceiveBufferSize() >= 8192) + "," + ss.getSoTimeout()
        + "," + ss.getInetAddress().getHostAddress());
    client.close();
    server.close();
    ss.close();
    System.out.println("closed=" + ss.isClosed() + "," + client.isClosed());

    ServerSocket v6server = new ServerSocket(0, 50, v6);
    int v6port = v6server.getLocalPort();
    Socket v6client = new Socket(v6, v6port);
    Socket v6accepted = v6server.accept();
    System.out.println("v6tcp=" + v6client.isConnected() + " " + (v6client.getPort() == v6port)
        + " " + v6client.getInetAddress().getHostAddress()
        + " " + v6client.getLocalAddress().isLoopbackAddress()
        + " " + v6accepted.getInetAddress().isLoopbackAddress());
    v6client.close();
    v6accepted.close();
    v6server.close();

    DatagramSocket ds = new DatagramSocket();
    ds.setBroadcast(true);
    ds.setReuseAddress(true);
    ds.setSendBufferSize(8192);
    ds.setReceiveBufferSize(8192);
    ds.setTrafficClass(0x10);
    System.out.println("dgram=" + ds.getBroadcast() + "," + ds.isBound() + ","
        + ds.isConnected() + "," + ds.getReuseAddress()
        + "," + (ds.getSendBufferSize() >= 8192) + "," + (ds.getReceiveBufferSize() >= 8192)
        + "," + ds.getTrafficClass());
    ds.close();
    System.out.println("dgramClosed=" + ds.isClosed());

    DatagramSocket v6recv = new DatagramSocket(0, v6);
    v6recv.setSoTimeout(3000);
    int v6dport = v6recv.getLocalPort();
    DatagramSocket v6send = new DatagramSocket();
    byte[] payload = "v6-dgram".getBytes("UTF-8");
    v6send.send(new DatagramPacket(payload, payload.length, v6, v6dport));
    v6send.close();
    DatagramPacket in = new DatagramPacket(new byte[32], 32);
    v6recv.receive(in);
    System.out.println("u6=" + new String(in.getData(), 0, in.getLength(), "UTF-8")
        + "," + in.getAddress().getHostAddress() + "," + in.getAddress().getAddress().length);
    v6recv.close();

    NetworkInterface lo = NetworkInterface.getByInetAddress(InetAddress.getLoopbackAddress());
    System.out.println("ni=" + (lo != null) + "," + lo.isLoopback() + "," + lo.isUp()
        + "," + (lo.getIndex() > 0) + "," + (lo.getName().length() > 0)
        + "," + lo.getInetAddresses().hasMoreElements());
    Enumeration<NetworkInterface> all = NetworkInterface.getNetworkInterfaces();
    boolean found = false;
    while (all.hasMoreElements()) {
      NetworkInterface ni = all.nextElement();
      if (ni.equals(lo)) found = true;
    }
    System.out.println("all=" + found);

    // Unsupported StandardSocketOptions must throw, and channel options expose
    // their real defaults (SO_LINGER -1) before connect.
    Socket plain = new Socket();
    try {
      plain.getOption(StandardSocketOptions.SO_BROADCAST);
      System.out.println("plainGet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("plainGet=unsupported");
    }
    try {
      plain.setOption(StandardSocketOptions.SO_BROADCAST, Boolean.TRUE);
      System.out.println("plainSet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("plainSet=unsupported");
    }
    plain.close();

    ServerSocket unbound = new ServerSocket();
    try {
      unbound.getOption(StandardSocketOptions.TCP_NODELAY);
      System.out.println("serverGet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("serverGet=unsupported");
    }
    try {
      unbound.setOption(StandardSocketOptions.TCP_NODELAY, Boolean.TRUE);
      System.out.println("serverSet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("serverSet=unsupported");
    }
    unbound.close();

    DatagramSocket dgram = new DatagramSocket();
    try {
      dgram.getOption(StandardSocketOptions.SO_KEEPALIVE);
      System.out.println("dgramGet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("dgramGet=unsupported");
    }
    try {
      dgram.setOption(StandardSocketOptions.SO_KEEPALIVE, Boolean.TRUE);
      System.out.println("dgramSet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("dgramSet=unsupported");
    }
    dgram.close();

    SocketChannel openChannel = SocketChannel.open();
    try {
      openChannel.getOption(StandardSocketOptions.SO_BROADCAST);
      System.out.println("chanGet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("chanGet=unsupported");
    }
    try {
      openChannel.setOption(StandardSocketOptions.SO_BROADCAST, Boolean.TRUE);
      System.out.println("chanSet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("chanSet=unsupported");
    }
    System.out.println("chanLinger=" + openChannel.getOption(StandardSocketOptions.SO_LINGER));
    Socket openSock = openChannel.socket();
    System.out.println("openChanSock=" + openSock.isConnected() + "," + openSock.isBound()
        + "," + openSock.isClosed() + "," + openSock.getPort());
    openSock.close();
    openChannel.close();

    ServerSocketChannel openServerChannel = ServerSocketChannel.open();
    try {
      openServerChannel.getOption(StandardSocketOptions.TCP_NODELAY);
      System.out.println("serverChanGet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("serverChanGet=unsupported");
    }
    try {
      openServerChannel.setOption(StandardSocketOptions.TCP_NODELAY, Boolean.TRUE);
      System.out.println("serverChanSet=no");
    } catch (UnsupportedOperationException e) {
      System.out.println("serverChanSet=unsupported");
    }
    ServerSocket openServerSock = openServerChannel.socket();
    System.out.println("openChanServerSock=" + openServerSock.isBound() + ","
        + openServerSock.isClosed() + "," + openServerSock.getLocalPort());
    openServerSock.close();
    openServerChannel.close();

    ServerSocketChannel boundServerChannel = ServerSocketChannel.open();
    boundServerChannel.bind(new InetSocketAddress(InetAddress.getLoopbackAddress(), 0));
    int boundChannelPort = ((InetSocketAddress) boundServerChannel.getLocalAddress()).getPort();
    ServerSocket boundServerSock = boundServerChannel.socket();
    System.out.println("boundChanServerSock=" + boundServerSock.isBound() + ","
        + (boundServerSock.getLocalPort() == boundChannelPort));
    boundServerSock.close();
    boundServerChannel.close();

    ServerSocket listener = new ServerSocket(0, 50, InetAddress.getLoopbackAddress());
    SocketChannel connectedChannel = SocketChannel.open(
        new InetSocketAddress(InetAddress.getLoopbackAddress(), listener.getLocalPort()));
    Socket connectedSock = connectedChannel.socket();
    System.out.println("connChanSock=" + connectedSock.isConnected() + ","
        + connectedSock.isBound() + "," + (connectedSock.getPort() == listener.getLocalPort())
        + "," + connectedSock.getInetAddress().getHostAddress());
    connectedSock.close();
    connectedChannel.close();
    listener.close();

    // Scoped IPv6, loopback hardware address, and InterfaceAddress metadata.
    byte[] raw6 = InetAddress.getByName("2001:db8::1").getAddress();
    Inet6Address scoped = Inet6Address.getByAddress("x", raw6, lo);
    String scopedIf = scoped.getScopedInterface() == null ? "null"
        : scoped.getScopedInterface().getName();
    System.out.println("scoped=" + scoped.getHostAddress() + " " + (scoped.getScopeId() == lo.getIndex())
        + " " + scopedIf + " " + scoped.toString());
    Inet6Address numScoped = Inet6Address.getByAddress("x", raw6, 7);
    Inet6Address zeroScoped = Inet6Address.getByAddress("x", raw6, 0);
    System.out.println("numScoped=" + numScoped.getHostAddress() + " " + numScoped.getScopeId()
        + " " + (numScoped.getScopedInterface() == null));
    System.out.println("zeroScoped=" + zeroScoped.getHostAddress() + " " + zeroScoped.getScopeId());
    System.out.println("hwNull=" + (lo.getHardwareAddress() == null));
    List<InterfaceAddress> first = lo.getInterfaceAddresses();
    List<InterfaceAddress> second = lo.getInterfaceAddresses();
    System.out.println("iaSize=" + first.size());
    for (InterfaceAddress ia : first) {
      System.out.println("ia=" + ia + "|" + ia.getAddress().getHostAddress() + "|"
          + ia.getNetworkPrefixLength() + "|"
          + (ia.getBroadcast() == null ? "null" : ia.getBroadcast().getHostAddress()));
    }
    System.out.println("iaEq=" + first.get(0).equals(second.get(0)) + ","
        + (first.get(0).hashCode() == second.get(0).hashCode()) + ","
        + first.get(0).equals(first.get(1)));
  }
}
