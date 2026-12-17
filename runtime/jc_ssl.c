/* javax.net.ssl.TrustManagerFactory and default truststore support. */
#include "jc_crypto_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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
