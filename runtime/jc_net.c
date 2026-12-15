/* java.net sockets for jc compiled programs. */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define JC_SOCK_CLOSE closesocket
typedef SOCKET jc_sock;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#define JC_SOCK_CLOSE close
#define INVALID_SOCKET (-1)
typedef int jc_sock;
#endif

typedef struct jc_socket {
  jc_sock fd;
  int32_t closed;
  int32_t port;
  int64_t in;
  int64_t out;
} jc_socket;

typedef struct jc_serversocket {
  jc_sock fd;
  int32_t closed;
  int32_t port;
} jc_serversocket;

static jc_socket *sock_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_socket *s = *(jc_socket **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static jc_serversocket *srv_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_serversocket *s = *(jc_serversocket **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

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

static void throw_net(const char *msg) {
  jc_class *k = jc_class_for_name("java/net/ConnectException");
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

int64_t jc_socket_new(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/Socket"));
  jc_socket *s = (jc_socket *)GC_MALLOC(sizeof(jc_socket));
  memset(s, 0, sizeof *s);
  s->fd = INVALID_SOCKET;
  *(jc_socket **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

/* init structs: a freshly allocated Java object starts with a null slot. */
static jc_socket *sock_ensure(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_socket **slot = (jc_socket **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jc_socket *s = (jc_socket *)GC_MALLOC(sizeof(jc_socket));
    memset(s, 0, sizeof *s);
    s->fd = INVALID_SOCKET;
    *slot = s;
  }
  return *slot;
}

static jc_serversocket *srv_ensure(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_serversocket **slot = (jc_serversocket **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jc_serversocket *s = (jc_serversocket *)GC_MALLOC(sizeof(jc_serversocket));
    memset(s, 0, sizeof *s);
    s->fd = INVALID_SOCKET;
    *slot = s;
  }
  return *slot;
}

void jc_socket_init_host(int64_t o, int64_t host, int32_t port) {
  if (o == 0 || host == 0) jc_throw_null();
  jc_socket *s = sock_ensure(o);
  char *h = to_utf8(host);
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
    throw_net(msg);
    return;
  }
  jc_sock fd = INVALID_SOCKET;
  for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
    fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (fd == INVALID_SOCKET) continue;
    if (connect(fd, ai->ai_addr, (int)ai->ai_addrlen) == 0) break;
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
}

int32_t jc_socket_getPort(int64_t o) { return sock_of(o)->port; }

/* jc_net_connect opens a TCP connection; returns fd or -1. */
int jc_net_connect(const char *host, int port) {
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
  return (int)fd;
}

/* jc_net_resolve fills buf with the numeric form of host, or returns 0. */
int32_t jc_net_resolve(const char *host, char *buf, int32_t len) {
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = NULL;
  if (getaddrinfo(host, NULL, &hints, &res) != 0 || res == NULL) return 0;
  int ok = 0;
  if (getnameinfo(res->ai_addr, (socklen_t)res->ai_addrlen, buf, (socklen_t)len, NULL, 0,
                  NI_NUMERICHOST) == 0) {
    ok = 1;
  }
  freeaddrinfo(res);
  return ok;
}

int32_t jc_net_set_timeout(int fd, int32_t millis) {
#ifdef _WIN32
  DWORD tv = (DWORD)millis;
  return setsockopt((SOCKET)fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv) == 0;
#else
  struct timeval tv;
  tv.tv_sec = millis / 1000;
  tv.tv_usec = (millis % 1000) * 1000;
  return setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) == 0;
#endif
}

void jc_net_close_fd(int32_t fd) {
  if (fd >= 0) JC_SOCK_CLOSE((jc_sock)fd);
}

int64_t jc_socket_getInputStream(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) throw_net("socket closed");
  if (s->in == 0) {
    int fd = (int)s->fd;
#ifdef _WIN32
    SOCKET dupfd = WSADuplicateSocket ? (SOCKET)fd : (SOCKET)fd;
    (void)dupfd;
    FILE *f = _fdopen(fd, "rb");
#else
    int d = dup(fd);
    if (d < 0) throw_net("cannot duplicate socket");
    FILE *f = fdopen(d, "rb");
#endif
    if (f == NULL) throw_net("cannot open socket input");
    s->in = jc_stream_from_file(f, 1);
  }
  return s->in;
}

int64_t jc_socket_getOutputStream(int64_t o) {
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) throw_net("socket closed");
  if (s->out == 0) {
    int fd = (int)s->fd;
#ifdef _WIN32
    FILE *f = _fdopen(fd, "wb");
#else
    int d = dup(fd);
    if (d < 0) throw_net("cannot duplicate socket");
    FILE *f = fdopen(d, "wb");
#endif
    if (f == NULL) throw_net("cannot open socket output");
    s->out = jc_stream_from_file(f, 1);
  }
  return s->out;
}

void jc_socket_setSoTimeout(int64_t o, int32_t millis) {
  jc_socket *s = sock_of(o);
  if (s->fd == INVALID_SOCKET) return;
#ifdef _WIN32
  DWORD tv = (DWORD)millis;
  setsockopt(s->fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
#else
  struct timeval tv;
  tv.tv_sec = millis / 1000;
  tv.tv_usec = (millis % 1000) * 1000;
  setsockopt(s->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
}

void jc_socket_close(int64_t o) {
  if (o == 0) return;
  jc_socket *s = *(jc_socket **)((char *)(intptr_t)o + 8);
  if (s == NULL || s->fd == INVALID_SOCKET) return;
  JC_SOCK_CLOSE(s->fd);
  s->fd = INVALID_SOCKET;
  s->closed = 1;
}

int32_t jc_socket_isClosed(int64_t o) { return sock_of(o)->closed; }

int64_t jc_serversocket_new(void) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/net/ServerSocket"));
  jc_serversocket *s = (jc_serversocket *)GC_MALLOC(sizeof(jc_serversocket));
  memset(s, 0, sizeof *s);
  s->fd = INVALID_SOCKET;
  *(jc_serversocket **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

void jc_serversocket_init(int64_t o, int32_t port, int32_t backlog) {
  if (o == 0) jc_throw_null();
  jc_serversocket *s = srv_ensure(o);
  jc_sock fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd == INVALID_SOCKET) {
    throw_net("cannot create server socket");
    return;
  }
  int one = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons((unsigned short)port);
  if (bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
    JC_SOCK_CLOSE(fd);
    throw_net("address already in use");
    return;
  }
  if (listen(fd, backlog > 0 ? backlog : 64) != 0) {
    JC_SOCK_CLOSE(fd);
    throw_net("cannot listen");
    return;
  }
  socklen_t alen = sizeof addr;
  if (getsockname(fd, (struct sockaddr *)&addr, &alen) == 0) {
    port = ntohs(addr.sin_port);
  }
  s->fd = fd;
  s->port = port;
}

int32_t jc_serversocket_getLocalPort(int64_t o) { return srv_of(o)->port; }

int64_t jc_serversocket_accept(int64_t o) {
  jc_serversocket *s = srv_of(o);
  if (s->fd == INVALID_SOCKET) {
    throw_net("server socket closed");
    return 0;
  }
  int32_t ready = jc_thread_wait_readable((int32_t)s->fd);
  if (ready == 0) {
    jc_class *k = jc_class_for_name("java/net/SocketTimeoutException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "Accept timed out");
    return 0;
  }
  struct sockaddr_in addr;
  socklen_t alen = sizeof addr;
  jc_sock fd = accept(s->fd, (struct sockaddr *)&addr, &alen);
  if (fd == INVALID_SOCKET) {
    throw_net("accept failed");
    return 0;
  }
  int64_t so = jc_socket_new();
  jc_socket *client = sock_of(so);
  client->fd = fd;
  client->port = ntohs(addr.sin_port);
  return so;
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
  if (s->fd == INVALID_SOCKET) return;
#ifdef _WIN32
  DWORD tv = (DWORD)millis;
  setsockopt(s->fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
#else
  struct timeval tv;
  tv.tv_sec = millis / 1000;
  tv.tv_usec = (millis % 1000) * 1000;
  setsockopt(s->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
}

void jc_net_init(void) {
#ifdef _WIN32
  static int done;
  if (!done) {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    done = 1;
  }
#endif
}

/* --------------------------------------------------------- UDP datagrams */

typedef struct jc_dgram {
  jc_sock fd;
  int32_t closed;
  int32_t port;
} jc_dgram;

typedef struct jc_packet {
  int64_t data; /* byte[] */
  int32_t off;
  int32_t len;
  int64_t addr; /* InetAddress or 0 */
  int32_t port;
} jc_packet;

static jc_dgram *dgram_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_dgram *d = *(jc_dgram **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static jc_packet *pkt_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_packet *p = *(jc_packet **)((char *)(intptr_t)o + 8);
  if (p == NULL) jc_throw_null();
  return p;
}

static void dgram_sockaddr(const char *host, int32_t port, struct sockaddr_in *sa) {
  memset(sa, 0, sizeof *sa);
  sa->sin_family = AF_INET;
  sa->sin_port = htons((uint16_t)port);
  char numeric[256];
  if (host != NULL && jc_net_resolve(host, numeric, (int32_t)sizeof numeric)) {
    sa->sin_addr.s_addr = inet_addr(numeric);
  } else {
    sa->sin_addr.s_addr = htonl(INADDR_ANY);
  }
}

void jc_dgram_init(int64_t o, int32_t port) {
  if (o == 0) jc_throw_null();
  jc_dgram *d = (jc_dgram *)GC_MALLOC(sizeof(jc_dgram));
  d->fd = socket(AF_INET, SOCK_DGRAM, 0);
  d->closed = 0;
  d->port = port;
  if (d->fd == INVALID_SOCKET) {
    jc_class *k = jc_class_for_name("java/net/SocketException");
    jc_throw_class(k, "cannot create datagram socket");
  }
  struct sockaddr_in sa;
  dgram_sockaddr(NULL, port, &sa);
  if (bind(d->fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
    jc_class *k = jc_class_for_name("java/net/BindException");
    jc_throw_class(k, "cannot bind datagram socket");
  }
  struct sockaddr_in local;
  socklen_t sl = (socklen_t)sizeof local;
  if (getsockname(d->fd, (struct sockaddr *)&local, &sl) == 0) {
    d->port = ntohs(local.sin_port);
  }
  *(jc_dgram **)((char *)(intptr_t)o + 8) = d;
}

int32_t jc_dgram_getLocalPort(int64_t o) { return dgram_of(o)->port; }

void jc_dgram_close(int64_t o) {
  jc_dgram *d = dgram_of(o);
  if (!d->closed) {
    JC_SOCK_CLOSE(d->fd);
    d->closed = 1;
  }
}

void jc_dgram_setSoTimeout(int64_t o, int32_t millis) {
  jc_dgram *d = dgram_of(o);
#ifdef _WIN32
  DWORD tv = (DWORD)millis;
  setsockopt(d->fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
#else
  struct timeval tv;
  tv.tv_sec = millis / 1000;
  tv.tv_usec = (millis % 1000) * 1000;
  setsockopt(d->fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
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

void jc_packet_init(int64_t o, int64_t data, int32_t len) {
  pkt_store(o, data, 0, len, 0, -1);
}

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
  jc_array *a = (jc_array *)(intptr_t)p->data;
  int32_t off = p->off < 0 ? 0 : p->off;
  int32_t len = p->len;
  if (off + len > a->length) len = a->length - off;
  if (len < 0) len = 0;
  int64_t hostStr = p->addr != 0 ? *(int64_t *)((char *)(intptr_t)p->addr + 8) : 0;
  char *host = hostStr != 0 ? to_utf8(hostStr) : NULL;
  struct sockaddr_in sa;
  dgram_sockaddr(host, p->port, &sa);
  if (sendto(d->fd, a->data + off, len, 0, (struct sockaddr *)&sa, sizeof sa) < 0) {
    jc_class *k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "datagram send failed");
  }
}

void jc_dgram_receive(int64_t o, int64_t pkt) {
  jc_dgram *d = dgram_of(o);
  jc_packet *p = pkt_of(pkt);
  if (p->data == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)p->data;
  int32_t off = p->off < 0 ? 0 : p->off;
  int32_t len = p->len;
  if (off + len > a->length) len = a->length - off;
  if (len < 0) len = 0;
  int32_t ready = jc_thread_wait_readable((int32_t)d->fd);
  if (ready == 0) {
    jc_class *k = jc_class_for_name("java/net/SocketTimeoutException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "datagram receive timed out");
    return;
  }
  struct sockaddr_in src;
  socklen_t sl = (socklen_t)sizeof src;
  ssize_t n = recvfrom(d->fd, a->data + off, len, 0, (struct sockaddr *)&src, &sl);
  if (n < 0) {
    jc_class *k = jc_class_for_name("java/net/SocketTimeoutException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "datagram receive timed out");
  }
  p->len = (int32_t)n;
  char numeric[64];
  const char *ip = inet_ntoa(src.sin_addr);
  snprintf(numeric, sizeof numeric, "%s", ip);
  int64_t name = (int64_t)(intptr_t)jc_string_from_utf8(numeric, (int32_t)strlen(numeric));
  jc_object *addr = (jc_object *)jc_alloc(jc_class_for_name("java/net/InetAddress"));
  *(int64_t *)((char *)addr + 8) = name;
  p->addr = (int64_t)(intptr_t)addr;
  p->port = ntohs(src.sin_port);
}
