package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestJDBCSQLite runs a JDBC query against SQLite through a JNI driver: the
// Java Driver/Connection/PreparedStatement/ResultSet implementation calls a
// small shared library that binds libsqlite3 with JNI. Output is compared
// with HotSpot running the same classes and library.
func TestJDBCSQLite(t *testing.T) {
	need(t, "clang", "javac", "java")
	if !sqliteAvailable() {
		t.Skip("sqlite3 shared library not found")
	}
	jc := buildJC(t)
	root := repoRoot(t)
	tmp := t.TempDir()

	mainSrc := filepath.Join(tmp, "Main.java")
	driverSrc := filepath.Join(tmp, "SQLiteDriver.java")
	nativeSrc := filepath.Join(tmp, "SQLiteNative.java")
	if err := os.WriteFile(mainSrc, []byte(jdbcSQLiteMainJava), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(driverSrc, []byte(jdbcSQLiteDriverJava), 0o644); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(nativeSrc, []byte(jdbcSQLiteNativeJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, mainSrc, driverSrc, nativeSrc)
	svcDir := filepath.Join(classes, "META-INF", "services")
	if err := os.MkdirAll(svcDir, 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(filepath.Join(svcDir, "java.sql.Driver"), []byte("SQLiteDriver\n"), 0o644); err != nil {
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
	cSrc := filepath.Join(tmp, "jdbcsqlite.c")
	if err := os.WriteFile(cSrc, []byte(jdbcSQLiteC), 0o644); err != nil {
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
	lib := filepath.Join(tmp, "libjdbcsqlite"+ext)
	args = append(args, "-I", include, "-I", platformInclude, cSrc, "-o", lib)
	if runtime.GOOS == "linux" {
		args = append(args, "-ldl")
	}
	if r := run(t, root, "clang", args...); r.code != 0 {
		t.Fatalf("compile SQLite JNI library: %s", r.err)
	}

	want := run(t, tmp, "java", "-Djava.library.path="+tmp, "-cp", classes, "Main", tmp)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "jdbcsqlite-bin")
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
	if !strings.Contains(got.out, "prep=true:carol:3.25") || !strings.Contains(got.out, "err=ok:true") {
		t.Fatalf("SQLite JDBC query did not run:\n%s", got.out)
	}
}

func sqliteAvailable() bool {
	if runtime.GOOS == "darwin" {
		return true
	}
	for _, p := range []string{
		"/usr/lib/x86_64-linux-gnu/libsqlite3.so.0",
		"/usr/lib/aarch64-linux-gnu/libsqlite3.so.0",
		"/usr/lib/x86_64-linux-gnu/libsqlite3.so",
		"/usr/lib/aarch64-linux-gnu/libsqlite3.so",
		"/usr/lib64/libsqlite3.so.0",
		"/lib/x86_64-linux-gnu/libsqlite3.so.0",
	} {
		if _, err := os.Stat(p); err == nil {
			return true
		}
	}
	return false
}

const jdbcSQLiteC = `#include <jni.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef void (*sqlite3_destructor_type)(void *);
#define SQLITE_OK 0
#define SQLITE_ROW 100
#define SQLITE_DONE 101
#define SQLITE_NULL 5
#define SQLITE_TRANSIENT ((sqlite3_destructor_type)-1)

static void *g_lib;
static int g_ok;
static int (*p_open)(const char *, sqlite3 **);
static int (*p_close)(sqlite3 *);
static int (*p_exec)(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **);
static const char *(*p_errmsg)(sqlite3 *);
static int (*p_changes)(sqlite3 *);
static long long (*p_last_insert_rowid)(sqlite3 *);
static int (*p_prepare_v2)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **);
static int (*p_bind_int)(sqlite3_stmt *, int, int);
static int (*p_bind_int64)(sqlite3_stmt *, int, long long);
static int (*p_bind_double)(sqlite3_stmt *, int, double);
static int (*p_bind_text)(sqlite3_stmt *, int, const char *, int, sqlite3_destructor_type);
static int (*p_bind_null)(sqlite3_stmt *, int);
static int (*p_step)(sqlite3_stmt *);
static int (*p_column_int)(sqlite3_stmt *, int);
static long long (*p_column_int64)(sqlite3_stmt *, int);
static double (*p_column_double)(sqlite3_stmt *, int);
static const unsigned char *(*p_column_text)(sqlite3_stmt *, int);
static int (*p_column_type)(sqlite3_stmt *, int);
static const char *(*p_column_name)(sqlite3_stmt *, int);
static int (*p_finalize)(sqlite3_stmt *);
static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static char g_err[256];

static void load_sqlite(void) {
  const char *cands[] = {
    "libsqlite3.so.0", "libsqlite3.so", "libsqlite3.dylib",
    "/usr/lib/x86_64-linux-gnu/libsqlite3.so.0",
    "/usr/lib/aarch64-linux-gnu/libsqlite3.so.0",
    "/usr/lib/x86_64-linux-gnu/libsqlite3.so",
    "/usr/lib/aarch64-linux-gnu/libsqlite3.so",
    "/usr/lib/libsqlite3.dylib", "/usr/lib/system/libsqlite3.dylib",
    "sqlite3.dll", NULL
  };
  for (int i = 0; cands[i] != NULL; i++) {
    void *h = dlopen(cands[i], RTLD_NOW | RTLD_GLOBAL);
    if (h == NULL) continue;
    p_open = (int (*)(const char *, sqlite3 **))dlsym(h, "sqlite3_open");
    p_close = (int (*)(sqlite3 *))dlsym(h, "sqlite3_close");
    p_exec = (int (*)(sqlite3 *, const char *, int (*)(void *, int, char **, char **), void *, char **))dlsym(h, "sqlite3_exec");
    p_errmsg = (const char *(*)(sqlite3 *))dlsym(h, "sqlite3_errmsg");
    p_changes = (int (*)(sqlite3 *))dlsym(h, "sqlite3_changes");
    p_last_insert_rowid = (long long (*)(sqlite3 *))dlsym(h, "sqlite3_last_insert_rowid");
    p_prepare_v2 = (int (*)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **))dlsym(h, "sqlite3_prepare_v2");
    p_bind_int = (int (*)(sqlite3_stmt *, int, int))dlsym(h, "sqlite3_bind_int");
    p_bind_int64 = (int (*)(sqlite3_stmt *, int, long long))dlsym(h, "sqlite3_bind_int64");
    p_bind_double = (int (*)(sqlite3_stmt *, int, double))dlsym(h, "sqlite3_bind_double");
    p_bind_text = (int (*)(sqlite3_stmt *, int, const char *, int, sqlite3_destructor_type))dlsym(h, "sqlite3_bind_text");
    p_bind_null = (int (*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_bind_null");
    p_step = (int (*)(sqlite3_stmt *))dlsym(h, "sqlite3_step");
    p_column_int = (int (*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_column_int");
    p_column_int64 = (long long (*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_column_int64");
    p_column_double = (double (*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_column_double");
    p_column_text = (const unsigned char *(*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_column_text");
    p_column_type = (int (*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_column_type");
    p_column_name = (const char *(*)(sqlite3_stmt *, int))dlsym(h, "sqlite3_column_name");
    p_finalize = (int (*)(sqlite3_stmt *))dlsym(h, "sqlite3_finalize");
    if (p_open && p_close && p_exec && p_errmsg && p_changes && p_last_insert_rowid &&
        p_prepare_v2 && p_bind_int && p_bind_int64 && p_bind_double && p_bind_text &&
        p_bind_null && p_step && p_column_int && p_column_int64 && p_column_double &&
        p_column_text && p_column_type && p_column_name && p_finalize) {
      g_lib = h; g_ok = 1; return;
    }
    dlclose(h);
  }
  snprintf(g_err, sizeof g_err, "libsqlite3 is not available");
}

static int ensure(JNIEnv *env) {
  pthread_once(&g_once, load_sqlite);
  if (g_ok) return 1;
  jclass ex = (*env)->FindClass(env, "java/sql/SQLException");
  if (ex != NULL) (*env)->ThrowNew(env, ex, g_err);
  return 0;
}
static void throw_sql(JNIEnv *env, const char *msg) {
  jclass ex = (*env)->FindClass(env, "java/sql/SQLException");
  if (ex != NULL) (*env)->ThrowNew(env, ex, msg ? msg : "sqlite error");
}
static const char *get_utf(JNIEnv *env, jstring s, char **out) {
  if (s == NULL) { *out = NULL; return NULL; }
  const char *u = (*env)->GetStringUTFChars(env, s, NULL);
  *out = (char *)u;
  return u;
}
static void put_utf(JNIEnv *env, jstring s, char *u) {
  if (s != NULL && u != NULL) (*env)->ReleaseStringUTFChars(env, s, u);
}

JNIEXPORT jlong JNICALL Java_SQLiteNative_open(JNIEnv *env, jclass cls, jstring path) {
  (void)cls;
  if (!ensure(env)) return 0;
  char *u = NULL; const char *p = get_utf(env, path, &u);
  sqlite3 *db = NULL;
  int rc = p_open(p != NULL ? p : ":memory:", &db);
  put_utf(env, path, u);
  if (rc != SQLITE_OK) {
    throw_sql(env, db != NULL ? p_errmsg(db) : "sqlite open failed");
    if (db != NULL) p_close(db);
    return 0;
  }
  return (jlong)(intptr_t)db;
}
JNIEXPORT jint JNICALL Java_SQLiteNative_execUpdate(JNIEnv *env, jclass cls, jlong db, jstring sql) {
  (void)cls;
  if (!ensure(env) || db == 0) return 0;
  char *u = NULL; const char *s = get_utf(env, sql, &u);
  int rc = p_exec((sqlite3 *)(intptr_t)db, s != NULL ? s : "", NULL, NULL, NULL);
  put_utf(env, sql, u);
  if (rc != SQLITE_OK) { throw_sql(env, p_errmsg((sqlite3 *)(intptr_t)db)); return 0; }
  return (jint)p_changes((sqlite3 *)(intptr_t)db);
}
JNIEXPORT jlong JNICALL Java_SQLiteNative_prepare(JNIEnv *env, jclass cls, jlong db, jstring sql) {
  (void)cls;
  if (!ensure(env) || db == 0) return 0;
  char *u = NULL; const char *s = get_utf(env, sql, &u);
  sqlite3_stmt *stmt = NULL;
  int rc = p_prepare_v2((sqlite3 *)(intptr_t)db, s != NULL ? s : "", -1, &stmt, NULL);
  put_utf(env, sql, u);
  if (rc != SQLITE_OK) { throw_sql(env, p_errmsg((sqlite3 *)(intptr_t)db)); return 0; }
  return (jlong)(intptr_t)stmt;
}
JNIEXPORT void JNICALL Java_SQLiteNative_bindInt(JNIEnv *env, jclass cls, jlong stmt, jint idx, jint v) {
  (void)env; (void)cls;
  if (stmt != 0 && p_bind_int) p_bind_int((sqlite3_stmt *)(intptr_t)stmt, idx, v);
}
JNIEXPORT void JNICALL Java_SQLiteNative_bindLong(JNIEnv *env, jclass cls, jlong stmt, jint idx, jlong v) {
  (void)env; (void)cls;
  if (stmt != 0 && p_bind_int64) p_bind_int64((sqlite3_stmt *)(intptr_t)stmt, idx, (long long)v);
}
JNIEXPORT void JNICALL Java_SQLiteNative_bindDouble(JNIEnv *env, jclass cls, jlong stmt, jint idx, jdouble v) {
  (void)env; (void)cls;
  if (stmt != 0 && p_bind_double) p_bind_double((sqlite3_stmt *)(intptr_t)stmt, idx, v);
}
JNIEXPORT void JNICALL Java_SQLiteNative_bindString(JNIEnv *env, jclass cls, jlong stmt, jint idx, jstring val) {
  (void)cls;
  if (stmt == 0 || !p_bind_text) return;
  char *u = NULL; const char *s = get_utf(env, val, &u);
  p_bind_text((sqlite3_stmt *)(intptr_t)stmt, idx, s, s != NULL ? (int)strlen(s) : 0, SQLITE_TRANSIENT);
  put_utf(env, val, u);
}
JNIEXPORT void JNICALL Java_SQLiteNative_bindNull(JNIEnv *env, jclass cls, jlong stmt, jint idx) {
  (void)env; (void)cls;
  if (stmt != 0 && p_bind_null) p_bind_null((sqlite3_stmt *)(intptr_t)stmt, idx);
}
JNIEXPORT jint JNICALL Java_SQLiteNative_step(JNIEnv *env, jclass cls, jlong stmt) {
  (void)env; (void)cls;
  if (stmt == 0 || !p_step) return -1;
  return (jint)p_step((sqlite3_stmt *)(intptr_t)stmt);
}
JNIEXPORT jint JNICALL Java_SQLiteNative_columnInt(JNIEnv *env, jclass cls, jlong stmt, jint col) {
  (void)env; (void)cls;
  return (stmt != 0 && p_column_int) ? (jint)p_column_int((sqlite3_stmt *)(intptr_t)stmt, col) : 0;
}
JNIEXPORT jlong JNICALL Java_SQLiteNative_columnLong(JNIEnv *env, jclass cls, jlong stmt, jint col) {
  (void)env; (void)cls;
  return (stmt != 0 && p_column_int64) ? (jlong)p_column_int64((sqlite3_stmt *)(intptr_t)stmt, col) : 0;
}
JNIEXPORT jdouble JNICALL Java_SQLiteNative_columnDouble(JNIEnv *env, jclass cls, jlong stmt, jint col) {
  (void)env; (void)cls;
  return (stmt != 0 && p_column_double) ? (jdouble)p_column_double((sqlite3_stmt *)(intptr_t)stmt, col) : 0;
}
JNIEXPORT jint JNICALL Java_SQLiteNative_columnType(JNIEnv *env, jclass cls, jlong stmt, jint col) {
  (void)env; (void)cls;
  return (stmt != 0 && p_column_type) ? (jint)p_column_type((sqlite3_stmt *)(intptr_t)stmt, col) : SQLITE_NULL;
}
JNIEXPORT jstring JNICALL Java_SQLiteNative_columnString(JNIEnv *env, jclass cls, jlong stmt, jint col) {
  (void)cls;
  if (stmt == 0 || !p_column_text) return NULL;
  const unsigned char *s = p_column_text((sqlite3_stmt *)(intptr_t)stmt, col);
  return s != NULL ? (*env)->NewStringUTF(env, (const char *)s) : NULL;
}
JNIEXPORT jstring JNICALL Java_SQLiteNative_columnName(JNIEnv *env, jclass cls, jlong stmt, jint col) {
  (void)cls;
  if (stmt == 0 || !p_column_name) return NULL;
  const char *s = p_column_name((sqlite3_stmt *)(intptr_t)stmt, col);
  return s != NULL ? (*env)->NewStringUTF(env, s) : NULL;
}
JNIEXPORT void JNICALL Java_SQLiteNative_finalizeStmt(JNIEnv *env, jclass cls, jlong stmt) {
  (void)env; (void)cls;
  if (stmt != 0 && p_finalize) p_finalize((sqlite3_stmt *)(intptr_t)stmt);
}
JNIEXPORT jint JNICALL Java_SQLiteNative_changes(JNIEnv *env, jclass cls, jlong db) {
  (void)env; (void)cls;
  return (db != 0 && p_changes) ? (jint)p_changes((sqlite3 *)(intptr_t)db) : 0;
}
JNIEXPORT jlong JNICALL Java_SQLiteNative_lastInsertRowid(JNIEnv *env, jclass cls, jlong db) {
  (void)env; (void)cls;
  return (db != 0 && p_last_insert_rowid) ? (jlong)p_last_insert_rowid((sqlite3 *)(intptr_t)db) : 0;
}
JNIEXPORT void JNICALL Java_SQLiteNative_close(JNIEnv *env, jclass cls, jlong db) {
  (void)env; (void)cls;
  if (db != 0 && p_close) p_close((sqlite3 *)(intptr_t)db);
}
JNIEXPORT jstring JNICALL Java_SQLiteNative_lastError(JNIEnv *env, jclass cls, jlong db) {
  (void)cls;
  if (db == 0 || !p_errmsg) return (*env)->NewStringUTF(env, "not open");
  return (*env)->NewStringUTF(env, p_errmsg((sqlite3 *)(intptr_t)db));
}
`

const jdbcSQLiteNativeJava = `public final class SQLiteNative {
  static native long open(String path);
  static native int execUpdate(long db, String sql);
  static native long prepare(long db, String sql);
  static native void bindInt(long stmt, int idx, int v);
  static native void bindLong(long stmt, int idx, long v);
  static native void bindDouble(long stmt, int idx, double v);
  static native void bindString(long stmt, int idx, String v);
  static native void bindNull(long stmt, int idx);
  static native int step(long stmt);
  static native int columnInt(long stmt, int col);
  static native long columnLong(long stmt, int col);
  static native double columnDouble(long stmt, int col);
  static native int columnType(long stmt, int col);
  static native String columnString(long stmt, int col);
  static native String columnName(long stmt, int col);
  static native void finalizeStmt(long stmt);
  static native int changes(long db);
  static native long lastInsertRowid(long db);
  static native void close(long db);
  static native String lastError(long db);
}
`

const jdbcSQLiteDriverJava = `import java.lang.reflect.*;
import java.sql.*;
import java.util.*;

public class SQLiteDriver implements Driver {
  static {
    try {
      System.loadLibrary("jdbcsqlite");
      DriverManager.registerDriver(new SQLiteDriver());
    } catch (Exception e) {
      throw new RuntimeException(e);
    }
  }
  static String pathOf(String url) {
    String p = url.substring("jdbc:sqlite:".length());
    return p.length() == 0 ? ":memory:" : p;
  }
  public boolean acceptsURL(String url) { return url != null && url.startsWith("jdbc:sqlite:"); }
  public DriverPropertyInfo[] getPropertyInfo(String u, Properties p) { return new DriverPropertyInfo[0]; }
  public int getMajorVersion() { return 1; }
  public int getMinorVersion() { return 0; }
  public boolean jdbcCompliant() { return false; }
  public java.util.logging.Logger getParentLogger() { return null; }

  static Object proxy(Class<?> iface, InvocationHandler h) {
    return Proxy.newProxyInstance(SQLiteDriver.class.getClassLoader(), new Class<?>[]{iface}, h);
  }
  static SQLException error(long db) { return new SQLException(SQLiteNative.lastError(db)); }

  public Connection connect(String url, Properties info) throws SQLException {
    if (!acceptsURL(url)) return null;
    final long db = SQLiteNative.open(pathOf(url));
    if (db == 0) throw new SQLException("open failed");
    final boolean[] auto = {true};
    final boolean[] tx = {false};
    final boolean[] closed = {false};
    final InvocationHandler h = new InvocationHandler() {
      public Object invoke(Object proxy, Method m, Object[] a) throws Throwable {
        String n = m.getName();
        if (n.equals("createStatement")) return statement(db);
        if (n.equals("prepareStatement")) return prepared(db, (String) a[0]);
        if (n.equals("close")) {
          if (!closed[0]) { closed[0] = true; SQLiteNative.close(db); }
          return null;
        }
        if (n.equals("isClosed")) return Boolean.valueOf(closed[0]);
        if (n.equals("getAutoCommit")) return Boolean.valueOf(auto[0]);
        if (n.equals("setAutoCommit")) {
          boolean want = ((Boolean) a[0]).booleanValue();
          if (want != auto[0]) {
            if (want) {
              if (tx[0]) { SQLiteNative.execUpdate(db, "commit"); tx[0] = false; }
            } else if (!tx[0]) {
              SQLiteNative.execUpdate(db, "begin");
              tx[0] = true;
            }
            auto[0] = want;
          }
          return null;
        }
        if (n.equals("commit")) {
          if (tx[0]) { SQLiteNative.execUpdate(db, "commit"); tx[0] = false; }
          return null;
        }
        if (n.equals("rollback")) {
          if (tx[0]) { SQLiteNative.execUpdate(db, "rollback"); tx[0] = false; }
          return null;
        }
        if (n.equals("getTransactionIsolation")) return Integer.valueOf(Connection.TRANSACTION_READ_COMMITTED);
        if (n.equals("isValid")) return Boolean.TRUE;
        if (n.equals("getWarnings") || n.equals("clearWarnings") || n.equals("getCatalog")) return null;
        if (n.equals("unwrap")) return a[0];
        if (n.equals("isWrapperFor")) return Boolean.FALSE;
        if (n.equals("toString")) return "SQLiteConnection";
        if (n.equals("hashCode")) return Integer.valueOf(System.identityHashCode(proxy));
        if (n.equals("equals")) return Boolean.valueOf(proxy == a[0]);
        throw new UnsupportedOperationException("Connection." + n);
      }
    };
    return (Connection) proxy(Connection.class, h);
  }

  static Statement statement(final long db) {
    final int[] updateCount = {-1};
    final boolean[] stClosed = {false};
    final ResultSet[] lastRs = {null};
    final InvocationHandler h = new InvocationHandler() {
      public Object invoke(Object proxy, Method m, Object[] a) throws Throwable {
        String n = m.getName();
        if (n.equals("executeUpdate")) {
          int c = SQLiteNative.execUpdate(db, (String) a[0]);
          updateCount[0] = c;
          return Integer.valueOf(c);
        }
        if (n.equals("executeQuery")) {
          long stmt = SQLiteNative.prepare(db, (String) a[0]);
          if (stmt == 0) throw error(db);
          ResultSet rs = resultSet(db, stmt);
          lastRs[0] = rs;
          return rs;
        }
        if (n.equals("close")) {
          stClosed[0] = true;
          if (lastRs[0] != null) lastRs[0].close();
          return null;
        }
        if (n.equals("isClosed")) return Boolean.valueOf(stClosed[0]);
        if (n.equals("getUpdateCount")) return Integer.valueOf(updateCount[0]);
        if (n.equals("getResultSet")) return lastRs[0];
        if (n.equals("getWarnings") || n.equals("clearWarnings")) return null;
        if (n.equals("toString")) return "SQLiteStatement";
        if (n.equals("hashCode")) return Integer.valueOf(System.identityHashCode(proxy));
        if (n.equals("equals")) return Boolean.valueOf(proxy == a[0]);
        throw new UnsupportedOperationException("Statement." + n);
      }
    };
    return (Statement) proxy(Statement.class, h);
  }

  static PreparedStatement prepared(final long db, final String sql) throws SQLException {
    final long stmt = SQLiteNative.prepare(db, sql);
    if (stmt == 0) throw error(db);
    final boolean[] stClosed = {false};
    final int[] updateCount = {-1};
    final ResultSet[] lastRs = {null};
    final InvocationHandler h = new InvocationHandler() {
      public Object invoke(Object proxy, Method m, Object[] a) throws Throwable {
        String n = m.getName();
        if (n.equals("setInt")) { SQLiteNative.bindInt(stmt, ((Integer) a[0]).intValue(), ((Integer) a[1]).intValue()); return null; }
        if (n.equals("setLong")) { SQLiteNative.bindLong(stmt, ((Integer) a[0]).intValue(), ((Long) a[1]).longValue()); return null; }
        if (n.equals("setDouble")) { SQLiteNative.bindDouble(stmt, ((Integer) a[0]).intValue(), ((Double) a[1]).doubleValue()); return null; }
        if (n.equals("setString")) { SQLiteNative.bindString(stmt, ((Integer) a[0]).intValue(), (String) a[1]); return null; }
        if (n.equals("setObject")) { SQLiteNative.bindString(stmt, ((Integer) a[0]).intValue(), String.valueOf(a[1])); return null; }
        if (n.equals("setNull")) { SQLiteNative.bindNull(stmt, ((Integer) a[0]).intValue()); return null; }
        if (n.equals("executeUpdate")) {
          int rc = SQLiteNative.step(stmt);
          if (rc != 101) throw error(db);
          updateCount[0] = SQLiteNative.changes(db);
          return Integer.valueOf(updateCount[0]);
        }
        if (n.equals("executeQuery")) {
          ResultSet rs = resultSet(db, stmt);
          lastRs[0] = rs;
          return rs;
        }
        if (n.equals("close")) {
          stClosed[0] = true;
          if (lastRs[0] != null) lastRs[0].close();
          return null;
        }
        if (n.equals("isClosed")) return Boolean.valueOf(stClosed[0]);
        if (n.equals("getUpdateCount")) return Integer.valueOf(updateCount[0]);
        if (n.equals("getResultSet")) return lastRs[0];
        if (n.equals("getWarnings") || n.equals("clearWarnings")) return null;
        if (n.equals("toString")) return "SQLitePreparedStatement";
        if (n.equals("hashCode")) return Integer.valueOf(System.identityHashCode(proxy));
        if (n.equals("equals")) return Boolean.valueOf(proxy == a[0]);
        throw new UnsupportedOperationException("PreparedStatement." + n);
      }
    };
    return (PreparedStatement) proxy(PreparedStatement.class, h);
  }

  static ResultSet resultSet(final long db, final long stmt) {
    final boolean[] closed = {false};
    final boolean[] wasNull = {false};
    final boolean[] done = {false};
    final InvocationHandler h = new InvocationHandler() {
      public Object invoke(Object proxy, Method m, Object[] a) throws Throwable {
        String n = m.getName();
        if (n.equals("next")) {
          if (done[0]) return Boolean.FALSE;
          int rc = SQLiteNative.step(stmt);
          if (rc == 100) return Boolean.TRUE;
          if (rc == 101) { done[0] = true; return Boolean.FALSE; }
          throw error(db);
        }
        if (n.equals("getInt")) {
          int c = col(a[0]); wasNull[0] = SQLiteNative.columnType(stmt, c) == 5;
          return Integer.valueOf(wasNull[0] ? 0 : SQLiteNative.columnInt(stmt, c));
        }
        if (n.equals("getLong")) {
          int c = col(a[0]); wasNull[0] = SQLiteNative.columnType(stmt, c) == 5;
          return Long.valueOf(wasNull[0] ? 0 : SQLiteNative.columnLong(stmt, c));
        }
        if (n.equals("getDouble")) {
          int c = col(a[0]); wasNull[0] = SQLiteNative.columnType(stmt, c) == 5;
          return Double.valueOf(wasNull[0] ? 0 : SQLiteNative.columnDouble(stmt, c));
        }
        if (n.equals("getString")) {
          int c = col(a[0]); String s = SQLiteNative.columnString(stmt, c);
          wasNull[0] = s == null; return s;
        }
        if (n.equals("getObject")) {
          int c = col(a[0]); int t = SQLiteNative.columnType(stmt, c);
          wasNull[0] = t == 5;
          if (t == 5) return null;
          if (t == 1) return Long.valueOf(SQLiteNative.columnLong(stmt, c));
          if (t == 2) return Double.valueOf(SQLiteNative.columnDouble(stmt, c));
          return SQLiteNative.columnString(stmt, c);
        }
        if (n.equals("wasNull")) return Boolean.valueOf(wasNull[0]);
        if (n.equals("close")) {
          if (!closed[0]) { closed[0] = true; SQLiteNative.finalizeStmt(stmt); }
          return null;
        }
        if (n.equals("isClosed")) return Boolean.valueOf(closed[0]);
        if (n.equals("getStatement")) return null;
        if (n.equals("toString")) return "SQLiteResultSet";
        if (n.equals("hashCode")) return Integer.valueOf(System.identityHashCode(proxy));
        if (n.equals("equals")) return Boolean.valueOf(proxy == a[0]);
        throw new UnsupportedOperationException("ResultSet." + n);
      }
      int col(Object key) {
        if (key instanceof Integer) return ((Integer) key).intValue() - 1;
        String name = (String) key;
        for (int i = 0; i < 64; i++) {
          String cn = SQLiteNative.columnName(stmt, i);
          if (cn == null) break;
          if (cn.equalsIgnoreCase(name)) return i;
        }
        throw new IllegalArgumentException(name);
      }
    };
    return (ResultSet) proxy(ResultSet.class, h);
  }
}
`

const jdbcSQLiteMainJava = `import java.sql.*;
public class Main {
  public static void main(String[] args) throws Exception {
    System.setProperty("java.library.path", args[0]);
    Connection c = DriverManager.getConnection("jdbc:sqlite::memory:");
    System.out.println("auto=" + c.getAutoCommit());
    Statement st = c.createStatement();
    st.executeUpdate("create table t (id integer primary key, name text, score real)");
    int n = st.executeUpdate("insert into t (name, score) values ('alice', 1.5), ('bob', 2.5)");
    System.out.println("inserted=" + n);
    ResultSet rs = st.executeQuery("select id, name, score from t order by id");
    while (rs.next()) {
      System.out.println(rs.getInt(1) + ":" + rs.getString(2) + ":" + rs.getDouble(3) + ":" + rs.getObject(2));
    }
    System.out.println("end=" + rs.next());
    rs.close();
    PreparedStatement ps = c.prepareStatement("insert into t (name, score) values (?, ?)");
    ps.setString(1, "carol");
    ps.setDouble(2, 3.25);
    System.out.println("ps=" + ps.executeUpdate());
    ps.close();
    PreparedStatement q = c.prepareStatement("select name, score from t where id = ?");
    q.setInt(1, 3);
    ResultSet qr = q.executeQuery();
    System.out.println("prep=" + qr.next() + ":" + qr.getString(1) + ":" + qr.getDouble(2));
    qr.close();
    q.close();
    c.setAutoCommit(false);
    st.executeUpdate("insert into t (name, score) values ('dave', 4.0)");
    c.rollback();
    c.setAutoCommit(true);
    rs = st.executeQuery("select count(*) from t");
    rs.next();
    System.out.println("count=" + rs.getInt(1));
    rs.close();
    try {
      st.executeUpdate("insert into missing values (1)");
      System.out.println("err=none");
    } catch (SQLException e) {
      System.out.println("err=ok:" + (e.getMessage() != null && !e.getMessage().isEmpty()));
    }
    st.close();
    c.close();
    System.out.println("closed=" + c.isClosed());
  }
}
`

// TestJDBCSQLiteJar runs the real external sqlite-jdbc jar: it extracts the
// bundled native library, loads it through JNI, runs DriverManager prepared
// statements, compares output with HotSpot and verifies temp cleanup.
func TestJDBCSQLiteJar(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	root := repoRoot(t)
	sqliteJar := filepath.Join(root, "testdata/jars/sqlite-jdbc-3.45.3.0.jar")
	slf4jJar := filepath.Join(root, "testdata/jars/slf4j-api-2.0.13.jar")
	for _, jar := range []string{sqliteJar, slf4jJar} {
		if _, err := os.Stat(jar); err != nil {
			t.Skipf("missing %s; run scripts/fetch-test-jars.sh", jar)
		}
	}
	cp := strings.Join([]string{sqliteJar, slf4jJar}, string(os.PathListSeparator))
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Main.java")
	if err := os.WriteFile(src, []byte(jdbcSQLiteJarMainJava), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-cp", cp, "-d", classes, src)

	want := run(t, tmp, "java", "-cp", classes+string(os.PathListSeparator)+cp, "Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "sqlite-jdbc-bin")
	if r := run(t, root, jc, "build", "-release", "8", "-cp", classes+string(os.PathListSeparator)+cp, "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build: %s\n%s", r.err, r.out)
	}
	work := t.TempDir()
	extractDir := t.TempDir()
	cmd := exec.Command(bin)
	cmd.Dir = work
	cmd.Env = append(os.Environ(), "TMPDIR="+extractDir)
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	err := cmd.Run()
	code := 0
	if ee, ok := err.(*exec.ExitError); ok {
		code = ee.ExitCode()
	} else if err != nil {
		t.Fatalf("run: %v", err)
	}
	if out.String() != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s",
			want.out, out.String(), errb.String())
	}
	if code != want.code {
		t.Fatalf("exit code %d, want %d (stderr: %s)", code, want.code, errb.String())
	}
	if !strings.Contains(out.String(), "alpha=2") || !strings.Contains(out.String(), "sqlite-jdbc-ok") {
		t.Fatalf("sqlite-jdbc prepared query did not run:\n%s", out.String())
	}
	entries, err := os.ReadDir(extractDir)
	if err != nil {
		t.Fatal(err)
	}
	for _, ent := range entries {
		name := ent.Name()
		if strings.HasPrefix(name, "sqlite-") || strings.HasPrefix(name, "jc-nativelib-") {
			t.Fatalf("extracted sqlite native temp file left behind: %s", name)
		}
	}
}

const jdbcSQLiteJarMainJava = `import java.sql.*;
public class Main {
  public static void main(String[] args) throws Exception {
    Class.forName("org.sqlite.JDBC");
    try (Connection conn = DriverManager.getConnection("jdbc:sqlite::memory:")) {
      try (Statement st = conn.createStatement()) {
        st.executeUpdate("create table items (id integer primary key, name text, qty integer)");
      }
      try (PreparedStatement ins = conn.prepareStatement("insert into items (id, name, qty) values (?, ?, ?)")) {
        ins.setInt(1, 1); ins.setString(2, "alpha"); ins.setInt(3, 2); ins.executeUpdate();
        ins.setInt(1, 2); ins.setString(2, "beta"); ins.setInt(3, 5); ins.executeUpdate();
      }
      try (PreparedStatement q = conn.prepareStatement("select name, qty from items where qty >= ? order by id")) {
        q.setInt(1, 2);
        try (ResultSet rs = q.executeQuery()) {
          while (rs.next()) System.out.println(rs.getString(1) + "=" + rs.getInt(2));
        }
      }
    }
    System.out.println("sqlite-jdbc-ok");
  }
}
`
