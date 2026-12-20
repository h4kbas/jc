/* java.sql.rowset provider runtime: RowSetProvider/RowSetFactory,
 * CachedRowSet/WebRowSet/JdbcRowSet/FilteredRowSet/JoinRowSet implementations,
 * RowSetMetaDataImpl and WebRowSet XML round-tripping. */
#include "jc.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Existing JDBC entry points not declared in jc.h. */
int64_t jc_drivermanager_getConnection(int64_t url);
int64_t jc_drivermanager_getConnection_userpass(int64_t url, int64_t user, int64_t pass);
int64_t jc_sqldate_valueOf(int64_t text);
int64_t jc_sqltime_valueOf(int64_t text);
int64_t jc_sqlts_valueOf(int64_t text);
void jc_bigdec_init(int64_t self, int64_t strval);

static int64_t rs_str_c(const char *s) {
  if (s == NULL) return 0;
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *rs_utf8(int64_t s) {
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
    } else if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length &&
               str->chars[i + 1] >= 0xDC00 && str->chars[i + 1] <= 0xDFFF) {
      uint32_t cp = 0x10000 + ((c - 0xD800) << 10) + (str->chars[++i] - 0xDC00);
      out[n++] = (char)(0xF0 | (cp >> 18));
      out[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (cp & 0x3F));
    } else {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = '\0';
  return out;
}

static void rs_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/sql/SQLException");
  jc_throw_class(k, msg);
}

static void rs_throw_sql(const char *msg) { rs_throw("java/sql/SQLException", msg); }

static int32_t rs_class_is(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  return k != NULL && k->name != NULL && strcmp(k->name, name) == 0;
}

static int32_t rs_class_extends(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  for (jc_class *c = k; c != NULL; c = c->super) {
    if (c->name != NULL && strcmp(c->name, name) == 0) return 1;
  }
  return 0;
}

static int64_t rs_new_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t rs_box_int(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Integer"), (int64_t)v);
}
static int64_t rs_box_long(int64_t v) {
  return jc_box(jc_class_for_name("java/lang/Long"), v);
}
static int64_t rs_box_short(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Short"), (int64_t)(int16_t)v);
}
static int64_t rs_box_byte(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Byte"), (int64_t)(int8_t)v);
}
static int64_t rs_box_bool(int32_t v) {
  return jc_box(jc_class_for_name("java/lang/Boolean"), v != 0 ? 1 : 0);
}
static int64_t rs_box_double(int64_t bits) {
  return jc_box(jc_class_for_name("java/lang/Double"), bits);
}
static int64_t rs_box_float(int64_t bits) {
  return jc_box(jc_class_for_name("java/lang/Float"), bits & 0xffffffffLL);
}

/* Call an interface/instance method on a driver-provided or Java object. */
static int64_t rs_call(int64_t obj, const char *iface, const char *name,
                       const char *desc, int argc, const int64_t *args, int *okOut) {
  if (okOut != NULL) *okOut = 0;
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  jc_class *ik = iface != NULL ? jc_class_for_name(iface) : NULL;
  void *fn = NULL;
  if (k != NULL && ik != NULL) fn = jc_itab_lookup_opt(k, ik, name, desc);
  if (fn == NULL && k != NULL) fn = jc_reflect_method_fn(k, name, desc);
  if (fn == NULL) return 0;
  int64_t argv[16];
  if (argc > 14) argc = 14;
  argv[0] = obj;
  for (int i = 0; i < argc; i++) argv[i + 1] = args != NULL ? args[i] : 0;
  int64_t res = 0, exc = 0;
  int32_t rc = jc_java_call_caught(fn, argc + 1, argv, 1, &res, &exc);
  if (rc != 0) {
    if (exc != 0) jc_throw(exc);
    return 0;
  }
  if (okOut != NULL) *okOut = 1;
  return res;
}

static int64_t rs_call_obj(int64_t obj, const char *iface, const char *name,
                           const char *desc, int argc, const int64_t *args) {
  return rs_call(obj, iface, name, desc, argc, args, NULL);
}
static int32_t rs_call_int(int64_t obj, const char *iface, const char *name,
                           const char *desc, int argc, const int64_t *args) {
  int ok = 0;
  int64_t v = rs_call(obj, iface, name, desc, argc, args, &ok);
  return ok ? (int32_t)v : 0;
}
static int32_t rs_call_bool(int64_t obj, const char *iface, const char *name,
                            const char *desc, int argc, const int64_t *args) {
  return rs_call_int(obj, iface, name, desc, argc, args) != 0;
}
static void rs_call_void(int64_t obj, const char *iface, const char *name,
                         const char *desc, int argc, const int64_t *args) {
  rs_call(obj, iface, name, desc, argc, args, NULL);
}

/* -------------------------------------------------------------- metadata */

typedef struct RsCol {
  int64_t name, label, typeName, tableName, schemaName, catalogName, className;
  int32_t type, displaySize, precision, scale, nullable;
  int32_t autoIncrement, caseSensitive, currency, searchable, signedFlag;
  int32_t readOnly, writable, definitelyWritable;
} RsCol;

typedef struct RsMeta {
  int32_t count;
  int32_t cap;
  RsCol *cols;
} RsMeta;

static RsMeta *rs_meta_new(int32_t count) {
  RsMeta *m = (RsMeta *)GC_MALLOC(sizeof(RsMeta));
  memset(m, 0, sizeof(*m));
  if (count > 0) {
    m->cols = (RsCol *)GC_MALLOC(sizeof(RsCol) * (size_t)count);
    memset(m->cols, 0, sizeof(RsCol) * (size_t)count);
    m->count = count;
    m->cap = count;
  }
  return m;
}

static void rs_meta_ensure(RsMeta *m, int32_t n) {
  if (n <= m->cap) {
    if (n > m->count) m->count = n;
    return;
  }
  int32_t cap = m->cap > 0 ? m->cap : 4;
  while (cap < n) cap *= 2;
  RsCol *cols = (RsCol *)GC_MALLOC(sizeof(RsCol) * (size_t)cap);
  memset(cols, 0, sizeof(RsCol) * (size_t)cap);
  if (m->cols != NULL && m->count > 0) {
    memcpy(cols, m->cols, sizeof(RsCol) * (size_t)m->count);
  }
  m->cols = cols;
  m->cap = cap;
  m->count = n;
}

static RsMeta *rs_meta_clone(RsMeta *src) {
  RsMeta *m = rs_meta_new(src != NULL ? src->count : 0);
  if (src != NULL && src->count > 0) {
    memcpy(m->cols, src->cols, sizeof(RsCol) * (size_t)src->count);
  }
  return m;
}

static RsCol *rs_meta_col(RsMeta *m, int32_t idx) {
  if (m == NULL || idx < 1 || idx > m->count) rs_throw_sql("Invalid column index");
  return &m->cols[idx - 1];
}

static const char *rs_column_class_name(int32_t type) {
  switch (type) {
    case -7: return "java.lang.Boolean";
    case -6: return "java.lang.Byte";
    case 5: return "java.lang.Short";
    case 4: return "java.lang.Integer";
    case -5: return "java.lang.Long";
    case 6: return "java.lang.Float";
    case 7: return "java.lang.Double";
    case 8: return "java.lang.Double";
    case 2:
    case 3: return "java.math.BigDecimal";
    case 91: return "java.sql.Date";
    case 92: return "java.sql.Time";
    case 93: return "java.sql.Timestamp";
    case -2:
    case -3:
    case -4: return "[B";
    default: return "java.lang.String";
  }
}

static int64_t rs_meta_str(int64_t v) {
  return v != 0 ? v : rs_str_c("");
}

/* ------------------------------------------------------------- row state */

typedef struct RsRow {
  int64_t *cells;
  int64_t *orig;
  uint8_t *colUpdated;
  int32_t deleted;
  int32_t inserted;
  int32_t updated;
} RsRow;

typedef struct RowSetState {
  RsMeta *meta;
  RsRow *rows;
  int32_t count;
  int32_t cap;
  int32_t cursor; /* 0 before first, 1..count, count+1 after last */
  int32_t insertMode;
  int32_t savedCursor;
  int64_t *insertCells;
  uint8_t *insertUpdated;
  int32_t showDeleted;
  int32_t pageSize;
  int64_t command, url, dataSourceName, username, password, tableName;
  int32_t escapeProcessing, maxFieldSize, maxRows, queryTimeout;
  int32_t transactionIsolation, readOnly, type, concurrency;
  int32_t fetchDirection, fetchSize;
  int64_t typeMap;
  int64_t *params;
  int32_t paramCount;
  int32_t paramCap;
  int32_t *keyColumns;
  int32_t keyCount;
  int64_t syncProviderName;
  int64_t warnings;
  int64_t *listeners;
  int32_t listenerCount;
  int32_t listenerCap;
  int64_t filter;
  int32_t joinType;
  int64_t connection;
  int64_t resultSet;
  int64_t statement;
  int32_t autoCommit;
  int32_t lastNull;
  int32_t closed;
  int32_t jdbcClass;
} RowSetState;

static RowSetState *rs_state(int64_t o) {
  if (o == 0) jc_throw_null();
  RowSetState **slot = (RowSetState **)((char *)(intptr_t)o + 8);
  RowSetState *s = *slot;
  if (s == NULL) {
    s = (RowSetState *)GC_MALLOC(sizeof(RowSetState));
    memset(s, 0, sizeof(*s));
    s->meta = rs_meta_new(0);
    s->type = 1004;      /* ResultSet.TYPE_SCROLL_INSENSITIVE */
    s->concurrency = 1008; /* ResultSet.CONCUR_UPDATABLE */
    s->escapeProcessing = 1;
    s->transactionIsolation = 2;
    s->readOnly = 1;
    s->fetchDirection = 1000; /* ResultSet.FETCH_FORWARD */
    s->autoCommit = 1;
    s->syncProviderName = rs_str_c("com.sun.rowset.providers.RIOptimisticProvider");
    *slot = s;
  }
  return s;
}

static RsMeta *rs_meta_of(int64_t o) {
  if (o == 0) jc_throw_null();
  RsMeta **slot = (RsMeta **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) *slot = rs_meta_new(0);
  return *slot;
}

static void rs_row_free_arrays(RsRow *r, int32_t cc) {
  (void)r; (void)cc;
}

static void rs_add_row_cells(RowSetState *s, RsRow *r, int32_t cc, int32_t copyOrig) {
  r->cells = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(cc > 0 ? cc : 1));
  r->orig = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(cc > 0 ? cc : 1));
  r->colUpdated = (uint8_t *)GC_MALLOC((size_t)(cc > 0 ? cc : 1));
  memset(r->cells, 0, sizeof(int64_t) * (size_t)(cc > 0 ? cc : 1));
  memset(r->orig, 0, sizeof(int64_t) * (size_t)(cc > 0 ? cc : 1));
  memset(r->colUpdated, 0, (size_t)(cc > 0 ? cc : 1));
  (void)s; (void)copyOrig;
}

static int32_t rs_append_row(RowSetState *s) {
  int32_t cc = s->meta != NULL ? s->meta->count : 0;
  if (s->count == s->cap) {
    int32_t cap = s->cap > 0 ? s->cap * 2 : 8;
    RsRow *rows = (RsRow *)GC_MALLOC(sizeof(RsRow) * (size_t)cap);
    memset(rows, 0, sizeof(RsRow) * (size_t)cap);
    if (s->rows != NULL && s->count > 0) {
      memcpy(rows, s->rows, sizeof(RsRow) * (size_t)s->count);
    }
    s->rows = rows;
    s->cap = cap;
  }
  int32_t idx = s->count++;
  RsRow *r = &s->rows[idx];
  memset(r, 0, sizeof(*r));
  rs_add_row_cells(s, r, cc, 0);
  return idx;
}

static void rs_insert_row_at(RowSetState *s, int32_t at) {
  int32_t cc = s->meta != NULL ? s->meta->count : 0;
  int32_t pos = at;
  if (pos < 0) pos = 0;
  if (pos > s->count) pos = s->count;
  rs_append_row(s);
  for (int32_t i = s->count - 1; i > pos; i--) s->rows[i] = s->rows[i - 1];
  RsRow *r = &s->rows[pos];
  memset(r, 0, sizeof(*r));
  rs_add_row_cells(s, r, cc, 0);
  if (s->insertCells != NULL) {
    for (int32_t c = 0; c < cc; c++) {
      r->cells[c] = s->insertCells[c];
      r->orig[c] = s->insertCells[c];
      r->colUpdated[c] = s->insertUpdated != NULL ? s->insertUpdated[c] : 0;
    }
  }
  r->inserted = 1;
}

static RsRow *rs_current_row(RowSetState *s) {
  if (s->insertMode && s->insertCells != NULL) return NULL;
  if (s->cursor < 1 || s->cursor > s->count) return NULL;
  return &s->rows[s->cursor - 1];
}

static RsRow *rs_require_row(RowSetState *s) {
  RsRow *r = rs_current_row(s);
  if (r == NULL) rs_throw_sql("Invalid cursor position");
  return r;
}

static void rs_ensure_insert(RowSetState *s) {
  int32_t cc = s->meta != NULL ? s->meta->count : 0;
  if (s->insertCells == NULL) {
    s->insertCells = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)(cc > 0 ? cc : 1));
    s->insertUpdated = (uint8_t *)GC_MALLOC((size_t)(cc > 0 ? cc : 1));
  }
  memset(s->insertCells, 0, sizeof(int64_t) * (size_t)(cc > 0 ? cc : 1));
  memset(s->insertUpdated, 0, (size_t)(cc > 0 ? cc : 1));
}

static void rs_notify(RowSetState *s, int64_t rowsetObj, const char *method) {
  if (s->listenerCount <= 0) return;
  jc_class *ek = jc_class_for_name("javax/sql/RowSetEvent");
  int64_t ev = (int64_t)(intptr_t)jc_alloc(ek);
  *(int64_t *)((char *)(intptr_t)ev + 8) = rowsetObj;
  int64_t args[1] = {ev};
  for (int32_t i = 0; i < s->listenerCount; i++) {
    rs_call_void(s->listeners[i], "javax/sql/RowSetListener", method,
                 "(Ljavax/sql/RowSetEvent;)V", 1, args);
  }
}

/* -------------------------------------------------------------- cursor */

int32_t jc_rowset_next(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->cursor < s->count + 1) s->cursor++;
  rs_notify(s, o, "cursorMoved");
  return s->cursor <= s->count;
}
int32_t jc_rowset_previous(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->cursor > 0) s->cursor--;
  rs_notify(s, o, "cursorMoved");
  return s->cursor >= 1 && s->cursor <= s->count;
}
int32_t jc_rowset_first(int64_t o) {
  RowSetState *s = rs_state(o);
  s->cursor = s->count > 0 ? 1 : 0;
  rs_notify(s, o, "cursorMoved");
  return s->count > 0;
}
int32_t jc_rowset_last(int64_t o) {
  RowSetState *s = rs_state(o);
  s->cursor = s->count > 0 ? s->count : 0;
  rs_notify(s, o, "cursorMoved");
  return s->count > 0;
}
void jc_rowset_beforeFirst(int64_t o) {
  RowSetState *s = rs_state(o);
  s->cursor = 0;
  rs_notify(s, o, "cursorMoved");
}
void jc_rowset_afterLast(int64_t o) {
  RowSetState *s = rs_state(o);
  s->cursor = s->count + 1;
  rs_notify(s, o, "cursorMoved");
}
int32_t jc_rowset_absolute(int64_t o, int32_t row) {
  RowSetState *s = rs_state(o);
  int32_t target = row > 0 ? row : (row < 0 ? s->count + row + 1 : 0);
  if (target < 0) target = 0;
  if (target > s->count + 1) target = s->count + 1;
  s->cursor = target;
  rs_notify(s, o, "cursorMoved");
  return s->cursor >= 1 && s->cursor <= s->count;
}
int32_t jc_rowset_relative(int64_t o, int32_t rows) {
  RowSetState *s = rs_state(o);
  int32_t target = s->cursor + rows;
  if (target < 0) target = 0;
  if (target > s->count + 1) target = s->count + 1;
  s->cursor = target;
  rs_notify(s, o, "cursorMoved");
  return s->cursor >= 1 && s->cursor <= s->count;
}
int32_t jc_rowset_isBeforeFirst(int64_t o) {
  RowSetState *s = rs_state(o);
  return s->count > 0 && s->cursor <= 0;
}
int32_t jc_rowset_isAfterLast(int64_t o) {
  RowSetState *s = rs_state(o);
  return s->count > 0 && s->cursor > s->count;
}
int32_t jc_rowset_isFirst(int64_t o) {
  RowSetState *s = rs_state(o);
  return s->count > 0 && s->cursor == 1;
}
int32_t jc_rowset_isLast(int64_t o) {
  RowSetState *s = rs_state(o);
  return s->count > 0 && s->cursor == s->count;
}
int32_t jc_rowset_getRow(int64_t o) {
  RowSetState *s = rs_state(o);
  return (s->cursor >= 1 && s->cursor <= s->count) ? s->cursor : 0;
}
int32_t jc_rowset_size(int64_t o) {
  return rs_state(o)->count;
}
void jc_rowset_close(int64_t o) {
  RowSetState *s = rs_state(o);
  s->closed = 1;
  s->cursor = 0;
}
int32_t jc_rowset_isClosed(int64_t o) {
  return rs_state(o)->closed;
}

/* --------------------------------------------------------- value access */

static int32_t rs_find_column(RowSetState *s, int64_t nameObj) {
  char *wanted = rs_utf8(nameObj);
  if (wanted == NULL) return -1;
  for (int32_t i = 0; i < s->meta->count; i++) {
    RsCol *c = &s->meta->cols[i];
    char *nm = rs_utf8(c->name);
    char *lb = rs_utf8(c->label);
    if ((nm != NULL && strcasecmp(nm, wanted) == 0) ||
        (lb != NULL && strcasecmp(lb, wanted) == 0)) return i + 1;
  }
  return -1;
}

int32_t jc_rowset_findColumn(int64_t o, int64_t nameObj) {
  RowSetState *s = rs_state(o);
  int32_t idx = rs_find_column(s, nameObj);
  if (idx < 0) rs_throw_sql("Column not found");
  return idx;
}

static int64_t rs_get_cell(RowSetState *s, int32_t col) {
  if (s->insertMode && s->insertCells != NULL) {
    if (col < 1 || col > s->meta->count) rs_throw_sql("Invalid column index");
    s->lastNull = s->insertCells[col - 1] == 0;
    return s->insertCells[col - 1];
  }
  RsRow *r = rs_require_row(s);
  if (col < 1 || col > s->meta->count) rs_throw_sql("Invalid column index");
  s->lastNull = r->cells[col - 1] == 0;
  return r->cells[col - 1];
}

int64_t jc_rowset_getObject(int64_t o, int32_t col) {
  return rs_get_cell(rs_state(o), col);
}
int64_t jc_rowset_getObject_name(int64_t o, int64_t name) {
  RowSetState *s = rs_state(o);
  int32_t idx = rs_find_column(s, name);
  if (idx < 0) rs_throw_sql("Column not found");
  return rs_get_cell(s, idx);
}
int64_t jc_rowset_getString(int64_t o, int32_t col) {
  int64_t v = jc_rowset_getObject(o, col);
  if (v == 0) return 0;
  return jc_obj_toString(v);
}
int64_t jc_rowset_getString_name(int64_t o, int64_t name) {
  int64_t v = jc_rowset_getObject_name(o, name);
  if (v == 0) return 0;
  return jc_obj_toString(v);
}
static int32_t rs_as_int(int64_t v) {
  if (v == 0) return 0;
  if (rs_class_extends(v, "java/lang/Number")) return jc_number_int(v);
  if (rs_class_extends(v, "java/lang/Boolean")) return jc_unbox(v) != 0 ? 1 : 0;
  if (rs_class_is(v, "java/lang/String")) return jc_string_to_int(v);
  return 0;
}
static int64_t rs_as_long(int64_t v) {
  if (v == 0) return 0;
  if (rs_class_extends(v, "java/lang/Number")) return jc_number_long(v);
  if (rs_class_extends(v, "java/lang/Boolean")) return jc_unbox(v) != 0 ? 1 : 0;
  if (rs_class_is(v, "java/lang/String")) return jc_string_to_long(v);
  return 0;
}
static int64_t rs_as_double_bits(int64_t v) {
  if (v == 0) return 0;
  if (rs_class_extends(v, "java/lang/Number")) return jc_number_double(v);
  if (rs_class_is(v, "java/lang/String")) return jc_double_parse(v);
  return 0;
}
static int32_t rs_as_bool(int64_t v) {
  if (v == 0) return 0;
  if (rs_class_extends(v, "java/lang/Boolean")) return jc_unbox(v) != 0;
  if (rs_class_extends(v, "java/lang/Number")) return jc_number_int(v) != 0;
  if (rs_class_is(v, "java/lang/String")) {
    char *str = rs_utf8(v);
    return str != NULL && (strcasecmp(str, "true") == 0 || strcmp(str, "1") == 0);
  }
  return 0;
}
int32_t jc_rowset_getInt(int64_t o, int32_t col) { return rs_as_int(jc_rowset_getObject(o, col)); }
int32_t jc_rowset_getInt_name(int64_t o, int64_t name) { return rs_as_int(jc_rowset_getObject_name(o, name)); }
int64_t jc_rowset_getLong(int64_t o, int32_t col) { return rs_as_long(jc_rowset_getObject(o, col)); }
int64_t jc_rowset_getLong_name(int64_t o, int64_t name) { return rs_as_long(jc_rowset_getObject_name(o, name)); }
int32_t jc_rowset_getShort(int64_t o, int32_t col) { return (int16_t)rs_as_int(jc_rowset_getObject(o, col)); }
int32_t jc_rowset_getShort_name(int64_t o, int64_t name) { return (int16_t)rs_as_int(jc_rowset_getObject_name(o, name)); }
int32_t jc_rowset_getByte(int64_t o, int32_t col) { return (int8_t)rs_as_int(jc_rowset_getObject(o, col)); }
int32_t jc_rowset_getByte_name(int64_t o, int64_t name) { return (int8_t)rs_as_int(jc_rowset_getObject_name(o, name)); }
int32_t jc_rowset_getBoolean(int64_t o, int32_t col) { return rs_as_bool(jc_rowset_getObject(o, col)); }
int32_t jc_rowset_getBoolean_name(int64_t o, int64_t name) { return rs_as_bool(jc_rowset_getObject_name(o, name)); }
int64_t jc_rowset_getDouble(int64_t o, int32_t col) { return rs_as_double_bits(jc_rowset_getObject(o, col)); }
int64_t jc_rowset_getDouble_name(int64_t o, int64_t name) { return rs_as_double_bits(jc_rowset_getObject_name(o, name)); }
int64_t jc_rowset_getFloat(int64_t o, int32_t col) {
  int64_t v = jc_rowset_getObject(o, col);
  if (v == 0) return 0;
  if (rs_class_extends(v, "java/lang/Number")) return jc_number_float(v);
  if (rs_class_is(v, "java/lang/String")) return jc_float_parse(v);
  return 0;
}
int64_t jc_rowset_getFloat_name(int64_t o, int64_t name) {
  int64_t v = jc_rowset_getObject_name(o, name);
  if (v == 0) return 0;
  if (rs_class_extends(v, "java/lang/Number")) return jc_number_float(v);
  if (rs_class_is(v, "java/lang/String")) return jc_float_parse(v);
  return 0;
}
int64_t jc_rowset_getBigDecimal(int64_t o, int32_t col) {
  int64_t v = jc_rowset_getObject(o, col);
  if (v == 0) return 0;
  if (rs_class_is(v, "java/math/BigDecimal")) return v;
  int64_t bd = rs_new_obj("java/math/BigDecimal");
  jc_bigdec_init(bd, jc_obj_toString(v));
  return bd;
}
int64_t jc_rowset_getBigDecimal_name(int64_t o, int64_t name) {
  int64_t v = jc_rowset_getObject_name(o, name);
  if (v == 0) return 0;
  if (rs_class_is(v, "java/math/BigDecimal")) return v;
  int64_t bd = rs_new_obj("java/math/BigDecimal");
  jc_bigdec_init(bd, jc_obj_toString(v));
  return bd;
}
int64_t jc_rowset_getBytes(int64_t o, int32_t col) {
  int64_t v = jc_rowset_getObject(o, col);
  if (v == 0) return 0;
  if (rs_class_is(v, "[B")) return v;
  if (rs_class_is(v, "java/lang/String")) {
    char *s = rs_utf8(v);
    int32_t n = (int32_t)strlen(s);
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
    memcpy(a->data, s, (size_t)n);
    return (int64_t)(intptr_t)a;
  }
  return v;
}
int64_t jc_rowset_getBytes_name(int64_t o, int64_t name) {
  int32_t idx = jc_rowset_findColumn(o, name);
  return jc_rowset_getBytes(o, idx);
}
static int64_t rs_convert_date(int64_t v, const char *cls, const char *parseName) {
  if (v == 0) return 0;
  if (rs_class_is(v, cls)) return v;
  int64_t s = jc_obj_toString(v);
  if (strcmp(cls, "java/sql/Date") == 0) return jc_sqldate_valueOf(s);
  if (strcmp(cls, "java/sql/Time") == 0) return jc_sqltime_valueOf(s);
  return jc_sqlts_valueOf(s);
  (void)parseName;
}
int64_t jc_rowset_getDate(int64_t o, int32_t col) { return rs_convert_date(jc_rowset_getObject(o, col), "java/sql/Date", "date"); }
int64_t jc_rowset_getDate_name(int64_t o, int64_t name) { return rs_convert_date(jc_rowset_getObject_name(o, name), "java/sql/Date", "date"); }
int64_t jc_rowset_getTime(int64_t o, int32_t col) { return rs_convert_date(jc_rowset_getObject(o, col), "java/sql/Time", "time"); }
int64_t jc_rowset_getTime_name(int64_t o, int64_t name) { return rs_convert_date(jc_rowset_getObject_name(o, name), "java/sql/Time", "time"); }
int64_t jc_rowset_getTimestamp(int64_t o, int32_t col) { return rs_convert_date(jc_rowset_getObject(o, col), "java/sql/Timestamp", "timestamp"); }
int64_t jc_rowset_getTimestamp_name(int64_t o, int64_t name) { return rs_convert_date(jc_rowset_getObject_name(o, name), "java/sql/Timestamp", "timestamp"); }
int32_t jc_rowset_wasNull(int64_t o) { return rs_state(o)->lastNull; }

static int64_t rs_meta_obj_for(RsMeta *m) {
  int64_t mo = rs_new_obj("javax/sql/rowset/RowSetMetaDataImpl");
  *(RsMeta **)((char *)(intptr_t)mo + 8) = m;
  return mo;
}
int64_t jc_rowset_getMetaData(int64_t o) {
  RowSetState *s = rs_state(o);
  return rs_meta_obj_for(s->meta);
}

/* -------------------------------------------------------- updates/insert */

static void rs_mark_update(RowSetState *s, int32_t col, int64_t value) {
  int32_t cc = s->meta != NULL ? s->meta->count : 0;
  if (col < 1 || col > cc) rs_throw_sql("Invalid column index");
  if (s->insertMode) {
    if (s->insertCells == NULL) rs_ensure_insert(s);
    s->insertCells[col - 1] = value;
    if (s->insertUpdated != NULL) s->insertUpdated[col - 1] = 1;
    return;
  }
  RsRow *r = rs_require_row(s);
  r->cells[col - 1] = value;
  if (r->colUpdated != NULL) r->colUpdated[col - 1] = 1;
  r->updated = 1;
}

static int32_t rs_col_from_name(RowSetState *s, int64_t name) {
  int32_t idx = rs_find_column(s, name);
  if (idx < 0) rs_throw_sql("Column not found");
  return idx;
}

void jc_rowset_updateNull(int64_t o, int32_t col) { rs_mark_update(rs_state(o), col, 0); }
void jc_rowset_updateNull_name(int64_t o, int64_t name) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), 0);
}
void jc_rowset_updateBoolean(int64_t o, int32_t col, int32_t v) { rs_mark_update(rs_state(o), col, rs_box_bool(v)); }
void jc_rowset_updateBoolean_name(int64_t o, int64_t name, int32_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_bool(v));
}
void jc_rowset_updateByte(int64_t o, int32_t col, int32_t v) { rs_mark_update(rs_state(o), col, rs_box_byte(v)); }
void jc_rowset_updateByte_name(int64_t o, int64_t name, int32_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_byte(v));
}
void jc_rowset_updateShort(int64_t o, int32_t col, int32_t v) { rs_mark_update(rs_state(o), col, rs_box_short(v)); }
void jc_rowset_updateShort_name(int64_t o, int64_t name, int32_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_short(v));
}
void jc_rowset_updateInt(int64_t o, int32_t col, int32_t v) { rs_mark_update(rs_state(o), col, rs_box_int(v)); }
void jc_rowset_updateInt_name(int64_t o, int64_t name, int32_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_int(v));
}
void jc_rowset_updateLong(int64_t o, int32_t col, int64_t v) { rs_mark_update(rs_state(o), col, rs_box_long(v)); }
void jc_rowset_updateLong_name(int64_t o, int64_t name, int64_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_long(v));
}
void jc_rowset_updateFloat(int64_t o, int32_t col, int64_t bits) { rs_mark_update(rs_state(o), col, rs_box_float(bits)); }
void jc_rowset_updateFloat_name(int64_t o, int64_t name, int64_t bits) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_float(bits));
}
void jc_rowset_updateDouble(int64_t o, int32_t col, int64_t bits) { rs_mark_update(rs_state(o), col, rs_box_double(bits)); }
void jc_rowset_updateDouble_name(int64_t o, int64_t name, int64_t bits) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), rs_box_double(bits));
}
void jc_rowset_updateString(int64_t o, int32_t col, int64_t v) { rs_mark_update(rs_state(o), col, v); }
void jc_rowset_updateString_name(int64_t o, int64_t name, int64_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), v);
}
void jc_rowset_updateObject(int64_t o, int32_t col, int64_t v) { rs_mark_update(rs_state(o), col, v); }
void jc_rowset_updateObject_scale(int64_t o, int32_t col, int64_t v, int32_t scale) {
  (void)scale;
  rs_mark_update(rs_state(o), col, v);
}
void jc_rowset_updateObject_name(int64_t o, int64_t name, int64_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), v);
}
void jc_rowset_updateBytes(int64_t o, int32_t col, int64_t v) { rs_mark_update(rs_state(o), col, v); }
void jc_rowset_updateBytes_name(int64_t o, int64_t name, int64_t v) {
  RowSetState *s = rs_state(o);
  rs_mark_update(s, rs_col_from_name(s, name), v);
}
void jc_rowset_updateRow(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->insertMode) rs_throw_sql("Illegal operation on inserted row");
  RsRow *r = rs_require_row(s);
  int32_t changed = 0;
  for (int32_t i = 0; i < s->meta->count; i++) {
    if (r->colUpdated[i]) changed = 1;
  }
  if (changed) r->updated = 1;
  rs_notify(s, o, "rowChanged");
}
void jc_rowset_cancelRowUpdates(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->insertMode) {
    rs_ensure_insert(s);
    return;
  }
  RsRow *r = rs_current_row(s);
  if (r == NULL) return;
  for (int32_t i = 0; i < s->meta->count; i++) {
    r->cells[i] = r->orig[i];
    r->colUpdated[i] = 0;
  }
  r->updated = 0;
}
void jc_rowset_refreshRow(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_current_row(s);
  if (r == NULL) return;
  for (int32_t i = 0; i < s->meta->count; i++) {
    r->cells[i] = r->orig[i];
    r->colUpdated[i] = 0;
  }
  r->updated = 0;
}
void jc_rowset_moveToInsertRow(int64_t o) {
  RowSetState *s = rs_state(o);
  if (!s->insertMode) s->savedCursor = s->cursor;
  s->insertMode = 1;
  rs_ensure_insert(s);
}
void jc_rowset_moveToCurrentRow(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->insertMode) {
    s->insertMode = 0;
    s->cursor = s->savedCursor;
  }
}
void jc_rowset_insertRow(int64_t o) {
  RowSetState *s = rs_state(o);
  if (!s->insertMode) rs_throw_sql("Not in insert row");
  int32_t at = s->cursor;
  if (at < 0) at = 0;
  if (at > s->count) at = s->count;
  rs_insert_row_at(s, at);
  rs_notify(s, o, "rowChanged");
}
void jc_rowset_deleteRow(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->insertMode) rs_throw_sql("Illegal operation on inserted row");
  RsRow *r = rs_require_row(s);
  r->deleted = 1;
  rs_notify(s, o, "rowChanged");
}
int32_t jc_rowset_rowDeleted(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_current_row(s);
  if (r == NULL) rs_throw_sql("Invalid cursor position");
  return r->deleted;
}
int32_t jc_rowset_rowInserted(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_current_row(s);
  if (r == NULL) rs_throw_sql("Invalid cursor position");
  return r->inserted;
}
int32_t jc_rowset_rowUpdated(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_current_row(s);
  if (r == NULL) rs_throw_sql("Invalid cursor position");
  return r->updated;
}
int32_t jc_rowset_columnUpdated(int64_t o, int32_t col) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_require_row(s);
  if (col < 1 || col > s->meta->count) rs_throw_sql("Invalid column index");
  return r->colUpdated[col - 1] != 0;
}
int32_t jc_rowset_columnUpdated_name(int64_t o, int64_t name) {
  RowSetState *s = rs_state(o);
  return jc_rowset_columnUpdated(o, rs_col_from_name(s, name));
}

/* -------------------------------------------------- rowset properties */

int64_t jc_rowset_getCommand(int64_t o) { return rs_state(o)->command; }
void jc_rowset_setCommand(int64_t o, int64_t v) { rs_state(o)->command = v; }
int64_t jc_rowset_getUrl(int64_t o) { return rs_state(o)->url; }
void jc_rowset_setUrl(int64_t o, int64_t v) { rs_state(o)->url = v; }
int64_t jc_rowset_getDataSourceName(int64_t o) { return rs_state(o)->dataSourceName; }
void jc_rowset_setDataSourceName(int64_t o, int64_t v) { rs_state(o)->dataSourceName = v; }
int64_t jc_rowset_getUsername(int64_t o) { return rs_state(o)->username; }
void jc_rowset_setUsername(int64_t o, int64_t v) { rs_state(o)->username = v; }
int64_t jc_rowset_getPassword(int64_t o) { return rs_state(o)->password; }
void jc_rowset_setPassword(int64_t o, int64_t v) { rs_state(o)->password = v; }
int32_t jc_rowset_getTransactionIsolation(int64_t o) { return rs_state(o)->transactionIsolation; }
void jc_rowset_setTransactionIsolation(int64_t o, int32_t v) { rs_state(o)->transactionIsolation = v; }
int32_t jc_rowset_getType(int64_t o) { return rs_state(o)->type; }
void jc_rowset_setType(int64_t o, int32_t v) { rs_state(o)->type = v; }
int32_t jc_rowset_getConcurrency(int64_t o) { return rs_state(o)->concurrency; }
void jc_rowset_setConcurrency(int64_t o, int32_t v) { rs_state(o)->concurrency = v; }
int32_t jc_rowset_isReadOnly(int64_t o) { return rs_state(o)->readOnly; }
void jc_rowset_setReadOnly(int64_t o, int32_t v) { rs_state(o)->readOnly = v; }
int32_t jc_rowset_getEscapeProcessing(int64_t o) { return rs_state(o)->escapeProcessing; }
void jc_rowset_setEscapeProcessing(int64_t o, int32_t v) { rs_state(o)->escapeProcessing = v; }
int32_t jc_rowset_getMaxFieldSize(int64_t o) { return rs_state(o)->maxFieldSize; }
void jc_rowset_setMaxFieldSize(int64_t o, int32_t v) { rs_state(o)->maxFieldSize = v; }
int32_t jc_rowset_getMaxRows(int64_t o) { return rs_state(o)->maxRows; }
void jc_rowset_setMaxRows(int64_t o, int32_t v) { rs_state(o)->maxRows = v; }
int32_t jc_rowset_getQueryTimeout(int64_t o) { return rs_state(o)->queryTimeout; }
void jc_rowset_setQueryTimeout(int64_t o, int32_t v) { rs_state(o)->queryTimeout = v; }
int32_t jc_rowset_getShowDeleted(int64_t o) { return rs_state(o)->showDeleted; }
void jc_rowset_setShowDeleted(int64_t o, int32_t v) { rs_state(o)->showDeleted = v; }
int32_t jc_rowset_getFetchDirection(int64_t o) { return rs_state(o)->fetchDirection; }
void jc_rowset_setFetchDirection(int64_t o, int32_t v) { rs_state(o)->fetchDirection = v; }
int32_t jc_rowset_getFetchSize(int64_t o) { return rs_state(o)->fetchSize; }
void jc_rowset_setFetchSize(int64_t o, int32_t v) { rs_state(o)->fetchSize = v; }
int64_t jc_rowset_getTypeMap(int64_t o) { return rs_state(o)->typeMap; }
void jc_rowset_setTypeMap(int64_t o, int64_t v) { rs_state(o)->typeMap = v; }
int32_t jc_rowset_getPageSize(int64_t o) { return rs_state(o)->pageSize; }
void jc_rowset_setPageSize(int64_t o, int32_t v) { if (v < 0) rs_throw_sql("Invalid page size"); rs_state(o)->pageSize = v; }
int32_t jc_rowset_nextPage(int64_t o) { (void)o; return 0; }
int32_t jc_rowset_previousPage(int64_t o) { (void)o; return 0; }
int32_t jc_rowset_isWritable(int64_t o, int32_t col) {
  RowSetState *s = rs_state(o);
  if (col < 1 || col > s->meta->count) rs_throw_sql("Invalid column index");
  return s->concurrency == 1008;
}
int32_t jc_rowset_isDefinitelyWritable(int64_t o, int32_t col) { (void)o; (void)col; return 0; }
int64_t jc_rowset_getTableName(int64_t o) { return rs_state(o)->tableName; }
void jc_rowset_setTableName(int64_t o, int64_t v) { rs_state(o)->tableName = v; }

int64_t jc_rowset_getKeyColumns(int64_t o) {
  RowSetState *s = rs_state(o);
  jc_class *k = jc_class_for_name("[I");
  jc_array *a = (jc_array *)jc_newarray(k, s->keyCount, 4);
  if (s->keyCount > 0) memcpy(a->data, s->keyColumns, sizeof(int32_t) * (size_t)s->keyCount);
  return (int64_t)(intptr_t)a;
}
void jc_rowset_setKeyColumns(int64_t o, int64_t arrObj) {
  RowSetState *s = rs_state(o);
  if (s->meta == NULL) s->meta = rs_meta_new(0);
  if (arrObj == 0) {
    s->keyColumns = NULL;
    s->keyCount = 0;
    return;
  }
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  int32_t n = a->length;
  int32_t *keys = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) {
    int32_t idx = ((int32_t *)a->data)[i];
    if (idx < 1) rs_throw_sql("Invalid column index");
    keys[i] = idx;
  }
  s->keyColumns = keys;
  s->keyCount = n;
}

void jc_rowset_addListener(int64_t o, int64_t listener) {
  if (listener == 0) return;
  RowSetState *s = rs_state(o);
  for (int32_t i = 0; i < s->listenerCount; i++) if (s->listeners[i] == listener) return;
  if (s->listenerCount == s->listenerCap) {
    int32_t cap = s->listenerCap > 0 ? s->listenerCap * 2 : 4;
    int64_t *arr = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (s->listenerCount > 0) memcpy(arr, s->listeners, sizeof(int64_t) * (size_t)s->listenerCount);
    s->listeners = arr;
    s->listenerCap = cap;
  }
  s->listeners[s->listenerCount++] = listener;
}
void jc_rowset_removeListener(int64_t o, int64_t listener) {
  RowSetState *s = rs_state(o);
  for (int32_t i = 0; i < s->listenerCount; i++) {
    if (s->listeners[i] == listener) {
      for (int32_t j = i + 1; j < s->listenerCount; j++) s->listeners[j - 1] = s->listeners[j];
      s->listenerCount--;
      return;
    }
  }
}

/* ------------------------------------------------------- query params */

static void rs_ensure_param(RowSetState *s, int32_t idx) {
  if (idx < 1) rs_throw_sql("Invalid parameter index");
  if (idx > s->paramCap) {
    int32_t cap = s->paramCap > 0 ? s->paramCap : 8;
    while (cap < idx) cap *= 2;
    int64_t *p = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (s->paramCount > 0) memcpy(p, s->params, sizeof(int64_t) * (size_t)s->paramCount);
    s->params = p;
    s->paramCap = cap;
  }
  if (idx > s->paramCount) {
    for (int32_t i = s->paramCount; i < idx; i++) s->params[i] = 0;
    s->paramCount = idx;
  }
}
void jc_rowset_clearParameters(int64_t o) {
  RowSetState *s = rs_state(o);
  s->paramCount = 0;
}
void jc_rowset_setNull(int64_t o, int32_t idx, int32_t type) { (void)type; rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = 0; }
void jc_rowset_setNull_name(int64_t o, int64_t name, int32_t type) {
  RowSetState *s = rs_state(o);
  int32_t idx = rs_col_from_name(s, name);
  rs_ensure_param(s, idx);
  s->params[idx - 1] = 0;
  (void)type;
}
void jc_rowset_setBoolean(int64_t o, int32_t idx, int32_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_bool(v); }
void jc_rowset_setByte(int64_t o, int32_t idx, int32_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_byte(v); }
void jc_rowset_setShort(int64_t o, int32_t idx, int32_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_short(v); }
void jc_rowset_setInt(int64_t o, int32_t idx, int32_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_int(v); }
void jc_rowset_setLong(int64_t o, int32_t idx, int64_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_long(v); }
void jc_rowset_setFloat(int64_t o, int32_t idx, int64_t bits) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_float(bits); }
void jc_rowset_setDouble(int64_t o, int32_t idx, int64_t bits) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = rs_box_double(bits); }
void jc_rowset_setString(int64_t o, int32_t idx, int64_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = v; }
void jc_rowset_setString_name(int64_t o, int64_t name, int64_t v) {
  RowSetState *s = rs_state(o);
  int32_t idx = rs_col_from_name(s, name);
  rs_ensure_param(s, idx);
  s->params[idx - 1] = v;
}
void jc_rowset_setObject(int64_t o, int32_t idx, int64_t v) { rs_ensure_param(rs_state(o), idx); rs_state(o)->params[idx - 1] = v; }
void jc_rowset_setObject_type(int64_t o, int32_t idx, int64_t v, int32_t type) { (void)type; jc_rowset_setObject(o, idx, v); }

/* ------------------------------------------------------- metadata set */

static void rs_meta_read_external(RsMeta *dst, int64_t srcObj) {
  int64_t noargs[1] = {0};
  int64_t arg1[1] = {0};
  int32_t n = rs_call_int(srcObj, "java/sql/ResultSetMetaData", "getColumnCount", "()I", 0, noargs);
  if (n < 0) n = 0;
  rs_meta_ensure(dst, n);
  for (int32_t i = 1; i <= n; i++) {
    RsCol *c = &dst->cols[i - 1];
    arg1[0] = i;
    c->name = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getColumnName", "(I)Ljava/lang/String;", 1, arg1);
    c->label = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getColumnLabel", "(I)Ljava/lang/String;", 1, arg1);
    c->typeName = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getColumnTypeName", "(I)Ljava/lang/String;", 1, arg1);
    c->tableName = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getTableName", "(I)Ljava/lang/String;", 1, arg1);
    c->schemaName = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getSchemaName", "(I)Ljava/lang/String;", 1, arg1);
    c->catalogName = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getCatalogName", "(I)Ljava/lang/String;", 1, arg1);
    c->className = rs_call_obj(srcObj, "java/sql/ResultSetMetaData", "getColumnClassName", "(I)Ljava/lang/String;", 1, arg1);
    c->type = rs_call_int(srcObj, "java/sql/ResultSetMetaData", "getColumnType", "(I)I", 1, arg1);
    c->displaySize = rs_call_int(srcObj, "java/sql/ResultSetMetaData", "getColumnDisplaySize", "(I)I", 1, arg1);
    c->precision = rs_call_int(srcObj, "java/sql/ResultSetMetaData", "getPrecision", "(I)I", 1, arg1);
    c->scale = rs_call_int(srcObj, "java/sql/ResultSetMetaData", "getScale", "(I)I", 1, arg1);
    c->nullable = rs_call_int(srcObj, "java/sql/ResultSetMetaData", "isNullable", "(I)I", 1, arg1);
    c->autoIncrement = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isAutoIncrement", "(I)Z", 1, arg1);
    c->caseSensitive = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isCaseSensitive", "(I)Z", 1, arg1);
    c->currency = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isCurrency", "(I)Z", 1, arg1);
    c->searchable = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isSearchable", "(I)Z", 1, arg1);
    c->signedFlag = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isSigned", "(I)Z", 1, arg1);
    c->readOnly = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isReadOnly", "(I)Z", 1, arg1);
    c->writable = rs_call_bool(srcObj, "java/sql/ResultSetMetaData", "isWritable", "(I)Z", 1, arg1);
  }
}

void jc_rowset_setMetaData(int64_t o, int64_t metaObj) {
  RowSetState *s = rs_state(o);
  if (metaObj == 0) {
    s->meta = rs_meta_new(0);
    return;
  }
  if (rs_class_is(metaObj, "javax/sql/rowset/RowSetMetaDataImpl")) {
    RsMeta *src = rs_meta_of(metaObj);
    if (src != s->meta) s->meta = rs_meta_clone(src);
  } else {
    RsMeta *fresh = rs_meta_new(0);
    rs_meta_read_external(fresh, metaObj);
    s->meta = fresh;
  }
}

/* ------------------------------------------------------------- populate */

static void rs_populate_rows(RowSetState *s, int64_t rsObj, int32_t startRow) {
  RsMeta *meta = rs_meta_new(0);
  int64_t md = rs_call_obj(rsObj, "java/sql/ResultSet", "getMetaData", "()Ljava/sql/ResultSetMetaData;", 0, NULL);
  if (md != 0) rs_meta_read_external(meta, md);
  s->meta = meta;
  s->rows = NULL;
  s->count = 0;
  s->cap = 0;
  s->cursor = 0;
  int32_t cc = meta->count;
  int64_t noargs[1] = {0};
  int32_t rowNo = 0;
  while (rs_call_bool(rsObj, "java/sql/ResultSet", "next", "()Z", 0, noargs)) {
    rowNo++;
    if (startRow > 0 && rowNo < startRow) continue;
    int32_t idx = rs_append_row(s);
    RsRow *r = &s->rows[idx];
    for (int32_t c = 1; c <= cc; c++) {
      int64_t arg[1] = {c};
      int64_t v = rs_call_obj(rsObj, "java/sql/ResultSet", "getObject", "(I)Ljava/lang/Object;", 1, arg);
      r->cells[c - 1] = v;
      r->orig[c - 1] = v;
    }
  }
}
void jc_rowset_populate(int64_t o, int64_t rsObj) {
  RowSetState *s = rs_state(o);
  if (rsObj == 0) jc_throw_null();
  rs_populate_rows(s, rsObj, 0);
  rs_notify(s, o, "rowSetChanged");
}
void jc_rowset_populate_start(int64_t o, int64_t rsObj, int32_t startRow) {
  RowSetState *s = rs_state(o);
  if (rsObj == 0) jc_throw_null();
  if (startRow < 1) rs_throw_sql("Invalid start row");
  rs_populate_rows(s, rsObj, startRow);
  rs_notify(s, o, "rowSetChanged");
}

/* --------------------------------------------------------------- copies */

static void rs_copy_state(int64_t dstObj, RowSetState *src, int32_t copyRows, int32_t copyConstraints) {
  RowSetState *d = rs_state(dstObj);
  d->meta = rs_meta_clone(src->meta);
  d->command = src->command;
  d->url = src->url;
  d->dataSourceName = src->dataSourceName;
  d->username = src->username;
  d->password = src->password;
  d->tableName = copyConstraints ? src->tableName : 0;
  d->escapeProcessing = src->escapeProcessing;
  d->maxFieldSize = src->maxFieldSize;
  d->maxRows = src->maxRows;
  d->queryTimeout = src->queryTimeout;
  d->transactionIsolation = src->transactionIsolation;
  d->readOnly = src->readOnly;
  d->type = src->type;
  d->concurrency = src->concurrency;
  d->showDeleted = src->showDeleted;
  d->pageSize = src->pageSize;
  d->fetchDirection = src->fetchDirection;
  d->fetchSize = src->fetchSize;
  d->typeMap = src->typeMap;
  d->syncProviderName = src->syncProviderName;
  if (copyConstraints && src->keyCount > 0) {
    d->keyColumns = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)src->keyCount);
    memcpy(d->keyColumns, src->keyColumns, sizeof(int32_t) * (size_t)src->keyCount);
    d->keyCount = src->keyCount;
  }
  if (copyRows) {
    for (int32_t i = 0; i < src->count; i++) {
      int32_t idx = rs_append_row(d);
      RsRow *dr = &d->rows[idx];
      RsRow *sr = &src->rows[i];
      int32_t cc = d->meta->count;
      for (int32_t c = 0; c < cc; c++) {
        dr->cells[c] = sr->cells[c];
        dr->orig[c] = sr->orig[c];
        dr->colUpdated[c] = sr->colUpdated[c];
      }
      dr->deleted = sr->deleted;
      dr->inserted = sr->inserted;
      dr->updated = sr->updated;
    }
    d->cursor = src->cursor;
  }
}
int64_t jc_rowset_createCopy(int64_t o) {
  RowSetState *s = rs_state(o);
  int64_t dst = rs_new_obj("com/sun/rowset/CachedRowSetImpl");
  rs_copy_state(dst, s, 1, 1);
  return dst;
}
int64_t jc_rowset_createCopySchema(int64_t o) {
  RowSetState *s = rs_state(o);
  int64_t dst = rs_new_obj("com/sun/rowset/CachedRowSetImpl");
  rs_copy_state(dst, s, 0, 1);
  return dst;
}
int64_t jc_rowset_createCopyNoConstraints(int64_t o) {
  RowSetState *s = rs_state(o);
  int64_t dst = rs_new_obj("com/sun/rowset/CachedRowSetImpl");
  rs_copy_state(dst, s, 1, 0);
  return dst;
}
int64_t jc_rowset_createShared(int64_t o) { rs_state(o); return o; }

/* --------------------------------------------------------- undo/restore */

void jc_rowset_undoDelete(int64_t o) {
  RowSetState *s = rs_state(o);
  if (!s->showDeleted) return;
  RsRow *r = rs_current_row(s);
  if (r == NULL) rs_throw_sql("Invalid cursor position");
  if (r->deleted) {
    r->deleted = 0;
    rs_notify(s, o, "rowChanged");
  }
}
void jc_rowset_undoInsert(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_current_row(s);
  if (r == NULL || !r->inserted) rs_throw_sql("Illegal operation on non-inserted row");
  int32_t idx = s->cursor - 1;
  for (int32_t i = idx + 1; i < s->count; i++) s->rows[i - 1] = s->rows[i];
  s->count--;
  if (s->cursor > s->count) s->cursor = s->count > 0 ? s->count : 0;
}
void jc_rowset_undoUpdate(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_current_row(s);
  if (r == NULL) rs_throw_sql("Invalid cursor position");
  if (r->inserted) rs_throw_sql("Illegal operation on non-inserted row");
  for (int32_t i = 0; i < s->meta->count; i++) {
    r->cells[i] = r->orig[i];
    r->colUpdated[i] = 0;
  }
  r->updated = 0;
}
void jc_rowset_setOriginalRow(int64_t o) {
  RowSetState *s = rs_state(o);
  RsRow *r = rs_require_row(s);
  for (int32_t i = 0; i < s->meta->count; i++) r->orig[i] = r->cells[i];
}
void jc_rowset_restoreOriginal(int64_t o) {
  RowSetState *s = rs_state(o);
  int32_t w = 0;
  for (int32_t i = 0; i < s->count; i++) {
    RsRow *r = &s->rows[i];
    if (r->inserted) continue;
    for (int32_t c = 0; c < s->meta->count; c++) {
      r->cells[c] = r->orig[c];
      r->colUpdated[c] = 0;
    }
    r->deleted = 0;
    r->updated = 0;
    if (w != i) s->rows[w] = *r;
    w++;
  }
  s->count = w;
  if (s->cursor > s->count) s->cursor = s->count > 0 ? s->count : 0;
  rs_notify(s, o, "rowSetChanged");
}

void jc_rowset_acceptChanges(int64_t o) {
  RowSetState *s = rs_state(o);
  int32_t w = 0;
  for (int32_t i = 0; i < s->count; i++) {
    RsRow *r = &s->rows[i];
    if (r->deleted) continue;
    for (int32_t c = 0; c < s->meta->count; c++) {
      r->orig[c] = r->cells[c];
      r->colUpdated[c] = 0;
    }
    r->deleted = 0;
    r->inserted = 0;
    r->updated = 0;
    if (w != i) s->rows[w] = *r;
    w++;
  }
  s->count = w;
  if (s->cursor > s->count) s->cursor = s->count > 0 ? s->count : 0;
  rs_notify(s, o, "rowSetChanged");
}
void jc_rowset_acceptChanges_conn(int64_t o, int64_t conn) { (void)conn; jc_rowset_acceptChanges(o); }
void jc_rowset_commit(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->connection != 0) rs_call_void(s->connection, "java/sql/Connection", "commit", "()V", 0, NULL);
}
void jc_rowset_rollback(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->connection != 0) rs_call_void(s->connection, "java/sql/Connection", "rollback", "()V", 0, NULL);
}
void jc_rowset_rollback_sp(int64_t o, int64_t sp) {
  RowSetState *s = rs_state(o);
  if (s->connection != 0) {
    int64_t args[1] = {sp};
    rs_call_void(s->connection, "java/sql/Connection", "rollback", "(Ljava/sql/Savepoint;)V", 1, args);
  }
}
void jc_rowset_rowSetPopulated(int64_t o, int64_t ev, int32_t num) { (void)o; (void)ev; (void)num; }

/* ---------------------------------------------------------- collections */

int64_t jc_rowset_toCollection(int64_t o) {
  RowSetState *s = rs_state(o);
  int64_t list = rs_new_obj("java/util/ArrayList");
  jc_list_init(list);
  for (int32_t i = 0; i < s->count; i++) {
    RsRow *r = &s->rows[i];
    jc_array *arr = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/Object;"), s->meta->count, 8);
    for (int32_t c = 0; c < s->meta->count; c++) ((int64_t *)arr->data)[c] = r->cells[c];
    jc_list_add(list, (int64_t)(intptr_t)arr);
  }
  return list;
}
int64_t jc_rowset_toCollection_col(int64_t o, int32_t col) {
  RowSetState *s = rs_state(o);
  if (col < 1 || col > s->meta->count) rs_throw_sql("Invalid column index");
  int64_t list = rs_new_obj("java/util/ArrayList");
  jc_list_init(list);
  for (int32_t i = 0; i < s->count; i++) jc_list_add(list, s->rows[i].cells[col - 1]);
  return list;
}
int64_t jc_rowset_toCollection_name(int64_t o, int64_t name) {
  RowSetState *s = rs_state(o);
  return jc_rowset_toCollection_col(o, rs_col_from_name(s, name));
}
int64_t jc_rowset_emptyCollection(int64_t o) {
  (void)o;
  int64_t list = rs_new_obj("java/util/ArrayList");
  jc_list_init(list);
  return list;
}

/* ------------------------------------------------------------- warnings */

int64_t jc_rowset_getWarnings(int64_t o) { return rs_state(o)->warnings; }
void jc_rowset_clearWarnings(int64_t o) { rs_state(o)->warnings = 0; }
int64_t jc_rowset_void_obj(int64_t o) { (void)o; return 0; }
int32_t jc_rowset_true(int64_t o) { (void)o; return 1; }

/* -------------------------------------------------------- join/filter */

int64_t jc_rowset_getFilter(int64_t o) { return rs_state(o)->filter; }
void jc_rowset_setFilter(int64_t o, int64_t f) { rs_state(o)->filter = f; }
int32_t jc_rowset_getJoinType(int64_t o) { return rs_state(o)->joinType; }
void jc_rowset_setJoinType(int64_t o, int32_t v) { rs_state(o)->joinType = v; }
int64_t jc_rowset_getWhereClause(int64_t o) { (void)o; return rs_str_c(""); }
void jc_rowset_join_add(int64_t o, int64_t rs, int32_t type) { (void)o; (void)rs; (void)type; }
void jc_rowset_join_add_name(int64_t o, int64_t rs, int64_t name) { (void)o; (void)rs; (void)name; }
void jc_rowset_join_add_joinable(int64_t o, int64_t j) { (void)o; (void)j; }
void jc_rowset_join_add_many(int64_t o, int64_t rs, int64_t keys) { (void)o; (void)rs; (void)keys; }
void jc_rowset_join_add_many_names(int64_t o, int64_t rs, int64_t keys) { (void)o; (void)rs; (void)keys; }
int64_t jc_rowset_getMatchColumnIndexes(int64_t o) { return jc_rowset_getKeyColumns(o); }
int64_t jc_rowset_getMatchColumnNames(int64_t o) {
  RowSetState *s = rs_state(o);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/String;"), s->keyCount, 8);
  for (int32_t i = 0; i < s->keyCount; i++) {
    int32_t idx = s->keyColumns[i];
    ((int64_t *)a->data)[i] = (idx >= 1 && idx <= s->meta->count) ? s->meta->cols[idx - 1].name : 0;
  }
  return (int64_t)(intptr_t)a;
}
void jc_rowset_setMatchColumn(int64_t o, int32_t col) {
  RowSetState *s = rs_state(o);
  int32_t *keys = (int32_t *)GC_MALLOC(sizeof(int32_t));
  keys[0] = col;
  s->keyColumns = keys;
  s->keyCount = 1;
}
void jc_rowset_setMatchColumn_name(int64_t o, int64_t name) {
  RowSetState *s = rs_state(o);
  int32_t col = rs_col_from_name(s, name);
  jc_rowset_setMatchColumn(o, col);
}
void jc_rowset_setMatchColumn_arr(int64_t o, int64_t arrObj) { jc_rowset_setKeyColumns(o, arrObj); }
void jc_rowset_setMatchColumn_names(int64_t o, int64_t arrObj) {
  RowSetState *s = rs_state(o);
  if (arrObj == 0) { s->keyColumns = NULL; s->keyCount = 0; return; }
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  int32_t n = a->length;
  int32_t *keys = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) {
    int64_t nm = ((int64_t *)a->data)[i];
    keys[i] = rs_col_from_name(s, nm);
  }
  s->keyColumns = keys;
  s->keyCount = n;
}
void jc_rowset_unsetMatchColumn(int64_t o, int32_t col) {
  RowSetState *s = rs_state(o);
  int32_t w = 0;
  for (int32_t i = 0; i < s->keyCount; i++) {
    if (s->keyColumns[i] == col) continue;
    if (s->keyColumns) s->keyColumns[w++] = s->keyColumns[i];
  }
  s->keyCount = w;
}
void jc_rowset_unsetMatchColumn_name(int64_t o, int64_t name) {
  RowSetState *s = rs_state(o);
  jc_rowset_unsetMatchColumn(o, rs_col_from_name(s, name));
}
void jc_rowset_unsetMatchColumn_arr(int64_t o, int64_t arrObj) {
  if (arrObj == 0) return;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  for (int32_t i = 0; i < a->length; i++) jc_rowset_unsetMatchColumn(o, ((int32_t *)a->data)[i]);
}
void jc_rowset_unsetMatchColumn_names(int64_t o, int64_t arrObj) {
  if (arrObj == 0) return;
  jc_array *a = (jc_array *)(intptr_t)arrObj;
  for (int32_t i = 0; i < a->length; i++) jc_rowset_unsetMatchColumn_name(o, ((int64_t *)a->data)[i]);
}

/* ----------------------------------------------------- execute/factories */

static int64_t rs_prepare_statement(int64_t conn, RowSetState *s) {
  if (conn == 0) rs_throw_sql("Connection is null");
  int64_t stmt = 0;
  int ok = 0;
  if (s->command != 0) {
    int64_t args[1] = {s->command};
    stmt = rs_call(conn, "java/sql/Connection", "prepareStatement",
                   "(Ljava/lang/String;)Ljava/sql/PreparedStatement;", 1, args, &ok);
    if (!ok || stmt == 0) {
      stmt = rs_call(conn, "java/sql/Connection", "createStatement",
                     "()Ljava/sql/Statement;", 0, NULL, &ok);
    }
  } else {
    stmt = rs_call(conn, "java/sql/Connection", "createStatement",
                   "()Ljava/sql/Statement;", 0, NULL, &ok);
  }
  if (stmt == 0) rs_throw_sql("Unable to create statement");
  for (int32_t i = 1; i <= s->paramCount; i++) {
    int64_t args[2] = {i, s->params[i - 1]};
    int setOk = 0;
    (void)rs_call(stmt, "java/sql/PreparedStatement", "setObject",
                  "(ILjava/lang/Object;)V", 2, args, &setOk);
  }
  return stmt;
}

static int64_t rs_execute_query(int64_t conn, RowSetState *s) {
  int64_t stmt = rs_prepare_statement(conn, s);
  int64_t rsObj = 0;
  int ok = 0;
  if (s->command != 0 && s->paramCount > 0) {
    rsObj = rs_call(stmt, "java/sql/PreparedStatement", "executeQuery",
                    "()Ljava/sql/ResultSet;", 0, NULL, &ok);
  } else if (s->command != 0) {
    rsObj = rs_call(stmt, "java/sql/PreparedStatement", "executeQuery",
                    "()Ljava/sql/ResultSet;", 0, NULL, &ok);
    if (!ok || rsObj == 0) {
      int64_t args[1] = {s->command};
      rsObj = rs_call(stmt, "java/sql/Statement", "executeQuery",
                      "(Ljava/lang/String;)Ljava/sql/ResultSet;", 1, args, &ok);
    }
  } else {
    rsObj = rs_call(stmt, "java/sql/Statement", "executeQuery",
                    "()Ljava/sql/ResultSet;", 0, NULL, &ok);
  }
  if (rsObj == 0) rs_throw_sql("Query did not return a ResultSet");
  s->connection = conn;
  s->statement = stmt;
  s->resultSet = rsObj;
  return rsObj;
}

void jc_rowset_execute_conn(int64_t o, int64_t conn) {
  RowSetState *s = rs_state(o);
  if (conn == 0) rs_throw_sql("Connection is null");
  int64_t rsObj = rs_execute_query(conn, s);
  rs_populate_rows(s, rsObj, 0);
  rs_notify(s, o, "rowSetChanged");
}

void jc_rowset_execute(int64_t o) {
  RowSetState *s = rs_state(o);
  int64_t conn = s->connection;
  if (conn == 0) {
    if (s->url == 0) rs_throw_sql("URL is null");
    if (s->username != 0 || s->password != 0) {
      conn = jc_drivermanager_getConnection_userpass(
          s->url, s->username != 0 ? s->username : rs_str_c(""),
          s->password != 0 ? s->password : rs_str_c(""));
    } else {
      conn = jc_drivermanager_getConnection(s->url);
    }
  }
  jc_rowset_execute_conn(o, conn);
}

int64_t jc_rowset_getStatement(int64_t o) { return rs_state(o)->statement; }
int32_t jc_rowset_getAutoCommit(int64_t o) {
  RowSetState *s = rs_state(o);
  if (s->connection != 0) {
    int ok = 0;
    int32_t v = (int32_t)rs_call(s->connection, "java/sql/Connection", "getAutoCommit", "()Z", 0, NULL, &ok);
    if (ok) {
      s->autoCommit = v;
      return v;
    }
  }
  return s->autoCommit;
}
void jc_rowset_setAutoCommit(int64_t o, int32_t v) {
  RowSetState *s = rs_state(o);
  if (s->connection != 0) {
    int64_t args[1] = {v};
    rs_call_void(s->connection, "java/sql/Connection", "setAutoCommit", "(Z)V", 1, args);
  }
  s->autoCommit = v;
}

void jc_rowset_init_obj(int64_t o) {
  if (o == 0) jc_throw_null();
  const char *name = "";
  jc_class *k = jc_class_of(o);
  if (k != NULL && k->name != NULL) name = k->name;
  if (strcmp(name, "javax/sql/rowset/RowSetMetaDataImpl") == 0) {
    *(RsMeta **)((char *)(intptr_t)o + 8) = rs_meta_new(0);
  } else if (strcmp(name, "com/sun/rowset/RowSetFactoryImpl") == 0 ||
             strcmp(name, "com/sun/rowset/providers/RIOptimisticProvider") == 0) {
    *(void **)((char *)(intptr_t)o + 8) = NULL;
  } else {
    rs_state(o);
  }
}

int64_t jc_rowset_provider_newFactory(void) {
  return rs_new_obj("com/sun/rowset/RowSetFactoryImpl");
}
int64_t jc_rowset_provider_newFactory_loader(int64_t loader) {
  (void)loader;
  return jc_rowset_provider_newFactory();
}
int64_t jc_rowset_provider_newFactory_named(int64_t name, int64_t loader) {
  (void)loader;
  if (name != 0) {
    char *n = rs_utf8(name);
    if (n != NULL && n[0] != '\0' &&
        strcmp(n, "com.sun.rowset.RowSetFactoryImpl") != 0 &&
        strcmp(n, "com/sun/rowset/RowSetFactoryImpl") != 0) {
      rs_throw_sql("Unable to locate RowSetFactory implementation");
    }
  }
  return jc_rowset_provider_newFactory();
}
static int64_t rs_factory_new(const char *cls) {
  int64_t o = rs_new_obj(cls);
  rs_state(o);
  return o;
}
int64_t jc_rowset_factory_cached(void) { return rs_factory_new("com/sun/rowset/CachedRowSetImpl"); }
int64_t jc_rowset_factory_web(void) { return rs_factory_new("com/sun/rowset/WebRowSetImpl"); }
int64_t jc_rowset_factory_jdbc(void) {
  int64_t o = rs_factory_new("com/sun/rowset/JdbcRowSetImpl");
  rs_state(o)->jdbcClass = 1;
  return o;
}
int64_t jc_rowset_factory_filtered(void) { return rs_factory_new("com/sun/rowset/FilteredRowSetImpl"); }
int64_t jc_rowset_factory_join(void) { return rs_factory_new("com/sun/rowset/JoinRowSetImpl"); }

/* ------------------------------------------------------------ metadata */

int32_t jc_rowsetmeta_getColumnCount(int64_t o) { return rs_meta_of(o)->count; }
void jc_rowsetmeta_setColumnCount(int64_t o, int32_t n) {
  if (n < 0) rs_throw_sql("Invalid column count");
  RsMeta *m = rs_meta_of(o);
  rs_meta_ensure(m, n);
  m->count = n;
}
int64_t jc_rowsetmeta_getColumnName(int64_t o, int32_t col) {
  RsCol *c = rs_meta_col(rs_meta_of(o), col);
  return rs_meta_str(c->name);
}
void jc_rowsetmeta_setColumnName(int64_t o, int32_t col, int64_t v) {
  rs_meta_col(rs_meta_of(o), col)->name = v;
}
int64_t jc_rowsetmeta_getColumnLabel(int64_t o, int32_t col) {
  RsCol *c = rs_meta_col(rs_meta_of(o), col);
  return rs_meta_str(c->label != 0 ? c->label : c->name);
}
void jc_rowsetmeta_setColumnLabel(int64_t o, int32_t col, int64_t v) {
  rs_meta_col(rs_meta_of(o), col)->label = v;
}
int64_t jc_rowsetmeta_getColumnTypeName(int64_t o, int32_t col) {
  RsCol *c = rs_meta_col(rs_meta_of(o), col);
  return rs_meta_str(c->typeName);
}
void jc_rowsetmeta_setColumnTypeName(int64_t o, int32_t col, int64_t v) {
  rs_meta_col(rs_meta_of(o), col)->typeName = v;
}
int32_t jc_rowsetmeta_getColumnType(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->type;
}
void jc_rowsetmeta_setColumnType(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->type = v;
}
int32_t jc_rowsetmeta_getColumnDisplaySize(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->displaySize;
}
void jc_rowsetmeta_setColumnDisplaySize(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->displaySize = v;
}
int32_t jc_rowsetmeta_getPrecision(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->precision;
}
void jc_rowsetmeta_setPrecision(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->precision = v;
}
int32_t jc_rowsetmeta_getScale(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->scale;
}
void jc_rowsetmeta_setScale(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->scale = v;
}
int32_t jc_rowsetmeta_isNullable(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->nullable;
}
void jc_rowsetmeta_setNullable(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->nullable = v;
}
int64_t jc_rowsetmeta_getCatalogName(int64_t o, int32_t col) {
  return rs_meta_str(rs_meta_col(rs_meta_of(o), col)->catalogName);
}
void jc_rowsetmeta_setCatalogName(int64_t o, int32_t col, int64_t v) {
  rs_meta_col(rs_meta_of(o), col)->catalogName = v;
}
int64_t jc_rowsetmeta_getSchemaName(int64_t o, int32_t col) {
  return rs_meta_str(rs_meta_col(rs_meta_of(o), col)->schemaName);
}
void jc_rowsetmeta_setSchemaName(int64_t o, int32_t col, int64_t v) {
  rs_meta_col(rs_meta_of(o), col)->schemaName = v;
}
int64_t jc_rowsetmeta_getTableName(int64_t o, int32_t col) {
  return rs_meta_str(rs_meta_col(rs_meta_of(o), col)->tableName);
}
void jc_rowsetmeta_setTableName(int64_t o, int32_t col, int64_t v) {
  rs_meta_col(rs_meta_of(o), col)->tableName = v;
}
int64_t jc_rowsetmeta_getColumnClassName(int64_t o, int32_t col) {
  RsCol *c = rs_meta_col(rs_meta_of(o), col);
  if (c->className != 0) return c->className;
  return rs_str_c(rs_column_class_name(c->type));
}
int32_t jc_rowsetmeta_isAutoIncrement(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->autoIncrement;
}
void jc_rowsetmeta_setAutoIncrement(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->autoIncrement = v != 0;
}
int32_t jc_rowsetmeta_isCaseSensitive(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->caseSensitive;
}
void jc_rowsetmeta_setCaseSensitive(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->caseSensitive = v != 0;
}
int32_t jc_rowsetmeta_isCurrency(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->currency;
}
void jc_rowsetmeta_setCurrency(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->currency = v != 0;
}
int32_t jc_rowsetmeta_isSearchable(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->searchable;
}
void jc_rowsetmeta_setSearchable(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->searchable = v != 0;
}
int32_t jc_rowsetmeta_isSigned(int64_t o, int32_t col) {
  return rs_meta_col(rs_meta_of(o), col)->signedFlag;
}
void jc_rowsetmeta_setSigned(int64_t o, int32_t col, int32_t v) {
  rs_meta_col(rs_meta_of(o), col)->signedFlag = v != 0;
}
int32_t jc_rowsetmeta_isReadOnly(int64_t o, int32_t col) {
  RsCol *c = rs_meta_col(rs_meta_of(o), col);
  (void)c;
  return 0;
}
int32_t jc_rowsetmeta_isWritable(int64_t o, int32_t col) {
  rs_meta_col(rs_meta_of(o), col);
  return 1;
}
int32_t jc_rowsetmeta_isDefinitelyWritable(int64_t o, int32_t col) {
  rs_meta_col(rs_meta_of(o), col);
  return 0;
}

/* ----------------------------------------------------------- sync provider */

int64_t jc_rowset_sync_getProviderID(int64_t o) { (void)o; return rs_str_c("com.sun.rowset.providers.RIOptimisticProvider"); }
int64_t jc_rowset_sync_getVendor(int64_t o) { (void)o; return rs_str_c("Oracle Corporation"); }
int64_t jc_rowset_sync_getVersion(int64_t o) { (void)o; return rs_str_c("1.0"); }
int32_t jc_rowset_sync_getProviderGrade(int64_t o) { (void)o; return 2; }
int32_t jc_rowset_sync_getDataSourceLock(int64_t o) { (void)o; return 1; }
void jc_rowset_sync_setDataSourceLock(int64_t o, int32_t v) { (void)o; (void)v; }
int32_t jc_rowset_sync_supportsUpdatableView(int64_t o) { (void)o; return 0; }
int64_t jc_rowset_getSyncProvider(int64_t o) {
  (void)o;
  return rs_new_obj("com/sun/rowset/providers/RIOptimisticProvider");
}

/* --------------------------------------------------------------- XML */

typedef struct RsBuf {
  char *p;
  size_t len;
  size_t cap;
} RsBuf;

static void rs_buf_init(RsBuf *b) {
  b->cap = 512;
  b->len = 0;
  b->p = (char *)malloc(b->cap);
  b->p[0] = '\0';
}
static void rs_buf_addn(RsBuf *b, const char *s, size_t n) {
  if (b->len + n + 1 > b->cap) {
    size_t cap = b->cap > 0 ? b->cap : 512;
    while (cap < b->len + n + 1) cap *= 2;
    char *np = (char *)realloc(b->p, cap);
    if (!np) return;
    b->p = np;
    b->cap = cap;
  }
  if (n > 0) memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = '\0';
}
static void rs_buf_add(RsBuf *b, const char *s) { rs_buf_addn(b, s, strlen(s)); }
static void rs_buf_int(RsBuf *b, int32_t v) {
  char tmp[32];
  snprintf(tmp, sizeof tmp, "%d", v);
  rs_buf_add(b, tmp);
}
static void rs_buf_xml_escaped(RsBuf *b, const char *s) {
  if (s == NULL) return;
  for (const char *p = s; *p; p++) {
    switch (*p) {
      case '&': rs_buf_add(b, "&amp;"); break;
      case '<': rs_buf_add(b, "&lt;"); break;
      case '>': rs_buf_add(b, "&gt;"); break;
      case '"': rs_buf_add(b, "&quot;"); break;
      case '\'': rs_buf_add(b, "&apos;"); break;
      default: rs_buf_addn(b, p, 1); break;
    }
  }
}
static void rs_buf_value(RsBuf *b, int64_t v) {
  if (v == 0) {
    rs_buf_add(b, "<null/>");
    return;
  }
  int64_t s = jc_obj_toString(v);
  char *u = rs_utf8(s);
  rs_buf_add(b, "<columnValue>");
  rs_buf_xml_escaped(b, u);
  rs_buf_add(b, "</columnValue>");
}
static void rs_buf_tag_str(RsBuf *b, const char *tag, int64_t str) {
  rs_buf_add(b, "<"); rs_buf_add(b, tag); rs_buf_add(b, ">");
  if (str != 0) {
    char *u = rs_utf8(str);
    rs_buf_xml_escaped(b, u);
  }
  rs_buf_add(b, "</"); rs_buf_add(b, tag); rs_buf_add(b, ">");
}
static void rs_buf_tag_int(RsBuf *b, const char *tag, int32_t v) {
  rs_buf_add(b, "<"); rs_buf_add(b, tag); rs_buf_add(b, ">");
  rs_buf_int(b, v);
  rs_buf_add(b, "</"); rs_buf_add(b, tag); rs_buf_add(b, ">");
}
static void rs_buf_tag_bool(RsBuf *b, const char *tag, int32_t v) {
  rs_buf_tag_str(b, tag, rs_str_c(v ? "true" : "false"));
}

static void rs_write_xml(RowSetState *s, RsBuf *b) {
  rs_buf_add(b, "<?xml version=\"1.0\"?>\n<webRowSet xmlns=\"http://java.sun.com/xml/ns/jdbc\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"\nxsi:schemaLocation=\"http://java.sun.com/xml/ns/jdbc http://java.sun.com/xml/ns/jdbc/webrowset.xsd\">\n  <properties>\n");
  if (s->command != 0) rs_buf_tag_str(b, "command", s->command); else rs_buf_add(b, "  <command/>\n");
  rs_buf_tag_int(b, "concurrency", s->concurrency);
  if (s->dataSourceName != 0) rs_buf_tag_str(b, "datasource", s->dataSourceName); else rs_buf_add(b, "  <datasource/>\n");
  rs_buf_tag_bool(b, "escape-processing", s->escapeProcessing);
  rs_buf_tag_int(b, "fetch-direction", s->fetchDirection);
  rs_buf_tag_int(b, "fetch-size", s->fetchSize);
  rs_buf_tag_int(b, "isolation-level", s->transactionIsolation);
  rs_buf_add(b, "    <key-columns>\n");
  for (int32_t i = 0; i < s->keyCount; i++) {
    rs_buf_add(b, "      <key-column>");
    rs_buf_int(b, s->keyColumns[i]);
    rs_buf_add(b, "</key-column>\n");
  }
  rs_buf_add(b, "    </key-columns>\n    <map>\n    </map>\n");
  rs_buf_tag_int(b, "max-field-size", s->maxFieldSize);
  rs_buf_tag_int(b, "max-rows", s->maxRows);
  rs_buf_tag_int(b, "query-timeout", s->queryTimeout);
  rs_buf_tag_bool(b, "read-only", s->readOnly);
  const char *rowsetType = s->type == 1003 ? "ResultSet.TYPE_FORWARD_ONLY" :
      (s->type == 1005 ? "ResultSet.TYPE_SCROLL_SENSITIVE" : "ResultSet.TYPE_SCROLL_INSENSITIVE");
  rs_buf_tag_str(b, "rowset-type", rs_str_c(rowsetType));
  rs_buf_tag_bool(b, "show-deleted", s->showDeleted);
  if (s->tableName != 0) rs_buf_tag_str(b, "table-name", s->tableName); else rs_buf_add(b, "  <table-name/>\n");
  if (s->url != 0) rs_buf_tag_str(b, "url", s->url); else rs_buf_add(b, "  <url/>\n");
  rs_buf_add(b, "    <sync-provider>\n      <sync-provider-name>com.sun.rowset.providers.RIOptimisticProvider</sync-provider-name>\n      <sync-provider-vendor>Oracle Corporation</sync-provider-vendor>\n      <sync-provider-version>1.0</sync-provider-version>\n      <sync-provider-grade>2</sync-provider-grade>\n      <data-source-lock>1</data-source-lock>\n    </sync-provider>\n  </properties>\n  <metadata>\n");
  rs_buf_tag_int(b, "column-count", s->meta != NULL ? s->meta->count : 0);
  int32_t cc = s->meta != NULL ? s->meta->count : 0;
  for (int32_t i = 0; i < cc; i++) {
    RsCol *c = &s->meta->cols[i];
    rs_buf_add(b, "    <column-definition>\n");
    rs_buf_tag_int(b, "column-index", i + 1);
    rs_buf_tag_bool(b, "auto-increment", c->autoIncrement);
    rs_buf_tag_bool(b, "case-sensitive", c->caseSensitive);
    rs_buf_tag_bool(b, "currency", c->currency);
    rs_buf_tag_int(b, "nullable", c->nullable);
    rs_buf_tag_bool(b, "signed", c->signedFlag);
    rs_buf_tag_bool(b, "searchable", c->searchable);
    rs_buf_tag_int(b, "column-display-size", c->displaySize);
    rs_buf_tag_str(b, "column-label", rs_meta_str(c->label != 0 ? c->label : c->name));
    rs_buf_tag_str(b, "column-name", rs_meta_str(c->name));
    rs_buf_tag_str(b, "schema-name", rs_meta_str(c->schemaName));
    rs_buf_tag_int(b, "column-precision", c->precision);
    rs_buf_tag_int(b, "column-scale", c->scale);
    rs_buf_tag_str(b, "table-name", rs_meta_str(c->tableName));
    rs_buf_tag_str(b, "catalog-name", rs_meta_str(c->catalogName));
    rs_buf_tag_int(b, "column-type", c->type);
    rs_buf_tag_str(b, "column-type-name", rs_meta_str(c->typeName));
    rs_buf_add(b, "    </column-definition>\n");
  }
  rs_buf_add(b, "  </metadata>\n  <data>\n");
  for (int32_t r = 0; r < s->count; r++) {
    RsRow *row = &s->rows[r];
    if (row->deleted) continue;
    rs_buf_add(b, "    <currentRow>\n");
    for (int32_t c = 0; c < cc; c++) {
      rs_buf_add(b, "      ");
      rs_buf_value(b, row->cells[c]);
      rs_buf_add(b, "\n");
    }
    rs_buf_add(b, "    </currentRow>\n");
  }
  rs_buf_add(b, "  </data>\n</webRowSet>\n");
}

static void rs_write_xml_out(int64_t o, int64_t out, int32_t isWriter) {
  RowSetState *s = rs_state(o);
  RsBuf b;
  rs_buf_init(&b);
  rs_write_xml(s, &b);
  if (isWriter || rs_class_extends(out, "java/io/Writer")) {
    jc_writer_write_str(out, rs_str_c(b.p));
  } else {
    jc_stream_write_bytes(out, b.p, (int32_t)b.len);
  }
  free(b.p);
}
void jc_rowset_writeXml_writer(int64_t o, int64_t w) { rs_write_xml_out(o, w, 1); }
void jc_rowset_writeXml_stream(int64_t o, int64_t out) { rs_write_xml_out(o, out, 0); }
static void rs_write_xml_rs_out(int64_t o, int64_t rsObj, int64_t out, int32_t isWriter) {
  if (rsObj == 0) jc_throw_null();
  int64_t tmp = rs_factory_new("com/sun/rowset/CachedRowSetImpl");
  rs_populate_rows(rs_state(tmp), rsObj, 0);
  rs_write_xml_out(tmp, out, isWriter);
  (void)o;
}
void jc_rowset_writeXml_rs_writer(int64_t o, int64_t rsObj, int64_t w) { rs_write_xml_rs_out(o, rsObj, w, 1); }
void jc_rowset_writeXml_rs_stream(int64_t o, int64_t rsObj, int64_t out) { rs_write_xml_rs_out(o, rsObj, out, 0); }

/* Lightweight WebRowSet XML reader. */
static int32_t rs_find_sub(const char *hay, size_t hlen, const char *needle, size_t start) {
  size_t nlen = strlen(needle);
  if (nlen == 0 || start >= hlen) return -1;
  for (size_t i = start; i + nlen <= hlen; i++) {
    if (memcmp(hay + i, needle, nlen) == 0) return (int32_t)i;
  }
  return -1;
}

static void rs_xml_unescape(const char *src, size_t n, RsBuf *out) {
  for (size_t i = 0; i < n; i++) {
    if (src[i] == '&') {
      if (i + 4 <= n && memcmp(src + i, "&amp;", 5) == 0) { rs_buf_add(out, "&"); i += 4; continue; }
      if (i + 3 <= n && memcmp(src + i, "&lt;", 4) == 0) { rs_buf_add(out, "<"); i += 3; continue; }
      if (i + 3 <= n && memcmp(src + i, "&gt;", 4) == 0) { rs_buf_add(out, ">"); i += 3; continue; }
      if (i + 5 <= n && memcmp(src + i, "&quot;", 6) == 0) { rs_buf_add(out, "\""); i += 5; continue; }
      if (i + 5 <= n && memcmp(src + i, "&apos;", 6) == 0) { rs_buf_add(out, "'"); i += 5; continue; }
      if (i + 1 < n && src[i + 1] == '#') {
        size_t j = i + 2;
        int base = 10;
        if (j < n && (src[j] == 'x' || src[j] == 'X')) { base = 16; j++; }
        unsigned long cp = 0;
        while (j < n && src[j] != ';') {
          int d = -1;
          if (src[j] >= '0' && src[j] <= '9') d = src[j] - '0';
          else if (base == 16 && src[j] >= 'a' && src[j] <= 'f') d = src[j] - 'a' + 10;
          else if (base == 16 && src[j] >= 'A' && src[j] <= 'F') d = src[j] - 'A' + 10;
          if (d < 0) break;
          cp = cp * (unsigned long)base + (unsigned long)d;
          j++;
        }
        if (j < n && src[j] == ';' && cp > 0 && cp < 0x110000) {
          char enc[4];
          int en = 0;
          if (cp < 0x80) enc[en++] = (char)cp;
          else if (cp < 0x800) { enc[en++] = (char)(0xC0 | (cp >> 6)); enc[en++] = (char)(0x80 | (cp & 0x3F)); }
          else if (cp < 0x10000) { enc[en++] = (char)(0xE0 | (cp >> 12)); enc[en++] = (char)(0x80 | ((cp >> 6) & 0x3F)); enc[en++] = (char)(0x80 | (cp & 0x3F)); }
          else { enc[en++] = (char)(0xF0 | (cp >> 18)); enc[en++] = (char)(0x80 | ((cp >> 12) & 0x3F)); enc[en++] = (char)(0x80 | ((cp >> 6) & 0x3F)); enc[en++] = (char)(0x80 | (cp & 0x3F)); }
          rs_buf_addn(out, enc, (size_t)en);
          i = j;
          continue;
        }
      }
    }
    rs_buf_addn(out, src + i, 1);
  }
}

static char *rs_xml_tag_text(const char *xml, size_t len, const char *tag, size_t *outLen) {
  char open[80], close[80];
  snprintf(open, sizeof open, "<%s>", tag);
  snprintf(close, sizeof close, "</%s>", tag);
  int32_t o = rs_find_sub(xml, len, open, 0);
  if (o < 0) return NULL;
  size_t start = (size_t)o + strlen(open);
  int32_t e = rs_find_sub(xml, len, close, start);
  if (e < 0) return NULL;
  RsBuf b;
  rs_buf_init(&b);
  rs_xml_unescape(xml + start, (size_t)e - start, &b);
  *outLen = b.len;
  return b.p;
}
static int32_t rs_xml_tag_int(const char *xml, size_t len, const char *tag, int32_t def) {
  size_t n = 0;
  char *t = rs_xml_tag_text(xml, len, tag, &n);
  if (t == NULL) return def;
  int32_t v = atoi(t);
  free(t);
  return v;
}
static int32_t rs_xml_tag_bool(const char *xml, size_t len, const char *tag, int32_t def) {
  size_t n = 0;
  char *t = rs_xml_tag_text(xml, len, tag, &n);
  if (t == NULL) return def;
  int32_t v = (strcasecmp(t, "true") == 0 || strcmp(t, "1") == 0) ? 1 : 0;
  free(t);
  return v;
}
static int64_t rs_xml_tag_str(const char *xml, size_t len, const char *tag) {
  size_t n = 0;
  char *t = rs_xml_tag_text(xml, len, tag, &n);
  if (t == NULL) return 0;
  int64_t s = rs_str_c(t);
  free(t);
  return s;
}

static int64_t rs_value_from_text(int32_t type, const char *text) {
  if (text == NULL) return 0;
  int64_t s = rs_str_c(text);
  switch (type) {
    case -7: return rs_box_bool(strcasecmp(text, "true") == 0 || strcmp(text, "1") == 0);
    case -6: return rs_box_byte(atoi(text));
    case 5: return rs_box_short(atoi(text));
    case 4: return rs_box_int(atoi(text));
    case -5: return rs_box_long(atoll(text));
    case 6: return jc_box(jc_class_for_name("java/lang/Float"), jc_float_parse(s) & 0xffffffffLL);
    case 7:
    case 8: return rs_box_double(jc_double_parse(s));
    case 2:
    case 3: {
      int64_t bd = rs_new_obj("java/math/BigDecimal");
      jc_bigdec_init(bd, s);
      return bd;
    }
    case 91: return jc_sqldate_valueOf(s);
    case 92: return jc_sqltime_valueOf(s);
    case 93: return jc_sqlts_valueOf(s);
    case -2:
    case -3:
    case -4: {
      int32_t n = (int32_t)strlen(text);
      jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
      memcpy(a->data, text, (size_t)n);
      return (int64_t)(intptr_t)a;
    }
    default: return s;
  }
}

static void rs_read_xml_buffer(int64_t o, const char *xml, size_t len) {
  RowSetState *s = rs_state(o);
  RsMeta *meta = rs_meta_new(0);
  int32_t cc = rs_xml_tag_int(xml, len, "column-count", 0);
  if (cc > 0) rs_meta_ensure(meta, cc);
  int32_t scanned = 0;
  size_t pos = 0;
  while (scanned < cc) {
    int32_t a = rs_find_sub(xml, len, "<column-definition>", pos);
    if (a < 0) break;
    int32_t e = rs_find_sub(xml, len, "</column-definition>", (size_t)a);
    if (e < 0) break;
    const char *block = xml + a;
    size_t blen = (size_t)e - (size_t)a;
    int32_t idx = rs_xml_tag_int(block, blen, "column-index", scanned + 1);
    if (idx < 1 || idx > meta->count) { pos = (size_t)e + 20; continue; }
    RsCol *c = &meta->cols[idx - 1];
    c->autoIncrement = rs_xml_tag_bool(block, blen, "auto-increment", 0);
    c->caseSensitive = rs_xml_tag_bool(block, blen, "case-sensitive", 0);
    c->currency = rs_xml_tag_bool(block, blen, "currency", 0);
    c->nullable = rs_xml_tag_int(block, blen, "nullable", 0);
    c->signedFlag = rs_xml_tag_bool(block, blen, "signed", 0);
    c->searchable = rs_xml_tag_bool(block, blen, "searchable", 0);
    c->displaySize = rs_xml_tag_int(block, blen, "column-display-size", 0);
    c->precision = rs_xml_tag_int(block, blen, "column-precision", 0);
    c->scale = rs_xml_tag_int(block, blen, "column-scale", 0);
    c->type = rs_xml_tag_int(block, blen, "column-type", 0);
    c->label = rs_xml_tag_str(block, blen, "column-label");
    c->name = rs_xml_tag_str(block, blen, "column-name");
    c->schemaName = rs_xml_tag_str(block, blen, "schema-name");
    c->tableName = rs_xml_tag_str(block, blen, "table-name");
    c->catalogName = rs_xml_tag_str(block, blen, "catalog-name");
    c->typeName = rs_xml_tag_str(block, blen, "column-type-name");
    scanned++;
    pos = (size_t)e + 20;
  }
  s->meta = meta;
  s->rows = NULL;
  s->count = 0;
  s->cap = 0;
  s->cursor = 0;
  s->tableName = rs_xml_tag_str(xml, len, "table-name");
  s->command = rs_xml_tag_str(xml, len, "command");
  int32_t show = rs_xml_tag_bool(xml, len, "show-deleted", s->showDeleted);
  s->showDeleted = show != 0;
  s->concurrency = rs_xml_tag_int(xml, len, "concurrency", s->concurrency);
  int32_t conc = s->concurrency;
  s->concurrency = conc;
  pos = 0;
  while (1) {
    int32_t a = rs_find_sub(xml, len, "<currentRow>", pos);
    if (a < 0) break;
    int32_t e = rs_find_sub(xml, len, "</currentRow>", (size_t)a);
    if (e < 0) break;
    const char *block = xml + a;
    size_t blen = (size_t)e - (size_t)a;
    int32_t idx = rs_append_row(s);
    RsRow *r = &s->rows[idx];
    int32_t col = 0;
    size_t q = 0;
    while (col < cc) {
      int32_t cv = rs_find_sub(block, blen, "<columnValue>", q);
      int32_t nl = rs_find_sub(block, blen, "<null/>", q);
      int32_t pick = -1;
      int32_t isNull = 0;
      if (cv >= 0 && (nl < 0 || cv < nl)) pick = cv;
      else if (nl >= 0) { pick = nl; isNull = 1; }
      if (pick < 0) break;
      int64_t v = 0;
      if (isNull) {
        v = 0;
        q = (size_t)pick + 7;
      } else {
        int32_t vs = pick + 13;
        int32_t ve = rs_find_sub(block, blen, "</columnValue>", (size_t)vs);
        if (ve < 0) break;
        RsBuf text;
        rs_buf_init(&text);
        rs_xml_unescape(block + vs, (size_t)ve - (size_t)vs, &text);
        v = rs_value_from_text(meta->cols[col].type, text.p);
        free(text.p);
        q = (size_t)ve + 14;
      }
      r->cells[col] = v;
      r->orig[col] = v;
      col++;
    }
    pos = (size_t)e + 13;
  }
}

static char *rs_read_all_input(int64_t in, int32_t *outLen) {
  if (in == 0) jc_throw_null();
  if (rs_class_extends(in, "java/io/Reader")) {
    RsBuf b;
    rs_buf_init(&b);
    for (;;) {
      int32_t c = jc_reader_read1(in);
      if (c < 0) break;
      char enc[4];
      int en = 0;
      if (c < 0x80) enc[en++] = (char)c;
      else if (c < 0x800) { enc[en++] = (char)(0xC0 | (c >> 6)); enc[en++] = (char)(0x80 | (c & 0x3F)); }
      else if (c < 0x10000) { enc[en++] = (char)(0xE0 | (c >> 12)); enc[en++] = (char)(0x80 | ((c >> 6) & 0x3F)); enc[en++] = (char)(0x80 | (c & 0x3F)); }
      else { enc[en++] = (char)(0xF0 | (c >> 18)); enc[en++] = (char)(0x80 | ((c >> 12) & 0x3F)); enc[en++] = (char)(0x80 | ((c >> 6) & 0x3F)); enc[en++] = (char)(0x80 | (c & 0x3F)); }
      rs_buf_addn(&b, enc, (size_t)en);
    }
    *outLen = (int32_t)b.len;
    return b.p;
  }
  return jc_stream_slurp(in, outLen);
}
void jc_rowset_readXml_reader(int64_t o, int64_t in) {
  int32_t len = 0;
  char *xml = rs_read_all_input(in, &len);
  if (xml == NULL) rs_throw_sql("Unable to read XML");
  rs_read_xml_buffer(o, xml, (size_t)len);
  rs_notify(rs_state(o), o, "rowSetChanged");
}
void jc_rowset_readXml_stream(int64_t o, int64_t in) {
  int32_t len = 0;
  char *xml = rs_read_all_input(in, &len);
  if (xml == NULL) rs_throw_sql("Unable to read XML");
  rs_read_xml_buffer(o, xml, (size_t)len);
  rs_notify(rs_state(o), o, "rowSetChanged");
}


int64_t jc_rowset_getOriginal(int64_t o) { (void)rs_state(o); return o; }
int64_t jc_rowset_getOriginalRow(int64_t o) { (void)rs_state(o); return o; }

/* ----------------------------------------------------------- warnings/XA */

static void rs_warning_init(int64_t o, int64_t reason, int64_t state, int32_t vendor, int hasReason) {
  if (o == 0) jc_throw_null();
  if (hasReason) jc_throwable_init(o, reason);
  else {
    jc_throwable *t = (jc_throwable *)(intptr_t)o;
    t->message = NULL;
    t->cause = NULL;
  }
  *(int64_t *)((char *)(intptr_t)o + 40) = 0;
  *(int64_t *)((char *)(intptr_t)o + 48) = state;
  *(int32_t *)((char *)(intptr_t)o + 56) = vendor;
}
void jc_rowsetwarning_init0(int64_t o) { rs_warning_init(o, 0, 0, 0, 0); }
void jc_rowsetwarning_init_reason(int64_t o, int64_t reason) { rs_warning_init(o, reason, 0, 0, 1); }
void jc_rowsetwarning_init_state(int64_t o, int64_t reason, int64_t state) { rs_warning_init(o, reason, state, 0, 1); }
void jc_rowsetwarning_init_full(int64_t o, int64_t reason, int64_t state, int32_t vendor) { rs_warning_init(o, reason, state, vendor, 1); }

void jc_xaexc_init0(int64_t o) {
  jc_throwable_init(o, 0);
  *(int32_t *)((char *)(intptr_t)o + 40) = 0;
}
void jc_xaexc_init_reason(int64_t o, int64_t reason) {
  jc_throwable_init(o, reason);
  *(int32_t *)((char *)(intptr_t)o + 40) = 0;
}

void jc_rowset_setSyncProvider(int64_t o, int64_t name) {
  rs_state(o)->syncProviderName = name;
}
