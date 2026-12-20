// UdpBasics.java covers DatagramSocket/DatagramPacket on loopback: send,
// receive, sliced payloads, packet accessors and close.
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;

public class UdpBasics {
  public static void main(String[] a) throws Exception {
    DatagramSocket receiver = new DatagramSocket(0);
    receiver.setSoTimeout(3000);
    int port = receiver.getLocalPort();
    System.out.println("port positive=" + (port > 0));

    DatagramSocket sender = new DatagramSocket();
    byte[] msg = "hello datagram".getBytes("UTF-8");
    DatagramPacket out = new DatagramPacket(msg, msg.length, InetAddress.getByName("127.0.0.1"), port);
    sender.send(out);
    sender.close();

    byte[] buf = new byte[64];
    DatagramPacket in = new DatagramPacket(buf, buf.length);
    receiver.receive(in);
    System.out.println("len=" + in.getLength() + " off=" + in.getOffset()
        + " text=" + new String(in.getData(), in.getOffset(), in.getLength(), "UTF-8")
        + " portOk=" + (in.getPort() > 0) + " addr=" + in.getAddress().getHostAddress());

    DatagramPacket second = new DatagramPacket("padding payload".getBytes("UTF-8"), 7, 3,
        InetAddress.getByName("127.0.0.1"), port);
    sender = new DatagramSocket();
    sender.send(second);
    DatagramPacket in2 = new DatagramPacket(new byte[16], 16);
    receiver.receive(in2);
    System.out.println("sliced=" + new String(in2.getData(), in2.getOffset(), in2.getLength(), "UTF-8"));

    in2.setLength(4);
    in2.setPort(9);
    System.out.println("set len=" + in2.getLength() + " port=" + in2.getPort()
        + " dataLen=" + in2.getData().length);
    receiver.close();
    System.out.println("closed");
    System.out.println("done");
  }
}
