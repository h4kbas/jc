/* JCA/JCE crypto runtime: DER, hashes, HMAC, PBKDF2, random, AES Cipher,
   MessageDigest, Mac, SecureRandom, KeyGenerator. */
#include "jc_crypto_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static jc_array *arr_of(int64_t v) { return (jc_array *)(intptr_t)v; }
jc_array *jc_bytes_obj(int64_t v) { if (v == 0) jc_throw_null(); return (jc_array *)(intptr_t)v; }
int64_t jc_new_bytes(const void *p, size_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)n, 1);
  if (n > 0 && p) memcpy(a->data, p, n);
  return (int64_t)(intptr_t)a;
}
int64_t jc_cstr(const char *s) { return jc_string_from_utf8(s ? s : "", (int32_t)strlen(s ? s : "")); }
char *jc_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < str->length &&
        str->chars[i + 1] >= 0xDC00 && str->chars[i + 1] <= 0xDFFF)
      c = 0x10000 + ((c - 0xD800) << 10) + (str->chars[++i] - 0xDC00);
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xF0 | (c >> 18));
      out[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = 0;
  return out;
}
void jc_throw_sec(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

void jc_buf_put(JcBuf *b, const void *p, size_t n) {
  if (n == 0) return;
  if (b->len + n > b->cap) {
    size_t cap = b->cap ? b->cap * 2 : 64;
    while (cap < b->len + n) cap *= 2;
    uint8_t *d = (uint8_t *)GC_MALLOC(cap);
    if (b->len) memcpy(d, b->data, b->len);
    b->data = d; b->cap = cap;
  }
  memcpy(b->data + b->len, p, n);
  b->len += n;
}
void jc_buf_byte(JcBuf *b, uint8_t v) { jc_buf_put(b, &v, 1); }
void jc_buf_u16be(JcBuf *b, uint32_t v) { uint8_t x[2] = {(uint8_t)(v >> 8), (uint8_t)v}; jc_buf_put(b, x, 2); }
void jc_buf_u32be(JcBuf *b, uint32_t v) {
  uint8_t x[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  jc_buf_put(b, x, 4);
}
void jc_buf_u64be(JcBuf *b, uint64_t v) {
  uint8_t x[8];
  for (int i = 7; i >= 0; i--) { x[i] = (uint8_t)v; v >>= 8; }
  jc_buf_put(b, x, 8);
}
void jc_der_len(JcBuf *b, size_t n) {
  if (n < 128) jc_buf_byte(b, (uint8_t)n);
  else {
    uint8_t tmp[8]; int k = 0; size_t v = n;
    while (v > 0) { tmp[k++] = (uint8_t)(v & 0xFF); v >>= 8; }
    jc_buf_byte(b, (uint8_t)(0x80 | k));
    while (k > 0) jc_buf_byte(b, tmp[--k]);
  }
}
void jc_der_tlv(JcBuf *b, int tag, const void *p, size_t n) {
  jc_buf_byte(b, (uint8_t)tag); jc_der_len(b, n); if (n > 0) jc_buf_put(b, p, n);
}
void jc_der_uint(JcBuf *b, const uint8_t *be, size_t n) {
  if (!be) n = 0;
  while (n > 0 && *be == 0) { be++; n--; }
  if (n == 0) { jc_buf_byte(b, 0x02); jc_buf_byte(b, 1); jc_buf_byte(b, 0); return; }
  int pad = (be[0] & 0x80) ? 1 : 0;
  jc_buf_byte(b, 0x02); jc_der_len(b, n + (size_t)pad);
  if (pad) jc_buf_byte(b, 0);
  jc_buf_put(b, be, n);
}
void jc_der_oid(JcBuf *b, const uint8_t *oid, size_t n) { jc_der_tlv(b, 0x06, oid, n); }
void jc_der_wrap(JcBuf *out, int tag, const JcBuf *inner) { jc_der_tlv(out, tag, inner->data, inner->len); }
int jc_der_read(const uint8_t *p, size_t n, size_t *off, int *tag, const uint8_t **val, size_t *len) {
  size_t o = *off;
  if (o >= n) return 0;
  int t = p[o++];
  if (o >= n) return 0;
  size_t l = p[o++];
  if (l & 0x80) {
    int k = (int)(l & 0x7F);
    if (k == 0 || k > 4 || o + (size_t)k > n) return 0;
    l = 0;
    for (int i = 0; i < k; i++) l = (l << 8) | p[o++];
  }
  if (o + l > n) return 0;
  if (tag) *tag = t;
  if (val) *val = p + o;
  if (len) *len = l;
  *off = o + l;
  return 1;
}
int jc_der_expect(const uint8_t *p, size_t n, size_t *off, int tag, const uint8_t **val, size_t *len) {
  int t = 0; size_t l = 0; const uint8_t *v = NULL;
  if (!jc_der_read(p, n, off, &t, &v, &l)) return 0;
  if (t != tag) return 0;
  if (val) *val = v;
  if (len) *len = l;
  return 1;
}
uint64_t jc_der_uint_u64(const uint8_t *v, size_t n) {
  uint64_t x = 0;
  for (size_t i = 0; i < n; i++) { if (x > (UINT64_MAX >> 8)) break; x = (x << 8) | v[i]; }
  return x;
}
int jc_der_oid_eq(const uint8_t *v, size_t n, const uint8_t *oid, size_t on) {
  return n == on && memcmp(v, oid, n) == 0;
}

const br_hash_class *jc_hash_vtable(int alg) {
  switch (alg) {
    case JC_HASH_MD5: return &br_md5_vtable;
    case JC_HASH_SHA1: return &br_sha1_vtable;
    case JC_HASH_SHA224: return &br_sha224_vtable;
    case JC_HASH_SHA256: return &br_sha256_vtable;
    case JC_HASH_SHA384: return &br_sha384_vtable;
    case JC_HASH_SHA512: return &br_sha512_vtable;
  }
  return NULL;
}
int jc_hash_size(int alg) {
  switch (alg) {
    case JC_HASH_MD5: return 16; case JC_HASH_SHA1: return 20; case JC_HASH_SHA224: return 28;
    case JC_HASH_SHA256: return 32; case JC_HASH_SHA384: return 48; case JC_HASH_SHA512: return 64;
  }
  return 0;
}
const char *jc_hash_name(int alg) {
  switch (alg) {
    case JC_HASH_MD5: return "MD5"; case JC_HASH_SHA1: return "SHA-1"; case JC_HASH_SHA224: return "SHA-224";
    case JC_HASH_SHA256: return "SHA-256"; case JC_HASH_SHA384: return "SHA-384"; case JC_HASH_SHA512: return "SHA-512";
  }
  return "";
}
int jc_hash_from_name(const char *name) {
  if (!name) return 0;
  char buf[64]; size_t j = 0;
  for (const char *p = name; *p && j < sizeof buf - 1; p++) {
    char c = *p;
    if (c == '-' || c == '_' || c == ' ') continue;
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    buf[j++] = c;
  }
  buf[j] = 0;
  if (strcmp(buf, "MD5") == 0) return JC_HASH_MD5;
  if (strcmp(buf, "SHA") == 0 || strcmp(buf, "SHA1") == 0) return JC_HASH_SHA1;
  if (strcmp(buf, "SHA224") == 0) return JC_HASH_SHA224;
  if (strcmp(buf, "SHA256") == 0) return JC_HASH_SHA256;
  if (strcmp(buf, "SHA384") == 0) return JC_HASH_SHA384;
  if (strcmp(buf, "SHA512") == 0) return JC_HASH_SHA512;
  return 0;
}
void jc_hash_data(int alg, const void *data, size_t len, uint8_t *out) {
  const br_hash_class *vt = jc_hash_vtable(alg);
  br_hash_compat_context hc; hc.vtable = vt; vt->init(&hc.vtable);
  if (len > 0) vt->update(&hc.vtable, data, len);
  vt->out(&hc.vtable, out);
}
void jc_hmac_data(int alg, const void *key, size_t klen, const void *data, size_t len, uint8_t *out) {
  br_hmac_key_context kc; br_hmac_context hc;
  br_hmac_key_init(&kc, jc_hash_vtable(alg), key, klen);
  br_hmac_init(&hc, &kc, 0);
  if (len > 0) br_hmac_update(&hc, data, len);
  br_hmac_out(&hc, out);
}
void jc_pbkdf2(int alg, const uint8_t *pass, size_t plen, const uint8_t *salt, size_t slen, int iter, uint8_t *out, size_t olen) {
  const br_hash_class *vt = jc_hash_vtable(alg);
  size_t hlen = (size_t)jc_hash_size(alg);
  br_hmac_key_context kc; br_hmac_key_init(&kc, vt, pass, plen);
  uint32_t block = 1; size_t done = 0; uint8_t u[64], t[64];
  while (done < olen) {
    br_hmac_context hc; uint8_t idx[4] = {(uint8_t)(block>>24),(uint8_t)(block>>16),(uint8_t)(block>>8),(uint8_t)block};
    br_hmac_init(&hc, &kc, 0); br_hmac_update(&hc, salt, slen); br_hmac_update(&hc, idx, 4);
    br_hmac_out(&hc, u); memcpy(t, u, hlen);
    for (int i = 1; i < iter; i++) {
      br_hmac_init(&hc, &kc, 0); br_hmac_update(&hc, u, hlen); br_hmac_out(&hc, u);
      for (size_t k = 0; k < hlen; k++) t[k] ^= u[k];
    }
    size_t take = olen - done; if (take > hlen) take = hlen;
    memcpy(out + done, t, take); done += take; block++;
  }
}
void jc_pkcs12_kdf(int alg, int id, const uint8_t *pass, size_t plen, const uint8_t *salt, size_t slen, int iter, uint8_t *out, size_t olen) {
  const br_hash_class *vt = jc_hash_vtable(alg);
  size_t hlen = (size_t)jc_hash_size(alg);
  size_t v = (alg == JC_HASH_SHA384 || alg == JC_HASH_SHA512) ? 128 : 64;
  size_t passlen = plen;
  if (plen == 2 && pass[0] == 0 && pass[1] == 0) passlen = 0;
  size_t raw_p = passlen + 2;
  size_t ssz = slen ? ((slen + v - 1) / v) * v : 0;
  size_t psz = ((raw_p + v - 1) / v) * v;
  uint8_t *S = (uint8_t *)GC_MALLOC(ssz ? ssz : 1), *P = (uint8_t *)GC_MALLOC(psz ? psz : 1);
  for (size_t i = 0; i < ssz; i++) S[i] = slen ? salt[i % slen] : 0;
  for (size_t i = 0; i < psz; i++) { size_t idx = i % raw_p; P[i] = idx < passlen ? pass[idx] : 0; }
  uint8_t D[128]; for (size_t i = 0; i < v; i++) D[i] = (uint8_t)id;
  size_t done = 0;
  while (done < olen) {
    br_hash_compat_context hc; uint8_t A[64]; hc.vtable = vt;
    vt->init(&hc.vtable); vt->update(&hc.vtable, D, v);
    if (ssz) vt->update(&hc.vtable, S, ssz);
    if (psz) vt->update(&hc.vtable, P, psz);
    vt->out(&hc.vtable, A);
    for (int r = 1; r < iter; r++) { vt->init(&hc.vtable); vt->update(&hc.vtable, A, hlen); vt->out(&hc.vtable, A); }
    size_t take = olen - done; if (take > hlen) take = hlen;
    memcpy(out + done, A, take); done += take;
    if (done >= olen) break;
    uint8_t B[128];
    for (size_t i = 0; i < v; i++) B[i] = A[i % hlen];
    int carry = 1;
    for (size_t i = v; i > 0 && carry; i--) { unsigned s = (unsigned)B[i-1] + (unsigned)carry; B[i-1] = (uint8_t)s; carry = (int)(s >> 8); }
    size_t total = ssz + psz;
    uint8_t *I = (uint8_t *)GC_MALLOC(total ? total : 1);
    if (ssz) memcpy(I, S, ssz);
    if (psz) memcpy(I + ssz, P, psz);
    for (size_t base = 0; base < total; base += v) {
      int c = 0;
      for (size_t i = v; i > 0; i--) {
        unsigned s = (unsigned)I[base + i - 1] + (unsigned)B[i - 1] + (unsigned)c;
        I[base + i - 1] = (uint8_t)s; c = (int)(s >> 8);
      }
    }
    if (ssz) memcpy(S, I, ssz);
    if (psz) memcpy(P, I + ssz, psz);
  }
}
void jc_drbg_seed(br_hmac_drbg_context *rng) {
  br_hmac_drbg_init(rng, &br_sha256_vtable, NULL, 0);
  const char *name = NULL;
  br_prng_seeder seeder = br_prng_seeder_system(&name);
  if (seeder) {
    if (!seeder(&rng->vtable)) {
      uint8_t seed[32]; uint64_t t = (uint64_t)time(NULL);
      for (int i = 0; i < 32; i++) { t = t * 6364136223846793005ULL + 1; seed[i] = (uint8_t)(t >> 33); }
      br_hmac_drbg_update(rng, seed, sizeof seed);
    }
  }
}
void jc_random_bytes(uint8_t *out, size_t n) {
  br_hmac_drbg_context rng; jc_drbg_seed(&rng);
  if (n > 0) br_hmac_drbg_generate(&rng, out, n);
}
void jc_aes_cbc(int enc, const uint8_t *key, size_t klen, const uint8_t *iv, uint8_t *data, size_t len) {
  uint8_t ivbuf[16]; memcpy(ivbuf, iv, 16);
  if (enc) { br_aes_ct_cbcenc_keys c; br_aes_ct_cbcenc_init(&c, key, klen); br_aes_ct_cbcenc_run(&c, ivbuf, data, len); }
  else { br_aes_ct_cbcdec_keys c; br_aes_ct_cbcdec_init(&c, key, klen); br_aes_ct_cbcdec_run(&c, ivbuf, data, len); }
}

/* MessageDigest */
typedef struct { int alg; br_hash_compat_context hc; } JcMd;
static JcMd *md_of(int64_t o) {
  if (o == 0) jc_throw_null();
  JcMd *m = *(JcMd **)((char *)(intptr_t)o + 8);
  if (!m) jc_throw_null();
  return m;
}
static int64_t md_new(int alg) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/MessageDigest"));
  JcMd *m = (JcMd *)GC_MALLOC(sizeof(JcMd)); m->alg = alg; m->hc.vtable = jc_hash_vtable(alg);
  jc_hash_vtable(alg)->init(&m->hc.vtable);
  *(JcMd **)((char *)o + 8) = m; return (int64_t)(intptr_t)o;
}
int64_t jc_md_getInstance(int64_t algStr) {
  int alg = jc_hash_from_name(jc_utf8(algStr));
  if (!alg) jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported digest algorithm");
  return md_new(alg);
}
int64_t jc_md_getInstance_provider(int64_t algStr, int64_t p) {
  jc_security_validate_provider(p, "MessageDigest", jc_utf8(algStr), NULL);
  return jc_md_getInstance(algStr);
}
void jc_md_update_byte(int64_t o, int32_t b) { JcMd *m = md_of(o); uint8_t x = (uint8_t)b; jc_hash_vtable(m->alg)->update(&m->hc.vtable, &x, 1); }
void jc_md_update_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcMd *m = md_of(o); jc_array *a = jc_bytes_obj(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > 0) jc_hash_vtable(m->alg)->update(&m->hc.vtable, a->data + off, (size_t)len);
}
int64_t jc_md_digest(int64_t o) {
  JcMd *m = md_of(o); uint8_t out[64];
  jc_hash_vtable(m->alg)->out(&m->hc.vtable, out);
  jc_hash_vtable(m->alg)->init(&m->hc.vtable);
  return jc_new_bytes(out, (size_t)jc_hash_size(m->alg));
}
int64_t jc_md_digest_input(int64_t o, int64_t arr) { jc_array *a = jc_bytes_obj(arr); jc_md_update_range(o, arr, 0, a->length); return jc_md_digest(o); }
int64_t jc_md_digest_into_arr(int64_t o, int64_t arr) { jc_array *a = jc_bytes_obj(arr); jc_md_digest_into(o, arr, 0, a->length); return arr; }
int32_t jc_md_digest_into(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcMd *m = md_of(o); jc_array *a = jc_bytes_obj(arr); int sz = jc_hash_size(m->alg);
  if (len < sz) jc_throw_sec("java/security/DigestException", "Digest output too small");
  if (off < 0 || off + sz > a->length) jc_throw_aioobe();
  uint8_t out[64]; jc_hash_vtable(m->alg)->out(&m->hc.vtable, out);
  memcpy(a->data + off, out, (size_t)sz);
  jc_hash_vtable(m->alg)->init(&m->hc.vtable);
  return sz;
}
void jc_md_reset(int64_t o) { JcMd *m = md_of(o); jc_hash_vtable(m->alg)->init(&m->hc.vtable); }
int64_t jc_md_getAlgorithm(int64_t o) { return jc_cstr(jc_hash_name(md_of(o)->alg)); }
int32_t jc_md_getDigestLength(int64_t o) { return jc_hash_size(md_of(o)->alg); }
int32_t jc_md_isEqual(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  jc_array *x = jc_bytes_obj(a), *y = jc_bytes_obj(b);
  if (x->length != y->length) return 0;
  uint8_t diff = 0;
  for (int32_t i = 0; i < x->length; i++) diff |= (uint8_t)(x->data[i] ^ y->data[i]);
  return diff == 0;
}
int64_t jc_md_clone(int64_t o) {
  JcMd *m = md_of(o);
  jc_object *ob = (jc_object *)jc_alloc(jc_class_for_name("java/security/MessageDigest"));
  JcMd *n = (JcMd *)GC_MALLOC(sizeof(JcMd)); memcpy(n, m, sizeof *n);
  *(JcMd **)((char *)ob + 8) = n; return (int64_t)(intptr_t)ob;
}
int64_t jc_md_getProvider(int64_t o) { (void)o; return jc_provider_named("SUN"); }

/* DigestInputStream */
typedef struct { int64_t stream; int64_t md; int32_t on; } JcDigestIn;
static JcDigestIn *digest_in_of(int64_t o) {
  if (o == 0) jc_throw_null();
  JcDigestIn *d = *(JcDigestIn **)((char *)(intptr_t)o + 8);
  if (!d) jc_throw_null();
  return d;
}
void jc_digest_in_init(int64_t o, int64_t in, int64_t md) {
  if (o == 0 || in == 0 || md == 0) jc_throw_null();
  JcDigestIn *d = (JcDigestIn *)GC_MALLOC(sizeof *d);
  d->stream = in;
  d->md = md;
  d->on = 1;
  *(JcDigestIn **)((char *)(intptr_t)o + 8) = d;
}
static void digest_in_update(JcDigestIn *d, const uint8_t *p, int32_t n) {
  if (!d->on || p == NULL || n <= 0) return;
  for (int32_t i = 0; i < n; i++) jc_md_update_byte(d->md, p[i]);
}
int32_t jc_digest_in_read_into(int64_t o, void *dst, int32_t n) {
  JcDigestIn *d = digest_in_of(o);
  if (n <= 0) return 0;
  int32_t got = jc_stream_read_bytes(d->stream, dst, n);
  if (got > 0) digest_in_update(d, (const uint8_t *)dst, got);
  return got;
}
int32_t jc_digest_in_read1(int64_t o) {
  JcDigestIn *d = digest_in_of(o);
  uint8_t b = 0;
  int32_t got = jc_stream_read_bytes(d->stream, &b, 1);
  if (got <= 0) return -1;
  digest_in_update(d, &b, 1);
  return b;
}
int32_t jc_digest_in_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return jc_digest_in_read_into(o, a->data + off, len);
}
int64_t jc_digest_in_skip(int64_t o, int64_t n) {
  if (n <= 0) return 0;
  uint8_t buf[512];
  int64_t done = 0;
  while (done < n) {
    int32_t want = (int32_t)((n - done) > (int64_t)sizeof buf ? (int64_t)sizeof buf : (n - done));
    int32_t got = jc_digest_in_read_into(o, buf, want);
    if (got <= 0) break;
    done += got;
  }
  return done;
}
int32_t jc_digest_in_available(int64_t o) { return jc_is_available(digest_in_of(o)->stream); }
void jc_digest_in_close(int64_t o) { jc_is_close(digest_in_of(o)->stream); }
int64_t jc_digest_in_getMessageDigest(int64_t o) { return digest_in_of(o)->md; }
void jc_digest_in_setMessageDigest(int64_t o, int64_t md) {
  if (md == 0) jc_throw_null();
  digest_in_of(o)->md = md;
}
void jc_digest_in_on(int64_t o, int32_t on) { digest_in_of(o)->on = on != 0; }

/* Mac */
typedef struct { int alg; int keySet; br_hmac_key_context kc; br_hmac_context hc; } JcMac;
static JcMac *mac_of(int64_t o) {
  if (o == 0) jc_throw_null();
  JcMac *m = *(JcMac **)((char *)(intptr_t)o + 8);
  if (!m) jc_throw_null();
  return m;
}
int64_t jc_mac_getInstance(int64_t algStr) {
  char *name = jc_utf8(algStr);
  int alg = 0;
  if (name && (strncmp(name, "Hmac", 4) == 0 || strncmp(name, "HMAC", 4) == 0))
    alg = jc_hash_from_name(name + 4);
  if (!alg) jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported Mac algorithm");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/crypto/Mac"));
  JcMac *m = (JcMac *)GC_MALLOC(sizeof(JcMac)); memset(m, 0, sizeof *m); m->alg = alg;
  *(JcMac **)((char *)o + 8) = m; return (int64_t)(intptr_t)o;
}
int64_t jc_mac_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "Mac", jc_utf8(alg), NULL);
  return jc_mac_getInstance(alg);
}
void jc_mac_init(int64_t o, int64_t keyObj) {
  JcMac *m = mac_of(o); JcKey *k = jc_key_state(keyObj);
  if (!k || k->kind != JC_KEY_SECRET) jc_throw_sec("java/security/InvalidKeyException", "Invalid Mac key");
  br_hmac_key_init(&m->kc, jc_hash_vtable(m->alg), k->secret, k->secret_len);
  br_hmac_init(&m->hc, &m->kc, 0); m->keySet = 1;
}
void jc_mac_init_spec(int64_t o, int64_t key, int64_t spec) { (void)spec; jc_mac_init(o, key); }
void jc_mac_update_byte(int64_t o, int32_t b) {
  JcMac *m = mac_of(o);
  if (!m->keySet) jc_throw_sec("java/lang/IllegalStateException", "Mac not initialized");
  uint8_t x = (uint8_t)b; br_hmac_update(&m->hc, &x, 1);
}
void jc_mac_update_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcMac *m = mac_of(o);
  if (!m->keySet) jc_throw_sec("java/lang/IllegalStateException", "Mac not initialized");
  jc_array *a = jc_bytes_obj(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > 0) br_hmac_update(&m->hc, a->data + off, (size_t)len);
}
int64_t jc_mac_doFinal(int64_t o) {
  JcMac *m = mac_of(o);
  if (!m->keySet) jc_throw_sec("java/lang/IllegalStateException", "Mac not initialized");
  uint8_t out[64]; br_hmac_out(&m->hc, out);
  br_hmac_init(&m->hc, &m->kc, 0);
  return jc_new_bytes(out, (size_t)jc_hash_size(m->alg));
}
int64_t jc_mac_doFinal_input(int64_t o, int64_t arr) { jc_array *a = jc_bytes_obj(arr); jc_mac_update_range(o, arr, 0, a->length); return jc_mac_doFinal(o); }
int64_t jc_mac_doFinal_arr(int64_t o, int64_t arr) { jc_array *a = jc_bytes_obj(arr); jc_mac_doFinal_into(o, arr, 0, a->length); return arr; }
int32_t jc_mac_doFinal_into(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcMac *m = mac_of(o); int sz = jc_hash_size(m->alg); jc_array *a = jc_bytes_obj(arr);
  if (len < sz) jc_throw_sec("javax/crypto/ShortBufferException", "Output too small");
  if (off < 0 || off + sz > a->length) jc_throw_aioobe();
  uint8_t out[64]; br_hmac_out(&m->hc, out); memcpy(a->data + off, out, (size_t)sz);
  br_hmac_init(&m->hc, &m->kc, 0); return sz;
}
void jc_mac_doFinal_to(int64_t o, int64_t arr, int32_t off) {
  jc_array *a = jc_bytes_obj(arr);
  if (off < 0 || off > a->length) jc_throw_aioobe();
  jc_mac_doFinal_into(o, arr, off, a->length - off);
}
void jc_mac_reset(int64_t o) {
  JcMac *m = mac_of(o);
  if (!m->keySet) jc_throw_sec("java/lang/IllegalStateException", "Mac not initialized");
  br_hmac_init(&m->hc, &m->kc, 0);
}
int32_t jc_mac_getMacLength(int64_t o) { return jc_hash_size(mac_of(o)->alg); }
int64_t jc_mac_getAlgorithm(int64_t o) {
  char buf[64]; snprintf(buf, sizeof buf, "Hmac%s", jc_hash_name(mac_of(o)->alg));
  char clean[64]; int j = 0;
  for (char *p = buf; *p && j < 63; p++) if (*p != '-') clean[j++] = *p;
  clean[j] = 0; return jc_cstr(clean);
}
int64_t jc_mac_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJCE"); }

/* SecureRandom */
int64_t jc_securerandom_getInstance(int64_t algStr) {
  (void)algStr;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/security/SecureRandom"));
  *(int64_t *)((char *)o + 8) = 1; return (int64_t)(intptr_t)o;
}
int64_t jc_securerandom_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "SecureRandom", jc_utf8(alg), NULL);
  return jc_securerandom_getInstance(alg);
}
int64_t jc_securerandom_getInstanceStrong(void) { return jc_securerandom_getInstance(jc_cstr("DRBG")); }
int64_t jc_securerandom_getSeed_static(int32_t n) { return jc_securerandom_generateSeed(0, n); }
void jc_securerandom_init(int64_t o) { (void)o; }
void jc_securerandom_init_seed(int64_t o, int64_t seed) { (void)o; (void)seed; }
void jc_securerandom_init_seed_alg(int64_t o, int64_t seed, int64_t alg) { (void)o; (void)seed; (void)alg; }
void jc_securerandom_setSeed(int64_t o, int64_t seed) { (void)o; (void)seed; }
void jc_securerandom_nextBytes(int64_t o, int64_t arr) {
  (void)o; jc_array *a = jc_bytes_obj(arr);
  if (a->length > 0) jc_random_bytes((uint8_t *)a->data, (size_t)a->length);
}
int64_t jc_securerandom_generateSeed(int64_t o, int32_t n) {
  (void)o;
  if (n < 0) jc_throw_sec("java/lang/IllegalArgumentException", "numBytes < 0");
  uint8_t *buf = (uint8_t *)GC_MALLOC(n > 0 ? (size_t)n : 1);
  if (n > 0) jc_random_bytes(buf, (size_t)n);
  return jc_new_bytes(buf, (size_t)n);
}
int32_t jc_securerandom_nextInt(int64_t o) { (void)o; uint32_t v = 0; jc_random_bytes((uint8_t *)&v, 4); return (int32_t)v; }
int32_t jc_securerandom_nextIntBound(int64_t o, int32_t bound) {
  (void)o;
  if (bound <= 0) jc_throw_sec("java/lang/IllegalArgumentException", "bound must be positive");
  uint32_t r = 0; jc_random_bytes((uint8_t *)&r, 4); return (int32_t)(r % (uint32_t)bound);
}
int64_t jc_securerandom_nextLong(int64_t o) { (void)o; uint64_t v = 0; jc_random_bytes((uint8_t *)&v, 8); return (int64_t)v; }
int32_t jc_securerandom_nextBoolean(int64_t o) { (void)o; uint8_t v = 0; jc_random_bytes(&v, 1); return v & 1; }
int64_t jc_securerandom_nextDouble(int64_t o) {
  uint64_t v = (uint64_t)jc_securerandom_nextLong(o);
  double d = (double)(v >> 11) * (1.0 / 9007199254740992.0);
  int64_t bits; memcpy(&bits, &d, 8); return bits;
}
int64_t jc_securerandom_nextFloat(int64_t o) {
  uint32_t v = (uint32_t)jc_securerandom_nextInt(o);
  float f = (float)(v >> 8) / (float)(1 << 24);
  int64_t bits; memcpy(&bits, &f, 8); return bits;
}
int64_t jc_securerandom_getProvider(int64_t o) { (void)o; return jc_provider_named("SUN"); }
int64_t jc_cstr_native_random(int64_t o) { (void)o; return jc_cstr("DRBG"); }

/* AES/RSA Cipher */
enum { CIPHER_AES = 1, CIPHER_RSA = 2 };
enum { MODE_ECB = 1, MODE_CBC, MODE_CTR, MODE_GCM, MODE_NONE };
enum { RSA_PKCS1 = 1, RSA_OAEP = 2, RSA_RAW = 3 };
typedef struct {
  int kind, mode, alg, blockMode, padding, rsaPad, oaepHash, initialized;
  char algName[128];
  uint8_t *key; size_t keylen;
  uint8_t iv[16]; int ivlen, tagBits;
  uint8_t *aad; size_t aadlen;
  JcBuf in, out;
  int gcmStarted; br_gcm_context gcm; br_aes_ct_ctr_keys ctr;
  uint8_t gcmTag[16]; int gcmTagLen;
  int cbcInit, ctrInit; uint8_t cbcIv[16];
  br_aes_ct_cbcenc_keys cbcEncKey; br_aes_ct_cbcdec_keys cbcDecKey;
  uint32_t ctrCount;
} JcCipher;

static JcCipher *cipher_of(int64_t o) {
  if (o == 0) jc_throw_null();
  JcCipher *c = *(JcCipher **)((char *)(intptr_t)o + 8);
  if (!c) jc_throw_null();
  return c;
}
static void normalize_trans(char *out, size_t outsz, const char *in) {
  size_t j = 0;
  for (const char *p = in; *p && j < outsz - 1; p++) {
    char c = *p; if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A'); out[j++] = c;
  }
  out[j] = 0;
}
int64_t jc_cipher_getInstance(int64_t transStr) {
  char *orig = jc_utf8(transStr);
  char t[128]; normalize_trans(t, sizeof t, orig ? orig : "");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/crypto/Cipher"));
  JcCipher *c = (JcCipher *)GC_MALLOC(sizeof(JcCipher)); memset(c, 0, sizeof *c);
  snprintf(c->algName, sizeof c->algName, "%s", orig ? orig : "");
  char *slash = strchr(t, '/');
  char alg[32]; size_t al = slash ? (size_t)(slash - t) : strlen(t);
  if (al >= sizeof alg) al = sizeof alg - 1;
  memcpy(alg, t, al); alg[al] = 0;
  if (strcmp(alg, "AES") == 0) {
    c->kind = CIPHER_AES; c->alg = CIPHER_AES; c->blockMode = MODE_ECB; c->padding = 0; c->tagBits = 128;
    if (!slash) { c->blockMode = MODE_ECB; c->padding = 1; }
    else {
      char *p = slash + 1; char *s2 = strchr(p, '/'); char mode[32];
      size_t ml = s2 ? (size_t)(s2 - p) : strlen(p); if (ml >= sizeof mode) ml = sizeof mode - 1;
      memcpy(mode, p, ml); mode[ml] = 0;
      if (strcmp(mode, "ECB") == 0) c->blockMode = MODE_ECB;
      else if (strcmp(mode, "CBC") == 0) c->blockMode = MODE_CBC;
      else if (strcmp(mode, "CTR") == 0) c->blockMode = MODE_CTR;
      else if (strcmp(mode, "GCM") == 0) c->blockMode = MODE_GCM;
      else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported Cipher mode");
      c->padding = 0;
      if (s2) {
        const char *pad = s2 + 1;
        if (strcmp(pad, "PKCS5PADDING") == 0) c->padding = 1;
        else if (strcmp(pad, "NOPADDING") == 0) c->padding = 0;
        else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported padding");
      } else if (c->blockMode != MODE_GCM) c->padding = 1;
    }
  } else if (strcmp(alg, "RSA") == 0) {
    c->kind = CIPHER_RSA; c->alg = CIPHER_RSA; c->blockMode = MODE_NONE; c->rsaPad = RSA_PKCS1; c->oaepHash = JC_HASH_SHA1;
    if (slash) {
      const char *p = slash + 1; const char *s2 = strchr(p, '/'); char mode[32];
      size_t ml = s2 ? (size_t)(s2 - p) : strlen(p); if (ml >= sizeof mode) ml = sizeof mode - 1;
      memcpy(mode, p, ml); mode[ml] = 0;
      if (s2) {
        const char *pad = s2 + 1;
        if (strcmp(pad, "PKCS1PADDING") == 0) c->rsaPad = RSA_PKCS1;
        else if (strcmp(pad, "NOPADDING") == 0) c->rsaPad = RSA_RAW;
        else if (strncmp(pad, "OAEP", 4) == 0) {
          c->rsaPad = RSA_OAEP;
          if (strstr(pad, "SHA-256") || strstr(pad, "SHA256")) c->oaepHash = JC_HASH_SHA256;
          else if (strstr(pad, "SHA-384") || strstr(pad, "SHA384")) c->oaepHash = JC_HASH_SHA384;
          else if (strstr(pad, "SHA-512") || strstr(pad, "SHA512")) c->oaepHash = JC_HASH_SHA512;
          else c->oaepHash = JC_HASH_SHA1;
        } else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported RSA padding");
      } else c->rsaPad = RSA_PKCS1;
    }
  } else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported Cipher algorithm");
  *(JcCipher **)((char *)o + 8) = c; return (int64_t)(intptr_t)o;
}
int64_t jc_cipher_getInstance_provider(int64_t trans, int64_t p) {
  jc_security_validate_provider(p, "Cipher", jc_utf8(trans), NULL);
  return jc_cipher_getInstance(trans);
}

void jc_cipher_init_key(int64_t o, int32_t opmode, int64_t keyObj) {
  JcCipher *c = cipher_of(o);
  c->mode = opmode; c->in.len = 0; c->out.len = 0;
  if (c->kind == CIPHER_AES) {
    JcKey *k = jc_key_state(keyObj);
    if (!k || k->kind != JC_KEY_SECRET) jc_throw_sec("java/security/InvalidKeyException", "Invalid key");
    if (k->secret_len != 16 && k->secret_len != 24 && k->secret_len != 32)
      jc_throw_sec("java/security/InvalidKeyException", "Invalid AES key length");
    c->key = (uint8_t *)GC_MALLOC(k->secret_len); memcpy(c->key, k->secret, k->secret_len); c->keylen = k->secret_len;
    c->cbcInit = 0; c->ctrInit = 0; c->gcmStarted = 0;
    if (c->blockMode == MODE_GCM) c->ivlen = 0;
    else if (c->blockMode == MODE_CBC || c->blockMode == MODE_CTR) { c->ivlen = 16; jc_random_bytes(c->iv, 16); }
    else c->ivlen = 0;
    c->initialized = 1;
  } else if (c->kind == CIPHER_RSA) {
    JcKey *k = jc_key_state(keyObj);
    if (!k || (k->kind != JC_KEY_RSA_PUB && k->kind != JC_KEY_RSA_PRIV))
      jc_throw_sec("java/security/InvalidKeyException", "RSA key required");
    c->key = (uint8_t *)GC_MALLOC(sizeof(int64_t)); *(int64_t *)c->key = keyObj; c->keylen = sizeof(int64_t);
    c->initialized = 1;
  }
}
void jc_cipher_init_key_rand(int64_t o, int32_t m, int64_t k, int64_t r) { (void)r; jc_cipher_init_key(o, m, k); }
void jc_cipher_set_iv(int64_t o, int64_t arr) {
  JcCipher *c = cipher_of(o); jc_array *a = jc_bytes_obj(arr);
  int n = a->length;
  if (c->blockMode == MODE_GCM) {
    if (n < 12 || n > 16) jc_throw_sec("java/security/InvalidAlgorithmParameterException", "Invalid GCM IV length");
    memcpy(c->iv, a->data, (size_t)n); c->ivlen = n; c->gcmStarted = 0; c->in.len = 0;
  } else {
    if (n != 16) jc_throw_sec("java/security/InvalidAlgorithmParameterException", "Invalid IV length");
    memcpy(c->iv, a->data, 16); c->ivlen = 16; c->cbcInit = 0; c->ctrInit = 0;
    if (c->initialized && c->blockMode == MODE_CTR) c->ctrInit = 0;
  }
}
void jc_cipher_init_spec(int64_t o, int32_t mode, int64_t key, int64_t spec) {
  jc_class *kc = jc_class_of(key); jc_class *sc = jc_class_of(spec);
  jc_cipher_init_key(o, mode, key);
  if (!spec) return;
  JcCipher *c = cipher_of(o);
  uint8_t *iv = *(uint8_t **)((char *)(intptr_t)spec + 8);
  int32_t ivlen = *(int32_t *)((char *)(intptr_t)spec + 16);
  jc_class *k = jc_class_of(spec); const char *kn = k ? k->name : "";
  if (strcmp(kn, "javax/crypto/spec/GCMParameterSpec") == 0) c->tagBits = *(int32_t *)((char *)(intptr_t)spec + 24);
  int64_t arr = jc_new_bytes(iv, (size_t)ivlen);
  jc_cipher_set_iv(o, arr);
}
void jc_cipher_init_spec_rand(int64_t o, int32_t m, int64_t k, int64_t s, int64_t r) { (void)r; jc_cipher_init_spec(o, m, k, s); }
void jc_cipher_init_params(int64_t o, int32_t mode, int64_t key, int64_t params) {
  jc_cipher_init_key(o, mode, key);
  if (params) { int64_t spec = *(int64_t *)((char *)(intptr_t)params + 8); if (spec) jc_cipher_init_spec(o, mode, key, spec); }
}
void jc_cipher_init_params_rand(int64_t o, int32_t m, int64_t k, int64_t p, int64_t r) { (void)r; jc_cipher_init_params(o, m, k, p); }
void jc_cipher_init_cert(int64_t o, int32_t mode, int64_t cert) {
  int64_t pk = jc_x509_pubkey_obj(cert);
  if (!pk) jc_throw_sec("java/security/InvalidKeyException", "Certificate has no public key");
  jc_cipher_init_key(o, mode, pk);
}
void jc_cipher_init_cert_rand(int64_t o, int32_t m, int64_t c, int64_t r) { (void)r; jc_cipher_init_cert(o, m, c); }
void jc_cipher_update_aad(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcCipher *c = cipher_of(o); jc_array *a = jc_bytes_obj(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len <= 0) return;
  uint8_t *n = (uint8_t *)GC_MALLOC(c->aadlen + (size_t)len);
  if (c->aadlen) memcpy(n, c->aad, c->aadlen);
  memcpy(n + c->aadlen, a->data + off, (size_t)len);
  c->aad = n; c->aadlen += (size_t)len;
}
void jc_cipher_update_aad_arr(int64_t o, int64_t arr) { jc_array *a = jc_bytes_obj(arr); jc_cipher_update_aad(o, arr, 0, a->length); }

static void cipher_setup_gcm(JcCipher *c) {
  if (c->ivlen < 1) { c->ivlen = 12; jc_random_bytes(c->iv, 12); }
  br_aes_ct_ctr_init(&c->ctr, c->key, c->keylen);
  br_gcm_init(&c->gcm, &c->ctr.vtable, br_ghash_ctmul);
  br_gcm_reset(&c->gcm, c->iv, (size_t)c->ivlen);
  if (c->aadlen > 0) br_gcm_aad_inject(&c->gcm, c->aad, c->aadlen);
  br_gcm_flip(&c->gcm); c->gcmStarted = 1;
}
static void cipher_do_ctr(JcCipher *c, const uint8_t *in, size_t n, JcBuf *out) {
  if (!c->ctrInit) {
    br_aes_ct_ctr_init(&c->ctr, c->key, c->keylen);
    c->ctrCount = (uint32_t)c->iv[12] << 24 | (uint32_t)c->iv[13] << 16 | (uint32_t)c->iv[14] << 8 | c->iv[15];
    c->ctrInit = 1;
  }
  uint8_t *tmp = (uint8_t *)GC_MALLOC(n ? n : 1);
  if (n) memcpy(tmp, in, n);
  if (n > 0) {
    uint8_t iv[12] = {0}; memcpy(iv, c->iv, 12);
    c->ctrCount = br_aes_ct_ctr_run(&c->ctr, iv, c->ctrCount, tmp, n);
  }
  jc_buf_put(out, tmp, n);
}
static void cipher_do_cbc(JcCipher *c, const uint8_t *in, size_t n, JcBuf *out) {
  if (!c->cbcInit) {
    if (c->mode == 1) br_aes_ct_cbcenc_init(&c->cbcEncKey, c->key, c->keylen);
    else br_aes_ct_cbcdec_init(&c->cbcDecKey, c->key, c->keylen);
    memcpy(c->cbcIv, c->iv, 16); c->cbcInit = 1;
  }
  uint8_t *tmp = (uint8_t *)GC_MALLOC(n ? n : 1);
  if (n) memcpy(tmp, in, n);
  if (n > 0) {
    if (c->mode == 1) br_aes_ct_cbcenc_run(&c->cbcEncKey, c->cbcIv, tmp, n);
    else br_aes_ct_cbcdec_run(&c->cbcDecKey, c->cbcIv, tmp, n);
  }
  jc_buf_put(out, tmp, n);
}
static void cipher_do_ecb(JcCipher *c, const uint8_t *in, size_t n, JcBuf *out) {
  uint8_t *tmp = (uint8_t *)GC_MALLOC(n ? n : 1);
  if (n) memcpy(tmp, in, n);
  for (size_t off = 0; off < n; off += 16) {
    uint8_t iv[16] = {0};
    if (c->mode == 1) { br_aes_ct_cbcenc_keys k; br_aes_ct_cbcenc_init(&k, c->key, c->keylen); br_aes_ct_cbcenc_run(&k, iv, tmp + off, 16); }
    else { br_aes_ct_cbcdec_keys k; br_aes_ct_cbcdec_init(&k, c->key, c->keylen); br_aes_ct_cbcdec_run(&k, iv, tmp + off, 16); }
  }
  jc_buf_put(out, tmp, n);
}
int64_t jc_cipher_update(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcCipher *c = cipher_of(o);
  if (!c->initialized) jc_throw_sec("java/lang/IllegalStateException", "Cipher not initialized");
  jc_array *a = jc_bytes_obj(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (c->kind == CIPHER_RSA || c->blockMode == MODE_GCM) { jc_buf_put(&c->in, a->data + off, (size_t)len); return jc_new_bytes(NULL, 0); }
  if (c->blockMode == MODE_CTR) { JcBuf out = {0}; cipher_do_ctr(c, (const uint8_t *)a->data + off, (size_t)len, &out); return jc_new_bytes(out.data, out.len); }
  if (c->blockMode == MODE_ECB && !c->padding) {
    if (len % 16 != 0) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Input length not multiple of block size");
    JcBuf out = {0}; cipher_do_ecb(c, (const uint8_t *)a->data + off, (size_t)len, &out);
    return jc_new_bytes(out.data, out.len);
  }
  jc_buf_put(&c->in, a->data + off, (size_t)len);
  size_t usable = c->mode == 1 ? (c->in.len / 16) * 16 : (c->padding && c->in.len <= 16 ? 0 : ((c->in.len - (c->padding ? 1 : 0)) / 16) * 16);
  if (usable == 0) return jc_new_bytes(NULL, 0);
  JcBuf out = {0};
  if (c->blockMode == MODE_CBC) cipher_do_cbc(c, (const uint8_t *)c->in.data, usable, &out);
  else cipher_do_ecb(c, (const uint8_t *)c->in.data, usable, &out);
  memmove(c->in.data, c->in.data + usable, c->in.len - usable); c->in.len -= usable;
  return jc_new_bytes(out.data, out.len);
}
int64_t jc_cipher_doFinal(int64_t o, int64_t arr, int32_t off, int32_t len) {
  JcCipher *c = cipher_of(o);
  if (!c->initialized) jc_throw_sec("java/lang/IllegalStateException", "Cipher not initialized");
  if (arr != 0) {
    jc_array *a = jc_bytes_obj(arr);
    if (len < 0) len = a->length - off;
    if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
    if (c->kind == CIPHER_RSA || c->blockMode == MODE_GCM) jc_buf_put(&c->in, a->data + off, (size_t)len);
    else if (c->blockMode == MODE_CTR) cipher_do_ctr(c, (const uint8_t *)a->data + off, (size_t)len, &c->out);
    else if (c->blockMode == MODE_ECB && !c->padding) {
      if (len % 16 != 0) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Input length not multiple of block size");
      cipher_do_ecb(c, (const uint8_t *)a->data + off, (size_t)len, &c->out);
    } else jc_buf_put(&c->in, a->data + off, (size_t)len);
  }
  if (c->kind == CIPHER_RSA) {
    int64_t keyObj = *(int64_t *)c->key; JcKey *k = jc_key_state(keyObj);
    size_t klen = k->nlen; uint8_t *buf = (uint8_t *)GC_MALLOC(klen + 16); size_t outlen = 0;
    if (c->mode == 1) {
      if (k->kind != JC_KEY_RSA_PUB && k->kind != JC_KEY_RSA_PRIV) jc_throw_sec("java/security/InvalidKeyException", "Public key required");
      br_rsa_public_key pk; jc_key_rsa_public(k, &pk);
      if (c->rsaPad == RSA_OAEP) {
        br_hmac_drbg_context rng; jc_drbg_seed(&rng);
        size_t n = br_rsa_oaep_encrypt_get_default()(&rng.vtable, jc_hash_vtable(c->oaepHash), NULL, 0, &pk, buf, klen, c->in.data, c->in.len);
        if (n == 0) jc_throw_sec("javax/crypto/BadPaddingException", "RSA OAEP encryption failed");
        outlen = n;
      } else if (c->rsaPad == RSA_RAW) {
        if (c->in.len > klen) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Data too long");
        memset(buf, 0, klen); memcpy(buf + klen - c->in.len, c->in.data, c->in.len);
        if (!br_rsa_public_get_default()(buf, klen, &pk)) jc_throw_sec("java/security/InvalidKeyException", "RSA public operation failed");
        outlen = klen;
      } else {
        if (c->in.len + 11 > klen) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Data too long for RSA key");
        size_t ps = klen - c->in.len - 3;
        buf[0] = 0; buf[1] = 2; jc_random_bytes(buf + 2, ps);
        for (size_t i = 0; i < ps; i++) while (buf[2 + i] == 0) jc_random_bytes(&buf[2 + i], 1);
        buf[2 + ps] = 0; memcpy(buf + 3 + ps, c->in.data, c->in.len);
        if (!br_rsa_public_get_default()(buf, klen, &pk)) jc_throw_sec("java/security/InvalidKeyException", "RSA public operation failed");
        outlen = klen;
      }
    } else {
      if (k->kind != JC_KEY_RSA_PRIV) jc_throw_sec("java/security/InvalidKeyException", "Private key required");
      if (c->in.len != klen) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Invalid RSA ciphertext length");
      memcpy(buf, c->in.data, klen);
      br_rsa_private_key sk; jc_key_rsa_private(k, &sk);
      if (c->rsaPad == RSA_OAEP) {
        size_t n = klen;
        if (!br_rsa_oaep_decrypt_get_default()(jc_hash_vtable(c->oaepHash), NULL, 0, &sk, buf, &n))
          jc_throw_sec("javax/crypto/BadPaddingException", "RSA OAEP decryption failed");
        outlen = n;
      } else if (c->rsaPad == RSA_RAW) {
        if (!br_rsa_private_get_default()(buf, &sk)) jc_throw_sec("javax/crypto/BadPaddingException", "RSA private operation failed");
        outlen = klen;
      } else {
        if (klen < 11 || !br_rsa_private_get_default()(buf, &sk)) jc_throw_sec("javax/crypto/BadPaddingException", "RSA PKCS1 decryption failed");
        if (buf[0] != 0 || buf[1] != 2) jc_throw_sec("javax/crypto/BadPaddingException", "RSA PKCS1 padding error");
        uint8_t *z = memchr(buf + 2, 0, klen - 2);
        if (!z || (size_t)(z - buf) < 10) jc_throw_sec("javax/crypto/BadPaddingException", "RSA PKCS1 padding error");
        size_t off2 = (size_t)(z - buf) + 1; memmove(buf, buf + off2, klen - off2); outlen = klen - off2;
      }
    }
    c->in.len = 0; c->out.len = 0; return jc_new_bytes(buf, outlen);
  }
  if (c->blockMode == MODE_GCM) {
    int tl = c->tagBits / 8;
    if (!c->gcmStarted) cipher_setup_gcm(c);
    JcBuf result = {0};
    if (c->mode == 1) {
      if (c->in.len > 0) {
        uint8_t *tmp = (uint8_t *)GC_MALLOC(c->in.len); memcpy(tmp, c->in.data, c->in.len);
        br_gcm_run(&c->gcm, 1, tmp, c->in.len); jc_buf_put(&result, tmp, c->in.len);
      }
      br_gcm_get_tag(&c->gcm, c->gcmTag); jc_buf_put(&result, c->gcmTag, (size_t)tl);
    } else {
      if (c->in.len < (size_t)tl) jc_throw_sec("javax/crypto/AEADBadTagException", "GCM tag missing");
      size_t clen = c->in.len - (size_t)tl; uint8_t got[16], calc[16];
      memcpy(got, c->in.data + clen, (size_t)tl);
      uint8_t *tmp = (uint8_t *)GC_MALLOC(clen ? clen : 1);
      if (clen) memcpy(tmp, c->in.data, clen);
      br_gcm_run(&c->gcm, 0, tmp, clen); br_gcm_get_tag(&c->gcm, calc);
      uint8_t diff = 0; for (int i = 0; i < tl; i++) diff |= (uint8_t)(got[i] ^ calc[i]);
      if (diff != 0) { c->in.len = 0; jc_throw_sec("javax/crypto/AEADBadTagException", "GCM tag mismatch"); }
      jc_buf_put(&result, tmp, clen);
    }
    c->in.len = 0; c->out.len = 0; c->gcmStarted = 0;
    return jc_new_bytes(result.data, result.len);
  }
  if (c->blockMode == MODE_CTR) {
    int64_t r = jc_new_bytes(c->out.data, c->out.len); c->out.len = 0; c->ctrInit = 0; return r;
  }
  if (c->padding) {
    if (c->mode == 1) {
      size_t pad = 16 - (c->in.len % 16); uint8_t pb[16]; memset(pb, (int)pad, pad); jc_buf_put(&c->in, pb, pad);
    } else if (c->in.len == 0 || (c->in.len % 16) != 0) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Invalid padded block length");
  } else if (c->in.len % 16 != 0) jc_throw_sec("javax/crypto/IllegalBlockSizeException", "Input length not multiple of block size");
  if (c->in.len > 0) {
    if (c->blockMode == MODE_CBC) cipher_do_cbc(c, (const uint8_t *)c->in.data, c->in.len, &c->out);
    else cipher_do_ecb(c, (const uint8_t *)c->in.data, c->in.len, &c->out);
  }
  c->in.len = 0;
  if (c->padding && c->mode == 2) {
    if (c->out.len == 0) jc_throw_sec("javax/crypto/BadPaddingException", "Bad padding");
    int pad = c->out.data[c->out.len - 1];
    if (pad < 1 || pad > 16 || (size_t)pad > c->out.len) jc_throw_sec("javax/crypto/BadPaddingException", "Bad padding");
    for (int i = 0; i < pad; i++) if (c->out.data[c->out.len - 1 - (size_t)i] != (uint8_t)pad) jc_throw_sec("javax/crypto/BadPaddingException", "Bad padding");
    c->out.len -= (size_t)pad;
  }
  int64_t r = jc_new_bytes(c->out.data, c->out.len); c->out.len = 0; return r;
}
int64_t jc_cipher_doFinal0(int64_t o) { return jc_cipher_doFinal(o, 0, 0, 0); }
int32_t jc_cipher_doFinal_into(int64_t o, int64_t inArr, int32_t inOff, int32_t inLen, int64_t outArr, int32_t outOff) {
  int64_t r = jc_cipher_doFinal(o, inArr, inOff, inLen);
  jc_array *src = jc_bytes_obj(r), *dst = jc_bytes_obj(outArr);
  if (outOff < 0 || outOff + src->length > dst->length) jc_throw_sec("javax/crypto/ShortBufferException", "Output buffer too small");
  if (src->length > 0) memcpy(dst->data + outOff, src->data, (size_t)src->length);
  return src->length;
}
int32_t jc_cipher_update_into(int64_t o, int64_t inArr, int32_t inOff, int32_t inLen, int64_t outArr, int32_t outOff) {
  int64_t r = jc_cipher_update(o, inArr, inOff, inLen);
  jc_array *src = jc_bytes_obj(r), *dst = jc_bytes_obj(outArr);
  if (outOff < 0 || outOff + src->length > dst->length) jc_throw_sec("javax/crypto/ShortBufferException", "Output buffer too small");
  if (src->length > 0) memcpy(dst->data + outOff, src->data, (size_t)src->length);
  return src->length;
}
int32_t jc_cipher_update_bb(int64_t o, int64_t in, int64_t out) {
  int32_t maxIn = 0; void *p = jc_bb_read_ptr(in, &maxIn);
  if (maxIn <= 0) return 0;
  uint8_t *tmp = (uint8_t *)GC_MALLOC((size_t)maxIn); memcpy(tmp, p, (size_t)maxIn);
  int64_t arr = jc_new_bytes(tmp, (size_t)maxIn);
  int64_t res = jc_cipher_update(o, arr, 0, maxIn);
  jc_array *r = jc_bytes_obj(res);
  int32_t maxOut = 0; void *op = jc_bb_write_ptr(out, &maxOut);
  int32_t n = r->length < maxOut ? r->length : maxOut;
  if (n > 0) memcpy(op, r->data, (size_t)n);
  jc_bb_commit_write(out, n);
  if (n == r->length) jc_bb_commit_write(in, maxIn);
  return n;
}
int32_t jc_cipher_getBlockSize(int64_t o) {
  JcCipher *c = cipher_of(o);
  if (c->kind == CIPHER_RSA) return 0;
  return (c->blockMode == MODE_ECB || c->blockMode == MODE_CBC) ? 16 : 1;
}
int32_t jc_cipher_getOutputSize(int64_t o, int32_t len) {
  JcCipher *c = cipher_of(o);
  if (c->kind == CIPHER_RSA) { JcKey *k = jc_key_state(*(int64_t *)c->key); return (int32_t)k->nlen; }
  if (c->blockMode == MODE_GCM) return len + (c->mode == 1 ? c->tagBits / 8 : -c->tagBits / 8);
  if (c->padding && c->blockMode != MODE_CTR) return ((len / 16) + 1) * 16;
  return len;
}
int64_t jc_cipher_getIV(int64_t o) { JcCipher *c = cipher_of(o); return c->ivlen > 0 ? jc_new_bytes(c->iv, (size_t)c->ivlen) : 0; }
int64_t jc_cipher_getAlgorithm(int64_t o) { return jc_cstr(cipher_of(o)->algName); }
int64_t jc_cipher_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJCE"); }
int64_t jc_cipher_getParameters(int64_t o) {
  JcCipher *c = cipher_of(o);
  jc_object *ob = (jc_object *)jc_alloc(jc_class_for_name("java/security/AlgorithmParameters"));
  jc_object *spec = NULL;
  if (c->blockMode == MODE_GCM) {
    spec = (jc_object *)jc_alloc(jc_class_for_name("javax/crypto/spec/GCMParameterSpec"));
    int64_t arr = jc_new_bytes(c->iv, c->ivlen > 0 ? (size_t)c->ivlen : 12);
    jc_gcmspec_init((int64_t)(intptr_t)spec, c->tagBits, arr, 0, -1);
  } else if (c->ivlen > 0) {
    spec = (jc_object *)jc_alloc(jc_class_for_name("javax/crypto/spec/IvParameterSpec"));
    int64_t arr = jc_new_bytes(c->iv, (size_t)c->ivlen);
    jc_paramspec_init_iv((int64_t)(intptr_t)spec, arr, 0, -1);
  }
  *(int64_t *)((char *)ob + 8) = spec ? (int64_t)(intptr_t)spec : 0;
  return (int64_t)(intptr_t)ob;
}

/* KeyGenerator */
typedef struct { char alg[32]; int bits; } JcKeyGen;
static JcKeyGen *kg_of(int64_t o) {
  if (o == 0) jc_throw_null();
  JcKeyGen *g = *(JcKeyGen **)((char *)(intptr_t)o + 8);
  if (!g) jc_throw_null();
  return g;
}
int64_t jc_keygenerator_getInstance(int64_t algStr) {
  char *name = jc_utf8(algStr);
  if (!name) jc_throw_sec("java/security/NoSuchAlgorithmException", "No algorithm");
  char up[32]; size_t j = 0;
  for (const char *p = name; *p && j < 31; p++) {
    char c = *p; if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c == '-' || c == '_') continue;
    up[j++] = c;
  }
  up[j] = 0; int bits = 0;
  if (strcmp(up, "AES") == 0) bits = 128;
  else if (strcmp(up, "HMACSHA1") == 0) bits = 160;
  else if (strcmp(up, "HMACSHA256") == 0) bits = 256;
  else if (strcmp(up, "HMACSHA384") == 0) bits = 384;
  else if (strcmp(up, "HMACSHA512") == 0) bits = 512;
  else if (strcmp(up, "DESEDE") == 0) bits = 168;
  else jc_throw_sec("java/security/NoSuchAlgorithmException", "Unsupported KeyGenerator algorithm");
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("javax/crypto/KeyGenerator"));
  JcKeyGen *g = (JcKeyGen *)GC_MALLOC(sizeof(JcKeyGen)); memset(g, 0, sizeof *g);
  snprintf(g->alg, sizeof g->alg, "%s", up); g->bits = bits;
  *(JcKeyGen **)((char *)o + 8) = g; return (int64_t)(intptr_t)o;
}
int64_t jc_keygenerator_getInstance_provider(int64_t alg, int64_t p) {
  jc_security_validate_provider(p, "KeyGenerator", jc_utf8(alg), NULL);
  return jc_keygenerator_getInstance(alg);
}
void jc_keygenerator_init(int64_t o, int32_t bits) { JcKeyGen *g = kg_of(o); if (bits > 0) g->bits = bits; }
void jc_keygenerator_init_rand(int64_t o, int32_t bits, int64_t r) { (void)r; jc_keygenerator_init(o, bits); }
int64_t jc_keygenerator_generateKey(int64_t o) {
  JcKeyGen *g = kg_of(o); int bytes = (g->bits + 7) / 8;
  if (strcmp(g->alg, "DESEDE") == 0) bytes = 24;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)bytes); jc_random_bytes(buf, (size_t)bytes);
  if (strncmp(g->alg, "HMACSHA", 7) == 0) {
    char tmp[64]; snprintf(tmp, sizeof tmp, "Hmac%s", g->alg + 4);
    return jc_key_secret_obj(buf, (size_t)bytes, tmp);
  }
  const char *alg = strcmp(g->alg, "DESEDE") == 0 ? "DESede" : "AES";
  return jc_key_secret_obj(buf, (size_t)bytes, alg);
}
int64_t jc_keygenerator_getAlgorithm(int64_t o) {
  JcKeyGen *g = kg_of(o);
  if (strncmp(g->alg, "HMACSHA", 7) == 0) { char b[64]; snprintf(b, sizeof b, "Hmac%s", g->alg + 4); return jc_cstr(b); }
  if (strcmp(g->alg, "DESEDE") == 0) return jc_cstr("DESede");
  return jc_cstr(g->alg);
}
int64_t jc_keygenerator_getProvider(int64_t o) { (void)o; return jc_provider_named("SunJCE"); }

void jc_md_update_bb(int64_t o, int64_t bb) {
  int32_t max = 0; void *p = jc_bb_read_ptr(bb, &max);
  if (max > 0) { int64_t arr = jc_new_bytes(p, (size_t)max); jc_md_update_range(o, arr, 0, max); jc_bb_commit_write(bb, max); }
}
void jc_mac_update_bb(int64_t o, int64_t bb) {
  int32_t max = 0; void *p = jc_bb_read_ptr(bb, &max);
  if (max > 0) { int64_t arr = jc_new_bytes(p, (size_t)max); jc_mac_update_range(o, arr, 0, max); jc_bb_commit_write(bb, max); }
}
int64_t jc_cipher_update_bb_2(int64_t o, int64_t in, int64_t out) { return jc_cipher_update_bb(o, in, out); }
