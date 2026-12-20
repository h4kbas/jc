import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.io.PrintWriter;
import java.net.ServerSocket;
import java.net.Socket;

// NetworkBasics.java covers the java.net subset: a TCP echo server on an
// ephemeral port, an accept thread, client connection and line I/O over
// socket streams.
public class NetworkBasics {
  public static void main(String[] a) throws Exception {
    final ServerSocket server = new ServerSocket(0);
    final int port = server.getLocalPort();
    Thread worker = new Thread(new Runnable() {
      public void run() {
        try {
          Socket sock = server.accept();
          BufferedReader in = new BufferedReader(new InputStreamReader(sock.getInputStream()));
          PrintWriter out = new PrintWriter(sock.getOutputStream());
          String line = in.readLine();
          out.println("echo:" + line);
          out.println("second");
          out.flush();
          sock.close();
        } catch (Exception e) {
          System.out.println("server error " + e);
        }
      }
    });
    worker.start();

    Socket client = new Socket("127.0.0.1", port);
    PrintWriter out = new PrintWriter(client.getOutputStream());
    out.println("ping");
    out.flush();
    BufferedReader in = new BufferedReader(new InputStreamReader(client.getInputStream()));
    System.out.println("reply=" + in.readLine());
    System.out.println("next=" + in.readLine());
    client.close();
    worker.join();
    server.close();
    System.out.println("closed=" + server.isClosed());
  }
}
