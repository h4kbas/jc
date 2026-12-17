package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestJDBC exercises DriverManager/ServiceLoader loading (pure-Java driver),
// transaction/savepoint dispatch, PreparedStatement/ResultSet contracts,
// DataSource, SQLException chains, JDBC value types and type mappings.
func TestJDBC(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "JdbcPure.java")
	if err := os.WriteFile(src, []byte(jdbcPureJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	svcDir := filepath.Join(classes, "META-INF", "services")
	if err := os.MkdirAll(svcDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(svcDir, "java.sql.Driver"), []byte("JdbcPure$MemDriver\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	jvmDir := filepath.Join(tmp, "jvm")
	natDir := filepath.Join(tmp, "nat")
	for _, d := range []string{jvmDir, natDir} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	want := run(t, jvmDir, "java", "-cp", classes, "JdbcPure")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jdbcpure")
	if r := run(t, root, jc, "build", "-release", "8", "-cp", classes, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, natDir, bin)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
}

// TestJDBCJNI checks that a driver loaded via ServiceLoader whose connection
// path enters a JNI native method is discovered and called by DriverManager.
func TestJDBCJNI(t *testing.T) {
	need(t, "clang", "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	mainSrc := filepath.Join(tmp, "JdbcJni.java")
	driverSrc := filepath.Join(tmp, "JniDriver.java")
	if err := os.WriteFile(mainSrc, []byte(jdbcJniJava), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(driverSrc, []byte(jdbcJniDriverJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, mainSrc, driverSrc)
	svcDir := filepath.Join(classes, "META-INF", "services")
	if err := os.MkdirAll(svcDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(svcDir, "java.sql.Driver"), []byte("JniDriver\n"), 0o644); err != nil {
		t.Fatal(err)
	}

	javacPath, err := exec.LookPath("javac")
	if err != nil {
		t.Fatal(err)
	}
	if resolved, err := filepath.EvalSymlinks(javacPath); err == nil {
		javacPath = resolved
	}
	jdkHome := filepath.Dir(filepath.Dir(javacPath))
	include := filepath.Join(jdkHome, "include")
	platformInclude := filepath.Join(include, map[string]string{
		"linux": "linux", "darwin": "darwin", "windows": "win32",
	}[runtime.GOOS])
	if _, err := os.Stat(filepath.Join(include, "jni.h")); err != nil {
		t.Skipf("JDK jni.h not found under %s", include)
	}
	cSrc := filepath.Join(tmp, "jdbcjni.c")
	if err := os.WriteFile(cSrc, []byte(jdbcJniC), 0o644); err != nil {
		t.Fatal(err)
	}
	ext := ".so"
	args := []string{"-shared", "-fPIC"}
	if runtime.GOOS == "darwin" {
		ext = ".dylib"
		args = []string{"-dynamiclib", "-fPIC"}
	}
	if runtime.GOOS == "windows" {
		ext = ".dll"
	}
	lib := filepath.Join(tmp, "libjdbcjni"+ext)
	args = append(args, "-I", include, "-I", platformInclude, cSrc, "-o", lib)
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile JNI library: %s", r.err)
	}

	want := run(t, root, "java", "-Djava.library.path="+tmp, "-cp", classes, "JdbcJni", tmp)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jdbcjni")
	if r := run(t, root, jc, "build", "-release", "8", "-cp", classes, "-o", bin, mainSrc); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	got := run(t, tmp, bin, tmp)
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, got.out, got.err)
	}
	if got.code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", got.code, want.code, got.err)
	}
	if !strings.Contains(got.out, "catalog=native-ok") {
		t.Fatalf("JNI driver path did not run:\n%s", got.out)
	}
}

const jdbcPureJava = `
import java.lang.reflect.*;
import java.sql.*;
import java.util.*;
import javax.sql.*;

public class JdbcPure {
  public static class MemDriver implements Driver {
    static {
      try { DriverManager.registerDriver(new MemDriver()); }
      catch (SQLException e) { throw new RuntimeException(e); }
    }
    int connects = 0;
    public Connection connect(String url, Properties info) throws SQLException {
      if (!acceptsURL(url)) return null;
      connects++;
      final Properties props = info != null ? info : new Properties();
      final boolean[] auto = {true};
      final boolean[] nextFirst = {false};
      final boolean[] nextDone = {false};
      final Map<Integer, Object> params = new HashMap<Integer, Object>();
      final InvocationHandler rsH = new InvocationHandler() {
        public Object invoke(Object proxy, Method m, Object[] a) {
          String n = m.getName();
          if (n.equals("next")) {
            if (!nextDone[0]) { nextDone[0] = true; nextFirst[0] = true; return true; }
            nextFirst[0] = false;
            return false;
          }
          if (n.equals("getString")) return "v" + params.get(1);
          if (n.equals("getInt")) return 42;
          if (n.equals("getObject")) return params.get(2);
          if (n.equals("wasNull")) return false;
          if (n.equals("close")) return null;
          if (m.getReturnType() == boolean.class) return false;
          if (m.getReturnType() == int.class) return 0;
          if (m.getReturnType() == long.class) return 0L;
          return null;
        }
      };
      final InvocationHandler stH = new InvocationHandler() {
        public Object invoke(Object proxy, Method m, Object[] a) {
          String n = m.getName();
          System.out.println("stmt=" + n);
          if (n.equals("executeQuery")) {
            nextDone[0] = false;
            return Proxy.newProxyInstance(JdbcPure.class.getClassLoader(),
                new Class<?>[]{ResultSet.class}, rsH);
          }
          if (n.equals("executeUpdate")) return 1;
          if (n.startsWith("set") && a != null && a.length == 2 && a[0] instanceof Integer) {
            params.put((Integer) a[0], a[1]);
            return null;
          }
          if (n.equals("getConnection")) return null;
          if (m.getReturnType() == boolean.class) return false;
          if (m.getReturnType() == int.class) return 1;
          if (m.getReturnType() == long.class) return 1L;
          return null;
        }
      };
      final InvocationHandler cH = new InvocationHandler() {
        public Object invoke(Object proxy, Method m, Object[] a) {
          String n = m.getName();
          System.out.println("conn=" + n);
          if (n.equals("createStatement") || n.equals("prepareStatement")) {
            return Proxy.newProxyInstance(JdbcPure.class.getClassLoader(),
                new Class<?>[]{PreparedStatement.class}, stH);
          }
          if (n.equals("getAutoCommit")) return auto[0];
          if (n.equals("setAutoCommit")) { auto[0] = ((Boolean) a[0]).booleanValue(); return null; }
          if (n.equals("getCatalog")) return "cat-" + props.getProperty("user");
          if (n.equals("getSchema")) return "sch";
          if (n.equals("getTransactionIsolation")) return Connection.TRANSACTION_READ_COMMITTED;
          if (n.equals("isValid")) return Boolean.TRUE;
          if (n.equals("unwrap")) return a[0];
          if (n.equals("isWrapperFor")) return Boolean.TRUE;
          if (m.getReturnType() == boolean.class) return false;
          if (m.getReturnType() == int.class) return 0;
          return null;
        }
      };
      final String id = "" + connects;
      return (Connection) Proxy.newProxyInstance(JdbcPure.class.getClassLoader(),
          new Class<?>[]{Connection.class}, new InvocationHandler() {
            public Object invoke(Object proxy, Method m, Object[] a) throws Throwable {
              if (m.getName().equals("toString")) {
                return "MemConnection#" + id + ":" + props.getProperty("user") + ":" + props.getProperty("password");
              }
              return cH.invoke(proxy, m, a);
            }
          });
    }
    public boolean acceptsURL(String url) { return url != null && url.startsWith("jdbc:mem:"); }
    public DriverPropertyInfo[] getPropertyInfo(String url, Properties info) {
      DriverPropertyInfo p = new DriverPropertyInfo("user", info == null ? null : info.getProperty("user"));
      p.description = "login";
      return new DriverPropertyInfo[]{p};
    }
    public int getMajorVersion() { return 1; }
    public int getMinorVersion() { return 2; }
    public boolean jdbcCompliant() { return false; }
    public java.util.logging.Logger getParentLogger() { return null; }
  }

  static class MemDataSource implements DataSource {
    final MemDriver driver = new MemDriver();
    int loginTimeout;
    java.io.PrintWriter logWriter;
    public Connection getConnection() throws SQLException { return getConnection(null, null); }
    public Connection getConnection(String u, String p) throws SQLException {
      Properties props = new Properties();
      if (u != null) props.setProperty("user", u);
      if (p != null) props.setProperty("password", p);
      return driver.connect("jdbc:mem:ds", props);
    }
    public java.io.PrintWriter getLogWriter() { return logWriter; }
    public void setLogWriter(java.io.PrintWriter w) { logWriter = w; }
    public void setLoginTimeout(int seconds) { loginTimeout = seconds; }
    public int getLoginTimeout() { return loginTimeout; }
    public java.util.logging.Logger getParentLogger() { return null; }
    public <T> T unwrap(Class<T> iface) { return (T) this; }
    public boolean isWrapperFor(Class<?> iface) { return iface.isInstance(this); }
  }

  public static void main(String[] args) throws Exception {
    int count = 0;
    Enumeration<Driver> en = DriverManager.getDrivers();
    while (en.hasMoreElements()) {
      Driver d = en.nextElement();
      count++;
      System.out.println("loaded=" + d.getClass().getSimpleName() + ":" + d.getMajorVersion() + "."
          + d.getMinorVersion() + ":" + d.jdbcCompliant());
    }
    System.out.println("count=" + count);
    Driver drv = DriverManager.getDriver("jdbc:mem:x");
    System.out.println("driver=" + drv.getClass().getSimpleName());
    try { DriverManager.getDriver("jdbc:none:x"); }
    catch (SQLException e) { System.out.println("nodriver=" + e.getMessage() + ":" + e.getSQLState()); }

    Connection c = DriverManager.getConnection("jdbc:mem:x", "alice", "secret");
    System.out.println("conn=" + c);
    c.setAutoCommit(false);
    System.out.println("auto=" + c.getAutoCommit());
    Savepoint sp = new Savepoint() {
      public int getSavepointId() { return 7; }
      public String getSavepointName() { return "sp"; }
    };
    c.setSavepoint("sp");
    c.rollback(sp);
    c.commit();
    c.rollback();
    System.out.println("iso=" + c.getTransactionIsolation() + " valid=" + c.isValid(1)
        + " catalog=" + c.getCatalog() + " schema=" + c.getSchema());

    PreparedStatement ps = c.prepareStatement("select x from t where id=?");
    ps.setInt(1, 5);
    ps.setString(2, "hello");
    ps.setObject(3, Boolean.TRUE);
    ps.setNull(4, Types.VARCHAR);
    ps.setDate(5, java.sql.Date.valueOf("2024-02-03"));
    ps.setTimestamp(6, java.sql.Timestamp.valueOf("2024-02-03 04:05:06.123"));
    ps.executeUpdate();
    ResultSet rs = ps.executeQuery();
    System.out.println("rs=" + rs.next() + ":" + rs.getInt(1) + ":" + rs.getObject(2) + ":" + rs.wasNull());
    System.out.println("rs1=" + rs.getString(1) + ":" + rs.getInt(1) + ":" + rs.next());

    DriverPropertyInfo dpi = drv.getPropertyInfo("jdbc:mem:x", null)[0];
    System.out.println("dpi=" + dpi.name + ":" + dpi.value + ":" + dpi.description + ":" + dpi.required);

    DataSource ds = new MemDataSource();
    ds.setLoginTimeout(9);
    Connection dc = ds.getConnection("bob", "pw");
    System.out.println("ds=" + ds.getLoginTimeout() + ":" + (ds.unwrap(DataSource.class) == ds) + ":"
        + ds.isWrapperFor(DataSource.class) + ":" + dc);

    final boolean[] released = {false};
    Driver extra = new Driver() {
      public Connection connect(String u, Properties p) { return null; }
      public boolean acceptsURL(String u) { return false; }
      public DriverPropertyInfo[] getPropertyInfo(String u, Properties p) { return new DriverPropertyInfo[0]; }
      public int getMajorVersion() { return 0; }
      public int getMinorVersion() { return 0; }
      public boolean jdbcCompliant() { return false; }
      public java.util.logging.Logger getParentLogger() { return null; }
    };
    DriverManager.registerDriver(extra, new DriverAction() {
      public void deregister() { released[0] = true; }
    });
    System.out.println("registered=" + countDrivers());
    DriverManager.deregisterDriver(extra);
    System.out.println("deregistered=" + countDrivers() + ":" + released[0]);
    DriverManager.deregisterDriver(drv);
    System.out.println("after=" + countDrivers());

    // SQL exception hierarchy, next/cause chain, BatchUpdate and truncation.
    SQLException ex = new SQLException("boom", "42000", 7);
    SQLException next = new SQLException("next", "08S01");
    ex.setNextException(next);
    int seen = 0;
    for (Throwable tr : ex) {
      seen++;
      System.out.println("it=" + tr.getClass().getSimpleName() + ":" + tr.getMessage());
    }
    System.out.println("ex=" + ex + " state=" + ex.getSQLState() + " code=" + ex.getErrorCode()
        + " next=" + (ex.getNextException() == next) + " seen=" + seen);
    SQLWarning w = new SQLWarning("warn", "01000", 3);
    System.out.println("warn=" + w + ":" + (w instanceof SQLException) + ":" + (w instanceof Iterable)
        + ":" + w.getSQLState());
    w.setNextWarning(new SQLWarning("w2"));
    System.out.println("wnext=" + w.getNextWarning().getMessage());
    BatchUpdateException b = new BatchUpdateException("batch", "23000", 2,
        new int[]{1, Statement.EXECUTE_FAILED});
    System.out.println("batch=" + b.getSQLState() + ":" + b.getErrorCode() + ":"
        + Arrays.toString(b.getUpdateCounts()) + ":" + Arrays.toString(b.getLargeUpdateCounts()));
    DataTruncation dt = new DataTruncation(2, true, false, 100, 10);
    System.out.println("dt=" + dt.getMessage() + ":" + dt.getIndex() + ":" + dt.getParameter() + ":"
        + dt.getRead() + ":" + dt.getDataSize() + ":" + dt.getTransferSize() + ":" + dt.getSQLState());

    // Type mappings and JDBC value types.
    System.out.println("types=" + Types.BIT + "," + Types.INTEGER + "," + Types.VARCHAR + ","
        + Types.BIGINT + "," + Types.DECIMAL + "," + Types.TIMESTAMP + ","
        + Types.TIMESTAMP_WITH_TIMEZONE);
    System.out.println("jdbcType=" + JDBCType.INTEGER.name() + ":" + JDBCType.INTEGER.ordinal() + ":"
        + JDBCType.INTEGER.getVendorTypeNumber() + ":" + JDBCType.INTEGER.getName() + ":"
        + JDBCType.INTEGER.getVendor() + ":" + JDBCType.valueOf(4) + ":" + JDBCType.values().length);
    SQLType st = JDBCType.BIGINT;
    System.out.println("sqltype=" + st.getName() + ":" + st.getVendorTypeNumber() + ":"
        + Enum.valueOf(JDBCType.class, "DECIMAL"));
    java.sql.Date d = java.sql.Date.valueOf("2024-02-03");
    Time tm = Time.valueOf("04:05:06");
    Timestamp ts = Timestamp.valueOf("2024-02-03 04:05:06.123456789");
    System.out.println("date=" + d + ":" + d.toLocalDate() + ":" + d.getTime());
    System.out.println("time=" + tm + ":" + tm.toLocalTime() + ":" + tm.getTime());
    System.out.println("timestamp=" + ts + ":" + ts.getTime() + ":" + ts.getNanos() + ":"
        + ts.toInstant() + ":" + ts.toLocalDateTime() + ":"
        + Timestamp.from(java.time.Instant.ofEpochSecond(10, 500000000)));
    String[] lenientTimes = {"24:00:00", "25:00:00", "12:60:00", "00:00:60",
        "-01:00:00", "100:00:00"};
    for (String s : lenientTimes) {
      Time lt = Time.valueOf(s);
      System.out.println("lenientTime=" + s + ":" + lt + ":" + lt.getTime());
    }
    String[] badTimes = {"", "abc", "01:02:03.5", "2147483648:00:00"};
    for (String s : badTimes) {
      try { Time.valueOf(s); System.out.println("badTime=" + s + ":ok"); }
      catch (RuntimeException e) { System.out.println("badTime=" + s + ":" + e.getClass().getSimpleName()); }
    }
    Timestamp h0 = new Timestamp(0);
    h0.setNanos(123456789);
    Timestamp h1 = new Timestamp(123);
    Timestamp h2 = new Timestamp(1000);
    h2.setNanos(123456789);
    Timestamp h3 = new Timestamp(1500);
    Timestamp h4 = new Timestamp(-1500);
    System.out.println("tsHash=" + h0.hashCode() + "," + h1.hashCode() + ","
        + h2.hashCode() + "," + h3.hashCode() + "," + h4.hashCode());
    try { d.getHours(); }
    catch (IllegalArgumentException e) { System.out.println("dateHours=" + e.getMessage()); }
    try { d.toInstant(); }
    catch (UnsupportedOperationException e) { System.out.println("dateInstant=unsupported"); }
  }

  static int countDrivers() {
    int n = 0;
    Enumeration<Driver> en = DriverManager.getDrivers();
    while (en.hasMoreElements()) { en.nextElement(); n++; }
    return n;
  }
}
`

const jdbcJniJava = `
import java.sql.*;
public class JdbcJni {
  public static void main(String[] args) throws Exception {
    System.setProperty("java.library.path", args[0]);
    Connection c = DriverManager.getConnection("jdbc:jni:test");
    System.out.println("catalog=" + c.getCatalog());
  }
}
`

const jdbcJniDriverJava = `
import java.lang.reflect.*;
import java.sql.*;
import java.util.*;
public class JniDriver implements Driver {
  static {
    System.loadLibrary("jdbcjni");
    try { DriverManager.registerDriver(new JniDriver()); }
    catch (SQLException e) { throw new RuntimeException(e); }
  }
  private static native String nativeCatalog();
  public Connection connect(String url, Properties info) throws SQLException {
    if (!acceptsURL(url)) return null;
    final String cat = nativeCatalog();
    return (Connection) Proxy.newProxyInstance(JniDriver.class.getClassLoader(),
        new Class<?>[]{Connection.class}, new InvocationHandler() {
          public Object invoke(Object proxy, Method m, Object[] a) {
            if (m.getName().equals("getCatalog")) return cat;
            if (m.getReturnType() == boolean.class) return Boolean.FALSE;
            if (m.getReturnType() == int.class) return Integer.valueOf(0);
            return null;
          }
        });
  }
  public boolean acceptsURL(String url) { return url != null && url.startsWith("jdbc:jni:"); }
  public DriverPropertyInfo[] getPropertyInfo(String url, Properties info) { return new DriverPropertyInfo[0]; }
  public int getMajorVersion() { return 1; }
  public int getMinorVersion() { return 0; }
  public boolean jdbcCompliant() { return false; }
  public java.util.logging.Logger getParentLogger() { return null; }
}
`

const jdbcJniC = `
#include <jni.h>
JNIEXPORT jstring JNICALL Java_JniDriver_nativeCatalog(JNIEnv *env, jclass cls) {
    (void)cls;
    return (*env)->NewStringUTF(env, "native-ok");
}
`
