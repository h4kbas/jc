/* java.net URI, IDN, authenticator, cookies, proxy selection and interfaces. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

/* ---------------------------------------------------------------- helpers */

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

static int64_t str_cstr(const char *b) {
  return jc_string_from_utf8(b != NULL ? b : "", b != NULL ? (int32_t)strlen(b) : 0);
}

static int64_t str_n(const char *b, size_t n) {
  return jc_string_from_utf8(b != NULL ? b : "", (int32_t)n);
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

static void throw_named(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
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

static void *iface_fn(int64_t obj, const char *iface, const char *name, const char *desc) {
  if (obj == 0) return NULL;
  jc_class *k = jc_class_of(obj);
  jc_class *i = jc_class_for_name(iface);
  if (k == NULL || i == NULL) return NULL;
  return jc_itab_lookup_opt(k, i, name, desc);
}

/* ------------------------------------------------------------- URI parsing */

typedef struct jc_uri {
  int64_t spec;
  int64_t scheme;
  int64_t authority;
  int64_t userinfo;
  int64_t host;
  int64_t path;
  int64_t query;
  int64_t fragment;
  int64_t opaque;
  int64_t ssp;
  int32_t port;
  int32_t hasAuthority;
  int32_t isOpaque;
  int32_t isAbsolute;
} jc_uri;

static jc_uri *uri_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_uri *u = *(jc_uri **)((char *)(intptr_t)o + 8);
  if (u == NULL) jc_throw_null();
  return u;
}

static int is_hex(int c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return c - 'A' + 10;
}

/* uri_validate_chars checks forbidden ASCII/control chars and percent escapes. */
static const char *uri_validate_chars(const char *s, int32_t *errIndex) {
  const char *authority = NULL;
  const char *colon = strchr(s, ':');
  if (colon != NULL && colon[1] == '/' && colon[2] == '/') authority = colon + 3;
  for (const char *p = s; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c <= 0x20 || c == 0x7f) {
      *errIndex = (int32_t)(p - s);
      if (authority != NULL && p >= authority) {
        const char *slash = strchr(authority, '/');
        if (slash == NULL || p < slash) return "Illegal character in authority";
      }
      return "Illegal character in path";
    }
    if (c == '%') {
      if (!is_hex((unsigned char)p[1]) || !is_hex((unsigned char)p[2])) {
        *errIndex = (int32_t)(p - s);
        return "Malformed escape pair";
      }
      p += 2;
    }
  }
  return NULL;
}

/* throw_urise creates a populated URISyntaxException. */
static void throw_urise(const char *input, const char *reason, int32_t index) {
  jc_class *k = jc_class_for_name("java/net/URISyntaxException");
  if (k == NULL) {
    throw_named("java/lang/IllegalArgumentException", reason);
    return;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  char msg[1024];
  snprintf(msg, sizeof msg, "%s at index %d: %s", reason, index, input != NULL ? input : "");
  jc_throwable_init((int64_t)(intptr_t)o, str_cstr(msg));
  /* URISyntaxException layout: Throwable(40) + input@40 + reason@48 + index@56. */
  *(int64_t *)((char *)o + 40) = str_cstr(input != NULL ? input : "");
  *(int64_t *)((char *)o + 48) = str_cstr(reason != NULL ? reason : "");
  *(int32_t *)((char *)o + 56) = index;
  jc_throw((int64_t)(intptr_t)o);
}

static int valid_scheme(const char *s, size_t n) {
  if (n == 0) return 0;
  if (!isalpha((unsigned char)s[0])) return 0;
  for (size_t i = 1; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (!(isalnum(c) || c == '+' || c == '-' || c == '.')) return 0;
  }
  return 1;
}

static char *decode_percent(const char *s) {
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '%' && is_hex((unsigned char)s[i + 1]) && is_hex((unsigned char)s[i + 2])) {
      out[k++] = (char)((hexval((unsigned char)s[i + 1]) << 4) | hexval((unsigned char)s[i + 2]));
      i += 2;
    } else {
      out[k++] = s[i];
    }
  }
  out[k] = '\0';
  return out;
}

static char *encode_uri_component(const char *s, const char *allowed) {
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n * 3 + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (isalnum(c) || strchr(allowed, c) != NULL) {
      out[k++] = (char)c;
    } else {
      static const char *hex = "0123456789ABCDEF";
      out[k++] = '%';
      out[k++] = hex[(c >> 4) & 0xF];
      out[k++] = hex[c & 0xF];
    }
  }
  out[k] = '\0';
  return out;
}

/* URI component quoting used by the multi-argument constructors.  '%' is
   always escaped by these constructors, while visible non-ASCII bytes pass
   through unchanged like the JDK's quote() helper. */
static char *quote_uri_component(const char *s, const char *extra) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  char *out = (char *)GC_MALLOC(n * 3 + 1);
  size_t k = 0;
  static const char *hex = "0123456789ABCDEF";
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    int allowed = 0;
    if (c < 0x80) {
      allowed = isalnum(c) || strchr("-_.!~*'()", c) != NULL ||
                strchr(extra, c) != NULL;
    } else {
      allowed = 1;
    }
    if (allowed) {
      out[k++] = (char)c;
    } else {
      out[k++] = '%';
      out[k++] = hex[(c >> 4) & 0xF];
      out[k++] = hex[c & 0xF];
    }
  }
  out[k] = '\0';
  return out;
}

static char *quote_uri_authority(const char *s) {
  if (s == NULL) return NULL;
  size_t n = strlen(s);
  if (n > 0 && s[0] == '[') {
    const char *close = strchr(s, ']');
    if (close != NULL) {
      size_t prefix = (size_t)(close - s + 1);
      char *tail = quote_uri_component(close + 1, "$;:@&=+,");
      char *out = (char *)GC_MALLOC(prefix + strlen(tail) + 1);
      memcpy(out, s, prefix);
      strcpy(out + prefix, tail);
      return out;
    }
  }
  return quote_uri_component(s, "$;:@&=+,[],");
}

static int uri_ascii_alnum(int c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int uri_ascii_alpha(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static int valid_userinfo_chars(const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '%') {
      if (i + 2 >= n || !is_hex((unsigned char)s[i + 1]) ||
          !is_hex((unsigned char)s[i + 2]))
        return 0;
      i += 2;
      continue;
    }
    if (c >= 0x80) continue;
    if (uri_ascii_alnum(c) || strchr("-_.!~*'()", c) != NULL ||
        strchr(";:&=+$,", c) != NULL)
      continue;
    return 0;
  }
  return 1;
}

static int valid_reg_authority_chars(const char *s, size_t n) {
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '%') {
      if (i + 2 >= n || !is_hex((unsigned char)s[i + 1]) ||
          !is_hex((unsigned char)s[i + 2]))
        return 0;
      i += 2;
      continue;
    }
    if (c >= 0x80) continue;
    if (uri_ascii_alnum(c) || strchr("-_.!~*'()", c) != NULL ||
        strchr("$;:@&=+,", c) != NULL)
      continue;
    return 0;
  }
  return 1;
}

static int parse_uri_port(const char *s, const char *end, int32_t *out) {
  if (s >= end) {
    *out = -1;
    return 1;
  }
  long long v = 0;
  for (const char *p = s; p < end; p++) {
    if (*p < '0' || *p > '9') return 0;
    v = v * 10 + (*p - '0');
    if (v > 2147483647LL) return 0;
  }
  *out = (int32_t)v;
  return 1;
}

static int valid_ipv4_host(const char *s, size_t n) {
  int parts = 0;
  size_t i = 0;
  while (i < n) {
    int digits = 0;
    long v = 0;
    while (i < n && s[i] >= '0' && s[i] <= '9') {
      v = v * 10 + (s[i] - '0');
      if (v > 255) return 0;
      digits++;
      i++;
    }
    if (digits == 0) return 0;
    parts++;
    if (i < n) {
      if (s[i] != '.') return 0;
      i++;
      if (i == n) return 0;
    }
  }
  return parts == 4;
}

static int valid_hostname(const char *s, size_t n) {
  if (n == 0) return 0;
  size_t pos = 0;
  size_t last = 0;
  while (pos < n) {
    size_t ls = pos;
    if (!uri_ascii_alnum((unsigned char)s[pos])) return 0;
    pos++;
    while (pos < n &&
           (uri_ascii_alnum((unsigned char)s[pos]) || s[pos] == '-'))
      pos++;
    if (pos > ls + 1 && s[pos - 1] == '-') return 0;
    last = ls;
    if (pos < n) {
      if (s[pos] != '.') return 0;
      pos++;
      if (pos == n) break;
    }
  }
  if (last > 0 && !uri_ascii_alpha((unsigned char)s[last])) return 0;
  return 1;
}

static int valid_ipv6_literal(const char *s, size_t n) {
  const char *pct = memchr(s, '%', n);
  if (pct != NULL) {
    if (pct == s) return 0;
    const char *scope = pct + 1;
    size_t slen = (size_t)(s + n - scope);
    if (slen == 0) return 0;
    for (size_t i = 0; i < slen; i++) {
      unsigned char c = (unsigned char)scope[i];
      if (!(uri_ascii_alnum(c) || c == '_' || c == '.')) return 0;
    }
    n = (size_t)(pct - s);
  }
  if (n == 0) return 0;
  size_t i = 0;
  int compressed = 0;
  int groups = 0;
  if (n >= 2 && s[0] == ':' && s[1] == ':') {
    compressed = 1;
    i = 2;
    if (i == n) return 1;
  } else if (s[0] == ':') {
    return 0;
  }
  while (i < n) {
    size_t start = i;
    int dots = 0;
    while (i < n && s[i] != ':') {
      if (s[i] == '.') {
        dots = 1;
      } else if (!isxdigit((unsigned char)s[i])) {
        return 0;
      }
      i++;
    }
    if (i == start) return 0;
    if (dots) {
      if (!valid_ipv4_host(s + start, i - start)) return 0;
      groups += 2;
      if (i < n) return 0;
    } else {
      if (i - start > 4) return 0;
      groups++;
    }
    if (i < n) {
      if (i + 1 < n && s[i + 1] == ':') {
        if (compressed) return 0;
        compressed = 1;
        i += 2;
        if (i == n) break;
      } else {
        i++;
        if (i == n) return 0;
      }
    }
  }
  if (compressed) return groups < 8;
  return groups == 8;
}

/* Try to read the authority as [userinfo@]host[:port].  On failure leave the
   URI components untouched so the caller can fall back to a registry-based
   authority. */
static int parse_server_authority(jc_uri *u, const char *auth, size_t len) {
  const char *at = memchr(auth, '@', len);
  const char *hp = auth;
  size_t uilen = 0;
  int hasUI = 0;
  if (at != NULL) {
    uilen = (size_t)(at - auth);
    if (!valid_userinfo_chars(auth, uilen)) return 0;
    hasUI = 1;
    hp = at + 1;
  }
  const char *end = auth + len;
  if (hp >= end) return 0;
  int64_t host = 0;
  int32_t port = -1;
  if (*hp == '[') {
    const char *close = memchr(hp, ']', (size_t)(end - hp));
    if (close == NULL) return 0;
    if (!valid_ipv6_literal(hp + 1, (size_t)(close - hp - 1))) return 0;
    const char *rest = close + 1;
    if (rest < end) {
      if (*rest != ':') return 0;
      if (!parse_uri_port(rest + 1, end, &port)) return 0;
    }
    host = str_n(hp, (size_t)(close - hp + 1));
  } else {
    const char *colon = memchr(hp, ':', (size_t)(end - hp));
    const char *hend = colon != NULL ? colon : end;
    if (hend == hp) return 0;
    size_t hlen = (size_t)(hend - hp);
    if (!valid_ipv4_host(hp, hlen) && !valid_hostname(hp, hlen)) return 0;
    if (colon != NULL) {
      if (!parse_uri_port(colon + 1, end, &port)) return 0;
    }
    host = str_n(hp, hlen);
  }
  if (hasUI) u->userinfo = str_n(auth, uilen);
  u->host = host;
  u->port = port;
  return 1;
}

static int parse_authority_into(jc_uri *u, const char *auth, size_t len) {
  if (len == 0) {
    u->hasAuthority = 0;
    return 1;
  }
  u->hasAuthority = 1;
  u->authority = str_n(auth, len);
  if (parse_server_authority(u, auth, len)) return 1;
  u->userinfo = 0;
  u->host = 0;
  u->port = -1;
  if (!valid_reg_authority_chars(auth, len)) return 0;
  return 1;
}

static void uri_parse(const char *spec, jc_uri *u, int32_t *errIndex, const char **errReason) {
  memset(u, 0, sizeof *u);
  u->port = -1;
  *errIndex = 0;
  *errReason = "Invalid URI";
  if (spec == NULL) {
    *errReason = "Null input";
    return;
  }
  const char *vreason = uri_validate_chars(spec, errIndex);
  if (vreason != NULL) {
    *errReason = vreason;
    return;
  }
  u->spec = str_cstr(spec);
  const char *hash = strchr(spec, '#');
  const char *mainEnd = hash != NULL ? hash : spec + strlen(spec);
  if (hash != NULL) u->fragment = str_cstr(hash + 1);

  const char *colon = NULL;
  for (const char *p = spec; p < mainEnd; p++) {
    if (*p == ':') {
      colon = p;
      break;
    }
    if (*p == '/' || *p == '?') break;
  }
  const char *rest = spec;
  const char *restEnd = mainEnd;
  if (colon != NULL) {
    size_t sn = (size_t)(colon - spec);
    if (!valid_scheme(spec, sn)) {
      *errReason = "Illegal character in scheme name";
      *errIndex = (int32_t)sn;
      return;
    }
    u->scheme = str_n(spec, sn);
    u->isAbsolute = 1;
    rest = colon + 1;
    if (rest >= restEnd) {
      *errReason = "Expected scheme-specific part";
      *errIndex = (int32_t)(rest - spec);
      return;
    }
  }

  int hierarchical = !(u->scheme != 0 && rest[0] != '/');
  if (!hierarchical) {
    /* Opaque URI: the query-looking suffix belongs to the SSP. */
    u->isOpaque = 1;
    u->opaque = str_n(rest, (size_t)(restEnd - rest));
    u->ssp = u->opaque;
    u->path = 0;
    u->query = 0;
    *errReason = NULL;
    return;
  }

  const char *qmark = memchr(rest, '?', (size_t)(restEnd - rest));
  const char *pathEnd = qmark != NULL ? qmark : restEnd;
  if (qmark != NULL) u->query = str_n(qmark + 1, (size_t)(restEnd - qmark - 1));

  if (rest + 1 < pathEnd && rest[0] == '/' && rest[1] == '/') {
    const char *authStart = rest + 2;
    const char *authEnd = authStart;
    while (authEnd < pathEnd && *authEnd != '/') authEnd++;
    if (!parse_authority_into(u, authStart, (size_t)(authEnd - authStart))) {
      *errReason = "Invalid authority";
      *errIndex = (int32_t)(authStart - spec);
      return;
    }
    if (authEnd < pathEnd) u->path = str_n(authEnd, (size_t)(pathEnd - authEnd));
    else u->path = str_cstr("");
  } else {
    u->path = str_n(rest, (size_t)(pathEnd - rest));
  }

  size_t cap = 16;
  if (u->hasAuthority) cap += strlen(to_utf8(u->authority)) + 2;
  if (u->path != 0) cap += strlen(to_utf8(u->path));
  if (u->query != 0) cap += strlen(to_utf8(u->query)) + 1;
  char *ssp = (char *)GC_MALLOC(cap);
  ssp[0] = '\0';
  size_t at = 0;
  if (u->hasAuthority) {
    ssp[at++] = '/';
    ssp[at++] = '/';
    const char *a = to_utf8(u->authority);
    size_t an = strlen(a);
    memcpy(ssp + at, a, an);
    at += an;
  }
  if (u->path != 0) {
    const char *p = to_utf8(u->path);
    size_t pn = strlen(p);
    memcpy(ssp + at, p, pn);
    at += pn;
  }
  if (u->query != 0) {
    ssp[at++] = '?';
    const char *q = to_utf8(u->query);
    size_t qn = strlen(q);
    memcpy(ssp + at, q, qn);
    at += qn;
  }
  ssp[at] = '\0';
  u->ssp = str_cstr(ssp);
  *errReason = NULL;
}

static void uri_store(int64_t o, jc_uri *u) {
  jc_uri *stored = (jc_uri *)GC_MALLOC(sizeof(jc_uri));
  *stored = *u;
  *(jc_uri **)((char *)(intptr_t)o + 8) = stored;
}

static int64_t uri_new(const char *spec);

void jc_uri_init(int64_t o, int64_t spec) {
  if (o == 0 || spec == 0) jc_throw_null();
  char *s = to_utf8(spec);
  jc_uri u;
  int32_t idx = 0;
  const char *reason = NULL;
  uri_parse(s, &u, &idx, &reason);
  if (reason != NULL) {
    throw_urise(s, reason, idx);
    return;
  }
  uri_store(o, &u);
}

static char *uri_build_string(int64_t scheme, int64_t authority, int64_t path, int64_t query,
                              int64_t fragment, int opaque, int hasAuth) {
  size_t cap = 64;
  const char *sc = scheme != 0 ? to_utf8(scheme) : NULL;
  const char *au = authority != 0 ? to_utf8(authority) : NULL;
  const char *pa = path != 0 ? to_utf8(path) : NULL;
  const char *qu = query != 0 ? to_utf8(query) : NULL;
  const char *fr = fragment != 0 ? to_utf8(fragment) : NULL;
  if (sc) cap += strlen(sc) + 1;
  if (au) cap += strlen(au) + 2;
  if (pa) cap += strlen(pa);
  if (qu) cap += strlen(qu) + 1;
  if (fr) cap += strlen(fr) + 1;
  char *out = (char *)GC_MALLOC(cap);
  size_t at = 0;
  if (sc) {
    size_t n = strlen(sc);
    memcpy(out + at, sc, n);
    at += n;
    out[at++] = ':';
  }
  if (!opaque && hasAuth) {
    out[at++] = '/';
    out[at++] = '/';
    if (au) {
      size_t n = strlen(au);
      memcpy(out + at, au, n);
      at += n;
    }
  }
  if (pa) {
    size_t n = strlen(pa);
    memcpy(out + at, pa, n);
    at += n;
  }
  if (qu) {
    out[at++] = '?';
    size_t n = strlen(qu);
    memcpy(out + at, qu, n);
    at += n;
  }
  if (fr) {
    out[at++] = '#';
    size_t n = strlen(fr);
    memcpy(out + at, fr, n);
    at += n;
  }
  out[at] = '\0';
  return out;
}

static int64_t uri_new(const char *spec) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/URI"));
  jc_uri_init(o, str_cstr(spec));
  return o;
}

int64_t jc_uri_parse_new(int64_t spec) {
  if (spec == 0) jc_throw_null();
  char *s = to_utf8(spec);
  return uri_new(s);
}

int64_t jc_uri_create(int64_t spec) {
  if (spec == 0) jc_throw_null();
  char *s = to_utf8(spec);
  jc_uri u;
  int32_t idx = 0;
  const char *reason = NULL;
  uri_parse(s, &u, &idx, &reason);
  if (reason != NULL) {
    throw_named("java/lang/IllegalArgumentException", reason);
    return 0;
  }
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/URI"));
  uri_store(o, &u);
  return o;
}

void jc_uri_init3(int64_t o, int64_t scheme, int64_t ssp, int64_t fragment) {
  if (o == 0) jc_throw_null();
  const char *sc = scheme != 0 ? to_utf8(scheme) : NULL;
  const char *sp = ssp != 0 ? to_utf8(ssp) : "";
  const char *fr = fragment != 0 ? to_utf8(fragment) : NULL;
  char *qsp = quote_uri_component(sp, ";/?:@&=+$,[]");
  char *qfr = fr != NULL ? quote_uri_component(fr, ";/?:@&=+$,[]") : NULL;
  size_t cap = strlen(qsp) + (sc ? strlen(sc) + 1 : 0) +
               (qfr ? strlen(qfr) + 1 : 0) + 8;
  char *out = (char *)GC_MALLOC(cap);
  size_t at = 0;
  if (sc != NULL) {
    size_t n = strlen(sc);
    memcpy(out + at, sc, n);
    at += n;
    out[at++] = ':';
  }
  size_t sn = strlen(qsp);
  memcpy(out + at, qsp, sn);
  at += sn;
  if (qfr != NULL) {
    out[at++] = '#';
    size_t fn = strlen(qfr);
    memcpy(out + at, qfr, fn);
    at += fn;
  }
  out[at] = '\0';
  jc_uri_init(o, str_cstr(out));
}

void jc_uri_init7(int64_t o, int64_t scheme, int64_t userInfo, int64_t host, int32_t port,
                  int64_t path, int64_t query, int64_t fragment) {
  if (o == 0) jc_throw_null();
  const char *sc = scheme != 0 ? to_utf8(scheme) : NULL;
  const char *pa = path != 0 ? to_utf8(path) : NULL;
  char *auth = NULL;
  if (host != 0) {
    const char *h = to_utf8(host);
    const char *ui = userInfo != 0 ? to_utf8(userInfo) : NULL;
    int needBrackets = strchr(h, ':') != NULL &&
                       !(h[0] == '[' && h[strlen(h) - 1] == ']');
    size_t hcap = strlen(h) + (needBrackets ? 2 : 0) + 1;
    char *hb = (char *)GC_MALLOC(hcap);
    if (needBrackets)
      snprintf(hb, hcap, "[%s]", h);
    else
      snprintf(hb, hcap, "%s", h);
    char *qui = ui != NULL ? quote_uri_component(ui, ";:&=+$,") : NULL;
    size_t cap = strlen(hb) + (qui ? strlen(qui) + 1 : 0) + 32;
    auth = (char *)GC_MALLOC(cap);
    if (qui != NULL && qui[0] != '\0')
      snprintf(auth, cap, "%s@%s", qui, hb);
    else
      snprintf(auth, cap, "%s", hb);
    if (port >= 0) {
      size_t n = strlen(auth);
      snprintf(auth + n, cap - n, ":%d", port);
    }
  }
  char *qpath = pa != NULL ? quote_uri_component(pa, ":@&=+$,;/") : NULL;
  char *qquery = query != 0 ? quote_uri_component(to_utf8(query), ";/?:@&=+$,[]") : NULL;
  char *qfr = fragment != 0 ? quote_uri_component(to_utf8(fragment), ";/?:@&=+$,[]") : NULL;
  char *out = uri_build_string(scheme, auth != NULL ? str_cstr(auth) : 0,
                               qpath != NULL ? str_cstr(qpath) : str_cstr(""),
                               qquery != NULL ? str_cstr(qquery) : 0,
                               qfr != NULL ? str_cstr(qfr) : 0, 0, host != 0);
  if (sc != NULL && pa != NULL && pa[0] != '\0' && pa[0] != '/') {
    throw_urise(out, "Relative path in absolute URI", -1);
    return;
  }
  jc_uri_init(o, str_cstr(out));
}

void jc_uri_init4(int64_t o, int64_t scheme, int64_t host, int64_t path, int64_t fragment) {
  jc_uri_init7(o, scheme, 0, host, -1, path, 0, fragment);
}

void jc_uri_init5(int64_t o, int64_t scheme, int64_t authority, int64_t path, int64_t query,
                  int64_t fragment) {
  if (o == 0) jc_throw_null();
  const char *sc = scheme != 0 ? to_utf8(scheme) : NULL;
  const char *pa = path != 0 ? to_utf8(path) : NULL;
  const char *au = authority != 0 ? to_utf8(authority) : NULL;
  char *qau = au != NULL ? quote_uri_authority(au) : NULL;
  char *qpath = pa != NULL ? quote_uri_component(pa, ":@&=+$,;/") : NULL;
  char *qquery = query != 0 ? quote_uri_component(to_utf8(query), ";/?:@&=+$,[]") : NULL;
  char *qfr = fragment != 0 ? quote_uri_component(to_utf8(fragment), ";/?:@&=+$,[]") : NULL;
  char *out = uri_build_string(scheme, qau != NULL ? str_cstr(qau) : 0,
                               qpath != NULL ? str_cstr(qpath) : str_cstr(""),
                               qquery != NULL ? str_cstr(qquery) : 0,
                               qfr != NULL ? str_cstr(qfr) : 0, 0, authority != 0);
  if (sc != NULL && pa != NULL && pa[0] != '\0' && pa[0] != '/') {
    throw_urise(out, "Relative path in absolute URI", -1);
    return;
  }
  jc_uri_init(o, str_cstr(out));
}

int64_t jc_uri_getScheme(int64_t o) { return uri_of(o)->scheme; }
int64_t jc_uri_getRawSchemeSpecificPart(int64_t o) { return uri_of(o)->ssp; }
int64_t jc_uri_getSchemeSpecificPart(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->ssp == 0) return 0;
  char *raw = to_utf8(u->ssp);
  /* Opaque schemes like mailto do not have percent decoding in the JDK for
     the full SSP; decoding is still harmless for ordinary escaped URIs. */
  if (strchr(raw, '%') == NULL) return u->ssp;
  return str_cstr(decode_percent(raw));
}
int64_t jc_uri_getRawAuthority(int64_t o) { return uri_of(o)->authority; }
int64_t jc_uri_getAuthority(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->authority == 0) return 0;
  return str_cstr(decode_percent(to_utf8(u->authority)));
}
int64_t jc_uri_getRawUserInfo(int64_t o) { return uri_of(o)->userinfo; }
int64_t jc_uri_getUserInfo(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->userinfo == 0) return 0;
  return str_cstr(decode_percent(to_utf8(u->userinfo)));
}
int64_t jc_uri_getHost(int64_t o) { return uri_of(o)->host; }
int32_t jc_uri_getPort(int64_t o) { return uri_of(o)->port; }
int64_t jc_uri_getRawPath(int64_t o) {
  jc_uri *u = uri_of(o);
  return u->isOpaque ? 0 : u->path;
}
int64_t jc_uri_getPath(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->isOpaque || u->path == 0) return 0;
  char *raw = to_utf8(u->path);
  if (strchr(raw, '%') == NULL) return u->path;
  return str_cstr(decode_percent(raw));
}
int64_t jc_uri_getRawQuery(int64_t o) { return uri_of(o)->query; }
int64_t jc_uri_getQuery(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->query == 0) return 0;
  char *raw = to_utf8(u->query);
  if (strchr(raw, '%') == NULL) return u->query;
  return str_cstr(decode_percent(raw));
}
int64_t jc_uri_getRawFragment(int64_t o) { return uri_of(o)->fragment; }
int64_t jc_uri_getFragment(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->fragment == 0) return 0;
  char *raw = to_utf8(u->fragment);
  if (strchr(raw, '%') == NULL) return u->fragment;
  return str_cstr(decode_percent(raw));
}
int32_t jc_uri_isAbsolute(int64_t o) { return uri_of(o)->isAbsolute; }
int32_t jc_uri_isOpaque(int64_t o) { return uri_of(o)->isOpaque; }

/* normalize_path mirrors java.net.URI's normalize(String): duplicate slashes
   are collapsed, "." segments are removed, ".." removes a preceding non-".."
   segment, leading ".." segments are retained, and a relative result whose
   first surviving segment contains ':' gets a leading ".". */
typedef struct uri_seg {
  const char *s;
  size_t len;
  int active;
  int slashAfter;
} uri_seg;

static char *normalize_path(const char *path) {
  size_t n = strlen(path);
  if (n == 0) return dup_c("");
  int absolute = path[0] == '/';
  uri_seg *segs = (uri_seg *)GC_MALLOC(sizeof(uri_seg) * (n / 2 + 3));
  size_t count = 0;
  size_t i = 0;
  while (i < n) {
    while (i < n && path[i] == '/') i++;
    if (i >= n) break;
    size_t start = i;
    while (i < n && path[i] != '/') i++;
    segs[count].s = path + start;
    segs[count].len = i - start;
    segs[count].active = 1;
    segs[count].slashAfter = (i < n);
    count++;
  }
  for (size_t k = 0; k < count; k++) {
    if (!segs[k].active) continue;
    if (segs[k].len == 1 && segs[k].s[0] == '.') {
      segs[k].active = 0;
    } else if (segs[k].len == 2 && segs[k].s[0] == '.' && segs[k].s[1] == '.') {
      long j = (long)k - 1;
      while (j >= 0 && !segs[j].active) j--;
      if (j >= 0 &&
          !(segs[j].len == 2 && segs[j].s[0] == '.' && segs[j].s[1] == '.')) {
        segs[k].active = 0;
        segs[j].active = 0;
      }
    }
  }
  size_t first = 0;
  while (first < count && !segs[first].active) first++;
  int addDot = 0;
  if (!absolute && first < count && first > 0) {
    for (size_t z = 0; z < segs[first].len; z++) {
      if (segs[first].s[z] == ':') {
        addDot = 1;
        break;
      }
    }
  }
  char *out = (char *)GC_MALLOC(n + 4);
  size_t at = 0;
  if (absolute) out[at++] = '/';
  if (addDot) {
    out[at++] = '.';
    out[at++] = '/';
  }
  for (size_t k = 0; k < count; k++) {
    if (!segs[k].active) continue;
    memcpy(out + at, segs[k].s, segs[k].len);
    at += segs[k].len;
    if (segs[k].slashAfter) out[at++] = '/';
  }
  out[at] = '\0';
  return out;
}

int64_t jc_uri_normalize(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->isOpaque || u->path == 0) return o;
  const char *rawPath = to_utf8(u->path);
  if (rawPath[0] == '\0') return o;
  char *norm = normalize_path(rawPath);
  if (strcmp(norm, rawPath) == 0) return o;
  char *out = uri_build_string(u->scheme, u->hasAuthority ? u->authority : 0,
                               str_cstr(norm), u->query, u->fragment, 0,
                               u->hasAuthority);
  return uri_new(out);
}

static int same_authority(const jc_uri *a, const jc_uri *b) {
  if (a->hasAuthority != b->hasAuthority) return 0;
  if (!a->hasAuthority) return 1;
  char *ah = a->authority != 0 ? to_utf8(a->authority) : (char *)"";
  char *bh = b->authority != 0 ? to_utf8(b->authority) : (char *)"";
  return ci_eq(ah, bh);
}

static int64_t uri_copy(const jc_uri *u) {
  int64_t no = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/URI"));
  jc_uri_init(no, u->spec);
  return no;
}

int64_t jc_uri_resolve_uri(int64_t baseObj, int64_t refObj) {
  jc_uri *base = uri_of(baseObj);
  jc_uri *ref = uri_of(refObj);
  if (ref->isOpaque || base->isOpaque) return uri_copy(ref);
  const char *cp = ref->path != 0 ? to_utf8(ref->path) : "";
  if (ref->scheme == 0 && !ref->hasAuthority && cp[0] == '\0' &&
      ref->fragment != 0 && ref->query == 0) {
    if (base->fragment != 0 &&
        strcmp(to_utf8(ref->fragment), to_utf8(base->fragment)) == 0)
      return baseObj;
    char *out = uri_build_string(base->scheme,
                                 base->hasAuthority ? base->authority : 0,
                                 base->path, base->query, ref->fragment, 0,
                                 base->hasAuthority);
    return uri_new(out);
  }
  if (ref->scheme != 0) return uri_copy(ref);
  int64_t scheme = base->scheme;
  int hasAuth = 0;
  int64_t auth = 0;
  int64_t path = 0;
  int64_t query = ref->query;
  if (ref->hasAuthority) {
    hasAuth = 1;
    auth = ref->authority;
    path = ref->path;
  } else {
    hasAuth = base->hasAuthority;
    auth = base->authority;
    const char *bp = base->path != 0 ? to_utf8(base->path) : "";
    if (cp[0] == '/') {
      path = str_cstr(cp);
    } else {
      const char *slash = strrchr(bp, '/');
      size_t dirLen = slash != NULL ? (size_t)(slash - bp + 1) : 0;
      char *merged;
      if (cp[0] == '\0') {
        merged = slash != NULL ? dup_n(bp, dirLen) : dup_c("");
      } else if (slash != NULL || base->scheme == 0) {
        size_t cn = strlen(cp);
        merged = (char *)GC_MALLOC(dirLen + cn + 1);
        if (dirLen > 0) memcpy(merged, bp, dirLen);
        memcpy(merged + dirLen, cp, cn + 1);
      } else {
        size_t cn = strlen(cp);
        merged = (char *)GC_MALLOC(cn + 2);
        merged[0] = '/';
        memcpy(merged + 1, cp, cn + 1);
      }
      char *norm = normalize_path(merged);
      path = str_cstr(norm);
    }
  }
  char *out = uri_build_string(scheme, hasAuth ? auth : 0, path, query,
                               ref->fragment, 0, hasAuth);
  return uri_new(out);
}

int64_t jc_uri_resolve_str(int64_t baseObj, int64_t spec) {
  if (spec == 0) jc_throw_null();
  int64_t ref = jc_uri_parse_new(spec);
  return jc_uri_resolve_uri(baseObj, ref);
}

int64_t jc_uri_relativize(int64_t baseObj, int64_t targetObj) {
  jc_uri *base = uri_of(baseObj);
  jc_uri *target = uri_of(targetObj);
  if (base->isOpaque || target->isOpaque) return uri_copy(target);
  if ((base->scheme != 0) != (target->scheme != 0)) return uri_copy(target);
  if (base->scheme != 0 && !ci_eq(to_utf8(base->scheme), to_utf8(target->scheme)))
    return uri_copy(target);
  if (!same_authority(base, target)) return uri_copy(target);
  const char *bpRaw = base->path != 0 ? to_utf8(base->path) : "";
  const char *tpRaw = target->path != 0 ? to_utf8(target->path) : "";
  char *bp = normalize_path(bpRaw);
  char *cp = normalize_path(tpRaw);
  if (strcmp(bp, cp) != 0) {
    size_t bl = strlen(bp);
    if (bl == 0 || bp[bl - 1] != '/') {
      char *withSlash = (char *)GC_MALLOC(bl + 2);
      memcpy(withSlash, bp, bl);
      withSlash[bl] = '/';
      withSlash[bl + 1] = '\0';
      bp = withSlash;
    }
    size_t bpn = strlen(bp);
    if (strncmp(cp, bp, bpn) != 0) return uri_copy(target);
  }
  const char *fullRel = cp + strlen(bp);
  char *q = target->query != 0 ? to_utf8(target->query) : NULL;
  char *fr = target->fragment != 0 ? to_utf8(target->fragment) : NULL;
  size_t cap = strlen(fullRel) + (q ? strlen(q) + 1 : 0) +
               (fr ? strlen(fr) + 1 : 0) + 8;
  char *out = (char *)GC_MALLOC(cap);
  size_t at = 0;
  size_t rn = strlen(fullRel);
  memcpy(out + at, fullRel, rn);
  at += rn;
  if (q != NULL) {
    out[at++] = '?';
    size_t qn = strlen(q);
    memcpy(out + at, q, qn);
    at += qn;
  }
  if (fr != NULL) {
    out[at++] = '#';
    size_t fn = strlen(fr);
    memcpy(out + at, fr, fn);
    at += fn;
  }
  out[at] = '\0';
  return uri_new(out);
}
int64_t jc_uri_parseServerAuthority(int64_t o) {
  jc_uri *u = uri_of(o);
  if (u->hasAuthority && u->host == 0) {
    throw_urise(to_utf8(u->spec), "Server authority expected", 0);
    return 0;
  }
  return o;
}

int64_t jc_uri_toString(int64_t o) { return uri_of(o)->spec; }
int64_t jc_uri_toASCIIString(int64_t o) {
  jc_uri *u = uri_of(o);
  char *s = to_utf8(u->spec);
  return str_cstr(encode_uri_component(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~:/?#[]@!$&'()*+,;=%"));
}

int64_t jc_uri_toURL(int64_t o) {
  jc_uri *u = uri_of(o);
  if (!u->isAbsolute) {
    throw_named("java/lang/IllegalArgumentException", "URI is not absolute");
    return 0;
  }
  int64_t url = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/URL"));
  jc_url_init(url, u->spec);
  return url;
}

int32_t jc_uri_equals(int64_t aObj, int64_t bObj) {
  if (aObj == bObj) return 1;
  if (aObj == 0 || bObj == 0) return 0;
  jc_class *bk = jc_class_of(bObj);
  if (bk == NULL || strcmp(bk->name, "java/net/URI") != 0) return 0;
  jc_uri *a = uri_of(aObj);
  jc_uri *b = uri_of(bObj);
  int as = a->scheme != 0, bs = b->scheme != 0;
  if (as != bs) return 0;
  if (as && !ci_eq(to_utf8(a->scheme), to_utf8(b->scheme))) return 0;
  if (a->isOpaque != b->isOpaque) return 0;
  if (a->isOpaque) {
    int aq = a->query != 0, bq = b->query != 0;
    if (aq != bq) return 0;
    if (aq && strcmp(to_utf8(a->query), to_utf8(b->query)) != 0) return 0;
    if (a->opaque == 0 || b->opaque == 0) return a->opaque == b->opaque;
    return strcmp(to_utf8(a->opaque), to_utf8(b->opaque)) == 0;
  }
  if (a->hasAuthority != b->hasAuthority) return 0;
  if (a->hasAuthority) {
    int aui = a->userinfo != 0, bui = b->userinfo != 0;
    if (aui != bui) return 0;
    if (aui && strcmp(to_utf8(a->userinfo), to_utf8(b->userinfo)) != 0) return 0;
    int ah = a->host != 0, bh = b->host != 0;
    if (ah != bh) return 0;
    if (ah && !ci_eq(to_utf8(a->host), to_utf8(b->host))) return 0;
    if (a->port != b->port) return 0;
    if (a->host == 0) {
      int aa = a->authority != 0, ba = b->authority != 0;
      if (aa != ba) return 0;
      if (aa && !ci_eq(to_utf8(a->authority), to_utf8(b->authority))) return 0;
    }
  }
  int ap = a->path != 0, bp = b->path != 0;
  if (ap != bp) return 0;
  if (ap && strcmp(to_utf8(a->path), to_utf8(b->path)) != 0) return 0;
  int aq = a->query != 0, bq = b->query != 0;
  if (aq != bq) return 0;
  if (aq && strcmp(to_utf8(a->query), to_utf8(b->query)) != 0) return 0;
  int af = a->fragment != 0, bf = b->fragment != 0;
  if (af != bf) return 0;
  if (af && strcmp(to_utf8(a->fragment), to_utf8(b->fragment)) != 0) return 0;
  return 1;
}

int32_t jc_uri_hashCode(int64_t o) {
  jc_uri *u = uri_of(o);
  const char *s = to_utf8(u->spec);
  /* Normalized hash consistent with case-insensitive scheme/host equals. */
  int32_t h = 1;
  char *scheme = u->scheme != 0 ? to_utf8(u->scheme) : NULL;
  if (scheme != NULL) {
    for (const char *p = scheme; *p; p++) h = 31 * h + tolower((unsigned char)*p);
    h = 31 * h + ':';
  }
  if (u->isOpaque) {
    const char *op = u->opaque != 0 ? to_utf8(u->opaque) : "";
    for (const char *p = op; *p; p++) h = 31 * h + (unsigned char)*p;
    if (u->query != 0) {
      h = 31 * h + '?';
      for (const char *p = to_utf8(u->query); *p; p++) h = 31 * h + (unsigned char)*p;
    }
    return h;
  }
  if (u->hasAuthority) {
    h = 31 * h + '/';
    h = 31 * h + '/';
    if (u->userinfo != 0)
      for (const char *p = to_utf8(u->userinfo); *p; p++) h = 31 * h + (unsigned char)*p;
    if (u->userinfo != 0) h = 31 * h + '@';
    if (u->host != 0) {
      for (const char *p = to_utf8(u->host); *p; p++)
        h = 31 * h + tolower((unsigned char)*p);
    } else if (u->authority != 0) {
      for (const char *p = to_utf8(u->authority); *p; p++)
        h = 31 * h + tolower((unsigned char)*p);
    }
    if (u->port >= 0) h = 31 * h + u->port;
  }
  if (u->path != 0)
    for (const char *p = to_utf8(u->path); *p; p++) h = 31 * h + (unsigned char)*p;
  if (u->query != 0) {
    h = 31 * h + '?';
    for (const char *p = to_utf8(u->query); *p; p++) h = 31 * h + (unsigned char)*p;
  }
  if (u->fragment != 0) {
    h = 31 * h + '#';
    for (const char *p = to_utf8(u->fragment); *p; p++) h = 31 * h + (unsigned char)*p;
  }
  (void)s;
  return h;
}

int32_t jc_uri_compareTo(int64_t aObj, int64_t bObj) {
  if (aObj == bObj) return 0;
  if (jc_uri_equals(aObj, bObj)) return 0;
  jc_uri *a = uri_of(aObj);
  jc_uri *b = uri_of(bObj);
  const char *as = a->scheme != 0 ? to_utf8(a->scheme) : "";
  const char *bs = b->scheme != 0 ? to_utf8(b->scheme) : "";
  /* compare scheme case-insensitively */
  while (*as && *bs) {
    int ac = tolower((unsigned char)*as), bc = tolower((unsigned char)*bs);
    if (ac != bc) return ac < bc ? -1 : 1;
    as++; bs++;
  }
  if (*as || *bs) return *as ? 1 : -1;
  const char *ap = a->isOpaque ? (a->opaque != 0 ? to_utf8(a->opaque) : "")
                               : (a->path != 0 ? to_utf8(a->path) : "");
  const char *bp = b->isOpaque ? (b->opaque != 0 ? to_utf8(b->opaque) : "")
                               : (b->path != 0 ? to_utf8(b->path) : "");
  int r = strcmp(ap, bp);
  return r < 0 ? -1 : r > 0 ? 1 : 0;
}
/* URISyntaxException */
void jc_urise_init(int64_t o, int64_t input, int64_t reason, int32_t index) {
  if (o == 0) jc_throw_null();
  const char *in = input != 0 ? to_utf8(input) : "";
  const char *re = reason != 0 ? to_utf8(reason) : "";
  char msg[1024];
  snprintf(msg, sizeof msg, "%s at index %d: %s", re, index, in);
  jc_throwable_init(o, str_cstr(msg));
  *(int64_t *)((char *)(intptr_t)o + 40) = input != 0 ? input : str_cstr("");
  *(int64_t *)((char *)(intptr_t)o + 48) = reason != 0 ? reason : str_cstr("");
  *(int32_t *)((char *)(intptr_t)o + 56) = index;
}
void jc_urise_init_reason(int64_t o, int64_t reason) {
  jc_urise_init(o, str_cstr(""), reason, -1);
}
int64_t jc_urise_getInput(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 40);
}
int64_t jc_urise_getReason(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 48);
}
int32_t jc_urise_getIndex(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 56);
}

/* --------------------------------------------------------------- IDN */

static int is_basic_cp(uint32_t c) { return c < 0x80; }

static uint32_t *str_to_cps(jc_string *s, int32_t *outLen) {
  uint32_t *cps = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(s->length + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s->length) {
      uint32_t lo = s->chars[i + 1];
      if (lo >= 0xDC00 && lo <= 0xDFFF) {
        c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
        i++;
      }
    }
    cps[n++] = c;
  }
  *outLen = n;
  return cps;
}

static int64_t cps_to_str(const uint32_t *cps, int32_t n) {
  char *utf8 = (char *)GC_MALLOC((size_t)n * 4 + 1);
  size_t k = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = cps[i];
    if (c < 0x80) {
      utf8[k++] = (char)c;
    } else if (c < 0x800) {
      utf8[k++] = (char)(0xC0 | (c >> 6));
      utf8[k++] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      utf8[k++] = (char)(0xE0 | (c >> 12));
      utf8[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      utf8[k++] = (char)(0x80 | (c & 0x3F));
    } else {
      utf8[k++] = (char)(0xF0 | (c >> 18));
      utf8[k++] = (char)(0x80 | ((c >> 12) & 0x3F));
      utf8[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      utf8[k++] = (char)(0x80 | (c & 0x3F));
    }
  }
  return jc_string_from_utf8(utf8, (int32_t)k);
}

static uint32_t idn_adapt(uint32_t delta, uint32_t numpoints, int firsttime) {
  delta = firsttime ? delta / 700 : delta / 2;
  delta += delta / numpoints;
  uint32_t k = 0;
  while (delta > 455) {
    delta /= 35;
    k += 36;
  }
  return k + (36 * delta) / (delta + 38);
}

static char idn_digit(uint32_t d) {
  return d < 26 ? (char)('a' + d) : (char)('0' + (d - 26));
}

static int idn_value(int c) {
  if (c >= 'a' && c <= 'z') return c - 'a';
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= '0' && c <= '9') return c - '0' + 26;
  return -1;
}

static char *punycode_encode(const uint32_t *cps, int32_t n) {
  char *out = (char *)GC_MALLOC((size_t)n * 8 + 16);
  size_t at = 0;
  int32_t basic = 0;
  for (int32_t i = 0; i < n; i++) {
    if (is_basic_cp(cps[i])) {
      out[at++] = (char)tolower((int)cps[i]);
      basic++;
    }
  }
  if (basic > 0) out[at++] = '-';
  uint32_t b = (uint32_t)basic;
  uint32_t h = b;
  uint32_t nn = 128;
  uint32_t delta = 0;
  uint32_t bias = 72;
  while (h < (uint32_t)n) {
    uint32_t m = 0xFFFFFFFFu;
    for (int32_t i = 0; i < n; i++)
      if (cps[i] >= nn && cps[i] < m) m = cps[i];
    delta += (m - nn) * (h + 1);
    nn = m;
    for (int32_t i = 0; i < n; i++) {
      uint32_t c = cps[i];
      if (c < nn) delta++;
      if (c == nn) {
        uint32_t q = delta;
        for (uint32_t k = 36;; k += 36) {
          uint32_t t = k <= bias ? 1 : (k >= bias + 26 ? 26 : k - bias);
          if (q < t) break;
          out[at++] = idn_digit(t + ((q - t) % (36 - t)));
          q = (q - t) / (36 - t);
        }
        out[at++] = idn_digit(q);
        bias = idn_adapt(delta, h + 1, h == b);
        delta = 0;
        h++;
      }
    }
    delta++;
    nn++;
  }
  out[at] = '\0';
  return out;
}

static int punycode_decode_label(const char *in, size_t inLen, uint32_t **outCps, int32_t *outN) {
  const char *dash = NULL;
  for (size_t i = inLen; i > 0; i--)
    if (in[i - 1] == '-') {
      dash = in + i - 1;
      break;
    }
  uint32_t *cps = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (inLen * 2 + 4));
  int32_t n = 0;
  size_t pos = 0;
  if (dash != NULL) {
    pos = (size_t)(dash - in);
    for (size_t i = 0; i < pos; i++) {
      unsigned char c = (unsigned char)in[i];
      if (c >= 0x80) return 0;
      cps[n++] = (uint32_t)c;
    }
    pos++;
  }
  uint32_t nn = 128, i = 0, bias = 72;
  while (pos < inLen) {
    uint32_t oldi = i, w = 1;
    for (uint32_t k = 36;; k += 36) {
      if (pos >= inLen) return 0;
      int digit = idn_value((unsigned char)in[pos++]);
      if (digit < 0) return 0;
      i += (uint32_t)digit * w;
      uint32_t t = k <= bias ? 1 : (k >= bias + 26 ? 26 : k - bias);
      if ((uint32_t)digit < t) break;
      w *= 36 - t;
      if (w > 0x7FFFFFFFu) return 0;
    }
    uint32_t len = (uint32_t)(n + 1);
    bias = idn_adapt(i - oldi, len, oldi == 0);
    nn += i / len;
    i %= len;
    if (nn > 0x10FFFF) return 0;
    for (int32_t j = n; j > (int32_t)i; j--) cps[j] = cps[j - 1];
    cps[i] = nn;
    n++;
    i++;
  }
  *outCps = cps;
  *outN = n;
  return 1;
}

static int is_idn_sep(uint32_t c) { return c == '.' || c == 0x3002 || c == 0xFF0E || c == 0xFF61; }

static int64_t idn_toASCII(int64_t input, int32_t flag) {
  if (input == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)input;
  int32_t n = 0;
  uint32_t *cps = str_to_cps(s, &n);
  if (n == 0) return str_cstr("");
  if (n == 1 && is_idn_sep(cps[0])) return str_cstr(".");
  char *out = (char *)GC_MALLOC((size_t)n * 8 + 16);
  size_t at = 0;
  int32_t start = 0;
  for (int32_t i = 0; i <= n; i++) {
    if (i == n || is_idn_sep(cps[i])) {
      int32_t len = i - start;
      if (len == 0) {
        if (!(i == n && start == n)) {
          throw_named("java/lang/IllegalArgumentException", "Empty label is not a legal name");
          return 0;
        }
      } else {
        int allBasic = 1;
        for (int32_t j = 0; j < len; j++)
          if (!is_basic_cp(cps[start + j])) allBasic = 0;
        if (allBasic) {
          if (len > 63) {
            throw_named("java/lang/IllegalArgumentException", "The label in the input is too long");
            return 0;
          }
          if ((flag & 2) != 0) {
            for (int32_t j = 0; j < len; j++) {
              uint32_t c = cps[start + j];
              if (!(isalnum((int)c) || c == '-')) {
                throw_named("java/lang/IllegalArgumentException",
                            "Contains non-LDH ASCII characters");
                return 0;
              }
            }
            if (cps[start] == '-' || cps[start + len - 1] == '-') {
              throw_named("java/lang/IllegalArgumentException",
                          "Has leading or trailing hyphen");
              return 0;
            }
          }
          for (int32_t j = 0; j < len; j++) out[at++] = (char)cps[start + j];
        } else {
          char *enc = punycode_encode(cps + start, len);
          if (strlen(enc) + 4 > 63) {
            throw_named("java/lang/IllegalArgumentException", "The label in the input is too long");
            return 0;
          }
          memcpy(out + at, "xn--", 4);
          at += 4;
          size_t en = strlen(enc);
          memcpy(out + at, enc, en);
          at += en;
        }
      }
      if (i < n) out[at++] = '.';
      start = i + 1;
    }
  }
  out[at] = '\0';
  return str_cstr(out);
}

static int64_t idn_toUnicode(int64_t input, int32_t flag) {
  (void)flag;
  if (input == 0) jc_throw_null();
  jc_string *s = (jc_string *)(intptr_t)input;
  int32_t n = 0;
  uint32_t *cps = str_to_cps(s, &n);
  uint32_t *out = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(n * 2 + 4));
  int32_t on = 0;
  int32_t start = 0;
  for (int32_t i = 0; i <= n; i++) {
    if (i == n || is_idn_sep(cps[i])) {
      int32_t len = i - start;
      int isAce = len >= 4;
      if (isAce) {
        char *lab = (char *)GC_MALLOC((size_t)len + 1);
        for (int32_t j = 0; j < len; j++) {
          if (cps[start + j] >= 0x80) {
            isAce = 0;
            break;
          }
          lab[j] = (char)tolower((int)cps[start + j]);
        }
        lab[len] = '\0';
        if (isAce && strncmp(lab, "xn--", 4) == 0) {
          uint32_t *dec = NULL;
          int32_t dn = 0;
          if (len > 4 && punycode_decode_label(lab + 4, (size_t)(len - 4), &dec, &dn)) {
            for (int32_t j = 0; j < dn; j++) out[on++] = dec[j];
          } else {
            for (int32_t j = 0; j < len; j++) out[on++] = cps[start + j];
          }
        } else {
          for (int32_t j = 0; j < len; j++) out[on++] = cps[start + j];
        }
      } else {
        for (int32_t j = 0; j < len; j++) out[on++] = cps[start + j];
      }
      if (i < n) out[on++] = '.';
      start = i + 1;
    }
  }
  return cps_to_str(out, on);
}

int64_t jc_idn_toASCII(int64_t input) { return idn_toASCII(input, 0); }
int64_t jc_idn_toASCII_flag(int64_t input, int32_t flag) { return idn_toASCII(input, flag); }
int64_t jc_idn_toUnicode(int64_t input) { return idn_toUnicode(input, 0); }
int64_t jc_idn_toUnicode_flag(int64_t input, int32_t flag) { return idn_toUnicode(input, flag); }

/* ------------------------------------------------------ Authenticator */

typedef struct jc_auth_ctx {
  int64_t host;
  int64_t addr;
  int64_t protocol;
  int64_t prompt;
  int64_t scheme;
  int64_t url;
  int32_t port;
  int32_t reqType;
} jc_auth_ctx;

static jc_auth_ctx g_auth_ctx;
static int64_t g_authenticator = 0;
typedef struct jc_auth_cache_entry {
  char *key;
  char *val;
} jc_auth_cache_entry;
static jc_auth_cache_entry g_auth_cache[32];
static int32_t g_auth_cache_count = 0;

static int64_t password_auth_new(int64_t user, int64_t pass) {
  jc_class *k = jc_class_for_name("java/net/PasswordAuthentication");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = user;
  *(int64_t *)((char *)o + 16) = pass;
  return (int64_t)(intptr_t)o;
}

void jc_pwauth_init(int64_t o, int64_t user, int64_t pass) {
  if (o == 0) jc_throw_null();
  if (user == 0) jc_throw_null();
  if (pass == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = user;
  *(int64_t *)((char *)(intptr_t)o + 16) = pass;
}

int64_t jc_pwauth_getUserName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int64_t jc_pwauth_getPassword(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}

int64_t jc_authenticator_getDefault(void) { return g_authenticator; }
void jc_authenticator_setDefault(int64_t a) {
  g_authenticator = a;
  g_auth_cache_count = 0;
}

int64_t jc_auth_type(int32_t t) {
  static int64_t cache[2];
  if (t < 0 || t > 1) t = 0;
  if (cache[t] != 0) return cache[t];
  jc_class *k = jc_class_for_name("java/net/Authenticator$RequestorType");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_enum_init((int64_t)(intptr_t)o, str_cstr(t == 0 ? "SERVER" : "PROXY"), t);
  cache[t] = (int64_t)(intptr_t)o;
  return cache[t];
}

int64_t jc_authenticator_getRequestingHost(void) { return g_auth_ctx.host; }
int64_t jc_authenticator_getRequestingSite(void) { return g_auth_ctx.addr; }
int32_t jc_authenticator_getRequestingPort(void) { return g_auth_ctx.port; }
int64_t jc_authenticator_getRequestingProtocol(void) { return g_auth_ctx.protocol; }
int64_t jc_authenticator_getRequestingPrompt(void) { return g_auth_ctx.prompt; }
int64_t jc_authenticator_getRequestingScheme(void) { return g_auth_ctx.scheme; }
int64_t jc_authenticator_getRequestingURL(void) { return g_auth_ctx.url; }
int64_t jc_authenticator_getRequestorType(void) { return jc_auth_type(g_auth_ctx.reqType); }
int64_t jc_authenticator_getPasswordAuthentication(int64_t self) {
  if (self == 0) return 0;
  const char *cn = jc_class_of(self)->name;
  if (strcmp(cn, "java/net/Authenticator") == 0) return 0;
  void *fn = iface_fn(self, "jc/AuthenticatorHook", "getPasswordAuthentication",
                      "()Ljava/net/PasswordAuthentication;");
  if (fn == NULL) return 0;
  return ((int64_t (*)(int64_t))fn)(self);
}

static int64_t auth_request_common(int64_t auth, int64_t host, int64_t addr, int32_t port,
                                   int64_t protocol, int64_t prompt, int64_t scheme,
                                   int64_t url, int32_t reqType) {
  int64_t use = auth != 0 ? auth : g_authenticator;
  if (use == 0) return 0;
  jc_auth_ctx saved = g_auth_ctx;
  g_auth_ctx.host = host;
  g_auth_ctx.addr = addr;
  g_auth_ctx.port = port;
  g_auth_ctx.protocol = protocol;
  g_auth_ctx.prompt = prompt;
  g_auth_ctx.scheme = scheme;
  g_auth_ctx.url = url;
  g_auth_ctx.reqType = reqType;
  int64_t result = jc_authenticator_getPasswordAuthentication(use);
  g_auth_ctx = saved;
  return result;
}

int64_t jc_auth_request(int64_t auth, int64_t host, int64_t addr, int32_t port, int64_t protocol,
                        int64_t prompt, int64_t scheme, int64_t url, int32_t reqType) {
  return auth_request_common(auth, host, addr, port, protocol, prompt, scheme, url, reqType);
}
int64_t jc_auth_req6(int64_t host, int64_t addr, int32_t port, int64_t protocol, int64_t prompt,
                     int64_t scheme) {
  return auth_request_common(0, host, addr, port, protocol, prompt, scheme, 0, 0);
}
int64_t jc_auth_req5(int64_t addr, int32_t port, int64_t protocol, int64_t prompt, int64_t scheme) {
  return auth_request_common(0, 0, addr, port, protocol, prompt, scheme, 0, 0);
}
int64_t jc_auth_req7(int64_t auth, int64_t host, int64_t addr, int32_t port, int64_t protocol,
                     int64_t prompt, int64_t scheme) {
  return auth_request_common(auth, host, addr, port, protocol, prompt, scheme, 0, 0);
}
int64_t jc_auth_req8(int64_t host, int64_t addr, int32_t port, int64_t protocol, int64_t prompt,
                     int64_t scheme, int64_t url, int64_t reqType) {
  int32_t rt = reqType != 0 ? jc_enum_ordinal(reqType) : 0;
  return auth_request_common(0, host, addr, port, protocol, prompt, scheme, url, rt);
}

static char *base64_encode(const unsigned char *src, size_t n) {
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
  return out;
}

static void auth_key_for_url(const char *urlStr, int32_t proxy, char *out, size_t cap) {
  const char *p = strstr(urlStr, "://");
  const char *hostStart = p != NULL ? p + 3 : urlStr;
  const char *slash = strchr(hostStart, '/');
  size_t hn = slash != NULL ? (size_t)(slash - hostStart) : strlen(hostStart);
  char *auth = dup_n(hostStart, hn);
  char *at = strrchr(auth, '@');
  if (at != NULL) auth = at + 1;
  int32_t port = 80;
  if (auth[0] == '[') {
    char *close = strchr(auth, ']');
    if (close != NULL && close[1] == ':') port = atoi(close + 2);
  } else {
    char *pc = strrchr(auth, ':');
    if (pc != NULL) {
      port = atoi(pc + 1);
      *pc = '\0';
    }
  }
  snprintf(out, cap, "%s%d:%s", proxy ? "p:" : "s:", port, auth);
}

int64_t jc_auth_cached_header(int64_t urlObj, int32_t proxy) {
  if (g_authenticator == 0) return 0;
  char *urlStr = to_utf8(jc_url_toString(urlObj));
  char key[640];
  auth_key_for_url(urlStr, proxy, key, sizeof key);
  for (int32_t i = 0; i < g_auth_cache_count; i++) {
    if (strcmp(g_auth_cache[i].key, key) == 0) return str_cstr(g_auth_cache[i].val);
  }
  return 0;
}

/* jc_auth_basic_response asks the default Authenticator for credentials and
   returns an "Authorization"/"Proxy-Authorization" header value. */
int64_t jc_auth_basic_response(int64_t urlObj, int32_t proxy, int64_t authHeader) {
  if (g_authenticator == 0) return 0;
  char *urlStr = to_utf8(jc_url_toString(urlObj));
  const char *scheme = "http";
  char *colon = strstr(urlStr, "://");
  char hostBuf[512] = "";
  int32_t port = 80;
  if (colon != NULL) {
    size_t sn = (size_t)(colon - urlStr);
    if (sn >= sizeof hostBuf) sn = sizeof hostBuf - 1;
    memcpy(hostBuf, urlStr, sn);
    hostBuf[sn] = '\0';
    for (char *p = hostBuf; *p; p++) *p = (char)tolower((unsigned char)*p);
    const char *hp = colon + 3;
    const char *slash = strchr(hp, '/');
    size_t hn = slash != NULL ? (size_t)(slash - hp) : strlen(hp);
    char *auth = dup_n(hp, hn);
    char *at = strrchr(auth, '@');
    if (at != NULL) auth = at + 1;
    if (auth[0] == '[') {
      char *close = strchr(auth, ']');
      if (close != NULL) {
        size_t l = (size_t)(close - auth - 1);
        char *h = dup_n(auth + 1, l);
        snprintf(hostBuf, sizeof hostBuf, "%s", h);
        if (close[1] == ':') port = atoi(close + 2);
      }
    } else {
      char *pc = strrchr(auth, ':');
      if (pc != NULL) {
        port = atoi(pc + 1);
        *pc = '\0';
      }
      snprintf(hostBuf, sizeof hostBuf, "%s", auth);
    }
  } else {
    snprintf(hostBuf, sizeof hostBuf, "%s", urlStr);
  }
  char *realm = NULL;
  if (authHeader != 0) {
    char *h = to_utf8(authHeader);
    char *r = strstr(h, "realm=");
    if (r != NULL) {
      r += 6;
      if (*r == '"') {
        r++;
        char *end = strchr(r, '"');
        realm = end != NULL ? dup_n(r, (size_t)(end - r)) : dup_c(r);
      } else {
        realm = dup_c(r);
      }
    } else {
      realm = dup_c("");
    }
  }
  int64_t uriObj = jc_url_toURI(urlObj);
  int64_t pa = auth_request_common(0, str_cstr(hostBuf), 0, port,
                                   str_cstr(scheme), realm != NULL ? str_cstr(realm) : str_cstr(""),
                                   str_cstr("basic"), uriObj, proxy ? 1 : 0);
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
      uint32_t c = *(uint16_t *)(a->data + (size_t)i * (size_t)a->elem_size);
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
  char *b64 = base64_encode((const unsigned char *)pair, strlen(pair));
  size_t hcap = strlen(b64) + 32;
  char *out = (char *)GC_MALLOC(hcap);
  snprintf(out, hcap, "Basic %s", b64);
  char key[640];
  auth_key_for_url(urlStr, proxy, key, sizeof key);
  int32_t slot = -1;
  for (int32_t i = 0; i < g_auth_cache_count; i++)
    if (strcmp(g_auth_cache[i].key, key) == 0) slot = i;
  if (slot < 0 && g_auth_cache_count < 32) slot = g_auth_cache_count++;
  if (slot >= 0) {
    g_auth_cache[slot].key = dup_c(key);
    g_auth_cache[slot].val = dup_c(out);
  }
  return str_cstr(out);
}

/* ----------------------------------------------------------- HttpCookie */

typedef struct jc_httpcookie {
  int64_t name;
  int64_t value;
  int64_t comment;
  int64_t commentURL;
  int64_t domain;
  int64_t path;
  int64_t portlist;
  int64_t maxAge;
  int64_t attrs; /* HashMap<String,String> */
  int32_t secure;
  int32_t httpOnly;
  int32_t version;
  int32_t hasMaxAge;
} jc_httpcookie;

static jc_httpcookie *cookie_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_httpcookie *c = *(jc_httpcookie **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

static jc_httpcookie *cookie_alloc(void) {
  jc_httpcookie *c = (jc_httpcookie *)GC_MALLOC(sizeof(jc_httpcookie));
  memset(c, 0, sizeof *c);
  c->maxAge = -1;
  c->version = 0;
  return c;
}

static int valid_cookie_name(const char *s) {
  if (s == NULL || *s == '\0') return 0;
  for (const char *p = s; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c <= 0x20 || c >= 0x7f || strchr("()<>@,;:\\\"/[]?={}", c) != NULL) return 0;
  }
  return 1;
}

static int64_t cookie_wrap(jc_httpcookie *c) {
  int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/HttpCookie"));
  *(jc_httpcookie **)((char *)(intptr_t)o + 8) = c;
  return o;
}

void jc_httpcookie_init(int64_t o, int64_t name, int64_t value) {
  if (o == 0 || name == 0 || value == 0) jc_throw_null();
  if (!valid_cookie_name(to_utf8(name))) {
    throw_named("java/lang/IllegalArgumentException", "Illegal cookie name");
    return;
  }
  jc_httpcookie *c = cookie_alloc();
  c->name = name;
  c->value = value;
  c->attrs = new_hash_map();
  *(jc_httpcookie **)((char *)(intptr_t)o + 8) = c;
}

static char *trim_cstr(char *s) {
  while (*s == ' ' || *s == '\t') s++;
  size_t n = strlen(s);
  while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' ||
                   s[n - 1] == '\n'))
    s[--n] = '\0';
  return s;
}

static int64_t cookie_parse_one(const char *header) {
  char *h = trim_cstr(dup_c(header));
  if (*h == '\0') {
    throw_named("java/lang/IllegalArgumentException", "Invalid cookie name-value pair");
    return 0;
  }
  char *semi = strchr(h, ';');
  if (semi != NULL) *semi = '\0';
  char *eq = strchr(h, '=');
  if (eq == NULL) {
    throw_named("java/lang/IllegalArgumentException", "Invalid cookie name-value pair");
    return 0;
  }
  *eq = '\0';
  char *name = trim_cstr(h);
  char *value = trim_cstr(eq + 1);
  if (!valid_cookie_name(name)) {
    throw_named("java/lang/IllegalArgumentException", "Illegal cookie name");
    return 0;
  }
  size_t vlen = strlen(value);
  if (vlen >= 2 && value[0] == '"' && value[vlen - 1] == '"') {
    value[vlen - 1] = '\0';
    value++;
  }
  jc_httpcookie *c = cookie_alloc();
  c->name = str_cstr(name);
  c->value = str_cstr(value);
  c->attrs = new_hash_map();
  if (semi != NULL) {
    char *p = semi + 1;
    while (*p) {
      char *next = strchr(p, ';');
      if (next != NULL) *next = '\0';
      char *part = trim_cstr(p);
      if (*part) {
        char *aeq = strchr(part, '=');
        char *key = part;
        char *val = "";
        if (aeq != NULL) {
          *aeq = '\0';
          key = trim_cstr(part);
          val = trim_cstr(aeq + 1);
        }
        int64_t kval = str_cstr(key);
        int64_t vval = str_cstr(val);
        if (ci_eq(key, "Domain")) {
          if (val[0] == '.') val++;
          c->domain = str_cstr(val);
        } else if (ci_eq(key, "Path")) {
          c->path = str_cstr(val);
        } else if (ci_eq(key, "Max-Age")) {
          char *endp = NULL;
          errno = 0;
          long long mv = strtoll(val, &endp, 10);
          if (endp == val || *endp != '\0' || errno == ERANGE) {
            throw_named("java/lang/IllegalArgumentException",
                        "Illegal cookie max-age attribute");
            return 0;
          }
          c->maxAge = mv;
          c->hasMaxAge = 1;
        } else if (ci_eq(key, "Secure")) {
          c->secure = 1;
        } else if (ci_eq(key, "HttpOnly")) {
          c->httpOnly = 1;
        } else if (ci_eq(key, "Version")) {
          c->version = atoi(val);
        } else if (ci_eq(key, "Comment")) {
          c->comment = vval;
        } else if (ci_eq(key, "CommentURL")) {
          c->commentURL = vval;
        } else if (ci_eq(key, "Port")) {
          c->portlist = vval;
        } else if (!ci_eq(key, "Discard") && !ci_eq(key, "Expires")) {
          jc_map_put(c->attrs, kval, vval);
        }
      }
      if (next == NULL) break;
      p = next + 1;
    }
  }
  return cookie_wrap(c);
}

static int cookie_header_version1(const char *h) {
  for (const char *p = h; *p; p++) {
    if (tolower((unsigned char)*p) != 'v') continue;
    static const char *ver = "version";
    int ok = 1;
    for (int k = 0; k < 7; k++) {
      if (p[k] == '\0' || tolower((unsigned char)p[k]) != ver[k]) {
        ok = 0;
        break;
      }
    }
    if (!ok) continue;
    const char *q = p + 7;
    while (*q == ' ' || *q == '\t') q++;
    if (*q != '=') continue;
    q++;
    while (*q == ' ' || *q == '\t') q++;
    int digits = 0;
    long v = 0;
    while (*q >= '0' && *q <= '9') {
      v = v * 10 + (*q - '0');
      digits++;
      q++;
    }
    if (digits > 0 && v > 0) return 1;
  }
  return 0;
}

int64_t jc_httpcookie_parse(int64_t header) {
  if (header == 0) jc_throw_null();
  char *h = to_utf8(header);
  if (ci_starts(h, "set-cookie2:")) h += 13;
  else if (ci_starts(h, "set-cookie:")) h += 11;
  if (*h == '\0') {
    throw_named("java/lang/IllegalArgumentException", "Empty cookie header string");
    return 0;
  }
  int version = cookie_header_version1(h) ? 1 : 0;
  int64_t list = new_array_list();
  if (version == 0) {
    int64_t c = cookie_parse_one(h);
    cookie_of(c)->version = 0;
    jc_list_add(list, c);
  } else {
    char *start = h;
    int depth = 0;
    for (char *p = h;; p++) {
      if (*p == '"') depth = !depth;
      if (*p == '\0' || (*p == ',' && !depth)) {
        char saved = *p;
        *p = '\0';
        int64_t c = cookie_parse_one(start);
        cookie_of(c)->version = 1;
        jc_list_add(list, c);
        if (saved == '\0') break;
        start = p + 1;
      }
    }
  }
  return list;
}

int64_t jc_httpcookie_getName(int64_t o) { return cookie_of(o)->name; }
int64_t jc_httpcookie_getValue(int64_t o) { return cookie_of(o)->value; }
int64_t jc_httpcookie_getComment(int64_t o) { return cookie_of(o)->comment; }
void jc_httpcookie_setComment(int64_t o, int64_t v) { cookie_of(o)->comment = v; }
int64_t jc_httpcookie_getCommentURL(int64_t o) { return cookie_of(o)->commentURL; }
void jc_httpcookie_setCommentURL(int64_t o, int64_t v) { cookie_of(o)->commentURL = v; }
int64_t jc_httpcookie_getDomain(int64_t o) { return cookie_of(o)->domain; }
void jc_httpcookie_setDomain(int64_t o, int64_t v) {
  jc_httpcookie *c = cookie_of(o);
  if (v == 0) {
    c->domain = 0;
    return;
  }
  char *d = to_utf8(v);
  if (d[0] == '.') d++;
  c->domain = str_cstr(d);
}
int64_t jc_httpcookie_getMaxAge(int64_t o) { return cookie_of(o)->maxAge; }
void jc_httpcookie_setMaxAge(int64_t o, int64_t v) {
  jc_httpcookie *c = cookie_of(o);
  c->maxAge = v;
  c->hasMaxAge = 1;
}
int64_t jc_httpcookie_getPath(int64_t o) { return cookie_of(o)->path; }
void jc_httpcookie_setPath(int64_t o, int64_t v) { cookie_of(o)->path = v; }
int64_t jc_httpcookie_getPortlist(int64_t o) { return cookie_of(o)->portlist; }
void jc_httpcookie_setPortlist(int64_t o, int64_t v) { cookie_of(o)->portlist = v; }
int32_t jc_httpcookie_getSecure(int64_t o) { return cookie_of(o)->secure; }
void jc_httpcookie_setSecure(int64_t o, int32_t v) { cookie_of(o)->secure = v != 0; }
int32_t jc_httpcookie_getVersion(int64_t o) { return cookie_of(o)->version; }
void jc_httpcookie_setVersion(int64_t o, int32_t v) { cookie_of(o)->version = v; }
int32_t jc_httpcookie_isHttpOnly(int64_t o) { return cookie_of(o)->httpOnly; }
void jc_httpcookie_setHttpOnly(int64_t o, int32_t v) { cookie_of(o)->httpOnly = v != 0; }
int32_t jc_httpcookie_hasExpired(int64_t o) {
  jc_httpcookie *c = cookie_of(o);
  return c->hasMaxAge && c->maxAge == 0;
}
int64_t jc_httpcookie_getAttribute(int64_t o, int64_t name) {
  if (name == 0) jc_throw_null();
  jc_httpcookie *c = cookie_of(o);
  if (ci_eq(to_utf8(name), "Secure")) return c->secure ? str_cstr("") : (int64_t)0;
  if (ci_eq(to_utf8(name), "HttpOnly")) return c->httpOnly ? str_cstr("") : (int64_t)0;
  if (ci_eq(to_utf8(name), "Domain")) return c->domain;
  if (ci_eq(to_utf8(name), "Path")) return c->path;
  if (ci_eq(to_utf8(name), "Port")) return c->portlist;
  if (ci_eq(to_utf8(name), "Comment")) return c->comment;
  if (ci_eq(to_utf8(name), "Version")) {
    char buf[32];
    snprintf(buf, sizeof buf, "%d", c->version);
    return str_cstr(buf);
  }
  int64_t key = str_cstr(to_utf8(name));
  jc_map *m = (jc_map *)(intptr_t)c->attrs;
  for (int32_t i = 0; i < m->size; i++) {
    if (m->keys[i] != 0 && ci_eq(to_utf8(m->keys[i]), to_utf8(name))) return m->vals[i];
  }
  return jc_map_get(c->attrs, key);
}
void jc_httpcookie_setAttribute(int64_t o, int64_t name, int64_t value) {
  if (name == 0 || value == 0) jc_throw_null();
  jc_httpcookie *c = cookie_of(o);
  const char *n = to_utf8(name);
  if (ci_eq(n, "Secure")) {
    c->secure = 1;
    return;
  }
  if (ci_eq(n, "HttpOnly")) {
    c->httpOnly = 1;
    return;
  }
  if (ci_eq(n, "Domain")) {
    jc_httpcookie_setDomain(o, value);
    return;
  }
  if (ci_eq(n, "Path")) {
    c->path = value;
    return;
  }
  if (ci_eq(n, "Port")) {
    c->portlist = value;
    return;
  }
  if (ci_eq(n, "Comment")) {
    c->comment = value;
    return;
  }
  if (ci_eq(n, "Version")) {
    c->version = atoi(to_utf8(value));
    return;
  }
  jc_map_put(c->attrs, name, value);
}
int64_t jc_httpcookie_toString(int64_t o) {
  jc_httpcookie *c = cookie_of(o);
  char *n = c->name != 0 ? to_utf8(c->name) : dup_c("");
  char *v = c->value != 0 ? to_utf8(c->value) : dup_c("");
  size_t cap = strlen(n) + strlen(v) + 64;
  char *out = (char *)GC_MALLOC(cap);
  snprintf(out, cap, "%s=%s", n, v);
  return str_cstr(out);
}
int32_t jc_httpcookie_equals(int64_t aObj, int64_t bObj) {
  if (aObj == bObj) return 1;
  if (aObj == 0 || bObj == 0) return 0;
  jc_class *k = jc_class_of(bObj);
  if (k == NULL || strcmp(k->name, "java/net/HttpCookie") != 0) return 0;
  jc_httpcookie *a = cookie_of(aObj);
  jc_httpcookie *b = cookie_of(bObj);
  if (!jc_str_equals(a->name, b->name) || !jc_str_equals(a->value, b->value)) return 0;
  const char *ad = a->domain != 0 ? to_utf8(a->domain) : "";
  const char *bd = b->domain != 0 ? to_utf8(b->domain) : "";
  if (!ci_eq(ad, bd)) return 0;
  const char *ap = a->path != 0 ? to_utf8(a->path) : "";
  const char *bp = b->path != 0 ? to_utf8(b->path) : "";
  if (strcmp(ap, bp) != 0) return 0;
  if (a->secure != b->secure || a->version != b->version) return 0;
  return 1;
}
int32_t jc_httpcookie_hashCode(int64_t o) {
  jc_httpcookie *c = cookie_of(o);
  int32_t h = jc_str_hashCode(c->name) * 31 + jc_str_hashCode(c->value);
  if (c->domain != 0) h = h * 31 + jc_str_hashCode(c->domain);
  if (c->path != 0) h = h * 31 + jc_str_hashCode(c->path);
  return h;
}

/* CookieStoreImpl: a CookieStore backed by an ArrayList at +8. */
static int64_t store_cookies(int64_t store) {
  if (store == 0) jc_throw_null();
  jc_list *l = *(jc_list **)((char *)(intptr_t)store + 8);
  if (l == NULL) {
    int64_t list = new_array_list();
    *(int64_t *)((char *)(intptr_t)store + 8) = list;
    return list;
  }
  return (int64_t)(intptr_t)l;
}

static int cookie_matches_uri(jc_httpcookie *c, int64_t uriObj, const char *reqHost,
                              const char *reqPath, int secureReq) {
  if (c->secure && !secureReq) return 0;
  if (c->domain != 0) {
    const char *d = to_utf8(c->domain);
    if (!(ci_eq(reqHost, d) || (strlen(reqHost) > strlen(d) &&
                                ci_eq(reqHost + strlen(reqHost) - strlen(d), d) &&
                                reqHost[strlen(reqHost) - strlen(d) - 1] == '.')))
      return 0;
  }
  if (c->path != 0) {
    const char *p = to_utf8(c->path);
    size_t pl = strlen(p);
    if (pl > 0 && strncmp(reqPath, p, pl) != 0) return 0;
  }
  (void)uriObj;
  return 1;
}

/* CookieStore methods. */
static int64_t cookiestore_add(int64_t store, int64_t uriObj, int64_t cookieObj) {
  (void)uriObj;
  int64_t list = store_cookies(store);
  jc_httpcookie *c = cookie_of(cookieObj);
  int64_t existing = 0;
  for (int32_t i = 0; i < jc_list_size(list); i++) {
    int64_t item = jc_list_get(list, i);
    jc_httpcookie *ic = cookie_of(item);
    const char *nd = c->domain != 0 ? to_utf8(c->domain) : "";
    const char *id = ic->domain != 0 ? to_utf8(ic->domain) : "";
    const char *np = c->path != 0 ? to_utf8(c->path) : "";
    const char *ip = ic->path != 0 ? to_utf8(ic->path) : "";
    if (jc_str_equals(c->name, ic->name) && ci_eq(nd, id) && strcmp(np, ip) == 0) {
      existing = item;
      break;
    }
  }
  if (c->hasMaxAge && c->maxAge == 0) {
    if (existing != 0) {
      /* replace and let manager filtering hide expired ones. */
      return 0;
    }
    return 0;
  }
  if (existing != 0) {
    /* overwrite in place */
    jc_list *l = (jc_list *)(intptr_t)list;
    for (int32_t i = 0; i < l->size; i++)
      if (l->elems[i] == existing) {
        l->elems[i] = cookieObj;
        break;
      }
  } else {
    jc_list_add(list, cookieObj);
  }
  return 0;
}

/* Forward declaration for hook dispatch helper. */
static int64_t cookiestore_call_custom(int64_t store, const char *name, const char *desc,
                                       int64_t a, int64_t b, int64_t c);

static int32_t is_builtin_store(int64_t obj) {
  jc_class *k = jc_class_of(obj);
  return k != NULL && strcmp(k->name, "jc/CookieStoreImpl") == 0;
}

void jc_cookiestore_init(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t list = new_array_list();
  *(int64_t *)((char *)(intptr_t)o + 8) = list;
}

int32_t jc_cookiestore_add(int64_t store, int64_t uri, int64_t cookie) {
  if (store == 0) jc_throw_null();
  if (is_builtin_store(store)) {
    cookiestore_add(store, uri, cookie);
    return 1;
  }
  void *fn = iface_fn(store, "java/net/CookieStore", "add",
                      "(Ljava/net/URI;Ljava/net/HttpCookie;)V");
  if (fn != NULL) {
    ((void (*)(int64_t, int64_t, int64_t))fn)(store, uri, cookie);
    return 1;
  }
  return 0;
}

int64_t jc_cookiestore_get(int64_t store, int64_t uri) {
  if (store == 0) jc_throw_null();
  if (!is_builtin_store(store)) {
    void *fn = iface_fn(store, "java/net/CookieStore", "get",
                        "(Ljava/net/URI;)Ljava/util/List;");
    if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(store, uri);
    return new_array_list();
  }
  int64_t list = store_cookies(store);
  int64_t out = new_array_list();
  char *urlStr = to_utf8(jc_uri_toString(uri));
  int secureReq = ci_starts(urlStr, "https://");
  char host[512] = "";
  char path[2048] = "/";
  const char *p = strstr(urlStr, "://");
  if (p != NULL) {
    p += 3;
    const char *slash = strchr(p, '/');
    size_t hn = slash != NULL ? (size_t)(slash - p) : strlen(p);
    char *auth = dup_n(p, hn);
    char *at = strrchr(auth, '@');
    if (at != NULL) auth = at + 1;
    if (auth[0] == '[') {
      char *cl = strchr(auth, ']');
      if (cl != NULL) snprintf(host, sizeof host, "%.*s", (int)(cl - auth - 1), auth + 1);
    } else {
      char *pc = strchr(auth, ':');
      if (pc != NULL) *pc = '\0';
      snprintf(host, sizeof host, "%s", auth);
    }
    if (slash != NULL) {
      const char *q = strchr(slash, '?');
      size_t pn = q != NULL ? (size_t)(q - slash) : strlen(slash);
      if (pn >= sizeof path) pn = sizeof path - 1;
      memcpy(path, slash, pn);
      path[pn] = '\0';
    }
  }
  for (int32_t i = 0; i < jc_list_size(list); i++) {
    int64_t item = jc_list_get(list, i);
    jc_httpcookie *c = cookie_of(item);
    if (cookie_matches_uri(c, uri, host, path, secureReq)) jc_list_add(out, item);
  }
  return out;
}

int64_t jc_cookiestore_getCookies(int64_t store) {
  if (store == 0) jc_throw_null();
  if (!is_builtin_store(store)) {
    void *fn = iface_fn(store, "java/net/CookieStore", "getCookies", "()Ljava/util/List;");
    if (fn != NULL) return ((int64_t (*)(int64_t))fn)(store);
    return new_array_list();
  }
  int64_t list = store_cookies(store);
  int64_t out = new_array_list();
  for (int32_t i = 0; i < jc_list_size(list); i++) {
    int64_t item = jc_list_get(list, i);
    jc_httpcookie *c = cookie_of(item);
    if (!(c->hasMaxAge && c->maxAge == 0)) jc_list_add(out, item);
  }
  return out;
}

int32_t jc_cookiestore_remove(int64_t store, int64_t uri, int64_t cookie) {
  if (store == 0) jc_throw_null();
  if (!is_builtin_store(store)) {
    void *fn = iface_fn(store, "java/net/CookieStore", "remove",
                        "(Ljava/net/URI;Ljava/net/HttpCookie;)Z");
    if (fn != NULL) return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(store, uri, cookie);
    return 0;
  }
  int64_t list = store_cookies(store);
  int32_t removed = 0;
  jc_list *l = (jc_list *)(intptr_t)list;
  for (int32_t i = 0; i < l->size;) {
    int64_t item = l->elems[i];
    if (cookie == 0 || jc_httpcookie_equals(item, cookie)) {
      for (int32_t j = i; j + 1 < l->size; j++) l->elems[j] = l->elems[j + 1];
      l->size--;
      removed = 1;
    } else {
      i++;
    }
  }
  (void)uri;
  return removed;
}

void jc_cookiestore_removeAll(int64_t store) {
  if (store == 0) jc_throw_null();
  if (!is_builtin_store(store)) {
    void *fn = iface_fn(store, "java/net/CookieStore", "removeAll", "()V");
    if (fn != NULL) {
      ((void (*)(int64_t))fn)(store);
      return;
    }
    return;
  }
  int64_t list = store_cookies(store);
  jc_list *l = (jc_list *)(intptr_t)list;
  l->size = 0;
}

/* CookiePolicyImpl and CookiePolicy dispatch. */
int64_t jc_cookie_policy(int32_t id) {
  static int64_t cache[3];
  if (id < 0 || id > 2) id = 2;
  if (cache[id] != 0) return cache[id];
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/CookiePolicyImpl"));
  *(int32_t *)((char *)o + 8) = id;
  cache[id] = (int64_t)(intptr_t)o;
  return cache[id];
}

static int policy_accept(int32_t policy, int64_t uriObj, int64_t cookieObj) {
  if (policy == 0) return 1;
  if (policy == 1) return 0;
  jc_httpcookie *c = cookie_of(cookieObj);
  if (c->domain == 0) return 1;
  char *urlStr = to_utf8(jc_uri_toString(uriObj));
  const char *p = strstr(urlStr, "://");
  if (p == NULL) return 0;
  p += 3;
  const char *slash = strchr(p, '/');
  size_t hn = slash != NULL ? (size_t)(slash - p) : strlen(p);
  char *auth = dup_n(p, hn);
  char *at = strrchr(auth, '@');
  if (at != NULL) auth = at + 1;
  if (auth[0] == '[') {
    char *cl = strchr(auth, ']');
    if (cl != NULL) auth = dup_n(auth + 1, (size_t)(cl - auth - 1));
  } else {
    char *pc = strchr(auth, ':');
    if (pc != NULL) *pc = '\0';
  }
  char *dom = to_utf8(c->domain);
  return ci_eq(auth, dom) ||
         (strlen(auth) > strlen(dom) &&
          ci_eq(auth + strlen(auth) - strlen(dom), dom) &&
          auth[strlen(auth) - strlen(dom) - 1] == '.');
}

int32_t jc_cookie_policy_accept(int64_t policyObj, int64_t uri, int64_t cookie) {
  if (uri == 0 || cookie == 0) jc_throw_null();
  if (policyObj == 0) return 0;
  jc_class *k = jc_class_of(policyObj);
  if (k != NULL && strcmp(k->name, "jc/CookiePolicyImpl") == 0) {
    int32_t id = *(int32_t *)((char *)(intptr_t)policyObj + 8);
    return policy_accept(id, uri, cookie);
  }
  void *fn = iface_fn(policyObj, "java/net/CookiePolicy", "shouldAccept",
                      "(Ljava/net/URI;Ljava/net/HttpCookie;)Z");
  if (fn != NULL) return ((int32_t (*)(int64_t, int64_t, int64_t))fn)(policyObj, uri, cookie);
  return 0;
}

/* CookieHandler / CookieManager. */
typedef struct jc_cookie_mgr {
  int64_t store;
  int64_t policy;
} jc_cookie_mgr;

static jc_cookie_mgr *cm_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_cookie_mgr *m = *(jc_cookie_mgr **)((char *)(intptr_t)o + 8);
  if (m == NULL) {
    m = (jc_cookie_mgr *)GC_MALLOC(sizeof(jc_cookie_mgr));
    int64_t store = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/CookieStoreImpl"));
    jc_cookiestore_init(store);
    m->store = store;
    m->policy = jc_cookie_policy(2);
    *(jc_cookie_mgr **)((char *)(intptr_t)o + 8) = m;
  }
  return m;
}

void jc_cookiemanager_init(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_cookie_mgr *m = (jc_cookie_mgr *)GC_MALLOC(sizeof(jc_cookie_mgr));
  int64_t store = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/CookieStoreImpl"));
  jc_cookiestore_init(store);
  m->store = store;
  m->policy = jc_cookie_policy(2);
  *(jc_cookie_mgr **)((char *)(intptr_t)o + 8) = m;
}

void jc_cookiemanager_init2(int64_t o, int64_t store, int64_t policy) {
  if (o == 0) jc_throw_null();
  jc_cookie_mgr *m = (jc_cookie_mgr *)GC_MALLOC(sizeof(jc_cookie_mgr));
  if (store == 0) {
    store = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("jc/CookieStoreImpl"));
    jc_cookiestore_init(store);
  }
  m->store = store;
  m->policy = policy != 0 ? policy : jc_cookie_policy(2);
  *(jc_cookie_mgr **)((char *)(intptr_t)o + 8) = m;
}

int64_t jc_cookiemanager_getCookieStore(int64_t o) { return cm_of(o)->store; }
int64_t jc_cookiemanager_getCookiePolicy(int64_t o) { return cm_of(o)->policy; }
void jc_cookiemanager_setCookieStore(int64_t o, int64_t store) {
  if (store == 0) jc_throw_null();
  cm_of(o)->store = store;
}
void jc_cookiemanager_setCookiePolicy(int64_t o, int64_t policy) {
  cm_of(o)->policy = policy;
}

int64_t jc_cookiehandler_get(int64_t handler, int64_t uri, int64_t requestHeaders) {
  if (handler == 0 || uri == 0) jc_throw_null();
  jc_class *k = jc_class_of(handler);
  if (k == NULL || strcmp(k->name, "java/net/CookieManager") != 0) {
    void *fn = iface_fn(handler, "jc/CookieHandlerHook", "get",
                        "(Ljava/net/URI;Ljava/util/Map;)Ljava/util/Map;");
    if (fn != NULL)
      return ((int64_t (*)(int64_t, int64_t, int64_t))fn)(handler, uri, requestHeaders);
    return requestHeaders != 0 ? requestHeaders : new_hash_map();
  }
  jc_cookie_mgr *m = cm_of(handler);
  int64_t result = new_hash_map();
  if (requestHeaders != 0) {
    jc_map *src = (jc_map *)(intptr_t)requestHeaders;
    for (int32_t i = 0; i < src->size; i++) jc_map_put(result, src->keys[i], src->vals[i]);
  }
  int64_t cookies = jc_cookiestore_get(m->store, uri);
  int32_t cn = jc_list_size(cookies);
  if (cn > 0) {
    char *joined = NULL;
    size_t cap = 32, len = 0;
    joined = (char *)GC_MALLOC(cap);
    joined[0] = '\0';
    for (int32_t i = 0; i < cn; i++) {
      int64_t ck = jc_list_get(cookies, i);
      jc_httpcookie *c = cookie_of(ck);
      if (c->hasMaxAge && c->maxAge == 0) continue;
      const char *nm = to_utf8(c->name);
      const char *vl = to_utf8(c->value);
      size_t need = strlen(nm) + strlen(vl) + 4;
      if (len + need > cap) {
        while (len + need > cap) cap *= 2;
        char *grown = (char *)GC_MALLOC(cap);
        memcpy(grown, joined, len + 1);
        joined = grown;
      }
      if (len > 0) {
        memcpy(joined + len, "; ", 2);
        len += 2;
      }
      len += (size_t)snprintf(joined + len, cap - len, "%s=%s", nm, vl);
    }
    if (len > 0) {
      int64_t list = new_array_list();
      jc_list_add(list, str_cstr(joined));
      jc_map_put(result, str_cstr("Cookie"), list);
    }
  }
  return result;
}

void jc_cookiehandler_put(int64_t handler, int64_t uri, int64_t responseHeaders) {
  if (handler == 0 || uri == 0) jc_throw_null();
  jc_class *k = jc_class_of(handler);
  if (k == NULL || strcmp(k->name, "java/net/CookieManager") != 0) {
    void *fn = iface_fn(handler, "jc/CookieHandlerHook", "put",
                        "(Ljava/net/URI;Ljava/util/Map;)V");
    if (fn != NULL) ((void (*)(int64_t, int64_t, int64_t))fn)(handler, uri, responseHeaders);
    return;
  }
  if (responseHeaders == 0) return;
  jc_cookie_mgr *m = cm_of(handler);
  jc_map *headers = (jc_map *)(intptr_t)responseHeaders;
  char *urlStr = to_utf8(jc_uri_toString(uri));
  int secureReq = ci_starts(urlStr, "https://");
  char host[512] = "";
  char defaultPath[2048] = "/";
  const char *p = strstr(urlStr, "://");
  if (p != NULL) {
    p += 3;
    const char *slash = strchr(p, '/');
    size_t hn = slash != NULL ? (size_t)(slash - p) : strlen(p);
    char *auth = dup_n(p, hn);
    char *at = strrchr(auth, '@');
    if (at != NULL) auth = at + 1;
    if (auth[0] == '[') {
      char *cl = strchr(auth, ']');
      if (cl != NULL) snprintf(host, sizeof host, "%.*s", (int)(cl - auth - 1), auth + 1);
    } else {
      char *pc = strchr(auth, ':');
      if (pc != NULL) *pc = '\0';
      snprintf(host, sizeof host, "%s", auth);
    }
    if (slash != NULL) {
      const char *q = strchr(slash, '?');
      size_t pn = q != NULL ? (size_t)(q - slash) : strlen(slash);
      if (pn > 1) {
        char *last = strrchr(defaultPath, '/');
        (void)last;
        const char *ls = NULL;
        for (size_t i = pn; i > 0; i--)
          if (slash[i - 1] == '/') {
            ls = slash + i - 1;
            break;
          }
        size_t dirLen = ls != NULL ? (size_t)(ls - slash + 1) : 1;
        if (dirLen >= sizeof defaultPath) dirLen = sizeof defaultPath - 1;
        memcpy(defaultPath, slash, dirLen);
        defaultPath[dirLen] = '\0';
      }
    }
  }
  for (int32_t i = 0; i < headers->size; i++) {
    int64_t key = headers->keys[i];
    if (key == 0 || !ci_eq(to_utf8(key), "Set-Cookie")) continue;
    int64_t vals = headers->vals[i];
    if (vals == 0) continue;
    jc_list *vl = (jc_list *)(intptr_t)vals;
    for (int32_t j = 0; j < vl->size; j++) {
      int64_t list = jc_httpcookie_parse(vl->elems[j]);
      if (list == 0) continue;
      for (int32_t c = 0; c < jc_list_size(list); c++) {
        int64_t ck = jc_list_get(list, c);
        jc_httpcookie *hc = cookie_of(ck);
        if (hc->domain == 0) hc->domain = str_cstr(host);
        if (hc->path == 0) hc->path = str_cstr(defaultPath);
        if (!jc_cookie_policy_accept(m->policy, uri, ck)) continue;
        if (hc->secure && !secureReq) continue;
        if (hc->hasMaxAge && hc->maxAge == 0) {
          int64_t current = jc_cookiestore_get(m->store, uri);
          for (int32_t k = 0; k < jc_list_size(current); k++) {
            int64_t old = jc_list_get(current, k);
            jc_httpcookie *oc = cookie_of(old);
            if (jc_str_equals(oc->name, hc->name) &&
                ci_eq(oc->domain != 0 ? to_utf8(oc->domain) : "",
                      hc->domain != 0 ? to_utf8(hc->domain) : "")) {
              jc_cookiestore_remove(m->store, uri, old);
            }
          }
        } else {
          jc_cookiestore_add(m->store, uri, ck);
        }
      }
    }
  }
}

static int64_t g_cookie_handler = 0;
int64_t jc_cookiehandler_getDefault(void) { return g_cookie_handler; }
void jc_cookiehandler_setDefault(int64_t h) { g_cookie_handler = h; }

/* Integration helpers called by the HTTP client. */
int64_t jc_cookiehandler_get_for(int64_t urlObj, int64_t requestHeaders) {
  if (g_cookie_handler == 0) return 0;
  int64_t uri = jc_url_toURI(urlObj);
  return jc_cookiehandler_get(g_cookie_handler, uri, requestHeaders);
}

void jc_cookiehandler_put_for(int64_t urlObj, int64_t responseHeaders) {
  if (g_cookie_handler == 0) return;
  int64_t uri = jc_url_toURI(urlObj);
  jc_cookiehandler_put(g_cookie_handler, uri, responseHeaders);
}

/* -------------------------------------------------------- ProxySelector */

typedef struct jc_psel {
  int32_t kind; /* 0 property default, 1 fixed address, 2 custom marker */
  int64_t address;
} jc_psel;

static int64_t g_proxy_selector = 0;

static jc_psel *psel_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_psel *p = *(jc_psel **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static int64_t psel_new(int32_t kind, int64_t address) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/ProxySelectorImpl"));
  jc_psel *p = (jc_psel *)GC_MALLOC(sizeof(jc_psel));
  p->kind = kind;
  p->address = address;
  *(jc_psel **)((char *)o + 8) = p;
  return (int64_t)(intptr_t)o;
}

int64_t jc_proxyselector_getDefault(void) {
  if (g_proxy_selector == 0) g_proxy_selector = psel_new(0, 0);
  return g_proxy_selector;
}

void jc_proxyselector_setDefault(int64_t ps) {
  if (ps == 0) {
    g_proxy_selector = psel_new(0, 0);
  } else {
    g_proxy_selector = ps;
  }
}

int64_t jc_proxyselector_of(int64_t addr) {
  if (addr == 0) jc_throw_null();
  return psel_new(1, addr);
}

static int64_t proxy_make_http(int64_t hostObj, int32_t port, int64_t address) {
  int64_t proxy = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/Proxy"));
  jc_proxy_init(proxy, jc_proxy_type(1), address);
  (void)hostObj;
  (void)port;
  return proxy;
}

static int64_t inet_socket_address(int64_t hostObj, int32_t port) {
  int64_t a = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/InetSocketAddress"));
  jc_isaddr_init_host(a, hostObj, port);
  return a;
}

static char *sysprop_str_local(const char *name) {
  int64_t v = jc_system_getProperty(str_cstr(name));
  return v != 0 ? to_utf8(v) : NULL;
}

static int proxy_nonproxy_match(const char *patterns, const char *host) {
  if (patterns == NULL || host == NULL) return 0;
  const char *p = patterns;
  while (*p) {
    const char *bar = strchr(p, '|');
    size_t n = bar != NULL ? (size_t)(bar - p) : strlen(p);
    char *pat = dup_n(p, n);
    /* simple wildcard glob */
    int match = 1;
    const char *pi = pat, *hi = host;
    while (*pi) {
      if (*pi == '*') {
        pi++;
        if (!*pi) return 1;
        while (*hi) {
          if (ci_starts(hi, pi)) return 1;
          hi++;
        }
        return 0;
      }
      if (!*hi || tolower((unsigned char)*pi) != tolower((unsigned char)*hi)) {
        match = 0;
        break;
      }
      pi++;
      hi++;
    }
    if (match && *hi == '\0' && *pi == '\0') return 1;
    if (bar == NULL) break;
    p = bar + 1;
  }
  return 0;
}

static int64_t proxy_list_for_uri(int64_t uriObj) {
  int64_t list = new_array_list();
  char *scheme = to_utf8(jc_uri_getScheme(uriObj));
  char *host = jc_uri_getHost(uriObj) != 0 ? to_utf8(jc_uri_getHost(uriObj)) : dup_c("");
  int32_t port = jc_uri_getPort(uriObj);
  int secure = scheme != NULL && ci_eq(scheme, "https");
  if (secure && port < 0) port = 443;
  if (!secure && port < 0) port = 80;
  if (host[0] == '[') {
    size_t l = strlen(host);
    if (l > 2 && host[l - 1] == ']') {
      memmove(host, host + 1, l - 2);
      host[l - 2] = '\0';
    }
  }
  char *non = sysprop_str_local(secure ? "https.nonProxyHosts" : "http.nonProxyHosts");
  if (non != NULL && proxy_nonproxy_match(non, host)) return list;
  char *ph = sysprop_str_local(secure ? "https.proxyHost" : "http.proxyHost");
  int32_t pp = secure ? 443 : 80;
  if (ph == NULL || ph[0] == '\0') {
    const char *env = getenv(secure ? "https_proxy" : "http_proxy");
    if (env == NULL) env = getenv(secure ? "HTTPS_PROXY" : "HTTP_PROXY");
    if (env == NULL || *env == '\0') return list;
    const char *p = env;
    const char *sc = strstr(p, "://");
    if (sc != NULL) p = sc + 3;
    const char *slash = strchr(p, '/');
    char *auth = slash != NULL ? dup_n(p, (size_t)(slash - p)) : dup_c(p);
    char *pc = strrchr(auth, ':');
    if (pc != NULL) {
      pp = atoi(pc + 1);
      *pc = '\0';
    }
    ph = auth;
  } else {
    char *ps = sysprop_str_local(secure ? "https.proxyPort" : "http.proxyPort");
    if (ps != NULL && ps[0] != '\0') pp = atoi(ps);
  }
  char *sc = strstr(ph, "://");
  if (sc != NULL) ph = sc + 3;
  char *slash = strchr(ph, '/');
  if (slash != NULL) *slash = '\0';
  if (ph[0] == '\0') return list;
  int64_t addr = inet_socket_address(str_cstr(ph), pp);
  jc_list_add(list, proxy_make_http(str_cstr(ph), pp, addr));
  (void)port;
  return list;
}

int64_t jc_proxyselector_select(int64_t self, int64_t uriObj) {
  if (self == 0 || uriObj == 0) jc_throw_null();
  jc_class *k = jc_class_of(self);
  if (k != NULL && strcmp(k->name, "jc/NoProxySelector") == 0) {
    int64_t list = new_array_list();
    jc_list_add(list, jc_proxy_no_proxy());
    return list;
  }
  if (k != NULL && strcmp(k->name, "jc/ProxySelectorImpl") == 0) {
    jc_psel *p = psel_of(self);
    if (p->kind == 0) return proxy_list_for_uri(uriObj);
    if (p->kind == 1) {
      int64_t list = new_array_list();
      jc_list_add(list, proxy_make_http(0, 0, p->address));
      return list;
    }
  }
  void *fn = iface_fn(self, "jc/ProxySelectorHook", "select",
                      "(Ljava/net/URI;)Ljava/util/List;");
  if (fn != NULL) return ((int64_t (*)(int64_t, int64_t))fn)(self, uriObj);
  return new_array_list();
}

void jc_proxyselector_connectFailed(int64_t self, int64_t uriObj, int64_t sa, int64_t ioe) {
  if (self == 0) jc_throw_null();
  jc_class *k = jc_class_of(self);
  if (k != NULL && strcmp(k->name, "jc/ProxySelectorImpl") == 0) return;
  void *fn = iface_fn(self, "jc/ProxySelectorHook", "connectFailed",
                      "(Ljava/net/URI;Ljava/net/SocketAddress;Ljava/io/IOException;)V");
  if (fn != NULL) ((void (*)(int64_t, int64_t, int64_t, int64_t))fn)(self, uriObj, sa, ioe);
}

int32_t jc_proxyselector_custom_active(void) {
  if (g_proxy_selector == 0) return 0;
  jc_class *k = jc_class_of(g_proxy_selector);
  if (k != NULL && strcmp(k->name, "jc/ProxySelectorImpl") == 0) {
    return psel_of(g_proxy_selector)->kind != 0;
  }
  return 1;
}

int64_t jc_proxyselector_select_for(int64_t urlObj) {
  if (!jc_proxyselector_custom_active()) return 0;
  int64_t uri = jc_url_toURI(urlObj);
  return jc_proxyselector_select(g_proxy_selector, uri);
}

void jc_proxyselector_connect_failed_for(int64_t urlObj, int64_t hostObj, int32_t port) {
  if (!jc_proxyselector_custom_active()) return;
  int64_t uri = jc_url_toURI(urlObj);
  int64_t sa = inet_socket_address(hostObj, port);
  jc_class *ek = jc_class_for_name("java/net/ConnectException");
  if (ek == NULL) ek = jc_class_for_name("java/io/IOException");
  jc_object *exc = (jc_object *)jc_alloc(ek);
  jc_throwable_init((int64_t)(intptr_t)exc, str_cstr("Connection refused"));
  jc_proxyselector_connectFailed(g_proxy_selector, uri, sa, (int64_t)(intptr_t)exc);
}

/* ---------------------------------------------------- NetworkInterface */

typedef struct jc_ifaddr_entry {
  uint8_t addr[16];
  int32_t addrlen;
  uint8_t broadcast[16];
  int32_t bcastlen;
  int32_t prefix;
  int32_t scope;
  char scopeName[64];
} jc_ifaddr_entry;

typedef struct jc_netif {
  char name[128];
  int32_t index;
  int32_t mtu;
  int32_t flags;
  uint8_t hw[32];
  int32_t hwlen;
  jc_ifaddr_entry addrs[64];
  int32_t addrCount;
} jc_netif;

typedef struct jc_ifaddr_obj {
  int64_t inet;
  int64_t broadcast;
  int32_t prefix;
} jc_ifaddr_obj;

static jc_netif *netif_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_netif *n = *(jc_netif **)((char *)(intptr_t)o + 8);
  if (n == NULL) jc_throw_null();
  return n;
}

static jc_ifaddr_obj *ifaddr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_ifaddr_obj *a = *(jc_ifaddr_obj **)((char *)(intptr_t)o + 8);
  if (a == NULL) jc_throw_null();
  return a;
}

static int32_t prefix_bits(const uint8_t *mask, int32_t len) {
  int32_t bits = 0;
  for (int32_t i = 0; i < len; i++) {
    uint8_t b = mask[i];
    while (b & 0x80) {
      bits++;
      b <<= 1;
    }
  }
  return bits;
}

#ifndef _WIN32
static void netif_collect(jc_netif **out, int32_t *outCount) {
  struct ifaddrs *ifs = NULL;
  *out = NULL;
  *outCount = 0;
  if (getifaddrs(&ifs) != 0) return;
  int32_t cap = 8;
  jc_netif *arr = (jc_netif *)GC_MALLOC(sizeof(jc_netif) * (size_t)cap);
  int32_t count = 0;
  for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
    if (ifa->ifa_name == NULL) continue;
    int32_t idx = -1;
    for (int32_t i = 0; i < count; i++)
      if (strcmp(arr[i].name, ifa->ifa_name) == 0) {
        idx = i;
        break;
      }
    if (idx < 0) {
      if (count == cap) {
        int32_t ncap = cap * 2;
        jc_netif *grown = (jc_netif *)GC_MALLOC(sizeof(jc_netif) * (size_t)ncap);
        memcpy(grown, arr, sizeof(jc_netif) * (size_t)count);
        arr = grown;
        cap = ncap;
      }
      idx = count++;
      memset(&arr[idx], 0, sizeof(jc_netif));
      snprintf(arr[idx].name, sizeof arr[idx].name, "%s", ifa->ifa_name);
      arr[idx].index = (int32_t)if_nametoindex(ifa->ifa_name);
      arr[idx].flags = ifa->ifa_flags;
      arr[idx].mtu = -1;
#ifdef SIOCGIFMTU
      {
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0) {
          struct ifreq ifr;
          memset(&ifr, 0, sizeof ifr);
          snprintf(ifr.ifr_name, IFNAMSIZ, "%s", ifa->ifa_name);
          if (ioctl(fd, SIOCGIFMTU, &ifr) == 0) arr[idx].mtu = ifr.ifr_mtu;
          close(fd);
        }
      }
#endif
#if defined(__linux__) && defined(SIOCGIFHWADDR)
      {
        if ((arr[idx].flags & IFF_LOOPBACK) == 0) {
          int fd = socket(AF_INET, SOCK_DGRAM, 0);
          if (fd >= 0) {
            struct ifreq ifr;
            memset(&ifr, 0, sizeof ifr);
            snprintf(ifr.ifr_name, IFNAMSIZ, "%s", ifa->ifa_name);
            if (ioctl(fd, SIOCGIFHWADDR, &ifr) == 0) {
              int allzero = 1;
              for (int k = 0; k < 6; k++)
                if ((unsigned char)ifr.ifr_hwaddr.sa_data[k] != 0) allzero = 0;
              if (!allzero) {
                arr[idx].hwlen = 6;
                memcpy(arr[idx].hw, ifr.ifr_hwaddr.sa_data, 6);
              }
            }
            close(fd);
          }
        }
      }
#endif
    }
    if (ifa->ifa_addr == NULL) continue;
    int family = ifa->ifa_addr->sa_family;
    if (family != AF_INET && family != AF_INET6) continue;
    if (arr[idx].addrCount >= 64) continue;
    for (int32_t k = arr[idx].addrCount; k > 0; k--)
      arr[idx].addrs[k] = arr[idx].addrs[k - 1];
    jc_ifaddr_entry *e = &arr[idx].addrs[0];
    memset(e, 0, sizeof *e);
    if (family == AF_INET) {
      struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
      memcpy(e->addr, &sin->sin_addr, 4);
      e->addrlen = 4;
      if (ifa->ifa_netmask != NULL) {
        struct sockaddr_in *nm = (struct sockaddr_in *)ifa->ifa_netmask;
        e->prefix = prefix_bits((const uint8_t *)&nm->sin_addr, 4);
      }
      if ((ifa->ifa_flags & IFF_BROADCAST) && ifa->ifa_broadaddr != NULL) {
        struct sockaddr_in *br = (struct sockaddr_in *)ifa->ifa_broadaddr;
        memcpy(e->broadcast, &br->sin_addr, 4);
        e->bcastlen = 4;
      }
    } else {
      struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ifa->ifa_addr;
      memcpy(e->addr, &sin6->sin6_addr, 16);
      e->addrlen = 16;
      e->scope = (int32_t)sin6->sin6_scope_id;
      if (ifa->ifa_netmask != NULL) {
        struct sockaddr_in6 *nm = (struct sockaddr_in6 *)ifa->ifa_netmask;
        e->prefix = prefix_bits((const uint8_t *)&nm->sin6_addr, 16);
      }
      if (e->scope > 0) {
        char nbuf[IF_NAMESIZE + 1];
        if (if_indextoname((unsigned)e->scope, nbuf) != NULL)
          snprintf(e->scopeName, sizeof e->scopeName, "%s", nbuf);
      }
      if (e->scopeName[0] == '\0')
        snprintf(e->scopeName, sizeof e->scopeName, "%s", arr[idx].name);
    }
    arr[idx].addrCount++;
  }
  freeifaddrs(ifs);
  *out = arr;
  *outCount = count;
}
#endif

static int32_t netif_flags_of(jc_netif *n) { return n->flags; }

static int64_t netif_make_addr(const jc_ifaddr_entry *e, int withScope) {
  char numeric[128];
  char host[256];
  char scope[80] = "";
  if (withScope && e->scopeName[0] != '\0') snprintf(scope, sizeof scope, "%%%s", e->scopeName);
  jc_net_format_bytes(e->addr, e->addrlen, numeric, (int32_t)sizeof numeric);
  snprintf(host, sizeof host, "%s%s", numeric, scope);
  return jc_inet_new(host, host);
}

int64_t jc_networkinterface_getNetworkInterfaces(void) {
  int64_t list = new_array_list();
#ifndef _WIN32
  jc_netif *arr = NULL;
  int32_t count = 0;
  netif_collect(&arr, &count);
  for (int32_t i = 0; i < count; i++) {
    int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/NetworkInterface"));
    jc_netif *copy = (jc_netif *)GC_MALLOC(sizeof(jc_netif));
    *copy = arr[i];
    *(jc_netif **)((char *)(intptr_t)o + 8) = copy;
    jc_list_add(list, o);
  }
#endif
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}

int64_t jc_networkinterface_getByName(int64_t name) {
  if (name == 0) jc_throw_null();
  const char *want = to_utf8(name);
#ifndef _WIN32
  jc_netif *arr = NULL;
  int32_t count = 0;
  netif_collect(&arr, &count);
  for (int32_t i = 0; i < count; i++) {
    if (strcmp(arr[i].name, want) == 0) {
      int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/NetworkInterface"));
      jc_netif *copy = (jc_netif *)GC_MALLOC(sizeof(jc_netif));
      *copy = arr[i];
      *(jc_netif **)((char *)(intptr_t)o + 8) = copy;
      return o;
    }
  }
#else
  (void)want;
#endif
  return 0;
}

int64_t jc_networkinterface_getByIndex(int32_t index) {
#ifndef _WIN32
  jc_netif *arr = NULL;
  int32_t count = 0;
  netif_collect(&arr, &count);
  for (int32_t i = 0; i < count; i++) {
    if (arr[i].index == index) {
      int64_t o = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/NetworkInterface"));
      jc_netif *copy = (jc_netif *)GC_MALLOC(sizeof(jc_netif));
      *copy = arr[i];
      *(jc_netif **)((char *)(intptr_t)o + 8) = copy;
      return o;
    }
  }
#else
  (void)index;
#endif
  return 0;
}

int64_t jc_networkinterface_getByInetAddress(int64_t addrObj) {
  if (addrObj == 0) jc_throw_null();
  int64_t addrStr = jc_inet_getHostAddress(addrObj);
  const char *want = to_utf8(addrStr);
  int64_t all = jc_networkinterface_getNetworkInterfaces();
  int64_t list = *(int64_t *)((char *)(intptr_t)all + 8);
  for (int32_t i = 0; i < jc_list_size(list); i++) {
    int64_t ni = jc_list_get(list, i);
    jc_netif *n = netif_of(ni);
    for (int32_t j = 0; j < n->addrCount; j++) {
      char buf[256];
      char scope[80] = "";
      if (n->addrs[j].scopeName[0] != '\0')
        snprintf(scope, sizeof scope, "%%%s", n->addrs[j].scopeName);
      jc_net_format_bytes(n->addrs[j].addr, n->addrs[j].addrlen, buf, (int32_t)sizeof buf);
      if (strcmp(buf, want) == 0) return ni;
    }
  }
  return 0;
}

int64_t jc_networkinterface_getName(int64_t o) { return str_cstr(netif_of(o)->name); }
int64_t jc_networkinterface_getDisplayName(int64_t o) { return str_cstr(netif_of(o)->name); }
int32_t jc_networkinterface_getIndex(int64_t o) { return netif_of(o)->index; }
int64_t jc_networkinterface_toString(int64_t o) { return str_cstr(netif_of(o)->name); }
int32_t jc_networkinterface_isUp(int64_t o) {
#ifdef IFF_UP
  return (netif_of(o)->flags & IFF_UP) != 0;
#else
  (void)o;
  return 0;
#endif
}
int32_t jc_networkinterface_isLoopback(int64_t o) {
#ifdef IFF_LOOPBACK
  return (netif_of(o)->flags & IFF_LOOPBACK) != 0;
#else
  (void)o;
  return 0;
#endif
}
int32_t jc_networkinterface_isPointToPoint(int64_t o) {
#ifdef IFF_POINTOPOINT
  return (netif_of(o)->flags & IFF_POINTOPOINT) != 0;
#else
  (void)o;
  return 0;
#endif
}
int32_t jc_networkinterface_isVirtual(int64_t o) {
  (void)o;
  return 0;
}
int32_t jc_networkinterface_supportsMulticast(int64_t o) {
#ifdef IFF_MULTICAST
  return (netif_of(o)->flags & IFF_MULTICAST) != 0;
#else
  (void)o;
  return 0;
#endif
}
int32_t jc_networkinterface_getMTU(int64_t o) { return netif_of(o)->mtu; }
int64_t jc_networkinterface_getHardwareAddress(int64_t o) {
  jc_netif *n = netif_of(o);
  if (n->hwlen <= 0) return 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n->hwlen, 1);
  memcpy(a->data, n->hw, (size_t)n->hwlen);
  return (int64_t)(intptr_t)a;
}
int64_t jc_networkinterface_getInetAddresses(int64_t o) {
  jc_netif *n = netif_of(o);
  int64_t list = new_array_list();
  for (int32_t i = 0; i < n->addrCount; i++)
    jc_list_add(list, netif_make_addr(&n->addrs[i], 1));
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}
int64_t jc_networkinterface_getInterfaceAddresses(int64_t o) {
  jc_netif *n = netif_of(o);
  int64_t list = new_array_list();
  for (int32_t i = 0; i < n->addrCount; i++) {
    jc_ifaddr_entry *e = &n->addrs[i];
    int64_t io = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/net/InterfaceAddress"));
    jc_ifaddr_obj *ia = (jc_ifaddr_obj *)GC_MALLOC(sizeof(jc_ifaddr_obj));
    ia->inet = netif_make_addr(e, 1);
    ia->broadcast = 0;
    ia->prefix = e->prefix;
    if (e->bcastlen > 0) {
      char bbuf[128];
      jc_net_format_bytes(e->broadcast, e->bcastlen, bbuf, (int32_t)sizeof bbuf);
      ia->broadcast = jc_inet_new(bbuf, bbuf);
    }
    *(jc_ifaddr_obj **)((char *)(intptr_t)io + 8) = ia;
    jc_list_add(list, io);
  }
  return list;
}
int64_t jc_networkinterface_getSubInterfaces(int64_t o) {
  (void)o;
  int64_t list = new_array_list();
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}
int64_t jc_networkinterface_getParent(int64_t o) {
  (void)o;
  return 0;
}
int32_t jc_networkinterface_equals(int64_t aObj, int64_t bObj) {
  if (aObj == bObj) return 1;
  if (aObj == 0 || bObj == 0) return 0;
  jc_class *k = jc_class_of(bObj);
  if (k == NULL || strcmp(k->name, "java/net/NetworkInterface") != 0) return 0;
  return strcmp(netif_of(aObj)->name, netif_of(bObj)->name) == 0;
}
int32_t jc_networkinterface_hashCode(int64_t o) {
  const char *s = netif_of(o)->name;
  int32_t h = 0;
  for (; *s; s++) h = h * 31 + (unsigned char)*s;
  return h;
}
int64_t jc_interfaceaddress_getAddress(int64_t o) { return ifaddr_of(o)->inet; }
int64_t jc_interfaceaddress_getBroadcast(int64_t o) { return ifaddr_of(o)->broadcast; }
int32_t jc_interfaceaddress_getNetworkPrefixLength(int64_t o) { return ifaddr_of(o)->prefix; }
int64_t jc_interfaceaddress_toString(int64_t o) {
  jc_ifaddr_obj *a = ifaddr_of(o);
  char *addr = to_utf8(jc_inet_getHostAddress(a->inet));
  char buf[512];
  if (a->broadcast != 0) {
    char *b = to_utf8(jc_inet_getHostAddress(a->broadcast));
    snprintf(buf, sizeof buf, "%s/%d [%s]", addr, a->prefix, b);
  } else {
    snprintf(buf, sizeof buf, "%s/%d", addr, a->prefix);
  }
  return str_cstr(buf);
}
int32_t jc_interfaceaddress_equals(int64_t aObj, int64_t bObj) {
  if (aObj == bObj) return 1;
  if (aObj == 0 || bObj == 0) return 0;
  jc_class *k = jc_class_of(bObj);
  if (k == NULL || strcmp(k->name, "java/net/InterfaceAddress") != 0) return 0;
  jc_ifaddr_obj *a = ifaddr_of(aObj);
  jc_ifaddr_obj *b = ifaddr_of(bObj);
  return a->prefix == b->prefix &&
         jc_str_equals(jc_inet_getHostAddress(a->inet), jc_inet_getHostAddress(b->inet));
}
