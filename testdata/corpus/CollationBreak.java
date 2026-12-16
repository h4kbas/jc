import java.text.*;
import java.util.*;

// CollationBreak.java covers Collator/CollationKey/RuleBasedCollator and
// BreakIterator word/line/sentence/character segmentation.
public class CollationBreak {
    static int sign(int v) { return v < 0 ? -1 : (v > 0 ? 1 : 0); }
    static String bounds(BreakIterator bi, String text) {
        bi.setText(text);
        StringBuilder sb = new StringBuilder();
        int p;
        while ((p = bi.next()) != BreakIterator.DONE) {
            if (sb.length() > 0) sb.append(',');
            sb.append(p);
        }
        return sb.toString();
    }
    public static void main(String[] args) throws Exception {
        Collator c = Collator.getInstance(Locale.US);
        System.out.println("decomp=" + c.getDecomposition());
        System.out.println("ascii=" + c.compare("apple", "Apple") + "|" + c.compare("a", "b") + "|"
                + c.compare("b", "a") + "|" + c.compare("a", "A") + "|" + c.compare("A", "a"));
        System.out.println("accent=" + sign(c.compare("cafe", "caf\u00e9")) + "|"
                + sign(c.compare("caf\u00e9", "cafe")) + "|" + sign(c.compare("\u00e4", "a")) + "|"
                + sign(c.compare("\u00e4", "b")) + "|" + sign(c.compare("\u00df", "ss")));
        Collator p = (Collator) c.clone();
        p.setStrength(Collator.PRIMARY);
        Collator s = (Collator) c.clone();
        s.setStrength(Collator.SECONDARY);
        System.out.println("strength=" + p.compare("a", "A") + "|" + p.compare("cafe", "caf\u00e9")
                + "|" + s.compare("a", "A") + "|" + sign(s.compare("cafe", "caf\u00e9")));
        Collator fr = Collator.getInstance(Locale.FRANCE);
        System.out.println("fr=" + sign(fr.compare("cote", "cot\u00e9")) + "|"
                + sign(fr.compare("cot\u00e9", "c\u00f4te")));
        Collator sv = Collator.getInstance(new Locale("sv", "SE"));
        System.out.println("sv=" + sign(sv.compare("\u00e4", "z")) + "|" + sign(sv.compare("\u00e5", "\u00e4")));
        CollationKey k1 = c.getCollationKey("apple");
        CollationKey k2 = c.getCollationKey("banana");
        System.out.println("key=" + (k1.compareTo(k2) < 0) + "|" + k2.getSourceString() + "|"
                + (k1.toByteArray().length > 0));
        RuleBasedCollator rb = new RuleBasedCollator("< c < b < a");
        System.out.println("rbdecomp=" + rb.getDecomposition());
        System.out.println("rules=" + rb.getRules() + "|" + sign(rb.compare("c", "a"))
                + "|" + (rb.getCollationKey("c").compareTo(rb.getCollationKey("b")) < 0));

        BreakIterator words = BreakIterator.getWordInstance(Locale.US);
        System.out.println("words=" + bounds(words, "Hello, world! This is a test."));
        System.out.println("words2=" + bounds(words, "  a-b c_d 12.5 "));
        BreakIterator lines = BreakIterator.getLineInstance(Locale.US);
        System.out.println("lines=" + bounds(lines, "Hello, world! This is a test."));
        System.out.println("line2=" + bounds(lines, "line one\nline two"));
        BreakIterator sents = BreakIterator.getSentenceInstance(Locale.US);
        System.out.println("sents=" + bounds(sents, "Hello. World! Dr. Smith went home? Yes."));
        BreakIterator chars = BreakIterator.getCharacterInstance(Locale.US);
        System.out.println("chars=" + bounds(chars, "a\u00e9\ud83d\ude00b"));
        words.setText("one two");
        System.out.println("nav=" + words.first() + "|" + words.next() + "|" + words.next() + "|"
                + words.previous() + "|" + words.last() + "|" + words.isBoundary(3) + "|"
                + words.following(0) + "|" + words.preceding(7));
    }
}
