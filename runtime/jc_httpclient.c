/* java.net.http HttpClient, HttpRequest/HttpResponse and WebSocket. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef _WIN32
#include <unistd.h>
#endif

/* Cross-module java.net helpers. */
int64_t jc_cookiehandler_getDefault(void);
int64_t jc_cookiehandler_get(int64_t handler, int64_t uri, int64_t requestHeaders);
void jc_cookiehandler_put(int64_t handler, int64_t uri, int64_t responseHeaders);
int64_t jc_authenticator_getDefault(void);
int64_t jc_pwauth_getUserName(int64_t o);
int64_t jc_pwauth_getPassword(int64_t o);
int64_t jc_auth_request(int64_t auth, int64_t host, int64_t addr, int32_t port,
                        int64_t protocol, int64_t prompt, int64_t scheme, int64_t url,
                        int32_t reqType);
int64_t jc_proxyselector_getDefault(void);
int64_t jc_proxyselector_select(int64_t self, int64_t uriObj);
int64_t jc_proxy_getType(int64_t proxy);
int64_t jc_proxy_address(int64_t proxy);
int64_t jc_optlong_empty(void);
void jc_hash_data(int alg, const void *data, size_t len, uint8_t *out);
int64_t jc_optlong_of(int64_t v);
int64_t jc_uri_toString(int64_t uri);
int64_t jc_uri_getScheme(int64_t uri);
int64_t jc_uri_getHost(int64_t uri);
int32_t jc_uri_getPort(int64_t uri);
int64_t jc_uri_getRawPath(int64_t uri);
int64_t jc_uri_getRawQuery(int64_t uri);
int64_t jc_uri_resolve_str(int64_t base, int64_t spec);
int64_t jc_uri_toURL(int64_t uri);
int64_t jc_uri_parse_new(int64_t spec);
int64_t jc_sslcontext_getDefaultSSLParameters(int64_t o);
int64_t jc_url_toString(int64_t url);
int64_t jc_url_toURI(int64_t url);
int32_t jc_bytebuffer_remaining(int64_t bb);
int64_t jc_bytebuffer_array(int64_t bb);

/* --------------------------------------------------------------- helpers */

static char *to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 4 + 1);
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
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) {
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

static int64_t str_cstr(const char *b) {
  return jc_string_from_utf8(b != NULL ? b : "", b != NULL ? (int32_t)strlen(b) : 0);
}

static char *dup_n(const char *s, size_t n) {
  char *out = (char *)GC_MALLOC(n + 1);
  if (n > 0 && s != NULL) memcpy(out, s, n);
  out[n] = '\0';
  return out;
}

static char *dup_c(const char *s) { return dup_n(s, s != NULL ? strlen(s) : 0); }

static int ci_eq(const char *a, const char *b) {
  if (a == NULL || b == NULL) return a == b;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

static int ci_starts(const char *s, const char *prefix) {
  if (s == NULL || prefix == NULL) return 0;
  while (*prefix) {
    if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return 0;
    s++;
    prefix++;
  }
  return 1;
}

static int ci_contains(const char *s, const char *needle) {
  if (!s || !needle) return 0;
  size_t n = strlen(needle);
  for (const char *p = s; *p; p++) {
    size_t i = 0;
    while (i < n && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) i++;
    if (i == n) return 1;
  }
  return 0;
}

static char *trim_inplace(char *s) {
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' ||
                   s[n - 1] == '\n'))
    s[--n] = '\0';
  return s;
}

static void throw_named(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void throw_io(const char *msg) { throw_named("java/io/IOException", msg); }
static void throw_timeout(const char *msg) { throw_named("java/net/http/HttpTimeoutException", msg); }
static void throw_iae(const char *msg) { throw_named("java/lang/IllegalArgumentException", msg); }
static void throw_ise(const char *msg) { throw_named("java/lang/IllegalStateException", msg); }

static int64_t new_exception(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_throwable_init((int64_t)(intptr_t)o, str_cstr(msg));
  return (int64_t)(intptr_t)o;
}

static int64_t new_array_list(void) {
  int64_t l = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(l);
  return l;
}

static int64_t new_hash_map(void) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(m);
  return m;
}

static int64_t new_cf_obj(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/concurrent/CompletableFuture"));
  jc_cf_init(o);
  return o;
}

static int hc_class_is(int64_t obj, const char *name) {
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  return k != NULL && k->name != NULL && strcmp(k->name, name) == 0;
}

static int64_t new_bytes(const void *data, int32_t len) {
  if (len < 0) len = 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  if (len > 0 && data != NULL) memcpy(a->data, data, (size_t)len);
  return (int64_t)(intptr_t)a;
}

static const uint8_t *array_bytes(int64_t arr, int32_t *len) {
  *len = 0;
  if (arr == 0) return NULL;
  jc_array *a = (jc_array *)(intptr_t)arr;
  *len = a->length;
  return (const uint8_t *)a->data;
}

typedef struct hc_buf {
  uint8_t *data;
  int32_t len;
  int32_t cap;
} hc_buf;

static void buf_init(hc_buf *b, int32_t cap) {
  b->cap = cap > 0 ? cap : 256;
  b->len = 0;
  b->data = (uint8_t *)GC_MALLOC((size_t)b->cap + 1);
}

static void buf_append(hc_buf *b, const void *p, int32_t n) {
  if (n <= 0) return;
  if (b->len + n > b->cap) {
    int32_t ncap = b->cap;
    while (b->len + n > ncap) ncap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)ncap + 1);
    if (b->len > 0) memcpy(grown, b->data, (size_t)b->len);
    b->data = grown;
    b->cap = ncap;
  }
  memcpy(b->data + b->len, p, (size_t)n);
  b->len += n;
}

static char *url_authority(const char *urlStr, const char *scheme, char *hostOut, size_t hcap,
                           int32_t *portOut) {
  const char *p = strstr(urlStr, "://");
  if (p == NULL) {
    snprintf(hostOut, hcap, "%s", urlStr);
    *portOut = ci_eq(scheme, "https") ? 443 : 80;
    return hostOut;
  }
  p += 3;
  const char *slash = strchr(p, '/');
  size_t hn = slash != NULL ? (size_t)(slash - p) : strlen(p);
  char *auth = dup_n(p, hn);
  char *at = strrchr(auth, '@');
  if (at != NULL) auth = at + 1;
  int32_t port = ci_eq(scheme, "https") ? 443 : 80;
  if (auth[0] == '[') {
    char *close = strchr(auth, ']');
    if (close != NULL) {
      snprintf(hostOut, hcap, "%.*s", (int)(close - auth + 1), auth);
      if (close[1] == ':') port = atoi(close + 2);
    } else snprintf(hostOut, hcap, "%s", auth);
  } else {
    char *pc = strrchr(auth, ':');
    if (pc != NULL) {
      port = atoi(pc + 1);
      *pc = '\0';
    }
    snprintf(hostOut, hcap, "%s", auth);
  }
  *portOut = port;
  return hostOut;
}

static const char *strip_brackets(const char *h, char *out, size_t cap) {
  if (h == NULL) { out[0] = '\0'; return out; }
  if (h[0] == '[') {
    const char *close = strchr(h, ']');
    if (close != NULL) {
      size_t n = (size_t)(close - h - 1);
      if (n >= cap) n = cap - 1;
      memcpy(out, h + 1, n);
      out[n] = '\0';
      return out;
    }
  }
  snprintf(out, cap, "%s", h);
  return out;
}

static int64_t cache_str(int64_t s) {
  (void)s;
  return s;
}

static int64_t encode_base64(const uint8_t *src, size_t n) {
  static const char *tab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char *out = (char *)GC_MALLOC(((n + 2) / 3) * 4 + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = ((uint32_t)src[i]) << 16;
    if (i + 1 < n) v |= ((uint32_t)src[i + 1]) << 8;
    if (i + 2 < n) v |= (uint32_t)src[i + 2];
    out[k++] = tab[(v >> 18) & 63];
    out[k++] = tab[(v >> 12) & 63];
    out[k++] = i + 1 < n ? tab[(v >> 6) & 63] : '=';
    out[k++] = i + 2 < n ? tab[v & 63] : '=';
  }
  out[k] = '\0';
  return str_cstr(out);
}

/* --------------------------------------------------------------- headers */

typedef struct hc_kv {
  char *name;
  char *value;
} hc_kv;

typedef struct hc_headers {
  hc_kv *items;
  int32_t count;
  int32_t cap;
} hc_headers;

typedef struct hc_headers_cfg {
  int32_t count;
  int32_t cap;
  char **names;
  char **values;
} hc_headers_cfg;

static void hc_headers_add(hc_headers *h, const char *name, const char *value) {
  if (h->count == h->cap) {
    int32_t ncap = h->cap > 0 ? h->cap * 2 : 8;
    hc_kv *grown = (hc_kv *)GC_MALLOC(sizeof(hc_kv) * (size_t)ncap);
    if (h->count > 0) memcpy(grown, h->items, sizeof(hc_kv) * (size_t)h->count);
    h->items = grown;
    h->cap = ncap;
  }
  h->items[h->count].name = dup_c(name);
  h->items[h->count].value = dup_c(value);
  h->count++;
}

static void hc_headers_remove_ci(hc_headers *h, const char *name) {
  int32_t out = 0;
  for (int32_t i = 0; i < h->count; i++) {
    if (ci_eq(h->items[i].name, name)) continue;
    if (out != i) h->items[out] = h->items[i];
    out++;
  }
  h->count = out;
}

static void hc_headers_set(hc_headers *h, const char *name, const char *value) {
  hc_headers_remove_ci(h, name);
  hc_headers_add(h, name, value);
}

static const char *hc_headers_get(const hc_headers *h, const char *name) {
  const char *found = NULL;
  for (int32_t i = 0; i < h->count; i++)
    if (ci_eq(h->items[i].name, name)) found = h->items[i].value;
  return found;
}

static int hc_headers_has(const hc_headers *h, const char *name) {
  return hc_headers_get(h, name) != NULL;
}

static void hc_headers_copy(hc_headers *dst, const hc_headers *src) {
  memset(dst, 0, sizeof *dst);
  for (int32_t i = 0; i < src->count; i++)
    hc_headers_add(dst, src->items[i].name, src->items[i].value);
}

static int64_t map_list_append(int64_t map, int64_t key, int64_t val) {
  int64_t list = jc_map_get(map, key);
  if (list == 0) {
    list = new_array_list();
    jc_map_put(map, key, list);
  }
  jc_list_add(list, val);
  return list;
}

static int64_t new_http_headers_obj(const hc_headers *h) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/http/HttpHeaders"));
  hc_headers *copy = (hc_headers *)GC_MALLOC(sizeof(hc_headers));
  memset(copy, 0, sizeof *copy);
  if (h != NULL) hc_headers_copy(copy, h);
  *(hc_headers **)((char *)(intptr_t)o + 8) = copy;
  return o;
}

static hc_headers *http_headers_of(int64_t o) {
  if (o == 0) return NULL;
  return *(hc_headers **)((char *)(intptr_t)o + 8);
}

/* ------------------------------------------------------- Java callbacks */

/* Calls obj.iface.name(desc) with args; returns 1 success, 0 no method,
 * -1 exception (out holds the exception). */
static int hc_call_iface(int64_t obj, const char *iface, const char *name, const char *desc,
                         const int64_t *args, int32_t nargs, int64_t *out) {
  if (out != NULL) *out = 0;
  if (obj == 0) return 0;
  jc_class *k = jc_class_of(obj);
  jc_class *i = jc_class_for_name(iface);
  if (k == NULL || i == NULL) return 0;
  void *fn = jc_itab_lookup_opt(k, i, name, desc);
  if (fn == NULL) return 0;
  int64_t full[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  full[0] = obj;
  for (int32_t n = 0; n < nargs && n + 1 < 8; n++) full[n + 1] = args[n];
  return jc_call_with_loader_caught(NULL, fn, full, nargs + 1, out) != 0 ? -1 : 1;
}

static void hc_throw_exc(int status, int64_t value) {
  if (status < 0) {
    if (value != 0) jc_throw(value);
    throw_io("callback failed");
  }
}

static int64_t hc_dispatch(int64_t obj, const char *iface, const char *name, const char *desc,
                           const int64_t *args, int32_t nargs) {
  int64_t out = 0;
  int st = hc_call_iface(obj, iface, name, desc, args, nargs, &out);
  hc_throw_exc(st, out);
  return st == 1 ? out : 0;
}

static int is_our_pub(int64_t o) { return hc_class_is(o, "jc/HttpBodyPublisher"); }

/* --------------------------------------------------------------- enums */

static int64_t g_hc_redirect[3] = {0, 0, 0};
static int64_t g_hc_version[2] = {0, 0};
static const char *HC_REDIRECT_NAMES[3] = {"NEVER", "ALWAYS", "NORMAL"};
static const char *HC_VERSION_NAMES[2] = {"HTTP_1_1", "HTTP_2"};

int64_t jc_hc_enum_const(int32_t group, int32_t idx) {
  if (group == 0) {
    if (idx < 0 || idx > 2) return 0;
    if (g_hc_redirect[idx]) return g_hc_redirect[idx];
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/http/HttpClient$Redirect"));
    jc_enum_init((int64_t)(intptr_t)o, str_cstr(HC_REDIRECT_NAMES[idx]), idx);
    g_hc_redirect[idx] = (int64_t)(intptr_t)o;
    return g_hc_redirect[idx];
  }
  if (group == 1) {
    if (idx < 0 || idx > 1) return 0;
    if (g_hc_version[idx]) return g_hc_version[idx];
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/http/HttpClient$Version"));
    jc_enum_init((int64_t)(intptr_t)o, str_cstr(HC_VERSION_NAMES[idx]), idx);
    g_hc_version[idx] = (int64_t)(intptr_t)o;
    return g_hc_version[idx];
  }
  return 0;
}

int64_t jc_hc_enum_values(int32_t group) {
  int32_t n = group == 0 ? 3 : (group == 1 ? 2 : 0);
  const char *cls = group == 0 ? "[Ljava/net/http/HttpClient$Redirect;"
                               : "[Ljava/net/http/HttpClient$Version;";
  jc_class *ak = jc_class_for_name(cls);
  if (ak == NULL || n == 0) return 0;
  jc_array *a = (jc_array *)jc_newarray(ak, n, 8);
  for (int32_t i = 0; i < n; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = jc_hc_enum_const(group, i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_hc_enum_valueOf(int64_t name, int32_t group) {
  if (name == 0) jc_throw_null();
  char *n = to_utf8(name);
  int32_t max = group == 0 ? 3 : (group == 1 ? 2 : 0);
  for (int32_t i = 0; i < max; i++) {
    const char *want = group == 0 ? HC_REDIRECT_NAMES[i] : HC_VERSION_NAMES[i];
    if (strcmp(n, want) == 0) return jc_hc_enum_const(group, i);
  }
  throw_iae("No enum constant");
  return 0;
}

int64_t jc_hc_no_proxy_selector(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/NoProxySelector"));
  return o;
}

/* --------------------------------------------------------- client config */

typedef struct hc_client_cfg {
  int32_t connectTimeoutMs;
  int64_t connectTimeoutObj;
  int32_t followRedirects; /* 0 NEVER, 1 ALWAYS, 2 NORMAL */
  int32_t version;         /* 0 HTTP_1_1, 1 HTTP_2 */
  int32_t priority;
  int64_t executor;
  int64_t sslContext;
  int64_t sslParameters;
  int64_t cookieHandler;
  int32_t cookieHandlerSet;
  int64_t authenticator;
  int64_t proxySelector;
  int32_t proxySelectorSet;
  int64_t localAddress;
  int32_t closed;
  int32_t shutdown;
} hc_client_cfg;

static hc_client_cfg *client_cfg_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hc_client_cfg **slot = (hc_client_cfg **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    hc_client_cfg *c = (hc_client_cfg *)GC_MALLOC(sizeof(hc_client_cfg));
    memset(c, 0, sizeof *c);
    c->followRedirects = 2;
    c->version = 1;
    *slot = c;
  }
  return *slot;
}

static int32_t duration_ms(int64_t durObj) {
  if (durObj == 0) return 0;
  int64_t secs = jc_duration_getSeconds(durObj);
  int32_t nano = jc_duration_getNano(durObj);
  int64_t ms = secs * 1000 + (nano + 999999) / 1000000;
  if (ms < 0) ms = 0;
  if (ms > 2147483647LL) ms = 2147483647LL;
  return (int32_t)ms;
}

static void require_positive_duration(int64_t durObj, const char *what) {
  if (durObj == 0) jc_throw_null();
  if (jc_duration_isNegative(durObj) || jc_duration_isZero(durObj)) {
    char msg[128];
    snprintf(msg, sizeof msg, "%s must be positive", what);
    throw_iae(msg);
  }
}

int64_t jc_hc_newHttpClient(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/http/HttpClient"));
  hc_client_cfg *c = client_cfg_of(o);
  c->followRedirects = 2;
  c->version = 1;
  return o;
}

int64_t jc_hc_newBuilder(void) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpClientBuilder"));
  hc_client_cfg *c = client_cfg_of(o);
  c->followRedirects = 2;
  c->version = 1;
  return o;
}

int64_t jc_hc_builder_build(int64_t bObj) {
  if (bObj == 0) jc_throw_null();
  hc_client_cfg *src = client_cfg_of(bObj);
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/http/HttpClient"));
  hc_client_cfg *dst = (hc_client_cfg *)GC_MALLOC(sizeof(hc_client_cfg));
  *dst = *src;
  *(hc_client_cfg **)((char *)(intptr_t)o + 8) = dst;
  return o;
}

int64_t jc_hc_builder_cookieHandler(int64_t o, int64_t h) {
  hc_client_cfg *c = client_cfg_of(o);
  c->cookieHandler = h;
  c->cookieHandlerSet = 1;
  return o;
}
int64_t jc_hc_builder_connectTimeout(int64_t o, int64_t d) {
  require_positive_duration(d, "connect timeout");
  hc_client_cfg *c = client_cfg_of(o);
  c->connectTimeoutObj = d;
  c->connectTimeoutMs = duration_ms(d);
  return o;
}
int64_t jc_hc_builder_sslContext(int64_t o, int64_t v) { client_cfg_of(o)->sslContext = v; return o; }
int64_t jc_hc_builder_sslParameters(int64_t o, int64_t v) { client_cfg_of(o)->sslParameters = v; return o; }
int64_t jc_hc_builder_executor(int64_t o, int64_t v) { client_cfg_of(o)->executor = v; return o; }
int64_t jc_hc_builder_followRedirects(int64_t o, int64_t r) {
  if (r == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(r);
  if (ord < 0 || ord > 2) throw_iae("invalid redirect policy");
  client_cfg_of(o)->followRedirects = ord;
  return o;
}
int64_t jc_hc_builder_version(int64_t o, int64_t v) {
  if (v == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(v);
  if (ord < 0 || ord > 1) throw_iae("invalid HTTP version");
  client_cfg_of(o)->version = ord;
  return o;
}
int64_t jc_hc_builder_priority(int64_t o, int32_t p) {
  if (p < 1 || p > 256) throw_iae("priority must be between 1 and 256");
  client_cfg_of(o)->priority = p;
  return o;
}
int64_t jc_hc_builder_proxy(int64_t o, int64_t p) {
  hc_client_cfg *c = client_cfg_of(o);
  c->proxySelector = p;
  c->proxySelectorSet = 1;
  return o;
}
int64_t jc_hc_builder_authenticator(int64_t o, int64_t a) { client_cfg_of(o)->authenticator = a; return o; }
int64_t jc_hc_builder_localAddress(int64_t o, int64_t a) { client_cfg_of(o)->localAddress = a; return o; }

int64_t jc_hc_client_cookieHandler(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  int64_t h = c->cookieHandlerSet ? c->cookieHandler : jc_cookiehandler_getDefault();
  return h != 0 ? jc_optional_of(h) : jc_optional_empty();
}
int64_t jc_hc_client_connectTimeout(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  return c->connectTimeoutObj != 0 ? jc_optional_of(c->connectTimeoutObj) : jc_optional_empty();
}
int64_t jc_hc_client_followRedirects(int64_t o) { return jc_hc_enum_const(0, client_cfg_of(o)->followRedirects); }
int64_t jc_hc_client_proxy(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  if (c->proxySelectorSet) return c->proxySelector != 0 ? jc_optional_of(c->proxySelector) : jc_optional_empty();
  return jc_optional_empty();
}
int64_t jc_hc_client_sslContext(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  return c->sslContext != 0 ? c->sslContext : jc_sslcontext_getDefault();
}
int64_t jc_hc_client_sslParameters(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  if (c->sslParameters != 0) return c->sslParameters;
  return jc_sslcontext_getDefaultSSLParameters(jc_hc_client_sslContext(o));
}
int64_t jc_hc_client_authenticator(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  int64_t a = c->authenticator != 0 ? c->authenticator : jc_authenticator_getDefault();
  return a != 0 ? jc_optional_of(a) : jc_optional_empty();
}
int64_t jc_hc_client_version(int64_t o) { return jc_hc_enum_const(1, client_cfg_of(o)->version); }
int64_t jc_hc_client_executor(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  return c->executor != 0 ? jc_optional_of(c->executor) : jc_optional_empty();
}
void jc_hc_client_close(int64_t o) {
  hc_client_cfg *c = client_cfg_of(o);
  c->closed = 1;
  c->shutdown = 1;
}
int32_t jc_hc_client_awaitTermination(int64_t o, int64_t d) {
  (void)d;
  hc_client_cfg *c = client_cfg_of(o);
  c->closed = 1;
  c->shutdown = 1;
  return 1;
}
int32_t jc_hc_client_isTerminated(int64_t o) { return client_cfg_of(o)->shutdown != 0; }

/* --------------------------------------------------------- body publishers */

typedef struct hc_pub {
  int32_t kind; /* 0 empty, 1 bytes, 2 file, 3 supplier, 4 iterable, 5 publisher, 6 concat */
  int32_t contentKnown;
  int64_t contentLen;
  int64_t bytes;
  int64_t path;
  int64_t supplier;
  int64_t iterable;
  int64_t publisher;
  int64_t concat;
  int64_t cached;
  int64_t source;
} hc_pub;

static hc_pub *pub_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(hc_pub **)((char *)(intptr_t)o + 8);
}

static int64_t new_pub(hc_pub *p) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpBodyPublisher"));
  *(hc_pub **)((char *)(intptr_t)o + 8) = p;
  return o;
}

static hc_pub *pub_alloc(int32_t kind) {
  hc_pub *p = (hc_pub *)GC_MALLOC(sizeof(hc_pub));
  memset(p, 0, sizeof *p);
  p->kind = kind;
  p->contentLen = -1;
  return p;
}

static int64_t pub_cache_bytes(int64_t pubObj, hc_pub *p) {
  if (p->cached != 0) return p->cached;
  return 0;
}

static int32_t read_file_range(const char *path, int64_t off, int64_t len, uint8_t **dataOut,
                               int32_t *lenOut) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) return 0;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (size < 0) size = 0;
  int64_t start = off > 0 ? off : 0;
  if (start > size) start = size;
  int64_t avail = size - start;
  int64_t take = (len >= 0 && len < avail) ? len : avail;
  if (take < 0) take = 0;
  if (take > 2147483647LL) take = 2147483647LL;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)take + 1);
  if (start > 0) fseek(f, (long)start, SEEK_SET);
  size_t got = take > 0 ? fread(buf, 1, (size_t)take, f) : 0;
  fclose(f);
  *dataOut = buf;
  *lenOut = (int32_t)got;
  return 1;
}

static int64_t collect_from_publisher(int64_t pubObj, int32_t *outLen);

static int64_t pub_resolve(int64_t pubObj, int32_t *outLen, int32_t *known) {
  if (!is_our_pub(pubObj)) {
    *known = 0;
    return collect_from_publisher(pubObj, outLen);
  }
  hc_pub *p = pub_of(pubObj);
  *known = p->contentKnown;
  if (p->cached != 0) {
    const uint8_t *b = array_bytes(p->cached, outLen);
    (void)b;
    return p->cached;
  }
  if (p->kind == 0) {
    p->cached = new_bytes(NULL, 0);
    *outLen = 0;
    return p->cached;
  }
  if (p->kind == 1) {
    p->cached = p->bytes;
    array_bytes(p->cached, outLen);
    return p->cached;
  }
  if (p->kind == 2) {
    if (p->path == 0) jc_throw_null();
    int64_t pathStr = jc_path_toString(p->path);
    char *path = to_utf8(pathStr);
    uint8_t *data = NULL;
    int32_t len = 0;
    if (!read_file_range(path, 0, -1, &data, &len)) {
      throw_named("java/io/FileNotFoundException", path);
      return 0;
    }
    p->cached = new_bytes(data, len);
    *outLen = len;
    return p->cached;
  }
  if (p->kind == 3) {
    if (p->supplier == 0) jc_throw_null();
    int64_t out = 0;
    int st = hc_call_iface(p->supplier, "java/util/function/Supplier", "get",
                           "()Ljava/lang/Object;", NULL, 0, &out);
    hc_throw_exc(st, out);
    int64_t in = st == 1 ? out : 0;
    if (in == 0) throw_named("java/lang/NullPointerException", "supplier returned null");
    int64_t arr = jc_is_read_all_bytes(in);
    if (arr == 0) arr = new_bytes(NULL, 0);
    p->cached = arr;
    array_bytes(arr, outLen);
    return arr;
  }
  if (p->kind == 4) {
    if (p->iterable == 0) jc_throw_null();
    int64_t iter = 0;
    int st = hc_call_iface(p->iterable, "java/lang/Iterable", "iterator",
                           "()Ljava/util/Iterator;", NULL, 0, &iter);
    hc_throw_exc(st, iter);
    if (st != 1 || iter == 0) {
      p->cached = new_bytes(NULL, 0);
      *outLen = 0;
      return p->cached;
    }
    int32_t cap = 256, len = 0;
    uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
    for (;;) {
      int64_t has = 0;
      st = hc_call_iface(iter, "java/util/Iterator", "hasNext", "()Z", NULL, 0, &has);
      hc_throw_exc(st, has);
      if (st != 1 || has == 0) break;
      int64_t item = 0;
      st = hc_call_iface(iter, "java/util/Iterator", "next", "()Ljava/lang/Object;", NULL, 0, &item);
      hc_throw_exc(st, item);
      if (st != 1 || item == 0) continue;
      int32_t ilen = 0;
      const uint8_t *ib = array_bytes(item, &ilen);
      if (len + ilen > cap) {
        int32_t ncap = cap;
        while (len + ilen > ncap) ncap *= 2;
        uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)ncap);
        memcpy(grown, buf, (size_t)len);
        buf = grown;
        cap = ncap;
      }
      if (ilen > 0) memcpy(buf + len, ib, (size_t)ilen);
      len += ilen;
    }
    p->cached = new_bytes(buf, len);
    *outLen = len;
    return p->cached;
  }
  if (p->kind == 5) {
    /* Our own HttpBodyPublisher or a synchronous publisher collected below. */
    if (p->publisher != 0) {
      jc_class *pk = jc_class_of(p->publisher);
      if (pk != NULL && strcmp(pk->name, "jc/HttpBodyPublisher") == 0) {
        int32_t k2 = 0;
        int64_t b = pub_resolve(p->publisher, outLen, &k2);
        p->cached = b;
        return b;
      }
    }
    p->cached = new_bytes(NULL, 0);
    *outLen = 0;
    return p->cached;
  }
  if (p->kind == 6) {
    int32_t cap = 256, len = 0;
    uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
    if (p->concat != 0) {
      jc_array *a = (jc_array *)(intptr_t)p->concat;
      for (int32_t i = 0; i < a->length; i++) {
        int64_t sub = *(int64_t *)(a->data + (size_t)i * 8);
        if (sub == 0) continue;
        int32_t k2 = 0, slen = 0;
        int64_t sb = pub_resolve(sub, &slen, &k2);
        const uint8_t *sdata = array_bytes(sb, &slen);
        if (len + slen > cap) {
          int32_t ncap = cap;
          while (len + slen > ncap) ncap *= 2;
          uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)ncap);
          memcpy(grown, buf, (size_t)len);
          buf = grown;
          cap = ncap;
        }
        if (slen > 0 && sdata != NULL) memcpy(buf + len, sdata, (size_t)slen);
        len += slen;
      }
    }
    p->cached = new_bytes(buf, len);
    *outLen = len;
    return p->cached;
  }
  p->cached = new_bytes(NULL, 0);
  *outLen = 0;
  return p->cached;
}

/* Collector used for custom Flow.Publisher based BodyPublishers. */
typedef struct hc_collect {
  hc_buf buf;
  int32_t completed;
  int32_t failed;
  int64_t error;
} hc_collect;

static void collect_append_bb(hc_collect *c, int64_t bb) {
  if (bb == 0) return;
  if (hc_class_is(bb, "java/nio/ByteBuffer")) {
    int64_t arr = jc_bb_array(bb);
    if (arr == 0) return;
    int32_t pos = jc_bb_position(bb);
    int32_t lim = jc_bb_limit(bb);
    int32_t alen = 0;
    const uint8_t *data = array_bytes(arr, &alen);
    if (pos < 0) pos = 0;
    if (lim > alen) lim = alen;
    if (lim > pos) buf_append(&c->buf, data + pos, lim - pos);
  }
}

static int64_t collect_from_publisher(int64_t pubObj, int32_t *outLen) {
  int64_t collector = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpCollectSubscriber"));
  hc_collect *c = (hc_collect *)GC_MALLOC(sizeof(hc_collect));
  memset(c, 0, sizeof *c);
  buf_init(&c->buf, 256);
  *(hc_collect **)((char *)(intptr_t)collector + 8) = c;
  int64_t subArg = collector;
  int st = hc_call_iface(pubObj, "java/net/http/HttpRequest$BodyPublisher", "subscribe",
                         "(Ljava/util/concurrent/Flow$Subscriber;)V", &subArg, 1, NULL);
  if (st != 1)
    st = hc_call_iface(pubObj, "java/util/concurrent/Flow$Publisher", "subscribe",
                       "(Ljava/util/concurrent/Flow$Subscriber;)V", &subArg, 1, NULL);
  if (c->failed && c->error != 0) jc_throw(c->error);
  int64_t arr = new_bytes(c->buf.data, c->buf.len);
  if (outLen != NULL) *outLen = c->buf.len;
  return arr;
}

int64_t jc_hc_bp_noBody(void) {
  hc_pub *p = pub_alloc(0);
  p->contentKnown = 1;
  p->contentLen = 0;
  p->cached = new_bytes(NULL, 0);
  return new_pub(p);
}

int64_t jc_hc_bp_ofString(int64_t str) {
  if (str == 0) jc_throw_null();
  int64_t arr = jc_str_getbytes_utf8(str);
  hc_pub *p = pub_alloc(1);
  p->contentKnown = 1;
  p->bytes = arr;
  int32_t blen = 0;
  array_bytes(arr, &blen);
  p->contentLen = blen;
  return new_pub(p);
}

int64_t jc_hc_bp_ofString_cs(int64_t str, int64_t cs) {
  if (str == 0 || cs == 0) jc_throw_null();
  int64_t arr = jc_str_getbytes_cs(str, cs);
  hc_pub *p = pub_alloc(1);
  p->contentKnown = 1;
  p->bytes = arr;
  int32_t blen = 0;
  array_bytes(arr, &blen);
  p->contentLen = blen;
  return new_pub(p);
}

int64_t jc_hc_bp_ofByteArray(int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  int64_t copy = new_bytes(a->data, a->length);
  hc_pub *p = pub_alloc(1);
  p->contentKnown = 1;
  p->bytes = copy;
  p->contentLen = a->length;
  return new_pub(p);
}

int64_t jc_hc_bp_ofByteArray_range(int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int64_t copy = new_bytes((const uint8_t *)a->data + off, len);
  hc_pub *p = pub_alloc(1);
  p->contentKnown = 1;
  p->bytes = copy;
  p->contentLen = len;
  return new_pub(p);
}

int64_t jc_hc_bp_ofFile(int64_t path) {
  if (path == 0) jc_throw_null();
  char *fpath = to_utf8(jc_path_toString(path));
  FILE *f = fopen(fpath, "rb");
  if (f == NULL) {
    throw_named("java/io/FileNotFoundException", fpath);
    return 0;
  }
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fclose(f);
  hc_pub *p = pub_alloc(2);
  p->path = path;
  p->contentKnown = 1;
  p->contentLen = sz > 0 ? sz : 0;
  return new_pub(p);
}

int64_t jc_hc_bp_ofInputStream(int64_t supplier) {
  if (supplier == 0) jc_throw_null();
  hc_pub *p = pub_alloc(3);
  p->supplier = supplier;
  p->contentKnown = 0;
  return new_pub(p);
}

int64_t jc_hc_bp_ofByteArrays(int64_t iterable) {
  if (iterable == 0) jc_throw_null();
  hc_pub *p = pub_alloc(4);
  p->iterable = iterable;
  p->contentKnown = 0;
  return new_pub(p);
}

int64_t jc_hc_bp_fromPublisher(int64_t pub) {
  if (pub == 0) jc_throw_null();
  hc_pub *p = pub_alloc(5);
  p->publisher = pub;
  p->contentKnown = 0;
  return new_pub(p);
}

int64_t jc_hc_bp_fromPublisher_len(int64_t pub, int64_t len) {
  if (pub == 0) jc_throw_null();
  hc_pub *p = pub_alloc(5);
  p->publisher = pub;
  p->contentKnown = len >= 0 ? 1 : 0;
  p->contentLen = len >= 0 ? len : -1;
  return new_pub(p);
}

int64_t jc_hc_bp_concat(int64_t arr) {
  if (arr == 0) jc_throw_null();
  hc_pub *p = pub_alloc(6);
  p->concat = arr;
  p->contentKnown = 0;
  return new_pub(p);
}

int64_t jc_hc_bp_contentLength(int64_t pubObj) {
  if (!is_our_pub(pubObj)) {
    return hc_dispatch(pubObj, "java/net/http/HttpRequest$BodyPublisher", "contentLength",
                       "()J", NULL, 0);
  }
  hc_pub *p = pub_of(pubObj);
  if (p->kind == 0) return 0;
  if (p->kind == 1) {
    int32_t len = 0;
    array_bytes(p->bytes, &len);
    return len;
  }
  if (p->kind == 2) return p->contentLen;
  return p->contentLen;
}

void jc_hc_bp_subscribe(int64_t pubObj, int64_t sub) {
  if (sub == 0) jc_throw_null();
  if (!is_our_pub(pubObj)) {
    int64_t subArg = sub;
    hc_dispatch(pubObj, "java/net/http/HttpRequest$BodyPublisher", "subscribe",
                "(Ljava/util/concurrent/Flow$Subscriber;)V", &subArg, 1);
    return;
  }
  int32_t len = 0, known = 0;
  int64_t arr = pub_resolve(pubObj, &len, &known);
  int64_t subObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpSubscription"));
  (void)subObj;
  int64_t out = 0;
  int st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onSubscribe",
                         "(Ljava/util/concurrent/Flow$Subscription;)V", &subObj, 1, &out);
  hc_throw_exc(st, out);
  int64_t list = new_array_list();
  int64_t bb = jc_bb_wrap(arr);
  jc_list_add(list, bb);
  st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onNext",
                     "(Ljava/lang/Object;)V", &list, 1, &out);
  hc_throw_exc(st, out);
  st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onComplete", "()V", NULL, 0,
                     &out);
  hc_throw_exc(st, out);
}

void jc_hc_bp_subscribe(int64_t pubObj, int64_t sub);
void jc_hc_bs_onSubscribe(int64_t o, int64_t sub);
void jc_hc_bs_onNext(int64_t o, int64_t item);
void jc_hc_bs_onError(int64_t o, int64_t err);
void jc_hc_bs_onComplete(int64_t o);

void jc_hc_flow_subscribe(int64_t self, int64_t sub) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpBodyPublisher")) {
    jc_hc_bp_subscribe(self, sub);
    return;
  }
  int64_t args[1] = {sub};
  hc_dispatch(self, "java/util/concurrent/Flow$Publisher", "subscribe",
              "(Ljava/util/concurrent/Flow$Subscriber;)V", args, 1);
}
void jc_hc_flow_onSubscribe(int64_t self, int64_t sub) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpBodySubscriber")) { jc_hc_bs_onSubscribe(self, sub); return; }
  if (hc_class_is(self, "jc/HttpCollectSubscriber") && sub != 0) {
    int64_t large = 0x7fffffffLL;
    hc_call_iface(sub, "java/util/concurrent/Flow$Subscription", "request", "(J)V", &large, 1, NULL);
    return;
  }
  int64_t args[1] = {sub};
  hc_dispatch(self, "java/util/concurrent/Flow$Subscriber", "onSubscribe",
              "(Ljava/util/concurrent/Flow$Subscription;)V", args, 1);
}
void jc_hc_flow_onNext(int64_t self, int64_t item) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpBodySubscriber")) { jc_hc_bs_onNext(self, item); return; }
  if (hc_class_is(self, "jc/HttpCollectSubscriber")) {
    hc_collect *c = *(hc_collect **)((char *)(intptr_t)self + 8);
    if (c == NULL) return;
    if (item != 0 && hc_class_is(item, "java/util/List")) {
      jc_list *l = (jc_list *)(intptr_t)item;
      for (int32_t i = 0; i < l->size; i++) collect_append_bb(c, l->elems[i]);
    } else collect_append_bb(c, item);
    return;
  }
  int64_t args[1] = {item};
  hc_dispatch(self, "java/util/concurrent/Flow$Subscriber", "onNext", "(Ljava/lang/Object;)V",
              args, 1);
}
void jc_hc_flow_onError(int64_t self, int64_t err) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpBodySubscriber")) { jc_hc_bs_onError(self, err); return; }
  if (hc_class_is(self, "jc/HttpCollectSubscriber")) {
    hc_collect *c = *(hc_collect **)((char *)(intptr_t)self + 8);
    if (c != NULL) { c->failed = 1; c->error = err; }
    return;
  }
  int64_t args[1] = {err};
  hc_dispatch(self, "java/util/concurrent/Flow$Subscriber", "onError", "(Ljava/lang/Throwable;)V",
              args, 1);
}
void jc_hc_flow_onComplete(int64_t self) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpBodySubscriber")) { jc_hc_bs_onComplete(self); return; }
  if (hc_class_is(self, "jc/HttpCollectSubscriber")) {
    hc_collect *c = *(hc_collect **)((char *)(intptr_t)self + 8);
    if (c != NULL) c->completed = 1;
    return;
  }
  hc_dispatch(self, "java/util/concurrent/Flow$Subscriber", "onComplete", "()V", NULL, 0);
}
void jc_hc_flow_request(int64_t self, int64_t n) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpSubscription")) return;
  int64_t args[1] = {n};
  hc_dispatch(self, "java/util/concurrent/Flow$Subscription", "request", "(J)V", args, 1);
}
void jc_hc_flow_cancel(int64_t self) {
  if (self == 0) jc_throw_null();
  if (hc_class_is(self, "jc/HttpSubscription")) return;
  hc_dispatch(self, "java/util/concurrent/Flow$Subscription", "cancel", "()V", NULL, 0);
}

/* --------------------------------------------------------- body handlers */

enum {
  BH_DISCARD = 0,
  BH_STRING = 1,
  BH_BYTES = 2,
  BH_FILE = 3,
  BH_INPUTSTREAM = 4,
  BH_LINES = 5,
  BH_REPLACING = 6,
  BH_PUBLISHER = 7,
  BH_CONSUMER = 8,
  BH_FLOW_SUBSCRIBER = 9,
  BH_FROM_LINE = 10,
  BH_MAPPING = 11,
};

typedef struct hc_bh {
  int32_t kind;
  int64_t arg;
  int64_t arg2;
  int32_t size;
} hc_bh;

typedef struct hc_bs {
  hc_bh bh;
  int64_t chunks;
  int64_t result_cf;
  int64_t collected;
} hc_bs;

static hc_bh *bh_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(hc_bh **)((char *)(intptr_t)o + 8);
}

static int64_t make_bh_obj(const char *cls, hc_bh *bh) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name(cls));
  *(hc_bh **)((char *)(intptr_t)o + 8) = bh;
  return o;
}

static hc_bh *bh_alloc(int32_t kind, int64_t arg, int64_t arg2) {
  hc_bh *b = (hc_bh *)GC_MALLOC(sizeof(hc_bh));
  memset(b, 0, sizeof *b);
  b->kind = kind;
  b->arg = arg;
  b->arg2 = arg2;
  return b;
}

static int64_t make_handler(int32_t kind, int64_t arg, int64_t arg2) {
  return make_bh_obj("jc/HttpBodyHandler", bh_alloc(kind, arg, arg2));
}

static int64_t make_subscriber(int32_t kind, int64_t arg, int64_t arg2) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpBodySubscriber"));
  hc_bs *s = (hc_bs *)GC_MALLOC(sizeof(hc_bs));
  memset(s, 0, sizeof *s);
  s->bh = *bh_alloc(kind, arg, arg2);
  *(hc_bs **)((char *)(intptr_t)o + 8) = s;
  return o;
}

int64_t jc_hc_bh_discarding(void) { return make_handler(BH_DISCARD, 0, 0); }
int64_t jc_hc_bh_replacing(int64_t v) { return make_handler(BH_REPLACING, v, 0); }
int64_t jc_hc_bh_ofString(void) { return make_handler(BH_STRING, 0, 0); }
int64_t jc_hc_bh_ofString_cs(int64_t cs) { return make_handler(BH_STRING, cs, 0); }
int64_t jc_hc_bh_ofByteArray(void) { return make_handler(BH_BYTES, 0, 0); }
int64_t jc_hc_bh_ofFile(int64_t path) { return make_handler(BH_FILE, path, 0); }
int64_t jc_hc_bh_ofFile_opts(int64_t path, int64_t opts) {
  (void)opts;
  return make_handler(BH_FILE, path, 0);
}
int64_t jc_hc_bh_ofInputStream(void) { return make_handler(BH_INPUTSTREAM, 0, 0); }
int64_t jc_hc_bh_ofLines(void) { return make_handler(BH_LINES, 0, 0); }
int64_t jc_hc_bh_ofByteArrayConsumer(int64_t consumer) { return make_handler(BH_CONSUMER, consumer, 0); }
int64_t jc_hc_bh_ofPublisher(void) { return make_handler(BH_PUBLISHER, 0, 0); }
int64_t jc_hc_bh_buffering(int64_t h, int32_t size) {
  if (h == 0) jc_throw_null();
  if (size <= 0) throw_iae("buffer size must be positive");
  hc_bh *src = bh_of(h);
  return make_handler(src->kind, src->arg, src->arg2);
}
int64_t jc_hc_bh_fromSubscriber(int64_t sub) {
  if (sub == 0) jc_throw_null();
  return make_handler(BH_FLOW_SUBSCRIBER, sub, 0);
}
int64_t jc_hc_bh_fromSubscriber_fn(int64_t sub, int64_t fn) {
  if (sub == 0 || fn == 0) jc_throw_null();
  return make_handler(BH_FLOW_SUBSCRIBER, sub, fn);
}
int64_t jc_hc_bh_fromLineSubscriber_fn(int64_t sub, int64_t fn, int64_t delim) {
  (void)delim;
  if (sub == 0) jc_throw_null();
  return make_handler(BH_FLOW_SUBSCRIBER, sub, fn);
}

int64_t jc_hc_bh_apply(int64_t handlerObj, int64_t infoObj) {
  if (!hc_class_is(handlerObj, "jc/HttpBodyHandler")) {
    int64_t arg = infoObj;
    return hc_dispatch(handlerObj, "java/net/http/HttpResponse$BodyHandler", "apply",
                       "(Ljava/net/http/HttpResponse$ResponseInfo;)Ljava/net/http/HttpResponse$BodySubscriber;",
                       &arg, 1);
  }
  hc_bh *src = bh_of(handlerObj);
  return make_subscriber(src->kind, src->arg, src->arg2);
}

int64_t jc_hc_bs_discarding(void) { return make_subscriber(BH_DISCARD, 0, 0); }
int64_t jc_hc_bs_replacing(int64_t v) { return make_subscriber(BH_REPLACING, v, 0); }
int64_t jc_hc_bs_ofString_cs(int64_t cs) { return make_subscriber(BH_STRING, cs, 0); }
int64_t jc_hc_bs_ofByteArray(void) { return make_subscriber(BH_BYTES, 0, 0); }
int64_t jc_hc_bs_ofFile(int64_t p) { return make_subscriber(BH_FILE, p, 0); }
int64_t jc_hc_bs_ofFile_opts(int64_t p, int64_t opts) { (void)opts; return make_subscriber(BH_FILE, p, 0); }
int64_t jc_hc_bs_ofInputStream(void) { return make_subscriber(BH_INPUTSTREAM, 0, 0); }
int64_t jc_hc_bs_ofLines(int64_t cs) { return make_subscriber(BH_LINES, cs, 0); }
int64_t jc_hc_bs_ofPublisher(void) { return make_subscriber(BH_PUBLISHER, 0, 0); }
int64_t jc_hc_bs_ofByteArrayConsumer(int64_t c) { return make_subscriber(BH_CONSUMER, c, 0); }
int64_t jc_hc_bs_buffering(int64_t s, int32_t size) {
  if (s == 0) jc_throw_null();
  if (size <= 0) throw_iae("buffer size must be positive");
  hc_bh *src = bh_of(s);
  return make_subscriber(src->kind, src->arg, src->arg2);
}
int64_t jc_hc_bs_mapping(int64_t s, int64_t fn) {
  if (s == 0 || fn == 0) jc_throw_null();
  hc_bh *src = bh_of(s);
  return make_subscriber(BH_MAPPING, s, fn);
}
int64_t jc_hc_bs_fromSubscriber(int64_t sub) {
  if (sub == 0) jc_throw_null();
  return make_subscriber(BH_FLOW_SUBSCRIBER, sub, 0);
}
int64_t jc_hc_bs_fromSubscriber_fn(int64_t sub, int64_t fn) {
  if (sub == 0 || fn == 0) jc_throw_null();
  return make_subscriber(BH_FLOW_SUBSCRIBER, sub, fn);
}
int64_t jc_hc_bs_fromLineSubscriber_fn(int64_t sub, int64_t fn, int64_t cs, int64_t sep) {
  (void)cs; (void)sep;
  if (sub == 0) jc_throw_null();
  return make_subscriber(BH_FLOW_SUBSCRIBER, sub, fn);
}

/* Decode body bytes according to handler config. */
static int64_t resolve_charset(int64_t explicitCs, const hc_headers *h) {
  if (explicitCs != 0) return explicitCs;
  const char *ct = h != NULL ? hc_headers_get(h, "Content-Type") : NULL;
  if (ct != NULL) {
    const char *p = ct;
    while (*p) {
      const char *m = p;
      while (*m == ' ' || *m == '\t' || *m == ';') m++;
      if (ci_starts(m, "charset=")) {
        m += 8;
        char name[128];
        size_t k = 0;
        if (*m == '"') m++;
        while (*m && *m != ';' && *m != '"' && *m != ' ' && *m != '\t' && k + 1 < sizeof name)
          name[k++] = *m++;
        name[k] = '\0';
        if (k > 0) {
          int64_t cs = jc_charset_forName_io(str_cstr(name));
          if (cs != 0) return cs;
        }
        break;
      }
      p++;
    }
  }
  return jc_charset(0);
}

static int64_t decode_string_bytes(const uint8_t *data, int32_t len, int64_t cs) {
  int64_t arr = new_bytes(data, len);
  int64_t s = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/lang/String"));
  jc_str_init_bytes_cs(s, arr, cs);
  return s;
}

static int64_t make_lines_stream(const uint8_t *data, int32_t len, int64_t cs) {
  int64_t list = new_array_list();
  int32_t start = 0;
  for (int32_t i = 0; i < len; i++) {
    if (data[i] == '\n') {
      int32_t end = i;
      if (end > start && data[end - 1] == '\r') end--;
      int64_t line = decode_string_bytes(data + start, end - start, cs);
      jc_list_add(list, line);
      start = i + 1;
    }
  }
  if (start < len) {
    int32_t end = len;
    if (end > start && data[end - 1] == '\r') end--;
    jc_list_add(list, decode_string_bytes(data + start, end - start, cs));
  }
  return jc_stream_source(list);
}

static void write_file_bytes(int64_t pathObj, const uint8_t *data, int32_t len) {
  if (pathObj == 0) jc_throw_null();
  char *path = to_utf8(jc_path_toString(pathObj));
  FILE *f = fopen(path, "wb");
  if (f == NULL) throw_io("cannot open output file");
  if (len > 0 && data != NULL) fwrite(data, 1, (size_t)len, f);
  fclose(f);
}

static int64_t decode_body(const hc_bh *bh, const hc_headers *h, const uint8_t *data,
                           int32_t len) {
  switch (bh->kind) {
    case BH_DISCARD:
      return 0;
    case BH_STRING: {
      int64_t cs = resolve_charset(bh->arg, h);
      return decode_string_bytes(data, len, cs);
    }
    case BH_BYTES:
      return new_bytes(data, len);
    case BH_FILE:
      write_file_bytes(bh->arg, data, len);
      return bh->arg;
    case BH_INPUTSTREAM:
      return jc_input_stream_bytes(data, len);
    case BH_LINES: {
      int64_t cs = resolve_charset(bh->arg, h);
      return make_lines_stream(data, len, cs);
    }
    case BH_REPLACING:
      return bh->arg;
    case BH_PUBLISHER: {
      hc_pub *p = pub_alloc(1);
      p->contentKnown = 1;
      p->bytes = new_bytes(data, len);
      return new_pub(p);
    }
    case BH_CONSUMER: {
      int64_t arr = new_bytes(data, len);
      int64_t opt = jc_optional_of(arr);
      int64_t out = 0;
      int st = hc_call_iface(bh->arg, "java/util/function/Consumer", "accept",
                             "(Ljava/lang/Object;)V", &opt, 1, &out);
      hc_throw_exc(st, out);
      return 0;
    }
    case BH_MAPPING: {
      hc_bh inner = *bh_of(bh->arg);
      int64_t val = decode_body(&inner, h, data, len);
      int64_t out = 0;
      int st = hc_call_iface(bh->arg2, "java/util/function/Function", "apply",
                             "(Ljava/lang/Object;)Ljava/lang/Object;", &val, 1, &out);
      hc_throw_exc(st, out);
      return st == 1 ? out : 0;
    }
    case BH_FLOW_SUBSCRIBER: {
      int64_t sub = bh->arg;
      int64_t subObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpSubscription"));
      int64_t out = 0;
      int st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onSubscribe",
                             "(Ljava/util/concurrent/Flow$Subscription;)V", &subObj, 1, &out);
      hc_throw_exc(st, out);
      int64_t list = new_array_list();
      jc_array *arr = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
      if (len > 0) memcpy(arr->data, data, (size_t)len);
      jc_list_add(list, jc_bb_wrap((int64_t)(intptr_t)arr));
      st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onNext",
                         "(Ljava/lang/Object;)V", &list, 1, &out);
      hc_throw_exc(st, out);
      st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onComplete", "()V", NULL, 0,
                         &out);
      hc_throw_exc(st, out);
      if (bh->arg2 != 0) {
        int64_t mapped = 0;
        st = hc_call_iface(bh->arg2, "java/util/function/Function", "apply",
                           "(Ljava/lang/Object;)Ljava/lang/Object;", &sub, 1, &mapped);
        hc_throw_exc(st, mapped);
        return st == 1 ? mapped : 0;
      }
      return 0;
    }
    default:
      return 0;
  }
}

int64_t jc_hc_bs_getBody(int64_t o) {
  if (o == 0) jc_throw_null();
  if (!hc_class_is(o, "jc/HttpBodySubscriber"))
    return hc_dispatch(o, "java/net/http/HttpResponse$BodySubscriber", "getBody",
                       "()Ljava/util/concurrent/CompletionStage;", NULL, 0);
  hc_bs *s = *(hc_bs **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  if (s->result_cf == 0) s->result_cf = new_cf_obj();
  return s->result_cf;
}
void jc_hc_bs_onSubscribe(int64_t o, int64_t sub) {
  if (o == 0) return;
  if (!hc_class_is(o, "jc/HttpBodySubscriber")) {
    int64_t arg = sub;
    hc_dispatch(o, "java/util/concurrent/Flow$Subscriber", "onSubscribe",
                "(Ljava/util/concurrent/Flow$Subscription;)V", &arg, 1);
    return;
  }
}
void jc_hc_bs_onNext(int64_t o, int64_t item) {
  if (o == 0) return;
  if (!hc_class_is(o, "jc/HttpBodySubscriber")) {
    int64_t arg = item;
    hc_dispatch(o, "java/util/concurrent/Flow$Subscriber", "onNext", "(Ljava/lang/Object;)V",
                &arg, 1);
    return;
  }
  hc_bs *s = *(hc_bs **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  if (s->chunks == 0) s->chunks = new_array_list();
  jc_list_add(s->chunks, item);
}
void jc_hc_bs_onError(int64_t o, int64_t err) {
  if (o == 0) return;
  if (!hc_class_is(o, "jc/HttpBodySubscriber")) {
    int64_t arg = err;
    hc_dispatch(o, "java/util/concurrent/Flow$Subscriber", "onError",
                "(Ljava/lang/Throwable;)V", &arg, 1);
    return;
  }
  hc_bs *s = *(hc_bs **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  if (s->result_cf == 0) s->result_cf = new_cf_obj();
  jc_cf_completeExceptionally(s->result_cf, err != 0 ? err : new_exception("java/io/IOException", "body error"));
}
void jc_hc_bs_onComplete(int64_t o) {
  if (o == 0) return;
  if (!hc_class_is(o, "jc/HttpBodySubscriber")) {
    hc_dispatch(o, "java/util/concurrent/Flow$Subscriber", "onComplete", "()V", NULL, 0);
    return;
  }
  hc_bs *s = *(hc_bs **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  int32_t cap = 256, len = 0;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
  if (s->chunks != 0) {
    jc_list *l = (jc_list *)(intptr_t)s->chunks;
    for (int32_t i = 0; i < l->size; i++) {
      int64_t item = l->elems[i];
      if (item == 0) continue;
      jc_class *k = jc_class_of(item);
      if (k != NULL && strcmp(k->name, "java/nio/ByteBuffer") == 0) {
        int64_t arr = jc_bb_array(item);
        int32_t pos = jc_bb_position(item);
        int32_t lim = jc_bb_limit(item);
        int32_t blen = 0;
        const uint8_t *b = array_bytes(arr, &blen);
        if (pos < 0) pos = 0;
        if (lim > blen) lim = blen;
        if (lim > pos) {
          int32_t take = lim - pos;
          if (len + take > cap) {
            int32_t ncap = cap;
            while (len + take > ncap) ncap *= 2;
            uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)ncap);
            memcpy(grown, buf, (size_t)len);
            buf = grown;
            cap = ncap;
          }
          memcpy(buf + len, b + pos, (size_t)take);
          len += take;
        }
      }
    }
  }
  int64_t val = decode_body(&s->bh, NULL, buf, len);
  if (s->result_cf == 0) s->result_cf = new_cf_obj();
  jc_cf_complete(s->result_cf, val);
}

/* -------------------------------------------------------------- requests */

typedef struct hc_req {
  int64_t uri;
  int64_t method;
  int32_t version; /* -1 unset, 0 HTTP_1_1, 1 HTTP_2 */
  int32_t expectContinue;
  int64_t timeout;
  hc_headers headers;
  int64_t body;
  int64_t source;
} hc_req;

static hc_req *req_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(hc_req **)((char *)(intptr_t)o + 8);
}

static void req_init(hc_req *r) {
  memset(r, 0, sizeof *r);
  r->method = str_cstr("GET");
  r->version = -1;
  r->body = 0;
}

static int64_t new_req_builder_obj(hc_req *r) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpRequestBuilder"));
  *(hc_req **)((char *)(intptr_t)o + 8) = r;
  return o;
}

static int valid_method_token(const char *m) {
  if (m == NULL || *m == '\0') return 0;
  for (const char *p = m; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (!(isalnum(c) || strchr("!#$%&'*+-.^_`|~", c) != NULL)) return 0;
  }
  return 1;
}

static int valid_header_name(const char *n) {
  if (n == NULL || *n == '\0') return 0;
  for (const char *p = n; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (!(isalnum(c) || strchr("!#$%&'*+-.^_`|~", c) != NULL)) return 0;
  }
  return 1;
}

static int valid_header_value(const char *v) {
  if (v == NULL) return 0;
  for (const char *p = v; *p; p++)
    if (*p == '\r' || *p == '\n') return 0;
  return 1;
}

static void check_restricted_header(const char *name) {
  if (ci_eq(name, "connection") || ci_eq(name, "content-length") ||
      ci_eq(name, "expect") || ci_eq(name, "host") || ci_eq(name, "upgrade"))
    throw_iae("restricted header name");
}

int64_t jc_hc_req_newBuilder(void) {
  hc_req *r = (hc_req *)GC_MALLOC(sizeof(hc_req));
  req_init(r);
  return new_req_builder_obj(r);
}

int64_t jc_hc_req_newBuilder_uri(int64_t uri) {
  if (uri == 0) jc_throw_null();
  int64_t scheme = jc_uri_getScheme(uri);
  if (scheme == 0 || to_utf8(scheme)[0] == '\0') throw_iae("URI with undefined scheme");
  int64_t o = jc_hc_req_newBuilder();
  req_of(o)->uri = uri;
  return o;
}

int64_t jc_hc_req_newBuilder_copy(int64_t srcObj, int64_t pred) {
  if (srcObj == 0) jc_throw_null();
  hc_req *src = req_of(srcObj);
  hc_req *r = (hc_req *)GC_MALLOC(sizeof(hc_req));
  *r = *src;
  memset(&r->headers, 0, sizeof r->headers);
  for (int32_t i = 0; i < src->headers.count; i++) {
    int keep = 1;
    if (pred != 0) {
      int64_t k = str_cstr(src->headers.items[i].name);
      int64_t v = str_cstr(src->headers.items[i].value);
      int64_t args[2] = {k, v};
      int64_t out = 0;
      int st = hc_call_iface(pred, "java/util/function/BiPredicate", "test",
                             "(Ljava/lang/Object;Ljava/lang/Object;)Z", args, 2, &out);
      hc_throw_exc(st, out);
      keep = st == 1 && out != 0;
    }
    if (keep) hc_headers_add(&r->headers, src->headers.items[i].name, src->headers.items[i].value);
  }
  return new_req_builder_obj(r);
}

int64_t jc_hc_reqb_uri(int64_t o, int64_t uri) {
  if (uri == 0) jc_throw_null();
  int64_t scheme = jc_uri_getScheme(uri);
  if (scheme == 0 || to_utf8(scheme)[0] == '\0') throw_iae("URI with undefined scheme");
  req_of(o)->uri = uri;
  return o;
}
int64_t jc_hc_reqb_expectContinue(int64_t o, int32_t flag) {
  req_of(o)->expectContinue = flag != 0;
  return o;
}
int64_t jc_hc_reqb_version(int64_t o, int64_t v) {
  if (v == 0) jc_throw_null();
  int32_t ord = jc_enum_ordinal(v);
  if (ord < 0 || ord > 1) throw_iae("invalid HTTP version");
  req_of(o)->version = ord;
  return o;
}
int64_t jc_hc_reqb_header(int64_t o, int64_t name, int64_t value) {
  if (name == 0 || value == 0) jc_throw_null();
  char *n = to_utf8(name);
  char *v = to_utf8(value);
  if (!valid_header_name(n)) throw_iae("invalid header name");
  if (!valid_header_value(v)) throw_iae("invalid header value");
  check_restricted_header(n);
  hc_headers_add(&req_of(o)->headers, n, v);
  return o;
}
int64_t jc_hc_reqb_headers(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length % 2 != 0) throw_iae("header array length must be even");
  for (int32_t i = 0; i < a->length; i += 2) {
    int64_t name = *(int64_t *)(a->data + (size_t)i * 8);
    int64_t val = *(int64_t *)(a->data + (size_t)(i + 1) * 8);
    jc_hc_reqb_header(o, name, val);
  }
  return o;
}
int64_t jc_hc_reqb_timeout(int64_t o, int64_t d) {
  require_positive_duration(d, "timeout");
  req_of(o)->timeout = d;
  return o;
}
int64_t jc_hc_reqb_setHeader(int64_t o, int64_t name, int64_t value) {
  if (name == 0 || value == 0) jc_throw_null();
  char *n = to_utf8(name);
  char *v = to_utf8(value);
  if (!valid_header_name(n)) throw_iae("invalid header name");
  if (!valid_header_value(v)) throw_iae("invalid header value");
  check_restricted_header(n);
  hc_headers_set(&req_of(o)->headers, n, v);
  return o;
}
static int64_t reqb_simple(int64_t o, const char *m) {
  hc_req *r = req_of(o);
  r->method = str_cstr(m);
  r->body = 0;
  return o;
}
int64_t jc_hc_reqb_GET(int64_t o) { return reqb_simple(o, "GET"); }
int64_t jc_hc_reqb_DELETE(int64_t o) { return reqb_simple(o, "DELETE"); }
int64_t jc_hc_reqb_HEAD(int64_t o) { return reqb_simple(o, "HEAD"); }
int64_t jc_hc_reqb_OPTIONS(int64_t o) { return reqb_simple(o, "OPTIONS"); }
static int64_t reqb_with_body(int64_t o, const char *m, int64_t body) {
  if (body == 0) jc_throw_null();
  hc_req *r = req_of(o);
  r->method = str_cstr(m);
  r->body = body;
  return o;
}
int64_t jc_hc_reqb_POST(int64_t o, int64_t body) { return reqb_with_body(o, "POST", body); }
int64_t jc_hc_reqb_PUT(int64_t o, int64_t body) { return reqb_with_body(o, "PUT", body); }
int64_t jc_hc_reqb_method(int64_t o, int64_t methodObj, int64_t body) {
  if (methodObj == 0 || body == 0) jc_throw_null();
  char *m = to_utf8(methodObj);
  if (!valid_method_token(m)) throw_iae("invalid method");
  hc_req *r = req_of(o);
  r->method = methodObj;
  r->body = body;
  return o;
}
int64_t jc_hc_reqb_build(int64_t bo) {
  hc_req *src = req_of(bo);
  if (src->uri == 0) throw_ise("uri not set");
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/http/HttpRequest"));
  hc_req *r = (hc_req *)GC_MALLOC(sizeof(hc_req));
  *r = *src;
  memset(&r->headers, 0, sizeof r->headers);
  hc_headers_copy(&r->headers, &src->headers);
  r->source = o;
  *(hc_req **)((char *)(intptr_t)o + 8) = r;
  return o;
}
int64_t jc_hc_reqb_copy(int64_t bo) {
  hc_req *src = req_of(bo);
  hc_req *r = (hc_req *)GC_MALLOC(sizeof(hc_req));
  *r = *src;
  memset(&r->headers, 0, sizeof r->headers);
  hc_headers_copy(&r->headers, &src->headers);
  return new_req_builder_obj(r);
}

int64_t jc_hc_req_bodyPublisher(int64_t o) {
  hc_req *r = req_of(o);
  return r->body != 0 ? jc_optional_of(r->body) : jc_optional_empty();
}
int64_t jc_hc_req_method(int64_t o) { return req_of(o)->method; }
int64_t jc_hc_req_timeout(int64_t o) {
  hc_req *r = req_of(o);
  return r->timeout != 0 ? jc_optional_of(r->timeout) : jc_optional_empty();
}
int32_t jc_hc_req_expectContinue(int64_t o) { return req_of(o)->expectContinue != 0; }
int64_t jc_hc_req_uri(int64_t o) { return req_of(o)->uri; }
int64_t jc_hc_req_version(int64_t o) {
  hc_req *r = req_of(o);
  return r->version >= 0 ? jc_optional_of(jc_hc_enum_const(1, r->version)) : jc_optional_empty();
}
int64_t jc_hc_req_headers(int64_t o) { return new_http_headers_obj(&req_of(o)->headers); }
int64_t jc_hc_req_toString(int64_t o) {
  hc_req *r = req_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, r->method != 0 ? r->method : str_cstr("GET"));
  jc_sb_append_char(sb, ' ');
  jc_sb_append_str(sb, r->uri != 0 ? jc_uri_toString(r->uri) : str_cstr(""));
  return jc_sb_to_string(sb);
}

/* -------------------------------------------------------------- responses */

typedef struct hc_response {
  int32_t status;
  int64_t headers;
  int64_t body;
  int64_t request;
  int64_t uri;
  int32_t version;
  int64_t previous;
  int64_t ssl_session;
} hc_response;

static int64_t make_response_obj(int32_t status, int64_t headersObj, int64_t body,
                                 int64_t requestObj, int64_t uriObj, int32_t version,
                                 int64_t previous, int64_t sslSession) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpResponseImpl"));
  hc_response *r = (hc_response *)GC_MALLOC(sizeof(hc_response));
  memset(r, 0, sizeof *r);
  r->status = status;
  r->headers = headersObj;
  r->body = body;
  r->request = requestObj;
  r->uri = uriObj;
  r->version = version;
  r->previous = previous;
  r->ssl_session = sslSession;
  *(hc_response **)((char *)(intptr_t)o + 8) = r;
  return o;
}

static hc_response *response_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hc_response *r = *(hc_response **)((char *)(intptr_t)o + 8);
  if (r == NULL) jc_throw_null();
  return r;
}

int32_t jc_hc_resp_statusCode(int64_t o) { return response_of(o)->status; }
int64_t jc_hc_resp_request(int64_t o) { return response_of(o)->request; }
int64_t jc_hc_resp_previousResponse(int64_t o) {
  hc_response *r = response_of(o);
  return r->previous != 0 ? jc_optional_of(r->previous) : jc_optional_empty();
}
int64_t jc_hc_resp_headers(int64_t o) { return response_of(o)->headers; }
int64_t jc_hc_resp_body(int64_t o) { return response_of(o)->body; }
int64_t jc_hc_resp_sslSession(int64_t o) {
  hc_response *r = response_of(o);
  return r->ssl_session != 0 ? jc_optional_of(r->ssl_session) : jc_optional_empty();
}
int64_t jc_hc_resp_uri(int64_t o) { return response_of(o)->uri; }
int64_t jc_hc_resp_version(int64_t o) { return jc_hc_enum_const(1, response_of(o)->version); }
int64_t jc_hc_resp_toString(int64_t o) {
  hc_response *r = response_of(o);
  char buf[64];
  snprintf(buf, sizeof buf, "HttpResponse[%d]", r->status);
  return str_cstr(buf);
}

typedef struct hc_info {
  int32_t status;
  int64_t headers;
  int32_t version;
} hc_info;

int64_t jc_hc_make_info(int32_t status, int64_t headers, int32_t version) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpResponseInfoImpl"));
  hc_info *i = (hc_info *)GC_MALLOC(sizeof(hc_info));
  i->status = status;
  i->headers = headers;
  i->version = version;
  *(hc_info **)((char *)(intptr_t)o + 8) = i;
  return o;
}
static hc_info *info_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(hc_info **)((char *)(intptr_t)o + 8);
}
int32_t jc_hc_info_statusCode(int64_t o) { return info_of(o)->status; }
int64_t jc_hc_info_headers(int64_t o) { return info_of(o)->headers; }
int64_t jc_hc_info_version(int64_t o) { return jc_hc_enum_const(1, info_of(o)->version); }

/* ------------------------------------------------------------- HttpHeaders */

int64_t jc_hc_hdrs_firstValue(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  hc_headers *h = http_headers_of(o);
  if (h == NULL) return jc_optional_empty();
  char *n = to_utf8(name);
  for (int32_t i = 0; i < h->count; i++)
    if (ci_eq(h->items[i].name, n)) return jc_optional_of(str_cstr(h->items[i].value));
  return jc_optional_empty();
}
int64_t jc_hc_hdrs_firstValueAsLong(int64_t o, int64_t name) {
  int64_t v = jc_hc_hdrs_firstValue(o, name);
  if (jc_optional_isEmpty(v)) return jc_optlong_empty();
  int64_t s = jc_optional_get(v);
  char *p = to_utf8(s);
  char *end = NULL;
  long long n = strtoll(p, &end, 10);
  if (end == p) return jc_optlong_empty();
  return jc_optlong_of((int64_t)n);
}
int64_t jc_hc_hdrs_allValues(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  int64_t list = new_array_list();
  hc_headers *h = http_headers_of(o);
  if (h == NULL) return list;
  char *n = to_utf8(name);
  for (int32_t i = 0; i < h->count; i++)
    if (ci_eq(h->items[i].name, n)) jc_list_add(list, str_cstr(h->items[i].value));
  return list;
}
int64_t jc_hc_hdrs_map(int64_t o) {
  int64_t map = new_hash_map();
  hc_headers *h = http_headers_of(o);
  if (h == NULL) return map;
  for (int32_t i = 0; i < h->count; i++) {
    int64_t key = str_cstr(h->items[i].name);
    int64_t list = jc_map_get(map, key);
    if (list == 0) {
      /* Try case-insensitive existing key. */
      jc_map *m = (jc_map *)(intptr_t)map;
      for (int32_t j = 0; j < m->size; j++) {
        if (m->keys[j] != 0 && ci_eq(to_utf8(m->keys[j]), h->items[i].name)) {
          list = m->vals[j];
          key = m->keys[j];
          break;
        }
      }
      if (list == 0) {
        list = new_array_list();
        jc_map_put(map, key, list);
      }
    }
    jc_list_add(list, str_cstr(h->items[i].value));
  }
  return map;
}
int64_t jc_hc_hdrs_toString(int64_t o) {
  hc_headers *h = http_headers_of(o);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '{');
  for (int32_t i = 0; h != NULL && i < h->count; i++) {
    if (i > 0) jc_sb_append_str(sb, str_cstr(", "));
    jc_sb_append_str(sb, str_cstr(h->items[i].name));
    jc_sb_append_str(sb, str_cstr("=["));
    jc_sb_append_str(sb, str_cstr(h->items[i].value));
    jc_sb_append_char(sb, ']');
  }
  jc_sb_append_char(sb, '}');
  return jc_sb_to_string(sb);
}
int32_t jc_hc_hdrs_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  hc_headers *ha = http_headers_of(a), *hb = http_headers_of(b);
  if (ha == NULL || hb == NULL) return 0;
  if (ha->count != hb->count) return 0;
  for (int32_t i = 0; i < ha->count; i++) {
    int found = 0;
    for (int32_t j = 0; j < hb->count; j++) {
      if (ci_eq(ha->items[i].name, hb->items[j].name) &&
          ci_eq(ha->items[i].value, hb->items[j].value)) {
        found = 1;
        break;
      }
    }
    if (!found) return 0;
  }
  return 1;
}
int32_t jc_hc_hdrs_hashCode(int64_t o) {
  int32_t h = 0;
  hc_headers *hs = http_headers_of(o);
  for (int32_t i = 0; hs != NULL && i < hs->count; i++)
    h ^= (int32_t)strlen(hs->items[i].name) * 31 + (int32_t)strlen(hs->items[i].value);
  return h;
}
int64_t jc_hc_hdrs_of(int64_t map, int64_t pred) {
  if (map == 0) jc_throw_null();
  hc_headers h;
  memset(&h, 0, sizeof h);
  jc_map *m = (jc_map *)(intptr_t)map;
  for (int32_t i = 0; i < m->size; i++) {
    if (m->keys[i] == 0) continue;
    const char *name = to_utf8(m->keys[i]);
    int64_t vals = m->vals[i];
    if (vals == 0) continue;
    jc_list *l = (jc_list *)(intptr_t)vals;
    for (int32_t j = 0; j < l->size; j++) {
      const char *val = l->elems[j] != 0 ? to_utf8(l->elems[j]) : "";
      int keep = 1;
      if (pred != 0) {
        int64_t args[2] = {str_cstr(name), str_cstr(val)};
        int64_t out = 0;
        int st = hc_call_iface(pred, "java/util/function/BiPredicate", "test",
                               "(Ljava/lang/Object;Ljava/lang/Object;)Z", args, 2, &out);
        hc_throw_exc(st, out);
        keep = st == 1 && out != 0;
      }
      if (keep) hc_headers_add(&h, name, val);
    }
  }
  return new_http_headers_obj(&h);
}

/* ------------------------------------------------------- socket/HTTP I/O */

typedef struct hc_io {
  int32_t fd;
  void *tls;
  uint8_t buf[8192];
  int32_t pos;
  int32_t len;
  int32_t timedout;
} hc_io;

static int32_t io_fill(hc_io *io) {
  io->pos = 0;
  io->len = 0;
  if (io->tls != NULL) {
    int32_t r = jc_tls_read(io->tls, io->buf, (int32_t)sizeof io->buf);
    if (r < 0) {
      io->timedout = 1;
      return -1;
    }
    io->len = r;
    return r;
  }
  int32_t r = jc_net_read_fd(io->fd, io->buf, (int32_t)sizeof io->buf);
  if (r == -2) {
    io->timedout = 1;
    return -1;
  }
  if (r < 0) return -1;
  io->len = r;
  return r;
}

static int32_t io_getc(hc_io *io) {
  if (io->pos >= io->len) {
    int32_t r = io_fill(io);
    if (r <= 0) return -1;
  }
  return io->buf[io->pos++];
}

static int32_t io_read(hc_io *io, void *dst, int32_t n) {
  uint8_t *out = (uint8_t *)dst;
  int32_t got = 0;
  while (got < n) {
    if (io->pos < io->len) {
      int32_t take = io->len - io->pos;
      if (take > n - got) take = n - got;
      memcpy(out + got, io->buf + io->pos, (size_t)take);
      io->pos += take;
      got += take;
      continue;
    }
    int32_t r = io_fill(io);
    if (r <= 0) break;
  }
  return got;
}

static int32_t io_read_exact(hc_io *io, void *dst, int32_t n) {
  int32_t got = 0;
  while (got < n) {
    int32_t r = io_read(io, (uint8_t *)dst + got, n - got);
    if (r <= 0) break;
    got += r;
  }
  return got;
}

static char *io_gets(hc_io *io, char *buf, size_t cap) {
  if (cap == 0) return NULL;
  size_t n = 0;
  while (n + 1 < cap) {
    int32_t ch = io_getc(io);
    if (ch < 0) break;
    buf[n++] = (char)ch;
    if (ch == '\n') break;
  }
  buf[n] = '\0';
  return n > 0 ? buf : NULL;
}

static void io_write(hc_io *io, const void *src, size_t n) {
  if (n == 0) return;
  if (io->tls != NULL) {
    jc_tls_write(io->tls, src, (int32_t)n);
    return;
  }
  int32_t r = jc_net_write_fd(io->fd, src, (int32_t)n);
  if (r < 0) throw_io("write failed");
}

static void io_printf(hc_io *io, const char *fmt, ...) {
  char stack[4096];
  va_list ap;
  va_start(ap, fmt);
  va_list ap2;
  va_copy(ap2, ap);
  int need = vsnprintf(stack, sizeof stack, fmt, ap);
  va_end(ap);
  if (need < 0) {
    va_end(ap2);
    return;
  }
  if ((size_t)need < sizeof stack) {
    va_end(ap2);
    io_write(io, stack, (size_t)need);
  } else {
    char *buf = (char *)GC_MALLOC((size_t)need + 1);
    vsnprintf(buf, (size_t)need + 1, fmt, ap2);
    va_end(ap2);
    io_write(io, buf, (size_t)need);
  }
}

static void io_flush(hc_io *io) {
  if (io->tls != NULL) jc_tls_flush(io->tls);
}

static void io_close(hc_io *io) {
  if (io->tls != NULL) {
    jc_tls_close(io->tls);
    io->tls = NULL;
    io->fd = -1;
  } else if (io->fd >= 0) {
    jc_net_close_fd(io->fd);
    io->fd = -1;
  }
}

/* --------------------------------------------------------------- auth */

static int64_t base64_raw(const uint8_t *src, size_t n) {
  static const char *tab = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char *out = (char *)GC_MALLOC(((n + 2) / 3) * 4 + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = ((uint32_t)src[i]) << 16;
    if (i + 1 < n) v |= ((uint32_t)src[i + 1]) << 8;
    if (i + 2 < n) v |= (uint32_t)src[i + 2];
    out[k++] = tab[(v >> 18) & 63];
    out[k++] = tab[(v >> 12) & 63];
    out[k++] = i + 1 < n ? tab[(v >> 6) & 63] : '=';
    out[k++] = i + 2 < n ? tab[v & 63] : '=';
  }
  out[k] = '\0';
  return str_cstr(out);
}

static int64_t hc_auth_basic(int64_t authObj, int64_t uriObj, int32_t proxy, int64_t challenge) {
  if (authObj == 0) return 0;
  char *urlStr = to_utf8(jc_uri_toString(uriObj));
  const char *scheme = "http";
  const char *sc = strstr(urlStr, "://");
  if (sc != NULL) scheme = dup_n(urlStr, (size_t)(sc - urlStr));
  char hostBuf[512];
  int32_t port = 80;
  url_authority(urlStr, scheme, hostBuf, sizeof hostBuf, &port);
  char *realm = dup_c("");
  if (challenge != 0) {
    char *h = to_utf8(challenge);
    char *r = strstr(h, "realm=");
    if (r != NULL) {
      r += 6;
      if (*r == '"') {
        r++;
        char *end = strchr(r, '"');
        realm = end != NULL ? dup_n(r, (size_t)(end - r)) : dup_c(r);
      } else {
        char *end = strchr(r, ',');
        realm = end != NULL ? dup_n(r, (size_t)(end - r)) : dup_c(r);
      }
    }
  }
  int64_t pa = jc_auth_request(authObj, str_cstr(hostBuf), 0, port, str_cstr(scheme),
                               str_cstr(realm), str_cstr("basic"), uriObj, proxy ? 1 : 0);
  if (pa == 0) return 0;
  int64_t userObj = jc_pwauth_getUserName(pa);
  int64_t passObj = jc_pwauth_getPassword(pa);
  char *user = userObj != 0 ? to_utf8(userObj) : dup_c("");
  char *pass = "";
  if (passObj != 0) {
    jc_array *a = (jc_array *)(intptr_t)passObj;
    char *pb = (char *)GC_MALLOC((size_t)a->length * 4 + 1);
    size_t k = 0;
    for (int32_t i = 0; i < a->length; i++) {
      uint32_t c = 0;
      if (a->elem_size == 2) c = *(uint16_t *)(a->data + (size_t)i * 2);
      else c = (uint8_t)a->data[i];
      if (c < 0x80) pb[k++] = (char)c;
      else if (c < 0x800) {
        pb[k++] = (char)(0xC0 | (c >> 6));
        pb[k++] = (char)(0x80 | (c & 0x3F));
      } else {
        pb[k++] = (char)(0xE0 | (c >> 12));
        pb[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
        pb[k++] = (char)(0x80 | (c & 0x3F));
      }
    }
    pb[k] = '\0';
    pass = pb;
  }
  size_t cap = strlen(user) + strlen(pass) + 2;
  char *pair = (char *)GC_MALLOC(cap);
  snprintf(pair, cap, "%s:%s", user, pass);
  int64_t b64 = base64_raw((const uint8_t *)pair, strlen(pair));
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, str_cstr("Basic "));
  jc_sb_append_str(sb, b64);
  return jc_sb_to_string(sb);
}

/* ---------------------------------------------------------- proxy select */

static int32_t select_proxy_for(hc_client_cfg *cfg, int64_t uriObj, char **proxyHostOut,
                                int32_t *proxyPortOut) {
  *proxyHostOut = NULL;
  *proxyPortOut = 0;
  int64_t selector = cfg->proxySelectorSet ? cfg->proxySelector : jc_proxyselector_getDefault();
  if (selector == 0) return 0;
  char *uriStr = to_utf8(jc_uri_toString(uriObj));
  /* HttpClient.Builder.NO_PROXY. */
  if (ci_eq(uriStr, "")) return 0;
  jc_class *sk = jc_class_of(selector);
  if (sk != NULL && strcmp(sk->name, "jc/NoProxySelector") == 0) return 0;
  int64_t list = jc_proxyselector_select(selector, uriObj);
  if (list == 0) return 0;
  jc_list *l = (jc_list *)(intptr_t)list;
  for (int32_t i = 0; i < l->size; i++) {
    int64_t pObj = l->elems[i];
    if (pObj == 0) continue;
    jc_class *pk = jc_class_of(pObj);
    if (pk == NULL || strcmp(pk->name, "java/net/Proxy") != 0) continue;
    int64_t typeObj = jc_proxy_getType(pObj);
    int32_t type = typeObj != 0 ? jc_enum_ordinal(typeObj) : 0;
    if (type == 0) return 0;
    if (type == 2) {
      throw_io("SOCKS proxy is not supported");
      return 0;
    }
    int64_t addr = jc_proxy_address(pObj);
    if (addr == 0) continue;
    int64_t hostObj = jc_isaddr_getHostString(addr);
    int32_t port = jc_isaddr_getPort(addr);
    if (hostObj == 0) continue;
    *proxyHostOut = dup_c(to_utf8(hostObj));
    *proxyPortOut = port;
    return 1;
  }
  return 0;
}

/* ----------------------------------------------------- cookie integration */

static void apply_cookies(int64_t handler, int64_t uriObj, hc_headers *req) {
  if (handler == 0) return;
  if (hc_headers_has(req, "Cookie")) return;
  int64_t map = new_hash_map();
  for (int32_t i = 0; i < req->count; i++) {
    int64_t key = str_cstr(req->items[i].name);
    int64_t val = str_cstr(req->items[i].value);
    map_list_append(map, key, val);
  }
  int64_t out = jc_cookiehandler_get(handler, uriObj, map);
  if (out == 0) return;
  jc_map *m = (jc_map *)(intptr_t)out;
  for (int32_t i = 0; i < m->size; i++) {
    if (m->keys[i] == 0 || !ci_eq(to_utf8(m->keys[i]), "Cookie")) continue;
    int64_t vals = m->vals[i];
    if (vals == 0) continue;
    jc_list *vl = (jc_list *)(intptr_t)vals;
    for (int32_t j = 0; j < vl->size; j++)
      hc_headers_add(req, "Cookie", to_utf8(vl->elems[j]));
  }
}

static void store_cookies(int64_t handler, int64_t uriObj, const hc_headers *resp) {
  if (handler == 0) return;
  int64_t map = new_hash_map();
  for (int32_t i = 0; i < resp->count; i++) {
    int64_t key = str_cstr(resp->items[i].name);
    int64_t val = str_cstr(resp->items[i].value);
    map_list_append(map, key, val);
  }
  jc_cookiehandler_put(handler, uriObj, map);
}

/* ----------------------------------------------------------- HTTP engine */

typedef struct hc_http_result {
  int32_t status;
  char *reason;
  hc_headers headers;
  hc_buf body;
  int32_t eof;
  int32_t version;
} hc_http_result;

static void read_headers_block(hc_io *io, hc_headers *h) {
  char line[16384];
  for (;;) {
    if (io_gets(io, line, sizeof line) == NULL) {
      if (io->timedout) throw_timeout("request timed out");
      throw_io("unexpected end of HTTP response");
    }
    char *t = trim_inplace(line);
    if (*t == '\0') break;
    char *colon = strchr(t, ':');
    if (colon == NULL) continue;
    *colon = '\0';
    char *name = trim_inplace(t);
    char *val = trim_inplace(colon + 1);
    hc_headers_add(h, name, val);
  }
}

static void read_http_response_head(hc_io *io, hc_http_result *res) {
  char line[16384];
  memset(res, 0, sizeof *res);
  for (;;) {
    if (io_gets(io, line, sizeof line) == NULL) {
      if (io->timedout) throw_timeout("request timed out");
      throw_io("unexpected end of HTTP response");
    }
    char *t = trim_inplace(line);
    int code = 0;
    char reason[1024] = "";
    if (sscanf(t, "HTTP/%*d.%*d %d %1023[^\r\n]", &code, reason) < 1) {
      throw_io("invalid HTTP response");
    }
    res->status = code;
    res->reason = dup_c(reason);
    read_headers_block(io, &res->headers);
    if (code >= 100 && code < 200 && code != 101) continue;
    break;
  }
}

static void read_http_response_body(hc_io *io, hc_http_result *res, const char *method) {
  char line[16384];
  int32_t chunked = 0;
  int64_t contentLength = -1;
  for (int32_t i = 0; i < res->headers.count; i++) {
    const char *n = res->headers.items[i].name;
    const char *v = res->headers.items[i].value;
    if (ci_eq(n, "Transfer-Encoding") && ci_contains(v, "chunked")) chunked = 1;
    if (ci_eq(n, "Content-Length")) contentLength = atoll(v);
  }
  int noBody = (method != NULL && ci_eq(method, "HEAD")) || res->status == 204 ||
               res->status == 304 || (res->status >= 100 && res->status < 200);
  buf_init(&res->body, 1024);
  if (noBody) return;
  if (chunked) {
    for (;;) {
      if (io_gets(io, line, sizeof line) == NULL) {
        if (io->timedout) throw_timeout("request timed out");
        break;
      }
      char *semi = strchr(line, ';');
      if (semi != NULL) *semi = '\0';
      char *sz = trim_inplace(line);
      long size = strtol(sz, NULL, 16);
      if (size <= 0) {
        for (;;) {
          if (io_gets(io, line, sizeof line) == NULL) break;
          char *t = trim_inplace(line);
          if (*t == '\0') break;
        }
        break;
      }
      uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)size + 2);
      int32_t got = io_read_exact(io, tmp, (int32_t)size);
      if (got < size) {
        buf_append(&res->body, tmp, got);
        break;
      }
      buf_append(&res->body, tmp, (int32_t)size);
      int32_t cr = io_getc(io);
      if (cr == '\r') cr = io_getc(io);
      if (cr < 0) break;
    }
  } else if (contentLength >= 0) {
    if (contentLength > 0) {
      if (contentLength > 2147483647LL) contentLength = 2147483647LL;
      uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)contentLength + 1);
      int32_t got = io_read_exact(io, tmp, (int32_t)contentLength);
      buf_append(&res->body, tmp, got);
    }
  } else {
    for (;;) {
      int32_t r = io_fill(io);
      if (r <= 0) break;
      buf_append(&res->body, io->buf, io->len);
    }
  }
}

static void read_http_response(hc_io *io, hc_http_result *res, const char *method) {
  read_http_response_head(io, res);
  read_http_response_body(io, res, method);
}

/* -------------------------------------------------------------- HTTP/2 */

typedef struct h2_dyn_entry {
  char *name;
  char *value;
  int32_t size;
} h2_dyn_entry;

typedef struct h2_ctx {
  hc_io *io;
  h2_dyn_entry dyn[256];
  int32_t ndyn;
  int32_t dyn_size;
  int32_t dyn_max;
  int32_t peer_max_frame;
} h2_ctx;

static const char *H2_SETTINGS_B64 = "AAEAABAAAAIAAAAAAAQAEAAA";

static void h2_put_int(hc_buf *b, int32_t prefix, uint8_t mask, uint64_t v) {
  uint32_t max = (1u << prefix) - 1u;
  if (v < max) {
    uint8_t c = (uint8_t)(mask | (uint8_t)v);
    buf_append(b, &c, 1);
    return;
  }
  uint8_t c = (uint8_t)(mask | max);
  buf_append(b, &c, 1);
  v -= max;
  while (v >= 128) {
    uint8_t x = (uint8_t)((v & 0x7f) | 0x80);
    buf_append(b, &x, 1);
    v >>= 7;
  }
  c = (uint8_t)v;
  buf_append(b, &c, 1);
}

static int32_t h2_get_int(const uint8_t *b, int32_t len, int32_t *pos, int32_t prefix, int *ok) {
  if (*pos >= len) { *ok = 0; return 0; }
  uint32_t max = (1u << prefix) - 1u;
  uint64_t v = b[*pos] & max;
  (*pos)++;
  if (v < max) return (int32_t)v;
  uint32_t shift = 0;
  for (;;) {
    if (*pos >= len) { *ok = 0; return 0; }
    uint8_t x = b[(*pos)++];
    v += (uint64_t)(x & 0x7f) << shift;
    if (!(x & 0x80)) break;
    shift += 7;
    if (shift > 28) { *ok = 0; return 0; }
  }
  if (v > 0x7fffffffLL) { *ok = 0; return 0; }
  return (int32_t)v;
}

static void h2_put_raw_str(hc_buf *b, const char *s) {
  int32_t n = (int32_t)strlen(s);
  h2_put_int(b, 7, 0x00, (uint64_t)n);
  buf_append(b, s, n);
}

static void h2_put_header(hc_buf *b, const char *name, const char *value) {
  int32_t nlen = (int32_t)strlen(name);
  char *ln = dup_n(name, (size_t)nlen);
  for (int32_t i = 0; i < nlen; i++) ln[i] = (char)tolower((unsigned char)ln[i]);
  h2_put_int(b, 4, 0x00, 0);
  h2_put_raw_str(b, ln);
  h2_put_raw_str(b, value != NULL ? value : "");
}

static const uint32_t H2_HUFF_CODE[256] = {
  0x1ff8, 0x7fffd8, 0xfffffe2, 0xfffffe3, 0xfffffe4, 0xfffffe5, 0xfffffe6, 0xfffffe7,
  0xfffffe8, 0xffffea, 0x3ffffffc, 0xfffffe9, 0xfffffea, 0x3ffffffd, 0xfffffeb, 0xfffffec,
  0xfffffed, 0xfffffee, 0xfffffef, 0xffffff0, 0xffffff1, 0xffffff2, 0x3ffffffe, 0xffffff3,
  0xffffff4, 0xffffff5, 0xffffff6, 0xffffff7, 0xffffff8, 0xffffff9, 0xffffffa, 0xffffffb,
  0x14, 0x3f8, 0x3f9, 0xffa, 0x1ff9, 0x15, 0xf8, 0x7fa,
  0x3fa, 0x3fb, 0xf9, 0x7fb, 0xfa, 0x16, 0x17, 0x18,
  0x0, 0x1, 0x2, 0x19, 0x1a, 0x1b, 0x1c, 0x1d,
  0x1e, 0x1f, 0x5c, 0xfb, 0x7ffc, 0x20, 0xffb, 0x3fc,
  0x1ffa, 0x21, 0x5d, 0x5e, 0x5f, 0x60, 0x61, 0x62,
  0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a,
  0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x70, 0x71, 0x72,
  0xfc, 0x73, 0xfd, 0x1ffb, 0x7fff0, 0x1ffc, 0x3ffc, 0x22,
  0x7ffd, 0x3, 0x23, 0x4, 0x24, 0x5, 0x25, 0x26,
  0x27, 0x6, 0x74, 0x75, 0x28, 0x29, 0x2a, 0x7,
  0x2b, 0x76, 0x2c, 0x8, 0x9, 0x2d, 0x77, 0x78,
  0x79, 0x7a, 0x7b, 0x7ffe, 0x7fc, 0x3ffd, 0x1ffd, 0xffffffc,
  0xfffe6, 0x3fffd2, 0xfffe7, 0xfffe8, 0x3fffd3, 0x3fffd4, 0x3fffd5, 0x7fffd9,
  0x3fffd6, 0x7fffda, 0x7fffdb, 0x7fffdc, 0x7fffdd, 0x7fffde, 0xffffeb, 0x7fffdf,
  0xffffec, 0xffffed, 0x3fffd7, 0x7fffe0, 0xffffee, 0x7fffe1, 0x7fffe2, 0x7fffe3,
  0x7fffe4, 0x1fffdc, 0x3fffd8, 0x7fffe5, 0x3fffd9, 0x7fffe6, 0x7fffe7, 0xffffef,
  0x3fffda, 0x1fffdd, 0xfffe9, 0x3fffdb, 0x3fffdc, 0x7fffe8, 0x7fffe9, 0x1fffde,
  0x7fffea, 0x3fffdd, 0x3fffde, 0xfffff0, 0x1fffdf, 0x3fffdf, 0x7fffeb, 0x7fffec,
  0x1fffe0, 0x1fffe1, 0x3fffe0, 0x1fffe2, 0x7fffed, 0x3fffe1, 0x7fffee, 0x7fffef,
  0xfffea, 0x3fffe2, 0x3fffe3, 0x3fffe4, 0x7ffff0, 0x3fffe5, 0x3fffe6, 0x7ffff1,
  0x3ffffe0, 0x3ffffe1, 0xfffeb, 0x7fff1, 0x3fffe7, 0x7ffff2, 0x3fffe8, 0x1ffffec,
  0x3ffffe2, 0x3ffffe3, 0x3ffffe4, 0x7ffffde, 0x7ffffdf, 0x3ffffe5, 0xfffff1, 0x1ffffed,
  0x7fff2, 0x1fffe3, 0x3ffffe6, 0x7ffffe0, 0x7ffffe1, 0x3ffffe7, 0x7ffffe2, 0xfffff2,
  0x1fffe4, 0x1fffe5, 0x3ffffe8, 0x3ffffe9, 0xffffffd, 0x7ffffe3, 0x7ffffe4, 0x7ffffe5,
  0xfffec, 0xfffff3, 0xfffed, 0x1fffe6, 0x3fffe9, 0x1fffe7, 0x1fffe8, 0x7ffff3,
  0x3fffea, 0x3fffeb, 0x1ffffee, 0x1ffffef, 0xfffff4, 0xfffff5, 0x3ffffea, 0x7ffff4,
  0x3ffffeb, 0x7ffffe6, 0x3ffffec, 0x3ffffed, 0x7ffffe7, 0x7ffffe8, 0x7ffffe9, 0x7ffffea,
  0x7ffffeb, 0xffffffe, 0x7ffffec, 0x7ffffed, 0x7ffffee, 0x7ffffef, 0x7fffff0, 0x3ffffee,
};
static const uint8_t H2_HUFF_LEN[256] = {
  13, 23, 28, 28, 28, 28, 28, 28, 28, 24, 30, 28, 28, 30, 28, 28,
  28, 28, 28, 28, 28, 28, 30, 28, 28, 28, 28, 28, 28, 28, 28, 28,
  6, 10, 10, 12, 13, 6, 8, 11, 10, 10, 8, 11, 8, 6, 6, 6,
  5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 7, 8, 15, 6, 12, 10,
  13, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
  7, 7, 7, 7, 7, 7, 7, 7, 8, 7, 8, 13, 19, 13, 14, 6,
  15, 5, 6, 5, 6, 5, 6, 6, 6, 5, 7, 7, 6, 6, 6, 5,
  6, 7, 6, 5, 5, 6, 7, 7, 7, 7, 7, 15, 11, 14, 13, 28,
  20, 22, 20, 20, 22, 22, 22, 23, 22, 23, 23, 23, 23, 23, 24, 23,
  24, 24, 22, 23, 24, 23, 23, 23, 23, 21, 22, 23, 22, 23, 23, 24,
  22, 21, 20, 22, 22, 23, 23, 21, 23, 22, 22, 24, 21, 22, 23, 23,
  21, 21, 22, 21, 23, 22, 23, 23, 20, 22, 22, 22, 23, 22, 22, 23,
  26, 26, 20, 19, 22, 23, 22, 25, 26, 26, 26, 27, 27, 26, 24, 25,
  19, 21, 26, 27, 27, 26, 27, 24, 21, 21, 26, 26, 28, 27, 27, 27,
  20, 24, 20, 21, 22, 21, 21, 23, 22, 22, 25, 25, 24, 24, 26, 23,
  26, 27, 26, 26, 27, 27, 27, 27, 27, 28, 27, 27, 27, 27, 27, 26,
};
static const char *H2_STATIC[61][2] = {
  {":authority", ""},
  {":method", "GET"},
  {":method", "POST"},
  {":path", "/"},
  {":path", "/index.html"},
  {":scheme", "http"},
  {":scheme", "https"},
  {":status", "200"},
  {":status", "204"},
  {":status", "206"},
  {":status", "304"},
  {":status", "400"},
  {":status", "404"},
  {":status", "500"},
  {"accept-charset", ""},
  {"accept-encoding", "gzip, deflate"},
  {"accept-language", ""},
  {"accept-ranges", ""},
  {"accept", ""},
  {"access-control-allow-origin", ""},
  {"age", ""},
  {"allow", ""},
  {"authorization", ""},
  {"cache-control", ""},
  {"content-disposition", ""},
  {"content-encoding", ""},
  {"content-language", ""},
  {"content-length", ""},
  {"content-location", ""},
  {"content-range", ""},
  {"content-type", ""},
  {"cookie", ""},
  {"date", ""},
  {"etag", ""},
  {"expect", ""},
  {"expires", ""},
  {"from", ""},
  {"host", ""},
  {"if-match", ""},
  {"if-modified-since", ""},
  {"if-none-match", ""},
  {"if-range", ""},
  {"if-unmodified-since", ""},
  {"last-modified", ""},
  {"link", ""},
  {"location", ""},
  {"max-forwards", ""},
  {"proxy-authenticate", ""},
  {"proxy-authorization", ""},
  {"range", ""},
  {"referer", ""},
  {"refresh", ""},
  {"retry-after", ""},
  {"server", ""},
  {"set-cookie", ""},
  {"strict-transport-security", ""},
  {"transfer-encoding", ""},
  {"user-agent", ""},
  {"vary", ""},
  {"via", ""},
  {"www-authenticate", ""},
};

static char *h2_huff_decode(const uint8_t *src, int32_t n, int32_t *outLen) {
  hc_buf out;
  buf_init(&out, n * 2 + 8);
  uint32_t code = 0;
  int32_t clen = 0;
  for (int32_t i = 0; i < n; i++) {
    uint8_t byte = src[i];
    for (int32_t bit = 7; bit >= 0; bit--) {
      code = (code << 1) | (uint32_t)((byte >> bit) & 1);
      clen++;
      int found = -1;
      for (int s = 0; s < 256; s++) {
        if (H2_HUFF_LEN[s] == clen && H2_HUFF_CODE[s] == code) { found = s; break; }
      }
      if (found >= 0) {
        uint8_t ch = (uint8_t)found;
        buf_append(&out, &ch, 1);
        code = 0;
        clen = 0;
      } else if (clen > 30) {
        throw_io("invalid HTTP/2 HPACK Huffman data");
      }
    }
  }
  if (clen > 7) throw_io("invalid HTTP/2 HPACK Huffman padding");
  if (clen > 0 && code != ((1u << clen) - 1u))
    throw_io("invalid HTTP/2 HPACK Huffman padding");
  if (outLen != NULL) *outLen = out.len;
  char *s = dup_n((const char *)out.data, (size_t)out.len);
  return s;
}

static char *h2_hpack_string(const uint8_t *block, int32_t len, int32_t *pos, int *ok) {
  if (*pos >= len) { *ok = 0; return NULL; }
  int huff = (block[*pos] & 0x80) != 0;
  int32_t slen = h2_get_int(block, len, pos, 7, ok);
  if (!*ok || slen < 0 || *pos + slen > len) { *ok = 0; return NULL; }
  char *s;
  if (huff) {
    s = h2_huff_decode(block + *pos, slen, NULL);
  } else {
    s = dup_n((const char *)block + *pos, (size_t)slen);
  }
  *pos += slen;
  return s;
}

static void h2_dyn_evict(h2_ctx *ctx) {
  while (ctx->ndyn > 0 && ctx->dyn_size > ctx->dyn_max) {
    ctx->ndyn--;
    ctx->dyn_size -= ctx->dyn[ctx->ndyn].size;
    memset(&ctx->dyn[ctx->ndyn], 0, sizeof(h2_dyn_entry));
  }
}

static void h2_dyn_add(h2_ctx *ctx, char *name, char *value) {
  int32_t nlen = (int32_t)strlen(name);
  int32_t vlen = (int32_t)strlen(value);
  int32_t esize = nlen + vlen + 32;
  if (esize > ctx->dyn_max) {
    ctx->ndyn = 0;
    ctx->dyn_size = 0;
    return;
  }
  while (ctx->ndyn > 0 && ctx->dyn_size + esize > ctx->dyn_max) {
    ctx->ndyn--;
    ctx->dyn_size -= ctx->dyn[ctx->ndyn].size;
  }
  if (ctx->ndyn >= 256) {
    int32_t last = ctx->ndyn - 1;
    ctx->dyn_size -= ctx->dyn[last].size;
    ctx->ndyn = last;
  }
  for (int32_t i = ctx->ndyn; i > 0; i--) ctx->dyn[i] = ctx->dyn[i - 1];
  ctx->dyn[0].name = dup_n(name, (size_t)nlen);
  ctx->dyn[0].value = dup_n(value, (size_t)vlen);
  ctx->dyn[0].size = esize;
  ctx->ndyn++;
  ctx->dyn_size += esize;
}

static void h2_table_get(h2_ctx *ctx, int32_t idx, const char **name, const char **value) {
  if (idx >= 1 && idx <= 61) {
    *name = H2_STATIC[idx - 1][0];
    *value = H2_STATIC[idx - 1][1];
    return;
  }
  idx -= 62;
  if (idx < 0 || idx >= ctx->ndyn) throw_io("invalid HTTP/2 HPACK index");
  *name = ctx->dyn[idx].name;
  *value = ctx->dyn[idx].value;
}

static void h2_hpack_decode(h2_ctx *ctx, const uint8_t *block, int32_t len,
                            hc_headers *out, int32_t *statusOut, int *ok) {
  int32_t pos = 0;
  *statusOut = 0;
  while (pos < len && *ok) {
    uint8_t first = block[pos];
    if (first & 0x80) {
      int32_t idx = h2_get_int(block, len, &pos, 7, ok);
      if (!*ok || idx == 0) { *ok = 0; break; }
      const char *name = NULL, *value = NULL;
      h2_table_get(ctx, idx, &name, &value);
      if (name[0] == ':') {
        if (strcmp(name, ":status") == 0) *statusOut = atoi(value);
      } else {
        hc_headers_add(out, name, value);
      }
    } else if ((first & 0xE0) == 0x20) {
      int32_t max = h2_get_int(block, len, &pos, 5, ok);
      if (!*ok) break;
      ctx->dyn_max = max;
      if (ctx->dyn_max < 0) { *ok = 0; break; }
      h2_dyn_evict(ctx);
    } else {
      int prefix = ((first & 0xC0) == 0x40) ? 6 : 4;
      int incremental = (first & 0xC0) == 0x40;
      int32_t idx = h2_get_int(block, len, &pos, prefix, ok);
      if (!*ok) break;
      char *name = NULL;
      if (idx == 0) {
        name = h2_hpack_string(block, len, &pos, ok);
      } else {
        const char *tn = NULL, *tv = NULL;
        h2_table_get(ctx, idx, &tn, &tv);
        name = dup_c(tn);
      }
      if (!*ok || name == NULL) { *ok = 0; break; }
      char *value = h2_hpack_string(block, len, &pos, ok);
      if (!*ok || value == NULL) { *ok = 0; break; }
      if (name[0] == ':') {
        if (strcmp(name, ":status") == 0) *statusOut = atoi(value);
      } else {
        hc_headers_add(out, name, value);
      }
      if (incremental) h2_dyn_add(ctx, name, value);
    }
  }
  if (pos != len) *ok = 0;
}

static void h2_settings_payload(uint8_t *p) {
  /* HEADER_TABLE_SIZE=4096, ENABLE_PUSH=0, INITIAL_WINDOW_SIZE=1048576 */
  static const uint8_t s[18] = {
      0x00, 0x01, 0x00, 0x00, 0x10, 0x00,
      0x00, 0x02, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x04, 0x00, 0x10, 0x00, 0x00};
  memcpy(p, s, 18);
}

static void h2_write_frame(h2_ctx *ctx, uint8_t type, uint8_t flags, uint32_t sid,
                           const uint8_t *payload, int32_t len) {
  uint8_t hdr[9];
  hdr[0] = (uint8_t)((len >> 16) & 0xFF);
  hdr[1] = (uint8_t)((len >> 8) & 0xFF);
  hdr[2] = (uint8_t)(len & 0xFF);
  hdr[3] = type;
  hdr[4] = flags;
  hdr[5] = (uint8_t)((sid >> 24) & 0x7F);
  hdr[6] = (uint8_t)((sid >> 16) & 0xFF);
  hdr[7] = (uint8_t)((sid >> 8) & 0xFF);
  hdr[8] = (uint8_t)(sid & 0xFF);
  io_write(ctx->io, hdr, 9);
  if (len > 0 && payload != NULL) io_write(ctx->io, payload, (size_t)len);
  io_flush(ctx->io);
}

static int h2_read_frame(h2_ctx *ctx, uint8_t *typeOut, uint8_t *flagsOut,
                         uint32_t *sidOut, uint8_t **payloadOut, int32_t *lenOut) {
  uint8_t hdr[9];
  int32_t got = io_read_exact(ctx->io, hdr, 9);
  if (got != 9) {
    if (ctx->io->timedout) throw_timeout("request timed out");
    return 0;
  }
  int32_t len = ((int32_t)hdr[0] << 16) | ((int32_t)hdr[1] << 8) | (int32_t)hdr[2];
  if (len < 0 || len > 16 * 1024 * 1024) throw_io("HTTP/2 frame too large");
  *typeOut = hdr[3];
  *flagsOut = hdr[4];
  *sidOut = (((uint32_t)hdr[5] & 0x7F) << 24) | ((uint32_t)hdr[6] << 16) |
            ((uint32_t)hdr[7] << 8) | (uint32_t)hdr[8];
  uint8_t *payload = (uint8_t *)GC_MALLOC((size_t)len + 1);
  if (len > 0) {
    got = io_read_exact(ctx->io, payload, len);
    if (got != len) {
      if (ctx->io->timedout) throw_timeout("request timed out");
      return 0;
    }
  }
  *payloadOut = payload;
  *lenOut = len;
  return 1;
}

static void h2_window_update(h2_ctx *ctx, uint32_t sid, uint32_t inc) {
  if (inc == 0) return;
  uint8_t p[4] = {(uint8_t)((inc >> 24) & 0x7F), (uint8_t)((inc >> 16) & 0xFF),
                  (uint8_t)((inc >> 8) & 0xFF), (uint8_t)(inc & 0xFF)};
  h2_write_frame(ctx, 8, 0, sid, p, 4);
}

static void h2_send_preface(h2_ctx *ctx) {
  static const char preface[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
  io_write(ctx->io, preface, sizeof preface - 1);
  uint8_t settings[18];
  h2_settings_payload(settings);
  h2_write_frame(ctx, 4, 0, 0, settings, 18);
  /* Raise the connection-level receive window from 65535 to 1048576. */
  h2_window_update(ctx, 0, 1048576 - 65535);
}

static void h2_send_request(h2_ctx *ctx, const char *method, const char *scheme,
                            const char *authority, const char *target, const hc_headers *reqH,
                            const uint8_t *body, int32_t bodyLen, int32_t includeLength) {
  hc_buf hb;
  buf_init(&hb, 256);
  h2_put_header(&hb, ":method", method);
  h2_put_header(&hb, ":scheme", scheme);
  h2_put_header(&hb, ":authority", authority);
  h2_put_header(&hb, ":path", target);
  int hasUA = 0, hasAccept = 0, hasCL = 0;
  for (int32_t i = 0; i < reqH->count; i++) {
    const char *name = reqH->items[i].name;
    if (ci_eq(name, "User-Agent")) hasUA = 1;
    if (ci_eq(name, "Accept")) hasAccept = 1;
    if (ci_eq(name, "Content-Length")) hasCL = 1;
  }
  for (int32_t i = 0; i < reqH->count; i++) {
    const char *name = reqH->items[i].name;
    const char *value = reqH->items[i].value;
    if (ci_eq(name, "Connection") || ci_eq(name, "Upgrade") ||
        ci_eq(name, "HTTP2-Settings") || ci_eq(name, "Transfer-Encoding") ||
        ci_eq(name, "Keep-Alive") || ci_eq(name, "Proxy-Connection") ||
        ci_eq(name, "Host") || ci_eq(name, "Content-Length")) continue;
    if (ci_eq(name, "TE") && !ci_eq(value, "trailers")) continue;
    h2_put_header(&hb, name, value);
  }
  if (!hasUA) h2_put_header(&hb, "user-agent", "Java-http-client/21");
  if (!hasAccept) h2_put_header(&hb, "accept", "*/*");
  if (includeLength && !hasCL) {
    char lenbuf[32];
    snprintf(lenbuf, sizeof lenbuf, "%d", bodyLen);
    h2_put_header(&hb, "content-length", lenbuf);
  }
  int32_t endStream = bodyLen <= 0 ? 1 : 0;
  int32_t off = 0;
  int32_t maxFrame = ctx->peer_max_frame > 0 ? ctx->peer_max_frame : 16384;
  if (maxFrame > 16384) maxFrame = 16384;
  while (off < hb.len || off == 0) {
    int32_t chunk = hb.len - off;
    if (chunk > maxFrame) chunk = maxFrame;
    int last = (off + chunk >= hb.len);
    uint8_t flags = last ? 0x04 : 0x00;
    if (off == 0 && endStream) flags |= 0x01;
    h2_write_frame(ctx, off == 0 ? 1 : 9, flags, 1, hb.data + off, chunk);
    off += chunk;
    if (last) break;
  }
  int32_t pos = 0;
  while (bodyLen > 0 && pos < bodyLen) {
    int32_t chunk = bodyLen - pos;
    if (chunk > maxFrame) chunk = maxFrame;
    int last = pos + chunk >= bodyLen;
    h2_write_frame(ctx, 0, last ? 0x01 : 0x00, 1, body + pos, chunk);
    pos += chunk;
  }
}

static void h2_read_response(h2_ctx *ctx, uint32_t streamId, hc_http_result *res) {
  if (res->body.cap == 0) buf_init(&res->body, 1024);
  uint8_t *hblock = NULL;
  int32_t hblockLen = 0, hblockCap = 0;
  int32_t pendingEnd = 0, gotHeaders = 0, done = 0;
  while (!done) {
    uint8_t type = 0, flags = 0;
    uint32_t sid = 0;
    uint8_t *payload = NULL;
    int32_t plen = 0;
    if (!h2_read_frame(ctx, &type, &flags, &sid, &payload, &plen)) {
      if (ctx->io->timedout) throw_timeout("request timed out");
      throw_io("unexpected end of HTTP/2 response");
    }
    if (type == 4) {
      if (!(flags & 0x01)) {
        for (int32_t i = 0; i + 6 <= plen; i += 6) {
          int id = ((int)payload[i] << 8) | payload[i + 1];
          uint32_t v = ((uint32_t)payload[i + 2] << 24) | ((uint32_t)payload[i + 3] << 16) |
                       ((uint32_t)payload[i + 4] << 8) | payload[i + 5];
          if (id == 5 && v >= 16384 && v <= 16777215) ctx->peer_max_frame = (int32_t)v;
        }
        h2_write_frame(ctx, 4, 0x01, 0, NULL, 0);
      }
      continue;
    }
    if (type == 6) {
      if (!(flags & 0x01) && plen == 8) h2_write_frame(ctx, 6, 0x01, 0, payload, 8);
      continue;
    }
    if (type == 8) continue;
    if (type == 7) {
      if (!done) throw_io("HTTP/2 connection closed by peer");
      continue;
    }
    if (type == 3) {
      if (sid == streamId) throw_io("HTTP/2 stream reset by peer");
      continue;
    }
    if (type == 1 || type == 9) {
      if (sid != streamId) {
        if (type == 1) h2_write_frame(ctx, 3, 0, sid, (uint8_t[]){0, 0, 0, 0}, 4);
        continue;
      }
      const uint8_t *frag = payload;
      int32_t fragLen = plen;
      if (type == 1) {
        int32_t skip = 0;
        if (flags & 0x08) {
          if (plen < 1) throw_io("invalid HTTP/2 HEADERS frame");
          int pad = payload[0];
          skip += 1;
          if (pad > plen - skip) throw_io("invalid HTTP/2 HEADERS padding");
          fragLen = plen - skip - pad;
        }
        if (flags & 0x20) {
          skip += 5;
          if (skip > plen) throw_io("invalid HTTP/2 HEADERS frame");
          fragLen = plen - skip - ((flags & 0x08) ? payload[0] : 0);
        }
        frag = payload + skip;
      }
      if (fragLen > 0) {
        if (hblockLen + fragLen > hblockCap) {
          int32_t ncap = hblockCap > 0 ? hblockCap : 512;
          while (ncap < hblockLen + fragLen) ncap *= 2;
          uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)ncap);
          if (hblockLen > 0) memcpy(grown, hblock, (size_t)hblockLen);
          hblock = grown;
          hblockCap = ncap;
        }
        memcpy(hblock + hblockLen, frag, (size_t)fragLen);
        hblockLen += fragLen;
      }
      if (type == 1 && (flags & 0x01)) pendingEnd = 1;
      if (flags & 0x04) {
        hc_headers decoded;
        memset(&decoded, 0, sizeof decoded);
        int32_t st = 0;
        int ok = 1;
        h2_hpack_decode(ctx, hblock, hblockLen, &decoded, &st, &ok);
        if (!ok) throw_io("invalid HTTP/2 HPACK header block");
        hblockLen = 0;
        if (!gotHeaders && st >= 100 && st < 200) {
          /* Informational headers; wait for the final block. */
        } else if (!gotHeaders) {
          res->status = st;
          for (int32_t i = 0; i < decoded.count; i++)
            hc_headers_add(&res->headers, decoded.items[i].name, decoded.items[i].value);
          gotHeaders = 1;
        } else {
          for (int32_t i = 0; i < decoded.count; i++)
            hc_headers_add(&res->headers, decoded.items[i].name, decoded.items[i].value);
        }
        if (pendingEnd) { done = 1; pendingEnd = 0; }
      }
      continue;
    }
    if (type == 0) {
      if (sid != streamId) continue;
      int32_t skip = 0;
      int32_t dlen = plen;
      if (flags & 0x08) {
        if (plen < 1) throw_io("invalid HTTP/2 DATA frame");
        int pad = payload[0];
        skip = 1;
        if (pad > plen - skip) throw_io("invalid HTTP/2 DATA padding");
        dlen = plen - skip - pad;
      }
      if (dlen > 0) buf_append(&res->body, payload + skip, dlen);
      if (plen > 0) {
        h2_window_update(ctx, 0, (uint32_t)plen);
        if (!(flags & 0x01)) h2_window_update(ctx, streamId, (uint32_t)plen);
      }
      if (flags & 0x01) done = 1;
      continue;
    }
  }
  if (!gotHeaders) throw_io("missing HTTP/2 response headers");
}

static void h2_ctx_init(h2_ctx *ctx, hc_io *io) {
  memset(ctx, 0, sizeof *ctx);
  ctx->io = io;
  ctx->dyn_max = 4096;
  ctx->peer_max_frame = 16384;
}

static void h2_execute_direct(hc_io *io, const char *method, const char *scheme,
                              const char *authority, const char *target, const hc_headers *reqH,
                              const uint8_t *body, int32_t bodyLen, int32_t includeLength,
                              hc_http_result *res) {
  h2_ctx ctx;
  h2_ctx_init(&ctx, io);
  buf_init(&res->body, 1024);
  h2_send_preface(&ctx);
  h2_send_request(&ctx, method, scheme, authority, target, reqH, body, bodyLen, includeLength);
  h2_read_response(&ctx, 1, res);
  res->version = 1;
}

static void h2_execute_after_upgrade(hc_io *io, hc_http_result *res) {
  h2_ctx ctx;
  h2_ctx_init(&ctx, io);
  memset(&res->headers, 0, sizeof res->headers);
  buf_init(&res->body, 1024);
  res->status = 0;
  h2_send_preface(&ctx);
  h2_read_response(&ctx, 1, res);
  res->version = 1;
}

static int32_t is_redirect_status(int32_t code) {
  return code == 301 || code == 302 || code == 303 || code == 307 || code == 308;
}

static char *resolve_redirect(int64_t curUri, const char *loc) {
  int64_t next = jc_uri_resolve_str(curUri, str_cstr(loc));
  if (next == 0) return NULL;
  return to_utf8(jc_uri_toString(next));
}

static int64_t make_uri_from_str(const char *s) {
  return jc_uri_parse_new(str_cstr(s));
}

static int32_t scheme_is_https(const char *scheme) { return ci_eq(scheme, "https"); }

typedef struct hc_conn_ctx {
  hc_io io;
  int32_t use_tls;
  int32_t use_proxy;
  char *proxy_host;
  int32_t proxy_port;
  int64_t ssl_session;
} hc_conn_ctx;

static void conn_open(hc_client_cfg *cfg, const char *scheme, const char *host,
                      int32_t port, int64_t uriObj, hc_conn_ctx *out, int32_t timeoutMs,
                      int32_t offerH2) {
  memset(out, 0, sizeof *out);
  out->io.fd = -1;
  out->io.pos = 0;
  out->io.len = 0;
  char *proxyHost = NULL;
  int32_t proxyPort = 0;
  int useProxy = select_proxy_for(cfg, uriObj, &proxyHost, &proxyPort);
  out->use_proxy = useProxy;
  out->proxy_host = proxyHost;
  out->proxy_port = proxyPort;
  const char *connectHost = useProxy ? proxyHost : host;
  int32_t connectPort = useProxy ? proxyPort : port;
  int fd = jc_net_connect(connectHost, connectPort);
  if (fd < 0) {
    throw_named(timeoutMs > 0 ? "java/net/http/HttpConnectTimeoutException" : "java/net/ConnectException",
                "Connection refused");
    return;
  }
  if (timeoutMs > 0) jc_net_set_timeout(fd, timeoutMs);
  out->io.fd = fd;
  out->use_tls = scheme_is_https(scheme);
  if (out->use_tls && useProxy) {
    /* CONNECT tunnel through the HTTP proxy. */
    char target[768];
    snprintf(target, sizeof target, "%s:%d", host, port);
    char req[2048];
    int n = snprintf(req, sizeof req,
                     "CONNECT %s HTTP/1.1\r\nHost: %s\r\nProxy-Connection: keep-alive\r\n\r\n",
                     target, target);
    jc_net_write_fd(fd, req, n);
    hc_io tmp;
    memset(&tmp, 0, sizeof tmp);
    tmp.fd = fd;
    char line[4096];
    if (io_gets(&tmp, line, sizeof line) == NULL) throw_io("proxy CONNECT failed");
    char *t = trim_inplace(line);
    int code = 0;
    if (sscanf(t, "HTTP/%*d.%*d %d", &code) != 1 || code != 200)
      throw_io("proxy CONNECT failed");
    for (;;) {
      if (io_gets(&tmp, line, sizeof line) == NULL) break;
      char *h = trim_inplace(line);
      if (*h == '\0') break;
    }
  }
  if (out->use_tls) {
    char connectHostBuf[512];
    strip_brackets(host, connectHostBuf, sizeof connectHostBuf);
    int64_t factory = cfg->sslContext != 0 ? jc_sslcontext_getSocketFactory(cfg->sslContext)
                                           : jc_https_getDefaultSSLSocketFactory();
    int64_t verifier = jc_https_getDefaultHostnameVerifier();
    out->io.tls = offerH2
                     ? jc_tls_client_new_alpn(fd, connectHostBuf, port, factory, 1, verifier, 1)
                     : jc_tls_client_new(fd, connectHostBuf, port, factory, 1, verifier);
    out->ssl_session = jc_tls_session_obj(out->io.tls);
  }
}

static void conn_close(hc_conn_ctx *ctx) {
  io_close(&ctx->io);
}

static void write_chunked_body(hc_io *io, const uint8_t *data, int32_t len) {
  int32_t pos = 0;
  while (pos < len) {
    int32_t n = len - pos;
    if (n > 8192) n = 8192;
    io_printf(io, "%x\r\n", n);
    io_write(io, data + pos, (size_t)n);
    io_write(io, "\r\n", 2);
    pos += n;
  }
  io_printf(io, "0\r\n\r\n");
}

static int32_t redirect_allowed(hc_client_cfg *cfg, int32_t status, int32_t fromHttps,
                                int32_t toHttps) {
  if (cfg->followRedirects == 0) return 0;
  if (!is_redirect_status(status)) return 0;
  if (cfg->followRedirects == 2 && fromHttps && !toHttps) return 0;
  return 1;
}

static void apply_redirect_method(int32_t status, char **method, hc_headers *base,
                                  int32_t *dropBody, int64_t *bodyPub) {
  if (status == 303 || ((status == 301 || status == 302) && ci_eq(*method, "POST"))) {
    *method = dup_c("GET");
    *dropBody = 1;
    hc_headers_remove_ci(base, "Content-Length");
    hc_headers_remove_ci(base, "Content-Type");
    hc_headers_remove_ci(base, "Transfer-Encoding");
    (void)bodyPub;
  }
}

static int64_t hc_execute(int64_t clientObj, int64_t reqObj, int64_t handlerObj) {
  if (clientObj == 0 || reqObj == 0 || handlerObj == 0) jc_throw_null();
  hc_client_cfg *cfg = client_cfg_of(clientObj);
  if (cfg->closed) throw_ise("client is closed");
  hc_req *req = req_of(reqObj);
  if (req->uri == 0) throw_ise("uri not set");
  const char *scheme0 = to_utf8(jc_uri_getScheme(req->uri));
  if (scheme0 == NULL || (!ci_eq(scheme0, "http") && !ci_eq(scheme0, "https"))) {
    throw_iae("URI scheme must be http or https");
  }
  hc_headers base;
  hc_headers_copy(&base, &req->headers);
  char *method = dup_c(to_utf8(req->method));
  int32_t dropBody = 0;
  int64_t curUri = req->uri;
  int64_t previousResp = 0;
  int32_t timeoutMs = 0;
  if (req->timeout != 0) timeoutMs = duration_ms(req->timeout);
  else if (cfg->connectTimeoutMs > 0) timeoutMs = cfg->connectTimeoutMs;
  int64_t authValue = 0;
  int64_t proxyAuthValue = 0;
  int32_t redirects = 0;
  int32_t maxRedirects = 20;
  const char *redirectProp = NULL;
  (void)redirectProp;
  /* Determine redirect retry limit from system property. */
  {
    int64_t v = jc_system_getProperty(str_cstr("jdk.httpclient.redirects.retrylimit"));
    if (v != 0) {
      int n = atoi(to_utf8(v));
      if (n > 0) maxRedirects = n;
    }
  }

  int32_t wantH2 = (req->version == 1 || (req->version < 0 && cfg->version == 1));
  for (;;) {
    int32_t authRetry = 0;
    hc_http_result res;
    int64_t respUri = curUri;
    hc_headers respH;
    hc_conn_ctx ctx;
    memset(&res, 0, sizeof res);
    memset(&respH, 0, sizeof respH);

    char *scheme = to_utf8(jc_uri_getScheme(curUri));
    char *hostBracket = to_utf8(jc_uri_getHost(curUri));
    if (hostBracket == NULL || hostBracket[0] == '\0') throw_iae("URI has no host");
    int32_t port = jc_uri_getPort(curUri);
    int32_t secure = scheme_is_https(scheme);
    if (port < 0) port = secure ? 443 : 80;
    char hostBuf[512];
    strip_brackets(hostBracket, hostBuf, sizeof hostBuf);
    int64_t pathObj = jc_uri_getRawPath(curUri);
    int64_t queryObj = jc_uri_getRawQuery(curUri);
    char *path = pathObj != 0 ? to_utf8(pathObj) : dup_c("/");
    if (path[0] == '\0') path = dup_c("/");
    char *query = queryObj != 0 ? to_utf8(queryObj) : NULL;
    size_t targetCap = strlen(path) + (query ? strlen(query) + 2 : 0) + 1;
    char *target = (char *)GC_MALLOC(targetCap);
    if (query != NULL) snprintf(target, targetCap, "%s?%s", path, query);
    else snprintf(target, targetCap, "%s", path);
    int32_t defaultPort = secure ? 443 : 80;
    char hostHeader[768];
    if (port != defaultPort) snprintf(hostHeader, sizeof hostHeader, "%s:%d", hostBracket, port);
    else snprintf(hostHeader, sizeof hostHeader, "%s", hostBracket);

    hc_headers reqH;
    hc_headers_copy(&reqH, &base);
    int64_t cookieHandler = cfg->cookieHandlerSet ? cfg->cookieHandler : jc_cookiehandler_getDefault();
    apply_cookies(cookieHandler, curUri, &reqH);
    if (authValue != 0 && !hc_headers_has(&reqH, "Authorization"))
      hc_headers_add(&reqH, "Authorization", to_utf8(authValue));
    if (proxyAuthValue != 0 && !hc_headers_has(&reqH, "Proxy-Authorization"))
      hc_headers_add(&reqH, "Proxy-Authorization", to_utf8(proxyAuthValue));

    conn_open(cfg, scheme, hostBuf, port, curUri, &ctx, timeoutMs, wantH2);
    hc_io *io = &ctx.io;
    int32_t useH2 = 0;
    if (wantH2 && ctx.use_tls) {
      const char *alpn = jc_tls_selected_protocol(ctx.io.tls);
      if (alpn != NULL && strcmp(alpn, "h2") == 0) useH2 = 1;
    }

    int32_t bodyLen = 0, bodyKnown = 0;
    int64_t bodyArr = 0;
    const uint8_t *bodyData = NULL;
    if (!dropBody) {
      bodyArr = pub_resolve(req->body != 0 ? req->body : jc_hc_bp_noBody(), &bodyLen, &bodyKnown);
      bodyData = array_bytes(bodyArr, &bodyLen);
    }
    int32_t sendChunked = !dropBody && !bodyKnown;
    int32_t bodyExplicit = !dropBody && req->body != 0;
    int32_t pubKind = 0;
    if (req->body != 0) pubKind = is_our_pub(req->body) ? pub_of(req->body)->kind : 1;
    int32_t hasBody = !dropBody &&
                      (bodyLen > 0 || (bodyExplicit && pubKind != 0) ||
                       (bodyExplicit && (ci_eq(method, "POST") || ci_eq(method, "PUT") ||
                                         ci_eq(method, "PATCH"))));
    int32_t methodAllowsBody = !(ci_eq(method, "GET") || ci_eq(method, "HEAD"));
    (void)methodAllowsBody;
    int32_t includeLength = !dropBody && hasBody;

    if (useH2) {
      h2_execute_direct(io, method, scheme, hostHeader, target, &reqH, bodyData, bodyLen,
                        includeLength, &res);
    } else {
      int32_t tryH2c = wantH2 && !secure && !ctx.use_proxy;
      if (ctx.use_proxy && !secure) {
        io_printf(io, "%s %s://%s%s HTTP/1.1\r\n", method, scheme, hostHeader, target);
      } else {
        io_printf(io, "%s %s HTTP/1.1\r\n", method, target);
      }
      if (!hc_headers_has(&reqH, "Host")) io_printf(io, "Host: %s\r\n", hostHeader);
      if (!hc_headers_has(&reqH, "Connection")) {
        if (tryH2c) io_printf(io, "Connection: Upgrade, HTTP2-Settings\r\n");
        else io_printf(io, "Connection: close\r\n");
      }
      if (tryH2c) {
        io_printf(io, "Upgrade: h2c\r\n");
        io_printf(io, "HTTP2-Settings: %s\r\n", H2_SETTINGS_B64);
      }
      if (!hc_headers_has(&reqH, "User-Agent")) io_printf(io, "User-Agent: Java-http-client/21\r\n");
      if (!hc_headers_has(&reqH, "Accept")) io_printf(io, "Accept: */*\r\n");
      if (req->expectContinue && !hc_headers_has(&reqH, "Expect"))
        io_printf(io, "Expect: 100-continue\r\n");
      if (!dropBody && hasBody && !sendChunked) {
        if (!hc_headers_has(&reqH, "Content-Length"))
          io_printf(io, "Content-Length: %d\r\n", bodyLen);
      } else if (sendChunked) {
        if (!hc_headers_has(&reqH, "Transfer-Encoding"))
          io_printf(io, "Transfer-Encoding: chunked\r\n");
      }
      for (int32_t i = 0; i < reqH.count; i++) {
        const char *name = reqH.items[i].name;
        if (sendChunked && ci_eq(name, "Content-Length")) continue;
        io_printf(io, "%s: %s\r\n", name, reqH.items[i].value);
      }
      io_printf(io, "\r\n");
      if (!dropBody) {
        if (sendChunked) {
          write_chunked_body(io, bodyData, bodyLen);
        } else if (bodyLen > 0 && bodyData != NULL) {
          io_write(io, bodyData, (size_t)bodyLen);
        }
      }
      io_flush(io);

      if (tryH2c) {
        read_http_response_head(io, &res);
        const char *up = hc_headers_get(&res.headers, "Upgrade");
        int upgradeH2c = res.status == 101 && up != NULL && ci_eq(up, "h2c");
        if (upgradeH2c) {
          h2_execute_after_upgrade(io, &res);
        } else {
          read_http_response_body(io, &res, method);
        }
      } else {
        read_http_response(io, &res, method);
      }
    }
    respH = res.headers;
    store_cookies(cookieHandler, curUri, &respH);

    if ((res.status == 401 || res.status == 407) && !authRetry &&
        (res.status == 407 ? proxyAuthValue == 0 : authValue == 0)) {
      int isProxy = res.status == 407;
      const char *challengeName = isProxy ? "Proxy-Authenticate" : "WWW-Authenticate";
      const char *challenge = hc_headers_get(&respH, challengeName);
      if (challenge != NULL) {
        int64_t authObj = cfg->authenticator != 0 ? cfg->authenticator : jc_authenticator_getDefault();
        int64_t val = hc_auth_basic(authObj, curUri, isProxy, str_cstr(challenge));
        if (val != 0) {
          if (isProxy) proxyAuthValue = val;
          else authValue = val;
          authRetry = 1;
          conn_close(&ctx);
          continue;
        }
      }
    }

    /* Redirect handling. */
    if (is_redirect_status(res.status) && cfg->followRedirects != 0) {
      const char *loc = hc_headers_get(&respH, "Location");
      if (loc != NULL && loc[0] != '\0') {
        char *nextStr = resolve_redirect(curUri, loc);
        if (nextStr != NULL) {
          int64_t nextUri = make_uri_from_str(nextStr);
          const char *nextScheme = to_utf8(jc_uri_getScheme(nextUri));
          if (nextScheme != NULL &&
              redirect_allowed(cfg, res.status, secure, scheme_is_https(nextScheme))) {
            redirects++;
            if (redirects > maxRedirects) {
              conn_close(&ctx);
              throw_io("too many redirects");
            }
            int64_t respHObj = new_http_headers_obj(&respH);
            previousResp = make_response_obj(res.status, respHObj, 0, reqObj, curUri,
                                             res.version, previousResp, ctx.ssl_session);
            int64_t oldUri = curUri;
            char *oldHost = to_utf8(jc_uri_getHost(oldUri));
            char *newHost = to_utf8(jc_uri_getHost(nextUri));
            if (oldHost == NULL || newHost == NULL || !ci_eq(oldHost, newHost)) {
              authValue = 0;
              hc_headers_remove_ci(&base, "Authorization");
            }
            apply_redirect_method(res.status, &method, &base, &dropBody, &req->body);
            curUri = nextUri;
            conn_close(&ctx);
            continue;
          } else {
            conn_close(&ctx);
            /* Not allowed (e.g. redirect disabled by policy) -> final response. */
          }
        } else {
          conn_close(&ctx);
        }
      } else {
        conn_close(&ctx);
      }
    } else {
      conn_close(&ctx);
    }

    /* Decode body using the supplied handler. */
    int64_t bodyObj = 0;
    jc_class *hk = jc_class_of(handlerObj);
    if (hk != NULL && strcmp(hk->name, "jc/HttpBodyHandler") == 0) {
      hc_bh *bh = bh_of(handlerObj);
      bodyObj = decode_body(bh, &respH, res.body.data, res.body.len);
    } else {
      int64_t headersObj = new_http_headers_obj(&respH);
      int32_t respVersion = res.version;
      int64_t info = jc_hc_make_info(res.status, headersObj, respVersion);
      int64_t sub = 0;
      int st = hc_call_iface(handlerObj, "java/net/http/HttpResponse$BodyHandler", "apply",
                             "(Ljava/net/http/HttpResponse$ResponseInfo;)Ljava/net/http/HttpResponse$BodySubscriber;",
                             &info, 1, &sub);
      hc_throw_exc(st, sub);
      if (st == 1 && sub != 0) {
        int64_t subObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/HttpSubscription"));
        int64_t out = 0;
        st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onSubscribe",
                           "(Ljava/util/concurrent/Flow$Subscription;)V", &subObj, 1, &out);
        hc_throw_exc(st, out);
        int64_t list = new_array_list();
        jc_array *arr = (jc_array *)jc_newarray(jc_class_for_name("[B"), res.body.len, 1);
        if (res.body.len > 0) memcpy(arr->data, res.body.data, (size_t)res.body.len);
        jc_list_add(list, jc_bb_wrap((int64_t)(intptr_t)arr));
        st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onNext",
                           "(Ljava/lang/Object;)V", &list, 1, &out);
        hc_throw_exc(st, out);
        st = hc_call_iface(sub, "java/util/concurrent/Flow$Subscriber", "onComplete", "()V",
                           NULL, 0, &out);
        hc_throw_exc(st, out);
        int64_t stage = 0;
        st = hc_call_iface(sub, "java/net/http/HttpResponse$BodySubscriber", "getBody",
                           "()Ljava/util/concurrent/CompletionStage;", NULL, 0, &stage);
        hc_throw_exc(st, stage);
        if (st == 1 && stage != 0) {
          jc_class *sk = jc_class_of(stage);
          int isCf = 0;
          jc_class *cfk = jc_class_for_name("java/util/concurrent/CompletableFuture");
          for (jc_class *c = sk; c != NULL; c = c->super)
            if (cfk != NULL && c == cfk) { isCf = 1; break; }
          if (isCf) bodyObj = jc_cf_join(stage);
          else bodyObj = stage;
        }
      }
    }
    int64_t headersObj = new_http_headers_obj(&respH);
    int32_t respVersion = res.version;
    int64_t respObj = make_response_obj(res.status, headersObj, bodyObj, reqObj, curUri,
                                        respVersion, previousResp, ctx.ssl_session);
    return respObj;
  }
}

static int64_t hc_send_fn(int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4,
                          int64_t a5, int64_t a6, int64_t a7) {
  (void)a3; (void)a4; (void)a5; (void)a6; (void)a7;
  return hc_execute(a0, a1, a2);
}

int64_t jc_hc_client_send(int64_t clientObj, int64_t reqObj, int64_t handlerObj, int64_t push) {
  (void)push;
  return hc_execute(clientObj, reqObj, handlerObj);
}

typedef struct hc_async_job {
  int64_t client;
  int64_t req;
  int64_t handler;
  int64_t future;
} hc_async_job;

static int hc_spawn_detached(pthread_t *t, void *(*fn)(void *), void *arg) {
#ifndef JC_NO_GC
  return GC_pthread_create(t, NULL, fn, arg);
#else
  return pthread_create(t, NULL, fn, arg);
#endif
}

static void hc_detach(pthread_t t) {
#ifndef JC_NO_GC
  GC_pthread_detach(t);
#else
  pthread_detach(t);
#endif
}

static void *hc_send_worker(void *arg) {
  hc_async_job *job = (hc_async_job *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  int64_t args[3] = {job->client, job->req, job->handler};
  int64_t out = 0;
  int err = jc_call_with_loader_caught(NULL, (void *)hc_send_fn, args, 3, &out);
  if (err) {
    if (out == 0) out = new_exception("java/io/IOException", "request failed");
    jc_cf_completeExceptionally(job->future, out);
  } else {
    jc_cf_complete(job->future, out);
  }
  jc_safepoint_unregister_current();
  return NULL;
}

int64_t jc_hc_client_sendAsync(int64_t clientObj, int64_t reqObj, int64_t handlerObj, int64_t push) {
  (void)push;
  if (clientObj == 0 || reqObj == 0 || handlerObj == 0) jc_throw_null();
  int64_t future = new_cf_obj();
  hc_async_job *job = (hc_async_job *)GC_MALLOC(sizeof(hc_async_job));
  job->client = clientObj;
  job->req = reqObj;
  job->handler = handlerObj;
  job->future = future;
  pthread_t tid;
  if (hc_spawn_detached(&tid, hc_send_worker, job) != 0) {
    hc_async_job stackJob = *job;
    hc_send_worker(&stackJob);
  } else {
    hc_detach(tid);
  }
  return future;
}

/* ------------------------------------------------------------- WebSocket */

typedef struct hc_ws_frame_ctx {
  int32_t fd;
  void *tls;
  int64_t listener;
  int32_t inputClosed;
  int32_t outputClosed;
  int32_t sendOpcode;
  int32_t aborted;
  int32_t closed;
  int64_t subprotocol;
  int64_t wsObj;
  int64_t sslSession;
  hc_io *io;
  pthread_mutex_t mu;
  int64_t demand;
} hc_ws_frame_ctx;

typedef struct hc_ws_builder {
  int64_t client;
  hc_headers headers;
  int64_t subprotocols;
  int64_t timeoutObj;
  int32_t timeoutMs;
} hc_ws_builder;

typedef struct hc_ws_job {
  int64_t client;
  int64_t uri;
  int64_t listener;
  int64_t future;
  hc_headers headers;
  int64_t subprotocols;
  int32_t timeoutMs;
} hc_ws_job;

static hc_ws_frame_ctx *ws_of(int64_t o) {
  if (o == 0) jc_throw_null();
  hc_ws_frame_ctx *w = *(hc_ws_frame_ctx **)((char *)(intptr_t)o + 8);
  if (w == NULL) jc_throw_null();
  return w;
}

static void ws_random_bytes(uint8_t *out, size_t n) {
  static int seeded = 0;
  if (!seeded) {
    srand((unsigned)(time(NULL) ^ (unsigned)(intptr_t)out));
    seeded = 1;
  }
  for (size_t i = 0; i < n; i++) out[i] = (uint8_t)(rand() & 0xff);
}

static int ws_write_all(hc_ws_frame_ctx *w, const void *data, size_t n) {
  if (w->aborted || w->closed || w->fd < 0) return -1;
  if (w->tls != NULL) {
    jc_tls_write(w->tls, data, (int32_t)n);
    jc_tls_flush(w->tls);
    return 0;
  }
  int32_t r = jc_net_write_fd(w->fd, data, (int32_t)n);
  return r < 0 ? -1 : 0;
}

static int ws_send_frame_locked(hc_ws_frame_ctx *w, int32_t fin, int32_t opcode,
                                const uint8_t *data, int32_t len) {
  if (w->aborted || w->closed || (w->outputClosed && opcode != 8)) return -1;
  uint8_t hdr[14];
  int32_t hpos = 0;
  hdr[hpos++] = (uint8_t)((fin ? 0x80 : 0) | (opcode & 0x0F));
  int32_t maskBit = 0x80;
  if (len < 126) {
    hdr[hpos++] = (uint8_t)(maskBit | len);
  } else if (len < 65536) {
    hdr[hpos++] = (uint8_t)(maskBit | 126);
    hdr[hpos++] = (uint8_t)((len >> 8) & 0xFF);
    hdr[hpos++] = (uint8_t)(len & 0xFF);
  } else {
    hdr[hpos++] = (uint8_t)(maskBit | 127);
    for (int i = 7; i >= 0; i--) hdr[hpos++] = (uint8_t)(((uint64_t)len >> (i * 8)) & 0xFF);
  }
  uint8_t mask[4];
  ws_random_bytes(mask, 4);
  for (int i = 0; i < 4; i++) hdr[hpos++] = mask[i];
  if (ws_write_all(w, hdr, (size_t)hpos) < 0) return -1;
  if (len > 0) {
    uint8_t *masked = (uint8_t *)GC_MALLOC((size_t)len);
    for (int32_t i = 0; i < len; i++) masked[i] = data[i] ^ mask[i & 3];
    int rc = ws_write_all(w, masked, (size_t)len);
    if (rc < 0) return -1;
  }
  if (opcode == 8) w->outputClosed = 1;
  return 0;
}

static int ws_send_frame(hc_ws_frame_ctx *w, int32_t opcode, const uint8_t *data, int32_t len) {
  pthread_mutex_lock(&w->mu);
  int rc = ws_send_frame_locked(w, 1, opcode, data, len);
  pthread_mutex_unlock(&w->mu);
  return rc;
}

static int ws_send_data(hc_ws_frame_ctx *w, int32_t opcode, const uint8_t *data, int32_t len,
                        int32_t last) {
  pthread_mutex_lock(&w->mu);
  if (w->aborted || w->closed || w->outputClosed) {
    pthread_mutex_unlock(&w->mu);
    return -1;
  }
  int32_t wireOpcode = opcode;
  if (w->sendOpcode != 0) {
    wireOpcode = 0;
  } else if (!last) {
    w->sendOpcode = opcode;
  }
  int rc = ws_send_frame_locked(w, last != 0, wireOpcode, data, len);
  if (rc == 0 && last) w->sendOpcode = 0;
  pthread_mutex_unlock(&w->mu);
  return rc;
}

static int32_t bb_to_bytes(int64_t bbObj, uint8_t **out, int32_t *len) {
  if (bbObj == 0) return 0;
  jc_class *k = jc_class_of(bbObj);
  if (k == NULL || strcmp(k->name, "java/nio/ByteBuffer") != 0) return 0;
  int64_t arr = jc_bb_array(bbObj);
  if (arr == 0) return 0;
  int32_t pos = jc_bb_position(bbObj);
  int32_t lim = jc_bb_limit(bbObj);
  int32_t alen = 0;
  const uint8_t *data = array_bytes(arr, &alen);
  if (pos < 0) pos = 0;
  if (lim > alen) lim = alen;
  if (lim < pos) lim = pos;
  int32_t n = lim - pos;
  uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(copy, data + pos, (size_t)n);
  *out = copy;
  *len = n;
  return 1;
}

static int64_t ws_completed_future_ws(int64_t wsObj) {
  int64_t fut = new_cf_obj();
  jc_cf_complete(fut, wsObj);
  return fut;
}

static int64_t ws_failed_future(const char *cls, const char *msg) {
  int64_t fut = new_cf_obj();
  int64_t ex = new_exception(cls, msg);
  jc_cf_completeExceptionally(fut, ex);
  return fut;
}

static void *ws_reader_main(void *arg);

static void ws_call_open(hc_ws_frame_ctx *w) {
  int64_t out = 0;
  int st = hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onOpen",
                         "(Ljava/net/http/WebSocket;)V", &w->wsObj, 1, &out);
  if (st < 0) {
    char msg[256];
    snprintf(msg, sizeof msg, "onOpen failed: %s", out ? to_utf8(jc_throwable_to_string(out)) : "");
    throw_io(msg);
  }
}

static int ws_read_frame(hc_ws_frame_ctx *w, uint8_t *finOut, int32_t *opcodeOut, uint8_t **dataOut,
                         int32_t *lenOut) {
  hc_io *io = w->io;
  int32_t b0 = io_getc(io);
  int32_t b1 = io_getc(io);
  if (b0 < 0 || b1 < 0) return 0;
  *finOut = (b0 & 0x80) != 0;
  *opcodeOut = b0 & 0x0F;
  int32_t masked = (b1 & 0x80) != 0;
  uint64_t len = b1 & 0x7F;
  if (len == 126) {
    int32_t a = io_getc(io), b = io_getc(io);
    if (a < 0 || b < 0) return 0;
    len = ((uint64_t)a << 8) | (uint64_t)b;
  } else if (len == 127) {
    len = 0;
    for (int i = 0; i < 8; i++) {
      int32_t c = io_getc(io);
      if (c < 0) return 0;
      len = (len << 8) | (uint64_t)c;
    }
  }
  uint8_t mask[4] = {0, 0, 0, 0};
  if (masked) {
    for (int i = 0; i < 4; i++) {
      int32_t c = io_getc(io);
      if (c < 0) return 0;
      mask[i] = (uint8_t)c;
    }
  }
  if (len > 64u * 1024u * 1024u) return 0;
  uint8_t *data = (uint8_t *)GC_MALLOC((size_t)len + 1);
  if (len > 0) {
    int32_t got = io_read_exact(io, data, (int32_t)len);
    if ((uint64_t)got != len) return 0;
    if (masked) for (uint64_t i = 0; i < len; i++) data[i] ^= mask[i & 3];
  }
  *dataOut = data;
  *lenOut = (int32_t)len;
  return 1;
}

static void ws_call_listener_text(hc_ws_frame_ctx *w, const char *data, int32_t len, int32_t last) {
  int64_t s = jc_string_from_utf8(data, len);
  int64_t args[3] = {w->wsObj, s, last ? 1 : 0};
  int64_t out = 0;
  int st = hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onText",
                         "(Ljava/net/http/WebSocket;Ljava/lang/CharSequence;Z)Ljava/util/concurrent/CompletionStage;",
                         args, 3, &out);
  if (st < 0) jc_throw(out);
}
static void ws_call_listener_binary(hc_ws_frame_ctx *w, const uint8_t *data, int32_t len, int32_t last) {
  int64_t arr = new_bytes(data, len);
  int64_t bb = jc_bb_wrap(arr);
  int64_t args[3] = {w->wsObj, bb, last ? 1 : 0};
  int64_t out = 0;
  int st = hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onBinary",
                         "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;Z)Ljava/util/concurrent/CompletionStage;",
                         args, 3, &out);
  if (st < 0) jc_throw(out);
}
static void ws_call_listener_ping(hc_ws_frame_ctx *w, const uint8_t *data, int32_t len, int isPong) {
  int64_t arr = new_bytes(data, len);
  int64_t bb = jc_bb_wrap(arr);
  int64_t args[2] = {w->wsObj, bb};
  int64_t out = 0;
  const char *name = isPong ? "onPong" : "onPing";
  int st = hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", name,
                         "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletionStage;",
                         args, 2, &out);
  if (st < 0) jc_throw(out);
}
static void ws_call_listener_close(hc_ws_frame_ctx *w, int32_t code, const char *reason) {
  int64_t s = str_cstr(reason);
  int64_t args[3] = {w->wsObj, code, s};
  int64_t out = 0;
  int st = hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onClose",
                         "(Ljava/net/http/WebSocket;ILjava/lang/String;)Ljava/util/concurrent/CompletionStage;",
                         args, 3, &out);
  if (st < 0) jc_throw(out);
}
static void ws_call_listener_error(hc_ws_frame_ctx *w, int64_t err) {
  int64_t args[2] = {w->wsObj, err};
  int64_t out = 0;
  int st = hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onError",
                         "(Ljava/net/http/WebSocket;Ljava/lang/Throwable;)V", args, 2, &out);
  if (st < 0) jc_throw(out);
}

static void *ws_read_loop(void *arg) {
  hc_ws_frame_ctx *w = (hc_ws_frame_ctx *)arg;
  int32_t msgOpcode = 0;
  int32_t closeCode = 1006;
  char closeReason[256] = "";
  for (;;) {
    uint8_t fin = 0;
    int32_t opcode = 0, len = 0;
    uint8_t *data = NULL;
    /* Read frame while catching Java exceptions from callbacks below. */
    int ok = ws_read_frame(w, &fin, &opcode, &data, &len);
    if (!ok) {
      if (!w->aborted && !w->inputClosed) {
        int64_t ex = new_exception("java/io/IOException", "WebSocket read failed");
        int64_t args[2] = {w->wsObj, ex};
        int64_t out = 0;
        hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onError",
                      "(Ljava/net/http/WebSocket;Ljava/lang/Throwable;)V", args, 2, &out);
      }
      break;
    }
    if (opcode == 8) {
      if (len >= 2) closeCode = ((int)data[0] << 8) | data[1];
      int32_t rn = len > 2 ? len - 2 : 0;
      if (rn > (int32_t)sizeof closeReason - 1) rn = (int32_t)sizeof closeReason - 1;
      if (rn > 0) memcpy(closeReason, data + 2, (size_t)rn);
      closeReason[rn] = '\0';
      w->inputClosed = 1;
      if (!w->outputClosed) ws_send_frame(w, 8, data, len);
      int64_t out = 0;
      int64_t args[3] = {w->wsObj, closeCode, str_cstr(closeReason)};
      hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onClose",
                    "(Ljava/net/http/WebSocket;ILjava/lang/String;)Ljava/util/concurrent/CompletionStage;",
                    args, 3, &out);
      break;
    }
    if (opcode == 9) {
      ws_send_frame(w, 10, data, len);
      int64_t arr = new_bytes(data, len);
      int64_t bb = jc_bb_wrap(arr);
      int64_t args[2] = {w->wsObj, bb};
      int64_t out = 0;
      hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onPing",
                    "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletionStage;",
                    args, 2, &out);
      continue;
    }
    if (opcode == 10) {
      int64_t arr = new_bytes(data, len);
      int64_t bb = jc_bb_wrap(arr);
      int64_t args[2] = {w->wsObj, bb};
      int64_t out = 0;
      hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onPong",
                    "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;)Ljava/util/concurrent/CompletionStage;",
                    args, 2, &out);
      continue;
    }
    if (opcode == 1 || opcode == 2) msgOpcode = opcode;
    else if (opcode == 0) opcode = msgOpcode;
    if (opcode == 1) {
      int64_t s = jc_string_from_utf8((const char *)data, len);
      int64_t args[3] = {w->wsObj, s, fin ? 1 : 0};
      int64_t out = 0;
      hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onText",
                    "(Ljava/net/http/WebSocket;Ljava/lang/CharSequence;Z)Ljava/util/concurrent/CompletionStage;",
                    args, 3, &out);
    } else if (opcode == 2) {
      int64_t arr = new_bytes(data, len);
      int64_t bb = jc_bb_wrap(arr);
      int64_t args[3] = {w->wsObj, bb, fin ? 1 : 0};
      int64_t out = 0;
      hc_call_iface(w->listener, "java/net/http/WebSocket$Listener", "onBinary",
                    "(Ljava/net/http/WebSocket;Ljava/nio/ByteBuffer;Z)Ljava/util/concurrent/CompletionStage;",
                    args, 3, &out);
    }
    if (fin) msgOpcode = 0;
  }
  pthread_mutex_lock(&w->mu);
  w->closed = 1;
  w->inputClosed = 1;
  int fd = w->fd;
  void *tls = w->tls;
  w->fd = -1;
  w->tls = NULL;
  pthread_mutex_unlock(&w->mu);
  if (tls != NULL) jc_tls_close(tls);
  else if (fd >= 0) jc_net_close_fd(fd);
  return NULL;
}

static void *ws_handshake_job(void *arg) {
  hc_ws_job *job = (hc_ws_job *)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  int64_t wsObj = 0;
  int64_t exc = 0;
  int64_t args[2] = {job->client, job->uri};
  (void)args;
  /* Do the handshake synchronously in this worker thread. */
  int64_t caught = 0;
  int err = 0;
  /* Inline handshake with a setjmp frame so failures complete the future. */
  jc_frame *frame = (jc_frame *)jc_frame_push();
  jc_frame_arm();
  if (setjmp(frame->env) == 0) {
    const char *scheme = to_utf8(jc_uri_getScheme(job->uri));
    if (scheme == NULL || (!ci_eq(scheme, "ws") && !ci_eq(scheme, "wss") && !ci_eq(scheme, "http") && !ci_eq(scheme, "https"))) {
      throw_iae("invalid WebSocket URI scheme");
    }
    int32_t secure = ci_eq(scheme, "wss") || ci_eq(scheme, "https");
    char *hostBracket = to_utf8(jc_uri_getHost(job->uri));
    if (hostBracket == NULL || hostBracket[0] == '\0') {
      throw_iae("WebSocket URI has no host");
    }
    int32_t port = jc_uri_getPort(job->uri);
    if (port < 0) port = secure ? 443 : 80;
    char hostBuf[512];
    strip_brackets(hostBracket, hostBuf, sizeof hostBuf);
    int32_t timeoutMs = job->timeoutMs;
    if (timeoutMs <= 0) timeoutMs = client_cfg_of(job->client)->connectTimeoutMs;
    int fd = jc_net_connect(hostBuf, port);
    if (fd < 0) {
      throw_named("java/io/IOException", "WebSocket connect failed");
    }
    if (timeoutMs > 0) jc_net_set_timeout(fd, timeoutMs);
    hc_io *io = (hc_io *)GC_MALLOC(sizeof(hc_io));
    memset(io, 0, sizeof *io);
    io->fd = fd;
    if (secure) {
      hc_client_cfg *cfg = client_cfg_of(job->client);
      int64_t factory = cfg->sslContext != 0 ? jc_sslcontext_getSocketFactory(cfg->sslContext)
                                             : jc_https_getDefaultSSLSocketFactory();
      int64_t verifier = jc_https_getDefaultHostnameVerifier();
      io->tls = jc_tls_client_new(fd, hostBuf, port, factory, 1, verifier);
    }
    uint8_t keyRaw[16];
    ws_random_bytes(keyRaw, sizeof keyRaw);
    int64_t key = base64_raw(keyRaw, sizeof keyRaw);
    int64_t pathObj = jc_uri_getRawPath(job->uri);
    int64_t queryObj = jc_uri_getRawQuery(job->uri);
    char *path = pathObj != 0 ? to_utf8(pathObj) : dup_c("/");
    if (path[0] == '\0') path = dup_c("/");
    char *query = queryObj != 0 ? to_utf8(queryObj) : NULL;
    size_t cap = strlen(path) + (query ? strlen(query) + 2 : 0) + 1;
    char *target = (char *)GC_MALLOC(cap);
    if (query != NULL) snprintf(target, cap, "%s?%s", path, query);
    else snprintf(target, cap, "%s", path);
    int32_t defaultPort = secure ? 443 : 80;
    char hostHeader[768];
    if (port != defaultPort) snprintf(hostHeader, sizeof hostHeader, "%s:%d", hostBracket, port);
    else snprintf(hostHeader, sizeof hostHeader, "%s", hostBracket);
    io_printf(io, "GET %s HTTP/1.1\r\n", target);
    io_printf(io, "Host: %s\r\n", hostHeader);
    io_printf(io, "Upgrade: websocket\r\n");
    io_printf(io, "Connection: Upgrade\r\n");
    io_printf(io, "Sec-WebSocket-Key: %s\r\n", to_utf8(key));
    io_printf(io, "Sec-WebSocket-Version: 13\r\n");
    if (job->subprotocols != 0) {
      jc_list *sl = (jc_list *)(intptr_t)job->subprotocols;
      if (sl->size > 0) {
        int64_t sb = jc_sb_new();
        for (int32_t i = 0; i < sl->size; i++) {
          if (i > 0) jc_sb_append_str(sb, str_cstr(", "));
          jc_sb_append_str(sb, sl->elems[i]);
        }
        io_printf(io, "Sec-WebSocket-Protocol: %s\r\n", to_utf8(jc_sb_to_string(sb)));
      }
    }
    for (int32_t i = 0; i < job->headers.count; i++)
      io_printf(io, "%s: %s\r\n", job->headers.items[i].name, job->headers.items[i].value);
    io_printf(io, "\r\n");
    io_flush(io);
    char line[8192];
    if (io_gets(io, line, sizeof line) == NULL) {
      throw_named("java/net/http/WebSocketHandshakeException", "handshake failed");
    }
    char *statusLine = trim_inplace(line);
    int code = 0;
    if (sscanf(statusLine, "HTTP/%*d.%*d %d", &code) != 1 || code != 101) {
      throw_named("java/net/http/WebSocketHandshakeException", "websocket handshake rejected");
    }
    hc_headers respH;
    memset(&respH, 0, sizeof respH);
    for (;;) {
      if (io_gets(io, line, sizeof line) == NULL) break;
      char *t = trim_inplace(line);
      if (*t == '\0') break;
      char *colon = strchr(t, ':');
      if (colon == NULL) continue;
      *colon = '\0';
      hc_headers_add(&respH, trim_inplace(t), trim_inplace(colon + 1));
    }
    {
      const char *accept = hc_headers_get(&respH, "Sec-WebSocket-Accept");
      const char *keyStr = to_utf8(key);
      size_t klen = strlen(keyStr) + strlen("258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
      char *kbuf = (char *)GC_MALLOC(klen + 1);
      snprintf(kbuf, klen + 1, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", keyStr);
      uint8_t digest[20];
      jc_hash_data(2, kbuf, klen, digest);
      int64_t expected = base64_raw(digest, sizeof digest);
      if (accept == NULL || !ci_eq(to_utf8(expected), accept)) {
        throw_named("java/net/http/WebSocketHandshakeException", "invalid Sec-WebSocket-Accept");
      }
    }
    int64_t selectedProto = 0;
    const char *proto = hc_headers_get(&respH, "Sec-WebSocket-Protocol");
    if (proto != NULL && job->subprotocols != 0) {
      jc_list *sl = (jc_list *)(intptr_t)job->subprotocols;
      for (int32_t i = 0; i < sl->size; i++)
        if (sl->elems[i] != 0 && ci_eq(to_utf8(sl->elems[i]), proto)) selectedProto = sl->elems[i];
    }
    wsObj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/WebSocketImpl"));
    hc_ws_frame_ctx *w = (hc_ws_frame_ctx *)GC_MALLOC(sizeof(hc_ws_frame_ctx));
    memset(w, 0, sizeof *w);
    w->wsObj = wsObj;
    w->listener = job->listener;
    w->subprotocol = selectedProto;
    w->io = io;
    pthread_mutex_init(&w->mu, NULL);
    w->tls = io->tls;
    w->fd = io->fd;
    if (io->tls != NULL) w->sslSession = jc_tls_session_obj(io->tls);
    *(hc_ws_frame_ctx **)((char *)(intptr_t)wsObj + 8) = w;
    jc_frame_pop();
  } else {
    free(frame);
    caught = jc_take_pending();
    err = 1;
  }
  if (err) {
    if (caught == 0) caught = new_exception("java/io/IOException", "websocket handshake failed");
    jc_cf_completeExceptionally(job->future, caught);
    jc_safepoint_unregister_current();
    return NULL;
  }
  int64_t out = 0;
  int st = hc_call_iface(job->listener, "java/net/http/WebSocket$Listener", "onOpen",
                         "(Ljava/net/http/WebSocket;)V", &wsObj, 1, &out);
  if (st < 0) {
    if (out == 0) out = new_exception("java/io/IOException", "onOpen failed");
    jc_cf_completeExceptionally(job->future, out);
    ws_of(wsObj)->closed = 1;
    jc_safepoint_unregister_current();
    return NULL;
  }
  jc_cf_complete(job->future, wsObj);
  hc_ws_frame_ctx *w = ws_of(wsObj);
  if (w->io != NULL && w->io->fd >= 0) jc_net_set_timeout(w->io->fd, 0);
  ws_read_loop(w);
  jc_safepoint_unregister_current();
  return NULL;
}

int64_t jc_hc_client_newWebSocketBuilder(int64_t clientObj) {
  if (clientObj == 0) jc_throw_null();
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/WebSocketBuilderImpl"));
  hc_ws_builder *b = (hc_ws_builder *)GC_MALLOC(sizeof(hc_ws_builder));
  memset(b, 0, sizeof *b);
  b->client = clientObj;
  b->subprotocols = new_array_list();
  *(hc_ws_builder **)((char *)(intptr_t)o + 8) = b;
  return o;
}

static hc_ws_builder *wsb_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(hc_ws_builder **)((char *)(intptr_t)o + 8);
}

int64_t jc_hc_wsb_header(int64_t o, int64_t name, int64_t value) {
  if (name == 0 || value == 0) jc_throw_null();
  char *n = to_utf8(name);
  char *v = to_utf8(value);
  if (!valid_header_name(n)) throw_iae("invalid header name");
  if (!valid_header_value(v)) throw_iae("invalid header value");
  hc_headers_add(&wsb_of(o)->headers, n, v);
  return o;
}
int64_t jc_hc_wsb_connectTimeout(int64_t o, int64_t d) {
  require_positive_duration(d, "connect timeout");
  hc_ws_builder *b = wsb_of(o);
  b->timeoutObj = d;
  b->timeoutMs = duration_ms(d);
  return o;
}
int64_t jc_hc_wsb_subprotocols(int64_t o, int64_t first, int64_t rest) {
  if (first == 0) jc_throw_null();
  hc_ws_builder *b = wsb_of(o);
  jc_list_add(b->subprotocols, first);
  if (rest != 0) {
    jc_array *a = (jc_array *)(intptr_t)rest;
    for (int32_t i = 0; i < a->length; i++) {
      int64_t s = *(int64_t *)(a->data + (size_t)i * 8);
      if (s != 0) jc_list_add(b->subprotocols, s);
    }
  }
  return o;
}
int64_t jc_hc_wsb_buildAsync(int64_t o, int64_t uri, int64_t listener) {
  if (o == 0 || uri == 0 || listener == 0) jc_throw_null();
  hc_ws_builder *b = wsb_of(o);
  int64_t future = new_cf_obj();
  hc_ws_job *job = (hc_ws_job *)GC_MALLOC(sizeof(hc_ws_job));
  memset(job, 0, sizeof *job);
  job->client = b->client;
  job->uri = uri;
  job->listener = listener;
  job->future = future;
  job->timeoutMs = b->timeoutMs;
  job->subprotocols = b->subprotocols;
  hc_headers_copy(&job->headers, &b->headers);
  pthread_t tid;
  if (hc_spawn_detached(&tid, ws_handshake_job, job) != 0) {
    hc_ws_job stackJob = *job;
    ws_handshake_job(&stackJob);
  } else {
    hc_detach(tid);
  }
  return future;
}

int64_t jc_hc_ws_sendText(int64_t o, int64_t seq, int32_t last) {
  if (o == 0 || seq == 0) jc_throw_null();
  hc_ws_frame_ctx *w = ws_of(o);
  int64_t s = seq;
  jc_class *sk = jc_class_of(seq);
  if (sk != NULL && strcmp(sk->name, "java/lang/String") != 0) s = jc_obj_toString(seq);
  int64_t arr = jc_str_getbytes_utf8(s);
  int32_t len = 0;
  const uint8_t *data = array_bytes(arr, &len);
  if (ws_send_data(w, 1, data, len, last) < 0)
    return ws_failed_future("java/io/IOException", "WebSocket send failed");
  return ws_completed_future_ws(o);
}
int64_t jc_hc_ws_sendBinary(int64_t o, int64_t bb, int32_t last) {
  if (o == 0 || bb == 0) jc_throw_null();
  hc_ws_frame_ctx *w = ws_of(o);
  uint8_t *data = NULL;
  int32_t len = 0;
  if (!bb_to_bytes(bb, &data, &len)) return ws_failed_future("java/lang/IllegalArgumentException", "not a ByteBuffer");
  if (ws_send_data(w, 2, data, len, last) < 0)
    return ws_failed_future("java/io/IOException", "WebSocket send failed");
  return ws_completed_future_ws(o);
}
int64_t jc_hc_ws_sendPing(int64_t o, int64_t bb) {
  if (o == 0 || bb == 0) jc_throw_null();
  hc_ws_frame_ctx *w = ws_of(o);
  uint8_t *data = NULL;
  int32_t len = 0;
  bb_to_bytes(bb, &data, &len);
  if (ws_send_frame(w, 9, data, len) < 0) return ws_failed_future("java/io/IOException", "WebSocket send failed");
  return ws_completed_future_ws(o);
}
int64_t jc_hc_ws_sendPong(int64_t o, int64_t bb) {
  if (o == 0 || bb == 0) jc_throw_null();
  hc_ws_frame_ctx *w = ws_of(o);
  uint8_t *data = NULL;
  int32_t len = 0;
  bb_to_bytes(bb, &data, &len);
  if (ws_send_frame(w, 10, data, len) < 0) return ws_failed_future("java/io/IOException", "WebSocket send failed");
  return ws_completed_future_ws(o);
}
int64_t jc_hc_ws_sendClose(int64_t o, int32_t code, int64_t reason) {
  if (o == 0) jc_throw_null();
  hc_ws_frame_ctx *w = ws_of(o);
  char *r = reason != 0 ? to_utf8(reason) : dup_c("");
  size_t rn = strlen(r);
  if (rn > 123) rn = 123;
  uint8_t *payload = (uint8_t *)GC_MALLOC(rn + 2);
  payload[0] = (uint8_t)((code >> 8) & 0xFF);
  payload[1] = (uint8_t)(code & 0xFF);
  if (rn > 0) memcpy(payload + 2, r, rn);
  if (ws_send_frame(w, 8, payload, (int32_t)(rn + 2)) < 0)
    return ws_failed_future("java/io/IOException", "WebSocket close failed");
  return ws_completed_future_ws(o);
}
void jc_hc_ws_request(int64_t o, int64_t n) {
  if (o == 0) jc_throw_null();
  hc_ws_frame_ctx *w = ws_of(o);
  if (n <= 0) throw_iae("request must be positive");
  pthread_mutex_lock(&w->mu);
  w->demand += n;
  pthread_mutex_unlock(&w->mu);
}
int64_t jc_hc_ws_getSubprotocol(int64_t o) {
  hc_ws_frame_ctx *w = ws_of(o);
  return w->subprotocol != 0 ? w->subprotocol : 0;
}
int32_t jc_hc_ws_isOutputClosed(int64_t o) { return ws_of(o)->outputClosed != 0; }
int32_t jc_hc_ws_isInputClosed(int64_t o) { return ws_of(o)->inputClosed != 0; }
void jc_hc_ws_abort(int64_t o) {
  if (o == 0) return;
  hc_ws_frame_ctx *w = ws_of(o);
  pthread_mutex_lock(&w->mu);
  w->aborted = 1;
  w->closed = 1;
  int fd = w->fd;
  void *tls = w->tls;
  w->fd = -1;
  w->tls = NULL;
  pthread_mutex_unlock(&w->mu);
  if (tls != NULL) jc_tls_close(tls);
  else if (fd >= 0) jc_net_close_fd(fd);
}
