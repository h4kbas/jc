/* Java RMI runtime: registry, JRMP-style TCP transport, remote dynamic
 * proxies, distributed GC leases, marshalled objects and RMI class loading. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define RMI_SOCK_CLOSE close
#else
#include <winsock2.h>
#include <ws2tcpip.h>
#define RMI_SOCK_CLOSE closesocket
#endif

static const char *const rmi_strings[] = {
  "java.rmi.server.codebase",
  "java.rmi.server.hostname",
  "java.rmi.server.logCalls",
  "java.rmi.server.randomIDs",
  "java.rmi.server.useCodebaseOnly",
  "java.rmi.server.RMIClassLoaderSpi",
  "java.rmi.server.RMIClassLoaderSpi.default",
  "java.rmi.activation",
  "127.0.0.1",
  "localhost",
  "RMIClassLoader",
  "RMI",
  "jmx.remote.protocol.provider.pkgs",
  "jmx.remote.protocol.provider.class.loader",
  "jmx.remote.x.jndi.rebind",
  "jmx.remote.rmi.server.serial.filter.pattern",
};

static char *rm_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 4 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length) {
      uint32_t lo = str->chars[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i++; }
    }
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xF0 | (c >> 18)); out[n++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = '\0';
  return out;
}
static int64_t rm_str(const char *s) { return jc_string_from_utf8(s ? s : "", s ? (int32_t)strlen(s) : 0); }
static int64_t rm_strn(const char *s, size_t n) { return jc_string_from_utf8(s ? s : "", (int32_t)n); }
static char *rm_dup(const char *s) {
  if (!s) return NULL;
  size_t n = strlen(s); char *p = (char *)GC_MALLOC(n + 1); memcpy(p, s, n + 1); return p;
}
static char *rm_dup_n(const char *s, size_t n) {
  char *p = (char *)GC_MALLOC(n + 1); if (n) memcpy(p, s, n); p[n] = 0; return p;
}
static int64_t rm_new(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)jc_alloc(k);
}
static int64_t rm_exc_new(const char *cls, const char *msg, int64_t cause) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/rmi/RemoteException");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  if (cause) jc_throwable_init_cause(o, msg ? rm_str(msg) : 0, cause);
  else jc_throwable_init(o, msg ? rm_str(msg) : 0);
  return o;
}
static void rm_throw(const char *cls, const char *msg) { jc_throw(rm_exc_new(cls, msg, 0)); }
static int rm_class_is(int64_t o, const char *name) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  for (; k; k = k->super) if (k->name && strcmp(k->name, name) == 0) return 1;
  return 0;
}

/* ------------------------------------------------------------ wire buffer */

typedef struct rb { uint8_t *p; int len, cap; int pos; } rb;
static void rb_reserve(rb *b, int extra) {
  if (b->len + extra <= b->cap) return;
  int nc = b->cap ? b->cap * 2 : 256;
  while (nc < b->len + extra) nc *= 2;
  uint8_t *np = (uint8_t *)GC_MALLOC((size_t)nc);
  if (b->len) memcpy(np, b->p, (size_t)b->len);
  b->p = np; b->cap = nc;
}
static void rb_put(rb *b, const void *p, int n) { if (n <= 0) return; rb_reserve(b, n); memcpy(b->p + b->len, p, (size_t)n); b->len += n; }
static void rb_u8(rb *b, uint32_t v) { uint8_t x = (uint8_t)v; rb_put(b, &x, 1); }
static void rb_u16(rb *b, uint32_t v) { uint8_t x[2] = {(uint8_t)(v >> 8), (uint8_t)v}; rb_put(b, x, 2); }
static void rb_u32(rb *b, uint32_t v) { uint8_t x[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v}; rb_put(b, x, 4); }
static void rb_u64(rb *b, uint64_t v) { uint8_t x[8]; for (int i = 0; i < 8; i++) x[i] = (uint8_t)(v >> (56 - 8 * i)); rb_put(b, x, 8); }
static void rb_str(rb *b, const char *s) {
  int n = s ? (int)strlen(s) : 0;
  rb_u32(b, (uint32_t)n); rb_put(b, s ? s : "", n);
}
static int rb_get_u8(rb *b, uint32_t *out) {
  if (b->pos + 1 > b->len) return 0;
  *out = b->p[b->pos++]; return 1;
}
static int rb_get_u16(rb *b, uint32_t *out) {
  if (b->pos + 2 > b->len) return 0;
  *out = ((uint32_t)b->p[b->pos] << 8) | b->p[b->pos + 1]; b->pos += 2; return 1;
}
static int rb_get_u32(rb *b, uint32_t *out) {
  if (b->pos + 4 > b->len) return 0;
  *out = ((uint32_t)b->p[b->pos] << 24) | ((uint32_t)b->p[b->pos + 1] << 16) |
         ((uint32_t)b->p[b->pos + 2] << 8) | b->p[b->pos + 3]; b->pos += 4; return 1;
}
static int rb_get_u64(rb *b, uint64_t *out) {
  if (b->pos + 8 > b->len) return 0;
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | b->p[b->pos + i];
  b->pos += 8; *out = v; return 1;
}
static char *rb_get_str(rb *b) {
  uint32_t n = 0;
  if (!rb_get_u32(b, &n) || b->pos + (int)n > b->len) return NULL;
  char *s = rm_dup_n((const char *)b->p + b->pos, n);
  b->pos += (int)n;
  return s;
}
static uint8_t *rb_get_bytes(rb *b, int *out_len) {
  uint32_t n = 0;
  if (!rb_get_u32(b, &n) || b->pos + (int)n > b->len) return NULL;
  uint8_t *p = (uint8_t *)GC_MALLOC(n + 1);
  memcpy(p, b->p + b->pos, n); p[n] = 0; b->pos += (int)n;
  if (out_len) *out_len = (int)n;
  return p;
}

static int rm_write_all(int fd, const void *buf, int n) {
  const char *p = (const char *)buf; int done = 0;
  while (done < n) {
    int w = (int)send((int)fd, p + done, n - done, 0);
    if (w <= 0) {
#ifdef _WIN32
      if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
#else
      if (errno == EINTR) continue;
#endif
      return -1;
    }
    done += w;
  }
  return done;
}
static int rm_read_all(int fd, void *buf, int n) {
  char *p = (char *)buf; int done = 0;
  while (done < n) {
    int r = (int)recv((int)fd, p + done, n - done, 0);
    if (r <= 0) {
#ifndef _WIN32
      if (r < 0 && errno == EINTR) continue;
#endif
      return -1;
    }
    done += r;
  }
  return done;
}

/* -------------------------------------------------------------- exports */

typedef struct rmi_binding { char *name; int64_t value; struct rmi_binding *next; } rmi_binding;
typedef struct rmi_export rmi_export;
typedef struct rmi_server {
  int32_t port;
  int32_t fd;
  int32_t is_registry;
  int32_t stop;
  pthread_t tid;
  int32_t started;
  int32_t pad;
  rmi_binding *bindings;
  rmi_export *exports;
  struct rmi_server *next;
} rmi_server;

struct rmi_export {
  int64_t obj;
  int64_t objid;
  int32_t port;
  int32_t is_registry;
  int32_t nifaces;
  int32_t pad;
  char **ifaces;
  rmi_server *srv;
  struct rmi_export *next;
};

typedef struct rmi_handler_state {
  char *host;
  int32_t port;
  int32_t pad;
  int64_t objid;
  int32_t nifaces;
  int32_t pad2;
  char **ifaces;
} rmi_handler_state;

static rmi_server *g_servers;
static rmi_export *g_exports;
static pthread_mutex_t g_rmi_mu = PTHREAD_MUTEX_INITIALIZER;
static int64_t g_next_objid = 10;
static int32_t g_rmi_started = 0;

static rmi_handler_state *rmi_handler_of(int64_t handler) {
  if (!handler) return NULL;
  return *(rmi_handler_state **)((char *)(intptr_t)handler + 8);
}

static int rmi_proxy_handler(int64_t obj, int64_t *handler_out) {
  if (!obj) return 0;
  jc_class *k = jc_class_of(obj);
  int is_proxy = 0;
  for (jc_class *c = k; c; c = c->super) {
    if (c->name && strcmp(c->name, "java/lang/reflect/Proxy") == 0) { is_proxy = 1; break; }
  }
  if (!is_proxy) return 0;
  int64_t h = *(int64_t *)((char *)(intptr_t)obj + 8);
  if (!h) return 0;
  rmi_handler_state *st = rmi_handler_of(h);
  if (!st) return 0;
  if (handler_out) *handler_out = h;
  return 1;
}

static rmi_export *rmi_find_export_unlocked(int64_t obj) {
  for (rmi_export *e = g_exports; e; e = e->next) if (e->obj == obj) return e;
  return NULL;
}
static rmi_export *rmi_find_export_by_id(rmi_server *srv, int64_t objid) {
  for (rmi_export *e = g_exports; e; e = e->next) {
    if (e->objid == objid && (srv == NULL || e->srv == srv)) return e;
  }
  return NULL;
}
static rmi_server *rmi_find_server_port_unlocked(int32_t port) {
  for (rmi_server *s = g_servers; s; s = s->next) if (s->port == port) return s;
  return NULL;
}

static int rmi_remote_ifaces(int64_t obj, char ***out, int *count) {
  jc_class *k = jc_class_of(obj);
  jc_class *remote = jc_class_for_name("java/rmi/Remote");
  char **names = NULL; int n = 0, cap = 0;
  if (!k || !remote) { *out = NULL; *count = 0; return 0; }
  int seen_cap = 0;
  jc_class **seen = NULL;
  /* collect transitive interface list from class & supers */
  for (jc_class *c = k; c; c = c->super) {
    for (int32_t i = 0; i < c->interfaces_count; i++) {
      jc_class *in = (jc_class *)c->interfaces[i];
      if (!in) continue;
      /* BFS through interface supers */
      jc_class **queue = (jc_class **)GC_MALLOC(sizeof(jc_class *) * 64);
      int qh = 0, qt = 0; queue[qt++] = in;
      while (qh < qt) {
        jc_class *cur = queue[qh++];
        int already = 0;
        for (int j = 0; j < seen_cap; j++) if (seen[j] == cur) { already = 1; break; }
        if (already) continue;
        if (seen_cap == 0 || seen_cap % 64 == 0) {
          jc_class **ns = (jc_class **)GC_MALLOC(sizeof(jc_class *) * (size_t)(seen_cap + 64));
          if (seen_cap) memcpy(ns, seen, sizeof(jc_class *) * (size_t)seen_cap);
          seen = ns;
        }
        seen[seen_cap++] = cur;
        if (jc_class_isAssignableFrom(remote, cur)) {
          int dup = 0;
          for (int j = 0; j < n; j++) if (strcmp(names[j], cur->name) == 0) dup = 1;
          if (!dup) {
            if (n == cap) {
              int nc = cap ? cap * 2 : 4;
              char **nn = (char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
              if (n) memcpy(nn, names, sizeof(char *) * (size_t)n);
              names = nn; cap = nc;
            }
            names[n++] = rm_dup(cur->name);
          }
        }
        for (int32_t j = 0; j < cur->interfaces_count && qt < 64; j++) {
          jc_class *sup = (jc_class *)cur->interfaces[j];
          if (sup) queue[qt++] = sup;
        }
      }
    }
  }
  if (n == 0 && jc_class_isAssignableFrom(remote, k)) {
    names = (char **)GC_MALLOC(sizeof(char *));
    names[0] = rm_dup("java/rmi/Remote"); n = 1;
  }
  *out = names; *count = n;
  return n;
}

/* -------------------------------------------------- Java serialization glue */

typedef struct ser_ctx { int64_t obj; int64_t oos; int64_t baos; } ser_ctx;
static int64_t rmi_ser_do(void *vp) {
  ser_ctx *c = (ser_ctx *)vp;
  jc_ser_write_object(c->oos, c->obj);
  return jc_baos_toByteArray(c->baos);
}
static int64_t rmi_serialize_obj(int64_t obj, int64_t *exc_out) {
  int64_t baos = rm_new("java/io/ByteArrayOutputStream");
  jc_baos_init(baos);
  int64_t oos = rm_new("java/io/ObjectOutputStream");
  jc_ser_write_init(oos, baos);
  ser_ctx c = {obj, oos, baos};
  int64_t arr = 0, exc = 0;
  int rc = jc_catch_java_call(rmi_ser_do, &c, &arr, &exc);
  if (exc_out) *exc_out = exc;
  if (rc != 0) return 0;
  return arr;
}

typedef struct deser_ctx { int64_t ois; } deser_ctx;
static int64_t rmi_deser_do(void *vp) {
  deser_ctx *c = (deser_ctx *)vp;
  return jc_ser_read_object(c->ois);
}
static int64_t rmi_deserialize_bytes(const uint8_t *data, int len, int64_t *exc_out) {
  jc_class *ak = jc_class_for_name("[B");
  jc_array *a = (jc_array *)jc_newarray(ak, len, 1);
  if (len > 0) memcpy(a->data, data, (size_t)len);
  int64_t bais = rm_new("java/io/ByteArrayInputStream");
  jc_bais_init(bais, (int64_t)(intptr_t)a, 0, len);
  int64_t ois = rm_new("java/io/ObjectInputStream");
  jc_ser_read_init(ois, bais);
  deser_ctx c = {ois};
  int64_t out = 0, exc = 0;
  int rc = jc_catch_java_call(rmi_deser_do, &c, &out, &exc);
  if (exc_out) *exc_out = exc;
  if (rc != 0) return 0;
  return out;
}

/* ------------------------------------------------------------ proxy/wire */

static int64_t rmi_make_proxy(const char *host, int port, int64_t objid,
                              char **ifaces, int nifaces);

static void rmi_wire_put(rb *b, int64_t obj) {
  if (obj == 0) { rb_u8(b, 0); return; }
  if (rmi_proxy_handler(obj, NULL)) {
    int64_t h = *(int64_t *)((char *)(intptr_t)obj + 8);
    rmi_handler_state *st = rmi_handler_of(h);
    rb_u8(b, 1); rb_str(b, st->host); rb_u32(b, (uint32_t)st->port); rb_u64(b, (uint64_t)st->objid);
    rb_u16(b, (uint32_t)st->nifaces);
    for (int i = 0; i < st->nifaces; i++) rb_str(b, st->ifaces[i]);
    return;
  }
  pthread_mutex_lock(&g_rmi_mu);
  rmi_export *e = rmi_find_export_unlocked(obj);
  pthread_mutex_unlock(&g_rmi_mu);
  if (e != NULL) {
    const char *host = "127.0.0.1";
    int64_t hv = jc_system_getProperty(rm_str("java.rmi.server.hostname"));
    char *hstr = hv ? rm_utf8(hv) : NULL;
    if (hstr && *hstr) host = hstr;
    rb_u8(b, 1); rb_str(b, host); rb_u32(b, (uint32_t)e->port); rb_u64(b, (uint64_t)e->objid);
    rb_u16(b, (uint32_t)e->nifaces);
    for (int i = 0; i < e->nifaces; i++) rb_str(b, e->ifaces[i]);
    return;
  }
  /* Builtin throwables are not registered with serialization metadata. */
  if (rm_class_is(obj, "java/lang/Throwable") || rm_class_is(obj, "java/lang/Exception")) {
    jc_class *k = jc_class_of(obj);
    if (k && k->cp == NULL) {
      rb_u8(b, 3);
      char name[512];
      const char *src = k->name ? k->name : "java/lang/Throwable";
      size_t n = 0;
      for (; src[n] && n + 1 < sizeof name; n++) name[n] = src[n] == '/' ? '.' : src[n];
      name[n] = 0;
      rb_str(b, name);
      int64_t msg = jc_throwable_getMessage(obj);
      rb_str(b, msg ? rm_utf8(msg) : "");
      return;
    }
  }
  int64_t exc = 0;
  int64_t arr = rmi_serialize_obj(obj, &exc);
  if (arr == 0) {
    /* If serialization failed, propagate a MarshalException through a custom
       marker kind 3 only for throwable objects, otherwise write null. */
    if (exc) jc_throw(exc);
    rm_throw("java/rmi/MarshalException", "failed to marshal argument");
    rb_u8(b, 0);
    return;
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  rb_u8(b, 2); rb_u32(b, (uint32_t)a->length);
  rb_put(b, a->data, a->length);
}

static int64_t rmi_wire_get(rb *in) {
  uint32_t kind = 0;
  if (!rb_get_u8(in, &kind)) rm_throw("java/rmi/UnmarshalException", "truncated wire value");
  if (kind == 0) return 0;
  if (kind == 1) {
    char *host = rb_get_str(in); uint32_t port = 0, nif = 0; uint64_t objid = 0;
    if (!host || !rb_get_u32(in, &port) || !rb_get_u64(in, &objid) || !rb_get_u16(in, &nif))
      rm_throw("java/rmi/UnmarshalException", "bad remote reference");
    char **ifs = NULL;
    if (nif > 0) {
      ifs = (char **)GC_MALLOC(sizeof(char *) * (size_t)nif);
      for (uint32_t i = 0; i < nif; i++) {
        ifs[i] = rb_get_str(in);
        if (!ifs[i]) rm_throw("java/rmi/UnmarshalException", "bad interface name");
      }
    }
    return rmi_make_proxy(host, (int)port, (int64_t)objid, ifs, (int)nif);
  }
  if (kind == 2) {
    int len = 0; uint8_t *data = rb_get_bytes(in, &len);
    if (!data) rm_throw("java/rmi/UnmarshalException", "truncated serialized data");
    int64_t exc = 0;
    int64_t obj = rmi_deserialize_bytes(data, len, &exc);
    if (exc) jc_throw(exc);
    return obj;
  }
  if (kind == 3) {
    char *cls = rb_get_str(in); char *msg = rb_get_str(in);
    if (!cls) rm_throw("java/rmi/UnmarshalException", "bad exception");
    char internal[512]; size_t n = 0;
    for (const char *p = cls; *p && n + 1 < sizeof internal; p++) internal[n++] = *p == '.' ? '/' : *p;
    internal[n] = 0;
    jc_class *k = jc_class_for_name(internal);
    if (!k) k = jc_class_for_name("java/rmi/RemoteException");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    jc_throwable_init(o, msg ? rm_str(msg) : 0);
    return o;
  }
  rm_throw("java/rmi/UnmarshalException", "unknown wire value kind");
  return 0;
}

static void rmi_wire_put_exception(rb *b, int64_t exc) {
  if (exc == 0) { rb_u8(b, 0); return; }
  jc_class *k = jc_class_of(exc);
  rb_u8(b, 3);
  char name[512]; size_t n = 0;
  const char *src = k && k->name ? k->name : "java/lang/RuntimeException";
  for (const char *p = src; *p && n + 1 < sizeof name; p++) name[n++] = *p == '/' ? '.' : *p;
  name[n] = 0;
  rb_str(b, name);
  int64_t msg = jc_throwable_getMessage(exc);
  rb_str(b, msg ? rm_utf8(msg) : "");
}

static int64_t rmi_make_handler(const char *host, int port, int64_t objid, char **ifaces, int n) {
  int64_t h = rm_new("jc/RmiHandler");
  rmi_handler_state *st = (rmi_handler_state *)GC_MALLOC(sizeof(rmi_handler_state));
  memset(st, 0, sizeof *st);
  st->host = rm_dup(host ? host : "localhost");
  st->port = port;
  st->objid = objid;
  st->nifaces = n;
  if (n > 0) {
    st->ifaces = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
    for (int i = 0; i < n; i++) st->ifaces[i] = rm_dup(ifaces[i]);
  }
  *(rmi_handler_state **)((char *)(intptr_t)h + 8) = st;
  return h;
}

static int64_t rmi_make_proxy(const char *host, int port, int64_t objid, char **ifaces, int n) {
  if (n <= 0) {
    ifaces = (char **)GC_MALLOC(sizeof(char *));
    ifaces[0] = rm_dup("java/rmi/Remote"); n = 1;
  }
  int64_t h = rmi_make_handler(host, port, objid, ifaces, n);
  jc_class *cak = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *arr = (jc_array *)jc_newarray(cak, n, 8);
  for (int i = 0; i < n; i++) {
    jc_class *iface = jc_class_for_name(ifaces[i]);
    if (!iface) iface = jc_class_for_name("java/rmi/Remote");
    ((int64_t *)(arr->data))[i] = (int64_t)(intptr_t)iface;
  }
  int64_t loader = jc_classloader_getSystem();
  return jc_proxy_new_instance(loader, (int64_t)(intptr_t)arr, h);
}

/* -------------------------------------------------------------- networking */

static int rmi_listen(int32_t port, int32_t *actual_port) {
  struct sockaddr_in sa;
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_addr.s_addr = htonl(INADDR_ANY);
  sa.sin_port = htons((uint16_t)port);
  int fd = (int)socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
  if (bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0) { RMI_SOCK_CLOSE(fd); return -1; }
  if (listen(fd, 64) != 0) { RMI_SOCK_CLOSE(fd); return -1; }
  socklen_t sl = sizeof sa;
  if (getsockname(fd, (struct sockaddr *)&sa, &sl) == 0 && actual_port)
    *actual_port = ntohs(sa.sin_port);
  return fd;
}

static int rmi_client_connect(const char *host, int port) {
  int fd = jc_net_connect(host && *host ? host : "localhost", port);
  if (fd < 0) rm_throw("java/rmi/ConnectException", "connection refused");
  return fd;
}

static int rmi_send_frame(int fd, rb *payload) {
  uint8_t hdr[4] = {(uint8_t)(payload->len >> 24), (uint8_t)(payload->len >> 16),
                    (uint8_t)(payload->len >> 8), (uint8_t)payload->len};
  if (rm_write_all(fd, hdr, 4) < 0) return -1;
  if (rm_write_all(fd, payload->p, payload->len) < 0) return -1;
  return 0;
}
static int rmi_recv_frame(int fd, rb *out) {
  uint8_t hdr[4];
  if (rm_read_all(fd, hdr, 4) < 0) return -1;
  int len = ((int)hdr[0] << 24) | ((int)hdr[1] << 16) | ((int)hdr[2] << 8) | hdr[3];
  if (len < 0 || len > 64 * 1024 * 1024) return -1;
  uint8_t *p = (uint8_t *)GC_MALLOC((size_t)len + 1);
  if (len > 0 && rm_read_all(fd, p, len) < 0) return -1;
  out->p = p; out->len = len; out->cap = len; out->pos = 0;
  return 0;
}

static void rmi_write_req(rb *b, int64_t objid, const char *iface, const char *name,
                          const char *desc, int64_t argsArr) {
  rb_u8(b, 1);
  rb_u64(b, (uint64_t)objid);
  rb_str(b, iface ? iface : "");
  rb_str(b, name ? name : "");
  rb_str(b, desc ? desc : "");
  int32_t argc = 0; int64_t *slots = NULL;
  if (argsArr) {
    jc_array *a = (jc_array *)(intptr_t)argsArr;
    argc = a->length; slots = (int64_t *)(a->data);
  }
  rb_u32(b, (uint32_t)argc);
  for (int32_t i = 0; i < argc; i++) rmi_wire_put(b, slots[i]);
}

static int64_t rmi_client_call(const char *host, int port, int64_t objid, const char *iface,
                               const char *name, const char *desc, int64_t argsArr) {
  rb req = {0};
  rmi_write_req(&req, objid, iface, name, desc, argsArr);
  int fd = rmi_client_connect(host, port);
  if (rmi_send_frame(fd, &req) < 0) { RMI_SOCK_CLOSE(fd); rm_throw("java/rmi/ConnectIOException", "request write failed"); }
  rb resp = {0};
  if (rmi_recv_frame(fd, &resp) < 0) { RMI_SOCK_CLOSE(fd); rm_throw("java/rmi/ConnectIOException", "response read failed"); }
  RMI_SOCK_CLOSE(fd);
  uint32_t status = 0;
  if (!rb_get_u8(&resp, &status)) rm_throw("java/rmi/UnmarshalException", "truncated response");
  int64_t out = rmi_wire_get(&resp);
  if (status != 0) jc_throw(out ? out : rm_exc_new("java/rmi/RemoteException", "remote exception", 0));
  return out;
}

/* -------------------------------------------------------- server handling */

typedef struct rmi_conn_ctx { rmi_server *srv; int32_t fd; } rmi_conn_ctx;
typedef struct rmi_req_ctx { rmi_server *srv; rb in; rb out; } rmi_req_ctx;

static int rmi_thread_create(pthread_t *tid, void *(*fn)(void *), void *arg) {
#ifndef JC_NO_GC
  return GC_pthread_create(tid, NULL, fn, arg);
#else
  return pthread_create(tid, NULL, fn, arg);
#endif
}

static int64_t rmi_invoke_cb(void *vp) {
  int64_t *a = (int64_t *)vp;
  return jc_reflect_method_invoke_caller(a[0], a[1], a[2], NULL);
}

static void rmi_set_exc_response(rmi_req_ctx *c, int64_t exc) {
  c->out.len = 0;
  rb_u8(&c->out, 1);
  rmi_wire_put_exception(&c->out, exc);
}

static int64_t rmi_reg_binding_find(rmi_server *srv, const char *name, rmi_binding ***prev_out) {
  rmi_binding **pp = &srv->bindings;
  while (*pp) {
    if (strcmp((*pp)->name, name) == 0) {
      if (prev_out) *prev_out = pp;
      return (*pp)->value;
    }
    pp = &(*pp)->next;
  }
  if (prev_out) *prev_out = pp;
  return 0;
}

static int64_t rmi_handle_req(void *vp) {
  rmi_req_ctx *c = (rmi_req_ctx *)vp;
  uint32_t type = 0;
  if (!rb_get_u8(&c->in, &type) || type != 1) {
    rm_throw("java/rmi/UnmarshalException", "bad request type");
    return 0;
  }
  uint64_t objid = 0;
  if (!rb_get_u64(&c->in, &objid)) { rm_throw("java/rmi/UnmarshalException", "missing object id"); return 0; }
  char *iface = rb_get_str(&c->in);
  char *name = rb_get_str(&c->in);
  char *desc = rb_get_str(&c->in);
  uint32_t argc = 0;
  if (!iface || !name || !desc || !rb_get_u32(&c->in, &argc)) {
    rm_throw("java/rmi/UnmarshalException", "bad call header");
    return 0;
  }
  jc_class *oak = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *arr = (jc_array *)jc_newarray(oak, (int32_t)argc, 8);
  for (uint32_t i = 0; i < argc; i++) {
    ((int64_t *)(arr->data))[i] = rmi_wire_get(&c->in);
  }
  int64_t argsArr = (int64_t)(intptr_t)arr;

  if (objid == 0 && c->srv->is_registry) {
    /* Registry methods */
    int64_t args0 = argc > 0 ? ((int64_t *)(arr->data))[0] : 0;
    int64_t args1 = argc > 1 ? ((int64_t *)(arr->data))[1] : 0;
    char *bname = args0 ? rm_utf8(args0) : rm_dup("");
    if (strcmp(name, "lookup") == 0) {
      pthread_mutex_lock(&g_rmi_mu);
      int64_t val = rmi_reg_binding_find(c->srv, bname, NULL);
      pthread_mutex_unlock(&g_rmi_mu);
      if (val == 0) {
        rmi_set_exc_response(c, rm_exc_new("java/rmi/NotBoundException", bname, 0));
        return 0;
      }
      rb_u8(&c->out, 0); rmi_wire_put(&c->out, val); return 0;
    }
    if (strcmp(name, "bind") == 0 || strcmp(name, "rebind") == 0) {
      int rebind = strcmp(name, "rebind") == 0;
      pthread_mutex_lock(&g_rmi_mu);
      rmi_binding **pp = NULL;
      int64_t existing = rmi_reg_binding_find(c->srv, bname, &pp);
      if (existing != 0 && !rebind) {
        pthread_mutex_unlock(&g_rmi_mu);
        rmi_set_exc_response(c, rm_exc_new("java/rmi/AlreadyBoundException", bname, 0));
        return 0;
      }
      if (existing != 0 && pp) {
        (*pp)->value = args1;
      } else {
        rmi_binding *nb = (rmi_binding *)GC_MALLOC(sizeof(rmi_binding));
        nb->name = rm_dup(bname); nb->value = args1; nb->next = c->srv->bindings;
        c->srv->bindings = nb;
      }
      pthread_mutex_unlock(&g_rmi_mu);
      rb_u8(&c->out, 0); rb_u8(&c->out, 0); return 0;
    }
    if (strcmp(name, "unbind") == 0) {
      pthread_mutex_lock(&g_rmi_mu);
      rmi_binding **pp = NULL;
      int64_t existing = rmi_reg_binding_find(c->srv, bname, &pp);
      if (existing == 0) {
        pthread_mutex_unlock(&g_rmi_mu);
        rmi_set_exc_response(c, rm_exc_new("java/rmi/NotBoundException", bname, 0));
        return 0;
      }
      if (pp) *pp = (*pp)->next;
      pthread_mutex_unlock(&g_rmi_mu);
      rb_u8(&c->out, 0); rb_u8(&c->out, 0); return 0;
    }
    if (strcmp(name, "list") == 0) {
      int count = 0;
      pthread_mutex_lock(&g_rmi_mu);
      for (rmi_binding *b = c->srv->bindings; b; b = b->next) count++;
      jc_class *sak = jc_class_for_name("[Ljava/lang/String;");
      jc_array *names = (jc_array *)jc_newarray(sak, count, 8);
      int i = 0;
      for (rmi_binding *b = c->srv->bindings; b; b = b->next)
        ((int64_t *)(names->data))[i++] = rm_str(b->name);
      pthread_mutex_unlock(&g_rmi_mu);
      rb_u8(&c->out, 0); rmi_wire_put(&c->out, (int64_t)(intptr_t)names); return 0;
    }
    rmi_set_exc_response(c, rm_exc_new("java/rmi/UnmarshalException", "unknown registry method", 0));
    return 0;
  }

  rmi_export *ex = rmi_find_export_by_id(c->srv, (int64_t)objid);
  if (!ex) {
    rmi_set_exc_response(c, rm_exc_new("java/rmi/NoSuchObjectException", "object not exported", 0));
    return 0;
  }
  if (jc_jmx_rmi_dispatch_supported(ex->obj)) {
    int64_t result = jc_jmx_rmi_dispatch(ex->obj, name, desc, argsArr);
    rb_u8(&c->out, 0);
    rmi_wire_put(&c->out, result);
    return 0;
  }
  int64_t method = 0;
  jc_class *ok = jc_class_of(ex->obj);
  if (ok) method = jc_reflect_method_member(ok, name, desc);
  if (!method) {
    char internal[512]; size_t n = 0;
    for (const char *p = iface; *p && n + 1 < sizeof internal; p++) internal[n++] = *p == '.' ? '/' : *p;
    internal[n] = 0;
    jc_class *ik = jc_class_for_name(internal);
    if (ik) method = jc_reflect_method_member(ik, name, desc);
  }
  if (!method) {
    char msg[600]; snprintf(msg, sizeof msg, "method not found: %s%s", name, desc);
    rmi_set_exc_response(c, rm_exc_new("java/rmi/NoSuchMethodException", msg, 0));
    return 0;
  }
  int64_t invargs[3] = {method, ex->obj, argsArr};
  int64_t result = 0, exc = 0;
  int rc = jc_catch_java_call(rmi_invoke_cb, invargs, &result, &exc);
  if (rc != 0) {
    rmi_set_exc_response(c, exc ? exc : rm_exc_new("java/rmi/ServerException", "remote invocation failed", 0));
    return 0;
  }
  rb_u8(&c->out, 0);
  rmi_wire_put(&c->out, result);
  return 0;
}

static void *rmi_worker(void *arg) {
  rmi_conn_ctx *cc = (rmi_conn_ctx *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_register_worker("RMI");
  rb req = {0};
  if (rmi_recv_frame(cc->fd, &req) == 0) {
    rmi_req_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.srv = cc->srv;
    ctx.in = req;
    int64_t dummy = 0, exc = 0;
    int rc = jc_catch_java_call(rmi_handle_req, &ctx, &dummy, &exc);
    if (rc != 0) {
      if (ctx.out.p == NULL) { ctx.out.len = 0; }
      rmi_set_exc_response(&ctx, exc ? exc : rm_exc_new("java/rmi/UnmarshalException", "request failed", 0));
    }
    rmi_send_frame(cc->fd, &ctx.out);
  }
  RMI_SOCK_CLOSE(cc->fd);
  jc_thread_worker_exit();
  jc_safepoint_unregister_current();
  return NULL;
}

static void *rmi_listener(void *arg) {
  rmi_server *srv = (rmi_server *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_register_worker("RMI-listener");
  while (!srv->stop) {
    struct sockaddr_in ca; socklen_t cl = sizeof ca;
    int cfd = (int)accept((int)srv->fd, (struct sockaddr *)&ca, &cl);
    if (cfd < 0) {
      if (srv->stop) break;
#ifndef _WIN32
      if (errno == EINTR) continue;
#endif
      continue;
    }
    rmi_conn_ctx *cc = (rmi_conn_ctx *)GC_MALLOC(sizeof(rmi_conn_ctx));
    cc->srv = srv; cc->fd = cfd;
    pthread_t tid;
    if (rmi_thread_create(&tid, rmi_worker, cc) == 0) pthread_detach(tid);
    else RMI_SOCK_CLOSE(cfd);
  }
  jc_safepoint_unregister_current();
  return NULL;
}

static rmi_server *rmi_ensure_server(int32_t port, int is_registry, int *assigned_port) {
  pthread_mutex_lock(&g_rmi_mu);
  rmi_server *srv = port > 0 ? rmi_find_server_port_unlocked(port) : NULL;
  if (srv) {
    if (is_registry) srv->is_registry = 1;
    if (assigned_port) *assigned_port = srv->port;
    pthread_mutex_unlock(&g_rmi_mu);
    return srv;
  }
  int32_t actual = port;
  int fd = rmi_listen(port, &actual);
  if (fd < 0) {
    pthread_mutex_unlock(&g_rmi_mu);
    rm_throw("java/rmi/server/ExportException", "unable to bind RMI port");
    return NULL;
  }
  srv = (rmi_server *)GC_MALLOC(sizeof(rmi_server));
  memset(srv, 0, sizeof *srv);
  srv->port = actual; srv->fd = fd; srv->is_registry = is_registry ? 1 : 0;
  srv->next = g_servers; g_servers = srv;
  if (assigned_port) *assigned_port = actual;
  pthread_mutex_unlock(&g_rmi_mu);
  if (rmi_thread_create(&srv->tid, rmi_listener, srv) != 0) {
    rm_throw("java/rmi/server/ExportException", "unable to start RMI listener");
    return NULL;
  }
  srv->started = 1;
  return srv;
}

static rmi_export *rmi_export_object_named(int64_t obj, int32_t port, int is_registry,
                                           int64_t fixed_objid, char **fixed_ifaces, int fixed_n) {
  if (obj == 0) jc_throw_null();
  pthread_mutex_lock(&g_rmi_mu);
  rmi_export *existing = rmi_find_export_unlocked(obj);
  pthread_mutex_unlock(&g_rmi_mu);
  if (existing) return existing;
  char **ifaces = NULL; int nif = 0;
  if (fixed_ifaces && fixed_n > 0) {
    ifaces = fixed_ifaces; nif = fixed_n;
  } else {
    rmi_remote_ifaces(obj, &ifaces, &nif);
  }
  int actual = 0;
  rmi_server *srv = rmi_ensure_server(port, is_registry, &actual);
  rmi_export *e = (rmi_export *)GC_MALLOC(sizeof(rmi_export));
  memset(e, 0, sizeof *e);
  e->obj = obj; e->port = actual; e->srv = srv; e->is_registry = is_registry ? 1 : 0;
  e->nifaces = nif;
  if (nif > 0) {
    e->ifaces = (char **)GC_MALLOC(sizeof(char *) * (size_t)nif);
    for (int i = 0; i < nif; i++) e->ifaces[i] = rm_dup(ifaces[i]);
  }
  pthread_mutex_lock(&g_rmi_mu);
  e->objid = fixed_objid > 0 ? fixed_objid : (g_next_objid++);
  e->next = g_exports; g_exports = e;
  pthread_mutex_unlock(&g_rmi_mu);
  return e;
}

static rmi_export *rmi_export_object(int64_t obj, int32_t port, int is_registry, int64_t fixed_objid) {
  return rmi_export_object_named(obj, port, is_registry, fixed_objid, NULL, 0);
}

int64_t jc_rmi_jmx_export(int64_t obj, int32_t port, const char *iface, const char *host,
                          int64_t *out_port, int64_t *out_objid) {
  if (!iface) iface = "java/rmi/Remote";
  char *ifs[1] = {(char *)iface};
  rmi_export *e = rmi_export_object_named(obj, port, 0, 0, ifs, 1);
  if (out_port) *out_port = e->port;
  if (out_objid) *out_objid = e->objid;
  return rmi_make_proxy(host && *host ? host : "127.0.0.1", e->port, e->objid, ifs, 1);
}

int64_t jc_rmi_jmx_proxy(const char *host, int port, int64_t objid, const char *iface) {
  if (!iface) iface = "java/rmi/Remote";
  char *ifs[1] = {(char *)iface};
  return rmi_make_proxy(host && *host ? host : "127.0.0.1", port, objid, ifs, 1);
}

int64_t jc_rmi_proxy_call(int64_t proxy, const char *iface, const char *name,
                          const char *desc, int64_t argsArr) {
  int64_t h = 0;
  if (!rmi_proxy_handler(proxy, &h)) rm_throw("java/rmi/MarshalException", "invalid remote reference");
  rmi_handler_state *st = rmi_handler_of(h);
  if (!st) rm_throw("java/rmi/MarshalException", "invalid remote handler");
  return rmi_client_call(st->host, st->port, st->objid, iface, name, desc, argsArr);
}

/* ---------------------------------------------------------- registry API */

static int64_t rmi_arg_array(const int64_t *vals, int n) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  for (int i = 0; i < n; i++) ((int64_t *)(a->data))[i] = vals[i];
  return (int64_t)(intptr_t)a;
}

static int64_t rmi_registry_call(const char *host, int port, const char *name,
                                 const char *desc, const int64_t *vals, int nargs) {
  int64_t args = rmi_arg_array(vals, nargs);
  return rmi_client_call(host, port, 0, "java/rmi/registry/Registry", name, desc, args);
}

int64_t jc_rmi_registry_lookup_host(const char *host, int port, const char *name) {
  int64_t v = rm_str(name ? name : "");
  return rmi_registry_call(host, port, "lookup", "(Ljava/lang/String;)Ljava/rmi/Remote;", &v, 1);
}
void jc_rmi_registry_bind_host(const char *host, int port, const char *name, int64_t obj, int rebind) {
  int64_t vals[2] = {rm_str(name ? name : ""), obj};
  rmi_registry_call(host, port, rebind ? "rebind" : "bind",
                    "(Ljava/lang/String;Ljava/rmi/Remote;)V", vals, 2);
}
void jc_rmi_registry_unbind_host(const char *host, int port, const char *name) {
  int64_t v = rm_str(name ? name : "");
  rmi_registry_call(host, port, "unbind", "(Ljava/lang/String;)V", &v, 1);
}
int64_t jc_rmi_registry_list_host(const char *host, int port) {
  return rmi_registry_call(host, port, "list", "()[Ljava/lang/String;", NULL, 0);
}

static int64_t rmi_registry_proxy(const char *host, int port) {
  char *ifs[1] = {"java/rmi/registry/Registry"};
  return rmi_make_proxy(host && *host ? host : "127.0.0.1", port, 0, ifs, 1);
}

int64_t jc_rmi_locatereg_create(int32_t port) {
  int actual = 0;
  rmi_ensure_server(port, 1, &actual);
  return rmi_registry_proxy("127.0.0.1", actual);
}
int64_t jc_rmi_locatereg_create_factories(int32_t port, int64_t csf, int64_t ssf) {
  (void)csf; (void)ssf;
  return jc_rmi_locatereg_create(port);
}
int64_t jc_rmi_locatereg_get_default(void) { return rmi_registry_proxy("127.0.0.1", 1099); }
int64_t jc_rmi_locatereg_get_port(int32_t port) {
  return rmi_registry_proxy("127.0.0.1", port > 0 ? port : 1099);
}
int64_t jc_rmi_locatereg_get_host_port(int64_t host, int32_t port) {
  char *h = host ? rm_utf8(host) : rm_dup("localhost");
  return rmi_registry_proxy(h, port > 0 ? port : 1099);
}
int64_t jc_rmi_locatereg_get_host_port_csf(int64_t host, int32_t port, int64_t csf) {
  (void)csf;
  return jc_rmi_locatereg_get_host_port(host, port);
}

static int rmi_parse_naming_url(const char *url, char **host, int *port, char **name) {
  if (!url) rm_throw("java/net/MalformedURLException", "null URL");
  const char *p = url;
  if (strncmp(p, "rmi:", 4) == 0) p += 4;
  if (p[0] == '/' && p[1] == '/') p += 2;
  else {
    /* relative name on local registry */
    *host = rm_dup("localhost"); *port = 1099; *name = rm_dup(url); return 1;
  }
  const char *hs = p;
  if (*p == '[') { p++; while (*p && *p != ']') p++; if (*p == ']') p++; }
  else while (*p && *p != ':' && *p != '/') p++;
  *host = rm_dup_n(hs, (size_t)(p - hs));
  *port = 1099;
  if (*p == ':') {
    p++;
    int v = 0, any = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; any = 1; }
    if (any) *port = v;
  }
  if (*p == '/') p++;
  *name = rm_dup(p);
  return 1;
}

static void rmi_require_name(const char *name) {
  if (!name || !*name) rm_throw("java/net/MalformedURLException", "empty object name");
}

int64_t jc_rmi_naming_lookup(int64_t url) {
  char *host = NULL, *name = NULL; int port = 1099;
  rmi_parse_naming_url(rm_utf8(url), &host, &port, &name);
  rmi_require_name(name);
  return jc_rmi_registry_lookup_host(host, port, name);
}
void jc_rmi_naming_bind(int64_t url, int64_t obj) {
  char *host = NULL, *name = NULL; int port = 1099;
  rmi_parse_naming_url(rm_utf8(url), &host, &port, &name);
  rmi_require_name(name);
  jc_rmi_registry_bind_host(host, port, name, obj, 0);
}
void jc_rmi_naming_rebind(int64_t url, int64_t obj) {
  char *host = NULL, *name = NULL; int port = 1099;
  rmi_parse_naming_url(rm_utf8(url), &host, &port, &name);
  rmi_require_name(name);
  jc_rmi_registry_bind_host(host, port, name, obj, 1);
}
void jc_rmi_naming_unbind(int64_t url) {
  char *host = NULL, *name = NULL; int port = 1099;
  rmi_parse_naming_url(rm_utf8(url), &host, &port, &name);
  rmi_require_name(name);
  jc_rmi_registry_unbind_host(host, port, name);
}
int64_t jc_rmi_naming_list(int64_t url) {
  char *host = NULL, *name = NULL; int port = 1099;
  rmi_parse_naming_url(rm_utf8(url), &host, &port, &name);
  if (name && *name) {
    /* Naming.list takes a registry URL whose path may be empty. */
    const char *u = rm_utf8(url);
    if (!name[0]) { /* handled above */ }
    (void)u;
  }
  return jc_rmi_registry_list_host(host, port);
}

/* -------------------------------------------------------- handler / stubs */

int64_t jc_rmi_handler_invoke(int64_t handler, int64_t proxy, int64_t method, int64_t args) {
  (void)proxy;
  rmi_handler_state *st = rmi_handler_of(handler);
  if (!st) rm_throw("java/rmi/MarshalException", "invalid remote handler");
  const char *name = jc_member_name_c(method);
  const char *desc = jc_member_desc_c(method);
  int64_t mcls = jc_member_class(method);
  const char *iface = "";
  if (mcls) {
    jc_class *k = (jc_class *)(intptr_t)mcls;
    if (k->name) iface = k->name;
  }
  int64_t result = rmi_client_call(st->host, st->port, st->objid, iface, name, desc, args);
  return result ? result : 0;
}

int64_t jc_rmi_export1(int64_t obj) {
  rmi_export *e = rmi_export_object(obj, 0, 0, 0);
  return rmi_make_proxy("127.0.0.1", e->port, e->objid, e->ifaces, e->nifaces);
}
int64_t jc_rmi_export_port(int64_t obj, int32_t port) {
  rmi_export *e = rmi_export_object(obj, port, 0, 0);
  return rmi_make_proxy("127.0.0.1", e->port, e->objid, e->ifaces, e->nifaces);
}
int64_t jc_rmi_export_port_factories(int64_t obj, int32_t port, int64_t csf, int64_t ssf) {
  (void)csf; (void)ssf;
  return jc_rmi_export_port(obj, port);
}
int64_t jc_rmi_export_port_factories_flag(int64_t obj, int32_t port, int64_t csf, int64_t ssf, int32_t flag) {
  (void)csf; (void)ssf; (void)flag;
  return jc_rmi_export_port(obj, port);
}
int64_t jc_rmi_export_factories(int64_t obj, int64_t ssf, int64_t csf) {
  (void)ssf; (void)csf;
  return jc_rmi_export1(obj);
}
int32_t jc_rmi_unexport(int64_t obj, int32_t force) {
  (void)force;
  pthread_mutex_lock(&g_rmi_mu);
  rmi_export **pp = &g_exports;
  int found = 0;
  while (*pp) {
    if ((*pp)->obj == obj) {
      rmi_export *dead = *pp; *pp = dead->next;
      rmi_server *srv = dead->srv;
      int still = 0;
      for (rmi_export *e = g_exports; e; e = e->next) if (e->srv == srv) still = 1;
      if (force && !srv->is_registry && !still) {
        srv->stop = 1;
        RMI_SOCK_CLOSE(srv->fd);
        srv->fd = -1;
      }
      found = 1; break;
    }
    pp = &(*pp)->next;
  }
  pthread_mutex_unlock(&g_rmi_mu);
  return found;
}
void jc_rmi_unexport_void(int64_t obj) { jc_rmi_unexport(obj, 1); }

void jc_rmi_unicast_init(int64_t o) { rmi_export_object(o, 0, 0, 0); }
void jc_rmi_unicast_init_port(int64_t o, int32_t port) { rmi_export_object(o, port, 0, 0); }
void jc_rmi_unicast_init_port_factories(int64_t o, int32_t port, int64_t csf, int64_t ssf) {
  (void)csf; (void)ssf; rmi_export_object(o, port, 0, 0);
}
void jc_rmi_unicast_init_factories(int64_t o, int64_t csf, int64_t ssf) {
  (void)csf; (void)ssf; rmi_export_object(o, 0, 0, 0);
}
int64_t jc_rmi_unicast_clone(int64_t o) { return o; }
int32_t jc_rmi_remoteobject_getPort(int64_t o) {
  pthread_mutex_lock(&g_rmi_mu);
  rmi_export *e = rmi_find_export_unlocked(o);
  int p = e ? e->port : 0;
  pthread_mutex_unlock(&g_rmi_mu);
  return p;
}
int64_t jc_rmi_remoteobject_getRef(int64_t o) { (void)o; return 0; }
int64_t jc_rmi_remoteobject_toStub(int64_t o) {
  pthread_mutex_lock(&g_rmi_mu);
  rmi_export *e = rmi_find_export_unlocked(o);
  int port = e ? e->port : 0; int64_t id = e ? e->objid : 0; int n = e ? e->nifaces : 0;
  char **ifs = e ? e->ifaces : NULL;
  char **copy = NULL;
  if (n > 0) { copy = (char **)GC_MALLOC(sizeof(char *) * (size_t)n); for (int i = 0; i < n; i++) copy[i] = rm_dup(ifs[i]); }
  pthread_mutex_unlock(&g_rmi_mu);
  if (!e) { rm_throw("java/rmi/NoSuchObjectException", "object not exported"); return 0; }
  return rmi_make_proxy("127.0.0.1", port, id, copy, n);
}
int64_t jc_rmi_remoteobject_toStub_static(int64_t o) { return jc_rmi_remoteobject_toStub(o); }
int32_t jc_rmi_remoteobject_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  return jc_obj_equals(a, b);
}
int32_t jc_rmi_remoteobject_hashCode(int64_t o) { return (int32_t)((uint64_t)(uintptr_t)o >> 3); }
int64_t jc_rmi_remoteobject_toString(int64_t o) {
  jc_class *k = jc_class_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, rm_str(k && k->name ? k->name : "java.rmi.server.RemoteObject"));
  jc_sb_append_char(sb, '[');
  jc_sb_append_str(sb, rm_str("remote"));
  jc_sb_append_char(sb, ']');
  return jc_sb_to_string(sb);
}
int32_t jc_rmi_remoteobject_remoteEquals(int64_t o, int64_t ref) { (void)o; (void)ref; return 0; }

static int64_t g_rmi_log;
int64_t jc_rmi_server_getClientHost(void) { return rm_str("127.0.0.1"); }
void jc_rmi_server_setLog(int64_t out) { g_rmi_log = out ? 1 : 0; }
int64_t jc_rmi_server_getLog(void) { return g_rmi_log ? jc_system_out() : 0; }
int64_t jc_rmi_server_getExportException(void) { return 0; }
int32_t jc_rmi_logstream_parseLevel(int64_t s) {
  char *p = s ? rm_utf8(s) : NULL;
  if (!p) return 0;
  if (strcasecmp(p, "SILENT") == 0) return 0;
  if (strcasecmp(p, "BRIEF") == 0) return 10;
  if (strcasecmp(p, "VERBOSE") == 0) return 20;
  return -1;
}
int64_t jc_rmi_logstream_get(void) { return jc_system_out(); }

/* ------------------------------------------------------------- exceptions */

static void rm_exc_init(int64_t o, int64_t msg, int64_t cause, int mode) {
  if (!o) jc_throw_null();
  if (mode == 0) jc_throwable_init(o, msg);
  else if (mode == 2) jc_throwable_init_cause_only(o, cause);
  else jc_throwable_init_cause(o, msg, cause);
  if (rm_class_is(o, "java/rmi/RemoteException")) {
    *(int64_t *)((char *)(intptr_t)o + 40) = cause;
  }
}
void jc_rmi_exc_init0(int64_t o) { rm_exc_init(o, 0, 0, 0); }
void jc_rmi_exc_init_msg(int64_t o, int64_t msg) { rm_exc_init(o, msg, 0, 0); }
void jc_rmi_exc_init_cause(int64_t o, int64_t cause) { rm_exc_init(o, 0, cause, 2); }
void jc_rmi_exc_init_msg_cause(int64_t o, int64_t msg, int64_t cause) { rm_exc_init(o, msg, cause, 1); }
int64_t jc_rmi_remoteexc_getCause(int64_t o) {
  int64_t d = *(int64_t *)((char *)(intptr_t)o + 40);
  return d ? d : jc_throwable_getCause(o);
}
int64_t jc_rmi_remoteexc_getMessage(int64_t o) {
  int64_t m = jc_throwable_getMessage(o);
  if (m) return m;
  int64_t c = jc_rmi_remoteexc_getCause(o);
  if (c) {
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, rm_str("RemoteException occurred in server thread; nested exception is: "));
    jc_sb_append_obj(sb, c);
    return jc_sb_to_string(sb);
  }
  return 0;
}

/* --------------------------------------------------------- ObjID/UID/VMID */

typedef struct rm_objid { int64_t objNum; int32_t space; int32_t pad; } rm_objid;
static rm_objid *rm_objid_of(int64_t o) {
  if (!o) jc_throw_null();
  rm_objid **slot = (rm_objid **)((char *)(intptr_t)o + 8);
  if (!*slot) { rm_objid *x = (rm_objid *)GC_MALLOC(sizeof(rm_objid)); memset(x, 0, sizeof *x); *slot = x; }
  return *slot;
}
void jc_rmi_objid_init_rand(int64_t o) {
  rm_objid *x = rm_objid_of(o);
  x->objNum = (int64_t)(time(NULL) * 1000 + (rand() & 0xFFF));
  x->space = 0;
}
void jc_rmi_objid_init_num(int64_t o, int32_t num) {
  rm_objid *x = rm_objid_of(o); x->objNum = num; x->space = 0;
}
void jc_rmi_objid_init_full(int64_t o, int64_t num, int32_t space) {
  rm_objid *x = rm_objid_of(o); x->objNum = num; x->space = space;
}
int64_t jc_rmi_objid_getObjNum(int64_t o) { return rm_objid_of(o)->objNum; }
int32_t jc_rmi_objid_hashCode(int64_t o) {
  rm_objid *x = rm_objid_of(o); return (int32_t)(x->objNum ^ (x->objNum >> 32));
}
int32_t jc_rmi_objid_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b || !rm_class_is(b, "java/rmi/server/ObjID")) return 0;
  rm_objid *x = rm_objid_of(a), *y = rm_objid_of(b);
  return x->objNum == y->objNum && x->space == y->space;
}
int64_t jc_rmi_objid_toString(int64_t o) {
  rm_objid *x = rm_objid_of(o);
  char buf[128];
  if (x->space == 0) snprintf(buf, sizeof buf, "[%lld]", (long long)x->objNum);
  else snprintf(buf, sizeof buf, "[%lld:%d]", (long long)x->objNum, x->space);
  return rm_str(buf);
}

typedef struct rm_uid { int64_t time; int32_t unique; int32_t count; int64_t pad; } rm_uid;
static int32_t g_uid_unique = 0;
static int32_t g_uid_count = 0;
static rm_uid *rm_uid_of(int64_t o) {
  rm_uid **slot = (rm_uid **)((char *)(intptr_t)o + 8);
  if (!*slot) { rm_uid *x = (rm_uid *)GC_MALLOC(sizeof(rm_uid)); memset(x, 0, sizeof *x); *slot = x; }
  return *slot;
}
void jc_rmi_uid_init(int64_t o) {
  rm_uid *x = rm_uid_of(o);
  x->time = (int64_t)time(NULL) * 1000;
  x->unique = g_uid_unique ? g_uid_unique : (g_uid_unique = (rand() & 0xFFFF) + 1);
  x->count = ++g_uid_count;
}
void jc_rmi_uid_init_short(int64_t o, int32_t unique) {
  rm_uid *x = rm_uid_of(o);
  x->time = (int64_t)time(NULL) * 1000;
  x->unique = unique; x->count = ++g_uid_count;
}
int32_t jc_rmi_uid_hashCode(int64_t o) {
  rm_uid *x = rm_uid_of(o);
  return (int32_t)(x->time ^ (x->time >> 32)) + x->unique + x->count;
}
int32_t jc_rmi_uid_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b || !rm_class_is(b, "java/rmi/server/UID")) return 0;
  rm_uid *x = rm_uid_of(a), *y = rm_uid_of(b);
  return x->time == y->time && x->unique == y->unique && x->count == y->count;
}
int64_t jc_rmi_uid_toString(int64_t o) {
  rm_uid *x = rm_uid_of(o);
  char buf[128];
  snprintf(buf, sizeof buf, "%08x:%08llx:%04x", (unsigned)x->unique,
           (unsigned long long)x->time, (unsigned)(x->count & 0xFFFF));
  return rm_str(buf);
}

typedef struct rm_vmid { int64_t id; int64_t pid; } rm_vmid;
static int64_t g_vmid_seq = 1;
static rm_vmid *rm_vmid_of(int64_t o) {
  if (!o) jc_throw_null();
  rm_vmid **slot = (rm_vmid **)((char *)(intptr_t)o + 8);
  if (!*slot) { rm_vmid *v = (rm_vmid *)GC_MALLOC(sizeof(rm_vmid)); memset(v, 0, sizeof *v); *slot = v; }
  return *slot;
}
void jc_rmi_vmid_init(int64_t o) {
  rm_vmid *v = rm_vmid_of(o);
  v->id = (int64_t)time(NULL) * 1000 + (g_vmid_seq++);
  v->pid = (int64_t)(uintptr_t)&g_vmid_seq;
}
int32_t jc_rmi_vmid_isUnique(int64_t o) { rm_vmid *v = rm_vmid_of(o); return v->id != 0; }
int32_t jc_rmi_vmid_hashCode(int64_t o) {
  if (rm_class_is(o, "java/rmi/dgc/Lease")) {
    int64_t *p = *(int64_t **)((char *)(intptr_t)o + 8);
    if (!p) return 0;
    return (int32_t)(p[0] ^ p[1]);
  }
  if (rm_class_is(o, "java/rmi/dgc/VMID")) {
    rm_vmid *v = rm_vmid_of(o); return (int32_t)(v->id ^ (v->id >> 32));
  }
  return 0;
}
int32_t jc_rmi_vmid_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  if (rm_class_is(a, "java/rmi/dgc/Lease") && rm_class_is(b, "java/rmi/dgc/Lease")) {
    int64_t *x = *(int64_t **)((char *)(intptr_t)a + 8), *y = *(int64_t **)((char *)(intptr_t)b + 8);
    if (!x || !y) return x == y;
    return jc_rmi_vmid_equals(x[0], y[0]) && x[1] == y[1];
  }
  if (!rm_class_is(a, "java/rmi/dgc/VMID") || !rm_class_is(b, "java/rmi/dgc/VMID")) return 0;
  rm_vmid *x = rm_vmid_of(a), *y = rm_vmid_of(b);
  return x->id == y->id && x->pid == y->pid;
}
int64_t jc_rmi_vmid_toString(int64_t o) {
  if (rm_class_is(o, "java/rmi/dgc/Lease")) {
    int64_t *p = *(int64_t **)((char *)(intptr_t)o + 8);
    if (!p) return rm_str("Lease[null,0]");
    int64_t sb = jc_sb_new();
    jc_sb_append_str(sb, rm_str("Lease[")); jc_sb_append_obj(sb, p[0]);
    jc_sb_append_char(sb, ','); jc_sb_append_long(sb, p[1]); jc_sb_append_char(sb, ']');
    return jc_sb_to_string(sb);
  }
  rm_vmid *v = rm_vmid_of(o);
  char buf[128]; snprintf(buf, sizeof buf, "VMID[%lld,%lld]", (long long)v->id, (long long)v->pid);
  return rm_str(buf);
}
void jc_rmi_lease_init(int64_t o, int64_t vmid, int64_t value) {
  int64_t *p = (int64_t *)GC_MALLOC(sizeof(int64_t) * 2);
  p[0] = vmid; p[1] = value;
  *(int64_t **)((char *)(intptr_t)o + 8) = p;
}
int64_t jc_rmi_lease_getVMID(int64_t o) {
  int64_t *p = *(int64_t **)((char *)(intptr_t)o + 8); return p ? p[0] : 0;
}
int64_t jc_rmi_lease_getValue(int64_t o) {
  int64_t *p = *(int64_t **)((char *)(intptr_t)o + 8); return p ? p[1] : 0;
}
int64_t jc_rmi_dgc_dirty(int64_t ids, int64_t seq, int64_t lease) {
  (void)ids; (void)seq;
  if (lease) return lease;
  int64_t vmid = rm_new("java/rmi/dgc/VMID"); jc_rmi_vmid_init(vmid);
  int64_t l = rm_new("java/rmi/dgc/Lease");
  jc_rmi_lease_init(l, vmid, 600000);
  return l;
}
void jc_rmi_dgc_clean(int64_t ids, int64_t seq, int64_t vmid, int32_t strong) {
  (void)ids; (void)seq; (void)vmid; (void)strong;
}

/* --------------------------------------------------------- MarshalledObject */

typedef struct rm_marsh { int64_t bytes; int32_t hash; int32_t pad; } rm_marsh;
static rm_marsh *rm_marsh_of(int64_t o) {
  rm_marsh **slot = (rm_marsh **)((char *)(intptr_t)o + 8);
  if (!*slot) { rm_marsh *m = (rm_marsh *)GC_MALLOC(sizeof(rm_marsh)); memset(m, 0, sizeof *m); *slot = m; }
  return *slot;
}
static void rm_marsh_init(int64_t o, int64_t obj) {
  int64_t exc = 0;
  int64_t arr = rmi_serialize_obj(obj, &exc);
  if (!arr) {
    if (exc) jc_throw(exc);
    rm_throw("java/io/IOException", "failed to marshal object");
    return;
  }
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t h = 1;
  for (int32_t i = 0; i < a->length; i++) h = h * 31 + ((uint8_t *)a->data)[i];
  rm_marsh *m = rm_marsh_of(o);
  m->bytes = arr; m->hash = h;
}
void jc_rmi_marshalled_init(int64_t o, int64_t obj) { rm_marsh_init(o, obj); }
void jc_rmi_marshalled_init_filter(int64_t o, int64_t obj, int64_t filter) { (void)filter; rm_marsh_init(o, obj); }
int64_t jc_rmi_marshalled_get(int64_t o) {
  rm_marsh *m = rm_marsh_of(o);
  if (!m->bytes) return 0;
  jc_array *a = (jc_array *)(intptr_t)m->bytes;
  int64_t exc = 0;
  int64_t obj = rmi_deserialize_bytes((uint8_t *)a->data, a->length, &exc);
  if (exc) jc_throw(exc);
  return obj;
}
int32_t jc_rmi_marshalled_hashCode(int64_t o) { return rm_marsh_of(o)->hash; }
int32_t jc_rmi_marshalled_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b || !rm_class_is(b, "java/rmi/MarshalledObject")) return 0;
  rm_marsh *x = rm_marsh_of(a), *y = rm_marsh_of(b);
  if (!x->bytes || !y->bytes) return x->bytes == y->bytes;
  jc_array *xa = (jc_array *)(intptr_t)x->bytes, *ya = (jc_array *)(intptr_t)y->bytes;
  if (xa->length != ya->length) return 0;
  return memcmp(xa->data, ya->data, (size_t)xa->length) == 0;
}

/* ---------------------------------------------------------- RMIClassLoader */

static int64_t rm_urlclassloader(const char *codebase, int64_t parent, int has_parent) {
  int count = 0;
  const char *p = codebase;
  if (codebase && *codebase) {
    while (*p) {
      while (*p == ' ') p++;
      if (!*p) break;
      while (*p && *p != ' ') p++;
      count++;
    }
  }
  if (count == 0) return has_parent ? parent : jc_classloader_getSystem();
  jc_class *uak = jc_class_for_name("[Ljava/net/URL;");
  jc_array *urls = (jc_array *)jc_newarray(uak, count, 8);
  p = codebase;
  int idx = 0;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    const char *st = p;
    while (*p && *p != ' ') p++;
    char *tok = rm_dup_n(st, (size_t)(p - st));
    int64_t u = rm_new("java/net/URL");
    jc_url_init(u, rm_str(tok));
    ((int64_t *)(urls->data))[idx++] = u;
  }
  int64_t ul = rm_new("java/net/URLClassLoader");
  if (has_parent) jc_urlclassloader_init_parent(ul, (int64_t)(intptr_t)urls, parent);
  else jc_urlclassloader_init(ul, (int64_t)(intptr_t)urls);
  return ul;
}

static int64_t rm_find_class_fast(const char *name) {
  if (!name) return 0;
  char buf[512]; size_t n = 0;
  for (const char *p = name; *p && n + 1 < sizeof buf; p++) buf[n++] = *p == '.' ? '/' : *p;
  buf[n] = 0;
  jc_class *k = jc_class_for_name(buf);
  return k ? (int64_t)(intptr_t)k : 0;
}

static int64_t rm_classloader_load(const char *codebase, const char *name, int64_t parent, int has_parent) {
  if (!name) jc_throw_null();
  int64_t fast = rm_find_class_fast(name);
  if (fast) return fast;
  int64_t loader = rm_urlclassloader(codebase, parent, has_parent);
  return jc_classloader_loadClass(loader, rm_str(name));
}
int64_t jc_rmi_classloader_load1(int64_t name) {
  return rm_classloader_load(NULL, rm_utf8(name), 0, 0);
}
int64_t jc_rmi_classloader_load2(int64_t codebase, int64_t name) {
  return rm_classloader_load(codebase ? rm_utf8(codebase) : NULL, rm_utf8(name), 0, 0);
}
int64_t jc_rmi_classloader_load3(int64_t codebase, int64_t name, int64_t loader) {
  return rm_classloader_load(codebase ? rm_utf8(codebase) : NULL, rm_utf8(name), loader, loader ? 1 : 0);
}
int64_t jc_rmi_classloader_load_url(int64_t urlObj, int64_t name) {
  (void)urlObj;
  return rm_classloader_load(NULL, rm_utf8(name), 0, 0);
}
int64_t jc_rmi_classloader_loadProxy2(int64_t codebase, int64_t ifacesArr, int64_t loader);
int64_t jc_rmi_classloader_loadProxy1(int64_t codebase, int64_t ifacesArr) {
  (void)codebase;
  return jc_rmi_classloader_loadProxy2(codebase, ifacesArr, 0);
}
int64_t jc_rmi_classloader_loadProxy2(int64_t codebase, int64_t ifacesArr, int64_t loader) {
  jc_array *names = (jc_array *)(intptr_t)ifacesArr;
  if (!names) jc_throw_null();
  int64_t ld = rm_urlclassloader(codebase ? rm_utf8(codebase) : NULL, loader, loader ? 1 : 0);
  jc_class *cak = jc_class_for_name("[Ljava/lang/Class;");
  jc_array *classes = (jc_array *)jc_newarray(cak, names->length, 8);
  for (int32_t i = 0; i < names->length; i++) {
    int64_t ns = ((int64_t *)(names->data))[i];
    int64_t c = rm_classloader_load(codebase ? rm_utf8(codebase) : NULL, rm_utf8(ns), ld, 1);
    ((int64_t *)(classes->data))[i] = c;
  }
  return jc_proxy_get_proxy_class(ld, (int64_t)(intptr_t)classes);
}
int64_t jc_rmi_classloader_getClassLoader1(int64_t codebase) {
  if (!codebase) return jc_classloader_getSystem();
  char *cb = rm_utf8(codebase);
  if (!cb || !*cb) return jc_classloader_getSystem();
  return rm_urlclassloader(cb, 0, 0);
}
int64_t jc_rmi_classloader_getClassLoader2(int64_t codebase, int64_t parent) {
  if (!codebase) return parent ? parent : jc_classloader_getSystem();
  char *cb = rm_utf8(codebase);
  if (!cb || !*cb) return parent ? parent : jc_classloader_getSystem();
  return rm_urlclassloader(cb, parent, parent ? 1 : 0);
}
int64_t jc_rmi_classloader_getClassAnnotation(int64_t cls) {
  (void)cls;
  int64_t codebase = jc_system_getProperty(rm_str("java.rmi.server.codebase"));
  return codebase;
}
int64_t jc_rmi_classloader_getSecurityContext(int64_t cls) {
  (void)cls;
  return jc_classloader_getSystem();
}
int64_t jc_rmi_classloader_defaultProvider(void) {
  return rm_new("java/rmi/server/RMIClassLoaderSpi");
}

/* -------------------------------------------------------- socket factories */

static int64_t g_rmi_sockfac;
static int64_t g_rmi_default_sockfac;
int64_t jc_rmi_sockfac_get(void) {
  if (!g_rmi_sockfac) {
    if (!g_rmi_default_sockfac) g_rmi_default_sockfac = rm_new("jc/RmiSocketFactoryImpl");
    return g_rmi_default_sockfac;
  }
  return g_rmi_sockfac;
}
void jc_rmi_sockfac_set(int64_t f) { g_rmi_sockfac = f; }
int64_t jc_rmi_sockfac_default(void) {
  if (!g_rmi_default_sockfac) g_rmi_default_sockfac = rm_new("jc/RmiSocketFactoryImpl");
  return g_rmi_default_sockfac;
}
void jc_rmi_sockfac_init(int64_t o) { (void)o; }
int64_t jc_rmi_sockfac_createSocket(int64_t self, int64_t host, int32_t port) {
  (void)self;
  int64_t s = jc_socket_new();
  jc_socket_init_host(s, host, port);
  return s;
}
int64_t jc_rmi_sockfac_createSocket_static(int64_t host, int32_t port) {
  return jc_rmi_sockfac_createSocket(0, host, port);
}
int64_t jc_rmi_sockfac_createServerSocket(int64_t self, int32_t port) {
  (void)self;
  int64_t s = jc_serversocket_new();
  jc_serversocket_init(s, port, 50);
  return s;
}
int64_t jc_rmi_sockfac_createServerSocket_static(int32_t port) {
  return jc_rmi_sockfac_createServerSocket(0, port);
}

int64_t jc_rmi_narrow(int64_t obj, int64_t cls) {
  if (!obj) return 0;
  if (!cls) jc_throw_null();
  return jc_checkcast(obj, (jc_class *)(intptr_t)cls);
}

void jc_rmi_noop(int64_t o) { (void)o; }
void jc_rmi_noop2(int64_t a, int64_t b) { (void)a; (void)b; }

int64_t jc_rmi_const_string(int32_t id) {
  int n = (int)(sizeof(rmi_strings) / sizeof(rmi_strings[0]));
  if (id < 0 || id >= n) return rm_str("");
  return rm_str(rmi_strings[id]);
}
