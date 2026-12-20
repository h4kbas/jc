/* JSSE/TLS implementation over vendored BearSSL: SSLContext, sockets, engines,
   trust/key manager factories, sessions and HTTPS TLS transport helpers. */
#include "jc_crypto_internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

/* --------------------------------------------------------------- helpers */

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
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xF0 | (c >> 18)); out[n++] = (char)(0x80 | ((c >> 12) & 0x3F)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}

static int64_t str_cstr(const char *b) {
  return jc_string_from_utf8(b != NULL ? b : "", b != NULL ? (int32_t)strlen(b) : 0);
}

static char *dup_c(const char *s) {
  size_t n = s != NULL ? strlen(s) : 0;
  char *r = (char *)GC_MALLOC(n + 1);
  if (n) memcpy(r, s, n);
  r[n] = 0;
  return r;
}

static jc_array *A(int64_t v) { return (jc_array *)(intptr_t)v; }

static void throw_ssl(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("javax/net/ssl/SSLException");
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static int64_t new_chars(const char *s) {
  size_t n = s != NULL ? strlen(s) : 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), (int32_t)n, 2);
  uint16_t *d = (uint16_t *)a->data;
  for (size_t i = 0; i < n; i++) d[i] = (uint8_t)s[i];
  return (int64_t)(intptr_t)a;
}

static int64_t new_string_array(const char *const *names, int count) {
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  jc_array *a = (jc_array *)jc_newarray(ak, count, 8);
  for (int i = 0; i < count; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = str_cstr(names[i]);
  return (int64_t)(intptr_t)a;
}

static int string_array_len(int64_t arr) {
  if (!arr) return 0;
  return A(arr)->length;
}

static char *string_array_at(int64_t arr, int i) {
  if (!arr || i < 0 || i >= A(arr)->length) return NULL;
  int64_t s = *(int64_t *)(A(arr)->data + (size_t)i * 8);
  return s ? dup_c(to_utf8(s)) : NULL;
}

/* ------------------------------------------------------------ cipher table */

typedef struct { const char *name; uint16_t id; } CipherName;
static const CipherName CIPHERS[] = {
  {"TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256", 0xC02F},
  {"TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384", 0xC030},
  {"TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256", 0xC02B},
  {"TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384", 0xC02C},
  {"TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256", 0xCCA8},
  {"TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256", 0xCCA9},
  {"TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA", 0xC013},
  {"TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA", 0xC014},
  {"TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA", 0xC009},
  {"TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA", 0xC00A},
  {"TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256", 0xC027},
  {"TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA384", 0xC028},
  {"TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256", 0xC023},
  {"TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA384", 0xC024},
  {"TLS_RSA_WITH_AES_128_GCM_SHA256", 0x009C},
  {"TLS_RSA_WITH_AES_256_GCM_SHA384", 0x009D},
  {"TLS_RSA_WITH_AES_128_CBC_SHA", 0x002F},
  {"TLS_RSA_WITH_AES_256_CBC_SHA", 0x0035},
  {"TLS_RSA_WITH_AES_128_CBC_SHA256", 0x003C},
  {"TLS_RSA_WITH_AES_256_CBC_SHA256", 0x003D},
};
#define CIPHER_COUNT ((int)(sizeof CIPHERS / sizeof CIPHERS[0]))

static const char *cipher_name(uint16_t id) {
  for (int i = 0; i < CIPHER_COUNT; i++) if (CIPHERS[i].id == id) return CIPHERS[i].name;
  return NULL;
}

static int cipher_id(const char *name, uint16_t *id) {
  if (!name) return 0;
  for (int i = 0; i < CIPHER_COUNT; i++) {
    if (strcmp(CIPHERS[i].name, name) == 0) { *id = CIPHERS[i].id; return 1; }
  }
  return 0;
}

static const char *const SUPPORTED_PROTOCOLS[] = {"TLSv1.2", "TLSv1.1", "TLSv1"};
#define SUPPORTED_PROTOCOL_COUNT 3

/* --------------------------------------------------------- SSLParameters */

typedef struct JcSslParams {
  int32_t needClientAuth;
  int32_t wantClientAuth;
  int32_t useCipherSuitesOrder;
  int32_t nprotocols;
  char **protocols;
  int32_t nciphers;
  char **ciphers;
  char *endpoint;
  int64_t serverNames;
} JcSslParams;

static void params_free_arrays(JcSslParams *p) {
  p->nprotocols = 0; p->protocols = NULL;
  p->nciphers = 0; p->ciphers = NULL;
}

static char **copy_strings(char **src, int n) {
  if (n <= 0) return NULL;
  char **out = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  for (int i = 0; i < n; i++) out[i] = dup_c(src[i]);
  return out;
}

static JcSslParams *params_new(void) {
  JcSslParams *p = (JcSslParams *)GC_MALLOC(sizeof(JcSslParams));
  memset(p, 0, sizeof *p);
  return p;
}

static JcSslParams *params_clone(const JcSslParams *src) {
  JcSslParams *p = params_new();
  if (!src) return p;
  p->needClientAuth = src->needClientAuth;
  p->wantClientAuth = src->wantClientAuth;
  p->useCipherSuitesOrder = src->useCipherSuitesOrder;
  p->nprotocols = src->nprotocols;
  p->protocols = copy_strings(src->protocols, src->nprotocols);
  p->nciphers = src->nciphers;
  p->ciphers = copy_strings(src->ciphers, src->nciphers);
  p->endpoint = src->endpoint ? dup_c(src->endpoint) : NULL;
  p->serverNames = src->serverNames;
  return p;
}

static JcSslParams *params_defaults(void) {
  JcSslParams *p = params_new();
  p->nprotocols = SUPPORTED_PROTOCOL_COUNT;
  char **pr = (char **)GC_MALLOC(sizeof(char *) * (size_t)p->nprotocols);
  for (int i = 0; i < p->nprotocols; i++) pr[i] = dup_c(SUPPORTED_PROTOCOLS[i]);
  p->protocols = pr;
  p->nciphers = CIPHER_COUNT;
  char **cs = (char **)GC_MALLOC(sizeof(char *) * (size_t)p->nciphers);
  for (int i = 0; i < p->nciphers; i++) cs[i] = dup_c(CIPHERS[i].name);
  p->ciphers = cs;
  return p;
}

static void params_set_protocols(JcSslParams *p, int64_t arr) {
  p->nprotocols = 0; p->protocols = NULL;
  if (!arr) return;
  int n = A(arr)->length;
  if (n <= 0) return;
  char **out = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  for (int i = 0; i < n; i++) {
    int64_t s = *(int64_t *)(A(arr)->data + (size_t)i * 8);
    if (!s) jc_throw_null();
    out[i] = dup_c(to_utf8(s));
  }
  p->protocols = out; p->nprotocols = n;
}

static void params_set_ciphers(JcSslParams *p, int64_t arr) {
  p->nciphers = 0; p->ciphers = NULL;
  if (!arr) return;
  int n = A(arr)->length;
  if (n <= 0) return;
  char **out = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  for (int i = 0; i < n; i++) {
    int64_t s = *(int64_t *)(A(arr)->data + (size_t)i * 8);
    if (!s) jc_throw_null();
    char *name = to_utf8(s);
    uint16_t id;
    if (!cipher_id(name, &id)) {
      char msg[256];
      snprintf(msg, sizeof msg, "Unsupported cipher suite: %s", name ? name : "");
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), msg);
      return;
    }
    out[i] = dup_c(name);
  }
  p->ciphers = out; p->nciphers = n;
}

static int64_t params_to_java(const JcSslParams *p) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLParameters"));
  *(JcSslParams **)((char *)o + 8) = params_clone(p);
  return (int64_t)(intptr_t)o;
}

static JcSslParams *params_of(int64_t o) {
  if (!o) jc_throw_null();
  JcSslParams *p = *(JcSslParams **)((char *)(intptr_t)o + 8);
  if (!p) { p = params_new(); *(JcSslParams **)((char *)(intptr_t)o + 8) = p; }
  return p;
}

int64_t jc_sslparams_getProtocols(int64_t o) {
  JcSslParams *p = params_of(o);
  if (!p->nprotocols) return 0;
  return new_string_array((const char *const *)p->protocols, p->nprotocols);
}
void jc_sslparams_init_ciphers(int64_t o, int64_t arr) { params_set_ciphers(params_of(o), arr); }
void jc_sslparams_init_ciphers_protocols(int64_t o, int64_t ciphers, int64_t protocols) {
  params_set_ciphers(params_of(o), ciphers);
  params_set_protocols(params_of(o), protocols);
}
void jc_sslparams_setProtocols(int64_t o, int64_t arr) { params_set_protocols(params_of(o), arr); }
int64_t jc_sslparams_getCipherSuites(int64_t o) {
  JcSslParams *p = params_of(o);
  if (!p->nciphers) return 0;
  return new_string_array((const char *const *)p->ciphers, p->nciphers);
}
void jc_sslparams_setCipherSuites(int64_t o, int64_t arr) { params_set_ciphers(params_of(o), arr); }
void jc_sslparams_setNeedClientAuth(int64_t o, int32_t v) {
  JcSslParams *p = params_of(o);
  p->needClientAuth = v != 0;
  if (v) p->wantClientAuth = 0;
}
int32_t jc_sslparams_getNeedClientAuth(int64_t o) { return params_of(o)->needClientAuth; }
void jc_sslparams_setWantClientAuth(int64_t o, int32_t v) {
  JcSslParams *p = params_of(o);
  p->wantClientAuth = v != 0;
  if (v) p->needClientAuth = 0;
}
int32_t jc_sslparams_getWantClientAuth(int64_t o) { return params_of(o)->wantClientAuth; }
void jc_sslparams_setUseCipherSuitesOrder(int64_t o, int32_t v) { params_of(o)->useCipherSuitesOrder = v != 0; }
int32_t jc_sslparams_getUseCipherSuitesOrder(int64_t o) { return params_of(o)->useCipherSuitesOrder; }
int64_t jc_sslparams_getEndpointIdentificationAlgorithm(int64_t o) {
  JcSslParams *p = params_of(o);
  return p->endpoint ? str_cstr(p->endpoint) : 0;
}
void jc_sslparams_setEndpointIdentificationAlgorithm(int64_t o, int64_t s) {
  JcSslParams *p = params_of(o);
  if (!s) { p->endpoint = NULL; return; }
  char *v = to_utf8(s);
  if (!v || !*v) { p->endpoint = NULL; return; }
  p->endpoint = dup_c(v);
}
void jc_sslparams_setServerNames(int64_t o, int64_t list) { params_of(o)->serverNames = list; }
int64_t jc_sslparams_getServerNames(int64_t o) { return params_of(o)->serverNames; }
void jc_sslparams_setAlgorithmConstraints(int64_t o, int64_t c) { (void)o; (void)c; }
int64_t jc_sslparams_getAlgorithmConstraints(int64_t o) { (void)o; return 0; }
void jc_sslparams_setSNIMatchers(int64_t o, int64_t c) { (void)o; (void)c; }
int64_t jc_sslparams_getSNIMatchers(int64_t o) { (void)o; return 0; }

/* -------------------------------------------------------- global defaults */

static int64_t g_default_ctx;
static int64_t g_default_socket_factory;
static int64_t g_default_server_factory;
static int64_t g_default_hostname_verifier;
static int64_t g_system_certs;

typedef struct JcSslContext {
  char protocol[32];
  int64_t keyManagers;
  int64_t trustManagers;
  int64_t secureRandom;
  int32_t initialized;
} JcSslContext;

typedef struct JcSslFactory {
  JcSslContext *ctx;
  int64_t ctxObj;
  int32_t server;
} JcSslFactory;

static JcSslContext *ctx_of(int64_t o) {
  if (!o) jc_throw_null();
  JcSslContext *c = *(JcSslContext **)((char *)(intptr_t)o + 8);
  if (!c) jc_throw_null();
  return c;
}

static JcSslFactory *factory_of(int64_t o) {
  if (!o) jc_throw_null();
  JcSslFactory *f = *(JcSslFactory **)((char *)(intptr_t)o + 8);
  if (!f) jc_throw_null();
  return f;
}

static void ctx_require_init(JcSslContext *c) {
  if (!c || !c->initialized)
    throw_ssl("java/lang/IllegalStateException", "SSLContext is not initialized");
}

static int64_t new_ctx_obj(const char *protocol) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLContext"));
  JcSslContext *c = (JcSslContext *)GC_MALLOC(sizeof(JcSslContext));
  memset(c, 0, sizeof *c);
  snprintf(c->protocol, sizeof c->protocol, "%s", protocol ? protocol : "TLS");
  *(JcSslContext **)((char *)o + 8) = c;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sslcontext_getInstance(int64_t protocolStr) {
  char *p = protocolStr ? to_utf8(protocolStr) : NULL;
  if (!p) jc_throw_null();
  if (strcasecmp(p, "TLS") != 0 && strcasecmp(p, "TLSv1") != 0 &&
      strcasecmp(p, "TLSv1.1") != 0 && strcasecmp(p, "TLSv1.2") != 0 &&
      strcasecmp(p, "TLSv1.3") != 0 && strcasecmp(p, "SSL") != 0 &&
      strcasecmp(p, "SSLv3") != 0) {
    throw_ssl("java/security/NoSuchAlgorithmException", "Unsupported SSLContext protocol");
    return 0;
  }
  return new_ctx_obj(p);
}
int64_t jc_sslcontext_getInstance_provider(int64_t protocol, int64_t provider) {
  jc_security_validate_provider(provider, "SSLContext", jc_utf8(protocol), NULL);
  return jc_sslcontext_getInstance(protocol);
}

int64_t jc_sslcontext_getDefault(void) {
  if (!g_default_ctx) {
    g_default_ctx = new_ctx_obj("TLS");
    ctx_of(g_default_ctx)->initialized = 1;
  }
  return g_default_ctx;
}

void jc_sslcontext_init(int64_t o, int64_t km, int64_t tm, int64_t random) {
  JcSslContext *c = ctx_of(o);
  c->keyManagers = km;
  c->trustManagers = tm;
  c->secureRandom = random;
  c->initialized = 1;
}

static int64_t new_factory(int64_t ctxObj, int server) {
  ctx_require_init(ctx_of(ctxObj));
  const char *cls = server ? "javax/net/ssl/SSLServerSocketFactory" : "javax/net/ssl/SSLSocketFactory";
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(cls));
  JcSslFactory *f = (JcSslFactory *)GC_MALLOC(sizeof(JcSslFactory));
  memset(f, 0, sizeof *f);
  f->ctx = ctx_of(ctxObj);
  f->ctxObj = ctxObj;
  f->server = server;
  *(JcSslFactory **)((char *)o + 8) = f;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sslcontext_getSocketFactory(int64_t o) { return new_factory(o, 0); }
int64_t jc_sslcontext_getServerSocketFactory(int64_t o) { return new_factory(o, 1); }
int64_t jc_sslcontext_getProtocol(int64_t o) { return str_cstr(ctx_of(o)->protocol); }
int64_t jc_sslcontext_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJSSE"); }

int64_t jc_sslcontext_getSupportedSSLParameters(int64_t o) {
  ctx_require_init(ctx_of(o));
  return params_to_java(params_defaults());
}
int64_t jc_sslcontext_getDefaultSSLParameters(int64_t o) {
  return jc_sslcontext_getSupportedSSLParameters(o);
}

/* ------------------------------------------------ trust/key manager factories */

typedef struct JcKeyManager {
  int64_t store;
  int64_t password;
  int64_t alias;
} JcKeyManager;

typedef struct JcKeyManagerFactory {
  char algorithm[32];
  int64_t store;
  int64_t password;
} JcKeyManagerFactory;

static int b64v(int c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

static uint8_t *b64_decode_pem(const char *start, const char *end, size_t *outlen) {
  size_t cap = (size_t)(end - start) * 3 / 4 + 4;
  uint8_t *out = (uint8_t *)GC_MALLOC(cap ? cap : 1);
  size_t n = 0; int val = 0, bits = 0;
  for (const char *p = start; p < end; p++) {
    int c = (unsigned char)*p;
    if (c == '-' || c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
    int v = b64v(c);
    if (v < 0) break;
    val = (val << 6) | v; bits += 6;
    if (bits >= 8) { bits -= 8; out[n++] = (uint8_t)(val >> bits); }
  }
  *outlen = n;
  return out;
}

static int64_t new_cert_list(void) {
  jc_object *l = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t id = (int64_t)(intptr_t)l;
  jc_list_init(id);
  return id;
}

static int64_t parse_cert_caught(const uint8_t *der, size_t len) {
  return jc_x509_from_der(der, len);
}

static int64_t load_pem_file_certs(const char *path) {
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) return 0;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
  char *data = (char *)GC_MALLOC((size_t)sz + 1);
  size_t got = fread(data, 1, (size_t)sz, f);
  fclose(f);
  data[got] = 0;
  int64_t list = 0;
  const char *begin = "-----BEGIN CERTIFICATE-----";
  const char *endm = "-----END CERTIFICATE-----";
  const char *p = data;
  while ((p = strstr(p, begin)) != NULL) {
    p += strlen(begin);
    const char *e = strstr(p, endm);
    if (!e) break;
    size_t derlen = 0;
    uint8_t *der = b64_decode_pem(p, e, &derlen);
    if (derlen > 0) {
      int64_t cert = jc_try_call2((void *)parse_cert_caught, (int64_t)(intptr_t)der, (int64_t)derlen);
      if (cert) {
        if (!list) list = new_cert_list();
        jc_list_add(list, cert);
      }
    }
    p = e + strlen(endm);
  }
  return list;
}

static int64_t load_store_file_certs(const char *path) {
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) return 0;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 4 || sz > 32 * 1024 * 1024) { fclose(f); return 0; }
  uint8_t *data = (uint8_t *)GC_MALLOC((size_t)sz);
  size_t got = fread(data, 1, (size_t)sz, f);
  fclose(f);
  if (got != (size_t)sz) return 0;
  const char *types[2] = {"JKS", "PKCS12"};
  for (int ti = 0; ti < 2; ti++) {
    int64_t in = jc_input_stream_bytes(data, (int32_t)got);
    int64_t ks = jc_keystore_getInstance(str_cstr(types[ti]));
    int64_t pw = new_chars("changeit");
    int64_t out = 0;
    int32_t failed = jc_try_invoke3((void *)jc_keystore_load, ks, in, pw, &out);
    if (!failed && jc_keystore_size(ks) > 0) {
      int64_t certs = jc_keystore_all_certs(ks);
      if (certs && jc_list_size(certs) > 0) return certs;
    }
  }
  return 0;
}

static int64_t system_certs_list(void) {
  if (g_system_certs) return g_system_certs;
  const char *env = getenv("SSL_CERT_FILE");
  if (env && *env) {
    int64_t l = load_pem_file_certs(env);
    if (l) { g_system_certs = l; return l; }
  }
  const char *pemPaths[] = {
    "/etc/ssl/certs/ca-certificates.crt",
    "/etc/pki/tls/certs/ca-bundle.crt",
    "/etc/ssl/cert.pem",
    "/etc/pki/tls/cacert.pem",
  };
  for (size_t i = 0; i < sizeof pemPaths / sizeof pemPaths[0]; i++) {
    int64_t l = load_pem_file_certs(pemPaths[i]);
    if (l) { g_system_certs = l; return l; }
  }
  const char *jh = getenv("JAVA_HOME");
  if (jh && *jh) {
    char path[1024];
    snprintf(path, sizeof path, "%s/lib/security/jssecacerts", jh);
    int64_t l = load_store_file_certs(path);
    if (!l) { snprintf(path, sizeof path, "%s/lib/security/cacerts", jh); l = load_store_file_certs(path); }
    if (l) { g_system_certs = l; return l; }
  }
  return 0;
}

typedef struct {
  int32_t inited;
  char alg[32];
  int64_t ks;
} JcTmf;

typedef struct {
  int64_t ks;
} JcTm;

static JcTmf *tmf_of(int64_t o) {
  if (!o) jc_throw_null();
  JcTmf *s = *(JcTmf **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}

static JcTm *tm_of(int64_t o) {
  if (!o) jc_throw_null();
  JcTm *s = *(JcTm **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}

static char *provider_name_of(int64_t provider, int32_t *isProvider) {
  if (isProvider != NULL) *isProvider = 0;
  if (!provider) return NULL;
  jc_class *k = jc_class_of(provider);
  if (k != NULL && strcmp(k->name, "java/security/Provider") == 0) {
    if (isProvider != NULL) *isProvider = 1;
    return jc_utf8(jc_provider_getName(provider));
  }
  return jc_utf8(provider);
}

static int algorithm_supported(const char *alg) {
  return alg != NULL && (strcasecmp(alg, "PKIX") == 0 ||
                         strcasecmp(alg, "SunX509") == 0 ||
                         strcasecmp(alg, "X509") == 0);
}

static void check_algorithm(const char *alg) {
  if (!algorithm_supported(alg))
    jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported TrustManagerFactory algorithm");
}

static void throw_algorithm_not_found(const char *alg, const char *provider) {
  char msg[256];
  snprintf(msg, sizeof msg, "no such algorithm: %s for provider %s",
           alg != NULL ? alg : "", provider != NULL ? provider : "");
  jc_throw_sec("java/security/NoSuchAlgorithmException", msg);
}

int64_t jc_tmf_getDefaultAlgorithm(void) {
  int64_t v = jc_security_getProperty(jc_cstr("ssl.TrustManagerFactory.algorithm"));
  if (v != 0) return v;
  return jc_cstr("PKIX");
}

static int64_t new_tmf(const char *alg) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/TrustManagerFactory"));
  JcTmf *s = (JcTmf *)GC_MALLOC(sizeof(JcTmf));
  memset(s, 0, sizeof *s);
  snprintf(s->alg, sizeof s->alg, "%s", alg);
  *(JcTmf **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_tmf_getInstance(int64_t algStr) {
  if (algStr == 0) jc_throw_null_msg("null algorithm name");
  char *alg = jc_utf8(algStr);
  if (alg == NULL) jc_throw_null_msg("null algorithm name");
  check_algorithm(alg);
  return new_tmf(alg);
}

int64_t jc_tmf_getInstance_provider(int64_t algStr, int64_t provider) {
  if (algStr == 0) jc_throw_null_msg("null algorithm name");
  int32_t isProvider = 0;
  char *prov = provider_name_of(provider, &isProvider);
  if (prov == NULL || prov[0] == '\0')
    jc_throw_sec("java/lang/IllegalArgumentException", "missing provider");
  char *alg = jc_utf8(algStr);
  if (alg == NULL) jc_throw_null_msg("null algorithm name");
  if (strcasecmp(prov, "SunJSSE") != 0) {
    if (!isProvider && strcasecmp(prov, "SUN") != 0) {
      char msg[256];
      snprintf(msg, sizeof msg, "no such provider: %s", prov);
      jc_throw_sec("java/security/NoSuchProviderException", msg);
    }
    throw_algorithm_not_found(alg, prov);
  }
  if (!algorithm_supported(alg)) throw_algorithm_not_found(alg, prov);
  return new_tmf(alg);
}

int64_t jc_tmf_getAlgorithm(int64_t o) { return jc_cstr(tmf_of(o)->alg); }
int64_t jc_tmf_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJSSE"); }

static void tmf_init(int64_t o, int64_t ks) {
  JcTmf *s = tmf_of(o);
  s->ks = ks != 0 ? ks : jc_security_default_truststore();
  s->inited = 1;
}

void jc_tmf_init_ks(int64_t o, int64_t ks) { tmf_init(o, ks); }

void jc_tmf_init_params(int64_t o, int64_t params) {
  (void)o; (void)params;
  jc_throw_sec("java/security/InvalidAlgorithmParameterException",
               "Only KeyStore truststore initialization is supported");
}

int64_t jc_tmf_getTrustManagers(int64_t o) {
  JcTmf *s = tmf_of(o);
  if (!s->inited)
    jc_throw_sec("java/lang/IllegalStateException", "TrustManagerFactory is not initialized");
  jc_class *arrk = jc_class_for_name("[Ljavax/net/ssl/TrustManager;");
  jc_array *a = (jc_array *)jc_newarray(arrk, 1, 8);
  jc_object *tm = (jc_object *)jc_alloc(jc_class_for_name("jc/PkixTrustManager"));
  JcTm *ts = (JcTm *)GC_MALLOC(sizeof(JcTm));
  ts->ks = s->ks;
  *(JcTm **)((char *)tm + 8) = ts;
  *(int64_t *)a->data = (int64_t)(intptr_t)tm;
  return (int64_t)(intptr_t)a;
}

int64_t jc_tm_getAcceptedIssuers(int64_t o) {
  return jc_keystore_trusted_certs(tm_of(o)->ks);
}

static void tm_check_chain(int64_t o, int64_t chainArr, int32_t server) {
  (void)server;
  if (!chainArr)
    jc_throw_sec("java/lang/IllegalArgumentException", "null or zero-length certificate chain");
  jc_array *a = (jc_array *)(intptr_t)chainArr;
  if (a->length <= 0)
    jc_throw_sec("java/lang/IllegalArgumentException", "null or zero-length certificate chain");
  for (int32_t i = 0; i < a->length; i++) {
    int64_t cert = *(int64_t *)(a->data + (size_t)i * 8);
    if (cert == 0)
      jc_throw_sec("java/security/cert/CertificateException", "Certificate chain contains null");
    jc_x509_checkValidity(cert);
    if (i + 1 < a->length) {
      int64_t issuer = *(int64_t *)(a->data + (size_t)(i + 1) * 8);
      if (issuer == 0)
        jc_throw_sec("java/security/cert/CertificateException", "Certificate chain contains null");
      int64_t issuerDN = jc_x509_getIssuerX500(cert);
      int64_t subjectDN = jc_x509_getSubjectX500(issuer);
      if (!jc_x500_equals(issuerDN, subjectDN) ||
          !jc_x509_verify_signature(cert, jc_x509_pubkey_obj(issuer)))
        jc_throw_sec("java/security/cert/CertificateException", "Certificate chain is not valid");
    }
  }
  int64_t last = *(int64_t *)(a->data + (size_t)(a->length - 1) * 8);
  if (!jc_keystore_trusts_cert(tm_of(o)->ks, last))
    jc_throw_sec("java/security/cert/CertificateException",
                 "Certificate chain does not chain to a trusted anchor");
}

void jc_tm_checkServerTrusted(int64_t o, int64_t chainArr, int64_t authType) {
  (void)authType;
  tm_check_chain(o, chainArr, 1);
}

void jc_tm_checkClientTrusted(int64_t o, int64_t chainArr, int64_t authType) {
  (void)authType;
  tm_check_chain(o, chainArr, 0);
}

static int64_t trustmgr_certs(int64_t o) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  if (!k || !k->name || strcmp(k->name, "jc/PkixTrustManager") != 0) return 0;
  int64_t arr = jc_tm_getAcceptedIssuers(o);
  if (!arr) return 0;
  jc_array *a = A(arr);
  int64_t list = new_cert_list();
  for (int32_t i = 0; i < a->length; i++) {
    int64_t cert = *(int64_t *)(a->data + (size_t)i * 8);
    if (cert) jc_list_add(list, cert);
  }
  return list;
}

static int64_t new_key_manager(int64_t store, int64_t pw) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/KeyManagerImpl"));
  JcKeyManager *m = (JcKeyManager *)GC_MALLOC(sizeof(JcKeyManager));
  memset(m, 0, sizeof *m);
  m->store = store; m->password = pw;
  *(JcKeyManager **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

int64_t jc_kmf_getInstance(int64_t alg) {
  char *a = alg ? to_utf8(alg) : NULL;
  if (!a) jc_throw_null();
  if (strcasecmp(a, "SunX509") != 0 && strcasecmp(a, "PKIX") != 0 && strcasecmp(a, "X509") != 0) {
    throw_ssl("java/security/NoSuchAlgorithmException", "Unsupported KeyManagerFactory algorithm");
    return 0;
  }
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/KeyManagerFactory"));
  JcKeyManagerFactory *f = (JcKeyManagerFactory *)GC_MALLOC(sizeof(JcKeyManagerFactory));
  memset(f, 0, sizeof *f);
  snprintf(f->algorithm, sizeof f->algorithm, "%s", a);
  *(JcKeyManagerFactory **)((char *)o + 8) = f;
  return (int64_t)(intptr_t)o;
}
int64_t jc_kmf_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "KeyManagerFactory", jc_utf8(alg), NULL);
  return jc_kmf_getInstance(alg);
}
void jc_kmf_init(int64_t o, int64_t ks, int64_t pw) {
  if (!o) jc_throw_null();
  JcKeyManagerFactory *f = *(JcKeyManagerFactory **)((char *)(intptr_t)o + 8);
  if (f) { f->store = ks; f->password = pw; }
}
int64_t jc_kmf_getKeyManagers(int64_t o) {
  if (!o) jc_throw_null();
  JcKeyManagerFactory *f = *(JcKeyManagerFactory **)((char *)(intptr_t)o + 8);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljavax/net/ssl/KeyManager;"), 1, 8);
  *(int64_t *)a->data = new_key_manager(f ? f->store : 0, f ? f->password : 0);
  return (int64_t)(intptr_t)a;
}
int64_t jc_kmf_getAlgorithm(int64_t o) {
  JcKeyManagerFactory *f = *(JcKeyManagerFactory **)((char *)(intptr_t)o + 8);
  return str_cstr(f ? f->algorithm : "SunX509");
}
int64_t jc_kmf_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJSSE"); }
int64_t jc_keymgr_getCertificateChain(int64_t o, int64_t alias) {
  if (!o) jc_throw_null();
  JcKeyManager *m = *(JcKeyManager **)((char *)(intptr_t)o + 8);
  if (!m || !m->store) return 0;
  if (!alias || alias == 0) {
    int64_t chain = 0, al = 0;
    int64_t key = jc_keystore_first_key(m->store, m->password, &chain, &al);
    (void)key;
    return chain;
  }
  return jc_keystore_getCertificateChain(m->store, alias);
}
int64_t jc_keymgr_getPrivateKey(int64_t o, int64_t alias) {
  if (!o) jc_throw_null();
  JcKeyManager *m = *(JcKeyManager **)((char *)(intptr_t)o + 8);
  if (!m || !m->store) return 0;
  if (!alias) {
    int64_t chain = 0, al = 0;
    return jc_keystore_first_key(m->store, m->password, &chain, &al);
  }
  return jc_keystore_getKey(m->store, alias, m->password);
}
int64_t jc_keymgr_getServerAliases(int64_t o, int64_t keyType, int64_t issuers) {
  (void)keyType; (void)issuers;
  if (!o) jc_throw_null();
  JcKeyManager *m = *(JcKeyManager **)((char *)(intptr_t)o + 8);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/String;"), 0, 8);
  if (!m || !m->store) return (int64_t)(intptr_t)a;
  int64_t chain = 0, al = 0;
  jc_keystore_first_key(m->store, m->password, &chain, &al);
  if (!al) return (int64_t)(intptr_t)a;
  a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/String;"), 1, 8);
  *(int64_t *)a->data = al;
  return (int64_t)(intptr_t)a;
}
int64_t jc_keymgr_getClientAliases(int64_t o, int64_t keyType, int64_t issuers) {
  return jc_keymgr_getServerAliases(o, keyType, issuers);
}
int64_t jc_keymgr_chooseServerAlias(int64_t o, int64_t keyType, int64_t issuers, int64_t socket) {
  (void)keyType; (void)issuers; (void)socket;
  int64_t arr = jc_keymgr_getServerAliases(o, 0, 0);
  if (arr && A(arr)->length > 0) return *(int64_t *)A(arr)->data;
  return 0;
}
int64_t jc_keymgr_chooseClientAlias(int64_t o, int64_t keyTypes, int64_t issuers, int64_t socket) {
  (void)issuers; (void)socket;
  if (!o) jc_throw_null();
  JcKeyManager *m = *(JcKeyManager **)((char *)(intptr_t)o + 8);
  if (!m || !m->store) return 0;
  int64_t chain = 0, al = 0;
  int64_t keyObj = jc_keystore_first_key(m->store, m->password, &chain, &al);
  if (!keyObj || !al) return 0;
  if (keyTypes) {
    jc_array *a = A(keyTypes);
    if (a->length == 0) return 0;
    JcKey *key = jc_key_state(keyObj);
    const char *alg = NULL;
    if (key) {
      if (key->kind == JC_KEY_RSA_PRIV || key->kind == JC_KEY_RSA_PUB) alg = "RSA";
      else if (key->kind == JC_KEY_EC_PRIV || key->kind == JC_KEY_EC_PUB) alg = "EC";
      else if (key->kind == JC_KEY_SECRET) alg = "AES";
    }
    int match = 0;
    for (int32_t i = 0; i < a->length && !match; i++) {
      int64_t kt = *(int64_t *)(a->data + (size_t)i * 8);
      if (!kt) continue;
      char *ks = to_utf8(kt);
      if (!ks) continue;
      if (alg && strcasecmp(ks, alg) == 0) match = 1;
      else if (alg && strcmp(alg, "EC") == 0 && strcasecmp(ks, "ECDSA") == 0) match = 1;
    }
    if (!match) return 0;
  }
  return al;
}

/* ------------------------------------------------------------ TLS anchors */

typedef struct JcX509Wrap {
  const br_x509_class *vtable;
  const br_x509_class **inner;
  int passthrough;
  uint8_t *cur;
  size_t cur_len, cur_cap;
  uint8_t **ders;
  size_t *lens;
  size_t count, cap;
  br_x509_decoder_context dec;
  br_x509_pkey pkey;
  int pkey_valid;
  unsigned usages;
} JcX509Wrap;

static void wrap_reset(JcX509Wrap *w) {
  w->count = 0;
  w->cur_len = 0;
  w->pkey_valid = 0;
  memset(&w->pkey, 0, sizeof w->pkey);
}

static void wrap_start_chain(const br_x509_class **ctx, const char *server_name) {
  JcX509Wrap *w = (JcX509Wrap *)ctx;
  wrap_reset(w);
  if (w->inner) w->inner[0]->start_chain(w->inner, server_name);
}
static void wrap_start_cert(const br_x509_class **ctx, uint32_t length) {
  JcX509Wrap *w = (JcX509Wrap *)ctx;
  if (length > w->cur_cap) {
    w->cur_cap = length < 1024 ? 1024 : length;
    w->cur = (uint8_t *)GC_MALLOC(w->cur_cap);
  }
  w->cur_len = 0;
  if (w->inner) w->inner[0]->start_cert(w->inner, length);
}
static void wrap_append(const br_x509_class **ctx, const unsigned char *buf, size_t len) {
  JcX509Wrap *w = (JcX509Wrap *)ctx;
  if (w->cur_len + len > w->cur_cap) {
    size_t ncap = w->cur_cap ? w->cur_cap * 2 : 1024;
    while (ncap < w->cur_len + len) ncap *= 2;
    uint8_t *n = (uint8_t *)GC_MALLOC(ncap);
    if (w->cur_len) memcpy(n, w->cur, w->cur_len);
    w->cur = n; w->cur_cap = ncap;
  }
  memcpy(w->cur + w->cur_len, buf, len);
  w->cur_len += len;
  if (w->inner) w->inner[0]->append(w->inner, buf, len);
}
static void wrap_end_cert(const br_x509_class **ctx) {
  JcX509Wrap *w = (JcX509Wrap *)ctx;
  if (w->count == w->cap) {
    size_t nc = w->cap ? w->cap * 2 : 4;
    uint8_t **nd = (uint8_t **)GC_MALLOC(sizeof(uint8_t *) * nc);
    size_t *nl = (size_t *)GC_MALLOC(sizeof(size_t) * nc);
    if (w->count) {
      memcpy(nd, w->ders, sizeof(uint8_t *) * w->count);
      memcpy(nl, w->lens, sizeof(size_t) * w->count);
    }
    w->ders = nd; w->lens = nl; w->cap = nc;
  }
  uint8_t *copy = (uint8_t *)GC_MALLOC(w->cur_len ? w->cur_len : 1);
  if (w->cur_len) memcpy(copy, w->cur, w->cur_len);
  w->ders[w->count] = copy;
  w->lens[w->count] = w->cur_len;
  w->count++;
  if (w->inner) {
    w->inner[0]->end_cert(w->inner);
  } else if (w->passthrough && w->count == 1) {
    br_x509_decoder_init(&w->dec, NULL, NULL);
    br_x509_decoder_push(&w->dec, copy, w->cur_len);
    br_x509_pkey *pk = br_x509_decoder_get_pkey(&w->dec);
    if (pk) {
      w->pkey = *pk;
      w->pkey_valid = 1;
    }
  }
}
static unsigned wrap_end_chain(const br_x509_class **ctx) {
  JcX509Wrap *w = (JcX509Wrap *)ctx;
  if (w->inner) return w->inner[0]->end_chain(w->inner);
  return (w->passthrough && w->pkey_valid) ? 0 : BR_ERR_X509_NOT_TRUSTED;
}
static const br_x509_pkey *wrap_get_pkey(const br_x509_class *const *ctx, unsigned *usages) {
  JcX509Wrap *w = (JcX509Wrap *)(void *)ctx;
  if (w->inner) return w->inner[0]->get_pkey(w->inner, usages);
  if (usages) *usages = BR_KEYTYPE_SIGN | BR_KEYTYPE_KEYX;
  return w->pkey_valid ? &w->pkey : NULL;
}
static const br_x509_class WRAP_VTABLE = {
  sizeof(JcX509Wrap),
  wrap_start_chain,
  wrap_start_cert,
  wrap_append,
  wrap_end_cert,
  wrap_end_chain,
  wrap_get_pkey
};

/* -------------------------------------------------------------- JcTls core */

typedef struct JcTls {
  JcSslContext *ctx;
  int32_t server;
  int64_t fd;
  int32_t activated;
  int32_t handshake_done;
  int32_t handshake_failed;
  int32_t custom_trust;
  int32_t verify_hostname;
  int32_t closed;
  int32_t outbound_shutdown;
  int32_t inbound_shutdown;
  char host[256];
  int32_t port;
  int64_t trustManagersArr;
  int64_t verifierObj;
  int64_t *customTrust;
  int32_t customTrustCount;
  int64_t peerCertArray;
  int64_t sessionObj;
  int64_t inStream;
  int64_t outStream;
  int64_t serverKeyObj;
  br_x509_trust_anchor *tas;
  size_t nta;
  br_x509_certificate *chain;
  size_t chain_len;
  JcKey *serverKey;
  br_rsa_private_key rsaSk;
  br_ec_private_key ecSk;
  br_ssl_client_context client;
  br_ssl_server_context serverCtx;
  br_x509_minimal_context xcMin;
  JcX509Wrap xcWrap;
  br_ssl_engine_context *eng;
  uint8_t iobuf[BR_SSL_BUFSIZE_BIDI];
  JcSslParams *params;
  char protocol[32];
  char cipher[128];
  uint8_t sessionId[32];
  int sessionIdLen;
} JcTls;

static JcTls *tls_alloc(void) {
  JcTls *t = (JcTls *)GC_MALLOC(sizeof(JcTls));
  memset(t, 0, sizeof *t);
  t->fd = -1;
  t->params = params_defaults();
  t->xcWrap.vtable = &WRAP_VTABLE;
  return t;
}

static void tls_collect_trust(JcTls *t, JcSslContext *c, int32_t *customOut) {
  *customOut = 0;
  t->trustManagersArr = 0;
  int64_t *custom = NULL;
  int customCount = 0, customCap = 0;
  int64_t *internalLists = NULL;
  int internalCount = 0, internalCap = 0;
  int64_t arrId = c->trustManagers;
  if (arrId) {
    jc_array *a = A(arrId);
    for (int32_t i = 0; i < a->length; i++) {
      int64_t tm = *(int64_t *)(a->data + (size_t)i * 8);
      if (!tm) continue;
      jc_class *k = jc_class_of(tm);
      if (k && k->name && strcmp(k->name, "jc/PkixTrustManager") == 0) {
        int64_t list = trustmgr_certs(tm);
        if (list) {
          if (internalCount == internalCap) {
            internalCap = internalCap ? internalCap * 2 : 4;
            int64_t *nl = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)internalCap);
            if (internalCount) memcpy(nl, internalLists, sizeof(int64_t) * (size_t)internalCount);
            internalLists = nl;
          }
          internalLists[internalCount++] = list;
        }
      } else {
        if (customCount == customCap) {
          customCap = customCap ? customCap * 2 : 4;
          int64_t *nc = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)customCap);
          if (customCount) memcpy(nc, custom, sizeof(int64_t) * (size_t)customCount);
          custom = nc;
        }
        custom[customCount++] = tm;
      }
    }
  }
  if (customCount == 0 && internalCount == 0) {
    int64_t list = system_certs_list();
    if (list) {
      internalLists = (int64_t *)GC_MALLOC(sizeof(int64_t));
      internalLists[0] = list;
      internalCount = 1;
    }
  }
  if (customCount > 0) {
    *customOut = 1;
    t->trustManagersArr = c->trustManagers;
    t->customTrustCount = customCount;
    t->customTrust = custom;
    return;
  }
  size_t total = 0;
  for (int i = 0; i < internalCount; i++) total += (size_t)jc_list_size(internalLists[i]);
  t->tas = (br_x509_trust_anchor *)GC_MALLOC(sizeof(br_x509_trust_anchor) * (total ? total : 1));
  t->nta = 0;
  for (int i = 0; i < internalCount; i++) {
    jc_list *l = (jc_list *)(intptr_t)internalLists[i];
    for (int32_t j = 0; l && j < l->size; j++) {
      int64_t cert = l->elems[j];
      if (!cert) continue;
      br_x509_trust_anchor ta;
      if (jc_x509_trust_anchor_from_cert(cert, &ta)) t->tas[t->nta++] = ta;
    }
  }
}

static int is_ip_literal(const char *h) {
  if (!h || !*h) return 0;
  if (strchr(h, ':')) return 1;
  int parts = 0, digits = 0, val = 0;
  for (const char *p = h; ; p++) {
    if (*p >= '0' && *p <= '9') { val = val * 10 + (*p - '0'); digits++; if (val > 255) return 0; }
    else if (*p == '.' || *p == '\0') {
      if (!digits) return 0;
      parts++; digits = 0; val = 0;
      if (*p == '\0') return parts == 4;
    } else return 0;
  }
}

static int tls_load_creds(JcTls *t, JcSslContext *c, int *issuerOut) {
  int64_t kmArr = c->keyManagers;
  int64_t store = 0, pw = 0;
  if (kmArr) {
    jc_array *a = A(kmArr);
    for (int32_t i = 0; i < a->length; i++) {
      int64_t km = *(int64_t *)(a->data + (size_t)i * 8);
      if (!km) continue;
      jc_class *k = jc_class_of(km);
      if (k && strcmp(k->name, "jc/KeyManagerImpl") == 0) {
        JcKeyManager *m = *(JcKeyManager **)((char *)(intptr_t)km + 8);
        if (m && m->store) { store = m->store; pw = m->password; break; }
      }
    }
  }
  if (!store) return 0;
  int64_t chainArr = 0, alias = 0;
  int64_t keyObj = jc_keystore_first_key(store, pw, &chainArr, &alias);
  if (!keyObj || !chainArr || A(chainArr)->length <= 0) return 0;
  JcKey *key = jc_key_state(keyObj);
  if (!key) return 0;
  t->serverKeyObj = keyObj;
  t->serverKey = key;
  jc_array *ca = A(chainArr);
  size_t n = (size_t)ca->length;
  t->chain = (br_x509_certificate *)GC_MALLOC(sizeof(br_x509_certificate) * n);
  t->chain_len = n;
  int issuer_type = BR_KEYTYPE_RSA;
  for (size_t i = 0; i < n; i++) {
    int64_t cert = *(int64_t *)(ca->data + i * 8);
    size_t clen = 0;
    const uint8_t *der = jc_x509_der(cert, &clen);
    uint8_t *copy = (uint8_t *)GC_MALLOC(clen ? clen : 1);
    if (clen) memcpy(copy, der, clen);
    t->chain[i].data = copy;
    t->chain[i].data_len = clen;
    if (i == 1) {
      int64_t pub = jc_x509_pubkey_obj(cert);
      JcKey *pk = pub ? jc_key_state(pub) : NULL;
      if (pk && pk->kind == JC_KEY_EC_PUB) issuer_type = BR_KEYTYPE_EC;
      else if (pk && pk->kind == JC_KEY_RSA_PUB) issuer_type = BR_KEYTYPE_RSA;
    }
  }
  if (issuerOut) *issuerOut = issuer_type;
  return 1;
}

static void tls_build_server_creds(JcTls *t, JcSslContext *c) {
  int issuer_type = BR_KEYTYPE_RSA;
  if (!tls_load_creds(t, c, &issuer_type)) {
    throw_ssl("javax/net/ssl/SSLHandshakeException", "No available server certificate");
    return;
  }
  JcKey *key = t->serverKey;
  if (key->kind == JC_KEY_RSA_PRIV) {
    if (!jc_key_rsa_private(key, &t->rsaSk)) {
      throw_ssl("javax/net/ssl/SSLHandshakeException", "Invalid RSA server key");
      return;
    }
    br_ssl_server_init_full_rsa(&t->serverCtx, t->chain, t->chain_len, &t->rsaSk);
  } else if (key->kind == JC_KEY_EC_PRIV) {
    if (!jc_key_ec_private(key, &t->ecSk)) {
      throw_ssl("javax/net/ssl/SSLHandshakeException", "Invalid EC server key");
      return;
    }
    br_ssl_server_init_full_ec(&t->serverCtx, t->chain, t->chain_len, (unsigned)issuer_type, &t->ecSk);
  } else {
    throw_ssl("javax/net/ssl/SSLHandshakeException", "Unsupported server key type");
    return;
  }
  t->eng = &t->serverCtx.eng;
}
static void tls_init_client(JcTls *t, JcSslContext *c, const char *host, int32_t port) {
  t->ctx = c;
  t->server = 0;
  t->port = port;
  if (host) snprintf(t->host, sizeof t->host, "%s", host);
  int custom = 0;
  tls_collect_trust(t, c, &custom);
  t->custom_trust = custom;
  if (custom) {
    br_ssl_client_init_full(&t->client, &t->xcMin, NULL, 0);
    t->xcWrap.inner = NULL;
    t->xcWrap.passthrough = 1;
  } else {
    br_ssl_client_init_full(&t->client, &t->xcMin, t->tas, t->nta);
    t->xcWrap.inner = &t->xcMin.vtable;
    t->xcWrap.passthrough = 0;
  }
  br_ssl_engine_set_x509(&t->client.eng, &t->xcWrap.vtable);
  t->eng = &t->client.eng;
  int issuer_type = BR_KEYTYPE_RSA;
  if (tls_load_creds(t, c, &issuer_type)) {
    JcKey *key = t->serverKey;
    if (key->kind == JC_KEY_RSA_PRIV && jc_key_rsa_private(key, &t->rsaSk)) {
      br_ssl_client_set_single_rsa(&t->client, t->chain, t->chain_len, &t->rsaSk,
                                   br_rsa_pkcs1_sign_get_default());
    } else if (key->kind == JC_KEY_EC_PRIV && jc_key_ec_private(key, &t->ecSk)) {
      br_ssl_client_set_single_ec(&t->client, t->chain, t->chain_len, &t->ecSk,
                                  BR_KEYTYPE_KEYX | BR_KEYTYPE_SIGN, (unsigned)issuer_type,
                                  br_ec_get_default(), br_ecdsa_sign_asn1_get_default());
    }
  }
  br_ssl_engine_set_buffer(t->eng, t->iobuf, sizeof t->iobuf, 1);
}

static void tls_init_server(JcTls *t, JcSslContext *c) {
  t->ctx = c;
  t->server = 1;
  tls_build_server_creds(t, c);
  if (!t->eng) return;
  if (t->params && (t->params->needClientAuth || t->params->wantClientAuth)) {
    int custom = 0;
    tls_collect_trust(t, c, &custom);
    if (!custom && t->nta > 0) {
      br_ssl_engine_set_default_rsavrfy(&t->serverCtx.eng);
      br_ssl_engine_set_default_ecdsa(&t->serverCtx.eng);
      t->xcWrap.inner = &t->xcMin.vtable;
      t->xcWrap.passthrough = 0;
      br_x509_minimal_init_full(&t->xcMin, t->tas, t->nta);
      br_ssl_engine_set_x509(&t->serverCtx.eng, &t->xcWrap.vtable);
      br_ssl_server_set_trust_anchor_names_alt(&t->serverCtx, t->tas, t->nta);
      if (t->params->wantClientAuth && !t->params->needClientAuth)
        br_ssl_engine_add_flags(&t->serverCtx.eng, BR_OPT_TOLERATE_NO_CLIENT_AUTH);
    }
  }
  br_ssl_engine_set_buffer(t->eng, t->iobuf, sizeof t->iobuf, 1);
}

static uint16_t version_id_for_name(const char *name) {
  if (!name) return 0;
  if (strcmp(name, "TLSv1.2") == 0 || strcmp(name, "TLSv1.3") == 0) return BR_TLS12;
  if (strcmp(name, "TLSv1.1") == 0) return BR_TLS11;
  if (strcmp(name, "TLSv1") == 0 || strcmp(name, "SSLv3") == 0) return BR_TLS10;
  return 0;
}

static void tls_activate(JcTls *t) {
  if (t->activated) return;
  if (!t->eng) {
    throw_ssl("javax/net/ssl/SSLException", "TLS engine not initialized");
    return;
  }
  JcSslParams *p = t->params;
  uint16_t vmin = BR_TLS10, vmax = BR_TLS12;
  if (p && p->nprotocols > 0) {
    int found = 0;
    uint16_t lo = 0xFFFF, hi = 0;
    for (int i = 0; i < p->nprotocols; i++) {
      uint16_t v = version_id_for_name(p->protocols[i]);
      if (!v) continue;
      if (!found) { lo = hi = v; found = 1; }
      else { if (v < lo) lo = v; if (v > hi) hi = v; }
    }
    if (!found) {
      throw_ssl("javax/net/ssl/SSLHandshakeException", "No supported protocols");
      return;
    }
    vmin = lo; vmax = hi;
  }
  br_ssl_engine_set_versions(t->eng, vmin, vmax);
  if (p && p->nciphers > 0) {
    uint16_t ids[BR_MAX_CIPHER_SUITES];
    size_t n = 0;
    for (int i = 0; i < p->nciphers && n < BR_MAX_CIPHER_SUITES; i++) {
      uint16_t id = 0;
      if (cipher_id(p->ciphers[i], &id)) ids[n++] = id;
    }
    if (n > 0) br_ssl_engine_set_suites(t->eng, ids, n);
  }
  if (!t->server) {
    const char *sni = (t->host[0] && !is_ip_literal(t->host)) ? t->host : NULL;
    if (!t->xcWrap.passthrough && is_ip_literal(t->host)) sni = NULL;
    if (!br_ssl_client_reset(&t->client, sni, 0)) {
      throw_ssl("javax/net/ssl/SSLException", "TLS client initialization failed");
      return;
    }
  } else {
    if (!br_ssl_server_reset(&t->serverCtx)) {
      throw_ssl("javax/net/ssl/SSLException", "TLS server initialization failed");
      return;
    }
  }
  t->activated = 1;
}

static void tls_capture_session(JcTls *t) {
  br_ssl_session_parameters sp;
  br_ssl_engine_get_session_parameters(t->eng, &sp);
  unsigned v = br_ssl_engine_get_version(t->eng);
  if (v == BR_TLS12) snprintf(t->protocol, sizeof t->protocol, "%s", "TLSv1.2");
  else if (v == BR_TLS11) snprintf(t->protocol, sizeof t->protocol, "%s", "TLSv1.1");
  else if (v == BR_TLS10) snprintf(t->protocol, sizeof t->protocol, "%s", "TLSv1");
  else snprintf(t->protocol, sizeof t->protocol, "%s", "TLS");
  const char *cn = cipher_name(sp.cipher_suite);
  if (cn) snprintf(t->cipher, sizeof t->cipher, "%s", cn);
  else snprintf(t->cipher, sizeof t->cipher, "TLS_UNKNOWN_0x%04x", (unsigned)sp.cipher_suite);
  t->sessionIdLen = sp.session_id_len <= sizeof t->sessionId ? sp.session_id_len : (int)sizeof t->sessionId;
  if (t->sessionIdLen > 0) memcpy(t->sessionId, sp.session_id, (size_t)t->sessionIdLen);
}

static int64_t peer_certs_array(JcTls *t) {
  if (t->peerCertArray) return t->peerCertArray;
  JcX509Wrap *w = &t->xcWrap;
  size_t n = w->count;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/security/cert/X509Certificate;"), (int32_t)n, 8);
  for (size_t i = 0; i < n; i++) {
    int64_t cert = jc_x509_from_der(w->ders[i], w->lens[i]);
    *(int64_t *)(a->data + i * 8) = cert;
  }
  t->peerCertArray = (int64_t)(intptr_t)a;
  return t->peerCertArray;
}

typedef struct JcSession {
  JcTls *tls;
  int32_t valid;
  int32_t _pad;
  int64_t created;
  int64_t lastAccess;
  int64_t peerArr;
  int64_t valuesMap;
} JcSession;

static int64_t new_session_obj(JcTls *t);
static int call_hostname_verifier(int64_t verifier, const char *host, JcTls *t);

static void tls_check_custom_trust(JcTls *t) {
  if (!t->custom_trust || !t->trustManagersArr) return;
  if (t->xcWrap.count == 0) {
    throw_ssl("javax/net/ssl/SSLPeerUnverifiedException", "No peer certificate chain");
    return;
  }
  int64_t chainArr = peer_certs_array(t);
  const char *auth = "RSA";
  if (strstr(t->cipher, "ECDHE_RSA")) auth = "ECDHE_RSA";
  else if (strstr(t->cipher, "ECDHE_ECDSA")) auth = "ECDHE_ECDSA";
  jc_array *arr = A(t->trustManagersArr);
  jc_class *iface = jc_class_for_name("javax/net/ssl/X509TrustManager");
  for (int32_t i = 0; i < arr->length; i++) {
    int64_t tm = *(int64_t *)(arr->data + (size_t)i * 8);
    if (!tm) continue;
    jc_class *k = jc_class_of(tm);
    if (k && k->name && strcmp(k->name, "jc/PkixTrustManager") == 0) continue;
    void *fn = jc_itab_lookup_opt(k, iface, "checkServerTrusted",
                                  "([Ljava/security/cert/X509Certificate;Ljava/lang/String;)V");
    if (!fn) continue;
    int64_t args[3] = {tm, chainArr, str_cstr(auth)};
    int64_t out = 0;
    if (jc_call_with_loader_caught(NULL, fn, args, 3, &out) != 0) {
      int64_t exc = out;
      char msg[256];
      snprintf(msg, sizeof msg, "Certificate chain validation failed: %s",
               exc ? to_utf8(jc_throwable_to_string(exc)) : "trust manager rejected certificate");
      jc_object *wrapped = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLHandshakeException"));
      jc_throwable_init_cause((int64_t)(intptr_t)wrapped, str_cstr(msg), exc);
      jc_throw((int64_t)(intptr_t)wrapped);
      return;
    }
  }
}

static void tls_finish_handshake(JcTls *t) {
  tls_capture_session(t);
  t->handshake_done = 1;
  tls_check_custom_trust(t);
  if (t->server) return;
  if (t->verify_hostname && t->host[0]) {
    if (t->verifierObj) {
      jc_class *k = jc_class_of(t->verifierObj);
      if (!k || strcmp(k->name, "javax/net/ssl/HttpsURLConnection$DefaultHostnameVerifier") != 0 &&
                 strcmp(k->name, "jc/DefaultHostnameVerifier") != 0) {
        if (!call_hostname_verifier(t->verifierObj, t->host, t)) {
          throw_ssl("javax/net/ssl/SSLPeerUnverifiedException",
                    "Hostname verification failed");
          return;
        }
        return;
      }
    }
    if (t->xcWrap.count == 0) {
      throw_ssl("javax/net/ssl/SSLPeerUnverifiedException", "No peer certificate");
      return;
    }
    int64_t cert = jc_x509_from_der(t->xcWrap.ders[0], t->xcWrap.lens[0]);
    if (!jc_x509_matches_hostname(cert, t->host)) {
      throw_ssl("javax/net/ssl/SSLPeerUnverifiedException", "Hostname verification failed");
      return;
    }
  }
}

static void tls_throw_engine_error(JcTls *t, const char *what) {
  int err = t->eng ? (int)br_ssl_engine_last_error(t->eng) : 0;
  char msg[256];
  if (err == BR_ERR_X509_NOT_TRUSTED || err == BR_ERR_X509_BAD_SIGNATURE ||
      err == BR_ERR_X509_EXPIRED || err == 54 ||
      err == BR_ERR_X509_BAD_SERVER_NAME || err == BR_ERR_X509_NOT_CA ||
      err == BR_ERR_X509_DN_MISMATCH || err == BR_ERR_X509_UNSUPPORTED ||
      err == BR_ERR_X509_CRITICAL_EXTENSION || err == BR_ERR_X509_FORBIDDEN_KEY_USAGE ||
      err == BR_ERR_X509_WEAK_PUBLIC_KEY || (err >= 40 && err <= 62)) {
    snprintf(msg, sizeof msg, "%s %s PKIX path validation failed (error %d)", t->server?"server":"client", what, err);
  } else {
    snprintf(msg, sizeof msg, "%s %s failed (error %d)", t->server?"server":"client", what, err);
  }
  throw_ssl("javax/net/ssl/SSLHandshakeException", msg);
}

static void tls_drain_sendrec(JcTls *t) {
  if (!t->eng) return;
  for (;;) {
    unsigned st = br_ssl_engine_current_state(t->eng);
    if (!(st & BR_SSL_SENDREC)) return;
    size_t len = 0;
    unsigned char *b = br_ssl_engine_sendrec_buf(t->eng, &len);
    if (!b || len == 0) return;
    int32_t r = jc_net_write_fd(t->fd, b, (int32_t)len);
    if (r == -2) throw_ssl("java/net/SocketTimeoutException", "Write timed out");
    if (r < 0) throw_ssl("javax/net/ssl/SSLException", "TLS write failed");
    br_ssl_engine_sendrec_ack(t->eng, len);
  }
}

static int tls_fd_read_rec(JcTls *t) {
  size_t cap = 0;
  unsigned char *b = br_ssl_engine_recvrec_buf(t->eng, &cap);
  if (!b || cap == 0) return 0;
  int32_t r = jc_net_read_fd(t->fd, b, (int32_t)cap);
  if (r == -2) throw_ssl("java/net/SocketTimeoutException", "Read timed out");
  if (r < 0) throw_ssl("javax/net/ssl/SSLException", "TLS read failed");
  br_ssl_engine_recvrec_ack(t->eng, (size_t)r);
  return 1;
}

static void tls_fd_handshake(JcTls *t) {
  if (t->handshake_done) return;
  tls_activate(t);
  if (t->handshake_done) return;
  for (;;) {
    unsigned st = br_ssl_engine_current_state(t->eng);
    if (st & BR_SSL_CLOSED) {
      int err = (int)br_ssl_engine_last_error(t->eng);
      if (err == 0) throw_ssl("javax/net/ssl/SSLHandshakeException", "TLS handshake closed");
      tls_throw_engine_error(t, "TLS handshake");
      return;
    }
    if (st & BR_SSL_SENDREC) { tls_drain_sendrec(t); continue; }
    if (st & BR_SSL_SENDAPP) { tls_finish_handshake(t); return; }
    if (st & BR_SSL_RECVREC) {
      int r = tls_fd_read_rec(t);
      if (r <= 0) {
        if (r == 0) throw_ssl("javax/net/ssl/SSLHandshakeException",
                              "Remote host terminated the handshake");
        return;
      }
      continue;
    }
    throw_ssl("javax/net/ssl/SSLHandshakeException", "TLS handshake stalled");
    return;
  }
}

static void tls_ensure_handshake(JcTls *t) {
  if (t->handshake_done) return;
  if (t->fd >= 0) { tls_fd_handshake(t); return; }
  tls_activate(t);
}

int32_t jc_tls_read(void *p, void *dst, int32_t n) {
  JcTls *t = (JcTls *)p;
  if (!t) jc_throw_null();
  if (n <= 0) return 0;
  tls_ensure_handshake(t);
  for (;;) {
    size_t cap = 0;
    unsigned char *b = br_ssl_engine_recvapp_buf(t->eng, &cap);
    if (b && cap > 0) {
      int32_t take = (int32_t)cap < n ? (int32_t)cap : n;
      memcpy(dst, b, (size_t)take);
      br_ssl_engine_recvapp_ack(t->eng, (size_t)take);
      return take;
    }
    unsigned st = br_ssl_engine_current_state(t->eng);
    if (st & BR_SSL_SENDREC) { tls_drain_sendrec(t); continue; }
    if (st & BR_SSL_CLOSED) {
      int err = (int)br_ssl_engine_last_error(t->eng);
      if (err != 0) throw_ssl("javax/net/ssl/SSLException", "TLS connection failed");
      return 0;
    }
    if (st & BR_SSL_RECVREC) {
      if (t->fd < 0) return 0;
      int r = tls_fd_read_rec(t);
      if (r > 0) continue;
      if (r == 0) return 0;
      return -1;
    }
    return 0;
  }
}

void jc_tls_write(void *p, const void *src, int32_t n) {
  JcTls *t = (JcTls *)p;
  if (!t) jc_throw_null();
  if (n <= 0) return;
  tls_ensure_handshake(t);
  const uint8_t *data = (const uint8_t *)src;
  int32_t rem = n;
  while (rem > 0) {
    unsigned st = br_ssl_engine_current_state(t->eng);
    if (st & BR_SSL_SENDREC) { tls_drain_sendrec(t); continue; }
    if (st & BR_SSL_CLOSED) throw_ssl("javax/net/ssl/SSLException", "TLS connection closed");
    if (st & BR_SSL_SENDAPP) {
      size_t cap = 0;
      unsigned char *b = br_ssl_engine_sendapp_buf(t->eng, &cap);
      if (!b || cap == 0) continue;
      int32_t take = (int32_t)cap < rem ? (int32_t)cap : rem;
      memcpy(b, data, (size_t)take);
      br_ssl_engine_sendapp_ack(t->eng, (size_t)take);
      br_ssl_engine_flush(t->eng, 0);
      tls_drain_sendrec(t);
      data += take; rem -= take;
      continue;
    }
    if ((st & BR_SSL_RECVREC) && t->fd >= 0) {
      int r = tls_fd_read_rec(t);
      if (r <= 0) throw_ssl("javax/net/ssl/SSLException", "TLS write failed");
      continue;
    }
    throw_ssl("javax/net/ssl/SSLException", "TLS connection not ready");
    return;
  }
}

void jc_tls_flush(void *p) {
  JcTls *t = (JcTls *)p;
  if (!t || !t->eng) return;
  if (t->handshake_done) tls_drain_sendrec(t);
}

void jc_tls_close(void *p) {
  JcTls *t = (JcTls *)p;
  if (!t || t->closed) return;
  t->closed = 1;
  if (t->eng && t->handshake_done && t->fd >= 0) {
    br_ssl_engine_close(t->eng);
    for (int i = 0; i < 4; i++) {
      unsigned st = br_ssl_engine_current_state(t->eng);
      if (!(st & BR_SSL_SENDREC)) break;
      size_t len = 0;
      unsigned char *b = br_ssl_engine_sendrec_buf(t->eng, &len);
      if (!b || len == 0) break;
      int32_t r = jc_net_write_fd(t->fd, b, (int32_t)len);
      if (r < 0) break;
      br_ssl_engine_sendrec_ack(t->eng, len);
    }
  }
  if (t->fd >= 0) {
    jc_net_close_fd(t->fd);
    t->fd = -1;
  }
}

static int64_t local_certs_array(JcTls *t);

int64_t jc_tls_cipher_suite(void *p) { JcTls *t = (JcTls *)p; return t ? str_cstr(t->cipher) : 0; }
int64_t jc_tls_protocol(void *p) { JcTls *t = (JcTls *)p; return t ? str_cstr(t->protocol) : 0; }
int64_t jc_tls_peer_certs(void *p) { JcTls *t = (JcTls *)p; return t ? peer_certs_array(t) : 0; }
int64_t jc_tls_local_certs(void *p) { JcTls *t = (JcTls *)p; return t ? local_certs_array(t) : 0; }
int64_t jc_tls_local_principal(void *p) {
  JcTls *t = (JcTls *)p;
  if (!t || t->chain_len == 0) return 0;
  int64_t cert = jc_x509_from_der(t->chain[0].data, t->chain[0].data_len);
  return jc_x509_getSubjectX500(cert);
}
int64_t jc_tls_session_obj(void *p) { JcTls *t = (JcTls *)p; return t ? new_session_obj(t) : 0; }

static const char *TLS_ALPN_H2[] = {"h2", "http/1.1"};

static void *tls_client_new_common(int64_t fd, const char *host, int32_t port, int64_t factoryObj,
                                   int32_t verify_hostname, int64_t verifierObj, int32_t offerH2) {
  JcSslContext *c = factoryObj ? factory_of(factoryObj)->ctx : ctx_of(jc_sslcontext_getDefault());
  JcTls *t = tls_alloc();
  t->fd = fd;
  t->verify_hostname = verify_hostname;
  t->verifierObj = verifierObj;
  tls_init_client(t, c, host, port);
  if (offerH2 && t->eng) br_ssl_engine_set_protocol_names(t->eng, TLS_ALPN_H2, 2);
  return t;
}

void *jc_tls_client_new(int64_t fd, const char *host, int32_t port, int64_t factoryObj,
                        int32_t verify_hostname, int64_t verifierObj) {
  return tls_client_new_common(fd, host, port, factoryObj, verify_hostname, verifierObj, 0);
}

void *jc_tls_client_new_alpn(int64_t fd, const char *host, int32_t port, int64_t factoryObj,
                             int32_t verify_hostname, int64_t verifierObj, int32_t offerH2) {
  return tls_client_new_common(fd, host, port, factoryObj, verify_hostname, verifierObj, offerH2);
}

const char *jc_tls_selected_protocol(void *p) {
  JcTls *t = (JcTls *)p;
  if (!t || !t->eng) return NULL;
  tls_ensure_handshake(t);
  return br_ssl_engine_get_selected_protocol(t->eng);
}

void *jc_tls_server_new(int64_t fd, int64_t factoryObj) {
  JcSslContext *c = factoryObj ? factory_of(factoryObj)->ctx : ctx_of(jc_sslcontext_getDefault());
  JcTls *t = tls_alloc();
  t->fd = fd;
  tls_init_server(t, c);
  return t;
}

/* ------------------------------------------------------------- SSLContext engine */

typedef struct JcSslEngine {
  int64_t ctxObj;
  JcSslContext *ctx;
  JcSslParams *params;
  JcTls *tls;
  int32_t clientMode;
  int32_t started;
  int32_t handshakeStarted;
  int32_t handshakeDone;
  int32_t finishedReported;
  int32_t inboundDone;
  int32_t outboundDone;
  int32_t handshakeStatus;
  int32_t clientAuthSet;
  int32_t needClientAuth;
  int32_t wantClientAuth;
  int32_t enableSessionCreation;
  char host[256];
  int32_t port;
  int64_t verifierObj;
  int32_t verifyHostname;
} JcSslEngine;

/* Forward declarations for functions used above. */
static int64_t new_session_obj(JcTls *t);
static int call_hostname_verifier(int64_t verifier, const char *host, JcTls *t);

typedef struct JcEngineResult {
  int32_t status;
  int32_t handshakeStatus;
  int32_t consumed;
  int32_t produced;
} JcEngineResult;

int64_t jc_ssl_enum_const(int32_t group, int32_t idx);

static int64_t new_engine_result(int status, int hs, int consumed, int produced) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLEngineResult"));
  JcEngineResult *r = (JcEngineResult *)GC_MALLOC(sizeof(JcEngineResult));
  r->status = status; r->handshakeStatus = hs;
  r->consumed = consumed; r->produced = produced;
  *(JcEngineResult **)((char *)o + 8) = r;
  return (int64_t)(intptr_t)o;
}

static int32_t enum_ordinal_of(int64_t o) {
  if (!o) return -1;
  return ((jc_enum *)(intptr_t)o)->ordinal;
}
int64_t jc_sslengine_result_getStatus(int64_t o) {
  if (!o) jc_throw_null();
  JcEngineResult *r = *(JcEngineResult **)((char *)(intptr_t)o + 8);
  return jc_ssl_enum_const(1, r ? r->status : 3);
}
int64_t jc_sslengine_result_getHandshakeStatus(int64_t o) {
  if (!o) jc_throw_null();
  JcEngineResult *r = *(JcEngineResult **)((char *)(intptr_t)o + 8);
  return jc_ssl_enum_const(0, r ? r->handshakeStatus : 4);
}
int32_t jc_sslengine_result_bytesConsumed(int64_t o) {
  if (!o) jc_throw_null();
  JcEngineResult *r = *(JcEngineResult **)((char *)(intptr_t)o + 8);
  return r ? r->consumed : 0;
}
int32_t jc_sslengine_result_bytesProduced(int64_t o) {
  if (!o) jc_throw_null();
  JcEngineResult *r = *(JcEngineResult **)((char *)(intptr_t)o + 8);
  return r ? r->produced : 0;
}
int64_t jc_sslengine_result_toString(int64_t o) {
  (void)o;
  return str_cstr("SSLEngineResult");
}
int64_t jc_sslengine_result_statusEnum(int64_t o) {
  (void)o;
  return 0;
}

/* Status enum helpers: group 0 = HandshakeStatus, 1 = Status. */
static const char *HS_NAMES[] = {"NEED_TASK", "NEED_UNWRAP", "NEED_WRAP", "FINISHED", "NOT_HANDSHAKING"};
static const char *ST_NAMES[] = {"BUFFER_UNDERFLOW", "BUFFER_OVERFLOW", "CLOSED", "OK"};
#define SSL_ENUM_CACHE_SIZE 16
static int64_t g_ssl_enum_cache[2][SSL_ENUM_CACHE_SIZE];

int64_t jc_ssl_enum_const(int32_t group, int32_t idx) {
  if (group < 0 || group > 1) return 0;
  int max = group == 0 ? 5 : 4;
  if (idx < 0 || idx >= max) return 0;
  if (g_ssl_enum_cache[group][idx]) return g_ssl_enum_cache[group][idx];
  const char *cls = group == 0 ? "javax/net/ssl/SSLEngineResult$HandshakeStatus"
                               : "javax/net/ssl/SSLEngineResult$Status";
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name(cls));
  jc_enum_init((int64_t)(intptr_t)o,
               str_cstr(group == 0 ? HS_NAMES[idx] : ST_NAMES[idx]), idx);
  g_ssl_enum_cache[group][idx] = (int64_t)(intptr_t)o;
  return g_ssl_enum_cache[group][idx];
}
int64_t jc_ssl_enum_valueOf(int32_t group, int64_t name) {
  char *n = name ? to_utf8(name) : NULL;
  if (!n) return 0;
  int max = group == 0 ? 5 : 4;
  for (int i = 0; i < max; i++) {
    const char *want = group == 0 ? HS_NAMES[i] : ST_NAMES[i];
    if (strcmp(n, want) == 0) return jc_ssl_enum_const(group, i);
  }
  throw_ssl("java/lang/IllegalArgumentException", "Unknown status");
  return 0;
}
int64_t jc_ssl_enum_values(int32_t group) {
  const char *cls = group == 0 ? "javax/net/ssl/SSLEngineResult$HandshakeStatus"
                               : "javax/net/ssl/SSLEngineResult$Status";
  int max = group == 0 ? 5 : 4;
  jc_class *arrk = jc_class_for_name(group == 0 ? "[Ljavax/net/ssl/SSLEngineResult$HandshakeStatus;"
                                                 : "[Ljavax/net/ssl/SSLEngineResult$Status;");
  jc_array *a = (jc_array *)jc_newarray(arrk, max, 8);
  for (int i = 0; i < max; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_ssl_enum_const(group, i);
  (void)cls;
  return (int64_t)(intptr_t)a;
}

/* --------------------------------------------------------------- LLVMFence */

/* ------------------------------------------------------------- SSLSession */

static int64_t new_session_obj(JcTls *t) {
  if (!t) return 0;
  if (t->sessionObj) return t->sessionObj;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSession"));
  JcSession *s = (JcSession *)GC_MALLOC(sizeof(JcSession));
  memset(s, 0, sizeof *s);
  s->tls = t;
  s->valid = 1;
  s->created = (int64_t)time(NULL) * 1000;
  s->lastAccess = s->created;
  *(JcSession **)((char *)o + 8) = s;
  t->sessionObj = (int64_t)(intptr_t)o;
  return t->sessionObj;
}

static JcSession *session_of(int64_t o) {
  if (!o) jc_throw_null();
  JcSession *s = *(JcSession **)((char *)(intptr_t)o + 8);
  if (!s) jc_throw_null();
  return s;
}

static int call_hostname_verifier(int64_t verifier, const char *host, JcTls *t) {
  int64_t session = new_session_obj(t);
  jc_class *iface = jc_class_for_name("javax/net/ssl/HostnameVerifier");
  void *fn = jc_itab_lookup_opt(jc_class_of(verifier), iface, "verify",
                                "(Ljava/lang/String;Ljavax/net/ssl/SSLSession;)Z");
  if (!fn) return 1;
  int64_t args[3] = {verifier, str_cstr(host), session};
  int64_t out = 0;
  if (jc_call_with_loader_caught(NULL, fn, args, 3, &out) != 0) {
    if (out) jc_throw(out);
    return 0;
  }
  return out != 0;
}

int64_t jc_sslsession_getId(int64_t o) {
  JcSession *s = session_of(o);
  if (!s->tls) return jc_new_bytes("", 0);
  return jc_new_bytes(s->tls->sessionId, (size_t)s->tls->sessionIdLen);
}
int64_t jc_sslsession_getProtocol(int64_t o) {
  JcSession *s = session_of(o);
  if (!s->tls || !s->tls->protocol[0]) return str_cstr("NONE");
  return str_cstr(s->tls->protocol);
}
int64_t jc_sslsession_getCipherSuite(int64_t o) {
  JcSession *s = session_of(o);
  if (!s->tls || !s->tls->cipher[0]) return str_cstr("SSL_NULL_WITH_NULL_NULL");
  return str_cstr(s->tls->cipher);
}
int64_t jc_sslsession_getPeerCertificates(int64_t o) {
  JcSession *s = session_of(o);
  if (!s->tls || s->tls->xcWrap.count == 0)
    throw_ssl("javax/net/ssl/SSLPeerUnverifiedException", "Peer not authenticated");
  return peer_certs_array(s->tls);
}
int64_t jc_sslsession_getPeerCertificateChain(int64_t o) {
  return jc_sslsession_getPeerCertificates(o);
}
static int64_t local_certs_array(JcTls *t) {
  if (!t || t->chain_len == 0) return 0;
  jc_array *a = (jc_array *)jc_newarray(
      jc_class_for_name("[Ljava/security/cert/X509Certificate;"), (int32_t)t->chain_len, 8);
  for (size_t i = 0; i < t->chain_len; i++)
    *(int64_t *)(a->data + i * 8) = jc_x509_from_der(t->chain[i].data, t->chain[i].data_len);
  return (int64_t)(intptr_t)a;
}
int64_t jc_sslsession_getLocalCertificates(int64_t o) {
  JcSession *s = session_of(o);
  return local_certs_array(s->tls);
}
int64_t jc_sslsession_getLocalPrincipal(int64_t o) {
  JcSession *s = session_of(o);
  if (!s->tls || s->tls->chain_len == 0) return 0;
  int64_t cert = jc_x509_from_der(s->tls->chain[0].data, s->tls->chain[0].data_len);
  return jc_x509_getSubjectX500(cert);
}
int64_t jc_sslsession_getPeerPrincipal(int64_t o) {
  JcSession *s = session_of(o);
  if (!s->tls || s->tls->xcWrap.count == 0)
    throw_ssl("javax/net/ssl/SSLPeerUnverifiedException", "Peer not authenticated");
  int64_t cert = jc_x509_from_der(s->tls->xcWrap.ders[0], s->tls->xcWrap.lens[0]);
  return jc_x509_getSubjectX500(cert);
}
int64_t jc_sslsession_getPeerHost(int64_t o) {
  JcSession *s = session_of(o);
  return str_cstr(s->tls ? s->tls->host : "");
}
int32_t jc_sslsession_getPeerPort(int64_t o) {
  JcSession *s = session_of(o);
  return s->tls ? s->tls->port : -1;
}
int64_t jc_sslsession_getCreationTime(int64_t o) { return session_of(o)->created; }
int64_t jc_sslsession_getLastAccessedTime(int64_t o) {
  JcSession *s = session_of(o);
  s->lastAccess = (int64_t)time(NULL) * 1000;
  return s->lastAccess;
}
int32_t jc_sslsession_getApplicationBufferSize(int64_t o) { (void)o; return 16384; }
int32_t jc_sslsession_getPacketBufferSize(int64_t o) { (void)o; return BR_SSL_BUFSIZE_INPUT; }
void jc_sslsession_invalidate(int64_t o) { if (o) session_of(o)->valid = 0; }
int32_t jc_sslsession_isValid(int64_t o) { return o && session_of(o)->valid; }
int64_t jc_sslsession_getSessionContext(int64_t o) {
  (void)o;
  jc_object *c = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSessionContext"));
  return (int64_t)(intptr_t)c;
}
int32_t jc_sslsessioncontext_getSessionCacheSize(int64_t o) { (void)o; return 20480; }
void jc_sslsessioncontext_setSessionCacheSize(int64_t o, int32_t v) { (void)o; (void)v; }
int32_t jc_sslsessioncontext_getSessionTimeout(int64_t o) { (void)o; return 86400; }
void jc_sslsessioncontext_setSessionTimeout(int64_t o, int32_t v) { (void)o; (void)v; }
int64_t jc_sslsessioncontext_getSession(int64_t o, int64_t id) { (void)o; (void)id; return 0; }
int64_t jc_sslsessioncontext_getIds(int64_t o) {
  (void)o;
  jc_object *l = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t lid = (int64_t)(intptr_t)l; jc_list_init(lid);
  jc_object *en = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)en + 8) = lid;
  *(int32_t *)((char *)en + 16) = 0;
  return (int64_t)(intptr_t)en;
}
int64_t jc_sslsession_getValue(int64_t o, int64_t name) {
  JcSession *s = session_of(o);
  if (!s->valuesMap) return 0;
  return jc_map_get(s->valuesMap, name);
}
void jc_sslsession_putValue(int64_t o, int64_t name, int64_t value) {
  JcSession *s = session_of(o);
  if (!s->valuesMap) {
    jc_object *m = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashMap"));
    s->valuesMap = (int64_t)(intptr_t)m; jc_map_init(s->valuesMap);
  }
  jc_map_put(s->valuesMap, name, value);
}
void jc_sslsession_removeValue(int64_t o, int64_t name) {
  JcSession *s = session_of(o);
  if (s->valuesMap) jc_map_remove(s->valuesMap, name);
}
int64_t jc_sslsession_getValueNames(int64_t o) {
  JcSession *s = session_of(o);
  jc_class *ak = jc_class_for_name("[Ljava/lang/String;");
  if (!s->valuesMap) return (int64_t)(intptr_t)jc_newarray(ak, 0, 8);
  jc_map *m = (jc_map *)(intptr_t)s->valuesMap;
  jc_array *a = (jc_array *)jc_newarray(ak, m->size, 8);
  for (int32_t i = 0; i < m->size; i++) *(int64_t *)(a->data + (size_t)i * 8) = m->keys[i];
  return (int64_t)(intptr_t)a;
}

/* -------------------------------------------------------------- SSLSocket */

static void ssl_socket_attach(int64_t o, JcTls *t) {
  *(JcTls **)((char *)(intptr_t)o + 16) = t;
}

static JcTls *ssl_socket_tls(int64_t o) {
  if (!o) jc_throw_null();
  JcTls *t = *(JcTls **)((char *)(intptr_t)o + 16);
  return t;
}

static int32_t tls_read_cb(void *ctx, void *dst, int32_t n) { return jc_tls_read(ctx, dst, n); }
static void tls_write_cb(void *ctx, const void *src, int32_t n) { jc_tls_write(ctx, src, n); }
static void tls_flush_cb(void *ctx) { jc_tls_flush(ctx); }
static void tls_close_cb(void *ctx) { jc_tls_close(ctx); }

int64_t jc_ssl_socket_getInputStream(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  if (!t) {
    /* Not TLS-initialized: fall back to raw socket behavior. */
    throw_ssl("javax/net/ssl/SSLException", "Handshake not completed");
    return 0;
  }
  tls_ensure_handshake(t);
  if (!t->inStream) t->inStream = jc_input_stream_callback(t, tls_read_cb, tls_close_cb);
  return t->inStream;
}

int64_t jc_ssl_socket_getOutputStream(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  if (!t) {
    throw_ssl("javax/net/ssl/SSLException", "Handshake not completed");
    return 0;
  }
  tls_ensure_handshake(t);
  if (!t->outStream) t->outStream = jc_output_stream_callback(t, tls_write_cb, tls_flush_cb, tls_close_cb);
  return t->outStream;
}

void jc_ssl_socket_close(int64_t o) {
  if (!o) return;
  JcTls *t = *(JcTls **)((char *)(intptr_t)o + 16);
  if (t) {
    jc_tls_close(t);
    jc_socket_disarm_fd(o);
  } else {
    jc_socket_close_raw(o);
  }
  *(JcTls **)((char *)(intptr_t)o + 16) = NULL;
}

static void ssl_socket_apply_params(JcTls *t, JcSslParams *p) {
  if (!t) return;
  t->params = params_clone(p);
  if (p && p->endpoint && strcasecmp(p->endpoint, "HTTPS") == 0) t->verify_hostname = 1;
  else t->verify_hostname = 0;
  if (t->activated) {
    /* Parameters cannot be safely changed after handshake start. */
    return;
  }
}

void jc_sslsocket_startHandshake(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  if (!t) {
    throw_ssl("javax/net/ssl/SSLException", "Socket is not an SSL socket");
    return;
  }
  tls_fd_handshake(t);
}
int64_t jc_sslsocket_getSession(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  tls_fd_handshake(t);
  return new_session_obj(t);
}
int64_t jc_sslsocket_getHandshakeSession(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  if (!t) return 0;
  return new_session_obj(t);
}
int64_t jc_sslsocket_getSupportedCipherSuites(int64_t o) {
  (void)o;
  const char *names[CIPHER_COUNT];
  for (int i = 0; i < CIPHER_COUNT; i++) names[i] = CIPHERS[i].name;
  return new_string_array(names, CIPHER_COUNT);
}
int64_t jc_sslsocket_getSupportedProtocols(int64_t o) {
  (void)o;
  return new_string_array(SUPPORTED_PROTOCOLS, SUPPORTED_PROTOCOL_COUNT);
}
int64_t jc_sslsocket_getEnabledCipherSuites(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  if (!t || !t->params) return jc_sslsocket_getSupportedCipherSuites(o);
  return new_string_array((const char *const *)t->params->ciphers, t->params->nciphers);
}
void jc_sslsocket_setEnabledCipherSuites(int64_t o, int64_t arr) {
  JcTls *t = ssl_socket_tls(o);
  if (t && t->params) params_set_ciphers(t->params, arr);
}
int64_t jc_sslsocket_getEnabledProtocols(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  if (!t || !t->params) return jc_sslsocket_getSupportedProtocols(o);
  return new_string_array((const char *const *)t->params->protocols, t->params->nprotocols);
}
void jc_sslsocket_setEnabledProtocols(int64_t o, int64_t arr) {
  JcTls *t = ssl_socket_tls(o);
  if (t && t->params) params_set_protocols(t->params, arr);
}
void jc_sslsocket_setUseClientMode(int64_t o, int32_t client) {
  JcTls *t = ssl_socket_tls(o);
  if (t && t->activated) throw_ssl("java/lang/IllegalArgumentException", "Already handshaking");
  if (t) t->server = !client;
}
int32_t jc_sslsocket_getUseClientMode(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  return t ? !t->server : 1;
}
void jc_sslsocket_setNeedClientAuth(int64_t o, int32_t v) {
  JcTls *t = ssl_socket_tls(o);
  if (t && t->params) { t->params->needClientAuth = v != 0; if (v) t->params->wantClientAuth = 0; }
}
void jc_sslsocket_setWantClientAuth(int64_t o, int32_t v) {
  JcTls *t = ssl_socket_tls(o);
  if (t && t->params) { t->params->wantClientAuth = v != 0; if (v) t->params->needClientAuth = 0; }
}
int32_t jc_sslsocket_getNeedClientAuth(int64_t o) {
  JcTls *t = ssl_socket_tls(o); return t && t->params ? t->params->needClientAuth : 0;
}
int32_t jc_sslsocket_getWantClientAuth(int64_t o) {
  JcTls *t = ssl_socket_tls(o); return t && t->params ? t->params->wantClientAuth : 0;
}
void jc_sslsocket_setEnableSessionCreation(int64_t o, int32_t v) { (void)o; (void)v; }
int32_t jc_sslsocket_getEnableSessionCreation(int64_t o) { (void)o; return 1; }
int64_t jc_sslsocket_getSSLParameters(int64_t o) {
  JcTls *t = ssl_socket_tls(o);
  return params_to_java(t && t->params ? t->params : params_defaults());
}
void jc_sslsocket_setSSLParameters(int64_t o, int64_t p) {
  JcTls *t = ssl_socket_tls(o);
  if (t) ssl_socket_apply_params(t, params_of(p));
}
void jc_ssl_server_configure(int64_t o, int64_t ctxObj, int64_t p) {
  JcTls *t = ssl_socket_tls(o);
  if (!t) return;
  t->ctx = ctx_of(ctxObj);
  t->server = 1;
  t->params = params_clone(params_of(p));
  if (!t->activated) {
    t->eng = NULL;
    tls_init_server(t, t->ctx);
  }
}


void jc_sslsocket_addHandshakeCompletedListener(int64_t o, int64_t l) { (void)o; (void)l; }
void jc_sslsocket_removeHandshakeCompletedListener(int64_t o, int64_t l) { (void)o; (void)l; }

/* Socket factory */
static int64_t create_client_socket(int64_t factoryObj, int64_t host, int32_t port,
                                    int64_t localHost, int32_t localPort, int64_t wrapSock,
                                    int32_t autoClose) {
  JcSslFactory *f = factory_of(factoryObj);
  char *hstr = host ? to_utf8(host) : NULL;
  if (!hstr) { hstr = dup_c(""); }
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSocket"));
  if (wrapSock) {
    void *state = jc_socket_state_of(wrapSock);
    *(void **)((char *)o + 8) = state;
  } else if (localHost) {
    jc_socket_init_host_local((int64_t)(intptr_t)o, host, port, localHost, localPort);
  } else {
    jc_socket_init_host((int64_t)(intptr_t)o, host, port);
  }
  int64_t fd = jc_socket_fd_of((int64_t)(intptr_t)o);
  JcTls *t = tls_alloc();
  t->fd = fd;
  tls_init_client(t, f->ctx, hstr, port);
  t->verify_hostname = 0;
  ssl_socket_attach((int64_t)(intptr_t)o, t);
  return (int64_t)(intptr_t)o;
}

int64_t jc_sslsf_getDefault(void) {
  if (!g_default_socket_factory) {
    int64_t ctx = jc_sslcontext_getDefault();
    g_default_socket_factory = new_factory(ctx, 0);
  }
  return g_default_socket_factory;
}
int64_t jc_sslssf_getDefault(void) {
  if (!g_default_server_factory) {
    int64_t ctx = jc_sslcontext_getDefault();
    g_default_server_factory = new_factory(ctx, 1);
  }
  return g_default_server_factory;
}
int64_t jc_sslsf_getSupportedCipherSuites(int64_t o) { return jc_sslsocket_getSupportedCipherSuites(o); }
int64_t jc_sslsf_getDefaultCipherSuites(int64_t o) { return jc_sslsocket_getSupportedCipherSuites(o); }
int64_t jc_sslssf_getSupportedCipherSuites(int64_t o) { return jc_sslsocket_getSupportedCipherSuites(o); }
int64_t jc_sslssf_getDefaultCipherSuites(int64_t o) { return jc_sslsocket_getSupportedCipherSuites(o); }

int64_t jc_sslsf_createSocket_host(int64_t o, int64_t host, int32_t port) {
  return create_client_socket(o, host, port, 0, 0, 0, 1);
}
int64_t jc_sslsf_createSocket_host_local(int64_t o, int64_t host, int32_t port, int64_t localHost, int32_t localPort) {
  return create_client_socket(o, host, port, localHost, localPort, 0, 1);
}
int64_t jc_sslsf_createSocket_inet(int64_t o, int64_t addr, int32_t port) {
  jc_object *s = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSocket"));
  jc_socket_init_inet((int64_t)(intptr_t)s, addr, port);
  JcSslFactory *f = factory_of(o);
  JcTls *t = tls_alloc();
  t->fd = jc_socket_fd_of((int64_t)(intptr_t)s);
  tls_init_client(t, f->ctx, NULL, port);
  ssl_socket_attach((int64_t)(intptr_t)s, t);
  return (int64_t)(intptr_t)s;
}
int64_t jc_sslsf_createSocket_inet_local(int64_t o, int64_t addr, int32_t port, int64_t localAddr, int32_t localPort) {
  jc_object *s = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSocket"));
  jc_socket_init_inet_local((int64_t)(intptr_t)s, addr, port, localAddr, localPort);
  JcSslFactory *f = factory_of(o);
  JcTls *t = tls_alloc();
  t->fd = jc_socket_fd_of((int64_t)(intptr_t)s);
  tls_init_client(t, f->ctx, NULL, port);
  ssl_socket_attach((int64_t)(intptr_t)s, t);
  return (int64_t)(intptr_t)s;
}
int64_t jc_sslsf_createSocket_wrap(int64_t o, int64_t host, int32_t port, int64_t sockObj, int32_t autoClose) {
  (void)autoClose;
  return create_client_socket(o, host, port, 0, 0, sockObj, autoClose);
}

/* Server socket */
typedef struct JcSslServerSocket {
  JcSslFactory *factory;
  int64_t factoryObj;
  int64_t ctxObj;
  JcSslParams *params;
} JcSslServerSocket;

static JcSslServerSocket *sslss_of(int64_t o) {
  if (!o) jc_throw_null();
  JcSslServerSocket *s = *(JcSslServerSocket **)((char *)(intptr_t)o + 16);
  if (!s) jc_throw_null();
  return s;
}

static int64_t new_ssl_server_socket(int64_t factoryObj, int64_t portObj, int32_t port,
                                     int32_t backlog, int64_t inetObj) {
  (void)portObj;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLServerSocket"));
  if (inetObj) jc_serversocket_init_addr((int64_t)(intptr_t)o, port, backlog, inetObj);
  else jc_serversocket_init((int64_t)(intptr_t)o, port, backlog);
  JcSslServerSocket *s = (JcSslServerSocket *)GC_MALLOC(sizeof(JcSslServerSocket));
  memset(s, 0, sizeof *s);
  s->factory = factory_of(factoryObj);
  s->factoryObj = factoryObj;
  s->ctxObj = s->factory->ctxObj;
  s->params = params_defaults();
  /* Default server sockets do not require client certs. */
  *(JcSslServerSocket **)((char *)(intptr_t)o + 16) = s;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sslssf_createServerSocket0(int64_t o) {
  return new_ssl_server_socket(o, 0, 0, 50, 0);
}
int64_t jc_sslssf_createServerSocket_port(int64_t o, int32_t port) {
  return new_ssl_server_socket(o, 0, port, 50, 0);
}
int64_t jc_sslssf_createServerSocket_port_backlog(int64_t o, int32_t port, int32_t backlog) {
  return new_ssl_server_socket(o, 0, port, backlog, 0);
}
int64_t jc_sslssf_createServerSocket_port_backlog_addr(int64_t o, int32_t port, int32_t backlog, int64_t inet) {
  return new_ssl_server_socket(o, 0, port, backlog, inet);
}

int64_t jc_ssl_wrap_accepted_server(int64_t ctxObj, int64_t rawSockObj) {
  ctx_require_init(ctx_of(ctxObj));
  if (!rawSockObj) jc_throw_null();
  jc_object *s = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSocket"));
  void *state = jc_socket_state_of(rawSockObj);
  *(void **)((char *)s + 8) = state;
  JcTls *t = tls_alloc();
  t->fd = jc_socket_fd_of(rawSockObj);
  t->params = params_defaults();
  tls_init_server(t, ctx_of(ctxObj));
  ssl_socket_attach((int64_t)(intptr_t)s, t);
  return (int64_t)(intptr_t)s;
}

int64_t jc_ssl_serversocket_accept(int64_t o) {
  JcSslServerSocket *cfg = sslss_of(o);
  int64_t raw = jc_serversocket_accept_raw(o);
  jc_object *s = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLSocket"));
  void *state = jc_socket_state_of(raw);
  *(void **)((char *)s + 8) = state;
  JcTls *t = tls_alloc();
  t->fd = jc_socket_fd_of(raw);
  t->params = params_clone(cfg->params);
  tls_init_server(t, cfg->factory->ctx);
  ssl_socket_attach((int64_t)(intptr_t)s, t);
  return (int64_t)(intptr_t)s;
}

int64_t jc_sslss_getSupportedCipherSuites(int64_t o) { return jc_sslsocket_getSupportedCipherSuites(o); }
int64_t jc_sslss_getEnabledCipherSuites(int64_t o) {
  JcSslServerSocket *s = sslss_of(o);
  return new_string_array((const char *const *)s->params->ciphers, s->params->nciphers);
}
void jc_sslss_setEnabledCipherSuites(int64_t o, int64_t arr) { params_set_ciphers(sslss_of(o)->params, arr); }
int64_t jc_sslss_getSupportedProtocols(int64_t o) { return jc_sslsocket_getSupportedProtocols(o); }
int64_t jc_sslss_getEnabledProtocols(int64_t o) {
  JcSslServerSocket *s = sslss_of(o);
  return new_string_array((const char *const *)s->params->protocols, s->params->nprotocols);
}
void jc_sslss_setEnabledProtocols(int64_t o, int64_t arr) { params_set_protocols(sslss_of(o)->params, arr); }
void jc_sslss_setNeedClientAuth(int64_t o, int32_t v) {
  JcSslServerSocket *s = sslss_of(o);
  s->params->needClientAuth = v != 0; if (v) s->params->wantClientAuth = 0;
}
void jc_sslss_setWantClientAuth(int64_t o, int32_t v) {
  JcSslServerSocket *s = sslss_of(o);
  s->params->wantClientAuth = v != 0; if (v) s->params->needClientAuth = 0;
}
int32_t jc_sslss_getNeedClientAuth(int64_t o) { return sslss_of(o)->params->needClientAuth; }
int32_t jc_sslss_getWantClientAuth(int64_t o) { return sslss_of(o)->params->wantClientAuth; }
void jc_sslss_setUseClientMode(int64_t o, int32_t v) { (void)o; (void)v; }
int32_t jc_sslss_getUseClientMode(int64_t o) { (void)o; return 0; }
void jc_sslss_setEnableSessionCreation(int64_t o, int32_t v) { (void)o; (void)v; }
int32_t jc_sslss_getEnableSessionCreation(int64_t o) { (void)o; return 1; }
int64_t jc_sslss_getSSLParameters(int64_t o) { return params_to_java(sslss_of(o)->params); }
void jc_sslss_setSSLParameters(int64_t o, int64_t p) { sslss_of(o)->params = params_clone(params_of(p)); }

/* -------------------------------------------------------------- SSLEngine */

static JcSslEngine *engine_of(int64_t o) {
  if (!o) jc_throw_null();
  JcSslEngine *e = *(JcSslEngine **)((char *)(intptr_t)o + 8);
  if (!e) jc_throw_null();
  return e;
}

static int64_t new_ssl_engine(int64_t ctxObj, int64_t host, int32_t port) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/net/ssl/SSLEngine"));
  JcSslEngine *e = (JcSslEngine *)GC_MALLOC(sizeof(JcSslEngine));
  memset(e, 0, sizeof *e);
  e->ctxObj = ctxObj;
  e->ctx = ctx_of(ctxObj);
  e->params = params_defaults();
  e->clientMode = 1;
  e->enableSessionCreation = 1;
  e->handshakeStatus = 4; /* NOT_HANDSHAKING */
  if (host) {
    char *h = to_utf8(host);
    if (h) snprintf(e->host, sizeof e->host, "%s", h);
  }
  e->port = port;
  *(JcSslEngine **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

int64_t jc_sslcontext_createSSLEngine(int64_t o) {
  ctx_require_init(ctx_of(o));
  return new_ssl_engine(o, 0, -1);
}
int64_t jc_sslcontext_createSSLEngine_host(int64_t o, int64_t host, int32_t port) {
  ctx_require_init(ctx_of(o));
  return new_ssl_engine(o, host, port);
}

static void engine_ensure_tls(JcSslEngine *e) {
  if (e->tls) return;
  JcTls *t = tls_alloc();
  t->fd = -1;
  t->params = params_clone(e->params);
  if (e->clientMode) {
    tls_init_client(t, e->ctx, e->host, e->port);
    t->verify_hostname = e->verifyHostname ||
        (e->params && e->params->endpoint && strcasecmp(e->params->endpoint, "HTTPS") == 0);
    t->verifierObj = e->verifierObj;
  } else {
    tls_init_server(t, e->ctx);
  }
  e->tls = t;
}

static int32_t engine_update_status(JcSslEngine *e) {
  JcTls *t = e->tls;
  if (!t || !t->eng) return 4;
  unsigned st = br_ssl_engine_current_state(t->eng);
  if (!e->handshakeDone && (st & BR_SSL_SENDAPP) && !(st & BR_SSL_CLOSED)) {
    if (e->clientMode) {
      tls_finish_handshake(t);
    } else {
      tls_capture_session(t);
      t->handshake_done = 1;
    }
    e->handshakeDone = 1;
  }
  if (st & BR_SSL_CLOSED) return 4;
  if (!e->handshakeDone) {
    if (st & BR_SSL_SENDREC) return 2; /* NEED_WRAP */
    if (st & BR_SSL_RECVREC) return 1; /* NEED_UNWRAP */
    return 1;
  }
  if (!e->finishedReported) return 3; /* FINISHED */
  return 4; /* NOT_HANDSHAKING */
}

static int32_t status_for_result(JcSslEngine *e, int32_t consumed, int32_t produced, int32_t overflow) {
  (void)consumed; (void)produced;
  if (overflow) return 1; /* BUFFER_OVERFLOW */
  if (e->outboundDone) return 2; /* CLOSED */
  return 3; /* OK */
}

int64_t jc_sslengine_wrap(int64_t o, int64_t src, int64_t dst) {
  JcSslEngine *e = engine_of(o);
  engine_ensure_tls(e);
  JcTls *t = e->tls;
  if (!t->activated) {
    tls_activate(t);
    e->handshakeStarted = 1;
  }
  int32_t consumed = 0, produced = 0, overflow = 0;
  /* Drain pending outbound records first. */
  for (;;) {
    unsigned st = br_ssl_engine_current_state(t->eng);
    if (!(st & BR_SSL_SENDREC)) break;
    size_t len = 0;
    unsigned char *b = br_ssl_engine_sendrec_buf(t->eng, &len);
    if (!b || len == 0) break;
    int32_t max = 0;
    uint8_t *dp = (uint8_t *)jc_bb_write_ptr(dst, &max);
    if (!dp || max <= 0) { overflow = 1; break; }
    int32_t take = (int32_t)len < max ? (int32_t)len : max;
    memcpy(dp, b, (size_t)take);
    jc_bb_commit_write(dst, take);
    br_ssl_engine_sendrec_ack(t->eng, (size_t)take);
    produced += take;
    if (take < (int32_t)len) { overflow = 1; break; }
  }
  int32_t hs = engine_update_status(e);
  if (t->closed) {
    int hs2 = 4;
    e->outboundDone = 1;
    return new_engine_result(2, hs2, consumed, produced);
  }
  /* If handshake is complete, accept application data. */
  if (e->handshakeDone && !overflow) {
    while (jc_bb_remaining(src) > 0) {
      unsigned st = br_ssl_engine_current_state(t->eng);
      if (st & BR_SSL_SENDREC) {
        /* Need to drain records before more app data. */
        size_t len = 0;
        unsigned char *b = br_ssl_engine_sendrec_buf(t->eng, &len);
        int32_t max = 0;
        uint8_t *dp = (uint8_t *)jc_bb_write_ptr(dst, &max);
        if (!b || !dp || max <= 0) { overflow = 1; break; }
        int32_t take = (int32_t)len < max ? (int32_t)len : max;
        memcpy(dp, b, (size_t)take);
        jc_bb_commit_write(dst, take);
        br_ssl_engine_sendrec_ack(t->eng, (size_t)take);
        produced += take;
        if (take < (int32_t)len) { overflow = 1; break; }
        continue;
      }
      if (!(st & BR_SSL_SENDAPP)) break;
      int32_t smax = 0;
      uint8_t *sp = (uint8_t *)jc_bb_read_ptr(src, &smax);
      if (!sp || smax <= 0) break;
      size_t cap = 0;
      unsigned char *ab = br_ssl_engine_sendapp_buf(t->eng, &cap);
      if (!ab || cap == 0) break;
      int32_t take = smax < (int32_t)cap ? smax : (int32_t)cap;
      memcpy(ab, sp, (size_t)take);
      jc_bb_commit_write(src, take);
      br_ssl_engine_sendapp_ack(t->eng, (size_t)take);
      br_ssl_engine_flush(t->eng, 0);
      consumed += take;
      /* Drain the generated record into dst. */
      for (;;) {
        size_t len = 0;
        unsigned char *b = br_ssl_engine_sendrec_buf(t->eng, &len);
        if (!b || len == 0) break;
        int32_t max = 0;
        uint8_t *dp = (uint8_t *)jc_bb_write_ptr(dst, &max);
        if (!dp || max <= 0) { overflow = 1; break; }
        int32_t tr = (int32_t)len < max ? (int32_t)len : max;
        memcpy(dp, b, (size_t)tr);
        jc_bb_commit_write(dst, tr);
        br_ssl_engine_sendrec_ack(t->eng, (size_t)tr);
        produced += tr;
        if (tr < (int32_t)len) { overflow = 1; break; }
      }
      if (overflow) break;
    }
  }
  hs = engine_update_status(e);
  if (hs == 3) e->finishedReported = 1;
  if (hs == 1 && (produced > 0 || consumed > 0)) {
    /* If we produced the final handshake flight, keep FINISHED once. */
  }
  e->handshakeStatus = hs;
  int32_t st = status_for_result(e, consumed, produced, overflow);
  return new_engine_result(st, hs, consumed, produced);
}

int64_t jc_sslengine_unwrap(int64_t o, int64_t src, int64_t dst) {
  JcSslEngine *e = engine_of(o);
  engine_ensure_tls(e);
  JcTls *t = e->tls;
  if (!t->activated) {
    tls_activate(t);
    e->handshakeStarted = 1;
  }
  int32_t consumed = 0, produced = 0, overflow = 0, underflow = 0;
  /* Feed network bytes into the engine. */
  while (jc_bb_remaining(src) > 0) {
    unsigned st = br_ssl_engine_current_state(t->eng);
    if (st & BR_SSL_CLOSED) break;
    if (!(st & BR_SSL_RECVREC)) break;
    size_t cap = 0;
    unsigned char *rb = br_ssl_engine_recvrec_buf(t->eng, &cap);
    if (!rb || cap == 0) break;
    int32_t smax = 0;
    uint8_t *sp = (uint8_t *)jc_bb_read_ptr(src, &smax);
    if (!sp || smax <= 0) break;
    int32_t take = smax < (int32_t)cap ? smax : (int32_t)cap;
    memcpy(rb, sp, (size_t)take);
    jc_bb_commit_write(src, take);
    br_ssl_engine_recvrec_ack(t->eng, (size_t)take);
    consumed += take;
    /* Process handshake/application records one chunk at a time. */
    if (e->handshakeDone) {
      /* Drain received application data if any. */
      for (;;) {
        size_t acap = 0;
        unsigned char *ab = br_ssl_engine_recvapp_buf(t->eng, &acap);
        if (!ab || acap == 0) break;
        int32_t dmax = 0;
        uint8_t *dp = (uint8_t *)jc_bb_write_ptr(dst, &dmax);
        if (!dp || dmax <= 0) { overflow = 1; break; }
        int32_t tr = (int32_t)acap < dmax ? (int32_t)acap : dmax;
        memcpy(dp, ab, (size_t)tr);
        jc_bb_commit_write(dst, tr);
        br_ssl_engine_recvapp_ack(t->eng, (size_t)tr);
        produced += tr;
        if (tr < (int32_t)acap) { overflow = 1; break; }
      }
    }
    if (overflow) break;
  }
  int32_t hs = engine_update_status(e);
  if (e->handshakeDone) {
    for (;;) {
      size_t acap = 0;
      unsigned char *ab = br_ssl_engine_recvapp_buf(t->eng, &acap);
      if (!ab || acap == 0) break;
      int32_t dmax = 0;
      uint8_t *dp = (uint8_t *)jc_bb_write_ptr(dst, &dmax);
      if (!dp || dmax <= 0) { overflow = 1; break; }
      int32_t tr = (int32_t)acap < dmax ? (int32_t)acap : dmax;
      memcpy(dp, ab, (size_t)tr);
      jc_bb_commit_write(dst, tr);
      br_ssl_engine_recvapp_ack(t->eng, (size_t)tr);
      produced += tr;
      if (tr < (int32_t)acap) { overflow = 1; break; }
    }
  }
  hs = engine_update_status(e);
  if (hs == 3) e->finishedReported = 1;
  if (!e->handshakeDone && consumed == 0 && jc_bb_remaining(src) > 0) underflow = 1;
  e->handshakeStatus = hs;
  int32_t st = status_for_result(e, consumed, produced, overflow);
  if (underflow && st == 3) st = 0; /* BUFFER_UNDERFLOW */
  return new_engine_result(st, hs, consumed, produced);
}

void jc_sslengine_beginHandshake(int64_t o) {
  JcSslEngine *e = engine_of(o);
  engine_ensure_tls(e);
  JcTls *t = e->tls;
  t->params = params_clone(e->params);
  e->handshakeStarted = 1;
  if (!t->activated) tls_activate(t);
  e->handshakeStatus = engine_update_status(e);
  if (e->handshakeStatus == 3) e->finishedReported = 1;
}
int32_t jc_sslengine_getHandshakeStatus(int64_t o) {
  JcSslEngine *e = engine_of(o);
  if (!e->handshakeStarted) return 4;
  if (e->tls) e->handshakeStatus = engine_update_status(e);
  return e->handshakeStatus;
}
int64_t jc_sslengine_getDelegatedTask(int64_t o) { (void)o; return 0; }
void jc_sslengine_closeOutbound(int64_t o) {
  JcSslEngine *e = engine_of(o);
  e->outboundDone = 1;
  if (e->tls && e->tls->eng) br_ssl_engine_close(e->tls->eng);
}
void jc_sslengine_closeInbound(int64_t o) { engine_of(o)->inboundDone = 1; }
int32_t jc_sslengine_isInboundDone(int64_t o) {
  JcSslEngine *e = engine_of(o);
  if (e->inboundDone) return 1;
  if (e->tls && e->tls->eng) {
    unsigned st = br_ssl_engine_current_state(e->tls->eng);
    if ((st & BR_SSL_CLOSED) && e->tls->handshake_done) return 1;
  }
  return 0;
}
int32_t jc_sslengine_isOutboundDone(int64_t o) { return engine_of(o)->outboundDone; }
void jc_sslengine_setUseClientMode(int64_t o, int32_t v) {
  JcSslEngine *e = engine_of(o);
  if (e->handshakeStarted) throw_ssl("java/lang/IllegalArgumentException", "Handshake already started");
  e->clientMode = v != 0;
}
int32_t jc_sslengine_getUseClientMode(int64_t o) { return engine_of(o)->clientMode; }
void jc_sslengine_setNeedClientAuth(int64_t o, int32_t v) {
  JcSslEngine *e = engine_of(o);
  e->needClientAuth = v != 0; if (v) e->wantClientAuth = 0;
  e->params->needClientAuth = v != 0; if (v) e->params->wantClientAuth = 0;
}
void jc_sslengine_setWantClientAuth(int64_t o, int32_t v) {
  JcSslEngine *e = engine_of(o);
  e->wantClientAuth = v != 0; if (v) e->needClientAuth = 0;
  e->params->wantClientAuth = v != 0; if (v) e->params->needClientAuth = 0;
}
int32_t jc_sslengine_getNeedClientAuth(int64_t o) { return engine_of(o)->needClientAuth; }
int32_t jc_sslengine_getWantClientAuth(int64_t o) { return engine_of(o)->wantClientAuth; }
void jc_sslengine_setEnableSessionCreation(int64_t o, int32_t v) { engine_of(o)->enableSessionCreation = v != 0; }
int32_t jc_sslengine_getEnableSessionCreation(int64_t o) { return engine_of(o)->enableSessionCreation; }
int64_t jc_sslengine_getSupportedCipherSuites(int64_t o) { return jc_sslsocket_getSupportedCipherSuites(o); }
int64_t jc_sslengine_getEnabledCipherSuites(int64_t o) {
  JcSslEngine *e = engine_of(o);
  return new_string_array((const char *const *)e->params->ciphers, e->params->nciphers);
}
void jc_sslengine_setEnabledCipherSuites(int64_t o, int64_t arr) {
  JcSslEngine *e = engine_of(o);
  if (e->handshakeStarted) throw_ssl("java/lang/IllegalArgumentException", "Handshake already started");
  params_set_ciphers(e->params, arr);
}
int64_t jc_sslengine_getSupportedProtocols(int64_t o) { return jc_sslsocket_getSupportedProtocols(o); }
int64_t jc_sslengine_getEnabledProtocols(int64_t o) {
  JcSslEngine *e = engine_of(o);
  return new_string_array((const char *const *)e->params->protocols, e->params->nprotocols);
}
void jc_sslengine_setEnabledProtocols(int64_t o, int64_t arr) {
  JcSslEngine *e = engine_of(o);
  if (e->handshakeStarted) throw_ssl("java/lang/IllegalArgumentException", "Handshake already started");
  params_set_protocols(e->params, arr);
}
int64_t jc_sslengine_getSSLParameters(int64_t o) { return params_to_java(engine_of(o)->params); }
void jc_sslengine_setSSLParameters(int64_t o, int64_t p) {
  JcSslEngine *e = engine_of(o);
  if (e->handshakeStarted) throw_ssl("java/lang/IllegalArgumentException", "Handshake already started");
  e->params = params_clone(params_of(p));
  e->needClientAuth = e->params->needClientAuth;
  e->wantClientAuth = e->params->wantClientAuth;
}
int32_t jc_sslengine_getPacketBufferSize(int64_t o) { (void)o; return BR_SSL_BUFSIZE_INPUT; }
int32_t jc_sslengine_getApplicationBufferSize(int64_t o) { (void)o; return 16384; }
int64_t jc_sslengine_getSession(int64_t o) {
  JcSslEngine *e = engine_of(o);
  engine_ensure_tls(e);
  return new_session_obj(e->tls);
}
int64_t jc_sslengine_getHandshakeSession(int64_t o) {
  JcSslEngine *e = engine_of(o);
  if (!e->tls || !e->handshakeStarted || e->handshakeDone) return 0;
  return new_session_obj(e->tls);
}

/* ---------------------------------------------------------- SNI host name */

typedef struct JcSniName {
  int32_t type;
  int64_t host;
} JcSniName;

int64_t jc_snihostname_init(int64_t o, int64_t name) {
  if (!o || !name) jc_throw_null();
  char *h = to_utf8(name);
  if (!h || !*h) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Empty hostname");
    return o;
  }
  JcSniName *n = (JcSniName *)GC_MALLOC(sizeof(JcSniName));
  n->type = 0;
  char low[256];
  size_t len = strlen(h);
  if (len >= sizeof low) len = sizeof low - 1;
  for (size_t i = 0; i < len; i++) {
    char ch = h[i];
    if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
    low[i] = ch;
  }
  low[len] = 0;
  n->host = str_cstr(low);
  *(JcSniName **)((char *)(intptr_t)o + 8) = n;
  return o;
}
int64_t jc_snihostname_getAsciiName(int64_t o) {
  if (!o) jc_throw_null();
  JcSniName *n = *(JcSniName **)((char *)(intptr_t)o + 8);
  return n ? n->host : 0;
}
int32_t jc_sniname_getType(int64_t o) {
  if (!o) jc_throw_null();
  JcSniName *n = *(JcSniName **)((char *)(intptr_t)o + 8);
  return n ? n->type : 0;
}
int64_t jc_sniname_toString(int64_t o) { return jc_snihostname_getAsciiName(o); }


int32_t jc_hostnameverifier_verify(int64_t o, int64_t host, int64_t session) {
  (void)o;
  if (!host || !session) return 0;
  char *h = to_utf8(host);
  if (!h || !*h) return 0;
  JcSession *s = *(JcSession **)((char *)(intptr_t)session + 8);
  if (!s || !s->tls || s->tls->xcWrap.count == 0) return 0;
  int64_t cert = jc_x509_from_der(s->tls->xcWrap.ders[0], s->tls->xcWrap.lens[0]);
  return jc_x509_matches_hostname(cert, h);
}


int64_t jc_kmf_defaultAlgorithm(void) { return str_cstr("SunX509"); }
int64_t jc_ssl_default_algorithm(void) { return str_cstr("PKIX"); }
int64_t jc_sslengine_result_hs_enum(int64_t o) {
  return jc_ssl_enum_const(0, jc_sslengine_getHandshakeStatus(o));
}
int64_t jc_ssl_enum_valueOf_hs(int64_t name) { return jc_ssl_enum_valueOf(0, name); }
int64_t jc_ssl_enum_valueOf_st(int64_t name) { return jc_ssl_enum_valueOf(1, name); }
int64_t jc_ssl_enum_values_hs(void) { return jc_ssl_enum_values(0); }
int64_t jc_ssl_enum_values_st(void) { return jc_ssl_enum_values(1); }
