package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func requireJar(t *testing.T, root, name string) string {
	t.Helper()
	path := filepath.Join(root, "testdata/jars", name)
	if st, err := os.Stat(path); err != nil || st.Size() < 1000 {
		t.Skipf("%s missing; run scripts/fetch-test-jars.sh", name)
	}
	return path
}

func compileNettyStubs(t *testing.T, root, dir string) string {
	t.Helper()
	classes := filepath.Join(dir, "netty-stubs")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	srcRoot := filepath.Join(root, "testdata/netty-stubs")
	var sources []string
	err := filepath.Walk(srcRoot, func(path string, info os.FileInfo, err error) error {
		if err != nil {
			return err
		}
		if info == nil || info.IsDir() || !strings.HasSuffix(path, ".java") {
			return nil
		}
		sources = append(sources, path)
		return nil
	})
	if err != nil {
		t.Fatal(err)
	}
	args := append([]string{"--release", "8", "-d", classes}, sources...)
	javac(t, args...)
	return classes
}

// TestNettyJarEcho compiles and runs a real Netty 4.1 echo server, binding a
// TCP socket and echoing a payload through a Netty pipeline on the native
// runtime. Minimal optional logging/BlockHound API stubs stand in for the
// optional backends Netty probes at runtime.
func TestNettyJarEcho(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	jc := buildJC(t)
	jars := []string{
		requireJar(t, root, "netty-common-4.1.108.Final.jar"),
		requireJar(t, root, "netty-buffer-4.1.108.Final.jar"),
		requireJar(t, root, "netty-transport-4.1.108.Final.jar"),
		requireJar(t, root, "netty-resolver-4.1.108.Final.jar"),
		requireJar(t, root, "slf4j-api-2.0.13.jar"),
		requireJar(t, root, "annotations-24.1.0.jar"),
	}
	tmp := t.TempDir()
	stubs := compileNettyStubs(t, root, tmp)
	// javac only needs the Netty API jars; jc needs the optional stubs too.
	javacCP := strings.Join(jars, string(os.PathListSeparator))
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(root, "examples/netty/NettyEchoServer.java")
	javac(t, "--release", "8", "-cp", javacCP, "-d", classes, src)
	cp := javacCP + string(os.PathListSeparator) + stubs
	want := run(t, tmp, "java", "-cp", classes+string(os.PathListSeparator)+cp, "NettyEchoServer")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	check := run(t, root, jc, "check", "-release", "8", "-cp", cp, src)
	if check.code != 0 {
		t.Fatalf("jc check failed: %s\n%s", check.err, check.out)
	}
	bin := filepath.Join(tmp, "netty-echo")
	built := run(t, root, jc, "build", "-release", "8", "-cp", cp, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: code=%d\n%s\n%s", got.code, got.out, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s", want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "echo=hello-netty") || !strings.Contains(got.out, "port=true") {
		t.Fatalf("unexpected Netty echo output: %s", got.out)
	}
}

// TestTomcatServletJar compiles and runs a real javax.servlet application
// against Tomcat's servlet API jar, using the native com.sun.net.httpserver
// stack as the embedded container.
func TestTomcatServletJar(t *testing.T) {
	need(t, "javac", "java")
	root := repoRoot(t)
	jc := buildJC(t)
	servletJar := requireJar(t, root, "tomcat-servlet-api-9.0.98.jar")
	tmp := t.TempDir()
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	src := filepath.Join(root, "examples/servlet/ServletApp.java")
	javac(t, "--release", "8", "-cp", servletJar, "-d", classes, src)
	cp := classes + string(os.PathListSeparator) + servletJar
	want := run(t, tmp, "java", "-cp", cp, "ServletApp")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	check := run(t, root, jc, "check", "-release", "8", "-cp", servletJar, src)
	if check.code != 0 {
		t.Fatalf("jc check failed: %s\n%s", check.err, check.out)
	}
	bin := filepath.Join(tmp, "servlet-app")
	built := run(t, root, jc, "build", "-release", "8", "-cp", servletJar, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("jc binary failed: code=%d\n%s\n%s", got.code, got.out, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- jc stderr ---\n%s", want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "get=200,servlet-api,text/plain,hello,servlet") ||
		!strings.Contains(got.out, "post=200,post,body:payload") ||
		!strings.Contains(got.out, "put=405") || !strings.Contains(got.out, "missing=404") {
		t.Fatalf("unexpected servlet output: %s", got.out)
	}
}
