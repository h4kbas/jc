// release: 17
import java.util.logging.Level;
import java.util.logging.LogRecord;
import java.util.logging.Logger;
import java.util.logging.LogManager;
import java.util.logging.Handler;
import java.util.logging.Formatter;
import java.util.logging.Filter;
import java.util.logging.ConsoleHandler;
import java.util.logging.FileHandler;
import java.util.logging.MemoryHandler;
import java.util.logging.SocketHandler;
import java.util.logging.SimpleFormatter;
import java.util.logging.XMLFormatter;
import java.time.Instant;
import java.util.*;
import java.io.*;

// LoggingFull.java covers java.util.logging: levels, records, logger
// hierarchy, handlers (console/stream/file/socket/memory), formatters and
// LogManager configuration properties.
public class LoggingFull {
  static class Cap extends Handler {
    List<String> lines = new ArrayList<>();
    boolean closed, flushed;
    public void publish(LogRecord r) { if (isLoggable(r)) lines.add(getFormatter().format(r)); }
    public void flush() { flushed = true; }
    public void close() { closed = true; }
  }
  static class Fmt extends Formatter {
    public String format(LogRecord r) {
      return "F:" + r.getLevel() + ":" + r.getMessage() + ":" +
          (r.getParameters() == null ? "-" : r.getParameters().length) + ":" +
          (r.getThrown() == null ? "-" : r.getThrown().getClass().getSimpleName());
    }
  }
  static class F implements Filter {
    public boolean isLoggable(LogRecord r) {
      return r.getMessage() != null && r.getMessage().contains("yes");
    }
  }
  static String enumNames(Enumeration<String> e) {
    TreeSet<String> set = new TreeSet<>();
    while (e.hasMoreElements()) set.add(e.nextElement());
    return set.toString();
  }
  static String read(String path) throws Exception {
    File f = new File(path);
    if (!f.exists()) return "<missing>";
    return new String(java.nio.file.Files.readAllBytes(f.toPath()), "UTF-8").replace("\n", "|");
  }
  public static void main(String[] args) throws Exception {
    System.out.println("levels=" + Level.ALL + " " + Level.FINEST + " " + Level.FINER + " " +
        Level.FINE + " " + Level.CONFIG + " " + Level.INFO + " " + Level.WARNING + " " +
        Level.SEVERE + " " + Level.OFF);
    System.out.println("vals=" + Level.ALL.intValue() + " " + Level.INFO.intValue() + " " +
        Level.OFF.intValue() + " eq=" + Level.INFO.equals(Level.parse("INFO")) + " hash=" +
        Level.INFO.hashCode());
    Level mine = new Level("MINE", 650) {};
    System.out.println("mine=" + mine + " " + mine.intValue() + " rb=" +
        mine.getResourceBundleName() + " stdrb=" + Level.INFO.getResourceBundleName() +
        " loc=" + mine.getLocalizedName());
    System.out.println("parse=" + Level.parse("650") + " " + Level.parse("WARNING") + " " +
        mine.equals(Level.parse("MINE")));
    try { Level.parse("NOPE"); } catch (Exception e) {
      System.out.println("badlevel=" + e.getClass().getSimpleName());
    }
    try { Level.parse(" 800"); System.out.println("space=ok"); } catch (Exception e) {
      System.out.println("space=" + e.getClass().getSimpleName());
    }
    try { Level.parse("800 "); System.out.println("trail=ok"); } catch (Exception e) {
      System.out.println("trail=" + e.getClass().getSimpleName());
    }

    LogRecord r = new LogRecord(Level.WARNING, "hello {0} {1}");
    r.setLoggerName("x.y"); r.setSourceClassName("C"); r.setSourceMethodName("m");
    r.setParameters(new Object[]{"one", Integer.valueOf(2)});
    r.setResourceBundleName("rb"); r.setThrown(new IllegalStateException("boom"));
    r.setSequenceNumber(7); r.setThreadID(12); r.setLongThreadID(9999999999L); r.setMillis(1000);
    System.out.println("rec=" + r.getLevel() + "|" + r.getLoggerName() + "|" +
        r.getSourceClassName() + "|" + r.getSourceMethodName() + "|" + r.getMessage() + "|" +
        r.getParameters().length + "|" + r.getResourceBundleName() + "|" +
        r.getThrown().getMessage() + "|" + r.getSequenceNumber() + "|" + r.getThreadID() + "|" +
        r.getLongThreadID() + "|" + r.getMillis() + "|" + r.getInstant());
    r.setInstant(Instant.ofEpochMilli(5000));
    System.out.println("inst=" + r.getMillis() + "|" + r.getInstant());
    try { r.setLevel(null); } catch (Exception e) {
      System.out.println("setLevelNull=" + e.getClass().getSimpleName());
    }

    Logger root = Logger.getLogger("");
    System.out.println("root=" + root.getName() + "|" + root.getLevel() + "|" +
        root.getHandlers().length + "|" + root.getParent() + "|" + root.getUseParentHandlers());
    Logger l = Logger.getLogger("a.b.c");
    System.out.println("parent0=" + l.getParent().getName());
    Logger ab = Logger.getLogger("a.b");
    Logger a = Logger.getLogger("a");
    System.out.println("hier=" + (l.getParent() == ab) + " " + (ab.getParent() == a) + " " +
        (a.getParent() == root));
    System.out.println("global=" + Logger.getGlobal().getName() + "|" +
        (Logger.getGlobal() == Logger.getLogger("global")) + "|" +
        Logger.getGlobal().getParent().getName());
    Logger anon = Logger.getAnonymousLogger();
    System.out.println("anon=" + anon.getName() + "|" + (anon.getParent() == root) + "|" +
        (anon != Logger.getAnonymousLogger()));
    LogManager lm = LogManager.getLogManager();
    System.out.println("names=" + enumNames(lm.getLoggerNames()));
    System.out.println("lmget=" + (lm.getLogger("a.b") == ab) + "|" + lm.getLogger("missing") +
        "|" + lm.addLogger(ab) + "|" + lm.addLogger(Logger.getLogger("extra")));
    System.out.println("props=" + lm.getProperty(".level") + "|" + lm.getProperty("handlers") +
        "|" + lm.getProperty("java.util.logging.ConsoleHandler.level") + "|" +
        lm.getProperty("java.util.logging.FileHandler.pattern") + "|" +
        lm.getProperty("missing") + "|" + LogManager.LOGGING_MXBEAN_NAME);

    Logger log = Logger.getLogger("probe.child");
    log.setUseParentHandlers(false); log.setLevel(Level.FINE);
    Cap h = new Cap(); h.setFormatter(new Fmt()); h.setLevel(Level.INFO); h.setFilter(new F());
    log.addHandler(h);
    log.severe("yes severe");
    log.info("no info");
    log.fine("yes fine");
    log.log(Level.WARNING, "yes {0}", "arg");
    log.log(Level.INFO, "yes throw", new RuntimeException("x"));
    log.log(Level.INFO, "yes arr", new Object[]{"a", "b"});
    log.log(Level.INFO, (java.util.function.Supplier<String>) () -> "lazy");
    log.logp(Level.INFO, "Cls", "meth", "yes logp");
    log.logp(Level.INFO, "Cls", "meth", "yes logp obj", "o");
    log.logrb(Level.INFO, "Cls", "meth", "bund", "yes rb");
    log.entering("E", "m");
    log.entering("E", "m", "arg");
    log.exiting("E", "m", "ret");
    log.throwing("E", "m", new RuntimeException("thr"));
    log.setLevel(Level.ALL);
    log.entering("E", "m", new Object[]{"p", Integer.valueOf(3)});
    log.log(Level.INFO, () -> "yes supplier2");
    System.out.println("lines=" + h.lines);
    System.out.println("hstate=" + h.getLevel() + "|" + (h.getFormatter() instanceof Fmt) + "|" +
        (h.getFilter() instanceof F) + "|" + (h.getErrorManager() != null) + "|" +
        h.getEncoding());
    h.flush(); h.close();
    System.out.println("hclosed=" + h.closed + "|" + h.flushed);
    System.out.println("isLoggable=" + log.isLoggable(Level.INFO) + "|" +
        root.isLoggable(Level.FINE));
    log.removeHandler(h);
    System.out.println("handlersAfter=" + log.getHandlers().length + "|" + log.getFilter());

    List<String> got = new ArrayList<>();
    Handler target = new Handler() {
      public void publish(LogRecord rec) { got.add("p:" + rec.getMessage()); }
      public void flush() { got.add("flush"); }
      public void close() { got.add("close"); }
    };
    target.setLevel(Level.ALL);
    MemoryHandler mh = new MemoryHandler(target, 3, Level.WARNING);
    mh.setLevel(Level.ALL);
    Logger ml = Logger.getLogger("mem");
    ml.setUseParentHandlers(false); ml.setLevel(Level.ALL); ml.addHandler(mh);
    ml.info("a"); ml.info("b");
    System.out.println("mem0=" + got);
    ml.warning("c");
    System.out.println("mem1=" + got);
    ml.info("d"); mh.push();
    System.out.println("mem2=" + got + "|" + mh.getPushLevel());
    mh.flush();
    System.out.println("mem3=" + got);
    mh.close();
    System.out.println("mem4=" + got);
    try { new MemoryHandler(); } catch (Exception e) {
      System.out.println("memDefault=" + e.getClass().getSimpleName());
    }

    LogRecord fr = new LogRecord(Level.INFO, "hello {0}");
    fr.setSourceClassName("com.example.C"); fr.setSourceMethodName("m");
    fr.setParameters(new Object[]{"world"}); fr.setMillis(0); fr.setSequenceNumber(3);
    System.out.println("sfMsg=[" + new SimpleFormatter().formatMessage(fr) + "]");
    System.out.println("sf=[\n" + new SimpleFormatter().format(fr) + "]");
    LogRecord ft = new LogRecord(Level.WARNING, "oops");
    ft.setMillis(1000); ft.setThrown(new IllegalStateException("bad"));
    System.out.println("sfThrow=[\n" + new SimpleFormatter().format(ft) + "]");
    LogRecord xr = new LogRecord(Level.WARNING, "msg <&> {0}");
    xr.setLoggerName("log<&>"); xr.setSourceClassName("Cls<&>"); xr.setSourceMethodName("meth<&>");
    xr.setParameters(new Object[]{"pv<&>", Integer.valueOf(3)}); xr.setMillis(1000);
    xr.setSequenceNumber(5);
    XMLFormatter xf = new XMLFormatter();
    System.out.println("xmlHead=[" + xf.getHead(null) + "]");
    System.out.println("xmlTail=[" + xf.getTail(null) + "]");
    System.out.println("xml=[" + xf.format(xr) + "]");
    LogRecord xt = new LogRecord(Level.SEVERE, "thrown");
    xt.setMillis(2000); xt.setSequenceNumber(6);
    xt.setThrown(new IllegalArgumentException("kaput"));
    System.out.println("xmlThrow=[" + xf.format(xt) + "]");

    String cfg = ".level=WARNING\nhandlers=java.util.logging.ConsoleHandler\n" +
        "java.util.logging.ConsoleHandler.level=FINE\n" +
        "java.util.logging.ConsoleHandler.formatter=java.util.logging.XMLFormatter\n" +
        "probe.cfg.level=SEVERE\nprobe.cfg.handlers=java.util.logging.ConsoleHandler\n" +
        "probe.cfg.useParentHandlers=false\n";
    lm.readConfiguration(new ByteArrayInputStream(cfg.getBytes("UTF-8")));
    Logger cfgLog = Logger.getLogger("probe.cfg");
    Handler rh = lm.getLogger("").getHandlers()[0];
    System.out.println("cfgRoot=" + lm.getLogger("").getLevel() + "|" +
        lm.getLogger("").getHandlers().length + "|" + rh.getLevel() + "|" +
        (rh.getFormatter() instanceof XMLFormatter));
    System.out.println("cfgLog=" + cfgLog.getLevel() + "|" + cfgLog.getHandlers().length + "|" +
        cfgLog.getUseParentHandlers());

    try { new FileHandler("x.log", -1, 1); System.out.println("limit=ok"); } catch (Exception e) {
      System.out.println("limit=" + e.getClass().getSimpleName());
    }
    try { new FileHandler("x.log", 0, 0); System.out.println("count=ok"); } catch (Exception e) {
      System.out.println("count=" + e.getClass().getSimpleName());
    }
    try { new FileHandler("x.log", 0, 0, true); System.out.println("countAppend=ok"); } catch (Exception e) {
      System.out.println("countAppend=" + e.getClass().getSimpleName());
    }
    try { new FileHandler("x.log", -1L, 1, true); System.out.println("limitLong=ok"); } catch (Exception e) {
      System.out.println("limitLong=" + e.getClass().getSimpleName());
    }
    new File("logcheck.log").delete(); new File("logcheck.log.lck").delete();
    FileHandler fh = new FileHandler("logcheck.log", true);
    fh.setFormatter(new Formatter() {
      public String format(LogRecord rec) { return rec.getLevel() + ":" + rec.getMessage() + "\n"; }
    });
    fh.publish(new LogRecord(Level.INFO, "file-one"));
    fh.close();
    FileHandler fh2 = new FileHandler("logcheck.log", true);
    fh2.setFormatter(new Formatter() {
      public String format(LogRecord rec) { return rec.getLevel() + ":" + rec.getMessage() + "\n"; }
    });
    fh2.publish(new LogRecord(Level.WARNING, "file-two"));
    fh2.close();
    System.out.println("file=" + read("logcheck.log"));
    new File("logcheck.log").delete(); new File("logcheck.log.lck").delete();

    java.net.ServerSocket ss = new java.net.ServerSocket(0);
    int port = ss.getLocalPort();
    final List<String> recv = new ArrayList<>();
    Thread t = new Thread(() -> {
      try (java.net.Socket s = ss.accept()) {
        BufferedReader br = new BufferedReader(new InputStreamReader(s.getInputStream()));
        String line;
        while ((line = br.readLine()) != null) recv.add(line);
      } catch (Exception e) { recv.add("ERR"); }
    });
    t.start();
    SocketHandler sh = new SocketHandler("127.0.0.1", port);
    sh.setFormatter(new Formatter() {
      public String format(LogRecord rec) { return rec.getMessage() + "\n"; }
    });
    sh.publish(new LogRecord(Level.INFO, "sock-one"));
    sh.publish(new LogRecord(Level.INFO, "sock-two"));
    sh.close();
    t.join(3000);
    ss.close();
    System.out.println("sock=" + recv);
    try { new SocketHandler("127.0.0.1", 0); } catch (Exception e) {
      System.out.println("sockBad=" + e.getClass().getSimpleName());
    }

    lm.reset();
    System.out.println("reset=" + lm.getLogger("").getLevel() + "|" +
        lm.getLogger("").getHandlers().length + "|" + Logger.getLogger("probe.cfg").getLevel());
    Logger keepRoot = Logger.getLogger("");
    Logger keepA = Logger.getLogger("a");
    Logger keepAB = Logger.getLogger("a.b");
    Logger keepABC = Logger.getLogger("a.b.c");
    Logger keepGlobal = Logger.getGlobal();
    Logger keepChild = Logger.getLogger("probe.child");
    Logger keepMem = Logger.getLogger("mem");
    Logger keepCfg = Logger.getLogger("probe.cfg");
    java.util.logging.LoggingMXBean bean = LogManager.getLoggingMXBean();
    TreeSet<String> mxNames = new TreeSet<>();
    for (String mxName : bean.getLoggerNames()) mxNames.add(mxName);
    List<String> wantNames = Arrays.asList("", "a", "a.b", "a.b.c", "global",
        "probe.child", "mem", "probe.cfg");
    int foundNames = 0;
    for (String want : wantNames) if (mxNames.contains(want)) foundNames++;
    System.out.println("mxNames=" + mxNames.containsAll(wantNames) + "|" +
        foundNames + "|" + bean.getParentLoggerName("a.b") + "|" +
        (keepRoot != null && keepA != null && keepAB != null && keepABC != null &&
         keepGlobal != null && keepChild != null && keepMem != null && keepCfg != null));
  }
}
