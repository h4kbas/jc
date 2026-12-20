import java.text.*;
import java.util.*;

// LocaleCurrency.java covers Locale, Currency, CLDR display data and
// DateFormatSymbols/DecimalFormatSymbols locale data.
public class LocaleCurrency {
    public static void main(String[] args) {
        Locale fr = new Locale("fr", "FR");
        System.out.println("locale=" + fr + "|" + fr.toLanguageTag() + "|" + fr.getLanguage()
                + "|" + fr.getCountry() + "|" + fr.getISO3Language() + "|" + fr.getISO3Country());
        System.out.println("eq=" + fr.equals(Locale.FRANCE) + "|" + (fr.hashCode() == Locale.FRANCE.hashCode()));
        System.out.println("names=" + Locale.US.getDisplayName() + "|" + Locale.FRANCE.getDisplayName(Locale.US)
                + "|" + Locale.GERMANY.getDisplayName(Locale.GERMANY).equals("Deutsch (Deutschland)"));
        Locale srLatn = Locale.forLanguageTag("sr-Latn-RS");
        System.out.println("dispScript=" + srLatn.getDisplayName(Locale.ENGLISH) + "|"
                + srLatn.getDisplayName(Locale.FRANCE) + "|" + srLatn.getDisplayScript(Locale.ENGLISH)
                + "|" + srLatn.getDisplayScript(Locale.FRANCE));
        Locale posix = Locale.forLanguageTag("en-US-POSIX");
        System.out.println("dispVariant=" + posix.getDisplayName(Locale.ENGLISH) + "|"
                + posix.getDisplayName(Locale.FRANCE) + "|" + posix.getDisplayVariant(Locale.ENGLISH));
        System.out.println("dispMore=" + Locale.forLanguageTag("de-DE-1901-1996").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("sl-rozaj-biske").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("zh-Hant-TW").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("en-Latn-US").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("en-US-u-ca-buddhist-nu-thai").getDisplayName(Locale.GERMANY));
        System.out.println("dispSpecial="
                + Locale.forLanguageTag("ja-JP-u-ca-japanese-x-lvariant-JP").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("th-TH-u-nu-thai-x-lvariant-TH").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("ja-JP-x-lvariant-JP").getDisplayName(Locale.ENGLISH)
                + "|" + Locale.forLanguageTag("th-TH-x-lvariant-TH").getDisplayName(Locale.FRANCE));
        System.out.println("native=" + Locale.FRANCE.getDisplayLanguage(Locale.FRANCE).equals("fran\u00e7ais")
                + "|" + Locale.JAPAN.getDisplayCountry(Locale.JAPAN).equals("\u65e5\u672c"));
        System.out.println("tag=" + Locale.forLanguageTag("zh-Hant-TW").toLanguageTag()
                + "|" + Locale.forLanguageTag("de-AT").toString());
        Locale bad = Locale.forLanguageTag("en_US");
        System.out.println("badtag=" + bad.toString().length() + "|" + bad.toLanguageTag());
        Locale priv = Locale.forLanguageTag("x-private");
        System.out.println("priv=" + priv.toString().length() + "|" + priv.toLanguageTag()
                + "|" + priv.getLanguage());
        System.out.println("partial=" + Locale.forLanguageTag("sr-Latn-RS-java").toLanguageTag()
                + "|" + Locale.forLanguageTag("en--US").toLanguageTag());
        Locale built = new Locale.Builder().setLanguage("es").setRegion("MX").build();
        System.out.println("builder=" + built + "|" + built.toLanguageTag());
        boolean badVariant = false;
        try {
            new Locale.Builder().setLanguage("sr").setScript("Latn").setRegion("RS")
                    .setVariant("java").build();
        } catch (IllformedLocaleException e) {
            badVariant = true;
        }
        System.out.println("badVariant=" + badVariant);
        Locale tagBuilt = new Locale.Builder().setLanguageTag("sr-Latn-RS-1901").build();
        System.out.println("tagBuilder=" + tagBuilt.toLanguageTag());
        System.out.println("iso=" + Locale.getISOCountries().length + "|" + Locale.getISOLanguages().length
                + "|" + (Locale.getAvailableLocales().length > 100));
        Locale thaiAvail = null;
        Locale jaAvail = null;
        for (Locale loc : Locale.getAvailableLocales()) {
            String availTag = loc.toLanguageTag();
            if (availTag.equals("th-TH-u-nu-thai-x-lvariant-TH")) thaiAvail = loc;
            if (availTag.equals("ja-JP-u-ca-japanese-x-lvariant-JP")) jaAvail = loc;
        }
        System.out.println("specialAvail=" + (thaiAvail != null) + "|" + (jaAvail != null));
        if (thaiAvail != null) {
            System.out.println("thaiAvail=" + thaiAvail.toLanguageTag() + "|" + thaiAvail.getLanguage()
                    + "|" + thaiAvail.getCountry() + "|" + thaiAvail.getVariant());
        }
        if (jaAvail != null) {
            System.out.println("jaAvail=" + jaAvail.toLanguageTag() + "|" + jaAvail.getLanguage()
                    + "|" + jaAvail.getCountry() + "|" + jaAvail.getVariant());
        }
        Locale thaiTag = Locale.forLanguageTag("th-TH-u-nu-thai-x-lvariant-TH");
        Locale jaTag = Locale.forLanguageTag("ja-JP-u-ca-japanese-x-lvariant-JP");
        System.out.println("thaiFor=" + thaiTag.toLanguageTag() + "|" + thaiTag.getLanguage()
                + "|" + thaiTag.getCountry() + "|" + thaiTag.getVariant());
        System.out.println("jaFor=" + jaTag.toLanguageTag() + "|" + jaTag.getLanguage()
                + "|" + jaTag.getCountry() + "|" + jaTag.getVariant());

        Currency usd = Currency.getInstance(Locale.US);
        Currency eur = Currency.getInstance("EUR");
        Currency jpy = Currency.getInstance(Locale.JAPAN);
        System.out.println("usd=" + usd.getCurrencyCode() + "|" + usd.getNumericCode() + "|"
                + usd.getDefaultFractionDigits() + "|" + usd.getSymbol(Locale.US) + "|" + usd.getSymbol(Locale.FRANCE));
        System.out.println("eur=" + eur.getDisplayName(Locale.FRANCE) + "|"
                + eur.getSymbol(Locale.GERMANY).equals("\u20ac") + "|" + jpy.getDefaultFractionDigits());
        System.out.println("curset=" + Currency.getAvailableCurrencies().size() + "|"
                + Currency.getAvailableCurrencies().contains(usd));

        DateFormatSymbols dfs = DateFormatSymbols.getInstance(Locale.FRANCE);
        System.out.println("dfs=" + dfs.getMonths()[0] + "|" + dfs.getShortMonths()[0] + "|"
                + dfs.getWeekdays()[1] + "|" + dfs.getAmPmStrings()[0]);
        System.out.println("dfs2=" + DateFormatSymbols.getInstance(Locale.GERMANY).getMonths()[2].equals("M\u00e4rz")
                + "|" + dfs.getMonths().length + "|" + dfs.getWeekdays().length);
        DecimalFormatSymbols dec = DecimalFormatSymbols.getInstance(Locale.GERMANY);
        System.out.println("dec=" + dec.getDecimalSeparator() + "|" + dec.getGroupingSeparator()
                + "|" + dec.getCurrencySymbol().equals("\u20ac") + "|" + dec.getInternationalCurrencySymbol());
        SimpleDateFormat sdf = new SimpleDateFormat("EEEE d MMMM yyyy HH:mm", Locale.FRANCE);
        sdf.setTimeZone(TimeZone.getTimeZone("UTC"));
        System.out.println("sdf=" + sdf.format(new Date(1705320000000L)));
    }
}
