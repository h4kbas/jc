// release: 21
// UnicodeApis.java covers java.lang.Character, String Unicode/case/locale
// methods, code point APIs, java.text.Normalizer and regex Unicode categories.
import java.text.Normalizer;
import java.util.Arrays;
import java.util.Comparator;
import java.util.Locale;
import java.util.regex.Pattern;

public class UnicodeApis {
  static String esc(String s) {
    StringBuilder b = new StringBuilder();
    for (int i = 0; i < s.length(); i++) {
      int c = s.charAt(i);
      if (c >= 32 && c < 127) b.append((char) c);
      else b.append("\\u").append(String.format("%04X", c));
    }
    return b.toString();
  }

  static String cps(String s) {
    int[] a = s.codePoints().toArray();
    return Arrays.toString(a);
  }

  static String charInfo(int cp) {
    return String.format("U+%04X type=%d dir=%d def=%b digit=%d num=%d alpha=%b lower=%b upper=%b title=%b ws=%b sp=%b ideo=%b idStart=%b idPart=%b mir=%b emoji=%b",
        cp, Character.getType(cp), Character.getDirectionality(cp), Character.isDefined(cp),
        Character.digit(cp, 36), Character.getNumericValue(cp), Character.isAlphabetic(cp),
        Character.isLowerCase(cp), Character.isUpperCase(cp), Character.isTitleCase(cp),
        Character.isWhitespace(cp), Character.isSpaceChar(cp), Character.isIdeographic(cp),
        Character.isJavaIdentifierStart(cp), Character.isJavaIdentifierPart(cp),
        Character.isMirrored(cp), Character.isEmoji(cp));
  }

  static int count(String pat, String s, int flags) {
    var m = Pattern.compile(pat, flags).matcher(s);
    int n = 0;
    while (m.find()) n++;
    return n;
  }

  public static void main(String[] args) {
    System.out.println("types=" + Character.getType('A') + "," + Character.getType('a') + ","
        + Character.getType('1') + "," + Character.getType(' ') + "," + Character.getType('\u0301')
        + "," + Character.getType('\u4E2D') + "," + Character.getType('\uD800')
        + " consts=" + Character.UPPERCASE_LETTER + "," + Character.LOWERCASE_LETTER + ","
        + Character.DECIMAL_DIGIT_NUMBER + "," + Character.SPACE_SEPARATOR + ","
        + Character.MIN_RADIX + "," + Character.MAX_RADIX + "," + (int) Character.MAX_VALUE);
    int[] probes = {'A', 'a', '1', ' ', '\t', 0xA0, 0xDF, 0x130, 0x131, 0x3A3, 0x3C2,
        0x4E2D, 0x2163, 0x00BD, 0x0301, 0x1F600, 0x10400, 0x10428, 0xD800};
    for (int cp : probes) System.out.println(charInfo(cp));
    System.out.println("digit=" + Character.digit('A', 16) + "," + Character.digit('\uFF11', 10)
        + "," + Character.digit('2', 2) + " for=" + Character.forDigit(10, 16)
        + "," + Character.forDigit(35, 36) + "," + (int) Character.forDigit(40, 36));
    System.out.println("deprecatedChar=" + Character.isSpace(' ') + ","
        + Character.isSpace('\t') + "," + Character.isSpace('\n') + ","
        + Character.isSpace('\u000B') + "," + Character.isSpace('\f') + ","
        + Character.isSpace('\r') + "," + Character.isSpace('\u001C') + ","
        + Character.isSpace('\u00A0') + "," + Character.isSpace('\u2000') + ","
        + Character.isJavaLetter('$') + "," + Character.isJavaLetter('_') + ","
        + Character.isJavaLetter('A') + "," + Character.isJavaLetter('0') + ","
        + Character.isJavaLetter('\u00A2') + "," + Character.isJavaLetter('\u0300') + ","
        + Character.isJavaLetterOrDigit('$') + "," + Character.isJavaLetterOrDigit('0') + ","
        + Character.isJavaLetterOrDigit('\u0300') + "," + Character.isJavaLetterOrDigit('\u200C') + ","
        + Character.isJavaLetterOrDigit(' '));
    System.out.println("charCase=" + Integer.toHexString(Character.toUpperCase('a'))
        + "," + Integer.toHexString(Character.toLowerCase('\u03A3'))
        + "," + Integer.toHexString(Character.toUpperCase(0x10428))
        + "," + Integer.toHexString(Character.toTitleCase(0x01C6))
        + "," + Integer.toHexString(Character.toUpperCase(0xDF))
        + " rev=" + Integer.toHexString(Character.reverseBytes('\u1234'))
        + " str=" + cps(Character.toString(0x1F600)) + " hash=" + Character.hashCode('\u1234'));
    System.out.println("cp=" + Character.isValidCodePoint(0x10FFFF) + ","
        + Character.isValidCodePoint(0x110000) + "," + Character.isBmpCodePoint(0xFFFF)
        + "," + Character.isBmpCodePoint(0x10000) + "," + Character.isSupplementaryCodePoint(0x10000)
        + "," + Character.isHighSurrogate('\uD83D') + "," + Character.isLowSurrogate('\uDE00')
        + "," + Character.isSurrogate('\uD800') + "," + Character.isSurrogatePair('\uD83D', '\uDE00')
        + "," + Integer.toHexString(Character.toCodePoint('\uD83D', '\uDE00'))
        + "," + Character.charCount(0x1F600) + "," + Integer.toHexString(Character.highSurrogate(0x1F600))
        + "," + Integer.toHexString(Character.lowSurrogate(0x1F600)));
    char[] chars = Character.toChars(0x1F600);
    char[] dst2 = new char[4];
    int wrote = Character.toChars(0x10428, dst2, 1);
    System.out.println("toChars=" + chars.length + "," + Integer.toHexString(chars[0]) + ","
        + Integer.toHexString(chars[1]) + "," + wrote + "," + Integer.toHexString(dst2[1])
        + "," + Integer.toHexString(dst2[2]));

    String s = "A\u00df\u0130\u0131\u03a3\u03c2\uD83D\uDE00z";
    char[] arr = s.toCharArray();
    System.out.println("strCp=" + cps(s) + " len=" + s.length() + " cpCount="
        + s.codePointCount(0, s.length()) + " at=" + s.codePointAt(1) + "," + s.codePointAt(8)
        + " before=" + s.codePointBefore(s.length()) + "," + s.codePointBefore(9)
        + " off=" + s.offsetByCodePoints(0, 3) + "," + s.offsetByCodePoints(s.length(), -2));
    System.out.println("charCp=" + Character.codePointAt(arr, 0) + ","
        + Character.codePointAt(arr, 8, arr.length) + "," + Character.codePointBefore(arr, arr.length)
        + "," + Character.codePointCount(arr, 0, arr.length) + ","
        + Character.offsetByCodePoints(arr, 0, arr.length, 0, 4));
    String fromCp = new String(new int[] {'A', 0x1F600, 0x10428}, 0, 3);
    System.out.println("fromCp=" + cps(fromCp) + " eq="
        + new String(new int[] {0x10428}, 0, 1).equals("\uD801\uDC28"));
    char[] got = new char[5];
    "hello".getChars(1, 4, got, 1);
    System.out.println("getChars=" + new String(got) + " content="
        + "abc".contentEquals(new StringBuilder("abc")) + ","
        + "abc".contentEquals(new StringBuffer("abd")));
    System.out.println("index=" + s.indexOf(0x1F600) + "," + s.indexOf(0x1F600, 0) + ","
        + s.lastIndexOf(0x1F600) + "," + s.lastIndexOf(0x1F600, 20) + ","
        + s.indexOf(0x10FFFF) + "," + "ababa".lastIndexOf("ba", 2));
    System.out.println("region=" + "Hello World".regionMatches(6, "world", 0, 5) + ","
        + "Hello World".regionMatches(true, 6, "WORLD", 0, 5) + ","
        + "Hello".regionMatches(3, "lo", 0, 5));
    System.out.println("ignore=" + "Stra\u00dfe".equalsIgnoreCase("STRASSE") + ","
        + "\u03a3".equalsIgnoreCase("\u03c2") + ","
        + "\uD801\uDC00".equalsIgnoreCase("\uD801\uDC28") + ","
        + "\u03a3".compareToIgnoreCase("\u03c3") + "," + "abc".compareToIgnoreCase("ABD"));

    System.out.println("upper=" + esc(s.toUpperCase(Locale.ROOT)));
    System.out.println("lower=" + esc(s.toLowerCase(Locale.ROOT)));
    System.out.println("trUp=" + esc("\u0130I\u0131i".toUpperCase(new Locale("tr", "TR"))));
    System.out.println("trLow=" + esc("\u0130I\u0131i".toLowerCase(new Locale("tr", "TR"))));
    System.out.println("ltLow=" + esc("\u00CCI\u0307\u012E\u0301".toLowerCase(new Locale("lt", "LT"))));
    System.out.println("sigma=" + esc("\u039F\u03A3 \u039F\u03A3\u0391 \u03A3\u03A3".toLowerCase(Locale.ROOT)));
    Comparator<String> ci = String.CASE_INSENSITIVE_ORDER;
    System.out.println("ciOrder=" + ci.compare("a", "B") + "," + ci.compare("abc", "ABC") + ","
        + (ci.compare("b", "A") > 0));
    System.out.println("strip=" + esc("\u00a0 x \u00a0".strip()) + ","
        + esc("\u00a0 x".stripLeading()) + "," + esc("x \u00a0".stripTrailing())
        + "," + "\u00a0".isBlank() + "," + "\u2003\t".isBlank());
    System.out.println("replace=" + "abc".replace(new StringBuilder("b"), new StringBuilder("XY"))
        + " contains=" + "abc".contains(new StringBuilder("bc")));

    String[] forms = {"\u00C9", "e\u0301", "\u212B", "\u1E9B\u0323", "\uAC00", "\u1100\u1161",
        "o\u0308\u0323", "o\u0323\u0308", "\u00BD", "\u3300", "\uFB03"};
    for (String x : forms) {
      System.out.println("norm=" + esc(x) + " nfc=" + esc(Normalizer.normalize(x, Normalizer.Form.NFC))
          + " nfd=" + esc(Normalizer.normalize(x, Normalizer.Form.NFD))
          + " nfkc=" + esc(Normalizer.normalize(x, Normalizer.Form.NFKC))
          + " nfkd=" + esc(Normalizer.normalize(x, Normalizer.Form.NFKD))
          + " isNfc=" + Normalizer.isNormalized(x, Normalizer.Form.NFC)
          + " isNfd=" + Normalizer.isNormalized(x, Normalizer.Form.NFD));
    }
    System.out.println("forms=" + Arrays.toString(Normalizer.Form.values()) + ","
        + Normalizer.Form.valueOf("NFKC").ordinal() + "," + Normalizer.Form.NFC.name() + ","
        + Normalizer.Form.NFD.toString());
    System.out.println("normSeq=" + esc(Normalizer.normalize(new StringBuilder("e\u0301"),
        Normalizer.Form.NFC)));

    String corpus = "Aa1_ \t\u00a0\u00e9\u00df\u0130\u03a9\u03c2\u0416\u05d0\u0627\u0905\u4e2d"
        + "\u3042\u30a2\uac00\u2163\u00bd\u2460\u0301\u200d\u2028\u3000\ud801\udc00\ud83d\ude00\uff11";
    String[] pats = {"\\p{L}", "\\p{Lu}", "\\p{Ll}", "\\p{Lt}", "\\p{Lm}", "\\p{Lo}",
        "\\p{M}", "\\p{Mn}", "\\p{Mc}", "\\p{Me}", "\\p{N}", "\\p{Nd}", "\\p{Nl}", "\\p{No}",
        "\\p{P}", "\\p{Pc}", "\\p{Pd}", "\\p{Po}", "\\p{S}", "\\p{Sm}", "\\p{Sc}", "\\p{Sk}",
        "\\p{So}", "\\p{Z}", "\\p{Zs}", "\\p{Zl}", "\\p{Zp}", "\\p{C}", "\\p{Cc}", "\\p{Cf}",
        "\\p{IsLatin}", "\\p{IsGreek}", "\\p{IsCyrillic}", "\\p{IsHan}", "\\p{IsHiragana}",
        "\\p{IsKatakana}", "\\p{IsHangul}", "\\p{IsAlphabetic}", "\\p{IsIdeographic}",
        "\\p{IsWhite_Space}", "\\p{InBasicLatin}", "\\p{InGreekAndCoptic}",
        "\\p{InCJKUnifiedIdeographs}", "\\P{L}", "\\P{Nd}", "[\\p{L}\\p{Nd}]+", "[^\\p{L}]",
        "[\\p{L}&&[^A-Za-z]]", "\\w+", "\\d+", "\\s+"};
    StringBuilder counts = new StringBuilder();
    for (String p : pats) {
      if (counts.length() > 0) counts.append(';');
      counts.append(p).append('=').append(count(p, corpus, 0));
    }
    System.out.println("regex=" + counts);
    int ucc = Pattern.UNICODE_CHARACTER_CLASS;
    System.out.println("regexFlags=" + count("\\w+", corpus, ucc) + ","
        + count("\\w+", corpus, Pattern.CASE_INSENSITIVE | Pattern.UNICODE_CASE) + ","
        + Pattern.compile("\u00e9", Pattern.CASE_INSENSITIVE | Pattern.UNICODE_CASE).matcher("\u00c9").matches()
        + "," + Pattern.compile("k", Pattern.CASE_INSENSITIVE | Pattern.UNICODE_CASE).matcher("\u212A").matches()
        + "," + Pattern.compile("i", Pattern.CASE_INSENSITIVE | Pattern.UNICODE_CASE).matcher("\u0131").matches()
        + "," + Pattern.compile("\uD83D\uDE00+").matcher("\uD83D\uDE00\uD83D\uDE00").matches()
        + "," + Pattern.compile("[\uD83D\uDE00]").matcher("\uD83D\uDE00").matches()
        + "," + Pattern.compile("\\p{So}").matcher("\uD83D\uDE00").matches()
        + "," + Pattern.compile("[^a]", Pattern.CASE_INSENSITIVE).matcher("A").matches());

    String[] errors = new String[5];
    try { "x".codePointAt(2); } catch (Exception e) { errors[0] = e.getClass().getSimpleName(); }
    try { "x".codePointBefore(0); } catch (Exception e) { errors[1] = e.getClass().getSimpleName(); }
    try { new String(new int[] {-1}, 0, 1); } catch (Exception e) { errors[2] = e.getClass().getSimpleName(); }
    try { Character.toChars(0x110000); } catch (Exception e) { errors[3] = e.getClass().getSimpleName(); }
    try { Normalizer.normalize("x", null); } catch (Exception e) { errors[4] = e.getClass().getSimpleName(); }
    System.out.println("errors=" + Arrays.toString(errors));
  }
}
