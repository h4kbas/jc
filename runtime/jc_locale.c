/* Locale, Currency, CLDR data, ResourceBundle, Collator and BreakIterator. */
#include "jc.h"
#include "jc_localedata.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ helpers */

static jc_string *as_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

static int64_t str_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t str_cstr(const char *b) { return str_new(b, (int32_t)strlen(b)); }

static char *to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = as_str(s);
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = '\0';
  return out;
}

static int ci_cmp(const char *a, const char *b) {
  while (*a && *b) {
    int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
    if (ca != cb) return ca - cb;
    a++; b++;
  }
  return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int64_t lower_ascii(const char *s) {
  size_t n = strlen(s);
  char *b = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) b[i] = (char)tolower((unsigned char)s[i]);
  b[n] = '\0';
  return str_new(b, (int32_t)n);
}

static int64_t upper_ascii(const char *s) {
  size_t n = strlen(s);
  char *b = (char *)GC_MALLOC(n + 1);
  for (size_t i = 0; i < n; i++) b[i] = (char)toupper((unsigned char)s[i]);
  b[n] = '\0';
  return str_new(b, (int32_t)n);
}

static int64_t lower_str_ascii(int64_t s) {
  if (s == 0) return 0;
  return lower_ascii(to_utf8(s));
}

static int64_t upper_str_ascii(int64_t s) {
  if (s == 0) return 0;
  return upper_ascii(to_utf8(s));
}

static int64_t strcat2(const char *a, const char *b) {
  size_t na = strlen(a), nb = strlen(b);
  char *buf = (char *)GC_MALLOC(na + nb + 1);
  memcpy(buf, a, na);
  memcpy(buf + na, b, nb + 1);
  return str_new(buf, (int32_t)(na + nb));
}

static int64_t strcat3(const char *a, const char *b, const char *c) {
  size_t na = strlen(a), nb = strlen(b), nc = strlen(c);
  char *buf = (char *)GC_MALLOC(na + nb + nc + 1);
  memcpy(buf, a, na);
  memcpy(buf + na, b, nb);
  memcpy(buf + na + nb, c, nc + 1);
  return str_new(buf, (int32_t)(na + nb + nc));
}

/* ------------------------------------------------------------ CLDR tables */

static const char *pool_str(uint32_t off) { return jc_i18n_pool + off; }

static const jc_lstr_row *lstr_find(const jc_lstr_row *rows, int32_t count,
                                    const char *loc, const char *key) {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(loc, rows[mid].loc);
    if (c == 0) c = strcmp(key, rows[mid].key);
    if (c == 0) return &rows[mid];
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return NULL;
}

static int32_t iso_lang_index(const char *lang) {
  int lo = 0, hi = jc_dlang_keys_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(lang, jc_dlang_keys[mid]);
    if (c == 0) return mid;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return -1;
}

static int32_t iso_country_index(const char *country) {
  int lo = 0, hi = jc_dcountry_keys_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(country, jc_dcountry_keys[mid]);
    if (c == 0) return mid;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return -1;
}

static int32_t str_keys_index(const char *key, const char *const *keys, int32_t count) {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(key, keys[mid]);
    if (c == 0) return mid;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return -1;
}

static int32_t currency_index(const char *code) {
  int lo = 0, hi = jc_currency_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(code, jc_currencies[mid].code);
    if (c == 0) return mid;
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return -1;
}

static const jc_locale_data_entry *locale_data_find_tag(const char *tag) {
  int lo = 0, hi = jc_locale_data_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(tag, jc_locale_data[mid].tag);
    if (c == 0) return &jc_locale_data[mid];
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return NULL;
}

static const jc_locale_data_entry *locale_data_for(int64_t locale) {
  if (locale == 0) locale = jc_locale_getDefault();
  char *tag = to_utf8(jc_locale_toLanguageTag(locale));
  const jc_locale_data_entry *e = locale_data_find_tag(tag);
  if (e != NULL) return e;

  /* Drop Unicode/private extensions before falling back to language data. */
  char base[1024];
  snprintf(base, sizeof base, "%s", tag);
  char *ext = strstr(base, "-u-");
  if (ext == NULL) ext = strstr(base, "-x-");
  if (ext != NULL) {
    *ext = '\0';
    e = locale_data_find_tag(base);
    if (e != NULL) return e;
  }

  char *lang = to_utf8(jc_locale_getLanguage(locale));
  char *script = to_utf8(jc_locale_getScript(locale));
  char *country = to_utf8(jc_locale_getCountry(locale));
  char cand[512];
  if (script[0] != '\0' && country[0] != '\0') {
    snprintf(cand, sizeof cand, "%s-%s-%s", lang, script, country);
    e = locale_data_find_tag(cand);
    if (e != NULL) return e;
  }
  if (script[0] != '\0') {
    snprintf(cand, sizeof cand, "%s-%s", lang, script);
    e = locale_data_find_tag(cand);
    if (e != NULL) return e;
  }
  if (country[0] != '\0') {
    snprintf(cand, sizeof cand, "%s-%s", lang, country);
    e = locale_data_find_tag(cand);
    if (e != NULL) return e;
  }
  if (lang[0] != '\0') {
    e = locale_data_find_tag(lang);
    if (e != NULL) return e;
  }
  e = locale_data_find_tag("en");
  if (e != NULL) return e;
  e = locale_data_find_tag("en-US");
  if (e != NULL) return e;
  return &jc_locale_data[0];
}

int64_t jc_cldr_month_name(int64_t locale, int month, int style) {
  if (month < 0 || month > 11) return str_cstr("");
  const jc_locale_data_entry *e = locale_data_for(locale);
  uint32_t off = jc_month_vals[(int32_t)e->dfs * 24 + (style == 1 ? 12 : 0) + month];
  return str_cstr(pool_str(off));
}

int64_t jc_cldr_weekday_name(int64_t locale, int weekday, int style) {
  if (weekday < 0 || weekday > 6) return str_cstr("");
  const jc_locale_data_entry *e = locale_data_for(locale);
  uint32_t off = jc_weekday_vals[(int32_t)e->dfs * 14 + (style == 1 ? 7 : 0) + weekday];
  return str_cstr(pool_str(off));
}

int64_t jc_cldr_ampm(int64_t locale, int idx) {
  if (idx != 0 && idx != 1) idx = 0;
  const jc_locale_data_entry *e = locale_data_for(locale);
  uint32_t off = jc_ampm_vals[(int32_t)e->dfs * 2 + idx];
  return str_cstr(pool_str(off));
}

int64_t jc_cldr_era(int64_t locale, int idx) {
  if (idx != 0 && idx != 1) idx = 0;
  const jc_locale_data_entry *e = locale_data_for(locale);
  uint32_t off = jc_era_vals[(int32_t)e->dfs * 2 + idx];
  return str_cstr(pool_str(off));
}

int32_t jc_cldr_first_day(int64_t locale) {
  return locale_data_for(locale)->first_day;
}

int32_t jc_cldr_min_days(int64_t locale) {
  return locale_data_for(locale)->min_days;
}

/* ------------------------------------------------------------ BCP 47 helpers */

static int ascii_alpha(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int ascii_digit(char c) { return c >= '0' && c <= '9'; }

static int ascii_alnum(char c) { return ascii_alpha(c) || ascii_digit(c); }

static int all_alpha(const char *s) {
  for (; *s; s++) if (!ascii_alpha(*s)) return 0;
  return 1;
}

static int all_alnum(const char *s) {
  for (; *s; s++) if (!ascii_alnum(*s)) return 0;
  return 1;
}

static int all_digit(const char *s) {
  for (; *s; s++) if (!ascii_digit(*s)) return 0;
  return 1;
}

static int valid_language(const char *s) {
  size_t n = strlen(s);
  return n >= 2 && n <= 8 && all_alpha(s);
}

static int valid_extlang(const char *s) {
  return strlen(s) == 3 && all_alpha(s);
}

static int valid_script(const char *s) {
  return strlen(s) == 4 && all_alpha(s);
}

static int valid_region(const char *s) {
  size_t n = strlen(s);
  return (n == 2 && all_alpha(s)) || (n == 3 && all_digit(s));
}

static int valid_variant(const char *s) {
  size_t n = strlen(s);
  if (n >= 5 && n <= 8) return all_alnum(s);
  if (n == 4) return ascii_digit(s[0]) && ascii_alnum(s[1]) && ascii_alnum(s[2]) && ascii_alnum(s[3]);
  return 0;
}

static int valid_extension_singleton(const char *s) {
  return strlen(s) == 1 && ascii_alpha(s[0]) && s[0] != 'x' && s[0] != 'X';
}

static int valid_extension_subtag(const char *s) {
  size_t n = strlen(s);
  return n >= 2 && n <= 8 && all_alnum(s);
}

static int valid_private_prefix(const char *s) {
  return strlen(s) == 1 && (s[0] == 'x' || s[0] == 'X');
}

static int valid_private_subtag(const char *s) {
  size_t n = strlen(s);
  return n >= 1 && n <= 8 && all_alnum(s);
}

static void copy_bounded(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  size_t n = strlen(src);
  if (n >= cap) n = cap - 1;
  memcpy(dst, src, n);
  dst[n] = '\0';
}

static void copy_lower(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  size_t i = 0;
  for (; src[i] && i + 1 < cap; i++) dst[i] = (char)tolower((unsigned char)src[i]);
  dst[i] = '\0';
}

static void copy_upper(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  size_t i = 0;
  for (; src[i] && i + 1 < cap; i++) dst[i] = (char)toupper((unsigned char)src[i]);
  dst[i] = '\0';
}

static void copy_title(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  size_t i = 0;
  for (; src[i] && i + 1 < cap; i++) {
    unsigned char c = (unsigned char)src[i];
    dst[i] = (char)(i == 0 ? toupper(c) : tolower(c));
  }
  dst[i] = '\0';
}

static void append_piece(char *dst, size_t cap, char sep, const char *src) {
  if (cap == 0) return;
  size_t n = strlen(dst);
  if (sep != '\0' && n > 0 && n + 1 < cap) dst[n++] = sep;
  size_t m = strlen(src);
  if (n + m >= cap) m = cap > n ? cap - n - 1 : 0;
  memcpy(dst + n, src, m);
  dst[n + m] = '\0';
}

typedef struct jc_tag_parts {
  char lang[32];
  char script[32];
  char region[32];
  char variant[256];
  char ext[512];
  int error;
  int error_index;
  char error_subtag[64];
} jc_tag_parts;

static const char *legacy_language_tag(const char *s) {
  static const char *const rows[][2] = {
    {"art-lojban", "jbo"}, {"cel-gaulish", "xtg-x-cel-gaulish"},
    {"en-gb-oed", "en-gb-x-oed"}, {"i-ami", "ami"}, {"i-bnn", "bnn"},
    {"i-default", "en-x-i-default"}, {"i-enochian", "und-x-i-enochian"},
    {"i-hak", "hak"}, {"i-klingon", "tlh"}, {"i-lux", "lb"},
    {"i-mingo", "see-x-i-mingo"}, {"i-navajo", "nv"}, {"i-pwn", "pwn"},
    {"i-tao", "tao"}, {"i-tay", "tay"}, {"i-tsu", "tsu"},
    {"no-bok", "nb"}, {"no-nyn", "nn"}, {"sgn-be-fr", "sfb"},
    {"sgn-be-nl", "vgt"}, {"sgn-ch-de", "sgg"}, {"zh-guoyu", "cmn"},
    {"zh-hakka", "hak"}, {"zh-min", "nan-x-zh-min"}, {"zh-min-nan", "nan"},
    {"zh-xiang", "hsn"}, {NULL, NULL}
  };
  for (int i = 0; rows[i][0] != NULL; i++) {
    if (ci_cmp(s, rows[i][0]) == 0) return rows[i][1];
  }
  return NULL;
}

static void set_tag_error(jc_tag_parts *out, int index, const char *subtag) {
  out->error = 1;
  out->error_index = index;
  copy_bounded(out->error_subtag, sizeof out->error_subtag, subtag ? subtag : "");
}

static int token_offset(char *const *toks, int index) {
  int off = 0;
  for (int i = 0; i < index; i++) off += (int)strlen(toks[i]) + 1;
  return off;
}

/* parse_language_tag applies the BCP 47 syntax checks used by Locale's
 * forLanguageTag/Builder. On an ill-formed subtag it stops at that subtag,
 * retaining any fields already parsed (the caller ignores the error for
 * Locale.forLanguageTag and raises it for Locale.Builder). */
static void parse_language_tag(const char *input, jc_tag_parts *out) {
  memset(out, 0, sizeof *out);
  if (input == NULL || input[0] == '\0') return;
  const char *mapped = legacy_language_tag(input);
  const char *src = mapped != NULL ? mapped : input;
  size_t srclen = strlen(src);
  if (srclen >= 1024) {
    set_tag_error(out, 0, src);
    return;
  }
  char work[1024];
  memcpy(work, src, srclen + 1);
  char *toks[64];
  int nt = 0;
  char *p = work;
  for (;;) {
    if (nt >= 64) {
      set_tag_error(out, (int)(p - work), p);
      return;
    }
    char *dash = strchr(p, '-');
    if (dash != NULL) *dash = '\0';
    toks[nt++] = p;
    if (dash == NULL) break;
    p = dash + 1;
  }

  int i = 0;
  int have_lang = 0;
  char primary[32] = "";
  char first_extlang[32] = "";
  if (i < nt && valid_language(toks[i])) {
    have_lang = 1;
    copy_lower(primary, sizeof primary, toks[i]);
    i++;
    int extlangs = 0;
    while (i < nt && extlangs < 3 && valid_extlang(toks[i])) {
      if (extlangs == 0) copy_lower(first_extlang, sizeof first_extlang, toks[i]);
      extlangs++;
      i++;
    }
    if (i < nt && valid_script(toks[i])) {
      copy_title(out->script, sizeof out->script, toks[i]);
      i++;
    }
    if (i < nt && valid_region(toks[i])) {
      copy_upper(out->region, sizeof out->region, toks[i]);
      i++;
    }
    while (i < nt && valid_variant(toks[i])) {
      append_piece(out->variant, sizeof out->variant, '_', toks[i]);
      i++;
    }
    while (i < nt && valid_extension_singleton(toks[i])) {
      int j = i + 1;
      while (j < nt && valid_extension_subtag(toks[j])) j++;
      if (j == i + 1) {
        set_tag_error(out, token_offset(toks, i), toks[i]);
        goto finish;
      }
      char item[32];
      item[0] = (char)tolower((unsigned char)toks[i][0]);
      item[1] = '\0';
      append_piece(out->ext, sizeof out->ext, '-', item);
      for (int k = i + 1; k < j; k++) {
        copy_lower(item, sizeof item, toks[k]);
        append_piece(out->ext, sizeof out->ext, '-', item);
      }
      i = j;
    }
  }
  if (i < nt && valid_private_prefix(toks[i])) {
    int j = i + 1;
    while (j < nt && valid_private_subtag(toks[j])) j++;
    if (j == i + 1) {
      set_tag_error(out, token_offset(toks, i), toks[i]);
      goto finish;
    }
    int lvariant_idx = -1;
    if (i + 2 < j && ci_cmp(toks[i + 1], "lvariant") == 0) lvariant_idx = i + 2;
    append_piece(out->ext, sizeof out->ext, '-', "x");
    for (int k = i + 1; k < j; k++) {
      char item[32];
      if (k == lvariant_idx) {
        copy_bounded(item, sizeof item, toks[k]);
        if (out->variant[0] == '\0')
          copy_bounded(out->variant, sizeof out->variant, toks[k]);
      } else {
        copy_lower(item, sizeof item, toks[k]);
      }
      append_piece(out->ext, sizeof out->ext, '-', item);
    }
    i = j;
  }
  if (i < nt) set_tag_error(out, token_offset(toks, i), toks[i]);

finish:
  if (have_lang) {
    if (first_extlang[0] != '\0') copy_bounded(out->lang, sizeof out->lang, first_extlang);
    else if (strcmp(primary, "und") != 0) copy_bounded(out->lang, sizeof out->lang, primary);
  }
  if (out->script[0] == '\0' && out->ext[0] == '\0') {
    if (strcmp(out->lang, "ja") == 0 && strcmp(out->region, "JP") == 0 &&
        strcmp(out->variant, "JP") == 0) {
      copy_bounded(out->ext, sizeof out->ext, "u-ca-japanese");
    } else if (strcmp(out->lang, "th") == 0 && strcmp(out->region, "TH") == 0 &&
               strcmp(out->variant, "TH") == 0) {
      copy_bounded(out->ext, sizeof out->ext, "u-nu-thai");
    }
  }
}

static int validate_variants(const char *variant, size_t *bad_index) {
  const char *p = variant;
  if (p[0] == '\0') return 1;
  while (*p) {
    const char *end = strchr(p, '_');
    size_t n = end != NULL ? (size_t)(end - p) : strlen(p);
    char buf[32];
    if (n == 0 || n >= sizeof buf) {
      *bad_index = (size_t)(p - variant);
      return 0;
    }
    memcpy(buf, p, n);
    buf[n] = '\0';
    if (!valid_variant(buf)) {
      *bad_index = (size_t)(p - variant);
      return 0;
    }
    if (end == NULL) break;
    p = end + 1;
  }
  return 1;
}

static void throw_illformed_at(const char *what, const char *value, int index) {
  char buf[256];
  snprintf(buf, sizeof buf, "Ill-formed %s: %s [at index %d]", what, value ? value : "", index);
  jc_throw_class(jc_class_for_name("java/util/IllformedLocaleException"), buf);
}

static void throw_illformed(const char *what, const char *value) {
  throw_illformed_at(what, value, 0);
}

/* ------------------------------------------------------------ Locale */

typedef struct jc_locale_state {
  int64_t lang;
  int64_t country;
  int64_t variant;
  int64_t script;
  int64_t ext;
} jc_locale_state;

static int64_t g_default_locale;
static int64_t g_default_display;
static int64_t g_default_format;
static int64_t g_default_alias;
static jc_locale_state *g_locale_root_state;
static int64_t g_locale_consts[32];
static int g_locale_consts_ready;

static jc_locale_state *locale_state(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_locale_state *l = *(jc_locale_state **)((char *)(intptr_t)o + 8);
  if (l == NULL) {
    l = (jc_locale_state *)GC_MALLOC(sizeof(jc_locale_state));
    l->lang = str_cstr("");
    l->country = str_cstr("");
    l->variant = str_cstr("");
    l->script = str_cstr("");
    l->ext = str_cstr("");
    *(jc_locale_state **)((char *)(intptr_t)o + 8) = l;
  }
  return l;
}

static int64_t locale_alloc(void) {
  jc_class *k = jc_class_for_name("java/util/Locale");
  jc_object *o = (jc_object *)jc_alloc(k);
  return (int64_t)(intptr_t)o;
}

static int64_t locale_from_parts_ext(const char *lang, const char *country,
                                     const char *variant, const char *script,
                                     const char *ext, int normalize) {
  int64_t o = locale_alloc();
  jc_locale_state *l = locale_state(o);
  l->lang = normalize ? lower_ascii(lang ? lang : "") : str_cstr(lang ? lang : "");
  l->country = normalize ? upper_ascii(country ? country : "") : str_cstr(country ? country : "");
  l->variant = str_cstr(variant ? variant : "");
  l->ext = str_cstr(ext ? ext : "");
  if (script != NULL && script[0] != '\0') {
    char sbuf[32];
    size_t sn = strlen(script);
    if (sn >= sizeof sbuf) sn = sizeof sbuf - 1;
    for (size_t i = 0; i < sn; i++) {
      sbuf[i] = (char)(i == 0 ? toupper((unsigned char)script[i]) : tolower((unsigned char)script[i]));
    }
    sbuf[sn] = '\0';
    l->script = str_cstr(sbuf);
  } else {
    l->script = str_cstr("");
  }
  return o;
}

static int64_t locale_from_parts(const char *lang, const char *country,
                                 const char *variant, const char *script, int normalize) {
  return locale_from_parts_ext(lang, country, variant, script, "", normalize);
}

static int64_t locale_from_cstr(const char *lang, const char *country) {
  return locale_from_parts(lang, country, "", "", 1);
}

/* Locale constants in the same order as jc_locale_const_idx. */
static void ensure_locale_consts(void) {
  if (g_locale_consts_ready) return;
  const char *parts[][4] = {
    {"", "", "", ""},              /* ROOT */
    {"en", "", "", ""},            /* ENGLISH */
    {"fr", "", "", ""},
    {"de", "", "", ""},
    {"it", "", "", ""},
    {"ja", "", "", ""},
    {"ko", "", "", ""},
    {"zh", "", "", ""},
    {"en", "US", "", ""},          /* US */
    {"en", "GB", "", ""},          /* UK */
    {"en", "CA", "", ""},
    {"fr", "CA", "", ""},          /* CANADA_FRENCH */
    {"fr", "FR", "", ""},          /* FRANCE */
    {"de", "DE", "", ""},          /* GERMANY */
    {"it", "IT", "", ""},          /* ITALY */
    {"ja", "JP", "", ""},          /* JAPAN */
    {"ko", "KR", "", ""},          /* KOREA */
    {"zh", "CN", "", ""},          /* CHINA / SIMPLIFIED_CHINESE / PRC */
    {"zh", "TW", "", ""},          /* TAIWAN / TRADITIONAL_CHINESE */
    {"en", "", "", ""},
  };
  for (int i = 0; i < 20; i++) {
    g_locale_consts[i] = locale_from_parts(parts[i][0], parts[i][1], parts[i][2], parts[i][3], 1);
  }
  g_locale_consts_ready = 1;
}

int64_t jc_locale_const(int32_t idx) {
  ensure_locale_consts();
  if (idx < 0 || idx >= 20) return g_locale_consts[0];
  return g_locale_consts[idx];
}

int64_t jc_locale_root(void) { return jc_locale_const(0); }

void jc_locale_init_default(void) {
  if (g_default_locale != 0) return;
  const char *env = getenv("LC_ALL");
  if (env == NULL || env[0] == '\0') env = getenv("LC_MESSAGES");
  if (env == NULL || env[0] == '\0') env = getenv("LANG");
  char lang[32] = "en", country[32] = "US";
  if (env != NULL && (strcmp(env, "C.UTF-8") == 0 || strcmp(env, "C.utf8") == 0)) {
    country[0] = '\0';
  } else if (env != NULL && env[0] != '\0' && strncmp(env, "C", 1) != 0 && strncmp(env, "POSIX", 5) != 0) {
    const char *dot = strchr(env, '.');
    size_t n = dot != NULL ? (size_t)(dot - env) : strlen(env);
    const char *us = memchr(env, '_', n);
    if (us != NULL) {
      size_t ll = (size_t)(us - env);
      if (ll >= sizeof lang) ll = sizeof lang - 1;
      memcpy(lang, env, ll);
      lang[ll] = '\0';
      size_t cc = n - ll - 1;
      if (cc >= sizeof country) cc = sizeof country - 1;
      memcpy(country, us + 1, cc);
      country[cc] = '\0';
    } else {
      if (n >= sizeof lang) n = sizeof lang - 1;
      memcpy(lang, env, n);
      lang[n] = '\0';
      country[0] = '\0';
    }
    /* Trim @ modifier from country. */
    char *at = strchr(country, '@');
    if (at != NULL) *at = '\0';
  }
  g_default_locale = locale_from_cstr(lang, country);
  g_default_display = g_default_locale;
  g_default_format = g_default_locale;
  g_default_alias = g_default_locale;
}

int64_t jc_locale_getDefault(void) {
  jc_locale_init_default();
  return g_default_alias;
}

int64_t jc_locale_getDefault_cat(int64_t cat) {
  jc_locale_init_default();
  if (cat != 0 && jc_enum_ordinal(cat) == 0) return g_default_display;
  return g_default_format;
}

int64_t jc_locale_getDisplayDefault(void) {
  jc_locale_init_default();
  return g_default_display;
}

void jc_locale_setDefault(int64_t loc) {
  if (loc == 0) jc_throw_null();
  jc_locale_init_default();
  g_default_locale = loc;
  g_default_display = loc;
  g_default_format = loc;
  g_default_alias = loc;
}

void jc_locale_setDefault_cat(int64_t cat, int64_t loc) {
  if (loc == 0) jc_throw_null();
  jc_locale_init_default();
  if (cat != 0 && jc_enum_ordinal(cat) == 0) g_default_display = loc;
  else g_default_format = loc;
}

int64_t jc_locale_category(int32_t idx) {
  jc_class *k = jc_class_for_name("java/util/Locale$Category");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o, str_cstr(idx == 0 ? "DISPLAY" : "FORMAT"), idx);
  return (int64_t)(intptr_t)o;
}

void jc_locale_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_locale_state *l = locale_state(o);
  l->lang = str_cstr("");
  l->country = str_cstr("");
  l->variant = str_cstr("");
  l->script = str_cstr("");
  l->ext = str_cstr("");
}

void jc_locale_init_str(int64_t o, int64_t lang) {
  if (lang == 0) jc_throw_null();
  jc_locale_state *l = locale_state(o);
  l->lang = lower_str_ascii(lang);
  l->country = str_cstr("");
  l->variant = str_cstr("");
  l->script = str_cstr("");
  l->ext = str_cstr("");
}

void jc_locale_init_lc(int64_t o, int64_t lang, int64_t country) {
  if (lang == 0 || country == 0) jc_throw_null();
  jc_locale_state *l = locale_state(o);
  l->lang = lower_str_ascii(lang);
  l->country = upper_str_ascii(country);
  l->variant = str_cstr("");
  l->script = str_cstr("");
  l->ext = str_cstr("");
}

void jc_locale_init_lcv(int64_t o, int64_t lang, int64_t country, int64_t variant) {
  if (lang == 0 || country == 0 || variant == 0) jc_throw_null();
  jc_locale_state *l = locale_state(o);
  l->lang = lower_str_ascii(lang);
  l->country = upper_str_ascii(country);
  l->variant = variant;
  l->script = str_cstr("");
  l->ext = str_cstr("");
}

int64_t jc_locale_getLanguage(int64_t o) { return locale_state(o)->lang; }
int64_t jc_locale_getCountry(int64_t o) { return locale_state(o)->country; }
int64_t jc_locale_getVariant(int64_t o) { return locale_state(o)->variant; }
int64_t jc_locale_getScript(int64_t o) { return locale_state(o)->script; }

static const char *locale_lvariant_ext(const char *ext) {
  if (ext == NULL || ext[0] == '\0') return NULL;
  if (ci_cmp(ext, "x") == 0) return NULL;
  if (strncmp(ext, "x-lvariant-", 11) == 0) return ext;
  const char *p = ext;
  while ((p = strchr(p, '-')) != NULL) {
    p++;
    if (strncmp(p, "x-lvariant-", 11) == 0) return p;
  }
  return NULL;
}

static char *locale_ext_for_string(const char *ext) {
  const char *lv = locale_lvariant_ext(ext);
  if (lv == NULL) {
    size_t n = strlen(ext);
    char *copy = (char *)GC_MALLOC(n + 1);
    memcpy(copy, ext, n + 1);
    return copy;
  }
  size_t n = lv == ext ? 0 : (size_t)(lv - ext - 1);
  char *copy = (char *)GC_MALLOC(n + 1);
  memcpy(copy, ext, n);
  copy[n] = '\0';
  return copy;
}

int64_t jc_locale_toString(int64_t o) {
  jc_locale_state *l = locale_state(o);
  char *lang = to_utf8(l->lang);
  char *country = to_utf8(l->country);
  char *variant = to_utf8(l->variant);
  char *script = to_utf8(l->script);
  char *ext = locale_ext_for_string(to_utf8(l->ext));
  int has_l = lang[0] != '\0', has_r = country[0] != '\0';
  int has_v = variant[0] != '\0', has_s = script[0] != '\0';
  int has_e = ext[0] != '\0';
  char buf[1024];
  buf[0] = '\0';
  strncat(buf, lang, sizeof buf - strlen(buf) - 1);
  if (has_r || (has_l && (has_v || has_s || has_e))) {
    strncat(buf, "_", sizeof buf - strlen(buf) - 1);
    strncat(buf, country, sizeof buf - strlen(buf) - 1);
  }
  if (has_v && (has_l || has_r)) {
    strncat(buf, "_", sizeof buf - strlen(buf) - 1);
    strncat(buf, variant, sizeof buf - strlen(buf) - 1);
  }
  if (has_s && (has_l || has_r)) {
    strncat(buf, "_#", sizeof buf - strlen(buf) - 1);
    strncat(buf, script, sizeof buf - strlen(buf) - 1);
  }
  if (has_e && (has_l || has_r)) {
    strncat(buf, "_", sizeof buf - strlen(buf) - 1);
    if (!has_s) strncat(buf, "#", sizeof buf - strlen(buf) - 1);
    strncat(buf, ext, sizeof buf - strlen(buf) - 1);
  }
  return str_cstr(buf);
}

int64_t jc_locale_toLanguageTag(int64_t o) {
  jc_locale_state *l = locale_state(o);
  char *lang = to_utf8(l->lang);
  char *country = to_utf8(l->country);
  char *variant = to_utf8(l->variant);
  char *script = to_utf8(l->script);
  char *ext = to_utf8(l->ext);
  int private_only_ext = ext[0] == 'x' && (ext[1] == '-' || ext[1] == '\0');
  const char *lv = locale_lvariant_ext(ext);
  int lv_only = lv != NULL && lv == ext;
  int use_lvariant = lv != NULL && (!lv_only || !valid_variant(variant));
  const char *ext_out = (lv != NULL && lv_only && !use_lvariant) ? "" : ext;
  int has_other = script[0] || country[0] || variant[0] || (ext[0] && !private_only_ext);
  char buf[1024];
  buf[0] = '\0';
  if (lang[0]) strncat(buf, lang, sizeof buf - strlen(buf) - 1);
  else if (has_other || !ext[0]) strncat(buf, "und", sizeof buf - strlen(buf) - 1);
  if (script[0]) {
    strncat(buf, "-", sizeof buf - strlen(buf) - 1);
    strncat(buf, script, sizeof buf - strlen(buf) - 1);
  }
  if (country[0]) {
    strncat(buf, "-", sizeof buf - strlen(buf) - 1);
    strncat(buf, country, sizeof buf - strlen(buf) - 1);
  }
  if (variant[0] && !use_lvariant) {
    const char *p = variant;
    while (*p) {
      const char *end = strchr(p, '_');
      size_t n = end != NULL ? (size_t)(end - p) : strlen(p);
      if (n > 0) {
        strncat(buf, "-", sizeof buf - strlen(buf) - 1);
        size_t room = sizeof buf - strlen(buf) - 1;
        if (n > room) n = room;
        strncat(buf, p, n);
      }
      if (end == NULL) break;
      p = end + 1;
    }
  }
  if (ext_out[0]) {
    if (buf[0]) strncat(buf, "-", sizeof buf - strlen(buf) - 1);
    strncat(buf, ext_out, sizeof buf - strlen(buf) - 1);
  }
  return str_cstr(buf);
}

int32_t jc_locale_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_locale_state *x = locale_state(a), *y = locale_state(b);
  return jc_str_equals(x->lang, y->lang) && jc_str_equals(x->country, y->country) &&
         jc_str_equals(x->variant, y->variant) && jc_str_equals(x->script, y->script) &&
         jc_str_equals(x->ext, y->ext);
}

int32_t jc_locale_hashCode(int64_t o) {
  jc_locale_state *l = locale_state(o);
  uint32_t h = (uint32_t)jc_str_hashCode(l->lang);
  h = h * 31u + (uint32_t)jc_str_hashCode(l->country);
  h = h * 31u + (uint32_t)jc_str_hashCode(l->variant);
  h = h * 31u + (uint32_t)jc_str_hashCode(l->script);
  h = h * 31u + (uint32_t)jc_str_hashCode(l->ext);
  return (int32_t)h;
}

int64_t jc_locale_clone(int64_t o) {
  jc_locale_state *l = locale_state(o);
  return locale_from_parts_ext(to_utf8(l->lang), to_utf8(l->country), to_utf8(l->variant),
                               to_utf8(l->script), to_utf8(l->ext), 0);
}

static int64_t display_name_lookup(const char *key, const jc_locale_data_entry *meta,
                                   const char *const *keys, int32_t count, uint32_t group,
                                   const uint32_t *vals, const char *fallback) {
  int32_t idx = str_keys_index(key, keys, count);
  if (meta != NULL && idx >= 0) {
    const char *v = pool_str(vals[(int32_t)group * count + idx]);
    if (v[0] != '\0') return str_cstr(v);
  }
  return str_cstr(fallback != NULL ? fallback : key);
}

static int64_t locale_display_lang(int64_t o, int64_t display) {
  if (display == 0) display = jc_locale_getDisplayDefault();
  char *lang = to_utf8(locale_state(o)->lang);
  if (lang[0] == '\0') return str_cstr("");
  const jc_locale_data_entry *meta = locale_data_for(display);
  int32_t idx = iso_lang_index(lang);
  if (meta != NULL && idx >= 0) {
    return str_cstr(pool_str(jc_dlang_vals[(int32_t)meta->dlang * jc_dlang_keys_count + idx]));
  }
  return str_cstr(lang);
}

static int64_t locale_display_country(int64_t o, int64_t display) {
  if (display == 0) display = jc_locale_getDisplayDefault();
  char *country = to_utf8(locale_state(o)->country);
  if (country[0] == '\0') return str_cstr("");
  const jc_locale_data_entry *meta = locale_data_for(display);
  int32_t idx = iso_country_index(country);
  if (meta != NULL && idx >= 0) {
    return str_cstr(pool_str(jc_dcountry_vals[(int32_t)meta->dcountry * jc_dcountry_keys_count + idx]));
  }
  return str_cstr(country);
}

static int64_t locale_display_script(int64_t o, int64_t display) {
  if (display == 0) display = jc_locale_getDisplayDefault();
  char *script = to_utf8(locale_state(o)->script);
  if (script[0] == '\0') return str_cstr("");
  const jc_locale_data_entry *meta = locale_data_for(display);
  return display_name_lookup(script, meta, jc_dscript_keys, jc_dscript_keys_count,
                             meta != NULL ? meta->dscript : 0, jc_dscript_vals, script);
}

static int64_t locale_display_variant_token(const char *tok, const jc_locale_data_entry *meta) {
  char up[256];
  size_t n = strlen(tok);
  if (n >= sizeof up) n = sizeof up - 1;
  for (size_t i = 0; i < n; i++) up[i] = (char)toupper((unsigned char)tok[i]);
  up[n] = '\0';
  return display_name_lookup(up, meta, jc_dvariant_keys, jc_dvariant_keys_count,
                             meta != NULL ? meta->dvariant : 0, jc_dvariant_vals, tok);
}

static int64_t locale_display_variant_loc(int64_t o, int64_t display) {
  if (display == 0) display = jc_locale_getDisplayDefault();
  jc_locale_state *l = locale_state(o);
  char *variant = to_utf8(l->variant);
  if (variant[0] == '\0') return str_cstr("");
  const jc_locale_data_entry *meta = locale_data_for(display);
  char out[2048];
  out[0] = '\0';
  const char *p = variant;
  while (*p) {
    const char *end = strchr(p, '_');
    size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
    if (len > 0) {
      char tok[256];
      if (len >= sizeof tok) len = sizeof tok - 1;
      memcpy(tok, p, len);
      tok[len] = '\0';
      char *name = to_utf8(locale_display_variant_token(tok, meta));
      if (out[0] != '\0') strncat(out, ", ", sizeof out - strlen(out) - 1);
      strncat(out, name, sizeof out - strlen(out) - 1);
    }
    if (end == NULL) break;
    p = end + 1;
  }
  return str_cstr(out);
}

int64_t jc_locale_getDisplayLanguage(int64_t o) { return locale_display_lang(o, 0); }
int64_t jc_locale_getDisplayLanguage_loc(int64_t o, int64_t loc) { return locale_display_lang(o, loc); }
int64_t jc_locale_getDisplayCountry(int64_t o) { return locale_display_country(o, 0); }
int64_t jc_locale_getDisplayCountry_loc(int64_t o, int64_t loc) { return locale_display_country(o, loc); }
int64_t jc_locale_getDisplayVariant(int64_t o) { return locale_display_variant_loc(o, 0); }
int64_t jc_locale_getDisplayVariant_loc(int64_t o, int64_t loc) { return locale_display_variant_loc(o, loc); }
int64_t jc_locale_getDisplayScript(int64_t o) { return locale_display_script(o, 0); }
int64_t jc_locale_getDisplayScript_loc(int64_t o, int64_t loc) { return locale_display_script(o, loc); }

static void display_add(int64_t *names, int *count, int64_t s) {
  if (s == 0) return;
  char *u = to_utf8(s);
  if (u[0] == '\0') return;
  if (*count < 128) names[(*count)++] = s;
}

static int64_t display_uext_value(const char *key, const char *type,
                                  const jc_locale_data_entry *meta) {
  char keybuf[64];
  const char *keyname = key;
  int32_t kidx = str_keys_index(key, jc_uext_keys, jc_uext_keys_count);
  if (meta != NULL && kidx >= 0) {
    const char *v = pool_str(jc_dkey_vals[(int32_t)meta->dkey * jc_uext_keys_count + kidx]);
    if (v[0] != '\0') keyname = v;
  } else {
    snprintf(keybuf, sizeof keybuf, "%s", key);
    keyname = keybuf;
  }
  if (type[0] == '\0') return str_cstr(keyname);

  char pair[320];
  snprintf(pair, sizeof pair, "%s:%s", key, type);
  int32_t tidx = str_keys_index(pair, jc_uext_type_keys, jc_uext_type_keys_count);
  if (meta != NULL && tidx >= 0) {
    const char *v = pool_str(jc_dtype_vals[(int32_t)meta->dtype * jc_uext_type_keys_count + tidx]);
    if (v[0] != '\0') return str_cstr(v);
  }

  const char *display_type = type;
  char converted[256];
  if (strcmp(key, "cu") == 0) {
    size_t n = strlen(type);
    if (n < sizeof converted) {
      for (size_t i = 0; i < n; i++) converted[i] = (char)toupper((unsigned char)type[i]);
      converted[n] = '\0';
      int32_t cidx = currency_index(converted);
      if (meta != NULL && cidx >= 0) {
        const char *v = pool_str(jc_curname_vals[(int32_t)meta->curname * jc_currency_count + cidx]);
        if (v[0] != '\0') display_type = v;
      }
    }
  } else if (strcmp(key, "rg") == 0 && strlen(type) == 6 &&
             ascii_alpha(type[0]) && ascii_alpha(type[1]) &&
             (type[2] == 'z' || type[2] == 'Z') && (type[3] == 'z' || type[3] == 'Z') &&
             (type[4] == 'z' || type[4] == 'Z') && (type[5] == 'z' || type[5] == 'Z')) {
    char region[3];
    region[0] = (char)toupper((unsigned char)type[0]);
    region[1] = (char)toupper((unsigned char)type[1]);
    region[2] = '\0';
    int32_t ridx = iso_country_index(region);
    if (meta != NULL && ridx >= 0) {
      const char *v = pool_str(jc_dcountry_vals[(int32_t)meta->dcountry * jc_dcountry_keys_count + ridx]);
      if (v[0] != '\0') display_type = v;
    }
  }
  char out[512];
  snprintf(out, sizeof out, "%s: %s", keyname, display_type);
  return str_cstr(out);
}

typedef struct { char key[8]; char type[256]; } display_uext_pair;

static void display_add_extensions(int64_t o, const jc_locale_data_entry *meta,
                                   int64_t *names, int *count) {
  jc_locale_state *l = locale_state(o);
  char *ext = to_utf8(l->ext);
  char work[1024];
  snprintf(work, sizeof work, "%s", ext);

  int has_u = 0;
  const char *scan = ext;
  while (*scan) {
    const char *dash = strchr(scan, '-');
    size_t len = dash != NULL ? (size_t)(dash - scan) : strlen(scan);
    if (len == 1 && scan[0] == 'u') { has_u = 1; break; }
    if (dash == NULL) break;
    scan = dash + 1;
  }
  if (!has_u) {
    char *lang = to_utf8(l->lang);
    char *country = to_utf8(l->country);
    char *variant = to_utf8(l->variant);
    char *script = to_utf8(l->script);
    if (script[0] == '\0') {
      const char *compat = NULL;
      if (strcmp(lang, "ja") == 0 && strcmp(country, "JP") == 0 && strcmp(variant, "JP") == 0) {
        compat = "u-ca-japanese";
      } else if (strcmp(lang, "th") == 0 && strcmp(country, "TH") == 0 && strcmp(variant, "TH") == 0) {
        compat = "u-nu-thai";
      }
      if (compat != NULL) {
        if (ext[0] != '\0') snprintf(work, sizeof work, "%s-%s", ext, compat);
        else snprintf(work, sizeof work, "%s", compat);
      }
    }
  }

  char *toks[256];
  int nt = 0;
  char *p = work;
  while (nt < 256) {
    char *dash = strchr(p, '-');
    if (dash != NULL) *dash = '\0';
    if (*p != '\0') toks[nt++] = p;
    if (dash == NULL) break;
    p = dash + 1;
  }
  int start = -1;
  for (int i = 0; i < nt; i++) {
    if (strlen(toks[i]) == 1 && toks[i][0] == 'u') { start = i + 1; break; }
  }
  if (start < 0) return;

  char attrs[64][16];
  int nattrs = 0;
  display_uext_pair pairs[64];
  int npairs = 0;
  int i = start;
  while (i < nt && strlen(toks[i]) >= 3 && strlen(toks[i]) <= 8) {
    if (nattrs < 64) {
      snprintf(attrs[nattrs], sizeof attrs[nattrs], "%s", toks[i]);
      nattrs++;
    }
    i++;
  }
  while (i < nt && strlen(toks[i]) == 2) {
    char key[8];
    snprintf(key, sizeof key, "%s", toks[i++]);
    char type[256];
    type[0] = '\0';
    while (i < nt && strlen(toks[i]) >= 3 && strlen(toks[i]) <= 8) {
      if (type[0] != '\0') append_piece(type, sizeof type, '-', toks[i]);
      else append_piece(type, sizeof type, '\0', toks[i]);
      i++;
    }
    if (npairs < 64) {
      snprintf(pairs[npairs].key, sizeof pairs[npairs].key, "%s", key);
      snprintf(pairs[npairs].type, sizeof pairs[npairs].type, "%s", type);
      npairs++;
    }
  }
  for (int a = 1; a < nattrs; a++) {
    char tmp[16];
    snprintf(tmp, sizeof tmp, "%s", attrs[a]);
    int b = a - 1;
    while (b >= 0 && strcmp(attrs[b], tmp) > 0) {
      snprintf(attrs[b + 1], sizeof attrs[b + 1], "%s", attrs[b]);
      b--;
    }
    snprintf(attrs[b + 1], sizeof attrs[b + 1], "%s", tmp);
  }
  for (int a = 1; a < npairs; a++) {
    display_uext_pair tmp = pairs[a];
    int b = a - 1;
    while (b >= 0 && strcmp(pairs[b].key, tmp.key) > 0) {
      pairs[b + 1] = pairs[b];
      b--;
    }
    pairs[b + 1] = tmp;
  }
  for (int a = 0; a < nattrs; a++) {
    int64_t s = display_name_lookup(attrs[a], meta, jc_uext_keys, jc_uext_keys_count,
                                    meta != NULL ? meta->dkey : 0, jc_dkey_vals, attrs[a]);
    display_add(names, count, s);
  }
  for (int a = 0; a < npairs; a++) {
    int64_t s = display_uext_value(pairs[a].key, pairs[a].type, meta);
    display_add(names, count, s);
  }
}

int64_t jc_locale_getDisplayName_loc(int64_t o, int64_t display) {
  if (o == 0) jc_throw_null();
  if (display == 0) display = jc_locale_getDisplayDefault();
  jc_locale_state *l = locale_state(o);
  const jc_locale_data_entry *meta = locale_data_for(display);

  int64_t lang = locale_display_lang(o, display);
  int64_t script = locale_display_script(o, display);
  int64_t country = locale_display_country(o, display);
  char *lstr = to_utf8(lang), *sstr = to_utf8(script), *cstr = to_utf8(country);

  int64_t names[128];
  int n = 0;
  int has_primary = lstr[0] != '\0' || sstr[0] != '\0' || cstr[0] != '\0';
  char *variant = to_utf8(l->variant);
  if (!has_primary) {
    if (variant[0] == '\0') return str_cstr("");
    const char *p = variant;
    while (*p) {
      const char *end = strchr(p, '_');
      size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
      if (len > 0) {
        char tok[256];
        if (len >= sizeof tok) len = sizeof tok - 1;
        memcpy(tok, p, len);
        tok[len] = '\0';
        display_add(names, &n, locale_display_variant_token(tok, meta));
      }
      if (end == NULL) break;
      p = end + 1;
    }
  } else {
    display_add(names, &n, lang);
    display_add(names, &n, script);
    display_add(names, &n, country);
    if (variant[0] != '\0') {
      const char *p = variant;
      while (*p) {
        const char *end = strchr(p, '_');
        size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        if (len > 0) {
          char tok[256];
          if (len >= sizeof tok) len = sizeof tok - 1;
          memcpy(tok, p, len);
          tok[len] = '\0';
          display_add(names, &n, locale_display_variant_token(tok, meta));
        }
        if (end == NULL) break;
        p = end + 1;
      }
    }
    display_add_extensions(o, meta, names, &n);
  }

  if (n == 0) return str_cstr("");
  if (n == 1) return names[0];
  char buf[8192];
  buf[0] = '\0';
  char *main_name = to_utf8(names[0]);
  strncat(buf, main_name, sizeof buf - strlen(buf) - 1);
  strncat(buf, " (", sizeof buf - strlen(buf) - 1);
  for (int i = 1; i < n; i++) {
    if (i > 1) strncat(buf, ", ", sizeof buf - strlen(buf) - 1);
    char *part = to_utf8(names[i]);
    strncat(buf, part, sizeof buf - strlen(buf) - 1);
  }
  strncat(buf, ")", sizeof buf - strlen(buf) - 1);
  return str_cstr(buf);
}

int64_t jc_locale_getDisplayName(int64_t o) { return jc_locale_getDisplayName_loc(o, 0); }

static int64_t iso3_lookup(const jc_lstr_row *rows, int32_t count, const char *key) {
  const jc_lstr_row *r = lstr_find(rows, count, key, "");
  return r != NULL ? str_cstr(r->val) : 0;
}

int64_t jc_locale_getISO3Language(int64_t o) {
  char *lang = to_utf8(locale_state(o)->lang);
  int64_t r = iso3_lookup(jc_iso3lang_rows, jc_iso3lang_rows_count, lang);
  if (r == 0) jc_throw_class(jc_class_for_name("java/util/MissingResourceException"), "no ISO3 language");
  return r;
}

int64_t jc_locale_getISO3Country(int64_t o) {
  char *cc = to_utf8(locale_state(o)->country);
  int64_t r = iso3_lookup(jc_iso3country_rows, jc_iso3country_rows_count, cc);
  if (r == 0) jc_throw_class(jc_class_for_name("java/util/MissingResourceException"), "no ISO3 country");
  return r;
}

int64_t jc_locale_forLanguageTag(int64_t tag) {
  if (tag == 0) jc_throw_null();
  char *s = to_utf8(tag);
  jc_tag_parts parts;
  parse_language_tag(s, &parts);
  return locale_from_parts_ext(parts.lang, parts.region, parts.variant, parts.script,
                               parts.ext, 0);
}

static int64_t str_array_from_table(const char *const *items, int32_t count) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, count, 8);
  for (int32_t i = 0; i < count; i++) ((int64_t *)a->data)[i] = str_cstr(items[i]);
  return (int64_t)(intptr_t)a;
}

int64_t jc_locale_getISOCountries(void) {
  return str_array_from_table(jc_iso_countries, jc_iso_countries_count);
}

int64_t jc_locale_getISOLanguages(void) {
  return str_array_from_table(jc_iso_langs, jc_iso_langs_count);
}

static int64_t g_available_locales_cache;

static const char *locale_tag_ext(const char *tag) {
  if (tag == NULL) return "";
  const char *p = strchr(tag, '-');
  while (p != NULL) {
    p++;
    const char *end = strchr(p, '-');
    size_t n = end != NULL ? (size_t)(end - p) : strlen(p);
    if (n == 1 && ascii_alpha(p[0])) return p;
    if (end == NULL) break;
    p = end;
  }
  return "";
}

int64_t jc_locale_getAvailableLocales(void) {
  if (g_available_locales_cache != 0) return g_available_locales_cache;
  jc_class *ak = jc_class_for_name("[Ljava/util/Locale;");
  jc_array *a = (jc_array *)jc_newarray(ak, jc_locale_entry_count, 8);
  for (int32_t i = 0; i < jc_locale_entry_count; i++) {
    const jc_locale_entry *e = &jc_locale_entries[i];
    const char *ext = locale_tag_ext(e->key != NULL ? e->key : e->tag);
    ((int64_t *)a->data)[i] = locale_from_parts_ext(
        e->lang, e->country, e->variant, e->script, ext, 0);
  }
  g_available_locales_cache = (int64_t)(intptr_t)a;
  return g_available_locales_cache;
}

/* Locale.Builder */
typedef struct jc_locale_builder {
  int64_t lang, country, variant, script, ext;
} jc_locale_builder;

static jc_locale_builder *builder_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_locale_builder *b = *(jc_locale_builder **)((char *)(intptr_t)o + 8);
  if (b == NULL) {
    b = (jc_locale_builder *)GC_MALLOC(sizeof(jc_locale_builder));
    b->lang = str_cstr("");
    b->country = str_cstr("");
    b->variant = str_cstr("");
    b->script = str_cstr("");
    b->ext = str_cstr("");
    *(jc_locale_builder **)((char *)(intptr_t)o + 8) = b;
  }
  return b;
}

static void builder_reset(jc_locale_builder *b) {
  b->lang = str_cstr("");
  b->country = str_cstr("");
  b->variant = str_cstr("");
  b->script = str_cstr("");
  b->ext = str_cstr("");
}

void jc_locale_builder_init(int64_t o) { builder_reset(builder_of(o)); }

void jc_locale_builder_init_tag(int64_t o, int64_t s) {
  jc_locale_builder *b = builder_of(o);
  builder_reset(b);
  jc_locale_builder_setLanguageTag(o, s);
}

int64_t jc_locale_builder_setLanguage(int64_t o, int64_t s) {
  jc_locale_builder *b = builder_of(o);
  if (s == 0) { b->lang = str_cstr(""); return o; }
  char *v = to_utf8(s);
  if (v[0] == '\0') { b->lang = str_cstr(""); return o; }
  if (!valid_language(v)) { throw_illformed("language", v); return o; }
  b->lang = lower_str_ascii(s);
  return o;
}

int64_t jc_locale_builder_setRegion(int64_t o, int64_t s) {
  jc_locale_builder *b = builder_of(o);
  if (s == 0) { b->country = str_cstr(""); return o; }
  char *v = to_utf8(s);
  if (v[0] == '\0') { b->country = str_cstr(""); return o; }
  if (!valid_region(v)) { throw_illformed("region", v); return o; }
  b->country = upper_str_ascii(s);
  return o;
}

int64_t jc_locale_builder_setScript(int64_t o, int64_t s) {
  jc_locale_builder *b = builder_of(o);
  if (s == 0) { b->script = str_cstr(""); return o; }
  char *v = to_utf8(s);
  if (v[0] == '\0') { b->script = str_cstr(""); return o; }
  if (!valid_script(v)) { throw_illformed("script", v); return o; }
  char canon[32];
  copy_title(canon, sizeof canon, v);
  b->script = str_cstr(canon);
  return o;
}

int64_t jc_locale_builder_setVariant(int64_t o, int64_t s) {
  jc_locale_builder *b = builder_of(o);
  if (s == 0) { b->variant = str_cstr(""); return o; }
  char *v = to_utf8(s);
  if (v[0] == '\0') { b->variant = str_cstr(""); return o; }
  char norm[256];
  size_t n = strlen(v);
  if (n >= sizeof norm) { throw_illformed("variant", v); return o; }
  for (size_t i = 0; i < n; i++) norm[i] = v[i] == '-' ? '_' : v[i];
  norm[n] = '\0';
  size_t bad = 0;
  if (!validate_variants(norm, &bad)) { throw_illformed_at("variant", v, (int)bad); return o; }
  b->variant = str_cstr(norm);
  return o;
}

int64_t jc_locale_builder_setLanguageTag(int64_t o, int64_t s) {
  jc_locale_builder *b = builder_of(o);
  if (s == 0) { builder_reset(b); return o; }
  char *v = to_utf8(s);
  if (v[0] == '\0') { builder_reset(b); return o; }
  jc_tag_parts parts;
  parse_language_tag(v, &parts);
  if (parts.error) {
    char msg[256];
    snprintf(msg, sizeof msg, "Invalid subtag: %s [at index %d]",
             parts.error_subtag, parts.error_index);
    jc_throw_class(jc_class_for_name("java/util/IllformedLocaleException"), msg);
    return o;
  }
  b->lang = str_cstr(parts.lang);
  b->script = str_cstr(parts.script);
  b->country = str_cstr(parts.region);
  b->variant = str_cstr(parts.variant);
  b->ext = str_cstr(parts.ext);
  return o;
}

int64_t jc_locale_builder_setLocale(int64_t o, int64_t loc) {
  if (loc == 0) jc_throw_null();
  jc_locale_builder *b = builder_of(o);
  jc_locale_state *l = locale_state(loc);
  char *lang = to_utf8(l->lang);
  char *country = to_utf8(l->country);
  char *variant = to_utf8(l->variant);
  char *script = to_utf8(l->script);
  if (lang[0] && !valid_language(lang)) { throw_illformed("language", lang); return o; }
  if (script[0] && !valid_script(script)) { throw_illformed("script", script); return o; }
  if (country[0] && !valid_region(country)) { throw_illformed("region", country); return o; }
  size_t bad = 0;
  if (variant[0] && !validate_variants(variant, &bad)) { throw_illformed_at("variant", variant, (int)bad); return o; }
  b->lang = l->lang; b->country = l->country; b->variant = l->variant;
  b->script = l->script; b->ext = l->ext;
  return o;
}

void jc_locale_builder_clear(int64_t o) {
  builder_reset(builder_of(o));
}

int64_t jc_locale_builder_build(int64_t o) {
  jc_locale_builder *b = builder_of(o);
  return locale_from_parts_ext(to_utf8(b->lang), to_utf8(b->country), to_utf8(b->variant),
                               to_utf8(b->script), to_utf8(b->ext), 0);
}

int64_t jc_locale_builder_toString(int64_t o) {
  jc_locale_builder *b = builder_of(o);
  int64_t loc = locale_from_parts_ext(to_utf8(b->lang), to_utf8(b->country), to_utf8(b->variant),
                                      to_utf8(b->script), to_utf8(b->ext), 0);
  return jc_locale_toString(loc);
}

/* ------------------------------------------------------------ Currency */

typedef struct jc_currency_cache_entry {
  char code[8];
  int64_t obj;
} jc_currency_cache_entry;
static jc_currency_cache_entry g_cur_cache[512];
static int g_cur_cache_count;

static const jc_currency_entry *currency_meta(const char *code) {
  int32_t idx = currency_index(code);
  return idx >= 0 ? &jc_currencies[idx] : NULL;
}

static int64_t currency_code_of(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
  if (s == 0) jc_throw_null();
  return s;
}

static int64_t currency_lookup_or_create(const char *code) {
  if (currency_meta(code) == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "invalid currency code");
  }
  for (int i = 0; i < g_cur_cache_count; i++) {
    if (strcmp(g_cur_cache[i].code, code) == 0) return g_cur_cache[i].obj;
  }
  jc_class *k = jc_class_for_name("java/util/Currency");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = str_cstr(code);
  int64_t id = (int64_t)(intptr_t)o;
  if (g_cur_cache_count < 512) {
    snprintf(g_cur_cache[g_cur_cache_count].code, 8, "%s", code);
    g_cur_cache[g_cur_cache_count].obj = id;
    g_cur_cache_count++;
  }
  return id;
}

int64_t jc_currency_getInstance_locale(int64_t locale) {
  if (locale == 0) jc_throw_null();
  char *country = to_utf8(jc_locale_getCountry(locale));
  const jc_lstr_row *r = lstr_find(jc_countrycur_rows, jc_countrycur_rows_count, country, "");
  if (r == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "no currency for locale");
  }
  return currency_lookup_or_create(r->val);
}

int64_t jc_currency_getInstance_code(int64_t code) {
  if (code == 0) jc_throw_null();
  return currency_lookup_or_create(to_utf8(code));
}

int64_t jc_currency_getCurrencyCode(int64_t o) { return currency_code_of(o); }

int64_t jc_currency_getSymbol_locale(int64_t o, int64_t locale) {
  if (locale == 0) locale = jc_locale_getDefault();
  char *code = to_utf8(currency_code_of(o));
  const jc_locale_data_entry *meta = locale_data_for(locale);
  int32_t idx = currency_index(code);
  if (meta != NULL && idx >= 0) {
    return str_cstr(pool_str(jc_cursym_vals[(int32_t)meta->cursym * jc_currency_count + idx]));
  }
  return str_cstr(code);
}

int64_t jc_currency_getSymbol(int64_t o) { return jc_currency_getSymbol_locale(o, 0); }

int64_t jc_currency_getDisplayName_locale(int64_t o, int64_t locale) {
  if (locale == 0) locale = jc_locale_getDefault();
  char *code = to_utf8(currency_code_of(o));
  const jc_locale_data_entry *meta = locale_data_for(locale);
  int32_t idx = currency_index(code);
  if (meta != NULL && idx >= 0) {
    return str_cstr(pool_str(jc_curname_vals[(int32_t)meta->curname * jc_currency_count + idx]));
  }
  return str_cstr(code);
}

int64_t jc_currency_getDisplayName(int64_t o) { return jc_currency_getDisplayName_locale(o, 0); }

int32_t jc_currency_getNumericCode(int64_t o) {
  const jc_currency_entry *m = currency_meta(to_utf8(currency_code_of(o)));
  return m != NULL ? m->numeric : 0;
}

int32_t jc_currency_getDefaultFractionDigits(int64_t o) {
  const jc_currency_entry *m = currency_meta(to_utf8(currency_code_of(o)));
  return m != NULL ? m->fraction : 0;
}

int64_t jc_currency_getAvailableCurrencies(void) {
  int64_t map = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(map);
  for (int i = 0; i < jc_currency_count; i++) {
    int64_t cur = currency_lookup_or_create(jc_currencies[i].code);
    jc_map_put(map, cur, jc_box(jc_class_for_name("java/lang/Boolean"), 1));
  }
  return jc_map_keySet(map);
}

int32_t jc_currency_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return jc_str_equals(currency_code_of(a), currency_code_of(b));
}

int32_t jc_currency_hashCode(int64_t o) { return jc_str_hashCode(currency_code_of(o)); }
int64_t jc_currency_toString(int64_t o) { return currency_code_of(o); }

/* --------------------------------------------------- DateFormatSymbols */

typedef struct jc_dfs {
  int64_t locale;
  int64_t months, short_months, weekdays, short_weekdays, ampms, eras;
  int64_t local_chars;
} jc_dfs;

static jc_dfs *dfs_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_dfs *d = *(jc_dfs **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static int64_t dfs_str_array_clone(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *src = (jc_array *)(intptr_t)arr;
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, src->length, 8);
  for (int32_t i = 0; i < src->length; i++)
    ((int64_t *)a->data)[i] = ((int64_t *)src->data)[i];
  return (int64_t)(intptr_t)a;
}

static int64_t dfs_str_array_copy(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *src = (jc_array *)(intptr_t)arr;
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, src->length, 8);
  for (int32_t i = 0; i < src->length; i++)
    ((int64_t *)a->data)[i] = ((int64_t *)src->data)[i];
  return (int64_t)(intptr_t)a;
}

void jc_dfs_init(int64_t o) {
  jc_dfs *d = (jc_dfs *)GC_MALLOC(sizeof(jc_dfs));
  memset(d, 0, sizeof *d);
  d->locale = jc_locale_getDefault();
  *(jc_dfs **)((char *)(intptr_t)o + 8) = d;
}

void jc_dfs_init_locale(int64_t o, int64_t locale) {
  if (locale == 0) jc_throw_null();
  jc_dfs *d = (jc_dfs *)GC_MALLOC(sizeof(jc_dfs));
  memset(d, 0, sizeof *d);
  d->locale = locale;
  *(jc_dfs **)((char *)(intptr_t)o + 8) = d;
}

int64_t jc_dfs_getInstance(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/DateFormatSymbols"));
  jc_dfs_init(o);
  return o;
}

int64_t jc_dfs_getInstance_locale(int64_t locale) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/DateFormatSymbols"));
  jc_dfs_init_locale(o, locale);
  return o;
}

int64_t jc_dfs_getLocale(int64_t o) { return dfs_of(o)->locale; }

int64_t jc_dfs_getMonths(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->months != 0) return dfs_str_array_clone(d->months);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, 13, 8);
  for (int i = 0; i < 12; i++) ((int64_t *)a->data)[i] = jc_cldr_month_name(d->locale, i, 2);
  ((int64_t *)a->data)[12] = str_cstr("");
  return (int64_t)(intptr_t)a;
}

int64_t jc_dfs_getShortMonths(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->short_months != 0) return dfs_str_array_clone(d->short_months);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, 13, 8);
  for (int i = 0; i < 12; i++) ((int64_t *)a->data)[i] = jc_cldr_month_name(d->locale, i, 1);
  ((int64_t *)a->data)[12] = str_cstr("");
  return (int64_t)(intptr_t)a;
}

int64_t jc_dfs_getWeekdays(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->weekdays != 0) return dfs_str_array_clone(d->weekdays);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, 8, 8);
  ((int64_t *)a->data)[0] = str_cstr("");
  for (int i = 0; i < 7; i++) ((int64_t *)a->data)[i + 1] = jc_cldr_weekday_name(d->locale, i, 2);
  return (int64_t)(intptr_t)a;
}

int64_t jc_dfs_getShortWeekdays(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->short_weekdays != 0) return dfs_str_array_clone(d->short_weekdays);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, 8, 8);
  ((int64_t *)a->data)[0] = str_cstr("");
  for (int i = 0; i < 7; i++) ((int64_t *)a->data)[i + 1] = jc_cldr_weekday_name(d->locale, i, 1);
  return (int64_t)(intptr_t)a;
}

int64_t jc_dfs_getAmPmStrings(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->ampms != 0) return dfs_str_array_clone(d->ampms);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, 2, 8);
  ((int64_t *)a->data)[0] = jc_cldr_ampm(d->locale, 0);
  ((int64_t *)a->data)[1] = jc_cldr_ampm(d->locale, 1);
  return (int64_t)(intptr_t)a;
}

int64_t jc_dfs_getEras(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->eras != 0) return dfs_str_array_clone(d->eras);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, 2, 8);
  ((int64_t *)a->data)[0] = jc_cldr_era(d->locale, 0);
  ((int64_t *)a->data)[1] = jc_cldr_era(d->locale, 1);
  return (int64_t)(intptr_t)a;
}

int64_t jc_dfs_getZoneStrings(int64_t o) {
  jc_dfs *d = dfs_of(o);
  int64_t ids = jc_timezone_getAvailableIDs();
  jc_array *idArr = (jc_array *)(intptr_t)ids;
  int32_t n = idArr != NULL ? idArr->length : 0;
  if (n <= 0) {
    n = 1;
    jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
    idArr = (jc_array *)jc_newarray(ak, 1, 8);
    ((int64_t *)idArr->data)[0] = str_cstr("UTC");
  }
  jc_class *rowk = jc_class_for_name("[Ljava/lang/String;");
  jc_class *rowsk = jc_class_for_name("[[Ljava/lang/String;");
  jc_array *rows = (jc_array *)jc_newarray(rowsk, n, 8);
  for (int32_t i = 0; i < n; i++) {
    int64_t id = ((int64_t *)idArr->data)[i];
    int64_t tz = jc_timezone_getTimeZone(id);
    jc_array *row = (jc_array *)jc_newarray(rowk, 5, 8);
    ((int64_t *)row->data)[0] = id;
    ((int64_t *)row->data)[1] = jc_timezone_getDisplayName(tz, 0, 1, d->locale);
    ((int64_t *)row->data)[2] = jc_timezone_getDisplayName(tz, 0, 0, d->locale);
    ((int64_t *)row->data)[3] = jc_timezone_getDisplayName(tz, 1, 1, d->locale);
    ((int64_t *)row->data)[4] = jc_timezone_getDisplayName(tz, 1, 0, d->locale);
    ((int64_t *)rows->data)[i] = (int64_t)(intptr_t)row;
  }
  return (int64_t)(intptr_t)rows;
}

void jc_dfs_setMonths(int64_t o, int64_t arr) { dfs_of(o)->months = dfs_str_array_copy(arr); }
void jc_dfs_setShortMonths(int64_t o, int64_t arr) { dfs_of(o)->short_months = dfs_str_array_copy(arr); }
void jc_dfs_setWeekdays(int64_t o, int64_t arr) { dfs_of(o)->weekdays = dfs_str_array_copy(arr); }
void jc_dfs_setShortWeekdays(int64_t o, int64_t arr) { dfs_of(o)->short_weekdays = dfs_str_array_copy(arr); }
void jc_dfs_setAmPmStrings(int64_t o, int64_t arr) { dfs_of(o)->ampms = dfs_str_array_copy(arr); }
void jc_dfs_setEras(int64_t o, int64_t arr) { dfs_of(o)->eras = dfs_str_array_copy(arr); }

int64_t jc_dfs_month_name(int64_t o, int32_t month, int32_t style) {
  jc_dfs *d = dfs_of(o);
  int64_t arr = style == 1 ? d->short_months : d->months;
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    if (month >= 0 && month < a->length) {
      int64_t v = ((int64_t *)a->data)[month];
      if (v != 0) return v;
    }
  }
  return jc_cldr_month_name(d->locale, month, style);
}

int64_t jc_dfs_weekday_name(int64_t o, int32_t weekday, int32_t style) {
  jc_dfs *d = dfs_of(o);
  int64_t arr = style == 1 ? d->short_weekdays : d->weekdays;
  if (arr != 0) {
    jc_array *a = (jc_array *)(intptr_t)arr;
    int32_t idx = weekday + 1;
    if (idx >= 0 && idx < a->length) {
      int64_t v = ((int64_t *)a->data)[idx];
      if (v != 0) return v;
    }
  }
  return jc_cldr_weekday_name(d->locale, weekday, style);
}

int64_t jc_dfs_ampm(int64_t o, int32_t idx) {
  jc_dfs *d = dfs_of(o);
  if (d->ampms != 0) {
    jc_array *a = (jc_array *)(intptr_t)d->ampms;
    if (idx >= 0 && idx < a->length) {
      int64_t v = ((int64_t *)a->data)[idx];
      if (v != 0) return v;
    }
  }
  return jc_cldr_ampm(d->locale, idx);
}

int64_t jc_dfs_era(int64_t o, int32_t idx) {
  jc_dfs *d = dfs_of(o);
  if (d->eras != 0) {
    jc_array *a = (jc_array *)(intptr_t)d->eras;
    if (idx >= 0 && idx < a->length) {
      int64_t v = ((int64_t *)a->data)[idx];
      if (v != 0) return v;
    }
  }
  return jc_cldr_era(d->locale, idx);
}

int64_t jc_dfs_getLocalPatternChars(int64_t o) {
  jc_dfs *d = dfs_of(o);
  if (d->local_chars != 0) return d->local_chars;
  return str_cstr("GyMdkHmsSEDFwWahKzZ");
}
void jc_dfs_setLocalPatternChars(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  dfs_of(o)->local_chars = s;
}

int64_t jc_dfs_clone(int64_t o) {
  jc_dfs *d = dfs_of(o);
  int64_t r = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/DateFormatSymbols"));
  jc_dfs *n = (jc_dfs *)GC_MALLOC(sizeof(jc_dfs));
  *n = *d;
  n->months = dfs_str_array_clone(d->months);
  n->short_months = dfs_str_array_clone(d->short_months);
  n->weekdays = dfs_str_array_clone(d->weekdays);
  n->short_weekdays = dfs_str_array_clone(d->short_weekdays);
  n->ampms = dfs_str_array_clone(d->ampms);
  n->eras = dfs_str_array_clone(d->eras);
  *(jc_dfs **)((char *)(intptr_t)r + 8) = n;
  return r;
}

static int dfs_arr_equal(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_array *x = (jc_array *)(intptr_t)a;
  jc_array *y = (jc_array *)(intptr_t)b;
  if (x->length != y->length) return 0;
  for (int32_t i = 0; i < x->length; i++) {
    int64_t xv = ((int64_t *)x->data)[i];
    int64_t yv = ((int64_t *)y->data)[i];
    if (xv == yv) continue;
    if (xv == 0 || yv == 0) return 0;
    if (!jc_str_equals(xv, yv)) return 0;
  }
  return 1;
}

int32_t jc_dfs_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (jc_class_of(a) != jc_class_of(b)) return 0;
  jc_dfs *x = dfs_of(a), *y = dfs_of(b);
  if (!dfs_arr_equal(jc_dfs_getMonths(a), jc_dfs_getMonths(b))) return 0;
  if (!dfs_arr_equal(jc_dfs_getShortMonths(a), jc_dfs_getShortMonths(b))) return 0;
  if (!dfs_arr_equal(jc_dfs_getWeekdays(a), jc_dfs_getWeekdays(b))) return 0;
  if (!dfs_arr_equal(jc_dfs_getShortWeekdays(a), jc_dfs_getShortWeekdays(b))) return 0;
  if (!dfs_arr_equal(jc_dfs_getAmPmStrings(a), jc_dfs_getAmPmStrings(b))) return 0;
  if (!dfs_arr_equal(jc_dfs_getEras(a), jc_dfs_getEras(b))) return 0;
  return jc_str_equals(jc_dfs_getLocalPatternChars(a), jc_dfs_getLocalPatternChars(b));
}

int32_t jc_dfs_hashCode(int64_t o) {
  int32_t h = 5;
  int64_t arrays[6] = {jc_dfs_getMonths(o), jc_dfs_getShortMonths(o),
                       jc_dfs_getWeekdays(o), jc_dfs_getShortWeekdays(o),
                       jc_dfs_getAmPmStrings(o), jc_dfs_getEras(o)};
  for (int k = 0; k < 6; k++) {
    jc_array *a = (jc_array *)(intptr_t)arrays[k];
    int32_t ah = 1;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t v = ((int64_t *)a->data)[i];
      ah = 31 * ah + (v ? jc_str_hashCode(v) : 0);
    }
    h = 11 * h + ah;
  }
  return h;
}

int64_t jc_dfs_getAvailableLocales(void) { return jc_locale_getAvailableLocales(); }

/* DecimalFormatSymbols */
typedef struct jc_decfs {
  int64_t locale;
  int32_t zero_digit, grouping_sep, decimal_sep, per_mill, percent,
      digit, pattern_sep, minus_sign, monetary_decimal_sep, monetary_grouping_sep;
  int64_t infinity, nan, currency_symbol, intl_currency_symbol, exponent_sep, currency;
  int32_t has_currency;
} jc_decfs;
static jc_decfs *decfs_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_decfs *d = *(jc_decfs **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}
static void decfs_load(jc_decfs *d, int64_t locale) {
  memset(d, 0, sizeof *d);
  d->locale = locale;
  const jc_locale_data_entry *meta = locale_data_for(locale);
  const jc_decsym_row *r = meta != NULL ? &jc_decsym[meta->dec] : &jc_decsym[0];
  d->decimal_sep = r->decimal_sep;
  d->grouping_sep = r->grouping_sep;
  d->zero_digit = r->zero_digit;
  d->minus_sign = r->minus_sign;
  d->per_mill = r->per_mill;
  d->percent = r->percent;
  d->digit = r->digit;
  d->pattern_sep = r->pattern_sep;
  d->monetary_decimal_sep = r->monetary_decimal_sep;
  d->monetary_grouping_sep = r->monetary_grouping_sep;
  d->currency_symbol = str_cstr(pool_str(r->currency_symbol));
  d->intl_currency_symbol = str_cstr(pool_str(r->intl_currency_symbol));
  d->infinity = str_cstr(pool_str(r->infinity));
  d->nan = str_cstr(pool_str(r->nan));
  d->exponent_sep = str_cstr(pool_str(r->exponent_sep));
  d->currency = 0;
  d->has_currency = 0;
}
void jc_decfs_init(int64_t o) {
  jc_decfs *d = (jc_decfs *)GC_MALLOC(sizeof(jc_decfs));
  decfs_load(d, jc_locale_getDefault());
  *(jc_decfs **)((char *)(intptr_t)o + 8) = d;
}
void jc_decfs_init_locale(int64_t o, int64_t locale) {
  if (locale == 0) jc_throw_null();
  jc_decfs *d = (jc_decfs *)GC_MALLOC(sizeof(jc_decfs));
  decfs_load(d, locale);
  *(jc_decfs **)((char *)(intptr_t)o + 8) = d;
}
int64_t jc_decfs_getInstance(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/DecimalFormatSymbols"));
  jc_decfs_init(o);
  return o;
}
int64_t jc_decfs_getInstance_locale(int64_t locale) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/DecimalFormatSymbols"));
  jc_decfs_init_locale(o, locale);
  return o;
}
int64_t jc_decfs_getLocale(int64_t o) { return decfs_of(o)->locale; }
int32_t jc_decfs_getDecimalSeparator(int64_t o) { return decfs_of(o)->decimal_sep; }
int32_t jc_decfs_getGroupingSeparator(int64_t o) { return decfs_of(o)->grouping_sep; }
int32_t jc_decfs_getZeroDigit(int64_t o) { return decfs_of(o)->zero_digit; }
int32_t jc_decfs_getMinusSign(int64_t o) { return decfs_of(o)->minus_sign; }
int32_t jc_decfs_getPerMill(int64_t o) { return decfs_of(o)->per_mill; }
int32_t jc_decfs_getPercent(int64_t o) { return decfs_of(o)->percent; }
int32_t jc_decfs_getDigit(int64_t o) { return decfs_of(o)->digit; }
int32_t jc_decfs_getPatternSeparator(int64_t o) { return decfs_of(o)->pattern_sep; }
int32_t jc_decfs_getMonetaryDecimalSeparator(int64_t o) { return decfs_of(o)->monetary_decimal_sep; }
int32_t jc_decfs_getMonetaryGroupingSeparator(int64_t o) { return decfs_of(o)->monetary_grouping_sep; }
int64_t jc_decfs_getCurrencySymbol(int64_t o) { return decfs_of(o)->currency_symbol; }
int64_t jc_decfs_getInternationalCurrencySymbol(int64_t o) { return decfs_of(o)->intl_currency_symbol; }
int64_t jc_decfs_getNaN(int64_t o) { return decfs_of(o)->nan; }
int64_t jc_decfs_getInfinity(int64_t o) { return decfs_of(o)->infinity; }
int64_t jc_decfs_getExponentSeparator(int64_t o) { return decfs_of(o)->exponent_sep; }
void jc_decfs_setZeroDigit(int64_t o, int32_t c) { decfs_of(o)->zero_digit = c; }
void jc_decfs_setGroupingSeparator(int64_t o, int32_t c) { decfs_of(o)->grouping_sep = c; }
void jc_decfs_setDecimalSeparator(int64_t o, int32_t c) { decfs_of(o)->decimal_sep = c; }
void jc_decfs_setMinusSign(int64_t o, int32_t c) { decfs_of(o)->minus_sign = c; }
void jc_decfs_setPerMill(int64_t o, int32_t c) { decfs_of(o)->per_mill = c; }
void jc_decfs_setPercent(int64_t o, int32_t c) { decfs_of(o)->percent = c; }
void jc_decfs_setDigit(int64_t o, int32_t c) { decfs_of(o)->digit = c; }
void jc_decfs_setPatternSeparator(int64_t o, int32_t c) { decfs_of(o)->pattern_sep = c; }
void jc_decfs_setMonetaryDecimalSeparator(int64_t o, int32_t c) { decfs_of(o)->monetary_decimal_sep = c; }
void jc_decfs_setMonetaryGroupingSeparator(int64_t o, int32_t c) { decfs_of(o)->monetary_grouping_sep = c; }
void jc_decfs_setCurrencySymbol(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  decfs_of(o)->currency_symbol = s;
}
void jc_decfs_setInternationalCurrencySymbol(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  decfs_of(o)->intl_currency_symbol = s;
}
void jc_decfs_setNaN(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  decfs_of(o)->nan = s;
}
void jc_decfs_setInfinity(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  decfs_of(o)->infinity = s;
}
void jc_decfs_setExponentSeparator(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  decfs_of(o)->exponent_sep = s;
}
int64_t jc_decfs_getCurrency(int64_t o) {
  jc_decfs *d = decfs_of(o);
  if (d->has_currency) return d->currency;
  return jc_currency_getInstance_locale(d->locale);
}
void jc_decfs_setCurrency(int64_t o, int64_t cur) {
  if (cur == 0) jc_throw_null();
  jc_decfs *d = decfs_of(o);
  d->currency = cur;
  d->has_currency = 1;
  int64_t loc = d->locale;
  char buf[16];
  (void)buf;
  const char *code = to_utf8(jc_currency_getCurrencyCode(cur));
  int64_t sym = jc_currency_getSymbol_locale(cur, loc);
  d->currency_symbol = sym;
  d->intl_currency_symbol = str_cstr(code);
}
int64_t jc_decfs_clone(int64_t o) {
  int64_t r = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/DecimalFormatSymbols"));
  jc_decfs *d = (jc_decfs *)GC_MALLOC(sizeof(jc_decfs));
  *d = *decfs_of(o);
  *(jc_decfs **)((char *)(intptr_t)r + 8) = d;
  return r;
}
int32_t jc_decfs_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_decfs *x = decfs_of(a), *y = decfs_of(b);
  if (x->zero_digit != y->zero_digit || x->grouping_sep != y->grouping_sep ||
      x->decimal_sep != y->decimal_sep || x->per_mill != y->per_mill ||
      x->percent != y->percent || x->digit != y->digit || x->pattern_sep != y->pattern_sep ||
      x->minus_sign != y->minus_sign || x->monetary_decimal_sep != y->monetary_decimal_sep ||
      x->monetary_grouping_sep != y->monetary_grouping_sep) return 0;
  return jc_str_equals(x->infinity, y->infinity) && jc_str_equals(x->nan, y->nan) &&
         jc_str_equals(x->currency_symbol, y->currency_symbol) &&
         jc_str_equals(x->intl_currency_symbol, y->intl_currency_symbol) &&
         jc_str_equals(x->exponent_sep, y->exponent_sep);
}
int32_t jc_decfs_hashCode(int64_t o) {
  jc_decfs *d = decfs_of(o);
  int32_t h = d->zero_digit * 31 + d->decimal_sep * 17 + d->grouping_sep * 7 + d->minus_sign;
  h = h * 31 + jc_str_hashCode(d->currency_symbol);
  h = h * 31 + jc_str_hashCode(d->intl_currency_symbol);
  h = h * 31 + jc_str_hashCode(d->nan);
  h = h * 31 + jc_str_hashCode(d->infinity);
  return h;
}

int64_t jc_rb_toResourceName_plain(const char *bundleName, const char *suffix);

/* ------------------------------------------------------- ResourceBundle */

static int64_t rb_new_hashmap(void) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(m);
  return m;
}

static int64_t rb_new_arraylist(void) {
  int64_t l = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(l);
  return l;
}

static int64_t rb_parse_props_stream(int64_t stream) {
  int64_t props = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Properties"));
  jc_props_init(props);
  jc_props_load_stream(props, stream);
  return props;
}

static int64_t rb_parse_props_bytes(const char *data, int32_t len) {
  int64_t stream = jc_input_stream_bytes(data, len);
  return rb_parse_props_stream(stream);
}

static int64_t rb_stream_from_reader(int64_t reader) {
  if (reader == 0) jc_throw_null();
  char *buf = NULL;
  size_t len = 0, cap = 0;
  for (;;) {
    int64_t line = jc_reader_readLine(reader);
    if (line == 0) break;
    char *s = to_utf8(line);
    size_t n = strlen(s);
    if (len + n + 2 > cap) {
      cap = cap ? cap * 2 : 256;
      while (cap < len + n + 2) cap *= 2;
      buf = (char *)realloc(buf, cap);
    }
    memcpy(buf + len, s, n);
    len += n;
    buf[len++] = '\n';
  }
  char *stable = (char *)GC_MALLOC((size_t)len + 1);
  if (len > 0 && buf != NULL) memcpy(stable, buf, len);
  stable[len] = '\0';
  if (buf != NULL) free(buf);
  int64_t stream = jc_input_stream_bytes(stable, (int32_t)len);
  return stream;
}

typedef struct jc_rb {
  int32_t kind; /* 0 custom ResourceBundle subclass, 1 PropertyResourceBundle, 2 ListResourceBundle */
  int32_t loaded;
  int64_t map;
  int64_t parent;
  int64_t locale;
  int64_t baseName;
} jc_rb;

static jc_rb *rb_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_rb *rb = *(jc_rb **)((char *)(intptr_t)o + 8);
  if (rb == NULL) {
    rb = (jc_rb *)GC_MALLOC(sizeof(jc_rb));
    rb->kind = 0;
    rb->loaded = 1;
    rb->map = 0;
    rb->parent = 0;
    rb->locale = jc_locale_const(0);
    rb->baseName = str_cstr("");
    *(jc_rb **)((char *)(intptr_t)o + 8) = rb;
  }
  return rb;
}

static void rb_init_state(int64_t o, int32_t kind, int64_t map, int32_t loaded) {
  if (o == 0) jc_throw_null();
  jc_rb *rb = (jc_rb *)GC_MALLOC(sizeof(jc_rb));
  rb->kind = kind;
  rb->loaded = loaded;
  rb->map = map;
  rb->parent = 0;
  rb->locale = jc_locale_const(0);
  rb->baseName = str_cstr("");
  *(jc_rb **)((char *)(intptr_t)o + 8) = rb;
}

void jc_rb_init(int64_t o) { rb_init_state(o, 0, 0, 1); }

void jc_rb_prop_init_stream(int64_t o, int64_t stream) {
  if (stream == 0) jc_throw_null();
  int64_t props = rb_parse_props_stream(stream);
  rb_init_state(o, 1, props, 1);
}

void jc_rb_prop_init_reader(int64_t o, int64_t reader) {
  if (reader == 0) jc_throw_null();
  int64_t stream = rb_stream_from_reader(reader);
  int64_t props = rb_parse_props_stream(stream);
  rb_init_state(o, 1, props, 1);
}

void jc_rb_list_init(int64_t o) { rb_init_state(o, 2, 0, 0); }

static int64_t rb_new_prop_from_bytes(const char *data, int32_t len, int64_t locale, int64_t baseName) {
  jc_class *k = jc_class_for_name("java/util/PropertyResourceBundle");
  jc_object *obj = (jc_object *)jc_alloc(k);
  int64_t o = (int64_t)(intptr_t)obj;
  int64_t props = rb_parse_props_bytes(data, len);
  rb_init_state(o, 1, props, 1);
  jc_rb *rb = rb_of(o);
  rb->locale = locale;
  rb->baseName = baseName;
  return o;
}

static void rb_ensure_map(int64_t o) {
  jc_rb *rb = rb_of(o);
  if (rb->loaded) return;
  rb->loaded = 1;
  if (rb->kind == 2) {
    int64_t res = 0;
    if (jc_reflect_try_invoke(o, "getContents", 0, NULL, &res) && res != 0) {
      jc_array *outer = (jc_array *)(intptr_t)res;
      int64_t map = rb_new_hashmap();
      for (int32_t i = 0; i < outer->length; i++) {
        int64_t pair = ((int64_t *)outer->data)[i];
        if (pair == 0) continue;
        jc_array *p = (jc_array *)(intptr_t)pair;
        if (p->length < 2) continue;
        int64_t key = ((int64_t *)p->data)[0];
        int64_t val = ((int64_t *)p->data)[1];
        if (key != 0) jc_map_put(map, key, val);
      }
      rb->map = map;
    } else {
      rb->map = rb_new_hashmap();
    }
  }
}

static int64_t rb_own_lookup(int64_t o, int64_t key, int32_t *found) {
  if (key == 0) jc_throw_null();
  jc_rb *rb = rb_of(o);
  rb_ensure_map(o);
  if (rb->map != 0 && jc_map_contains(rb->map, key)) {
    if (found) *found = 1;
    return jc_map_get(rb->map, key);
  }
  if (rb->kind == 0) {
    int64_t out = 0;
    int64_t arg = key;
    if (jc_reflect_try_invoke(o, "handleGetObject", 1, &arg, &out)) {
      if (found) *found = 1;
      return out;
    }
  }
  if (found) *found = 0;
  return 0;
}

static int64_t rb_lookup_chain(int64_t o, int64_t key, int32_t *found) {
  int64_t cur = o;
  while (cur != 0) {
    int32_t own = 0;
    int64_t v = rb_own_lookup(cur, key, &own);
    if (own) {
      if (found) *found = 1;
      return v;
    }
    cur = rb_of(cur)->parent;
  }
  if (found) *found = 0;
  return 0;
}

int64_t jc_rb_getObject(int64_t o, int64_t key) {
  if (key == 0) jc_throw_null();
  int32_t found = 0;
  int64_t v = rb_lookup_chain(o, key, &found);
  if (!found) {
    jc_rb *rb = rb_of(o);
    char buf[512];
    char *base = to_utf8(rb->baseName);
    char *k = to_utf8(key);
    snprintf(buf, sizeof buf, "Can't find resource for bundle %s, key %s", base, k);
    jc_throw_class(jc_class_for_name("java/util/MissingResourceException"), buf);
  }
  return v;
}

int64_t jc_rb_getString(int64_t o, int64_t key) {
  int64_t v = jc_rb_getObject(o, key);
  if (v != 0) {
    jc_class *k = jc_class_of(v);
    if (k == NULL || strcmp(k->name, "java/lang/String") != 0) {
      jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "resource is not a String");
    }
  }
  return v;
}

int64_t jc_rb_getStringArray(int64_t o, int64_t key) {
  int64_t v = jc_rb_getObject(o, key);
  if (v != 0) {
    jc_class *k = jc_class_of(v);
    if (k == NULL || strcmp(k->name, "[Ljava/lang/String;") != 0) {
      jc_throw_class(jc_class_for_name("java/lang/ClassCastException"), "resource is not a String[]");
    }
  }
  return v;
}

int32_t jc_rb_containsKey(int64_t o, int64_t key) {
  if (key == 0) jc_throw_null();
  int32_t found = 0;
  rb_lookup_chain(o, key, &found);
  return found;
}

static void rb_collect_enum_keys(int64_t map, int64_t en) {
  if (en == 0) return;
  jc_class *k = jc_class_of(en);
  if (k != NULL && strcmp(k->name, "jc/EntryEnum") == 0) {
    int64_t list = *(int64_t *)((char *)(intptr_t)en + 8);
    jc_list *l = (jc_list *)(intptr_t)list;
    for (int32_t i = 0; i < l->size; i++) jc_map_put(map, l->elems[i], jc_box(jc_class_for_name("java/lang/Boolean"), 1));
    return;
  }
  for (int guard = 0; guard < 10000; guard++) {
    int64_t more = 0;
    if (!jc_reflect_try_invoke(en, "hasMoreElements", 0, NULL, &more)) break;
    if ((int32_t)more == 0) break;
    int64_t next = 0;
    if (!jc_reflect_try_invoke(en, "nextElement", 0, NULL, &next)) break;
    if (next != 0) jc_map_put(map, next, jc_box(jc_class_for_name("java/lang/Boolean"), 1));
  }
}

static void rb_collect_keyvalues(int64_t map, int64_t o) {
  if (o == 0) return;
  jc_rb *rb = rb_of(o);
  rb_ensure_map(o);
  if (rb->map != 0) {
    jc_map *m = (jc_map *)(intptr_t)rb->map;
    for (int32_t i = 0; i < m->size; i++) {
      jc_map_put(map, m->keys[i], m->vals[i]);
    }
  } else if (rb->kind == 0) {
    int64_t en = 0;
    if (jc_reflect_try_invoke(o, "getKeys", 0, NULL, &en) && en != 0) {
      rb_collect_enum_keys(map, en);
    }
  }
  if (rb->parent != 0) rb_collect_keyvalues(map, rb->parent);
}

int64_t jc_rb_keySet(int64_t o) {
  int64_t map = rb_new_hashmap();
  rb_collect_keyvalues(map, o);
  return jc_map_keySet(map);
}

int64_t jc_rb_getKeys(int64_t o) {
  jc_rb *rb = rb_of(o);
  rb_ensure_map(o);
  if (rb->kind == 0 && rb->map == 0) {
    int64_t en = 0;
    if (jc_reflect_try_invoke(o, "getKeys", 0, NULL, &en) && en != 0) return en;
  }
  int64_t map = rb_new_hashmap();
  rb_collect_keyvalues(map, o);
  int64_t list = rb_new_arraylist();
  jc_map *m = (jc_map *)(intptr_t)map;
  for (int32_t i = 0; i < m->size; i++) jc_list_add(list, m->keys[i]);
  jc_object *en = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)en + 8) = list;
  *(int32_t *)((char *)en + 16) = 0;
  return (int64_t)(intptr_t)en;
}

int64_t jc_rb_getLocale(int64_t o) { return rb_of(o)->locale; }
int64_t jc_rb_getBaseName(int64_t o) { return rb_of(o)->baseName; }
int64_t jc_rb_parent(int64_t o) { return rb_of(o)->parent; }
void jc_rb_setParent(int64_t o, int64_t parent) { rb_of(o)->parent = parent; }

int64_t jc_rb_handleGetObject(int64_t o, int64_t key) {
  int32_t found = 0;
  int64_t v = rb_own_lookup(o, key, &found);
  return found ? v : 0;
}

/* ResourceBundle.Control */
typedef struct jc_rb_control {
  int32_t no_fallback;
  int32_t formats; /* bit 1 = class, bit 2 = properties, order class then properties */
} jc_rb_control;

static jc_rb_control *control_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_rb_control *c = *(jc_rb_control **)((char *)(intptr_t)o + 8);
  if (c == NULL) {
    c = (jc_rb_control *)GC_MALLOC(sizeof(jc_rb_control));
    c->no_fallback = 0;
    c->formats = 3;
    *(jc_rb_control **)((char *)(intptr_t)o + 8) = c;
  }
  return c;
}

void jc_rb_control_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_rb_control *c = (jc_rb_control *)GC_MALLOC(sizeof(jc_rb_control));
  c->no_fallback = 0;
  c->formats = 3;
  *(jc_rb_control **)((char *)(intptr_t)o + 8) = c;
}

int64_t jc_rb_format_class(void) {
  int64_t list = rb_new_arraylist();
  jc_list_add(list, str_cstr("java.class"));
  return list;
}
int64_t jc_rb_format_properties(void) {
  int64_t list = rb_new_arraylist();
  jc_list_add(list, str_cstr("java.properties"));
  return list;
}
int64_t jc_rb_format_default(void) {
  int64_t list = rb_new_arraylist();
  jc_list_add(list, str_cstr("java.class"));
  jc_list_add(list, str_cstr("java.properties"));
  return list;
}

static int rb_formats_from_list(int64_t list) {
  if (list == 0) jc_throw_null();
  jc_list *l = (jc_list *)(intptr_t)list;
  int mask = 0;
  for (int32_t i = 0; i < l->size; i++) {
    int64_t s = l->elems[i];
    if (s == 0) continue;
    char *v = to_utf8(s);
    if (strcmp(v, "java.class") == 0) mask |= 1;
    else if (strcmp(v, "java.properties") == 0) mask |= 2;
  }
  if (mask == 0) mask = 3;
  return mask;
}

int64_t jc_rb_control_get(int64_t formats, int32_t no_fallback) {
  jc_class *k = jc_class_for_name("java/util/ResourceBundle$Control");
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t id = (int64_t)(intptr_t)o;
  jc_rb_control_init(id);
  control_of(id)->formats = rb_formats_from_list(formats);
  control_of(id)->no_fallback = no_fallback;
  return id;
}

int64_t jc_rb_control_getFormats(int64_t o, int64_t baseName) {
  (void)baseName;
  int fmt = control_of(o)->formats;
  int64_t list = rb_new_arraylist();
  if (fmt & 1) jc_list_add(list, str_cstr("java.class"));
  if (fmt & 2) jc_list_add(list, str_cstr("java.properties"));
  return list;
}

static int64_t rb_default_candidates(int64_t locale) {
  int64_t list = rb_new_arraylist();
  jc_locale_state *l = locale_state(locale);
  char *lang = to_utf8(l->lang);
  char *country = to_utf8(l->country);
  char *variant = to_utf8(l->variant);
  if (lang[0] == '\0' && country[0] == '\0' && variant[0] == '\0') {
    jc_list_add(list, jc_locale_const(0));
    return list;
  }
  if (variant[0] != '\0') jc_list_add(list, locale_from_parts(lang, country, variant, "", 1));
  if (country[0] != '\0') jc_list_add(list, locale_from_parts(lang, country, "", "", 1));
  if (lang[0] != '\0') jc_list_add(list, locale_from_parts(lang, "", "", "", 1));
  jc_list_add(list, jc_locale_const(0));
  return list;
}

int64_t jc_rb_control_getCandidateLocales(int64_t o, int64_t baseName, int64_t locale) {
  (void)o; (void)baseName;
  return rb_default_candidates(locale);
}

int64_t jc_rb_toBundleName_c(int64_t baseName, int64_t locale) {
  char *base = to_utf8(baseName);
  jc_locale_state *l = locale_state(locale);
  char *lang = to_utf8(l->lang);
  char *country = to_utf8(l->country);
  char *variant = to_utf8(l->variant);
  if (lang[0] == '\0' && country[0] == '\0' && variant[0] == '\0') return baseName;
  char buf[512];
  snprintf(buf, sizeof buf, "%s_%s", base, lang);
  if (country[0] != '\0') {
    strncat(buf, "_", sizeof buf - strlen(buf) - 1);
    strncat(buf, country, sizeof buf - strlen(buf) - 1);
  }
  if (variant[0] != '\0') {
    strncat(buf, "_", sizeof buf - strlen(buf) - 1);
    strncat(buf, variant, sizeof buf - strlen(buf) - 1);
  }
  return str_cstr(buf);
}

int64_t jc_rb_control_toBundleName(int64_t o, int64_t baseName, int64_t locale) {
  (void)o;
  return jc_rb_toBundleName_c(baseName, locale);
}

int64_t jc_rb_control_toResourceName(int64_t o, int64_t bundleName, int64_t suffix) {
  (void)o;
  char *b = to_utf8(bundleName);
  char *suf = to_utf8(suffix);
  char buf[640];
  size_t n = 0;
  for (size_t i = 0; b[i] != '\0' && n + 2 < sizeof buf; i++) buf[n++] = b[i] == '.' ? '/' : b[i];
  if (suf[0] != '\0') {
    if (n + 1 < sizeof buf) buf[n++] = '.';
    for (size_t i = 0; suf[i] != '\0' && n + 1 < sizeof buf; i++) buf[n++] = suf[i];
  }
  buf[n] = '\0';
  return str_cstr(buf);
}

int64_t jc_rb_control_getFallbackLocale(int64_t o, int64_t baseName, int64_t locale) {
  (void)baseName;
  if (control_of(o)->no_fallback) return 0;
  int64_t def = jc_locale_getDefault();
  if (jc_locale_equals(def, locale)) return 0;
  return def;
}

/* ResourceBundle.getBundle implementation */
static int rb_class_is_bundle(jc_class *k) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (strcmp(c->name, "java/util/ResourceBundle") == 0) return 1;
  }
  return 0;
}

static int64_t rb_try_class(const char *bundleName) {
  char internal[512];
  size_t n = 0;
  for (size_t i = 0; bundleName[i] != '\0' && n + 1 < sizeof internal; i++) {
    internal[n++] = bundleName[i] == '.' ? '/' : bundleName[i];
  }
  internal[n] = '\0';
  jc_class *k = jc_class_for_name(internal);
  if (k == NULL || !rb_class_is_bundle(k)) return 0;
  if (!jc_reflect_has_noarg_ctor((int64_t)(intptr_t)k)) return 0;
  return jc_reflect_class_newInstance((int64_t)(intptr_t)k);
}

static int64_t rb_try_properties(const char *bundleName, int64_t locale, int64_t baseName) {
  char *b = to_utf8(jc_rb_toResourceName_plain(bundleName, "properties"));
  int32_t len = 0;
  const char *data = jc_find_resource(b, &len);
  if (data == NULL) return 0;
  return rb_new_prop_from_bytes(data, len, locale, baseName);
}

/* helper used above and by Control */
int64_t jc_rb_toResourceName_plain(const char *bundleName, const char *suffix) {
  char buf[640];
  size_t n = 0;
  for (size_t i = 0; bundleName[i] != '\0' && n + 2 < sizeof buf; i++) {
    buf[n++] = bundleName[i] == '.' ? '/' : bundleName[i];
  }
  if (suffix[0] != '\0') {
    if (n + 1 < sizeof buf) buf[n++] = '.';
    for (size_t i = 0; suffix[i] != '\0' && n + 1 < sizeof buf; i++) buf[n++] = suffix[i];
  }
  buf[n] = '\0';
  return str_cstr(buf);
}

typedef struct jc_rb_cache_entry {
  int64_t key;
  int64_t bundle;
} jc_rb_cache_entry;
static jc_rb_cache_entry *g_rb_cache;
static int32_t g_rb_cache_count, g_rb_cache_cap;

static int64_t rb_cache_get(int64_t key) {
  for (int32_t i = 0; i < g_rb_cache_count; i++) {
    if (jc_str_equals(g_rb_cache[i].key, key)) return g_rb_cache[i].bundle;
  }
  return 0;
}

static void rb_cache_put(int64_t key, int64_t bundle) {
  for (int32_t i = 0; i < g_rb_cache_count; i++) {
    if (jc_str_equals(g_rb_cache[i].key, key)) {
      g_rb_cache[i].bundle = bundle;
      return;
    }
  }
  if (g_rb_cache_count == g_rb_cache_cap) {
    int32_t nc = g_rb_cache_cap ? g_rb_cache_cap * 2 : 32;
    jc_rb_cache_entry *n = (jc_rb_cache_entry *)GC_MALLOC(sizeof(jc_rb_cache_entry) * (size_t)nc);
    if (g_rb_cache_count > 0) memcpy(n, g_rb_cache, sizeof(jc_rb_cache_entry) * (size_t)g_rb_cache_count);
    g_rb_cache = n;
    g_rb_cache_cap = nc;
  }
  g_rb_cache[g_rb_cache_count].key = key;
  g_rb_cache[g_rb_cache_count].bundle = bundle;
  g_rb_cache_count++;
}

static int64_t rb_getBundle_impl(int64_t baseName, int64_t locale, int64_t control) {
  if (baseName == 0 || locale == 0) jc_throw_null();
  int64_t cands = 0;
  int64_t formats = 0;
  int64_t fallback = 0;
  if (control != 0) {
    int64_t args[2] = {baseName, locale};
    jc_reflect_try_invoke(control, "getCandidateLocales", 2, args, &cands);
    if (formats == 0) jc_reflect_try_invoke(control, "getFormats", 1, &baseName, &formats);
    int32_t has_fallback_override = jc_reflect_try_invoke(control, "getFallbackLocale", 2, args, &fallback);
    if (!has_fallback_override && fallback == 0 && !control_of(control)->no_fallback) {
      int64_t def = jc_locale_getDefault();
      if (!jc_locale_equals(def, locale)) fallback = def;
    }
  }
  if (cands == 0) cands = rb_default_candidates(locale);
  int fmt_mask = 3;
  if (formats != 0) fmt_mask = rb_formats_from_list(formats);
  else if (control != 0) fmt_mask = control_of(control)->formats;
  else if (control != 0) fmt_mask = 3;

  int64_t final_cands = rb_new_arraylist();
  jc_list *cl = (jc_list *)(intptr_t)cands;
  for (int32_t i = 0; i < cl->size; i++) {
    int64_t loc = cl->elems[i];
    jc_locale_state *l = locale_state(loc);
    char *lang = to_utf8(l->lang);
    if (lang[0] == '\0' && to_utf8(l->country)[0] == '\0') continue;
    jc_list_add(final_cands, loc);
  }
  if (fallback != 0) {
    int64_t cands2 = 0;
    int64_t args2[2] = {baseName, fallback};
    if (control != 0) jc_reflect_try_invoke(control, "getCandidateLocales", 2, args2, &cands2);
    if (cands2 == 0) cands2 = rb_default_candidates(fallback);
    jc_list *fl = (jc_list *)(intptr_t)cands2;
    for (int32_t i = 0; i < fl->size; i++) {
      int64_t loc = fl->elems[i];
      jc_locale_state *l = locale_state(loc);
      if (to_utf8(l->lang)[0] == '\0' && to_utf8(l->country)[0] == '\0') continue;
      jc_list_add(final_cands, loc);
    }
  }
  jc_list_add(final_cands, jc_locale_const(0));

  int64_t first_bundle = 0, prev = 0;
  jc_list *fl = (jc_list *)(intptr_t)final_cands;
  for (int32_t i = 0; i < fl->size; i++) {
    int64_t loc = fl->elems[i];
    int64_t bundleName = 0;
    if (control != 0) {
      int64_t bargs[2] = {baseName, loc};
      jc_reflect_try_invoke(control, "toBundleName", 2, bargs, &bundleName);
    }
    if (bundleName == 0) bundleName = jc_rb_toBundleName_c(baseName, loc);
    char *bn = to_utf8(bundleName);
    int64_t found = rb_cache_get(bundleName);
    if (found == 0) {
      if (fmt_mask & 1) found = rb_try_class(bn);
      if (found == 0 && (fmt_mask & 2)) {
        found = rb_try_properties(bn, loc, baseName);
      }
      if (found != 0) rb_cache_put(bundleName, found);
    }
    if (found != 0) {
      jc_rb *rb = rb_of(found);
      rb->locale = loc;
      rb->baseName = baseName;
      if (first_bundle == 0) first_bundle = found;
      if (prev != 0) rb_of(prev)->parent = found;
      prev = found;
    }
  }
  if (first_bundle == 0) {
    char buf[512];
    char *base = to_utf8(baseName);
    char *loc = to_utf8(jc_locale_toLanguageTag(locale));
    snprintf(buf, sizeof buf, "Can't find bundle for base name %s, locale %s", base, loc);
    jc_throw_class(jc_class_for_name("java/util/MissingResourceException"), buf);
  }
  return first_bundle;
}

int64_t jc_rb_getBundle(int64_t baseName) {
  return rb_getBundle_impl(baseName, jc_locale_getDefault(), 0);
}

int64_t jc_rb_getBundle_locale(int64_t baseName, int64_t locale) {
  return rb_getBundle_impl(baseName, locale, 0);
}

int64_t jc_rb_getBundle_loader(int64_t baseName, int64_t locale, int64_t loader) {
  (void)loader;
  return rb_getBundle_impl(baseName, locale, 0);
}

int64_t jc_rb_getBundle_control(int64_t baseName, int64_t locale, int64_t control) {
  return rb_getBundle_impl(baseName, locale, control);
}

int64_t jc_rb_getBundle_loader_control(int64_t baseName, int64_t locale, int64_t loader, int64_t control) {
  (void)loader;
  return rb_getBundle_impl(baseName, locale, control);
}

/* ------------------------------------------------------------ Collator */

typedef struct jc_collator {
  int64_t locale;
  int32_t strength;
  int32_t decomposition;
  int64_t rules;
} jc_collator;

static jc_collator *collator_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_collator *c = *(jc_collator **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

static int64_t collator_alloc(void) {
  jc_class *k = jc_class_for_name("java/text/RuleBasedCollator");
  if (k == NULL) k = jc_class_for_name("java/text/Collator");
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t id = (int64_t)(intptr_t)o;
  jc_collator *c = (jc_collator *)GC_MALLOC(sizeof(jc_collator));
  c->locale = jc_locale_getDefault();
  c->strength = 2; /* TERTIARY */
  c->decomposition = 0; /* NO_DECOMPOSITION for Collator.getInstance */
  c->rules = str_cstr("");
  *(jc_collator **)((char *)o + 8) = c;
  return id;
}

void jc_collator_init(int64_t o) {
  (void)collator_alloc();
  jc_collator *c = (jc_collator *)GC_MALLOC(sizeof(jc_collator));
  c->locale = jc_locale_getDefault();
  c->strength = 2;
  c->decomposition = 1;
  c->rules = str_cstr("");
  *(jc_collator **)((char *)(intptr_t)o + 8) = c;
}

void jc_rbc_init(int64_t o, int64_t rules) {
  jc_collator *c = (jc_collator *)GC_MALLOC(sizeof(jc_collator));
  c->locale = jc_locale_getDefault();
  c->strength = 2;
  c->decomposition = 1; /* RuleBasedCollator(rules) defaults to CANONICAL */
  c->rules = rules != 0 ? rules : str_cstr("");
  *(jc_collator **)((char *)(intptr_t)o + 8) = c;
}

int64_t jc_collator_getInstance(void) { return collator_alloc(); }
int64_t jc_collator_getInstance_locale(int64_t locale) {
  if (locale == 0) jc_throw_null();
  int64_t o = collator_alloc();
  collator_of(o)->locale = locale;
  return o;
}
int32_t jc_collator_getStrength(int64_t o) { return collator_of(o)->strength; }
void jc_collator_setStrength(int64_t o, int32_t v) { collator_of(o)->strength = v; }
int32_t jc_collator_getDecomposition(int64_t o) { return collator_of(o)->decomposition; }
void jc_collator_setDecomposition(int64_t o, int32_t v) { collator_of(o)->decomposition = v; }
int64_t jc_collator_getLocale(int64_t o) { return collator_of(o)->locale; }
int64_t jc_rbc_getRules(int64_t o) { return collator_of(o)->rules; }
int32_t jc_collator_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_collator *a = collator_of(o);
  jc_collator *b = collator_of(other);
  return a->strength == b->strength && a->decomposition == b->decomposition;
}

int32_t jc_collator_hashCode(int64_t o) {
  jc_collator *c = collator_of(o);
  return jc_locale_hashCode(c->locale) * 31 + c->strength * 7 + c->decomposition;
}

int64_t jc_collator_clone(int64_t o) {
  jc_collator *c = collator_of(o);
  int64_t r = collator_alloc();
  *collator_of(r) = *c;
  return r;
}

enum { COLL_MAX = 1024 };
typedef struct { uint32_t primary, secondary, tertiary; } CollEl;

typedef struct {
  CollEl e[COLL_MAX];
  int n;
} CollSeq;

static uint32_t lower_cp(uint32_t c) {
  if (c >= 'A' && c <= 'Z') return c + 32;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
  return c;
}

/* decompose_latin maps common precomposed Latin letters to base+accent.
 * Returns the number of primary elements (1 or 2). */
static int decompose_latin(uint32_t c, uint32_t *base, int *accent, uint32_t *expansion) {
  *accent = 0;
  *expansion = 0;
  uint32_t u = (c >= 'A' && c <= 'Z') ? c + 32 : ((c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c);
  switch (u) {
    case 0xE0: *base = 'a'; *accent = 2; return 1;
    case 0xE1: *base = 'a'; *accent = 1; return 1;
    case 0xE2: *base = 'a'; *accent = 3; return 1;
    case 0xE3: *base = 'a'; *accent = 6; return 1;
    case 0xE4: *base = 'a'; *accent = 4; return 1;
    case 0xE5: *base = 'a'; *accent = 7; return 1;
    case 0xE6: *base = 'a'; *expansion = 'e'; return 2;
    case 0xE7: *base = 'c'; *accent = 5; return 1;
    case 0xE8: *base = 'e'; *accent = 2; return 1;
    case 0xE9: *base = 'e'; *accent = 1; return 1;
    case 0xEA: *base = 'e'; *accent = 3; return 1;
    case 0xEB: *base = 'e'; *accent = 4; return 1;
    case 0xEC: *base = 'i'; *accent = 2; return 1;
    case 0xED: *base = 'i'; *accent = 1; return 1;
    case 0xEE: *base = 'i'; *accent = 3; return 1;
    case 0xEF: *base = 'i'; *accent = 4; return 1;
    case 0xF0: *base = 'd'; *accent = 8; return 1;
    case 0xF1: *base = 'n'; *accent = 6; return 1;
    case 0xF2: *base = 'o'; *accent = 2; return 1;
    case 0xF3: *base = 'o'; *accent = 1; return 1;
    case 0xF4: *base = 'o'; *accent = 3; return 1;
    case 0xF5: *base = 'o'; *accent = 6; return 1;
    case 0xF6: *base = 'o'; *accent = 4; return 1;
    case 0xF8: *base = 'o'; *accent = 8; return 1;
    case 0xF9: *base = 'u'; *accent = 2; return 1;
    case 0xFA: *base = 'u'; *accent = 1; return 1;
    case 0xFB: *base = 'u'; *accent = 3; return 1;
    case 0xFC: *base = 'u'; *accent = 4; return 1;
    case 0xFD: *base = 'y'; *accent = 1; return 1;
    case 0xFE: *base = 't'; *accent = 8; return 1;
    case 0xFF: *base = 'y'; *accent = 4; return 1;
    case 0xDF: *base = 's'; *expansion = 's'; return 2;
    case 0x153: *base = 'o'; *expansion = 'e'; return 2;
    case 0x111: *base = 'd'; *accent = 8; return 1;
    case 0x131: *base = 'i'; *accent = 0; return 1;
    case 0x17F: *base = 's'; *accent = 0; return 1;
    case 0x141: *base = 'l'; *accent = 8; return 1;
    case 0x142: *base = 'l'; *accent = 8; return 1;
    case 0x152: *base = 'o'; *expansion = 'e'; return 2;
    default: break;
  }
  if (u >= 0x100 && u <= 0x17F) {
    static const uint32_t bases[128] = {
      'a','a','a','a','a','a','c','c','c','c','c','c','d','d','d','d',
      'e','e','e','e','e','e','e','e','e','e','g','g','g','g','g','g',
      'g','g','h','h','h','h','i','i','i','i','i','i','i','i','i','i',
      'i','i','j','j','k','k','k','l','l','l','l','l','l','l','n','n',
      'n','n','n','n','n','n','o','o','o','o','o','o','o','o','o','o',
      'r','r','r','r','r','r','s','s','s','s','s','s','s','s','t','t',
      't','t','t','u','u','u','u','u','u','u','u','u','u','u','u','w',
      'w','y','y','y','y','z','z','z','z','z','z','s','s','s'
    };
    *base = bases[u - 0x100];
    *accent = 10 + (int)((u - 0x100) % 7);
    return 1;
  }
  *base = u;
  return 1;
}

static uint32_t coll_rule_weight(int64_t rules_obj, uint32_t cp, int *found) {
  *found = 0;
  if (rules_obj == 0) return 0;
  char *rules = to_utf8(rules_obj);
  if (rules == NULL) return 0;
  int idx = 0;
  for (size_t i = 0; rules[i] != '\0';) {
    if (rules[i] != '<') { i++; continue; }
    while (rules[i] == '<') i++;
    while (rules[i] == ' ' || rules[i] == '\t' || rules[i] == '\n') i++;
    if (rules[i] == '\0' || rules[i] == '<') continue;
    uint32_t tok = 0;
    if (rules[i] == '\'') {
      i++;
      if (rules[i] != '\0') tok = (unsigned char)rules[i++];
      while (rules[i] != '\0' && rules[i] != '\'') i++;
      if (rules[i] == '\'') i++;
    } else {
      unsigned char c = (unsigned char)rules[i];
      if (c < 0x80) { tok = c; i++; }
      else {
        int extra = (c >> 5) == 6 ? 1 : ((c >> 4) == 14 ? 2 : 0);
        tok = c & (0xFF >> (extra + 2));
        i++;
        for (int k = 0; k < extra && rules[i] != '\0'; k++) tok = (tok << 6) | ((unsigned char)rules[i++] & 0x3F);
      }
    }
    if (tok != 0) {
      if (tok == cp) { *found = 1; return (uint32_t)(100 + idx * 10); }
      idx++;
    }
  }
  return 0;
}

static void coll_seq_rules(int64_t str, int64_t locale, int64_t rules, CollSeq *out) {
  int has_rules = 0;
  if (rules != 0) {
    char *r = to_utf8(rules);
    if (r != NULL && strchr(r, '<') != NULL) has_rules = 1;
  }
  out->n = 0;
  if (str == 0) return;
  jc_string *s = (jc_string *)(intptr_t)str;
  char *lang = to_utf8(jc_locale_getLanguage(locale));
  int swedish = strcmp(lang, "sv") == 0 || strcmp(lang, "fi") == 0;
  int danish = strcmp(lang, "da") == 0 || strcmp(lang, "nb") == 0 || strcmp(lang, "no") == 0;
  for (int32_t i = 0; i < s->length && out->n < COLL_MAX; i++) {
    uint32_t c = s->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s->length &&
        s->chars[i + 1] >= 0xDC00 && s->chars[i + 1] <= 0xDFFF) {
      c = 0x10000 + ((c - 0xD800) << 10) + (s->chars[i + 1] - 0xDC00);
      i++;
    }
    int upper = (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7);
    int tertiary = upper ? 2 : 1;
    uint32_t base = c, exp = 0;
    int accent = 0, expn = 0;
    uint32_t lc = lower_cp(c);
    if (swedish && (lc == 0xE5 || lc == 0xE4 || lc == 0xF6)) {
      base = lc == 0xE5 ? 1000 : (lc == 0xE4 ? 1001 : 1002);
      accent = 0;
    } else if (danish && (lc == 0xE6 || lc == 0xF8 || lc == 0xE5)) {
      base = lc == 0xE6 ? 1000 : (lc == 0xF8 ? 1001 : 1002);
      accent = 0;
    } else if (c <= 0x17F || (c >= 0xC0 && c <= 0xFF)) {
      expn = decompose_latin(c, &base, &accent, &exp);
    } else if (c >= 0x391 && c <= 0x3C9) {
      base = c;
    }
    if (has_rules && expn != 2) {
      int found = 0;
      uint32_t w = coll_rule_weight(rules, base, &found);
      if (!found) w = coll_rule_weight(rules, lc, &found);
      base = found ? w : base + 10000;
    }
    if (expn == 2) {
      out->e[out->n++] = (CollEl){base, (uint32_t)accent + 1, tertiary};
      if (out->n < COLL_MAX) out->e[out->n++] = (CollEl){exp, (uint32_t)accent + 1, tertiary + 1};
    } else {
      out->e[out->n++] = (CollEl){base, (uint32_t)accent + 1, tertiary};
    }
  }
}

static int coll_compare_seq(const CollSeq *a, const CollSeq *b, int strength, int secondary_backwards) {
  int n = a->n < b->n ? a->n : b->n;
  for (int i = 0; i < n; i++) {
    if (a->e[i].primary != b->e[i].primary) return a->e[i].primary < b->e[i].primary ? -1 : 1;
  }
  if (a->n != b->n) return a->n < b->n ? -1 : 1;
  if (strength == 0) return 0;
  if (secondary_backwards) {
    for (int i = n - 1; i >= 0; i--) {
      if (a->e[i].secondary != b->e[i].secondary) return a->e[i].secondary < b->e[i].secondary ? -1 : 1;
    }
  } else {
    for (int i = 0; i < n; i++) {
      if (a->e[i].secondary != b->e[i].secondary) return a->e[i].secondary < b->e[i].secondary ? -1 : 1;
    }
  }
  if (strength == 1) return 0;
  for (int i = 0; i < n; i++) {
    if (a->e[i].tertiary != b->e[i].tertiary) return a->e[i].tertiary < b->e[i].tertiary ? -1 : 1;
  }
  return 0;
}

static int coll_locale_secondary_backwards(int64_t locale) {
  char *lang = to_utf8(jc_locale_getLanguage(locale));
  return strcmp(lang, "fr") == 0;
}

int32_t jc_collator_compare(int64_t o, int64_t a, int64_t b) {
  if (a == 0 || b == 0) jc_throw_null();
  jc_collator *c = collator_of(o);
  if (a == b) return 0;
  CollSeq sa, sb;
  coll_seq_rules(a, c->locale, c->rules, &sa);
  coll_seq_rules(b, c->locale, c->rules, &sb);
  int r = coll_compare_seq(&sa, &sb, c->strength, coll_locale_secondary_backwards(c->locale));
  if (r == 0 && c->strength == 3) r = jc_str_compareTo(a, b);
  return (int32_t)r;
}

typedef struct jc_ckey {
  int64_t source;
  int64_t locale;
  int64_t rules;
  int32_t strength;
} jc_ckey;

static int64_t ckey_alloc(int64_t source, int64_t locale, int64_t rules, int32_t strength) {
  jc_class *k = jc_class_for_name("java/text/CollationKey");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_ckey *c = (jc_ckey *)GC_MALLOC(sizeof(jc_ckey));
  c->source = source;
  c->locale = locale;
  c->rules = rules;
  c->strength = strength;
  *(jc_ckey **)((char *)o + 8) = c;
  return (int64_t)(intptr_t)o;
}

static jc_ckey *ckey_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_ckey *c = *(jc_ckey **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

int64_t jc_collator_getCollationKey(int64_t o, int64_t source) {
  if (source == 0) jc_throw_null();
  jc_collator *c = collator_of(o);
  return ckey_alloc(source, c->locale, c->rules, c->strength);
}

int32_t jc_ckey_compareTo(int64_t o, int64_t other) {
  if (other == 0) jc_throw_null();
  jc_ckey *a = ckey_of(o), *b = ckey_of(other);
  if (a->source == b->source) return 0;
  CollSeq sa, sb;
  coll_seq_rules(a->source, a->locale, a->rules, &sa);
  coll_seq_rules(b->source, a->locale, a->rules, &sb);
  int r = coll_compare_seq(&sa, &sb, a->strength, coll_locale_secondary_backwards(a->locale));
  if (r == 0) r = jc_str_compareTo(a->source, b->source);
  return r < 0 ? -1 : (r > 0 ? 1 : 0);
}

int64_t jc_ckey_toByteArray(int64_t o) {
  jc_ckey *c = ckey_of(o);
  CollSeq s;
  coll_seq_rules(c->source, c->locale, c->rules, &s);
  jc_class *ak = jc_class_for_name("[B");
  jc_array *a = (jc_array *)jc_newarray(ak, s.n * 3, 1);
  for (int i = 0; i < s.n; i++) {
    a->data[i * 3] = (char)(s.e[i].primary >> 8);
    a->data[i * 3 + 1] = (char)(s.e[i].secondary & 0x7F);
    a->data[i * 3 + 2] = (char)(s.e[i].tertiary & 0x7F);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_ckey_getSourceString(int64_t o) { return ckey_of(o)->source; }
void jc_locale_set_ckey_source(int64_t o, int64_t source) {
  if (o == 0) jc_throw_null();
  jc_ckey *c = (jc_ckey *)GC_MALLOC(sizeof(jc_ckey));
  memset(c, 0, sizeof *c);
  c->source = source;
  c->strength = 2;
  *(jc_ckey **)((char *)(intptr_t)o + 8) = c;
}

/* ------------------------------------------------------- BreakIterator */

typedef struct jc_bi {
  int32_t kind; /* 0 char, 1 word, 2 line, 3 sentence */
  int64_t text;
  int32_t *bounds;
  int32_t count;
  int32_t idx;
} jc_bi;

static jc_bi *bi_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_bi *b = *(jc_bi **)((char *)(intptr_t)o + 8);
  if (b == NULL) jc_throw_null();
  return b;
}

static void bi_add(int32_t **bounds, int32_t *count, int32_t *cap, int32_t v) {
  if (*count > 0 && (*bounds)[*count - 1] == v) return;
  if (*count == *cap) {
    *cap = *cap ? *cap * 2 : 32;
    *bounds = (int32_t *)realloc(*bounds, sizeof(int32_t) * (size_t)*cap);
  }
  (*bounds)[(*count)++] = v;
}

static int is_word_char(uint16_t c) {
  if (c >= 128) return 1;
  return isalnum((int)c) || c == '_';
}
static int is_connector(uint16_t c) {
  return c == '_' || c == '-' || c == '\'' || c == 0x2019 || c == '.';
}
static int is_bi_space(uint16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == 0x00A0;
}

static void bi_rebuild(jc_bi *b) {
  if (b->bounds != NULL) { free(b->bounds); b->bounds = NULL; }
  b->count = 0;
  b->idx = 0;
  int32_t cap = 0;
  int64_t text = b->text;
  int32_t len = text != 0 ? ((jc_string *)(intptr_t)text)->length : 0;
  uint16_t *ch = text != 0 ? ((jc_string *)(intptr_t)text)->chars : NULL;
  bi_add(&b->bounds, &b->count, &cap, 0);
  if (b->kind == 0) {
    int32_t i = 0;
    while (i < len) {
      uint16_t c = ch[i];
      int32_t step = 1;
      if (c >= 0xD800 && c <= 0xDBFF && i + 1 < len && ch[i + 1] >= 0xDC00 && ch[i + 1] <= 0xDFFF) step = 2;
      i += step;
      while (i < len && ch[i] >= 0x0300 && ch[i] <= 0x036F) i++;
      bi_add(&b->bounds, &b->count, &cap, i);
    }
  } else if (b->kind == 1) {
    int32_t i = 0;
    while (i < len) {
      uint16_t c = ch[i];
      if (is_bi_space(c)) {
        while (i < len && is_bi_space(ch[i])) i++;
        bi_add(&b->bounds, &b->count, &cap, i);
      } else if (is_word_char(c)) {
        i++;
        while (i < len) {
          uint16_t d = ch[i];
          if (is_word_char(d)) { i++; continue; }
          if (is_connector(d) && i + 1 < len && is_word_char(ch[i + 1])) { i += 2; continue; }
          break;
        }
        bi_add(&b->bounds, &b->count, &cap, i);
      } else {
        i++;
        while (i < len && !is_word_char(ch[i]) && !is_bi_space(ch[i]) && !is_connector(ch[i])) i++;
        bi_add(&b->bounds, &b->count, &cap, i);
      }
    }
  } else if (b->kind == 2) {
    int32_t i = 0;
    while (i < len) {
      uint16_t c = ch[i];
      i++;
      if (is_bi_space(c) || c == '-' || c == 0x2010 || c == 0x2013 || c == 0x2014) {
        if (c == ' ' || c == '\t') {
          while (i < len && (ch[i] == ' ' || ch[i] == '\t')) i++;
        }
        bi_add(&b->bounds, &b->count, &cap, i);
      }
    }
  } else {
    int32_t i = 0;
    while (i < len) {
      uint16_t c = ch[i];
      if (c == '.' || c == '!' || c == '?') {
        if (c == '.' && i + 1 < len && ch[i + 1] >= '0' && ch[i + 1] <= '9') { i++; continue; }
        i++;
        while (i < len && (ch[i] == '"' || ch[i] == '\'' || ch[i] == ')' || ch[i] == ']' || ch[i] == 0x201D || ch[i] == 0x2019)) i++;
        while (i < len && is_bi_space(ch[i])) i++;
        bi_add(&b->bounds, &b->count, &cap, i);
      } else {
        i++;
      }
    }
  }
  bi_add(&b->bounds, &b->count, &cap, len);
}

static int64_t bi_alloc(int32_t kind, int64_t locale) {
  (void)locale;
  jc_class *k = jc_class_for_name("java/text/BreakIterator");
  jc_object *o = (jc_object *)jc_alloc(k);
  int64_t id = (int64_t)(intptr_t)o;
  jc_bi *b = (jc_bi *)GC_MALLOC(sizeof(jc_bi));
  b->kind = kind;
  b->text = str_cstr("");
  b->bounds = NULL;
  b->count = 0;
  b->idx = 0;
  *(jc_bi **)((char *)o + 8) = b;
  bi_rebuild(b);
  return id;
}

int64_t jc_bi_getCharacterInstance(void) { return bi_alloc(0, 0); }
int64_t jc_bi_getCharacterInstance_locale(int64_t l) { return bi_alloc(0, l); }
int64_t jc_bi_getWordInstance(void) { return bi_alloc(1, 0); }
int64_t jc_bi_getWordInstance_locale(int64_t l) { return bi_alloc(1, l); }
int64_t jc_bi_getLineInstance(void) { return bi_alloc(2, 0); }
int64_t jc_bi_getLineInstance_locale(int64_t l) { return bi_alloc(2, l); }
int64_t jc_bi_getSentenceInstance(void) { return bi_alloc(3, 0); }
int64_t jc_bi_getSentenceInstance_locale(int64_t l) { return bi_alloc(3, l); }

void jc_bi_setText(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  jc_bi *b = bi_of(o);
  b->text = text;
  bi_rebuild(b);
}
int64_t jc_bi_getText(int64_t o) { return bi_of(o)->text; }
int32_t jc_bi_first(int64_t o) { jc_bi *b = bi_of(o); b->idx = 0; return b->count > 0 ? b->bounds[0] : -1; }
int32_t jc_bi_last(int64_t o) {
  jc_bi *b = bi_of(o);
  if (b->count == 0) return -1;
  b->idx = b->count - 1;
  return b->bounds[b->idx];
}
int32_t jc_bi_next(int64_t o) {
  jc_bi *b = bi_of(o);
  if (b->idx + 1 < b->count) { b->idx++; return b->bounds[b->idx]; }
  return -1;
}
int32_t jc_bi_next_n(int64_t o, int32_t n) {
  jc_bi *b = bi_of(o);
  if (n == 0) return b->count > 0 ? b->bounds[b->idx] : -1;
  if (n > 0) {
    int32_t r = b->count > 0 ? b->bounds[b->idx] : -1;
    for (int32_t i = 0; i < n; i++) {
      if (b->idx + 1 >= b->count) return -1;
      b->idx++;
      r = b->bounds[b->idx];
    }
    return r;
  }
  int32_t r = b->count > 0 ? b->bounds[b->idx] : -1;
  for (int32_t i = 0; i < -n; i++) {
    if (b->idx <= 0) return -1;
    b->idx--;
    r = b->bounds[b->idx];
  }
  return r;
}
int32_t jc_bi_previous(int64_t o) {
  jc_bi *b = bi_of(o);
  if (b->idx > 0) { b->idx--; return b->bounds[b->idx]; }
  return -1;
}
int32_t jc_bi_current(int64_t o) {
  jc_bi *b = bi_of(o);
  return b->count > 0 && b->idx >= 0 && b->idx < b->count ? b->bounds[b->idx] : -1;
}
int32_t jc_bi_following(int64_t o, int32_t offset) {
  jc_bi *b = bi_of(o);
  for (int32_t i = 0; i < b->count; i++) if (b->bounds[i] > offset) { b->idx = i; return b->bounds[i]; }
  return -1;
}
int32_t jc_bi_preceding(int64_t o, int32_t offset) {
  jc_bi *b = bi_of(o);
  for (int32_t i = b->count - 1; i >= 0; i--) if (b->bounds[i] < offset) { b->idx = i; return b->bounds[i]; }
  return -1;
}
int32_t jc_bi_isBoundary(int64_t o, int32_t offset) {
  jc_bi *b = bi_of(o);
  for (int32_t i = 0; i < b->count; i++) if (b->bounds[i] == offset) return 1;
  return 0;
}
int64_t jc_bi_clone(int64_t o) {
  jc_bi *b = bi_of(o);
  int64_t r = bi_alloc(b->kind, 0);
  jc_bi_setText(r, b->text);
  bi_of(r)->idx = b->idx;
  return r;
}
