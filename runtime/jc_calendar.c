/* TimeZone (with tzdb), Calendar and GregorianCalendar. */
#include "jc.h"
#include "jc_tzdata.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#endif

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

static int ci_strcmp(const char *a, const char *b) {
  while (*a && *b) {
    int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
    if (ca != cb) return ca - cb;
    a++; b++;
  }
  return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int64_t floor_div(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a ^ b) < 0)) q--;
  return q;
}

static int64_t floor_mod(int64_t a, int64_t b) {
  int64_t r = a % b;
  if (r != 0 && ((r ^ b) < 0)) r += b;
  return r;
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

static int is_leap_year(int y) {
  return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
}

static int month_length(int y, int m) {
  static const int lens[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m == 2 && is_leap_year(y)) return 29;
  return lens[m - 1];
}

/* ------------------------------------------------------------ tzdb */

static const jc_tz_zone_data *tz_find_zone(const char *id) {
  int lo = 0, hi = jc_tz_zone_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    int c = strcmp(id, jc_tz_zones[mid].id);
    if (c == 0) return &jc_tz_zones[mid];
    if (c < 0) hi = mid - 1;
    else lo = mid + 1;
  }
  return NULL;
}

static const jc_tz_zone_data *tz_find_zone_nocase(const char *id) {
  for (int i = 0; i < jc_tz_zone_count; i++) {
    if (ci_strcmp(id, jc_tz_zones[i].id) == 0) return &jc_tz_zones[i];
  }
  return NULL;
}

/* parse_gmt_offset handles GMT+hh[:mm] and related fixed-offset IDs. */
static int parse_gmt_offset(const char *id, int32_t *out, char *canon, size_t cap) {
  if (strncmp(id, "GMT", 3) != 0 && strncmp(id, "UTC", 3) != 0) return 0;
  const char *p = id + 3;
  if (*p == '\0') {
    *out = 0;
    snprintf(canon, cap, "%s", id);
    return 1;
  }
  if (*p != '+' && *p != '-') return 0;
  int sign = *p == '-' ? -1 : 1;
  p++;
  if (!isdigit((unsigned char)*p)) return 0;
  int h = 0, m = 0, s = 0;
  while (isdigit((unsigned char)*p)) {
    h = h * 10 + (*p - '0');
    p++;
  }
  int have_min = 0, have_sec = 0;
  if (*p == ':') {
    p++;
    if (!isdigit((unsigned char)*p)) return 0;
    m = (*p++ - '0') * 10;
    if (isdigit((unsigned char)*p)) m += *p++ - '0';
    have_min = 1;
    if (*p == ':') {
      p++;
      if (!isdigit((unsigned char)*p)) return 0;
      s = (*p++ - '0') * 10;
      if (isdigit((unsigned char)*p)) s += *p++ - '0';
      have_sec = 1;
    }
  }
  if (*p != '\0') return 0;
  int off = sign * (h * 3600 + m * 60 + s);
  *out = off;
  char zsign = off < 0 ? '-' : '+';
  int ao = off < 0 ? -off : off;
  int hh = ao / 3600, mm = (ao % 3600) / 60, ss = ao % 60;
  if (ss || have_sec) snprintf(canon, cap, "GMT%c%02d:%02d:%02d", zsign, hh, mm, ss);
  else if (have_min || m) snprintf(canon, cap, "GMT%c%02d:%02d", zsign, hh, mm);
  else snprintf(canon, cap, "GMT%c%02d:%02d", zsign, hh, mm);
  return 1;
}

static int parse_numeric_offset(const char *id, int32_t *out) {
  if (id == NULL) return 0;
  if (strcmp(id, "Z") == 0) {
    *out = 0;
    return 1;
  }
  if ((id[0] != '+' && id[0] != '-') || !isdigit((unsigned char)id[1])) return 0;
  int sign = id[0] == '-' ? -1 : 1;
  const char *p = id + 1;
  char *end = NULL;
  int h = (int)strtol(p, &end, 10);
  if (end == p) return 0;
  p = end;
  int m = 0, s = 0;
  if (*p == ':') {
    p++;
    if (!isdigit((unsigned char)*p)) return 0;
    m = (int)strtol(p, &end, 10);
    p = end;
    if (*p == ':') {
      p++;
      if (!isdigit((unsigned char)*p)) return 0;
      s = (int)strtol(p, &end, 10);
      p = end;
    }
  }
  if (*p != '\0' || m >= 60 || s >= 60) return 0;
  *out = sign * (h * 3600 + m * 60 + s);
  return 1;
}

/* Future timezone rules from Java TransitionRule data. */
typedef struct {
  int valid;
  int32_t std_off, dst_off;
  const jc_tz_rule_data *start, *end;
} TzRules;

static int64_t tz_rule_day(const jc_tz_rule_data *r, int y) {
  int m = r->month;
  if (m < 1) m = 1;
  if (m > 12) m = 12;
  int ml = month_length(y, m);
  int day = r->day;
  if (day > 0) {
    if (day > ml) day = ml;
    if (r->dow >= 0) {
      int64_t base = days_from_civil(y, (unsigned)m, 1);
      int wd = (int)floor_mod(base + (day - 1) + 4, 7); /* Sunday=0 */
      int target = r->dow % 7;
      day += (target - wd + 7) % 7;
    }
  } else {
    day = ml + day + 1;
    if (day < 1) day = 1;
    if (r->dow >= 0) {
      int64_t base = days_from_civil(y, (unsigned)m, 1);
      int wd = (int)floor_mod(base + (day - 1) + 4, 7);
      int target = r->dow % 7;
      day -= (wd - target + 7) % 7;
    }
  }
  return days_from_civil(y, (unsigned)m, (unsigned)day);
}

static int64_t tz_rule_instant(const jc_tz_rule_data *r, int y,
                               int32_t std_off, int32_t dst_off, int is_start) {
  int64_t day = tz_rule_day(r, y);
  int64_t local = day * 86400 + r->secs;
  int32_t off = 0;
  if (r->time_def == 2) off = std_off; /* STANDARD */
  else if (r->time_def == 1) off = is_start ? std_off : dst_off; /* WALL */
  return local - off;
}

static int tz_rules_parse(const jc_tz_zone_data *z, TzRules *tz) {
  if (z == NULL || z->rule_start < 0 || z->rule_end < 0) return 0;
  tz->start = &jc_tz_rules[z->rule_start];
  tz->end = &jc_tz_rules[z->rule_end];
  tz->std_off = z->raw_offset;
  tz->dst_off = z->raw_offset + z->dst_savings;
  tz->valid = 1;
  return 1;
}

static int32_t tz_rules_offset_at(const TzRules *tz, int64_t secs, int *isdst) {
  int y;
  {
    int m, d;
    int64_t local_days = floor_div(secs + tz->std_off, 86400);
    civil_from_days(local_days, &y, &m, &d);
  }
  int64_t start = tz_rule_instant(tz->start, y, tz->std_off, tz->dst_off, 1);
  int64_t end = tz_rule_instant(tz->end, y, tz->std_off, tz->dst_off, 0);
  int active;
  if (start < end) active = secs >= start && secs < end;
  else active = secs >= start || secs < end;
  *isdst = active;
  return active ? tz->dst_off : tz->std_off;
}

static void tz_offset_at_secs(const jc_tz_zone_data *z, int64_t secs, int *off, int *isdst, const char **abbr, int *save) {
  if (save) *save = 0;
  if (z == NULL) {
    *off = 0; *isdst = 0; *abbr = "GMT";
    return;
  }
  TzRules rules;
  int has_rules = tz_rules_parse(z, &rules);
  if (z->trans_count == 0) {
    if (has_rules) {
      *off = tz_rules_offset_at(&rules, secs, isdst);
      if (save && *isdst) *save = z->dst_savings;
      *abbr = *isdst ? z->dst_short : z->std_short;
      return;
    }
    const jc_tz_type_data *t = &jc_tz_types[z->type];
    *off = t->off;
    *isdst = t->dst;
    *abbr = jc_tz_abbrs[t->abbr];
    return;
  }
  const jc_tz_trans_data *tr = &jc_tz_trans[z->trans_start];
  if (secs < tr[0].at) {
    const jc_tz_type_data *t = &jc_tz_types[z->type];
    *off = t->off;
    *isdst = t->dst;
    *abbr = jc_tz_abbrs[t->abbr];
    return;
  }
  if (secs >= tr[z->trans_count - 1].at && has_rules) {
    *off = tz_rules_offset_at(&rules, secs, isdst);
    if (save && *isdst) *save = z->dst_savings;
    *abbr = *isdst ? z->dst_short : z->std_short;
    return;
  }
  int lo = 0, hi = z->trans_count - 1;
  while (lo < hi) {
    int mid = (lo + hi + 1) / 2;
    if (tr[mid].at <= secs) lo = mid;
    else hi = mid - 1;
  }
  *off = tr[lo].off;
  *isdst = tr[lo].dst;
  if (save) *save = tr[lo].save;
  *abbr = jc_tz_abbrs[tr[lo].abbr];
}

static void tz_offset_at(const jc_tz_zone_data *z, int64_t millis, int *off, int *isdst, const char **abbr, int *save) {
  tz_offset_at_secs(z, (int64_t)floor_div(millis, 1000), off, isdst, abbr, save);
}

/* --------------------------------------------------- timezone object */

static int64_t default_tz_obj;
static char default_tz_id[128];

static void init_default_tz_id(void) {
  if (default_tz_id[0] != '\0') return;
  const char *tz = getenv("TZ");
  if (tz != NULL && tz[0] != '\0') {
    if (tz[0] == ':') tz++;
    snprintf(default_tz_id, sizeof default_tz_id, "%s", tz);
    if (tz_find_zone(default_tz_id) != NULL) return;
  }
#ifdef _WIN32
  snprintf(default_tz_id, sizeof default_tz_id, "UTC");
#else
  FILE *f = jc_sys_fopen("/etc/timezone", "r");
  if (f != NULL) {
    char buf[128];
    if (fgets(buf, sizeof buf, f) != NULL) {
      size_t n = strlen(buf);
      while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = '\0';
      if (n > 0 && tz_find_zone(buf) != NULL) {
        snprintf(default_tz_id, sizeof default_tz_id, "%s", buf);
        fclose(f);
        return;
      }
    }
    fclose(f);
  }
  char link[512];
  ssize_t n = readlink("/etc/localtime", link, sizeof link - 1);
  if (n > 0) {
    link[n] = '\0';
    const char *p = strstr(link, "/zoneinfo/");
    if (p != NULL && tz_find_zone(p + 10) != NULL) {
      snprintf(default_tz_id, sizeof default_tz_id, "%s", p + 10);
      return;
    }
  }
  snprintf(default_tz_id, sizeof default_tz_id, "UTC");
#endif
  if (tz_find_zone(default_tz_id) == NULL && getenv("TZ") != NULL) {
    /* A POSIX TZ string may be stored in TZ; keep UTC fallback for safety. */
    const char *tz2 = getenv("TZ");
    if (tz2 != NULL && (strcmp(tz2, "UTC") == 0 || strcmp(tz2, "GMT") == 0)) {
      snprintf(default_tz_id, sizeof default_tz_id, "%s", tz2);
    } else {
      snprintf(default_tz_id, sizeof default_tz_id, "UTC");
    }
  }
}

static void tz_set_id(int64_t o, const char *id) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = str_cstr(id);
}

static char *tz_id_utf8(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 8);
  if (s == 0) return "";
  return to_utf8(s);
}

static const jc_tz_zone_data *tz_zone_of(int64_t o) {
  char *id = tz_id_utf8(o);
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  return z;
}

static int32_t tz_offset_at_obj(int64_t o, int64_t millis, int *isdst, const char **abbr) {
  char *id = tz_id_utf8(o);
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  if (z == NULL) {
    int32_t off = 0;
    char canon[64];
    if (parse_gmt_offset(id, &off, canon, sizeof canon)) {
      if (isdst) *isdst = 0;
      if (abbr) *abbr = "GMT";
      return off;
    }
    if (strcmp(id, "UTC") == 0 || strcmp(id, "GMT") == 0) {
      if (isdst) *isdst = 0;
      if (abbr) *abbr = id;
      return 0;
    }
    if (isdst) *isdst = 0;
    if (abbr) *abbr = "GMT";
    return 0;
  }
  int off = 0, dst = 0;
  const char *ab = "GMT";
  tz_offset_at(z, millis, &off, &dst, &ab, NULL);
  if (isdst) *isdst = dst;
  if (abbr) *abbr = ab;
  return off;
}

static int64_t timezone_alloc_id(const char *id) {
  jc_class *k = jc_class_for_name("java/util/TimeZone");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  tz_set_id((int64_t)(intptr_t)o, id);
  return (int64_t)(intptr_t)o;
}

void jc_timezone_init_name(int64_t o, int64_t name) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
}

int64_t jc_timezone_getDefault(void) {
  init_default_tz_id();
  if (default_tz_obj == 0) default_tz_obj = timezone_alloc_id(default_tz_id);
  return default_tz_obj;
}

void jc_timezone_setDefault(int64_t tz) {
  if (tz == 0) jc_throw_null();
  init_default_tz_id();
  char *id = tz_id_utf8(tz);
  snprintf(default_tz_id, sizeof default_tz_id, "%s", id);
  default_tz_obj = tz;
}

int64_t jc_timezone_getTimeZone(int64_t name) {
  if (name == 0) jc_throw_null();
  char *id = to_utf8(name);
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  if (z != NULL) return timezone_alloc_id(z->id);
  int32_t off = 0;
  char canon[64];
  if (parse_gmt_offset(id, &off, canon, sizeof canon)) return timezone_alloc_id(canon);
  if (strcmp(id, "UTC") == 0 || strcmp(id, "GMT") == 0 || strcmp(id, "Z") == 0) {
    return timezone_alloc_id(strcmp(id, "GMT") == 0 ? "GMT" : "UTC");
  }
  return timezone_alloc_id("GMT");
}

int64_t jc_timezone_getTimeZone_zoneid(int64_t zone) {
  if (zone == 0) jc_throw_null();
  int64_t id = jc_zone_get_id(zone);
  return jc_timezone_getTimeZone(id);
}

int64_t jc_timezone_getID(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t name = *(int64_t *)((char *)(intptr_t)o + 8);
  return name != 0 ? name : str_cstr("GMT");
}

void jc_timezone_setID(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
}

int32_t jc_timezone_getOffset(int64_t o, int64_t millis) {
  return tz_offset_at_obj(o, millis, NULL, NULL) * 1000;
}

int32_t jc_timezone_getRawOffset(int64_t o) {
  char *id = tz_id_utf8(o);
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  if (z != NULL) return z->raw_offset * 1000;
  int32_t off = 0;
  char canon[64];
  if (parse_gmt_offset(id, &off, canon, sizeof canon)) return off * 1000;
  return 0;
}

void jc_timezone_setRawOffset(int64_t o, int32_t off) {
  /* Represent as GMT offset; sufficient for fixed-offset callers. */
  char buf[64];
  int sign = off < 0 ? -1 : 1;
  int ao = off < 0 ? -off : off;
  snprintf(buf, sizeof buf, "GMT%c%02d:%02d", sign < 0 ? '-' : '+', ao / 3600, (ao % 3600) / 60);
  tz_set_id(o, buf);
}

int32_t jc_timezone_getDSTSavings(int64_t o) {
  const jc_tz_zone_data *z = tz_zone_of(o);
  return z != NULL ? z->dst_savings * 1000 : 0;
}

int32_t jc_timezone_useDaylightTime(int64_t o) {
  const jc_tz_zone_data *z = tz_zone_of(o);
  if (z == NULL) return 0;
  return z->dst_savings > 0 ? 1 : 0;
}

int32_t jc_timezone_observesDaylightTime(int64_t o) {
  return jc_timezone_useDaylightTime(o);
}

int32_t jc_timezone_inDaylightTime(int64_t o, int64_t date) {
  if (date == 0) jc_throw_null();
  int64_t millis = jc_date_getTime(date);
  int isdst = 0;
  tz_offset_at_obj(o, millis, &isdst, NULL);
  return isdst;
}

static int32_t tz_offset_for_fields(int64_t o, int era, int year, int month, int date,
                                    int dayOfWeek, int millisInDay) {
  (void)era; (void)dayOfWeek;
  /* month is 0-based in Calendar/TimeZone.getOffset fields. */
  int y = year;
  int mon = month + 1;
  int64_t local = days_from_civil(y, (unsigned)mon, (unsigned)date) * 86400 + millisInDay / 1000;
  int off = tz_offset_at_obj(o, local * 1000, NULL, NULL);
  int off2 = tz_offset_at_obj(o, (local - off) * 1000, NULL, NULL);
  return off2;
}

int32_t jc_timezone_getOffset_fields(int64_t o, int32_t era, int32_t year, int32_t month,
                                     int32_t date, int32_t dayOfWeek, int32_t millisInDay) {
  return tz_offset_for_fields(o, era, year, month, date, dayOfWeek, millisInDay) * 1000;
}

int64_t jc_timezone_getAvailableIDs(void) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, jc_tz_zone_count, 8);
  for (int32_t i = 0; i < jc_tz_zone_count; i++) {
    ((int64_t *)a->data)[i] = str_cstr(jc_tz_zones[i].id);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_timezone_getAvailableIDs_offset(int32_t raw) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  int count = 0;
  for (int i = 0; i < jc_tz_zone_count; i++) if (jc_tz_zones[i].raw_offset * 1000 == raw) count++;
  jc_array *a = (jc_array *)jc_newarray(ak, count, 8);
  int k = 0;
  for (int i = 0; i < jc_tz_zone_count; i++) {
    if (jc_tz_zones[i].raw_offset * 1000 == raw) ((int64_t *)a->data)[k++] = str_cstr(jc_tz_zones[i].id);
  }
  return (int64_t)(intptr_t)a;
}

int64_t jc_timezone_getDisplayName(int64_t o, int32_t daylight, int32_t style, int64_t locale) {
  (void)locale;
  char *id = tz_id_utf8(o);
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  if (z == NULL) {
    if (strncmp(id, "GMT", 3) == 0 || strncmp(id, "GMT", 3) == 0) return str_cstr(id);
    return str_cstr(id);
  }
  const char *name;
  if (style == 0) { /* SHORT */
    name = daylight ? z->dst_short : z->std_short;
  } else {
    name = daylight ? z->dst_name : z->std_name;
  }
  if (name == NULL || *name == '\0') name = z->id;
  return str_cstr(name);
}

int64_t jc_timezone_getDisplayName_default_loc(int64_t o, int64_t locale) {
  return jc_timezone_getDisplayName(o, 0, 1, locale);
}

int32_t jc_timezone_hasSameRules(int64_t a, int64_t b) {
  if (jc_timezone_getRawOffset(a) != jc_timezone_getRawOffset(b)) return 0;
  if (jc_timezone_getDSTSavings(a) != jc_timezone_getDSTSavings(b)) return 0;
  const jc_tz_zone_data *za = tz_zone_of(a), *zb = tz_zone_of(b);
  if (za == NULL || zb == NULL) return 1;
  if (za->raw_offset != zb->raw_offset || za->dst_savings != zb->dst_savings) return 0;
  if (za->rule_start < 0 || zb->rule_start < 0) {
    if (za->rule_start != zb->rule_start || za->rule_end != zb->rule_end) return 0;
  } else {
    for (int i = 0; i < 2; i++) {
      const jc_tz_rule_data *ra = &jc_tz_rules[i == 0 ? za->rule_start : za->rule_end];
      const jc_tz_rule_data *rb = &jc_tz_rules[i == 0 ? zb->rule_start : zb->rule_end];
      if (ra->month != rb->month || ra->day != rb->day || ra->dow != rb->dow ||
          ra->secs != rb->secs || ra->time_def != rb->time_def ||
          ra->end_of_day != rb->end_of_day) return 0;
    }
  }
  if (za->trans_count != zb->trans_count) return 0;
  for (int i = 0; i < za->trans_count; i++) {
    const jc_tz_trans_data *ta = &jc_tz_trans[za->trans_start + i];
    const jc_tz_trans_data *tb = &jc_tz_trans[zb->trans_start + i];
    if (ta->at != tb->at || ta->off != tb->off || ta->dst != tb->dst || ta->save != tb->save) return 0;
  }
  return 1;
}

int64_t jc_timezone_clone(int64_t o) {
  int64_t id = jc_timezone_getID(o);
  return timezone_alloc_id(to_utf8(id));
}

/* ------------------------------------------------ timezone helpers for text/calendar */

int32_t jc_tz_offset_secs_for_id(const char *id, int64_t secs, int32_t *dst_off) {
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  if (z != NULL) {
    int off = 0, dst = 0, save = 0;
    const char *ab = "GMT";
    tz_offset_at_secs(z, secs, &off, &dst, &ab, &save);
    if (dst_off) *dst_off = save;
    return off;
  }
  int32_t off = 0;
  char canon[64];
  if (parse_gmt_offset(id, &off, canon, sizeof canon)) {
    if (dst_off) *dst_off = 0;
    return off;
  }
  if (parse_numeric_offset(id, &off)) {
    if (dst_off) *dst_off = 0;
    return off;
  }
  if (dst_off) *dst_off = 0;
  return 0;
}

int32_t jc_tz_offset_for_id(const char *id, int64_t millis, int32_t *dst_off) {
  return jc_tz_offset_secs_for_id(id, (int64_t)floor_div(millis, 1000), dst_off);
}

int jc_tz_has_zone_id(const char *id) {
  return id != NULL && tz_find_zone(id) != NULL;
}

static int tz_add_offset(int32_t *arr, int n, int cap, int32_t v) {
  for (int i = 0; i < n; i++) if (arr[i] == v) return n;
  if (n < cap) arr[n++] = v;
  return n;
}

static int tz_candidate_offsets(const char *id, int64_t local_secs, int32_t *out, int cap) {
  static const int64_t probes[] = {
      -172800, -86400, -43200, -21600, 0, 21600, 43200, 86400, 172800};
  int n = 0;
  for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); i++) {
    int32_t o = jc_tz_offset_secs_for_id(id, local_secs + probes[i], NULL);
    n = tz_add_offset(out, n, cap, o);
  }
  for (int pass = 0; pass < 2; pass++) {
    int initial = n;
    for (int i = 0; i < initial; i++) {
      int64_t t = local_secs - out[i];
      int32_t o = jc_tz_offset_secs_for_id(id, t, NULL);
      n = tz_add_offset(out, n, cap, o);
    }
  }
  return n;
}

static int tz_valid_offsets(const char *id, int64_t local_secs, int32_t *out, int cap) {
  int32_t cand[16];
  int nc = tz_candidate_offsets(id, local_secs, cand, 16);
  int n = 0;
  for (int i = 0; i < nc; i++) {
    int32_t o = cand[i];
    if (jc_tz_offset_secs_for_id(id, local_secs - o, NULL) == o) {
      n = tz_add_offset(out, n, cap, o);
    }
  }
  return n;
}

int64_t jc_tz_resolve_local_secs(const char *id, int64_t local_secs, int32_t *out_offset,
                                 int64_t *out_local_secs) {
  int32_t valid[4];
  int n = tz_valid_offsets(id, local_secs, valid, 4);
  if (n > 0) {
    int32_t chosen = valid[0];
    for (int i = 1; i < n; i++) if (valid[i] > chosen) chosen = valid[i];
    if (out_offset) *out_offset = chosen;
    if (out_local_secs) *out_local_secs = local_secs;
    return local_secs - chosen;
  }
  int32_t cand[16];
  int nc = tz_candidate_offsets(id, local_secs, cand, 16);
  int found = 0;
  int64_t best_epoch = 0, best_local = local_secs, best_shift = INT64_MAX;
  int32_t best_off = 0;
  for (int i = 0; i < nc; i++) {
    int64_t t = local_secs - cand[i];
    int32_t actual = jc_tz_offset_secs_for_id(id, t, NULL);
    if (actual > cand[i]) {
      int64_t shift = (int64_t)actual - cand[i];
      if (!found || shift < best_shift) {
        found = 1;
        best_shift = shift;
        best_off = actual;
        best_epoch = t;
        best_local = local_secs + shift;
      }
    }
  }
  if (found) {
    if (out_offset) *out_offset = best_off;
    if (out_local_secs) *out_local_secs = best_local;
    return best_epoch;
  }
  int32_t off = jc_tz_offset_secs_for_id(id, local_secs, NULL);
  if (out_offset) *out_offset = off;
  if (out_local_secs) *out_local_secs = local_secs;
  return local_secs - off;
}

int jc_tz_local_offset_range(const char *id, int64_t local_secs, int32_t *earlier, int32_t *later) {
  int32_t offs[4];
  int n = tz_valid_offsets(id, local_secs, offs, 4);
  if (n <= 0) {
    int32_t off = jc_tz_offset_secs_for_id(id, local_secs, NULL);
    if (earlier) *earlier = off;
    if (later) *later = off;
    return 1;
  }
  int32_t hi = offs[0], lo = offs[0];
  for (int i = 1; i < n; i++) {
    if (offs[i] > hi) hi = offs[i];
    if (offs[i] < lo) lo = offs[i];
  }
  if (earlier) *earlier = hi;
  if (later) *later = lo;
  return n;
}

void jc_tz_abbr_for_id(const char *id, int64_t millis, char *out, size_t cap) {
  const jc_tz_zone_data *z = tz_find_zone(id);
  if (z == NULL) z = tz_find_zone_nocase(id);
  if (z != NULL) {
    int off = 0, dst = 0;
    const char *ab = "GMT";
    tz_offset_at(z, millis, &off, &dst, &ab, NULL);
    snprintf(out, cap, "%s", ab != NULL ? ab : (dst ? z->dst_short : z->std_short));
    return;
  }
  int32_t off = 0;
  char canon[64];
  if (parse_gmt_offset(id, &off, canon, sizeof canon)) {
    snprintf(out, cap, "%s", id);
    return;
  }
  snprintf(out, cap, "%s", "UTC");
}

int64_t jc_tz_from_local_seconds(int64_t local_secs, int32_t millis_part, const char *id) {
  int64_t guess = local_secs * 1000 + millis_part;
  int32_t off = jc_tz_offset_for_id(id, guess, NULL);
  int64_t utc = (local_secs - off) * 1000 + millis_part;
  int32_t off2 = jc_tz_offset_for_id(id, utc, NULL);
  if (off2 != off) utc = (local_secs - off2) * 1000 + millis_part;
  return utc;
}

int64_t jc_tz_millis_from_civil(int y, int mon, int day, int hour, int minute, int sec,
                                int ms, const char *id) {
  int64_t days = days_from_civil(y, (unsigned)mon, (unsigned)day);
  int64_t local_secs = days * 86400 + hour * 3600 + minute * 60 + sec;
  return jc_tz_from_local_seconds(local_secs, ms, id);
}

void jc_tz_civil_from_millis(int64_t millis, const char *id, int *out_y, int *out_mo, int *out_d,
                             int *out_h, int *out_mi, int *out_s, int *out_ms,
                             int *out_wday, int *out_yday, int *out_isdst,
                             int32_t *out_offset, int32_t *out_dst) {
  int32_t dst = 0;
  int32_t off = jc_tz_offset_for_id(id, millis, &dst);
  int64_t ms = floor_mod(millis, 1000);
  int64_t secs = floor_div(millis - ms, 1000);
  int64_t local = secs + off;
  int64_t days = floor_div(local, 86400);
  int sod = (int)(local - days * 86400);
  int y, m, d;
  civil_from_days(days, &y, &m, &d);
  if (out_y) *out_y = y;
  if (out_mo) *out_mo = m;
  if (out_d) *out_d = d;
  if (out_h) *out_h = sod / 3600;
  if (out_mi) *out_mi = (sod % 3600) / 60;
  if (out_s) *out_s = sod % 60;
  if (out_ms) *out_ms = (int)ms;
  if (out_wday) *out_wday = (int)floor_mod(days + 4, 7); /* Sunday=0 */
  if (out_yday) {
    int n = d;
    for (int i = 1; i < m; i++) n += month_length(y, i);
    *out_yday = n;
  }
  if (out_isdst) *out_isdst = dst ? 1 : 0;
  if (out_offset) *out_offset = off;
  if (out_dst) *out_dst = dst;
}

/* ------------------------------------------------ Calendar/GregorianCalendar */

enum {
  F_ERA = 0, F_YEAR, F_MONTH, F_WEEK_OF_YEAR, F_WEEK_OF_MONTH,
  F_DATE, F_DAY_OF_YEAR, F_DAY_OF_WEEK, F_DAY_OF_WEEK_IN_MONTH,
  F_AM_PM, F_HOUR, F_HOUR_OF_DAY, F_MINUTE, F_SECOND,
  F_MILLISECOND, F_ZONE_OFFSET, F_DST_OFFSET, F_FIELD_COUNT
};

typedef struct jc_cal {
  int64_t millis;
  int64_t zone;
  int64_t locale;
  int32_t fields[F_FIELD_COUNT];
  int lenient;
  int first_day;   /* 1=Sunday .. 7=Saturday */
  int min_days;
  int time_valid;
  int fields_valid;
  int explicit_date; /* DATE set independently of DAY_OF_YEAR */
} jc_cal;

static jc_cal *cal_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_cal *c = *(jc_cal **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

int32_t jc_cldr_first_day(int64_t locale);
int32_t jc_cldr_min_days(int64_t locale);

static int64_t cal_new_state(int64_t zone, int64_t locale) {
  jc_cal *c = (jc_cal *)GC_MALLOC(sizeof(jc_cal));
  if (zone == 0) zone = jc_timezone_getDefault();
  if (locale == 0) locale = jc_locale_getDefault();
  c->zone = zone;
  c->locale = locale;
  c->lenient = 1;
  c->first_day = jc_cldr_first_day(locale);
  c->min_days = jc_cldr_min_days(locale);
  c->millis = 0;
  c->time_valid = 0;
  c->fields_valid = 0;
  for (int i = 0; i < F_FIELD_COUNT; i++) c->fields[i] = 0;
  /* Java GregorianCalendar() starts at current time. */
#ifdef _WIN32
  c->millis = (int64_t)time(NULL) * 1000;
#else
  struct timespec ts;
  if (clock_gettime(CLOCK_REALTIME, &ts) == 0) {
    c->millis = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
  } else {
    c->millis = (int64_t)time(NULL) * 1000;
  }
#endif
  c->time_valid = 1;
  return (int64_t)(intptr_t)c;
}

void jc_calendar_clear(int64_t o);
void jc_calendar_set(int64_t o, int32_t field, int32_t value);

static void cal_init_obj(int64_t o, int64_t zone, int64_t locale) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = cal_new_state(zone, locale);
}

void jc_gcal_init(int64_t o) { cal_init_obj(o, 0, 0); }
void jc_gcal_init_tz(int64_t o, int64_t zone) { cal_init_obj(o, zone, 0); }
void jc_gcal_init_locale(int64_t o, int64_t locale) { cal_init_obj(o, 0, locale); }
void jc_gcal_init_tz_locale(int64_t o, int64_t zone, int64_t locale) { cal_init_obj(o, zone, locale); }

void jc_gcal_init_ymd(int64_t o, int32_t y, int32_t m, int32_t d) {
  cal_init_obj(o, 0, 0);
  jc_calendar_clear(o);
  jc_gcal_set_ymd(o, y, m, d);
}

void jc_gcal_set_ymd(int64_t o, int32_t y, int32_t m, int32_t d) {
  jc_calendar_set(o, F_YEAR, y);
  jc_calendar_set(o, F_MONTH, m);
  jc_calendar_set(o, F_DATE, d);
}

void jc_gcal_init_ymdhmin(int64_t o, int32_t y, int32_t m, int32_t d, int32_t h, int32_t mi) {
  cal_init_obj(o, 0, 0);
  jc_calendar_clear(o);
  jc_gcal_set_ymd(o, y, m, d);
  jc_calendar_set(o, F_HOUR_OF_DAY, h);
  jc_calendar_set(o, F_MINUTE, mi);
}

void jc_gcal_init_ymdhmis(int64_t o, int32_t y, int32_t m, int32_t d, int32_t h, int32_t mi, int32_t s) {
  cal_init_obj(o, 0, 0);
  jc_calendar_clear(o);
  jc_gcal_set_ymd(o, y, m, d);
  jc_calendar_set(o, F_HOUR_OF_DAY, h);
  jc_calendar_set(o, F_MINUTE, mi);
  jc_calendar_set(o, F_SECOND, s);
}

int64_t jc_calendar_getInstance(void) {
  jc_class *k = jc_class_for_name("java/util/GregorianCalendar");
  jc_object *o = (jc_object *)jc_alloc(k);
  cal_init_obj((int64_t)(intptr_t)o, 0, 0);
  return (int64_t)(intptr_t)o;
}

int64_t jc_calendar_getInstance_tz(int64_t zone) {
  jc_class *k = jc_class_for_name("java/util/GregorianCalendar");
  jc_object *o = (jc_object *)jc_alloc(k);
  cal_init_obj((int64_t)(intptr_t)o, zone, 0);
  return (int64_t)(intptr_t)o;
}

int64_t jc_calendar_getInstance_locale(int64_t locale) {
  jc_class *k = jc_class_for_name("java/util/GregorianCalendar");
  jc_object *o = (jc_object *)jc_alloc(k);
  cal_init_obj((int64_t)(intptr_t)o, 0, locale);
  return (int64_t)(intptr_t)o;
}

int64_t jc_calendar_getInstance_tz_locale(int64_t zone, int64_t locale) {
  jc_class *k = jc_class_for_name("java/util/GregorianCalendar");
  jc_object *o = (jc_object *)jc_alloc(k);
  cal_init_obj((int64_t)(intptr_t)o, zone, locale);
  return (int64_t)(intptr_t)o;
}

static void cal_set_millis(jc_cal *c, int64_t millis) {
  c->millis = millis;
  c->time_valid = 1;
  c->fields_valid = 0;
}

static int64_t cal_zone_id(jc_cal *c) {
  int64_t id = jc_timezone_getID(c->zone);
  return id;
}

/* Week of a period (year/month) start relative to its first day; may be
 * negative when the first week starts before the period begins. */
static int64_t cal_period_week1_start(int64_t period_day0, int first_day, int min_days) {
  int wday = (int)floor_mod(period_day0 + 4, 7) + 1;
  int rel = (int)floor_mod(wday - first_day, 7);
  int partial = 7 - rel;
  return partial >= min_days ? -(int64_t)rel : (int64_t)(7 - rel);
}

static int cal_week_of_year(int y, int yday0, int first_day, int min_days) {
  int64_t jan1 = days_from_civil(y, 1, 1);
  int64_t start = cal_period_week1_start(jan1, first_day, min_days);
  int days = is_leap_year(y) ? 366 : 365;
  int64_t next_jan1 = days_from_civil(y + 1, 1, 1);
  int64_t next_start = (next_jan1 - jan1) + cal_period_week1_start(next_jan1, first_day, min_days);
  if (yday0 >= next_start) return 1;
  if (yday0 < start) {
    int py = y - 1;
    int pdays = is_leap_year(py) ? 366 : 365;
    int pyday0 = pdays - 1 + (int)(yday0 - start);
    int64_t pstart = cal_period_week1_start(days_from_civil(py, 1, 1), first_day, min_days);
    return (int)(floor_div((int64_t)pyday0 - pstart, 7) + 1);
  }
  return (int)((yday0 - start) / 7 + 1);
}

static void cal_compute_fields(jc_cal *c) {
  if (c->fields_valid) return;
  if (!c->time_valid) {
    /* caller should have computed millis */
  }
  char *id = to_utf8(cal_zone_id(c));
  int y, mo, d, h, mi, s, ms, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  jc_tz_civil_from_millis(c->millis, id, &y, &mo, &d, &h, &mi, &s, &ms,
                          &wday, &yday, &isdst, &off, &dst);
  int era = 1;
  int year = y;
  if (y <= 0) { era = 0; year = 1 - y; }
  c->fields[F_ERA] = era;
  c->fields[F_YEAR] = year;
  c->fields[F_MONTH] = mo - 1;
  c->fields[F_DATE] = d;
  c->fields[F_DAY_OF_YEAR] = yday;
  c->fields[F_DAY_OF_WEEK] = wday + 1;
  c->fields[F_DAY_OF_WEEK_IN_MONTH] = (d - 1) / 7 + 1;
  c->fields[F_AM_PM] = h >= 12 ? 1 : 0;
  c->fields[F_HOUR] = h % 12;
  c->fields[F_HOUR_OF_DAY] = h;
  c->fields[F_MINUTE] = mi;
  c->fields[F_SECOND] = s;
  c->fields[F_MILLISECOND] = ms;
  c->fields[F_ZONE_OFFSET] = (off - dst) * 1000;
  c->fields[F_DST_OFFSET] = dst * 1000;

  /* Week fields. */
  int yday0 = yday - 1;
  c->fields[F_WEEK_OF_YEAR] = cal_week_of_year(y, yday0, c->first_day, c->min_days);
  int64_t weekm1 = cal_period_week1_start(days_from_civil(y, (unsigned)mo, 1), c->first_day, c->min_days);
  if (d - 1 < weekm1) c->fields[F_WEEK_OF_MONTH] = 0;
  else c->fields[F_WEEK_OF_MONTH] = (int)((d - 1 - weekm1) / 7 + 1);
  c->fields_valid = 1;
}

static void cal_compute_millis(jc_cal *c);

static void cal_ensure_fields(jc_cal *c) {
  if (!c->time_valid) cal_compute_millis(c);
  if (!c->fields_valid) cal_compute_fields(c);
}

static void cal_compute_millis(jc_cal *c) {
  if (c->time_valid) return;
  if (!c->lenient) {
    int y = c->fields[F_YEAR];
    int m = c->fields[F_MONTH];
    int d = c->fields[F_DATE];
    int bad = 0;
    if (c->fields[F_ERA] != 0 && c->fields[F_ERA] != 1) bad = 1;
    if (y < 1) bad = 1;
    if (m < 0 || m > 11) bad = 1;
    if (!bad && (d < 1 || d > month_length(y, m + 1))) bad = 1;
    if (c->fields[F_HOUR_OF_DAY] < 0 || c->fields[F_HOUR_OF_DAY] > 23) bad = 1;
    if (c->fields[F_MINUTE] < 0 || c->fields[F_MINUTE] > 59) bad = 1;
    if (c->fields[F_SECOND] < 0 || c->fields[F_SECOND] > 59) bad = 1;
    if (c->fields[F_MILLISECOND] < 0 || c->fields[F_MILLISECOND] > 999) bad = 1;
    if (bad) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "field out of range");
  }
  int era = c->fields[F_ERA];
  int year = c->fields[F_YEAR];
  if (year == 0) year = 1;
  if (era == 0) year = 1 - year;
  int month = c->fields[F_MONTH];
  int64_t total_months = (int64_t)year * 12 + month;
  int64_t ny = floor_div(total_months, 12);
  int nm = (int)(total_months - ny * 12) + 1;
  year = (int)ny;
  int day = c->fields[F_DATE];
  int64_t days = days_from_civil(year, (unsigned)nm, 1) + (day - 1);
  int hour = c->fields[F_HOUR_OF_DAY];
  int minute = c->fields[F_MINUTE];
  int second = c->fields[F_SECOND];
  int ms = c->fields[F_MILLISECOND];
  int64_t total_ms = (days * 86400 + (int64_t)hour * 3600 + (int64_t)minute * 60 + second) * 1000 + ms;
  int64_t local_ms = floor_mod(total_ms, 1000);
  int64_t local_secs = floor_div(total_ms, 1000);
  char *id = to_utf8(cal_zone_id(c));
  c->millis = jc_tz_from_local_seconds(local_secs, (int32_t)local_ms, id);
  c->time_valid = 1;
  c->fields_valid = 0;
}

void jc_calendar_setTimeInMillis(int64_t o, int64_t millis) {
  jc_cal *c = cal_of(o);
  cal_set_millis(c, millis);
}

int64_t jc_calendar_getTimeInMillis(int64_t o) {
  jc_cal *c = cal_of(o);
  if (!c->time_valid) cal_compute_millis(c);
  return c->millis;
}

void jc_calendar_setTime(int64_t o, int64_t date) {
  if (date == 0) jc_throw_null();
  jc_calendar_setTimeInMillis(o, jc_date_getTime(date));
}

int64_t jc_calendar_getTime(int64_t o) {
  jc_cal *c = cal_of(o);
  if (!c->time_valid) cal_compute_millis(c);
  int64_t d = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Date"));
  jc_date_init_long(d, c->millis);
  return d;
}

int32_t jc_calendar_get(int64_t o, int32_t field) {
  jc_cal *c = cal_of(o);
  if (field < 0 || field >= F_FIELD_COUNT) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "invalid field");
  }
  cal_ensure_fields(c);
  return c->fields[field];
}

static int field_is_direct(int f) {
  return f == F_YEAR || f == F_MONTH || f == F_DATE || f == F_DAY_OF_YEAR ||
         f == F_ERA || f == F_HOUR_OF_DAY || f == F_MINUTE || f == F_SECOND ||
         f == F_MILLISECOND;
}

void jc_calendar_set(int64_t o, int32_t field, int32_t value) {
  jc_cal *c = cal_of(o);
  if (field < 0 || field >= F_FIELD_COUNT) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "invalid field");
  }
  cal_ensure_fields(c);
  int old_hour = c->fields[F_HOUR_OF_DAY];
  switch (field) {
    case F_ERA:
      c->fields[F_ERA] = value;
      break;
    case F_YEAR:
      c->fields[F_YEAR] = value;
      break;
    case F_MONTH:
      c->fields[F_MONTH] = value;
      break;
    case F_DATE:
      c->fields[F_DATE] = value;
      break;
    case F_DAY_OF_YEAR: {
      int y;
      if (c->fields[F_ERA] == 0) y = 1 - c->fields[F_YEAR];
      else y = c->fields[F_YEAR];
      int64_t days = days_from_civil(y, 1, 1) + (value - 1);
      int yy, mm, dd;
      civil_from_days(days, &yy, &mm, &dd);
      c->fields[F_YEAR] = yy <= 0 ? 1 - yy : yy;
      c->fields[F_ERA] = yy <= 0 ? 0 : 1;
      c->fields[F_MONTH] = mm - 1;
      c->fields[F_DATE] = dd;
      break;
    }
    case F_HOUR_OF_DAY:
      c->fields[F_HOUR_OF_DAY] = value;
      c->fields[F_AM_PM] = value >= 12 ? 1 : 0;
      c->fields[F_HOUR] = ((value % 12) + 12) % 12;
      break;
    case F_HOUR: {
      int h = ((value % 12) + 12) % 12;
      c->fields[F_HOUR] = value;
      int h24 = (c->fields[F_AM_PM] == 1 ? 12 : 0) + h;
      c->fields[F_HOUR_OF_DAY] = h24;
      break;
    }
    case F_AM_PM: {
      c->fields[F_AM_PM] = value;
      int h12 = ((old_hour % 12) + 12) % 12;
      c->fields[F_HOUR_OF_DAY] = (value == 1 ? 12 : 0) + h12;
      c->fields[F_HOUR] = h12;
      break;
    }
    case F_MINUTE:
      c->fields[F_MINUTE] = value;
      break;
    case F_SECOND:
      c->fields[F_SECOND] = value;
      break;
    case F_MILLISECOND:
      c->fields[F_MILLISECOND] = value;
      break;
    default:
      c->fields[field] = value;
      break;
  }
  c->time_valid = 0;
  c->fields_valid = 1;
}

void jc_calendar_set6(int64_t o, int32_t y, int32_t m, int32_t d, int32_t h, int32_t mi, int32_t s) {
  jc_calendar_set(o, F_YEAR, y);
  jc_calendar_set(o, F_MONTH, m);
  jc_calendar_set(o, F_DATE, d);
  jc_calendar_set(o, F_HOUR_OF_DAY, h);
  jc_calendar_set(o, F_MINUTE, mi);
  jc_calendar_set(o, F_SECOND, s);
}

void jc_calendar_set5(int64_t o, int32_t y, int32_t m, int32_t d, int32_t h, int32_t mi) {
  jc_calendar_set(o, F_YEAR, y);
  jc_calendar_set(o, F_MONTH, m);
  jc_calendar_set(o, F_DATE, d);
  jc_calendar_set(o, F_HOUR_OF_DAY, h);
  jc_calendar_set(o, F_MINUTE, mi);
}

void jc_calendar_set3(int64_t o, int32_t y, int32_t m, int32_t d) {
  jc_calendar_set(o, F_YEAR, y);
  jc_calendar_set(o, F_MONTH, m);
  jc_calendar_set(o, F_DATE, d);
}

static void cal_add_fields(int64_t o, jc_cal *c, int32_t field, int32_t amount) {
  cal_ensure_fields(c);
  int year = c->fields[F_YEAR];
  if (c->fields[F_ERA] == 0) year = 1 - year;
  switch (field) {
    case F_YEAR: {
      int ny = year + amount;
      int m = c->fields[F_MONTH] + 1;
      if (m < 1) m = 1;
      if (m > 12) m = 12;
      int d = c->fields[F_DATE];
      int ml = month_length(ny, m);
      if (d > ml) d = ml;
      c->fields[F_ERA] = ny <= 0 ? 0 : 1;
      c->fields[F_YEAR] = ny <= 0 ? 1 - ny : ny;
      c->fields[F_MONTH] = m - 1;
      c->fields[F_DATE] = d;
      c->time_valid = 0;
      break;
    }
    case F_MONTH: {
      int64_t total = (int64_t)year * 12 + c->fields[F_MONTH] + amount;
      int64_t ny = floor_div(total, 12);
      int nm = (int)(total - ny * 12) + 1;
      int d = c->fields[F_DATE];
      int ml = month_length((int)ny, nm);
      if (d > ml) d = ml;
      c->fields[F_ERA] = ny <= 0 ? 0 : 1;
      c->fields[F_YEAR] = ny <= 0 ? (int)(1 - ny) : (int)ny;
      c->fields[F_MONTH] = nm - 1;
      c->fields[F_DATE] = d;
      c->time_valid = 0;
      break;
    }
    case F_DATE:
      c->fields[F_DATE] += amount;
      c->time_valid = 0;
      break;
    case F_DAY_OF_YEAR: {
      int64_t days = days_from_civil(year, 1, 1) + (c->fields[F_DAY_OF_YEAR] - 1) + amount;
      int yy, mm, dd;
      civil_from_days(days, &yy, &mm, &dd);
      c->fields[F_ERA] = yy <= 0 ? 0 : 1;
      c->fields[F_YEAR] = yy <= 0 ? 1 - yy : yy;
      c->fields[F_MONTH] = mm - 1;
      c->fields[F_DATE] = dd;
      c->time_valid = 0;
      break;
    }
    case F_WEEK_OF_YEAR:
    case F_WEEK_OF_MONTH:
    case F_DAY_OF_WEEK_IN_MONTH:
      c->fields[F_DATE] += amount * 7;
      c->time_valid = 0;
      break;
    case F_DAY_OF_WEEK:
      c->fields[F_DATE] += amount;
      c->time_valid = 0;
      break;
    case F_HOUR_OF_DAY:
    case F_HOUR:
      if (!c->time_valid) cal_compute_millis(c);
      cal_set_millis(c, c->millis + (int64_t)amount * 3600000LL);
      break;
    case F_AM_PM:
      if (!c->time_valid) cal_compute_millis(c);
      cal_set_millis(c, c->millis + (int64_t)amount * 12 * 3600000LL);
      break;
    case F_MINUTE:
      if (!c->time_valid) cal_compute_millis(c);
      cal_set_millis(c, c->millis + (int64_t)amount * 60000LL);
      break;
    case F_SECOND:
      if (!c->time_valid) cal_compute_millis(c);
      cal_set_millis(c, c->millis + (int64_t)amount * 1000LL);
      break;
    case F_MILLISECOND:
      if (!c->time_valid) cal_compute_millis(c);
      cal_set_millis(c, c->millis + amount);
      break;
    default:
      c->fields[field] += amount;
      c->time_valid = 0;
      break;
  }
  (void)o;
}

void jc_calendar_add(int64_t o, int32_t field, int32_t amount) {
  cal_add_fields(o, cal_of(o), field, amount);
}

void jc_calendar_roll(int64_t o, int32_t field, int32_t amount) {
  jc_cal *c = cal_of(o);
  cal_ensure_fields(c);
  int year = c->fields[F_YEAR];
  if (c->fields[F_ERA] == 0) year = 1 - year;
  switch (field) {
    case F_MONTH: {
      int m = (int)floor_mod(c->fields[F_MONTH] + amount, 12);
      int d = c->fields[F_DATE];
      int ml = month_length(year, m + 1);
      if (d > ml) d = ml;
      c->fields[F_MONTH] = m;
      c->fields[F_DATE] = d;
      c->time_valid = 0;
      break;
    }
    case F_DATE: {
      int ml = month_length(year, c->fields[F_MONTH] + 1);
      c->fields[F_DATE] = (int)floor_mod(c->fields[F_DATE] - 1 + amount, ml) + 1;
      c->time_valid = 0;
      break;
    }
    case F_DAY_OF_YEAR: {
      int yl = is_leap_year(year) ? 366 : 365;
      int yd = (int)floor_mod(c->fields[F_DAY_OF_YEAR] - 1 + amount, yl) + 1;
      jc_calendar_set(o, F_DAY_OF_YEAR, yd);
      break;
    }
    case F_HOUR_OF_DAY:
      c->fields[F_HOUR_OF_DAY] = (int)floor_mod(c->fields[F_HOUR_OF_DAY] + amount, 24);
      c->fields[F_AM_PM] = c->fields[F_HOUR_OF_DAY] >= 12 ? 1 : 0;
      c->fields[F_HOUR] = c->fields[F_HOUR_OF_DAY] % 12;
      c->time_valid = 0;
      break;
    case F_HOUR: {
      int h12 = (int)floor_mod(c->fields[F_HOUR] + amount, 12);
      c->fields[F_HOUR_OF_DAY] = (c->fields[F_AM_PM] == 1 ? 12 : 0) + h12;
      c->fields[F_HOUR] = h12;
      c->time_valid = 0;
      break;
    }
    case F_MINUTE:
      c->fields[F_MINUTE] = (int)floor_mod(c->fields[F_MINUTE] + amount, 60);
      c->time_valid = 0;
      break;
    case F_SECOND:
      c->fields[F_SECOND] = (int)floor_mod(c->fields[F_SECOND] + amount, 60);
      c->time_valid = 0;
      break;
    case F_MILLISECOND:
      c->fields[F_MILLISECOND] = (int)floor_mod(c->fields[F_MILLISECOND] + amount, 1000);
      c->time_valid = 0;
      break;
    case F_DAY_OF_WEEK: {
      int d = c->fields[F_DATE];
      int wd = c->fields[F_DAY_OF_WEEK];
      int delta = (int)floor_mod(wd - 1 + amount, 7) - (wd - 1);
      int ml = month_length(year, c->fields[F_MONTH] + 1);
      int nd = d + delta;
      while (nd < 1) nd += ml;
      while (nd > ml) nd -= ml;
      c->fields[F_DATE] = nd;
      c->time_valid = 0;
      break;
    }
    case F_AM_PM: {
      int ap = (int)floor_mod(c->fields[F_AM_PM] + amount, 2);
      c->fields[F_AM_PM] = ap;
      c->fields[F_HOUR_OF_DAY] = (ap ? 12 : 0) + (c->fields[F_HOUR_OF_DAY] % 12);
      c->time_valid = 0;
      break;
    }
    default:
      c->fields[field] += amount;
      c->time_valid = 0;
      break;
  }
  if (!c->time_valid) cal_compute_millis(c);
}

int32_t jc_calendar_getActualMaximum(int64_t o, int32_t field) {
  jc_cal *c = cal_of(o);
  cal_ensure_fields(c);
  int year = c->fields[F_YEAR];
  if (c->fields[F_ERA] == 0) year = 1 - year;
  switch (field) {
    case F_YEAR: return 292278994;
    case F_MONTH: return 11;
    case F_WEEK_OF_YEAR: {
      int days = is_leap_year(year) ? 366 : 365;
      int best = 1;
      for (int i = 0; i < days; i++) {
        int w = cal_week_of_year(year, i, c->first_day, c->min_days);
        if (w > best) best = w;
      }
      return best;
    }
    case F_WEEK_OF_MONTH: {
      int m = c->fields[F_MONTH] + 1;
      int md = month_length(year, m);
      int64_t week1 = cal_period_week1_start(days_from_civil(year, (unsigned)m, 1), c->first_day, c->min_days);
      int rem = md - (int)week1;
      return rem <= 0 ? 1 : (rem - 1) / 7 + 1;
    }
    case F_DATE: return month_length(year, c->fields[F_MONTH] + 1);
    case F_DAY_OF_YEAR: return is_leap_year(year) ? 366 : 365;
    case F_DAY_OF_WEEK: return 7;
    case F_DAY_OF_WEEK_IN_MONTH:
      return (month_length(year, c->fields[F_MONTH] + 1) - 1) / 7 + 1;
    case F_AM_PM: return 1;
    case F_HOUR: return 11;
    case F_HOUR_OF_DAY: return 23;
    case F_MINUTE: return 59;
    case F_SECOND: return 59;
    case F_MILLISECOND: return 999;
    case F_ERA: return 1;
    case F_ZONE_OFFSET: return jc_timezone_getRawOffset(c->zone);
    case F_DST_OFFSET: return jc_timezone_getDSTSavings(c->zone);
    default: return 0;
  }
}

int32_t jc_calendar_getActualMinimum(int64_t o, int32_t field) {
  (void)o;
  switch (field) {
    case F_YEAR: return 1;
    case F_ERA: case F_MONTH: case F_WEEK_OF_MONTH: return 0;
    case F_WEEK_OF_YEAR: case F_DATE: case F_DAY_OF_YEAR: case F_DAY_OF_WEEK:
    case F_DAY_OF_WEEK_IN_MONTH: return 1;
    case F_ZONE_OFFSET: return -46800000;
    default: return 0;
  }
}

int32_t jc_calendar_getMinimum(int64_t o, int32_t field) {
  return jc_calendar_getActualMinimum(o, field);
}

int32_t jc_calendar_getMaximum(int64_t o, int32_t field) {
  if (field == F_DATE) return 31;
  if (field == F_ZONE_OFFSET) return 12 * 3600000;
  if (field == F_DST_OFFSET) return 3600000;
  return jc_calendar_getActualMaximum(o, field);
}

int32_t jc_calendar_getGreatestMinimum(int64_t o, int32_t field) {
  return jc_calendar_getMinimum(o, field);
}

int32_t jc_calendar_getLeastMaximum(int64_t o, int32_t field) {
  switch (field) {
    case F_YEAR: return 292269054;
    case F_WEEK_OF_YEAR: return 52;
    case F_WEEK_OF_MONTH: return 4;
    case F_DATE: return 28;
    case F_DAY_OF_YEAR: return 365;
    case F_DAY_OF_WEEK_IN_MONTH: return 4;
    case F_HOUR_OF_DAY: return 23;
    case F_MINUTE: return 59;
    case F_SECOND: return 59;
    case F_MILLISECOND: return 999;
    default: return jc_calendar_getMaximum(o, field);
  }
}

void jc_calendar_clear(int64_t o) {
  jc_cal *c = cal_of(o);
  for (int i = 0; i < F_FIELD_COUNT; i++) c->fields[i] = 0;
  c->fields[F_ERA] = 1;
  c->fields[F_YEAR] = 1970;
  c->fields[F_MONTH] = 0;
  c->fields[F_DATE] = 1;
  c->time_valid = 0;
  c->fields_valid = 1;
}

void jc_calendar_clear_field(int64_t o, int32_t field) {
  jc_cal *c = cal_of(o);
  if (field >= 0 && field < F_FIELD_COUNT) {
    c->fields[field] = 0;
    c->fields_valid = 1;
    c->time_valid = 0;
  }
}

void jc_calendar_setLenient(int64_t o, int32_t v) { cal_of(o)->lenient = v ? 1 : 0; }
int32_t jc_calendar_isLenient(int64_t o) { return cal_of(o)->lenient; }
void jc_calendar_setFirstDayOfWeek(int64_t o, int32_t v) {
  jc_cal *c = cal_of(o);
  if (v < 1 || v > 7) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "first day");
  c->first_day = v;
  c->fields_valid = 0;
}
int32_t jc_calendar_getFirstDayOfWeek(int64_t o) { return cal_of(o)->first_day; }
void jc_calendar_setMinimalDaysInFirstWeek(int64_t o, int32_t v) {
  if (v < 1 || v > 7) jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "min days");
  jc_cal *c = cal_of(o);
  c->min_days = v;
  c->fields_valid = 0;
}
int32_t jc_calendar_getMinimalDaysInFirstWeek(int64_t o) { return cal_of(o)->min_days; }

void jc_calendar_setTimeZone(int64_t o, int64_t zone) {
  if (zone == 0) jc_throw_null();
  jc_cal *c = cal_of(o);
  c->zone = zone;
  if (c->time_valid) c->fields_valid = 0;
  else c->time_valid = 0;
}

int64_t jc_calendar_getTimeZone(int64_t o) { return cal_of(o)->zone; }
int64_t jc_calendar_getLocale(int64_t o) { return cal_of(o)->locale; }

int32_t jc_calendar_isLeapYear(int32_t year) { return is_leap_year(year); }
int32_t jc_calendar_isLeapYear_inst(int64_t o, int32_t year) { (void)o; return is_leap_year(year); }

int64_t jc_calendar_clone(int64_t o) {
  jc_cal *src = cal_of(o);
  int64_t n = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/GregorianCalendar"));
  jc_cal *dst = (jc_cal *)GC_MALLOC(sizeof(jc_cal));
  *dst = *src;
  *(jc_cal **)((char *)(intptr_t)n + 8) = dst;
  return n;
}

int32_t jc_calendar_compareTo(int64_t a, int64_t b) {
  int64_t x = jc_calendar_getTimeInMillis(a);
  int64_t y = jc_calendar_getTimeInMillis(b);
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_calendar_before(int64_t a, int64_t b) { return jc_calendar_compareTo(a, b) < 0; }
int32_t jc_calendar_after(int64_t a, int64_t b) { return jc_calendar_compareTo(a, b) > 0; }
int32_t jc_calendar_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  if (jc_calendar_getTimeInMillis(a) != jc_calendar_getTimeInMillis(b)) return 0;
  if (jc_calendar_getFirstDayOfWeek(a) != jc_calendar_getFirstDayOfWeek(b)) return 0;
  if (jc_calendar_getMinimalDaysInFirstWeek(a) != jc_calendar_getMinimalDaysInFirstWeek(b)) return 0;
  if (!jc_timezone_hasSameRules(jc_calendar_getTimeZone(a), jc_calendar_getTimeZone(b))) return 0;
  return jc_calendar_isLenient(a) == jc_calendar_isLenient(b);
}

int64_t jc_calendar_getDisplayName(int64_t o, int32_t field, int32_t style, int64_t locale) {
  jc_cal *c = cal_of(o);
  if (locale == 0) locale = c->locale;
  cal_ensure_fields(c);
  if (field == F_MONTH) return jc_cldr_month_name(locale, c->fields[F_MONTH], style);
  if (field == F_DAY_OF_WEEK) return jc_cldr_weekday_name(locale, c->fields[F_DAY_OF_WEEK] - 1, style);
  if (field == F_AM_PM) return jc_cldr_ampm(locale, c->fields[F_AM_PM]);
  if (field == F_ERA) return jc_cldr_era(locale, c->fields[F_ERA]);
  return str_cstr("");
}

int64_t jc_calendar_getDisplayNames(int64_t o, int32_t field, int32_t style, int64_t locale) {
  jc_cal *c = cal_of(o);
  if (locale == 0) locale = c->locale;
  int64_t map = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(map);
  jc_class *ik = jc_class_for_name("java/lang/Integer");
  int wantLong = style == 0 || style == 2;
  int wantShort = style == 0 || style == 1;
  if (field == F_MONTH) {
    for (int32_t i = 0; i < 12; i++) {
      if (wantLong) jc_map_put(map, jc_cldr_month_name(locale, i, 2), jc_box(ik, i));
      if (wantShort) jc_map_put(map, jc_cldr_month_name(locale, i, 1), jc_box(ik, i));
    }
  } else if (field == F_DAY_OF_WEEK) {
    for (int32_t i = 0; i < 7; i++) {
      int32_t value = i + 1;
      if (wantLong) jc_map_put(map, jc_cldr_weekday_name(locale, i, 2), jc_box(ik, value));
      if (wantShort) jc_map_put(map, jc_cldr_weekday_name(locale, i, 1), jc_box(ik, value));
    }
  } else if (field == F_AM_PM) {
    for (int32_t i = 0; i < 2; i++) {
      jc_map_put(map, jc_cldr_ampm(locale, i), jc_box(ik, i));
    }
  } else if (field == F_ERA) {
    for (int32_t i = 0; i < 2; i++) {
      jc_map_put(map, jc_cldr_era(locale, i), jc_box(ik, i));
    }
  }
  return map;
}

int64_t jc_calendar_toString(int64_t o) {
  jc_cal *c = cal_of(o);
  if (!c->time_valid) cal_compute_millis(c);
  char buf[256];
  snprintf(buf, sizeof buf, "java.util.GregorianCalendar[time=%lld]", (long long)c->millis);
  return str_cstr(buf);
}
