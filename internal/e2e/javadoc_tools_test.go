package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

// TestJavaDocTools runs a custom Doclet in-process and compares the output with
// HotSpot's DocumentationTool. It also exercises the native in-process compiler
// fallback when no host javac is on PATH.
func TestJavaDocTools(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Main.java")
	writeFileT(t, src, `import javax.tools.*;
import jdk.javadoc.doclet.*;
import com.sun.source.util.*;
import com.sun.source.doctree.*;
import javax.lang.model.SourceVersion;
import javax.lang.model.element.*;
import javax.lang.model.util.Elements;
import java.net.URI;
import java.util.*;
public class Main {
    public static class Doc implements Doclet {
        static String summary = "";
        public void init(Locale locale, Reporter reporter) {}
        public String getName() { return "parity"; }
        public Set<? extends Option> getSupportedOptions() { return Collections.emptySet(); }
        public SourceVersion getSupportedSourceVersion() { return SourceVersion.latest(); }
        public boolean run(DocletEnvironment env) {
            Elements el = env.getElementUtils();
            TypeElement t = el.getTypeElement("p.A");
            if (t == null) { summary = "none"; return true; }
            summary = t.getSimpleName() + ":" + t.getEnclosedElements().size();
            DocCommentTree dc = env.getDocTrees().getDocCommentTree(t);
            if (dc != null && !dc.getBody().isEmpty()) {
                for (DocTree n : dc.getBody())
                    if (n instanceof TextTree) summary += ":" + ((TextTree) n).getBody();
            }
            return true;
        }
    }
    public static void main(String[] args) throws Exception {
        DocumentationTool tool = ToolProvider.getSystemDocumentationTool();
        StandardJavaFileManager fm = tool.getStandardFileManager(null, null, null);
        JavaFileObject src = new SimpleJavaFileObject(URI.create("string:///p/A.java"), JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) {
                return "package p; /** First sentence. Second sentence. */ public class A { /** field */ public int x; /** method */ public int m() { return 1; } }";
            }
        };
        boolean ok = tool.getTask(null, fm, null, Doc.class, Collections.emptyList(),
                Collections.singletonList(src)).call();
        System.out.println("doc=" + ok + ":" + Doc.summary);
    }
}`)
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-d", classes, src)
	want := run(t, tmp, "java", "-cp", classes, "Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "main")
	built := run(t, "", jc, "build", "-release", "21", "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("javadoc mismatch\njava (%d): %s\njc (%d): %s\nstderr:\n%s",
			want.code, want.out, got.code, got.out, got.err)
	}
}

// TestInProcessCompilerTools forces the no-javac path and verifies native
// in-memory compilation, diagnostics and compiled class output.
func TestInProcessCompilerTools(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "CompileMain.java")
	writeFileT(t, src, `import javax.tools.*;
import java.io.*;
import java.net.URI;
import java.util.*;
public class CompileMain {
    public static void main(String[] args) throws Exception {
        JavaCompiler c = ToolProvider.getSystemJavaCompiler();
        File out = new File(args[0]); out.mkdirs();
        DiagnosticCollector<JavaFileObject> dc = new DiagnosticCollector<>();
        StandardJavaFileManager fm = c.getStandardFileManager(dc, null, null);
        fm.setLocation(StandardLocation.CLASS_OUTPUT, Collections.singletonList(out));
        JavaFileObject src = new SimpleJavaFileObject(URI.create("string:///p/Hello.java"), JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) {
                return "package p; public class Hello { public int add(int a, int b) { return a + b; } public static void main(String[] a) { System.out.println(\"hi \" + 42); } }";
            }
        };
        boolean ok = c.getTask(null, fm, dc, Collections.emptyList(), null,
                Collections.singletonList(src)).call();
        System.out.println("ok=" + ok + ":diags=" + dc.getDiagnostics().size()
                + ":class=" + new File(out, "p/Hello.class").exists());
        DiagnosticCollector<JavaFileObject> badDc = new DiagnosticCollector<>();
        StandardJavaFileManager badFm = c.getStandardFileManager(badDc, null, null);
        badFm.setLocation(StandardLocation.CLASS_OUTPUT, Collections.singletonList(out));
        JavaFileObject bad = new SimpleJavaFileObject(URI.create("string:///p/Bad.java"), JavaFileObject.Kind.SOURCE) {
            public CharSequence getCharContent(boolean ignore) {
                return "package p; public class Bad { int x = ; }";
            }
        };
        boolean badOk = c.getTask(null, badFm, badDc, Collections.emptyList(), null,
                Collections.singletonList(bad)).call();
        Diagnostic<? extends JavaFileObject> d = badDc.getDiagnostics().get(0);
        System.out.println("bad=" + badOk + ":" + d.getKind() + ":" + d.getCode());
    }
}`)
	bin := filepath.Join(tmp, "compilemain")
	built := run(t, "", jc, "build", "-release", "21", "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	outDir := filepath.Join(tmp, "out")
	cmd := exec.Command(bin, outDir)
	cmd.Dir = tmp
	cmd.Env = append(os.Environ(), "PATH="+filepath.Join(tmp, "no-bin"), "JAVA_HOME=")
	got, err := cmd.CombinedOutput()
	if err != nil {
		t.Fatalf("in-process compiler failed: %v\n%s", err, got)
	}
	text := strings.TrimSpace(string(got))
	if text != "ok=true:diags=0:class=true\nbad=false:ERROR:compiler.err.illegal.start.of.expr" {
		t.Fatalf("unexpected output:\n%s", text)
	}
}
