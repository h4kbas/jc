/* Runtime VM option parsing, GC logging and OOM diagnostics hooks.
 *
 * Native jc binaries accept HotSpot-style options on the command line before
 * the Java program arguments (or in JC_OPTS / JAVA_TOOL_OPTIONS):
 *   -Xmx<size>, -Xms<size>, -XX:MaxHeapSize=..., -XX:InitialHeapSize=...
 *   -XX:+/-UseCompressedOops, -XX:+/-PrintGC, -XX:+PrintGCDetails
 *   -Xlog:gc[:file=<path>][:time,uptime], -XX:+HeapDumpOnOutOfMemoryError
 *   -XX:HeapDumpPath=<path>, -XX:OnOutOfMemoryError=<cmd>
 *   -XX:ErrorFile=<path>, -XX:+CrashOnOutOfMemoryError
 */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "jc.h"

#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifndef JC_NO_GC
#include <gc.h>
#endif

#define JC_MAX_VM_OPTS 128

static char *g_vm_opts[JC_MAX_VM_OPTS];
static int32_t g_vm_opt_count;
static int32_t g_vm_arg_start = 1;
static int32_t g_vm_initialized;

static uint64_t g_heap_max_opt;
static uint64_t g_heap_initial_opt;
static int32_t g_has_heap_max;
static int32_t g_has_heap_initial;
static int32_t g_ref_opt = -1; /* -1 unset, 0 uncompressed, 1 compressed */

static int32_t g_print_gc;
static int32_t g_print_gc_details;
static int32_t g_print_gc_time;
static int32_t g_print_gc_date;
static char *g_gc_log_path;
static FILE *g_gc_log_fp;
static int32_t g_gc_log_ready;
static uint64_t g_proc_start_ns;
static uint64_t g_gc_seq;
static uint64_t g_gc_start_ns;
static size_t g_gc_heap_before;
static size_t g_gc_free_before;

static int32_t g_heap_dump_on_oom;
static char *g_heap_dump_path;
static char *g_on_oom_cmd;
static char *g_error_file;
static int32_t g_crash_on_oom;
static uint32_t g_oom_dump_done;
static uint32_t g_oom_cmd_done;

static char *opt_dup(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *p = (char *)malloc(n + 1);
  if (p != NULL) memcpy(p, s, n + 1);
  return p;
}

static void opt_set_str(char **dst, const char *v) {
  char *p = opt_dup(v ? v : "");
  if (p == NULL) return;
  free(*dst);
  *dst = p;
}

static int32_t truthy(const char *s) {
  if (s == NULL || s[0] == 0) return 0;
  return !(strcmp(s, "0") == 0 || strcmp(s, "false") == 0 ||
           strcmp(s, "FALSE") == 0 || strcmp(s, "off") == 0 ||
           strcmp(s, "no") == 0);
}

static void record_option(const char *opt) {
  if (opt == NULL || opt[0] == 0 || g_vm_opt_count >= JC_MAX_VM_OPTS) return;
  char *copy = opt_dup(opt);
  if (copy != NULL) g_vm_opts[g_vm_opt_count++] = copy;
}

static void parse_xx(const char *opt) {
  const char *p = opt + 4; /* after -XX: */
  if (*p == '+' || *p == '-') {
    int32_t on = *p == '+';
    const char *name = p + 1;
    if (strcmp(name, "PrintGC") == 0) {
      g_print_gc = on;
    } else if (strcmp(name, "PrintGCDetails") == 0) {
      g_print_gc_details = on;
      if (on) g_print_gc = 1;
    } else if (strcmp(name, "PrintGCTimeStamps") == 0) {
      g_print_gc_time = on;
    } else if (strcmp(name, "PrintGCDateStamps") == 0) {
      g_print_gc_date = on;
    } else if (strcmp(name, "HeapDumpOnOutOfMemoryError") == 0) {
      g_heap_dump_on_oom = on;
    } else if (strcmp(name, "CrashOnOutOfMemoryError") == 0) {
      g_crash_on_oom = on;
    } else if (strcmp(name, "UseCompressedOops") == 0 ||
               strcmp(name, "UseCompressedClassPointers") == 0) {
      g_ref_opt = on ? 1 : 0;
    }
    return;
  }
  const char *eq = strchr(p, '=');
  if (eq == NULL) return;
  size_t nlen = (size_t)(eq - p);
  const char *val = eq + 1;
  char name[96];
  if (nlen >= sizeof name) return;
  memcpy(name, p, nlen);
  name[nlen] = 0;
  if (strcmp(name, "MaxHeapSize") == 0) {
    uint64_t v = 0;
    if (jc_parse_memory_size(val, &v)) {
      g_heap_max_opt = v;
      g_has_heap_max = 1;
    }
  } else if (strcmp(name, "InitialHeapSize") == 0 ||
             strcmp(name, "MinHeapSize") == 0) {
    uint64_t v = 0;
    if (jc_parse_memory_size(val, &v)) {
      g_heap_initial_opt = v;
      g_has_heap_initial = 1;
    }
  } else if (strcmp(name, "HeapDumpPath") == 0) {
    opt_set_str(&g_heap_dump_path, val);
  } else if (strcmp(name, "OnOutOfMemoryError") == 0) {
    opt_set_str(&g_on_oom_cmd, val);
  } else if (strcmp(name, "ErrorFile") == 0) {
    opt_set_str(&g_error_file, val);
  } else if (strcmp(name, "LogFile") == 0) {
    opt_set_str(&g_gc_log_path, val);
  } else if (strcmp(name, "ActiveProcessorCount") == 0 ||
             strcmp(name, "ThreadStackSize") == 0 ||
             strcmp(name, "NativeMemoryTracking") == 0) {
    /* Accepted for launch-script compatibility; jc uses platform defaults. */
  }
}

static void parse_xlog(const char *opt) {
  const char *s = opt + 6; /* after -Xlog: */
  const char *colon = strchr(s, ':');
  size_t sel_len = colon ? (size_t)(colon - s) : strlen(s);
  int32_t is_gc = 0;
  for (size_t i = 0; i + 2 <= sel_len; i++) {
    if (strncmp(s + i, "gc", 2) == 0) {
      is_gc = 1;
      break;
    }
  }
  if (is_gc) {
    g_print_gc = 1;
    if (memchr(s, '*', sel_len) != NULL || strstr(s, "+heap") != NULL)
      g_print_gc_details = 1;
  }
  const char *file = strstr(s, "file=");
  if (file != NULL) {
    file += 5;
    size_t n = 0;
    while (file[n] != 0 && file[n] != ':' && file[n] != ',') n++;
    if (n > 0) {
      char *path = (char *)malloc(n + 1);
      if (path != NULL) {
        memcpy(path, file, n);
        path[n] = 0;
        free(g_gc_log_path);
        g_gc_log_path = path;
      }
    }
  }
  if (strstr(s, "time") != NULL || strstr(s, "uptime") != NULL)
    g_print_gc_time = 1;
  if (strstr(s, "utctime") != NULL)
    g_print_gc_date = 1;
}

static void parse_option(const char *opt) {
  if (opt == NULL || opt[0] == 0) return;
  if (strncmp(opt, "-XX:", 4) == 0) {
    record_option(opt);
    parse_xx(opt);
  } else if (strncmp(opt, "-Xlog:", 6) == 0) {
    record_option(opt);
    parse_xlog(opt);
  } else if (strncmp(opt, "-Xmx", 4) == 0) {
    uint64_t v = 0;
    if (jc_parse_memory_size(opt + 4, &v)) {
      record_option(opt);
      g_heap_max_opt = v;
      g_has_heap_max = 1;
    }
  } else if (strncmp(opt, "-Xms", 4) == 0) {
    uint64_t v = 0;
    if (jc_parse_memory_size(opt + 4, &v)) {
      record_option(opt);
      g_heap_initial_opt = v;
      g_has_heap_initial = 1;
    }
  }
}

static int32_t is_vm_option_arg(const char *a) {
  if (a == NULL) return 0;
  return strncmp(a, "-XX:", 4) == 0 || strncmp(a, "-Xlog:", 6) == 0 ||
         strncmp(a, "-Xmx", 4) == 0 || strncmp(a, "-Xms", 4) == 0;
}

static void parse_env_list(const char *env) {
  if (env == NULL) return;
  char tok[2048];
  size_t n = 0;
  int quote = 0;
  for (const char *p = env;; p++) {
    char c = *p;
    if (c == 0 || (quote == 0 && isspace((unsigned char)c))) {
      if (n > 0) {
        tok[n] = 0;
        parse_option(tok);
        n = 0;
      }
      if (c == 0) break;
      continue;
    }
    if (quote == 0 && (c == '\'' || c == '"')) {
      quote = c;
      continue;
    }
    if (quote != 0 && c == quote) {
      quote = 0;
      continue;
    }
    if (c == '\\' && p[1] != 0) c = *++p;
    if (n + 1 < sizeof tok) tok[n++] = c;
  }
}

void jc_vm_add_option(const char *opt) {
  parse_option(opt);
}

void jc_vm_init(int32_t argc, char **argv) {
  if (__atomic_exchange_n(&g_vm_initialized, 1, __ATOMIC_ACQ_REL) != 0)
    return;
  g_proc_start_ns = jc_clock_monotonic_ns();

  parse_env_list(getenv("JC_OPTS"));
  parse_env_list(getenv("JC_VM_OPTIONS"));
  parse_env_list(getenv("JAVA_TOOL_OPTIONS"));
  parse_env_list(getenv("JDK_JAVA_OPTIONS"));

  /* Convenience environment switches mirroring the common -XX forms. */
  if (truthy(getenv("JC_PRINT_GC")) || truthy(getenv("JC_GC_LOG"))) {
    g_print_gc = 1;
    record_option("-XX:+PrintGC");
  }
  if (truthy(getenv("JC_PRINTGCDETAILS")) || truthy(getenv("JC_GC_LOG_DETAILS"))) {
    g_print_gc = 1;
    g_print_gc_details = 1;
    record_option("-XX:+PrintGCDetails");
  }
  if (getenv("JC_GC_LOG_FILE") != NULL)
    opt_set_str(&g_gc_log_path, getenv("JC_GC_LOG_FILE"));
  if (truthy(getenv("JC_HEAP_DUMP_ON_OOM"))) {
    g_heap_dump_on_oom = 1;
    record_option("-XX:+HeapDumpOnOutOfMemoryError");
  }
  if (getenv("JC_HEAP_DUMP_PATH") != NULL)
    opt_set_str(&g_heap_dump_path, getenv("JC_HEAP_DUMP_PATH"));
  if (getenv("JC_ON_OUT_OF_MEMORY") != NULL)
    opt_set_str(&g_on_oom_cmd, getenv("JC_ON_OUT_OF_MEMORY"));
  if (truthy(getenv("JC_CRASH_ON_OOM"))) {
    g_crash_on_oom = 1;
    record_option("-XX:+CrashOnOutOfMemoryError");
  }
  if (getenv("JC_ERROR_FILE") != NULL)
    opt_set_str(&g_error_file, getenv("JC_ERROR_FILE"));

  int32_t i = 1;
  for (; argv != NULL && i < argc; i++) {
    const char *a = argv[i];
    if (a == NULL) break;
    if (strcmp(a, "--") == 0) {
      i++;
      break;
    }
    if (!is_vm_option_arg(a)) break;
    parse_option(a);
  }
  g_vm_arg_start = i;
}

int32_t jc_vm_arg_start(void) { return g_vm_arg_start; }

int32_t jc_vm_option_count(void) { return g_vm_opt_count; }

const char *jc_vm_option_at(int32_t i) {
  if (i < 0 || i >= g_vm_opt_count) return NULL;
  return g_vm_opts[i];
}

int32_t jc_vm_heap_max_bytes(uint64_t *out) {
  if (!g_has_heap_max) return 0;
  if (out) *out = g_heap_max_opt;
  return 1;
}

int32_t jc_vm_heap_initial_bytes(uint64_t *out) {
  if (!g_has_heap_initial) return 0;
  if (out) *out = g_heap_initial_opt;
  return 1;
}

int32_t jc_vm_ref_strategy_override(void) { return g_ref_opt; }

int32_t jc_vm_print_gc(void) { return g_print_gc; }
int32_t jc_vm_print_gc_details(void) { return g_print_gc_details; }
int32_t jc_vm_heap_dump_on_oom(void) { return g_heap_dump_on_oom; }
int32_t jc_vm_crash_on_oom(void) { return g_crash_on_oom; }
const char *jc_vm_error_file(void) { return g_error_file; }
const char *jc_vm_heap_dump_path(void) { return g_heap_dump_path; }

int32_t jc_vm_diag_option(const char *name, char *val, size_t cap) {
  if (name == NULL || val == NULL || cap == 0) return 0;
  const char *v = NULL;
  char bbuf[32];
  if (strcmp(name, "PrintGC") == 0) {
    v = g_print_gc ? "true" : "false";
  } else if (strcmp(name, "PrintGCDetails") == 0) {
    v = g_print_gc_details ? "true" : "false";
  } else if (strcmp(name, "PrintGCTimeStamps") == 0) {
    v = g_print_gc_time ? "true" : "false";
  } else if (strcmp(name, "PrintGCDateStamps") == 0) {
    v = g_print_gc_date ? "true" : "false";
  } else if (strcmp(name, "HeapDumpOnOutOfMemoryError") == 0) {
    v = g_heap_dump_on_oom ? "true" : "false";
  } else if (strcmp(name, "CrashOnOutOfMemoryError") == 0) {
    v = g_crash_on_oom ? "true" : "false";
  } else if (strcmp(name, "HeapDumpPath") == 0) {
    v = g_heap_dump_path ? g_heap_dump_path : "";
  } else if (strcmp(name, "ErrorFile") == 0) {
    v = g_error_file ? g_error_file : "hs_err_pid%p.log";
  } else if (strcmp(name, "OnOutOfMemoryError") == 0) {
    v = g_on_oom_cmd ? g_on_oom_cmd : "";
  } else if (strcmp(name, "MaxHeapSize") == 0) {
    snprintf(bbuf, sizeof bbuf, "%lld", (long long)jc_heap_max_bytes());
    v = bbuf;
  } else if (strcmp(name, "InitialHeapSize") == 0 ||
             strcmp(name, "MinHeapSize") == 0) {
    snprintf(bbuf, sizeof bbuf, "%lld", (long long)jc_heap_initial_bytes());
    v = bbuf;
  } else if (strcmp(name, "UseCompressedOops") == 0 ||
             strcmp(name, "UseCompressedClassPointers") == 0) {
    v = jc_ref_is_compressed() ? "true" : "false";
  } else {
    return 0;
  }
  snprintf(val, cap, "%s", v ? v : "");
  return 1;
}

char *jc_vm_flags_string(void) {
  char buf[1024];
  int n = snprintf(buf, sizeof buf,
      " -XX:+UseBoehmGC -XX:%sUseCompressedOops -XX:%sPrintGC"
      " -XX:%sPrintGCDetails -XX:MaxHeapSize=%lld -XX:InitialHeapSize=%lld",
      jc_ref_is_compressed() ? "+" : "-",
      g_print_gc ? "+" : "-",
      g_print_gc_details ? "+" : "-",
      (long long)jc_heap_max_bytes(),
      (long long)jc_heap_initial_bytes());
  if (g_heap_dump_on_oom && n > 0 && (size_t)n + 40 < sizeof buf)
    n += snprintf(buf + n, sizeof buf - (size_t)n, " -XX:+HeapDumpOnOutOfMemoryError");
  if (g_crash_on_oom && n > 0 && (size_t)n + 36 < sizeof buf)
    n += snprintf(buf + n, sizeof buf - (size_t)n, " -XX:+CrashOnOutOfMemoryError");
  if (g_gc_log_path != NULL && n > 0 && (size_t)n + strlen(g_gc_log_path) + 16 < sizeof buf)
    n += snprintf(buf + n, sizeof buf - (size_t)n, " -XX:LogFile=%s", g_gc_log_path);
  if (n > 0) buf[n++] = '\n';
  buf[n < (int)sizeof buf ? n : (int)sizeof buf - 1] = 0;
  return opt_dup(buf);
}

/* -------------------------------------------------------------- GC logs */

#if !defined(JC_NO_GC) && defined(GC_VERSION_MAJOR) && \
    (GC_VERSION_MAJOR > 8 || (GC_VERSION_MAJOR == 8 && GC_VERSION_MINOR >= 2))
#define JC_HAVE_GC_EVENTS 1
#endif

static void gc_log_write(const char *line) {
  if (g_gc_log_fp != NULL) {
    fputs(line, g_gc_log_fp);
    fflush(g_gc_log_fp);
  }
  fputs(line, stderr);
  fflush(stderr);
}

#ifdef JC_HAVE_GC_EVENTS
static void GC_CALLBACK gc_log_cb(GC_EventType ev) {
  if (ev == GC_EVENT_START) {
    g_gc_seq++;
    g_gc_start_ns = jc_clock_monotonic_ns();
    g_gc_heap_before = GC_get_heap_size();
    g_gc_free_before = GC_get_free_bytes();
    if (g_print_gc_details) {
      char line[256];
      int n = 0;
      if (g_print_gc_time) {
        double t = (double)(g_gc_start_ns - g_proc_start_ns) / 1e9;
        n += snprintf(line + n, sizeof line - (size_t)n, "[%.3fs]", t);
      }
      if (g_print_gc_date) {
        n += snprintf(line + n, sizeof line - (size_t)n, "[gc-date]");
      }
      n += snprintf(line + n, sizeof line - (size_t)n,
                    "[info][gc] GC(%llu) Pause Full (Boehm) start\n",
                    (unsigned long long)g_gc_seq);
      gc_log_write(line);
    }
  } else if (ev == GC_EVENT_END) {
    uint64_t now = jc_clock_monotonic_ns();
    size_t heap_after = GC_get_heap_size();
    size_t free_after = GC_get_free_bytes();
    size_t used_before = g_gc_heap_before >= g_gc_free_before
                             ? g_gc_heap_before - g_gc_free_before : 0;
    size_t used_after = heap_after >= free_after
                            ? heap_after - free_after : 0;
    double ms = (double)(now - g_gc_start_ns) / 1e6;
    char line[512];
    int n = 0;
    if (g_print_gc_time) {
      double t = (double)(now - g_proc_start_ns) / 1e9;
      n += snprintf(line + n, sizeof line - (size_t)n, "[%.3fs]", t);
    }
    if (g_print_gc_date) {
      n += snprintf(line + n, sizeof line - (size_t)n, "[gc-date]");
    }
    n += snprintf(line + n, sizeof line - (size_t)n,
                  "[info][gc] GC(%llu) Pause Full (Boehm) %zuK->%zuK(%zuK) %.3fms\n",
                  (unsigned long long)g_gc_seq, used_before / 1024,
                  used_after / 1024, heap_after / 1024, ms);
    gc_log_write(line);
  }
}
#endif

void jc_gc_log_init(void) {
  if (g_gc_log_ready) return;
  g_gc_log_ready = 1;
  if (!g_print_gc) return;
  if (g_gc_log_path != NULL && g_gc_log_path[0] != 0) {
    g_gc_log_fp = jc_sys_fopen(g_gc_log_path, "w");
    if (g_gc_log_fp == NULL) {
      fprintf(stderr, "jc: cannot open GC log %s\n", g_gc_log_path);
      fflush(stderr);
    }
  }
#ifdef JC_HAVE_GC_EVENTS
  GC_set_on_collection_event(gc_log_cb);
#endif
}

/* ------------------------------------------------------- OOM diagnostics */

static int32_t path_is_dir(const char *p) {
  if (p == NULL || p[0] == 0) return 0;
  size_t n = strlen(p);
  if (p[n - 1] == '/' || p[n - 1] == '\\') return 1;
#ifdef _WIN32
  struct _stat st;
  return _stat(p, &st) == 0 && (st.st_mode & _S_IFDIR) != 0;
#else
  struct stat st;
  return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static void expand_pid(const char *tmpl, char *out, size_t cap) {
  long pid = 0;
#ifdef _WIN32
  pid = (long)_getpid();
#else
  pid = (long)getpid();
#endif
  size_t n = 0;
  for (const char *p = tmpl ? tmpl : ""; *p != 0 && n + 1 < cap; p++) {
    if (p[0] == '%' && p[1] == 'p') {
      char b[32];
      snprintf(b, sizeof b, "%ld", pid);
      for (const char *q = b; *q && n + 1 < cap; q++) out[n++] = *q;
      p++;
      continue;
    }
    out[n++] = *p;
  }
  out[n] = 0;
}

void jc_vm_on_oom(const char *msg) {
  if (!g_heap_dump_on_oom && !g_crash_on_oom &&
      !(g_on_oom_cmd != NULL && g_on_oom_cmd[0] != 0))
    return;
  fflush(stdout);
  fflush(stderr);
  fprintf(stderr, "java.lang.OutOfMemoryError: %s\n",
          msg && msg[0] ? msg : "Java heap space");
  fflush(stderr);
  if (g_heap_dump_on_oom &&
      __atomic_exchange_n(&g_oom_dump_done, 1, __ATOMIC_ACQ_REL) == 0) {
    char path[1024];
    long pid = 0;
#ifdef _WIN32
    pid = (long)_getpid();
#else
    pid = (long)getpid();
#endif
    if (g_heap_dump_path != NULL && g_heap_dump_path[0] != 0) {
      if (path_is_dir(g_heap_dump_path))
        snprintf(path, sizeof path, "%s%cjava_pid%ld.hprof", g_heap_dump_path,
                 g_heap_dump_path[strlen(g_heap_dump_path) - 1] == '\\' ? '\\' : '/', pid);
      else
        expand_pid(g_heap_dump_path, path, sizeof path);
    } else {
      snprintf(path, sizeof path, "java_pid%ld.hprof", pid);
    }
    fflush(stdout);
    fflush(stderr);
    fprintf(stderr, "Dumping heap to %s ...\n", path);
    fflush(stderr);
    int64_t bytes = 0;
    char err[256];
    err[0] = 0;
    if (jc_diag_heap_dump(path, 0, &bytes, err, sizeof err)) {
      fprintf(stderr, "Heap dump file created [%lld bytes]\n", (long long)bytes);
    } else {
      fprintf(stderr, "Unable to create heap dump: %s\n", err[0] ? err : "failed");
    }
    fflush(stderr);
  }
  if (g_on_oom_cmd != NULL && g_on_oom_cmd[0] != 0 &&
      __atomic_exchange_n(&g_oom_cmd_done, 1, __ATOMIC_ACQ_REL) == 0) {
    char cmd[2048];
    expand_pid(g_on_oom_cmd, cmd, sizeof cmd);
    fflush(stdout);
    fflush(stderr);
    int rc = system(cmd);
    (void)rc;
  }
  if (g_crash_on_oom) {
    fflush(stdout);
    fflush(stderr);
    abort();
  }
}

int32_t jc_vm_crash_on_oom_requested(void) { return g_crash_on_oom; }
