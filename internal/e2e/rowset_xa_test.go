package e2e

import (
	"os"
	"path/filepath"
	"testing"
)

// TestRowSetXA diffs the native rowset provider and XA implementation against
// HotSpot: CachedRowSet navigation/updates/copies/metadata, WebRowSet XML
// round-trips, JdbcRowSet execution over a JDBC driver, RowSetWarning chains,
// and XAResource/Xid/XAException transaction semantics.
func TestRowSetXA(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "RowSetXaProbe.java")
	if err := os.WriteFile(src, []byte(rowsetXAMainJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)

	jvmDir := filepath.Join(tmp, "jvm")
	natDir := filepath.Join(tmp, "nat")
	for _, d := range []string{jvmDir, natDir} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	want := run(t, jvmDir, "java", "-cp", classes, "RowSetXaProbe")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "rowsetxa")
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

const rowsetXAMainJava = `import java.io.*;
import java.lang.reflect.*;
import java.sql.*;
import java.util.*;
import javax.sql.*;
import javax.sql.rowset.*;
import javax.transaction.xa.*;

public class RowSetXaProbe {
  static ResultSet rs() {
    final Object[][] rows = {{1, "alpha", true, 10.5}, {2, "beta", false, null}, {3, "gamma", true, 30.25}};
    final String[] names = {"ID", "NAME", "ACTIVE", "SCORE"};
    final int[] types = {Types.INTEGER, Types.VARCHAR, Types.BOOLEAN, Types.DOUBLE};
    final int[] idx = {-1};
    InvocationHandler mh = (p, m, a) -> {
      String n = m.getName();
      if (n.equals("getColumnCount")) return 4;
      if (n.equals("getColumnName") || n.equals("getColumnLabel")) return names[(Integer) a[0] - 1];
      if (n.equals("getColumnType")) return types[(Integer) a[0] - 1];
      if (n.equals("getColumnTypeName")) return ((Integer) a[0] - 1 == 3) ? "DOUBLE" : "TEXT";
      if (n.equals("getColumnClassName")) return "java.lang.Object";
      if (n.equals("getTableName")) return "T";
      if (n.equals("getSchemaName") || n.equals("getCatalogName")) return "";
      if (n.equals("getColumnDisplaySize")) return 16;
      if (n.equals("getPrecision")) return 10;
      if (n.equals("getScale")) return 0;
      if (n.equals("isNullable")) return ResultSetMetaData.columnNullable;
      if (m.getReturnType() == boolean.class) return true;
      if (m.getReturnType() == int.class) return 0;
      return null;
    };
    InvocationHandler rh = (p, m, a) -> {
      String n = m.getName();
      if (n.equals("next")) { idx[0]++; return idx[0] < rows.length; }
      if (n.equals("getObject")) {
        int c = (a[0] instanceof Integer) ? (Integer) a[0] - 1 : Arrays.asList(names).indexOf(a[0]);
        return rows[idx[0]][c];
      }
      if (n.equals("getMetaData")) return Proxy.newProxyInstance(RowSetXaProbe.class.getClassLoader(), new Class[]{ResultSetMetaData.class}, mh);
      if (n.equals("close")) return null;
      if (m.getReturnType() == boolean.class) return false;
      if (m.getReturnType() == int.class) return 0;
      return null;
    };
    return (ResultSet) Proxy.newProxyInstance(RowSetXaProbe.class.getClassLoader(), new Class[]{ResultSet.class}, rh);
  }

  static class TestXid implements Xid {
    public int getFormatId() { return 11; }
    public byte[] getGlobalTransactionId() { return new byte[]{1, 2, 3}; }
    public byte[] getBranchQualifier() { return new byte[]{4}; }
  }
  static class TestResource implements XAResource {
    Xid xid; int timeout; boolean prepared;
    public void start(Xid x, int flags) throws XAException { xid = x; System.out.println("xa-start=" + flags); }
    public void end(Xid x, int flags) throws XAException { System.out.println("xa-end=" + flags); }
    public int prepare(Xid x) throws XAException { prepared = true; return XA_OK; }
    public void commit(Xid x, boolean one) throws XAException { System.out.println("xa-commit=" + one + ":" + prepared); xid = null; }
    public void rollback(Xid x) throws XAException { xid = null; }
    public void forget(Xid x) throws XAException {}
    public Xid[] recover(int flag) throws XAException { return xid == null ? new Xid[0] : new Xid[]{xid}; }
    public boolean isSameRM(XAResource o) { return o == this; }
    public int getTransactionTimeout() { return timeout; }
    public boolean setTransactionTimeout(int s) { timeout = s; return true; }
  }

  public static void main(String[] args) throws Exception {
    RowSetFactory f = RowSetProvider.newFactory();
    CachedRowSet c = f.createCachedRowSet();
    c.setTableName("T");
    c.setKeyColumns(new int[]{1});
    c.populate(rs());
    ResultSetMetaData md = c.getMetaData();
    System.out.println("meta=" + md.getColumnCount() + ":" + md.getColumnName(2) + ":" + md.getColumnLabel(3) + ":"
        + md.getColumnType(1) + ":" + md.getColumnTypeName(4) + ":" + md.isNullable(2));
    System.out.println("base=" + c.size() + ":" + c.getTableName() + ":" + Arrays.toString(c.getKeyColumns())
        + ":" + c.getType() + ":" + c.getConcurrency());
    c.beforeFirst();
    while (c.next()) {
      System.out.println("r=" + c.getRow() + ":" + c.getInt(1) + ":" + c.getString("NAME") + ":"
          + c.getBoolean(3) + ":" + c.getObject(4) + ":" + c.wasNull());
    }
    System.out.println("nav=" + c.first() + ":" + c.getInt(1) + ":" + c.last() + ":" + c.getInt(1)
        + ":" + c.previous() + ":" + c.getInt(1) + ":" + c.absolute(2) + ":" + c.getInt(1)
        + ":" + c.relative(-1) + ":" + c.getInt(1) + ":" + c.findColumn("SCORE"));
    c.updateString(2, "ALPHA");
    c.updateInt(1, 9);
    c.updateRow();
    System.out.println("upd=" + c.rowUpdated() + ":" + c.columnUpdated(1) + ":" + c.columnUpdated(3)
        + ":" + c.getInt(1) + ":" + c.getString(2));
    c.next();
    c.deleteRow();
    System.out.println("del=" + c.rowDeleted() + ":" + c.size());
    c.undoDelete();
    System.out.println("undel=" + c.rowDeleted());
    CachedRowSet cp = c.createCopy();
    System.out.println("copy=" + cp.size() + ":" + cp.getMetaData().getColumnName(1) + ":" + cp.first() + ":" + cp.getInt(1));
    RowSetMetaDataImpl impl = new RowSetMetaDataImpl();
    impl.setColumnCount(1);
    impl.setColumnName(1, "K");
    impl.setColumnType(1, Types.BIGINT);
    impl.setNullable(1, ResultSetMetaData.columnNoNulls);
    System.out.println("impl=" + impl.getColumnCount() + ":" + impl.getColumnName(1) + ":"
        + impl.getColumnClassName(1) + ":" + impl.isNullable(1));
    RowSetWarning w1 = new RowSetWarning("one");
    RowSetWarning w2 = new RowSetWarning("two", "01000", 5);
    w1.setNextWarning(w2);
    System.out.println("warn=" + w1.getMessage() + ":" + w1.getNextWarning().getMessage() + ":"
        + w2.getSQLState() + ":" + w2.getErrorCode());

    WebRowSet web = f.createWebRowSet();
    web.populate(rs());
    StringWriter sw = new StringWriter();
    web.writeXml(sw);
    WebRowSet web2 = f.createWebRowSet();
    web2.readXml(new StringReader(sw.toString()));
    System.out.println("web=" + web2.size() + ":" + web2.getMetaData().getColumnName(2));
    web2.beforeFirst();
    while (web2.next()) System.out.println("wr=" + web2.getInt(1) + ":" + web2.getString(2) + ":" + web2.getObject(4));
    ByteArrayOutputStream bos = new ByteArrayOutputStream();
    web.writeXml(bos);
    WebRowSet web3 = f.createWebRowSet();
    web3.readXml(new ByteArrayInputStream(bos.toByteArray()));
    web3.last();
    System.out.println("web3=" + web3.size() + ":" + web3.getInt(1) + ":" + web3.getString(2));

    final Object[][] jrows = {{5, "live"}};
    final String[] jnames = {"ID", "NAME"};
    final int[] jidx = {-1};
    InvocationHandler jmh = (p, m, a) -> {
      String n = m.getName();
      if (n.equals("getColumnCount")) return 2;
      if (n.equals("getColumnName") || n.equals("getColumnLabel")) return jnames[(Integer) a[0] - 1];
      if (n.equals("getColumnType")) return (Integer) a[0] == 1 ? Types.INTEGER : Types.VARCHAR;
      if (n.equals("getColumnTypeName")) return (Integer) a[0] == 1 ? "INTEGER" : "VARCHAR";
      if (n.equals("getColumnClassName")) return "java.lang.Object";
      if (n.equals("getTableName") || n.equals("getSchemaName") || n.equals("getCatalogName")) return "";
      if (n.equals("isNullable")) return ResultSetMetaData.columnNullable;
      if (m.getReturnType() == boolean.class) return false;
      if (m.getReturnType() == int.class) return 0;
      return null;
    };
    InvocationHandler jrh = (p, m, a) -> {
      String n = m.getName();
      if (n.equals("next")) { jidx[0]++; return jidx[0] < jrows.length; }
      if (n.equals("getObject")) return jrows[jidx[0]][(Integer) a[0] - 1];
      if (n.equals("getInt")) return jrows[jidx[0]][(Integer) a[0] - 1];
      if (n.equals("getString")) return jrows[jidx[0]][(Integer) a[0] - 1];
      if (n.equals("getMetaData")) return Proxy.newProxyInstance(RowSetXaProbe.class.getClassLoader(), new Class[]{ResultSetMetaData.class}, jmh);
      if (m.getReturnType() == boolean.class) return false;
      if (m.getReturnType() == int.class) return 0;
      return null;
    };
    InvocationHandler jstm = (p, m, a) -> {
      String n = m.getName();
      if (n.equals("executeQuery")) {
        jidx[0] = -1;
        return Proxy.newProxyInstance(RowSetXaProbe.class.getClassLoader(), new Class[]{ResultSet.class}, jrh);
      }
      if (m.getReturnType() == boolean.class) return false;
      if (m.getReturnType() == int.class) return 1;
      return null;
    };
    InvocationHandler jch = (p, m, a) -> {
      String n = m.getName();
      if (n.equals("prepareStatement") || n.equals("createStatement"))
        return Proxy.newProxyInstance(RowSetXaProbe.class.getClassLoader(), new Class[]{PreparedStatement.class}, jstm);
      if (n.equals("getAutoCommit")) return Boolean.TRUE;
      if (n.equals("toString")) return "conn";
      if (m.getReturnType() == boolean.class) return false;
      if (m.getReturnType() == int.class) return 0;
      return null;
    };
    final Connection conn = (Connection) Proxy.newProxyInstance(RowSetXaProbe.class.getClassLoader(), new Class[]{Connection.class}, jch);
    DriverManager.registerDriver(new Driver() {
      public Connection connect(String url, Properties info) { return url != null && url.startsWith("jdbc:rowset:") ? conn : null; }
      public boolean acceptsURL(String url) { return url != null && url.startsWith("jdbc:rowset:"); }
      public DriverPropertyInfo[] getPropertyInfo(String url, Properties info) { return new DriverPropertyInfo[0]; }
      public int getMajorVersion() { return 1; }
      public int getMinorVersion() { return 0; }
      public boolean jdbcCompliant() { return false; }
      public java.util.logging.Logger getParentLogger() { return null; }
    });
    JdbcRowSet j = f.createJdbcRowSet();
    j.setUrl("jdbc:rowset:x");
    j.setCommand("select id, name from t");
    j.execute();
    int jn = 0;
    String jv = "";
    while (j.next()) { jn++; jv = j.getInt(1) + ":" + j.getString(2); }
    System.out.println("jdbc=" + jn + ":" + jv + ":" + j.getAutoCommit());

    TestXid xid = new TestXid();
    TestResource r = new TestResource();
    System.out.println("xa=" + xid.getFormatId() + ":" + xid.getGlobalTransactionId().length + ":" + xid.getBranchQualifier().length);
    r.setTransactionTimeout(15);
    r.start(xid, XAResource.TMNOFLAGS);
    r.end(xid, XAResource.TMSUCCESS);
    System.out.println("xa-prep=" + r.prepare(xid) + ":" + r.recover(XAResource.TMSTARTRSCAN).length + ":" + r.getTransactionTimeout());
    r.commit(xid, false);
    XAException xe = new XAException(XAException.XAER_RMERR);
    XAException xs = new XAException("bad");
    System.out.println("xa-exc=" + xe.errorCode + ":" + xs.errorCode + ":" + xs.getMessage() + ":" + (r.recover(XAResource.TMSTARTRSCAN).length));
  }
}
`
