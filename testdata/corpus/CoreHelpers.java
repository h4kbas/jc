// release: 11
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.CharArrayReader;
import java.io.CharConversionException;
import java.io.DataInput;
import java.io.DataInputStream;
import java.io.DataOutput;
import java.io.DataOutputStream;
import java.io.IOException;
import java.io.UncheckedIOException;
import java.text.DateFormat;
import java.text.ParseException;
import java.text.ParsePosition;
import java.text.SimpleDateFormat;
import java.util.AbstractCollection;
import java.util.AbstractList;
import java.util.AbstractSet;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Comparator;
import java.util.Date;
import java.util.Iterator;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.NoSuchElementException;
import java.util.Objects;
import java.util.Optional;
import java.util.Set;
import java.util.StringJoiner;
import java.util.StringTokenizer;
import java.util.TimeZone;
import java.util.UUID;
import java.util.function.Function;
import java.util.logging.Level;
import java.util.logging.Logger;
import java.time.Instant;
import java.time.LocalDate;
import java.time.ZoneId;
import java.time.temporal.ChronoField;
import java.time.temporal.ChronoUnit;

// CoreHelpers.java covers W4 helper breadth across java.lang, java.util,
// java.io, java.text, java.util.logging and java.time temporal constants.
public class CoreHelpers {
    enum Color { RED, GREEN, BLUE }

    static class Nested {}

    static class MiniColl extends AbstractCollection<String> {
        final ArrayList<String> data = new ArrayList<String>();
        public Iterator<String> iterator() { return data.iterator(); }
        public int size() { return data.size(); }
        public boolean add(String s) { return data.add(s); }
    }

    static class MiniList extends AbstractList<String> {
        final ArrayList<String> data = new ArrayList<String>();
        public String get(int i) { return data.get(i); }
        public int size() { return data.size(); }
        public boolean add(String s) { return data.add(s); }
    }

    static class MiniSet extends AbstractSet<Integer> {
        final ArrayList<Integer> data = new ArrayList<Integer>();
        public Iterator<Integer> integerIterator() { return data.iterator(); }
        public Iterator<Integer> iterator() { return data.iterator(); }
        public int size() { return data.size(); }
        public boolean add(Integer i) { return data.add(i); }
    }

    static void arraysChecks() {
        System.out.println("aeq=" + Arrays.equals(new int[]{1, 2}, new int[]{1, 2})
                + "," + Arrays.equals(new int[]{1, 2}, new int[]{1, 3})
                + "," + Arrays.equals(new String[]{"a", "b"}, new String[]{"a", "b"})
                + "," + Arrays.equals(new byte[]{1, 2}, new byte[]{1, 2})
                + "," + Arrays.equals(new boolean[]{true, false}, new boolean[]{true, false}));
        System.out.println("ahash=" + Arrays.hashCode(new int[]{1, 2, 3})
                + "," + Arrays.hashCode(new String[]{"a", null, "b"})
                + "," + Arrays.hashCode(new byte[]{1, 2})
                + "," + Arrays.hashCode(new long[]{3, 4}));
        int[] fill = new int[]{1, 2, 3, 4, 5};
        Arrays.fill(fill, 1, 4, 9);
        int[] fullFill = new int[3];
        Arrays.fill(fullFill, 7);
        char[] cf = new char[]{'a', 'b', 'c', 'd'};
        Arrays.fill(cf, 1, 3, 'x');
        boolean[] bf = new boolean[4];
        Arrays.fill(bf, 1, 3, true);
        System.out.println("afill=" + Arrays.toString(fill) + " " + Arrays.toString(fullFill) + " " + new String(cf)
                + " " + Arrays.toString(bf));
        try { Arrays.fill(fill, 2, 1, 0); System.out.println("fillBad"); }
        catch (IllegalArgumentException e) { System.out.println("fillBad=IAE"); }
        int[] sorted = new int[]{2, 4, 6, 8};
        System.out.println("abs=" + Arrays.binarySearch(sorted, 6) + "," + Arrays.binarySearch(sorted, 5)
                + "," + Arrays.binarySearch(sorted, 1, 3, 4)
                + "," + Arrays.binarySearch(new String[]{"apple", "fig", "pear"}, "fig")
                + "," + Arrays.binarySearch(new String[]{"a", "b", "c"}, "bb",
                        Comparator.naturalOrder()));
        int[] src = new int[]{1, 2, 3};
        int[] copy = Arrays.copyOf(src, 5);
        int[] range = Arrays.copyOfRange(src, 1, 4);
        short[] sr = Arrays.copyOfRange(new short[]{1, 2, 3}, 1, 3);
        boolean[] br = Arrays.copyOfRange(new boolean[]{true, false, true}, 1, 3);
        double[] dr = Arrays.copyOfRange(new double[]{1.5, 2.5, 3.5}, 0, 2);
        float[] fr = Arrays.copyOfRange(new float[]{1.5f, 2.5f}, 1, 2);
        System.out.println("acopy=" + Arrays.toString(copy) + " " + Arrays.toString(range)
                + " " + Arrays.toString(sr) + " " + Arrays.toString(br)
                + " " + Arrays.toString(dr) + " " + Arrays.toString(fr));
        Object[] nested = new Object[]{new int[]{1, 2}, new String[]{"x", null}, null};
        System.out.println("deep=" + Arrays.deepToString(nested)
                + " " + Arrays.deepEquals(nested, new Object[]{new int[]{1, 2}, new String[]{"x", null}, null}));
        System.out.println("atostr=" + Arrays.toString(new long[]{7, 8}) + " " + Arrays.toString(new char[]{'h', 'i'})
                + " " + Arrays.toString(new boolean[]{false, true}) + " " + Arrays.toString(new double[]{1.5}));
    }

    static void collectionsChecks() {
        ArrayList<String> list = new ArrayList<String>();
        System.out.println("addAll=" + Collections.addAll(list, "a", "b", "c") + " " + list);
        Set<String> one = Collections.singleton("only");
        Map<String, Integer> sm = Collections.singletonMap("k", 7);
        try { one.add("x"); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("singletonSet"); }
        try { sm.put("z", 1); System.out.println("bad"); } catch (UnsupportedOperationException e) { System.out.println("singletonMap"); }
        System.out.println("single=" + one + " " + sm + " " + one.size() + " " + sm.get("k"));
        System.out.println("emptyIter=" + Collections.emptyIterator().hasNext()
                + " " + Collections.emptyList().isEmpty() + " " + Collections.emptySet().isEmpty()
                + " " + Collections.emptyMap().isEmpty());
        try { Collections.emptyIterator().next(); System.out.println("bad"); } catch (NoSuchElementException e) { System.out.println("emptyNext"); }
        List<String> ul = Collections.unmodifiableList(list);
        List<String> sl = Collections.synchronizedList(new ArrayList<String>(list));
        System.out.println("wrap=" + ul + " " + sl + " " + Collections.unmodifiableSet(one));
        MiniColl mc = new MiniColl();
        mc.add("m1");
        MiniList ml = new MiniList();
        ml.add("l1");
        MiniSet ms = new MiniSet();
        ms.add(5);
        System.out.println("abstract=" + mc.size() + ":" + mc.iterator().next()
                + " " + ml.size() + ":" + ml.get(0) + " " + ms.size());
        ArrayList<String> al = new ArrayList<String>(list);
        Object[] arr = al.toArray();
        Object[] arr2 = al.toArray(new String[0]);
        System.out.println("toArray=" + arr.length + " " + Arrays.toString(arr2));
    }

    static void stringChecks() {
        String s = "Hello World";
        char[] buf = new char[8];
        s.getChars(0, 5, buf, 1);
        System.out.println("getChars=" + new String(buf, 1, 5) + " cp=" + s.codePointCount(0, s.length())
                + " last=" + s.lastIndexOf('o', 7) + "," + s.lastIndexOf("o", 7)
                + " region=" + s.regionMatches(true, 0, "hello", 0, 5)
                + "," + s.regionMatches(6, "World", 0, 5)
                + " ci=" + s.compareToIgnoreCase("hello world"));
        System.out.println("uni=" + "\u00e4".compareToIgnoreCase("\u00c4")
                + "," + "\u0130".compareToIgnoreCase("i")
                + "," + "\u00e4BC".regionMatches(true, 0, "\u00c4bc", 0, 3)
                + "," + "\u0130".regionMatches(true, 0, "i", 0, 1)
                + "," + "\u00e4".equalsIgnoreCase("\u00c4"));
        String supp = "a\uD83D\uDE00b";
        System.out.println("supp=" + supp.length() + "," + supp.lastIndexOf(0x1F600)
                + "," + supp.lastIndexOf(0x1F600, 0) + "," + supp.lastIndexOf(0x1F600, 2)
                + "," + supp.indexOf(0x1F600) + "," + supp.indexOf(0x1F600, 2));
        try { "abc".getChars(-1, 2, new char[2], 0); System.out.println("gcSrcBad"); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("gcSrcBad=SIOOBE"); }
        try { "abc".getChars(0, 2, new char[1], 0); System.out.println("gcDstBad"); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("gcDstBad=SIOOBE"); }
        StringBuffer sb = new StringBuffer("ab");
        sb.append('c').append(1).append(2L).append(true).append(1.5f).append(2.5)
                .append((Object) null).append(new char[]{'x', 'y', 'z'}, 1, 2)
                .append((CharSequence) "PQR", 1, 3);
        sb.appendCodePoint(0x1F600);
        System.out.println("sb=" + sb.substring(0, sb.length() - 2) + " len=" + sb.length()
                + " cp=" + sb.codePointAt(sb.length() - 2) + ":" + sb.codePointAt(sb.length() - 1));
        StringBuffer sb2 = new StringBuffer(16);
        sb2.append("abcdef").insert(1, 'X').insert(0, "Z").insert(2, 99)
                .insert(0, new char[]{'1', '2', '3'}, 1, 2);
        System.out.println("sb2=" + sb2 + " idx=" + sb2.indexOf("2")
                + "," + sb2.lastIndexOf("b", 5));
        char[] dst = new char[10];
        sb2.getChars(0, 3, dst, 2);
        System.out.println("sbchars=" + new String(dst, 2, 3) + " sub=" + sb2.substring(1, 4)
                + " subseq=" + sb2.subSequence(0, 2) + " cpbefore=" + sb.codePointBefore(sb.length())
                + " cpcount=" + sb.codePointCount(0, sb.length()));
        sb2.delete(0, 1).deleteCharAt(1).replace(0, 2, "QQ").setCharAt(0, 'W');
        System.out.println("sb2edit=" + sb2 + " capok=" + (sb2.capacity() >= sb2.length()));
        sb2.setLength(3);
        System.out.println("sb2cut=" + sb2 + " charAt=" + sb2.charAt(0)
                + " cmp=" + sb2.compareTo(new StringBuffer("WQ9")) + "," + sb2.compareTo(new StringBuffer("A"))
                + " chars=" + new StringBuffer("abc").chars().sum() + ":" + new StringBuffer("abc").codePoints().sum());
        StringBuilder sbd = new StringBuilder((CharSequence) "base");
        sbd.append((CharSequence) "abcd", 1, 3).append(new StringBuffer("S")).append(new char[]{'!', '?'})
                .insert(0, (CharSequence) "XY").insert(1, (CharSequence) "abcdef", 1, 3)
                .insert(0, false).insert(0, 3.5).insert(0, 4.5f).insert(0, (Object) "o");
        char[] sd = new char[2];
        sbd.getChars(1, 3, sd, 0);
        System.out.println("sbd=" + sbd + " len=" + sbd.length() + " g=" + new String(sd)
                + " cp=" + sbd.codePointCount(0, sbd.length()) + " off=" + sbd.offsetByCodePoints(0, 2));
        System.out.println("obcpSupp=" + new StringBuilder("a\uD83D\uDE00b").offsetByCodePoints(1, 1));
        try { new StringBuilder("abc").offsetByCodePoints(0, 4); System.out.println("obcpHighBad"); }
        catch (IndexOutOfBoundsException e) { System.out.println("obcpHigh=IOOBE"); }
        try { new StringBuffer("abc").offsetByCodePoints(2, -3); System.out.println("obcpLowBad"); }
        catch (IndexOutOfBoundsException e) { System.out.println("obcpLow=IOOBE"); }
        try { new StringBuilder("abc").offsetByCodePoints(5, 0); System.out.println("obcpIdxBad"); }
        catch (IndexOutOfBoundsException e) { System.out.println("obcpIdx=IOOBE"); }
    }

    static void langChecks() {
        System.out.println("enum=" + Enum.valueOf(Color.class, "GREEN")
                + " " + Enum.valueOf(Color.class, "RED").ordinal());
        try { Enum.valueOf(Color.class, "NOPE"); System.out.println("bad"); }
        catch (IllegalArgumentException e) { System.out.println("enumBad"); }
        CharSequence cs = String.class.cast("casted");
        System.out.println("cast=" + cs);
        try { Integer.class.cast("nope"); System.out.println("bad"); }
        catch (ClassCastException e) { System.out.println("castBad"); }
        System.out.println("canon=" + String.class.getCanonicalName() + "|" + int.class.getCanonicalName()
                + "|" + int[].class.getCanonicalName() + "|" + String[].class.getCanonicalName()
                + "|" + Nested.class.getCanonicalName());
        Object a = new Object();
        Object b = new Object();
        System.out.println("identity=" + (System.identityHashCode(a) == System.identityHashCode(a))
                + "," + (System.identityHashCode(a) != System.identityHashCode(b)));
        String sep = System.lineSeparator();
        System.out.println("lineSep=" + sep.length() + ":" + (sep.equals("\n") || sep.equals("\r\n")));
        System.out.println("objhash=" + Objects.hashCode(null) + "," + (Objects.hashCode("x") == "x".hashCode())
                + " check=" + Objects.checkIndex(2, 4));
        try { Objects.checkIndex(4, 4); System.out.println("bad"); }
        catch (IndexOutOfBoundsException e) { System.out.println("checkBad"); }
    }

    static void utilChecks() {
        Optional<String> some = Optional.of("abc");
        Optional<String> none = Optional.empty();
        Function<String, Integer> len = (String x) -> x.length();
        Function<Object, Object> id = Function.identity();
        System.out.println("optmap=" + some.map(String::length).get() + "," + none.map(len).isPresent()
                + " filter=" + some.filter(x -> x.startsWith("a")).isPresent()
                + "," + some.filter(x -> x.startsWith("z")).isPresent()
                + " id=" + id.apply("same"));
        try { none.map(null); System.out.println("mapNullBad"); }
        catch (NullPointerException e) { System.out.println("mapNull=NPE"); }
        try { none.filter(null); System.out.println("filterNullBad"); }
        catch (NullPointerException e) { System.out.println("filterNull=NPE"); }
        StringJoiner sj = new StringJoiner(",", "[", "]");
        sj.add("a").add("b");
        StringJoiner sj2 = new StringJoiner("-");
        sj2.add("c");
        sj.merge(sj2);
        System.out.println("sj=" + sj + " len=" + sj.length());
        StringJoiner mergeEmpty = new StringJoiner(",");
        mergeEmpty.add("x");
        StringJoiner otherEmpty = new StringJoiner(";");
        otherEmpty.setEmptyValue("EMPTY");
        mergeEmpty.merge(otherEmpty);
        StringJoiner mergeWrapped = new StringJoiner(",", "[", "]");
        mergeWrapped.merge(new StringJoiner("-", "<", ">").add("y").add("z"));
        StringJoiner mergeIntoEmpty = new StringJoiner(",", "[", "]");
        mergeIntoEmpty.merge(new StringJoiner("-", "<", ">").add("y"));
        System.out.println("sjmerge=" + mergeEmpty + "|" + mergeWrapped + "|" + mergeIntoEmpty);
        StringJoiner empty = new StringJoiner(",");
        empty.setEmptyValue("none");
        System.out.println("sjempty=" + empty + " " + new StringJoiner(",").toString());
        UUID u = UUID.fromString("123e4567-e89b-12d3-a456-426614174000");
        UUID u2 = new UUID(u.getMostSignificantBits(), u.getLeastSignificantBits());
        UUID r = UUID.randomUUID();
        System.out.println("uuid=" + u + " eq=" + u.equals(u2) + " cmp=" + u.compareTo(u2)
                + " hash=" + (u.hashCode() == u2.hashCode()) + " ver=" + u.version()
                + " var=" + u.variant() + " rand=" + r.toString().length() + ":" + r.version() + ":" + r.variant());
        try { UUID.fromString("bad"); System.out.println("bad"); } catch (IllegalArgumentException e) { System.out.println("uuidBad"); }
        StringTokenizer st = new StringTokenizer("a,b,,c", ",");
        StringBuilder tok = new StringBuilder();
        System.out.println("tokcount=" + st.countTokens());
        while (st.hasMoreTokens()) tok.append(st.nextToken()).append('|');
        System.out.println("tok=" + tok);
        StringTokenizer st2 = new StringTokenizer("a,b;c", ",;", true);
        StringBuilder tok2 = new StringBuilder();
        while (st2.hasMoreElements()) tok2.append(st2.nextElement()).append('/');
        System.out.println("tok2=" + tok2);
        StringTokenizer st3 = new StringTokenizer("x y z");
        System.out.println("tok3=" + st3.nextToken() + " " + st3.nextToken(" ") + " " + st3.countTokens());
        java.util.Stack<String> stack = new java.util.Stack<String>();
        stack.push("a");
        stack.push("b");
        System.out.println("stack=" + stack.peek() + " " + stack.search("a") + " " + stack.search("z")
                + " empty=" + stack.empty() + " pop=" + stack.pop() + " size=" + stack.size()
                + " now=" + stack);
        java.util.Stack<String> emptyStack = new java.util.Stack<String>();
        try { emptyStack.pop(); System.out.println("bad"); } catch (java.util.EmptyStackException e) { System.out.println("stackEmpty"); }
    }

    static void ioChecks() throws Exception {
        IOException ioe = new IOException("oops");
        UncheckedIOException uio = new UncheckedIOException("wrap", ioe);
        UncheckedIOException uio2 = new UncheckedIOException(ioe);
        System.out.println("uio=" + uio.getMessage() + ":" + (uio.getCause() == ioe)
                + ":" + (uio2.getCause() == ioe));
        CharConversionException cce = new CharConversionException("conv");
        System.out.println("cce=" + cce.getMessage());
        ByteArrayOutputStream baos = new ByteArrayOutputStream();
        DataOutput out = new DataOutputStream(baos);
        out.writeBoolean(true);
        out.writeByte(7);
        out.writeByte(200);
        out.writeShort(300);
        out.writeChar('Q');
        out.writeInt(12345);
        out.writeLong(9876543210L);
        out.writeFloat(1.5f);
        out.writeDouble(2.5);
        out.writeUTF("hi");
        byte[] bytes = baos.toByteArray();
        DataInput in = new DataInputStream(new ByteArrayInputStream(bytes));
        System.out.println("data=" + in.readBoolean() + "," + in.readByte() + "," + in.readUnsignedByte()
                + "," + in.readShort() + "," + in.readChar() + "," + in.readInt() + "," + in.readLong()
                + "," + in.readFloat() + "," + in.readDouble() + "," + in.readUTF());
        DataInputStream rf = new DataInputStream(new ByteArrayInputStream("XYZ".getBytes("UTF-8")));
        byte[] f = new byte[4];
        rf.readFully(f, 1, 2);
        System.out.println("readFully=" + Arrays.toString(f));
        ByteArrayOutputStream baos2 = new ByteArrayOutputStream();
        DataOutput out2 = new DataOutputStream(baos2);
        out2.writeBytes("AB");
        out2.writeChars("CD");
        out2.write(new byte[]{1, 2, 3}, 1, 1);
        DataInput in2 = new DataInputStream(new ByteArrayInputStream(baos2.toByteArray()));
        System.out.println("data2=" + (char) in2.readByte() + (char) in2.readByte()
                + "," + in2.readChar() + "," + in2.readByte());
        DataInputStream lineIn = new DataInputStream(new ByteArrayInputStream("one\ntwo\n".getBytes("UTF-8")));
        System.out.println("lines=" + lineIn.readLine() + "," + lineIn.readLine());
        char[] chars = "abcdef".toCharArray();
        CharArrayReader car = new CharArrayReader(chars, 1, 4);
        System.out.println("car=" + (char) car.read() + (char) car.read());
        car.mark(4);
        car.skip(1);
        int next = car.read();
        car.reset();
        System.out.println("car2=" + (char) next + "," + (char) car.read() + " ready=" + car.ready());
        car.close();
    }

    static void textChecks() throws Exception {
        ParseException pe = new ParseException("bad date", 7);
        System.out.println("pe=" + pe.getMessage() + ":" + pe.getErrorOffset());
        ParsePosition pp = new ParsePosition(0);
        pp.setIndex(3);
        pp.setErrorIndex(9);
        System.out.println("pp=" + pp.getIndex() + "," + pp.getErrorIndex());
        SimpleDateFormat fmt = new SimpleDateFormat("yyyy-MM-dd", Locale.US);
        fmt.setTimeZone(TimeZone.getTimeZone("UTC"));
        fmt.setLenient(false);
        DateFormat df = fmt;
        Date d = df.parse("2020-02-03");
        System.out.println("df=" + d.getTime() + " pat=" + fmt.toPattern() + " lenient=" + df.isLenient()
                + " zone=" + df.getTimeZone().getID());
        String text = "2021-03-04rest";
        ParsePosition pos = new ParsePosition(0);
        Date d2 = df.parse(text, pos);
        System.out.println("dfpos=" + d2.getTime() + " idx=" + pos.getIndex() + " err=" + pos.getErrorIndex());
        ParsePosition badPos = new ParsePosition(0);
        Date d3 = df.parse("nope", badPos);
        System.out.println("dfbad=" + (d3 == null) + " err=" + (badPos.getErrorIndex() >= 0));
        try { df.parse("nope"); System.out.println("bad"); } catch (ParseException e) { System.out.println("parseEx=" + (e.getErrorOffset() >= 0)); }
    }

    static void logTimeChecks() {
        System.out.println("level=" + Level.INFO.getName() + ":" + Level.INFO.intValue() + ":" + Level.WARNING
                + ":" + (Level.parse("FINE") == Level.FINE) + ":" + Level.parse("450").intValue());
        Logger lg = Logger.getLogger("CoreHelpers");
        Logger lg2 = Logger.getLogger("CoreHelpers");
        System.out.println("logger=" + (lg == lg2) + ":" + lg.getName() + ":" + lg.getUseParentHandlers()
                + ":" + (lg.getLevel() == null));
        lg.setLevel(Level.WARNING);
        System.out.println("logger2=" + (lg.getLevel() == Level.WARNING) + ":" + lg.isLoggable(Level.SEVERE)
                + ":" + lg.isLoggable(Level.INFO) + ":" + (Logger.getAnonymousLogger().getName() == null));
        System.out.println("cf=" + ChronoField.YEAR.name() + ":" + ChronoField.YEAR.ordinal()
                + ":" + ChronoField.DAY_OF_MONTH.isDateBased() + ":" + ChronoField.NANO_OF_SECOND.isTimeBased()
                + ":" + ChronoField.YEAR.getBaseUnit() + ":" + ChronoField.YEAR.getRangeUnit()
                + ":" + ChronoField.values().length + ":" + (ChronoField.valueOf("MONTH_OF_YEAR") == ChronoField.MONTH_OF_YEAR));
        System.out.println("cu=" + ChronoUnit.DAYS.name() + ":" + ChronoUnit.DAYS.ordinal()
                + ":" + ChronoUnit.DAYS.isDateBased() + ":" + ChronoUnit.NANOS.isTimeBased()
                + ":" + ChronoUnit.values().length + ":" + (ChronoUnit.valueOf("HOURS") == ChronoUnit.HOURS));
        System.out.println("time=" + LocalDate.MIN + "|" + LocalDate.MAX + "|" + Instant.MIN + "|" + Instant.MAX
                + "|" + ZoneId.SHORT_IDS.get("PST") + "|" + ZoneId.SHORT_IDS.size());
    }

    public static void main(String[] args) throws Exception {
        arraysChecks();
        collectionsChecks();
        stringChecks();
        langChecks();
        utilChecks();
        ioChecks();
        textChecks();
        logTimeChecks();
    }
}
