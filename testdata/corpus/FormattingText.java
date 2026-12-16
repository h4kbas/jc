import java.math.RoundingMode;
import java.text.*;
import java.util.*;

// FormattingText.java covers the complete java.text surface: DecimalFormat and
// NumberFormat patterns/rounding/parsing, SimpleDateFormat/DateFormat, ChoiceFormat,
// MessageFormat, ParsePosition, FieldPosition and AttributedCharacterIterator.
public class FormattingText {
    static String drain(CharacterIterator it) {
        StringBuilder sb = new StringBuilder();
        for (char c = it.first(); c != CharacterIterator.DONE; c = it.next()) sb.append(c);
        return sb.toString();
    }

    public static void main(String[] args) throws Exception {
        Locale.setDefault(Locale.US);
        Date d = new Date(1700000000123L);

        // ParsePosition / FieldPosition / ParseException
        ParsePosition pp = new ParsePosition(2);
        System.out.println("pp=" + pp.getIndex() + "," + pp.getErrorIndex() + "," + pp);
        pp.setIndex(3);
        pp.setErrorIndex(4);
        ParsePosition pp2 = new ParsePosition(0);
        pp2.setErrorIndex(4);
        System.out.println("pp2=" + pp.equals(pp2) + "," + pp.toString());
        FieldPosition fp0 = new FieldPosition(NumberFormat.INTEGER_FIELD);
        FieldPosition fp1 = new FieldPosition(NumberFormat.Field.FRACTION);
        System.out.println("fp=" + fp0.getField() + "," + fp0.getFieldAttribute() + ","
                + fp1.getField() + "," + fp1.getFieldAttribute());

        // DecimalFormat patterns, rounding, symbols, parsing and attributes
        String[] patterns = {"#,##0.###", "0.00", "000.###", "0.0%", "0.0\u2030",
                "\u00a4#,##0.00", "\u00a4\u00a4#,##0.00", "'$'#,##0.00",
                "#,##0.00;(#,##0.00)", "0.00E0", "0.###E0", "0.0#", "#"};
        for (String p : patterns) {
            DecimalFormat f = new DecimalFormat(p);
            System.out.println("df=" + p + "|" + f.format(1234.5) + "|" + f.format(-12.345)
                    + "|" + f.format(0.0) + "|" + f.toPattern());
        }
        DecimalFormat r = new DecimalFormat("0.00");
        for (RoundingMode mode : new RoundingMode[]{RoundingMode.HALF_UP, RoundingMode.UP,
                RoundingMode.DOWN, RoundingMode.CEILING, RoundingMode.FLOOR, RoundingMode.HALF_EVEN}) {
            r.setRoundingMode(mode);
            System.out.println("round=" + mode + "|" + r.format(2.675) + "|" + r.format(2.685)
                    + "|" + r.format(-2.685));
        }
        r.setMinimumFractionDigits(1);
        r.setMaximumFractionDigits(3);
        r.setGroupingUsed(false);
        r.setDecimalSeparatorAlwaysShown(true);
        r.setMultiplier(10);
        System.out.println("opts=" + r.format(1.23) + "|" + r.getMultiplier() + "|"
                + r.isDecimalSeparatorAlwaysShown() + "|" + r.getMinimumFractionDigits() + "|"
                + r.getMaximumFractionDigits());
        r.setMultiplier(1);
        r.setDecimalSeparatorAlwaysShown(false);
        r.setPositivePrefix("+");
        r.setPositiveSuffix(" u");
        r.setNegativePrefix("-");
        r.setNegativeSuffix(" d");
        System.out.println("affix=" + r.format(12.3) + "|" + r.format(-12.3) + "|"
                + r.getPositivePrefix() + "|" + r.getNegativeSuffix());

        DecimalFormatSymbols sym = DecimalFormatSymbols.getInstance(Locale.US);
        sym.setZeroDigit('0');
        sym.setDecimalSeparator(':');
        sym.setGroupingSeparator('_');
        sym.setMinusSign('~');
        sym.setPercent('P');
        sym.setPerMill('M');
        DecimalFormat custom = new DecimalFormat("#,##0.00", sym);
        System.out.println("sym=" + custom.format(1234.5) + "|" + custom.format(-1234.5)
                + "|" + custom.getDecimalFormatSymbols().getDecimalSeparator()
                + "|" + sym.equals(DecimalFormatSymbols.getInstance(Locale.US)));
        System.out.println("locpat=" + new DecimalFormat("#,##0.00",
                DecimalFormatSymbols.getInstance(Locale.GERMANY)).toLocalizedPattern());

        DecimalFormat pf = new DecimalFormat("#,##0.##");
        ParsePosition p1 = new ParsePosition(0);
        Number n1 = pf.parse("-1,234.5x", p1);
        ParsePosition p2 = new ParsePosition(0);
        Number n2 = pf.parse("bad", p2);
        ParsePosition p3 = new ParsePosition(0);
        System.out.println("parse=" + n1 + "|" + n1.getClass().getSimpleName() + "|" + p1.getIndex()
                + "|" + p1.getErrorIndex() + "|" + n2 + "|" + p2.getIndex() + "|" + p2.getErrorIndex()
                + "|" + pf.parse("42", p3) + "|" + pf.parse("42").getClass().getSimpleName());
        System.out.println("parsepct=" + new DecimalFormat("0.0%").parse("12.5%")
                + "|" + new DecimalFormat("0.##").parse("12.50"));
        DecimalFormat bd = new DecimalFormat("0.##");
        bd.setParseBigDecimal(true);
        Number bn = bd.parse("12.50");
        System.out.println("parsebd=" + bn + "|" + bn.getClass().getSimpleName());
        try {
            new SimpleDateFormat("yyyy-MM-dd", Locale.US).parse("bad");
        } catch (ParseException e) {
            System.out.println("pe=" + e.getErrorOffset() + "|" + e.getMessage());
        }

        NumberFormat nf = NumberFormat.getNumberInstance(Locale.US);
        FieldPosition fi = new FieldPosition(NumberFormat.INTEGER_FIELD);
        FieldPosition ff = new FieldPosition(NumberFormat.FRACTION_FIELD);
        StringBuffer sb = new StringBuffer();
        nf.format(1234.5, sb, fi);
        StringBuffer sb2 = new StringBuffer();
        nf.format(1234.56, sb2, ff);
        System.out.println("fieldpos=" + sb + "|" + fi.getBeginIndex() + "|" + fi.getEndIndex()
                + "|" + sb2 + "|" + ff.getBeginIndex() + "|" + ff.getEndIndex());
        System.out.println("nf=" + NumberFormat.getNumberInstance(Locale.US).format(1234567.891)
                + "|" + NumberFormat.getIntegerInstance(Locale.US).format(1234.56)
                + "|" + NumberFormat.getPercentInstance(Locale.US).format(0.25)
                + "|" + NumberFormat.getCurrencyInstance(Locale.US).format(1234.5)
                + "|" + NumberFormat.getNumberInstance(Locale.GERMANY).format(1234567.891));
        System.out.println("nan=" + new DecimalFormat("0.00").format(Double.NaN) + "|"
                + new DecimalFormat("0.00").format(Double.POSITIVE_INFINITY) + "|"
                + new DecimalFormat("0.00").format(Double.NEGATIVE_INFINITY));

        DecimalFormat attrdf = new DecimalFormat("#,##0.00");
        AttributedCharacterIterator adi = attrdf.formatToCharacterIterator(1234.5);
        StringBuilder adsb = new StringBuilder();
        for (char c = adi.first(); c != CharacterIterator.DONE; c = adi.next()) adsb.append(c);
        adi.setIndex(0);
        Set<AttributedCharacterIterator.Attribute> adk = adi.getAttributes().keySet();
        adi.setIndex(6);
        Set<AttributedCharacterIterator.Attribute> adk2 = adi.getAttributes().keySet();
        System.out.println("dfattr=" + adsb + "|" + adk.contains(NumberFormat.Field.INTEGER)
                + "|" + adk.contains(NumberFormat.Field.GROUPING_SEPARATOR)
                + "|" + adi.getAttribute(NumberFormat.Field.DECIMAL_SEPARATOR));

        // SimpleDateFormat / DateFormat
        SimpleDateFormat sdf = new SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS z Z XXX", Locale.US);
        sdf.setTimeZone(TimeZone.getTimeZone("America/New_York"));
        System.out.println("sdf=" + sdf.format(d) + "|" + sdf.toPattern());
        SimpleDateFormat pdt = new SimpleDateFormat("dd/MM/yyyy", Locale.US);
        pdt.setTimeZone(TimeZone.getTimeZone("UTC"));
        ParsePosition ps = new ParsePosition(0);
        Date pd = pdt.parse("15/03/2021 trailing", ps);
        ParsePosition psb = new ParsePosition(0);
        System.out.println("sdfparse=" + pd.getTime() + "|" + ps.getIndex() + "|" + ps.getErrorIndex()
                + "|" + pdt.parse("bad", psb) + "|" + psb.getErrorIndex());
        SimpleDateFormat names = new SimpleDateFormat("EEEE, MMMM d, yyyy h:mm a", Locale.FRANCE);
        names.setTimeZone(TimeZone.getTimeZone("UTC"));
        Date fd = names.parse(names.format(d));
        System.out.println("names=" + names.format(d) + "|" + fd.getTime());
        SimpleDateFormat two = new SimpleDateFormat("yy-MM-dd", Locale.US);
        two.setTimeZone(TimeZone.getTimeZone("UTC"));
        Calendar cal = Calendar.getInstance(TimeZone.getTimeZone("UTC"), Locale.US);
        cal.clear();
        cal.set(1950, Calendar.JANUARY, 1);
        two.set2DigitYearStart(cal.getTime());
        System.out.println("two=" + two.parse("23-01-02").getTime() + "|"
                + two.get2DigitYearStart().getTime());
        SimpleDateFormat fields = new SimpleDateFormat("G yyyy D w W F u", Locale.US);
        fields.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("fields=" + fields.format(d));
        SimpleDateFormat zone = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ssXXX", Locale.US);
        System.out.println("zone=" + zone.parse("2023-11-14T22:13:20+05:30").getTime() + "|"
                + zone.format(zone.parse("2023-11-14T22:13:20+05:30")));
        SimpleDateFormat nonlen = new SimpleDateFormat("yyyy-MM-dd HH:mm", Locale.US);
        nonlen.setLenient(false);
        try {
            nonlen.parse("2023-13-40 10:00");
            System.out.println("lenientfail");
        } catch (ParseException e) {
            System.out.println("nonlenient=" + e.getErrorOffset());
        }
        DateFormat di = DateFormat.getDateInstance(DateFormat.MEDIUM, Locale.US);
        di.setTimeZone(TimeZone.getTimeZone("UTC"));
        DateFormat ti = DateFormat.getTimeInstance(DateFormat.SHORT, Locale.US);
        ti.setTimeZone(TimeZone.getTimeZone("UTC"));
        DateFormat dti = DateFormat.getDateTimeInstance(DateFormat.SHORT, DateFormat.SHORT, Locale.US);
        dti.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("datefmt=" + di.format(d) + "|" + ti.format(d) + "|" + dti.format(d)
                + "|" + DateFormat.getDateInstance().format(d).length());
        FieldPosition dfp = new FieldPosition(DateFormat.MONTH_FIELD);
        StringBuffer dsb = new StringBuffer();
        SimpleDateFormat sdf2 = new SimpleDateFormat("yyyy-MM-dd", Locale.US);
        sdf2.setTimeZone(TimeZone.getTimeZone("UTC"));
        sdf2.format(d, dsb, dfp);
        System.out.println("dfp=" + dsb + "|" + dfp.getBeginIndex() + "|" + dfp.getEndIndex());
        FieldPosition ffield = new FieldPosition(DateFormat.Field.MONTH);
        StringBuffer fsb = new StringBuffer();
        sdf2.format(d, fsb, ffield);
        System.out.println("ffield=" + ffield.getField() + "|" + ffield.getFieldAttribute() + "|"
                + ffield.getBeginIndex() + "|" + ffield.getEndIndex());
        AttributedCharacterIterator sdi = sdf2.formatToCharacterIterator(d);
        sdi.setIndex(0);
        System.out.println("sdfattr=" + drain(sdi) + "|"
                + sdi.getAttributes().containsKey(DateFormat.Field.YEAR) + "|"
                + sdi.getAttribute(DateFormat.Field.YEAR) + "|"
                + sdi.getRunStart(DateFormat.Field.YEAR) + "|" + sdi.getRunLimit(DateFormat.Field.YEAR));

        // ChoiceFormat
        ChoiceFormat cf = new ChoiceFormat("0#none|1#one|2#two");
        ChoiceFormat cfa = new ChoiceFormat(new double[]{0, 1}, new String[]{"zero", "one"});
        ParsePosition cp = new ParsePosition(0);
        Object cpo = cf.parse("one", cp);
        ParsePosition cpb = new ParsePosition(0);
        System.out.println("cf=" + cf.format(0) + "|" + cf.format(1.5) + "|" + cf.format(5)
                + "|" + cf.toPattern() + "|" + cfa.format(0.5) + "|" + cfa.getLimits()[1] + "|"
                + cfa.getFormats()[0]);
        System.out.println("cfparse=" + cpo + "|" + cp.getIndex() + "|" + cf.parse("bad", cpb)
                + "|" + cpb.getErrorIndex() + "|" + ChoiceFormat.nextDouble(1.0) + "|"
                + ChoiceFormat.previousDouble(1.0));
        ChoiceFormat cex = new ChoiceFormat("0#no|0<one|1<many");
        System.out.println("cex=" + cex.format(0) + "|" + cex.format(1) + "|" + cex.format(2));

        // MessageFormat
        MessageFormat mf = new MessageFormat(
                "Hello {0}, {1,number,#,##0.00} in {2,date,short} at {3,time,short}", Locale.US);
        SimpleDateFormat dsub = new SimpleDateFormat("yyyy-MM-dd", Locale.US);
        dsub.setTimeZone(TimeZone.getTimeZone("UTC"));
        SimpleDateFormat tsub = new SimpleDateFormat("HH:mm", Locale.US);
        tsub.setTimeZone(TimeZone.getTimeZone("UTC"));
        mf.setFormatByArgumentIndex(2, dsub);
        mf.setFormatByArgumentIndex(3, tsub);
        Object[] margs = new Object[]{"World", 1234.5, d, d};
        System.out.println("mf=" + mf.format(margs) + "|" + mf.getFormats().length + "|"
                + mf.getFormats()[1].getClass().getSimpleName());
        System.out.println("mfstatic=" + MessageFormat.format("Hi {0} {1,number,integer}", "Bob", 42));
        MessageFormat mchoice = new MessageFormat(
                "{0,choice,0#no files|1#one file|1<{0,number,integer} files}", Locale.US);
        System.out.println("mchoice=" + mchoice.format(new Object[]{0}) + "|"
                + mchoice.format(new Object[]{1}) + "|" + mchoice.format(new Object[]{3}));
        Object[] mp = new MessageFormat("x {0,number,#.##} y {1,date,yyyy-MM-dd}", Locale.US)
                .parse("x 12.5 y 2023-11-15");
        System.out.println("mfparse=" + mp.length + "|" + mp[0] + "|"
                + mp[0].getClass().getSimpleName() + "|" + ((Date) mp[1]).getTime());
        ParsePosition mpp = new ParsePosition(0);
        System.out.println("mfparsebad=" + new MessageFormat("{0} {1}", Locale.US)
                .parse("only", mpp) + "|" + mpp.getIndex() + "|" + mpp.getErrorIndex());
        MessageFormat mfmt = new MessageFormat("x{0}y", Locale.US);
        mfmt.setFormatByArgumentIndex(0, new DecimalFormat("0.0"));
        System.out.println("mfmt=" + mfmt.format(new Object[]{1.23}) + "|" + mfmt.toPattern());
        AttributedCharacterIterator mdi = mf.formatToCharacterIterator(margs);
        mdi.setIndex(2);
        System.out.println("mfattr=" + drain(mdi) + "|"
                + mdi.getAttributes().containsKey(MessageFormat.Field.ARGUMENT) + "|"
                + mdi.getAttribute(MessageFormat.Field.ARGUMENT));

        // AttributedString / AttributedCharacterIterator / Field constants
        AttributedString as = new AttributedString("hello world");
        as.addAttribute(AttributedCharacterIterator.Attribute.LANGUAGE, Locale.ENGLISH);
        as.addAttribute(NumberFormat.Field.INTEGER, "int", 0, 5);
        AttributedCharacterIterator aci = as.getIterator();
        aci.setIndex(2);
        System.out.println("aci=" + aci.getBeginIndex() + "|" + aci.getEndIndex() + "|"
                + (int) aci.current() + "|" + aci.getRunStart() + "|" + aci.getRunLimit() + "|"
                + aci.getAttribute(NumberFormat.Field.INTEGER) + "|"
                + aci.getAttribute(AttributedCharacterIterator.Attribute.LANGUAGE) + "|"
                + aci.getAttributes().size() + "|" + aci.getAllAttributeKeys().size());
        AttributedCharacterIterator acl = (AttributedCharacterIterator) aci.clone();
        System.out.println("acclone=" + acl.getIndex() + "|" + (int) acl.last() + "|"
                + (int) acl.previous() + "|" + (int) aci.last() + "|" + (int) aci.next());
        AttributedString as2 = new AttributedString("abcdef");
        Map<AttributedCharacterIterator.Attribute, Object> am =
                new HashMap<AttributedCharacterIterator.Attribute, Object>();
        am.put(AttributedCharacterIterator.Attribute.READING, "R");
        as2.addAttributes(am, 1, 4);
        AttributedCharacterIterator ai2 = as2.getIterator();
        ai2.setIndex(1);
        System.out.println("amap=" + ai2.getAttribute(AttributedCharacterIterator.Attribute.READING)
                + "|" + ai2.getRunStart() + "|" + ai2.getRunLimit(AttributedCharacterIterator.Attribute.READING));
        AttributedCharacterIterator.Attribute[] filter = {AttributedCharacterIterator.Attribute.LANGUAGE};
        AttributedString as3 = new AttributedString("abcdef");
        as3.addAttribute(AttributedCharacterIterator.Attribute.LANGUAGE, "en");
        as3.addAttribute(NumberFormat.Field.INTEGER, "x", 0, 3);
        AttributedCharacterIterator fi3 = as3.getIterator(filter, 1, 5);
        System.out.println("filter=" + fi3.getBeginIndex() + "|" + fi3.getEndIndex() + "|"
                + drain(fi3) + "|" + fi3.getAttributes().size());
        AttributedString copy3 = new AttributedString(fi3, 1, 4);
        AttributedCharacterIterator ci3 = copy3.getIterator();
        ci3.setIndex(0);
        System.out.println("copy=" + drain(ci3) + "|" + ci3.getAttribute(NumberFormat.Field.INTEGER));
        System.out.println("attr=" + AttributedCharacterIterator.Attribute.LANGUAGE + "|"
                + NumberFormat.Field.INTEGER + "|" + DateFormat.Field.ofCalendarField(Calendar.MONTH)
                + "|" + DateFormat.Field.MONTH.getCalendarField() + "|" + (int) CharacterIterator.DONE);

        // Focused differential regressions for quoted affixes, pattern normalization,
        // parse error positions, negative zero, locale date patterns and attributes.
        DecimalFormat qs = new DecimalFormat("'#'0.0'x'");
        System.out.println("quoted=" + qs.format(1234.56) + "|" + qs.toPattern());
        ChoiceFormat c2 = new ChoiceFormat("0#no|0<one|1<many");
        System.out.println("c2pat=" + c2.toPattern());
        System.out.println("mpat=" + new MessageFormat("{0,choice,0#no|0<one|1<many}", Locale.US).toPattern()
                + "|" + new MessageFormat("{0,number,#.##}", Locale.US).toPattern());
        ParsePosition mferr = new ParsePosition(0);
        Object mferrRes = new MessageFormat("x {0,number,#.##} y {1,date,yyyy-MM-dd}", Locale.US)
                .parse("x 12.5", mferr);
        System.out.println("mferr=" + mferrRes + "|" + mferr.getIndex() + "|" + mferr.getErrorIndex());
        SimpleDateFormat badz = new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ssXXX", Locale.US);
        ParsePosition zp = new ParsePosition(0);
        System.out.println("xxxbad=" + badz.parse("2023-11-14T22:13:20-0800", zp) + "|"
                + zp.getIndex() + "|" + zp.getErrorIndex());
        DecimalFormat nz = new DecimalFormat("0.0");
        Number nz0 = nz.parse("-0.0");
        System.out.println("negzero=" + nz0 + "|" + nz0.getClass().getSimpleName());
        SimpleDateFormat jp = (SimpleDateFormat) DateFormat.getDateInstance(DateFormat.FULL, Locale.JAPAN);
        jp.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("jp=" + jp.toPattern() + "|" + jp.format(d));
        DecimalFormat negattr = new DecimalFormat("#,##0.00;(#,##0.00)");
        AttributedCharacterIterator nai = negattr.formatToCharacterIterator(-1234.5);
        StringBuilder nas = new StringBuilder();
        for (char c = nai.first(); c != CharacterIterator.DONE; c = nai.next()) nas.append(c);
        nai.setIndex(0);
        int n0 = nai.getAttributes().size();
        nai.setIndex(1);
        System.out.println("negattr=" + nas + "|" + n0 + "|" + nai.getAttributes().size() + "|"
                + nai.getAttributes().containsKey(NumberFormat.Field.INTEGER) + "|"
                + nai.getAttributes().containsKey(NumberFormat.Field.SIGN));
        AttributedString fs = new AttributedString("abcdef");
        fs.addAttribute(AttributedCharacterIterator.Attribute.LANGUAGE, "en");
        fs.addAttribute(NumberFormat.Field.INTEGER, "x", 0, 3);
        AttributedCharacterIterator.Attribute[] filter2 = {AttributedCharacterIterator.Attribute.LANGUAGE};
        AttributedCharacterIterator f3 = fs.getIterator(filter2, 1, 5);
        f3.setIndex(1);
        System.out.println("filter2=" + f3.getAttributes().size() + "|"
                + f3.getAllAttributeKeys().size() + "|"
                + f3.getAttribute(NumberFormat.Field.INTEGER));
        DateFormatSymbols customDfs = DateFormatSymbols.getInstance(Locale.US);
        String[] cms = new String[13];
        for (int i = 0; i < 13; i++) cms[i] = "M" + (i + 1);
        customDfs.setMonths(cms);
        customDfs.setShortMonths(new String[]{"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", ""});
        customDfs.setAmPmStrings(new String[]{"aa", "pp"});
        SimpleDateFormat customSdf = new SimpleDateFormat("MMMM MMM a", Locale.US);
        customSdf.setDateFormatSymbols(customDfs);
        customSdf.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("dfs=" + customDfs.getMonths()[0] + "|" + customDfs.getShortMonths()[5] + "|"
                + customDfs.getAmPmStrings()[1] + "|" + customSdf.format(d));
    }
}
