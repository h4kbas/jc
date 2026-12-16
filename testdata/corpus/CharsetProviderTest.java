import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.Charset;
import java.nio.charset.CharsetDecoder;
import java.nio.charset.CharsetEncoder;
import java.nio.charset.CoderResult;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.nio.charset.spi.CharsetProvider;
import java.util.Collections;
import java.util.Iterator;

// CharsetProviderTest.java covers a service-provided charset whose encoder and
// decoder transform bytes with a simple XOR loop.
public class CharsetProviderTest {
  public static class XorProvider extends CharsetProvider {
    private final Charset cs = new XorCharset();

    public Iterator<Charset> charsets() {
      return Collections.singletonList(cs).iterator();
    }

    public Charset charsetForName(String name) {
      if (name.equalsIgnoreCase("X-XOR") || name.equalsIgnoreCase("x-or")) return cs;
      return null;
    }
  }

  public static class XorCharset extends Charset {
    XorCharset() {
      super("X-XOR", new String[]{"x-or", "XOR"});
    }

    public boolean contains(Charset cs) {
      return cs == this;
    }

    public CharsetEncoder newEncoder() {
      return new CharsetEncoder(this, 1.0f, 1.0f) {
        protected CoderResult encodeLoop(CharBuffer in, ByteBuffer out) {
          while (in.hasRemaining()) {
            if (!out.hasRemaining()) return CoderResult.OVERFLOW;
            char c = in.get();
            if (c > 127) {
              in.position(in.position() - 1);
              return CoderResult.unmappableForLength(1);
            }
            out.put((byte) (c ^ 0x55));
          }
          return CoderResult.UNDERFLOW;
        }
      };
    }

    public CharsetDecoder newDecoder() {
      return new CharsetDecoder(this, 1.0f, 1.0f) {
        protected CoderResult decodeLoop(ByteBuffer in, CharBuffer out) {
          while (in.hasRemaining()) {
            if (!out.hasRemaining()) return CoderResult.OVERFLOW;
            int b = in.get() & 255;
            out.put((char) (b ^ 0x55));
          }
          return CoderResult.UNDERFLOW;
        }
      };
    }
  }

  public static void main(String[] args) throws Exception {
    Charset cs = Charset.forName("x-xor");
    boolean found = false;
    for (CharsetProvider provider : java.util.ServiceLoader.load(CharsetProvider.class)) {
      if (provider.getClass().getName().indexOf("XorProvider") >= 0) {
        found = true;
        Iterator<Charset> it = provider.charsets();
        System.out.println("provider=" + provider.charsetForName("X-XOR").name()
            + ":" + it.next().name());
      }
    }
    byte[] bytes = "hello".getBytes(cs);
    StringBuilder sb = new StringBuilder();
    for (byte b : bytes) sb.append(String.format("%02x", b & 255));
    System.out.println("charset=" + cs.name()
        + ":alias=" + cs.aliases().contains("XOR")
        + ":supported=" + Charset.isSupported("x-or")
        + ":available=" + Charset.availableCharsets().containsKey("X-XOR")
        + ":provider=" + found);
    System.out.println("round=" + sb + ":" + new String(bytes, cs));
    ByteBuffer bb = cs.encode(CharBuffer.wrap("abc"));
    System.out.println("conv=" + cs.decode(bb).toString());
    CharsetEncoder enc = cs.newEncoder();
    try {
      enc.encode(CharBuffer.wrap("\u00e9"));
      System.out.println("no-error");
    } catch (Exception e) {
      System.out.println("error=" + e.getClass().getSimpleName());
    }
    CharsetDecoder dec = cs.newDecoder().onMalformedInput(CodingErrorAction.REPORT);
    System.out.println("bytes=" + new String(new byte[]{0x30, 0x31}, StandardCharsets.US_ASCII)
        + ":" + cs.decode(ByteBuffer.wrap(new byte[]{0x30, 0x31})).toString());
    System.out.println("dec=" + dec.decode(ByteBuffer.wrap(new byte[]{0x30, 0x31})).toString());
  }
}
