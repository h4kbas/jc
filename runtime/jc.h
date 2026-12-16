/* Runtime ABI shared between generated code and the C runtime. */
#ifndef JC_RUNTIME_H
#define JC_RUNTIME_H

#include <stddef.h>
#include <stdint.h>

#ifdef JC_NO_GC
#include <stdlib.h>
static inline void *jc_gc_malloc(size_t n) { return calloc(1, n); }
#define GC_INIT() ((void)0)
#define GC_MALLOC(n) jc_gc_malloc(n)
#define GC_MALLOC_ATOMIC(n) jc_gc_malloc(n)
#define GC_gcollect() ((void)0)
#else
#ifndef GC_THREADS
#define GC_THREADS 1
/* StreamTokenizer, Console and FileDescriptor helpers */
int64_t jc_system_console(void);
void jc_st_init_reader(int64_t o, int64_t reader);
void jc_st_init_stream(int64_t o, int64_t stream);
void jc_st_resetSyntax(int64_t o);
void jc_st_wordChars(int64_t o, int32_t low, int32_t hi);
void jc_st_whitespaceChars(int64_t o, int32_t low, int32_t hi);
void jc_st_ordinaryChars(int64_t o, int32_t low, int32_t hi);
void jc_st_ordinaryChar(int64_t o, int32_t ch);
void jc_st_commentChar(int64_t o, int32_t ch);
void jc_st_quoteChar(int64_t o, int32_t ch);
void jc_st_parseNumbers(int64_t o);
void jc_st_eolIsSignificant(int64_t o, int32_t flag);
void jc_st_slashStarComments(int64_t o, int32_t flag);
void jc_st_slashSlashComments(int64_t o, int32_t flag);
void jc_st_lowerCaseMode(int64_t o, int32_t flag);
int32_t jc_st_nextToken(int64_t o);
void jc_st_pushBack(int64_t o);
int32_t jc_st_lineno(int64_t o);
int64_t jc_st_toString(int64_t o);
int64_t jc_console_writer(int64_t o);
int64_t jc_console_reader(int64_t o);
int64_t jc_console_format(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_printf(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readLine_prompt(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readLine(int64_t o);
int64_t jc_console_readPassword_prompt(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readPassword(int64_t o);
void jc_console_flush(int64_t o);
int64_t jc_console_charset(int64_t o);

/* data/zip stream raw helpers used by generic output dispatch */
void jc_baos_write_raw(int64_t o, const void *p, int32_t n);
void jc_zipout_write_raw(int64_t o, const uint8_t *p, int32_t n);
void jc_zipout_flush(int64_t o);

#endif
#include <gc.h>
/* StreamTokenizer, Console and FileDescriptor helpers */
int64_t jc_system_console(void);
void jc_st_init_reader(int64_t o, int64_t reader);
void jc_st_init_stream(int64_t o, int64_t stream);
void jc_st_resetSyntax(int64_t o);
void jc_st_wordChars(int64_t o, int32_t low, int32_t hi);
void jc_st_whitespaceChars(int64_t o, int32_t low, int32_t hi);
void jc_st_ordinaryChars(int64_t o, int32_t low, int32_t hi);
void jc_st_ordinaryChar(int64_t o, int32_t ch);
void jc_st_commentChar(int64_t o, int32_t ch);
void jc_st_quoteChar(int64_t o, int32_t ch);
void jc_st_parseNumbers(int64_t o);
void jc_st_eolIsSignificant(int64_t o, int32_t flag);
void jc_st_slashStarComments(int64_t o, int32_t flag);
void jc_st_slashSlashComments(int64_t o, int32_t flag);
void jc_st_lowerCaseMode(int64_t o, int32_t flag);
int32_t jc_st_nextToken(int64_t o);
void jc_st_pushBack(int64_t o);
int32_t jc_st_lineno(int64_t o);
int64_t jc_st_toString(int64_t o);
int64_t jc_console_writer(int64_t o);
int64_t jc_console_reader(int64_t o);
int64_t jc_console_format(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_printf(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readLine_prompt(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readLine(int64_t o);
int64_t jc_console_readPassword_prompt(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readPassword(int64_t o);
void jc_console_flush(int64_t o);
int64_t jc_console_charset(int64_t o);

/* data/zip stream raw helpers used by generic output dispatch */
void jc_baos_write_raw(int64_t o, const void *p, int32_t n);
void jc_zipout_write_raw(int64_t o, const uint8_t *p, int32_t n);
void jc_zipout_flush(int64_t o);

#endif

#define JC_KIND_OBJECT 0
#define JC_KIND_ARRAY 1
#define JC_KIND_PRIMITIVE 2

typedef struct jc_class {
  const char *name;            /* internal name, e.g. "java/lang/Object" */
  struct jc_class *super;      /* NULL for Object */
  int32_t kind;                /* JC_KIND_* */
  int32_t size;                /* instance size in bytes */
  int32_t vtable_len;
  int32_t flags;
  void **vtable;
  struct jc_class *component;  /* array component class, else NULL */
  struct jc_iface_map *ifaces;
  int32_t iface_count;
  int32_t _pad;
  void *finalizer;             /* compiled finalize()V override, else NULL */
  const struct jc_class *const *permitted; /* sealed PermittedSubclasses, else NULL */
  int32_t permitted_count;
  int32_t _pad2;
  void (*init)(void);         /* class initialiser body, else NULL */
  void *fill_in_stack_trace; /* compiled override of Throwable.fillInStackTrace, else NULL */
  int32_t access_flags;      /* class-file/InnerClasses access flags */
  int32_t has_inner;         /* has an InnerClasses entry for this class */
  int32_t has_enclosing_method; /* EnclosingMethod attribute present */
  int32_t _pad3;
  const char *inner_name;    /* simple inner name, "" for anonymous */
  const char *outer_class;   /* member class declaring class, else NULL */
  const char *enclosing_class; /* enclosing class internal name, else NULL */
  const char *enclosing_method; /* enclosing method/constructor name, else NULL */
  const char *enclosing_desc;   /* enclosing method/constructor descriptor */
  const char *nest_host;     /* NestHost internal name, NULL when host */
  const struct jc_class *const *nest_members;
  int32_t nest_members_count;
  int32_t _pad4;
  const struct jc_class *const *declared_classes;
  int32_t declared_classes_count;
  int32_t _pad5;
} jc_class;

typedef struct jc_iface_method {
  const char *name;
  const char *desc;
  void *fn;
} jc_iface_method;

typedef struct jc_iface_map {
  jc_class *iface;
  int32_t count;
  int32_t _pad;
  const jc_iface_method *methods;
} jc_iface_map;

typedef struct jc_object {
  jc_class *klass;
} jc_object;

typedef struct jc_array {
  jc_class *klass;
  int32_t length;
  int32_t elem_size;
  char data[];
} jc_array;

typedef struct jc_string {
  jc_class *klass;
  int32_t length;   /* UTF-16 code units */
  int32_t hash;
  uint16_t *chars;
} jc_string;

typedef struct jc_sb {
  jc_class *klass;
  int32_t len;
  int32_t cap;
  uint16_t *data;
} jc_sb;

typedef struct jc_list {
  jc_class *klass;
  int32_t size;
  int32_t cap;
  int64_t *elems;
} jc_list;

#define JC_MAP_IDENTITY   1
#define JC_MAP_ACCESS     2
#define JC_MAP_WEAK       4
#define JC_MAP_ENUM_ORDER 8

typedef struct jc_map {
  jc_class *klass;
  int32_t size;
  int32_t cap;
  int64_t *keys;
  int64_t *vals;
  /* open-addressing index over the insertion-ordered arrays (0 = empty,
     otherwise slot index + 1) */
  int32_t *idx;
  int32_t idxcap;
  int32_t flags;
  int64_t aux; /* EnumMap key class or WeakHashMap link cells */
} jc_map;

typedef struct jc_enum {
  jc_class *klass;
  jc_string *name;
  int32_t ordinal;
  int32_t _pad;
} jc_enum;

typedef struct jc_throwable {
  jc_class *klass;
  jc_string *message;
  struct jc_throwable *cause;
  int64_t stack_trace; /* jc_array* of StackTraceElement captured at construction */
  int64_t suppressed;  /* jc_array* of Throwable suppressed exceptions */
} jc_throwable;

/* java.io reader/writer backing state. A reader/writer either wraps an
 * in-memory value (jc_string / StringBuilder), a stdio stream, another
 * reader/writer, an input/output stream, a pushback buffer or a pipe. */
typedef struct jc_reader {
  jc_string *s;
  int32_t pos;
  int32_t mark;
  void *fp;       /* FILE* when reading from a stream */
  int32_t pending; /* low surrogate carried over from a UTF-8 pair */
  int32_t eof;
  int32_t kind;
  int64_t inner;   /* wrapped Reader or InputStream object */
  void *pipe;      /* char pipe state for PipedReader/PipedWriter */
  uint16_t *pb;    /* pushback buffer */
  int32_t pbcap;
  int32_t pbpos;
  uint16_t *markbuf;
  int32_t marklen;
  int32_t markcap;
  int32_t markpos;
  int32_t marking;
  int32_t marklimit;
  int32_t closed;
  int32_t isLine;
  int32_t lineNumber;
  int32_t markedLineNumber;
  int32_t skipLF;
  int32_t peekSet;
  int32_t peekChar;
  int32_t linePending;
} jc_reader;

typedef struct jc_writer {
  int64_t sb;    /* StringBuilder target, 0 for stream writers */
  void *fp;      /* FILE* when writing to a stream */
  int32_t owned; /* non-zero when close() must fclose the stream */
  int32_t kind;
  int64_t target; /* wrapped Writer or OutputStream object */
  void *pipe;     /* char pipe state for PipedWriter/PipedReader */
  int32_t autoFlush;
  int32_t closed;
  int32_t error;
} jc_writer;

/* array element kinds for jc_arr_load/jc_arr_store */
enum {
  JC_EL_BYTE = 0,
  JC_EL_CHAR = 1,
  JC_EL_SHORT = 2,
  JC_EL_INT = 3,
  JC_EL_LONG = 4,
  JC_EL_REF = 5,
  JC_EL_FLOAT = 6,
  JC_EL_DOUBLE = 7,
  JC_EL_BOOLEAN = 8
};

/* initialization */
void jc_init(void);
void jc_exit(int32_t code);
void jc_shutdown(void);
void jc_run_caught(void (*fn)(int64_t), int64_t arg);
int64_t jc_runtime_getRuntime(void);
void jc_runtime_addShutdownHook(int64_t runtime, int64_t hook);
int32_t jc_runtime_removeShutdownHook(int64_t runtime, int64_t hook);
void jc_ref_init(void);
void jc_system_gc(void);
void jc_system_runFinalization(void);
void jc_finalizer_register(void *obj, void *fn);

/* allocation */
void *jc_alloc(jc_class *k);
void *jc_newarray(jc_class *k, int32_t len, int32_t elem_size);
void *jc_multianewarray(jc_class *k, int32_t dims, const int32_t *lengths);

/* object / array primitives with implicit exception checks */
void *jc_obj(int64_t obj);
int32_t jc_arraylength(int64_t a);
void jc_throw_index(int32_t idx, int32_t len);
int64_t jc_arr_load(void *a, int32_t idx, int32_t kind);
void jc_arr_store(void *a, int32_t idx, int64_t v, int32_t kind);

/* arithmetic with implicit exception checks */
int64_t jc_idiv(int64_t a, int64_t b);
int64_t jc_irem(int64_t a, int64_t b);
int64_t jc_ldiv(int64_t a, int64_t b);
int64_t jc_lrem(int64_t a, int64_t b);
int64_t jc_f2i(int64_t bits);
int64_t jc_f2l(int64_t bits);
int64_t jc_d2i(int64_t bits);
int64_t jc_d2l(int64_t bits);

/* classes */
jc_class *jc_class_of(int64_t obj);
int32_t jc_instanceof(int64_t obj, jc_class *k);
int32_t jc_class_isSealed(int64_t cls);
int64_t jc_class_getPermittedSubclasses(int64_t cls);

/* SwitchBootstraps label tables */
typedef struct jc_switch_label {
  int32_t kind;   /* 0 class, 1 string, 2 int */
  int32_t intval;
  const void *ptr; /* jc_class* for 0, pointer to interned string slot for 1 */
} jc_switch_label;
int32_t jc_switch_type(int64_t target, int32_t restart, const jc_switch_label *labels, int32_t count);
int32_t jc_switch_enum(int64_t target, int32_t restart, const jc_switch_label *labels, int32_t count);
void *jc_itab_lookup(jc_class *k, jc_class *iface, const char *name, const char *desc);
void *jc_itab_lookup_opt(jc_class *k, jc_class *iface, const char *name, const char *desc);
void *jc_ic_resolve(jc_class *k, jc_class *iface, const char *name, const char *desc, void **cache);
jc_class *jc_class_for_name(const char *name);
void jc_ensure_class(jc_class *k);

/* strings */
int64_t jc_string_from_utf8(const char *bytes, int32_t len);
int32_t jc_str_length(int64_t s);
int32_t jc_str_charAt(int64_t s, int32_t i);
int32_t jc_str_hashCode(int64_t s);
int32_t jc_str_equals(int64_t a, int64_t b);
int32_t jc_str_isEmpty(int64_t s);
int64_t jc_str_concat(int64_t a, int64_t b);
int64_t jc_str_substring_from(int64_t s, int32_t begin);
int64_t jc_str_substring(int64_t s, int32_t begin, int32_t end);
int64_t jc_str_toString(int64_t s);
int64_t jc_str_toCharArray(int64_t s);
void jc_str_init_chars(int64_t s, int64_t arr);
void jc_str_init_chars_range(int64_t s, int64_t arr, int32_t off, int32_t count);
void jc_str_init_str(int64_t s, int64_t other);
int64_t jc_string_from_chars(int64_t arr);

/* StringBuilder */
int64_t jc_sb_new(void);
void jc_sb_init(int64_t sb);
void jc_sb_init_cap(int64_t sb, int32_t cap);
void jc_sb_init_str(int64_t sb, int64_t s);
void jc_sb_append_str(int64_t sb, int64_t s);
void jc_sb_append_char(int64_t sb, int32_t c);
void jc_sb_append_int(int64_t sb, int32_t v);
void jc_sb_append_long(int64_t sb, int64_t v);
void jc_sb_append_bool(int64_t sb, int32_t v);
void jc_sb_append_float(int64_t sb, int64_t bits);
void jc_sb_append_double(int64_t sb, int64_t bits);
void jc_sb_append_obj(int64_t sb, int64_t o);
void jc_sb_reverse(int64_t sb);
int64_t jc_sb_to_string(int64_t sb);
int32_t jc_sb_length(int64_t sb);

/* output */
int64_t jc_make_args(int32_t argc, char **argv, jc_class *arr_cls);
int64_t jc_double_to_string(int64_t bits);
int64_t jc_float_to_string(int64_t bits);
int64_t jc_system_out(void);
int64_t jc_system_err(void);
void jc_print_str(int64_t s);
void jc_print_int(int32_t v);
void jc_print_long(int64_t v);
void jc_print_char(int32_t c);
void jc_print_bool(int32_t v);
void jc_print_float(int64_t bits);
void jc_print_double(int64_t bits);
void jc_print_obj(int64_t o);
void jc_println_nl(void);
void jc_println_str(int64_t s);
void jc_println_int(int32_t v);
void jc_println_long(int64_t v);
void jc_println_char(int32_t c);
void jc_println_bool(int32_t v);
void jc_println_float(int64_t bits);
void jc_println_double(int64_t bits);
void jc_println_obj(int64_t o);
void jc_print_flush(void);
int64_t jc_int_to_string(int32_t v);
int64_t jc_long_to_string(int64_t v);
int64_t jc_int_to_hex(int32_t v);
int64_t jc_int_to_octal(int32_t v);
int64_t jc_int_to_binary(int32_t v);
int64_t jc_long_to_hex(int64_t v);
int64_t jc_bool_to_string(int32_t v);
int64_t jc_char_to_string(int32_t v);
int32_t jc_string_to_int(int64_t s);
int32_t jc_string_to_int_radix(int64_t s, int32_t radix);
int64_t jc_string_to_long_radix(int64_t s, int32_t radix);
int64_t jc_double_parse(int64_t s);
int64_t jc_float_parse(int64_t s);
int64_t jc_double_valueOf_str(int64_t s);
int64_t jc_float_valueOf_str(int64_t s);
int64_t jc_int_valueOf_str(int64_t s);
int64_t jc_long_valueOf_str(int64_t s);
int32_t jc_string_to_long_low(int64_t s);
int64_t jc_string_to_long(int64_t s);
int64_t jc_system_nanoTime(void);
int64_t jc_system_currentTimeMillis(void);

int32_t jc_math_abs_i(int32_t v);
int64_t jc_math_abs_l(int64_t v);
int32_t jc_math_min_i(int32_t a, int32_t b);
int32_t jc_math_max_i(int32_t a, int32_t b);
int64_t jc_math_min_l(int64_t a, int64_t b);
int64_t jc_math_max_l(int64_t a, int64_t b);
int64_t jc_math_sqrt(int64_t bits);
int32_t jc_double_isnan(int64_t bits);
int64_t jc_math_sin(int64_t bits);
int64_t jc_math_cos(int64_t bits);
int64_t jc_math_tan(int64_t bits);
int64_t jc_math_asin(int64_t bits);
int64_t jc_math_acos(int64_t bits);
int64_t jc_math_atan(int64_t bits);
int64_t jc_math_exp(int64_t bits);
int64_t jc_math_log(int64_t bits);
int64_t jc_math_log10(int64_t bits);
int64_t jc_math_log1p(int64_t bits);
int64_t jc_math_expm1(int64_t bits);
int64_t jc_math_ieeeremainder(int64_t a, int64_t b);
int64_t jc_math_cbrt(int64_t bits);
int64_t jc_math_floor(int64_t bits);
int64_t jc_math_ceil(int64_t bits);
int64_t jc_math_rint(int64_t bits);
int64_t jc_math_toRadians(int64_t bits);
int64_t jc_math_toDegrees(int64_t bits);
int64_t jc_math_absd(int64_t bits);
int64_t jc_math_absf(int64_t bits);
int64_t jc_math_ulp(int64_t bits);
int64_t jc_math_signum(int64_t bits);
int64_t jc_math_pow(int64_t a, int64_t b);
int64_t jc_math_atan2(int64_t a, int64_t b);
int64_t jc_math_hypot(int64_t a, int64_t b);
int64_t jc_math_copysign(int64_t a, int64_t b);
int64_t jc_math_max_d(int64_t a, int64_t b);
int64_t jc_math_min_d(int64_t a, int64_t b);
int64_t jc_math_max_f(int64_t a, int64_t b);
int64_t jc_math_min_f(int64_t a, int64_t b);
int64_t jc_math_round_d(int64_t bits);
int32_t jc_math_round_f(int64_t bits);
int32_t jc_double_isinfinite(int64_t bits);
int32_t jc_float_isnan(int64_t bits);
int32_t jc_double_isfinite(int64_t bits);
int32_t jc_float_isfinite(int64_t bits);
int32_t jc_float_isinfinite(int64_t bits);
int64_t jc_int_bits_to_float(int32_t bits);
int32_t jc_float_bits(int64_t bits);
int64_t jc_double_bits(int64_t bits);
int32_t jc_float_compare(int64_t a, int64_t b);
int32_t jc_double_compare(int64_t a, int64_t b);
int64_t jc_class_getName(jc_class *k);
int32_t jc_class_isInstance(jc_class *k, int64_t o);
int32_t jc_class_isAssignableFrom(jc_class *k, jc_class *sub);
int64_t jc_throwable_to_string(int64_t o);
void jc_register_classes(jc_class **classes, int32_t count);

/* array utilities */
int64_t jc_obj_clone(int64_t o);
void jc_arraycopy(int64_t src, int32_t src_pos, int64_t dst, int32_t dst_pos, int32_t len);
void jc_arrays_fill(void *a, int64_t v, int32_t kind);
void jc_arrays_sort_obj(int64_t a, int32_t from, int32_t to, jc_class *comparable);
void jc_arrays_sort_obj_all(int64_t a, jc_class *comparable);
void jc_arrays_sort_obj_cmp(int64_t a, int32_t from, int32_t to, int64_t cmp);
void jc_arrays_sort_obj_cmp_all(int64_t a, int64_t cmp);
void jc_arrays_sort_int(int64_t a);
void jc_arrays_sort_long(int64_t a);
void jc_arrays_sort_char(int64_t a);
void jc_arrays_sort_byte(int64_t a);
void jc_arrays_sort_short(int64_t a);
void jc_arrays_sort_float(int64_t a);
void jc_arrays_sort_double(int64_t a);

int32_t jc_false(void);
int32_t jc_true(void);

/* java.util.ArrayList */
void jc_list_init(int64_t l);
void jc_list_init_cap(int64_t l, int32_t cap);
void jc_list_ensure(int64_t l, int32_t cap);
int32_t jc_list_add(int64_t l, int64_t v);
int32_t jc_list_addAll(int64_t l, int64_t other);
int32_t jc_list_size(int64_t l);
int64_t jc_list_get(int64_t l, int32_t i);
int64_t jc_list_to_array(int64_t l, int64_t arr);

/* java.util.HashMap */
void jc_map_init(int64_t m);
void jc_map_init_cap(int64_t m, int32_t cap);
int64_t jc_map_put(int64_t m, int64_t k, int64_t v);
int64_t jc_map_get(int64_t m, int64_t k);
int32_t jc_map_contains(int64_t m, int64_t k);
int64_t jc_map_remove(int64_t m, int64_t k);
int32_t jc_map_size(int64_t m);
void jc_map_clear(int64_t m);

void jc_noop(void);
int32_t jc_str_indexOf_char(int64_t s, int32_t ch, int32_t from);
int32_t jc_str_indexOf_str(int64_t s, int64_t sub, int32_t from);
int64_t jc_str_trim(int64_t s);
int32_t jc_str_equalsIgnoreCase(int64_t a, int64_t b);
int32_t jc_str_startsWith(int64_t s, int64_t prefix, int32_t from);
int32_t jc_str_endsWith(int64_t s, int64_t suffix);
int32_t jc_str_compareTo(int64_t a, int64_t b);
int64_t jc_str_replace_char(int64_t s, int32_t oldc, int32_t newc);
int64_t jc_str_toLowerCase(int64_t s);
int64_t jc_str_replace_str(int64_t s, int64_t target, int64_t repl);
int64_t jc_str_toLowerCase_locale(int64_t s, int64_t loc);
int64_t jc_str_toUpperCase_locale(int64_t s, int64_t loc);
int64_t jc_locale_root(void);
int64_t jc_str_toUpperCase(int64_t s);

void jc_reader_init(int64_t o, int64_t s);
void jc_reader_wrap(int64_t o, int64_t inner);
void jc_reader_wrap_size(int64_t o, int64_t inner, int32_t size);
void jc_reader_open_file(int64_t o, int64_t path);
void jc_reader_open_file_obj(int64_t o, int64_t file);
void jc_reader_open_fd(int64_t o, int64_t fd);
void jc_reader_wrap_stream(int64_t o, int64_t inner);
void jc_reader_wrap_stream_charset(int64_t o, int64_t inner, int64_t charset);
void jc_reader_close(int64_t o);
void jc_reader_close_virtual(int64_t o);
int64_t jc_reader_readLine(int64_t o);
int32_t jc_reader_read1(int64_t o);
int32_t jc_reader_read_arr(int64_t o, int64_t arr);
int32_t jc_reader_read_arr_range(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_reader_skip(int64_t o, int64_t n);
int32_t jc_reader_ready(int64_t o);
int32_t jc_reader_markSupported(int64_t o);
void jc_reader_mark(int64_t o, int32_t readAhead);
void jc_reader_reset(int64_t o);
int64_t jc_reader_transferTo(int64_t o, int64_t writer);
int64_t jc_reader_encoding(int64_t o);
int64_t jc_reader_lines(int64_t o);
int64_t jc_reader_null(void);
void jc_filter_reader_init(int64_t o, int64_t inner);
void jc_pushback_reader_init(int64_t o, int64_t inner, int32_t size);
void jc_pushback_reader_unread1(int64_t o, int32_t c);
void jc_pushback_reader_unread_chars(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_line_reader_setLineNumber(int64_t o, int32_t n);
int32_t jc_line_reader_getLineNumber(int64_t o);
void jc_piped_reader_init(int64_t o, int32_t pipeSize);
void jc_piped_reader_init_writer(int64_t o, int64_t writer, int32_t pipeSize);
void jc_piped_reader_connect(int64_t o, int64_t writer);
int32_t jc_piped_reader_ready(int64_t o);
void jc_piped_writer_init(int64_t o);
void jc_piped_writer_init_reader(int64_t o, int64_t reader);
void jc_piped_writer_connect(int64_t o, int64_t reader);

void jc_writer_init(int64_t o);
void jc_writer_file_init(int64_t o, int64_t path, int32_t append);
void jc_writer_stream_init(int64_t o, int64_t stream);
void jc_writer_stream_init_flush(int64_t o, int64_t stream, int32_t autoFlush);
void jc_writer_file_init_obj(int64_t o, int64_t file, int32_t append);
void jc_writer_fd_init(int64_t o, int64_t fd, int32_t append);
void jc_writer_wrap(int64_t o, int64_t inner);
void jc_writer_wrap_size(int64_t o, int64_t inner, int32_t size);
void jc_writer_wrap_flush(int64_t o, int64_t inner, int32_t autoFlush);
void jc_writer_close(int64_t o);
void jc_writer_close_virtual(int64_t o);
void jc_writer_flush(int64_t o);
void jc_writer_write_str(int64_t o, int64_t s);
void jc_writer_write_char(int64_t o, int32_t c);
void jc_writer_write_str_range(int64_t o, int64_t s, int32_t off, int32_t len);
void jc_writer_write_chars(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_writer_write_bytes(int64_t o, const uint8_t *p, int32_t n);
void jc_writer_newLine(int64_t o);
void jc_writer_append_seq(int64_t o, int64_t csq);
void jc_writer_append_seq_range(int64_t o, int64_t csq, int32_t start, int32_t end);
void jc_writer_append_char(int64_t o, int32_t c);
int64_t jc_writer_to_string(int64_t o);
void jc_writer_flush_auto(int64_t o);
int64_t jc_stringwriter_getBuffer(int64_t o);

int64_t jc_list_iterator(int64_t l);
int32_t jc_list_isEmpty(int64_t l);
void jc_list_clear(int64_t l);
int64_t jc_list_set(int64_t l, int32_t i, int64_t v);
int64_t jc_list_remove_at(int64_t l, int32_t i);
int32_t jc_list_index_of(int64_t l, int64_t v);
int32_t jc_list_last_index_of(int64_t l, int64_t v);
int32_t jc_list_contains(int64_t l, int64_t v);
int32_t jc_list_remove_obj(int64_t l, int64_t v);
void jc_list_add_at(int64_t l, int32_t i, int64_t v);
int64_t jc_list_to_string(int64_t l);
int64_t jc_list_remove_first(int64_t l);
int64_t jc_list_remove_last(int64_t l);
int64_t jc_list_peek_first(int64_t l);
int64_t jc_list_peek_last(int64_t l);
int64_t jc_list_get_first(int64_t l);
int64_t jc_list_get_last(int64_t l);
void jc_list_push(int64_t l, int64_t v);
int64_t jc_list_poll(int64_t l);
int64_t jc_list_pop(int64_t l);
int64_t jc_list_poll_last(int64_t l);
int64_t jc_map_get_or(int64_t m, int64_t k, int64_t def);
int64_t jc_map_putIfAbsent(int64_t m, int64_t k, int64_t v);
int64_t jc_map_computeIfAbsent(int64_t m, int64_t k, int64_t fn);
int64_t jc_map_computeIfPresent(int64_t m, int64_t k, int64_t fn);
int64_t jc_map_compute(int64_t m, int64_t k, int64_t fn);
int64_t jc_map_merge(int64_t m, int64_t k, int64_t v, int64_t fn);
int64_t jc_map_replace(int64_t m, int64_t k, int64_t v);
int32_t jc_map_replace_kvv(int64_t m, int64_t k, int64_t expect, int64_t v);
int32_t jc_map_remove_kv(int64_t m, int64_t k, int64_t v);
void jc_map_forEach(int64_t m, int64_t fn);
void jc_map_replaceAll(int64_t m, int64_t fn);
int64_t jc_map_search(int64_t m, int64_t fn);
int64_t jc_map_search_threshold(int64_t m, int64_t threshold, int64_t fn);
int32_t jc_map_contains_value(int64_t m, int64_t v);
int64_t jc_map_put_all(int64_t m, int64_t other);
int32_t jc_map_remove_kv(int64_t m, int64_t k, int64_t v);
int64_t jc_map_values(int64_t m);
int64_t jc_map_entrySet(int64_t m);
int64_t jc_map_to_string(int64_t m);
int32_t jc_map_isEmpty(int64_t m);
void jc_tree_init(int64_t o);
void jc_tree_init_cmp(int64_t o, int64_t cmp);
int64_t jc_tree_put(int64_t o, int64_t k, int64_t v);
int64_t jc_tree_get(int64_t o, int64_t k);
int64_t jc_tree_get_or(int64_t o, int64_t k, int64_t def);
void jc_tree_clear(int64_t o);
int32_t jc_tree_contains(int64_t o, int64_t k);
int64_t jc_tree_remove(int64_t o, int64_t k);
int64_t jc_tree_firstKey(int64_t o);
int64_t jc_tree_sub_map(int64_t o, int64_t from, int32_t fromInc, int64_t to, int32_t toInc);
int64_t jc_tree_sub_map_ii(int64_t o, int64_t from, int64_t to);
int64_t jc_tree_head_map_i(int64_t o, int64_t to);
int64_t jc_tree_tail_map_i(int64_t o, int64_t from);
int64_t jc_tree_head_map(int64_t o, int64_t to, int32_t toInc);
int64_t jc_tree_tail_map(int64_t o, int64_t from, int32_t fromInc);
int64_t jc_tree_descending_map(int64_t o);
int64_t jc_tree_lastKey(int64_t o);
int64_t jc_tree_keySet(int64_t o);
int64_t jc_tree_entrySet(int64_t o);
int64_t jc_tree_values(int64_t o);
void jc_treeset_init(int64_t o);
void jc_treeset_init_cmp(int64_t o, int64_t cmp);
int32_t jc_treeset_add(int64_t o, int64_t v);
int32_t jc_treeset_remove(int64_t o, int64_t v);
int32_t jc_treeset_contains(int64_t o, int64_t v);
int32_t jc_treeset_size(int64_t o);
int32_t jc_treeset_isEmpty(int64_t o);
int64_t jc_treeset_iterator(int64_t o);
int64_t jc_treeset_first(int64_t o);
int64_t jc_treeset_last(int64_t o);
int64_t jc_treeset_to_string(int64_t o);
void jc_treeset_init_coll(int64_t o, int64_t coll);
void jc_treeset_clear(int64_t o);
int64_t jc_treeset_comparator(int64_t o);
int32_t jc_set_isEmpty(int64_t s);
int64_t jc_set_to_string(int64_t s);
void jc_collections_sort(int64_t list);
void jc_collections_sort_cmp(int64_t list, int64_t cmp);
void jc_collections_reverse(int64_t list);
void jc_collections_swap(int64_t list, int32_t i, int32_t j);
int32_t jc_collections_frequency(int64_t list, int64_t v);
int64_t jc_collections_empty_list(void);
int64_t jc_collections_singleton_list(int64_t v);
int64_t jc_collections_empty_map(void);
int64_t jc_collections_empty_set(void);
int64_t jc_string_split_limit(int64_t s, int64_t regex, int32_t limit);
int64_t jc_collections_unmodifiable_list(int64_t l);
int64_t jc_collections_unmodifiable_map(int64_t m);
int64_t jc_collections_unmodifiable_set(int64_t s);
int64_t jc_collections_unmodifiable_collection(int64_t c, int32_t kind);
int64_t jc_collections_synchronized_list(int64_t l);
int64_t jc_collections_synchronized_map(int64_t m);
int64_t jc_collections_synchronized_set(int64_t s);
int64_t jc_collections_synchronized_collection(int64_t c, int32_t kind);
int64_t jc_collections_unmodifiable_sorted_set(int64_t s);
int64_t jc_collections_unmodifiable_navigable_set(int64_t s);
int64_t jc_collections_unmodifiable_sorted_map(int64_t m);
int64_t jc_collections_unmodifiable_navigable_map(int64_t m);
int64_t jc_collections_synchronized_sorted_set(int64_t s);
int64_t jc_collections_synchronized_navigable_set(int64_t s);
int64_t jc_collections_synchronized_sorted_map(int64_t m);
int64_t jc_collections_synchronized_navigable_map(int64_t m);
void jc_map_init_identity(int64_t m, int32_t cap);
void jc_map_init_access(int64_t m, int32_t cap, int32_t accessOrder);
void jc_map_init_weak(int64_t m, int32_t cap);
int64_t jc_map_init_copy(int64_t m, int64_t other, int32_t flags);
void jc_map_init_copy_flags(int64_t m, int64_t other, int32_t flags);
void jc_map_init_cap_f(int64_t m, int32_t cap, int64_t loadFactor);
void jc_map_init_identity_f(int64_t m, int32_t cap, int64_t loadFactor);
void jc_map_init_access_f(int64_t m, int32_t cap, int64_t loadFactor, int32_t accessOrder);
void jc_map_init_weak_f(int64_t m, int32_t cap, int64_t loadFactor);
void jc_map_put_entry(int64_t m, int64_t k, int64_t v);
int64_t jc_map_clone(int64_t m);
int32_t jc_map_equals(int64_t a, int64_t b);
int32_t jc_map_hashCode(int64_t m);
int32_t jc_list_equals(int64_t a, int64_t b);
int32_t jc_list_hashCode(int64_t a);
int32_t jc_set_equals(int64_t a, int64_t b);
int32_t jc_set_hashCode(int64_t a);
void jc_list_init_coll(int64_t l, int64_t coll);
int32_t jc_list_remove_last_obj(int64_t l, int64_t v);
int64_t jc_list_descending_iterator(int64_t l);
int32_t jc_list_addAll(int64_t l, int64_t other);
int32_t jc_coll_addAll(int64_t o, int64_t other);
int32_t jc_coll_removeAll(int64_t o, int64_t other);
int32_t jc_coll_retainAll(int64_t o, int64_t other);
int32_t jc_coll_containsAll(int64_t o, int64_t other);
int32_t jc_set_containsAll(int64_t s, int64_t other);
int32_t jc_set_removeAll(int64_t s, int64_t other);
int32_t jc_set_retainAll(int64_t s, int64_t other);
int64_t jc_enummap_init_class(int64_t o, int64_t cls);
int64_t jc_enummap_init_copy(int64_t o, int64_t other);
int64_t jc_enummap_init_map(int64_t o, int64_t other);
int64_t jc_enumset_allOf(int64_t cls);
int64_t jc_enumset_noneOf(int64_t cls);
int64_t jc_enumset_of_1(int64_t e1);
int64_t jc_enumset_of_2(int64_t e1, int64_t e2);
int64_t jc_enumset_of_3(int64_t e1, int64_t e2, int64_t e3);
int64_t jc_enumset_of_4(int64_t e1, int64_t e2, int64_t e3, int64_t e4);
int64_t jc_enumset_of_5(int64_t e1, int64_t e2, int64_t e3, int64_t e4, int64_t e5);
int64_t jc_enumset_of_varargs(int64_t first, int64_t rest);
int64_t jc_enumset_copyOf_set(int64_t other);
int64_t jc_enumset_copyOf_coll(int64_t other);
int64_t jc_enumset_complementOf(int64_t other);
int64_t jc_enumset_range(int64_t from, int64_t to);
int64_t jc_enumset_clone(int64_t o);
int64_t jc_bitset_init(int64_t o, int32_t nbits);
void jc_bitset_set(int64_t o, int32_t bit);
void jc_bitset_set_value(int64_t o, int32_t bit, int32_t value);
void jc_bitset_set_range(int64_t o, int32_t from, int32_t to);
void jc_bitset_set_range_value(int64_t o, int32_t from, int32_t to, int32_t value);
void jc_bitset_clear(int64_t o);
void jc_bitset_clear_bit(int64_t o, int32_t bit);
void jc_bitset_clear_range(int64_t o, int32_t from, int32_t to);
void jc_bitset_flip(int64_t o, int32_t bit);
void jc_bitset_flip_range(int64_t o, int32_t from, int32_t to);
int32_t jc_bitset_get(int64_t o, int32_t bit);
int32_t jc_bitset_cardinality(int64_t o);
int32_t jc_bitset_size(int64_t o);
int32_t jc_bitset_length(int64_t o);
int32_t jc_bitset_isEmpty(int64_t o);
int32_t jc_bitset_nextSetBit(int64_t o, int32_t from);
int32_t jc_bitset_nextClearBit(int64_t o, int32_t from);
int32_t jc_bitset_previousSetBit(int64_t o, int32_t from);
int32_t jc_bitset_previousClearBit(int64_t o, int32_t from);
int32_t jc_bitset_intersects(int64_t o, int64_t other);
void jc_bitset_and(int64_t o, int64_t other);
void jc_bitset_or(int64_t o, int64_t other);
void jc_bitset_xor(int64_t o, int64_t other);
void jc_bitset_andNot(int64_t o, int64_t other);
int32_t jc_bitset_equals(int64_t a, int64_t b);
int32_t jc_bitset_hashCode(int64_t o);
int64_t jc_bitset_toString(int64_t o);
int64_t jc_bitset_toLongArray(int64_t o);
int64_t jc_bitset_toByteArray(int64_t o);
int64_t jc_bitset_valueOf_long(int64_t arr);
int64_t jc_bitset_valueOf_byte(int64_t arr);
int64_t jc_bitset_clone(int64_t o);
int64_t jc_bitset_get_range(int64_t o, int32_t from, int32_t to);
int64_t jc_bitset_stream(int64_t o);
int32_t jc_reflect_enum_constants(jc_class *k, int64_t *out, int32_t max);
int32_t jc_reflect_has_instance_method(jc_class *k, const char *name);
int32_t jc_reflect_call_bool_method(jc_class *k, const char *name, int64_t receiver, int64_t arg);
void jc_pq_init(int64_t o);
void jc_pq_init_cmp(int64_t o, int64_t cmp);
int32_t jc_pq_add(int64_t o, int64_t v);
int64_t jc_pq_peek(int64_t o);
int64_t jc_pq_poll(int64_t o);
int64_t jc_pq_remove_at(int64_t o, int32_t i);
int32_t jc_pq_remove_obj(int64_t o, int64_t v);
int32_t jc_pq_contains(int64_t o, int64_t v);
int32_t jc_pq_size(int64_t o);
int32_t jc_pq_isEmpty(int64_t o);
void jc_pq_clear(int64_t o);
int64_t jc_pq_iterator(int64_t o);
int64_t jc_pq_to_array(int64_t o, int64_t arr);
int64_t jc_pq_to_string(int64_t o);
int64_t jc_coll_peek(int64_t o);
int64_t jc_coll_poll(int64_t o);
int64_t jc_coll_element(int64_t o);
int64_t jc_coll_remove_head(int64_t o);
int32_t jc_coll_size(int64_t o);
int32_t jc_coll_isEmpty(int64_t o);
int32_t jc_coll_add(int64_t o, int64_t v);
int32_t jc_coll_contains(int64_t o, int64_t v);
int32_t jc_coll_remove_obj(int64_t o, int64_t v);
void jc_coll_clear(int64_t o);
int64_t jc_coll_iterator(int64_t o);
int64_t jc_coll_to_array(int64_t o, int64_t arr);
int64_t jc_coll_to_string(int64_t o);
int64_t jc_comparator_natural(void);
int32_t jc_comparator_compare(int64_t self, int64_t a, int64_t b);
int64_t jc_comparator_comparing(int64_t fn);
int64_t jc_comparator_comparing_cmp(int64_t fn, int64_t cmp);
int64_t jc_comparator_comparing_int(int64_t fn);
int64_t jc_comparator_then_comparing(int64_t self, int64_t fn);
int64_t jc_comparator_then_comparing_cmp(int64_t self, int64_t fn, int64_t cmp);
int64_t jc_comparator_then_comparing_comparator(int64_t self, int64_t cmp);
int64_t jc_comparator_then_comparing_int(int64_t self, int64_t fn);
int64_t jc_comparator_reversed_cmp(int64_t self);
int64_t jc_comparator_nulls_first(int64_t cmp);
int64_t jc_comparator_nulls_last(int64_t cmp);
int64_t jc_comparator_reverse(void);
int64_t jc_stream_new(int64_t list, int32_t is_int);
int64_t jc_stream_source(int64_t coll);
int64_t jc_stream_source_parallel(int64_t coll);
int64_t jc_stream_parallel(int64_t o);
int64_t jc_stream_sequential(int64_t o);
int32_t jc_stream_isParallel(int64_t o);
int64_t jc_stream_of_array(int64_t arr);
int64_t jc_stream_map(int64_t o, int64_t fn);
int64_t jc_stream_reduce(int64_t o, int64_t identity, int64_t fn);
int64_t jc_stream_reduce_opt(int64_t o, int64_t fn);
int64_t jc_stream_filter(int64_t o, int64_t pred);
void jc_stream_forEach(int64_t o, int64_t cons);
int32_t jc_stream_count(int64_t o);
int64_t jc_stream_sorted(int64_t o);
int64_t jc_stream_sorted_cmp(int64_t o, int64_t cmp);
int64_t jc_stream_distinct(int64_t o);
int64_t jc_stream_limit(int64_t o, int32_t n);
int64_t jc_stream_skip(int64_t o, int32_t n);
int64_t jc_stream_collect(int64_t o, int64_t coll);
int32_t jc_stream_anyMatch(int64_t o, int64_t pred);
int32_t jc_stream_allMatch(int64_t o, int64_t pred);
int32_t jc_stream_noneMatch(int64_t o, int64_t pred);
int64_t jc_stream_findFirst(int64_t o);
int64_t jc_stream_toArray(int64_t o);
int64_t jc_stream_toArray_fill(int64_t o, int64_t arr);
int64_t jc_stream_mapToInt(int64_t o, int64_t fn);
int64_t jc_intstream_range(int32_t from, int32_t to, int32_t closed);
int64_t jc_intstream_of_array(int64_t arr);
int64_t jc_intstream_map(int64_t o, int64_t fn);
int32_t jc_intstream_sum(int64_t o);
int32_t jc_optint_isPresent(int64_t o);
int32_t jc_optint_get(int64_t o);
int32_t jc_optint_orElse(int64_t o, int32_t def);
int64_t jc_intstream_maxopt(int64_t o);
int64_t jc_intstream_minopt(int64_t o);
int32_t jc_intstream_max(int64_t o);
int32_t jc_intstream_min(int64_t o);
int64_t jc_intstream_boxed(int64_t o);
int64_t jc_intstream_toArray(int64_t o);
int64_t jc_collector_new(int32_t kind, int64_t sep, int64_t prefix, int64_t suffix);
int64_t jc_collector_toList(void);
int64_t jc_collector_toSet(void);
int64_t jc_collector_joining(void);
int64_t jc_collector_joining_sep(int64_t sep);
int64_t jc_collector_joining3(int64_t sep, int64_t prefix, int64_t suffix);
int64_t jc_collector_counting(void);
void jc_sb_insert_str(int64_t v, int32_t at, int64_t s);
void jc_sb_insert_char(int64_t v, int32_t at, int32_t c);
void jc_sb_delete_range(int64_t v, int32_t start, int32_t end);
void jc_sb_delete_char_at(int64_t v, int32_t at);
void jc_sb_set_char_at(int64_t v, int32_t at, int32_t c);
int32_t jc_sb_char_at(int64_t v, int32_t at);
int32_t jc_sb_index_of_str(int64_t v, int64_t s);
int32_t jc_sb_index_of_str_from(int64_t v, int64_t s, int32_t from);
int32_t jc_sb_last_index_of_str(int64_t v, int64_t s);
int32_t jc_sb_capacity(int64_t v);
void jc_sb_ensure_capacity(int64_t v, int32_t min);
void jc_sb_insert_int(int64_t v, int32_t at, int32_t n);
void jc_sb_insert_long(int64_t v, int32_t at, int64_t n);
int32_t jc_sb_code_point_at(int64_t v, int32_t at);
void jc_sb_append_seq(int64_t v, int64_t seq);
void jc_sb_append_chars_range(int64_t v, int64_t arr, int32_t off, int32_t len);
int64_t jc_sb_substring(int64_t v, int32_t start, int32_t end);
int64_t jc_sb_substring_from(int64_t v, int32_t start);
void jc_sb_insert_obj(int64_t v, int32_t at, int64_t obj);
void jc_sb_replace_range(int64_t v, int32_t start, int32_t end, int64_t s);
void jc_sb_set_length(int64_t v, int32_t n);
void jc_sb_append_chars(int64_t v, int64_t arr);
int64_t jc_arrays_as_list(int64_t arr);
int64_t jc_arrays_copy_of(int64_t arr, int32_t newLen);
int64_t jc_arrays_copy_of_range(int64_t arr, int32_t from, int32_t to);
int64_t jc_arrays_to_string_obj(int64_t arr);
int64_t jc_arrays_to_string_int(int64_t arr);
int64_t jc_arrays_to_string_long(int64_t arr);
int64_t jc_arrays_to_string_char(int64_t arr);
int64_t jc_arrays_to_string_byte(int64_t arr);
int64_t jc_arrays_to_string_short(int64_t arr);
int64_t jc_arrays_to_string_boolean(int64_t arr);
int64_t jc_arrays_to_string_double(int64_t arr);
int64_t jc_arrays_to_string_float(int64_t arr);
int64_t jc_collections_min(int64_t l);
int64_t jc_collections_max(int64_t l);
int64_t jc_collections_min_cmp(int64_t l, int64_t cmp);
int64_t jc_collections_max_cmp(int64_t l, int64_t cmp);
int32_t jc_math_floorMod_i(int32_t a, int32_t b);
int64_t jc_math_floorMod_l(int64_t a, int64_t b);
int32_t jc_math_floorDiv_i(int32_t a, int32_t b);
int32_t jc_math_addExact_i(int32_t a, int32_t b);
int32_t jc_math_multiplyExact_i(int32_t a, int32_t b);
int32_t jc_math_toIntExact(int64_t v);
int32_t jc_math_sum_i(int32_t a, int32_t b);
int64_t jc_math_sum_l(int64_t a, int64_t b);
int64_t jc_optional_empty(void);
int64_t jc_optional_of(int64_t v);
int64_t jc_optional_of_nullable(int64_t v);
int32_t jc_optional_isPresent(int64_t o);
int32_t jc_optional_isEmpty(int64_t o);
int64_t jc_optional_get(int64_t o);
int64_t jc_optional_orElse(int64_t o, int64_t other);
int64_t jc_optional_orElseGet(int64_t o, int64_t supplier);
void jc_optional_ifPresent(int64_t o, int64_t consumer);
int64_t jc_optional_toString(int64_t o);
int64_t jc_string_split(int64_t s, int64_t re);
int32_t jc_string_matches(int64_t s, int64_t re);
int64_t jc_string_replaceAll(int64_t s, int64_t re, int64_t repl);
int64_t jc_string_replaceFirst(int64_t s, int64_t re, int64_t repl);
int32_t jc_string_contains(int64_t s, int64_t sub);
int32_t jc_string_lastIndexOf_char(int64_t s, int32_t ch);
int32_t jc_string_lastIndexOf_str(int64_t s, int64_t sub);
int64_t jc_string_repeat(int64_t s, int32_t n);
int64_t jc_string_join_array(int64_t sep, int64_t arr);
int64_t jc_string_join_list(int64_t sep, int64_t list);
int64_t jc_string_from_chars_range(int64_t arr, int32_t off, int32_t count);
int32_t jc_int_compare(int32_t a, int32_t b);
int32_t jc_long_compare(int64_t a, int64_t b);
int32_t jc_char_compare(int32_t a, int32_t b);
int32_t jc_boolean_parse(int64_t s);
int64_t jc_boolean_valueOf(int64_t s);
int64_t jc_map_keySet(int64_t m);
int64_t jc_set_iterator(int64_t s);
int64_t jc_collections_newSetFromMap(int64_t m);
int32_t jc_set_add(int64_t s, int64_t v);
int32_t jc_set_remove(int64_t s, int64_t v);
void jc_hashset_init(int64_t o);
void jc_hashset_init_cap(int64_t o, int32_t cap);
void jc_hashset_init_coll(int64_t o, int64_t coll);
int32_t jc_set_addAll(int64_t o, int64_t coll);
void jc_set_clear(int64_t o);
int32_t jc_set_size(int64_t s);
int32_t jc_set_contains(int64_t s, int64_t v);
int32_t jc_iter_hasNext(int64_t o);
int64_t jc_iter_next(int64_t o);
void jc_iter_remove(int64_t o);

int32_t jc_number_int(int64_t o);
int64_t jc_number_long(int64_t o);
int64_t jc_number_double(int64_t o);
int64_t jc_number_float(int64_t o);
int64_t jc_class_getSuperclass(int64_t k);
int64_t jc_class_getComponentType(int64_t k);
int32_t jc_class_isArray(jc_class *k);
int32_t jc_modifier_isStatic(int32_t m);
int32_t jc_modifier_isPublic(int32_t m);
int32_t jc_modifier_isTransient(int32_t m);
void jc_unsupported_method(const char *name);
int64_t jc_unsupported_obj(void);
int64_t jc_null_obj(void);
int32_t jc_unsupported_int(void);
int64_t jc_bigdec_double(int64_t o);
void jc_unsupported_void(void);
int64_t jc_reflect_array_get(int64_t arr, int32_t idx);
void jc_reflect_array_set(int64_t arr, int32_t idx, int64_t v);

/* enums */
void jc_enum_init(int64_t e, int64_t name, int32_t ordinal);
int64_t jc_enum_name(int64_t e);
int32_t jc_enum_ordinal(int64_t e);
int32_t jc_enum_compareTo(int64_t a, int64_t b);

/* characters */
int32_t jc_char_isDigit(int32_t c);
int32_t jc_char_isLetter(int32_t c);
int32_t jc_char_isLetterOrDigit(int32_t c);
int32_t jc_char_isWhitespace(int32_t c);
int32_t jc_char_isSpaceChar(int32_t c);
int32_t jc_char_isUpperCase(int32_t c);
int32_t jc_char_isLowerCase(int32_t c);
int32_t jc_char_isAlphabetic(int32_t c);
int32_t jc_char_isJavaIdentifierStart(int32_t c);
int32_t jc_char_isJavaIdentifierPart(int32_t c);
int32_t jc_char_toUpperCase(int32_t c);
int32_t jc_char_toLowerCase(int32_t c);
int64_t jc_str_chars(int64_t s);
int64_t jc_str_code_points(int64_t s);
int32_t jc_str_isBlank(int64_t s);
int64_t jc_str_strip(int64_t s);
int64_t jc_str_strip_leading(int64_t s);
int64_t jc_str_strip_trailing(int64_t s);
int64_t jc_str_repeat(int64_t s, int32_t n);
int64_t jc_str_lines(int64_t s);
int32_t jc_str_codePointAt(int64_t s, int32_t i);

/* boxed primitives */
int64_t jc_box(jc_class *k, int64_t v);
void jc_box_init(int64_t o, int64_t v);
int64_t jc_unbox(int64_t o);
int64_t jc_box_true(void);
int64_t jc_box_false(void);
int64_t jc_box_to_string(int64_t o);
int32_t jc_box_isnan(int64_t o);
int32_t jc_box_isinfinite(int64_t o);
int32_t jc_box_hashCode(int64_t o);
int32_t jc_box_equals(int64_t a, int64_t b);

/* Object methods */
int32_t jc_obj_hashCode(int64_t o);
int32_t jc_obj_equals(int64_t a, int64_t b);
int64_t jc_obj_toString(int64_t o);
int64_t jc_obj_class(int64_t o);
int64_t jc_obj_toString(int64_t o);

/* exceptions */
void jc_throw(int64_t obj);
void jc_throw_null(void);
void jc_throw_aioobe(void);
void jc_throw_arith(void);
void jc_throw_classcast(void);
void jc_throw_negarr(void);
int64_t jc_pending(void);
int64_t jc_take_pending(void);
void jc_throwable_init(int64_t obj, int64_t msg);
void jc_throwable_init_obj(int64_t obj, int64_t detail);
void jc_throwable_init_cause(int64_t obj, int64_t msg, int64_t cause);
void jc_throwable_init_cause_only(int64_t obj, int64_t cause);
void jc_eie_init_cause(int64_t obj, int64_t cause);
int64_t jc_throwable_getMessage(int64_t obj);
int64_t jc_throwable_getCause(int64_t obj);
int64_t jc_throwable_initCause(int64_t obj, int64_t cause);
int64_t jc_throwable_fillInStackTrace(int64_t obj);
int64_t jc_throwable_fillInStackTraceVirtual(int64_t obj);
void jc_print_stack_trace(int64_t obj);

/* setjmp based handler frames, driven by generated code */
void *jc_frame_push(void);
void jc_frame_arm(void);
void jc_frame_meta(const char *cls, const char *method);
void jc_frame_source(const char *file);
void jc_set_pc_line(int32_t pc, int32_t line);
void jc_enable_traces(void);
int64_t jc_throwable_getStackTrace(int64_t o);
void jc_throwable_addSuppressed(int64_t o, int64_t other);
int64_t jc_throwable_getSuppressed(int64_t o);
int64_t jc_ste_class(int64_t o);
int64_t jc_ste_method(int64_t o);
int64_t jc_ste_file(int64_t o);
int32_t jc_ste_line(int64_t o);
int64_t jc_ste_toString(int64_t o);
void jc_frame_pop(void);
void jc_set_pc(int32_t pc);
int32_t jc_get_pc(void);
void jc_rethrow(void);
int64_t jc_catch_call1(void *fn, int64_t a);
int64_t jc_catch_call3(void *fn, int64_t a, int64_t b, int64_t c);
void jc_print_uncaught(int64_t thread, int64_t exc);

/* implementation helpers (not part of the ABI used by generated code) */
void jc_throw_class(jc_class *k, const char *msg);
void *jc_open_file_for_read(int64_t path);
void *jc_open_file_for_write(int64_t path, int32_t append);
void *jc_stream_file(int64_t stream);

/* threads and monitors */
typedef struct jc_run_entry {
  jc_class *klass;
  void *fn;
} jc_run_entry;

void jc_register_run_entries(jc_run_entry *entries, int32_t count);
void jc_monitor_enter(int64_t o);
int32_t jc_monitor_tryenter(int64_t o);
int32_t jc_monitor_owned_by_current(int64_t o);
void jc_monitor_exit(int64_t o);
void jc_monitor_wait(int64_t o, int64_t millis);
void jc_monitor_wait2(int64_t o, int64_t millis, int32_t nanos);
void jc_monitor_notify(int64_t o, int32_t all);
void jc_thread_init(int64_t o);
void jc_thread_init_r(int64_t o, int64_t runnable);
void jc_thread_init_name(int64_t o, int64_t name);
void jc_thread_init_rn(int64_t o, int64_t runnable, int64_t name);
void jc_thread_init_ex(int64_t o, int64_t group, int64_t runnable, int64_t name);
void jc_thread_init_ex_stack(int64_t o, int64_t group, int64_t runnable, int64_t name, int64_t stack_size);
void jc_thread_init_group_name(int64_t o, int64_t group, int64_t name);
void jc_thread_start(int64_t o);
void jc_thread_join(int64_t o);
void jc_thread_join_ms(int64_t o, int64_t millis);
void jc_thread_join_nanos(int64_t o, int64_t millis, int32_t nanos);
void jc_thread_sleep(int64_t millis);
void jc_thread_sleep2(int64_t millis, int32_t nanos);
int64_t jc_thread_current(void);
int64_t jc_thread_getName(int64_t o);
void jc_thread_setName(int64_t o, int64_t name);
int64_t jc_thread_toString(int64_t o);
int32_t jc_thread_isAlive(int64_t o);
void jc_thread_interrupt(int64_t o);
int32_t jc_thread_isInterrupted(int64_t o);
int32_t jc_thread_interrupted_clear(void);
int64_t jc_thread_id(int64_t o);
void jc_thread_yield(void);
void jc_thread_setDaemon(int64_t o, int32_t v);
int32_t jc_thread_isDaemon(int64_t o);
void jc_thread_noop(int64_t o);
void jc_thread_setDefaultUncaughtExceptionHandler(int64_t h);
int64_t jc_thread_getDefaultUncaughtExceptionHandler(void);
void jc_thread_setUncaughtExceptionHandler(int64_t o, int64_t h);
int64_t jc_thread_getUncaughtExceptionHandler(int64_t o);
void jc_thread_run_hook(int64_t o);
int32_t jc_thread_wasStarted(int64_t o);
int32_t jc_thread_priority(int64_t o);
void jc_thread_setPriority(int64_t o, int32_t p);
int64_t jc_thread_getThreadGroup(int64_t o);
void jc_thread_setContextClassLoader(int64_t o, int64_t loader);
int64_t jc_thread_getContextClassLoader(int64_t o);
void jc_thread_dispatch_uncaught(int64_t thread_obj, int64_t exc);
void jc_thread_shutdown(void);
int32_t jc_thread_wait_readable(int32_t fd);
int32_t jc_thread_holds_lock(int64_t o);

/* ThreadGroup */
void jc_threadgroup_init_name(int64_t o, int64_t name);
void jc_threadgroup_init(int64_t o, int64_t parent, int64_t name);
int64_t jc_threadgroup_getName(int64_t o);
int64_t jc_threadgroup_getParent(int64_t o);
int32_t jc_threadgroup_activeCount(int64_t o);
int32_t jc_threadgroup_enumerate(int64_t o, int64_t arr, int32_t recurse);
int32_t jc_threadgroup_isDaemon(int64_t o);
void jc_threadgroup_setDaemon(int64_t o, int32_t v);
void jc_threadgroup_destroy(int64_t o);
int32_t jc_threadgroup_parentOf(int64_t o, int64_t child);
int32_t jc_threadgroup_getMaxPriority(int64_t o);
void jc_threadgroup_setMaxPriority(int64_t o, int32_t p);
void jc_threadgroup_uncaughtException(int64_t o, int64_t thread, int64_t exc);
int64_t jc_threadgroup_toString(int64_t o);
void jc_threadgroup_interrupt(int64_t o);
void jc_io_wait_file(void *fp);

/* atomics, locks, ThreadLocal, TimeUnit, ConcurrentHashMap */
int64_t jc_atomic_get(int64_t o);
void jc_atomic_set(int64_t o, int64_t v);
int64_t jc_atomic_getAndSet(int64_t o, int64_t v);
int32_t jc_atomic_compareAndSet(int64_t o, int64_t expect, int64_t update);
int64_t jc_atomic_addAndGet(int64_t o, int64_t delta);
int64_t jc_atomic_getAndAdd(int64_t o, int64_t delta);
int64_t jc_atomic_incrementAndGet(int64_t o);
int64_t jc_atomic_getAndIncrement(int64_t o);
int64_t jc_atomic_decrementAndGet(int64_t o);
void jc_lock_init(int64_t o);
void jc_rwlock_init(int64_t o);
int64_t jc_rwlock_readLock(int64_t o);
int64_t jc_rwlock_writeLock(int64_t o);
int64_t jc_cf_supply_async(int64_t supplier, int64_t executor);
int64_t jc_cf_run_async(int64_t runnable, int64_t executor);
int64_t jc_cf_completed(int64_t value);
int32_t jc_cf_complete(int64_t cf, int64_t value);
int64_t jc_cf_join(int64_t cf);
int32_t jc_cf_isDone(int64_t cf);
int64_t jc_cf_thenApply(int64_t cf, int64_t fn);
int64_t jc_cf_thenAccept(int64_t cf, int64_t cons);
int64_t jc_cf_thenRun(int64_t cf, int64_t runnable);
int64_t jc_cf_thenCompose(int64_t cf, int64_t fn);
void jc_cf_init(int64_t o);
int64_t jc_cf_exceptionally(int64_t cf, int64_t fn);
int64_t jc_cf_handle(int64_t cf, int64_t fn);
int64_t jc_cf_whenComplete(int64_t cf, int64_t fn);
int32_t jc_cf_completeExceptionally(int64_t cf, int64_t err);
int32_t jc_cf_completedExceptionally(int64_t cf);
int32_t jc_clq_add(int64_t q, int64_t v);
int64_t jc_clq_poll(int64_t q);
int64_t jc_clq_peek(int64_t q);
int32_t jc_clq_size(int64_t q);
int32_t jc_clq_isEmpty(int64_t q);
int32_t jc_clq_contains(int64_t q, int64_t v);
int32_t jc_clq_remove_obj(int64_t q, int64_t v);
void jc_clq_clear(int64_t q);
int64_t jc_clq_iterator(int64_t q);
int64_t jc_clq_to_string(int64_t q);
void jc_lock_lock(int64_t o);
void jc_lock_unlock(int64_t o);
int32_t jc_lock_tryLock(int64_t o);
int32_t jc_lock_isHeldByCurrent(int64_t o);
void jc_tls_init(int64_t o);
void jc_tls_init_supplier(int64_t o, int64_t supplier);
int64_t jc_tls_with(int64_t supplier);
int64_t jc_tls_get(int64_t o);
void jc_tls_set(int64_t o, int64_t v);
void jc_tls_remove(int64_t o);
int64_t jc_timeunit_of(int32_t ordinal);
int64_t jc_timeunit_toMillis(int64_t unit, int64_t value);
int64_t jc_future_get_unit(int64_t future, int64_t value, int64_t unit);
int32_t jc_latch_await_unit(int64_t latch, int64_t value, int64_t unit);
int64_t jc_chm_put(int64_t m, int64_t k, int64_t v);
int64_t jc_chm_get(int64_t m, int64_t k);
int64_t jc_chm_putIfAbsent(int64_t m, int64_t k, int64_t v);
int64_t jc_chm_remove(int64_t m, int64_t k);
int32_t jc_chm_contains(int64_t m, int64_t k);
int32_t jc_chm_size(int64_t m);
int32_t jc_chm_isEmpty(int64_t m);
void jc_chm_clear(int64_t m);
int64_t jc_chm_getOrDefault(int64_t m, int64_t k, int64_t d);
int64_t jc_chm_replace_kv(int64_t m, int64_t k, int64_t v);
int32_t jc_chm_replace_kvv(int64_t m, int64_t k, int64_t expect, int64_t v);
int32_t jc_chm_remove_kv(int64_t m, int64_t k, int64_t v);
int64_t jc_chm_computeIfAbsent(int64_t m, int64_t k, int64_t fn);
int64_t jc_chm_computeIfPresent(int64_t m, int64_t k, int64_t fn);
int64_t jc_chm_compute(int64_t m, int64_t k, int64_t fn);
int64_t jc_chm_merge(int64_t m, int64_t k, int64_t v, int64_t fn);
int64_t jc_chm_keySet(int64_t m);
int64_t jc_chm_entrySet(int64_t m);
int64_t jc_chm_values(int64_t m);

/* runtime annotations */
typedef struct jc_annotation_entry jc_annotation_entry;
void jc_register_annotations(const jc_annotation_entry *entries, int32_t count);
int64_t jc_annotation_lookup(int32_t kind, int64_t owner, const char *member, int64_t anno);
int64_t jc_annotation_list(int32_t kind, int64_t owner, const char *member);
int64_t jc_class_getAnnotation(int64_t cls, int64_t anno);
int32_t jc_class_isAnnotationPresent(int64_t cls, int64_t anno);
int64_t jc_class_getAnnotations(int64_t cls);
int64_t jc_member_getAnnotation(int64_t member, int64_t anno);
int32_t jc_member_isAnnotationPresent(int64_t member, int64_t anno);
int64_t jc_member_getAnnotations(int64_t member);
int64_t jc_member_class(int64_t member);
int32_t jc_member_kind(int64_t member);
const char *jc_member_name_c(int64_t member);

/* dynamic proxies */
typedef struct jc_proxy_method jc_proxy_method;
void jc_register_proxy_methods(const jc_proxy_method *methods, int32_t count);
int64_t jc_proxy_new(int64_t handler);
int64_t jc_proxy_new_instance(int64_t loader, int64_t ifaces, int64_t handler);
int64_t jc_proxy_get_handler(int64_t proxy);
int32_t jc_proxy_is_proxy(int64_t cls);
int64_t jc_proxy_method_at(int32_t index);

/* java.net */
void jc_net_init(void);
int jc_net_connect(const char *host, int port);
int32_t jc_net_resolve(const char *host, char *buf, int32_t len);
int32_t jc_net_set_timeout(int fd, int32_t millis);
void jc_net_close_fd(int32_t fd);
int64_t jc_socket_new(void);
void jc_socket_init_host(int64_t socket, int64_t host, int32_t port);
int32_t jc_socket_getPort(int64_t socket);
int64_t jc_socket_getInputStream(int64_t socket);
int64_t jc_socket_getOutputStream(int64_t socket);
void jc_socket_setSoTimeout(int64_t socket, int32_t millis);
void jc_socket_close(int64_t socket);
int32_t jc_socket_isClosed(int64_t socket);
int64_t jc_serversocket_new(void);
void jc_serversocket_init(int64_t server, int32_t port, int32_t backlog);
int32_t jc_serversocket_getLocalPort(int64_t server);
int64_t jc_serversocket_accept(int64_t server);
void jc_serversocket_close(int64_t server);
int32_t jc_serversocket_isClosed(int64_t server);
void jc_serversocket_setSoTimeout(int64_t server, int32_t millis);

/* java.util.Scanner */
void jc_scanner_init_string(int64_t o, int64_t text);
void jc_scanner_init_stream(int64_t o, int64_t stream);
void jc_scanner_init_file(int64_t o, int64_t path);
void jc_scanner_useDelimiter(int64_t o, int64_t delim);
int32_t jc_scanner_hasNext(int64_t o);
int32_t jc_scanner_hasNextLine(int64_t o);
int64_t jc_scanner_next(int64_t o);
int64_t jc_scanner_nextLine(int64_t o);
int32_t jc_scanner_nextInt(int64_t o);
int64_t jc_scanner_nextLong(int64_t o);
int64_t jc_scanner_nextDouble(int64_t o);
int64_t jc_scanner_nextFloat(int64_t o);
int32_t jc_scanner_nextBoolean(int64_t o);
void jc_scanner_close(int64_t o);

/* Blocking queues */
void jc_bq_init(int64_t o, int32_t cap);
void jc_bq_put(int64_t o, int64_t v);
int32_t jc_bq_offer(int64_t o, int64_t v);
int32_t jc_bq_offer_timeout(int64_t o, int64_t v, int64_t millis);
int64_t jc_bq_take(int64_t o);
int64_t jc_bq_poll(int64_t o);
int64_t jc_bq_poll_timeout(int64_t o, int64_t millis);
int64_t jc_bq_peek(int64_t o);
int32_t jc_bq_size(int64_t o);
int32_t jc_bq_remaining(int64_t o);
int32_t jc_bq_isEmpty(int64_t o);
void jc_bq_clear(int64_t o);
int32_t jc_bq_contains(int64_t o, int64_t v);
int32_t jc_bq_remove(int64_t o, int64_t v);

/* PriorityBlockingQueue and SynchronousQueue */
int32_t jc_natural_compare(int64_t a, int64_t b);
void jc_pbq_init(int64_t o);
void jc_pbq_init_cap(int64_t o, int32_t cap);
void jc_pbq_init_cmp(int64_t o, int64_t cmp);
void jc_pbq_init_cap_cmp(int64_t o, int32_t cap, int64_t cmp);
void jc_pbq_add(int64_t o, int64_t v);
int64_t jc_pbq_take(int64_t o);
int64_t jc_pbq_poll(int64_t o);
int64_t jc_pbq_peek(int64_t o);
int32_t jc_pbq_size(int64_t o);
int32_t jc_pbq_isEmpty(int64_t o);
int64_t jc_pbq_comparator(int64_t o);
void jc_pbq_clear(int64_t o);
int32_t jc_pbq_contains(int64_t o, int64_t v);
int32_t jc_pbq_remove(int64_t o, int64_t v);
void jc_sq_init(int64_t o);
void jc_sq_put(int64_t o, int64_t v);
int64_t jc_sq_take(int64_t o);
int32_t jc_sq_offer(int64_t o, int64_t v);
int64_t jc_sq_poll(int64_t o);
int64_t jc_sq_peek(int64_t o);
int32_t jc_sq_size(int64_t o);
int32_t jc_sq_isEmpty(int64_t o);
void jc_sq_clear(int64_t o);

/* LinkedBlockingDeque */
void jc_dq_init(int64_t o, int32_t bound);
void jc_dq_putFirst(int64_t o, int64_t v);
void jc_dq_putLast(int64_t o, int64_t v);
int32_t jc_dq_offerFirst(int64_t o, int64_t v);
int32_t jc_dq_offerLast(int64_t o, int64_t v);
int64_t jc_dq_takeFirst(int64_t o);
int64_t jc_dq_takeLast(int64_t o);
int64_t jc_dq_pollFirst(int64_t o);
int64_t jc_dq_pollLast(int64_t o);
int64_t jc_dq_peekFirst(int64_t o);
int64_t jc_dq_peekLast(int64_t o);
int32_t jc_dq_size(int64_t o);
int32_t jc_dq_isEmpty(int64_t o);
int32_t jc_dq_remaining(int64_t o);
void jc_dq_clear(int64_t o);
int32_t jc_dq_contains(int64_t o, int64_t v);

/* Semaphore, CyclicBarrier and Condition */
void jc_sem_init(int64_t o, int32_t permits);
void jc_sem_acquire(int64_t o);
void jc_sem_acquire_n(int64_t o, int32_t n);
int32_t jc_sem_tryAcquire(int64_t o);
int32_t jc_sem_tryAcquire_timeout(int64_t o, int64_t millis);
void jc_sem_release(int64_t o);
void jc_sem_release_n(int64_t o, int32_t n);
int32_t jc_sem_available(int64_t o);
int32_t jc_sem_drain(int64_t o);
void jc_barrier_init(int64_t o, int32_t parties);
void jc_barrier_init_action(int64_t o, int32_t parties, int64_t action);
int32_t jc_barrier_await(int64_t o);
int32_t jc_barrier_parties(int64_t o);
int32_t jc_barrier_waiting(int64_t o);
void jc_barrier_reset(int64_t o);
int64_t jc_condition_new(int64_t lock);
void jc_condition_await(int64_t o);
int32_t jc_condition_await_timeout(int64_t o, int64_t millis);
void jc_condition_signal(int64_t o);
void jc_condition_signalAll(int64_t o);

/* java.util.zip checksums */
void jc_crc32_init(int64_t o);
void jc_crc32_reset(int64_t o);
void jc_crc32_update1(int64_t o, int32_t b);
void jc_crc32_update_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_crc32_value(int64_t o);
void jc_adler32_init(int64_t o);
void jc_adler32_reset(int64_t o);
void jc_adler32_update1(int64_t o, int32_t b);
void jc_adler32_update_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_adler32_value(int64_t o);
void jc_deflater_init(int64_t o);
void jc_deflater_init_level(int64_t o, int32_t level);
void jc_deflater_set_input(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_deflater_deflate(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_deflater_finished(int64_t o);
int32_t jc_deflater_needs_input(int64_t o);
int64_t jc_deflater_total_out(int64_t o);
void jc_deflater_finish(int64_t o);
void jc_deflater_reset(int64_t o);
void jc_deflater_end(int64_t o);
void jc_inflater_init(int64_t o);
void jc_inflater_set_input(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_inflater_inflate(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_inflater_finished(int64_t o);
int32_t jc_inflater_needs_input(int64_t o);
int64_t jc_inflater_total_out(int64_t o);
int32_t jc_inflater_remaining(int64_t o);
void jc_inflater_reset(int64_t o);
void jc_inflater_end(int64_t o);
int64_t jc_inflater_stream_init(int64_t o, int64_t stream);
int32_t jc_gzip_stream_init(int64_t o, int64_t stream);
int32_t jc_inflater_stream_read(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_inflater_stream_read1(int64_t o);
void jc_inflater_stream_close(int64_t o);
void jc_zent_init(int64_t o, int64_t name);
int64_t jc_zent_getName(int64_t o);
int64_t jc_zent_getSize(int64_t o);
int64_t jc_zent_getCompressedSize(int64_t o);
int64_t jc_zent_getCrc(int64_t o);
int32_t jc_zent_getMethod(int64_t o);
int32_t jc_zent_isDirectory(int64_t o);
void jc_zent_setMethod(int64_t o, int32_t m);
void jc_zent_setTime(int64_t o, int64_t t);
void jc_zent_setSize(int64_t o, int64_t s);
void jc_zent_setCrc(int64_t o, int64_t c);
void jc_zipout_init(int64_t o, int64_t out);
void jc_zipout_putNextEntry(int64_t o, int64_t entryObj);
void jc_zipout_write1(int64_t o, int32_t b);
void jc_zipout_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_zipout_closeEntry(int64_t o);
void jc_zipout_finish(int64_t o);
void jc_zipout_close(int64_t o);
int64_t jc_zipin_init(int64_t o, int64_t stream);
int64_t jc_zipin_getNextEntry(int64_t o);
int32_t jc_zipin_read1(int64_t o);
int32_t jc_zipin_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_zipin_closeEntry(int64_t o);
void jc_zipin_close(int64_t o);
void jc_zipfile_init(int64_t o, int64_t name);
void jc_zipfile_init_file(int64_t o, int64_t file);
int32_t jc_zipfile_size(int64_t o);
int64_t jc_zipfile_getName(int64_t o);
int64_t jc_zipfile_getEntry(int64_t o, int64_t name);
int64_t jc_zipfile_getInputStream(int64_t o, int64_t entryObj);
int64_t jc_zipfile_entries(int64_t o);
int32_t jc_enum_hasMore(int64_t o);
int64_t jc_enum_next(int64_t o);
void jc_zipfile_close(int64_t o);

/* java.util.Random */
void jc_random_init(int64_t o);
void jc_random_init_seed(int64_t o, int64_t seed);
void jc_random_setSeed(int64_t o, int64_t seed);
int32_t jc_random_nextInt(int64_t o);
int32_t jc_random_nextIntBound(int64_t o, int32_t bound);
int64_t jc_random_nextLong(int64_t o);
int32_t jc_random_nextBoolean(int64_t o);
int64_t jc_random_nextDouble(int64_t o);
int64_t jc_random_nextFloat(int64_t o);
int64_t jc_math_random(void);

/* java.io data streams */
void jc_baos_init(int64_t o);
void jc_baos_write1(int64_t o, int32_t v);
void jc_baos_write(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_baos_toByteArray(int64_t o);
int32_t jc_baos_size(int64_t o);
void jc_baos_reset(int64_t o);
int64_t jc_baos_to_string(int64_t o);
void jc_baos_writeTo(int64_t o, int64_t out);
void jc_bais_init(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_dos_init(int64_t o, int64_t out);
void jc_dos_write1(int64_t o, int32_t v);
void jc_dos_write(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_dos_writeShort(int64_t o, int32_t v);
void jc_dos_writeChar(int64_t o, int32_t v);
void jc_dos_writeInt(int64_t o, int32_t v);
void jc_dos_writeLong(int64_t o, int64_t v);
void jc_dos_writeFloat(int64_t o, int64_t bits);
void jc_dos_writeDouble(int64_t o, int64_t bits);
void jc_dos_writeBoolean(int64_t o, int32_t v);
void jc_dos_writeByte(int64_t o, int32_t v);
void jc_dos_writeUTF(int64_t o, int64_t s);
void jc_dos_flush(int64_t o);
int32_t jc_dos_size(int64_t o);
void jc_dos_close(int64_t o);
void jc_dis_init(int64_t o, int64_t in);
int32_t jc_dis_read1(int64_t o);
int32_t jc_dis_read(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_dis_readBoolean(int64_t o);
int32_t jc_dis_readByte(int64_t o);
int32_t jc_dis_readUnsignedByte(int64_t o);
int32_t jc_dis_readShort(int64_t o);
int32_t jc_dis_readUnsignedShort(int64_t o);
int32_t jc_dis_readChar(int64_t o);
int32_t jc_dis_readInt(int64_t o);
int64_t jc_dis_readLong(int64_t o);
int64_t jc_dis_readFloat(int64_t o);
int64_t jc_dis_readDouble(int64_t o);
void jc_dis_readFully(int64_t o, int64_t arr);
int64_t jc_dis_readUTF(int64_t o);
int32_t jc_dis_available(int64_t o);
int64_t jc_dis_skipBytes(int64_t o, int64_t n);
void jc_dis_close(int64_t o);
void jc_buffered_in_init(int64_t o, int64_t in);
void jc_buffered_out_init(int64_t o, int64_t out);

/* java.nio / Files / ByteBuffer / Base64 */
int64_t jc_charset(int32_t id);
int64_t jc_str_getbytes_cs(int64_t s, int64_t charset);
void jc_str_init_bytes_cs(int64_t o, int64_t arr, int64_t charset);
void jc_str_init_bytes_range(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_str_init_bytes_range_name(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t name);
void jc_str_init_bytes_range_cs(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t charset);
int64_t jc_charset_name(int64_t cs);
int64_t jc_paths_get(int64_t first, int64_t more);
int64_t jc_path_toString(int64_t path);
int64_t jc_path_toAbsolutePath(int64_t path);
int64_t jc_path_toFile(int64_t path);
int64_t jc_path_of_string(int64_t str);
int64_t jc_file_toPath(int64_t f);
int64_t jc_path_relativize(int64_t base, int64_t other);
int64_t jc_files_lines(int64_t path);
int64_t jc_files_list(int64_t path);
int64_t jc_files_walk(int64_t path);
int64_t jc_files_walk_depth(int64_t path, int32_t maxDepth);
int64_t jc_files_find(int64_t path, int32_t maxDepth, int64_t pred);
int64_t jc_files_find_opts(int64_t path, int32_t maxDepth, int64_t pred, int64_t opts);
int64_t jc_files_newInputStream(int64_t path);
int64_t jc_files_newOutputStream(int64_t path);
int64_t jc_fvr(int32_t kind);
int32_t jc_fvr_ordinal(int64_t o);
int64_t jc_attrs_new(int64_t size, int32_t dir);
int64_t jc_attrs_size(int64_t o);
int32_t jc_attrs_isDirectory(int64_t o);
int32_t jc_attrs_isRegularFile(int64_t o);
int64_t jc_files_walkFileTree(int64_t path, int64_t visitor);
void jc_raf_init(int64_t o, int64_t path, int64_t mode);
void jc_raf_init_file(int64_t o, int64_t file, int64_t mode);
int32_t jc_raf_read(int64_t o);
int32_t jc_raf_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_raf_read_fully(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_raf_write1(int64_t o, int32_t b);
void jc_raf_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_raf_seek(int64_t o, int64_t pos);
int64_t jc_raf_pos(int64_t o);
int64_t jc_raf_length(int64_t o);
void jc_raf_set_length(int64_t o, int64_t len);
void jc_raf_close(int64_t o);
int64_t jc_raf_getChannel(int64_t o);
int32_t jc_fc_read(int64_t o, int64_t bb);
int32_t jc_fc_write(int64_t o, int64_t bb);
int32_t jc_fc_read_at(int64_t o, int64_t bb, int64_t pos);
int32_t jc_fc_write_at(int64_t o, int64_t bb, int64_t pos);
int64_t jc_fc_size(int64_t o);
int64_t jc_fc_position(int64_t o);
int64_t jc_fc_position_set(int64_t o, int64_t pos);
int64_t jc_fc_truncate(int64_t o, int64_t len);
void jc_fc_force(int64_t o);
void jc_fc_close(int64_t o);
int64_t jc_path_getFileName(int64_t path);
int64_t jc_path_getParent(int64_t path);
int64_t jc_path_resolve_str(int64_t path, int64_t other);
int64_t jc_path_resolve_path(int64_t path, int64_t other);
int32_t jc_path_isAbsolute(int64_t path);
int64_t jc_path_toUri(int64_t path);
int64_t jc_files_readAllBytes(int64_t path);
int64_t jc_files_write(int64_t path, int64_t bytes);
int32_t jc_files_exists(int64_t path);
int32_t jc_files_notExists(int64_t path);
int32_t jc_files_isDirectory(int64_t path);
int32_t jc_files_isRegularFile(int64_t path);
int64_t jc_files_size(int64_t path);
int64_t jc_files_createDirectories(int64_t path);
int64_t jc_files_createFile(int64_t path);
void jc_files_delete(int64_t path);
int32_t jc_files_deleteIfExists(int64_t path);
int64_t jc_files_copy(int64_t from, int64_t to);
int64_t jc_files_move(int64_t from, int64_t to);
int64_t jc_files_readAllLines(int64_t path);
int64_t jc_files_newBufferedReader(int64_t path);
int64_t jc_files_newBufferedWriter(int64_t path);
int64_t jc_bb_allocate(int32_t n);
int64_t jc_bb_wrap(int64_t arr);
int64_t jc_bb_wrap_range(int64_t arr, int32_t off, int32_t len);
int64_t jc_bb_array(int64_t b);
int32_t jc_bb_arrayOffset(int64_t b);
int32_t jc_bb_capacity(int64_t b);
int32_t jc_bb_position(int64_t b);
int32_t jc_bb_limit(int64_t b);
int32_t jc_bb_remaining(int64_t b);
int32_t jc_bb_hasRemaining(int64_t b);
int64_t jc_bb_position_set(int64_t b, int32_t v);
int64_t jc_bb_limit_set(int64_t b, int32_t v);
int64_t jc_bb_flip(int64_t b);
int64_t jc_bb_clear(int64_t b);
int64_t jc_bb_rewind(int64_t b);
int64_t jc_bb_order(int64_t b, int32_t le);
int32_t jc_bb_get(int64_t b);
int64_t jc_bb_get_bytes(int64_t b, int64_t dst, int32_t off, int32_t len);
int64_t jc_bb_put_byte(int64_t b, int32_t v);
int64_t jc_bb_put_bytes(int64_t b, int64_t src, int32_t off, int32_t len);
int64_t jc_bb_put_buffer(int64_t b, int64_t src);
int32_t jc_bb_getShort(int64_t b);
int32_t jc_bb_getInt(int64_t b);
int64_t jc_bb_getLong(int64_t b);
int64_t jc_bb_getFloat(int64_t b);
int64_t jc_bb_getDouble(int64_t b);
int64_t jc_bb_putShort(int64_t b, int32_t v);
int64_t jc_bb_putInt(int64_t b, int32_t v);
int64_t jc_bb_putLong(int64_t b, int64_t v);
int64_t jc_bb_putFloat(int64_t b, int64_t bits);
int64_t jc_bb_putDouble(int64_t b, int64_t bits);
int64_t jc_base64_encoder(int32_t url);
int64_t jc_base64_decoder(int32_t url);
int64_t jc_base64_encode(int64_t enc, int64_t arr);
int64_t jc_base64_encodeString(int64_t enc, int64_t arr);
int64_t jc_base64_decode(int64_t dec, int64_t text);

/* java.net InetAddress / URL / HTTP client */
int64_t jc_inet_getByName(int64_t name);
int64_t jc_inet_getHostAddress(int64_t addr);
int64_t jc_inet_getHostName(int64_t addr);
int64_t jc_inet_getLocalHost(void);
int32_t jc_inet_isLoopback(int64_t addr);
int64_t jc_inet_toString(int64_t addr);
int64_t jc_socket_init_inet(int64_t sock, int64_t addr, int32_t port);
void jc_url_init(int64_t url, int64_t spec);
void jc_url_init_ctx(int64_t url, int64_t context, int64_t spec);
void jc_url_init_parts(int64_t url, int64_t proto, int64_t host, int32_t port, int64_t file);
void jc_url_init_parts3(int64_t url, int64_t proto, int64_t host, int64_t file);
int64_t jc_url_getProtocol(int64_t url);
int64_t jc_url_getHost(int64_t url);
int64_t jc_url_getFile(int64_t url);
int64_t jc_url_getPath(int64_t url);
int64_t jc_url_getQuery(int64_t url);
int64_t jc_url_getRef(int64_t url);
int64_t jc_url_getAuthority(int64_t url);
int32_t jc_url_getPort(int64_t url);
int32_t jc_url_getDefaultPort(int64_t url);
int64_t jc_url_toString(int64_t url);
int32_t jc_url_sameFile(int64_t a, int64_t b);
int32_t jc_url_equals(int64_t a, int64_t b);
int32_t jc_url_hashCode(int64_t url);
int64_t jc_url_openConnection(int64_t url);
int64_t jc_url_openConnectionProxy(int64_t url, int64_t proxy);
int64_t jc_url_openStream(int64_t url);
int64_t jc_url_getContent(int64_t url);
int64_t jc_proxy_type(int32_t type);
int64_t jc_proxy_no_proxy(void);
void jc_proxy_init(int64_t proxy, int64_t type, int64_t address);
int64_t jc_proxy_getType(int64_t proxy);
int64_t jc_proxy_address(int64_t proxy);
int64_t jc_proxy_toString(int64_t proxy);
void jc_isaddr_init_host(int64_t addr, int64_t host, int32_t port);
void jc_isaddr_init_inet(int64_t addr, int64_t inet, int32_t port);
void jc_isaddr_init_port(int64_t addr, int32_t port);
int64_t jc_isaddr_getHostString(int64_t addr);
int64_t jc_isaddr_getHostName(int64_t addr);
int32_t jc_isaddr_getPort(int64_t addr);
int64_t jc_isaddr_getAddress(int64_t addr);
int32_t jc_isaddr_isUnresolved(int64_t addr);
int64_t jc_isaddr_toString(int64_t addr);
void jc_conn_setRequestMethod(int64_t conn, int64_t method);
int64_t jc_conn_getRequestMethod(int64_t conn);
void jc_conn_setConnectTimeout(int64_t conn, int32_t millis);
int32_t jc_conn_getConnectTimeout(int64_t conn);
void jc_conn_setReadTimeout(int64_t conn, int32_t millis);
int32_t jc_conn_getReadTimeout(int64_t conn);
void jc_conn_connect(int64_t conn);
int32_t jc_conn_getResponseCode(int64_t conn);
int64_t jc_conn_getResponseMessage(int64_t conn);
int64_t jc_conn_getHeaderField(int64_t conn, int64_t name);
int32_t jc_conn_getHeaderFieldInt(int64_t conn, int64_t name, int32_t def);
int64_t jc_conn_getHeaderFieldLong(int64_t conn, int64_t name, int64_t def);
int64_t jc_conn_getHeaderFieldDate(int64_t conn, int64_t name, int64_t def);
int64_t jc_conn_getHeaderFieldKey(int64_t conn, int32_t n);
int64_t jc_conn_getHeaderFieldAt(int64_t conn, int32_t n);
int64_t jc_conn_getHeaderFields(int64_t conn);
int32_t jc_conn_getContentLength(int64_t conn);
int64_t jc_conn_getContentLengthLong(int64_t conn);
int64_t jc_conn_getContentType(int64_t conn);
int64_t jc_conn_getContentEncoding(int64_t conn);
int64_t jc_conn_getDate(int64_t conn);
int64_t jc_conn_getLastModified(int64_t conn);
int64_t jc_conn_getExpiration(int64_t conn);
int64_t jc_conn_getInputStream(int64_t conn);
int64_t jc_conn_getErrorStream(int64_t conn);
int64_t jc_conn_getURL(int64_t conn);
int64_t jc_conn_getContent(int64_t conn);
int64_t jc_conn_getPermission(int64_t conn);
void jc_conn_disconnect(int64_t conn);
void jc_conn_setRequestProperty(int64_t conn, int64_t name, int64_t value);
void jc_conn_addRequestProperty(int64_t conn, int64_t name, int64_t value);
int64_t jc_conn_getRequestProperty(int64_t conn, int64_t name);
int64_t jc_conn_getRequestProperties(int64_t conn);
void jc_conn_setDoOutput(int64_t conn, int32_t flag);
int32_t jc_conn_getDoOutput(int64_t conn);
void jc_conn_setDoInput(int64_t conn, int32_t flag);
int32_t jc_conn_getDoInput(int64_t conn);
int64_t jc_conn_getOutputStream(int64_t conn);
void jc_conn_setFollowRedirects(int64_t conn, int32_t flag);
int32_t jc_conn_getFollowRedirects(int64_t conn);
void jc_http_setFollowRedirects(int32_t flag);
int32_t jc_http_getFollowRedirects(void);
void jc_conn_setFixedLength(int64_t conn, int32_t len);
void jc_conn_setFixedLengthLong(int64_t conn, int64_t len);
void jc_conn_setChunkedStreamingMode(int64_t conn, int32_t chunk);
int32_t jc_conn_usingProxy(int64_t conn);
void jc_conn_setUseCaches(int64_t conn, int32_t flag);
int32_t jc_conn_getUseCaches(int64_t conn);
void jc_http_setDefaultUseCaches(int32_t flag);
int32_t jc_http_getDefaultUseCaches(void);
void jc_conn_setAllowUserInteraction(int64_t conn, int32_t flag);
int32_t jc_conn_getAllowUserInteraction(int64_t conn);
int32_t jc_http_getDefaultAllowUserInteraction(void);
void jc_http_setDefaultAllowUserInteraction(int32_t flag);
void jc_conn_setIfModifiedSince(int64_t conn, int64_t millis);
int64_t jc_conn_getIfModifiedSince(int64_t conn);

/* java.util.concurrent subset */
int64_t jc_exec_new_fixed(int32_t n);
int64_t jc_exec_new_single(void);
int64_t jc_exec_new_cached(void);
int64_t jc_exec_new_work_stealing(void);
void jc_exec_execute(int64_t executor, int64_t runnable);
int64_t jc_exec_submit(int64_t executor, int64_t callable);
int64_t jc_exec_submit_runnable(int64_t executor, int64_t runnable);
void jc_exec_shutdown(int64_t executor);
void jc_exec_shutdown_now(int64_t executor);
int64_t jc_exec_shutdown_now_list(int64_t executor);
int32_t jc_exec_isShutdown(int64_t executor);
int64_t jc_future_get(int64_t future);
int64_t jc_future_get_timeout(int64_t future, int64_t millis);
int32_t jc_future_isDone(int64_t future);
int32_t jc_future_completedExceptionally(int64_t future);
int32_t jc_future_cancel(int64_t future, int32_t interrupt);
void jc_latch_new(int64_t latch, int32_t count);
void jc_latch_countDown(int64_t latch);
void jc_latch_await(int64_t latch);
int32_t jc_latch_await_timeout(int64_t latch, int64_t millis);
int64_t jc_latch_getCount(int64_t latch);

/* classpath resources and ServiceLoader */
typedef struct jc_resource jc_resource;
void jc_register_resources(const jc_resource *res, int32_t count);
const char *jc_find_resource(const char *name, int32_t *len);
int32_t jc_resource_exists(int64_t name);
int64_t jc_resource_bytes(int64_t name);
int64_t jc_resource_stream(int64_t name);
int64_t jc_class_resource_stream(int64_t cls, int64_t name);
int64_t jc_classloader_getSystem(void);
int64_t jc_classloader_resource_stream(int64_t loader, int64_t name);
int64_t jc_service_load(int64_t iface);
int64_t jc_service_load_loader(int64_t iface, int64_t loader);
int64_t jc_service_iterator(int64_t service);
int64_t jc_service_stream(int64_t service);
void jc_props_init(int64_t o);
void jc_props_init_defaults(int64_t o, int64_t defaults);
void jc_props_load_stream(int64_t o, int64_t stream);
int64_t jc_props_get(int64_t o, int64_t key);
int64_t jc_props_get_or(int64_t o, int64_t key, int64_t def);
int64_t jc_props_set(int64_t o, int64_t key, int64_t value);
int64_t jc_props_names(int64_t o);
int32_t jc_props_size(int64_t o);

/* reflection subset */
typedef struct jc_reflect_class jc_reflect_class;
void jc_register_reflection(const jc_reflect_class *classes, int32_t count);
int64_t jc_reflect_forName(int64_t name);
int64_t jc_reflect_forName_init(int64_t name, int32_t initialize, int64_t loader);
int64_t jc_reflect_getDeclaredMethod(int64_t cls, int64_t name, int64_t params);
int64_t jc_reflect_getMethod(int64_t cls, int64_t name, int64_t params);
int64_t jc_reflect_getDeclaredConstructor(int64_t cls, int64_t params);
int64_t jc_reflect_getDeclaredMethods(int64_t cls);
int64_t jc_reflect_getConstructors(int64_t cls);
int64_t jc_reflect_getDeclaredConstructors(int64_t cls);
int64_t jc_reflect_getDeclaredField(int64_t cls, int64_t name);
int64_t jc_reflect_getField(int64_t cls, int64_t name);
int32_t jc_reflect_field_int(int64_t field, int64_t receiver);
int64_t jc_reflect_field_long(int64_t field, int64_t receiver);
int32_t jc_reflect_field_bool(int64_t field, int64_t receiver);
void jc_reflect_field_set_int(int64_t field, int64_t receiver, int32_t v);
void jc_reflect_field_set_long(int64_t field, int64_t receiver, int64_t v);
void jc_reflect_field_set_bool(int64_t field, int64_t receiver, int32_t v);
int64_t jc_reflect_getDeclaredFields(int64_t cls);
int64_t jc_reflect_method_invoke(int64_t method, int64_t receiver, int64_t args);
int64_t jc_reflect_constructor_newInstance(int64_t ctor, int64_t args);
int64_t jc_reflect_class_newInstance(int64_t cls);
int64_t jc_reflect_field_get(int64_t field, int64_t receiver);
int32_t jc_reflect_call_close(int64_t obj);
void jc_reflect_field_set(int64_t field, int64_t receiver, int64_t value);
int32_t jc_modifier_isPrivate(int32_t m);
int32_t jc_modifier_isProtected(int32_t m);
int32_t jc_modifier_isFinal(int32_t m);
int32_t jc_modifier_isSynchronized(int32_t m);
int32_t jc_modifier_isVolatile(int32_t m);
int32_t jc_modifier_isNative(int32_t m);
int32_t jc_modifier_isInterface(int32_t m);
int32_t jc_modifier_isAbstract(int32_t m);
int64_t jc_reflect_member_name(int64_t member);
int32_t jc_reflect_member_modifiers(int64_t member);
int64_t jc_reflect_member_type(int64_t member);
int64_t jc_reflect_member_params(int64_t member);
int32_t jc_reflect_member_param_count(int64_t member);
int32_t jc_class_isPrimitive(int64_t cls);
int64_t jc_array_newInstance(int64_t cls, int32_t len);
int64_t jc_array_get(int64_t arr, int32_t idx);
void jc_array_set(int64_t arr, int32_t idx, int64_t v);
int64_t jc_class_getSimpleName(int64_t cls);
int32_t jc_class_getModifiers(int64_t cls);
int32_t jc_class_isSynthetic(int64_t cls);
int32_t jc_class_isInterface(int64_t cls);
int32_t jc_class_isEnum(int64_t cls);
int32_t jc_class_isAnnotation(int64_t cls);
int32_t jc_class_isMemberClass(int64_t cls);
int32_t jc_class_isLocalClass(int64_t cls);
int32_t jc_class_isAnonymousClass(int64_t cls);
int64_t jc_class_getEnclosingClass(int64_t cls);
int64_t jc_class_getDeclaredClasses(int64_t cls);
int64_t jc_class_getClasses(int64_t cls);
int64_t jc_class_getDeclaringClass(int64_t cls);
int64_t jc_class_getNestHost(int64_t cls);
int64_t jc_class_getNestMembers(int64_t cls);
int32_t jc_class_isNestmateOf(int64_t cls, int64_t other);
int64_t jc_reflect_getEnclosingMethod(int64_t cls);
int64_t jc_reflect_getEnclosingConstructor(int64_t cls);
int32_t jc_reflect_member_isBridge(int64_t member);
int32_t jc_reflect_member_isSynthetic(int64_t member);
int32_t jc_reflect_member_isVarArgs(int64_t member);
int32_t jc_reflect_member_isDefault(int64_t member);
int32_t jc_reflect_member_isEnumConstant(int64_t member);
void jc_reflect_setAccessible(int64_t member, int32_t flag);
int32_t jc_reflect_isAccessible(int64_t member);
int32_t jc_reflect_trySetAccessible(int64_t member);
int64_t jc_reflect_method_invoke_caller(int64_t method, int64_t receiver, int64_t args, jc_class *caller);
int64_t jc_reflect_constructor_newInstance_caller(int64_t ctor, int64_t args, jc_class *caller);
int64_t jc_reflect_class_newInstance_caller(int64_t cls, jc_class *caller);
int64_t jc_reflect_field_get_caller(int64_t field, int64_t receiver, jc_class *caller);
int32_t jc_reflect_field_int_caller(int64_t field, int64_t receiver, jc_class *caller);
int64_t jc_reflect_field_long_caller(int64_t field, int64_t receiver, jc_class *caller);
int32_t jc_reflect_field_bool_caller(int64_t field, int64_t receiver, jc_class *caller);
void jc_reflect_field_set_caller(int64_t field, int64_t receiver, int64_t value, jc_class *caller);
void jc_reflect_field_set_int_caller(int64_t field, int64_t receiver, int32_t v, jc_class *caller);
void jc_reflect_field_set_long_caller(int64_t field, int64_t receiver, int64_t v, jc_class *caller);
void jc_reflect_field_set_bool_caller(int64_t field, int64_t receiver, int32_t v, jc_class *caller);

/* java.time subset */
int64_t jc_localdate_now(void);
int64_t jc_localdate_of(int32_t y, int32_t m, int32_t d);
int64_t jc_localdate_of_epoch(int64_t epochDay);
int64_t jc_localdate_parse(int64_t text);
int64_t jc_localdate_toEpochDay(int64_t o);
int32_t jc_localdate_getYear(int64_t o);
int32_t jc_localdate_getMonthValue(int64_t o);
int32_t jc_localdate_getDayOfMonth(int64_t o);
int32_t jc_localdate_getDayOfYear(int64_t o);
int32_t jc_localdate_getDayOfWeek(int64_t o);
int64_t jc_localdate_getMonth(int64_t o);
int64_t jc_localdate_getDayOfWeekEnum(int64_t o);
int32_t jc_localdate_lengthOfMonth(int64_t o);
int32_t jc_localdate_isLeapYear(int64_t o);
int64_t jc_localdate_plusDays(int64_t o, int64_t n);
int64_t jc_zoneoffset_utc(void);
int64_t jc_zone_system_default(void);
int64_t jc_zone_id_of(int64_t text);
int64_t jc_zoneoffset_of(int64_t text);
int64_t jc_zoneoffset_of_hours(int32_t hours);
int64_t jc_zoneoffset_of_hours_minutes(int32_t hours, int32_t minutes);
int32_t jc_zone_get_offset(int64_t o);
int64_t jc_zone_get_id(int64_t o);
int32_t jc_zone_equal(int64_t a, int64_t b);
int64_t jc_zoned_of_lt(int64_t ldt, int64_t zone);
int64_t jc_zoned_of_date_time(int64_t date, int64_t time, int64_t zone);
int64_t jc_zoned_of_instant(int64_t instant, int64_t zone);
int64_t jc_localdatetime_at_zone(int64_t ldt, int64_t zone);
int64_t jc_zoned_to_local_date(int64_t o);
int64_t jc_zoned_to_local_time(int64_t o);
int64_t jc_zoned_to_local_datetime(int64_t o);
int64_t jc_zoned_get_offset(int64_t o);
int64_t jc_zoned_get_zone(int64_t o);
int32_t jc_zoned_get_year(int64_t o);
int32_t jc_zoned_get_month(int64_t o);
int32_t jc_zoned_get_day(int64_t o);
int32_t jc_zoned_get_hour(int64_t o);
int32_t jc_zoned_get_minute(int64_t o);
int32_t jc_zoned_get_second(int64_t o);
int64_t jc_zoned_to_instant(int64_t o);
int64_t jc_zoned_to_epoch_second(int64_t o);
int64_t jc_zoned_with_zone_same_instant(int64_t o, int64_t zone);
int64_t jc_zoned_plus_days(int64_t o, int64_t n);
int64_t jc_zoned_plus_hours(int64_t o, int64_t n);
int64_t jc_zoned_plus_months(int64_t o, int64_t n);
int64_t jc_zoned_toString(int64_t o);
int64_t jc_yearmonth_of(int32_t y, int32_t m);
int32_t jc_yearmonth_getYear(int64_t o);
int32_t jc_yearmonth_getMonthValue(int64_t o);
int64_t jc_yearmonth_getMonth(int64_t o);
int32_t jc_yearmonth_lengthOfMonth(int64_t o);
int32_t jc_yearmonth_isLeapYear(int64_t o);
int64_t jc_yearmonth_atDay(int64_t o, int32_t day);
int64_t jc_yearmonth_atEndOfMonth(int64_t o);
int64_t jc_yearmonth_plusYears(int64_t o, int64_t n);
int64_t jc_yearmonth_plusMonths(int64_t o, int64_t n);
int64_t jc_yearmonth_minusYears(int64_t o, int64_t n);
int64_t jc_yearmonth_minusMonths(int64_t o, int64_t n);
int32_t jc_yearmonth_compareTo(int64_t o, int64_t other);
int32_t jc_yearmonth_isBefore(int64_t o, int64_t other);
int32_t jc_yearmonth_isAfter(int64_t o, int64_t other);
int64_t jc_yearmonth_toString(int64_t o);
int64_t jc_monthday_of(int32_t m, int32_t d);
int64_t jc_monthday_of_month(int64_t month, int32_t day);
int64_t jc_yearmonth_of_month(int32_t year, int64_t month);
int32_t jc_monthday_getMonthValue(int64_t o);
int32_t jc_monthday_getDayOfMonth(int64_t o);
int64_t jc_monthday_getMonth(int64_t o);
int64_t jc_monthday_atYear(int64_t o, int32_t year);
int32_t jc_monthday_isValidYear(int64_t o, int32_t year);
int32_t jc_monthday_compareTo(int64_t o, int64_t other);
int64_t jc_monthday_toString(int64_t o);
int64_t jc_period_of(int32_t y, int32_t m, int32_t d);
int64_t jc_period_zero(void);
int64_t jc_period_of_years(int32_t y);
int64_t jc_period_of_months(int32_t m);
int64_t jc_period_of_weeks(int32_t w);
int64_t jc_period_of_days(int32_t d);
int32_t jc_period_getYears(int64_t o);
int32_t jc_period_getMonths(int64_t o);
int32_t jc_period_getDays(int64_t o);
int64_t jc_period_between(int64_t fromDate, int64_t toDate);
int64_t jc_period_normalized(int64_t o);
int64_t jc_period_plus(int64_t o, int64_t other);
int64_t jc_period_minus(int64_t o, int64_t other);
int64_t jc_period_multipliedBy(int64_t o, int32_t n);
int64_t jc_period_negated(int64_t o);
int32_t jc_period_isZero(int64_t o);
int32_t jc_period_isNegative(int64_t o);
int64_t jc_period_toString(int64_t o);
int64_t jc_localdate_plus_period(int64_t o, int64_t period);
int64_t jc_localdate_minus_period(int64_t o, int64_t period);
int64_t jc_localdate_plusWeeks(int64_t o, int64_t n);
int64_t jc_localdate_plusMonths(int64_t o, int64_t n);
int64_t jc_localdate_plusYears(int64_t o, int64_t n);
int64_t jc_localdate_minusDays(int64_t o, int64_t n);
int64_t jc_localdate_minusMonths(int64_t o, int64_t n);
int64_t jc_localdate_minusYears(int64_t o, int64_t n);
int64_t jc_localdate_withYear(int64_t o, int32_t y);
int64_t jc_localdate_withMonth(int64_t o, int32_t m);
int64_t jc_localdate_withDayOfMonth(int64_t o, int32_t d);
int32_t jc_localdate_compareTo(int64_t o, int64_t other);
int32_t jc_localdate_isBefore(int64_t o, int64_t other);
int32_t jc_localdate_isAfter(int64_t o, int64_t other);
int32_t jc_localdate_isEqual(int64_t o, int64_t other);
int32_t jc_localdate_equals(int64_t o, int64_t other);
int32_t jc_localdate_hashCode(int64_t o);
int64_t jc_localdate_toString(int64_t o);
int64_t jc_localdate_atStartOfDay(int64_t o);
int64_t jc_localdate_atTime(int64_t o, int64_t time);
int64_t jc_localdate_atTime_hm(int64_t o, int32_t h, int32_t m);
int64_t jc_localdate_atTime_hms(int64_t o, int32_t h, int32_t m, int32_t s);
int64_t jc_localtime_now(void);
int64_t jc_localtime_of_hm(int32_t h, int32_t m);
int64_t jc_localtime_of_hms(int32_t h, int32_t m, int32_t s);
int64_t jc_localtime_of_hmsn(int32_t h, int32_t m, int32_t s, int32_t nano);
int64_t jc_localtime_ofNanoOfDay(int64_t n);
int64_t jc_localtime_parse(int64_t text);
int64_t jc_localtime_toNanoOfDay(int64_t o);
int32_t jc_localtime_getHour(int64_t o);
int32_t jc_localtime_getMinute(int64_t o);
int32_t jc_localtime_getSecond(int64_t o);
int32_t jc_localtime_getNano(int64_t o);
int64_t jc_localtime_plusHours(int64_t o, int64_t n);
int64_t jc_localtime_plusMinutes(int64_t o, int64_t n);
int64_t jc_localtime_plusSeconds(int64_t o, int64_t n);
int64_t jc_localtime_plusNanos(int64_t o, int64_t n);
int64_t jc_localtime_minusHours(int64_t o, int64_t n);
int64_t jc_localtime_minusMinutes(int64_t o, int64_t n);
int64_t jc_localtime_minusSeconds(int64_t o, int64_t n);
int32_t jc_localtime_compareTo(int64_t o, int64_t other);
int32_t jc_localtime_isBefore(int64_t o, int64_t other);
int32_t jc_localtime_isAfter(int64_t o, int64_t other);
int32_t jc_localtime_equals(int64_t o, int64_t other);
int32_t jc_localtime_hashCode(int64_t o);
int64_t jc_localtime_toString(int64_t o);
int64_t jc_localdatetime_now(void);
int64_t jc_localdatetime_of(int64_t date, int64_t time);
int64_t jc_localdatetime_of_6(int32_t y, int32_t mo, int32_t d, int32_t h, int32_t mi, int32_t s);
int64_t jc_localdatetime_of_8(int32_t y, int32_t mo, int32_t d, int32_t h, int32_t mi, int32_t s, int32_t nano);
int64_t jc_localdatetime_parse(int64_t text);
int64_t jc_localdatetime_toLocalDate(int64_t o);
int64_t jc_localdatetime_toLocalTime(int64_t o);
int32_t jc_localdatetime_getYear(int64_t o);
int32_t jc_localdatetime_getMonthValue(int64_t o);
int32_t jc_localdatetime_getDayOfMonth(int64_t o);
int32_t jc_localdatetime_getDayOfWeek(int64_t o);
int64_t jc_localdatetime_getDayOfWeekEnum(int64_t o);
int32_t jc_localdatetime_getHour(int64_t o);
int32_t jc_localdatetime_getMinute(int64_t o);
int32_t jc_localdatetime_getSecond(int64_t o);
int32_t jc_localdatetime_getNano(int64_t o);
int64_t jc_localdatetime_plusDays(int64_t o, int64_t n);
int64_t jc_localdatetime_plusWeeks(int64_t o, int64_t n);
int64_t jc_localdatetime_minusDays(int64_t o, int64_t n);
int64_t jc_localdatetime_plusHours(int64_t o, int64_t n);
int64_t jc_localdatetime_plusMinutes(int64_t o, int64_t n);
int64_t jc_localdatetime_plusSeconds(int64_t o, int64_t n);
int64_t jc_localdatetime_minusHours(int64_t o, int64_t n);
int32_t jc_localdatetime_compareTo(int64_t o, int64_t other);
int32_t jc_localdatetime_isBefore(int64_t o, int64_t other);
int32_t jc_localdatetime_isAfter(int64_t o, int64_t other);
int32_t jc_localdatetime_equals(int64_t o, int64_t other);
int64_t jc_localdatetime_toString(int64_t o);
int64_t jc_instant_now(void);
int64_t jc_instant_ofEpochSecond(int64_t sec);
int64_t jc_instant_ofEpochSecondNano(int64_t sec, int64_t nano);
int64_t jc_instant_ofEpochMilli(int64_t ms);
int64_t jc_instant_getEpochSecond(int64_t o);
int32_t jc_instant_getNano(int64_t o);
int64_t jc_instant_toEpochMilli(int64_t o);
int64_t jc_instant_plusSeconds(int64_t o, int64_t n);
int64_t jc_instant_plusMillis(int64_t o, int64_t n);
int64_t jc_instant_minusSeconds(int64_t o, int64_t n);
int64_t jc_instant_minusMillis(int64_t o, int64_t n);
int32_t jc_instant_compareTo(int64_t o, int64_t other);
int32_t jc_instant_isBefore(int64_t o, int64_t other);
int32_t jc_instant_isAfter(int64_t o, int64_t other);
int32_t jc_instant_equals(int64_t o, int64_t other);
int64_t jc_instant_toString(int64_t o);
int64_t jc_instant_parse(int64_t text);
int64_t jc_duration_ofSeconds(int64_t s);
int64_t jc_duration_ofMillis(int64_t ms);
int64_t jc_duration_ofMinutes(int64_t m);
int64_t jc_duration_ofHours(int64_t h);
int64_t jc_duration_ofDays(int64_t d);
int64_t jc_duration_getSeconds(int64_t o);
int32_t jc_duration_getNano(int64_t o);
int64_t jc_duration_toMillis(int64_t o);
int64_t jc_duration_toSeconds(int64_t o);
int64_t jc_duration_plusSeconds(int64_t o, int64_t n);
int64_t jc_duration_plusMillis(int64_t o, int64_t n);
int64_t jc_duration_plusMinutes(int64_t o, int64_t n);
int64_t jc_duration_plusHours(int64_t o, int64_t n);
int64_t jc_duration_minusSeconds(int64_t o, int64_t n);
int64_t jc_duration_minusMillis(int64_t o, int64_t n);
int32_t jc_duration_isZero(int64_t o);
int32_t jc_duration_isNegative(int64_t o);
int32_t jc_duration_compareTo(int64_t o, int64_t other);
int32_t jc_duration_equals(int64_t o, int64_t other);
int64_t jc_duration_toString(int64_t o);
int64_t jc_month_of(int32_t idx);
int32_t jc_month_getValue(int64_t o);
int64_t jc_month_name(int64_t o);
int32_t jc_month_compareTo(int64_t o, int64_t other);
int64_t jc_dow_of(int32_t idx);
int32_t jc_dow_getValue(int64_t o);
int64_t jc_dow_name(int64_t o);
int32_t jc_dow_compareTo(int64_t o, int64_t other);
int64_t jc_dtf_ofPattern(int64_t pattern);
int64_t jc_dtf_iso_local_date(void);
int64_t jc_dtf_iso_local_time(void);
int64_t jc_dtf_iso_local_date_time(void);
int64_t jc_dtf_iso_instant(void);
int64_t jc_dtf_iso_date(void);
int64_t jc_dtf_format(int64_t dtfo, int64_t value);
int64_t jc_dtf_toString(int64_t o);
int64_t jc_localdate_format(int64_t o, int64_t fmt);
int64_t jc_localtime_format(int64_t o, int64_t fmt);
int64_t jc_localdatetime_format(int64_t o, int64_t fmt);
int64_t jc_instant_format(int64_t o, int64_t fmt);

/* java.util.Date / java.text formatting */
void jc_date_init(int64_t o);
void jc_date_init_long(int64_t o, int64_t millis);
int64_t jc_date_getTime(int64_t o);
void jc_date_setTime(int64_t o, int64_t millis);
int32_t jc_date_before(int64_t o, int64_t other);
int32_t jc_date_after(int64_t o, int64_t other);
int32_t jc_date_compareTo(int64_t o, int64_t other);
int32_t jc_date_equals(int64_t o, int64_t other);
int32_t jc_date_hashCode(int64_t o);
int64_t jc_date_toString(int64_t o);
void jc_timezone_init_name(int64_t o, int64_t name);
int64_t jc_timezone_getDefault(void);
int64_t jc_timezone_getTimeZone(int64_t name);
int64_t jc_timezone_getID(int64_t o);
int32_t jc_timezone_getOffset(int64_t o, int64_t millis);
void jc_sdf_init(int64_t o, int64_t pattern);
void jc_sdf_init_locale(int64_t o, int64_t pattern, int64_t locale);
void jc_sdf_setTimeZone(int64_t o, int64_t zone);
int64_t jc_sdf_getTimeZone(int64_t o);
void jc_sdf_applyPattern(int64_t o, int64_t pattern);
int64_t jc_sdf_format_date(int64_t o, int64_t date);
int64_t jc_sdf_format_obj(int64_t o, int64_t obj);
int64_t jc_sdf_parse(int64_t o, int64_t text);
void jc_df_init(int64_t o, int64_t pattern);
void jc_df_init_default(int64_t o);
void jc_df_init_percent(int64_t o);
int64_t jc_df_format_double(int64_t o, int64_t bits);
int64_t jc_df_format_long(int64_t o, int64_t v);
int64_t jc_df_format_obj(int64_t o, int64_t obj);
int64_t jc_df_parse(int64_t o, int64_t text);
int64_t jc_numberformat_default(void);
int64_t jc_numberformat_percent(void);
int64_t jc_format_date_conv(int64_t millis, int32_t conv);

/* java.io.File */
void jc_file_init_str(int64_t o, int64_t path);
void jc_file_init_parent(int64_t o, int64_t parent, int64_t child);
void jc_file_init_parent_str(int64_t o, int64_t parentPath, int64_t child);
int64_t jc_file_getName(int64_t o);
int64_t jc_file_getPath(int64_t o);
int64_t jc_file_getAbsolutePath(int64_t o);
int64_t jc_file_getCanonicalPath(int64_t o);
int64_t jc_file_getParent(int64_t o);
int64_t jc_file_getParentFile(int64_t o);
int64_t jc_file_getAbsoluteFile(int64_t o);
int64_t jc_file_getCanonicalFile(int64_t o);
int64_t jc_file_toString(int64_t o);
int32_t jc_file_exists(int64_t o);
int32_t jc_file_isFile(int64_t o);
int32_t jc_file_isDirectory(int64_t o);
int32_t jc_file_isHidden(int64_t o);
int32_t jc_file_canRead(int64_t o);
int32_t jc_file_canWrite(int64_t o);
int32_t jc_file_canExecute(int64_t o);
int64_t jc_file_length(int64_t o);
int64_t jc_file_lastModified(int64_t o);
int32_t jc_file_setLastModified(int64_t o, int64_t t);
int32_t jc_file_mkdir(int64_t o);
int32_t jc_file_mkdirs(int64_t o);
int32_t jc_file_delete(int64_t o);
int32_t jc_file_createNewFile(int64_t o);
void jc_file_deleteOnExit(int64_t o);
int64_t jc_file_list(int64_t o);
int64_t jc_file_listFiles(int64_t o);

/* byte/character streams */
int64_t jc_system_in(void);
void jc_is_init_file(int64_t o, int64_t path);
void jc_is_init_file_obj(int64_t o, int64_t file);
void jc_is_init_fd(int64_t o, int64_t fd);
int64_t jc_is_getFD(int64_t o);
int32_t jc_is_read1(int64_t o);
int32_t jc_is_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_is_read_arr_all(int64_t o, int64_t arr);
int64_t jc_is_skip(int64_t o, int64_t n);
int32_t jc_is_available(int64_t o);
void jc_is_mark(int64_t o, int32_t readAhead);
void jc_is_reset(int64_t o);
int32_t jc_is_markSupported(int64_t o);
int64_t jc_is_read_all_bytes(int64_t o);
int64_t jc_is_read_nbytes(int64_t o, int32_t n);
int32_t jc_is_read_nbytes_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_is_transferTo(int64_t o, int64_t out);
void jc_is_skipNBytes(int64_t o, int64_t n);
int64_t jc_stream_from_file(void *fp, int32_t owned);
void jc_is_close(int64_t o);
void jc_is_close_any(int64_t o);
void jc_is_close_virtual(int64_t o);
int64_t jc_input_stream_bytes(const void *data, int32_t len);
char *jc_stream_slurp(int64_t stream, int32_t *outLen);
const char *jc_stream_take_remaining(int64_t stream, int32_t *outLen);
int32_t jc_stream_read_bytes(int64_t stream, void *dst, int32_t n);
void jc_stream_write_bytes(int64_t stream, const void *src, int32_t n);
void jc_os_init_file(int64_t o, int64_t path, int32_t append);
void jc_os_init_file_obj(int64_t o, int64_t file, int32_t append);
void jc_os_init_fd(int64_t o, int64_t fd);
int64_t jc_os_getFD(int64_t o);
int64_t jc_output_stream_mem(void);
typedef void (*jc_stream_write_fn)(void *ctx, const void *src, int32_t n);
typedef void (*jc_stream_notify_fn)(void *ctx);
int64_t jc_output_stream_callback(void *ctx, jc_stream_write_fn write_fn,
                                  jc_stream_notify_fn flush_fn, jc_stream_notify_fn close_fn);
int64_t jc_stream_mem_array(int64_t o);
void jc_filter_out_write_arr_cb(int64_t o, int64_t arr, int32_t off, int32_t len,
                                const jc_class *expect, void *fn);
void jc_filter_out_write1_cb(int64_t o, int32_t b, const jc_class *expect, void *fn);
void jc_os_write1(int64_t o, int32_t b);
void jc_os_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_os_flush(int64_t o);
void jc_os_close(int64_t o);
void jc_out_write_bytes_any(int64_t o, const uint8_t *p, int32_t n);

/* Filter/Pushback/Sequence/Piped byte streams */
void jc_filter_in_init(int64_t o, int64_t in);
void jc_filter_out_init(int64_t o, int64_t out);
void jc_pushback_in_init(int64_t o, int64_t in, int32_t size);
void jc_pushback_in_unread1(int64_t o, int32_t b);
void jc_pushback_in_unread_arr(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_sequence_in_init2(int64_t o, int64_t s1, int64_t s2);
void jc_sequence_in_init_enum(int64_t o, int64_t e);
void jc_piped_in_init(int64_t o, int32_t size);
void jc_piped_in_init_out(int64_t o, int64_t out, int32_t size);
void jc_piped_in_connect(int64_t o, int64_t out);
void jc_piped_out_init(int64_t o);
void jc_piped_out_init_in(int64_t o, int64_t in);
void jc_piped_out_connect(int64_t o, int64_t in);
void jc_piped_in_close_writer(int64_t o);

/* Object serialization metadata and runtime helpers */
typedef struct jc_serial_field {
  const char *name;
  const char *desc;
  int32_t offset;
  int32_t _pad;
} jc_serial_field;

typedef struct jc_serial_class {
  jc_class *cls;
  int64_t suid;
  const jc_serial_field *fields;
  int32_t fcount;
  int32_t flags;
} jc_serial_class;

void jc_register_serialization(const jc_serial_class *classes, int32_t count);
int32_t jc_reflect_call_void1_on(jc_class *cls, int64_t obj, const char *name,
                                 const char *desc, int64_t arg);
int32_t jc_reflect_call_obj0(jc_class *cls, int64_t obj, const char *name,
                             const char *desc, int64_t *out);
int32_t jc_reflect_call_obj1_on(jc_class *cls, int64_t obj, const char *name,
                                const char *desc, int64_t arg, int64_t *out);
int32_t jc_reflect_has_method(jc_class *cls, const char *name, const char *desc,
                              int32_t supers);
int32_t jc_reflect_static_field_value(jc_class *cls, const char *name,
                                      const char *desc, int64_t *out);
int32_t jc_reflect_new_instance_noarg(jc_class *cls, int64_t *out);
int32_t jc_reflect_call_ctor_noarg_on(jc_class *cls, int64_t obj);

void jc_ser_write_init(int64_t o, int64_t out);
void jc_ser_write_init_null(int64_t o);
void jc_ser_write_object(int64_t o, int64_t obj);
void jc_ser_write_unshared(int64_t o, int64_t obj);
void jc_ser_write_default(int64_t o);
void jc_ser_write_boolean(int64_t o, int32_t v);
void jc_ser_write_byte(int64_t o, int32_t v);
void jc_ser_write_short(int64_t o, int32_t v);
void jc_ser_write_char(int64_t o, int32_t v);
void jc_ser_write_int(int64_t o, int32_t v);
void jc_ser_write_long(int64_t o, int64_t v);
void jc_ser_write_float(int64_t o, int64_t bits);
void jc_ser_write_double(int64_t o, int64_t bits);
void jc_ser_write_utf(int64_t o, int64_t s);
void jc_ser_write_bytes(int64_t o, int64_t s);
void jc_ser_write_chars(int64_t o, int64_t s);
void jc_ser_write_flush(int64_t o);
void jc_ser_write_close(int64_t o);
void jc_ser_write_reset(int64_t o);
void jc_ser_write_protocol(int64_t o, int32_t version);
int32_t jc_ser_write_replace_enable(int64_t o, int32_t enable);

void jc_ser_read_init(int64_t o, int64_t in);
void jc_ser_read_init_null(int64_t o);
int64_t jc_ser_read_object(int64_t o);
int64_t jc_ser_read_unshared(int64_t o);
void jc_ser_read_default(int64_t o);
int32_t jc_ser_read_boolean(int64_t o);
int32_t jc_ser_read_byte(int64_t o);
int32_t jc_ser_read_unsigned_byte(int64_t o);
int32_t jc_ser_read_short(int64_t o);
int32_t jc_ser_read_unsigned_short(int64_t o);
int32_t jc_ser_read_char(int64_t o);
int32_t jc_ser_read_int(int64_t o);
int64_t jc_ser_read_long(int64_t o);
int64_t jc_ser_read_float(int64_t o);
int64_t jc_ser_read_double(int64_t o);
int64_t jc_ser_read_utf(int64_t o);
void jc_ser_read_fully(int64_t o, int64_t arr);
void jc_ser_read_fully_range(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_ser_read_skip(int64_t o, int32_t n);
int32_t jc_ser_read_available(int64_t o);
void jc_ser_read_close(int64_t o);
int32_t jc_ser_read_replace_enable(int64_t o, int32_t enable);

int64_t jc_ser_class_lookup(int64_t cls, int32_t all);
int64_t jc_ser_class_getName(int64_t o);
int64_t jc_ser_class_getSerialVersionUID(int64_t o);
int64_t jc_ser_class_getFields(int64_t o);
int64_t jc_ser_class_getField(int64_t o, int64_t name);
int64_t jc_ser_class_forClass(int64_t o);
int64_t jc_ser_class_toString(int64_t o);
void jc_ser_field_init(int64_t o, int64_t name, int64_t type);
void jc_ser_field_init_unshared(int64_t o, int64_t name, int64_t type, int32_t unshared);
int64_t jc_ser_field_getName(int64_t o);
int32_t jc_ser_field_getTypeCode(int64_t o);
int64_t jc_ser_field_getTypeString(int64_t o);
int64_t jc_ser_field_getType(int64_t o);
int32_t jc_ser_field_isPrimitive(int64_t o);
int32_t jc_ser_field_getOffset(int64_t o);
int32_t jc_ser_field_isUnshared(int64_t o);
int64_t jc_ser_field_toString(int64_t o);

/* FileDescriptor */
void jc_fd_init(int64_t o);
int32_t jc_fd_valid(int64_t o);
void jc_fd_sync(int64_t o);
int64_t jc_fd_in(void);
int64_t jc_fd_out(void);
int64_t jc_fd_err(void);

/* PrintStream / PrintWriter (receiver aware) */
void jc_ps_print_str(int64_t o, int64_t s);
void jc_ps_print_int(int64_t o, int32_t v);
void jc_ps_print_long(int64_t o, int64_t v);
void jc_ps_print_char(int64_t o, int32_t v);
void jc_ps_print_bool(int64_t o, int32_t v);
void jc_ps_print_float(int64_t o, int64_t bits);
void jc_ps_print_double(int64_t o, int64_t bits);
void jc_ps_print_obj(int64_t o, int64_t v);
void jc_ps_print_nl(int64_t o);
void jc_ps_println_str(int64_t o, int64_t s);
void jc_ps_println_int(int64_t o, int32_t v);
void jc_ps_println_long(int64_t o, int64_t v);
void jc_ps_println_char(int64_t o, int32_t v);
void jc_ps_println_bool(int64_t o, int32_t v);
void jc_ps_println_float(int64_t o, int64_t bits);
void jc_ps_println_double(int64_t o, int64_t bits);
void jc_ps_println_obj(int64_t o, int64_t v);
void jc_ps_println_nl(int64_t o);
void jc_ps_print_chars(int64_t o, int64_t arr);
void jc_ps_println_chars(int64_t o, int64_t arr);
void jc_ps_flush(int64_t o);
void jc_ps_close(int64_t o);
void jc_ps_printf(int64_t o, int64_t fmt, int64_t args);
void jc_ps_printf_locale(int64_t o, int64_t loc, int64_t fmt, int64_t args);
void jc_ps_append_range(int64_t o, int64_t csq, int32_t start, int32_t end);
void jc_ps_checkError(int64_t o);
int32_t jc_ps_checkError_r(int64_t o);
void jc_ps_writeBytes(int64_t o, int64_t arr);
void jc_ps_init_stream_flush(int64_t o, int64_t stream, int32_t autoFlush);
void jc_ps_init_stream_flush_cs(int64_t o, int64_t stream, int32_t autoFlush, int64_t cs);
void jc_ps_init_file_cs(int64_t o, int64_t path, int64_t cs);
void jc_ps_init_file_obj_cs(int64_t o, int64_t f, int64_t cs);
void jc_writer_stream_init_charset(int64_t o, int64_t stream, int64_t cs);
void jc_writer_stream_init_flush_cs(int64_t o, int64_t stream, int32_t autoFlush, int64_t cs);
void jc_writer_file_init_cs0(int64_t o, int64_t path, int64_t cs);
void jc_writer_file_init_cs(int64_t o, int64_t path, int64_t cs, int32_t append);
void jc_writer_file_init_obj_cs0(int64_t o, int64_t f, int64_t cs);
void jc_writer_file_init_obj_cs(int64_t o, int64_t f, int64_t cs, int32_t append);
void jc_reader_open_file_cs(int64_t o, int64_t path, int64_t cs);
void jc_reader_open_file_obj_cs(int64_t o, int64_t f, int64_t cs);
void jc_pw_println_str(int64_t o, int64_t s);
void jc_pw_println_object(int64_t o, int64_t v);
void jc_pw_println_int(int64_t o, int32_t v);
void jc_pw_println_long(int64_t o, int64_t v);
void jc_pw_println_char(int64_t o, int32_t v);
void jc_pw_println_bool(int64_t o, int32_t v);
void jc_pw_println_double(int64_t o, int64_t bits);
void jc_pw_println_float(int64_t o, int64_t bits);
void jc_pw_println_nl(int64_t o);
void jc_pw_print_str(int64_t o, int64_t s);
void jc_pw_print_object(int64_t o, int64_t v);
void jc_pw_print_int(int64_t o, int32_t v);
void jc_pw_print_long(int64_t o, int64_t v);
void jc_pw_print_char(int64_t o, int32_t v);
void jc_pw_print_bool(int64_t o, int32_t v);
void jc_pw_print_double(int64_t o, int64_t bits);
void jc_pw_print_float(int64_t o, int64_t bits);
void jc_pw_print_chars(int64_t o, int64_t arr);
void jc_pw_println_chars(int64_t o, int64_t arr);
void jc_pw_printf(int64_t o, int64_t fmt, int64_t args);
void jc_pw_printf_locale(int64_t o, int64_t loc, int64_t fmt, int64_t args);
void jc_pw_append_seq(int64_t o, int64_t csq);
void jc_pw_append_range(int64_t o, int64_t csq, int32_t start, int32_t end);
void jc_pw_flush(int64_t o);
void jc_pw_close(int64_t o);
int32_t jc_pw_checkError_r(int64_t o);

/* text formatting and system properties */
void jc_ps_init_file(int64_t o, int64_t path);
void jc_ps_init_file_obj(int64_t o, int64_t file);
void jc_ps_init_stream(int64_t o, int64_t stream);
int32_t jc_objects_hash(int64_t arr);
int64_t jc_require_nonnull(int64_t o);
int64_t jc_str_getbytes_utf8(int64_t s);
int64_t jc_str_getbytes_charset(int64_t s, int64_t charset);
void jc_str_init_bytes(int64_t o, int64_t arr);
void jc_str_init_bytes_charset(int64_t o, int64_t arr, int64_t charset);
int64_t jc_format(int64_t fmt, int64_t args);
int64_t jc_format_locale(int64_t loc, int64_t fmt, int64_t args);
int64_t jc_system_getPropertyOr(int64_t key, int64_t fallback);
int64_t jc_system_getProperty(int64_t key);
int64_t jc_system_setProperty(int64_t key, int64_t value);
int64_t jc_system_clearProperty(int64_t key);
int64_t jc_system_getProperties(void);
int64_t jc_system_getenv(int64_t key);

/* java.lang.ref reference types and ReferenceQueue */
void jc_ref_init_weak(int64_t self, int64_t referent, int64_t queue);
void jc_ref_init_soft(int64_t self, int64_t referent, int64_t queue);
void jc_ref_init_phantom(int64_t self, int64_t referent, int64_t queue);
int64_t jc_ref_get(int64_t self);
void jc_ref_clear(int64_t self);
int32_t jc_ref_isEnqueued(int64_t self);
int32_t jc_ref_enqueue(int64_t self);
void jc_ref_process(void);
void jc_refqueue_init(int64_t self);
int64_t jc_refqueue_poll(int64_t self);
int64_t jc_refqueue_peek(int64_t self);
int64_t jc_refqueue_remove(int64_t self);
int64_t jc_refqueue_remove_timeout(int64_t self, int64_t millis);

/* StreamTokenizer, Console and FileDescriptor helpers */
int64_t jc_system_console(void);
void jc_st_init_reader(int64_t o, int64_t reader);
void jc_st_init_stream(int64_t o, int64_t stream);
void jc_st_resetSyntax(int64_t o);
void jc_st_wordChars(int64_t o, int32_t low, int32_t hi);
void jc_st_whitespaceChars(int64_t o, int32_t low, int32_t hi);
void jc_st_ordinaryChars(int64_t o, int32_t low, int32_t hi);
void jc_st_ordinaryChar(int64_t o, int32_t ch);
void jc_st_commentChar(int64_t o, int32_t ch);
void jc_st_quoteChar(int64_t o, int32_t ch);
void jc_st_parseNumbers(int64_t o);
void jc_st_eolIsSignificant(int64_t o, int32_t flag);
void jc_st_slashStarComments(int64_t o, int32_t flag);
void jc_st_slashSlashComments(int64_t o, int32_t flag);
void jc_st_lowerCaseMode(int64_t o, int32_t flag);
int32_t jc_st_nextToken(int64_t o);
void jc_st_pushBack(int64_t o);
int32_t jc_st_lineno(int64_t o);
int64_t jc_st_toString(int64_t o);
int64_t jc_console_writer(int64_t o);
int64_t jc_console_reader(int64_t o);
int64_t jc_console_format(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_printf(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readLine_prompt(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readLine(int64_t o);
int64_t jc_console_readPassword_prompt(int64_t o, int64_t fmt, int64_t args);
int64_t jc_console_readPassword(int64_t o);
void jc_console_flush(int64_t o);
int64_t jc_console_charset(int64_t o);

/* data/zip stream raw helpers used by generic output dispatch */
void jc_baos_write_raw(int64_t o, const void *p, int32_t n);
void jc_zipout_write_raw(int64_t o, const uint8_t *p, int32_t n);
void jc_zipout_flush(int64_t o);

#endif
