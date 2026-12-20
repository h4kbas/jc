// release: 8
// RegexFull.java covers java.util.regex: capture groups, backreferences,
// lookaround, quantifier modes, named groups, embedded flags, split limits,
// quoting/replacements and Unicode property classes.
import java.util.Arrays;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class RegexFull {
  static String show(String[] parts) {
    return Arrays.toString(parts);
  }

  static String probeNoMatch(Matcher m, int op) {
    try {
      Object value;
      if (op == 0) value = m.group();
      else if (op == 1) value = m.group(1);
      else if (op == 2) value = m.start();
      else if (op == 3) value = m.end();
      else if (op == 4) value = m.start(1);
      else if (op == 5) value = m.end(1);
      else if (op == 6) value = m.group("g");
      else if (op == 7) value = m.start("g");
      else value = m.end("g");
      return String.valueOf(value);
    } catch (Exception e) {
      return e.getClass().getSimpleName() + ":" + e.getMessage();
    }
  }

  static String probeNoMatchThrowable(Matcher m) {
    try {
      return String.valueOf(m.group(1));
    } catch (Throwable e) {
      return e.getClass().getSimpleName() + ":" + e.getMessage();
    }
  }

  public static void main(String[] args) {
    Matcher m = Pattern.compile("(\\w+)-(\\d+)(?:-([a-z]+))?").matcher("item-42-ok");
    System.out.println("matches=" + m.matches() + " count=" + m.groupCount()
        + " g1=" + m.group(1) + " g2=" + m.group(2) + " g3=" + m.group(3)
        + " g0=" + m.group() + " span=" + m.start() + "," + m.end());
    for (int i = 1; i <= m.groupCount(); i++) {
      System.out.println("g" + i + "=" + m.group(i) + " @" + m.start(i) + ":" + m.end(i));
    }

    Matcher opt = Pattern.compile("(a)?(b)").matcher("b");
    System.out.println("optional=" + opt.matches() + " g1=" + opt.group(1)
        + " start1=" + opt.start(1) + " end1=" + opt.end(1)
        + " g2=" + opt.group(2) + " span2=" + opt.start(2) + ":" + opt.end(2));

    Matcher back = Pattern.compile("(\\w+)\\s+\\1").matcher("echo echo nope");
    System.out.println("backref=" + back.find() + " [" + back.group(1) + "] " + back.start() + ":" + back.end());
    Matcher namedBack = Pattern.compile("(?<word>[a-z]+)-(?<num>\\d+)-\\k<num>").matcher("abc-77-77");
    System.out.println("namedBack=" + namedBack.matches() + " w=" + namedBack.group("word")
        + " n=" + namedBack.group("num") + " nspan=" + namedBack.start("num") + ":" + namedBack.end("num"));

    Matcher la = Pattern.compile("(?=(a+))(a+)").matcher("aaaa");
    System.out.println("lookahead=" + la.matches() + " g1=" + la.group(1) + " g2=" + la.group(2));
    Matcher nla = Pattern.compile("a(?!b)").matcher("ac");
    System.out.println("negLookahead=" + nla.find() + " [" + nla.group() + "]");
    Matcher lb = Pattern.compile("(?<=(a)|(ba))$").matcher("aba");
    System.out.println("lookbehind=" + lb.find() + " g1=" + lb.group(1) + " g2=" + lb.group(2)
        + " at=" + lb.start());
    Matcher nlb = Pattern.compile("(?<!x)a").matcher("xa za");
    System.out.println("negLookbehind=" + nlb.find() + " [" + nlb.group() + "] at=" + nlb.start());

    System.out.println("reluctant=" + Pattern.compile("<(.+?)>").matcher("<a><b>").replaceAll("[$1]"));
    System.out.println("possessive=" + Pattern.compile("a*+a").matcher("aaa").matches()
        + " greedy=" + Pattern.compile("a*a").matcher("aaa").matches());
    System.out.println("lazyMatch=" + Pattern.compile("a+?").matcher("aaa").find()
        + " span=" + Pattern.compile("a+?").matcher("aaa").find());

    Pattern flagsPat = Pattern.compile("a(?i)b(?-i)c");
    System.out.println("embedded=" + flagsPat.matcher("aBc").matches()
        + " upper=" + flagsPat.matcher("aBC").matches()
        + " scoped=" + Pattern.compile("(?i:ab)c").matcher("ABc").matches()
        + " scopedNo=" + Pattern.compile("(?i:ab)c").matcher("ABC").matches());
    System.out.println("multiline=" + Pattern.compile("^b", Pattern.MULTILINE).matcher("a\nb").find()
        + " default=" + Pattern.compile("^b").matcher("a\nb").find()
        + " dotall=" + Pattern.compile("a.b", Pattern.DOTALL).matcher("a\nb").matches()
        + " comments=" + Pattern.compile("a b # comment\n c", Pattern.COMMENTS).matcher("abc").matches()
        + " dollarNL=" + Pattern.compile("a$").matcher("a\n").find());

    String csv = "boo:and:foo";
    System.out.println("pSplit=" + show(Pattern.compile("o").split(csv))
        + " p2=" + show(Pattern.compile("o").split(csv, 2))
        + " p-2=" + show(Pattern.compile("o").split(csv, -2)));
    System.out.println("sSplit=" + show(",a,,".split(",", 0))
        + " s-1=" + show(",a,,".split(",", -1))
        + " s2=" + show(",a,,".split(",", 2))
        + " zero=" + show("abc".split("", -1)));
    Matcher r = Pattern.compile("(\\d+)").matcher("a1 b22 c333");
    System.out.println("replace=" + r.replaceAll("<$1>") + " first=" + Pattern.compile("(\\d+)").matcher("a1 b22").replaceFirst("<$1>"));
    System.out.println("namedRepl=" + Pattern.compile("(?<n>\\d+)").matcher("a1b22").replaceAll("<${n}>"));
    System.out.println("literalRepl=" + "a1b22".replaceAll("\\d+", Matcher.quoteReplacement("$1\\")));
    System.out.println("quote=" + Pattern.matches(Pattern.quote("a.b[c]"), "a.b[c]")
        + " noQuote=" + Pattern.matches("a.b[c]", "a.b[c]")
        + " quotedText=" + Pattern.quote("a.b[c]"));

    Matcher reset = Pattern.compile("(\\w+)").matcher("one two");
    System.out.println("resetFind=" + reset.find() + " g=" + reset.group(1));
    reset.reset();
    System.out.println("afterReset=" + reset.find() + " g=" + reset.group(1));
    reset.reset("three four");
    System.out.println("afterResetSeq=" + reset.find() + " g=" + reset.group(1));
    System.out.println("pattern=" + reset.pattern().pattern() + " flags=" + reset.pattern().flags());

    System.out.println("flagI=" + Pattern.compile("(?i)a").flags()
        + " flagM=" + Pattern.compile("(?m)a").flags()
        + " flagRestored=" + Pattern.compile("a(?i)b(?-i)c").flags()
        + " flagScoped=" + Pattern.compile("(?i:a)").flags()
        + " flagCombined=" + Pattern.compile("(?i)(?m)a").flags()
        + " flagU=" + Pattern.compile("(?U)a").flags()
        + " flagClearU=" + Pattern.compile("(?-U)a", Pattern.UNICODE_CHARACTER_CLASS).flags());
    System.out.println("leadZero1=" + Pattern.compile("(a)").matcher("a").replaceAll("[$01]")
        + " leadZero2=" + Pattern.compile("(a)(b)").matcher("ab").replaceAll("[$02]")
        + " leadZero3=" + Pattern.compile("(a)(b)").matcher("ab").replaceAll("[$03]")
        + " leadZero0=" + Pattern.compile("(a)(b)").matcher("ab").replaceAll("[$00]")
        + " leadOverflow=" + Pattern.compile("(a)").matcher("a").replaceAll("[$10]"));

    Matcher no = Pattern.compile("(?<g>a)").matcher("b");
    System.out.println("noMatch=" + no.matches()
        + " group0=" + probeNoMatch(no, 0)
        + " group1=" + probeNoMatch(no, 1)
        + " start0=" + probeNoMatch(no, 2)
        + " end0=" + probeNoMatch(no, 3)
        + " start1=" + probeNoMatch(no, 4)
        + " end1=" + probeNoMatch(no, 5)
        + " groupN=" + probeNoMatch(no, 6)
        + " startN=" + probeNoMatch(no, 7)
        + " endN=" + probeNoMatch(no, 8)
        + " throwable=" + probeNoMatchThrowable(no));
    Matcher noFind = Pattern.compile("a").matcher("b");
    System.out.println("noFind=" + noFind.find()
        + " group0=" + probeNoMatch(noFind, 0)
        + " start0=" + probeNoMatch(noFind, 2)
        + " end0=" + probeNoMatch(noFind, 3));

    String uni = "\u03a9\u03b1\u00e9 42!";
    System.out.println("pL=" + Pattern.compile("\\p{L}+").matcher(uni).find()
        + " pLuCount=" + count(Pattern.compile("\\p{Lu}"), uni)
        + " pNdCount=" + count(Pattern.compile("\\p{Nd}"), uni)
        + " greek=" + Pattern.compile("\\p{IsGreek}+").matcher(uni).find()
        + " inGreek=" + Pattern.compile("\\p{InGreek}+").matcher(uni).find()
        + " punct=" + Pattern.compile("\\p{Punct}").matcher(uni).find()
        + " notDigit=" + Pattern.compile("\\P{Nd}+").matcher(uni).find());
    System.out.println("unicodeWord=" + Pattern.compile("\\w+", Pattern.UNICODE_CHARACTER_CLASS).matcher(uni).find()
        + " asciiWord=" + Pattern.compile("\\w+").matcher(uni).find()
        + " unicodeCi=" + Pattern.compile("(?iu)\u00e9").matcher("\u00c9").matches()
        + " asciiOnly=" + Pattern.compile("(?i)a").matcher("A").matches());
    System.out.println("bound=" + Pattern.compile("\\bcat\\b").matcher("a cat!").find()
        + " nonBound=" + Pattern.compile("\\Bcat\\B").matcher("scatter").find()
        + " anchors=" + Pattern.compile("\\Aab\\Z").matcher("ab\n").matches());
  }

  static int count(Pattern p, String s) {
    Matcher m = p.matcher(s);
    int n = 0;
    while (m.find()) n++;
    return n;
  }
}
