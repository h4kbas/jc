/* Signed JAR verification, Class signers, CodeSource, ProtectionDomain and
 * certificate metadata for class loading semantics. */
#include "jc_crypto_internal.h"
#include "jc_security_internal.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------- SHA-1/256 */

typedef struct sha256_ctx { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t blen; } sha256_ctx;
typedef struct sha1_ctx { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t blen; } sha1_ctx;

static uint32_t rol32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }

static void sha256_block(sha256_ctx *c, const uint8_t *p) {
  static const uint32_t k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
  uint32_t w[64];
  for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[i*4]<<24)|((uint32_t)p[i*4+1]<<16)|((uint32_t)p[i*4+2]<<8)|p[i*4+3];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = rol32(w[i-15],7)^rol32(w[i-15],18)^(w[i-15]>>3);
    uint32_t s1 = rol32(w[i-2],17)^rol32(w[i-2],19)^(w[i-2]>>10);
    w[i] = w[i-16] + s0 + w[i-7] + s1;
  }
  uint32_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7];
  for (int i = 0; i < 64; i++) {
    uint32_t S1 = rol32(e,6)^rol32(e,11)^rol32(e,25);
    uint32_t ch = (e & f) ^ (~e & g);
    uint32_t t1 = h + S1 + ch + k[i] + w[i];
    uint32_t S0 = rol32(a,2)^rol32(a,13)^rol32(a,22);
    uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
    uint32_t t2 = S0 + maj;
    h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
  }
  c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d; c->h[4]+=e; c->h[5]+=f; c->h[6]+=g; c->h[7]+=h;
}

static void sha256_init(sha256_ctx *c) {
  c->h[0]=0x6a09e667; c->h[1]=0xbb67ae85; c->h[2]=0x3c6ef372; c->h[3]=0xa54ff53a;
  c->h[4]=0x510e527f; c->h[5]=0x9b05688c; c->h[6]=0x1f83d9ab; c->h[7]=0x5be0cd19;
  c->len=0; c->blen=0;
}
static void sha256_update(sha256_ctx *c, const uint8_t *p, size_t n) {
  c->len += n;
  while (n > 0) {
    size_t take = 64 - c->blen; if (take > n) take = n;
    memcpy(c->buf + c->blen, p, take); c->blen += take; p += take; n -= take;
    if (c->blen == 64) { sha256_block(c, c->buf); c->blen = 0; }
  }
}
static void sha256_final(sha256_ctx *c, uint8_t out[32]) {
  uint64_t bits = c->len * 8;
  uint8_t pad = 0x80; sha256_update(c, &pad, 1);
  uint8_t zero = 0; while (c->blen != 56) sha256_update(c, &zero, 1);
  uint8_t lenb[8];
  for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)(bits >> (56 - i*8));
  sha256_update(c, lenb, 8);
  for (int i = 0; i < 8; i++) {
    out[i*4] = (uint8_t)(c->h[i] >> 24); out[i*4+1] = (uint8_t)(c->h[i] >> 16);
    out[i*4+2] = (uint8_t)(c->h[i] >> 8); out[i*4+3] = (uint8_t)c->h[i];
  }
}

static void sha1_block(sha1_ctx *c, const uint8_t *p) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[i*4]<<24)|((uint32_t)p[i*4+1]<<16)|((uint32_t)p[i*4+2]<<8)|p[i*4+3];
  for (int i = 16; i < 80; i++) w[i] = rol32(w[i-3]^w[i-8]^w[i-14]^w[i-16], 1);
  uint32_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4];
  for (int i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) { f = (b & cc) | (~b & d); k = 0x5a827999; }
    else if (i < 40) { f = b ^ cc ^ d; k = 0x6ed9eba1; }
    else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8f1bbcdc; }
    else { f = b ^ cc ^ d; k = 0xca62c1d6; }
    uint32_t t = rol32(a,5) + f + e + k + w[i];
    e=d; d=cc; cc=rol32(b,30); b=a; a=t;
  }
  c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d; c->h[4]+=e;
}
static void sha1_init(sha1_ctx *c) { c->h[0]=0x67452301; c->h[1]=0xefcdab89; c->h[2]=0x98badcfe; c->h[3]=0x10325476; c->h[4]=0xc3d2e1f0; c->len=0; c->blen=0; }
static void sha1_update(sha1_ctx *c, const uint8_t *p, size_t n) {
  c->len += n;
  while (n > 0) {
    size_t take = 64 - c->blen; if (take > n) take = n;
    memcpy(c->buf + c->blen, p, take); c->blen += take; p += take; n -= take;
    if (c->blen == 64) { sha1_block(c, c->buf); c->blen = 0; }
  }
}
static void sha1_final(sha1_ctx *c, uint8_t out[20]) {
  uint64_t bits = c->len * 8;
  uint8_t pad = 0x80; sha1_update(c, &pad, 1);
  uint8_t zero = 0; while (c->blen != 56) sha1_update(c, &zero, 1);
  uint8_t lenb[8];
  for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)(bits >> (56 - i*8));
  sha1_update(c, lenb, 8);
  for (int i = 0; i < 5; i++) {
    out[i*4] = (uint8_t)(c->h[i] >> 24); out[i*4+1] = (uint8_t)(c->h[i] >> 16);
    out[i*4+2] = (uint8_t)(c->h[i] >> 8); out[i*4+3] = (uint8_t)c->h[i];
  }
}

/* SHA-512 / SHA-384 */
typedef struct sha512_ctx { uint64_t h[8]; uint64_t len; uint8_t buf[128]; size_t blen; } sha512_ctx;

static uint64_t ror64(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }

static void sha512_block(sha512_ctx *c, const uint8_t *p) {
  static const uint64_t k[80] = {
    0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
    0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
    0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
    0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
    0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
    0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
    0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
    0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
    0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
    0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
    0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
    0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
    0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
    0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
    0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
    0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
    0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
    0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
    0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
    0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL};
  uint64_t w[80];
  for (int i = 0; i < 16; i++) {
    w[i] = 0;
    for (int j = 0; j < 8; j++) w[i] = (w[i] << 8) | p[i*8+j];
  }
  for (int i = 16; i < 80; i++) {
    uint64_t s0 = ror64(w[i-15],1)^ror64(w[i-15],8)^(w[i-15]>>7);
    uint64_t s1 = ror64(w[i-2],19)^ror64(w[i-2],61)^(w[i-2]>>6);
    w[i] = w[i-16] + s0 + w[i-7] + s1;
  }
  uint64_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7];
  for (int i = 0; i < 80; i++) {
    uint64_t S1 = ror64(e,14)^ror64(e,18)^ror64(e,41);
    uint64_t ch = (e & f) ^ (~e & g);
    uint64_t t1 = h + S1 + ch + k[i] + w[i];
    uint64_t S0 = ror64(a,28)^ror64(a,34)^ror64(a,39);
    uint64_t maj = (a & b) ^ (a & cc) ^ (b & cc);
    uint64_t t2 = S0 + maj;
    h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
  }
  c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d; c->h[4]+=e; c->h[5]+=f; c->h[6]+=g; c->h[7]+=h;
}
static void sha512_init(sha512_ctx *c, int is384) {
  static const uint64_t iv512[8] = {0x6a09e667f3bcc908ULL,0xbb67ae8584caa73bULL,0x3c6ef372fe94f82bULL,0xa54ff53a5f1d36f1ULL,0x510e527fade682d1ULL,0x9b05688c2b3e6c1fULL,0x1f83d9abfb41bd6bULL,0x5be0cd19137e2179ULL};
  static const uint64_t iv384[8] = {0xcbbb9d5dc1059ed8ULL,0x629a292a367cd507ULL,0x9159015a3070dd17ULL,0x152fecd8f70e5939ULL,0x67332667ffc00b31ULL,0x8eb44a8768581511ULL,0xdb0c2e0d64f98fa7ULL,0x47b5481dbefa4fa4ULL};
  memcpy(c->h, is384 ? iv384 : iv512, sizeof c->h);
  c->len=0; c->blen=0;
}
static void sha512_update(sha512_ctx *c, const uint8_t *p, size_t n) {
  c->len += n;
  while (n > 0) {
    size_t take = 128 - c->blen; if (take > n) take = n;
    memcpy(c->buf + c->blen, p, take); c->blen += take; p += take; n -= take;
    if (c->blen == 128) { sha512_block(c, c->buf); c->blen = 0; }
  }
}
static void sha512_final(sha512_ctx *c, uint8_t *out, int outLen) {
  uint64_t bits = c->len * 8;
  uint8_t pad = 0x80; sha512_update(c, &pad, 1);
  uint8_t zero = 0; while (c->blen != 112) sha512_update(c, &zero, 1);
  uint8_t lenb[16];
  memset(lenb, 0, 8);
  for (int i = 0; i < 8; i++) lenb[8+i] = (uint8_t)(bits >> (56 - i*8));
  sha512_update(c, lenb, 16);
  for (int i = 0; i < outLen / 8; i++) {
    for (int j = 0; j < 8; j++) out[i*8+j] = (uint8_t)(c->h[i] >> (56 - j*8));
  }
}

/* ------------------------------------------------------------- base64/DER */

static uint8_t *sign_b64_decode(const char *s, size_t len, int32_t *outLen) {
  uint8_t *out = (uint8_t *)GC_MALLOC(len + 1);
  int32_t n = 0;
  uint32_t val = 0;
  int bits = 0;
  for (size_t i = 0; i < len; i++) {
    unsigned char ch = (unsigned char)s[i];
    if (isspace(ch)) continue;
    if (ch == '=') break;
    int v;
    if (ch >= 'A' && ch <= 'Z') v = ch - 'A';
    else if (ch >= 'a' && ch <= 'z') v = ch - 'a' + 26;
    else if (ch >= '0' && ch <= '9') v = ch - '0' + 52;
    else if (ch == '+') v = 62;
    else if (ch == '/') v = 63;
    else continue;
    val = (val << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[n++] = (uint8_t)(val >> bits);
    }
  }
  *outLen = n;
  return out;
}

typedef struct der_tlv {
  uint8_t tag;
  const uint8_t *content;
  size_t len;
  const uint8_t *start;
  size_t total;
} der_tlv;

static int der_read(const uint8_t *p, size_t avail, der_tlv *out) {
  if (avail < 2) return 0;
  out->start = p;
  out->tag = p[0];
  size_t pos = 1;
  size_t len = 0;
  uint8_t b = p[pos++];
  if (b & 0x80) {
    int n = b & 0x7F;
    if (n == 0 || n > 4 || pos + (size_t)n > avail) return 0;
    for (int i = 0; i < n; i++) len = (len << 8) | p[pos++];
  } else {
    len = b;
  }
  if (pos + len > avail) return 0;
  out->content = p + pos;
  out->len = len;
  out->total = pos + len;
  return 1;
}

static der_tlv der_step(const uint8_t **p, size_t *avail) {
  der_tlv t;
  memset(&t, 0, sizeof t);
  if (!der_read(*p, *avail, &t)) return t;
  *p += t.total;
  *avail -= t.total;
  return t;
}

static int der_oid_eq(const der_tlv *t, const uint8_t *oid, size_t len) {
  return t->tag == 0x06 && t->len == len && memcmp(t->content, oid, len) == 0;
}

static char *der_trim_alloc(const uint8_t *p, size_t n) {
  char *s = (char *)GC_MALLOC(n + 1);
  memcpy(s, p, n);
  s[n] = 0;
  return s;
}

/* Build a readable DN from an X.501 Name SEQUENCE. */
static char *parse_x509_name(const uint8_t *data, size_t len) {
  der_tlv seq;
  if (!der_read(data, len, &seq) || seq.tag != 0x30) return der_trim_alloc((const uint8_t *)"", 0);
  const uint8_t *p = seq.content;
  size_t avail = seq.len;
  char *out = (char *)GC_MALLOC(1);
  out[0] = 0;
  size_t outLen = 0;
  while (avail > 0) {
    der_tlv rdn = der_step(&p, &avail);
    if (rdn.total == 0 || rdn.tag != 0x31) break;
    const uint8_t *rp = rdn.content;
    size_t ravail = rdn.len;
    while (ravail > 0) {
      der_tlv atv = der_step(&rp, &ravail);
      if (atv.total == 0 || atv.tag != 0x30) break;
      const uint8_t *ap = atv.content;
      size_t aavail = atv.len;
      der_tlv oid = der_step(&ap, &aavail);
      der_tlv val = der_step(&ap, &aavail);
      if (oid.total == 0 || val.total == 0) continue;
      const char *name = NULL;
      static const uint8_t oid_cn[] = {0x55,0x04,0x03};
      static const uint8_t oid_o[] = {0x55,0x04,0x0a};
      static const uint8_t oid_ou[] = {0x55,0x04,0x0b};
      static const uint8_t oid_c[] = {0x55,0x04,0x06};
      static const uint8_t oid_l[] = {0x55,0x04,0x07};
      static const uint8_t oid_st[] = {0x55,0x04,0x08};
      if (der_oid_eq(&oid, oid_cn, sizeof oid_cn)) name = "CN";
      else if (der_oid_eq(&oid, oid_o, sizeof oid_o)) name = "O";
      else if (der_oid_eq(&oid, oid_ou, sizeof oid_ou)) name = "OU";
      else if (der_oid_eq(&oid, oid_c, sizeof oid_c)) name = "C";
      else if (der_oid_eq(&oid, oid_l, sizeof oid_l)) name = "L";
      else if (der_oid_eq(&oid, oid_st, sizeof oid_st)) name = "ST";
      if (name == NULL) continue;
      size_t vlen = val.len;
      char *vtext;
      if (val.tag == 0x1E) {
        size_t chars = vlen / 2;
        vtext = (char *)GC_MALLOC(chars * 3 + 1);
        size_t vn = 0;
        for (size_t i = 0; i + 1 < vlen; i += 2) {
          uint32_t cp = ((uint32_t)val.content[i] << 8) | val.content[i+1];
          if (cp < 0x80) vtext[vn++] = (char)cp;
          else if (cp < 0x800) { vtext[vn++] = (char)(0xC0 | (cp >> 6)); vtext[vn++] = (char)(0x80 | (cp & 0x3F)); }
          else { vtext[vn++] = (char)(0xE0 | (cp >> 12)); vtext[vn++] = (char)(0x80 | ((cp >> 6) & 0x3F)); vtext[vn++] = (char)(0x80 | (cp & 0x3F)); }
        }
        vtext[vn] = 0;
      } else {
        vtext = der_trim_alloc(val.content, vlen);
      }
      size_t nlen = strlen(name) + 1 + strlen(vtext);
      char *grown = (char *)GC_MALLOC(outLen + (outLen ? 1 : 0) + nlen + 1);
      size_t pos = 0;
      memcpy(grown + pos, name, strlen(name)); pos += strlen(name);
      grown[pos++] = '=';
      memcpy(grown + pos, vtext, strlen(vtext)); pos += strlen(vtext);
      if (outLen) { grown[pos++] = ','; memcpy(grown + pos, out, outLen); pos += outLen; }
      grown[pos] = 0;
      out = grown;
      outLen = pos;
    }
  }
  return out;
}

static char *x509_subject_from_der(const uint8_t *der, size_t len, int32_t issuer) {
  der_tlv cert, tbs;
  if (!der_read(der, len, &cert) || cert.tag != 0x30) return der_trim_alloc((const uint8_t *)"", 0);
  if (!der_read(cert.content, cert.len, &tbs) || tbs.tag != 0x30) return der_trim_alloc((const uint8_t *)"", 0);
  const uint8_t *p = tbs.content;
  size_t avail = tbs.len;
  der_tlv t = der_step(&p, &avail);
  if (t.tag == 0xA0) t = der_step(&p, &avail); /* version, then serialNumber */
  /* signature algorithm */
  t = der_step(&p, &avail);
  /* issuer */
  t = der_step(&p, &avail);
  if (issuer) return parse_x509_name(t.start, t.total);
  /* validity */
  t = der_step(&p, &avail);
  /* subject */
  t = der_step(&p, &avail);
  return parse_x509_name(t.start, t.total);
}

/* Extract X.509 certificates from a PKCS#7 SignedData block. */
typedef struct cert_blob {
  uint8_t *der;
  int32_t len;
  char *subject;
  char *issuer;
} cert_blob;

static int collect_certs_from_signeddata(const uint8_t *data, size_t len,
                                         cert_blob **out, int32_t *outCount) {
  *out = NULL;
  *outCount = 0;
  der_tlv ci;
  if (!der_read(data, len, &ci) || ci.tag != 0x30) return 0;
  const uint8_t *p = ci.content;
  size_t avail = ci.len;
  der_tlv oid = der_step(&p, &avail);
  (void)oid;
  der_tlv wrap = der_step(&p, &avail);
  if (wrap.tag != 0xA0) return 0;
  der_tlv sd;
  if (!der_read(wrap.content, wrap.len, &sd) || sd.tag != 0x30) return 0;
  const uint8_t *sp = sd.content;
  size_t savail = sd.len;
  der_step(&sp, &savail); /* version */
  der_step(&sp, &savail); /* digestAlgorithms */
  der_step(&sp, &savail); /* contentInfo */
  int32_t cap = 0;
  cert_blob *list = NULL;
  while (savail > 0) {
    der_tlv t = der_step(&sp, &savail);
    if (t.total == 0) break;
    if (t.tag != 0xA0) continue; /* optional certs [0] */
    const uint8_t *cp = t.content;
    size_t cavail = t.len;
    while (cavail > 0) {
      der_tlv cert = der_step(&cp, &cavail);
      if (cert.total == 0) break;
      if (cert.tag != 0x30) continue;
      if (*outCount == cap) {
        cap = cap ? cap * 2 : 4;
        cert_blob *grown = (cert_blob *)GC_MALLOC(sizeof(cert_blob) * (size_t)cap);
        if (*outCount > 0) memcpy(grown, list, sizeof(cert_blob) * (size_t)*outCount);
        list = grown;
      }
      cert_blob *b = &list[*outCount];
      b->der = (uint8_t *)GC_MALLOC(cert.total);
      memcpy(b->der, cert.start, cert.total);
      b->len = (int32_t)cert.total;
      b->subject = x509_subject_from_der(cert.start, cert.total, 0);
      b->issuer = x509_subject_from_der(cert.start, cert.total, 1);
      (*outCount)++;
    }
  }
  *out = list;
  return *outCount > 0;
}

/* ---------------------------------------------------------- jar verify */

typedef struct manifest_digest {
  char *name;
  char *alg;
  char *value;
  struct manifest_digest *next;
} manifest_digest;

static int sign_streq_nocase(const char *a, const char *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return 0;
  }
  return 1;
}

static void add_manifest_digest(manifest_digest **head, const char *name, const char *alg, const char *val) {
  manifest_digest *d = (manifest_digest *)GC_MALLOC(sizeof(manifest_digest));
  size_t n = strlen(name), a = strlen(alg), v = strlen(val);
  d->name = (char *)GC_MALLOC(n + 1); memcpy(d->name, name, n + 1);
  d->alg = (char *)GC_MALLOC(a + 1); memcpy(d->alg, alg, a + 1);
  d->value = (char *)GC_MALLOC(v + 1); memcpy(d->value, val, v + 1);
  d->next = *head;
  *head = d;
}

static manifest_digest *parse_manifest_digests(const uint8_t *data, int32_t len) {
  manifest_digest *head = NULL;
  char *cur_name = NULL;
  /* Unfold continuation lines (leading space/tab) first. */
  char *raw = (char *)GC_MALLOC((size_t)len + 1);
  memcpy(raw, data, (size_t)len);
  raw[len] = 0;
  char *buf = (char *)GC_MALLOC((size_t)len * 2 + 2);
  size_t bout = 0;
  for (int32_t i = 0; i < len; ) {
    int32_t j = i;
    while (j < len && raw[j] != '\n') j++;
    int32_t k = j;
    if (k > i && raw[k-1] == '\r') k--;
    if (k > i && (raw[i] == ' ' || raw[i] == '\t') && bout > 0) {
      size_t start = (size_t)i + 1;
      size_t skip = 1;
      while (start < (size_t)k && (raw[start] == ' ' || raw[start] == '\t')) { start++; skip++; }
      memcpy(buf + bout, raw + start, (size_t)k - start);
      bout += (size_t)k - start;
      (void)skip;
    } else {
      if (bout > 0) buf[bout++] = '\n';
      memcpy(buf + bout, raw + i, (size_t)k - (size_t)i);
      bout += (size_t)k - (size_t)i;
    }
    i = j < len ? j + 1 : len;
  }
  buf[bout] = 0;
  char *line = buf;
  char *end = buf + bout;
  while (line < end) {
    char *nl = memchr(line, '\n', (size_t)(end - line));
    char *next = nl ? nl + 1 : end;
    char *le = nl ? nl : end;
    if (le > line && le[-1] == '\r') le--;
    if (le == line) {
      cur_name = NULL;
      line = next;
      continue;
    }
    char *colon = memchr(line, ':', (size_t)(le - line));
    if (colon != NULL) {
      size_t klen = (size_t)(colon - line);
      char *v = colon + 1;
      while (v < le && (*v == ' ' || *v == '\t')) v++;
      size_t vlen = (size_t)(le - v);
      if (klen == 4 && sign_streq_nocase(line, "Name", 4)) {
        cur_name = (char *)GC_MALLOC(vlen + 1);
        memcpy(cur_name, v, vlen);
        cur_name[vlen] = 0;
      } else if (cur_name != NULL && klen >= 7) {
        const char *sfx = "-digest";
        size_t sl = strlen(sfx);
        if (klen > sl && sign_streq_nocase(line + klen - sl, sfx, sl)) {
          size_t alen = klen - sl;
          char *alg = (char *)GC_MALLOC(alen + 1);
          memcpy(alg, line, alen);
          alg[alen] = 0;
          char *val = (char *)GC_MALLOC(vlen + 1);
          memcpy(val, v, vlen);
          val[vlen] = 0;
          add_manifest_digest(&head, cur_name, alg, val);
        }
      }
    }
    line = next;
  }
  return head;
}

static int sign_digest_alg(const char *alg) {
  if (alg == NULL) return 0;
  if (strcasecmp(alg, "SHA-256") == 0 || strcasecmp(alg, "SHA256") == 0) return 1;
  if (strcasecmp(alg, "SHA-1") == 0 || strcasecmp(alg, "SHA1") == 0) return 2;
  if (strcasecmp(alg, "SHA-384") == 0 || strcasecmp(alg, "SHA384") == 0) return 3;
  if (strcasecmp(alg, "SHA-512") == 0 || strcasecmp(alg, "SHA512") == 0) return 4;
  return 0;
}

static int digest_matches(const char *alg, const char *b64, const uint8_t *data, int32_t len) {
  int kind = sign_digest_alg(alg);
  if (kind == 0) return 0;
  int32_t blen = 0;
  uint8_t *want = sign_b64_decode(b64, strlen(b64), &blen);
  if (want == NULL || blen <= 0) return 0;
  if (kind == 1) {
    uint8_t out[32];
    sha256_ctx c; sha256_init(&c); sha256_update(&c, data, (size_t)len); sha256_final(&c, out);
    return blen == 32 && memcmp(want, out, 32) == 0;
  }
  if (kind == 2) {
    uint8_t out[20];
    sha1_ctx c; sha1_init(&c); sha1_update(&c, data, (size_t)len); sha1_final(&c, out);
    return blen == 20 && memcmp(want, out, 20) == 0;
  }
  if (kind == 3) {
    uint8_t out[48];
    sha512_ctx c; sha512_init(&c, 1); sha512_update(&c, data, (size_t)len); sha512_final(&c, out, 48);
    return blen == 48 && memcmp(want, out, 48) == 0;
  }
  uint8_t out[64];
  sha512_ctx c; sha512_init(&c, 0); sha512_update(&c, data, (size_t)len); sha512_final(&c, out, 64);
  return blen == 64 && memcmp(want, out, 64) == 0;
}


/* -------------------------------------------------- manifest/SF verify */

typedef struct mf_attr {
  char *key;
  char *value;
  struct mf_attr *next;
} mf_attr;

typedef struct mf_section {
  const uint8_t *raw;
  size_t raw_len;
  mf_attr *attrs;
  struct mf_section *next;
} mf_section;

static const char *mf_attr_get(mf_section *s, const char *key) {
  if (s == NULL) return NULL;
  for (mf_attr *a = s->attrs; a != NULL; a = a->next)
    if (strcasecmp(a->key, key) == 0) return a->value;
  return NULL;
}

static const char *mf_attr_endswith(mf_section *s, const char *suffix) {
  if (s == NULL) return NULL;
  size_t sl = strlen(suffix);
  for (mf_attr *a = s->attrs; a != NULL; a = a->next) {
    size_t kl = strlen(a->key);
    if (kl >= sl && strcasecmp(a->key + kl - sl, suffix) == 0) return a->value;
  }
  return NULL;
}

static const char *mf_attr_key_endswith(mf_section *s, const char *suffix) {
  if (s == NULL) return NULL;
  size_t sl = strlen(suffix);
  for (mf_attr *a = s->attrs; a != NULL; a = a->next) {
    size_t kl = strlen(a->key);
    if (kl >= sl && strcasecmp(a->key + kl - sl, suffix) == 0) return a->key;
  }
  return NULL;
}

static mf_section *parse_mf_sections(const uint8_t *data, int32_t len) {
  mf_section *head = NULL, *tail = NULL;
  int32_t pos = 0;
  while (pos < len) {
    int32_t start = pos;
    int32_t end = len;
    for (int32_t i = pos; i < len; i++) {
      if (data[i] == '\n') {
        int32_t j = i + 1;
        if (j < len && data[j] == '\n') { end = j + 1; break; }
        if (j + 1 < len && data[j] == '\r' && data[j + 1] == '\n') { end = j + 2; break; }
      }
    }
    mf_section *sec = (mf_section *)GC_MALLOC(sizeof(mf_section));
    memset(sec, 0, sizeof *sec);
    sec->raw = data + start;
    sec->raw_len = (size_t)(end - start);
    /* Unfold and parse lines inside this section without the trailing blank line. */
    int32_t body_len = (int32_t)sec->raw_len;
    while (body_len > 0 && (data[start + body_len - 1] == '\n' || data[start + body_len - 1] == '\r')) body_len--;
    /* walk line by line, unfolding continuation lines */
    int32_t i = 0;
    char *line = NULL; size_t linecap = 0, linelen = 0;
    while (i <= body_len) {
      int32_t j = i;
      while (j < body_len && data[start + j] != '\n') j++;
      int32_t k = j;
      if (k > i && data[start + k - 1] == '\r') k--;
      if (k > i && (data[start + i] == ' ' || data[start + i] == '\t')) {
        size_t extra = (size_t)(k - i - 1);
        line = (char *)GC_MALLOC(linelen + extra + 1);
        /* not efficient but headers are short; realloc from previous storage */
        /* This branch is handled below with a small accumulator */
      }
      i = j + 1;
      if (j >= body_len) break;
    }
    /* simpler line accumulator */
    char *acc = NULL; size_t acclen = 0;
    i = 0;
    while (i < body_len) {
      int32_t j = i;
      while (j < body_len && data[start + j] != '\n') j++;
      int32_t k = j;
      if (k > i && data[start + k - 1] == '\r') k--;
      if (k > i && (data[start + i] == ' ' || data[start + i] == '\t') && acc != NULL) {
        size_t extra = (size_t)(k - i - 1);
        char *na = (char *)GC_MALLOC(acclen + extra + 1);
        if (acclen) memcpy(na, acc, acclen);
        if (extra) memcpy(na + acclen, data + start + i + 1, extra);
        na[acclen + extra] = 0;
        acc = na; acclen += extra;
      } else {
        if (acclen > 0) {
          char *colon = memchr(acc, ':', acclen);
          if (colon != NULL) {
            size_t kl = (size_t)(colon - acc);
            char *val = (char *)colon + 1;
            size_t vl = acclen - kl - 1;
            while (vl > 0 && (*val == ' ' || *val == '\t')) { val++; vl--; }
            mf_attr *a = (mf_attr *)GC_MALLOC(sizeof(mf_attr));
            a->key = (char *)GC_MALLOC(kl + 1);
            memcpy(a->key, acc, kl); a->key[kl] = 0;
            a->value = (char *)GC_MALLOC(vl + 1);
            if (vl) memcpy(a->value, val, vl); a->value[vl] = 0;
            a->next = sec->attrs; sec->attrs = a;
          }
        }
        acc = (char *)GC_MALLOC((size_t)(k - i) + 1);
        if (k > i) memcpy(acc, data + start + i, (size_t)(k - i));
        acc[k - i] = 0;
        acclen = (size_t)(k - i);
      }
      i = j + 1;
      if (j >= body_len) break;
    }
    if (acclen > 0) {
      char *colon = memchr(acc, ':', acclen);
      if (colon != NULL) {
        size_t kl = (size_t)(colon - acc);
        char *val = (char *)colon + 1;
        size_t vl = acclen - kl - 1;
        while (vl > 0 && (*val == ' ' || *val == '\t')) { val++; vl--; }
        mf_attr *a = (mf_attr *)GC_MALLOC(sizeof(mf_attr));
        a->key = (char *)GC_MALLOC(kl + 1);
        memcpy(a->key, acc, kl); a->key[kl] = 0;
        a->value = (char *)GC_MALLOC(vl + 1);
        if (vl) memcpy(a->value, val, vl); a->value[vl] = 0;
        a->next = sec->attrs; sec->attrs = a;
      }
    }
    if (head == NULL) head = sec; else tail->next = sec;
    tail = sec;
    pos = end;
    if (pos <= start) break;
  }
  return head;
}

static void verify_sf_digests(const char *entry_name, const uint8_t *manifest, int32_t manifest_len,
                              const uint8_t *sf, int32_t sf_len) {
  mf_section *msf = parse_mf_sections(manifest, manifest_len);
  mf_section *ssf = parse_mf_sections(sf, sf_len);
  if (msf == NULL || ssf == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signed jar: empty signature file");
    return;
  }
  int manifest_ok = 0;
  for (mf_attr *a = ssf->attrs; a != NULL; a = a->next) {
    if (strcasecmp(a->key, "Signature-Version") == 0) continue;
    size_t kl = strlen(a->key);
    const char *suf = "-Digest-Manifest";
    size_t sl = strlen(suf);
    if (kl > sl && strcasecmp(a->key + kl - sl, suf) == 0) {
      char alg[64];
      size_t al = kl - sl;
      if (al >= sizeof alg) continue;
      memcpy(alg, a->key, al); alg[al] = 0;
      if (!digest_matches(alg, a->value, manifest, manifest_len)) {
        jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signature file digest for manifest");
        return;
      }
      manifest_ok = 1;
    }
  }
  if (!manifest_ok) {
    const char *main_suf = "-Digest-Manifest-Main-Attributes";
    size_t msl = strlen(main_suf);
    const char *key = mf_attr_key_endswith(ssf, main_suf);
    if (key == NULL) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signed jar: signature file has no manifest digest");
      return;
    }
    char alg[64]; size_t al = strlen(key) - msl;
    if (al >= sizeof alg) al = sizeof alg - 1;
    memcpy(alg, key, al); alg[al] = 0;
    if (!digest_matches(alg, mf_attr_get(ssf, key), msf->raw, (int32_t)msf->raw_len)) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid manifest main attributes digest");
      return;
    }
    /* verify each manifest entry section against matching SF section */
    for (mf_section *ms = msf->next; ms != NULL; ms = ms->next) {
      const char *nm = mf_attr_get(ms, "Name");
      if (nm == NULL) continue;
      mf_section *match = NULL;
      for (mf_section *ss = ssf->next; ss != NULL; ss = ss->next) {
        const char *sn = mf_attr_get(ss, "Name");
        if (sn != NULL && strcmp(sn, nm) == 0) { match = ss; break; }
      }
      if (match == NULL) {
        char msg[512]; snprintf(msg, sizeof msg, "invalid signed jar: no signature file section for %s", nm);
        jc_throw_class(jc_class_for_name("java/lang/SecurityException"), msg);
        return;
      }
      int found = 0;
      for (mf_attr *a = match->attrs; a != NULL; a = a->next) {
        size_t kl = strlen(a->key);
        const char *suf = "-Digest";
        size_t sl = strlen(suf);
        if (kl > sl && strcasecmp(a->key + kl - sl, suf) == 0) {
          char dalg[64]; size_t dl = kl - sl;
          if (dl >= sizeof dalg) continue;
          memcpy(dalg, a->key, dl); dalg[dl] = 0;
          if (!digest_matches(dalg, a->value, ms->raw, (int32_t)ms->raw_len)) {
            char msg[512]; snprintf(msg, sizeof msg, "invalid signature file digest for %s", nm);
            jc_throw_class(jc_class_for_name("java/lang/SecurityException"), msg);
            return;
          }
          found = 1;
        }
      }
      if (!found) {
        jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signature file section");
        return;
      }
    }
  }
  (void)entry_name;
}

/* ------------------------------------------------------ PKCS#7 verify */

static int cert_serial_issuer(const uint8_t *der, size_t len,
                              const uint8_t **serial, size_t *serial_len,
                              const uint8_t **issuer, size_t *issuer_len) {
  der_tlv cert, tbs;
  if (!der_read(der, len, &cert) || cert.tag != 0x30) return 0;
  if (!der_read(cert.content, cert.len, &tbs) || tbs.tag != 0x30) return 0;
  const uint8_t *p = tbs.content; size_t avail = tbs.len;
  der_tlv t = der_step(&p, &avail);
  if (t.tag == 0xA0) t = der_step(&p, &avail);
  if (t.tag != 0x02) return 0;
  *serial = t.content; *serial_len = t.len;
  der_step(&p, &avail); /* sig alg */
  const uint8_t *is = p;
  t = der_step(&p, &avail);
  if (t.tag != 0x30) return 0;
  *issuer = is; *issuer_len = t.total;
  return 1;
}

static int oid_alg(const der_tlv *seq, int *is_ec, int *combined_hash) {
  *is_ec = 0; *combined_hash = 0;
  if (seq->tag != 0x30) return 0;
  *is_ec = 0; *combined_hash = 0;
  return 1;
}

static int der_oid_to_hash_alg(const uint8_t *oid, size_t len) {
  static const uint8_t MD5[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x05};
  static const uint8_t SHA1[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x05}; /* unused */
  static const uint8_t SHA1R[] = {0x2B,0x0E,0x03,0x02,0x1A};
  static const uint8_t SHA256[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x01};
  static const uint8_t SHA384[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x02};
  static const uint8_t SHA512[] = {0x60,0x86,0x48,0x01,0x65,0x03,0x04,0x02,0x03};
  (void)SHA1;
  if (len == sizeof MD5 && memcmp(oid, MD5, len) == 0) return JC_HASH_MD5;
  if (len == sizeof SHA1R && memcmp(oid, SHA1R, len) == 0) return JC_HASH_SHA1;
  if (len == sizeof SHA256 && memcmp(oid, SHA256, len) == 0) return JC_HASH_SHA256;
  if (len == sizeof SHA384 && memcmp(oid, SHA384, len) == 0) return JC_HASH_SHA384;
  if (len == sizeof SHA512 && memcmp(oid, SHA512, len) == 0) return JC_HASH_SHA512;
  return 0;
}

static int verify_pkcs7_signature_bytes(int64_t certObj, int *digest_alg_hint,
                                        const uint8_t *data, size_t data_len,
                                        const uint8_t *sig, size_t siglen,
                                        const uint8_t *sig_alg_oid, size_t sig_alg_len) {
  static const uint8_t RSA_ENC[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x01};
  static const uint8_t RSA_SHA1[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x05};
  static const uint8_t RSA_SHA256[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0B};
  static const uint8_t RSA_SHA384[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0C};
  static const uint8_t RSA_SHA512[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x01,0x0D};
  static const uint8_t EC_SHA1[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x01};
  static const uint8_t EC_SHA256[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x02};
  static const uint8_t EC_SHA384[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x03};
  static const uint8_t EC_SHA512[] = {0x2A,0x86,0x48,0xCE,0x3D,0x04,0x03,0x04};
  int alg = *digest_alg_hint;
  int is_ec = 0;
  if (sig_alg_len == sizeof EC_SHA1 && memcmp(sig_alg_oid, EC_SHA1, sig_alg_len) == 0) { alg = JC_HASH_SHA1; is_ec = 1; }
  else if (sig_alg_len == sizeof EC_SHA256 && memcmp(sig_alg_oid, EC_SHA256, sig_alg_len) == 0) { alg = JC_HASH_SHA256; is_ec = 1; }
  else if (sig_alg_len == sizeof EC_SHA384 && memcmp(sig_alg_oid, EC_SHA384, sig_alg_len) == 0) { alg = JC_HASH_SHA384; is_ec = 1; }
  else if (sig_alg_len == sizeof EC_SHA512 && memcmp(sig_alg_oid, EC_SHA512, sig_alg_len) == 0) { alg = JC_HASH_SHA512; is_ec = 1; }
  else if (sig_alg_len == sizeof RSA_SHA1 && memcmp(sig_alg_oid, RSA_SHA1, sig_alg_len) == 0) alg = JC_HASH_SHA1;
  else if (sig_alg_len == sizeof RSA_SHA256 && memcmp(sig_alg_oid, RSA_SHA256, sig_alg_len) == 0) alg = JC_HASH_SHA256;
  else if (sig_alg_len == sizeof RSA_SHA384 && memcmp(sig_alg_oid, RSA_SHA384, sig_alg_len) == 0) alg = JC_HASH_SHA384;
  else if (sig_alg_len == sizeof RSA_SHA512 && memcmp(sig_alg_oid, RSA_SHA512, sig_alg_len) == 0) alg = JC_HASH_SHA512;
  else if (sig_alg_len == sizeof RSA_ENC && memcmp(sig_alg_oid, RSA_ENC, sig_alg_len) == 0) {}
  else return 0;
  if (alg == 0) alg = JC_HASH_SHA256;
  uint8_t hash[64];
  jc_hash_data(alg, data, data_len, hash);
  int64_t pkObj = jc_x509_pubkey_obj(certObj);
  if (pkObj == 0) return 0;
  JcKey *pk = jc_key_state(pkObj);
  if (pk == NULL) return 0;
  if (pk->kind == JC_KEY_EC_PUB) {
    br_ec_public_key ek;
    if (!jc_key_ec_public(pk, &ek)) return 0;
    return (int)br_ecdsa_vrfy_asn1_get_default()(br_ec_get_default(), hash, (size_t)jc_hash_size(alg), &ek, sig, siglen);
  }
  if (pk->kind != JC_KEY_RSA_PUB) return 0;
  br_rsa_public_key rk;
  if (!jc_key_rsa_public(pk, &rk)) return 0;
  unsigned char got[64];
  static const unsigned char O_MD5[] = {0x08,0x2A,0x86,0x48,0x86,0xF7,0x0D,0x02,0x05};
  const unsigned char *ho = alg == JC_HASH_MD5 ? O_MD5 : alg == JC_HASH_SHA1 ? BR_HASH_OID_SHA1 :
                            alg == JC_HASH_SHA224 ? BR_HASH_OID_SHA224 : alg == JC_HASH_SHA256 ? BR_HASH_OID_SHA256 :
                            alg == JC_HASH_SHA384 ? BR_HASH_OID_SHA384 : BR_HASH_OID_SHA512;
  if (!br_rsa_pkcs1_vrfy_get_default()(sig, siglen, ho, (size_t)jc_hash_size(alg), &rk, got)) return 0;
  return memcmp(got, hash, (size_t)jc_hash_size(alg)) == 0;
}

static int verify_pkcs7_block(const uint8_t *data, size_t len, const uint8_t *sf, int32_t sf_len,
                              cert_blob **out, int32_t *outCount) {
  *out = NULL; *outCount = 0;
  der_tlv ci;
  if (!der_read(data, len, &ci) || ci.tag != 0x30) return 0;
  const uint8_t *p = ci.content; size_t avail = ci.len;
  der_step(&p, &avail); /* contentType */
  der_tlv wrap = der_step(&p, &avail);
  if (wrap.tag != 0xA0) return 0;
  der_tlv sd;
  if (!der_read(wrap.content, wrap.len, &sd) || sd.tag != 0x30) return 0;
  const uint8_t *sp = sd.content; size_t savail = sd.len;
  der_step(&sp, &savail); /* version */
  der_step(&sp, &savail); /* digestAlgorithms */
  der_step(&sp, &savail); /* contentInfo */
  cert_blob *certs = NULL; int32_t certCount = 0;
  der_tlv signerSet; memset(&signerSet, 0, sizeof signerSet);
  while (savail > 0) {
    der_tlv t = der_step(&sp, &savail);
    if (t.total == 0) break;
    if (t.tag == 0xA0) {
      const uint8_t *cp = t.content; size_t cavail = t.len;
      while (cavail > 0) {
        der_tlv cert = der_step(&cp, &cavail);
        if (cert.total == 0) break;
        if (cert.tag != 0x30) continue;
        cert_blob *grown = (cert_blob *)GC_MALLOC(sizeof(cert_blob) * (size_t)(certCount + 1));
        if (certCount > 0) memcpy(grown, certs, sizeof(cert_blob) * (size_t)certCount);
        certs = grown;
        cert_blob *b = &certs[certCount];
        memset(b, 0, sizeof *b);
        b->der = (uint8_t *)GC_MALLOC(cert.total);
        memcpy(b->der, cert.start, cert.total);
        b->len = (int32_t)cert.total;
        b->subject = x509_subject_from_der(cert.start, cert.total, 0);
        b->issuer = x509_subject_from_der(cert.start, cert.total, 1);
        certCount++;
      }
    } else if (t.tag == 0x31) {
      signerSet = t;
      break;
    }
  }
  if (certCount == 0 || signerSet.tag != 0x31) return 0;
  int verified = 0;
  const uint8_t *sip = signerSet.content; size_t siavail = signerSet.len;
  while (siavail > 0) {
    der_tlv si = der_step(&sip, &siavail);
    if (si.total == 0 || si.tag != 0x30) continue;
    const uint8_t *q = si.content; size_t qavail = si.len;
    der_tlv ver = der_step(&q, &qavail); (void)ver;
    der_tlv sid = der_step(&q, &qavail);
    der_tlv dAlg = der_step(&q, &qavail);
    if (dAlg.tag != 0x30) return 0;
    const uint8_t *dp = dAlg.content; size_t davail = dAlg.len;
    der_tlv dOid = der_step(&dp, &davail);
    if (dOid.tag != 0x06) return 0;
    int digest_alg = der_oid_to_hash_alg(dOid.content, dOid.len);
    if (digest_alg == 0) return 0;
    der_tlv next = der_step(&q, &qavail);
    der_tlv signedAttrs; memset(&signedAttrs, 0, sizeof signedAttrs);
    der_tlv sigAlg;
    if (next.tag == 0xA0) {
      signedAttrs = next;
      sigAlg = der_step(&q, &qavail);
    } else {
      sigAlg = next;
    }
    if (sigAlg.tag != 0x30) return 0;
    const uint8_t *ap = sigAlg.content; size_t aavail = sigAlg.len;
    der_tlv sigOid = der_step(&ap, &aavail);
    if (sigOid.tag != 0x06) return 0;
    der_tlv sigTlv = der_step(&q, &qavail);
    if (sigTlv.tag != 0x04) return 0;
    /* locate signer cert by issuer+serial */
    cert_blob *cert = NULL;
    if (sid.tag == 0x30) {
      const uint8_t *idp = sid.content; size_t idavail = sid.len;
      const uint8_t *issuer_start = idp;
      der_tlv issuerTlv = der_step(&idp, &idavail);
      der_tlv serialTlv = der_step(&idp, &idavail);
      if (issuerTlv.tag != 0x30 || serialTlv.tag != 0x02) return 0;
      for (int32_t ci2 = 0; ci2 < certCount; ci2++) {
        const uint8_t *ser = NULL, *iss = NULL; size_t serlen = 0, isslen = 0;
        if (!cert_serial_issuer(certs[ci2].der, (size_t)certs[ci2].len, &ser, &serlen, &iss, &isslen)) continue;
        if (isslen == issuerTlv.total && memcmp(iss, issuerTlv.start, isslen) == 0 &&
            serlen == serialTlv.len && memcmp(ser, serialTlv.content, serlen) == 0) {
          cert = &certs[ci2]; break;
        }
      }
      (void)issuer_start;
    }
    if (cert == NULL && certCount == 1) cert = &certs[0];
    if (cert == NULL) return 0;
    int64_t certObj = jc_x509_from_der(cert->der, (size_t)cert->len);
    int ok = 0;
    if (signedAttrs.total != 0) {
      /* verify signature over DER SET OF signedAttrs */
      JcBuf attrDer = {0};
      jc_der_tlv(&attrDer, 0x31, signedAttrs.content, signedAttrs.len);
      int hash_alg = digest_alg;
      ok = verify_pkcs7_signature_bytes(certObj, &hash_alg, attrDer.data, attrDer.len,
                                        sigTlv.content, sigTlv.len, sigOid.content, sigOid.len);
      if (!ok) return 0;
      /* find messageDigest attribute and compare with digest(sf) */
      uint8_t sfhash[64];
      jc_hash_data(digest_alg, sf, (size_t)sf_len, sfhash);
      int found_md = 0;
      const uint8_t *ap2 = signedAttrs.content; size_t a2 = signedAttrs.len;
      while (a2 > 0) {
        der_tlv attr = der_step(&ap2, &a2);
        if (attr.total == 0 || attr.tag != 0x30) continue;
        const uint8_t *atp = attr.content; size_t atavail = attr.len;
        der_tlv aOid = der_step(&atp, &atavail);
        der_tlv aVals = der_step(&atp, &atavail);
        static const uint8_t MSG_DIGEST[] = {0x2A,0x86,0x48,0x86,0xF7,0x0D,0x01,0x09,0x04};
        if (aOid.tag == 0x06 && aOid.len == sizeof MSG_DIGEST && memcmp(aOid.content, MSG_DIGEST, sizeof MSG_DIGEST) == 0) {
          if (aVals.tag != 0x31) return 0;
          const uint8_t *vp = aVals.content; size_t va = aVals.len;
          der_tlv oct = der_step(&vp, &va);
          if (oct.tag != 0x04) return 0;
          if (oct.len != (size_t)jc_hash_size(digest_alg) || memcmp(oct.content, sfhash, oct.len) != 0) return 0;
          found_md = 1;
        }
      }
      if (!found_md) return 0;
    } else {
      int hash_alg = digest_alg;
      ok = verify_pkcs7_signature_bytes(certObj, &hash_alg, sf, (size_t)sf_len,
                                        sigTlv.content, sigTlv.len, sigOid.content, sigOid.len);
      if (!ok) return 0;
    }
    verified++;
  }
  if (verified == 0) return 0;
  *out = certs; *outCount = certCount;
  return 1;
}

int64_t jc_sign_new_cert(const uint8_t *der, int32_t len, const char *subject, const char *issuer);

/* Public helper: verify a class entry in a signed jar and return an Object[]
 * of signer certificates, or 0 when the jar is not signed. Throws
 * SecurityException on a digest mismatch. */
typedef struct jar_sig_ref {
  char *name;
  char *base;
} jar_sig_ref;

static int jar_sig_has(const jar_sig_ref *refs, int32_t n, const char *name) {
  for (int32_t i = 0; i < n; i++)
    if (strcasecmp(refs[i].name, name) == 0) return 1;
  return 0;
}

int64_t jc_sign_verify_jar(int64_t pathStr, const char *entry_name, int64_t bytes_obj) {
  jar_sig_ref sfRefs[64];
  jar_sig_ref blockRefs[64];
  int32_t sfCount = 0, blockCount = 0;
  int64_t cursor = 0;
  int32_t skip = 0;
  while (jc_zip_find_entry_prefix(pathStr, "META-INF/", skip++, &cursor)) {
    jc_string *js = (jc_string *)(intptr_t)cursor;
    char *n = (char *)GC_MALLOC((size_t)js->length * 3 + 1);
    size_t ni = 0;
    for (int32_t i = 0; i < js->length; i++) {
      uint32_t c = js->chars[i];
      if (c < 0x80) n[ni++] = (char)c;
      else if (c < 0x800) { n[ni++] = (char)(0xC0|(c>>6)); n[ni++] = (char)(0x80|(c&0x3F)); }
      else { n[ni++] = (char)(0xE0|(c>>12)); n[ni++] = (char)(0x80|((c>>6)&0x3F)); n[ni++] = (char)(0x80|(c&0x3F)); }
    }
    n[ni] = 0;
    size_t len = ni;
    int is_sf = len > 3 && strcasecmp(n + len - 3, ".SF") == 0;
    int is_block = (len > 4 && (strcasecmp(n + len - 4, ".RSA") == 0 ||
                                strcasecmp(n + len - 4, ".DSA") == 0 ||
                                strcasecmp(n + len - 4, ".SIG") == 0)) ||
                   (len > 3 && strcasecmp(n + len - 3, ".EC") == 0);
    if (is_sf) {
      if (!jar_sig_has(sfRefs, sfCount, n) && sfCount < 64) {
        sfRefs[sfCount].name = n;
        sfRefs[sfCount].base = (char *)GC_MALLOC(len + 1);
        memcpy(sfRefs[sfCount].base, n, len - 3);
        sfRefs[sfCount].base[len - 3] = 0;
        sfCount++;
      }
    } else if (is_block) {
      if (!jar_sig_has(blockRefs, blockCount, n) && blockCount < 64) {
        blockRefs[blockCount].name = n;
        blockRefs[blockCount].base = (char *)GC_MALLOC(len + 1);
        size_t ext = len > 4 && strcasecmp(n + len - 3, ".EC") != 0 ? 4 : 3;
        memcpy(blockRefs[blockCount].base, n, len - ext);
        blockRefs[blockCount].base[len - ext] = 0;
        blockCount++;
      }
    }
  }
  if (sfCount == 0) return 0;

  int64_t manifestName = jc_string_from_utf8("META-INF/MANIFEST.MF", 20);
  int64_t manifestObj = jc_zip_read_entry_bytes(pathStr, manifestName);
  if (manifestObj == 0) {
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signed jar: missing manifest");
    return 0;
  }
  jc_array *ma = (jc_array *)(intptr_t)manifestObj;
  manifest_digest *digests = parse_manifest_digests((const uint8_t *)ma->data, ma->length);

  cert_blob *allCerts = NULL;
  int32_t allCount = 0;
  for (int32_t si = 0; si < sfCount; si++) {
    int64_t sfObj = jc_zip_read_entry_bytes(pathStr, jc_string_from_utf8(sfRefs[si].name,
                                                  (int32_t)strlen(sfRefs[si].name)));
    if (sfObj == 0) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"),
                     "invalid signed jar: missing signature file");
      return 0;
    }
    jc_array *sfa = (jc_array *)(intptr_t)sfObj;
    verify_sf_digests(entry_name, (const uint8_t *)ma->data, ma->length,
                      (const uint8_t *)sfa->data, sfa->length);
    char *block_name = NULL;
    for (int32_t bi = 0; bi < blockCount; bi++)
      if (strcasecmp(blockRefs[bi].base, sfRefs[si].base) == 0) { block_name = blockRefs[bi].name; break; }
    if (block_name == NULL) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"),
                     "invalid signed jar: missing signature block");
      return 0;
    }
    int64_t blockObj = jc_zip_read_entry_bytes(pathStr,
        jc_string_from_utf8(block_name, (int32_t)strlen(block_name)));
    if (blockObj == 0) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"),
                     "invalid signed jar: missing signature block");
      return 0;
    }
    jc_array *ba = (jc_array *)(intptr_t)blockObj;
    cert_blob *certs = NULL;
    int32_t certCount = 0;
    if (!verify_pkcs7_block((const uint8_t *)ba->data, (size_t)ba->length,
                            (const uint8_t *)sfa->data, sfa->length, &certs, &certCount)) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"),
                     "invalid signed jar: signature verification failed");
      return 0;
    }
    if (certCount == 0) {
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"),
                     "invalid signed jar: no signer certificate");
      return 0;
    }
    for (int32_t ci = 0; ci < certCount; ci++) {
      int dup = 0;
      for (int32_t ai = 0; ai < allCount; ai++) {
        if (allCerts[ai].len == certs[ci].len &&
            memcmp(allCerts[ai].der, certs[ci].der, (size_t)certs[ci].len) == 0) { dup = 1; break; }
      }
      if (dup) continue;
      cert_blob *grown = (cert_blob *)GC_MALLOC(sizeof(cert_blob) * (size_t)(allCount + 1));
      if (allCount > 0) memcpy(grown, allCerts, sizeof(cert_blob) * (size_t)allCount);
      allCerts = grown;
      allCerts[allCount] = certs[ci];
      allCount++;
    }
  }

  int found = 0;
  jc_array *entryBytes = (jc_array *)(intptr_t)bytes_obj;
  for (manifest_digest *d = digests; d != NULL; d = d->next) {
    if (strcmp(d->name, entry_name) != 0) continue;
    found = 1;
    if (!digest_matches(d->alg, d->value, (const uint8_t *)entryBytes->data,
                        entryBytes->length)) {
      char msg[512];
      snprintf(msg, sizeof msg, "invalid %s signature file digest for %s", d->alg, entry_name);
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"), msg);
      return 0;
    }
  }
  if (!found) {
    char msg[512];
    snprintf(msg, sizeof msg, "no manifest section for signed entry %s", entry_name);
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"), msg);
    return 0;
  }
  if (allCount == 0) {
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"),
                   "invalid signed jar: no signer certificate");
    return 0;
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Object;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/security/cert/Certificate;");
  if (arrk == NULL) return 0;
  jc_array *arr = (jc_array *)jc_newarray(arrk, allCount, 8);
  for (int32_t i = 0; i < allCount; i++) {
    int64_t certObj = jc_sign_new_cert(allCerts[i].der, allCerts[i].len,
                                       allCerts[i].subject, allCerts[i].issuer);
    ((int64_t *)arr->data)[i] = certObj;
  }
  return (int64_t)(intptr_t)arr;
}

/* ------------------------------------------------- signers / code source */

typedef struct sign_class_info {
  jc_class *cls;
  int64_t signers;
  int64_t certs;
  char *location;
  int64_t code_source;
  int64_t protection_domain;
  struct sign_class_info *next;
} sign_class_info;


static sign_class_info *sign_info_for(jc_class *cls, int32_t create) {
  if (cls == NULL) return NULL;
  jc_class_meta *meta = jc_class_meta_for(cls, create);
  if (meta == NULL) return NULL;
  sign_class_info *si = (sign_class_info *)meta->sign;
  if (si == NULL && create) {
    si = (sign_class_info *)GC_MALLOC(sizeof(sign_class_info));
    memset(si, 0, sizeof *si);
    si->cls = cls;
    meta->sign = si;
  }
  return si;
}

/* Certificates and X500Principal share the JCA runtime state in jc_x509.c
 * so certificate objects created here work with all JCA builtins. */
int64_t jc_sign_new_cert(const uint8_t *der, int32_t len, const char *subject, const char *issuer) {
  (void)subject;
  (void)issuer;
  if (der == NULL || len <= 0) return 0;
  return jc_x509_from_der(der, (size_t)len);
}
int64_t jc_sign_new_x500(const char *name) {
  return jc_x500_from_string(name != NULL ? name : "");
}
int64_t jc_sign_cert_getType(int64_t obj) { return jc_x509_getType(obj); }
int64_t jc_sign_cert_getEncoded(int64_t obj) { return jc_x509_getEncoded(obj); }
int64_t jc_sign_cert_getSubject(int64_t obj) { return jc_x509_getSubjectX500(obj); }
int64_t jc_sign_cert_getIssuer(int64_t obj) { return jc_x509_getIssuerX500(obj); }
int64_t jc_sign_cert_getSubjectDN(int64_t obj) { return jc_x509_getSubjectDN(obj); }
int64_t jc_sign_cert_getIssuerDN(int64_t obj) { return jc_x509_getIssuerDN(obj); }
int64_t jc_sign_cert_toString(int64_t obj) { return jc_x509_toString(obj); }
int32_t jc_sign_cert_equals(int64_t a, int64_t b) { return jc_x509_equals(a, b); }
int32_t jc_sign_cert_hashCode(int64_t obj) { return jc_x509_hashCode(obj); }

void jc_sign_set_class_signers(jc_class *cls, int64_t signers) {
  sign_class_info *si = sign_info_for(cls, 1);
  if (si != NULL) {
    si->signers = signers;
    si->certs = signers;
  }
}
int64_t jc_sign_get_class_signers(jc_class *cls) {
  sign_class_info *si = sign_info_for(cls, 0);
  return si != NULL ? si->signers : 0;
}

void jc_sign_attach_class(jc_class *cls, const char *location, int64_t signers) {
  sign_class_info *si = sign_info_for(cls, 1);
  if (si == NULL) return;
  if (location != NULL) {
    size_t n = strlen(location);
    si->location = (char *)GC_MALLOC(n + 1);
    memcpy(si->location, location, n + 1);
  }
  if (signers != 0) {
    si->signers = signers;
    si->certs = signers;
  }
}

static int64_t sign_new_url(const char *spec) {
  if (spec == NULL) return 0;
  jc_class *k = jc_class_for_name("java/net/URL");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  jc_url_init((int64_t)(intptr_t)o, jc_string_from_utf8(spec, (int32_t)strlen(spec)));
  return (int64_t)(intptr_t)o;
}

int64_t jc_sign_class_code_source(jc_class *cls) {
  sign_class_info *si = sign_info_for(cls, 1);
  if (si == NULL) return 0;
  if (si->code_source != 0) return si->code_source;
  int64_t url = si->location != NULL ? sign_new_url(si->location) : 0;
  si->code_source = jc_sec_codesource_new(url, si->certs, 0);
  return si->code_source;
}

int64_t jc_class_signers(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return jc_sign_get_class_signers((jc_class *)(intptr_t)cls);
}
void jc_classloader_setSigners(int64_t loader, int64_t cls, int64_t signers) {
  (void)loader;
  if (cls == 0) jc_throw_null();
  jc_sign_set_class_signers((jc_class *)(intptr_t)cls, signers);
}
int64_t jc_sign_principal_getName(int64_t obj) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k != NULL && k->name != NULL &&
      strcmp(k->name, "javax/security/auth/x500/X500Principal") == 0)
    return jc_x500_getName(obj);
  if (k != NULL && k->name != NULL &&
      strcmp(k->name, "javax/security/auth/kerberos/KerberosPrincipal") == 0)
    return jc_krb_principal_getName(obj);
  if (k != NULL && k->name != NULL &&
      strcmp(k->name, "com/sun/net/httpserver/HttpPrincipal") == 0)
    return jc_hs_principal_getName(obj);
  return jc_obj_toString(obj);
}
