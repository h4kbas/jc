/* java.sql / javax.sql runtime support: DriverManager, SQL exceptions,
 * JDBC value types and the JDBCType enum model. */
#include "jc.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------- helpers */

static int64_t jc_str_c(const char *s) {
  if (s == NULL) return 0;
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *jc_s_utf8(int64_t s) {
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

static int64_t jc_s_utf8_len(const char *b, size_t n) {
  return jc_string_from_utf8(b, (int32_t)n);
}

static int64_t jdbc_default_tz(void) {
  int64_t tz = jc_timezone_getDefault();
  int64_t id = jc_timezone_getID(tz);
  return (int64_t)(intptr_t)jc_s_utf8(id);
}

static char *jdbc_default_tz_cstr(void) {
  int64_t tz = jc_timezone_getDefault();
  return jc_s_utf8(jc_timezone_getID(tz));
}

static void jdbc_throw_named(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void jdbc_throw_iae(const char *msg) {
  jdbc_throw_named("java/lang/IllegalArgumentException", msg);
}

static int64_t jdbc_floor_div(int64_t a, int64_t b) {
  int64_t q = a / b;
  if ((a % b != 0) && ((a ^ b) < 0)) q--;
  return q;
}

static int64_t jdbc_floor_mod(int64_t a, int64_t b) {
  int64_t r = a % b;
  if (r != 0 && ((r ^ b) < 0)) r += b;
  return r;
}

/* ----------------------------------------------------------- SQLException */

#define SQLE_NEXT_OFF    40
#define SQLE_STATE_OFF   48
#define SQLE_VENDOR_OFF  56
#define SQLCI_MAP_OFF    64
#define BATCH_COUNTS_OFF 64
#define BATCH_LCOUNTS_OFF 72
#define DT_INDEX_OFF     64
#define DT_PARAM_OFF     68
#define DT_READ_OFF      72
#define DT_DATA_OFF      76
#define DT_TRANSFER_OFF  80

static int64_t sql_exc_alloc(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/sql/SQLException");
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void sql_init_fields(int64_t o, int64_t reason, int64_t state,
                            int32_t vendor, int64_t cause, int32_t cause_mode) {
  if (o == 0) jc_throw_null();
  if (cause_mode == 0) {
    jc_throwable_init(o, reason);
  } else if (cause_mode == 2) {
    jc_throwable_init_cause_only(o, cause);
  } else {
    jc_throwable_init_cause(o, reason, cause);
  }
  *(int64_t *)((char *)(intptr_t)o + SQLE_NEXT_OFF) = 0;
  *(int64_t *)((char *)(intptr_t)o + SQLE_STATE_OFF) = state;
  *(int32_t *)((char *)(intptr_t)o + SQLE_VENDOR_OFF) = vendor;
}

static int64_t sql_exc_new_c(const char *cls, const char *reason,
                             const char *state, int32_t vendor, int64_t cause) {
  int64_t o = sql_exc_alloc(cls);
  sql_init_fields(o, jc_str_c(reason), jc_str_c(state), vendor, cause,
                  cause != 0 ? 1 : 0);
  return o;
}

static void sql_throw_c(const char *reason, const char *state) {
  int64_t o = sql_exc_new_c("java/sql/SQLException", reason, state, 0, 0);
  jc_throw(o);
}

static int64_t sql_exc_with_prefix(const char *prefix, int64_t suffix) {
  char *s = jc_s_utf8(suffix);
  size_t pn = strlen(prefix);
  size_t sn = s != NULL ? strlen(s) : 0;
  char *buf = (char *)GC_MALLOC(pn + sn + 1);
  memcpy(buf, prefix, pn);
  if (sn > 0) memcpy(buf + pn, s, sn);
  buf[pn + sn] = '\0';
  return jc_str_c(buf);
}

void jc_sqlexc_init0(int64_t o) {
  sql_init_fields(o, 0, 0, 0, 0, 0);
}
void jc_sqlexc_init_reason(int64_t o, int64_t reason) {
  sql_init_fields(o, reason, 0, 0, 0, 0);
}
void jc_sqlexc_init_state(int64_t o, int64_t reason, int64_t state) {
  sql_init_fields(o, reason, state, 0, 0, 0);
}
void jc_sqlexc_init_full(int64_t o, int64_t reason, int64_t state, int32_t vendor) {
  sql_init_fields(o, reason, state, vendor, 0, 0);
}
void jc_sqlexc_init_cause(int64_t o, int64_t cause) {
  sql_init_fields(o, 0, 0, 0, cause, 2);
}
void jc_sqlexc_init_reason_cause(int64_t o, int64_t reason, int64_t cause) {
  sql_init_fields(o, reason, 0, 0, cause, 1);
}
void jc_sqlexc_init_state_cause(int64_t o, int64_t reason, int64_t state, int64_t cause) {
  sql_init_fields(o, reason, state, 0, cause, 1);
}
void jc_sqlexc_init_full_cause(int64_t o, int64_t reason, int64_t state, int32_t vendor, int64_t cause) {
  sql_init_fields(o, reason, state, vendor, cause, 1);
}

int64_t jc_sqlexc_getSQLState(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + SQLE_STATE_OFF);
}
int32_t jc_sqlexc_getErrorCode(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + SQLE_VENDOR_OFF);
}
int64_t jc_sqlexc_getNextException(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + SQLE_NEXT_OFF);
}
void jc_sqlexc_setNextException(int64_t o, int64_t ex) {
  if (o == 0) jc_throw_null();
  if (ex == 0) return;
  int64_t cur = o;
  for (int32_t guard = 0; guard < 100000; guard++) {
    int64_t next = *(int64_t *)((char *)(intptr_t)cur + SQLE_NEXT_OFF);
    if (next == 0) {
      *(int64_t *)((char *)(intptr_t)cur + SQLE_NEXT_OFF) = ex;
      return;
    }
    cur = next;
  }
}
int64_t jc_sqlwarning_getNextWarning(int64_t o) { return jc_sqlexc_getNextException(o); }
void jc_sqlwarning_setNextWarning(int64_t o, int64_t w) { jc_sqlexc_setNextException(o, w); }

int64_t jc_sqlexc_iterator(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *lk = jc_class_for_name("java/util/ArrayList");
  jc_object *list = (jc_object *)jc_alloc(lk);
  int64_t li = (int64_t)(intptr_t)list;
  jc_list_init(li);
  int64_t cur = o;
  int32_t guard = 0;
  while (cur != 0 && guard++ < 10000) {
    jc_list_add(li, cur);
    cur = *(int64_t *)((char *)(intptr_t)cur + SQLE_NEXT_OFF);
  }
  jc_throwable *t = (jc_throwable *)(intptr_t)o;
  int64_t cause = (int64_t)(intptr_t)t->cause;
  guard = 0;
  while (cause != 0 && guard++ < 10000) {
    jc_list_add(li, cause);
    if (jc_class_of(cause) == NULL) break;
    jc_throwable *ct = (jc_throwable *)(intptr_t)cause;
    cause = (int64_t)(intptr_t)ct->cause;
  }
  return jc_list_iterator(li);
}

/* SQLClientInfoException */
void jc_sqlclientinfo_init0(int64_t o) {
  sql_init_fields(o, 0, 0, 0, 0, 0);
  *(int64_t *)((char *)(intptr_t)o + SQLCI_MAP_OFF) = 0;
}
static void sqlclientinfo_core(int64_t o, int64_t reason, int64_t state,
                               int32_t vendor, int64_t cause, int32_t cause_mode,
                               int64_t map) {
  sql_init_fields(o, reason, state, vendor, cause, cause_mode);
  *(int64_t *)((char *)(intptr_t)o + SQLCI_MAP_OFF) = map;
}
void jc_sqlclientinfo_init_map(int64_t o, int64_t map) {
  sqlclientinfo_core(o, 0, 0, 0, 0, 0, map);
}
void jc_sqlclientinfo_init_map_cause(int64_t o, int64_t map, int64_t cause) {
  sqlclientinfo_core(o, 0, 0, 0, cause, 2, map);
}
void jc_sqlclientinfo_init_reason_map(int64_t o, int64_t reason, int64_t map) {
  sqlclientinfo_core(o, reason, 0, 0, 0, 0, map);
}
void jc_sqlclientinfo_init_reason_map_cause(int64_t o, int64_t reason, int64_t map, int64_t cause) {
  sqlclientinfo_core(o, reason, 0, 0, cause, 1, map);
}
void jc_sqlclientinfo_init_state_map(int64_t o, int64_t reason, int64_t state, int64_t map) {
  sqlclientinfo_core(o, reason, state, 0, 0, 0, map);
}
void jc_sqlclientinfo_init_state_map_cause(int64_t o, int64_t reason, int64_t state, int64_t map, int64_t cause) {
  sqlclientinfo_core(o, reason, state, 0, cause, 1, map);
}
void jc_sqlclientinfo_init_full_map(int64_t o, int64_t reason, int64_t state, int32_t vendor, int64_t map) {
  sqlclientinfo_core(o, reason, state, vendor, 0, 0, map);
}
void jc_sqlclientinfo_init_full_map_cause(int64_t o, int64_t reason, int64_t state, int32_t vendor, int64_t map, int64_t cause) {
  sqlclientinfo_core(o, reason, state, vendor, cause, 1, map);
}
int64_t jc_sqlclientinfo_getFailedProperties(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + SQLCI_MAP_OFF);
}

/* BatchUpdateException */
static int64_t new_int_array(const int32_t *vals, int32_t n) {
  jc_class *k = jc_class_for_name("[I");
  jc_array *a = (jc_array *)jc_newarray(k, n, 4);
  if (n > 0 && vals != NULL) memcpy(a->data, vals, sizeof(int32_t) * (size_t)n);
  return (int64_t)(intptr_t)a;
}
static int64_t new_long_array(const int64_t *vals, int32_t n) {
  jc_class *k = jc_class_for_name("[J");
  jc_array *a = (jc_array *)jc_newarray(k, n, 8);
  if (n > 0 && vals != NULL) memcpy(a->data, vals, sizeof(int64_t) * (size_t)n);
  return (int64_t)(intptr_t)a;
}
static int64_t copy_int_to_long_array(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t n = a->length;
  int64_t *vals = n > 0 ? (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)n) : NULL;
  int32_t *src = (int32_t *)a->data;
  for (int32_t i = 0; i < n; i++) vals[i] = (int64_t)src[i];
  return new_long_array(vals, n);
}
static int64_t copy_long_to_int_array(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t n = a->length;
  int32_t *vals = n > 0 ? (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)n) : NULL;
  int64_t *src = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) vals[i] = (int32_t)src[i];
  return new_int_array(vals, n);
}
static int64_t copy_int_array(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arr;
  return new_int_array((int32_t *)a->data, a->length);
}
static int64_t copy_long_array(int64_t arr) {
  if (arr == 0) return 0;
  jc_array *a = (jc_array *)(intptr_t)arr;
  return new_long_array((int64_t *)a->data, a->length);
}
static void batch_set_counts(int64_t o, int64_t ints, int64_t longs) {
  *(int64_t *)((char *)(intptr_t)o + BATCH_COUNTS_OFF) = ints;
  *(int64_t *)((char *)(intptr_t)o + BATCH_LCOUNTS_OFF) = longs;
}
static void batch_core(int64_t o, int64_t reason, int64_t state, int32_t vendor,
                       int64_t cause, int32_t cause_mode, int64_t counts, int32_t longForm) {
  sql_init_fields(o, reason, state, vendor, cause, cause_mode);
  if (longForm) {
    batch_set_counts(o, copy_long_to_int_array(counts), copy_long_array(counts));
  } else {
    batch_set_counts(o, copy_int_array(counts), copy_int_to_long_array(counts));
  }
}
void jc_batchupd_init0(int64_t o) { batch_core(o, 0, 0, 0, 0, 0, 0, 0); }
void jc_batchupd_init_cause(int64_t o, int64_t cause) { batch_core(o, 0, 0, 0, cause, 2, 0, 0); }
void jc_batchupd_init_counts(int64_t o, int64_t counts) { batch_core(o, 0, 0, 0, 0, 0, counts, 0); }
void jc_batchupd_init_counts_cause(int64_t o, int64_t counts, int64_t cause) { batch_core(o, 0, 0, 0, cause, 1, counts, 0); }
void jc_batchupd_init_full_counts(int64_t o, int64_t reason, int64_t state, int32_t vendor, int64_t counts) { batch_core(o, reason, state, vendor, 0, 0, counts, 0); }
void jc_batchupd_init_state_counts(int64_t o, int64_t reason, int64_t state, int64_t counts) { batch_core(o, reason, state, 0, 0, 0, counts, 0); }
void jc_batchupd_init_reason_counts(int64_t o, int64_t reason, int64_t counts) { batch_core(o, reason, 0, 0, 0, 0, counts, 0); }
void jc_batchupd_init_reason_counts_cause(int64_t o, int64_t reason, int64_t counts, int64_t cause) { batch_core(o, reason, 0, 0, cause, 1, counts, 0); }
void jc_batchupd_init_state_counts_cause(int64_t o, int64_t reason, int64_t state, int64_t counts, int64_t cause) { batch_core(o, reason, state, 0, cause, 1, counts, 0); }
void jc_batchupd_init_full_counts_cause(int64_t o, int64_t reason, int64_t state, int32_t vendor, int64_t counts, int64_t cause) { batch_core(o, reason, state, vendor, cause, 1, counts, 0); }
void jc_batchupd_init_full_longcounts_cause(int64_t o, int64_t reason, int64_t state, int32_t vendor, int64_t counts, int64_t cause) { batch_core(o, reason, state, vendor, cause, 1, counts, 1); }
int64_t jc_batchupd_getUpdateCounts(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + BATCH_COUNTS_OFF);
}
int64_t jc_batchupd_getLargeUpdateCounts(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + BATCH_LCOUNTS_OFF);
}

/* DataTruncation */
static void datatrunc_core(int64_t o, int32_t index, int32_t parameter,
                           int32_t read, int32_t dataSize, int32_t transferSize,
                           int64_t cause) {
  sql_init_fields(o, jc_str_c("Data truncation"), jc_str_c("22001"), 0, cause,
                  cause != 0 ? 1 : 0);
  *(int32_t *)((char *)(intptr_t)o + DT_INDEX_OFF) = index;
  *(int32_t *)((char *)(intptr_t)o + DT_PARAM_OFF) = parameter != 0;
  *(int32_t *)((char *)(intptr_t)o + DT_READ_OFF) = read != 0;
  *(int32_t *)((char *)(intptr_t)o + DT_DATA_OFF) = dataSize;
  *(int32_t *)((char *)(intptr_t)o + DT_TRANSFER_OFF) = transferSize;
}
void jc_datatrunc_init(int64_t o, int32_t index, int32_t parameter, int32_t read, int32_t dataSize, int32_t transferSize) {
  datatrunc_core(o, index, parameter, read, dataSize, transferSize, 0);
}
void jc_datatrunc_init_cause(int64_t o, int32_t index, int32_t parameter, int32_t read, int32_t dataSize, int32_t transferSize, int64_t cause) {
  datatrunc_core(o, index, parameter, read, dataSize, transferSize, cause);
}
int32_t jc_datatrunc_getIndex(int64_t o) { if (!o) jc_throw_null(); return *(int32_t *)((char *)(intptr_t)o + DT_INDEX_OFF); }
int32_t jc_datatrunc_getParameter(int64_t o) { if (!o) jc_throw_null(); return *(int32_t *)((char *)(intptr_t)o + DT_PARAM_OFF); }
int32_t jc_datatrunc_getRead(int64_t o) { if (!o) jc_throw_null(); return *(int32_t *)((char *)(intptr_t)o + DT_READ_OFF); }
int32_t jc_datatrunc_getDataSize(int64_t o) { if (!o) jc_throw_null(); return *(int32_t *)((char *)(intptr_t)o + DT_DATA_OFF); }
int32_t jc_datatrunc_getTransferSize(int64_t o) { if (!o) jc_throw_null(); return *(int32_t *)((char *)(intptr_t)o + DT_TRANSFER_OFF); }

/* ----------------------------------------------------------- DriverManager */

static pthread_mutex_t g_dm_mu = PTHREAD_MUTEX_INITIALIZER;
static int64_t *g_dm_drivers;
static int64_t *g_dm_actions;
static int32_t g_dm_count;
static int32_t g_dm_cap;
static int32_t g_dm_initialized;
static int32_t g_dm_initing;
static int32_t g_dm_login_timeout;
static int64_t g_dm_log_writer;
static int64_t g_dm_log_stream;

static void dm_register_raw(int64_t driver, int64_t action) {
  if (driver == 0) return;
  pthread_mutex_lock(&g_dm_mu);
  for (int32_t i = 0; i < g_dm_count; i++) {
    if (g_dm_drivers[i] == driver) {
      pthread_mutex_unlock(&g_dm_mu);
      return;
    }
  }
  if (g_dm_count == g_dm_cap) {
    int32_t cap = g_dm_cap > 0 ? g_dm_cap * 2 : 4;
    int64_t *nd = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    int64_t *na = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (g_dm_count > 0) {
      memcpy(nd, g_dm_drivers, sizeof(int64_t) * (size_t)g_dm_count);
      memcpy(na, g_dm_actions, sizeof(int64_t) * (size_t)g_dm_count);
    }
    g_dm_drivers = nd;
    g_dm_actions = na;
    g_dm_cap = cap;
  }
  g_dm_drivers[g_dm_count] = driver;
  g_dm_actions[g_dm_count] = action;
  g_dm_count++;
  pthread_mutex_unlock(&g_dm_mu);
}

static void dm_ensure_init(void) {
  if (g_dm_initialized || g_dm_initing) return;
  g_dm_initing = 1;

  /* ServiceLoader<Driver> providers from META-INF/services/java.sql.Driver. */
  jc_class *iface = jc_class_for_name("java/sql/Driver");
  if (iface != NULL) {
    int64_t sl = jc_service_load((int64_t)(intptr_t)iface);
    int64_t it = jc_service_iterator(sl);
    while (jc_iter_hasNext(it)) {
      (void)jc_iter_next(it);
    }
  }

  /* jdbc.drivers compatibility property. */
  int64_t prop = jc_system_getProperty(jc_str_c("jdbc.drivers"));
  if (prop != 0) {
    char *list = jc_s_utf8(prop);
    char *p = list;
    while (p != NULL && *p != '\0') {
      char *end = strchr(p, ':');
      if (end != NULL) *end = '\0';
      if (*p != '\0') {
        size_t n = strlen(p);
        char *slash = (char *)GC_MALLOC(n + 1);
        for (size_t i = 0; i < n; i++) slash[i] = p[i] == '.' ? '/' : p[i];
        slash[n] = '\0';
        jc_class *dc = jc_class_for_name(slash);
        int64_t exc = 0;
        if (dc != NULL) jc_jni_ensure_class_caught(dc, &exc);
      }
      if (end == NULL) break;
      p = end + 1;
    }
  }

  g_dm_initing = 0;
  g_dm_initialized = 1;
}

static int64_t dm_driver_method(int64_t driver, const char *name, const char *desc) {
  if (driver == 0) return 0;
  jc_class *dk = jc_class_of(driver);
  jc_class *iface = jc_class_for_name("java/sql/Driver");
  void *fn = NULL;
  if (dk != NULL && iface != NULL) {
    fn = jc_itab_lookup_opt(dk, iface, name, desc);
  }
  if (fn == NULL && dk != NULL) {
    fn = jc_reflect_method_fn(dk, name, desc);
  }
  return (int64_t)(intptr_t)fn;
}

static int32_t dm_call_accepts(int64_t driver, int64_t url, int64_t *excOut) {
  int64_t fn = dm_driver_method(driver, "acceptsURL", "(Ljava/lang/String;)Z");
  if (fn == 0) return 0;
  int64_t args[2] = {driver, url};
  int64_t res = 0, exc = 0;
  int32_t rc = jc_java_call_caught((void *)(intptr_t)fn, 2, args, 1, &res, &exc);
  if (excOut != NULL) *excOut = exc;
  if (rc == 0) return res != 0;
  return 0;
}

static int64_t dm_snapshot(int64_t **actionsOut, int32_t *countOut) {
  pthread_mutex_lock(&g_dm_mu);
  int32_t n = g_dm_count;
  int64_t *drivers = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  int64_t *actions = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(n > 0 ? n : 1));
  if (n > 0) {
    memcpy(drivers, g_dm_drivers, sizeof(int64_t) * (size_t)n);
    memcpy(actions, g_dm_actions, sizeof(int64_t) * (size_t)n);
  }
  pthread_mutex_unlock(&g_dm_mu);
  if (actionsOut != NULL) *actionsOut = actions;
  if (countOut != NULL) *countOut = n;
  return (int64_t)(intptr_t)drivers;
}

static int64_t dm_env_props(void) {
  int64_t p = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/Properties"));
  jc_props_init(p);
  return p;
}

int64_t jc_drivermanager_getConnection_props(int64_t url, int64_t props) {
  if (url == 0) sql_throw_c("The url cannot be null", "08001");
  dm_ensure_init();
  int32_t n = 0;
  int64_t *drivers = (int64_t *)(intptr_t)dm_snapshot(NULL, &n);
  int64_t first_exc = 0;
  for (int32_t i = 0; i < n; i++) {
    int64_t driver = drivers[i];
    int64_t fn = dm_driver_method(driver, "connect", "(Ljava/lang/String;Ljava/util/Properties;)Ljava/sql/Connection;");
    if (fn == 0) continue;
    int64_t args[3] = {driver, url, props};
    int64_t res = 0, exc = 0;
    int32_t rc = jc_java_call_caught((void *)(intptr_t)fn, 3, args, 1, &res, &exc);
    if (rc == 0) {
      if (res != 0) return res;
      continue;
    }
    if (rc == 1 && exc != 0) {
      jc_class *se = jc_class_for_name("java/sql/SQLException");
      if (se != NULL && jc_instanceof(exc, se)) {
        if (first_exc == 0) first_exc = exc;
        continue;
      }
      jc_throw(exc);
    }
  }
  if (first_exc != 0) jc_throw(first_exc);
  int64_t msg = sql_exc_with_prefix("No suitable driver found for ", url);
  int64_t o = sql_exc_alloc("java/sql/SQLException");
  sql_init_fields(o, msg, jc_str_c("08001"), 0, 0, 0);
  jc_throw(o);
  return 0;
}

int64_t jc_drivermanager_getConnection(int64_t url) {
  return jc_drivermanager_getConnection_props(url, dm_env_props());
}

int64_t jc_drivermanager_getConnection_userpass(int64_t url, int64_t user, int64_t pass) {
  int64_t info = dm_env_props();
  if (user != 0) jc_props_set(info, jc_str_c("user"), user);
  if (pass != 0) jc_props_set(info, jc_str_c("password"), pass);
  return jc_drivermanager_getConnection_props(url, info);
}

int64_t jc_drivermanager_getDriver(int64_t url) {
  if (url == 0) sql_throw_c("The url cannot be null", "08001");
  dm_ensure_init();
  int32_t n = 0;
  int64_t *drivers = (int64_t *)(intptr_t)dm_snapshot(NULL, &n);
  for (int32_t i = 0; i < n; i++) {
    int64_t exc = 0;
    if (dm_call_accepts(drivers[i], url, &exc)) return drivers[i];
    if (exc != 0) {
      jc_class *se = jc_class_for_name("java/sql/SQLException");
      if (se == NULL || !jc_instanceof(exc, se)) jc_throw(exc);
    }
  }
  sql_throw_c("No suitable driver", "08001");
  return 0;
}

void jc_drivermanager_registerDriver_action(int64_t driver, int64_t action) {
  if (driver == 0) {
    jdbc_throw_named("java/lang/NullPointerException", NULL);
    return;
  }
  dm_register_raw(driver, action);
}
void jc_drivermanager_registerDriver(int64_t driver) {
  jc_drivermanager_registerDriver_action(driver, 0);
}

void jc_drivermanager_deregisterDriver(int64_t driver) {
  if (driver == 0) return;
  dm_ensure_init();
  int64_t action = 0;
  pthread_mutex_lock(&g_dm_mu);
  for (int32_t i = 0; i < g_dm_count; i++) {
    if (g_dm_drivers[i] == driver) {
      action = g_dm_actions[i];
      for (int32_t j = i + 1; j < g_dm_count; j++) {
        g_dm_drivers[j - 1] = g_dm_drivers[j];
        g_dm_actions[j - 1] = g_dm_actions[j];
      }
      g_dm_count--;
      break;
    }
  }
  pthread_mutex_unlock(&g_dm_mu);
  if (action != 0) {
    void *fn = jc_itab_lookup_opt(jc_class_of(action), jc_class_for_name("java/sql/DriverAction"), "deregister", "()V");
    if (fn == NULL) fn = jc_reflect_method_fn(jc_class_of(action), "deregister", "()V");
    if (fn != NULL) {
      int64_t args[1] = {action};
      int64_t res = 0, exc = 0;
      int32_t rc = jc_java_call_caught(fn, 1, args, 0, &res, &exc);
      if (rc == 1 && exc != 0) jc_throw(exc);
    }
  }
}

int64_t jc_drivermanager_getDrivers(void) {
  dm_ensure_init();
  int32_t n = 0;
  int64_t *drivers = (int64_t *)(intptr_t)dm_snapshot(NULL, &n);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  for (int32_t i = 0; i < n; i++) jc_list_add(list, drivers[i]);
  jc_object *e = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)e + 8) = list;
  *(int32_t *)((char *)e + 16) = 0;
  return (int64_t)(intptr_t)e;
}

int64_t jc_drivermanager_drivers(void) {
  dm_ensure_init();
  int32_t n = 0;
  int64_t *drivers = (int64_t *)(intptr_t)dm_snapshot(NULL, &n);
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  for (int32_t i = 0; i < n; i++) jc_list_add(list, drivers[i]);
  return jc_stream_new(list, 0);
}

int32_t jc_drivermanager_getLoginTimeout(void) { return g_dm_login_timeout; }
void jc_drivermanager_setLoginTimeout(int32_t v) { g_dm_login_timeout = v; }
int64_t jc_drivermanager_getLogWriter(void) { return g_dm_log_writer; }
void jc_drivermanager_setLogWriter(int64_t w) { g_dm_log_writer = w; }
int64_t jc_drivermanager_getLogStream(void) { return g_dm_log_stream; }
void jc_drivermanager_setLogStream(int64_t s) { g_dm_log_stream = s; }

/* --------------------------------------------------------- dates and times */

void jc_sql_date_no_time_void(int64_t o, int32_t v) { (void)o; (void)v; jdbc_throw_iae(NULL); }
int32_t jc_sql_date_no_time(int64_t o) { (void)o; jdbc_throw_iae(NULL); return 0; }
int64_t jc_sql_unsupported(int64_t o) {
  (void)o;
  jdbc_throw_named("java/lang/UnsupportedOperationException", NULL);
  return 0;
}

static int64_t new_sql_object(const char *cls, int64_t millis) {
  jc_class *k = jc_class_for_name(cls);
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_date_setTime(o, millis);
  return o;
}

static int jdbc_int_slice(const char *s, int start, int end, int *out) {
  if (start >= end) return 0;
  long v = 0;
  for (int i = start; i < end; i++) {
    if (s[i] < '0' || s[i] > '9') return 0;
    v = v * 10 + (s[i] - '0');
    if (v > 1000000000L) return 0;
  }
  *out = (int)v;
  return 1;
}

static int jdbc_parse_date_cstr(const char *s, int *y, int *mo, int *d) {
  if (s == NULL) return 0;
  const char *p1 = strchr(s, '-');
  if (p1 == NULL) return 0;
  const char *p2 = strchr(p1 + 1, '-');
  if (p2 == NULL) return 0;
  const char *end = s + strlen(s);
  if (!jdbc_int_slice(s, 0, (int)(p1 - s), y)) return 0;
  if (!jdbc_int_slice(s, (int)(p1 - s) + 1, (int)(p2 - s), mo)) return 0;
  if (!jdbc_int_slice(s, (int)(p2 - s) + 1, (int)(end - s), d)) return 0;
  return *mo >= 1 && *mo <= 12 && *d >= 1 && *d <= 31;
}

/* Parse a signed decimal int field the way Integer.parseInt(CharSequence,int,int,int)
 * does (Time.valueOf splits on ':' and parses each slice). Returns 1 on success. */
static int jdbc_parse_int_slice(const char *s, size_t start, size_t end, int *out) {
  if (start >= end) return 0;
  size_t i = start;
  int neg = 0;
  if (s[i] == '-' || s[i] == '+') {
    neg = s[i] == '-';
    if (++i >= end) return 0;
  }
  int64_t limit = neg ? 2147483648LL : 2147483647LL;
  int64_t acc = 0;
  for (; i < end; i++) {
    char c = s[i];
    if (c < '0' || c > '9') return 0;
    int digit = c - '0';
    if (acc > (limit - digit) / 10) return 0;
    acc = acc * 10 + digit;
  }
  *out = (int)(neg ? -acc : acc);
  return 1;
}

/* Returns 1 on success, 0 for an IllegalArgumentException malformed shape,
 * and -1 for a NumberFormatException in one of the numeric fields. */
static int jdbc_parse_time_cstr(const char *s, int *h, int *mi, int *sec) {
  if (s == NULL) return 0;
  const char *p1 = strchr(s, ':');
  const char *p2 = p1 != NULL ? strchr(p1 + 1, ':') : NULL;
  size_t len = strlen(s);
  if (p1 == NULL || p2 == NULL || p1 <= s || (size_t)(p2 - s) >= len - 1) return 0;
  size_t c1 = (size_t)(p1 - s);
  size_t c2 = (size_t)(p2 - s);
  if (!jdbc_parse_int_slice(s, 0, c1, h)) return -1;
  if (!jdbc_parse_int_slice(s, c1 + 1, c2, mi)) return -1;
  if (!jdbc_parse_int_slice(s, c2 + 1, len, sec)) return -1;
  return 1;
}

static void jdbc_civil_from_millis(int64_t millis, int *y, int *mo, int *d,
                                   int *h, int *mi, int *s, int *ms) {
  int wday = 0, yday = 0, isdst = 0;
  int32_t off = 0, dst = 0;
  char *zid = jdbc_default_tz_cstr();
  jc_tz_civil_from_millis(millis, zid, y, mo, d, h, mi, s, ms, &wday, &yday,
                          &isdst, &off, &dst);
}

void jc_sqldate_init_ymd(int64_t o, int32_t y, int32_t m, int32_t d) {
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(y + 1900, m + 1, d, 0, 0, 0, 0, zid);
  jc_date_setTime(o, millis);
}

void jc_sqldate_setTime(int64_t o, int64_t millis) { jc_date_setTime(o, millis); }

int64_t jc_sqldate_valueOf(int64_t text) {
  if (text == 0) {
    jdbc_throw_iae(NULL);
    return 0;
  }
  char *s = jc_s_utf8(text);
  int y, m, d;
  if (!jdbc_parse_date_cstr(s, &y, &m, &d)) {
    jdbc_throw_iae(NULL);
    return 0;
  }
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(y, m, d, 0, 0, 0, 0, zid);
  return new_sql_object("java/sql/Date", millis);
}

int64_t jc_sqldate_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int y, mo, d, h, mi, s, ms;
  jdbc_civil_from_millis(jc_date_getTime(o), &y, &mo, &d, &h, &mi, &s, &ms);
  char buf[64];
  snprintf(buf, sizeof buf, "%04d-%02d-%02d", y, mo, d);
  return jc_str_c(buf);
}

int64_t jc_sqldate_valueOf_localdate(int64_t date) {
  if (date == 0) jc_throw_null();
  int y = jc_localdate_getYear(date);
  int m = jc_localdate_getMonthValue(date);
  int d = jc_localdate_getDayOfMonth(date);
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(y, m, d, 0, 0, 0, 0, zid);
  return new_sql_object("java/sql/Date", millis);
}

int64_t jc_sqldate_toLocalDate(int64_t o) {
  if (o == 0) jc_throw_null();
  int y, mo, d, h, mi, s, ms;
  jdbc_civil_from_millis(jc_date_getTime(o), &y, &mo, &d, &h, &mi, &s, &ms);
  return jc_localdate_of(y, mo, d);
}

void jc_sqltime_init_hms(int64_t o, int32_t h, int32_t m, int32_t s) {
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(1970, 1, 1, h, m, s, 0, zid);
  jc_date_setTime(o, millis);
}

int64_t jc_sqltime_valueOf(int64_t text) {
  if (text == 0) {
    jdbc_throw_iae(NULL);
    return 0;
  }
  char *s = jc_s_utf8(text);
  int h, m, sec;
  int parsed = jdbc_parse_time_cstr(s, &h, &m, &sec);
  if (parsed <= 0) {
    if (parsed < 0) jdbc_throw_named("java/lang/NumberFormatException", NULL);
    else jdbc_throw_iae(NULL);
    return 0;
  }
  char *zid = jdbc_default_tz_cstr();
  int64_t local_secs = (int64_t)h * 3600 + (int64_t)m * 60 + sec;
  int64_t millis = jc_tz_from_local_seconds(local_secs, 0, zid);
  return new_sql_object("java/sql/Time", millis);
}

int64_t jc_sqltime_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int y, mo, d, h, mi, s, ms;
  jdbc_civil_from_millis(jc_date_getTime(o), &y, &mo, &d, &h, &mi, &s, &ms);
  char buf[32];
  snprintf(buf, sizeof buf, "%02d:%02d:%02d", h, mi, s);
  return jc_str_c(buf);
}

int64_t jc_sqltime_valueOf_localtime(int64_t t) {
  if (t == 0) jc_throw_null();
  int h = jc_localtime_getHour(t);
  int m = jc_localtime_getMinute(t);
  int s = jc_localtime_getSecond(t);
  int n = jc_localtime_getNano(t);
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(1970, 1, 1, h, m, s, n / 1000000, zid);
  return new_sql_object("java/sql/Time", millis);
}

int64_t jc_sqltime_toLocalTime(int64_t o) {
  if (o == 0) jc_throw_null();
  int y, mo, d, h, mi, s, ms;
  jdbc_civil_from_millis(jc_date_getTime(o), &y, &mo, &d, &h, &mi, &s, &ms);
  return jc_localtime_of_hmsn(h, mi, s, ms * 1000000);
}

/* Timestamp layout: super millis at +8 (whole seconds * 1000), nanos at +16. */
static int32_t ts_nanos(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 16);
}
static void ts_set_nanos_raw(int64_t o, int32_t n) {
  *(int32_t *)((char *)(intptr_t)o + 16) = n;
}
static int64_t ts_base_millis(int64_t o) {
  if (o == 0) jc_throw_null();
  return jc_date_getTime(o);
}
static int64_t ts_full_millis(int64_t o) {
  return ts_base_millis(o) + (int64_t)(ts_nanos(o) / 1000000);
}

void jc_sqlts_init_long(int64_t o, int64_t millis) {
  int64_t rem = jdbc_floor_mod(millis, 1000);
  jc_date_setTime(o, millis - rem);
  ts_set_nanos_raw(o, (int32_t)(rem * 1000000));
}
void jc_sqlts_init_ymdhmsn(int64_t o, int32_t y, int32_t mo, int32_t d,
                           int32_t h, int32_t mi, int32_t s, int32_t n) {
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(y + 1900, mo + 1, d, h, mi, s, 0, zid);
  jc_date_setTime(o, millis);
  ts_set_nanos_raw(o, n);
}
void jc_sqlts_setTime(int64_t o, int64_t millis) {
  int64_t rem = jdbc_floor_mod(millis, 1000);
  jc_date_setTime(o, millis - rem);
  ts_set_nanos_raw(o, (int32_t)(rem * 1000000));
}
int64_t jc_sqlts_getTime(int64_t o) { return ts_full_millis(o); }
int32_t jc_sqlts_getNanos(int64_t o) { return ts_nanos(o); }
void jc_sqlts_setNanos(int64_t o, int32_t n) {
  if (n < 0 || n > 999999999) {
    jdbc_throw_iae("nanos > 999999999 or < 0");
    return;
  }
  ts_set_nanos_raw(o, n);
}

int64_t jc_sqlts_valueOf(int64_t text) {
  if (text == 0) {
    jdbc_throw_iae("null string");
    return 0;
  }
  char *s = jc_s_utf8(text);
  int y, mo, d, h, mi, sec, consumed = 0;
  if (sscanf(s, "%d-%d-%d %d:%d:%d%n", &y, &mo, &d, &h, &mi, &sec, &consumed) != 6) {
    jdbc_throw_iae("Timestamp format must be yyyy-mm-dd hh:mm:ss[.fffffffff]");
    return 0;
  }
  int32_t nanos = 0;
  const char *rest = s + consumed;
  if (*rest == '.') {
    rest++;
    int digits = 0;
    long frac = 0;
    while (*rest >= '0' && *rest <= '9') {
      if (digits >= 9) {
        jdbc_throw_iae("Timestamp format must be yyyy-mm-dd hh:mm:ss[.fffffffff]");
        return 0;
      }
      frac = frac * 10 + (*rest - '0');
      digits++;
      rest++;
    }
    if (digits == 0) {
      jdbc_throw_iae("Timestamp format must be yyyy-mm-dd hh:mm:ss[.fffffffff]");
      return 0;
    }
    while (digits < 9) {
      frac *= 10;
      digits++;
    }
    nanos = (int32_t)frac;
  }
  if (*rest != '\0' || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 ||
      mi < 0 || mi > 59 || sec < 0 || sec > 59) {
    jdbc_throw_iae("Timestamp format must be yyyy-mm-dd hh:mm:ss[.fffffffff]");
    return 0;
  }
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(y, mo, d, h, mi, sec, 0, zid);
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/sql/Timestamp"));
  jc_date_setTime(o, millis);
  ts_set_nanos_raw(o, nanos);
  return o;
}

int64_t jc_sqlts_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int y, mo, d, h, mi, s, ms;
  jdbc_civil_from_millis(ts_base_millis(o), &y, &mo, &d, &h, &mi, &s, &ms);
  char buf[128];
  int n = snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d", y, mo, d, h, mi, s);
  int32_t nanos = ts_nanos(o);
  if (nanos == 0) {
    snprintf(buf + n, sizeof buf - (size_t)n, ".0");
  } else {
    char frac[16];
    snprintf(frac, sizeof frac, "%09d", nanos);
    int len = 9;
    while (len > 1 && frac[len - 1] == '0') len--;
    frac[len] = '\0';
    snprintf(buf + n, sizeof buf - (size_t)n, ".%s", frac);
  }
  return jc_str_c(buf);
}

static int32_t ts_cmp(int64_t a, int64_t b) {
  int64_t ab = ts_base_millis(a), bb = ts_base_millis(b);
  if (ab != bb) return ab < bb ? -1 : 1;
  int32_t an = ts_nanos(a), bn = ts_nanos(b);
  return an < bn ? -1 : (an > bn ? 1 : 0);
}

int32_t jc_sqlts_equals_ts(int64_t o, int64_t other) {
  if (o == 0 || other == 0) return 0;
  return ts_cmp(o, other) == 0;
}
int32_t jc_sqlts_equals_obj(int64_t o, int64_t other) {
  if (o == 0 || other == 0) return 0;
  jc_class *tk = jc_class_for_name("java/sql/Timestamp");
  if (tk == NULL || !jc_instanceof(other, tk)) return 0;
  return ts_cmp(o, other) == 0;
}
int32_t jc_sqlts_before(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  return ts_cmp(o, other) < 0;
}
int32_t jc_sqlts_after(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  return ts_cmp(o, other) > 0;
}
int32_t jc_sqlts_compareTo_ts(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  return ts_cmp(o, other);
}
int32_t jc_sqlts_compareTo_date(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  jc_class *tk = jc_class_for_name("java/sql/Timestamp");
  if (tk != NULL && jc_instanceof(other, tk)) return ts_cmp(o, other);
  int64_t a = ts_full_millis(o), b = jc_date_getTime(other);
  return a < b ? -1 : (a > b ? 1 : 0);
}
int32_t jc_sqlts_compareTo_obj(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  jc_class *tk = jc_class_for_name("java/sql/Timestamp");
  if (tk != NULL && jc_instanceof(other, tk)) return ts_cmp(o, other);
  jc_class *dk = jc_class_for_name("java/util/Date");
  if (dk != NULL && jc_instanceof(other, dk)) {
    int64_t a = ts_full_millis(o), b = jc_date_getTime(other);
    return a < b ? -1 : (a > b ? 1 : 0);
  }
  jdbc_throw_named("java/lang/ClassCastException", NULL);
  return 0;
}
int32_t jc_sqlts_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  uint64_t bits = (uint64_t)ts_full_millis(o);
  int32_t lo = (int32_t)(uint32_t)bits;
  int32_t hi = (int32_t)(uint32_t)(bits >> 32);
  return (int32_t)((uint32_t)lo ^ (uint32_t)hi);
}

int64_t jc_sqlts_toLocalDateTime(int64_t o) {
  if (o == 0) jc_throw_null();
  int y, mo, d, h, mi, s, ms;
  jdbc_civil_from_millis(ts_base_millis(o), &y, &mo, &d, &h, &mi, &s, &ms);
  return jc_localdatetime_of_8(y, mo, d, h, mi, s, ts_nanos(o));
}
int64_t jc_sqlts_valueOf_ldt(int64_t ldt) {
  if (ldt == 0) jc_throw_null();
  int y = jc_localdatetime_getYear(ldt);
  int mo = jc_localdatetime_getMonthValue(ldt);
  int d = jc_localdatetime_getDayOfMonth(ldt);
  int h = jc_localdatetime_getHour(ldt);
  int mi = jc_localdatetime_getMinute(ldt);
  int s = jc_localdatetime_getSecond(ldt);
  int n = jc_localdatetime_getNano(ldt);
  char *zid = jdbc_default_tz_cstr();
  int64_t millis = jc_tz_millis_from_civil(y, mo, d, h, mi, s, 0, zid);
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/sql/Timestamp"));
  jc_date_setTime(o, millis);
  ts_set_nanos_raw(o, n);
  return o;
}
int64_t jc_sqlts_from_instant(int64_t inst) {
  if (inst == 0) jc_throw_null();
  int64_t sec = jc_instant_getEpochSecond(inst);
  int32_t nano = jc_instant_getNano(inst);
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/sql/Timestamp"));
  jc_date_setTime(o, sec * 1000);
  ts_set_nanos_raw(o, nano);
  return o;
}
int64_t jc_sqlts_toInstant(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t base = ts_base_millis(o);
  return jc_instant_ofEpochSecondNano(jdbc_floor_div(base, 1000), ts_nanos(o));
}

/* -------------------------------------------------------- DriverPropertyInfo */

void jc_dpi_init(int64_t o, int64_t name, int64_t value) {
  if (o == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
  *(int64_t *)((char *)(intptr_t)o + 16) = 0;
  *(int64_t *)((char *)(intptr_t)o + 24) = 0;
  *(int64_t *)((char *)(intptr_t)o + 32) = value;
  *(int64_t *)((char *)(intptr_t)o + 40) = 0;
}

/* --------------------------------------------------------------- JDBC enums */

static const char *const jdbctype_names[] = {
	"BIT", "TINYINT", "SMALLINT", "INTEGER", "BIGINT", "FLOAT", "REAL",
	"DOUBLE", "NUMERIC", "DECIMAL", "CHAR", "VARCHAR", "LONGVARCHAR",
	"DATE", "TIME", "TIMESTAMP", "BINARY", "VARBINARY", "LONGVARBINARY",
	"NULL", "OTHER", "JAVA_OBJECT", "DISTINCT", "STRUCT", "ARRAY",
	"BLOB", "CLOB", "REF", "DATALINK", "BOOLEAN", "ROWID", "NCHAR",
	"NVARCHAR", "LONGNVARCHAR", "NCLOB", "SQLXML", "REF_CURSOR",
	"TIME_WITH_TIMEZONE", "TIMESTAMP_WITH_TIMEZONE"
};
static const int32_t jdbctype_types[] = {
	-7, -6, 5, 4, -5, 6, 7, 8, 2, 3, 1, 12, -1, 91, 92, 93, -2, -3, -4,
	0, 1111, 2000, 2001, 2002, 2003, 2004, 2005, 2006, 70, 16, -8, -15,
	-9, -16, 2011, 2009, 2012, 2013, 2014
};
#define JDBC_TYPE_COUNT ((int32_t)(sizeof(jdbctype_names) / sizeof(jdbctype_names[0])))

static const char *const rowid_names[] = {
	"ROWID_UNSUPPORTED", "ROWID_VALID_OTHER", "ROWID_VALID_SESSION",
	"ROWID_VALID_TRANSACTION", "ROWID_VALID_FOREVER"
};
#define ROWID_COUNT 5
static const char *const clientinfo_names[] = {
	"REASON_UNKNOWN", "REASON_UNKNOWN_PROPERTY", "REASON_VALUE_INVALID",
	"REASON_VALUE_TRUNCATED"
};
#define CLIENTINFO_COUNT 4
static const char *const pseudocolumn_names[] = {
	"SELECT_LIST_ONLY", "WHERE_CLAUSE_ONLY", "NO_USAGE_RESTRICTIONS",
	"USAGE_UNKNOWN"
};
#define PSEUDOCOLUMN_COUNT 4

static int64_t g_jdbctype_cache[JDBC_TYPE_COUNT];
static int64_t g_rowid_cache[ROWID_COUNT];
static int64_t g_clientinfo_cache[CLIENTINFO_COUNT];
static int64_t g_pseudocolumn_cache[PSEUDOCOLUMN_COUNT];

static int64_t make_jdbc_enum(const char *cls, const char *name, int32_t ordinal) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/Enum");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o, jc_str_c(name), ordinal);
  return (int64_t)(intptr_t)o;
}

int64_t jc_jdbctype_const(int32_t idx) {
  if (idx < 0 || idx >= JDBC_TYPE_COUNT) idx = 0;
  if (g_jdbctype_cache[idx] == 0) {
    g_jdbctype_cache[idx] = make_jdbc_enum("java/sql/JDBCType", jdbctype_names[idx], idx);
  }
  return g_jdbctype_cache[idx];
}
int64_t jc_rowid_const(int32_t idx) {
  if (idx < 0 || idx >= ROWID_COUNT) idx = 0;
  if (g_rowid_cache[idx] == 0) {
    g_rowid_cache[idx] = make_jdbc_enum("java/sql/RowIdLifetime", rowid_names[idx], idx);
  }
  return g_rowid_cache[idx];
}
int64_t jc_clientinfo_const(int32_t idx) {
  if (idx < 0 || idx >= CLIENTINFO_COUNT) idx = 0;
  if (g_clientinfo_cache[idx] == 0) {
    g_clientinfo_cache[idx] = make_jdbc_enum("java/sql/ClientInfoStatus", clientinfo_names[idx], idx);
  }
  return g_clientinfo_cache[idx];
}
int64_t jc_pseudocolumn_const(int32_t idx) {
  if (idx < 0 || idx >= PSEUDOCOLUMN_COUNT) idx = 0;
  if (g_pseudocolumn_cache[idx] == 0) {
    g_pseudocolumn_cache[idx] = make_jdbc_enum("java/sql/PseudoColumnUsage", pseudocolumn_names[idx], idx);
  }
  return g_pseudocolumn_cache[idx];
}

int32_t jc_jdbc_enum_constants(jc_class *k, int64_t *out, int32_t max) {
  if (k == NULL || k->name == NULL) return -1;
  const char *name = k->name;
  const int64_t *cache = NULL;
  int32_t count = 0;
  if (strcmp(name, "java/sql/JDBCType") == 0) {
    cache = g_jdbctype_cache;
    count = JDBC_TYPE_COUNT;
    for (int32_t i = 0; i < count; i++) jc_jdbctype_const(i);
  } else if (strcmp(name, "java/sql/RowIdLifetime") == 0) {
    cache = g_rowid_cache;
    count = ROWID_COUNT;
    for (int32_t i = 0; i < count; i++) jc_rowid_const(i);
  } else if (strcmp(name, "java/sql/ClientInfoStatus") == 0) {
    cache = g_clientinfo_cache;
    count = CLIENTINFO_COUNT;
    for (int32_t i = 0; i < count; i++) jc_clientinfo_const(i);
  } else if (strcmp(name, "java/sql/PseudoColumnUsage") == 0) {
    cache = g_pseudocolumn_cache;
    count = PSEUDOCOLUMN_COUNT;
    for (int32_t i = 0; i < count; i++) jc_pseudocolumn_const(i);
  } else {
    return -1;
  }
  if (out != NULL) {
    for (int32_t i = 0; i < count && i < max; i++) out[i] = cache[i];
  }
  return count;
}

static int64_t enum_array_value(const char *arrayCls, const int64_t *vals, int32_t n) {
  jc_class *ak = jc_class_for_name(arrayCls);
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  int64_t *data = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) data[i] = vals[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_jdbctype_values(void) {
  int64_t vals[JDBC_TYPE_COUNT];
  for (int32_t i = 0; i < JDBC_TYPE_COUNT; i++) vals[i] = jc_jdbctype_const(i);
  return enum_array_value("[Ljava/sql/JDBCType;", vals, JDBC_TYPE_COUNT);
}
int64_t jc_rowid_values(void) {
  int64_t vals[ROWID_COUNT];
  for (int32_t i = 0; i < ROWID_COUNT; i++) vals[i] = jc_rowid_const(i);
  return enum_array_value("[Ljava/sql/RowIdLifetime;", vals, ROWID_COUNT);
}
int64_t jc_clientinfo_values(void) {
  int64_t vals[CLIENTINFO_COUNT];
  for (int32_t i = 0; i < CLIENTINFO_COUNT; i++) vals[i] = jc_clientinfo_const(i);
  return enum_array_value("[Ljava/sql/ClientInfoStatus;", vals, CLIENTINFO_COUNT);
}
int64_t jc_pseudocolumn_values(void) {
  int64_t vals[PSEUDOCOLUMN_COUNT];
  for (int32_t i = 0; i < PSEUDOCOLUMN_COUNT; i++) vals[i] = jc_pseudocolumn_const(i);
  return enum_array_value("[Ljava/sql/PseudoColumnUsage;", vals, PSEUDOCOLUMN_COUNT);
}

static int64_t enum_value_by_name(const char *dottedCls, const char *const *names,
                                  int32_t count, int64_t (*getter)(int32_t), int64_t name) {
  for (int32_t i = 0; i < count; i++) {
    if (jc_str_equals(jc_str_c(names[i]), name)) return getter(i);
  }
  char *given = jc_s_utf8(name);
  char buf[512];
  snprintf(buf, sizeof buf, "No enum constant %s.%s", dottedCls, given ? given : "null");
  jdbc_throw_iae(buf);
  return 0;
}

int64_t jc_jdbctype_valueOf_name(int64_t name) {
  if (name == 0) jc_throw_null();
  return enum_value_by_name("java.sql.JDBCType", jdbctype_names, JDBC_TYPE_COUNT, jc_jdbctype_const, name);
}
int64_t jc_jdbctype_valueOf_int(int32_t type) {
  for (int32_t i = 0; i < JDBC_TYPE_COUNT; i++) {
    if (jdbctype_types[i] == type) return jc_jdbctype_const(i);
  }
  char buf[128];
  snprintf(buf, sizeof buf, "Type:%d is not a valid Types.java value.", type);
  jdbc_throw_iae(buf);
  return 0;
}
int64_t jc_rowid_valueOf_name(int64_t name) {
  if (name == 0) jc_throw_null();
  return enum_value_by_name("java.sql.RowIdLifetime", rowid_names, ROWID_COUNT, jc_rowid_const, name);
}
int64_t jc_clientinfo_valueOf_name(int64_t name) {
  if (name == 0) jc_throw_null();
  return enum_value_by_name("java.sql.ClientInfoStatus", clientinfo_names, CLIENTINFO_COUNT, jc_clientinfo_const, name);
}
int64_t jc_pseudocolumn_valueOf_name(int64_t name) {
  if (name == 0) jc_throw_null();
  return enum_value_by_name("java.sql.PseudoColumnUsage", pseudocolumn_names, PSEUDOCOLUMN_COUNT, jc_pseudocolumn_const, name);
}

int64_t jc_jdbctype_getName(int64_t o) { return jc_enum_name(o); }
int64_t jc_jdbctype_getVendor(int64_t o) { (void)o; return jc_str_c("java.sql"); }
int64_t jc_jdbctype_getVendorTypeNumber(int64_t o) {
  int32_t ord = jc_enum_ordinal(o);
  if (ord < 0 || ord >= JDBC_TYPE_COUNT) ord = 0;
  return jc_box(jc_class_for_name("java/lang/Integer"), jdbctype_types[ord]);
}

/* ------------------------------------------------------------ javax.sql events */

void jc_eventobject_init(int64_t o, int64_t source) {
  if (source == 0) {
    jdbc_throw_iae("null source");
    return;
  }
  *(int64_t *)((char *)(intptr_t)o + 8) = source;
}
int64_t jc_eventobject_getSource(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
void jc_connectionevent_init(int64_t o, int64_t source) {
  jc_eventobject_init(o, source);
  *(int64_t *)((char *)(intptr_t)o + 16) = 0;
}
void jc_connectionevent_init_ex(int64_t o, int64_t source, int64_t ex) {
  jc_eventobject_init(o, source);
  *(int64_t *)((char *)(intptr_t)o + 16) = ex;
}
int64_t jc_connectionevent_getSQLException(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
void jc_statementevent_init(int64_t o, int64_t source, int64_t stmt) {
  jc_eventobject_init(o, source);
  *(int64_t *)((char *)(intptr_t)o + 16) = 0;
  *(int64_t *)((char *)(intptr_t)o + 24) = stmt;
}
void jc_statementevent_init_ex(int64_t o, int64_t source, int64_t stmt, int64_t ex) {
  jc_eventobject_init(o, source);
  *(int64_t *)((char *)(intptr_t)o + 16) = ex;
  *(int64_t *)((char *)(intptr_t)o + 24) = stmt;
}
int64_t jc_statementevent_getStatement(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 24);
}
int64_t jc_statementevent_getSQLException(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
void jc_rowsetevent_init(int64_t o, int64_t source) {
  jc_eventobject_init(o, source);
}

/* ------------------------------------------------------------ XA support */

void jc_xaexc_init_code(int64_t o, int32_t code) {
  jc_throwable_init(o, 0);
  *(int32_t *)((char *)(intptr_t)o + 40) = code;
}
void jc_xaexc_init_code_reason(int64_t o, int32_t code, int64_t reason) {
  jc_throwable_init(o, reason);
  *(int32_t *)((char *)(intptr_t)o + 40) = code;
}
void jc_xaexc_init_code_cause(int64_t o, int32_t code, int64_t cause) {
  jc_throwable_init_cause_only(o, cause);
  *(int32_t *)((char *)(intptr_t)o + 40) = code;
}
void jc_xaexc_init_code_reason_cause(int64_t o, int32_t code, int64_t reason, int64_t cause) {
  jc_throwable_init_cause(o, reason, cause);
  *(int32_t *)((char *)(intptr_t)o + 40) = code;
}
int32_t jc_xaexc_getErrorCode(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 40);
}
int64_t jc_rowsetwarning_getNextWarning(int64_t o) { return jc_sqlexc_getNextException(o); }
void jc_rowsetwarning_setNextWarning(int64_t o, int64_t w) { jc_sqlexc_setNextException(o, w); }
