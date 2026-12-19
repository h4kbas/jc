/* Process, ProcessBuilder and ProcessHandle support for jc. */
#include "jc.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#include <sys/timeb.h>
#else
#include <dirent.h>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#ifdef __APPLE__
#include <sys/resource.h>
#include <sys/sysctl.h>
#endif
extern char **environ;
#endif

/* ------------------------------------------------------------- helpers */

static char *jc_p_strdup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s) + 1;
  char *out = (char *)malloc(n);
  if (out != NULL) memcpy(out, s, n);
  return out;
}

static char *jc_p_cstr(int64_t sv) {
  if (sv == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)sv;
  size_t cap = (size_t)str->length * 3 + 1;
  char *out = (char *)malloc(cap);
  if (out == NULL) return NULL;
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
      uint32_t lo = str->chars[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
        i++;
      }
    }
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xF0 | (c >> 18));
      out[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = '\0';
  return out;
}

static int64_t jc_p_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static int64_t jc_p_concat(const char *a, const char *b, const char *c) {
  if (a == NULL) a = "";
  if (b == NULL) b = "";
  if (c == NULL) c = "";
  size_t n = strlen(a) + strlen(b) + strlen(c);
  char *buf = (char *)malloc(n + 1);
  if (buf == NULL) return jc_p_str("");
  snprintf(buf, n + 1, "%s%s%s", a, b, c);
  int64_t out = jc_p_str(buf);
  free(buf);
  return out;
}

static jc_class *jc_p_class(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return k;
}

static void jc_p_throw_io(const char *msg) {
  jc_class *k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void jc_p_throw_iae(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
  if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void jc_p_throw_npe(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/NullPointerException");
  if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void jc_p_throw_iob(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/IndexOutOfBoundsException");
  if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static jc_array *jc_p_array(int64_t v) { return (jc_array *)(intptr_t)v; }

static int32_t jc_p_list_size(int64_t list) {
  if (list == 0) jc_p_throw_npe("list is null");
  return jc_list_size(list);
}

static int64_t jc_p_list_get(int64_t list, int32_t i) {
  if (list == 0) jc_p_throw_npe("list is null");
  return jc_list_get(list, i);
}

static int64_t jc_p_new_list(void) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/util/ArrayList"));
  jc_list_init(list);
  return list;
}

static int64_t jc_p_new_map(void) {
  int64_t map = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/util/HashMap"));
  jc_map_init(map);
  return map;
}

static int64_t jc_p_make_string_array(char **vals, int32_t n) {
  jc_class *k = jc_class_for_name("[Ljava/lang/String;");
  if (k == NULL) k = jc_p_class("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(k, n, 8);
  int64_t *out = (int64_t *)a->data;
  for (int32_t i = 0; i < n; i++) out[i] = jc_p_str(vals != NULL ? vals[i] : "");
  return (int64_t)(intptr_t)a;
}

/* ------------------------------------------------------ ProcessBuilder Redirect */

enum {
  JC_REDIR_PIPE = 0,
  JC_REDIR_INHERIT = 1,
  JC_REDIR_READ = 2,
  JC_REDIR_WRITE = 3,
  JC_REDIR_APPEND = 4,
  JC_REDIR_DISCARD = 5
};

typedef struct jc_redirect_state {
  int32_t kind;
  int32_t _pad;
  int64_t file;
} jc_redirect_state;

static const char *jc_redir_type_names[5] = {"PIPE", "INHERIT", "READ", "WRITE", "APPEND"};
static int64_t jc_rtype_cache[5];
static int64_t jc_redir_cache[3];

static jc_redirect_state *jc_redir_of(int64_t o) {
  if (o == 0) jc_p_throw_npe("redirect is null");
  jc_redirect_state *r = *(jc_redirect_state **)((char *)(intptr_t)o + 8);
  if (r == NULL) jc_p_throw_npe("redirect state is null");
  return r;
}

static int64_t jc_p_file_new(const char *path) {
  jc_class *k = jc_p_class("java/io/File");
  int64_t f = (int64_t)(intptr_t)jc_alloc(k);
  jc_file_init_str(f, jc_p_str(path));
  return f;
}

static int64_t jc_p_redirect_new(int32_t kind, int64_t file) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/lang/ProcessBuilder$Redirect"));
  jc_redirect_state *r = (jc_redirect_state *)GC_MALLOC(sizeof(jc_redirect_state));
  memset(r, 0, sizeof *r);
  r->kind = kind;
  r->file = file;
  *(jc_redirect_state **)((char *)(intptr_t)o + 8) = r;
  return o;
}

int64_t jc_process_rtype(int32_t ord) {
  if (ord < 0 || ord > 4) return 0;
  if (jc_rtype_cache[ord] != 0) return jc_rtype_cache[ord];
  jc_class *k = jc_class_for_name("java/lang/ProcessBuilder$Redirect$Type");
  if (k == NULL) k = jc_p_class("java/lang/Enum");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum_init(o, jc_p_str(jc_redir_type_names[ord]), ord);
  jc_rtype_cache[ord] = o;
  return o;
}

int64_t jc_process_redirect_const(int32_t which) {
  if (which < 0 || which > 2) return 0;
  if (jc_redir_cache[which] != 0) return jc_redir_cache[which];
  int32_t kind = which == 0 ? JC_REDIR_PIPE : which == 1 ? JC_REDIR_INHERIT : JC_REDIR_DISCARD;
  int64_t file = 0;
  if (kind == JC_REDIR_DISCARD) {
#ifdef _WIN32
    file = jc_p_file_new("NUL");
#else
    file = jc_p_file_new("/dev/null");
#endif
  }
  int64_t o = jc_p_redirect_new(kind, file);
  jc_redir_cache[which] = o;
  return o;
}

int64_t jc_process_redirect_from(int64_t file) {
  if (file == 0) jc_p_throw_npe("file is null");
  return jc_p_redirect_new(JC_REDIR_READ, file);
}

int64_t jc_process_redirect_to(int64_t file) {
  if (file == 0) jc_p_throw_npe("file is null");
  return jc_p_redirect_new(JC_REDIR_WRITE, file);
}

int64_t jc_process_redirect_appendTo(int64_t file) {
  if (file == 0) jc_p_throw_npe("file is null");
  return jc_p_redirect_new(JC_REDIR_APPEND, file);
}

static int32_t jc_redir_effective_type(jc_redirect_state *r) {
  if (r->kind == JC_REDIR_DISCARD) return 3;
  return r->kind;
}

int64_t jc_process_redirect_type(int64_t o) {
  jc_redirect_state *r = jc_redir_of(o);
  return jc_process_rtype(jc_redir_effective_type(r));
}

int64_t jc_process_redirect_file(int64_t o) {
  jc_redirect_state *r = jc_redir_of(o);
  if (r->kind == JC_REDIR_PIPE || r->kind == JC_REDIR_INHERIT) return 0;
  if (r->kind == JC_REDIR_DISCARD && r->file == 0) {
#ifdef _WIN32
    r->file = jc_p_file_new("NUL");
#else
    r->file = jc_p_file_new("/dev/null");
#endif
  }
  return r->file;
}

int32_t jc_process_redirect_append(int64_t o) {
  jc_redirect_state *r = jc_redir_of(o);
  if (r->kind == JC_REDIR_PIPE || r->kind == JC_REDIR_INHERIT) {
    jc_class *k = jc_class_for_name("java/lang/UnsupportedOperationException");
    if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
    jc_throw_class(k, "Unsupported operation");
    return 0;
  }
  return r->kind == JC_REDIR_APPEND ? 1 : 0;
}

int32_t jc_process_redirect_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a);
  jc_class *kb = jc_class_of(b);
  if (ka == NULL || kb == NULL ||
      strcmp(ka->name, "java/lang/ProcessBuilder$Redirect") != 0 ||
      strcmp(kb->name, "java/lang/ProcessBuilder$Redirect") != 0) return 0;
  jc_redirect_state *ra = jc_redir_of(a);
  jc_redirect_state *rb = jc_redir_of(b);
  if (jc_redir_effective_type(ra) != jc_redir_effective_type(rb)) return 0;
  int64_t fa = jc_process_redirect_file(a);
  int64_t fb = jc_process_redirect_file(b);
  if (fa == 0 || fb == 0) return fa == fb;
  int64_t pa = jc_file_getPath(fa);
  int64_t pb = jc_file_getPath(fb);
  return pa != 0 && pb != 0 && jc_str_equals(pa, pb);
}

int32_t jc_process_redirect_hashCode(int64_t o) {
  jc_redirect_state *r = jc_redir_of(o);
  int32_t h = jc_redir_effective_type(r) * 31 + 17;
  int64_t f = jc_process_redirect_file(o);
  if (f != 0) {
    int64_t p = jc_file_getPath(f);
    if (p != 0) h = h * 31 + jc_str_hashCode(p);
  }
  return h;
}

int64_t jc_process_redirect_toString(int64_t o) {
  jc_redirect_state *r = jc_redir_of(o);
  if (r->kind == JC_REDIR_PIPE) return jc_p_str("PIPE");
  if (r->kind == JC_REDIR_INHERIT) return jc_p_str("INHERIT");
  int32_t t = jc_redir_effective_type(r);
  if (r->kind == JC_REDIR_DISCARD) return jc_p_str(jc_redir_type_names[t]);
  int64_t f = jc_process_redirect_file(o);
  char *path = f != 0 ? jc_p_cstr(jc_file_getPath(f)) : jc_p_strdup("");
  const char *verb = t == 2 ? "read" : t == 4 ? "append" : "write";
  const char *prep = t == 2 ? "from" : "to";
  size_t n = strlen(path) + 64;
  char *buf = (char *)malloc(n);
  snprintf(buf, n, "redirect to %s %s file \"%s\"", verb, prep, path);
  int64_t out = jc_p_str(buf);
  free(path);
  free(buf);
  return out;
}

int64_t jc_process_rtype_values(void) {
  jc_class *k = jc_class_for_name("[Ljava/lang/ProcessBuilder$Redirect$Type;");
  if (k == NULL) k = jc_p_class("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(k, 5, 8);
  int64_t *vals = (int64_t *)a->data;
  for (int i = 0; i < 5; i++) vals[i] = jc_process_rtype(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_process_rtype_valueOf(int64_t str) {
  if (str == 0) jc_p_throw_npe("name is null");
  for (int i = 0; i < 5; i++) {
    if (jc_str_equals(jc_p_str(jc_redir_type_names[i]), str)) return jc_process_rtype(i);
  }
  jc_p_throw_iae("No enum constant java.lang.ProcessBuilder.Redirect.Type");
  return 0;
}

/* ---------------------------------------------------------- ProcessBuilder state */

typedef struct jc_pb_state {
  int64_t command;
  int64_t environment;
  int64_t directory;
  int64_t redirect_in;
  int64_t redirect_out;
  int64_t redirect_err;
  int32_t redirect_error_stream;
  int32_t _pad;
} jc_pb_state;

static int64_t jc_p_env_map_current(void) {
  int64_t map = jc_p_new_map();
#ifndef _WIN32
  if (environ != NULL) {
    for (char **e = environ; *e != NULL; e++) {
      const char *eq = strchr(*e, '=');
      if (eq == NULL) continue;
      int64_t k = jc_string_from_utf8(*e, (int32_t)(eq - *e));
      int64_t v = jc_p_str(eq + 1);
      jc_map_put(map, k, v);
    }
  }
#else
  char *env = GetEnvironmentStringsA();
  if (env != NULL) {
    for (char *p = env; *p != 0;) {
      size_t len = strlen(p);
      const char *eq = strchr(p, '=');
      if (eq != NULL && eq > p + 1) {
        int64_t k = jc_string_from_utf8(p, (int32_t)(eq - p));
        jc_map_put(map, k, jc_p_str(eq + 1));
      }
      p += len + 1;
    }
    FreeEnvironmentStringsA(env);
  }
#endif
  return map;
}

static void jc_pb_defaults(jc_pb_state *pb) {
  memset(pb, 0, sizeof *pb);
  pb->environment = jc_p_env_map_current();
  int64_t pipe = jc_process_redirect_const(0);
  pb->redirect_in = pipe;
  pb->redirect_out = pipe;
  pb->redirect_err = pipe;
}

static jc_pb_state *jc_pb_of(int64_t o) {
  if (o == 0) jc_p_throw_npe("builder is null");
  jc_pb_state *pb = *(jc_pb_state **)((char *)(intptr_t)o + 8);
  if (pb == NULL) {
    pb = (jc_pb_state *)GC_MALLOC(sizeof(jc_pb_state));
    jc_pb_defaults(pb);
    *(jc_pb_state **)((char *)(intptr_t)o + 8) = pb;
  }
  return pb;
}

static int64_t jc_p_list_from_array(int64_t arr, int32_t skip_first) {
  if (arr == 0) jc_p_throw_npe("array is null");
  jc_array *a = jc_p_array(arr);
  int64_t list = jc_p_new_list();
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = skip_first; i < a->length; i++) {
    if (elems[i] == 0) jc_p_throw_npe("element is null");
    jc_list_add(list, elems[i]);
  }
  return list;
}

static int64_t jc_p_map_from_env_array(int64_t arr) {
  int64_t map = jc_p_new_map();
  if (arr == 0) return map;
  jc_array *a = jc_p_array(arr);
  int64_t *elems = (int64_t *)a->data;
  for (int32_t i = 0; i < a->length; i++) {
    if (elems[i] == 0) continue;
    char *s = jc_p_cstr(elems[i]);
    char *eq = strchr(s, '=');
    if (eq == NULL) {
      free(s);
      continue;
    }
    int64_t k = jc_string_from_utf8(s, (int32_t)(eq - s));
    int64_t v = jc_p_str(eq + 1);
    jc_map_put(map, k, v);
    free(s);
  }
  return map;
}

void jc_process_pb_init_list(int64_t o, int64_t list) {
  if (list == 0) jc_p_throw_npe("command is null");
  jc_pb_state *pb = (jc_pb_state *)GC_MALLOC(sizeof(jc_pb_state));
  jc_pb_defaults(pb);
  pb->command = list;
  *(jc_pb_state **)((char *)(intptr_t)o + 8) = pb;
}

void jc_process_pb_init_array(int64_t o, int64_t arr) {
  int64_t list = jc_p_list_from_array(arr, 0);
  jc_process_pb_init_list(o, list);
}

void jc_process_pb_set_command_list(int64_t o, int64_t list) {
  if (list == 0) jc_p_throw_npe("command is null");
  jc_pb_of(o)->command = list;
}

void jc_process_pb_set_command_array(int64_t o, int64_t arr) {
  jc_pb_of(o)->command = jc_p_list_from_array(arr, 0);
}

int64_t jc_process_pb_command(int64_t o) { return jc_pb_of(o)->command; }

int64_t jc_process_pb_environment(int64_t o) { return jc_pb_of(o)->environment; }

void jc_process_pb_set_environment_array(int64_t o, int64_t arr) {
  jc_pb_of(o)->environment = jc_p_map_from_env_array(arr);
}

int64_t jc_process_pb_directory(int64_t o) { return jc_pb_of(o)->directory; }

void jc_process_pb_set_directory(int64_t o, int64_t file) {
  jc_pb_of(o)->directory = file;
}

static int32_t jc_redir_kind(int64_t r) {
  if (r == 0) jc_p_throw_npe("redirect is null");
  return jc_redir_of(r)->kind;
}

static void jc_pb_check_in_redirect(int64_t r) {
  int32_t k = jc_redir_kind(r);
  if (k != JC_REDIR_PIPE && k != JC_REDIR_INHERIT && k != JC_REDIR_READ) {
    jc_p_throw_iae("Redirect invalid for reading: WRITE");
  }
}

static void jc_pb_check_out_redirect(int64_t r) {
  int32_t k = jc_redir_kind(r);
  if (k == JC_REDIR_READ) {
    jc_p_throw_iae("Redirect invalid for writing: READ");
  }
}

void jc_process_pb_set_redirect_in(int64_t o, int64_t r) {
  jc_pb_check_in_redirect(r);
  jc_pb_of(o)->redirect_in = r;
}

void jc_process_pb_set_redirect_out(int64_t o, int64_t r) {
  jc_pb_check_out_redirect(r);
  jc_pb_of(o)->redirect_out = r;
}

void jc_process_pb_set_redirect_err(int64_t o, int64_t r) {
  jc_pb_check_out_redirect(r);
  jc_pb_of(o)->redirect_err = r;
}

void jc_process_pb_redirect_in_file(int64_t o, int64_t file) {
  if (file == 0) jc_p_throw_npe("file is null");
  jc_pb_of(o)->redirect_in = jc_process_redirect_from(file);
}

void jc_process_pb_redirect_out_file(int64_t o, int64_t file) {
  if (file == 0) jc_p_throw_npe("file is null");
  jc_pb_of(o)->redirect_out = jc_process_redirect_to(file);
}

void jc_process_pb_redirect_err_file(int64_t o, int64_t file) {
  if (file == 0) jc_p_throw_npe("file is null");
  jc_pb_of(o)->redirect_err = jc_process_redirect_to(file);
}

int64_t jc_process_pb_get_redirect_in(int64_t o) { return jc_pb_of(o)->redirect_in; }
int64_t jc_process_pb_get_redirect_out(int64_t o) { return jc_pb_of(o)->redirect_out; }
int64_t jc_process_pb_get_redirect_err(int64_t o) { return jc_pb_of(o)->redirect_err; }

void jc_process_pb_inheritIO(int64_t o) {
  jc_pb_state *pb = jc_pb_of(o);
  int64_t inherit = jc_process_redirect_const(1);
  pb->redirect_in = inherit;
  pb->redirect_out = inherit;
  pb->redirect_err = inherit;
}

int32_t jc_process_pb_redirect_error_stream(int64_t o) {
  return jc_pb_of(o)->redirect_error_stream;
}

void jc_process_pb_set_redirect_error_stream(int64_t o, int32_t v) {
  jc_pb_of(o)->redirect_error_stream = v != 0;
}

/* -------------------------------------------------------------- Process state */

typedef struct jc_process {
  int32_t pid;
  int32_t exited;
  int32_t exit_code;
  int32_t _pad;
  int32_t ppid;
  int32_t _pad2;
  int64_t start_ms;
  char *cmd;
  char *cmdline;
  char **args;
  int32_t nargs;
  int32_t _pad3;
  int64_t stdin_stream;
  int64_t stdout_stream;
  int64_t stderr_stream;
  int64_t handle_obj;
  int64_t proc_obj;
  pthread_mutex_t mu;
  struct jc_process *next;
} jc_process;

typedef struct jc_proc_handle {
  int32_t pid;
  int32_t _pad;
  jc_process *proc;
} jc_proc_handle;

typedef struct jc_proc_info {
  int32_t has_cmd, has_cmdline, has_args, has_start, has_cpu, has_user;
  int32_t _pad;
  int64_t cmd;
  int64_t cmdline;
  int64_t args;
  int64_t start_sec;
  int32_t start_nano;
  int32_t _pad2;
  int64_t cpu_ms;
  int64_t user;
} jc_proc_info;

static pthread_mutex_t g_proc_list_mu = PTHREAD_MUTEX_INITIALIZER;
static jc_process *g_proc_list;
static int64_t g_null_input;
static int64_t g_null_output;

static int64_t jc_p_null_input(void) {
  if (g_null_input == 0) g_null_input = jc_input_stream_bytes("", 0);
  return g_null_input;
}

static void jc_p_noop_write(void *ctx, const void *src, int32_t n) {
  (void)ctx; (void)src; (void)n;
  jc_p_throw_io("Stream closed");
}
static void jc_p_noop_notify(void *ctx) { (void)ctx; }

static int64_t jc_p_null_output(void) {
  if (g_null_output == 0) {
    g_null_output = jc_output_stream_callback(NULL, jc_p_noop_write, jc_p_noop_notify, jc_p_noop_notify);
  }
  return g_null_output;
}

typedef struct jc_pipe_fd {
  int fd;
  int32_t closed;
  int32_t _pad;
} jc_pipe_fd;

static void jc_p_stdin_write(void *ctx, const void *src, int32_t n) {
  jc_pipe_fd *p = (jc_pipe_fd *)ctx;
  if (p == NULL || p->closed || p->fd < 0) {
    jc_p_throw_io("Stream closed");
    return;
  }
  const char *s = (const char *)src;
  int32_t left = n;
  while (left > 0) {
    int w;
#ifdef _WIN32
    w = _write(p->fd, s, (unsigned int)left);
#else
    w = (int)write(p->fd, s, (size_t)left);
#endif
    if (w < 0) {
      if (errno == EINTR) continue;
      jc_p_throw_io(strerror(errno));
      return;
    }
    s += w;
    left -= w;
  }
}

static void jc_p_stdin_close(void *ctx) {
  jc_pipe_fd *p = (jc_pipe_fd *)ctx;
  if (p == NULL || p->closed) return;
  p->closed = 1;
  if (p->fd >= 0) {
#ifdef _WIN32
    _close(p->fd);
#else
    close(p->fd);
#endif
    p->fd = -1;
  }
}

static int64_t jc_p_pipe_output_stream(int fd) {
  jc_pipe_fd *p = (jc_pipe_fd *)GC_MALLOC(sizeof(jc_pipe_fd));
  p->fd = fd;
  p->closed = 0;
  return jc_output_stream_callback(p, jc_p_stdin_write, jc_p_noop_notify, jc_p_stdin_close);
}

static int64_t jc_p_pipe_input_stream(int fd) {
#ifdef _WIN32
  FILE *fp = _fdopen(fd, "rb");
#else
  FILE *fp = fdopen(fd, "rb");
#endif
  if (fp == NULL) return jc_p_null_input();
  return jc_stream_from_file(fp, 1);
}

static jc_process *jc_p_find_tracked(int32_t pid) {
  jc_process *out = NULL;
  pthread_mutex_lock(&g_proc_list_mu);
  for (jc_process *p = g_proc_list; p != NULL; p = p->next) {
    if (p->pid == pid && !p->exited) {
      out = p;
      break;
    }
  }
  pthread_mutex_unlock(&g_proc_list_mu);
  return out;
}

static void jc_p_ensure_reaper(void);

static void jc_p_register(jc_process *p) {
  pthread_mutex_lock(&g_proc_list_mu);
  p->next = g_proc_list;
  g_proc_list = p;
  pthread_mutex_unlock(&g_proc_list_mu);
  jc_p_ensure_reaper();
}

static jc_process *jc_proc_of(int64_t o) {
  if (o == 0) jc_p_throw_npe("process is null");
  jc_process *p = *(jc_process **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_p_throw_io("process has no native state");
  return p;
}

static jc_proc_handle *jc_handle_of(int64_t o) {
  if (o == 0) jc_p_throw_npe("handle is null");
  jc_proc_handle *h = *(jc_proc_handle **)((char *)(intptr_t)o + 8);
  if (h == NULL) jc_p_throw_npe("handle state is null");
  return h;
}

static void jc_p_record_exit(jc_process *p, int status) {
  p->exited = 1;
#ifndef _WIN32
  if (WIFEXITED(status)) p->exit_code = WEXITSTATUS(status);
  else if (WIFSIGNALED(status)) p->exit_code = 128 + WTERMSIG(status);
  else p->exit_code = 0;
#else
  (void)status;
  p->exit_code = 0;
#endif
}

static int32_t jc_p_poll_locked(jc_process *p) {
  if (p->exited) return 1;
#ifndef _WIN32
  int status = 0;
  pid_t r = waitpid((pid_t)p->pid, &status, WNOHANG);
  if (r == (pid_t)p->pid) {
    jc_p_record_exit(p, status);
  }
#else
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)p->pid);
  if (h != NULL) {
    DWORD code = 0;
    if (GetExitCodeProcess(h, &code) && code != STILL_ACTIVE) {
      p->exited = 1;
      p->exit_code = (int32_t)code;
    }
    CloseHandle(h);
  }
#endif
  return p->exited;
}

static int32_t jc_p_poll(jc_process *p) {
  if (p == NULL) return 0;
  pthread_mutex_lock(&p->mu);
  int32_t done = jc_p_poll_locked(p);
  pthread_mutex_unlock(&p->mu);
  return done;
}

/* timeout_ms < 0 waits forever; returns 1 when exited. */
static int32_t jc_p_wait_ms(jc_process *p, int64_t timeout_ms) {
  if (p == NULL) return 0;
  uint64_t deadline = 0;
  int32_t timed = timeout_ms >= 0;
  if (timed) deadline = jc_clock_monotonic_ns() + (uint64_t)timeout_ms * 1000000ull;
  for (;;) {
    pthread_mutex_lock(&p->mu);
    int32_t done = jc_p_poll_locked(p);
    pthread_mutex_unlock(&p->mu);
    if (done) return 1;
    if (timed) {
      if (timeout_ms == 0) return 0;
      uint64_t now = jc_clock_monotonic_ns();
      if (now >= deadline) return 0;
    }
    jc_sleep_ns(1000000ull);
  }
}

static int32_t jc_p_pid_alive(int32_t pid);
static jc_process *jc_p_find_tracked(int32_t pid);

static void *jc_p_reaper_thread(void *arg) {
  (void)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  for (;;) {
    pthread_mutex_lock(&g_proc_list_mu);
    for (jc_process *p = g_proc_list; p != NULL; p = p->next) {
      pthread_mutex_lock(&p->mu);
      (void)jc_p_poll_locked(p);
      pthread_mutex_unlock(&p->mu);
    }
    pthread_mutex_unlock(&g_proc_list_mu);
    jc_sleep_ns(5000000ull);
  }
  return NULL;
}

static void jc_p_ensure_reaper(void) {
  static pthread_mutex_t start_mu = PTHREAD_MUTEX_INITIALIZER;
  static int32_t started;
  if (__atomic_load_n(&started, __ATOMIC_ACQUIRE)) return;
  pthread_mutex_lock(&start_mu);
  if (!started) {
    pthread_t tid;
#ifndef JC_NO_GC
    int rc = GC_pthread_create(&tid, NULL, jc_p_reaper_thread, NULL);
#else
    int rc = pthread_create(&tid, NULL, jc_p_reaper_thread, NULL);
#endif
    if (rc == 0) {
      pthread_detach(tid);
      __atomic_store_n(&started, 1, __ATOMIC_RELEASE);
    }
  }
  pthread_mutex_unlock(&start_mu);
}

/* --------------------------------------------------------- Start a process */

#ifdef _WIN32
static int32_t jc_p_pid_alive(int32_t pid) {
  if (pid <= 0) return 0;
  jc_process *p = jc_p_find_tracked(pid);
  if (p != NULL) return !jc_p_poll(p);
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
  if (h == NULL) return 0;
  DWORD code = 0;
  int32_t alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
  CloseHandle(h);
  return alive;
}
static int32_t jc_p_send_signal(int32_t pid, int32_t sig) {
  (void)sig;
  if (pid <= 0) return 0;
  HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, (DWORD)pid);
  if (h == NULL) return 0;
  int32_t ok = TerminateProcess(h, 1) != 0;
  CloseHandle(h);
  return ok;
}
#else
static int32_t jc_p_pid_alive(int32_t pid) {
  if (pid <= 0) return 0;
  jc_process *p = jc_p_find_tracked(pid);
  if (p != NULL) return !jc_p_poll(p);
  if (kill((pid_t)pid, 0) == 0) return 1;
  return errno == EPERM;
}
static int32_t jc_p_send_signal(int32_t pid, int32_t sig) {
  if (pid <= 0) return 0;
  return kill((pid_t)pid, sig) == 0;
}
#endif

static char *jc_p_find_in_path(const char *cmd, char **envp) {
  if (cmd == NULL) return NULL;
  if (strchr(cmd, '/') != NULL || strchr(cmd, '\\') != NULL) return jc_p_strdup(cmd);
  const char *path = NULL;
  for (char **e = envp; e != NULL && *e != NULL; e++) {
    if (strncmp(*e, "PATH=", 5) == 0) {
      path = *e + 5;
      break;
    }
  }
  if (path == NULL || *path == '\0') path = "/usr/local/bin:/usr/bin:/bin";
  const char *s = path;
  while (1) {
    const char *sep = strchr(s, ':');
#ifdef _WIN32
    const char *ssep = strchr(s, ';');
    if (ssep != NULL && (sep == NULL || ssep < sep)) sep = ssep;
#endif
    size_t len = sep != NULL ? (size_t)(sep - s) : strlen(s);
    size_t clen = strlen(cmd);
    char *cand = (char *)malloc(len + clen + 2);
    if (len > 0) memcpy(cand, s, len);
    cand[len] = '/';
    memcpy(cand + len + 1, cmd, clen + 1);
    struct stat st;
    if (stat(cand, &st) == 0 && !S_ISDIR(st.st_mode)) return cand;
    free(cand);
    if (sep == NULL) break;
    s = sep + 1;
  }
  return jc_p_strdup(cmd);
}

#ifndef _WIN32
static int jc_p_open_redirect(jc_redirect_state *r, int for_read) {
  int flags = 0;
  int kind = r->kind;
  if (for_read) {
    if (kind != JC_REDIR_READ && kind != JC_REDIR_DISCARD) return -1;
    flags = O_RDONLY;
  } else {
    if (kind != JC_REDIR_WRITE && kind != JC_REDIR_APPEND && kind != JC_REDIR_DISCARD) return -1;
    flags = O_WRONLY | O_CREAT | (kind == JC_REDIR_APPEND ? O_APPEND : O_TRUNC);
  }
  const char *path = NULL;
  int64_t file = r->file;
  if (kind == JC_REDIR_DISCARD && file == 0) {
    path = "/dev/null";
  } else {
    if (file == 0) return -1;
    char *p = jc_p_cstr(jc_file_getPath(file));
    if (p == NULL) return -1;
    int fd = open(p, flags, 0666);
    free(p);
    return fd;
  }
  return open(path, flags, 0666);
}

static int jc_p_close_fd(int fd) {
  if (fd >= 0) close(fd);
  return -1;
}
#endif

static void jc_p_copy_state_strings(jc_process *p, char **argv, int argc, char **envp) {
  (void)envp;
  if (argc <= 0) return;
  p->cmd = jc_p_strdup(argv[0]);
  size_t total = 0;
  for (int i = 0; i < argc; i++) total += strlen(argv[i]) + (i > 0 ? 1 : 0);
  char *line = (char *)malloc(total + 1);
  line[0] = '\0';
  for (int i = 0; i < argc; i++) {
    if (i > 0) strcat(line, " ");
    strcat(line, argv[i]);
  }
  p->cmdline = line;
  p->nargs = argc > 1 ? argc - 1 : 0;
  if (p->nargs > 0) {
    p->args = (char **)malloc(sizeof(char *) * (size_t)p->nargs);
    for (int i = 1; i < argc; i++) p->args[i - 1] = jc_p_strdup(argv[i]);
  }
}

static int64_t jc_p_start_state(jc_pb_state *pb, int override_in, int override_out) {
#if defined(JC_RESTRICT_PROCESS)
  (void)pb;
  (void)override_in;
  (void)override_out;
  jc_p_throw_io("Process creation is not supported on iOS");
  return 0;
#elif !defined(_WIN32)
  if (pb == NULL || pb->command == 0) jc_p_throw_npe("command is null");
  int32_t argc = jc_p_list_size(pb->command);
  if (argc <= 0) jc_p_throw_iob("Index 0 out of bounds for length 0");
  if (jc_system_getSecurityManager() != 0) {
    int64_t first = jc_p_list_get(pb->command, 0);
    char *cmd = jc_p_cstr(first);
    jc_security_check_exec(cmd);
    free(cmd);
  }
  char **argv = (char **)malloc(sizeof(char *) * (size_t)(argc + 1));
  for (int32_t i = 0; i < argc; i++) {
    int64_t s = jc_p_list_get(pb->command, i);
    if (s == 0) {
      for (int32_t j = 0; j < i; j++) free(argv[j]);
      free(argv);
      jc_p_throw_npe("command element is null");
    }
    argv[i] = jc_p_cstr(s);
  }
  argv[argc] = NULL;

  int32_t envc = jc_map_size(pb->environment);
  char **envp = (char **)malloc(sizeof(char *) * (size_t)(envc + 1));
  int32_t ei = 0;
  if (envc > 0) {
    int64_t keys = jc_map_keySet(pb->environment);
    int64_t it = jc_set_iterator(keys);
    while (jc_iter_hasNext(it)) {
      int64_t k = jc_iter_next(it);
      int64_t v = jc_map_get(pb->environment, k);
      if (k == 0 || v == 0) {
        for (int i = 0; i < argc; i++) free(argv[i]);
        free(argv);
        for (int i = 0; i < ei; i++) free(envp[i]);
        free(envp);
        jc_p_throw_npe("environment variable name or value is null");
      }
      char *ks = jc_p_cstr(k);
      char *vs = jc_p_cstr(v);
      size_t klen = strlen(ks), vlen = strlen(vs);
      int bad_key = strchr(ks, '=') != NULL;
      for (size_t z = 0; z < klen; z++) if (ks[z] == '=') bad_key = 1;
      if (bad_key) {
        char msg[256];
        snprintf(msg, sizeof msg, "Invalid environment variable name: \"%s\"", ks);
        free(ks); free(vs);
        for (int i = 0; i < argc; i++) free(argv[i]);
        free(argv);
        for (int i = 0; i < ei; i++) free(envp[i]);
        free(envp);
        jc_p_throw_iae(msg);
      }
      size_t n = klen + vlen + 2;
      char *entry = (char *)malloc(n);
      snprintf(entry, n, "%s=%s", ks, vs);
      envp[ei++] = entry;
      free(ks);
      free(vs);
    }
  }
  envp[ei] = NULL;

  char *dirpath = NULL;
  if (pb->directory != 0) {
    dirpath = jc_p_cstr(jc_file_getPath(pb->directory));
    struct stat st;
    if (dirpath == NULL || stat(dirpath, &st) != 0 || !S_ISDIR(st.st_mode)) {
      char msg[512];
      snprintf(msg, sizeof msg, "Cannot run program \"%s\" (in directory \"%s\"): Not a directory",
               argv[0] ? argv[0] : "", dirpath ? dirpath : "");
      for (int i = 0; i < argc; i++) free(argv[i]);
      free(argv);
      for (int i = 0; i < ei; i++) free(envp[i]);
      free(envp);
      free(dirpath);
      jc_p_throw_io(msg);
      return 0;
    }
  }

  char *resolved = jc_p_find_in_path(argv[0], envp);
  if (resolved == NULL) resolved = jc_p_strdup(argv[0]);

  jc_redirect_state *rin = jc_redir_of(pb->redirect_in);
  jc_redirect_state *rout = jc_redir_of(pb->redirect_out);
  jc_redirect_state *rerr = jc_redir_of(pb->redirect_err);

  int pipe_in[2] = {-1, -1}, pipe_out[2] = {-1, -1}, pipe_err[2] = {-1, -1};
  int child_in = -1, child_out = -1, child_err = -1;
  int parent_stdin = -1, parent_stdout = -1, parent_stderr = -1;
  int merge_to_stdout = 0;
  int fail = 0;
  char fail_msg[512];
  fail_msg[0] = '\0';

  /* stdin */
  if (rin->kind == JC_REDIR_PIPE) {
    if (override_in >= 0) {
      child_in = override_in;
      override_in = -1;
    } else if (pipe(pipe_in) == 0) {
      child_in = pipe_in[0];
      parent_stdin = pipe_in[1];
    } else fail = 1;
  } else if (rin->kind == JC_REDIR_INHERIT) {
    /* inherited */
  } else {
    child_in = jc_p_open_redirect(rin, 1);
    if (child_in < 0) fail = 1;
  }

  /* stdout */
  if (!fail) {
    if (rout->kind == JC_REDIR_PIPE) {
      if (override_out >= 0) {
        child_out = override_out;
        override_out = -1;
      } else if (pipe(pipe_out) == 0) {
        child_out = pipe_out[1];
        parent_stdout = pipe_out[0];
      } else fail = 1;
    } else if (rout->kind == JC_REDIR_INHERIT) {
      /* inherited */
    } else {
      child_out = jc_p_open_redirect(rout, 0);
      if (child_out < 0) fail = 1;
    }
  }

  /* stderr */
  if (!fail) {
    if (pb->redirect_error_stream) {
      if (child_out >= 0) child_err = child_out;
      else if (rout->kind == JC_REDIR_INHERIT) merge_to_stdout = 1;
      else merge_to_stdout = 1;
    } else if (rerr->kind == JC_REDIR_PIPE) {
      if (pipe(pipe_err) == 0) {
        child_err = pipe_err[1];
        parent_stderr = pipe_err[0];
      } else fail = 1;
    } else if (rerr->kind == JC_REDIR_INHERIT) {
      /* inherited */
    } else {
      child_err = jc_p_open_redirect(rerr, 0);
      if (child_err < 0) fail = 1;
    }
  }

  if (fail) {
    snprintf(fail_msg, sizeof fail_msg, "Cannot run program \"%s\": %s",
             argv[0] ? argv[0] : "", strerror(errno));
    jc_p_close_fd(child_in);
    jc_p_close_fd(child_out);
    if (child_err >= 0 && child_err != child_out) jc_p_close_fd(child_err);
    jc_p_close_fd(parent_stdin);
    jc_p_close_fd(parent_stdout);
    jc_p_close_fd(parent_stderr);
    jc_p_close_fd(override_in);
    jc_p_close_fd(override_out);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    for (int i = 0; i < ei; i++) free(envp[i]);
    free(envp);
    free(dirpath);
    free(resolved);
    jc_p_throw_io(fail_msg);
    return 0;
  }

  int errpipe[2];
  if (pipe(errpipe) != 0) {
    snprintf(fail_msg, sizeof fail_msg, "Cannot run program \"%s\": %s",
             argv[0] ? argv[0] : "", strerror(errno));
    jc_p_close_fd(child_in);
    jc_p_close_fd(child_out);
    if (child_err >= 0 && child_err != child_out) jc_p_close_fd(child_err);
    jc_p_close_fd(parent_stdin);
    jc_p_close_fd(parent_stdout);
    jc_p_close_fd(parent_stderr);
    jc_p_close_fd(override_in);
    jc_p_close_fd(override_out);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    for (int i = 0; i < ei; i++) free(envp[i]);
    free(envp);
    free(dirpath);
    free(resolved);
    jc_p_throw_io(fail_msg);
    return 0;
  }
  fcntl(errpipe[1], F_SETFD, FD_CLOEXEC);

  pid_t pid = fork();
  if (pid < 0) {
    snprintf(fail_msg, sizeof fail_msg, "Cannot run program \"%s\": %s",
             argv[0] ? argv[0] : "", strerror(errno));
    close(errpipe[0]);
    close(errpipe[1]);
    jc_p_close_fd(child_in);
    jc_p_close_fd(child_out);
    if (child_err >= 0 && child_err != child_out) jc_p_close_fd(child_err);
    jc_p_close_fd(parent_stdin);
    jc_p_close_fd(parent_stdout);
    jc_p_close_fd(parent_stderr);
    jc_p_close_fd(override_in);
    jc_p_close_fd(override_out);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    for (int i = 0; i < ei; i++) free(envp[i]);
    free(envp);
    free(dirpath);
    free(resolved);
    jc_p_throw_io(fail_msg);
    return 0;
  }

  if (pid == 0) {
    close(errpipe[0]);
    int e = 0;
    if (dirpath != NULL && chdir(dirpath) != 0) {
      e = errno;
      (void)write(errpipe[1], &e, sizeof e);
      _exit(127);
    }
    if (child_in >= 0 && child_in != 0 && dup2(child_in, 0) < 0) {
      e = errno;
      (void)write(errpipe[1], &e, sizeof e);
      _exit(127);
    }
    if (child_out >= 0 && child_out != 1 && dup2(child_out, 1) < 0) {
      e = errno;
      (void)write(errpipe[1], &e, sizeof e);
      _exit(127);
    }
    if (merge_to_stdout) {
      if (dup2(1, 2) < 0) {
        e = errno;
        (void)write(errpipe[1], &e, sizeof e);
        _exit(127);
      }
    } else if (child_err >= 0 && child_err != 2 && dup2(child_err, 2) < 0) {
      e = errno;
      (void)write(errpipe[1], &e, sizeof e);
      _exit(127);
    }
    signal(SIGPIPE, SIG_DFL);
    long maxfd = sysconf(_SC_OPEN_MAX);
    if (maxfd < 0 || maxfd > 65536) maxfd = 65536;
    for (int fd = 3; fd < (int)maxfd; fd++) {
      if (fd != errpipe[1]) close(fd);
    }
    execve(resolved, argv, envp);
    e = errno;
    (void)write(errpipe[1], &e, sizeof e);
    _exit(127);
  }

  close(errpipe[1]);
  int child_errno = 0;
  ssize_t got;
  do {
    got = read(errpipe[0], &child_errno, sizeof child_errno);
  } while (got < 0 && errno == EINTR);
  close(errpipe[0]);

  if (got > 0) {
    snprintf(fail_msg, sizeof fail_msg, "Cannot run program \"%s\": %s",
             argv[0] ? argv[0] : "", strerror(child_errno));
    jc_p_close_fd(child_in);
    jc_p_close_fd(child_out);
    if (child_err >= 0 && child_err != child_out) jc_p_close_fd(child_err);
    jc_p_close_fd(parent_stdin);
    jc_p_close_fd(parent_stdout);
    jc_p_close_fd(parent_stderr);
    jc_p_close_fd(override_in);
    jc_p_close_fd(override_out);
    int status = 0;
    waitpid(pid, &status, 0);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    for (int i = 0; i < ei; i++) free(envp[i]);
    free(envp);
    free(dirpath);
    free(resolved);
    jc_p_throw_io(fail_msg);
    return 0;
  }

  /* Parent closes the child-side descriptors. */
  jc_p_close_fd(child_in);
  jc_p_close_fd(child_out);
  if (child_err >= 0 && child_err != child_out) jc_p_close_fd(child_err);
  jc_p_close_fd(override_in);
  jc_p_close_fd(override_out);

  jc_process *p = (jc_process *)GC_MALLOC(sizeof(jc_process));
  memset(p, 0, sizeof *p);
  p->pid = (int32_t)pid;
  p->ppid = (int32_t)getpid();
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  p->start_ms = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
  jc_p_copy_state_strings(p, argv, argc, envp);
  pthread_mutex_init(&p->mu, NULL);

  p->stdin_stream = parent_stdin >= 0 ? jc_p_pipe_output_stream(parent_stdin) : jc_p_null_output();
  p->stdout_stream = parent_stdout >= 0 ? jc_p_pipe_input_stream(parent_stdout) : jc_p_null_input();
  p->stderr_stream = parent_stderr >= 0 ? jc_p_pipe_input_stream(parent_stderr) : jc_p_null_input();

  jc_p_register(p);

  int64_t proc_obj = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/lang/Process"));
  *(jc_process **)((char *)(intptr_t)proc_obj + 8) = p;
  p->proc_obj = proc_obj;

  for (int i = 0; i < argc; i++) free(argv[i]);
  free(argv);
  for (int i = 0; i < ei; i++) free(envp[i]);
  free(envp);
  free(dirpath);
  free(resolved);
  return proc_obj;
#else
  (void)override_in;
  (void)override_out;
  jc_p_throw_io("Process creation is not supported on Windows");
  return 0;
#endif
}

int64_t jc_process_pb_start(int64_t o) {
  jc_pb_state *pb = jc_pb_of(o);
  return jc_p_start_state(pb, -1, -1);
}

/* Wrap an already-running child with inherited pipe descriptors so JDI's
   launched VirtualMachine.process() exposes the same Process surface. */
int64_t jc_process_from_fds(int32_t pid, int32_t stdin_fd, int32_t stdout_fd,
                            int32_t stderr_fd, char **argv, int32_t argc) {
  jc_process *p = (jc_process *)GC_MALLOC(sizeof(jc_process));
  if (p == NULL) jc_p_throw_io("out of memory");
  memset(p, 0, sizeof *p);
  p->pid = pid;
#ifdef _WIN32
  p->ppid = (int32_t)GetCurrentProcessId();
  p->start_ms = (int64_t)GetTickCount64();
#else
  p->ppid = (int32_t)getpid();
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  p->start_ms = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
  jc_p_copy_state_strings(p, argv, argc, NULL);
  pthread_mutex_init(&p->mu, NULL);
  p->stdin_stream = stdin_fd >= 0 ? jc_p_pipe_output_stream(stdin_fd) : jc_p_null_output();
  p->stdout_stream = stdout_fd >= 0 ? jc_p_pipe_input_stream(stdout_fd) : jc_p_null_input();
  p->stderr_stream = stderr_fd >= 0 ? jc_p_pipe_input_stream(stderr_fd) : jc_p_null_input();
  jc_p_register(p);
  int64_t proc_obj = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/lang/Process"));
  *(jc_process **)((char *)(intptr_t)proc_obj + 8) = p;
  p->proc_obj = proc_obj;
  return proc_obj;
}

int64_t jc_process_pb_startPipeline(int64_t listObj) {
#ifndef _WIN32

  if (listObj == 0) jc_p_throw_npe("builders is null");
  int32_t n = jc_p_list_size(listObj);
  int64_t out = jc_p_new_list();
  if (n == 0) return out;
  jc_pb_state **pbs = (jc_pb_state **)malloc(sizeof(jc_pb_state *) * (size_t)n);
  for (int32_t i = 0; i < n; i++) {
    int64_t bo = jc_p_list_get(listObj, i);
    if (bo == 0) {
      free(pbs);
      jc_p_throw_npe("builder is null");
    }
    pbs[i] = jc_pb_of(bo);
    if (i < n - 1 && jc_redir_of(pbs[i]->redirect_out)->kind != JC_REDIR_PIPE) {
      free(pbs);
      jc_p_throw_iae("builder redirectOutput() must be PIPE except for the last builder");
    }
    if (i > 0 && jc_redir_of(pbs[i]->redirect_in)->kind != JC_REDIR_PIPE) {
      free(pbs);
      jc_p_throw_iae("builder redirectInput() must be PIPE except for the first builder");
    }
  }
  int prev_read = -1;
  for (int32_t i = 0; i < n; i++) {
    int next_pipe[2] = {-1, -1};
    int next_write = -1;
    if (i < n - 1) {
      if (pipe(next_pipe) != 0) {
        if (prev_read >= 0) close(prev_read);
        free(pbs);
        jc_p_throw_io(strerror(errno));
      }
      next_write = next_pipe[1];
    }
    int64_t proc;
    /* jc_p_start_state takes ownership of the overrides on both success and
       failure, so clear our references as soon as it is called. */
    int in_fd = (i > 0) ? prev_read : -1;
    int out_fd = next_write;
    prev_read = (i < n - 1) ? next_pipe[0] : -1;
    proc = jc_p_start_state(pbs[i], in_fd, out_fd);
    jc_list_add(out, proc);
  }
  free(pbs);
  return out;
#else
  (void)listObj;
  jc_p_throw_io("Process pipelines are not supported on Windows");
  return 0;
#endif
}

/* -------------------------------------------------------------- Process Java API */

int64_t jc_process_getOutputStream(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return p->stdin_stream != 0 ? p->stdin_stream : jc_p_null_output();
}

int64_t jc_process_getInputStream(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return p->stdout_stream != 0 ? p->stdout_stream : jc_p_null_input();
}

int64_t jc_process_getErrorStream(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return p->stderr_stream != 0 ? p->stderr_stream : jc_p_null_input();
}

static int64_t jc_p_make_buffered_reader(int64_t in, int64_t charset) {
  jc_class *k = jc_p_class("java/io/InputStreamReader");
  int64_t isr = (int64_t)(intptr_t)jc_alloc(k);
  if (charset != 0) jc_reader_wrap_stream_charset(isr, in, charset);
  else jc_reader_wrap_stream(isr, in);
  jc_class *bk = jc_p_class("java/io/BufferedReader");
  int64_t br = (int64_t)(intptr_t)jc_alloc(bk);
  jc_reader_wrap(br, isr);
  return br;
}

static int64_t jc_p_make_buffered_writer(int64_t out, int64_t charset) {
  jc_class *k = jc_p_class("java/io/OutputStreamWriter");
  int64_t osw = (int64_t)(intptr_t)jc_alloc(k);
  if (charset != 0) jc_writer_stream_init_charset(osw, out, charset);
  else jc_writer_stream_init(osw, out);
  jc_class *bk = jc_p_class("java/io/BufferedWriter");
  int64_t bw = (int64_t)(intptr_t)jc_alloc(bk);
  jc_writer_wrap(bw, osw);
  return bw;
}

int64_t jc_process_inputReader(int64_t o) {
  return jc_p_make_buffered_reader(jc_process_getInputStream(o), 0);
}
int64_t jc_process_inputReader_cs(int64_t o, int64_t cs) {
  if (cs == 0) jc_p_throw_npe("charset is null");
  return jc_p_make_buffered_reader(jc_process_getInputStream(o), cs);
}
int64_t jc_process_errorReader(int64_t o) {
  return jc_p_make_buffered_reader(jc_process_getErrorStream(o), 0);
}
int64_t jc_process_errorReader_cs(int64_t o, int64_t cs) {
  if (cs == 0) jc_p_throw_npe("charset is null");
  return jc_p_make_buffered_reader(jc_process_getErrorStream(o), cs);
}
int64_t jc_process_outputWriter(int64_t o) {
  return jc_p_make_buffered_writer(jc_process_getOutputStream(o), 0);
}
int64_t jc_process_outputWriter_cs(int64_t o, int64_t cs) {
  if (cs == 0) jc_p_throw_npe("charset is null");
  return jc_p_make_buffered_writer(jc_process_getOutputStream(o), cs);
}

static int32_t jc_p_wait_ms_interruptible(jc_process *p, int64_t timeout_ms) {
  if (p == NULL) return 0;
  uint64_t deadline = 0;
  int32_t timed = timeout_ms >= 0;
  if (timed) deadline = jc_clock_monotonic_ns() + (uint64_t)timeout_ms * 1000000ull;
  for (;;) {
    if (jc_thread_interrupted_clear()) {
      jc_class *k = jc_class_for_name("java/lang/InterruptedException");
      if (k == NULL) k = jc_p_class("java/lang/Exception");
      jc_throw_class(k, NULL);
      return 0;
    }
    pthread_mutex_lock(&p->mu);
    int32_t done = jc_p_poll_locked(p);
    pthread_mutex_unlock(&p->mu);
    if (done) return 1;
    if (timed) {
      if (timeout_ms == 0) return 0;
      if (jc_clock_monotonic_ns() >= deadline) return 0;
    }
    jc_sleep_ns(1000000ull);
  }
}

int32_t jc_process_waitFor(int64_t o) {
  jc_process *p = jc_proc_of(o);
  jc_p_wait_ms_interruptible(p, -1);
  return p->exit_code;
}

int32_t jc_process_waitFor_timeout(int64_t o, int64_t timeout, int64_t unit) {
  jc_process *p = jc_proc_of(o);
  int64_t ms = jc_timeunit_toMillis(unit, timeout);
  if (ms < 0) ms = 0;
  return jc_p_wait_ms_interruptible(p, ms);
}

int32_t jc_process_exitValue(int64_t o) {
  jc_process *p = jc_proc_of(o);
  if (!jc_p_wait_ms(p, 0)) {
    jc_class *k = jc_class_for_name("java/lang/IllegalThreadStateException");
    if (k == NULL) k = jc_p_class("java/lang/IllegalStateException");
    jc_throw_class(k, "process hasn't exited");
  }
  return p->exit_code;
}

void jc_process_destroy(int64_t o) {
  jc_process *p = jc_proc_of(o);
  if (jc_p_poll(p)) return;
#ifndef _WIN32
  jc_p_send_signal(p->pid, SIGTERM);
#else
  jc_p_send_signal(p->pid, 15);
#endif
}

void jc_process_destroyForcibly(int64_t o) {
  jc_process *p = jc_proc_of(o);
  if (jc_p_poll(p)) return;
#ifndef _WIN32
  jc_p_send_signal(p->pid, SIGKILL);
#else
  jc_p_send_signal(p->pid, 9);
#endif
}

int32_t jc_process_supportsNormalTermination(int64_t o) {
  (void)o;
#ifndef _WIN32
  return 1;
#else
  return 0;
#endif
}

int32_t jc_process_isAlive(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return !jc_p_poll(p);
}

int64_t jc_process_pid(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return (int64_t)p->pid;
}

int64_t jc_process_toString(int64_t o) {
  jc_process *p = jc_proc_of(o);
  char buf[128];
  snprintf(buf, sizeof buf, "Process[pid=%d, exitValue=%d]", p->pid, p->exit_code);
  return jc_p_str(buf);
}

/* -------------------------------------------------------------- Handles */

static int64_t jc_p_make_handle(int32_t pid, jc_process *proc) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/lang/ProcessHandleImpl"));
  jc_proc_handle *h = (jc_proc_handle *)GC_MALLOC(sizeof(jc_proc_handle));
  h->pid = pid;
  h->proc = proc;
  *(jc_proc_handle **)((char *)(intptr_t)o + 8) = h;
  return o;
}

static int32_t jc_p_current_pid(void) {
#ifdef _WIN32
  return (int32_t)GetCurrentProcessId();
#else
  return (int32_t)getpid();
#endif
}

int64_t jc_process_handle_current(void) {
  static int64_t cached;
  static int32_t cached_pid;
  int32_t pid = jc_p_current_pid();
  if (cached == 0 || cached_pid != pid) {
    cached = jc_p_make_handle(pid, jc_p_find_tracked(pid));
    cached_pid = pid;
  }
  return cached;
}

int64_t jc_process_toHandle(int64_t o) {
  jc_process *p = jc_proc_of(o);
  if (p->handle_obj == 0) p->handle_obj = jc_p_make_handle(p->pid, p);
  return p->handle_obj;
}

int64_t jc_process_handle_of(int64_t pid) {
  if (pid <= 0 || pid > 0x7fffffffLL) return jc_optional_empty();
  jc_process *p = jc_p_find_tracked((int32_t)pid);
  if (!jc_p_pid_alive((int32_t)pid)) return jc_optional_empty();
  return jc_optional_of(jc_p_make_handle((int32_t)pid, p));
}

int64_t jc_process_handle_pid(int64_t o) {
  return (int64_t)jc_handle_of(o)->pid;
}

int32_t jc_process_handle_isAlive(int64_t o) {
  jc_proc_handle *h = jc_handle_of(o);
  if (h->proc != NULL) return !jc_p_poll(h->proc);
  return jc_p_pid_alive(h->pid);
}

int32_t jc_process_handle_supportsNormalTermination(int64_t o) {
  (void)jc_handle_of(o);
#ifndef _WIN32
  return 1;
#else
  return 0;
#endif
}

int32_t jc_process_handle_destroy(int64_t o) {
  jc_proc_handle *h = jc_handle_of(o);
  if (h->proc != NULL && jc_p_poll(h->proc)) return 0;
  if (!jc_process_handle_isAlive(o)) return 0;
#ifndef _WIN32
  return jc_p_send_signal(h->pid, SIGTERM);
#else
  return jc_p_send_signal(h->pid, 15);
#endif
}

int32_t jc_process_handle_destroyForcibly(int64_t o) {
  jc_proc_handle *h = jc_handle_of(o);
  if (h->proc != NULL && jc_p_poll(h->proc)) return 0;
  if (!jc_process_handle_isAlive(o)) return 0;
#ifndef _WIN32
  return jc_p_send_signal(h->pid, SIGKILL);
#else
  return jc_p_send_signal(h->pid, 9);
#endif
}

int32_t jc_process_handle_hashCode(int64_t o) {
  uint64_t pid = (uint64_t)jc_handle_of(o)->pid;
  return (int32_t)(pid ^ (pid >> 32));
}

int32_t jc_process_handle_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *kb = jc_class_of(b);
  if (kb == NULL || strcmp(kb->name, "java/lang/ProcessHandleImpl") != 0) return 0;
  return jc_handle_of(a)->pid == jc_handle_of(b)->pid;
}

int32_t jc_process_handle_compareTo(int64_t a, int64_t b) {
  if (b == 0) jc_p_throw_npe("other is null");
  jc_class *kb = jc_class_of(b);
  if (kb == NULL || strcmp(kb->name, "java/lang/ProcessHandleImpl") != 0) {
    jc_class *k = jc_class_for_name("java/lang/ClassCastException");
    if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
    jc_throw_class(k, "not a ProcessHandle");
    return 0;
  }
  int32_t pa = jc_handle_of(a)->pid;
  int32_t pb = jc_handle_of(b)->pid;
  return pa < pb ? -1 : pa > pb ? 1 : 0;
}

int64_t jc_process_handle_toString(int64_t o) {
  char buf[64];
  snprintf(buf, sizeof buf, "ProcessHandleImpl[%d]", jc_handle_of(o)->pid);
  return jc_p_str(buf);
}

/* ------------------------------------------------------------- /proc info */

typedef struct jc_proc_entry {
  int32_t pid;
  int32_t ppid;
} jc_proc_entry;

#ifdef __APPLE__
static int jc_p_apple_kinfo(int32_t pid, struct kinfo_proc *kp) {
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, pid};
  size_t sz = sizeof *kp;
  memset(kp, 0, sizeof *kp);
  if (sysctl(mib, 4, kp, &sz, NULL, 0) != 0) return 0;
  return kp->kp_proc.p_pid == (pid_t)pid;
}
#endif

static int32_t jc_p_read_ppid(int32_t pid) {
#ifdef __APPLE__
  struct kinfo_proc kp;
  if (!jc_p_apple_kinfo(pid, &kp)) return 0;
  return (int32_t)kp.kp_eproc.e_ppid;
#elif !defined(_WIN32)
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/stat", pid);
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) return 0;
  char buf[4096];
  size_t n = fread(buf, 1, sizeof buf - 1, f);
  fclose(f);
  buf[n] = '\0';
  char *rp = strrchr(buf, ')');
  if (rp == NULL) return 0;
  char *save = NULL;
  char *tok = strtok_r(rp + 1, " ", &save);
  if (tok == NULL) return 0;
  tok = strtok_r(NULL, " ", &save);
  if (tok == NULL) return 0;
  return atoi(tok);
#else
  (void)pid;
  return 0;
#endif
}

static int32_t jc_p_read_stat(int32_t pid, int32_t *ppid_out, int64_t *start_ticks,
                              int64_t *cpu_ticks) {
#ifdef __APPLE__
  struct kinfo_proc kp;
  if (!jc_p_apple_kinfo(pid, &kp)) {
    if (ppid_out != NULL) *ppid_out = 0;
    if (start_ticks != NULL) *start_ticks = 0;
    if (cpu_ticks != NULL) *cpu_ticks = 0;
    return 0;
  }
  if (ppid_out != NULL) *ppid_out = (int32_t)kp.kp_eproc.e_ppid;
  if (start_ticks != NULL) *start_ticks = 0;
  if (cpu_ticks != NULL) *cpu_ticks = 0;
  return 1;
#elif !defined(_WIN32)
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/stat", pid);
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) return 0;
  char buf[4096];
  size_t n = fread(buf, 1, sizeof buf - 1, f);
  fclose(f);
  buf[n] = '\0';
  char *rp = strrchr(buf, ')');
  if (rp == NULL) return 0;
  char *save = NULL;
  char *tok = strtok_r(rp + 1, " ", &save);
  int idx = 0;
  int32_t ppid = 0;
  int64_t utime = 0, stime = 0, start = 0;
  while (tok != NULL) {
    if (idx == 1) ppid = atoi(tok);
    else if (idx == 11) utime = strtoll(tok, NULL, 10);
    else if (idx == 12) stime = strtoll(tok, NULL, 10);
    else if (idx == 19) start = strtoll(tok, NULL, 10);
    idx++;
    if (idx > 19) break;
    tok = strtok_r(NULL, " ", &save);
  }
  if (ppid_out != NULL) *ppid_out = ppid;
  if (start_ticks != NULL) *start_ticks = start;
  if (cpu_ticks != NULL) *cpu_ticks = utime + stime;
  return 1;
#else
  (void)pid;
  if (ppid_out != NULL) *ppid_out = 0;
  if (start_ticks != NULL) *start_ticks = 0;
  if (cpu_ticks != NULL) *cpu_ticks = 0;
  return 0;
#endif
}

static int64_t jc_p_boot_time_sec(void) {
#ifndef _WIN32
  FILE *f = jc_sys_fopen("/proc/stat", "rb");
  if (f != NULL) {
    char line[256];
    while (fgets(line, sizeof line, f) != NULL) {
      if (strncmp(line, "btime ", 6) == 0) {
        long long t = strtoll(line + 6, NULL, 10);
        fclose(f);
        return (int64_t)t;
      }
    }
    fclose(f);
  }
#endif
  return 0;
}

static int32_t jc_p_read_cmdline(int32_t pid, char ***argv_out, int32_t *argc_out) {
#if defined(__APPLE__)
  int mib[3] = {CTL_KERN, KERN_PROCARGS2, pid};
  size_t size = 0;
  if (sysctl(mib, 3, NULL, &size, NULL, 0) != 0 || size < sizeof(int32_t)) return 0;
  char *raw = (char *)malloc(size);
  if (raw == NULL) return 0;
  if (sysctl(mib, 3, raw, &size, NULL, 0) != 0 || size < sizeof(int32_t)) {
    free(raw);
    return 0;
  }
  int32_t ac = 0;
  memcpy(&ac, raw, sizeof ac);
  if (ac <= 0 || ac > 4096) {
    free(raw);
    return 0;
  }
  size_t pos = sizeof(int32_t);
  while (pos < size && raw[pos] != '\0') pos++;
  while (pos < size && raw[pos] == '\0') pos++;
  char **argv = (char **)malloc(sizeof(char *) * (size_t)ac);
  int32_t count = 0;
  while (count < ac && pos < size) {
    size_t start = pos;
    while (pos < size && raw[pos] != '\0') pos++;
    size_t len = pos - start;
    char *arg = (char *)malloc(len + 1);
    if (len > 0) memcpy(arg, raw + start, len);
    arg[len] = '\0';
    argv[count++] = arg;
    if (pos < size) pos++;
  }
  free(raw);
  if (count == 0) {
    free(argv);
    return 0;
  }
  *argv_out = argv;
  *argc_out = count;
  return 1;
#elif !defined(_WIN32)
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/cmdline", pid);
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) return 0;
  char *buf = (char *)malloc(65536);
  size_t n = fread(buf, 1, 65535, f);
  fclose(f);
  if (n == 0) {
    free(buf);
    return 0;
  }
  buf[n] = '\0';
  int32_t cap = 8, count = 0;
  char **argv = (char **)malloc(sizeof(char *) * (size_t)cap);
  size_t pos = 0;
  while (pos < n) {
    size_t len = strlen(buf + pos);
    if (len == 0 && pos + 1 >= n) break;
    if (count == cap) {
      cap *= 2;
      argv = (char **)realloc(argv, sizeof(char *) * (size_t)cap);
    }
    argv[count++] = jc_p_strdup(buf + pos);
    pos += len + 1;
    if (len == 0) break;
  }
  free(buf);
  if (count == 0) {
    free(argv);
    return 0;
  }
  *argv_out = argv;
  *argc_out = count;
  return 1;
#else
  (void)pid; (void)argv_out; (void)argc_out;
  return 0;
#endif
}

static int64_t jc_p_read_user(int32_t pid) {
#ifdef __APPLE__
  struct kinfo_proc kp;
  if (jc_p_apple_kinfo(pid, &kp)) {
    uid_t uid = kp.kp_eproc.e_ucred.cr_uid;
    struct passwd *pw = getpwuid(uid);
    if (pw != NULL && pw->pw_name != NULL) return jc_p_str(pw->pw_name);
    char buf[32];
    snprintf(buf, sizeof buf, "%lu", (unsigned long)uid);
    return jc_p_str(buf);
  }
  struct passwd *pw = getpwuid(geteuid());
  if (pw != NULL && pw->pw_name != NULL) return jc_p_str(pw->pw_name);
  const char *u = getenv("USER");
  return u != NULL ? jc_p_str(u) : 0;
#elif !defined(_WIN32)
  char path[64];
  snprintf(path, sizeof path, "/proc/%d/status", pid);
  FILE *f = jc_sys_fopen(path, "rb");
  if (f != NULL) {
    char line[512];
    while (fgets(line, sizeof line, f) != NULL) {
      if (strncmp(line, "Uid:", 4) == 0) {
        unsigned long uid = strtoul(line + 4, NULL, 10);
        fclose(f);
        struct passwd *pw = getpwuid((uid_t)uid);
        if (pw != NULL && pw->pw_name != NULL) return jc_p_str(pw->pw_name);
        char buf[32];
        snprintf(buf, sizeof buf, "%lu", uid);
        return jc_p_str(buf);
      }
    }
    fclose(f);
  }
  struct passwd *pw = getpwuid(geteuid());
  if (pw != NULL && pw->pw_name != NULL) return jc_p_str(pw->pw_name);
  const char *u = getenv("USER");
  return u != NULL ? jc_p_str(u) : 0;
#else
  (void)pid;
  const char *u = getenv("USERNAME");
  if (u == NULL) u = getenv("USER");
  return u != NULL ? jc_p_str(u) : 0;
#endif
}

static int64_t jc_p_cmdline_join(char **argv, int32_t argc) {
  size_t total = 0;
  for (int32_t i = 0; i < argc; i++) total += strlen(argv[i]) + (i > 0 ? 1 : 0);
  char *buf = (char *)malloc(total + 1);
  buf[0] = '\0';
  for (int32_t i = 0; i < argc; i++) {
    if (i > 0) strcat(buf, " ");
    strcat(buf, argv[i]);
  }
  int64_t out = jc_p_str(buf);
  free(buf);
  return out;
}

static jc_proc_info *jc_p_gather_info(int32_t pid, jc_process *tracked) {
  jc_proc_info *in = (jc_proc_info *)GC_MALLOC(sizeof(jc_proc_info));
  memset(in, 0, sizeof *in);

  char **argv = NULL;
  int32_t argc = 0;
  if (jc_p_read_cmdline(pid, &argv, &argc)) {
    in->has_cmd = 1;
    in->cmd = jc_p_str(argv[0]);
    in->has_cmdline = 1;
    in->cmdline = jc_p_cmdline_join(argv, argc);
    in->has_args = 1;
    if (argc > 1) {
      in->args = jc_p_make_string_array(argv + 1, argc - 1);
    } else {
      in->args = jc_p_make_string_array(NULL, 0);
    }
    for (int32_t i = 0; i < argc; i++) free(argv[i]);
    free(argv);
  } else if (tracked != NULL) {
    if (tracked->cmd != NULL) {
      in->has_cmd = 1;
      in->cmd = jc_p_str(tracked->cmd);
    }
    if (tracked->cmdline != NULL) {
      in->has_cmdline = 1;
      in->cmdline = jc_p_str(tracked->cmdline);
    }
    in->has_args = 1;
    in->args = jc_p_make_string_array(tracked->args, tracked->nargs);
  }

  int32_t ppid = 0;
  int64_t start_ticks = 0, cpu_ticks = 0;
#ifdef __APPLE__
  struct kinfo_proc kp;
  if (jc_p_apple_kinfo(pid, &kp)) {
    in->has_start = 1;
    in->start_sec = (int64_t)kp.kp_proc.p_starttime.tv_sec;
    in->start_nano = (int32_t)kp.kp_proc.p_starttime.tv_usec * 1000;
    in->has_cpu = 1;
    if (pid == jc_p_current_pid()) {
      struct rusage ru;
      if (getrusage(RUSAGE_SELF, &ru) == 0) {
        in->cpu_ms = (int64_t)ru.ru_utime.tv_sec * 1000 + ru.ru_utime.tv_usec / 1000
                   + (int64_t)ru.ru_stime.tv_sec * 1000 + ru.ru_stime.tv_usec / 1000;
      }
    } else if (tracked != NULL) {
      in->cpu_ms = 0;
    }
  } else
#elif !defined(_WIN32)
  if (jc_p_read_stat(pid, &ppid, &start_ticks, &cpu_ticks)) {
    long hz = sysconf(_SC_CLK_TCK);
    if (hz <= 0) hz = 100;
    int64_t boot = jc_p_boot_time_sec();
    if (boot > 0) {
      in->has_start = 1;
      in->start_sec = boot + start_ticks / hz;
      in->start_nano = (int32_t)((start_ticks % hz) * 1000000000LL / hz);
    }
    in->has_cpu = 1;
    in->cpu_ms = cpu_ticks * 1000 / hz;
  } else
#endif
  if (tracked != NULL) {
    in->has_start = 1;
    in->start_sec = tracked->start_ms / 1000;
    in->start_nano = (int32_t)((tracked->start_ms % 1000) * 1000000);
    in->has_cpu = 1;
    in->cpu_ms = 0;
  }

  int64_t user = jc_p_read_user(pid);
  if (user != 0) {
    in->has_user = 1;
    in->user = user;
  }
  return in;
}

static int64_t jc_p_info_obj(jc_proc_info *in) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/lang/ProcessHandleImpl$Info"));
  *(jc_proc_info **)((char *)(intptr_t)o + 8) = in;
  return o;
}

static jc_proc_info *jc_p_info_of(int64_t o) {
  if (o == 0) jc_p_throw_npe("info is null");
  jc_proc_info *in = *(jc_proc_info **)((char *)(intptr_t)o + 8);
  if (in == NULL) jc_p_throw_npe("info state is null");
  return in;
}

int64_t jc_process_handle_info(int64_t o) {
  jc_proc_handle *h = jc_handle_of(o);
  return jc_p_info_obj(jc_p_gather_info(h->pid, h->proc != NULL ? h->proc : jc_p_find_tracked(h->pid)));
}

int64_t jc_process_info(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return jc_p_info_obj(jc_p_gather_info(p->pid, p));
}

int64_t jc_process_info_command(int64_t o) {
  jc_proc_info *in = jc_p_info_of(o);
  return in->has_cmd ? jc_optional_of(in->cmd) : jc_optional_empty();
}
int64_t jc_process_info_commandLine(int64_t o) {
  jc_proc_info *in = jc_p_info_of(o);
  return in->has_cmdline ? jc_optional_of(in->cmdline) : jc_optional_empty();
}
int64_t jc_process_info_arguments(int64_t o) {
  jc_proc_info *in = jc_p_info_of(o);
  return in->has_args ? jc_optional_of(in->args) : jc_optional_empty();
}
int64_t jc_process_info_startInstant(int64_t o) {
  jc_proc_info *in = jc_p_info_of(o);
  if (!in->has_start) return jc_optional_empty();
  return jc_optional_of(jc_instant_ofEpochSecondNano(in->start_sec, in->start_nano));
}
int64_t jc_process_info_totalCpuDuration(int64_t o) {
  jc_proc_info *in = jc_p_info_of(o);
  if (!in->has_cpu) return jc_optional_empty();
  return jc_optional_of(jc_duration_ofMillis(in->cpu_ms));
}
int64_t jc_process_info_user(int64_t o) {
  jc_proc_info *in = jc_p_info_of(o);
  return in->has_user ? jc_optional_of(in->user) : jc_optional_empty();
}

/* ---------------------------------------------------- Parent / children / all */

#ifndef _WIN32
static jc_proc_entry *jc_p_proc_table(int32_t *count_out) {
  int32_t cap = 64, count = 0;
  jc_proc_entry *list = (jc_proc_entry *)malloc(sizeof(jc_proc_entry) * (size_t)cap);
#ifdef __APPLE__
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
  size_t size = 0;
  if (sysctl(mib, 4, NULL, &size, NULL, 0) == 0 && size > 0) {
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(size);
    if (procs != NULL && sysctl(mib, 4, procs, &size, NULL, 0) == 0) {
      size_t n = size / sizeof(struct kinfo_proc);
      for (size_t i = 0; i < n; i++) {
        int32_t pid = (int32_t)procs[i].kp_proc.p_pid;
        if (pid <= 0) continue;
        if (count == cap) {
          cap *= 2;
          list = (jc_proc_entry *)realloc(list, sizeof(jc_proc_entry) * (size_t)cap);
        }
        list[count].pid = pid;
        list[count].ppid = (int32_t)procs[i].kp_eproc.e_ppid;
        count++;
      }
    }
    free(procs);
  }
  *count_out = count;
  return list;
#else
  DIR *d = opendir("/proc");
  if (d != NULL) {
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] < '0' || de->d_name[0] > '9') continue;
      char *end = NULL;
      long pid = strtol(de->d_name, &end, 10);
      if (end == NULL || *end != '\0' || pid <= 0) continue;
      int32_t ppid = 0;
      if (!jc_p_read_stat((int32_t)pid, &ppid, NULL, NULL)) continue;
      if (count == cap) {
        cap *= 2;
        list = (jc_proc_entry *)realloc(list, sizeof(jc_proc_entry) * (size_t)cap);
      }
      list[count].pid = (int32_t)pid;
      list[count].ppid = ppid;
      count++;
    }
    closedir(d);
  }
  *count_out = count;
  return list;
#endif
}
#endif

static int32_t jc_p_has_entry(jc_proc_entry *entries, int32_t count, int32_t pid) {
  for (int32_t i = 0; i < count; i++) if (entries[i].pid == pid) return 1;
  return 0;
}

static int64_t jc_p_handle_list_stream(int32_t *pids, int32_t count) {
  int64_t list = jc_p_new_list();
  for (int32_t i = 0; i < count; i++) {
    jc_process *p = jc_p_find_tracked(pids[i]);
    jc_list_add(list, jc_p_make_handle(pids[i], p));
  }
  return jc_stream_new(list, 0);
}

int64_t jc_process_handle_allProcesses(void) {
  int32_t self = jc_p_current_pid();
  int32_t count = 0;
#ifndef _WIN32
  jc_proc_entry *table = jc_p_proc_table(&count);
  int32_t *pids = (int32_t *)malloc(sizeof(int32_t) * (size_t)(count + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < count; i++) pids[n++] = table[i].pid;
  if (!jc_p_has_entry(table, count, self)) pids[n++] = self;
  /* simple insertion sort */
  for (int32_t i = 1; i < n; i++) {
    int32_t v = pids[i], j = i - 1;
    while (j >= 0 && pids[j] > v) { pids[j + 1] = pids[j]; j--; }
    pids[j + 1] = v;
  }
  free(table);
  int64_t out = jc_p_handle_list_stream(pids, n);
  free(pids);
  return out;
#else
  int32_t pids[1] = {self};
  return jc_p_handle_list_stream(pids, 1);
#endif
}

static int64_t jc_p_children_stream(int32_t pid, int32_t recursive) {
  int32_t count = 0;
#ifndef _WIN32
  jc_proc_entry *table = jc_p_proc_table(&count);
  int32_t *pids = (int32_t *)malloc(sizeof(int32_t) * (size_t)(count > 0 ? count : 1));
  int32_t n = 0;
  for (int32_t i = 0; i < count; i++) {
    if (!recursive) {
      if (table[i].ppid == pid) pids[n++] = table[i].pid;
    } else {
      int32_t cur = table[i].ppid;
      int hops = 0;
      int descendant = 0;
      while (cur > 1 && hops < 256) {
        if (cur == pid) { descendant = 1; break; }
        int32_t next = 0;
        for (int32_t j = 0; j < count; j++) if (table[j].pid == cur) { next = table[j].ppid; break; }
        if (next == cur || next == 0) break;
        cur = next;
        hops++;
      }
      if (descendant) pids[n++] = table[i].pid;
    }
  }
  for (int32_t i = 1; i < n; i++) {
    int32_t v = pids[i], j = i - 1;
    while (j >= 0 && pids[j] > v) { pids[j + 1] = pids[j]; j--; }
    pids[j + 1] = v;
  }
  free(table);
  int64_t out = jc_p_handle_list_stream(pids, n);
  free(pids);
  return out;
#else
  (void)pid; (void)recursive;
  return jc_p_handle_list_stream(NULL, 0);
#endif
}

int64_t jc_process_handle_children(int64_t o) {
  return jc_p_children_stream(jc_handle_of(o)->pid, 0);
}

int64_t jc_process_handle_descendants(int64_t o) {
  return jc_p_children_stream(jc_handle_of(o)->pid, 1);
}

int64_t jc_process_children(int64_t o) {
  return jc_p_children_stream(jc_proc_of(o)->pid, 0);
}

int64_t jc_process_descendants(int64_t o) {
  return jc_p_children_stream(jc_proc_of(o)->pid, 1);
}

int64_t jc_process_handle_parent(int64_t o) {
  jc_proc_handle *h = jc_handle_of(o);
  int32_t ppid = 0;
#ifndef _WIN32
  if (h->pid == jc_p_current_pid()) ppid = (int32_t)getppid();
  else {
    jc_p_read_stat(h->pid, &ppid, NULL, NULL);
    if (ppid == 0 && h->proc != NULL) ppid = h->proc->ppid;
  }
#else
  if (h->proc != NULL) ppid = h->proc->ppid;
#endif
  if (ppid <= 1) return jc_optional_empty();
  if (!jc_p_pid_alive(ppid)) return jc_optional_empty();
  return jc_optional_of(jc_p_make_handle(ppid, jc_p_find_tracked(ppid)));
}

/* ------------------------------------------------------------ onExit future */

typedef struct jc_exit_wait {
  int64_t future;
  int64_t result;
  jc_process *proc;
  int32_t pid;
  int32_t _pad;
} jc_exit_wait;

static void *jc_p_exit_thread(void *arg) {
  jc_exit_wait *w = (jc_exit_wait *)arg;
  jc_safepoint_register_current();
  if (w->proc != NULL) {
    jc_p_wait_ms(w->proc, -1);
  } else {
#ifndef _WIN32
    /* Avoid waitpid on non-children; poll liveness. */
    while (jc_p_pid_alive(w->pid)) jc_sleep_ns(5000000ull);
#endif
  }
  jc_cf_complete(w->future, w->result);
  jc_safepoint_unregister_current();
  return NULL;
}

static int64_t jc_p_make_on_exit(int64_t target, jc_process *proc, int32_t pid) {
  if (!jc_p_pid_alive(pid) || (proc != NULL && jc_p_wait_ms(proc, 0))) {
    return jc_cf_completed(target);
  }
  int64_t future = (int64_t)(intptr_t)jc_alloc(jc_p_class("java/util/concurrent/CompletableFuture"));
  jc_cf_init(future);
  jc_exit_wait *w = (jc_exit_wait *)GC_MALLOC(sizeof(jc_exit_wait));
  w->future = future;
  w->result = target;
  w->proc = proc;
  w->pid = pid;
  pthread_t tid;
#ifndef JC_NO_GC
  int rc = GC_pthread_create(&tid, NULL, jc_p_exit_thread, w);
#else
  int rc = pthread_create(&tid, NULL, jc_p_exit_thread, w);
#endif
  if (rc != 0) {
    jc_cf_complete(future, target);
  } else {
    pthread_detach(tid);
  }
  return future;
}

int64_t jc_process_onExit(int64_t o) {
  jc_process *p = jc_proc_of(o);
  return jc_p_make_on_exit(o, p, p->pid);
}

int64_t jc_process_handle_onExit(int64_t o) {
  jc_proc_handle *h = jc_handle_of(o);
  if (h->pid == jc_p_current_pid() && h->proc == NULL) {
    jc_class *k = jc_class_for_name("java/lang/IllegalStateException");
    if (k == NULL) k = jc_p_class("java/lang/RuntimeException");
    jc_throw_class(k, "onExit for current process not allowed");
    return 0;
  }
  jc_process *p = h->proc != NULL ? h->proc : jc_p_find_tracked(h->pid);
  return jc_p_make_on_exit(o, p, h->pid);
}

/* ----------------------------------------------------------- Runtime.exec */

static int64_t jc_p_list_from_command_string(int64_t cmd) {
  if (cmd == 0) jc_p_throw_npe("command is null");
  char *s = jc_p_cstr(cmd);
  int64_t list = jc_p_new_list();
  char *p = s;
  while (*p != '\0') {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v') p++;
    if (*p == '\0') break;
    char *start = p;
    while (*p != '\0' && !(*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '\f' || *p == '\v')) p++;
    char save = *p;
    *p = '\0';
    jc_list_add(list, jc_p_str(start));
    if (save == '\0') break;
    p++;
  }
  free(s);
  return list;
}

static int64_t jc_p_exec_state(int64_t command, int64_t envArr, int32_t envIsNull,
                               int64_t dirFile) {
  jc_pb_state pb;
  jc_pb_defaults(&pb);
  pb.command = command;
  if (!envIsNull) pb.environment = jc_p_map_from_env_array(envArr);
  pb.directory = dirFile;
  return jc_p_start_state(&pb, -1, -1);
}

int64_t jc_process_exec_str(int64_t self, int64_t cmd) {
  (void)self;
  int64_t list = jc_p_list_from_command_string(cmd);
  return jc_p_exec_state(list, 0, 1, 0);
}

int64_t jc_process_exec_str_env(int64_t self, int64_t cmd, int64_t env) {
  (void)self;
  int64_t list = jc_p_list_from_command_string(cmd);
  return jc_p_exec_state(list, env, env == 0, 0);
}

int64_t jc_process_exec_str_env_dir(int64_t self, int64_t cmd, int64_t env, int64_t dir) {
  (void)self;
  int64_t list = jc_p_list_from_command_string(cmd);
  return jc_p_exec_state(list, env, env == 0, dir);
}

int64_t jc_process_exec_arr(int64_t self, int64_t arr) {
  (void)self;
  int64_t list = jc_p_list_from_array(arr, 0);
  return jc_p_exec_state(list, 0, 1, 0);
}

int64_t jc_process_exec_arr_env(int64_t self, int64_t arr, int64_t env) {
  (void)self;
  int64_t list = jc_p_list_from_array(arr, 0);
  return jc_p_exec_state(list, env, env == 0, 0);
}

int64_t jc_process_exec_arr_env_dir(int64_t self, int64_t arr, int64_t env, int64_t dir) {
  (void)self;
  int64_t list = jc_p_list_from_array(arr, 0);
  return jc_p_exec_state(list, env, env == 0, dir);
}
