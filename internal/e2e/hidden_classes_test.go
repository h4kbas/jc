package e2e

import (
	"path/filepath"
	"strings"
	"testing"
)

const hiddenClassesMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.util.*;

public class Main {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    MethodHandles.Lookup lk = MethodHandles.lookup();
    MethodHandles.Lookup h1 = lk.defineHiddenClass(b, true);
    Class<?> c1 = h1.lookupClass();
    System.out.println("hidden=" + c1.isHidden());
    System.out.println("name=" + c1.getName().startsWith("Hidden/0x"));
    Object o = c1.getConstructor().newInstance();
    System.out.println("call=" + c1.getMethod("value").invoke(o));
    try {
      Class.forName("Hidden");
      System.out.println("forName=found");
    } catch (Throwable e) {
      System.out.println("forName=" + e.getClass().getSimpleName());
    }
    MethodHandles.Lookup h2 = lk.defineHiddenClass(b, true);
    System.out.println("distinct=" + (h2.lookupClass() != c1));
    MethodHandles.Lookup hn = lk.defineHiddenClass(b, true, MethodHandles.Lookup.ClassOption.NESTMATE);
    Class<?> cn = hn.lookupClass();
    System.out.println("nest=" + (cn.getNestHost() == Main.class) + ","
        + cn.isNestmateOf(Main.class) + "," + (cn.getNestHost() == Main.class.getNestHost()));
    System.out.println("opts=" + (MethodHandles.Lookup.ClassOption.valueOf("NESTMATE") == MethodHandles.Lookup.ClassOption.NESTMATE)
        + "," + MethodHandles.Lookup.ClassOption.values().length);
    List data = new ArrayList();
    data.add("alpha");
    data.add(Integer.valueOf(42));
    MethodHandles.Lookup hd = lk.defineHiddenClassWithClassData(b, data, true);
    System.out.println("cd=" + MethodHandles.classData(hd, "_", List.class).get(0));
    System.out.println("cda=" + MethodHandles.classDataAt(hd, "_", String.class, 0) + ","
        + MethodHandles.classDataAt(hd, "_", Integer.class, 1));
    MethodHandles.Lookup hs = lk.defineHiddenClassWithClassData(b, "notlist", true);
    try {
      MethodHandles.classDataAt(hs, "_", Object.class, 0);
      System.out.println("nonlist=none");
    } catch (ClassCastException e) {
      System.out.println("nonlist=ClassCastException");
    }
    try {
      MethodHandles.classData(hd, "_", Integer.class);
      System.out.println("wrongdata=none");
    } catch (ClassCastException e) {
      System.out.println("wrongdata=ClassCastException");
    }
  }
}`

func TestHiddenClassesClassDataAndNestmates(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	mainClasses := filepath.Join(tmp, "main")
	hiddenClasses := filepath.Join(tmp, "hidden")
	writeFileT(t, filepath.Join(tmp, "Main.java"), hiddenClassesMainSrc)
	writeFileT(t, filepath.Join(tmp, "Hidden.java"), `public class Hidden {
  public Hidden() {}
  public int value() { return 7; }
}`)
	javac(t, "--release", "21", "-d", mainClasses, filepath.Join(tmp, "Main.java"))
	javac(t, "--release", "21", "-d", hiddenClasses, filepath.Join(tmp, "Hidden.java"))
	hiddenPath := filepath.Join(hiddenClasses, "Hidden.class")

	want := run(t, "", "java", "-cp", mainClasses, "Main", hiddenPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", mainClasses, "-main", "Main", "-o", bin, mainClasses)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, hiddenPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("hidden class mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	for _, line := range []string{
		"hidden=true", "name=true", "call=7", "forName=ClassNotFoundException",
		"distinct=true", "nest=true,true,true", "opts=true,2",
		"cd=alpha", "cda=alpha,42", "nonlist=ClassCastException",
		"wrongdata=ClassCastException",
	} {
		if !strings.Contains(got.out, line) {
			t.Fatalf("missing %q in hidden class output:\n%s", line, got.out)
		}
	}
}
