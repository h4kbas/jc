/* Attach API, local attach listener and diagnostic tool client/server.
 * Wire protocol: u32 count, then count x (u32 len + bytes) for requests;
 * responses are u32 status followed by u32 len + bytes. */
#include "jc.h"
#include "jc_jni.h"
#include "jc_sys.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if !defined(_WIN32)
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>
#define JC_HAVE_ATTACH 1
#endif


static char *at_dup(const char *s) {
  if (s == NULL) s = "";
  size_t n = strlen(s);
  char *p = (char *)malloc(n + 1);
  if (p != NULL) memcpy(p, s, n + 1);
  return p;
}
static char *at_utf8(int64_t so) {
  if (so == 0) return at_dup("");
  jc_string *s = (jc_string *)(intptr_t)so;
  char *out = (char *)malloc((size_t)s->length * 3 + 1);
  if (out == NULL) return NULL;
  size_t n = 0;
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}
static int64_t at_str(const char *s) {
  if (s == NULL) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}
static void at_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}
static void at_throw_agentinit(const char *msg, int32_t ret) {
  jc_class *k = jc_class_for_name("com/sun/tools/attach/AgentInitializationException");
  if (k == NULL) { at_throw("java/lang/RuntimeException", msg); return; }
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_throwable_init((int64_t)(intptr_t)o, msg ? at_str(msg) : 0);
  *(int32_t *)((char *)o + 40) = ret;
  jc_throw((int64_t)(intptr_t)o);
}
static int64_t at_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}
static int64_t at_list_new(void) {
  int64_t o = at_obj("java/util/ArrayList");
  if (o) jc_list_init(o);
  return o;
}
static void at_list_add(int64_t l, int64_t v) { if (l) jc_list_add(l, v); }

static int64_t at_exc_string(int64_t exc) {
  if (exc == 0) return at_str("agent failed");
  jc_throwable *t = (jc_throwable *)(intptr_t)exc;
  if (t->message != NULL) return (int64_t)(intptr_t)t->message;
  const char *cn = t->klass && t->klass->name ? t->klass->name : "java.lang.Throwable";
  char buf[512];
  size_t n = 0;
  for (const char *p = cn; *p && n + 1 < sizeof buf; p++)
    buf[n++] = *p == '/' ? '.' : *p;
  buf[n] = 0;
  return at_str(buf);
}
static char *at_exc_cstr(int64_t exc) {
  return at_utf8(at_exc_string(exc));
}

/* --------------------------------------------------------- attach paths */
static void attach_dir(char *out, size_t cap) {
#ifdef _WIN32
  const char *tmp = getenv("TEMP");
  if (tmp == NULL || tmp[0] == 0) tmp = ".";
  snprintf(out, cap, "%s\\jc-attach", tmp);
#else
  const char *env = getenv("JC_ATTACH_DIR");
  if (env != NULL && env[0] != 0) {
    snprintf(out, cap, "%s", env);
    return;
  }
  const char *tmp = getenv("TMPDIR");
  if (tmp == NULL || tmp[0] == 0) tmp = "/tmp";
  snprintf(out, cap, "%s/jc-attach-%lu", tmp, (unsigned long)getuid());
#endif
}
static void attach_sock_path(char *out, size_t cap, const char *id) {
  char dir[900];
  attach_dir(dir, sizeof dir);
#ifdef _WIN32
  snprintf(out, cap, "%s\\%s.sock", dir, id);
#else
  snprintf(out, cap, "%s/%s.sock", dir, id);
#endif
}

#ifndef _WIN32
static void ensure_attach_dir(const char *dir) {
  if (mkdir(dir, 0700) != 0 && errno != EEXIST) return;
  chmod(dir, 0700);
}
#endif

/* -------------------------------------------------------------- protocol */
static int at_read_all(int fd, void *buf, size_t n) {
#ifdef _WIN32
  return -1;
#else
  char *p = (char *)buf;
  while (n > 0) {
    ssize_t r = read(fd, p, n);
    if (r < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (r == 0) return -1;
    p += r;
    n -= (size_t)r;
  }
  return 0;
#endif
}
static int at_write_all(int fd, const void *buf, size_t n) {
#ifdef _WIN32
  return -1;
#else
  const char *p = (const char *)buf;
  while (n > 0) {
    ssize_t w = write(fd, p, n);
    if (w < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    p += w;
    n -= (size_t)w;
  }
  return 0;
#endif
}
static void put_u32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static uint32_t get_u32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static int at_send_u32(int fd, uint32_t v) {
  uint8_t b[4]; put_u32(b, v); return at_write_all(fd, b, 4);
}
static int at_recv_u32(int fd, uint32_t *out) {
  uint8_t b[4];
  if (at_read_all(fd, b, 4) != 0) return -1;
  *out = get_u32(b);
  return 0;
}
static int at_send_parts(int fd, int count, const char **parts, const uint32_t *lens) {
  if (at_send_u32(fd, (uint32_t)count) != 0) return -1;
  for (int i = 0; i < count; i++) {
    uint32_t n = lens ? lens[i] : (uint32_t)strlen(parts[i] ? parts[i] : "");
    if (at_send_u32(fd, n) != 0) return -1;
    if (n > 0 && at_write_all(fd, parts[i], n) != 0) return -1;
  }
  return 0;
}
static int at_send_cmd(int fd, int count, const char **parts) {
  return at_send_parts(fd, count, parts, NULL);
}
static void at_free_parts(char **parts, int count) {
  if (parts == NULL) return;
  for (int i = 0; i < count; i++) free(parts[i]);
  free(parts);
}
static int at_recv_parts(int fd, char ***out, int *count_out, uint32_t **lens_out) {
  *out = NULL; *count_out = 0; if (lens_out) *lens_out = NULL;
  uint32_t count = 0;
  if (at_recv_u32(fd, &count) != 0 || count > 1024) return -1;
  char **parts = (char **)calloc(count ? count : 1, sizeof(char *));
  uint32_t *lens = lens_out ? (uint32_t *)calloc(count ? count : 1, sizeof(uint32_t)) : NULL;
  if (parts == NULL || (lens_out && lens == NULL)) { free(parts); free(lens); return -1; }
  for (uint32_t i = 0; i < count; i++) {
    uint32_t n = 0;
    if (at_recv_u32(fd, &n) != 0 || n > (1u << 26)) {
      at_free_parts(parts, (int)i); free(lens); return -1;
    }
    parts[i] = (char *)malloc((size_t)n + 1);
    if (parts[i] == NULL) { at_free_parts(parts, (int)i); free(lens); return -1; }
    if (n > 0 && at_read_all(fd, parts[i], n) != 0) {
      at_free_parts(parts, (int)i + 1); free(lens); return -1;
    }
    parts[i][n] = 0;
    if (lens) lens[i] = n;
  }
  *out = parts; *count_out = (int)count;
  if (lens_out) *lens_out = lens;
  return 0;
}
static int at_send_resp(int fd, uint32_t status, const char *payload, uint32_t len) {
  if (at_send_u32(fd, status) != 0) return -1;
  if (at_send_u32(fd, len) != 0) return -1;
  if (len > 0 && at_write_all(fd, payload, len) != 0) return -1;
  return 0;
}
static int at_recv_resp(int fd, uint32_t *status, char **payload, uint32_t *len_out) {
  *payload = NULL; *len_out = 0;
  uint32_t st = 0, n = 0;
  if (at_recv_u32(fd, &st) != 0 || at_recv_u32(fd, &n) != 0 || n > (1u << 27)) return -1;
  char *p = (char *)malloc((size_t)n + 1);
  if (p == NULL) return -1;
  if (n > 0 && at_read_all(fd, p, n) != 0) { free(p); return -1; }
  p[n] = 0;
  *status = st; *payload = p; *len_out = n;
  return 0;
}

/* ---------------------------------------------------------- agent loading */
static int ascii_ieq(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
    if (x != y) return 0;
  }
  return 1;
}

static int read_agent_class(const char *jar, char *out, size_t cap, char **err) {
  *err = NULL;
  int64_t path = at_str(jar);
  int64_t entry = at_str("META-INF/MANIFEST.MF");
  int64_t bytes = jc_try_call2((void *)jc_zip_read_entry_bytes, path, entry);
  if (bytes == 0) {
    *err = at_dup("Failed to find Agent-Class manifest attribute in jar");
    return 1;
  }
  jc_array *a = (jc_array *)(intptr_t)bytes;
  const char *data = a->data;
  int32_t len = a->length;
  int32_t pos = 0;
  out[0] = 0;
  while (pos < len) {
    int32_t start = pos;
    while (pos < len && data[pos] != '\n' && data[pos] != '\r') pos++;
    int32_t end = pos;
    while (pos < len && (data[pos] == '\n' || data[pos] == '\r')) pos++;
    if (end <= start) continue;
    int colon = -1;
    for (int32_t i = start; i < end; i++) if (data[i] == ':') { colon = i; break; }
    if (colon < 0) continue;
    int32_t klen = colon - start;
    while (klen > 0 && (data[start + klen - 1] == ' ' || data[start + klen - 1] == '\t')) klen--;
    if (klen == 11 && ascii_ieq(data + start, "Agent-Class", 11)) {
      int32_t v = colon + 1;
      while (v < end && (data[v] == ' ' || data[v] == '\t')) v++;
      while (end > v && (data[end - 1] == ' ' || data[end - 1] == '\t')) end--;
      size_t n = (size_t)(end - v);
      if (n >= cap) n = cap - 1;
      memcpy(out, data + v, n);
      out[n] = 0;
      /* Handle simple manifest line continuation. */
      while (pos < len && (data[pos] == ' ' || data[pos] == '\t')) {
        int32_t cs = pos;
        while (pos < len && data[pos] != '\n' && data[pos] != '\r') pos++;
        int32_t ce = pos;
        while (pos < len && (data[pos] == '\n' || data[pos] == '\r')) pos++;
        size_t cur = strlen(out);
        size_t more = (size_t)(ce - cs);
        if (cur + more >= cap) more = cap - 1 - cur;
        memcpy(out + cur, data + cs, more);
        out[cur + more] = 0;
      }
      return 0;
    }
  }
  *err = at_dup("Failed to find Agent-Class manifest attribute in jar");
  return 1;
}

static int invoke_java_agent(const char *jar, const char *opts, char **err) {
  *err = NULL;
  if (jar == NULL || jar[0] == 0) {
    *err = at_dup("Agent JAR not found or not readable");
    return 1;
  }
  FILE *probe = fopen(jar, "rb");
  if (probe == NULL) {
    *err = at_dup("Agent JAR not found or not readable");
    return 1;
  }
  fclose(probe);
  char cls[512];
  if (read_agent_class(jar, cls, sizeof cls, err) != 0) return 1;
  if (cls[0] == 0) {
    *err = at_dup("Failed to find Agent-Class manifest attribute in jar");
    return 1;
  }
  /* Convert dotted class name to internal slashes. */
  for (char *p = cls; *p; p++) if (*p == '.') *p = '/';
  char absjar[4096];
  const char *usejar = jar;
#ifndef _WIN32
  if (realpath(jar, absjar) != NULL) usejar = absjar;
#endif
  int64_t loader = jc_classloader_system_loader();
  if (loader == 0) {
    *err = at_dup("No system class loader");
    return 1;
  }
  jc_classloader_append_raw_path(loader, usejar);
  int64_t clsObj = jc_try_call2((void *)jc_classloader_v_loadClass, loader, at_str(cls));
  if (clsObj == 0) {
    char msg[700];
    snprintf(msg, sizeof msg, "Failed to load agent class %s", cls);
    for (char *p = msg; *p; p++) if (*p == '/') *p = '.';
    *err = at_dup(msg);
    return 1;
  }
  jc_class *k = (jc_class *)(intptr_t)clsObj;
  int64_t init_exc = 0;
  if (jc_jni_ensure_class_caught(k, &init_exc) != 0) {
    *err = at_exc_cstr(init_exc);
    return 2;
  }
  jc_reflect_method_info mi;
  memset(&mi, 0, sizeof mi);
  int has_inst = 0;
  if (jc_reflect_lookup_method(k, "agentmain",
                               "(Ljava/lang/String;Ljava/lang/instrument/Instrumentation;)V",
                               1, 0, &mi) && mi.fn != NULL) {
    has_inst = 1;
  } else if (jc_reflect_lookup_method(k, "agentmain", "(Ljava/lang/String;)V",
                                      1, 0, &mi) && mi.fn != NULL) {
    has_inst = 0;
  } else {
    *err = at_dup("Agent class does not implement agentmain");
    return 1;
  }
  int64_t optsStr = (opts != NULL && opts[0] != 0) ? at_str(opts) : 0;
  int64_t instObj = has_inst ? jc_instrument_create() : 0;
  int64_t argv[2] = { optsStr, instObj };
  int64_t raw = 0, exc = 0;
  int rc = jc_java_call_caught(mi.fn, has_inst ? 2 : 1, argv, 0, &raw, &exc);
  if (rc == 1 && exc != 0) {
    *err = at_exc_cstr(exc);
    return 2;
  }
  if (rc != 0) {
    *err = at_dup("Agent initialization failed");
    return 2;
  }
  return 0;
}

static int invoke_native_agent(const char *name, int is_path, const char *opts, char **err) {
  *err = NULL;
  if (name == NULL || name[0] == 0) {
    *err = at_dup("Agent library name is empty");
    return 1;
  }
  void *handle = is_path ? jc_dl_open(name) : jc_dl_open_search(name);
  if (handle == NULL && is_path) handle = jc_dl_open_search(name);
  if (handle == NULL) {
    char msg[700];
    const char *de = jc_dl_error();
    snprintf(msg, sizeof msg, "Unable to load agent library %s: %s", name,
             de != NULL && de[0] ? de : "not found");
    *err = at_dup(msg);
    return 1;
  }
  typedef jint (JNICALL *AttachFn)(JavaVM *, char *, void *);
  AttachFn fn = (AttachFn)jc_dl_symbol(handle, "Agent_OnAttach");
  if (fn == NULL) fn = (AttachFn)jc_dl_symbol(handle, "Agent_OnAttach@12");
  if (fn == NULL) {
    *err = at_dup("Agent library does not define Agent_OnAttach");
    return 1;
  }
  JavaVM *vm = NULL;
  jsize nvm = 0;
  JNI_GetCreatedJavaVMs(&vm, 1, &nvm);
  jint rc = fn(vm, opts ? at_dup(opts) : NULL, NULL);
  if (rc != 0) {
    char msg[256];
    snprintf(msg, sizeof msg, "Agent initialization failed with code %d", (int)rc);
    *err = at_dup(msg);
    return 2;
  }
  return 0;
}

/* ------------------------------------------------------------- server */
#ifndef _WIN32
static int g_attach_fd = -1;
static char g_attach_sock[1024];
static char *g_attach_display;
static char *g_attach_argv_copy;
static int g_attach_argc;

static char *encode_properties(uint32_t *out_len) {
  size_t cap = 1024;
  uint8_t *buf = (uint8_t *)malloc(cap);
  if (buf == NULL) { *out_len = 0; return NULL; }
  size_t pos = 4;
  uint32_t count = 0;
  for (int32_t i = 0;; i++) {
    int64_t kso = 0, vso = 0;
    if (!jc_system_property_snapshot(i, &kso, &vso)) break;
    char *k = at_utf8(kso);
    char *v = at_utf8(vso);
    uint32_t kl = k ? (uint32_t)strlen(k) : 0;
    uint32_t vl = v ? (uint32_t)strlen(v) : 0;
    if (pos + 8 + kl + vl > cap) {
      cap = (size_t)(pos + 8 + kl + vl) * 2;
      uint8_t *nb = (uint8_t *)realloc(buf, cap);
      if (nb == NULL) { free(k); free(v); free(buf); *out_len = 0; return NULL; }
      buf = nb;
    }
    put_u32(buf + pos, kl); pos += 4;
    if (kl) memcpy(buf + pos, k, kl); pos += kl;
    put_u32(buf + pos, vl); pos += 4;
    if (vl) memcpy(buf + pos, v, vl); pos += vl;
    free(k); free(v);
    count++;
  }
  put_u32(buf, count);
  *out_len = (uint32_t)pos;
  return (char *)buf;
}

static void attach_handle_conn(int fd) {
  for (;;) {
    char **parts = NULL;
    int nparts = 0;
    if (at_recv_parts(fd, &parts, &nparts, NULL) != 0) break;
    if (nparts == 0) { at_free_parts(parts, nparts); break; }
    const char *cmd = parts[0];
    uint32_t st = 0;
    char *payload = NULL;
    uint32_t plen = 0;
    int binary_payload = 0;
    if (strcmp(cmd, "display") == 0) {
      payload = at_dup(g_attach_display ? g_attach_display : "");
    } else if (strcmp(cmd, "properties") == 0 || strcmp(cmd, "agentProperties") == 0) {
      payload = encode_properties(&plen);
      binary_payload = 1;
      if (payload == NULL) st = 1;
    } else if (strcmp(cmd, "loadAgent") == 0) {
      char *err = NULL;
      int rc = invoke_java_agent(nparts > 1 ? parts[1] : NULL, nparts > 2 ? parts[2] : NULL, &err);
      st = (uint32_t)rc;
      payload = err ? err : at_dup("");
    } else if (strcmp(cmd, "loadAgentLibrary") == 0 || strcmp(cmd, "loadAgentPath") == 0) {
      char *err = NULL;
      int is_path = strcmp(cmd, "loadAgentPath") == 0;
      int rc = invoke_native_agent(nparts > 1 ? parts[1] : NULL, is_path,
                                   nparts > 2 ? parts[2] : NULL, &err);
      st = (uint32_t)rc;
      payload = err ? err : at_dup("");
    } else if (strcmp(cmd, "startLocalManagementAgent") == 0) {
      payload = at_dup("service:jmx:rmi:///jndi/rmi://127.0.0.1:0/jmxrmi");
    } else if (strcmp(cmd, "startManagementAgent") == 0) {
      payload = at_dup("");
    } else if (strcmp(cmd, "diag") == 0 || strcmp(cmd, "cmdline") == 0) {
      const char *dcmd = nparts > 1 ? parts[1] : "";
      int32_t dst = 0;
      if (strcmp(cmd, "cmdline") == 0 || strcmp(dcmd, "VM.command_line") == 0) {
        size_t n = strlen(g_attach_display ? g_attach_display : "") + 32;
        payload = (char *)malloc(n);
        if (payload) snprintf(payload, n, "CommandLine=%s\n", g_attach_display ? g_attach_display : "");
      } else {
        payload = jc_diag_command(dcmd, nparts > 2 ? parts[2] : "", &dst);
        st = (uint32_t)dst;
      }
    } else if (strcmp(cmd, "stats") == 0) {
      payload = jc_diag_vm_stats();
    } else {
      st = 1;
      payload = at_dup("Unknown attach command");
    }
    if (payload == NULL) { st = 1; payload = at_dup("Out of memory"); binary_payload = 0; }
    if (!binary_payload) plen = (uint32_t)strlen(payload);
    int wrc = at_send_resp(fd, st, payload, plen);
    free(payload);
    at_free_parts(parts, nparts);
    if (wrc != 0) break;
  }
  close(fd);
}

static void *attach_listener_main(void *arg) {
  (void)arg;
  jc_frames_register_current();
  jc_thread_register_worker("Attach Listener");
  for (;;) {
    int fd = accept(g_attach_fd, NULL, NULL);
    if (fd < 0) {
      if (errno == EINTR) continue;
      break;
    }
    attach_handle_conn(fd);
  }
  return NULL;
}
#endif

void jc_attach_init(int32_t argc, char **argv, const char *main_name) {
#ifndef _WIN32
  if (g_attach_fd >= 0) return;
  char display[1024];
  const char *mn = main_name && main_name[0] ? main_name : "Main";
  size_t dn = 0;
  for (const char *p = mn; *p && dn + 1 < sizeof display; p++)
    display[dn++] = *p == '/' ? '.' : *p;
  for (int32_t i = 1; argv != NULL && i < argc && dn + 2 < sizeof display; i++) {
    if (argv[i] == NULL || argv[i][0] == '-') continue;
    display[dn++] = ' ';
    for (const char *p = argv[i]; *p && dn + 1 < sizeof display; p++)
      display[dn++] = *p;
  }
  display[dn] = 0;
  free(g_attach_display);
  g_attach_display = at_dup(display);
  free(g_attach_argv_copy);
  g_attach_argv_copy = NULL;
  g_attach_argc = argc;
  char dir[900];
  attach_dir(dir, sizeof dir);
  ensure_attach_dir(dir);
  char id[64];
  snprintf(id, sizeof id, "%ld", (long)getpid());
  attach_sock_path(g_attach_sock, sizeof g_attach_sock, id);
  unlink(g_attach_sock);
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return;
  struct sockaddr_un sa;
  memset(&sa, 0, sizeof sa);
  sa.sun_family = AF_UNIX;
  if (strlen(g_attach_sock) >= sizeof sa.sun_path) { close(fd); g_attach_sock[0] = 0; return; }
  strcpy(sa.sun_path, g_attach_sock);
  if (bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(fd, 16) != 0) {
    close(fd); unlink(g_attach_sock); g_attach_sock[0] = 0; return;
  }
  chmod(g_attach_sock, 0600);
  g_attach_fd = fd;
  pthread_t th;
  int rc;
#ifndef JC_NO_GC
  rc = GC_pthread_create(&th, NULL, attach_listener_main, NULL);
#else
  rc = pthread_create(&th, NULL, attach_listener_main, NULL);
#endif
  if (rc == 0) {
    pthread_detach(th);
  } else {
    close(fd); unlink(g_attach_sock); g_attach_fd = -1; g_attach_sock[0] = 0;
  }
  (void)main_name;
#else
  (void)argc; (void)argv; (void)main_name;
#endif
}

void jc_attach_cleanup(void) {
#ifndef _WIN32
  if (g_attach_sock[0] != 0) {
    unlink(g_attach_sock);
    g_attach_sock[0] = 0;
  }
  if (g_attach_fd >= 0) {
    close(g_attach_fd);
    g_attach_fd = -1;
  }
#endif
}

/* --------------------------------------------------------- Java API client */
typedef struct AttachState {
  int fd;
  char *id;
} AttachState;

static int64_t g_attach_provider_obj;

static int64_t attach_provider_obj(void) {
  if (g_attach_provider_obj != 0) return g_attach_provider_obj;
  g_attach_provider_obj = at_obj("com/sun/tools/attach/spi/AttachProvider");
  if (g_attach_provider_obj == 0)
    g_attach_provider_obj = at_obj("java/lang/Object");
  return g_attach_provider_obj;
}

#ifndef _WIN32
static int attach_connect_id(const char *id, char **display, char **err) {
  *display = NULL; *err = NULL;
  if (id == NULL || id[0] == 0 || strchr(id, '/') != NULL) {
    *err = at_dup("No such process");
    return -1;
  }
  char path[1024];
  attach_sock_path(path, sizeof path, id);
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) {
    *err = at_dup("Unable to open socket file");
    return -1;
  }
  struct sockaddr_un sa;
  memset(&sa, 0, sizeof sa);
  sa.sun_family = AF_UNIX;
  if (strlen(path) >= sizeof sa.sun_path) {
    close(fd); *err = at_dup("Attach socket path too long"); return -1;
  }
  strcpy(sa.sun_path, path);
  if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "No such process or attach not supported: %s", id);
    close(fd);
    *err = at_dup(msg);
    return -1;
  }
  const char *parts[1] = { "display" };
  if (at_send_cmd(fd, 1, parts) != 0) {
    close(fd); *err = at_dup("Attach handshake failed"); return -1;
  }
  uint32_t st = 0, len = 0;
  char *resp = NULL;
  if (at_recv_resp(fd, &st, &resp, &len) != 0 || st != 0) {
    free(resp); close(fd); *err = at_dup("Attach handshake failed"); return -1;
  }
  *display = resp;
  return fd;
}
#endif

int64_t jc_attach_provider(void) { return attach_provider_obj(); }

int64_t jc_attach_providers(void) {
  int64_t l = at_list_new();
  at_list_add(l, attach_provider_obj());
  return l;
}

int64_t jc_attach_list(void) {
  int64_t l = at_list_new();
#ifndef _WIN32
  char dir[900];
  attach_dir(dir, sizeof dir);
  DIR *d = opendir(dir);
  if (d == NULL) return l;
  typedef struct { char *id; char *display; long pid; } VmEntry;
  VmEntry *entries = NULL;
  int n = 0, cap = 0;
  struct dirent *de;
  while ((de = readdir(d)) != NULL) {
    size_t nl = strlen(de->d_name);
    if (nl < 6 || strcmp(de->d_name + nl - 5, ".sock") != 0) continue;
    char id[256];
    if (nl - 5 >= sizeof id) continue;
    memcpy(id, de->d_name, nl - 5);
    id[nl - 5] = 0;
    char *display = NULL, *err = NULL;
    int fd = attach_connect_id(id, &display, &err);
    if (fd < 0) { free(err); continue; }
    close(fd);
    if (n == cap) {
      int ncap = cap ? cap * 2 : 8;
      VmEntry *grown = (VmEntry *)realloc(entries, (size_t)ncap * sizeof *grown);
      if (grown == NULL) { free(display); break; }
      entries = grown; cap = ncap;
    }
    entries[n].id = at_dup(id);
    entries[n].display = display ? display : at_dup(id);
    entries[n].pid = strtol(id, NULL, 10);
    n++;
  }
  closedir(d);
  for (int i = 0; i < n; i++) {
    for (int j = i + 1; j < n; j++) {
      if (entries[j].pid < entries[i].pid) {
        VmEntry tmp = entries[i]; entries[i] = entries[j]; entries[j] = tmp;
      }
    }
    int64_t desc = at_obj("com/sun/tools/attach/VirtualMachineDescriptor");
    if (desc != 0) {
      *(int64_t *)((char *)(intptr_t)desc + 8) = attach_provider_obj();
      *(int64_t *)((char *)(intptr_t)desc + 16) = at_str(entries[i].id);
      *(int64_t *)((char *)(intptr_t)desc + 24) = at_str(entries[i].display);
      at_list_add(l, desc);
    }
    free(entries[i].id);
    free(entries[i].display);
  }
  free(entries);
#endif
  return l;
}

int64_t jc_attach_attach(int64_t idObj) {
  char *id = at_utf8(idObj);
  if (id == NULL) at_throw("java/lang/OutOfMemoryError", "out of memory");
#ifndef _WIN32
  char *display = NULL, *err = NULL;
  int fd = attach_connect_id(id, &display, &err);
  if (fd < 0) {
    char msg[512];
    snprintf(msg, sizeof msg, "%s", err ? err : "No such process");
    free(err); free(id);
    at_throw("com/sun/tools/attach/AttachNotSupportedException", msg);
    return 0;
  }
  AttachState *st = (AttachState *)malloc(sizeof *st);
  if (st == NULL) { close(fd); free(display); free(id); at_throw("java/lang/OutOfMemoryError", "out of memory"); return 0; }
  st->fd = fd;
  st->id = at_dup(id);
  int64_t vm = at_obj("com/sun/tools/attach/VirtualMachine");
  if (vm == 0) {
    close(fd); free(st->id); free(st); free(display); free(id);
    at_throw("java/lang/IllegalStateException", "VirtualMachine class unavailable");
    return 0;
  }
  *(int64_t *)((char *)(intptr_t)vm + 8) = attach_provider_obj();
  *(int64_t *)((char *)(intptr_t)vm + 16) = at_str(id);
  *(int64_t *)((char *)(intptr_t)vm + 24) = (int64_t)(intptr_t)st;
  *(int64_t *)((char *)(intptr_t)vm + 32) = at_str(display && display[0] ? display : id);
  free(display); free(id);
  return vm;
#else
  free(id);
  at_throw("com/sun/tools/attach/AttachNotSupportedException", "Attach not supported");
  return 0;
#endif
}

int64_t jc_attach_attach_desc(int64_t desc) {
  if (desc == 0) { jc_throw_null(); return 0; }
  return jc_attach_attach(*(int64_t *)((char *)(intptr_t)desc + 16));
}

int64_t jc_attach_vm_id(int64_t self) {
  if (self == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)self + 16);
}
int64_t jc_attach_vm_displayName(int64_t self) {
  if (self == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)self + 32);
}
int64_t jc_attach_vm_provider(int64_t self) {
  if (self == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)self + 8);
}
int64_t jc_attach_vm_toString(int64_t self) {
  int64_t id = jc_attach_vm_id(self);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, at_str("com.sun.tools.attach.VirtualMachine: "));
  if (id) jc_sb_append_str(sb, id);
  return jc_sb_to_string(sb);
}
int32_t jc_attach_vm_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (self == 0 || other == 0) return 0;
  int64_t a = *(int64_t *)((char *)(intptr_t)self + 16);
  int64_t b = *(int64_t *)((char *)(intptr_t)other + 16);
  return a != 0 && b != 0 && jc_str_equals(a, b);
}
int32_t jc_attach_vm_hashCode(int64_t self) {
  int64_t id = jc_attach_vm_id(self);
  return id ? jc_str_hashCode(id) : 0;
}

static AttachState *attach_state(int64_t self) {
  if (self == 0) { jc_throw_null(); return NULL; }
  return (AttachState *)(intptr_t)*(int64_t *)((char *)(intptr_t)self + 24);
}

void jc_attach_vm_detach(int64_t self) {
  AttachState *st = attach_state(self);
  if (st == NULL) at_throw("java/io/IOException", "Detached");
  if (st->fd >= 0) {
#ifndef _WIN32
    close(st->fd);
#endif
    st->fd = -1;
  }
  free(st->id);
  free(st);
  *(int64_t *)((char *)(intptr_t)self + 24) = 0;
}

#ifndef _WIN32
static int attach_request(int64_t self, int nparts, const char **parts,
                          uint32_t *status, char **payload, uint32_t *plen) {
  AttachState *st = attach_state(self);
  if (st == NULL || st->fd < 0) {
    at_throw("java/io/IOException", "Detached");
    return -1;
  }
  if (at_send_cmd(st->fd, nparts, parts) != 0 ||
      at_recv_resp(st->fd, status, payload, plen) != 0) {
    at_throw("java/io/IOException", "Attach operation failed");
    return -1;
  }
  return 0;
}
#endif

static void attach_throw_agent_status(uint32_t status, const char *msg) {
  if (status == 1)
    at_throw("com/sun/tools/attach/AgentLoadException", msg && msg[0] ? msg : "Agent load failed");
  else if (status == 2)
    at_throw_agentinit(msg && msg[0] ? msg : "Agent initialization failed", -1);
  else
    at_throw("java/io/IOException", msg && msg[0] ? msg : "Agent operation failed");
}

void jc_attach_vm_loadAgent(int64_t self, int64_t pathObj, int64_t optsObj) {
  char *path = at_utf8(pathObj);
  char *opts = optsObj ? at_utf8(optsObj) : at_dup("");
#ifndef _WIN32
  const char *parts[3] = { "loadAgent", path ? path : "", opts ? opts : "" };
  uint32_t st = 0, plen = 0;
  char *payload = NULL;
  if (attach_request(self, 3, parts, &st, &payload, &plen) != 0) {
    free(path); free(opts); return;
  }
  if (st != 0) {
    char *msg = at_dup(payload ? payload : "");
    free(payload); free(path); free(opts);
    attach_throw_agent_status(st, msg);
    free(msg);
    return;
  }
  free(payload);
#else
  (void)self;
  at_throw("java/io/IOException", "Attach not supported");
#endif
  free(path); free(opts);
}

void jc_attach_vm_loadAgentLibrary(int64_t self, int64_t libObj, int64_t optsObj) {
  char *lib = at_utf8(libObj);
  char *opts = optsObj ? at_utf8(optsObj) : at_dup("");
#ifndef _WIN32
  const char *parts[3] = { "loadAgentLibrary", lib ? lib : "", opts ? opts : "" };
  uint32_t st = 0, plen = 0;
  char *payload = NULL;
  if (attach_request(self, 3, parts, &st, &payload, &plen) != 0) {
    free(lib); free(opts); return;
  }
  if (st != 0) {
    char *msg = at_dup(payload ? payload : "");
    free(payload); free(lib); free(opts);
    attach_throw_agent_status(st, msg);
    free(msg);
    return;
  }
  free(payload);
#else
  (void)self; at_throw("java/io/IOException", "Attach not supported");
#endif
  free(lib); free(opts);
}

void jc_attach_vm_loadAgentPath(int64_t self, int64_t libObj, int64_t optsObj) {
  char *lib = at_utf8(libObj);
  char *opts = optsObj ? at_utf8(optsObj) : at_dup("");
#ifndef _WIN32
  const char *parts[3] = { "loadAgentPath", lib ? lib : "", opts ? opts : "" };
  uint32_t st = 0, plen = 0;
  char *payload = NULL;
  if (attach_request(self, 3, parts, &st, &payload, &plen) != 0) {
    free(lib); free(opts); return;
  }
  if (st != 0) {
    char *msg = at_dup(payload ? payload : "");
    free(payload); free(lib); free(opts);
    attach_throw_agent_status(st, msg);
    free(msg);
    return;
  }
  free(payload);
#else
  (void)self; at_throw("java/io/IOException", "Attach not supported");
#endif
  free(lib); free(opts);
}

static int64_t attach_parse_properties(const char *payload, uint32_t len) {
  int64_t props = at_obj("java/util/Properties");
  if (props == 0) return 0;
  jc_props_init(props);
  if (payload == NULL || len < 4) return props;
  size_t pos = 0;
  uint32_t count = get_u32((const uint8_t *)payload + pos);
  pos += 4;
  for (uint32_t i = 0; i < count && pos + 4 <= len; i++) {
    uint32_t kl = get_u32((const uint8_t *)payload + pos);
    pos += 4;
    if (pos + kl > len) break;
    int64_t k = jc_string_from_utf8(payload + pos, (int32_t)kl);
    pos += kl;
    if (pos + 4 > len) break;
    uint32_t vl = get_u32((const uint8_t *)payload + pos);
    pos += 4;
    if (pos + vl > len) break;
    int64_t v = jc_string_from_utf8(payload + pos, (int32_t)vl);
    pos += vl;
    jc_props_set(props, k, v);
  }
  return props;
}

static int64_t attach_get_props(int64_t self, const char *cmd) {
#ifndef _WIN32
  const char *parts[1] = { cmd };
  uint32_t st = 0, plen = 0;
  char *payload = NULL;
  if (attach_request(self, 1, parts, &st, &payload, &plen) != 0) return 0;
  if (st != 0) {
    free(payload);
    at_throw("java/io/IOException", "Unable to read properties");
    return 0;
  }
  int64_t props = attach_parse_properties(payload, plen);
  free(payload);
  return props;
#else
  (void)self; (void)cmd; at_throw("java/io/IOException", "Attach not supported"); return 0;
#endif
}
int64_t jc_attach_vm_getSystemProperties(int64_t self) { return attach_get_props(self, "properties"); }
int64_t jc_attach_vm_getAgentProperties(int64_t self) { return attach_get_props(self, "agentProperties"); }

int64_t jc_attach_vm_startLocalManagementAgent(int64_t self) {
#ifndef _WIN32
  const char *parts[1] = { "startLocalManagementAgent" };
  uint32_t st = 0, plen = 0;
  char *payload = NULL;
  if (attach_request(self, 1, parts, &st, &payload, &plen) != 0) return 0;
  if (st != 0) { free(payload); at_throw("java/io/IOException", "Unable to start management agent"); return 0; }
  int64_t out = at_str(payload ? payload : "");
  free(payload);
  return out;
#else
  (void)self; at_throw("java/io/IOException", "Attach not supported"); return 0;
#endif
}
void jc_attach_vm_startManagementAgent(int64_t self, int64_t props) {
  (void)props;
#ifndef _WIN32
  const char *parts[1] = { "startManagementAgent" };
  uint32_t st = 0, plen = 0;
  char *payload = NULL;
  if (attach_request(self, 1, parts, &st, &payload, &plen) != 0) return;
  free(payload);
  if (st != 0) at_throw("java/io/IOException", "Unable to start management agent");
#else
  (void)self; at_throw("java/io/IOException", "Attach not supported");
#endif
}

void jc_attach_desc_init(int64_t self, int64_t provider, int64_t id, int64_t display) {
  if (self == 0) { jc_throw_null(); return; }
  if (provider == 0 || id == 0) { at_throw("java/lang/NullPointerException", NULL); return; }
  *(int64_t *)((char *)(intptr_t)self + 8) = provider;
  *(int64_t *)((char *)(intptr_t)self + 16) = id;
  *(int64_t *)((char *)(intptr_t)self + 24) = display ? display : id;
}
void jc_attach_desc_init2(int64_t self, int64_t provider, int64_t id) {
  jc_attach_desc_init(self, provider, id, id);
}
int64_t jc_attach_desc_provider(int64_t self) {
  if (self == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)self + 8);
}
int64_t jc_attach_desc_id(int64_t self) {
  if (self == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)self + 16);
}
int64_t jc_attach_desc_displayName(int64_t self) {
  if (self == 0) { jc_throw_null(); return 0; }
  return *(int64_t *)((char *)(intptr_t)self + 24);
}
int64_t jc_attach_desc_toString(int64_t self) {
  int64_t id = jc_attach_desc_id(self);
  int64_t dn = jc_attach_desc_displayName(self);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, at_str("VirtualMachineDescriptor: "));
  if (id) jc_sb_append_str(sb, id);
  jc_sb_append_str(sb, at_str(" "));
  if (dn) jc_sb_append_str(sb, dn);
  return jc_sb_to_string(sb);
}
int32_t jc_attach_desc_equals(int64_t self, int64_t other) {
  if (self == other) return 1;
  if (self == 0 || other == 0) return 0;
  int64_t a = *(int64_t *)((char *)(intptr_t)self + 16);
  int64_t b = *(int64_t *)((char *)(intptr_t)other + 16);
  int64_t pa = *(int64_t *)((char *)(intptr_t)self + 8);
  int64_t pb = *(int64_t *)((char *)(intptr_t)other + 8);
  return pa == pb && a != 0 && b != 0 && jc_str_equals(a, b);
}
int32_t jc_attach_desc_hashCode(int64_t self) {
  int64_t id = jc_attach_desc_id(self);
  return id ? jc_str_hashCode(id) : 0;
}
int64_t jc_attach_provider_name(int64_t self) { (void)self; return at_str("jc"); }
int64_t jc_attach_provider_type(int64_t self) { (void)self; return at_str("attach"); }
int64_t jc_attach_provider_attach(int64_t self, int64_t id) {
  (void)self;
  return jc_attach_attach(id);
}
int64_t jc_attach_provider_list(int64_t self) {
  (void)self;
  return jc_attach_list();
}

void jc_attach_ex_init(int64_t self, int64_t msg) {
  if (self == 0) { jc_throw_null(); return; }
  jc_throwable_init(self, msg);
}
void jc_attach_agentinit_init(int64_t self, int64_t msg, int32_t ret) {
  if (self == 0) { jc_throw_null(); return; }
  jc_throwable_init(self, msg);
  *(int32_t *)((char *)(intptr_t)self + 40) = ret;
}
int32_t jc_attach_agentinit_returnValue(int64_t self) {
  if (self == 0) return 0;
  return *(int32_t *)((char *)(intptr_t)self + 40);
}

/* ----------------------------------------- dynamic interpreter dispatch */
int32_t jc_attach_dyn_invoke(const char *owner, const char *name, const char *desc,
                             int32_t mode, const int64_t *args, int32_t argc,
                             int64_t *out) {
  if (owner == NULL || name == NULL || desc == NULL) return 0;
  int64_t r = 0;
  if (strcmp(owner, "com/sun/tools/attach/VirtualMachine") == 0 ||
      strcmp(owner, "sun/tools/attach/HotSpotVirtualMachine") == 0) {
    if (strcmp(name, "attach") == 0 && mode == 0) {
      r = jc_attach_attach(args[0]);
    } else if (strcmp(name, "list") == 0 && mode == 0) {
      r = jc_attach_list();
    } else if (strcmp(name, "providers") == 0 && mode == 0) {
      r = jc_attach_providers();
    } else if (strcmp(name, "id") == 0) {
      r = jc_attach_vm_id(args[0]);
    } else if (strcmp(name, "displayName") == 0) {
      r = jc_attach_vm_displayName(args[0]);
    } else if (strcmp(name, "provider") == 0) {
      r = jc_attach_vm_provider(args[0]);
    } else if (strcmp(name, "detach") == 0) {
      jc_attach_vm_detach(args[0]);
    } else if (strcmp(name, "loadAgent") == 0) {
      if (argc >= 3) jc_attach_vm_loadAgent(args[0], args[1], args[2]);
      else jc_attach_vm_loadAgent(args[0], args[1], 0);
    } else if (strcmp(name, "loadAgentLibrary") == 0) {
      if (argc >= 3) jc_attach_vm_loadAgentLibrary(args[0], args[1], args[2]);
      else jc_attach_vm_loadAgentLibrary(args[0], args[1], 0);
    } else if (strcmp(name, "loadAgentPath") == 0) {
      if (argc >= 3) jc_attach_vm_loadAgentPath(args[0], args[1], args[2]);
      else jc_attach_vm_loadAgentPath(args[0], args[1], 0);
    } else if (strcmp(name, "getSystemProperties") == 0) {
      r = jc_attach_vm_getSystemProperties(args[0]);
    } else if (strcmp(name, "getAgentProperties") == 0) {
      r = jc_attach_vm_getAgentProperties(args[0]);
    } else if (strcmp(name, "startLocalManagementAgent") == 0) {
      r = jc_attach_vm_startLocalManagementAgent(args[0]);
    } else if (strcmp(name, "startManagementAgent") == 0) {
      jc_attach_vm_startManagementAgent(args[0], argc > 1 ? args[1] : 0);
    } else if (strcmp(name, "toString") == 0) {
      r = jc_attach_vm_toString(args[0]);
    } else if (strcmp(name, "equals") == 0) {
      r = jc_attach_vm_equals(args[0], argc > 1 ? args[1] : 0);
    } else if (strcmp(name, "hashCode") == 0) {
      r = jc_attach_vm_hashCode(args[0]);
    } else return 0;
  } else if (strcmp(owner, "com/sun/tools/attach/VirtualMachineDescriptor") == 0) {
    if (strcmp(name, "provider") == 0) r = jc_attach_desc_provider(args[0]);
    else if (strcmp(name, "id") == 0) r = jc_attach_desc_id(args[0]);
    else if (strcmp(name, "displayName") == 0) r = jc_attach_desc_displayName(args[0]);
    else if (strcmp(name, "toString") == 0) r = jc_attach_desc_toString(args[0]);
    else if (strcmp(name, "equals") == 0) r = jc_attach_desc_equals(args[0], argc > 1 ? args[1] : 0);
    else if (strcmp(name, "hashCode") == 0) r = jc_attach_desc_hashCode(args[0]);
    else return 0;
  } else if (strcmp(owner, "com/sun/tools/attach/spi/AttachProvider") == 0) {
    if (strcmp(name, "name") == 0) r = jc_attach_provider_name(args[0]);
    else if (strcmp(name, "type") == 0) r = jc_attach_provider_type(args[0]);
    else if (strcmp(name, "attachVirtualMachine") == 0) {
      if (argc > 1 && jc_class_of(args[1]) != NULL &&
          strcmp(jc_class_of(args[1])->name, "com/sun/tools/attach/VirtualMachineDescriptor") == 0)
        r = jc_attach_attach_desc(args[1]);
      else
        r = jc_attach_attach(argc > 1 ? args[1] : 0);
    } else if (strcmp(name, "listVirtualMachines") == 0) r = jc_attach_provider_list(args[0]);
    else if (strcmp(name, "providers") == 0 && mode == 0) r = jc_attach_providers();
    else return 0;
  } else if (strcmp(owner, "java/lang/instrument/Instrumentation") == 0 ||
             strcmp(owner, "sun/instrument/InstrumentationImpl") == 0) {
    if (strcmp(name, "addTransformer") == 0) {
      jc_instrument_add_transformer(args[0], args[1], argc > 2 ? (int32_t)args[2] : 0);
    } else if (strcmp(name, "removeTransformer") == 0) {
      r = jc_instrument_remove_transformer(args[0], args[1]);
    } else if (strcmp(name, "isRetransformClassesSupported") == 0) {
      r = 1;
    } else if (strcmp(name, "isRedefineClassesSupported") == 0) {
      r = 1;
    } else if (strcmp(name, "retransformClasses") == 0) {
      jc_instrument_retransform_classes(args[0], args[1]);
    } else if (strcmp(name, "redefineClasses") == 0) {
      jc_instrument_redefine_classes(args[0], args[1]);
    } else if (strcmp(name, "isModifiableClass") == 0) {
      r = jc_instrument_is_modifiable_class(args[0], args[1]);
    } else if (strcmp(name, "getAllLoadedClasses") == 0) {
      r = jc_instrument_get_all_loaded_classes(args[0]);
    } else if (strcmp(name, "getInitiatedClasses") == 0) {
      r = jc_instrument_get_initiated_classes(args[0], args[1]);
    } else if (strcmp(name, "getObjectSize") == 0) {
      r = jc_instrument_get_object_size(args[0], args[1]);
    } else return 0;
  } else if (strcmp(owner, "com/sun/tools/attach/AgentInitializationException") == 0 &&
             strcmp(name, "returnValue") == 0) {
    r = jc_attach_agentinit_returnValue(args[0]);
  } else {
    return 0;
  }
  if (out != NULL) *out = r;
  return 1;
}
