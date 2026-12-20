/* java.security.KeyStore: JKS and PKCS12 reading/writing. */
#include "jc_crypto_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static const uint8_t OID_DATA[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x07,0x01};
static const uint8_t OID_ENCRYPTED_DATA[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x07,0x06};
static const uint8_t OID_JDK_KEYPROT[] = {0x2B,0x06,0x01,0x04,0x01,0x2A,0x02,0x11,0x01,0x01};
static const uint8_t OID_PBES2[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x05,0x0D};
static const uint8_t OID_PBKDF2[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x05,0x0C};
static const uint8_t OID_HMAC_SHA1[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x07};
static const uint8_t OID_HMAC_SHA224[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x08};
static const uint8_t OID_HMAC_SHA256[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x09};
static const uint8_t OID_HMAC_SHA384[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x0A};
static const uint8_t OID_HMAC_SHA512[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x0B};
static const uint8_t OID_AES128_CBC[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x01,0x02};
static const uint8_t OID_AES192_CBC[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x01,0x16};
static const uint8_t OID_AES256_CBC[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x01,0x2A};
static const uint8_t OID_PBE_SHA1_3DES[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x0C,0x01,0x03};
static const uint8_t OID_SHA1[] = {0x2B,0x0E,0x03,0x02,0x1A};
static const uint8_t OID_SHA256[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01};
static const uint8_t OID_SHA384[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02};
static const uint8_t OID_SHA512[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03};
static const uint8_t OID_FRIENDLY[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x09,0x14};
static const uint8_t OID_LOCALKEYID[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x09,0x15};
static const uint8_t OID_X509_CERT[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x09,0x16,0x01};
static const uint8_t OID_KEYBAG[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x0C,0x0A,0x01,0x01};
static const uint8_t OID_SHUROUDED[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x0C,0x0A,0x01,0x02};
static const uint8_t OID_CERTBAG[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x0C,0x0A,0x01,0x03};
static const uint8_t OID_TRUSTED_USAGE[] = {0x60,0x86,0x48,0x01,0x86,0xF9,0x66,0xAD,0xCA,0x7B,0x01,0x01};
static const uint8_t OID_ANY_USAGE[] = {0x55,0x1D,0x25,0x00};

typedef struct { uint8_t *der; size_t len; } CertBlob;
typedef struct {
  char *alias; int type; int64_t date_ms;
  JcKey *key; uint8_t *protected_key; size_t protected_len;
  CertBlob *chain; int chain_len; CertBlob cert;
  uint8_t key_id[32]; int key_id_len;
} KsEntry;
typedef struct {
  char type[16]; KsEntry *entries; int count, cap;
  uint8_t *store_pw_utf8; size_t store_pw_utf8_len;
  uint8_t *store_pw_u16; size_t store_pw_u16_len; int has_store_pw;
} JcKeyStore;
static JcKeyStore *ks_of(int64_t o) { if (!o) jc_throw_null(); JcKeyStore *k = *(JcKeyStore **)((char *)(intptr_t)o + 8); if (!k) jc_throw_null(); return k; }
static uint8_t *dup_bytes(const uint8_t *p, size_t n) { uint8_t *r = (uint8_t *)GC_MALLOC(n ? n : 1); if (n && p) memcpy(r, p, n); return r; }
static uint8_t *chars_utf8(int64_t arr, size_t *outlen) {
  if (!arr) { *outlen = 0; return NULL; }
  jc_array *a = (jc_array *)(intptr_t)arr; int32_t n = a->length; uint16_t *ch = (uint16_t *)a->data;
  uint8_t *out = (uint8_t *)GC_MALLOC((size_t)n * 4 + 1); size_t o = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = ch[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && ch[i+1] >= 0xDC00 && ch[i+1] <= 0xDFFF) c = 0x10000 + ((c - 0xD800) << 10) + (ch[++i] - 0xDC00);
    if (c < 0x80) out[o++] = (uint8_t)c;
    else if (c < 0x800) { out[o++] = (uint8_t)(0xC0 | (c >> 6)); out[o++] = (uint8_t)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out[o++] = (uint8_t)(0xE0 | (c >> 12)); out[o++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F)); out[o++] = (uint8_t)(0x80 | (c & 0x3F)); }
    else { out[o++] = (uint8_t)(0xF0 | (c >> 18)); out[o++] = (uint8_t)(0x80 | ((c >> 12) & 0x3F)); out[o++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F)); out[o++] = (uint8_t)(0x80 | (c & 0x3F)); }
  }
  out[o] = 0; *outlen = o; return out;
}
static uint8_t *chars_u16be(int64_t arr, size_t *outlen) {
  if (!arr) { *outlen = 0; return NULL; }
  jc_array *a = (jc_array *)(intptr_t)arr; int32_t n = a->length; uint16_t *ch = (uint16_t *)a->data;
  uint8_t *out = (uint8_t *)GC_MALLOC((size_t)n * 2 + 2);
  for (int32_t i = 0; i < n; i++) { out[2*i] = (uint8_t)(ch[i] >> 8); out[2*i + 1] = (uint8_t)ch[i]; }
  *outlen = (size_t)n * 2; return out;
}
static void ks_free_entries(JcKeyStore *ks) { ks->count = 0; }
static KsEntry *ks_find(JcKeyStore *ks, const char *alias) {
  if (!alias) return NULL;
  for (int i = 0; i < ks->count; i++) if (strcasecmp(ks->entries[i].alias, alias) == 0) return &ks->entries[i];
  return NULL;
}
static KsEntry *ks_add(JcKeyStore *ks, const char *alias, int type) {
  KsEntry *old = ks_find(ks, alias);
  if (old) { memset(old, 0, sizeof *old); old->alias = (char *)dup_bytes((const uint8_t *)alias, strlen(alias) + 1); old->type = type; old->date_ms = (int64_t)time(NULL) * 1000; return old; }
  if (ks->count == ks->cap) {
    int cap = ks->cap ? ks->cap * 2 : 8;
    KsEntry *e = (KsEntry *)GC_MALLOC(sizeof(KsEntry) * (size_t)cap);
    if (ks->count) memcpy(e, ks->entries, sizeof(KsEntry) * (size_t)ks->count);
    ks->entries = e; ks->cap = cap;
  }
  KsEntry *e = &ks->entries[ks->count++]; memset(e, 0, sizeof *e);
  e->alias = (char *)dup_bytes((const uint8_t *)alias, strlen(alias) + 1); e->type = type; e->date_ms = (int64_t)time(NULL) * 1000; return e;
}

/* JKS key protector */
static void jks_keystream(const uint8_t *pw, size_t pwlen, const uint8_t *salt, uint8_t *xor, size_t klen) {
  uint8_t digest[20]; memcpy(digest, salt, 20); size_t rounds = (klen + 19) / 20, off = 0;
  for (size_t i = 0; i < rounds; i++) {
    JcBuf buf = {0}; jc_buf_put(&buf, pw, pwlen); jc_buf_put(&buf, digest, 20);
    jc_hash_data(JC_HASH_SHA1, buf.data, buf.len, digest);
    size_t take = klen - off; if (take > 20) take = 20;
    memcpy(xor + off, digest, take); off += take;
  }
}
static uint8_t *jks_protect_key(const uint8_t *plain, size_t plen, const uint8_t *pw, size_t pwlen, size_t *outlen) {
  uint8_t salt[20]; jc_random_bytes(salt, 20);
  uint8_t *xor = (uint8_t *)GC_MALLOC(plen ? plen : 1); jks_keystream(pw, pwlen, salt, xor, plen);
  JcBuf prot = {0}; jc_buf_put(&prot, salt, 20);
  for (size_t i = 0; i < plen; i++) jc_buf_byte(&prot, plain[i] ^ xor[i]);
  JcBuf hb = {0}; jc_buf_put(&hb, pw, pwlen); jc_buf_put(&hb, plain, plen);
  uint8_t check[20]; jc_hash_data(JC_HASH_SHA1, hb.data, hb.len, check); jc_buf_put(&prot, check, 20);
  JcBuf alg = {0}; jc_der_oid(&alg, OID_JDK_KEYPROT, sizeof OID_JDK_KEYPROT);
  JcBuf algs = {0}; jc_der_wrap(&algs, 0x30, &alg);
  JcBuf oct = {0}; jc_der_tlv(&oct, 0x04, prot.data, prot.len);
  JcBuf body = {0}; jc_buf_put(&body, algs.data, algs.len); jc_buf_put(&body, oct.data, oct.len);
  JcBuf final = {0}; jc_der_wrap(&final, 0x30, &body); *outlen = final.len; return final.data;
}
static uint8_t *jks_recover_key(const uint8_t *epki, size_t epkilen, const uint8_t *pw, size_t pwlen, size_t *outlen) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(epki, epkilen, &off, 0x30, &seq, &seqlen)) return NULL;
  size_t p = 0; const uint8_t *alg; size_t alglen, l; const uint8_t *v;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &alg, &alglen)) return NULL;
  if (!jc_der_expect(seq, seqlen, &p, 0x04, &v, &l)) return NULL;
  size_t ap = 0; const uint8_t *oid; size_t oidlen;
  if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) return NULL;
  if (!jc_der_oid_eq(oid, oidlen, OID_JDK_KEYPROT, sizeof OID_JDK_KEYPROT)) return NULL;
  const uint8_t *prot = v; size_t protlen = l; if (protlen < 40) return NULL;
  const uint8_t *salt = prot; size_t plainlen = protlen - 40;
  uint8_t *xor = (uint8_t *)GC_MALLOC(plainlen ? plainlen : 1); jks_keystream(pw, pwlen, salt, xor, plainlen);
  uint8_t *plain = (uint8_t *)GC_MALLOC(plainlen ? plainlen : 1);
  for (size_t i = 0; i < plainlen; i++) plain[i] = prot[20 + i] ^ xor[i];
  JcBuf hb = {0}; jc_buf_put(&hb, pw, pwlen); jc_buf_put(&hb, plain, plainlen);
  uint8_t check[20]; jc_hash_data(JC_HASH_SHA1, hb.data, hb.len, check);
  if (memcmp(check, prot + 20 + plainlen, 20) != 0) return NULL;
  *outlen = plainlen; return plain;
}

/* PBES2 / PBES1 decryption */
static int pbe2_decrypt_alg(const uint8_t *alg, size_t alglen, const uint8_t *pw, size_t pwlen,
                            uint8_t **outkey, size_t *outkeylen, uint8_t **outiv) {
  size_t ap = 0; const uint8_t *oid; size_t oidlen;
  if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) return 0;
  if (!jc_der_oid_eq(oid, oidlen, OID_PBES2, sizeof OID_PBES2)) return 0;
  const uint8_t *params; size_t paramslen;
  if (!jc_der_expect(alg, alglen, &ap, 0x30, &params, &paramslen)) return 0;
  size_t pp = 0; const uint8_t *kdf, *enc; size_t kdflen, enclen;
  if (!jc_der_expect(params, paramslen, &pp, 0x30, &kdf, &kdflen)) return 0;
  if (!jc_der_expect(params, paramslen, &pp, 0x30, &enc, &enclen)) return 0;
  size_t kp = 0; const uint8_t *koid; size_t koidlen;
  if (!jc_der_expect(kdf, kdflen, &kp, 0x06, &koid, &koidlen)) return 0;
  if (!jc_der_oid_eq(koid, koidlen, OID_PBKDF2, sizeof OID_PBKDF2)) return 0;
  const uint8_t *kparams; size_t kparamslen;
  if (!jc_der_expect(kdf, kdflen, &kp, 0x30, &kparams, &kparamslen)) return 0;
  size_t p = 0; const uint8_t *salt; size_t saltlen; const uint8_t *itv; size_t itlen;
  if (!jc_der_expect(kparams, kparamslen, &p, 0x04, &salt, &saltlen)) return 0;
  if (!jc_der_expect(kparams, kparamslen, &p, 0x02, &itv, &itlen)) return 0;
  int iter = (int)jc_der_uint_u64(itv, itlen), keylen = -1, prf = JC_HASH_SHA1;
  while (p < kparamslen) {
    int tag; const uint8_t *v; size_t vl;
    if (!jc_der_read(kparams, kparamslen, &p, &tag, &v, &vl)) break;
    if (tag == 0x02) keylen = (int)jc_der_uint_u64(v, vl);
    else if (tag == 0x30) {
      size_t fp = 0; const uint8_t *fo; size_t fl;
      if (jc_der_expect(v, vl, &fp, 0x06, &fo, &fl)) {
        if (jc_der_oid_eq(fo, fl, OID_HMAC_SHA1, sizeof OID_HMAC_SHA1)) prf = JC_HASH_SHA1;
        else if (jc_der_oid_eq(fo, fl, OID_HMAC_SHA224, sizeof OID_HMAC_SHA224)) prf = JC_HASH_SHA224;
        else if (jc_der_oid_eq(fo, fl, OID_HMAC_SHA256, sizeof OID_HMAC_SHA256)) prf = JC_HASH_SHA256;
        else if (jc_der_oid_eq(fo, fl, OID_HMAC_SHA384, sizeof OID_HMAC_SHA384)) prf = JC_HASH_SHA384;
        else if (jc_der_oid_eq(fo, fl, OID_HMAC_SHA512, sizeof OID_HMAC_SHA512)) prf = JC_HASH_SHA512;
      }
    }
  }
  size_t ep = 0; const uint8_t *eoid; size_t eoidlen;
  if (!jc_der_expect(enc, enclen, &ep, 0x06, &eoid, &eoidlen)) return 0;
  int kind = 0;
  if (jc_der_oid_eq(eoid, eoidlen, OID_AES128_CBC, sizeof OID_AES128_CBC)) { kind = 16; if (keylen < 0) keylen = 16; }
  else if (jc_der_oid_eq(eoid, eoidlen, OID_AES192_CBC, sizeof OID_AES192_CBC)) { kind = 24; if (keylen < 0) keylen = 24; }
  else if (jc_der_oid_eq(eoid, eoidlen, OID_AES256_CBC, sizeof OID_AES256_CBC)) { kind = 32; if (keylen < 0) keylen = 32; }
  else return 0;
  if (keylen < 0) keylen = kind;
  const uint8_t *iv; size_t ivlen;
  if (!jc_der_expect(enc, enclen, &ep, 0x04, &iv, &ivlen) || ivlen != 16) return 0;
  uint8_t *key = (uint8_t *)GC_MALLOC((size_t)keylen);
  jc_pbkdf2(prf, pw, pwlen, salt, saltlen, iter, key, (size_t)keylen);
  *outkey = key; *outkeylen = (size_t)keylen; *outiv = dup_bytes(iv, 16); return 1;
}
static int pbe2_decrypt(const uint8_t *alg, size_t alglen, const uint8_t *data, size_t datalen,
                        const uint8_t *pw, size_t pwlen, uint8_t **out, size_t *outlen) {
  uint8_t *key = NULL, *iv = NULL; size_t keylen = 0, ivlen = 0;
  if (!pbe2_decrypt_alg(alg, alglen, pw, pwlen, &key, &keylen, &iv)) {
    size_t ap = 0; const uint8_t *oid; size_t oidlen;
    if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) return 0;
    if (!jc_der_oid_eq(oid, oidlen, OID_PBE_SHA1_3DES, sizeof OID_PBE_SHA1_3DES)) return 0;
    const uint8_t *params; size_t paramslen;
    if (!jc_der_expect(alg, alglen, &ap, 0x30, &params, &paramslen)) return 0;
    size_t p = 0; const uint8_t *salt; size_t saltlen; const uint8_t *itv; size_t itlen;
    if (!jc_der_expect(params, paramslen, &p, 0x04, &salt, &saltlen)) return 0;
    if (!jc_der_expect(params, paramslen, &p, 0x02, &itv, &itlen)) return 0;
    int iter = (int)jc_der_uint_u64(itv, itlen);
    uint8_t *u16 = (uint8_t *)GC_MALLOC(pwlen + 2); memcpy(u16, pw, pwlen); u16[pwlen] = 0; u16[pwlen + 1] = 0;
    uint8_t k[24], ivb[8];
    jc_pkcs12_kdf(JC_HASH_SHA1, 1, u16, pwlen, salt, saltlen, iter, k, 24);
    jc_pkcs12_kdf(JC_HASH_SHA1, 2, u16, pwlen, salt, saltlen, iter, ivb, 8);
    if (datalen % 8 != 0 || datalen == 0) return 0;
    uint8_t *buf = dup_bytes(data, datalen);
    br_des_ct_cbcdec_keys dk; br_des_ct_cbcdec_init(&dk, k, 24);
    uint8_t ivbuf[8]; memcpy(ivbuf, ivb, 8); br_des_ct_cbcdec_run(&dk, ivbuf, buf, datalen);
    int pad = buf[datalen - 1]; if (pad < 1 || pad > 8 || (size_t)pad > datalen) return 0;
    *out = buf; *outlen = datalen - (size_t)pad; return 1;
  }
  if (datalen == 0 || datalen % 16 != 0) return 0;
  uint8_t *buf = dup_bytes(data, datalen);
  jc_aes_cbc(0, key, keylen, iv, buf, datalen);
  int pad = buf[datalen - 1]; if (pad < 1 || pad > 16 || (size_t)pad > datalen) return 0;
  for (int i = 0; i < pad; i++) if (buf[datalen - 1 - (size_t)i] != (uint8_t)pad) return 0;
  *out = buf; *outlen = datalen - (size_t)pad; return 1;
}
static void pbe2_encrypt(const uint8_t *pw, size_t pwlen, const uint8_t *plain, size_t plen, JcBuf *alg_der, JcBuf *cipher_out) {
  uint8_t salt[20], iv[16]; jc_random_bytes(salt, 20); jc_random_bytes(iv, 16);
  int iter = 10000; uint8_t key[32];
  jc_pbkdf2(JC_HASH_SHA256, pw, pwlen, salt, 20, iter, key, 32);
  size_t pad = 16 - (plen % 16); uint8_t *buf = (uint8_t *)GC_MALLOC(plen + pad);
  memcpy(buf, plain, plen); memset(buf + plen, (int)pad, pad);
  jc_aes_cbc(1, key, 32, iv, buf, plen + pad);
  JcBuf params_body = {0};
  JcBuf salt_tlv = {0}; jc_der_tlv(&salt_tlv, 0x04, salt, 20); jc_buf_put(&params_body, salt_tlv.data, salt_tlv.len);
  uint8_t itb[2] = {(uint8_t)(iter >> 8), (uint8_t)iter};
  JcBuf ittmp = {0}; jc_der_uint(&ittmp, itb, 2); jc_buf_put(&params_body, ittmp.data, ittmp.len);
  JcBuf prf_alg = {0}; jc_der_oid(&prf_alg, OID_HMAC_SHA256, sizeof OID_HMAC_SHA256);
  JcBuf prf_null = {0}; jc_der_tlv(&prf_null, 0x05, NULL, 0);
  JcBuf prf_seq = {0}; jc_buf_put(&prf_seq, prf_alg.data, prf_alg.len); jc_buf_put(&prf_seq, prf_null.data, prf_null.len);
  JcBuf prf_wrap = {0}; jc_der_wrap(&prf_wrap, 0x30, &prf_seq);
  jc_buf_put(&params_body, prf_wrap.data, prf_wrap.len);
  JcBuf pbkdf2_wrap = {0}; jc_der_wrap(&pbkdf2_wrap, 0x30, &params_body);
  JcBuf kdf_alg = {0}; jc_der_oid(&kdf_alg, OID_PBKDF2, sizeof OID_PBKDF2);
  jc_buf_put(&kdf_alg, pbkdf2_wrap.data, pbkdf2_wrap.len);
  JcBuf kdf_seq = {0}; jc_der_wrap(&kdf_seq, 0x30, &kdf_alg);
  JcBuf enc_alg = {0}; jc_der_oid(&enc_alg, OID_AES256_CBC, sizeof OID_AES256_CBC);
  JcBuf iv_wrap = {0}; jc_der_tlv(&iv_wrap, 0x04, iv, 16); jc_buf_put(&enc_alg, iv_wrap.data, iv_wrap.len);
  JcBuf enc_seq = {0}; jc_der_wrap(&enc_seq, 0x30, &enc_alg);
  JcBuf pbes2_params = {0}; jc_buf_put(&pbes2_params, kdf_seq.data, kdf_seq.len); jc_buf_put(&pbes2_params, enc_seq.data, enc_seq.len);
  JcBuf pbes2_seq = {0}; jc_der_wrap(&pbes2_seq, 0x30, &pbes2_params);
  JcBuf pbes2_alg = {0}; jc_der_oid(&pbes2_alg, OID_PBES2, sizeof OID_PBES2); jc_buf_put(&pbes2_alg, pbes2_seq.data, pbes2_seq.len);
  jc_der_wrap(alg_der, 0x30, &pbes2_alg);
  jc_buf_put(cipher_out, buf, plen + pad);
}
static uint8_t *decrypt_pkcs8_blob(const uint8_t *der, size_t len, const uint8_t *pw, size_t pwlen, size_t *outlen) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(der, len, &off, 0x30, &seq, &seqlen)) return NULL;
  size_t p = 0; const uint8_t *alg; size_t alglen;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &alg, &alglen)) { *outlen = len; return dup_bytes(der, len); }
  const uint8_t *v; size_t l;
  if (jc_der_expect(seq, seqlen, &p, 0x04, &v, &l)) {
    uint8_t *plain = NULL; size_t plainlen = 0;
    size_t ap = 0; const uint8_t *oid; size_t oidlen;
    if (jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen) && jc_der_oid_eq(oid, oidlen, OID_JDK_KEYPROT, sizeof OID_JDK_KEYPROT))
      return jks_recover_key(der, len, pw, pwlen, outlen);
    if (pbe2_decrypt(alg, alglen, v, l, pw, pwlen, &plain, &plainlen)) { *outlen = plainlen; return plain; }
    return NULL;
  }
  *outlen = len; return dup_bytes(der, len);
}

int64_t jc_keystore_getDefaultType(void) {
  int64_t v = jc_security_getProperty(jc_cstr("keystore.type"));
  return v != 0 ? v : jc_cstr("pkcs12");
}
int64_t jc_keystore_getInstance(int64_t typeStr) {
  char *t = jc_utf8(typeStr); if (!t) jc_throw_sec("java/security/KeyStoreException", "Null type");
  char up[16]; size_t j = 0;
  for (const char *p = t; *p && j < 15; p++) { char c = *p; if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A'); up[j++] = c; }
  up[j] = 0;
  if (strcmp(up, "JKS") != 0 && strcmp(up, "PKCS12") != 0) jc_throw_sec("java/security/KeyStoreException", "Unsupported KeyStore type");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/KeyStore"));
  JcKeyStore *ks = (JcKeyStore *)GC_MALLOC(sizeof(JcKeyStore)); memset(ks, 0, sizeof *ks);
  snprintf(ks->type, sizeof ks->type, "%s", up); *(JcKeyStore **)((char *)o + 8) = ks; return (int64_t)(intptr_t)o;
}
int64_t jc_keystore_getInstance_provider(int64_t type, int64_t p) {
  jc_security_validate_provider(p, "KeyStore", jc_utf8(type), NULL);
  return jc_keystore_getInstance(type);
}
int64_t jc_keystore_getType(int64_t o) { return jc_cstr(ks_of(o)->type); }

static void jks_read_utf(const uint8_t *d, size_t len, size_t *off, char **out) {
  if (*off + 2 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
  int n = (d[*off] << 8) | d[*off + 1]; *off += 2;
  if (*off + (size_t)n > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)n + 1); size_t o = 0;
  for (int i = 0; i < n; i++) {
    uint8_t c = d[*off + i];
    if (c == 0xC0 && i + 1 < n && d[*off + i + 1] == 0x80) { tmp[o++] = 0; i++; } else tmp[o++] = c;
  }
  tmp[o] = 0; *out = (char *)tmp; *off += (size_t)n;
}
static void jks_write_utf(JcBuf *b, const char *s) {
  size_t n = strlen(s); JcBuf tmp = {0};
  for (size_t i = 0; i < n; i++) { if (s[i] == 0) { jc_buf_byte(&tmp, 0xC0); jc_buf_byte(&tmp, 0x80); } else jc_buf_byte(&tmp, (uint8_t)s[i]); }
  jc_buf_u16be(b, (uint32_t)tmp.len); jc_buf_put(b, tmp.data, tmp.len);
}
static uint32_t rd_u32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint64_t rd_u64(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | p[i]; return v; }
static void jks_load(JcKeyStore *ks, const uint8_t *d, size_t len, const uint8_t *pw, size_t pwlen, int has_pw) {
  if (len < 12) jc_throw_sec("java/io/IOException", "Invalid keystore format");
  size_t off = 0; if (rd_u32(d + off) != 0xFEEDFEEDu) jc_throw_sec("java/io/IOException", "Invalid keystore format"); off += 4;
  uint32_t ver = rd_u32(d + off); off += 4;
  if (ver != 1 && ver != 2) jc_throw_sec("java/io/IOException", "Invalid keystore format");
  ks_free_entries(ks); uint32_t count = rd_u32(d + off); off += 4;
  for (uint32_t i = 0; i < count; i++) {
    if (off + 4 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
    uint32_t tag = rd_u32(d + off); off += 4; char *alias = NULL; jks_read_utf(d, len, &off, &alias);
    if (off + 8 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
    int64_t date = (int64_t)rd_u64(d + off); off += 8;
    if (tag == 1) {
      if (off + 4 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
      uint32_t plen = rd_u32(d + off); off += 4;
      if (off + plen > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
      KsEntry *e = ks_add(ks, alias, 1); e->date_ms = date; e->protected_key = dup_bytes(d + off, plen); e->protected_len = plen; off += plen;
      if (off + 4 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
      uint32_t nchain = rd_u32(d + off); off += 4; e->chain_len = (int)nchain;
      e->chain = (CertBlob *)GC_MALLOC(sizeof(CertBlob) * (nchain ? nchain : 1));
      for (uint32_t j = 0; j < nchain; j++) {
        char *ctype = NULL; if (ver == 2) jks_read_utf(d, len, &off, &ctype);
        if (off + 4 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
        uint32_t clen = rd_u32(d + off); off += 4;
        if (off + clen > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
        e->chain[j].der = dup_bytes(d + off, clen); e->chain[j].len = clen; off += clen;
      }
    } else if (tag == 2) {
      char *ctype = NULL; if (ver == 2) jks_read_utf(d, len, &off, &ctype);
      if (off + 4 > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
      uint32_t clen = rd_u32(d + off); off += 4;
      if (off + clen > len) jc_throw_sec("java/io/IOException", "Truncated keystore");
      KsEntry *e = ks_add(ks, alias, 2); e->date_ms = date; e->cert.der = dup_bytes(d + off, clen); e->cert.len = clen; off += clen;
    } else jc_throw_sec("java/io/IOException", "Unrecognized keystore entry");
  }
  if (has_pw) {
    if (off + 20 > len) jc_throw_sec("java/io/IOException", "Invalid keystore format");
    JcBuf hb = {0}; jc_buf_put(&hb, pw, pwlen);
    const char *extra = "Mighty Aphrodite"; jc_buf_put(&hb, extra, strlen(extra)); jc_buf_put(&hb, d, off);
    uint8_t digest[20]; jc_hash_data(JC_HASH_SHA1, hb.data, hb.len, digest);
    if (memcmp(digest, d + off, 20) != 0) jc_throw_sec("java/io/IOException", "Keystore was tampered with, or password was incorrect");
  }
}
static void jks_store(JcKeyStore *ks, JcBuf *out, const uint8_t *pw, size_t pwlen) {
  JcBuf body = {0}; jc_buf_u32be(&body, 0xFEEDFEEDu); jc_buf_u32be(&body, 2); jc_buf_u32be(&body, (uint32_t)ks->count);
  for (int i = 0; i < ks->count; i++) {
    KsEntry *e = &ks->entries[i];
    if (e->type == 1) {
      jc_buf_u32be(&body, 1); jks_write_utf(&body, e->alias); jc_buf_u64be(&body, (uint64_t)e->date_ms);
      uint8_t *prot = e->protected_key; size_t protlen = e->protected_len;
      if (!prot && e->key) { int64_t enc = jc_key_encode_obj(e->key); jc_array *a = jc_bytes_obj(enc); prot = jks_protect_key((const uint8_t *)a->data, (size_t)a->length, pw, pwlen, &protlen); }
      jc_buf_u32be(&body, (uint32_t)protlen); jc_buf_put(&body, prot, protlen);
      jc_buf_u32be(&body, (uint32_t)e->chain_len);
      for (int j = 0; j < e->chain_len; j++) { jks_write_utf(&body, "X.509"); jc_buf_u32be(&body, (uint32_t)e->chain[j].len); jc_buf_put(&body, e->chain[j].der, e->chain[j].len); }
    } else {
      jc_buf_u32be(&body, 2); jks_write_utf(&body, e->alias); jc_buf_u64be(&body, (uint64_t)e->date_ms);
      jks_write_utf(&body, "X.509"); jc_buf_u32be(&body, (uint32_t)e->cert.len); jc_buf_put(&body, e->cert.der, e->cert.len);
    }
  }
  JcBuf hb = {0}; jc_buf_put(&hb, pw, pwlen);
  const char *extra = "Mighty Aphrodite"; jc_buf_put(&hb, extra, strlen(extra)); jc_buf_put(&hb, body.data, body.len);
  uint8_t digest[20]; jc_hash_data(JC_HASH_SHA1, hb.data, hb.len, digest); jc_buf_put(&body, digest, 20);
  jc_buf_put(out, body.data, body.len);
}

static void bmp_to_utf8(const uint8_t *v, size_t n, char **out) {
  JcBuf b = {0};
  for (size_t i = 0; i + 1 < n; i += 2) {
    uint32_t c = ((uint32_t)v[i] << 8) | v[i + 1];
    if (c < 0x80) jc_buf_byte(&b, (uint8_t)c);
    else if (c < 0x800) { jc_buf_byte(&b, (uint8_t)(0xC0 | (c >> 6))); jc_buf_byte(&b, (uint8_t)(0x80 | (c & 0x3F))); }
    else { jc_buf_byte(&b, (uint8_t)(0xE0 | (c >> 12))); jc_buf_byte(&b, (uint8_t)(0x80 | ((c >> 6) & 0x3F))); jc_buf_byte(&b, (uint8_t)(0x80 | (c & 0x3F))); }
  }
  char *r = (char *)GC_MALLOC(b.len + 1); if (b.len) memcpy(r, b.data, b.len); r[b.len] = 0; *out = r;
}
static const uint8_t *parse_cert_bag(const uint8_t *val, size_t len, size_t *certlen) {
  size_t p = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(val, len, &p, 0x30, &seq, &seqlen)) return NULL;
  size_t sp = 0; const uint8_t *oid; size_t oidlen;
  if (!jc_der_expect(seq, seqlen, &sp, 0x06, &oid, &oidlen)) return NULL;
  if (!jc_der_oid_eq(oid, oidlen, OID_X509_CERT, sizeof OID_X509_CERT)) return NULL;
  const uint8_t *cv; size_t cvlen;
  if (!jc_der_expect(seq, seqlen, &sp, 0xa0, &cv, &cvlen)) return NULL;
  size_t cp = 0; const uint8_t *cert; size_t cl;
  if (!jc_der_expect(cv, cvlen, &cp, 0x04, &cert, &cl)) return NULL;
  *certlen = cl; return cert;
}
typedef struct { char *alias; uint8_t *key_id; size_t key_id_len; CertBlob cert; } P12Cert;
static void p12_load_safe_contents(JcKeyStore *ks, const uint8_t *sc, size_t sclen, const uint8_t *pw, size_t pwlen, int has_pw, P12Cert **certs, int *ncerts, int *capcerts) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(sc, sclen, &off, 0x30, &seq, &seqlen)) return;
  size_t p = 0;
  while (p < seqlen) {
    const uint8_t *bag; size_t baglen;
    if (!jc_der_expect(seq, seqlen, &p, 0x30, &bag, &baglen)) break;
    size_t bp = 0; const uint8_t *oid; size_t oidlen;
    if (!jc_der_expect(bag, baglen, &bp, 0x06, &oid, &oidlen)) continue;
    const uint8_t *val; size_t vallen;
    if (!jc_der_expect(bag, baglen, &bp, 0xa0, &val, &vallen)) continue;
    char *alias = NULL; uint8_t *key_id = NULL; size_t key_id_len = 0;
    while (bp < baglen) {
      const uint8_t *attrs; size_t attrslen;
      if (!jc_der_expect(bag, baglen, &bp, 0x31, &attrs, &attrslen)) break;
      size_t ap = 0;
      while (ap < attrslen) {
        const uint8_t *attr; size_t attrlen;
        if (!jc_der_expect(attrs, attrslen, &ap, 0x30, &attr, &attrlen)) break;
        size_t xp = 0; const uint8_t *aoid; size_t aoidlen;
        if (!jc_der_expect(attr, attrlen, &xp, 0x06, &aoid, &aoidlen)) continue;
        const uint8_t *vals; size_t valslen;
        if (!jc_der_expect(attr, attrlen, &xp, 0x31, &vals, &valslen)) continue;
        size_t vp = 0; int tag; const uint8_t *v; size_t vl;
        if (!jc_der_read(vals, valslen, &vp, &tag, &v, &vl)) continue;
        if (jc_der_oid_eq(aoid, aoidlen, OID_FRIENDLY, sizeof OID_FRIENDLY)) {
          if (tag == 0x1e) bmp_to_utf8(v, vl, &alias);
          else { char *tmp = (char *)GC_MALLOC(vl + 1); memcpy(tmp, v, vl); tmp[vl] = 0; alias = tmp; }
        } else if (jc_der_oid_eq(aoid, aoidlen, OID_LOCALKEYID, sizeof OID_LOCALKEYID)) {
          if (tag == 0x04) { key_id = dup_bytes(v, vl); key_id_len = vl; }
        }
      }
    }
    if (jc_der_oid_eq(oid, oidlen, OID_CERTBAG, sizeof OID_CERTBAG)) {
      size_t clen = 0; const uint8_t *cert = parse_cert_bag(val, vallen, &clen);
      if (cert) {
        if (*ncerts == *capcerts) {
          int cap = *capcerts ? *capcerts * 2 : 8;
          P12Cert *nc = (P12Cert *)GC_MALLOC(sizeof(P12Cert) * (size_t)cap);
          if (*ncerts) memcpy(nc, *certs, sizeof(P12Cert) * (size_t)*ncerts);
          *certs = nc; *capcerts = cap;
        }
        P12Cert *pc = &(*certs)[(*ncerts)++]; memset(pc, 0, sizeof *pc);
        pc->alias = alias; pc->key_id = key_id; pc->key_id_len = key_id_len;
        pc->cert.der = dup_bytes(cert, clen); pc->cert.len = clen;
      }
    } else if (jc_der_oid_eq(oid, oidlen, OID_SHUROUDED, sizeof OID_SHUROUDED) || jc_der_oid_eq(oid, oidlen, OID_KEYBAG, sizeof OID_KEYBAG)) {
      const uint8_t *blob = val; size_t blollen = vallen; size_t plainlen = 0; uint8_t *plain = NULL;
      if (jc_der_oid_eq(oid, oidlen, OID_KEYBAG, sizeof OID_KEYBAG)) { plain = dup_bytes(blob, blollen); plainlen = blollen; }
      else if (has_pw) plain = decrypt_pkcs8_blob(blob, blollen, pw, pwlen, &plainlen);
      if (plain) {
        JcKey *key = NULL;
        if (jc_key_parse_pkcs8(plain, plainlen, &key)) {
          KsEntry *e = ks_add(ks, alias ? alias : "", 1); e->key = key;
          if (key_id && key_id_len <= (int)sizeof e->key_id) { memcpy(e->key_id, key_id, key_id_len); e->key_id_len = (int)key_id_len; }
        }
      }
    }
  }
}
static void link_p12_certs(JcKeyStore *ks, P12Cert *certs, int ncerts) {
  for (int i = 0; i < ncerts; i++) {
    P12Cert *pc = &certs[i]; KsEntry *target = NULL;
    if (pc->key_id && pc->key_id_len > 0) {
      for (int e = 0; e < ks->count; e++) {
        KsEntry *ke = &ks->entries[e];
        if (ke->type == 1 && ke->key_id_len == (int)pc->key_id_len && memcmp(ke->key_id, pc->key_id, pc->key_id_len) == 0) { target = ke; break; }
      }
    }
    if (!target && pc->alias) { KsEntry *ke = ks_find(ks, pc->alias); if (ke && ke->type == 1) target = ke; }
    if (!target) {
      for (int e = 0; e < ks->count && !target; e++) {
        KsEntry *ke = &ks->entries[e];
        if (ke->type != 1 || ke->chain_len <= 0) continue;
        int duplicate = 0;
        for (int j = 0; j < ke->chain_len; j++) {
          if (ke->chain[j].len == pc->cert.len &&
              memcmp(ke->chain[j].der, pc->cert.der, pc->cert.len) == 0) {
            duplicate = 1;
            break;
          }
        }
        if (duplicate) continue;
        CertBlob *last = &ke->chain[ke->chain_len - 1];
        if (jc_x509_der_issuer_matches_cert_subject(last->der, last->len, pc->cert.der, pc->cert.len))
          target = ke;
      }
    }
    if (target) {
      CertBlob *nc = (CertBlob *)GC_MALLOC(sizeof(CertBlob) * (size_t)(target->chain_len + 1));
      if (target->chain_len > 0) memcpy(nc, target->chain, sizeof(CertBlob) * (size_t)target->chain_len);
      nc[target->chain_len] = pc->cert; target->chain = nc; target->chain_len++;
    } else {
      char al[64]; if (pc->alias) snprintf(al, sizeof al, "%s", pc->alias); else snprintf(al, sizeof al, "cert-%d", i);
      KsEntry *e = ks_add(ks, al, 2); e->cert = pc->cert;
    }
  }
}
static int parse_p12_mac(const uint8_t *macdata, size_t len, const uint8_t *pw, size_t pwlen, const uint8_t *authsafe, size_t authsafelen) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(macdata, len, &off, 0x30, &seq, &seqlen)) return 0;
  size_t p = 0; const uint8_t *di; size_t dilen; const uint8_t *salt; size_t saltlen;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &di, &dilen)) return 0;
  if (!jc_der_expect(seq, seqlen, &p, 0x04, &salt, &saltlen)) return 0;
  int iter = 1;
  if (p < seqlen) { int tag; const uint8_t *v; size_t vl; if (jc_der_read(seq, seqlen, &p, &tag, &v, &vl) && tag == 0x02) iter = (int)jc_der_uint_u64(v, vl); }
  size_t dp = 0; const uint8_t *alg; size_t alglen; const uint8_t *want; size_t wantlen;
  if (!jc_der_expect(di, dilen, &dp, 0x30, &alg, &alglen)) return 0;
  if (!jc_der_expect(di, dilen, &dp, 0x04, &want, &wantlen)) return 0;
  size_t ap = 0; const uint8_t *oid; size_t oidlen;
  if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) return 0;
  int algid = JC_HASH_SHA1;
  if (jc_der_oid_eq(oid, oidlen, OID_SHA1, sizeof OID_SHA1)) algid = JC_HASH_SHA1;
  else if (jc_der_oid_eq(oid, oidlen, OID_SHA256, sizeof OID_SHA256)) algid = JC_HASH_SHA256;
  else if (jc_der_oid_eq(oid, oidlen, OID_SHA384, sizeof OID_SHA384)) algid = JC_HASH_SHA384;
  else if (jc_der_oid_eq(oid, oidlen, OID_SHA512, sizeof OID_SHA512)) algid = JC_HASH_SHA512;
  uint8_t *p16 = (uint8_t *)GC_MALLOC(pwlen + 2); if (pwlen) memcpy(p16, pw, pwlen); p16[pwlen] = 0; p16[pwlen + 1] = 0;
  uint8_t key[64], mac[64];
  jc_pkcs12_kdf(algid, 3, p16, pwlen, salt, saltlen, iter, key, (size_t)jc_hash_size(algid));
  jc_hmac_data(algid, key, (size_t)jc_hash_size(algid), authsafe, authsafelen, mac);
  return wantlen == (size_t)jc_hash_size(algid) && memcmp(want, mac, wantlen) == 0;
}
static void pkcs12_load(JcKeyStore *ks, const uint8_t *d, size_t len, const uint8_t *pw8, size_t pw8len, const uint8_t *pw16, size_t pw16len, int has_pw) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(d, len, &off, 0x30, &seq, &seqlen)) jc_throw_sec("java/io/IOException", "Invalid PKCS12 keystore");
  size_t p = 0; const uint8_t *v; size_t vl;
  if (!jc_der_expect(seq, seqlen, &p, 0x02, &v, &vl) || jc_der_uint_u64(v, vl) != 3)
    jc_throw_sec("java/io/IOException", "PKCS12 keystore not in version 3 format");
  const uint8_t *authci; size_t authcilen;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &authci, &authcilen)) jc_throw_sec("java/io/IOException", "Invalid PKCS12 authSafe");
  size_t ap = 0; const uint8_t *aoid; size_t aoidlen;
  if (!jc_der_expect(authci, authcilen, &ap, 0x06, &aoid, &aoidlen)) jc_throw_sec("java/io/IOException", "Invalid authSafe");
  if (!jc_der_oid_eq(aoid, aoidlen, OID_DATA, sizeof OID_DATA)) jc_throw_sec("java/io/IOException", "public key protected PKCS12 not supported");
  const uint8_t *a0; size_t a0len;
  if (!jc_der_expect(authci, authcilen, &ap, 0xa0, &a0, &a0len)) jc_throw_sec("java/io/IOException", "Invalid authSafe");
  size_t a0p = 0; const uint8_t *authsafe; size_t authsafelen;
  if (!jc_der_expect(a0, a0len, &a0p, 0x04, &authsafe, &authsafelen)) jc_throw_sec("java/io/IOException", "Invalid authSafe");
  if (p < seqlen) {
    size_t mstart = p; int tag;
    if (!jc_der_read(seq, seqlen, &p, &tag, &v, &vl) || tag != 0x30) jc_throw_sec("java/io/IOException", "Invalid PKCS12 MacData");
    if (has_pw && !parse_p12_mac(seq + mstart, (size_t)(p - mstart), pw16, pw16len, authsafe, authsafelen))
      jc_throw_sec("java/io/IOException", "failed to decrypt safe contents entry");
  }
  ks_free_entries(ks); P12Cert *certs = NULL; int ncerts = 0, capcerts = 0;
  size_t as = 0; const uint8_t *aseq; size_t aseqlen;
  if (!jc_der_expect(authsafe, authsafelen, &as, 0x30, &aseq, &aseqlen)) jc_throw_sec("java/io/IOException", "Invalid AuthenticatedSafe");
  size_t q = 0;
  while (q < aseqlen) {
    const uint8_t *ci; size_t cilen;
    if (!jc_der_expect(aseq, aseqlen, &q, 0x30, &ci, &cilen)) break;
    size_t cp = 0; const uint8_t *oid; size_t oidlen; const uint8_t *c0; size_t c0len;
    if (!jc_der_expect(ci, cilen, &cp, 0x06, &oid, &oidlen)) break;
    if (!jc_der_expect(ci, cilen, &cp, 0xa0, &c0, &c0len)) break;
    if (jc_der_oid_eq(oid, oidlen, OID_DATA, sizeof OID_DATA)) {
      size_t dp = 0; const uint8_t *content; size_t contentlen;
      if (jc_der_expect(c0, c0len, &dp, 0x04, &content, &contentlen))
        p12_load_safe_contents(ks, content, contentlen, pw8, pw8len, has_pw, &certs, &ncerts, &capcerts);
    } else if (jc_der_oid_eq(oid, oidlen, OID_ENCRYPTED_DATA, sizeof OID_ENCRYPTED_DATA)) {
      size_t ep = 0; const uint8_t *ed; size_t edlen;
      if (!jc_der_expect(c0, c0len, &ep, 0x30, &ed, &edlen)) continue;
      size_t xp = 0; const uint8_t *vver; size_t vverlen, *unused = NULL; (void)unused;
      if (!jc_der_expect(ed, edlen, &xp, 0x02, &vver, &vverlen)) continue;
      const uint8_t *eci; size_t ecilen;
      if (!jc_der_expect(ed, edlen, &xp, 0x30, &eci, &ecilen)) continue;
      size_t yp = 0; const uint8_t *coid; size_t coidlen, *unused2 = NULL; (void)unused2;
      if (!jc_der_expect(eci, ecilen, &yp, 0x06, &coid, &coidlen)) continue;
      const uint8_t *alg; size_t alglen; const uint8_t *enc; size_t enclen; int tag;
      if (!jc_der_expect(eci, ecilen, &yp, 0x30, &alg, &alglen)) continue;
      if (!jc_der_read(eci, ecilen, &yp, &tag, &enc, &enclen)) continue;
      if (!has_pw) continue;
      uint8_t *plain = NULL; size_t plainlen = 0;
      if (!pbe2_decrypt(alg, alglen, enc, enclen, pw8, pw8len, &plain, &plainlen))
        jc_throw_sec("java/io/IOException", "keystore password was incorrect");
      p12_load_safe_contents(ks, plain, plainlen, pw8, pw8len, has_pw, &certs, &ncerts, &capcerts);
    }
  }
  link_p12_certs(ks, certs, ncerts);
}

static void p12_write_bag_attrs(JcBuf *bag, const char *alias, const uint8_t *keyid, size_t keyidlen, int trusted) {
  JcBuf attrs_body = {0};
  JcBuf fn_seq = {0}; jc_der_oid(&fn_seq, OID_FRIENDLY, sizeof OID_FRIENDLY);
  size_t al = strlen(alias); uint8_t *bmp = (uint8_t *)GC_MALLOC(al * 2 + 1);
  for (size_t i = 0; i < al; i++) { bmp[2*i] = 0; bmp[2*i+1] = (uint8_t)alias[i]; }
  JcBuf bt = {0}; jc_der_tlv(&bt, 0x1e, bmp, al * 2);
  JcBuf setv = {0}; jc_der_wrap(&setv, 0x31, &bt);
  JcBuf attr = {0}; jc_buf_put(&attr, fn_seq.data, fn_seq.len); jc_buf_put(&attr, setv.data, setv.len);
  JcBuf aseq = {0}; jc_der_wrap(&aseq, 0x30, &attr); jc_buf_put(&attrs_body, aseq.data, aseq.len);
  if (keyid && keyidlen > 0) {
    JcBuf lk = {0}; jc_der_oid(&lk, OID_LOCALKEYID, sizeof OID_LOCALKEYID);
    JcBuf oct = {0}; jc_der_tlv(&oct, 0x04, keyid, keyidlen);
    JcBuf lset = {0}; jc_der_wrap(&lset, 0x31, &oct);
    JcBuf lattr = {0}; jc_buf_put(&lattr, lk.data, lk.len); jc_buf_put(&lattr, lset.data, lset.len);
    JcBuf lseq = {0}; jc_der_wrap(&lseq, 0x30, &lattr); jc_buf_put(&attrs_body, lseq.data, lseq.len);
  }
  if (trusted) {
    JcBuf toid = {0}; jc_der_oid(&toid, OID_TRUSTED_USAGE, sizeof OID_TRUSTED_USAGE);
    JcBuf uoid = {0}; jc_der_oid(&uoid, OID_ANY_USAGE, sizeof OID_ANY_USAGE);
    JcBuf uset = {0}; jc_der_wrap(&uset, 0x31, &uoid);
    JcBuf tattr = {0}; jc_buf_put(&tattr, toid.data, toid.len); jc_buf_put(&tattr, uset.data, uset.len);
    JcBuf tseq = {0}; jc_der_wrap(&tseq, 0x30, &tattr); jc_buf_put(&attrs_body, tseq.data, tseq.len);
  }
  JcBuf all = {0}; jc_der_wrap(&all, 0x31, &attrs_body); jc_buf_put(bag, all.data, all.len);
}
static void add_cert_bag(JcBuf *certbags, const char *alias, const CertBlob *cert, const uint8_t *keyid, size_t keyidlen, int trusted) {
  JcBuf cb = {0}; jc_der_oid(&cb, OID_X509_CERT, sizeof OID_X509_CERT);
  JcBuf co = {0}; jc_der_tlv(&co, 0x04, cert->der, cert->len);
  JcBuf cv = {0}; jc_der_wrap(&cv, 0xa0, &co); jc_buf_put(&cb, cv.data, cv.len);
  JcBuf cbs = {0}; jc_der_wrap(&cbs, 0x30, &cb);
  JcBuf body = {0}; jc_der_oid(&body, OID_CERTBAG, sizeof OID_CERTBAG);
  JcBuf bw = {0}; jc_der_wrap(&bw, 0xa0, &cbs); jc_buf_put(&body, bw.data, bw.len);
  p12_write_bag_attrs(&body, alias, keyid, keyidlen, trusted);
  JcBuf bag = {0}; jc_der_wrap(&bag, 0x30, &body); jc_buf_put(certbags, bag.data, bag.len);
}
static void pkcs12_store(JcKeyStore *ks, JcBuf *out, const uint8_t *pw8, size_t pw8len, const uint8_t *pw16, size_t pw16len) {
  JcBuf keybags = {0}, certbags = {0}; int keycount = 0, certcount = 0;
  for (int i = 0; i < ks->count; i++) {
    KsEntry *e = &ks->entries[i];
    if (e->type == 1) {
      keycount++;
      if (e->key_id_len == 0) { e->key_id_len = 16; jc_random_bytes(e->key_id, 16); }
      int64_t enc = 0;
      if (e->key) enc = jc_key_encode_obj(e->key);
      else if (e->protected_key) {
        size_t plen = 0; uint8_t *plain = decrypt_pkcs8_blob(e->protected_key, e->protected_len, pw16, pw16len, &plen);
        if (plain) enc = jc_new_bytes(plain, plen);
      }
      if (!enc) enc = jc_new_bytes(NULL, 0);
      jc_array *kb = jc_bytes_obj(enc);
      JcBuf alg = {0}, cipher = {0};
      pbe2_encrypt(pw8, pw8len, (const uint8_t *)kb->data, (size_t)kb->length, &alg, &cipher);
      JcBuf body = {0}; jc_buf_put(&body, alg.data, alg.len);
      JcBuf oct = {0}; jc_der_tlv(&oct, 0x04, cipher.data, cipher.len); jc_buf_put(&body, oct.data, oct.len);
      JcBuf epki = {0}; jc_der_wrap(&epki, 0x30, &body);
      JcBuf bagb = {0}; jc_der_oid(&bagb, OID_SHUROUDED, sizeof OID_SHUROUDED);
      JcBuf vw = {0}; jc_der_wrap(&vw, 0xa0, &epki); jc_buf_put(&bagb, vw.data, vw.len);
      p12_write_bag_attrs(&bagb, e->alias, e->key_id, (size_t)e->key_id_len, 0);
      JcBuf bag = {0}; jc_der_wrap(&bag, 0x30, &bagb); jc_buf_put(&keybags, bag.data, bag.len);
      for (int j = 0; j < e->chain_len; j++) { certcount++; add_cert_bag(&certbags, e->alias, &e->chain[j], e->key_id, (size_t)e->key_id_len, 0); }
    } else { certcount++; add_cert_bag(&certbags, e->alias, &e->cert, NULL, 0, 1); }
  }
  JcBuf authsafe_body = {0};
  if (keycount > 0) {
    JcBuf ksc = {0}; jc_der_wrap(&ksc, 0x30, &keybags);
    JcBuf oct = {0}; jc_der_tlv(&oct, 0x04, ksc.data, ksc.len);
    JcBuf c0 = {0}; jc_der_wrap(&c0, 0xa0, &oct);
    JcBuf ci_body = {0}; jc_der_oid(&ci_body, OID_DATA, sizeof OID_DATA); jc_buf_put(&ci_body, c0.data, c0.len);
    JcBuf ci = {0}; jc_der_wrap(&ci, 0x30, &ci_body); jc_buf_put(&authsafe_body, ci.data, ci.len);
  }
  if (certcount > 0) {
    JcBuf csc = {0}; jc_der_wrap(&csc, 0x30, &certbags);
    JcBuf alg = {0}, cipher = {0};
    pbe2_encrypt(pw8, pw8len, csc.data, csc.len, &alg, &cipher);
    JcBuf eci_body = {0}; jc_der_oid(&eci_body, OID_DATA, sizeof OID_DATA);
    jc_buf_put(&eci_body, alg.data, alg.len);
    JcBuf ew = {0}; jc_der_tlv(&ew, 0x80, cipher.data, cipher.len); jc_buf_put(&eci_body, ew.data, ew.len);
    JcBuf eci = {0}; jc_der_wrap(&eci, 0x30, &eci_body);
    JcBuf ed_body = {0}; jc_der_uint(&ed_body, NULL, 0); jc_buf_put(&ed_body, eci.data, eci.len);
    JcBuf ed = {0}; jc_der_wrap(&ed, 0x30, &ed_body);
    JcBuf c0 = {0}; jc_der_wrap(&c0, 0xa0, &ed);
    JcBuf ci_body = {0}; jc_der_oid(&ci_body, OID_ENCRYPTED_DATA, sizeof OID_ENCRYPTED_DATA); jc_buf_put(&ci_body, c0.data, c0.len);
    JcBuf ci = {0}; jc_der_wrap(&ci, 0x30, &ci_body); jc_buf_put(&authsafe_body, ci.data, ci.len);
  }
  JcBuf authsafe = {0}; jc_der_wrap(&authsafe, 0x30, &authsafe_body);
  JcBuf outer_oct = {0}; jc_der_tlv(&outer_oct, 0x04, authsafe.data, authsafe.len);
  JcBuf outer_c0 = {0}; jc_der_wrap(&outer_c0, 0xa0, &outer_oct);
  JcBuf outer_ci_body = {0}; jc_der_oid(&outer_ci_body, OID_DATA, sizeof OID_DATA); jc_buf_put(&outer_ci_body, outer_c0.data, outer_c0.len);
  JcBuf outer_ci = {0}; jc_der_wrap(&outer_ci, 0x30, &outer_ci_body);
  uint8_t salt[20]; jc_random_bytes(salt, 20); int iter = 10000;
  uint8_t *p16 = (uint8_t *)GC_MALLOC(pw16len + 2); if (pw16len) memcpy(p16, pw16, pw16len); p16[pw16len] = 0; p16[pw16len + 1] = 0;
  uint8_t mkey[32], mac[32];
  jc_pkcs12_kdf(JC_HASH_SHA256, 3, p16, pw16len, salt, 20, iter, mkey, 32);
  jc_hmac_data(JC_HASH_SHA256, mkey, 32, authsafe.data, authsafe.len, mac);
  JcBuf alg = {0}; jc_der_oid(&alg, OID_SHA256, sizeof OID_SHA256); jc_der_tlv(&alg, 0x05, NULL, 0);
  JcBuf algseq = {0}; jc_der_wrap(&algseq, 0x30, &alg);
  JcBuf moct = {0}; jc_der_tlv(&moct, 0x04, mac, 32);
  JcBuf di = {0}; jc_buf_put(&di, algseq.data, algseq.len); jc_buf_put(&di, moct.data, moct.len);
  JcBuf dis = {0}; jc_der_wrap(&dis, 0x30, &di);
  JcBuf salt_oct = {0}; jc_der_tlv(&salt_oct, 0x04, salt, 20);
  JcBuf iterseq = {0}; jc_der_uint(&iterseq, (const uint8_t *)"\x27\x10", 2);
  JcBuf mac_body = {0}; jc_buf_put(&mac_body, dis.data, dis.len); jc_buf_put(&mac_body, salt_oct.data, salt_oct.len); jc_buf_put(&mac_body, iterseq.data, iterseq.len);
  JcBuf macdata = {0}; jc_der_wrap(&macdata, 0x30, &mac_body);
  JcBuf pfx_body = {0}; JcBuf ver = {0}; jc_der_uint(&ver, (const uint8_t *)"\x03", 1);
  jc_buf_put(&pfx_body, ver.data, ver.len); jc_buf_put(&pfx_body, outer_ci.data, outer_ci.len); jc_buf_put(&pfx_body, macdata.data, macdata.len);
  JcBuf pfx = {0}; jc_der_wrap(&pfx, 0x30, &pfx_body); jc_buf_put(out, pfx.data, pfx.len);
}

void jc_keystore_load(int64_t o, int64_t in, int64_t pwArr) {
  JcKeyStore *ks = ks_of(o); if (!in) return;
  size_t pw8len = 0, pw16len = 0; uint8_t *pw8 = chars_utf8(pwArr, &pw8len), *pw16 = chars_u16be(pwArr, &pw16len);
  int has_pw = pwArr != 0; ks->has_store_pw = has_pw; ks->store_pw_utf8 = pw8; ks->store_pw_utf8_len = pw8len; ks->store_pw_u16 = pw16; ks->store_pw_u16_len = pw16len;
  int64_t bytes = jc_is_read_all_bytes(in); jc_array *a = jc_bytes_obj(bytes);
  const uint8_t *d = (const uint8_t *)a->data; size_t len = (size_t)a->length;
  if (strcmp(ks->type, "JKS") == 0) jks_load(ks, d, len, pw16, pw16len, has_pw);
  else pkcs12_load(ks, d, len, pw8, pw8len, pw16, pw16len, has_pw);
}
void jc_keystore_store(int64_t o, int64_t outStream, int64_t pwArr) {
  JcKeyStore *ks = ks_of(o); if (!outStream) jc_throw_null();
  if (!pwArr) jc_throw_sec("java/lang/IllegalArgumentException", "password can't be null");
  size_t pw8len = 0, pw16len = 0; uint8_t *pw8 = chars_utf8(pwArr, &pw8len), *pw16 = chars_u16be(pwArr, &pw16len);
  JcBuf out = {0};
  if (strcmp(ks->type, "JKS") == 0) jks_store(ks, &out, pw16, pw16len);
  else pkcs12_store(ks, &out, pw8, pw8len, pw16, pw16len);
  jc_stream_write_bytes(outStream, out.data, (int32_t)out.len);
}
int32_t jc_keystore_size(int64_t o) { return ks_of(o)->count; }
int32_t jc_keystore_containsAlias(int64_t o, int64_t alias) { return ks_find(ks_of(o), jc_utf8(alias)) != NULL; }
int32_t jc_keystore_isKeyEntry(int64_t o, int64_t alias) { KsEntry *e = ks_find(ks_of(o), jc_utf8(alias)); return e && e->type == 1; }
int32_t jc_keystore_isCertificateEntry(int64_t o, int64_t alias) { KsEntry *e = ks_find(ks_of(o), jc_utf8(alias)); return e && e->type == 2; }
int64_t jc_keystore_aliases(int64_t o) {
  JcKeyStore *ks = ks_of(o); jc_object *list = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t listId = (int64_t)(intptr_t)list; jc_list_init(listId);
  for (int i = 0; i < ks->count; i++) jc_list_add(listId, jc_cstr(ks->entries[i].alias));
  jc_object *en = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  *(int64_t *)((char *)en + 8) = listId; *(int32_t *)((char *)en + 16) = 0; return (int64_t)(intptr_t)en;
}
int64_t jc_keystore_getKey(int64_t o, int64_t aliasStr, int64_t pwArr) {
  JcKeyStore *ks = ks_of(o); KsEntry *e = ks_find(ks, jc_utf8(aliasStr)); if (!e || e->type != 1) return 0;
  if (e->key) return (e->key->kind == JC_KEY_RSA_PRIV || e->key->kind == JC_KEY_EC_PRIV) ? jc_key_private_obj(jc_key_clone(e->key)) : jc_key_secret_obj(e->key->secret, e->key->secret_len, e->key->alg);
  size_t pw16len = 0; uint8_t *pw16 = chars_u16be(pwArr, &pw16len);
  if (!pw16 && ks->has_store_pw) { pw16 = ks->store_pw_u16; pw16len = ks->store_pw_u16_len; }
  if (!pw16) jc_throw_sec("java/security/UnrecoverableKeyException", "Password required");
  if (!e->protected_key) jc_throw_sec("java/security/UnrecoverableKeyException", "Cannot recover key");
  size_t plen = 0; uint8_t *plain = decrypt_pkcs8_blob(e->protected_key, e->protected_len, pw16, pw16len, &plen);
  if (!plain) jc_throw_sec("java/security/UnrecoverableKeyException", "Cannot recover key");
  JcKey *key = NULL; if (!jc_key_parse_pkcs8(plain, plen, &key)) jc_throw_sec("java/security/UnrecoverableKeyException", "Cannot parse private key");
  e->key = key;
  return (key->kind == JC_KEY_RSA_PRIV || key->kind == JC_KEY_EC_PRIV) ? jc_key_private_obj(jc_key_clone(key)) : jc_key_secret_obj(key->secret, key->secret_len, key->alg);
}
int64_t jc_keystore_getCertificate(int64_t o, int64_t alias) {
  KsEntry *e = ks_find(ks_of(o), jc_utf8(alias)); if (!e) return 0;
  const uint8_t *der = NULL; size_t len = 0;
  if (e->type == 2) { der = e->cert.der; len = e->cert.len; } else if (e->chain_len > 0) { der = e->chain[0].der; len = e->chain[0].len; }
  return der ? jc_x509_from_der(der, len) : 0;
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
void jc_ks_pp_init(int64_t self, int64_t chars) { if (self) *(int64_t *)((char *)(intptr_t)self + 8) = chars; }
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
int64_t jc_ks_pp_getPassword(int64_t self) { return self ? *(int64_t *)((char *)(intptr_t)self + 8) : 0; }
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
int64_t jc_keystore_getEntry(int64_t o, int64_t aliasStr, int64_t pp) {
  JcKeyStore *ks = ks_of(o);
  KsEntry *e = ks_find(ks, jc_utf8(aliasStr));
  if (!e || e->type != 1) return 0;
  int64_t pw = pp ? *(int64_t *)((char *)(intptr_t)pp + 8) : 0;
  int64_t key = jc_keystore_getKey(o, aliasStr, pw);
  int64_t chain = jc_keystore_getCertificateChain(o, aliasStr);
  jc_class *k = jc_class_for_name("java/security/KeyStore$PrivateKeyEntry");
  if (!k) return 0;
  jc_object *pke = (jc_object *)jc_alloc(k);
  *(int64_t *)((char *)pke + 8) = key;
  *(int64_t *)((char *)pke + 16) = chain;
  return (int64_t)(intptr_t)pke;
}
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
int64_t jc_keystore_getEntry1(int64_t o, int64_t aliasStr) { return jc_keystore_getEntry(o, aliasStr, 0); }
int64_t jc_keystore_getCertificateChain(int64_t o, int64_t alias) {
  KsEntry *e = ks_find(ks_of(o), jc_utf8(alias)); if (!e || e->type != 1) return 0;
  jc_class *arrk = jc_class_for_name("[Ljava/security/cert/Certificate;"); if (!arrk) arrk = jc_class_for_name("[Ljava/lang/Object;");
  jc_array *a = (jc_array *)jc_newarray(arrk, e->chain_len, 8);
  for (int i = 0; i < e->chain_len; i++) *(int64_t *)(a->data + (size_t)i * 8) = jc_x509_from_der(e->chain[i].der, e->chain[i].len);
  return (int64_t)(intptr_t)a;
}
int64_t jc_keystore_getCreationDate(int64_t o, int64_t alias) {
  KsEntry *e = ks_find(ks_of(o), jc_utf8(alias)); if (!e) return 0;
  jc_object *d = (jc_object *)jc_alloc(jc_class_for_name("java/util/Date")); jc_date_init_long((int64_t)(intptr_t)d, e->date_ms);
  return (int64_t)(intptr_t)d;
}
int64_t jc_keystore_getCertificateAlias(int64_t o, int64_t certObj) {
  JcKeyStore *ks = ks_of(o); size_t clen = 0; const uint8_t *cder = jc_x509_der(certObj, &clen);
  int cert_first = strcmp(ks->type, "JKS") == 0;
  for (int pass = 0; pass < 2; pass++) {
    int want_type = (pass == 0) ? (cert_first ? 2 : 1) : (cert_first ? 1 : 2);
    for (int i = 0; i < ks->count; i++) {
      KsEntry *e = &ks->entries[i];
      if (e->type != want_type) continue;
      if (e->type == 2 && e->cert.len == clen && memcmp(e->cert.der, cder, clen) == 0) return jc_cstr(e->alias);
      if (e->type == 1 && e->chain_len > 0 && e->chain[0].len == clen && memcmp(e->chain[0].der, cder, clen) == 0) return jc_cstr(e->alias);
    }
  }
  return 0;
}
static CertBlob *cert_chain_from_array(int64_t arr, int *count) {
  if (!arr) { *count = 0; return NULL; }
  jc_array *a = jc_bytes_obj(arr); int n = a->length; CertBlob *chain = (CertBlob *)GC_MALLOC(sizeof(CertBlob) * (n ? n : 1));
  for (int i = 0; i < n; i++) { int64_t c = *(int64_t *)(a->data + (size_t)i * 8); size_t clen = 0; const uint8_t *der = jc_x509_der(c, &clen); chain[i].der = dup_bytes(der, clen); chain[i].len = clen; }
  *count = n; return chain;
}
void jc_keystore_setKeyEntry(int64_t o, int64_t aliasStr, int64_t keyObj, int64_t pwArr, int64_t chainArr) {
  JcKeyStore *ks = ks_of(o); KsEntry *e = ks_add(ks, jc_utf8(aliasStr), 1);
  JcKey *k = jc_key_state(keyObj); if (!k) jc_throw_sec("java/security/KeyStoreException", "Invalid key");
  e->key = jc_key_clone(k);
  size_t pw16len = 0; uint8_t *pw16 = chars_u16be(pwArr, &pw16len);
  if (pw16) { int64_t enc = jc_key_encode_obj(e->key); jc_array *a = jc_bytes_obj(enc); e->protected_key = jks_protect_key((const uint8_t *)a->data, (size_t)a->length, pw16, pw16len, &e->protected_len); }
  e->chain = cert_chain_from_array(chainArr, &e->chain_len);
}
void jc_keystore_setCertificateEntry(int64_t o, int64_t aliasStr, int64_t certObj) {
  JcKeyStore *ks = ks_of(o); KsEntry *e = ks_add(ks, jc_utf8(aliasStr), 2);
  size_t clen = 0; const uint8_t *der = jc_x509_der(certObj, &clen); e->cert.der = dup_bytes(der, clen); e->cert.len = clen;
}
void jc_keystore_deleteEntry(int64_t o, int64_t aliasStr) {
  JcKeyStore *ks = ks_of(o); char *al = jc_utf8(aliasStr);
  for (int i = 0; i < ks->count; i++) if (strcasecmp(ks->entries[i].alias, al) == 0) { for (int j = i; j + 1 < ks->count; j++) ks->entries[j] = ks->entries[j + 1]; ks->count--; return; }
}
void jc_keystore_clear(int64_t o) { ks_free_entries(ks_of(o)); }
int64_t jc_keystore_getProvider(int64_t o) { (void)o; return jc_provider_named("SUN"); }

/* Default JDK cacerts truststore and trust-anchor helpers for JSSE. */
int64_t jc_security_default_truststore(void) {
  int64_t obj = jc_keystore_getInstance(jc_cstr("PKCS12"));
  JcKeyStore *ks = ks_of(obj);
  size_t clen = 0;
  const unsigned char *data = jc_security_cacerts(&clen);
  if (data == NULL || clen == 0)
    jc_throw_sec("java/io/IOException", "Default cacerts truststore is unavailable");
  const char *pw8 = "changeit";
  uint8_t pw16[16];
  for (int i = 0; i < 8; i++) { pw16[2 * i] = 0; pw16[2 * i + 1] = (uint8_t)pw8[i]; }
  ks->has_store_pw = 1;
  ks->store_pw_utf8 = dup_bytes((const uint8_t *)pw8, 8);
  ks->store_pw_utf8_len = 8;
  ks->store_pw_u16 = dup_bytes(pw16, sizeof pw16);
  ks->store_pw_u16_len = sizeof pw16;
  pkcs12_load(ks, data, clen, (const uint8_t *)pw8, 8, pw16, sizeof pw16, 1);
  return obj;
}

static const CertBlob *ks_entry_cert(const KsEntry *e) {
  if (e->type == 2) return &e->cert;
  if (e->type == 1 && e->chain_len > 0) return &e->chain[0];
  return NULL;
}

int64_t jc_keystore_trusted_certs(int64_t o) {
  JcKeyStore *ks = ks_of(o);
  int count = 0;
  for (int i = 0; i < ks->count; i++) {
    const CertBlob *c = ks_entry_cert(&ks->entries[i]);
    if (c == NULL || c->len == 0) continue;
    int dup = 0;
    for (int j = 0; j < i && !dup; j++) {
      const CertBlob *prev = ks_entry_cert(&ks->entries[j]);
      if (prev != NULL && prev->len == c->len && memcmp(prev->der, c->der, c->len) == 0) dup = 1;
    }
    if (!dup) count++;
  }
  jc_class *arrk = jc_class_for_name("[Ljava/security/cert/X509Certificate;");
  jc_array *a = (jc_array *)jc_newarray(arrk, count, 8);
  int out = 0;
  for (int i = 0; i < ks->count; i++) {
    const CertBlob *c = ks_entry_cert(&ks->entries[i]);
    if (c == NULL || c->len == 0) continue;
    int dup = 0;
    for (int j = 0; j < i && !dup; j++) {
      const CertBlob *prev = ks_entry_cert(&ks->entries[j]);
      if (prev != NULL && prev->len == c->len && memcmp(prev->der, c->der, c->len) == 0) dup = 1;
    }
    if (dup) continue;
    *(int64_t *)(a->data + (size_t)out * 8) = jc_x509_from_der(c->der, c->len);
    out++;
  }
  return (int64_t)(intptr_t)a;
}

int32_t jc_keystore_trusts_cert(int64_t o, int64_t certObj) {
  JcKeyStore *ks = ks_of(o);
  size_t clen = 0;
  const uint8_t *cder = jc_x509_der(certObj, &clen);
  for (int i = 0; i < ks->count; i++) {
    const CertBlob *c = ks_entry_cert(&ks->entries[i]);
    if (c != NULL && c->len == clen && memcmp(c->der, cder, clen) == 0) return 1;
  }
  int64_t issuer = jc_x509_getIssuerX500(certObj);
  for (int i = 0; i < ks->count; i++) {
    const CertBlob *c = ks_entry_cert(&ks->entries[i]);
    if (c == NULL || c->len == 0) continue;
    int64_t anchor = jc_x509_from_der(c->der, c->len);
    int64_t subject = jc_x509_getSubjectX500(anchor);
    if (jc_x500_equals(issuer, subject) &&
        jc_x509_verify_signature(certObj, jc_x509_pubkey_obj(anchor))) return 1;
  }
  return 0;
}
int64_t jc_keystore_all_certs(int64_t o) {
  JcKeyStore *ks = ks_of(o);
  jc_object *list = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t lid = (int64_t)(intptr_t)list; jc_list_init(lid);
  for (int i = 0; i < ks->count; i++) {
    KsEntry *e = &ks->entries[i];
    if (e->type == 2) {
      if (e->cert.der && e->cert.len) jc_list_add(lid, jc_x509_from_der(e->cert.der, e->cert.len));
    } else if (e->type == 1) {
      for (int j = 0; j < e->chain_len; j++)
        if (e->chain[j].der && e->chain[j].len) jc_list_add(lid, jc_x509_from_der(e->chain[j].der, e->chain[j].len));
    }
  }
  return lid;
}
int64_t jc_keystore_first_key(int64_t o, int64_t pwArr, int64_t *chainOut, int64_t *aliasOut) {
  JcKeyStore *ks = ks_of(o);
  if (chainOut) *chainOut = 0;
  if (aliasOut) *aliasOut = 0;
  for (int i = 0; i < ks->count; i++) {
    KsEntry *e = &ks->entries[i];
    if (e->type != 1) continue;
    int64_t alias = jc_cstr(e->alias);
    int64_t key = jc_keystore_getKey(o, alias, pwArr);
    if (!key) continue;
    if (chainOut) *chainOut = jc_keystore_getCertificateChain(o, alias);
    if (aliasOut) *aliasOut = alias;
    return key;
  }
  return 0;
}
