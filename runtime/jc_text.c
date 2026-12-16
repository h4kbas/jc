/* java.util.Date, java.text.SimpleDateFormat and java.text.DecimalFormat. */
#include "jc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <sys/time.h>
#endif

/* ------------------------------------------------------------- helpers */

static jc_string *as_str(int64_t s) {
  if (s == 0) jc_throw_null();
  return (jc_string *)(intptr_t)s;
}

static int64_t str_new(const char *bytes, int32_t len) { return jc_string_from_utf8(bytes, len); }

static int64_t str_cstr(const char *bytes) { return str_new(bytes, (int32_t)strlen(bytes)); }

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

static int64_t now_millis(void) {
#ifdef _WIN32
  return (int64_t)time(NULL) * 1000;
#else
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
#endif
}

/* split_tz decides between UTC and local time from a zone name. */
static int tz_is_utc(int64_t name) {
  if (name == 0) return 0;
  char *n = to_utf8(name);
  int utc = strcmp(n, "UTC") == 0 || strcmp(n, "GMT") == 0 || strcmp(n, "Etc/UTC") == 0 ||
            strcmp(n, "Z") == 0 || strcmp(n, "GMT+00:00") == 0;
  return utc;
}

static void fill_tm(int64_t millis, int utc, struct tm *out) {
  const char *id = utc ? "UTC" : to_utf8(jc_timezone_getID(jc_timezone_getDefault()));
  int y, mo, d, h, mi, sec, ms, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  jc_tz_civil_from_millis(millis, id, &y, &mo, &d, &h, &mi, &sec, &ms,
                          &wday, &yday, &isdst, &off, &dst);
  memset(out, 0, sizeof *out);
  out->tm_year = y - 1900;
  out->tm_mon = mo - 1;
  out->tm_mday = d;
  out->tm_hour = h;
  out->tm_min = mi;
  out->tm_sec = sec;
  out->tm_wday = wday;
  out->tm_yday = yday - 1;
  out->tm_isdst = isdst;
#ifndef _WIN32
  out->tm_gmtoff = off;
#endif
}

static int64_t tm_millis(struct tm *t, int utc, int32_t millis_part) {
#ifdef _WIN32
  time_t secs = utc ? _mkgmtime(t) : mktime(t);
#else
  time_t secs = utc ? timegm(t) : mktime(t);
#endif
  return (int64_t)secs * 1000 + millis_part;
}

/* ---------------------------------------------------------- java.util.Date */

static int64_t date_millis(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static void date_set(int64_t o, int64_t millis) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = millis;
}

void jc_date_init(int64_t o) { date_set(o, now_millis()); }
void jc_date_init_long(int64_t o, int64_t millis) { date_set(o, millis); }
int64_t jc_date_getTime(int64_t o) { return date_millis(o); }
void jc_date_setTime(int64_t o, int64_t millis) { date_set(o, millis); }
int32_t jc_date_before(int64_t o, int64_t other) { return date_millis(o) < date_millis(other); }
int32_t jc_date_after(int64_t o, int64_t other) { return date_millis(o) > date_millis(other); }
int32_t jc_date_compareTo(int64_t o, int64_t other) {
  int64_t a = date_millis(o), b = date_millis(other);
  return a < b ? -1 : (a > b ? 1 : 0);
}
int32_t jc_date_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (strcmp(jc_class_of(o)->name, "java/util/Date") != 0) return 0;
  if (strcmp(jc_class_of(other)->name, "java/util/Date") != 0) return 0;
  return date_millis(o) == date_millis(other);
}
int32_t jc_date_hashCode(int64_t o) {
  int64_t v = date_millis(o);
  return (int32_t)(v ^ (v >> 32));
}

int64_t jc_date_toString(int64_t o) {
  int64_t millis = date_millis(o);
  int64_t zone = jc_timezone_getDefault();
  char *zid = to_utf8(jc_timezone_getID(zone));
  int y, mo, d, h, mi, sec, ms, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  jc_tz_civil_from_millis(millis, zid, &y, &mo, &d, &h, &mi, &sec, &ms,
                          &wday, &yday, &isdst, &off, &dst);
  static const char *days[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char zbuf[64];
  jc_tz_abbr_for_id(zid, millis, zbuf, sizeof zbuf);
  char buf[160];
  snprintf(buf, sizeof buf, "%s %s %02d %02d:%02d:%02d %s %04d",
           days[wday % 7], months[(mo - 1) % 12], d, h, mi, sec, zbuf, y);
  return str_cstr(buf);
}

/* ------------------------------------------------------------ TimeZone */
/* TimeZone implementation lives in jc_calendar.c (with tzdb support). */

/* --------------------------------------------------- SimpleDateFormat */

typedef struct jc_sdf {
  int64_t pattern;
  int64_t zone; /* TimeZone object or 0 */
  int64_t locale;
  int32_t lenient;
  int32_t _pad;
  int64_t calendar;
  int64_t number_format;
  int64_t symbols;
} jc_sdf;

static jc_sdf *sdf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_sdf *s = *(jc_sdf **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

void jc_sdf_init(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  jc_sdf *s = (jc_sdf *)GC_MALLOC(sizeof(jc_sdf));
  s->pattern = pattern;
  s->zone = 0;
  s->locale = jc_locale_getDefault();
  s->lenient = 1;
  s->calendar = 0;
  s->number_format = 0;
  s->symbols = 0;
  *(jc_sdf **)((char *)(intptr_t)obj + 8) = s;
}

void jc_sdf_init_default(int64_t o) {
  jc_sdf_init(o, str_cstr("M/d/yy h:mm a"));
}

void jc_sdf_init_locale(int64_t o, int64_t pattern, int64_t locale) {
  jc_sdf_init(o, pattern);
  if (locale != 0) sdf_of(o)->locale = locale;
}

void jc_sdf_setTimeZone(int64_t o, int64_t zone) { sdf_of(o)->zone = zone; }

int64_t jc_sdf_getTimeZone(int64_t o) {
  jc_sdf *s = sdf_of(o);
  if (s->zone != 0) return s->zone;
  return jc_timezone_getDefault();
}

void jc_sdf_applyPattern(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  sdf_of(o)->pattern = pattern;
}

static const char *short_days[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *short_months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *long_months[12] = {"January", "February", "March", "April", "May", "June",
                                      "July", "August", "September", "October", "November", "December"};
static const char *long_days[7] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                   "Thursday", "Friday", "Saturday"};

static void append_int(char *out, size_t cap, size_t *n, int64_t v, int width) {
  char num[32];
  snprintf(num, sizeof num, "%lld", (long long)v);
  int len = (int)strlen(num);
  for (int i = len; i < width; i++) {
    if (*n + 1 < cap) out[(*n)++] = '0';
  }
  for (int i = 0; i < len; i++) {
    if (*n + 1 < cap) out[(*n)++] = num[i];
  }
}

int64_t jc_sdf_format_date(int64_t o, int64_t date) {
  jc_sdf *s = sdf_of(o);
  int64_t millis = date_millis(date);
  int64_t zone = s->zone != 0 ? s->zone : jc_timezone_getDefault();
  char *zid = to_utf8(jc_timezone_getID(zone));
  int year, month, day, hour, minute, second, msPart, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  jc_tz_civil_from_millis(millis, zid, &year, &month, &day, &hour, &minute,
                          &second, &msPart, &wday, &yday, &isdst, &off, &dst);
  char *pattern = to_utf8(s->pattern);
  size_t cap = strlen(pattern) * 16 + 512;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  int hour12 = (hour % 12) == 0 ? 12 : (hour % 12);
  for (size_t i = 0; pattern[i] != '\0'; i++) {
    char c = pattern[i];
    if (c == '\'') {
      i++;
      if (pattern[i] == '\'') {
        if (n + 1 < cap) out[n++] = '\'';
        continue;
      }
      while (pattern[i] != '\0' && pattern[i] != '\'') {
        if (n + 1 < cap) out[n++] = pattern[i];
        i++;
      }
      continue;
    }
    if (!isalpha((unsigned char)c)) {
      if (n + 1 < cap) out[n++] = c;
      continue;
    }
    int count = 1;
    while (pattern[i + count] == c) count++;
    switch (c) {
      case 'y':
        if (count == 2) append_int(out, cap, &n, (year % 100 + 100) % 100, 2);
        else append_int(out, cap, &n, year, count > 2 ? count : 1);
        break;
      case 'M': {
        const char *name = NULL;
        if (count >= 4) name = to_utf8(jc_cldr_month_name(s->locale, month - 1, 2));
        else if (count == 3) name = to_utf8(jc_cldr_month_name(s->locale, month - 1, 1));
        if (name != NULL) {
          size_t len = strlen(name);
          if (n + len < cap) { memcpy(out + n, name, len); n += len; }
        } else {
          append_int(out, cap, &n, month, count);
        }
        break;
      }
      case 'd':
        append_int(out, cap, &n, day, count);
        break;
      case 'H':
        append_int(out, cap, &n, hour, count);
        break;
      case 'h':
        append_int(out, cap, &n, hour12, count);
        break;
      case 'm':
        append_int(out, cap, &n, minute, count);
        break;
      case 's':
        append_int(out, cap, &n, second, count);
        break;
      case 'S':
        append_int(out, cap, &n, msPart, count);
        break;
      case 'E': {
        const char *name = to_utf8(jc_cldr_weekday_name(s->locale, wday % 7, count >= 4 ? 2 : 1));
        size_t len = strlen(name);
        if (n + len < cap) { memcpy(out + n, name, len); n += len; }
        break;
      }
      case 'a': {
        const char *name = to_utf8(jc_cldr_ampm(s->locale, hour < 12 ? 0 : 1));
        size_t len = strlen(name);
        if (n + len < cap) { memcpy(out + n, name, len); n += len; }
        break;
      }
      case 'Z': {
        int32_t zoff = off;
        int sign = zoff < 0 ? -1 : 1;
        if (zoff < 0) zoff = -zoff;
        char z[32];
        if (count == 1) {
          snprintf(z, sizeof z, "%c%02d%02d", sign < 0 ? '-' : '+', zoff / 3600, (zoff % 3600) / 60);
        } else {
          snprintf(z, sizeof z, "%c%02d:%02d", sign < 0 ? '-' : '+', zoff / 3600, (zoff % 3600) / 60);
        }
        size_t len = strlen(z);
        if (n + len < cap) { memcpy(out + n, z, len); n += len; }
        break;
      }
      case 'z': {
        char z[64];
        jc_tz_abbr_for_id(zid, millis, z, sizeof z);
        size_t len = strlen(z);
        if (n + len < cap) { memcpy(out + n, z, len); n += len; }
        break;
      }
      default:
        for (int k = 0; k < count; k++) {
          if (n + 1 < cap) out[n++] = c;
        }
        break;
    }
    i += count - 1;
  }
  if (n >= cap) n = cap - 1;
  out[n] = '\0';
  return str_new(out, (int32_t)n);
}

int64_t jc_sdf_format_obj(int64_t o, int64_t obj) {
  if (obj == 0) jc_throw_null();
  const char *name = jc_class_of(obj)->name;
  if (strcmp(name, "java/util/Date") == 0) return jc_sdf_format_date(o, obj);
  if (strcmp(name, "java/lang/Long") == 0) {
    int64_t tmp = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Date"));
    date_set(tmp, jc_number_long(obj));
    return jc_sdf_format_date(o, tmp);
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not a Date");
  return 0;
}

/* jc_sdf_parse parses the numeric subset of the pattern into epoch millis. */
static int64_t sdf_parse_core(int64_t o, int64_t text, int32_t *errOut, int32_t *consumedOut) {
  jc_sdf *s = sdf_of(o);
  if (text == 0) jc_throw_null();
  char *pattern = to_utf8(s->pattern);
  char *input = to_utf8(text);
  size_t input_len = strlen(input);
  int year = 1970, mon = 1, day = 1, hour = 0, minute = 0, sec = 0;
  int pm = 0, hasAmPm = 0, yearDigits = 0;
  size_t pos = 0;
  int32_t msPart = 0;
  int parsedAny = 0;
  for (size_t i = 0; pattern[i] != '\0'; i++) {
    char c = pattern[i];
    if (c == '\'') {
      i++;
      while (pattern[i] != '\0' && pattern[i] != '\'') {
        if (input[pos] == pattern[i]) { pos++; parsedAny = 1; }
        i++;
      }
      continue;
    }
    if (!isalpha((unsigned char)c)) {
      if (input[pos] == c) { pos++; parsedAny = 1; }
      continue;
    }
    int count = 1;
    while (pattern[i + count] == c) count++;
    if (c == 'y' || c == 'M' || c == 'd' || c == 'H' || c == 'm' || c == 's' || c == 'S') {
      long v = 0;
      int got = 0;
      while (got < count && isdigit((unsigned char)input[pos + got])) {
        v = v * 10 + (input[pos + got] - '0');
        got++;
      }
      if (got == 0) { if (errOut) *errOut = (int32_t)pos; return 0; }
      parsedAny = 1;
      pos += (size_t)got;
      if (c == 'y') {
        year = (int)v;
        yearDigits = count >= 3 ? 4 : 2;
      } else if (c == 'M') {
        mon = (int)v;
      } else if (c == 'd') {
        day = (int)v;
      } else if (c == 'H') {
        hour = (int)v;
      } else if (c == 'm') {
        minute = (int)v;
      } else if (c == 's') {
        sec = (int)v;
      } else {
        int scaled = (int)v;
        for (int k = got; k < 3; k++) scaled *= 10;
        msPart = scaled;
      }
    } else if (c == 'h') {
      int v = 0, got = 0;
      while (got < count && isdigit((unsigned char)input[pos + got])) {
        v = v * 10 + (input[pos + got] - '0');
        got++;
      }
      if (got == 0) { if (errOut) *errOut = (int32_t)pos; return 0; }
      parsedAny = 1;
      hour = v % 12;
      pos += (size_t)got;
    } else if (c == 'a') {
      if ((input[pos] == 'P' || input[pos] == 'p') && (input[pos + 1] == 'M' || input[pos + 1] == 'm')) {
        pm = 1;
      }
      hasAmPm = 1;
      if (pos + 2 <= input_len) pos += 2;
      else if (errOut) { *errOut = (int32_t)pos; return 0; }
    } else {
      if (pos + (size_t)count <= input_len) pos += (size_t)count;
      else if (errOut) { *errOut = (int32_t)pos; return 0; }
      else pos = input_len;
    }
    i += count - 1;
  }
  if (!parsedAny) { if (errOut) *errOut = 0; return 0; }
  if (yearDigits == 2 && year < 100) year = year < 80 ? 2000 + year : 1900 + year;
  if (hasAmPm && pm && hour < 12) hour += 12;
  if (!s->lenient) {
    static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxd = 31;
    if (mon >= 1 && mon <= 12) {
      maxd = mdays[mon - 1];
      if (mon == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) maxd = 29;
    }
    if (mon < 1 || mon > 12 || day < 1 || day > maxd || hour < 0 || hour > 23 ||
        minute < 0 || minute > 59 || sec < 0 || sec > 59) {
      if (errOut) *errOut = (int32_t)pos;
      return 0;
    }
  }
  if (consumedOut) *consumedOut = (int32_t)pos;
  int64_t zone = s->zone != 0 ? s->zone : jc_timezone_getDefault();
  char *zid = to_utf8(jc_timezone_getID(zone));
  int64_t millis = jc_tz_millis_from_civil(year, mon, day, hour, minute, sec, msPart, zid);
  int64_t date = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Date"));
  date_set(date, millis);
  return date;
}

int64_t jc_sdf_parse(int64_t o, int64_t text) {
  int32_t err = 0, consumed = 0;
  int64_t date = sdf_parse_core(o, text, &err, &consumed);
  if (date == 0) {
    char msg[128];
    snprintf(msg, sizeof msg, "Unparseable date at offset %d", err);
    int64_t exc = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/text/ParseException"));
    jc_throwable_init(exc, str_cstr(msg));
    *(int32_t *)((char *)(intptr_t)exc + 40) = err;
    jc_throw(exc);
    return 0;
  }
  return date;
}

int64_t jc_sdf_parse_pos(int64_t o, int64_t text, int64_t posObj) {
  if (text == 0 || posObj == 0) jc_throw_null();
  int32_t start = *(int32_t *)((char *)(intptr_t)posObj + 8);
  jc_string *str = (jc_string *)(intptr_t)text;
  if (start < 0 || start > str->length) {
    *(int32_t *)((char *)(intptr_t)posObj + 16) = 0;
    return 0;
  }
  int64_t sub = start == 0 ? text : jc_str_substring(text, start, str->length);
  int32_t err = 0, consumed = 0;
  int64_t date = sdf_parse_core(o, sub, &err, &consumed);
  if (date == 0) {
    *(int32_t *)((char *)(intptr_t)posObj + 8) = start;
    *(int32_t *)((char *)(intptr_t)posObj + 16) = start + err;
    return 0;
  }
  *(int32_t *)((char *)(intptr_t)posObj + 8) = start + consumed;
  *(int32_t *)((char *)(intptr_t)posObj + 16) = -1;
  return date;
}

int64_t jc_sdf_toPattern(int64_t o) { return sdf_of(o)->pattern; }
int32_t jc_sdf_isLenient(int64_t o) { return sdf_of(o)->lenient != 0; }
void jc_sdf_setLenient(int64_t o, int32_t v) { sdf_of(o)->lenient = v != 0; }
int64_t jc_sdf_getCalendar(int64_t o) {
  jc_sdf *s = sdf_of(o);
  if (s->calendar == 0) s->calendar = jc_calendar_getInstance_tz(jc_sdf_getTimeZone(o));
  return s->calendar;
}
void jc_sdf_setCalendar(int64_t o, int64_t c) { sdf_of(o)->calendar = c; }
int64_t jc_sdf_getNumberFormat(int64_t o) {
  jc_sdf *s = sdf_of(o);
  if (s->number_format == 0) s->number_format = jc_numberformat_default();
  return s->number_format;
}
void jc_sdf_setNumberFormat(int64_t o, int64_t nf) { sdf_of(o)->number_format = nf; }
int64_t jc_sdf_getDateFormatSymbols(int64_t o) {
  jc_sdf *s = sdf_of(o);
  if (s->symbols != 0) return s->symbols;
  return jc_dfs_getInstance_locale(s->locale);
}
void jc_sdf_setDateFormatSymbols(int64_t o, int64_t dfs) { sdf_of(o)->symbols = dfs; }

/* ------------------------------------------------------- DecimalFormat */

typedef struct jc_df {
  int64_t pattern;
} jc_df;

static jc_df *df_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_df *d = *(jc_df **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

void jc_df_init(int64_t o, int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  jc_df *d = (jc_df *)GC_MALLOC(sizeof(jc_df));
  d->pattern = pattern;
  *(jc_df **)((char *)(intptr_t)o + 8) = d;
}

void jc_df_init_default(int64_t o) { jc_df_init(o, str_cstr("#,##0.###")); }
void jc_df_init_percent(int64_t o) { jc_df_init(o, str_cstr("#,##0%")); }

static int64_t double_bits(double v) {
  int64_t bits;
  memcpy(&bits, &v, sizeof bits);
  return bits;
}

static double bits_double(int64_t bits) {
  double v;
  memcpy(&v, &bits, sizeof v);
  return v;
}

/* df_analyze splits the pattern into prefix, integer digits, fraction
 * digits, grouping flag and percent flag. */
typedef struct DfPat {
  char prefix[64];
  char suffix[64];
  int minInt, maxFrac, minFrac, grouping, percent;
} DfPat;

static void df_analyze(const char *pattern, DfPat *p) {
  memset(p, 0, sizeof *p);
  size_t pre = 0;
  size_t i = 0;
  while (pattern[i] != '\0' && pattern[i] != '#' && pattern[i] != '0') {
    if (pattern[i] == '\'' && pattern[i + 1] != '\0') {
      i++;
      while (pattern[i] != '\0' && pattern[i] != '\'') p->prefix[pre++] = pattern[i++];
      if (pattern[i] == '\'') i++;
      continue;
    }
    p->prefix[pre++] = pattern[i++];
  }
  p->prefix[pre] = '\0';
  int seenDot = 0;
  for (; pattern[i] != '\0'; i++) {
    char c = pattern[i];
    if (c == '#' || c == '0') {
      if (!seenDot) {
        p->minInt += c == '0' ? 1 : 0;
      } else {
        p->maxFrac++;
        p->minFrac += c == '0' ? 1 : 0;
      }
    } else if (c == ',') {
      p->grouping = 1;
    } else if (c == '.') {
      seenDot = 1;
    } else {
      break;
    }
  }
  size_t suf = 0;
  while (pattern[i] != '\0') {
    if (pattern[i] == '\'' && pattern[i + 1] != '\0') {
      i++;
      while (pattern[i] != '\0' && pattern[i] != '\'') p->suffix[suf++] = pattern[i++];
      if (pattern[i] == '\'') i++;
      continue;
    }
    if (pattern[i] == '%') p->percent = 1;
    p->suffix[suf++] = pattern[i++];
  }
  p->suffix[suf] = '\0';
}

/* df_format_number formats a decimal string (already scaled by 100 for %). */
static int64_t df_format_string(jc_df *d, double value) {
  DfPat p;
  df_analyze(to_utf8(d->pattern), &p);
  if (p.percent) value *= 100.0;
  char num[512];
  int maxF = p.maxFrac > 0 ? p.maxFrac : 0;
  if (p.minFrac > maxF) maxF = p.minFrac;
  snprintf(num, sizeof num, "%.*f", maxF, value < 0 ? -value : value);
  /* Round half-even: snprintf rounds half-even on IEEE, which matches
   * DecimalFormat's default RoundingMode.HALF_EVEN. */
  char *dot = strchr(num, '.');
  int fracLen = 0;
  if (dot != NULL) {
    fracLen = (int)strlen(dot + 1);
    while (fracLen > p.minFrac && dot[fracLen] == '0') {
      dot[fracLen] = '\0';
      fracLen--;
    }
  }
  char intPart[256];
  int ip = 0;
  for (char *c = num; *c != '\0' && *c != '.'; c++) intPart[ip++] = *c;
  intPart[ip] = '\0';
  int neg = value < 0;
  if (neg) {
    for (int i = ip - 1; i >= 0; i--) intPart[i] = intPart[i + 1];
  }
  ip = (int)strlen(intPart);
  while (ip > 1 && intPart[0] == '0') {
    memmove(intPart, intPart + 1, (size_t)ip);
    ip--;
  }
  if (ip == 0) {
    intPart[0] = '0';
    intPart[1] = '\0';
    ip = 1;
  }

  char out[600];
  size_t n = 0;
  memcpy(out, p.prefix, strlen(p.prefix));
  n = strlen(p.prefix);
  if (neg) out[n++] = '-';
  int pad = p.minInt - ip;
  for (int i = 0; i < pad; i++) out[n++] = '0';
  for (int i = 0; i < ip; i++) {
    if (p.grouping && i > 0 && (ip - i) % 3 == 0) out[n++] = ',';
    out[n++] = intPart[i];
  }
  if (dot != NULL && fracLen > 0) {
    out[n++] = '.';
    for (int i = 0; i < fracLen; i++) out[n++] = dot[1 + i];
  }
  memcpy(out + n, p.suffix, strlen(p.suffix));
  n += strlen(p.suffix);
  out[n] = '\0';
  return str_new(out, (int32_t)n);
}

int64_t jc_numberformat_default(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/text/DecimalFormat"));
  jc_df_init_default((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_numberformat_percent(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/text/DecimalFormat"));
  jc_df_init_percent((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_df_format_double(int64_t o, int64_t bits) {
  double v;
  memcpy(&v, &bits, sizeof v);
  return df_format_string(df_of(o), v);
}

int64_t jc_df_format_long(int64_t o, int64_t v) { return df_format_string(df_of(o), (double)v); }

int64_t jc_df_format_obj(int64_t o, int64_t obj) {
  if (obj == 0) jc_throw_null();
  const char *name = jc_class_of(obj)->name;
  if (strcmp(name, "java/lang/Double") == 0 || strcmp(name, "java/lang/Float") == 0 ||
      strcmp(name, "java/math/BigDecimal") == 0) {
    return df_format_string(df_of(o), bits_double(jc_number_double(obj)));
  }
  if (strcmp(name, "java/math/BigInteger") == 0 || strcmp(name, "java/lang/Long") == 0 ||
      strcmp(name, "java/lang/Integer") == 0 || strcmp(name, "java/lang/Short") == 0 ||
      strcmp(name, "java/lang/Byte") == 0) {
    double v = (double)jc_number_long(obj);
    return df_format_string(df_of(o), strcmp(name, "java/math/BigInteger") == 0 ? v : v);
  }
  jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "not a number");
  return 0;
}

int64_t jc_df_parse(int64_t o, int64_t text) {
  if (text == 0) jc_throw_null();
  char *s = to_utf8(text);
  while (*s == ' ') s++;
  int neg = 0;
  if (*s == '-') {
    neg = 1;
    s++;
  } else if (*s == '+') {
    s++;
  }
  double v = 0;
  int seenDot = 0;
  double fracScale = 0.1;
  while (*s != '\0') {
    if (*s >= '0' && *s <= '9') {
      if (!seenDot) {
        v = v * 10 + (*s - '0');
      } else {
        v += (*s - '0') * fracScale;
        fracScale /= 10;
      }
      s++;
    } else if (*s == '.') {
      seenDot = 1;
      s++;
    } else if (*s == ',' || *s == '\'') {
      s++;
    } else if (*s == '%') {
      v /= 100.0;
      s++;
    } else {
      break;
    }
  }
  (void)o;
  if (neg) v = -v;
  return jc_box(jc_class_for_name("java/lang/Double"), double_bits(v));
}

/* --------------------------------------------------- Formatter %t support */

int64_t jc_format_date_conv(int64_t millis, int32_t conv) {
  struct tm t;
  fill_tm(millis, 0, &t);
  char buf[128];
  switch ((char)conv) {
    case 'Y':
      snprintf(buf, sizeof buf, "%04d", t.tm_year + 1900);
      break;
    case 'y':
      snprintf(buf, sizeof buf, "%02d", (t.tm_year + 1900) % 100);
      break;
    case 'm':
      snprintf(buf, sizeof buf, "%02d", t.tm_mon + 1);
      break;
    case 'd':
      snprintf(buf, sizeof buf, "%02d", t.tm_mday);
      break;
    case 'H':
      snprintf(buf, sizeof buf, "%02d", t.tm_hour);
      break;
    case 'M':
      snprintf(buf, sizeof buf, "%02d", t.tm_min);
      break;
    case 'S':
      snprintf(buf, sizeof buf, "%02d", t.tm_sec);
      break;
    case 'L':
      snprintf(buf, sizeof buf, "%03d", (int)(((millis % 1000) + 1000) % 1000));
      break;
    case 'F':
      snprintf(buf, sizeof buf, "%04d-%02d-%02d", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
      break;
    case 'T':
      snprintf(buf, sizeof buf, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
      break;
    case 'R':
      snprintf(buf, sizeof buf, "%02d:%02d", t.tm_hour, t.tm_min);
      break;
    case 'D':
      snprintf(buf, sizeof buf, "%02d/%02d/%02d", t.tm_mon + 1, t.tm_mday, (t.tm_year + 1900) % 100);
      break;
    case 'a':
      snprintf(buf, sizeof buf, "%s", short_days[t.tm_wday % 7]);
      break;
    case 'A':
      snprintf(buf, sizeof buf, "%s", long_days[t.tm_wday % 7]);
      break;
    case 's':
      snprintf(buf, sizeof buf, "%lld", (long long)(millis / 1000));
      break;
    default:
      buf[0] = '?';
      buf[1] = '\0';
      break;
  }
  return str_cstr(buf);
}
