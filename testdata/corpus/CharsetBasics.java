import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.Charset;
import java.nio.charset.CharsetDecoder;
import java.nio.charset.CharsetEncoder;
import java.nio.charset.CoderResult;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.List;
import java.util.SortedMap;

// CharsetBasics.java covers the standard charset catalogue, conversion
// through String/Files/readers/writers, CharsetEncoder/Decoder and CharBuffer.
public class CharsetBasics {
  static String hex(byte[] b) {
    StringBuilder sb = new StringBuilder();
    for (byte x : b) sb.append(String.format("%02x", x & 255));
    return sb.toString();
  }

  public static void main(String[] args) throws Exception {
    String text = "A\u00e9\u20ac\u4e2d";
    String[] names = {"UTF-8", "UTF-16", "UTF-16BE", "UTF-16LE", "US-ASCII",
        "ISO-8859-1", "ISO-8859-2", "ISO-8859-5", "ISO-8859-7", "ISO-8859-8",
        "ISO-8859-15", "ISO-8859-16", "windows-1250", "windows-1251",
        "windows-1252", "windows-1255", "windows-1258", "GBK", "Big5", "Shift_JIS"};
    for (String name : names) {
      Charset cs = Charset.forName(name);
      byte[] bytes = text.getBytes(cs);
      String back = new String(bytes, cs);
      System.out.println(name + "=" + hex(bytes) + ":" + back
          + ":" + cs.aliases().contains("CP936") + ":" + cs.contains(cs));
    }

    Charset latin = Charset.forName("latin1");
    System.out.println("aliases=" + (latin == StandardCharsets.ISO_8859_1)
        + "," + Charset.forName("CP936").name()
        + "," + Charset.forName("sjis").name()
        + "," + Charset.isSupported("ISO-8859-16")
        + "," + Charset.isSupported("no-such"));
    Charset utf8 = StandardCharsets.UTF_8;
    ByteBuffer enc = utf8.encode("h\u00e9");
    byte[] encBytes = new byte[enc.remaining()];
    enc.get(encBytes);
    System.out.println("enc=" + hex(encBytes) + ":" + utf8.decode(ByteBuffer.wrap(encBytes)).toString());
    CharsetDecoder dec = utf8.newDecoder();
    CharBuffer cb = dec.decode(ByteBuffer.wrap(new byte[]{(byte) 0xc3, (byte) 0xa9, 65}));
    System.out.println("dec=" + cb.toString() + ":" + cb.length() + ":" + cb.charAt(1));

    CharsetEncoder asciiEnc = StandardCharsets.US_ASCII.newEncoder();
    System.out.println("actions=" + asciiEnc.malformedInputAction()
        + "," + asciiEnc.unmappableCharacterAction()
        + ",max=" + asciiEnc.maxBytesPerChar()
        + ",repl=" + hex(asciiEnc.replacement()));
    try {
      asciiEnc.encode(CharBuffer.wrap("\u00e9"));
      System.out.println("no-error");
    } catch (CharacterCodingException e) {
      System.out.println("default=" + e.getClass().getSimpleName());
    }
    CharsetEncoder replace = StandardCharsets.US_ASCII.newEncoder()
        .onUnmappableCharacter(CodingErrorAction.REPLACE)
        .replaceWith(new byte[]{'#'});
    ByteBuffer replaced = replace.encode(CharBuffer.wrap("a\u00e9"));
    byte[] replacedBytes = new byte[replaced.remaining()];
    replaced.get(replacedBytes);
    System.out.println("replace=" + hex(replacedBytes) + ":" + replacedBytes.length);
    CharsetDecoder ignore = StandardCharsets.UTF_8.newDecoder()
        .onMalformedInput(CodingErrorAction.IGNORE);
    System.out.println("ignore=" + ignore.decode(ByteBuffer.wrap(new byte[]{(byte) 0xc3, 65})).toString());
    System.out.println("badAscii=" + (int) new String(new byte[]{(byte) 0x80}, StandardCharsets.US_ASCII).charAt(0));

    CharBuffer buf = CharBuffer.allocate(4);
    buf.put('a').put('b').put('c');
    buf.flip();
    char[] out = new char[2];
    buf.get(out);
    System.out.println("cb=" + new String(out) + ":" + buf.remaining() + ":" + buf.get());
    System.out.println("coder=" + CoderResult.malformedForLength(2).isMalformed()
        + ":" + CoderResult.unmappableForLength(1).length());

    Path dir = Paths.get("charset-work");
    Files.createDirectories(dir);
    Charset win = Charset.forName("windows-1251");
    Path file = dir.resolve("text.txt");
    Files.write(file, text.getBytes(win));
    List<String> lines = Files.readAllLines(file, win);
    System.out.println("lines=" + lines.size() + ":" + lines.get(0));
    BufferedReader br = Files.newBufferedReader(file, win);
    System.out.println("reader=" + br.readLine());
    br.close();
    Path file2 = dir.resolve("utf16.txt");
    BufferedWriter bw = Files.newBufferedWriter(file2, StandardCharsets.UTF_16LE);
    bw.write("abc");
    bw.newLine();
    bw.write("\u00e9\u4e2d");
    bw.close();
    System.out.println("utf16=" + new String(Files.readAllBytes(file2), StandardCharsets.UTF_16LE).replace('\n', '|'));

    OutputStreamWriter ow = new OutputStreamWriter(new ByteArrayOutputStream(), win);
    ow.write(text);
    ow.close();
    ByteArrayOutputStream sink = new ByteArrayOutputStream();
    OutputStreamWriter ow2 = new OutputStreamWriter(sink, win);
    ow2.write(text);
    ow2.close();
    InputStreamReader ir = new InputStreamReader(new ByteArrayInputStream(sink.toByteArray()), win);
    BufferedReader br2 = new BufferedReader(ir);
    System.out.println("stream=" + br2.readLine());

    SortedMap<String, Charset> available = Charset.availableCharsets();
    System.out.println("available=" + available.containsKey("UTF-8")
        + ":" + available.containsKey("GBK")
        + ":" + available.containsKey("Shift_JIS")
        + ":" + available.containsKey("ISO-8859-16")
        + ":" + available.containsKey("windows-1258")
        + ":" + (available.get("UTF-8") == StandardCharsets.UTF_8));
    Files.delete(file);
    Files.delete(file2);
    Files.delete(dir);
  }
}
