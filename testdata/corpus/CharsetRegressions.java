import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.Reader;
import java.io.Writer;
import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.Charset;
import java.nio.charset.CharsetDecoder;
import java.nio.charset.CharsetEncoder;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;

// CharsetRegressions.java covers malformed UTF-8 grouping, range decoding,
// read-only/inherited CharBuffer behavior and encoder replacement validation.
public class CharsetRegressions {
  static String cps(String s) {
    StringBuilder sb = new StringBuilder();
    for (int i = 0; i < s.length(); i++) {
      if (i > 0) sb.append(',');
      sb.append(Integer.toHexString(s.charAt(i)));
    }
    return sb.toString();
  }

  static byte[] bytes(int... xs) {
    byte[] b = new byte[xs.length];
    for (int i = 0; i < xs.length; i++) b[i] = (byte) xs[i];
    return b;
  }

  static String hex(byte[] b) {
    StringBuilder sb = new StringBuilder();
    for (byte x : b) sb.append(String.format("%02x", x & 255));
    return sb.toString();
  }

  public static void main(String[] args) throws Exception {
    byte[] utf8 = "abcd\u00e9".getBytes(StandardCharsets.UTF_8);
    String range = new String(utf8, 1, 4, StandardCharsets.UTF_8);
    System.out.println("range=" + cps(range));

    System.out.println("mal1=" + cps(new String(bytes(0xed, 0xa0, 0x80), StandardCharsets.UTF_8)));
    System.out.println("mal2=" + cps(new String(bytes(0xe2, 0x82), StandardCharsets.UTF_8)));
    System.out.println("mal3=" + cps(new String(bytes(0xf0, 0x9f, 0x98), StandardCharsets.UTF_8)));
    System.out.println("mal4=" + cps(new String(bytes(0xe0, 0x80, 0x80), StandardCharsets.UTF_8)));

    CharsetDecoder dec = StandardCharsets.UTF_8.newDecoder()
        .onMalformedInput(CodingErrorAction.REPLACE);
    System.out.println("dec1=" + cps(dec.decode(ByteBuffer.wrap(bytes(0xed, 0xa0, 0x80))).toString()));
    System.out.println("dec2=" + cps(dec.decode(ByteBuffer.wrap(bytes(0xe2, 0x82))).toString()));

    byte[] u16 = bytes(0x00, 0xd8, 0x41, 0x00);
    System.out.println("u16=" + cps(new String(u16, StandardCharsets.UTF_16LE)));
    CharsetDecoder u16dec = StandardCharsets.UTF_16LE.newDecoder()
        .onMalformedInput(CodingErrorAction.REPLACE);
    System.out.println("u16dec=" + cps(u16dec.decode(ByteBuffer.wrap(u16)).toString()));

    Reader ir = new InputStreamReader(new ByteArrayInputStream(bytes(0xed, 0xa0, 0x80)),
        StandardCharsets.UTF_8);
    StringBuilder irOut = new StringBuilder();
    int ch;
    while ((ch = ir.read()) >= 0) irOut.append((char) ch);
    System.out.println("readerMal=" + cps(irOut.toString()));

    ByteArrayOutputStream u16out = new ByteArrayOutputStream();
    Writer uw = new OutputStreamWriter(u16out, StandardCharsets.UTF_16);
    uw.write("A");
    uw.close();
    System.out.println("writerU16=" + hex(u16out.toByteArray()));

    CharBuffer chain = CharBuffer.wrap("abcdef");
    chain.position(1).limit(4);
    System.out.println("chain=" + chain.toString());
    try {
      CharBuffer.wrap("abcdef").put('x');
      System.out.println("ro=no");
    } catch (RuntimeException e) {
      System.out.println("ro=" + e.getClass().getName());
    }
    try {
      CharBuffer.wrap("abcdef").array();
      System.out.println("roarr=no");
    } catch (RuntimeException e) {
      System.out.println("roarr=" + e.getClass().getName());
    }

    CharsetEncoder ascii = StandardCharsets.US_ASCII.newEncoder();
    try {
      ascii.replaceWith(new byte[]{'#', '!'});
      System.out.println("long=no");
    } catch (IllegalArgumentException e) {
      System.out.println("long=" + e.getMessage());
    }
    try {
      ascii.replaceWith(new byte[]{(byte) 0x80});
      System.out.println("illegal=no");
    } catch (IllegalArgumentException e) {
      System.out.println("illegal=" + e.getMessage());
    }
    System.out.println("legalAscii=" + ascii.isLegalReplacement(new byte[]{(byte) 0x80})
        + ":" + ascii.isLegalReplacement(new byte[]{'#'}));
    CharsetEncoder utf = StandardCharsets.UTF_8.newEncoder();
    utf.replaceWith(new byte[]{(byte) 0xc3, (byte) 0xa9});
    try {
      utf.replaceWith(new byte[]{(byte) 0xc3});
      System.out.println("utf8illegal=no");
    } catch (IllegalArgumentException e) {
      System.out.println("utf8illegal=" + e.getMessage());
    }

    try {
      Charset.isSupported(null);
      System.out.println("nullSup=no");
    } catch (Throwable e) {
      System.out.println("nullSup=" + e.getClass().getName());
    }
    try {
      Charset.forName(null);
      System.out.println("nullFor=no");
    } catch (Throwable e) {
      System.out.println("nullFor=" + e.getClass().getName());
    }
    System.out.println("ms932=" + Charset.forName("MS932").name()
        + ":" + Charset.isSupported("MS932"));
  }
}
