/* Signed JAR verification, Class signers, CodeSource, ProtectionDomain and
 * certificate metadata for class loading semantics. */
#include "jc.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    if (t.tag != 0xA0) continue; /* skip optional certs [0] */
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
      break; /* one certificate per block file is enough for signer identity */
    }
    break;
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

static int digest_matches(const char *alg, const char *b64, const uint8_t *data, int32_t len) {
  int32_t blen = 0;
  uint8_t *want = sign_b64_decode(b64, strlen(b64), &blen);
  if (want == NULL || blen <= 0) return 0;
  if (strstr(alg, "SHA-256") || strstr(alg, "SHA256")) {
    uint8_t out[32];
    sha256_ctx c; sha256_init(&c); sha256_update(&c, data, (size_t)len); sha256_final(&c, out);
    return blen == 32 && memcmp(want, out, 32) == 0;
  }
  if (strstr(alg, "SHA-1") || strstr(alg, "SHA1")) {
    uint8_t out[20];
    sha1_ctx c; sha1_init(&c); sha1_update(&c, data, (size_t)len); sha1_final(&c, out);
    return blen == 20 && memcmp(want, out, 20) == 0;
  }
  if (strstr(alg, "SHA-384") || strstr(alg, "SHA384")) {
    uint8_t out[48];
    sha512_ctx c; sha512_init(&c, 1); sha512_update(&c, data, (size_t)len); sha512_final(&c, out, 48);
    return blen == 48 && memcmp(want, out, 48) == 0;
  }
  if (strstr(alg, "SHA-512") || strstr(alg, "SHA512")) {
    uint8_t out[64];
    sha512_ctx c; sha512_init(&c, 0); sha512_update(&c, data, (size_t)len); sha512_final(&c, out, 64);
    return blen == 64 && memcmp(want, out, 64) == 0;
  }
  return 0;
}

int64_t jc_sign_new_cert(const uint8_t *der, int32_t len, const char *subject, const char *issuer);

/* Public helper: verify a class entry in a signed jar and return an Object[]
 * of signer certificates, or 0 when the jar is not signed. Throws
 * SecurityException on a digest mismatch. */
int64_t jc_sign_verify_jar(int64_t pathStr, const char *entry_name, int64_t bytes_obj) {
  int64_t sfName = 0;
  if (!jc_zip_find_entry_prefix(pathStr, "META-INF/", 0, &sfName)) return 0;
  char *sfBase = NULL;
  int64_t cursor = 0;
  int32_t skip = 0;
  int32_t signedJar = 0;
  char *block_name = NULL;
  while (jc_zip_find_entry_prefix(pathStr, "META-INF/", skip++, &cursor)) {
    char *n = (char *)GC_MALLOC(512);
    jc_string *js = (jc_string *)(intptr_t)cursor;
    size_t ni = 0;
    for (int32_t i = 0; i < js->length && ni + 1 < 512; i++) {
      uint32_t c = js->chars[i];
      if (c < 0x80) n[ni++] = (char)c;
      else if (c < 0x800) { n[ni++] = (char)(0xC0|(c>>6)); n[ni++] = (char)(0x80|(c&0x3F)); }
      else { n[ni++] = (char)(0xE0|(c>>12)); n[ni++] = (char)(0x80|((c>>6)&0x3F)); n[ni++] = (char)(0x80|(c&0x3F)); }
    }
    n[ni] = 0;
    size_t len = ni;
    if (len > 3 && (sign_streq_nocase(n + len - 3, ".SF", 3))) {
      unsigned char c = (unsigned char)n[len - 3];
      (void)c;
      sfBase = (char *)GC_MALLOC(len - 2);
      memcpy(sfBase, n, len - 3);
      sfBase[len - 3] = 0;
      signedJar = 1;
    } else if (len > 4 && (sign_streq_nocase(n + len - 4, ".RSA", 4) ||
                           sign_streq_nocase(n + len - 4, ".DSA", 4) ||
                           sign_streq_nocase(n + len - 3, ".EC", 3))) {
      if (block_name == NULL || (sfBase != NULL && strncmp(n, sfBase, strlen(sfBase)) == 0)) {
        block_name = n;
      }
    }
  }
  if (!signedJar) return 0;

  int64_t manifestName = jc_string_from_utf8("META-INF/MANIFEST.MF", 20);
  int64_t manifestObj = jc_zip_read_entry_bytes(pathStr, manifestName);
  if (manifestObj == 0) {
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signed jar: missing manifest");
    return 0;
  }
  jc_array *ma = (jc_array *)(intptr_t)manifestObj;
  manifest_digest *digests = parse_manifest_digests((const uint8_t *)ma->data, ma->length);
  manifest_digest *found = NULL;
  for (manifest_digest *d = digests; d != NULL; d = d->next) {
    if (strcmp(d->name, entry_name) == 0) {
      if (digest_matches(d->alg, d->value, (const uint8_t *)((jc_array *)(intptr_t)bytes_obj)->data,
                         ((jc_array *)(intptr_t)bytes_obj)->length)) {
        found = d;
        break;
      }
      char msg[512];
      snprintf(msg, sizeof msg, "invalid %s signature file digest for %s", d->alg, entry_name);
      jc_throw_class(jc_class_for_name("java/lang/SecurityException"), msg);
      return 0;
    }
  }
  if (found == NULL) {
    char msg[512];
    snprintf(msg, sizeof msg, "no manifest section for signed entry %s", entry_name);
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"), msg);
    return 0;
  }

  cert_blob *certs = NULL;
  int32_t certCount = 0;
  if (block_name != NULL) {
    int64_t blockObj = jc_zip_read_entry_bytes(pathStr, jc_string_from_utf8(block_name, (int32_t)strlen(block_name)));
    if (blockObj != 0) {
      jc_array *ba = (jc_array *)(intptr_t)blockObj;
      collect_certs_from_signeddata((const uint8_t *)ba->data, (size_t)ba->length, &certs, &certCount);
    }
  }
  if (certCount == 0) {
    jc_throw_class(jc_class_for_name("java/lang/SecurityException"), "invalid signed jar: no signer certificate");
    return 0;
  }
  jc_class *arrk = jc_class_for_name("[Ljava/lang/Object;");
  if (arrk == NULL) arrk = jc_class_for_name("[Ljava/security/cert/Certificate;");
  if (arrk == NULL) return 0;
  jc_array *arr = (jc_array *)jc_newarray(arrk, certCount, 8);
  for (int32_t i = 0; i < certCount; i++) {
    int64_t certObj = jc_sign_new_cert(certs[i].der, certs[i].len, certs[i].subject, certs[i].issuer);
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

typedef struct cert_state {
  uint8_t *der;
  int32_t len;
  char *subject;
  char *issuer;
} cert_state;

typedef struct x500_state { char *name; } x500_state;
typedef struct code_source_state { int64_t location; int64_t certs; } code_source_state;
typedef struct pd_state { int64_t code_source; } pd_state;

static sign_class_info *g_sign_classes;

static sign_class_info *sign_info_for(jc_class *cls, int32_t create) {
  if (cls == NULL) return NULL;
  for (sign_class_info *si = g_sign_classes; si != NULL; si = si->next) {
    if (si->cls == cls) return si;
  }
  if (!create) return NULL;
  sign_class_info *si = (sign_class_info *)GC_MALLOC(sizeof(sign_class_info));
  memset(si, 0, sizeof *si);
  si->cls = cls;
  si->next = g_sign_classes;
  g_sign_classes = si;
  return si;
}

int64_t jc_sign_new_cert(const uint8_t *der, int32_t len, const char *subject, const char *issuer) {
  jc_class *k = jc_class_for_name("java/security/cert/X509Certificate");
  if (k == NULL) k = jc_class_for_name("java/security/cert/Certificate");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  cert_state *st = (cert_state *)GC_MALLOC(sizeof(cert_state));
  st->der = (uint8_t *)GC_MALLOC((size_t)len);
  memcpy(st->der, der, (size_t)len);
  st->len = len;
  size_t sl = strlen(subject != NULL ? subject : "");
  size_t il = strlen(issuer != NULL ? issuer : "");
  st->subject = (char *)GC_MALLOC(sl + 1); memcpy(st->subject, subject != NULL ? subject : "", sl + 1);
  st->issuer = (char *)GC_MALLOC(il + 1); memcpy(st->issuer, issuer != NULL ? issuer : "", il + 1);
  *(cert_state **)((char *)o + 8) = st;
  return (int64_t)(intptr_t)o;
}

static cert_state *cert_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(cert_state **)((char *)(intptr_t)obj + 8);
}

int64_t jc_sign_cert_getType(int64_t obj) {
  (void)obj;
  return jc_string_from_utf8("X.509", 5);
}
int64_t jc_sign_cert_getEncoded(int64_t obj) {
  cert_state *c = cert_of(obj);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), c->len, 1);
  memcpy(a->data, c->der, (size_t)c->len);
  return (int64_t)(intptr_t)a;
}
int64_t jc_sign_new_x500(const char *name) {
  jc_class *k = jc_class_for_name("javax/security/auth/x500/X500Principal");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  x500_state *st = (x500_state *)GC_MALLOC(sizeof(x500_state));
  size_t n = strlen(name != NULL ? name : "");
  st->name = (char *)GC_MALLOC(n + 1);
  memcpy(st->name, name != NULL ? name : "", n + 1);
  *(x500_state **)((char *)o + 8) = st;
  return (int64_t)(intptr_t)o;
}
static x500_state *x500_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(x500_state **)((char *)(intptr_t)obj + 8);
}
int64_t jc_x500_getName(int64_t obj) {
  const char *n = x500_of(obj)->name;
  return jc_string_from_utf8(n, (int32_t)strlen(n));
}
int64_t jc_x500_toString(int64_t obj) { return jc_x500_getName(obj); }
int32_t jc_x500_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  return strcmp(x500_of(a)->name, x500_of(b)->name) == 0;
}
int32_t jc_x500_hashCode(int64_t obj) {
  const char *n = x500_of(obj)->name;
  int32_t h = 0;
  for (; *n; n++) h = h * 31 + (unsigned char)*n;
  return h;
}
static int64_t sign_x500_spaced(const char *name) {
  size_t n = strlen(name != NULL ? name : "");
  char *buf = (char *)GC_MALLOC(n * 2 + 1);
  size_t j = 0;
  for (size_t i = 0; i < n; i++) {
    buf[j++] = name[i];
    if (name[i] == ',' && i + 1 < n) buf[j++] = ' ';
  }
  buf[j] = 0;
  int64_t o = jc_sign_new_x500(buf);
  return o;
}
int64_t jc_sign_cert_getSubject(int64_t obj) {
  return jc_sign_new_x500(cert_of(obj)->subject);
}
int64_t jc_sign_cert_getIssuer(int64_t obj) {
  return jc_sign_new_x500(cert_of(obj)->issuer);
}
int64_t jc_sign_cert_getSubjectDN(int64_t obj) {
  return sign_x500_spaced(cert_of(obj)->subject);
}
int64_t jc_sign_cert_getIssuerDN(int64_t obj) {
  return sign_x500_spaced(cert_of(obj)->issuer);
}
int64_t jc_sign_cert_toString(int64_t obj) {
  cert_state *c = cert_of(obj);
  char buf[600];
  snprintf(buf, sizeof buf, "X.509 certificate subject=%s", c->subject);
  return jc_string_from_utf8(buf, (int32_t)strlen(buf));
}
int32_t jc_sign_cert_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  cert_state *ca = cert_of(a);
  cert_state *cb = cert_of(b);
  return ca->len == cb->len && memcmp(ca->der, cb->der, (size_t)ca->len) == 0;
}
int32_t jc_sign_cert_hashCode(int64_t obj) {
  cert_state *c = cert_of(obj);
  int32_t h = 0;
  for (int32_t i = 0; i < c->len; i++) h = h * 31 + c->der[i];
  return h;
}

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
  jc_class *k = jc_class_for_name("java/security/CodeSource");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  code_source_state *st = (code_source_state *)GC_MALLOC(sizeof(code_source_state));
  st->location = si->location != NULL ? sign_new_url(si->location) : 0;
  st->certs = si->certs;
  *(code_source_state **)((char *)o + 8) = st;
  si->code_source = (int64_t)(intptr_t)o;
  return si->code_source;
}

int64_t jc_sign_class_protection_domain(jc_class *cls) {
  sign_class_info *si = sign_info_for(cls, 1);
  if (si == NULL) return 0;
  if (si->protection_domain != 0) return si->protection_domain;
  jc_class *k = jc_class_for_name("java/security/ProtectionDomain");
  if (k == NULL) return 0;
  jc_object *o = (jc_object *)jc_alloc(k);
  pd_state *st = (pd_state *)GC_MALLOC(sizeof(pd_state));
  st->code_source = jc_sign_class_code_source(cls);
  *(pd_state **)((char *)o + 8) = st;
  si->protection_domain = (int64_t)(intptr_t)o;
  return si->protection_domain;
}

static code_source_state *cs_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(code_source_state **)((char *)(intptr_t)obj + 8);
}
int64_t jc_codesource_getLocation(int64_t obj) { return cs_of(obj)->location; }
int64_t jc_codesource_getCertificates(int64_t obj) {
  int64_t certs = cs_of(obj)->certs;
  if (certs == 0) return 0;
  jc_array *src = (jc_array *)(intptr_t)certs;
  jc_class *arrk = jc_class_for_name("[Ljava/security/cert/Certificate;");
  if (arrk == NULL) return certs;
  jc_array *a = (jc_array *)jc_newarray(arrk, src->length, 8);
  memcpy(a->data, src->data, (size_t)src->length * 8);
  return (int64_t)(intptr_t)a;
}
int32_t jc_codesource_equals(int64_t a, int64_t b) {
  if (a == b) return 1;
  if (a == 0 || b == 0) return 0;
  int64_t ua = cs_of(a)->location, ub = cs_of(b)->location;
  if (ua == 0 || ub == 0) return ua == ub;
  return jc_str_equals(jc_url_toString(ua), jc_url_toString(ub));
}
int64_t jc_codesource_toString(int64_t obj) {
  int64_t loc = cs_of(obj)->location;
  if (loc == 0) return jc_string_from_utf8("", 0);
  jc_string *s = (jc_string *)(intptr_t)jc_url_toString(loc);
  char *buf = (char *)GC_MALLOC((size_t)s->length + 16);
  size_t n = 0;
  buf[n++] = '(';
  buf[n++] = ' ';
  for (int32_t i = 0; i < s->length && n < (size_t)s->length + 8; i++) buf[n++] = (char)s->chars[i];
  buf[n++] = ' ';
  buf[n++] = ')';
  buf[n] = 0;
  return jc_string_from_utf8(buf, (int32_t)n);
}
static pd_state *pd_of(int64_t obj) {
  if (obj == 0) jc_throw_null();
  return *(pd_state **)((char *)(intptr_t)obj + 8);
}
int64_t jc_pd_getCodeSource(int64_t obj) { return pd_of(obj)->code_source; }
int32_t jc_pd_implies(int64_t obj, int64_t perm) { (void)obj; (void)perm; return 1; }
int64_t jc_pd_toString(int64_t obj) {
  int64_t cs = pd_of(obj)->code_source;
  if (cs == 0) return jc_string_from_utf8("ProtectionDomain (null)", 23);
  return jc_codesource_toString(cs);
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
int64_t jc_class_getProtectionDomain(int64_t cls) {
  if (cls == 0) jc_throw_null();
  return jc_sign_class_protection_domain((jc_class *)(intptr_t)cls);
}
int64_t jc_sign_principal_getName(int64_t obj) {
  if (obj == 0) jc_throw_null();
  jc_class *k = jc_class_of(obj);
  if (k != NULL && k->name != NULL &&
      strcmp(k->name, "javax/security/auth/x500/X500Principal") == 0)
    return jc_x500_getName(obj);
  return jc_obj_toString(obj);
}
