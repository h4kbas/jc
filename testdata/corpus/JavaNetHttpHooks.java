// release: 11
import java.io.*;
import java.net.*;
import java.util.*;

// JavaNetHttpHooks.java verifies HTTP integration with Authenticator, CookieHandler
// and a custom ProxySelector over loopback servers.
public class JavaNetHttpHooks {
  public static void main(String[] args) throws Exception {
    final ServerSocket origin = new ServerSocket(0);
    final int port = origin.getLocalPort();
    final List<String> seen = new ArrayList<String>();
    Thread t = new Thread(new Runnable() {
      public void run() {
        try {
          for (int i = 0; i < 3; i++) {
            Socket s = origin.accept();
            BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
            in.readLine();
            String auth = null;
            String cookie = null;
            while (true) {
              String h = in.readLine();
              if (h == null || h.isEmpty()) break;
              if (h.startsWith("Authorization:")) auth = h.substring(15);
              if (h.startsWith("Cookie:")) cookie = h.substring(8);
            }
            synchronized (seen) {
              seen.add((auth == null ? "-" : auth) + "|" + (cookie == null ? "-" : cookie));
            }
            OutputStream out = s.getOutputStream();
            String resp;
            if (i == 0) {
              resp = "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"test\"\r\n"
                  + "Content-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (i == 1) {
              resp = "HTTP/1.1 200 OK\r\nSet-Cookie: sid=abc; Path=/\r\n"
                  + "Content-Length: 2\r\nConnection: close\r\n\r\nok";
            } else {
              resp = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok";
            }
            out.write(resp.getBytes("UTF-8"));
            out.flush();
            s.close();
          }
        } catch (Exception e) {
          System.out.println("origin-error");
        }
      }
    });
    t.start();

    Authenticator.setDefault(new Authenticator() {
      protected PasswordAuthentication getPasswordAuthentication() {
        System.out.println("auth=" + getRequestingHost() + "|" + (getRequestingPort() > 0)
            + "|" + getRequestingProtocol() + "|" + getRequestingScheme()
            + "|" + getRequestingPrompt() + "|" + getRequestorType());
        return new PasswordAuthentication("user", "pass".toCharArray());
      }
    });
    CookieManager cm = new CookieManager();
    CookieHandler.setDefault(cm);
    URL u = new URL("http://127.0.0.1:" + port + "/x");
    HttpURLConnection c1 = (HttpURLConnection) u.openConnection();
    c1.setConnectTimeout(2000);
    c1.setReadTimeout(2000);
    System.out.println("authconn=" + c1.getResponseCode() + "|" + readLine(c1.getInputStream()));
    HttpURLConnection c2 = (HttpURLConnection) u.openConnection();
    c2.setConnectTimeout(2000);
    c2.setReadTimeout(2000);
    System.out.println("cookieconn=" + c2.getResponseCode() + "|" + readLine(c2.getInputStream()));
    t.join();
    origin.close();
    System.out.println("seen=" + seen);
    System.out.println("cookies=" + cm.getCookieStore().getCookies().size());

    final ServerSocket proxy = new ServerSocket(0);
    final int proxyPort = proxy.getLocalPort();
    final List<String> pline = new ArrayList<String>();
    Thread pt = new Thread(new Runnable() {
      public void run() {
        try {
          Socket s = proxy.accept();
          BufferedReader in = new BufferedReader(new InputStreamReader(s.getInputStream(), "UTF-8"));
          synchronized (pline) {
            pline.add(in.readLine());
          }
          while (true) {
            String h = in.readLine();
            if (h == null || h.isEmpty()) break;
          }
          String resp = "HTTP/1.1 200 OK\r\nContent-Length: 7\r\nConnection: close\r\n\r\nproxied";
          s.getOutputStream().write(resp.getBytes("UTF-8"));
          s.getOutputStream().flush();
          s.close();
        } catch (Exception e) {
          System.out.println("proxy-error");
        }
      }
    });
    pt.start();
    final Proxy fixed = new Proxy(Proxy.Type.HTTP, new InetSocketAddress("127.0.0.1", proxyPort));
    ProxySelector.setDefault(new ProxySelector() {
      public List<Proxy> select(URI uri) {
        System.out.println("select=" + uri.getHost());
        return Arrays.asList(fixed);
      }
      public void connectFailed(URI uri, SocketAddress sa, IOException ioe) {
        System.out.println("failed=" + uri.getHost());
      }
    });
    HttpURLConnection c3 = (HttpURLConnection) new URL("http://target.example/abc?q=1").openConnection();
    c3.setConnectTimeout(2000);
    c3.setReadTimeout(2000);
    System.out.println("proxyconn=" + c3.getResponseCode() + "|" + readLine(c3.getInputStream())
        + "|" + c3.usingProxy());
    pt.join();
    proxy.close();
    System.out.println("pline=" + pline.get(0));
  }

  static String readLine(InputStream in) throws Exception {
    BufferedReader r = new BufferedReader(new InputStreamReader(in, "UTF-8"));
    return r.readLine();
  }
}
