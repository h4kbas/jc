package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestCompatSurface exercises the P0/P1 compatibility surface added for the
// popular-JAR check report: enum reflection, string builders, boxed helpers,
// arrays/collections, Optional/Objects, text/time/logging basics and atomics.
func TestCompatSurface(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Compat.java")
	if err := os.WriteFile(src, []byte(`import java.io.UncheckedIOException;
import java.text.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.*;
import java.util.function.*;
import java.util.logging.*;
import java.time.*;
import java.time.temporal.*;

enum E { ONE, TWO, THREE }

public class Compat {
    static String local(int n) { return n == 1 ? "one" : "other"; }
    public static void main(String[] args) throws Exception {
        System.out.println(E.valueOf(E.class, "TWO").ordinal());
        E[] vals = E.class.getEnumConstants();
        System.out.println(vals.length + ":" + vals[0] + ":" + E.class.cast(E.THREE));

        StringBuffer sb = new StringBuffer(8);
        sb.append("abc").append((CharSequence)"def", 1, 3).appendCodePoint(0x1F600);
        sb.insert(0, 'X').insert(1, true).insert(2, 1.5f).insert(3, 2.5d);
        sb.insert(4, new char[]{'q','r'}).insert(5, new char[]{'s','t'}, 0, 1);
        char[] chars = new char[4];
        sb.getChars(0, 4, chars, 0);
        System.out.println(sb.length() + ":" + new String(chars) + ":" + sb.substring(0, 1));

        String s = "HelloWorld";
        char[] c2 = new char[5];
        s.getChars(0, 5, c2, 0);
        System.out.println(new String(c2) + ":" + s.codePointCount(0, s.length())
                + ":" + s.regionMatches(0, "HELLO", 0, 5)
                + ":" + s.regionMatches(true, 0, "HELLO", 0, 5)
                + ":" + s.lastIndexOf('l', 5) + ":" + s.lastIndexOf("lo", 8)
                + ":" + "A".compareToIgnoreCase("b"));

        String[] arrs = {"b", "A", "c"};
        Arrays.sort(arrs, String.CASE_INSENSITIVE_ORDER);
        System.out.println(Arrays.toString(arrs));
        char[] cs = {'a','b','c','d'};
        Arrays.sort(cs, 1, 3);
        System.out.println(new String(cs) + ":" + Arrays.binarySearch(new int[]{1,3,5}, 3)
                + ":" + Arrays.binarySearch(new int[]{1,3,5}, 4));
        int[] ib = new int[4];
        Arrays.fill(ib, 1, 3, 7);
        System.out.println(Arrays.toString(ib));
        int[] ic = {1, 2};
        int[] id = {1, 2};
        System.out.println(Arrays.equals(ic, id) + ":" + Arrays.hashCode(ic)
                + ":" + Arrays.deepToString(new int[][]{{1,2},{3}}));

        System.out.println(Character.isHighSurrogate('\uD83D') + ":"
                + Character.isLowSurrogate('\uDE00') + ":"
                + Integer.toHexString(Character.toCodePoint('\uD83D', '\uDE00')) + ":"
                + new String(Character.toChars(0x1F600)).length());
        System.out.println(Integer.rotateLeft(1, 1) + ":" + Integer.highestOneBit(9) + ":"
                + Long.reverseBytes(1L) + ":" + Byte.parseByte("-128") + ":"
                + Short.parseShort("32767") + ":" + Integer.decode("0x10"));

        System.out.println(Objects.toString(null, "d") + ":" + Objects.hashCode(null)
                + ":" + Objects.checkFromIndexSize(1, 2, 4));
        Optional<String> o = Optional.of("abc");
        System.out.println(o.map(x -> x.toUpperCase())
                .filter(x -> x.startsWith("A"))
                .flatMap(x -> Optional.of(x.length()))
                .or(() -> Optional.of(0)).get());

        System.out.println(ClassLoader.getSystemClassLoader().loadClass("java.lang.String").getName()
                + ":" + String.class.cast("x") + ":" + String.class.getCanonicalName());
        ParseException pe = new ParseException("bad", 7);
        ParsePosition pp = new ParsePosition(3);
        pp.setErrorIndex(5);
        SimpleDateFormat sdf = new SimpleDateFormat("yyyy-MM-dd");
        sdf.setLenient(false);
        System.out.println(pe.getMessage() + ":" + pe.getErrorOffset() + ":" + pp.getIndex()
                + ":" + pp.getErrorIndex() + ":" + sdf.toPattern() + ":" + sdf.isLenient());
        System.out.println(Level.INFO.getName() + ":" + Level.INFO.intValue() + ":"
                + Logger.getLogger("abc").getName());
        System.out.println(LocalDate.MIN + ":" + LocalDate.MAX + ":" + ZoneId.SHORT_IDS.get("EST")
                + ":" + ChronoField.DAY_OF_MONTH.name() + ":" + ChronoUnit.DAYS.ordinal());

        System.out.println(Collections.addAll(new ArrayList<String>(), "a", "b") + ":"
                + Collections.emptyIterator().hasNext() + ":" + Collections.nCopies(2, "z").size()
                + ":" + Collections.singleton("x").contains("x") + ":"
                + Collections.singletonMap("a", 1).get("a"));
        AtomicIntegerArray ia = new AtomicIntegerArray(3);
        ia.set(1, 5);
        ia.incrementAndGet(1);
        System.out.println(ia.length() + ":" + ia.get(1) + ":" + ia.compareAndSet(1, 6, 9) + ":" + ia.get(1));
        try {
            throw new UncheckedIOException("wrapped", new java.io.IOException("io"));
        } catch (UncheckedIOException e) {
            System.out.println(e.getCause().getMessage());
        }
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "Compat")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "compat")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

// TestCompatReviewRegressions covers the behavioral defects found by the
// differential probe against Java 21 on the compatibility surface.
func TestCompatReviewRegressions(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "CompatProbe.java")
	if err := os.WriteFile(src, []byte(`import java.util.*;
import java.util.logging.*;
import java.time.*;

enum C { A, B }
class Outer { static class Inner {} }

public class CompatProbe {
    static void catchName(Runnable r) {
        try { r.run(); System.out.println("none"); }
        catch (RuntimeException e) { System.out.println(e.getClass().getSimpleName()); }
    }
    public static void main(String[] args) {
        System.out.println(Enum.valueOf(C.class, "A") + ":" + C.class.getEnumConstants().length);
        DayOfWeek[] dows = DayOfWeek.class.getEnumConstants();
        System.out.println(dows.length + ":" + dows[0] + ":"
                + Enum.valueOf(DayOfWeek.class, "MONDAY") + ":" + dows[0].ordinal()
                + ":" + dows[0].getValue());
        System.out.println(Month.class.getEnumConstants().length + ":"
                + Month.JANUARY.ordinal() + ":" + Month.JANUARY.getValue());

        Logger lg = Logger.getLogger("compatReview");
        lg.setLevel(Level.WARNING);
        System.out.println(lg.getName() + ":" + lg.getLevel() + ":"
                + lg.isLoggable(Level.INFO) + ":" + lg.isLoggable(Level.WARNING)
                + ":" + lg.isLoggable(Level.SEVERE));

        Runnable anon = new Runnable() { public void run() {} };
        System.out.println(String[].class.getCanonicalName() + ":"
                + int[].class.getCanonicalName() + ":" + String.class.getCanonicalName()
                + ":" + Outer.Inner.class.getCanonicalName() + ":"
                + anon.getClass().getCanonicalName());

        catchName(() -> Optional.empty().map(null));
        catchName(() -> Optional.empty().filter(null));
        catchName(() -> Arrays.fill(new int[4], 2, 1, 0));

        Set<String> sing = Collections.singleton("x");
        System.out.println(sing + ":" + sing.contains("x"));
        catchName(() -> sing.add("y"));
        List<String> nc = Collections.nCopies(2, "z");
        System.out.println(nc);
        catchName(() -> nc.add("q"));
        catchName(() -> Collections.copy(new ArrayList<String>(), Arrays.asList("a", "b")));

        StringJoiner a = new StringJoiner(",", "[", "]");
        a.add("a");
        StringJoiner b = new StringJoiner(";", "<", ">");
        b.add("b");
        b.add("c");
        System.out.println(a.merge(b));
        catchName(() -> new StringJoiner(null));
        catchName(() -> a.setEmptyValue(null));

        catchName(() -> new StringBuilder("x").insert(2, 'c'));
        StringBuilder rev = new StringBuilder("a\uD83D\uDE00b").reverse();
        System.out.println(rev.length() + ":" + (int) rev.charAt(0) + ":" + (int) rev.charAt(1)
                + ":" + (int) rev.charAt(2) + ":" + (int) rev.charAt(3));
        StringBuffer rev2 = new StringBuffer("x\uD83D\uDE00y").reverse();
        System.out.println(rev2.length() + ":" + (int) rev2.charAt(0) + ":" + (int) rev2.charAt(1)
                + ":" + (int) rev2.charAt(2) + ":" + (int) rev2.charAt(3));
        catchName(() -> "x".getChars(0, 2, new char[2], 0));
        catchName(() -> new StringBuilder("x").getChars(0, 2, new char[2], 0));

        String emoji = "a\uD83D\uDE00b\uD83D\uDE00c";
        System.out.println(emoji.indexOf(0x1F600) + ":" + emoji.indexOf(0x1F600, 2)
                + ":" + emoji.lastIndexOf(0x1F600) + ":" + emoji.lastIndexOf(0x1F600, 2));
        System.out.println(emoji.indexOf("\uD83D\uDE00") + ":"
                + emoji.lastIndexOf("\uD83D\uDE00", 2) + ":"
                + emoji.lastIndexOf("", 2) + ":" + emoji.lastIndexOf("", -1));

        System.out.println("\u00C4".compareToIgnoreCase("\u00E4") + ":"
                + "\u03A3".compareToIgnoreCase("\u03C2") + ":"
                + "abc".compareToIgnoreCase("ABD"));
        System.out.println("\u00C4BC".regionMatches(true, 0, "\u00E4bc", 0, 3) + ":"
                + "\u03A3x".regionMatches(true, 0, "\u03C2X", 0, 2));
        System.out.println(Arrays.binarySearch(new String[]{"a", "b", "c"}, "b"));
    }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "CompatProbe")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "compatprobe")
	if r := run(t, "", jc, "build", "-release", "17", "-o", bin, src); r.code != 0 {
		t.Fatalf("jc build failed: %s", r.err)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("jc run failed: exit %d: %s", got.code, got.err)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

// TestCheckTolerantMissingOptional verifies check reports a missing optional
// third-party class instead of aborting with a load error.
func TestCheckTolerantMissingOptional(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "OptionalDep.java")
	code := `public class OptionalDep {
    public static void main(String[] args) {
        System.out.println(org.example.OptionalThing.value());
    }
}`
	// javac needs the class only to compile if we make a stub; instead put a
	// minimal driver that references a class absent from the runtime classpath
	// via a compiled jar directory.
	if err := os.WriteFile(src, []byte(code), 0o644); err != nil {
		t.Fatal(err)
	}
	stubDir := filepath.Join(tmp, "stub")
	if err := os.MkdirAll(filepath.Join(stubDir, "org", "example"), 0o755); err != nil {
		t.Fatal(err)
	}
	stub := filepath.Join(stubDir, "org", "example", "OptionalThing.java")
	if err := os.WriteFile(stub, []byte(`package org.example; public class OptionalThing { public static String value(){ return "x"; } }`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src, stub)
	if err := os.RemoveAll(filepath.Join(classes, "org")); err != nil {
		t.Fatal(err)
	}
	classFile := filepath.Join(classes, "OptionalDep.class")
	got := run(t, "", jc, "check", "-json", "-release", "8", "-cp", classes, classFile)
	if got.code != 1 {
		t.Fatalf("check exit %d, want 1: stderr=%s stdout=%s", got.code, got.err, got.out)
	}
	if strings.Contains(got.err, "class not found") {
		t.Fatalf("check aborted on missing optional class: %s", got.err)
	}
	if !strings.Contains(got.out, "org/example/OptionalThing") {
		t.Fatalf("missing optional dependency not reported:\n%s", got.out)
	}
}
