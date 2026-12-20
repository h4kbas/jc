/* java.security.Security / Provider implementations and provider registry. */
#include "jc_crypto_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { char *key; char *value; } JcProvProp;
typedef struct {
  char *name;
  char *info;
  double version;
  char version_str[64];
  JcProvProp *props;
  int32_t prop_count, prop_cap;
} JcProv;

/* Active provider list. Entry 0 is the highest-priority provider. */
static int64_t g_providers[128];
static int32_t g_provider_count = -1;

typedef struct { char *key; int64_t value; } JcSecOverride;
static JcSecOverride *g_sec_overrides;
static int32_t g_sec_override_count, g_sec_override_cap;

static JcSecOverride *sec_override_find(const char *key) {
  for (int32_t i = 0; i < g_sec_override_count; i++) {
    if (strcmp(g_sec_overrides[i].key, key) == 0) return &g_sec_overrides[i];
  }
  return NULL;
}

static char *prov_strdup(const char *s) {
  if (s == NULL) s = "";
  size_t n = strlen(s) + 1;
  char *copy = (char *)GC_MALLOC(n);
  memcpy(copy, s, n);
  return copy;
}

static const char *prov_prop_get(JcProv *p, const char *key) {
  if (p == NULL || key == NULL) return NULL;
  for (int32_t i = 0; i < p->prop_count; i++)
    if (strcmp(p->props[i].key, key) == 0) return p->props[i].value;
  return NULL;
}

static void prov_prop_set(JcProv *p, const char *key, const char *value) {
  if (p == NULL || key == NULL) return;
  for (int32_t i = 0; i < p->prop_count; i++) {
    if (strcmp(p->props[i].key, key) == 0) {
      p->props[i].value = prov_strdup(value != NULL ? value : "");
      return;
    }
  }
  if (p->prop_count == p->prop_cap) {
    int32_t cap = p->prop_cap ? p->prop_cap * 2 : 8;
    JcProvProp *grown = (JcProvProp *)GC_MALLOC(sizeof(JcProvProp) * (size_t)cap);
    if (p->prop_count > 0)
      memcpy(grown, p->props, sizeof(JcProvProp) * (size_t)p->prop_count);
    p->props = grown;
    p->prop_cap = cap;
  }
  p->props[p->prop_count].key = prov_strdup(key);
  p->props[p->prop_count].value = prov_strdup(value != NULL ? value : "");
  p->prop_count++;
}

static int prov_prop_remove(JcProv *p, const char *key) {
  if (p == NULL || key == NULL) return 0;
  for (int32_t i = 0; i < p->prop_count; i++) {
    if (strcmp(p->props[i].key, key) == 0) {
      for (int32_t j = i + 1; j < p->prop_count; j++) p->props[j - 1] = p->props[j];
      p->prop_count--;
      return 1;
    }
  }
  return 0;
}

static JcProv *prov_of(int64_t o) {
  if (!o) jc_throw_null();
  JcProv *p = *(JcProv **)((char *)(intptr_t)o + 8);
  if (!p) jc_throw_null();
  return p;
}

static int64_t prov_alloc_class(const char *cls, const char *name, double version, const char *info) {
  jc_class *k = jc_class_for_name(cls);
  if (k == NULL) k = jc_class_for_name("java/security/Provider");
  jc_object *o = (jc_object *)jc_alloc(k);
  JcProv *p = (JcProv *)GC_MALLOC(sizeof(JcProv));
  memset(p, 0, sizeof *p);
  p->name = prov_strdup(name != NULL ? name : "JC");
  p->info = prov_strdup(info != NULL ? info : "");
  p->version = version;
  if ((double)(int)version == version) snprintf(p->version_str, sizeof p->version_str, "%d", (int)version);
  else snprintf(p->version_str, sizeof p->version_str, "%.2f", version);
  *(JcProv **)((char *)o + 8) = p;
  return (int64_t)(intptr_t)o;
}

static int64_t prov_alloc(const char *name, double version, const char *info) {
  return prov_alloc_class("java/security/Provider", name, version, info);
}

int64_t jc_provider_named(const char *name) {
  char info[160];
  snprintf(info, sizeof info, "jc %s security provider", name ? name : "JC");
  return prov_alloc(name, 21.0, info);
}

int64_t jc_provider_named_custom(const char *name, double version, const char *info) {
  return prov_alloc(name, version, info);
}

void jc_provider_init_obj(int64_t o, int64_t nameStr, int64_t versionBits, int64_t infoStr) {
  if (o == 0) jc_throw_null();
  if (nameStr == 0) jc_throw_null();
  char *name = jc_utf8(nameStr);
  char *info = infoStr != 0 ? jc_utf8(infoStr) : NULL;
  double version = 0.0;
  memcpy(&version, &versionBits, sizeof version);
  JcProv *p = (JcProv *)GC_MALLOC(sizeof(JcProv));
  memset(p, 0, sizeof *p);
  p->name = prov_strdup(name != NULL ? name : "");
  p->info = prov_strdup(info != NULL ? info : "");
  p->version = version;
  if ((double)(int)version == version) snprintf(p->version_str, sizeof p->version_str, "%d", (int)version);
  else snprintf(p->version_str, sizeof p->version_str, "%.2f", version);
  *(JcProv **)((char *)(intptr_t)o + 8) = p;
}

void jc_provider_init_obj_str(int64_t o, int64_t nameStr, int64_t versionStr, int64_t infoStr) {
  if (o == 0) jc_throw_null();
  if (nameStr == 0) jc_throw_null();
  char *name = jc_utf8(nameStr);
  char *version = versionStr != 0 ? jc_utf8(versionStr) : NULL;
  char *info = infoStr != 0 ? jc_utf8(infoStr) : NULL;
  double v = version != NULL ? strtod(version, NULL) : 0.0;
  int64_t bits;
  memcpy(&bits, &v, sizeof bits);
  jc_provider_init_obj(o, nameStr, bits, infoStr);
  JcProv *p = prov_of(o);
  if (version != NULL) snprintf(p->version_str, sizeof p->version_str, "%s", version);
}

int64_t jc_provider_getName(int64_t o) { return jc_cstr(prov_of(o)->name); }
int64_t jc_provider_getInfo(int64_t o) { return jc_cstr(prov_of(o)->info); }
int32_t jc_provider_getVersion(int64_t o) { return (int32_t)prov_of(o)->version; }
int64_t jc_provider_getVersionD(int64_t o) { double d = prov_of(o)->version; int64_t bits; memcpy(&bits, &d, 8); return bits; }
int64_t jc_provider_getVersionStr(int64_t o) { return jc_cstr(prov_of(o)->version_str); }
int64_t jc_provider_toString(int64_t o) {
  JcProv *p = prov_of(o);
  char buf[256];
  snprintf(buf, sizeof buf, "%s version %s", p->name, p->version_str);
  return jc_cstr(buf);
}
int32_t jc_provider_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (!a || !b) return 0;
  return strcmp(prov_of(a)->name, prov_of(b)->name) == 0;
}
int32_t jc_provider_hashCode(int64_t o) {
  const char *n = prov_of(o)->name;
  uint32_t h = 0;
  for (; *n; n++) h = h * 31 + (uint8_t)*n;
  return (int32_t)h;
}

/* ---------------------------------------------------------- service lookup */

static int eq_nocase(const char *a, const char *b) {
  if (a == NULL || b == NULL) return a == b;
  return strcasecmp(a, b) == 0;
}

static int hash_alg_name_supported(const char *alg) {
  if (alg == NULL) return 0;
  return eq_nocase(alg, "MD5") || eq_nocase(alg, "SHA") || eq_nocase(alg, "SHA-1") || eq_nocase(alg, "SHA1") ||
         eq_nocase(alg, "SHA-224") || eq_nocase(alg, "SHA224") ||
         eq_nocase(alg, "SHA-256") || eq_nocase(alg, "SHA256") ||
         eq_nocase(alg, "SHA-384") || eq_nocase(alg, "SHA384") ||
         eq_nocase(alg, "SHA-512") || eq_nocase(alg, "SHA512");
}

static int cipher_alg_supported(const char *alg) {
  if (alg == NULL || *alg == '\0') return 0;
  const char *slash = strchr(alg, '/');
  size_t n = slash ? (size_t)(slash - alg) : strlen(alg);
  if ((n == 3 && strncasecmp(alg, "AES", 3) == 0)) {
    if (slash == NULL) return 1;
    const char *mode = slash + 1;
    const char *slash2 = strchr(mode, '/');
    size_t ml = slash2 ? (size_t)(slash2 - mode) : strlen(mode);
    int mode_ok = (ml == 3 && strncasecmp(mode, "ECB", 3) == 0) ||
                  (ml == 3 && strncasecmp(mode, "CBC", 3) == 0) ||
                  (ml == 3 && strncasecmp(mode, "CTR", 3) == 0) ||
                  (ml == 3 && strncasecmp(mode, "GCM", 3) == 0);
    if (!mode_ok) return 0;
    if (slash2 == NULL) return 1;
    const char *pad = slash2 + 1;
    return eq_nocase(pad, "PKCS5Padding") || eq_nocase(pad, "NoPadding");
  }
  if (n == 3 && strncasecmp(alg, "RSA", 3) == 0) {
    if (slash == NULL) return 1;
    const char *mode = slash + 1;
    const char *slash2 = strchr(mode, '/');
    if (slash2 == NULL) return eq_nocase(mode, "ECB") || eq_nocase(mode, "NONE");
    size_t ml = (size_t)(slash2 - mode);
    if (!((ml == 3 && strncasecmp(mode, "ECB", 3) == 0) || (ml == 4 && strncasecmp(mode, "NONE", 4) == 0)))
      return 0;
    const char *pad = slash2 + 1;
    return eq_nocase(pad, "PKCS1Padding") || eq_nocase(pad, "NoPadding") ||
           strncasecmp(pad, "OAEP", 4) == 0;
  }
  return 0;
}

static int mac_alg_supported(const char *alg) {
  if (alg == NULL) return 0;
  if (strncasecmp(alg, "Hmac", 4) != 0 && strncasecmp(alg, "HMAC", 4) != 0) return 0;
  return hash_alg_name_supported(alg + 4);
}

static int signature_alg_supported(const char *provider, const char *alg) {
  if (alg == NULL) return 0;
  if (strcmp(provider, "SunEC") == 0) {
    return eq_nocase(alg, "SHA1withECDSA") || eq_nocase(alg, "SHA224withECDSA") ||
           eq_nocase(alg, "SHA256withECDSA") || eq_nocase(alg, "SHA384withECDSA") ||
           eq_nocase(alg, "SHA512withECDSA");
  }
  if (strcmp(provider, "SunRsaSign") == 0) {
    for (const char *q = alg; *q; q++)
      if ((q[0] == 'P' || q[0] == 'p') && (q[1] == 'S' || q[1] == 's') &&
          (q[2] == 'S' || q[2] == 's')) return 1;
    return eq_nocase(alg, "MD5withRSA") || eq_nocase(alg, "SHA1withRSA") ||
           eq_nocase(alg, "SHA224withRSA") || eq_nocase(alg, "SHA256withRSA") ||
           eq_nocase(alg, "SHA384withRSA") || eq_nocase(alg, "SHA512withRSA") ||
           eq_nocase(alg, "RSASSA-PSS") || eq_nocase(alg, "SHA256withRSA/PSS") ||
           eq_nocase(alg, "SHA384withRSA/PSS") || eq_nocase(alg, "SHA512withRSA/PSS");
  }
  return 0;
}

/* Return the configured class name for a provider service, or NULL. */
static const char *provider_service_lookup(JcProv *p, const char *type, const char *alg) {
  if (p == NULL || type == NULL || alg == NULL) return NULL;
  char key[256];
  snprintf(key, sizeof key, "%s.%s", type, alg);
  const char *v = prov_prop_get(p, key);
  if (v != NULL && *v != '\0') return v;
  /* Providers often register the base transformation (Cipher.AES) while the
     lookup passes the full transformation (Cipher.AES/CBC/PKCS5Padding). */
  const char *slash = strchr(alg, '/');
  if (slash != NULL) {
    size_t tl = strlen(type), al = (size_t)(slash - alg);
    if (tl + 1 + al < sizeof key) {
      memcpy(key, type, tl);
      key[tl] = '.';
      memcpy(key + tl + 1, alg, al);
      key[tl + 1 + al] = 0;
      v = prov_prop_get(p, key);
      if (v != NULL && *v != '\0') return v;
    }
  }
  const char *name = p->name;
  if (eq_nocase(type, "MessageDigest")) {
    if (strcmp(name, "SUN") == 0 && hash_alg_name_supported(alg)) return "jc.CryptoProvider";
  } else if (eq_nocase(type, "Mac")) {
    if (strcmp(name, "SunJCE") == 0 && mac_alg_supported(alg)) return "jc.CryptoProvider";
  } else if (eq_nocase(type, "SecureRandom")) {
    if (strcmp(name, "SUN") == 0 && (eq_nocase(alg, "SHA1PRNG") || eq_nocase(alg, "DRBG") || eq_nocase(alg, "NativePRNG")))
      return "jc.CryptoProvider";
  } else if (eq_nocase(type, "Cipher")) {
    if (strcmp(name, "SunJCE") == 0 && cipher_alg_supported(alg)) return "jc.CryptoProvider";
  } else if (eq_nocase(type, "KeyGenerator")) {
    if (strcmp(name, "SunJCE") == 0 &&
        (eq_nocase(alg, "AES") || (strncasecmp(alg, "Hmac", 4) == 0 && hash_alg_name_supported(alg + 4))))
      return "jc.CryptoProvider";
  } else if (eq_nocase(type, "KeyPairGenerator") || eq_nocase(type, "KeyFactory")) {
    if (strcmp(name, "SunRsaSign") == 0 && eq_nocase(alg, "RSA")) return "jc.CryptoProvider";
    if (strcmp(name, "SunEC") == 0 && (eq_nocase(alg, "EC") || eq_nocase(alg, "ECDH"))) return "jc.CryptoProvider";
  } else if (eq_nocase(type, "Signature")) {
    if (signature_alg_supported(name, alg)) return "jc.CryptoProvider";
  } else if (eq_nocase(type, "KeyStore")) {
    if (strcmp(name, "SUN") == 0 && (eq_nocase(alg, "JKS") || eq_nocase(alg, "PKCS12")))
      return "jc.CryptoProvider";
  } else if (eq_nocase(type, "CertificateFactory")) {
    if (strcmp(name, "SUN") == 0 && (eq_nocase(alg, "X.509") || eq_nocase(alg, "X509"))) return "jc.CryptoProvider";
  } else if (eq_nocase(type, "AlgorithmParameters")) {
    if (strcmp(name, "SunJCE") == 0 && (eq_nocase(alg, "AES") || eq_nocase(alg, "PSS") || eq_nocase(alg, "EC")))
      return "jc.CryptoProvider";
  } else if (eq_nocase(type, "KeyManagerFactory")) {
    if (strcmp(name, "SunJSSE") == 0 && (eq_nocase(alg, "PKIX") || eq_nocase(alg, "SunX509")))
      return "jc.CryptoProvider";
  } else if (eq_nocase(type, "TrustManagerFactory")) {
    if (strcmp(name, "SunJSSE") == 0 && (eq_nocase(alg, "PKIX") || eq_nocase(alg, "SunX509")))
      return "jc.CryptoProvider";
  } else if (eq_nocase(type, "SSLContext")) {
    if (strcmp(name, "SunJSSE") == 0 && (eq_nocase(alg, "TLS") || eq_nocase(alg, "TLSv1.3") ||
        eq_nocase(alg, "TLSv1.2") || eq_nocase(alg, "Default")))
      return "jc.CryptoProvider";
  }
  return NULL;
}

int64_t jc_provider_getService(int64_t o, int64_t typeStr, int64_t algStr) {
  JcProv *p = prov_of(o);
  if (typeStr == 0 || algStr == 0) jc_throw_null();
  char *type = jc_utf8(typeStr), *alg = jc_utf8(algStr);
  if (type == NULL || alg == NULL) jc_throw_null();
  const char *cls = provider_service_lookup(p, type, alg);
  if (cls == NULL) return 0;
  jc_object *ob = (jc_object *)jc_alloc(jc_class_for_name("java/security/Provider$Service"));
  *(int64_t *)((char *)ob + 8) = o;
  *(int64_t *)((char *)ob + 16) = typeStr;
  *(int64_t *)((char *)ob + 24) = algStr;
  return (int64_t)(intptr_t)ob;
}

int64_t jc_provider_service_getType(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_provider_service_getAlgorithm(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 24); }
int64_t jc_provider_service_getProvider(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_provider_service_getClassName(int64_t o) {
  if (!o) jc_throw_null();
  int64_t provObj = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t typeStr = *(int64_t *)((char *)(intptr_t)o + 16);
  int64_t algStr = *(int64_t *)((char *)(intptr_t)o + 24);
  const char *cls = provider_service_lookup(prov_of(provObj), jc_utf8(typeStr), jc_utf8(algStr));
  return jc_cstr(cls != NULL ? cls : "jc.CryptoProvider");
}
int64_t jc_provider_service_newInstance(int64_t o, int64_t arg) { (void)o; (void)arg; return 0; }
int32_t jc_provider_service_supportsParameter(int64_t o, int64_t arg) { (void)o; (void)arg; return 1; }
int64_t jc_provider_service_toString(int64_t o) {
  if (!o) jc_throw_null();
  int64_t provObj = *(int64_t *)((char *)(intptr_t)o + 8);
  int64_t typeStr = *(int64_t *)((char *)(intptr_t)o + 16);
  int64_t algStr = *(int64_t *)((char *)(intptr_t)o + 24);
  const char *cls = provider_service_lookup(prov_of(provObj), jc_utf8(typeStr), jc_utf8(algStr));
  char buf[256];
  snprintf(buf, sizeof buf, "%s.%s -> %s", jc_utf8(typeStr), jc_utf8(algStr),
           cls != NULL ? cls : "jc.CryptoProvider");
  return jc_cstr(buf);
}

int64_t jc_provider_getProperty(int64_t o, int64_t keyStr) {
  JcProv *p = prov_of(o);
  if (keyStr == 0) jc_throw_null();
  char *key = jc_utf8(keyStr);
  if (key == NULL) jc_throw_null();
  const char *v = prov_prop_get(p, key);
  if (v != NULL) return jc_cstr(v);
  char *dot = strchr(key, '.');
  if (dot != NULL) {
    *dot = '\0';
    const char *cls = provider_service_lookup(p, key, dot + 1);
    if (cls != NULL) return jc_cstr(cls);
  }
  return 0;
}

int64_t jc_provider_put(int64_t o, int64_t keyStr, int64_t valueStr) {
  JcProv *p = prov_of(o);
  if (keyStr == 0 || valueStr == 0) jc_throw_null();
  char *key = jc_utf8(keyStr);
  char *value = jc_utf8(valueStr);
  if (key == NULL || value == NULL) jc_throw_null();
  const char *old = prov_prop_get(p, key);
  int64_t oldObj = old != NULL ? jc_cstr(old) : 0;
  prov_prop_set(p, key, value);
  return oldObj;
}

int64_t jc_provider_getPropObj(int64_t o, int64_t keyStr) {
  JcProv *p = prov_of(o);
  if (keyStr == 0) jc_throw_null();
  char *key = jc_utf8(keyStr);
  const char *v = prov_prop_get(p, key);
  return v != NULL ? jc_cstr(v) : 0;
}

int64_t jc_provider_removeProp(int64_t o, int64_t keyStr) {
  JcProv *p = prov_of(o);
  if (keyStr == 0) jc_throw_null();
  char *key = jc_utf8(keyStr);
  const char *old = prov_prop_get(p, key);
  int64_t oldObj = old != NULL ? jc_cstr(old) : 0;
  prov_prop_remove(p, key);
  return oldObj;
}

void jc_provider_clear(int64_t o) {
  JcProv *p = prov_of(o);
  p->prop_count = 0;
}

/* --------------------------------------------------------- registry config */

static void provider_append_obj(int64_t obj) {
  if (obj == 0 || g_provider_count >= 128) return;
  JcProv *p = prov_of(obj);
  for (int32_t i = 0; i < g_provider_count; i++) {
    if (strcmp(prov_of(g_providers[i])->name, p->name) == 0) return;
  }
  g_providers[g_provider_count++] = obj;
}

static void provider_append_name(const char *name) {
  if (name == NULL || *name == '\0') return;
  while (*name == ' ' || *name == '\t') name++;
  if (*name == '\0') return;
  int64_t obj;
  if (strcmp(name, "SunPKCS11") == 0)
    obj = prov_alloc_class("sun/security/pkcs11/SunPKCS11", "SunPKCS11", 21.0,
                           "Unconfigured and unusable PKCS11 provider");
  else
    obj = jc_provider_named(name);
  provider_append_obj(obj);
}

static void provider_insert_before(const char *name, const char *before) {
  if (name == NULL || *name == '\0' || g_provider_count >= 128) return;
  for (int32_t i = 0; i < g_provider_count; i++)
    if (strcmp(prov_of(g_providers[i])->name, name) == 0) return;
  int32_t at = g_provider_count;
  for (int32_t i = 0; i < g_provider_count; i++) {
    if (strcmp(prov_of(g_providers[i])->name, before) == 0) { at = i; break; }
  }
  for (int32_t i = g_provider_count; i > at; i--) g_providers[i] = g_providers[i - 1];
  g_providers[at] = jc_provider_named(name);
  g_provider_count++;
}

static void ensure_providers(void) {
  if (g_provider_count >= 0) return;
  g_provider_count = 0;
  for (int n = 1; n <= 64; n++) {
    char key[48];
    snprintf(key, sizeof key, "security.provider.%d", n);
    JcSecOverride *ov = sec_override_find(key);
    const char *v = ov != NULL ? jc_utf8(ov->value) : jc_security_builtin_prop_get(key);
    if (v != NULL && *v != '\0') provider_append_name(v);
  }
#if defined(__APPLE__)
  provider_insert_before("Apple", "SunPKCS11");
#elif defined(_WIN32)
  provider_insert_before("SunMSCAPI", "SunPKCS11");
#endif
  if (g_provider_count == 0) {
    static const char *fallback[] = {"SUN", "SunRsaSign", "SunEC", "SunJSSE", "SunJCE"};
    for (size_t i = 0; i < sizeof fallback / sizeof fallback[0]; i++) provider_append_name(fallback[i]);
  }
}

int64_t jc_security_getProviders(void) {
  ensure_providers();
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/security/Provider;"), g_provider_count, 8);
  for (int32_t i = 0; i < g_provider_count; i++)
    *(int64_t *)(a->data + (size_t)i * 8) = g_providers[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_security_getProvider(int64_t nameStr) {
  if (nameStr == 0) return 0;
  char *name = jc_utf8(nameStr);
  if (name == NULL) return 0;
  ensure_providers();
  for (int32_t i = 0; i < g_provider_count; i++) {
    JcProv *p = prov_of(g_providers[i]);
    if (strcmp(name, p->name) == 0) return g_providers[i];
  }
  return 0;
}

static int filter_type_known(const char *type) {
  static const char *types[] = {
      "MessageDigest", "Mac", "SecureRandom", "Cipher", "KeyGenerator",
      "KeyPairGenerator", "KeyFactory", "Signature", "KeyStore",
      "CertificateFactory", "AlgorithmParameters", "TrustManagerFactory",
      "SSLContext", "KeyManagerFactory", "Policy", "Configuration",
      "SaslClientFactory", "SaslServerFactory", "CertStore", "CertPathBuilder",
      "CertPathValidator", "KeyAgreement", "SecretKeyFactory", "Provider"};
  for (size_t i = 0; i < sizeof types / sizeof types[0]; i++)
    if (strcasecmp(type, types[i]) == 0) return 1;
  return 0;
}

int64_t jc_security_getProviders_filter(int64_t filterStr) {
  if (filterStr == 0) jc_throw_null();
  char *filter = jc_utf8(filterStr);
  if (filter == NULL) jc_throw_null();
  char *dot = strchr(filter, '.');
  if (filter[0] == '\0' || (dot != NULL && dot[1] == '\0') ||
      (dot == NULL && !filter_type_known(filter))) {
    jc_throw_sec("java/security/InvalidParameterException", "Invalid filter");
  }
  char type[64], alg[192];
  if (dot != NULL) {
    size_t tl = (size_t)(dot - filter);
    if (tl >= sizeof type) jc_throw_sec("java/security/InvalidParameterException", "Invalid filter");
    memcpy(type, filter, tl); type[tl] = 0;
    snprintf(alg, sizeof alg, "%s", dot + 1);
    if (!filter_type_known(type)) jc_throw_sec("java/security/InvalidParameterException", "Invalid filter");
  } else {
    snprintf(type, sizeof type, "%s", filter);
    alg[0] = 0;
  }
  ensure_providers();
  int64_t match[128];
  int32_t n = 0;
  for (int32_t i = 0; i < g_provider_count && n < 128; i++) {
    JcProv *p = prov_of(g_providers[i]);
    if (alg[0] != '\0') {
      if (provider_service_lookup(p, type, alg) != NULL) match[n++] = g_providers[i];
    } else {
      int found = 0;
      for (int32_t j = 0; j < p->prop_count && !found; j++) {
        const char *k = p->props[j].key;
        size_t tl = strlen(type);
        if (strncasecmp(k, type, tl) == 0 && k[tl] == '.') found = 1;
      }
      if (!found) {
        static const char *known[] = {"MD5", "SHA-1", "SHA-256", "SHA-384", "SHA-512",
            "AES", "RSA", "EC", "HmacSHA1", "HmacSHA256", "JKS", "PKCS12", "X.509",
            "SHA1PRNG", "DRBG", "PKIX", "SunX509", "TLS"};
        for (size_t j = 0; j < sizeof known / sizeof known[0] && !found; j++)
          if (provider_service_lookup(p, type, known[j]) != NULL) found = 1;
      }
      if (found) match[n++] = g_providers[i];
    }
  }
  if (n == 0) return 0;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/security/Provider;"), n, 8);
  for (int32_t i = 0; i < n; i++) *(int64_t *)(a->data + (size_t)i * 8) = match[i];
  return (int64_t)(intptr_t)a;
}

int64_t jc_security_getAlgorithms(int64_t serviceStr) {
  if (serviceStr == 0) jc_throw_null();
  char *svc = jc_utf8(serviceStr);
  jc_object *set = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashSet"));
  int64_t sid = (int64_t)(intptr_t)set; jc_hashset_init(sid);
  if (!svc) return sid;
  const char *algs[8]; int n = 0;
  if (strcasecmp(svc, "MessageDigest") == 0) { algs[n++]="MD5";algs[n++]="SHA-1";algs[n++]="SHA-256";algs[n++]="SHA-384";algs[n++]="SHA-512"; }
  else if (strcasecmp(svc, "Cipher") == 0) { algs[n++]="AES/CBC/PKCS5Padding";algs[n++]="AES/ECB/PKCS5Padding";algs[n++]="AES/GCM/NoPadding";algs[n++]="AES/CTR/NoPadding";algs[n++]="RSA/ECB/PKCS1Padding";algs[n++]="RSA/ECB/OAEPWithSHA-1AndMGF1Padding"; }
  else if (strcasecmp(svc, "Signature") == 0) { algs[n++]="SHA1withRSA";algs[n++]="SHA256withRSA";algs[n++]="SHA384withRSA";algs[n++]="SHA512withRSA";algs[n++]="SHA256withECDSA";algs[n++]="SHA384withECDSA"; }
  else if (strcasecmp(svc, "Mac") == 0) { algs[n++]="HmacSHA1";algs[n++]="HmacSHA256";algs[n++]="HmacSHA384";algs[n++]="HmacSHA512"; }
  else if (strcasecmp(svc, "KeyStore") == 0) { algs[n++]="JKS";algs[n++]="PKCS12"; }
  else if (strcasecmp(svc, "KeyPairGenerator") == 0 || strcasecmp(svc, "KeyFactory") == 0) { algs[n++]="RSA";algs[n++]="EC"; }
  else if (strcasecmp(svc, "KeyGenerator") == 0) { algs[n++]="AES";algs[n++]="HmacSHA256"; }
  for (int i = 0; i < n; i++) jc_set_add(sid, jc_cstr(algs[i]));
  return sid;
}

int64_t jc_security_getProperty(int64_t key) {
  if (!key) jc_throw_null();
  char *k = jc_utf8(key);
  if (!k) return 0;
  JcSecOverride *ov = sec_override_find(k);
  if (ov != NULL) return ov->value;
  const char *v = jc_security_builtin_prop_get(k);
  return v != NULL ? jc_cstr(v) : 0;
}

void jc_security_setProperty(int64_t key, int64_t value) {
  if (!key || !value) jc_throw_null();
  char *k = jc_utf8(key);
  if (k == NULL) jc_throw_null();
  JcSecOverride *ov = sec_override_find(k);
  if (ov != NULL) {
    ov->value = value;
  } else {
    if (g_sec_override_count == g_sec_override_cap) {
      int32_t cap = g_sec_override_cap > 0 ? g_sec_override_cap * 2 : 8;
      JcSecOverride *grown = (JcSecOverride *)GC_MALLOC(sizeof(JcSecOverride) * (size_t)cap);
      if (g_sec_override_count > 0)
        memcpy(grown, g_sec_overrides, sizeof(JcSecOverride) * (size_t)g_sec_override_count);
      g_sec_overrides = grown;
      g_sec_override_cap = cap;
    }
    size_t n = strlen(k) + 1;
    char *kcopy = (char *)GC_MALLOC(n);
    memcpy(kcopy, k, n);
    g_sec_overrides[g_sec_override_count].key = kcopy;
    g_sec_overrides[g_sec_override_count].value = value;
    g_sec_override_count++;
  }
  if (strncmp(k, "security.provider.", 18) == 0) g_provider_count = -1;
}

int32_t jc_provider_isRegistered(int64_t o) {
  JcProv *p = prov_of(o);
  ensure_providers();
  for (int32_t i = 0; i < g_provider_count; i++)
    if (strcmp(prov_of(g_providers[i])->name, p->name) == 0) return 1;
  return 0;
}

int32_t jc_security_addProvider(int64_t prov) {
  if (prov == 0) jc_throw_null();
  JcProv *p = prov_of(prov);
  ensure_providers();
  for (int32_t i = 0; i < g_provider_count; i++)
    if (strcmp(prov_of(g_providers[i])->name, p->name) == 0) return -1;
  if (g_provider_count >= 128) return -1;
  g_providers[g_provider_count++] = prov;
  return g_provider_count;
}

int32_t jc_security_insertProviderAt(int64_t prov, int32_t position) {
  if (prov == 0) jc_throw_null();
  JcProv *p = prov_of(prov);
  ensure_providers();
  for (int32_t i = 0; i < g_provider_count; i++)
    if (strcmp(prov_of(g_providers[i])->name, p->name) == 0) return -1;
  if (g_provider_count >= 128) return -1;
  int32_t at;
  if (position < 1 || position > g_provider_count) at = g_provider_count;
  else at = position - 1;
  for (int32_t i = g_provider_count; i > at; i--) g_providers[i] = g_providers[i - 1];
  g_providers[at] = prov;
  g_provider_count++;
  return at + 1;
}

void jc_security_removeProvider(int64_t nameStr) {
  if (nameStr == 0) return;
  char *name = jc_utf8(nameStr);
  if (name == NULL) return;
  ensure_providers();
  for (int32_t i = 0; i < g_provider_count; i++) {
    if (strcmp(prov_of(g_providers[i])->name, name) == 0) {
      for (int32_t j = i + 1; j < g_provider_count; j++) g_providers[j - 1] = g_providers[j];
      g_provider_count--;
      return;
    }
  }
}

int64_t jc_provider_getServices(int64_t o) {
  JcProv *p = prov_of(o);
  jc_object *set = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashSet"));
  int64_t sid = (int64_t)(intptr_t)set; jc_hashset_init(sid);
  struct { const char *type; const char *alg; } svcs[64]; int n = 0;
  for (int32_t i = 0; i < p->prop_count && n < 64; i++) {
    const char *key = p->props[i].key;
    const char *dot = strchr(key, '.');
    if (dot == NULL || dot == key || dot[1] == '\0') continue;
    char type[64], alg[128];
    size_t tl = (size_t)(dot - key);
    if (tl >= sizeof type) continue;
    memcpy(type, key, tl); type[tl] = 0;
    snprintf(alg, sizeof alg, "%s", dot + 1);
    char *tcopy = prov_strdup(type), *acopy = prov_strdup(alg);
    int64_t svc = jc_provider_getService(o, jc_cstr(tcopy), jc_cstr(acopy));
    if (svc != 0) jc_set_add(sid, svc);
  }
  if (strcmp(p->name, "SUN") == 0) {
    const char *digs[] = {"MD5", "SHA-1", "SHA-224", "SHA-256", "SHA-384", "SHA-512"};
    for (int i = 0; i < 6 && n < 64; i++) { svcs[n].type = "MessageDigest"; svcs[n].alg = digs[i]; n++; }
    if (n < 64) { svcs[n].type = "SecureRandom"; svcs[n].alg = "SHA1PRNG"; n++; }
    if (n < 62) { svcs[n].type = "KeyStore"; svcs[n].alg = "JKS"; n++; svcs[n].type = "KeyStore"; svcs[n].alg = "PKCS12"; n++; svcs[n].type = "CertificateFactory"; svcs[n].alg = "X.509"; n++; }
  } else if (strcmp(p->name, "SunJCE") == 0) {
    const char *ciphers[] = {"AES/CBC/PKCS5Padding", "AES/ECB/PKCS5Padding", "AES/CTR/NoPadding", "AES/GCM/NoPadding", "RSA/ECB/PKCS1Padding", "RSA/ECB/OAEPWithSHA-1AndMGF1Padding"};
    for (int i = 0; i < 6 && n < 64; i++) { svcs[n].type = "Cipher"; svcs[n].alg = ciphers[i]; n++; }
    const char *macs[] = {"HmacSHA1", "HmacSHA256", "HmacSHA384", "HmacSHA512"};
    for (int i = 0; i < 4 && n < 64; i++) { svcs[n].type = "Mac"; svcs[n].alg = macs[i]; n++; }
    if (n < 64) { svcs[n].type = "KeyGenerator"; svcs[n].alg = "AES"; n++; }
  } else if (strcmp(p->name, "SunRsaSign") == 0) {
    const char *sigs[] = {"MD5withRSA", "SHA1withRSA", "SHA256withRSA", "SHA384withRSA", "SHA512withRSA"};
    for (int i = 0; i < 5 && n < 64; i++) { svcs[n].type = "Signature"; svcs[n].alg = sigs[i]; n++; }
    if (n < 63) { svcs[n].type = "KeyPairGenerator"; svcs[n].alg = "RSA"; n++; svcs[n].type = "KeyFactory"; svcs[n].alg = "RSA"; n++; }
  } else if (strcmp(p->name, "SunEC") == 0) {
    const char *sigs[] = {"SHA1withECDSA", "SHA256withECDSA", "SHA384withECDSA", "SHA512withECDSA"};
    for (int i = 0; i < 4 && n < 64; i++) { svcs[n].type = "Signature"; svcs[n].alg = sigs[i]; n++; }
    if (n < 62) { svcs[n].type = "KeyPairGenerator"; svcs[n].alg = "EC"; n++; svcs[n].type = "KeyFactory"; svcs[n].alg = "EC"; n++; }
  } else if (strcmp(p->name, "SunJSSE") == 0) {
    if (n < 64) { svcs[n].type = "TrustManagerFactory"; svcs[n].alg = "PKIX"; n++; }
    if (n < 64) { svcs[n].type = "TrustManagerFactory"; svcs[n].alg = "SunX509"; n++; }
  }
  for (int i = 0; i < n; i++) {
    int64_t svc = jc_provider_getService(o, jc_cstr(svcs[i].type), jc_cstr(svcs[i].alg));
    if (svc) jc_set_add(sid, svc);
  }
  return sid;
}

/* Validate the provider argument of *Service.getInstance(alg, provider).
 * Returns the resolved provider object/name; throws JDK-compatible errors. */
int64_t jc_security_validate_provider(int64_t providerArg, const char *type, const char *alg,
                                      int64_t *nameOut) {
  if (providerArg == 0) {
    jc_throw_sec("java/lang/IllegalArgumentException", "missing provider");
    return 0;
  }
  int64_t provObj = providerArg;
  jc_class *k = jc_class_of(providerArg);
  const char *kname = (k != NULL && k->name != NULL) ? k->name : "";
  if (strcmp(kname, "java/lang/String") == 0) {
    char *name = jc_utf8(providerArg);
    if (name == NULL || name[0] == '\0') {
      jc_throw_sec("java/lang/IllegalArgumentException", "missing provider");
      return 0;
    }
    provObj = jc_security_getProvider(providerArg);
    if (provObj == 0) {
      char msg[256];
      snprintf(msg, sizeof msg, "no such provider: %s", name);
      jc_throw_sec("java/security/NoSuchProviderException", msg);
      return 0;
    }
  } else {
    /* Provider object (possibly a user subclass). prov_of validates state. */
    prov_of(provObj);
  }
  JcProv *p = prov_of(provObj);
  const char *cls = provider_service_lookup(p, type, alg);
  if (cls == NULL) {
    char msg[384];
    snprintf(msg, sizeof msg, "no such algorithm: %s for provider %s", alg != NULL ? alg : "", p->name);
    jc_throw_sec("java/security/NoSuchAlgorithmException", msg);
    return 0;
  }
  if (nameOut != NULL) *nameOut = provObj;
  return provObj;
}

/* Used by the host-backed SunPKCS11 provider to update its identity after
   configure() succeeds. */
void jc_provider_set_identity(int64_t o, const char *name, const char *info, double version) {
  JcProv *p = prov_of(o);
  if (name != NULL && *name != '\0') p->name = prov_strdup(name);
  if (info != NULL) p->info = prov_strdup(info);
  p->version = version;
  if ((double)(int)version == version) snprintf(p->version_str, sizeof p->version_str, "%d", (int)version);
  else snprintf(p->version_str, sizeof p->version_str, "%.2f", version);
}
