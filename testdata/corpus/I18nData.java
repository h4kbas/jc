import java.text.*;
import java.util.*;

// I18nData.java covers bundled CLDR locale data, locale week rules, currency
// symbols/display names and tzdb offsets/DST including negative-DST zones.
public class I18nData {
    static void locale(String tag) {
        Locale l = Locale.forLanguageTag(tag);
        DateFormatSymbols d = DateFormatSymbols.getInstance(l);
        DecimalFormatSymbols dec = DecimalFormatSymbols.getInstance(l);
        Calendar c = Calendar.getInstance(l);
        System.out.println(tag + "=" + d.getMonths()[0] + "|" + d.getShortMonths()[4] + "|"
                + d.getWeekdays()[1] + "|" + d.getShortWeekdays()[2] + "|"
                + d.getAmPmStrings()[0] + "|" + d.getAmPmStrings()[1] + "|"
                + d.getEras()[0] + "|" + (int) dec.getDecimalSeparator() + "|"
                + (int) dec.getGroupingSeparator() + "|" + dec.getCurrencySymbol() + "|"
                + dec.getInternationalCurrencySymbol() + "|" + c.getFirstDayOfWeek() + "|"
                + c.getMinimalDaysInFirstWeek() + "|" + l.getDisplayLanguage(l) + "|"
                + l.getDisplayCountry(l));
    }
    static void zone(String id, long... times) {
        TimeZone z = TimeZone.getTimeZone(id);
        StringBuilder sb = new StringBuilder("Z " + id + "=" + z.getRawOffset() + "," + z.getDSTSavings()
                + "," + z.useDaylightTime());
        for (long t : times) {
            sb.append(" ").append(t).append(":").append(z.getOffset(t)).append("/")
                    .append(z.inDaylightTime(new Date(t)));
        }
        SimpleDateFormat f = new SimpleDateFormat("yyyy-MM-dd HH:mm z", Locale.US);
        f.setTimeZone(z);
        sb.append(" ").append(f.format(new Date(times[1])));
        System.out.println(sb);
    }
    public static void main(String[] args) {
        String[] tags = {
            "en-CA", "fr-CA", "de-AT", "es-MX", "es-419", "zh-HK", "ar-EG", "ru-BY",
            "kk-KZ", "pt-AO", "nl-BE", "en-AU", "sr-Latn-RS", "en-IN"
        };
        for (String t : tags) locale(t);
        System.out.println("disp=" + Locale.GERMANY.getDisplayCountry(Locale.forLanguageTag("zh-HK"))
                + "|" + Locale.ENGLISH.getDisplayLanguage(Locale.forLanguageTag("es-MX"))
                + "|" + Locale.FRANCE.getDisplayName(Locale.forLanguageTag("zh-HK")));
        long jan = 1705320000000L;
        long jul = 1721016000000L;
        long y2000 = 946684800000L;
        long y2030 = 1893456000000L;
        zone("America/New_York", jan, jul, y2030);
        zone("Europe/Dublin", jan, jul, y2030);
        zone("Africa/Casablanca", jan, jul, y2030);
        zone("America/Argentina/Buenos_Aires", y2000, jan, y2030);
        zone("Africa/Tripoli", y2000, jan, y2030);
        zone("America/Chihuahua", jan, jul, y2030);
        zone("America/Dawson", y2000, jan, y2030);
        zone("Australia/Lord_Howe", jan, jul, y2030);
        SimpleDateFormat fr = new SimpleDateFormat("EEEE d MMMM yyyy HH:mm z", Locale.forLanguageTag("fr-CA"));
        fr.setTimeZone(TimeZone.getTimeZone("Europe/Dublin"));
        System.out.println("fr=" + fr.format(new Date(jan)) + "|" + fr.format(new Date(jul)));
    }
}
