/* java.nio.channels SocketChannel / ServerSocketChannel (IPv4, IPv6, UNIX). */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET jc_sock;
#define JC_SOCK_CLOSE closesocket
#define JC_INVALID_SOCKET INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
typedef int jc_sock;
#define JC_SOCK_CLOSE close
#define JC_INVALID_SOCKET (-1)
#endif

#define CHAN_FAM_UNKNOWN 0
#define CHAN_FAM_4 4
#define CHAN_FAM_6 6
#define CHAN_FAM_UNIX 99

typedef struct jc_chan {
  jc_sock fd;
  int32_t kind; /* 0 SocketChannel, 1 ServerSocketChannel, 2 DatagramChannel */
  int32_t family;
  int32_t closed;
  int32_t connected;
  int32_t bound;
  int32_t blocking;
  int64_t localPath;
  int64_t remotePath;
  int64_t addrObj; /* cached? unused */
} jc_chan;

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

int32_t jc_socketchannel_connect(int64_t o, int64_t addr) {
  jc_chan *c = chan_of(o);
  if (c->closed) throw_chan("java/nio/channels/ClosedChannelException", "closed");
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
    jc_sock fd = chan_socket(c, fam, SOCK_STREAM);
    apply_chan_fd_family(c);
    if (connect(fd, (struct sockaddr *)&ss, sl) != 0) {
      throw_chan("java/net/ConnectException", "connection refused");
      return 0;
    }
    c->family = fam;
    c->connected = 1;
    c->bound = 1;
    chan_fill_inet_addrs(c);
    return 1;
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
    if (connect(fd, (struct sockaddr *)&sun, sl) != 0) {
      throw_chan("java/net/ConnectException", "connection refused");
      return 0;
    }
    c->family = CHAN_FAM_UNIX;
    c->connected = 1;
    c->bound = 1;
    c->remotePath = pathStr;
    c->localPath = str_cstr("");
    return 1;
#else
    throw_chan("java/lang/UnsupportedOperationException", "Unix domain sockets not supported");
    return 0;
#endif
  }
  throw_chan("java/lang/UnsupportedOperationException", "unsupported address");
  return 0;
}

int32_t jc_socketchannel_isConnected(int64_t o) { return chan_of(o)->connected; }
int32_t jc_socketchannel_isConnectionPending(int64_t o) { (void)o; return 0; }
int32_t jc_socketchannel_finishConnect(int64_t o) {
  jc_chan *c = chan_of(o);
  if (!c->connected) throw_chan("java/nio/channels/NotYetConnectedException", "not connected");
  return 1;
}

int32_t jc_chan_read(int64_t o, int64_t bb) {
  jc_chan *c = chan_of(o);
  if (c->closed || c->fd == JC_INVALID_SOCKET) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  int32_t max = 0;
  void *ptr = jc_bb_write_ptr(bb, &max);
  if (max <= 0) return 0;
  ssize_t n;
  do {
    n = recv(c->fd, (char *)ptr, (size_t)max, 0);
  } while (n < 0 && errno == EINTR);
  if (n < 0) throw_chan("java/io/IOException", "read failed");
  if (n == 0) return -1;
  jc_bb_commit_write(bb, (int32_t)n);
  return (int32_t)n;
}

int32_t jc_chan_write(int64_t o, int64_t bb) {
  jc_chan *c = chan_of(o);
  if (c->closed || c->fd == JC_INVALID_SOCKET) throw_chan("java/nio/channels/ClosedChannelException", "closed");
  int32_t max = 0;
  const void *ptr = jc_bb_read_ptr(bb, &max);
  if (max <= 0) return 0;
  ssize_t n;
  do {
    n = send(c->fd, (const char *)ptr, (size_t)max, 0);
  } while (n < 0 && errno == EINTR);
  if (n < 0) throw_chan("java/io/IOException", "write failed");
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
  return jc_socket_wrap_channel((int32_t)c->fd, c->connected, c->bound);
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
      if (errno == EINTR) continue;
      throw_chan("java/io/IOException", "accept failed");
    }
    int64_t ch = chan_new("java/nio/channels/SocketChannel", 0, c->family);
    jc_chan *cc = chan_of(ch);
    cc->fd = fd;
    cc->family = c->family;
    cc->connected = 1;
    cc->bound = 1;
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
void jc_chan_close(int64_t o) {
  if (o == 0) return;
  jc_chan *c = chan_of(o);
  if (!c->closed) {
    if (c->fd != JC_INVALID_SOCKET) JC_SOCK_CLOSE(c->fd);
    c->fd = JC_INVALID_SOCKET;
    c->closed = 1;
  }
}
int64_t jc_chan_configureBlocking(int64_t o, int32_t block) {
  jc_chan *c = chan_of(o);
  c->blocking = block ? 1 : 0;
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
  jc_sockopt_set_fd((int32_t)c->fd, id, val);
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
  return jc_sockopt_get_fd((int32_t)c->fd, id);
}
int64_t jc_chan_supportedOptions(int64_t o) {
  jc_chan *c = chan_of(o);
  return jc_sockopt_supported_items(chan_supported_mask(c->kind));
}
