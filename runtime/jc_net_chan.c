/* java.nio.channels SocketChannel / ServerSocketChannel (IPv4, IPv6, UNIX). */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET jc_sock;
#define JC_SOCK_CLOSE closesocket
#define JC_INVALID_SOCKET INVALID_SOCKET
#define JC_SOCK_ERR() WSAGetLastError()
#define JC_SOCK_EINTR(e) ((e) == WSAEINTR)
#define JC_SOCK_EWOULDBLOCK(e) ((e) == WSAEWOULDBLOCK)
#define JC_SOCK_EINPROGRESS(e) ((e) == WSAEWOULDBLOCK || (e) == WSAEINPROGRESS || (e) == WSAEALREADY)
#define JC_SOCK_EBADF(e) ((e) == WSAENOTSOCK || (e) == WSAEINVAL)
#define JC_SOCK_ENOTCONN(e) ((e) == WSAENOTCONN)
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
typedef int jc_sock;
#define JC_SOCK_CLOSE close
#define JC_INVALID_SOCKET (-1)
#define JC_SOCK_ERR() errno
#define JC_SOCK_EINTR(e) ((e) == EINTR)
#define JC_SOCK_EWOULDBLOCK(e) ((e) == EAGAIN || (e) == EWOULDBLOCK)
#define JC_SOCK_EINPROGRESS(e) ((e) == EINPROGRESS || (e) == EALREADY)
#define JC_SOCK_EBADF(e) ((e) == EBADF || (e) == EINVAL)
#define JC_SOCK_ENOTCONN(e) ((e) == ENOTCONN)
#endif

#define CHAN_FAM_UNKNOWN 0
#define CHAN_FAM_4 4
#define CHAN_FAM_6 6
#define CHAN_FAM_UNIX 99

#define SEL_OP_READ 1
#define SEL_OP_WRITE 4
#define SEL_OP_CONNECT 8
#define SEL_OP_ACCEPT 16

typedef struct jc_chan jc_chan;
typedef struct jc_selector jc_selector;
typedef struct jc_skey jc_skey;

struct jc_chan {
  jc_sock fd;
  int32_t kind; /* 0 SocketChannel, 1 ServerSocketChannel, 2 DatagramChannel */
  int32_t family;
  int32_t closed;
  int32_t connected;
  int32_t bound;
  int32_t blocking;
  int32_t pending_connect;
  int64_t localPath;
  int64_t remotePath;
  int64_t addrObj; /* cached? unused */
  jc_skey *keys;
};

struct jc_skey {
  jc_skey *chan_next;
  jc_skey *sel_next;
  jc_chan *chan;
  jc_selector *sel;
  int64_t key_obj;
  int64_t sel_obj;
  int64_t chan_obj;
  int64_t attachment;
  int32_t interest;
  int32_t ready;
  int32_t valid;
  int32_t cancelled;
};

struct jc_selector {
  int32_t closed;
  int32_t woken;
  int64_t sel_obj;
  int64_t keys_set;
  int64_t selected_set;
  jc_skey *keys_head;
};

static char *to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) {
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

static void throw_chan(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static jc_chan *chan_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_chan **slot = (jc_chan **)((char *)(intptr_t)o + 8);
  if (*slot == NULL) {
    jc_chan *c = (jc_chan *)GC_MALLOC(sizeof(jc_chan));
    memset(c, 0, sizeof *c);
    c->fd = JC_INVALID_SOCKET;
    c->blocking = 1;
    *slot = c;
  }
  return *slot;
}

static int32_t family_from_enum(int64_t familyObj) {
  if (familyObj == 0) return CHAN_FAM_UNKNOWN;
  int32_t ord = jc_enum_ordinal(familyObj);
  if (ord == 0) return CHAN_FAM_4;
  if (ord == 1) return CHAN_FAM_6;
  if (ord == 2) return CHAN_FAM_UNIX;
  return CHAN_FAM_UNKNOWN;
}

static int32_t family_from_protocol_family(int64_t familyObj) {
  if (familyObj == 0) return CHAN_FAM_UNKNOWN;
  jc_class *k = jc_class_of(familyObj);
  if (k != NULL && strcmp(k->name, "java/net/StandardProtocolFamily") == 0)
    return family_from_enum(familyObj);
  return CHAN_FAM_UNKNOWN;
}

static int64_t chan_new(const char *class_name, int32_t kind, int32_t family) {
  jc_class *k = jc_class_for_name(class_name);
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_chan *c = (jc_chan *)GC_MALLOC(sizeof(jc_chan));
  memset(c, 0, sizeof *c);
  c->fd = JC_INVALID_SOCKET;
  c->kind = kind;
  c->family = family;
  c->blocking = 1;
  *(jc_chan **)((char *)o + 8) = c;
  return (int64_t)(intptr_t)o;
}

static int32_t addr_is_inet(int64_t addr) {
  if (addr == 0) return 0;
  jc_class *k = jc_class_of(addr);
  return k != NULL && strcmp(k->name, "java/net/InetSocketAddress") == 0;
}

static int32_t addr_is_unix(int64_t addr) {
  if (addr == 0) return 0;
  jc_class *k = jc_class_of(addr);
  return k != NULL && strcmp(k->name, "java/net/UnixDomainSocketAddress") == 0;
}

static int make_sockaddr_inet(int64_t addr, struct sockaddr_storage *ss, socklen_t *len,
                              int32_t *family, unsigned char bytes[16], int32_t *port) {
  if (!addr_is_inet(addr)) return 0;
  int64_t inet = jc_isaddr_getAddress(addr);
  *port = jc_isaddr_getPort(addr);
  if (inet == 0) inet = jc_inet_getByName(jc_isaddr_getHostString(addr));
  int32_t blen = jc_inet_bytes(inet, bytes);
  *family = blen == 4 ? 4 : 6;
  memset(ss, 0, sizeof *ss);
  if (*family == 4) {
    struct sockaddr_in *sa = (struct sockaddr_in *)ss;
    sa->sin_family = AF_INET;
    sa->sin_port = htons((uint16_t)*port);
    memcpy(&sa->sin_addr, bytes, 4);
    *len = (socklen_t)sizeof *sa;
  } else {
    struct sockaddr_in6 *sa = (struct sockaddr_in6 *)ss;
    sa->sin6_family = AF_INET6;
    sa->sin6_port = htons((uint16_t)*port);
    memcpy(&sa->sin6_addr, bytes, 16);
    sa->sin6_scope_id = (uint32_t)jc_inet_getScopeId(inet);
    *len = (socklen_t)sizeof *sa;
  }
  return 1;
}

#ifndef _WIN32
static int make_sockaddr_unix(const char *path, struct sockaddr_un *sun, socklen_t *len) {
  memset(sun, 0, sizeof *sun);
  sun->sun_family = AF_UNIX;
  if (path == NULL) path = "";
  if (strlen(path) >= sizeof sun->sun_path) return 0;
  strncpy(sun->sun_path, path, sizeof sun->sun_path - 1);
#ifdef __APPLE__
  sun->sun_len = (unsigned char)sizeof *sun;
#endif
  *len = (socklen_t)(sizeof *sun);
  return 1;
}
#endif

static void apply_chan_fd_family(jc_chan *c) {
  if (c->fd == JC_INVALID_SOCKET) return;
  if (c->family == CHAN_FAM_4) {
    /* nothing */
  }
}

static void chan_apply_nonblocking(jc_chan *c) {
  if (c->fd == JC_INVALID_SOCKET) return;
#ifdef _WIN32
  u_long mode = c->blocking ? 0 : 1;
  ioctlsocket(c->fd, FIONBIO, &mode);
#else
  int flags = fcntl(c->fd, F_GETFL, 0);
  if (flags >= 0) {
    if (c->blocking) flags &= ~O_NONBLOCK;
    else flags |= O_NONBLOCK;
    fcntl(c->fd, F_SETFL, flags);
  }
#endif
}

static jc_sock chan_socket(jc_chan *c, int32_t family, int type) {
  if (c->fd != JC_INVALID_SOCKET) return c->fd;
#ifdef _WIN32
  if (family == CHAN_FAM_UNIX) {
    throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
    return JC_INVALID_SOCKET;
  }
#endif
  if (family == CHAN_FAM_UNKNOWN) {
    family = c->family != CHAN_FAM_UNKNOWN ? c->family : CHAN_FAM_4;
  }
  int af;
  if (family == CHAN_FAM_4) af = AF_INET;
  else if (family == CHAN_FAM_6) af = AF_INET6;
  else {
#ifdef AF_UNIX
    af = AF_UNIX;
#else
    throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
    return JC_INVALID_SOCKET;
#endif
  }
  jc_sock fd = socket(af, type, 0);
  if (fd == JC_INVALID_SOCKET) {
    throw_chan("java/io/IOException", "cannot create socket");
    return JC_INVALID_SOCKET;
  }
  c->fd = fd;
  c->family = family;
  apply_chan_fd_family(c);
  chan_apply_nonblocking(c);
  return fd;
}

static void chan_fill_inet_addrs(jc_chan *c) {
  if (c->fd == JC_INVALID_SOCKET) return;
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (getsockname(c->fd, (struct sockaddr *)&ss, &sl) == 0 &&
      (ss.ss_family == AF_INET || ss.ss_family == AF_INET6)) {
    c->family = ss.ss_family == AF_INET6 ? CHAN_FAM_6 : CHAN_FAM_4;
    c->bound = 1;
  }
  sl = sizeof ss;
  if (getpeername(c->fd, (struct sockaddr *)&ss, &sl) == 0 &&
      (ss.ss_family == AF_INET || ss.ss_family == AF_INET6)) {
    c->connected = 1;
    c->bound = 1;
    c->family = ss.ss_family == AF_INET6 ? CHAN_FAM_6 : CHAN_FAM_4;
  }
}

static int32_t chan_shutdown_write(jc_sock fd) {
#ifdef SHUT_WR
  return shutdown(fd, SHUT_WR);
#else
  (void)fd;
  return 0;
#endif
}

static int32_t chan_shutdown_read(jc_sock fd) {
#ifdef SHUT_RD
  return shutdown(fd, SHUT_RD);
#else
  (void)fd;
  return 0;
#endif
}

/* --------------------------------------------------------- SocketChannel */

int64_t jc_socketchannel_open(int64_t familyObj) {
  int32_t fam = familyObj == 0 ? CHAN_FAM_UNKNOWN : family_from_protocol_family(familyObj);
  if (familyObj != 0 && fam == CHAN_FAM_UNKNOWN) {
    throw_chan("java/lang/UnsupportedOperationException", "unsupported protocol family");
    return 0;
  }
  return chan_new("java/nio/channels/SocketChannel", 0, fam);
}

int64_t jc_socketchannel_open_addr(int64_t addr) {
  int32_t fam = addr_is_unix(addr) ? CHAN_FAM_UNIX : CHAN_FAM_UNKNOWN;
  int64_t ch = chan_new("java/nio/channels/SocketChannel", 0, fam);
  jc_socketchannel_connect(ch, addr);
  return ch;
}

int64_t jc_socketchannel_bind(int64_t o, int64_t addr) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->bound) throw_chan("java/nio/channels/AlreadyBoundException", "already bound");
  if (addr == 0) {
    int32_t fam = c->family == CHAN_FAM_UNKNOWN ? CHAN_FAM_4 : c->family;
    jc_sock fd = chan_socket(c, fam, SOCK_STREAM);
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    socklen_t sl;
    if (fam == CHAN_FAM_6) {
      struct sockaddr_in6 *a = (struct sockaddr_in6 *)&ss;
      a->sin6_family = AF_INET6;
      sl = sizeof *a;
    } else if (fam == CHAN_FAM_UNIX) {
#ifndef _WIN32
      struct sockaddr_un *a = (struct sockaddr_un *)&ss;
      memset(a, 0, sizeof *a);
      a->sun_family = AF_UNIX;
      sl = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1);
#else
      throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
      return 0;
#endif
    } else {
      struct sockaddr_in *a = (struct sockaddr_in *)&ss;
      a->sin_family = AF_INET;
      sl = sizeof *a;
    }
    if (bind(fd, (struct sockaddr *)&ss, sl) != 0) throw_chan("java/io/IOException", "bind failed");
    c->bound = 1;
    c->localPath = str_cstr("");
    return o;
  }
  if (addr_is_inet(addr)) {
    struct sockaddr_storage ss;
    socklen_t sl = 0;
    int32_t fam = 0, port = 0;
    unsigned char b[16];
    make_sockaddr_inet(addr, &ss, &sl, &fam, b, &port);
    if (c->family != CHAN_FAM_UNKNOWN && c->family != fam) {
      throw_chan("java/lang/IllegalArgumentException", "address family mismatch");
      return 0;
    }
    jc_sock fd = chan_socket(c, fam, SOCK_STREAM);
    if (bind(fd, (struct sockaddr *)&ss, sl) != 0) {
      throw_chan("java/net/BindException", "bind failed");
      return 0;
    }
    c->bound = 1;
    c->family = fam;
    return o;
  }
  if (addr_is_unix(addr)) {
#ifndef _WIN32
    int64_t pathStr = jc_unixaddr_path_string(addr);
    char *path = to_utf8(pathStr);
    struct sockaddr_un sun;
    socklen_t sl = 0;
    if (!make_sockaddr_unix(path, &sun, &sl)) {
      throw_chan("java/lang/IllegalArgumentException", "unix socket path too long");
      return 0;
    }
    jc_sock fd = chan_socket(c, CHAN_FAM_UNIX, SOCK_STREAM);
    if (bind(fd, (struct sockaddr *)&sun, sl) != 0) {
      throw_chan("java/net/BindException", "bind failed");
      return 0;
    }
    c->bound = 1;
    c->family = CHAN_FAM_UNIX;
    c->localPath = pathStr;
    return o;
#else
    throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
    return 0;
#endif
  }
  throw_chan("java/lang/UnsupportedOperationException", "unsupported address");
  return 0;
}

static int32_t chan_start_connect(jc_chan *c, const struct sockaddr *sa, socklen_t sl,
                                  int32_t fam) {
  jc_sock fd = chan_socket(c, fam, SOCK_STREAM);
  apply_chan_fd_family(c);
  int rc = connect(fd, sa, sl);
  if (rc == 0) {
    c->family = fam;
    c->connected = 1;
    c->bound = 1;
    c->pending_connect = 0;
    return 1;
  }
  int err = JC_SOCK_ERR();
  if (!c->blocking && JC_SOCK_EINPROGRESS(err)) {
    c->family = fam;
    c->bound = 1;
    c->pending_connect = 1;
    return 0;
  }
  throw_chan("java/net/ConnectException", "connection refused");
  return 0;
}

int32_t jc_socketchannel_connect(int64_t o, int64_t addr) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->connected) throw_chan("java/nio/channels/AlreadyConnectedException", "already connected");
  if (c->pending_connect) throw_chan("java/nio/channels/ConnectionPendingException", "connection pending");
  if (addr_is_inet(addr)) {
    struct sockaddr_storage ss;
    socklen_t sl = 0;
    int32_t fam = 0, port = 0;
    unsigned char b[16];
    make_sockaddr_inet(addr, &ss, &sl, &fam, b, &port);
    if (c->family != CHAN_FAM_UNKNOWN && c->family != fam) {
      if (!c->bound && !c->connected && c->fd != JC_INVALID_SOCKET) {
        JC_SOCK_CLOSE(c->fd);
        c->fd = JC_INVALID_SOCKET;
        c->family = fam;
      } else {
        throw_chan("java/lang/IllegalArgumentException", "address family mismatch");
        return 0;
      }
    }
    int32_t r = chan_start_connect(c, (struct sockaddr *)&ss, sl, fam);
    if (r) chan_fill_inet_addrs(c);
    return r;
  }
  if (addr_is_unix(addr)) {
#ifndef _WIN32
    int64_t pathStr = jc_unixaddr_path_string(addr);
    char *path = to_utf8(pathStr);
    struct sockaddr_un sun;
    socklen_t sl = 0;
    if (!make_sockaddr_unix(path, &sun, &sl)) {
      throw_chan("java/lang/IllegalArgumentException", "unix socket path too long");
      return 0;
    }
    int32_t r = chan_start_connect(c, (struct sockaddr *)&sun, sl, CHAN_FAM_UNIX);
    if (r) {
      c->family = CHAN_FAM_UNIX;
      c->remotePath = pathStr;
      c->localPath = str_cstr("");
    } else {
      c->remotePath = pathStr;
      c->localPath = str_cstr("");
    }
    return r;
#else
    throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
    return 0;
#endif
  }
  throw_chan("java/lang/UnsupportedOperationException", "unsupported address");
  return 0;
}

int32_t jc_socketchannel_isConnected(int64_t o) { return chan_of(o)->connected; }
int32_t jc_socketchannel_isConnectionPending(int64_t o) { return chan_of(o)->pending_connect; }
int32_t jc_socketchannel_finishConnect(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->connected) return 1;
  if (!c->pending_connect) throw_chan("java/nio/channels/NotYetConnectedException", "not connected");
  if (c->fd == JC_INVALID_SOCKET) throw_chan("java/io/IOException", "connect failed");
  int soerr = 0;
  socklen_t len = sizeof soerr;
  if (getsockopt(c->fd, SOL_SOCKET, SO_ERROR, (char *)&soerr, &len) != 0)
    soerr = JC_SOCK_ERR();
  if (soerr != 0) {
    c->pending_connect = 0;
    char msg[192];
    snprintf(msg, sizeof msg, "connect failed: error %d", soerr);
    throw_chan("java/net/ConnectException", msg);
    return 0;
  }
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (getpeername(c->fd, (struct sockaddr *)&ss, &sl) != 0) {
    int err = JC_SOCK_ERR();
    if (!c->blocking && (JC_SOCK_EWOULDBLOCK(err) || JC_SOCK_EINPROGRESS(err) || JC_SOCK_ENOTCONN(err)))
      return 0;
    c->pending_connect = 0;
    throw_chan("java/net/ConnectException", "connection refused");
    return 0;
  }
  c->connected = 1;
  c->pending_connect = 0;
  c->bound = 1;
  if (c->family == CHAN_FAM_UNIX) {
    if (c->localPath == 0) c->localPath = str_cstr("");
  } else {
    chan_fill_inet_addrs(c);
  }
  return 1;
}

int32_t jc_chan_read(int64_t o, int64_t bb) {
  jc_chan *c = chan_of(o);
  if (c->closed || c->fd == JC_INVALID_SOCKET) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->kind == 0 && !c->connected) throw_chan("java/nio/channels/NotYetConnectedException", "not connected");
  int32_t max = 0;
  void *ptr = jc_bb_write_ptr(bb, &max);
  if (max <= 0) return 0;
  ssize_t n;
  for (;;) {
    n = recv(c->fd, (char *)ptr, (size_t)max, 0);
    if (n >= 0) break;
    int err = JC_SOCK_ERR();
    if (JC_SOCK_EINTR(err)) continue;
    if (JC_SOCK_EWOULDBLOCK(err) && !c->blocking) return 0;
    throw_chan("java/io/IOException", "read failed");
  }
  if (n == 0) return -1;
  jc_bb_commit_write(bb, (int32_t)n);
  return (int32_t)n;
}

int32_t jc_chan_write(int64_t o, int64_t bb) {
  jc_chan *c = chan_of(o);
  if (c->closed || c->fd == JC_INVALID_SOCKET) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->kind == 0 && !c->connected) throw_chan("java/nio/channels/NotYetConnectedException", "not connected");
  int32_t max = 0;
  const void *ptr = jc_bb_read_ptr(bb, &max);
  if (max <= 0) return 0;
  ssize_t n;
  for (;;) {
    n = send(c->fd, (const char *)ptr, (size_t)max, 0);
    if (n >= 0) break;
    int err = JC_SOCK_ERR();
    if (JC_SOCK_EINTR(err)) continue;
    if (JC_SOCK_EWOULDBLOCK(err) && !c->blocking) return 0;
    throw_chan("java/io/IOException", "write failed");
  }
  jc_bb_commit_write(bb, (int32_t)n);
  return (int32_t)n;
}

int64_t jc_chan_getLocalAddress(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->family == CHAN_FAM_UNIX) {
    if (c->localPath == 0) return jc_unixaddr_of_string(str_cstr(""));
    return jc_unixaddr_of_string(c->localPath);
  }
  if (c->fd != JC_INVALID_SOCKET) {
    struct sockaddr_storage ss;
    socklen_t sl = sizeof ss;
    if (getsockname(c->fd, (struct sockaddr *)&ss, &sl) == 0 &&
        (ss.ss_family == AF_INET || ss.ss_family == AF_INET6)) {
      return jc_make_isaddr_from_sockaddr((struct sockaddr *)&ss);
    }
  }
  int64_t any = jc_inet_make_bytes(4, (unsigned char[4]){0, 0, 0, 0}, 4, NULL);
  jc_class *k = jc_class_for_name("java/net/InetSocketAddress");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_isaddr_init_inet((int64_t)(intptr_t)obj, any, 0);
  return (int64_t)(intptr_t)obj;
}

int64_t jc_chan_getRemoteAddress(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (!c->connected) return 0;
  if (c->family == CHAN_FAM_UNIX) {
    if (c->remotePath == 0) return jc_unixaddr_of_string(str_cstr(""));
    return jc_unixaddr_of_string(c->remotePath);
  }
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (getpeername(c->fd, (struct sockaddr *)&ss, &sl) == 0) {
    return jc_make_isaddr_from_sockaddr((struct sockaddr *)&ss);
  }
  return 0;
}

int64_t jc_socketchannel_shutdownInput(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->fd != JC_INVALID_SOCKET) chan_shutdown_read(c->fd);
  return o;
}
int64_t jc_socketchannel_shutdownOutput(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->fd != JC_INVALID_SOCKET) chan_shutdown_write(c->fd);
  return o;
}

int64_t jc_socketchannel_socket(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->fd == JC_INVALID_SOCKET) return jc_socket_new();
  return jc_socket_wrap_channel((int64_t)(intptr_t)c->fd, c->connected, c->bound);
}

/* ----------------------------------------------------- ServerSocketChannel */

int64_t jc_serversocketchannel_open(int64_t familyObj) {
  int32_t fam = familyObj == 0 ? CHAN_FAM_UNKNOWN : family_from_protocol_family(familyObj);
  if (familyObj != 0 && fam == CHAN_FAM_UNKNOWN) {
    throw_chan("java/lang/UnsupportedOperationException", "unsupported protocol family");
    return 0;
  }
  if (fam == CHAN_FAM_UNKNOWN) fam = CHAN_FAM_4;
  return chan_new("java/nio/channels/ServerSocketChannel", 1, fam);
}

int64_t jc_serversocketchannel_bind(int64_t o, int64_t addr, int32_t backlog) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (c->bound) throw_chan("java/nio/channels/AlreadyBoundException", "already bound");
  int32_t bl = backlog > 0 ? backlog : 64;
  if (addr == 0) {
    int32_t fam = c->family == CHAN_FAM_UNKNOWN ? CHAN_FAM_4 : c->family;
    jc_sock fd = chan_socket(c, fam, SOCK_STREAM);
    if (fam == CHAN_FAM_UNIX) {
#ifndef _WIN32
      char tmp[128];
      static int counter;
      snprintf(tmp, sizeof tmp, "/tmp/jc-unix-%d-%d", (int)getpid(), counter++);
      struct sockaddr_un sun;
      socklen_t sl = 0;
      if (!make_sockaddr_unix(tmp, &sun, &sl)) throw_chan("java/io/IOException", "path too long");
      if (bind(fd, (struct sockaddr *)&sun, sl) != 0) throw_chan("java/net/BindException", "bind failed");
      if (listen(fd, bl) != 0) throw_chan("java/io/IOException", "listen failed");
      c->bound = 1;
      c->localPath = str_cstr(tmp);
      return o;
#else
      throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
      return 0;
#endif
    }
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    socklen_t sl;
    if (fam == CHAN_FAM_6) {
      struct sockaddr_in6 *a = (struct sockaddr_in6 *)&ss;
      a->sin6_family = AF_INET6;
      sl = sizeof *a;
    } else {
      struct sockaddr_in *a = (struct sockaddr_in *)&ss;
      a->sin_family = AF_INET;
      sl = sizeof *a;
    }
    if (bind(fd, (struct sockaddr *)&ss, sl) != 0) throw_chan("java/net/BindException", "bind failed");
    if (listen(fd, bl) != 0) throw_chan("java/io/IOException", "listen failed");
    c->bound = 1;
    return o;
  }
  if (addr_is_inet(addr)) {
    struct sockaddr_storage ss;
    socklen_t sl = 0;
    int32_t fam = 0, port = 0;
    unsigned char b[16];
    make_sockaddr_inet(addr, &ss, &sl, &fam, b, &port);
    if (c->family != CHAN_FAM_UNKNOWN && c->family != fam) {
      throw_chan("java/lang/IllegalArgumentException", "address family mismatch");
      return 0;
    }
    jc_sock fd = chan_socket(c, fam, SOCK_STREAM);
    if (bind(fd, (struct sockaddr *)&ss, sl) != 0) {
      throw_chan("java/net/BindException", "bind failed");
      return 0;
    }
    if (listen(fd, bl) != 0) throw_chan("java/io/IOException", "listen failed");
    c->bound = 1;
    c->family = fam;
    return o;
  }
  if (addr_is_unix(addr)) {
#ifndef _WIN32
    int64_t pathStr = jc_unixaddr_path_string(addr);
    char *path = to_utf8(pathStr);
    struct sockaddr_un sun;
    socklen_t sl = 0;
    if (!make_sockaddr_unix(path, &sun, &sl)) {
      throw_chan("java/lang/IllegalArgumentException", "unix socket path too long");
      return 0;
    }
    jc_sock fd = chan_socket(c, CHAN_FAM_UNIX, SOCK_STREAM);
    if (bind(fd, (struct sockaddr *)&sun, sl) != 0) {
      throw_chan("java/net/BindException", "bind failed");
      return 0;
    }
    if (listen(fd, bl) != 0) throw_chan("java/io/IOException", "listen failed");
    c->bound = 1;
    c->family = CHAN_FAM_UNIX;
    c->localPath = pathStr;
    return o;
#else
    throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
    return 0;
#endif
  }
  throw_chan("java/lang/UnsupportedOperationException", "unsupported address");
  return 0;
}

int64_t jc_serversocketchannel_accept(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->closed || c->fd == JC_INVALID_SOCKET) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (!c->bound) throw_chan("java/nio/channels/NotYetBoundException", "not bound");
  for (;;) {
    struct sockaddr_storage ss;
    socklen_t sl = sizeof ss;
    jc_sock fd = accept(c->fd, (struct sockaddr *)&ss, &sl);
    if (fd == JC_INVALID_SOCKET) {
      int err = JC_SOCK_ERR();
      if (JC_SOCK_EINTR(err)) continue;
      if (JC_SOCK_EWOULDBLOCK(err) && !c->blocking) return 0;
      throw_chan("java/io/IOException", "accept failed");
    }
    int64_t ch = chan_new("java/nio/channels/SocketChannel", 0, c->family);
    jc_chan *cc = chan_of(ch);
    cc->fd = fd;
    cc->family = c->family;
    cc->connected = 1;
    cc->bound = 1;
    cc->blocking = 1;
    chan_apply_nonblocking(cc);
    if (c->family == CHAN_FAM_UNIX) {
      cc->localPath = c->localPath != 0 ? c->localPath : str_cstr("");
      cc->remotePath = str_cstr("");
    } else {
      chan_fill_inet_addrs(cc);
    }
    return ch;
  }
}

int64_t jc_serversocketchannel_socket(int64_t o) {
  jc_chan *c = chan_of(o);
  if (c->fd == JC_INVALID_SOCKET) return jc_serversocket_new();
  return jc_serversocket_wrap_fd((int32_t)c->fd);
}

/* ------------------------------------------------------ common channel API */

int32_t jc_chan_isOpen(int64_t o) {
  jc_chan *c = chan_of(o);
  return !c->closed;
}
static void sel_cancel_channel_keys(jc_chan *c);

void jc_chan_close(int64_t o) {
  if (o == 0) return;
  jc_chan *c = chan_of(o);
  if (!c->closed) {
    if (c->fd != JC_INVALID_SOCKET) JC_SOCK_CLOSE(c->fd);
    c->fd = JC_INVALID_SOCKET;
    c->closed = 1;
    c->pending_connect = 0;
    sel_cancel_channel_keys(c);
  }
}
int64_t jc_chan_configureBlocking(int64_t o, int32_t block) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  if (block) {
    for (jc_skey *k = c->keys; k != NULL; k = k->chan_next) {
      if (k->valid && !k->cancelled) {
        throw_chan("java/nio/channels/IllegalBlockingModeException", "channel registered with a selector");
        return o;
      }
    }
  }
  c->blocking = block ? 1 : 0;
  chan_apply_nonblocking(c);
  return o;
}
int32_t jc_chan_isBlocking(int64_t o) { return chan_of(o)->blocking; }

static int32_t chan_supported_mask(int32_t kind) {
  if (kind == 1) return (1 << 3) | (1 << 4) | (1 << 5);
  if (kind == 2) return (1 << 0) | (1 << 2) | (1 << 3) | (1 << 4) |
                         (1 << 5) | (1 << 7) | (1 << 8) | (1 << 9) | (1 << 10);
  return (1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) |
         (1 << 6) | (1 << 7) | (1 << 11);
}

int64_t jc_chan_setOption(int64_t o, int64_t opt, int64_t val) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  int32_t id = jc_sockopt_id(opt);
  if ((chan_supported_mask(c->kind) & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return o;
  }
  if (c->fd == JC_INVALID_SOCKET) {
    int32_t fam = c->family == CHAN_FAM_UNKNOWN ? CHAN_FAM_4 : c->family;
    if (c->kind == 2) chan_socket(c, fam, SOCK_DGRAM);
    else chan_socket(c, fam, SOCK_STREAM);
  }
  jc_sockopt_set_fd((int64_t)(intptr_t)c->fd, id, val);
  return o;
}
int64_t jc_chan_getOption(int64_t o, int64_t opt) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  int32_t id = jc_sockopt_id(opt);
  if ((chan_supported_mask(c->kind) & (1 << id)) == 0) {
    jc_sockopt_throw_unsupported(id);
    return 0;
  }
  if (c->fd == JC_INVALID_SOCKET) {
    int32_t fam = c->family == CHAN_FAM_UNKNOWN ? CHAN_FAM_4 : c->family;
    if (c->kind == 2) chan_socket(c, fam, SOCK_DGRAM);
    else chan_socket(c, fam, SOCK_STREAM);
  }
  return jc_sockopt_get_fd((int64_t)(intptr_t)c->fd, id);
}
int64_t jc_chan_supportedOptions(int64_t o) {
  jc_chan *c = chan_of(o);
  return jc_sockopt_supported_items(chan_supported_mask(c->kind));
}


/* ------------------------------------------------------ Selector / SelectionKey */

static pthread_mutex_t g_sel_mu = PTHREAD_MUTEX_INITIALIZER;

typedef struct sel_cand {
  jc_skey *key;
  jc_sock fd;
} sel_cand;

static jc_selector *selector_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_selector **slot = (jc_selector **)((char *)(intptr_t)o + 8);
  if (slot == NULL || *slot == NULL) jc_throw_null();
  return *slot;
}

static jc_skey *skey_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_skey **slot = (jc_skey **)((char *)(intptr_t)o + 8);
  if (slot == NULL || *slot == NULL) jc_throw_null();
  return *slot;
}

static void sel_unlink_chan_key(jc_chan *c, jc_skey *key) {
  if (c == NULL || key == NULL) return;
  jc_skey **pp = &c->keys;
  while (*pp != NULL) {
    if (*pp == key) {
      *pp = key->chan_next;
      key->chan_next = NULL;
      return;
    }
    pp = &(*pp)->chan_next;
  }
}

static void sel_process_cancelled(jc_selector *s) {
  jc_skey **pp = &s->keys_head;
  while (*pp != NULL) {
    jc_skey *k = *pp;
    int dead = !k->valid || k->cancelled || k->chan == NULL || k->chan->closed;
    if (!dead) {
      pp = &k->sel_next;
      continue;
    }
    k->valid = 0;
    k->cancelled = 1;
    *pp = k->sel_next;
    k->sel_next = NULL;
    if (k->chan != NULL) sel_unlink_chan_key(k->chan, k);
    if (s->keys_set != 0) jc_set_remove(s->keys_set, k->key_obj);
    if (s->selected_set != 0) jc_set_remove(s->selected_set, k->key_obj);
  }
}

static void sel_cancel_channel_keys(jc_chan *c) {
  pthread_mutex_lock(&g_sel_mu);
  for (jc_skey *k = c->keys; k != NULL; k = k->chan_next) {
    if (k->valid || !k->cancelled) {
      k->valid = 0;
      k->cancelled = 1;
      if (k->sel != NULL) k->sel->woken = 1;
    }
  }
  pthread_mutex_unlock(&g_sel_mu);
}

static int64_t sel_new_set(void) {
  jc_class *setc = jc_class_for_name("java/util/LinkedHashSet");
  if (setc == NULL) setc = jc_class_for_name("java/util/HashSet");
  if (setc == NULL) setc = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(setc);
  jc_hashset_init((int64_t)(intptr_t)o);
  return (int64_t)(intptr_t)o;
}

int64_t jc_selector_open(void) {
  jc_class *k = jc_class_for_name("java/nio/channels/spi/AbstractSelector");
  if (k == NULL) k = jc_class_for_name("java/nio/channels/Selector");
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_selector *s = (jc_selector *)GC_MALLOC(sizeof(jc_selector));
  memset(s, 0, sizeof *s);
  s->sel_obj = (int64_t)(intptr_t)o;
  s->keys_set = sel_new_set();
  s->selected_set = sel_new_set();
  *(jc_selector **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int32_t jc_selector_isOpen(int64_t selObj) {
  jc_selector *s = selector_of(selObj);
  return !s->closed;
}

int64_t jc_selector_keys(int64_t selObj) {
  jc_selector *s = selector_of(selObj);
  return s->keys_set;
}

int64_t jc_selector_selectedKeys(int64_t selObj) {
  jc_selector *s = selector_of(selObj);
  return s->selected_set;
}

int64_t jc_selector_wakeup(int64_t selObj) {
  jc_selector *s = selector_of(selObj);
  pthread_mutex_lock(&g_sel_mu);
  s->woken = 1;
  pthread_mutex_unlock(&g_sel_mu);
  return selObj;
}

void jc_selector_close(int64_t selObj) {
  jc_selector *s = selector_of(selObj);
  pthread_mutex_lock(&g_sel_mu);
  if (!s->closed) {
    s->closed = 1;
    s->woken = 0;
    jc_skey *k = s->keys_head;
    while (k != NULL) {
      jc_skey *next = k->sel_next;
      k->valid = 0;
      k->cancelled = 1;
      if (k->chan != NULL) sel_unlink_chan_key(k->chan, k);
      k->sel_next = NULL;
      k = next;
    }
    s->keys_head = NULL;
    if (s->keys_set != 0) jc_set_clear(s->keys_set);
    if (s->selected_set != 0) jc_set_clear(s->selected_set);
  }
  pthread_mutex_unlock(&g_sel_mu);
}

int64_t jc_chan_register(int64_t chObj, int64_t selObj, int32_t ops,
                         int64_t attach, int32_t setAttach) {
  if (chObj == 0 || selObj == 0) jc_throw_null();
  jc_chan *c = chan_of(chObj);
  jc_selector *s = selector_of(selObj);
  if (c->closed) {
    throw_chan("java/nio/channels/ClosedChannelException", "closed");
    return 0;
  }
  if (s->closed) {
    throw_chan("java/nio/channels/ClosedSelectorException", "selector closed");
    return 0;
  }
  int32_t allowed = c->kind == 1 ? SEL_OP_ACCEPT :
                    c->kind == 2 ? (SEL_OP_READ | SEL_OP_WRITE) :
                    (SEL_OP_READ | SEL_OP_WRITE | SEL_OP_CONNECT);
  if ((ops & ~allowed) != 0 || ops < 0) {
    throw_chan("java/lang/IllegalArgumentException", "invalid interestOps");
    return 0;
  }
  if (c->blocking) {
    throw_chan("java/nio/channels/IllegalBlockingModeException", "channel is blocking");
    return 0;
  }
  pthread_mutex_lock(&g_sel_mu);
  jc_skey *found = NULL;
  for (jc_skey *k = c->keys; k != NULL; k = k->chan_next) {
    if (k->sel == s && k->valid && !k->cancelled) {
      found = k;
      break;
    }
  }
  int64_t result = 0;
  if (found != NULL) {
    found->interest = ops;
    if (setAttach) found->attachment = attach;
    result = found->key_obj;
  } else {
    jc_class *kk = jc_class_for_name("java/nio/channels/SelectionKey");
    if (kk == NULL) kk = jc_class_for_name("java/lang/Object");
    jc_object *ko = (jc_object *)jc_alloc(kk);
    jc_skey *k = (jc_skey *)GC_MALLOC(sizeof(jc_skey));
    memset(k, 0, sizeof *k);
    k->chan = c;
    k->sel = s;
    k->key_obj = (int64_t)(intptr_t)ko;
    k->sel_obj = selObj;
    k->chan_obj = chObj;
    k->attachment = setAttach ? attach : 0;
    k->interest = ops;
    k->valid = 1;
    *(jc_skey **)((char *)ko + 8) = k;
    k->chan_next = c->keys;
    c->keys = k;
    k->sel_next = s->keys_head;
    s->keys_head = k;
    if (s->keys_set != 0) jc_set_add(s->keys_set, k->key_obj);
    result = k->key_obj;
  }
  pthread_mutex_unlock(&g_sel_mu);
  return result;
}

int32_t jc_chan_validOps(int64_t chObj) {
  jc_chan *c = chan_of(chObj);
  if (c->kind == 1) return SEL_OP_ACCEPT;
  if (c->kind == 2) return SEL_OP_READ | SEL_OP_WRITE;
  return SEL_OP_READ | SEL_OP_WRITE | SEL_OP_CONNECT;
}

int32_t jc_chan_isRegistered(int64_t chObj) {
  jc_chan *c = chan_of(chObj);
  pthread_mutex_lock(&g_sel_mu);
  int32_t r = 0;
  for (jc_skey *k = c->keys; k != NULL; k = k->chan_next) {
    if (k->valid && !k->cancelled) { r = 1; break; }
  }
  pthread_mutex_unlock(&g_sel_mu);
  return r;
}

int64_t jc_chan_keyFor(int64_t chObj, int64_t selObj) {
  if (chObj == 0 || selObj == 0) jc_throw_null();
  jc_chan *c = chan_of(chObj);
  jc_selector *s = selector_of(selObj);
  pthread_mutex_lock(&g_sel_mu);
  int64_t r = 0;
  for (jc_skey *k = c->keys; k != NULL; k = k->chan_next) {
    if (k->sel == s && k->valid && !k->cancelled) { r = k->key_obj; break; }
  }
  pthread_mutex_unlock(&g_sel_mu);
  return r;
}

static void sel_check_key(jc_skey *k) {
  if (!k->valid || k->cancelled || k->sel == NULL || k->sel->closed) {
    throw_chan("java/nio/channels/CancelledKeyException", "key cancelled");
  }
}

int64_t jc_key_channel(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  return k->chan_obj;
}
int64_t jc_key_selector(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  return k->sel_obj;
}
int32_t jc_key_isValid(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  return k->valid && !k->cancelled && k->sel != NULL && !k->sel->closed;
}
void jc_key_cancel(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  pthread_mutex_lock(&g_sel_mu);
  if (k->valid) {
    k->valid = 0;
    k->cancelled = 1;
    if (k->sel != NULL) k->sel->woken = 1;
  }
  pthread_mutex_unlock(&g_sel_mu);
}
int32_t jc_key_interestOps(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  sel_check_key(k);
  return k->interest;
}
int64_t jc_key_interestOps_set(int64_t keyObj, int32_t ops) {
  jc_skey *k = skey_of(keyObj);
  sel_check_key(k);
  int32_t allowed = k->chan == NULL ? 0 :
    (k->chan->kind == 1 ? SEL_OP_ACCEPT :
     k->chan->kind == 2 ? (SEL_OP_READ | SEL_OP_WRITE) :
     (SEL_OP_READ | SEL_OP_WRITE | SEL_OP_CONNECT));
  if (ops < 0 || (ops & ~allowed) != 0) {
    throw_chan("java/lang/IllegalArgumentException", "invalid interestOps");
    return keyObj;
  }
  pthread_mutex_lock(&g_sel_mu);
  k->interest = ops;
  pthread_mutex_unlock(&g_sel_mu);
  return keyObj;
}
int32_t jc_key_interestOpsOr(int64_t keyObj, int32_t ops) {
  jc_skey *k = skey_of(keyObj);
  sel_check_key(k);
  int32_t next = k->interest | ops;
  jc_key_interestOps_set(keyObj, next);
  return next;
}
int32_t jc_key_interestOpsAnd(int64_t keyObj, int32_t ops) {
  jc_skey *k = skey_of(keyObj);
  sel_check_key(k);
  int32_t next = k->interest & ops;
  jc_key_interestOps_set(keyObj, next);
  return next;
}
int32_t jc_key_readyOps(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  sel_check_key(k);
  return k->ready;
}
int32_t jc_key_isReadable(int64_t keyObj) { return (jc_key_readyOps(keyObj) & SEL_OP_READ) != 0; }
int32_t jc_key_isWritable(int64_t keyObj) { return (jc_key_readyOps(keyObj) & SEL_OP_WRITE) != 0; }
int32_t jc_key_isConnectable(int64_t keyObj) { return (jc_key_readyOps(keyObj) & SEL_OP_CONNECT) != 0; }
int32_t jc_key_isAcceptable(int64_t keyObj) { return (jc_key_readyOps(keyObj) & SEL_OP_ACCEPT) != 0; }
int64_t jc_key_attach(int64_t keyObj, int64_t obj) {
  jc_skey *k = skey_of(keyObj);
  int64_t prev = k->attachment;
  k->attachment = obj;
  return prev;
}
int64_t jc_key_attachment(int64_t keyObj) {
  jc_skey *k = skey_of(keyObj);
  return k->attachment;
}

static int32_t selector_do_select(int64_t selObj, int64_t timeoutMs, int32_t mode) {
  jc_selector *s = selector_of(selObj);
  if (s->closed) {
    throw_chan("java/nio/channels/ClosedSelectorException", "selector closed");
    return 0;
  }
  if (mode == 2 && timeoutMs < 0) {
    throw_chan("java/lang/IllegalArgumentException", "negative timeout");
    return 0;
  }
  if (mode == 2 && timeoutMs == 0) mode = 1;
  uint64_t deadline = 0;
  if (mode == 2) {
    uint64_t add = timeoutMs > 0x7fffffffffffffffLL / 1000000LL ?
       0x7fffffffffffffffULL : (uint64_t)timeoutMs * 1000000ULL;
    deadline = jc_clock_monotonic_ns() + add;
  }
  for (;;) {
    sel_cand *cands = NULL;
    int32_t ncand = 0;
    int32_t has_keys = 0;
    int32_t closedflag = 0;
    int32_t wokenflag = 0;
    fd_set rfds, wfds, efds;
    FD_ZERO(&rfds);
    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    int maxfd = -1;

    pthread_mutex_lock(&g_sel_mu);
    closedflag = s->closed;
    if (!closedflag) {
      sel_process_cancelled(s);
      has_keys = s->keys_head != NULL;
      if (s->woken) {
        s->woken = 0;
        wokenflag = 1;
      }
      if (!wokenflag && has_keys) {
        int32_t nkeys = 0;
        for (jc_skey *k = s->keys_head; k != NULL; k = k->sel_next) {
          if (k->valid && !k->cancelled && k->chan != NULL && !k->chan->closed &&
              k->chan->fd != JC_INVALID_SOCKET) nkeys++;
        }
        if (nkeys > 0) cands = (sel_cand *)GC_MALLOC(sizeof(sel_cand) * (size_t)nkeys);
        for (jc_skey *k = s->keys_head; k != NULL; k = k->sel_next) {
          if (!k->valid || k->cancelled || k->chan == NULL || k->chan->closed) continue;
          jc_chan *c = k->chan;
          if (c->fd == JC_INVALID_SOCKET) continue;
          if (s->selected_set != 0 && jc_set_contains(s->selected_set, k->key_obj)) continue;
          int32_t want = 0;
          if (c->kind == 1) {
            if (k->interest & SEL_OP_ACCEPT) {
              FD_SET(c->fd, &rfds);
              want = 1;
            }
          } else if (c->kind == 0) {
            if (c->pending_connect) {
              if (k->interest & SEL_OP_CONNECT) {
                FD_SET(c->fd, &wfds);
                FD_SET(c->fd, &efds);
                want = 1;
              }
            } else if (c->connected) {
              if (k->interest & SEL_OP_READ) {
                FD_SET(c->fd, &rfds);
                want = 1;
              }
              if (k->interest & SEL_OP_WRITE) {
                FD_SET(c->fd, &wfds);
                want = 1;
              }
            }
          } else if (c->kind == 2) {
            if (k->interest & SEL_OP_READ) {
              FD_SET(c->fd, &rfds);
              want = 1;
            }
            if (k->interest & SEL_OP_WRITE) {
              FD_SET(c->fd, &wfds);
              want = 1;
            }
          }
          if (want) {
            cands[ncand].key = k;
            cands[ncand].fd = c->fd;
            ncand++;
#ifdef _WIN32
            (void)maxfd;
#else
            int f = (int)c->fd;
            if (f > maxfd) maxfd = f;
#endif
          }
        }
      }
    }
    pthread_mutex_unlock(&g_sel_mu);

    if (closedflag) {
      throw_chan("java/nio/channels/ClosedSelectorException", "selector closed");
      return 0;
    }
    if (wokenflag) return 0;
    if (!has_keys) return 0;
    if (mode == 0 && ncand == 0) return 0;

    int32_t sliceMs = 0;
    if (mode == 1) {
      sliceMs = 10;
    } else if (mode == 2) {
      uint64_t now = jc_clock_monotonic_ns();
      if (now >= deadline) return 0;
      uint64_t remns = deadline - now;
      uint64_t remms = (remns + 999999ULL) / 1000000ULL;
      sliceMs = remms > 10 ? 10 : (int32_t)remms;
      if (sliceMs < 1) sliceMs = 1;
    }

    if (ncand == 0) {
      if (mode == 0) return 0;
      jc_thread_sleep(sliceMs > 0 ? sliceMs : 1);
      continue;
    }

    struct timeval tv;
    if (mode == 0) {
      tv.tv_sec = 0;
      tv.tv_usec = 0;
    } else {
      tv.tv_sec = sliceMs / 1000;
      tv.tv_usec = (sliceMs % 1000) * 1000;
    }
#ifdef _WIN32
    int rc = select(0, &rfds, &wfds, &efds, &tv);
#else
    int rc = select(maxfd + 1, &rfds, &wfds, &efds, &tv);
#endif
    if (rc < 0) {
      int err = JC_SOCK_ERR();
      if (JC_SOCK_EINTR(err)) continue;
      if (JC_SOCK_EBADF(err)) {
        if (mode == 0) return 0;
        jc_thread_sleep(1);
        continue;
      }
      throw_chan("java/io/IOException", "select failed");
      return 0;
    }
    if (rc == 0) {
      if (mode == 0) return 0;
      continue;
    }

    int32_t total = 0;
    int32_t woken_after = 0;
    pthread_mutex_lock(&g_sel_mu);
    if (s->closed) {
      closedflag = 1;
    } else {
      for (int32_t i = 0; i < ncand; i++) {
        jc_skey *k = cands[i].key;
        if (!k->valid || k->cancelled || k->chan == NULL || k->chan->closed) continue;
        jc_chan *c = k->chan;
        if (c->fd != cands[i].fd || c->fd == JC_INVALID_SOCKET) continue;
        if (s->selected_set != 0 && jc_set_contains(s->selected_set, k->key_obj)) continue;
        int32_t ready = 0;
        if (c->kind == 1) {
          if ((k->interest & SEL_OP_ACCEPT) && FD_ISSET(c->fd, &rfds)) ready |= SEL_OP_ACCEPT;
        } else if (c->kind == 0) {
          if (c->pending_connect) {
            if ((k->interest & SEL_OP_CONNECT) &&
                (FD_ISSET(c->fd, &wfds) || FD_ISSET(c->fd, &efds)))
              ready |= SEL_OP_CONNECT;
          } else if (c->connected) {
            if ((k->interest & SEL_OP_READ) && FD_ISSET(c->fd, &rfds)) ready |= SEL_OP_READ;
            if ((k->interest & SEL_OP_WRITE) && FD_ISSET(c->fd, &wfds)) ready |= SEL_OP_WRITE;
          }
        } else if (c->kind == 2) {
          if ((k->interest & SEL_OP_READ) && FD_ISSET(c->fd, &rfds)) ready |= SEL_OP_READ;
          if ((k->interest & SEL_OP_WRITE) && FD_ISSET(c->fd, &wfds)) ready |= SEL_OP_WRITE;
        }
        if (ready != 0) {
          k->ready = ready;
          if (s->selected_set != 0) jc_set_add(s->selected_set, k->key_obj);
          total++;
        } else {
          k->ready = 0;
        }
      }
      if (s->woken) {
        s->woken = 0;
        woken_after = 1;
      }
    }
    pthread_mutex_unlock(&g_sel_mu);
    if (closedflag) {
      throw_chan("java/nio/channels/ClosedSelectorException", "selector closed");
      return 0;
    }
    if (woken_after && total == 0) return 0;
    if (total > 0) return total;
    if (mode == 0) return 0;
    if (mode == 2 && jc_clock_monotonic_ns() >= deadline) return 0;
  }
}

int32_t jc_selector_selectNow(int64_t selObj) {
  return selector_do_select(selObj, 0, 0);
}
int32_t jc_selector_select(int64_t selObj) {
  return selector_do_select(selObj, 0, 1);
}
int32_t jc_selector_select_timeout(int64_t selObj, int64_t timeoutMs) {
  return selector_do_select(selObj, timeoutMs, 2);
}
