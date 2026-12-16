/* java.util.logging: levels, records, logger hierarchy, handlers, formatters
   and LogManager configuration properties. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <sys/time.h>
#include <unistd.h>
#else
#include <direct.h>
#include <process.h>
#include <windows.h>
#define getpid _getpid
#endif

/* ---------------------------------------------------------------- helpers */

static int64_t str_new(const char *b, int32_t n) { return jc_string_from_utf8(b, n); }
static int64_t str_cstr(const char *b) { return str_new(b, (int32_t)strlen(b)); }

static int ci_eq(const char *a, const char *b) {
  if (!a || !b) return 0;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++; b++;
  }
  return *a == 0 && *b == 0;
}

static char *dup_c(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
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

static void throw_exc(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t floor_div64(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a ^ b) < 0)) q--;
  return q;
}

static void now_sec_nano(int64_t *sec, int32_t *nano) {
#ifdef _WIN32
  int64_t ms = (int64_t)time(NULL) * 1000;
  *sec = floor_div64(ms, 1000);
  *nano = (int32_t)((ms - *sec * 1000) * 1000000LL);
#else
  struct timespec ts;
#ifdef CLOCK_REALTIME
  clock_gettime(CLOCK_REALTIME, &ts);
#else
  struct timeval tv;
  gettimeofday(&tv, NULL);
  ts.tv_sec = tv.tv_sec;
  ts.tv_nsec = tv.tv_usec * 1000;
#endif
  *sec = (int64_t)ts.tv_sec;
  *nano = (int32_t)ts.tv_nsec;
#endif
}

static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int class_extends(jc_class *k, const char *name) {
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

/* Growable byte buffer. All storage is GC allocation, no explicit free. */
typedef struct logbuf {
  char *p;
  size_t len, cap;
} logbuf;

static void lb_reserve(logbuf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t cap = b->cap ? b->cap : 128;
  while (cap < b->len + extra + 1) cap *= 2;
  char *np = (char *)GC_MALLOC(cap);
  if (b->p && b->len) memcpy(np, b->p, b->len);
  b->p = np;
  b->cap = cap;
}

static void lb_put(logbuf *b, const char *s, size_t n) {
  if (n == 0) return;
  lb_reserve(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
}

static void lb_puts(logbuf *b, const char *s) {
  if (s == NULL) s = "null";
  lb_put(b, s, strlen(s));
}

static void lb_putc(logbuf *b, char c) { lb_put(b, &c, 1); }

static void lb_printf(logbuf *b, const char *fmt, ...) {
  char tmp[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if (n >= (int)sizeof tmp) n = (int)sizeof tmp - 1;
  lb_put(b, tmp, (size_t)n);
}

static char *lb_cstr(logbuf *b) {
  if (b->p == NULL) return dup_c("");
  return b->p;
}

static int64_t lb_string(logbuf *b) {
  if (b->p == NULL) return str_cstr("");
  return str_new(b->p, (int32_t)b->len);
}

/* ---------------------------------------------------------------- levels */

enum {
  LVL_OFF = 0,
  LVL_SEVERE = 1,
  LVL_WARNING = 2,
  LVL_INFO = 3,
  LVL_CONFIG = 4,
  LVL_FINE = 5,
  LVL_FINER = 6,
  LVL_FINEST = 7,
  LVL_ALL = 8,
  LVL_COUNT = 9
};

typedef struct jc_level_state {
  int64_t name;
  int64_t rb;
  int32_t value;
  int32_t _pad;
} jc_level_state;

static const char *std_level_names[LVL_COUNT] = {
    "OFF", "SEVERE", "WARNING", "INFO", "CONFIG", "FINE", "FINER", "FINEST", "ALL"};
static const int std_level_values[LVL_COUNT] = {
    2147483647, 1000, 900, 800, 700, 500, 400, 300, -2147483648};

static int64_t g_std_levels[LVL_COUNT];
static int g_levels_ready;
static pthread_mutex_t g_levels_mu = PTHREAD_MUTEX_INITIALIZER;
static int64_t *g_custom_levels;
static int32_t g_custom_level_count, g_custom_level_cap;

static jc_level_state *level_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_level_state *st = *(jc_level_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) throw_exc("java/lang/NullPointerException", "uninitialized Level");
  return st;
}

static void level_register_custom(int64_t obj) {
  if (g_custom_level_count == g_custom_level_cap) {
    int32_t cap = g_custom_level_cap ? g_custom_level_cap * 2 : 8;
    int64_t *grown = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (g_custom_level_count > 0)
      memcpy(grown, g_custom_levels, sizeof(int64_t) * (size_t)g_custom_level_count);
    g_custom_levels = grown;
    g_custom_level_cap = cap;
  }
  g_custom_levels[g_custom_level_count++] = obj;
}

static int64_t make_level(const char *name, int value, const char *rb, int register_it) {
  int64_t o = new_obj("java/util/logging/Level");
  jc_level_state *st = (jc_level_state *)GC_MALLOC(sizeof(jc_level_state));
  st->name = name ? str_cstr(name) : 0;
  st->rb = rb ? str_cstr(rb) : 0;
  st->value = value;
  *(jc_level_state **)((char *)(intptr_t)o + 8) = st;
  if (register_it) level_register_custom(o);
  return o;
}

static void ensure_levels(void) {
  if (g_levels_ready) return;
  pthread_mutex_lock(&g_levels_mu);
  if (!g_levels_ready) {
    for (int i = 0; i < LVL_COUNT; i++) {
      g_std_levels[i] = make_level(std_level_names[i], std_level_values[i],
                                   "sun.util.logging.resources.logging", 0);
    }
    g_levels_ready = 1;
  }
  pthread_mutex_unlock(&g_levels_mu);
}

static int32_t level_val(int64_t lvl) {
  if (lvl == 0) return std_level_values[LVL_INFO];
  return level_of(lvl)->value;
}

static int64_t level_name_str(int64_t lvl) {
  if (lvl == 0) return str_cstr("");
  jc_level_state *st = level_of(lvl);
  return st->name ? st->name : str_cstr("");
}

int64_t jc_level_const(int32_t idx) {
  ensure_levels();
  if (idx < 0 || idx >= LVL_COUNT) idx = LVL_INFO;
  return g_std_levels[idx];
}

void jc_level_init_rb(int64_t o, int64_t name, int32_t value, int64_t rb) {
  ensure_levels();
  if (o == 0) jc_throw_null();
  if (name == 0) { throw_exc("java/lang/NullPointerException", "name"); return; }
  jc_level_state *st = (jc_level_state *)GC_MALLOC(sizeof(jc_level_state));
  st->name = name;
  st->rb = rb;
  st->value = value;
  *(jc_level_state **)((char *)(intptr_t)o + 8) = st;
  level_register_custom(o);
}

void jc_level_init(int64_t o, int64_t name, int32_t value) {
  jc_level_init_rb(o, name, value, 0);
}

int64_t jc_level_getName(int64_t o) { return level_of(o)->name; }
int64_t jc_level_getResourceBundleName(int64_t o) { return level_of(o)->rb; }
int64_t jc_level_getLocalizedName(int64_t o) {
  jc_level_state *st = level_of(o);
  return st->name ? st->name : str_cstr("");
}
int64_t jc_level_toString(int64_t o) { return jc_level_getName(o); }
int32_t jc_level_intValue(int64_t o) { return level_of(o)->value; }
int32_t jc_level_hashCode(int64_t o) { return level_of(o)->value; }
int32_t jc_level_compareTo(int64_t a, int64_t b) {
  int32_t x = level_of(a)->value, y = level_of(b)->value;
  return x < y ? -1 : (x > y ? 1 : 0);
}
int32_t jc_level_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *ok = jc_class_of(o), *tk = jc_class_of(other);
  if (!class_extends(ok, "java/util/logging/Level") ||
      !class_extends(tk, "java/util/logging/Level")) return 0;
  jc_level_state *a = level_of(o), *b = level_of(other);
  if (a->value != b->value) return 0;
  if (a->name == b->name) return 1;
  if (a->name == 0 || b->name == 0) return 0;
  return jc_str_equals(a->name, b->name);
}

static int64_t find_level_by_name(const char *name) {
  for (int i = 0; i < LVL_COUNT; i++) {
    if (strcmp(std_level_names[i], name) == 0) return g_std_levels[i];
  }
  for (int32_t i = 0; i < g_custom_level_count; i++) {
    jc_level_state *st = level_of(g_custom_levels[i]);
    if (st->name && strcmp(to_utf8(st->name), name) == 0) return g_custom_levels[i];
  }
  return 0;
}

static int64_t find_level_by_value(int value) {
  for (int i = 0; i < LVL_COUNT; i++) {
    if (std_level_values[i] == value) return g_std_levels[i];
  }
  for (int32_t i = 0; i < g_custom_level_count; i++) {
    if (level_of(g_custom_levels[i])->value == value) return g_custom_levels[i];
  }
  return 0;
}

int64_t jc_level_parse(int64_t nameObj) {
  ensure_levels();
  if (nameObj == 0) { throw_exc("java/lang/NullPointerException", "name"); return 0; }
  char *name = to_utf8(nameObj);
  int64_t found = find_level_by_name(name);
  if (found != 0) return found;
  const char *p = name;
  if (*p == '+' || *p == '-') p++;
  int numeric = *p != '\0';
  for (const char *q = p; *q != '\0'; q++) {
    if (*q < '0' || *q > '9') { numeric = 0; break; }
  }
  if (numeric) {
    errno = 0;
    char *end = NULL;
    long v = strtol(name, &end, 10);
    if (errno == 0 && end != name && end != NULL && *end == '\0' &&
        v >= -2147483647L - 1 && v <= 2147483647L) {
      found = find_level_by_value((int)v);
      if (found != 0) return found;
      int64_t lv = make_level(name, (int)v, NULL, 1);
      return lv;
    }
  }
  char msg[256];
  snprintf(msg, sizeof msg, "Bad level \"%s\"", name);
  throw_exc("java/lang/IllegalArgumentException", msg);
  return 0;
}

/* ------------------------------------------------------------- LogRecord */

typedef struct jc_record_state {
  int64_t level;
  int64_t sequence;
  int64_t source_class;
  int64_t source_method;
  int64_t message;
  int64_t logger_name;
  int64_t rb_name;
  int64_t rb;
  int64_t params;
  int64_t thrown;
  int64_t thread_id;
  int64_t long_thread_id;
  int64_t sec;
  int32_t nano;
  int32_t _pad;
} jc_record_state;

static int64_t g_record_seq;

static jc_record_state *record_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_record_state *st = *(jc_record_state **)((char *)(intptr_t)o + 8);
  if (st == NULL) throw_exc("java/lang/NullPointerException", "uninitialized LogRecord");
  return st;
}

void jc_record_init(int64_t o, int64_t level, int64_t msg) {
  if (o == 0) jc_throw_null();
  if (level == 0) { throw_exc("java/lang/NullPointerException", "level"); return; }
  jc_record_state *st = (jc_record_state *)GC_MALLOC(sizeof(jc_record_state));
  st->level = level;
  st->message = msg;
  st->sequence = g_record_seq++;
  int64_t thr = jc_thread_current();
  int64_t tid = thr ? jc_thread_id(thr) : 1;
  st->long_thread_id = tid;
  st->thread_id = (int32_t)tid;
  now_sec_nano(&st->sec, &st->nano);
  *(jc_record_state **)((char *)(intptr_t)o + 8) = st;
}

int64_t jc_record_getLoggerName(int64_t o) { return record_of(o)->logger_name; }
void jc_record_setLoggerName(int64_t o, int64_t v) { record_of(o)->logger_name = v; }
int64_t jc_record_getResourceBundle(int64_t o) { return record_of(o)->rb; }
void jc_record_setResourceBundle(int64_t o, int64_t v) { record_of(o)->rb = v; }
int64_t jc_record_getResourceBundleName(int64_t o) { return record_of(o)->rb_name; }
void jc_record_setResourceBundleName(int64_t o, int64_t v) { record_of(o)->rb_name = v; }
int64_t jc_record_getLevel(int64_t o) { return record_of(o)->level; }
void jc_record_setLevel(int64_t o, int64_t v) {
  jc_record_state *st = record_of(o);
  if (v == 0) { throw_exc("java/lang/NullPointerException", "level"); return; }
  st->level = v;
}
int64_t jc_record_getSequenceNumber(int64_t o) { return record_of(o)->sequence; }
void jc_record_setSequenceNumber(int64_t o, int64_t v) { record_of(o)->sequence = v; }
int64_t jc_record_getSourceClassName(int64_t o) { return record_of(o)->source_class; }
void jc_record_setSourceClassName(int64_t o, int64_t v) { record_of(o)->source_class = v; }
int64_t jc_record_getSourceMethodName(int64_t o) { return record_of(o)->source_method; }
void jc_record_setSourceMethodName(int64_t o, int64_t v) { record_of(o)->source_method = v; }
int64_t jc_record_getMessage(int64_t o) { return record_of(o)->message; }
void jc_record_setMessage(int64_t o, int64_t v) { record_of(o)->message = v; }
int64_t jc_record_getParameters(int64_t o) { return record_of(o)->params; }
void jc_record_setParameters(int64_t o, int64_t v) { record_of(o)->params = v; }
int32_t jc_record_getThreadID(int64_t o) { return (int32_t)record_of(o)->thread_id; }
static int32_t short_thread_id(int64_t id) {
  if (id >= 0 && id <= 2147483647LL) return (int32_t)id;
  int32_t h = (int32_t)(id ^ ((uint64_t)id >> 32));
  return h < 0 ? h : -1 - h;
}
void jc_record_setThreadID(int64_t o, int32_t v) {
  jc_record_state *st = record_of(o);
  st->thread_id = (int32_t)v;
  st->long_thread_id = (int64_t)v;
}
int64_t jc_record_getLongThreadID(int64_t o) { return record_of(o)->long_thread_id; }
void jc_record_setLongThreadID(int64_t o, int64_t v) {
  jc_record_state *st = record_of(o);
  st->long_thread_id = v;
  st->thread_id = short_thread_id(v);
}
int64_t jc_record_getMillis(int64_t o) {
  jc_record_state *st = record_of(o);
  return st->sec * 1000 + st->nano / 1000000;
}
void jc_record_setMillis(int64_t o, int64_t ms) {
  jc_record_state *st = record_of(o);
  int64_t sec = floor_div64(ms, 1000);
  st->sec = sec;
  st->nano = (int32_t)((ms - sec * 1000) * 1000000LL);
}
int64_t jc_record_getInstant(int64_t o) {
  jc_record_state *st = record_of(o);
  return jc_instant_ofEpochSecondNano(st->sec, st->nano);
}
void jc_record_setInstant(int64_t o, int64_t inst) {
  jc_record_state *st = record_of(o);
  if (inst == 0) { throw_exc("java/lang/NullPointerException", "instant"); return; }
  st->sec = jc_instant_getEpochSecond(inst);
  st->nano = jc_instant_getNano(inst);
}
int64_t jc_record_getThrown(int64_t o) { return record_of(o)->thrown; }
void jc_record_setThrown(int64_t o, int64_t v) { record_of(o)->thrown = v; }

/* --------------------------------------------------------- format helpers */

static void append_escaped_xml(logbuf *b, const char *s) {
  if (s == NULL) return;
  for (const char *p = s; *p; p++) {
    switch (*p) {
      case '&': lb_puts(b, "&amp;"); break;
      case '<': lb_puts(b, "&lt;"); break;
      case '>': lb_puts(b, "&gt;"); break;
      default: lb_putc(b, *p); break;
    }
  }
}

static void append_escaped_xml_obj(logbuf *b, int64_t strObj) {
  if (strObj == 0) return;
  append_escaped_xml(b, to_utf8(strObj));
}

static const char *short_months[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char *long_months[12] = {"January", "February", "March", "April", "May", "June",
                                      "July", "August", "September", "October", "November", "December"};
static const char *short_days[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char *long_days[7] = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                   "Thursday", "Friday", "Saturday"};

static void format_date_conv(logbuf *b, int64_t millis, int32_t nano, char sub, int upper) {
  int y, mo, d, h, mi, sec, msPart, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  int64_t zone = jc_timezone_getDefault();
  char *zid = to_utf8(jc_timezone_getID(zone));
  jc_tz_civil_from_millis(millis, zid, &y, &mo, &d, &h, &mi, &sec, &msPart,
                          &wday, &yday, &isdst, &off, &dst);
  int hour12 = h % 12;
  if (hour12 == 0) hour12 = 12;
  switch (sub) {
    case 'b':
    case 'h': lb_puts(b, short_months[(mo - 1) % 12]); break;
    case 'B': lb_puts(b, long_months[(mo - 1) % 12]); break;
    case 'a': lb_puts(b, short_days[wday % 7]); break;
    case 'A': lb_puts(b, long_days[wday % 7]); break;
    case 'd': lb_printf(b, "%02d", d); break;
    case 'e': lb_printf(b, "%d", d); break;
    case 'm': lb_printf(b, "%02d", mo); break;
    case 'y': lb_printf(b, "%02d", (y % 100 + 100) % 100); break;
    case 'Y': lb_printf(b, "%04d", y); break;
    case 'H': lb_printf(b, "%02d", h); break;
    case 'k': lb_printf(b, "%d", h); break;
    case 'I': lb_printf(b, "%02d", hour12); break;
    case 'l': lb_printf(b, "%d", hour12); break;
    case 'M': lb_printf(b, "%02d", mi); break;
    case 'S': lb_printf(b, "%02d", sec); break;
    case 'L': lb_printf(b, "%03d", msPart); break;
    case 'N': {
      int64_t ns = (int64_t)(nano >= 0 ? nano : 0);
      if (ns == 0) ns = (int64_t)msPart * 1000000LL;
      lb_printf(b, "%09lld", (long long)ns);
      break;
    }
    case 'p': lb_puts(b, upper || isupper((unsigned char)sub) ? (h < 12 ? "AM" : "PM") : (h < 12 ? "am" : "pm")); break;
    case 'P': lb_puts(b, h < 12 ? "AM" : "PM"); break;
    case 'z': {
      int a = off < 0 ? -off : off;
      lb_printf(b, "%c%02d%02d", off < 0 ? '-' : '+', a / 3600, (a % 3600) / 60);
      break;
    }
    case 'Z': lb_puts(b, zid ? zid : "UTC"); break;
    case 's': lb_printf(b, "%lld", (long long)floor_div64(millis, 1000)); break;
    case 'Q': lb_printf(b, "%lld", (long long)millis); break;
    case 'F': lb_printf(b, "%04d-%02d-%02d", y, mo, d); break;
    case 'D': lb_printf(b, "%02d/%02d/%02d", mo, d, (y % 100 + 100) % 100); break;
    case 'T': lb_printf(b, "%02d:%02d:%02d", h, mi, sec); break;
    case 'R': lb_printf(b, "%02d:%02d", h, mi); break;
    case 'c':
      lb_printf(b, "%s %s %02d %02d:%02d:%02d ", short_days[wday % 7],
                short_months[(mo - 1) % 12], d, h, mi, sec);
      lb_puts(b, zid ? zid : "UTC");
      lb_printf(b, " %04d", y);
      break;
    default: lb_putc(b, '?'); break;
  }
}
static void format_iso_utc(logbuf *b, int64_t sec, int32_t nano) {
  int64_t millis = sec * 1000 + nano / 1000000;
  int y, mo, d, h, mi, s, msPart, wday, yday, isdst;
  int32_t off = 0, dst = 0;
  jc_tz_civil_from_millis(millis, "UTC", &y, &mo, &d, &h, &mi, &s, &msPart,
                          &wday, &yday, &isdst, &off, &dst);
  lb_printf(b, "%04d-%02d-%02dT%02d:%02d:%02d", y, mo, d, h, mi, s);
  if (nano != 0) {
    if (nano % 1000000 == 0) lb_printf(b, ".%03d", nano / 1000000);
    else if (nano % 1000 == 0) lb_printf(b, ".%06d", nano / 1000);
    else lb_printf(b, ".%09d", nano);
  }
  lb_putc(b, 'Z');
}

static void append_obj_string(logbuf *b, int64_t v) {
  if (v == 0) { lb_puts(b, "null"); return; }
  int64_t s = jc_obj_toString(v);
  lb_puts(b, to_utf8(s));
}

static void append_obj_raw(logbuf *b, int64_t v) {
  if (v == 0) { lb_puts(b, "null"); return; }
  lb_puts(b, to_utf8(v));
}

/* A small java.text.MessageFormat subset supporting {0}, {1,type} and
 * single-quote quoting. */
static int64_t message_format_apply(const char *pat, jc_array *params) {
  if (pat == NULL) return str_cstr("null");
  logbuf b;
  memset(&b, 0, sizeof b);
  lb_reserve(&b, 16);
  b.p[0] = '\0';
  int argc = params ? params->length : 0;
  int64_t *vals = params ? (int64_t *)(params->data) : NULL;
  for (size_t i = 0; pat[i] != '\0';) {
    char c = pat[i];
    if (c == '\'') {
      if (pat[i + 1] == '\'') { lb_putc(&b, '\''); i += 2; continue; }
      i++;
      while (pat[i] != '\0') {
        if (pat[i] == '\'') {
          if (pat[i + 1] == '\'') { lb_putc(&b, '\''); i += 2; continue; }
          i++;
          break;
        }
        lb_putc(&b, pat[i++]);
      }
      continue;
    }
    if (c != '{') { lb_putc(&b, c); i++; continue; }
    size_t start = i;
    size_t j = i + 1;
    while (pat[j] != '\0' && pat[j] != '}') j++;
    if (pat[j] == '\0') { lb_putc(&b, c); i++; continue; }
    char inside[256];
    size_t ilen = j - (i + 1);
    if (ilen >= sizeof inside) ilen = sizeof inside - 1;
    memcpy(inside, pat + i + 1, ilen);
    inside[ilen] = '\0';
    char *comma = strchr(inside, ',');
    char *type = NULL, *style = NULL;
    if (comma) {
      *comma = '\0';
      type = comma + 1;
      char *c2 = strchr(type, ',');
      if (c2) { *c2 = '\0'; style = c2 + 1; }
    }
    char *endp = NULL;
    long idx = strtol(inside, &endp, 10);
    (void)style;
    if (endp == inside || *endp != '\0' || idx < 0 || idx >= argc) {
      lb_put(&b, pat + start, j - start + 1);
      i = j + 1;
      continue;
    }
    int64_t v = vals[idx];
    if (type == NULL || type[0] == '\0') {
      append_obj_string(&b, v);
    } else if (strcmp(type, "number") == 0) {
      append_obj_string(&b, v);
    } else if (strcmp(type, "date") == 0 || strcmp(type, "time") == 0) {
      int64_t millis = 0;
      if (v != 0) {
        jc_class *vk = jc_class_of(v);
        if (vk && strcmp(vk->name, "java/util/Date") == 0) millis = *(int64_t *)((char *)(intptr_t)v + 8);
        else millis = jc_number_long(v);
      }
      format_date_conv(&b, millis, 0, strcmp(type, "date") == 0 ? 'c' : 'T', 0);
    } else {
      append_obj_string(&b, v);
    }
    i = j + 1;
  }
  return lb_string(&b);
}

static int64_t formatter_format_message_impl(int64_t rec) {
  if (rec == 0) jc_throw_null();
  jc_record_state *r = record_of(rec);
  int64_t msg = r->message;
  if (r->rb != 0 && msg != 0) {
    if (jc_rb_containsKey(r->rb, msg)) {
      int64_t v = jc_rb_getObject(r->rb, msg);
      if (v != 0) msg = v;
    }
  }
  if (msg == 0) return str_cstr("null");
  if (r->params == 0) return msg;
  char *pat = to_utf8(msg);
  return message_format_apply(pat, (jc_array *)(intptr_t)r->params);
}

static int64_t throwable_class_dotted(jc_class *k) {
  const char *name = k ? k->name : "java.lang.Throwable";
  logbuf b;
  memset(&b, 0, sizeof b);
  for (const char *p = name; *p; p++) lb_putc(&b, *p == '/' ? '.' : *p);
  return lb_string(&b);
}

static int64_t throwable_to_string(int64_t thr) {
  if (thr == 0) return str_cstr("");
  jc_throwable *t = (jc_throwable *)(intptr_t)thr;
  logbuf b;
  memset(&b, 0, sizeof b);
  lb_putc(&b, '\n');
  int64_t cls = throwable_class_dotted(t->klass);
  lb_puts(&b, to_utf8(cls));
  if (t->message != NULL) {
    lb_puts(&b, ": ");
    lb_puts(&b, to_utf8((int64_t)(intptr_t)t->message));
  }
  lb_putc(&b, '\n');
  jc_array *frames = (jc_array *)(intptr_t)t->stack_trace;
  if (frames != NULL) {
    for (int32_t i = 0; i < frames->length; i++) {
      int64_t e = *(int64_t *)(frames->data + (size_t)i * 8);
      lb_puts(&b, "\tat ");
      lb_puts(&b, to_utf8(jc_ste_toString(e)));
      lb_putc(&b, '\n');
    }
  }
  return lb_string(&b);
}

static int64_t source_desc_of(jc_record_state *r) {
  int64_t sc = r->source_class, sm = r->source_method;
  logbuf b;
  memset(&b, 0, sizeof b);
  if (sc != 0 && sm != 0) {
    lb_puts(&b, to_utf8(sc));
    lb_putc(&b, ' ');
    lb_puts(&b, to_utf8(sm));
    return lb_string(&b);
  }
  if (sc != 0) return sc;
  if (sm != 0) return sm;
  if (r->logger_name != 0) return r->logger_name;
  return 0;
}

static int64_t apply_simple_format(const char *pat, int64_t rec) {
  jc_record_state *r = record_of(rec);
  int64_t millis = r->sec * 1000 + r->nano / 1000000;
  int64_t source = source_desc_of(r);
  int64_t level = r->level;
  int64_t levelName = level ? level_name_str(level) : str_cstr("");
  int64_t msg = formatter_format_message_impl(rec);
  int64_t thrown = r->thrown ? throwable_to_string(r->thrown) : str_cstr("");
  logbuf b;
  memset(&b, 0, sizeof b);
  lb_reserve(&b, 64);
  b.p[0] = '\0';
  int next_idx = 1;
  const char *p = pat;
  while (*p) {
    if (*p != '%') { lb_putc(&b, *p++); continue; }
    p++;
    if (*p == '\0') break;
    if (*p == '%') { lb_putc(&b, '%'); p++; continue; }
    if (*p == 'n') { lb_putc(&b, '\n'); p++; continue; }
    int idx = -1;
    if (isdigit((unsigned char)*p)) {
      const char *q = p;
      while (isdigit((unsigned char)*q)) q++;
      if (*q == '$') {
        idx = atoi(p);
        p = q + 1;
      }
    }
    if (idx < 0) idx = next_idx++;
    int left = 0;
    while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0' || *p == ',') {
      if (*p == '-') left = 1;
      p++;
    }
    int width = 0;
    while (isdigit((unsigned char)*p)) { width = width * 10 + (*p - '0'); p++; }
    int prec = -1;
    if (*p == '.') {
      p++;
      prec = 0;
      while (isdigit((unsigned char)*p)) { prec = prec * 10 + (*p - '0'); p++; }
    }
    if (*p == '\0') break;
    char conv = *p++;
    logbuf val;
    memset(&val, 0, sizeof val);
    if (conv == 't' || conv == 'T') {
      if (*p == '\0') break;
      char sub = *p++;
      format_date_conv(&val, millis, r->nano, sub, conv == 'T');
    } else if (conv == 's' || conv == 'S') {
      int64_t v = 0;
      switch (idx) {
        case 1: v = 0; break;
        case 2: v = source; break;
        case 3: v = r->logger_name; break;
        case 4: v = levelName; break;
        case 5: v = msg; break;
        case 6: v = thrown; break;
        default: v = 0; break;
      }
      if (idx == 1) {
        /* %1$s is the Date argument; rare for log format strings. */
        int64_t d = new_obj("java/util/Date");
        if (d != 0) *(int64_t *)((char *)(intptr_t)d + 8) = millis;
        append_obj_string(&val, d);
      } else if (idx == 6) {
        append_obj_raw(&val, v);
      } else if (v == 0) {
        lb_puts(&val, "null");
      } else {
        append_obj_raw(&val, v);
      }
      if (conv == 'S' && val.p) {
        for (size_t i = 0; i < val.len; i++)
          val.p[i] = (char)toupper((unsigned char)val.p[i]);
      }
      if (prec >= 0 && val.len > (size_t)prec) val.len = (size_t)prec;
      if (val.p) val.p[val.len] = '\0';
    } else if (conv == 'b' || conv == 'B') {
      lb_puts(&val, "false");
    } else if (conv == 'c') {
      int64_t v = 0;
      if (idx >= 1 && idx <= 6) v = idx == 4 ? levelName : idx == 3 ? r->logger_name : 0;
      if (v == 0) lb_puts(&val, "");
      else lb_putc(&val, (char)(to_utf8(v)[0]));
    } else if (conv == 'd' || conv == 'i' || conv == 'x' || conv == 'X' || conv == 'o') {
      lb_puts(&val, "");
    } else {
      lb_putc(&val, conv);
    }
    const char *body = val.p ? val.p : "";
    size_t blen = val.p ? val.len : 0;
    if ((int)blen >= width) {
      lb_put(&b, body, blen);
    } else if (left) {
      lb_put(&b, body, blen);
      for (int i = (int)blen; i < width; i++) lb_putc(&b, ' ');
    } else {
      for (int i = (int)blen; i < width; i++) lb_putc(&b, ' ');
      lb_put(&b, body, blen);
    }
  }
  return lb_string(&b);
}

/* ------------------------------------------------------- handler states */

#define HK_BASE 0
#define HK_STREAM 1
#define HK_CONSOLE 2
#define HK_FILE 3
#define HK_SOCKET 4
#define HK_MEMORY 5

typedef struct jc_log_handler_state {
  int32_t kind;
  int32_t closed;
  int32_t done_header;
  int32_t _pad;
  int64_t level;
  int64_t filter;
  int64_t formatter;
  int64_t error_manager;
  int64_t encoding;
  int64_t stream;
  FILE *fp;
  FILE *lock_fp;
  char *lock_path;
  int64_t file_pattern;
  int64_t file_limit;
  int32_t file_count;
  int32_t file_append;
  int64_t file_size;
  int32_t file_unique;
  int32_t _pad2;
  int64_t sock;
  int64_t sock_out;
  int64_t target;
  int64_t push_level;
  int32_t mem_size;
  int32_t mem_start;
  int32_t mem_count;
  int32_t _pad3;
  int64_t *mem_buf;
} jc_log_handler_state;

static int64_t manager_props(void);

/* ----------------------------------------------------------- formatters */

void jc_formatter_init(int64_t o) { (void)o; }
void jc_simpleformatter_init(int64_t o) { (void)o; }
void jc_xmlformatter_init(int64_t o) { (void)o; }

int64_t jc_formatter_getHead(int64_t o, int64_t h) {
  (void)o; (void)h;
  return str_cstr("");
}
int64_t jc_formatter_getTail(int64_t o, int64_t h) {
  (void)o; (void)h;
  return str_cstr("");
}
int64_t jc_formatter_formatMessage(int64_t o, int64_t rec) {
  (void)o;
  return formatter_format_message_impl(rec);
}
int64_t jc_formatter_format_base(int64_t o, int64_t rec) {
  (void)o; (void)rec;
  return str_cstr("");
}

static const char *default_simple_format =
    "%1$tb %1$td, %1$tY %1$tl:%1$tM:%1$tS %1$Tp %2$s%n%4$s: %5$s%6$s%n";

int64_t jc_simpleformatter_format(int64_t o, int64_t rec) {
  (void)o;
  if (rec == 0) jc_throw_null();
  const char *pat = NULL;
  int64_t prop = jc_map_get(manager_props(), str_cstr("java.util.logging.SimpleFormatter.format"));
  if (prop != 0) pat = to_utf8(prop);
  if (pat == NULL || pat[0] == '\0') pat = default_simple_format;
  return apply_simple_format(pat, rec);
}

int64_t jc_xmlformatter_getHead(int64_t o, int64_t h) {
  (void)o;
  const char *enc = "UTF-8";
  if (h != 0) {
    jc_log_handler_state *hs = *(jc_log_handler_state **)((char *)(intptr_t)h + 8);
    if (hs != NULL && hs->encoding != 0) {
      const char *e = to_utf8(hs->encoding);
      if (e && e[0]) enc = e;
    }
  }
  logbuf b;
  memset(&b, 0, sizeof b);
  lb_printf(&b, "<?xml version=\"1.0\" encoding=\"%s\" standalone=\"no\"?>\n", enc);
  lb_puts(&b, "<!DOCTYPE log SYSTEM \"logger.dtd\">\n<log>\n");
  return lb_string(&b);
}

int64_t jc_xmlformatter_getTail(int64_t o, int64_t h) {
  (void)o; (void)h;
  return str_cstr("</log>\n");
}

int64_t jc_xmlformatter_format(int64_t o, int64_t rec) {
  (void)o;
  if (rec == 0) jc_throw_null();
  jc_record_state *r = record_of(rec);
  logbuf b;
  memset(&b, 0, sizeof b);
  lb_puts(&b, "<record>\n");
  lb_puts(&b, "  <date>");
  format_iso_utc(&b, r->sec, r->nano);
  lb_puts(&b, "</date>\n");
  int64_t millis = r->sec * 1000 + r->nano / 1000000;
  lb_printf(&b, "  <millis>%lld</millis>\n", (long long)millis);
  if (r->nano % 1000000 != 0)
    lb_printf(&b, "  <nanos>%d</nanos>\n", r->nano % 1000000);
  lb_printf(&b, "  <sequence>%lld</sequence>\n", (long long)r->sequence);
  if (r->logger_name != 0) {
    lb_puts(&b, "  <logger>");
    append_escaped_xml_obj(&b, r->logger_name);
    lb_puts(&b, "</logger>\n");
  }
  lb_puts(&b, "  <level>");
  if (r->level != 0) append_escaped_xml(&b, to_utf8(level_name_str(r->level)));
  lb_puts(&b, "</level>\n");
  if (r->source_class != 0) {
    lb_puts(&b, "  <class>");
    append_escaped_xml_obj(&b, r->source_class);
    lb_puts(&b, "</class>\n");
  }
  if (r->source_method != 0) {
    lb_puts(&b, "  <method>");
    append_escaped_xml_obj(&b, r->source_method);
    lb_puts(&b, "</method>\n");
  }
  int64_t tid = r->long_thread_id != 0 ? r->long_thread_id : (int64_t)r->thread_id;
  lb_printf(&b, "  <thread>%lld</thread>\n", (long long)tid);
  lb_puts(&b, "  <message>");
  int64_t msg = formatter_format_message_impl(rec);
  append_escaped_xml_obj(&b, msg);
  lb_puts(&b, "</message>\n");
  if (r->thrown != 0) {
    jc_throwable *t = (jc_throwable *)(intptr_t)r->thrown;
    logbuf em;
    memset(&em, 0, sizeof em);
    int64_t cls = throwable_class_dotted(t->klass);
    lb_puts(&em, to_utf8(cls));
    if (t->message != NULL) {
      lb_puts(&em, ": ");
      lb_puts(&em, to_utf8((int64_t)(intptr_t)t->message));
    }
    lb_puts(&b, "  <exception>\n    <message>");
    append_escaped_xml(&b, em.p ? em.p : "");
    lb_puts(&b, "</message>\n");
    jc_array *frames = (jc_array *)(intptr_t)t->stack_trace;
    if (frames != NULL) {
      for (int32_t i = 0; i < frames->length; i++) {
        int64_t e = *(int64_t *)(frames->data + (size_t)i * 8);
        lb_puts(&b, "    <frame>\n      <class>");
        append_escaped_xml_obj(&b, jc_ste_class(e));
        lb_puts(&b, "</class>\n      <method>");
        append_escaped_xml_obj(&b, jc_ste_method(e));
        lb_puts(&b, "</method>\n      <line>");
        lb_printf(&b, "%d", jc_ste_line(e));
        lb_puts(&b, "</line>\n    </frame>\n");
      }
    }
    lb_puts(&b, "  </exception>\n");
  }
  lb_puts(&b, "</record>\n");
  return lb_string(&b);
}

static jc_log_handler_state *handler_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(jc_log_handler_state **)((char *)(intptr_t)o + 8);
}

static jc_log_handler_state *handler_ensure(int64_t o, int32_t kind) {
  if (o == 0) jc_throw_null();
  jc_log_handler_state *h = handler_of(o);
  if (h == NULL) {
    h = (jc_log_handler_state *)GC_MALLOC(sizeof(jc_log_handler_state));
    *(jc_log_handler_state **)((char *)(intptr_t)o + 8) = h;
    h->kind = kind;
    h->level = jc_level_const(LVL_ALL);
    h->error_manager = new_obj("java/util/logging/ErrorManager");
  }
  return h;
}

typedef struct jc_error_state { int32_t reported; int32_t _pad; } jc_error_state;

static jc_error_state *error_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_error_state *e = *(jc_error_state **)((char *)(intptr_t)o + 8);
  if (e == NULL) {
    e = (jc_error_state *)GC_MALLOC(sizeof(jc_error_state));
    *(jc_error_state **)((char *)(intptr_t)o + 8) = e;
  }
  return e;
}

static int64_t new_error_manager(void) {
  int64_t o = new_obj("java/util/logging/ErrorManager");
  if (o != 0) {
    jc_error_state *e = (jc_error_state *)GC_MALLOC(sizeof(jc_error_state));
    *(jc_error_state **)((char *)(intptr_t)o + 8) = e;
  }
  return o;
}

static void handler_prepare(int64_t o, int32_t kind) {
  jc_log_handler_state *h = handler_ensure(o, kind);
  memset(h, 0, sizeof *h);
  h->kind = kind;
  h->level = jc_level_const(LVL_ALL);
  h->error_manager = new_error_manager();
}

/* --------------------------------------------------------- logger state */

typedef struct jc_logger_state {
  int64_t name;
  int64_t rb_name;
  int64_t rb;
  int64_t level;
  int64_t filter;
  int64_t parent;
  int64_t *handlers;
  int32_t handler_count;
  int32_t handler_cap;
  int32_t use_parent;
  int32_t anonymous;
} jc_logger_state;

typedef struct jc_log_manager_state {
  int64_t props;
  int64_t root;
  int64_t global_logger;
  int64_t mxbean;
  int64_t *loggers;
  int32_t count;
  int32_t cap;
} jc_log_manager_state;

static jc_log_manager_state *g_manager;
static int64_t g_manager_obj;
static int g_manager_ready;
static pthread_mutex_t g_manager_mu = PTHREAD_MUTEX_INITIALIZER;

static jc_logger_state *logger_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(jc_logger_state **)((char *)(intptr_t)o + 8);
}

static jc_log_manager_state *manager_ensure(void);

static int64_t new_logger_obj(const char *name, int64_t rb_name, int32_t anonymous) {
  int64_t o = new_obj("java/util/logging/Logger");
  jc_logger_state *st = (jc_logger_state *)GC_MALLOC(sizeof(jc_logger_state));
  st->name = name ? str_cstr(name) : 0;
  st->rb_name = rb_name;
  st->use_parent = 1;
  st->anonymous = anonymous;
  *(jc_logger_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

static void logger_add_handler_raw(jc_logger_state *st, int64_t h) {
  if (st->handler_count == st->handler_cap) {
    int32_t cap = st->handler_cap ? st->handler_cap * 2 : 4;
    int64_t *grown = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (st->handler_count > 0)
      memcpy(grown, st->handlers, sizeof(int64_t) * (size_t)st->handler_count);
    st->handlers = grown;
    st->handler_cap = cap;
  }
  st->handlers[st->handler_count++] = h;
}

static void logger_clear_handlers(jc_logger_state *st, int close_them);

static void manager_add_logger_raw(int64_t lg) {
  jc_log_manager_state *m = g_manager;
  if (m == NULL) return;
  if (m->count == m->cap) {
    int32_t cap = m->cap ? m->cap * 2 : 8;
    int64_t *grown = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (m->count > 0) memcpy(grown, m->loggers, sizeof(int64_t) * (size_t)m->count);
    m->loggers = grown;
    m->cap = cap;
  }
  m->loggers[m->count++] = lg;
}

/* -------------------------------------------------------- Property map */

static int64_t new_props_obj(void) {
  int64_t p = new_obj("java/util/Properties");
  if (p == 0) return 0;
  jc_map_init(p);
  return p;
}

static void props_put_cstr(int64_t props, const char *k, const char *v) {
  if (props == 0) return;
  jc_map_put(props, str_cstr(k), str_cstr(v));
}

static const char *props_get_cstr(int64_t props, const char *key) {
  if (props == 0) return NULL;
  int64_t v = jc_map_get(props, str_cstr(key));
  if (v == 0) return NULL;
  return to_utf8(v);
}

static int64_t load_default_props(void) {
  int64_t props = new_props_obj();
  static const char *kv[] = {
      ".level", "INFO",
      "handlers", "java.util.logging.ConsoleHandler",
      "java.util.logging.ConsoleHandler.level", "INFO",
      "java.util.logging.ConsoleHandler.formatter", "java.util.logging.SimpleFormatter",
      "java.util.logging.FileHandler.level", "ALL",
      "java.util.logging.FileHandler.formatter", "java.util.logging.XMLFormatter",
      "java.util.logging.FileHandler.limit", "50000",
      "java.util.logging.FileHandler.count", "1",
      "java.util.logging.FileHandler.pattern", "%h/java%u.log",
      "java.util.logging.FileHandler.append", "false",
      "java.util.logging.SocketHandler.level", "ALL",
      "java.util.logging.SocketHandler.formatter", "java.util.logging.XMLFormatter",
      "java.util.logging.SocketHandler.host", "",
      "java.util.logging.SocketHandler.port", "",
      "java.util.logging.MemoryHandler.level", "ALL",
      "java.util.logging.MemoryHandler.formatter", "java.util.logging.SimpleFormatter",
      "java.util.logging.MemoryHandler.size", "1000",
      "java.util.logging.MemoryHandler.pushLevel", "SEVERE",
      "java.util.logging.MemoryHandler.target", "",
  };
  for (size_t i = 0; i < sizeof(kv) / sizeof(kv[0]); i += 2)
    props_put_cstr(props, kv[i], kv[i + 1]);
  return props;
}

static int64_t manager_props(void) {
  if (g_manager == NULL) manager_ensure();
  return g_manager ? g_manager->props : 0;
}

/* Forward declarations for config and dispatch. */
static int64_t formatter_dispatch(int64_t fmto, int64_t rec);
static int64_t head_dispatch(int64_t fmto, int64_t han);
static int64_t tail_dispatch(int64_t fmto, int64_t han);
static int64_t format_message_dispatch(int64_t fmto, int64_t rec);
static void publish_dispatch(int64_t han, int64_t rec);
static void flush_dispatch(int64_t han);
static void close_dispatch(int64_t han);
static int32_t is_loggable_dispatch(int64_t han, int64_t rec);
static void configure_handler_from_props(int64_t h, const char *dotted_class);
static int64_t instantiate_handler(const char *dotted_class);
static int64_t instantiate_formatter(const char *dotted_class);
static int64_t instantiate_filter(const char *dotted_class);
static void apply_config_props(int64_t props, int32_t clear_loggers);
static void configure_logger_from_props(int64_t lg);
static int64_t handler_alloc_console(void);
static int64_t handler_alloc_file_default(void);
static int64_t handler_alloc_socket_default(void);
static int64_t handler_alloc_memory_default(void);
static int64_t handler_alloc_stream_default(void);
static int64_t new_formatter_simple(void);
static int64_t new_formatter_xml(void);

static void manager_add_logger_raw(int64_t lg);

static jc_log_manager_state *manager_ensure(void) {
  ensure_levels();
  if (g_manager_ready) return g_manager;
  pthread_mutex_lock(&g_manager_mu);
  if (!g_manager_ready) {
    g_manager_obj = new_obj("java/util/logging/LogManager");
    g_manager = (jc_log_manager_state *)GC_MALLOC(sizeof(jc_log_manager_state));
    *(jc_log_manager_state **)((char *)(intptr_t)g_manager_obj + 8) = g_manager;
    g_manager->props = load_default_props();
    g_manager->root = new_logger_obj("", 0, 0);
    jc_logger_state *rs = logger_of(g_manager->root);
    rs->level = jc_level_const(LVL_INFO);
    rs->use_parent = 1;
    manager_add_logger_raw(g_manager->root);
    g_manager->global_logger = new_logger_obj("global", 0, 0);
    jc_logger_state *gs = logger_of(g_manager->global_logger);
    gs->parent = g_manager->root;
    manager_add_logger_raw(g_manager->global_logger);
    int64_t h = handler_alloc_console();
    configure_handler_from_props(h, "java.util.logging.ConsoleHandler");
    logger_add_handler_raw(rs, h);
    g_manager_ready = 1;
  }
  pthread_mutex_unlock(&g_manager_mu);
  return g_manager;
}

/* ---------------------------------------------------------- level helpers */

static int64_t manager_find_logger(const char *name) {
  jc_log_manager_state *m = manager_ensure();
  for (int32_t i = 0; i < m->count; i++) {
    jc_logger_state *st = logger_of(m->loggers[i]);
    if (st->name == 0) continue;
    if (strcmp(to_utf8(st->name), name) == 0) return m->loggers[i];
  }
  return 0;
}

static int64_t manager_find_nearest_parent(const char *name) {
  if (name == NULL || name[0] == '\0') return g_manager ? g_manager->root : 0;
  size_t len = strlen(name);
  char buf[512];
  for (size_t i = len; i > 0; i--) {
    if (name[i - 1] != '.') continue;
    size_t n = i - 1;
    if (n >= sizeof buf) continue;
    memcpy(buf, name, n);
    buf[n] = '\0';
    int64_t p = manager_find_logger(buf);
    if (p != 0) return p;
  }
  return g_manager->root;
}

static void manager_reparent_children(int64_t new_lg, const char *new_name, int64_t old_parent) {
  jc_log_manager_state *m = manager_ensure();
  size_t n = strlen(new_name);
  if (n == 0) return;
  for (int32_t i = 0; i < m->count; i++) {
    int64_t o = m->loggers[i];
    if (o == new_lg) continue;
    jc_logger_state *st = logger_of(o);
    if (st->name == 0) continue;
    const char *ln = to_utf8(st->name);
    if (strncmp(ln, new_name, n) != 0 || ln[n] != '.') continue;
    if (st->parent == old_parent) st->parent = new_lg;
  }
}

/* ---------------------------------------------------------- properties code */

static int64_t manager_prop_str(const char *key) {
  int64_t props = manager_props();
  if (props == 0) return 0;
  return jc_map_get(props, str_cstr(key));
}

static const char *manager_prop_cstr(const char *key) {
  int64_t v = manager_prop_str(key);
  if (v == 0) return NULL;
  return to_utf8(v);
}

/* --------------------------------------------------------- class instantiate */

static char *dotted_to_internal(const char *dotted) {
  char *out = dup_c(dotted);
  for (char *p = out; *p; p++) if (*p == '.') *p = '/';
  return out;
}

static int64_t instantiate_custom(const char *dotted) {
  if (dotted == NULL || dotted[0] == '\0') return 0;
  char *internal = dotted_to_internal(dotted);
  jc_class *k = jc_class_for_name(internal);
  if (k == NULL) return 0;
  int64_t out = 0;
  if (jc_reflect_new_instance_noarg(k, &out)) return out;
  return 0;
}

static int64_t instantiate_formatter(const char *dotted) {
  if (dotted == NULL) return 0;
  if (strcmp(dotted, "java.util.logging.SimpleFormatter") == 0) return new_formatter_simple();
  if (strcmp(dotted, "java.util.logging.XMLFormatter") == 0) return new_formatter_xml();
  return instantiate_custom(dotted);
}

static int64_t instantiate_filter(const char *dotted) {
  if (dotted == NULL || dotted[0] == '\0') return 0;
  return instantiate_custom(dotted);
}

static int64_t instantiate_handler(const char *dotted) {
  if (dotted == NULL) return 0;
  if (strcmp(dotted, "java.util.logging.ConsoleHandler") == 0) return handler_alloc_console();
  if (strcmp(dotted, "java.util.logging.StreamHandler") == 0) return handler_alloc_stream_default();
  if (strcmp(dotted, "java.util.logging.FileHandler") == 0) return handler_alloc_file_default();
  if (strcmp(dotted, "java.util.logging.SocketHandler") == 0) return handler_alloc_socket_default();
  if (strcmp(dotted, "java.util.logging.MemoryHandler") == 0) return handler_alloc_memory_default();
  return instantiate_custom(dotted);
}

static void configure_handler_from_props(int64_t h, const char *dotted_class) {
  if (h == 0 || dotted_class == NULL) return;
  logbuf key;
  int64_t lvlStr = 0, fmtStr = 0, encStr = 0, filterStr = 0;
  char buf[512];
  snprintf(buf, sizeof buf, "%s.level", dotted_class);
  lvlStr = manager_prop_str(buf);
  snprintf(buf, sizeof buf, "%s.filter", dotted_class);
  filterStr = manager_prop_str(buf);
  snprintf(buf, sizeof buf, "%s.formatter", dotted_class);
  fmtStr = manager_prop_str(buf);
  snprintf(buf, sizeof buf, "%s.encoding", dotted_class);
  encStr = manager_prop_str(buf);
  (void)key;
  if (lvlStr != 0) {
    const char *s = to_utf8(lvlStr);
    if (s && s[0]) {
      int64_t lv = jc_level_parse(lvlStr);
      jc_handler_setLevel(h, lv);
    }
  }
  if (filterStr != 0) {
    const char *s = to_utf8(filterStr);
    if (s && s[0]) {
      int64_t f = instantiate_filter(s);
      if (f != 0) jc_handler_setFilter(h, f);
    }
  }
  if (fmtStr != 0) {
    const char *s = to_utf8(fmtStr);
    if (s && s[0]) {
      int64_t f = instantiate_formatter(s);
      if (f != 0) jc_handler_setFormatter(h, f);
    }
  }
  if (encStr != 0) {
    const char *s = to_utf8(encStr);
    if (s && s[0]) jc_handler_setEncoding(h, encStr);
  }
}

static void clear_logger_for_config(int64_t lg) {
  jc_logger_state *st = logger_of(lg);
  logger_clear_handlers(st, 1);
  st->filter = 0;
  st->level = 0;
  st->use_parent = 1;
  if (lg != (g_manager ? g_manager->root : 0) &&
      lg != (g_manager ? g_manager->global_logger : 0)) {
    st->rb = 0;
    st->rb_name = 0;
  }
}

static void add_handler_class_to_logger(int64_t lg, const char *dotted) {
  int64_t h = instantiate_handler(dotted);
  if (h == 0) return;
  configure_handler_from_props(h, dotted);
  logger_add_handler_raw(logger_of(lg), h);
}

static void parse_handler_list_into(int64_t lg, const char *list) {
  if (list == NULL) return;
  const char *p = list;
  while (*p) {
    while (*p == ' ' || *p == '\t' || *p == ',' || *p == ';') p++;
    if (!*p) break;
    char buf[512];
    size_t n = 0;
    while (*p && *p != ',' && *p != ' ' && *p != '\t' && *p != ';') {
      if (n + 1 < sizeof buf) buf[n++] = *p;
      p++;
    }
    buf[n] = '\0';
    if (n > 0) add_handler_class_to_logger(lg, buf);
  }
}

static void configure_logger_from_props(int64_t lg) {
  jc_logger_state *st = logger_of(lg);
  if (st->name == 0) return;
  const char *name = to_utf8(st->name);
  char key[512];
  if (name[0] == '\0') {
    int64_t lv = manager_prop_str(".level");
    if (lv != 0) st->level = jc_level_parse(lv);
    const char *fl = manager_prop_cstr(".filter");
    if (fl && fl[0]) {
      int64_t f = instantiate_filter(fl);
      if (f != 0) st->filter = f;
    }
    const char *hl = manager_prop_cstr("handlers");
    if (hl) parse_handler_list_into(lg, hl);
    return;
  }
  snprintf(key, sizeof key, "%s.level", name);
  int64_t lv = manager_prop_str(key);
  if (lv != 0) {
    const char *s = to_utf8(lv);
    if (s && s[0]) st->level = jc_level_parse(lv);
  }
  snprintf(key, sizeof key, "%s.filter", name);
  const char *fl = manager_prop_cstr(key);
  if (fl && fl[0]) {
    int64_t f = instantiate_filter(fl);
    if (f != 0) st->filter = f;
  }
  snprintf(key, sizeof key, "%s.useParentHandlers", name);
  const char *up = manager_prop_cstr(key);
  if (up && up[0]) st->use_parent = (!ci_eq(up, "false"));
  snprintf(key, sizeof key, "%s.handlers", name);
  const char *hl = manager_prop_cstr(key);
  if (hl) parse_handler_list_into(lg, hl);
}

static void apply_config_props(int64_t props, int32_t clear_loggers) {
  jc_log_manager_state *m = manager_ensure();
  m->props = props;
  if (clear_loggers) {
    for (int32_t i = 0; i < m->count; i++) clear_logger_for_config(m->loggers[i]);
  }
  int64_t root = m->root;
  jc_logger_state *rs = logger_of(root);
  rs->level = 0;
  rs->filter = 0;
  rs->use_parent = 1;
  int64_t rlv = manager_prop_str(".level");
  if (rlv != 0) {
    const char *s = to_utf8(rlv);
    if (s && s[0]) rs->level = jc_level_parse(rlv);
  }
  if (rs->level == 0) rs->level = jc_level_const(LVL_INFO);
  const char *rfl = manager_prop_cstr(".filter");
  if (rfl && rfl[0]) {
    int64_t f = instantiate_filter(rfl);
    if (f != 0) rs->filter = f;
  }
  const char *rhl = manager_prop_cstr("handlers");
  if (rhl) parse_handler_list_into(root, rhl);
  for (int32_t i = 0; i < m->count; i++) {
    int64_t lg = m->loggers[i];
    if (lg == root) continue;
    configure_logger_from_props(lg);
  }
}

/* --------------------------------------------------------- handler basics */

static jc_log_handler_state *handler_state_or_null(int64_t o) {
  if (o == 0) return NULL;
  return *(jc_log_handler_state **)((char *)(intptr_t)o + 8);
}

void jc_handler_init(int64_t o) { handler_prepare(o, HK_BASE); }

void jc_handler_setFormatter(int64_t o, int64_t f) {
  if (f == 0) { throw_exc("java/lang/NullPointerException", "formatter"); return; }
  handler_ensure(o, HK_BASE)->formatter = f;
}
int64_t jc_handler_getFormatter(int64_t o) { return handler_ensure(o, HK_BASE)->formatter; }
void jc_handler_setEncoding(int64_t o, int64_t enc) {
  jc_log_handler_state *h = handler_ensure(o, HK_BASE);
  if (enc == 0) { h->encoding = 0; return; }
  jc_charset_forName_io(enc);
  h->encoding = enc;
}
int64_t jc_handler_getEncoding(int64_t o) { return handler_ensure(o, HK_BASE)->encoding; }
void jc_handler_setFilter(int64_t o, int64_t f) { handler_ensure(o, HK_BASE)->filter = f; }
int64_t jc_handler_getFilter(int64_t o) { return handler_ensure(o, HK_BASE)->filter; }
void jc_handler_setErrorManager(int64_t o, int64_t em) {
  if (em == 0) { throw_exc("java/lang/NullPointerException", "errorManager"); return; }
  handler_ensure(o, HK_BASE)->error_manager = em;
}
int64_t jc_handler_getErrorManager(int64_t o) { return handler_ensure(o, HK_BASE)->error_manager; }
void jc_handler_setLevel(int64_t o, int64_t lvl) {
  if (lvl == 0) { throw_exc("java/lang/NullPointerException", "level"); return; }
  handler_ensure(o, HK_BASE)->level = lvl;
}
int64_t jc_handler_getLevel(int64_t o) { return handler_ensure(o, HK_BASE)->level; }

int32_t jc_handler_isLoggable(int64_t o, int64_t rec) {
  if (rec == 0) return 0;
  jc_log_handler_state *h = handler_ensure(o, HK_BASE);
  int64_t lvl = jc_record_getLevel(rec);
  if (lvl == 0) return 0;
  int64_t hl = h->level ? h->level : jc_level_const(LVL_ALL);
  if (level_val(lvl) < level_val(hl)) return 0;
  if (h->filter != 0) {
    jc_class *iface = jc_class_for_name("java/util/logging/Filter");
    void *fn = jc_itab_lookup_opt(jc_class_of(h->filter), iface, "isLoggable",
                                  "(Ljava/util/logging/LogRecord;)Z");
    if (fn == NULL) fn = jc_reflect_method_fn(jc_class_of(h->filter), "isLoggable",
                                              "(Ljava/util/logging/LogRecord;)Z");
    if (fn != NULL) {
      int64_t r = ((int64_t (*)(int64_t, int64_t))fn)(h->filter, rec);
      if (r == 0) return 0;
    }
  }
  return 1;
}

void jc_handler_reportError(int64_t o, int64_t msg, int64_t ex, int32_t code) {
  int64_t em = handler_ensure(o, HK_BASE)->error_manager;
  if (em != 0) jc_errormanager_error(em, msg, ex, code);
}

void jc_handler_publish_base(int64_t o, int64_t rec) { (void)o; (void)rec; }
void jc_handler_flush_base(int64_t o) { (void)o; }
void jc_handler_close_base(int64_t o) { (void)o; }

void jc_errormanager_init(int64_t o) {
  jc_error_state *e = (jc_error_state *)GC_MALLOC(sizeof(jc_error_state));
  *(jc_error_state **)((char *)(intptr_t)o + 8) = e;
}

void jc_errormanager_error(int64_t o, int64_t msg, int64_t ex, int32_t code) {
  jc_error_state *e = error_of(o);
  if (e->reported) return;
  e->reported = 1;
  const char *m = msg ? to_utf8(msg) : NULL;
  fprintf(stderr, "%s\n", m ? m : "java.util.logging error");
  if (ex != 0) {
    int64_t s = throwable_to_string(ex);
    fputs(to_utf8(s), stderr);
  }
  (void)code;
}

void jc_loggingpermission_init(int64_t o, int64_t name, int64_t actions) {
  if (o == 0) jc_throw_null();
  if (name == 0) { throw_exc("java/lang/NullPointerException", "name"); return; }
  if (actions != 0 && jc_str_length(actions) != 0) {
    throw_exc("java/lang/IllegalArgumentException", "actions can only be null or empty");
    return;
  }
  const char *n = to_utf8(name);
  if (n == NULL || strcmp(n, "control") != 0) {
    char msg[128];
    snprintf(msg, sizeof msg, "name: %s", n ? n : "null");
    throw_exc("java/lang/IllegalArgumentException", msg);
    return;
  }
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
}
int64_t jc_permission_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_permission_getActions(int64_t o) {
  if (o == 0) jc_throw_null();
  return str_cstr("");
}
int32_t jc_permission_implies(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  int64_t a = jc_permission_getName(o), b = jc_permission_getName(other);
  int32_t eq = jc_str_equals(a, b);
  if (eq) return 1;
  const char *an = to_utf8(a), *bn = to_utf8(b);
  size_t al = strlen(an), bl = strlen(bn);
  if (al > bl && an[al - bl - 1] == '.' && strcmp(an + (al - bl), bn) == 0) return 1;
  return 0;
}
int32_t jc_permission_hashCode(int64_t o) {
  return jc_str_hashCode(jc_permission_getName(o));
}

/* --------------------------------------------------------- stream handler */

static int32_t filter_accept(int64_t filter, int64_t rec) {
  if (filter == 0) return 1;
  jc_class *iface = jc_class_for_name("java/util/logging/Filter");
  void *fn = jc_itab_lookup_opt(jc_class_of(filter), iface, "isLoggable",
                                "(Ljava/util/logging/LogRecord;)Z");
  if (fn == NULL)
    fn = jc_reflect_method_fn(jc_class_of(filter), "isLoggable",
                              "(Ljava/util/logging/LogRecord;)Z");
  if (fn == NULL) return 1;
  return ((int64_t (*)(int64_t, int64_t))fn)(filter, rec) != 0;
}

static void handler_write_bytes(jc_log_handler_state *h, const uint8_t *p, int32_t n) {
  if (h == NULL || n <= 0) return;
  if (h->kind == HK_FILE) {
    if (h->fp != NULL) {
      fwrite(p, 1, (size_t)n, h->fp);
      h->file_size += n;
    }
    return;
  }
  int64_t out = h->kind == HK_SOCKET ? h->sock_out : h->stream;
  if (out != 0) jc_out_write_bytes_any(out, p, n);
}

static void handler_write_string(jc_log_handler_state *h, int64_t strObj) {
  if (h == NULL || strObj == 0) return;
  if (h->encoding != 0) {
    int64_t bytes = jc_str_getbytes_charset(strObj, h->encoding);
    if (bytes != 0) {
      jc_array *a = (jc_array *)(intptr_t)bytes;
      handler_write_bytes(h, (const uint8_t *)a->data, a->length);
    }
    return;
  }
  const char *s = to_utf8(strObj);
  if (s != NULL) handler_write_bytes(h, (const uint8_t *)s, (int32_t)strlen(s));
}

static void handler_flush_output(jc_log_handler_state *h) {
  if (h == NULL) return;
  if (h->kind == HK_FILE) {
    if (h->fp != NULL) fflush(h->fp);
    return;
  }
  int64_t out = h->kind == HK_SOCKET ? h->sock_out : h->stream;
  if (out != 0) jc_os_flush(out);
}

static void stream_publish_builtin(int64_t o, int64_t rec) {
  jc_log_handler_state *h = handler_ensure(o, HK_STREAM);
  if (h->closed) return;
  if (!jc_handler_isLoggable(o, rec)) return;
  if (!h->done_header) {
    int64_t head = head_dispatch(h->formatter, o);
    if (head != 0 && jc_str_length(head) > 0) handler_write_string(h, head);
    h->done_header = 1;
  }
  int64_t str = formatter_dispatch(h->formatter, rec);
  handler_write_string(h, str);
  handler_flush_output(h);
}

void jc_log_stream_init(int64_t o) {
  handler_prepare(o, HK_STREAM);
  jc_log_handler_state *h = handler_of(o);
  h->level = jc_level_const(LVL_INFO);
  h->formatter = new_formatter_simple();
}
void jc_log_stream_init_out(int64_t o, int64_t out, int64_t fmt) {
  handler_prepare(o, HK_STREAM);
  jc_log_handler_state *h = handler_of(o);
  h->level = jc_level_const(LVL_INFO);
  h->stream = out;
  h->formatter = fmt ? fmt : new_formatter_simple();
}
void jc_log_stream_setOutputStream(int64_t o, int64_t out) {
  jc_log_handler_state *h = handler_ensure(o, HK_STREAM);
  h->stream = out;
  h->done_header = 0;
}
void jc_log_stream_publish(int64_t o, int64_t rec) {
  handler_ensure(o, HK_STREAM);
  stream_publish_builtin(o, rec);
}
void jc_log_stream_flush(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_STREAM);
  handler_flush_output(h);
}
void jc_log_stream_close(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_STREAM);
  if (h->closed) return;
  if (!h->done_header) {
    int64_t head = head_dispatch(h->formatter, o);
    if (head != 0 && jc_str_length(head) > 0) handler_write_string(h, head);
    h->done_header = 1;
  }
  int64_t tail = tail_dispatch(h->formatter, o);
  if (tail != 0 && jc_str_length(tail) > 0) handler_write_string(h, tail);
  handler_flush_output(h);
  if (h->stream != 0 && h->kind != HK_CONSOLE) {
    int64_t syserr = jc_system_err();
    if (h->stream != syserr) jc_os_close(h->stream);
  }
  h->closed = 1;
}

/* -------------------------------------------------------- console handler */

static int32_t handler_closed_flag(int64_t o) {
  jc_log_handler_state *h = handler_state_or_null(o);
  return h ? h->closed : 0;
}

static void console_publish_builtin(int64_t o, int64_t rec) {
  jc_log_handler_state *h = handler_ensure(o, HK_CONSOLE);
  if (h->closed) return;
  if (!jc_handler_isLoggable(o, rec)) return;
  if (!h->done_header) {
    int64_t head = head_dispatch(h->formatter, o);
    if (head != 0 && jc_str_length(head) > 0) handler_write_string(h, head);
    h->done_header = 1;
  }
  int64_t str = formatter_dispatch(h->formatter, rec);
  handler_write_string(h, str);
  handler_flush_output(h);
}

int64_t handler_alloc_console(void) {
  int64_t o = new_obj("java/util/logging/ConsoleHandler");
  handler_prepare(o, HK_CONSOLE);
  jc_log_handler_state *h = handler_of(o);
  h->level = jc_level_const(LVL_INFO);
  h->formatter = new_formatter_simple();
  h->stream = jc_system_err();
  return o;
}
void jc_log_console_init(int64_t o) {
  handler_prepare(o, HK_CONSOLE);
  jc_log_handler_state *h = handler_of(o);
  h->level = jc_level_const(LVL_INFO);
  h->formatter = new_formatter_simple();
  h->stream = jc_system_err();
}
void jc_log_console_publish(int64_t o, int64_t rec) { console_publish_builtin(o, rec); }
void jc_log_console_close(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_CONSOLE);
  if (h->closed) return;
  int64_t tail = tail_dispatch(h->formatter, o);
  if (tail != 0 && jc_str_length(tail) > 0) handler_write_string(h, tail);
  handler_flush_output(h);
  h->closed = 1;
}

/* ----------------------------------------------------------- FileHandler */

static int64_t new_formatter_simple(void) {
  int64_t o = new_obj("java/util/logging/SimpleFormatter");
  if (o != 0) jc_simpleformatter_init(o);
  return o;
}
static int64_t new_formatter_xml(void) {
  int64_t o = new_obj("java/util/logging/XMLFormatter");
  if (o != 0) jc_xmlformatter_init(o);
  return o;
}
int64_t handler_alloc_stream_default(void) {
  int64_t o = new_obj("java/util/logging/StreamHandler");
  jc_log_stream_init(o);
  return o;
}

static int g_unique_seq;

static void append_pattern_part(logbuf *b, const char *pat, int gen, int unique, int *had_g) {
  for (size_t i = 0; pat[i]; i++) {
    if (pat[i] != '%' || pat[i + 1] == '\0') { lb_putc(b, pat[i]); continue; }
    char c = pat[++i];
    if (c == '%') lb_putc(b, '%');
    else if (c == 'h') {
      const char *home = getenv("HOME");
#ifdef _WIN32
      if (!home) home = getenv("USERPROFILE");
#endif
      lb_puts(b, home ? home : ".");
    } else if (c == 't') {
      const char *tmp = getenv("TMPDIR");
      if (!tmp) tmp = getenv("TEMP");
      if (!tmp) tmp = getenv("TMP");
#ifdef _WIN32
      if (!tmp) tmp = ".";
#else
      if (!tmp) tmp = "/tmp";
#endif
      lb_puts(b, tmp);
    } else if (c == 'g') {
      if (had_g) *had_g = 1;
      lb_printf(b, "%d", gen);
    } else if (c == 'u') {
      lb_printf(b, "%d", unique);
    } else {
      lb_putc(b, '%');
      lb_putc(b, c);
    }
  }
}

static char *file_generate_path(const char *pattern, int gen, int unique, int *had_g) {
  logbuf b;
  memset(&b, 0, sizeof b);
  if (had_g) *had_g = 0;
  append_pattern_part(&b, pattern, gen, unique, had_g);
  if (gen > 0 && had_g && !*had_g) {
    /* No %g token: append a generation suffix. */
    lb_printf(&b, ".%d", gen);
  }
  return dup_c(lb_cstr(&b));
}

static int pattern_has(const char *pat, const char *tok) {
  return strstr(pat, tok) != NULL;
}

static int64_t parser_prop_int(const char *key, int64_t def) {
  const char *s = manager_prop_cstr(key);
  if (!s || !s[0]) return def;
  return strtoll(s, NULL, 10);
}
static int32_t parser_prop_bool(const char *key, int32_t def) {
  const char *s = manager_prop_cstr(key);
  if (!s || !s[0]) return def;
  return ci_eq(s, "true");
}

static void file_throw_open_error(const char *path) {
  char msg[1024];
  snprintf(msg, sizeof msg, "Couldn't open %s", path ? path : "");
  throw_exc("java/io/IOException", msg);
}

static void file_close_fp_only(jc_log_handler_state *h, int write_tail) {
  (void)write_tail;
  if (h->fp != NULL) {
    fflush(h->fp);
    fclose(h->fp);
    h->fp = NULL;
  }
}

static void file_free_lock(jc_log_handler_state *h) {
  if (h->lock_fp != NULL) { fclose(h->lock_fp); h->lock_fp = NULL; }
  if (h->lock_path != NULL) { remove(h->lock_path); h->lock_path = NULL; }
}

static int file_open_gen(jc_log_handler_state *h, int gen, int append) {
  if (h->file_pattern == 0) return 0;
  const char *pat = to_utf8(h->file_pattern);
  int had_g = 0;
  char *path = file_generate_path(pat, gen, h->file_unique, &had_g);
  h->fp = fopen(path, append ? "ab" : "wb");
  if (h->fp == NULL) { file_throw_open_error(path); return 0; }
  if (append) {
    fseek(h->fp, 0, SEEK_END);
    long sz = ftell(h->fp);
    h->file_size = sz > 0 ? (int64_t)sz : 0;
  } else {
    h->file_size = 0;
  }
  if (gen == 0) {
    logbuf lb;
    memset(&lb, 0, sizeof lb);
    lb_puts(&lb, path);
    lb_puts(&lb, ".lck");
    h->lock_path = dup_c(lb.p ? lb.p : "");
    h->lock_fp = fopen(h->lock_path, "ab");
  }
  return 1;
}

static int choose_unique(const char *pat, int append) {
  if (!pattern_has(pat, "%u")) return 0;
  for (int u = g_unique_seq; u < g_unique_seq + 10000; u++) {
    int had_g = 0;
    char *path = file_generate_path(pat, 0, u, &had_g);
    FILE *f = fopen(path, "rb");
    if (f != NULL) { fclose(f); continue; }
    logbuf lb;
    memset(&lb, 0, sizeof lb);
    lb_puts(&lb, path);
    lb_puts(&lb, ".lck");
    FILE *lf = fopen(lb.p ? lb.p : "", "rb");
    if (lf != NULL) { fclose(lf); continue; }
    if (!append) {
      g_unique_seq = u + 1;
      return u;
    }
    g_unique_seq = u + 1;
    return u;
  }
  return g_unique_seq++;
}

static void filehandler_common_init(int64_t o, int64_t pattern, int64_t limit, int32_t count, int32_t append) {
  if (limit < 0 || count < 1) {
    throw_exc("java/lang/IllegalArgumentException", "Invalid FileHandler limits");
    return;
  }
  handler_prepare(o, HK_FILE);
  jc_log_handler_state *h = handler_of(o);
  h->level = jc_level_const(LVL_ALL);
  h->formatter = new_formatter_xml();
  if (pattern == 0) pattern = str_cstr(manager_prop_cstr("java.util.logging.FileHandler.pattern"));
  h->file_pattern = pattern;
  h->file_limit = limit;
  h->file_count = count;
  h->file_append = append;
  const char *pat = to_utf8(pattern);
  h->file_unique = choose_unique(pat, append);
  file_open_gen(h, 0, append);
}

int64_t handler_alloc_file_default(void) {
  int64_t o = new_obj("java/util/logging/FileHandler");
  int64_t pattern = manager_prop_str("java.util.logging.FileHandler.pattern");
  if (pattern == 0) pattern = str_cstr("%h/java%u.log");
  int64_t limit = parser_prop_int("java.util.logging.FileHandler.limit", 50000);
  int32_t count = (int32_t)parser_prop_int("java.util.logging.FileHandler.count", 1);
  int32_t append = parser_prop_bool("java.util.logging.FileHandler.append", 0);
  filehandler_common_init(o, pattern, limit, count, append);
  return o;
}
void jc_filehandler_init(int64_t o) {
  int64_t pattern = manager_prop_str("java.util.logging.FileHandler.pattern");
  if (pattern == 0) pattern = str_cstr("%h/java%u.log");
  int64_t limit = parser_prop_int("java.util.logging.FileHandler.limit", 50000);
  int32_t count = (int32_t)parser_prop_int("java.util.logging.FileHandler.count", 1);
  int32_t append = parser_prop_bool("java.util.logging.FileHandler.append", 0);
  filehandler_common_init(o, pattern, limit, count, append);
}
void jc_filehandler_init_pattern(int64_t o, int64_t pattern) {
  int64_t limit = parser_prop_int("java.util.logging.FileHandler.limit", 50000);
  int32_t count = (int32_t)parser_prop_int("java.util.logging.FileHandler.count", 1);
  int32_t append = parser_prop_bool("java.util.logging.FileHandler.append", 0);
  filehandler_common_init(o, pattern, limit, count, append);
}
void jc_filehandler_init_pattern_append(int64_t o, int64_t pattern, int32_t append) {
  int64_t limit = parser_prop_int("java.util.logging.FileHandler.limit", 50000);
  int32_t count = (int32_t)parser_prop_int("java.util.logging.FileHandler.count", 1);
  filehandler_common_init(o, pattern, limit, count, append);
}
void jc_filehandler_init_pattern_limit_count(int64_t o, int64_t pattern, int32_t limit, int32_t count) {
  filehandler_common_init(o, pattern, limit, count, 0);
}
void jc_filehandler_init_pattern_limit_count_append(int64_t o, int64_t pattern, int32_t limit, int32_t count, int32_t append) {
  filehandler_common_init(o, pattern, limit, count, append);
}
void jc_filehandler_init_pattern_long_count_append(int64_t o, int64_t pattern, int64_t limit, int32_t count, int32_t append) {
  filehandler_common_init(o, pattern, limit, count, append);
}

static void file_rotate(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_FILE);
  if (h->file_pattern == 0) return;
  const char *pat = to_utf8(h->file_pattern);
  if (h->done_header) {
    int64_t tail = tail_dispatch(h->formatter, o);
    if (tail != 0 && jc_str_length(tail) > 0) handler_write_string(h, tail);
  }
  handler_flush_output(h);
  file_close_fp_only(h, 1);
  int count = h->file_count > 1 ? h->file_count : 1;
  for (int i = count - 1; i >= 1; i--) {
    int hg1 = 0, hg2 = 0;
    char *oldp = file_generate_path(pat, i - 1, h->file_unique, &hg1);
    char *newp = file_generate_path(pat, i, h->file_unique, &hg2);
    remove(newp);
    rename(oldp, newp);
  }
  file_open_gen(h, 0, 0);
  h->done_header = 0;
}

void jc_filehandler_publish(int64_t o, int64_t rec) {
  jc_log_handler_state *h = handler_ensure(o, HK_FILE);
  if (h->closed) return;
  if (!jc_handler_isLoggable(o, rec)) return;
  int64_t str = formatter_dispatch(h->formatter, rec);
  if (!h->done_header) {
    int64_t head = head_dispatch(h->formatter, o);
    if (head != 0 && jc_str_length(head) > 0) handler_write_string(h, head);
    h->done_header = 1;
  }
  handler_write_string(h, str);
  handler_flush_output(h);
  if (h->file_limit > 0 && h->file_size >= h->file_limit) {
    file_rotate(o);
  }
}

void jc_filehandler_close(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_FILE);
  if (h->closed) return;
  if (!h->done_header) {
    int64_t head = head_dispatch(h->formatter, o);
    if (head != 0 && jc_str_length(head) > 0) handler_write_string(h, head);
    h->done_header = 1;
  }
  {
    int64_t tail = tail_dispatch(h->formatter, o);
    if (tail != 0 && jc_str_length(tail) > 0) handler_write_string(h, tail);
  }
  handler_flush_output(h);
  file_close_fp_only(h, 0);
  file_free_lock(h);
  h->closed = 1;
}

/* --------------------------------------------------------- SocketHandler */

static void sockethandler_connect_impl(int64_t o, int64_t hostObj, int32_t port) {
  handler_prepare(o, HK_SOCKET);
  jc_log_handler_state *h = handler_of(o);
  h->level = jc_level_const(LVL_ALL);
  h->formatter = new_formatter_xml();
  if (hostObj == 0) { throw_exc("java/lang/NullPointerException", "host"); return; }
  if (port <= 0 || port > 65535) {
    char msg[64];
    snprintf(msg, sizeof msg, "Bad port: %d", port);
    throw_exc("java/lang/IllegalArgumentException", msg);
    return;
  }
  int64_t sock = jc_socket_new();
  jc_socket_init_host(sock, hostObj, port);
  h->sock = sock;
  h->sock_out = jc_socket_getOutputStream(sock);
}
int64_t handler_alloc_socket_default(void) {
  int64_t o = new_obj("java/util/logging/SocketHandler");
  const char *host = manager_prop_cstr("java.util.logging.SocketHandler.host");
  if (!host || !host[0]) host = "localhost";
  int port = (int)parser_prop_int("java.util.logging.SocketHandler.port", 0);
  sockethandler_connect_impl(o, str_cstr(host), port);
  return o;
}
void jc_sockethandler_init(int64_t o) {
  const char *host = manager_prop_cstr("java.util.logging.SocketHandler.host");
  if (!host || !host[0]) host = "localhost";
  int port = (int)parser_prop_int("java.util.logging.SocketHandler.port", 0);
  sockethandler_connect_impl(o, str_cstr(host), port);
}
void jc_sockethandler_init_host(int64_t o, int64_t host, int32_t port) {
  sockethandler_connect_impl(o, host, port);
}
void jc_sockethandler_publish(int64_t o, int64_t rec) {
  jc_log_handler_state *h = handler_ensure(o, HK_SOCKET);
  if (h->closed) return;
  if (!jc_handler_isLoggable(o, rec)) return;
  if (!h->done_header) {
    int64_t head = head_dispatch(h->formatter, o);
    if (head != 0 && jc_str_length(head) > 0) handler_write_string(h, head);
    h->done_header = 1;
  }
  int64_t str = formatter_dispatch(h->formatter, rec);
  handler_write_string(h, str);
  handler_flush_output(h);
}
void jc_sockethandler_close(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_SOCKET);
  if (h->closed) return;
  if (h->done_header) {
    int64_t tail = tail_dispatch(h->formatter, o);
    if (tail != 0 && jc_str_length(tail) > 0) handler_write_string(h, tail);
  }
  handler_flush_output(h);
  if (h->sock_out != 0) jc_os_close(h->sock_out);
  if (h->sock != 0) jc_socket_close(h->sock);
  h->closed = 1;
}

/* --------------------------------------------------------- MemoryHandler */

static void memoryhandler_setup(int64_t o, int64_t target, int32_t size, int64_t pushLevel) {
  handler_prepare(o, HK_MEMORY);
  jc_log_handler_state *h = handler_of(o);
  if (size <= 0) { throw_exc("java/lang/IllegalArgumentException", "size <= 0"); return; }
  if (pushLevel == 0) { throw_exc("java/lang/NullPointerException", "pushLevel"); return; }
  h->level = jc_level_const(LVL_ALL);
  h->formatter = new_formatter_simple();
  h->target = target;
  h->mem_size = size;
  h->push_level = pushLevel;
  h->mem_buf = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)size);
  h->mem_start = 0;
  h->mem_count = 0;
}

void jc_memoryhandler_init(int64_t o) {
  int32_t size = (int32_t)parser_prop_int("java.util.logging.MemoryHandler.size", 1000);
  int64_t push = 0;
  const char *pl = manager_prop_cstr("java.util.logging.MemoryHandler.pushLevel");
  if (pl && pl[0]) push = jc_level_parse(str_cstr(pl));
  if (push == 0) push = jc_level_const(LVL_SEVERE);
  const char *targetName = manager_prop_cstr("java.util.logging.MemoryHandler.target");
  int64_t target = (targetName && targetName[0]) ? instantiate_handler(targetName) : 0;
  if (target == 0) {
    throw_exc("java/lang/RuntimeException",
              "The handler java.util.logging.MemoryHandler does not specify a target");
    return;
  }
  memoryhandler_setup(o, target, size, push);
}
void jc_memoryhandler_init_target(int64_t o, int64_t target, int32_t size, int64_t pushLevel) {
  memoryhandler_setup(o, target, size, pushLevel);
}
int64_t handler_alloc_memory_default(void) {
  int64_t o = new_obj("java/util/logging/MemoryHandler");
  jc_memoryhandler_init(o);
  return o;
}
void jc_memoryhandler_publish(int64_t o, int64_t rec) {
  jc_log_handler_state *h = handler_ensure(o, HK_MEMORY);
  if (h->closed) return;
  if (!jc_handler_isLoggable(o, rec)) return;
  if (h->mem_buf == NULL || h->mem_size <= 0) return;
  if (h->mem_count < h->mem_size) {
    int32_t idx = (h->mem_start + h->mem_count) % h->mem_size;
    h->mem_buf[idx] = rec;
    h->mem_count++;
  } else {
    h->mem_buf[h->mem_start] = rec;
    h->mem_start = (h->mem_start + 1) % h->mem_size;
  }
  int64_t lvl = jc_record_getLevel(rec);
  if (lvl != 0 && level_val(lvl) >= level_val(h->push_level)) {
    jc_memoryhandler_push(o);
  }
}
void jc_memoryhandler_push(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_MEMORY);
  if (h->target == 0) return;
  for (int32_t i = 0; i < h->mem_count; i++) {
    int32_t idx = (h->mem_start + i) % h->mem_size;
    publish_dispatch(h->target, h->mem_buf[idx]);
  }
  h->mem_start = 0;
  h->mem_count = 0;
}
void jc_memoryhandler_flush(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_MEMORY);
  jc_memoryhandler_push(o);
  if (h->target != 0) flush_dispatch(h->target);
}
void jc_memoryhandler_close(int64_t o) {
  jc_log_handler_state *h = handler_ensure(o, HK_MEMORY);
  if (h->closed) return;
  if (h->target != 0) close_dispatch(h->target);
  h->closed = 1;
}
void jc_memoryhandler_setPushLevel(int64_t o, int64_t lvl) {
  if (lvl == 0) { throw_exc("java/lang/NullPointerException", "pushLevel"); return; }
  handler_ensure(o, HK_MEMORY)->push_level = lvl;
}
int64_t jc_memoryhandler_getPushLevel(int64_t o) {
  return handler_ensure(o, HK_MEMORY)->push_level;
}

/* ------------------------------------------------------- virtual dispatch */

static int64_t formatter_dispatch(int64_t fmto, int64_t rec) {
  if (fmto == 0) { throw_exc("java/lang/NullPointerException", "formatter"); return 0; }
  jc_class *k = jc_class_of(fmto);
  void *fn = jc_reflect_method_fn(k, "format", "(Ljava/util/logging/LogRecord;)Ljava/lang/String;");
  if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(fmto, rec);
  if (class_extends(k, "java/util/logging/XMLFormatter")) return jc_xmlformatter_format(fmto, rec);
  if (class_extends(k, "java/util/logging/SimpleFormatter")) return jc_simpleformatter_format(fmto, rec);
  return jc_formatter_format_base(fmto, rec);
}
int64_t jc_log_dispatch_format(int64_t o, int64_t rec) { return formatter_dispatch(o, rec); }

int64_t head_dispatch(int64_t fmto, int64_t han) {
  if (fmto == 0) return str_cstr("");
  jc_class *k = jc_class_of(fmto);
  void *fn = jc_reflect_method_fn(k, "getHead", "(Ljava/util/logging/Handler;)Ljava/lang/String;");
  if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(fmto, han);
  if (class_extends(k, "java/util/logging/XMLFormatter")) return jc_xmlformatter_getHead(fmto, han);
  return jc_formatter_getHead(fmto, han);
}
int64_t jc_log_dispatch_getHead(int64_t o, int64_t h) { return head_dispatch(o, h); }

int64_t tail_dispatch(int64_t fmto, int64_t han) {
  if (fmto == 0) return str_cstr("");
  jc_class *k = jc_class_of(fmto);
  void *fn = jc_reflect_method_fn(k, "getTail", "(Ljava/util/logging/Handler;)Ljava/lang/String;");
  if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(fmto, han);
  if (class_extends(k, "java/util/logging/XMLFormatter")) return jc_xmlformatter_getTail(fmto, han);
  return jc_formatter_getTail(fmto, han);
}
int64_t jc_log_dispatch_getTail(int64_t o, int64_t h) { return tail_dispatch(o, h); }

int64_t format_message_dispatch(int64_t fmto, int64_t rec) {
  if (fmto != 0) {
    jc_class *k = jc_class_of(fmto);
    void *fn = jc_reflect_method_fn(k, "formatMessage",
                                    "(Ljava/util/logging/LogRecord;)Ljava/lang/String;");
    if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(fmto, rec);
  }
  return formatter_format_message_impl(rec);
}
int64_t jc_log_dispatch_formatMessage(int64_t o, int64_t rec) { return format_message_dispatch(o, rec); }

static void handler_publish_by_kind(int64_t o, int64_t rec) {
  jc_log_handler_state *h = handler_state_or_null(o);
  if (h == NULL) return;
  switch (h->kind) {
    case HK_STREAM: stream_publish_builtin(o, rec); break;
    case HK_CONSOLE: console_publish_builtin(o, rec); break;
    case HK_FILE: jc_filehandler_publish(o, rec); break;
    case HK_SOCKET: jc_sockethandler_publish(o, rec); break;
    case HK_MEMORY: jc_memoryhandler_publish(o, rec); break;
    default: break;
  }
}
void publish_dispatch(int64_t o, int64_t rec) {
  if (o == 0) { throw_exc("java/lang/NullPointerException", "handler"); return; }
  jc_class *k = jc_class_of(o);
  void *fn = jc_reflect_method_fn(k, "publish", "(Ljava/util/logging/LogRecord;)V");
  if (fn != NULL) {
    ((void (*)(int64_t, int64_t))fn)(o, rec);
    return;
  }
  handler_publish_by_kind(o, rec);
}
void jc_log_dispatch_publish(int64_t o, int64_t rec) { publish_dispatch(o, rec); }

static void handler_flush_by_kind(int64_t o) {
  jc_log_handler_state *h = handler_state_or_null(o);
  if (h == NULL) return;
  if (h->kind == HK_MEMORY) jc_memoryhandler_flush(o);
  else if (h->kind == HK_FILE) jc_log_stream_flush(o);
  else handler_flush_output(h);
}
void flush_dispatch(int64_t o) {
  if (o == 0) { throw_exc("java/lang/NullPointerException", "handler"); return; }
  jc_class *k = jc_class_of(o);
  void *fn = jc_reflect_method_fn(k, "flush", "()V");
  if (fn != NULL) { ((void (*)(int64_t))fn)(o); return; }
  handler_flush_by_kind(o);
}
void jc_log_dispatch_flush(int64_t o) { flush_dispatch(o); }

static void handler_close_by_kind(int64_t o) {
  jc_log_handler_state *h = handler_state_or_null(o);
  if (h == NULL) return;
  switch (h->kind) {
    case HK_STREAM: jc_log_stream_close(o); break;
    case HK_CONSOLE: jc_log_console_close(o); break;
    case HK_FILE: jc_filehandler_close(o); break;
    case HK_SOCKET: jc_sockethandler_close(o); break;
    case HK_MEMORY: jc_memoryhandler_close(o); break;
    default: break;
  }
}
void close_dispatch(int64_t o) {
  if (o == 0) { throw_exc("java/lang/NullPointerException", "handler"); return; }
  jc_class *k = jc_class_of(o);
  void *fn = jc_reflect_method_fn(k, "close", "()V");
  if (fn != NULL) { ((void (*)(int64_t))fn)(o); return; }
  handler_close_by_kind(o);
}
void jc_log_dispatch_close(int64_t o) { close_dispatch(o); }

int32_t is_loggable_dispatch(int64_t o, int64_t rec) {
  if (o == 0) { throw_exc("java/lang/NullPointerException", "handler"); return 0; }
  jc_class *k = jc_class_of(o);
  void *fn = jc_reflect_method_fn(k, "isLoggable", "(Ljava/util/logging/LogRecord;)Z");
  if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(o, rec) != 0;
  return jc_handler_isLoggable(o, rec);
}
int32_t jc_log_dispatch_isLoggable(int64_t o, int64_t rec) { return is_loggable_dispatch(o, rec); }

/* --------------------------------------------------------- handler close utils */

static void logger_clear_handlers(jc_logger_state *st, int close_them) {
  if (st == NULL) return;
  if (close_them) {
    for (int32_t i = 0; i < st->handler_count; i++) {
      if (st->handlers[i] != 0) close_dispatch(st->handlers[i]);
    }
  }
  st->handler_count = 0;
}

/* ------------------------------------------------------------- Logger API */

static jc_logger_state *logger_state(int64_t o) { return logger_of(o); }

static int logger_is_loggable_level(int64_t o, int64_t lvl) {
  if (lvl == 0) { throw_exc("java/lang/NullPointerException", "level"); return 0; }
  jc_logger_state *st = logger_of(o);
  int64_t cur = o;
  int64_t effective = 0;
  while (cur != 0 && effective == 0) {
    jc_logger_state *cs = logger_of(cur);
    if (cs->level != 0) effective = cs->level;
    cur = cs->parent;
  }
  if (effective == 0) effective = jc_level_const(LVL_INFO);
  return level_val(lvl) >= level_val(effective);
}

static int64_t new_object_array(int32_t n) {
  jc_class *k = jc_class_for_name("[Ljava/lang/Object;");
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static int64_t new_handler_array(int32_t n) {
  jc_class *k = jc_class_for_name("[Ljava/util/logging/Handler;");
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static int64_t call_supplier(int64_t sup) {
  if (sup == 0) { throw_exc("java/lang/NullPointerException", "supplier"); return 0; }
  jc_class *iface = jc_class_for_name("java/util/function/Supplier");
  void *fn = jc_itab_lookup_opt(jc_class_of(sup), iface, "get", "()Ljava/lang/Object;");
  if (fn == NULL) fn = jc_reflect_method_fn(jc_class_of(sup), "get", "()Ljava/lang/Object;");
  if (fn == NULL) return 0;
  return ((int64_t (*)(int64_t))fn)(sup);
}

static void infer_source(int64_t rec) {
  jc_record_state *r = record_of(rec);
  if (r->source_class == 0 && r->source_method == 0) {
    int64_t c = 0, m = 0;
    if (jc_caller_frame(&c, &m)) {
      r->source_class = c;
      r->source_method = m;
    }
  }
}

static void log_record_internal(int64_t lg, int64_t rec, int32_t set_name, int32_t infer) {
  if (lg == 0 || rec == 0) jc_throw_null();
  jc_logger_state *st = logger_of(lg);
  jc_record_state *r = record_of(rec);
  if (r->level == 0) return;
  if (!logger_is_loggable_level(lg, r->level)) return;
  if (set_name && r->logger_name == 0 && st->name != 0) r->logger_name = st->name;
  if (infer) infer_source(rec);
  if (st->filter != 0 && !filter_accept(st->filter, rec)) return;
  int64_t cur = lg;
  while (cur != 0) {
    jc_logger_state *cs = logger_of(cur);
    for (int32_t i = 0; i < cs->handler_count; i++) {
      if (cs->handlers[i] != 0) publish_dispatch(cs->handlers[i], rec);
    }
    if (!cs->use_parent) break;
    cur = cs->parent;
  }
}

static int64_t make_record(int64_t level, int64_t msg) {
  int64_t rec = new_obj("java/util/logging/LogRecord");
  jc_record_init(rec, level, msg);
  return rec;
}

void jc_logger_log_record(int64_t o, int64_t rec) {
  log_record_internal(o, rec, 0, 1);
}

void jc_logger_log_level(int64_t o, int64_t level, int64_t msg) {
  int64_t rec = make_record(level, msg);
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_log_obj(int64_t o, int64_t level, int64_t msg, int64_t obj) {
  int64_t rec = make_record(level, msg);
  int64_t arr = new_object_array(1);
  ((int64_t *)((jc_array *)(intptr_t)arr)->data)[0] = obj;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_log_arr(int64_t o, int64_t level, int64_t msg, int64_t arr) {
  int64_t rec = make_record(level, msg);
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_log_throw(int64_t o, int64_t level, int64_t msg, int64_t thr) {
  int64_t rec = make_record(level, msg);
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_log_supplier(int64_t o, int64_t level, int64_t sup) {
  if (!logger_is_loggable_level(o, level)) return;
  int64_t msg = call_supplier(sup);
  int64_t rec = make_record(level, msg);
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_log_throw_supplier(int64_t o, int64_t level, int64_t thr, int64_t sup) {
  if (!logger_is_loggable_level(o, level)) return;
  int64_t msg = call_supplier(sup);
  int64_t rec = make_record(level, msg);
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_log_const(int64_t o, int64_t msg, int32_t idx) {
  static const int map[7] = {LVL_SEVERE, LVL_WARNING, LVL_INFO, LVL_CONFIG, LVL_FINE, LVL_FINER, LVL_FINEST};
  int32_t lv = (idx >= 0 && idx < 7) ? map[idx] : LVL_INFO;
  jc_logger_log_level(o, jc_level_const(lv), msg);
}
void jc_logger_log_const_supplier(int64_t o, int64_t sup, int32_t idx) {
  static const int map[7] = {LVL_SEVERE, LVL_WARNING, LVL_INFO, LVL_CONFIG, LVL_FINE, LVL_FINER, LVL_FINEST};
  int32_t lv = (idx >= 0 && idx < 7) ? map[idx] : LVL_INFO;
  jc_logger_log_supplier(o, jc_level_const(lv), sup);
}

static int64_t make_logp_record(int64_t level, int64_t cls, int64_t meth, int64_t msg) {
  int64_t rec = make_record(level, msg);
  jc_record_state *r = record_of(rec);
  r->source_class = cls;
  r->source_method = meth;
  return rec;
}

void jc_logger_logp_msg(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t msg) {
  log_record_internal(o, make_logp_record(level, cls, meth, msg), 1, 0);
}
void jc_logger_logp_obj(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t msg, int64_t obj) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  int64_t arr = new_object_array(1);
  ((int64_t *)((jc_array *)(intptr_t)arr)->data)[0] = obj;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logp_arr(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t msg, int64_t arr) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logp_throw(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t msg, int64_t thr) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logp_supplier(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t sup) {
  if (!logger_is_loggable_level(o, level)) return;
  int64_t msg = call_supplier(sup);
  log_record_internal(o, make_logp_record(level, cls, meth, msg), 1, 0);
}
void jc_logger_logp_throw_supplier(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t thr, int64_t sup) {
  if (!logger_is_loggable_level(o, level)) return;
  int64_t msg = call_supplier(sup);
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 0);
}

void jc_logger_logrb_msg(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t rbname, int64_t msg) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->rb_name = rbname;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logrb_obj(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t rbname, int64_t msg, int64_t obj) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->rb_name = rbname;
  int64_t arr = new_object_array(1);
  ((int64_t *)((jc_array *)(intptr_t)arr)->data)[0] = obj;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logrb_arr(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t rbname, int64_t msg, int64_t arr) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->rb_name = rbname;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logrb_throw(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t rbname, int64_t msg, int64_t thr) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->rb_name = rbname;
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logrb_rb_arr(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t rb, int64_t msg, int64_t arr) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->rb = rb;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logrb_rb_throw(int64_t o, int64_t level, int64_t cls, int64_t meth, int64_t rb, int64_t msg, int64_t thr) {
  int64_t rec = make_logp_record(level, cls, meth, msg);
  record_of(rec)->rb = rb;
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_logrb_rb_arr2(int64_t o, int64_t level, int64_t rb, int64_t msg, int64_t arr) {
  int64_t rec = make_record(level, msg);
  record_of(rec)->rb = rb;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 1);
}
void jc_logger_logrb_rb_throw2(int64_t o, int64_t level, int64_t rb, int64_t msg, int64_t thr) {
  int64_t rec = make_record(level, msg);
  record_of(rec)->rb = rb;
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 1);
}

void jc_logger_entering(int64_t o, int64_t cls, int64_t meth) {
  log_record_internal(o, make_logp_record(jc_level_const(LVL_FINER), cls, meth, str_cstr("ENTRY")), 1, 0);
}
void jc_logger_entering_obj(int64_t o, int64_t cls, int64_t meth, int64_t obj) {
  int64_t rec = make_logp_record(jc_level_const(LVL_FINER), cls, meth, str_cstr("ENTRY {0}"));
  int64_t arr = new_object_array(1);
  ((int64_t *)((jc_array *)(intptr_t)arr)->data)[0] = obj;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_entering_arr(int64_t o, int64_t cls, int64_t meth, int64_t arr) {
  int32_t n = arr ? ((jc_array *)(intptr_t)arr)->length : 0;
  logbuf b;
  memset(&b, 0, sizeof b);
  lb_puts(&b, "ENTRY");
  for (int32_t i = 0; i < n; i++) lb_printf(&b, " {%d}", i);
  int64_t rec = make_logp_record(jc_level_const(LVL_FINER), cls, meth, lb_string(&b));
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_exiting(int64_t o, int64_t cls, int64_t meth) {
  log_record_internal(o, make_logp_record(jc_level_const(LVL_FINER), cls, meth, str_cstr("RETURN")), 1, 0);
}
void jc_logger_exiting_obj(int64_t o, int64_t cls, int64_t meth, int64_t obj) {
  int64_t rec = make_logp_record(jc_level_const(LVL_FINER), cls, meth, str_cstr("RETURN {0}"));
  int64_t arr = new_object_array(1);
  ((int64_t *)((jc_array *)(intptr_t)arr)->data)[0] = obj;
  record_of(rec)->params = arr;
  log_record_internal(o, rec, 1, 0);
}
void jc_logger_throwing(int64_t o, int64_t cls, int64_t meth, int64_t thr) {
  int64_t rec = make_logp_record(jc_level_const(LVL_FINER), cls, meth, str_cstr("THROW"));
  record_of(rec)->thrown = thr;
  log_record_internal(o, rec, 1, 0);
}

void jc_logger_setLevel(int64_t o, int64_t lvl) { logger_of(o)->level = lvl; }
int64_t jc_logger_getLevel(int64_t o) { return logger_of(o)->level; }
int32_t jc_logger_isLoggable(int64_t o, int64_t lvl) { return logger_is_loggable_level(o, lvl); }
int64_t jc_logger_getName(int64_t o) { return logger_of(o)->name; }
int64_t jc_logger_toString(int64_t o) {
  jc_logger_state *st = logger_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, str_cstr("Logger["));
  if (st->name != 0) jc_sb_append_str(sb, st->name);
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
void jc_logger_setFilter(int64_t o, int64_t f) { logger_of(o)->filter = f; }
int64_t jc_logger_getFilter(int64_t o) { return logger_of(o)->filter; }
void jc_logger_setResourceBundle(int64_t o, int64_t rb) { logger_of(o)->rb = rb; }
int64_t jc_logger_getResourceBundleName(int64_t o) { return logger_of(o)->rb_name; }
int64_t jc_logger_getResourceBundle(int64_t o) {
  jc_logger_state *st = logger_of(o);
  if (st->rb == 0 && st->rb_name != 0) {
    st->rb = jc_rb_getBundle(st->rb_name);
  }
  return st->rb;
}
void jc_logger_addHandler(int64_t o, int64_t h) {
  if (h == 0) { throw_exc("java/lang/NullPointerException", "handler"); return; }
  jc_logger_state *st = logger_of(o);
  for (int32_t i = 0; i < st->handler_count; i++)
    if (st->handlers[i] == h) return;
  logger_add_handler_raw(st, h);
}
void jc_logger_removeHandler(int64_t o, int64_t h) {
  if (h == 0) { throw_exc("java/lang/NullPointerException", "handler"); return; }
  jc_logger_state *st = logger_of(o);
  for (int32_t i = 0; i < st->handler_count; i++) {
    if (st->handlers[i] == h) {
      for (int32_t j = i; j + 1 < st->handler_count; j++)
        st->handlers[j] = st->handlers[j + 1];
      st->handler_count--;
      return;
    }
  }
}
int64_t jc_logger_getHandlers(int64_t o) {
  jc_logger_state *st = logger_of(o);
  int64_t arr = new_handler_array(st->handler_count);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < st->handler_count; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = st->handlers[i];
  return arr;
}
void jc_logger_setUseParentHandlers(int64_t o, int32_t v) { logger_of(o)->use_parent = v != 0; }
int32_t jc_logger_getUseParentHandlers(int64_t o) { return logger_of(o)->use_parent; }
int64_t jc_logger_getParent(int64_t o) { return logger_of(o)->parent; }
void jc_logger_setParent(int64_t o, int64_t p) { logger_of(o)->parent = p; }

void jc_logger_init(int64_t o, int64_t name, int64_t rbname) {
  if (o == 0) jc_throw_null();
  jc_logger_state *st = (jc_logger_state *)GC_MALLOC(sizeof(jc_logger_state));
  st->name = name;
  st->rb_name = rbname;
  st->use_parent = 1;
  st->parent = g_manager ? g_manager->root : 0;
  *(jc_logger_state **)((char *)(intptr_t)o + 8) = st;
}

int64_t jc_logger_getGlobal(void) { return manager_ensure()->global_logger; }
int64_t jc_log_global_name(void) { return str_cstr("global"); }
int64_t jc_log_mxbean_name(void) { return str_cstr("java.util.logging:type=Logging"); }

static int64_t get_or_create_logger(int64_t nameObj, int64_t rbname, int32_t anonymous) {
  manager_ensure();
  if (anonymous) {
    int64_t lg = new_logger_obj(NULL, rbname, 1);
    logger_of(lg)->parent = g_manager->root;
    return lg;
  }
  if (nameObj == 0) { throw_exc("java/lang/NullPointerException", "name"); return 0; }
  char *name = to_utf8(nameObj);
  int64_t existing = manager_find_logger(name);
  if (existing != 0) {
    jc_logger_state *st = logger_of(existing);
    if (rbname != 0) {
      if (st->rb_name != 0 && !jc_str_equals(st->rb_name, rbname)) {
        throw_exc("java/lang/IllegalArgumentException",
                  "Logger already exists with a different resource bundle name");
        return 0;
      }
      if (st->rb_name == 0) st->rb_name = rbname;
    }
    return existing;
  }
  int64_t parent = manager_find_nearest_parent(name);
  int64_t lg = new_logger_obj(name, rbname, 0);
  jc_logger_state *st = logger_of(lg);
  st->parent = parent;
  manager_add_logger_raw(lg);
  manager_reparent_children(lg, name, parent);
  configure_logger_from_props(lg);
  return lg;
}

int64_t jc_logger_getLogger(int64_t name) { return get_or_create_logger(name, 0, 0); }
int64_t jc_logger_getLogger_rb(int64_t name, int64_t rbname) {
  return get_or_create_logger(name, rbname, 0);
}
int64_t jc_logger_getAnonymousLogger(void) { return get_or_create_logger(0, 0, 1); }
int64_t jc_logger_getAnonymousLogger_rb(int64_t rbname) { return get_or_create_logger(0, rbname, 1); }

/* ----------------------------------------------------------- LogManager */

int64_t jc_logmanager_get(void) {
  manager_ensure();
  return g_manager_obj;
}

int32_t jc_logmanager_addLogger(int64_t lm, int64_t lg) {
  (void)lm;
  manager_ensure();
  if (lg == 0) { throw_exc("java/lang/NullPointerException", "logger"); return 0; }
  jc_logger_state *st = logger_of(lg);
  if (st->name == 0) { throw_exc("java/lang/NullPointerException", "name"); return 0; }
  char *name = to_utf8(st->name);
  if (manager_find_logger(name) != 0) return 0;
  int64_t parent = st->parent ? st->parent : manager_find_nearest_parent(name);
  st->parent = parent;
  manager_add_logger_raw(lg);
  manager_reparent_children(lg, name, parent);
  return 1;
}

int64_t jc_logmanager_getLogger(int64_t lm, int64_t name) {
  (void)lm;
  manager_ensure();
  if (name == 0) { throw_exc("java/lang/NullPointerException", "name"); return 0; }
  return manager_find_logger(to_utf8(name));
}

int64_t jc_logmanager_getLoggerNames(int64_t lm) {
  (void)lm;
  jc_log_manager_state *m = manager_ensure();
  int64_t list = new_obj("java/util/ArrayList");
  jc_list_init(list);
  for (int32_t i = 0; i < m->count; i++) {
    int64_t nm = logger_of(m->loggers[i])->name;
    if (nm != 0) jc_list_add(list, nm);
  }
  int64_t eo = new_obj("jc/EntryEnum");
  *(int64_t *)((char *)(intptr_t)eo + 8) = list;
  *(int32_t *)((char *)(intptr_t)eo + 16) = 0;
  return eo;
}

int64_t jc_logmanager_getProperty(int64_t lm, int64_t key) {
  (void)lm;
  manager_ensure();
  if (key == 0) return 0;
  int64_t props = manager_props();
  if (props == 0) return 0;
  return jc_map_get(props, key);
}
void jc_logmanager_checkAccess(int64_t lm) { (void)lm; }
int64_t jc_logmanager_addConfigurationListener(int64_t lm, int64_t r) {
  (void)r;
  return lm ? lm : jc_logmanager_get();
}
void jc_logmanager_removeConfigurationListener(int64_t lm, int64_t r) { (void)lm; (void)r; }

static char *read_all_file(const char *path, int32_t *outlen) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz < 0) sz = 0;
  char *buf = (char *)GC_MALLOC((size_t)sz + 1);
  size_t n = fread(buf, 1, (size_t)sz, f);
  fclose(f);
  buf[n] = '\0';
  *outlen = (int32_t)n;
  return buf;
}

static int64_t load_props_from_bytes(const char *data, int32_t len) {
  int64_t props = new_props_obj();
  int64_t stream = jc_input_stream_bytes(data, len);
  jc_props_load_stream(props, stream);
  return props;
}

static void read_configuration_from_props(int64_t props) {
  apply_config_props(props, 1);
}

void jc_logmanager_readConfiguration(int64_t lm) {
  (void)lm;
  manager_ensure();
  int64_t key = str_cstr("java.util.logging.config.file");
  int64_t fileProp = jc_system_getProperty(key);
  char *data = NULL;
  int32_t len = 0;
  int found = 0;
  if (fileProp != 0) {
    char *path = to_utf8(fileProp);
    data = read_all_file(path, &len);
    if (data == NULL) {
      char msg[1024];
      snprintf(msg, sizeof msg, "%s", path);
      throw_exc("java/io/IOException", msg);
      return;
    }
    found = 1;
  } else {
    const char *res = jc_find_resource("logging.properties", &len);
    if (res != NULL) { data = (char *)res; found = 1; }
  }
  int64_t props;
  if (found) {
    props = load_props_from_bytes(data, len);
  } else {
    props = load_default_props();
  }
  read_configuration_from_props(props);
}

void jc_logmanager_readConfiguration_stream(int64_t lm, int64_t stream) {
  (void)lm;
  manager_ensure();
  if (stream == 0) { throw_exc("java/lang/NullPointerException", "ins"); return; }
  int64_t props = new_props_obj();
  jc_props_load_stream(props, stream);
  read_configuration_from_props(props);
}

static void invoke_update_fn(int64_t props, int64_t fn) {
  if (fn == 0) { throw_exc("java/lang/NullPointerException", "update"); return; }
  jc_class *ifaceFn = jc_class_for_name("java/util/function/Function");
  jc_class *ifaceBi = jc_class_for_name("java/util/function/BiFunction");
  void *fnApply = jc_itab_lookup_opt(jc_class_of(fn), ifaceFn, "apply",
                                     "(Ljava/lang/Object;)Ljava/lang/Object;");
  if (fnApply == NULL)
    fnApply = jc_reflect_method_fn(jc_class_of(fn), "apply", "(Ljava/lang/Object;)Ljava/lang/Object;");
  if (fnApply == NULL) return;
  jc_map *m = (jc_map *)(intptr_t)props;
  int32_t count = m->size;
  int64_t *keys = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(count ? count : 1));
  int64_t *vals = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(count ? count : 1));
  for (int32_t i = 0; i < count; i++) { keys[i] = m->keys[i]; vals[i] = m->vals[i]; }
  for (int32_t i = 0; i < count; i++) {
    int64_t bi = ((int64_t (*)(int64_t, int64_t))fnApply)(fn, keys[i]);
    if (bi == 0) continue;
    void *biApply = jc_itab_lookup_opt(jc_class_of(bi), ifaceBi, "apply",
                                       "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
    if (biApply == NULL)
      biApply = jc_reflect_method_fn(jc_class_of(bi), "apply",
                                     "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
    if (biApply == NULL) continue;
    int64_t nv = ((int64_t (*)(int64_t, int64_t, int64_t))biApply)(bi, keys[i], vals[i]);
    if (nv == 0) jc_map_remove(props, keys[i]);
    else jc_map_put(props, keys[i], nv);
  }
}

void jc_logmanager_updateConfiguration(int64_t lm, int64_t fn) {
  (void)lm;
  manager_ensure();
  int64_t props = manager_props();
  /* Work on a copy's key space by applying updates in place. */
  invoke_update_fn(props, fn);
  apply_config_props(props, 1);
}
void jc_logmanager_updateConfiguration_stream(int64_t lm, int64_t stream, int64_t fn) {
  (void)lm;
  manager_ensure();
  if (stream == 0) { throw_exc("java/lang/NullPointerException", "ins"); return; }
  int64_t props = new_props_obj();
  jc_props_load_stream(props, stream);
  invoke_update_fn(props, fn);
  apply_config_props(props, 1);
}

void jc_logmanager_reset(int64_t lm) {
  (void)lm;
  jc_log_manager_state *m = manager_ensure();
  for (int32_t i = 0; i < m->count; i++) {
    int64_t lg = m->loggers[i];
    jc_logger_state *st = logger_of(lg);
    logger_clear_handlers(st, 1);
    st->level = 0;
    st->filter = 0;
    st->use_parent = 1;
    st->rb = 0;
    st->rb_name = 0;
  }
  jc_logger_state *rs = logger_of(m->root);
  rs->level = jc_level_const(LVL_INFO);
  m->props = load_default_props();
}

int64_t jc_logmanager_getLoggingMXBean(int64_t lm) {
  (void)lm;
  jc_log_manager_state *m = manager_ensure();
  if (m->mxbean == 0) m->mxbean = new_obj("java/util/logging/Logging");
  return m->mxbean;
}

int64_t jc_log_mx_getLoggerNames(int64_t o) {
  (void)o;
  jc_log_manager_state *m = manager_ensure();
  int64_t list = new_obj("java/util/ArrayList");
  jc_list_init(list);
  for (int32_t i = 0; i < m->count; i++) {
    int64_t nm = logger_of(m->loggers[i])->name;
    if (nm != 0) jc_list_add(list, nm);
  }
  return list;
}
int64_t jc_log_mx_getLoggerLevel(int64_t o, int64_t name) {
  (void)o;
  if (name == 0) { throw_exc("java/lang/NullPointerException", "loggerName"); return 0; }
  int64_t lg = manager_find_logger(to_utf8(name));
  if (lg == 0) {
    throw_exc("java/lang/IllegalArgumentException", "logger not found");
    return 0;
  }
  int64_t lvl = logger_of(lg)->level;
  return lvl ? level_name_str(lvl) : str_cstr("");
}
void jc_log_mx_setLoggerLevel(int64_t o, int64_t name, int64_t levelName) {
  (void)o;
  if (name == 0) { throw_exc("java/lang/NullPointerException", "loggerName"); return; }
  int64_t lg = manager_find_logger(to_utf8(name));
  if (lg == 0) {
    throw_exc("java/lang/IllegalArgumentException", "logger not found");
    return;
  }
  logger_of(lg)->level = levelName ? jc_level_parse(levelName) : 0;
}
int64_t jc_log_mx_getParentLoggerName(int64_t o, int64_t name) {
  (void)o;
  if (name == 0) { throw_exc("java/lang/NullPointerException", "loggerName"); return 0; }
  int64_t lg = manager_find_logger(to_utf8(name));
  if (lg == 0) {
    throw_exc("java/lang/IllegalArgumentException", "logger not found");
    return 0;
  }
  int64_t p = logger_of(lg)->parent;
  if (p == 0) return 0;
  return logger_of(p)->name;
}

/* Collections.list(Enumeration) helper used by logging configuration code. */
int64_t jc_collections_list_enum(int64_t en) {
  int64_t list = new_obj("java/util/ArrayList");
  jc_list_init(list);
  while (jc_enum_hasMore(en)) jc_list_add(list, jc_enum_next(en));
  return list;
}
