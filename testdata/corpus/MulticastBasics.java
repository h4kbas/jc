// MulticastBasics.java covers MulticastSocket options, group join/leave and
// loopback multicast send/receive.
import java.net.*;

public class MulticastBasics {
  public static void main(String[] a) throws Exception {
    NetworkInterface lo = NetworkInterface.getByInetAddress(InetAddress.getLoopbackAddress());
    InetAddress group = InetAddress.getByName("230.1.2.3");
    MulticastSocket recv = new MulticastSocket(0);
    recv.setSoTimeout(3000);
    int port = recv.getLocalPort();
    recv.setTimeToLive(2);
    System.out.println("ttl=" + recv.getTimeToLive());
    recv.setNetworkInterface(lo);
    System.out.println("iface=" + (recv.getNetworkInterface().getIndex() == lo.getIndex()));
    recv.setLoopbackMode(false);
    System.out.println("loop=" + recv.getLoopbackMode());
    recv.setInterface(InetAddress.getByName("127.0.0.1"));
    System.out.println("addr=" + recv.getInterface().getHostAddress());
    recv.setTimeToLive(1);
    InetSocketAddress gaddr = new InetSocketAddress(group, port);
    recv.joinGroup(gaddr, lo);
    System.out.println("joined=true");

    MulticastSocket send = new MulticastSocket();
    send.setNetworkInterface(lo);
    send.setTimeToLive(1);
    byte[] msg = "multicast-loop".getBytes("UTF-8");
    send.send(new DatagramPacket(msg, msg.length, group, port));
    DatagramPacket in = new DatagramPacket(new byte[64], 64);
    recv.receive(in);
    System.out.println("got=" + new String(in.getData(), 0, in.getLength(), "UTF-8")
        + "," + (in.getPort() > 0) + "," + (in.getLength() == msg.length));
    recv.leaveGroup(gaddr, lo);
    send.close();
    recv.close();
    System.out.println("done=" + recv.isClosed());
  }
}
