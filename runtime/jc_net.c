/* java.net sockets, socket options, IPv6 and multicast for jc programs. */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <io.h>
#include <fcntl.h>
#define JC_SOCK_CLOSE closesocket
typedef SOCKET jc_sock;
#ifndef SHUT_RD
#define SHUT_RD SD_RECEIVE
#define SHUT_WR SD_SEND
#define SHUT_RDWR SD_BOTH
#endif
#else
#include <arpa/inet.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#define JC_SOCK_CLOSE close
#define INVALID_SOCKET (-1)
typedef int jc_sock;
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

static void throw_net(const char *msg) {
  jc_class *k = jc_class_for_name("java/net/ConnectException");
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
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

typedef struct jc_socket {
  jc_sock fd;
  int32_t closed;
  int32_t port;
  int64_t in;
  int64_t out;
  int32_t localPort;
  int32_t family;
  int32_t connected;
  int32_t bound;
  int32_t inputShutdown;
  int32_t outputShutdown;
  int64_t localAddr;
  int64_t remoteAddr;
  int32_t optNoDelay;
  int32_t optReuse;
  int32_t optReusePort;
  int32_t optKeepAlive;
  int32_t optSendBuf;
  int32_t optRecvBuf;
  int32_t optLingerOn;
  int32_t optLinger;
  int32_t optOOB;
  int32_t optTraffic;
  int32_t soTimeout;
} jc_socket;

typedef struct jc_serversocket {
  jc_sock fd;
  int32_t closed;
  int32_t port;
  int32_t family;
  int32_t bound;
  int32_t reuseAddr;
  int32_t reusePort;
  int32_t recvBuf;
  int32_t soTimeout;
  int64_t localAddr;
} jc_serversocket;

typedef struct jc_dgram {
  jc_sock fd;
  int32_t closed;
  int32_t port;       /* local port */
  int32_t family;
  int32_t bound;
  int32_t connected;
  int32_t reuseAddr;
  int32_t reusePort;
  int32_t broadcast;
  int32_t sndBuf;
  int32_t rcvBuf;
  int32_t traffic;
  int32_t soTimeout;
  int32_t ttl;
  int64_t remoteAddr;
  int32_t remotePort;
  int64_t localAddr;
  int32_t mcastIfIndex;
  int64_t mcastIfAddr;
} jc_dgram;

typedef struct jc_packet {
  int64_t data; /* byte[] */
  int32_t off;
  int32_t len;
  int64_t addr; /* InetAddress or 0 */
  int32_t port;
} jc_packet;

static jc_socket *sock_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_socket **slot = (jc_socket **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jc_socket *s = (jc_socket *)GC_MALLOC(sizeof(jc_socket));
    memset(s, 0, sizeof *s);
    s->fd = INVALID_SOCKET;
    s->port = 0;
    s->localPort = -1;
    s->optNoDelay = -1;
    s->optReuse = -1;
    s->optReusePort = -1;
    s->optKeepAlive = -1;
    s->optSendBuf = -1;
    s->optRecvBuf = -1;
    s->optLingerOn = -1;
    s->optLinger = -1;
    s->optOOB = -1;
    s->optTraffic = -1;
    *slot = s;
  }
  return *slot;
}

static jc_serversocket *srv_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_serversocket **slot = (jc_serversocket **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jc_serversocket *s = (jc_serversocket *)GC_MALLOC(sizeof(jc_serversocket));
    memset(s, 0, sizeof *s);
    s->fd = INVALID_SOCKET;
    s->port = -1;
    s->reuseAddr = 1;
    s->recvBuf = -1;
    *slot = s;
  }
  return *slot;
}

static jc_dgram *dgram_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_dgram **slot = (jc_dgram **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) jc_throw_null();
  return *slot;
}

static jc_packet *pkt_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_packet *p = *(jc_packet **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static jc_array *A(int64_t v) { return (jc_array *)(intptr_t)v; }

/* ---------------------------------------------------------- option helpers */

static int32_t getsock_int(jc_sock fd, int level, int name, int32_t def) {
  int32_t v = def;
  socklen_t len = (socklen_t)sizeof v;
  if (getsockopt(fd, level, name, (char *)&v, &len) != 0) return def;
  return v;
}

static void setsock_int(jc_sock fd, int level, int name, int32_t v) {
  setsockopt(fd, level, name, (const char *)&v, (socklen_t)sizeof v);
}

static void apply_timeout(jc_sock fd, int32_t millis) {
#ifdef _WIN32
  DWORD tv = (DWORD)millis;
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
#else
  struct timeval tv;
  tv.tv_sec = millis / 1000;
  tv.tv_usec = (millis % 1000) * 1000;
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
}

int32_t jc_net_set_timeout(int64_t fd, int32_t millis) {
  apply_timeout((jc_sock)(intptr_t)fd, millis);
  return 1;
}

int32_t jc_net_sock_family(jc_sock fd) {
  struct sockaddr_storage ss;
  socklen_t len = sizeof ss;
  if (getsockname(fd, (struct sockaddr *)&ss, &len) != 0) return AF_UNSPEC;
  return ss.ss_family;
}

static socklen_t make_sockaddr(int32_t family, const unsigned char *bytes, int32_t port,
                               int32_t scope, struct sockaddr_storage *ss) {
  memset(ss, 0, sizeof *ss);
  if (family == 4) {
    struct sockaddr_in *sa = (struct sockaddr_in *)ss;
    sa->sin_family = AF_INET;
    sa->sin_port = htons((uint16_t)port);
    memcpy(&sa->sin_addr, bytes, 4);
    return (socklen_t)sizeof *sa;
  }
  struct sockaddr_in6 *sa6 = (struct sockaddr_in6 *)ss;
  sa6->sin6_family = AF_INET6;
  sa6->sin6_port = htons((uint16_t)port);
  memcpy(&sa6->sin6_addr, bytes, 16);
  sa6->sin6_scope_id = (uint32_t)scope;
  return (socklen_t)sizeof *sa6;
}

static int64_t inet_from_sockaddr(const struct sockaddr *sa) {
  if (sa == NULL) return 0;
  if (sa->sa_family == AF_INET) {
    const struct sockaddr_in *a = (const struct sockaddr_in *)sa;
    return jc_inet_make_bytes(4, (const unsigned char *)&a->sin_addr, 4, NULL);
  }
  if (sa->sa_family == AF_INET6) {
    const struct sockaddr_in6 *a = (const struct sockaddr_in6 *)sa;
    unsigned char b[16];
    memcpy(b, &a->sin6_addr, 16);
    int v4mapped = 1;
    static const unsigned char prefix[12] = {0,0,0,0,0,0,0,0,0,0,0xff,0xff};
    if (memcmp(b, prefix, 12) == 0) {
      int64_t o = jc_inet_make_bytes(4, b + 12, 4, NULL);
      return o;
    }
    for (int i = 0; i < 12; i++) if (b[i] != prefix[i]) { v4mapped = 0; break; }
    (void)v4mapped;
    int64_t o = jc_inet_make_bytes(6, b, 16, NULL);
    *(int32_t *)((char *)(intptr_t)o + 24) = (int32_t)a->sin6_scope_id;
    return o;
  }
  return 0;
}

static int32_t sockaddr_port(const struct sockaddr *sa) {
  if (sa == NULL) return 0;
  if (sa->sa_family == AF_INET) return ntohs(((const struct sockaddr_in *)sa)->sin_port);
  if (sa->sa_family == AF_INET6) return ntohs(((const struct sockaddr_in6 *)sa)->sin6_port);
  return 0;
}

static int32_t inet_to_sockaddr(int64_t inetObj, int32_t port, struct sockaddr_storage *ss) {
  unsigned char b[16];
  int32_t len = jc_inet_bytes(inetObj, b);
  int32_t family = len == 4 ? 4 : len == 16 ? 6 : 0;
  if (family == 0) throw_net("invalid address");
  int32_t scope = family == 6 ? jc_inet_getScopeId(inetObj) : 0;
  make_sockaddr(family, b, port, scope, ss);
  return family;
}

int64_t jc_make_isaddr_from_sockaddr(const void *sa) {
  int64_t inet = inet_from_sockaddr((const struct sockaddr *)sa);
  if (inet == 0) return 0;
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_isaddr_init_inet((int64_t)(intptr_t)o, inet, sockaddr_port((const struct sockaddr *)sa));
  return (int64_t)(intptr_t)o;
}

/* Generic socket options (StandardSocketOptions ids). */
static int32_t sockopt_is_bool(int32_t id) {
  return id == 0 || id == 1 || id == 4 || id == 5 || id == 10 || id == 11;
}

static int32_t sockopt_is_multicast_if(int32_t id) { return id == 8; }

void jc_sockopt_set_fd(int64_t fd, int32_t id, int64_t value) {
  if (fd < 0) return;
  int fam = jc_net_sock_family((jc_sock)(intptr_t)fd);
  if (sockopt_is_bool(id)) {
    int v = value != 0 ? (int)(jc_unbox(value) != 0) : 0;
    switch (id) {
      case 0: setsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_BROADCAST, v); break;
      case 1: setsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_KEEPALIVE, v); break;
      case 4: setsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_REUSEADDR, v); break;
      case 5:
#ifdef SO_REUSEPORT
        setsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_REUSEPORT, v);
#endif
        break;
      case 10:
        if (fam == AF_INET6) setsock_int((jc_sock)(intptr_t)fd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, v);
        else setsock_int((jc_sock)(intptr_t)fd, IPPROTO_IP, IP_MULTICAST_LOOP, v);
        break;
      case 11: setsock_int((jc_sock)(intptr_t)fd, IPPROTO_TCP, TCP_NODELAY, v); break;
    }
    return;
  }
  if (sockopt_is_multicast_if(id)) {
    if (value == 0) return;
    int64_t name = jc_ni_getName(value);
    char *n = to_utf8(name);
    int idx = 0;
#ifndef _WIN32
    idx = (int)if_nametoindex(n);
    if (fam == AF_INET6) {
      setsock_int(fd, IPPROTO_IPV6, IPV6_MULTICAST_IF, idx);
    } else {
      unsigned char ip[4] = {0, 0, 0, 0};
      if (jc_ni_ipv4(value, ip) == 0) memset(ip, 0, 4);
#ifdef __linux__
      struct ip_mreqn mr;
      memset(&mr, 0, sizeof mr);
      memcpy(&mr.imr_address, ip, 4);
      mr.imr_ifindex = idx;
      setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&mr, sizeof mr);
#else
      struct in_addr in;
      memcpy(&in, ip, 4);
      setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&in, sizeof in);
#endif
    }
#else
    (void)n; (void)idx;
#endif
    return;
  }
  int v = value != 0 ? (int)jc_unbox(value) : 0;
  switch (id) {
    case 2: setsock_int(fd, SOL_SOCKET, SO_SNDBUF, v); break;
    case 3: setsock_int(fd, SOL_SOCKET, SO_RCVBUF, v); break;
    case 6: {
      struct linger lg;
      if (v < 0) {
        lg.l_onoff = 0;
        lg.l_linger = 0;
      } else {
        lg.l_onoff = 1;
        lg.l_linger = v;
      }
      setsockopt(fd, SOL_SOCKET, SO_LINGER, (const char *)&lg, (socklen_t)sizeof lg);
      break;
    }
    case 7: setsock_int(fd, IPPROTO_IP, IP_TOS, v); break;
    case 9:
      if (fam == AF_INET6) setsock_int(fd, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, v);
      else setsock_int(fd, IPPROTO_IP, IP_MULTICAST_TTL, v);
      break;
  }
}

int64_t jc_sockopt_get_fd(int64_t fd, int32_t id) {
  jc_class *boolc = jc_class_for_name("java/lang/Boolean");
  jc_class *intc = jc_class_for_name("java/lang/Integer");
  if (fd < 0) {
    if (sockopt_is_bool(id)) return jc_box(boolc, 0);
    return jc_box(intc, 0);
  }
  int fam = jc_net_sock_family((jc_sock)(intptr_t)fd);
  if (sockopt_is_bool(id)) {
    int32_t v = 0;
    switch (id) {
      case 0: v = getsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_BROADCAST, 0); break;
      case 1: v = getsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_KEEPALIVE, 0); break;
      case 4: v = getsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_REUSEADDR, 0); break;
      case 5:
#ifdef SO_REUSEPORT
        v = getsock_int((jc_sock)(intptr_t)fd, SOL_SOCKET, SO_REUSEPORT, 0);
#endif
        break;
      case 10:
        if (fam == AF_INET6) v = getsock_int((jc_sock)(intptr_t)fd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, 0);
        else v = getsock_int((jc_sock)(intptr_t)fd, IPPROTO_IP, IP_MULTICAST_LOOP, 0);
        break;
      case 11: v = getsock_int((jc_sock)(intptr_t)fd, IPPROTO_TCP, TCP_NODELAY, 0); break;
    }
    return jc_box(boolc, v != 0);
  }
  if (sockopt_is_multicast_if(id)) {
#ifndef _WIN32
    if (fam == AF_INET6) {
      int idx = getsock_int(fd, IPPROTO_IPV6, IPV6_MULTICAST_IF, 0);
      if (idx > 0) return jc_ni_getByIndex(idx);
      return jc_ni_placeholder();
    }
    unsigned char b[4] = {0, 0, 0, 0};
    struct in_addr in;
    socklen_t sl = (socklen_t)sizeof in;
    if (getsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, (char *)&in, &sl) == 0) {
      memcpy(b, &in, 4);
    }
    int64_t addr = jc_inet_make_bytes(4, b, 4, NULL);
    int64_t ni = jc_ni_getByInetAddress(addr);
    return ni != 0 ? ni : jc_ni_placeholder();
#else
    return jc_ni_placeholder();
#endif
  }
  int32_t v = 0;
  switch (id) {
    case 2: v = getsock_int(fd, SOL_SOCKET, SO_SNDBUF, 0); break;
    case 3: v = getsock_int(fd, SOL_SOCKET, SO_RCVBUF, 0); break;
    case 6: {
      struct linger lg;
      socklen_t sl = sizeof lg;
      if (getsockopt(fd, SOL_SOCKET, SO_LINGER, (char *)&lg, &sl) == 0 && lg.l_onoff)
        v = (int32_t)lg.l_linger;
      else
        v = -1;
      break;
    }
    case 7: v = getsock_int(fd, IPPROTO_IP, IP_TOS, 0); break;
    case 9:
      if (fam == AF_INET6) v = getsock_int(fd, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, 0);
      else v = getsock_int(fd, IPPROTO_IP, IP_MULTICAST_TTL, 0);
      break;
  }
  return jc_box(intc, v);
}

/* ------------------------------------------------------------- shared net */

/* jc_net_format_bytes renders an IPv4 or IPv6 address in the same form as
 * the JDK's InetAddress.getHostAddress (eight uncompressed IPv6 groups). */
void jc_net_format_bytes(const uint8_t *bytes, int32_t len, char *buf, int32_t cap) {
  if (len == 4) {
    snprintf(buf, (size_t)cap, "%u.%u.%u.%u", bytes[0], bytes[1], bytes[2], bytes[3]);
    return;
  }
  if (len == 16) {
    /* IPv4-mapped IPv6 address formats as IPv4. */
    int mapped = 1;
    for (int i = 0; i < 10; i++)
      if (bytes[i] != 0) mapped = 0;
    if (mapped && bytes[10] == 0xff && bytes[11] == 0xff) {
      snprintf(buf, (size_t)cap, "%u.%u.%u.%u", bytes[12], bytes[13], bytes[14], bytes[15]);
      return;
    }
    size_t at = 0;
    for (int i = 0; i < 8; i++) {
      unsigned v = ((unsigned)bytes[i * 2] << 8) | (unsigned)bytes[i * 2 + 1];
      if (at + 8 < (size_t)cap) {
        at += (size_t)snprintf(buf + at, (size_t)cap - at, "%s%x", i == 0 ? "" : ":", v);
      }
    }
    buf[at] = '\0';
    return;
  }
  if (cap > 0) buf[0] = '\0';
}

int32_t jc_net_resolve_bytes(const char *host, uint8_t *out, int32_t *outLen, int32_t *family) {
  if (host == NULL) return 0;
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = NULL;
  if (getaddrinfo(host, NULL, &hints, &res) != 0 || res == NULL) return 0;
  int ok = 0;
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    if (ai->ai_family == AF_INET) {
      struct sockaddr_in *sin = (struct sockaddr_in *)ai->ai_addr;
      memcpy(out, &sin->sin_addr, 4);
      *outLen = 4;
      *family = AF_INET;
      ok = 1;
      break;
    }
    if (ai->ai_family == AF_INET6) {
      struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ai->ai_addr;
      uint8_t *b = (uint8_t *)&sin6->sin6_addr;
      int mapped = 1;
      for (int i = 0; i < 10; i++)
        if (b[i] != 0) mapped = 0;
      if (mapped && b[10] == 0xff && b[11] == 0xff) {
        memcpy(out, b + 12, 4);
        *outLen = 4;
        *family = AF_INET;
      } else {
        memcpy(out, b, 16);
        *outLen = 16;
        *family = AF_INET6;
      }
      ok = 1;
      break;
    }
  }
  freeaddrinfo(res);
  return ok;
}

int32_t jc_net_resolve_all(const char *host, char out[][128], int32_t max) {
  if (host == NULL || max <= 0) return 0;
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = NULL;
  if (getaddrinfo(host, NULL, &hints, &res) != 0 || res == NULL) return 0;
  int32_t count = 0;
  for (struct addrinfo *ai = res; ai != NULL && count < max; ai = ai->ai_next) {
    uint8_t bytes[16];
    int32_t blen = 0;
    if (ai->ai_family == AF_INET) {
      struct sockaddr_in *sin = (struct sockaddr_in *)ai->ai_addr;
      memcpy(bytes, &sin->sin_addr, 4);
      blen = 4;
    } else if (ai->ai_family == AF_INET6) {
      struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ai->ai_addr;
      memcpy(bytes, &sin6->sin6_addr, 16);
      blen = 16;
    } else {
      continue;
    }
    char buf[128];
    jc_net_format_bytes(bytes, blen, buf, (int32_t)sizeof buf);
    int dup = 0;
    for (int32_t i = 0; i < count; i++)
      if (strcmp(out[i], buf) == 0) dup = 1;
    if (!dup) {
      snprintf(out[count], 128, "%s", buf);
      count++;
    }
  }
  freeaddrinfo(res);
  return count;
}

/* jc_net_resolve fills buf with the numeric form of host, or returns 0. */
int32_t jc_net_resolve(const char *host, char *buf, int32_t len) {
  uint8_t bytes[16];
  int32_t blen = 0, family = 0;
  if (!jc_net_resolve_bytes(host, bytes, &blen, &family)) return 0;
  char tmp[128];
  jc_net_format_bytes(bytes, blen, tmp, (int32_t)sizeof tmp);
  if ((int32_t)strlen(tmp) + 1 > len) return 0;
  strcpy(buf, tmp);
  return 1;
}

static jc_sock dup_socket(jc_sock fd) {
#ifdef _WIN32
  WSAPROTOCOL_INFOA info;
  if (WSADuplicateSocketA(fd, GetCurrentProcessId(), &info) != 0) return INVALID_SOCKET;
  return WSASocketA(info.iAddressFamily, info.iSocketType, info.iProtocol,
                    &info, 0, WSA_FLAG_OVERLAPPED);
#else
  return dup((int)fd);
#endif
}

int64_t jc_net_connect(const char *host, int port) {
  jc_security_check_connect(host, port);
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  char pbuf[16];
  snprintf(pbuf, sizeof pbuf, "%d", port);
  struct addrinfo *res = NULL;
  if (getaddrinfo(host, pbuf, &hints, &res) != 0 || res == NULL) return -1;
  jc_sock fd = INVALID_SOCKET;
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (fd == INVALID_SOCKET) continue;
    if (connect(fd, ai->ai_addr, (int)ai->ai_addrlen) == 0) break;
    JC_SOCK_CLOSE(fd);
    fd = INVALID_SOCKET;
  }
  freeaddrinfo(res);
  if (fd == INVALID_SOCKET) return -1;
  return (int64_t)(intptr_t)fd;
}

void jc_net_close_fd(int64_t fd) {
  if (fd >= 0) JC_SOCK_CLOSE((jc_sock)(intptr_t)fd);
}

int32_t jc_net_read_fd(int64_t fd, void *buf, int32_t len) {
  if (fd < 0 || len <= 0) return -1;
  jc_sock s = (jc_sock)(intptr_t)fd;
  for (;;) {
    int n = (int)recv(s, (char *)buf, len, 0);
    if (n > 0) return n;
    if (n == 0) return 0;
#ifdef _WIN32
    int e = WSAGetLastError();
    if (e == WSAEWOULDBLOCK || e == WSAETIMEDOUT) return -2;
    return -1;
#else
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return -2;
    return -1;
#endif
  }
}

int32_t jc_net_write_fd(int64_t fd, const void *buf, int32_t len) {
  if (fd < 0 || len <= 0) return 0;
  jc_sock s = (jc_sock)(intptr_t)fd;
  const char *p = (const char *)buf;
  int32_t done = 0;
  while (done < len) {
#ifdef MSG_NOSIGNAL
    int n = (int)send(s, p + done, len - done, MSG_NOSIGNAL);
#else
    int n = (int)send(s, p + done, len - done, 0);
#endif
    if (n > 0) { done += n; continue; }
    if (n == 0) return -1;
#ifdef _WIN32
    int e = WSAGetLastError();
    if (e == WSAEWOULDBLOCK || e == WSAETIMEDOUT) return -2;
    return -1;
#else
    if (errno == EINTR) continue;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return -2;
    return -1;
#endif
  }
  return done;
}

void *jc_net_fdopen(int64_t fd, const char *mode) {
  if (fd < 0 || mode == NULL) return NULL;
#ifdef _WIN32
  int crt = _open_osfhandle((intptr_t)fd, _O_RDWR | _O_BINARY);
  if (crt < 0) return NULL;
  return _fdopen(crt, mode);
#else
  return fdopen((int)fd, mode);
#endif
}

static int class_extends_name(jc_class *k, const char *name) {
  for (; k != NULL; k = k->super) if (strcmp(k->name, name) == 0) return 1;
  return 0;
}

int64_t jc_socket_fd_of(int64_t o) { return (int64_t)(intptr_t)sock_of(o)->fd; }
void *jc_socket_state_of(int64_t o) { return (void *)sock_of(o); }

void jc_net_init(void) {
#ifdef _WIN32
  /* WSAStartup is process-wide but not thread-safe; serialize one-time init. */
  static volatile LONG state;
  LONG prev = InterlockedCompareExchange(&state, 1, 0);
  if (prev == 0) {
    WSADATA wsa;
    int rc = WSAStartup(MAKEWORD(2, 2), &wsa);
    InterlockedExchange(&state, rc == 0 ? 2 : 3);
  } else if (prev == 1) {
    while (InterlockedCompareExchange(&state, 1, 1) == 1) Sleep(0);
  }
#endif
}

/* --------------------------------------------------------------- Socket */

static void apply_socket_options(jc_socket *s) {
  if (s->fd == INVALID_SOCKET) return;
  if (s->optNoDelay >= 0) setsock_int(s->fd, IPPROTO_TCP, TCP_NODELAY, s->optNoDelay);
  if (s->optReuse >= 0) setsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, s->optReuse);
#ifdef SO_REUSEPORT
  if (s->optReusePort >= 0) setsock_int(s->fd, SOL_SOCKET, SO_REUSEPORT, s->optReusePort);
#endif
  if (s->optKeepAlive >= 0) setsock_int(s->fd, SOL_SOCKET, SO_KEEPALIVE, s->optKeepAlive);
  if (s->optSendBuf >= 0) setsock_int(s->fd, SOL_SOCKET, SO_SNDBUF, s->optSendBuf);
  if (s->optRecvBuf >= 0) setsock_int(s->fd, SOL_SOCKET, SO_RCVBUF, s->optRecvBuf);
  if (s->optLingerOn >= 0) {
    struct linger lg;
    lg.l_onoff = s->optLingerOn ? 1 : 0;
    lg.l_linger = s->optLingerOn ? s->optLinger : 0;
    setsockopt(s->fd, SOL_SOCKET, SO_LINGER, (const char *)&lg, (socklen_t)sizeof lg);
  }
  if (s->optOOB >= 0) setsock_int(s->fd, SOL_SOCKET, SO_OOBINLINE, s->optOOB);
  if (s->optTraffic >= 0) setsock_int(s->fd, IPPROTO_IP, IP_TOS, s->optTraffic);
  if (s->soTimeout > 0) apply_timeout(s->fd, s->soTimeout);
}

static void fill_socket_addresses(jc_socket *s) {
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (s->fd != INVALID_SOCKET && getsockname(s->fd, (struct sockaddr *)&ss, &sl) == 0) {
    s->localPort = sockaddr_port((struct sockaddr *)&ss);
    s->family = ss.ss_family == AF_INET6 ? 6 : 4;
    s->localAddr = inet_from_sockaddr((struct sockaddr *)&ss);
  }
  sl = sizeof ss;
  if (s->fd != INVALID_SOCKET && getpeername(s->fd, (struct sockaddr *)&ss, &sl) == 0) {
    s->port = sockaddr_port((struct sockaddr *)&ss);
    s->remoteAddr = inet_from_sockaddr((struct sockaddr *)&ss);
    s->connected = 1;
    s->bound = 1;
    s->family = ss.ss_family == AF_INET6 ? 6 : 4;
  }
}

void jc_socket_init_host_with_existing(int64_t o, int64_t host, int32_t port, int existing);

int64_t jc_socket_new(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/Socket"));
  jc_socket *s = sock_of((int64_t)(intptr_t)o);
  s->fd = INVALID_SOCKET;
  s->port = 0;
  s->localPort = -1;
  return (int64_t)(intptr_t)o;
}

int64_t jc_socket_wrap_channel(int64_t fd, int32_t connected, int32_t bound) {
  int64_t so = jc_socket_new();
  jc_socket *s = sock_of(so);
  if (fd >= 0) {
    jc_sock dupfd = dup_socket((jc_sock)(intptr_t)fd);
    s->fd = dupfd;
    if (dupfd != INVALID_SOCKET) fill_socket_addresses(s);
  }
  s->connected = connected ? 1 : 0;
  s->bound = bound ? 1 : 0;
  return so;
}

int64_t jc_socket_wrap_fd(int64_t fd) {
  return jc_socket_wrap_channel(fd, 1, 1);
}

void jc_socket_init_empty(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) {
    s->port = 0;
    s->localPort = -1;
  }
}

static void socket_connect_bytes(jc_socket *s, int32_t family, const unsigned char *bytes,
                                 int32_t port, int32_t scope, int existing_fd) {
  char hostbuf[128];
  jc_net_format_bytes(bytes, family == 6 ? 16 : 4, hostbuf, (int32_t)sizeof hostbuf);
  jc_security_check_connect(hostbuf, port);
  jc_sock fd = existing_fd >= 0 ? (jc_sock)existing_fd : INVALID_SOCKET;
  if (fd == INVALID_SOCKET) {
    int af = family == 4 ? AF_INET : AF_INET6;
    fd = socket(af, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) {
      throw_net("cannot create socket");
      return;
    }
  } else {
    fd = (jc_sock)existing_fd;
  }
  s->fd = fd;
  s->family = family;
  apply_socket_options(s);
  struct sockaddr_storage ss;
  socklen_t len = make_sockaddr(family, bytes, port, scope, &ss);
  if (connect(fd, (struct sockaddr *)&ss, len) != 0) {
    JC_SOCK_CLOSE(fd);
    s->fd = INVALID_SOCKET;
    throw_net("connection refused");
    return;
  }
  s->port = port;
  s->connected = 1;
  s->bound = 1;
  fill_socket_addresses(s);
  apply_socket_options(s);
}

void jc_socket_init_host(int64_t o, int64_t host, int32_t port) {
  if (o == 0 || host == 0) jc_throw_null();
  jc_socket *s = sock_of(o);
  char *h = to_utf8(host);
  jc_security_check_connect(h, port);
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  char pbuf[16];
  snprintf(pbuf, sizeof pbuf, "%d", port);
  struct addrinfo *res = NULL;
  if (getaddrinfo(h, pbuf, &hints, &res) != 0 || res == NULL) {
    char msg[300];
    snprintf(msg, sizeof msg, "cannot resolve %s", h);
    throw_named("java/net/UnknownHostException", msg);
    return;
  }
  jc_sock fd = INVALID_SOCKET;
  int used_family = 4;
  struct sockaddr_storage connected;
  socklen_t connected_len = 0;
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (fd == INVALID_SOCKET) continue;
    if (connect(fd, ai->ai_addr, (int)ai->ai_addrlen) == 0) {
      memcpy(&connected, ai->ai_addr, ai->ai_addrlen);
      connected_len = (socklen_t)ai->ai_addrlen;
      used_family = ai->ai_family == AF_INET6 ? 6 : 4;
      break;
    }
    JC_SOCK_CLOSE(fd);
    fd = INVALID_SOCKET;
  }
  freeaddrinfo(res);
  if (fd == INVALID_SOCKET) {
    throw_net("connection refused");
    return;
  }
  s->fd = fd;
  s->port = port;
  s->family = used_family;
  s->connected = 1;
  s->bound = 1;
  apply_socket_options(s);
  fill_socket_addresses(s);
  if (s->remoteAddr == 0 && connected_len > 0) {
    s->remoteAddr = inet_from_sockaddr((struct sockaddr *)&connected);
  }
  apply_socket_options(s);
}

int64_t jc_socket_init_inet(int64_t sock, int64_t addr, int32_t port) {
  if (sock == 0 || addr == 0) jc_throw_null();
  jc_socket *s = sock_of(sock);
  unsigned char b[16];
  int32_t len = jc_inet_bytes(addr, b);
  int fam = len == 4 ? 4 : 6;
  int32_t scope = fam == 6 ? jc_inet_getScopeId(addr) : 0;
  int existing = s->fd == INVALID_SOCKET ? -1 : (int)s->fd;
  socket_connect_bytes(s, fam, b, port, scope, existing);
  return sock;
}

void jc_socket_init_host_local(int64_t o, int64_t host, int32_t port, int64_t localAddr, int32_t localPort) {
  if (o == 0 || host == 0) jc_throw_null();
  jc_socket *s = sock_of(o);
  if (localAddr != 0) {
    unsigned char lb[16];
    int32_t llen = jc_inet_bytes(localAddr, lb);
    int lfam = llen == 4 ? 4 : 6;
    jc_sock fd = socket(lfam == 4 ? AF_INET : AF_INET6, SOCK_STREAM, 0);
    if (fd != INVALID_SOCKET) {
      apply_socket_options(s);
      struct sockaddr_storage lss;
      socklen_t ll = make_sockaddr(lfam, lb, localPort, 0, &lss);
      setsock_int(fd, SOL_SOCKET, SO_REUSEADDR, 1);
      if (bind(fd, (struct sockaddr *)&lss, ll) == 0) {
        s->fd = fd;
        s->localPort = localPort;
        s->localAddr = localAddr;
        s->bound = 1;
      } else {
        JC_SOCK_CLOSE(fd);
      }
    }
  }
  int existing = s->fd == INVALID_SOCKET ? -1 : (int)s->fd;
  jc_socket_init_host_with_existing(o, host, port, existing);
}

/* Helper used only by the local-bind constructor above. */
void jc_socket_init_host_with_existing(int64_t o, int64_t host, int32_t port, int existing) {
  jc_socket *s = sock_of(o);
  char *h = to_utf8(host);
  jc_security_check_connect(h, port);
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  char pbuf[16];
  snprintf(pbuf, sizeof pbuf, "%d", port);
  struct addrinfo *res = NULL;
  if (getaddrinfo(h, pbuf, &hints, &res) != 0 || res == NULL) {
    if (existing >= 0) JC_SOCK_CLOSE((jc_sock)existing);
    throw_named("java/net/UnknownHostException", h);
    return;
  }
  int connected = 0;
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    jc_sock fd = existing >= 0 ? (jc_sock)existing : socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (fd == INVALID_SOCKET) continue;
    if (connect(fd, ai->ai_addr, (int)ai->ai_addrlen) == 0) {
      s->fd = fd;
      s->port = port;
      s->connected = 1;
      s->bound = 1;
      s->family = ai->ai_family == AF_INET6 ? 6 : 4;
      apply_socket_options(s);
      fill_socket_addresses(s);
      connected = 1;
      break;
    }
    JC_SOCK_CLOSE(fd);
    existing = -1;
    s->fd = INVALID_SOCKET;
  }
  freeaddrinfo(res);
  if (!connected) throw_net("connection refused");
}

void jc_socket_init_inet_local(int64_t o, int64_t addr, int32_t port, int64_t localAddr, int32_t localPort) {
  if (o == 0 || addr == 0) jc_throw_null();
  jc_socket *s = sock_of(o);
  if (localAddr != 0) {
    unsigned char lb[16];
    int32_t llen = jc_inet_bytes(localAddr, lb);
    int lfam = llen == 4 ? 4 : 6;
    jc_sock fd = socket(lfam == 4 ? AF_INET : AF_INET6, SOCK_STREAM, 0);
    if (fd != INVALID_SOCKET) {
      struct sockaddr_storage lss;
      socklen_t ll = make_sockaddr(lfam, lb, localPort, 0, &lss);
      setsock_int(fd, SOL_SOCKET, SO_REUSEADDR, 1);
      if (bind(fd, (struct sockaddr *)&lss, ll) == 0) {
        s->fd = fd;
        s->localPort = localPort;
        s->localAddr = localAddr;
        s->bound = 1;
      } else {
        JC_SOCK_CLOSE(fd);
      }
    }
  }
  int existing = s->fd == INVALID_SOCKET ? -1 : (int)s->fd;
  unsigned char b[16];
  int32_t len = jc_inet_bytes(addr, b);
  int fam = len == 4 ? 4 : 6;
  int32_t scope = fam == 6 ? jc_inet_getScopeId(addr) : 0;
  socket_connect_bytes(s, fam, b, port, scope, existing);
}

void jc_socket_connect(int64_t o, int64_t sockaddr, int32_t timeout) {
  (void)timeout;
  if (o == 0 || sockaddr == 0) jc_throw_null();
  jc_socket *s = sock_of(o);
  jc_class *k = jc_class_of(sockaddr);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "unsupported address");
    return;
  }
  int32_t port = jc_isaddr_getPort(sockaddr);
  int64_t inet = jc_isaddr_getAddress(sockaddr);
  if (inet == 0) {
    inet = jc_inet_getByName(jc_isaddr_getHostString(sockaddr));
  }
  unsigned char b[16];
  int32_t len = jc_inet_bytes(inet, b);
  int fam = len == 4 ? 4 : 6;
  int32_t scope = fam == 6 ? jc_inet_getScopeId(inet) : 0;
  int existing = s->fd == INVALID_SOCKET ? -1 : (int)s->fd;
  if (existing >= 0 && s->family != 0 && s->family != fam) {
    JC_SOCK_CLOSE((jc_sock)existing);
    s->fd = INVALID_SOCKET;
    existing = -1;
  }
  socket_connect_bytes(s, fam, b, port, scope, existing);
  s->remoteAddr = inet;
}

void jc_socket_bind(int64_t o, int64_t sockaddr) {
  if (o == 0) jc_throw_null();
  jc_socket *s = sock_of(o);
  int32_t port = 0;
  int fam = 4;
  unsigned char b[16] = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
  int64_t inet = 0;
  if (sockaddr != 0) {
    jc_class *k = jc_class_of(sockaddr);
    if (k != NULL && strcmp(k->name, "java/net/InetSocketAddress") == 0) {
      port = jc_isaddr_getPort(sockaddr);
      inet = jc_isaddr_getAddress(sockaddr);
      if (inet != 0) {
        int32_t len = jc_inet_bytes(inet, b);
        fam = len == 4 ? 4 : 6;
      } else {
        char *h = to_utf8(jc_isaddr_getHostString(sockaddr));
        if (h != NULL && h[0] != '\0' && strcmp(h, "0.0.0.0") != 0 && strcmp(h, "::") != 0) {
          int64_t resolved = jc_inet_getByName(jc_isaddr_getHostString(sockaddr));
          int32_t len = jc_inet_bytes(resolved, b);
          fam = len == 4 ? 4 : 6;
          inet = resolved;
        } else if (h != NULL && strcmp(h, "::") == 0) {
          fam = 6;
        }
      }
    }
  }
  if (s->fd == INVALID_SOCKET) {
    if (s->family != 0) fam = s->family;
    jc_sock fd = socket(fam == 4 ? AF_INET : AF_INET6, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET) { throw_net("cannot create socket"); return; }
    s->fd = fd;
    s->family = fam;
  }
  apply_socket_options(s);
  if (s->optReuse < 0) setsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, 1);
  struct sockaddr_storage ss;
  socklen_t len = make_sockaddr(fam, b, port, 0, &ss);
  if (bind(s->fd, (struct sockaddr *)&ss, len) != 0) {
    throw_named("java/net/BindException", "address already in use");
    return;
  }
  s->bound = 1;
  fill_socket_addresses(s);
  if (inet != 0) s->localAddr = inet;
}

int32_t jc_socket_getPort(int64_t o) { return sock_of(o)->port; }
int32_t jc_socket_getLocalPort(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->localPort < 0 && s->fd != INVALID_SOCKET) fill_socket_addresses(s);
  return s->localPort;
}

int64_t jc_socket_getInetAddress(int64_t o) { return sock_of(o)->remoteAddr; }
int64_t jc_socket_getLocalAddress(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->localAddr == 0 && s->bound && s->fd != INVALID_SOCKET) fill_socket_addresses(s);
  if (s->localAddr != 0) return s->localAddr;
  unsigned char z[4] = {0,0,0,0};
  return jc_inet_make_bytes(4, z, 4, NULL);
}
int64_t jc_socket_getRemoteSocketAddress(int64_t o) {
  jc_socket *s = sock_of(o);
  if (!s->connected || s->remoteAddr == 0) return 0;
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_isaddr_init_inet((int64_t)(intptr_t)obj, s->remoteAddr, s->port);
  return (int64_t)(intptr_t)obj;
}
int64_t jc_socket_getLocalSocketAddress(int64_t o) {
  jc_socket *s = sock_of(o);
  if (!s->bound) return 0;
  int64_t addr = jc_socket_getLocalAddress(o);
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_isaddr_init_inet((int64_t)(intptr_t)obj, addr, s->localPort < 0 ? 0 : s->localPort);
  return (int64_t)(intptr_t)obj;
}
int32_t jc_socket_isConnected(int64_t o) { return sock_of(o)->connected; }
int32_t jc_socket_isBound(int64_t o) { return sock_of(o)->bound; }
int32_t jc_socket_isInputShutdown(int64_t o) { return sock_of(o)->inputShutdown; }
int32_t jc_socket_isOutputShutdown(int64_t o) { return sock_of(o)->outputShutdown; }

#ifdef _WIN32
typedef struct jc_sock_stream {
  jc_sock fd;
  int32_t closed;
} jc_sock_stream;

static int32_t sock_stream_read(void *ctx, void *dst, int32_t n) {
  jc_sock_stream *st = (jc_sock_stream *)ctx;
  if (st->closed || st->fd == INVALID_SOCKET) return -1;
  int32_t r = jc_net_read_fd((int64_t)(intptr_t)st->fd, dst, n);
  if (r == -2) throw_named("java/net/SocketTimeoutException", "Read timed out");
  if (r < 0) return -1;
  return r;
}

static void sock_stream_write(void *ctx, const void *src, int32_t n) {
  jc_sock_stream *st = (jc_sock_stream *)ctx;
  if (st->closed || st->fd == INVALID_SOCKET) throw_io("socket closed");
  int32_t r = jc_net_write_fd((int64_t)(intptr_t)st->fd, src, n);
  if (r == -2) throw_named("java/net/SocketTimeoutException", "Write timed out");
  if (r < 0) throw_io("socket write failed");
}

static void sock_stream_flush(void *ctx) { (void)ctx; }

static void sock_stream_close(void *ctx) {
  jc_sock_stream *st = (jc_sock_stream *)ctx;
  if (!st->closed && st->fd != INVALID_SOCKET) JC_SOCK_CLOSE(st->fd);
  st->fd = INVALID_SOCKET;
  st->closed = 1;
}

static jc_sock_stream *new_sock_stream(jc_sock fd) {
  jc_sock dupfd = dup_socket(fd);
  if (dupfd == INVALID_SOCKET) throw_net("cannot duplicate socket");
  jc_sock_stream *st = (jc_sock_stream *)GC_MALLOC(sizeof *st);
  st->fd = dupfd;
  st->closed = 0;
  return st;
}
#endif

int64_t jc_socket_getInputStream(int64_t o) {
  if (jc_class_of(o) != NULL && class_extends_name(jc_class_of(o), "javax/net/ssl/SSLSocket"))
    return jc_ssl_socket_getInputStream(o);
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) throw_net("socket closed");
  if (s->in == 0) {
#ifdef _WIN32
    jc_sock_stream *st = new_sock_stream(s->fd);
    s->in = jc_input_stream_callback(st, sock_stream_read, sock_stream_close);
#else
    int d = dup((int)s->fd);
    if (d < 0) throw_net("cannot duplicate socket");
    FILE *f = fdopen(d, "rb");
    if (f == NULL) throw_net("cannot open socket input");
    s->in = jc_stream_from_file(f, 1);
#endif
  }
  return s->in;
}

int64_t jc_socket_getOutputStream(int64_t o) {
  if (jc_class_of(o) != NULL && class_extends_name(jc_class_of(o), "javax/net/ssl/SSLSocket"))
    return jc_ssl_socket_getOutputStream(o);
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) throw_net("socket closed");
  if (s->out == 0) {
#ifdef _WIN32
    jc_sock_stream *st = new_sock_stream(s->fd);
    s->out = jc_output_stream_callback(st, sock_stream_write, sock_stream_flush, sock_stream_close);
#else
    int d = dup((int)s->fd);
    if (d < 0) throw_net("cannot duplicate socket");
    FILE *f = fdopen(d, "wb");
    if (f == NULL) throw_net("cannot open socket output");
    s->out = jc_stream_from_file(f, 1);
#endif
  }
  return s->out;
}

void jc_socket_setSoTimeout(int64_t o, int32_t millis) {
  jc_socket *s = sock_of(o);
  s->soTimeout = millis;
  if (s->fd != INVALID_SOCKET) apply_timeout(s->fd, millis);
}
int32_t jc_socket_getSoTimeout(int64_t o) { return sock_of(o)->soTimeout; }

void jc_socket_disarm_fd(int64_t o) {
  if (o == 0) return;
  jc_socket *s = *(jc_socket **)((char *)(intptr_t)o + 8);
  if (s == NULL) return;
  s->fd = INVALID_SOCKET;
  s->closed = 1;
}

void jc_socket_close_raw(int64_t o) {
  if (o == 0) return;
  jc_socket *s = *(jc_socket **)((char *)(intptr_t)o + 8);
  if (s == NULL || s->fd == INVALID_SOCKET) return;
  JC_SOCK_CLOSE(s->fd);
  s->fd = INVALID_SOCKET;
  s->closed = 1;
}

void jc_socket_close(int64_t o) {
  if (o == 0) return;
  if (jc_class_of(o) != NULL && class_extends_name(jc_class_of(o), "javax/net/ssl/SSLSocket")) {
    jc_ssl_socket_close(o);
    return;
  }
  jc_socket_close_raw(o);
}
int32_t jc_socket_isClosed(int64_t o) { return sock_of(o)->closed; }

void jc_socket_shutdownOutput(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) return;
#ifdef SHUT_WR
  shutdown(s->fd, SHUT_WR);
#endif
  s->outputShutdown = 1;
}
void jc_socket_shutdownInput(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) return;
#ifdef SHUT_RD
  shutdown(s->fd, SHUT_RD);
#endif
  s->inputShutdown = 1;
}
void jc_socket_sendUrgentData(int64_t o, int32_t data) {
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) throw_io("socket closed");
  char c = (char)data;
#ifdef MSG_OOB
  if (send(s->fd, &c, 1, MSG_OOB) < 0) throw_io("send failed");
#else
  (void)c;
#endif
}

#define SOCK_BOOL_PAIR(field, so) \
  void jc_socket_set_##field(int64_t o, int32_t on) { \
    jc_socket *s = sock_of(o); \
    s->opt##field = on ? 1 : 0; \
    if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, so, s->opt##field); \
  } \
  int32_t jc_socket_get_##field(int64_t o) { \
    jc_socket *s = sock_of(o); \
    if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, so, 0) != 0; \
    return s->opt##field > 0; \
  }

void jc_socket_setTcpNoDelay(int64_t o, int32_t on) {
  jc_socket *s = sock_of(o);
  s->optNoDelay = on ? 1 : 0;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, IPPROTO_TCP, TCP_NODELAY, s->optNoDelay);
}
int32_t jc_socket_getTcpNoDelay(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, IPPROTO_TCP, TCP_NODELAY, 0) != 0;
  return s->optNoDelay > 0;
}
void jc_socket_setReuseAddress(int64_t o, int32_t on) {
  jc_socket *s = sock_of(o);
  s->optReuse = on ? 1 : 0;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, s->optReuse);
}
int32_t jc_socket_getReuseAddress(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, 0) != 0;
  return s->optReuse > 0;
}
void jc_socket_setKeepAlive(int64_t o, int32_t on) {
  jc_socket *s = sock_of(o);
  s->optKeepAlive = on ? 1 : 0;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_KEEPALIVE, s->optKeepAlive);
}
int32_t jc_socket_getKeepAlive(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_KEEPALIVE, 0) != 0;
  return s->optKeepAlive > 0;
}
void jc_socket_setSendBufferSize(int64_t o, int32_t size) {
  jc_socket *s = sock_of(o);
  s->optSendBuf = size;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_SNDBUF, size);
}
int32_t jc_socket_getSendBufferSize(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_SNDBUF, 0);
  return s->optSendBuf >= 0 ? s->optSendBuf : 0;
}
void jc_socket_setReceiveBufferSize(int64_t o, int32_t size) {
  jc_socket *s = sock_of(o);
  s->optRecvBuf = size;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_RCVBUF, size);
}
int32_t jc_socket_getReceiveBufferSize(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_RCVBUF, 0);
  return s->optRecvBuf >= 0 ? s->optRecvBuf : 0;
}
void jc_socket_setOOBInline(int64_t o, int32_t on) {
  jc_socket *s = sock_of(o);
  s->optOOB = on ? 1 : 0;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_OOBINLINE, s->optOOB);
}
int32_t jc_socket_getOOBInline(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_OOBINLINE, 0) != 0;
  return s->optOOB > 0;
}
void jc_socket_setTrafficClass(int64_t o, int32_t tc) {
  jc_socket *s = sock_of(o);
  s->optTraffic = tc;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, IPPROTO_IP, IP_TOS, tc);
}
int32_t jc_socket_getTrafficClass(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, IPPROTO_IP, IP_TOS, 0);
  return s->optTraffic >= 0 ? s->optTraffic : 0;
}
void jc_socket_setSoLinger(int64_t o, int32_t on, int32_t linger) {
  jc_socket *s = sock_of(o);
  s->optLingerOn = on ? 1 : 0;
  s->optLinger = linger;
  if (s->fd != INVALID_SOCKET && on) {
    struct linger lg;
    lg.l_onoff = 1;
    lg.l_linger = linger;
    setsockopt(s->fd, SOL_SOCKET, SO_LINGER, (const char *)&lg, (socklen_t)sizeof lg);
  } else if (s->fd != INVALID_SOCKET) {
    struct linger lg;
    lg.l_onoff = 0;
    lg.l_linger = 0;
    setsockopt(s->fd, SOL_SOCKET, SO_LINGER, (const char *)&lg, (socklen_t)sizeof lg);
  }
}
int32_t jc_socket_getSoLinger(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd != INVALID_SOCKET) {
    struct linger lg;
    socklen_t sl = sizeof lg;
    if (getsockopt(s->fd, SOL_SOCKET, SO_LINGER, (char *)&lg, &sl) == 0 && lg.l_onoff)
      return (int32_t)lg.l_linger;
    return -1;
  }
  return s->optLingerOn > 0 ? s->optLinger : -1;
}

#define SOCKET_OPT_MASK ((1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | \
                         (1 << 5) | (1 << 6) | (1 << 7) | (1 << 11))

static int64_t sockopt_query_default(int32_t id, int type) {
  jc_sock fd = socket(AF_INET, type, 0);
  if (fd == INVALID_SOCKET) return 0;
  int64_t result = jc_sockopt_get_fd((int64_t)(intptr_t)fd, id);
  JC_SOCK_CLOSE(fd);
  return result;
}

int64_t jc_socket_setOption(int64_t o, int64_t opt, int64_t val) {
  jc_socket *s = sock_of(o);
  int32_t id = jc_sockopt_id(opt);
  if ((SOCKET_OPT_MASK & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return o;
  }
  switch (id) {
    case 1: jc_socket_setKeepAlive(o, val != 0 && jc_unbox(val)); break;
    case 2: jc_socket_setSendBufferSize(o, (int32_t)jc_unbox(val)); break;
    case 3: jc_socket_setReceiveBufferSize(o, (int32_t)jc_unbox(val)); break;
    case 4: jc_socket_setReuseAddress(o, val != 0 && jc_unbox(val)); break;
    case 5: {
      int32_t on = val != 0 && jc_unbox(val) != 0;
      s->optReusePort = on ? 1 : 0;
#ifdef SO_REUSEPORT
      if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_REUSEPORT, s->optReusePort);
#endif
      break;
    }
    case 6: {
      int32_t v = (int32_t)jc_unbox(val);
      jc_socket_setSoLinger(o, v >= 0, v);
      break;
    }
    case 7: jc_socket_setTrafficClass(o, (int32_t)jc_unbox(val)); break;
    case 11: jc_socket_setTcpNoDelay(o, val != 0 && jc_unbox(val)); break;
    default: break;
  }
  return o;
}
int64_t jc_socket_getOption(int64_t o, int64_t opt) {
  jc_socket *s = sock_of(o);
  int32_t id = jc_sockopt_id(opt);
  if ((SOCKET_OPT_MASK & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return 0;
  }
  if (s->fd == INVALID_SOCKET) {
    jc_class *boolc = jc_class_for_name("java/lang/Boolean");
    jc_class *intc = jc_class_for_name("java/lang/Integer");
    switch (id) {
      case 1: return jc_box(boolc, s->optKeepAlive > 0);
      case 2:
        return s->optSendBuf >= 0 ? jc_box(intc, s->optSendBuf)
                                  : sockopt_query_default(id, SOCK_STREAM);
      case 3:
        return s->optRecvBuf >= 0 ? jc_box(intc, s->optRecvBuf)
                                  : sockopt_query_default(id, SOCK_STREAM);
      case 4: return jc_box(boolc, s->optReuse > 0);
      case 5: return jc_box(boolc, s->optReusePort > 0);
      case 6: return jc_box(intc, s->optLingerOn > 0 ? s->optLinger : -1);
      case 7: return jc_box(intc, s->optTraffic >= 0 ? s->optTraffic : 0);
      case 11: return jc_box(boolc, s->optNoDelay > 0);
      default: break;
    }
  }
  return jc_sockopt_get_fd((int64_t)(intptr_t)s->fd, id);
}
int64_t jc_socket_supportedOptions(int64_t o) {
  (void)o;
  return jc_sockopt_supported_items(SOCKET_OPT_MASK);
}

/* ----------------------------------------------------------- ServerSocket */

static void apply_server_options(jc_serversocket *s) {
  if (s->fd == INVALID_SOCKET) return;
  setsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, s->reuseAddr ? 1 : 0);
  if (s->recvBuf > 0) setsock_int(s->fd, SOL_SOCKET, SO_RCVBUF, s->recvBuf);
  if (s->soTimeout > 0) apply_timeout(s->fd, s->soTimeout);
}

static void server_bind_bytes(jc_serversocket *s, int32_t family, const unsigned char *bytes,
                              int32_t port, int32_t backlog) {
  jc_security_check_listen(port);
  int dual = 0;
  int wildcard = family == 4;
  if (wildcard) {
    for (int i = 0; i < 4; i++) if (bytes[i] != 0) wildcard = 0;
  }
  jc_sock fd = INVALID_SOCKET;
#ifdef AF_INET6
  if (wildcard) {
    fd = socket(AF_INET6, SOCK_STREAM, 0);
    if (fd != INVALID_SOCKET) {
      dual = 1;
#ifdef IPV6_V6ONLY
      int off = 0;
      setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&off, sizeof off);
#endif
    }
  }
#endif
  if (fd == INVALID_SOCKET) fd = socket(family == 4 ? AF_INET : AF_INET6, SOCK_STREAM, 0);
  if (fd == INVALID_SOCKET) { throw_net("cannot create server socket"); return; }
  s->fd = fd;
  s->family = family;
  apply_server_options(s);
  struct sockaddr_storage ss;
  socklen_t len;
  if (dual) {
    struct sockaddr_in6 *a6 = (struct sockaddr_in6 *)&ss;
    memset(&ss, 0, sizeof ss);
    a6->sin6_family = AF_INET6;
    a6->sin6_addr = in6addr_any;
    a6->sin6_port = htons((unsigned short)port);
    len = sizeof *a6;
  } else {
    len = make_sockaddr(family, bytes, port, 0, &ss);
  }
  if (bind(fd, (struct sockaddr *)&ss, len) != 0) {
    JC_SOCK_CLOSE(fd);
    s->fd = INVALID_SOCKET;
    throw_named("java/net/BindException", "address already in use");
    return;
  }
  if (listen(fd, backlog > 0 ? backlog : 64) != 0) {
    JC_SOCK_CLOSE(fd);
    s->fd = INVALID_SOCKET;
    throw_net("cannot listen");
    return;
  }
  s->bound = 1;
  struct sockaddr_storage got;
  socklen_t gl = sizeof got;
  if (getsockname(fd, (struct sockaddr *)&got, &gl) == 0) {
    s->port = sockaddr_port((struct sockaddr *)&got);
    if (dual) {
      unsigned char z4[4] = {0, 0, 0, 0};
      s->localAddr = jc_inet_make_bytes(4, z4, 4, NULL);
    } else {
      s->localAddr = inet_from_sockaddr((struct sockaddr *)&got);
    }
  } else {
    s->port = port;
  }
  apply_server_options(s);
}

int64_t jc_serversocket_new(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/ServerSocket"));
  jc_serversocket *s = srv_of((int64_t)(intptr_t)o);
  s->fd = INVALID_SOCKET;
  s->port = -1;
  s->reuseAddr = 1;
  s->recvBuf = -1;
  return (int64_t)(intptr_t)o;
}

void jc_serversocket_init_empty(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_serversocket *s = srv_of(o);
  if (s->fd == INVALID_SOCKET) s->reuseAddr = 1;
}

void jc_serversocket_init(int64_t o, int32_t port, int32_t backlog) {
  if (o == 0) jc_throw_null();
  jc_serversocket *s = srv_of(o);
  unsigned char z[4] = {0, 0, 0, 0};
  server_bind_bytes(s, 4, z, port, backlog);
}

void jc_serversocket_init_addr(int64_t o, int32_t port, int32_t backlog, int64_t inetObj) {
  if (o == 0) jc_throw_null();
  jc_serversocket *s = srv_of(o);
  if (inetObj == 0) {
    unsigned char z[4] = {0, 0, 0, 0};
    server_bind_bytes(s, 4, z, port, backlog);
    return;
  }
  unsigned char b[16];
  int32_t len = jc_inet_bytes(inetObj, b);
  int fam = len == 4 ? 4 : 6;
  server_bind_bytes(s, fam, b, port, backlog);
  if (s->localAddr == 0) s->localAddr = inetObj;
}

void jc_serversocket_bind(int64_t o, int64_t sockaddr, int32_t backlog) {
  if (o == 0) jc_throw_null();
  jc_serversocket *s = srv_of(o);
  if (s->bound) { throw_io("already bound"); return; }
  if (sockaddr == 0) {
    unsigned char z[4] = {0, 0, 0, 0};
    unsigned char z6[16] = {0};
    server_bind_bytes(s, s->family == 6 ? 6 : 4, s->family == 6 ? z6 : z, 0, backlog);
    return;
  }
  jc_class *k = jc_class_of(sockaddr);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "unsupported address");
    return;
  }
  int32_t port = jc_isaddr_getPort(sockaddr);
  int64_t inet = jc_isaddr_getAddress(sockaddr);
  int fam = s->family == 6 ? 6 : 4;
  unsigned char b[16] = {0};
  if (inet != 0) {
    int32_t len = jc_inet_bytes(inet, b);
    fam = len == 4 ? 4 : 6;
  } else {
    char *h = to_utf8(jc_isaddr_getHostString(sockaddr));
    if (h != NULL && strcmp(h, "::") == 0) fam = 6;
  }
  server_bind_bytes(s, fam, b, port, backlog);
  if (inet != 0 && s->localAddr == 0) s->localAddr = inet;
}

int64_t jc_serversocket_wrap_fd(int64_t fd) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/ServerSocket"));
  jc_serversocket *s = srv_of((int64_t)(intptr_t)o);
  s->fd = dup_socket((jc_sock)(intptr_t)fd);
  s->bound = 1;
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (getsockname(s->fd, (struct sockaddr *)&ss, &sl) == 0) {
    s->port = sockaddr_port((struct sockaddr *)&ss);
    s->localAddr = inet_from_sockaddr((struct sockaddr *)&ss);
  }
  return (int64_t)(intptr_t)o;
}

int32_t jc_serversocket_getLocalPort(int64_t o) { return srv_of(o)->port; }
int64_t jc_serversocket_getInetAddress(int64_t o) {
  jc_serversocket *s = srv_of(o);
  if (!s->bound) return 0;
  if (s->localAddr != 0) return s->localAddr;
  unsigned char z[4] = {0,0,0,0};
  return jc_inet_make_bytes(4, z, 4, NULL);
}
int64_t jc_serversocket_getLocalSocketAddress(int64_t o) {
  jc_serversocket *s = srv_of(o);
  if (!s->bound) return 0;
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *obj = (jc_object *)jc_alloc(k);
  int64_t addr = jc_serversocket_getInetAddress(o);
  jc_isaddr_init_inet((int64_t)(intptr_t)obj, addr, s->port);
  return (int64_t)(intptr_t)obj;
}
int32_t jc_serversocket_isBound(int64_t o) { return srv_of(o)->bound; }

/* Explicit bounded wait on a listening socket. Unlike SO_RCVTIMEO this does
 * not depend on platform socket timeout inheritance and wakes promptly during
 * HttpServer.stop() without closing the descriptor under a poll(). */
int32_t jc_serversocket_wait_readable(int64_t o, int32_t millis) {
  if (o == 0) return -1;
  jc_serversocket *s = srv_of(o);
  if (s == NULL || s->fd == INVALID_SOCKET) return -1;
  if (millis < 0) millis = 0;
#ifdef _WIN32
  fd_set rfds;
  FD_ZERO(&rfds);
  FD_SET((SOCKET)s->fd, &rfds);
  struct timeval tv;
  tv.tv_sec = millis / 1000;
  tv.tv_usec = (millis % 1000) * 1000;
  int r = select(0, &rfds, NULL, NULL, &tv);
  if (r > 0) return 1;
  if (r == 0) return 0;
  return -1;
#else
  struct pollfd pfd;
  pfd.fd = (int)s->fd;
  pfd.events = POLLIN;
  pfd.revents = 0;
  int r = poll(&pfd, 1, millis);
  if (r > 0) return (pfd.revents & POLLNVAL) ? -1 : 1;
  if (r == 0) return 0;
  return errno == EINTR ? 0 : -1;
#endif
}

static int64_t serversocket_accept_impl(int64_t o, int32_t wait) {
  jc_serversocket *s = srv_of(o);
  if (s->fd == INVALID_SOCKET) {
    throw_net("server socket closed");
    return 0;
  }
  if (wait) {
    int32_t ready = jc_thread_wait_readable((int64_t)(intptr_t)s->fd);
    if (ready == 0) {
      jc_class *k = jc_class_for_name("java/net/SocketTimeoutException");
      if (k == NULL) k = jc_class_for_name("java/io/IOException");
      jc_throw_class(k, "Accept timed out");
      return 0;
    }
  }
  struct sockaddr_storage addr;
  socklen_t alen = sizeof addr;
  jc_sock fd = accept(s->fd, (struct sockaddr *)&addr, &alen);
  if (fd != INVALID_SOCKET) {
    char peer[128];
    int peer_port = sockaddr_port((struct sockaddr *)&addr);
    if (addr.ss_family == AF_INET6) {
      struct sockaddr_in6 *a6 = (struct sockaddr_in6 *)&addr;
      jc_net_format_bytes((const unsigned char *)&a6->sin6_addr, 16, peer, (int32_t)sizeof peer);
    } else {
      struct sockaddr_in *a4 = (struct sockaddr_in *)&addr;
      jc_net_format_bytes((const unsigned char *)&a4->sin_addr, 4, peer, (int32_t)sizeof peer);
    }
    jc_security_check_accept(peer, peer_port);
  }
  if (fd == INVALID_SOCKET) {
    throw_net("accept failed");
    return 0;
  }
  int64_t so = jc_socket_new();
  jc_socket *client = sock_of(so);
  client->fd = fd;
  client->port = sockaddr_port((struct sockaddr *)&addr);
  client->remoteAddr = inet_from_sockaddr((struct sockaddr *)&addr);
  client->connected = 1;
  client->bound = 1;
  apply_socket_options(client);
  fill_socket_addresses(client);
  return so;
}

int64_t jc_serversocket_accept_raw(int64_t o) {
  return serversocket_accept_impl(o, 1);
}
int64_t jc_serversocket_accept_ready(int64_t o) {
  return serversocket_accept_impl(o, 0);
}
int64_t jc_serversocket_accept(int64_t o) {
  if (jc_class_of(o) != NULL && class_extends_name(jc_class_of(o), "javax/net/ssl/SSLServerSocket"))
    return jc_ssl_serversocket_accept(o);
  return jc_serversocket_accept_raw(o);
}
void jc_serversocket_close(int64_t o) {
  if (o == 0) return;
  jc_serversocket *s = *(jc_serversocket **)((char *)(intptr_t)o + 8);
  if (s == NULL || s->fd == INVALID_SOCKET) return;
  JC_SOCK_CLOSE(s->fd);
  s->fd = INVALID_SOCKET;
  s->closed = 1;
}
int32_t jc_serversocket_isClosed(int64_t o) { return srv_of(o)->closed; }
void jc_serversocket_setSoTimeout(int64_t o, int32_t millis) {
  jc_serversocket *s = srv_of(o);
  s->soTimeout = millis;
  if (s->fd != INVALID_SOCKET) apply_timeout(s->fd, millis);
}
int32_t jc_serversocket_getSoTimeout(int64_t o) { return srv_of(o)->soTimeout; }
void jc_serversocket_setReuseAddress(int64_t o, int32_t on) {
  jc_serversocket *s = srv_of(o);
  s->reuseAddr = on ? 1 : 0;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, s->reuseAddr);
}
int32_t jc_serversocket_getReuseAddress(int64_t o) {
  jc_serversocket *s = srv_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_REUSEADDR, 0) != 0;
  return s->reuseAddr != 0;
}
void jc_serversocket_setReceiveBufferSize(int64_t o, int32_t size) {
  jc_serversocket *s = srv_of(o);
  s->recvBuf = size;
  if (s->fd != INVALID_SOCKET) setsock_int(s->fd, SOL_SOCKET, SO_RCVBUF, size);
}
int32_t jc_serversocket_getReceiveBufferSize(int64_t o) {
  jc_serversocket *s = srv_of(o);
  if (s->fd != INVALID_SOCKET) return getsock_int(s->fd, SOL_SOCKET, SO_RCVBUF, 0);
  return s->recvBuf > 0 ? s->recvBuf : 0;
}
#define SERVERSOCKET_OPT_MASK ((1 << 3) | (1 << 4) | (1 << 5))

int64_t jc_serversocket_setOption(int64_t o, int64_t opt, int64_t val) {
  jc_serversocket *s = srv_of(o);
  int32_t id = jc_sockopt_id(opt);
  if ((SERVERSOCKET_OPT_MASK & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return o;
  }
  switch (id) {
    case 4: jc_serversocket_setReuseAddress(o, val != 0 && jc_unbox(val)); break;
    case 3: jc_serversocket_setReceiveBufferSize(o, (int32_t)jc_unbox(val)); break;
    case 5:
      s->reusePort = val != 0 && jc_unbox(val);
      if (s->fd != INVALID_SOCKET) {
#ifdef SO_REUSEPORT
        setsock_int(s->fd, SOL_SOCKET, SO_REUSEPORT, s->reusePort);
#endif
      }
      break;
    default: break;
  }
  return o;
}
int64_t jc_serversocket_getOption(int64_t o, int64_t opt) {
  jc_serversocket *s = srv_of(o);
  int32_t id = jc_sockopt_id(opt);
  if ((SERVERSOCKET_OPT_MASK & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return 0;
  }
  if (s->fd != INVALID_SOCKET) return jc_sockopt_get_fd((int64_t)(intptr_t)s->fd, id);
  jc_class *boolc = jc_class_for_name("java/lang/Boolean");
  jc_class *intc = jc_class_for_name("java/lang/Integer");
  switch (id) {
    case 4: return jc_box(boolc, s->reuseAddr != 0);
    case 3:
      return s->recvBuf > 0 ? jc_box(intc, s->recvBuf)
                            : sockopt_query_default(id, SOCK_STREAM);
    case 5: return jc_box(boolc, s->reusePort != 0);
    default: break;
  }
  return jc_box(intc, 0);
}
int64_t jc_serversocket_supportedOptions(int64_t o) {
  (void)o;
  return jc_sockopt_supported_items(SERVERSOCKET_OPT_MASK);
}

/* ----------------------------------------------------------- UDP datagrams */

static void dgram_init_common(int64_t o, int32_t family, const unsigned char *bindBytes,
                              int32_t port, int32_t explicitBind) {
  if (o == 0) jc_throw_null();
  jc_class *oc = jc_class_of(o);
  int is_mcast = oc != NULL && strcmp(oc->name, "java/net/MulticastSocket") == 0;
  jc_dgram *d = (jc_dgram *)GC_MALLOC(sizeof(jc_dgram));
  memset(d, 0, sizeof *d);
  d->fd = socket(family == 4 ? AF_INET : AF_INET6, SOCK_DGRAM, 0);
  d->family = family;
  d->port = port;
  d->reuseAddr = is_mcast ? 1 : 0;
  d->broadcast = 1;
  d->sndBuf = -1;
  d->rcvBuf = -1;
  d->ttl = 1;
  d->mcastIfIndex = 0;
  d->mcastIfAddr = 0;
  if (d->fd == INVALID_SOCKET) {
    jc_class *k = jc_class_for_name("java/net/SocketException");
    jc_throw_class(k, "cannot create datagram socket");
    return;
  }
  if (d->reuseAddr) setsock_int(d->fd, SOL_SOCKET, SO_REUSEADDR, 1);
  unsigned char zero[16] = {0};
  if (bindBytes == NULL) bindBytes = zero;
  if (explicitBind || port != 0) {
    struct sockaddr_storage sa;
    socklen_t sl = make_sockaddr(family, bindBytes, port, 0, &sa);
    if (bind(d->fd, (struct sockaddr *)&sa, sl) != 0) {
      JC_SOCK_CLOSE(d->fd);
      jc_class *k = jc_class_for_name("java/net/BindException");
      jc_throw_class(k, "cannot bind datagram socket");
      return;
    }
    d->bound = 1;
  }
  if (d->bound) {
    struct sockaddr_storage local;
    socklen_t sl = sizeof local;
    if (getsockname(d->fd, (struct sockaddr *)&local, &sl) == 0) {
      d->port = sockaddr_port((struct sockaddr *)&local);
      d->localAddr = inet_from_sockaddr((struct sockaddr *)&local);
    }
  }
  *(jc_dgram **)((char *)(intptr_t)o + 8) = d;
}

void jc_dgram_init(int64_t o, int32_t port) {
  unsigned char z[4] = {0, 0, 0, 0};
  dgram_init_common(o, 4, z, port, 1);
}

void jc_dgram_init_addr(int64_t o, int32_t port, int64_t inetObj) {
  if (inetObj == 0) { jc_dgram_init(o, port); return; }
  unsigned char b[16];
  int32_t len = jc_inet_bytes(inetObj, b);
  int fam = len == 4 ? 4 : 6;
  dgram_init_common(o, fam, b, port, 1);
}

void jc_dgram_init_sockaddr(int64_t o, int64_t sockaddr) {
  if (sockaddr == 0) { jc_dgram_init(o, 0); return; }
  jc_class *k = jc_class_of(sockaddr);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "unsupported address");
    return;
  }
  int32_t port = jc_isaddr_getPort(sockaddr);
  int64_t inet = jc_isaddr_getAddress(sockaddr);
  if (inet == 0) {
    jc_dgram_init(o, port);
    return;
  }
  jc_dgram_init_addr(o, port, inet);
}

int32_t jc_dgram_getLocalPort(int64_t o) { return dgram_of(o)->port; }
int64_t jc_dgram_getLocalAddress(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->localAddr != 0) return d->localAddr;
  if (d->family == 6) {
    unsigned char z[16] = {0};
    return jc_inet_make_bytes(6, z, 16, NULL);
  }
  unsigned char z[4] = {0,0,0,0};
  return jc_inet_make_bytes(4, z, 4, NULL);
}
void jc_dgram_close(int64_t o) {
  if (o == 0) return;
  jc_dgram *d = *(jc_dgram **)((char *)(intptr_t)o + 8);
  if (d == NULL) return;
  if (!d->closed) {
    JC_SOCK_CLOSE(d->fd);
    d->fd = INVALID_SOCKET;
    d->closed = 1;
  }
}
int32_t jc_dgram_isClosed(int64_t o) { return dgram_of(o)->closed; }
int32_t jc_dgram_isBound(int64_t o) { return dgram_of(o)->bound; }
int32_t jc_dgram_isConnected(int64_t o) { return dgram_of(o)->connected; }
void jc_dgram_setSoTimeout(int64_t o, int32_t millis) {
  jc_dgram *d = dgram_of(o);
  d->soTimeout = millis;
  if (d->fd != INVALID_SOCKET) apply_timeout(d->fd, millis);
}
int32_t jc_dgram_getSoTimeout(int64_t o) { return dgram_of(o)->soTimeout; }

void jc_dgram_setReuseAddress(int64_t o, int32_t on) {
  jc_dgram *d = dgram_of(o);
  d->reuseAddr = on ? 1 : 0;
  if (d->fd != INVALID_SOCKET) setsock_int(d->fd, SOL_SOCKET, SO_REUSEADDR, d->reuseAddr);
}
int32_t jc_dgram_getReuseAddress(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd != INVALID_SOCKET) return getsock_int(d->fd, SOL_SOCKET, SO_REUSEADDR, 0) != 0;
  return d->reuseAddr != 0;
}
void jc_dgram_setBroadcast(int64_t o, int32_t on) {
  jc_dgram *d = dgram_of(o);
  d->broadcast = on ? 1 : 0;
  if (d->fd != INVALID_SOCKET) setsock_int(d->fd, SOL_SOCKET, SO_BROADCAST, d->broadcast);
}
int32_t jc_dgram_getBroadcast(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd != INVALID_SOCKET) return getsock_int(d->fd, SOL_SOCKET, SO_BROADCAST, 0) != 0;
  return d->broadcast != 0;
}
void jc_dgram_setSendBufferSize(int64_t o, int32_t size) {
  jc_dgram *d = dgram_of(o);
  d->sndBuf = size;
  if (d->fd != INVALID_SOCKET) setsock_int(d->fd, SOL_SOCKET, SO_SNDBUF, size);
}
int32_t jc_dgram_getSendBufferSize(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd != INVALID_SOCKET) return getsock_int(d->fd, SOL_SOCKET, SO_SNDBUF, 0);
  return d->sndBuf > 0 ? d->sndBuf : 0;
}
void jc_dgram_setReceiveBufferSize(int64_t o, int32_t size) {
  jc_dgram *d = dgram_of(o);
  d->rcvBuf = size;
  if (d->fd != INVALID_SOCKET) setsock_int(d->fd, SOL_SOCKET, SO_RCVBUF, size);
}
int32_t jc_dgram_getReceiveBufferSize(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd != INVALID_SOCKET) return getsock_int(d->fd, SOL_SOCKET, SO_RCVBUF, 0);
  return d->rcvBuf > 0 ? d->rcvBuf : 0;
}
void jc_dgram_setTrafficClass(int64_t o, int32_t tc) {
  jc_dgram *d = dgram_of(o);
  d->traffic = tc;
  if (d->fd != INVALID_SOCKET) setsock_int(d->fd, IPPROTO_IP, IP_TOS, tc);
}
int32_t jc_dgram_getTrafficClass(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd != INVALID_SOCKET) return getsock_int(d->fd, IPPROTO_IP, IP_TOS, 0);
  return d->traffic;
}

void jc_dgram_connect_inet(int64_t o, int64_t inetObj, int32_t port) {
  jc_dgram *d = dgram_of(o);
  if (inetObj == 0) jc_throw_null();
  unsigned char b[16];
  int32_t len = jc_inet_bytes(inetObj, b);
  int fam = len == 4 ? 4 : 6;
  if (fam != d->family) {
    if (d->bound) {
      /* Recreate family when possible, preserving port. */
      int32_t oldPort = d->port;
      JC_SOCK_CLOSE(d->fd);
      d->fd = socket(fam == 4 ? AF_INET : AF_INET6, SOCK_DGRAM, 0);
      d->family = fam;
      d->port = oldPort;
      d->bound = 0;
      d->localAddr = 0;
      if (d->reuseAddr) setsock_int(d->fd, SOL_SOCKET, SO_REUSEADDR, 1);
      struct sockaddr_storage bs;
      unsigned char zb[16] = {0};
      socklen_t bl = make_sockaddr(fam, zb, oldPort, 0, &bs);
      if (bind(d->fd, (struct sockaddr *)&bs, bl) == 0) d->bound = 1;
    } else {
      d->fd = socket(fam == 4 ? AF_INET : AF_INET6, SOCK_DGRAM, 0);
      d->family = fam;
    }
  }
  struct sockaddr_storage ss;
  socklen_t sl = make_sockaddr(fam, b, port, fam == 6 ? jc_inet_getScopeId(inetObj) : 0, &ss);
  if (connect(d->fd, (struct sockaddr *)&ss, sl) != 0) throw_io("connect failed");
  d->connected = 1;
  d->remoteAddr = inetObj;
  d->remotePort = port;
}

void jc_dgram_connect_sockaddr(int64_t o, int64_t sockaddr) {
  if (sockaddr == 0) jc_throw_null();
  jc_class *k = jc_class_of(sockaddr);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "unsupported address");
    return;
  }
  int64_t inet = jc_isaddr_getAddress(sockaddr);
  if (inet == 0) inet = jc_inet_getByName(jc_isaddr_getHostString(sockaddr));
  jc_dgram_connect_inet(o, inet, jc_isaddr_getPort(sockaddr));
}
void jc_dgram_disconnect(int64_t o) {
  jc_dgram *d = dgram_of(o);
  d->connected = 0;
  d->remoteAddr = 0;
  d->remotePort = 0;
#ifndef _WIN32
  struct sockaddr_storage ss;
  memset(&ss, 0, sizeof ss);
  if (d->family == 4) ((struct sockaddr_in *)&ss)->sin_family = AF_UNSPEC;
  else ((struct sockaddr_in6 *)&ss)->sin6_family = AF_UNSPEC;
  connect(d->fd, (struct sockaddr *)&ss, sizeof(struct sockaddr));
#endif
}
int64_t jc_dgram_getInetAddress(int64_t o) { return dgram_of(o)->remoteAddr; }
int32_t jc_dgram_getPort(int64_t o) { return dgram_of(o)->remotePort; }
int64_t jc_dgram_getRemoteSocketAddress(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (!d->connected || d->remoteAddr == 0) return 0;
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_isaddr_init_inet((int64_t)(intptr_t)obj, d->remoteAddr, d->remotePort);
  return (int64_t)(intptr_t)obj;
}
int64_t jc_dgram_getLocalSocketAddress(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (!d->bound) return 0;
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_isaddr_init_inet((int64_t)(intptr_t)obj, jc_dgram_getLocalAddress(o), d->port);
  return (int64_t)(intptr_t)obj;
}

#define DGRAM_OPT_MASK ((1 << 0) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) | \
                        (1 << 7) | (1 << 8) | (1 << 9) | (1 << 10))

int64_t jc_dgram_setOption(int64_t o, int64_t opt, int64_t val) {
  jc_dgram *d = dgram_of(o);
  int32_t id = jc_sockopt_id(opt);
  if ((DGRAM_OPT_MASK & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return o;
  }
  if (sockopt_is_bool(id)) {
    int on = val != 0 && jc_unbox(val) != 0;
    switch (id) {
      case 0: jc_dgram_setBroadcast(o, on); break;
      case 4: jc_dgram_setReuseAddress(o, on); break;
      case 10: {
        int v = on ? 1 : 0;
        if (d->family == 6) setsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, v);
        else setsock_int(d->fd, IPPROTO_IP, IP_MULTICAST_LOOP, v);
        break;
      }
      default: if (d->fd != INVALID_SOCKET) jc_sockopt_set_fd((int64_t)(intptr_t)d->fd, id, val); break;
    }
    return o;
  }
  switch (id) {
    case 2: jc_dgram_setSendBufferSize(o, (int32_t)jc_unbox(val)); break;
    case 3: jc_dgram_setReceiveBufferSize(o, (int32_t)jc_unbox(val)); break;
    case 7: jc_dgram_setTrafficClass(o, (int32_t)jc_unbox(val)); break;
    case 8:
      if (val != 0) {
        d->mcastIfIndex = jc_ni_getIndex(val);
      }
      if (d->fd != INVALID_SOCKET) jc_sockopt_set_fd((int64_t)(intptr_t)d->fd, id, val);
      break;
    case 9: {
      int v = val != 0 ? (int)jc_unbox(val) : 0;
      d->ttl = v;
      if (d->fd != INVALID_SOCKET) jc_sockopt_set_fd((int64_t)(intptr_t)d->fd, id, val);
      break;
    }
    default: if (d->fd != INVALID_SOCKET) jc_sockopt_set_fd((int64_t)(intptr_t)d->fd, id, val); break;
  }
  return o;
}
int64_t jc_dgram_getOption(int64_t o, int64_t opt) {
  jc_dgram *d = dgram_of(o);
  int32_t id = jc_sockopt_id(opt);
  if ((DGRAM_OPT_MASK & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return 0;
  }
  if (d->fd != INVALID_SOCKET) return jc_sockopt_get_fd((int64_t)(intptr_t)d->fd, id);
  jc_class *boolc = jc_class_for_name("java/lang/Boolean");
  jc_class *intc = jc_class_for_name("java/lang/Integer");
  switch (id) {
    case 0: return jc_box(boolc, d->broadcast != 0);
    case 4: return jc_box(boolc, d->reuseAddr != 0);
    case 5: return jc_box(boolc, d->reusePort != 0);
    case 2: return jc_box(intc, d->sndBuf);
    case 3: return jc_box(intc, d->rcvBuf);
    case 9: return jc_box(intc, d->ttl);
    case 10: return jc_box(boolc, 0);
    default: return jc_box(intc, 0);
  }
}
int64_t jc_dgram_supportedOptions(int64_t o) {
  (void)o;
  return jc_sockopt_supported_items(DGRAM_OPT_MASK);
}

/* Multicast operations. */
static void dgram_ensure_family(jc_dgram *d, int fam) {
  if (fam == d->family || d->fd == INVALID_SOCKET) return;
  int32_t oldPort = d->port;
  JC_SOCK_CLOSE(d->fd);
  d->fd = socket(fam == 4 ? AF_INET : AF_INET6, SOCK_DGRAM, 0);
  d->family = fam;
  d->port = oldPort;
  d->bound = 0;
  d->localAddr = 0;
  if (d->reuseAddr) setsock_int(d->fd, SOL_SOCKET, SO_REUSEADDR, 1);
  if (d->fd != INVALID_SOCKET) {
    unsigned char z[16] = {0};
    struct sockaddr_storage bs;
    socklen_t bl = make_sockaddr(fam, z, oldPort, 0, &bs);
    if (bind(d->fd, (struct sockaddr *)&bs, bl) == 0) {
      d->bound = 1;
      struct sockaddr_storage local;
      socklen_t sl = sizeof local;
      if (getsockname(d->fd, (struct sockaddr *)&local, &sl) == 0) {
        d->port = sockaddr_port((struct sockaddr *)&local);
        d->localAddr = inet_from_sockaddr((struct sockaddr *)&local);
      }
    }
  }
  if (d->soTimeout > 0) apply_timeout(d->fd, d->soTimeout);
  if (d->broadcast) setsock_int(d->fd, SOL_SOCKET, SO_BROADCAST, 1);
  if (d->rcvBuf > 0) setsock_int(d->fd, SOL_SOCKET, SO_RCVBUF, d->rcvBuf);
  if (d->sndBuf > 0) setsock_int(d->fd, SOL_SOCKET, SO_SNDBUF, d->sndBuf);
}

static void multicast_membership(int64_t o, int64_t groupObj, int64_t netIf, int join) {
  jc_dgram *d = dgram_of(o);
  if (groupObj == 0) jc_throw_null();
  unsigned char gb[16];
  int32_t len = jc_inet_bytes(groupObj, gb);
  int fam = len == 4 ? 4 : 6;
  if (!jc_inet_isMulticast(groupObj)) {
    throw_named("java/io/IOException", "not a multicast address");
    return;
  }
  dgram_ensure_family(d, fam);
  if (d->fd == INVALID_SOCKET) throw_io("socket closed");
  if (fam == 4) {
    struct ip_mreq mreq;
    memset(&mreq, 0, sizeof mreq);
    memcpy(&mreq.imr_multiaddr, gb, 4);
    if (netIf != 0) {
      unsigned char ip[4] = {0, 0, 0, 0};
      jc_ni_ipv4(netIf, ip);
      memcpy(&mreq.imr_interface, ip, 4);
    } else if (d->mcastIfAddr != 0) {
      unsigned char ip[4] = {0, 0, 0, 0};
      jc_inet_bytes(d->mcastIfAddr, ip);
      memcpy(&mreq.imr_interface, ip, 4);
    } else {
      mreq.imr_interface.s_addr = htonl(INADDR_ANY);
    }
    int opt = join ? IP_ADD_MEMBERSHIP : IP_DROP_MEMBERSHIP;
    if (setsockopt(d->fd, IPPROTO_IP, opt, (const char *)&mreq, sizeof mreq) != 0) {
      throw_io(join ? "join group failed" : "leave group failed");
    }
  } else {
    struct ipv6_mreq mreq6;
    memset(&mreq6, 0, sizeof mreq6);
    memcpy(&mreq6.ipv6mr_multiaddr, gb, 16);
    int idx = 0;
    if (netIf != 0) idx = jc_ni_getIndex(netIf);
    else if (d->mcastIfIndex > 0) idx = d->mcastIfIndex;
    mreq6.ipv6mr_interface = (unsigned)idx;
    int opt = join ? IPV6_JOIN_GROUP : IPV6_LEAVE_GROUP;
    if (setsockopt(d->fd, IPPROTO_IPV6, opt, (const char *)&mreq6, sizeof mreq6) != 0) {
      throw_io(join ? "join group failed" : "leave group failed");
    }
  }
}

void jc_dgram_joinGroup_inet(int64_t o, int64_t group) {
  multicast_membership(o, group, 0, 1);
}
void jc_dgram_leaveGroup_inet(int64_t o, int64_t group) {
  multicast_membership(o, group, 0, 0);
}
void jc_dgram_joinGroup(int64_t o, int64_t sockaddr, int64_t netIf) {
  if (sockaddr == 0) jc_throw_null();
  jc_class *k = jc_class_of(sockaddr);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "unsupported address");
    return;
  }
  int64_t inet = jc_isaddr_getAddress(sockaddr);
  if (inet == 0) inet = jc_inet_getByName(jc_isaddr_getHostString(sockaddr));
  multicast_membership(o, inet, netIf, 1);
}
void jc_dgram_leaveGroup(int64_t o, int64_t sockaddr, int64_t netIf) {
  if (sockaddr == 0) jc_throw_null();
  jc_class *k = jc_class_of(sockaddr);
  if (k == NULL || strcmp(k->name, "java/net/InetSocketAddress") != 0) {
    throw_named("java/lang/IllegalArgumentException", "unsupported address");
    return;
  }
  int64_t inet = jc_isaddr_getAddress(sockaddr);
  if (inet == 0) inet = jc_inet_getByName(jc_isaddr_getHostString(sockaddr));
  multicast_membership(o, inet, netIf, 0);
}

void jc_dgram_setTimeToLive(int64_t o, int32_t ttl) {
  jc_dgram *d = dgram_of(o);
  if (ttl < 0 || ttl > 255) throw_named("java/lang/IllegalArgumentException", "ttl out of range");
  d->ttl = ttl;
  if (d->fd == INVALID_SOCKET) return;
  if (d->family == 6) setsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, ttl);
  else setsock_int(d->fd, IPPROTO_IP, IP_MULTICAST_TTL, ttl);
}
int32_t jc_dgram_getTimeToLive(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd == INVALID_SOCKET) return d->ttl;
  if (d->family == 6) return getsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_HOPS, d->ttl);
  return getsock_int(d->fd, IPPROTO_IP, IP_MULTICAST_TTL, d->ttl);
}
void jc_dgram_setInterface(int64_t o, int64_t inetObj) {
  jc_dgram *d = dgram_of(o);
  if (inetObj == 0) jc_throw_null();
  d->mcastIfAddr = inetObj;
  if (d->fd == INVALID_SOCKET) return;
  if (d->family == 6) {
    int idx = 0;
#ifndef _WIN32
    if (d->mcastIfIndex > 0) idx = d->mcastIfIndex;
#endif
    setsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_IF, idx);
  } else {
    unsigned char b[4];
    jc_inet_bytes(inetObj, b);
    struct in_addr in;
    memcpy(&in, b, 4);
    setsockopt(d->fd, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&in, sizeof in);
  }
}
int64_t jc_dgram_getInterface(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->mcastIfAddr != 0) return d->mcastIfAddr;
  if (d->fd != INVALID_SOCKET && d->family == 4) {
    struct in_addr in;
    socklen_t sl = (socklen_t)sizeof in;
    if (getsockopt(d->fd, IPPROTO_IP, IP_MULTICAST_IF, (char *)&in, &sl) == 0) {
      return jc_inet_make_bytes(4, (unsigned char *)&in, 4, NULL);
    }
  }
  unsigned char z[16] = {0};
  return jc_inet_make_bytes(d->family == 6 ? 6 : 4, z, d->family == 6 ? 16 : 4, NULL);
}
void jc_dgram_setNetworkInterface(int64_t o, int64_t ni) {
  jc_dgram *d = dgram_of(o);
  if (ni == 0) return;
  d->mcastIfIndex = jc_ni_getIndex(ni);
  unsigned char ip[4] = {0, 0, 0, 0};
  if (jc_ni_ipv4(ni, ip) != 0) {
    d->mcastIfAddr = jc_inet_make_bytes(4, ip, 4, NULL);
  }
  if (d->fd == INVALID_SOCKET) return;
  if (d->family == 6) {
    setsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_IF, d->mcastIfIndex);
  } else {
    struct in_addr in;
    memcpy(&in, ip, 4);
    setsockopt(d->fd, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&in, sizeof in);
  }
}
int64_t jc_dgram_getNetworkInterface(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->mcastIfIndex > 0) {
    int64_t ni = jc_ni_getByIndex(d->mcastIfIndex);
    if (ni != 0) return ni;
  }
  if (d->mcastIfAddr != 0) {
    int64_t ni = jc_ni_getByInetAddress(d->mcastIfAddr);
    if (ni != 0) return ni;
  }
  return jc_ni_placeholder();
}
void jc_dgram_setLoopbackMode(int64_t o, int32_t disable) {
  jc_dgram *d = dgram_of(o);
  int v = disable ? 0 : 1;
  if (d->fd == INVALID_SOCKET) return;
  if (d->family == 6) setsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, v);
  else setsock_int(d->fd, IPPROTO_IP, IP_MULTICAST_LOOP, v);
}
int32_t jc_dgram_getLoopbackMode(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (d->fd == INVALID_SOCKET) return 0;
  int v = d->family == 6 ? getsock_int(d->fd, IPPROTO_IPV6, IPV6_MULTICAST_LOOP, 1)
                         : getsock_int(d->fd, IPPROTO_IP, IP_MULTICAST_LOOP, 1);
  return v == 0;
}

void jc_dgram_send(int64_t o, int64_t pkt);
void jc_dgram_send_ttl(int64_t o, int64_t pkt, int32_t ttl) {
  int32_t old = jc_dgram_getTimeToLive(o);
  jc_dgram_setTimeToLive(o, ttl);
  jc_dgram_send(o, pkt);
  jc_dgram_setTimeToLive(o, old);
}

static void pkt_store(int64_t o, int64_t data, int32_t off, int32_t len,
                      int64_t addr, int32_t port) {
  if (o == 0) jc_throw_null();
  jc_packet *p = (jc_packet *)GC_MALLOC(sizeof(jc_packet));
  p->data = data;
  p->off = off;
  p->len = len;
  p->addr = addr;
  p->port = port;
  *(jc_packet **)((char *)(intptr_t)o + 8) = p;
}

void jc_packet_init(int64_t o, int64_t data, int32_t len) { pkt_store(o, data, 0, len, 0, -1); }
void jc_packet_init_off(int64_t o, int64_t data, int32_t off, int32_t len) {
  pkt_store(o, data, off, len, 0, -1);
}
void jc_packet_init_addr(int64_t o, int64_t data, int32_t len, int64_t addr, int32_t port) {
  pkt_store(o, data, 0, len, addr, port);
}
void jc_packet_init_addr_off(int64_t o, int64_t data, int32_t off, int32_t len,
                             int64_t addr, int32_t port) {
  pkt_store(o, data, off, len, addr, port);
}
int64_t jc_packet_getData(int64_t o) { return pkt_of(o)->data; }
int32_t jc_packet_getLength(int64_t o) { return pkt_of(o)->len; }
int32_t jc_packet_getOffset(int64_t o) { return pkt_of(o)->off; }
int64_t jc_packet_getAddress(int64_t o) { return pkt_of(o)->addr; }
int32_t jc_packet_getPort(int64_t o) { return pkt_of(o)->port; }
void jc_packet_setData(int64_t o, int64_t data) { pkt_of(o)->data = data; }
void jc_packet_setLength(int64_t o, int32_t len) { pkt_of(o)->len = len; }
void jc_packet_setPort(int64_t o, int32_t port) { pkt_of(o)->port = port; }
void jc_packet_setAddress(int64_t o, int64_t addr) { pkt_of(o)->addr = addr; }

void jc_dgram_send(int64_t o, int64_t pkt) {
  jc_dgram *d = dgram_of(o);
  jc_packet *p = pkt_of(pkt);
  if (p->data == 0) jc_throw_null();
  jc_array *a = A(p->data);
  int32_t off = p->off < 0 ? 0 : p->off;
  int32_t len = p->len;
  if (off + len > a->length) len = a->length - off;
  if (len < 0) len = 0;
  if (p->addr == 0) {
    if (d->connected) {
      if (send(d->fd, (const char *)a->data + off, len, 0) < 0) throw_io("datagram send failed");
      return;
    }
    throw_named("java/lang/IllegalArgumentException", "no target address");
    return;
  }
  unsigned char b[16];
  int32_t blen = jc_inet_bytes(p->addr, b);
  int fam = blen == 4 ? 4 : 6;
  if (fam != d->family) {
    if (d->connected) throw_io("address family mismatch");
    dgram_ensure_family(d, fam);
  }
  struct sockaddr_storage sa;
  socklen_t sl = make_sockaddr(fam, b, p->port, fam == 6 ? jc_inet_getScopeId(p->addr) : 0, &sa);
  if (sendto(d->fd, (const char *)a->data + off, len, 0, (struct sockaddr *)&sa, sl) < 0) {
    throw_io("datagram send failed");
  }
}

void jc_dgram_receive(int64_t o, int64_t pkt) {
  jc_dgram *d = dgram_of(o);
  jc_packet *p = pkt_of(pkt);
  if (p->data == 0) jc_throw_null();
  jc_array *a = A(p->data);
  int32_t off = p->off < 0 ? 0 : p->off;
  int32_t len = p->len;
  if (off + len > a->length) len = a->length - off;
  if (len < 0) len = 0;
  int32_t ready = jc_thread_wait_readable((int64_t)(intptr_t)d->fd);
  if (ready == 0) {
    jc_class *k = jc_class_for_name("java/net/SocketTimeoutException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "datagram receive timed out");
    return;
  }
  struct sockaddr_storage src;
  socklen_t sl = sizeof src;
  ssize_t n = recvfrom(d->fd, (char *)a->data + off, len, 0, (struct sockaddr *)&src, &sl);
  if (n < 0) {
    jc_class *k = jc_class_for_name("java/net/SocketTimeoutException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "datagram receive timed out");
    return;
  }
  p->len = (int32_t)n;
  p->addr = inet_from_sockaddr((struct sockaddr *)&src);
  p->port = sockaddr_port((struct sockaddr *)&src);
}
