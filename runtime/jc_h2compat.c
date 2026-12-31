/* Compatibility helpers used by the H2 2.2.224 native smoke path. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int64_t jc_doc_zoned_toOffsetDateTime(int64_t zdt);
void jc_locale_set_ckey_source(int64_t o, int64_t source);

static int64_t h2_new(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static char *h2_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}

static int64_t h2_str(const char *s) {
  return jc_string_from_utf8(s ? s : "", (int32_t)strlen(s ? s : ""));
}

int64_t jc_doc_ldt_max(void) {
  return jc_localdatetime_of_8(999999999, 12, 31, 23, 59, 59, 999999999);
}
int64_t jc_doc_ldt_min(void) {
  return jc_localdatetime_of_8(-999999999, 1, 1, 0, 0, 0, 0);
}

int64_t jc_doc_self(int64_t o, int64_t ignored) { (void)ignored; return o; }
int64_t jc_doc_null_i32(int64_t o, int64_t a) { (void)o; (void)a; return 0; }
void jc_doc_noop_1(int64_t o) { (void)o; }
void jc_doc_noop_2b(int64_t o, int64_t a, int32_t b) { (void)o; (void)a; (void)b; }
void jc_doc_noop_2i(int64_t o, int32_t a, int32_t b) { (void)o; (void)a; (void)b; }
void jc_doc_noop_3(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }
void jc_doc_noop_4(int64_t o, int64_t a, int64_t b, int64_t c) { (void)o; (void)a; (void)b; (void)c; }
void jc_doc_noop_2f(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }

/* ------------------------------------------------------------- java.time */

typedef struct h2_offset_dt {
  jc_class *klass;
  int64_t ldt;
  int64_t offset;
} h2_offset_dt;

typedef struct h2_offset_time {
  jc_class *klass;
  int64_t time;
  int64_t offset;
} h2_offset_time;

static int64_t h2_offsetdt_new(int64_t ldt, int64_t offset) {
  int64_t o = h2_new("java/time/OffsetDateTime");
  if (o == 0) return 0;
  h2_offset_dt *v = (h2_offset_dt *)(intptr_t)o;
  v->ldt = ldt;
  v->offset = offset;
  return o;
}

static int64_t h2_offsettime_new(int64_t time, int64_t offset) {
  int64_t o = h2_new("java/time/OffsetTime");
  if (o == 0) return 0;
  h2_offset_time *v = (h2_offset_time *)(intptr_t)o;
  v->time = time;
  v->offset = offset;
  return o;
}

int64_t jc_doc_localtime_atOffset(int64_t t, int64_t offset) {
  if (t == 0 || offset == 0) jc_throw_null();
  return h2_offsettime_new(t, offset);
}

int64_t jc_doc_offsettime_of(int64_t t, int64_t offset) {
  if (t == 0 || offset == 0) jc_throw_null();
  return h2_offsettime_new(t, offset);
}
int64_t jc_doc_offsettime_toLocalTime(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((h2_offset_time *)(intptr_t)o)->time;
}
int64_t jc_doc_offsettime_getOffset(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((h2_offset_time *)(intptr_t)o)->offset;
}
int64_t jc_doc_offsettime_withOffsetSameInstant(int64_t o, int64_t offset) {
  if (o == 0 || offset == 0) jc_throw_null();
  h2_offset_time *v = (h2_offset_time *)(intptr_t)o;
  int64_t oldoff = (int64_t)jc_zone_get_offset(v->offset);
  int64_t newoff = (int64_t)jc_zone_get_offset(offset);
  int64_t nano = jc_localtime_toNanoOfDay(v->time) + (newoff - oldoff) * 1000000000LL;
  int64_t day = 86400000000000LL;
  nano %= day;
  if (nano < 0) nano += day;
  int64_t lt = jc_localtime_ofNanoOfDay(nano);
  return h2_offsettime_new(lt, offset);
}

int64_t jc_doc_offsetdatetime_of(int64_t ldt, int64_t offset) {
  if (ldt == 0 || offset == 0) jc_throw_null();
  return h2_offsetdt_new(ldt, offset);
}
int64_t jc_doc_offsetdatetime_toLocalDateTime(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((h2_offset_dt *)(intptr_t)o)->ldt;
}
int64_t jc_doc_offsetdatetime_getOffset(int64_t o) {
  if (o == 0) jc_throw_null();
  return ((h2_offset_dt *)(intptr_t)o)->offset;
}
int64_t jc_doc_offsetdatetime_toEpochSecond(int64_t o) {
  if (o == 0) jc_throw_null();
  h2_offset_dt *v = (h2_offset_dt *)(intptr_t)o;
  int64_t day = jc_localdatetime_toLocalDate(v->ldt) != 0 ? jc_localdate_toEpochDay(jc_localdatetime_toLocalDate(v->ldt)) : 0;
  int64_t h = jc_localdatetime_getHour(v->ldt);
  int64_t mi = jc_localdatetime_getMinute(v->ldt);
  int64_t s = jc_localdatetime_getSecond(v->ldt);
  int64_t off = (int64_t)jc_zone_get_offset(v->offset);
  return day * 86400 + h * 3600 + mi * 60 + s - off;
}
int64_t jc_doc_offsetdatetime_atZoneSameInstant(int64_t o, int64_t zone) {
  if (o == 0 || zone == 0) jc_throw_null();
  h2_offset_dt *v = (h2_offset_dt *)(intptr_t)o;
  int64_t epoch = jc_doc_offsetdatetime_toEpochSecond(o);
  int32_t nano = jc_localdatetime_getNano(v->ldt);
  int64_t inst = jc_instant_ofEpochSecondNano(epoch, nano);
  return jc_zoned_of_instant(inst, zone);
}

int64_t jc_doc_offsetdatetime_now(void) {
  int64_t inst = jc_instant_now();
  int64_t zone = jc_zone_system_default();
  int64_t zdt = jc_zoned_of_instant(inst, zone);
  return jc_doc_zoned_toOffsetDateTime(zdt);
}
int64_t jc_doc_instant_atOffset(int64_t inst, int64_t offset) {
  if (inst == 0 || offset == 0) jc_throw_null();
  int64_t secs = jc_instant_getEpochSecond(inst) + (int64_t)jc_zone_get_offset(offset);
  int64_t lt = jc_localdatetime_of_8(1970, 1, 1, 0, 0, 0, jc_instant_getNano(inst));
  int64_t ldt = jc_localdatetime_plusSeconds(lt, secs);
  return h2_offsetdt_new(ldt, offset);
}

int64_t jc_doc_zoneid_of2(int64_t text, int64_t aliases) {
  (void)aliases;
  return jc_zone_id_of(text);
}
int64_t jc_doc_zoneid_ofOffset(int64_t prefix, int64_t offset) {
  (void)prefix;
  if (offset == 0) jc_throw_null();
  return offset;
}
int64_t jc_doc_zoneid_getRules(int64_t zone) {
  if (zone == 0) jc_throw_null();
  int64_t o = h2_new("java/time/zone/ZoneRules");
  if (o != 0) *(int64_t *)((char *)(intptr_t)o + 8) = zone;
  return o;
}
int64_t jc_doc_zonerules_getOffset(int64_t rules, int64_t inst) {
  if (rules == 0 || inst == 0) jc_throw_null();
  int64_t zone = *(int64_t *)((char *)(intptr_t)rules + 8);
  const char *cls = jc_class_of(zone) != NULL ? jc_class_of(zone)->name : "";
  int32_t off = 0;
  if (cls != NULL && strcmp(cls, "java/time/ZoneOffset") == 0) {
    off = jc_zone_get_offset(zone);
  } else {
    int64_t id = jc_zone_get_id(zone);
    char *ids = h2_utf8(id);
    off = jc_tz_offset_secs_for_id(ids ? ids : "UTC", jc_instant_getEpochSecond(inst), NULL);
  }
  return jc_zoneoffset_ofTotalSeconds(off);
}
int32_t jc_doc_zonerules_isFixedOffset(int64_t rules) {
  if (rules == 0) jc_throw_null();
  int64_t zone = *(int64_t *)((char *)(intptr_t)rules + 8);
  const char *cls = jc_class_of(zone) != NULL ? jc_class_of(zone)->name : "";
  return cls != NULL && strcmp(cls, "java/time/ZoneOffset") == 0;
}
int64_t jc_doc_zoned_toOffsetDateTime(int64_t zdt) {
  if (zdt == 0) jc_throw_null();
  return h2_offsetdt_new(jc_zoned_to_local_datetime(zdt), jc_zoned_get_offset(zdt));
}
int64_t jc_doc_zoned_now(int64_t zone) {
  if (zone == 0) zone = jc_zone_system_default();
  return jc_zoned_of_instant(jc_instant_now(), zone);
}
int64_t jc_doc_zoned_format(int64_t zdt, int64_t fmt) {
  if (zdt == 0) jc_throw_null();
  return jc_dtf_format(fmt, jc_zoned_to_local_datetime(zdt));
}

/* DateTimeFormatterBuilder accumulates a pattern string. */
static int64_t dtfb_pattern(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
static void dtfb_set_pattern(int64_t o, int64_t s) {
  *(int64_t *)((char *)(intptr_t)o + 8) = s;
}
void jc_doc_dtfb_init(int64_t o) { dtfb_set_pattern(o, h2_str("")); }
int64_t jc_doc_dtfb_noop(int64_t o) { return o; }
int64_t jc_doc_dtfb_appendPattern(int64_t o, int64_t pat) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, dtfb_pattern(o));
  jc_sb_append_str(sb, pat);
  dtfb_set_pattern(o, jc_sb_to_string(sb));
  return o;
}
int64_t jc_doc_dtfb_appendLiteral(int64_t o, int32_t ch) {
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, dtfb_pattern(o));
  jc_sb_append_char(sb, ch);
  dtfb_set_pattern(o, jc_sb_to_string(sb));
  return o;
}
int64_t jc_doc_dtfb_append(int64_t o, int64_t fmt) {
  return jc_doc_dtfb_appendPattern(o, jc_dtf_toString(fmt));
}
int64_t jc_doc_dtfb_appendFraction(int64_t o, int64_t field, int32_t minW, int32_t maxW, int32_t decimal) {
  (void)field; (void)minW;
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, dtfb_pattern(o));
  jc_sb_append_char(sb, '.');
  for (int32_t i = 0; i < maxW && i < 9; i++) jc_sb_append_char(sb, 'S');
  (void)decimal;
  dtfb_set_pattern(o, jc_sb_to_string(sb));
  return o;
}
int64_t jc_doc_dtfb_appendValue(int64_t o, int64_t field, int32_t width) {
  int64_t name = jc_enum_name(field);
  char *n = h2_utf8(name);
  char pat[32] = "HH";
  if (n != NULL) {
    if (strstr(n, "MINUTE")) strcpy(pat, "mm");
    else if (strstr(n, "SECOND")) strcpy(pat, "ss");
    else if (strstr(n, "YEAR")) strcpy(pat, "yyyy");
    else if (strstr(n, "MONTH")) strcpy(pat, "MM");
    else if (strstr(n, "DAY")) strcpy(pat, "dd");
    else if (strstr(n, "NANO")) strcpy(pat, "SSSSSSSSS");
    else if (strstr(n, "HOUR")) strcpy(pat, "HH");
  }
  if (width > 0 && width < (int32_t)sizeof(pat) && strchr("ymdHsS", pat[0]) != NULL) {
    int32_t len = width;
    for (int32_t i = 0; i < len && i < (int32_t)sizeof(pat) - 1; i++) pat[i] = pat[0];
    pat[len < (int32_t)sizeof(pat) ? len : (int32_t)sizeof(pat) - 1] = 0;
  }
  return jc_doc_dtfb_appendPattern(o, h2_str(pat));
}
int64_t jc_doc_dtfb_toFormatter(int64_t o, int64_t locale) {
  (void)locale;
  return jc_dtf_ofPattern(dtfb_pattern(o));
}
int64_t jc_doc_dtf_ofPattern_locale(int64_t pat, int64_t locale) {
  (void)locale;
  return jc_dtf_ofPattern(pat);
}
int64_t jc_doc_dtf_parse(int64_t fmt, int64_t text) {
  (void)fmt; (void)text;
  return h2_new("java/time/temporal/TemporalAccessor");
}

int64_t jc_doc_weekfields_of(int64_t locale) {
  (void)locale;
  static int64_t cached;
  if (cached == 0) cached = h2_new("java/time/temporal/WeekFields");
  return cached;
}
int64_t jc_doc_weekfields_firstDay(int64_t o) {
  (void)o;
  return jc_dow_of(6);
}
int32_t jc_doc_weekfields_minDays(int64_t o) { (void)o; return 1; }

/* ------------------------------------------------ collections / concurrent */

void jc_doc_hashset_init_if(int64_t o, int32_t cap, int64_t loadFactor) {
  (void)loadFactor;
  jc_hashset_init_cap(o, cap > 0 ? cap : 16);
}
void jc_doc_tlr_nextBytes(int64_t o, int64_t arr) {
  static uint64_t st = 0x2545F4914F6CDD1DULL;
  (void)o;
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) {
    st ^= st << 13; st ^= st >> 7; st ^= st << 17;
    ((int8_t *)a->data)[i] = (int8_t)(st & 0xff);
  }
}
int64_t jc_doc_chm_keySetView(int64_t m) { return jc_chm_keySet(m); }
int32_t jc_doc_set_removeIf(int64_t s, int64_t pred) {
  if (s == 0 || pred == 0) jc_throw_null();
  jc_class *pk = jc_class_of(pred);
  void *fn = jc_itab_lookup_opt(pk, jc_class_for_name("java/util/function/Predicate"),
                                "test", "(Ljava/lang/Object;)Z");
  if (fn == NULL) return 0;
  int64_t it = jc_set_iterator(s);
  int32_t changed = 0;
  while (jc_iter_hasNext(it)) {
    int64_t v = jc_iter_next(it);
    if (((int32_t (*)(int64_t, int64_t))fn)(pred, v)) {
      jc_set_remove(s, v);
      changed = 1;
    }
  }
  return changed;
}
int32_t jc_doc_lock_tryLock_timeout(int64_t o, int64_t timeout, int64_t unit) {
  (void)timeout; (void)unit;
  return jc_lock_tryLock(o);
}
int64_t jc_doc_rwlock_writeLock(int64_t o) { return jc_rwlock_writeLock(o); }
int64_t jc_doc_rwlock_readLock(int64_t o) { return jc_rwlock_readLock(o); }
int64_t jc_doc_matcher_appendReplacement(int64_t m, int64_t sb, int64_t repl) {
  (void)sb; (void)repl;
  return m;
}
int64_t jc_doc_matcher_appendTail(int64_t m, int64_t sb) {
  (void)m;
  return sb;
}

/* --------------------------------------------------------------- java.nio */

int64_t jc_doc_channels_newInputStream(int64_t ch) {
  (void)ch;
  return h2_new("java/io/InputStream");
}
int64_t jc_doc_channels_newOutputStream(int64_t ch) {
  (void)ch;
  return h2_new("java/io/OutputStream");
}
int64_t jc_doc_afc_open(int64_t path, int64_t opts, int64_t exec, int64_t attrs) {
  (void)path; (void)opts; (void)exec; (void)attrs;
  return h2_new("java/nio/channels/AsynchronousFileChannel");
}
int64_t jc_doc_files_getFileStore(int64_t path) {
  (void)path;
  return h2_new("java/nio/file/FileStore");
}

/* --------------------------------------------------------------- java.net */

void jc_doc_urlhandler_parseURL(int64_t h, int64_t url, int64_t spec, int32_t start, int32_t limit) {
  (void)h; (void)url; (void)spec; (void)start; (void)limit;
}
int64_t jc_doc_sslsf_createSocket0(int64_t o) {
  (void)o;
  return h2_new("java/net/Socket");
}

/* ---------------------------------------------------- misc JDK inherited */

void jc_doc_md_init_alg(int64_t o, int64_t alg) {
  (void)o; (void)alg;
}
void jc_doc_ckey_init(int64_t o, int64_t source) {
  if (o == 0) jc_throw_null();
  if (source == 0) source = h2_str("");
  jc_locale_set_ckey_source(o, source);
}
int64_t jc_doc_classloader_findSystemClass(int64_t loader, int64_t name) {
  (void)loader;
  return jc_reflect_forName(name);
}
void jc_doc_props_load_reader(int64_t o, int64_t reader) {
  if (o == 0 || reader == 0) jc_throw_null();
  int64_t sb = jc_sb_new();
  for (;;) {
    int32_t c = jc_reader_read1(reader);
    if (c < 0) break;
    jc_sb_append_char(sb, c);
  }
  int64_t text = jc_sb_to_string(sb);
  char *data = h2_utf8(text);
  if (data == NULL) return;
  char *line = data;
  while (*line) {
    char *end = line;
    while (*end && *end != '\n' && *end != '\r') end++;
    char save = *end;
    *end = 0;
    char *s = line;
    while (*s == ' ' || *s == '\t' || *s == '\f') s++;
    if (*s && *s != '#' && *s != '!') {
      char *sep = s;
      while (*sep && *sep != '=' && *sep != ':' && *sep != ' ' && *sep != '\t') sep++;
      char *ks = sep;
      *ks = 0;
      char *vs = sep;
      if (*vs == '=' || *vs == ':') vs++;
      while (*vs == ' ' || *vs == '\t') vs++;
      int64_t key = h2_str(s);
      int64_t val = h2_str(vs);
      jc_props_set(o, key, val);
    }
    if (!save) break;
    line = end + 1;
    if (save == '\r' && *line == '\n') line++;
  }
}

void jc_doc_timer_init_name(int64_t o, int64_t name, int32_t daemon) {
  (void)name;
  jc_jtimer_init(o, daemon);
}
