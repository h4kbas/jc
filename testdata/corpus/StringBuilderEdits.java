// StringBuilderEdits.java covers insert(offset,int/long/char/String), dynamic
// append (including the builder itself), indexOf from an offset, lastIndexOf,
// delete/replace/setCharAt/substring, setLength, capacity/ensureCapacity,
// append(char[],off,len) and append/wrap via CharSequence.
public class StringBuilderEdits {
  public static void main(String[] a) {
    StringBuilder sb = new StringBuilder("hello");
    sb.insert(0, 42).insert(2, "!").insert(5, 'x');
    System.out.println("ins=" + sb);
    sb.insert(1, 1234567890123L);
    System.out.println("long=" + sb);
    sb.append(sb).append(",end");
    System.out.println("dup=" + sb + " len=" + sb.length());
    System.out.println("idx=" + sb.indexOf("42") + " idxFrom=" + sb.indexOf("l", 5)
        + " last=" + sb.lastIndexOf("l"));
    StringBuilder t = new StringBuilder("abcdef");
    t.delete(1, 3).deleteCharAt(0).replace(1, 3, "XY").setCharAt(0, 'Q');
    System.out.println("edit=" + t + " sub=" + t.substring(1) + " sub2=" + t.substring(0, 2)
        + " ch=" + t.charAt(1) + " cp=" + t.codePointAt(0));
    t.setLength(3);
    System.out.println("cut=" + t + " cap=" + (t.capacity() >= 3) + " len=" + new StringBuilder().length());
    StringBuilder u = new StringBuilder();
    u.ensureCapacity(50);
    u.append(new char[]{'a', 'b', 'c', 'd'}, 1, 2);
    u.append((CharSequence) "Z").reverse();
    System.out.println("u=" + u + " done");
  }
}
