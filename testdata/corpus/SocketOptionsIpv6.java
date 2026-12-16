// release: 16
// SocketOptionsIpv6.java covers socket options, IPv6 addresses and loopback,
// IPv6 TCP/UDP, and NetworkInterface on the local host.
import java.net.*;
import java.util.Enumeration;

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
  }
}
