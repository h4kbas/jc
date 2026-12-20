/* In-process diagnostics: thread dumps, heap histogram, heap summary and
 * jcmd-style command dispatch. These back the Attach API listener and the
 * jc jcmd/jmap/jstack/jstat equivalents. */
#include "jc.h"

#include <ctype.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(JC_NO_GC)
#if defined(__has_include)
#if __has_include(<gc/gc_mark.h>)
#include <gc/gc_mark.h>
#define JC_HAVE_GC_MARK 1
#elif __has_include(<gc_mark.h>)
#include <gc_mark.h>
#define JC_HAVE_GC_MARK 1
#endif
#endif
#endif

extern int64_t jc_mgmt_runtime_uptime(int64_t s);

typedef struct DiagBuf {
  char *p;
  size_t len, cap;
} DiagBuf;

static void db_need(DiagBuf *b, size_t extra) {
  if (b->len + extra + 1 <= b->cap) return;
  size_t nc = b->cap ? b->cap * 2 : 1024;
  while (nc < b->len + extra + 1) nc *= 2;
  char *np = (char *)realloc(b->p, nc);
  if (np == NULL) return;
  b->p = np;
  b->cap = nc;
}
static void db_puts(DiagBuf *b, const char *s) {
  if (s == NULL) return;
  size_t n = strlen(s);
  db_need(b, n);
  if (b->p == NULL) return;
  memcpy(b->p + b->len, s, n);
  b->len += n;
  b->p[b->len] = 0;
}
static void db_printf(DiagBuf *b, const char *fmt, ...) {
  char tmp[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
  va_end(ap);
  if (n < 0) return;
  if ((size_t)n < sizeof tmp) {
    db_puts(b, tmp);
    return;
  }
  char *big = (char *)malloc((size_t)n + 1);
  if (big == NULL) return;
  va_start(ap, fmt);
  vsnprintf(big, (size_t)n + 1, fmt, ap);
  va_end(ap);
  db_puts(b, big);
  free(big);
}
static char *db_take(DiagBuf *b) {
  if (b->p == NULL) {
    b->p = (char *)malloc(1);
    if (b->p != NULL) b->p[0] = 0;
  }
  return b->p;
}
static void db_dotted(DiagBuf *b, const char *cls) {
  if (cls == NULL) return;
  for (const char *p = cls; *p != 0; p++) {
    char c = *p == '/' ? '.' : *p;
    db_need(b, 1);
    if (b->p == NULL) return;
    b->p[b->len++] = c;
    b->p[b->len] = 0;
  }
}

static const char *state_name(int32_t s) {
  switch (s) {
    case 0: return "NEW";
    case 1: return "RUNNABLE";
    case 2: return "BLOCKED";
    case 3: return "WAITING";
    case 4: return "TIMED_WAITING";
    case 5: return "TERMINATED";
    default: return "RUNNABLE";
  }
}

static void db_obj_desc(DiagBuf *b, int64_t obj) {
  const char *cls = "java.lang.Object";
  if (obj != 0) {
    jc_object *o = (jc_object *)(intptr_t)obj;
    if (o->klass != NULL && jc_is_class_ptr((int64_t)(intptr_t)o->klass) &&
        o->klass->name != NULL) {
      db_dotted(b, o->klass->name);
      return;
    }
  }
  db_puts(b, cls);
}

char *jc_diag_thread_dump_opts(int32_t include_locks) {
  DiagBuf b = {0};
  db_puts(&b, "Full thread dump jc:\n\n");
  int32_t cap = jc_mgmt_thread_count() + 8;
  if (cap < 8) cap = 8;
  jc_thread_snapshot *snap = (jc_thread_snapshot *)calloc((size_t)cap, sizeof *snap);
  if (snap == NULL) return db_take(&b);
  int32_t n = jc_thread_snapshot_all(snap, cap);
  for (int32_t i = 0; i < n; i++) {
    jc_thread_snapshot *t = &snap[i];
    const char *name = t->name[0] ? t->name : "Thread";
    db_printf(&b, "\"%s\" #%lld prio=%d os_prio=0 daemon=%s tid=0x%llx nid=0x%llx state=%s\n",
              name, (long long)t->id, t->priority, t->daemon ? "true" : "false",
              (unsigned long long)t->tid, (unsigned long long)t->tid,
              state_name(t->state));
    db_printf(&b, "   java.lang.Thread.State: %s\n", state_name(t->state));
    if (include_locks && t->waiting_on != 0) {
      db_printf(&b, "\t- waiting on <0x%llx> (a ",
                (unsigned long long)t->waiting_on);
      db_obj_desc(&b, t->waiting_on);
      db_puts(&b, ")\n");
    }
    jc_frame *f = t->tid != 0 ? jc_frames_head_for(t->tid) : NULL;
    int frames = 0;
    for (; f != NULL; f = f->prev) {
      if (f->cls == NULL || f->method == NULL) continue;
      db_puts(&b, "\tat ");
      db_dotted(&b, f->cls);
      db_printf(&b, ".%s(", f->method);
      if (f->file != NULL && f->file[0] != 0) db_puts(&b, f->file);
      else db_puts(&b, "Unknown Source");
      if (f->line > 0) db_printf(&b, ":%d", f->line);
      db_puts(&b, ")\n");
      frames++;
    }
    if (frames == 0) db_puts(&b, "\tat <native>\n");
    if (include_locks && t->tid != 0) {
      int64_t locks[64];
      int32_t nl = jc_thread_owned_monitors(t->tid, locks, 64);
      if (nl > 64) nl = 64;
      for (int32_t k = 0; k < nl; k++) {
        db_printf(&b, "\t- locked <0x%llx> (a ",
                  (unsigned long long)locks[k]);
        db_obj_desc(&b, locks[k]);
        db_puts(&b, ")\n");
      }
    }
    db_puts(&b, "\n");
  }
  free(snap);
  return db_take(&b);
}

char *jc_diag_thread_dump(void) { return jc_diag_thread_dump_opts(0); }

#if !defined(JC_NO_GC) && defined(JC_HAVE_GC_MARK)
typedef struct HistSlot {
  void *klass;
  const char *name;
  size_t count;
  size_t bytes;
} HistSlot;
typedef struct HistCtx {
  HistSlot *slots;
  size_t cap;
  size_t used;
} HistCtx;

static size_t ptr_hash(void *p) {
  uintptr_t v = (uintptr_t)p;
  v ^= v >> 33; v *= 0xff51afd7ed558ccdULL;
  v ^= v >> 33; v *= 0xc4ceb9fe1a85ec53ULL;
  v ^= v >> 33;
  return (size_t)v;
}
static HistSlot *hist_lookup(HistCtx *c, void *klass, int insert, const char *name) {
  size_t mask = c->cap - 1;
  size_t i = ptr_hash(klass) & mask;
  for (size_t probe = 0; probe < c->cap; probe++) {
    HistSlot *s = &c->slots[(i + probe) & mask];
    if (s->klass == klass) return s;
    if (s->klass == NULL) {
      if (!insert || c->used >= c->cap - 1) return NULL;
      s->klass = klass;
      s->name = name;
      c->used++;
      return s;
    }
  }
  return NULL;
}
static void GC_CALLBACK hist_walk_cb(void *obj, size_t bytes, void *data) {
  HistCtx *c = (HistCtx *)data;
  if (obj == NULL) return;
  jc_object *o = (jc_object *)obj;
  void *k = (void *)o->klass;
  if (k == NULL) return;
  HistSlot *s = hist_lookup(c, k, 0, NULL);
  if (s != NULL) {
    s->count++;
    s->bytes += bytes;
  }
}
static void *hist_walk_locked(void *arg) {
  HistCtx *c = (HistCtx *)arg;
  GC_enumerate_reachable_objects_inner(hist_walk_cb, c);
  return NULL;
}
static int hist_cmp(const void *a, const void *b) {
  const HistSlot *x = (const HistSlot *)a;
  const HistSlot *y = (const HistSlot *)b;
  if (x->bytes < y->bytes) return 1;
  if (x->bytes > y->bytes) return -1;
  if (x->count < y->count) return 1;
  if (x->count > y->count) return -1;
  const char *xn = x->name ? x->name : "";
  const char *yn = y->name ? y->name : "";
  return strcmp(xn, yn);
}
#endif

char *jc_diag_heap_histogram(void) {
  DiagBuf b = {0};
  db_puts(&b, " num     #instances         #bytes  class name (module)\n");
  db_puts(&b, "-------------------------------------------------------\n");
#if !defined(JC_NO_GC) && defined(JC_HAVE_GC_MARK)
  int32_t compiled_n = 0;
  jc_class **compiled = jc_runtime_class_list(&compiled_n);
  int32_t runtime_n = jc_classloader_collect_runtime_classes(NULL, 0);
  int32_t known = compiled_n + runtime_n + 8;
  jc_class **all = (jc_class **)calloc((size_t)known, sizeof(jc_class *));
  HistCtx ctx;
  memset(&ctx, 0, sizeof ctx);
  size_t cap = 16;
  while (cap < (size_t)known * 2) cap <<= 1;
  ctx.cap = cap;
  ctx.slots = (HistSlot *)calloc(cap, sizeof(HistSlot));
  if (all != NULL && ctx.slots != NULL) {
    int32_t nknown = 0;
    for (int32_t i = 0; i < compiled_n; i++) {
      jc_class *k = compiled[i];
      if (k == NULL) continue;
      int32_t dup = 0;
      for (int32_t j = 0; j < nknown; j++) if (all[j] == k) { dup = 1; break; }
      if (!dup) all[nknown++] = k;
    }
    if (runtime_n > 0) {
      jc_class **rest = (jc_class **)calloc((size_t)runtime_n + 8, sizeof(jc_class *));
      if (rest != NULL) {
        int32_t got = jc_classloader_collect_runtime_classes(rest, runtime_n + 8);
        for (int32_t i = 0; i < got; i++) {
          jc_class *k = rest[i];
          if (k == NULL) continue;
          int32_t dup = 0;
          for (int32_t j = 0; j < nknown; j++) if (all[j] == k) { dup = 1; break; }
          if (!dup && nknown < known) all[nknown++] = k;
        }
        free(rest);
      }
    }
    for (int32_t i = 0; i < nknown; i++) {
      hist_lookup(&ctx, all[i], 1, all[i]->name);
    }
    GC_gcollect();
    GC_call_with_alloc_lock(hist_walk_locked, &ctx);
    HistSlot *live = (HistSlot *)calloc(ctx.cap, sizeof(HistSlot));
    size_t nl = 0;
    if (live != NULL) {
      for (size_t i = 0; i < ctx.cap; i++) {
        if (ctx.slots[i].klass != NULL && ctx.slots[i].count > 0)
          live[nl++] = ctx.slots[i];
      }
      qsort(live, nl, sizeof *live, hist_cmp);
      size_t total_i = 0, total_b = 0;
      for (size_t i = 0; i < nl; i++) {
        char namebuf[512];
        const char *cn = live[i].name ? live[i].name : "<unknown>";
        size_t j = 0;
        for (; cn[j] != 0 && j + 1 < sizeof namebuf; j++) {
          char c = cn[j];
          if (cn[0] != '[' && c == '/') c = '.';
          namebuf[j] = c;
        }
        namebuf[j] = 0;
        db_printf(&b, "%4zu: %12zu %14zu  %s\n", i + 1, live[i].count, live[i].bytes, namebuf);
        total_i += live[i].count;
        total_b += live[i].bytes;
      }
      db_printf(&b, "Total           %12zu %14zu\n", total_i, total_b);
      free(live);
    }
    free(ctx.slots);
  }
  free(all);
#else
  db_puts(&b, "Total                      0              0\n");
#endif
  return db_take(&b);
}

char *jc_diag_heap_info(void) {
  DiagBuf b = {0};
  int64_t used = jc_heap_used_bytes();
  int64_t total = jc_heap_total_bytes();
  int64_t max = jc_heap_max_bytes();
  int64_t init = jc_heap_initial_bytes();
  db_puts(&b, "Heap\n");
  db_printf(&b, " used=%lld bytes, committed=%lld bytes, max=%lld bytes, initial=%lld bytes\n",
            (long long)used, (long long)total, (long long)max, (long long)init);
  db_printf(&b, " GC: Boehm conservative collector, loaded classes=%d, threads=%d\n",
            jc_loaded_class_count(), jc_mgmt_thread_count());
  return db_take(&b);
}

static void append_props(DiagBuf *b) {
  for (int32_t i = 0;; i++) {
    int64_t kso = 0, vso = 0;
    if (!jc_system_property_snapshot(i, &kso, &vso)) break;
    jc_string *ks = (jc_string *)(intptr_t)kso;
    jc_string *vs = (jc_string *)(intptr_t)vso;
    if (ks == NULL) continue;
    for (int32_t j = 0; j < ks->length; j++) {
      uint32_t c = ks->chars[j];
      db_need(b, 4);
      if (b->p == NULL) return;
      if (c < 0x80) b->p[b->len++] = (char)c;
      else if (c < 0x800) { b->p[b->len++] = (char)(0xC0 | (c >> 6)); b->p[b->len++] = (char)(0x80 | (c & 0x3F)); }
      else { b->p[b->len++] = (char)(0xE0 | (c >> 12)); b->p[b->len++] = (char)(0x80 | ((c >> 6) & 0x3F)); b->p[b->len++] = (char)(0x80 | (c & 0x3F)); }
    }
    db_puts(b, "=");
    if (vs != NULL) {
      for (int32_t j = 0; j < vs->length; j++) {
        uint32_t c = vs->chars[j];
        db_need(b, 4);
        if (b->p == NULL) return;
        if (c < 0x80) b->p[b->len++] = (char)c;
        else if (c < 0x800) { b->p[b->len++] = (char)(0xC0 | (c >> 6)); b->p[b->len++] = (char)(0x80 | (c & 0x3F)); }
        else { b->p[b->len++] = (char)(0xE0 | (c >> 12)); b->p[b->len++] = (char)(0x80 | ((c >> 6) & 0x3F)); b->p[b->len++] = (char)(0x80 | (c & 0x3F)); }
      }
    }
    db_puts(b, "\n");
  }
}

char *jc_diag_vm_stats(void) {
  DiagBuf b = {0};
  db_printf(&b, "uptime=%lld\n", (long long)jc_mgmt_runtime_uptime(0));
  db_printf(&b, "heap_used=%lld\n", (long long)jc_heap_used_bytes());
  db_printf(&b, "heap_committed=%lld\n", (long long)jc_heap_total_bytes());
  db_printf(&b, "heap_max=%lld\n", (long long)jc_heap_max_bytes());
  db_printf(&b, "heap_init=%lld\n", (long long)jc_heap_initial_bytes());
  db_printf(&b, "classes=%d\n", jc_loaded_class_count());
  db_printf(&b, "classes_total=%lld\n", (long long)jc_total_loaded_class_count());
  db_printf(&b, "classes_unloaded=%lld\n", (long long)jc_unloaded_class_count());
  db_printf(&b, "threads=%d\n", jc_mgmt_thread_count());
  db_printf(&b, "daemon_threads=%d\n", jc_mgmt_daemon_thread_count());
  return db_take(&b);
}

static int32_t parse_heap_dump_args(const char *args, char *path, size_t cap,
                                    int32_t *live) {
  if (path == NULL || cap == 0) return 0;
  path[0] = 0;
  if (live != NULL) *live = 0;
  if (args == NULL) return 0;
  const char *p = args;
  while (*p != 0) {
    while (*p != 0 && isspace((unsigned char)*p)) p++;
    if (*p == 0) break;
    if (*p == '-') {
      const char *start = p + 1;
      const char *end = start;
      while (*end != 0 && !isspace((unsigned char)*end)) end++;
      size_t n = (size_t)(end - start);
      if (n == 4 && strncmp(start, "live", 4) == 0) {
        if (live) *live = 1;
      } else if (n == 3 && strncmp(start, "all", 3) == 0) {
        if (live) *live = 0;
      }
      p = end;
      continue;
    }
    char quote = 0;
    if (*p == '"' || *p == '\'') quote = *p++;
    size_t n = 0;
    while (*p != 0 && (quote ? *p != quote : !isspace((unsigned char)*p))) {
      if (n + 1 < cap) path[n++] = *p;
      p++;
    }
    if (quote && *p == quote) p++;
    path[n] = 0;
    if (path[0] != 0) break;
  }
  return path[0] != 0;
}

char *jc_diag_command(const char *cmd, const char *args, int32_t *status) {
  if (status != NULL) *status = 0;
  if (cmd == NULL || cmd[0] == 0 || strcmp(cmd, "help") == 0) {
    return strdup("The following commands are available:\n"
                  "help\n"
                  "VM.version\n"
                  "VM.uptime\n"
                  "VM.system_properties\n"
                  "VM.flags\n"
                  "VM.command_line\n"
                  "VM.info\n"
                  "GC.class_histogram\n"
                  "GC.heap_info\n"
                  "GC.heap_dump\n"
                  "GC.run\n"
                  "GC.run_finalization\n"
                  "Thread.print\n"
                  "ManagementAgent.start_local\n");
  }
  if (strcmp(cmd, "Thread.print") == 0) {
    int32_t locks = args != NULL && strstr(args, "-l") != NULL;
    return jc_diag_thread_dump_opts(locks);
  }
  if (strcmp(cmd, "GC.class_histogram") == 0) return jc_diag_heap_histogram();
  if (strcmp(cmd, "GC.heap_dump") == 0) {
    char path[2048];
    int32_t live = 0;
    if (!parse_heap_dump_args(args, path, sizeof path, &live)) {
      if (status != NULL) *status = 1;
      return strdup("Usage: GC.heap_dump [-all|-live] <filename>\n");
    }
    int64_t bytes = 0;
    char err[512];
    err[0] = 0;
    if (!jc_diag_heap_dump(path, live, &bytes, err, sizeof err)) {
      if (status != NULL) *status = 1;
      DiagBuf b = {0};
      db_printf(&b, "%s\n", err[0] ? err : "heap dump failed");
      return db_take(&b);
    }
    char *out = (char *)malloc(128);
    if (out != NULL)
      snprintf(out, 128, "Heap dump file created [%lld bytes]\n",
               (long long)bytes);
    return out;
  }
  if (strcmp(cmd, "GC.heap_info") == 0) return jc_diag_heap_info();
  if (strcmp(cmd, "GC.run") == 0) { jc_system_gc(); return strdup("Command executed successfully\n"); }
  if (strcmp(cmd, "GC.run_finalization") == 0) { jc_system_runFinalization(); return strdup("Command executed successfully\n"); }
  if (strcmp(cmd, "ManagementAgent.start_local") == 0) return strdup("Agent started successfully\n");
  if (strcmp(cmd, "VM.uptime") == 0) {
    char *out = (char *)malloc(64);
    if (out != NULL) snprintf(out, 64, "%lld\n", (long long)jc_mgmt_runtime_uptime(0));
    return out;
  }
  if (strcmp(cmd, "VM.version") == 0) {
    return strdup("jc 0.1.0 native runtime\nJava 21 compatible\n");
  }
  if (strcmp(cmd, "VM.flags") == 0) {
    char *flags = jc_vm_flags_string();
    return flags != NULL ? flags : strdup("");
  }
  if (strcmp(cmd, "VM.system_properties") == 0) {
    DiagBuf b = {0};
    append_props(&b);
    return db_take(&b);
  }
  if (strcmp(cmd, "VM.info") == 0) {
    DiagBuf b = {0};
    char *hi = jc_diag_heap_info();
    db_puts(&b, hi);
    free(hi);
    db_printf(&b, " threads=%d classes=%d uptime=%lldms\n",
              jc_mgmt_thread_count(), jc_loaded_class_count(),
              (long long)jc_mgmt_runtime_uptime(0));
    return db_take(&b);
  }
  if (status != NULL) *status = 1;
  DiagBuf b = {0};
  db_printf(&b, "Unknown diagnostic command '%s'\n", cmd);
  return db_take(&b);
}
