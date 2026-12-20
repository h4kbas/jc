/* Remaining JDK tooling modules: jvmstat, JLine, JVMCI, JConsole and
 * Serviceability Agent compatible surfaces. */
#include "jc.h"
#include "jc_tooling_data.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <process.h>
#include <direct.h>
#define JDK_GETPID() _getpid()
#else
#include <unistd.h>
#define JDK_GETPID() getpid()
#endif

extern int64_t jc_mgmt_runtime_uptime(int64_t s);
extern int64_t jc_uri_getScheme(int64_t);
extern int64_t jc_uri_getRawSchemeSpecificPart(int64_t);
extern int64_t jc_uri_getUserInfo(int64_t);
extern int64_t jc_uri_getHost(int64_t);
extern int64_t jc_uri_getAuthority(int64_t);
extern int64_t jc_uri_getPath(int64_t);
extern int64_t jc_uri_getQuery(int64_t);
extern int64_t jc_uri_getFragment(int64_t);
extern int32_t jc_uri_getPort(int64_t);
extern int64_t jc_uri_toString(int64_t);
extern int64_t jc_uri_parse_new(int64_t);
extern int32_t jc_uri_hashCode(int64_t);
extern int32_t jc_uri_equals(int64_t, int64_t);

/* ---------------------------------------------------------------- helpers */

static int64_t t_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *t_utf8(int64_t s) {
  if (!s) return NULL;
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

static char *t_dup(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *t_cstr(int64_t s) {
  char *u = t_utf8(s);
  return u ? u : t_dup("");
}

static void t_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}

static int64_t t_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t t_list_new(void) {
  int64_t o = t_obj("java/util/ArrayList");
  if (o) jc_list_init(o);
  return o;
}

static int64_t t_map_new(void) {
  int64_t o = t_obj("java/util/HashMap");
  if (o) jc_map_init(o);
  return o;
}

static int64_t t_set_new(void) {
  int64_t o = t_obj("java/util/HashSet");
  if (o) jc_hashset_init(o);
  return o;
}

static int64_t t_box_int(int32_t v) { return jc_box(jc_class_for_name("java/lang/Integer"), v); }
static int64_t t_box_long(int64_t v) { return jc_box(jc_class_for_name("java/lang/Long"), v); }
static int64_t t_box_bool(int32_t v) { return jc_box(jc_class_for_name("java/lang/Boolean"), v ? 1 : 0); }

static int32_t t_array_len(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }

static int64_t t_array_get(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  if (arr->elem_size == 8) return *(int64_t *)(arr->data + (size_t)i * 8);
  if (arr->elem_size == 4) return (int64_t)*(int32_t *)(arr->data + (size_t)i * 4);
  if (arr->elem_size == 2) return (int64_t)*(uint16_t *)(arr->data + (size_t)i * 2);
  return (int64_t)*(uint8_t *)(arr->data + (size_t)i);
}

static int64_t t_array_new(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("[Ljava/lang/Object;");
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static void t_array_set_ref(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i >= 0 && i < arr->length) *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size) = v;
}

/* ------------------------------------------------------------- enum table */

static int64_t g_tool_enum_cache[1024];
static int64_t g_tool_string_cache[512];

int64_t jc_tools_enum_const(int32_t group, int32_t idx) {
  const int ngroups = (int)(sizeof(jc_tool_enum_counts) / sizeof(jc_tool_enum_counts[0]));
  if (group < 0 || group >= ngroups) return 0;
  int count = jc_tool_enum_counts[group];
  if (idx < 0 || idx >= count) idx = 0;
  int off = jc_tool_enum_offsets[group] + idx;
  if (off >= 0 && off < (int)(sizeof(g_tool_enum_cache) / sizeof(g_tool_enum_cache[0])) && g_tool_enum_cache[off])
    return g_tool_enum_cache[off];
  jc_class *k = jc_class_for_name(jc_tool_enum_classes[group]);
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum_init(o, t_str(jc_tool_enum_names[off]), idx);
  if (off >= 0 && off < (int)(sizeof(g_tool_enum_cache) / sizeof(g_tool_enum_cache[0])))
    g_tool_enum_cache[off] = o;
  return o;
}

int64_t jc_tools_enum_values(int32_t group) {
  const int ngroups = (int)(sizeof(jc_tool_enum_counts) / sizeof(jc_tool_enum_counts[0]));
  if (group < 0 || group >= ngroups) return 0;
  int count = jc_tool_enum_counts[group];
  char arrname[512];
  snprintf(arrname, sizeof arrname, "[L%s;", jc_tool_enum_classes[group]);
  jc_class *ak = jc_class_for_name(arrname);
  if (!ak) return 0;
  int64_t a = (int64_t)(intptr_t)jc_newarray(ak, count, 8);
  for (int i = 0; i < count; i++) t_array_set_ref(a, i, jc_tools_enum_const(group, i));
  return a;
}

int64_t jc_tools_enum_valueOf(int64_t name, int32_t group) {
  const int ngroups = (int)(sizeof(jc_tool_enum_counts) / sizeof(jc_tool_enum_counts[0]));
  if (group < 0 || group >= ngroups) return 0;
  int count = jc_tool_enum_counts[group];
  int off = jc_tool_enum_offsets[group];
  char *s = t_cstr(name);
  for (int i = 0; i < count; i++) {
    if (strcmp(s, jc_tool_enum_names[off + i]) == 0) return jc_tools_enum_const(group, i);
  }
  t_throw("java/lang/IllegalArgumentException", "No enum constant");
  return 0;
}

int64_t jc_tools_const_string(int32_t id) {
  if (id < 0 || id >= jc_tool_string_count) return t_str("");
  if (g_tool_string_cache[id]) return g_tool_string_cache[id];
  int64_t s = t_str(jc_tool_strings[id]);
  g_tool_string_cache[id] = s;
  return s;
}

int64_t jc_tools_const_obj(int32_t id) { (void)id; return 0; }

/* -------------------------------------------------------------- exceptions */

void jc_tools_ex_init0(int64_t self) { jc_throwable_init(self, 0); }
void jc_tools_ex_init(int64_t self, int64_t msg) { jc_throwable_init(self, msg); }
void jc_tools_ex_init_cause(int64_t self, int64_t msg, int64_t cause) { jc_throwable_init_cause(self, msg, cause); }
void jc_tools_ex_init_cause_only(int64_t self, int64_t cause) { jc_throwable_init_cause_only(self, cause); }

void jc_tools_noop0(void) {}
void jc_tools_noop1(int64_t a) { (void)a; }
void jc_tools_noop2(int64_t a, int64_t b) { (void)a; (void)b; }
void jc_tools_noop4(int64_t a, int64_t b, int64_t c, int64_t d) { (void)a; (void)b; (void)c; (void)d; }
int32_t jc_tools_true0(void) { return 1; }
int32_t jc_tools_true1(int64_t a) { (void)a; return 1; }
int32_t jc_tools_true2(int64_t a, int64_t b) { (void)a; (void)b; return 1; }
int32_t jc_tools_true3(int64_t a, int64_t b, int64_t c) { (void)a; (void)b; (void)c; return 1; }
int32_t jc_tools_false0(void) { return 0; }
int32_t jc_tools_false1(int64_t a) { (void)a; return 0; }
int32_t jc_tools_false1obj(int64_t a) { (void)a; return 0; }
int32_t jc_tools_zero1(int64_t a) { (void)a; return 0; }
int32_t jc_tools_eight1(int64_t a) { (void)a; return 8; }
int32_t jc_tools_five1(int64_t a) { (void)a; return 5; }
int32_t jc_tools_identity1(int64_t a) { return (int32_t)(a ^ (a >> 32)); }
int32_t jc_tools_identityInt(int64_t a) { return (int32_t)(a ^ (a >> 32)); }

/* ============================================================== jvmstat */

static int64_t g_units_consts[7];
static int64_t g_var_consts[4];

int64_t jc_jvmstat_units_const(int32_t id) {
  if (id < 0 || id > 6) id = 0;
  if (g_units_consts[id]) return g_units_consts[id];
  int64_t o = t_obj("sun/jvmstat/monitor/Units");
  if (o) *(int32_t *)((char *)(intptr_t)o + 8) = id;
  g_units_consts[id] = o;
  return o;
}

int64_t jc_jvmstat_variability_const(int32_t id) {
  if (id < 0 || id > 3) id = 0;
  if (g_var_consts[id]) return g_var_consts[id];
  int64_t o = t_obj("sun/jvmstat/monitor/Variability");
  if (o) *(int32_t *)((char *)(intptr_t)o + 8) = id;
  g_var_consts[id] = o;
  return o;
}

static int32_t jstat_units_id(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 8) : 0; }
static int32_t jstat_var_id(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 8) : 0; }

int32_t jc_jvmstat_units_intValue(int64_t self) { return jstat_units_id(self); }
int64_t jc_jvmstat_units_toString(int64_t self) {
  static const char *names[7] = {"Invalid", "None", "Bytes", "Ticks", "Events", "String", "Hertz"};
  int id = jstat_units_id(self);
  if (id < 0 || id > 6) id = 0;
  return t_str(names[id]);
}
int32_t jc_jvmstat_variability_intValue(int64_t self) { return jstat_var_id(self); }
int64_t jc_jvmstat_variability_toString(int64_t self) {
  static const char *names[4] = {"Invalid", "Constant", "Monotonic", "Variable"};
  int id = jstat_var_id(self);
  if (id < 0 || id > 3) id = 0;
  return t_str(names[id]);
}

/* Identifier objects: VmIdentifier has URI@8 and localId@16; HostIdentifier URI@8. */
static int is_all_digits(const char *s) {
  if (!s || !*s) return 0;
  for (; *s; s++) if (*s < '0' || *s > '9') return 0;
  return 1;
}

static char *jstat_normalize_spec(const char *in, int is_vm) {
  (void)is_vm;
  if (!in) in = "";
  if (strstr(in, "://") != NULL || strncmp(in, "//", 2) == 0 || strchr(in, '/') != NULL)
    return t_dup(in);
  const char *colon = strchr(in, ':');
  if (colon != NULL) {
    size_t n = (size_t)(colon - in) + 3 + strlen(colon + 1) + 1;
    char *out = (char *)GC_MALLOC(n);
    snprintf(out, n, "%.*s://%s", (int)(colon - in), in, colon + 1);
    return out;
  }
  size_t n = strlen(in) + 3;
  char *out = (char *)GC_MALLOC(n);
  snprintf(out, n, "//%s", in);
  return out;
}

static int32_t jstat_local_id_from_uri(int64_t uri) {
  int64_t path = jc_uri_getPath(uri);
  int64_t host = jc_uri_getHost(uri);
  char *ps = path ? t_cstr(path) : t_dup("");
  char *hs = host ? t_cstr(host) : t_dup("");
  int32_t id = -1;
  if (ps && *ps) {
    const char *base = strrchr(ps, '/');
    base = base ? base + 1 : ps;
    if (is_all_digits(base)) id = (int32_t)strtol(base, NULL, 10);
  } else if (is_all_digits(hs)) {
    id = (int32_t)strtol(hs, NULL, 10);
  }
  return id;
}

static void jstat_id_init_uri(int64_t self, int64_t uri, int is_vm) {
  *(int64_t *)((char *)(intptr_t)self + 8) = uri;
  if (is_vm) *(int32_t *)((char *)(intptr_t)self + 16) = jstat_local_id_from_uri(uri);
}

void jc_jvmstat_vmid_init_str(int64_t self, int64_t spec) {
  char *s = t_cstr(spec);
  char *norm = jstat_normalize_spec(s, 1);
  int64_t uri = jc_uri_parse_new(t_str(norm));
  jstat_id_init_uri(self, uri, 1);
}

void jc_jvmstat_vmid_init_uri(int64_t self, int64_t uri) {
  if (!uri) { t_throw("java/lang/NullPointerException", "uri"); return; }
  jstat_id_init_uri(self, uri, 1);
}

void jc_jvmstat_hostid_init_str(int64_t self, int64_t spec) {
  char *s = t_cstr(spec);
  char *norm = jstat_normalize_spec(s, 0);
  int64_t uri = jc_uri_parse_new(t_str(norm));
  jstat_id_init_uri(self, uri, 0);
}

void jc_jvmstat_hostid_init5(int64_t self, int64_t scheme, int64_t authority, int64_t path, int64_t query, int64_t frag) {
  char buf[4096];
  char *sc = t_cstr(scheme);
  char *au = t_cstr(authority);
  char *pa = t_cstr(path);
  char *qu = t_cstr(query);
  char *fr = t_cstr(frag);
  snprintf(buf, sizeof buf, "%s://%s%s%s%s", sc, au, pa, qu[0] ? "?" : "", qu);
  if (fr[0]) {
    size_t n = strlen(buf);
    snprintf(buf + n, sizeof buf - n, "#%s", fr);
  }
  int64_t uri = jc_uri_parse_new(t_str(buf));
  jstat_id_init_uri(self, uri, 0);
}

void jc_jvmstat_hostid_init_vm(int64_t self, int64_t vm) {
  if (!vm) { t_throw("java/lang/NullPointerException", "vmId"); return; }
  int64_t uri = *(int64_t *)((char *)(intptr_t)vm + 8);
  jstat_id_init_uri(self, uri, 0);
}

int64_t jc_jvmstat_vmid_hostId(int64_t self) {
  int64_t h = t_obj("sun/jvmstat/monitor/HostIdentifier");
  if (h) jstat_id_init_uri(h, *(int64_t *)((char *)(intptr_t)self + 8), 0);
  return h;
}

int64_t jc_jvmstat_hostid_resolve(int64_t self, int64_t vm) {
  (void)self;
  return vm;
}

static int64_t jstat_uri_of(int64_t self) { return self ? *(int64_t *)((char *)(intptr_t)self + 8) : 0; }
int64_t jc_jvmstat_id_scheme(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getScheme(u) : 0; }
int64_t jc_jvmstat_id_ssp(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getRawSchemeSpecificPart(u) : 0; }
int64_t jc_jvmstat_id_userInfo(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getUserInfo(u) : 0; }
int64_t jc_jvmstat_id_host(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getHost(u) : 0; }
int64_t jc_jvmstat_id_authority(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getAuthority(u) : 0; }
int64_t jc_jvmstat_id_path(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getPath(u) : 0; }
int64_t jc_jvmstat_id_query(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getQuery(u) : 0; }
int64_t jc_jvmstat_id_fragment(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getFragment(u) : 0; }
int64_t jc_jvmstat_id_uri(int64_t self) { return jstat_uri_of(self); }
int64_t jc_jvmstat_id_toString(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_toString(u) : t_str(""); }
int32_t jc_jvmstat_id_port(int64_t self) { int64_t u = jstat_uri_of(self); return u ? jc_uri_getPort(u) : -1; }
int32_t jc_jvmstat_vmid_localId(int64_t self) { return self ? *(int32_t *)((char *)(intptr_t)self + 16) : -1; }
int32_t jc_jvmstat_id_hashCode(int64_t self) {
  int64_t u = jstat_uri_of(self);
  return u ? jc_uri_hashCode(u) : 0;
}
int32_t jc_jvmstat_id_equals(int64_t self, int64_t other) {
  if (!self || !other) return self == other;
  jc_class *ka = jc_class_of(self);
  jc_class *kb = jc_class_of(other);
  if (!ka || !kb || strcmp(ka->name, kb->name) != 0) return 0;
  int64_t ua = jstat_uri_of(self);
  int64_t ub = jstat_uri_of(other);
  return (ua && ub) ? jc_uri_equals(ua, ub) : 0;
}

/* Monitors */
typedef struct {
  int64_t name;
  int32_t kind; /* 0 string, 1 long, 2 int */
  int32_t units;
  int32_t variability;
  int64_t sval;
  int64_t lval;
} JStatMon;

static JStatMon *jstat_mon_state(int64_t o) {
  return o ? *(JStatMon **)((char *)(intptr_t)o + 8) : NULL;
}

static int64_t jstat_mon_new(const char *name, int32_t kind, int64_t sval, int64_t lval, int32_t units, int32_t var) {
  int64_t o = t_obj("jc/JvmstatMonitor");
  JStatMon *m = (JStatMon *)GC_MALLOC(sizeof(JStatMon));
  memset(m, 0, sizeof *m);
  m->name = t_str(name);
  m->kind = kind;
  m->units = units;
  m->variability = var;
  m->sval = sval;
  m->lval = lval;
  *(JStatMon **)((char *)(intptr_t)o + 8) = m;
  return o;
}

int64_t jc_jvmstat_mon_name(int64_t self) { JStatMon *m = jstat_mon_state(self); return m ? m->name : t_str(""); }
int64_t jc_jvmstat_mon_baseName(int64_t self) { return jc_jvmstat_mon_name(self); }
int64_t jc_jvmstat_mon_units(int64_t self) { JStatMon *m = jstat_mon_state(self); return jc_jvmstat_units_const(m ? m->units : 0); }
int64_t jc_jvmstat_mon_variability(int64_t self) { JStatMon *m = jstat_mon_state(self); return jc_jvmstat_variability_const(m ? m->variability : 0); }
int32_t jc_jvmstat_mon_isVector(int64_t self) { (void)self; return 0; }
int32_t jc_jvmstat_mon_vectorLength(int64_t self) { (void)self; return 1; }
int32_t jc_jvmstat_mon_isSupported(int64_t self) { (void)self; return 1; }
int64_t jc_jvmstat_mon_value(int64_t self) {
  JStatMon *m = jstat_mon_state(self);
  if (!m) return 0;
  if (m->kind == 0) return m->sval;
  if (m->kind == 2) return t_box_int((int32_t)m->lval);
  return t_box_long(m->lval);
}
int64_t jc_jvmstat_mon_stringValue(int64_t self) {
  JStatMon *m = jstat_mon_state(self);
  if (!m) return t_str("");
  if (m->kind == 0) return m->sval;
  char buf[64];
  snprintf(buf, sizeof buf, "%lld", (long long)m->lval);
  return t_str(buf);
}
int64_t jc_jvmstat_mon_longValue(int64_t self) { JStatMon *m = jstat_mon_state(self); return m ? m->lval : 0; }
int32_t jc_jvmstat_mon_intValue(int64_t self) { JStatMon *m = jstat_mon_state(self); return m ? (int32_t)m->lval : 0; }

/* AbstractMonitor */
typedef struct {
  int64_t name;
  int32_t vector_length;
  int32_t supported;
  int32_t units;
  int32_t variability;
  int32_t kind;
  int64_t sval;
  int64_t lval;
} JStatAM;

static JStatAM *jstat_am_state(int64_t o) { return o ? *(JStatAM **)((char *)(intptr_t)o + 8) : NULL; }

void jc_jvmstat_am_init(int64_t self, int64_t name, int64_t units, int64_t variability, int32_t supported, int32_t vector_length) {
  JStatAM *m = (JStatAM *)GC_MALLOC(sizeof(JStatAM));
  memset(m, 0, sizeof *m);
  m->name = name;
  m->units = jstat_units_id(units);
  m->variability = jstat_var_id(variability);
  m->supported = supported != 0;
  m->vector_length = vector_length > 0 ? vector_length : 1;
  *(JStatAM **)((char *)(intptr_t)self + 8) = m;
}
void jc_jvmstat_am_init_default(int64_t self, int64_t name, int64_t units, int64_t variability, int32_t supported) {
  jc_jvmstat_am_init(self, name, units, variability, supported, 1);
}
int64_t jc_jvmstat_am_name(int64_t self) { JStatAM *m = jstat_am_state(self); return m ? m->name : 0; }
int64_t jc_jvmstat_am_baseName(int64_t self) { return jc_jvmstat_am_name(self); }
int64_t jc_jvmstat_am_units(int64_t self) { JStatAM *m = jstat_am_state(self); return jc_jvmstat_units_const(m ? m->units : 0); }
int64_t jc_jvmstat_am_variability(int64_t self) { JStatAM *m = jstat_am_state(self); return jc_jvmstat_variability_const(m ? m->variability : 0); }
int32_t jc_jvmstat_am_isVector(int64_t self) { JStatAM *m = jstat_am_state(self); return m && m->vector_length > 1; }
int32_t jc_jvmstat_am_vectorLength(int64_t self) { JStatAM *m = jstat_am_state(self); return m ? m->vector_length : 0; }
int32_t jc_jvmstat_am_isSupported(int64_t self) { JStatAM *m = jstat_am_state(self); return m ? m->supported : 0; }

/* MonitoredHost */
typedef struct {
  int64_t host_id;
  int32_t interval;
  int64_t last_exc;
  int64_t listeners;
} JStatHostState;

static JStatHostState *jstat_host_state(int64_t o) {
  return o ? *(JStatHostState **)((char *)(intptr_t)o + 8) : NULL;
}

void jc_jvmstat_mh_init(int64_t self) {
  JStatHostState *st = (JStatHostState *)GC_MALLOC(sizeof(JStatHostState));
  memset(st, 0, sizeof *st);
  st->interval = 1000;
  st->listeners = t_list_new();
  *(JStatHostState **)((char *)(intptr_t)self + 8) = st;
}

int64_t jc_jvmstat_mh_get_host(int64_t host_id) {
  if (!host_id) { t_throw("java/lang/NullPointerException", "hostId"); return 0; }
  int64_t o = t_obj("sun/jvmstat/monitor/MonitoredHost");
  jc_jvmstat_mh_init(o);
  JStatHostState *st = jstat_host_state(o);
  if (st) st->host_id = host_id;
  return o;
}
int64_t jc_jvmstat_mh_get_str(int64_t spec) {
  int64_t h = t_obj("sun/jvmstat/monitor/HostIdentifier");
  jc_jvmstat_hostid_init_str(h, spec);
  return jc_jvmstat_mh_get_host(h);
}
int64_t jc_jvmstat_mh_get_vm(int64_t vm) {
  if (!vm) { t_throw("java/lang/NullPointerException", "vmId"); return 0; }
  return jc_jvmstat_mh_get_host(jc_jvmstat_vmid_hostId(vm));
}
int64_t jc_jvmstat_mh_resolveHostId(int64_t host_id) { return host_id; }
int64_t jc_jvmstat_mh_hostId(int64_t self) { JStatHostState *st = jstat_host_state(self); return st ? st->host_id : 0; }
void jc_jvmstat_mh_setInterval(int64_t self, int32_t v) { JStatHostState *st = jstat_host_state(self); if (st) st->interval = v; }
int32_t jc_jvmstat_mh_getInterval(int64_t self) { JStatHostState *st = jstat_host_state(self); return st ? st->interval : 0; }
void jc_jvmstat_mh_setLastException(int64_t self, int64_t e) { JStatHostState *st = jstat_host_state(self); if (st) st->last_exc = e; }
int64_t jc_jvmstat_mh_getLastException(int64_t self) { JStatHostState *st = jstat_host_state(self); return st ? st->last_exc : 0; }
void jc_jvmstat_mh_clearLastException(int64_t self) { JStatHostState *st = jstat_host_state(self); if (st) st->last_exc = 0; }
int32_t jc_jvmstat_mh_isErrored(int64_t self) { JStatHostState *st = jstat_host_state(self); return st && st->last_exc != 0; }
int64_t jc_jvmstat_mh_activeVms(int64_t self) {
  (void)self;
  int64_t s = t_set_new();
  if (s) jc_set_add(s, t_box_int((int32_t)JDK_GETPID()));
  return s;
}
void jc_jvmstat_mh_detach(int64_t self, int64_t vm) { (void)self; (void)vm; }
void jc_jvmstat_mh_addListener(int64_t self, int64_t l) {
  JStatHostState *st = jstat_host_state(self);
  if (st && st->listeners && l) jc_list_add(st->listeners, l);
}
void jc_jvmstat_mh_removeListener(int64_t self, int64_t l) {
  JStatHostState *st = jstat_host_state(self);
  if (st && st->listeners && l) jc_list_remove_obj(st->listeners, l);
}
int64_t jc_jvmstat_mh_getVm_int(int64_t self, int64_t vm, int32_t interval);
int64_t jc_jvmstat_mh_getVm(int64_t self, int64_t vm) { (void)self; return jc_jvmstat_mh_getVm_int(self, vm, 1000); }
int64_t jc_jvmstat_mh_getVm_int(int64_t self, int64_t vm, int32_t interval) {
  (void)self;
  if (!vm) { t_throw("java/lang/NullPointerException", "vmId"); return 0; }
  int32_t lvid = jc_jvmstat_vmid_localId(vm);
  if (lvid != (int32_t)JDK_GETPID()) {
    char msg[128];
    snprintf(msg, sizeof msg, "No such process: %d", (int)lvid);
    t_throw("sun/jvmstat/monitor/MonitorException", msg);
    return 0;
  }
  int64_t o = t_obj("jc/JvmstatMonitoredVm");
  JStatHostState *st = (JStatHostState *)GC_MALLOC(sizeof(JStatHostState));
  memset(st, 0, sizeof *st);
  st->host_id = vm;
  st->interval = interval > 0 ? interval : 1000;
  st->listeners = t_list_new();
  *(JStatHostState **)((char *)(intptr_t)o + 8) = st;
  return o;
}

/* MonitoredVm methods share JStatHostState layout; host_id holds VmIdentifier. */
int64_t jc_jvmstat_mvm_vmId(int64_t self) { JStatHostState *st = jstat_host_state(self); return st ? st->host_id : 0; }
void jc_jvmstat_mvm_detach(int64_t self) { (void)self; }
void jc_jvmstat_mvm_setInterval(int64_t self, int32_t v) { JStatHostState *st = jstat_host_state(self); if (st) st->interval = v; }
int32_t jc_jvmstat_mvm_getInterval(int64_t self) { JStatHostState *st = jstat_host_state(self); return st ? st->interval : 0; }
void jc_jvmstat_mvm_setLastException(int64_t self, int64_t e) { JStatHostState *st = jstat_host_state(self); if (st) st->last_exc = e; }
int64_t jc_jvmstat_mvm_getLastException(int64_t self) { JStatHostState *st = jstat_host_state(self); return st ? st->last_exc : 0; }
void jc_jvmstat_mvm_clearLastException(int64_t self) { JStatHostState *st = jstat_host_state(self); if (st) st->last_exc = 0; }
int32_t jc_jvmstat_mvm_isErrored(int64_t self) { JStatHostState *st = jstat_host_state(self); return st && st->last_exc != 0; }
void jc_jvmstat_mvm_addListener(int64_t self, int64_t l) {
  JStatHostState *st = jstat_host_state(self);
  if (st && st->listeners && l) jc_list_add(st->listeners, l);
}
void jc_jvmstat_mvm_removeListener(int64_t self, int64_t l) {
  JStatHostState *st = jstat_host_state(self);
  if (st && st->listeners && l) jc_list_remove_obj(st->listeners, l);
}

/* Runtime counters */
static int64_t g_jstat_start_ms;
static int64_t jstat_now_ms(void) { return jc_system_currentTimeMillis(); }
static int64_t jstat_uptime_ms(void) {
  int64_t now = jstat_now_ms();
  if (g_jstat_start_ms == 0) g_jstat_start_ms = now - jc_mgmt_runtime_uptime(0);
  return now - g_jstat_start_ms;
}

static int64_t jstat_sys_prop(const char *key) {
  int64_t v = jc_system_getProperty(t_str(key));
  return v ? v : t_str("");
}

static int64_t jstat_cmdline(void) {
#ifdef _WIN32
  return t_str("jc");
#else
  FILE *f = fopen("/proc/self/cmdline", "rb");
  if (!f) return t_str("jc");
  char buf[4096];
  size_t n = fread(buf, 1, sizeof buf - 1, f);
  fclose(f);
  for (size_t i = 0; i < n; i++) if (buf[i] == 0) buf[i] = ' ';
  while (n > 0 && buf[n - 1] == ' ') n--;
  buf[n] = 0;
  return t_str(buf[0] ? buf : "jc");
#endif
}

static int64_t jstat_vm_args(void) {
  char buf[4096];
  buf[0] = 0;
  int32_t n = jc_vm_option_count();
  size_t at = 0;
  for (int32_t i = 0; i < n; i++) {
    const char *o = jc_vm_option_at(i);
    if (!o) continue;
    if (at + strlen(o) + 2 >= sizeof buf) break;
    if (at) buf[at++] = ' ';
    strcpy(buf + at, o);
    at += strlen(o);
  }
  buf[at] = 0;
  return t_str(buf);
}

static int64_t jstat_vm_flags(void) {
  char *f = jc_vm_flags_string();
  return t_str(f ? f : "");
}

static int32_t jstat_lookup(const char *name, int32_t *kind, int64_t *sval, int64_t *lval, int32_t *units, int32_t *var) {
  *kind = 1; *sval = 0; *lval = 0; *units = 3; *var = 2;
  if (strncmp(name, "java.property.", 14) == 0) {
    *kind = 0; *sval = jstat_sys_prop(name + 14); *units = 5; *var = 1;
    return 1;
  }
  if (strcmp(name, "sun.rt.javaCommand") == 0) { *kind = 0; *sval = jstat_cmdline(); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.vmArgs") == 0) { *kind = 0; *sval = jstat_vm_args(); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.vmFlags") == 0) { *kind = 0; *sval = jstat_vm_flags(); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.vmVersion") == 0) { *kind = 0; *sval = jstat_sys_prop("java.vm.version"); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.vmVendor") == 0) { *kind = 0; *sval = jstat_sys_prop("java.vm.vendor"); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.vmName") == 0) { *kind = 0; *sval = jstat_sys_prop("java.vm.name"); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.specVersion") == 0) { *kind = 0; *sval = jstat_sys_prop("java.specification.version"); *units = 5; *var = 1; return 1; }
  if (strcmp(name, "sun.rt.uptime") == 0) { *lval = jstat_uptime_ms(); *units = 3; *var = 2; return 1; }
  if (strcmp(name, "sun.rt.starttime") == 0) { *lval = jstat_now_ms(); *units = 3; *var = 1; return 1; }
  if (strcmp(name, "sun.os.hrt.frequency") == 0) { *lval = 1000000000LL; *units = 6; *var = 1; return 1; }
  if (strcmp(name, "java.cls.loadedClasses") == 0) { *lval = jc_loaded_class_count(); *units = 4; *var = 2; return 1; }
  if (strcmp(name, "java.cls.unloadedClasses") == 0) { *lval = 0; *units = 4; *var = 2; return 1; }
  if (strcmp(name, "sun.gc.heap.used") == 0) { *lval = jc_heap_used_bytes(); *units = 2; *var = 2; return 1; }
  if (strcmp(name, "sun.gc.heap.committed") == 0) { *lval = jc_heap_total_bytes(); *units = 2; *var = 2; return 1; }
  if (strcmp(name, "sun.gc.heap.max") == 0) { *lval = jc_heap_max_bytes(); *units = 2; *var = 1; return 1; }
  if (strcmp(name, "sun.gc.heap.init") == 0) { *lval = jc_heap_initial_bytes(); *units = 2; *var = 1; return 1; }
  static const char *zero_names[] = {
    "sun.gc.collector.0.time", "sun.gc.collector.0.invocations",
    "sun.gc.collector.0.lastEntryTime", "sun.gc.collector.0.lastExitTime",
    "sun.gc.collector.0.space.0.used", "sun.gc.collector.0.space.0.capacity",
    "sun.gc.collector.0.space.1.used", "sun.gc.collector.0.space.1.capacity",
    "sun.gc.collector.1.time", "sun.gc.collector.1.invocations",
    "sun.gc.collector.1.lastEntryTime", "sun.gc.collector.1.lastExitTime",
    "sun.gc.collectionTime", "sun.gc.collectionCount", "java.ci.totalTime",
    "sun.rt.safepointTime", "sun.rt.safepointSyncTime"
  };
  for (size_t i = 0; i < sizeof(zero_names) / sizeof(zero_names[0]); i++) {
    if (strcmp(name, zero_names[i]) == 0) {
      if (strstr(name, "space") && strstr(name, "used")) *lval = jc_heap_used_bytes();
      else if (strstr(name, "space") && strstr(name, "capacity")) *lval = jc_heap_total_bytes();
      else *lval = 0;
      *units = strstr(name, "space") ? 2 : 3;
      *var = (strstr(name, "invocations") || strstr(name, "collectionCount")) ? 2 : 0;
      return 1;
    }
  }
  return 0;
}

int64_t jc_jvmstat_mvm_findByName(int64_t self, int64_t nameObj) {
  char *name = t_cstr(nameObj);
  int32_t kind, units, var;
  int64_t sv = 0, lv = 0;
  if (!jstat_lookup(name, &kind, &sv, &lv, &units, &var)) return 0;
  int32_t mkind = kind == 0 ? 0 : (strstr(name, "capacity") || strstr(name, "invocations") ? 2 : 1);
  return jstat_mon_new(name, mkind, sv, lv, units, var);
}

static int jstat_pattern_match(const char *p, const char *s) {
  if (!*p) return !*s;
  if (p[0] == '.' && p[1] == '*') {
    const char *q = p + 2;
    while (1) {
      if (jstat_pattern_match(q, s)) return 1;
      if (!*s) return 0;
      s++;
    }
  }
  if (p[0] == '*') {
    while (1) {
      if (jstat_pattern_match(p + 1, s)) return 1;
      if (!*s) return 0;
      s++;
    }
  }
  if (p[0] == '.') return *s ? jstat_pattern_match(p + 1, s + 1) : 0;
  if (*s != p[0]) return 0;
  return jstat_pattern_match(p + 1, s + 1);
}

int64_t jc_jvmstat_mvm_findByPattern(int64_t self, int64_t patObj) {
  (void)self;
  char *pat = t_cstr(patObj);
  int64_t list = t_list_new();
  static const char *names[] = {
    "sun.rt.javaCommand", "sun.rt.vmArgs", "sun.rt.vmFlags", "sun.rt.vmVersion",
    "sun.rt.vmVendor", "sun.rt.vmName", "sun.rt.specVersion", "sun.rt.uptime",
    "sun.rt.starttime", "sun.os.hrt.frequency", "java.cls.loadedClasses",
    "java.cls.unloadedClasses", "sun.gc.heap.used", "sun.gc.heap.committed",
    "sun.gc.heap.max", "sun.gc.heap.init", "sun.gc.collector.0.time",
    "sun.gc.collector.0.invocations", "sun.gc.collector.0.space.0.used",
    "sun.gc.collector.0.space.0.capacity", "sun.gc.collector.0.space.1.used",
    "sun.gc.collector.0.space.1.capacity", "sun.gc.collectionTime",
    "sun.gc.collectionCount", "java.ci.totalTime", "sun.rt.safepointTime",
    "sun.rt.safepointSyncTime"
  };
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
    if (jstat_pattern_match(pat, names[i])) {
      int64_t m = jc_jvmstat_mvm_findByName(self, t_str(names[i]));
      if (m) jc_list_add(list, m);
    }
  }
  for (int32_t i = 0;; i++) {
    int64_t k = 0, v = 0;
    if (!jc_system_property_snapshot(i, &k, &v)) break;
    char *ks = t_cstr(k);
    char full[512];
    snprintf(full, sizeof full, "java.property.%s", ks);
    if (jstat_pattern_match(pat, full)) {
      int64_t m = jc_jvmstat_mvm_findByName(self, t_str(full));
      if (m) jc_list_add(list, m);
    }
  }
  return list;
}

static int64_t jstat_mon_str(int64_t vm, const char *name) {
  int64_t m = jc_jvmstat_mvm_findByName(vm, t_str(name));
  return m ? jc_jvmstat_mon_stringValue(m) : t_str("");
}

int64_t jc_jvmstat_util_vmVersion(int64_t vm) { return jstat_mon_str(vm, "java.property.java.version"); }
int64_t jc_jvmstat_util_commandLine(int64_t vm) { return jstat_mon_str(vm, "sun.rt.javaCommand"); }
int64_t jc_jvmstat_util_jvmArgs(int64_t vm) { return jstat_mon_str(vm, "sun.rt.vmArgs"); }
int64_t jc_jvmstat_util_jvmFlags(int64_t vm) { return jstat_mon_str(vm, "sun.rt.vmFlags"); }
int64_t jc_jvmstat_util_mainClass(int64_t vm, int32_t full) {
  (void)full;
  char *cmd = t_cstr(jc_jvmstat_util_commandLine(vm));
  while (*cmd && isspace((unsigned char)*cmd)) cmd++;
  char *end = cmd;
  while (*end && !isspace((unsigned char)*end)) end++;
  char buf[1024];
  size_t n = (size_t)(end - cmd);
  if (n >= sizeof buf) n = sizeof buf - 1;
  memcpy(buf, cmd, n);
  buf[n] = 0;
  return t_str(buf);
}
int64_t jc_jvmstat_util_mainArgs(int64_t vm) {
  char *cmd = t_cstr(jc_jvmstat_util_commandLine(vm));
  while (*cmd && isspace((unsigned char)*cmd)) cmd++;
  while (*cmd && !isspace((unsigned char)*cmd)) cmd++;
  while (*cmd && isspace((unsigned char)*cmd)) cmd++;
  return t_str(cmd);
}
int32_t jc_jvmstat_util_isAttachable(int64_t vm) { return vm != 0; }

int64_t jc_jvmstat_service_scheme(int64_t self) { (void)self; return t_str("file"); }

/* Event objects */
void jc_jvmstat_vmevent_init(int64_t self, int64_t vm) { *(int64_t *)((char *)(intptr_t)self + 8) = vm; }
int64_t jc_jvmstat_vmevent_getVm(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
void jc_jvmstat_hostevent_init(int64_t self, int64_t host) { *(int64_t *)((char *)(intptr_t)self + 8) = host; }
int64_t jc_jvmstat_hostevent_getHost(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
void jc_jvmstat_msce_init(int64_t self, int64_t vm, int64_t ins, int64_t rem) {
  *(int64_t *)((char *)(intptr_t)self + 8) = vm;
  *(int64_t *)((char *)(intptr_t)self + 16) = ins;
  *(int64_t *)((char *)(intptr_t)self + 24) = rem;
}
int64_t jc_jvmstat_msce_inserted(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 16); }
int64_t jc_jvmstat_msce_removed(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 24); }
void jc_jvmstat_vsce_init(int64_t self, int64_t host, int64_t active, int64_t started, int64_t term) {
  *(int64_t *)((char *)(intptr_t)self + 8) = host;
  *(int64_t *)((char *)(intptr_t)self + 16) = active;
  *(int64_t *)((char *)(intptr_t)self + 24) = started;
  *(int64_t *)((char *)(intptr_t)self + 32) = term;
}
int64_t jc_jvmstat_vsce_active(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 16); }
int64_t jc_jvmstat_vsce_started(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 24); }
int64_t jc_jvmstat_vsce_terminated(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 32); }

/* ================================================================ JLine */

typedef struct {
  uint64_t flags[4];
  int32_t cchars[24];
} JLineAttr;

static JLineAttr *jl_attr_state(int64_t o) { return o ? *(JLineAttr **)((char *)(intptr_t)o + 8) : NULL; }

static int32_t jl_enum_ord(int64_t e) { return e ? jc_enum_ordinal(e) : 0; }

static void jl_attr_init_obj(int64_t self) {
  JLineAttr *a = (JLineAttr *)GC_MALLOC(sizeof(JLineAttr));
  memset(a, 0, sizeof *a);
  /* common POSIX dumb-terminal defaults */
  a->flags[0] |= (1ULL << 8) | (1ULL << 9); /* ICRNL, IXON */
  a->flags[3] |= (1ULL << 3) | (1ULL << 7) | (1ULL << 8); /* ECHO, ISIG, ICANON */
  a->cchars[0] = 4;   /* VEOF */
  a->cchars[3] = 127; /* VERASE */
  a->cchars[5] = 21;  /* VKILL */
  a->cchars[7] = 3;   /* VINTR */
  a->cchars[15] = 1;  /* VMIN */
  a->cchars[16] = 0;  /* VTIME */
  *(JLineAttr **)((char *)(intptr_t)self + 8) = a;
}

void jc_jline_attr_init(int64_t self) { jl_attr_init_obj(self); }
void jc_jline_attr_init_copy(int64_t self, int64_t other) {
  jl_attr_init_obj(self);
  JLineAttr *dst = jl_attr_state(self);
  JLineAttr *src = jl_attr_state(other);
  if (dst && src) *dst = *src;
}
static int32_t jl_attr_get_flag(int64_t self, int64_t e, int group) {
  JLineAttr *a = jl_attr_state(self);
  if (!a) return 0;
  int o = jl_enum_ord(e);
  if (o < 0 || o >= 64) return 0;
  return (a->flags[group] & (1ULL << o)) != 0;
}
static void jl_attr_set_flag(int64_t self, int64_t e, int32_t v, int group) {
  JLineAttr *a = jl_attr_state(self);
  if (!a) return;
  int o = jl_enum_ord(e);
  if (o < 0 || o >= 64) return;
  if (v) a->flags[group] |= (1ULL << o);
  else a->flags[group] &= ~(1ULL << o);
}
static int64_t jl_attr_get_flags(int64_t self, int group) {
  int64_t set = t_set_new();
  JLineAttr *a = jl_attr_state(self);
  if (!a || !set) return set;
  int cnt = jc_tool_enum_counts[group];
  for (int i = 0; i < cnt && i < 64; i++) {
    if (a->flags[group] & (1ULL << i)) jc_set_add(set, jc_tools_enum_const(group, i));
  }
  return set;
}
static void jl_attr_set_flags(int64_t self, int64_t set, int32_t value, int group) {
  JLineAttr *a = jl_attr_state(self);
  if (!a) return;
  if (!set) { a->flags[group] = 0; return; }
  int64_t it = jc_coll_iterator(set);
  int32_t any = 0;
  while (it && jc_iter_hasNext(it)) {
    int64_t e = jc_iter_next(it);
    int o = jl_enum_ord(e);
    if (o < 0 || o >= 64) continue;
    any = 1;
    if (value) a->flags[group] |= (1ULL << o);
    else a->flags[group] &= ~(1ULL << o);
  }
  (void)any;
}
static void jl_attr_set_flags_all(int64_t self, int64_t set, int group) {
  JLineAttr *a = jl_attr_state(self);
  if (!a) return;
  a->flags[group] = 0;
  if (!set) return;
  int64_t it = jc_coll_iterator(set);
  while (it && jc_iter_hasNext(it)) {
    int64_t e = jc_iter_next(it);
    int o = jl_enum_ord(e);
    if (o >= 0 && o < 64) a->flags[group] |= (1ULL << o);
  }
}
int32_t jc_jline_attr_getInputFlag(int64_t self, int64_t e) { return jl_attr_get_flag(self, e, 0); }
int32_t jc_jline_attr_getOutputFlag(int64_t self, int64_t e) { return jl_attr_get_flag(self, e, 1); }
int32_t jc_jline_attr_getControlFlag(int64_t self, int64_t e) { return jl_attr_get_flag(self, e, 2); }
int32_t jc_jline_attr_getLocalFlag(int64_t self, int64_t e) { return jl_attr_get_flag(self, e, 3); }
void jc_jline_attr_setInputFlag(int64_t self, int64_t e, int32_t v) { jl_attr_set_flag(self, e, v, 0); }
void jc_jline_attr_setOutputFlag(int64_t self, int64_t e, int32_t v) { jl_attr_set_flag(self, e, v, 1); }
void jc_jline_attr_setControlFlag(int64_t self, int64_t e, int32_t v) { jl_attr_set_flag(self, e, v, 2); }
void jc_jline_attr_setLocalFlag(int64_t self, int64_t e, int32_t v) { jl_attr_set_flag(self, e, v, 3); }
int64_t jc_jline_attr_getInputFlags(int64_t self) { return jl_attr_get_flags(self, 0); }
int64_t jc_jline_attr_getOutputFlags(int64_t self) { return jl_attr_get_flags(self, 1); }
int64_t jc_jline_attr_getControlFlags(int64_t self) { return jl_attr_get_flags(self, 2); }
int64_t jc_jline_attr_getLocalFlags(int64_t self) { return jl_attr_get_flags(self, 3); }
void jc_jline_attr_setInputFlags(int64_t self, int64_t s) { jl_attr_set_flags_all(self, s, 0); }
void jc_jline_attr_setOutputFlags(int64_t self, int64_t s) { jl_attr_set_flags_all(self, s, 1); }
void jc_jline_attr_setControlFlags(int64_t self, int64_t s) { jl_attr_set_flags_all(self, s, 2); }
void jc_jline_attr_setLocalFlags(int64_t self, int64_t s) { jl_attr_set_flags_all(self, s, 3); }
void jc_jline_attr_setInputFlagsFlag(int64_t self, int64_t s, int32_t v) { jl_attr_set_flags(self, s, v, 0); }
void jc_jline_attr_setOutputFlagsFlag(int64_t self, int64_t s, int32_t v) { jl_attr_set_flags(self, s, v, 1); }
void jc_jline_attr_setControlFlagsFlag(int64_t self, int64_t s, int32_t v) { jl_attr_set_flags(self, s, v, 2); }
void jc_jline_attr_setLocalFlagsFlag(int64_t self, int64_t s, int32_t v) { jl_attr_set_flags(self, s, v, 3); }
int32_t jc_jline_attr_getControlChar(int64_t self, int64_t e) {
  JLineAttr *a = jl_attr_state(self);
  int o = jl_enum_ord(e);
  if (!a || o < 0 || o >= 24) return 0;
  return a->cchars[o];
}
void jc_jline_attr_setControlChar(int64_t self, int64_t e, int32_t v) {
  JLineAttr *a = jl_attr_state(self);
  int o = jl_enum_ord(e);
  if (!a || o < 0 || o >= 24) return;
  a->cchars[o] = v;
}
int64_t jc_jline_attr_getControlChars(int64_t self) {
  int64_t m = t_map_new();
  JLineAttr *a = jl_attr_state(self);
  if (!a || !m) return m;
  for (int i = 0; i < jc_tool_enum_counts[4]; i++) {
    int64_t key = jc_tools_enum_const(4, i);
    jc_map_put(m, key, t_box_int(a->cchars[i]));
  }
  return m;
}
void jc_jline_attr_setControlChars(int64_t self, int64_t m) {
  JLineAttr *a = jl_attr_state(self);
  if (!a || !m) return;
  jc_map *map = (jc_map *)(intptr_t)m;
  for (int32_t i = 0; i < map->size; i++) {
    int o = jl_enum_ord(map->keys[i]);
    if (o < 0 || o >= 24) continue;
    int64_t val = map->vals[i];
    a->cchars[o] = val ? (int32_t)jc_unbox(val) : 0;
  }
}
void jc_jline_attr_copy(int64_t self, int64_t other) {
  JLineAttr *d = jl_attr_state(self), *s = jl_attr_state(other);
  if (d && s) *d = *s;
}
int64_t jc_jline_attr_toString(int64_t self) {
  (void)self;
  return t_str("Attributes");
}

/* Size */
typedef struct { int32_t cols, rows; } JLineSize;
static JLineSize *jl_size_state(int64_t o) { return o ? *(JLineSize **)((char *)(intptr_t)o + 8) : NULL; }
void jc_jline_size_init(int64_t self, int32_t cols, int32_t rows);
void jc_jline_size_init0(int64_t self) { jc_jline_size_init(self, 80, 24); }
void jc_jline_size_init(int64_t self, int32_t cols, int32_t rows) {
  JLineSize *s = (JLineSize *)GC_MALLOC(sizeof(JLineSize));
  s->cols = cols; s->rows = rows;
  *(JLineSize **)((char *)(intptr_t)self + 8) = s;
}
int32_t jc_jline_size_cols(int64_t self) { JLineSize *s = jl_size_state(self); return s ? s->cols : 0; }
int32_t jc_jline_size_rows(int64_t self) { JLineSize *s = jl_size_state(self); return s ? s->rows : 0; }
void jc_jline_size_setCols(int64_t self, int32_t v) { JLineSize *s = jl_size_state(self); if (s) s->cols = v; }
void jc_jline_size_setRows(int64_t self, int32_t v) { JLineSize *s = jl_size_state(self); if (s) s->rows = v; }
int32_t jc_jline_size_cursorPos(int64_t self, int32_t x, int32_t y) {
  JLineSize *s = jl_size_state(self);
  if (!s || s->cols <= 0) return 0;
  return (y % s->rows) * s->cols + (x % s->cols);
}
void jc_jline_size_copy(int64_t self, int64_t other) {
  JLineSize *d = jl_size_state(self), *s = jl_size_state(other);
  if (d && s) *d = *s;
}
int32_t jc_jline_size_equals(int64_t self, int64_t other) {
  if (!self || !other) return self == other;
  JLineSize *d = jl_size_state(self), *s = jl_size_state(other);
  return d && s && d->cols == s->cols && d->rows == s->rows;
}
int32_t jc_jline_size_hash(int64_t self) {
  JLineSize *s = jl_size_state(self);
  return s ? (s->cols * 31 + s->rows) : 0;
}
int64_t jc_jline_size_toString(int64_t self) {
  JLineSize *s = jl_size_state(self);
  char buf[64];
  snprintf(buf, sizeof buf, "%dx%d", s ? s->cols : 0, s ? s->rows : 0);
  return t_str(buf);
}

/* Cursor */
void jc_jline_cursor_init(int64_t self, int32_t x, int32_t y) {
  *(int32_t *)((char *)(intptr_t)self + 8) = x;
  *(int32_t *)((char *)(intptr_t)self + 16) = y;
}
int32_t jc_jline_cursor_x(int64_t self) { return *(int32_t *)((char *)(intptr_t)self + 8); }
int32_t jc_jline_cursor_y(int64_t self) { return *(int32_t *)((char *)(intptr_t)self + 16); }
int64_t jc_jline_cursor_toString(int64_t self) {
  char buf[64];
  snprintf(buf, sizeof buf, "Cursor[%d,%d]", jc_jline_cursor_x(self), jc_jline_cursor_y(self));
  return t_str(buf);
}

/* Terminal */
typedef struct {
  int64_t input, output, reader, writer, attributes, size, encoding;
  char *name, *type;
  int32_t paused, echo, closed;
  int64_t signal_handlers[8];
} JLineTerm;

static JLineTerm *jl_term_state(int64_t o) { return o ? *(JLineTerm **)((char *)(intptr_t)o + 8) : NULL; }

typedef struct { int64_t input; int32_t peek; int32_t closed; } JLineReaderState;
static JLineReaderState *jl_reader_state(int64_t o) { return o ? *(JLineReaderState **)((char *)(intptr_t)o + 8) : NULL; }

static int32_t jl_read_byte_state(JLineReaderState *rs) {
  if (!rs) return -1;
  if (rs->peek != -2) { int32_t c = rs->peek; rs->peek = -2; return c; }
  if (rs->closed || rs->input == 0) return -1;
  uint8_t b = 0;
  int32_t got = jc_stream_read_bytes(rs->input, &b, 1);
  if (got <= 0) return -1;
  return (int32_t)b;
}

int64_t jc_jline_term_reader(int64_t self) {
  JLineTerm *t = jl_term_state(self);
  if (!t) return 0;
  if (!t->reader) {
    t->reader = t_obj("jc/JLineReader");
    JLineReaderState *rs = (JLineReaderState *)GC_MALLOC(sizeof(JLineReaderState));
    memset(rs, 0, sizeof *rs);
    rs->input = t->input;
    rs->peek = -2;
    *(JLineReaderState **)((char *)(intptr_t)t->reader + 8) = rs;
  }
  return t->reader;
}
int64_t jc_jline_term_writer(int64_t self) {
  JLineTerm *t = jl_term_state(self);
  if (!t) return 0;
  if (!t->writer) {
    t->writer = t_obj("java/io/PrintWriter");
    jc_writer_stream_init_flush(t->writer, t->output, 1);
  }
  return t->writer;
}
int64_t jc_jline_term_name(int64_t self) { JLineTerm *t = jl_term_state(self); return t_str(t ? t->name : ""); }
int64_t jc_jline_term_type(int64_t self) { JLineTerm *t = jl_term_state(self); return t_str(t ? t->type : "dumb"); }
int64_t jc_jline_term_encoding(int64_t self) { JLineTerm *t = jl_term_state(self); return (t && t->encoding) ? t->encoding : jc_charset_default(); }
int64_t jc_jline_term_input(int64_t self) { JLineTerm *t = jl_term_state(self); return t ? t->input : 0; }
int64_t jc_jline_term_output(int64_t self) { JLineTerm *t = jl_term_state(self); return t ? t->output : 0; }
int32_t jc_jline_term_canPause(int64_t self) { (void)self; return 0; }
void jc_jline_term_pause(int64_t self) { JLineTerm *t = jl_term_state(self); if (t) t->paused = 1; }
void jc_jline_term_pause_bool(int64_t self, int32_t v) { JLineTerm *t = jl_term_state(self); if (t) t->paused = v != 0; }
void jc_jline_term_resume(int64_t self) { JLineTerm *t = jl_term_state(self); if (t) t->paused = 0; }
int32_t jc_jline_term_paused(int64_t self) { JLineTerm *t = jl_term_state(self); return t ? t->paused : 0; }
int32_t jc_jline_term_echo(int64_t self) { JLineTerm *t = jl_term_state(self); return t ? t->echo : 1; }
int32_t jc_jline_term_echo_set(int64_t self, int32_t v) {
  JLineTerm *t = jl_term_state(self);
  int32_t old = t ? t->echo : 1;
  if (t) t->echo = v != 0;
  return old;
}
int64_t jc_jline_term_enterRawMode(int64_t self) {
  int64_t a = t_obj("jdk/internal/org/jline/terminal/Attributes");
  jc_jline_attr_init_copy(a, jl_term_state(self) ? jl_term_state(self)->attributes : 0);
  JLineAttr *st = jl_attr_state(a);
  if (st) { st->flags[3] &= ~((1ULL << 3) | (1ULL << 8)); st->flags[0] &= ~(1ULL << 8); }
  return a;
}
int64_t jc_jline_term_getAttributes(int64_t self) {
  JLineTerm *t = jl_term_state(self);
  int64_t a = t_obj("jdk/internal/org/jline/terminal/Attributes");
  jc_jline_attr_init_copy(a, t ? t->attributes : 0);
  return a;
}
void jc_jline_term_setAttributes(int64_t self, int64_t a) {
  JLineTerm *t = jl_term_state(self);
  if (t) jc_jline_attr_copy(t->attributes, a);
}
int64_t jc_jline_term_getSize(int64_t self) { JLineTerm *t = jl_term_state(self); return t ? t->size : 0; }
void jc_jline_term_setSize(int64_t self, int64_t s) {
  JLineTerm *t = jl_term_state(self);
  if (t) jc_jline_size_copy(t->size, s);
}
int32_t jc_jline_term_width(int64_t self) { JLineSize *s = jl_size_state(jc_jline_term_getSize(self)); return s ? s->cols : 0; }
int32_t jc_jline_term_height(int64_t self) { JLineSize *s = jl_size_state(jc_jline_term_getSize(self)); return s ? s->rows : 0; }
void jc_jline_term_flush(int64_t self) {
  JLineTerm *t = jl_term_state(self);
  if (!t) return;
  if (t->writer) jc_writer_flush(t->writer);
  else if (t->output) jc_stream_write_bytes(t->output, NULL, 0);
}
void jc_jline_term_close(int64_t self) {
  JLineTerm *t = jl_term_state(self);
  if (!t || t->closed) return;
  if (t->writer) jc_writer_flush(t->writer);
  t->closed = 1;
}
int64_t jc_jline_term_handle(int64_t self, int64_t sig, int64_t handler) {
  JLineTerm *t = jl_term_state(self);
  int o = (int)jl_enum_ord(sig);
  if (!t || o < 0 || o >= 8) return 0;
  int64_t old = t->signal_handlers[o];
  t->signal_handlers[o] = handler;
  return old;
}
void jc_jline_term_raise(int64_t self, int64_t sig) { (void)self; (void)sig; }
int64_t jc_jline_term_cursor(int64_t self, int64_t consumer) {
  (void)self; (void)consumer;
  int64_t c = t_obj("jdk/internal/org/jline/terminal/Cursor");
  jc_jline_cursor_init(c, 0, 0);
  return c;
}
int32_t jc_jline_puts(int64_t self, int64_t cap, int64_t args) { (void)self; (void)cap; (void)args; return 1; }
int32_t jc_jline_false0(void) { return 0; }
int32_t jc_jline_false1(int64_t a, int64_t b) { (void)a; (void)b; return 0; }
int32_t jc_jline_false1int(int64_t a, int32_t b) { (void)a; (void)b; return 0; }
int64_t jc_jline_noargNull(void) { return 0; }
int64_t jc_jline_null0(void) { return 0; }
int64_t jc_jline_null1(int64_t a) { (void)a; return 0; }
void jc_jline_noop1(int64_t a, int64_t b) { (void)a; (void)b; }
int64_t jc_jline_emptyString0(void) { return t_str(""); }
int64_t jc_jline_emptyMap(void) { return t_map_new(); }
int64_t jc_jline_noop(void *a, void *b) { (void)a; (void)b; return 0; }

/* TerminalBuilder */
typedef struct {
  int64_t input, output, attributes, size, encoding, override_term;
  char *name, *type;
  int32_t paused;
} JLineBuilder;

static JLineBuilder *jl_builder_state(int64_t o) { return o ? *(JLineBuilder **)((char *)(intptr_t)o + 8) : NULL; }
static int64_t g_jline_override_term;

static int64_t jl_new_builder(void) {
  int64_t o = t_obj("jdk/internal/org/jline/terminal/TerminalBuilder");
  JLineBuilder *b = (JLineBuilder *)GC_MALLOC(sizeof(JLineBuilder));
  memset(b, 0, sizeof *b);
  b->name = t_dup("terminal");
  b->type = t_dup("dumb");
  *(JLineBuilder **)((char *)(intptr_t)o + 8) = b;
  return o;
}
int64_t jc_jline_builder_new(void) { return jl_new_builder(); }
void jc_jline_setOverride(int64_t t) { g_jline_override_term = t; }
int64_t jc_jline_builder_build(int64_t self);
int64_t jc_jline_builder_terminal(void) {
  int64_t b = jl_new_builder();
  return jc_jline_builder_build(b);
}
int64_t jc_jline_builder_self(int64_t self, int64_t arg) { (void)self; (void)arg; return self; }
int64_t jc_jline_builder_name(int64_t self, int64_t s) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) b->name = t_dup(t_cstr(s));
  return self;
}
int64_t jc_jline_builder_streams(int64_t self, int64_t in, int64_t out) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) { b->input = in; b->output = out; }
  return self;
}
int64_t jc_jline_builder_type(int64_t self, int64_t s) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) b->type = t_dup(t_cstr(s));
  return self;
}
int64_t jc_jline_builder_encoding(int64_t self, int64_t cs) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) b->encoding = cs;
  return self;
}
int64_t jc_jline_builder_encoding_str(int64_t self, int64_t s) {
  char *name = t_cstr(s);
  int64_t cs = jc_charset_forName_or(t_str(name), jc_charset_default());
  return jc_jline_builder_encoding(self, cs);
}
int64_t jc_jline_builder_attributes(int64_t self, int64_t a) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) b->attributes = a;
  return self;
}
int64_t jc_jline_builder_size(int64_t self, int64_t s) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) b->size = s;
  return self;
}
int64_t jc_jline_builder_paused(int64_t self, int32_t v) {
  JLineBuilder *b = jl_builder_state(self);
  if (b) b->paused = v;
  return self;
}
int64_t jc_jline_builder_build(int64_t self) {
  if (g_jline_override_term) return g_jline_override_term;
  JLineBuilder *b = jl_builder_state(self);
  int64_t term = t_obj("jc/JLineTerminal");
  JLineTerm *t = (JLineTerm *)GC_MALLOC(sizeof(JLineTerm));
  memset(t, 0, sizeof *t);
  t->input = (b && b->input) ? b->input : jc_system_in();
  t->output = (b && b->output) ? b->output : jc_system_out();
  t->encoding = (b && b->encoding) ? b->encoding : jc_charset_default();
  t->name = t_dup(b && b->name ? b->name : "terminal");
  t->type = t_dup(b && b->type ? b->type : "dumb");
  t->paused = b ? b->paused : 0;
  t->echo = 1;
  t->attributes = t_obj("jdk/internal/org/jline/terminal/Attributes");
  jc_jline_attr_init_copy(t->attributes, b ? b->attributes : 0);
  t->size = t_obj("jdk/internal/org/jline/terminal/Size");
  if (b && b->size) {
    jc_jline_size_init0(t->size);
    jc_jline_size_copy(t->size, b->size);
  } else {
    jc_jline_size_init(t->size, 80, 24);
  }
  *(JLineTerm **)((char *)(intptr_t)term + 8) = t;
  return term;
}

/* NonBlockingReader */
void jc_jline_reader_init(int64_t self) {
  JLineReaderState *rs = (JLineReaderState *)GC_MALLOC(sizeof(JLineReaderState));
  memset(rs, 0, sizeof *rs);
  rs->peek = -2;
  *(JLineReaderState **)((char *)(intptr_t)self + 8) = rs;
}
void jc_jline_reader_shutdown(int64_t self) {
  JLineReaderState *rs = jl_reader_state(self);
  if (rs) rs->closed = 1;
}
int32_t jc_jline_nbr_read(int64_t self) {
  JLineReaderState *rs = jl_reader_state(self);
  return jl_read_byte_state(rs);
}
int32_t jc_jline_nbr_read_timeout(int64_t self, int64_t timeout) { (void)timeout; return jc_jline_nbr_read(self); }
int32_t jc_jline_nbr_peek(int64_t self, int64_t timeout) {
  (void)timeout;
  JLineReaderState *rs = jl_reader_state(self);
  if (!rs) return -1;
  if (rs->peek != -2) return rs->peek;
  rs->peek = jl_read_byte_state(rs);
  return rs->peek;
}
int32_t jc_jline_nbr_read_arr(int64_t self, int64_t arr, int32_t off, int32_t len) {
  if (!arr) return -1;
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0) off = 0;
  if (len < 0 || off + len > a->length) len = a->length - off;
  int count = 0;
  for (int i = 0; i < len; i++) {
    int c = jc_jline_nbr_read(self);
    if (c < 0) break;
    *(uint16_t *)(a->data + (size_t)(off + i) * 2) = (uint16_t)c;
    count++;
  }
  return count > 0 ? count : (len == 0 ? 0 : -1);
}
int32_t jc_jline_nbr_readBuffered(int64_t self, int64_t arr) {
  if (!arr) return -1;
  jc_array *a = (jc_array *)(intptr_t)arr;
  return jc_jline_nbr_read_arr(self, arr, 0, a->length);
}
int32_t jc_jline_nbr_readBuffered_to(int64_t self, int64_t arr, int64_t timeout) {
  (void)timeout;
  return jc_jline_nbr_readBuffered(self, arr);
}
int32_t jc_jline_nbr_readBuffered_range(int64_t self, int64_t arr, int32_t off, int32_t len, int64_t timeout) {
  (void)timeout;
  return jc_jline_nbr_read_arr(self, arr, off, len);
}
int32_t jc_jline_nbr_available(int64_t self) {
  JLineReaderState *rs = jl_reader_state(self);
  return rs && rs->peek != -2 ? 1 : 0;
}

/* InfoCmp / AttributedString */
int64_t jc_jline_infoCmp(int64_t termType) {
  (void)termType;
  return t_str("");
}
typedef struct { int64_t text; } JLineAS;
static JLineAS *jl_as_state(int64_t o) { return o ? *(JLineAS **)((char *)(intptr_t)o + 8) : NULL; }
static void jl_as_set(int64_t self, int64_t s) {
  JLineAS *st = (JLineAS *)GC_MALLOC(sizeof(JLineAS));
  st->text = s;
  *(JLineAS **)((char *)(intptr_t)self + 8) = st;
}
void jc_jline_as_init(int64_t self, int64_t csq) {
  int64_t s = csq ? jc_obj_toString(csq) : t_str("");
  jl_as_set(self, s);
}
void jc_jline_as_init_range(int64_t self, int64_t csq, int32_t start, int32_t end) {
  (void)start; (void)end;
  jc_jline_as_init(self, csq);
}
void jc_jline_as_init_style(int64_t self, int64_t csq, int64_t style) {
  (void)style;
  jc_jline_as_init(self, csq);
}
void jc_jline_as_init_range_style(int64_t self, int64_t csq, int32_t start, int32_t end, int64_t style) {
  (void)start; (void)end; (void)style;
  jc_jline_as_init(self, csq);
}
int64_t jc_jline_as_fromAnsi(int64_t s) {
  int64_t o = t_obj("jdk/internal/org/jline/utils/AttributedString");
  jl_as_set(o, s ? s : t_str(""));
  return o;
}
int64_t jc_jline_as_stripAnsi(int64_t s) { return s ? s : t_str(""); }
int32_t jc_jline_as_length(int64_t self) {
  JLineAS *st = jl_as_state(self);
  return st && st->text ? ((jc_string *)(intptr_t)st->text)->length : 0;
}
int64_t jc_jline_as_toString(int64_t self) {
  JLineAS *st = jl_as_state(self);
  return (st && st->text) ? st->text : t_str("");
}
int32_t jc_jline_as_charAt(int64_t self, int32_t i) {
  int64_t s = jc_jline_as_toString(self);
  jc_string *str = (jc_string *)(intptr_t)s;
  if (i < 0 || i >= str->length) return 0;
  return str->chars[i];
}
int64_t jc_jline_as_subseq(int64_t self, int32_t a, int32_t b) {
  int64_t s = jc_jline_as_toString(self);
  int64_t sub = jc_str_substring(s, a, b);
  int64_t o = t_obj("jdk/internal/org/jline/utils/AttributedString");
  jl_as_set(o, sub);
  return o;
}

/* ParsedLine */
typedef struct {
  int64_t line;
  int64_t words;
  int32_t cursor;
  int32_t word_index;
} JLinePL;
static JLinePL *jl_pl_state(int64_t o) { return o ? *(JLinePL **)((char *)(intptr_t)o + 8) : NULL; }

static int64_t jl_split_words(int64_t line) {
  char *s = t_cstr(line);
  int64_t list = t_list_new();
  char *p = s;
  while (*p) {
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) break;
    char *start = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    char save = *p;
    *p = 0;
    jc_list_add(list, t_str(start));
    *p = save;
    if (*p) p++;
  }
  return list;
}

void jc_jline_parsed_init(int64_t self, int64_t line, int32_t cursor) {
  JLinePL *pl = (JLinePL *)GC_MALLOC(sizeof(JLinePL));
  memset(pl, 0, sizeof *pl);
  pl->line = line ? line : t_str("");
  pl->words = jl_split_words(pl->line);
  pl->cursor = cursor;
  int32_t n = jc_list_size(pl->words);
  pl->word_index = n > 0 ? n - 1 : 0;
  *(JLinePL **)((char *)(intptr_t)self + 8) = pl;
}
static int64_t jl_make_parsed(int64_t line, int32_t cursor) {
  int64_t o = t_obj("jc/JLineParsedLine");
  jc_jline_parsed_init(o, line, cursor);
  return o;
}
int64_t jc_jline_pl_word(int64_t self) {
  JLinePL *pl = jl_pl_state(self);
  if (!pl || !pl->words) return t_str("");
  int n = jc_list_size(pl->words);
  if (n <= 0) return t_str("");
  return jc_list_get(pl->words, n - 1);
}
int32_t jc_jline_pl_wordCursor(int64_t self) {
  int64_t w = jc_jline_pl_word(self);
  return w ? ((jc_string *)(intptr_t)w)->length : 0;
}
int32_t jc_jline_pl_wordIndex(int64_t self) { JLinePL *pl = jl_pl_state(self); return pl ? pl->word_index : 0; }
int64_t jc_jline_pl_words(int64_t self) { JLinePL *pl = jl_pl_state(self); return pl ? pl->words : t_list_new(); }
int64_t jc_jline_pl_line(int64_t self) { JLinePL *pl = jl_pl_state(self); return pl ? pl->line : t_str(""); }
int32_t jc_jline_pl_cursor(int64_t self) { JLinePL *pl = jl_pl_state(self); return pl ? pl->cursor : 0; }
int64_t jc_jline_parser_parse(int64_t self, int64_t line, int32_t cursor, int64_t ctx) {
  (void)self; (void)ctx;
  return jl_make_parsed(line, cursor);
}
int64_t jc_jline_parser_parse2(int64_t self, int64_t line, int32_t cursor) {
  (void)self;
  return jl_make_parsed(line, cursor);
}

/* Buffer */
typedef struct { char *data; int32_t len, cap, cursor; } JLineBuf;
static JLineBuf *jl_buf_state(int64_t o) { return o ? *(JLineBuf **)((char *)(intptr_t)o + 8) : NULL; }
static void jl_buf_reserve(JLineBuf *b, int32_t extra) {
  if (!b || b->len + extra + 1 <= b->cap) return;
  int32_t nc = b->cap ? b->cap * 2 : 128;
  while (nc < b->len + extra + 1) nc *= 2;
  char *np = (char *)GC_MALLOC((size_t)nc);
  if (b->data && b->len) memcpy(np, b->data, (size_t)b->len);
  b->data = np;
  b->cap = nc;
}
static JLineBuf *jl_buf_of(int64_t self) {
  JLineBuf *b = jl_buf_state(self);
  if (b) return b;
  b = (JLineBuf *)GC_MALLOC(sizeof(JLineBuf));
  memset(b, 0, sizeof *b);
  jl_buf_reserve(b, 1);
  *(JLineBuf **)((char *)(intptr_t)self + 8) = b;
  return b;
}
void jc_jline_buffer_init(int64_t self) { jl_buf_of(self); }
void jc_jline_buf_write(int64_t self, int32_t c) {
  JLineBuf *b = jl_buf_of(self);
  if (c < 0) return;
  jl_buf_reserve(b, 1);
  if (b->cursor < 0) b->cursor = 0;
  if (b->cursor > b->len) b->cursor = b->len;
  memmove(b->data + b->cursor + 1, b->data + b->cursor, (size_t)(b->len - b->cursor));
  b->data[b->cursor++] = (char)c;
  b->len++;
  b->data[b->len] = 0;
}
void jc_jline_buf_write_seq(int64_t self, int64_t csq) {
  char *s = t_cstr(csq ? jc_obj_toString(csq) : 0);
  for (char *p = s; *p; p++) jc_jline_buf_write(self, (unsigned char)*p);
}
int32_t jc_jline_buf_cursor(int64_t self) { JLineBuf *b = jl_buf_state(self); return b ? b->cursor : 0; }
int32_t jc_jline_buf_length(int64_t self) { JLineBuf *b = jl_buf_state(self); return b ? b->len : 0; }
int32_t jc_jline_buf_atChar(int64_t self, int32_t i) {
  JLineBuf *b = jl_buf_state(self);
  return (b && i >= 0 && i < b->len) ? (unsigned char)b->data[i] : -1;
}
int32_t jc_jline_buf_currChar(int64_t self) {
  JLineBuf *b = jl_buf_state(self);
  return (b && b->cursor < b->len) ? (unsigned char)b->data[b->cursor] : -1;
}
int32_t jc_jline_buf_prevChar(int64_t self) {
  JLineBuf *b = jl_buf_state(self);
  return (b && b->cursor > 0) ? (unsigned char)b->data[b->cursor - 1] : -1;
}
int32_t jc_jline_buf_nextChar(int64_t self) {
  JLineBuf *b = jl_buf_state(self);
  return (b && b->cursor + 1 < b->len) ? (unsigned char)b->data[b->cursor + 1] : -1;
}
int32_t jc_jline_buf_cursor_set(int64_t self, int32_t i) {
  JLineBuf *b = jl_buf_of(self);
  if (i < 0 || i > b->len) return 0;
  b->cursor = i;
  return 1;
}
int32_t jc_jline_buf_move(int64_t self, int32_t n) {
  JLineBuf *b = jl_buf_of(self);
  int32_t nc = b->cursor + n;
  if (nc < 0) nc = 0;
  if (nc > b->len) nc = b->len;
  b->cursor = nc;
  return n - (nc - (b->cursor - n));
}
int32_t jc_jline_buf_clear(int64_t self) {
  JLineBuf *b = jl_buf_of(self);
  b->len = 0; b->cursor = 0;
  if (b->data) b->data[0] = 0;
  return 1;
}
int32_t jc_jline_buf_backspace(int64_t self) {
  JLineBuf *b = jl_buf_of(self);
  if (b->cursor <= 0) return 0;
  memmove(b->data + b->cursor - 1, b->data + b->cursor, (size_t)(b->len - b->cursor));
  b->cursor--; b->len--;
  b->data[b->len] = 0;
  return 1;
}
int32_t jc_jline_buf_backspace_n(int64_t self, int32_t n) {
  int32_t c = 0;
  while (c < n && jc_jline_buf_backspace(self)) c++;
  return c;
}
int32_t jc_jline_buf_delete(int64_t self) {
  JLineBuf *b = jl_buf_of(self);
  if (b->cursor >= b->len) return 0;
  memmove(b->data + b->cursor, b->data + b->cursor + 1, (size_t)(b->len - b->cursor - 1));
  b->len--;
  b->data[b->len] = 0;
  return 1;
}
int32_t jc_jline_buf_delete_n(int64_t self, int32_t n) {
  int32_t c = 0;
  while (c < n && jc_jline_buf_delete(self)) c++;
  return c;
}
int32_t jc_jline_buf_currChar_set(int64_t self, int32_t c) {
  JLineBuf *b = jl_buf_state(self);
  if (!b || b->cursor < 0 || b->cursor >= b->len) return 0;
  b->data[b->cursor] = (char)c;
  return 1;
}
int64_t jc_jline_buf_line(int64_t self) {
  JLineBuf *b = jl_buf_state(self);
  if (!b) return t_str("");
  return jc_string_from_utf8(b->data ? b->data : "", b->len);
}
int64_t jc_jline_buf_substring(int64_t self, int32_t start) {
  JLineBuf *b = jl_buf_state(self);
  if (!b) return t_str("");
  if (start < 0) start = 0;
  if (start > b->len) start = b->len;
  return jc_string_from_utf8(b->data + start, b->len - start);
}
int64_t jc_jline_buf_substring2(int64_t self, int32_t start, int32_t end) {
  JLineBuf *b = jl_buf_state(self);
  if (!b) return t_str("");
  if (start < 0) start = 0;
  if (end > b->len) end = b->len;
  if (end < start) end = start;
  return jc_string_from_utf8(b->data + start, end - start);
}
int64_t jc_jline_buf_upToCursor(int64_t self) {
  JLineBuf *b = jl_buf_state(self);
  int32_t c = b ? b->cursor : 0;
  return jc_jline_buf_substring2(self, 0, c);
}
int64_t jc_jline_buf_copy(int64_t self) {
  int64_t o = t_obj("jc/JLineBuffer");
  JLineBuf *src = jl_buf_state(self);
  JLineBuf *dst = jl_buf_of(o);
  if (src) {
    jl_buf_reserve(dst, src->len + 1);
    if (src->len) memcpy(dst->data, src->data, (size_t)src->len);
    dst->len = src->len;
    dst->cursor = src->cursor;
    dst->data[dst->len] = 0;
  }
  return o;
}
void jc_jline_buf_copyFrom(int64_t self, int64_t other) {
  JLineBuf *d = jl_buf_of(self), *s = jl_buf_state(other);
  if (!s) return;
  jl_buf_reserve(d, s->len + 1);
  if (s->len) memcpy(d->data, s->data, (size_t)s->len);
  d->len = s->len; d->cursor = s->cursor; d->data[d->len] = 0;
}
void jc_jline_buf_zeroOut(int64_t self) {
  JLineBuf *b = jl_buf_of(self);
  b->len = 0; b->cursor = 0;
  if (b->data) b->data[0] = 0;
}

/* History */
typedef struct { int64_t list; int32_t index; } JLineHist;
static JLineHist *jl_hist_state(int64_t o) { return o ? *(JLineHist **)((char *)(intptr_t)o + 8) : NULL; }
void jc_jline_history_init(int64_t self) {
  JLineHist *h = (JLineHist *)GC_MALLOC(sizeof(JLineHist));
  h->list = t_list_new();
  h->index = 0;
  *(JLineHist **)((char *)(intptr_t)self + 8) = h;
}
static void jl_hist_add_str(int64_t self, int64_t s) {
  JLineHist *h = jl_hist_state(self);
  if (!h || !s) return;
  jc_list_add(h->list, s);
  h->index = jc_list_size(h->list);
}
void jc_jline_hist_attach(int64_t self, int64_t lr) { (void)self; (void)lr; }
void jc_jline_hist_noop(int64_t self) { (void)self; }
int32_t jc_jline_hist_size(int64_t self) { JLineHist *h = jl_hist_state(self); return h ? jc_list_size(h->list) : 0; }
int32_t jc_jline_hist_empty(int64_t self) { return jc_jline_hist_size(self) == 0; }
int32_t jc_jline_hist_index(int64_t self) { JLineHist *h = jl_hist_state(self); return h ? h->index : 0; }
int32_t jc_jline_hist_first(int64_t self) { (void)self; return 0; }
int32_t jc_jline_hist_last(int64_t self) { return jc_jline_hist_size(self) - 1; }
int64_t jc_jline_hist_get(int64_t self, int32_t i) {
  JLineHist *h = jl_hist_state(self);
  if (!h || i < 0 || i >= jc_list_size(h->list)) return 0;
  return jc_list_get(h->list, i);
}
void jc_jline_hist_add(int64_t self, int64_t s) { jl_hist_add_str(self, s); }
void jc_jline_hist_add_time(int64_t self, int64_t t, int64_t s) { (void)t; jl_hist_add_str(self, s); }
int64_t jc_jline_hist_current(int64_t self) {
  JLineHist *h = jl_hist_state(self);
  if (!h) return 0;
  int n = jc_list_size(h->list);
  if (h->index < 0 || h->index >= n) return 0;
  return jc_list_get(h->list, h->index);
}
int32_t jc_jline_hist_previous(int64_t self) {
  JLineHist *h = jl_hist_state(self);
  if (!h || h->index <= 0) return 0;
  h->index--;
  return 1;
}
int32_t jc_jline_hist_next(int64_t self) {
  JLineHist *h = jl_hist_state(self);
  if (!h || h->index >= jc_list_size(h->list)) return 0;
  h->index++;
  return 1;
}
int32_t jc_jline_hist_moveToFirst(int64_t self) {
  JLineHist *h = jl_hist_state(self);
  if (!h || jc_list_size(h->list) == 0) return 0;
  h->index = 0; return 1;
}
int32_t jc_jline_hist_moveToLast(int64_t self) {
  JLineHist *h = jl_hist_state(self);
  int n = h ? jc_list_size(h->list) : 0;
  if (!h || n == 0) return 0;
  h->index = n - 1; return 1;
}
int32_t jc_jline_hist_moveTo(int64_t self, int32_t i) {
  JLineHist *h = jl_hist_state(self);
  if (!h || i < 0 || i >= jc_list_size(h->list)) return 0;
  h->index = i; return 1;
}
void jc_jline_hist_moveToEnd(int64_t self) { JLineHist *h = jl_hist_state(self); if (h) h->index = jc_list_size(h->list); }
void jc_jline_hist_reset(int64_t self) { jc_jline_hist_moveToEnd(self); }
int64_t jc_jline_hist_iterator(int64_t self) {
  JLineHist *h = jl_hist_state(self);
  return h ? jc_list_iterator(h->list) : 0;
}

/* Candidate */
typedef struct {
  int64_t value, displ, group, descr, suffix, key;
  int32_t complete, sort;
} JLineCand;
static JLineCand *jl_cand_state(int64_t o) { return o ? *(JLineCand **)((char *)(intptr_t)o + 8) : NULL; }
static int64_t jl_cand_new(void) {
  int64_t o = t_obj("jdk/internal/org/jline/reader/Candidate");
  JLineCand *c = (JLineCand *)GC_MALLOC(sizeof(JLineCand));
  memset(c, 0, sizeof *c);
  c->complete = 1;
  *(JLineCand **)((char *)(intptr_t)o + 8) = c;
  return o;
}
void jc_jline_cand_init1(int64_t self, int64_t v) {
  JLineCand *c = (JLineCand *)GC_MALLOC(sizeof(JLineCand));
  memset(c, 0, sizeof *c);
  c->value = v; c->displ = v; c->group = t_str(""); c->descr = t_str("");
  c->suffix = t_str(""); c->key = t_str(""); c->complete = 1;
  *(JLineCand **)((char *)(intptr_t)self + 8) = c;
}
void jc_jline_cand_init7(int64_t self, int64_t value, int64_t displ, int64_t group, int64_t descr, int64_t suffix, int64_t key, int32_t complete) {
  JLineCand *c = (JLineCand *)GC_MALLOC(sizeof(JLineCand));
  memset(c, 0, sizeof *c);
  c->value = value; c->displ = displ ? displ : value; c->group = group ? group : t_str("");
  c->descr = descr ? descr : t_str(""); c->suffix = suffix ? suffix : t_str("");
  c->key = key ? key : t_str(""); c->complete = complete != 0; c->sort = 0;
  *(JLineCand **)((char *)(intptr_t)self + 8) = c;
}
void jc_jline_cand_init8(int64_t self, int64_t value, int64_t displ, int64_t group, int64_t descr, int64_t suffix, int64_t key, int32_t complete, int32_t sort) {
  jc_jline_cand_init7(self, value, displ, group, descr, suffix, key, complete);
  JLineCand *c = jl_cand_state(self);
  if (c) c->sort = sort;
}
int64_t jc_jline_cand_value(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->value : 0; }
int64_t jc_jline_cand_displ(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->displ : 0; }
int64_t jc_jline_cand_group(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->group : 0; }
int64_t jc_jline_cand_descr(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->descr : 0; }
int64_t jc_jline_cand_suffix(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->suffix : 0; }
int64_t jc_jline_cand_key(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->key : 0; }
int32_t jc_jline_cand_complete(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->complete : 0; }
int32_t jc_jline_cand_sort(int64_t self) { JLineCand *c = jl_cand_state(self); return c ? c->sort : 0; }
int32_t jc_jline_cand_compare(int64_t self, int64_t other) {
  JLineCand *a = jl_cand_state(self), *b = jl_cand_state(other);
  if (!a || !b) return 0;
  if (a->sort != b->sort) return a->sort < b->sort ? -1 : 1;
  if (!a->value || !b->value) return a->value == b->value ? 0 : (a->value ? 1 : -1);
  return jc_str_compareTo(a->value, b->value);
}
int32_t jc_jline_cand_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (!self || !other) return 0;
  int64_t a = jc_jline_cand_value(self), b = jc_jline_cand_value(other);
  return a && b && jc_str_equals(a, b);
}
int32_t jc_jline_cand_hash(int64_t self) { int64_t v = jc_jline_cand_value(self); return v ? jc_str_hashCode(v) : 0; }
int64_t jc_jline_cand_toString(int64_t self) { int64_t v = jc_jline_cand_value(self); return v ? v : jc_jline_emptyString0(); }

/* LineReaderBuilder */
typedef struct {
  int64_t terminal, history, variables, options, app_name;
  int64_t parser, highlighter, expander, completer, completion_matcher;
} JLineLRB;
typedef struct {
  int64_t terminal, history, variables, options, buffer, parsed, app_name, last_line;
  char *keymap;
  int32_t suggestion;
} JLineLR;
static JLineLRB *jl_lrb_state(int64_t o) { return o ? *(JLineLRB **)((char *)(intptr_t)o + 8) : NULL; }
int64_t jc_jline_lrb_new(void) {
  int64_t o = t_obj("jdk/internal/org/jline/reader/LineReaderBuilder");
  JLineLRB *b = (JLineLRB *)GC_MALLOC(sizeof(JLineLRB));
  memset(b, 0, sizeof *b);
  b->variables = t_map_new();
  b->options = t_map_new();
  b->app_name = t_str("app");
  *(JLineLRB **)((char *)(intptr_t)o + 8) = b;
  return o;
}
int64_t jc_jline_lrb_self(int64_t self, int64_t arg) { (void)arg; return self; }
int64_t jc_jline_lrb_terminal(int64_t self, int64_t t) { JLineLRB *b = jl_lrb_state(self); if (b) b->terminal = t; return self; }
int64_t jc_jline_lrb_appName(int64_t self, int64_t n) { JLineLRB *b = jl_lrb_state(self); if (b) b->app_name = n; return self; }
int64_t jc_jline_lrb_variables(int64_t self, int64_t m) { JLineLRB *b = jl_lrb_state(self); if (b && m) b->variables = m; return self; }
int64_t jc_jline_lrb_variable(int64_t self, int64_t k, int64_t v) {
  JLineLRB *b = jl_lrb_state(self);
  if (b && b->variables) jc_map_put(b->variables, k, v);
  return self;
}
int64_t jc_jline_lrb_option(int64_t self, int64_t opt, int32_t v) {
  JLineLRB *b = jl_lrb_state(self);
  if (b && b->options) jc_map_put(b->options, opt, t_box_bool(v));
  return self;
}
int64_t jc_jline_lrb_history(int64_t self, int64_t h) { JLineLRB *b = jl_lrb_state(self); if (b) b->history = h; return self; }
int64_t jc_jline_lrb_build(int64_t self) {
  JLineLRB *b = jl_lrb_state(self);
  int64_t term = b ? b->terminal : 0;
  if (!term) term = jc_jline_builder_terminal();
  int64_t lr = t_obj("jc/JLineLineReader");
  JLineLR *st = (JLineLR *)GC_MALLOC(sizeof(JLineLR));
  memset(st, 0, sizeof *st);
  st->terminal = term;
  st->history = (b && b->history) ? b->history : 0;
  if (!st->history) {
    st->history = t_obj("jc/JLineHistory");
    jc_jline_history_init(st->history);
  }
  st->variables = (b && b->variables) ? b->variables : t_map_new();
  st->options = (b && b->options) ? b->options : t_map_new();
  st->app_name = (b && b->app_name) ? b->app_name : t_str("app");
  st->buffer = t_obj("jc/JLineBuffer");
  jc_jline_buffer_init(st->buffer);
  st->keymap = t_dup("main");
  st->suggestion = jc_tools_enum_const(9, 0);
  *(JLineLR **)((char *)(intptr_t)lr + 8) = st;
  return lr;
}

/* LineReader implementation */
static JLineLR *jl_lr_state(int64_t o) { return o ? *(JLineLR **)((char *)(intptr_t)o + 8) : NULL; }

static void jl_throw_eof(int64_t partial) {
  int64_t o = t_obj("jdk/internal/org/jline/reader/EndOfFileException");
  jc_throwable_init(o, 0);
  *(int64_t *)((char *)(intptr_t)o + 40) = partial;
  jc_throw(o);
}

static int64_t jl_lr_read_common(int64_t self, int64_t prompt) {
  JLineLR *st = jl_lr_state(self);
  if (!st) return t_str("");
  JLineTerm *t = jl_term_state(st->terminal);
  if (!t) return t_str("");
  if (prompt) {
    int64_t w = jc_jline_term_writer(st->terminal);
    if (w) {
      jc_writer_write_str(w, prompt);
      jc_writer_flush(w);
    }
  }
  int64_t reader = jc_jline_term_reader(st->terminal);
  int32_t cap = 128, len = 0;
  int32_t sawEol = 0;
  char *buf = (char *)GC_MALLOC((size_t)cap);
  for (;;) {
    int32_t c = jc_jline_nbr_read(reader);
    if (c < 0) break;
    if (c == '\n') { sawEol = 1; break; }
    if (c == '\r') {
      int32_t next = jc_jline_nbr_peek(reader, 0);
      if (next == '\n') (void)jc_jline_nbr_read(reader);
      sawEol = 1;
      break;
    }
    if (len + 2 >= cap) {
      int32_t nc = cap * 2;
      char *nb = (char *)GC_MALLOC((size_t)nc);
      memcpy(nb, buf, (size_t)len);
      buf = nb; cap = nc;
    }
    buf[len++] = (char)c;
  }
  if (len == 0 && !sawEol) jl_throw_eof(0);
  buf[len] = 0;
  int64_t line = jc_string_from_utf8(buf, len);
  if (st->history) jl_hist_add_str(st->history, line);
  st->last_line = line;
  if (st->buffer) jc_jline_buf_zeroOut(st->buffer);
  st->parsed = 0;
  return line;
}

int64_t jc_jline_lr_readLine0(int64_t self) { return jl_lr_read_common(self, 0); }
int64_t jc_jline_lr_readLine_char(int64_t self, int64_t mask) { (void)mask; return jl_lr_read_common(self, 0); }
int64_t jc_jline_lr_readLine_prompt(int64_t self, int64_t prompt) { return jl_lr_read_common(self, prompt); }
int64_t jc_jline_lr_readLine_prompt_char(int64_t self, int64_t prompt, int64_t mask) { (void)mask; return jl_lr_read_common(self, prompt); }
int64_t jc_jline_lr_readLine_prompt_char_null(int64_t self, int64_t prompt, int64_t mask, int64_t buff) {
  (void)mask; (void)buff; return jl_lr_read_common(self, prompt);
}
int64_t jc_jline_lr_readLine_prompt2(int64_t self, int64_t prompt, int64_t right, int64_t mask, int64_t buff) {
  (void)right; (void)mask; (void)buff; return jl_lr_read_common(self, prompt);
}
int64_t jc_jline_lr_readLine_mask(int64_t self, int64_t prompt, int64_t right, int64_t mask, int64_t buff) {
  (void)right; (void)mask; (void)buff; return jl_lr_read_common(self, prompt);
}
void jc_jline_lr_printAbove(int64_t self, int64_t s) {
  JLineLR *st = jl_lr_state(self);
  if (!st) return;
  JLineTerm *t = jl_term_state(st->terminal);
  if (!t) return;
  int64_t w = jc_jline_term_writer(st->terminal);
  if (w) {
    if (s) jc_writer_write_str(w, s);
    jc_writer_newLine(w);
    jc_writer_flush(w);
  }
}
void jc_jline_lr_printAbove_attr(int64_t self, int64_t as) {
  jc_jline_lr_printAbove(self, jc_jline_as_toString(as));
}
int64_t jc_jline_lr_variables(int64_t self) {
  JLineLR *st = jl_lr_state(self);
  if (!st) return 0;
  if (!st->variables) st->variables = t_map_new();
  return st->variables;
}
int64_t jc_jline_lr_getVariable(int64_t self, int64_t key) {
  int64_t m = jc_jline_lr_variables(self);
  return (m && key) ? jc_map_get(m, key) : 0;
}
void jc_jline_lr_setVariable(int64_t self, int64_t key, int64_t val) {
  int64_t m = jc_jline_lr_variables(self);
  if (m && key) jc_map_put(m, key, val);
}
int64_t jc_jline_lr_setVariable_self(int64_t self, int64_t key, int64_t val) {
  jc_jline_lr_setVariable(self, key, val);
  return self;
}
int64_t jc_jline_lr_option_self(int64_t self, int64_t opt, int32_t v) {
  JLineLR *st = jl_lr_state(self);
  if (st && st->options) jc_map_put(st->options, opt, t_box_bool(v));
  return self;
}
int32_t jc_jline_lr_isSet(int64_t self, int64_t opt) {
  JLineLR *st = jl_lr_state(self);
  if (!st || !st->options || !opt) return 0;
  if (!jc_map_contains(st->options, opt)) return 0;
  int64_t v = jc_map_get(st->options, opt);
  return v ? (jc_unbox(v) != 0) : 0;
}
void jc_jline_lr_setOpt(int64_t self, int64_t opt) {
  JLineLR *st = jl_lr_state(self);
  if (st && st->options && opt) jc_map_put(st->options, opt, t_box_bool(1));
}
void jc_jline_lr_unsetOpt(int64_t self, int64_t opt) {
  JLineLR *st = jl_lr_state(self);
  if (st && st->options && opt) jc_map_put(st->options, opt, t_box_bool(0));
}
int64_t jc_jline_lr_terminal(int64_t self) { JLineLR *st = jl_lr_state(self); return st ? st->terminal : 0; }
int64_t jc_jline_lr_buffer(int64_t self) { JLineLR *st = jl_lr_state(self); return st ? st->buffer : 0; }
int64_t jc_jline_lr_appName(int64_t self) { JLineLR *st = jl_lr_state(self); return st ? st->app_name : t_str(""); }
int64_t jc_jline_lr_history(int64_t self) { JLineLR *st = jl_lr_state(self); return st ? st->history : 0; }
int64_t jc_jline_lr_keyMap(int64_t self) { JLineLR *st = jl_lr_state(self); return t_str(st && st->keymap ? st->keymap : "main"); }
int32_t jc_jline_lr_setKeyMap(int64_t self, int64_t s) {
  JLineLR *st = jl_lr_state(self);
  if (st && s) st->keymap = t_dup(t_cstr(s));
  return 1;
}
int64_t jc_jline_lr_parsedLine(int64_t self) {
  JLineLR *st = jl_lr_state(self);
  if (!st) return 0;
  if (!st->parsed) {
    int64_t line = st->last_line ? st->last_line : t_str("");
    int32_t cursor = ((jc_string *)(intptr_t)line)->length;
    st->parsed = jl_make_parsed(line, cursor);
  }
  return st->parsed;
}
int64_t jc_jline_lr_region(int64_t self) { (void)self; return jc_tools_enum_const(8, 0); }
int64_t jc_jline_lr_suggestion(int64_t self) {
  JLineLR *st = jl_lr_state(self);
  return (st && st->suggestion) ? st->suggestion : jc_tools_enum_const(9, 0);
}
void jc_jline_lr_init(int64_t self) {
  JLineLR *st = (JLineLR *)GC_MALLOC(sizeof(JLineLR));
  memset(st, 0, sizeof *st);
  st->variables = t_map_new();
  st->options = t_map_new();
  st->buffer = t_obj("jc/JLineBuffer");
  jc_jline_buffer_init(st->buffer);
  st->keymap = t_dup("main");
  st->suggestion = jc_tools_enum_const(9, 0);
  st->app_name = t_str("app");
  *(JLineLR **)((char *)(intptr_t)self + 8) = st;
}

int32_t jc_jline_option_isSet(int64_t self, int64_t map) {
  (void)self;
  if (!map) return 0;
  return jc_map_contains(map, self) ? 1 : 0;
}
int32_t jc_jline_option_isDef(int64_t self) { (void)self; return 0; }

/* JLine exceptions */
void jc_jline_eof_init0(int64_t self) { jc_throwable_init(self, 0); *(int64_t *)((char *)(intptr_t)self + 40) = 0; }
void jc_jline_eof_init(int64_t self, int64_t msg) { jc_throwable_init(self, msg); *(int64_t *)((char *)(intptr_t)self + 40) = msg; }
void jc_jline_eof_init_cause(int64_t self, int64_t msg, int64_t cause) { jc_throwable_init_cause(self, msg, cause); *(int64_t *)((char *)(intptr_t)self + 40) = msg; }
void jc_jline_eof_init_cause_only(int64_t self, int64_t cause) { jc_throwable_init_cause_only(self, cause); *(int64_t *)((char *)(intptr_t)self + 40) = 0; }
void jc_jline_eof_init_full(int64_t self, int64_t msg, int64_t cause, int32_t a, int32_t b) {
  (void)a; (void)b;
  jc_throwable_init_cause(self, msg, cause);
  *(int64_t *)((char *)(intptr_t)self + 40) = msg;
}
int64_t jc_jline_eof_partial(int64_t self, int64_t p) {
  *(int64_t *)((char *)(intptr_t)self + 40) = p;
  return self;
}
int64_t jc_jline_eof_getPartial(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 40); }
void jc_jline_uie_init(int64_t self, int64_t msg) { jc_throwable_init(self, msg); *(int64_t *)((char *)(intptr_t)self + 40) = msg; }
void jc_jline_uie_init_cause(int64_t self, int64_t cause) { jc_throwable_init_cause_only(self, cause); *(int64_t *)((char *)(intptr_t)self + 40) = 0; }
int64_t jc_jline_uie_getPartial(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 40); }
void jc_jline_syntax_init(int64_t self, int32_t a, int32_t b, int64_t msg) {
  jc_throwable_init(self, msg);
  *(int32_t *)((char *)(intptr_t)self + 40) = b;
  *(int32_t *)((char *)(intptr_t)self + 48) = a;
}

/* ================================================================= JVMCI */

static int32_t jvmci_kind_id(int64_t kindObj) {
  if (!kindObj) return 10;
  int o = jc_enum_ordinal(kindObj);
  return (o >= 0 && o < 11) ? o : 10;
}

static const char *const jk_java_names[11] = {
  "boolean", "byte", "short", "char", "int", "float", "long", "double",
  "Object", "void", "<illegal>"
};
static const char jk_type_chars[11] = {'Z','B','S','C','I','F','J','D','L','V','?'};
static const int jk_basic_types[11] = {4,8,9,5,10,6,11,7,12,0,0};
static const int jk_slot_counts[11] = {1,1,1,1,1,1,2,2,1,0,0};
static const int jk_stack_kinds[11] = {4,4,4,4,4,5,6,7,8,9,10};
static const char *const jk_java_classes[11] = {
  "boolean","byte","short","char","int","float","long","double",
  "java/lang/Object","void",NULL
};
static const char *const jk_boxed_classes[11] = {
  "java/lang/Boolean","java/lang/Byte","java/lang/Short","java/lang/Character",
  "java/lang/Integer","java/lang/Float","java/lang/Long","java/lang/Double",
  NULL,NULL,NULL
};
static const int64_t jk_min[8] = {0, -128, -32768, 0, -2147483648LL, 1,
  (-9223372036854775807LL - 1LL), 1};
static const int64_t jk_max[8] = {1, 127, 32767, 65535, 2147483647LL, 2139095039LL,
  9223372036854775807LL, 9218868437227405311LL};
static const int jk_bytes[11] = {1,1,2,2,4,4,8,8,8,0,0};
static const int jk_bits[11] = {1,8,16,16,32,32,64,64,64,0,0};

int32_t jc_jvmci_kind_slotCount(int64_t self) { return jk_slot_counts[jvmci_kind_id(self)]; }
int32_t jc_jvmci_kind_needsTwoSlots(int64_t self) { int k = jvmci_kind_id(self); return k == 6 || k == 7; }
int32_t jc_jvmci_kind_typeChar(int64_t self) { return jk_type_chars[jvmci_kind_id(self)]; }
int32_t jc_jvmci_kind_basicType(int64_t self) { return jk_basic_types[jvmci_kind_id(self)]; }
int64_t jc_jvmci_kind_javaName(int64_t self) { return t_str(jk_java_names[jvmci_kind_id(self)]); }
int32_t jc_jvmci_kind_isPrimitive(int64_t self) { return jvmci_kind_id(self) <= 9; }
int64_t jc_jvmci_kind_stackKind(int64_t self) {
  int id = jvmci_kind_id(self);
  int target = jk_stack_kinds[id];
  return jc_tools_enum_const(11, target);
}
int32_t jc_jvmci_kind_isNumericInteger(int64_t self) {
  int id = jvmci_kind_id(self);
  return id == 0 || (id >= 1 && id <= 4) || id == 6;
}
int32_t jc_jvmci_kind_isUnsigned(int64_t self) { int id = jvmci_kind_id(self); return id == 0 || id == 3; }
int32_t jc_jvmci_kind_isNumericFloat(int64_t self) { int id = jvmci_kind_id(self); return id == 5 || id == 7; }
int32_t jc_jvmci_kind_isObject(int64_t self) { return jvmci_kind_id(self) == 8; }
int64_t jc_jvmci_kind_fromTypeString(int64_t s) {
  char *str = t_cstr(s);
  int id = 8;
  if (strlen(str) == 1) {
    for (int i = 0; i < 10; i++) if (jk_type_chars[i] == str[0]) { id = i; break; }
  } else if (str[0] == '[') {
    id = 8;
  } else {
    for (int i = 0; i <= 8; i++) {
      if (strcmp(str, jk_java_names[i]) == 0) { id = i; break; }
      if (i <= 7 && strcmp(str, jk_boxed_classes[i] + strlen("java/lang/")) == 0) { id = i; break; }
    }
  }
  return jc_tools_enum_const(11, id);
}
int64_t jc_jvmci_kind_fromWordSize(int32_t n) {
  int id = 4;
  if (n <= 1) id = 1;
  else if (n == 2) id = 2;
  else if (n == 8) id = 6;
  return jc_tools_enum_const(11, id);
}
int64_t jc_jvmci_kind_fromTypeChar(int32_t c) {
  int id = 10;
  for (int i = 0; i < 11; i++) if (jk_type_chars[i] == (char)c) { id = i; break; }
  return jc_tools_enum_const(11, id);
}
int64_t jc_jvmci_kind_fromClass(int64_t cls) {
  int id = 8;
  if (cls) {
    jc_class *k = NULL;
    if (jc_is_class_ptr(cls)) k = (jc_class *)(intptr_t)cls;
    else if (jc_is_class_object(cls)) k = (jc_class *)(intptr_t)cls;
    if (k && k->name) {
      if (k->name[0] == '[') id = 8;
      else {
        for (int i = 0; i < 11; i++) {
          if (jk_java_classes[i] && strcmp(k->name, jk_java_classes[i]) == 0) { id = i; break; }
          if (jk_boxed_classes[i] && strcmp(k->name, jk_boxed_classes[i]) == 0) { id = i; break; }
        }
      }
    }
  }
  return jc_tools_enum_const(11, id);
}
int64_t jc_jvmci_kind_toClass(int64_t self) {
  int id = jvmci_kind_id(self);
  if (id >= 11 || !jk_java_classes[id]) return 0;
  jc_class *k = jc_class_for_name(jk_java_classes[id]);
  return (int64_t)(intptr_t)k;
}
int64_t jc_jvmci_kind_toBoxedClass(int64_t self) {
  int id = jvmci_kind_id(self);
  if (id >= 11 || !jk_boxed_classes[id]) return 0;
  jc_class *k = jc_class_for_name(jk_boxed_classes[id]);
  return (int64_t)(intptr_t)k;
}
int64_t jc_jvmci_kind_format(int64_t self, int64_t v) {
  (void)self;
  if (!v) return t_str("null");
  return jc_obj_toString(v);
}
int64_t jc_jvmci_kind_minValue(int64_t self) {
  int id = jvmci_kind_id(self);
  if (id >= 8) { t_throw("java/lang/IllegalArgumentException", "illegal call to minValue"); return 0; }
  return jk_min[id];
}
int64_t jc_jvmci_kind_maxValue(int64_t self) {
  int id = jvmci_kind_id(self);
  if (id >= 8) { t_throw("java/lang/IllegalArgumentException", "illegal call to maxValue"); return 0; }
  return jk_max[id];
}
int32_t jc_jvmci_kind_byteCount(int64_t self) { return jk_bytes[jvmci_kind_id(self)]; }
int32_t jc_jvmci_kind_bitCount(int64_t self) { return jk_bits[jvmci_kind_id(self)]; }

/* PrimitiveConstant / JavaConstant: kind@8 int32, raw@16 int64 */
typedef struct { int32_t kind; int32_t pad; int64_t raw; } JvmciConstObj;

static JvmciConstObj *jvmci_const_of(int64_t o) {
  if (!o) return NULL;
  return (JvmciConstObj *)((char *)(intptr_t)o + 8);
}

static int64_t jvmci_const_new(int32_t kind, int64_t raw) {
  int64_t o = t_obj("jdk/vm/ci/meta/PrimitiveConstant");
  JvmciConstObj *c = jvmci_const_of(o);
  if (c) { c->kind = kind; c->raw = raw; }
  return o;
}

static int64_t g_jvmci_consts[14];
int64_t jc_jvmci_java_const(int32_t id) {
  if (id < 0 || id >= 14) id = 13;
  if (g_jvmci_consts[id]) return g_jvmci_consts[id];
  int32_t kind = 8;
  int64_t raw = 0;
  switch (id) {
    case 0: kind = 8; raw = 0; break;              /* NULL_POINTER */
    case 1: kind = 4; raw = -1; break;             /* INT_MINUS_1 */
    case 2: kind = 4; raw = 0; break;              /* INT_0 */
    case 3: kind = 4; raw = 1; break;              /* INT_1 */
    case 4: kind = 4; raw = 2; break;              /* INT_2 */
    case 5: kind = 6; raw = 0; break;              /* LONG_0 */
    case 6: kind = 6; raw = 1; break;              /* LONG_1 */
    case 7: kind = 5; raw = 0; break;              /* FLOAT_0 */
    case 8: kind = 5; raw = 0x3f800000LL; break;   /* FLOAT_1 */
    case 9: kind = 7; raw = 0; break;              /* DOUBLE_0 */
    case 10: kind = 7; raw = 0x3ff0000000000000LL; break; /* DOUBLE_1 */
    case 11: kind = 0; raw = 1; break;             /* TRUE */
    case 12: kind = 0; raw = 0; break;             /* FALSE */
    default: kind = 10; raw = 0; break;            /* ILLEGAL */
  }
  g_jvmci_consts[id] = jvmci_const_new(kind, raw);
  return g_jvmci_consts[id];
}
static int64_t g_jvmci_const_cache[512];
int64_t jc_jvmci_const_forKind(int64_t kindObj, int64_t raw) {
  int32_t kind = jvmci_kind_id(kindObj);
  if (kind == 5) raw = (int64_t)(uint32_t)raw;
  return jvmci_const_new(kind, raw);
}
int64_t jc_jvmci_const_forDouble(int64_t bits) { return jvmci_const_new(7, bits); }
int64_t jc_jvmci_const_forFloat(int64_t bits) { return jvmci_const_new(5, (int64_t)(uint32_t)bits); }
int64_t jc_jvmci_const_forLong(int64_t v) { return jvmci_const_new(6, v); }
int64_t jc_jvmci_const_forInt(int64_t v) { return jvmci_const_new(4, (int64_t)(int32_t)v); }
int64_t jc_jvmci_const_forByte(int64_t v) { return jvmci_const_new(1, (int64_t)(int8_t)v); }
int64_t jc_jvmci_const_forBoolean(int64_t v) { return jvmci_const_new(0, v ? 1 : 0); }
int64_t jc_jvmci_const_forChar(int64_t v) { return jvmci_const_new(3, (int64_t)(uint16_t)v); }
int64_t jc_jvmci_const_forShort(int64_t v) { return jvmci_const_new(2, (int64_t)(int16_t)v); }
int64_t jc_jvmci_const_forIllegal(void) { return jc_jvmci_java_const(13); }
int64_t jc_jvmci_const_defaultFor(int64_t kindObj) {
  int k = jvmci_kind_id(kindObj);
  switch (k) {
    case 0: return jc_jvmci_java_const(12);
    case 1: case 2: case 3: case 4: return jc_jvmci_java_const(2);
    case 5: return jc_jvmci_java_const(7);
    case 6: return jc_jvmci_java_const(5);
    case 7: return jc_jvmci_java_const(9);
    case 8: return jc_jvmci_java_const(0);
    default: return jc_jvmci_java_const(13);
  }
}
int64_t jc_jvmci_const_forPrimitiveInt(int32_t type, int64_t raw) {
  int kind = 4;
  switch (type) {
    case 0: kind = 0; break;
    case 1: kind = 1; break;
    case 2: kind = 2; break;
    case 3: kind = 3; break;
    case 4: kind = 4; break;
    case 5: kind = 5; break;
    case 6: kind = 6; break;
    case 7: kind = 7; break;
    default: kind = 4; break;
  }
  return jvmci_const_new(kind, raw);
}
int64_t jc_jvmci_const_forBoxed(int64_t obj) {
  if (!obj) return jc_jvmci_java_const(0);
  jc_class *k = jc_class_of(obj);
  int kind = 4;
  if (k && k->name) {
    for (int i = 0; i < 8; i++) if (strcmp(k->name, jk_boxed_classes[i]) == 0) { kind = i; break; }
  }
  int64_t raw = jc_unbox(obj);
  if (kind == 5) raw = (int64_t)(uint32_t)raw;
  return jvmci_const_new(kind, raw);
}
void jc_jvmci_pc_init(int64_t self, int64_t kindObj, int64_t raw) {
  JvmciConstObj *c = jvmci_const_of(self);
  if (!c) return;
  c->kind = jvmci_kind_id(kindObj);
  c->raw = raw;
}
int64_t jc_jvmci_const_kind(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return jc_tools_enum_const(11, c ? c->kind : 10); }
int32_t jc_jvmci_const_isNull(int64_t self) {
  JvmciConstObj *c = jvmci_const_of(self);
  return c && c->kind == 8 && c->raw == 0;
}
int32_t jc_jvmci_const_isDefault(int64_t self) {
  JvmciConstObj *c = jvmci_const_of(self);
  if (!c) return 0;
  if (c->kind == 10) return 1;
  return c->raw == 0;
}
int64_t jc_jvmci_const_raw(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return c ? c->raw : 0; }
int64_t jc_jvmci_const_boxed(int64_t self) {
  JvmciConstObj *c = jvmci_const_of(self);
  if (!c) return 0;
  if (c->kind >= 8 || !jk_boxed_classes[c->kind]) return 0;
  jc_class *k = jc_class_for_name(jk_boxed_classes[c->kind]);
  int64_t v = c->raw;
  if (c->kind == 5) v = (int64_t)(uint32_t)v;
  return jc_box(k, v);
}
int32_t jc_jvmci_const_asInt(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return c ? (int32_t)c->raw : 0; }
int32_t jc_jvmci_const_asBoolean(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return c && c->raw != 0; }
int64_t jc_jvmci_const_asLong(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return c ? c->raw : 0; }
int64_t jc_jvmci_const_asFloat(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return c ? (int64_t)(uint32_t)c->raw : 0; }
int64_t jc_jvmci_const_asDouble(int64_t self) { JvmciConstObj *c = jvmci_const_of(self); return c ? c->raw : 0; }
int64_t jc_jvmci_const_valueString(int64_t self) {
  JvmciConstObj *c = jvmci_const_of(self);
  if (!c) return t_str("null");
  if (c->kind == 8) return t_str("null");
  if (c->kind == 10) return t_str("illegal");
  int64_t boxed = jc_jvmci_const_boxed(self);
  if (!boxed) {
    char buf[64];
    snprintf(buf, sizeof buf, "%lld", (long long)c->raw);
    return t_str(buf);
  }
  return jc_obj_toString(boxed);
}
int32_t jc_jvmci_const_serializedSize(int64_t self) {
  JvmciConstObj *c = jvmci_const_of(self);
  return c && c->kind == 6 ? 8 : (c && c->kind == 7 ? 8 : 4);
}
void jc_jvmci_const_serialize(int64_t self, int64_t bb) {
  (void)self; (void)bb;
}
int32_t jc_jvmci_const_hashCode(int64_t self) {
  JvmciConstObj *c = jvmci_const_of(self);
  if (!c) return 0;
  return (int32_t)((uint64_t)c->raw ^ ((uint64_t)c->raw >> 32) ^ (uint32_t)c->kind);
}
int32_t jc_jvmci_const_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (!self || !other) return 0;
  jc_class *ka = jc_class_of(self), *kb = jc_class_of(other);
  if (!ka || !kb || strcmp(ka->name, kb->name) != 0) return 0;
  JvmciConstObj *a = jvmci_const_of(self), *b = jvmci_const_of(other);
  return a && b && a->kind == b->kind && a->raw == b->raw;
}
int32_t jc_jvmci_const_static_isNull(int64_t c) { return jc_jvmci_const_isNull(c); }
int64_t jc_jvmci_const_static_toString(int64_t c) { return jc_jvmci_const_valueString(c); }

int32_t jc_jvmci_deoptAction_invalidates(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o >= 2;
}
int64_t jc_jvmci_tristate_get(int32_t v) { return jc_tools_enum_const(14, v ? 0 : 1); }
int64_t jc_jvmci_tristate_merge(int64_t a, int64_t b) {
  int oa = jc_enum_ordinal(a), ob = jc_enum_ordinal(b);
  if (oa == ob) return a;
  return jc_tools_enum_const(14, 2);
}
int32_t jc_jvmci_tristate_isTrue(int64_t self) { return jc_enum_ordinal(self) == 0; }
int32_t jc_jvmci_tristate_isFalse(int64_t self) { return jc_enum_ordinal(self) == 1; }
int32_t jc_jvmci_tristate_isUnknown(int64_t self) { return jc_enum_ordinal(self) == 2; }
int32_t jc_jvmci_tristate_isKnown(int64_t self) { return jc_enum_ordinal(self) < 2; }
int32_t jc_jvmci_tristate_toBoolean(int64_t self) { return jc_enum_ordinal(self) == 0; }

void jc_jvmci_assumptions_init(int64_t self) { *(int64_t *)((char *)(intptr_t)self + 8) = t_list_new(); }
int64_t jc_jvmci_emptyIterator(void) { return jc_list_iterator(t_list_new()); }
int64_t jc_jvmci_emptyAssumptionArray(void) { return t_array_new("[Ljdk/vm/ci/meta/Assumptions$Assumption;", 0); }
int32_t jc_jvmci_assumptions_equals(int64_t self, int64_t other) { return self == other; }
int64_t jc_jvmci_assumptions_toString(int64_t self) { (void)self; return t_str("Assumptions[]"); }
void jc_jvmci_ar_init(int64_t self, int64_t result) {
  *(int64_t *)((char *)(intptr_t)self + 8) = result;
}
int64_t jc_jvmci_ar_result(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
int64_t jc_jvmci_ar_toString(int64_t self) {
  int64_t r = jc_jvmci_ar_result(self);
  if (!r) return t_str("AssumptionResult[null]");
  return jc_obj_toString(r);
}

int64_t jc_jvmci_getRuntime(void) {
  t_throw("java/lang/InternalError", "JVMCI is not enabled");
  return 0;
}
void jc_jvmci_backend_init(int64_t self, int64_t meta, int64_t code, int64_t reflect, int64_t stack) {
  *(int64_t *)((char *)(intptr_t)self + 8) = meta;
  *(int64_t *)((char *)(intptr_t)self + 16) = code;
  *(int64_t *)((char *)(intptr_t)self + 24) = reflect;
  *(int64_t *)((char *)(intptr_t)self + 32) = stack;
}
int64_t jc_jvmci_backend_meta(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
int64_t jc_jvmci_backend_code(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 16); }
int64_t jc_jvmci_backend_reflect(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 24); }
int64_t jc_jvmci_backend_target(int64_t self) {
  int64_t code = jc_jvmci_backend_code(self);
  if (!code) return 0;
  (void)code;
  return 0;
}
int64_t jc_jvmci_backend_stack(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 32); }

int64_t jc_jvmci_services_props(void) { return jc_system_getProperties(); }
int64_t jc_jvmci_services_prop(int64_t key) {
  int64_t v = jc_system_getProperty(key);
  return v ? v : 0;
}
int64_t jc_jvmci_services_prop_def(int64_t key, int64_t def) {
  int64_t v = jc_system_getProperty(key);
  return v ? v : def;
}
int64_t jc_jvmci_emptyList(void) { return t_list_new(); }
int64_t jc_jvmci_null2(int64_t a, int32_t b) { (void)a; (void)b; return 0; }
int32_t jc_jvmci_obj_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  return 0;
}

/* Architecture / TargetDescription / Register */
typedef struct {
  int64_t name, features, flags, registers, word_kind, byte_order;
  int32_t word_size;
} JvmciArch;
static JvmciArch *jvmci_arch_state(int64_t o) { return o ? *(JvmciArch **)((char *)(intptr_t)o + 8) : NULL; }
static int64_t jvmci_arch_new(int64_t self, const char *name) {
  JvmciArch *a = (JvmciArch *)GC_MALLOC(sizeof(JvmciArch));
  memset(a, 0, sizeof *a);
  a->name = t_str(name);
  a->word_size = 8;
  a->features = t_obj("java/util/HashSet"); if (a->features) jc_hashset_init(a->features);
  a->flags = a->features;
  *(JvmciArch **)((char *)(intptr_t)self + 8) = a;
  return self;
}
void jc_jvmci_arch_init(int64_t self, int64_t name, int64_t wk, int64_t bo, int32_t unaligned, int64_t regs, int32_t a, int32_t b, int32_t c) {
  (void)wk; (void)bo; (void)unaligned; (void)a; (void)b; (void)c;
  jvmci_arch_new(self, t_cstr(name));
  JvmciArch *st = jvmci_arch_state(self);
  if (st) { st->word_kind = wk; st->byte_order = bo; st->registers = regs; }
}
void jc_jvmci_arch_sub_init(int64_t self, int64_t features, int64_t flags) {
  const char *name = "arch";
  jc_class *k = jc_class_of(self);
  if (k && k->name && strstr(k->name, "AArch64")) name = "aarch64";
  else if (k && k->name && strstr(k->name, "AMD64")) name = "amd64";
  jvmci_arch_new(self, name);
  JvmciArch *st = jvmci_arch_state(self);
  if (st) { st->features = features; st->flags = flags; }
}
int64_t jc_jvmci_arch_features(int64_t self) {
  JvmciArch *a = jvmci_arch_state(self);
  if (a && a->features) return a->features;
  int64_t s = t_obj("java/util/HashSet"); if (s) jc_hashset_init(s);
  return s;
}
int64_t jc_jvmci_arch_flags(int64_t self) {
  JvmciArch *a = jvmci_arch_state(self);
  if (a && a->flags) return a->flags;
  int64_t s = t_obj("java/util/HashSet"); if (s) jc_hashset_init(s);
  return s;
}
int64_t jc_jvmci_arch_name(int64_t self) { JvmciArch *a = jvmci_arch_state(self); return a ? a->name : t_str("arch"); }
int32_t jc_jvmci_arch_wordSize(int64_t self) { JvmciArch *a = jvmci_arch_state(self); return a ? a->word_size : 8; }
int64_t jc_jvmci_arch_wordKind(int64_t self) { JvmciArch *a = jvmci_arch_state(self); return a ? a->word_kind : 0; }
void jc_jvmci_regarray_init_coll(int64_t self, int64_t coll);
int64_t jc_jvmci_arch_registers(int64_t self) {
  JvmciArch *a = jvmci_arch_state(self);
  if (a && a->registers) return a->registers;
  int64_t ra = t_obj("jdk/vm/ci/code/RegisterArray");
  jc_jvmci_regarray_init_coll(ra, t_list_new());
  return ra;
}
int64_t jc_jvmci_arch_byteOrder(int64_t self) { JvmciArch *a = jvmci_arch_state(self); return a ? a->byte_order : 0; }
int64_t jc_jvmci_arch_largest(int64_t self, int64_t cat) { (void)self; (void)cat; return 0; }
int64_t jc_jvmci_arch_platformKind(int64_t self, int64_t kind) {
  (void)self;
  return kind;
}

void jc_jvmci_target_init(int64_t self, int64_t arch, int32_t linuxOs, int32_t macOs, int32_t stackAlign, int32_t implicitNull) {
  (void)stackAlign; (void)implicitNull;
  *(_Bool *)((char *)(intptr_t)self + 8) = linuxOs != 0;
  *(_Bool *)((char *)(intptr_t)self + 16) = macOs != 0;
  *(int64_t *)((char *)(intptr_t)self + 24) = arch;
  *(_Bool *)((char *)(intptr_t)self + 32) = 1;
  *(_Bool *)((char *)(intptr_t)self + 40) = 0;
  *(int32_t *)((char *)(intptr_t)self + 48) = 8;
  *(int64_t *)((char *)(intptr_t)self + 56) = jc_tools_enum_const(11, 6);
  *(int32_t *)((char *)(intptr_t)self + 64) = stackAlign ? stackAlign : 16;
  *(int32_t *)((char *)(intptr_t)self + 72) = implicitNull ? implicitNull : 4096;
}
int32_t jc_jvmci_target_hash(int64_t self) { return (int32_t)(self ^ (self >> 32)); }
int32_t jc_jvmci_target_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (!self || !other) return 0;
  jc_class *ka = jc_class_of(self), *kb = jc_class_of(other);
  if (!ka || !kb || strcmp(ka->name, kb->name) != 0) return 0;
  return memcmp((char *)(intptr_t)self + 8, (char *)(intptr_t)other + 8, 72) == 0;
}
int64_t jc_jvmci_target_toString(int64_t self) {
  int64_t arch = *(int64_t *)((char *)(intptr_t)self + 24);
  int64_t name = arch ? jc_jvmci_arch_name(arch) : t_str("arch");
  char buf[256];
  snprintf(buf, sizeof buf, "%s-%s", *(_Bool *)((char *)(intptr_t)self + 8) ? "linux" : "unknown", t_cstr(name));
  return t_str(buf);
}

void jc_jvmci_regcat_init(int64_t self, int64_t name) {
  *(int64_t *)((char *)(intptr_t)self + 8) = name;
}
int64_t jc_jvmci_regcat_name(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
int32_t jc_jvmci_regcat_hash(int64_t self) {
  int64_t s = jc_jvmci_regcat_name(self);
  return s ? jc_str_hashCode(s) : 0;
}
int32_t jc_jvmci_regcat_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (!self || !other) return 0;
  int64_t a = jc_jvmci_regcat_name(self), b = jc_jvmci_regcat_name(other);
  return a && b && jc_str_equals(a, b);
}
void jc_jvmci_register_init(int64_t self, int32_t number, int32_t encoding, int64_t name, int64_t cat) {
  *(int32_t *)((char *)(intptr_t)self + 8) = number;
  *(int64_t *)((char *)(intptr_t)self + 16) = name;
  *(int32_t *)((char *)(intptr_t)self + 24) = encoding;
  *(int64_t *)((char *)(intptr_t)self + 32) = cat;
}
int32_t jc_jvmci_register_encoding(int64_t self) { return *(int32_t *)((char *)(intptr_t)self + 24); }
int64_t jc_jvmci_register_category(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 32); }
int32_t jc_jvmci_register_valid(int64_t self) { return jc_jvmci_register_encoding(self) >= 0; }
int64_t jc_jvmci_register_name(int64_t self) {
  int64_t n = *(int64_t *)((char *)(intptr_t)self + 16);
  return n ? n : t_str("");
}
int32_t jc_jvmci_register_compare(int64_t self, int64_t other) {
  int32_t a = *(int32_t *)((char *)(intptr_t)self + 8);
  int32_t b = other ? *(int32_t *)((char *)(intptr_t)other + 8) : 0;
  return a < b ? -1 : (a > b ? 1 : 0);
}
int32_t jc_jvmci_register_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (!self || !other) return 0;
  jc_class *ka = jc_class_of(self), *kb = jc_class_of(other);
  if (!ka || !kb || strcmp(ka->name, kb->name) != 0) return 0;
  return *(int32_t *)((char *)(intptr_t)self + 24) == *(int32_t *)((char *)(intptr_t)other + 24);
}

typedef struct { int64_t list; } JvmciRegArray;
void jc_jvmci_regarray_init_arr(int64_t self, int64_t arr) {
  int64_t list = t_list_new();
  int32_t n = t_array_len(arr);
  for (int32_t i = 0; i < n; i++) {
    int64_t v = t_array_get(arr, i);
    if (v) jc_list_add(list, v);
  }
  *(int64_t *)((char *)(intptr_t)self + 8) = list;
}
void jc_jvmci_regarray_init_coll(int64_t self, int64_t coll) {
  int64_t list = t_list_new();
  if (coll) jc_list_init_coll(list, coll);
  *(int64_t *)((char *)(intptr_t)self + 8) = list;
}
int32_t jc_jvmci_regarray_size(int64_t self) {
  int64_t l = *(int64_t *)((char *)(intptr_t)self + 8);
  return l ? jc_list_size(l) : 0;
}
int64_t jc_jvmci_regarray_get(int64_t self, int32_t i) {
  int64_t l = *(int64_t *)((char *)(intptr_t)self + 8);
  if (!l || i < 0 || i >= jc_list_size(l)) return 0;
  return jc_list_get(l, i);
}
int64_t jc_jvmci_regarray_list(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
int64_t jc_jvmci_regarray_toArray(int64_t self) {
  int64_t l = *(int64_t *)((char *)(intptr_t)self + 8);
  int n = l ? jc_list_size(l) : 0;
  int64_t a = t_array_new("[Ljdk/vm/ci/code/Register;", n);
  for (int i = 0; i < n; i++) t_array_set_ref(a, i, jc_list_get(l, i));
  return a;
}
int64_t jc_jvmci_regarray_iterator(int64_t self) {
  int64_t l = *(int64_t *)((char *)(intptr_t)self + 8);
  return l ? jc_list_iterator(l) : 0;
}
int64_t jc_jvmci_regarray_toString(int64_t self) {
  int64_t l = *(int64_t *)((char *)(intptr_t)self + 8);
  return l ? jc_list_to_string(l) : t_str("[]");
}

void jc_jvmci_installed_init(int64_t self, int64_t name) {
  *(int64_t *)((char *)(intptr_t)self + 8) = 0;
  *(int64_t *)((char *)(intptr_t)self + 16) = 0;
  *(int64_t *)((char *)(intptr_t)self + 24) = 0;
  *(int64_t *)((char *)(intptr_t)self + 32) = name;
}
int64_t jc_jvmci_installed_address(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
int64_t jc_jvmci_installed_entry(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 16); }
int64_t jc_jvmci_installed_version(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 24); }
int64_t jc_jvmci_installed_name(int64_t self) {
  int64_t n = *(int64_t *)((char *)(intptr_t)self + 32);
  return n ? n : t_str("");
}
int32_t jc_jvmci_installed_valid(int64_t self) {
  return (*(int64_t *)((char *)(intptr_t)self + 8) != 0 || *(int64_t *)((char *)(intptr_t)self + 16) != 0);
}
int64_t jc_jvmci_installed_code(int64_t self) {
  (void)self;
  return t_array_new("[B", 0);
}
void jc_jvmci_installed_invalidate(int64_t self) {
  *(int64_t *)((char *)(intptr_t)self + 8) = 0;
  *(int64_t *)((char *)(intptr_t)self + 16) = 0;
}
void jc_jvmci_installed_invalidate_bool(int64_t self, int32_t deoptimize) {
  (void)deoptimize;
  jc_jvmci_installed_invalidate(self);
}

typedef struct { int32_t stack_size; int64_t ret; int64_t args; } JvmciCC;
void jc_jvmci_cc_init(int64_t self, int32_t stack, int64_t ret, int64_t args) {
  JvmciCC *c = (JvmciCC *)GC_MALLOC(sizeof(JvmciCC));
  c->stack_size = stack; c->ret = ret; c->args = args;
  *(JvmciCC **)((char *)(intptr_t)self + 8) = c;
}
int64_t jc_jvmci_cc_return(int64_t self) { JvmciCC *c = self ? *(JvmciCC **)((char *)(intptr_t)self + 8) : NULL; return c ? c->ret : 0; }
int64_t jc_jvmci_cc_arg(int64_t self, int32_t i) {
  JvmciCC *c = self ? *(JvmciCC **)((char *)(intptr_t)self + 8) : NULL;
  int64_t a = c ? c->args : 0;
  if (!a || i < 0 || i >= t_array_len(a)) return 0;
  return t_array_get(a, i);
}
int32_t jc_jvmci_cc_stack(int64_t self) { JvmciCC *c = self ? *(JvmciCC **)((char *)(intptr_t)self + 8) : NULL; return c ? c->stack_size : 0; }
int32_t jc_jvmci_cc_argc(int64_t self) { JvmciCC *c = self ? *(JvmciCC **)((char *)(intptr_t)self + 8) : NULL; return c && c->args ? t_array_len(c->args) : 0; }
int64_t jc_jvmci_cc_argv(int64_t self) { JvmciCC *c = self ? *(JvmciCC **)((char *)(intptr_t)self + 8) : NULL; return c ? c->args : 0; }
int64_t jc_jvmci_cc_toString(int64_t self) { (void)self; return t_str("CallingConvention"); }

typedef struct { int64_t method; int32_t bci; } JvmciReqState;
void jc_jvmci_request_init(int64_t self, int64_t method) {
  JvmciReqState *r = (JvmciReqState *)GC_MALLOC(sizeof(JvmciReqState));
  r->method = method; r->bci = 0;
  *(JvmciReqState **)((char *)(intptr_t)self + 8) = r;
}
void jc_jvmci_request_init_bci(int64_t self, int64_t method, int32_t bci) {
  jc_jvmci_request_init(self, method);
  JvmciReqState *r = *(JvmciReqState **)((char *)(intptr_t)self + 8);
  if (r) r->bci = bci;
}
int64_t jc_jvmci_request_method(int64_t self) { JvmciReqState *r = self ? *(JvmciReqState **)((char *)(intptr_t)self + 8) : NULL; return r ? r->method : 0; }
int32_t jc_jvmci_request_bci(int64_t self) { JvmciReqState *r = self ? *(JvmciReqState **)((char *)(intptr_t)self + 8) : NULL; return r ? r->bci : 0; }
int64_t jc_jvmci_request_toString(int64_t self) {
  char buf[64];
  snprintf(buf, sizeof buf, "CompilationRequest[bci=%d]", jc_jvmci_request_bci(self));
  return t_str(buf);
}

void jc_jvmci_bailout_init(int64_t self, int64_t msg, int64_t args) {
  (void)args;
  jc_throwable_init(self, msg);
  *(int32_t *)((char *)(intptr_t)self + 40) = 0;
}
void jc_jvmci_bailout_init_cause(int64_t self, int64_t cause, int64_t msg, int64_t args) {
  (void)args;
  jc_throwable_init_cause(self, msg, cause);
  *(int32_t *)((char *)(intptr_t)self + 40) = 0;
}
void jc_jvmci_bailout_init_perm(int64_t self, int32_t perm, int64_t msg, int64_t args) {
  (void)args;
  jc_throwable_init(self, msg);
  *(int32_t *)((char *)(intptr_t)self + 40) = perm;
}
int32_t jc_jvmci_bailout_perm(int64_t self) { return *(int32_t *)((char *)(intptr_t)self + 40); }

void jc_jvmci_bpos_init(int64_t self, int64_t caller, int64_t method, int32_t bci) {
  *(int64_t *)((char *)(intptr_t)self + 8) = caller;
  *(int64_t *)((char *)(intptr_t)self + 16) = method;
  *(int32_t *)((char *)(intptr_t)self + 24) = bci;
}
int32_t jc_jvmci_bpos_bci(int64_t self) { return *(int32_t *)((char *)(intptr_t)self + 24); }
int64_t jc_jvmci_bpos_method(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 16); }
int64_t jc_jvmci_bpos_caller(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 8); }
int64_t jc_jvmci_bpos_addCaller(int64_t self, int64_t caller) {
  int64_t o = t_obj("jdk/vm/ci/code/BytecodePosition");
  jc_jvmci_bpos_init(o, caller, jc_jvmci_bpos_method(self), jc_jvmci_bpos_bci(self));
  return o;
}
int64_t jc_jvmci_bpos_toString(int64_t self) {
  char buf[64];
  snprintf(buf, sizeof buf, "BytecodePosition[bci=%d]", jc_jvmci_bpos_bci(self));
  return t_str(buf);
}
void jc_jvmci_bframe_init(int64_t self, int64_t caller, int64_t method, int32_t bci, int32_t rethrow, int32_t duringCall, int64_t values, int64_t kinds, int32_t numLocals, int32_t numStack, int32_t numLocks) {
  (void)rethrow; (void)duringCall; (void)values; (void)kinds; (void)numLocals; (void)numStack; (void)numLocks;
  jc_jvmci_bpos_init(self, caller, method, bci);
}
int32_t jc_jvmci_bframe_isPlaceholder(int32_t bci) { return bci <= 0; }
int64_t jc_jvmci_bframe_placeholderName(int32_t bci) {
  if (bci == 0) return t_str("BEFORE_BCI");
  if (bci == 1) return t_str("AFTER_BCI");
  if (bci <= 0) return t_str("INVALID_FRAMESTATE_BCI");
  return t_str("");
}
int64_t jc_jvmci_bframe_caller(int64_t self) { return jc_jvmci_bpos_caller(self); }

typedef struct { int32_t start, end, handler, cpi; int64_t type; } JvmciEH;
void jc_jvmci_eh_init(int64_t self, int32_t start, int32_t end, int32_t handler, int32_t cpi, int64_t type) {
  JvmciEH *e = (JvmciEH *)GC_MALLOC(sizeof(JvmciEH));
  e->start = start; e->end = end; e->handler = handler; e->cpi = cpi; e->type = type;
  *(JvmciEH **)((char *)(intptr_t)self + 8) = e;
}
int32_t jc_jvmci_eh_start(int64_t self) { JvmciEH *e = self ? *(JvmciEH **)((char *)(intptr_t)self + 8) : NULL; return e ? e->start : 0; }
int32_t jc_jvmci_eh_end(int64_t self) { JvmciEH *e = self ? *(JvmciEH **)((char *)(intptr_t)self + 8) : NULL; return e ? e->end : 0; }
int32_t jc_jvmci_eh_handler(int64_t self) { JvmciEH *e = self ? *(JvmciEH **)((char *)(intptr_t)self + 8) : NULL; return e ? e->handler : 0; }
int32_t jc_jvmci_eh_cpi(int64_t self) { JvmciEH *e = self ? *(JvmciEH **)((char *)(intptr_t)self + 8) : NULL; return e ? e->cpi : 0; }
int32_t jc_jvmci_eh_catchAll(int64_t self) { JvmciEH *e = self ? *(JvmciEH **)((char *)(intptr_t)self + 8) : NULL; return e && e->type == 0; }
int64_t jc_jvmci_eh_type(int64_t self) { JvmciEH *e = self ? *(JvmciEH **)((char *)(intptr_t)self + 8) : NULL; return e ? e->type : 0; }
int64_t jc_jvmci_eh_toString(int64_t self) {
  char buf[128];
  snprintf(buf, sizeof buf, "ExceptionHandler[%d,%d)->%d", jc_jvmci_eh_start(self), jc_jvmci_eh_end(self), jc_jvmci_eh_handler(self));
  return t_str(buf);
}

/* ================================================================ JConsole */

typedef struct {
  int64_t context;
  int64_t listeners;
  int32_t disposed;
} JConPlugin;
static JConPlugin *jcon_plugin_state(int64_t o) { return o ? *(JConPlugin **)((char *)(intptr_t)o + 8) : NULL; }

void jc_jcon_plugin_init(int64_t self) {
  JConPlugin *p = (JConPlugin *)GC_MALLOC(sizeof(JConPlugin));
  memset(p, 0, sizeof *p);
  p->listeners = t_list_new();
  *(JConPlugin **)((char *)(intptr_t)self + 8) = p;
}
void jc_jcon_plugin_setContext(int64_t self, int64_t ctx) {
  JConPlugin *p = jcon_plugin_state(self);
  if (p) p->context = ctx;
}
int64_t jc_jcon_plugin_getContext(int64_t self) {
  JConPlugin *p = jcon_plugin_state(self);
  return p ? p->context : 0;
}
void jc_jcon_plugin_dispose(int64_t self) {
  JConPlugin *p = jcon_plugin_state(self);
  if (p) {
    p->disposed = 1;
    if (p->listeners) jc_list_clear(p->listeners);
  }
}
void jc_jcon_plugin_addListener(int64_t self, int64_t l) {
  JConPlugin *p = jcon_plugin_state(self);
  if (p && p->listeners && l) jc_list_add(p->listeners, l);
}
void jc_jcon_plugin_removeListener(int64_t self, int64_t l) {
  JConPlugin *p = jcon_plugin_state(self);
  if (p && p->listeners && l) jc_list_remove_obj(p->listeners, l);
}

/* ======================================================== HotSpot agent / SA */

typedef struct {
  int32_t attached;
  int32_t mode;
  int32_t server;
  int32_t pid;
  int64_t debugger;
} HsaAgent;
static HsaAgent *hsa_agent_state(int64_t o) { return o ? *(HsaAgent **)((char *)(intptr_t)o + 8) : NULL; }

static void hsa_throw_debugger(const char *msg) {
  t_throw("sun/jvm/hotspot/debugger/DebuggerException", msg);
}

void jc_hsa_agent_init(int64_t self) {
  HsaAgent *a = (HsaAgent *)GC_MALLOC(sizeof(HsaAgent));
  memset(a, 0, sizeof *a);
  a->mode = -1;
  *(HsaAgent **)((char *)(intptr_t)self + 8) = a;
}
int64_t jc_hsa_agent_getDebugger(int64_t self) { HsaAgent *a = hsa_agent_state(self); return a ? a->debugger : 0; }
int64_t jc_hsa_agent_getTypeDataBase(int64_t self) { (void)self; return 0; }
void jc_hsa_agent_attach_pid(int64_t self, int32_t pid) {
  if (pid <= 0) { hsa_throw_debugger("Invalid process id"); return; }
  HsaAgent *a = hsa_agent_state(self);
  if (!a) return;
  a->attached = 1; a->mode = 0; a->pid = pid;
}
void jc_hsa_agent_attach_str(int64_t self, int64_t pidStr) {
  char *s = t_cstr(pidStr);
  char *end = NULL;
  long v = strtol(s, &end, 10);
  if (!s[0] || (end && *end) || v <= 0) { hsa_throw_debugger("Invalid process id"); return; }
  jc_hsa_agent_attach_pid(self, (int32_t)v);
}
void jc_hsa_agent_attach_core(int64_t self, int64_t exe, int64_t core) {
  (void)exe;
  if (!core || !*t_cstr(core)) { hsa_throw_debugger("Core file not specified"); return; }
  HsaAgent *a = hsa_agent_state(self);
  if (!a) return;
  a->attached = 1; a->mode = 1;
}
void jc_hsa_agent_attach_debugger(int64_t self, int64_t dbg) {
  HsaAgent *a = hsa_agent_state(self);
  if (!a) return;
  a->attached = 1; a->mode = 0; a->debugger = dbg;
}
int32_t jc_hsa_agent_detach(int64_t self) {
  HsaAgent *a = hsa_agent_state(self);
  if (!a) return 0;
  int32_t was = a->attached;
  a->attached = 0; a->debugger = 0; a->pid = 0; a->mode = -1;
  return was;
}
void jc_hsa_agent_startServer1(int64_t self, int32_t port) {
  (void)port;
  HsaAgent *a = hsa_agent_state(self);
  if (a) { a->attached = 1; a->mode = 2; a->server = 1; }
}
void jc_hsa_agent_startServer3(int64_t self, int32_t port, int64_t a1, int64_t a2) {
  (void)a1; (void)a2; jc_hsa_agent_startServer1(self, port);
}
void jc_hsa_agent_startServer4(int64_t self, int32_t port, int64_t a1, int64_t a2, int32_t a3) {
  (void)a1; (void)a2; (void)a3; jc_hsa_agent_startServer1(self, port);
}
void jc_hsa_agent_startServer_str2(int64_t self, int64_t a1, int64_t a2) {
  (void)a1; (void)a2; jc_hsa_agent_startServer1(self, 0);
}
void jc_hsa_agent_startServer_str4(int64_t self, int64_t a1, int64_t a2, int64_t a3, int64_t a4) {
  (void)a1; (void)a2; (void)a3; (void)a4; jc_hsa_agent_startServer1(self, 0);
}
void jc_hsa_agent_startServer_str(int64_t self, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int32_t port) {
  (void)a1; (void)a2; (void)a3; (void)a4; jc_hsa_agent_startServer1(self, port);
}
int32_t jc_hsa_agent_shutdownServer(int64_t self) {
  HsaAgent *a = hsa_agent_state(self);
  if (!a) return 0;
  int32_t was = a->server;
  a->server = 0;
  return was;
}
int32_t jc_hsa_agent_getStartupMode(int64_t self) {
  HsaAgent *a = hsa_agent_state(self);
  return a ? a->mode : -1;
}

typedef struct {
  int64_t agent;
  int32_t debugee_type;
  int64_t debugger;
} HsaTool;
static HsaTool *hsa_tool_state(int64_t o) { return o ? *(HsaTool **)((char *)(intptr_t)o + 8) : NULL; }

static int64_t hsa_new_agent(void) {
  int64_t a = t_obj("sun/jvm/hotspot/HotSpotAgent");
  jc_hsa_agent_init(a);
  return a;
}

void jc_hsa_tool_init(int64_t self) {
  HsaTool *t = (HsaTool *)GC_MALLOC(sizeof(HsaTool));
  memset(t, 0, sizeof *t);
  t->agent = hsa_new_agent();
  *(HsaTool **)((char *)(intptr_t)self + 8) = t;
}
void jc_hsa_tool_init_agent(int64_t self, int64_t agent) {
  jc_hsa_tool_init(self);
  HsaTool *t = hsa_tool_state(self);
  if (t) t->agent = agent ? agent : hsa_new_agent();
}
void jc_hsa_tool_init_debugger(int64_t self, int64_t dbg) {
  jc_hsa_tool_init(self);
  HsaTool *t = hsa_tool_state(self);
  if (t) { t->debugger = dbg; if (t->agent) jc_hsa_agent_attach_debugger(t->agent, dbg); }
}
int64_t jc_hsa_tool_getName(int64_t self) {
  jc_class *k = self ? jc_class_of(self) : NULL;
  const char *n = k && k->name ? k->name : "Tool";
  const char *slash = strrchr(n, '/');
  if (slash) n = slash + 1;
  return t_str(n);
}
int32_t jc_hsa_tool_needsJavaPrefix(int64_t self) { (void)self; return 1; }
void jc_hsa_tool_setAgent(int64_t self, int64_t agent) {
  HsaTool *t = hsa_tool_state(self);
  if (t) t->agent = agent;
}
void jc_hsa_tool_setDebugeeType(int64_t self, int32_t type) {
  HsaTool *t = hsa_tool_state(self);
  if (t) t->debugee_type = type;
}
int64_t jc_hsa_tool_getAgent(int64_t self) { HsaTool *t = hsa_tool_state(self); return t ? t->agent : 0; }
int32_t jc_hsa_tool_getDebugeeType(int64_t self) { HsaTool *t = hsa_tool_state(self); return t ? t->debugee_type : 0; }

static void hsa_run_tool(int64_t self) {
  jc_reflect_method_info info;
  if (jc_reflect_lookup_method(jc_class_of(self), "run", "()V", 1, 0, &info) && info.fn) {
    int64_t argv[1] = { self };
    int64_t exc = 0;
    int rc = jc_call_with_loader_caught(NULL, info.fn, argv, 1, &exc);
    if (rc != 0 && exc != 0) jc_throw(exc);
  }
}

void jc_hsa_tool_execute(int64_t self, int64_t args) {
  HsaTool *t = hsa_tool_state(self);
  if (!t) return;
  int32_t argc = t_array_len(args);
  int64_t pidArg = (argc >= 1) ? t_array_get(args, 0) : 0;
  char *first = pidArg ? t_cstr(pidArg) : t_dup("");
  if (argc == 1 && first[0] && is_all_digits(first)) {
    jc_hsa_agent_attach_pid(t->agent, (int32_t)strtol(first, NULL, 10));
  } else if (argc >= 2) {
    jc_hsa_agent_attach_core(t->agent, t_array_get(args, 0), t_array_get(args, 1));
  } else {
    /* default to current process */
    jc_hsa_agent_attach_pid(t->agent, (int32_t)JDK_GETPID());
  }
  hsa_run_tool(self);
}
void jc_hsa_tool_start(int64_t self) {
  HsaTool *t = hsa_tool_state(self);
  if (t && t->agent) {
    HsaAgent *a = hsa_agent_state(t->agent);
    if (a && !a->attached) jc_hsa_agent_attach_pid(t->agent, (int32_t)JDK_GETPID());
  }
  hsa_run_tool(self);
}
void jc_hsa_tool_stop(int64_t self) {
  HsaTool *t = hsa_tool_state(self);
  if (t && t->agent) jc_hsa_agent_detach(t->agent);
}

static void hsa_print(int64_t stream, char *text) {
  if (!text) return;
  int64_t s = t_str(text);
  if (stream) jc_pw_println_str(stream, s);
  else jc_println_str(s);
  free(text);
}

void jc_hsa_pmap_run(int64_t self) { (void)self; hsa_print(0, jc_diag_heap_info()); }
void jc_hsa_pmap_run_stream(int64_t self, int64_t stream) { (void)self; hsa_print(stream, jc_diag_heap_info()); }
void jc_hsa_jstack_run(int64_t self) { (void)self; hsa_print(0, jc_diag_thread_dump()); }
void jc_hsa_jstack_run_args(int64_t self, int64_t args) { (void)self; (void)args; hsa_print(0, jc_diag_thread_dump()); }

static void hsa_tool_main_impl(const char *cls, int64_t args) {
  int64_t tool = t_obj(cls);
  if (!tool) return;
  jc_hsa_tool_init(tool);
  jc_hsa_tool_execute(tool, args);
  jc_hsa_tool_stop(tool);
}
void jc_hsa_pmap_main(int64_t args) { hsa_tool_main_impl("sun/jvm/hotspot/tools/PMap", args); }
void jc_hsa_jstack_main(int64_t args) { hsa_tool_main_impl("sun/jvm/hotspot/tools/JStack", args); }
void jc_hsa_heaper_main(int64_t args) { hsa_tool_main_impl("sun/jvm/hotspot/tools/HeapDumper", args); }

static int64_t hsa_heaper_filename(int64_t self) { return *(int64_t *)((char *)(intptr_t)self + 16); }
void jc_hsa_heaper_init0(int64_t self) { jc_hsa_tool_init(self); *(int64_t *)((char *)(intptr_t)self + 16) = 0; }
void jc_hsa_heaper_init(int64_t self, int64_t filename) {
  jc_hsa_tool_init(self);
  *(int64_t *)((char *)(intptr_t)self + 16) = filename;
}
void jc_hsa_heaper_init_debugger(int64_t self, int64_t filename, int64_t dbg) {
  jc_hsa_tool_init_debugger(self, dbg);
  *(int64_t *)((char *)(intptr_t)self + 16) = filename;
}
void jc_hsa_heaper_run(int64_t self);
void jc_hsa_heaper_run_args(int64_t self, int64_t args) {
  int32_t n = t_array_len(args);
  if (n > 0) {
    int64_t a = t_array_get(args, 0);
    char *s = t_cstr(a);
    if (s[0] && s[0] != '-') *(int64_t *)((char *)(intptr_t)self + 16) = a;
  }
  jc_hsa_heaper_run(self);
}
void jc_hsa_heaper_run(int64_t self) {
  int64_t f = hsa_heaper_filename(self);
  char *path = f ? t_cstr(f) : t_dup("heap.hprof");
  if (!path[0]) path = t_dup("heap.hprof");
  char err[512];
  int64_t bytes = 0;
  if (!jc_diag_heap_dump(path, 0, &bytes, err, sizeof err)) {
    t_throw("java/io/IOException", err[0] ? err : "heap dump failed");
  }
}

int64_t g_hsa_vm_obj;
void jc_hsa_vm_shutdown(void) { g_hsa_vm_obj = 0; }
int64_t jc_hsa_vm_get(void) {
  if (!g_hsa_vm_obj) g_hsa_vm_obj = t_obj("sun/jvm/hotspot/runtime/VM");
  return g_hsa_vm_obj;
}
int64_t jc_hsa_vm_os(int64_t self) { (void)self; return jstat_sys_prop("os.name"); }
int64_t jc_hsa_vm_cpu(int64_t self) { (void)self; return jstat_sys_prop("os.arch"); }
int64_t jc_hsa_vm_addrSize(int64_t self) { (void)self; return 8; }
int64_t jc_hsa_vm_oopSize(int64_t self) { (void)self; return 8; }
int32_t jc_hsa_vm_isLP64(int64_t self) { (void)self; return 8 == sizeof(void *); }
int64_t jc_hsa_vm_release(int64_t self) { (void)self; return jstat_sys_prop("java.vm.version"); }
int64_t jc_hsa_vm_sysProp(int64_t self, int64_t key) {
  (void)self;
  int64_t v = jc_system_getProperty(key);
  return v ? v : 0;
}
int64_t jc_hsa_vm_sysProps(int64_t self) { (void)self; return jc_system_getProperties(); }
int32_t jc_hsa_vm_boolFlag(int64_t self, int64_t key) {
  (void)self; (void)key;
  return 0;
}
