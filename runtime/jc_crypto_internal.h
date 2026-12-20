/* Shared helpers and exports for the JCA/JCE crypto runtime. */
#ifndef JC_CRYPTO_INTERNAL_H
#define JC_CRYPTO_INTERNAL_H

#include "jc.h"
#include "jc_big.h"
#include "bearssl.h"

enum { JC_HASH_MD5 = 1, JC_HASH_SHA1, JC_HASH_SHA224, JC_HASH_SHA256, JC_HASH_SHA384, JC_HASH_SHA512 };

typedef struct { uint8_t *data; size_t len, cap; } JcBuf;
void jc_buf_put(JcBuf *b, const void *p, size_t n);
void jc_buf_byte(JcBuf *b, uint8_t v);
void jc_buf_u16be(JcBuf *b, uint32_t v);
void jc_buf_u32be(JcBuf *b, uint32_t v);
void jc_buf_u64be(JcBuf *b, uint64_t v);
void jc_der_len(JcBuf *b, size_t n);
void jc_der_tlv(JcBuf *b, int tag, const void *p, size_t n);
void jc_der_uint(JcBuf *b, const uint8_t *be, size_t n);
void jc_der_oid(JcBuf *b, const uint8_t *oid, size_t n);
void jc_der_wrap(JcBuf *out, int tag, const JcBuf *inner);
int jc_der_read(const uint8_t *p, size_t n, size_t *off, int *tag, const uint8_t **val, size_t *len);
int jc_der_expect(const uint8_t *p, size_t n, size_t *off, int tag, const uint8_t **val, size_t *len);
uint64_t jc_der_uint_u64(const uint8_t *v, size_t n);
int jc_der_oid_eq(const uint8_t *v, size_t n, const uint8_t *oid, size_t on);

const br_hash_class *jc_hash_vtable(int alg);
int jc_hash_size(int alg);
const char *jc_hash_name(int alg);
int jc_hash_from_name(const char *name);
void jc_hash_data(int alg, const void *data, size_t len, uint8_t *out);
void jc_hmac_data(int alg, const void *key, size_t klen, const void *data, size_t len, uint8_t *out);
void jc_pbkdf2(int alg, const uint8_t *pass, size_t plen, const uint8_t *salt, size_t slen, int iter, uint8_t *out, size_t olen);
void jc_pkcs12_kdf(int alg, int id, const uint8_t *pass, size_t plen, const uint8_t *salt, size_t slen, int iter, uint8_t *out, size_t olen);
void jc_random_bytes(uint8_t *out, size_t n);
void jc_drbg_seed(br_hmac_drbg_context *rng);
void jc_aes_cbc(int enc, const uint8_t *key, size_t klen, const uint8_t *iv, uint8_t *data, size_t len);

jc_array *jc_bytes_obj(int64_t v);
int64_t jc_new_bytes(const void *p, size_t n);
int64_t jc_cstr(const char *s);
char *jc_utf8(int64_t s);
void jc_throw_sec(const char *cls, const char *msg);

enum { JC_KEY_SECRET = 1, JC_KEY_RSA_PUB, JC_KEY_RSA_PRIV, JC_KEY_EC_PUB, JC_KEY_EC_PRIV };
typedef struct JcKey {
  int kind;
  char alg[32];
  uint8_t *secret; size_t secret_len;
  uint8_t *n, *e, *d, *p, *q, *dp, *dq, *iq;
  size_t nlen, elen, dlen, plen, qlen, dplen, dqlen, iqlen;
  uint32_t nbits;
  int curve;
  uint8_t *x; size_t xlen;
  uint8_t *pub; size_t publen;
  uint8_t *pkcs8; size_t pkcs8_len;
  uint8_t *spki; size_t spki_len;
} JcKey;

JcKey *jc_key_state(int64_t obj);
JcKey *jc_key_clone(const JcKey *k);
int64_t jc_key_secret_obj(const uint8_t *data, size_t len, const char *alg);
int64_t jc_key_public_obj(JcKey *k);
int64_t jc_key_private_obj(JcKey *k);
int64_t jc_key_encode_obj(JcKey *k);
int jc_key_parse_spki(const uint8_t *der, size_t len, JcKey **out);
int jc_key_parse_pkcs8(const uint8_t *der, size_t len, JcKey **out);
int jc_key_parse_secret(const uint8_t *data, size_t len, const char *alg, JcKey **out);
int jc_key_rsa_public(const JcKey *k, br_rsa_public_key *pk);
int jc_key_rsa_private(const JcKey *k, br_rsa_private_key *sk);
int jc_key_ec_public(const JcKey *k, br_ec_public_key *pk);
int jc_key_ec_private(const JcKey *k, br_ec_private_key *sk);
int jc_ec_curve_from_name(const char *name);
int64_t jc_bigint_from_be_obj(const uint8_t *p, size_t n);

int64_t jc_x509_from_der(const uint8_t *der, size_t len);
int64_t jc_x509_pubkey_obj(int64_t cert);
const uint8_t *jc_x509_der(int64_t cert, size_t *len);
int jc_x509_trust_anchor_from_cert(int64_t cert, br_x509_trust_anchor *out);
int jc_x509_matches_hostname(int64_t cert, const char *host);
int jc_x509_der_issuer_matches_cert_subject(const uint8_t *certDer, size_t certLen, const uint8_t *caDer, size_t caLen);
int jc_x509_verify_signature(int64_t cert, int64_t pubkey_obj);
int64_t jc_x500_from_der(const uint8_t *der, size_t len);
int64_t jc_x500_from_string(const char *dn);

/* MessageDigest */
int64_t jc_md_getInstance(int64_t alg);
int64_t jc_md_getInstance_provider(int64_t alg, int64_t prov);
void jc_md_update_byte(int64_t o, int32_t b);
void jc_md_update_range(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_md_digest(int64_t o);
int64_t jc_md_digest_input(int64_t o, int64_t arr);
int64_t jc_md_digest_into_arr(int64_t o, int64_t arr);
int32_t jc_md_digest_into(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_md_reset(int64_t o);
int64_t jc_md_getAlgorithm(int64_t o);
int32_t jc_md_getDigestLength(int64_t o);
int32_t jc_md_isEqual(int64_t a, int64_t b);
int64_t jc_md_clone(int64_t o);
int64_t jc_md_getProvider(int64_t o);
void jc_md_update_bb(int64_t o, int64_t bb);

/* Mac */
int64_t jc_mac_getInstance(int64_t alg);
int64_t jc_mac_getInstance_provider(int64_t alg, int64_t prov);
void jc_mac_init(int64_t o, int64_t key);
void jc_mac_init_spec(int64_t o, int64_t key, int64_t spec);
void jc_mac_update_byte(int64_t o, int32_t b);
void jc_mac_update_range(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_mac_doFinal(int64_t o);
int64_t jc_mac_doFinal_input(int64_t o, int64_t arr);
int64_t jc_mac_doFinal_arr(int64_t o, int64_t arr);
int32_t jc_mac_doFinal_into(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_mac_doFinal_to(int64_t o, int64_t arr, int32_t off);
void jc_mac_reset(int64_t o);
int32_t jc_mac_getMacLength(int64_t o);
int64_t jc_mac_getAlgorithm(int64_t o);
int64_t jc_mac_getProvider(int64_t o);
void jc_mac_update_bb(int64_t o, int64_t bb);

/* SecureRandom */
int64_t jc_securerandom_getInstance(int64_t alg);
int64_t jc_securerandom_getInstanceStrong(void);
int64_t jc_securerandom_getSeed_static(int32_t n);
int64_t jc_securerandom_getInstance_provider(int64_t alg, int64_t prov);
void jc_securerandom_init(int64_t o);
void jc_securerandom_init_seed(int64_t o, int64_t seed);
void jc_securerandom_init_seed_alg(int64_t o, int64_t seed, int64_t alg);
void jc_securerandom_setSeed(int64_t o, int64_t seed);
void jc_securerandom_nextBytes(int64_t o, int64_t arr);
int64_t jc_securerandom_generateSeed(int64_t o, int32_t n);
int32_t jc_securerandom_nextInt(int64_t o);
int32_t jc_securerandom_nextIntBound(int64_t o, int32_t bound);
int64_t jc_securerandom_nextLong(int64_t o);
int32_t jc_securerandom_nextBoolean(int64_t o);
int64_t jc_securerandom_nextDouble(int64_t o);
int64_t jc_securerandom_nextFloat(int64_t o);
int64_t jc_securerandom_getProvider(int64_t o);

/* Cipher */
int64_t jc_cipher_getInstance(int64_t trans);
int64_t jc_cipher_getInstance_provider(int64_t trans, int64_t prov);
void jc_cipher_init_key(int64_t o, int32_t mode, int64_t key);
void jc_cipher_init_key_rand(int64_t o, int32_t mode, int64_t key, int64_t rnd);
void jc_cipher_init_spec(int64_t o, int32_t mode, int64_t key, int64_t spec);
void jc_cipher_init_spec_rand(int64_t o, int32_t mode, int64_t key, int64_t spec, int64_t rnd);
void jc_cipher_init_params(int64_t o, int32_t mode, int64_t key, int64_t params);
void jc_cipher_init_params_rand(int64_t o, int32_t mode, int64_t key, int64_t params, int64_t rnd);
void jc_cipher_init_cert(int64_t o, int32_t mode, int64_t cert);
void jc_cipher_init_cert_rand(int64_t o, int32_t mode, int64_t cert, int64_t rnd);
void jc_cipher_set_iv(int64_t o, int64_t arr);
void jc_cipher_update_aad_arr(int64_t o, int64_t arr);
void jc_cipher_update_aad(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_cipher_update(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_cipher_update_into(int64_t o, int64_t inArr, int32_t inOff, int32_t inLen, int64_t outArr, int32_t outOff);
int32_t jc_cipher_update_bb(int64_t o, int64_t in, int64_t out);
int64_t jc_cipher_doFinal(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_cipher_doFinal0(int64_t o);
int32_t jc_cipher_doFinal_into(int64_t o, int64_t inArr, int32_t inOff, int32_t inLen, int64_t ouArr, int32_t outOff);
int32_t jc_cipher_getBlockSize(int64_t o);
int32_t jc_cipher_getOutputSize(int64_t o, int32_t len);
int64_t jc_cipher_getIV(int64_t o);
int64_t jc_cipher_getAlgorithm(int64_t o);
int64_t jc_cipher_getProvider(int64_t o);
int64_t jc_cipher_getParameters(int64_t o);

/* KeyGenerator */
int64_t jc_keygenerator_getInstance(int64_t alg);
int64_t jc_keygenerator_getInstance_provider(int64_t alg, int64_t prov);
void jc_keygenerator_init(int64_t o, int32_t bits);
void jc_keygenerator_init_rand(int64_t o, int32_t bits, int64_t rnd);
int64_t jc_keygenerator_generateKey(int64_t o);
int64_t jc_keygenerator_getAlgorithm(int64_t o);
int64_t jc_keygenerator_getProvider(int64_t o);

/* keys, KPG, KF, Signature, specs */
int64_t jc_key_getAlgorithm(int64_t o);
int64_t jc_key_getFormat2(int64_t o);
int64_t jc_key_getEncoded(int64_t o);
int32_t jc_key_equals(int64_t a, int64_t b);
int32_t jc_key_hashCode(int64_t o);
int64_t jc_key_toString(int64_t o);
int64_t jc_rsa_getModulus(int64_t o);
int64_t jc_rsa_getPublicExponent(int64_t o);
int64_t jc_rsa_getPrivateExponent(int64_t o);
int64_t jc_rsa_getPrimeP(int64_t o);
int64_t jc_rsa_getPrimeQ(int64_t o);
int64_t jc_rsa_getPrimeExponentP(int64_t o);
int64_t jc_rsa_getPrimeExponentQ(int64_t o);
int64_t jc_rsa_getCrtCoefficient(int64_t o);
int64_t jc_rsa_getParams(int64_t o);
int64_t jc_ec_getS(int64_t o);
int64_t jc_ec_getW(int64_t o);
int64_t jc_ec_getParams(int64_t o);
int64_t jc_keypair_make(int64_t pub, int64_t priv);
int64_t jc_keypair_getPublic(int64_t o);
int64_t jc_keypair_getPrivate(int64_t o);

int64_t jc_kpg_getInstance(int64_t alg);
int64_t jc_kpg_getInstance_provider(int64_t alg, int64_t prov);
void jc_kpg_initialize(int64_t o, int32_t bits);
void jc_kpg_initialize_rand(int64_t o, int32_t bits, int64_t rnd);
void jc_kpg_initialize_spec(int64_t o, int64_t spec);
void jc_kpg_initialize_spec_rand(int64_t o, int64_t spec, int64_t rnd);
int64_t jc_kpg_generateKeyPair(int64_t o);
int64_t jc_kpg_getAlgorithm(int64_t o);
int64_t jc_kpg_getProvider_impl(int64_t o);

int64_t jc_kf_getInstance(int64_t alg);
int64_t jc_kf_getInstance_provider(int64_t alg, int64_t prov);
int64_t jc_kf_generatePublic(int64_t o, int64_t spec);
int64_t jc_kf_generatePrivate(int64_t o, int64_t spec);
int64_t jc_kf_getKeySpec(int64_t o, int64_t key, int64_t specClass);
int64_t jc_kf_translateKey(int64_t o, int64_t key);
int64_t jc_kf_getAlgorithm(int64_t o);
int64_t jc_kf_getProvider_impl(int64_t o);

int64_t jc_sig_getInstance(int64_t alg);
int64_t jc_sig_getInstance_provider(int64_t alg, int64_t prov);
void jc_sig_initSign(int64_t o, int64_t key);
void jc_sig_initSign_rand(int64_t o, int64_t key, int64_t rnd);
void jc_sig_initVerify(int64_t o, int64_t key);
void jc_sig_initVerify_cert(int64_t o, int64_t cert);
void jc_sig_update_byte(int64_t o, int32_t b);
void jc_sig_update_range(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_sig_sign(int64_t o);
int32_t jc_sig_sign_into(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_sig_verify(int64_t o, int64_t arr, int32_t off, int32_t len);
int32_t jc_sig_verify_arr(int64_t o, int64_t arr);
void jc_sig_reset(int64_t o);
int64_t jc_sig_getAlgorithm(int64_t o);
int64_t jc_sig_getProvider_impl(int64_t o);
void jc_sig_setParameter(int64_t o, int64_t spec);
void jc_sig_update_bb(int64_t o, int64_t bb);

int64_t jc_cstr_x509(int64_t o);
int64_t jc_cstr_pkcs8(int64_t o);
void jc_secretkeyspec_init_simple(int64_t o, int64_t arr, int64_t alg);
void jc_secretkeyspec_init(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t alg);
void jc_paramspec_init_iv_simple(int64_t o, int64_t arr);
void jc_paramspec_init_iv(int64_t o, int64_t arr, int32_t off, int32_t len);
int64_t jc_paramspec_getIV(int64_t o);
void jc_gcmspec_init_simple(int64_t o, int32_t tlen, int64_t arr);
void jc_gcmspec_init(int64_t o, int32_t tlen, int64_t arr, int32_t off, int32_t len);
int32_t jc_gcmspec_getTLen(int64_t o);
void jc_encodedspec_init(int64_t o, int64_t arr);
int64_t jc_encodedspec_getEncoded(int64_t o);
void jc_ecgenspec_init(int64_t o, int64_t name);
int64_t jc_ecgenspec_getName(int64_t o);
int64_t jc_mgf1spec_const(int32_t id);
void jc_pssspec_init_full(int64_t o, int64_t digest, int64_t mgf, int64_t params, int32_t salt, int32_t trailer);
int32_t jc_pssspec_getSaltLength(int64_t o);
int64_t jc_pssspec_getDigestAlgorithm(int64_t o);
int64_t jc_pssspec_getMGFParameters(int64_t o);
void jc_rsakeyspec_init(int64_t o, int64_t mod, int64_t exp);
void jc_rsakeyspec_init_priv(int64_t o, int64_t mod, int64_t exp);
int64_t jc_rsakeyspec_getModulus(int64_t o);
int64_t jc_rsakeyspec_getPublicExponent(int64_t o);
int64_t jc_rsakeyspec_getPrivateExponent(int64_t o);
int64_t jc_ecpoint_getAffineX(int64_t o);
int64_t jc_ecpoint_getAffineY(int64_t o);
int64_t jc_ecparams_getCurve(int64_t o);
int64_t jc_algparams_getInstance(int64_t alg);
int64_t jc_algparams_getInstance_provider(int64_t alg, int64_t prov);
void jc_algparams_init_spec(int64_t o, int64_t spec);
int64_t jc_algparams_getParameterSpec(int64_t o, int64_t cls);
int64_t jc_algparams_getEncoded(int64_t o);
int64_t jc_algparams_getAlgorithm(int64_t o);
int64_t jc_algparams_getProvider(int64_t o);

/* X509 / X500 / CertificateFactory */
int64_t jc_x500_init_str(int64_t o, int64_t str);
void jc_x500_init_der(int64_t o, int64_t arr);
int64_t jc_x500_getName(int64_t o);
int64_t jc_x500_getName_fmt(int64_t o, int64_t fmt);
int64_t jc_x500_getEncoded(int64_t o);
int32_t jc_x500_equals(int64_t a, int64_t b);
int32_t jc_x500_hashCode(int64_t o);
int64_t jc_x500_toString(int64_t o);
int64_t jc_x500_principal_getName(int64_t o);
int64_t jc_x509_getType(int64_t cert);
int64_t jc_x509_getEncoded(int64_t cert);
int32_t jc_x509_getVersion(int64_t cert);
int64_t jc_x509_getSerialNumber(int64_t cert);
int64_t jc_x509_getTBSCertificate(int64_t cert);
int64_t jc_x509_getSignature(int64_t cert);
int64_t jc_x509_getSigAlgName(int64_t cert);
int64_t jc_x509_getSigAlgOID(int64_t cert);
int64_t jc_x509_getIssuerDN(int64_t cert);
int64_t jc_x509_getSubjectDN(int64_t cert);
int64_t jc_x509_getIssuerX500(int64_t cert);
int64_t jc_x509_getSubjectX500(int64_t cert);
int64_t jc_x509_getNotBefore(int64_t cert);
int64_t jc_x509_getNotAfter(int64_t cert);
void jc_x509_checkValidity(int64_t cert);
void jc_x509_checkValidity_date(int64_t cert, int64_t dateObj);
int64_t jc_x509_getPublicKey(int64_t cert);
int32_t jc_x509_getBasicConstraints(int64_t cert);
int64_t jc_x509_getKeyUsage(int64_t cert);
int64_t jc_x509_getExtensionValue(int64_t cert, int64_t oidStr);
int64_t jc_x509_getSubjectAlternativeNames(int64_t cert);
int32_t jc_x509_hasUnsupportedCriticalExtension(int64_t cert);
void jc_x509_verify(int64_t cert, int64_t pubkeyObj);
void jc_x509_verify_provider(int64_t cert, int64_t pubkeyObj, int64_t provider);
int32_t jc_x509_equals(int64_t a, int64_t b);
int32_t jc_x509_hashCode(int64_t a);
int64_t jc_x509_toString(int64_t a);
int64_t jc_cf_getInstance(int64_t type);
int64_t jc_cf_getInstance_provider(int64_t type, int64_t prov);
int64_t jc_cf_generateCertificate(int64_t o, int64_t in);
int64_t jc_cf_generateCertificates(int64_t o, int64_t in);
int64_t jc_cf_getType(int64_t o);
int64_t jc_cf_getProvider(int64_t o);

/* KeyStore */
int64_t jc_keystore_getDefaultType(void);
int64_t jc_keystore_getInstance(int64_t type);
int64_t jc_keystore_getInstance_provider(int64_t type, int64_t prov);
int64_t jc_keystore_getType(int64_t o);
void jc_keystore_load(int64_t o, int64_t in, int64_t pw);
void jc_keystore_store(int64_t o, int64_t out, int64_t pw);
int32_t jc_keystore_size(int64_t o);
int32_t jc_keystore_containsAlias(int64_t o, int64_t alias);
int32_t jc_keystore_isKeyEntry(int64_t o, int64_t alias);
int32_t jc_keystore_isCertificateEntry(int64_t o, int64_t alias);
int64_t jc_keystore_all_certs(int64_t o);
int64_t jc_keystore_first_key(int64_t o, int64_t pwArr, int64_t *chainOut, int64_t *aliasOut);
int64_t jc_keystore_aliases(int64_t o);
int64_t jc_keystore_getKey(int64_t o, int64_t alias, int64_t pw);
int64_t jc_keystore_getCertificate(int64_t o, int64_t alias);
int64_t jc_keystore_getCertificateChain(int64_t o, int64_t alias);
int64_t jc_keystore_getCreationDate(int64_t o, int64_t alias);
int64_t jc_keystore_getCertificateAlias(int64_t o, int64_t cert);
void jc_keystore_setKeyEntry(int64_t o, int64_t alias, int64_t key, int64_t pw, int64_t chain);
void jc_keystore_setCertificateEntry(int64_t o, int64_t alias, int64_t cert);
void jc_keystore_deleteEntry(int64_t o, int64_t alias);
void jc_keystore_clear(int64_t o);
int64_t jc_keystore_getProvider(int64_t o);
int64_t jc_security_default_truststore(void);
int64_t jc_keystore_trusted_certs(int64_t o);
int32_t jc_keystore_trusts_cert(int64_t o, int64_t cert);

/* Provider / Security */
int64_t jc_provider_named(const char *name);
int64_t jc_provider_named_custom(const char *name, double version, const char *info);
void jc_provider_set_identity(int64_t o, const char *name, const char *info, double version);
int64_t jc_provider_put(int64_t o, int64_t keyStr, int64_t valueStr);
int64_t jc_security_getProvider(int64_t nameStr);
void jc_provider_init_obj(int64_t o, int64_t nameStr, int64_t versionBits, int64_t infoStr);
void jc_provider_init_obj_str(int64_t o, int64_t nameStr, int64_t versionStr, int64_t infoStr);
int64_t jc_provider_getName(int64_t o);
int64_t jc_provider_getInfo(int64_t o);
int32_t jc_provider_getVersion(int64_t o);
int64_t jc_provider_getVersionD(int64_t o);
int64_t jc_provider_getVersionStr(int64_t o);
int64_t jc_provider_toString(int64_t o);
int32_t jc_provider_equals(int64_t a, int64_t b);
int32_t jc_provider_hashCode(int64_t o);
int64_t jc_provider_getService(int64_t o, int64_t type, int64_t alg);
int64_t jc_provider_service_getType(int64_t o);
int64_t jc_provider_service_getAlgorithm(int64_t o);
int64_t jc_provider_service_getProvider(int64_t o);
int64_t jc_provider_service_getClassName(int64_t o);
int64_t jc_provider_service_newInstance(int64_t o, int64_t arg);
int32_t jc_provider_service_supportsParameter(int64_t o, int64_t arg);
int64_t jc_provider_service_toString(int64_t o);
int64_t jc_provider_getServices(int64_t o);
int64_t jc_security_getProviders(void);
int64_t jc_security_getProvider(int64_t name);
int64_t jc_security_getProviders_filter(int64_t filter);
int64_t jc_security_getAlgorithms(int64_t service);
int64_t jc_security_getProperty(int64_t key);
void jc_security_setProperty(int64_t key, int64_t value);
int64_t jc_provider_getProperty(int64_t o, int64_t key);
int64_t jc_provider_put(int64_t o, int64_t key, int64_t value);
int64_t jc_provider_getPropObj(int64_t o, int64_t key);
int64_t jc_provider_removeProp(int64_t o, int64_t key);
void jc_provider_clear(int64_t o);
int32_t jc_security_addProvider(int64_t prov);
int32_t jc_security_insertProviderAt(int64_t prov, int32_t position);
void jc_security_removeProvider(int64_t name);
int32_t jc_provider_isRegistered(int64_t o);
int64_t jc_security_validate_provider(int64_t providerArg, const char *type, const char *alg,
                                      int64_t *nameOut);
int64_t jc_cstr_native_random(int64_t o);

/* JSSE TrustManagerFactory / default cacerts truststore */
int64_t jc_tmf_getDefaultAlgorithm(void);
int64_t jc_tmf_getInstance(int64_t alg);
int64_t jc_tmf_getInstance_provider(int64_t alg, int64_t provider);
int64_t jc_tmf_getAlgorithm(int64_t o);
int64_t jc_tmf_getProvider(int64_t o);
void jc_tmf_init_ks(int64_t o, int64_t ks);
void jc_tmf_init_params(int64_t o, int64_t params);
int64_t jc_tmf_getTrustManagers(int64_t o);
int64_t jc_tm_getAcceptedIssuers(int64_t o);
void jc_tm_checkServerTrusted(int64_t o, int64_t chain, int64_t authType);
void jc_tm_checkClientTrusted(int64_t o, int64_t chain, int64_t authType);

#endif
