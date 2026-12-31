/* java.time subset: LocalDate, LocalTime, LocalDateTime, Instant, Duration,
   Month, DayOfWeek and DateTimeFormatter. */
#include "jc.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------------------------------------------------------- helpers */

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

static int64_t floor_div(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a ^ b) < 0)) q--;
  return q;
}

static void civil_from_days(int64_t z, int *y, int *m, int *d) {
  z += 719468;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t yy = (int64_t)yoe + era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  unsigned mp = (5 * doy + 2) / 153;
  unsigned dd = doy - (153 * mp + 2) / 5 + 1;
  unsigned mm = mp < 10 ? mp + 3 : mp - 9;
  *y = (int)(yy + (mm <= 2));
  *m = (int)mm;
  *d = (int)dd;
}

static int64_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

static int is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

static int month_len(int y, int m) {
  static const int lens[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && is_leap(y)) return 29;
  return lens[m - 1];
}

static const char *month_names[12] = {"JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
                                      "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"};
static const char *month_short[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *dow_names[7] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY",
                                   "FRIDAY", "SATURDAY", "SUNDAY"};
static const char *dow_short[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

int64_t jc_month_of(int32_t idx);
int64_t jc_dow_of(int32_t idx);
int64_t jc_localdate_toString(int64_t o);
int64_t jc_localtime_toString(int64_t o);
int64_t jc_localtime_parse(int64_t text);
int64_t jc_localdate_of(int32_t y, int32_t m, int32_t d);
int64_t jc_localdatetime_of_6(int32_t y, int32_t mo, int32_t d, int32_t h, int32_t mi, int32_t s);

/* --------------------------------------------------------------- objects */

static int64_t obj_new(const char *cls, int size) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(cls));
  (void)size;
  return (int64_t)(intptr_t)o;
}

static int64_t date_day(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int64_t time_nano(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int64_t dt_day(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int64_t dt_nano(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}

static void set_day(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + 8) = v; }
static void set_nano(int64_t o, int64_t v) { *(int64_t *)((char *)(intptr_t)o + 8) = v; }

static int64_t new_localdate(int64_t epochDay) {
  int64_t o = obj_new("java/time/LocalDate", 16);
  set_day(o, epochDay);
  return o;
}

static int64_t new_localtime(int64_t nanoOfDay) {
  int64_t o = obj_new("java/time/LocalTime", 16);
  set_nano(o, nanoOfDay);
  return o;
}

static int64_t new_localdatetime(int64_t epochDay, int64_t nanoOfDay) {
  int64_t o = obj_new("java/time/LocalDateTime", 24);
  set_day(o, epochDay);
  *(int64_t *)((char *)(intptr_t)o + 16) = nanoOfDay;
  return o;
}

static int64_t new_instant(int64_t seconds, int64_t nanos) {
  int64_t o = obj_new("java/time/Instant", 24);
  *(int64_t *)((char *)(intptr_t)o + 8) = seconds;
  *(int32_t *)((char *)(intptr_t)o + 16) = (int32_t)nanos;
  return o;
}

static int64_t new_duration(int64_t seconds, int64_t nanos) {
  int64_t o = obj_new("java/time/Duration", 24);
  *(int64_t *)((char *)(intptr_t)o + 8) = seconds;
  *(int32_t *)((char *)(intptr_t)o + 16) = (int32_t)nanos;
  return o;
}

static int64_t instant_seconds(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int32_t instant_nanos(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 16);
}

static int64_t duration_seconds(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

static int32_t duration_nanos(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 16);
}

static int64_t now_millis(void) {
#ifdef _WIN32
  return (int64_t)time(NULL) * 1000;
#else
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

/* ------------------------------------------------------------- LocalDate */

int64_t jc_localdate_now(void) {
  return new_localdate(floor_div(now_millis(), 86400000LL));
}

int64_t jc_localdate_of(int32_t y, int32_t m, int32_t d) {
  if (m < 1 || m > 12 || d < 1 || d > month_len(y, m)) {
    jc_throw_class(jc_class_for_name("java/time/DateTimeException"), "invalid date");
  }
  return new_localdate(days_from_civil(y, (unsigned)m, (unsigned)d));
}

int64_t jc_localdate_of_epoch(int64_t epochDay) { return new_localdate(epochDay); }

int64_t jc_localdate_parse(int64_t text) {
  char *s = to_utf8(text);
  int y = 0, m = 0, d = 0;
  if (sscanf(s, "%d-%d-%d", &y, &m, &d) != 3) {
    jc_throw_class(jc_class_for_name("java/time/format/DateTimeParseException"), "bad LocalDate");
  }
  return jc_localdate_of(y, m, d);
}

int64_t jc_localdate_toEpochDay(int64_t o) { return date_day(o); }

int32_t jc_localdate_getYear(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  return y;
}

int32_t jc_localdate_getMonthValue(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  return m;
}

int32_t jc_localdate_getDayOfMonth(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  return d;
}

int32_t jc_localdate_getDayOfYear(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  int n = d;
  for (int i = 1; i < m; i++) n += month_len(y, i);
  return n;
}

int32_t jc_localdate_getDayOfWeek(int64_t o) {
  int64_t d = date_day(o);
  int v = (int)((d + 3) % 7);
  if (v < 0) v += 7;
  return v;
}

int64_t jc_localdate_getMonth(int64_t o) { return jc_month_of(jc_localdate_getMonthValue(o) - 1); }
int64_t jc_localdate_getDayOfWeekEnum(int64_t o) { return jc_dow_of(jc_localdate_getDayOfWeek(o)); }

int32_t jc_localdate_lengthOfMonth(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  return month_len(y, m);
}

int32_t jc_localdate_isLeapYear(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  return is_leap(y);
}

int64_t jc_localdate_plusDays(int64_t o, int64_t n) { return new_localdate(date_day(o) + n); }
int64_t jc_localdate_plusWeeks(int64_t o, int64_t n) { return new_localdate(date_day(o) + n * 7); }

int64_t jc_localdate_plusMonths(int64_t o, int64_t n) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  int64_t total = (int64_t)(y * 12 + (m - 1)) + n;
  int ny = (int)(floor_div(total, 12));
  int nm = (int)(total - (int64_t)ny * 12) + 1;
  int nd = d;
  int ml = month_len(ny, nm);
  if (nd > ml) nd = ml;
  return new_localdate(days_from_civil(ny, (unsigned)nm, (unsigned)nd));
}

int64_t jc_localdate_plusYears(int64_t o, int64_t n) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  int ny = y + (int)n;
  int nd = d;
  int ml = month_len(ny, m);
  if (nd > ml) nd = ml;
  return new_localdate(days_from_civil(ny, (unsigned)m, (unsigned)nd));
}

int64_t jc_localdate_minusDays(int64_t o, int64_t n) { return jc_localdate_plusDays(o, -n); }
int64_t jc_localdate_minusMonths(int64_t o, int64_t n) { return jc_localdate_plusMonths(o, -n); }
int64_t jc_localdate_minusYears(int64_t o, int64_t n) { return jc_localdate_plusYears(o, -n); }

int64_t jc_localdate_withYear(int64_t o, int32_t y) {
  int yy, m, d;
  civil_from_days(date_day(o), &yy, &m, &d);
  int ml = month_len(y, m);
  if (d > ml) d = ml;
  return new_localdate(days_from_civil(y, (unsigned)m, (unsigned)d));
}

int64_t jc_localdate_withMonth(int64_t o, int32_t m) {
  int y, mm, d;
  civil_from_days(date_day(o), &y, &mm, &d);
  int ml = month_len(y, m);
  if (d > ml) d = ml;
  return new_localdate(days_from_civil(y, (unsigned)m, (unsigned)d));
}

int64_t jc_localdate_withDayOfMonth(int64_t o, int32_t d) {
  int y, m, dd;
  civil_from_days(date_day(o), &y, &m, &dd);
  return new_localdate(days_from_civil(y, (unsigned)m, (unsigned)d));
}

int32_t jc_localdate_compareTo(int64_t o, int64_t other) {
  int64_t a = date_day(o), b = date_day(other);
  return a < b ? -1 : (a > b ? 1 : 0);
}

int32_t jc_localdate_isBefore(int64_t o, int64_t other) { return date_day(o) < date_day(other); }
int32_t jc_localdate_isAfter(int64_t o, int64_t other) { return date_day(o) > date_day(other); }
int32_t jc_localdate_isEqual(int64_t o, int64_t other) { return date_day(o) == date_day(other); }

int32_t jc_localdate_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (strcmp(jc_class_of(other)->name, "java/time/LocalDate") != 0) return 0;
  return date_day(o) == date_day(other);
}

int32_t jc_localdate_hashCode(int64_t o) {
  int64_t d = date_day(o);
  return (int32_t)(d ^ (d >> 32));
}

int64_t jc_localdate_toString(int64_t o) {
  int y, m, d;
  civil_from_days(date_day(o), &y, &m, &d);
  char buf[64];
  if (y > 9999) snprintf(buf, sizeof buf, "+%d-%02d-%02d", y, m, d);
  else if (y < 0) snprintf(buf, sizeof buf, "-%04d-%02d-%02d", -y, m, d);
  else snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, m, d);
  return str_cstr(buf);
}

int64_t jc_localdate_atStartOfDay(int64_t o) { return new_localdatetime(date_day(o), 0); }

int64_t jc_localdate_atTime(int64_t o, int64_t time) {
  return new_localdatetime(date_day(o), time_nano(time));
}

int64_t jc_localdate_atTime_hm(int64_t o, int32_t h, int32_t m) {
  return new_localdatetime(date_day(o), (int64_t)h * 3600000000000LL + (int64_t)m * 60000000000LL);
}

int64_t jc_localdate_atTime_hms(int64_t o, int32_t h, int32_t m, int32_t s) {
  return new_localdatetime(date_day(o), (int64_t)h * 3600000000000LL + (int64_t)m * 60000000000LL +
                                              (int64_t)s * 1000000000LL);
}

/* ------------------------------------------------------------- LocalTime */

int64_t jc_localtime_now(void) {
  int64_t ms = now_millis();
  int64_t dayMs = ms - floor_div(ms, 86400000LL) * 86400000LL;
  return new_localtime(dayMs * 1000000LL);
}

static void check_nano(int64_t n) {
  if (n < 0 || n >= 86400000000000LL) {
    jc_throw_class(jc_class_for_name("java/time/DateTimeException"), "invalid time");
  }
}

int64_t jc_localtime_of_hm(int32_t h, int32_t m) {
  int64_t n = (int64_t)h * 3600000000000LL + (int64_t)m * 60000000000LL;
  check_nano(n);
  return new_localtime(n);
}

int64_t jc_localtime_of_hms(int32_t h, int32_t m, int32_t s) {
  int64_t n = (int64_t)h * 3600000000000LL + (int64_t)m * 60000000000LL + (int64_t)s * 1000000000LL;
  check_nano(n);
  return new_localtime(n);
}

int64_t jc_localtime_of_hmsn(int32_t h, int32_t m, int32_t s, int32_t nano) {
  int64_t n = (int64_t)h * 3600000000000LL + (int64_t)m * 60000000000LL +
              (int64_t)s * 1000000000LL + nano;
  check_nano(n);
  return new_localtime(n);
}

int64_t jc_localtime_ofNanoOfDay(int64_t n) {
  check_nano(n);
  return new_localtime(n);
}

int64_t jc_localtime_parse(int64_t text) {
  char *s = to_utf8(text);
  int h = 0, m = 0, sec = 0, frac = 0, digits = 0;
  int got = sscanf(s, "%d:%d:%d.%d%n", &h, &m, &sec, &frac, &digits);
  if (got < 2) {
    jc_throw_class(jc_class_for_name("java/time/format/DateTimeParseException"), "bad LocalTime");
  }
  if (got < 3) sec = 0;
  if (got < 4) frac = 0;
  int64_t nano = (int64_t)h * 3600000000000LL + (int64_t)m * 60000000000LL +
                 (int64_t)sec * 1000000000LL;
  if (got >= 4) {
    /* scale the parsed fraction to nanoseconds */
    char *dot = strchr(s, '.');
    int len = 0;
    if (dot != NULL) {
      for (char *p = dot + 1; *p >= '0' && *p <= '9'; p++) len++;
    }
    int64_t f = frac;
    for (int i = len; i < 9; i++) f *= 10;
    nano += f;
  }
  check_nano(nano);
  return new_localtime(nano);
}

int64_t jc_localtime_toNanoOfDay(int64_t o) { return time_nano(o); }

int32_t jc_localtime_getHour(int64_t o) { return (int32_t)(time_nano(o) / 3600000000000LL); }
int32_t jc_localtime_getMinute(int64_t o) {
  return (int32_t)((time_nano(o) / 60000000000LL) % 60);
}
int32_t jc_localtime_getSecond(int64_t o) { return (int32_t)((time_nano(o) / 1000000000LL) % 60); }
int32_t jc_localtime_getNano(int64_t o) { return (int32_t)(time_nano(o) % 1000000000LL); }

int64_t jc_localtime_plusHours(int64_t o, int64_t n) {
  int64_t v = (time_nano(o) + n * 3600000000000LL) % 86400000000000LL;
  if (v < 0) v += 86400000000000LL;
  return new_localtime(v);
}
int64_t jc_localtime_plusMinutes(int64_t o, int64_t n) {
  int64_t v = (time_nano(o) + n * 60000000000LL) % 86400000000000LL;
  if (v < 0) v += 86400000000000LL;
  return new_localtime(v);
}
int64_t jc_localtime_plusSeconds(int64_t o, int64_t n) {
  int64_t v = (time_nano(o) + n * 1000000000LL) % 86400000000000LL;
  if (v < 0) v += 86400000000000LL;
  return new_localtime(v);
}
int64_t jc_localtime_plusNanos(int64_t o, int64_t n) {
  int64_t v = (time_nano(o) + n) % 86400000000000LL;
  if (v < 0) v += 86400000000000LL;
  return new_localtime(v);
}
int64_t jc_localtime_minusHours(int64_t o, int64_t n) { return jc_localtime_plusHours(o, -n); }
int64_t jc_localtime_minusMinutes(int64_t o, int64_t n) { return jc_localtime_plusMinutes(o, -n); }
int64_t jc_localtime_minusSeconds(int64_t o, int64_t n) { return jc_localtime_plusSeconds(o, -n); }

int32_t jc_localtime_compareTo(int64_t o, int64_t other) {
  int64_t a = time_nano(o), b = time_nano(other);
  return a < b ? -1 : (a > b ? 1 : 0);
}
int32_t jc_localtime_isBefore(int64_t o, int64_t other) { return time_nano(o) < time_nano(other); }
int32_t jc_localtime_isAfter(int64_t o, int64_t other) { return time_nano(o) > time_nano(other); }
int32_t jc_localtime_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (strcmp(jc_class_of(other)->name, "java/time/LocalTime") != 0) return 0;
  return time_nano(o) == time_nano(other);
}
int32_t jc_localtime_hashCode(int64_t o) {
  int64_t n = time_nano(o);
  return (int32_t)(n ^ (n >> 32));
}

static void append_fraction(char *buf, size_t cap, int64_t nanos) {
  if (nanos == 0) return;
  char frac[16];
  snprintf(frac, sizeof frac, "%09lld", (long long)nanos);
  int len = 9;
  while (len > 3 && frac[len - 1] == '0') len--;
  if (len > 3 && len % 3 != 0) len = ((len + 2) / 3) * 3;
  size_t n = strlen(buf);
  snprintf(buf + n, cap - n, ".%.*s", len, frac);
}

int64_t jc_localtime_toString(int64_t o) {
  int64_t n = time_nano(o);
  int h = (int)(n / 3600000000000LL);
  int m = (int)((n / 60000000000LL) % 60);
  int s = (int)((n / 1000000000LL) % 60);
  int nano = (int)(n % 1000000000LL);
  char buf[64];
  if (s == 0 && nano == 0) {
    snprintf(buf, sizeof buf, "%02d:%02d", h, m);
  } else {
    snprintf(buf, sizeof buf, "%02d:%02d:%02d", h, m, s);
    append_fraction(buf, sizeof buf, nano);
  }
  return str_cstr(buf);
}

/* -------------------------------------------------------- LocalDateTime */

int64_t jc_localdatetime_now(void) {
  int64_t ms = now_millis();
  int64_t day = floor_div(ms, 86400000LL);
  int64_t nano = (ms - day * 86400000LL) * 1000000LL;
  return new_localdatetime(day, nano);
}

int64_t jc_localdatetime_of(int64_t date, int64_t time) {
  return new_localdatetime(date_day(date), time_nano(time));
}

int64_t jc_localdatetime_of_5(int32_t y, int32_t mo, int32_t d, int32_t h, int32_t mi) {
  return jc_localdatetime_of_6(y, mo, d, h, mi, 0);
}

int64_t jc_localdatetime_of_6(int32_t y, int32_t mo, int32_t d, int32_t h, int32_t mi, int32_t s) {
  return new_localdatetime(days_from_civil(y, (unsigned)mo, (unsigned)d),
                           (int64_t)h * 3600000000000LL + (int64_t)mi * 60000000000LL +
                               (int64_t)s * 1000000000LL);
}

int64_t jc_localdatetime_of_8(int32_t y, int32_t mo, int32_t d, int32_t h, int32_t mi, int32_t s,
                              int32_t nano) {
  return new_localdatetime(days_from_civil(y, (unsigned)mo, (unsigned)d),
                           (int64_t)h * 3600000000000LL + (int64_t)mi * 60000000000LL +
                               (int64_t)s * 1000000000LL + nano);
}

int64_t jc_localdatetime_parse(int64_t text) {
  char *s = to_utf8(text);
  int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0, frac = 0;
  int got = sscanf(s, "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi);
  if (got < 5) {
    if (sscanf(s, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) < 5) {
      jc_throw_class(jc_class_for_name("java/time/format/DateTimeParseException"), "bad LocalDateTime");
    }
  }
  if (sscanf(strchr(s, ':') + 3, "%d.%d", &sec, &frac) == 2) {
    /* seconds and fraction parsed below via the time part */
  }
  char *t = strchr(s, 'T');
  if (t == NULL) t = strchr(s, ' ');
  t++;
  int64_t time = jc_localtime_parse(str_cstr(t));
  return new_localdatetime(days_from_civil(y, (unsigned)mo, (unsigned)d), time_nano(time));
}

int64_t jc_localdatetime_toLocalDate(int64_t o) { return new_localdate(dt_day(o)); }
int64_t jc_localdatetime_toLocalTime(int64_t o) { return new_localtime(dt_nano(o)); }

int32_t jc_localdatetime_getYear(int64_t o) {
  int y, m, d;
  civil_from_days(dt_day(o), &y, &m, &d);
  return y;
}
int32_t jc_localdatetime_getMonthValue(int64_t o) {
  int y, m, d;
  civil_from_days(dt_day(o), &y, &m, &d);
  return m;
}
int32_t jc_localdatetime_getDayOfMonth(int64_t o) {
  int y, m, d;
  civil_from_days(dt_day(o), &y, &m, &d);
  return d;
}
int32_t jc_localdatetime_getDayOfWeek(int64_t o) {
  int64_t d = dt_day(o);
  int v = (int)((d + 3) % 7);
  if (v < 0) v += 7;
  return v;
}
int64_t jc_localdatetime_getDayOfWeekEnum(int64_t o) {
  return jc_dow_of(jc_localdatetime_getDayOfWeek(o));
}

int32_t jc_localdatetime_getHour(int64_t o) { return (int32_t)(dt_nano(o) / 3600000000000LL); }
int32_t jc_localdatetime_getMinute(int64_t o) { return (int32_t)((dt_nano(o) / 60000000000LL) % 60); }
int32_t jc_localdatetime_getSecond(int64_t o) { return (int32_t)((dt_nano(o) / 1000000000LL) % 60); }
int32_t jc_localdatetime_getNano(int64_t o) { return (int32_t)(dt_nano(o) % 1000000000LL); }

int64_t jc_localdatetime_plusDays(int64_t o, int64_t n) { return new_localdatetime(dt_day(o) + n, dt_nano(o)); }
int64_t jc_localdatetime_plusWeeks(int64_t o, int64_t n) { return new_localdatetime(dt_day(o) + n * 7, dt_nano(o)); }
int64_t jc_localdatetime_minusDays(int64_t o, int64_t n) { return jc_localdatetime_plusDays(o, -n); }

int64_t jc_localdatetime_plusHours(int64_t o, int64_t n) {
  int64_t total = dt_nano(o) + n * 3600000000000LL;
  int64_t dayAdd = floor_div(total, 86400000000000LL);
  total -= dayAdd * 86400000000000LL;
  return new_localdatetime(dt_day(o) + dayAdd, total);
}
int64_t jc_localdatetime_plusMinutes(int64_t o, int64_t n) {
  int64_t total = dt_nano(o) + n * 60000000000LL;
  int64_t dayAdd = floor_div(total, 86400000000000LL);
  total -= dayAdd * 86400000000000LL;
  return new_localdatetime(dt_day(o) + dayAdd, total);
}
int64_t jc_localdatetime_plusSeconds(int64_t o, int64_t n) {
  int64_t total = dt_nano(o) + n * 1000000000LL;
  int64_t dayAdd = floor_div(total, 86400000000000LL);
  total -= dayAdd * 86400000000000LL;
  return new_localdatetime(dt_day(o) + dayAdd, total);
}
int64_t jc_localdatetime_minusHours(int64_t o, int64_t n) { return jc_localdatetime_plusHours(o, -n); }

int32_t jc_localdatetime_compareTo(int64_t o, int64_t other) {
  int64_t a = dt_day(o), b = dt_day(other);
  if (a != b) return a < b ? -1 : 1;
  int64_t x = dt_nano(o), y = dt_nano(other);
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_localdatetime_isBefore(int64_t o, int64_t other) { return jc_localdatetime_compareTo(o, other) < 0; }
int32_t jc_localdatetime_isAfter(int64_t o, int64_t other) { return jc_localdatetime_compareTo(o, other) > 0; }
int32_t jc_localdatetime_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (strcmp(jc_class_of(other)->name, "java/time/LocalDateTime") != 0) return 0;
  return dt_day(o) == dt_day(other) && dt_nano(o) == dt_nano(other);
}

int64_t jc_localdatetime_toString(int64_t o) {
  int64_t date = new_localdate(dt_day(o));
  int64_t time = new_localtime(dt_nano(o));
  int64_t ds = jc_localdate_toString(date);
  int64_t ts = jc_localtime_toString(time);
  char buf[96];
  char *dstr = to_utf8(ds);
  char *tstr = to_utf8(ts);
  snprintf(buf, sizeof buf, "%sT%s", dstr, tstr);
  return str_cstr(buf);
}

/* -------------------------------------------------------------- Instant */

int64_t jc_instant_now(void) {
  int64_t ms = now_millis();
  return new_instant(floor_div(ms, 1000), (ms % 1000) * 1000000LL);
}

int64_t jc_instant_ofEpochSecond(int64_t sec) { return new_instant(sec, 0); }

int64_t jc_instant_ofEpochSecondNano(int64_t sec, int64_t nano) {
  int64_t s = sec + floor_div(nano, 1000000000LL);
  int64_t n = nano - floor_div(nano, 1000000000LL) * 1000000000LL;
  return new_instant(s, n);
}

int64_t jc_instant_ofEpochMilli(int64_t ms) {
  return new_instant(floor_div(ms, 1000), (ms - floor_div(ms, 1000) * 1000) * 1000000LL);
}

int64_t jc_instant_getEpochSecond(int64_t o) { return instant_seconds(o); }
int32_t jc_instant_getNano(int64_t o) { return instant_nanos(o); }

int64_t jc_instant_toEpochMilli(int64_t o) {
  return instant_seconds(o) * 1000 + instant_nanos(o) / 1000000;
}

int64_t jc_instant_plusSeconds(int64_t o, int64_t n) {
  return new_instant(instant_seconds(o) + n, instant_nanos(o));
}

int64_t jc_instant_plusMillis(int64_t o, int64_t n) {
  int64_t ms = jc_instant_toEpochMilli(o) + n;
  return jc_instant_ofEpochMilli(ms);
}

int64_t jc_instant_minusSeconds(int64_t o, int64_t n) { return jc_instant_plusSeconds(o, -n); }
int64_t jc_instant_minusMillis(int64_t o, int64_t n) { return jc_instant_plusMillis(o, -n); }

int32_t jc_instant_compareTo(int64_t o, int64_t other) {
  int64_t a = instant_seconds(o), b = instant_seconds(other);
  if (a != b) return a < b ? -1 : 1;
  int32_t x = instant_nanos(o), y = instant_nanos(other);
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_instant_isBefore(int64_t o, int64_t other) { return jc_instant_compareTo(o, other) < 0; }
int32_t jc_instant_isAfter(int64_t o, int64_t other) { return jc_instant_compareTo(o, other) > 0; }
int32_t jc_instant_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (strcmp(jc_class_of(other)->name, "java/time/Instant") != 0) return 0;
  return jc_instant_compareTo(o, other) == 0;
}

int64_t jc_instant_toString(int64_t o) {
  int64_t secs = instant_seconds(o);
  int32_t nanos = instant_nanos(o);
  int64_t day = floor_div(secs, 86400);
  int64_t rem = secs - day * 86400;
  int64_t ds = jc_localdate_toString(new_localdate(day));
  char buf[160];
  int h = (int)(rem / 3600);
  int mi = (int)((rem % 3600) / 60);
  int sec = (int)(rem % 60);
  snprintf(buf, sizeof buf, "%sT%02d:%02d:%02d", to_utf8(ds), h, mi, sec);
  append_fraction(buf, sizeof buf, nanos);
  size_t n = strlen(buf);
  snprintf(buf + n, sizeof buf - n, "Z");
  return str_cstr(buf);
}

int64_t jc_instant_parse(int64_t text) {
  char *s = to_utf8(text);
  int y = 0, mo = 0, d = 0, h = 0, mi = 0;
  if (sscanf(s, "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) < 5) {
    jc_throw_class(jc_class_for_name("java/time/format/DateTimeParseException"), "bad Instant");
  }
  char *t = strchr(s, 'T');
  t++;
  int64_t time = jc_localtime_parse(str_cstr(t));
  int64_t day = days_from_civil(y, (unsigned)mo, (unsigned)d);
  int64_t secs = day * 86400 + time_nano(time) / 1000000000LL;
  int32_t nanos = (int32_t)(time_nano(time) % 1000000000LL);
  return new_instant(secs, nanos);
}

/* ------------------------------------------------------------- Duration */

int64_t jc_duration_ofSeconds(int64_t s) { return new_duration(s, 0); }
int64_t jc_duration_ofMillis(int64_t ms) {
  return new_duration(floor_div(ms, 1000), (ms - floor_div(ms, 1000) * 1000) * 1000000LL);
}
int64_t jc_duration_ofNanos(int64_t ns) {
  int64_t sec = floor_div(ns, 1000000000LL);
  return new_duration(sec, ns - sec * 1000000000LL);
}
int64_t jc_duration_ofSecondsNanos(int64_t s, int64_t ns) {
  return new_duration(s + floor_div(ns, 1000000000LL), ns - floor_div(ns, 1000000000LL) * 1000000000LL);
}
int64_t jc_duration_ofMinutes(int64_t m) { return new_duration(m * 60, 0); }
int64_t jc_duration_ofHours(int64_t h) { return new_duration(h * 3600, 0); }
int64_t jc_duration_ofDays(int64_t d) { return new_duration(d * 86400, 0); }

int64_t jc_duration_getSeconds(int64_t o) { return duration_seconds(o); }
int32_t jc_duration_getNano(int64_t o) { return duration_nanos(o); }
int64_t jc_duration_toMillis(int64_t o) {
  return duration_seconds(o) * 1000 + duration_nanos(o) / 1000000;
}
int64_t jc_duration_toSeconds(int64_t o) { return duration_seconds(o); }
int64_t jc_duration_toNanos(int64_t o) {
  int64_t sec = duration_seconds(o);
  int64_t nanos = duration_nanos(o);
  if (sec > INT64_MAX / 1000000000LL || sec < INT64_MIN / 1000000000LL) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "long overflow");
  }
  int64_t base = sec * 1000000000LL;
  if (__builtin_add_overflow(base, nanos, &base)) {
    jc_throw_class(jc_class_for_name("java/lang/ArithmeticException"), "long overflow");
  }
  return base;
}
static int64_t duration_norm(int64_t sec, int64_t nanos);
static int duration_temporal_parts(int64_t t, int64_t *sec, int32_t *nano) {
  if (t == 0) jc_throw_null();
  jc_class *k = jc_class_of(t);
  const char *n = (k != NULL && k->name != NULL) ? k->name : "";
  if (strcmp(n, "java/time/Instant") == 0) {
    *sec = *(int64_t *)((char *)(intptr_t)t + 8);
    *nano = *(int32_t *)((char *)(intptr_t)t + 16);
    return 1;
  }
  if (strcmp(n, "java/time/ZonedDateTime") == 0) {
    int64_t inst = jc_zoned_to_instant(t);
    *sec = *(int64_t *)((char *)(intptr_t)inst + 8);
    *nano = *(int32_t *)((char *)(intptr_t)inst + 16);
    return 1;
  }
  if (strcmp(n, "java/time/LocalDateTime") == 0) {
    int64_t day = *(int64_t *)((char *)(intptr_t)t + 8);
    int64_t nod = *(int64_t *)((char *)(intptr_t)t + 16);
    *sec = day * 86400 + nod / 1000000000LL;
    *nano = (int32_t)(nod % 1000000000LL);
    return 1;
  }
  if (strcmp(n, "java/time/OffsetDateTime") == 0) {
    int64_t ldt = *(int64_t *)((char *)(intptr_t)t + 8);
    int32_t off = jc_zone_get_offset(*(int64_t *)((char *)(intptr_t)t + 16));
    int64_t day = *(int64_t *)((char *)(intptr_t)ldt + 8);
    int64_t nod = *(int64_t *)((char *)(intptr_t)ldt + 16);
    *sec = day * 86400 + nod / 1000000000LL - off;
    *nano = (int32_t)(nod % 1000000000LL);
    return 1;
  }
  return 0;
}
int64_t jc_duration_between(int64_t start, int64_t end) {
  int64_t as = 0, bs = 0;
  int32_t an = 0, bn = 0;
  if (!duration_temporal_parts(start, &as, &an) ||
      !duration_temporal_parts(end, &bs, &bn)) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "unsupported Temporal for Duration.between");
  }
  return duration_norm(bs - as, (int64_t)bn - (int64_t)an);
}

static int64_t duration_norm(int64_t sec, int64_t nanos) {
  int64_t s = sec + floor_div(nanos, 1000000000LL);
  int64_t n = nanos - floor_div(nanos, 1000000000LL) * 1000000000LL;
  return new_duration(s, n);
}

int64_t jc_duration_plusSeconds(int64_t o, int64_t n) {
  return duration_norm(duration_seconds(o) + n, duration_nanos(o));
}
int64_t jc_duration_plusMillis(int64_t o, int64_t n) {
  return duration_norm(duration_seconds(o), (int64_t)duration_nanos(o) + n * 1000000LL);
}
int64_t jc_duration_plusMinutes(int64_t o, int64_t n) { return jc_duration_plusSeconds(o, n * 60); }
int64_t jc_duration_plusHours(int64_t o, int64_t n) { return jc_duration_plusSeconds(o, n * 3600); }
int64_t jc_duration_minusSeconds(int64_t o, int64_t n) { return jc_duration_plusSeconds(o, -n); }
int64_t jc_duration_minusMillis(int64_t o, int64_t n) { return jc_duration_plusMillis(o, -n); }

int32_t jc_duration_isZero(int64_t o) {
  return duration_seconds(o) == 0 && duration_nanos(o) == 0;
}
int32_t jc_duration_isNegative(int64_t o) {
  return duration_seconds(o) < 0 || (duration_seconds(o) == 0 && duration_nanos(o) < 0);
}

int32_t jc_duration_compareTo(int64_t o, int64_t other) {
  int64_t a = duration_seconds(o), b = duration_seconds(other);
  if (a != b) return a < b ? -1 : 1;
  int32_t x = duration_nanos(o), y = duration_nanos(other);
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_duration_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (strcmp(jc_class_of(other)->name, "java/time/Duration") != 0) return 0;
  return jc_duration_compareTo(o, other) == 0;
}

int64_t jc_duration_toString(int64_t o) {
  int64_t sec = duration_seconds(o);
  int32_t nanos = duration_nanos(o);
  int neg = sec < 0 || (sec == 0 && nanos < 0);
  if (neg) {
    sec = -sec;
    nanos = -nanos;
  }
  int64_t hours = sec / 3600;
  int64_t mins = (sec % 3600) / 60;
  int64_t secs = sec % 60;
  char buf[96];
  size_t n = 0;
  n += (size_t)snprintf(buf + n, sizeof buf - n, "PT");
  if (hours != 0) n += (size_t)snprintf(buf + n, sizeof buf - n, "%lldH", (long long)hours);
  if (mins != 0) n += (size_t)snprintf(buf + n, sizeof buf - n, "%lldM", (long long)mins);
  if (nanos != 0) {
    if (secs != 0 || (hours == 0 && mins == 0)) {
      n += (size_t)snprintf(buf + n, sizeof buf - n, "%lld", (long long)secs);
      char frac[16];
      snprintf(frac, sizeof frac, "%09d", nanos);
      int len = 9;
      while (len > 1 && frac[len - 1] == '0') len--;
      n += (size_t)snprintf(buf + n, sizeof buf - n, ".%.*s", len, frac);
      n += (size_t)snprintf(buf + n, sizeof buf - n, "S");
    }
  } else if (secs != 0 || (hours == 0 && mins == 0)) {
    n += (size_t)snprintf(buf + n, sizeof buf - n, "%lldS", (long long)secs);
  }
  if (neg && n > 2) {
    memmove(buf + 3, buf + 2, n - 2);
    buf[2] = '-';
    n++;
  }
  buf[n] = '\0';
  return str_new(buf, (int32_t)n);
}

/* ----------------------------------------------------- Month / DayOfWeek */

int64_t jc_month_of(int32_t idx) {
  static int64_t cache[12];
  if (idx < 0) idx = 0;
  if (idx > 11) idx = 11;
  if (cache[idx] == 0) {
    int64_t o = obj_new("java/time/Month", 24);
    jc_enum_init(o, str_cstr(month_names[idx]), idx);
    cache[idx] = o;
  }
  return cache[idx];
}

int32_t jc_month_getValue(int64_t o) { return jc_enum_ordinal(o) + 1; }
int64_t jc_month_name(int64_t o) { return jc_enum_name(o); }
int32_t jc_month_compareTo(int64_t o, int64_t other) {
  return jc_enum_ordinal(o) - jc_enum_ordinal(other);
}

int64_t jc_dow_of(int32_t idx) {
  static int64_t cache[7];
  if (idx < 0) idx = 0;
  if (idx > 6) idx = 6;
  if (cache[idx] == 0) {
    int64_t o = obj_new("java/time/DayOfWeek", 24);
    jc_enum_init(o, str_cstr(dow_names[idx]), idx);
    cache[idx] = o;
  }
  return cache[idx];
}

int32_t jc_dow_getValue(int64_t o) { return jc_enum_ordinal(o) + 1; }
int64_t jc_dow_name(int64_t o) { return jc_enum_name(o); }
int32_t jc_dow_compareTo(int64_t o, int64_t other) {
  return jc_enum_ordinal(o) - jc_enum_ordinal(other);
}

/* --------------------------------------------------- DateTimeFormatter */

typedef struct jc_dtf {
  int64_t pattern;
  int32_t kind; /* 0 pattern, 1 ISO_LOCAL_DATE, 2 ISO_LOCAL_TIME, 3 ISO_LOCAL_DATE_TIME, 4 ISO_INSTANT */
} jc_dtf;

static jc_dtf *dtf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_dtf *d = *(jc_dtf **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static int64_t new_dtf(int64_t pattern, int32_t kind) {
  int64_t o = obj_new("java/time/format/DateTimeFormatter", 24);
  jc_dtf *d = (jc_dtf *)GC_MALLOC(sizeof(jc_dtf));
  d->pattern = pattern;
  d->kind = kind;
  *(jc_dtf **)((char *)(intptr_t)o + 8) = d;
  return o;
}

int64_t jc_dtf_ofPattern(int64_t pattern) {
  if (pattern == 0) jc_throw_null();
  return new_dtf(pattern, 0);
}

int64_t jc_dtf_iso_local_date(void) { return new_dtf(0, 1); }
int64_t jc_dtf_iso_local_time(void) { return new_dtf(0, 2); }
int64_t jc_dtf_iso_local_date_time(void) { return new_dtf(0, 3); }
int64_t jc_dtf_iso_instant(void) { return new_dtf(0, 4); }
int64_t jc_dtf_iso_date(void) { return new_dtf(0, 1); }

static void append_num(char *out, size_t cap, size_t *n, int64_t v, int width) {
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

static int64_t format_components(int64_t pattern64, int y, int mo, int d, int h, int mi, int sec,
                                 int nano, int dow) {
  char *pattern = to_utf8(pattern64);
  size_t cap = strlen(pattern) * 8 + 128;
  char *out = (char *)GC_MALLOC(cap);
  size_t n = 0;
  int hour12 = (h % 12) == 0 ? 12 : (h % 12);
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
        append_num(out, cap, &n, y, count == 2 ? 2 : (count > 4 ? count : 4));
        break;
      case 'M':
        if (count >= 4) {
          const char *nm = month_names[(mo - 1) % 12];
          size_t len = strlen(nm);
          memcpy(out + n, nm, len);
          n += len;
        } else if (count == 3) {
          const char *nm = month_short[(mo - 1) % 12];
          size_t len = strlen(nm);
          memcpy(out + n, nm, len);
          n += len;
        } else {
          append_num(out, cap, &n, mo, count);
        }
        break;
      case 'd':
        append_num(out, cap, &n, d, count);
        break;
      case 'H':
        append_num(out, cap, &n, h, count);
        break;
      case 'h':
        append_num(out, cap, &n, hour12, count);
        break;
      case 'm':
        append_num(out, cap, &n, mi, count);
        break;
      case 's':
        append_num(out, cap, &n, sec, count);
        break;
      case 'S':
        append_num(out, cap, &n, nano, count);
        break;
      case 'E': {
        const char *nm = count >= 4 ? dow_names[dow % 7] : dow_short[dow % 7];
        size_t len = strlen(nm);
        memcpy(out + n, nm, len);
        n += len;
        break;
      }
      case 'a': {
        const char *nm = h < 12 ? "AM" : "PM";
        size_t len = strlen(nm);
        memcpy(out + n, nm, len);
        n += len;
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
  out[n] = '\0';
  return str_new(out, (int32_t)n);
}

int64_t jc_dtf_format(int64_t dtfo, int64_t value) {
  jc_dtf *d = dtf_of(dtfo);
  if (value == 0) jc_throw_null();
  const char *cls = jc_class_of(value)->name;
  int y = 1970, mo = 1, day = 1, h = 0, mi = 0, sec = 0, nano = 0, dow = 0;
  if (strcmp(cls, "java/time/LocalDate") == 0 || strcmp(cls, "java/time/LocalDateTime") == 0) {
    int64_t ed = date_day(value);
    civil_from_days(ed, &y, &mo, &day);
    dow = (int)(((ed + 3) % 7 + 7) % 7);
    if (strcmp(cls, "java/time/LocalDateTime") == 0) {
      int64_t n = dt_nano(value);
      h = (int)(n / 3600000000000LL);
      mi = (int)((n / 60000000000LL) % 60);
      sec = (int)((n / 1000000000LL) % 60);
      nano = (int)(n % 1000000000LL);
    }
  } else if (strcmp(cls, "java/time/LocalTime") == 0) {
    int64_t n = time_nano(value);
    h = (int)(n / 3600000000000LL);
    mi = (int)((n / 60000000000LL) % 60);
    sec = (int)((n / 1000000000LL) % 60);
    nano = (int)(n % 1000000000LL);
  } else if (strcmp(cls, "java/time/Instant") == 0) {
    int64_t secs = instant_seconds(value);
    int64_t ed = floor_div(secs, 86400);
    int64_t rem = secs - ed * 86400;
    civil_from_days(ed, &y, &mo, &day);
    dow = (int)(((ed + 3) % 7 + 7) % 7);
    h = (int)(rem / 3600);
    mi = (int)((rem % 3600) / 60);
    sec = (int)(rem % 60);
    nano = instant_nanos(value);
  } else {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"), "format type");
  }
  if (d->kind == 1) {
    char buf[64];
    snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, mo, day);
    return str_cstr(buf);
  }
  if (d->kind == 2) {
    int64_t t = new_localtime((int64_t)h * 3600000000000LL + (int64_t)mi * 60000000000LL +
                              (int64_t)sec * 1000000000LL + nano);
    return jc_localtime_toString(t);
  }
  if (d->kind == 3 || d->kind == 4) {
    int64_t date = new_localdate(days_from_civil(y, (unsigned)mo, (unsigned)day));
    int64_t time = new_localtime((int64_t)h * 3600000000000LL + (int64_t)mi * 60000000000LL +
                                 (int64_t)sec * 1000000000LL + nano);
    char buf[128];
    char *ds = to_utf8(jc_localdate_toString(date));
    char *ts = to_utf8(jc_localtime_toString(time));
    snprintf(buf, sizeof buf, "%sT%s%s", ds, ts, d->kind == 4 ? "Z" : "");
    return str_cstr(buf);
  }
  return format_components(d->pattern, y, mo, day, h, mi, sec, nano, dow);
}

int64_t jc_dtf_toString(int64_t o) {
  jc_dtf *d = dtf_of(o);
  switch (d->kind) {
    case 1: return str_cstr("ISO_LOCAL_DATE");
    case 2: return str_cstr("ISO_LOCAL_TIME");
    case 3: return str_cstr("ISO_LOCAL_DATE_TIME");
    case 4: return str_cstr("ISO_INSTANT");
    default: return d->pattern != 0 ? d->pattern : str_cstr("");
  }
}

/* Formatting entry points on the temporal types delegate to the formatter. */
int64_t jc_localdate_format(int64_t o, int64_t fmt) { return jc_dtf_format(fmt, o); }
int64_t jc_localtime_format(int64_t o, int64_t fmt) { return jc_dtf_format(fmt, o); }
int64_t jc_localdatetime_format(int64_t o, int64_t fmt) { return jc_dtf_format(fmt, o); }
int64_t jc_instant_format(int64_t o, int64_t fmt) { return jc_dtf_format(fmt, o); }

/* ------------------------------------------------------------- Period */

typedef struct jc_period {
  jc_class *klass;
  int32_t years;
  int32_t months;
  int32_t days;
} jc_period;

static jc_period *period_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_period *)(intptr_t)o;
}

static int64_t period_new(int32_t y, int32_t m, int32_t d) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/time/Period"));
  jc_period *p = (jc_period *)(intptr_t)o;
  p->years = y;
  p->months = m;
  p->days = d;
  return (int64_t)(intptr_t)o;
}

int64_t jc_period_of(int32_t y, int32_t m, int32_t d) { return period_new(y, m, d); }

int64_t jc_period_zero(void) { return period_new(0, 0, 0); }

int64_t jc_period_of_years(int32_t y) { return period_new(y, 0, 0); }
int64_t jc_period_of_months(int32_t m) { return period_new(0, m, 0); }
int64_t jc_period_of_weeks(int32_t w) { return period_new(0, 0, w * 7); }
int64_t jc_period_of_days(int32_t d) { return period_new(0, 0, d); }

int32_t jc_period_getYears(int64_t o) { return period_of(o)->years; }
int32_t jc_period_getMonths(int64_t o) { return period_of(o)->months; }
int32_t jc_period_getDays(int64_t o) { return period_of(o)->days; }

int64_t jc_period_between(int64_t fromDate, int64_t toDate) {
  int y1, m1, d1, y2, m2, d2;
  civil_from_days(date_day(fromDate), &y1, &m1, &d1);
  civil_from_days(date_day(toDate), &y2, &m2, &d2);
  int64_t totalMonths = (int64_t)(y2 - y1) * 12 + (m2 - m1);
  int32_t days = d2 - d1;
  if (totalMonths > 0 && days < 0) {
    totalMonths--;
    int64_t calc = date_day(jc_localdate_plusMonths(fromDate, totalMonths));
    days = (int32_t)(date_day(toDate) - calc);
  } else if (totalMonths < 0 && days > 0) {
    totalMonths++;
    int64_t calc = date_day(jc_localdate_plusMonths(fromDate, totalMonths));
    days = (int32_t)(date_day(toDate) - calc);
  }
  return period_new((int32_t)(totalMonths / 12), (int32_t)(totalMonths % 12), days);
}

int64_t jc_period_normalized(int64_t o) {
  jc_period *p = period_of(o);
  return period_new(p->years + p->months / 12, p->months % 12, p->days);
}

int64_t jc_period_plus(int64_t o, int64_t other) {
  jc_period *a = period_of(o);
  jc_period *b = period_of(other);
  return period_new(a->years + b->years, a->months + b->months, a->days + b->days);
}

int64_t jc_period_minus(int64_t o, int64_t other) {
  jc_period *a = period_of(o);
  jc_period *b = period_of(other);
  return period_new(a->years - b->years, a->months - b->months, a->days - b->days);
}

int64_t jc_period_multipliedBy(int64_t o, int32_t n) {
  jc_period *p = period_of(o);
  return period_new(p->years * n, p->months * n, p->days * n);
}

int64_t jc_period_negated(int64_t o) {
  jc_period *p = period_of(o);
  return period_new(-p->years, -p->months, -p->days);
}

int32_t jc_period_isZero(int64_t o) {
  jc_period *p = period_of(o);
  return p->years == 0 && p->months == 0 && p->days == 0;
}

int32_t jc_period_isNegative(int64_t o) {
  jc_period *p = period_of(o);
  return p->years < 0 || p->months < 0 || p->days < 0;
}

int64_t jc_period_toString(int64_t o) {
  jc_period *p = period_of(o);
  char buf[96];
  int n = 0;
  if (p->years == 0 && p->months == 0 && p->days == 0) return jc_string_from_utf8("P0D", 3);
  buf[n++] = 'P';
  if (p->years != 0) n += sprintf(buf + n, "%dY", p->years);
  if (p->months != 0) n += sprintf(buf + n, "%dM", p->months);
  if (p->days != 0) n += sprintf(buf + n, "%dD", p->days);
  return jc_string_from_utf8(buf, n);
}

int64_t jc_localdate_plus_period(int64_t o, int64_t period) {
  jc_period *p = period_of(period);
  int64_t d = jc_localdate_plusYears(o, p->years);
  d = jc_localdate_plusMonths(d, p->months);
  return new_localdate(date_day(d) + p->days);
}

int64_t jc_localdate_minus_period(int64_t o, int64_t period) {
  jc_period *p = period_of(period);
  int64_t d = jc_localdate_plusYears(o, -p->years);
  d = jc_localdate_plusMonths(d, -p->months);
  return new_localdate(date_day(d) - p->days);
}

/* ------------------------------------------------------- YearMonth, MonthDay */

typedef struct jc_yearmonth {
  jc_class *klass;
  int32_t year;
  int32_t month;
} jc_yearmonth;

int64_t jc_yearmonth_of(int32_t y, int32_t m) {
  if (m < 1 || m > 12) {
    jc_throw_class(jc_class_for_name("java/time/DateTimeException"), "invalid month");
  }
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/time/YearMonth"));
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  ym->year = y;
  ym->month = m;
  return (int64_t)(intptr_t)o;
}

int32_t jc_yearmonth_getYear(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((jc_yearmonth *)(intptr_t)o)->year;
}

int32_t jc_yearmonth_getMonthValue(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((jc_yearmonth *)(intptr_t)o)->month;
}

int64_t jc_yearmonth_getMonth(int64_t o) { return jc_month_of(jc_yearmonth_getMonthValue(o) - 1); }

int32_t jc_yearmonth_lengthOfMonth(int64_t o) {
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  return month_len(ym->year, ym->month);
}

int32_t jc_yearmonth_isLeapYear(int64_t o) {
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  return month_len(ym->year, 2) == 29;
}

int64_t jc_yearmonth_atDay(int64_t o, int32_t day) {
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  return jc_localdate_of(ym->year, ym->month, day);
}

int64_t jc_yearmonth_atEndOfMonth(int64_t o) {
  return jc_yearmonth_atDay(o, jc_yearmonth_lengthOfMonth(o));
}

static int64_t yearmonth_new(int32_t y, int32_t m) {
  while (m < 1) {
    m += 12;
    y--;
  }
  while (m > 12) {
    m -= 12;
    y++;
  }
  return jc_yearmonth_of(y, m);
}

int64_t jc_yearmonth_plusYears(int64_t o, int64_t n) {
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  return yearmonth_new(ym->year + (int32_t)n, ym->month);
}

int64_t jc_yearmonth_plusMonths(int64_t o, int64_t n) {
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  int64_t total = (int64_t)ym->year * 12 + (ym->month - 1) + n;
  return yearmonth_new((int32_t)(total / 12), (int32_t)(total % 12) + 1);
}

int64_t jc_yearmonth_minusYears(int64_t o, int64_t n) { return jc_yearmonth_plusYears(o, -n); }
int64_t jc_yearmonth_minusMonths(int64_t o, int64_t n) { return jc_yearmonth_plusMonths(o, -n); }

int32_t jc_yearmonth_compareTo(int64_t o, int64_t other) {
  jc_yearmonth *a = (jc_yearmonth *)(intptr_t)o;
  jc_yearmonth *b = (jc_yearmonth *)(intptr_t)other;
  if (a->year != b->year) return a->year < b->year ? -1 : 1;
  if (a->month != b->month) return a->month < b->month ? -1 : 1;
  return 0;
}

int32_t jc_yearmonth_isBefore(int64_t o, int64_t other) { return jc_yearmonth_compareTo(o, other) < 0; }
int32_t jc_yearmonth_isAfter(int64_t o, int64_t other) { return jc_yearmonth_compareTo(o, other) > 0; }

int64_t jc_yearmonth_toString(int64_t o) {
  jc_yearmonth *ym = (jc_yearmonth *)(intptr_t)o;
  char buf[32];
  snprintf(buf, sizeof buf, "%04d-%02d", ym->year, ym->month);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

typedef struct jc_monthday {
  jc_class *klass;
  int32_t month;
  int32_t day;
} jc_monthday;

int64_t jc_monthday_of(int32_t m, int32_t d) {
  if (m < 1 || m > 12 || d < 1 || d > month_len(2000, m)) {
    jc_throw_class(jc_class_for_name("java/time/DateTimeException"), "invalid month-day");
  }
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/time/MonthDay"));
  jc_monthday *md = (jc_monthday *)(intptr_t)o;
  md->month = m;
  md->day = d;
  return (int64_t)(intptr_t)o;
}

int64_t jc_monthday_of_month(int64_t month, int32_t day) {
  return jc_monthday_of(jc_month_getValue(month), day);
}

int64_t jc_yearmonth_of_month(int32_t year, int64_t month) {
  return jc_yearmonth_of(year, jc_month_getValue(month));
}

int32_t jc_monthday_getMonthValue(int64_t o) { return ((jc_monthday *)(intptr_t)o)->month; }
int32_t jc_monthday_getDayOfMonth(int64_t o) { return ((jc_monthday *)(intptr_t)o)->day; }
int64_t jc_monthday_getMonth(int64_t o) { return jc_month_of(jc_monthday_getMonthValue(o) - 1); }

int64_t jc_monthday_atYear(int64_t o, int32_t year) {
  jc_monthday *md = (jc_monthday *)(intptr_t)o;
  int32_t day = md->day;
  int32_t len = month_len(year, md->month);
  if (day > len) day = len;
  return jc_localdate_of(year, md->month, day);
}

int32_t jc_monthday_isValidYear(int64_t o, int32_t year) {
  jc_monthday *md = (jc_monthday *)(intptr_t)o;
  return md->day <= month_len(year, md->month);
}

int32_t jc_monthday_compareTo(int64_t o, int64_t other) {
  jc_monthday *a = (jc_monthday *)(intptr_t)o;
  jc_monthday *b = (jc_monthday *)(intptr_t)other;
  if (a->month != b->month) return a->month < b->month ? -1 : 1;
  if (a->day != b->day) return a->day < b->day ? -1 : 1;
  return 0;
}

int64_t jc_monthday_toString(int64_t o) {
  jc_monthday *md = (jc_monthday *)(intptr_t)o;
  char buf[32];
  snprintf(buf, sizeof buf, "--%02d-%02d", md->month, md->day);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}

/* -------------------------------------------------- ZoneId / ZonedDateTime */

typedef struct jc_zone {
  jc_class *klass;
  int32_t offset;
  int64_t id;
} jc_zone;

typedef struct jc_zoned {
  jc_class *klass;
  int64_t ldt;
  int32_t offset;
  int64_t zone;
} jc_zoned;

static int format_offset(char *buf, size_t cap, int32_t offset) {
  if (offset == 0) return snprintf(buf, cap, "Z");
  int32_t abs = offset < 0 ? -offset : offset;
  int32_t h = abs / 3600, m = (abs % 3600) / 60, s = abs % 60;
  if (s != 0) {
    return snprintf(buf, cap, "%c%02d:%02d:%02d", offset < 0 ? '-' : '+', h, m, s);
  }
  return snprintf(buf, cap, "%c%02d:%02d", offset < 0 ? '-' : '+', h, m);
}

static int64_t zone_new_named(const char *cls, const char *id, int32_t offset) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(cls));
  jc_zone *z = (jc_zone *)(intptr_t)o;
  z->offset = offset;
  z->id = jc_string_from_utf8(id, (int32_t)strlen(id));
  return (int64_t)(intptr_t)o;
}

static int64_t zone_new(const char *cls, int32_t offset) {
  char buf[16];
  int n = format_offset(buf, sizeof buf, offset);
  return zone_new_named(cls, buf, offset);
}

static int zone_id_is_offset(const char *id) {
  if (id == NULL) return 0;
  return strcmp(id, "Z") == 0 || id[0] == '+' || id[0] == '-';
}

int64_t jc_zoneoffset_utc(void) {
  static int64_t cached;
  if (cached == 0) cached = zone_new("java/time/ZoneOffset", 0);
  return cached;
}

int64_t jc_zone_system_default(void) {
  int64_t tz = jc_timezone_getDefault();
  int64_t idobj = jc_timezone_getID(tz);
  char *id = to_utf8(idobj);
  return zone_new_named("java/time/ZoneId", id ? id : "UTC", 0);
}

static int32_t parse_offset(const char *s) {
  if (s == NULL) return 0;
  if (strcmp(s, "Z") == 0 || strcmp(s, "UTC") == 0 || strcmp(s, "GMT") == 0) return 0;
  if (s[0] == '+' || s[0] == '-') {
    int32_t sign = s[0] == '-' ? -1 : 1;
    int h = 0, m = 0, sec = 0;
    int parts = sscanf(s + 1, "%d:%d:%d", &h, &m, &sec);
    if (parts < 1) return 0;
    return sign * (h * 3600 + m * 60 + sec);
  }
  return 0;
}

int64_t jc_zone_id_of(int64_t text) {
  if (text == 0) jc_throw_null();
  char *id = to_utf8(text);
  if (strcmp(id, "Z") == 0 || id[0] == '+' || id[0] == '-') {
    return zone_new("java/time/ZoneOffset", parse_offset(id));
  }
  if (jc_tz_has_zone_id(id)) {
    return zone_new_named("java/time/ZoneId", id, 0);
  }
  if ((strncmp(id, "GMT", 3) == 0 || strncmp(id, "UTC", 3) == 0) &&
      (id[3] == '+' || id[3] == '-') && isdigit((unsigned char)id[4])) {
    const char *suffix = id + 3;
    if (strcmp(suffix, "+0") == 0 || strcmp(suffix, "-0") == 0) {
      return zone_new_named("java/time/ZoneId", id[0] == 'U' ? "UTC" : "GMT", 0);
    }
    return zone_new_named("java/time/ZoneId", id, 0);
  }
  char msg[256];
  snprintf(msg, sizeof msg, "Unknown time-zone ID: %s", id);
  jc_throw_class(jc_class_for_name("java/time/zone/ZoneRulesException"), msg);
  return 0;
}

int64_t jc_zoneoffset_of(int64_t text) {
  return zone_new("java/time/ZoneOffset", parse_offset(to_utf8(text)));
}

int64_t jc_zoneoffset_of_hours(int32_t hours) { return zone_new("java/time/ZoneOffset", hours * 3600); }

int64_t jc_zoneoffset_of_hours_minutes(int32_t hours, int32_t minutes) {
  return zone_new("java/time/ZoneOffset", hours * 3600 + minutes * 60);
}

int32_t jc_zone_get_offset(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((jc_zone *)(intptr_t)o)->offset;
}

int64_t jc_zone_get_id(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((jc_zone *)(intptr_t)o)->id;
}

int32_t jc_zone_equal(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return 0;
  if (a == b) return 1;
  char *ia = to_utf8(((jc_zone *)(intptr_t)a)->id);
  char *ib = to_utf8(((jc_zone *)(intptr_t)b)->id);
  return ia != NULL && ib != NULL && strcmp(ia, ib) == 0;
}

static int64_t zoned_new(int64_t ldt, int32_t offset, int64_t zone) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/time/ZonedDateTime"));
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  z->ldt = ldt;
  z->offset = offset;
  z->zone = zone;
  return (int64_t)(intptr_t)o;
}

static int64_t ldt_from_epoch(int64_t seconds, int64_t nanos) {
  int64_t day = floor_div(seconds, 86400);
  int64_t nanoOfDay = (seconds - day * 86400) * 1000000000LL + nanos;
  if (nanoOfDay >= 86400000000000LL) {
    day++;
    nanoOfDay -= 86400000000000LL;
  }
  return new_localdatetime(day, nanoOfDay);
}

static int64_t zone_id_of(int64_t zone) {
  if (zone == 0) jc_throw_null();
  return ((jc_zone *)(intptr_t)zone)->id;
}

static int32_t zone_resolve_ldt(int64_t ldt, int64_t zone, int64_t *out_ldt) {
  int64_t day = *(int64_t *)((char *)(intptr_t)ldt + 8);
  int64_t nanoOfDay = *(int64_t *)((char *)(intptr_t)ldt + 16);
  int64_t local_secs = day * 86400 + nanoOfDay / 1000000000LL;
  int64_t nano_part = nanoOfDay % 1000000000LL;
  int32_t off = 0;
  int64_t resolved = local_secs;
  (void)jc_tz_resolve_local_secs(to_utf8(zone_id_of(zone)), local_secs, &off, &resolved);
  *out_ldt = resolved != local_secs ? ldt_from_epoch(resolved, nano_part) : ldt;
  return off;
}

int64_t jc_zoned_of_lt(int64_t ldt, int64_t zone) {
  int64_t resolved = ldt;
  int32_t offset = zone_resolve_ldt(ldt, zone, &resolved);
  return zoned_new(resolved, offset, zone);
}

int64_t jc_zoned_of_date_time(int64_t date, int64_t time, int64_t zone) {
  int64_t day = jc_localdate_toEpochDay(date);
  int64_t nanoOfDay = ((int64_t)jc_localtime_getHour(time) * 3600 +
                       (int64_t)jc_localtime_getMinute(time) * 60 +
                       (int64_t)jc_localtime_getSecond(time)) * 1000000000LL +
                      jc_localtime_getNano(time);
  return jc_zoned_of_lt(new_localdatetime(day, nanoOfDay), zone);
}

int64_t jc_zoned_of_instant(int64_t instant, int64_t zone) {
  int64_t sec = *(int64_t *)((char *)(intptr_t)instant + 8);
  int32_t nano = *(int32_t *)((char *)(intptr_t)instant + 16);
  int32_t offset = jc_tz_offset_secs_for_id(to_utf8(zone_id_of(zone)), sec, NULL);
  int64_t ldt = ldt_from_epoch(sec + offset, nano);
  return zoned_new(ldt, offset, zone);
}

int64_t jc_localdatetime_at_zone(int64_t ldt, int64_t zone) {
  return jc_zoned_of_lt(ldt, zone);
}

int64_t jc_zoned_now(int64_t zone) {
  if (zone == 0) zone = jc_zone_system_default();
  return jc_zoned_of_instant(jc_instant_now(), zone);
}
int64_t jc_zoned_to_local_date(int64_t o) { return jc_localdatetime_toLocalDate(((jc_zoned *)(intptr_t)o)->ldt); }
int64_t jc_zoned_to_local_time(int64_t o) { return jc_localdatetime_toLocalTime(((jc_zoned *)(intptr_t)o)->ldt); }
int64_t jc_zoned_to_local_datetime(int64_t o) { return ((jc_zoned *)(intptr_t)o)->ldt; }
int64_t jc_zoned_get_offset(int64_t o) {
  if (o == 0) jc_throw_null();
  return zone_new("java/time/ZoneOffset", ((jc_zoned *)(intptr_t)o)->offset);
}
int64_t jc_zoned_get_zone(int64_t o) { return ((jc_zoned *)(intptr_t)o)->zone; }

int32_t jc_zoned_get_year(int64_t o) { return jc_localdatetime_getYear(((jc_zoned *)(intptr_t)o)->ldt); }
int32_t jc_zoned_get_month(int64_t o) { return jc_localdatetime_getMonthValue(((jc_zoned *)(intptr_t)o)->ldt); }
int32_t jc_zoned_get_day(int64_t o) { return jc_localdatetime_getDayOfMonth(((jc_zoned *)(intptr_t)o)->ldt); }
int32_t jc_zoned_get_hour(int64_t o) { return jc_localdatetime_getHour(((jc_zoned *)(intptr_t)o)->ldt); }
int32_t jc_zoned_get_minute(int64_t o) { return jc_localdatetime_getMinute(((jc_zoned *)(intptr_t)o)->ldt); }
int32_t jc_zoned_get_second(int64_t o) { return jc_localdatetime_getSecond(((jc_zoned *)(intptr_t)o)->ldt); }

int64_t jc_zoned_to_instant(int64_t o) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  int64_t day = *(int64_t *)((char *)(intptr_t)z->ldt + 8);
  int64_t nanoOfDay = *(int64_t *)((char *)(intptr_t)z->ldt + 16);
  return new_instant(day * 86400 + nanoOfDay / 1000000000LL - z->offset, nanoOfDay % 1000000000LL);
}

int64_t jc_zoned_to_epoch_second(int64_t o) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  int64_t day = *(int64_t *)((char *)(intptr_t)z->ldt + 8);
  int64_t nanoOfDay = *(int64_t *)((char *)(intptr_t)z->ldt + 16);
  return day * 86400 + nanoOfDay / 1000000000LL - z->offset;
}

int64_t jc_zoned_with_zone_same_instant(int64_t o, int64_t zone) {
  return jc_zoned_of_instant(jc_zoned_to_instant(o), zone);
}

int64_t jc_zoned_plus_days(int64_t o, int64_t n) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  return jc_zoned_of_lt(jc_localdatetime_plusDays(z->ldt, n), z->zone);
}

int64_t jc_zoned_plus_hours(int64_t o, int64_t n) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  int64_t day = *(int64_t *)((char *)(intptr_t)z->ldt + 8);
  int64_t nanoOfDay = *(int64_t *)((char *)(intptr_t)z->ldt + 16);
  int64_t epoch = day * 86400 + nanoOfDay / 1000000000LL - z->offset;
  return jc_zoned_of_instant(new_instant(epoch + n * 3600, nanoOfDay % 1000000000LL), z->zone);
}

int64_t jc_zoned_plus_months(int64_t o, int64_t n) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  int64_t day = *(int64_t *)((char *)(intptr_t)z->ldt + 8);
  int64_t nanoOfDay = *(int64_t *)((char *)(intptr_t)z->ldt + 16);
  int64_t shifted = jc_localdate_plusMonths(new_localdate(day), n);
  int64_t newDay = *(int64_t *)((char *)(intptr_t)shifted + 8);
  return jc_zoned_of_lt(new_localdatetime(newDay, nanoOfDay), z->zone);
}

static int64_t zoned_with_offset_choice(int64_t o, int earlier) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  int64_t day = *(int64_t *)((char *)(intptr_t)z->ldt + 8);
  int64_t nanoOfDay = *(int64_t *)((char *)(intptr_t)z->ldt + 16);
  int64_t local_secs = day * 86400 + nanoOfDay / 1000000000LL;
  int32_t early = 0, late = 0;
  int n = jc_tz_local_offset_range(to_utf8(zone_id_of(z->zone)), local_secs, &early, &late);
  int32_t off = z->offset;
  if (n >= 2) off = earlier ? early : late;
  if (off == z->offset) return o;
  return zoned_new(z->ldt, off, z->zone);
}

int64_t jc_zoned_with_earlier_offset(int64_t o) { return zoned_with_offset_choice(o, 1); }
int64_t jc_zoned_with_later_offset(int64_t o) { return zoned_with_offset_choice(o, 0); }

int64_t jc_zoned_toString(int64_t o) {
  jc_zoned *z = (jc_zoned *)(intptr_t)o;
  char *base = to_utf8(jc_localdatetime_toString(z->ldt));
  char offbuf[16];
  format_offset(offbuf, sizeof offbuf, z->offset);
  char *id = to_utf8(((jc_zone *)(intptr_t)z->zone)->id);
  int bracketed = !zone_id_is_offset(id);
  size_t len = strlen(base) + strlen(offbuf) +
               (bracketed ? strlen(id) + 2 : 0) + 1;
  char *buf = (char *)GC_MALLOC(len);
  if (bracketed) snprintf(buf, len, "%s%s[%s]", base, offbuf, id);
  else snprintf(buf, len, "%s%s", base, offbuf);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}
