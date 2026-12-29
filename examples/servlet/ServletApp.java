import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpHandler;
import com.sun.net.httpserver.HttpServer;

import java.io.BufferedReader;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.URL;
import java.util.HashMap;
import java.util.Map;
import javax.servlet.ServletException;
import javax.servlet.http.HttpServlet;
import javax.servlet.http.HttpServletRequest;
import javax.servlet.http.HttpServletResponse;

// Real javax.servlet API app (Tomcat Servlet API jar) hosted on the native
// com.sun.net.httpserver stack via dynamic request/response adapters.
public class ServletApp {
  static String read(InputStream in) throws IOException {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[256];
    int n;
    while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
    in.close();
    return new String(out.toByteArray(), "UTF-8");
  }

  static Object defaultValue(Class<?> type) {
    if (!type.isPrimitive()) return null;
    if (type == boolean.class) return Boolean.FALSE;
    if (type == void.class) return null;
    if (type == char.class) return (char) 0;
    if (type == byte.class) return (byte) 0;
    if (type == short.class) return (short) 0;
    if (type == int.class) return 0;
    if (type == long.class) return 0L;
    if (type == float.class) return 0.0f;
    if (type == double.class) return 0.0d;
    return null;
  }

  static HttpServletRequest request(final HttpExchange ex, final int port) {
    return (HttpServletRequest) Proxy.newProxyInstance(
        ServletApp.class.getClassLoader(),
        new Class<?>[] { HttpServletRequest.class },
        new InvocationHandler() {
          public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
            String m = method.getName();
            if (m.equals("getMethod")) return ex.getRequestMethod();
            if (m.equals("getRequestURI")) return ex.getRequestURI().getPath();
            if (m.equals("getQueryString")) return ex.getRequestURI().getQuery();
            if (m.equals("getProtocol")) return ex.getProtocol();
            if (m.equals("getScheme")) return "http";
            if (m.equals("getServerName")) return "127.0.0.1";
            if (m.equals("getServerPort")) return port;
            if (m.equals("getRemoteAddr")) return "127.0.0.1";
            if (m.equals("getPathInfo") || m.equals("getServletPath") || m.equals("getContextPath")) return "";
            if (m.equals("getCharacterEncoding")) return "UTF-8";
            if (m.equals("getContentType")) return ex.getRequestHeaders().getFirst("Content-Type");
            if (m.equals("getHeader") && args != null && args.length == 1)
              return ex.getRequestHeaders().getFirst((String) args[0]);
            if (m.equals("getParameter") && args != null && args.length == 1)
              return parameter(ex.getRequestURI().getQuery(), (String) args[0]);
            if (m.equals("getInputStream")) return ex.getRequestBody();
            if (m.equals("getReader"))
              return new BufferedReader(new InputStreamReader(ex.getRequestBody(), "UTF-8"));
            if (m.equals("isSecure")) return Boolean.FALSE;
            if (m.equals("toString")) return "JcServletRequest";
            if (m.equals("hashCode")) return System.identityHashCode(proxy);
            if (m.equals("equals")) return Boolean.valueOf(proxy == args[0]);
            return defaultValue(method.getReturnType());
          }
        });
  }

  static String parameter(String query, String name) {
    if (query == null) return null;
    String[] parts = query.split("&");
    for (String part : parts) {
      int eq = part.indexOf('=');
      String key = eq < 0 ? part : part.substring(0, eq);
      if (key.equals(name)) return eq < 0 ? "" : part.substring(eq + 1);
    }
    return null;
  }

  static HttpServletResponse response(final HttpExchange ex) {
    return (HttpServletResponse) Proxy.newProxyInstance(
        ServletApp.class.getClassLoader(),
        new Class<?>[] { HttpServletResponse.class },
        new InvocationHandler() {
          final Map<String, String> headers = new HashMap<String, String>();
          final ByteArrayOutputStream body = new ByteArrayOutputStream();
          final PrintWriter writer = new PrintWriter(new OutputStreamWriter(body));
          int status = 200;
          boolean committed = false;

          void commit() throws IOException {
            if (committed) return;
            committed = true;
            writer.flush();
            for (Map.Entry<String, String> e : headers.entrySet())
              ex.getResponseHeaders().set(e.getKey(), e.getValue());
            byte[] data = body.toByteArray();
            ex.sendResponseHeaders(status, data.length);
            OutputStream out = ex.getResponseBody();
            out.write(data);
            out.close();
          }

          public Object invoke(Object proxy, Method method, Object[] args) throws Throwable {
            String m = method.getName();
            if (m.equals("setStatus") && args != null) { status = ((Integer) args[0]).intValue(); return null; }
            if (m.equals("setHeader") && args != null) { headers.put((String) args[0], (String) args[1]); return null; }
            if (m.equals("setContentType") && args != null) { headers.put("Content-Type", (String) args[0]); return null; }
            if (m.equals("setCharacterEncoding") && args != null) { headers.put("Content-Type", "text/plain; charset=" + args[0]); return null; }
            if (m.equals("getWriter")) return writer;
            if (m.equals("sendError") && args != null) {
              status = ((Integer) args[0]).intValue();
              headers.put("Content-Type", "text/plain");
              writer.println(args.length > 1 ? String.valueOf(args[1]) : "error");
              return null;
            }
            if (m.equals("sendRedirect") && args != null) {
              status = 302;
              headers.put("Location", String.valueOf(args[0]));
              return null;
            }
            if (m.equals("getCharacterEncoding")) return "UTF-8";
            if (m.equals("isCommitted")) return Boolean.valueOf(committed);
            if (m.equals("flushBuffer")) { commit(); return null; }
            if (m.equals("resetBuffer")) { body.reset(); return null; }
            if (m.equals("reset")) { status = 200; headers.clear(); body.reset(); return null; }
            if (m.equals("toString")) return "JcServletResponse";
            if (m.equals("hashCode")) return System.identityHashCode(proxy);
            if (m.equals("equals")) return Boolean.valueOf(proxy == args[0]);
            return defaultValue(method.getReturnType());
          }
        });
  }

  public static void main(String[] args) throws Exception {
    final Map<String, HttpServlet> servlets = new HashMap<String, HttpServlet>();
    servlets.put("/hello", new HttpServlet() {
      protected void doGet(HttpServletRequest req, HttpServletResponse resp) throws IOException {
        resp.setContentType("text/plain");
        resp.setHeader("X-Servlet", "servlet-api");
        resp.getWriter().println("hello," + req.getParameter("name"));
      }
      protected void doPost(HttpServletRequest req, HttpServletResponse resp) throws IOException {
        resp.setContentType("text/plain");
        resp.setHeader("X-Servlet", "post");
        String line = req.getReader().readLine();
        resp.getWriter().println("body:" + line);
      }
    });
    HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
    final int[] portRef = new int[1];
    server.createContext("/", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        HttpServlet servlet = servlets.get(ex.getRequestURI().getPath());
        if (servlet == null) {
          ex.sendResponseHeaders(404, -1);
          ex.close();
          return;
        }
        HttpServletResponse resp = response(ex);
        try {
          servlet.service(request(ex, portRef[0]), resp);
        } catch (ServletException e) {
          throw new IOException(e.getMessage());
        }
        resp.flushBuffer();
        ex.close();
      }
    });
    server.start();
    int port = server.getAddress().getPort();
    portRef[0] = port;

    HttpURLConnection get = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/hello?name=servlet").openConnection();
    System.out.println("get=" + get.getResponseCode() + ","
        + get.getHeaderField("X-Servlet") + "," + get.getHeaderField("Content-Type")
        + "," + read(get.getInputStream()).trim());
    get.disconnect();

    HttpURLConnection post = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/hello").openConnection();
    post.setRequestMethod("POST");
    post.setDoOutput(true);
    post.getOutputStream().write("payload\n".getBytes("UTF-8"));
    post.getOutputStream().close();
    System.out.println("post=" + post.getResponseCode() + ","
        + post.getHeaderField("X-Servlet") + "," + read(post.getInputStream()).trim());
    post.disconnect();

    HttpURLConnection put = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/hello").openConnection();
    put.setRequestMethod("PUT");
    put.setDoOutput(true);
    put.getOutputStream().write("x".getBytes("UTF-8"));
    put.getOutputStream().close();
    System.out.println("put=" + put.getResponseCode());
    put.disconnect();

    HttpURLConnection missing = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/missing").openConnection();
    System.out.println("missing=" + missing.getResponseCode());
    missing.disconnect();

    server.stop(0);
  }
}
