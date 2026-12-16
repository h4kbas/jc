/* java.security.Security / Provider implementations. */
#include "jc_crypto_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct { char name[32]; } JcProv;
static const char *PROVIDER_NAMES[] = {
  "SUN", "SunRsaSign", "SunEC", "SunJSSE", "SunJCE", "SunJGSS",
  "SunSASL", "XMLDSig", "SunPCSC", "JdkLDAP", "JdkSASL",
#if defined(__APPLE__)
  "Apple",
#elif defined(_WIN32)
  "SunMSCAPI",
#endif
  "SunPKCS11"
};
static JcProv *prov_of(int64_t o) { if (!o) jc_throw_null(); JcProv *p = *(JcProv **)((char *)(intptr_t)o + 8); if (!p) jc_throw_null(); return p; }
int64_t jc_provider_named(const char *name) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/Provider"));
  JcProv *p = (JcProv *)GC_MALLOC(sizeof(JcProv)); memset(p, 0, sizeof *p); snprintf(p->name, sizeof p->name, "%s", name ? name : "JC");
  *(JcProv **)((char *)o + 8) = p; return (int64_t)(intptr_t)o;
}
int64_t jc_provider_getName(int64_t o) { return jc_cstr(prov_of(o)->name); }
int64_t jc_provider_getInfo(int64_t o) { char buf[160]; snprintf(buf, sizeof buf, "jc %s security provider", prov_of(o)->name); return jc_cstr(buf); }
int32_t jc_provider_getVersion(int64_t o) { (void)o; return 21; }
int64_t jc_provider_getVersionD(int64_t o) { (void)o; double d = 21.0; int64_t bits; memcpy(&bits, &d, 8); return bits; }
int64_t jc_provider_getVersionStr(int64_t o) { (void)o; return jc_cstr("21"); }
int64_t jc_provider_toString(int64_t o) { char buf[96]; snprintf(buf, sizeof buf, "%s version 21", prov_of(o)->name); return jc_cstr(buf); }
int32_t jc_provider_equals(int64_t a, int64_t b) { if (a == b) return 1; if (!a || !b) return 0; return strcmp(prov_of(a)->name, prov_of(b)->name) == 0; }
int32_t jc_provider_hashCode(int64_t o) { const char *n = prov_of(o)->name; uint32_t h = 0; for (; *n; n++) h = h * 31 + (uint8_t)*n; return (int32_t)h; }
int64_t jc_provider_getService(int64_t o, int64_t typeStr, int64_t algStr) {
  JcProv *p = prov_of(o); char *type = jc_utf8(typeStr), *alg = jc_utf8(algStr);
  if (!type || !alg) return 0; int ok = 1;
  if (strcasecmp(type, "Cipher") == 0) { if (strcasecmp(p->name, "SunJCE") != 0) ok = 0; }
  else if (strcasecmp(type, "Signature") == 0) {
    if (strstr(alg, "RSA") && strcasecmp(p->name, "SunRsaSign") != 0) ok = 0;
    if (strstr(alg, "ECDSA") && strcasecmp(p->name, "SunEC") != 0) ok = 0;
  } else if (strcasecmp(type, "MessageDigest") == 0 || strcasecmp(type, "SecureRandom") == 0 ||
             strcasecmp(type, "KeyStore") == 0 || strcasecmp(type, "CertificateFactory") == 0) {
    if (strcasecmp(p->name, "SUN") != 0) ok = 0;
  } else if (strcasecmp(type, "KeyPairGenerator") == 0 || strcasecmp(type, "KeyFactory") == 0) {
    if (strcasecmp(alg, "RSA") == 0 && strcasecmp(p->name, "SunRsaSign") != 0) ok = 0;
    if (strcasecmp(alg, "EC") == 0 && strcasecmp(p->name, "SunEC") != 0) ok = 0;
  } else if (strcasecmp(type, "Mac") == 0 || strcasecmp(type, "KeyGenerator") == 0) {
    if (strcasecmp(p->name, "SunJCE") != 0) ok = 0;
  }
  if (!ok) return 0;
  jc_object *ob = (jc_object *)jc_alloc(jc_class_for_name("java/security/Provider$Service"));
  *(int64_t *)((char *)ob + 8) = o; *(int64_t *)((char *)ob + 16) = jc_cstr(type); *(int64_t *)((char *)ob + 24) = jc_cstr(alg);
  return (int64_t)(intptr_t)ob;
}
int64_t jc_provider_service_getType(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_provider_service_getAlgorithm(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 24); }
int64_t jc_provider_service_getProvider(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_provider_service_getClassName(int64_t o) { (void)o; return jc_cstr("jc.CryptoProvider"); }
int64_t jc_provider_service_newInstance(int64_t o, int64_t arg) { (void)o; (void)arg; return 0; }
int32_t jc_provider_service_supportsParameter(int64_t o, int64_t arg) { (void)o; (void)arg; return 1; }
int64_t jc_provider_service_toString(int64_t o) {
  char buf[128]; char *t = jc_utf8(jc_provider_service_getType(o)); char *a = jc_utf8(jc_provider_service_getAlgorithm(o));
  snprintf(buf, sizeof buf, "%s.%s -> jc.CryptoProvider", t ? t : "", a ? a : ""); return jc_cstr(buf);
}
static const char *provider_for_service(const char *type, const char *alg) {
  if (strcasecmp(type, "MessageDigest") == 0 || strcasecmp(type, "SecureRandom") == 0 ||
      strcasecmp(type, "KeyStore") == 0 || strcasecmp(type, "CertificateFactory") == 0) return "SUN";
  if (strcasecmp(type, "Cipher") == 0 || strcasecmp(type, "Mac") == 0 || strcasecmp(type, "KeyGenerator") == 0) return "SunJCE";
  if (strcasecmp(type, "Signature") == 0 || strcasecmp(type, "KeyPairGenerator") == 0 || strcasecmp(type, "KeyFactory") == 0) {
    if (alg && strstr(alg, "ECDSA")) return "SunEC";
    if (alg && (strcasecmp(alg, "EC") == 0 || strcasecmp(alg, "ECDH") == 0)) return "SunEC";
    return "SunRsaSign";
  }
  if (strcasecmp(type, "KeyAgreement") == 0) return "SunEC";
  if (strcasecmp(type, "AlgorithmParameters") == 0) return "SunJCE";
  return "SUN";
}
int64_t jc_security_getProviders(void) {
  int n = (int)(sizeof PROVIDER_NAMES / sizeof PROVIDER_NAMES[0]);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/security/Provider;"), n, 8);
  for (int i = 0; i < n; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_provider_named(PROVIDER_NAMES[i]);
  return (int64_t)(intptr_t)a;
}
int64_t jc_security_getProvider(int64_t nameStr) {
  char *name = jc_utf8(nameStr); if (!name) return 0;
  for (size_t i = 0; i < sizeof PROVIDER_NAMES / sizeof PROVIDER_NAMES[0]; i++)
    if (strcasecmp(name, PROVIDER_NAMES[i]) == 0) return jc_provider_named(PROVIDER_NAMES[i]);
  return 0;
}
int64_t jc_security_getProviders_filter(int64_t filterStr) {
  char *filter = jc_utf8(filterStr); if (!filter) return jc_security_getProviders();
  char *dot = strchr(filter, '.'); char type[64], alg[128];
  if (dot) { size_t tl = (size_t)(dot - filter); if (tl > 63) tl = 63; memcpy(type, filter, tl); type[tl] = 0; snprintf(alg, sizeof alg, "%s", dot + 1); }
  else { snprintf(type, sizeof type, "%s", filter); alg[0] = 0; }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/security/Provider;"), 1, 8);
  *(int64_t *)a->data = jc_provider_named(provider_for_service(type, alg)); return (int64_t)(intptr_t)a;
}
int64_t jc_security_getAlgorithms(int64_t serviceStr) {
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
int64_t jc_security_getProperty(int64_t key) { (void)key; return 0; }
int64_t jc_provider_getProperty(int64_t o, int64_t key) { (void)o; (void)key; return 0; }
int64_t jc_security_addProvider(int64_t prov) { return (int32_t)prov; }
int32_t jc_provider_isRegistered(int64_t o) { (void)o; return 1; }

int64_t jc_provider_getServices(int64_t o) {
  JcProv *p = prov_of(o);
  jc_object *set = (jc_object *)jc_alloc(jc_class_for_name("java/util/HashSet"));
  int64_t sid = (int64_t)(intptr_t)set; jc_hashset_init(sid);
  struct { const char *type; const char *alg; } svcs[32]; int n = 0;
  if (strcmp(p->name, "SUN") == 0) {
    const char *digs[] = {"MD5", "SHA-1", "SHA-224", "SHA-256", "SHA-384", "SHA-512"};
    for (int i = 0; i < 6; i++) { svcs[n].type = "MessageDigest"; svcs[n].alg = digs[i]; n++; }
    svcs[n].type = "SecureRandom"; svcs[n].alg = "SHA1PRNG"; n++;
    svcs[n].type = "KeyStore"; svcs[n].alg = "JKS"; n++;
    svcs[n].type = "KeyStore"; svcs[n].alg = "PKCS12"; n++;
    svcs[n].type = "CertificateFactory"; svcs[n].alg = "X.509"; n++;
  } else if (strcmp(p->name, "SunJCE") == 0) {
    const char *ciphers[] = {"AES/CBC/PKCS5Padding", "AES/ECB/PKCS5Padding", "AES/CTR/NoPadding", "AES/GCM/NoPadding", "RSA/ECB/PKCS1Padding", "RSA/ECB/OAEPWithSHA-1AndMGF1Padding"};
    for (int i = 0; i < 6; i++) { svcs[n].type = "Cipher"; svcs[n].alg = ciphers[i]; n++; }
    const char *macs[] = {"HmacSHA1", "HmacSHA256", "HmacSHA384", "HmacSHA512"};
    for (int i = 0; i < 4; i++) { svcs[n].type = "Mac"; svcs[n].alg = macs[i]; n++; }
    svcs[n].type = "KeyGenerator"; svcs[n].alg = "AES"; n++;
  } else if (strcmp(p->name, "SunRsaSign") == 0) {
    const char *sigs[] = {"MD5withRSA", "SHA1withRSA", "SHA256withRSA", "SHA384withRSA", "SHA512withRSA"};
    for (int i = 0; i < 5; i++) { svcs[n].type = "Signature"; svcs[n].alg = sigs[i]; n++; }
    svcs[n].type = "KeyPairGenerator"; svcs[n].alg = "RSA"; n++;
    svcs[n].type = "KeyFactory"; svcs[n].alg = "RSA"; n++;
  } else if (strcmp(p->name, "SunEC") == 0) {
    const char *sigs[] = {"SHA1withECDSA", "SHA256withECDSA", "SHA384withECDSA", "SHA512withECDSA"};
    for (int i = 0; i < 4; i++) { svcs[n].type = "Signature"; svcs[n].alg = sigs[i]; n++; }
    svcs[n].type = "KeyPairGenerator"; svcs[n].alg = "EC"; n++;
    svcs[n].type = "KeyFactory"; svcs[n].alg = "EC"; n++;
  }
  for (int i = 0; i < n; i++) {
    int64_t svc = jc_provider_getService(o, jc_cstr(svcs[i].type), jc_cstr(svcs[i].alg));
    if (svc) jc_set_add(sid, svc);
  }
  return sid;
}
