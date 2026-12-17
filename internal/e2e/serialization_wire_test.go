package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestSerializationWireInterop verifies that jc writes and reads the standard
// Java serialization wire protocol (magic 0xACED/version 5), including
// descriptors, custom hooks, block data, Externalizable and built-in
// collection/number wire forms, interoperating in both directions with
// HotSpot.
func TestSerializationWireInterop(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Wire.java")
	if err := os.WriteFile(src, []byte(`import java.io.*;
import java.util.*;
import java.math.*;
public class Wire {
  static class Point implements Serializable {
    private static final long serialVersionUID = 42L;
    int x; int y; String label; transient int t = 7; double d; boolean flag; long id;
    Point(int x, int y, String l) {
      this.x = x; this.y = y; this.label = l; this.d = 2.5; this.flag = true; this.id = 1234567890123L;
    }
    public String toString() { return x + "," + y + "," + label + "," + t + "," + d + "," + flag + "," + id; }
  }
  static class Custom implements Serializable {
    private static final long serialVersionUID = 9L;
    int a; String b; transient int t;
    Custom(int a, String b) { this.a = a; this.b = b; }
    private void writeObject(ObjectOutputStream o) throws IOException { o.defaultWriteObject(); o.writeInt(a * 10); }
    private void readObject(ObjectInputStream i) throws IOException, ClassNotFoundException { i.defaultReadObject(); t = i.readInt(); }
    public String toString() { return a + ":" + b + ":" + t; }
  }
  static class Ext implements Externalizable {
    public static final long serialVersionUID = 5L;
    int a; String b;
    public Ext() { a = -1; b = "def"; }
    Ext(int a, String b) { this.a = a; this.b = b; }
    public void writeExternal(ObjectOutput o) throws IOException { o.writeInt(a); o.writeUTF(b); o.writeObject(new Point(a, 0, b)); }
    public void readExternal(ObjectInput i) throws IOException, ClassNotFoundException { a = i.readInt(); b = i.readUTF(); Point p = (Point) i.readObject(); b = b + "|" + p.label; }
    public String toString() { return a + ":" + b; }
  }
  static class Rep implements Serializable {
    private static final long serialVersionUID = 11L; int v; Rep(int v) { this.v = v; }
    private Object writeReplace() { return new Rep2(v + 100); }
    public String toString() { return "Rep" + v; }
  }
  static class Rep2 implements Serializable {
    private static final long serialVersionUID = 12L; int v; Rep2(int v) { this.v = v; }
    private Object readResolve() { return new Rep2(v + 1); }
    public String toString() { return "R" + v; }
  }
  enum Color { RED, GREEN }
  public static void main(String[] args) throws Exception {
    if (args[0].equals("w")) {
      ByteArrayOutputStream b = new ByteArrayOutputStream();
      ObjectOutputStream o = new ObjectOutputStream(b);
      o.writeObject(new Point(3, 4, "hi"));
      o.writeObject(new Custom(5, "c"));
      o.writeObject(new Ext(33, "ext"));
      o.writeObject(new Rep(7));
      o.writeObject(Color.GREEN);
      o.writeObject(new int[] {1, 2, 3});
      o.writeObject(new String[] {"a", null, "c"});
      ArrayList<String> l = new ArrayList<String>(); l.add("x"); l.add("y"); o.writeObject(l);
      HashMap<String, Integer> m = new HashMap<String, Integer>(); m.put("a", 1); m.put("b", 2); o.writeObject(m);
      LinkedHashMap<String, Integer> lm = new LinkedHashMap<String, Integer>(); lm.put("a", 1); lm.put("b", 2); o.writeObject(lm);
      LinkedHashSet<String> ls = new LinkedHashSet<String>(); ls.add("one"); ls.add("two"); o.writeObject(ls);
      o.writeObject(new Date(123456789L));
      o.writeObject(new BigInteger("123456789012345678901234567890"));
      o.writeObject(new BigDecimal("123.450"));
      o.writeInt(99); o.writeLong(-1234567890123L); o.writeUTF("utf-\u00e9"); o.writeBoolean(true); o.writeDouble(3.5);
      o.writeObject("after");
      o.close();
      byte[] data = b.toByteArray();
      try (FileOutputStream f = new FileOutputStream(args[1])) { f.write(data); }
      System.out.println("header=" + String.format("%02x%02x%02x%02x", data[0] & 255, data[1] & 255, data[2] & 255, data[3] & 255));
    } else {
      byte[] data = new byte[(int) new File(args[1]).length()];
      try (DataInputStream f = new DataInputStream(new FileInputStream(args[1]))) { f.readFully(data); }
      ObjectInputStream i = new ObjectInputStream(new ByteArrayInputStream(data));
      System.out.println("point=" + i.readObject());
      System.out.println("custom=" + i.readObject());
      System.out.println("ext=" + i.readObject());
      System.out.println("rep=" + i.readObject());
      System.out.println("enum=" + i.readObject());
      System.out.println("intarr=" + Arrays.toString((int[]) i.readObject()));
      System.out.println("strarr=" + Arrays.toString((String[]) i.readObject()));
      System.out.println("list=" + i.readObject());
      System.out.println("map=" + i.readObject());
      System.out.println("lmap=" + i.readObject());
      System.out.println("lset=" + i.readObject());
      System.out.println("date=" + ((Date) i.readObject()).getTime());
      System.out.println("big=" + i.readObject());
      System.out.println("dec=" + i.readObject());
      System.out.println("prims=" + i.readInt() + "," + i.readLong() + "," + i.readUTF() + "," + i.readBoolean() + "," + i.readDouble());
      System.out.println("after=" + i.readObject());
    }
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "wire")
	run(t, "", jc, "build", "-o", bin, src)

	javaStream := filepath.Join(tmp, "java.ser")
	jcStream := filepath.Join(tmp, "jc.ser")
	jw := run(t, "", "java", "-cp", classes, "Wire", "w", javaStream)
	if jw.code != 0 || !strings.Contains(jw.out, "header=aced0005") {
		t.Fatalf("java write failed: %q code %d %s", jw.out, jw.code, jw.err)
	}
	cw := run(t, "", bin, "w", jcStream)
	if cw.code != 0 || cw.out != jw.out {
		t.Fatalf("jc write header mismatch: got %q code %d, want %q (%s)", cw.out, cw.code, jw.out, cw.err)
	}
	want := run(t, "", "java", "-cp", classes, "Wire", "r", javaStream)
	if want.code != 0 {
		t.Fatalf("java read failed: %s", want.err)
	}
	javaReadsJC := run(t, "", "java", "-cp", classes, "Wire", "r", jcStream)
	if javaReadsJC.code != 0 || javaReadsJC.out != want.out {
		t.Fatalf("java reading jc stream mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, javaReadsJC.out, javaReadsJC.err)
	}
	jcReadsJava := run(t, "", bin, "r", javaStream)
	if jcReadsJava.code != 0 || jcReadsJava.out != want.out {
		t.Fatalf("jc reading java stream mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, jcReadsJava.out, jcReadsJava.err)
	}
	jcReadsJC := run(t, "", bin, "r", jcStream)
	if jcReadsJC.code != 0 || jcReadsJC.out != want.out {
		t.Fatalf("jc reading jc stream mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, jcReadsJC.out, jcReadsJC.err)
	}
}

// TestSerializationFilters checks the Java 9+ ObjectInputFilter surface:
// per-stream filters with FilterInfo values, pattern filters and limits, and
// the JVM-wide Config filter.
func TestSerializationFilters(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "FilterTest.java")
	if err := os.WriteFile(src, []byte(`import java.io.*;
import java.util.*;
public class FilterTest {
  static class Box implements Serializable { int x; Box(int x) { this.x = x; } }
  static byte[] ser(Object o) throws Exception {
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    ObjectOutputStream out = new ObjectOutputStream(b);
    out.writeObject(o); out.close();
    return b.toByteArray();
  }
  public static void main(String[] a) throws Exception {
    final byte[] box = ser(new Box(3));
    final byte[] arr = ser(new int[] {1, 2, 3});
    ObjectInputStream in1 = new ObjectInputStream(new ByteArrayInputStream(box));
    in1.setObjectInputFilter(new ObjectInputFilter() {
      public Status checkInput(FilterInfo info) {
        if (info.serialClass() == Box.class) return Status.REJECTED;
        return Status.UNDECIDED;
      }
    });
    try { in1.readObject(); System.out.println("reject=no"); }
    catch (InvalidClassException e) { System.out.println("reject=yes"); }
    System.out.println("getFilter=" + (in1.getObjectInputFilter() != null));
    ObjectInputStream in2 = new ObjectInputStream(new ByteArrayInputStream(arr));
    in2.setObjectInputFilter(ObjectInputFilter.Config.createFilter("maxarray=2;*"));
    try { in2.readObject(); System.out.println("arr=no"); }
    catch (InvalidClassException e) { System.out.println("arr=yes"); }
    ObjectInputStream in3 = new ObjectInputStream(new ByteArrayInputStream(box));
    in3.setObjectInputFilter(ObjectInputFilter.Config.createFilter("FilterTest$Box;java.lang.*;!*"));
    Box b = (Box) in3.readObject();
    System.out.println("allow=" + b.x);
    ArrayList<Object> l = new ArrayList<Object>(); l.add(new Box(1));
    ObjectInputStream in4 = new ObjectInputStream(new ByteArrayInputStream(ser(l)));
    in4.setObjectInputFilter(ObjectInputFilter.Config.createFilter("maxdepth=1;*"));
    try { in4.readObject(); System.out.println("depth=no"); }
    catch (InvalidClassException e) { System.out.println("depth=yes"); }
    final long[] seen = new long[4];
    ObjectInputStream in5 = new ObjectInputStream(new ByteArrayInputStream(box));
    in5.setObjectInputFilter(new ObjectInputFilter() {
      public Status checkInput(FilterInfo info) {
        if (info.serialClass() == Box.class) {
          seen[0] = info.depth(); seen[1] = info.references(); seen[2] = info.streamBytes(); seen[3] = info.arrayLength();
        }
        return Status.UNDECIDED;
      }
    });
    in5.readObject();
    System.out.println("info=" + (seen[0] > 0) + ":" + (seen[1] > 0) + ":" + (seen[2] > 0) + ":" + seen[3]);
    System.out.println("status=" + ObjectInputFilter.Status.REJECTED.ordinal() + ":" + ObjectInputFilter.Status.UNDECIDED.name());
    ObjectInputFilter global = new ObjectInputFilter() {
      public Status checkInput(FilterInfo i) {
        if (i.serialClass() == Box.class) return Status.REJECTED;
        return Status.UNDECIDED;
      }
    };
    ObjectInputFilter.Config.setSerialFilter(global);
    System.out.println("global=" + (ObjectInputFilter.Config.getSerialFilter() == global));
    ObjectInputStream in6 = new ObjectInputStream(new ByteArrayInputStream(box));
    try { in6.readObject(); System.out.println("globalReject=no"); }
    catch (InvalidClassException e) { System.out.println("globalReject=yes"); }
    try { ObjectInputFilter.Config.setSerialFilter(global); System.out.println("twice=no"); }
    catch (IllegalStateException e) { System.out.println("twice=yes"); }
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "FilterTest")
	if want.code != 0 {
		t.Fatalf("java filter test failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "filtertest")
	run(t, "", jc, "build", "-release", "17", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("filter mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, got.out, got.err)
	}
}

// TestSerializationClassAnnotations checks the annotateClass/resolveClass
// descriptor hooks used by RMI's marshaling streams.
func TestSerializationClassAnnotations(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "AnnoTest.java")
	if err := os.WriteFile(src, []byte(`import java.io.*;
import java.util.*;
public class AnnoTest {
  static class Box implements Serializable { int x; Box(int x) { this.x = x; } }
  static class AOut extends ObjectOutputStream {
    AOut(OutputStream o) throws IOException { super(o); }
    protected void annotateClass(Class<?> cl) throws IOException {
      super.annotateClass(cl);
      writeObject("loc:" + cl.getName());
    }
  }
  static class AIn extends ObjectInputStream {
    List<String> locs = new ArrayList<String>();
    AIn(InputStream i) throws IOException { super(i); }
    protected Class<?> resolveClass(ObjectStreamClass d) throws IOException, ClassNotFoundException {
      Object a = readObject();
      locs.add(String.valueOf(a));
      return super.resolveClass(d);
    }
  }
  public static void main(String[] args) throws Exception {
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    AOut out = new AOut(b);
    out.writeObject(new Box(7));
    out.close();
    AIn in = new AIn(new ByteArrayInputStream(b.toByteArray()));
    Box x = (Box) in.readObject();
    System.out.println("x=" + x.x + " locs=" + in.locs);
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	want := run(t, "", "java", "-cp", classes, "AnnoTest")
	if want.code != 0 {
		t.Fatalf("java annotation test failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "annotest")
	run(t, "", jc, "build", "-o", bin, src)
	got := run(t, "", bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("annotation mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, got.out, got.err)
	}
}

// TestSerializationClassEvolution checks serialVersionUID mismatch handling
// and compatible field evolution across HotSpot and jc.
func TestSerializationClassEvolution(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	write := func(sub, body string) string {
		dir := filepath.Join(tmp, sub)
		if err := os.MkdirAll(dir, 0o755); err != nil {
			t.Fatal(err)
		}
		p := filepath.Join(dir, "Evo.java")
		if err := os.WriteFile(p, []byte(body), 0o644); err != nil {
			t.Fatal(err)
		}
		return p
	}
	v1 := write("v1", `import java.io.*;
public class Evo implements Serializable {
  private static final long serialVersionUID = 1L;
  int a = 5; String name = "x"; int removed = 77;
  public static void main(String[] args) throws Exception {
    ByteArrayOutputStream b = new ByteArrayOutputStream();
    ObjectOutputStream o = new ObjectOutputStream(b); o.writeObject(new Evo()); o.close();
    try (FileOutputStream f = new FileOutputStream(args[0])) { f.write(b.toByteArray()); }
  }
}`)
	v2 := write("v2", `import java.io.*;
public class Evo implements Serializable {
  private static final long serialVersionUID = 1L;
  int a; String name; int added = 42;
  static byte[] read(String p) throws Exception {
    byte[] d = new byte[(int) new File(p).length()];
    try (DataInputStream f = new DataInputStream(new FileInputStream(p))) { f.readFully(d); }
    return d;
  }
  public static void main(String[] args) throws Exception {
    Evo e = (Evo) new ObjectInputStream(new ByteArrayInputStream(read(args[0]))).readObject();
    System.out.println("a=" + e.a + " name=" + e.name + " added=" + e.added);
  }
}`)
	v3 := write("v3", `import java.io.*;
public class Evo implements Serializable {
  private static final long serialVersionUID = 2L;
  int a;
  public static void main(String[] args) throws Exception {
    byte[] d = new byte[(int) new File(args[0]).length()];
    try (DataInputStream f = new DataInputStream(new FileInputStream(args[0]))) { f.readFully(d); }
    try { new ObjectInputStream(new ByteArrayInputStream(d)).readObject(); System.out.println("no"); }
    catch (InvalidClassException e) { System.out.println("mismatch"); }
  }
}`)
	c1 := filepath.Join(tmp, "c1")
	c2 := filepath.Join(tmp, "c2")
	c3 := filepath.Join(tmp, "c3")
	for _, d := range []string{c1, c2, c3} {
		if err := os.MkdirAll(d, 0o755); err != nil {
			t.Fatal(err)
		}
	}
	javac(t, "--release", "8", "-d", c1, v1)
	javac(t, "--release", "8", "-d", c2, v2)
	javac(t, "--release", "8", "-d", c3, v3)
	bin1 := filepath.Join(tmp, "w1")
	bin2 := filepath.Join(tmp, "r2")
	bin3 := filepath.Join(tmp, "r3")
	run(t, "", jc, "build", "-o", bin1, v1)
	run(t, "", jc, "build", "-cp", c2, "-main", "Evo", "-o", bin2, filepath.Join(c2, "Evo.class"))
	run(t, "", jc, "build", "-cp", c3, "-main", "Evo", "-o", bin3, filepath.Join(c3, "Evo.class"))
	jcSer := filepath.Join(tmp, "jc.ser")
	javaSer := filepath.Join(tmp, "java.ser")
	run(t, "", bin1, jcSer)
	w1 := run(t, "", "java", "-cp", c1, "Evo", javaSer)
	if w1.code != 0 {
		t.Fatalf("java v1 write failed: %s", w1.err)
	}
	want := run(t, "", "java", "-cp", c2, "Evo", javaSer)
	if want.code != 0 {
		t.Fatalf("java v2 read failed: %s", want.err)
	}
	got2 := run(t, "", bin2, javaSer)
	if got2.code != 0 || got2.out != want.out {
		t.Fatalf("jc v2 read mismatch: %q vs %q (%s)", got2.out, want.out, got2.err)
	}
	got3 := run(t, "", bin3, javaSer)
	if got3.code != 0 || strings.TrimSpace(got3.out) != "mismatch" {
		t.Fatalf("jc SUID mismatch: %q code %d (%s)", got3.out, got3.code, got3.err)
	}
	javaReadJC := run(t, "", "java", "-cp", c2, "Evo", jcSer)
	if javaReadJC.code != 0 || javaReadJC.out != want.out {
		t.Fatalf("java read jc evolution stream: %q vs %q (%s)", javaReadJC.out, want.out, javaReadJC.err)
	}
}

// TestSerializationPutGetFields checks the ObjectOutputStream.PutField and
// ObjectInputStream.GetField APIs, including primitive/object put/get
// overloads and cross-stream interop with HotSpot.
func TestSerializationPutGetFields(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "PutGet.java")
	if err := os.WriteFile(src, []byte(`import java.io.*;
public class PutGet {
  static class P implements Serializable {
    private static final long serialVersionUID = 7L;
    boolean z; byte by; char ch; short sh; int a; long l; float fl; double d; String s; int unset;
    P() {}
    P(boolean z, byte by, char ch, short sh, int a, long l, float fl, double d, String s) {
      this.z = z; this.by = by; this.ch = ch; this.sh = sh; this.a = a; this.l = l;
      this.fl = fl; this.d = d; this.s = s; this.unset = 123;
    }
    private void writeObject(ObjectOutputStream out) throws IOException {
      ObjectOutputStream.PutField f = out.putFields();
      f.put("z", z);
      f.put("by", by);
      f.put("ch", ch);
      f.put("sh", sh);
      f.put("a", a);
      f.put("l", l);
      f.put("fl", fl);
      f.put("d", d);
      f.put("s", s);
      out.writeFields();
    }
    private void readObject(ObjectInputStream in) throws IOException, ClassNotFoundException {
      ObjectInputStream.GetField f = in.readFields();
      System.out.println("defaulted=" + f.defaulted("z") + ":" + f.defaulted("unset") + ":" + f.defaulted("s"));
      z = f.get("z", false);
      by = f.get("by", (byte)-1);
      ch = f.get("ch", '?');
      sh = f.get("sh", (short)-1);
      a = f.get("a", -1);
      l = f.get("l", -1L);
      fl = f.get("fl", -1.0f);
      d = f.get("d", -1.0d);
      unset = f.get("unset", -1);
      s = (String) f.get("s", "def");
      System.out.println("osc=" + f.getObjectStreamClass().getName());
    }
    public String toString() {
      return z + ":" + by + ":" + ch + ":" + sh + ":" + a + ":" + l + ":" + fl + ":" + d + ":" + s + ":" + unset;
    }
  }
  public static void main(String[] args) throws Exception {
    if (args[0].equals("w")) {
      ByteArrayOutputStream b = new ByteArrayOutputStream();
      ObjectOutputStream o = new ObjectOutputStream(b);
      o.writeObject(new P(true, (byte)-5, 'Q', (short)321, 42, 9876543210L, 1.5f, 2.25d, "hello"));
      o.close();
      try (FileOutputStream f = new FileOutputStream(args[1])) { f.write(b.toByteArray()); }
      System.out.println("wrote");
    } else {
      byte[] data = new byte[(int) new File(args[1]).length()];
      try (DataInputStream f = new DataInputStream(new FileInputStream(args[1]))) { f.readFully(data); }
      ObjectInputStream i = new ObjectInputStream(new ByteArrayInputStream(data));
      System.out.println(i.readObject());
    }
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "putget")
	run(t, "", jc, "build", "-o", bin, src)
	javaStream := filepath.Join(tmp, "java.ser")
	jcStream := filepath.Join(tmp, "jc.ser")
	jw := run(t, "", "java", "-cp", classes, "PutGet", "w", javaStream)
	if jw.code != 0 || strings.TrimSpace(jw.out) != "wrote" {
		t.Fatalf("java write failed: %q code %d %s", jw.out, jw.code, jw.err)
	}
	cw := run(t, "", bin, "w", jcStream)
	if cw.code != 0 || cw.out != jw.out {
		t.Fatalf("jc write failed: %q code %d %s", cw.out, cw.code, cw.err)
	}
	want := run(t, "", "java", "-cp", classes, "PutGet", "r", javaStream)
	if want.code != 0 {
		t.Fatalf("java read failed: %s", want.err)
	}
	javaReadsJC := run(t, "", "java", "-cp", classes, "PutGet", "r", jcStream)
	if javaReadsJC.code != 0 || javaReadsJC.out != want.out {
		t.Fatalf("java reading jc fields mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, javaReadsJC.out, javaReadsJC.err)
	}
	jcReadsJava := run(t, "", bin, "r", javaStream)
	if jcReadsJava.code != 0 || jcReadsJava.out != want.out {
		t.Fatalf("jc reading java fields mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, jcReadsJava.out, jcReadsJava.err)
	}
	jcReadsJC := run(t, "", bin, "r", jcStream)
	if jcReadsJC.code != 0 || jcReadsJC.out != want.out {
		t.Fatalf("jc reading jc fields mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, jcReadsJC.out, jcReadsJC.err)
	}
}

// TestSerializationJDKTypes checks common JDK serializable types (UUID,
// Properties, TreeMap/TreeSet, EnumSet, and Collections wrappers/proxies)
// interoperate with HotSpot in both directions.
func TestSerializationJDKTypes(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "JdkTypes.java")
	if err := os.WriteFile(src, []byte(`import java.io.*;
import java.util.*;
public class JdkTypes {
  enum Color { RED, GREEN, BLUE }
  public static void main(String[] args) throws Exception {
    if (args[0].equals("w")) {
      ByteArrayOutputStream b = new ByteArrayOutputStream();
      ObjectOutputStream o = new ObjectOutputStream(b);
      o.writeObject(UUID.fromString("11223344-5566-7788-99aa-bbccddeeff00"));
      Properties p = new Properties();
      p.setProperty("a", "1"); p.setProperty("b", "two");
      o.writeObject(p);
      TreeMap<String, Integer> tm = new TreeMap<String, Integer>();
      tm.put("b", 2); tm.put("a", 1); tm.put("c", 3); o.writeObject(tm);
      TreeSet<String> ts = new TreeSet<String>();
      ts.add("b"); ts.add("c"); ts.add("a"); o.writeObject(ts);
      o.writeObject(EnumSet.of(Color.RED, Color.BLUE));
      o.writeObject(Collections.singletonList("x"));
      ArrayList<String> al = new ArrayList<String>();
      al.add("a"); al.add("b");
      o.writeObject(Collections.unmodifiableList(al));
      HashSet<String> hs = new HashSet<String>();
      hs.add("q"); hs.add("p");
      o.writeObject(Collections.unmodifiableSet(hs));
      HashMap<String, Integer> hm = new HashMap<String, Integer>();
      hm.put("k", 9);
      o.writeObject(Collections.unmodifiableMap(hm));
      o.writeObject(Collections.nCopies(3, "z"));
      o.close();
      byte[] data = b.toByteArray();
      try (FileOutputStream f = new FileOutputStream(args[1])) { f.write(data); }
      System.out.println("header=" + String.format("%02x%02x%02x%02x", data[0] & 255, data[1] & 255, data[2] & 255, data[3] & 255));
    } else {
      byte[] data = new byte[(int) new File(args[1]).length()];
      try (DataInputStream f = new DataInputStream(new FileInputStream(args[1]))) { f.readFully(data); }
      ObjectInputStream i = new ObjectInputStream(new ByteArrayInputStream(data));
      UUID u = (UUID) i.readObject();
      System.out.println("uuid=" + u);
      Properties p = (Properties) i.readObject();
      System.out.println("props=" + p.getProperty("a") + ":" + p.getProperty("b"));
      System.out.println("treemap=" + i.readObject());
      System.out.println("treeset=" + i.readObject());
      System.out.println("enumset=" + i.readObject());
      System.out.println("singleton=" + i.readObject());
      System.out.println("unmodlist=" + i.readObject());
      Set<String> us = (Set<String>) i.readObject();
      System.out.println("unmodset=" + new TreeSet<String>(us));
      System.out.println("unmodmap=" + i.readObject());
      System.out.println("nCopies=" + i.readObject());
    }
  }
}`), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "jdktypes")
	run(t, "", jc, "build", "-o", bin, src)
	javaStream := filepath.Join(tmp, "java.ser")
	jcStream := filepath.Join(tmp, "jc.ser")
	jw := run(t, "", "java", "-cp", classes, "JdkTypes", "w", javaStream)
	if jw.code != 0 || !strings.Contains(jw.out, "header=aced0005") {
		t.Fatalf("java write failed: %q code %d %s", jw.out, jw.code, jw.err)
	}
	cw := run(t, "", bin, "w", jcStream)
	if cw.code != 0 || cw.out != jw.out {
		t.Fatalf("jc write failed: %q code %d %s", cw.out, cw.code, cw.err)
	}
	want := run(t, "", "java", "-cp", classes, "JdkTypes", "r", javaStream)
	if want.code != 0 {
		t.Fatalf("java read failed: %s", want.err)
	}
	javaReadsJC := run(t, "", "java", "-cp", classes, "JdkTypes", "r", jcStream)
	if javaReadsJC.code != 0 || javaReadsJC.out != want.out {
		t.Fatalf("java reading jc JDK types mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, javaReadsJC.out, javaReadsJC.err)
	}
	jcReadsJava := run(t, "", bin, "r", javaStream)
	if jcReadsJava.code != 0 || jcReadsJava.out != want.out {
		t.Fatalf("jc reading java JDK types mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, jcReadsJava.out, jcReadsJava.err)
	}
	jcReadsJC := run(t, "", bin, "r", jcStream)
	if jcReadsJC.code != 0 || jcReadsJC.out != want.out {
		t.Fatalf("jc reading jc JDK types mismatch\n--- want ---\n%s--- got ---\n%s%s", want.out, jcReadsJC.out, jcReadsJC.err)
	}
}
