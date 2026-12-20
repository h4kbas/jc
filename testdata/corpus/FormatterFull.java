import java.io.BufferedReader;
import java.io.FileReader;
import java.math.BigDecimal;
import java.math.BigInteger;
import java.text.DecimalFormatSymbols;
import java.text.NumberFormat;
import java.util.Calendar;
import java.util.Date;
import java.util.Formatter;
import java.util.Formattable;
import java.util.FormattableFlags;
import java.util.Locale;
import java.util.TimeZone;

// FormatterFull.java covers the complete java.util.Formatter and
// String.format/printf surface: all conversion categories, argument indexes,
// flags/width/precision, %t date/time suffixes, BigInteger/BigDecimal,
// Formattable callbacks, exceptions, file destinations and locale data.
public class FormatterFull {
    static String esc(String s) {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (c >= 32 && c < 127) b.append(c);
            else b.append(String.format("\\u%04x", (int) c));
        }
        return b.toString();
    }

    static void err(String label, Runnable r) {
        try {
            r.run();
            System.out.println(label + "=none");
        } catch (RuntimeException e) {
            System.out.println(label + "=" + e.getClass().getSimpleName());
        }
    }

    static void errmsg(String label, Runnable r) {
        try {
            r.run();
            System.out.println(label + "=none");
        } catch (RuntimeException e) {
            System.out.println(label + "=" + e.getClass().getSimpleName() + ":" + e.getMessage());
        }
    }

    static class Sink implements Appendable {
        final StringBuilder sb = new StringBuilder();
        public Appendable append(CharSequence csq) {
            sb.append(csq == null ? "null" : csq);
            return this;
        }
        public Appendable append(CharSequence csq, int start, int end) {
            sb.append(csq, start, end);
            return this;
        }
        public Appendable append(char c) {
            sb.append(c);
            return this;
        }
        public String toString() { return sb.toString(); }
    }

    static class Item implements Formattable {
        final String value;
        Item(String value) { this.value = value; }
        public void formatTo(Formatter f, int flags, int width, int precision) {
            String s = value;
            if ((flags & FormattableFlags.UPPERCASE) != 0) s = s.toUpperCase();
            if ((flags & FormattableFlags.ALTERNATE) != 0) s = "[" + s + "]";
            if (precision >= 0 && precision < s.length()) s = s.substring(0, precision);
            StringBuilder pad = new StringBuilder();
            for (int i = s.length(); i < width; i++) pad.append('.');
            if ((flags & FormattableFlags.LEFT_JUSTIFY) != 0)
                f.format("%s%s", s, pad);
            else
                f.format("%s%s", pad, s);
        }
    }

    public static void main(String[] args) throws Exception {
        Locale.setDefault(Locale.US);
        TimeZone.setDefault(TimeZone.getTimeZone("UTC"));
        long millis = 1700000000123L; // Tue 2023-11-14 22:13:20.123 UTC

        System.out.println("flagsconst=" + FormattableFlags.LEFT_JUSTIFY + ","
                + FormattableFlags.UPPERCASE + "," + FormattableFlags.ALTERNATE);
        System.out.println("general=" + String.format("%b %B %h %H %s %S %c %C %% %n",
                true, null, "abc", 255, "hi", "hi", 'A', 'a'));
        System.out.println("bools=" + String.format("%b|%b|%b|%b|%.2b|%6b|%-6b",
                false, null, Boolean.TRUE, new Object(), true, false, true));
        System.out.println("hash=" + String.format("%h|%H|%h|%7h|%.2h", null, 255, 255, 255, 255));
        System.out.println("str=" + String.format("%s|%S|%.3s|%5.3s|%-5.3s|%6s|%05s",
                null, "aBc", "abcdef", "abcdef", "abcdef", "x", "x"));
        System.out.println("char=" + String.format("%c|%C|%5c|%-5c|%c|%c",
                'x', 'y', 'z', 'w', (int) 'A', 0x1F600));
        System.out.println("charCps=" + esc(String.format("%c|%C", 0x1F600, 0x1F600)));

        System.out.println("ints=" + String.format("%d|%i|%,d|%+d|% d|%(d|%06d|%-6d|%+06d|%(06d",
                42, 42, 1234567, 5, 5, -5, -42, 42, 42, -42));
        System.out.println("ints2=" + String.format("%x|%X|%#x|%#X|%o|%#o|%08x|%#08x|%#08o|%-8x",
                255, 255, 255, 255, 8, 8, 42, 42, 8, 42));
        System.out.println("negints=" + String.format("%x|%x|%x|%x|%o|%o",
                (byte) -1, (short) -1, -1, -1L, (byte) -1, -1));
        System.out.println("bigint=" + String.format("%d|%,d|%+d|%x|%X|%o|%#x|%08x|%#x",
                new BigInteger("123456789012345678901234567890"),
                new BigInteger("123456789012345678901234567890"),
                new BigInteger("-123456789012345678901234567890"),
                new BigInteger("255"), new BigInteger("-255"), new BigInteger("8"),
                new BigInteger("255"), new BigInteger("255"), new BigInteger("0")));
        System.out.println("bigintneg=" + String.format("%#x|%#X|%#o",
                new BigInteger("-255"), new BigInteger("-255"), new BigInteger("-8")));

        System.out.println("floats=" + String.format("%f|%.2f|%.0f|%e|%E|%g|%G|%a|%A",
                1.5, 1.2345, 2.5, 1234.5, 0.00123, 1234567.89, 0.00001234, 1.5, 1.5));
        System.out.println("float2=" + String.format("%f|%f|%f|%f|%.10f|%f",
                Double.NaN, Double.POSITIVE_INFINITY, Double.NEGATIVE_INFINITY,
                -0.0, 1.0e-10, 1.0e30));
        System.out.println("floatflags=" + String.format("%+f|% f|%(f|%08.2f|%-8.2f|%,.2f|%#.0f|%#.0e|%.3g|%.1g",
                1.5, 1.5, -1.5, 1.5, 1.5, 1234567.89, 2.0, 2.0, 12345.0, 123.0));
        System.out.println("floatneg=" + String.format("%g|%g|%g|%.2f|%.2f|%.2e",
                -0.0, -123.0, -1e-5, 1.005, 2.675, 1.005));
        System.out.println("hexfloat=" + String.format("%a|%a|%a|%.1a|%.4a|%.15a|%08.2a|%+a|%#a",
                2.0, 0.5, 1.0 / 3, 1.2345, 1.5, 1.0 / 3, 1.5, 1.5, 1.5));
        System.out.println("hexzero=" + String.format("%.4a|%.0a|%.1a|%a|%08.4a|%.4A|%.4a|%.4a|%.4a",
                0.0, 0.0, 0.0, 0.0, 0.0, -0.0, -0.0, 0.0f, -0.0f));
        System.out.println("hex513=" + String.format("%.513a", 1.0));
        System.out.println("bigdec=" + String.format("%f|%e|%g|%+f|%,.2f|%08.2f|%(f|%.2f|%.3g|%.0f",
                new BigDecimal("12345678901234567890.12345"),
                new BigDecimal("12345.6789"),
                new BigDecimal("123456789.12345"),
                new BigDecimal("1.5"),
                new BigDecimal("1234567.891"),
                new BigDecimal("-1.5"),
                new BigDecimal("-1234.5"),
                new BigDecimal("1.005"),
                new BigDecimal("123456.789"),
                new BigDecimal("-2.5")));
        System.out.println("bigdec2=" + String.format("%f|%f|%f|%e|%g|%g",
                new BigDecimal("0"), new BigDecimal("-0.00"), new BigDecimal("1E+3"),
                new BigDecimal("0.0012300"), new BigDecimal("0.00012300"),
                new BigDecimal("0.000012345")));

        System.out.println("index=" + String.format("%2$s %1$s %2$s %<S", "a", "b"));
        System.out.println("mix=" + String.format("%s %1$s %s", "a", "b", "c"));
        System.out.println("rel=" + String.format("%s %<s %<S", "a"));
        err("relnone", new Runnable() {
            public void run() { String.format("%<s", "a"); }
        });
        err("relnoneExplicit", new Runnable() {
            public void run() { String.format("%1$<s", "a"); }
        });
        System.out.println("pctnl=" + String.format("[%5%][%-5%][%%]"));
        err("unknown", new Runnable() {
            public void run() { String.format("%q", 1); }
        });
        err("missingarg", new Runnable() {
            public void run() { String.format("%2$s", "a"); }
        });
        err("badindex", new Runnable() {
            public void run() { String.format("%0$s", "a"); }
        });
        err("badconvtype", new Runnable() {
            public void run() { String.format("%d", 1.0); }
        });
        err("badchar", new Runnable() {
            public void run() { String.format("%c", -1); }
        });
        err("flagmismatch", new Runnable() {
            public void run() { String.format("%+s", "a"); }
        });
        err("hashtype", new Runnable() {
            public void run() { String.format("%#d", 1); }
        });
        err("flagsconflict", new Runnable() {
            public void run() { String.format("%-05d", 5); }
        });
        err("dupflag", new Runnable() {
            public void run() { String.format("%--5s", "a"); }
        });
        err("missingwidth", new Runnable() {
            public void run() { String.format("%0d", 5); }
        });
        err("precision", new Runnable() {
            public void run() { String.format("%.2d", 5); }
        });
        err("widthOverflow", new Runnable() {
            public void run() { String.format("%999999999999999999999s", "x"); }
        });
        err("precisionOverflow", new Runnable() {
            public void run() { String.format("%.999999999999999999999s", "x"); }
        });
        err("nullZeroString", new Runnable() {
            public void run() { String.format("%05s", (Object) null); }
        });
        err("nullAltString", new Runnable() {
            public void run() { String.format("%#s", (Object) null); }
        });
        err("nullFlagBool", new Runnable() {
            public void run() { String.format("%+b", (Object) null); }
        });
        err("nullPrecisionChar", new Runnable() {
            public void run() { String.format("%.2c", (Object) null); }
        });
        err("leftNoWidth", new Runnable() {
            public void run() { String.format("%-s", "x"); }
        });
        System.out.println("nullfmt=" + String.format("%5s|%-5s|%05d|%08.2f|%.2s|%S|%B|%C|%TF|%s",
                (Object) null, (Object) null, (Object) null, (Object) null,
                (Object) null, (Object) null, (Object) null, (Object) null,
                (Object) null, (Object) null));

        Calendar cal = Calendar.getInstance(TimeZone.getTimeZone("America/New_York"), Locale.US);
        cal.setTimeInMillis(millis);
        String all = "HIklMSLNpzZsQBbhAaCYyjmdeRTrDFc";
        StringBuilder dates = new StringBuilder();
        for (int i = 0; i < all.length(); i++) {
            char c = all.charAt(i);
            dates.append(c).append('=').append(String.format("%t" + c, millis)).append(';');
        }
        System.out.println("dates=" + dates);
        System.out.println("dates2=" + String.format("%tF|%tT|%Tp|%TB|%Ta|%10tF|%-10tF",
                millis, millis, millis, millis, millis, millis, millis));
        System.out.println("dateDate=" + String.format("%tF %tT %tQ %ts", new Date(millis),
                new Date(millis), new Date(millis), new Date(millis)));
        System.out.println("dateCal=" + String.format("%tF %tT %tz %tZ", cal, cal, cal, cal));
        System.out.println("dateFr=" + esc(String.format(Locale.FRANCE,
                "%tB|%tb|%tA|%ta|%tp|%tr|%tc", millis, millis, millis, millis, millis, millis, millis)));
        System.out.println("dateNeg=" + String.format("%ts|%tQ|%tF", -1500L, -1500L, -1500L));
        System.out.println("temporal=" + String.format("%tF|%tT|%tH|%tB|%ta|%tj",
                java.time.LocalDate.of(2023, 11, 14),
                java.time.LocalDateTime.of(2023, 11, 14, 22, 13, 20),
                java.time.LocalTime.of(22, 13, 20),
                java.time.LocalDate.of(2023, 11, 14),
                java.time.LocalDate.of(2023, 11, 14),
                java.time.LocalDate.of(2023, 11, 14)));
        System.out.println("instant=" + String.format("%tQ|%ts",
                java.time.Instant.parse("2023-11-14T22:13:20.123Z"),
                java.time.Instant.parse("2023-11-14T22:13:20Z")));
        java.time.Instant instSub = java.time.Instant.parse("2023-11-14T22:13:20.123456789Z");
        System.out.println("instantSub=" + String.format("%tL|%tN|%ts|%tQ",
                instSub, instSub, instSub, instSub));
        err("instantHour", new Runnable() {
            public void run() { String.format("%tH", java.time.Instant.parse("2023-11-14T22:13:20Z")); }
        });
        err("datePrec", new Runnable() {
            public void run() { String.format("%.2tF", 0L); }
        });
        err("dateType", new Runnable() {
            public void run() { String.format("%tF", "2020"); }
        });
        errmsg("upperAltFlagMsg", new Runnable() {
            public void run() { String.format("%#S", "x"); }
        });
        errmsg("localDateN", new Runnable() {
            public void run() { String.format("%tN", java.time.LocalDate.of(2023, 11, 14)); }
        });
        errmsg("localDateL", new Runnable() {
            public void run() { String.format("%tL", java.time.LocalDate.of(2023, 11, 14)); }
        });

        Locale de = Locale.GERMANY;
        Locale fr = Locale.FRANCE;
        Locale ar = new Locale("ar", "SA");
        Locale tr = new Locale("tr", "TR");
        System.out.println("locde=" + esc(String.format(de, "%,d|%.2f|%,.2f|%e|%08.2f|%,010d",
                1234567, 1234.5, 1234567.89, 1234.5, 1234.5, 1234)));
        System.out.println("locfr=" + esc(String.format(fr, "%,d|%.2f|%,.2f|%S|%tB|%tA",
                1234567, 1234.5, 1234567.89, "istanbul", millis, millis)));
        System.out.println("locar=" + esc(String.format(ar, "%,d|%.2f|%e|%05d|%tY-%tm-%td|%x|%o",
                1234567, 1234.5, 1234.5, -42, millis, millis, millis, 42, 8)));
        System.out.println("loctr=" + esc(String.format(tr, "%S|%S|%.2f", "istanbul", "i", 1234.5)));
        System.out.println("locroot=" + String.format(Locale.ROOT, "%,d|%.2f|%S", 1234567, 1234.5, "abc"));
        System.out.println("locnull=" + String.format((Locale) null, "%,.2f|%S %tB",
                1234.5, "abc", millis));

        System.out.println("formattable=" + esc(String.format("%s|%S|%10s|%-10s|%.2s|%#s|%#10.4S",
                new Item("abc"), new Item("abc"), new Item("abc"), new Item("abc"),
                new Item("abc"), new Item("abc"), new Item("abc"))));

        StringBuilder out = new StringBuilder();
        Formatter f = new Formatter(out, de);
        f.format("%,.2f %s", 1234.5, "x");
        System.out.println("fmtobj=" + esc(out.toString()) + "|" + esc(f.toString()) + "|"
                + (f.out() == out) + "|" + f.locale() + "|" + f.ioException());
        f.format(fr, "%.1f", 2.25);
        f.flush();
        f.close();
        err("closed", new Runnable() {
            public void run() { new Formatter().close(); }
        });
        Sink sink = new Sink();
        Formatter fsink = new Formatter(sink, Locale.US);
        fsink.format("%s %04d", "ok", 7);
        System.out.println("appendable=" + fsink.toString() + "|" + (fsink.out() == sink));
        Formatter f2 = new Formatter();
        f2.format("%s %d", "a", 2);
        System.out.println("fmtobj2=" + f2.toString() + "|" + f2.out().getClass().getSimpleName());
        System.out.println("fmtobj3=" + new Formatter(fr).locale());

        Formatter ffile = new Formatter("formatter_out.txt", "UTF-8");
        ffile.format("file %d%n", 5);
        ffile.close();
        BufferedReader br = new BufferedReader(new FileReader("formatter_out.txt"));
        String line = br.readLine();
        br.close();
        System.out.println("file=" + line);
    }
}
