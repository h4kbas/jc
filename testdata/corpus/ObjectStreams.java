import java.io.*;
import java.util.*;

// ObjectStreams.java covers ObjectOutputStream/ObjectInputStream round trips,
// serialVersionUID/class descriptors, custom hooks, cycles, collections and
// System.console() behavior under redirected streams.
public class ObjectStreams {
  static class Point implements Serializable {
    private static final long serialVersionUID = 42L;
    int x;
    int y;
    String label;
    transient int temp = 7;
    static int counter = 5;
    double d;
    boolean flag;
    long id;

    Point(int x, int y, String label) {
      this.x = x;
      this.y = y;
      this.label = label;
      this.temp = 9;
    }

    public String toString() {
      return x + "," + y + "," + label + "," + temp + "," + d + "," + flag + "," + id;
    }
  }

  static class DefaultId implements Serializable {
    String name;
    int[] nums;
    List<String> list;

    DefaultId(String n) {
      name = n;
      nums = new int[] {1, 2, 3};
      list = new ArrayList<String>();
      list.add("a");
    }
  }

  static class ImplDefault implements Serializable {
    public int a;
    public String b;

    ImplDefault(int a, String b) {
      this.a = a;
      this.b = b;
    }

    public long calculate() {
      return a + b.length();
    }
  }

  static class NotSer {
    int x = 1;
  }

  static class Node implements Serializable {
    private static final long serialVersionUID = 7L;
    String value;
    Node next;
  }

  static class Fields implements Serializable {
    private static final long serialVersionUID = 1L;
    boolean z = true;
    byte b = 7;
    char c = 'Z';
    short s = 300;
    int i = -42;
    long j = 9876543210L;
    float f = 1.5f;
    double d = -2.25;
    String str = "s";
    int[] ia = {9, 8, 7};
    boolean[] za = {true, false};
    String[] sa = {"a", null, "c"};
    List<Object> list;

    Fields() {
      list = new ArrayList<Object>();
      list.add(ia);
      list.add(this);
    }
  }

  static class Override extends Fields {
    private static final long serialVersionUID = 2L;
    int extra = 12;
  }

  static class Custom implements Serializable {
    private static final long serialVersionUID = 9L;
    int a;
    String b;
    transient int t;

    Custom(int a, String b) {
      this.a = a;
      this.b = b;
      this.t = 5;
    }

    private void writeObject(ObjectOutputStream out) throws IOException {
      out.defaultWriteObject();
      out.writeInt(a * 10);
    }

    private void readObject(ObjectInputStream in) throws IOException, ClassNotFoundException {
      in.defaultReadObject();
      int extra = in.readInt();
      t = extra;
    }

    public String toString() {
      return a + "," + b + "," + t;
    }
  }

  static class External implements Externalizable {
    public static final long serialVersionUID = 5L;
    int a;
    String b;

    public External() {
      a = -1;
      b = "def";
    }

    External(int a, String b) {
      this.a = a;
      this.b = b;
    }

    public void writeExternal(ObjectOutput out) throws IOException {
      out.writeInt(a);
      out.writeUTF(b);
    }

    public void readExternal(ObjectInput in) throws IOException {
      a = in.readInt();
      b = in.readUTF();
    }

    public String toString() {
      return a + ":" + b;
    }
  }

  static class Replaceable implements Serializable {
    private static final long serialVersionUID = 11L;
    int v;

    Replaceable(int v) {
      this.v = v;
    }

    private Object writeReplace() throws ObjectStreamException {
      return new Replacement(v + 100);
    }
  }

  static class Replacement implements Serializable {
    private static final long serialVersionUID = 12L;
    int v;

    Replacement(int v) {
      this.v = v;
    }

    private Object readResolve() throws ObjectStreamException {
      return new Replacement(v + 1);
    }

    public String toString() {
      return "R" + v;
    }
  }

  static class NonSerBase {
    int x;

    NonSerBase() {
      x = 7;
    }
  }

  static class NonSerSub extends NonSerBase implements Serializable {
    private static final long serialVersionUID = 13L;
    int y = 9;
  }

  static class MyList extends ArrayList<String> implements Serializable {
    private static final long serialVersionUID = 14L;
    int extra = 77;

    MyList() {
      super();
    }
  }

  static class ReplacingOut extends ObjectOutputStream {
    ReplacingOut(OutputStream out) throws IOException {
      super(out);
    }

    void enableReplace() throws IOException {
      enableReplaceObject(true);
    }

    protected Object replaceObject(Object obj) throws IOException {
      if (obj instanceof Point) {
        Point p = (Point) obj;
        if (p.x == 1) return new Point(1001, p.y, p.label);
      }
      return obj;
    }
  }

  static class ResolvingIn extends ObjectInputStream {
    ResolvingIn(InputStream in) throws IOException {
      super(in);
    }

    void enableResolve() throws IOException {
      enableResolveObject(true);
    }

    protected Object resolveObject(Object obj) throws IOException {
      if (obj instanceof Point) {
        Point p = (Point) obj;
        if (p.x == 1001) return new Point(3001, p.y, p.label);
      }
      return obj;
    }
  }

  enum Color { RED, GREEN, BLUE }

  public static void main(String[] args) throws Exception {
    ByteArrayOutputStream baos = new ByteArrayOutputStream();
    ObjectOutputStream out = new ObjectOutputStream(baos);

    Point p = new Point(3, 4, "hi");
    p.d = 2.5;
    p.flag = true;
    p.id = 1234567890123L;
    out.writeObject(p);

    Node n1 = new Node();
    n1.value = "one";
    Node n2 = new Node();
    n2.value = "two";
    n1.next = n2;
    n2.next = n1;
    out.writeObject(n1);

    out.writeObject(new int[] {1, 2, 3});
    out.writeObject(new boolean[] {true, false});
    out.writeObject(new String[] {"a", null, "c"});
    out.writeObject("hello");
    out.writeObject(Color.GREEN);

    ArrayList<String> list = new ArrayList<String>();
    list.add("x");
    list.add("y");
    out.writeObject(list);

    LinkedHashMap<String, Integer> map = new LinkedHashMap<String, Integer>();
    map.put("a", 1);
    map.put("b", 2);
    out.writeObject(map);

    LinkedHashSet<String> set = new LinkedHashSet<String>();
    set.add("one");
    set.add("two");
    set.add("one");
    out.writeObject(set);

    out.writeObject(new Custom(5, "c"));
    out.writeObject(new External(33, "ext"));
    out.writeObject(new Replaceable(7));
    out.writeObject(new Date(123456789L));
    out.writeObject(new java.math.BigInteger("123456789012345678901234567890"));
    out.writeObject(new java.math.BigDecimal("123.450"));
    out.writeObject(null);

    out.writeInt(99);
    out.writeLong(-1234567890123L);
    out.writeUTF("utf-ok");
    out.writeBoolean(true);
    out.writeDouble(3.5);

    Fields f = new Fields();
    out.writeObject(f);
    out.writeObject(new Override());
    out.writeObject(new DefaultId("def"));
    out.flush();

    byte[] data = baos.toByteArray();
    System.out.println("bytes=" + (data.length > 0));

    ObjectInputStream in = new ObjectInputStream(new ByteArrayInputStream(data));
    Point q = (Point) in.readObject();
    System.out.println("point=" + q + " temp=" + q.temp + " counter=" + Point.counter);

    Node m1 = (Node) in.readObject();
    System.out.println("node=" + m1.value + "," + m1.next.value + "," + (m1.next.next == m1));

    int[] arr = (int[]) in.readObject();
    boolean[] ba = (boolean[]) in.readObject();
    String[] sa = (String[]) in.readObject();
    System.out.println("arr=" + arr[0] + "," + arr[1] + "," + arr[2]);
    System.out.println("barr=" + ba[0] + "," + ba[1]);
    System.out.println("sarr=" + sa[0] + "," + sa[1] + "," + sa[2]);

    System.out.println("str=" + in.readObject());
    System.out.println("enum=" + in.readObject());
    System.out.println("list=" + in.readObject());
    System.out.println("map=" + in.readObject());
    LinkedHashSet<?> s = (LinkedHashSet<?>) in.readObject();
    System.out.println("set=" + s.size() + ":" + s.contains("one") + ":" + s.contains("two"));
    System.out.println("custom=" + in.readObject());
    System.out.println("ext=" + in.readObject());
    System.out.println("replace=" + in.readObject());
    System.out.println("date=" + ((Date) in.readObject()).getTime());
    System.out.println("big=" + in.readObject());
    System.out.println("dec=" + in.readObject());
    System.out.println("null=" + in.readObject());

    System.out.println("prim=" + in.readInt() + "," + in.readLong() + "," + in.readUTF()
        + "," + in.readBoolean() + "," + in.readDouble());

    Fields g = (Fields) in.readObject();
    System.out.println("fields=" + g.z + "," + g.b + "," + (int) g.c + "," + g.s + "," + g.i
        + "," + g.j + "," + g.f + "," + g.d + "," + g.str);
    System.out.println("farr=" + Arrays.toString(g.ia) + "," + Arrays.toString(g.za)
        + "," + Arrays.toString(g.sa));
    System.out.println("cycle=" + (g.list.get(1) == g) + "," + ((int[]) g.list.get(0))[0]);

    Override o = (Override) in.readObject();
    System.out.println("override=" + o.extra + "," + o.i + "," + o.str);

    DefaultId di = (DefaultId) in.readObject();
    System.out.println("def=" + di.name + "," + di.nums.length + "," + di.list);

    ObjectStreamClass dc = ObjectStreamClass.lookup(DefaultId.class);
    ObjectStreamField[] fs = dc.getFields();
    System.out.println("suid_point=" + ObjectStreamClass.lookup(Point.class).getSerialVersionUID());
    System.out.println("suid_def=" + dc.getSerialVersionUID());
    System.out.println("name=" + dc.getName());
    System.out.println("fields=" + fs.length + ":" + fs[0].getName() + ":" + fs[0].getTypeCode());
    System.out.println("field=" + dc.getField("name") + ":" + dc.getField("nope"));
    System.out.println("class=" + (dc.forClass() == DefaultId.class));
    System.out.println("toString=" + dc.toString());

    ObjectStreamClass idc = ObjectStreamClass.lookup(ImplDefault.class);
    ObjectStreamField fa = idc.getField("a");
    ObjectStreamField fb = idc.getField("b");
    System.out.println("fieldA=" + fa + ":" + fa.getTypeCode() + ":" + fa.getTypeString()
        + ":" + fa.isPrimitive() + ":" + (fa.getType() == int.class));
    System.out.println("fieldB=" + fb + ":" + fb.getTypeCode() + ":" + fb.getTypeString()
        + ":" + fb.isPrimitive() + ":" + (fb.getType() == String.class));
    System.out.println("notser=" + ObjectStreamClass.lookup(NotSer.class) + ":"
        + ObjectStreamClass.lookupAny(NotSer.class).getSerialVersionUID());
    ObjectStreamField custom = new ObjectStreamField("count", Integer.TYPE);
    System.out.println("custom=" + custom + ":" + custom.getTypeCode() + ":" + custom.isPrimitive());

    // File-backed streams and reset() handle clearing.
    File file = new File("object-streams.bin");
    ObjectOutputStream fout = new ObjectOutputStream(new FileOutputStream(file));
    fout.writeObject(new Point(8, 9, "file"));
    fout.close();
    ObjectInputStream fin = new ObjectInputStream(new FileInputStream(file));
    Point fp = (Point) fin.readObject();
    fin.close();
    System.out.println("file=" + fp + ":deleted=" + file.delete());

    ByteArrayOutputStream rb = new ByteArrayOutputStream();
    ObjectOutputStream ro = new ObjectOutputStream(rb);
    Point shared = new Point(1, 2, "share");
    ro.writeObject(shared);
    ro.writeObject(shared);
    ro.reset();
    ro.writeObject(shared);
    ro.close();
    ObjectInputStream ri = new ObjectInputStream(new ByteArrayInputStream(rb.toByteArray()));
    Object a1 = ri.readObject();
    Object a2 = ri.readObject();
    Object a3 = ri.readObject();
    System.out.println("shared=" + (a1 == a2) + ":" + (a3 == a1) + ":" + a3);

    // Non-serializable superclass constructors run during deserialization.
    ByteArrayOutputStream nsb = new ByteArrayOutputStream();
    ObjectOutputStream nso = new ObjectOutputStream(nsb);
    nso.writeObject(new NonSerSub());
    nso.close();
    ObjectInputStream nsi = new ObjectInputStream(new ByteArrayInputStream(nsb.toByteArray()));
    NonSerSub nss = (NonSerSub) nsi.readObject();
    System.out.println("nonser=" + nss.x + "," + nss.y);

    // Serializable subclasses of built-in collections keep inherited state.
    ByteArrayOutputStream mlb = new ByteArrayOutputStream();
    ObjectOutputStream mlo = new ObjectOutputStream(mlb);
    MyList ml = new MyList();
    ml.add("a");
    ml.add("b");
    mlo.writeObject(ml);
    mlo.close();
    ObjectInputStream mli = new ObjectInputStream(new ByteArrayInputStream(mlb.toByteArray()));
    MyList mlr = (MyList) mli.readObject();
    System.out.println("sublist=" + mlr.size() + ":" + mlr.get(0) + ":" + mlr.get(1) + ":" + mlr.extra);

    // writeUTF rejects strings whose modified UTF-8 form exceeds 65535 bytes.
    ByteArrayOutputStream utfBuf = new ByteArrayOutputStream();
    ObjectOutputStream utfOut = new ObjectOutputStream(utfBuf);
    StringBuilder big = new StringBuilder();
    for (int i = 0; i < 40000; i++) big.append('\u00e9');
    try {
      utfOut.writeUTF(big.toString());
      System.out.println("utfOverflow=no");
    } catch (UTFDataFormatException e) {
      System.out.println("utfOverflow=yes");
    }

    // readUnshared rejects back-references.
    ByteArrayOutputStream usb = new ByteArrayOutputStream();
    ObjectOutputStream uso = new ObjectOutputStream(usb);
    Point up = new Point(3, 3, "u");
    uso.writeObject(up);
    uso.writeObject(up);
    uso.close();
    ObjectInputStream usi = new ObjectInputStream(new ByteArrayInputStream(usb.toByteArray()));
    Point ur = (Point) usi.readUnshared();
    try {
      usi.readUnshared();
      System.out.println("unshared=no");
    } catch (InvalidObjectException e) {
      System.out.println("unshared=yes:" + ur.x);
    }

    // enableReplaceObject and enableResolveObject hooks run during transfers.
    ByteArrayOutputStream rsb = new ByteArrayOutputStream();
    ReplacingOut rso = new ReplacingOut(rsb);
    rso.enableReplace();
    rso.writeObject(new Point(1, 2, "r"));
    rso.close();
    ResolvingIn rsi = new ResolvingIn(new ByteArrayInputStream(rsb.toByteArray()));
    rsi.enableResolve();
    Point rr = (Point) rsi.readObject();
    System.out.println("hooks=" + rr.x + "," + rr.y + "," + rr.label);

    System.out.println("console=" + (System.console() == null));
  }
}
