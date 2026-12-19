package e2e

import (
	"path/filepath"
	"testing"
)

// TestJavaFileManagerNullVsEmptyKinds verifies that a null kinds set means all
// kinds while an empty set means no files for JavaFileManager.list.
func TestJavaFileManagerNullVsEmptyKinds(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "FmKinds.java")
	writeFileT(t, src, `import javax.tools.*;
import java.io.*;
import java.util.*;

public class FmKinds {
    public static void main(String[] args) throws Exception {
        File root = new File(args[0]);
        File pkg = new File(root, "pkg");
        pkg.mkdirs();
        new File(pkg, "A.java").createNewFile();
        new File(pkg, "B.class").createNewFile();
        JavaCompiler compiler = ToolProvider.getSystemJavaCompiler();
        StandardJavaFileManager fm = compiler.getStandardFileManager(null, null, null);
        fm.setLocation(StandardLocation.CLASS_PATH, Collections.singletonList(root));
        int all = 0;
        for (JavaFileObject fo : fm.list(StandardLocation.CLASS_PATH, "pkg", null, false)) all++;
        Set<JavaFileObject.Kind> empty = new LinkedHashSet<>();
        int none = 0;
        for (JavaFileObject fo : fm.list(StandardLocation.CLASS_PATH, "pkg", empty, false)) none++;
        int noneRec = 0;
        for (JavaFileObject fo : fm.list(StandardLocation.CLASS_PATH, "pkg", empty, true)) noneRec++;
        System.out.println("nullAll=" + all + ":empty=" + none + ":emptyRec=" + noneRec);
    }
}`)
	bin := filepath.Join(tmp, "fmkinds")
	built := run(t, "", jc, "build", "-release", "17", "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, tmp)
	if got.code != 0 {
		t.Fatalf("fmkinds exit %d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	if got.out != "nullAll=2:empty=0:emptyRec=0\n" {
		t.Fatalf("unexpected output %q; stderr:\n%s", got.out, got.err)
	}
}
