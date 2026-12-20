/* com.sun.nio.sctp: SCTP channels, server/multi channels, MessageInfo,
   notifications and socket options. Linux kernels expose SCTP directly with
   socket protocol IPPROTO_SCTP, so the implementation uses host sockets when
   the platform supports them and reports UnsupportedOperationException
   otherwise. */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/sctp.h>
#else
typedef int32_t sctp_assoc_t;
#define IPPROTO_SCTP 132
#define SCTP_INIT 0
#define SCTP_SNDRCV 1
#define SCTP_SNDINFO 2
#define SCTP_RCVINFO 3
#define SCTP_INITMSG 2
#define SCTP_NODELAY 3
#define SCTP_SET_PEER_PRIMARY_ADDR 5
#define SCTP_PRIMARY_ADDR 6
#define SCTP_DISABLE_FRAGMENTS 8
#define SCTP_STATUS 14
#define SCTP_FRAGMENT_INTERLEAVE 18
#define SCTP_UNORDERED (1 << 0)
#define MSG_NOTIFICATION 0x8000
#define MSG_EOR 0x80
struct sctp_initmsg { uint16_t sinit_num_ostreams, sinit_max_instreams, sinit_max_attempts, sinit_max_init_timeo; };
struct sctp_sndrcvinfo {
  uint16_t sinfo_stream, sinfo_ssn, sinfo_flags;
  uint32_t sinfo_ppid, sinfo_context, sinfo_timetolive, sinfo_tsn, sinfo_cumtsn;
  sctp_assoc_t sinfo_assoc_id;
};
struct sctp_rcvinfo {
  uint16_t rcv_sid, rcv_ssn, rcv_flags;
  uint32_t rcv_ppid, rcv_tsn, rcv_cumtsn, rcv_context;
  sctp_assoc_t rcv_assoc_id;
};
struct sctp_sndinfo { uint16_t snd_sid, snd_flags; uint32_t snd_ppid, snd_context; sctp_assoc_t snd_assoc_id; };
struct sctp_assoc_change {
  uint16_t sac_type, sac_flags;
  uint32_t sac_length;
  uint16_t sac_state, sac_error, sac_outbound_streams, sac_inbound_streams;
  sctp_assoc_t sac_assoc_id;
  uint8_t sac_info[];
};
struct sctp_paddr_change {
  uint16_t spc_type, spc_flags;
  uint32_t spc_length;
  struct sockaddr_storage spc_aaddr;
  int32_t spc_state, spc_error;
  sctp_assoc_t spc_assoc_id;
} __attribute__((packed, aligned(4)));
struct sctp_send_failed {
  uint16_t ssf_type, ssf_flags;
  uint32_t ssf_length, ssf_error;
  struct sctp_sndrcvinfo ssf_info;
  sctp_assoc_t ssf_assoc_id;
  uint8_t ssf_data[];
};
struct sctp_shutdown_event { uint16_t sse_type, sse_flags; uint32_t sse_length; sctp_assoc_t sse_assoc_id; };
struct sctp_prim { sctp_assoc_t ssp_assoc_id; struct sockaddr_storage ssp_addr; } __attribute__((packed, aligned(4)));
struct sctp_setpeerprim { sctp_assoc_t sspp_assoc_id; struct sockaddr_storage sspp_addr; } __attribute__((packed, aligned(4)));
enum { SCTP_COMM_UP, SCTP_COMM_LOST, SCTP_RESTART, SCTP_SHUTDOWN_COMP, SCTP_CANT_STR_ASSOC };
enum { SCTP_ADDR_AVAILABLE, SCTP_ADDR_UNREACHABLE, SCTP_ADDR_REMOVED, SCTP_ADDR_ADDED, SCTP_ADDR_MADE_PRIM, SCTP_ADDR_CONFIRMED, SCTP_ADDR_POTENTIALLY_FAILED };
enum { SCTP_ASSOC_CHANGE = (1 << 15) + 1, SCTP_PEER_ADDR_CHANGE, SCTP_SEND_FAILED, SCTP_REMOTE_ERROR, SCTP_SHUTDOWN_EVENT };
#endif
#else
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#define SCTP_FD_INVALID ((intptr_t)-1)

typedef intptr_t sctp_fd;
typedef struct sctp_chan sctp_chan;
typedef struct sctp_msginfo sctp_msginfo;

struct sctp_chan {
  sctp_fd fd;
  int32_t kind;      /* 0 channel, 1 server, 2 multi */
  int32_t closed;
  int32_t blocking;
  int32_t bound;
  int32_t connected;
  int32_t pending;
  int32_t socktype;
  int32_t pad;
  int64_t assoc_id;
};

struct sctp_msginfo {
  int64_t address;
  int64_t association;
  int32_t bytes;
  int32_t complete;
  int32_t unordered;
  int32_t ppid;
  int32_t stream;
  int32_t pad;
  int64_t ttl;
  int32_t assoc_id;
  int32_t has_assoc_id;
};

typedef struct sctp_notif {
  int64_t assoc;
  int64_t address;
  int64_t buffer;
  int32_t event;
  int32_t error;
  int32_t stream;
  int32_t pad;
} sctp_notif;

/* ----------------------------------------------------------- helpers */

static int64_t sctp_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}
static char *sctp_utf8(int64_t s) {
  if (!s) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}
static int sctp_class_is(int64_t o, const char *name) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  for (; k; k = k->super) if (k->name && strcmp(k->name, name) == 0) return 1;
  return 0;
}
static int64_t sctp_new_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)jc_alloc(k);
}
static void sctp_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}
static void sctp_unsupported(void) {
  sctp_throw("java/lang/UnsupportedOperationException", "SCTP not supported on this platform");
}
static void sctp_ioe(const char *msg) { sctp_throw("java/io/IOException", msg); }
static int64_t sctp_new_bytes(const uint8_t *p, int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0 && p) memcpy(a->data, p, (size_t)n);
  return (int64_t)(intptr_t)a;
}
static int64_t sctp_java_str(int64_t o) { return o ? o : sctp_str(""); }

static int64_t sctp_set_new(void) {
  int64_t s = sctp_new_obj("java/util/HashSet");
  jc_hashset_init(s);
  return s;
}

static sctp_chan *sctp_chan_of(int64_t o) {
  if (!o) jc_throw_null();
  sctp_chan *c = *(sctp_chan **)((char *)(intptr_t)o + 8);
  if (!c) jc_throw_null();
  return c;
}
static int64_t sctp_make_chan(const char *cls, int32_t kind, int32_t socktype) {
  int64_t o = sctp_new_obj(cls);
  sctp_chan *c = (sctp_chan *)GC_MALLOC(sizeof(sctp_chan));
  memset(c, 0, sizeof *c);
  c->fd = SCTP_FD_INVALID;
  c->kind = kind;
  c->blocking = 1;
  c->socktype = socktype;
  *(sctp_chan **)((char *)(intptr_t)o + 8) = c;
  return o;
}

/* -------------------------------------------------------------- enums */

int64_t jc_sctp_enum(int32_t group, int32_t ord) {
  static const char *const names[3][6] = {
    {"CONTINUE", "RETURN", NULL, NULL, NULL, NULL},
    {"COMM_UP", "COMM_LOST", "RESTART", "SHUTDOWN", "CANT_START", NULL},
    {"ADDR_AVAILABLE", "ADDR_UNREACHABLE", "ADDR_REMOVED", "ADDR_ADDED", "ADDR_MADE_PRIMARY", "ADDR_CONFIRMED"},
  };
  static const int counts[3] = {2, 5, 6};
  static const char *const classes[3] = {
    "com/sun/nio/sctp/HandlerResult",
    "com/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent",
    "com/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent",
  };
  static int64_t cache[3][6];
  if (group < 0 || group > 2) group = 0;
  if (ord < 0 || ord >= counts[group]) ord = 0;
  if (cache[group][ord]) return cache[group][ord];
  int64_t o = sctp_new_obj(classes[group]);
  jc_enum_init(o, sctp_str(names[group][ord]), ord);
  cache[group][ord] = o;
  return o;
}

int64_t jc_sctp_enum_values(int32_t group) {
  static const int counts[3] = {2, 5, 6};
  static const char *const arrays[3] = {
    "[Lcom/sun/nio/sctp/HandlerResult;",
    "[Lcom/sun/nio/sctp/AssociationChangeNotification$AssocChangeEvent;",
    "[Lcom/sun/nio/sctp/PeerAddressChangeNotification$AddressChangeEvent;",
  };
  if (group < 0 || group > 2) group = 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name(arrays[group]), counts[group], 8);
  for (int i = 0; i < counts[group]; i++) ((int64_t *)a->data)[i] = jc_sctp_enum(group, i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_sctp_enum_valueOf(int64_t name, int32_t group) {
  static const char *const names[3][6] = {
    {"CONTINUE", "RETURN", NULL, NULL, NULL, NULL},
    {"COMM_UP", "COMM_LOST", "RESTART", "SHUTDOWN", "CANT_START", NULL},
    {"ADDR_AVAILABLE", "ADDR_UNREACHABLE", "ADDR_REMOVED", "ADDR_ADDED", "ADDR_MADE_PRIMARY", "ADDR_CONFIRMED"},
  };
  static const int counts[3] = {2, 5, 6};
  if (group < 0 || group > 2) group = 0;
  char *s = sctp_utf8(name);
  for (int i = 0; i < counts[group]; i++) if (s && strcmp(s, names[group][i]) == 0) return jc_sctp_enum(group, i);
  sctp_throw("java/lang/IllegalArgumentException", "No enum constant");
  return 0;
}

int64_t jc_sctp_handlerresult_values(void) { return jc_sctp_enum_values(0); }
int64_t jc_sctp_handlerresult_valueOf(int64_t s) { return jc_sctp_enum_valueOf(s, 0); }
int64_t jc_sctp_assocchange_values(void) { return jc_sctp_enum_values(1); }
int64_t jc_sctp_assocchange_valueOf(int64_t s) { return jc_sctp_enum_valueOf(s, 1); }
int64_t jc_sctp_addrchange_values(void) { return jc_sctp_enum_values(2); }
int64_t jc_sctp_addrchange_valueOf(int64_t s) { return jc_sctp_enum_valueOf(s, 2); }

/* --------------------------------------------------------- Association */

void jc_sctp_assoc_init(int64_t o, int32_t id, int32_t maxIn, int32_t maxOut) {
  if (!o) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + 8) = id;
  *(int32_t *)((char *)(intptr_t)o + 16) = maxIn;
  *(int32_t *)((char *)(intptr_t)o + 24) = maxOut;
}
int32_t jc_sctp_assoc_associationID(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 8) : 0; }
int32_t jc_sctp_assoc_maxInboundStreams(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 16) : 0; }
int32_t jc_sctp_assoc_maxOutboundStreams(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 24) : 0; }

static int64_t sctp_make_assoc(int32_t id, int32_t maxIn, int32_t maxOut) {
  int64_t o = sctp_new_obj("com/sun/nio/sctp/Association");
  jc_sctp_assoc_init(o, id, maxIn, maxOut);
  return o;
}

/* ---------------------------------------------------------- MessageInfo */

static sctp_msginfo *sctp_msginfo_of(int64_t o) {
  if (!o) jc_throw_null();
  sctp_msginfo *m = *(sctp_msginfo **)((char *)(intptr_t)o + 8);
  if (!m) jc_throw_null();
  return m;
}
static int64_t sctp_make_msginfo(void) {
  int64_t o = sctp_new_obj("com/sun/nio/sctp/MessageInfo");
  sctp_msginfo *m = (sctp_msginfo *)GC_MALLOC(sizeof(sctp_msginfo));
  memset(m, 0, sizeof *m);
  m->complete = 1;
  *(sctp_msginfo **)((char *)(intptr_t)o + 8) = m;
  return o;
}

static int64_t sctp_msginfo_create(int64_t assoc, int64_t addr, int32_t stream, int requireAssoc) {
  if (stream < 0 || stream > 65536) {
    sctp_throw("java/lang/IllegalArgumentException", "Invalid stream number");
    return 0;
  }
  if (requireAssoc && assoc == 0) {
    sctp_throw("java/lang/IllegalArgumentException", "association cannot be null");
    return 0;
  }
  int64_t o = sctp_make_msginfo();
  sctp_msginfo *m = sctp_msginfo_of(o);
  m->association = assoc;
  m->address = addr;
  m->stream = stream;
  return o;
}

int64_t jc_sctp_msginfo_createOutgoing(int64_t addr, int32_t stream) {
  return sctp_msginfo_create(0, addr, stream, 0);
}
int64_t jc_sctp_msginfo_createOutgoing_assoc(int64_t assoc, int64_t addr, int32_t stream) {
  return sctp_msginfo_create(assoc, addr, stream, 1);
}
int64_t jc_sctp_msginfo_address(int64_t o) { return sctp_msginfo_of(o)->address; }
int64_t jc_sctp_msginfo_association(int64_t o) { return sctp_msginfo_of(o)->association; }
int32_t jc_sctp_msginfo_bytes(int64_t o) { return sctp_msginfo_of(o)->bytes; }
int32_t jc_sctp_msginfo_isComplete(int64_t o) { return sctp_msginfo_of(o)->complete; }
int64_t jc_sctp_msginfo_complete(int64_t o, int32_t v) { sctp_msginfo_of(o)->complete = v != 0; return o; }
int32_t jc_sctp_msginfo_isUnordered(int64_t o) { return sctp_msginfo_of(o)->unordered; }
int64_t jc_sctp_msginfo_unordered(int64_t o, int32_t v) { sctp_msginfo_of(o)->unordered = v != 0; return o; }
int32_t jc_sctp_msginfo_payloadProtocolID(int64_t o) { return sctp_msginfo_of(o)->ppid; }
int64_t jc_sctp_msginfo_setPayloadProtocolID(int64_t o, int32_t v) { sctp_msginfo_of(o)->ppid = v; return o; }
int32_t jc_sctp_msginfo_streamNumber(int64_t o) { return sctp_msginfo_of(o)->stream; }
int64_t jc_sctp_msginfo_setStreamNumber(int64_t o, int32_t v) { sctp_msginfo_of(o)->stream = v; return o; }
int64_t jc_sctp_msginfo_timeToLive(int64_t o) { return sctp_msginfo_of(o)->ttl; }
int64_t jc_sctp_msginfo_setTimeToLive(int64_t o, int64_t v) { sctp_msginfo_of(o)->ttl = v; return o; }

/* ---------------------------------------------------------- options */

static const char *const sctp_opt_names[10] = {
  "SCTP_DISABLE_FRAGMENTS", "SCTP_EXPLICIT_COMPLETE", "SCTP_FRAGMENT_INTERLEAVE",
  "SCTP_INIT_MAXSTREAMS", "SCTP_NODELAY", "SCTP_PRIMARY_ADDR",
  "SCTP_SET_PEER_PRIMARY_ADDR", "SO_SNDBUF", "SO_RCVBUF", "SO_LINGER"
};
static const char *const sctp_opt_types[10] = {
  "Ljava/lang/Boolean;", "Ljava/lang/Boolean;", "Ljava/lang/Integer;",
  "Lcom/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams;", "Ljava/lang/Boolean;",
  "Ljava/net/SocketAddress;", "Ljava/net/SocketAddress;", "Ljava/lang/Integer;",
  "Ljava/lang/Integer;", "Ljava/lang/Integer;"
};

int64_t jc_sctp_option(int32_t id) {
  static int64_t cache[10];
  if (id < 0 || id >= 10) id = 0;
  if (cache[id]) return cache[id];
  int64_t o = sctp_new_obj("com/sun/nio/sctp/SctpStdSocketOption");
  *(int64_t *)((char *)(intptr_t)o + 8) = sctp_str(sctp_opt_names[id]);
  *(int64_t *)((char *)(intptr_t)o + 16) = sctp_str(sctp_opt_types[id]);
  *(int32_t *)((char *)(intptr_t)o + 24) = id;
  cache[id] = o;
  return o;
}
int64_t jc_sctp_opt_name(int64_t o) {
  if (!o) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}
int64_t jc_sctp_opt_type(int64_t o) {
  if (!o) jc_throw_null();
  int64_t s = *(int64_t *)((char *)(intptr_t)o + 16);
  char *d = sctp_utf8(s);
  const char *cls = "java/lang/Object";
  if (d && strstr(d, "Boolean")) cls = "java/lang/Boolean";
  else if (d && strstr(d, "Integer")) cls = "java/lang/Integer";
  else if (d && strstr(d, "InitMaxStreams")) cls = "com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams";
  else if (d && strstr(d, "SocketAddress")) cls = "java/net/SocketAddress";
  return (int64_t)(intptr_t)jc_class_for_name(cls);
}
static int32_t sctp_opt_id(int64_t o) {
  if (!o) jc_throw_null();
  if (sctp_class_is(o, "com/sun/nio/sctp/SctpStdSocketOption"))
    return *(int32_t *)((char *)(intptr_t)o + 24);
  int64_t name = *(int64_t *)((char *)(intptr_t)o + 8);
  char *n = name ? sctp_utf8(name) : NULL;
  for (int i = 0; n && i < 10; i++) if (strcmp(n, sctp_opt_names[i]) == 0) return i;
  sctp_throw("java/lang/UnsupportedOperationException", "unsupported SCTP socket option");
  return -1;
}
/* ------------------------------------------------------- InitMaxStreams */

void jc_sctp_ims_init(int64_t o, int32_t maxIn, int32_t maxOut) {
  if (!o) jc_throw_null();
  *(int32_t *)((char *)(intptr_t)o + 8) = maxIn;
  *(int32_t *)((char *)(intptr_t)o + 16) = maxOut;
}
int64_t jc_sctp_ims_create(int32_t maxIn, int32_t maxOut) {
  if (maxOut < 0 || maxOut > 65535) { sctp_throw("java/lang/IllegalArgumentException", "Invalid maxOutStreams value"); return 0; }
  if (maxIn < 0 || maxIn > 65535) { sctp_throw("java/lang/IllegalArgumentException", "Invalid maxInStreams value"); return 0; }
  int64_t o = sctp_new_obj("com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams");
  jc_sctp_ims_init(o, maxIn, maxOut);
  return o;
}
int32_t jc_sctp_ims_maxInStreams(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 8) : 0; }
int32_t jc_sctp_ims_maxOutStreams(int64_t o) { return o ? *(int32_t *)((char *)(intptr_t)o + 16) : 0; }
int64_t jc_sctp_ims_toString(int64_t o) {
  char buf[128];
  snprintf(buf, sizeof buf, "SctpStandardSocketOptions$InitMaxStreams[maxInStreams:%d,maxOutStreams:%d]",
           jc_sctp_ims_maxInStreams(o), jc_sctp_ims_maxOutStreams(o));
  return sctp_str(buf);
}
int32_t jc_sctp_ims_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!sctp_class_is(b, "com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams")) return 0;
  return jc_sctp_ims_maxInStreams(a) == jc_sctp_ims_maxInStreams(b) &&
         jc_sctp_ims_maxOutStreams(a) == jc_sctp_ims_maxOutStreams(b);
}
int32_t jc_sctp_ims_hashCode(int64_t o) {
  return 7 ^ jc_sctp_ims_maxInStreams(o) ^ jc_sctp_ims_maxOutStreams(o);
}

/* --------------------------------------------------------- notifications */

static sctp_notif *sctp_notif_of(int64_t o) {
  if (!o) jc_throw_null();
  sctp_notif *n = *(sctp_notif **)((char *)(intptr_t)o + 8);
  if (!n) jc_throw_null();
  return n;
}
int64_t jc_sctp_notif_association(int64_t o) { return sctp_notif_of(o)->assoc; }

static int64_t sctp_notif_event_group(int64_t o) {
  sctp_notif *n = sctp_notif_of(o);
  int group = sctp_class_is(o, "com/sun/nio/sctp/AssociationChangeNotification") ? 1 : 2;
  return jc_sctp_enum(group, n->event);
}
int64_t jc_sctp_notif_event(int64_t o) { return sctp_notif_event_group(o); }

int64_t jc_sctp_notif_address(int64_t o) { return sctp_notif_of(o)->address; }
int64_t jc_sctp_notif_buffer(int64_t o) { return sctp_notif_of(o)->buffer; }
int32_t jc_sctp_notif_errorCode(int64_t o) { return sctp_notif_of(o)->error; }
int32_t jc_sctp_notif_streamNumber(int64_t o) { return sctp_notif_of(o)->stream; }
int64_t jc_sctp_handler_continue(int64_t o, int64_t notif, int64_t attachment) {
  (void)o; (void)notif; (void)attachment;
  return jc_sctp_enum(0, 0);
}

void jc_sctp_noop(int64_t o) { (void)o; }
void jc_sctp_exc_init0(int64_t o) { jc_throwable_init(o, sctp_str("")); }
void jc_sctp_exc_init_msg(int64_t o, int64_t msg) { jc_throwable_init(o, msg); }

/* ------------------------------------------------ host socket helpers */

#ifndef _WIN32
static int g_sctp_probe = -1;

static int sctp_host_available(void) {
  if (g_sctp_probe >= 0) return g_sctp_probe;
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_SCTP);
  if (fd < 0) { g_sctp_probe = 0; return 0; }
  close(fd);
  g_sctp_probe = 1;
  return 1;
}

static int sctp_addr_to_sockaddr(int64_t addr, struct sockaddr_storage *ss, socklen_t *len,
                                 int *family, int *portOut) {
  if (!addr || !sctp_class_is(addr, "java/net/InetSocketAddress")) return 0;
  int64_t inet = jc_isaddr_getAddress(addr);
  if (!inet) inet = jc_inet_getByName(jc_isaddr_getHostString(addr));
  if (!inet) return 0;
  unsigned char b[16];
  int32_t blen = jc_inet_bytes(inet, b);
  int port = jc_isaddr_getPort(addr);
  if (portOut) *portOut = port;
  memset(ss, 0, sizeof *ss);
  if (blen == 4) {
    struct sockaddr_in *a = (struct sockaddr_in *)ss;
    a->sin_family = AF_INET;
    a->sin_port = htons((uint16_t)port);
    memcpy(&a->sin_addr, b, 4);
    *len = (socklen_t)sizeof *a;
    *family = 4;
  } else if (blen == 16) {
    struct sockaddr_in6 *a = (struct sockaddr_in6 *)ss;
    a->sin6_family = AF_INET6;
    a->sin6_port = htons((uint16_t)port);
    memcpy(&a->sin6_addr, b, 16);
    a->sin6_scope_id = (uint32_t)jc_inet_getScopeId(inet);
    *len = (socklen_t)sizeof *a;
    *family = 6;
  } else {
    return 0;
  }
  return 1;
}

static int sctp_fd_set_blocking(sctp_fd fd, int blocking) {
  if (fd == SCTP_FD_INVALID) return 0;
  int flags = fcntl((int)fd, F_GETFL, 0);
  if (flags < 0) return 0;
  if (blocking) flags &= ~O_NONBLOCK; else flags |= O_NONBLOCK;
  return fcntl((int)fd, F_SETFL, flags) == 0;
}

static void sctp_chan_ensure_fd(sctp_chan *c, int family) {
  if (c->fd != SCTP_FD_INVALID) return;
  if (!sctp_host_available()) { sctp_unsupported(); return; }
  int af = family == 6 ? AF_INET6 : AF_INET;
  c->fd = (sctp_fd)socket(af, c->socktype, IPPROTO_SCTP);
  if (c->fd == SCTP_FD_INVALID) {
    if (!sctp_host_available()) sctp_unsupported();
    else sctp_ioe("cannot create SCTP socket");
    return;
  }
  sctp_fd_set_blocking(c->fd, c->blocking);
#if defined(__linux__) && defined(SCTP_EVENTS)
  struct sctp_event_subscribe ev;
  memset(&ev, 0, sizeof ev);
  ev.sctp_data_io_event = 1;
  ev.sctp_association_event = 1;
  ev.sctp_address_event = 1;
  ev.sctp_send_failure_event = 1;
  ev.sctp_shutdown_event = 1;
  setsockopt((int)c->fd, IPPROTO_SCTP, SCTP_EVENTS, &ev, (socklen_t)sizeof ev);
#endif
}

static int sctp_fd_family(sctp_chan *c) {
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (c->fd != SCTP_FD_INVALID && getsockname((int)c->fd, (struct sockaddr *)&ss, &sl) == 0 &&
      ss.ss_family == AF_INET6)
    return 6;
  return 4;
}

static int64_t sctp_chan_get_option(sctp_chan *c, int64_t opt) {
  int32_t id = sctp_opt_id(opt);
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  sctp_chan_ensure_fd(c, 4);
  if (c->fd == SCTP_FD_INVALID) return 0;
  int fd = (int)c->fd;
  if (id == 0 || id == 1 || id == 4) {
    if (id == 1) { sctp_throw("java/lang/UnsupportedOperationException", "SCTP_EXPLICIT_COMPLETE not supported"); return 0; }
#ifdef SCTP_DISABLE_FRAGMENTS
    int optname = id == 0 ? SCTP_DISABLE_FRAGMENTS : SCTP_NODELAY;
#else
    int optname = SCTP_NODELAY;
#endif
    int v = 0; socklen_t sl = sizeof v;
    if (getsockopt(fd, IPPROTO_SCTP, optname, &v, &sl) != 0) sctp_ioe("getsockopt failed");
    return v != 0 ? jc_box_true() : jc_box_false();
  }
  if (id == 2) {
    int v = 0; socklen_t sl = sizeof v;
#ifdef SCTP_FRAGMENT_INTERLEAVE
    if (getsockopt(fd, IPPROTO_SCTP, SCTP_FRAGMENT_INTERLEAVE, &v, &sl) != 0) sctp_ioe("getsockopt failed");
#endif
    return jc_box(jc_class_for_name("java/lang/Integer"), v);
  }
  if (id == 3) {
    struct sctp_initmsg im;
    memset(&im, 0, sizeof im);
    socklen_t sl = sizeof im;
    if (getsockopt(fd, IPPROTO_SCTP, SCTP_INITMSG, &im, &sl) != 0) sctp_ioe("getsockopt failed");
    return jc_sctp_ims_create(im.sinit_max_instreams, im.sinit_num_ostreams);
  }
  if (id == 5) {
    struct sctp_prim prim;
    memset(&prim, 0, sizeof prim);
    socklen_t sl = sizeof prim;
    if (getsockopt(fd, IPPROTO_SCTP, SCTP_PRIMARY_ADDR, &prim, &sl) != 0) sctp_ioe("getsockopt failed");
    return jc_make_isaddr_from_sockaddr(&prim.ssp_addr);
  }
  if (id == 6) {
    sctp_throw("java/lang/UnsupportedOperationException", "SCTP_SET_PEER_PRIMARY_ADDR is write-only");
    return 0;
  }
  if (id == 7 || id == 8) {
    int v = 0; socklen_t sl = sizeof v;
    if (getsockopt(fd, SOL_SOCKET, id == 7 ? SO_SNDBUF : SO_RCVBUF, &v, &sl) != 0) sctp_ioe("getsockopt failed");
    return jc_box(jc_class_for_name("java/lang/Integer"), v);
  }
  if (id == 9) {
    struct linger lg; socklen_t sl = sizeof lg;
    int32_t v = -1;
    if (getsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, &sl) == 0 && lg.l_onoff) v = (int32_t)lg.l_linger;
    return jc_box(jc_class_for_name("java/lang/Integer"), v);
  }
  return 0;
}

static int64_t sctp_chan_set_option(sctp_chan *c, int64_t opt, int64_t val) {
  int32_t id = sctp_opt_id(opt);
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  sctp_chan_ensure_fd(c, 4);
  if (c->fd == SCTP_FD_INVALID) return 0;
  int fd = (int)c->fd;
  if (id == 0 || id == 1 || id == 4) {
    if (id == 1) { sctp_throw("java/lang/UnsupportedOperationException", "SCTP_EXPLICIT_COMPLETE not supported"); return 0; }
#ifdef SCTP_DISABLE_FRAGMENTS
    int optname = id == 0 ? SCTP_DISABLE_FRAGMENTS : SCTP_NODELAY;
#else
    int optname = SCTP_NODELAY;
#endif
    int v = val != 0 && jc_unbox(val) != 0 ? 1 : 0;
    if (setsockopt(fd, IPPROTO_SCTP, optname, &v, (socklen_t)sizeof v) != 0) sctp_ioe("setsockopt failed");
    return opt;
  }
  if (id == 2) {
    int v = val != 0 ? (int)jc_unbox(val) : 0;
#ifdef SCTP_FRAGMENT_INTERLEAVE
    if (setsockopt(fd, IPPROTO_SCTP, SCTP_FRAGMENT_INTERLEAVE, &v, (socklen_t)sizeof v) != 0) sctp_ioe("setsockopt failed");
#else
    (void)v;
    sctp_throw("java/lang/UnsupportedOperationException", "SCTP_FRAGMENT_INTERLEAVE not supported");
#endif
    return opt;
  }
  if (id == 3) {
    if (!val || !sctp_class_is(val, "com/sun/nio/sctp/SctpStandardSocketOptions$InitMaxStreams")) {
      sctp_throw("java/lang/IllegalArgumentException", "Invalid SCTP_INIT_MAXSTREAMS value");
      return 0;
    }
    struct sctp_initmsg im;
    memset(&im, 0, sizeof im);
    socklen_t sl = sizeof im;
    getsockopt(fd, IPPROTO_SCTP, SCTP_INITMSG, &im, &sl);
    im.sinit_max_instreams = (uint16_t)jc_sctp_ims_maxInStreams(val);
    im.sinit_num_ostreams = (uint16_t)jc_sctp_ims_maxOutStreams(val);
    if (setsockopt(fd, IPPROTO_SCTP, SCTP_INITMSG, &im, (socklen_t)sizeof im) != 0) sctp_ioe("setsockopt failed");
    return opt;
  }
  if (id == 5 || id == 6) {
    struct sockaddr_storage ss;
    socklen_t sl = 0;
    int fam = 0, port = 0;
    if (!sctp_addr_to_sockaddr(val, &ss, &sl, &fam, &port)) {
      sctp_throw("java/lang/IllegalArgumentException", "Invalid socket address");
      return 0;
    }
    if (id == 5) {
      struct sctp_prim prim;
      memset(&prim, 0, sizeof prim);
      prim.ssp_assoc_id = (sctp_assoc_t)c->assoc_id;
      memcpy(&prim.ssp_addr, &ss, sizeof ss);
      if (setsockopt(fd, IPPROTO_SCTP, SCTP_PRIMARY_ADDR, &prim, (socklen_t)sizeof prim) != 0) sctp_ioe("setsockopt failed");
    } else {
      struct sctp_setpeerprim prim;
      memset(&prim, 0, sizeof prim);
      prim.sspp_assoc_id = (sctp_assoc_t)c->assoc_id;
      memcpy(&prim.sspp_addr, &ss, sizeof ss);
      if (setsockopt(fd, IPPROTO_SCTP, SCTP_SET_PEER_PRIMARY_ADDR, &prim, (socklen_t)sizeof prim) != 0) sctp_ioe("setsockopt failed");
    }
    return opt;
  }
  if (id == 7 || id == 8) {
    int v = val != 0 ? (int)jc_unbox(val) : 0;
    if (setsockopt(fd, SOL_SOCKET, id == 7 ? SO_SNDBUF : SO_RCVBUF, &v, (socklen_t)sizeof v) != 0) sctp_ioe("setsockopt failed");
    return opt;
  }
  if (id == 9) {
    int32_t v = val != 0 ? (int32_t)jc_unbox(val) : 0;
    struct linger lg;
    if (v < 0) { lg.l_onoff = 0; lg.l_linger = 0; }
    else { lg.l_onoff = 1; lg.l_linger = v; }
    if (setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, (socklen_t)sizeof lg) != 0) sctp_ioe("setsockopt failed");
    return opt;
  }
  return opt;
}

static int64_t sctp_chan_local_addrs(sctp_chan *c) {
  int64_t set = sctp_set_new();
  if (c->fd == SCTP_FD_INVALID) return set;
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (getsockname((int)c->fd, (struct sockaddr *)&ss, &sl) == 0 &&
      (ss.ss_family == AF_INET || ss.ss_family == AF_INET6)) {
    int64_t a = jc_make_isaddr_from_sockaddr(&ss);
    if (a) jc_set_add(set, a);
  }
  return set;
}
static int64_t sctp_chan_remote_addrs(sctp_chan *c) {
  int64_t set = sctp_set_new();
  if (c->fd == SCTP_FD_INVALID || !c->connected) return set;
  struct sockaddr_storage ss;
  socklen_t sl = sizeof ss;
  if (getpeername((int)c->fd, (struct sockaddr *)&ss, &sl) == 0 &&
      (ss.ss_family == AF_INET || ss.ss_family == AF_INET6)) {
    int64_t a = jc_make_isaddr_from_sockaddr(&ss);
    if (a) jc_set_add(set, a);
  }
  return set;
}

static void sctp_chan_set_initmsg(int fd, int maxOut, int maxIn) {
  if (maxOut < 0 && maxIn < 0) return;
  struct sctp_initmsg im;
  memset(&im, 0, sizeof im);
  socklen_t sl = sizeof im;
  getsockopt(fd, IPPROTO_SCTP, SCTP_INITMSG, &im, &sl);
  if (maxOut >= 0) im.sinit_num_ostreams = (uint16_t)maxOut;
  if (maxIn >= 0) im.sinit_max_instreams = (uint16_t)maxIn;
  setsockopt(fd, IPPROTO_SCTP, SCTP_INITMSG, &im, (socklen_t)sizeof im);
}

static void sctp_chan_close_fd(sctp_chan *c) {
  if (c->fd != SCTP_FD_INVALID) {
    close((int)c->fd);
    c->fd = SCTP_FD_INVALID;
  }
}

static int sctp_chan_bind_impl(sctp_chan *c, int64_t addr, int backlog, int doListen) {
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  struct sockaddr_storage ss;
  socklen_t sl = 0;
  int fam = 0, port = 0;
  if (!sctp_addr_to_sockaddr(addr, &ss, &sl, &fam, &port)) {
    sctp_throw("java/lang/IllegalArgumentException", "Unsupported address");
    return 0;
  }
  sctp_chan_ensure_fd(c, fam);
  if (c->fd == SCTP_FD_INVALID) return 0;
  if (bind((int)c->fd, (struct sockaddr *)&ss, sl) != 0) {
    sctp_throw("java/io/IOException", "bind failed");
    return 0;
  }
  c->bound = 1;
  if (doListen) {
    if (listen((int)c->fd, backlog > 0 ? backlog : 1) != 0) {
      sctp_throw("java/io/IOException", "listen failed");
      return 0;
    }
  }
  return 1;
}

static int32_t sctp_chan_connect_impl(sctp_chan *c, int64_t addr, int maxOut, int maxIn) {
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  if (c->connected) { sctp_throw("java/nio/channels/AlreadyConnectedException", "already connected"); return 0; }
  struct sockaddr_storage ss;
  socklen_t sl = 0;
  int fam = 0, port = 0;
  if (!sctp_addr_to_sockaddr(addr, &ss, &sl, &fam, &port)) {
    sctp_throw("java/lang/IllegalArgumentException", "Unsupported address");
    return 0;
  }
  sctp_chan_ensure_fd(c, fam);
  if (c->fd == SCTP_FD_INVALID) return 0;
  sctp_chan_set_initmsg((int)c->fd, maxOut, maxIn);
  int rc = connect((int)c->fd, (struct sockaddr *)&ss, sl);
  if (rc == 0) {
    c->connected = 1;
    c->bound = 1;
    c->pending = 0;
    return 1;
  }
  if (errno == EINPROGRESS && !c->blocking) {
    c->pending = 1;
    c->bound = 1;
    return 0;
  }
  sctp_ioe("connect failed");
  return 0;
}

static int64_t sctp_chan_association_impl(sctp_chan *c) {
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  if (c->fd == SCTP_FD_INVALID) return 0;
#ifdef __linux__
  struct sctp_status st;
  memset(&st, 0, sizeof st);
  socklen_t sl = sizeof st;
  if (getsockopt((int)c->fd, IPPROTO_SCTP, SCTP_STATUS, &st, &sl) != 0) return 0;
  c->assoc_id = st.sstat_assoc_id;
  return sctp_make_assoc(st.sstat_assoc_id, st.sstat_instrms, st.sstat_outstrms);
#else
  return 0;
#endif
}

static int32_t sctp_chan_send_impl(sctp_chan *c, int64_t bb, int64_t infoObj) {
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  if (infoObj == 0) jc_throw_null();
  if (c->fd == SCTP_FD_INVALID || !c->connected) {
    sctp_throw("java/nio/channels/NotYetConnectedException", "not connected");
    return 0;
  }
  if (bb == 0) jc_throw_null();
  int32_t max = 0;
  void *p = jc_bb_write_ptr(bb, &max);
  if (max <= 0) return 0;
  sctp_msginfo *mi = sctp_msginfo_of(infoObj);
  struct sctp_sndrcvinfo sinfo;
  memset(&sinfo, 0, sizeof sinfo);
  sinfo.sinfo_stream = (uint16_t)mi->stream;
  sinfo.sinfo_ppid = (uint32_t)mi->ppid;
  sinfo.sinfo_flags = mi->unordered ? SCTP_UNORDERED : 0;
  sinfo.sinfo_timetolive = (uint32_t)(mi->ttl > 0 ? mi->ttl : 0);
  sinfo.sinfo_assoc_id = (sctp_assoc_t)c->assoc_id;
  if (mi->has_assoc_id) sinfo.sinfo_assoc_id = (sctp_assoc_t)mi->assoc_id;
  struct iovec iov;
  iov.iov_base = p;
  iov.iov_len = (size_t)max;
  char cbuf[CMSG_SPACE(sizeof sinfo)];
  memset(cbuf, 0, sizeof cbuf);
  struct msghdr msg;
  memset(&msg, 0, sizeof msg);
  msg.msg_iov = &iov;
  msg.msg_iovlen = 1;
  msg.msg_control = cbuf;
  msg.msg_controllen = sizeof cbuf;
  struct cmsghdr *cm = CMSG_FIRSTHDR(&msg);
  cm->cmsg_level = IPPROTO_SCTP;
  cm->cmsg_type = SCTP_SNDRCV;
  cm->cmsg_len = CMSG_LEN(sizeof sinfo);
  memcpy(CMSG_DATA(cm), &sinfo, sizeof sinfo);
  ssize_t n;
  do { n = sendmsg((int)c->fd, &msg, 0); } while (n < 0 && errno == EINTR);
  if (n < 0) {
    if ((errno == EAGAIN || errno == EWOULDBLOCK) && !c->blocking) return 0;
    sctp_ioe("SCTP send failed");
    return 0;
  }
  jc_bb_commit_write(bb, (int32_t)n);
  return (int32_t)n;
}

static int64_t sctp_call_handler(int64_t handler, int64_t notif, int64_t attachment) {
  if (!handler) return 0;
  jc_class *k = jc_class_of(handler);
  if (!k) return 0;
  const char *desc = "(Lcom/sun/nio/sctp/Notification;Ljava/lang/Object;)Lcom/sun/nio/sctp/HandlerResult;";
  void *fn = NULL;
  jc_class *ik = jc_class_for_name("com/sun/nio/sctp/NotificationHandler");
  if (ik) fn = jc_itab_lookup_opt(k, ik, "handleNotification", desc);
  if (!fn) fn = jc_reflect_method_fn(k, "handleNotification", desc);
  if (!fn) return 0;
  int64_t args[3] = {handler, notif, attachment};
  int64_t res = 0, exc = 0;
  int rc = jc_java_call_caught(fn, 3, args, 1, &res, &exc);
  if (rc == 1) {
    if (exc) jc_throw(exc);
    return 0;
  }
  if (rc != 0 || res == 0) return 0;
  return jc_enum_ordinal(res);
}

static int64_t sctp_make_notif(const char *cls, int64_t assoc, int64_t addr, int64_t buf,
                               int32_t event, int32_t error, int32_t stream) {
  int64_t o = sctp_new_obj(cls);
  sctp_notif *n = (sctp_notif *)GC_MALLOC(sizeof(sctp_notif));
  memset(n, 0, sizeof *n);
  n->assoc = assoc;
  n->address = addr;
  n->buffer = buf;
  n->event = event;
  n->error = error;
  n->stream = stream;
  *(sctp_notif **)((char *)(intptr_t)o + 8) = n;
  return o;
}

static int64_t sctp_decode_notif(const uint8_t *data, int len, sctp_chan *c) {
  if (len < 8) return 0;
  uint16_t type;
  memcpy(&type, data, sizeof type);
  if (type == SCTP_ASSOC_CHANGE && len >= (int)sizeof(struct sctp_assoc_change)) {
    const struct sctp_assoc_change *ac = (const struct sctp_assoc_change *)data;
    int32_t id = (int32_t)ac->sac_assoc_id;
    if (id) c->assoc_id = id;
    int64_t assoc = sctp_make_assoc(id, ac->sac_inbound_streams, ac->sac_outbound_streams);
    int32_t ev = 0;
    switch (ac->sac_state) {
      case SCTP_COMM_UP: ev = 0; break;
      case SCTP_COMM_LOST: ev = 1; break;
      case SCTP_RESTART: ev = 2; break;
      case SCTP_SHUTDOWN_COMP: ev = 3; break;
      case SCTP_CANT_STR_ASSOC: ev = 4; break;
      default: ev = 1;
    }
    return sctp_make_notif("com/sun/nio/sctp/AssociationChangeNotification", assoc, 0, 0, ev, 0, 0);
  }
  if (type == SCTP_PEER_ADDR_CHANGE && len >= (int)sizeof(struct sctp_paddr_change)) {
    const struct sctp_paddr_change *pc = (const struct sctp_paddr_change *)data;
    int32_t id = (int32_t)pc->spc_assoc_id;
    if (id) c->assoc_id = id;
    int64_t assoc = sctp_make_assoc(id, 0, 0);
    int64_t addr = jc_make_isaddr_from_sockaddr(&pc->spc_aaddr);
    int32_t ev = pc->spc_state;
    if (ev < 0 || ev > 5) ev = 1;
    return sctp_make_notif("com/sun/nio/sctp/PeerAddressChangeNotification", assoc, addr, 0, ev, pc->spc_error, 0);
  }
  if (type == SCTP_SEND_FAILED && len >= (int)sizeof(struct sctp_send_failed)) {
    const struct sctp_send_failed *sf = (const struct sctp_send_failed *)data;
    int32_t id = (int32_t)sf->ssf_assoc_id;
    if (id) c->assoc_id = id;
    int64_t assoc = sctp_make_assoc(id, 0, 0);
    size_t off = (size_t)((const uint8_t *)sf->ssf_data - data);
    int32_t dlen = (int32_t)sf->ssf_length - (int32_t)off;
    if (dlen < 0) dlen = 0;
    if ((size_t)dlen > (size_t)(len - (int)off)) dlen = len - (int)off;
    jc_array *ba = (jc_array *)jc_newarray(jc_class_for_name("[B"), dlen, 1);
    if (dlen > 0) memcpy(ba->data, sf->ssf_data, (size_t)dlen);
    int64_t bb = jc_bb_wrap((int64_t)(intptr_t)ba);
    return sctp_make_notif("com/sun/nio/sctp/SendFailedNotification", assoc, 0, bb,
                           0, (int32_t)sf->ssf_error, sf->ssf_info.sinfo_stream);
  }
  if (type == SCTP_SHUTDOWN_EVENT && len >= (int)sizeof(struct sctp_shutdown_event)) {
    const struct sctp_shutdown_event *se = (const struct sctp_shutdown_event *)data;
    int32_t id = (int32_t)se->sse_assoc_id;
    if (id) c->assoc_id = id;
    int64_t assoc = sctp_make_assoc(id, 0, 0);
    return sctp_make_notif("com/sun/nio/sctp/ShutdownNotification", assoc, 0, 0, 0, 0, 0);
  }
  return 0;
}

static int64_t sctp_chan_receive_impl(sctp_chan *c, int64_t bb, int64_t attachment, int64_t handler) {
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  if (c->fd == SCTP_FD_INVALID || !c->connected) {
    sctp_throw("java/nio/channels/NotYetConnectedException", "not connected");
    return 0;
  }
  if (bb == 0) jc_throw_null();
  for (;;) {
    int32_t max = 0;
    void *p = jc_bb_write_ptr(bb, &max);
    if (max <= 0) return 0;
    struct iovec iov;
    iov.iov_base = p;
    iov.iov_len = (size_t)max;
    char cbuf[512];
    memset(cbuf, 0, sizeof cbuf);
    struct sockaddr_storage from;
    memset(&from, 0, sizeof from);
    struct msghdr msg;
    memset(&msg, 0, sizeof msg);
    msg.msg_name = &from;
    msg.msg_namelen = sizeof from;
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = cbuf;
    msg.msg_controllen = sizeof cbuf;
    ssize_t n;
    do { n = recvmsg((int)c->fd, &msg, 0); } while (n < 0 && errno == EINTR);
    if (n < 0) {
      if ((errno == EAGAIN || errno == EWOULDBLOCK) && !c->blocking) return 0;
      if (errno == ECONNRESET) return 0;
      sctp_ioe("SCTP receive failed");
      return 0;
    }
    if (n == 0) return 0;
    if (msg.msg_flags & MSG_NOTIFICATION) {
      int64_t notif = sctp_decode_notif((const uint8_t *)p, (int)n, c);
      if (notif && handler) {
        int64_t hr = sctp_call_handler(handler, notif, attachment);
        if (hr == 1) return 0;
      }
      continue;
    }
    int32_t ppid = 0, stream = 0, unordered = 0, associd = 0;
    for (struct cmsghdr *cm = CMSG_FIRSTHDR(&msg); cm; cm = CMSG_NXTHDR(&msg, cm)) {
      if (cm->cmsg_level != IPPROTO_SCTP) continue;
      if (cm->cmsg_type == SCTP_SNDRCV && cm->cmsg_len >= CMSG_LEN(sizeof(struct sctp_sndrcvinfo))) {
        struct sctp_sndrcvinfo si;
        memcpy(&si, CMSG_DATA(cm), sizeof si);
        stream = si.sinfo_stream;
        ppid = (int32_t)si.sinfo_ppid;
        unordered = (si.sinfo_flags & SCTP_UNORDERED) ? 1 : 0;
        associd = (int32_t)si.sinfo_assoc_id;
      } else if (cm->cmsg_type == SCTP_SNDINFO && cm->cmsg_len >= CMSG_LEN(sizeof(struct sctp_sndinfo))) {
        struct sctp_sndinfo si;
        memcpy(&si, CMSG_DATA(cm), sizeof si);
        stream = si.snd_sid;
        ppid = (int32_t)si.snd_ppid;
        unordered = (si.snd_flags & SCTP_UNORDERED) ? 1 : 0;
        associd = (int32_t)si.snd_assoc_id;
      } else if (cm->cmsg_type == SCTP_RCVINFO && cm->cmsg_len >= CMSG_LEN(sizeof(struct sctp_rcvinfo))) {
        struct sctp_rcvinfo ri;
        memcpy(&ri, CMSG_DATA(cm), sizeof ri);
        stream = ri.rcv_sid;
        ppid = (int32_t)ri.rcv_ppid;
        unordered = (ri.rcv_flags & SCTP_UNORDERED) ? 1 : 0;
        associd = (int32_t)ri.rcv_assoc_id;
      }
    }
    if (associd) c->assoc_id = associd;
    jc_bb_commit_write(bb, (int32_t)n);
    int64_t miObj = sctp_make_msginfo();
    sctp_msginfo *mi = sctp_msginfo_of(miObj);
    mi->bytes = (int32_t)n;
    mi->stream = stream;
    mi->ppid = ppid;
    mi->unordered = unordered;
    mi->complete = 1;
    mi->ttl = 0;
    mi->has_assoc_id = associd != 0;
    mi->assoc_id = associd;
    if (associd) mi->association = sctp_make_assoc(associd, 0, 0);
    if (msg.msg_namelen > 0 && (from.ss_family == AF_INET || from.ss_family == AF_INET6))
      mi->address = jc_make_isaddr_from_sockaddr(&from);
    return miObj;
  }
}

/* --------------------------------------------------------- SctpChannel */

int64_t jc_sctp_channel_open(void) {
  if (!sctp_host_available()) { sctp_unsupported(); return 0; }
  return sctp_make_chan("com/sun/nio/sctp/SctpChannel", 0, SOCK_STREAM);
}
int64_t jc_sctp_channel_open_addr(int64_t addr, int32_t maxOut, int32_t maxIn) {
  int64_t o = jc_sctp_channel_open();
  sctp_chan *c = sctp_chan_of(o);
  sctp_chan_connect_impl(c, addr, maxOut, maxIn);
  return o;
}
int64_t jc_sctp_channel_association(int64_t o) { return sctp_chan_association_impl(sctp_chan_of(o)); }
int64_t jc_sctp_channel_bind(int64_t o, int64_t addr) {
  sctp_chan *c = sctp_chan_of(o);
  sctp_chan_bind_impl(c, addr, 0, 0);
  return o;
}
int64_t jc_sctp_channel_bindAddress(int64_t o, int64_t addr) { (void)addr; return o; }
int64_t jc_sctp_channel_unbindAddress(int64_t o, int64_t addr) {
  (void)o; (void)addr;
  sctp_throw("com/sun/nio/sctp/IllegalUnbindException", "address is not bound");
  return 0;
}
int32_t jc_sctp_channel_connect(int64_t o, int64_t addr) {
  return sctp_chan_connect_impl(sctp_chan_of(o), addr, -1, -1);
}
int32_t jc_sctp_channel_connect_timeout(int64_t o, int64_t addr, int32_t maxOut, int32_t maxIn) {
  return sctp_chan_connect_impl(sctp_chan_of(o), addr, maxOut, maxIn);
}
int32_t jc_sctp_channel_isConnectionPending(int64_t o) { return sctp_chan_of(o)->pending; }
int32_t jc_sctp_channel_finishConnect(int64_t o) {
  sctp_chan *c = sctp_chan_of(o);
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  if (c->connected) return 1;
  if (!c->pending) { sctp_throw("java/nio/channels/NoConnectionPendingException", "no connect pending"); return 0; }
  int err = 0; socklen_t sl = sizeof err;
  if (c->fd == SCTP_FD_INVALID || getsockopt((int)c->fd, SOL_SOCKET, SO_ERROR, &err, &sl) != 0 || err != 0) {
    sctp_ioe("connect failed");
    return 0;
  }
  c->pending = 0;
  c->connected = 1;
  return 1;
}
int64_t jc_sctp_channel_getAllLocalAddresses(int64_t o) { return sctp_chan_local_addrs(sctp_chan_of(o)); }
int64_t jc_sctp_channel_getRemoteAddresses(int64_t o) { return sctp_chan_remote_addrs(sctp_chan_of(o)); }
int64_t jc_sctp_channel_shutdown(int64_t o) {
  sctp_chan *c = sctp_chan_of(o);
  if (c->fd != SCTP_FD_INVALID) shutdown((int)c->fd, SHUT_WR);
  return o;
}
int64_t jc_sctp_channel_getOption(int64_t o, int64_t opt) { return sctp_chan_get_option(sctp_chan_of(o), opt); }
int64_t jc_sctp_channel_setOption(int64_t o, int64_t opt, int64_t val) {
  sctp_chan_set_option(sctp_chan_of(o), opt, val);
  return o;
}
int64_t jc_sctp_channel_supportedOptions(int64_t o) {
  (void)o;
  int64_t set = sctp_set_new();
  for (int i = 0; i < 10; i++) jc_set_add(set, jc_sctp_option(i));
  return set;
}
int32_t jc_sctp_channel_validOps(int64_t o) { (void)o; return 13; }
int64_t jc_sctp_channel_receive(int64_t o, int64_t bb, int64_t att, int64_t handler) {
  return sctp_chan_receive_impl(sctp_chan_of(o), bb, att, handler);
}
int32_t jc_sctp_channel_send(int64_t o, int64_t bb, int64_t info) {
  return sctp_chan_send_impl(sctp_chan_of(o), bb, info);
}
int32_t jc_sctp_channel_isOpen(int64_t o) { return !sctp_chan_of(o)->closed; }
void jc_sctp_channel_close(int64_t o) {
  if (!o) return;
  sctp_chan *c = sctp_chan_of(o);
  if (!c->closed) {
    sctp_chan_close_fd(c);
    c->closed = 1;
    c->connected = 0;
    c->pending = 0;
  }
}
int32_t jc_sctp_channel_isBlocking(int64_t o) { return sctp_chan_of(o)->blocking; }
int64_t jc_sctp_channel_configureBlocking(int64_t o, int32_t block) {
  sctp_chan *c = sctp_chan_of(o);
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return o; }
  c->blocking = block ? 1 : 0;
  sctp_fd_set_blocking(c->fd, c->blocking);
  return o;
}

/* ---------------------------------------------------- SctpServerChannel */

int64_t jc_sctp_server_open(void) {
  if (!sctp_host_available()) { sctp_unsupported(); return 0; }
  return sctp_make_chan("com/sun/nio/sctp/SctpServerChannel", 1, SOCK_STREAM);
}
int64_t jc_sctp_server_accept(int64_t o) {
  sctp_chan *c = sctp_chan_of(o);
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return 0; }
  if (c->fd == SCTP_FD_INVALID) { sctp_throw("java/nio/channels/NotYetBoundException", "not bound"); return 0; }
  for (;;) {
    struct sockaddr_storage ss;
    socklen_t sl = sizeof ss;
    int fd = accept((int)c->fd, (struct sockaddr *)&ss, &sl);
    if (fd < 0) {
      if (errno == EINTR) continue;
      if ((errno == EAGAIN || errno == EWOULDBLOCK) && !c->blocking) return 0;
      sctp_ioe("accept failed");
      return 0;
    }
    int64_t ch = sctp_make_chan("com/sun/nio/sctp/SctpChannel", 0, SOCK_STREAM);
    sctp_chan *cc = sctp_chan_of(ch);
    cc->fd = (sctp_fd)fd;
    cc->connected = 1;
    cc->bound = 1;
    cc->blocking = 1;
    sctp_fd_set_blocking(cc->fd, 1);
    return ch;
  }
}
int64_t jc_sctp_server_bind_backlog(int64_t o, int64_t addr, int32_t backlog) {
  sctp_chan_bind_impl(sctp_chan_of(o), addr, backlog, 1);
  return o;
}
int64_t jc_sctp_server_bind(int64_t o, int64_t addr) {
  sctp_chan_bind_impl(sctp_chan_of(o), addr, 0, 1);
  return o;
}
int64_t jc_sctp_server_bindAddress(int64_t o, int64_t addr) { (void)addr; return o; }
int64_t jc_sctp_server_unbindAddress(int64_t o, int64_t addr) {
  (void)o; (void)addr;
  sctp_throw("com/sun/nio/sctp/IllegalUnbindException", "address is not bound");
  return 0;
}
int64_t jc_sctp_server_getAllLocalAddresses(int64_t o) { return sctp_chan_local_addrs(sctp_chan_of(o)); }
int64_t jc_sctp_server_getOption(int64_t o, int64_t opt) { return sctp_chan_get_option(sctp_chan_of(o), opt); }
int64_t jc_sctp_server_setOption(int64_t o, int64_t opt, int64_t val) {
  sctp_chan_set_option(sctp_chan_of(o), opt, val);
  return o;
}
int64_t jc_sctp_server_supportedOptions(int64_t o) {
  (void)o;
  int64_t set = sctp_set_new();
  for (int i = 0; i < 10; i++) jc_set_add(set, jc_sctp_option(i));
  return set;
}
int32_t jc_sctp_server_validOps(int64_t o) { (void)o; return 16; }
int32_t jc_sctp_server_isOpen(int64_t o) { return !sctp_chan_of(o)->closed; }
void jc_sctp_server_close(int64_t o) {
  if (!o) return;
  sctp_chan *c = sctp_chan_of(o);
  if (!c->closed) { sctp_chan_close_fd(c); c->closed = 1; }
}
int32_t jc_sctp_server_isBlocking(int64_t o) { return sctp_chan_of(o)->blocking; }
int64_t jc_sctp_server_configureBlocking(int64_t o, int32_t block) {
  sctp_chan *c = sctp_chan_of(o);
  if (c->closed) { sctp_throw("java/nio/channels/ClosedChannelException", "closed"); return o; }
  c->blocking = block ? 1 : 0;
  sctp_fd_set_blocking(c->fd, c->blocking);
  return o;
}

/* ----------------------------------------------------- SctpMultiChannel */

int64_t jc_sctp_multi_open(void) {
  if (!sctp_host_available()) { sctp_unsupported(); return 0; }
#ifdef SOCK_SEQPACKET
  return sctp_make_chan("com/sun/nio/sctp/SctpMultiChannel", 2, SOCK_SEQPACKET);
#else
  return sctp_make_chan("com/sun/nio/sctp/SctpMultiChannel", 2, SOCK_STREAM);
#endif
}
int64_t jc_sctp_multi_associations(int64_t o) {
  sctp_chan *c = sctp_chan_of(o);
  int64_t set = sctp_set_new();
  if (c->assoc_id) jc_set_add(set, sctp_make_assoc((int32_t)c->assoc_id, 0, 0));
  return set;
}
int64_t jc_sctp_multi_bind(int64_t o, int64_t addr, int32_t backlog) {
  sctp_chan_bind_impl(sctp_chan_of(o), addr, backlog, 1);
  return o;
}
int64_t jc_sctp_multi_bind0(int64_t o, int64_t addr) {
  sctp_chan_bind_impl(sctp_chan_of(o), addr, 0, 1);
  return o;
}
int64_t jc_sctp_multi_bindAddress(int64_t o, int64_t addr) { (void)addr; return o; }
int64_t jc_sctp_multi_unbindAddress(int64_t o, int64_t addr) {
  (void)o; (void)addr;
  sctp_throw("com/sun/nio/sctp/IllegalUnbindException", "address is not bound");
  return 0;
}
int64_t jc_sctp_multi_getAllLocalAddresses(int64_t o) { return sctp_chan_local_addrs(sctp_chan_of(o)); }
int64_t jc_sctp_multi_getRemoteAddresses(int64_t o, int64_t assoc) { (void)assoc; return sctp_chan_remote_addrs(sctp_chan_of(o)); }
int64_t jc_sctp_multi_shutdown(int64_t o, int64_t assoc) {
  (void)assoc;
  sctp_chan *c = sctp_chan_of(o);
  if (c->fd != SCTP_FD_INVALID) shutdown((int)c->fd, SHUT_WR);
  return o;
}
int64_t jc_sctp_multi_getOption(int64_t o, int64_t opt, int64_t assoc) {
  (void)assoc;
  return sctp_chan_get_option(sctp_chan_of(o), opt);
}
int64_t jc_sctp_multi_setOption(int64_t o, int64_t opt, int64_t val, int64_t assoc) {
  (void)assoc;
  sctp_chan_set_option(sctp_chan_of(o), opt, val);
  return o;
}
int64_t jc_sctp_multi_supportedOptions(int64_t o) {
  (void)o;
  int64_t set = sctp_set_new();
  for (int i = 0; i < 10; i++) jc_set_add(set, jc_sctp_option(i));
  return set;
}
int32_t jc_sctp_multi_validOps(int64_t o) { (void)o; return 5; }
int64_t jc_sctp_multi_receive(int64_t o, int64_t bb, int64_t att, int64_t handler) {
  return sctp_chan_receive_impl(sctp_chan_of(o), bb, att, handler);
}
int32_t jc_sctp_multi_send(int64_t o, int64_t bb, int64_t info) {
  return sctp_chan_send_impl(sctp_chan_of(o), bb, info);
}
int64_t jc_sctp_multi_branch(int64_t o, int64_t assoc) {
  (void)o; (void)assoc;
  sctp_throw("java/lang/UnsupportedOperationException", "branch is not supported");
  return 0;
}
int32_t jc_sctp_multi_isOpen(int64_t o) { return !sctp_chan_of(o)->closed; }
void jc_sctp_multi_close(int64_t o) { jc_sctp_channel_close(o); }
int32_t jc_sctp_multi_isBlocking(int64_t o) { return sctp_chan_of(o)->blocking; }
int64_t jc_sctp_multi_configureBlocking(int64_t o, int32_t block) {
  return jc_sctp_channel_configureBlocking(o, block);
}

#else /* _WIN32 */

/* Windows has no host SCTP stack; keep the value/option surface working and
   report UnsupportedOperationException for socket operations. */
static int sctp_win_unavailable(void) { sctp_unsupported(); return 0; }
#define SCTP_WIN_I64(name) int64_t name() { sctp_unsupported(); return 0; }
#define SCTP_WIN_I32(name) int32_t name() { sctp_unsupported(); return 0; }
#define SCTP_WIN_V(name) void name() { sctp_unsupported(); }
SCTP_WIN_I64(jc_sctp_channel_open) SCTP_WIN_I64(jc_sctp_channel_open_addr)
SCTP_WIN_I64(jc_sctp_channel_association) SCTP_WIN_I64(jc_sctp_channel_bind)
SCTP_WIN_I64(jc_sctp_channel_bindAddress) SCTP_WIN_I64(jc_sctp_channel_unbindAddress)
SCTP_WIN_I32(jc_sctp_channel_connect) SCTP_WIN_I32(jc_sctp_channel_connect_timeout)
SCTP_WIN_I32(jc_sctp_channel_isConnectionPending) SCTP_WIN_I32(jc_sctp_channel_finishConnect)
SCTP_WIN_I64(jc_sctp_channel_getAllLocalAddresses) SCTP_WIN_I64(jc_sctp_channel_getRemoteAddresses)
SCTP_WIN_I64(jc_sctp_channel_shutdown) SCTP_WIN_I64(jc_sctp_channel_getOption)
SCTP_WIN_I64(jc_sctp_channel_setOption) SCTP_WIN_I64(jc_sctp_channel_supportedOptions)
SCTP_WIN_I32(jc_sctp_channel_validOps) SCTP_WIN_I64(jc_sctp_channel_receive)
SCTP_WIN_I32(jc_sctp_channel_send) SCTP_WIN_I32(jc_sctp_channel_isOpen)
SCTP_WIN_V(jc_sctp_channel_close) SCTP_WIN_I32(jc_sctp_channel_isBlocking)
SCTP_WIN_I64(jc_sctp_channel_configureBlocking)
SCTP_WIN_I64(jc_sctp_server_open) SCTP_WIN_I64(jc_sctp_server_accept)
SCTP_WIN_I64(jc_sctp_server_bind_backlog) SCTP_WIN_I64(jc_sctp_server_bind)
SCTP_WIN_I64(jc_sctp_server_bindAddress) SCTP_WIN_I64(jc_sctp_server_unbindAddress)
SCTP_WIN_I64(jc_sctp_server_getAllLocalAddresses) SCTP_WIN_I64(jc_sctp_server_getOption)
SCTP_WIN_I64(jc_sctp_server_setOption) SCTP_WIN_I64(jc_sctp_server_supportedOptions)
SCTP_WIN_I32(jc_sctp_server_validOps) SCTP_WIN_I32(jc_sctp_server_isOpen)
SCTP_WIN_V(jc_sctp_server_close) SCTP_WIN_I32(jc_sctp_server_isBlocking)
SCTP_WIN_I64(jc_sctp_server_configureBlocking)
SCTP_WIN_I64(jc_sctp_multi_open) SCTP_WIN_I64(jc_sctp_multi_associations)
SCTP_WIN_I64(jc_sctp_multi_bind) SCTP_WIN_I64(jc_sctp_multi_bind0)
SCTP_WIN_I64(jc_sctp_multi_bindAddress) SCTP_WIN_I64(jc_sctp_multi_unbindAddress)
SCTP_WIN_I64(jc_sctp_multi_getAllLocalAddresses) SCTP_WIN_I64(jc_sctp_multi_getRemoteAddresses)
SCTP_WIN_I64(jc_sctp_multi_shutdown) SCTP_WIN_I64(jc_sctp_multi_getOption)
SCTP_WIN_I64(jc_sctp_multi_setOption) SCTP_WIN_I64(jc_sctp_multi_supportedOptions)
SCTP_WIN_I32(jc_sctp_multi_validOps) SCTP_WIN_I64(jc_sctp_multi_receive)
SCTP_WIN_I32(jc_sctp_multi_send) SCTP_WIN_I64(jc_sctp_multi_branch)
SCTP_WIN_I32(jc_sctp_multi_isOpen) SCTP_WIN_V(jc_sctp_multi_close)
SCTP_WIN_I32(jc_sctp_multi_isBlocking) SCTP_WIN_I64(jc_sctp_multi_configureBlocking)
#endif

/* Platform-independent helpers referenced from all builds. */
static int64_t sctp_notif_event_any(int64_t o) { return sctp_notif_event_group(o); }
