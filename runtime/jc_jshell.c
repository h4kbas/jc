/* jdk.jshell runtime: host-javac backed snippet evaluation. */
#include "jc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#else
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#define mkdir(p, m) _mkdir(p)
#endif

/* ---------------- small utilities ---------------- */

static char *jsh_utf8(int64_t s) {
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

static int64_t jsh_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *jsh_dup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s);
  char *p = (char *)GC_MALLOC(n + 1);
  memcpy(p, s, n + 1);
  return p;
}

static char *jsh_dup_n(const char *s, size_t n) {
  char *p = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(p, s, n);
  p[n] = 0;
  return p;
}

static void jsh_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t jsh_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t jsh_list_new(void) {
  int64_t l = jsh_obj("java/util/ArrayList");
  if (l) jc_list_init(l);
  return l;
}

static char *jsh_trim_dup(const char *s) {
  if (!s) return jsh_dup("");
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
  return jsh_dup_n(s, n);
}

/* ---------------- string builder ---------------- */

typedef struct jsh_sb {
  char *p;
  size_t len, cap;
} jsh_sb;

static void jsh_sb_need(jsh_sb *b, size_t n) {
  if (b->len + n + 1 <= b->cap) return;
  size_t cap = b->cap ? b->cap * 2 : 512;
  while (cap < b->len + n + 1) cap *= 2;
  char *np = (char *)GC_MALLOC(cap);
  if (b->len) memcpy(np, b->p, b->len);
  b->p = np;
  b->cap = cap;
}

static void jsh_sb_add(jsh_sb *b, const char *s) {
  if (!s) return;
  size_t n = strlen(s);
  jsh_sb_need(b, n);
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = 0;
}

static void jsh_sb_ch(jsh_sb *b, char c) {
  jsh_sb_need(b, 1);
  b->p[b->len++] = c;
  b->p[b->len] = 0;
}

/* ---------------- process helpers ---------------- */

static void jsh_mkdir_p(const char *path) {
  if (!path || !*path) return;
  char tmp[4096];
  size_t n = strlen(path);
  if (n >= sizeof tmp) return;
  memcpy(tmp, path, n + 1);
  for (size_t i = 1; i < n; i++) {
    if (tmp[i] == '/') {
      tmp[i] = 0;
      mkdir(tmp, 0777);
      tmp[i] = '/';
    }
  }
  mkdir(tmp, 0777);
}

static void jsh_rm_rf(const char *path) {
  if (!path || !*path) return;
  struct stat st;
  if (stat(path, &st) != 0) return;
  if (S_ISDIR(st.st_mode)) {
    DIR *d = opendir(path);
    if (d) {
      struct dirent *e;
      while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        size_t n = strlen(path) + strlen(e->d_name) + 2;
        char *child = (char *)GC_MALLOC(n);
        snprintf(child, n, "%s/%s", path, e->d_name);
        jsh_rm_rf(child);
      }
      closedir(d);
    }
#ifndef _WIN32
    rmdir(path);
#else
    _rmdir(path);
#endif
  } else {
    remove(path);
  }
}

static void jsh_temp_dir(char *out, size_t cap) {
#ifdef _WIN32
  char base[1024];
  DWORD n = GetTempPathA(sizeof base, base);
  if (n == 0 || n >= sizeof base) snprintf(base, sizeof base, ".\\");
  snprintf(out, cap, "%sjc-jshell-XXXXXX", base);
  char *res = _mktemp(out);
  if (res == NULL) snprintf(out, cap, "jc-jshell-tmp");
  jsh_mkdir_p(out);
#else
  const char *base = getenv("TMPDIR");
  if (!base || !*base) base = "/tmp";
  snprintf(out, cap, "%s/jc-jshell-XXXXXX", base);
  if (mkdtemp(out) == NULL) snprintf(out, cap, "/tmp/jc-jshell-tmp");
#endif
}

static char *jsh_read_all(const char *path, size_t *out_len) {
  if (out_len) *out_len = 0;
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *buf = (char *)GC_MALLOC((size_t)(sz > 0 ? sz : 0) + 1);
  size_t n = sz > 0 ? fread(buf, 1, (size_t)sz, f) : 0;
  fclose(f);
  buf[n] = 0;
  if (out_len) *out_len = n;
  return buf;
}

static int jsh_write_all(const char *path, const char *data, size_t len) {
  FILE *f = jc_sys_fopen(path, "wb");
  if (!f) return -1;
  if (len && fwrite(data, 1, len, f) != len) { fclose(f); return -1; }
  fclose(f);
  return 0;
}

static int jsh_file_exists(const char *path) {
  struct stat st;
  return path && stat(path, &st) == 0;
}

static const char *jsh_find_tool(const char *name) {
  const char *jh = getenv("JAVA_HOME");
  static char cand[4096];
  if (jh && *jh) {
#ifdef _WIN32
    snprintf(cand, sizeof cand, "%s\\bin\\%s.exe", jh, name);
#else
    snprintf(cand, sizeof cand, "%s/bin/%s", jh, name);
#endif
    if (jsh_file_exists(cand)) return cand;
  }
  return name;
}

static int jsh_run(char **argv, const char *tmpdir, char **outbuf, size_t *outlen,
                   char **errbuf, size_t *errlen, int *exitcode) {
  *outbuf = NULL; *outlen = 0; *errbuf = NULL; *errlen = 0; *exitcode = 127;
#if defined(JC_RESTRICT_PROCESS)
  (void)argv; (void)tmpdir;
  *outbuf = jsh_dup(""); *errbuf = jsh_dup("process creation is not supported");
  *errlen = strlen(*errbuf);
  return 0;
#else
  char outpath[4096], errpath[4096];
  snprintf(outpath, sizeof outpath, "%s/stdout", tmpdir);
  snprintf(errpath, sizeof errpath, "%s/stderr", tmpdir);
  int code = 127;
#ifndef _WIN32
  pid_t pid = fork();
  if (pid == 0) {
    int fdout = open(outpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int fderr = open(errpath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int fdnull = open("/dev/null", O_RDONLY);
    if (fdnull >= 0) { dup2(fdnull, 0); close(fdnull); }
    if (fdout >= 0) { dup2(fdout, 1); close(fdout); }
    if (fderr >= 0) { dup2(fderr, 2); close(fderr); }
    execvp(argv[0], argv);
    _exit(127);
  } else if (pid > 0) {
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st)) code = WEXITSTATUS(st);
    else if (WIFSIGNALED(st)) code = 128 + WTERMSIG(st);
  }
#else
  int fdout = _open(outpath, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE);
  int fderr = _open(errpath, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _S_IREAD | _S_IWRITE);
  int saved_out = _dup(1), saved_err = _dup(2);
  if (fdout >= 0) { _dup2(fdout, 1); _close(fdout); }
  if (fderr >= 0) { _dup2(fderr, 2); _close(fderr); }
  intptr_t rc = _spawnvp(_P_WAIT, argv[0], (const char *const *)argv);
  if (saved_out >= 0) { _dup2(saved_out, 1); _close(saved_out); }
  if (saved_err >= 0) { _dup2(saved_err, 2); _close(saved_err); }
  code = rc < 0 ? 127 : (int)rc;
#endif
  *outbuf = jsh_read_all(outpath, outlen);
  *errbuf = jsh_read_all(errpath, errlen);
  if (!*outbuf) { *outbuf = jsh_dup(""); *outlen = 0; }
  if (!*errbuf) { *errbuf = jsh_dup(""); *errlen = 0; }
  remove(outpath);
  remove(errpath);
  *exitcode = code;
  return 0;
#endif
}

/* ---------------- state types ---------------- */

typedef struct jsh_snip {
  int64_t obj;
  char *id;
  char *source;
  char *name;
  char *type_name;
  char *value;
  char *diag_msg;
  int32_t kind;
  int32_t subkind;
  int32_t status;
  int32_t line;
  struct jsh_snip *next;
} jsh_snip;

typedef struct jsh_var {
  jsh_snip *snip;
  char *source;
  char *name;
  char *type_name;
} jsh_var;

typedef struct jsh_decl {
  jsh_snip *snip;
  char *source;
} jsh_decl;

typedef struct jsh_event {
  int64_t snippet;
  int64_t cause;
  int64_t exc;
  char *value;
  int32_t status;
  int32_t prev;
  int32_t sig;
} jsh_event;

typedef struct jsh_builder {
  int64_t in;
  int64_t out;
  int64_t err;
  char *extra_cp;
} jsh_builder;

typedef struct jsh_state {
  int64_t obj;
  int64_t in;
  int64_t out;
  int64_t err;
  char *extra_cp;
  int32_t next_id;
  int32_t closed;
  jsh_snip *head;
  jsh_snip *tail;
  jsh_var *vars;
  int32_t nvars, vcap;
  jsh_decl *methods;
  int32_t nmethods, mcap;
  jsh_decl *types;
  int32_t ntypes, tcap;
  jsh_decl *imports;
  int32_t nimports, icap;
} jsh_state;

static jsh_state *jsh_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(jsh_state **)((char *)(intptr_t)o + 8);
}

static jsh_builder *jsh_bld_of(int64_t o) {
  if (!o) jc_throw_null();
  return *(jsh_builder **)((char *)(intptr_t)o + 8);
}

static jsh_snip *jsh_sn_of(int64_t o) {
  if (!o) return NULL;
  return *(jsh_snip **)((char *)(intptr_t)o + 8);
}

static jsh_event *jsh_ev_of(int64_t o) {
  if (!o) return NULL;
  return *(jsh_event **)((char *)(intptr_t)o + 8);
}

static void jsh_state_init(jsh_state *st, int64_t obj) {
  memset(st, 0, sizeof *st);
  st->obj = obj;
  st->in = jc_system_in();
  st->out = 0;
  st->err = 0;
  st->next_id = 1;
  st->extra_cp = jsh_dup("");
}

/* ---------------- enum support ---------------- */

static const char *jsh_status_names[] = {"VALID", "RECOVERABLE_DEFINED", "RECOVERABLE_NOT_DEFINED",
  "DROPPED", "OVERWRITTEN", "REJECTED", "NONEXISTENT"};
static const char *jsh_kind_names[] = {"IMPORT", "TYPE_DECL", "METHOD", "VAR", "EXPRESSION", "STATEMENT", "ERRONEOUS"};
static const char *jsh_subkind_names[] = {"SINGLE_TYPE_IMPORT_SUBKIND", "TYPE_IMPORT_ON_DEMAND_SUBKIND",
  "SINGLE_STATIC_IMPORT_SUBKIND", "STATIC_IMPORT_ON_DEMAND_SUBKIND", "CLASS_SUBKIND",
  "INTERFACE_SUBKIND", "ENUM_SUBKIND", "RECORD_SUBKIND", "ANNOTATION_TYPE_SUBKIND",
  "METHOD_SUBKIND", "VAR_DECLARATION_SUBKIND", "VAR_DECLARATION_WITH_INITIALIZER_SUBKIND",
  "TEMP_VAR_EXPRESSION_SUBKIND", "VAR_VALUE_SUBKIND", "ASSIGNMENT_SUBKIND",
  "OTHER_EXPRESSION_SUBKIND", "STATEMENT_SUBKIND", "UNKNOWN_SUBKIND"};
static const char *jsh_comp_names[] = {"COMPLETE", "COMPLETE_WITH_SEMI", "DEFINITELY_INCOMPLETE",
  "CONSIDERED_INCOMPLETE", "EMPTY", "UNKNOWN"};
static const char *jsh_enum_classes[4] = {
  "jdk/jshell/Snippet$Status", "jdk/jshell/Snippet$Kind",
  "jdk/jshell/Snippet$SubKind", "jdk/jshell/SourceCodeAnalysis$Completeness"
};
static const char **jsh_enum_names[4] = {jsh_status_names, jsh_kind_names, jsh_subkind_names, jsh_comp_names};
static const int jsh_enum_counts[4] = {7, 7, 18, 6};
static int64_t g_jsh_enums[4][18];

int64_t jc_jsh_enum_const(int32_t group, int32_t idx) {
  if (group < 0 || group > 3) return 0;
  if (idx < 0 || idx >= jsh_enum_counts[group]) idx = 0;
  if (g_jsh_enums[group][idx]) return g_jsh_enums[group][idx];
  jc_class *k = jc_class_for_name(jsh_enum_classes[group]);
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_enum_init(o, jsh_str(jsh_enum_names[group][idx]), idx);
  g_jsh_enums[group][idx] = o;
  return o;
}

static int64_t jsh_enum_values(int32_t group) {
  if (group < 0 || group > 3) return 0;
  static const char *arrs[4] = {"[Ljdk/jshell/Snippet$Status;", "[Ljdk/jshell/Snippet$Kind;",
    "[Ljdk/jshell/Snippet$SubKind;", "[Ljdk/jshell/SourceCodeAnalysis$Completeness;"};
  jc_class *ak = jc_class_for_name(arrs[group]);
  if (!ak) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, jsh_enum_counts[group], 8);
  for (int i = 0; i < jsh_enum_counts[group]; i++) ((int64_t *)a->data)[i] = jc_jsh_enum_const(group, i);
  return (int64_t)(intptr_t)a;
}

static int64_t jsh_enum_valueOf(int64_t name, int32_t group) {
  if (group < 0 || group > 3) return 0;
  char *s = jsh_utf8(name);
  for (int i = 0; i < jsh_enum_counts[group]; i++)
    if (s && strcmp(s, jsh_enum_names[group][i]) == 0) return jc_jsh_enum_const(group, i);
  jsh_throw("java/lang/IllegalArgumentException", "No enum constant");
  return 0;
}

int64_t jc_jsh_enum_values_0(void) { return jsh_enum_values(0); }
int64_t jc_jsh_enum_values_1(void) { return jsh_enum_values(1); }
int64_t jc_jsh_enum_values_2(void) { return jsh_enum_values(2); }
int64_t jc_jsh_enum_values_3(void) { return jsh_enum_values(3); }
int64_t jc_jsh_enum_valueOf_0(int64_t name) { return jsh_enum_valueOf(name, 0); }
int64_t jc_jsh_enum_valueOf_1(int64_t name) { return jsh_enum_valueOf(name, 1); }
int64_t jc_jsh_enum_valueOf_2(int64_t name) { return jsh_enum_valueOf(name, 2); }
int64_t jc_jsh_enum_valueOf_3(int64_t name) { return jsh_enum_valueOf(name, 3); }

int32_t jc_jsh_enum_statusActive(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o == 0 || o == 1 || o == 2;
}
int32_t jc_jsh_enum_statusDefined(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o == 0 || o == 1 || o == 2;
}
int32_t jc_jsh_enum_kindPersistent(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o == 0 || o == 1 || o == 2 || o == 3;
}
int32_t jc_jsh_enum_subExec(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o >= 9;
}
int32_t jc_jsh_enum_subValue(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o == 12 || o == 13 || o == 14 || o == 15;
}
int64_t jc_jsh_enum_subKind(int64_t self) {
  int o = jc_enum_ordinal(self);
  int k = 5;
  if (o <= 3) k = 0;
  else if (o >= 4 && o <= 8) k = 1;
  else if (o == 9) k = 2;
  else if (o >= 10 && o <= 11) k = 3;
  else if (o >= 12 && o <= 15) k = 4;
  else if (o == 16) k = 5;
  else if (o == 17) k = 6;
  return jc_jsh_enum_const(1, k);
}
int32_t jc_jsh_enum_compComplete(int64_t self) {
  int o = jc_enum_ordinal(self);
  return o == 0 || o == 1;
}

/* ---------------- snippet objects ---------------- */

static const char *jsh_snip_class(int32_t kind) {
  switch (kind) {
    case 0: return "jdk/jshell/ImportSnippet";
    case 1: return "jdk/jshell/TypeDeclSnippet";
    case 2: return "jdk/jshell/MethodSnippet";
    case 3: return "jdk/jshell/VarSnippet";
    case 4: return "jdk/jshell/ExpressionSnippet";
    case 5: return "jdk/jshell/StatementSnippet";
    default: return "jdk/jshell/ErroneousSnippet";
  }
}

static jsh_snip *jsh_snip_add(jsh_state *st, const char *source, int32_t kind,
                              int32_t subkind, const char *name, const char *type_name) {
  jsh_snip *sp = (jsh_snip *)GC_MALLOC(sizeof(jsh_snip));
  memset(sp, 0, sizeof *sp);
  char id[64];
  snprintf(id, sizeof id, "snippet-%d", st->next_id++);
  sp->id = jsh_dup(id);
  sp->source = jsh_dup(source ? source : "");
  sp->name = jsh_dup(name ? name : "");
  sp->type_name = jsh_dup(type_name ? type_name : "");
  sp->kind = kind;
  sp->subkind = subkind;
  sp->status = 0;
  int64_t o = jsh_obj(jsh_snip_class(kind));
  sp->obj = o;
  if (o) *(jsh_snip **)((char *)(intptr_t)o + 8) = sp;
  if (st->tail) st->tail->next = sp; else st->head = sp;
  st->tail = sp;
  return sp;
}

int64_t jc_jsh_sn_id(int64_t self) { jsh_snip *s = jsh_sn_of(self); return jsh_str(s ? s->id : ""); }
int64_t jc_jsh_sn_source(int64_t self) { jsh_snip *s = jsh_sn_of(self); return jsh_str(s ? s->source : ""); }
int64_t jc_jsh_sn_toString(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  return jsh_str(s ? s->source : "");
}
int64_t jc_jsh_sn_kind(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  return jc_jsh_enum_const(1, s ? s->kind : 6);
}
int64_t jc_jsh_sn_subkind(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  return jc_jsh_enum_const(2, s ? s->subkind : 17);
}
int64_t jc_jsh_sn_name(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  return jsh_str(s ? s->name : "");
}
int64_t jc_jsh_sn_typeName(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  return jsh_str(s ? s->type_name : "");
}
int64_t jc_jsh_sn_signature(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  if (!s) return jsh_str("");
  jsh_sb b;
  memset(&b, 0, sizeof b);
  jsh_sb_add(&b, s->source && *s->source ? s->source : "");
  return jsh_str(b.p ? b.p : "");
}
int32_t jc_jsh_sn_isStatic(int64_t self) {
  jsh_snip *s = jsh_sn_of(self);
  return s && strstr(s->source ? s->source : "", "static") != NULL;
}

/* ---------------- event objects ---------------- */

static int64_t jsh_event_new(jsh_snip *sp, int32_t status, int32_t prev, const char *value) {
  int64_t o = jsh_obj("jdk/jshell/SnippetEvent");
  if (!o) return 0;
  jsh_event *ev = (jsh_event *)GC_MALLOC(sizeof(jsh_event));
  memset(ev, 0, sizeof *ev);
  ev->snippet = sp && sp->obj ? sp->obj : 0;
  ev->status = status;
  ev->prev = prev;
  ev->value = value ? jsh_dup(value) : NULL;
  *(jsh_event **)((char *)(intptr_t)o + 8) = ev;
  return o;
}

int64_t jc_jsh_ev_snippet(int64_t self) { jsh_event *e = jsh_ev_of(self); return e ? e->snippet : 0; }
int64_t jc_jsh_ev_prev(int64_t self) { jsh_event *e = jsh_ev_of(self); return jc_jsh_enum_const(0, e ? e->prev : 6); }
int64_t jc_jsh_ev_status(int64_t self) { jsh_event *e = jsh_ev_of(self); return jc_jsh_enum_const(0, e ? e->status : 5); }
int32_t jc_jsh_ev_sig(int64_t self) { jsh_event *e = jsh_ev_of(self); return e ? e->sig : 0; }
int64_t jc_jsh_ev_cause(int64_t self) { jsh_event *e = jsh_ev_of(self); return e ? e->cause : 0; }
int64_t jc_jsh_ev_exc(int64_t self) { jsh_event *e = jsh_ev_of(self); return e ? e->exc : 0; }
int64_t jc_jsh_ev_value(int64_t self) { jsh_event *e = jsh_ev_of(self); return e && e->value ? jsh_str(e->value) : 0; }
int64_t jc_jsh_ev_toString(int64_t self) {
  jsh_event *e = jsh_ev_of(self);
  jsh_snip *sp = e && e->snippet ? jsh_sn_of(e->snippet) : NULL;
  const char *st = e && e->status >= 0 && e->status < 7 ? jsh_status_names[e->status] : "REJECTED";
  jsh_sb b;
  memset(&b, 0, sizeof b);
  jsh_sb_add(&b, sp ? sp->id : "snippet");
  jsh_sb_add(&b, " -> ");
  jsh_sb_add(&b, st);
  if (e && e->value) { jsh_sb_add(&b, " : "); jsh_sb_add(&b, e->value); }
  return jsh_str(b.p ? b.p : "");
}

/* ---------------- source classification ---------------- */

static int jsh_is_ident_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' || c == '.';
}

static int jsh_starts_word(const char *s, const char *w) {
  size_t n = strlen(w);
  if (strncmp(s, w, n) != 0) return 0;
  return s[n] == 0 || s[n] == ' ' || s[n] == '\t' || s[n] == '\r' || s[n] == '\n' || s[n] == '(';
}

static int jsh_is_type_decl(const char *s) {
  const char *p = s;
  for (;;) {
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "public", 6) == 0 && (p[6] == ' ' || p[6] == '\t')) { p += 6; continue; }
    if (strncmp(p, "protected", 9) == 0 && (p[9] == ' ' || p[9] == '\t')) { p += 9; continue; }
    if (strncmp(p, "private", 7) == 0 && (p[7] == ' ' || p[7] == '\t')) { p += 7; continue; }
    if (strncmp(p, "final", 5) == 0 && (p[5] == ' ' || p[5] == '\t')) { p += 5; continue; }
    if (strncmp(p, "abstract", 8) == 0 && (p[8] == ' ' || p[8] == '\t')) { p += 8; continue; }
    if (strncmp(p, "sealed", 6) == 0 && (p[6] == ' ' || p[6] == '\t')) { p += 6; continue; }
    if (strncmp(p, "non-sealed", 10) == 0 && (p[10] == ' ' || p[10] == '\t')) { p += 10; continue; }
    break;
  }
  if (strncmp(p, "@interface", 10) == 0) return 1;
  if (strncmp(p, "class ", 6) == 0) return p[6] && (p[6] == ' ' || p[6] == '\t' || 1);
  if (strncmp(p, "interface ", 10) == 0) return 1;
  if (strncmp(p, "enum ", 5) == 0) return 1;
  if (strncmp(p, "record ", 7) == 0) return 1;
  return 0;
}

static int jsh_is_method_decl(const char *s) {
  const char *p = s;
  if (jsh_starts_word(p, "if") || jsh_starts_word(p, "for") || jsh_starts_word(p, "while") ||
      jsh_starts_word(p, "switch") || jsh_starts_word(p, "try") || jsh_starts_word(p, "catch") ||
      jsh_starts_word(p, "synchronized") || jsh_starts_word(p, "do") || jsh_starts_word(p, "else") ||
      jsh_starts_word(p, "return") || jsh_starts_word(p, "new") || jsh_starts_word(p, "throw")) return 0;
  int paren = 0, depth = 0;
  const char *lp = NULL;
  for (; *p; p++) {
    char c = *p;
    if (c == '=' && p[1] != '=' && (p == s || (p[-1] != '=' && p[-1] != '!' && p[-1] != '<' && p[-1] != '>'))) {
      if (depth == 0 && !paren) return 0;
    }
    if (c == '(') { if (!paren) lp = p; paren++; }
    else if (c == ')') { if (paren > 0) paren--; }
    else if (c == ';' && depth == 0 && paren == 0) return 0;
    else if (c == '{' && depth == 0 && paren == 0) {
      if (!lp || lp == s) return 0;
      return 1;
    }
    else if (c == '{' || c == '}') depth += c == '{' ? 1 : -1;
  }
  return 0;
}

static int jsh_parse_var(const char *src, char **out_name, char **out_type) {
  size_t n = strlen(src);
  while (n > 0 && src[n - 1] == ';') n--;
  size_t end = n;
  while (end > 0 && (src[end - 1] == ' ' || src[end - 1] == '\t')) end--;
  if (end == 0) return 0;
  size_t eq = (size_t)-1;
  int paren = 0, brace = 0;
  for (size_t i = 0; i < end; i++) {
    char c = src[i];
    if (c == '(') paren++;
    else if (c == ')') paren--;
    else if (c == '{') brace++;
    else if (c == '}') brace--;
    else if (c == '=' && paren == 0 && brace == 0) {
      if ((i + 1 < end && src[i + 1] == '=') || (i > 0 && (src[i - 1] == '=' || src[i - 1] == '!' || src[i - 1] == '<' || src[i - 1] == '>'))) continue;
      eq = i;
      break;
    }
  }
  size_t prefix_end = eq != (size_t)-1 ? eq : end;
  while (prefix_end > 0 && (src[prefix_end - 1] == ' ' || src[prefix_end - 1] == '\t')) prefix_end--;
  if (prefix_end == 0) return 0;
  size_t name_end = prefix_end;
  int bracket = 0;
  while (name_end > 0 && (src[name_end - 1] == ']' || src[name_end - 1] == '[')) {
    if (src[name_end - 1] == ']') bracket++; else bracket--;
    name_end--;
  }
  if (bracket != 0) return 0;
  while (name_end > 0 && (src[name_end - 1] == ' ' || src[name_end - 1] == '\t')) name_end--;
  size_t name_start = name_end;
  while (name_start > 0 && jsh_is_ident_char(src[name_start - 1]) && src[name_start - 1] != '.') name_start--;
  if (name_start == name_end) return 0;
  size_t type_end = name_start;
  while (type_end > 0 && (src[type_end - 1] == ' ' || src[type_end - 1] == '\t')) type_end--;
  if (type_end == 0) return 0;
  /* The prefix before the name must look like a type, not an expression. */
  int has_bad = 0, has_type_char = 0;
  for (size_t i = 0; i < type_end; i++) {
    char c = src[i];
    if (c == '(' || c == ')' || c == '+' || c == '*' || c == '/' || c == '%' ||
        c == '!' || c == '&' || c == '|' || c == '^' || c == '?' || c == ':' || c == ';') has_bad = 1;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) has_type_char = 1;
  }
  if (has_bad || !has_type_char) return 0;
  char *type = jsh_dup_n(src, type_end);
  while (type[0] == ' ') memmove(type, type + 1, strlen(type));
  if (jsh_starts_word(type, "if") || jsh_starts_word(type, "for") || jsh_starts_word(type, "while") ||
      jsh_starts_word(type, "switch") || jsh_starts_word(type, "try") || jsh_starts_word(type, "return") ||
      jsh_starts_word(type, "throw") || jsh_starts_word(type, "new")) return 0;
  *out_name = jsh_dup_n(src + name_start, name_end - name_start);
  *out_type = jsh_dup(type);
  return 1;
}

static char *jsh_static_prefix(const char *src, const char *key_before) {
  if (strstr(src, "static ") != NULL) return jsh_dup(src);
  (void)key_before;
  size_t n = strlen(src);
  char *out = (char *)GC_MALLOC(n + 8);
  snprintf(out, n + 8, "static %s", src);
  return out;
}

/* ---------------- program generation ---------------- */

static void jsh_add_decl_array(jsh_decl **arr, int32_t *count, int32_t *cap, jsh_snip *sp, const char *src) {
  if (*count == *cap) {
    int32_t ncap = *cap ? *cap * 2 : 8;
    jsh_decl *na = (jsh_decl *)GC_MALLOC(sizeof(jsh_decl) * (size_t)ncap);
    if (*count) memcpy(na, *arr, sizeof(jsh_decl) * (size_t)*count);
    *arr = na;
    *cap = ncap;
  }
  (*arr)[*count].snip = sp;
  (*arr)[*count].source = jsh_dup(src);
  (*count)++;
}

static void jsh_add_var(jsh_state *st, jsh_snip *sp, const char *src, const char *name, const char *type_name) {
  for (int32_t i = 0; i < st->nvars; i++) {
    if (strcmp(st->vars[i].name, name) == 0) {
      if (st->vars[i].snip) st->vars[i].snip->status = 4; /* OVERWRITTEN */
      st->vars[i].snip = sp;
      st->vars[i].source = jsh_dup(src);
      st->vars[i].type_name = jsh_dup(type_name);
      return;
    }
  }
  if (st->nvars == st->vcap) {
    int32_t ncap = st->vcap ? st->vcap * 2 : 8;
    jsh_var *nv = (jsh_var *)GC_MALLOC(sizeof(jsh_var) * (size_t)ncap);
    if (st->nvars) memcpy(nv, st->vars, sizeof(jsh_var) * (size_t)st->nvars);
    st->vars = nv;
    st->vcap = ncap;
  }
  jsh_var *v = &st->vars[st->nvars++];
  v->snip = sp;
  v->source = jsh_dup(src);
  v->name = jsh_dup(name);
  v->type_name = jsh_dup(type_name);
}

static char *jsh_build_program(jsh_state *st, int32_t extra_kind, const char *extra_src,
                               const char *body, int32_t print_expr) {
  jsh_sb b;
  memset(&b, 0, sizeof b);
  for (int32_t i = 0; i < st->nimports; i++) {
    jsh_sb_add(&b, st->imports[i].source);
    if (st->imports[i].source[0] && st->imports[i].source[strlen(st->imports[i].source) - 1] != ';') jsh_sb_ch(&b, ';');
    jsh_sb_ch(&b, '\n');
  }
  if (extra_kind == 0 && extra_src) {
    jsh_sb_add(&b, extra_src);
    if (extra_src[0] && extra_src[strlen(extra_src) - 1] != ';') jsh_sb_ch(&b, ';');
    jsh_sb_ch(&b, '\n');
  }
  jsh_sb_add(&b, "public class JShellSnippet {\n");
  for (int32_t i = 0; i < st->nvars; i++) {
    jsh_sb_add(&b, "  ");
    jsh_sb_add(&b, st->vars[i].source);
    jsh_sb_ch(&b, '\n');
  }
  if (extra_kind == 3 && extra_src) {
    jsh_sb_add(&b, "  ");
    jsh_sb_add(&b, extra_src);
    jsh_sb_ch(&b, '\n');
  }
  for (int32_t i = 0; i < st->nmethods; i++) {
    jsh_sb_add(&b, "  ");
    jsh_sb_add(&b, st->methods[i].source);
    jsh_sb_ch(&b, '\n');
  }
  if (extra_kind == 2 && extra_src) {
    jsh_sb_add(&b, "  ");
    jsh_sb_add(&b, extra_src);
    jsh_sb_ch(&b, '\n');
  }
  for (int32_t i = 0; i < st->ntypes; i++) {
    jsh_sb_add(&b, "  ");
    jsh_sb_add(&b, st->types[i].source);
    jsh_sb_ch(&b, '\n');
  }
  if (extra_kind == 1 && extra_src) {
    jsh_sb_add(&b, "  ");
    jsh_sb_add(&b, extra_src);
    jsh_sb_ch(&b, '\n');
  }
  jsh_sb_add(&b, "  public static void main(String[] args) throws Exception {\n");
  if (print_expr && body) {
    jsh_sb_add(&b, "    Object __jsh_result = (");
    jsh_sb_add(&b, body);
    jsh_sb_add(&b, ");\n    System.out.println(\"__JSH_RESULT__\" + String.valueOf(__jsh_result));\n");
  } else if (body) {
    jsh_sb_add(&b, "    ");
    jsh_sb_add(&b, body);
    jsh_sb_ch(&b, '\n');
  }
  jsh_sb_add(&b, "  }\n}\n");
  return b.p ? b.p : jsh_dup("");
}

static int jsh_compile_run(jsh_state *st, const char *program, char **out, char **err,
                           int *compile_code, int *run_code) {
  char tmp[2048];
  jsh_temp_dir(tmp, sizeof tmp);
  size_t plen = strlen(tmp) + 32;
  char *srcpath = (char *)GC_MALLOC(plen);
  snprintf(srcpath, plen, "%s/JShellSnippet.java", tmp);
  *out = jsh_dup("");
  *err = jsh_dup("");
  *compile_code = 127;
  *run_code = 127;
  if (jsh_write_all(srcpath, program, strlen(program)) != 0) return 0;
  const char *javac = jsh_find_tool("javac");
  char *javac_argv[16];
  int ac = 0;
  javac_argv[ac++] = (char *)javac;
  javac_argv[ac++] = (char *)"-encoding";
  javac_argv[ac++] = (char *)"UTF-8";
  javac_argv[ac++] = (char *)"--release";
  javac_argv[ac++] = (char *)"21";
  if (st->extra_cp && *st->extra_cp) {
    javac_argv[ac++] = (char *)"-cp";
    javac_argv[ac++] = st->extra_cp;
  }
  javac_argv[ac++] = (char *)"-d";
  javac_argv[ac++] = tmp;
  javac_argv[ac++] = srcpath;
  javac_argv[ac] = NULL;
  char *jout = NULL, *jerr = NULL;
  size_t jout_len = 0, jerr_len = 0;
  jsh_run(javac_argv, tmp, &jout, &jout_len, &jerr, &jerr_len, compile_code);
  if (*compile_code == 0) {
    const char *java = jsh_find_tool("java");
    char *java_argv[10];
    int rc = 0;
    java_argv[rc++] = (char *)java;
    java_argv[rc++] = (char *)"-cp";
    if (st->extra_cp && *st->extra_cp) {
      size_t n = strlen(tmp) + strlen(st->extra_cp) + 2;
      char *cp = (char *)GC_MALLOC(n);
      snprintf(cp, n, "%s:%s", tmp, st->extra_cp);
      java_argv[rc++] = cp;
    } else {
      java_argv[rc++] = tmp;
    }
    java_argv[rc++] = (char *)"JShellSnippet";
    java_argv[rc] = NULL;
    size_t olen = 0, elen = 0;
    jsh_run(java_argv, tmp, out, &olen, err, &elen, run_code);
  } else {
    *err = jerr ? jerr : jsh_dup("");
  }
  jsh_rm_rf(tmp);
  return 0;
}

/* Extract __JSH_RESULT__ marker from output, returning the value and display. */
static void jsh_extract_result(const char *out, char **value, char **display) {
  *value = NULL;
  if (!out) { *display = jsh_dup(""); return; }
  jsh_sb d;
  memset(&d, 0, sizeof d);
  const char *p = out;
  while (*p) {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    if (len >= 14 && strncmp(p, "__JSH_RESULT__", 14) == 0) {
      char *v = jsh_dup_n(p + 14, len - 14);
      while (strlen(v) > 0 && (v[strlen(v) - 1] == '\r' || v[strlen(v) - 1] == ' ')) v[strlen(v) - 1] = 0;
      *value = v;
    } else {
      jsh_sb_add(&d, jsh_dup_n(p, len));
      if (nl) jsh_sb_ch(&d, '\n');
    }
    if (!nl) break;
    p = nl + 1;
  }
  *display = d.p ? d.p : jsh_dup("");
}

static void jsh_forward(jsh_state *st, int64_t stream, const char *text) {
  if (!text || !*text) return;
  if (stream) jc_ps_print_str(stream, jsh_str(text));
  else jc_ps_print_str(jc_system_out(), jsh_str(text));
}

static char *jsh_eval_program(jsh_state *st, const char *program, int32_t print_expr,
                              char **out_value, int32_t *status, char **diag) {
  char *out = NULL, *err = NULL;
  int cc = 0, rc = 0;
  jsh_compile_run(st, program, &out, &err, &cc, &rc);
  *status = 0;
  *out_value = NULL;
  *diag = NULL;
  if (cc != 0) {
    *status = 5; /* REJECTED */
    *diag = jsh_dup(err ? err : "compilation failed");
    return out;
  }
  if (rc != 0) {
    *status = 0;
    *diag = jsh_dup(err ? err : "runtime exception");
  }
  char *value = NULL, *display = NULL;
  jsh_extract_result(out, &value, &display);
  if (print_expr) *out_value = value;
  jsh_forward(st, st->out, display);
  return out;
}

/* ---------------- JShell / Builder ---------------- */

static int64_t jsh_new_object(void) {
  int64_t o = jsh_obj("jdk/jshell/JShell");
  if (!o) return 0;
  jsh_state *st = (jsh_state *)GC_MALLOC(sizeof(jsh_state));
  jsh_state_init(st, o);
  *(jsh_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

void jc_jsh_init_from_builder(int64_t self, int64_t builder) {
  if (!self) jc_throw_null();
  jsh_state *st = (jsh_state *)GC_MALLOC(sizeof(jsh_state));
  jsh_state_init(st, self);
  if (builder) {
    jsh_builder *b = jsh_bld_of(builder);
    if (b) {
      st->in = b->in ? b->in : jc_system_in();
      st->out = b->out;
      st->err = b->err;
      if (b->extra_cp && *b->extra_cp) st->extra_cp = jsh_dup(b->extra_cp);
    }
  }
  *(jsh_state **)((char *)(intptr_t)self + 8) = st;
}

static int64_t jsh_builder_new(void) {
  int64_t o = jsh_obj("jdk/jshell/JShell$Builder");
  if (!o) return 0;
  jsh_builder *b = (jsh_builder *)GC_MALLOC(sizeof(jsh_builder));
  memset(b, 0, sizeof *b);
  *(jsh_builder **)((char *)(intptr_t)o + 8) = b;
  return o;
}

int64_t jc_jsh_builder(void) { return jsh_builder_new(); }
void jc_jsh_builder_init(int64_t self) {
  if (!self) return;
  jsh_builder *b = (jsh_builder *)GC_MALLOC(sizeof(jsh_builder));
  memset(b, 0, sizeof *b);
  *(jsh_builder **)((char *)(intptr_t)self + 8) = b;
}
int64_t jc_jsh_builder_in(int64_t self, int64_t v) { jsh_bld_of(self)->in = v; return self; }
int64_t jc_jsh_builder_out(int64_t self, int64_t v) { jsh_bld_of(self)->out = v; return self; }
int64_t jc_jsh_builder_err(int64_t self, int64_t v) { jsh_bld_of(self)->err = v; return self; }
int64_t jc_jsh_builder_self(int64_t self, int64_t v) { (void)v; return self; }
int64_t jc_jsh_builder_self2(int64_t self, int64_t a, int64_t b) { (void)a; (void)b; return self; }
int64_t jc_jsh_builder_build(int64_t self) {
  int64_t o = jsh_new_object();
  if (!o) return 0;
  jc_jsh_init_from_builder(o, self);
  return o;
}
int64_t jc_jsh_create(void) {
  int64_t b = jsh_builder_new();
  return jc_jsh_builder_build(b);
}

int64_t jc_jsh_eval(int64_t self, int64_t input) {
  jsh_state *st = jsh_of(self);
  if (st->closed) jsh_throw("java/lang/IllegalStateException", "JShell is closed");
  char *raw = jsh_utf8(input);
  char *src = jsh_trim_dup(raw ? raw : "");
  int64_t result = jsh_list_new();
  if (!*src) return result;
  if (src[0] == '/') {
    if (strncmp(src, "/exit", 5) == 0) st->closed = 1;
    return result;
  }
  int32_t kind = 5, subkind = 16;
  char *extra = NULL;
  int32_t extra_kind = -1;
  char *name = jsh_dup(""), *type_name = jsh_dup("");
  char *body = NULL;
  int32_t print_expr = 0;
  char *var_field_src = NULL;

  if (strncmp(src, "import ", 7) == 0) {
    kind = 0; subkind = strstr(src, "static ") ? (strchr(src, '*') ? 3 : 2) : (strchr(src, '*') ? 1 : 0);
    extra = jsh_dup(src);
    extra_kind = 0;
  } else if (jsh_is_type_decl(src)) {
    kind = 1; subkind = 4;
    if (strstr(src, "interface ")) subkind = 5;
    else if (strstr(src, "enum ")) subkind = 6;
    else if (strstr(src, "record ")) subkind = 7;
    else if (strstr(src, "@interface")) subkind = 8;
    extra = jsh_static_prefix(src, NULL);
    extra_kind = 1;
    // extract type name
    char *p = src;
    while (*p && *p != 'c' && *p != 'i' && *p != 'e' && *p != 'r' && *p != '@') p++;
    while (*p == 'c' || *p == 'l' || *p == 'a' || *p == 's' || *p == 'i' || *p == 'n' || *p == 't' || *p == 'e' || *p == 'r' || *p == 'f' || *p == 'u' || *p == 'm' || *p == 'o' || *p == 'd' || *p == '@' || *p == ' ') p++;
    char *q = p;
    while (*q && (jsh_is_ident_char(*q) && *q != '.')) q++;
    name = jsh_dup_n(p, (size_t)(q - p));
  } else if (jsh_is_method_decl(src)) {
    kind = 2; subkind = 9;
    extra = jsh_static_prefix(src, NULL);
    extra_kind = 2;
    char *lp = strchr(src, '(');
    if (lp) {
      char *q = lp;
      while (q > src && (q[-1] == ' ' || jsh_is_ident_char(q[-1]))) q--;
      while (q < lp && !jsh_is_ident_char(*q)) q++;
      char *e = q;
      while (e < lp && jsh_is_ident_char(*e)) e++;
      name = jsh_dup_n(q, (size_t)(e - q));
    }
    char *rp = strchr(src, ')');
    if (rp) type_name = jsh_dup_n(src, strlen(src));
  } else if (jsh_parse_var(src, &name, &type_name)) {
    kind = 3; subkind = strchr(src, '=') ? 11 : 10;
    var_field_src = jsh_static_prefix(src, NULL);
    extra = jsh_dup(var_field_src);
    extra_kind = 3;
  } else {
    size_t n = strlen(src);
    int trailing_semi = n > 0 && src[n - 1] == ';';
    char *core = jsh_trim_dup(trailing_semi ? jsh_dup_n(src, n - 1) : src);
    int is_stmt = 0;
    if (jsh_starts_word(core, "if") || jsh_starts_word(core, "for") || jsh_starts_word(core, "while") ||
        jsh_starts_word(core, "switch") || jsh_starts_word(core, "try") || jsh_starts_word(core, "return") ||
        jsh_starts_word(core, "throw") || jsh_starts_word(core, "synchronized") ||
        jsh_starts_word(core, "do") || jsh_starts_word(core, "else") ||
        jsh_starts_word(core, "break") || jsh_starts_word(core, "continue") ||
        strstr(core, "System.out") != NULL || strstr(core, "System.err") != NULL) is_stmt = 1;
    if (trailing_semi && !strchr(core, '(') && !strchr(core, '=') && !strchr(core, '{')) is_stmt = 0;
    if (trailing_semi && strchr(core, '(') && !strchr(core, '=') && !jsh_starts_word(core, "(")) is_stmt = 1;
    if (!trailing_semi && strstr(core, "System.out") != NULL) { is_stmt = 1; trailing_semi = 1; }
    if (strchr(core, '=') && !strchr(core, '(') && trailing_semi) is_stmt = 1;
    if (is_stmt) {
      kind = 5; subkind = 16;
      jsh_sb bb; memset(&bb, 0, sizeof bb);
      jsh_sb_add(&bb, core);
      if (trailing_semi) jsh_sb_ch(&bb, ';');
      body = bb.p ? bb.p : jsh_dup("");
    } else {
      kind = 4; subkind = 15;
      print_expr = 1;
      body = core;
    }
  }

  char *program = jsh_build_program(st, extra_kind, extra, body, print_expr);
  char *out_value = NULL, *diag = NULL;
  int32_t status = 0;
  jsh_eval_program(st, program, print_expr, &out_value, &status, &diag);

  jsh_snip *sp = jsh_snip_add(st, src, kind, subkind, name, type_name);
  sp->status = status;
  sp->value = out_value ? jsh_dup(out_value) : NULL;
  sp->diag_msg = diag ? jsh_dup(diag) : NULL;

  if (status == 0) {
    if (kind == 0) jsh_add_decl_array(&st->imports, &st->nimports, &st->icap, sp, extra ? extra : src);
    else if (kind == 1) jsh_add_decl_array(&st->types, &st->ntypes, &st->tcap, sp, extra ? extra : src);
    else if (kind == 2) jsh_add_decl_array(&st->methods, &st->nmethods, &st->mcap, sp, extra ? extra : src);
    else if (kind == 3) jsh_add_var(st, sp, extra ? extra : src, name, type_name);
  }
  int32_t prev = 6; /* NONEXISTENT */
  int64_t ev = jsh_event_new(sp, status, prev, sp->value);
  if (ev) jc_list_add(result, ev);
  return result;
}

static int64_t jsh_snippets_filter(int64_t self, int32_t filter) {
  jsh_state *st = jsh_of(self);
  int64_t l = jsh_list_new();
  for (jsh_snip *s = st->head; s; s = s->next) {
    if (s->status > 2) continue;
    if (filter >= 0 && s->kind != filter) continue;
    if (s->obj) jc_list_add(l, s->obj);
  }
  return jc_stream_new(l, 0);
}
int64_t jc_jsh_snippets_all(int64_t self) { return jsh_snippets_filter(self, -1); }
int64_t jc_jsh_snippets_var(int64_t self) { return jsh_snippets_filter(self, 3); }
int64_t jc_jsh_snippets_method(int64_t self) { return jsh_snippets_filter(self, 2); }
int64_t jc_jsh_snippets_type(int64_t self) { return jsh_snippets_filter(self, 1); }
int64_t jc_jsh_snippets_import(int64_t self) { return jsh_snippets_filter(self, 0); }

int64_t jc_jsh_snippet_status(int64_t self, int64_t snip) {
  (void)self;
  jsh_snip *s = jsh_sn_of(snip);
  return jc_jsh_enum_const(0, s ? s->status : 6);
}

int64_t jc_jsh_emptyStream(int64_t self) { (void)self; return jc_stream_new(jsh_list_new(), 0); }

int64_t jc_jsh_diagnostics(int64_t self, int64_t snip) {
  (void)self;
  jsh_snip *s = jsh_sn_of(snip);
  int64_t l = jsh_list_new();
  if (s && s->status == 5 && s->diag_msg && *s->diag_msg) {
    int64_t d = jsh_obj("jdk/jshell/Diag");
    if (d) {
      char **slot = (char **)GC_MALLOC(sizeof(char *));
      *slot = jsh_dup(s->diag_msg);
      *(char ***)((char *)(intptr_t)d + 8) = slot;
      jc_list_add(l, d);
    }
  }
  return jc_stream_new(l, 0);
}

int32_t jc_jsh_diag_isError(int64_t self) { (void)self; return 1; }
int64_t jc_jsh_diag_code(int64_t self) { (void)self; return jsh_str("compiler.err"); }
int64_t jc_jsh_diag_message(int64_t self, int64_t loc) {
  (void)loc;
  char **slot = self ? *(char ***)((char *)(intptr_t)self + 8) : NULL;
  return jsh_str(slot && *slot ? *slot : "");
}

int64_t jc_jsh_varValue(int64_t self, int64_t snip) {
  jsh_state *st = jsh_of(self);
  jsh_snip *s = jsh_sn_of(snip);
  if (!s || s->kind != 3) return 0;
  char *body = jsh_dup(s->name);
  char *program = jsh_build_program(st, -1, NULL, body, 1);
  char *out_value = NULL, *diag = NULL;
  int32_t status = 0;
  jsh_eval_program(st, program, 1, &out_value, &status, &diag);
  return out_value ? jsh_str(out_value) : 0;
}

int64_t jc_jsh_drop(int64_t self, int64_t snip) {
  jsh_state *st = jsh_of(self);
  jsh_snip *s = jsh_sn_of(snip);
  int64_t result = jsh_list_new();
  if (!s) return result;
  s->status = 3; /* DROPPED */
  if (s->kind == 3) {
    for (int32_t i = 0; i < st->nvars; i++) {
      if (st->vars[i].snip == s) {
        for (int32_t j = i + 1; j < st->nvars; j++) st->vars[j - 1] = st->vars[j];
        st->nvars--;
        break;
      }
    }
  }
  int64_t ev = jsh_event_new(s, 3, 0, NULL);
  if (ev) jc_list_add(result, ev);
  return result;
}

void jc_jsh_addToClasspath(int64_t self, int64_t path) {
  jsh_state *st = jsh_of(self);
  char *p = jsh_utf8(path);
  if (!p) return;
  if (!st->extra_cp || !*st->extra_cp) {
    st->extra_cp = jsh_dup(p);
  } else {
    size_t n = strlen(st->extra_cp) + strlen(p) + 2;
    char *np = (char *)GC_MALLOC(n);
    snprintf(np, n, "%s:%s", st->extra_cp, p);
    st->extra_cp = np;
  }
}

void jc_jsh_stop(int64_t self) { (void)self; }
void jc_jsh_close(int64_t self) { if (self) jsh_of(self)->closed = 1; }

int64_t jc_jsh_subscription(int64_t self, int64_t consumer) {
  (void)self; (void)consumer;
  return jsh_obj("jdk/jshell/JShell$Subscription");
}
void jc_jsh_noop2(int64_t a, int64_t b) { (void)a; (void)b; }
int64_t jc_jsh_messageFormat(int64_t self, int64_t fmt, int64_t args) {
  (void)self; (void)args;
  return fmt;
}
int64_t jc_jsh_emptyList1(int64_t a) { (void)a; return jsh_list_new(); }
int64_t jc_jsh_emptyList2(int64_t a, int64_t b) { (void)a; (void)b; return jsh_list_new(); }
int64_t jc_jsh_emptyList4a(int64_t a, int64_t b, int32_t c, int64_t d) { (void)a; (void)b; (void)c; (void)d; return jsh_list_new(); }
int64_t jc_jsh_emptyList4b(int64_t a, int64_t b, int32_t c, int32_t d) { (void)a; (void)b; (void)c; (void)d; return jsh_list_new(); }
int64_t jc_jsh_null2(int64_t a, int64_t b) { (void)a; (void)b; return 0; }
int64_t jc_jsh_nullString(int64_t a, int64_t b, int32_t c) { (void)a; (void)b; (void)c; return 0; }
int32_t jc_jsh_zero(int64_t a) { (void)a; return 0; }
int64_t jc_jsh_zeroLong(int64_t a) { (void)a; return 0; }
int32_t jc_jsh_true(int64_t a) { (void)a; return 1; }
int32_t jc_jsh_false(int64_t a) { (void)a; return 0; }

/* ---------------- SourceCodeAnalysis ---------------- */

typedef struct jsh_ci {
  int32_t completeness;
  char *source;
} jsh_ci;

int64_t jc_jsh_sourceAnalysis(int64_t self) {
  jsh_state *st = jsh_of(self);
  int64_t o = jsh_obj("jdk/jshell/SourceCodeAnalysis");
  if (o) *(jsh_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

static int32_t jsh_completeness_of(const char *s) {
  const char *p = s;
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
  if (!*p) return 4; /* EMPTY */
  int depth = 0, paren = 0;
  int in_str = 0;
  char quote = 0;
  for (; *p; p++) {
    char c = *p;
    if (in_str) {
      if (c == '\\') { p++; continue; }
      if (c == quote) in_str = 0;
      continue;
    }
    if (c == '"' || c == '\'') { in_str = 1; quote = c; continue; }
    if (c == '{') depth++;
    else if (c == '}') depth--;
    else if (c == '(') paren++;
    else if (c == ')') paren--;
  }
  if (depth > 0 || paren > 0) return 2; /* DEFINITELY_INCOMPLETE */
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) n--;
  if (n > 0 && s[n - 1] == ';') return 1; /* COMPLETE_WITH_SEMI */
  return 0; /* COMPLETE */
}

int64_t jc_jsh_sa_analyzeCompletion(int64_t self, int64_t input) {
  (void)self;
  char *src = jsh_utf8(input);
  int64_t o = jsh_obj("jc/JshCompletionInfo");
  if (!o) return 0;
  jsh_ci *ci = (jsh_ci *)GC_MALLOC(sizeof(jsh_ci));
  ci->completeness = jsh_completeness_of(src ? src : "");
  ci->source = jsh_dup(src ? src : "");
  *(jsh_ci **)((char *)(intptr_t)o + 8) = ci;
  return o;
}

int64_t jc_jsh_ci_completeness(int64_t self) {
  jsh_ci *c = self ? *(jsh_ci **)((char *)(intptr_t)self + 8) : NULL;
  return jc_jsh_enum_const(3, c ? c->completeness : 5);
}
int64_t jc_jsh_ci_remaining(int64_t self) { (void)self; return jsh_str(""); }
int64_t jc_jsh_ci_source(int64_t self) {
  jsh_ci *c = self ? *(jsh_ci **)((char *)(intptr_t)self + 8) : NULL;
  return jsh_str(c ? c->source : "");
}
int64_t jc_jsh_sa_qualNames(int64_t self, int64_t input, int32_t cursor) {
  (void)self; (void)input; (void)cursor;
  return jsh_obj("jdk/jshell/SourceCodeAnalysis$QualifiedNames");
}
