/* com.sun.net.httpserver HTTP server implementation for jc programs. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define HS_CLOSE closesocket
typedef SOCKET hs_sock;
#define HS_RECV(fd, buf, n) recv((SOCKET)(fd), (char *)(buf), (int)(n), 0)
#define HS_SEND(fd, buf, n) send((SOCKET)(fd), (const char *)(buf), (int)(n), 0)
#else
#include <sys/socket.h>
#include <unistd.h>
#define HS_CLOSE close
typedef int hs_sock;
#define HS_RECV(fd, buf, n) recv((int)(fd), (buf), (size_t)(n), 0)
#define HS_SEND(fd, buf, n) send((int)(fd), (buf), (size_t)(n), 0)
#endif

static int64_t hs_str(const char *s) {
  return jc_string_from_utf8(s != NULL ? s : "", (int32_t)(s != NULL ? strlen(s) : 0));
}

static char *hs_utf8(int64_t s) {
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

static char *hs_dup(const char *s) {
  if (s == NULL) s = "";
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  memcpy(out, s, n + 1);
  return out;
}

static int32_t hs_ci_eq(const char *a, const char *b) {
  if (a == NULL || b == NULL) return 0;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == 0 && *b == 0;
}

static int32_t hs_ci_starts(const char *s, const char *prefix) {
  if (s == NULL || prefix == NULL) return 0;
  while (*prefix) {
    if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return 0;
    s++;
    prefix++;
  }
  return 1;
}

static void hs_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int32_t hs_extends(jc_class *k, const char *name) {
  for (; k != NULL; k = k->super) {
    if (k->name != NULL && strcmp(k->name, name) == 0) return 1;
  }
  return 0;
}

/* ---------------------------------------------------------------- grow buf */

typedef struct {
  char *data;
  int32_t len;
  int32_t cap;
} hs_buf;

static void hs_buf_reserve(hs_buf *b, int32_t extra) {
  if (b->len + extra <= b->cap) return;
  int32_t cap = b->cap > 0 ? b->cap : 128;
  while (cap < b->len + extra) cap *= 2;
  char *grown = (char *)GC_MALLOC((size_t)cap);
  if (b->len > 0) memcpy(grown, b->data, (size_t)b->len);
  b->data = grown;
  b->cap = cap;
}

static void hs_buf_add(hs_buf *b, const char *s, int32_t n) {
  if (n <= 0) return;
  hs_buf_reserve(b, n);
  memcpy(b->data + b->len, s, (size_t)n);
  b->len += n;
}

static void hs_buf_str(hs_buf *b, const char *s) {
  if (s == NULL) return;
  hs_buf_add(b, s, (int32_t)strlen(s));
}

static void hs_buf_int(hs_buf *b, int64_t v) {
  char tmp[40];
  int n = snprintf(tmp, sizeof tmp, "%lld", (long long)v);
  if (n > 0) hs_buf_add(b, tmp, n);
}

static int64_t hs_buf_string(hs_buf *b) {
  return jc_string_from_utf8(b->data != NULL ? b->data : "", b->len);
}

/* ----------------------------------------------------------------- headers */

typedef struct {
  char *name;
  char *value;
} hs_hdr;

typedef struct {
  hs_hdr *items;
  int32_t count;
  int32_t cap;
} hs_headers;

static hs_headers *hs_headers_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_headers **slot = (hs_headers **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    hs_headers *h = (hs_headers *)GC_MALLOC(sizeof(hs_headers));
    memset(h, 0, sizeof *h);
    *slot = h;
  }
  return *slot;
}

static int64_t hs_new_headers(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/Headers"));
  hs_headers_of(o);
  return o;
}

static void hs_headers_add_raw(hs_headers *h, const char *name, const char *value) {
  if (h->count == h->cap) {
    int32_t cap = h->cap > 0 ? h->cap * 2 : 8;
    hs_hdr *grown = (hs_hdr *)GC_MALLOC(sizeof(hs_hdr) * (size_t)cap);
    if (h->count > 0) memcpy(grown, h->items, sizeof(hs_hdr) * (size_t)h->count);
    h->items = grown;
    h->cap = cap;
  }
  h->items[h->count].name = hs_dup(name);
  h->items[h->count].value = hs_dup(value);
  h->count++;
}

static void hs_headers_remove_raw(hs_headers *h, const char *name) {
  int32_t out = 0;
  for (int32_t i = 0; i < h->count; i++) {
    if (hs_ci_eq(h->items[i].name, name)) continue;
    if (out != i) h->items[out] = h->items[i];
    out++;
  }
  h->count = out;
}

static const char *hs_headers_first_raw(hs_headers *h, const char *name) {
  for (int32_t i = 0; i < h->count; i++) {
    if (hs_ci_eq(h->items[i].name, name)) return h->items[i].value;
  }
  return NULL;
}

static int64_t hs_new_array_list(void) {
  int64_t l = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(l);
  return l;
}

static int64_t hs_new_linked_hash_set(void) {
  int64_t s = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LinkedHashSet"));
  jc_hashset_init(s);
  return s;
}

static int64_t hs_new_linked_hash_map(void) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/LinkedHashMap"));
  jc_map_init(m);
  return m;
}

static int64_t hs_headers_value_list(hs_headers *h, int32_t idx) {
  const char *name = h->items[idx].name;
  int64_t list = hs_new_array_list();
  for (int32_t i = 0; i < h->count; i++) {
    if (hs_ci_eq(h->items[i].name, name)) jc_list_add(list, hs_str(h->items[i].value));
  }
  return list;
}

static int32_t hs_headers_unique_count(hs_headers *h) {
  int32_t count = 0;
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (!seen) count++;
  }
  return count;
}

static int64_t hs_headers_as_map(hs_headers *h) {
  int64_t map = hs_new_linked_hash_map();
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (seen) continue;
    jc_map_put(map, hs_str(h->items[i].name), hs_headers_value_list(h, i));
  }
  return map;
}

void jc_hs_headers_init(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  h->items = NULL;
  h->count = 0;
  h->cap = 0;
}

int64_t jc_hs_headers_getFirst(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  char *n = hs_utf8(name);
  const char *v = hs_headers_first_raw(h, n);
  return v != NULL ? hs_str(v) : 0;
}

void jc_hs_headers_add(int64_t o, int64_t name, int64_t value) {
  if (o == 0 || name == 0 || value == 0) jc_throw_null();
  hs_headers_add_raw(hs_headers_of(o), hs_utf8(name), hs_utf8(value));
}

void jc_hs_headers_set(int64_t o, int64_t name, int64_t value) {
  if (o == 0 || name == 0 || value == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  char *n = hs_utf8(name);
  hs_headers_remove_raw(h, n);
  hs_headers_add_raw(h, n, hs_utf8(value));
}

int64_t jc_hs_headers_get(int64_t o, int64_t key) {
  if (key == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  char *n = hs_utf8(key);
  for (int32_t i = 0; i < h->count; i++) {
    if (hs_ci_eq(h->items[i].name, n)) return hs_headers_value_list(h, i);
  }
  return 0;
}

int64_t jc_hs_headers_put(int64_t o, int64_t key, int64_t value) {
  if (key == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  char *n = hs_utf8(key);
  int64_t old = jc_hs_headers_get(o, key);
  hs_headers_remove_raw(h, n);
  if (value != 0) {
    int32_t sz = jc_list_size(value);
    for (int32_t i = 0; i < sz; i++) {
      int64_t item = jc_list_get(value, i);
      if (item == 0) jc_throw_null();
      hs_headers_add_raw(h, n, hs_utf8(item));
    }
  }
  return old;
}

int64_t jc_hs_headers_remove(int64_t o, int64_t key) {
  if (key == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  char *n = hs_utf8(key);
  int64_t old = jc_hs_headers_get(o, key);
  hs_headers_remove_raw(h, n);
  return old;
}

int32_t jc_hs_headers_size(int64_t o) { return hs_headers_unique_count(hs_headers_of(o)); }
int32_t jc_hs_headers_isEmpty(int64_t o) { return hs_headers_of(o)->count == 0; }

int32_t jc_hs_headers_containsKey(int64_t o, int64_t key) {
  if (key == 0) jc_throw_null();
  return hs_headers_first_raw(hs_headers_of(o), hs_utf8(key)) != NULL;
}

int32_t jc_hs_headers_containsValue(int64_t o, int64_t value) {
  if (value == 0) jc_throw_null();
  hs_headers *h = hs_headers_of(o);
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (seen) continue;
    if (jc_list_equals(hs_headers_value_list(h, i), value)) return 1;
  }
  return 0;
}

int64_t jc_hs_headers_keySet(int64_t o) {
  hs_headers *h = hs_headers_of(o);
  int64_t set = hs_new_linked_hash_set();
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (!seen) jc_set_add(set, hs_str(h->items[i].name));
  }
  return set;
}

int64_t jc_hs_headers_values(int64_t o) {
  hs_headers *h = hs_headers_of(o);
  int64_t list = hs_new_array_list();
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (!seen) jc_list_add(list, hs_headers_value_list(h, i));
  }
  return list;
}

int64_t jc_hs_headers_entrySet(int64_t o) {
  return jc_map_entrySet(hs_headers_as_map(hs_headers_of(o)));
}

void jc_hs_headers_putAll(int64_t o, int64_t other) {
  if (o == 0 || other == 0) jc_throw_null();
  jc_class *ok = jc_class_of(other);
  if (ok != NULL && strcmp(ok->name, "com/sun/net/httpserver/Headers") == 0) {
    hs_headers *src = hs_headers_of(other);
    for (int32_t i = 0; i < src->count; i++)
      hs_headers_add_raw(hs_headers_of(o), src->items[i].name, src->items[i].value);
    return;
  }
  int64_t keys = jc_map_keySet(other);
  int64_t it = jc_coll_iterator(keys);
  while (jc_iter_hasNext(it)) {
    int64_t k = jc_iter_next(it);
    jc_hs_headers_put(o, k, jc_map_get(other, k));
  }
}

void jc_hs_headers_clear(int64_t o) {
  hs_headers *h = hs_headers_of(o);
  h->count = 0;
}

static int32_t hs_headers_same_values(hs_headers *a, const char *name, hs_headers *b) {
  int32_t ia = 0;
  int32_t ib = 0;
  for (;;) {
    while (ia < a->count && !hs_ci_eq(a->items[ia].name, name)) ia++;
    while (ib < b->count && !hs_ci_eq(b->items[ib].name, name)) ib++;
    if (ia == a->count || ib == b->count) return ia == a->count && ib == b->count;
    if (strcmp(a->items[ia].value, b->items[ib].value) != 0) return 0;
    ia++;
    ib++;
  }
}

int32_t jc_hs_headers_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *ok = jc_class_of(other);
  if (ok == NULL || strcmp(ok->name, "com/sun/net/httpserver/Headers") != 0) return 0;
  hs_headers *a = hs_headers_of(o);
  hs_headers *b = hs_headers_of(other);
  if (hs_headers_unique_count(a) != hs_headers_unique_count(b)) return 0;
  for (int32_t i = 0; i < a->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(a->items[j].name, a->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (seen) continue;
    if (hs_headers_first_raw(b, a->items[i].name) == NULL) return 0;
    if (!hs_headers_same_values(a, a->items[i].name, b)) return 0;
  }
  return 1;
}

int32_t jc_hs_headers_hashCode(int64_t o) {
  hs_headers *h = hs_headers_of(o);
  int32_t hash = 0;
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (!seen) hash += (int32_t)strlen(h->items[i].name);
  }
  return hash;
}

int64_t jc_hs_headers_toString(int64_t o) {
  hs_headers *h = hs_headers_of(o);
  hs_buf b = {0};
  hs_buf_str(&b, "{");
  int32_t first = 1;
  for (int32_t i = 0; i < h->count; i++) {
    int32_t seen = 0;
    for (int32_t j = 0; j < i; j++) {
      if (hs_ci_eq(h->items[j].name, h->items[i].name)) {
        seen = 1;
        break;
      }
    }
    if (seen) continue;
    if (!first) hs_buf_str(&b, ", ");
    first = 0;
    hs_buf_str(&b, h->items[i].name);
    hs_buf_str(&b, "=[");
    int32_t vfirst = 1;
    for (int32_t j = i; j < h->count; j++) {
      if (!hs_ci_eq(h->items[j].name, h->items[i].name)) continue;
      if (!vfirst) hs_buf_str(&b, ", ");
      vfirst = 0;
      hs_buf_str(&b, h->items[j].value);
    }
    hs_buf_str(&b, "]");
  }
  hs_buf_str(&b, "}");
  return hs_buf_string(&b);
}

/* ----------------------------------------------------------- HTTP context */

typedef struct hs_context {
  char *path;
  int64_t pathStr;
  int64_t handler;
  int64_t server;
  int64_t filtersList;
  int64_t *filters;
  int32_t filterCount;
  int64_t attributes;
  int64_t authenticator;
  int64_t obj;
  struct hs_context *next;
} hs_context;

typedef struct {
  char *path;
  int64_t handler;
  int64_t serverSocket;
  int64_t address;
  int32_t backlog;
  int64_t executor;
  hs_context *contexts;
  int32_t started;
  int32_t stopped;
  int32_t acceptStarted;
  pthread_t acceptThread;
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int32_t active;
  int64_t httpsConfigurator;
  int32_t isHttps;
} hs_server;

static hs_server *hs_server_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_server **slot = (hs_server **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    hs_server *s = (hs_server *)GC_MALLOC(sizeof(hs_server));
    memset(s, 0, sizeof *s);
    s->path = hs_dup("/");
    pthread_mutex_init(&s->mu, NULL);
    pthread_cond_init(&s->cv, NULL);
    *slot = s;
  }
  return *slot;
}

static hs_context *hs_context_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_context *c = *(hs_context **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

static int64_t hs_context_create(int64_t serverObj, int64_t path, int64_t handler, int64_t filtersArr);

static int64_t hs_server_new(const char *cls, const char *protocol) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name(cls));
  hs_server *s = hs_server_of(o);
  s->path = hs_dup(protocol);
  s->isHttps = hs_ci_eq(protocol, "https");
  return o;
}

static int64_t hs_find_or_create_https(const char *cls) {
  return hs_server_new(cls, "https");
}

static void hs_ensure_bound(hs_server *s) {
  if (s->serverSocket != 0) return;
  hs_throw("java/lang/IllegalStateException", "server not bound");
}

static void hs_bind_server(int64_t serverObj, int64_t addrObj, int32_t backlog) {
  hs_server *s = hs_server_of(serverObj);
  if (s->started) hs_throw("java/lang/IllegalStateException", "server already started");
  if (s->serverSocket != 0) hs_throw("java/io/IOException", "server already bound");
  if (addrObj == 0) jc_throw_null();
  int64_t ss = jc_serversocket_new();
  jc_serversocket_bind(ss, addrObj, backlog > 0 ? backlog : 0);
  s->serverSocket = ss;
  s->backlog = backlog;
  s->address = jc_serversocket_getLocalSocketAddress(ss);
}

int64_t jc_hs_HttpServer_create0(void) { return hs_server_new("com/sun/net/httpserver/HttpServer", "http"); }
int64_t jc_hs_HttpServer_create(int64_t addr, int32_t backlog) {
  int64_t o = hs_server_new("com/sun/net/httpserver/HttpServer", "http");
  hs_bind_server(o, addr, backlog);
  return o;
}
static int64_t hs_create_ctx_server(const char *cls, const char *protocol,
                                    int64_t addr, int32_t backlog, int64_t path,
                                    int64_t handler, int64_t filtersArr) {
  if (handler == 0) jc_throw_null();
  int64_t o = hs_server_new(cls, protocol);
  hs_bind_server(o, addr, backlog);
  hs_context_create(o, path, handler, filtersArr);
  return o;
}
int64_t jc_hs_HttpServer_create_ctx(int64_t addr, int32_t backlog, int64_t path,
                                    int64_t handler, int64_t filtersArr) {
  return hs_create_ctx_server("com/sun/net/httpserver/HttpServer", "http",
                              addr, backlog, path, handler, filtersArr);
}
int64_t jc_hs_HttpsServer_create0(void) { return hs_server_new("com/sun/net/httpserver/HttpsServer", "https"); }
int64_t jc_hs_HttpsServer_create(int64_t addr, int32_t backlog) {
  int64_t o = hs_server_new("com/sun/net/httpserver/HttpsServer", "https");
  hs_bind_server(o, addr, backlog);
  return o;
}
int64_t jc_hs_HttpsServer_create_ctx(int64_t addr, int32_t backlog, int64_t path,
                                     int64_t handler, int64_t filtersArr) {
  return hs_create_ctx_server("com/sun/net/httpserver/HttpsServer", "https",
                              addr, backlog, path, handler, filtersArr);
}

void jc_hs_HttpServer_bind(int64_t o, int64_t addr, int32_t backlog) {
  hs_bind_server(o, addr, backlog);
}

int64_t jc_hs_HttpServer_getAddress(int64_t o) {
  hs_server *s = hs_server_of(o);
  if (s->serverSocket == 0) return 0;
  int64_t a = jc_serversocket_getLocalSocketAddress(s->serverSocket);
  return a != 0 ? a : s->address;
}

int64_t jc_hs_HttpServer_createContext(int64_t o, int64_t path, int64_t handler, int64_t filtersArr) {
  hs_server *s = hs_server_of(o);
  if (path == 0) jc_throw_null();
  char *p = hs_utf8(path);
  if (p[0] != '/') hs_throw("java/lang/IllegalArgumentException", "path must start with /");
  for (hs_context *c = s->contexts; c != NULL; c = c->next) {
    if (strcmp(c->path, p) == 0) hs_throw("java/lang/IllegalArgumentException", "context already exists");
  }
  int64_t ctxObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpContext"));
  hs_context *c = (hs_context *)GC_MALLOC(sizeof(hs_context));
  memset(c, 0, sizeof *c);
  c->path = hs_dup(p);
  c->pathStr = path;
  c->handler = handler;
  c->server = o;
  c->attributes = hs_new_linked_hash_map();
  c->filtersList = hs_new_array_list();
  if (filtersArr != 0) {
    jc_array *arr = (jc_array *)(intptr_t)filtersArr;
    c->filterCount = arr->length;
    if (c->filterCount > 0) {
      c->filters = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)c->filterCount);
      for (int32_t i = 0; i < c->filterCount; i++) {
        c->filters[i] = ((int64_t *)arr->data)[i];
        jc_list_add(c->filtersList, c->filters[i]);
      }
    }
  }
  c->next = s->contexts;
  s->contexts = c;
  c->obj = ctxObj;
  *(hs_context **)((char *)(intptr_t)ctxObj + 8) = c;
  return ctxObj;
}

int64_t jc_hs_HttpServer_createContext_handler(int64_t o, int64_t path, int64_t handler) {
  return jc_hs_HttpServer_createContext(o, path, handler, 0);
}

int64_t jc_hs_HttpServer_createContext_path(int64_t o, int64_t path) {
  return hs_context_create(o, path, 0, 0);
}

void jc_hs_HttpServer_removeContext(int64_t o, int64_t ctx) {
  hs_server *s = hs_server_of(o);
  hs_context *target = ctx != 0 ? hs_context_of(ctx) : NULL;
  hs_context **pp = &s->contexts;
  while (*pp != NULL) {
    if ((target != NULL && *pp == target) || (target == NULL && ctx == 0)) break;
    pp = &(*pp)->next;
  }
  if (*pp == NULL) hs_throw("java/lang/IllegalArgumentException", "context not found");
  *pp = (*pp)->next;
}

void jc_hs_HttpServer_removeContext_path(int64_t o, int64_t path) {
  hs_server *s = hs_server_of(o);
  if (path == 0) jc_throw_null();
  char *p = hs_utf8(path);
  hs_context **pp = &s->contexts;
  while (*pp != NULL) {
    if (strcmp((*pp)->path, p) == 0) break;
    pp = &(*pp)->next;
  }
  if (*pp == NULL) hs_throw("java/lang/IllegalArgumentException", "context not found");
  *pp = (*pp)->next;
}

void jc_hs_HttpServer_setExecutor(int64_t o, int64_t exec) {
  hs_server_of(o)->executor = exec;
}

int64_t jc_hs_HttpServer_getExecutor(int64_t o) { return hs_server_of(o)->executor; }

int64_t jc_hs_HttpsServer_getHttpsConfigurator(int64_t o) {
  return hs_server_of(o)->httpsConfigurator;
}
void jc_hs_HttpsServer_setHttpsConfigurator(int64_t o, int64_t cfg) {
  hs_server_of(o)->httpsConfigurator = cfg;
}

/* ------------------------------------------------------- context methods */

int64_t jc_hs_HttpContext_getPath(int64_t o) { return hs_context_of(o)->pathStr; }
int64_t jc_hs_HttpContext_getHandler(int64_t o) { return hs_context_of(o)->handler; }
void jc_hs_HttpContext_setHandler(int64_t o, int64_t h) { hs_context_of(o)->handler = h; }
int64_t jc_hs_HttpContext_getAttributes(int64_t o) { return hs_context_of(o)->attributes; }
int64_t jc_hs_HttpContext_getServer(int64_t o) { return hs_context_of(o)->server; }
int64_t jc_hs_HttpContext_getFilters(int64_t o) { return hs_context_of(o)->filtersList; }
int64_t jc_hs_HttpContext_setAuthenticator(int64_t o, int64_t auth) {
  hs_context *c = hs_context_of(o);
  int64_t prev = c->authenticator;
  c->authenticator = auth;
  return prev;
}
int64_t jc_hs_HttpContext_getAuthenticator(int64_t o) { return hs_context_of(o)->authenticator; }

/* ----------------------------------------------------------- HTTP exchange */

typedef struct {
  int64_t requestHeaders;
  int64_t responseHeaders;
  int64_t uri;
  int64_t method;
  int64_t protocol;
  int64_t bodyIn;
  int64_t bodyOut;
  int64_t customIn;
  int64_t customOut;
  int64_t context;
  int64_t attributes;
  int64_t principal;
  int64_t remoteAddress;
  int64_t localAddress;
  int64_t socketObj;
  int64_t inStream;
  int64_t outStream;
  int32_t responseState; /* 0 none, 1 fixed, 2 no body, 3 chunked */
  int32_t responseSent;
  int32_t responseCode;
  int64_t responseLength;
  int64_t written;
  int32_t closed;
  int32_t bodyClosed;
} hs_exchange;

static hs_exchange *hs_exchange_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_exchange *e = *(hs_exchange **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}

static int hs_send_all(hs_exchange *e, const char *data, int32_t len);

static void hs_exchange_finish_body(hs_exchange *e) {
  if (e->bodyClosed) return;
  e->bodyClosed = 1;
  if (e->responseState == 3) {
    const char *end = "0\r\n\r\n";
    hs_send_all(e, end, (int32_t)strlen(end));
  }
}

static int hs_send_all(hs_exchange *e, const char *data, int32_t len) {
  if (len <= 0) return 0;
  if (e->outStream == 0) return -1;
  jc_stream_write_bytes(e->outStream, data, len);
  return 0;
}

static void hs_out_write_cb(void *ctx, const void *src, int32_t n) {
  hs_exchange *e = (hs_exchange *)ctx;
  if (e == NULL || n <= 0) return;
  if (!e->responseSent) hs_throw("java/io/IOException", "response headers not sent");
  if (e->responseState == 2) return;
  if (e->responseState == 1) {
    if (e->written + n > e->responseLength)
      hs_throw("java/io/IOException", "response length exceeded");
  }
  if (e->responseState == 3) {
    hs_buf b = {0};
    char tmp[32];
    int k = snprintf(tmp, sizeof tmp, "%x\r\n", (unsigned)n);
    hs_buf_add(&b, tmp, k);
    hs_buf_add(&b, (const char *)src, n);
    hs_buf_add(&b, "\r\n", 2);
    if (hs_send_all(e, b.data, b.len) != 0) hs_throw("java/io/IOException", "send failed");
  } else {
    if (hs_send_all(e, (const char *)src, n) != 0) hs_throw("java/io/IOException", "send failed");
  }
  e->written += n;
}

static void hs_out_flush_cb(void *ctx) { (void)ctx; }

static void hs_out_close_cb(void *ctx) {
  hs_exchange *e = (hs_exchange *)ctx;
  if (e == NULL || e->closed) return;
  hs_exchange_finish_body(e);
}

static const char *hs_reason(int32_t code) {
  switch (code) {
    case 100: return "Continue";
    case 101: return "Switching Protocols";
    case 200: return "OK";
    case 201: return "Created";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 206: return "Partial Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 303: return "See Other";
    case 304: return "Not Modified";
    case 307: return "Temporary Redirect";
    case 308: return "Permanent Redirect";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 409: return "Conflict";
    case 411: return "Length Required";
    case 413: return "Payload Too Large";
    case 415: return "Unsupported Media Type";
    case 429: return "Too Many Requests";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    case 505: return "HTTP Version Not Supported";
    default: return code < 300 ? "OK" : "Error";
  }
}

static void hs_send_response_headers(int64_t exchangeObj, int32_t code, int64_t length) {
  hs_exchange *e = hs_exchange_of(exchangeObj);
  if (e->responseSent) hs_throw("java/io/IOException", "response headers already sent");
  if (code < 100 || code > 599) hs_throw("java/lang/IllegalArgumentException", "invalid response code");
  int chunked = length == 0;
  int noBody = length < 0;
  int32_t state = chunked ? 3 : (noBody ? 2 : 1);
  hs_buf b = {0};
  hs_buf_str(&b, "HTTP/1.1 ");
  hs_buf_int(&b, code);
  hs_buf_str(&b, " ");
  hs_buf_str(&b, hs_reason(code));
  hs_buf_str(&b, "\r\n");
  hs_headers *rh = hs_headers_of(e->responseHeaders);
  for (int32_t i = 0; i < rh->count; i++) {
    const char *name = rh->items[i].name;
    if (hs_ci_eq(name, "Content-Length") || hs_ci_eq(name, "Transfer-Encoding") ||
        hs_ci_eq(name, "Connection"))
      continue;
    hs_buf_str(&b, name);
    hs_buf_str(&b, ": ");
    hs_buf_str(&b, rh->items[i].value);
    hs_buf_str(&b, "\r\n");
  }
  if (chunked) {
    hs_buf_str(&b, "Transfer-Encoding: chunked\r\n");
  } else if (noBody) {
    hs_buf_str(&b, "Content-Length: 0\r\n");
  } else {
    hs_buf_str(&b, "Content-Length: ");
    hs_buf_int(&b, length);
    hs_buf_str(&b, "\r\n");
  }
  hs_buf_str(&b, "Connection: close\r\n\r\n");
  e->responseState = state;
  e->responseLength = length;
  e->responseCode = code;
  e->responseSent = 1;
  if (hs_send_all(e, b.data, b.len) != 0) hs_throw("java/io/IOException", "send failed");
}

void jc_hs_exchange_sendResponseHeaders(int64_t o, int32_t code, int64_t len) {
  hs_send_response_headers(o, code, len);
}

int32_t jc_hs_exchange_getResponseCode(int64_t o) {
  return hs_exchange_of(o)->responseCode;
}

int64_t jc_hs_exchange_getRequestBody(int64_t o) {
  hs_exchange *e = hs_exchange_of(o);
  if (e->customIn != 0) return e->customIn;
  return e->bodyIn;
}

int64_t jc_hs_exchange_getResponseBody(int64_t o) {
  hs_exchange *e = hs_exchange_of(o);
  if (e->customOut != 0) return e->customOut;
  if (e->bodyOut == 0) {
    e->bodyOut = jc_output_stream_callback(e, hs_out_write_cb, hs_out_flush_cb, hs_out_close_cb);
  }
  return e->bodyOut;
}

void jc_hs_exchange_setStreams(int64_t o, int64_t in, int64_t out) {
  hs_exchange *e = hs_exchange_of(o);
  e->customIn = in;
  e->customOut = out;
}

void jc_hs_exchange_close(int64_t o) {
  hs_exchange *e = hs_exchange_of(o);
  if (e->closed) return;
  e->closed = 1;
  hs_exchange_finish_body(e);
  if (e->customOut != 0) jc_os_close(e->customOut);
  else if (e->bodyOut != 0) jc_os_close(e->bodyOut);
  if (e->customIn != 0) jc_is_close(e->customIn);
  int32_t tls = e->socketObj != 0 &&
                hs_extends(jc_class_of(e->socketObj), "javax/net/ssl/SSLSocket");
  if (!tls) {
    if (e->inStream != 0) jc_is_close(e->inStream);
    if (e->outStream != 0) jc_is_close(e->outStream);
  }
  if (e->socketObj != 0) jc_socket_close(e->socketObj);
}

int64_t jc_hs_exchange_getRequestHeaders(int64_t o) { return hs_exchange_of(o)->requestHeaders; }
int64_t jc_hs_exchange_getResponseHeaders(int64_t o) { return hs_exchange_of(o)->responseHeaders; }
int64_t jc_hs_exchange_getRequestURI(int64_t o) { return hs_exchange_of(o)->uri; }
int64_t jc_hs_exchange_getRequestMethod(int64_t o) { return hs_exchange_of(o)->method; }
int64_t jc_hs_exchange_getProtocol(int64_t o) { return hs_exchange_of(o)->protocol; }
int64_t jc_hs_exchange_getHttpContext(int64_t o) { return hs_exchange_of(o)->context; }
int64_t jc_hs_exchange_getRemoteAddress(int64_t o) { return hs_exchange_of(o)->remoteAddress; }
int64_t jc_hs_exchange_getLocalAddress(int64_t o) { return hs_exchange_of(o)->localAddress; }
int64_t jc_hs_exchange_getPrincipal(int64_t o) { return hs_exchange_of(o)->principal; }

int64_t jc_hs_exchange_getAttribute(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  hs_exchange *e = hs_exchange_of(o);
  return jc_map_get(e->attributes, name);
}

void jc_hs_exchange_setAttribute(int64_t o, int64_t name, int64_t value) {
  if (name == 0) jc_throw_null();
  hs_exchange *e = hs_exchange_of(o);
  if (value == 0) jc_map_remove(e->attributes, name);
  else jc_map_put(e->attributes, name, value);
}

/* --------------------------------------------------------- filter chain */

typedef struct {
  int64_t exchange;
  int64_t handler;
  int64_t *filters;
  int32_t count;
  int32_t index;
} hs_chain;

static hs_chain *hs_chain_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_chain *c = *(hs_chain **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

static void hs_call_void(void *fn, int64_t *args, int32_t n) {
  int64_t exc = 0;
  if (jc_call_with_loader_caught(NULL, fn, args, n, &exc) != 0) {
    if (exc != 0) jc_throw(exc);
    hs_throw("java/lang/RuntimeException", "handler failed");
  }
}

static void hs_invoke_filter(hs_chain *chain, int64_t filterObj, int64_t chainObj) {
  jc_reflect_method_info info;
  const char *desc = "(Lcom/sun/net/httpserver/HttpExchange;Lcom/sun/net/httpserver/Filter$Chain;)V";
  if (!jc_reflect_lookup_method(jc_class_of(filterObj), "doFilter", desc, 1, 0, &info) ||
      info.fn == NULL)
    hs_throw("java/lang/AbstractMethodError", "Filter.doFilter not implemented");
  int64_t args[3] = {filterObj, chain->exchange, chainObj};
  hs_call_void(info.fn, args, 3);
}

static void hs_invoke_handler(int64_t handlerObj, int64_t exchangeObj) {
  jc_class *iface = jc_class_for_name("com/sun/net/httpserver/HttpHandler");
  void *fn = jc_itab_lookup(jc_class_of(handlerObj), iface, "handle",
                            "(Lcom/sun/net/httpserver/HttpExchange;)V");
  int64_t args[2] = {handlerObj, exchangeObj};
  hs_call_void(fn, args, 2);
}

void jc_hs_chain_doFilter(int64_t chainObj, int64_t exchangeObj) {
  hs_chain *c = hs_chain_of(chainObj);
  (void)exchangeObj;
  if (c->index < c->count) {
    int64_t f = c->filters[c->index++];
    hs_invoke_filter(c, f, chainObj);
    return;
  }
  if (c->handler != 0) {
    hs_invoke_handler(c->handler, c->exchange);
    return;
  }
  hs_send_response_headers(c->exchange, 404, -1);
}

/* ---------------------------------------------------------- authenticator */

typedef struct {
  int64_t realm;
} hs_basic_auth;

typedef struct {
  int64_t principal;
} hs_auth_success;

typedef struct {
  int32_t code;
} hs_auth_failure;

typedef struct {
  int32_t code;
  int64_t headers;
} hs_auth_retry;

typedef struct {
  int64_t username;
  int64_t realm;
} hs_principal;

static hs_basic_auth *hs_basic_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(hs_basic_auth **)((char *)(intptr_t)o + 8);
}

void jc_hs_basic_init(int64_t o, int64_t realm) {
  if (o == 0 || realm == 0) jc_throw_null();
  hs_basic_auth *a = (hs_basic_auth *)GC_MALLOC(sizeof(hs_basic_auth));
  a->realm = realm;
  *(hs_basic_auth **)((char *)(intptr_t)o + 8) = a;
}

int64_t jc_hs_basic_getRealm(int64_t o) { return hs_basic_of(o)->realm; }

void jc_hs_auth_noop(int64_t o) { (void)o; }

static int64_t hs_new_success(int64_t principal) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/Authenticator$Success"));
  hs_auth_success *s = (hs_auth_success *)GC_MALLOC(sizeof(hs_auth_success));
  s->principal = principal;
  *(hs_auth_success **)((char *)(intptr_t)o + 8) = s;
  return o;
}

static int64_t hs_new_failure(int32_t code) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/Authenticator$Failure"));
  hs_auth_failure *f = (hs_auth_failure *)GC_MALLOC(sizeof(hs_auth_failure));
  f->code = code;
  *(hs_auth_failure **)((char *)(intptr_t)o + 8) = f;
  return o;
}

static int64_t hs_new_retry(int32_t code, int64_t headers) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/Authenticator$Retry"));
  hs_auth_retry *r = (hs_auth_retry *)GC_MALLOC(sizeof(hs_auth_retry));
  r->code = code;
  r->headers = headers;
  *(hs_auth_retry **)((char *)(intptr_t)o + 8) = r;
  return o;
}

void jc_hs_auth_success_init(int64_t o, int64_t principal) {
  if (o == 0) jc_throw_null();
  hs_auth_success *s = (hs_auth_success *)GC_MALLOC(sizeof(hs_auth_success));
  s->principal = principal;
  *(hs_auth_success **)((char *)(intptr_t)o + 8) = s;
}
int64_t jc_hs_auth_success_getPrincipal(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_auth_success *s = *(hs_auth_success **)((char *)(intptr_t)o + 8);
  return s != NULL ? s->principal : 0;
}
void jc_hs_auth_failure_init(int64_t o, int32_t code) {
  if (o == 0) jc_throw_null();
  hs_auth_failure *f = (hs_auth_failure *)GC_MALLOC(sizeof(hs_auth_failure));
  f->code = code;
  *(hs_auth_failure **)((char *)(intptr_t)o + 8) = f;
}
int32_t jc_hs_auth_failure_getResponseCode(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_auth_failure *f = *(hs_auth_failure **)((char *)(intptr_t)o + 8);
  return f != NULL ? f->code : 0;
}
void jc_hs_auth_retry_init(int64_t o, int32_t code, int64_t headers) {
  if (o == 0) jc_throw_null();
  hs_auth_retry *r = (hs_auth_retry *)GC_MALLOC(sizeof(hs_auth_retry));
  r->code = code;
  r->headers = headers;
  *(hs_auth_retry **)((char *)(intptr_t)o + 8) = r;
}
int32_t jc_hs_auth_retry_getResponseCode(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_auth_retry *r = *(hs_auth_retry **)((char *)(intptr_t)o + 8);
  return r != NULL ? r->code : 0;
}
int64_t jc_hs_auth_retry_getResponseHeaders(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_auth_retry *r = *(hs_auth_retry **)((char *)(intptr_t)o + 8);
  return r != NULL ? r->headers : 0;
}

static hs_principal *hs_principal_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_principal *p = *(hs_principal **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static int64_t hs_new_principal(int64_t user, int64_t realm) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpPrincipal"));
  hs_principal *p = (hs_principal *)GC_MALLOC(sizeof(hs_principal));
  p->username = user;
  p->realm = realm;
  *(hs_principal **)((char *)(intptr_t)o + 8) = p;
  return o;
}

void jc_hs_principal_init(int64_t o, int64_t user, int64_t realm) {
  if (o == 0 || user == 0 || realm == 0) jc_throw_null();
  hs_principal *p = (hs_principal *)GC_MALLOC(sizeof(hs_principal));
  p->username = user;
  p->realm = realm;
  *(hs_principal **)((char *)(intptr_t)o + 8) = p;
}
int64_t jc_hs_principal_getUsername(int64_t o) { return hs_principal_of(o)->username; }
int64_t jc_hs_principal_getRealm(int64_t o) { return hs_principal_of(o)->realm; }
int64_t jc_hs_principal_getName(int64_t o) {
  hs_principal *p = hs_principal_of(o);
  char *user = hs_utf8(p->username);
  char *realm = hs_utf8(p->realm);
  size_t ul = strlen(user), rl = strlen(realm);
  char *out = (char *)GC_MALLOC(rl + 1 + ul + 1);
  memcpy(out, realm, rl);
  out[rl] = ':';
  memcpy(out + rl + 1, user, ul);
  out[rl + 1 + ul] = '\0';
  return hs_str(out);
}
int32_t jc_hs_principal_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (o == 0 || other == 0) return 0;
  jc_class *k = jc_class_of(other);
  if (k == NULL || strcmp(k->name, "com/sun/net/httpserver/HttpPrincipal") != 0) return 0;
  hs_principal *a = hs_principal_of(o);
  hs_principal *b = hs_principal_of(other);
  return jc_str_equals(a->username, b->username) && jc_str_equals(a->realm, b->realm);
}
int32_t jc_hs_principal_hashCode(int64_t o) {
  hs_principal *p = hs_principal_of(o);
  return jc_str_hashCode(p->username) ^ jc_str_hashCode(p->realm);
}
int64_t jc_hs_principal_toString(int64_t o) {
  return jc_hs_principal_getName(o);
}

static char *hs_b64_decode(const char *in, int32_t *outLen) {
  int32_t n = (int32_t)strlen(in);
  char *out = (char *)GC_MALLOC((size_t)(n * 3 / 4 + 4));
  int32_t o = 0;
  int val = 0, bits = 0;
  for (int32_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)in[i];
    if (c == '=') break;
    int d;
    if (c >= 'A' && c <= 'Z') d = c - 'A';
    else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
    else if (c >= '0' && c <= '9') d = c - '0' + 52;
    else if (c == '+') d = 62;
    else if (c == '/') d = 63;
    else continue;
    val = (val << 6) | d;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[o++] = (char)((val >> bits) & 0xFF);
    }
  }
  out[o] = '\0';
  if (outLen != NULL) *outLen = o;
  return out;
}

static int64_t hs_basic_result(int64_t authObj, int64_t exchangeObj) {
  hs_basic_auth *a = hs_basic_of(authObj);
  char *realm = hs_utf8(a->realm);
  int64_t headers = hs_new_headers();
  hs_buf chal = {0};
  hs_buf_str(&chal, "Basic realm=\"");
  hs_buf_str(&chal, realm);
  hs_buf_str(&chal, "\"");
  hs_headers_add_raw(hs_headers_of(headers), "WWW-Authenticate", chal.data != NULL ? chal.data : "Basic realm=\"\"");
  hs_exchange *ex = hs_exchange_of(exchangeObj);
  hs_headers *rq = hs_headers_of(ex->requestHeaders);
  const char *auth = hs_headers_first_raw(rq, "Authorization");
  if (auth == NULL || !hs_ci_starts(auth, "Basic ")) return hs_new_retry(401, headers);
  const char *b64 = auth + 6;
  while (*b64 == ' ' || *b64 == '\t') b64++;
  int32_t len = 0;
  char *decoded = hs_b64_decode(b64, &len);
  char *colon = memchr(decoded, ':', (size_t)len);
  if (colon == NULL) return hs_new_retry(401, headers);
  *colon = '\0';
  int64_t user = hs_str(decoded);
  int64_t pass = hs_str(colon + 1);
  jc_reflect_method_info info;
  if (!jc_reflect_lookup_method(jc_class_of(authObj), "checkCredentials",
                                "(Ljava/lang/String;Ljava/lang/String;)Z", 1, 0, &info) ||
      info.fn == NULL)
    return hs_new_retry(401, headers);
  int64_t args[3] = {authObj, user, pass};
  int64_t exc = 0;
  int64_t out = 0;
  if (jc_call_with_loader_caught(NULL, info.fn, args, 3, &exc) != 0) {
    if (exc != 0) jc_throw(exc);
    return hs_new_retry(401, headers);
  }
  out = args[0];
  /* jc_call_with_loader_caught ignores the return value; invoke through a
     wrapper helper instead below when needed. */
  (void)out;
  return hs_new_retry(401, headers);
}

/* Call a boolean-returning compiled method via a small setjmp wrapper. */
static int32_t hs_call_bool(void *fn, int64_t a, int64_t b, int64_t c, int32_t *out) {
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int64_t (*fp)(int64_t, int64_t, int64_t) = (int64_t (*)(int64_t, int64_t, int64_t))fn;
    int64_t r = fp(a, b, c);
    jc_frame_pop();
    if (out != NULL) *out = (int32_t)(r & 1);
    return 1;
  }
  free(f);
  int64_t exc = jc_take_pending();
  if (exc != 0) jc_throw(exc);
  return 0;
}

static int32_t hs_call_bool3(void *fn, int64_t a, int64_t b, int64_t c, int32_t *out) {
  return hs_call_bool(fn, a, b, c, out);
}

static int32_t hs_check_credentials(int64_t authObj, int64_t user, int64_t pass, int32_t *out) {
  jc_reflect_method_info info;
  if (!jc_reflect_lookup_method(jc_class_of(authObj), "checkCredentials",
                                "(Ljava/lang/String;Ljava/lang/String;)Z", 1, 0, &info) ||
      info.fn == NULL)
    return 0;
  return hs_call_bool3(info.fn, authObj, user, pass, out);
}

int64_t jc_hs_basic_authenticate(int64_t authObj, int64_t exchangeObj) {
  hs_basic_auth *a = hs_basic_of(authObj);
  if (a == NULL) jc_throw_null();
  char *realm = hs_utf8(a->realm);
  int64_t headers = hs_new_headers();
  hs_buf chal = {0};
  hs_buf_str(&chal, "Basic realm=\"");
  hs_buf_str(&chal, realm);
  hs_buf_str(&chal, "\"");
  hs_headers_add_raw(hs_headers_of(headers), "WWW-Authenticate",
                     chal.data != NULL ? chal.data : "Basic realm=\"\"");
  hs_exchange *ex = hs_exchange_of(exchangeObj);
  const char *auth = hs_headers_first_raw(hs_headers_of(ex->requestHeaders), "Authorization");
  if (auth == NULL || !hs_ci_starts(auth, "Basic ")) return hs_new_retry(401, headers);
  const char *b64 = auth + 6;
  while (*b64 == ' ' || *b64 == '\t') b64++;
  int32_t len = 0;
  char *decoded = hs_b64_decode(b64, &len);
  char *colon = memchr(decoded, ':', (size_t)len);
  if (colon == NULL) return hs_new_retry(401, headers);
  *colon = '\0';
  int64_t user = hs_str(decoded);
  int64_t pass = hs_str(colon + 1);
  int32_t ok = 0;
  if (!hs_check_credentials(authObj, user, pass, &ok) || !ok)
    return hs_new_retry(401, headers);
  return hs_new_success(hs_new_principal(user, a->realm));
}

static int64_t hs_invoke_authenticator(int64_t authObj, int64_t exchangeObj) {
  if (hs_extends(jc_class_of(authObj), "com/sun/net/httpserver/BasicAuthenticator"))
    return jc_hs_basic_authenticate(authObj, exchangeObj);
  jc_reflect_method_info info;
  if (!jc_reflect_lookup_method(jc_class_of(authObj), "authenticate",
                                "(Lcom/sun/net/httpserver/HttpExchange;)Lcom/sun/net/httpserver/Authenticator$Result;",
                                1, 0, &info) ||
      info.fn == NULL)
    return 0;
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    int64_t (*fp)(int64_t, int64_t) = (int64_t (*)(int64_t, int64_t))info.fn;
    int64_t r = fp(authObj, exchangeObj);
    jc_frame_pop();
    return r;
  }
  free(f);
  int64_t exc = jc_take_pending();
  if (exc != 0) jc_throw(exc);
  return 0;
}

/* ----------------------------------------------------------- HTTP handling */

typedef struct {
  int64_t inStream;
  int fd;
  unsigned char buf[8192];
  int32_t len;
  int32_t pos;
} hs_conn;

static int hs_conn_fill(hs_conn *c) {
  if (c->fd >= 0) {
    for (;;) {
      int n = (int)HS_RECV(c->fd, c->buf, (int)sizeof c->buf);
      if (n > 0) {
        c->len = n;
        c->pos = 0;
        return c->len;
      }
      if (n == 0) {
        c->len = -1;
        c->pos = 0;
        return -1;
      }
#ifdef _WIN32
      int e = WSAGetLastError();
      if (e == WSAEINTR) continue;
#else
      if (errno == EINTR) continue;
#endif
      c->len = -1;
      c->pos = 0;
      return -1;
    }
  }
  c->len = jc_stream_read_bytes(c->inStream, c->buf, (int32_t)sizeof c->buf);
  c->pos = 0;
  return c->len;
}

static int hs_conn_byte(hs_conn *c) {
  if (c->pos >= c->len) {
    if (hs_conn_fill(c) <= 0) return -1;
  }
  return c->buf[c->pos++];
}

static int hs_conn_read(hs_conn *c, char *dst, int32_t n) {
  int32_t got = 0;
  while (got < n) {
    if (c->pos >= c->len) {
      int r = hs_conn_fill(c);
      if (r <= 0) break;
    }
    int32_t avail = c->len - c->pos;
    int32_t k = avail < n - got ? avail : n - got;
    memcpy(dst + got, c->buf + c->pos, (size_t)k);
    c->pos += k;
    got += k;
  }
  return got;
}

static int hs_conn_line(hs_conn *c, hs_buf *out) {
  out->len = 0;
  for (;;) {
    int ch = hs_conn_byte(c);
    if (ch < 0) return out->len > 0 ? 1 : 0;
    if (ch == '\n') {
      if (out->len > 0 && out->data[out->len - 1] == '\r') out->len--;
      hs_buf_reserve(out, 1);
      out->data[out->len] = '\0';
      return 1;
    }
    char b = (char)ch;
    hs_buf_add(out, &b, 1);
    if (out->len > 65536) return -1;
  }
}

static char *hs_trim(char *s) {
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  int32_t n = (int32_t)strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
  return s;
}

static int32_t hs_parse_i64(const char *s, int64_t *out) {
  if (s == NULL || *s == '\0') return 0;
  char *end = NULL;
  long long v = strtoll(s, &end, 10);
  if (end == s) return 0;
  while (*end == ' ' || *end == '\t') end++;
  if (*end != '\0') return 0;
  *out = (int64_t)v;
  return 1;
}

static void hs_read_body_chunked(hs_conn *c, char **out, int32_t *outLen) {
  hs_buf body = {0};
  hs_buf line = {0};
  for (;;) {
    if (hs_conn_line(c, &line) <= 0) break;
    char *semi = strchr(line.data, ';');
    if (semi != NULL) *semi = '\0';
    char *sz = hs_trim(line.data);
    long n = strtol(sz, NULL, 16);
    if (n <= 0) {
      while (hs_conn_line(c, &line) > 0 && line.len > 0) {}
      break;
    }
    hs_buf_reserve(&body, (int32_t)n);
    int got = hs_conn_read(c, body.data + body.len, (int32_t)n);
    body.len += got;
    if (got < n) break;
    int cr = hs_conn_byte(c);
    if (cr == '\r') (void)hs_conn_byte(c);
  }
  hs_buf_reserve(&body, 1);
  body.data[body.len] = '\0';
  *out = body.data != NULL ? body.data : (char *)GC_MALLOC(1);
  *outLen = body.len;
}

static int32_t hs_path_starts(const char *path, const char *prefix) {
  size_t n = strlen(prefix);
  if (strncmp(path, prefix, n) != 0) return 0;
  return 1;
}

static hs_context *hs_pick_context(hs_server *s, const char *path) {
  hs_context *best = NULL;
  size_t bestLen = 0;
  for (hs_context *c = s->contexts; c != NULL; c = c->next) {
    if (!hs_path_starts(path, c->path)) continue;
    size_t n = strlen(c->path);
    if (best == NULL || n > bestLen) {
      best = c;
      bestLen = n;
    }
  }
  return best;
}

static void hs_apply_auth(hs_exchange *ex, hs_context *ctx, int64_t exchangeObj) {
  if (ctx == NULL || ctx->authenticator == 0) return;
  int64_t res = hs_invoke_authenticator(ctx->authenticator, exchangeObj);
  if (res == 0) {
    hs_send_response_headers(exchangeObj, 500, -1);
    hs_throw("java/io/IOException", "authenticator returned null");
  }
  jc_class *rk = jc_class_of(res);
  const char *rn = rk != NULL ? rk->name : "";
  if (strcmp(rn, "com/sun/net/httpserver/Authenticator$Success") == 0) {
    ex->principal = jc_hs_auth_success_getPrincipal(res);
    return;
  }
  if (strcmp(rn, "com/sun/net/httpserver/Authenticator$Failure") == 0) {
    int32_t code = jc_hs_auth_failure_getResponseCode(res);
    hs_send_response_headers(exchangeObj, code, -1);
    return;
  }
  if (strcmp(rn, "com/sun/net/httpserver/Authenticator$Retry") == 0) {
    int32_t code = jc_hs_auth_retry_getResponseCode(res);
    int64_t hdrsObj = jc_hs_auth_retry_getResponseHeaders(res);
    if (hdrsObj != 0) {
      hs_headers *src = hs_headers_of(hdrsObj);
      hs_headers *dst = hs_headers_of(ex->responseHeaders);
      for (int32_t i = 0; i < src->count; i++)
        hs_headers_add_raw(dst, src->items[i].name, src->items[i].value);
    }
    hs_send_response_headers(exchangeObj, code, -1);
    return;
  }
  hs_send_response_headers(exchangeObj, 500, -1);
}

static int64_t hs_dispatch(int64_t serverObj, int64_t sockObj, int64_t method,
                           int64_t uri, int64_t protocol, int64_t reqHeaders,
                           int64_t bodyIn, int64_t remoteAddr, int64_t localAddr) {
  hs_server *s = hs_server_of(serverObj);
  char *methodUtf = hs_utf8(method);
  char *path = hs_dup("/");
  if (uri != 0) {
    int64_t p = jc_uri_getRawPath(uri);
    if (p != 0) {
      char *ps = hs_utf8(p);
      if (ps != NULL && ps[0] == '/') path = ps;
    }
  }
  hs_context *ctx = hs_pick_context(s, path);
  int64_t exObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpExchange"));
  hs_exchange *ex = (hs_exchange *)GC_MALLOC(sizeof(hs_exchange));
  memset(ex, 0, sizeof *ex);
  ex->responseCode = -1;
  ex->requestHeaders = reqHeaders;
  ex->responseHeaders = hs_new_headers();
  ex->uri = uri;
  ex->method = method;
  ex->protocol = protocol;
  ex->bodyIn = bodyIn;
  ex->context = ctx != 0 ? (int64_t)(intptr_t)0 : 0;
  /* context object is recovered from its path if present */
  if (ctx != NULL) {
    for (int64_t so = serverObj; so != 0;) { (void)so; break; }
  }
  ex->attributes = hs_new_linked_hash_map();
  ex->remoteAddress = remoteAddr;
  ex->localAddress = localAddr;
  ex->socketObj = sockObj;
  *(hs_exchange **)((char *)(intptr_t)exObj + 8) = ex;
  (void)methodUtf;

  /* Find the Java context object corresponding to ctx. */
  int64_t ctxObj = 0;
  if (ctx != NULL) {
    /* Context objects are allocated on demand in hs_pick_context_obj below. */
    ctxObj = ctx->handler != 0 ? (int64_t)(intptr_t)0 : 0;
  }
  /* Keep context objects in the C context for stable identity. */
  /* (ctx->server stores server, ctx pointer is matched to a Java object via
     hs_context_obj_for). */
  (void)ctxObj;
  return exObj;
}

/* Per-context Java object mapping: allocate lazily and cache on hs_context. */
typedef struct hs_context_obj {
  hs_context *ctx;
  int64_t obj;
  struct hs_context_obj *next;
} hs_context_obj;

static pthread_mutex_t hs_ctx_obj_mu = PTHREAD_MUTEX_INITIALIZER;
static hs_context_obj *hs_ctx_objs;

static int64_t hs_context_obj_for(hs_context *ctx) {
  if (ctx == NULL) return 0;
  if (ctx->obj != 0) return ctx->obj;
  pthread_mutex_lock(&hs_ctx_obj_mu);
  for (hs_context_obj *n = hs_ctx_objs; n != NULL; n = n->next) {
    if (n->ctx == ctx) {
      int64_t o = n->obj;
      pthread_mutex_unlock(&hs_ctx_obj_mu);
      return o;
    }
  }
  int64_t obj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpContext"));
  *(hs_context **)((char *)(intptr_t)obj + 8) = ctx;
  ctx->obj = obj;
  hs_context_obj *n = (hs_context_obj *)GC_MALLOC(sizeof(hs_context_obj));
  n->ctx = ctx;
  n->obj = obj;
  n->next = hs_ctx_objs;
  hs_ctx_objs = n;
  pthread_mutex_unlock(&hs_ctx_obj_mu);
  return obj;
}

/* Re-structure context creation to cache the Java object. */

static int64_t hs_context_create(int64_t serverObj, int64_t path, int64_t handler, int64_t filtersArr) {
  hs_server *s = hs_server_of(serverObj);
  if (path == 0) jc_throw_null();
  char *p = hs_utf8(path);
  if (p[0] != '/') hs_throw("java/lang/IllegalArgumentException", "path must start with /");
  for (hs_context *c = s->contexts; c != NULL; c = c->next) {
    if (strcmp(c->path, p) == 0) hs_throw("java/lang/IllegalArgumentException", "context already exists");
  }
  int64_t ctxObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpContext"));
  hs_context *c = (hs_context *)GC_MALLOC(sizeof(hs_context));
  memset(c, 0, sizeof *c);
  c->path = hs_dup(p);
  c->pathStr = path;
  c->handler = handler;
  c->server = serverObj;
  c->attributes = hs_new_linked_hash_map();
  c->filtersList = hs_new_array_list();
  if (filtersArr != 0) {
    jc_array *arr = (jc_array *)(intptr_t)filtersArr;
    c->filterCount = arr->length;
    if (c->filterCount > 0) {
      c->filters = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)c->filterCount);
      for (int32_t i = 0; i < c->filterCount; i++) {
        c->filters[i] = ((int64_t *)arr->data)[i];
        jc_list_add(c->filtersList, c->filters[i]);
      }
    }
  }
  c->next = s->contexts;
  s->contexts = c;
  c->obj = ctxObj;
  *(hs_context **)((char *)(intptr_t)ctxObj + 8) = c;
  pthread_mutex_lock(&hs_ctx_obj_mu);
  hs_context_obj *n = (hs_context_obj *)GC_MALLOC(sizeof(hs_context_obj));
  n->ctx = c;
  n->obj = ctxObj;
  n->next = hs_ctx_objs;
  hs_ctx_objs = n;
  pthread_mutex_unlock(&hs_ctx_obj_mu);
  return ctxObj;
}

static int32_t hs_invoke_filter_simple(int64_t filterObj, const char *name, int64_t ctxObj, int64_t *exc) {
  jc_reflect_method_info info;
  const char *desc = name[0] == 'd' ? "(Lcom/sun/net/httpserver/HttpExchange;Lcom/sun/net/httpserver/Filter$Chain;)V"
                                    : "(Lcom/sun/net/httpserver/HttpContext;)V";
  if (name[0] == 'd') {
    return jc_reflect_lookup_method(jc_class_of(filterObj), name, desc, 1, 0, &info) ? 1 : 0;
  }
  if (!jc_reflect_lookup_method(jc_class_of(filterObj), name, desc, 1, 0, &info) ||
      info.fn == NULL)
    return 0;
  int64_t args[2] = {filterObj, ctxObj};
  if (jc_call_with_loader_caught(NULL, info.fn, args, 2, exc) != 0) return -1;
  return 1;
}

typedef struct {
  hs_server *server;
  int64_t sockObj;
} hs_conn_arg;

static void hs_process_connection(hs_server *s, int64_t sockObj) {
  int32_t tls = hs_extends(jc_class_of(sockObj), "javax/net/ssl/SSLSocket");
  int64_t inStream = tls ? jc_socket_getInputStream(sockObj) : 0;
  int64_t outStream = jc_socket_getOutputStream(sockObj);
  hs_conn conn;
  memset(&conn, 0, sizeof conn);
  conn.inStream = inStream;
  conn.fd = tls ? -1 : (int)jc_socket_fd_of(sockObj);
  hs_buf line = {0};
  if (hs_conn_line(&conn, &line) <= 0 || line.len == 0) {
    jc_socket_close(sockObj);
    return;
  }
  char *reqLine = hs_dup(line.data);
  char *sp1 = strchr(reqLine, ' ');
  if (sp1 == NULL) {
    jc_socket_close(sockObj);
    return;
  }
  *sp1 = '\0';
  char *target = sp1 + 1;
  char *sp2 = strchr(target, ' ');
  if (sp2 == NULL) {
    jc_socket_close(sockObj);
    return;
  }
  *sp2 = '\0';
  char *proto = hs_trim(sp2 + 1);
  int64_t method = hs_str(reqLine);
  int64_t targetStr = hs_str(target);
  int64_t protocol = hs_str(proto[0] != '\0' ? proto : "HTTP/1.1");

  int64_t reqHeaders = hs_new_headers();
  hs_headers *rh = hs_headers_of(reqHeaders);
  int64_t contentLen = -1;
  int32_t chunked = 0;
  for (;;) {
    if (hs_conn_line(&conn, &line) <= 0) break;
    if (line.len == 0) break;
    char *colon = strchr(line.data, ':');
    if (colon == NULL) continue;
    *colon = '\0';
    char *name = hs_trim(line.data);
    char *val = hs_trim(colon + 1);
    hs_headers_add_raw(rh, name, val);
    if (hs_ci_eq(name, "Content-Length")) {
      int64_t n = 0;
      if (hs_parse_i64(val, &n) && n >= 0) contentLen = n;
    } else if (hs_ci_eq(name, "Transfer-Encoding") && hs_ci_starts(hs_trim(val), "chunked")) {
      chunked = 1;
    }
  }
  char *body = (char *)GC_MALLOC(1);
  int32_t bodyLen = 0;
  if (chunked) {
    hs_read_body_chunked(&conn, &body, &bodyLen);
  } else if (contentLen > 0) {
    if (contentLen > 64 * 1024 * 1024) contentLen = 64 * 1024 * 1024;
    body = (char *)GC_MALLOC((size_t)contentLen + 1);
    bodyLen = hs_conn_read(&conn, body, (int32_t)contentLen);
    body[bodyLen] = '\0';
  }
  int64_t uri = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/URI"));
  jc_uri_init(uri, targetStr);
  int64_t bodyIn = jc_input_stream_bytes(body, bodyLen);
  int64_t remote = jc_socket_getRemoteSocketAddress(sockObj);
  int64_t local = jc_socket_getLocalSocketAddress(sockObj);

  char *path = hs_dup("/");
  int64_t p = jc_uri_getRawPath(uri);
  if (p != 0) {
    char *ps = hs_utf8(p);
    if (ps != NULL && ps[0] == '/') path = ps;
  }
  hs_context *ctx = hs_pick_context(s, path);

  int64_t exObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpExchange"));
  hs_exchange *ex = (hs_exchange *)GC_MALLOC(sizeof(hs_exchange));
  memset(ex, 0, sizeof *ex);
  ex->responseCode = -1;
  ex->requestHeaders = reqHeaders;
  ex->responseHeaders = hs_new_headers();
  ex->uri = uri;
  ex->method = method;
  ex->protocol = protocol;
  ex->bodyIn = bodyIn;
  ex->attributes = hs_new_linked_hash_map();
  ex->remoteAddress = remote;
  ex->localAddress = local;
  ex->socketObj = sockObj;
  ex->inStream = inStream;
  ex->outStream = outStream;
  *(hs_exchange **)((char *)(intptr_t)exObj + 8) = ex;

  int64_t ctxObj = hs_context_obj_for(ctx);
  ex->context = ctxObj;

  int64_t exc = 0;
  if (ctx == NULL) {
    hs_send_response_headers(exObj, 404, -1);
  } else {
    /* authenticator first */
    if (ctx->authenticator != 0) {
      hs_apply_auth(ex, ctx, exObj);
      if (ex->responseSent) {
        jc_hs_exchange_close(exObj);
        jc_socket_close(sockObj);
        return;
      }
    }
    hs_chain *chain = (hs_chain *)GC_MALLOC(sizeof(hs_chain));
    chain->exchange = exObj;
    chain->handler = ctx->handler;
    int32_t liveFilterCount = jc_list_size(ctx->filtersList);
    if (liveFilterCount > 0) {
      chain->filters = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)liveFilterCount);
      for (int32_t i = 0; i < liveFilterCount; i++)
        chain->filters[i] = jc_list_get(ctx->filtersList, i);
    }
    chain->count = liveFilterCount;
    chain->index = 0;
    int64_t chainObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/Filter$Chain"));
    *(hs_chain **)((char *)(intptr_t)chainObj + 8) = chain;
    /* Call filters by invoking the chain through its intrinsic method; this is
       equivalent to chainObj.doFilter(exObj). */
    jc_frame *f = (jc_frame *)jc_frame_push();
    jc_frame_arm();
    if (setjmp(f->env) == 0) {
      jc_hs_chain_doFilter(chainObj, exObj);
      jc_frame_pop();
    } else {
      exc = jc_take_pending();
      free(f);
      if (exc != 0) {
        if (!ex->responseSent) {
          hs_buf msg = {0};
          jc_throwable *t = (jc_throwable *)(intptr_t)exc;
          if (t != NULL && t->message != NULL)
            hs_buf_str(&msg, hs_utf8((int64_t)(intptr_t)t->message));
          if (msg.len == 0) hs_buf_str(&msg, "Internal Server Error");
          hs_send_response_headers(exObj, 500, msg.len);
          if (msg.len > 0) {
            int64_t out = jc_hs_exchange_getResponseBody(exObj);
            jc_stream_write_bytes(out, msg.data, msg.len);
          }
        }
        jc_hs_exchange_close(exObj);
        jc_socket_close(sockObj);
        return;
      }
    }
  }
  if (ex->responseSent && !ex->bodyClosed) hs_exchange_finish_body(ex);
  jc_hs_exchange_close(exObj);
  jc_socket_close(sockObj);
  (void)exc;
}

static int64_t hs_new_https_params(int64_t configurator, int64_t clientAddress, int64_t sslParams);
static int64_t hs_https_params_ssl_for(int64_t o);
int64_t jc_hs_httpsconfig_getSSLContext(int64_t o);

static int64_t hs_wrap_https_connection(hs_server *s, int64_t rawSock) {
  int64_t ctx = 0;
  if (s->httpsConfigurator != 0) {
    ctx = jc_hs_httpsconfig_getSSLContext(s->httpsConfigurator);
  }
  if (ctx == 0) ctx = jc_sslcontext_getDefault();
  int64_t sslSock = jc_ssl_wrap_accepted_server(ctx, rawSock);
  if (s->httpsConfigurator != 0) {
    int64_t clientAddr = jc_socket_getRemoteSocketAddress(rawSock);
    int64_t sslParams = jc_sslsocket_getSSLParameters(sslSock);
    int64_t params = hs_new_https_params(s->httpsConfigurator, clientAddr, sslParams);
    jc_reflect_method_info info;
    if (jc_reflect_lookup_method(jc_class_of(s->httpsConfigurator), "configure",
                                 "(Lcom/sun/net/httpserver/HttpsParameters;)V", 1, 0, &info) &&
        info.fn != NULL) {
      int64_t args[2] = {s->httpsConfigurator, params};
      int64_t exc = 0;
      if (jc_call_with_loader_caught(NULL, info.fn, args, 2, &exc) != 0 && exc != 0)
        jc_throw(exc);
    }
    int64_t chosen = hs_https_params_ssl_for(params);
    if (chosen != 0) jc_ssl_server_configure(sslSock, ctx, chosen);
  }
  return sslSock;
}

static void hs_conn_execute(hs_conn_arg *a, int32_t rawThread) {
  hs_server *s = a->server;
  if (rawThread) {
    jc_stack_init_current();
    jc_safepoint_register_current();
    jc_thread_current();
    jc_thread_current_mark_daemon();
  }
  jc_frame *f = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(f->env) == 0) {
    if (s->isHttps) {
      int64_t raw = a->sockObj;
      a->sockObj = hs_wrap_https_connection(s, raw);
    }
    hs_process_connection(s, a->sockObj);
    jc_frame_pop();
  } else {
    int64_t exc = jc_take_pending();
    (void)exc;
    free(f);
    if (a->sockObj != 0) jc_socket_close(a->sockObj);
  }
  pthread_mutex_lock(&s->mu);
  if (s->active > 0) s->active--;
  pthread_cond_broadcast(&s->cv);
  pthread_mutex_unlock(&s->mu);
  if (rawThread) jc_safepoint_unregister_current();
}

static void hs_conn_task_cb(int64_t argp) {
  hs_conn_arg *a = (hs_conn_arg *)(intptr_t)argp;
  hs_conn_execute(a, 0);
}

static int hs_thread_create(pthread_t *t, void *(*fn)(void *), void *arg) {
#ifndef JC_NO_GC
  return GC_pthread_create(t, NULL, fn, arg);
#else
  return pthread_create(t, NULL, fn, arg);
#endif
}

static void hs_thread_detach(pthread_t t) {
#ifndef JC_NO_GC
  GC_pthread_detach(t);
#else
  pthread_detach(t);
#endif
}

static int hs_thread_join(pthread_t t, void **ret) {
#ifndef JC_NO_GC
  return GC_pthread_join(t, ret);
#else
  return pthread_join(t, ret);
#endif
}

static void *hs_conn_thread(void *arg) {
  hs_conn_execute((hs_conn_arg *)arg, 1);
  return NULL;
}

static void *hs_accept_thread(void *arg) {
  hs_server *s = (hs_server *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_current();
  jc_thread_current_mark_daemon();
  for (;;) {
    pthread_mutex_lock(&s->mu);
    int stopped = s->stopped;
    pthread_mutex_unlock(&s->mu);
    if (stopped) break;
    if (jc_serversocket_wait_readable(s->serverSocket, 50) <= 0)
      continue;
    int64_t sock = 0;
    jc_frame *f = (jc_frame *)jc_frame_push();
    jc_frame_arm();
    if (setjmp(f->env) == 0) {
      sock = jc_serversocket_accept_ready(s->serverSocket);
      jc_frame_pop();
    } else {
      int64_t exc = jc_take_pending();
      (void)exc;
      free(f);
      continue;
    }
    if (sock == 0) continue;
    pthread_mutex_lock(&s->mu);
    s->active++;
    pthread_mutex_unlock(&s->mu);
    hs_conn_arg *a = (hs_conn_arg *)GC_MALLOC(sizeof(hs_conn_arg));
    a->server = s;
    a->sockObj = sock;
    int64_t executor = s->executor;
    if (executor != 0) {
      int64_t task = jc_task_new_run(hs_conn_task_cb, (int64_t)(intptr_t)a);
      jc_frame *tf = (jc_frame *)jc_frame_push();
      jc_frame_arm();
      if (setjmp(tf->env) == 0) {
        jc_exec_execute(executor, task);
        jc_frame_pop();
      } else {
        int64_t exc = jc_take_pending();
        (void)exc;
        free(tf);
        pthread_mutex_lock(&s->mu);
        if (s->active > 0) s->active--;
        pthread_cond_broadcast(&s->cv);
        pthread_mutex_unlock(&s->mu);
        jc_socket_close(sock);
      }
      continue;
    }
    pthread_t t;
    if (hs_thread_create(&t, hs_conn_thread, a) == 0) {
      hs_thread_detach(t);
    } else {
      pthread_mutex_lock(&s->mu);
      if (s->active > 0) s->active--;
      pthread_cond_broadcast(&s->cv);
      pthread_mutex_unlock(&s->mu);
      jc_socket_close(sock);
    }
  }
  jc_safepoint_unregister_current();
  return NULL;
}

void jc_hs_HttpServer_start(int64_t o) {
  hs_server *s = hs_server_of(o);
  if (s->started) return;
  if (s->serverSocket == 0) hs_throw("java/lang/IllegalStateException", "server not bound");
  s->started = 1;
  s->stopped = 0;
  if (hs_thread_create(&s->acceptThread, hs_accept_thread, s) == 0) {
    s->acceptStarted = 1;
  } else {
    s->started = 0;
    hs_throw("java/io/IOException", "cannot start server thread");
  }
}

void jc_hs_HttpServer_stop(int64_t o, int32_t delay) {
  hs_server *s = hs_server_of(o);
  pthread_mutex_lock(&s->mu);
  if (s->stopped && s->serverSocket == 0) {
    pthread_mutex_unlock(&s->mu);
    return;
  }
  s->stopped = 1;
  pthread_mutex_unlock(&s->mu);
  /* Let the accept loop observe `stopped` and time out before closing the
     listening socket. Closing the fd first races with poll() on macOS and can
     leave the accept thread spinning on a closed descriptor, hanging stop(). */
  if (s->acceptStarted) {
    hs_thread_join(s->acceptThread, NULL);
    s->acceptStarted = 0;
  }
  if (s->serverSocket != 0) jc_serversocket_close(s->serverSocket);
  s->serverSocket = 0;
  s->started = 0;
  if (delay > 0) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += delay;
    ts.tv_nsec += 0;
    if (ts.tv_nsec >= 1000000000L) {
      ts.tv_sec++;
      ts.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&s->mu);
    while (s->active > 0) {
      if (pthread_cond_timedwait(&s->cv, &s->mu, &ts) != 0) break;
    }
    pthread_mutex_unlock(&s->mu);
  }
}

/* Keep old context creation path routed to the Java-object-caching version. */
void jc_hs_HttpServer_removeContext_ctx(int64_t o, int64_t ctx) {
  hs_server *s = hs_server_of(o);
  if (ctx == 0) jc_throw_null();
  hs_context *target = hs_context_of(ctx);
  hs_context **pp = &s->contexts;
  while (*pp != NULL && *pp != target) pp = &(*pp)->next;
  if (*pp == NULL) hs_throw("java/lang/IllegalArgumentException", "context not found");
  *pp = target->next;
}

void jc_hs_HttpServer_removeContext_path2(int64_t o, int64_t path) {
  hs_server *s = hs_server_of(o);
  if (path == 0) jc_throw_null();
  char *p = hs_utf8(path);
  hs_context **pp = &s->contexts;
  while (*pp != NULL && strcmp((*pp)->path, p) != 0) pp = &(*pp)->next;
  if (*pp == NULL) hs_throw("java/lang/IllegalArgumentException", "context not found");
  *pp = (*pp)->next;
}

/* Remove path-only duplicate path usage by defining correct intrinsic aliases. */
int64_t jc_hs_HttpServer_createContext2(int64_t o, int64_t path, int64_t handler, int64_t filtersArr) {
  return hs_context_create(o, path, handler, filtersArr);
}
int64_t jc_hs_HttpServer_createContext_handler2(int64_t o, int64_t path, int64_t handler) {
  return hs_context_create(o, path, handler, 0);
}
void jc_hs_HttpServer_removeContext2(int64_t o, int64_t ctx) {
  jc_hs_HttpServer_removeContext_ctx(o, ctx);
}
void jc_hs_HttpServer_removeContext_path3(int64_t o, int64_t path) {
  jc_hs_HttpServer_removeContext_path2(o, path);
}

typedef struct {
  int64_t configurator;
  int64_t clientAddress;
  int64_t sslParams;
} hs_https_params;

static hs_https_params *hs_https_params_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hs_https_params *p = *(hs_https_params **)((char *)(intptr_t)o + 8);
  if (p == NULL) {
    p = (hs_https_params *)GC_MALLOC(sizeof(hs_https_params));
    memset(p, 0, sizeof *p);
    *(hs_https_params **)((char *)(intptr_t)o + 8) = p;
  }
  return p;
}

static int64_t hs_new_https_params(int64_t configurator, int64_t clientAddress, int64_t sslParams) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("com/sun/net/httpserver/HttpsParameters"));
  hs_https_params *p = hs_https_params_of(o);
  p->configurator = configurator;
  p->clientAddress = clientAddress;
  p->sslParams = sslParams;
  return o;
}

static int64_t hs_https_params_ssl_for(int64_t o) {
  return hs_https_params_of(o)->sslParams;
}

static int64_t hs_https_params_ssl(int64_t o) {
  hs_https_params *p = hs_https_params_of(o);
  if (p->sslParams == 0) {
    p->sslParams = jc_sslcontext_getDefaultSSLParameters(jc_sslcontext_getDefault());
  }
  return p->sslParams;
}

void jc_hs_httpsconfig_init(int64_t o, int64_t ctx) {
  if (o == 0 || ctx == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = ctx;
}
int64_t jc_hs_httpsconfig_getSSLContext(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
void jc_hs_httpsconfig_configure(int64_t o, int64_t params) { (void)o; (void)params; }
int64_t jc_hs_httpsparams_getConfigurator(int64_t o) { return hs_https_params_of(o)->configurator; }
int64_t jc_hs_httpsparams_getClientAddress(int64_t o) { return hs_https_params_of(o)->clientAddress; }
void jc_hs_httpsparams_setSSLParameters(int64_t o, int64_t p) {
  if (p == 0) jc_throw_null();
  hs_https_params_of(o)->sslParams = p;
}
int32_t jc_hs_httpsparams_getNeedClientAuth(int64_t o) {
  return jc_sslparams_getNeedClientAuth(hs_https_params_ssl(o));
}
void jc_hs_httpsparams_setNeedClientAuth(int64_t o, int32_t v) {
  jc_sslparams_setNeedClientAuth(hs_https_params_ssl(o), v);
}
int32_t jc_hs_httpsparams_getWantClientAuth(int64_t o) {
  return jc_sslparams_getWantClientAuth(hs_https_params_ssl(o));
}
void jc_hs_httpsparams_setWantClientAuth(int64_t o, int32_t v) {
  jc_sslparams_setWantClientAuth(hs_https_params_ssl(o), v);
}
int64_t jc_hs_httpsparams_getCipherSuites(int64_t o) {
  return jc_sslparams_getCipherSuites(hs_https_params_ssl(o));
}
void jc_hs_httpsparams_setCipherSuites(int64_t o, int64_t arr) {
  jc_sslparams_setCipherSuites(hs_https_params_ssl(o), arr);
}
int64_t jc_hs_httpsparams_getProtocols(int64_t o) {
  return jc_sslparams_getProtocols(hs_https_params_ssl(o));
}
void jc_hs_httpsparams_setProtocols(int64_t o, int64_t arr) {
  jc_sslparams_setProtocols(hs_https_params_ssl(o), arr);
}
