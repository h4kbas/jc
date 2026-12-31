/* javax.smartcardio: terminal/card/APDU implementations. The PC/SC provider
   is loaded dynamically from the host (pcsc-lite on Unix, WinSCard on
   Windows); when no host service is available the JDK-compatible "None"
   provider is exposed with no terminals. */
#include "jc.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define SC_CALL __stdcall
#define sc_sleep_ms(ms) Sleep((DWORD)(ms))
#ifndef strcasecmp
#define strcasecmp _stricmp
#endif
#else
#include <strings.h>
#include <unistd.h>
#define SC_CALL
static void sc_sleep_ms(int ms) {
  if (ms <= 0) return;
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
}
#endif

extern int64_t jc_provider_named_custom(const char *name, double version, const char *info);
extern int64_t jc_provider_getName(int64_t o);

/* ----------------------------------------------------------- helpers */

static int64_t sc_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *sc_dup(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s) + 1;
  char *p = (char *)GC_MALLOC(n);
  memcpy(p, s, n);
  return p;
}

static char *sc_dup_n(const char *s, size_t n) {
  char *p = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(p, s, n);
  p[n] = 0;
  return p;
}

static char *sc_utf8(int64_t s) {
  if (s == 0) return NULL;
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

static int sc_class_is(int64_t o, const char *name) {
  if (o == 0) return 0;
  jc_class *k = jc_class_of(o);
  if (!k || !k->name) return 0;
  for (; k; k = k->super) if (strcmp(k->name, name) == 0) return 1;
  return 0;
}

static int64_t sc_new_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/Object");
  return (int64_t)(intptr_t)jc_alloc(k);
}

static void sc_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}

static jc_array *sc_bytes(const uint8_t *p, int32_t n) {
  if (n < 0) n = 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0 && p) memcpy(a->data, p, (size_t)n);
  return a;
}

static int64_t sc_new_bytes(const uint8_t *p, int32_t n) {
  return (int64_t)(intptr_t)sc_bytes(p, n);
}

static int32_t sc_alen(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static uint8_t *sc_adata(int64_t a) { return a ? (uint8_t *)((jc_array *)(intptr_t)a)->data : NULL; }

static int32_t sc_java_hash(const uint8_t *p, int n) {
  int32_t h = 1;
  for (int i = 0; i < n; i++) h = 31 * h + (int8_t)p[i];
  return h;
}

/* ------------------------------------------------------- PC/SC binding */

typedef int32_t sc_long;
typedef intptr_t sc_context;
typedef struct { uint32_t dwProtocol; uint32_t cbPcsclen; } sc_io_request;
typedef struct {
  const char *szReader;
  void *pvUserData;
  uint32_t dwCurrentState;
  uint32_t dwEventState;
  uint32_t cbAtr;
  uint8_t rgbAtr[36];
} sc_reader_state;

typedef sc_long (SC_CALL *sc_establish_fn)(uint32_t, const void *, const void *, sc_context *);
typedef sc_long (SC_CALL *sc_release_fn)(sc_context);
typedef sc_long (SC_CALL *sc_list_readers_fn)(sc_context, const char *, char *, uint32_t *);
typedef sc_long (SC_CALL *sc_get_status_change_fn)(sc_context, uint32_t, sc_reader_state *, uint32_t);
typedef sc_long (SC_CALL *sc_connect_fn)(sc_context, const char *, uint32_t, uint32_t, sc_context *, uint32_t *);
typedef sc_long (SC_CALL *sc_disconnect_fn)(sc_context, uint32_t);
typedef sc_long (SC_CALL *sc_begin_tx_fn)(sc_context);
typedef sc_long (SC_CALL *sc_end_tx_fn)(sc_context, uint32_t);
typedef sc_long (SC_CALL *sc_status_fn)(sc_context, char *, uint32_t *, uint32_t *, uint32_t *, uint8_t *, uint32_t *);
typedef sc_long (SC_CALL *sc_transmit_fn)(sc_context, const sc_io_request *, const uint8_t *, uint32_t,
                                          sc_io_request *, uint8_t *, uint32_t *);
typedef sc_long (SC_CALL *sc_control_fn)(sc_context, uint32_t, const void *, uint32_t,
                                         void *, uint32_t, uint32_t *);
typedef sc_long (SC_CALL *sc_valid_fn)(sc_context);
typedef sc_long (SC_CALL *sc_free_memory_fn)(sc_context, const void *);

typedef struct {
  void *lib;
  sc_establish_fn establish;
  sc_release_fn release;
  sc_list_readers_fn listReaders;
  sc_get_status_change_fn getStatusChange;
  sc_connect_fn connect;
  sc_disconnect_fn disconnect;
  sc_begin_tx_fn beginTransaction;
  sc_end_tx_fn endTransaction;
  sc_status_fn status;
  sc_transmit_fn transmit;
  sc_control_fn control;
  sc_valid_fn isValidContext;
  sc_free_memory_fn freeMemory;
} sc_api;

static sc_api g_sc;
static int g_sc_loaded = 0;
static int g_sc_ok = 0;

static void *sc_sym(void *lib, const char *name) { return jc_dl_symbol(lib, name); }

static int sc_load_api(void) {
  if (g_sc_loaded) return g_sc_ok;
  g_sc_loaded = 1;
  memset(&g_sc, 0, sizeof g_sc);
  const char *cands[] = {
#ifdef _WIN32
    "winscard.dll",
#elif defined(__APPLE__)
    "/System/Library/Frameworks/PCSC.framework/PCSC",
    "PCSC",
    "libpcsclite.1.dylib",
#else
    "libpcsclite.so.1",
    "libpcsclite.so",
#endif
    NULL
  };
  for (int c = 0; cands[c] != NULL && !g_sc_ok; c++) {
    void *h = jc_dl_open(cands[c]);
    if (!h) continue;
    g_sc.lib = h;
    g_sc.establish = (sc_establish_fn)sc_sym(h, "SCardEstablishContext");
    g_sc.release = (sc_release_fn)sc_sym(h, "SCardReleaseContext");
    g_sc.listReaders = (sc_list_readers_fn)sc_sym(h, "SCardListReaders");
    g_sc.getStatusChange = (sc_get_status_change_fn)sc_sym(h, "SCardGetStatusChange");
    g_sc.connect = (sc_connect_fn)sc_sym(h, "SCardConnect");
    g_sc.disconnect = (sc_disconnect_fn)sc_sym(h, "SCardDisconnect");
    g_sc.beginTransaction = (sc_begin_tx_fn)sc_sym(h, "SCardBeginTransaction");
    g_sc.endTransaction = (sc_end_tx_fn)sc_sym(h, "SCardEndTransaction");
    g_sc.status = (sc_status_fn)sc_sym(h, "SCardStatus");
    g_sc.transmit = (sc_transmit_fn)sc_sym(h, "SCardTransmit");
    g_sc.control = (sc_control_fn)sc_sym(h, "SCardControl");
    g_sc.isValidContext = (sc_valid_fn)sc_sym(h, "SCardIsValidContext");
    g_sc.freeMemory = (sc_free_memory_fn)sc_sym(h, "SCardFreeMemory");
    if (g_sc.establish && g_sc.release && g_sc.listReaders && g_sc.getStatusChange &&
        g_sc.connect && g_sc.disconnect && g_sc.beginTransaction && g_sc.endTransaction &&
        g_sc.status && g_sc.transmit && g_sc.control && g_sc.isValidContext) {
      g_sc_ok = 1;
    } else {
      jc_dl_close(h);
      memset(&g_sc, 0, sizeof g_sc);
    }
  }
  return g_sc_ok;
}

static const uint32_t SC_SCOPE_SYSTEM = 2;
static const uint32_t SC_SCOPE_USER = 0;
static const uint32_t SC_SHARE_SHARED = 2;
static const uint32_t SC_PROTOCOL_T0 = 1;
static const uint32_t SC_PROTOCOL_T1 = 2;
static const uint32_t SC_PROTOCOL_ANY = 3;
static const uint32_t SC_LEAVE_CARD = 0;
static const uint32_t SC_RESET_CARD = 1;
static const uint32_t SC_STATE_PRESENT = 0x0020;
static const uint32_t SC_STATE_EMPTY = 0x0010;
static const uint32_t SC_STATE_MUTE = 0x0100;
static const int32_t SC_E_NO_READERS = (int32_t)0x8010002E;
static const int32_t SC_E_NO_SMARTCARD = (int32_t)0x8010000C;
static const int32_t SC_E_READER_UNAVAILABLE = (int32_t)0x80100017;
static const int32_t SC_W_REMOVED_CARD = (int32_t)0x80100069;
static const int32_t SC_W_RESET_CARD = (int32_t)0x80100068;

static sc_context sc_establish(void) {
  if (!sc_load_api()) return 0;
  sc_context ctx = 0;
  if (g_sc.establish(SC_SCOPE_SYSTEM, NULL, NULL, &ctx) != 0 || ctx == 0) {
    ctx = 0;
    if (g_sc.establish(SC_SCOPE_USER, NULL, NULL, &ctx) != 0) return 0;
  }
  return ctx;
}

static void sc_release(sc_context ctx) {
  if (ctx && g_sc.release) g_sc.release(ctx);
}

static int sc_available(void) {
  if (!sc_load_api()) return 0;
  sc_context ctx = sc_establish();
  if (!ctx) return 0;
  sc_release(ctx);
  return 1;
}

static int sc_reader_present(sc_context ctx, const char *name, uint8_t *atr, int *atrLen) {
  if (atrLen) *atrLen = 0;
  if (!ctx || !name) return 0;
  sc_reader_state rs;
  memset(&rs, 0, sizeof rs);
  rs.szReader = name;
  rs.dwCurrentState = 0;
  sc_long rc = g_sc.getStatusChange(ctx, 0, &rs, 1);
  if (rc != 0) return 0;
  int present = (rs.dwEventState & SC_STATE_PRESENT) != 0 &&
                (rs.dwEventState & (SC_STATE_EMPTY | SC_STATE_MUTE)) == 0;
  if (present && atr && atrLen && rs.cbAtr > 0) {
    int n = (int)rs.cbAtr;
    if (n > 33) n = 33;
    memcpy(atr, rs.rgbAtr, (size_t)n);
    *atrLen = n;
  }
  return present;
}

static int sc_list_reader_names(sc_context ctx, char ***namesOut) {
  *namesOut = NULL;
  if (!ctx) return 0;
  uint32_t len = 0;
  sc_long rc = g_sc.listReaders(ctx, NULL, NULL, &len);
  if (rc != 0 && rc != SC_E_NO_READERS) return 0;
  if (len == 0) return 0;
  char *buf = (char *)GC_MALLOC(len + 2);
  uint32_t got = len;
  rc = g_sc.listReaders(ctx, NULL, buf, &got);
  if (rc == SC_E_NO_READERS) return 0;
  if (rc != 0 || got == 0) return 0;
  int cap = 8, n = 0;
  char **names = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
  uint32_t i = 0;
  while (i < got && buf[i] != 0) {
    const char *s = buf + i;
    size_t sl = strlen(s);
    if (sl > 0) {
      if (n == cap) {
        cap *= 2;
        char **grown = (char **)GC_MALLOC(sizeof(char *) * (size_t)cap);
        memcpy(grown, names, sizeof(char *) * (size_t)n);
        names = grown;
      }
      names[n++] = sc_dup_n(s, sl);
    }
    i += (uint32_t)sl + 1;
  }
  *namesOut = names;
  return n;
}

/* --------------------------------------------------- card/APDU values */

typedef struct sc_atr {
  uint8_t *bytes;
  int32_t len;
  int32_t histOff;
  int32_t histLen;
} sc_atr;

static sc_atr *sc_atr_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_atr *a = *(sc_atr **)((char *)(intptr_t)o + 8);
  if (!a) jc_throw_null();
  return a;
}

static void sc_atr_parse(sc_atr *a) {
  a->histOff = 0;
  a->histLen = 0;
  if (a->len < 2) return;
  int y = a->bytes[1] >> 4;
  int k = a->bytes[1] & 0x0f;
  int i = 2;
  int guard = 0;
  while (y && i < a->len && guard++ < 16) {
    if (y & 1) i++;
    if (y & 2) i++;
    if (y & 4) i++;
    if (y & 8) {
      if (i >= a->len) break;
      y = a->bytes[i] >> 4;
      i++;
    } else {
      y = 0;
    }
  }
  if (i + k <= a->len) {
    a->histOff = i;
    a->histLen = k;
  }
}

static sc_atr *sc_atr_new(const uint8_t *p, int32_t n) {
  sc_atr *a = (sc_atr *)GC_MALLOC(sizeof(sc_atr));
  memset(a, 0, sizeof *a);
  a->len = n < 0 ? 0 : n;
  a->bytes = (uint8_t *)GC_MALLOC((size_t)(a->len > 0 ? a->len : 1));
  if (a->len > 0 && p) memcpy(a->bytes, p, (size_t)a->len);
  sc_atr_parse(a);
  return a;
}

typedef struct sc_apdu_cmd {
  uint8_t *apdu;
  int32_t len;
  uint8_t cla, ins, p1, p2;
  int32_t nc;
  int32_t ne;
  int32_t dataOff;
} sc_apdu_cmd;

static sc_apdu_cmd *sc_cmd_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_apdu_cmd *a = *(sc_apdu_cmd **)((char *)(intptr_t)o + 8);
  if (!a) jc_throw_null();
  return a;
}

static void sc_cmd_parse(sc_apdu_cmd *a, const uint8_t *b, int32_t n) {
  if (n < 4) sc_throw("java/lang/IllegalArgumentException", "apdu must be at least 4 bytes long");
  a->len = n;
  a->apdu = (uint8_t *)GC_MALLOC((size_t)n);
  memcpy(a->apdu, b, (size_t)n);
  a->cla = a->apdu[0]; a->ins = a->apdu[1]; a->p1 = a->apdu[2]; a->p2 = a->apdu[3];
  a->nc = 0; a->ne = 0; a->dataOff = -1;
  if (n == 4) return;
  if (a->apdu[4] != 0) {
    int lc = a->apdu[4];
    if (n == 5 + lc) {
      a->nc = lc;
      a->dataOff = 5;
    } else if (n == 6 + lc) {
      a->nc = lc;
      a->dataOff = 5;
      int le = a->apdu[5 + lc];
      a->ne = le == 0 ? 256 : le;
    } else {
      sc_throw("java/lang/IllegalArgumentException", "invalid APDU length");
    }
    return;
  }
  if (n == 5) {
    a->ne = 256;
    return;
  }
  if (n == 7) {
    int le = ((int)a->apdu[5] << 8) | a->apdu[6];
    a->ne = le == 0 ? 65536 : le;
    return;
  }
  if (n >= 8) {
    int lc = ((int)a->apdu[5] << 8) | a->apdu[6];
    if (n == 7 + lc) {
      a->nc = lc;
      a->dataOff = 7;
    } else if (n == 9 + lc) {
      a->nc = lc;
      a->dataOff = 7;
      int le = ((int)a->apdu[7 + lc] << 8) | a->apdu[8 + lc];
      a->ne = le == 0 ? 65536 : le;
    } else {
      sc_throw("java/lang/IllegalArgumentException", "invalid APDU length");
    }
    return;
  }
  sc_throw("java/lang/IllegalArgumentException", "invalid APDU length");
}

static void sc_cmd_set(sc_apdu_cmd *a, const uint8_t *b, int32_t n) {
  a->len = n;
  a->apdu = (uint8_t *)GC_MALLOC((size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(a->apdu, b, (size_t)n);
  a->cla = n > 0 ? a->apdu[0] : 0;
  a->ins = n > 1 ? a->apdu[1] : 0;
  a->p1 = n > 2 ? a->apdu[2] : 0;
  a->p2 = n > 3 ? a->apdu[3] : 0;
  a->nc = 0; a->ne = 0; a->dataOff = -1;
}

static int32_t sc_cmd_field(int64_t o, int32_t which) {
  sc_apdu_cmd *a = sc_cmd_of(o);
  switch (which) {
    case 0: return a->cla & 0xff;
    case 1: return a->ins & 0xff;
    case 2: return a->p1 & 0xff;
    case 3: return a->p2 & 0xff;
    case 4: return a->nc;
    default: return a->ne;
  }
}

typedef struct sc_apdu_rsp {
  uint8_t *apdu;
  int32_t len;
} sc_apdu_rsp;

int64_t jc_sc_terminal_getName(int64_t o);

static sc_apdu_rsp *sc_rsp_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_apdu_rsp *a = *(sc_apdu_rsp **)((char *)(intptr_t)o + 8);
  if (!a) jc_throw_null();
  return a;
}

/* --------------------------------------------- factory / terminals */

typedef struct sc_terms_state {
  int32_t kind; /* 0 none, 1 pcsc */
  int32_t count;
  char **names;
  int32_t *present;
} sc_terms_state;

typedef struct sc_factory_state {
  int32_t kind;
  int32_t pad;
  int64_t type;
  int64_t provider;
  int64_t terminals;
} sc_factory_state;

static sc_factory_state *sc_factory_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_factory_state *f = *(sc_factory_state **)((char *)(intptr_t)o + 8);
  if (!f) jc_throw_null();
  return f;
}

static sc_terms_state *sc_terms_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_terms_state *s = *(sc_terms_state **)((char *)(intptr_t)o + 8);
  if (!s) {
    s = (sc_terms_state *)GC_MALLOC(sizeof(sc_terms_state));
    memset(s, 0, sizeof *s);
    *(sc_terms_state **)((char *)(intptr_t)o + 8) = s;
  }
  return s;
}

static int64_t g_sc_default_factory;
static int64_t g_sc_default_terminals;
static int64_t g_sc_state_objs[5];

static int64_t sc_state_obj(int32_t ord);

static int64_t sc_make_factory(int32_t kind) {
  int64_t o = sc_new_obj("javax/smartcardio/TerminalFactory");
  sc_factory_state *f = (sc_factory_state *)GC_MALLOC(sizeof(sc_factory_state));
  memset(f, 0, sizeof *f);
  f->kind = kind;
  f->type = sc_str(kind ? "PC/SC" : "None");
  f->provider = kind ? jc_provider_named_custom("SunPCSC", 1.0, "SunPCSC smartcard provider")
                     : jc_provider_named_custom("None", 1.0, "none");
  *(sc_factory_state **)((char *)(intptr_t)o + 8) = f;
  return o;
}

int64_t jc_sc_defaultType(void) {
  return sc_str(sc_available() ? "PC/SC" : "None");
}

int64_t jc_sc_defaultFactory(void) {
  int32_t kind = sc_available() ? 1 : 0;
  if (!g_sc_default_factory) g_sc_default_factory = sc_make_factory(kind);
  return g_sc_default_factory;
}

int64_t jc_sc_getInstance(int64_t typeStr, int64_t params) {
  (void)params;
  if (typeStr == 0) jc_throw_null();
  char *t = sc_utf8(typeStr);
  if (t && strcasecmp(t, "PC/SC") == 0) {
    if (sc_available()) return sc_make_factory(1);
    sc_throw("java/security/NoSuchAlgorithmException", "Error constructing TerminalFactory for PC/SC using SunPCSC");
    return 0;
  }
  char msg[256];
  snprintf(msg, sizeof msg, "%s TerminalFactory not available", t ? t : "null");
  sc_throw("java/security/NoSuchAlgorithmException", msg);
  return 0;
}

int64_t jc_sc_getInstance_providerName(int64_t typeStr, int64_t params, int64_t provNameStr) {
  if (provNameStr == 0) jc_throw_null();
  char *pn = sc_utf8(provNameStr);
  if (!pn || strcmp(pn, "SunPCSC") != 0) {
    sc_throw("java/security/NoSuchProviderException", pn ? pn : "null");
    return 0;
  }
  return jc_sc_getInstance(typeStr, params);
}

int64_t jc_sc_getInstance_provider(int64_t typeStr, int64_t params, int64_t prov) {
  if (prov == 0) jc_throw_null();
  // Accept a Provider object whose name is SunPCSC.
  int64_t name = 0;
  jc_class *k = jc_class_of(prov);
  if (k && k->name && strcmp(k->name, "java/security/Provider") == 0) {
    // The provider state is a pointer whose first field is the name C string.
    char **slot = *(char ***)((char *)(intptr_t)prov + 8);
    if (slot && slot[0] && strcmp(slot[0], "SunPCSC") == 0) return jc_sc_getInstance(typeStr, params);
  }
  (void)name;
  sc_throw("java/security/NoSuchAlgorithmException", "TerminalFactory provider does not support PC/SC");
  return 0;
}

int64_t jc_sc_factory_getProvider(int64_t o) { return sc_factory_of(o)->provider; }
int64_t jc_sc_factory_getType(int64_t o) { return sc_factory_of(o)->type; }

int64_t jc_sc_factory_terminals(int64_t o) {
  sc_factory_state *f = sc_factory_of(o);
  if (f->terminals) return f->terminals;
  int64_t t = sc_new_obj("javax/smartcardio/CardTerminals");
  sc_terms_state *st = (sc_terms_state *)GC_MALLOC(sizeof(sc_terms_state));
  memset(st, 0, sizeof *st);
  st->kind = f->kind;
  *(sc_terms_state **)((char *)(intptr_t)t + 8) = st;
  f->terminals = t;
  return t;
}

int64_t jc_sc_factory_toString(int64_t o) {
  sc_factory_state *f = sc_factory_of(o);
  char *type = sc_utf8(f->type);
  char *prov = NULL;
  if (f->provider) {
    int64_t pn = jc_provider_getName(f->provider);
    prov = sc_utf8(pn);
  }
  char buf[512];
  snprintf(buf, sizeof buf, "TerminalFactory for type %s from provider %s",
           type ? type : "None", prov ? prov : "None");
  return sc_str(buf);
}

int64_t jc_sc_state(int32_t ord) { return sc_state_obj(ord); }

static int64_t sc_state_obj(int32_t ord) {
  if (ord < 0 || ord > 4) ord = 0;
  if (g_sc_state_objs[ord]) return g_sc_state_objs[ord];
  static const char *names[5] = {"ALL", "CARD_PRESENT", "CARD_ABSENT", "CARD_INSERTION", "CARD_REMOVAL"};
  int64_t o = sc_new_obj("javax/smartcardio/CardTerminals$State");
  jc_enum_init(o, sc_str(names[ord]), ord);
  g_sc_state_objs[ord] = o;
  return o;
}

int64_t jc_sc_state_values(void) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/smartcardio/CardTerminals$State;"), 5, 8);
  for (int i = 0; i < 5; i++) ((int64_t *)a->data)[i] = sc_state_obj(i);
  return (int64_t)(intptr_t)a;
}

int64_t jc_sc_state_valueOf(int64_t name) {
  char *s = sc_utf8(name);
  static const char *names[5] = {"ALL", "CARD_PRESENT", "CARD_ABSENT", "CARD_INSERTION", "CARD_REMOVAL"};
  for (int i = 0; s && i < 5; i++) if (strcmp(s, names[i]) == 0) return sc_state_obj(i);
  sc_throw("java/lang/IllegalArgumentException", "No enum constant CardTerminals.State");
  return 0;
}

static int64_t sc_make_terminal(const char *name) {
  int64_t o = sc_new_obj("javax/smartcardio/CardTerminal");
  *(int64_t *)((char *)(intptr_t)o + 8) = sc_str(name);
  return o;
}

static int sc_snap_find(sc_terms_state *old, const char *name) {
  if (!old || !old->names) return -1;
  for (int i = 0; i < old->count; i++) {
    if (old->names[i] && strcmp(old->names[i], name) == 0) return i;
  }
  return -1;
}

int64_t jc_sc_terminals_list_state(int64_t o, int64_t stateObj) {
  sc_terms_state *s = sc_terms_of(o);
  if (stateObj == 0) jc_throw_null();
  int state = jc_enum_ordinal(stateObj);
  int64_t list = sc_new_obj("java/util/ArrayList");
  jc_list_init(list);
  if (s->kind == 0 || !sc_load_api()) {
    return list;
  }
  sc_context ctx = sc_establish();
  if (!ctx) return list;
  char **names = NULL;
  int count = sc_list_reader_names(ctx, &names);
  int32_t *present = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)(count > 0 ? count : 1));
  for (int i = 0; i < count; i++) present[i] = sc_reader_present(ctx, names[i], NULL, NULL);
  sc_release(ctx);
  for (int i = 0; i < count; i++) {
    int oldIdx = sc_snap_find(s, names[i]);
    int was = oldIdx >= 0 ? s->present[oldIdx] : 0;
    int include = 0;
    switch (state) {
      case 0: include = 1; break;               /* ALL */
      case 1: include = present[i]; break;      /* CARD_PRESENT */
      case 2: include = !present[i]; break;     /* CARD_ABSENT */
      case 3: include = present[i] && !was; break;  /* CARD_INSERTION */
      case 4: include = !present[i] && was; break;  /* CARD_REMOVAL */
      default: include = 0;
    }
    if (include) jc_list_add(list, sc_make_terminal(names[i]));
  }
  s->count = count;
  s->names = (char **)GC_MALLOC(sizeof(char *) * (size_t)(count > 0 ? count : 1));
  s->present = present;
  for (int i = 0; i < count; i++) s->names[i] = sc_dup(names[i]);
  return list;
}

int64_t jc_sc_terminals_list(int64_t o) {
  return jc_sc_terminals_list_state(o, sc_state_obj(0));
}

int64_t jc_sc_terminals_getTerminal(int64_t o, int64_t nameStr) {
  if (nameStr == 0) jc_throw_null();
  char *want = sc_utf8(nameStr);
  int64_t list = jc_sc_terminals_list(o);
  int32_t n = jc_list_size(list);
  for (int32_t i = 0; i < n; i++) {
    int64_t t = jc_list_get(list, i);
    int64_t nm = jc_sc_terminal_getName(t);
    char *have = sc_utf8(nm);
    if (have && want && strcmp(have, want) == 0) return t;
  }
  return 0;
}

int64_t jc_sc_terminals_wait_timeout(int64_t o, int64_t timeout) {
  if (timeout < 0) {
    sc_throw("java/lang/IllegalArgumentException", "timeout must be non-negative");
    return 0;
  }
  sc_terms_state *s = sc_terms_of(o);
  if (s->kind == 0 || !sc_load_api()) {
    sc_throw("java/lang/IllegalStateException", "no terminals");
    return 0;
  }
  sc_context ctx = sc_establish();
  if (!ctx) {
    sc_throw("java/lang/IllegalStateException", "no terminals");
    return 0;
  }
  char **names = NULL;
  int count = sc_list_reader_names(ctx, &names);
  if (count == 0) {
    sc_release(ctx);
    sc_throw("java/lang/IllegalStateException", "no terminals");
    return 0;
  }
  int32_t *before = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)count);
  for (int i = 0; i < count; i++) before[i] = sc_reader_present(ctx, names[i], NULL, NULL);
  int64_t deadline = timeout > 0 ? jc_system_currentTimeMillis() + timeout : 0;
  int changed = 0;
  for (;;) {
    for (int i = 0; i < count; i++) {
      int now = sc_reader_present(ctx, names[i], NULL, NULL);
      if (now != before[i]) { changed = 1; break; }
    }
    if (changed) break;
    if (timeout > 0 && jc_system_currentTimeMillis() >= deadline) break;
    sc_sleep_ms(50);
  }
  sc_release(ctx);
  return changed;
}

void jc_sc_terminals_wait(int64_t o) {
  (void)jc_sc_terminals_wait_timeout(o, 0);
}

/* --------------------------------------------------------- terminals */

int64_t jc_sc_terminal_getName(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)o + 8);
}

int32_t jc_sc_terminal_isCardPresent(int64_t o) {
  if (!sc_load_api()) return 0;
  char *name = sc_utf8(jc_sc_terminal_getName(o));
  sc_context ctx = sc_establish();
  if (!ctx) return 0;
  int present = sc_reader_present(ctx, name, NULL, NULL);
  sc_release(ctx);
  return present;
}

int32_t jc_sc_terminal_waitPresent(int64_t o, int64_t timeout) {
  if (timeout < 0) { sc_throw("java/lang/IllegalArgumentException", "timeout must be non-negative"); return 0; }
  int64_t deadline = timeout > 0 ? jc_system_currentTimeMillis() + timeout : 0;
  for (;;) {
    if (jc_sc_terminal_isCardPresent(o)) return 1;
    if (timeout > 0 && jc_system_currentTimeMillis() >= deadline) return 0;
    if (timeout == 0) { sc_sleep_ms(50); continue; }
    sc_sleep_ms(20);
  }
}

int32_t jc_sc_terminal_waitAbsent(int64_t o, int64_t timeout) {
  if (timeout < 0) { sc_throw("java/lang/IllegalArgumentException", "timeout must be non-negative"); return 0; }
  int64_t deadline = timeout > 0 ? jc_system_currentTimeMillis() + timeout : 0;
  for (;;) {
    if (!jc_sc_terminal_isCardPresent(o)) return 1;
    if (timeout > 0 && jc_system_currentTimeMillis() >= deadline) return 0;
    if (timeout == 0) { sc_sleep_ms(50); continue; }
    sc_sleep_ms(20);
  }
}

/* ------------------------------------------------------------- cards */

typedef struct sc_card_state {
  sc_context ctx;
  sc_context handle;
  int32_t protocol;
  int32_t connected;
  int32_t kind;
  int32_t pad;
  int64_t atr;
  int64_t basicChannel;
  int64_t logical[4];
  char *name;
} sc_card_state;

static sc_card_state *sc_card_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_card_state *c = *(sc_card_state **)((char *)(intptr_t)o + 8);
  if (!c) jc_throw_null();
  return c;
}

static void sc_throw_card_error(int32_t rc, const char *op) {
  if (rc == SC_E_NO_SMARTCARD || rc == SC_E_READER_UNAVAILABLE ||
      rc == SC_W_REMOVED_CARD || rc == SC_W_RESET_CARD) {
    sc_throw("javax/smartcardio/CardNotPresentException", op);
  } else {
    char msg[128];
    snprintf(msg, sizeof msg, "%s failed (0x%08x)", op, (unsigned)rc);
    sc_throw("javax/smartcardio/CardException", msg);
  }
}

int64_t jc_sc_terminal_connect(int64_t term, int64_t protocolStr) {
  if (protocolStr == 0) jc_throw_null();
  char *proto = sc_utf8(protocolStr);
  uint32_t pref = 0;
  if (proto && strcmp(proto, "*") == 0) pref = SC_PROTOCOL_ANY;
  else if (proto && strcasecmp(proto, "T=0") == 0) pref = SC_PROTOCOL_T0;
  else if (proto && strcasecmp(proto, "T=1") == 0) pref = SC_PROTOCOL_T1;
  else if (proto && (strcasecmp(proto, "T=0, T=1") == 0 || strcasecmp(proto, "T=0,T=1") == 0))
    pref = SC_PROTOCOL_T0 | SC_PROTOCOL_T1;
  else {
    sc_throw("java/lang/IllegalArgumentException", "Unsupported protocol");
    return 0;
  }
  if (!sc_load_api()) {
    sc_throw("javax/smartcardio/CardNotPresentException", "No card present");
    return 0;
  }
  char *name = sc_utf8(jc_sc_terminal_getName(term));
  sc_context ctx = sc_establish();
  if (!ctx) {
    sc_throw("javax/smartcardio/CardException", "Unable to establish PC/SC context");
    return 0;
  }
  sc_context card = 0;
  uint32_t active = 0;
  sc_long rc = g_sc.connect(ctx, name, SC_SHARE_SHARED, pref, &card, &active);
  if (rc != 0) {
    sc_release(ctx);
    sc_throw_card_error(rc, "SCardConnect");
    return 0;
  }
  sc_card_state *st = (sc_card_state *)GC_MALLOC(sizeof(sc_card_state));
  memset(st, 0, sizeof *st);
  st->ctx = ctx;
  st->handle = card;
  st->protocol = (int32_t)active;
  st->connected = 1;
  st->kind = 1;
  st->name = name;
  uint8_t atr[64];
  uint32_t atrLen = sizeof atr;
  uint32_t state = 0, protocol = 0, readerLen = 0;
  if (g_sc.status(card, NULL, &readerLen, &state, &protocol, atr, &atrLen) == 0) {
    if (protocol) st->protocol = (int32_t)protocol;
  } else {
    atrLen = 0;
  }
  int64_t atrObj = sc_new_obj("javax/smartcardio/ATR");
  *(sc_atr **)((char *)(intptr_t)atrObj + 8) = sc_atr_new(atr, (int32_t)atrLen);
  st->atr = atrObj;
  int64_t o = sc_new_obj("javax/smartcardio/Card");
  *(sc_card_state **)((char *)(intptr_t)o + 8) = st;
  return o;
}

int64_t jc_sc_card_getATR(int64_t o) {
  sc_card_state *c = sc_card_of(o);
  if (c->atr) return c->atr;
  int64_t atrObj = sc_new_obj("javax/smartcardio/ATR");
  *(sc_atr **)((char *)(intptr_t)atrObj + 8) = sc_atr_new(NULL, 0);
  c->atr = atrObj;
  return atrObj;
}

int64_t jc_sc_card_getProtocol(int64_t o) {
  sc_card_state *c = sc_card_of(o);
  if (c->protocol == (int32_t)SC_PROTOCOL_T0) return sc_str("T=0");
  if (c->protocol == (int32_t)SC_PROTOCOL_T1) return sc_str("T=1");
  if ((c->protocol & (SC_PROTOCOL_T0 | SC_PROTOCOL_T1)) == (SC_PROTOCOL_T0 | SC_PROTOCOL_T1))
    return sc_str("T=0, T=1");
  return sc_str("*");
}

/* --------------------------------------------------------- channels */

typedef struct sc_channel_state {
  int64_t card;
  int32_t number;
  int32_t closed;
} sc_channel_state;

static sc_channel_state *sc_channel_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_channel_state *c = *(sc_channel_state **)((char *)(intptr_t)o + 8);
  if (!c) jc_throw_null();
  return c;
}

static int64_t sc_make_channel(int64_t cardObj, int32_t number) {
  int64_t o = sc_new_obj("javax/smartcardio/CardChannel");
  sc_channel_state *ch = (sc_channel_state *)GC_MALLOC(sizeof(sc_channel_state));
  memset(ch, 0, sizeof *ch);
  ch->card = cardObj;
  ch->number = number;
  *(sc_channel_state **)((char *)(intptr_t)o + 8) = ch;
  return o;
}

int64_t jc_sc_card_getBasicChannel(int64_t o) {
  sc_card_state *c = sc_card_of(o);
  if (!c->basicChannel) c->basicChannel = sc_make_channel(o, 0);
  return c->basicChannel;
}

static int sc_card_raw_transmit(sc_card_state *c, const uint8_t *cmd, int cmdLen, int channel,
                                uint8_t *out, int *outLen) {
  if (!c || !c->connected || c->handle == 0) {
    sc_throw("javax/smartcardio/CardNotPresentException", "Card is disconnected");
    return 0;
  }
  uint8_t *tx = (uint8_t *)GC_MALLOC((size_t)(cmdLen > 0 ? cmdLen : 1));
  if (cmdLen > 0) memcpy(tx, cmd, (size_t)cmdLen);
  if (channel != 0 && cmdLen > 0) tx[0] = (uint8_t)((tx[0] & 0xFC) | (channel & 0x03));
  sc_io_request sendReq;
  sendReq.dwProtocol = (uint32_t)c->protocol;
  sendReq.cbPcsclen = (uint32_t)sizeof(sendReq);
  sc_io_request recvReq;
  memset(&recvReq, 0, sizeof recvReq);
  recvReq.dwProtocol = (uint32_t)c->protocol;
  recvReq.cbPcsclen = (uint32_t)sizeof(recvReq);
  uint32_t recvLen = 65544;
  sc_long rc = g_sc.transmit(c->handle, &sendReq, tx, (uint32_t)cmdLen, &recvReq, out, &recvLen);
  if (rc != 0) {
    sc_throw_card_error(rc, "SCardTransmit");
    return 0;
  }
  *outLen = (int)recvLen;
  return 1;
}

int64_t jc_sc_card_openLogicalChannel(int64_t o) {
  sc_card_state *c = sc_card_of(o);
  if (!c->connected) {
    sc_throw("java/lang/IllegalStateException", "Card is disconnected");
    return 0;
  }
  uint8_t cmd[5] = {0x00, 0x70, 0x00, 0x00, 0x01};
  uint8_t *resp = (uint8_t *)GC_MALLOC(65544);
  int respLen = 0;
  if (!sc_card_raw_transmit(c, cmd, 5, 0, resp, &respLen)) return 0;
  if (respLen < 3) {
    sc_throw("javax/smartcardio/CardException", "Invalid MANAGE CHANNEL response");
    return 0;
  }
  int sw = (resp[respLen - 2] << 8) | resp[respLen - 1];
  if (sw != 0x9000) {
    sc_throw("javax/smartcardio/CardException", "MANAGE CHANNEL failed");
    return 0;
  }
  int32_t channel = resp[respLen - 3] & 0x03;
  if (channel == 0) {
    sc_throw("javax/smartcardio/CardException", "No logical channel available");
    return 0;
  }
  if (c->logical[channel] == 0) c->logical[channel] = sc_make_channel(o, channel);
  return c->logical[channel];
}

void jc_sc_card_beginExclusive(int64_t o) {
  sc_card_state *c = sc_card_of(o);
  if (!c->connected) { sc_throw("java/lang/IllegalStateException", "Card is disconnected"); return; }
  sc_long rc = g_sc.beginTransaction(c->handle);
  if (rc != 0) sc_throw_card_error(rc, "SCardBeginTransaction");
}

void jc_sc_card_endExclusive(int64_t o) {
  sc_card_state *c = sc_card_of(o);
  if (!c->connected) { sc_throw("java/lang/IllegalStateException", "Card is disconnected"); return; }
  sc_long rc = g_sc.endTransaction(c->handle, SC_LEAVE_CARD);
  if (rc != 0) sc_throw_card_error(rc, "SCardEndTransaction");
}

int64_t jc_sc_card_transmitControlCommand(int64_t o, int32_t controlCode, int64_t cmdArr) {
  sc_card_state *c = sc_card_of(o);
  if (!c->connected) { sc_throw("java/lang/IllegalStateException", "Card is disconnected"); return 0; }
  int32_t cmdLen = sc_alen(cmdArr);
  uint8_t *resp = (uint8_t *)GC_MALLOC(65544);
  uint32_t recvLen = 0;
  sc_long rc = g_sc.control(c->handle, (uint32_t)controlCode, sc_adata(cmdArr), (uint32_t)cmdLen,
                            resp, 65544, &recvLen);
  if (rc != 0) { sc_throw_card_error(rc, "SCardControl"); return 0; }
  return sc_new_bytes(resp, (int32_t)recvLen);
}

void jc_sc_card_disconnect(int64_t o, int32_t reset) {
  if (o == 0) return;
  sc_card_state *c = sc_card_of(o);
  if (!c->connected) return;
  if (g_sc.disconnect) g_sc.disconnect(c->handle, reset ? SC_RESET_CARD : SC_LEAVE_CARD);
  c->connected = 0;
  c->handle = 0;
  if (c->ctx) sc_release(c->ctx);
  c->ctx = 0;
}

int64_t jc_sc_channel_getCard(int64_t o) { return sc_channel_of(o)->card; }
int32_t jc_sc_channel_getChannelNumber(int64_t o) { return sc_channel_of(o)->number; }

int64_t jc_sc_channel_transmit(int64_t o, int64_t cmdObj) {
  sc_channel_state *ch = sc_channel_of(o);
  if (ch->closed) { sc_throw("java/lang/IllegalStateException", "Channel is closed"); return 0; }
  sc_apdu_cmd *cmd = sc_cmd_of(cmdObj);
  sc_card_state *c = sc_card_of(ch->card);
  uint8_t *resp = (uint8_t *)GC_MALLOC(65544);
  int respLen = 0;
  if (!sc_card_raw_transmit(c, cmd->apdu, cmd->len, ch->number, resp, &respLen)) return 0;
  int64_t r = sc_new_obj("javax/smartcardio/ResponseAPDU");
  sc_apdu_rsp *rsp = (sc_apdu_rsp *)GC_MALLOC(sizeof(sc_apdu_rsp));
  rsp->len = respLen;
  rsp->apdu = (uint8_t *)GC_MALLOC((size_t)(respLen > 0 ? respLen : 1));
  if (respLen > 0) memcpy(rsp->apdu, resp, (size_t)respLen);
  *(sc_apdu_rsp **)((char *)(intptr_t)r + 8) = rsp;
  return r;
}

int32_t jc_sc_channel_transmit_buffers(int64_t o, int64_t cmdBuf, int64_t rspBuf) {
  sc_channel_state *ch = sc_channel_of(o);
  if (ch->closed) { sc_throw("java/lang/IllegalStateException", "Channel is closed"); return 0; }
  if (cmdBuf == 0 || rspBuf == 0) jc_throw_null();
  int32_t cmdMax = 0;
  void *cmdPtr = jc_bb_write_ptr(cmdBuf, &cmdMax);
  uint8_t *cmd = (uint8_t *)GC_MALLOC((size_t)(cmdMax > 0 ? cmdMax : 1));
  if (cmdMax > 0 && cmdPtr) memcpy(cmd, cmdPtr, (size_t)cmdMax);
  if (cmdMax > 0) jc_bb_commit_write(cmdBuf, cmdMax);
  sc_card_state *c = sc_card_of(ch->card);
  uint8_t *resp = (uint8_t *)GC_MALLOC(65544);
  int respLen = 0;
  if (!sc_card_raw_transmit(c, cmd, cmdMax, ch->number, resp, &respLen)) return 0;
  int32_t rem = jc_bb_remaining(rspBuf);
  if (respLen > rem) return 0;
  if (respLen > 0) {
    int32_t outMax = 0;
    void *outPtr = jc_bb_write_ptr(rspBuf, &outMax);
    if (outPtr && outMax >= respLen) memcpy(outPtr, resp, (size_t)respLen);
    jc_bb_commit_write(rspBuf, respLen);
  }
  return respLen;
}

void jc_sc_channel_close(int64_t o) {
  sc_channel_state *ch = sc_channel_of(o);
  if (ch->closed) return;
  if (ch->number != 0) {
    sc_card_state *c = sc_card_of(ch->card);
    if (c->connected) {
      uint8_t cmd[5] = {0x00, 0x70, 0x80, (uint8_t)ch->number, 0x01};
      uint8_t *resp = (uint8_t *)GC_MALLOC(65544);
      int respLen = 0;
      sc_card_raw_transmit(c, cmd, 5, 0, resp, &respLen);
    }
  }
  ch->closed = 1;
}

/* ------------------------------------------------------ value objects */

void jc_sc_atr_init(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  sc_atr *atr = sc_atr_new((const uint8_t *)a->data, a->length);
  *(sc_atr **)((char *)(intptr_t)o + 8) = atr;
}

int64_t jc_sc_atr_getBytes(int64_t o) {
  sc_atr *a = sc_atr_of(o);
  return sc_new_bytes(a->bytes, a->len);
}

int64_t jc_sc_atr_getHistoricalBytes(int64_t o) {
  sc_atr *a = sc_atr_of(o);
  return sc_new_bytes(a->bytes + a->histOff, a->histLen);
}

int64_t jc_sc_atr_toString(int64_t o) {
  sc_atr *a = sc_atr_of(o);
  char buf[64];
  snprintf(buf, sizeof buf, "ATR: %d bytes", a->len);
  return sc_str(buf);
}

int32_t jc_sc_atr_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (!sc_class_is(other, "javax/smartcardio/ATR")) return 0;
  sc_atr *a = sc_atr_of(o), *b = sc_atr_of(other);
  return a->len == b->len && (a->len == 0 || memcmp(a->bytes, b->bytes, (size_t)a->len) == 0);
}

int32_t jc_sc_atr_hashCode(int64_t o) {
  sc_atr *a = sc_atr_of(o);
  return sc_java_hash(a->bytes, a->len);
}

void jc_sc_cmd_init_bytes(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  sc_apdu_cmd *cmd = (sc_apdu_cmd *)GC_MALLOC(sizeof(sc_apdu_cmd));
  memset(cmd, 0, sizeof *cmd);
  sc_cmd_parse(cmd, (const uint8_t *)a->data, a->length);
  *(sc_apdu_cmd **)((char *)(intptr_t)o + 8) = cmd;
}

void jc_sc_cmd_init_bytes_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off > a->length || len > a->length - off) { jc_throw_aioobe(); return; }
  sc_apdu_cmd *cmd = (sc_apdu_cmd *)GC_MALLOC(sizeof(sc_apdu_cmd));
  memset(cmd, 0, sizeof *cmd);
  sc_cmd_parse(cmd, (const uint8_t *)a->data + off, len);
  *(sc_apdu_cmd **)((char *)(intptr_t)o + 8) = cmd;
}

void jc_sc_cmd_init_buffer(int64_t o, int64_t bb) {
  if (bb == 0) jc_throw_null();
  int32_t max = 0;
  void *p = jc_bb_write_ptr(bb, &max);
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)(max > 0 ? max : 1));
  if (max > 0 && p) memcpy(tmp, p, (size_t)max);
  if (max > 0) jc_bb_commit_write(bb, max);
  sc_apdu_cmd *cmd = (sc_apdu_cmd *)GC_MALLOC(sizeof(sc_apdu_cmd));
  memset(cmd, 0, sizeof *cmd);
  sc_cmd_parse(cmd, tmp, max);
  *(sc_apdu_cmd **)((char *)(intptr_t)o + 8) = cmd;
}

static void sc_cmd_build_full(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2,
                              int64_t dataArr, int32_t off, int32_t dataLen, int32_t ne) {
  if (cla < 0 || cla > 255 || ins < 0 || ins > 255 || p1 < 0 || p1 > 255 || p2 < 0 || p2 > 255) {
    sc_throw("java/lang/IllegalArgumentException", "invalid header");
    return;
  }
  if (dataLen < 0 || dataLen > 65535) {
    sc_throw("java/lang/IllegalArgumentException", "dataLength is too large");
    return;
  }
  if (ne < 0) { sc_throw("java/lang/IllegalArgumentException", "ne must not be negative"); return; }
  if (ne > 65536) { sc_throw("java/lang/IllegalArgumentException", "ne is too large"); return; }
  uint8_t *data = NULL;
  jc_array *arr = NULL;
  if (dataArr != 0) arr = (jc_array *)(intptr_t)dataArr;
  if (dataLen > 0) {
    if (arr == NULL) {
      // JDK allows a null array with dataLen 0 only; throw NPE otherwise.
      jc_throw_null();
      return;
    }
    if (off < 0 || off > arr->length || dataLen > arr->length - off) { jc_throw_aioobe(); return; }
    data = (uint8_t *)arr->data + off;
  }
  int32_t total;
  if (dataLen == 0) {
    if (ne == 0) total = 4;
    else if (ne <= 256) total = 5;
    else total = 7;
  } else {
    if (ne == 0) total = dataLen <= 255 ? 5 + dataLen : 7 + dataLen;
    else total = (dataLen <= 255 && ne <= 256) ? 6 + dataLen : 9 + dataLen;
  }
  uint8_t *b = (uint8_t *)GC_MALLOC((size_t)total);
  memset(b, 0, (size_t)total);
  b[0] = (uint8_t)cla; b[1] = (uint8_t)ins; b[2] = (uint8_t)p1; b[3] = (uint8_t)p2;
  int dataOff = -1;
  if (dataLen == 0) {
    if (ne > 0) {
      if (ne <= 256) {
        b[4] = (uint8_t)(ne == 256 ? 0 : ne);
      } else {
        b[4] = 0;
        if (ne == 65536) { b[5] = 0; b[6] = 0; }
        else { b[5] = (uint8_t)(ne >> 8); b[6] = (uint8_t)ne; }
      }
    }
  } else {
    if (ne == 0) {
      if (dataLen <= 255) {
        b[4] = (uint8_t)dataLen;
        dataOff = 5;
      } else {
        b[4] = 0; b[5] = (uint8_t)(dataLen >> 8); b[6] = (uint8_t)dataLen;
        dataOff = 7;
      }
    } else {
      if (dataLen <= 255 && ne <= 256) {
        b[4] = (uint8_t)dataLen;
        dataOff = 5;
        b[5 + dataLen] = (uint8_t)(ne == 256 ? 0 : ne);
      } else {
        b[4] = 0; b[5] = (uint8_t)(dataLen >> 8); b[6] = (uint8_t)dataLen;
        dataOff = 7;
        if (ne == 65536) { b[7 + dataLen] = 0; b[8 + dataLen] = 0; }
        else { b[7 + dataLen] = (uint8_t)(ne >> 8); b[8 + dataLen] = (uint8_t)ne; }
      }
    }
    if (data && dataLen > 0) memcpy(b + dataOff, data, (size_t)dataLen);
  }
  sc_apdu_cmd *cmd = (sc_apdu_cmd *)GC_MALLOC(sizeof(sc_apdu_cmd));
  memset(cmd, 0, sizeof *cmd);
  sc_cmd_set(cmd, b, total);
  cmd->nc = dataLen;
  cmd->ne = ne;
  cmd->dataOff = dataOff;
  *(sc_apdu_cmd **)((char *)(intptr_t)o + 8) = cmd;
}

void jc_sc_cmd_init_int0(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2) {
  sc_cmd_build_full(o, cla, ins, p1, p2, 0, 0, 0, 0);
}
void jc_sc_cmd_init_int_ne(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2, int32_t ne) {
  sc_cmd_build_full(o, cla, ins, p1, p2, 0, 0, 0, ne);
}
void jc_sc_cmd_init_int_data(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2, int64_t data) {
  sc_cmd_build_full(o, cla, ins, p1, p2, data, 0, sc_alen(data), 0);
}
void jc_sc_cmd_init_int_data_range(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2,
                                   int64_t data, int32_t off, int32_t len) {
  sc_cmd_build_full(o, cla, ins, p1, p2, data, off, len, 0);
}
void jc_sc_cmd_init_int_data_ne(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2,
                                int64_t data, int32_t ne) {
  sc_cmd_build_full(o, cla, ins, p1, p2, data, 0, sc_alen(data), ne);
}
void jc_sc_cmd_init_full(int64_t o, int32_t cla, int32_t ins, int32_t p1, int32_t p2,
                         int64_t data, int32_t off, int32_t len, int32_t ne) {
  sc_cmd_build_full(o, cla, ins, p1, p2, data, off, len, ne);
}

int32_t jc_sc_cmd_getCLA(int64_t o) { return sc_cmd_field(o, 0); }
int32_t jc_sc_cmd_getINS(int64_t o) { return sc_cmd_field(o, 1); }
int32_t jc_sc_cmd_getP1(int64_t o) { return sc_cmd_field(o, 2); }
int32_t jc_sc_cmd_getP2(int64_t o) { return sc_cmd_field(o, 3); }
int32_t jc_sc_cmd_getNc(int64_t o) { return sc_cmd_field(o, 4); }
int32_t jc_sc_cmd_getNe(int64_t o) { return sc_cmd_field(o, 5); }

int64_t jc_sc_cmd_getData(int64_t o) {
  sc_apdu_cmd *a = sc_cmd_of(o);
  if (a->nc <= 0 || a->dataOff < 0 || a->dataOff > a->len) return sc_new_bytes(NULL, 0);
  int32_t n = a->nc;
  if (a->dataOff + n > a->len) n = a->len - a->dataOff;
  return sc_new_bytes(a->apdu + a->dataOff, n);
}

int64_t jc_sc_cmd_getBytes(int64_t o) {
  sc_apdu_cmd *a = sc_cmd_of(o);
  return sc_new_bytes(a->apdu, a->len);
}

int64_t jc_sc_cmd_toString(int64_t o) {
  sc_apdu_cmd *a = sc_cmd_of(o);
  char buf[128];
  snprintf(buf, sizeof buf, "CommmandAPDU: %d bytes, nc=%d, ne=%d", a->len, a->nc, a->ne);
  return sc_str(buf);
}

int32_t jc_sc_cmd_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (!sc_class_is(other, "javax/smartcardio/CommandAPDU")) return 0;
  sc_apdu_cmd *a = sc_cmd_of(o), *b = sc_cmd_of(other);
  return a->len == b->len && (a->len == 0 || memcmp(a->apdu, b->apdu, (size_t)a->len) == 0);
}
int32_t jc_sc_cmd_hashCode(int64_t o) {
  sc_apdu_cmd *a = sc_cmd_of(o);
  return sc_java_hash(a->apdu, a->len);
}

void jc_sc_rsp_init(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (a->length < 2) {
    sc_throw("java/lang/IllegalArgumentException", "apdu must be at least 2 bytes long");
    return;
  }
  sc_apdu_rsp *rsp = (sc_apdu_rsp *)GC_MALLOC(sizeof(sc_apdu_rsp));
  rsp->len = a->length;
  rsp->apdu = (uint8_t *)GC_MALLOC((size_t)rsp->len);
  memcpy(rsp->apdu, a->data, (size_t)rsp->len);
  *(sc_apdu_rsp **)((char *)(intptr_t)o + 8) = rsp;
}

int32_t jc_sc_rsp_getNr(int64_t o) { sc_apdu_rsp *r = sc_rsp_of(o); return r->len - 2; }
int64_t jc_sc_rsp_getData(int64_t o) {
  sc_apdu_rsp *r = sc_rsp_of(o);
  int32_t n = r->len - 2;
  return sc_new_bytes(r->apdu, n > 0 ? n : 0);
}
int32_t jc_sc_rsp_getSW1(int64_t o) { sc_apdu_rsp *r = sc_rsp_of(o); return r->apdu[r->len - 2] & 0xff; }
int32_t jc_sc_rsp_getSW2(int64_t o) { sc_apdu_rsp *r = sc_rsp_of(o); return r->apdu[r->len - 1] & 0xff; }
int32_t jc_sc_rsp_getSW(int64_t o) { return (jc_sc_rsp_getSW1(o) << 8) | jc_sc_rsp_getSW2(o); }
int64_t jc_sc_rsp_getBytes(int64_t o) { sc_apdu_rsp *r = sc_rsp_of(o); return sc_new_bytes(r->apdu, r->len); }
int64_t jc_sc_rsp_toString(int64_t o) {
  sc_apdu_rsp *r = sc_rsp_of(o);
  char buf[128];
  snprintf(buf, sizeof buf, "ResponseAPDU: %d bytes, SW=%x", r->len, jc_sc_rsp_getSW(o));
  return sc_str(buf);
}
int32_t jc_sc_rsp_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (!sc_class_is(other, "javax/smartcardio/ResponseAPDU")) return 0;
  sc_apdu_rsp *a = sc_rsp_of(o), *b = sc_rsp_of(other);
  return a->len == b->len && memcmp(a->apdu, b->apdu, (size_t)a->len) == 0;
}
int32_t jc_sc_rsp_hashCode(int64_t o) {
  sc_apdu_rsp *r = sc_rsp_of(o);
  return sc_java_hash(r->apdu, r->len);
}

/* ---------------------------------------------------- exceptions */

void jc_sc_exc_init_msg(int64_t o, int64_t msg) { jc_throwable_init(o, msg); }
void jc_sc_exc_init_cause(int64_t o, int64_t cause) { jc_throwable_init_cause_only(o, cause); }
void jc_sc_exc_init_msg_cause(int64_t o, int64_t msg, int64_t cause) { jc_throwable_init_cause(o, msg, cause); }

/* ------------------------------------------------- CardPermission */

typedef struct sc_perm_state {
  int64_t name;
  int64_t actions;
  int32_t all;
  int32_t file;
  int32_t mask;
  int32_t pad;
} sc_perm_state;

static sc_perm_state *sc_perm_of(int64_t o) {
  if (o == 0) jc_throw_null();
  sc_perm_state *p = *(sc_perm_state **)((char *)(intptr_t)o + 8);
  if (!p) jc_throw_null();
  return p;
}

static int sc_perm_parse_actions(const char *s, int *maskOut) {
  if (!s) { jc_throw_null(); return 0; }
  int mask = 0;
  if (strcmp(s, "*") == 0) {
    mask = 63;
  } else {
    const char *p = s;
    while (*p) {
      while (*p == ',' || *p == ' ' || *p == '\t') p++;
      if (!*p) break;
      const char *st = p;
      while (*p && *p != ',' && *p != ' ' && *p != '\t') p++;
      size_t n = (size_t)(p - st);
      int bit = 0;
      if (n == 7 && strncasecmp(st, "connect", n) == 0) bit = 1;
      else if (n == 9 && strncasecmp(st, "exclusive", n) == 0) bit = 2;
      else if (n == 15 && strncasecmp(st, "getBasicChannel", n) == 0) bit = 4;
      else if (n == 18 && strncasecmp(st, "openLogicalChannel", n) == 0) bit = 8;
      else if (n == 5 && strncasecmp(st, "reset", n) == 0) bit = 16;
      else if (n == 15 && strncasecmp(st, "transmitControl", n) == 0) bit = 32;
      else {
        sc_throw("java/lang/IllegalArgumentException", "Invalid action");
        return 0;
      }
      mask |= bit;
    }
  }
  *maskOut = mask;
  return 1;
}

static int64_t sc_perm_actions_str(int mask) {
  if (mask == 63) return sc_str("*");
  static const char *names[6] = {"connect", "exclusive", "getBasicChannel", "openLogicalChannel", "reset", "transmitControl"};
  char buf[128];
  size_t at = 0;
  for (int i = 0; i < 6; i++) {
    if (mask & (1 << i)) {
      if (at) buf[at++] = ',';
      size_t n = strlen(names[i]);
      if (at + n >= sizeof buf) break;
      memcpy(buf + at, names[i], n);
      at += n;
    }
  }
  buf[at] = 0;
  return sc_str(buf);
}

void jc_sc_perm_init(int64_t o, int64_t name, int64_t actionsStr) {
  if (name == 0) jc_throw_null();
  if (actionsStr == 0) jc_throw_null();
  char *actions = sc_utf8(actionsStr);
  int mask = 0;
  if (!sc_perm_parse_actions(actions, &mask)) return;
  sc_perm_state *p = (sc_perm_state *)GC_MALLOC(sizeof(sc_perm_state));
  memset(p, 0, sizeof *p);
  p->name = name;
  p->actions = sc_perm_actions_str(mask);
  p->mask = mask;
  *(sc_perm_state **)((char *)(intptr_t)o + 8) = p;
}

int64_t jc_sc_perm_getActions(int64_t o) { return sc_perm_of(o)->actions; }

int32_t jc_sc_perm_implies(int64_t o, int64_t other) {
  if (other == 0) return 0;
  if (!sc_class_is(other, "javax/smartcardio/CardPermission")) return 0;
  sc_perm_state *a = sc_perm_of(o), *b = sc_perm_of(other);
  if ((a->mask & b->mask) != b->mask) return 0;
  int64_t an = a->name, bn = b->name;
  int64_t star = sc_str("*");
  if (jc_str_equals(an, star)) return 1;
  return jc_str_equals(an, bn);
}

int32_t jc_sc_perm_equals(int64_t o, int64_t other) {
  if (o == other) return 1;
  if (!sc_class_is(other, "javax/smartcardio/CardPermission")) return 0;
  sc_perm_state *a = sc_perm_of(o), *b = sc_perm_of(other);
  return a->mask == b->mask && jc_str_equals(a->name, b->name);
}

int32_t jc_sc_perm_hashCode(int64_t o) {
  sc_perm_state *p = sc_perm_of(o);
  return jc_str_hashCode(p->name) * 31 + p->mask;
}

int64_t jc_sc_perm_toString(int64_t o) {
  sc_perm_state *p = sc_perm_of(o);
  char *name = sc_utf8(p->name);
  char *actions = p->actions ? sc_utf8(p->actions) : NULL;
  int64_t sb = jc_sb_new();
  jc_sb_append_str(sb, sc_str("(\"javax.smartcardio.CardPermission\" \""));
  jc_sb_append_str(sb, sc_str(name ? name : ""));
  jc_sb_append_str(sb, sc_str("\""));
  if (actions && actions[0]) {
    jc_sb_append_str(sb, sc_str(" \""));
    jc_sb_append_str(sb, sc_str(actions));
    jc_sb_append_str(sb, sc_str("\""));
  }
  jc_sb_append_str(sb, sc_str(")"));
  return jc_sb_to_string(sb);
}

void jc_sc_noop(int64_t o) { (void)o; }
