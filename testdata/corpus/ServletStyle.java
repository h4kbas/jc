import com.sun.net.httpserver.HttpExchange;
import com.sun.net.httpserver.HttpHandler;
import com.sun.net.httpserver.HttpServer;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStreamWriter;
import java.io.PrintWriter;
import java.net.HttpURLConnection;
import java.net.InetSocketAddress;
import java.net.URL;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

// ServletStyle.java is a Tomcat-style servlet sample: a tiny servlet contract
// (HttpServlet service dispatch, request/response adapters, context registry)
// running on the JDK HttpServer stack.
public class ServletStyle {
  static String read(InputStream in) throws IOException {
    ByteArrayOutputStream out = new ByteArrayOutputStream();
    byte[] buf = new byte[256];
    int n;
    while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
    in.close();
    return new String(out.toByteArray(), "UTF-8");
  }

  static String body(HttpExchange ex) throws IOException {
    return read(ex.getRequestBody());
  }

  static String parameter(String query, String name) {
    if (query == null) return "";
    String[] parts = query.split("&");
    for (String part : parts) {
      int eq = part.indexOf('=');
      String key = eq < 0 ? part : part.substring(0, eq);
      if (key.equals(name)) return eq < 0 ? "" : part.substring(eq + 1);
    }
    return "";
  }

  public static void main(String[] args) throws Exception {
    final ServletRegistry registry = new ServletRegistry();
    registry.add("/hello", new HttpServlet() {
      protected void doGet(HttpServletRequest req, HttpServletResponse resp) throws IOException {
        resp.setContentType("text/plain");
        resp.setHeader("X-Servlet", "hello");
        resp.getWriter().println("hello," + req.getParameter("name"));
      }

      protected void doPost(HttpServletRequest req, HttpServletResponse resp) throws IOException {
        resp.setContentType("text/plain");
        resp.setHeader("X-Servlet", "post");
        resp.getWriter().println("body:" + req.getBody());
      }
    });
    HttpServer server = HttpServer.create(new InetSocketAddress("127.0.0.1", 0), 0);
    server.createContext("/", new HttpHandler() {
      public void handle(HttpExchange ex) throws IOException {
        registry.dispatch(ex);
      }
    });
    server.start();
    int port = server.getAddress().getPort();

    HttpURLConnection get = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/hello?name=tomcat").openConnection();
    System.out.println("get=" + get.getResponseCode() + ","
        + get.getHeaderField("X-Servlet") + "," + get.getHeaderField("Content-Type")
        + "," + read(get.getInputStream()).trim());
    get.disconnect();

    HttpURLConnection post = (HttpURLConnection) new URL(
        "http://127.0.0.1:" + port + "/hello").openConnection();
    post.setRequestMethod("POST");
    post.setDoOutput(true);
    post.getOutputStream().write("payload".getBytes("UTF-8"));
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

    server.stop(0);
  }
}

interface HttpServletRequest {
  String getMethod();
  String getPath();
  String getHeader(String name);
  String getParameter(String name);
  String getBody();
}

interface HttpServletResponse {
  void setStatus(int code);
  void setHeader(String name, String value);
  void setContentType(String type);
  PrintWriter getWriter();
  void sendError(int code, String message) throws IOException;
}

class ServletException extends Exception {
  ServletException(String message) { super(message); }
}

abstract class HttpServlet {
  protected void doGet(HttpServletRequest req, HttpServletResponse resp) throws IOException {
    resp.sendError(405, "Method Not Allowed");
  }

  protected void doPost(HttpServletRequest req, HttpServletResponse resp) throws IOException {
    resp.sendError(405, "Method Not Allowed");
  }

  protected void doPut(HttpServletRequest req, HttpServletResponse resp) throws IOException {
    resp.sendError(405, "Method Not Allowed");
  }

  protected void doDelete(HttpServletRequest req, HttpServletResponse resp) throws IOException {
    resp.sendError(405, "Method Not Allowed");
  }

  public void service(HttpServletRequest req, HttpServletResponse resp) throws IOException {
    String method = req.getMethod();
    if ("GET".equals(method)) doGet(req, resp);
    else if ("POST".equals(method)) doPost(req, resp);
    else if ("PUT".equals(method)) doPut(req, resp);
    else if ("DELETE".equals(method)) doDelete(req, resp);
    else resp.sendError(405, "Method Not Allowed");
  }
}

class ServletRegistry {
  private final Map<String, HttpServlet> servlets = new LinkedHashMap<String, HttpServlet>();

  void add(String path, HttpServlet servlet) {
    servlets.put(path, servlet);
  }

  void dispatch(HttpExchange ex) throws IOException {
    HttpServlet servlet = servlets.get(ex.getRequestURI().getPath());
    if (servlet == null) {
      ex.sendResponseHeaders(404, -1);
      ex.close();
      return;
    }
    String query = ex.getRequestURI().getQuery();
    RequestAdapter req = new RequestAdapter(ex, ServletStyle.body(ex), query);
    ResponseAdapter resp = new ResponseAdapter(ex);
    servlet.service(req, resp);
    resp.commit();
  }

  static class RequestAdapter implements HttpServletRequest {
    private final HttpExchange ex;
    private final String body;
    private final String query;

    RequestAdapter(HttpExchange ex, String body, String query) {
      this.ex = ex;
      this.body = body;
      this.query = query;
    }

    public String getMethod() { return ex.getRequestMethod(); }
    public String getPath() { return ex.getRequestURI().getPath(); }
    public String getHeader(String name) { return ex.getRequestHeaders().getFirst(name); }
    public String getParameter(String name) { return ServletStyle.parameter(query, name); }
    public String getBody() { return body; }
  }

  static class ResponseAdapter implements HttpServletResponse {
    private final HttpExchange ex;
    private final Map<String, String> headers = new LinkedHashMap<String, String>();
    private final ByteArrayOutputStream body = new ByteArrayOutputStream();
    private final PrintWriter writer =
        new PrintWriter(new OutputStreamWriter(body, "UTF-8"));
    private int status = 200;
    private boolean committed;

    ResponseAdapter(HttpExchange ex) throws java.io.UnsupportedEncodingException { this.ex = ex; }

    public void setStatus(int code) { status = code; }
    public void setHeader(String name, String value) { headers.put(name, value); }
    public void setContentType(String type) { headers.put("Content-Type", type); }
    public PrintWriter getWriter() { return writer; }

    public void sendError(int code, String message) throws IOException {
      status = code;
      headers.put("Content-Type", "text/plain");
      writer.println(message);
    }

    void commit() throws IOException {
      if (committed) return;
      committed = true;
      writer.flush();
      for (Map.Entry<String, String> e : headers.entrySet()) {
        ex.getResponseHeaders().set(e.getKey(), e.getValue());
      }
      byte[] data = body.toByteArray();
      ex.sendResponseHeaders(status, data.length);
      ex.getResponseBody().write(data);
      ex.close();
    }
  }
}
