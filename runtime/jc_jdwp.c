/* JDWP protocol server: dt_socket listener, command handling and event dispatch. */
#include "jc.h"
#include "jc_debug.h"
#include "jc_jni.h"

#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <io.h>
#define JC_CLOSE closesocket
typedef SOCKET jd_sock;
#define JD_INVALID INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define JC_CLOSE close
typedef int jd_sock;
#define JD_INVALID (-1)
#endif

typedef struct JdwpBuf {
  uint8_t *p;
  int len, cap;
} JdwpBuf;

static void jb_init(JdwpBuf *b) { b->p = NULL; b->len = 0; b->cap = 0; }
static void jb_free(JdwpBuf *b) { free(b->p); b->p = NULL; b->len = b->cap = 0; }
static void jb_reserve(JdwpBuf *b, int n) {
  if (b->len + n <= b->cap) return;
  int nc = b->cap ? b->cap * 2 : 64;
  while (nc < b->len + n) nc *= 2;
  uint8_t *np = (uint8_t *)realloc(b->p, (size_t)nc);
  if (!np) return;
  b->p = np; b->cap = nc;
}
static void jb_u1(JdwpBuf *b, int v) { jb_reserve(b, 1); if (b->p) b->p[b->len++] = (uint8_t)v; }
static void jb_u2(JdwpBuf *b, int v) { jb_u1(b, (v >> 8) & 0xff); jb_u1(b, v & 0xff); }
static void jb_u4(JdwpBuf *b, int32_t v) {
  jb_u1(b, (v >> 24) & 0xff); jb_u1(b, (v >> 16) & 0xff);
  jb_u1(b, (v >> 8) & 0xff); jb_u1(b, v & 0xff);
}
static void jb_u8(JdwpBuf *b, int64_t v) {
  jb_u4(b, (int32_t)((uint64_t)v >> 32)); jb_u4(b, (int32_t)(v & 0xffffffffu));
}
static void jb_bytes(JdwpBuf *b, const void *p, int n) {
  if (n <= 0) return;
  jb_reserve(b, n);
  if (b->p) memcpy(b->p + b->len, p, (size_t)n);
  b->len += n;
}
static void jb_mutf(JdwpBuf *b, int64_t jstr) {
  if (jstr == 0) { jb_u4(b, 0); return; }
  jc_string *s = (jc_string *)(intptr_t)jstr;
  JdwpBuf tmp; jb_init(&tmp);
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c == 0) { jb_u1(&tmp, 0xC0); jb_u1(&tmp, 0x80); }
    else if (c < 0x80) jb_u1(&tmp, (int)c);
    else if (c < 0x800) {
      jb_u1(&tmp, (int)(0xC0 | (c >> 6)));
      jb_u1(&tmp, (int)(0x80 | (c & 0x3F)));
    } else {
      jb_u1(&tmp, (int)(0xE0 | (c >> 12)));
      jb_u1(&tmp, (int)(0x80 | ((c >> 6) & 0x3F)));
      jb_u1(&tmp, (int)(0x80 | (c & 0x3F)));
    }
  }
  jb_u4(b, tmp.len);
  jb_bytes(b, tmp.p, tmp.len);
  jb_free(&tmp);
}
static void jb_cstr(JdwpBuf *b, const char *s) {
  if (s == NULL) s = "";
  int n = (int)strlen(s);
  jb_u4(b, n);
  jb_bytes(b, s, n);
}

typedef struct JdwpRd {
  const uint8_t *p;
  int len, pos;
} JdwpRd;
static int rd_left(JdwpRd *r) { return r->len - r->pos; }
static int rd_u1(JdwpRd *r) { if (r->pos >= r->len) return 0; return r->p[r->pos++]; }
static int rd_u2(JdwpRd *r) { int hi = rd_u1(r), lo = rd_u1(r); return (hi << 8) | lo; }
static int32_t rd_u4(JdwpRd *r) {
  uint32_t v = ((uint32_t)rd_u1(r) << 24) | ((uint32_t)rd_u1(r) << 16) |
               ((uint32_t)rd_u1(r) << 8) | (uint32_t)rd_u1(r);
  return (int32_t)v;
}
static int64_t rd_u8(JdwpRd *r) {
  uint64_t hi = (uint32_t)rd_u4(r), lo = (uint32_t)rd_u4(r);
  return (int64_t)((hi << 32) | lo);
}
static int64_t rd_jstring(JdwpRd *r) {
  int n = rd_u4(r);
  if (n < 0 || n > rd_left(r)) n = rd_left(r);
  const uint8_t *p = r->p + r->pos;
  r->pos += n;
  /* Decode modified UTF-8 to UTF-16 then UTF-8. */
  uint16_t *units = (uint16_t *)malloc(sizeof(uint16_t) * (size_t)(n + 2));
  int un = 0;
  for (int i = 0; i < n; ) {
    uint8_t c = p[i++];
    if (c < 0x80) units[un++] = c;
    else if ((c & 0xE0) == 0xC0 && i < n) {
      units[un++] = (uint16_t)(((c & 0x1F) << 6) | (p[i++] & 0x3F));
    } else if ((c & 0xF0) == 0xE0 && i + 1 < n) {
      units[un++] = (uint16_t)(((c & 0x0F) << 12) | ((p[i] & 0x3F) << 6) | (p[i + 1] & 0x3F));
      i += 2;
    }
  }
  char *utf = (char *)malloc((size_t)un * 4 + 4);
  int uo = 0;
  for (int i = 0; i < un; i++) {
    uint32_t c = units[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < un && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) {
      uint32_t lo = units[++i];
      c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
    }
    if (c < 0x80) utf[uo++] = (char)c;
    else if (c < 0x800) { utf[uo++] = (char)(0xC0 | (c >> 6)); utf[uo++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { utf[uo++] = (char)(0xE0 | (c >> 12)); utf[uo++] = (char)(0x80 | ((c >> 6) & 0x3F)); utf[uo++] = (char)(0x80 | (c & 0x3F)); }
    else { utf[uo++] = (char)(0xF0 | (c >> 18)); utf[uo++] = (char)(0x80 | ((c >> 12) & 0x3F)); utf[uo++] = (char)(0x80 | ((c >> 6) & 0x3F)); utf[uo++] = (char)(0x80 | (c & 0x3F)); }
  }
  int64_t out = jc_string_from_utf8(utf, uo);
  free(utf); free(units);
  return out;
}

static jd_sock g_fd = JD_INVALID;
static jd_sock g_listen = JD_INVALID;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_wmu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static int g_suspend = 0;
static int g_handshake = 0;
static int g_vm_init = 0;
static int g_vm_start_sent = 0;
static int g_vm_death = 0;
static int g_resume_gen = 0;
static int g_listen_port = 0;
static int g_initialized = 0;
static int g_stop = 0;
static int64_t g_main_thread_obj = 0;

typedef struct JdwpRequest {
  int32_t id;
  int8_t kind;
  int8_t suspend;
  int32_t count;
  jlong classFilter;
  jlong methodFilter;
  jlong locIndex;
  jlong instanceFilter;
  jlong threadFilter;
  char *classMatch;
  struct JdwpRequest *next;
} JdwpRequest;
static JdwpRequest *g_requests;
static int32_t g_next_id = 1;

/* Current event frame (used while a breakpoint suspends the target thread). */
static jc_class *g_ev_cls;
static const char *g_ev_name;
static const char *g_ev_desc;
static int32_t g_ev_pc;
static int64_t *g_ev_locals;
static int32_t g_ev_max_locals;
static int g_ev_active;

static int jd_write_all(jd_sock fd, const void *buf, int n) {
  const char *p = (const char *)buf;
  while (n > 0) {
    int w = (int)send(fd, p, (size_t)n, 0);
    if (w <= 0) {
      if (w < 0 && errno == EINTR) continue;
      return -1;
    }
    p += w; n -= w;
  }
  return 0;
}

static int jd_read_all(jd_sock fd, void *buf, int n) {
  char *p = (char *)buf;
  while (n > 0) {
    int r = (int)recv(fd, p, (size_t)n, 0);
    if (r <= 0) {
      if (r < 0 && errno == EINTR) continue;
      return -1;
    }
    p += r; n -= r;
  }
  return 0;
}

static int jd_send_packet(int32_t id, int flags, int cmdset, int cmd, JdwpBuf *data) {
  JdwpBuf pkt; jb_init(&pkt);
  int len = 11 + (data ? data->len : 0);
  jb_u4(&pkt, len); jb_u4(&pkt, id); jb_u1(&pkt, flags);
  jb_u1(&pkt, cmdset); jb_u1(&pkt, cmd);
  if (data && data->len) jb_bytes(&pkt, data->p, data->len);
  pthread_mutex_lock(&g_wmu);
  int rc = -1;
  if (g_fd != JD_INVALID) rc = jd_write_all(g_fd, pkt.p, pkt.len);
  pthread_mutex_unlock(&g_wmu);
  jb_free(&pkt);
  return rc;
}

static void jd_reply(int32_t id, int err, JdwpBuf *data) {
  JdwpBuf pkt; jb_init(&pkt);
  int len = 11 + (data ? data->len : 0);
  jb_u4(&pkt, len); jb_u4(&pkt, id); jb_u1(&pkt, 0x80); jb_u2(&pkt, err);
  if (data && data->len) jb_bytes(&pkt, data->p, data->len);
  pthread_mutex_lock(&g_wmu);
  if (g_fd != JD_INVALID) jd_write_all(g_fd, pkt.p, pkt.len);
  pthread_mutex_unlock(&g_wmu);
  jb_free(&pkt);
}

static void jd_class_sig(jc_class *k, char *buf, size_t cap) {
  if (!k || !k->name) { buf[0] = 0; return; }
  if (k->kind == JC_KIND_ARRAY) { snprintf(buf, cap, "%s", k->name); return; }
  if (k->name[0] && !strchr(k->name, '/')) {
    const char *n = k->name;
    const char *p = NULL;
    if (!strcmp(n, "int")) p = "I";
    else if (!strcmp(n, "long")) p = "J";
    else if (!strcmp(n, "byte")) p = "B";
    else if (!strcmp(n, "short")) p = "S";
    else if (!strcmp(n, "char")) p = "C";
    else if (!strcmp(n, "boolean")) p = "Z";
    else if (!strcmp(n, "float")) p = "F";
    else if (!strcmp(n, "double")) p = "D";
    else if (!strcmp(n, "void")) p = "V";
    if (p) { snprintf(buf, cap, "%s", p); return; }
  }
  snprintf(buf, cap, "L%s;", k->name);
}
static int jd_type_tag(jc_class *k) {
  if (!k) return 1;
  if (k->kind == JC_KIND_ARRAY) return 3;
  if (k->access_flags & 0x0200) return 2;
  return 1;
}
static int jd_class_status(jc_class *k) {
  if (!k) return 0;
  if (k->kind == JC_KIND_ARRAY) return 16 | 2;
  if (k->kind == JC_KIND_PRIMITIVE) return 32;
  return 1 | 2 | 4;
}
static char jd_obj_tag(int64_t raw) {
  if (raw == 0) return 0;
  jc_class *k = jc_class_of((int64_t)raw);
  if (k == NULL) return 'L';
  if (k->kind == JC_KIND_ARRAY) return '[';
  const char *n = k->name ? k->name : "";
  if (!strcmp(n, "java/lang/String")) return 's';
  if (!strcmp(n, "java/lang/Thread")) return 't';
  if (!strcmp(n, "java/lang/ThreadGroup")) return 'g';
  if (!strcmp(n, "java/lang/Class")) return 'c';
  if (strstr(n, "ClassLoader")) return 'l';
  return 'L';
}
static void jd_write_tagged(JdwpBuf *b, char sig, int64_t raw) {
  char tag = sig;
  if (sig == 'L' || sig == '[') {
    tag = raw == 0 ? 0 : jd_obj_tag(raw);
    if (tag == 0) { jb_u1(b, 0); return; }
  }
  if (raw == 0 && (sig == 'L' || sig == '[')) { jb_u1(b, 0); return; }
  jb_u1(b, tag);
  switch (tag) {
    case 'Z': case 'B': jb_u1(b, (int)raw); break;
    case 'C': case 'S': jb_u2(b, (int)raw); break;
    case 'I': jb_u4(b, (int32_t)raw); break;
    case 'J': jb_u8(b, raw); break;
    case 'F': jb_u4(b, (int32_t)(uint32_t)raw); break;
    case 'D': jb_u8(b, raw); break;
    case 'V': break;
    case 0: break;
    default: jb_u8(b, raw); break;
  }
}
static void jd_write_untagged(JdwpBuf *b, char sig, int64_t raw) {
  switch (sig) {
    case 'Z': case 'B': jb_u1(b, (int)raw); break;
    case 'C': case 'S': jb_u2(b, (int)raw); break;
    case 'I': jb_u4(b, (int32_t)raw); break;
    case 'J': jb_u8(b, raw); break;
    case 'F': jb_u4(b, (int32_t)(uint32_t)raw); break;
    case 'D': jb_u8(b, raw); break;
    default: jb_u8(b, raw); break;
  }
}
static int64_t jd_read_value_tagged(JdwpRd *r, int *tagout) {
  int tag = rd_u1(r);
  if (tagout) *tagout = tag;
  if (tag == 0) return 0;
  switch (tag) {
    case 'Z': case 'B': return (int8_t)rd_u1(r);
    case 'C': return rd_u2(r);
    case 'S': return (int16_t)rd_u2(r);
    case 'I': return rd_u4(r);
    case 'J': return rd_u8(r);
    case 'F': return (int64_t)(uint32_t)rd_u4(r);
    case 'D': return rd_u8(r);
    case 'V': return 0;
    default: return rd_u8(r);
  }
}
static int64_t jd_read_untagged(JdwpRd *r, char sig) {
  switch (sig) {
    case 'Z': case 'B': return (int8_t)rd_u1(r);
    case 'C': return rd_u2(r);
    case 'S': return (int16_t)rd_u2(r);
    case 'I': return rd_u4(r);
    case 'J': return rd_u8(r);
    case 'F': return (int64_t)(uint32_t)rd_u4(r);
    case 'D': return rd_u8(r);
    default: return rd_u8(r);
  }
}

static int jd_match_pattern(const char *pat, const char *str) {
  if (pat == NULL) return 1;
  const char *p = pat, *s = str;
  const char *star = NULL, *ss = NULL;
  while (*s) {
    if (*p == '?' || *p == *s) { p++; s++; }
    else if (*p == '*') { star = p++; ss = s; }
    else if (star) { p = star + 1; s = ++ss; }
    else return 0;
  }
  while (*p == '*') p++;
  return *p == '\0';
}
static int jd_class_matches(JdwpRequest *rq, jc_class *k) {
  if (rq->classFilter && rq->classFilter != (jlong)(intptr_t)k) return 0;
  if (rq->classMatch) {
    char sig[1024], dotted[1024];
    jd_class_sig(k, sig, sizeof sig);
    size_t n = strlen(k->name ? k->name : "");
    if (n >= sizeof dotted) n = sizeof dotted - 1;
    for (size_t i = 0; i < n; i++) dotted[i] = k->name[i] == '/' ? '.' : k->name[i];
    dotted[n] = 0;
    if (!jd_match_pattern(rq->classMatch, sig) && !jd_match_pattern(rq->classMatch, dotted))
      return 0;
  }
  return 1;
}

static void jd_send_event(int kind, int32_t reqid, int suspend, JdwpBuf *payload) {
  JdwpBuf b; jb_init(&b);
  jb_u1(&b, suspend);
  jb_u4(&b, 1);
  jb_u1(&b, kind);
  jb_u4(&b, reqid);
  if (payload && payload->len) jb_bytes(&b, payload->p, payload->len);
  jd_send_packet(0, 0, 64, 100, &b);
  jb_free(&b);
}
static void jd_write_location(JdwpBuf *b, jc_class *k, JvmtiMethod *m, int32_t loc) {
  if (k == NULL || m == NULL) { jb_u1(b, 0); jb_u8(b, 0); jb_u8(b, 0); jb_u8(b, 0); return; }
  jb_u1(b, jd_type_tag(k));
  jb_u8(b, (jlong)(intptr_t)k);
  jb_u8(b, (jlong)(intptr_t)m);
  jb_u8(b, loc);
}
static void jd_wait_resume(void) {
  pthread_mutex_lock(&g_mu);
  int gen = g_resume_gen;
  while (g_fd != JD_INVALID && g_resume_gen == gen && !g_stop)
    pthread_cond_wait(&g_cv, &g_mu);
  pthread_mutex_unlock(&g_mu);
}
static void jd_resume_all(void) {
  pthread_mutex_lock(&g_mu);
  g_resume_gen++;
  pthread_cond_broadcast(&g_cv);
  pthread_mutex_unlock(&g_mu);
}

static void jd_send_vm_start_locked(void) {
  if (g_vm_start_sent || g_fd == JD_INVALID) return;
  g_vm_start_sent = 1;
  JdwpBuf p; jb_init(&p);
  jb_u8(&p, (jlong)(intptr_t)(g_main_thread_obj ? g_main_thread_obj : jc_thread_current()));
  jd_send_event(90, 0, g_suspend ? 2 : 0, &p);
  jb_free(&p);
}

void jc_jdwp_on_class_prepare(jc_class *k) {
  if (k == NULL) return;
  int had = 0;
  JdwpRequest *matches[32];
  int nm = 0;
  pthread_mutex_lock(&g_mu);
  if (g_fd != JD_INVALID) {
    for (JdwpRequest *rq = g_requests; rq != NULL; rq = rq->next) {
      if ((rq->kind == 8 || rq->kind == 10) && jd_class_matches(rq, k)) {
        had = 1;
        if (nm < 32) matches[nm++] = rq;
      }
    }
  }
  pthread_mutex_unlock(&g_mu);
  if (!had) return;
  char sig[1024];
  jd_class_sig(k, sig, sizeof sig);
  for (int i = 0; i < nm; i++) {
    JdwpRequest *rq = matches[i];
    JdwpBuf p; jb_init(&p);
    jb_u8(&p, (jlong)(intptr_t)jc_thread_current());
    jb_u1(&p, jd_type_tag(k));
    jb_u8(&p, (jlong)(intptr_t)k);
    jb_cstr(&p, sig);
    if (rq->kind == 8) jb_u4(&p, jd_class_status(k));
    jd_send_event(rq->kind, rq->id, rq->suspend, &p);
    jb_free(&p);
    if (rq->suspend > 0) jd_wait_resume();
  }
}

void jc_jdwp_on_breakpoint(jc_class *k, const char *name, const char *desc,
                           int32_t pc, int64_t *locals, int32_t max_locals) {
  if (__atomic_load_n(&g_initialized, __ATOMIC_ACQUIRE) == 0) return;
  JvmtiMethod *m = jc_debug_method_get(k, name, desc);
  JdwpRequest *matches[16];
  int nm = 0;
  int susp = 0;
  pthread_mutex_lock(&g_mu);
  if (g_fd != JD_INVALID) {
    for (JdwpRequest *rq = g_requests; rq != NULL; rq = rq->next) {
      if (rq->kind == 2 && rq->methodFilter == (jlong)(intptr_t)m &&
          rq->locIndex == pc) {
        if (nm < 16) matches[nm++] = rq;
        if (rq->suspend > susp) susp = rq->suspend;
      }
    }
  }
  if (nm > 0) {
    g_ev_cls = k; g_ev_name = name; g_ev_desc = desc; g_ev_pc = pc;
    g_ev_locals = locals; g_ev_max_locals = max_locals; g_ev_active = 1;
  }
  pthread_mutex_unlock(&g_mu);
  if (nm == 0) return;
  for (int i = 0; i < nm; i++) {
    JdwpBuf p; jb_init(&p);
    jb_u8(&p, (jlong)(intptr_t)jc_thread_current());
    jd_write_location(&p, k, m, pc);
    jd_send_event(2, matches[i]->id, matches[i]->suspend, &p);
    jb_free(&p);
  }
  if (susp > 0) jd_wait_resume();
  pthread_mutex_lock(&g_mu);
  g_ev_active = 0; g_ev_locals = NULL; g_ev_cls = NULL; g_ev_name = NULL; g_ev_desc = NULL;
  pthread_mutex_unlock(&g_mu);
}

int32_t jc_jdwp_method_entry(jc_class *k, const char *name, const char *desc,
                             int64_t *locals, int32_t max_locals) {
  (void)locals; (void)max_locals;
  if (__atomic_load_n(&g_initialized, __ATOMIC_ACQUIRE) == 0) return 0;
  JvmtiMethod *m = jc_debug_method_get(k, name, desc);
  JdwpRequest *matches[8]; int nm = 0; int susp = 0;
  pthread_mutex_lock(&g_mu);
  if (g_fd != JD_INVALID) {
    for (JdwpRequest *rq = g_requests; rq != NULL; rq = rq->next) {
      if (rq->kind == 40 && jd_class_matches(rq, k)) {
        if (nm < 8) matches[nm++] = rq;
        if (rq->suspend > susp) susp = rq->suspend;
      }
    }
  }
  pthread_mutex_unlock(&g_mu);
  for (int i = 0; i < nm; i++) {
    JdwpBuf p; jb_init(&p);
    jb_u8(&p, (jlong)(intptr_t)jc_thread_current());
    jd_write_location(&p, k, m, 0);
    jd_send_event(40, matches[i]->id, matches[i]->suspend, &p);
    jb_free(&p);
  }
  if (susp > 0) jd_wait_resume();
  return nm > 0;
}

int32_t jc_jdwp_method_exit(jc_class *k, const char *name, const char *desc) {
  if (__atomic_load_n(&g_initialized, __ATOMIC_ACQUIRE) == 0) return 0;
  JvmtiMethod *m = jc_debug_method_get(k, name, desc);
  JdwpRequest *matches[8]; int nm = 0; int susp = 0;
  pthread_mutex_lock(&g_mu);
  if (g_fd != JD_INVALID) {
    for (JdwpRequest *rq = g_requests; rq != NULL; rq = rq->next) {
      if (rq->kind == 41 && jd_class_matches(rq, k)) {
        if (nm < 8) matches[nm++] = rq;
        if (rq->suspend > susp) susp = rq->suspend;
      }
    }
  }
  pthread_mutex_unlock(&g_mu);
  for (int i = 0; i < nm; i++) {
    JdwpBuf p; jb_init(&p);
    jb_u8(&p, (jlong)(intptr_t)jc_thread_current());
    jd_write_location(&p, k, m, 0);
    jd_send_event(41, matches[i]->id, matches[i]->suspend, &p);
    jb_free(&p);
  }
  if (susp > 0) jd_wait_resume();
  return nm > 0;
}

static JvmtiMethod *jd_method_from_id(jlong id) { return (JvmtiMethod *)(intptr_t)id; }
static JvmtiField *jd_field_from_id(jlong id) { return (JvmtiField *)(intptr_t)id; }

static int64_t jd_field_get(JvmtiField *f, int64_t obj) {
  if (f == NULL) return 0;
  char t = f->desc && f->desc[0] ? f->desc[0] : 'L';
  if (f->is_static) {
    void *addr = (void *)(intptr_t)f->addr;
    if (addr == NULL) return 0;
    if (t == 'L' || t == '[') return jc_static_get_in_ref(f->cls, addr);
    return jc_static_get_in(f->cls, addr);
  }
  if (obj == 0) return 0;
  return *(int64_t *)((char *)(intptr_t)obj + f->offset);
}
static void jd_field_set(JvmtiField *f, int64_t obj, int64_t val) {
  if (f == NULL) return;
  char t = f->desc && f->desc[0] ? f->desc[0] : 'L';
  if (f->is_static) {
    void *addr = (void *)(intptr_t)f->addr;
    if (addr == NULL) return;
    if (t == 'L' || t == '[') jc_static_put_in_ref(f->cls, addr, val);
    else jc_static_put_in(f->cls, addr, val);
    return;
  }
  if (obj == 0) return;
  *(int64_t *)((char *)(intptr_t)obj + f->offset) = val;
}

static void jd_handle_command(JdwpRd *r, int cmdset, int cmd, int32_t id) {
  JdwpBuf out; jb_init(&out);
  int err = 0;
  switch (cmdset) {
    case 1: switch (cmd) {
      case 1: /* Version */
        jb_cstr(&out, "jc native VM");
        jb_u4(&out, 1); jb_u4(&out, 8);
        jb_cstr(&out, "21.0.0");
        jb_cstr(&out, "jc");
        break;
      case 2: { /* ClassesBySignature */
        int64_t sigj = rd_jstring(r);
        char *sig = NULL;
        if (sigj) {
          jc_string *s = (jc_string *)(intptr_t)sigj;
          sig = (char *)malloc((size_t)s->length * 3 + 1);
          size_t n = 0;
          for (int32_t i = 0; i < s->length; i++) {
            unsigned c = s->chars[i];
            if (c < 0x80) sig[n++] = (char)c;
            else if (c < 0x800) { sig[n++] = (char)(0xC0 | (c >> 6)); sig[n++] = (char)(0x80 | (c & 0x3F)); }
            else { sig[n++] = (char)(0xE0 | (c >> 12)); sig[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); sig[n++] = (char)(0x80 | (c & 0x3F)); }
          }
          sig[n] = 0;
        }
        jc_class **all = NULL; int32_t n = 0;
        jc_debug_loaded_classes(&all, &n);
        int count = 0;
        for (int32_t i = 0; i < n; i++) {
          char s[1024]; jd_class_sig(all[i], s, sizeof s);
          if (sig && strcmp(s, sig) == 0) count++;
        }
        jb_u4(&out, count);
        for (int32_t i = 0; i < n; i++) {
          char s[1024]; jd_class_sig(all[i], s, sizeof s);
          if (sig && strcmp(s, sig) != 0) continue;
          jb_u1(&out, jd_type_tag(all[i]));
          jb_u8(&out, (jlong)(intptr_t)all[i]);
          jb_u4(&out, jd_class_status(all[i]));
        }
        free(sig);
        break;
      }
      case 3: { /* AllClasses */
        jc_class **all = NULL; int32_t n = 0;
        jc_debug_loaded_classes(&all, &n);
        jb_u4(&out, n);
        for (int32_t i = 0; i < n; i++) {
          char s[1024]; jd_class_sig(all[i], s, sizeof s);
          jb_u1(&out, jd_type_tag(all[i]));
          jb_u8(&out, (jlong)(intptr_t)all[i]);
          jb_cstr(&out, s);
          jb_u4(&out, jd_class_status(all[i]));
        }
        break;
      }
      case 4: { /* AllThreads */
        jb_u4(&out, 1);
        jb_u8(&out, (jlong)(intptr_t)(g_main_thread_obj ? g_main_thread_obj : jc_thread_current()));
        break;
      }
      case 5: { /* TopLevelThreadGroups */
        jb_u4(&out, 1);
        jb_u8(&out, (jlong)(intptr_t)jc_thread_getThreadGroup((int64_t)(intptr_t)(g_main_thread_obj ? g_main_thread_obj : jc_thread_current())));
        break;
      }
      case 6: /* Dispose */
        jb_u1(&out, 0);
        break;
      case 7: /* IDSizes */
        jb_u4(&out, 8); jb_u4(&out, 8); jb_u4(&out, 8); jb_u4(&out, 8); jb_u4(&out, 8);
        break;
      case 8: /* Suspend */
        break;
      case 9: /* Resume */
        jd_resume_all();
        break;
      case 10: /* Exit */
        jd_resume_all();
        break;
      case 11: { /* CreateString */
        int64_t s = rd_jstring(r);
        jb_u8(&out, (jlong)(intptr_t)s);
        break;
      }
      case 12: /* Capabilities */
        for (int i = 0; i < 7; i++) jb_u1(&out, i == 2 || i == 3 ? 1 : 0);
        break;
      case 13: /* ClassPaths */
        jb_cstr(&out, "");
        jb_u4(&out, 0);
        jb_u4(&out, 0);
        break;
      case 14: /* DisposeObjects */
        break;
      case 15: case 16: /* HoldEvents / ReleaseEvents */
        break;
      case 17: { /* CapabilitiesNew */
        for (int i = 0; i < 33; i++) {
          int v = 0;
          if (i == 2 || i == 3 || i == 7 || i == 12 || i == 14 || i == 15) v = 1;
          jb_u1(&out, v);
        }
        break;
      }
      case 18: { /* RedefineClasses */
        int n = rd_u4(r);
        for (int i = 0; i < n; i++) {
          int64_t cls = rd_u8(r);
          int blen = rd_u4(r);
          if (blen < 0 || blen > rd_left(r)) { err = 103; break; }
          const uint8_t *bytes = r->p + r->pos; r->pos += blen;
          jc_class *k = (jc_class *)(intptr_t)cls;
          if (!jc_dynamic_is_class(k) || jc_dynamic_is_hidden(k)) { err = 99; break; }
          uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)blen);
          memcpy(copy, bytes, (size_t)blen);
          jc_dynamic_redefine_class_bytes(k, copy, blen);
        }
        break;
      }
      case 19: { int64_t s = rd_jstring(r); (void)s; break; }
      case 20: { /* AllClassesWithGeneric */
        jc_class **all = NULL; int32_t n = 0;
        jc_debug_loaded_classes(&all, &n);
        jb_u4(&out, n);
        for (int32_t i = 0; i < n; i++) {
          char s[1024]; jd_class_sig(all[i], s, sizeof s);
          jb_u1(&out, jd_type_tag(all[i]));
          jb_u8(&out, (jlong)(intptr_t)all[i]);
          jb_cstr(&out, s);
          jb_cstr(&out, "");
          jb_u4(&out, jd_class_status(all[i]));
        }
        break;
      }
      case 21: { int n = rd_u4(r); for (int i = 0; i < n; i++) rd_u8(r); jb_u4(&out, n); for (int i = 0; i < n; i++) jb_u8(&out, 0); break; }
      case 22: { jb_u4(&out, 0); break; }
      default: err = 99; break;
    } break;
    case 2: { /* ReferenceType */
      jlong cid = rd_u8(r);
      jc_class *k = (jc_class *)(intptr_t)cid;
      if (k == NULL) { err = 20; break; }
      switch (cmd) {
        case 1: { char s[1024]; jd_class_sig(k, s, sizeof s); jb_cstr(&out, s); break; }
        case 2: jb_u8(&out, (jlong)jc_class_get_classloader((int64_t)(intptr_t)k)); break;
        case 3: jb_u4(&out, k->access_flags); break;
        case 4: { /* Fields */
          const jc_reflect_class *rc = jc_reflect_meta_for(k);
          int n = rc ? rc->fcount : 0;
          jb_u4(&out, n);
          for (int i = 0; i < n; i++) {
            JvmtiField *f = jc_debug_field_get(k, rc->fields[i].name, rc->fields[i].desc);
            jb_u8(&out, (jlong)(intptr_t)f);
            jb_cstr(&out, rc->fields[i].name);
            jb_cstr(&out, rc->fields[i].desc);
            jb_u4(&out, rc->fields[i].access);
          }
          break;
        }
        case 5: { /* Methods */
          const jc_reflect_class *rc = jc_reflect_meta_for(k);
          int n = rc ? rc->mcount : 0;
          jb_u4(&out, n);
          for (int i = 0; i < n; i++) {
            JvmtiMethod *m = jc_debug_method_get(k, rc->methods[i].name, rc->methods[i].desc);
            jb_u8(&out, (jlong)(intptr_t)m);
            jb_cstr(&out, rc->methods[i].name);
            jb_cstr(&out, rc->methods[i].desc);
            jb_u4(&out, rc->methods[i].access);
          }
          break;
        }
        case 6: { /* GetValues static */
          int n = rd_u4(r);
          JvmtiField **fs = (JvmtiField **)malloc(sizeof(void *) * (size_t)(n > 0 ? n : 1));
          for (int i = 0; i < n; i++) fs[i] = jd_field_from_id(rd_u8(r));
          jb_u4(&out, n);
          for (int i = 0; i < n; i++) {
            char t = fs[i] && fs[i]->desc ? fs[i]->desc[0] : 'L';
            jd_write_tagged(&out, t, jd_field_get(fs[i], 0));
          }
          free(fs);
          break;
        }
        case 7: { /* SourceFile */
          const char *src = jc_debug_source_file(k);
          if (!src) { err = 101; break; }
          jb_cstr(&out, src);
          break;
        }
        case 8: jb_u4(&out, 0); break;
        case 9: jb_u4(&out, jd_class_status(k)); break;
        case 10: {
          jb_u4(&out, k->interfaces_count);
          for (int32_t i = 0; i < k->interfaces_count; i++)
            jb_u8(&out, (jlong)(intptr_t)k->interfaces[i]);
          break;
        }
        case 11: jb_u8(&out, (jlong)(intptr_t)k); break;
        case 12: err = 101; break;
        case 13: { char s[1024]; jd_class_sig(k, s, sizeof s); jb_cstr(&out, s); jb_cstr(&out, ""); break; }
        case 14: case 15: {
          int isf = cmd == 14;
          const jc_reflect_class *rc = jc_reflect_meta_for(k);
          int n = rc ? (isf ? rc->fcount : rc->mcount) : 0;
          jb_u4(&out, n);
          for (int i = 0; i < n; i++) {
            if (isf) {
              JvmtiField *f = jc_debug_field_get(k, rc->fields[i].name, rc->fields[i].desc);
              jb_u8(&out, (jlong)(intptr_t)f);
              jb_cstr(&out, rc->fields[i].name);
              jb_cstr(&out, rc->fields[i].desc);
              jb_cstr(&out, "");
              jb_u4(&out, rc->fields[i].access);
            } else {
              JvmtiMethod *m = jc_debug_method_get(k, rc->methods[i].name, rc->methods[i].desc);
              jb_u8(&out, (jlong)(intptr_t)m);
              jb_cstr(&out, rc->methods[i].name);
              jb_cstr(&out, rc->methods[i].desc);
              jb_cstr(&out, "");
              jb_u4(&out, rc->methods[i].access);
            }
          }
          break;
        }
        case 16: jb_u4(&out, 0); break;
        case 17: jb_u4(&out, 0); jb_u4(&out, 52); break;
        case 18: err = 101; break;
        case 19: jb_u8(&out, 0); break;
        default: err = 99; break;
      }
      break;
    }
    case 3: { /* ClassType */
      jlong cid = rd_u8(r);
      jc_class *k = (jc_class *)(intptr_t)cid;
      if (k == NULL) { err = 20; break; }
      switch (cmd) {
        case 1: jb_u8(&out, (jlong)(intptr_t)(k->super ? k->super : NULL)); break;
        case 2: { /* SetValues static */
          int n = rd_u4(r);
          for (int i = 0; i < n; i++) {
            JvmtiField *f = jd_field_from_id(rd_u8(r));
            char t = f && f->desc ? f->desc[0] : 'L';
            int64_t v = (t == 'L' || t == '[') ? rd_u8(r) : jd_read_untagged(r, t);
            jd_field_set(f, 0, v);
          }
          break;
        }
        default: err = 99; break;
      }
      break;
    }
    case 5: err = 99; break;
    case 6: { /* Method */
      jlong cid = rd_u8(r);
      jlong mid = rd_u8(r);
      JvmtiMethod *m = jd_method_from_id(mid);
      if (m == NULL) { err = 23; break; }
      (void)cid;
      switch (cmd) {
        case 1: { /* LineTable */
          if (m->line_count <= 0) { err = 101; break; }
          int32_t start = 0, end = m->code_len > 0 ? m->code_len - 1 : 0;
          jb_u8(&out, start); jb_u8(&out, end); jb_u4(&out, m->line_count);
          for (int32_t i = 0; i < m->line_count; i++) {
            jb_u8(&out, m->line_bci ? m->line_bci[i] : 0);
            jb_u4(&out, m->line_num ? m->line_num[i] : 0);
          }
          break;
        }
        case 2: case 5: { /* VariableTable */
          if (m->local_count <= 0) { err = 101; break; }
          jb_u4(&out, m->local_count);
          for (int32_t i = 0; i < m->local_count; i++) {
            jb_u8(&out, m->local_start ? m->local_start[i] : 0);
            jb_cstr(&out, m->local_name ? m->local_name[i] : "");
            jb_cstr(&out, m->local_desc ? m->local_desc[i] : "");
            if (cmd == 5) jb_cstr(&out, "");
            jb_u4(&out, m->local_len ? m->local_len[i] : 0);
            jb_u4(&out, m->local_slot ? m->local_slot[i] : 0);
          }
          break;
        }
        case 3: { /* Bytecodes */
          if (m->code == NULL || m->code_len <= 0) { err = 101; break; }
          jb_u4(&out, m->code_len);
          jb_bytes(&out, m->code, m->code_len);
          break;
        }
        case 4: jb_u1(&out, m->obsolete ? 1 : 0); break;
        default: err = 99; break;
      }
      break;
    }
    case 8: err = 99; break;
    case 9: { /* ObjectReference */
      jlong oid = rd_u8(r);
      int64_t obj = (int64_t)oid;
      if (obj == 0) { err = 20; break; }
      switch (cmd) {
        case 1: { /* ReferenceType */
          jc_class *k = jc_class_of(obj);
          if (!k) { err = 20; break; }
          jb_u1(&out, jd_type_tag(k));
          jb_u8(&out, (jlong)(intptr_t)k);
          break;
        }
        case 2: { /* GetValues */
          int n = rd_u4(r);
          JvmtiField **fs = (JvmtiField **)malloc(sizeof(void *) * (size_t)(n > 0 ? n : 1));
          for (int i = 0; i < n; i++) fs[i] = jd_field_from_id(rd_u8(r));
          jb_u4(&out, n);
          for (int i = 0; i < n; i++) {
            char t = fs[i] && fs[i]->desc ? fs[i]->desc[0] : 'L';
            jd_write_tagged(&out, t, jd_field_get(fs[i], obj));
          }
          free(fs);
          break;
        }
        case 3: { /* SetValues */
          int n = rd_u4(r);
          for (int i = 0; i < n; i++) {
            JvmtiField *f = jd_field_from_id(rd_u8(r));
            char t = f && f->desc ? f->desc[0] : 'L';
            int64_t v = (t == 'L' || t == '[') ? rd_u8(r) : jd_read_untagged(r, t);
            jd_field_set(f, obj, v);
          }
          break;
        }
        case 5: /* MonitorInfo */
          jb_u8(&out, 0); jb_u4(&out, 0); jb_u4(&out, 0); jb_u4(&out, 0);
          break;
        case 7: case 8: break;
        case 9: jb_u1(&out, 0); break;
        default: err = 99; break;
      }
      break;
    }
    case 10: { /* StringReference */
      jlong oid = rd_u8(r);
      if (cmd == 1) jb_mutf(&out, (int64_t)oid);
      else err = 99;
      break;
    }
    case 11: { /* ThreadReference */
      jlong tid = rd_u8(r);
      int64_t t = (int64_t)tid;
      switch (cmd) {
        case 1: jb_mutf(&out, jc_thread_getName(t)); break;
        case 2: break;
        case 3: jd_resume_all(); break;
        case 4: jb_u4(&out, 1); jb_u4(&out, g_ev_active ? 1 : 0); break;
        case 5: jb_u8(&out, (jlong)(intptr_t)jc_thread_getThreadGroup(t)); break;
        case 6: { /* Frames */
          if (g_ev_active && g_ev_cls) {
            JvmtiMethod *m = jc_debug_method_get(g_ev_cls, g_ev_name, g_ev_desc);
            jb_u4(&out, 1);
            jb_u8(&out, 1);
            jd_write_location(&out, g_ev_cls, m, g_ev_pc);
          } else {
            jb_u4(&out, 0);
          }
          break;
        }
        case 7: jb_u4(&out, g_ev_active ? 1 : 0); break;
        case 8: jb_u4(&out, 0); break;
        case 9: jb_u1(&out, 0); break;
        case 10: err = 99; break;
        case 11: jc_thread_interrupt(t); break;
        case 12: jb_u1(&out, g_ev_active ? 1 : 0); break;
        case 13: jb_u4(&out, 0); break;
        case 15: jb_u1(&out, 0); break;
        default: err = 99; break;
      }
      break;
    }
    case 12: { /* ThreadGroupReference */
      jlong gid = rd_u8(r);
      if (cmd == 1) jb_mutf(&out, jc_threadgroup_getName((int64_t)gid));
      else if (cmd == 2) jb_u8(&out, (jlong)(intptr_t)jc_threadgroup_getParent((int64_t)gid));
      else if (cmd == 3) { jb_u4(&out, 0); jb_u4(&out, 0); }
      else err = 99;
      break;
    }
    case 13: { /* ArrayReference */
      jlong aid = rd_u8(r);
      jc_array *a = (jc_array *)(intptr_t)aid;
      if (a == NULL) { err = 20; break; }
      switch (cmd) {
        case 1: jb_u4(&out, a->length); break;
        case 2: { /* GetValues */
          int first = rd_u4(r), len = rd_u4(r);
          if (first < 0 || len < 0 || first + len > a->length) { err = 35; break; }
          char elem = '[';
          jc_class *ak = jc_class_of((int64_t)aid);
          const char *an = ak && ak->name ? ak->name : "";
          const char *d = an;
          while (*d == '[') d++;
          if (*d == 'L') elem = 'L';
          else if (*d == '[') elem = '[';
          else elem = *d ? *d : 'L';
          int isobj = elem == 'L' || elem == '[';
          jb_u1(&out, isobj ? 'L' : elem);
          jb_u4(&out, len);
          for (int i = 0; i < len; i++) {
            int64_t raw = 0;
            int idx = first + i;
            if (a->elem_size == 8) raw = *(int64_t *)(a->data + (size_t)idx * 8);
            else if (a->elem_size == 4) raw = *(int32_t *)(a->data + (size_t)idx * 4);
            else if (a->elem_size == 2) raw = *(uint16_t *)(a->data + (size_t)idx * 2);
            else raw = (uint8_t)a->data[idx];
            if (isobj) {
              char tag = raw ? jd_obj_tag(raw) : 0;
              jb_u1(&out, tag);
              if (tag) jb_u8(&out, raw);
            } else {
              jd_write_untagged(&out, elem, raw);
            }
          }
          break;
        }
        case 3: { /* SetValues */
          int first = rd_u4(r), len = rd_u4(r);
          if (first < 0 || len < 0 || first + len > a->length) { err = 35; break; }
          char elem = 'L';
          jc_class *ak = jc_class_of((int64_t)aid);
          const char *d = ak && ak->name ? ak->name : "[";
          while (*d == '[') d++;
          if (*d == 'L') elem = 'L';
          else if (*d == '[') elem = '[';
          else elem = *d ? *d : 'L';
          for (int i = 0; i < len; i++) {
            int64_t raw = (elem == 'L' || elem == '[') ? rd_u8(r) : jd_read_untagged(r, elem);
            int idx = first + i;
            if (a->elem_size == 8) *(int64_t *)(a->data + (size_t)idx * 8) = raw;
            else if (a->elem_size == 4) *(int32_t *)(a->data + (size_t)idx * 4) = (int32_t)raw;
            else if (a->elem_size == 2) *(uint16_t *)(a->data + (size_t)idx * 2) = (uint16_t)raw;
            else a->data[idx] = (char)raw;
          }
          break;
        }
        default: err = 99; break;
      }
      break;
    }
    case 14: { /* ClassLoaderReference */
      jlong lid = rd_u8(r);
      if (cmd == 1) {
        jc_class **all = NULL; int32_t n = 0;
        jc_debug_loaded_classes(&all, &n);
        int count = 0;
        for (int32_t i = 0; i < n; i++)
          if (jc_class_get_classloader((int64_t)(intptr_t)all[i]) == (int64_t)lid) count++;
        jb_u4(&out, count);
        for (int32_t i = 0; i < n; i++)
          if (jc_class_get_classloader((int64_t)(intptr_t)all[i]) == (int64_t)lid) {
            jb_u1(&out, jd_type_tag(all[i]));
            jb_u8(&out, (jlong)(intptr_t)all[i]);
          }
      } else err = 99;
      break;
    }
    case 15: { /* EventRequest */
      switch (cmd) {
        case 1: { /* Set */
          int kind = rd_u1(r), susp = rd_u1(r), nmods = rd_u4(r);
          JdwpRequest *rq = (JdwpRequest *)calloc(1, sizeof(JdwpRequest));
          rq->kind = (int8_t)kind; rq->suspend = (int8_t)susp;
          for (int i = 0; i < nmods; i++) {
            int mk = rd_u1(r);
            switch (mk) {
              case 1: rq->count = rd_u4(r); break;
              case 3: rq->threadFilter = rd_u8(r); break;
              case 4: rq->classFilter = rd_u8(r); break;
              case 5: case 6: case 12: {
                int64_t s = rd_jstring(r);
                char *u = NULL;
                if (s) {
                  jc_string *js = (jc_string *)(intptr_t)s;
                  u = (char *)malloc((size_t)js->length * 3 + 1);
                  size_t k = 0;
                  for (int32_t j = 0; j < js->length; j++) {
                    unsigned c = js->chars[j];
                    if (c < 0x80) u[k++] = (char)c;
                    else if (c < 0x800) { u[k++] = (char)(0xC0 | (c >> 6)); u[k++] = (char)(0x80 | (c & 0x3F)); }
                    else { u[k++] = (char)(0xE0 | (c >> 12)); u[k++] = (char)(0x80 | ((c >> 6) & 0x3F)); u[k++] = (char)(0x80 | (c & 0x3F)); }
                  }
                  u[k] = 0;
                }
                if (mk == 5 && u && !rq->classMatch) rq->classMatch = u;
                else free(u);
                break;
              }
              case 7: { /* LocationOnly */
                rd_u1(r); /* type tag */
                rd_u8(r); /* class id */
                rq->methodFilter = rd_u8(r);
                rq->locIndex = rd_u8(r);
                break;
              }
              case 8: { rd_u8(r); rd_u1(r); rd_u1(r); break; }
              case 9: { rd_u8(r); rd_u8(r); break; }
              case 10: { rd_u8(r); rd_u4(r); rd_u4(r); break; }
              case 11: rq->instanceFilter = rd_u8(r); break;
              default: break;
            }
          }
          pthread_mutex_lock(&g_mu);
          rq->id = g_next_id++;
          rq->next = g_requests;
          g_requests = rq;
          int32_t rid = rq->id;
          pthread_mutex_unlock(&g_mu);
          jb_u4(&out, rid);
          jc_jvmti_mark_active();
          break;
        }
        case 2: { /* Clear */
          int kind = rd_u1(r);
          int32_t rid = rd_u4(r);
          (void)kind;
          pthread_mutex_lock(&g_mu);
          JdwpRequest **pp = &g_requests;
          while (*pp) {
            if ((*pp)->id == rid) { JdwpRequest *x = *pp; *pp = x->next; free(x->classMatch); free(x); break; }
            pp = &(*pp)->next;
          }
          pthread_mutex_unlock(&g_mu);
          break;
        }
        case 3: { /* ClearAllBreakpoints */
          pthread_mutex_lock(&g_mu);
          JdwpRequest **pp = &g_requests;
          while (*pp) {
            if ((*pp)->kind == 2) { JdwpRequest *x = *pp; *pp = x->next; free(x->classMatch); free(x); }
            else pp = &(*pp)->next;
          }
          pthread_mutex_unlock(&g_mu);
          break;
        }
        default: err = 99; break;
      }
      break;
    }
    case 16: { /* StackFrame */
      jlong tid = rd_u8(r);
      jlong fid = rd_u8(r);
      (void)tid; (void)fid;
      switch (cmd) {
        case 1: { /* GetValues */
          int n = rd_u4(r);
          int *slots = (int *)malloc(sizeof(int) * (size_t)(n > 0 ? n : 1));
          char *sigs = (char *)malloc((size_t)(n > 0 ? n : 1));
          for (int i = 0; i < n; i++) { slots[i] = rd_u4(r); sigs[i] = (char)rd_u1(r); }
          jb_u4(&out, n);
          for (int i = 0; i < n; i++) {
            int64_t raw = 0;
            if (g_ev_active && g_ev_locals && slots[i] >= 0 && slots[i] < g_ev_max_locals)
              raw = g_ev_locals[slots[i]];
            char sig = sigs[i];
            if (sig == 'L' || sig == '[') jd_write_tagged(&out, sig, raw);
            else jd_write_tagged(&out, sig, raw);
          }
          free(slots); free(sigs);
          break;
        }
        case 2: { /* SetValues */
          int n = rd_u4(r);
          for (int i = 0; i < n; i++) {
            int slot = rd_u4(r);
            int tag = 0;
            int64_t val = jd_read_value_tagged(r, &tag);
            if (g_ev_active && g_ev_locals && slot >= 0 && slot < g_ev_max_locals)
              g_ev_locals[slot] = val;
          }
          break;
        }
        case 3: { /* ThisObject */
          int64_t obj = (g_ev_active && g_ev_locals) ? g_ev_locals[0] : 0;
          jd_write_tagged(&out, 'L', obj);
          break;
        }
        default: err = 99; break;
      }
      break;
    }
    case 17: { /* ClassObjectReference */
      jlong cid = rd_u8(r);
      if (cmd == 1) { jb_u1(&out, jd_type_tag((jc_class *)(intptr_t)cid)); jb_u8(&out, cid); }
      else err = 99;
      break;
    }
    default: err = 99; break;
  }
  if (cmdset == 1 && cmd == 6) { jd_reply(id, 0, &out); jb_free(&out); return; }
  jd_reply(id, err, &out);
  jb_free(&out);
}

static void *jd_command_thread(void *arg) {
  (void)arg;
  jc_thread_register_worker("jdwp-command");
  char hs[14];
  if (jd_read_all(g_fd, hs, 14) != 0) { jc_thread_worker_exit(); return NULL; }
  if (memcmp(hs, "JDWP-Handshake", 14) != 0) { jc_thread_worker_exit(); return NULL; }
  if (jd_write_all(g_fd, "JDWP-Handshake", 14) != 0) { jc_thread_worker_exit(); return NULL; }
  pthread_mutex_lock(&g_mu);
  g_handshake = 1;
  if (g_vm_init && !g_vm_start_sent) jd_send_vm_start_locked();
  pthread_cond_broadcast(&g_cv);
  pthread_mutex_unlock(&g_mu);
  for (;;) {
    uint8_t hdr[11];
    if (jd_read_all(g_fd, hdr, 11) != 0) break;
    int len = ((int)hdr[0] << 24) | ((int)hdr[1] << 16) | ((int)hdr[2] << 8) | hdr[3];
    int32_t id = ((int32_t)hdr[4] << 24) | ((int32_t)hdr[5] << 16) | ((int32_t)hdr[6] << 8) | hdr[7];
    int flags = hdr[8], cmdset = hdr[9], cmd = hdr[10];
    if (len < 11 || len > 64 * 1024 * 1024) break;
    uint8_t *data = NULL;
    if (len > 11) {
      data = (uint8_t *)malloc((size_t)(len - 11));
      if (!data || jd_read_all(g_fd, data, len - 11) != 0) { free(data); break; }
    }
    if ((flags & 0x80) == 0) {
      JdwpRd rd = {data, len - 11, 0};
      jd_handle_command(&rd, cmdset, cmd, id);
    }
    free(data);
  }
  pthread_mutex_lock(&g_mu);
  g_fd = JD_INVALID;
  g_stop = 1;
  pthread_cond_broadcast(&g_cv);
  pthread_mutex_unlock(&g_mu);
  jc_thread_worker_exit();
  return NULL;
}

static void *jd_accept_thread(void *arg) {
  (void)arg;
  struct sockaddr_storage sa;
  socklen_t sl = sizeof sa;
  jd_sock c = accept(g_listen, (struct sockaddr *)&sa, &sl);
  if (c == JD_INVALID) return NULL;
  pthread_mutex_lock(&g_mu);
  g_fd = c;
  pthread_mutex_unlock(&g_mu);
  jd_command_thread(NULL);
  return NULL;
}

static char *jd_opt(const char *opts, const char *key) {
  size_t kl = strlen(key);
  const char *p = opts;
  while (p && *p) {
    const char *end = strchr(p, ',');
    size_t n = end ? (size_t)(end - p) : strlen(p);
    if (n > kl && strncmp(p, key, kl) == 0 && p[kl] == '=') {
      char *v = (char *)malloc(n - kl);
      memcpy(v, p + kl + 1, n - kl - 1);
      v[n - kl - 1] = 0;
      return v;
    }
    p = end ? end + 1 : NULL;
  }
  return NULL;
}

void jc_jdwp_start(const char *options) {
  if (__atomic_load_n(&g_initialized, __ATOMIC_ACQUIRE)) return;
  if (g_main_thread_obj == 0) g_main_thread_obj = jc_thread_current();
  if (options == NULL) options = "";
  char *transport = jd_opt(options, "transport");
  if (transport && strcmp(transport, "dt_socket") != 0) { free(transport); return; }
  free(transport);
  char *server = jd_opt(options, "server");
  int is_server = !server || !strcmp(server, "y");
  free(server);
  char *susp = jd_opt(options, "suspend");
  g_suspend = susp && !strcmp(susp, "y");
  free(susp);
  char *addr = jd_opt(options, "address");
  if (!addr) addr = strdup("8000");
  char *colon = strrchr(addr, ':');
  char *host = NULL, *portstr = addr;
  if (colon) {
    *colon = 0;
    host = addr;
    portstr = colon + 1;
    if (!strcmp(host, "*")) host = NULL;
  }
  int port = atoi(portstr);
  if (!is_server) {
    struct hostent *he = gethostbyname(host ? host : "localhost");
    if (!he) { free(addr); return; }
    jd_sock s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof sin);
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)port);
    memcpy(&sin.sin_addr, he->h_addr, (size_t)he->h_length);
    if (connect(s, (struct sockaddr *)&sin, sizeof sin) != 0) { JC_CLOSE(s); free(addr); return; }
    g_fd = s;
    g_handshake = 1;
    free(addr);
    pthread_t th;
    pthread_create(&th, NULL, jd_command_thread, NULL);
    pthread_detach(th);
    __atomic_store_n(&g_initialized, 1, __ATOMIC_RELEASE);
    return;
  }
  struct addrinfo hints, *res = NULL;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = AI_PASSIVE;
  char pbuf[32]; snprintf(pbuf, sizeof pbuf, "%d", port);
  if (getaddrinfo(host, pbuf, &hints, &res) != 0 || !res) { free(addr); return; }
  jd_sock ls = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  int one = 1;
  setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, (char *)&one, sizeof one);
  if (bind(ls, res->ai_addr, res->ai_addrlen) != 0 || listen(ls, 1) != 0) {
    JC_CLOSE(ls); freeaddrinfo(res); free(addr); return;
  }
  struct sockaddr_in bound;
  socklen_t bl = sizeof bound;
  getsockname(ls, (struct sockaddr *)&bound, &bl);
  g_listen_port = ntohs(bound.sin_port);
  g_listen = ls;
  freeaddrinfo(res);
  free(addr);
  fprintf(stderr, "Listening for transport dt_socket at address: %d\n", g_listen_port);
  fflush(stderr);
  pthread_t th;
  pthread_create(&th, NULL, jd_accept_thread, NULL);
  pthread_detach(th);
  __atomic_store_n(&g_initialized, 1, __ATOMIC_RELEASE);
  jc_jvmti_mark_active();
}

int64_t jc_jdwp_get_env_local(void) { return (int64_t)g_listen_port; }

void jc_jdwp_vm_init(void) {
  if (!__atomic_load_n(&g_initialized, __ATOMIC_ACQUIRE)) return;
  pthread_mutex_lock(&g_mu);
  g_vm_init = 1;
  if (g_suspend) {
    while (!g_handshake && !g_stop)
      pthread_cond_wait(&g_cv, &g_mu);
  }
  if (g_handshake && !g_vm_start_sent) jd_send_vm_start_locked();
  int susp = g_suspend && g_handshake;
  pthread_mutex_unlock(&g_mu);
  if (susp) jd_wait_resume();
}

void jc_jdwp_vm_death(void) {
  if (!__atomic_load_n(&g_initialized, __ATOMIC_ACQUIRE)) return;
  pthread_mutex_lock(&g_mu);
  g_vm_death = 1;
  int connected = g_fd != JD_INVALID && g_handshake;
  if (g_listen != JD_INVALID) { JC_CLOSE(g_listen); g_listen = JD_INVALID; }
  pthread_mutex_unlock(&g_mu);
  if (connected) {
    JdwpBuf p; jb_init(&p);
    jd_send_event(99, 0, 0, &p);
    jb_free(&p);
  }
  pthread_mutex_lock(&g_wmu);
  if (g_fd != JD_INVALID) { JC_CLOSE(g_fd); g_fd = JD_INVALID; }
  pthread_mutex_unlock(&g_wmu);
  pthread_mutex_lock(&g_mu);
  g_stop = 1;
  pthread_cond_broadcast(&g_cv);
  pthread_mutex_unlock(&g_mu);
}
