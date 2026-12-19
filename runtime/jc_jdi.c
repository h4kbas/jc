/* Java Debug Interface (JDI) client runtime over JDWP. */
#include "jc.h"
#include "jc_jni.h"

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define JD_CLOSE closesocket
typedef SOCKET JDiSock;
#define JD_INVALID INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#define JD_CLOSE close
typedef int JDiSock;
#define JD_INVALID (-1)
#endif

/* ------------------------------------------------------------ buffers */
typedef struct JDiBuf { uint8_t *p; int len, cap; } JDiBuf;
static void jb_init(JDiBuf *b) { b->p = NULL; b->len = b->cap = 0; }
static void jb_free(JDiBuf *b) { free(b->p); b->p = NULL; b->len = b->cap = 0; }
static void jb_reserve(JDiBuf *b, int n) {
  if (b->len + n <= b->cap) return;
  int nc = b->cap ? b->cap * 2 : 64;
  while (nc < b->len + n) nc *= 2;
  uint8_t *np = (uint8_t *)realloc(b->p, (size_t)nc);
  if (!np) return;
  b->p = np; b->cap = nc;
}
static void jb_u1(JDiBuf *b, int v) { jb_reserve(b, 1); if (b->p) b->p[b->len++] = (uint8_t)v; }
static void jb_u2(JDiBuf *b, int v) { jb_u1(b, (v >> 8) & 0xff); jb_u1(b, v & 0xff); }
static void jb_u4(JDiBuf *b, int32_t v) {
  jb_u1(b, (v >> 24) & 0xff); jb_u1(b, (v >> 16) & 0xff);
  jb_u1(b, (v >> 8) & 0xff); jb_u1(b, v & 0xff);
}
static void jb_u8(JDiBuf *b, int64_t v) {
  jb_u4(b, (int32_t)((uint64_t)v >> 32)); jb_u4(b, (int32_t)(v & 0xffffffffu));
}
static void jb_bytes(JDiBuf *b, const void *p, int n) {
  if (n <= 0) return;
  jb_reserve(b, n);
  if (b->p) memcpy(b->p + b->len, p, (size_t)n);
  b->len += n;
}
static void jb_cstr(JDiBuf *b, const char *s) {
  if (!s) s = "";
  int n = (int)strlen(s); jb_u4(b, n); jb_bytes(b, s, n);
}
static void jb_utf8_jstr(JDiBuf *b, const char *s) {
  /* Encode standard UTF-8 as modified UTF-8 for JDWP strings. */
  if (!s) { jb_u4(b, 0); return; }
  JDiBuf tmp; jb_init(&tmp);
  const unsigned char *p = (const unsigned char *)s;
  while (*p) {
    uint32_t c;
    if (*p < 0x80) { c = *p++; if (c == 0) { jb_u1(&tmp, 0xC0); jb_u1(&tmp, 0x80); continue; } }
    else if ((*p & 0xE0) == 0xC0 && p[1]) { c = ((*p & 0x1F) << 6) | (p[1] & 0x3F); p += 2; }
    else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) { c = ((*p & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); p += 3; }
    else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
      c = ((*p & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
      p += 4;
      uint16_t u1 = (uint16_t)(0xD800 + ((c - 0x10000) >> 10));
      uint16_t u2 = (uint16_t)(0xDC00 + ((c - 0x10000) & 0x3FF));
      for (int k = 0; k < 2; k++) {
        uint16_t u = k ? u2 : u1;
        jb_u1(&tmp, (int)(0xE0 | (u >> 12))); jb_u1(&tmp, (int)(0x80 | ((u >> 6) & 0x3F)));
        jb_u1(&tmp, (int)(0x80 | (u & 0x3F)));
      }
      continue;
    } else c = *p++;
    if (c < 0x80) jb_u1(&tmp, (int)c);
    else if (c < 0x800) { jb_u1(&tmp, (int)(0xC0 | (c >> 6))); jb_u1(&tmp, (int)(0x80 | (c & 0x3F))); }
    else if (c < 0x10000) { jb_u1(&tmp, (int)(0xE0 | (c >> 12))); jb_u1(&tmp, (int)(0x80 | ((c >> 6) & 0x3F))); jb_u1(&tmp, (int)(0x80 | (c & 0x3F))); }
  }
  jb_u4(b, tmp.len); jb_bytes(b, tmp.p, tmp.len); jb_free(&tmp);
}
static void jb_jstr(JDiBuf *b, int64_t jstr) {
  if (!jstr) { jb_u4(b, 0); return; }
  JDiBuf tmp; jb_init(&tmp);
  jc_string *s = (jc_string *)(intptr_t)jstr;
  for (int32_t i = 0; i < s->length; i++) {
    uint32_t c = s->chars[i];
    if (c == 0) { jb_u1(&tmp, 0xC0); jb_u1(&tmp, 0x80); }
    else if (c < 0x80) jb_u1(&tmp, (int)c);
    else if (c < 0x800) { jb_u1(&tmp, (int)(0xC0 | (c >> 6))); jb_u1(&tmp, (int)(0x80 | (c & 0x3F))); }
    else { jb_u1(&tmp, (int)(0xE0 | (c >> 12))); jb_u1(&tmp, (int)(0x80 | ((c >> 6) & 0x3F))); jb_u1(&tmp, (int)(0x80 | (c & 0x3F))); }
  }
  jb_u4(b, tmp.len); jb_bytes(b, tmp.p, tmp.len); jb_free(&tmp);
}

typedef struct JDiRd { const uint8_t *p; int len, pos; } JDiRd;
static int rd_left(JDiRd *r) { return r->len - r->pos; }
static int rd_u1(JDiRd *r) { if (r->pos >= r->len) return 0; return r->p[r->pos++]; }
static int rd_u2(JDiRd *r) { int hi = rd_u1(r), lo = rd_u1(r); return (hi << 8) | lo; }
static int32_t rd_u4(JDiRd *r) {
  uint32_t v = ((uint32_t)rd_u1(r) << 24) | ((uint32_t)rd_u1(r) << 16) |
               ((uint32_t)rd_u1(r) << 8) | (uint32_t)rd_u1(r);
  return (int32_t)v;
}
static int64_t rd_u8(JDiRd *r) {
  uint64_t hi = (uint32_t)rd_u4(r), lo = (uint32_t)rd_u4(r);
  return (int64_t)((hi << 32) | lo);
}
static char *rd_cstr_alloc(JDiRd *r) {
  int n = rd_u4(r);
  if (n < 0 || n > rd_left(r)) n = rd_left(r);
  char *s = (char *)malloc((size_t)n + 1);
  memcpy(s, r->p + r->pos, (size_t)n);
  s[n] = 0;
  r->pos += n;
  return s;
}
static char *rd_jstr_alloc(JDiRd *r) {
  int n = rd_u4(r);
  if (n < 0 || n > rd_left(r)) n = rd_left(r);
  const uint8_t *p = r->p + r->pos;
  r->pos += n;
  uint16_t *units = (uint16_t *)malloc(sizeof(uint16_t) * (size_t)(n + 2));
  int un = 0;
  for (int i = 0; i < n; ) {
    uint8_t c = p[i++];
    if (c < 0x80) units[un++] = c;
    else if ((c & 0xE0) == 0xC0 && i < n) units[un++] = (uint16_t)(((c & 0x1F) << 6) | (p[i++] & 0x3F));
    else if ((c & 0xF0) == 0xE0 && i + 1 < n) {
      units[un++] = (uint16_t)(((c & 0x0F) << 12) | ((p[i] & 0x3F) << 6) | (p[i + 1] & 0x3F));
      i += 2;
    }
  }
  char *utf = (char *)malloc((size_t)un * 4 + 4);
  int uo = 0;
  for (int i = 0; i < un; i++) {
    uint32_t c = units[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < un && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) {
      uint32_t lo = units[++i];
      c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
    }
    if (c < 0x80) utf[uo++] = (char)c;
    else if (c < 0x800) { utf[uo++] = (char)(0xC0 | (c >> 6)); utf[uo++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { utf[uo++] = (char)(0xE0 | (c >> 12)); utf[uo++] = (char)(0x80 | ((c >> 6) & 0x3F)); utf[uo++] = (char)(0x80 | (c & 0x3F)); }
    else { utf[uo++] = (char)(0xF0 | (c >> 18)); utf[uo++] = (char)(0x80 | ((c >> 12) & 0x3F)); utf[uo++] = (char)(0x80 | ((c >> 6) & 0x3F)); utf[uo++] = (char)(0x80 | (c & 0x3F)); }
  }
  utf[uo] = 0;
  free(units);
  return utf;
}

/* ------------------------------------------------------------ objects */
static int64_t jds(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}
static char *jdu(int64_t s) {
  if (!s) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)malloc((size_t)str->length * 3 + 1);
  if (!out) return NULL;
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
static int64_t jdo(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}
static int64_t jdlist_new(void) {
  int64_t o = jdo("java/util/ArrayList");
  if (o) jc_list_init(o);
  return o;
}
static int64_t jdmap_new(void) {
  int64_t o = jdo("java/util/HashMap");
  if (o) jc_map_init(o);
  return o;
}
static void jdlist_add(int64_t l, int64_t v) { if (l) jc_list_add(l, v); }
static int32_t jdlist_size(int64_t l) { return l ? jc_list_size(l) : 0; }
static int64_t jdlist_get(int64_t l, int32_t i) { return l ? jc_list_get(l, i) : 0; }
static void jdthrow(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

/* ------------------------------------------------------------ states */
enum {
  DS_NONE = 0, DS_MGR, DS_CONN, DS_ARG, DS_VM, DS_TYPE, DS_METHOD, DS_FIELD,
  DS_LOCATION, DS_OBJ, DS_STRING, DS_ARRAY, DS_THREAD, DS_TGROUP, DS_LOADER,
  DS_CLASSOBJ, DS_VALUE, DS_FRAME, DS_LOCAL, DS_EVENTQUEUE, DS_EVENTSET,
  DS_EVENTITER, DS_EVENT, DS_REQMGR, DS_REQUEST, DS_PRIMTYPE, DS_VOID
};
typedef struct JDiVM JDiVM;
typedef struct JDiMirrorNode { int kind; jlong id; int64_t obj; struct JDiMirrorNode *next; } JDiMirrorNode;
typedef struct JDiEventNode { int64_t set; struct JDiEventNode *next; } JDiEventNode;
typedef struct JDiVM {
  int fd;
  int32_t next_id;
  int closed;
  pthread_mutex_t io_mu;
  int64_t vm_obj;
  int64_t event_queue;
  int64_t req_mgr;
  JDiMirrorNode *mirrors;
  JDiEventNode *ev_head, *ev_tail;
  char *version;
  char *name;
  char *description;
  int64_t process_obj;
  int jdwp_major, jdwp_minor;
} JDiVM;
typedef struct JDiState {
  int kind;
  JDiVM *vm;
  jlong id, id2, id3;
  int tag, mods;
  char *s1, *s2, *s3, *s4;
  int64_t o1, o2, o3, o4;
  int64_t n1, n2, n3, n4;
  int a1, a2, a3, a4;
} JDiState;
static JDiState *jdi_state(int64_t o) {
  return o ? (JDiState *)*(void **)((char *)(intptr_t)o + 8) : NULL;
}
static JDiState *jdi_alloc(int64_t o, int kind, JDiVM *vm) {
  JDiState *st = (JDiState *)GC_MALLOC(sizeof(JDiState));
  memset(st, 0, sizeof *st);
  st->kind = kind; st->vm = vm;
  *(JDiState **)((char *)(intptr_t)o + 8) = st;
  return st;
}
static char *jdi_dup(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s);
  char *o = (char *)malloc(n + 1);
  if (o) memcpy(o, s, n + 1);
  return o;
}
static const char *jdi_cls_of(int64_t o) {
  if (!o) return "";
  jc_class *k = jc_class_of(o);
  return k && k->name ? k->name : "";
}

/* --------------------------------------------------------- JDWP client */
static int jd_write_all(JDiSock fd, const void *buf, int n) {
  const char *p = (const char *)buf;
  while (n > 0) {
    int w = (int)send(fd, p, (size_t)n, 0);
    if (w <= 0) { if (w < 0 && errno == EINTR) continue; return -1; }
    p += w; n -= w;
  }
  return 0;
}
static int jd_read_all(JDiSock fd, void *buf, int n) {
  char *p = (char *)buf;
  while (n > 0) {
    int r = (int)recv(fd, p, (size_t)n, 0);
    if (r <= 0) { if (r < 0 && errno == EINTR) continue; return -1; }
    p += r; n -= r;
  }
  return 0;
}

static char *jdi_sig_name(const char *sig);
static int64_t jdi_sig_type_name( const char *sig) { char *n = jdi_sig_name(sig); int64_t s = jds(n); free(n); return s; }

static int64_t jdi_new_prim(int tag, int64_t bits) {
  const char *cls = "jc/JdiInteger";
  const char *iface = "com/sun/jdi/IntegerValue";
  switch (tag) {
    case 'Z': cls = "jc/JdiBoolean"; iface = "com/sun/jdi/BooleanValue"; break;
    case 'B': cls = "jc/JdiByte"; iface = "com/sun/jdi/ByteValue"; break;
    case 'C': cls = "jc/JdiChar"; iface = "com/sun/jdi/CharValue"; break;
    case 'S': cls = "jc/JdiShort"; iface = "com/sun/jdi/ShortValue"; break;
    case 'I': cls = "jc/JdiInteger"; iface = "com/sun/jdi/IntegerValue"; break;
    case 'J': cls = "jc/JdiLong"; iface = "com/sun/jdi/LongValue"; break;
    case 'F': cls = "jc/JdiFloat"; iface = "com/sun/jdi/FloatValue"; break;
    case 'D': cls = "jc/JdiDouble"; iface = "com/sun/jdi/DoubleValue"; break;
    default: cls = "jc/JdiVoid"; iface = "com/sun/jdi/VoidValue"; break;
  }
  (void)iface;
  int64_t o = jdo(cls);
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, tag == 'V' ? DS_VOID : DS_VALUE, NULL);
  st->tag = tag; st->id = bits;
  return o;
}

static int64_t jdi_type_mirror(JDiVM *vm, int tag, jlong id);

static int64_t jdi_obj_mirror(JDiVM *vm, int tag, jlong id) {
  if (id == 0) return 0;
  if (tag == 0) tag = 'L';
  int kind = DS_OBJ;
  const char *cls = "jc/JdiObjectRef";
  if (tag == 's') { kind = DS_STRING; cls = "jc/JdiStringRef"; }
  else if (tag == 't') { kind = DS_THREAD; cls = "jc/JdiThreadRef"; }
  else if (tag == 'g') { kind = DS_TGROUP; cls = "jc/JdiThreadGroupRef"; }
  else if (tag == 'l') { kind = DS_LOADER; cls = "jc/JdiClassLoaderRef"; }
  else if (tag == 'c') { kind = DS_CLASSOBJ; cls = "jc/JdiClassObjectRef"; }
  else if (tag == '[') { kind = DS_ARRAY; cls = "jc/JdiArrayRef"; }
  for (JDiMirrorNode *m = vm->mirrors; m; m = m->next) {
    if (m->kind == kind && m->id == id) return m->obj;
  }
  int64_t o = jdo(cls);
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, kind, vm);
  st->id = id; st->tag = tag;
  JDiMirrorNode *m = (JDiMirrorNode *)GC_MALLOC(sizeof *m);
  m->kind = kind; m->id = id; m->obj = o; m->next = vm->mirrors; vm->mirrors = m;
  return o;
}

static int64_t jdi_type_mirror(JDiVM *vm, int tag, jlong id) {
  if (id == 0) return 0;
  for (JDiMirrorNode *m = vm->mirrors; m; m = m->next) {
    if (m->kind == DS_TYPE && m->id == id) return m->obj;
  }
  const char *cls = "jc/JdiClassType";
  if (tag == 2) cls = "jc/JdiInterfaceType";
  else if (tag == 3) cls = "jc/JdiArrayType";
  int64_t o = jdo(cls);
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_TYPE, vm);
  st->id = id; st->tag = tag;
  JDiMirrorNode *m = (JDiMirrorNode *)GC_MALLOC(sizeof *m);
  m->kind = DS_TYPE; m->id = id; m->obj = o; m->next = vm->mirrors; vm->mirrors = m;
  return o;
}

static int64_t jdi_method_mirror(JDiVM *vm, jlong cls, jlong mid, const char *name,
                                 const char *sig, int mods) {
  if (mid == 0) return 0;
  int64_t o = jdo("jc/JdiMethod");
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_METHOD, vm);
  st->id = mid; st->id2 = cls; st->s1 = jdi_dup(name); st->s2 = jdi_dup(sig); st->mods = mods;
  return o;
}
static int64_t jdi_field_mirror(JDiVM *vm, jlong cls, jlong fid, const char *name,
                                const char *sig, int mods) {
  if (fid == 0) return 0;
  int64_t o = jdo("jc/JdiField");
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_FIELD, vm);
  st->id = fid; st->id2 = cls; st->s1 = jdi_dup(name); st->s2 = jdi_dup(sig); st->mods = mods;
  return o;
}
static int64_t jdi_location_mirror(JDiVM *vm, jlong cls, jlong mid, jlong index) {
  if (cls == 0) return 0;
  int64_t o = jdo("jc/JdiLocation");
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_LOCATION, vm);
  st->id = cls; st->id2 = mid; st->id3 = index;
  return o;
}

static int64_t jdi_create_event(JDiVM *vm, int kind, JDiRd *r) {
  const char *cls = "jc/JdiEvent";
  int ver = -1;
  int64_t ev = 0;
  int64_t thread = 0, cid = 0, mid = 0, index = 0;
  char *sig = NULL;
  int typeTag = 0, status = 0, reqid = 0;
  int64_t exc = 0;
  switch (kind) {
    case 2: case 1: case 40: case 41: case 42: {
      reqid = rd_u4(r);
      thread = rd_u8(r);
      typeTag = rd_u1(r);
      cid = rd_u8(r);
      mid = rd_u8(r);
      index = rd_u8(r);
      if (kind == 42) { int t = rd_u1(r); (void)t; /* return value: skip based on tag */ }
      if (kind == 2) cls = "jc/JdiBreakpointEvent";
      else if (kind == 1) cls = "jc/JdiStepEvent";
      else if (kind == 40) cls = "jc/JdiMethodEntryEvent";
      else if (kind == 41) cls = "jc/JdiMethodExitEvent";
      else cls = "jc/JdiMethodExitEvent";
      break;
    }
    case 90:
      reqid = rd_u4(r);
      thread = rd_u8(r);
      cls = "jc/JdiVMStartEvent";
      break;
    case 99:
      reqid = rd_u4(r);
      cls = "jc/JdiVMDeathEvent";
      break;
    case 8: case 10: {
      reqid = rd_u4(r);
      thread = rd_u8(r);
      typeTag = rd_u1(r);
      cid = rd_u8(r);
      sig = rd_jstr_alloc(r);
      if (kind == 8) { status = rd_u4(r); cls = "jc/JdiClassPrepareEvent"; }
      else cls = "jc/JdiClassLoadEvent";
      break;
    }
    case 6:
      reqid = rd_u4(r); thread = rd_u8(r); cls = "jc/JdiThreadStartEvent"; break;
    case 7:
      reqid = rd_u4(r); thread = rd_u8(r); cls = "jc/JdiThreadDeathEvent"; break;
    case 9:
      reqid = rd_u4(r); cid = rd_u8(r); sig = rd_jstr_alloc(r); cls = "jc/JdiClassUnloadEvent"; break;
    case 4: {
      reqid = rd_u4(r); thread = rd_u8(r);
      typeTag = rd_u1(r); cid = rd_u8(r); mid = rd_u8(r); index = rd_u8(r);
      int et = rd_u1(r); exc = rd_u8(r); (void)et;
      typeTag = rd_u1(r); int64_t ccid = rd_u8(r); int64_t cmid = rd_u8(r); int64_t ci = rd_u8(r);
      (void)ccid; (void)cmid; (void)ci;
      cls = "jc/JdiExceptionEvent";
      break;
    }
    default:
      reqid = rd_u4(r);
      cls = "jc/JdiEvent";
      break;
  }
  ev = jdo(cls);
  if (!ev) { free(sig); return 0; }
  JDiState *st = jdi_alloc(ev, DS_EVENT, vm);
  st->id = reqid; st->id2 = thread; st->id3 = cid;
  st->n1 = mid; st->n2 = index; st->tag = typeTag; st->a1 = kind; st->a2 = status;
  st->s1 = sig ? jdi_dup(sig) : NULL;
  free(sig);
  (void)ver; (void)exc;
  return ev;
}

static void jdi_handle_event_packet(JDiVM *vm, const uint8_t *data, int len) {
  JDiRd r = {data, len, 0};
  int suspend = rd_u1(&r);
  int count = rd_u4(&r);
  int64_t list = jdlist_new();
  for (int i = 0; i < count; i++) {
    int kind = rd_u1(&r);
    int64_t ev = jdi_create_event(vm, kind, &r);
    if (ev) jdlist_add(list, ev);
  }
  int64_t es = jdo("jc/JdiEventSet");
  if (!es) return;
  JDiState *st = jdi_alloc(es, DS_EVENTSET, vm);
  st->a1 = suspend; st->o1 = list;
  JDiEventNode *n = (JDiEventNode *)GC_MALLOC(sizeof *n);
  n->set = es; n->next = NULL;
  if (vm->ev_tail) vm->ev_tail->next = n; else vm->ev_head = n;
  vm->ev_tail = n;
}

static int jdi_command_v(JDiVM *vm, int cmdset, int cmd, JDiBuf *req, JDiBuf *rep) {
  if (!vm || vm->fd == JD_INVALID || vm->closed) return 40;
  pthread_mutex_lock(&vm->io_mu);
  int32_t id = vm->next_id++;
  JDiBuf pkt; jb_init(&pkt);
  jb_u4(&pkt, 11 + (req ? req->len : 0)); jb_u4(&pkt, id); jb_u1(&pkt, 0);
  jb_u1(&pkt, cmdset); jb_u1(&pkt, cmd);
  if (req && req->len) jb_bytes(&pkt, req->p, req->len);
  int rc = jd_write_all(vm->fd, pkt.p, pkt.len);
  jb_free(&pkt);
  int err = 0;
  while (rc == 0) {
    uint8_t hdr[11];
    if (jd_read_all(vm->fd, hdr, 11) != 0) { err = 40; vm->closed = 1; break; }
    int len = ((int)hdr[0] << 24) | ((int)hdr[1] << 16) | ((int)hdr[2] << 8) | hdr[3];
    int32_t rid = ((int32_t)hdr[4] << 24) | ((int32_t)hdr[5] << 16) | ((int32_t)hdr[6] << 8) | hdr[7];
    int flags = hdr[8], cs = hdr[9], c = hdr[10];
    if (len < 11 || len > 64 * 1024 * 1024) { err = 40; vm->closed = 1; break; }
    uint8_t *data = NULL;
    if (len > 11) {
      data = (uint8_t *)malloc((size_t)(len - 11));
      if (!data || jd_read_all(vm->fd, data, len - 11) != 0) { free(data); err = 40; vm->closed = 1; break; }
    }
    if ((flags & 0x80) == 0) {
      if (cs == 64 && c == 100) jdi_handle_event_packet(vm, data, len - 11);
      free(data);
      continue;
    }
    if (rid != id) { free(data); continue; }
    err = ((int)hdr[9] << 8) | hdr[10];
    if (rep) {
      jb_init(rep);
      jb_bytes(rep, data, len - 11);
    }
    free(data);
    break;
  }
  pthread_mutex_unlock(&vm->io_mu);
  return err;
}

static int jdi_command(JDiVM *vm, int cmdset, int cmd, JDiBuf *req, JDiRd *out, JDiBuf *outbuf) {
  JDiBuf rep; jb_init(&rep);
  int err = jdi_command_v(vm, cmdset, cmd, req, &rep);
  *outbuf = rep;
  out->p = rep.p; out->len = rep.len; out->pos = 0;
  return err;
}

static void jdi_fetch_version(JDiVM *vm) {
  JDiBuf rep; JDiRd r; int err = jdi_command(vm, 1, 1, NULL, &r, &rep);
  if (err != 0) { vm->description = jdi_dup("jc"); vm->version = jdi_dup("21"); vm->name = jdi_dup("jc"); return; }
  char *desc = rd_jstr_alloc(&r);
  vm->jdwp_major = rd_u4(&r); vm->jdwp_minor = rd_u4(&r);
  char *ver = rd_jstr_alloc(&r);
  char *name = rd_jstr_alloc(&r);
  vm->description = jdi_dup(desc); vm->version = jdi_dup(ver); vm->name = jdi_dup(name);
  free(desc); free(ver); free(name); jb_free(&rep);
}

static int64_t jdi_vm_wrap(int fd) {
  JDiVM *vm = (JDiVM *)GC_MALLOC(sizeof(JDiVM));
  memset(vm, 0, sizeof *vm);
  vm->fd = fd; vm->next_id = 1;
  pthread_mutex_init(&vm->io_mu, NULL);
  int64_t vm_obj = jdo("jc/JdiVM");
  if (!vm_obj) return 0;
  JDiState *vst = jdi_alloc(vm_obj, DS_VM, vm);
  vst->id = vm_obj;
  vm->vm_obj = vm_obj;
  vm->event_queue = jdo("jc/JdiEventQueue");
  JDiState *eq = jdi_alloc(vm->event_queue, DS_EVENTQUEUE, vm);
  eq->o1 = vm_obj;
  vm->req_mgr = jdo("jc/JdiRequestManager");
  JDiState *rm = jdi_alloc(vm->req_mgr, DS_REQMGR, vm);
  rm->o1 = vm_obj; rm->o2 = jdlist_new();
  jdi_fetch_version(vm);
  return vm_obj;
}

static int jdi_connect(const char *host, int port) {
  if (!host || !*host) host = "127.0.0.1";
  char pbuf[32]; snprintf(pbuf, sizeof pbuf, "%d", port);
  struct addrinfo hints, *res = NULL;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC; hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, pbuf, &hints, &res) != 0 || !res) return -1;
  JDiSock fd = JD_INVALID;
  for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
    fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (fd == JD_INVALID) continue;
    if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
    JD_CLOSE(fd); fd = JD_INVALID;
  }
  freeaddrinfo(res);
  if (fd == JD_INVALID) return -1;
  if (jd_write_all(fd, "JDWP-Handshake", 14) != 0) { JD_CLOSE(fd); return -1; }
  char hs[14];
  if (jd_read_all(fd, hs, 14) != 0 || memcmp(hs, "JDWP-Handshake", 14) != 0) { JD_CLOSE(fd); return -1; }
  return (int)fd;
}

/* ------------------------------------------------------- signature helpers */
static char *jdi_sig_name(const char *sig) {
  if (!sig) return strdup("");
  if (sig[0] == '[') {
    int dims = 0;
    const char *p = sig;
    while (*p == '[') { dims++; p++; }
    char *base = jdi_sig_name(p);
    size_t n = strlen(base) + (size_t)dims * 2 + 1;
    char *out = (char *)malloc(n);
    strcpy(out, base);
    for (int i = 0; i < dims; i++) strcat(out, "[]");
    free(base);
    return out;
  }
  if (sig[0] == 'L') {
    size_t n = strlen(sig);
    char *out = (char *)malloc(n + 1);
    size_t j = 0;
    for (size_t i = 1; i < n && sig[i] != ';'; i++) out[j++] = sig[i] == '/' ? '.' : sig[i];
    out[j] = 0;
    return out;
  }
  switch (sig[0]) {
    case 'Z': return strdup("boolean");
    case 'B': return strdup("byte");
    case 'C': return strdup("char");
    case 'S': return strdup("short");
    case 'I': return strdup("int");
    case 'J': return strdup("long");
    case 'F': return strdup("float");
    case 'D': return strdup("double");
    case 'V': return strdup("void");
  }
  return strdup(sig);
}

static int64_t jdi_parse_value(JDiVM *vm, JDiRd *r, int *tagout) {
  int tag = rd_u1(r);
  if (tagout) *tagout = tag;
  if (tag == 0) return 0;
  switch (tag) {
    case 'Z': case 'B': return jdi_new_prim(tag, (int8_t)rd_u1(r));
    case 'C': return jdi_new_prim(tag, rd_u2(r));
    case 'S': return jdi_new_prim(tag, (int16_t)rd_u2(r));
    case 'I': return jdi_new_prim(tag, rd_u4(r));
    case 'J': return jdi_new_prim(tag, rd_u8(r));
    case 'F': return jdi_new_prim(tag, (int64_t)(uint32_t)rd_u4(r));
    case 'D': return jdi_new_prim(tag, rd_u8(r));
    case 'V': return jdi_new_prim(tag, 0);
    default: {
      int64_t id = rd_u8(r);
      return jdi_obj_mirror(vm, tag, id);
    }
  }
}
static int64_t jdi_read_value_raw(JDiRd *r, int *tagout) {
  int tag = rd_u1(r);
  if (tagout) *tagout = tag;
  if (tag == 0) return 0;
  switch (tag) {
    case 'Z': case 'B': return (int8_t)rd_u1(r);
    case 'C': return rd_u2(r);
    case 'S': return (int16_t)rd_u2(r);
    case 'I': return rd_u4(r);
    case 'J': return rd_u8(r);
    case 'F': return (int64_t)(uint32_t)rd_u4(r);
    case 'D': return rd_u8(r);
    default: return rd_u8(r);
  }
}
static char jdi_value_tag(int64_t v) {
  JDiState *st = jdi_state(v);
  if (!st) return 'L';
  if (st->kind == DS_VALUE || st->kind == DS_VOID) return (char)st->tag;
  if (st->kind == DS_STRING) return 's';
  if (st->kind == DS_THREAD) return 't';
  if (st->kind == DS_TGROUP) return 'g';
  if (st->kind == DS_LOADER) return 'l';
  if (st->kind == DS_CLASSOBJ) return 'c';
  if (st->kind == DS_ARRAY) return '[';
  return 'L';
}
static void jdi_write_value(JDiBuf *b, int64_t v) {
  char tag = jdi_value_tag(v);
  if (v == 0) { jb_u1(b, 0); return; }
  JDiState *st = jdi_state(v);
  jb_u1(b, tag);
  if (tag == 'L' || tag == '[' || tag == 's' || tag == 't' || tag == 'g' || tag == 'l' || tag == 'c')
    jb_u8(b, st ? st->id : 0);
  else if (tag == 'Z' || tag == 'B') jb_u1(b, (int)(st ? st->id : 0));
  else if (tag == 'C' || tag == 'S') jb_u2(b, (int)(st ? st->id : 0));
  else if (tag == 'I' || tag == 'F') jb_u4(b, (uint32_t)(st ? st->id : 0));
  else if (tag == 'J' || tag == 'D') jb_u8(b, st ? st->id : 0);
  else if (tag == 'V') { /* no payload */ }
}
static void jdi_write_untagged(JDiBuf *b, int64_t v) {
  char tag = jdi_value_tag(v);
  JDiState *st = jdi_state(v);
  if (tag == 'L' || tag == '[' || tag == 's' || tag == 't' || tag == 'g' || tag == 'l' || tag == 'c')
    jb_u8(b, st ? st->id : 0);
  else if (tag == 'Z' || tag == 'B') jb_u1(b, (int)(st ? st->id : 0));
  else if (tag == 'C' || tag == 'S') jb_u2(b, (int)(st ? st->id : 0));
  else if (tag == 'I' || tag == 'F') jb_u4(b, (uint32_t)(st ? st->id : 0));
  else if (tag == 'J' || tag == 'D') jb_u8(b, st ? st->id : 0);
}

/* ------------------------------------------------------- connector args */
typedef struct JDiArgDef { const char *name, *label, *desc, *defval; int kind; int min, max; } JDiArgDef;
static int64_t jdi_make_arg(const JDiArgDef *d) {
  const char *cls = d->kind == 1 ? "jc/JdiIntArg" : (d->kind == 2 ? "jc/JdiBoolArg" : "jc/JdiStringArg");
  int64_t o = jdo(cls);
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_ARG, NULL);
  st->s1 = jdi_dup(d->name); st->s2 = jdi_dup(d->label);
  st->s3 = jdi_dup(d->desc); st->s4 = jdi_dup(d->defval);
  st->a1 = d->kind; st->a2 = d->min; st->a3 = d->max;
  return o;
}
static int64_t jdi_make_connector(int kind) {
  const char *cls = kind == 0 ? "jc/JdiLaunchConnector" : (kind == 1 ? "jc/JdiAttachConnector" : "jc/JdiListenConnector");
  int64_t o = jdo(cls);
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_CONN, NULL);
  st->a1 = kind;
  if (kind == 0) { st->s1 = jdi_dup("com.sun.jdi.CommandLineLaunch"); st->s2 = jdi_dup("Runs a target VM with a command line launcher"); st->s3 = jdi_dup("dt_socket"); }
  else if (kind == 1) { st->s1 = jdi_dup("com.sun.jdi.SocketAttach"); st->s2 = jdi_dup("Attaches by socket to other VMs"); st->s3 = jdi_dup("dt_socket"); }
  else { st->s1 = jdi_dup("com.sun.jdi.SocketListen"); st->s2 = jdi_dup("Listens for connections from other VMs"); st->s3 = jdi_dup("dt_socket"); }
  return o;
}
static int64_t jdi_arg_map_get(int64_t map, const char *key) {
  if (!map) return 0;
  return jc_map_get(map, jds(key));
}
static char *jdi_arg_value(int64_t map, const char *key, const char *def) {
  int64_t arg = jdi_arg_map_get(map, key);
  JDiState *st = jdi_state(arg);
  if (st && st->s4 && st->s4[0]) return jdi_dup(st->s4);
  return jdi_dup(def ? def : "");
}
static int32_t jdi_arg_int(int64_t map, const char *key, int32_t def) {
  char *v = jdi_arg_value(map, key, NULL);
  int32_t r = (v && *v) ? atoi(v) : def;
  free(v);
  return r;
}

int64_t jc_jdi_bootstrap(void) {
  static int64_t mgr;
  if (mgr) return mgr;
  mgr = jdo("jc/JdiManager");
  if (!mgr) return 0;
  JDiState *st = jdi_alloc(mgr, DS_MGR, NULL);
  st->o1 = jdlist_new();
  jdlist_add(st->o1, jdi_make_connector(0));
  jdlist_add(st->o1, jdi_make_connector(1));
  jdlist_add(st->o1, jdi_make_connector(2));
  st->o2 = jdlist_new();
  return mgr;
}
int64_t jc_jdi_vmm_allConnectors(int64_t self) {
  JDiState *st = jdi_state(self);
  return st ? st->o1 : 0;
}
int64_t jc_jdi_vmm_launchingConnectors(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  for (int i = 0; i < jdlist_size(st ? st->o1 : 0); i++) {
    int64_t c = jdlist_get(st->o1, i);
    JDiState *cs = jdi_state(c);
    if (cs && cs->a1 == 0) jdlist_add(out, c);
  }
  return out;
}
int64_t jc_jdi_vmm_attachingConnectors(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  for (int i = 0; i < jdlist_size(st ? st->o1 : 0); i++) {
    int64_t c = jdlist_get(st->o1, i);
    JDiState *cs = jdi_state(c);
    if (cs && cs->a1 == 1) jdlist_add(out, c);
  }
  return out;
}
int64_t jc_jdi_vmm_listeningConnectors(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  for (int i = 0; i < jdlist_size(st ? st->o1 : 0); i++) {
    int64_t c = jdlist_get(st->o1, i);
    JDiState *cs = jdi_state(c);
    if (cs && cs->a1 == 2) jdlist_add(out, c);
  }
  return out;
}
int64_t jc_jdi_vmm_defaultConnector(int64_t self) {
  JDiState *st = jdi_state(self);
  return st && st->o1 ? jdlist_get(st->o1, 0) : 0;
}
int64_t jc_jdi_vmm_connectedVMs(int64_t self) {
  JDiState *st = jdi_state(self);
  return st ? st->o2 : 0;
}
int32_t jc_jdi_vmm_major(int64_t self) { (void)self; return 21; }
int32_t jc_jdi_vmm_minor(int64_t self) { (void)self; return 0; }

/* ------------------------------------------------------------- connectors */
int64_t jc_jdi_conn_name(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s1) : 0; }
int64_t jc_jdi_conn_description(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s2) : 0; }
int64_t jc_jdi_conn_transport(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s3) : 0; }
int64_t jc_jdi_conn_transport_obj(int64_t self) {
  JDiState *st = jdi_state(self);
  if (!st) return 0;
  int64_t o = jdo("jc/JdiTransport");
  if (!o) return 0;
  JDiState *ts = jdi_alloc(o, DS_CONN, NULL);
  ts->s1 = jdi_dup(st->s3 ? st->s3 : "dt_socket");
  return o;
}
int64_t jc_jdi_transport_name(int64_t self) {
  JDiState *st = jdi_state(self);
  return st ? jds(st->s1) : 0;
}
int64_t jc_jdi_conn_defaultArguments(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t map = jdmap_new();
  if (!st) return map;
  JDiArgDef defs[8];
  int n = 0;
  if (st->a1 == 0) {
    defs[n++] = (JDiArgDef){"main", "Main class", "Initial class to be given as a command-line argument", "", 0, 0, 0};
    defs[n++] = (JDiArgDef){"options", "Options", "Command-line options", "", 0, 0, 0};
    defs[n++] = (JDiArgDef){"home", "Home", "Path to JDK home", "", 0, 0, 0};
    defs[n++] = (JDiArgDef){"vmexec", "VM executable", "Path to java executable", "java", 0, 0, 0};
    defs[n++] = (JDiArgDef){"suspend", "Suspend", "Suspend before VM start", "true", 2, 0, 0};
  } else {
    defs[n++] = (JDiArgDef){"hostname", "Hostname", "Hostname of target VM", "localhost", 0, 0, 0};
    defs[n++] = (JDiArgDef){"port", "Port", "Port to connect to/listen on", "", 1, 0, 65535};
    defs[n++] = (JDiArgDef){"timeout", "Timeout", "Connection timeout in milliseconds", "", 1, 0, 0};
    if (st->a1 == 2) defs[n++] = (JDiArgDef){"localAddress", "Local address", "Local address to bind", "", 0, 0, 0};
  }
  for (int i = 0; i < n; i++) {
    int64_t arg = jdi_make_arg(&defs[i]);
    jc_map_put(map, jds(defs[i].name), arg);
  }
  return map;
}
int64_t jc_jdi_conn_attach(int64_t self, int64_t args) {
  JDiState *st = jdi_state(self);
  if (!st) return 0;
  char *host = jdi_arg_value(args, "hostname", "localhost");
  int port = jdi_arg_int(args, "port", 0);
  if (port <= 0) {
    char *addr = jdi_arg_value(args, "address", "");
    if (*addr) { char *c = strrchr(addr, ':'); if (c) port = atoi(c + 1); else port = atoi(addr); }
    free(addr);
  }
  free(host);
  char *h2 = jdi_arg_value(args, "hostname", "localhost");
  int fd = port > 0 ? jdi_connect(h2, port) : -1;
  free(h2);
  if (fd < 0) { jdthrow("java/io/IOException", "unable to connect to target VM"); return 0; }
  int64_t vm = jdi_vm_wrap(fd);
  if (vm) {
    int64_t bm = jc_jdi_bootstrap();
    JDiState *bst = jdi_state(bm);
    if (bst && bst->o2) jdlist_add(bst->o2, vm);
  }
  return vm;
}
int64_t jc_jdi_conn_startListening(int64_t self, int64_t args) {
  JDiState *st = jdi_state(self);
  if (!st) return 0;
  int port = jdi_arg_int(args, "port", 0);
  struct sockaddr_in sin;
  memset(&sin, 0, sizeof sin);
  sin.sin_family = AF_INET; sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  sin.sin_port = htons((uint16_t)port);
  int fd = (int)socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) { jdthrow("java/io/IOException", "socket failed"); return 0; }
  int one = 1;
  setsockopt((JDiSock)fd, SOL_SOCKET, SO_REUSEADDR, (char *)&one, sizeof one);
  if (bind((JDiSock)fd, (struct sockaddr *)&sin, sizeof sin) != 0 || listen((JDiSock)fd, 1) != 0) {
    JD_CLOSE((JDiSock)fd); jdthrow("java/io/IOException", "listen failed"); return 0;
  }
  socklen_t sl = sizeof sin;
  getsockname((JDiSock)fd, (struct sockaddr *)&sin, &sl);
  st->n1 = ntohs(sin.sin_port);
  st->n2 = fd;
  char buf[64]; snprintf(buf, sizeof buf, "%d", (int)st->n1);
  return jds(buf);
}
int64_t jc_jdi_conn_accept(int64_t self, int64_t args) {
  (void)args;
  JDiState *st = jdi_state(self);
  if (!st || st->n2 <= 0) return 0;
  JDiSock c = accept((JDiSock)st->n2, NULL, NULL);
  if (c == JD_INVALID) return 0;
  if (jd_write_all(c, "JDWP-Handshake", 14) != 0) { JD_CLOSE(c); return 0; }
  char hs[14];
  if (jd_read_all(c, hs, 14) != 0) { JD_CLOSE(c); return 0; }
  return jdi_vm_wrap((int)c);
}
void jc_jdi_conn_stopListening(int64_t self, int64_t args) {
  (void)args;
  JDiState *st = jdi_state(self);
  if (st && st->n2 > 0) { JD_CLOSE((JDiSock)st->n2); st->n2 = 0; }
}

typedef struct JDiLaunch {
  int fd;
  int pid;
  int stdin_fd, stdout_fd, stderr_fd;
  char **argv;
  int argc;
} JDiLaunch;

#ifndef _WIN32
typedef struct JDiTeeShared {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int port;
  int open_streams;
} JDiTeeShared;

typedef struct JDiTee {
  int read_fd, write_fd;
  JDiTeeShared *shared;
  int linelen;
  char line[4096];
} JDiTee;

static void jdi_tee_scan_line(JDiTeeShared *sh, const char *line) {
  char *p = strstr(line, "address:");
  if (!p) return;
  p += 8;
  while (*p == ' ' || *p == '\t' || *p == '*') p++;
  char *colon = strrchr(p, ':');
  if (colon) p = colon + 1;
  while (*p == ' ' || *p == '\t') p++;
  int port = atoi(p);
  if (port > 0 && sh->port <= 0) {
    sh->port = port;
    pthread_cond_broadcast(&sh->cv);
  }
}

static void *jdi_stream_tee(void *arg) {
  JDiTee *t = (JDiTee *)arg;
  char buf[512];
  for (;;) {
    ssize_t r = read(t->read_fd, buf, sizeof buf);
    if (r < 0 && errno == EINTR) continue;
    if (r <= 0) break;
    int off = 0;
    while (off < r) {
      ssize_t w = write(t->write_fd, buf + off, (size_t)(r - off));
      if (w < 0 && errno == EINTR) continue;
      if (w <= 0) break;
      off += (int)w;
    }
    pthread_mutex_lock(&t->shared->mu);
    for (ssize_t i = 0; i < r; i++) {
      char c = buf[i];
      if (c == '\n') {
        t->line[t->linelen] = 0;
        jdi_tee_scan_line(t->shared, t->line);
        t->linelen = 0;
      } else if (c != '\r') {
        if (t->linelen < (int)sizeof(t->line) - 1) t->line[t->linelen++] = c;
      }
    }
    pthread_mutex_unlock(&t->shared->mu);
  }
  close(t->read_fd);
  close(t->write_fd);
  pthread_mutex_lock(&t->shared->mu);
  t->shared->open_streams--;
  pthread_cond_broadcast(&t->shared->cv);
  pthread_mutex_unlock(&t->shared->mu);
  return NULL;
}

static int jdi_split_opts(char *s, char **out, int max) {
  int n = 0;
  char *p = s;
  while (*p && n < max) {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (!*p) break;
    char *start = p, *w = p;
    char quote = 0;
    while (*p) {
      char c = *p++;
      if (quote) {
        if (c == quote) { quote = 0; continue; }
        if (c == '\\' && quote == '"' && *p) c = *p++;
        *w++ = c;
      } else if (c == '\'' || c == '"') {
        quote = c;
      } else if (c == '\\' && *p) {
        *w++ = *p++;
      } else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        break;
      } else {
        *w++ = c;
      }
    }
    *w = 0;
    out[n++] = start;
  }
  return n;
}

static char *jdi_strdup_c(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s) + 1;
  char *o = (char *)malloc(n);
  if (o) memcpy(o, s, n);
  return o;
}

static int jdi_spawn_and_attach(const char *mainv, const char *opts, const char *vmexec,
                                const char *home, int suspend, JDiLaunch *out) {
  memset(out, 0, sizeof *out);
  out->fd = -1; out->pid = -1;
  out->stdin_fd = out->stdout_fd = out->stderr_fd = -1;
  int is_path = mainv && mainv[0] && access(mainv, X_OK) == 0;
  char exe_buf[4096];
  const char *exe = NULL;
  if (is_path) {
    exe = mainv;
  } else {
    const char *vm = (vmexec && *vmexec) ? vmexec : "java";
    if (home && *home && strchr(vm, '/') == NULL) {
      snprintf(exe_buf, sizeof exe_buf, "%s/bin/%s", home, vm);
      if (access(exe_buf, X_OK) == 0) exe = exe_buf;
    }
    if (!exe) exe = vm;
  }
  char *opts_copy = jdi_strdup_c(opts ? opts : "");
  char *optv[64];
  int optc = jdi_split_opts(opts_copy, optv, 64);
  char **argv = (char **)malloc(sizeof(char *) * 70);
  if (!argv) { free(opts_copy); return -1; }
  int ai = 0;
  argv[ai++] = jdi_strdup_c(exe);
  char agent[256];
  snprintf(agent, sizeof agent,
           "-agentlib:jdwp=transport=dt_socket,server=y,suspend=%s,address=127.0.0.1:0",
           suspend ? "y" : "n");
  argv[ai++] = jdi_strdup_c(agent);
  for (int i = 0; i < optc && ai < 66; i++) argv[ai++] = jdi_strdup_c(optv[i]);
  if (!is_path && mainv && *mainv && ai < 67) argv[ai++] = jdi_strdup_c(mainv);
  argv[ai] = NULL;
  int argc = ai;
  free(opts_copy);

  int in_pipe[2] = {-1, -1}, out_pipe[2] = {-1, -1}, err_pipe[2] = {-1, -1};
  int proc_out[2] = {-1, -1}, proc_err[2] = {-1, -1};
  if (pipe(in_pipe) || pipe(out_pipe) || pipe(err_pipe) || pipe(proc_out) || pipe(proc_err)) {
    for (int i = 0; i < 2; i++) {
      if (in_pipe[i] >= 0) close(in_pipe[i]);
      if (out_pipe[i] >= 0) close(out_pipe[i]);
      if (err_pipe[i] >= 0) close(err_pipe[i]);
      if (proc_out[i] >= 0) close(proc_out[i]);
      if (proc_err[i] >= 0) close(proc_err[i]);
    }
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    return -1;
  }
  pid_t pid = fork();
  if (pid == 0) {
    dup2(in_pipe[0], 0);
    dup2(out_pipe[1], 1);
    dup2(err_pipe[1], 2);
    close(in_pipe[0]); close(in_pipe[1]);
    close(out_pipe[0]); close(out_pipe[1]);
    close(err_pipe[0]); close(err_pipe[1]);
    close(proc_out[0]); close(proc_out[1]);
    close(proc_err[0]); close(proc_err[1]);
    execvp(argv[0], argv);
    _exit(127);
  }
  close(in_pipe[0]);
  close(out_pipe[1]);
  close(err_pipe[1]);
  if (pid < 0) {
    close(in_pipe[1]); close(out_pipe[0]); close(err_pipe[0]);
    close(proc_out[0]); close(proc_out[1]);
    close(proc_err[0]); close(proc_err[1]);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    return -1;
  }
  JDiTeeShared *sh = (JDiTeeShared *)calloc(1, sizeof *sh);
  JDiTee *tout = (JDiTee *)calloc(1, sizeof *tout);
  JDiTee *terr = (JDiTee *)calloc(1, sizeof *terr);
  if (!sh || !tout || !terr) {
    free(sh); free(tout); free(terr);
    kill(pid, SIGKILL);
    int st; waitpid(pid, &st, 0);
    close(in_pipe[1]); close(out_pipe[0]); close(err_pipe[0]);
    close(proc_out[0]); close(proc_out[1]);
    close(proc_err[0]); close(proc_err[1]);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    return -1;
  }
  pthread_mutex_init(&sh->mu, NULL);
  pthread_cond_init(&sh->cv, NULL);
  sh->open_streams = 2;
  tout->read_fd = out_pipe[0];
  tout->write_fd = proc_out[1];
  tout->shared = sh;
  terr->read_fd = err_pipe[0];
  terr->write_fd = proc_err[1];
  terr->shared = sh;
  pthread_t th;
  if (pthread_create(&th, NULL, jdi_stream_tee, tout) == 0) {
    pthread_detach(th);
  } else {
    close(out_pipe[0]);
    close(proc_out[1]);
    pthread_mutex_lock(&sh->mu);
    sh->open_streams--;
    pthread_cond_broadcast(&sh->cv);
    pthread_mutex_unlock(&sh->mu);
  }
  if (pthread_create(&th, NULL, jdi_stream_tee, terr) == 0) {
    pthread_detach(th);
  } else {
    close(err_pipe[0]);
    close(proc_err[1]);
    pthread_mutex_lock(&sh->mu);
    sh->open_streams--;
    pthread_cond_broadcast(&sh->cv);
    pthread_mutex_unlock(&sh->mu);
  }
  int port = 0;
  struct timespec deadline;
  clock_gettime(CLOCK_REALTIME, &deadline);
  deadline.tv_sec += 10;
  pthread_mutex_lock(&sh->mu);
  while (sh->port <= 0 && sh->open_streams > 0) {
    if (pthread_cond_timedwait(&sh->cv, &sh->mu, &deadline) == ETIMEDOUT) break;
  }
  port = sh->port;
  pthread_mutex_unlock(&sh->mu);
  if (port <= 0) {
    kill(pid, SIGKILL);
    int st; waitpid(pid, &st, 0);
    close(in_pipe[1]); close(proc_out[0]); close(proc_err[0]);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    return -1;
  }
  int fd = jdi_connect("127.0.0.1", port);
  if (fd < 0) {
    kill(pid, SIGKILL);
    int st; waitpid(pid, &st, 0);
    close(in_pipe[1]); close(proc_out[0]); close(proc_err[0]);
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    return -1;
  }
  out->fd = fd;
  out->pid = (int)pid;
  out->stdin_fd = in_pipe[1];
  out->stdout_fd = proc_out[0];
  out->stderr_fd = proc_err[0];
  out->argv = argv;
  out->argc = argc;
  return 0;
}
#else
static int jdi_spawn_and_attach(const char *mainv, const char *opts, const char *vmexec,
                                const char *home, int suspend, JDiLaunch *out) {
  (void)mainv; (void)opts; (void)vmexec; (void)home; (void)suspend;
  memset(out, 0, sizeof *out);
  out->fd = -1; out->pid = -1;
  out->stdin_fd = out->stdout_fd = out->stderr_fd = -1;
  return -1;
}
#endif

int64_t jc_jdi_conn_launch(int64_t self, int64_t args) {
  JDiState *st = jdi_state(self);
  if (!st) return 0;
  char *mainv = jdi_arg_value(args, "main", "");
  char *opts = jdi_arg_value(args, "options", "");
  char *vmexec = jdi_arg_value(args, "vmexec", "java");
  char *home = jdi_arg_value(args, "home", "");
  char *susp = jdi_arg_value(args, "suspend", "true");
  int suspend = !(strcmp(susp, "false") == 0 || strcmp(susp, "0") == 0);
  JDiLaunch launch;
  int rc = jdi_spawn_and_attach(mainv, opts, vmexec, home, suspend, &launch);
  free(mainv); free(opts); free(vmexec); free(home); free(susp);
  if (rc != 0) {
    jdthrow("java/io/IOException", "unable to launch target VM");
    return 0;
  }
  int64_t vm = jdi_vm_wrap(launch.fd);
  if (vm) {
    JDiState *vs = jdi_state(vm);
    if (vs && vs->vm) {
      vs->vm->process_obj = jc_process_from_fds(launch.pid, launch.stdin_fd,
                                                launch.stdout_fd, launch.stderr_fd,
                                                launch.argv, launch.argc);
    }
    int64_t bm = jc_jdi_bootstrap();
    JDiState *bst = jdi_state(bm);
    if (bst && bst->o2) jdlist_add(bst->o2, vm);
  } else {
#ifndef _WIN32
    kill((pid_t)launch.pid, SIGKILL);
    int status = 0;
    waitpid((pid_t)launch.pid, &status, 0);
#endif
    if (launch.stdin_fd >= 0) JD_CLOSE((JDiSock)launch.stdin_fd);
    if (launch.stdout_fd >= 0) JD_CLOSE((JDiSock)launch.stdout_fd);
    if (launch.stderr_fd >= 0) JD_CLOSE((JDiSock)launch.stderr_fd);
    if (launch.fd >= 0) JD_CLOSE((JDiSock)launch.fd);
  }
  if (launch.argv) {
    for (int i = 0; i < launch.argc; i++) free(launch.argv[i]);
    free(launch.argv);
  }
  return vm;
}

int64_t jc_jdi_vm_process(int64_t self) {
  JDiState *st = jdi_state(self);
  return st && st->vm ? st->vm->process_obj : 0;
}

int64_t jc_jdi_arg_name(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s1) : 0; }
int64_t jc_jdi_arg_label(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s2) : 0; }
int64_t jc_jdi_arg_description(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s3) : 0; }
int64_t jc_jdi_arg_value(int64_t self) { JDiState *st = jdi_state(self); return st ? jds(st->s4) : 0; }
void jc_jdi_arg_setValue(int64_t self, int64_t val) {
  JDiState *st = jdi_state(self);
  if (!st) return;
  char *u = jdu(val); if (!u) u = jdi_dup("");
  if (st->s4) free(st->s4);
  st->s4 = jdi_dup(u);
}
int32_t jc_jdi_arg_isValid(int64_t self, int64_t val) {
  JDiState *st = jdi_state(self);
  if (!st) return 0;
  char *u = jdu(val); if (!u) return 0;
  if (st->a1 == 1) {
    char *end = NULL; long v = strtol(u, &end, 10);
    if (!end || *end || u[0] == 0) return 0;
    if (st->a3 && (v < st->a2 || v > st->a3)) return 0;
  } else if (st->a1 == 2) {
    if (!(!strcmp(u, "true") || !strcmp(u, "false"))) return 0;
  }
  return 1;
}
int32_t jc_jdi_arg_isRequired(int64_t self) { (void)self; return 0; }
int64_t jc_jdi_intarg_min(int64_t self) { JDiState *st = jdi_state(self); return st ? st->a2 : 0; }
int64_t jc_jdi_intarg_max(int64_t self) { JDiState *st = jdi_state(self); return st ? st->a3 : 0; }

/* --------------------------------------------------------------- VM */
void jc_jdi_vm_dispose(int64_t self) {
  JDiState *st = jdi_state(self);
  if (!st || !st->vm) return;
  JDiBuf rep; JDiRd r;
  if (!st->vm->closed) jdi_command(st->vm, 1, 6, NULL, &r, &rep);
  jb_free(&rep);
  if (st->vm->fd != JD_INVALID) { JD_CLOSE((JDiSock)st->vm->fd); st->vm->fd = JD_INVALID; }
  st->vm->closed = 1;
}
int64_t jc_jdi_vm_version(int64_t self) { JDiState *st = jdi_state(self); return st && st->vm ? jds(st->vm->version) : 0; }
int64_t jc_jdi_vm_name(int64_t self) { JDiState *st = jdi_state(self); return st && st->vm ? jds(st->vm->name) : 0; }
int64_t jc_jdi_vm_description(int64_t self) { JDiState *st = jdi_state(self); return st && st->vm ? jds(st->vm->description) : 0; }
int64_t jc_jdi_vm_eventQueue(int64_t self) { JDiState *st = jdi_state(self); return st && st->vm ? st->vm->event_queue : 0; }
int64_t jc_jdi_vm_eventRequestManager(int64_t self) { JDiState *st = jdi_state(self); return st && st->vm ? st->vm->req_mgr : 0; }
void jc_jdi_vm_suspend(int64_t self) {
  JDiState *st = jdi_state(self); if (!st || !st->vm) return;
  JDiBuf rep; JDiRd r; jdi_command(st->vm, 1, 8, NULL, &r, &rep); jb_free(&rep);
}
void jc_jdi_vm_resume(int64_t self) {
  JDiState *st = jdi_state(self); if (!st || !st->vm) return;
  JDiBuf rep; JDiRd r; jdi_command(st->vm, 1, 9, NULL, &r, &rep); jb_free(&rep);
}
void jc_jdi_vm_exit(int64_t self, int32_t code) {
  JDiState *st = jdi_state(self); if (!st || !st->vm) return;
  JDiBuf req; jb_init(&req); jb_u4(&req, code);
  JDiBuf rep; JDiRd r; jdi_command(st->vm, 1, 10, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}
int64_t jc_jdi_vm_allClasses(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  if (!st || !st->vm) return out;
  JDiBuf rep; JDiRd r; int err = jdi_command(st->vm, 1, 3, NULL, &r, &rep);
  if (err) return out;
  int n = rd_u4(&r);
  for (int i = 0; i < n; i++) {
    int tag = rd_u1(&r); jlong id = rd_u8(&r); char *sig = rd_jstr_alloc(&r); int stt = rd_u4(&r);
    (void)stt;
    int64_t t = jdi_type_mirror(st->vm, tag, id);
    JDiState *ts = jdi_state(t);
    if (ts && !ts->s1) ts->s1 = jdi_dup(sig);
    jdlist_add(out, t);
    free(sig);
  }
  jb_free(&rep);
  return out;
}
int64_t jc_jdi_vm_classesByName(int64_t self, int64_t name) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  if (!st || !st->vm) return out;
  char *nm = jdu(name); if (!nm) return out;
  JDiBuf req; jb_init(&req);
  /* convert dotted name to signature Lpkg/Class; */
  size_t ln = strlen(nm);
  char *sig = (char *)malloc(ln + 4);
  sig[0] = 'L';
  for (size_t i = 0; i < ln; i++) sig[i + 1] = nm[i] == '.' ? '/' : nm[i];
  sig[ln + 1] = ';'; sig[ln + 2] = 0;
  jb_utf8_jstr(&req, sig);
  JDiBuf rep; JDiRd r; int err = jdi_command(st->vm, 1, 2, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) {
      int tag = rd_u1(&r); jlong id = rd_u8(&r); int stt = rd_u4(&r); (void)stt;
      int64_t t = jdi_type_mirror(st->vm, tag, id);
      JDiState *ts = jdi_state(t);
      if (ts && !ts->s1) ts->s1 = jdi_dup(sig);
      jdlist_add(out, t);
    }
  }
  free(sig); free(nm); jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_vm_allThreads(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  if (!st || !st->vm) return out;
  JDiBuf rep; JDiRd r; int err = jdi_command(st->vm, 1, 4, NULL, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) jdlist_add(out, jdi_obj_mirror(st->vm, 't', rd_u8(&r)));
  }
  jb_free(&rep);
  return out;
}
int64_t jc_jdi_vm_topLevelThreadGroups(int64_t self) {
  JDiState *st = jdi_state(self);
  int64_t out = jdlist_new();
  if (!st || !st->vm) return out;
  JDiBuf rep; JDiRd r; int err = jdi_command(st->vm, 1, 5, NULL, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) jdlist_add(out, jdi_obj_mirror(st->vm, 'g', rd_u8(&r)));
  }
  jb_free(&rep);
  return out;
}
int64_t jc_jdi_vm_mirrorOfString(int64_t self, int64_t str) {
  JDiState *st = jdi_state(self);
  if (!st || !st->vm) return 0;
  JDiBuf req; jb_init(&req); jb_jstr(&req, str);
  JDiBuf rep; JDiRd r; int err = jdi_command(st->vm, 1, 11, &req, &r, &rep);
  int64_t out = 0;
  if (!err) out = jdi_obj_mirror(st->vm, 's', rd_u8(&r));
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_vm_mirrorOfInt(int64_t self, int32_t v) { (void)self; return jdi_new_prim('I', (uint32_t)v); }
int64_t jc_jdi_vm_mirrorOfLong(int64_t self, int64_t v) { (void)self; return jdi_new_prim('J', v); }
int64_t jc_jdi_vm_mirrorOfBool(int64_t self, int32_t v) { (void)self; return jdi_new_prim('Z', v ? 1 : 0); }
int64_t jc_jdi_vm_mirrorOfByte(int64_t self, int32_t v) { (void)self; return jdi_new_prim('B', (int8_t)v); }
int64_t jc_jdi_vm_mirrorOfChar(int64_t self, int32_t v) { (void)self; return jdi_new_prim('C', (uint16_t)v); }
int64_t jc_jdi_vm_mirrorOfShort(int64_t self, int32_t v) { (void)self; return jdi_new_prim('S', (int16_t)v); }
int64_t jc_jdi_vm_mirrorOfFloat(int64_t self, int64_t bits) { (void)self; return jdi_new_prim('F', (uint32_t)bits); }
int64_t jc_jdi_vm_mirrorOfDouble(int64_t self, int64_t bits) { (void)self; return jdi_new_prim('D', bits); }
int64_t jc_jdi_vm_mirrorOfVoid(int64_t self) { (void)self; return jdi_new_prim('V', 0); }
int32_t jc_jdi_vm_canBeModified(int64_t self) { (void)self; return 1; }
int32_t jc_jdi_vm_canGetBytecodes(int64_t self) { (void)self; return 1; }
int32_t jc_jdi_vm_canRedefineClasses(int64_t self) { (void)self; return 1; }
int32_t jc_jdi_vm_canPopFrames(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canWatchFieldAccess(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canWatchFieldModification(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetMonitorInfo(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetOwnedMonitorInfo(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetCurrentContendedMonitor(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetSourceDebugExtension(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canForceEarlyReturn(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetInstanceInfo(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetMethodReturnValues(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canUseInstanceFilters(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canGetConstantPool(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_vm_canRequestVMDeathEvent(int64_t self) { (void)self; return 0; }

/* --------------------------------------------- reference types/methods */
static void jdi_ensure_sig(JDiState *ts) {
  if (!ts || !ts->vm || ts->s1) return;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 1, &req, &r, &rep);
  if (!err) { char *sig = rd_jstr_alloc(&r); ts->s1 = jdi_dup(sig); free(sig); }
  jb_free(&req); jb_free(&rep);
}
int64_t jc_jdi_ref_signature(int64_t self) {
  JDiState *ts = jdi_state(self);
  jdi_ensure_sig(ts);
  return ts && ts->s1 ? jds(ts->s1) : 0;
}
int64_t jc_jdi_ref_name(int64_t self) {
  JDiState *ts = jdi_state(self);
  jdi_ensure_sig(ts);
  if (!ts || !ts->s1) return 0;
  char *n = jdi_sig_name(ts->s1);
  int64_t s = jds(n); free(n); return s;
}
int64_t jc_jdi_ref_classLoader(int64_t self) {
  JDiState *ts = jdi_state(self);
  if (!ts || !ts->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 2, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { int64_t id = rd_u8(&r); out = id ? jdi_obj_mirror(ts->vm, 'l', id) : 0; }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_ref_classObject(int64_t self) {
  JDiState *ts = jdi_state(self);
  if (!ts || !ts->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 11, &req, &r, &rep);
  int64_t out = 0;
  if (!err) out = jdi_obj_mirror(ts->vm, 'c', rd_u8(&r));
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_ref_modifiers(int64_t self) {
  JDiState *ts = jdi_state(self);
  if (!ts || !ts->vm) return ts ? ts->mods : 0;
  if (ts->mods) return ts->mods;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 3, &req, &r, &rep);
  if (!err) ts->mods = rd_u4(&r);
  jb_free(&req); jb_free(&rep);
  return ts->mods;
}
int32_t jc_jdi_ref_status(int64_t self) {
  JDiState *ts = jdi_state(self);
  if (!ts || !ts->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 9, &req, &r, &rep);
  int32_t out = 0;
  if (!err) out = rd_u4(&r);
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_ref_isPrepared(int64_t self) { return (jc_jdi_ref_status(self) & 2) != 0; }
int32_t jc_jdi_ref_isVerified(int64_t self) { return (jc_jdi_ref_status(self) & 1) != 0; }
int32_t jc_jdi_ref_isInitialized(int64_t self) { return (jc_jdi_ref_status(self) & 4) != 0; }
int64_t jc_jdi_ref_sourceName(int64_t self) {
  JDiState *ts = jdi_state(self);
  if (!ts || !ts->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 7, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { char *s = rd_jstr_alloc(&r); out = jds(s); free(s); }
  jb_free(&req); jb_free(&rep);
  if (!err) return out;
  jdthrow("com/sun/jdi/AbsentInformationException", "no source file info");
  return 0;
}
int64_t jc_jdi_ref_sourceNames(int64_t self) {
  int64_t l = jdlist_new();
  int64_t name = jc_jdi_ref_sourceName(self);
  if (name) jdlist_add(l, name);
  return l;
}
static void jdi_load_methods(JDiState *ts) {
  if (!ts || !ts->vm || ts->o2) return;
  int64_t list = jdlist_new();
  int64_t method_list = jdlist_new();
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 5, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) {
      jlong mid = rd_u8(&r);
      char *name = rd_jstr_alloc(&r);
      char *sig = rd_jstr_alloc(&r);
      int mods = rd_u4(&r);
      int64_t mo = jdi_method_mirror(ts->vm, ts->id, mid, name, sig, mods);
      jdlist_add(method_list, mo);
      free(name); free(sig);
    }
  }
  jb_free(&req); jb_free(&rep);
  ts->o2 = method_list;
  ts->o1 = list;
}
int64_t jc_jdi_ref_methods(int64_t self) {
  JDiState *ts = jdi_state(self);
  jdi_load_methods(ts);
  return ts ? ts->o2 : 0;
}
int64_t jc_jdi_ref_methodsByName(int64_t self, int64_t name) {
  JDiState *ts = jdi_state(self);
  jdi_load_methods(ts);
  int64_t out = jdlist_new();
  if (!ts) return out;
  char *want = jdu(name); if (!want) return out;
  for (int i = 0; i < jdlist_size(ts->o2); i++) {
    int64_t m = jdlist_get(ts->o2, i);
    JDiState *ms = jdi_state(m);
    if (ms && strcmp(ms->s1, want) == 0) jdlist_add(out, m);
  }
  return out;
}
int64_t jc_jdi_ref_methodsByNameSig(int64_t self, int64_t name, int64_t sig) {
  JDiState *ts = jdi_state(self);
  jdi_load_methods(ts);
  int64_t out = jdlist_new();
  if (!ts) return out;
  char *want = jdu(name), *wsig = jdu(sig);
  if (!want || !wsig) return out;
  for (int i = 0; i < jdlist_size(ts->o2); i++) {
    int64_t m = jdlist_get(ts->o2, i);
    JDiState *ms = jdi_state(m);
    if (ms && strcmp(ms->s1, want) == 0 && strcmp(ms->s2, wsig) == 0) jdlist_add(out, m);
  }
  return out;
}
static void jdi_load_fields(JDiState *ts) {
  if (!ts || !ts->vm || ts->o3) return;
  int64_t list = jdlist_new();
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 4, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) {
      jlong fid = rd_u8(&r);
      char *name = rd_jstr_alloc(&r);
      char *sig = rd_jstr_alloc(&r);
      int mods = rd_u4(&r);
      int64_t fo = jdi_field_mirror(ts->vm, ts->id, fid, name, sig, mods);
      jdlist_add(list, fo);
      free(name); free(sig);
    }
  }
  jb_free(&req); jb_free(&rep);
  ts->o3 = list;
}
int64_t jc_jdi_ref_fields(int64_t self) {
  JDiState *ts = jdi_state(self);
  jdi_load_fields(ts);
  return ts ? ts->o3 : 0;
}
int64_t jc_jdi_ref_fieldByName(int64_t self, int64_t name) {
  JDiState *ts = jdi_state(self);
  jdi_load_fields(ts);
  int64_t out = 0;
  if (!ts) return 0;
  char *want = jdu(name);
  for (int i = 0; i < jdlist_size(ts->o3); i++) {
    int64_t f = jdlist_get(ts->o3, i);
    JDiState *fs = jdi_state(f);
    if (fs && strcmp(fs->s1, want) == 0) { out = f; break; }
  }
  return out;
}
int64_t jc_jdi_ref_fieldByNameSig(int64_t self, int64_t name, int64_t sig) {
  JDiState *ts = jdi_state(self);
  jdi_load_fields(ts);
  if (!ts) return 0;
  char *want = jdu(name), *wsig = jdu(sig);
  for (int i = 0; i < jdlist_size(ts->o3); i++) {
    int64_t f = jdlist_get(ts->o3, i);
    JDiState *fs = jdi_state(f);
    if (fs && strcmp(fs->s1, want) == 0 && strcmp(fs->s2, wsig) == 0) return f;
  }
  return 0;
}
int64_t jc_jdi_ref_allMethods(int64_t self) { return jc_jdi_ref_methods(self); }
int64_t jc_jdi_ref_allFields(int64_t self) { return jc_jdi_ref_fields(self); }
int64_t jc_jdi_ref_interfaces(int64_t self) {
  JDiState *ts = jdi_state(self);
  int64_t out = jdlist_new();
  if (!ts || !ts->vm) return out;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 2, 10, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) jdlist_add(out, jdi_type_mirror(ts->vm, 2, rd_u8(&r)));
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_class_superclass(int64_t self) {
  JDiState *ts = jdi_state(self);
  if (!ts || !ts->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, ts->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(ts->vm, 3, 1, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { jlong id = rd_u8(&r); if (id) out = jdi_type_mirror(ts->vm, 1, id); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_ref_isEnum(int64_t self) { JDiState *ts = jdi_state(self); (void)ts; return 0; }

/* ---------------------------------------------------------- Method/Field */
int64_t jc_jdi_method_name(int64_t self) { JDiState *s = jdi_state(self); return s ? jds(s->s1) : 0; }
int64_t jc_jdi_method_signature(int64_t self) { JDiState *s = jdi_state(self); return s ? jds(s->s2) : 0; }
int32_t jc_jdi_method_modifiers(int64_t self) { JDiState *s = jdi_state(self); return s ? s->mods : 0; }
int64_t jc_jdi_member_declaringType(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  return jdi_type_mirror(s->vm, 1, s->id2);
}
int64_t jc_jdi_method_location(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  return jdi_location_mirror(s->vm, s->id2, s->id, 0);
}
int64_t jc_jdi_method_bytecodes(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id2); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 6, 3, &req, &r, &rep);
  int64_t arr = 0;
  if (!err) {
    int n = rd_u4(&r);
    jc_class *bk = jc_class_for_name("[B");
    if (bk) {
      jc_array *a = (jc_array *)jc_newarray(bk, n, 1);
      if (n > 0 && n <= rd_left(&r)) memcpy(a->data, r.p + r.pos, (size_t)n);
      arr = (int64_t)(intptr_t)a;
    }
  }
  jb_free(&req); jb_free(&rep);
  return arr;
}
int64_t jc_jdi_method_variables(int64_t self) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id2); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 6, 2, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) {
      jlong ci = rd_u8(&r);
      char *name = rd_jstr_alloc(&r);
      char *sig = rd_jstr_alloc(&r);
      int len = rd_u4(&r), slot = rd_u4(&r);
      int64_t lo = jdo("jc/JdiLocalVar");
      if (lo) {
        JDiState *ls = jdi_alloc(lo, DS_LOCAL, s->vm);
        ls->id = s->id; ls->id2 = s->id2; ls->id3 = ci; ls->n1 = len; ls->n2 = slot;
        ls->s1 = jdi_dup(name); ls->s2 = jdi_dup(sig);
        jdlist_add(out, lo);
      }
      free(name); free(sig);
    }
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_method_lineTable(int64_t self) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id2); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 6, 1, &req, &r, &rep);
  if (!err) {
    int64_t start = rd_u8(&r), end = rd_u8(&r); (void)start; (void)end;
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) {
      jlong ci = rd_u8(&r);
      int line = rd_u4(&r);
      int64_t loc = jdi_location_mirror(s->vm, s->id2, s->id, ci);
      if (loc) { JDiState *ls = jdi_state(loc); ls->n1 = line; jdlist_add(out, loc); }
    }
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
static int32_t method_flag(int64_t self, int32_t mask) {
  JDiState *s = jdi_state(self);
  return s && (s->mods & mask) ? 1 : 0;
}
int32_t jc_jdi_method_isStatic(int64_t self) { return method_flag(self, 0x0008); }
int32_t jc_jdi_method_isFinal(int64_t self) { return method_flag(self, 0x0010); }
int32_t jc_jdi_method_isAbstract(int64_t self) { return method_flag(self, 0x0400); }
int32_t jc_jdi_method_isNative(int64_t self) { return method_flag(self, 0x0100); }
int32_t jc_jdi_method_isSynchronized(int64_t self) { return method_flag(self, 0x0020); }
int32_t jc_jdi_method_isSynthetic(int64_t self) { return method_flag(self, 0x1000); }
int32_t jc_jdi_method_isBridge(int64_t self) { return method_flag(self, 0x0040); }
int32_t jc_jdi_method_isVarArgs(int64_t self) { return method_flag(self, 0x0080); }
int32_t jc_jdi_method_isConstructor(int64_t self) {
  JDiState *s = jdi_state(self); return s && s->s1 && strcmp(s->s1, "<init>") == 0;
}
int32_t jc_jdi_method_isObsolete(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_method_isPublic(int64_t self) { return method_flag(self, 0x0001); }
int32_t jc_jdi_method_isPrivate(int64_t self) { return method_flag(self, 0x0002); }
int32_t jc_jdi_method_isProtected(int64_t self) { return method_flag(self, 0x0004); }
int32_t jc_jdi_method_isPackagePrivate(int64_t self) {
  JDiState *s = jdi_state(self); return s && (s->mods & 0x0007) == 0;
}
int32_t jc_jdi_method_isDefault(int64_t self) {
  JDiState *s = jdi_state(self); int use = s && (s->mods & 0x0001) && !(s->mods & 0x0400) && !(s->mods & 0x0008);
  return use;
}
int64_t jc_jdi_method_returnTypeName(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->s2) return 0;
  const char *p = strchr(s->s2, ')'); if (!p) p = s->s2;
  p++;
  return jdi_sig_type_name(p);
}
int64_t jc_jdi_method_argumentTypeNames(int64_t self) {
  JDiState *s = jdi_state(self); int64_t out = jdlist_new();
  if (!s || !s->s2) return out;
  const char *p = s->s2; if (*p == '(') p++;
  while (*p && *p != ')') {
    const char *start = p;
    while (*p == '[') p++;
    if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; }
    else if (*p) p++;
    size_t n = (size_t)(p - start);
    char *one = (char *)malloc(n + 1); memcpy(one, start, n); one[n] = 0;
    jdlist_add(out, jdi_sig_type_name(one));
    free(one);
  }
  return out;
}
int64_t jc_jdi_method_argumentSignatures(int64_t self) {
  JDiState *s = jdi_state(self); int64_t out = jdlist_new();
  if (!s || !s->s2) return out;
  const char *p = s->s2; if (*p == '(') p++;
  while (*p && *p != ')') {
    const char *start = p;
    while (*p == '[') p++;
    if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; }
    else if (*p) p++;
    size_t n = (size_t)(p - start);
    char *one = (char *)malloc(n + 1); memcpy(one, start, n); one[n] = 0;
    jdlist_add(out, jds(one));
    free(one);
  }
  return out;
}
int64_t jc_jdi_method_returnType(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->s2) return 0;
  const char *p = strchr(s->s2, ')'); if (!p) return 0; p++;
  const char *cls = NULL;
  if (*p == 'L') { char buf[512]; size_t n = 0; p++; while (*p && *p != ';' && n + 1 < sizeof buf) buf[n++] = *p++; buf[n] = 0; cls = buf; }
  else if (*p == '[') cls = NULL;
  else {
    switch (*p) { case 'Z': cls = "jc/JdiBoolean"; break; case 'B': cls = "jc/JdiByte"; break; case 'C': cls = "jc/JdiChar"; break; case 'S': cls = "jc/JdiShort"; break; case 'I': cls = "jc/JdiInteger"; break; case 'J': cls = "jc/JdiLong"; break; case 'F': cls = "jc/JdiFloat"; break; case 'D': cls = "jc/JdiDouble"; break; case 'V': cls = "jc/JdiVoid"; break; }
  }
  if (!cls) return 0;
  int64_t o = jdo("jc/JdiPrimitiveType");
  JDiState *ps = jdi_alloc(o, DS_PRIMTYPE, s->vm);
  ps->s1 = jdi_dup(p);
  return o;
}
int64_t jc_jdi_method_argumentTypes(int64_t self) { (void)self; int64_t l = jdlist_new(); return l; }

int64_t jc_jdi_field_name(int64_t self) { JDiState *s = jdi_state(self); return s ? jds(s->s1) : 0; }
int64_t jc_jdi_field_signature(int64_t self) { JDiState *s = jdi_state(self); return s ? jds(s->s2) : 0; }
int32_t jc_jdi_field_modifiers(int64_t self) { JDiState *s = jdi_state(self); return s ? s->mods : 0; }
int32_t jc_jdi_field_isStatic(int64_t self) { return method_flag(self, 0x0008); }
int32_t jc_jdi_field_isFinal(int64_t self) { return method_flag(self, 0x0010); }
int32_t jc_jdi_field_isVolatile(int64_t self) { return method_flag(self, 0x0040); }
int32_t jc_jdi_field_isTransient(int64_t self) { return method_flag(self, 0x0080); }
int32_t jc_jdi_field_isSynthetic(int64_t self) { return method_flag(self, 0x1000); }
int32_t jc_jdi_field_isEnumConstant(int64_t self) { return method_flag(self, 0x4000); }
int32_t jc_jdi_field_isPublic(int64_t self) { return method_flag(self, 0x0001); }
int32_t jc_jdi_field_isPrivate(int64_t self) { return method_flag(self, 0x0002); }
int32_t jc_jdi_field_isProtected(int64_t self) { return method_flag(self, 0x0004); }
int32_t jc_jdi_field_isPackagePrivate(int64_t self) { JDiState *s = jdi_state(self); return s && (s->mods & 7) == 0; }
int64_t jc_jdi_field_typeName(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->s2) return 0;
  return jdi_sig_type_name(s->s2);
}
int64_t jc_jdi_field_type(int64_t self) {
  JDiState *s = jdi_state(self); if (!s) return 0;
  int64_t o = jdo("jc/JdiPrimitiveType");
  JDiState *ps = jdi_alloc(o, DS_PRIMTYPE, s->vm);
  ps->s1 = jdi_dup(s->s2);
  return o;
}

/* ---------------------------------------------------------- Location */
int64_t jc_jdi_location_declaringType(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->vm ? jdi_type_mirror(s->vm, 1, s->id) : 0;
}
int64_t jc_jdi_location_method(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  int64_t t = jdi_type_mirror(s->vm, 1, s->id);
  JDiState *ts = jdi_state(t);
  if (ts) {
    jdi_load_methods(ts);
    for (int i = 0; i < jdlist_size(ts->o2); i++) {
      int64_t m = jdlist_get(ts->o2, i);
      JDiState *ms = jdi_state(m);
      if (ms && ms->id == s->id2) return m;
    }
  }
  return jdi_method_mirror(s->vm, s->id, s->id2, "", "", 0);
}
int64_t jc_jdi_location_codeIndex(int64_t self) { JDiState *s = jdi_state(self); return s ? s->id3 : 0; }
int64_t jc_jdi_location_sourceName(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t t = jdi_type_mirror(s->vm, 1, s->id);
  return jc_jdi_ref_sourceName(t);
}
int32_t jc_jdi_location_lineNumber(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return -1;
  int64_t m = jdi_method_mirror(s->vm, s->id, s->id2, "", "", 0);
  int64_t lines = jc_jdi_method_lineTable(m);
  int32_t best = -1; int64_t bestci = -1;
  for (int i = 0; i < jdlist_size(lines); i++) {
    int64_t l = jdlist_get(lines, i);
    JDiState *ls = jdi_state(l);
    if (ls && ls->id3 <= s->id3 && (long long)ls->id3 > bestci) { bestci = ls->id3; best = (int32_t)ls->n1; }
  }
  return best;
}
int32_t jc_jdi_location_lineNumber2(int64_t self, int64_t stratum) { (void)stratum; return jc_jdi_location_lineNumber(self); }
int32_t jc_jdi_mirror_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  JDiState *x = jdi_state(a), *y = jdi_state(b);
  if (!x || !y) return 0;
  return x->kind == y->kind && x->id == y->id && x->id2 == y->id2 && x->id3 == y->id3;
}
int32_t jc_jdi_mirror_hashCode(int64_t a) {
  JDiState *x = jdi_state(a); if (!x) return 0;
  return (int32_t)(x->id ^ (x->id2 << 1) ^ (x->id3 << 2) ^ x->kind);
}
int64_t jc_jdi_mirror_toString(int64_t a) {
  JDiState *x = jdi_state(a);
  if (!x) return jds("");
  char buf[256];
  if (x->s1) snprintf(buf, sizeof buf, "%s", x->s1);
  else snprintf(buf, sizeof buf, "jdi[%d:%lld]", x->kind, (long long)x->id);
  return jds(buf);
}
int32_t jc_jdi_mirror_compareTo(int64_t a, int64_t b) {
  JDiState *x = jdi_state(a), *y = jdi_state(b);
  if (!x || !y) return 0;
  if (x->id3 != y->id3) return x->id3 < y->id3 ? -1 : 1;
  if (x->id2 != y->id2) return x->id2 < y->id2 ? -1 : 1;
  if (x->id != y->id) return x->id < y->id ? -1 : 1;
  return 0;
}

/* ---------------------------------------------------------- values/objects */
int64_t jc_jdi_value_id(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s) return 0;
  return s->id;
}
int64_t jc_jdi_value_long(int64_t self) { JDiState *s = jdi_state(self); return s ? s->id : 0; }
int32_t jc_jdi_value_int(int64_t self) { JDiState *s = jdi_state(self); return s ? (int32_t)s->id : 0; }
int32_t jc_jdi_value_bool(int64_t self) { JDiState *s = jdi_state(self); return s ? (s->id != 0) : 0; }
int64_t jc_jdi_string_value(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 10, 1, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { char *u = rd_jstr_alloc(&r); out = jds(u); free(u); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_obj_referenceType(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 9, 1, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { int tag = rd_u1(&r); jlong id = rd_u8(&r); out = jdi_type_mirror(s->vm, tag, id); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_obj_getValue(int64_t self, int64_t field) {
  JDiState *s = jdi_state(self), *fs = jdi_state(field);
  if (!s || !s->vm || !fs) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u4(&req, 1); jb_u8(&req, fs->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 9, 2, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { int n = rd_u4(&r); if (n == 1) out = jdi_parse_value(s->vm, &r, NULL); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_obj_getValues(int64_t self, int64_t fields) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm || !fields) return out;
  int n = jdlist_size(fields);
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u4(&req, n);
  for (int i = 0; i < n; i++) {
    JDiState *fs = jdi_state(jdlist_get(fields, i));
    jb_u8(&req, fs ? fs->id : 0);
  }
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 9, 2, &req, &r, &rep);
  if (!err) {
    int cnt = rd_u4(&r);
    for (int i = 0; i < cnt; i++) jdlist_add(out, jdi_parse_value(s->vm, &r, NULL));
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
void jc_jdi_obj_setValue(int64_t self, int64_t field, int64_t val) {
  JDiState *s = jdi_state(self), *fs = jdi_state(field);
  if (!s || !s->vm || !fs) return;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u4(&req, 1); jb_u8(&req, fs->id);
  jdi_write_untagged(&req, val);
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 9, 3, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}
int64_t jc_jdi_obj_uniqueID(int64_t self) { JDiState *s = jdi_state(self); return s ? s->id : 0; }
int32_t jc_jdi_obj_isCollected(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 1;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 9, 9, &req, &r, &rep);
  int32_t out = 0;
  if (!err) out = rd_u1(&r);
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_array_length(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 13, 1, &req, &r, &rep);
  int32_t out = 0;
  if (!err) out = rd_u4(&r);
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_array_getValuesRange(int64_t self, int32_t first, int32_t len) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u4(&req, first); jb_u4(&req, len);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 13, 2, &req, &r, &rep);
  if (!err) {
    int key = rd_u1(&r); int n = rd_u4(&r);
    int isobj = key == 'L' || key == '[' || key == 's' || key == 't' || key == 'g' || key == 'l' || key == 'c';
    for (int i = 0; i < n; i++) {
      if (isobj) { int tag = rd_u1(&r); if (tag == 0) jdlist_add(out, 0); else jdlist_add(out, jdi_obj_mirror(s->vm, tag, rd_u8(&r))); }
      else {
        int64_t raw = 0;
        switch (key) { case 'Z': case 'B': raw = (int8_t)rd_u1(&r); break; case 'C': raw = rd_u2(&r); break; case 'S': raw = (int16_t)rd_u2(&r); break; case 'I': raw = rd_u4(&r); break; case 'J': raw = rd_u8(&r); break; case 'F': raw = (uint32_t)rd_u4(&r); break; case 'D': raw = rd_u8(&r); break; }
        jdlist_add(out, jdi_new_prim(key, raw));
      }
    }
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_array_getValues(int64_t self) {
  int32_t len = jc_jdi_array_length(self);
  return jc_jdi_array_getValuesRange(self, 0, len);
}
int64_t jc_jdi_array_getValue(int64_t self, int32_t idx) {
  int64_t l = jc_jdi_array_getValuesRange(self, idx, 1);
  return jdlist_size(l) > 0 ? jdlist_get(l, 0) : 0;
}
void jc_jdi_array_setValues(int64_t self, int32_t first, int64_t values) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm || !values) return;
  int n = jdlist_size(values);
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u4(&req, first); jb_u4(&req, n);
  for (int i = 0; i < n; i++) jdi_write_untagged(&req, jdlist_get(values, i));
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 13, 3, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}
void jc_jdi_array_setValue(int64_t self, int32_t idx, int64_t val) {
  int64_t l = jdlist_new(); jdlist_add(l, val); jc_jdi_array_setValues(self, idx, l);
}

/* -------------------------------------------------------------- threads */
int64_t jc_jdi_thread_name(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 1, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { char *u = rd_jstr_alloc(&r); out = jds(u); free(u); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_thread_status(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 4, &req, &r, &rep);
  int32_t out = 0;
  if (!err) { out = rd_u4(&r); (void)rd_u4(&r); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_thread_isSuspended(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 4, &req, &r, &rep);
  int32_t out = 0;
  if (!err) { (void)rd_u4(&r); out = rd_u4(&r) & 1; }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_thread_threadGroup(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 5, &req, &r, &rep);
  int64_t out = 0;
  if (!err) out = jdi_obj_mirror(s->vm, 'g', rd_u8(&r));
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_thread_frameCount(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 7, &req, &r, &rep);
  int32_t out = 0;
  if (!err) out = rd_u4(&r);
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_thread_frames(int64_t self) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 6, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) {
      jlong fid = rd_u8(&r);
      int tag = rd_u1(&r); jlong cid = rd_u8(&r); jlong mid = rd_u8(&r); jlong idx = rd_u8(&r);
      int64_t fr = jdo("jc/JdiStackFrame");
      if (fr) {
        JDiState *fs = jdi_alloc(fr, DS_FRAME, s->vm);
        fs->id = s->id; fs->id2 = fid; fs->id3 = cid; fs->n1 = mid; fs->n2 = idx; fs->tag = tag;
        jdlist_add(out, fr);
      }
    }
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_thread_frame(int64_t self, int32_t depth) {
  int64_t l = jc_jdi_thread_frames(self);
  if (depth < 0 || depth >= jdlist_size(l)) { jdthrow("java/lang/IndexOutOfBoundsException", "invalid frame index"); return 0; }
  return jdlist_get(l, depth);
}
void jc_jdi_thread_suspend(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 11, 2, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}
void jc_jdi_thread_resume(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 11, 3, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}
void jc_jdi_thread_interrupt(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 11, 11, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}
int32_t jc_jdi_thread_isAtBreakpoint(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 11, 12, &req, &r, &rep);
  int32_t out = (!err && rd_left(&r) > 0) ? rd_u1(&r) : 0;
  jb_free(&req); jb_free(&rep);
  return out;
}
int32_t jc_jdi_thread_isVirtual(int64_t self) { (void)self; return 0; }

/* ------------------------------------------------------------ frames */
int64_t jc_jdi_frame_thread(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->vm ? jdi_obj_mirror(s->vm, 't', s->id) : 0;
}
int64_t jc_jdi_frame_location(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->vm ? jdi_location_mirror(s->vm, s->id3, s->n1, s->n2) : 0;
}
int64_t jc_jdi_frame_thisObject(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u8(&req, s->id2);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 16, 3, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { int tag = rd_u1(&r); if (tag) out = jdi_obj_mirror(s->vm, tag, rd_u8(&r)); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_frame_visibleVariables(int64_t self) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  int64_t loc = jc_jdi_frame_location(self);
  JDiState *ls = jdi_state(loc);
  if (!ls) return out;
  int64_t m = jc_jdi_location_method(loc);
  int64_t vars = jc_jdi_method_variables(m);
  for (int i = 0; i < jdlist_size(vars); i++) {
    int64_t v = jdlist_get(vars, i);
    JDiState *vs = jdi_state(v);
    if (vs && ls->id3 >= vs->id3 && ls->id3 < vs->id3 + vs->n1) jdlist_add(out, v);
  }
  return out;
}
int64_t jc_jdi_frame_visibleVariableByName(int64_t self, int64_t name) {
  int64_t vars = jc_jdi_frame_visibleVariables(self);
  char *want = jdu(name); if (!want) return 0;
  for (int i = 0; i < jdlist_size(vars); i++) {
    int64_t v = jdlist_get(vars, i);
    JDiState *vs = jdi_state(v);
    if (vs && strcmp(vs->s1, want) == 0) return v;
  }
  return 0;
}
static int64_t jdi_frame_get_values(int64_t self, int64_t vars) {
  JDiState *s = jdi_state(self);
  int64_t out = jdmap_new();
  if (!s || !s->vm || !vars) return out;
  int n = jdlist_size(vars);
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u8(&req, s->id2); jb_u4(&req, n);
  for (int i = 0; i < n; i++) {
    JDiState *v = jdi_state(jdlist_get(vars, i));
    jb_u4(&req, v ? (int32_t)v->n2 : 0);
    jb_u1(&req, v && v->s2 && v->s2[0] ? v->s2[0] : 'L');
  }
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 16, 1, &req, &r, &rep);
  if (!err) {
    int cnt = rd_u4(&r);
    for (int i = 0; i < cnt; i++) {
      int64_t val = jdi_parse_value(s->vm, &r, NULL);
      if (i < n) jc_map_put(out, jdlist_get(vars, i), val);
    }
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_frame_getValue(int64_t self, int64_t var) {
  int64_t l = jdlist_new(); jdlist_add(l, var);
  int64_t map = jdi_frame_get_values(self, l);
  return jc_map_get(map, var);
}
int64_t jc_jdi_frame_getValues(int64_t self, int64_t vars) { return jdi_frame_get_values(self, vars); }
int64_t jc_jdi_frame_getArgumentValues(int64_t self) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  int64_t loc = jc_jdi_frame_location(self);
  JDiState *ls = jdi_state(loc);
  (void)ls;
  int64_t m = jc_jdi_location_method(loc);
  int64_t argsigs = jc_jdi_method_argumentSignatures(m);
  int64_t vars = jdlist_new();
  int32_t slot = jc_jdi_method_isStatic(m) ? 0 : 1;
  for (int i = 0; i < jdlist_size(argsigs); i++) {
    char *sig = jdu(jdlist_get(argsigs, i));
    int64_t var = jdo("jc/JdiLocalVar");
    if (var) {
      JDiState *vs = jdi_alloc(var, DS_LOCAL, s->vm);
      vs->s2 = jdi_dup(sig); vs->n2 = slot;
      jdlist_add(vars, var);
    }
    slot += (sig && (sig[0] == 'J' || sig[0] == 'D')) ? 2 : 1;
    free(sig);
  }
  int64_t map = jdi_frame_get_values(self, vars);
  for (int i = 0; i < jdlist_size(vars); i++) jdlist_add(out, jc_map_get(map, jdlist_get(vars, i)));
  return out;
}
void jc_jdi_frame_setValue(int64_t self, int64_t var, int64_t val) {
  JDiState *s = jdi_state(self), *vs = jdi_state(var);
  if (!s || !s->vm || !vs) return;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id); jb_u8(&req, s->id2); jb_u4(&req, 1);
  jb_u4(&req, (int32_t)vs->n2); jdi_write_value(&req, val);
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 16, 2, &req, &r, &rep);
  jb_free(&req); jb_free(&rep);
}

/* --------------------------------------------------------- local vars */
int64_t jc_jdi_local_name(int64_t self) { JDiState *s = jdi_state(self); return s ? jds(s->s1) : 0; }
int64_t jc_jdi_local_signature(int64_t self) { JDiState *s = jdi_state(self); return s ? jds(s->s2) : 0; }
int64_t jc_jdi_local_typeName(int64_t self) { JDiState *s = jdi_state(self); return s && s->s2 ? jdi_sig_type_name(s->s2) : 0; }
int32_t jc_jdi_local_slot(int64_t self) { JDiState *s = jdi_state(self); return s ? (int32_t)s->n2 : 0; }
int32_t jc_jdi_local_isArgument(int64_t self) {
  JDiState *s = jdi_state(self); if (!s) return 0;
  return s->n2 < 8 ? 1 : 0;
}
int32_t jc_jdi_local_isVisible(int64_t self, int64_t frame) {
  JDiState *s = jdi_state(self); JDiState *fs = jdi_state(jc_jdi_frame_location(frame));
  if (!s || !fs) return 0;
  return fs->id3 >= s->id3 && fs->id3 < s->id3 + s->n1;
}

/* -------------------------------------------------------------- events */
int64_t jc_jdi_eventqueue_remove(int64_t self) {
  JDiState *st = jdi_state(self);
  if (!st || !st->vm) return 0;
  JDiVM *vm = st->vm;
  pthread_mutex_lock(&vm->io_mu);
  while (!vm->ev_head && !vm->closed) {
    uint8_t hdr[11];
    if (jd_read_all(vm->fd, hdr, 11) != 0) { vm->closed = 1; break; }
    int len = ((int)hdr[0] << 24) | ((int)hdr[1] << 16) | ((int)hdr[2] << 8) | hdr[3];
    int flags = hdr[8], cs = hdr[9], c = hdr[10];
    if (len < 11 || len > 64 * 1024 * 1024) { vm->closed = 1; break; }
    uint8_t *data = NULL;
    if (len > 11) {
      data = (uint8_t *)malloc((size_t)(len - 11));
      if (!data || jd_read_all(vm->fd, data, len - 11) != 0) { free(data); vm->closed = 1; break; }
    }
    if ((flags & 0x80) == 0 && cs == 64 && c == 100) jdi_handle_event_packet(vm, data, len - 11);
    free(data);
  }
  int64_t out = 0;
  if (vm->ev_head) {
    JDiEventNode *n = vm->ev_head;
    out = n->set;
    vm->ev_head = n->next;
    if (!vm->ev_head) vm->ev_tail = NULL;
  }
  pthread_mutex_unlock(&vm->io_mu);
  return out;
}
int64_t jc_jdi_eventqueue_remove_timeout(int64_t self, int64_t timeout) {
  (void)timeout; return jc_jdi_eventqueue_remove(self);
}
int32_t jc_jdi_eventset_suspendPolicy(int64_t self) { JDiState *s = jdi_state(self); return s ? s->a1 : 0; }
int32_t jc_jdi_eventset_size(int64_t self) { JDiState *s = jdi_state(self); return s ? jdlist_size(s->o1) : 0; }
int64_t jc_jdi_eventset_eventIterator(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s) return 0;
  int64_t it = jdo("jc/JdiEventIterator");
  JDiState *is = jdi_alloc(it, DS_EVENTITER, s->vm);
  is->o1 = s->o1; is->o2 = self;
  return it;
}
int64_t jc_jdi_eventset_iterator(int64_t self) { return jc_jdi_eventset_eventIterator(self); }
void jc_jdi_eventset_resume(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return;
  if (s->a1 == 2) {
    JDiBuf rep; JDiRd r; jdi_command(s->vm, 1, 9, NULL, &r, &rep); jb_free(&rep);
  } else if (s->a1 == 1) {
    int64_t ev = jdlist_size(s->o1) > 0 ? jdlist_get(s->o1, 0) : 0;
    JDiState *es = jdi_state(ev);
    if (es && es->id2) {
      JDiBuf req; jb_init(&req); jb_u8(&req, es->id2);
      JDiBuf rep; JDiRd r; jdi_command(s->vm, 11, 3, &req, &r, &rep);
      jb_free(&req); jb_free(&rep);
    }
  }
}
int32_t jc_jdi_eventiter_hasNext(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s) return 0;
  return s->a1 < jdlist_size(s->o1);
}
int64_t jc_jdi_eventiter_next(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || s->a1 >= jdlist_size(s->o1)) { jdthrow("java/util/NoSuchElementException", "no more events"); return 0; }
  int64_t ev = jdlist_get(s->o1, s->a1);
  s->a1++;
  return ev;
}
int64_t jc_jdi_event_virtualMachine(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  if (s->a1 == 90 || s->a1 == 99) return s->vm->vm_obj;
  if (s->a1 == 8 || s->a1 == 10) {
    /* VM is stored after event payload? Use event state's vm */
  }
  /* find VM object via mirror list impossible; add field in state o4 */
  if (s->o4) return s->o4;
  return s->vm->vm_obj;
}
int64_t jc_jdi_event_thread(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->vm && s->id2 ? jdi_obj_mirror(s->vm, 't', s->id2) : 0;
}
int64_t jc_jdi_event_location(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->vm ? jdi_location_mirror(s->vm, s->id3, s->n1, s->n2) : 0;
}
int64_t jc_jdi_event_referenceType(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  int64_t t = jdi_type_mirror(s->vm, s->tag ? s->tag : 1, s->id3);
  JDiState *ts = jdi_state(t);
  if (ts && s->s1 && !ts->s1) ts->s1 = jdi_dup(s->s1);
  return t;
}
int64_t jc_jdi_event_exception(int64_t self) { (void)self; return 0; }

/* --------------------------------------------------------- requests */
static int64_t jdi_req_new(JDiVM *vm, int kind, int64_t loc) {
  const char *cls = "jc/JdiRequest";
  if (kind == 2) cls = "jc/JdiBreakpointRequest";
  else if (kind == 8) cls = "jc/JdiClassPrepareRequest";
  else if (kind == 40) cls = "jc/JdiMethodEntryRequest";
  else if (kind == 41) cls = "jc/JdiMethodExitRequest";
  else if (kind == 6) cls = "jc/JdiThreadStartRequest";
  else if (kind == 7) cls = "jc/JdiThreadDeathRequest";
  else if (kind == 9) cls = "jc/JdiClassUnloadRequest";
  else if (kind == 99) cls = "jc/JdiVMDeathRequest";
  int64_t o = jdo(cls);
  if (!o) return 0;
  JDiState *st = jdi_alloc(o, DS_REQUEST, vm);
  st->a1 = kind; st->a2 = 0; st->a3 = 2;
  st->o1 = loc; st->o2 = jdlist_new(); st->o3 = jdmap_new(); st->o4 = vm->req_mgr;
  if (loc) {
    JDiState *ls = jdi_state(loc);
    if (ls) { st->id = ls->id; st->id2 = ls->id2; st->n1 = ls->id3; }
  }
  return o;
}
int64_t jc_jdi_reqmgr_createBreakpoint(int64_t self, int64_t loc) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 2, loc);
  if (rq && s->o2) jdlist_add(s->o2, rq);
  return rq;
}
int64_t jc_jdi_reqmgr_createClassPrepare(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 8, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
int64_t jc_jdi_reqmgr_createMethodEntry(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 40, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
int64_t jc_jdi_reqmgr_createMethodExit(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 41, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
int64_t jc_jdi_reqmgr_createThreadStart(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 6, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
int64_t jc_jdi_reqmgr_createThreadDeath(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 7, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
int64_t jc_jdi_reqmgr_createClassUnload(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 9, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
int64_t jc_jdi_reqmgr_createVMDeath(int64_t self) {
  JDiState *s = jdi_state(self); if (!s || !s->vm) return 0;
  int64_t rq = jdi_req_new(s->vm, 99, 0); if (rq && s->o2) jdlist_add(s->o2, rq); return rq;
}
static int64_t jdi_req_set(JDiState *st) {
  if (!st || !st->vm) return 0;
  JDiState *ls = jdi_state(st->o1);
  JDiBuf req; jb_init(&req);
  jb_u1(&req, st->a1); jb_u1(&req, st->a3);
  /* modifiers: count, class filters, location */
  int nmods = 0;
  if (st->n2 > 0) nmods++;
  if (st->a1 == 2 && ls) nmods++;
  nmods += jdlist_size(st->o2);
  if (st->n3) nmods++;
  jb_u4(&req, nmods);
  if (st->n2 > 0) { jb_u1(&req, 1); jb_u4(&req, (int32_t)st->n2); }
  if (st->n3) { jb_u1(&req, 3); jb_u8(&req, st->n3); }
  if (st->a1 == 2 && ls) {
    jb_u1(&req, 7); jb_u1(&req, 1); jb_u8(&req, ls->id); jb_u8(&req, ls->id2); jb_u8(&req, ls->id3);
  }
  for (int i = 0; i < jdlist_size(st->o2); i++) {
    int64_t f = jdlist_get(st->o2, i);
    JDiState *fs = jdi_state(f);
    if (!fs) continue;
    if (fs->a1 == 1) { /* class filter/exclusion stored as strings? */
      jb_u1(&req, fs->a2); jb_utf8_jstr(&req, fs->s1);
    } else if (fs->a1 == 2) { jb_u1(&req, 4); jb_u8(&req, fs->id); }
  }
  JDiBuf rep; JDiRd r; int err = jdi_command(st->vm, 15, 1, &req, &r, &rep);
  int32_t rid = 0;
  if (!err && rep.len >= 4) { rid = ((int32_t)rep.p[0] << 24) | ((int32_t)rep.p[1] << 16) | ((int32_t)rep.p[2] << 8) | rep.p[3]; }
  jb_free(&req); jb_free(&rep);
  st->n4 = rid;
  return rid;
}
void jc_jdi_req_enable(int64_t self) {
  JDiState *st = jdi_state(self);
  if (!st || st->a2) return;
  jdi_req_set(st);
  st->a2 = 1;
}
void jc_jdi_req_disable(int64_t self) {
  JDiState *st = jdi_state(self);
  if (!st || !st->a2 || !st->vm) return;
  if (st->n4) {
    JDiBuf req; jb_init(&req); jb_u1(&req, st->a1); jb_u4(&req, (int32_t)st->n4);
    JDiBuf rep; JDiRd r; jdi_command(st->vm, 15, 2, &req, &r, &rep);
    jb_free(&req); jb_free(&rep);
  }
  st->a2 = 0;
}
void jc_jdi_req_setEnabled(int64_t self, int32_t v) { if (v) jc_jdi_req_enable(self); else jc_jdi_req_disable(self); }
int32_t jc_jdi_req_isEnabled(int64_t self) { JDiState *s = jdi_state(self); return s ? s->a2 : 0; }
void jc_jdi_req_setSuspendPolicy(int64_t self, int32_t p) {
  JDiState *s = jdi_state(self); if (!s) return;
  s->a3 = p;
  if (s->a2) { jc_jdi_req_disable(self); jc_jdi_req_enable(self); }
}
int32_t jc_jdi_req_suspendPolicy(int64_t self) { JDiState *s = jdi_state(self); return s ? s->a3 : 0; }
void jc_jdi_req_addCountFilter(int64_t self, int32_t count) { JDiState *s = jdi_state(self); if (s) s->n2 = count; }
void jc_jdi_req_putProperty(int64_t self, int64_t k, int64_t v) { JDiState *s = jdi_state(self); if (s && s->o3) jc_map_put(s->o3, k, v); }
int64_t jc_jdi_req_getProperty(int64_t self, int64_t k) { JDiState *s = jdi_state(self); return s && s->o3 ? jc_map_get(s->o3, k) : 0; }
void jc_jdi_req_addClassFilter(int64_t self, int64_t pat) {
  JDiState *s = jdi_state(self); if (!s) return;
  char *p = jdu(pat); if (!p) return;
  int64_t o = jdo("jc/JdiFilter");
  JDiState *fs = jdi_alloc(o, DS_NONE, s->vm);
  fs->a1 = 1; fs->a2 = 5; fs->s1 = jdi_dup(p);
  jdlist_add(s->o2, o);
}
void jc_jdi_req_addClassExclusionFilter(int64_t self, int64_t pat) {
  JDiState *s = jdi_state(self); if (!s) return;
  char *p = jdu(pat); if (!p) return;
  int64_t o = jdo("jc/JdiFilter");
  JDiState *fs = jdi_alloc(o, DS_NONE, s->vm);
  fs->a1 = 1; fs->a2 = 6; fs->s1 = jdi_dup(p);
  jdlist_add(s->o2, o);
}
void jc_jdi_req_addThreadFilter(int64_t self, int64_t th) {
  JDiState *s = jdi_state(self); JDiState *ts = jdi_state(th);
  if (!s || !ts) return;
  s->n3 = ts->id;
}
void jc_jdi_req_addInstanceFilter(int64_t self, int64_t obj) {
  (void)self; (void)obj;
}
int64_t jc_jdi_req_location(int64_t self) { JDiState *s = jdi_state(self); return s ? s->o1 : 0; }
void jc_jdi_reqmgr_deleteEventRequest(int64_t self, int64_t req) {
  JDiState *s = jdi_state(self), *rs = jdi_state(req);
  if (!s || !rs) return;
  jc_jdi_req_disable(req);
}
void jc_jdi_reqmgr_deleteEventRequests(int64_t self, int64_t reqs) {
  for (int i = 0; i < jdlist_size(reqs); i++) jc_jdi_reqmgr_deleteEventRequest(self, jdlist_get(reqs, i));
}
void jc_jdi_reqmgr_deleteAllBreakpoints(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return;
  JDiBuf rep; JDiRd r; jdi_command(s->vm, 15, 3, NULL, &r, &rep); jb_free(&rep);
}
static int64_t jdi_req_list(int64_t self, int kind) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s) return out;
  for (int i = 0; i < jdlist_size(s->o2); i++) {
    int64_t rq = jdlist_get(s->o2, i);
    JDiState *rs = jdi_state(rq);
    if (rs && rs->a1 == kind) jdlist_add(out, rq);
  }
  return out;
}
int64_t jc_jdi_reqmgr_breakpointRequests(int64_t self) { return jdi_req_list(self, 2); }
int64_t jc_jdi_reqmgr_classPrepareRequests(int64_t self) { return jdi_req_list(self, 8); }
int64_t jc_jdi_reqmgr_methodEntryRequests(int64_t self) { return jdi_req_list(self, 40); }
int64_t jc_jdi_reqmgr_methodExitRequests(int64_t self) { return jdi_req_list(self, 41); }
int64_t jc_jdi_reqmgr_threadStartRequests(int64_t self) { return jdi_req_list(self, 6); }
int64_t jc_jdi_reqmgr_threadDeathRequests(int64_t self) { return jdi_req_list(self, 7); }
int64_t jc_jdi_reqmgr_classUnloadRequests(int64_t self) { return jdi_req_list(self, 9); }
int64_t jc_jdi_reqmgr_vmDeathRequests(int64_t self) { return jdi_req_list(self, 99); }
int64_t jc_jdi_reqmgr_stepRequests(int64_t self) { return jdi_req_list(self, 1); }
int64_t jc_jdi_reqmgr_exceptionRequests(int64_t self) { return jdi_req_list(self, 4); }
int64_t jc_jdi_reqmgr_watchpointRequests(int64_t self) { return jdi_req_list(self, 20); }

/* ------------------------------------------------------- misc JDI surface */
extern int64_t jc_set_iterator(int64_t s);
extern int32_t jc_set_size(int64_t s);
extern int32_t jc_iter_hasNext(int64_t it);
extern int64_t jc_iter_next(int64_t it);

int64_t jc_jdi_mirror_virtualMachine(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->vm ? s->vm->vm_obj : 0;
}
int64_t jc_jdi_stub_obj(int64_t self) { (void)self; return 0; }
int64_t jc_jdi_stub_str(int64_t self) { (void)self; return jds(""); }
int64_t jc_jdi_stub_list(int64_t self) { (void)self; return jdlist_new(); }
void jc_jdi_stub_void(int64_t self) { (void)self; }

static void jdi_unsupported(const char *what) {
  char msg[160];
  snprintf(msg, sizeof msg, "%s is not supported by the jc JDI client", what);
  jdthrow("java/lang/UnsupportedOperationException", msg);
}

void jc_jdi_thread_stop(int64_t self, int64_t obj) {
  (void)self; (void)obj; jdi_unsupported("ThreadReference.stop");
}
int64_t jc_jdi_thread_ownedMonitors(int64_t self) {
  (void)self; jdi_unsupported("ThreadReference.ownedMonitors"); return 0;
}
int64_t jc_jdi_thread_ownedMonitorsAndFrames(int64_t self) {
  (void)self; jdi_unsupported("ThreadReference.ownedMonitorsAndFrames"); return 0;
}
int64_t jc_jdi_thread_currentContendedMonitor(int64_t self) {
  (void)self; jdi_unsupported("ThreadReference.currentContendedMonitor"); return 0;
}
void jc_jdi_thread_popFrames(int64_t self, int64_t frame) {
  (void)self; (void)frame; jdi_unsupported("ThreadReference.popFrames");
}
void jc_jdi_thread_forceEarlyReturn(int64_t self, int64_t value) {
  (void)self; (void)value; jdi_unsupported("ThreadReference.forceEarlyReturn");
}
int64_t jc_jdi_ref_instances(int64_t self, int64_t max) {
  (void)self; (void)max; jdi_unsupported("ReferenceType.instances"); return 0;
}
int64_t jc_jdi_ref_constantPool(int64_t self) {
  (void)self; jdi_unsupported("ReferenceType.constantPool"); return 0;
}
int32_t jc_jdi_mirror_zero(int64_t self) { (void)self; return 0; }
int32_t jc_jdi_mirror_one(int64_t self) { (void)self; return 1; }
int32_t jc_jdi_ref_mod_isAbstract(int64_t self) { return (jc_jdi_ref_modifiers(self) & 0x0400) != 0; }
int32_t jc_jdi_ref_mod_isFinal(int64_t self) { return (jc_jdi_ref_modifiers(self) & 0x0010) != 0; }
int64_t jc_jdi_prim_name(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->s1) return jds("");
  char *n = jdi_sig_name(s->s1);
  int64_t out = jds(n); free(n); return out;
}
int64_t jc_jdi_array_component_sig(int64_t self) {
  JDiState *s = jdi_state(self);
  jdi_ensure_sig(s);
  if (!s || !s->s1 || s->s1[0] != '[') return jds("");
  return jds(s->s1 + 1);
}
int64_t jc_jdi_array_component_name(int64_t self) {
  JDiState *s = jdi_state(self);
  jdi_ensure_sig(s);
  if (!s || !s->s1 || s->s1[0] != '[') return jds("");
  char *n = jdi_sig_name(s->s1 + 1);
  int64_t out = jds(n); free(n); return out;
}
int32_t jc_jdi_method_is_clinit(int64_t self) {
  JDiState *s = jdi_state(self);
  return s && s->s1 && strcmp(s->s1, "<clinit>") == 0;
}
int64_t jc_jdi_method_variablesByName(int64_t self, int64_t name) {
  int64_t all = jc_jdi_method_variables(self);
  int64_t out = jdlist_new();
  char *want = jdu(name);
  if (!want) return out;
  for (int i = 0; i < jdlist_size(all); i++) {
    int64_t v = jdlist_get(all, i);
    JDiState *vs = jdi_state(v);
    if (vs && vs->s1 && strcmp(vs->s1, want) == 0) jdlist_add(out, v);
  }
  return out;
}
int64_t jc_jdi_method_arguments(int64_t self) {
  int64_t all = jc_jdi_method_variables(self);
  int64_t out = jdlist_new();
  JDiState *ms = jdi_state(self);
  if (!ms || !ms->s2) return out;
  int32_t want_slots = 0;
  const char *p = strchr(ms->s2, '(');
  if (p) {
    p++;
    while (*p && *p != ')') {
      if (*p == '[') { while (*p == '[') p++; if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; } else if (*p) p++; want_slots++; }
      else if (*p == 'L') { while (*p && *p != ';') p++; if (*p == ';') p++; want_slots++; }
      else { want_slots += (*p == 'J' || *p == 'D') ? 2 : 1; p++; }
    }
  }
  for (int i = 0; i < jdlist_size(all); i++) {
    int64_t v = jdlist_get(all, i);
    JDiState *vs = jdi_state(v);
    if (vs && vs->n2 < want_slots + (jc_jdi_method_isStatic(self) ? 0 : 1) && (vs->n2 == 0 || !jc_jdi_method_isStatic(self) || vs->n2 < want_slots))
      jdlist_add(out, v);
  }
  return out;
}
void jc_jdi_array_setValuesAll(int64_t self, int64_t values) {
  jc_jdi_array_setValues(self, 0, values);
}
void jc_jdi_array_setValuesRange(int64_t self, int32_t first, int64_t values, int32_t off, int32_t len) {
  int64_t slice = jdlist_new();
  for (int i = 0; i < len; i++) jdlist_add(slice, jdlist_get(values, off + i));
  jc_jdi_array_setValues(self, first, slice);
}
int64_t jc_jdi_thread_framesRange(int64_t self, int32_t start, int32_t len) {
  int64_t all = jc_jdi_thread_frames(self);
  int64_t out = jdlist_new();
  for (int i = start; i < start + len && i < jdlist_size(all); i++) jdlist_add(out, jdlist_get(all, i));
  return out;
}
int32_t jc_jdi_thread_suspendCount(int64_t self) { return jc_jdi_thread_isSuspended(self) ? 1 : 0; }
int64_t jc_jdi_tgroup_name(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 12, 1, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { char *u = rd_jstr_alloc(&r); out = jds(u); free(u); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_tgroup_parent(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 12, 2, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { int64_t id = rd_u8(&r); if (id) out = jdi_obj_mirror(s->vm, 'g', id); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_event_method(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  int64_t loc = jdi_location_mirror(s->vm, s->id3, s->n1, s->n2);
  return jc_jdi_location_method(loc);
}
int64_t jc_jdi_classunload_name(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->s1) return 0;
  char *n = jdi_sig_name(s->s1);
  int64_t out = jds(n); free(n); return out;
}
int64_t jc_jdi_classunload_sig(int64_t self) { JDiState *s = jdi_state(self); return s && s->s1 ? jds(s->s1) : 0; }
void jc_jdi_req_addClassFilterRef(int64_t self, int64_t ref) {
  JDiState *rs = jdi_state(self), *ts = jdi_state(ref);
  if (!rs || !ts) return;
  jdi_ensure_sig(ts);
  if (!ts->s1) return;
  char *nm = jdi_sig_name(ts->s1);
  int64_t pat = jds(nm); free(nm);
  jc_jdi_req_addClassFilter(self, pat);
}
void jc_jdi_arg_unused_setInt(int64_t self, int32_t v) {
  char buf[32]; snprintf(buf, sizeof buf, "%d", v);
  jc_jdi_arg_setValue(self, jds(buf));
}
void jc_jdi_arg_unused_setBool(int64_t self, int32_t v) {
  jc_jdi_arg_setValue(self, jds(v ? "true" : "false"));
}
int32_t jc_jdi_arg_unused_zero(int64_t self) {
  JDiState *st = jdi_state(self);
  if (!st || !st->s4) return 0;
  return atoi(st->s4);
}
int32_t jc_jdi_arg_unused_bool(int64_t self) {
  JDiState *st = jdi_state(self);
  return st && st->s4 && strcmp(st->s4, "true") == 0;
}
int64_t jc_jdi_event_request(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiState *rm = jdi_state(s->vm->req_mgr);
  if (!rm || !rm->o2) return 0;
  for (int i = 0; i < jdlist_size(rm->o2); i++) {
    int64_t rq = jdlist_get(rm->o2, i);
    JDiState *rs = jdi_state(rq);
    if (rs && (int32_t)rs->n4 == (int32_t)s->id) return rq;
  }
  return 0;
}

int64_t jc_jdi_classobject_reflectedType(int64_t self) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 17, 1, &req, &r, &rep);
  int64_t out = 0;
  if (!err) { int tag = rd_u1(&r); jlong id = rd_u8(&r); out = jdi_type_mirror(s->vm, tag, id); }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_classloader_visibleClasses(int64_t self) {
  JDiState *s = jdi_state(self);
  int64_t out = jdlist_new();
  if (!s || !s->vm) return out;
  JDiBuf req; jb_init(&req); jb_u8(&req, s->id);
  JDiBuf rep; JDiRd r; int err = jdi_command(s->vm, 14, 1, &req, &r, &rep);
  if (!err) {
    int n = rd_u4(&r);
    for (int i = 0; i < n; i++) { int tag = rd_u1(&r); jlong id = rd_u8(&r); jdlist_add(out, jdi_type_mirror(s->vm, tag, id)); }
  }
  jb_free(&req); jb_free(&rep);
  return out;
}
int64_t jc_jdi_arraytype_newInstance(int64_t self, int32_t len) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  jdi_ensure_sig(s);
  char comp[512] = "";
  if (s->s1 && s->s1[0] == '[') snprintf(comp, sizeof comp, "%s", s->s1 + 1);
  char name[512]; snprintf(name, sizeof name, "%s", s->s1 ? s->s1 : "[Ljava/lang/Object;");
  jc_class *ak = jc_class_for_name(name);
  if (!ak) return 0;
  return (int64_t)(intptr_t)jc_newarray(ak, len, (comp[0] == 'L' || comp[0] == '[') ? 8 : (comp[0] == 'J' || comp[0] == 'D') ? 8 : (comp[0] == 'I' || comp[0] == 'F') ? 4 : (comp[0] == 'C' || comp[0] == 'S') ? 2 : 1);
}

int32_t jc_jdi_eventset_isEmpty(int64_t self) { return jc_jdi_eventset_size(self) == 0; }
int32_t jc_jdi_eventset_contains(int64_t self, int64_t ev) {
  JDiState *s = jdi_state(self);
  if (!s) return 0;
  for (int i = 0; i < jdlist_size(s->o1); i++)
    if (jdlist_get(s->o1, i) == ev) return 1;
  return 0;
}

int64_t jc_jdi_object_toString(int64_t o) {
  JDiState *s = jdi_state(o);
  if (!s) return jds("");
  if (s->kind == DS_VALUE || s->kind == DS_VOID) {
    switch (s->tag) {
      case 'Z': return jds(s->id ? "true" : "false");
      case 'B': case 'S': case 'I': return jc_int_to_string((int32_t)s->id);
      case 'J': return jc_long_to_string(s->id);
      case 'C': { uint16_t c = (uint16_t)s->id; char b[4] = {0}; b[0] = (char)c; return jds(b); }
      case 'F': return jc_float_to_string(s->id);
      case 'D': return jc_double_to_string(s->id);
      case 'V': return jds("void");
      default: break;
    }
  }
  if (s->kind == DS_STRING) return jc_jdi_string_value(o);
  if (s->kind == DS_TYPE) {
    jdi_ensure_sig(s);
    if (s->s1) { char *n = jdi_sig_name(s->s1); int64_t r = jds(n); free(n); return r; }
  }
  if (s->kind == DS_METHOD) {
    int64_t sb = jc_sb_new();
    if (s->s1) jc_sb_append_str(sb, jds(s->s1));
    if (s->s2) jc_sb_append_str(sb, jds(s->s2));
    return jc_sb_to_string(sb);
  }
  if (s->kind == DS_LOCATION) {
    int64_t sb = jc_sb_new();
    int64_t t = jc_jdi_location_declaringType(o);
    if (t) { int64_t tn = jc_jdi_ref_name(t); if (tn) jc_sb_append_str(sb, tn); }
    int64_t m = jc_jdi_location_method(o);
    if (m) { int64_t mn = jc_jdi_method_name(m); if (mn) { jc_sb_append_char(sb, '.'); jc_sb_append_str(sb, mn); } }
    jc_sb_append_char(sb, ':'); jc_sb_append_int(sb, (int32_t)s->id3);
    return jc_sb_to_string(sb);
  }
  if (s->s1) return jds(s->s1);
  return jds("jdi mirror");
}

int64_t jc_jdi_method_locationsOfLine(int64_t self, int32_t line) {
  int64_t all = jc_jdi_method_lineTable(self);
  int64_t out = jdlist_new();
  for (int i = 0; i < jdlist_size(all); i++) {
    int64_t loc = jdlist_get(all, i);
    JDiState *ls = jdi_state(loc);
    if (ls && (int32_t)ls->n1 == line) jdlist_add(out, loc);
  }
  return out;
}
int64_t jc_jdi_ref_allLineLocations(int64_t self) {
  int64_t methods = jc_jdi_ref_methods(self);
  int64_t out = jdlist_new();
  for (int i = 0; i < jdlist_size(methods); i++) {
    int64_t lines = jc_jdi_method_lineTable(jdlist_get(methods, i));
    for (int j = 0; j < jdlist_size(lines); j++) jdlist_add(out, jdlist_get(lines, j));
  }
  return out;
}
int64_t jc_jdi_ref_locationsOfLine(int64_t self, int32_t line) {
  int64_t methods = jc_jdi_ref_methods(self);
  int64_t out = jdlist_new();
  for (int i = 0; i < jdlist_size(methods); i++) {
    int64_t ls = jc_jdi_method_locationsOfLine(jdlist_get(methods, i), line);
    for (int j = 0; j < jdlist_size(ls); j++) jdlist_add(out, jdlist_get(ls, j));
  }
  return out;
}
int64_t jc_jdi_method_locationOfCodeIndex(int64_t self, int64_t index) {
  JDiState *s = jdi_state(self);
  if (!s || !s->vm) return 0;
  return jdi_location_mirror(s->vm, s->id2, s->id, index);
}

int64_t jc_jdi_method_locationsOfLine_stratum(int64_t self, int64_t s1, int64_t s2, int32_t line) {
  (void)s1; (void)s2; return jc_jdi_method_locationsOfLine(self, line);
}
int64_t jc_jdi_ref_locationsOfLine_stratum(int64_t self, int64_t s1, int64_t s2, int32_t line) {
  (void)s1; (void)s2; return jc_jdi_ref_locationsOfLine(self, line);
}
