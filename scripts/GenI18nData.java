import java.io.*;
import java.nio.charset.StandardCharsets;
import java.time.*;
import java.time.zone.*;
import java.util.*;
import java.text.*;
import java.util.Currency;
import java.util.spi.LocaleNameProvider;
import sun.util.locale.provider.LocaleProviderAdapter;

/** Generates runtime/jc_localedata.h and runtime/jc_tzdata.h from JDK 21. */
public class GenI18nData {
  static final String HEADER_LOCALE =
      "/* Generated locale/currency/CLDR data from Java 21; do not edit. */\n";
  static final String HEADER_TZ =
      "/* Generated timezone database from Java 21 tzdb; do not edit. */\n";

  static String cstr(String s) {
    byte[] b = s.getBytes(StandardCharsets.UTF_8);
    StringBuilder out = new StringBuilder("\"");
    for (byte x : b) {
      int c = x & 0xff;
      if (c == '"') out.append("\\\"");
      else if (c == '\\') out.append("\\\\");
      else if (c >= 0x20 && c < 0x7f) out.append((char) c);
      else out.append(String.format("\\%03o", c));
    }
    return out.append('"').toString();
  }

  static class Pool {
    final ByteArrayOutputStream bytes = new ByteArrayOutputStream();
    final Map<String, Integer> offs = new LinkedHashMap<>();
    int intern(String s) {
      Integer old = offs.get(s);
      if (old != null) return old;
      int off = bytes.size();
      byte[] b = s.getBytes(StandardCharsets.UTF_8);
      bytes.write(b, 0, b.length);
      bytes.write(0);
      offs.put(s, off);
      return off;
    }
    void emit(PrintWriter w) {
      w.println("static const char jc_i18n_pool[] =");
      for (String s : offs.keySet()) {
        w.println(cstr(s) + " \"\\000\"");
      }
      w.println(";");
    }
  }

  static class StrGroup {
    Map<String, Integer> ids = new HashMap<>();
    List<String[]> rows = new ArrayList<>();
    int id(String[] vals) {
      String sig = String.join("\u0001", vals);
      Integer id = ids.get(sig);
      if (id != null) return id;
      id = rows.size();
      ids.put(sig, id);
      rows.add(vals);
      return id;
    }
  }

  static class DfsData {
    String[] months, shortMonths, weekdays, shortWeekdays, ampms, eras;
  }
  static class DfsGroup {
    Map<String, Integer> ids = new HashMap<>();
    List<DfsData> rows = new ArrayList<>();
    int id(DfsData d) {
      StringBuilder sig = new StringBuilder();
      for (String[] a : new String[][]{d.months, d.shortMonths, d.weekdays, d.shortWeekdays, d.ampms, d.eras}) {
        for (String s : a) sig.append(s).append('\2');
        sig.append('\1');
      }
      Integer id = ids.get(sig.toString());
      if (id != null) return id;
      id = rows.size();
      ids.put(sig.toString(), id);
      rows.add(d);
      return id;
    }
  }

  static class DecData {
    int decimalSep, groupingSep, zeroDigit, minusSign, perMill, percent, digit, patternSep,
        monetaryDecimalSep, monetaryGroupingSep;
    String currencySymbol, intlCurrencySymbol, nan, infinity, exponentSep;
  }
  static class DecGroup {
    Map<String, Integer> ids = new HashMap<>();
    List<DecData> rows = new ArrayList<>();
    int id(DecData d) {
      String sig = d.decimalSep + "\1" + d.groupingSep + "\1" + d.zeroDigit + "\1" + d.minusSign
          + "\1" + d.perMill + "\1" + d.percent + "\1" + d.digit + "\1" + d.patternSep
          + "\1" + d.monetaryDecimalSep + "\1" + d.monetaryGroupingSep + "\1"
          + d.currencySymbol + "\1" + d.intlCurrencySymbol + "\1" + d.nan + "\1"
          + d.infinity + "\1" + d.exponentSep;
      Integer id = ids.get(sig);
      if (id != null) return id;
      id = rows.size();
      ids.put(sig, id);
      rows.add(d);
      return id;
    }
  }

  static class LocaleMeta {
    String tag;
    int dfs, dec, dlang, dcountry, dscript, dvariant, dkey, dtype, curname, cursym;
    int firstDay, minDays;
  }

  static String[] arr(String[] a) { return a; }

  static void emitU32Array(PrintWriter w, String name, List<Integer> vals) {
    w.println("static const uint32_t " + name + "[] = {");
    StringBuilder line = new StringBuilder("  ");
    int col = 0;
    for (int i = 0; i < vals.size(); i++) {
      String v = Integer.toString(vals.get(i));
      if (col > 0) line.append(',');
      if (line.length() + v.length() + 2 > 110) {
        w.println(line);
        line = new StringBuilder("  ");
        col = 0;
      }
      line.append(v);
      col++;
    }
    if (line.length() > 2) w.println(line);
    w.println("};");
  }

  static void emitStringArray(PrintWriter w, String name, List<String> vals) {
    w.println("static const char *const " + name + "[] = {");
    for (String s : vals) w.println("  " + cstr(s) + ",");
    w.println("};");
  }

  static String joinCsv(String... parts) { return String.join(",", parts); }

  static void addTypes(TreeSet<String> out, String key, String... types) {
    for (String type : types) out.add(key + ":" + type);
  }

  static void genLocaleData(File outFile) throws Exception {
    Locale[] available = Locale.getAvailableLocales();
    Arrays.sort(available, (x, y) -> {
      int c = x.toLanguageTag().compareTo(y.toLanguageTag());
      if (c != 0) return c;
      c = x.getLanguage().compareTo(y.getLanguage());
      if (c != 0) return c;
      c = x.getCountry().compareTo(y.getCountry());
      if (c != 0) return c;
      c = x.getVariant().compareTo(y.getVariant());
      if (c != 0) return c;
      c = x.getScript().compareTo(y.getScript());
      if (c != 0) return c;
      return x.toString().compareTo(y.toString());
    });

    // ISO tables.
    List<String> isoLangs = new ArrayList<>(Arrays.asList(Locale.getISOLanguages()));
    Collections.sort(isoLangs);
    List<String> isoCountries = new ArrayList<>(Arrays.asList(Locale.getISOCountries()));
    Collections.sort(isoCountries);

    List<String> currencies = new ArrayList<>();
    Map<String, Currency> currencyByCode = new TreeMap<>();
    for (Currency c : Currency.getAvailableCurrencies()) {
      currencies.add(c.getCurrencyCode());
      currencyByCode.put(c.getCurrencyCode(), c);
    }
    Collections.sort(currencies);

    // Locale metadata: one entry per unique BCP-47 tag.
    TreeMap<String, Locale> localeByTag = new TreeMap<>();
    Map<String, String> rankByTag = new HashMap<>();
    TreeSet<String> dlangKeys = new TreeSet<>(isoLangs);
    TreeSet<String> dcountryKeys = new TreeSet<>(isoCountries);
    for (Locale l : available) {
      String tag = l.toLanguageTag();
      localeByTag.putIfAbsent(tag, l);
      if (!l.getLanguage().isEmpty()) dlangKeys.add(l.getLanguage());
      if (!l.getCountry().isEmpty()) dcountryKeys.add(l.getCountry());
    }
    List<String> dlangKeyList = new ArrayList<>(dlangKeys);
    List<String> dcountryKeyList = new ArrayList<>(dcountryKeys);
    TreeSet<String> scriptKeys = new TreeSet<>();
    TreeSet<String> variantKeys = new TreeSet<>();
    for (Locale l : available) {
      if (!l.getScript().isEmpty()) scriptKeys.add(l.getScript());
      if (!l.getVariant().isEmpty()) variantKeys.add(l.getVariant());
    }
    scriptKeys.addAll(Arrays.asList("Zyyy", "Zinh", "Zzzz", "Mong"));
    variantKeys.addAll(Arrays.asList("1901", "1996"));
    List<String> scriptKeyList = new ArrayList<>(scriptKeys);
    List<String> variantKeyList = new ArrayList<>(variantKeys);

    TreeSet<String> uextKeySet = new TreeSet<>(Arrays.asList(
        "ca", "co", "cu", "kf", "kn", "hc", "nu", "rg", "tz",
        "ka", "kb", "kc", "kh", "kk", "kr", "ks", "kw", "vt"));
    List<String> uextKeyList = new ArrayList<>(uextKeySet);
    TreeSet<String> uextTypeSet = new TreeSet<>();
    addTypes(uextTypeSet, "ca", "buddhist", "chinese", "coptic", "dangi", "ethioaa",
        "ethiopic", "gregory", "hebrew", "indian", "islamic", "islamic-civil",
        "islamic-rgsa", "islamic-tbla", "islamic-umalqura", "iso8601", "japanese",
        "persian", "roc");
    addTypes(uextTypeSet, "nu", "arab", "arabext", "bali", "beng", "deva", "fullwide",
        "gujr", "guru", "hanidec", "khmr", "knda", "laoo", "latn", "limb", "mlym",
        "mong", "mymr", "orya", "tamldec", "telu", "thai", "tibt");
    addTypes(uextTypeSet, "co", "big5han", "compat", "dict", "direct", "ducet", "eor",
        "gb2312", "phonebk", "phonetic", "pinyin", "reform", "search", "searchjl",
        "stroke", "trad", "unihan", "zhuyin");
    addTypes(uextTypeSet, "kf", "false", "lower", "true", "upper");
    addTypes(uextTypeSet, "kn", "false", "true");
    addTypes(uextTypeSet, "kc", "false", "true");
    addTypes(uextTypeSet, "kh", "false", "true");
    addTypes(uextTypeSet, "kk", "false", "true");
    addTypes(uextTypeSet, "kr", "false", "true");
    addTypes(uextTypeSet, "ks", "false", "true");
    addTypes(uextTypeSet, "hc", "false", "true");
    List<String> uextTypeList = new ArrayList<>(uextTypeSet);

    Pool pool = new Pool();
    pool.intern("");

    StrGroup dlang = new StrGroup();
    StrGroup dcountry = new StrGroup();
    StrGroup dscript = new StrGroup();
    StrGroup dvariant = new StrGroup();
    StrGroup dkey = new StrGroup();
    StrGroup dtype = new StrGroup();
    StrGroup curname = new StrGroup();
    StrGroup cursym = new StrGroup();
    DfsGroup dfs = new DfsGroup();
    DecGroup dec = new DecGroup();
    Map<String, LocaleMeta> metaByTag = new LinkedHashMap<>();

    LocaleNameProvider nameProvider =
        LocaleProviderAdapter.getResourceBundleBased().getLocaleNameProvider();

    // Do the expensive locale data extraction in sorted tag order.
    for (Map.Entry<String, Locale> me : localeByTag.entrySet()) {
      String tag = me.getKey();
      Locale l = me.getValue();
      LocaleMeta m = new LocaleMeta();
      m.tag = tag;

      DateFormatSymbols d = DateFormatSymbols.getInstance(l);
      DfsData dd = new DfsData();
      dd.months = Arrays.copyOf(d.getMonths(), 12);
      dd.shortMonths = Arrays.copyOf(d.getShortMonths(), 12);
      String[] wd = d.getWeekdays();
      dd.weekdays = Arrays.copyOfRange(wd, 1, 8);
      String[] swd = d.getShortWeekdays();
      dd.shortWeekdays = Arrays.copyOfRange(swd, 1, 8);
      dd.ampms = Arrays.copyOf(d.getAmPmStrings(), 2);
      dd.eras = Arrays.copyOf(d.getEras(), 2);
      m.dfs = dfs.id(dd);

      DecimalFormatSymbols ds = DecimalFormatSymbols.getInstance(l);
      DecData decd = new DecData();
      decd.decimalSep = ds.getDecimalSeparator();
      decd.groupingSep = ds.getGroupingSeparator();
      decd.zeroDigit = ds.getZeroDigit();
      decd.minusSign = ds.getMinusSign();
      decd.perMill = ds.getPerMill();
      decd.percent = ds.getPercent();
      decd.digit = ds.getDigit();
      decd.patternSep = ds.getPatternSeparator();
      decd.monetaryDecimalSep = ds.getMonetaryDecimalSeparator();
      decd.monetaryGroupingSep = ds.getMonetaryGroupingSeparator();
      decd.currencySymbol = ds.getCurrencySymbol();
      decd.intlCurrencySymbol = ds.getInternationalCurrencySymbol();
      decd.nan = ds.getNaN();
      decd.infinity = ds.getInfinity();
      decd.exponentSep = ds.getExponentSeparator();
      m.dec = dec.id(decd);

      String[] langs = new String[dlangKeyList.size()];
      for (int i = 0; i < langs.length; i++) {
        Locale q = new Locale.Builder().setLanguage(dlangKeyList.get(i)).build();
        langs[i] = q.getDisplayLanguage(l);
      }
      m.dlang = dlang.id(langs);

      String[] countries = new String[dcountryKeyList.size()];
      for (int i = 0; i < countries.length; i++) {
        Locale q = new Locale.Builder().setRegion(dcountryKeyList.get(i)).build();
        countries[i] = q.getDisplayCountry(l);
      }
      m.dcountry = dcountry.id(countries);

      String[] scripts = new String[scriptKeyList.size()];
      for (int i = 0; i < scripts.length; i++) {
        String v = nameProvider.getDisplayScript(scriptKeyList.get(i), l);
        scripts[i] = v != null ? v : "";
      }
      m.dscript = dscript.id(scripts);

      String[] variants = new String[variantKeyList.size()];
      for (int i = 0; i < variants.length; i++) {
        String v = nameProvider.getDisplayVariant(variantKeyList.get(i), l);
        variants[i] = v != null ? v : "";
      }
      m.dvariant = dvariant.id(variants);

      String[] uextKeys = new String[uextKeyList.size()];
      for (int i = 0; i < uextKeys.length; i++) {
        String v = nameProvider.getDisplayUnicodeExtensionKey(uextKeyList.get(i), l);
        uextKeys[i] = v != null ? v : "";
      }
      m.dkey = dkey.id(uextKeys);

      String[] uextTypes = new String[uextTypeList.size()];
      for (int i = 0; i < uextTypes.length; i++) {
        String pair = uextTypeList.get(i);
        int colon = pair.indexOf(':');
        String key = pair.substring(0, colon);
        String type = pair.substring(colon + 1);
        String v = nameProvider.getDisplayUnicodeExtensionType(type, key, l);
        uextTypes[i] = v != null ? v : "";
      }
      m.dtype = dtype.id(uextTypes);

      String[] names = new String[currencies.size()];
      String[] syms = new String[currencies.size()];
      for (int i = 0; i < currencies.size(); i++) {
        Currency c = currencyByCode.get(currencies.get(i));
        names[i] = c.getDisplayName(l);
        syms[i] = c.getSymbol(l);
      }
      m.curname = curname.id(names);
      m.cursym = cursym.id(syms);

      Calendar cal = Calendar.getInstance(l);
      m.firstDay = cal.getFirstDayOfWeek();
      m.minDays = cal.getMinimalDaysInFirstWeek();
      metaByTag.put(tag, m);
    }

    // ISO3 and country-currency mappings.
    TreeMap<String, String> iso3Lang = new TreeMap<>();
    for (String code : isoLangs) {
      Locale l = new Locale.Builder().setLanguage(code).build();
      try { iso3Lang.put(code, l.getISO3Language()); } catch (MissingResourceException ignored) {}
    }
    TreeMap<String, String> iso3Country = new TreeMap<>();
    for (String code : isoCountries) {
      Locale l = new Locale.Builder().setRegion(code).build();
      try { iso3Country.put(code, l.getISO3Country()); } catch (MissingResourceException ignored) {}
    }
    TreeMap<String, String> countryCur = new TreeMap<>();
    for (String code : isoCountries) {
      Locale l = new Locale.Builder().setRegion(code).build();
      try {
        Currency cur = Currency.getInstance(l);
        if (cur != null) countryCur.put(code, cur.getCurrencyCode());
      } catch (IllegalArgumentException ignored) {}
    }

    // Assign pool offsets for all category data, after dedup.
    List<Integer> dlangVals = new ArrayList<>();
    for (String[] row : dlang.rows)
      for (String s : row) dlangVals.add(pool.intern(s));
    List<Integer> dcountryVals = new ArrayList<>();
    for (String[] row : dcountry.rows)
      for (String s : row) dcountryVals.add(pool.intern(s));
    List<Integer> curnameVals = new ArrayList<>();
    for (String[] row : curname.rows)
      for (String s : row) curnameVals.add(pool.intern(s));
    List<Integer> cursymVals = new ArrayList<>();
    for (String[] row : cursym.rows)
      for (String s : row) cursymVals.add(pool.intern(s));

    List<Integer> monthVals = new ArrayList<>();
    List<Integer> weekdayVals = new ArrayList<>();
    List<Integer> ampmVals = new ArrayList<>();
    List<Integer> eraVals = new ArrayList<>();
    for (DfsData d : dfs.rows) {
      for (String s : d.months) monthVals.add(pool.intern(s));
      for (String s : d.shortMonths) monthVals.add(pool.intern(s));
      for (String s : d.weekdays) weekdayVals.add(pool.intern(s));
      for (String s : d.shortWeekdays) weekdayVals.add(pool.intern(s));
      for (String s : d.ampms) ampmVals.add(pool.intern(s));
      for (String s : d.eras) eraVals.add(pool.intern(s));
    }
    List<int[]> decRows = new ArrayList<>();
    for (DecData d : dec.rows) {
      decRows.add(new int[]{
          d.decimalSep, d.groupingSep, d.zeroDigit, d.minusSign, d.perMill, d.percent,
          d.digit, d.patternSep, d.monetaryDecimalSep, d.monetaryGroupingSep,
          pool.intern(d.currencySymbol), pool.intern(d.intlCurrencySymbol),
          pool.intern(d.nan), pool.intern(d.infinity), pool.intern(d.exponentSep)
      });
    }

    List<Integer> dscriptVals = new ArrayList<>();
    for (String[] row : dscript.rows)
      for (String s : row) dscriptVals.add(pool.intern(s));
    List<Integer> dvariantVals = new ArrayList<>();
    for (String[] row : dvariant.rows)
      for (String s : row) dvariantVals.add(pool.intern(s));
    List<Integer> dkeyVals = new ArrayList<>();
    for (String[] row : dkey.rows)
      for (String s : row) dkeyVals.add(pool.intern(s));
    List<Integer> dtypeVals = new ArrayList<>();
    for (String[] row : dtype.rows)
      for (String s : row) dtypeVals.add(pool.intern(s));

    try (PrintWriter w = new PrintWriter(new BufferedWriter(new OutputStreamWriter(
        new FileOutputStream(outFile), StandardCharsets.UTF_8)))) {
      w.print(HEADER_LOCALE);
      w.println("#ifndef JC_LOCALEDATA_H");
      w.println("#define JC_LOCALEDATA_H");
      w.println();
      w.println("typedef struct { const char *tag; const char *lang; const char *country; const char *variant; const char *script; const char *key; } jc_locale_entry;");
      w.println("typedef struct { const char *loc; const char *key; const char *val; } jc_lstr_row;");
      w.println("typedef struct { const char *loc; const char *code; int32_t numeric; int32_t fraction; } jc_currency_entry;");
      w.println("typedef struct { int32_t decimal_sep, grouping_sep, zero_digit, minus_sign, per_mill, percent, digit, pattern_sep, monetary_decimal_sep, monetary_grouping_sep; uint32_t currency_symbol, intl_currency_symbol, nan, infinity, exponent_sep; } jc_decsym_row;");
      w.println("typedef struct { const char *tag; uint16_t dfs, dec, dlang, dcountry, dscript, dvariant, dkey, dtype, curname, cursym; uint8_t first_day, min_days; } jc_locale_data_entry;");
      w.println();

      pool.emit(w);
      w.println();

      w.println("static const jc_locale_entry jc_locale_entries[] = {");
      for (Locale l : available) {
        w.println("  {" + cstr(l.toLanguageTag()) + "," + cstr(l.getLanguage()) + ","
            + cstr(l.getCountry()) + "," + cstr(l.getVariant()) + ","
            + cstr(l.getScript()) + "," + cstr(l.toLanguageTag()) + "},");
      }
      w.println("};");
      w.println("static const int32_t jc_locale_entry_count = " + available.length + ";");
      w.println();

      w.println("static const jc_locale_data_entry jc_locale_data[] = {");
      for (LocaleMeta m : metaByTag.values()) {
        w.println("  {" + cstr(m.tag) + "," + m.dfs + "," + m.dec + "," + m.dlang + ","
            + m.dcountry + "," + m.dscript + "," + m.dvariant + "," + m.dkey + ","
            + m.dtype + "," + m.curname + "," + m.cursym + "," + m.firstDay + ","
            + m.minDays + "},");
      }
      w.println("};");
      w.println("static const int32_t jc_locale_data_count = " + metaByTag.size() + ";");
      w.println();

      emitStringArray(w, "jc_iso_langs", isoLangs);
      w.println("static const int32_t jc_iso_langs_count = " + isoLangs.size() + ";");
      emitStringArray(w, "jc_iso_countries", isoCountries);
      w.println("static const int32_t jc_iso_countries_count = " + isoCountries.size() + ";");
      emitStringArray(w, "jc_dlang_keys", dlangKeyList);
      w.println("static const int32_t jc_dlang_keys_count = " + dlangKeyList.size() + ";");
      emitStringArray(w, "jc_dcountry_keys", dcountryKeyList);
      w.println("static const int32_t jc_dcountry_keys_count = " + dcountryKeyList.size() + ";");
      emitStringArray(w, "jc_dscript_keys", scriptKeyList);
      w.println("static const int32_t jc_dscript_keys_count = " + scriptKeyList.size() + ";");
      emitStringArray(w, "jc_dvariant_keys", variantKeyList);
      w.println("static const int32_t jc_dvariant_keys_count = " + variantKeyList.size() + ";");
      emitStringArray(w, "jc_uext_keys", uextKeyList);
      w.println("static const int32_t jc_uext_keys_count = " + uextKeyList.size() + ";");
      emitStringArray(w, "jc_uext_type_keys", uextTypeList);
      w.println("static const int32_t jc_uext_type_keys_count = " + uextTypeList.size() + ";");
      w.println();

      w.println("static const jc_lstr_row jc_iso3lang_rows[] = {");
      for (Map.Entry<String, String> e : iso3Lang.entrySet())
        w.println("  {" + cstr(e.getKey()) + ",\"\", " + cstr(e.getValue()) + "},");
      w.println("};");
      w.println("static const int32_t jc_iso3lang_rows_count = " + iso3Lang.size() + ";");
      w.println("static const jc_lstr_row jc_iso3country_rows[] = {");
      for (Map.Entry<String, String> e : iso3Country.entrySet())
        w.println("  {" + cstr(e.getKey()) + ",\"\", " + cstr(e.getValue()) + "},");
      w.println("};");
      w.println("static const int32_t jc_iso3country_rows_count = " + iso3Country.size() + ";");
      w.println("static const jc_lstr_row jc_countrycur_rows[] = {");
      for (Map.Entry<String, String> e : countryCur.entrySet())
        w.println("  {" + cstr(e.getKey()) + ",\"\", " + cstr(e.getValue()) + "},");
      w.println("};");
      w.println("static const int32_t jc_countrycur_rows_count = " + countryCur.size() + ";");
      w.println();

      w.println("static const jc_currency_entry jc_currencies[] = {");
      for (String code : currencies) {
        Currency c = currencyByCode.get(code);
        w.println("  {\"\", " + cstr(code) + "," + c.getNumericCode() + ","
            + c.getDefaultFractionDigits() + "},");
      }
      w.println("};");
      w.println("static const int32_t jc_currency_count = " + currencies.size() + ";");
      w.println();

      w.println("static const int32_t jc_dlang_group_count = " + dlang.rows.size() + ";");
      emitU32Array(w, "jc_dlang_vals", dlangVals);
      w.println("static const int32_t jc_dcountry_group_count = " + dcountry.rows.size() + ";");
      emitU32Array(w, "jc_dcountry_vals", dcountryVals);
      w.println("static const int32_t jc_dscript_group_count = " + dscript.rows.size() + ";");
      emitU32Array(w, "jc_dscript_vals", dscriptVals);
      w.println("static const int32_t jc_dvariant_group_count = " + dvariant.rows.size() + ";");
      emitU32Array(w, "jc_dvariant_vals", dvariantVals);
      w.println("static const int32_t jc_dkey_group_count = " + dkey.rows.size() + ";");
      emitU32Array(w, "jc_dkey_vals", dkeyVals);
      w.println("static const int32_t jc_dtype_group_count = " + dtype.rows.size() + ";");
      emitU32Array(w, "jc_dtype_vals", dtypeVals);
      w.println("static const int32_t jc_curname_group_count = " + curname.rows.size() + ";");
      emitU32Array(w, "jc_curname_vals", curnameVals);
      w.println("static const int32_t jc_cursym_group_count = " + cursym.rows.size() + ";");
      emitU32Array(w, "jc_cursym_vals", cursymVals);
      w.println("static const int32_t jc_dfs_group_count = " + dfs.rows.size() + ";");
      emitU32Array(w, "jc_month_vals", monthVals);
      emitU32Array(w, "jc_weekday_vals", weekdayVals);
      emitU32Array(w, "jc_ampm_vals", ampmVals);
      emitU32Array(w, "jc_era_vals", eraVals);
      w.println();

      w.println("static const jc_decsym_row jc_decsym[] = {");
      for (int[] r : decRows) {
        w.println("  {" + joinInts(r) + "},");
      }
      w.println("};");
      w.println("static const int32_t jc_decsym_count = " + decRows.size() + ";");
      w.println();
      w.println("#endif");
    }
  }

  static String joinInts(int[] a) {
    StringBuilder sb = new StringBuilder();
    for (int i = 0; i < a.length; i++) {
      if (i > 0) sb.append(',');
      sb.append(a[i]);
    }
    return sb.toString();
  }

  // ---------------------------------------------------------------- timezone

  static int offsetOf(ZoneOffset o) { return o.getTotalSeconds(); }

  static int posixDow(DayOfWeek d) { return d.getValue() % 7; }

  static void genTzData(File outFile) throws Exception {
    String[] ids = TimeZone.getAvailableIDs();
    Arrays.sort(ids);

    Class<?> ziClass = Class.forName("sun.util.calendar.ZoneInfo");
    java.lang.reflect.Field fTrans = ziClass.getDeclaredField("transitions");
    java.lang.reflect.Field fOffsets = ziClass.getDeclaredField("offsets");
    java.lang.reflect.Field fParams = ziClass.getDeclaredField("simpleTimeZoneParams");
    fTrans.setAccessible(true);
    fOffsets.setAccessible(true);
    fParams.setAccessible(true);

    TreeMap<String, Integer> abbrIdx = new TreeMap<>();
    List<String> abbrs = new ArrayList<>();
    List<int[]> types = new ArrayList<>();
    List<long[]> transitions = new ArrayList<>();
    List<int[]> rules = new ArrayList<>();
    List<String[]> zones = new ArrayList<>();

    for (String id : ids) {
      TimeZone tz = TimeZone.getTimeZone(id);
      int raw = tz.getRawOffset() / 1000;
      int dstSave = tz.getDSTSavings() / 1000;
      String stdName = tz.getDisplayName(false, TimeZone.LONG, Locale.US);
      String dstName = tz.getDisplayName(true, TimeZone.LONG, Locale.US);
      String stdShort = tz.getDisplayName(false, TimeZone.SHORT, Locale.US);
      String dstShort = tz.getDisplayName(true, TimeZone.SHORT, Locale.US);

      Integer initAi = abbrIdx.get(stdShort);
      if (initAi == null) { initAi = abbrs.size(); abbrs.add(stdShort); abbrIdx.put(stdShort, initAi); }
      int typeIndex = types.size();
      types.add(new int[]{raw, 0, initAi});

      long[] jtrans = (long[]) fTrans.get(tz);
      int[] joffs = (int[]) fOffsets.get(tz);
      int[] params = (int[]) fParams.get(tz);

      int transStart = transitions.size();
      int transCount = 0;
      if (jtrans != null) {
        for (long val : jtrans) {
          long atMs = val >> 12;
          int offIdx = (int) (val & 0xfL);
          int dstIdx = (int) ((val >>> 4) & 0xfL);
          int offMs = joffs[offIdx];
          int saveMs = dstIdx != 0 ? joffs[dstIdx] : 0;
          int dst = dstIdx != 0 ? 1 : 0;
          String ab = dst == 1 ? dstShort : stdShort;
          Integer ai = abbrIdx.get(ab);
          if (ai == null) { ai = abbrs.size(); abbrs.add(ab); abbrIdx.put(ab, ai); }
          transitions.add(new long[]{atMs / 1000, offMs / 1000, dst, ai, saveMs / 1000});
          transCount++;
        }
      }

      int ruleStart = -1, ruleEnd = -1;
      if (params != null && params.length >= 10) {
        int[][] rr = new int[2][];
        for (int k = 0; k < 2; k++) {
          int base = k * 5;
          int month = params[base] + 1;
          int day = params[base + 1];
          int dowCode = params[base + 2];
          int dow;
          if (dowCode == 0) {
            dow = -1;
          } else if (dowCode > 0) {
            dow = dowCode - 1;
            day = -1;
          } else {
            dow = (-dowCode) - 1;
          }
          int secs = params[base + 3] / 1000;
          int timeDef = params[base + 4];
          rr[k] = new int[]{month, day, dow, secs, timeDef, 0};
        }
        ruleStart = rules.size();
        rules.add(rr[0]);
        ruleEnd = rules.size();
        rules.add(rr[1]);
      }

      zones.add(new String[]{
          id, Integer.toString(transStart), Integer.toString(transCount),
          Integer.toString(typeIndex), Integer.toString(raw), Integer.toString(dstSave),
          Integer.toString(ruleStart), Integer.toString(ruleEnd),
          stdName, dstName, stdShort, dstShort
      });
    }

    try (PrintWriter w = new PrintWriter(new BufferedWriter(new OutputStreamWriter(
        new FileOutputStream(outFile), StandardCharsets.UTF_8)))) {
      w.print(HEADER_TZ);
      w.println("#ifndef JC_TZDATA_H");
      w.println("#define JC_TZDATA_H");
      w.println();
      w.println("typedef struct { int64_t at; int32_t off; int32_t dst; int32_t abbr; int32_t save; } jc_tz_trans_data;");
      w.println("typedef struct { int32_t off; int32_t dst; int32_t abbr; } jc_tz_type_data;");
      w.println("typedef struct { int32_t month; int32_t day; int32_t dow; int32_t secs; int32_t time_def; int32_t end_of_day; } jc_tz_rule_data;");
      w.println("typedef struct { const char *id; int32_t trans_start; int32_t trans_count; int32_t type; int32_t raw_offset; int32_t dst_savings; int32_t rule_start; int32_t rule_end; const char *std_name; const char *dst_name; const char *std_short; const char *dst_short; } jc_tz_zone_data;");
      w.println();
      w.println("static const char *const jc_tz_abbrs[] = {");
      for (String a : abbrs) w.println("  " + cstr(a) + ",");
      w.println("  0");
      w.println("};");
      w.println("static const jc_tz_type_data jc_tz_types[] = {");
      for (int[] t : types) w.println("  {" + joinInts(t) + "},");
      w.println("};");
      w.println("static const jc_tz_trans_data jc_tz_trans[] = {");
      for (long[] t : transitions) {
        w.println("  {" + t[0] + "," + t[1] + "," + t[2] + "," + t[3] + "," + t[4] + "},");
      }
      w.println("};");
      if (transitions.isEmpty()) w.println("static const int32_t jc_tz_trans_dummy = 0;");
      w.println("static const jc_tz_rule_data jc_tz_rules[] = {");
      for (int[] r : rules) w.println("  {" + joinInts(r) + "},");
      if (rules.isEmpty()) w.println("  {0,0,0,0,0,0}");
      w.println("};");
      w.println("static const jc_tz_zone_data jc_tz_zones[] = {");
      for (String[] z : zones) {
        w.println("  {" + cstr(z[0]) + "," + z[1] + "," + z[2] + "," + z[3] + "," + z[4]
            + "," + z[5] + "," + z[6] + "," + z[7] + "," + cstr(z[8]) + "," + cstr(z[9])
            + "," + cstr(z[10]) + "," + cstr(z[11]) + "},");
      }
      w.println("};");
      w.println("static const int32_t jc_tz_zone_count = " + zones.size() + ";");
      w.println();
      w.println("#endif");
    }
  }

  public static void main(String[] args) throws Exception {
    File runtime = new File(args.length > 0 ? args[0] : "runtime");
    genLocaleData(new File(runtime, "jc_localedata.h"));
    genTzData(new File(runtime, "jc_tzdata.h"));
  }
}
