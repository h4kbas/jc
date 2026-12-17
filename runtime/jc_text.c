/* java.util.Date and Formatter %t date/time support. */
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
static int32_t is_java_date_class(jc_class *k) {
  for (; k != NULL; k = k->super) {
    if (k->name != NULL && strcmp(k->name, "java/util/Date") == 0) return 1;
  }
  return 0;
}
int32_t jc_date_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  if (!is_java_date_class(jc_class_of(o))) return 0;
  if (!is_java_date_class(jc_class_of(other))) return 0;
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

static const char *short_days[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *short_months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *long_months[12] = {"January", "February", "March", "April", "May", "June",
                                      "July", "August", "September", "October", "November", "December"};
static const char *long_days[7] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                   "Thursday", "Friday", "Saturday"};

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
