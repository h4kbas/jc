/* java.net.InetAddress, URL, proxies and an HTTP/1.1 client. */
#include "jc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <strings.h>
#endif

typedef struct jc_url {
  int64_t proto;
  int64_t host;
  int64_t file;
  int64_t ref;
  int32_t port;   /* -1 when not explicitly specified */
  int32_t secure;
} jc_url;

typedef struct jc_header {
  char *name;
  char *value;
} jc_header;

typedef struct jc_conn {
  jc_url url;
  int64_t urlObj;
  int32_t code;
  int64_t message;
  int64_t statusLine;
  int64_t headers; /* lower-case name -> last value */
  jc_header *hdrs;
  int32_t hdrCount;
  int32_t hdrCap;
  int64_t body;
  int64_t in;
  int64_t errorIn;
  int32_t connected;
  int32_t requestSent;
  int32_t responseRead;
  int32_t connectTimeout;
  int32_t readTimeout;
  int64_t method;
  jc_header *reqHdrs;
  int32_t reqCount;
  int32_t reqCap;
  int64_t out;
  int32_t doOutput;
  int32_t doInput;
  int32_t followRedirects;
  int32_t chunked;
  int32_t chunkSize;
  int64_t fixedLength;
  int32_t streaming;
  int32_t bodySuppressed;
  int32_t outputClosed;
  uint8_t *streamBody;
  int32_t streamBodyLen;
  int32_t streamBodyCap;
  int32_t streamWritten;
  void *fp;
  int32_t useProxy;
  int32_t explicitProxy; /* -1 system, 0 direct, 1 HTTP proxy */
  int64_t proxyHost;
  int32_t proxyPort;
  int32_t useCaches;
  int32_t allowUserInteraction;
  int32_t ifModifiedSinceSet;
  int64_t ifModifiedSince;
} jc_conn;

typedef struct jc_proxy {
  int32_t type; /* 0 DIRECT, 1 HTTP, 2 SOCKS */
  int32_t port;
  int64_t host; /* jc_string */
  int64_t address;
} jc_proxy;

typedef struct jc_isaddr {
  int64_t host; /* jc_string */
  int64_t inet; /* InetAddress object or 0 */
  int32_t port;
  int32_t resolved;
} jc_isaddr;

static int32_t g_followRedirects = 1;
static int32_t g_defaultUseCaches = 1;
static int32_t g_defaultAllowUserInteraction = 0;

static char *to_utf8(int64_t s) {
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

static int64_t str_cstr(const char *b) { return jc_string_from_utf8(b, (int32_t)strlen(b)); }

static char *dup_n(const char *s, size_t n) {
  char *out = (char *)GC_MALLOC(n + 1);
  if (n > 0) memcpy(out, s, n);
  out[n] = '\0';
  return out;
}

static char *dup_c(const char *s) { return dup_n(s, s ? strlen(s) : 0); }

static int ci_eq(const char *a, const char *b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

static int ci_starts(const char *s, const char *prefix) {
  while (*prefix) {
    if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return 0;
    s++;
    prefix++;
  }
  return 1;
}

static void throw_io(const char *msg) {
  jc_class *k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void throw_named(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static void throw_unsupported(const char *msg) {
  jc_class *k = jc_class_for_name("java/lang/UnsupportedOperationException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int contains_ci(const char *hay, const char *needle) {
  size_t n = strlen(needle);
  if (n == 0) return 1;
  for (; *hay; hay++) {
    size_t i = 0;
    while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
    if (i == n) return 1;
  }
  return 0;
}

static int64_t lower_str(const char *s, int32_t n) {
  char *buf = (char *)GC_MALLOC((size_t)n + 1);
  for (int32_t i = 0; i < n; i++) buf[i] = (char)tolower((unsigned char)s[i]);
  buf[n] = '\0';
  return str_cstr(buf);
}

static char *trim_inplace(char *s) {
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = '\0';
  return s;
}

/* --------------------------------------------------------- InetAddress */

static int64_t new_inet(int64_t host) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/InetAddress"));
  *(int64_t *)((char *)o + 8) = host;
  return (int64_t)(intptr_t)o;
}

int64_t jc_inet_getByName(int64_t name) {
  if (name == 0) jc_throw_null();
  char *h = to_utf8(name);
  char buf[256];
  if (!jc_net_resolve(h, buf, (int32_t)sizeof buf)) {
    jc_class *k = jc_class_for_name("java/net/UnknownHostException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, h);
  }
  return new_inet(name);
}

int64_t jc_inet_getHostAddress(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)o + 8);
  char *h = host != 0 ? to_utf8(host) : (char *)"127.0.0.1";
  char buf[256];
  if (jc_net_resolve(h, buf, (int32_t)sizeof buf)) return str_cstr(buf);
  return str_cstr(h);
}

int64_t jc_inet_getHostName(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)o + 8);
  return host != 0 ? host : str_cstr("localhost");
}

int64_t jc_inet_getLocalHost(void) { return jc_inet_getByName(str_cstr("127.0.0.1")); }

int32_t jc_inet_isLoopback(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)o + 8);
  if (host == 0) return 0;
  char *h = to_utf8(host);
  char buf[256];
  if (jc_net_resolve(h, buf, (int32_t)sizeof buf)) return strncmp(buf, "127.", 4) == 0 || strcmp(buf, "::1") == 0;
  return strcmp(h, "localhost") == 0;
}

int64_t jc_inet_toString(int64_t o) { return jc_inet_getHostAddress(o); }

int64_t jc_socket_init_inet(int64_t sock, int64_t addr, int32_t port) {
  if (sock == 0 || addr == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)addr + 8);
  jc_socket_init_host(sock, host, port);
  return sock;
}

/* ------------------------------------------------------------------ URL */

static jc_url *url_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_url *u = *(jc_url **)((char *)(intptr_t)o + 8);
  if (u == NULL) jc_throw_null();
  return u;
}

static jc_conn *conn_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_conn *c = *(jc_conn **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

static void throw_malformed(const char *msg) {
  throw_named("java/net/MalformedURLException", msg);
}

static int32_t url_effective_port(const jc_url *u) {
  if (u->port >= 0) return u->port;
  return u->secure ? 443 : 80;
}

/* parse_url fills u from an absolute URL spec. */
static void parse_url(const char *s, jc_url *u) {
  memset(u, 0, sizeof *u);
  u->port = -1;
  const char *p = strstr(s, "://");
  if (p == NULL) {
    throw_malformed("no protocol");
    return;
  }
  char *proto = dup_n(s, (size_t)(p - s));
  for (char *q = proto; *q; q++) *q = (char)tolower((unsigned char)*q);
  int secure = strcmp(proto, "https") == 0;
  if (!secure && strcmp(proto, "http") != 0) {
    throw_malformed("unsupported protocol");
    return;
  }
  const char *rest = p + 3;
  const char *hash = strchr(rest, '#');
  const char *end = hash != NULL ? hash : rest + strlen(rest);
  int64_t ref = 0;
  if (hash != NULL) ref = str_cstr(hash + 1);
  const char *fileStart = end;
  for (const char *q = rest; q < end; q++) {
    if (*q == '/' || *q == '?') {
      fileStart = q;
      break;
    }
  }
  const char *authEnd = fileStart;
  /* Ignore userinfo if present. */
  const char *authority = rest;
  for (const char *q = rest; q < authEnd; q++) {
    if (*q == '@') authority = q + 1;
  }
  char *host = NULL;
  int32_t port = -1;
  if (authority < authEnd && *authority == '[') {
    const char *close = memchr(authority + 1, ']', (size_t)(authEnd - authority - 1));
    if (close == NULL) {
      throw_malformed("invalid host");
      return;
    }
    host = dup_n(authority + 1, (size_t)(close - authority - 1));
    if (close + 1 < authEnd) {
      if (close[1] != ':') {
        throw_malformed("invalid host");
        return;
      }
      const char *ps = close + 2;
      if (ps < authEnd) port = atoi(ps);
    }
  } else {
    const char *colon = NULL;
    for (const char *q = authEnd; q > authority; q--) {
      if (q[-1] == ':') {
        colon = q - 1;
        break;
      }
    }
    if (colon != NULL) {
      host = dup_n(authority, (size_t)(colon - authority));
      const char *ps = colon + 1;
      if (ps < authEnd) {
        for (const char *q = ps; q < authEnd; q++) {
          if (!isdigit((unsigned char)*q)) {
            throw_malformed("invalid port");
            return;
          }
        }
        port = atoi(ps);
        if (port < 0 || port > 65535) {
          throw_malformed("invalid port");
          return;
        }
      }
    } else {
      host = dup_n(authority, (size_t)(authEnd - authority));
    }
  }
  if (host == NULL || host[0] == '\0') {
    throw_malformed("invalid host");
    return;
  }
  int32_t fileLen = (int32_t)(end - fileStart);
  char *file = dup_n(fileStart, (size_t)fileLen);
  int64_t obj = 0; /* unused; silence no warnings on some compilers */
  (void)obj;
  u->proto = str_cstr(proto);
  u->host = str_cstr(host);
  u->file = str_cstr(file);
  u->ref = ref;
  u->port = port;
  u->secure = secure;
}

static char *url_authority_cstr(const jc_url *u, int include_port) {
  char *host = to_utf8(u->host);
  size_t cap = strlen(host) + 32;
  char *out = (char *)GC_MALLOC(cap);
  if (strchr(host, ':') != NULL && host[0] != '[') {
    snprintf(out, cap, "[%s]", host);
  } else {
    snprintf(out, cap, "%s", host);
  }
  if (include_port && u->port >= 0) {
    size_t n = strlen(out);
    snprintf(out + n, cap - n, ":%d", u->port);
  }
  return out;
}

static char *url_to_cstr(const jc_url *u, int include_ref) {
  char *auth = url_authority_cstr(u, 1);
  char *proto = to_utf8(u->proto);
  char *file = to_utf8(u->file);
  char *ref = u->ref != 0 ? to_utf8(u->ref) : NULL;
  size_t cap = strlen(proto) + strlen(auth) + strlen(file) + (ref ? strlen(ref) : 0) + 16;
  char *out = (char *)GC_MALLOC(cap);
  snprintf(out, cap, "%s://%s%s%s%s", proto, auth, file,
           include_ref && ref != NULL ? "#" : "", include_ref && ref != NULL ? ref : "");
  return out;
}

static char *normalize_path(const char *path) {
  size_t plen = strlen(path);
  char **parts = (char **)GC_MALLOC(sizeof(char *) * (plen + 2));
  int32_t count = 0;
  const char *p = path;
  while (*p) {
    while (*p == '/') p++;
    if (!*p) break;
    const char *start = p;
    while (*p && *p != '/') p++;
    size_t n = (size_t)(p - start);
    if (n == 1 && start[0] == '.') continue;
    if (n == 2 && start[0] == '.' && start[1] == '.') {
      if (count > 0) count--;
      continue;
    }
    parts[count++] = dup_n(start, n);
  }
  size_t outLen = 1;
  for (int32_t i = 0; i < count; i++) outLen += strlen(parts[i]) + 1;
  char *out = (char *)GC_MALLOC(outLen + 2);
  size_t at = 0;
  out[at++] = '/';
  for (int32_t i = 0; i < count; i++) {
    size_t n = strlen(parts[i]);
    memcpy(out + at, parts[i], n);
    at += n;
    if (i + 1 < count) out[at++] = '/';
  }
  if (plen > 0 && path[plen - 1] == '/' && at > 1 && out[at - 1] != '/') out[at++] = '/';
  out[at] = '\0';
  return out;
}

/* resolve_ref resolves spec (absolute or relative) against base. */
static char *resolve_ref(const jc_url *base, const char *spec_in) {
  char *spec = dup_c(spec_in);
  spec = trim_inplace(spec);
  if (spec[0] == '\0') return url_to_cstr(base, 1);
  if (strstr(spec, "://") != NULL || ci_starts(spec, "http://") || ci_starts(spec, "https://")) {
    return spec;
  }
  char *proto = to_utf8(base->proto);
  if (spec[0] == '/' && spec[1] == '/') {
    size_t cap = strlen(proto) + strlen(spec) + 8;
    char *out = (char *)GC_MALLOC(cap);
    snprintf(out, cap, "%s:%s", proto, spec);
    return out;
  }
  if (spec[0] == '#') {
    char *baseStr = url_to_cstr(base, 0);
    size_t cap = strlen(baseStr) + strlen(spec) + 2;
    char *out = (char *)GC_MALLOC(cap);
    snprintf(out, cap, "%s%s", baseStr, spec);
    return out;
  }
  char *auth = url_authority_cstr(base, 1);
  /* Split spec into path, query and fragment. */
  char *hash = strchr(spec, '#');
  char *frag = NULL;
  if (hash != NULL) {
    *hash = '\0';
    frag = hash + 1;
  }
  char *query = strchr(spec, '?');
  char *specQuery = NULL;
  if (query != NULL) {
    *query = '\0';
    specQuery = query + 1;
  }
  char *baseFile = to_utf8(base->file);
  char *baseQ = strchr(baseFile, '?');
  if (baseQ != NULL) *baseQ = '\0';
  char *newPath = NULL;
  if (spec[0] == '/') {
    newPath = normalize_path(spec);
  } else {
    const char *lastSlash = strrchr(baseFile, '/');
    size_t dirLen = lastSlash != NULL ? (size_t)(lastSlash - baseFile + 1) : 1;
    if (lastSlash == NULL) dirLen = 1;
    size_t cap = dirLen + strlen(spec) + 4;
    char *joined = (char *)GC_MALLOC(cap);
    if (lastSlash != NULL) {
      memcpy(joined, baseFile, dirLen);
      joined[dirLen] = '\0';
    } else {
      strcpy(joined, "/");
    }
    strncat(joined, spec, cap - strlen(joined) - 1);
    newPath = normalize_path(joined);
  }
  size_t cap = strlen(proto) + strlen(auth) + strlen(newPath) + (specQuery ? strlen(specQuery) : 0) +
               (frag ? strlen(frag) : 0) + 16;
  char *out = (char *)GC_MALLOC(cap);
  snprintf(out, cap, "%s://%s%s%s%s%s%s", proto, auth, newPath,
           specQuery != NULL ? "?" : "", specQuery != NULL ? specQuery : "",
           frag != NULL ? "#" : "", frag != NULL ? frag : "");
  return out;
}

static int64_t new_url_obj_from_spec(const char *spec) {
  int64_t obj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/URL"));
  jc_url_init(obj, str_cstr(spec));
  return obj;
}

void jc_url_init(int64_t o, int64_t spec) {
  if (o == 0 || spec == 0) jc_throw_null();
  char *s = to_utf8(spec);
  jc_url u;
  parse_url(s, &u);
  jc_object *obj = (jc_object *)(intptr_t)o;
  jc_url *stored = (jc_url *)GC_MALLOC(sizeof(jc_url));
  *stored = u;
  *(jc_url **)((char *)(intptr_t)obj + 8) = stored;
}

void jc_url_init_ctx(int64_t o, int64_t context, int64_t spec) {
  if (o == 0 || context == 0 || spec == 0) jc_throw_null();
  jc_url *base = url_of(context);
  char *resolved = resolve_ref(base, to_utf8(spec));
  jc_url_init(o, str_cstr(resolved));
}

void jc_url_init_parts3(int64_t o, int64_t proto, int64_t host, int64_t file) {
  jc_url_init_parts(o, proto, host, -1, file);
}

void jc_url_init_parts(int64_t o, int64_t proto, int64_t host, int32_t port, int64_t file) {
  if (o == 0 || proto == 0 || host == 0 || file == 0) jc_throw_null();
  char *p = to_utf8(proto);
  char *h = to_utf8(host);
  char *f = to_utf8(file);
  size_t cap = strlen(p) + strlen(h) + strlen(f) + 64;
  char *spec = (char *)GC_MALLOC(cap);
  if (port >= 0) {
    snprintf(spec, cap, "%s://%s:%d%s", p, h, port, f);
  } else {
    snprintf(spec, cap, "%s://%s%s", p, h, f);
  }
  jc_url_init(o, str_cstr(spec));
}

int64_t jc_url_getProtocol(int64_t o) { return url_of(o)->proto; }
int64_t jc_url_getHost(int64_t o) { return url_of(o)->host; }
int64_t jc_url_getFile(int64_t o) { return url_of(o)->file; }
int64_t jc_url_getPath(int64_t o) {
  jc_url *u = url_of(o);
  char *f = to_utf8(u->file);
  char *q = strchr(f, '?');
  int32_t n = q != NULL ? (int32_t)(q - f) : (int32_t)strlen(f);
  return jc_string_from_utf8(f, n);
}
int64_t jc_url_getQuery(int64_t o) {
  char *f = to_utf8(url_of(o)->file);
  char *q = strchr(f, '?');
  return q != NULL ? str_cstr(q + 1) : 0;
}
int64_t jc_url_getRef(int64_t o) { return url_of(o)->ref; }
int32_t jc_url_getPort(int64_t o) { return url_of(o)->port; }
int32_t jc_url_getDefaultPort(int64_t o) { return url_of(o)->secure ? 443 : 80; }
int64_t jc_url_getAuthority(int64_t o) {
  jc_url *u = url_of(o);
  return str_cstr(url_authority_cstr(u, u->port >= 0));
}
int64_t jc_url_toString(int64_t o) {
  jc_url *u = url_of(o);
  return str_cstr(url_to_cstr(u, 1));
}

int32_t jc_url_sameFile(int64_t aObj, int64_t bObj) {
  jc_url *a = url_of(aObj);
  jc_url *b = url_of(bObj);
  char *ap = to_utf8(a->proto);
  char *bp = to_utf8(b->proto);
  char *ah = to_utf8(a->host);
  char *bh = to_utf8(b->host);
  char *af = to_utf8(a->file);
  char *bf = to_utf8(b->file);
  int ok = ci_eq(ap, bp) && ci_eq(ah, bh) && url_effective_port(a) == url_effective_port(b) &&
           strcmp(af, bf) == 0;
  return ok;
}

int32_t jc_url_equals(int64_t aObj, int64_t bObj) {
  if (aObj == 0 || bObj == 0) return 0;
  jc_class *bk = jc_class_of(bObj);
  if (bk == NULL || strcmp(bk->name, "java/net/URL") != 0) return 0;
  if (!jc_url_sameFile(aObj, bObj)) return 0;
  jc_url *a = url_of(aObj);
  jc_url *b = url_of(bObj);
  int64_t ar = a->ref, br = b->ref;
  if (ar == br) return 1;
  if (ar == 0 || br == 0) return 0;
  return strcmp(to_utf8(ar), to_utf8(br)) == 0;
}

int32_t jc_url_hashCode(int64_t o) {
  jc_url *u = url_of(o);
  char *f = to_utf8(u->file);
  int32_t h = 0;
  for (const char *p = f; *p; p++) h = h * 31 + (unsigned char)*p;
  return h;
}

/* ------------------------------------------------------------- proxies */

static jc_class *proxy_class(void) { return jc_class_for_name("java/net/Proxy"); }

static int64_t proxy_type_obj(int32_t type) {
  static int64_t cache[3];
  if (type < 0 || type > 2) return 0;
  if (cache[type] != 0) return cache[type];
  jc_class *k = jc_class_for_name("java/net/Proxy$Type");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  const char *name = type == 1 ? "HTTP" : type == 2 ? "SOCKS" : "DIRECT";
  jc_enum_init((int64_t)(intptr_t)o, str_cstr(name), type);
  cache[type] = (int64_t)(intptr_t)o;
  return cache[type];
}

static jc_proxy *proxy_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_proxy *p = *(jc_proxy **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static int64_t make_proxy(int32_t type, int64_t host, int32_t port, int64_t address) {
  jc_object *o = (jc_object *)jc_alloc(proxy_class());
  jc_proxy *p = (jc_proxy *)GC_MALLOC(sizeof(jc_proxy));
  p->type = type;
  p->port = port;
  p->host = host;
  p->address = address;
  *(jc_proxy **)((char *)o + 8) = p;
  return (int64_t)(intptr_t)o;
}

int64_t jc_proxy_type(int32_t type) { return proxy_type_obj(type); }

int64_t jc_proxy_no_proxy(void) {
  static int64_t cached;
  if (cached == 0) {
    cached = make_proxy(0, 0, -1, 0);
    jc_class *k = jc_class_for_name("java/net/Proxy");
    if (k != NULL) {
      /* nothing: accessed through static field intrinsic */
    }
  }
  return cached;
}

void jc_proxy_init(int64_t o, int64_t typeObj, int64_t address) {
  if (o == 0 || typeObj == 0) jc_throw_null();
  if (address == 0) jc_throw_null();
  int32_t type = jc_enum_ordinal(typeObj);
  if (type < 0 || type > 2) {
    throw_named("java/lang/IllegalArgumentException", "invalid proxy type");
    return;
  }
  int64_t host = 0;
  int32_t port = -1;
  if (type == 0) {
    throw_named("java/lang/IllegalArgumentException", "direct proxy with address");
    return;
  }
  jc_class *k = jc_class_of(address);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "proxy address is not an InetSocketAddress");
    return;
  }
  jc_isaddr *a = *(jc_isaddr **)((char *)(intptr_t)address + 8);
  if (a != NULL) {
    host = a->host;
    port = a->port;
  }
  jc_object *obj = (jc_object *)(intptr_t)o;
  jc_proxy *p = (jc_proxy *)GC_MALLOC(sizeof(jc_proxy));
  p->type = type;
  p->port = port;
  p->host = host;
  p->address = address;
  *(jc_proxy **)((char *)obj + 8) = p;
}

int64_t jc_proxy_getType(int64_t o) { return proxy_type_obj(proxy_of(o)->type); }
int64_t jc_proxy_address(int64_t o) { return proxy_of(o)->address; }
int64_t jc_proxy_toString(int64_t o) {
  jc_proxy *p = proxy_of(o);
  if (p->type == 0) return str_cstr("DIRECT");
  char *h = p->host != 0 ? to_utf8(p->host) : (char *)"";
  char buf[512];
  snprintf(buf, sizeof buf, "%s @ %s:%d", p->type == 1 ? "HTTP" : "SOCKS", h, p->port);
  return str_cstr(buf);
}

/* InetSocketAddress */
static jc_isaddr *isaddr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_isaddr *a = *(jc_isaddr **)((char *)(intptr_t)o + 8);
  if (a == NULL) {
    /* Default constructor creates an unresolved wildcard address. */
    a = (jc_isaddr *)GC_MALLOC(sizeof(jc_isaddr));
    a->host = 0;
    a->inet = 0;
    a->port = 0;
    a->resolved = 0;
    *(jc_isaddr **)((char *)(intptr_t)o + 8) = a;
  }
  return a;
}

static void isaddr_set(int64_t o, int64_t host, int64_t inet, int32_t port) {
  jc_isaddr *a = (jc_isaddr *)GC_MALLOC(sizeof(jc_isaddr));
  a->host = host;
  a->inet = inet;
  a->port = port;
  a->resolved = inet != 0;
  *(jc_isaddr **)((char *)(intptr_t)o + 8) = a;
}

void jc_isaddr_init_host(int64_t o, int64_t host, int32_t port) {
  if (o == 0 || host == 0) jc_throw_null();
  int64_t inet = 0;
  /* Resolve eagerly like the JDK (loopback/numeric names work offline). */
  char *h = to_utf8(host);
  char buf[256];
  if (jc_net_resolve(h, buf, (int32_t)sizeof buf)) inet = new_inet(host);
  isaddr_set(o, host, inet, port);
}

void jc_isaddr_init_inet(int64_t o, int64_t inetAddr, int32_t port) {
  if (o == 0 || inetAddr == 0) jc_throw_null();
  int64_t host = *(int64_t *)((char *)(intptr_t)inetAddr + 8);
  isaddr_set(o, host, inetAddr, port);
}

void jc_isaddr_init_port(int64_t o, int32_t port) {
  if (o == 0) jc_throw_null();
  isaddr_set(o, str_cstr("0.0.0.0"), 0, port);
}

int64_t jc_isaddr_getHostString(int64_t o) {
  jc_isaddr *a = isaddr_of(o);
  return a->host != 0 ? a->host : str_cstr("0.0.0.0");
}
int64_t jc_isaddr_getHostName(int64_t o) {
  jc_isaddr *a = isaddr_of(o);
  if (a->host != 0) return a->host;
  return str_cstr("0.0.0.0");
}
int32_t jc_isaddr_getPort(int64_t o) { return isaddr_of(o)->port; }
int64_t jc_isaddr_getAddress(int64_t o) { return isaddr_of(o)->inet; }
int32_t jc_isaddr_isUnresolved(int64_t o) { return isaddr_of(o)->resolved ? 0 : 1; }
int64_t jc_isaddr_toString(int64_t o) {
  jc_isaddr *a = isaddr_of(o);
  char buf[512];
  snprintf(buf, sizeof buf, "%s:%d", a->host != 0 ? to_utf8(a->host) : "0.0.0.0", a->port);
  return str_cstr(buf);
}

/* ----------------------------------------------------------- URLConnection */

static int64_t new_headers_map(void) {
  int64_t m = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/HashMap"));
  jc_map_init(m);
  return m;
}

static int64_t new_array_list(void) {
  int64_t l = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(l);
  return l;
}

static char *read_all(FILE *f, int32_t *outLen) {
  int32_t cap = 4096, n = 0;
  char *buf = (char *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (n + 4096 > cap) {
      cap *= 2;
      char *grown = (char *)GC_MALLOC((size_t)cap);
      memcpy(grown, buf, (size_t)n);
      buf = grown;
    }
    size_t got = fread(buf + n, 1, 4096, f);
    n += (int32_t)got;
    if (got == 0) break;
  }
  *outLen = n;
  return buf;
}

static void hdr_array_add(jc_header **arr, int32_t *count, int32_t *cap, char *name, char *value) {
  if (*count == *cap) {
    int32_t ncap = *cap > 0 ? *cap * 2 : 8;
    jc_header *grown = (jc_header *)GC_MALLOC(sizeof(jc_header) * (size_t)ncap);
    if (*count > 0) memcpy(grown, *arr, sizeof(jc_header) * (size_t)(*count));
    *arr = grown;
    *cap = ncap;
  }
  (*arr)[*count].name = name;
  (*arr)[*count].value = value;
  (*count)++;
}

static void req_remove(jc_conn *c, const char *name) {
  int32_t out = 0;
  for (int32_t i = 0; i < c->reqCount; i++) {
    if (ci_eq(c->reqHdrs[i].name, name)) continue;
    if (out != i) c->reqHdrs[out] = c->reqHdrs[i];
    out++;
  }
  c->reqCount = out;
}

static void req_set(jc_conn *c, int64_t nameObj, int64_t valueObj, int add) {
  if (nameObj == 0 || valueObj == 0) jc_throw_null();
  char *name = dup_c(to_utf8(nameObj));
  char *value = dup_c(to_utf8(valueObj));
  if (!add) req_remove(c, name);
  hdr_array_add(&c->reqHdrs, &c->reqCount, &c->reqCap, name, value);
}

static char *req_get(jc_conn *c, const char *name) {
  char *found = NULL;
  for (int32_t i = 0; i < c->reqCount; i++) {
    if (ci_eq(c->reqHdrs[i].name, name)) found = c->reqHdrs[i].value;
  }
  return found;
}

static void resp_clear(jc_conn *c) {
  c->code = 0;
  c->message = 0;
  c->statusLine = 0;
  c->hdrCount = 0;
  c->body = 0;
  c->in = 0;
  c->errorIn = 0;
  c->connected = 0;
  c->responseRead = 0;
  if (c->headers == 0) c->headers = new_headers_map();
  jc_map_clear(c->headers);
}

static void resp_add_header(jc_conn *c, char *name, char *value) {
  hdr_array_add(&c->hdrs, &c->hdrCount, &c->hdrCap, name, value);
  int64_t key = lower_str(name, (int32_t)strlen(name));
  jc_map_put(c->headers, key, str_cstr(value));
}

static int glob_match_ci(const char *pat, const char *str) {
  while (*pat) {
    if (*pat == '*') {
      while (*pat == '*') pat++;
      if (!*pat) return 1;
      for (const char *s = str; *s; s++) {
        if (glob_match_ci(pat, s)) return 1;
      }
      return 0;
    }
    if (!*str) return 0;
    if (tolower((unsigned char)*pat) != tolower((unsigned char)*str)) return 0;
    pat++;
    str++;
  }
  return *str == '\0';
}

static int non_proxy_match(const char *patterns, const char *host) {
  if (patterns == NULL || host == NULL) return 0;
  const char *p = patterns;
  while (*p) {
    const char *bar = strchr(p, '|');
    size_t n = bar != NULL ? (size_t)(bar - p) : strlen(p);
    char *pat = dup_n(p, n);
    if (pat[0] != '\0' && glob_match_ci(pat, host)) return 1;
    if (bar == NULL) break;
    p = bar + 1;
  }
  return 0;
}

/* Parse http://host:port proxy spec from an environment variable. */
static int parse_env_proxy(const char *val, char **hostOut, int32_t *portOut) {
  if (val == NULL || *val == '\0') return 0;
  const char *p = val;
  const char *scheme = strstr(p, "://");
  if (scheme != NULL) p = scheme + 3;
  const char *slash = strchr(p, '/');
  size_t len = slash != NULL ? (size_t)(slash - p) : strlen(p);
  char *authority = dup_n(p, len);
  int32_t port = 80;
  char *colon = strrchr(authority, ':');
  if (colon != NULL) {
    *colon = '\0';
    port = atoi(colon + 1);
  }
  if (authority[0] == '\0') return 0;
  *hostOut = authority;
  *portOut = port;
  return 1;
}

static char *sysprop_str(const char *name) {
  int64_t v = jc_system_getProperty(str_cstr(name));
  return v != 0 ? to_utf8(v) : NULL;
}

/* select_proxy fills the proxy host/port and returns whether one is used. */
static int select_proxy(jc_conn *c, const jc_url *url, char **proxyHost, int32_t *proxyPort) {
  if (c->explicitProxy == 0) return 0;
  if (c->explicitProxy == 1) {
    *proxyHost = c->proxyHost != 0 ? to_utf8(c->proxyHost) : NULL;
    *proxyPort = c->proxyPort;
    return *proxyHost != NULL;
  }
  char *host = to_utf8(url->host);
  char *non = sysprop_str(url->secure ? "https.nonProxyHosts" : "http.nonProxyHosts");
  if (non != NULL && non_proxy_match(non, host)) return 0;
  if (non == NULL) {
    const char *envNo = getenv("no_proxy");
    if (envNo == NULL) envNo = getenv("NO_PROXY");
    if (envNo != NULL && non_proxy_match(envNo, host)) return 0;
  }
  char *ph = sysprop_str(url->secure ? "https.proxyHost" : "http.proxyHost");
  int32_t pp = url->secure ? 443 : 80;
  if (ph == NULL || ph[0] == '\0') {
    const char *env = getenv(url->secure ? "https_proxy" : "http_proxy");
    if (env == NULL) env = getenv(url->secure ? "HTTPS_PROXY" : "HTTP_PROXY");
    if (!parse_env_proxy(env, &ph, &pp)) return 0;
  } else {
    char *ps = sysprop_str(url->secure ? "https.proxyPort" : "http.proxyPort");
    if (ps != NULL && ps[0] != '\0') pp = atoi(ps);
  }
  /* Tolerate proxy host properties written as http://host. */
  char *scheme = strstr(ph, "://");
  if (scheme != NULL) ph = scheme + 3;
  char *slash = strchr(ph, '/');
  if (slash != NULL) *slash = '\0';
  if (ph[0] == '\0') return 0;
  *proxyHost = ph;
  *proxyPort = pp;
  return 1;
}

static void conn_close_fp(jc_conn *c) {
  if (c->fp != NULL) {
    fclose((FILE *)c->fp);
    c->fp = NULL;
  }
}

/* Build the request target, Host header and connect destination. */
static void conn_target(jc_conn *c, const jc_url *url, char **requestTarget, char **hostHeader,
                        char **connectHost, int32_t *connectPort) {
  char *host = to_utf8(url->host);
  int32_t defaultPort = url->secure ? 443 : 80;
  int32_t port = url_effective_port(url);
  char *authNoPort = url_authority_cstr(url, 0);
  size_t hcap = strlen(authNoPort) + 32;
  *hostHeader = (char *)GC_MALLOC(hcap);
  if (url->port >= 0 && url->port != defaultPort) {
    snprintf(*hostHeader, hcap, "%s:%d", authNoPort, url->port);
  } else {
    snprintf(*hostHeader, hcap, "%s", authNoPort);
  }
  char *file = to_utf8(url->file);
  const char *path = file[0] != '\0' ? file : "/";
  char *proxyHost = NULL;
  int32_t proxyPort = 80;
  int useProxy = select_proxy(c, url, &proxyHost, &proxyPort);
  c->useProxy = useProxy;
  if (useProxy) {
    char *proto = to_utf8(url->proto);
    size_t cap = strlen(proto) + strlen(*hostHeader) + strlen(path) + 16;
    *requestTarget = (char *)GC_MALLOC(cap);
    snprintf(*requestTarget, cap, "%s://%s%s", proto, *hostHeader, path);
    *connectHost = proxyHost;
    *connectPort = proxyPort;
  } else {
    *requestTarget = dup_c(path);
    *connectHost = host;
    *connectPort = port;
  }
}

static void write_chunked_data(FILE *f, const uint8_t *data, int32_t len, int32_t chunkSize) {
  if (chunkSize <= 0) chunkSize = 4096;
  int32_t pos = 0;
  while (pos < len) {
    int32_t n = len - pos;
    if (n > chunkSize) n = chunkSize;
    fprintf(f, "%x\r\n", n);
    fwrite(data + pos, 1, (size_t)n, f);
    fwrite("\r\n", 1, 2, f);
    pos += n;
  }
}

static void format_http_date(int64_t millis, char *out, size_t cap) {
  static const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  time_t t = (time_t)(millis >= 0 ? millis / 1000 : 0);
  struct tm tm;
#ifdef _WIN32
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  snprintf(out, cap, "%s, %02d %s %04d %02d:%02d:%02d GMT", days[tm.tm_wday], tm.tm_mday,
           months[tm.tm_mon], tm.tm_year + 1900, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

static int parse_http_date(const char *s, int64_t *millisOut) {
  static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char month[16];
  int day = 0, year = 0, hh = 0, mm = 0, ss = 0;
  if (sscanf(s, "%*3s, %d %15s %d %d:%d:%d", &day, month, &year, &hh, &mm, &ss) != 6) {
    if (sscanf(s, "%*[^,], %d-%15s-%d %d:%d:%d", &day, month, &year, &hh, &mm, &ss) != 6) {
      if (sscanf(s, "%*3s %15s %d %d:%d:%d %d", month, &day, &hh, &mm, &ss, &year) != 6) {
        return 0;
      }
    }
  }
  int mon = -1;
  for (int i = 0; i < 12; i++) {
    if (ci_eq(month, months[i])) {
      mon = i;
      break;
    }
  }
  if (mon < 0) return 0;
  if (year < 100) year += year >= 70 ? 1900 : 2000;
  struct tm tm;
  memset(&tm, 0, sizeof tm);
  tm.tm_year = year - 1900;
  tm.tm_mon = mon;
  tm.tm_mday = day;
  tm.tm_hour = hh;
  tm.tm_min = mm;
  tm.tm_sec = ss;
  time_t t;
#ifdef _WIN32
  t = _mkgmtime(&tm);
#else
  t = timegm(&tm);
#endif
  *millisOut = (int64_t)t * 1000;
  return 1;
}

static void conn_write_request(jc_conn *c, int32_t headerOnly, int32_t includeBody,
                               const uint8_t *body, int32_t bodyLen, int32_t chunkedMode,
                               int32_t fixedMode, int64_t fixedLen) {
  if (c->url.secure) {
    throw_unsupported("https is not supported");
    return;
  }
  char *requestTarget = NULL, *hostHeader = NULL, *connectHost = NULL;
  int32_t connectPort = 80;
  conn_target(c, &c->url, &requestTarget, &hostHeader, &connectHost, &connectPort);
  conn_close_fp(c);
  int fd = jc_net_connect(connectHost, connectPort);
  if (fd < 0) {
    throw_named("java/net/ConnectException", "Connection refused");
    return;
  }
  if (c->readTimeout > 0) jc_net_set_timeout(fd, c->readTimeout);
  FILE *f = fdopen(fd, "r+b");
  if (f == NULL) {
    jc_net_close_fd(fd);
    throw_io("cannot open connection");
    return;
  }
  c->fp = f;
  const char *method = c->method != 0 ? to_utf8(c->method) : "GET";
  fprintf(f, "%s %s HTTP/1.1\r\n", method, requestTarget);
  if (req_get(c, "Host") == NULL) fprintf(f, "Host: %s\r\n", hostHeader);
  if (req_get(c, "Connection") == NULL) fprintf(f, "Connection: close\r\n");
  if (req_get(c, "Accept") == NULL) fprintf(f, "Accept: */*\r\n");
  if (req_get(c, "User-Agent") == NULL) fprintf(f, "User-Agent: Java/1.8.0\r\n");
  if (c->ifModifiedSinceSet && req_get(c, "If-Modified-Since") == NULL) {
    char dateBuf[64];
    format_http_date(c->ifModifiedSince, dateBuf, sizeof dateBuf);
    fprintf(f, "If-Modified-Since: %s\r\n", dateBuf);
  }
  int hasBody = !c->bodySuppressed &&
                (includeBody || c->doOutput || c->out != 0);
  if (hasBody && req_get(c, "Content-Type") == NULL) {
    fprintf(f, "Content-Type: application/x-www-form-urlencoded\r\n");
  }
  if (chunkedMode) {
    if (req_get(c, "Transfer-Encoding") == NULL) fprintf(f, "Transfer-Encoding: chunked\r\n");
  } else if (fixedMode) {
    if (req_get(c, "Content-Length") == NULL) fprintf(f, "Content-Length: %lld\r\n", (long long)fixedLen);
  } else if (hasBody) {
    if (req_get(c, "Content-Length") == NULL) fprintf(f, "Content-Length: %d\r\n", bodyLen);
  }
  /* User-supplied request headers, preserving order and duplicates. */
  for (int32_t i = 0; i < c->reqCount; i++) {
    const char *name = c->reqHdrs[i].name;
    if (chunkedMode && ci_eq(name, "Content-Length")) continue;
    fprintf(f, "%s: %s\r\n", name, c->reqHdrs[i].value);
  }
  fprintf(f, "\r\n");
  if (!headerOnly) {
    if (chunkedMode) {
      if (body != NULL && bodyLen > 0) write_chunked_data(f, body, bodyLen, c->chunkSize);
      fprintf(f, "0\r\n\r\n");
    } else if (body != NULL && bodyLen > 0) {
      fwrite(body, 1, (size_t)bodyLen, f);
    }
  }
  fflush(f);
}

static const uint8_t *conn_body_bytes(jc_conn *c, int32_t *outLen) {
  *outLen = 0;
  if (c->bodySuppressed) return NULL;
  if (c->streaming) {
    *outLen = c->streamBodyLen;
    return c->streamBody;
  }
  if (c->out != 0) {
    int64_t arrObj = jc_stream_mem_array(c->out);
    if (arrObj != 0) {
      jc_array *a = (jc_array *)(intptr_t)arrObj;
      *outLen = a->length;
      return (const uint8_t *)a->data;
    }
  }
  return NULL;
}

static void conn_send_buffered(jc_conn *c) {
  int32_t bodyLen = 0;
  const uint8_t *body = conn_body_bytes(c, &bodyLen);
  int32_t includeBody = !c->bodySuppressed &&
                        (c->out != 0 || c->doOutput || c->chunked || c->fixedLength >= 0);
  int32_t chunkedMode = c->chunked && !c->bodySuppressed;
  int32_t fixedMode = c->fixedLength >= 0 && !c->bodySuppressed;
  conn_write_request(c, 0, includeBody, body, bodyLen, chunkedMode, fixedMode, c->fixedLength);
  c->requestSent = 1;
}

static void conn_ensure_sent(jc_conn *c) {
  if (c->requestSent) return;
  conn_send_buffered(c);
}

/* ------------------------------------------------------- streaming output */

static void conn_stream_tee(jc_conn *c, const uint8_t *src, int32_t n) {
  if (n <= 0) return;
  if (c->streamBodyLen + n > c->streamBodyCap) {
    int32_t cap = c->streamBodyCap > 0 ? c->streamBodyCap : 256;
    while (c->streamBodyLen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (c->streamBodyLen > 0) memcpy(grown, c->streamBody, (size_t)c->streamBodyLen);
    c->streamBody = grown;
    c->streamBodyCap = cap;
  }
  memcpy(c->streamBody + c->streamBodyLen, src, (size_t)n);
  c->streamBodyLen += n;
}

static char *method_string(jc_conn *c) {
  return c->method != 0 ? to_utf8(c->method) : dup_c("GET");
}

static void conn_stream_write_cb(void *ctx, const void *src, int32_t n) {
  jc_conn *c = (jc_conn *)ctx;
  if (n <= 0) return;
  if (c->fp == NULL) throw_io("connection closed");
  FILE *f = (FILE *)c->fp;
  const uint8_t *data = (const uint8_t *)src;
  if (c->chunked) {
    int32_t chunkSize = c->chunkSize > 0 ? c->chunkSize : 4096;
    int32_t pos = 0;
    while (pos < n) {
      int32_t part = n - pos;
      if (part > chunkSize) part = chunkSize;
      fprintf(f, "%x\r\n", part);
      fwrite(data + pos, 1, (size_t)part, f);
      fwrite("\r\n", 1, 2, f);
      pos += part;
    }
  } else {
    if (c->fixedLength >= 0 && c->streamWritten + n > c->fixedLength) {
      throw_io("number of bytes written does not match Content-Length");
      return;
    }
    fwrite(data, 1, (size_t)n, f);
  }
  c->streamWritten += n;
  conn_stream_tee(c, data, n);
  fflush(f);
}

static void conn_stream_flush_cb(void *ctx) {
  jc_conn *c = (jc_conn *)ctx;
  if (c->fp != NULL) fflush((FILE *)c->fp);
}

static void conn_stream_close_cb(void *ctx) {
  jc_conn *c = (jc_conn *)ctx;
  if (c->outputClosed) return;
  c->outputClosed = 1;
  if (c->fp != NULL) {
    FILE *f = (FILE *)c->fp;
    if (c->chunked) fwrite("0\r\n\r\n", 1, 5, f);
    fflush(f);
  }
  if (c->fixedLength >= 0 && c->streamWritten != c->fixedLength) {
    throw_io("number of bytes written does not match Content-Length");
    return;
  }
}

static void conn_start_stream(jc_conn *c) {
  if (c->requestSent) return;
  conn_write_request(c, 1, 1, NULL, 0, c->chunked, c->fixedLength >= 0, c->fixedLength);
  c->requestSent = 1;
}

/* ---------------------------------------------------------- response read */

static void conn_read_response_once(jc_conn *c) {
  if (c->fp == NULL) throw_io("not connected");
  FILE *f = (FILE *)c->fp;
  char line[4096];
  if (fgets(line, sizeof line, f) == NULL) {
    conn_close_fp(c);
    throw_io("Unexpected end of file from server");
    return;
  }
  char *trimmed = trim_inplace(line);
  c->statusLine = str_cstr(trimmed);
  int code = 0;
  char msg[512] = "";
  if (sscanf(trimmed, "HTTP/%*d.%*d %d %511[^\r\n]", &code, msg) < 1) {
    conn_close_fp(c);
    throw_io("invalid HTTP response");
    return;
  }
  c->code = code;
  c->message = str_cstr(msg);
  resp_clear(c);
  c->statusLine = str_cstr(trimmed);
  c->code = code;
  c->message = str_cstr(msg);
  int64_t chunked = 0;
  int64_t contentLength = -1;
  for (;;) {
    if (fgets(line, sizeof line, f) == NULL) break;
    int32_t len = (int32_t)strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
    if (len == 0) break;
    char *colon = memchr(line, ':', (size_t)len);
    if (colon == NULL) continue;
    int32_t nameLen = (int32_t)(colon - line);
    char *val = colon + 1;
    while (*val == ' ' || *val == '\t') val++;
    int32_t valLen = (int32_t)(line + len - val);
    while (valLen > 0 && (val[valLen - 1] == '\r' || val[valLen - 1] == '\n' || val[valLen - 1] == ' ' ||
                          val[valLen - 1] == '\t'))
      valLen--;
    char *name = dup_n(line, (size_t)nameLen);
    char *value = dup_n(val, (size_t)valLen);
    resp_add_header(c, name, value);
    if (ci_starts(name, "Transfer-Encoding") && contains_ci(value, "chunked")) chunked = 1;
    if (ci_eq(name, "Content-Length")) contentLength = atoll(value);
  }
  const char *method = c->method != 0 ? to_utf8(c->method) : "GET";
  int noBody = ci_eq(method, "HEAD") || code == 204 || code == 304 || (code >= 100 && code < 200);
  char *body = NULL;
  int32_t bodyLen = 0;
  if (noBody) {
    body = (char *)GC_MALLOC(1);
  } else if (chunked) {
    int32_t cap = 4096, outLen = 0;
    body = (char *)GC_MALLOC((size_t)cap);
    for (;;) {
      if (fgets(line, sizeof line, f) == NULL) break;
      char *semi = strchr(line, ';');
      if (semi != NULL) *semi = '\0';
      char *sizeStr = trim_inplace(line);
      long size = strtol(sizeStr, NULL, 16);
      if (size <= 0) {
        /* Consume optional trailing headers up to the terminating blank line. */
        while (fgets(line, sizeof line, f) != NULL) {
          int32_t len = (int32_t)strlen(line);
          while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) len--;
          if (len == 0) break;
        }
        break;
      }
      if (outLen + (int32_t)size > cap) {
        while (outLen + (int32_t)size > cap) cap *= 2;
        char *grown = (char *)GC_MALLOC((size_t)cap);
        if (outLen > 0) memcpy(grown, body, (size_t)outLen);
        body = grown;
      }
      size_t got = fread(body + outLen, 1, (size_t)size, f);
      outLen += (int32_t)got;
      if (got < (size_t)size) break;
      int ch = fgetc(f); /* CR */
      if (ch == '\r') ch = fgetc(f); /* LF */
    }
    bodyLen = outLen;
  } else if (contentLength >= 0) {
    body = (char *)GC_MALLOC((size_t)contentLength + 1);
    int32_t got = 0;
    while (got < (int32_t)contentLength) {
      size_t n = fread(body + got, 1, (size_t)(contentLength - got), f);
      if (n == 0) break;
      got += (int32_t)n;
    }
    bodyLen = got;
  } else {
    body = read_all(f, &bodyLen);
  }
  jc_array *arr = (jc_array *)jc_newarray(jc_class_for_name("[B"), bodyLen, 1);
  if (bodyLen > 0 && body != NULL) memcpy(arr->data, body, (size_t)bodyLen);
  c->body = (int64_t)(intptr_t)arr;
  conn_close_fp(c);
  c->responseRead = 1;
  c->connected = 1;
}

static int follow_redirect(jc_conn *c, int32_t maxRedirects) {
  (void)maxRedirects;
  if (!c->followRedirects) return 0;
  int code = c->code;
  if (code < 300 || code > 307 || code == 304 || code == 306) return 0;
  int64_t locObj = 0;
  int64_t key = lower_str("location", 8);
  locObj = jc_map_get(c->headers, key);
  if (locObj == 0) return 0;
  char *loc = trim_inplace(dup_c(to_utf8(locObj)));
  if (loc[0] == '\0') return 0;
  char *resolved = NULL;
  const char *scheme = strstr(loc, "://");
  if (scheme != NULL) {
    char *proto = to_utf8(c->url.proto);
    if (!ci_starts(loc, "http://") && !ci_starts(loc, "https://")) return 0;
    char *locProto = dup_n(loc, (size_t)(scheme - loc));
    for (char *q = locProto; *q; q++) *q = (char)tolower((unsigned char)*q);
    if (strcmp(locProto, proto) != 0) return 0;
    resolved = loc;
  } else {
    resolved = resolve_ref(&c->url, loc);
  }
  const char *method = c->method != 0 ? to_utf8(c->method) : "GET";
  int postToGet = ci_eq(method, "POST") && code != 307;
  char *strict = sysprop_str("http.strictPostRedirect");
  if (strict != NULL && ci_eq(strict, "true")) postToGet = 0;
  if (postToGet) {
    c->method = str_cstr("GET");
    c->reqCount = 0;
    c->bodySuppressed = 1;
    c->chunked = 0;
    c->fixedLength = -1;
    c->streaming = 0;
  }
  int64_t newObj = new_url_obj_from_spec(resolved);
  jc_url *newUrl = url_of(newObj);
  c->url = *newUrl;
  c->urlObj = newObj;
  c->requestSent = 0;
  c->outputClosed = 0;
  c->streamWritten = 0;
  resp_clear(c);
  return 1;
}

static int32_t max_redirects(void) {
  char *v = sysprop_str("http.maxRedirects");
  if (v != NULL && v[0] != '\0') {
    int n = atoi(v);
    if (n > 0) return n;
  }
  return 20;
}

static void conn_finish_response(jc_conn *c) {
  if (c->connected && c->responseRead) return;
  if (c->streaming && !c->outputClosed) conn_stream_close_cb(c);
  int32_t max = max_redirects();
  int32_t redirects = 0;
  for (;;) {
    if (!c->requestSent) conn_send_buffered(c);
    conn_read_response_once(c);
    if (follow_redirect(c, max)) {
      redirects++;
      if (redirects > max) {
        conn_close_fp(c);
        char msg[128];
        snprintf(msg, sizeof msg, "Server redirected too many times (%d)", redirects);
        throw_named("java/net/ProtocolException", msg);
        return;
      }
      continue;
    }
    break;
  }
}

/* --------------------------------------------------------- public HTTP API */

int64_t jc_url_openConnection(int64_t o) {
  jc_url *u = url_of(o);
  int64_t obj = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/HttpURLConnection"));
  jc_conn *c = (jc_conn *)GC_MALLOC(sizeof(jc_conn));
  memset(c, 0, sizeof *c);
  c->url = *u;
  c->urlObj = o;
  c->fixedLength = -1;
  c->followRedirects = g_followRedirects;
  c->explicitProxy = -1;
  c->doInput = 1;
  c->useCaches = g_defaultUseCaches;
  c->allowUserInteraction = g_defaultAllowUserInteraction;
  c->headers = new_headers_map();
  *(jc_conn **)((char *)(intptr_t)obj + 8) = c;
  return obj;
}

int64_t jc_url_openConnectionProxy(int64_t o, int64_t proxyObj) {
  int64_t obj = jc_url_openConnection(o);
  jc_conn *c = conn_of(obj);
  if (proxyObj == 0) jc_throw_null();
  jc_proxy *p = proxy_of(proxyObj);
  if (p->type == 0) {
    c->explicitProxy = 0;
  } else if (p->type == 1) {
    c->explicitProxy = 1;
    c->proxyHost = p->host;
    c->proxyPort = p->port;
  } else {
    throw_named("java/io/IOException", "SOCKS proxy is not supported");
  }
  return obj;
}

void jc_conn_setRequestMethod(int64_t o, int64_t method) {
  jc_conn *c = conn_of(o);
  if (method == 0) jc_throw_null();
  if (c->requestSent || c->responseRead) {
    throw_named("java/lang/IllegalStateException", "Already connected");
    return;
  }
  char *m = to_utf8(method);
  if (ci_eq(m, "GET") || ci_eq(m, "POST") || ci_eq(m, "HEAD") || ci_eq(m, "OPTIONS") ||
      ci_eq(m, "PUT") || ci_eq(m, "DELETE") || ci_eq(m, "TRACE")) {
    c->method = method;
  } else {
    char msg[256];
    snprintf(msg, sizeof msg, "Invalid HTTP method: %s", m);
    throw_named("java/net/ProtocolException", msg);
  }
}

int64_t jc_conn_getRequestMethod(int64_t o) {
  jc_conn *c = conn_of(o);
  return c->method != 0 ? c->method : str_cstr("GET");
}

void jc_conn_setDoOutput(int64_t o, int32_t flag) {
  conn_of(o)->doOutput = flag != 0;
}

int32_t jc_conn_getDoOutput(int64_t o) { return conn_of(o)->doOutput; }

void jc_conn_setDoInput(int64_t o, int32_t flag) {
  conn_of(o)->doInput = flag != 0;
}

int32_t jc_conn_getDoInput(int64_t o) { return conn_of(o)->doInput; }

void jc_conn_setRequestProperty(int64_t o, int64_t name, int64_t value) {
  jc_conn *c = conn_of(o);
  if (c->requestSent || c->responseRead || c->out != 0) {
    throw_named("java/lang/IllegalStateException", "Already connected");
    return;
  }
  req_set(c, name, value, 0);
}

void jc_conn_addRequestProperty(int64_t o, int64_t name, int64_t value) {
  jc_conn *c = conn_of(o);
  if (c->requestSent || c->responseRead || c->out != 0) {
    throw_named("java/lang/IllegalStateException", "Already connected");
    return;
  }
  req_set(c, name, value, 1);
}

int64_t jc_conn_getRequestProperty(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  char *v = req_get(conn_of(o), to_utf8(name));
  return v != NULL ? str_cstr(v) : 0;
}

int64_t jc_conn_getRequestProperties(int64_t o) {
  jc_conn *c = conn_of(o);
  if (c->requestSent || c->responseRead) {
    throw_named("java/lang/IllegalStateException", "Already connected");
    return 0;
  }
  int64_t map = new_headers_map();
  for (int32_t i = 0; i < c->reqCount; i++) {
    char *name = c->reqHdrs[i].name;
    int64_t key = 0;
    jc_map *m = (jc_map *)(intptr_t)map;
    for (int32_t j = 0; j < m->size; j++) {
      if (ci_eq(to_utf8(m->keys[j]), name)) {
        key = m->keys[j];
        break;
      }
    }
    int64_t list = 0;
    if (key == 0) {
      key = str_cstr(name);
      list = new_array_list();
      jc_map_put(map, key, list);
    } else {
      list = jc_map_get(map, key);
    }
    jc_list_add(list, str_cstr(c->reqHdrs[i].value));
  }
  return map;
}

int64_t jc_conn_getOutputStream(int64_t o) {
  jc_conn *c = conn_of(o);
  if (c->out != 0) return c->out;
  if (!c->doOutput) {
    throw_named("java/net/ProtocolException",
                "cannot write to a URLConnection if doOutput=false - call setDoOutput(true)");
    return 0;
  }
  if (c->in != 0 || c->errorIn != 0 || c->responseRead) {
    throw_named("java/net/ProtocolException", "Cannot write output after reading input.");
    return 0;
  }
  const char *method = c->method != 0 ? to_utf8(c->method) : "GET";
  if (ci_eq(method, "GET")) {
    c->method = str_cstr("POST");
  } else if (ci_eq(method, "TRACE")) {
    throw_named("java/net/ProtocolException", "HTTP method TRACE doesn't support output");
    return 0;
  }
  if (c->streaming) {
    if (c->requestSent && !c->outputClosed && c->fp == NULL) throw_io("already connected");
    if (!c->requestSent) conn_start_stream(c);
    c->out = jc_output_stream_callback(c, conn_stream_write_cb, conn_stream_flush_cb,
                                       conn_stream_close_cb);
    return c->out;
  }
  c->out = jc_output_stream_mem();
  return c->out;
}

int64_t jc_conn_getErrorStream(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  if (c->code < 400) return 0;
  if (c->errorIn == 0) {
    jc_array *a = (jc_array *)(intptr_t)c->body;
    int32_t len = a != NULL ? a->length : 0;
    c->errorIn = jc_input_stream_bytes(a != NULL ? a->data : "", len);
  }
  return c->errorIn;
}

void jc_conn_setConnectTimeout(int64_t o, int32_t millis) {
  if (millis < 0) {
    throw_named("java/lang/IllegalArgumentException", "timeout can not be negative");
    return;
  }
  conn_of(o)->connectTimeout = millis;
}
int32_t jc_conn_getConnectTimeout(int64_t o) { return conn_of(o)->connectTimeout; }
void jc_conn_setReadTimeout(int64_t o, int32_t millis) {
  if (millis < 0) {
    throw_named("java/lang/IllegalArgumentException", "timeout can not be negative");
    return;
  }
  conn_of(o)->readTimeout = millis;
}
int32_t jc_conn_getReadTimeout(int64_t o) { return conn_of(o)->readTimeout; }

void jc_conn_connect(int64_t o) {
  jc_conn *c = conn_of(o);
  if (!c->requestSent) conn_ensure_sent(c);
}

int32_t jc_conn_getResponseCode(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  return c->code;
}

int64_t jc_conn_getResponseMessage(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  return c->message;
}

int64_t jc_conn_getHeaderField(int64_t o, int64_t name) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  if (name == 0) jc_throw_null();
  char *n = to_utf8(name);
  int64_t key = lower_str(n, (int32_t)strlen(n));
  return jc_map_get(c->headers, key);
}

int32_t jc_conn_getHeaderFieldInt(int64_t o, int64_t name, int32_t def) {
  int64_t v = jc_conn_getHeaderField(o, name);
  if (v == 0) return def;
  return (int32_t)atoll(to_utf8(v));
}

int64_t jc_conn_getHeaderFieldLong(int64_t o, int64_t name, int64_t def) {
  int64_t v = jc_conn_getHeaderField(o, name);
  if (v == 0) return def;
  return (int64_t)atoll(to_utf8(v));
}

int64_t jc_conn_getHeaderFieldKey(int64_t o, int32_t n) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  if (n <= 0 || n - 1 >= c->hdrCount) return 0;
  return str_cstr(c->hdrs[n - 1].name);
}

int64_t jc_conn_getHeaderFieldAt(int64_t o, int32_t n) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  if (n == 0) return c->statusLine;
  if (n < 0 || n - 1 >= c->hdrCount) return 0;
  return str_cstr(c->hdrs[n - 1].value);
}

int64_t jc_conn_getHeaderFieldDate(int64_t o, int64_t name, int64_t def) {
  int64_t v = jc_conn_getHeaderField(o, name);
  if (v == 0) return def;
  char *s = to_utf8(v);
  int64_t parsed = 0;
  if (parse_http_date(s, &parsed)) return parsed;
  char *end = NULL;
  long long num = strtoll(s, &end, 10);
  if (end != s && end != NULL && *end == '\0') return (int64_t)num;
  return def;
}

int64_t jc_conn_getHeaderFields(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_finish_response(c);
  int64_t map = new_headers_map();
  int64_t statusList = new_array_list();
  jc_list_add(statusList, c->statusLine != 0 ? c->statusLine : str_cstr(""));
  jc_map_put(map, 0, statusList);
  for (int32_t i = 0; i < c->hdrCount; i++) {
    char *name = c->hdrs[i].name;
    int64_t key = 0;
    jc_map *m = (jc_map *)(intptr_t)map;
    for (int32_t j = 0; j < m->size; j++) {
      if (m->keys[j] != 0 && ci_eq(to_utf8(m->keys[j]), name)) {
        key = m->keys[j];
        break;
      }
    }
    int64_t list = 0;
    if (key == 0) {
      key = str_cstr(name);
      list = new_array_list();
      jc_map_put(map, key, list);
    } else {
      list = jc_map_get(map, key);
    }
    jc_list_add(list, str_cstr(c->hdrs[i].value));
  }
  return map;
}

int32_t jc_conn_getContentLength(int64_t o) {
  int64_t v = jc_conn_getHeaderField(o, str_cstr("content-length"));
  return v == 0 ? -1 : (int32_t)atoll(to_utf8(v));
}

int64_t jc_conn_getContentLengthLong(int64_t o) {
  int64_t v = jc_conn_getHeaderField(o, str_cstr("content-length"));
  return v == 0 ? -1 : (int64_t)atoll(to_utf8(v));
}

int64_t jc_conn_getContentType(int64_t o) {
  return jc_conn_getHeaderField(o, str_cstr("content-type"));
}

int64_t jc_conn_getContentEncoding(int64_t o) {
  return jc_conn_getHeaderField(o, str_cstr("content-encoding"));
}

int64_t jc_conn_getDate(int64_t o) {
  int64_t v = jc_conn_getHeaderField(o, str_cstr("date"));
  return v == 0 ? 0 : jc_conn_getHeaderFieldDate(o, str_cstr("date"), 0);
}

int64_t jc_conn_getLastModified(int64_t o) {
  int64_t v = jc_conn_getHeaderField(o, str_cstr("last-modified"));
  return v == 0 ? 0 : jc_conn_getHeaderFieldDate(o, str_cstr("last-modified"), 0);
}

int64_t jc_conn_getExpiration(int64_t o) {
  int64_t v = jc_conn_getHeaderField(o, str_cstr("expires"));
  return v == 0 ? 0 : jc_conn_getHeaderFieldDate(o, str_cstr("expires"), 0);
}

int64_t jc_conn_getInputStream(int64_t o) {
  jc_conn *c = conn_of(o);
  if (!c->doInput) {
    throw_named("java/net/ProtocolException",
                "Cannot read from URLConnection if doInput=false (call setDoInput(true))");
    return 0;
  }
  conn_finish_response(c);
  if (c->code >= 400) {
    char msg[512];
    char *urlStr = url_to_cstr(&c->url, 1);
    snprintf(msg, sizeof msg, "Server returned HTTP response code: %d for URL: %s", c->code, urlStr);
    throw_named(c->code == 404 || c->code == 410 ? "java/io/FileNotFoundException" : "java/io/IOException",
                msg);
    return 0;
  }
  if (c->in == 0) {
    jc_array *a = (jc_array *)(intptr_t)c->body;
    int32_t len = a != NULL ? a->length : 0;
    c->in = jc_input_stream_bytes(a != NULL ? a->data : "", len);
  }
  return c->in;
}

int64_t jc_conn_getURL(int64_t o) {
  jc_conn *c = conn_of(o);
  return c->urlObj != 0 ? c->urlObj : o;
}

int64_t jc_conn_getContent(int64_t o) { return jc_conn_getInputStream(o); }
int64_t jc_conn_getPermission(int64_t o) {
  (void)o;
  return 0;
}

void jc_conn_disconnect(int64_t o) {
  jc_conn *c = conn_of(o);
  conn_close_fp(c);
  c->in = 0;
  c->errorIn = 0;
  c->connected = 0;
  c->responseRead = 0;
  c->requestSent = 0;
  c->body = 0;
}

void jc_conn_setFollowRedirects(int64_t o, int32_t flag) {
  conn_of(o)->followRedirects = flag != 0;
}
int32_t jc_conn_getFollowRedirects(int64_t o) { return conn_of(o)->followRedirects; }
void jc_http_setFollowRedirects(int32_t flag) { g_followRedirects = flag != 0; }
int32_t jc_http_getFollowRedirects(void) { return g_followRedirects; }

void jc_conn_setFixedLength(int64_t o, int32_t len) {
  jc_conn *c = conn_of(o);
  if (c->requestSent || c->out != 0) throw_named("java/lang/IllegalStateException", "Already connected");
  if (c->chunked) throw_named("java/lang/IllegalStateException", "Chunked mode already set");
  if (c->fixedLength >= 0) throw_named("java/lang/IllegalStateException", "Fixed length mode already set");
  if (len < 0) {
    throw_named("java/lang/IllegalArgumentException", "invalid content length");
    return;
  }
  c->fixedLength = len;
  c->streaming = 1;
}

void jc_conn_setFixedLengthLong(int64_t o, int64_t len) {
  jc_conn *c = conn_of(o);
  if (c->requestSent || c->out != 0) throw_named("java/lang/IllegalStateException", "Already connected");
  if (c->chunked) throw_named("java/lang/IllegalStateException", "Chunked mode already set");
  if (c->fixedLength >= 0) throw_named("java/lang/IllegalStateException", "Fixed length mode already set");
  if (len < 0) {
    throw_named("java/lang/IllegalArgumentException", "invalid content length");
    return;
  }
  c->fixedLength = len;
  c->streaming = 1;
}

void jc_conn_setChunkedStreamingMode(int64_t o, int32_t chunkLen) {
  jc_conn *c = conn_of(o);
  if (c->requestSent || c->out != 0) throw_named("java/lang/IllegalStateException", "Already connected");
  if (c->fixedLength >= 0) throw_named("java/lang/IllegalStateException", "Fixed length mode already set");
  c->chunked = 1;
  c->chunkSize = chunkLen > 0 ? chunkLen : 4096;
  c->streaming = 1;
}

int32_t jc_conn_usingProxy(int64_t o) {
  jc_conn *c = conn_of(o);
  if (!c->requestSent && !c->responseRead) conn_ensure_sent(c);
  return c->useProxy;
}

void jc_conn_setUseCaches(int64_t o, int32_t flag) { conn_of(o)->useCaches = flag != 0; }
int32_t jc_conn_getUseCaches(int64_t o) { return conn_of(o)->useCaches; }
void jc_http_setDefaultUseCaches(int32_t flag) { g_defaultUseCaches = flag != 0; }
int32_t jc_http_getDefaultUseCaches(void) { return g_defaultUseCaches; }
void jc_conn_setAllowUserInteraction(int64_t o, int32_t flag) { conn_of(o)->allowUserInteraction = flag != 0; }
int32_t jc_conn_getAllowUserInteraction(int64_t o) { return conn_of(o)->allowUserInteraction; }
int32_t jc_http_getDefaultAllowUserInteraction(void) { return g_defaultAllowUserInteraction; }
void jc_http_setDefaultAllowUserInteraction(int32_t flag) { g_defaultAllowUserInteraction = flag != 0; }
void jc_conn_setIfModifiedSince(int64_t o, int64_t millis) {
  jc_conn *c = conn_of(o);
  c->ifModifiedSince = millis;
  c->ifModifiedSinceSet = 1;
}
int64_t jc_conn_getIfModifiedSince(int64_t o) { return conn_of(o)->ifModifiedSince; }

int64_t jc_url_openStream(int64_t o) {
  int64_t conn = jc_url_openConnection(o);
  return jc_conn_getInputStream(conn);
}

int64_t jc_url_getContent(int64_t o) { return jc_url_openStream(o); }
