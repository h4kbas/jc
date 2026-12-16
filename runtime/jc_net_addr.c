/* java.net addresses, interfaces, protocol families and socket options. */
#include "jc.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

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

static void throw_unknown(const char *host) {
  jc_class *k = jc_class_for_name("java/net/UnknownHostException");
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, host);
}

static void throw_socket_exc(const char *msg) {
  jc_class *k = jc_class_for_name("java/net/SocketException");
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

/* ------------------------------------------------------------ InetAddress */

/* Layout (object size 48): +8 hostName jc_string or 0, +16 byte[] address,
   +24 int32 scope id, +32 scoped NetworkInterface or 0, +40 int32 scope id set. */
#define INET_HOST(o) (*(int64_t *)((char *)(intptr_t)(o) + 8))
#define INET_BYTES(o) (*(int64_t *)((char *)(intptr_t)(o) + 16))
#define INET_SCOPE(o) (*(int32_t *)((char *)(intptr_t)(o) + 24))
#define INET_IFACE(o) (*(int64_t *)((char *)(intptr_t)(o) + 32))
#define INET_SCOPE_SET(o) (*(int32_t *)((char *)(intptr_t)(o) + 40))

static jc_array *A(int64_t v) { return (jc_array *)(intptr_t)v; }

static jc_class fallback_inet4 = {.name = "java/net/Inet4Address", .size = 48};
static jc_class fallback_inet6 = {.name = "java/net/Inet6Address", .size = 48};

int64_t jc_inet_make_bytes(int32_t family, const unsigned char *bytes, int32_t len,
                           const char *hostname) {
  if (family != 4 && family != 6) {
    if (len == 4) family = 4;
    else if (len == 16) family = 6;
    else {
      throw_unknown("invalid address length");
      return 0;
    }
  }
  if ((family == 4 && len != 4) || (family == 6 && len != 16)) {
    throw_unknown("invalid address length");
    return 0;
  }
  jc_class *k = jc_class_for_name(family == 4 ? "java/net/Inet4Address" : "java/net/Inet6Address");
  if (k == NULL) k = jc_class_for_name("java/net/InetAddress");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  if (k == NULL || k->size < 48) {
    k = family == 4 ? &fallback_inet4 : &fallback_inet6;
  }
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = hostname != NULL ? str_cstr(hostname) : 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  memcpy(a->data, bytes, (size_t)len);
  *(int64_t *)((char *)o + 16) = (int64_t)(intptr_t)a;
  *(int32_t *)((char *)o + 24) = 0;
  *(int64_t *)((char *)o + 32) = 0;
  *(int32_t *)((char *)o + 40) = 0;
  return (int64_t)(intptr_t)o;
}

int32_t jc_inet_family(int64_t o) {
  if (o == 0) return 0;
  int64_t arr = INET_BYTES(o);
  if (arr == 0) return 0;
  return A(arr)->length == 4 ? 4 : 6;
}

int32_t jc_inet_bytes(int64_t o, unsigned char out[16]) {
  if (o == 0) return 0;
  int64_t arr = INET_BYTES(o);
  if (arr == 0) return 0;
  jc_array *a = A(arr);
  int32_t n = a->length;
  if (n > 16) n = 16;
  memcpy(out, a->data, (size_t)n);
  return n;
}

int64_t jc_inet_getHostString(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t h = INET_HOST(o);
  if (h != 0) return h;
  return jc_inet_getHostAddress(o);
}

static void format_ipv4(char *buf, size_t n, const unsigned char *b) {
  snprintf(buf, n, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
}

static void format_ipv6(char *buf, size_t n, const unsigned char *b) {
  /* Java Inet6Address textual form: 8 zero-trimmed hex groups. */
  size_t pos = 0;
  for (int i = 0; i < 8; i++) {
    unsigned v = ((unsigned)b[i * 2] << 8) | b[i * 2 + 1];
    int w = snprintf(buf + pos, n > pos ? n - pos : 0, "%s%x", i ? ":" : "", v);
    if (w > 0) pos += (size_t)w;
  }
}

static int parse_host(const char *host, int *family, unsigned char out[16], int32_t *scope) {
  if (host == NULL || host[0] == '\0') {
    memset(out, 0, 4);
    out[0] = 127;
    out[3] = 1;
    *family = 4;
    *scope = 0;
    return 1;
  }
  char buf[512];
  size_t hl = strlen(host);
  if (hl >= 2 && host[0] == '[' && host[hl - 1] == ']') {
    if (hl - 2 >= sizeof buf) return 0;
    memcpy(buf, host + 1, hl - 2);
    buf[hl - 2] = '\0';
  } else {
    if (hl >= sizeof buf) return 0;
    memcpy(buf, host, hl + 1);
  }
  /* Strip a textual zone suffix before getaddrinfo where needed. */
  char *zone = strchr(buf, '%');
  if (zone != NULL) *zone = '\0';
  if (inet_pton(AF_INET, buf, out) == 1) {
    *family = 4;
    *scope = 0;
    return 1;
  }
  if (inet_pton(AF_INET6, buf, out) == 1) {
    *family = 6;
    *scope = 0;
    if (zone != NULL && zone[1] != '\0') {
      char *end = NULL;
      long v = strtol(zone + 1, &end, 10);
      if (end != zone + 1 && *end == '\0') *scope = (int32_t)v;
#ifndef _WIN32
      else {
        unsigned idx = if_nametoindex(zone + 1);
        if (idx != 0) *scope = (int32_t)idx;
      }
#endif
    }
    return 1;
  }
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = NULL;
  if (getaddrinfo(buf, NULL, &hints, &res) != 0 || res == NULL) return 0;
  int ok = 0;
  /* Match the JVM's default address preference: IPv4 before IPv6. */
  struct addrinfo *pick = NULL;
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    if (ai->ai_family == AF_INET) { pick = ai; break; }
  }
  if (pick == NULL) {
    for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
      if (ai->ai_family == AF_INET6) { pick = ai; break; }
    }
  }
  if (pick != NULL && pick->ai_family == AF_INET &&
      pick->ai_addrlen >= (socklen_t)sizeof(struct sockaddr_in)) {
    struct sockaddr_in *sa = (struct sockaddr_in *)pick->ai_addr;
    memcpy(out, &sa->sin_addr, 4);
    *family = 4;
    *scope = 0;
    ok = 1;
  } else if (pick != NULL && pick->ai_family == AF_INET6 &&
             pick->ai_addrlen >= (socklen_t)sizeof(struct sockaddr_in6)) {
    struct sockaddr_in6 *sa = (struct sockaddr_in6 *)pick->ai_addr;
    memcpy(out, &sa->sin6_addr, 16);
    *family = 6;
    *scope = (int32_t)sa->sin6_scope_id;
    ok = 1;
  }
  freeaddrinfo(res);
  return ok;
}

static int host_is_numeric(const char *host) {
  if (host == NULL || host[0] == '\0') return 0;
  char buf[512];
  size_t n = strlen(host);
  if (n >= 2 && host[0] == '[' && host[n - 1] == ']') {
    if (n - 2 >= sizeof buf) return 0;
    memcpy(buf, host + 1, n - 2);
    buf[n - 2] = '\0';
  } else {
    if (n >= sizeof buf) return 0;
    memcpy(buf, host, n + 1);
  }
  char *zone = strchr(buf, '%');
  if (zone != NULL) *zone = '\0';
  unsigned char tmp[16];
  return inet_pton(AF_INET, buf, tmp) == 1 || inet_pton(AF_INET6, buf, tmp) == 1;
}

/* Compatibility constructor for callers that pass host and numeric strings;
 * the active InetAddress layout below stores host and address bytes. */
int64_t jc_inet_new(const char *host, const char *numeric) {
  const char *s = host != NULL ? host : (numeric != NULL ? numeric : "");
  return jc_inet_make_host(str_cstr(s));
}

int64_t jc_inet_make_host(int64_t hostStr) {
  if (hostStr == 0) jc_throw_null();
  char *host = to_utf8(hostStr);
  int family = 0;
  int32_t scope = 0;
  unsigned char bytes[16];
  if (!parse_host(host, &family, bytes, &scope)) {
    throw_unknown(host);
    return 0;
  }
  int64_t obj = jc_inet_make_bytes(family, bytes, family == 4 ? 4 : 16,
                                   host_is_numeric(host) ? NULL : host);
  INET_SCOPE(obj) = scope;
  return obj;
}

int64_t jc_inet_getByName(int64_t name) {
  if (name == 0) jc_throw_null();
  return jc_inet_make_host(name);
}

int64_t jc_inet_getAllByName(int64_t name) {
  if (name == 0) jc_throw_null();
  char *host = to_utf8(name);
  if (host == NULL || host[0] == '\0') {
    jc_class *arrk = jc_class_for_name("[Ljava/net/InetAddress;");
    if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
    jc_array *arr = (jc_array *)jc_newarray(arrk, 1, 8);
    unsigned char b[4] = {127, 0, 0, 1};
    ((int64_t *)arr->data)[0] = jc_inet_make_bytes(4, b, 4, "127.0.0.1");
    return (int64_t)(intptr_t)arr;
  }
  char buf[512];
  size_t hl = strlen(host);
  int bracketed = 0;
  if (hl >= 2 && host[0] == '[' && host[hl - 1] == ']') {
    if (hl - 2 >= sizeof buf) throw_unknown(host);
    memcpy(buf, host + 1, hl - 2);
    buf[hl - 2] = '\0';
    bracketed = 1;
  } else {
    if (hl >= sizeof buf) throw_unknown(host);
    memcpy(buf, host, hl + 1);
  }
  char *zone = strchr(buf, '%');
  if (zone != NULL) *zone = '\0';
  unsigned char direct[16];
  int directFam = 0;
  if (!bracketed && inet_pton(AF_INET, buf, direct) == 1) directFam = 4;
  else if (inet_pton(AF_INET6, buf, direct) == 1) directFam = 6;
  int32_t scope = 0;
  if (zone != NULL && zone[1] != '\0') {
    char *end = NULL;
    long v = strtol(zone + 1, &end, 10);
    if (end != zone + 1 && *end == '\0') scope = (int32_t)v;
#ifndef _WIN32
    else {
      unsigned idx = if_nametoindex(zone + 1);
      if (idx != 0) scope = (int32_t)idx;
    }
#endif
  }
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = bracketed ? AF_INET6 : AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = NULL;
  int rc = getaddrinfo(buf, NULL, &hints, &res);
  if (directFam != 0 && (rc != 0 || res == NULL)) {
    /* inet_pton validated a literal; keep it usable offline. */
    jc_class *arrk = jc_class_for_name("[Ljava/net/InetAddress;");
    if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
    jc_array *arr = (jc_array *)jc_newarray(arrk, 1, 8);
    int64_t o = jc_inet_make_bytes(directFam, direct, directFam == 4 ? 4 : 16,
                                   host_is_numeric(host) ? NULL : host);
    INET_SCOPE(o) = scope;
    ((int64_t *)arr->data)[0] = o;
    return (int64_t)(intptr_t)arr;
  }
  if (rc != 0 || res == NULL) {
    throw_unknown(host);
    return 0;
  }
  jc_class *arrk = jc_class_for_name("[Ljava/net/InetAddress;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/lang/Object;");
  int32_t cap = 4, count = 0;
  int64_t *items = (int64_t *)GC_MALLOC((size_t)cap * sizeof(int64_t));
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    unsigned char bytes[16];
    int fam = 0, len = 0;
    if (ai->ai_family == AF_INET) {
      struct sockaddr_in *sa = (struct sockaddr_in *)ai->ai_addr;
      memcpy(bytes, &sa->sin_addr, 4);
      fam = 4;
      len = 4;
    } else if (ai->ai_family == AF_INET6) {
      struct sockaddr_in6 *sa = (struct sockaddr_in6 *)ai->ai_addr;
      memcpy(bytes, &sa->sin6_addr, 16);
      fam = 6;
      len = 16;
      scope = (int32_t)sa->sin6_scope_id;
    } else {
      continue;
    }
    int dup = 0;
    for (int32_t i = 0; i < count; i++) {
      unsigned char prev[16];
      int32_t plen = jc_inet_bytes(items[i], prev);
      if (plen == len && memcmp(prev, bytes, (size_t)len) == 0) {
        dup = 1;
        break;
      }
    }
    if (dup) continue;
    if (count == cap) {
      cap *= 2;
      int64_t *grown = (int64_t *)GC_MALLOC((size_t)cap * sizeof(int64_t));
      memcpy(grown, items, (size_t)count * sizeof(int64_t));
      items = grown;
    }
    int64_t o = jc_inet_make_bytes(fam, bytes, len, host_is_numeric(host) ? NULL : host);
    if (fam == 6) INET_SCOPE(o) = scope;
    items[count++] = o;
  }
  freeaddrinfo(res);
  if (count == 0) {
    throw_unknown(host);
    return 0;
  }
  jc_array *arr = (jc_array *)jc_newarray(arrk, count, 8);
  int32_t pos = 0;
  for (int pass = 4; pass <= 6; pass += 2) {
    for (int32_t i = 0; i < count; i++) {
      if (jc_inet_family(items[i]) == pass) ((int64_t *)arr->data)[pos++] = items[i];
    }
  }
  for (int32_t i = 0; i < count; i++) {
    if (((int64_t *)arr->data)[i] == 0) ((int64_t *)arr->data)[pos++] = items[i];
  }
  return (int64_t)(intptr_t)arr;
}

int64_t jc_inet_getByAddress(int64_t hostname, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  const unsigned char *p = (const unsigned char *)a->data;
  int len = a->length;
  int fam = 0;
  const unsigned char *use = p;
  if (len == 4) {
    fam = 4;
  } else if (len == 16) {
    static const unsigned char prefix[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    if (memcmp(p, prefix, 12) == 0) {
      fam = 4;
      use = p + 12;
    } else {
      fam = 6;
    }
  } else {
    throw_unknown("addr is of illegal length");
    return 0;
  }
  char *host = hostname != 0 ? to_utf8(hostname) : NULL;
  return jc_inet_make_bytes(fam, use, fam == 4 ? 4 : 16, host);
}

int64_t jc_inet_getByAddress_arr(int64_t arr) {
  return jc_inet_getByAddress(0, arr);
}

int64_t jc_inet_getByAddress_nif(int64_t hostname, int64_t arr, int64_t nif) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (a->length != 16) {
    throw_unknown("addr is of illegal length");
    return 0;
  }
  char *host = hostname != 0 ? to_utf8(hostname) : NULL;
  int64_t o = jc_inet_make_bytes(6, (const unsigned char *)a->data, 16, host);
  if (nif != 0) {
    int32_t idx = jc_ni_getIndex(nif);
    INET_IFACE(o) = nif;
    INET_SCOPE(o) = idx;
    INET_SCOPE_SET(o) = 1;
  }
  return o;
}

int64_t jc_inet_getByAddress6(int64_t hostname, int64_t arr, int32_t scope) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (a->length != 16) {
    throw_unknown("addr is of illegal length");
    return 0;
  }
  char *host = hostname != 0 ? to_utf8(hostname) : NULL;
  int64_t o = jc_inet_make_bytes(6, (const unsigned char *)a->data, 16, host);
  if (scope >= 0) {
    INET_SCOPE(o) = scope;
    INET_SCOPE_SET(o) = 1;
  }
  return o;
}

int64_t jc_inet_getLoopbackAddress(void) { return jc_inet_getByName(str_cstr("127.0.0.1")); }

int64_t jc_inet_getAddress(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t arr = INET_BYTES(o);
  if (arr == 0) {
    jc_array *empty = (jc_array *)jc_newarray(jc_class_for_name("[B"), 0, 1);
    return (int64_t)(intptr_t)empty;
  }
  jc_array *src = A(arr);
  jc_array *dst = (jc_array *)jc_newarray(jc_class_for_name("[B"), src->length, 1);
  if (src->length > 0) memcpy(dst->data, src->data, (size_t)src->length);
  return (int64_t)(intptr_t)dst;
}

int64_t jc_inet_getHostAddress(int64_t o) {
  if (o == 0) jc_throw_null();
  unsigned char b[16];
  int32_t len = jc_inet_bytes(o, b);
  char buf[128];
  if (len == 4) {
    format_ipv4(buf, sizeof buf, b);
  } else if (len == 16) {
    format_ipv6(buf, sizeof buf, b);
  } else {
    return str_cstr("");
  }
  if (len == 16) {
    int64_t nif = INET_IFACE(o);
    size_t n = strlen(buf);
    if (nif != 0) {
      char *name = to_utf8(jc_ni_getName(nif));
      snprintf(buf + n, sizeof buf - n, "%%%s", name != NULL ? name : "");
    } else if (INET_SCOPE_SET(o) || INET_SCOPE(o) != 0) {
      snprintf(buf + n, sizeof buf - n, "%%%d", INET_SCOPE(o));
    }
  }
  return str_cstr(buf);
}

int64_t jc_inet_getHostName(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t h = INET_HOST(o);
  return h != 0 ? h : jc_inet_getHostAddress(o);
}

int64_t jc_inet_getLocalHost(void) { return jc_inet_getByName(str_cstr("127.0.0.1")); }

static int inet_flag(int64_t o, int which) {
  if (o == 0) jc_throw_null();
  unsigned char b[16];
  int32_t len = jc_inet_bytes(o, b);
  if (len == 4) {
    switch (which) {
      case 0: return (b[0] & 0xf0) == 0xe0; /* multicast */
      case 1: return b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0; /* any */
      case 2: return b[0] == 127; /* loopback */
      case 3: return b[0] == 169 && b[1] == 254; /* link local */
      case 4: return b[0] == 10 || (b[0] == 172 && (b[1] & 0xf0) == 16) ||
                     (b[0] == 192 && b[1] == 168); /* site local */
      case 5: return b[0] >= 224 && b[0] <= 238 && !(b[0] == 224 && b[1] == 0 && b[2] == 0);
      case 6: return 0; /* MC node local */
      case 7: return b[0] == 224 && b[1] == 0 && b[2] == 0;
      case 8: return b[0] == 239 && b[1] == 255;
      case 9: return b[0] == 239 && b[1] >= 192 && b[1] <= 195;
    }
    return 0;
  }
  if (len == 16) {
    int allzero = 1;
    for (int i = 0; i < 16; i++) if (b[i] != 0) { allzero = 0; break; }
    switch (which) {
      case 0: return b[0] == 0xff;
      case 1: return allzero;
      case 2: {
        if (b[15] != 1) return 0;
        for (int i = 0; i < 15; i++) if (b[i] != 0) return 0;
        return 1;
      }
      case 3: return b[0] == 0xfe && (b[1] & 0xc0) == 0x80;
      case 4: return b[0] == 0xfe && (b[1] & 0xc0) == 0xc0;
      case 5: return b[0] == 0xff && (b[1] & 0x0f) == 0x0e;
      case 6: return b[0] == 0xff && (b[1] & 0x0f) == 0x01;
      case 7: return b[0] == 0xff && (b[1] & 0x0f) == 0x02;
      case 8: return b[0] == 0xff && (b[1] & 0x0f) == 0x05;
      case 9: return b[0] == 0xff && (b[1] & 0x0f) == 0x08;
    }
  }
  return 0;
}

int32_t jc_inet_isLoopback(int64_t o) { return inet_flag(o, 2); }
int32_t jc_inet_isMulticast(int64_t o) { return inet_flag(o, 0); }
int32_t jc_inet_isAnyLocal(int64_t o) { return inet_flag(o, 1); }
int32_t jc_inet_isLinkLocal(int64_t o) { return inet_flag(o, 3); }
int32_t jc_inet_isSiteLocal(int64_t o) { return inet_flag(o, 4); }
int32_t jc_inet_isMCGlobal(int64_t o) { return inet_flag(o, 5); }
int32_t jc_inet_isMCNodeLocal(int64_t o) { return inet_flag(o, 6); }
int32_t jc_inet_isMCLinkLocal(int64_t o) { return inet_flag(o, 7); }
int32_t jc_inet_isMCSiteLocal(int64_t o) { return inet_flag(o, 8); }
int32_t jc_inet_isMCOrgLocal(int64_t o) { return inet_flag(o, 9); }

int64_t jc_inet_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t h = INET_HOST(o);
  char *host = h != 0 ? to_utf8(h) : (char *)"";
  int64_t addr = jc_inet_getHostAddress(o);
  char *a = to_utf8(addr);
  size_t cap = strlen(host) + strlen(a) + 2;
  char *buf = (char *)GC_MALLOC(cap);
  snprintf(buf, cap, "%s/%s", host, a);
  return str_cstr(buf);
}

int64_t jc_inet_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  unsigned char b[16];
  int32_t len = jc_inet_bytes(o, b);
  if (len == 4) {
    return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                     ((uint32_t)b[2] << 8) | (uint32_t)b[3]);
  }
  int32_t h = 0;
  for (int32_t i = 0; i + 3 < len; i += 4) {
    int32_t w = (int32_t)(((uint32_t)b[i] << 24) | ((uint32_t)b[i + 1] << 16) |
                          ((uint32_t)b[i + 2] << 8) | (uint32_t)b[i + 3]);
    h ^= w;
  }
  return h;
}

int64_t jc_inet_getCanonicalHostName(int64_t o) { return jc_inet_getHostName(o); }
int32_t jc_inet_isAnyLocalAddress(int64_t o) { return jc_inet_isAnyLocal(o); }
int32_t jc_inet_isLinkLocalAddress(int64_t o) { return jc_inet_isLinkLocal(o); }
int32_t jc_inet_isSiteLocalAddress(int64_t o) { return jc_inet_isSiteLocal(o); }
int32_t jc_inet_isMulticastAddress(int64_t o) { return jc_inet_isMulticast(o); }

int64_t jc_inet_getByAddress(int64_t hostname, int64_t arr);

int64_t jc_inet_getByAddress_host(int64_t host, int64_t arr) {
  return jc_inet_getByAddress(host, arr);
}

int32_t jc_inet_isReachable(int64_t o, int32_t timeout) {
  (void)timeout;
  if (o == 0) jc_throw_null();
  return jc_inet_isLoopback(o);
}

int32_t jc_inet_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (ka == NULL || kb == NULL) return 0;
  if (strcmp(ka->name, "java/net/Inet4Address") != 0 &&
      strcmp(ka->name, "java/net/Inet6Address") != 0 &&
      strcmp(ka->name, "java/net/InetAddress") != 0) return 0;
  if (strcmp(kb->name, "java/net/Inet4Address") != 0 &&
      strcmp(kb->name, "java/net/Inet6Address") != 0 &&
      strcmp(kb->name, "java/net/InetAddress") != 0) return 0;
  unsigned char ba[16], bb[16];
  int32_t la = jc_inet_bytes(a, ba);
  int32_t lb = jc_inet_bytes(b, bb);
  return la == lb && memcmp(ba, bb, (size_t)la) == 0;
}

int32_t jc_inet_getScopeId(int64_t o) {
  if (o == 0) jc_throw_null();
  return INET_SCOPE(o);
}

int64_t jc_inet_getScopedInterface(int64_t o) {
  if (o == 0) jc_throw_null();
  return INET_IFACE(o);
}

/* -------------------------------------------------------- NetworkInterface */

#define NI_NAME(o) (*(int64_t *)((char *)(intptr_t)(o) + 8))
#define NI_INDEX(o) (*(int32_t *)((char *)(intptr_t)(o) + 16))
#define NI_DISPLAY(o) (*(int64_t *)((char *)(intptr_t)(o) + 24))

static int64_t ni_new(const char *name, int32_t index, const char *display) {
  jc_class *k = jc_class_for_name("java/net/NetworkInterface");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = str_cstr(name);
  *(int32_t *)((char *)o + 16) = index;
  *(int64_t *)((char *)o + 24) = str_cstr(display ? display : name);
  return (int64_t)(intptr_t)o;
}

static int32_t ni_index(int64_t o) {
  if (o == 0) return 0;
  return NI_INDEX(o);
}

static int ni_name_matches(const char *a, const char *b) {
  return a != NULL && b != NULL && strcmp(a, b) == 0;
}

int32_t jc_ni_ipv4(int64_t ni, unsigned char out[4]) {
  if (ni == 0) return 0;
#ifdef _WIN32
  (void)out;
  return 0;
#else
  char *name = to_utf8(NI_NAME(ni));
  struct ifaddrs *ifs = NULL;
  int32_t ok = 0;
  if (getifaddrs(&ifs) == 0) {
    for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
      if (ifa->ifa_addr == NULL || ifa->ifa_addr->sa_family != AF_INET) continue;
      if (ni_name_matches(ifa->ifa_name, name)) {
        memcpy(out, &((struct sockaddr_in *)ifa->ifa_addr)->sin_addr, 4);
        ok = 1;
        break;
      }
    }
    freeifaddrs(ifs);
  }
  return ok;
#endif
}

int64_t jc_ni_placeholder(void) {
#ifdef _WIN32
  return 0;
#else
  return ni_new("0.0.0.0", 0, "0.0.0.0");
#endif
}


/* --------------------------------------------------------- Unix address */

int64_t jc_unixaddr_of_path(int64_t path) {
  if (path == 0) jc_throw_null();
  jc_class *k = jc_class_for_name("java/net/UnixDomainSocketAddress");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)o + 8) = path;
  return (int64_t)(intptr_t)o;
}

int64_t jc_unixaddr_of_string(int64_t s) {
  if (s == 0) jc_throw_null();
  int64_t path = jc_paths_get(s, 0);
  return jc_unixaddr_of_path(path);
}

int64_t jc_unixaddr_getPath(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (obj->klass == NULL || strcmp(obj->klass->name, "java/net/UnixDomainSocketAddress") != 0) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    jc_throw_class(k, "not a UnixDomainSocketAddress");
    return 0;
  }
  return *(int64_t *)((char *)obj + 8);
}

int64_t jc_unixaddr_path_string(int64_t o) {
  int64_t p = jc_unixaddr_getPath(o);
  return jc_path_toString(p);
}

int64_t jc_unixaddr_toString(int64_t o) { return jc_unixaddr_path_string(o); }

int32_t jc_unixaddr_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *kb = jc_class_of(b);
  if (kb == NULL || strcmp(kb->name, "java/net/UnixDomainSocketAddress") != 0) return 0;
  return jc_str_equals(jc_unixaddr_path_string(a), jc_unixaddr_path_string(b));
}

int32_t jc_unixaddr_hashCode(int64_t o) {
  return jc_str_hashCode(jc_unixaddr_path_string(o));
}

/* ------------------------------------------------------- ProtocolFamily */

int64_t jc_protocol_family(int32_t id) {
  static int64_t cache[3];
  if (id < 0) id = 0;
  if (id > 2) id = 2;
  if (cache[id] == 0) {
    jc_class *k = jc_class_for_name("java/net/StandardProtocolFamily");
    if (k == NULL) k = jc_class_for_name("java/lang/Enum");
    jc_object *o = (jc_object *)jc_alloc(k);
    const char *name = id == 0 ? "INET" : id == 1 ? "INET6" : "UNIX";
    jc_enum_init((int64_t)(intptr_t)o, str_cstr(name), id);
    cache[id] = (int64_t)(intptr_t)o;
  }
  return cache[id];
}

/* ----------------------------------------------------- StandardSocketOptions */

/* id order matches StandardSocketOptions fields. */
static const char *const sockopt_names[] = {
    "SO_BROADCAST", "SO_KEEPALIVE", "SO_SNDBUF", "SO_RCVBUF",
    "SO_REUSEADDR", "SO_REUSEPORT", "SO_LINGER", "IP_TOS",
    "IP_MULTICAST_IF", "IP_MULTICAST_TTL", "IP_MULTICAST_LOOP", "TCP_NODELAY"};
static const char *const sockopt_types[] = {
    "Ljava/lang/Boolean;", "Ljava/lang/Boolean;", "Ljava/lang/Integer;", "Ljava/lang/Integer;",
    "Ljava/lang/Boolean;", "Ljava/lang/Boolean;", "Ljava/lang/Integer;", "Ljava/lang/Integer;",
    "Ljava/net/NetworkInterface;", "Ljava/lang/Integer;", "Ljava/lang/Boolean;", "Ljava/lang/Boolean;"};

int64_t jc_sockopt(int32_t id) {
  static int64_t cache[12];
  if (id < 0 || id >= 12) id = 0;
  if (cache[id] == 0) {
    jc_class *k = jc_class_for_name("java/net/StdSocketOption");
    if (k == NULL) k = jc_class_for_name("java/lang/Object");
    jc_object *o = (jc_object *)jc_alloc(k);
    *(int64_t *)((char *)o + 8) = str_cstr(sockopt_names[id]);
    *(int64_t *)((char *)o + 16) = str_cstr(sockopt_types[id]);
    *(int32_t *)((char *)o + 24) = id;
    cache[id] = (int64_t)(intptr_t)o;
  }
  return cache[id];
}

int32_t jc_sockopt_id(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)o;
  if (obj->klass != NULL && strcmp(obj->klass->name, "java/net/StdSocketOption") == 0) {
    return *(int32_t *)((char *)obj + 24);
  }
  /* Fall back to matching the option name string. */
  int64_t name = *(int64_t *)((char *)obj + 8);
  if (name != 0) {
    char *n = to_utf8(name);
    for (int32_t i = 0; i < 12; i++) {
      if (strcmp(n, sockopt_names[i]) == 0) return i;
    }
  }
  jc_class *k = jc_class_for_name("java/lang/UnsupportedOperationException");
  if (k == NULL) k = jc_class_for_name("java/lang/IllegalArgumentException");
  jc_throw_class(k, "unsupported socket option");
  return -1;
}

int64_t jc_sockopt_name(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int64_t jc_sockopt_type(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 16);
  char *desc = to_utf8(s);
  const char *cls = "java/lang/Object";
  if (strstr(desc, "Boolean") != NULL) cls = "java/lang/Boolean";
  else if (strstr(desc, "Integer") != NULL) cls = "java/lang/Integer";
  else if (strstr(desc, "NetworkInterface") != NULL) cls = "java/net/NetworkInterface";
  else if (strstr(desc, "String") != NULL) cls = "java/lang/String";
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)k;
}

int64_t jc_sockopt_supported_items(int32_t mask) {
  /* Returns a HashSet of the options selected by bitmask. */
  jc_class *hs = jc_class_for_name("java/util/HashSet");
  if (hs == NULL) hs = jc_class_for_name("java/util/Set");
  int64_t set = (int64_t)(intptr_t)jc_alloc(hs);
  jc_hashset_init(set);
  for (int32_t i = 0; i < 12; i++) {
    if (mask & (1 << i)) jc_set_add(set, jc_sockopt(i));
  }
  return set;
}

int64_t jc_sockopt_supported_all(void) {
  return jc_sockopt_supported_items(0xfff);
}

void jc_sockopt_throw_unsupported(int32_t id) {
  const char *name = (id >= 0 && id < 12) ? sockopt_names[id] : "socket option";
  char msg[96];
  snprintf(msg, sizeof msg, "'%s' not supported", name);
  jc_class *k = jc_class_for_name("java/lang/UnsupportedOperationException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

/* ------------------------------------------------ NetworkInterface methods */

#ifndef _WIN32

int64_t jc_ni_getByName(int64_t name) {
  if (name == 0) jc_throw_null();
  char *n = to_utf8(name);
  unsigned idx = if_nametoindex(n);
  if (idx == 0) return 0;
  return ni_new(n, (int32_t)idx, n);
}

int64_t jc_ni_getByIndex(int32_t index) {
  char buf[IFNAMSIZ + 1];
  if (if_indextoname((unsigned)index, buf) == NULL) return 0;
  return ni_new(buf, index, buf);
}

int64_t jc_ni_getByInetAddress(int64_t addr) {
  if (addr == 0) jc_throw_null();
  unsigned char target[16];
  int32_t tlen = jc_inet_bytes(addr, target);
  if (tlen != 4 && tlen != 16) return 0;
  struct ifaddrs *ifs = NULL;
  if (getifaddrs(&ifs) != 0) return 0;
  int64_t result = 0;
  for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
    if (ifa->ifa_addr == NULL) continue;
    unsigned char *p = NULL;
    int32_t plen = 0;
    if (ifa->ifa_addr->sa_family == AF_INET && tlen == 4) {
      p = (unsigned char *)&((struct sockaddr_in *)ifa->ifa_addr)->sin_addr;
      plen = 4;
    } else if (ifa->ifa_addr->sa_family == AF_INET6 && tlen == 16) {
      p = (unsigned char *)&((struct sockaddr_in6 *)ifa->ifa_addr)->sin6_addr;
      plen = 16;
    }
    if (p != NULL && plen == tlen && memcmp(p, target, (size_t)tlen) == 0) {
      int32_t idx = (int32_t)if_nametoindex(ifa->ifa_name);
      result = ni_new(ifa->ifa_name, idx, ifa->ifa_name);
      break;
    }
  }
  freeifaddrs(ifs);
  return result;
}

int64_t jc_ni_getNetworkInterfaces(void) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  struct ifaddrs *ifs = NULL;
  if (getifaddrs(&ifs) == 0) {
    const char **names = NULL;
    int32_t count = 0, cap = 0;
    for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
      if (ifa->ifa_name == NULL) continue;
      int dup = 0;
      for (int32_t i = 0; i < count; i++) {
        if (ni_name_matches(names[i], ifa->ifa_name)) { dup = 1; break; }
      }
      if (dup) continue;
      if (count == cap) {
        cap = cap > 0 ? cap * 2 : 8;
        const char **grown = (const char **)GC_MALLOC((size_t)cap * sizeof(char *));
        if (names != NULL) memcpy(grown, names, (size_t)count * sizeof(char *));
        names = grown;
      }
      names[count++] = ifa->ifa_name;
    }
    /* HotSpot prepends interfaces while walking getifaddrs. */
    for (int32_t i = count - 1; i >= 0; i--) {
      const char *name = names[i];
      int32_t idx = (int32_t)if_nametoindex(name);
      jc_list_add(list, ni_new(name, idx, name));
    }
    freeifaddrs(ifs);
  }
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}

int64_t jc_ni_getInetAddresses(int64_t ni) {
  if (ni == 0) jc_throw_null();
  char *name = to_utf8(NI_NAME(ni));
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  struct ifaddrs *ifs = NULL;
  if (getifaddrs(&ifs) == 0) {
    int64_t *items = NULL;
    int32_t count = 0, cap = 0;
    for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
      if (ifa->ifa_addr == NULL || !ni_name_matches(ifa->ifa_name, name)) continue;
      int64_t o = 0;
      if (ifa->ifa_addr->sa_family == AF_INET) {
        unsigned char *p = (unsigned char *)&((struct sockaddr_in *)ifa->ifa_addr)->sin_addr;
        o = jc_inet_make_bytes(4, p, 4, NULL);
      } else if (ifa->ifa_addr->sa_family == AF_INET6) {
        unsigned char *p = (unsigned char *)&((struct sockaddr_in6 *)ifa->ifa_addr)->sin6_addr;
        o = jc_inet_make_bytes(6, p, 16, NULL);
        int32_t idx = NI_INDEX(ni);
        if (idx == 0) idx = (int32_t)if_nametoindex(ifa->ifa_name);
        if (idx != 0) {
          INET_SCOPE(o) = idx;
          INET_SCOPE_SET(o) = 1;
          INET_IFACE(o) = ni;
        }
      }
      if (o != 0) {
        if (count == cap) {
          cap = cap > 0 ? cap * 2 : 4;
          int64_t *grown = (int64_t *)GC_MALLOC((size_t)cap * sizeof(int64_t));
          if (items != NULL) memcpy(grown, items, (size_t)count * sizeof(int64_t));
          items = grown;
        }
        items[count++] = o;
      }
    }
    for (int32_t i = count - 1; i >= 0; i--) jc_list_add(list, items[i]);
    freeifaddrs(ifs);
  }
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}

static int32_t prefix_bits(const struct sockaddr *mask, int family) {
  if (mask == NULL) return 0;
  const unsigned char *p = NULL;
  int n = 0;
  if (family == AF_INET) {
    p = (const unsigned char *)&((struct sockaddr_in *)mask)->sin_addr;
    n = 4;
  } else if (family == AF_INET6) {
    p = (const unsigned char *)&((struct sockaddr_in6 *)mask)->sin6_addr;
    n = 16;
  } else {
    return 0;
  }
  int bits = 0;
  for (int i = 0; i < n; i++) {
    unsigned v = p[i];
    while (v & 0x80) { bits++; v <<= 1; }
  }
  return bits;
}

int64_t jc_ni_getInterfaceAddresses(int64_t ni) {
  if (ni == 0) jc_throw_null();
  char *name = to_utf8(NI_NAME(ni));
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  struct ifaddrs *ifs = NULL;
  if (getifaddrs(&ifs) == 0) {
    int64_t *items = NULL;
    int32_t count = 0, cap = 0;
    for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
      if (ifa->ifa_addr == NULL || !ni_name_matches(ifa->ifa_name, name)) continue;
      int fam = ifa->ifa_addr->sa_family;
      if (fam != AF_INET && fam != AF_INET6) continue;
      int64_t addr = 0, bcast = 0;
      if (fam == AF_INET) {
        unsigned char *p = (unsigned char *)&((struct sockaddr_in *)ifa->ifa_addr)->sin_addr;
        addr = jc_inet_make_bytes(4, p, 4, NULL);
        if ((ifa->ifa_flags & IFF_POINTOPOINT) == 0 &&
            (ifa->ifa_flags & IFF_BROADCAST) && ifa->ifa_dstaddr != NULL) {
          unsigned char *bp = (unsigned char *)&((struct sockaddr_in *)ifa->ifa_dstaddr)->sin_addr;
          bcast = jc_inet_make_bytes(4, bp, 4, NULL);
        }
      } else {
        unsigned char *p = (unsigned char *)&((struct sockaddr_in6 *)ifa->ifa_addr)->sin6_addr;
        addr = jc_inet_make_bytes(6, p, 16, NULL);
        int32_t idx = NI_INDEX(ni);
        if (idx == 0) idx = (int32_t)if_nametoindex(ifa->ifa_name);
        if (idx != 0) {
          INET_SCOPE(addr) = idx;
          INET_SCOPE_SET(addr) = 1;
          INET_IFACE(addr) = ni;
        }
      }
      jc_object *ia = (jc_object *)jc_alloc(jc_class_for_name("java/net/InterfaceAddress"));
      *(int64_t *)((char *)ia + 8) = addr;
      *(int64_t *)((char *)ia + 16) = bcast;
      *(int32_t *)((char *)ia + 24) = (int32_t)prefix_bits(ifa->ifa_netmask, fam);
      if (count == cap) {
        cap = cap > 0 ? cap * 2 : 4;
        int64_t *grown = (int64_t *)GC_MALLOC((size_t)cap * sizeof(int64_t));
        if (items != NULL) memcpy(grown, items, (size_t)count * sizeof(int64_t));
        items = grown;
      }
      items[count++] = (int64_t)(intptr_t)ia;
    }
    for (int32_t i = count - 1; i >= 0; i--) jc_list_add(list, items[i]);
    freeifaddrs(ifs);
  }
  return list;
}

static int32_t ni_has_flag(int64_t ni, unsigned flag) {
  if (ni == 0) jc_throw_null();
  char *name = to_utf8(NI_NAME(ni));
  struct ifaddrs *ifs = NULL;
  int32_t result = 0;
  if (getifaddrs(&ifs) == 0) {
    for (struct ifaddrs *ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
      if (ni_name_matches(ifa->ifa_name, name)) {
        result = (ifa->ifa_flags & flag) != 0;
        break;
      }
    }
    freeifaddrs(ifs);
  }
  return result;
}

int32_t jc_ni_isUp(int64_t ni) { return ni_has_flag(ni, IFF_UP); }
int32_t jc_ni_isLoopback(int64_t ni) { return ni_has_flag(ni, IFF_LOOPBACK); }
int32_t jc_ni_isPointToPoint(int64_t ni) { return ni_has_flag(ni, IFF_POINTOPOINT); }
int32_t jc_ni_supportsMulticast(int64_t ni) { return ni_has_flag(ni, IFF_MULTICAST); }

int32_t jc_ni_getMTU(int64_t ni) {
  if (ni == 0) jc_throw_null();
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return 0;
  struct ifreq req;
  memset(&req, 0, sizeof req);
  char *name = to_utf8(NI_NAME(ni));
  snprintf(req.ifr_name, sizeof req.ifr_name, "%s", name);
  int32_t mtu = 0;
  if (ioctl(fd, SIOCGIFMTU, &req) == 0) mtu = req.ifr_mtu;
  close(fd);
  return mtu;
}

int64_t jc_ni_getHardwareAddress(int64_t ni) {
  if (ni == 0) jc_throw_null();
#ifdef __linux__
  if (ni_has_flag(ni, IFF_LOOPBACK)) return 0;
  int fd = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return 0;
  struct ifreq req;
  memset(&req, 0, sizeof req);
  char *name = to_utf8(NI_NAME(ni));
  snprintf(req.ifr_name, sizeof req.ifr_name, "%s", name);
  int64_t result = 0;
  if (ioctl(fd, SIOCGIFHWADDR, &req) == 0) {
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), 6, 1);
    memcpy(a->data, req.ifr_hwaddr.sa_data, 6);
    result = (int64_t)(intptr_t)a;
  }
  close(fd);
  return result;
#else
  return 0;
#endif
}

#else

int64_t jc_ni_getByName(int64_t name) { (void)name; return 0; }
int64_t jc_ni_getByIndex(int32_t index) { (void)index; return 0; }
int64_t jc_ni_getByInetAddress(int64_t addr) { (void)addr; return 0; }
int64_t jc_ni_getNetworkInterfaces(void) {
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}
int64_t jc_ni_getInetAddresses(int64_t ni) {
  return jc_ni_getNetworkInterfaces();
}
int64_t jc_ni_getInterfaceAddresses(int64_t ni) {
  (void)ni;
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  return list;
}
int32_t jc_ni_isUp(int64_t ni) { (void)ni; return 0; }
int32_t jc_ni_isLoopback(int64_t ni) { (void)ni; return 0; }
int32_t jc_ni_isPointToPoint(int64_t ni) { (void)ni; return 0; }
int32_t jc_ni_supportsMulticast(int64_t ni) { (void)ni; return 0; }
int32_t jc_ni_getMTU(int64_t ni) { (void)ni; return 0; }
int64_t jc_ni_getHardwareAddress(int64_t ni) { (void)ni; return 0; }

#endif

int64_t jc_ni_getName(int64_t o) { return NI_NAME(o); }
int64_t jc_ni_getDisplayName(int64_t o) { return NI_DISPLAY(o); }
int32_t jc_ni_getIndex(int64_t o) { return NI_INDEX(o); }
int64_t jc_ni_getSubInterfaces(int64_t o) {
  (void)o;
  int64_t list = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  jc_list_init(list);
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)enumObj + 8) = list;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}
int64_t jc_ni_getParent(int64_t o) { (void)o; return 0; }
int32_t jc_ni_isVirtual(int64_t o) { (void)o; return 0; }
int32_t jc_ni_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *ka = jc_class_of(a), *kb = jc_class_of(b);
  if (ka == NULL || kb == NULL ||
      strcmp(ka->name, "java/net/NetworkInterface") != 0 ||
      strcmp(kb->name, "java/net/NetworkInterface") != 0) return 0;
  return NI_INDEX(a) == NI_INDEX(b) && jc_str_equals(NI_NAME(a), NI_NAME(b));
}
int32_t jc_ni_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  return NI_NAME(o) != 0 ? jc_str_hashCode(NI_NAME(o)) : 0;
}
int64_t jc_ni_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  char buf[256];
  char *n = to_utf8(NI_NAME(o));
  int64_t disp = NI_DISPLAY(o);
  if (disp != 0) {
    char *d = to_utf8(disp);
    snprintf(buf, sizeof buf, "name:%s (%s)", n ? n : "null", d ? d : "null");
  } else {
    snprintf(buf, sizeof buf, "name:%s", n ? n : "null");
  }
  return str_cstr(buf);
}

/* InterfaceAddress accessors (layout +8 address, +16 broadcast, +24 prefix). */
int64_t jc_ifaddr_getAddress(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_ifaddr_getBroadcast(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 16);
}
int32_t jc_ifaddr_getNetworkPrefixLength(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int32_t *)((char *)(intptr_t)o + 24);
}

static int32_t ifaddr_inet_equal(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return a == b;
  return jc_inet_equals(a, b);
}

int32_t jc_ifaddr_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_class *kb = jc_class_of(b);
  if (kb == NULL || strcmp(kb->name, "java/net/InterfaceAddress") != 0) return 0;
  return ifaddr_inet_equal(jc_ifaddr_getAddress(a), jc_ifaddr_getAddress(b)) &&
         ifaddr_inet_equal(jc_ifaddr_getBroadcast(a), jc_ifaddr_getBroadcast(b)) &&
         jc_ifaddr_getNetworkPrefixLength(a) == jc_ifaddr_getNetworkPrefixLength(b);
}

int32_t jc_ifaddr_hashCode(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t addr = jc_ifaddr_getAddress(o);
  int64_t bcast = jc_ifaddr_getBroadcast(o);
  int32_t h = addr != 0 ? (int32_t)jc_inet_hashCode(addr) : 0;
  if (bcast != 0) h += (int32_t)jc_inet_hashCode(bcast);
  h += jc_ifaddr_getNetworkPrefixLength(o);
  return h;
}

int64_t jc_ifaddr_toString(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t addr = jc_ifaddr_getAddress(o);
  int64_t bcast = jc_ifaddr_getBroadcast(o);
  char *a = to_utf8(addr != 0 ? jc_inet_toString(addr) : str_cstr("null"));
  char *b = to_utf8(bcast != 0 ? jc_inet_toString(bcast) : str_cstr("null"));
  int32_t prefix = jc_ifaddr_getNetworkPrefixLength(o);
  size_t cap = strlen(a) + strlen(b) + 64;
  char *buf = (char *)GC_MALLOC(cap);
  snprintf(buf, cap, "%s/%d [%s]", a, prefix, b);
  return str_cstr(buf);
}
