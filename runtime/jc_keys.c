/* Key objects, encodings, KeyPairGenerator, KeyFactory and Signature. */
#include "jc_crypto_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const uint8_t OID_RSA[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x01};
static const uint8_t OID_EC_PUB[] = {0x2A,0x86,0x48,0xCE,0x3D,0x02,0x01};
static const uint8_t OID_P256[] = {0x2A,0x86,0x48,0xCE,0x3D,0x03,0x01,0x07};
static const uint8_t OID_P384[] = {0x2B,0x81,0x04,0x00,0x22};
static const uint8_t OID_P521[] = {0x2B,0x81,0x04,0x00,0x23};

static uint8_t *dupbytes(const uint8_t *p, size_t n) {
  uint8_t *r = (uint8_t *)GC_MALLOC(n ? n : 1);
  if (n && p) memcpy(r, p, n);
  return r;
}
static void trim_be(const uint8_t **p, size_t *n) { while (*n > 0 && **p == 0) { (*p)++; (*n)--; } }
static uint32_t bitlen_be(const uint8_t *p, size_t n) {
  trim_be(&p, &n); if (n == 0) return 0;
  uint32_t bits = (uint32_t)((n - 1) * 8); uint8_t top = p[0];
  while (top) { bits++; top >>= 1; }
  return bits;
}
static JcKey *key_new(int kind) {
  JcKey *k = (JcKey *)GC_MALLOC(sizeof(JcKey)); memset(k, 0, sizeof *k); k->kind = kind; return k;
}
JcKey *jc_key_clone(const JcKey *k) {
  if (!k) return NULL;
  JcKey *n = key_new(k->kind);
  memcpy(n->alg, k->alg, sizeof n->alg);
  n->secret = dupbytes(k->secret, k->secret_len); n->secret_len = k->secret_len;
  n->n = dupbytes(k->n, k->nlen); n->nlen = k->nlen;
  n->e = dupbytes(k->e, k->elen); n->elen = k->elen;
  n->d = dupbytes(k->d, k->dlen); n->dlen = k->dlen;
  n->p = dupbytes(k->p, k->plen); n->plen = k->plen;
  n->q = dupbytes(k->q, k->qlen); n->qlen = k->qlen;
  n->dp = dupbytes(k->dp, k->dplen); n->dplen = k->dplen;
  n->dq = dupbytes(k->dq, k->dqlen); n->dqlen = k->dqlen;
  n->iq = dupbytes(k->iq, k->iqlen); n->iqlen = k->iqlen;
  n->nbits = k->nbits; n->curve = k->curve;
  n->x = dupbytes(k->x, k->xlen); n->xlen = k->xlen;
  n->pub = dupbytes(k->pub, k->publen); n->publen = k->publen;
  n->pkcs8 = dupbytes(k->pkcs8, k->pkcs8_len); n->pkcs8_len = k->pkcs8_len;
  n->spki = dupbytes(k->spki, k->spki_len); n->spki_len = k->spki_len;
  return n;
}
JcKey *jc_key_state(int64_t o) { return o ? *(JcKey **)((char *)(intptr_t)o + 8) : NULL; }
static int64_t key_wrap(JcKey *k, const char *cls) {
  jc_class *ck = jc_class_for_name(cls);
  if (!ck) jc_throw_sec("java/lang/InternalError", "Crypto key class missing");
  jc_object *o = (jc_object *)jc_alloc(ck);
  *(JcKey **)((char *)o + 8) = k; return (int64_t)(intptr_t)o;
}
int64_t jc_key_secret_obj(const uint8_t *data, size_t len, const char *alg) {
  JcKey *k = key_new(JC_KEY_SECRET);
  k->secret = dupbytes(data, len); k->secret_len = len;
  snprintf(k->alg, sizeof k->alg, "%s", alg ? alg : "RAW");
  return key_wrap(k, "javax/crypto/spec/SecretKeySpec");
}
int64_t jc_key_public_obj(JcKey *k) {
  return key_wrap(k, k->kind == JC_KEY_RSA_PUB ? "jc/RsaPublicKey" : "jc/EcPublicKey");
}
int64_t jc_key_private_obj(JcKey *k) {
  return key_wrap(k, k->kind == JC_KEY_RSA_PRIV ? "jc/RsaPrivateKey" : "jc/EcPrivateKey");
}
int jc_key_parse_secret(const uint8_t *data, size_t len, const char *alg, JcKey **out) {
  if (!data || !alg) return 0;
  JcKey *k = key_new(JC_KEY_SECRET); k->secret = dupbytes(data, len); k->secret_len = len;
  snprintf(k->alg, sizeof k->alg, "%s", alg); *out = k; return 1;
}
int jc_ec_curve_from_name(const char *name) {
  if (!name) return 0;
  char b[64]; size_t j = 0;
  for (const char *p = name; *p && j < sizeof b - 1; p++) {
    char c = *p;
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    if (c == '-' || c == '_' || c == ' ') continue;
    b[j++] = c;
  }
  b[j] = 0;
  if (strcmp(b, "secp256r1") == 0 || strcmp(b, "prime256v1") == 0 || strcmp(b, "p256") == 0) return BR_EC_secp256r1;
  if (strcmp(b, "secp384r1") == 0 || strcmp(b, "p384") == 0) return BR_EC_secp384r1;
  if (strcmp(b, "secp521r1") == 0 || strcmp(b, "p521") == 0) return BR_EC_secp521r1;
  return 0;
}
static const char *curve_name_bc(int curve) {
  switch (curve) {
    case BR_EC_secp256r1: return "secp256r1";
    case BR_EC_secp384r1: return "secp384r1";
    case BR_EC_secp521r1: return "secp521r1";
  }
  return "secp256r1";
}
static const uint8_t *curve_oid(int curve, size_t *n) {
  switch (curve) {
    case BR_EC_secp256r1: *n = sizeof OID_P256; return OID_P256;
    case BR_EC_secp384r1: *n = sizeof OID_P384; return OID_P384;
    case BR_EC_secp521r1: *n = sizeof OID_P521; return OID_P521;
  }
  *n = 0; return NULL;
}
static int curve_from_oid(const uint8_t *v, size_t n) {
  if (jc_der_oid_eq(v, n, OID_P256, sizeof OID_P256)) return BR_EC_secp256r1;
  if (jc_der_oid_eq(v, n, OID_P384, sizeof OID_P384)) return BR_EC_secp384r1;
  if (jc_der_oid_eq(v, n, OID_P521, sizeof OID_P521)) return BR_EC_secp521r1;
  return 0;
}

int jc_key_parse_spki(const uint8_t *der, size_t len, JcKey **out) {
  size_t off = 0; const uint8_t *seq, *alg, *bits; size_t seqlen, alglen, bitslen;
  if (!jc_der_expect(der, len, &off, 0x30, &seq, &seqlen)) return 0;
  size_t p = 0;
  if (!jc_der_expect(seq, seqlen, &p, 0x30, &alg, &alglen)) return 0;
  if (!jc_der_expect(seq, seqlen, &p, 0x03, &bits, &bitslen)) return 0;
  if (bitslen < 2 || bits[0] != 0) return 0;
  size_t ap = 0; const uint8_t *oid; size_t oidlen;
  if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) return 0;
  const uint8_t *keydata = bits + 1; size_t keydatalen = bitslen - 1;
  if (jc_der_oid_eq(oid, oidlen, OID_RSA, sizeof OID_RSA)) {
    JcKey *k = key_new(JC_KEY_RSA_PUB);
    size_t kp = 0; const uint8_t *rseq; size_t rslen;
    if (!jc_der_expect(keydata, keydatalen, &kp, 0x30, &rseq, &rslen)) return 0;
    size_t sp = 0; const uint8_t *nv, *ev; size_t nl, el;
    if (!jc_der_expect(rseq, rslen, &sp, 0x02, &nv, &nl)) return 0;
    if (!jc_der_expect(rseq, rslen, &sp, 0x02, &ev, &el)) return 0;
    trim_be(&nv, &nl); trim_be(&ev, &el);
    k->n = dupbytes(nv, nl); k->nlen = nl; k->e = dupbytes(ev, el); k->elen = el;
    k->nbits = bitlen_be(nv, nl); snprintf(k->alg, sizeof k->alg, "RSA");
    k->spki = dupbytes(der, len); k->spki_len = len; *out = k; return 1;
  }
  if (jc_der_oid_eq(oid, oidlen, OID_EC_PUB, sizeof OID_EC_PUB)) {
    const uint8_t *coid; size_t coidlen;
    if (!jc_der_expect(alg, alglen, &ap, 0x06, &coid, &coidlen)) return 0;
    int curve = curve_from_oid(coid, coidlen); if (!curve) return 0;
    JcKey *k = key_new(JC_KEY_EC_PUB); k->curve = curve;
    k->pub = dupbytes(keydata, keydatalen); k->publen = keydatalen;
    snprintf(k->alg, sizeof k->alg, "EC");
    k->spki = dupbytes(der, len); k->spki_len = len; *out = k; return 1;
  }
  return 0;
}
static int read_der_int_dup(const uint8_t *p, size_t n, size_t *off, uint8_t **out, size_t *outlen) {
  const uint8_t *v; size_t l;
  if (!jc_der_expect(p, n, off, 0x02, &v, &l)) return 0;
  trim_be(&v, &l); *out = dupbytes(v, l); *outlen = l; return 1;
}
static void ec_fill_public(JcKey *k) {
  if (k->pub || !k->x) return;
  const br_ec_impl *impl = br_ec_get_default();
  br_ec_private_key sk = {k->curve, k->x, k->xlen};
  uint8_t pubbuf[BR_EC_KBUF_PUB_MAX_SIZE]; br_ec_public_key pk;
  size_t n = br_ec_compute_pub(impl, &pk, pubbuf, &sk);
  if (n > 0) { k->pub = dupbytes(pubbuf, n); k->publen = n; }
}
static int parse_rsa_private_seq(const uint8_t *seq, size_t seqlen, const uint8_t *outer, size_t outerlen, JcKey **out) {
  size_t p = 0; const uint8_t *v; size_t l;
  if (!jc_der_expect(seq, seqlen, &p, 0x02, &v, &l)) return 0;
  JcKey *k = key_new(JC_KEY_RSA_PRIV);
  if (!read_der_int_dup(seq, seqlen, &p, &k->n, &k->nlen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->e, &k->elen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->d, &k->dlen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->p, &k->plen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->q, &k->qlen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->dp, &k->dplen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->dq, &k->dqlen)) return 0;
  if (!read_der_int_dup(seq, seqlen, &p, &k->iq, &k->iqlen)) return 0;
  k->nbits = bitlen_be(k->n, k->nlen); snprintf(k->alg, sizeof k->alg, "RSA");
  if (outer && outerlen) { k->pkcs8 = dupbytes(outer, outerlen); k->pkcs8_len = outerlen; }
  *out = k; return 1;
}
static int parse_ec_private_seq(const uint8_t *seq, size_t seqlen, int outer_curve, const uint8_t *outer, size_t outerlen, JcKey **out) {
  size_t p = 0; const uint8_t *v; size_t l;
  if (!jc_der_expect(seq, seqlen, &p, 0x02, &v, &l)) return 0;
  if (!jc_der_expect(seq, seqlen, &p, 0x04, &v, &l)) return 0;
  int curve = outer_curve; uint8_t *x = dupbytes(v, l); size_t xlen = l;
  uint8_t *pub = NULL; size_t publen = 0;
  while (p < seqlen) {
    int tag; size_t vl; const uint8_t *vv;
    if (!jc_der_read(seq, seqlen, &p, &tag, &vv, &vl)) break;
    if (tag == 0xa0) {
      size_t cp = 0; const uint8_t *coid; size_t col;
      if (jc_der_expect(vv, vl, &cp, 0x06, &coid, &col)) { int c2 = curve_from_oid(coid, col); if (c2) curve = c2; }
    } else if (tag == 0xa1) {
      size_t bp = 0; const uint8_t *bs; size_t bl;
      if (jc_der_expect(vv, vl, &bp, 0x03, &bs, &bl) && bl > 1 && bs[0] == 0) { pub = dupbytes(bs + 1, bl - 1); publen = bl - 1; }
    }
  }
  if (!curve) return 0;
  JcKey *k = key_new(JC_KEY_EC_PRIV); k->curve = curve; k->x = x; k->xlen = xlen; k->pub = pub; k->publen = publen;
  ec_fill_public(k); snprintf(k->alg, sizeof k->alg, "EC");
  if (outer && outerlen) { k->pkcs8 = dupbytes(outer, outerlen); k->pkcs8_len = outerlen; }
  *out = k; return 1;
}
int jc_key_parse_pkcs8(const uint8_t *der, size_t len, JcKey **out) {
  size_t off = 0; const uint8_t *seq; size_t seqlen;
  if (!jc_der_expect(der, len, &off, 0x30, &seq, &seqlen)) return 0;
  size_t p = 0; const uint8_t *v; size_t l;
  size_t save = p; int looks = 0;
  if (jc_der_expect(seq, seqlen, &p, 0x02, &v, &l) && p < seqlen && seq[p] == 0x30) looks = 1;
  p = save;
  if (looks) {
    const uint8_t *ver; size_t verl, *unused = NULL; (void)unused;
    if (!jc_der_expect(seq, seqlen, &p, 0x02, &ver, &verl)) return 0;
    const uint8_t *alg; size_t alglen;
    if (!jc_der_expect(seq, seqlen, &p, 0x30, &alg, &alglen)) return 0;
    const uint8_t *key; size_t keylen;
    if (!jc_der_expect(seq, seqlen, &p, 0x04, &key, &keylen)) return 0;
    size_t ap = 0; const uint8_t *oid; size_t oidlen;
    if (!jc_der_expect(alg, alglen, &ap, 0x06, &oid, &oidlen)) return 0;
    if (jc_der_oid_eq(oid, oidlen, OID_RSA, sizeof OID_RSA)) {
      size_t kp = 0; const uint8_t *rseq; size_t rslen;
      if (!jc_der_expect(key, keylen, &kp, 0x30, &rseq, &rslen)) return 0;
      return parse_rsa_private_seq(rseq, rslen, der, len, out);
    }
    if (jc_der_oid_eq(oid, oidlen, OID_EC_PUB, sizeof OID_EC_PUB)) {
      int curve = 0; const uint8_t *coid; size_t coidlen;
      if (jc_der_expect(alg, alglen, &ap, 0x06, &coid, &coidlen)) curve = curve_from_oid(coid, coidlen);
      size_t kp = 0; const uint8_t *eseq; size_t eslen;
      if (jc_der_expect(key, keylen, &kp, 0x30, &eseq, &eslen))
        return parse_ec_private_seq(eseq, eslen, curve, der, len, out);
      if (curve) {
        JcKey *k = key_new(JC_KEY_EC_PRIV); k->curve = curve; k->x = dupbytes(key, keylen); k->xlen = keylen;
        ec_fill_public(k); snprintf(k->alg, sizeof k->alg, "EC");
        k->pkcs8 = dupbytes(der, len); k->pkcs8_len = len; *out = k; return 1;
      }
    }
    return 0;
  }
  /* direct PKCS#1 */
  p = 0;
  if (jc_der_expect(seq, seqlen, &p, 0x02, &v, &l)) {
    JcKey *k = NULL;
    if (parse_rsa_private_seq(seq, seqlen, der, len, &k)) { k->pkcs8 = NULL; k->pkcs8_len = 0; *out = k; return 1; }
  }
  return 0;
}

static void encode_rsa_public_der(const JcKey *k, JcBuf *out) {
  JcBuf inner = {0}; jc_der_uint(&inner, k->n, k->nlen); jc_der_uint(&inner, k->e, k->elen);
  JcBuf rseq = {0}; jc_der_wrap(&rseq, 0x30, &inner);
  JcBuf bit = {0}; jc_buf_byte(&bit, 0); jc_buf_put(&bit, rseq.data, rseq.len);
  JcBuf bittlv = {0}; jc_der_tlv(&bittlv, 0x03, bit.data, bit.len);
  JcBuf alg = {0}; jc_der_oid(&alg, OID_RSA, sizeof OID_RSA); jc_der_tlv(&alg, 0x05, NULL, 0);
  JcBuf algs = {0}; jc_der_wrap(&algs, 0x30, &alg);
  JcBuf body = {0}; jc_buf_put(&body, algs.data, algs.len); jc_buf_put(&body, bittlv.data, bittlv.len);
  JcBuf final = {0}; jc_der_wrap(&final, 0x30, &body); jc_buf_put(out, final.data, final.len);
}
static void encode_ec_public_der(const JcKey *k, JcBuf *out) {
  size_t coidlen = 0; const uint8_t *coid = curve_oid(k->curve, &coidlen);
  JcBuf alg = {0}; jc_der_oid(&alg, OID_EC_PUB, sizeof OID_EC_PUB); jc_der_oid(&alg, coid, coidlen);
  JcBuf algs = {0}; jc_der_wrap(&algs, 0x30, &alg);
  JcBuf bit = {0}; jc_buf_byte(&bit, 0); jc_buf_put(&bit, k->pub, k->publen);
  JcBuf bittlv = {0}; jc_der_tlv(&bittlv, 0x03, bit.data, bit.len);
  JcBuf body2 = {0}; jc_buf_put(&body2, algs.data, algs.len); jc_buf_put(&body2, bittlv.data, bittlv.len);
  JcBuf final = {0}; jc_der_wrap(&final, 0x30, &body2); jc_buf_put(out, final.data, final.len);
}
static void encode_rsa_private_pkcs8(const JcKey *k, JcBuf *out) {
  JcBuf pkcs1 = {0};
  jc_der_uint(&pkcs1, NULL, 0); jc_der_uint(&pkcs1, k->n, k->nlen); jc_der_uint(&pkcs1, k->e, k->elen);
  uint8_t *dbuf = k->d; size_t dlen = k->dlen;
  if ((!dbuf || dlen == 0) && k->p && k->q) {
    br_rsa_private_key sk;
    if (jc_key_rsa_private(k, &sk)) {
      size_t need = br_rsa_compute_privexp_get_default()(NULL, &sk, 65537);
      if (need > 0) { uint8_t *b = (uint8_t *)GC_MALLOC(need); dlen = br_rsa_compute_privexp_get_default()(b, &sk, 65537); dbuf = b; }
    }
  }
  jc_der_uint(&pkcs1, dbuf, dlen); jc_der_uint(&pkcs1, k->p, k->plen); jc_der_uint(&pkcs1, k->q, k->qlen);
  jc_der_uint(&pkcs1, k->dp, k->dplen); jc_der_uint(&pkcs1, k->dq, k->dqlen); jc_der_uint(&pkcs1, k->iq, k->iqlen);
  JcBuf rseq = {0}; jc_der_wrap(&rseq, 0x30, &pkcs1);
  JcBuf oct = {0}; jc_der_tlv(&oct, 0x04, rseq.data, rseq.len);
  JcBuf alg = {0}; jc_der_oid(&alg, OID_RSA, sizeof OID_RSA); jc_der_tlv(&alg, 0x05, NULL, 0);
  JcBuf algs = {0}; jc_der_wrap(&algs, 0x30, &alg);
  JcBuf body = {0}; jc_der_uint(&body, NULL, 0); jc_buf_put(&body, algs.data, algs.len); jc_buf_put(&body, oct.data, oct.len);
  JcBuf final = {0}; jc_der_wrap(&final, 0x30, &body); jc_buf_put(out, final.data, final.len);
}
static void encode_ec_private_pkcs8(const JcKey *k, JcBuf *out) {
  JcBuf sec1 = {0}; jc_der_uint(&sec1, (const uint8_t *)"\x01", 1);
  JcBuf xoct = {0}; jc_der_tlv(&xoct, 0x04, k->x, k->xlen); jc_buf_put(&sec1, xoct.data, xoct.len);
  size_t coidlen = 0; const uint8_t *coid = curve_oid(k->curve, &coidlen);
  JcBuf co = {0}; jc_der_oid(&co, coid, coidlen);
  JcBuf cowrap = {0}; jc_der_wrap(&cowrap, 0xa0, &co); jc_buf_put(&sec1, cowrap.data, cowrap.len);
  if (k->pub && k->publen) {
    JcBuf bit = {0}; jc_buf_byte(&bit, 0); jc_buf_put(&bit, k->pub, k->publen);
    JcBuf bt = {0}; jc_der_tlv(&bt, 0x03, bit.data, bit.len);
    JcBuf pw = {0}; jc_der_wrap(&pw, 0xa1, &bt); jc_buf_put(&sec1, pw.data, pw.len);
  }
  JcBuf sec1seq = {0}; jc_der_wrap(&sec1seq, 0x30, &sec1);
  JcBuf oct = {0}; jc_der_tlv(&oct, 0x04, sec1seq.data, sec1seq.len);
  JcBuf alg = {0}; jc_der_oid(&alg, OID_EC_PUB, sizeof OID_EC_PUB); jc_der_oid(&alg, coid, coidlen);
  JcBuf algs = {0}; jc_der_wrap(&algs, 0x30, &alg);
  JcBuf body = {0}; jc_der_uint(&body, NULL, 0); jc_buf_put(&body, algs.data, algs.len); jc_buf_put(&body, oct.data, oct.len);
  JcBuf final = {0}; jc_der_wrap(&final, 0x30, &body); jc_buf_put(out, final.data, final.len);
}
static const uint8_t *key_encode(JcKey *k, size_t *len) {
  if (k->kind == JC_KEY_SECRET) { *len = k->secret_len; return k->secret; }
  if (k->kind == JC_KEY_RSA_PUB || k->kind == JC_KEY_EC_PUB) {
    if (!k->spki) { JcBuf b = {0}; if (k->kind == JC_KEY_RSA_PUB) encode_rsa_public_der(k, &b); else encode_ec_public_der(k, &b); k->spki = dupbytes(b.data, b.len); k->spki_len = b.len; }
    *len = k->spki_len; return k->spki;
  }
  if (!k->pkcs8) { JcBuf b = {0}; if (k->kind == JC_KEY_RSA_PRIV) encode_rsa_private_pkcs8(k, &b); else encode_ec_private_pkcs8(k, &b); k->pkcs8 = dupbytes(b.data, b.len); k->pkcs8_len = b.len; }
  *len = k->pkcs8_len; return k->pkcs8;
}
static int64_t key_encode_bytes(JcKey *k) { size_t n = 0; const uint8_t *p = key_encode(k, &n); return p ? jc_new_bytes(p, n) : 0; }
int64_t jc_key_encode_obj(JcKey *k) { return key_encode_bytes(k); }
int64_t jc_key_getAlgorithm(int64_t o) {
  JcKey *k = jc_key_state(o); if (!k) return jc_cstr("UNKNOWN");
  if (k->kind == JC_KEY_SECRET) return jc_cstr(k->alg);
  return jc_cstr((k->kind == JC_KEY_RSA_PUB || k->kind == JC_KEY_RSA_PRIV) ? "RSA" : "EC");
}
int64_t jc_key_getFormat2(int64_t o) {
  JcKey *k = jc_key_state(o); if (!k) return 0;
  if (k->kind == JC_KEY_SECRET) return jc_cstr("RAW");
  if (k->kind == JC_KEY_RSA_PUB || k->kind == JC_KEY_EC_PUB) return jc_cstr("X.509");
  return jc_cstr("PKCS#8");
}
int64_t jc_key_getEncoded(int64_t o) { JcKey *k = jc_key_state(o); return k ? key_encode_bytes(k) : 0; }
int32_t jc_key_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  JcKey *x = jc_key_state(a), *y = jc_key_state(b); if (!x || !y) return 0;
  size_t xl = 0, yl = 0; const uint8_t *xp = key_encode(x, &xl), *yp = key_encode(y, &yl);
  return xp && yp && xl == yl && memcmp(xp, yp, xl) == 0;
}
int32_t jc_key_hashCode(int64_t o) {
  JcKey *k = jc_key_state(o); if (!k) return 0;
  size_t n = 0; const uint8_t *p = key_encode(k, &n); uint32_t h = 0;
  for (size_t i = 0; i < n; i++) h = h * 31 + p[i];
  return (int32_t)h;
}
int64_t jc_key_toString(int64_t o) {
  JcKey *k = jc_key_state(o); if (!k) return jc_cstr("null");
  char *alg = jc_utf8(jc_key_getAlgorithm(o));
  const char *kind = (k->kind == JC_KEY_RSA_PUB || k->kind == JC_KEY_EC_PUB) ? "public" :
                     (k->kind == JC_KEY_RSA_PRIV || k->kind == JC_KEY_EC_PRIV) ? "private" : "secret";
  char buf[128]; snprintf(buf, sizeof buf, "%s %s key", alg ? alg : "", kind);
  return jc_cstr(buf);
}
int jc_key_rsa_public(const JcKey *k, br_rsa_public_key *pk) {
  if (!k || !k->n || !k->e) return 0;
  pk->n = k->n; pk->nlen = k->nlen; pk->e = k->e; pk->elen = k->elen; return 1;
}
int jc_key_rsa_private(const JcKey *k, br_rsa_private_key *sk) {
  if (!k || !k->p || !k->q) return 0;
  sk->n_bitlen = k->nbits; sk->p = k->p; sk->plen = k->plen; sk->q = k->q; sk->qlen = k->qlen;
  sk->dp = k->dp; sk->dplen = k->dplen; sk->dq = k->dq; sk->dqlen = k->dqlen; sk->iq = k->iq; sk->iqlen = k->iqlen; return 1;
}
int jc_key_ec_public(const JcKey *k, br_ec_public_key *pk) {
  if (!k) return 0;
  if (k->kind == JC_KEY_EC_PRIV) ec_fill_public((JcKey *)k);
  if (!k->pub) return 0;
  pk->curve = k->curve; pk->q = k->pub; pk->qlen = k->publen; return 1;
}
int jc_key_ec_private(const JcKey *k, br_ec_private_key *sk) {
  if (!k || !k->x) return 0;
  sk->curve = k->curve; sk->x = k->x; sk->xlen = k->xlen; return 1;
}
int64_t jc_bigint_from_be_obj(const uint8_t *p, size_t n) {
  if (!p) return 0;
  if (n == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigInteger"));
    jc_bigint_init_bytes((int64_t)(intptr_t)o, jc_new_bytes(NULL, 0));
    return (int64_t)(intptr_t)o;
  }
  uint8_t *tmp = (uint8_t *)GC_MALLOC(n + 1); int pad = (p[0] & 0x80) ? 1 : 0;
  if (pad) tmp[0] = 0;
  memcpy(tmp + pad, p, n);
  int64_t arr = jc_new_bytes(tmp, n + (size_t)pad);
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/math/BigInteger"));
  jc_bigint_init_bytes((int64_t)(intptr_t)o, arr); return (int64_t)(intptr_t)o;
}
int64_t jc_rsa_getModulus(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->n, k->nlen) : 0; }
int64_t jc_rsa_getPublicExponent(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->e, k->elen) : 0; }
int64_t jc_rsa_getPrivateExponent(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->d, k->dlen) : 0; }
int64_t jc_rsa_getPrimeP(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->p, k->plen) : 0; }
int64_t jc_rsa_getPrimeQ(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->q, k->qlen) : 0; }
int64_t jc_rsa_getPrimeExponentP(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->dp, k->dplen) : 0; }
int64_t jc_rsa_getPrimeExponentQ(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->dq, k->dqlen) : 0; }
int64_t jc_rsa_getCrtCoefficient(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->iq, k->iqlen) : 0; }
int64_t jc_rsa_getParams(int64_t o) { (void)o; return 0; }
int64_t jc_ec_getS(int64_t o) { JcKey *k = jc_key_state(o); return k ? jc_bigint_from_be_obj(k->x, k->xlen) : 0; }
int64_t jc_ec_getW(int64_t o) {
  JcKey *k = jc_key_state(o); if (!k) return 0;
  if (k->kind == JC_KEY_EC_PRIV) ec_fill_public(k);
  if (!k->pub || k->publen < 3 || k->pub[0] != 4) jc_throw_sec("java/lang/IllegalStateException", "Invalid EC point");
  size_t field = (k->publen - 1) / 2;
  jc_object *pt = (jc_object *)jc_alloc(jc_class_for_name("java/security/spec/ECPoint"));
  *(int64_t *)((char *)pt + 8) = jc_bigint_from_be_obj(k->pub + 1, field);
  *(int64_t *)((char *)pt + 16) = jc_bigint_from_be_obj(k->pub + 1 + field, field);
  return (int64_t)(intptr_t)pt;
}
int64_t jc_ec_getParams(int64_t o) {
  JcKey *k = jc_key_state(o); if (!k) return 0;
  jc_object *p = (jc_object *)jc_alloc(jc_class_for_name("java/security/spec/ECParameterSpec"));
  *(int64_t *)((char *)p + 8) = jc_cstr(curve_name_bc(k->curve));
  return (int64_t)(intptr_t)p;
}
int64_t jc_keypair_make(int64_t pub, int64_t priv) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/KeyPair"));
  *(int64_t *)((char *)o + 8) = pub; *(int64_t *)((char *)o + 16) = priv; return (int64_t)(intptr_t)o;
}
int64_t jc_keypair_getPublic(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_keypair_getPrivate(int64_t o) { if (!o) jc_throw_null(); return *(int64_t *)((char *)(intptr_t)o + 16); }

/* KeyPairGenerator */
typedef struct { char alg[16]; int bits, curve; } JcKPG;
static JcKPG *kpg_of(int64_t o) {
  if (!o) jc_throw_null();
  JcKPG *g = *(JcKPG **)((char *)(intptr_t)o + 8); if (!g) jc_throw_null(); return g;
}
int64_t jc_kpg_getInstance(int64_t algStr) {
  char *name = jc_utf8(algStr); JcKPG *g = (JcKPG *)GC_MALLOC(sizeof(JcKPG)); memset(g, 0, sizeof *g);
  if (name && strcasecmp(name, "RSA") == 0) { snprintf(g->alg, sizeof g->alg, "RSA"); g->bits = 2048; }
  else if (name && (strcasecmp(name, "EC") == 0 || strcasecmp(name, "ECDSA") == 0 || strcasecmp(name, "ECDH") == 0)) {
    snprintf(g->alg, sizeof g->alg, "EC"); g->bits = 256; g->curve = BR_EC_secp256r1;
  } else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported KeyPairGenerator algorithm");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/KeyPairGenerator"));
  *(JcKPG **)((char *)o + 8) = g; return (int64_t)(intptr_t)o;
}
int64_t jc_kpg_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "KeyPairGenerator", jc_utf8(alg), NULL);
  return jc_kpg_getInstance(alg);
}
void jc_kpg_initialize(int64_t o, int32_t bits) {
  JcKPG *g = kpg_of(o);
  if (strcmp(g->alg, "RSA") == 0) {
    if (bits < 512) jc_throw_sec("java/security/InvalidParameterException", "RSA key size too small"); g->bits = bits;
  } else {
    if (bits == 256) g->curve = BR_EC_secp256r1;
    else if (bits == 384) g->curve = BR_EC_secp384r1;
    else if (bits == 521) g->curve = BR_EC_secp521r1;
    else jc_throw_sec("java/security/InvalidParameterException", "Unsupported EC key size");
    g->bits = bits;
  }
}
void jc_kpg_initialize_rand(int64_t o, int32_t bits, int64_t r) { (void)r; jc_kpg_initialize(o, bits); }
void jc_kpg_initialize_spec(int64_t o, int64_t spec) {
  JcKPG *g = kpg_of(o); if (!spec) return;
  if (strcmp(g->alg, "EC") == 0) {
    int64_t nameStr = *(int64_t *)((char *)(intptr_t)spec + 8);
    if (nameStr) {
      int curve = jc_ec_curve_from_name(jc_utf8(nameStr));
      if (!curve) jc_throw_sec("java/security/InvalidAlgorithmParameterException", "Unsupported EC curve");
      g->curve = curve; g->bits = curve == BR_EC_secp384r1 ? 384 : curve == BR_EC_secp521r1 ? 521 : 256;
    }
  }
}
void jc_kpg_initialize_spec_rand(int64_t o, int64_t spec, int64_t r) { (void)r; jc_kpg_initialize_spec(o, spec); }
static uint8_t *rsa_pubexp_bytes(uint32_t e, size_t *len) {
  uint8_t tmp[4] = {(uint8_t)(e >> 24), (uint8_t)(e >> 16), (uint8_t)(e >> 8), (uint8_t)e};
  const uint8_t *p = tmp; size_t n = 4; trim_be(&p, &n); *len = n; return dupbytes(p, n);
}
int64_t jc_kpg_generateKeyPair(int64_t o) {
  JcKPG *g = kpg_of(o);
  if (strcmp(g->alg, "RSA") == 0) {
    unsigned bits = (unsigned)g->bits; if (bits < 512) bits = 2048; if (bits > 4096) bits = 4096;
    br_hmac_drbg_context rng; jc_drbg_seed(&rng);
    br_rsa_private_key sk; br_rsa_public_key pk;
    uint8_t *kp = (uint8_t *)GC_MALLOC(BR_RSA_KBUF_PRIV_SIZE(bits));
    uint8_t *ku = (uint8_t *)GC_MALLOC(BR_RSA_KBUF_PUB_SIZE(bits));
    if (!br_rsa_keygen_get_default()(&rng.vtable, &sk, kp, &pk, ku, bits, 65537))
      jc_throw_sec("java/security/GeneralSecurityException", "RSA key generation failed");
    JcKey *pub = key_new(JC_KEY_RSA_PUB), *priv = key_new(JC_KEY_RSA_PRIV);
    snprintf(pub->alg, sizeof pub->alg, "RSA"); snprintf(priv->alg, sizeof priv->alg, "RSA");
    uint8_t nbuf[600]; size_t nlen = br_rsa_compute_modulus_get_default()(nbuf, &sk);
    const uint8_t *np = nbuf; size_t nn = nlen; trim_be(&np, &nn);
    pub->n = dupbytes(np, nn); pub->nlen = nn; pub->nbits = sk.n_bitlen;
    priv->n = dupbytes(np, nn); priv->nlen = nn; priv->nbits = sk.n_bitlen;
    uint32_t e = br_rsa_compute_pubexp_get_default()(&sk);
    pub->e = rsa_pubexp_bytes(e, &pub->elen); priv->e = dupbytes(pub->e, pub->elen); priv->elen = pub->elen;
    size_t dneed = br_rsa_compute_privexp_get_default()(NULL, &sk, e); if (dneed == 0) dneed = (bits + 7) / 8;
    uint8_t *dbuf = (uint8_t *)GC_MALLOC(dneed);
    size_t dlen = br_rsa_compute_privexp_get_default()(dbuf, &sk, e);
    if (dlen == 0) jc_throw_sec("java/security/GeneralSecurityException", "RSA private exponent failed");
    const uint8_t *dp = dbuf; size_t dn = dlen; trim_be(&dp, &dn);
    priv->d = dupbytes(dp, dn); priv->dlen = dn;
    priv->p = dupbytes(sk.p, sk.plen); priv->plen = sk.plen; priv->q = dupbytes(sk.q, sk.qlen); priv->qlen = sk.qlen;
    priv->dp = dupbytes(sk.dp, sk.dplen); priv->dplen = sk.dplen; priv->dq = dupbytes(sk.dq, sk.dqlen); priv->dqlen = sk.dqlen;
    priv->iq = dupbytes(sk.iq, sk.iqlen); priv->iqlen = sk.iqlen;
    return jc_keypair_make(jc_key_public_obj(pub), jc_key_private_obj(priv));
  } else {
    const br_ec_impl *impl = br_ec_get_default(); br_hmac_drbg_context rng; jc_drbg_seed(&rng);
    int curve = g->curve ? g->curve : BR_EC_secp256r1;
    uint8_t kbuf[BR_EC_KBUF_PRIV_MAX_SIZE]; br_ec_private_key sk;
    size_t xlen = br_ec_keygen(&rng.vtable, impl, &sk, kbuf, curve);
    if (xlen == 0) jc_throw_sec("java/security/InvalidAlgorithmParameterException", "EC key generation failed");
    uint8_t pubbuf[BR_EC_KBUF_PUB_MAX_SIZE]; br_ec_public_key pk;
    size_t publen = br_ec_compute_pub(impl, &pk, pubbuf, &sk);
    if (publen == 0) jc_throw_sec("java/security/GeneralSecurityException", "EC public key failed");
    JcKey *pub = key_new(JC_KEY_EC_PUB), *priv = key_new(JC_KEY_EC_PRIV);
    pub->curve = priv->curve = curve;
    pub->pub = dupbytes(pubbuf, publen); pub->publen = publen;
    priv->pub = dupbytes(pubbuf, publen); priv->publen = publen;
    priv->x = dupbytes(sk.x, xlen); priv->xlen = xlen;
    snprintf(pub->alg, sizeof pub->alg, "EC"); snprintf(priv->alg, sizeof priv->alg, "EC");
    return jc_keypair_make(jc_key_public_obj(pub), jc_key_private_obj(priv));
  }
}
int64_t jc_kpg_getAlgorithm(int64_t o) { return jc_cstr(kpg_of(o)->alg); }
int64_t jc_kpg_getProvider_impl(int64_t o) { return jc_provider_named(strcmp(kpg_of(o)->alg, "EC") == 0 ? "SunEC" : "SunRsaSign"); }

/* KeyFactory */
typedef struct { char alg[16]; } JcKF;
static JcKF *kf_of(int64_t o) { if (!o) jc_throw_null(); JcKF *f = *(JcKF **)((char *)(intptr_t)o + 8); if (!f) jc_throw_null(); return f; }
int64_t jc_kf_getInstance(int64_t algStr) {
  char *name = jc_utf8(algStr); JcKF *f = (JcKF *)GC_MALLOC(sizeof(JcKF)); memset(f, 0, sizeof *f);
  if (name && strcasecmp(name, "RSA") == 0) snprintf(f->alg, sizeof f->alg, "RSA");
  else if (name && strcasecmp(name, "EC") == 0) snprintf(f->alg, sizeof f->alg, "EC");
  else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported KeyFactory algorithm");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/KeyFactory"));
  *(JcKF **)((char *)o + 8) = f; return (int64_t)(intptr_t)o;
}
int64_t jc_kf_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "KeyFactory", jc_utf8(alg), NULL);
  return jc_kf_getInstance(alg);
}
static uint8_t *bigint_to_be(int64_t obj, size_t *len) {
  if (!obj) jc_throw_sec("java/security/spec/InvalidKeySpecException", "Missing key component");
  int64_t arr = jc_bigint_toByteArray(obj); jc_array *a = jc_bytes_obj(arr);
  const uint8_t *p = (const uint8_t *)a->data; size_t n = (size_t)a->length;
  if (n > 0 && p[0] == 0) { p++; n--; }
  *len = n; return dupbytes(p, n);
}
int64_t jc_kf_generatePublic(int64_t o, int64_t spec) {
  JcKF *f = kf_of(o);
  if (!spec) jc_throw_sec("java/security/spec/InvalidKeySpecException", "Null key spec");
  jc_class *sk = jc_class_of(spec);
  if (sk && strcmp(sk->name, "java/security/spec/RSAPublicKeySpec") == 0) {
    if (strcmp(f->alg, "RSA") != 0) jc_throw_sec("java/security/spec/InvalidKeySpecException", "RSA key spec for non-RSA factory");
    JcKey *k = key_new(JC_KEY_RSA_PUB);
    k->n = bigint_to_be(*(int64_t *)((char *)(intptr_t)spec + 8), &k->nlen);
    k->e = bigint_to_be(*(int64_t *)((char *)(intptr_t)spec + 16), &k->elen);
    k->nbits = bitlen_be(k->n, k->nlen); snprintf(k->alg, sizeof k->alg, "RSA");
    return jc_key_public_obj(k);
  }
  int64_t arr = *(int64_t *)((char *)(intptr_t)spec + 8);
  jc_array *a = jc_bytes_obj(arr); JcKey *k = NULL;
  if (!jc_key_parse_spki((const uint8_t *)a->data, (size_t)a->length, &k) ||
      (strcmp(f->alg, "RSA") == 0 && k->kind != JC_KEY_RSA_PUB) ||
      (strcmp(f->alg, "EC") == 0 && k->kind != JC_KEY_EC_PUB))
    jc_throw_sec("java/security/spec/InvalidKeySpecException", "Invalid public key encoding");
  return jc_key_public_obj(k);
}
int64_t jc_kf_generatePrivate(int64_t o, int64_t spec) {
  JcKF *f = kf_of(o);
  int64_t arr = spec ? *(int64_t *)((char *)(intptr_t)spec + 8) : 0;
  jc_array *a = jc_bytes_obj(arr); JcKey *k = NULL;
  if (!jc_key_parse_pkcs8((const uint8_t *)a->data, (size_t)a->length, &k) ||
      (strcmp(f->alg, "RSA") == 0 && k->kind != JC_KEY_RSA_PRIV) ||
      (strcmp(f->alg, "EC") == 0 && k->kind != JC_KEY_EC_PRIV))
    jc_throw_sec("java/security/spec/InvalidKeySpecException", "Invalid private key encoding");
  return jc_key_private_obj(k);
}
int64_t jc_kf_getKeySpec(int64_t o, int64_t key, int64_t specClass) {
  (void)o; (void)specClass; JcKey *k = jc_key_state(key);
  if (!k) jc_throw_sec("java/security/spec/InvalidKeySpecException", "Invalid key");
  int isPub = k->kind == JC_KEY_RSA_PUB || k->kind == JC_KEY_EC_PUB;
  jc_object *ob = (jc_object *)jc_alloc(jc_class_for_name(isPub ? "java/security/spec/X509EncodedKeySpec" : "java/security/spec/PKCS8EncodedKeySpec"));
  *(int64_t *)((char *)ob + 8) = key_encode_bytes(k); return (int64_t)(intptr_t)ob;
}
int64_t jc_kf_translateKey(int64_t o, int64_t key) { (void)o; return key; }
int64_t jc_kf_getAlgorithm(int64_t o) { return jc_cstr(kf_of(o)->alg); }
int64_t jc_kf_getProvider_impl(int64_t o) { return jc_provider_named(strcmp(kf_of(o)->alg, "EC") == 0 ? "SunEC" : "SunRsaSign"); }

/* Signature */
typedef struct {
  char alg[64]; int hashAlg, keyType, mgfHash, pssSaltLen, op;
  int64_t keyObj; br_hash_compat_context hc; int initialized;
} JcSig;
static JcSig *sig_of(int64_t o) { if (!o) jc_throw_null(); JcSig *s = *(JcSig **)((char *)(intptr_t)o + 8); if (!s) jc_throw_null(); return s; }
static void sig_hash_reset(JcSig *s) { const br_hash_class *vt = jc_hash_vtable(s->hashAlg); s->hc.vtable = vt; vt->init(&s->hc.vtable); }
int64_t jc_sig_getInstance(int64_t algStr) {
  char *orig = jc_utf8(algStr); if (!orig) jc_throw_sec("java/security/NoSuchAlgorithmException", "No algorithm");
  char up[128]; size_t j = 0;
  for (const char *p = orig; *p && j < sizeof up - 1; p++) {
    char c = *p; if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c == '-' || c == '_' || c == ' ') continue; up[j++] = c;
  }
  up[j] = 0; JcSig *s = (JcSig *)GC_MALLOC(sizeof(JcSig)); memset(s, 0, sizeof *s);
  snprintf(s->alg, sizeof s->alg, "%s", orig); s->pssSaltLen = -1;
  if (strstr(up, "PSS")) {
    s->keyType = 2;
    if (strncmp(up, "MD5", 3) == 0) s->hashAlg = JC_HASH_MD5;
    else if (strncmp(up, "SHA1", 4) == 0) s->hashAlg = JC_HASH_SHA1;
    else if (strncmp(up, "SHA224", 6) == 0) s->hashAlg = JC_HASH_SHA224;
    else if (strncmp(up, "SHA256", 6) == 0) s->hashAlg = JC_HASH_SHA256;
    else if (strncmp(up, "SHA384", 6) == 0) s->hashAlg = JC_HASH_SHA384;
    else if (strncmp(up, "SHA512", 6) == 0) s->hashAlg = JC_HASH_SHA512;
    else s->hashAlg = JC_HASH_SHA1;
    s->mgfHash = s->hashAlg;
  } else if (strstr(up, "ECDSA")) {
    s->keyType = 3;
    if (strncmp(up, "MD5", 3) == 0) s->hashAlg = JC_HASH_MD5;
    else if (strncmp(up, "SHA1", 4) == 0) s->hashAlg = JC_HASH_SHA1;
    else if (strncmp(up, "SHA224", 6) == 0) s->hashAlg = JC_HASH_SHA224;
    else if (strncmp(up, "SHA256", 6) == 0) s->hashAlg = JC_HASH_SHA256;
    else if (strncmp(up, "SHA384", 6) == 0) s->hashAlg = JC_HASH_SHA384;
    else if (strncmp(up, "SHA512", 6) == 0) s->hashAlg = JC_HASH_SHA512;
    else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported ECDSA signature algorithm");
  } else if (strstr(up, "RSA")) {
    s->keyType = 1;
    if (strncmp(up, "MD5", 3) == 0) s->hashAlg = JC_HASH_MD5;
    else if (strncmp(up, "SHA1", 4) == 0) s->hashAlg = JC_HASH_SHA1;
    else if (strncmp(up, "SHA224", 6) == 0) s->hashAlg = JC_HASH_SHA224;
    else if (strncmp(up, "SHA256", 6) == 0) s->hashAlg = JC_HASH_SHA256;
    else if (strncmp(up, "SHA384", 6) == 0) s->hashAlg = JC_HASH_SHA384;
    else if (strncmp(up, "SHA512", 6) == 0) s->hashAlg = JC_HASH_SHA512;
    else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported RSA signature algorithm");
  } else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported Signature algorithm");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/Signature"));
  *(JcSig **)((char *)o + 8) = s; return (int64_t)(intptr_t)o;
}
int64_t jc_sig_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "Signature", jc_utf8(alg), NULL);
  return jc_sig_getInstance(alg);
}
void jc_sig_initSign(int64_t o, int64_t keyObj) {
  JcSig *s = sig_of(o); JcKey *k = jc_key_state(keyObj); if (!k) jc_throw_sec("java/security/InvalidKeyException", "Null key");
  if (s->keyType == 3) { if (k->kind != JC_KEY_EC_PRIV) jc_throw_sec("java/security/InvalidKeyException", "EC private key required"); }
  else if (k->kind != JC_KEY_RSA_PRIV) jc_throw_sec("java/security/InvalidKeyException", "RSA private key required");
  s->keyObj = keyObj; s->op = 1; sig_hash_reset(s); s->initialized = 1;
}
void jc_sig_initSign_rand(int64_t o, int64_t key, int64_t r) { (void)r; jc_sig_initSign(o, key); }
void jc_sig_initVerify(int64_t o, int64_t keyObj) {
  JcSig *s = sig_of(o); JcKey *k = jc_key_state(keyObj); if (!k) jc_throw_sec("java/security/InvalidKeyException", "Null key");
  if (s->keyType == 3) { if (k->kind != JC_KEY_EC_PUB) jc_throw_sec("java/security/InvalidKeyException", "EC public key required"); }
  else if (k->kind != JC_KEY_RSA_PUB) jc_throw_sec("java/security/InvalidKeyException", "RSA public key required");
  s->keyObj = keyObj; s->op = 2; sig_hash_reset(s); s->initialized = 1;
}
void jc_sig_initVerify_cert(int64_t o, int64_t cert) { int64_t pk = jc_x509_pubkey_obj(cert); if (!pk) jc_throw_sec("java/security/InvalidKeyException", "Certificate has no public key"); jc_sig_initVerify(o, pk); }
void jc_sig_update_byte(int64_t o, int32_t b) {
  JcSig *s = sig_of(o); if (!s->initialized) jc_throw_sec("java/lang/IllegalStateException", "Signature not initialized");
  uint8_t x = (uint8_t)b; if (s->hashAlg) jc_hash_vtable(s->hashAlg)->update(&s->hc.vtable, &x, 1);
}
void jc_sig_update_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcSig *s = sig_of(o); if (!s->initialized) jc_throw_sec("java/lang/IllegalStateException", "Signature not initialized");
  jc_array *a = jc_bytes_obj(arr); if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > 0 && s->hashAlg) jc_hash_vtable(s->hashAlg)->update(&s->hc.vtable, a->data + off, (size_t)len);
}
static const unsigned char *hash_oid_for(int alg) {
  static const unsigned char O_MD5[] = {0x08,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x05};
  switch (alg) {
    case JC_HASH_MD5: return O_MD5; case JC_HASH_SHA1: return BR_HASH_OID_SHA1; case JC_HASH_SHA224: return BR_HASH_OID_SHA224;
    case JC_HASH_SHA256: return BR_HASH_OID_SHA256; case JC_HASH_SHA384: return BR_HASH_OID_SHA384; case JC_HASH_SHA512: return BR_HASH_OID_SHA512;
  }
  return NULL;
}
int64_t jc_sig_sign(int64_t o) {
  JcSig *s = sig_of(o); if (!s->initialized || s->op != 1) jc_throw_sec("java/security/SignatureException", "Signature not initialized for signing");
  JcKey *k = jc_key_state(s->keyObj); uint8_t hash[64]; size_t hlen = 0;
  hlen = (size_t)jc_hash_size(s->hashAlg); jc_hash_vtable(s->hashAlg)->out(&s->hc.vtable, hash);
  int64_t result = 0;
  if (s->keyType == 3) {
    br_ec_private_key sk; if (!jc_key_ec_private(k, &sk)) jc_throw_sec("java/security/InvalidKeyException", "Invalid EC private key");
    uint8_t sig[160]; size_t n = br_ecdsa_sign_asn1_get_default()(br_ec_get_default(), jc_hash_vtable(s->hashAlg), hash, &sk, sig);
    if (n == 0) jc_throw_sec("java/security/SignatureException", "ECDSA signing failed");
    result = jc_new_bytes(sig, n);
  } else if (s->keyType == 2) {
    br_rsa_private_key sk; if (!jc_key_rsa_private(k, &sk)) jc_throw_sec("java/security/InvalidKeyException", "Invalid RSA private key");
    size_t klen = k->nlen ? k->nlen : (sk.n_bitlen + 7) / 8; uint8_t *sig = (uint8_t *)GC_MALLOC(klen);
    br_hmac_drbg_context rng; jc_drbg_seed(&rng);
    int salt = s->pssSaltLen < 0 ? jc_hash_size(s->hashAlg) : s->pssSaltLen; int mgf = s->mgfHash ? s->mgfHash : s->hashAlg;
    if (!br_rsa_pss_sign_get_default()(&rng.vtable, jc_hash_vtable(s->hashAlg), jc_hash_vtable(mgf), hash, (size_t)salt, &sk, sig))
      jc_throw_sec("java/security/SignatureException", "RSA PSS signing failed");
    result = jc_new_bytes(sig, klen);
  } else {
    br_rsa_private_key sk; if (!jc_key_rsa_private(k, &sk)) jc_throw_sec("java/security/InvalidKeyException", "Invalid RSA private key");
    size_t klen = k->nlen ? k->nlen : (sk.n_bitlen + 7) / 8; uint8_t *sig = (uint8_t *)GC_MALLOC(klen);
    if (!br_rsa_pkcs1_sign_get_default()(hash_oid_for(s->hashAlg), hash, hlen, &sk, sig))
      jc_throw_sec("java/security/SignatureException", "RSA signing failed");
    result = jc_new_bytes(sig, klen);
  }
  sig_hash_reset(s); return result;
}
int32_t jc_sig_sign_into(int64_t o, int64_t arr, int32_t off, int32_t len) {
  int64_t r = jc_sig_sign(o); jc_array *src = jc_bytes_obj(r), *dst = jc_bytes_obj(arr);
  if (off < 0 || len < src->length || off + src->length > dst->length) jc_throw_sec("java/security/SignatureException", "Output buffer too small");
  memcpy(dst->data + off, src->data, (size_t)src->length); return src->length;
}
static int ecdsa_sig_der_ok(const uint8_t *sig, size_t n) {
  size_t off = 0; int tag; const uint8_t *seq; size_t seqlen;
  if (!jc_der_read(sig, n, &off, &tag, &seq, &seqlen) || tag != 0x30 || off != n) return 0;
  size_t p = 0; const uint8_t *v; size_t vl;
  for (int i = 0; i < 2; i++) {
    if (!jc_der_read(seq, seqlen, &p, &tag, &v, &vl) || tag != 0x02 || vl == 0) return 0;
    if (v[0] & 0x80) return 0;
    if (vl > 1 && v[0] == 0x00 && !(v[1] & 0x80)) return 0;
  }
  return p == seqlen;
}
int32_t jc_sig_verify(int64_t o, int64_t sigArr, int32_t off, int32_t len) {
  JcSig *s = sig_of(o); if (!s->initialized || s->op != 2) jc_throw_sec("java/security/SignatureException", "Signature not initialized for verification");
  jc_array *a = jc_bytes_obj(sigArr); if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  const uint8_t *sig = (const uint8_t *)a->data + off; size_t siglen = (size_t)len;
  JcKey *k = jc_key_state(s->keyObj); uint8_t hash[64]; size_t hlen = (size_t)jc_hash_size(s->hashAlg);
  jc_hash_vtable(s->hashAlg)->out(&s->hc.vtable, hash);
  int ok = 0;
  if (s->keyType == 3) {
    br_ec_public_key pk; if (!jc_key_ec_public(k, &pk)) jc_throw_sec("java/security/InvalidKeyException", "Invalid EC public key");
    if (!ecdsa_sig_der_ok(sig, siglen)) { sig_hash_reset(s); jc_throw_sec("java/security/SignatureException", "Invalid signature encoding"); }
    ok = (int)br_ecdsa_vrfy_asn1_get_default()(br_ec_get_default(), hash, hlen, &pk, sig, siglen);
  } else if (s->keyType == 2) {
    br_rsa_public_key pk; if (!jc_key_rsa_public(k, &pk)) jc_throw_sec("java/security/InvalidKeyException", "Invalid RSA public key");
    size_t klen = (size_t)((k->nbits + 7) / 8); if (klen == 0) klen = k->nlen;
    if (siglen != klen) { sig_hash_reset(s); jc_throw_sec("java/security/SignatureException", "Bad signature length"); }
    int salt = s->pssSaltLen < 0 ? jc_hash_size(s->hashAlg) : s->pssSaltLen; int mgf = s->mgfHash ? s->mgfHash : s->hashAlg;
    ok = (int)br_rsa_pss_vrfy_get_default()(sig, siglen, jc_hash_vtable(s->hashAlg), jc_hash_vtable(mgf), hash, (size_t)salt, &pk);
  } else {
    br_rsa_public_key pk; if (!jc_key_rsa_public(k, &pk)) jc_throw_sec("java/security/InvalidKeyException", "Invalid RSA public key");
    size_t klen = (size_t)((k->nbits + 7) / 8); if (klen == 0) klen = k->nlen;
    if (siglen != klen) { sig_hash_reset(s); jc_throw_sec("java/security/SignatureException", "Bad signature length"); }
    uint8_t got[64];
    if (br_rsa_pkcs1_vrfy_get_default()(sig, siglen, hash_oid_for(s->hashAlg), hlen, &pk, got)) ok = memcmp(got, hash, hlen) == 0;
  }
  sig_hash_reset(s); return ok;
}
int32_t jc_sig_verify_arr(int64_t o, int64_t arr) { jc_array *a = jc_bytes_obj(arr); return jc_sig_verify(o, arr, 0, a->length); }
void jc_sig_reset(int64_t o) { JcSig *s = sig_of(o); s->initialized = 0; s->op = 0; s->keyObj = 0; }
int64_t jc_sig_getAlgorithm(int64_t o) { return jc_cstr(sig_of(o)->alg); }
int64_t jc_sig_getProvider_impl(int64_t o) { return jc_provider_named(sig_of(o)->keyType == 3 ? "SunEC" : "SunRsaSign"); }
void jc_sig_setParameter(int64_t o, int64_t spec) {
  JcSig *s = sig_of(o); if (!spec) return;
  int32_t sl = *(int32_t *)((char *)(intptr_t)spec + 8);
  int64_t mgf = *(int64_t *)((char *)(intptr_t)spec + 16);
  int64_t dig = *(int64_t *)((char *)(intptr_t)spec + 32);
  if (sl > 0) s->pssSaltLen = sl;
  if (mgf) { int a = jc_hash_from_name(jc_utf8(mgf)); if (a) s->mgfHash = a; }
  if (dig) { int a = jc_hash_from_name(jc_utf8(dig)); if (a) { s->hashAlg = a; if (!mgf) s->mgfHash = a; if (s->initialized) sig_hash_reset(s); } }
}

/* Specs / algorithm params */
void jc_secretkeyspec_init(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t algStr) {
  if (!arr) jc_throw_sec("java/lang/IllegalArgumentException", "Empty key");
  jc_array *a = jc_bytes_obj(arr); if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len == 0) jc_throw_sec("java/lang/IllegalArgumentException", "Empty key");
  char *alg = jc_utf8(algStr); JcKey *k = key_new(JC_KEY_SECRET);
  k->secret = dupbytes((const uint8_t *)a->data + off, (size_t)len); k->secret_len = (size_t)len;
  snprintf(k->alg, sizeof k->alg, "%s", alg ? alg : "");
  *(JcKey **)((char *)(intptr_t)o + 8) = k;
}
void jc_secretkeyspec_init_simple(int64_t o, int64_t arr, int64_t alg) { jc_secretkeyspec_init(o, arr, 0, -1, alg); }
void jc_paramspec_init_iv(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_array *a = jc_bytes_obj(arr); if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  *(uint8_t **)((char *)(intptr_t)o + 8) = dupbytes((const uint8_t *)a->data + off, (size_t)len);
  *(int32_t *)((char *)(intptr_t)o + 16) = len;
}
void jc_paramspec_init_iv_simple(int64_t o, int64_t arr) { jc_paramspec_init_iv(o, arr, 0, -1); }
int64_t jc_paramspec_getIV(int64_t o) { return jc_new_bytes(*(uint8_t **)((char *)(intptr_t)o + 8), (size_t)*(int32_t *)((char *)(intptr_t)o + 16)); }
void jc_gcmspec_init(int64_t o, int32_t tlen, int64_t arr, int32_t off, int32_t len) {
  *(int32_t *)((char *)(intptr_t)o + 24) = tlen; jc_paramspec_init_iv(o, arr, off, len);
}
void jc_gcmspec_init_simple(int64_t o, int32_t tlen, int64_t arr) { jc_gcmspec_init(o, tlen, arr, 0, -1); }
int32_t jc_gcmspec_getTLen(int64_t o) { return *(int32_t *)((char *)(intptr_t)o + 24); }
void jc_encodedspec_init(int64_t o, int64_t arr) {
  jc_array *a = jc_bytes_obj(arr); *(int64_t *)((char *)(intptr_t)o + 8) = jc_new_bytes(a->data, (size_t)a->length);
}
int64_t jc_encodedspec_getEncoded(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_cstr_x509(int64_t o) { (void)o; return jc_cstr("X.509"); }
int64_t jc_cstr_pkcs8(int64_t o) { (void)o; return jc_cstr("PKCS#8"); }
void jc_ecgenspec_init(int64_t o, int64_t name) { *(int64_t *)((char *)(intptr_t)o + 8) = name; }
int64_t jc_ecgenspec_getName(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_mgf1spec_const(int32_t id) {
  static const char *names[] = {"SHA-1", "SHA-224", "SHA-256", "SHA-384", "SHA-512"};
  if (id < 0 || id >= 5) id = 0;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/spec/MGF1ParameterSpec"));
  *(int64_t *)((char *)o + 8) = jc_cstr(names[id]);
  return (int64_t)(intptr_t)o;
}
void jc_pssspec_init_full(int64_t o, int64_t digest, int64_t mgf, int64_t params, int32_t salt, int32_t trailer) {
  int alg = JC_HASH_SHA1;
  if (digest) {
    int a = jc_hash_from_name(jc_utf8(digest));
    if (a) alg = a;
  }
  int mgf_alg = alg;
  int64_t mgf_name = 0;
  if (params) {
    jc_class *pk = jc_class_of(params);
    if (pk && strcmp(pk->name, "java/security/spec/MGF1ParameterSpec") == 0) {
      int64_t ds = *(int64_t *)((char *)(intptr_t)params + 8);
      if (ds) {
        mgf_name = ds;
        int a = jc_hash_from_name(jc_utf8(ds));
        if (a) mgf_alg = a;
      }
    }
  }
  if (!mgf_name) mgf_name = jc_cstr(jc_hash_name(mgf_alg));
  (void)mgf;
  *(int32_t *)((char *)(intptr_t)o + 8) = salt;
  *(int64_t *)((char *)(intptr_t)o + 16) = mgf_name;
  *(int32_t *)((char *)(intptr_t)o + 24) = trailer;
  *(int64_t *)((char *)(intptr_t)o + 32) = jc_cstr(jc_hash_name(alg));
}
int32_t jc_pssspec_getSaltLength(int64_t o) { return *(int32_t *)((char *)(intptr_t)o + 8); }
int64_t jc_pssspec_getDigestAlgorithm(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 32); }
int64_t jc_pssspec_getMGFParameters(int64_t o) {
  jc_object *ob = (jc_object *)jc_alloc(jc_class_for_name("java/security/spec/MGF1ParameterSpec"));
  *(int64_t *)((char *)ob + 8) = *(int64_t *)((char *)(intptr_t)o + 16);
  return (int64_t)(intptr_t)ob;
}
void jc_rsakeyspec_init(int64_t o, int64_t mod, int64_t exp) {
  *(int64_t *)((char *)(intptr_t)o + 8) = mod; *(int64_t *)((char *)(intptr_t)o + 16) = exp;
  *(int32_t *)((char *)(intptr_t)o + 24) = 0;
}
void jc_rsakeyspec_init_priv(int64_t o, int64_t mod, int64_t exp) {
  *(int64_t *)((char *)(intptr_t)o + 8) = mod; *(int64_t *)((char *)(intptr_t)o + 16) = exp;
  *(int32_t *)((char *)(intptr_t)o + 24) = 1;
}
int64_t jc_rsakeyspec_getModulus(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_rsakeyspec_getPublicExponent(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_rsakeyspec_getPrivateExponent(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_ecpoint_getAffineX(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_ecpoint_getAffineY(int64_t o) { return *(int64_t *)((char *)(intptr_t)o + 16); }
int64_t jc_ecparams_getCurve(int64_t o) { (void)o; return jc_cstr("secp256r1"); }
int64_t jc_algparams_getInstance(int64_t alg) {
  (void)alg; jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/AlgorithmParameters"));
  *(int64_t *)((char *)o + 8) = 0; return (int64_t)(intptr_t)o;
}
int64_t jc_algparams_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "AlgorithmParameters", jc_utf8(alg), NULL);
  return jc_algparams_getInstance(alg);
}
void jc_algparams_init_spec(int64_t o, int64_t spec) { *(int64_t *)((char *)(intptr_t)o + 8) = spec; }
int64_t jc_algparams_getParameterSpec(int64_t o, int64_t cls) { (void)cls; return *(int64_t *)((char *)(intptr_t)o + 8); }
int64_t jc_algparams_getEncoded(int64_t o) { (void)o; return jc_new_bytes(NULL, 0); }
int64_t jc_algparams_getAlgorithm(int64_t o) { (void)o; return jc_cstr("AES"); }
int64_t jc_algparams_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJCE"); }

void jc_sig_update_bb(int64_t o, int64_t bb) {
  int32_t max = 0; void *p = jc_bb_read_ptr(bb, &max);
  if (max > 0) { int64_t arr = jc_new_bytes(p, (size_t)max); jc_sig_update_range(o, arr, 0, max); jc_bb_commit_write(bb, max); }
}
