// release: 11
import java.io.*;
import java.net.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;

// JavaNetSurface.java covers the extended java.net surface: URI, IDN, file/jar/jrt
// URL handlers, IPv6 InetAddress/sockets, NetworkInterface, cookies and proxy selection.
public class JavaNetSurface {
  static byte[] readAll(InputStream in) throws Exception {
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    byte[] buf = new byte[256];
    int n;
    while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
    in.close();
    return b.toByteArray();
  }

  public static void main(String[] args) throws Exception {
    URI u = new URI("HTTP://User:Pa%20ss@Example.COM:8080/a/./b/../c?x=1%202#fr%20ag");
    System.out.println("uri=" + u.getScheme() + "|" + u.getAuthority() + "|" + u.getUserInfo()
        + "|" + u.getHost() + "|" + u.getPort() + "|" + u.getPath() + "|" + u.getQuery()
        + "|" + u.getFragment() + "|" + u.normalize() + "|" + u.isAbsolute() + "|" + u.isOpaque());
    URI c1 = new URI("http", "user", "host", 8080, "/p", "q", "f");
    URI c2 = new URI("http", "host", "/p", "f");
    URI c3 = new URI("mailto", "user@example.com", "frag");
    System.out.println("urictor=" + c1 + "|" + c2.getRawAuthority() + "|" + c3.isOpaque()
        + "|" + c3.getSchemeSpecificPart());
    URI base = new URI("http://a/b/c/d;p?q");
    System.out.println("uriresolve=" + base.resolve("g") + "|" + base.resolve("../g")
        + "|" + base.resolve("/g") + "|" + base.resolve("?y") + "|" + base.resolve("")
        + "|" + base.resolve("#s"));
    URI dir = new URI("http://a/b/c/");
    System.out.println("urirel=" + dir.relativize(new URI("http://a/b/c/d/e"))
        + "|" + dir.relativize(new URI("http://a/b/x")));
    URI e1 = new URI("http://x/a/b");
    URI e2 = new URI("HTTP://X/a/b");
    System.out.println("urieq=" + e1.equals(e2) + "|" + (e1.hashCode() == e2.hashCode())
        + "|" + e1.compareTo(e2));
    try {
      new URI("http://exa mple.com/x");
      System.out.println("urierr=none");
    } catch (URISyntaxException ex) {
      System.out.println("urierr=" + ex.getInput() + "|" + ex.getReason() + "|" + ex.getIndex());
    }
    System.out.println("uriascii=" + new URI("http://x/a%20b").toASCIIString());
    URI oq = new URI("mailto:user@example.com?subject=hi#frag");
    System.out.println("uriopaque=" + oq.isOpaque() + "|" + oq.getQuery() + "|" + oq.getRawQuery()
        + "|" + oq.getSchemeSpecificPart() + "|" + oq.getFragment());
    URI ureg = new URI("http://exa_mple.com/a");
    System.out.println("urireg=" + ureg.getRawAuthority() + "|" + ureg.getHost() + "|"
        + ureg.getPort() + "|" + ureg.getPath());
    URI uport = new URI("http://host:99999/x");
    System.out.println("uriport=" + uport.getHost() + "|" + uport.getPort());
    URI uquote = new URI("mailto", "a b@c", "frag");
    System.out.println("uriquote=" + uquote + "|" + uquote.getRawSchemeSpecificPart());
    System.out.println("urinorm=" + new URI("a/b/../../..").normalize() + "|"
        + new URI("http://a/../b").normalize() + "|"
        + new URI("http://a/b/c/d;p?q").resolve("../../../g") + "|"
        + new URI("http://a/b/c").relativize(new URI("http://a/b/c/d")));

    System.out.println("idn=" + IDN.toASCII("b\u00fccher.example") + "|"
        + IDN.toUnicode("xn--bcher-kva.example").equals("b\u00fccher.example")
        + "|" + IDN.toASCII("AbC.Example"));
    try {
      IDN.toASCII("a..b");
      System.out.println("idnempty=none");
    } catch (IllegalArgumentException ex) {
      System.out.println("idnempty=" + ex.getClass().getSimpleName());
    }

    File f = new File("java_net_surface.txt");
    FileOutputStream fo = new FileOutputStream(f);
    fo.write("file-body".getBytes("UTF-8"));
    fo.close();
    URL fu = f.toURI().toURL();
    URLConnection fc = fu.openConnection();
    System.out.println("file=" + f.toURI().getScheme() + "|" + fu.getProtocol() + "|"
        + new File(fu.getPath()).getName() + "|" + fu.getDefaultPort() + "|"
        + fc.getClass().getName() + "|" + fc.getContentLength() + "|"
        + (fc.getLastModified() > 0));
    System.out.println("filebody=" + new String(readAll(fu.openStream()), "UTF-8"));
    Path p = Paths.get("java_net_surface.txt");
    URI pu = p.toUri();
    System.out.println("pathuri=" + pu.getScheme() + "|"
        + new File(pu.getPath()).getName());
    f.delete();

    File jar = new File("java_net_surface.jar");
    ZipOutputStream zo = new ZipOutputStream(new FileOutputStream(jar));
    zo.putNextEntry(new ZipEntry("dir/hello.txt"));
    zo.write("jar-body".getBytes("UTF-8"));
    zo.closeEntry();
    zo.close();
    URL ju = new URL("jar:" + jar.toURI().toURL() + "!/dir/hello.txt");
    JarURLConnection juc = (JarURLConnection) ju.openConnection();
    System.out.println("jar=" + ju.getProtocol() + "|" + ju.getHost() + "|" + ju.getAuthority()
        + "|" + ju.getDefaultPort() + "|" + juc.getClass().getName() + "|" + juc.getEntryName()
        + "|" + new File(juc.getJarFileURL().getPath()).getName() + "|"
        + (juc.getJarEntry() != null));
    System.out.println("jarfile=" + new File(juc.getJarFile().getName()).getName() + "|"
        + new String(readAll(juc.getInputStream()), "UTF-8"));
    jar.delete();

    URL jrt = new URL("jrt:/java.base/java/lang/String.class");
    byte[] jb = readAll(jrt.openStream());
    System.out.println("jrt=" + jrt.getProtocol() + "|" + jrt.getPath() + "|" + (jb.length > 100)
        + "|" + ((jb[0] & 0xff) == 0xca && (jb[1] & 0xff) == 0xfe));

    for (String s : new String[]{"::1", "2001:db8::1", "127.0.0.1"}) {
      InetAddress ia = InetAddress.getByName(s);
      System.out.println("inet=" + s + "|" + ia.getClass().getSimpleName() + "|"
          + ia.getHostAddress() + "|" + ia.isLoopbackAddress() + "|"
          + ia.isAnyLocalAddress() + "|" + ia.getAddress().length);
    }
    InetAddress byAddr = InetAddress.getByAddress("myhost", new byte[]{10, 0, 0, 7});
    System.out.println("inetaddr=" + byAddr.getHostAddress() + "|" + byAddr.getHostName()
        + "|" + byAddr.isSiteLocalAddress() + "|" + (InetAddress.getAllByName("127.0.0.1").length > 0));
    InetSocketAddress sa = new InetSocketAddress("::1", 80);
    System.out.println("isaddr=" + sa + "|" + sa.getHostString() + "|" + sa.getPort()
        + "|" + sa.isUnresolved());

    final ServerSocket v6 = new ServerSocket(0);
    final int v6port = v6.getLocalPort();
    Thread vt = new Thread(new Runnable() {
      public void run() {
        try {
          Socket s = v6.accept();
          s.getOutputStream().write("v6ok\n".getBytes("UTF-8"));
          s.close();
        } catch (Exception e) {
          System.out.println("v6server-error");
        }
      }
    });
    vt.start();
    Socket vc = new Socket("::1", v6port);
    BufferedReader vr = new BufferedReader(new InputStreamReader(vc.getInputStream(), "UTF-8"));
    System.out.println("v6sock=" + vr.readLine());
    vc.close();
    vt.join();
    v6.close();

    InetAddress loop = InetAddress.getByName("127.0.0.1");
    NetworkInterface ni = NetworkInterface.getByInetAddress(loop);
    System.out.println("netif=" + (ni != null) + "|" + (ni != null && ni.isLoopback())
        + "|" + (ni != null && ni.getInetAddresses().hasMoreElements())
        + "|" + (NetworkInterface.getNetworkInterfaces().hasMoreElements()));
    if (ni != null) {
      Enumeration<InetAddress> en = ni.getInetAddresses();
      boolean has4 = false;
      while (en.hasMoreElements()) {
        if (en.nextElement().getHostAddress().equals("127.0.0.1")) has4 = true;
      }
      System.out.println("netifloop=" + has4);
    }

    CookieManager cm = new CookieManager(null, CookiePolicy.ACCEPT_ALL);
    URI cu = new URI("http://example.com/a/b");
    Map<String, List<String>> headers = new HashMap<String, List<String>>();
    headers.put("Set-Cookie", Arrays.asList("a=1; Path=/", "b=2; Max-Age=60"));
    cm.put(cu, headers);
    List<HttpCookie> cs = cm.getCookieStore().getCookies();
    List<String> names = new ArrayList<String>();
    for (HttpCookie ck : cs) names.add(ck.getName() + "=" + ck.getValue());
    Collections.sort(names);
    System.out.println("cookies=" + names + "|"
        + cm.get(cu, new HashMap<String, List<String>>()).containsKey("Cookie"));
    HttpCookie hc = HttpCookie.parse("x=42; Path=/a; HttpOnly; Secure").get(0);
    System.out.println("cookie=" + hc.getName() + "=" + hc.getValue() + "|" + hc.getPath()
        + "|" + hc.isHttpOnly() + "|" + hc.getSecure());
    try {
      HttpCookie.parse("bad");
      System.out.println("cookiebad=none");
    } catch (IllegalArgumentException ex) {
      System.out.println("cookiebad=" + ex.getClass().getSimpleName());
    }

    ProxySelector ps = ProxySelector.of(new InetSocketAddress("127.0.0.1", 9999));
    List<Proxy> pl = ps.select(new URI("http://example.com/"));
    InetSocketAddress pa = (InetSocketAddress) pl.get(0).address();
    System.out.println("psel=" + pl.size() + "|" + pl.get(0).type() + "|" + pa.getPort());
  }
}
