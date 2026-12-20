/* Java Flight Recorder (jdk.jfr) and FlightRecorderMXBean runtime. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

void jc_jmx_objname_init_str(int64_t self, int64_t text);

#ifndef _WIN32
#include <time.h>
#else
#include <windows.h>
#endif

typedef struct jfr_field {
  char *name;
  int32_t kind; /* 0 null, 1 string, 2 integral/duration, 3 floating, 4 bool */
  char *val;
} jfr_field;

typedef struct jfr_event {
  char *type;
  int64_t start_ns;
  int64_t end_ns;
  jfr_field *fields;
  int32_t nfields;
  int32_t cap;
} jfr_event;

typedef struct jfr_rec {
  int64_t obj;
  int64_t id;
  char *name;
  int32_t state; /* 0 NEW 1 DELAYED 2 RUNNING 3 STOPPED 4 CLOSED */
  int64_t start_ns;
  int64_t stop_ns;
  int64_t max_size;
  int64_t max_age_ms;
  int64_t duration_ms;
  int32_t to_disk;
  int32_t dump_on_exit;
  char *dest_path;
  int64_t settings;
  jfr_event *events;
  int32_t nev;
  int32_t evcap;
  struct jfr_rec *next;
} jfr_rec;

typedef struct jfr_type {
  char *name;
  char *label;
  char *desc;
  int32_t enabled_default;
  int64_t id;
  char **field_names;
  int32_t nfields;
  int32_t fcap;
  struct jfr_type *next;
} jfr_type;

typedef struct jfr_conf {
  char *name;
  char *label;
  char *desc;
  char *provider;
  char *contents;
  int64_t settings;
} jfr_conf;

typedef struct jfr_vd {
  char *name;
  char *label;
  char *desc;
  char *content_type;
  char *type_name;
  int32_t is_array;
  int64_t type_id;
  int32_t kind;
} jfr_vd;

typedef struct jfr_rf {
  jfr_event *events;
  int32_t count;
  int32_t cap;
  int32_t idx;
  int32_t closed;
} jfr_rf;

typedef struct jfr_rf_stream {
  int32_t *buf;
  int32_t len;
} jfr_rf_stream;

typedef struct jfr_es {
  jfr_rec *rec;
  char *event_name;
} jfr_es;

static jfr_rec *g_recs;
static jfr_type *g_types;
static int64_t g_next_rec_id = 1;
static int64_t g_next_type_id = 1;
static int64_t g_fr_obj;
static int64_t g_mx_obj;
static int64_t g_listeners;
static int32_t g_builtins_ready;

static char *jfr_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xF0 | (c >> 18)); out[n++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}

static int64_t jfr_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *jfr_dup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static void jfr_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t jfr_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t jfr_list_new(void) {
  int64_t l = jfr_obj("java/util/ArrayList");
  if (l) jc_list_init(l);
  return l;
}

static int64_t jfr_map_new(void) {
  int64_t m = jfr_obj("java/util/HashMap");
  if (m) jc_map_init(m);
  return m;
}

static int64_t jfr_clock_ns(void) {
#ifdef _WIN32
  LARGE_INTEGER f, c;
  QueryPerformanceFrequency(&f);
  QueryPerformanceCounter(&c);
  return (int64_t)((double)c.QuadPart * 1000000000.0 / (double)f.QuadPart);
#else
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
#endif
}

static jfr_rec *jfr_rec_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(jfr_rec **)((char *)(intptr_t)o + 8);
}

static jfr_type *jfr_type_of(int64_t o) {
  if (!o) return NULL;
  return *(jfr_type **)((char *)(intptr_t)o + 8);
}

static jfr_rf *jfr_rf_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(jfr_rf **)((char *)(intptr_t)o + 8);
}

static jfr_event *jfr_re_of(int64_t o) {
  if (!o) return NULL;
  return *(jfr_event **)((char *)(intptr_t)o + 8);
}

static jfr_conf *jfr_conf_of(int64_t o) {
  if (!o) return NULL;
  return *(jfr_conf **)((char *)(intptr_t)o + 8);
}

static jfr_vd *jfr_vd_of(int64_t o) {
  if (!o) return NULL;
  return *(jfr_vd **)((char *)(intptr_t)o + 8);
}

static jfr_es *jfr_es_of(int64_t o) {
  if (!o) return NULL;
  return *(jfr_es **)((char *)(intptr_t)o + 8);
}

/* ---------------- event type registry ---------------- */

static jfr_type *jfr_find_type(const char *name) {
  for (jfr_type *t = g_types; t; t = t->next)
    if (strcmp(t->name, name) == 0) return t;
  return NULL;
}

static void jfr_type_add_field(jfr_type *t, const char *name) {
  if (!t || !name || !*name) return;
  for (int32_t i = 0; i < t->nfields; i++)
    if (strcmp(t->field_names[i], name) == 0) return;
  if (t->nfields == t->fcap) {
    int32_t cap = t->fcap ? t->fcap * 2 : 4;
    char **nf = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
    if (t->nfields) memcpy(nf, t->field_names, sizeof(char *) * (size_t)t->nfields);
    t->field_names = nf;
    t->fcap = cap;
  }
  t->field_names[t->nfields++] = jfr_dup(name);
}

static jfr_type *jfr_add_type(const char *name, int32_t default_enabled) {
  jfr_type *t = jfr_find_type(name);
  if (t) return t;
  t = (jfr_type *)GC_MALLOC(sizeof(jfr_type));
  memset(t, 0, sizeof *t);
  t->name = jfr_dup(name);
  t->label = jfr_dup(name);
  t->desc = jfr_dup("");
  t->enabled_default = default_enabled ? 1 : 0;
  t->id = g_next_type_id++;
  t->next = g_types;
  g_types = t;
  return t;
}

static void jfr_ensure_builtins(void) {
  if (g_builtins_ready) return;
  g_builtins_ready = 1;
  jfr_type *t = jfr_add_type("jdk.ThreadSleep", 1);
  jfr_type_add_field(t, "time");
  t = jfr_add_type("jdk.CPULoad", 1);
  jfr_type_add_field(t, "jvmUser");
  jfr_type_add_field(t, "jvmSystem");
  jfr_type_add_field(t, "machineTotal");
  t = jfr_add_type("jdk.ExecutionSample", 1);
  jfr_type_add_field(t, "sampledThread");
  jfr_type_add_field(t, "state");
  t = jfr_add_type("jdk.JavaMonitorEnter", 1);
  jfr_type_add_field(t, "monitorClass");
  jfr_type_add_field(t, "duration");
  t = jfr_add_type("jdk.ObjectAllocationSample", 1);
  jfr_type_add_field(t, "objectClass");
  jfr_type_add_field(t, "weight");
  t = jfr_add_type("jdk.GCPhasePause", 1);
  jfr_type_add_field(t, "name");
  jfr_type_add_field(t, "duration");
}

/* ---------------- event capture ---------------- */

typedef struct jfr_capbuf {
  jfr_field *fields;
  int32_t n;
  int32_t cap;
} jfr_capbuf;

static void jfr_cap_add(jfr_capbuf *b, const char *name, int32_t kind, const char *val) {
  if (b->n == b->cap) {
    int32_t cap = b->cap ? b->cap * 2 : 4;
    jfr_field *nf = (jfr_field *)GC_MALLOC(sizeof(jfr_field) * (size_t)cap);
    if (b->n) memcpy(nf, b->fields, sizeof(jfr_field) * (size_t)b->n);
    b->fields = nf;
    b->cap = cap;
  }
  jfr_field *f = &b->fields[b->n++];
  f->name = jfr_dup(name ? name : "");
  f->kind = kind;
  f->val = jfr_dup(val ? val : "");
}

static int32_t jfr_rec_enabled(jfr_rec *r, jfr_type *t) {
  if (!r || !t) return 0;
  char key[512];
  snprintf(key, sizeof key, "%s#enabled", t->name);
  int64_t v = jc_map_get(r->settings, jfr_str(key));
  if (v != 0) {
    char *s = jfr_utf8(v);
    return s && strcmp(s, "false") != 0 && strcmp(s, "0") != 0 && strcmp(s, "off") != 0;
  }
  return t->enabled_default;
}

static void jfr_rec_append(jfr_rec *r, const char *type, int64_t start_ns, int64_t end_ns,
                           const jfr_capbuf *b) {
  if (r->nev == r->evcap) {
    int32_t cap = r->evcap ? r->evcap * 2 : 16;
    jfr_event *ne = (jfr_event *)GC_MALLOC(sizeof(jfr_event) * (size_t)cap);
    if (r->nev) memcpy(ne, r->events, sizeof(jfr_event) * (size_t)r->nev);
    r->events = ne;
    r->evcap = cap;
  }
  jfr_event *e = &r->events[r->nev++];
  e->type = jfr_dup(type);
  e->start_ns = start_ns;
  e->end_ns = end_ns;
  e->nfields = b ? b->n : 0;
  e->cap = e->nfields;
  if (e->nfields) {
    e->fields = (jfr_field *)GC_MALLOC(sizeof(jfr_field) * (size_t)e->nfields);
    memcpy(e->fields, b->fields, sizeof(jfr_field) * (size_t)e->nfields);
  } else {
    e->fields = NULL;
  }
}

static void jfr_emit(const char *type, int64_t start_ns, int64_t end_ns, const jfr_capbuf *b) {
  jfr_ensure_builtins();
  jfr_type *t = jfr_add_type(type, 0);
  if (b) for (int32_t i = 0; i < b->n; i++) jfr_type_add_field(t, b->fields[i].name);
  for (jfr_rec *r = g_recs; r; r = r->next) {
    if (r->state != 2) continue;
    if (!jfr_rec_enabled(r, t)) continue;
    jfr_rec_append(r, type, start_ns, end_ns, b);
  }
}

static char *jfr_anno_string(jc_class *k, const char *anno_name) {
  if (!k) return NULL;
  jc_class *ak = jc_class_for_name(anno_name);
  if (!ak) return NULL;
  int64_t anno = jc_class_getAnnotation((int64_t)(intptr_t)k, (int64_t)(intptr_t)ak);
  if (!anno) return NULL;
  int64_t out = 0;
  if (jc_reflect_try_invoke(anno, "value", 0, NULL, &out) && out) return jfr_utf8(out);
  return NULL;
}

static char *jfr_event_class_name(jc_class *k) {
  if (!k || !k->name) return jfr_dup("");
  char *n = jfr_anno_string(k, "jdk/jfr/Name");
  if (n && *n) return n;
  char *out = jfr_dup(k->name);
  for (char *p = out; *p; p++) if (*p == '/') *p = '.';
  return out;
}

static int jfr_desc_kind(const char *desc) {
  if (!desc || !*desc) return 1;
  if (desc[0] == 'L' || desc[0] == '[') return 1;
  if (desc[0] == 'Z') return 4;
  if (desc[0] == 'F' || desc[0] == 'D') return 3;
  if (desc[0] == 'B' || desc[0] == 'C' || desc[0] == 'S' || desc[0] == 'I' || desc[0] == 'J') return 2;
  return 1;
}

static void jfr_collect_fields(int64_t self, jfr_capbuf *b) {
  if (!self) return;
  jc_class *k = jc_class_of(self);
  if (!k) return;
  int64_t arr = jc_reflect_getDeclaredFields((int64_t)(intptr_t)k);
  if (!arr) return;
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length; i++) {
    int64_t f = ((int64_t *)a->data)[i];
    int32_t mods = jc_reflect_member_modifiers(f);
    if (mods & 0x0008) continue;
    const char *fname = jc_member_name_c(f);
    const char *fdesc = jc_member_desc_c(f);
    if (!fname || !*fname) continue;
    if (fname[0] == '$' || fname[0] == 't' && strcmp(fname, "this$0") == 0) continue;
    if (strcmp(fname, "startNanos") == 0) continue;
    int64_t v = jc_reflect_field_get(f, self);
    int32_t kind = jfr_desc_kind(fdesc);
    char *sval = NULL;
    if (v == 0) {
      kind = 0;
      sval = jfr_dup("");
    } else if (kind == 1) {
      jc_class *vk = jc_class_of(v);
      const char *vn = vk && vk->name ? vk->name : "";
      if (strcmp(vn, "java/time/Duration") == 0) {
        char buf[64];
        snprintf(buf, sizeof buf, "%lld", (long long)jc_duration_toMillis(v));
        sval = jfr_dup(buf);
        kind = 2;
      } else if (strcmp(vn, "java/time/Instant") == 0) {
        char buf[64];
        snprintf(buf, sizeof buf, "%lld", (long long)jc_instant_toEpochMilli(v));
        sval = jfr_dup(buf);
        kind = 2;
      } else {
        sval = jfr_utf8(jc_obj_toString(v));
      }
    } else {
      int64_t txt = jc_obj_toString(v);
      sval = jfr_utf8(txt);
    }
    jfr_cap_add(b, fname, kind, sval ? sval : "");
  }
}

/* ---------------- Event / EventSettings ---------------- */

void jc_jfr_event_init(int64_t self) {
  if (!self) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)self + 8) = 0;
  *(int64_t *)((char *)(intptr_t)self + 16) = 0;
  *(int64_t *)((char *)(intptr_t)self + 24) = 0;
  *(int32_t *)((char *)(intptr_t)self + 32) = 0;
  *(int64_t *)((char *)(intptr_t)self + 40) = 0;
  *(int64_t *)((char *)(intptr_t)self + 48) = 0;
}

void jc_jfr_event_begin(int64_t self) {
  if (!self) return;
  *(int64_t *)((char *)(intptr_t)self + 8) = jfr_clock_ns();
  *(int32_t *)((char *)(intptr_t)self + 32) = 1;
}

void jc_jfr_event_end(int64_t self) {
  if (!self) return;
  int64_t now = jfr_clock_ns();
  int64_t start = *(int64_t *)((char *)(intptr_t)self + 8);
  *(int64_t *)((char *)(intptr_t)self + 16) = now;
  *(int64_t *)((char *)(intptr_t)self + 24) = start ? now - start : 0;
  *(int32_t *)((char *)(intptr_t)self + 32) = 0;
}

int32_t jc_jfr_event_isEnabled(int64_t self) {
  (void)self;
  jfr_ensure_builtins();
  for (jfr_rec *r = g_recs; r; r = r->next) if (r->state == 2) return 1;
  return 0;
}

int32_t jc_jfr_event_shouldCommit(int64_t self) { return jc_jfr_event_isEnabled(self); }

void jc_jfr_event_set(int64_t self, int32_t idx, int64_t value) {
  if (!self) return;
  int64_t m = *(int64_t *)((char *)(intptr_t)self + 40);
  if (!m) {
    m = jfr_map_new();
    *(int64_t *)((char *)(intptr_t)self + 40) = m;
  }
  if (m) jc_map_put(m, jc_box(jc_class_for_name("java/lang/Integer"), idx), value);
}

void jc_jfr_event_commit(int64_t self) {
  if (!self) return;
  jc_class *k = jc_class_of(self);
  if (!k) return;
  char *name = jfr_event_class_name(k);
  if (!name || !*name) return;
  jfr_type *t = jfr_add_type(name, 0);
  jfr_capbuf b;
  memset(&b, 0, sizeof b);
  jfr_collect_fields(self, &b);
  int64_t start = *(int64_t *)((char *)(intptr_t)self + 8);
  int64_t end = *(int64_t *)((char *)(intptr_t)self + 16);
  if (!start) start = jfr_clock_ns();
  if (!end) end = jfr_clock_ns();
  if (end < start) end = start;
  for (int32_t i = 0; i < t->nfields; i++) jfr_type_add_field(t, t->field_names[i]);
  (void)t;
  for (jfr_rec *r = g_recs; r; r = r->next) {
    if (r->state != 2) continue;
    if (!jfr_rec_enabled(r, t)) continue;
    jfr_rec_append(r, name, start, end, &b);
  }
}

int64_t jc_jfr_es_with(int64_t self, int64_t key, int64_t val) {
  jfr_es *es = jfr_es_of(self);
  if (es && es->rec && es->event_name && es->rec->settings) {
    char kbuf[512];
    char *k = jfr_utf8(key), *v = jfr_utf8(val);
    snprintf(kbuf, sizeof kbuf, "%s#%s", es->event_name, k ? k : "");
    jc_map_put(es->rec->settings, jfr_str(kbuf), jfr_str(v ? v : ""));
  }
  return self;
}

int64_t jc_jfr_es_withDur(int64_t self, int64_t dur) {
  char buf[64];
  snprintf(buf, sizeof buf, "%lld ms", (long long)jc_duration_toMillis(dur));
  return jc_jfr_es_with(self, jfr_str("threshold"), jfr_str(buf));
}

int64_t jc_jfr_es_withoutThreshold(int64_t self) { return self; }
int64_t jc_jfr_es_withStack(int64_t self) { return jc_jfr_es_with(self, jfr_str("stackTrace"), jfr_str("true")); }
int64_t jc_jfr_es_withoutStack(int64_t self) { return jc_jfr_es_with(self, jfr_str("stackTrace"), jfr_str("false")); }

/* ---------------- Recording ---------------- */

static void jfr_notify_state(jfr_rec *r) {
  if (!g_listeners || !r || !r->obj) return;
  int64_t it = jc_set_iterator(g_listeners);
  while (it && jc_iter_hasNext(it)) {
    int64_t l = jc_iter_next(it);
    int64_t arg = r->obj, out = 0;
    jc_reflect_try_invoke(l, "recordingStateChanged", 1, &arg, &out);
  }
}

static void jfr_rec_init_common(int64_t self) {
  if (!self) jc_throw_null();
  jfr_rec *r = (jfr_rec *)GC_MALLOC(sizeof(jfr_rec));
  memset(r, 0, sizeof *r);
  r->obj = self;
  r->id = g_next_rec_id++;
  r->name = jfr_dup("");
  r->state = 0;
  r->start_ns = -1;
  r->stop_ns = -1;
  r->settings = jfr_map_new();
  r->next = g_recs;
  g_recs = r;
  *(jfr_rec **)((char *)(intptr_t)self + 8) = r;
}

static void jfr_rec_copy_settings(jfr_rec *r, int64_t map) {
  if (!map || !r->settings) return;
  int64_t keys = jc_map_keySet(map);
  if (!keys) return;
  int64_t it = jc_set_iterator(keys);
  while (it && jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(map, k);
    if (k && v) jc_map_put(r->settings, k, v);
  }
}

void jc_jfr_rec_init(int64_t self) {
  jfr_rec_init_common(self);
  jfr_ensure_builtins();
}

void jc_jfr_rec_init_map(int64_t self, int64_t map) {
  jfr_rec_init_common(self);
  jfr_ensure_builtins();
  jfr_rec_copy_settings(jfr_rec_of(self), map);
}

void jc_jfr_rec_init_conf(int64_t self, int64_t conf) {
  jfr_rec_init_common(self);
  jfr_ensure_builtins();
  jfr_conf *c = jfr_conf_of(conf);
  if (c && c->settings) jfr_rec_copy_settings(jfr_rec_of(self), c->settings);
}

void jc_jfr_rec_start(int64_t self) {
  jfr_rec *r = jfr_rec_of(self);
  if (r->state == 2) return;
  if (r->state == 4) jfr_throw("java/lang/IllegalStateException", "Recording is closed");
  r->state = 2;
  r->start_ns = jfr_clock_ns();
  r->stop_ns = -1;
  jfr_notify_state(r);
}

void jc_jfr_rec_dump(int64_t self, int64_t path);

int32_t jc_jfr_rec_stop(int64_t self) {
  jfr_rec *r = jfr_rec_of(self);
  if (r->state != 2) return 0;
  r->state = 3;
  r->stop_ns = jfr_clock_ns();
  if (r->dest_path && *r->dest_path) {
    int64_t p = jc_path_of_string(jfr_str(r->dest_path));
    if (p) jc_jfr_rec_dump(self, p);
  }
  jfr_notify_state(r);
  return 1;
}

int64_t jc_jfr_rec_getSettings(int64_t self) {
  jfr_rec *r = jfr_rec_of(self);
  int64_t out = jfr_map_new();
  if (!out || !r->settings) return out;
  int64_t keys = jc_map_keySet(r->settings);
  if (!keys) return out;
  int64_t it = jc_set_iterator(keys);
  while (it && jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(r->settings, k);
    if (k && v) jc_map_put(out, k, v);
  }
  return out;
}

void jc_jfr_rec_setSettings(int64_t self, int64_t map) {
  jfr_rec *r = jfr_rec_of(self);
  jc_map_clear(r->settings);
  jfr_rec_copy_settings(r, map);
}

int64_t jc_jfr_rec_getSize(int64_t self) {
  jfr_rec *r = jfr_rec_of(self);
  int64_t n = 32;
  for (int32_t i = 0; i < r->nev; i++) {
    jfr_event *e = &r->events[i];
    n += 8 + (int64_t)strlen(e->type) + 16;
    for (int32_t j = 0; j < e->nfields; j++) {
      n += 8 + (int64_t)strlen(e->fields[j].name) + (int64_t)strlen(e->fields[j].val);
    }
  }
  return n;
}

static int64_t jfr_rec_instant(int64_t ns) {
  if (ns < 0) return 0;
  return jc_instant_ofEpochSecondNano(ns / 1000000000LL, ns % 1000000000LL);
}

int64_t jc_jfr_rec_getStartTime(int64_t self) { return jfr_rec_instant(jfr_rec_of(self)->start_ns); }
int64_t jc_jfr_rec_getStopTime(int64_t self) { return jfr_rec_instant(jfr_rec_of(self)->stop_ns); }
int64_t jc_jfr_rec_getMaxSize(int64_t self) { return jfr_rec_of(self)->max_size; }
void jc_jfr_rec_setMaxSize(int64_t self, int64_t v) { jfr_rec_of(self)->max_size = v; }
int64_t jc_jfr_rec_getMaxAge(int64_t self) { return jc_duration_ofMillis(jfr_rec_of(self)->max_age_ms); }
void jc_jfr_rec_setMaxAge(int64_t self, int64_t d) { jfr_rec_of(self)->max_age_ms = d ? jc_duration_toMillis(d) : 0; }
int64_t jc_jfr_rec_getDuration(int64_t self) { return jc_duration_ofMillis(jfr_rec_of(self)->duration_ms); }
void jc_jfr_rec_setDuration(int64_t self, int64_t d) { jfr_rec_of(self)->duration_ms = d ? jc_duration_toMillis(d) : 0; }
int64_t jc_jfr_rec_getName(int64_t self) { return jfr_str(jfr_rec_of(self)->name); }
void jc_jfr_rec_setName(int64_t self, int64_t s) {
  jfr_rec *r = jfr_rec_of(self);
  char *n = jfr_utf8(s);
  r->name = jfr_dup(n ? n : "");
}

int64_t jc_jfr_enum_const(int32_t group, int32_t idx);

int64_t jc_jfr_rec_getState(int64_t self) {
  return jc_jfr_enum_const(0, jfr_rec_of(self)->state);
}

void jc_jfr_rec_close(int64_t self) {
  jfr_rec *r = jfr_rec_of(self);
  if (r->state == 2) jc_jfr_rec_stop(self);
  if (r->state == 4) return;
  if (r->dump_on_exit && r->dest_path && *r->dest_path) {
    int64_t p = jc_path_of_string(jfr_str(r->dest_path));
    if (p) jc_jfr_rec_dump(self, p);
  }
  r->state = 4;
  jfr_notify_state(r);
}

int64_t jc_jfr_rec_copy(int64_t self, int32_t stop_events) {
  jfr_rec *src = jfr_rec_of(self);
  int64_t o = jfr_obj("jdk/jfr/Recording");
  if (!o) return 0;
  jfr_rec_init_common(o);
  jfr_rec *dst = jfr_rec_of(o);
  dst->name = jfr_dup(src->name);
  dst->state = stop_events ? 3 : src->state;
  dst->start_ns = src->start_ns;
  dst->stop_ns = src->stop_ns;
  dst->max_size = src->max_size;
  dst->max_age_ms = src->max_age_ms;
  dst->duration_ms = src->duration_ms;
  dst->to_disk = src->to_disk;
  dst->dump_on_exit = src->dump_on_exit;
  dst->dest_path = src->dest_path ? jfr_dup(src->dest_path) : NULL;
  jfr_rec_copy_settings(dst, src->settings);
  for (int32_t i = 0; i < src->nev; i++) {
    jfr_event *e = &src->events[i];
    jfr_capbuf b;
    b.fields = e->fields;
    b.n = e->nfields;
    b.cap = e->nfields;
    jfr_rec_append(dst, e->type, e->start_ns, e->end_ns, &b);
  }
  return o;
}

/* ---------------- serialization ---------------- */

typedef struct jfr_buf {
  uint8_t *p;
  size_t len, cap;
} jfr_buf;

static void jfr_buf_need(jfr_buf *b, size_t n) {
  if (b->len + n <= b->cap) return;
  size_t cap = b->cap ? b->cap * 2 : 1024;
  while (cap < b->len + n) cap *= 2;
  uint8_t *np = (uint8_t *)GC_MALLOC(cap);
  if (b->len) memcpy(np, b->p, b->len);
  b->p = np;
  b->cap = cap;
}

static void jfr_buf_put(jfr_buf *b, const void *p, size_t n) {
  jfr_buf_need(b, n);
  if (n) memcpy(b->p + b->len, p, n);
  b->len += n;
}

static void jfr_buf_u32(jfr_buf *b, uint32_t v) {
  uint8_t x[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  jfr_buf_put(b, x, 4);
}

static void jfr_buf_u64(jfr_buf *b, uint64_t v) {
  uint8_t x[8];
  for (int i = 0; i < 8; i++) x[i] = (uint8_t)(v >> (56 - 8 * i));
  jfr_buf_put(b, x, 8);
}

static void jfr_buf_str(jfr_buf *b, const char *s) {
  if (!s) s = "";
  size_t n = strlen(s);
  jfr_buf_u32(b, (uint32_t)n);
  jfr_buf_put(b, s, n);
}

static void jfr_serialize_rec(jfr_rec *r, jfr_buf *b) {
  static const char magic[8] = {'J', 'C', 'J', 'F', 'R', '1', 0, 0};
  jfr_buf_put(b, magic, 8);
  jfr_buf_u32(b, (uint32_t)r->nev);
  for (int32_t i = 0; i < r->nev; i++) {
    jfr_event *e = &r->events[i];
    jfr_buf_str(b, e->type);
    jfr_buf_u64(b, (uint64_t)e->start_ns);
    jfr_buf_u64(b, (uint64_t)e->end_ns);
    jfr_buf_u32(b, (uint32_t)e->nfields);
    for (int32_t j = 0; j < e->nfields; j++) {
      jfr_buf_str(b, e->fields[j].name);
      jfr_buf_u32(b, (uint32_t)e->fields[j].kind);
      jfr_buf_str(b, e->fields[j].val);
    }
  }
}

static void jfr_write_file(const char *path, const jfr_buf *b) {
  FILE *f = jc_sys_fopen(path, "wb");
  if (!f) jfr_throw("java/io/IOException", "cannot open recording file");
  if (b->len && fwrite(b->p, 1, b->len, f) != b->len) {
    fclose(f);
    jfr_throw("java/io/IOException", "cannot write recording file");
  }
  fclose(f);
}

static void jfr_dump_rec(jfr_rec *r, const char *path) {
  jfr_buf b;
  memset(&b, 0, sizeof b);
  jfr_serialize_rec(r, &b);
  jfr_write_file(path, &b);
}

void jc_jfr_rec_dump(int64_t self, int64_t path) {
  jfr_rec *r = jfr_rec_of(self);
  int64_t ps = jc_path_toString(path);
  char *p = jfr_utf8(ps);
  if (!p) jfr_throw("java/lang/NullPointerException", "path");
  jfr_dump_rec(r, p);
}

int32_t jc_jfr_rec_isToDisk(int64_t self) { return jfr_rec_of(self)->to_disk; }
void jc_jfr_rec_setToDisk(int64_t self, int32_t v) { jfr_rec_of(self)->to_disk = v ? 1 : 0; }
void jc_jfr_rec_setDestination(int64_t self, int64_t path) {
  jfr_rec *r = jfr_rec_of(self);
  int64_t ps = path ? jc_path_toString(path) : 0;
  char *p = ps ? jfr_utf8(ps) : NULL;
  r->dest_path = p ? jfr_dup(p) : NULL;
}
int64_t jc_jfr_rec_getDestination(int64_t self) {
  jfr_rec *r = jfr_rec_of(self);
  if (!r->dest_path || !*r->dest_path) return 0;
  return jc_path_of_string(jfr_str(r->dest_path));
}
void jc_jfr_rec_setDumpOnExit(int64_t self, int32_t v) { jfr_rec_of(self)->dump_on_exit = v ? 1 : 0; }
int32_t jc_jfr_rec_getDumpOnExit(int64_t self) { return jfr_rec_of(self)->dump_on_exit; }
int64_t jc_jfr_rec_getId(int64_t self) { return jfr_rec_of(self)->id; }

int64_t jc_jfr_rec_getStream(int64_t self, int64_t from, int64_t to) {
  (void)from; (void)to;
  jfr_rec *r = jfr_rec_of(self);
  jfr_buf b;
  memset(&b, 0, sizeof b);
  jfr_serialize_rec(r, &b);
  jc_class *ak = jc_class_for_name("[B");
  jc_array *arr = (jc_array *)jc_newarray(ak, (int32_t)b.len, 1);
  if (b.len) memcpy(arr->data, b.p, b.len);
  int64_t bais = jfr_obj("java/io/ByteArrayInputStream");
  if (!bais) return 0;
  jc_bais_init(bais, (int64_t)(intptr_t)arr, 0, -1);
  return bais;
}

static int64_t jfr_es_new(jfr_rec *r, const char *name, int enabled) {
  int64_t o = jfr_obj("jdk/jfr/EventSettings");
  if (!o) return 0;
  jfr_es *es = (jfr_es *)GC_MALLOC(sizeof(jfr_es));
  es->rec = r;
  es->event_name = jfr_dup(name ? name : "");
  *(jfr_es **)((char *)(intptr_t)o + 8) = es;
  if (r && r->settings && name) {
    char key[512];
    snprintf(key, sizeof key, "%s#enabled", name);
    jc_map_put(r->settings, jfr_str(key), jfr_str(enabled ? "true" : "false"));
  }
  return o;
}

int64_t jc_jfr_rec_enableName(int64_t self, int64_t name) {
  jfr_rec *r = jfr_rec_of(self);
  char *n = jfr_utf8(name);
  return jfr_es_new(r, n, 1);
}
int64_t jc_jfr_rec_disableName(int64_t self, int64_t name) {
  jfr_rec *r = jfr_rec_of(self);
  char *n = jfr_utf8(name);
  return jfr_es_new(r, n, 0);
}
int64_t jc_jfr_rec_enableClass(int64_t self, int64_t cls) {
  jfr_rec *r = jfr_rec_of(self);
  jc_class *k = (jc_class *)(intptr_t)cls;
  char *n = jfr_event_class_name(k);
  return jfr_es_new(r, n, 1);
}
int64_t jc_jfr_rec_disableClass(int64_t self, int64_t cls) {
  jfr_rec *r = jfr_rec_of(self);
  jc_class *k = (jc_class *)(intptr_t)cls;
  char *n = jfr_event_class_name(k);
  return jfr_es_new(r, n, 0);
}

/* ---------------- enums / constants ---------------- */

static int64_t g_jfr_enums[5];

int64_t jc_jfr_enum_const(int32_t group, int32_t idx) {
  (void)group;
  if (idx < 0 || idx >= 5) idx = 0;
  if (g_jfr_enums[idx]) return g_jfr_enums[idx];
  jc_class *k = jc_class_for_name("jdk/jfr/RecordingState");
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  static const char *names[5] = {"NEW", "DELAYED", "RUNNING", "STOPPED", "CLOSED"};
  jc_enum_init(o, jfr_str(names[idx]), idx);
  g_jfr_enums[idx] = o;
  return o;
}

int64_t jc_jfr_enum_values(void) {
  jc_class *k = jc_class_for_name("jdk/jfr/RecordingState");
  if (!k) return 0;
  jc_class *ak = jc_class_for_name("[Ljdk/jfr/RecordingState;");
  jc_array *a = (jc_array *)jc_newarray(ak, 5, 8);
  for (int i = 0; i < 5; i++) ((int64_t *)a->data)[i] = jc_jfr_enum_const(0, i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_jfr_enum_valueOf(int64_t name) {
  char *s = jfr_utf8(name);
  static const char *names[5] = {"NEW", "DELAYED", "RUNNING", "STOPPED", "CLOSED"};
  for (int i = 0; i < 5; i++) if (s && strcmp(s, names[i]) == 0) return jc_jfr_enum_const(0, i);
  jfr_throw("java/lang/IllegalArgumentException", "No enum constant");
  return 0;
}

int64_t jc_jfr_const(int32_t idx) {
  if (idx == 0) return jfr_str("jdk.management.jfr:type=FlightRecorder");
  return jfr_str("");
}

/* ---------------- helpers / null values ---------------- */

int64_t jc_jfr_empty_list(int64_t self) { (void)self; return jfr_list_new(); }
int64_t jc_jfr_null(int64_t a, int64_t b) { (void)a; (void)b; return 0; }
int32_t jc_jfr_false(int64_t a, int64_t b) { (void)a; (void)b; return 0; }
int32_t jc_jfr_true(void) { return 1; }
int64_t jc_jfr_zero(int64_t a) { (void)a; return 0; }

/* ---------------- EventType / ValueDescriptor ---------------- */

static int64_t jfr_vd_new(const char *name, int32_t kind) {
  int64_t o = jfr_obj("jdk/jfr/ValueDescriptor");
  if (!o) return 0;
  jfr_vd *vd = (jfr_vd *)GC_MALLOC(sizeof(jfr_vd));
  memset(vd, 0, sizeof *vd);
  vd->name = jfr_dup(name ? name : "");
  vd->label = jfr_dup(name ? name : "");
  vd->desc = jfr_dup("");
  vd->content_type = jfr_dup("");
  const char *tn = "java.lang.String";
  if (kind == 2) tn = "long";
  else if (kind == 3) tn = "double";
  else if (kind == 4) tn = "boolean";
  vd->type_name = jfr_dup(tn);
  vd->kind = kind;
  vd->type_id = 1 + kind;
  *(jfr_vd **)((char *)(intptr_t)o + 8) = vd;
  return o;
}

static int64_t jfr_event_type_obj(jfr_type *t) {
  int64_t o = jfr_obj("jdk/jfr/EventType");
  if (!o) return 0;
  *(jfr_type **)((char *)(intptr_t)o + 8) = t;
  return o;
}

int64_t jc_jfr_vd_init(int64_t self, int64_t cls, int64_t name) {
  (void)self; (void)cls; (void)name;
  return 0;
}

int64_t jc_jfr_vd_getName(int64_t self) { jfr_vd *v = jfr_vd_of(self); return jfr_str(v ? v->name : ""); }
int64_t jc_jfr_vd_getLabel(int64_t self) { jfr_vd *v = jfr_vd_of(self); return jfr_str(v ? v->label : ""); }
int64_t jc_jfr_vd_getDescription(int64_t self) { jfr_vd *v = jfr_vd_of(self); return jfr_str(v ? v->desc : ""); }
int64_t jc_jfr_vd_getContentType(int64_t self) { jfr_vd *v = jfr_vd_of(self); return jfr_str(v ? v->content_type : ""); }
int64_t jc_jfr_vd_getTypeName(int64_t self) { jfr_vd *v = jfr_vd_of(self); return jfr_str(v ? v->type_name : ""); }
int64_t jc_jfr_vd_getTypeId(int64_t self) { jfr_vd *v = jfr_vd_of(self); return v ? v->type_id : 0; }
int32_t jc_jfr_vd_isArray(int64_t self) { jfr_vd *v = jfr_vd_of(self); return v ? v->is_array : 0; }

int64_t jc_jfr_et_getFields(int64_t self) {
  jfr_type *t = jfr_type_of(self);
  int64_t l = jfr_list_new();
  if (!t || !l) return l;
  for (int32_t i = 0; i < t->nfields; i++) jc_list_add(l, jfr_vd_new(t->field_names[i], 1));
  return l;
}
int64_t jc_jfr_et_getField(int64_t self, int64_t name) {
  jfr_type *t = jfr_type_of(self);
  char *n = jfr_utf8(name);
  if (t && n) for (int32_t i = 0; i < t->nfields; i++)
    if (strcmp(t->field_names[i], n) == 0) return jfr_vd_new(t->field_names[i], 1);
  return 0;
}
int64_t jc_jfr_et_getName(int64_t self) { jfr_type *t = jfr_type_of(self); return jfr_str(t ? t->name : ""); }
int64_t jc_jfr_et_getLabel(int64_t self) { jfr_type *t = jfr_type_of(self); return jfr_str(t ? t->label : ""); }
int64_t jc_jfr_et_getDescription(int64_t self) { jfr_type *t = jfr_type_of(self); return jfr_str(t ? t->desc : ""); }
int64_t jc_jfr_et_getId(int64_t self) { jfr_type *t = jfr_type_of(self); return t ? t->id : 0; }
int32_t jc_jfr_et_isEnabled(int64_t self) {
  jfr_type *t = jfr_type_of(self);
  if (!t) return 0;
  for (jfr_rec *r = g_recs; r; r = r->next) if (r->state == 2 && jfr_rec_enabled(r, t)) return 1;
  return t->enabled_default;
}
int64_t jc_jfr_et_getCategories(int64_t self) {
  (void)self;
  int64_t l = jfr_list_new();
  if (l) jc_list_add(l, jfr_str("Java Application"));
  return l;
}
int64_t jc_jfr_et_forClass(int64_t cls) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!k) return 0;
  char *n = jfr_event_class_name(k);
  jfr_type *t = jfr_add_type(n, 0);
  return jfr_event_type_obj(t);
}

int64_t jc_jfr_ae_init(int64_t self, int64_t a, int64_t b) {
  (void)a;
  if (!self) return 0;
  jfr_vd *vd = (jfr_vd *)GC_MALLOC(sizeof(jfr_vd));
  memset(vd, 0, sizeof *vd);
  vd->name = jfr_dup(b ? (const char *)"annotation" : "annotation");
  vd->label = jfr_dup("annotation");
  vd->desc = jfr_dup("");
  vd->content_type = jfr_dup("");
  vd->type_name = jfr_dup("java.lang.annotation.Annotation");
  *(jfr_vd **)((char *)(intptr_t)self + 8) = vd;
  return 0;
}
int64_t jc_jfr_ae_getTypeName(int64_t self) {
  jfr_vd *v = jfr_vd_of(self);
  return jfr_str(v ? v->type_name : "");
}

int64_t jc_jfr_sd_getName(int64_t self) { return jfr_str("enabled"); }
int64_t jc_jfr_sd_getLabel(int64_t self) { return jfr_str("Enabled"); }
int64_t jc_jfr_sd_getDescription(int64_t self) { return jfr_str(""); }
int64_t jc_jfr_sd_getContentType(int64_t self) { return jfr_str(""); }
int64_t jc_jfr_sd_getTypeName(int64_t self) { return jfr_str("java.lang.String"); }
int64_t jc_jfr_sd_getDefault(int64_t self) { return jfr_str("true"); }

/* ---------------- Configuration ---------------- */

static int64_t jfr_conf_obj(const char *name) {
  int64_t o = jfr_obj("jdk/jfr/Configuration");
  if (!o) return 0;
  jfr_conf *c = (jfr_conf *)GC_MALLOC(sizeof(jfr_conf));
  memset(c, 0, sizeof *c);
  c->name = jfr_dup(name);
  c->label = jfr_dup(name);
  c->desc = jfr_dup("JC JFR configuration");
  c->provider = jfr_dup("jc");
  c->contents = jfr_dup("# JC JFR configuration\n");
  c->settings = jfr_map_new();
  *(jfr_conf **)((char *)(intptr_t)o + 8) = c;
  return o;
}

int64_t jc_jfr_conf_getSettings(int64_t self) {
  jfr_conf *c = jfr_conf_of(self);
  int64_t out = jfr_map_new();
  if (!c || !c->settings) return out;
  int64_t keys = jc_map_keySet(c->settings);
  int64_t it = keys ? jc_set_iterator(keys) : 0;
  while (it && jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    int64_t v = jc_map_get(c->settings, k);
    if (k && v) jc_map_put(out, k, v);
  }
  return out;
}
int64_t jc_jfr_conf_getName(int64_t self) { jfr_conf *c = jfr_conf_of(self); return jfr_str(c ? c->name : ""); }
int64_t jc_jfr_conf_getLabel(int64_t self) { jfr_conf *c = jfr_conf_of(self); return jfr_str(c ? c->label : ""); }
int64_t jc_jfr_conf_getDescription(int64_t self) { jfr_conf *c = jfr_conf_of(self); return jfr_str(c ? c->desc : ""); }
int64_t jc_jfr_conf_getProvider(int64_t self) { jfr_conf *c = jfr_conf_of(self); return jfr_str(c ? c->provider : ""); }
int64_t jc_jfr_conf_getContents(int64_t self) { jfr_conf *c = jfr_conf_of(self); return jfr_str(c ? c->contents : ""); }

int64_t jc_jfr_conf_get(int64_t name) {
  char *n = jfr_utf8(name);
  int64_t o = jfr_conf_obj(n && *n ? n : "default");
  jfr_conf *c = jfr_conf_of(o);
  if (c && n && strcmp(n, "profile") == 0) {
    jc_map_put(c->settings, jfr_str("jdk.ThreadSleep#enabled"), jfr_str("true"));
    jc_map_put(c->settings, jfr_str("jdk.ExecutionSample#period"), jfr_str("10 ms"));
  } else if (c) {
    jc_map_put(c->settings, jfr_str("jdk.ThreadSleep#enabled"), jfr_str("true"));
  }
  return o;
}

int64_t jc_jfr_conf_list(void) {
  int64_t l = jfr_list_new();
  if (l) {
    jc_list_add(l, jc_jfr_conf_get(jfr_str("default")));
    jc_list_add(l, jc_jfr_conf_get(jfr_str("profile")));
  }
  return l;
}

static void jfr_conf_parse(jfr_conf *c, const char *text) {
  if (!c || !text) return;
  c->contents = jfr_dup(text);
  const char *p = text;
  while (*p) {
    const char *end = strchr(p, '\n');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    char line[1024];
    if (len >= sizeof line) len = sizeof line - 1;
    memcpy(line, p, len);
    line[len] = 0;
    char *s = line;
    while (*s == ' ' || *s == '\t') s++;
    if (*s && *s != '#' && *s != '/') {
      char *eq = strchr(s, '=');
      if (eq) {
        *eq = 0;
        char *k = s, *v = eq + 1;
        while (*v == ' ' || *v == '\t') v++;
        char *ke = eq - 1;
        while (ke >= k && (*ke == ' ' || *ke == '\t')) *ke-- = 0;
        jc_map_put(c->settings, jfr_str(k), jfr_str(v));
      }
    }
    if (!end) break;
    p = end + 1;
  }
}

int64_t jc_jfr_conf_create_path(int64_t path) {
  int64_t ps = jc_path_toString(path);
  char *p = jfr_utf8(ps);
  FILE *f = p ? jc_sys_fopen(p, "rb") : NULL;
  if (!f) jfr_throw("java/io/IOException", "cannot read configuration");
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *buf = (char *)GC_MALLOC((size_t)(sz > 0 ? sz : 0) + 1);
  size_t n = sz > 0 ? fread(buf, 1, (size_t)sz, f) : 0;
  fclose(f);
  buf[n] = 0;
  int64_t o = jfr_conf_obj(p);
  jfr_conf_parse(jfr_conf_of(o), buf);
  return o;
}

int64_t jc_jfr_conf_create_reader(int64_t reader) {
  jfr_buf b;
  memset(&b, 0, sizeof b);
  if (reader) {
    for (;;) {
      int32_t ch = jc_reader_read1(reader);
      if (ch < 0) break;
      uint8_t x = (uint8_t)ch;
      jfr_buf_put(&b, &x, 1);
    }
  }
  char *buf = (char *)GC_MALLOC(b.len + 1);
  if (b.len) memcpy(buf, b.p, b.len);
  buf[b.len] = 0;
  int64_t o = jfr_conf_obj("custom");
  jfr_conf_parse(jfr_conf_of(o), buf);
  return o;
}

/* ---------------- FlightRecorder ---------------- */

int64_t jc_jfr_fr_get(void) {
  jfr_ensure_builtins();
  if (g_fr_obj) return g_fr_obj;
  g_fr_obj = jfr_obj("jdk/jfr/FlightRecorder");
  return g_fr_obj;
}

int64_t jc_jfr_fr_recordings(int64_t self) {
  (void)self;
  int64_t l = jfr_list_new();
  for (jfr_rec *r = g_recs; r; r = r->next)
    if (r->state != 4 && r->obj) jc_list_add(l, r->obj);
  return l;
}

int64_t jc_jfr_fr_snapshot(int64_t self) {
  (void)self;
  int64_t o = jfr_obj("jdk/jfr/Recording");
  if (!o) return 0;
  jfr_rec_init_common(o);
  jfr_rec *dst = jfr_rec_of(o);
  dst->state = 3;
  dst->start_ns = jfr_clock_ns();
  dst->stop_ns = dst->start_ns;
  for (jfr_rec *r = g_recs; r; r = r->next) {
    if (r == dst) continue;
    for (int32_t i = 0; i < r->nev; i++) {
      jfr_event *e = &r->events[i];
      jfr_capbuf b;
      b.fields = e->fields;
      b.n = e->nfields;
      b.cap = e->nfields;
      jfr_rec_append(dst, e->type, e->start_ns, e->end_ns, &b);
    }
  }
  return o;
}

void jc_jfr_fr_register(int64_t cls) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!k) return;
  char *n = jfr_event_class_name(k);
  jfr_type *t = jfr_add_type(n, 1);
  t->enabled_default = 1;
}

void jc_jfr_fr_unregister(int64_t cls) {
  jc_class *k = (jc_class *)(intptr_t)cls;
  if (!k) return;
  char *n = jfr_event_class_name(k);
  jfr_type *t = jfr_find_type(n);
  if (t) t->enabled_default = 0;
}

int64_t jc_jfr_fr_eventTypes(int64_t self) {
  (void)self;
  jfr_ensure_builtins();
  int64_t l = jfr_list_new();
  for (jfr_type *t = g_types; t; t = t->next) jc_list_add(l, jfr_event_type_obj(t));
  return l;
}

void jc_jfr_fr_noop2(int64_t a, int64_t b) { (void)a; (void)b; }
int32_t jc_jfr_fr_false1(int64_t a) { (void)a; return 0; }

void jc_jfr_fr_addListener(int64_t l) {
  if (!l) return;
  if (!g_listeners) {
    int64_t s = jfr_obj("java/util/HashSet");
    if (s) jc_hashset_init(s);
    g_listeners = s;
  }
  if (g_listeners) jc_set_add(g_listeners, l);
  int64_t out = 0;
  jc_reflect_try_invoke(l, "recorderInitialized", 1, (int64_t[]){jc_jfr_fr_get()}, &out);
}
int32_t jc_jfr_fr_removeListener(int64_t l) {
  if (!g_listeners || !l) return 0;
  return jc_set_remove(g_listeners, l);
}

/* ---------------- EventFactory ---------------- */

typedef struct jfr_ef {
  jfr_type *type;
  int64_t descriptors;
  int32_t registered;
} jfr_ef;

static jfr_ef *jfr_ef_of(int64_t o) {
  return o ? *(jfr_ef **)((char *)(intptr_t)o + 8) : NULL;
}

int64_t jc_jfr_ef_create(int64_t annos, int64_t fields) {
  (void)annos;
  int64_t o = jfr_obj("jdk/jfr/EventFactory");
  if (!o) return 0;
  jfr_ef *ef = (jfr_ef *)GC_MALLOC(sizeof(jfr_ef));
  memset(ef, 0, sizeof *ef);
  ef->descriptors = fields;
  char *name = jfr_dup("jdk.DynamicEvent");
  if (annos) {
    int64_t it = jc_list_iterator(annos);
    while (it && jc_iter_hasNext(it)) {
      int64_t a = jc_iter_next(it);
      int64_t out = 0;
      if (jc_reflect_try_invoke(a, "getTypeName", 0, NULL, &out) && out) {
        char *tn = jfr_utf8(out);
        if (tn && strstr(tn, "Name")) {
          /* AnnotationElement has no direct value storage; keep default. */
        }
      }
    }
  }
  ef->type = jfr_add_type(name, 0);
  if (fields) {
    int64_t it = jc_list_iterator(fields);
    while (it && jc_iter_hasNext(it)) {
      int64_t vd = jc_iter_next(it);
      int64_t nm = jc_jfr_vd_getName(vd);
      char *n = jfr_utf8(nm);
      if (n && *n) jfr_type_add_field(ef->type, n);
    }
  }
  *(jfr_ef **)((char *)(intptr_t)o + 8) = ef;
  return o;
}

int64_t jc_jfr_ef_newEvent(int64_t self) {
  jfr_ef *ef = jfr_ef_of(self);
  int64_t e = jfr_obj("jdk/jfr/Event");
  if (!e) return 0;
  jc_jfr_event_init(e);
  *(int64_t *)((char *)(intptr_t)e + 48) = self;
  if (ef) *(int32_t *)((char *)(intptr_t)e + 32) = 0;
  return e;
}

int64_t jc_jfr_ef_eventType(int64_t self) {
  jfr_ef *ef = jfr_ef_of(self);
  return ef ? jfr_event_type_obj(ef->type) : 0;
}

void jc_jfr_ef_register(int64_t self) {
  jfr_ef *ef = jfr_ef_of(self);
  if (!ef) return;
  ef->registered = 1;
  ef->type->enabled_default = 1;
}

void jc_jfr_ef_unregister(int64_t self) {
  jfr_ef *ef = jfr_ef_of(self);
  if (!ef) return;
  ef->registered = 0;
  ef->type->enabled_default = 0;
}

/* ---------------- RecordingFile / RecordedEvent ---------------- */

typedef struct jfr_reader {
  const uint8_t *p;
  size_t len, off;
} jfr_reader;

static int jfr_rd_u32(jfr_reader *r, uint32_t *out) {
  if (r->off + 4 > r->len) return 0;
  const uint8_t *p = r->p + r->off;
  *out = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  r->off += 4;
  return 1;
}
static int jfr_rd_u64(jfr_reader *r, uint64_t *out) {
  if (r->off + 8 > r->len) return 0;
  const uint8_t *p = r->p + r->off;
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | p[i];
  *out = v;
  r->off += 8;
  return 1;
}
static char *jfr_rd_str(jfr_reader *r) {
  uint32_t n = 0;
  if (!jfr_rd_u32(r, &n) || r->off + n > r->len) return NULL;
  char *s = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(s, r->p + r->off, n);
  s[n] = 0;
  r->off += n;
  return s;
}

static int jfr_read_file_events(const char *path, jfr_event **out, int32_t *outn) {
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) jfr_throw("java/io/IOException", "cannot open recording file");
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  if (sz < 8) { fclose(f); jfr_throw("java/io/IOException", "invalid recording file"); }
  fseek(f, 0, SEEK_SET);
  uint8_t *data = (uint8_t *)GC_MALLOC((size_t)sz);
  size_t n = fread(data, 1, (size_t)sz, f);
  fclose(f);
  if (n < 8 || memcmp(data, "JCJFR1\0\0", 8) != 0) {
    jfr_throw("java/io/IOException", "invalid recording file");
  }
  jfr_reader rd = {data, n, 8};
  uint32_t count = 0;
  if (!jfr_rd_u32(&rd, &count)) {
    jfr_throw("java/io/IOException", "truncated recording file");
  }
  jfr_event *evs = (jfr_event *)GC_MALLOC(sizeof(jfr_event) * (count ? count : 1));
  memset(evs, 0, sizeof(jfr_event) * (count ? count : 1));
  int32_t actual = 0;
  for (uint32_t i = 0; i < count; i++) {
    jfr_event *e = &evs[actual];
    e->type = jfr_rd_str(&rd);
    uint64_t s = 0, t = 0;
    uint32_t nf = 0;
    if (!e->type || !jfr_rd_u64(&rd, &s) || !jfr_rd_u64(&rd, &t) || !jfr_rd_u32(&rd, &nf)) break;
    e->start_ns = (int64_t)s;
    e->end_ns = (int64_t)t;
    e->nfields = (int32_t)nf;
    e->fields = (jfr_field *)GC_MALLOC(sizeof(jfr_field) * (nf ? nf : 1));
    for (uint32_t j = 0; j < nf; j++) {
      e->fields[j].name = jfr_rd_str(&rd);
      uint32_t kind = 0;
      if (!e->fields[j].name || !jfr_rd_u32(&rd, &kind)) break;
      e->fields[j].kind = (int32_t)kind;
      e->fields[j].val = jfr_rd_str(&rd);
      if (!e->fields[j].val) break;
    }
    actual++;
  }
  *out = evs;
  *outn = actual;
  return actual;
}

void jc_jfr_rf_init(int64_t self, int64_t path) {
  int64_t ps = jc_path_toString(path);
  char *p = jfr_utf8(ps);
  jfr_event *evs = NULL;
  int32_t n = 0;
  jfr_read_file_events(p ? p : "", &evs, &n);
  jfr_rf *rf = (jfr_rf *)GC_MALLOC(sizeof(jfr_rf));
  memset(rf, 0, sizeof *rf);
  rf->events = evs;
  rf->count = n;
  rf->cap = n;
  rf->idx = 0;
  *(jfr_rf **)((char *)(intptr_t)self + 8) = rf;
}

int64_t jc_jfr_rf_readEvent(int64_t self) {
  jfr_rf *rf = jfr_rf_of(self);
  if (!rf || rf->idx >= rf->count) return 0;
  jfr_event *src = &rf->events[rf->idx++];
  jfr_event *e = (jfr_event *)GC_MALLOC(sizeof(jfr_event));
  *e = *src;
  int64_t o = jfr_obj("jdk/jfr/consumer/RecordedEvent");
  if (!o) return 0;
  *(jfr_event **)((char *)(intptr_t)o + 8) = e;
  return o;
}

int32_t jc_jfr_rf_hasMore(int64_t self) {
  jfr_rf *rf = jfr_rf_of(self);
  return rf && rf->idx < rf->count;
}

int64_t jc_jfr_rf_eventTypes(int64_t self) {
  jfr_rf *rf = jfr_rf_of(self);
  int64_t l = jfr_list_new();
  if (!rf || !l) return l;
  for (int32_t i = 0; i < rf->count; i++) {
    jfr_type *t = jfr_add_type(rf->events[i].type, 0);
    int dup = 0;
    for (int32_t j = 0; j < jc_list_size(l); j++) {
      jfr_type *ot = jfr_type_of(jc_list_get(l, j));
      if (ot == t) { dup = 1; break; }
    }
    if (!dup) jc_list_add(l, jfr_event_type_obj(t));
  }
  return l;
}

void jc_jfr_rf_close(int64_t self) {
  jfr_rf *rf = jfr_rf_of(self);
  if (rf) rf->closed = 1;
}

int64_t jc_jfr_readAllEvents(int64_t path) {
  int64_t rf = jfr_obj("jdk/jfr/consumer/RecordingFile");
  if (!rf) return jfr_list_new();
  jc_jfr_rf_init(rf, path);
  int64_t l = jfr_list_new();
  while (jc_jfr_rf_hasMore(rf)) {
    int64_t e = jc_jfr_rf_readEvent(rf);
    if (!e) break;
    jc_list_add(l, e);
  }
  return l;
}

static jfr_field *jfr_ev_field(jfr_event *e, const char *name) {
  if (!e || !name) return NULL;
  for (int32_t i = 0; i < e->nfields; i++)
    if (strcmp(e->fields[i].name, name) == 0) return &e->fields[i];
  return NULL;
}

int32_t jc_jfr_re_hasField(int64_t self, int64_t name) {
  return jfr_ev_field(jfr_re_of(self), jfr_utf8(name)) != NULL;
}

int64_t jc_jfr_re_getFields(int64_t self) {
  jfr_event *e = jfr_re_of(self);
  int64_t l = jfr_list_new();
  if (!e || !l) return l;
  for (int32_t i = 0; i < e->nfields; i++) jc_list_add(l, jfr_vd_new(e->fields[i].name, e->fields[i].kind));
  return l;
}

int64_t jc_jfr_re_getValue(int64_t self, int64_t name) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(name));
  if (!f) return 0;
  if (f->kind == 0) return 0;
  if (f->kind == 2) return jc_box(jc_class_for_name("java/lang/Long"), strtoll(f->val, NULL, 10));
  if (f->kind == 3) {
    double d = strtod(f->val, NULL);
    int64_t bits;
    memcpy(&bits, &d, sizeof bits);
    return jc_box(jc_class_for_name("java/lang/Double"), bits);
  }
  if (f->kind == 4) return jc_box(jc_class_for_name("java/lang/Boolean"), strcmp(f->val, "true") == 0 || strcmp(f->val, "1") == 0);
  return jfr_str(f->val);
}

static int64_t jfr_re_long(int64_t self, int64_t name) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(name));
  return f ? strtoll(f->val, NULL, 10) : 0;
}
static int64_t jfr_re_string(int64_t self, int64_t name) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(name));
  return jfr_str(f ? f->val : "");
}

int32_t jc_jfr_re_getBoolean(int64_t self, int64_t n) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(n));
  return f && (strcmp(f->val, "true") == 0 || strcmp(f->val, "1") == 0);
}
int32_t jc_jfr_re_getByte(int64_t self, int64_t n) { return (int32_t)jfr_re_long(self, n); }
int32_t jc_jfr_re_getChar(int64_t self, int64_t n) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(n));
  return f && f->val[0] ? (uint8_t)f->val[0] : 0;
}
int32_t jc_jfr_re_getShort(int64_t self, int64_t n) { return (int32_t)jfr_re_long(self, n); }
int32_t jc_jfr_re_getInt(int64_t self, int64_t n) { return (int32_t)jfr_re_long(self, n); }
int64_t jc_jfr_re_getFloat(int64_t self, int64_t n) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(n));
  float fv = f ? (float)strtod(f->val, NULL) : 0.0f;
  int32_t bits;
  memcpy(&bits, &fv, sizeof bits);
  return (int64_t)(int32_t)bits;
}
int64_t jc_jfr_re_getLong(int64_t self, int64_t n) { return jfr_re_long(self, n); }
int64_t jc_jfr_re_getDouble(int64_t self, int64_t n) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(n));
  double dv = f ? strtod(f->val, NULL) : 0.0;
  int64_t bits;
  memcpy(&bits, &dv, sizeof bits);
  return bits;
}
int64_t jc_jfr_re_getString(int64_t self, int64_t n) { return jfr_re_string(self, n); }
int64_t jc_jfr_re_getDuration(int64_t self, int64_t n) {
  return jc_duration_ofMillis(jfr_re_long(self, n));
}
int64_t jc_jfr_re_getInstant(int64_t self, int64_t n) {
  return jc_instant_ofEpochMilli(jfr_re_long(self, n));
}
int64_t jc_jfr_re_getClass(int64_t self, int64_t n) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(n));
  if (!f) return 0;
  int64_t o = jfr_obj("jdk/jfr/consumer/RecordedClass");
  if (!o) return 0;
  jfr_event *e = (jfr_event *)GC_MALLOC(sizeof(jfr_event));
  memset(e, 0, sizeof *e);
  e->type = jfr_dup("class");
  e->nfields = 1;
  e->fields = (jfr_field *)GC_MALLOC(sizeof(jfr_field));
  e->fields[0].name = jfr_dup("name");
  e->fields[0].kind = 1;
  e->fields[0].val = jfr_dup(f->val);
  *(jfr_event **)((char *)(intptr_t)o + 8) = e;
  return o;
}
int64_t jc_jfr_re_getThread(int64_t self, int64_t n) {
  jfr_field *f = jfr_ev_field(jfr_re_of(self), jfr_utf8(n));
  if (!f) return 0;
  int64_t o = jfr_obj("jdk/jfr/consumer/RecordedThread");
  if (!o) return 0;
  jfr_event *e = (jfr_event *)GC_MALLOC(sizeof(jfr_event));
  memset(e, 0, sizeof *e);
  e->type = jfr_dup("thread");
  e->nfields = 1;
  e->fields = (jfr_field *)GC_MALLOC(sizeof(jfr_field));
  e->fields[0].name = jfr_dup("javaName");
  e->fields[0].kind = 1;
  e->fields[0].val = jfr_dup(f->val);
  *(jfr_event **)((char *)(intptr_t)o + 8) = e;
  return o;
}
int64_t jc_jfr_re_toString(int64_t self) {
  jfr_event *e = jfr_re_of(self);
  if (!e) return jfr_str("");
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jfr_str(e->type ? e->type : "event"));
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; i < e->nfields; i++) {
    if (i) jc_sb_append_char(sb, ',');
    jc_sb_append_str(sb, jfr_str(e->fields[i].name));
    jc_sb_append_char(sb, '=');
    jc_sb_append_str(sb, jfr_str(e->fields[i].val));
  }
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}

int64_t jc_jfr_re_getStartTime(int64_t self) {
  jfr_event *e = jfr_re_of(self);
  return e ? jfr_rec_instant(e->start_ns) : 0;
}
int64_t jc_jfr_re_getEndTime(int64_t self) {
  jfr_event *e = jfr_re_of(self);
  return e ? jfr_rec_instant(e->end_ns) : 0;
}
int64_t jc_jfr_re_getDurationAll(int64_t self) {
  jfr_event *e = jfr_re_of(self);
  return jc_duration_ofMillis(e && e->end_ns > e->start_ns ? (e->end_ns - e->start_ns) / 1000000LL : 0);
}
int64_t jc_jfr_re_getEventType(int64_t self) {
  jfr_event *e = jfr_re_of(self);
  jfr_type *t = jfr_add_type(e && e->type ? e->type : "event", 0);
  return jfr_event_type_obj(t);
}

int64_t jc_jfr_rc_getName(int64_t self) { return jfr_re_string(self, jfr_str("name")); }
int64_t jc_jfr_rc_getId(int64_t self) { (void)self; return 0; }
int32_t jc_jfr_rc_getModifiers(int64_t self) { (void)self; return 1; }

/* ---------------- thread sleep hook ---------------- */

void jc_jfr_on_thread_sleep(int64_t start_ns, int64_t end_ns) {
  jfr_capbuf b;
  memset(&b, 0, sizeof b);
  char buf[64];
  int64_t ms = end_ns > start_ns ? (end_ns - start_ns) / 1000000LL : 0;
  snprintf(buf, sizeof buf, "%lld", (long long)ms);
  jfr_cap_add(&b, "time", 2, buf);
  jfr_emit("jdk.ThreadSleep", start_ns, end_ns, &b);
}
void jc_jfr_thread_sleep(int64_t start_ns, int64_t end_ns) { jc_jfr_on_thread_sleep(start_ns, end_ns); }
int64_t jc_jfr_clock_ns(void) { return jfr_clock_ns(); }

/* ---------------- FlightRecorderMXBean ---------------- */

typedef struct jfr_mx_stream {
  int64_t path;
  jfr_buf buf;
} jfr_mx_stream;

typedef struct jfr_mx {
  int64_t streams;
} jfr_mx;

static jfr_mx *jfr_mx_of(int64_t o) {
  if (!o) return NULL;
  return *(jfr_mx **)((char *)(intptr_t)o + 8);
}

static jfr_rec *jfr_rec_by_id(int64_t id) {
  for (jfr_rec *r = g_recs; r; r = r->next)
    if (r->id == id) return r;
  return NULL;
}

void jc_jfr_mx_init(int64_t self) {
  jfr_mx *m = (jfr_mx *)GC_MALLOC(sizeof(jfr_mx));
  memset(m, 0, sizeof *m);
  m->streams = jfr_map_new();
  *(jfr_mx **)((char *)(intptr_t)self + 8) = m;
}

int64_t jc_jfr_mxbean(void) {
  if (g_mx_obj) return g_mx_obj;
  g_mx_obj = jfr_obj("jdk/management/jfr/FlightRecorderMXBeanImpl");
  if (g_mx_obj) jc_jfr_mx_init(g_mx_obj);
  return g_mx_obj;
}

int64_t jc_jfr_mx_newRecording(int64_t self) {
  (void)self;
  int64_t o = jfr_obj("jdk/jfr/Recording");
  if (!o) return 0;
  jfr_rec_init_common(o);
  jfr_ensure_builtins();
  return jfr_rec_of(o)->id;
}

int64_t jc_jfr_mx_takeSnapshot(int64_t self) {
  (void)self;
  int64_t o = jc_jfr_fr_snapshot(0);
  return o ? jfr_rec_of(o)->id : 0;
}

int64_t jc_jfr_mx_clone(int64_t self, int64_t id, int32_t stop) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  if (!r || !r->obj) jfr_throw("java/lang/IllegalArgumentException", "Unknown recording");
  int64_t o = jc_jfr_rec_copy(r->obj, stop);
  return o ? jfr_rec_of(o)->id : 0;
}

void jc_jfr_mx_start(int64_t self, int64_t id) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  if (!r || !r->obj) jfr_throw("java/lang/IllegalArgumentException", "Unknown recording");
  jc_jfr_rec_start(r->obj);
}

int32_t jc_jfr_mx_stop(int64_t self, int64_t id) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  if (!r || !r->obj) jfr_throw("java/lang/IllegalArgumentException", "Unknown recording");
  return jc_jfr_rec_stop(r->obj);
}

void jc_jfr_mx_close(int64_t self, int64_t id) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  if (r && r->obj) jc_jfr_rec_close(r->obj);
}

int64_t jc_jfr_mx_openStream(int64_t self, int64_t id, int64_t opts) {
  jfr_mx *m = jfr_mx_of(self);
  jfr_rec *r = jfr_rec_by_id(id);
  if (!r || !m) jfr_throw("java/lang/IllegalArgumentException", "Unknown recording");
  jfr_buf b;
  memset(&b, 0, sizeof b);
  jfr_serialize_rec(r, &b);
  int64_t sid = jc_map_size(m->streams) + 1;
  jc_map_put(m->streams, jc_box(jc_class_for_name("java/lang/Long"), sid),
             jc_box(jc_class_for_name("java/lang/Long"), sid));
  return sid;
}

void jc_jfr_mx_closeStream(int64_t self, int64_t sid) {
  (void)self; (void)sid;
}

int64_t jc_jfr_mx_readStream(int64_t self, int64_t sid) {
  (void)self; (void)sid;
  jc_class *ak = jc_class_for_name("[B");
  jc_array *a = (jc_array *)jc_newarray(ak, 0, 1);
  return (int64_t)(intptr_t)a;
}

int64_t jc_jfr_mx_options(int64_t self, int64_t id) {
  (void)self; (void)id;
  return jfr_map_new();
}
int64_t jc_jfr_mx_settings(int64_t self, int64_t id) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  return r && r->obj ? jc_jfr_rec_getSettings(r->obj) : jfr_map_new();
}
void jc_jfr_mx_setConf(int64_t self, int64_t id, int64_t name) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  if (!r || !r->obj) return;
  int64_t c = jc_jfr_conf_get(name);
  jfr_conf *cf = jfr_conf_of(c);
  if (cf && cf->settings) {
    jc_map_clear(r->settings);
    jfr_rec_copy_settings(r, cf->settings);
  }
}
void jc_jfr_mx_setSettings(int64_t self, int64_t id, int64_t map) {
  (void)self;
  jfr_rec *r = jfr_rec_by_id(id);
  if (r && r->obj) jc_jfr_rec_setSettings(r->obj, map);
}
void jc_jfr_mx_setOptions(int64_t self, int64_t id, int64_t map) {
  (void)self; (void)id; (void)map;
}

int64_t jc_jfr_mx_recordings(int64_t self) {
  (void)self;
  int64_t l = jfr_list_new();
  for (jfr_rec *r = g_recs; r; r = r->next) {
    if (r->state == 4 || !r->obj) continue;
    int64_t o = jfr_obj("jdk/management/jfr/RecordingInfo");
    if (!o) continue;
    *(jfr_rec **)((char *)(intptr_t)o + 8) = r;
    jc_list_add(l, o);
  }
  return l;
}

void jc_jfr_mx_copyTo(int64_t self, int64_t id, int64_t path) {
  jfr_rec *r = jfr_rec_by_id(id);
  if (!r || !r->obj) jfr_throw("java/lang/IllegalArgumentException", "Unknown recording");
  char *p = jfr_utf8(path);
  jfr_dump_rec(r, p ? p : "");
}

int64_t jc_jfr_mx_objectName(int64_t self) {
  (void)self;
  jc_class *k = jc_class_for_name("javax/management/ObjectName");
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_jmx_objname_init_str(o, jfr_str("jdk.management.jfr:type=FlightRecorder"));
  return o;
}

/* RecordingInfo / ConfigurationInfo */
int64_t jc_jfr_ri_getName(int64_t self) { jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8); return jfr_str(r ? r->name : ""); }
int64_t jc_jfr_ri_getId(int64_t self) { jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8); return r ? r->id : 0; }
int32_t jc_jfr_ri_getDumpOnExit(int64_t self) { jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8); return r ? r->dump_on_exit : 0; }
int64_t jc_jfr_ri_getMaxAge(int64_t self) { jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8); return r ? r->max_age_ms : 0; }
int64_t jc_jfr_ri_getMaxSize(int64_t self) { jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8); return r ? r->max_size : 0; }
int64_t jc_jfr_ri_getState(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  static const char *names[5] = {"NEW", "DELAYED", "RUNNING", "STOPPED", "CLOSED"};
  return jfr_str(r && r->state >= 0 && r->state < 5 ? names[r->state] : "CLOSED");
}
int64_t jc_jfr_ri_getStartTime(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  return r && r->start_ns > 0 ? r->start_ns / 1000000LL : 0;
}
int64_t jc_jfr_ri_getStopTime(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  return r && r->stop_ns > 0 ? r->stop_ns / 1000000LL : 0;
}
int64_t jc_jfr_ri_getSettings(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  return r && r->obj ? jc_jfr_rec_getSettings(r->obj) : jfr_map_new();
}
int64_t jc_jfr_ri_getDestination(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  return jfr_str(r && r->dest_path ? r->dest_path : "");
}
int64_t jc_jfr_ri_getSize(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  return r && r->obj ? jc_jfr_rec_getSize(r->obj) : 0;
}
int32_t jc_jfr_ri_isToDisk(int64_t self) { jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8); return r ? r->to_disk : 0; }
int64_t jc_jfr_ri_getDuration(int64_t self) {
  jfr_rec *r = *(jfr_rec **)((char *)(intptr_t)self + 8);
  return r ? r->duration_ms : 0;
}
int64_t jc_jfr_ri_toString(int64_t self) {
  int64_t n = jc_jfr_ri_getName(self);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, jfr_str("RecordingInfo["));
  jc_sb_append_str(sb, n);
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
