/* java.util.zip checksums (CRC32, Adler32). */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* CRC32 table built lazily for the IEEE polynomial. */
static uint32_t g_crc_table[256];
static int32_t g_crc_ready;

static void crc_init(void) {
  if (g_crc_ready) return;
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t c = i;
    for (int32_t k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    g_crc_table[i] = c;
  }
  g_crc_ready = 1;
}

typedef struct jc_crc {
  uint32_t crc;
} jc_crc;

typedef struct jc_adler {
  uint32_t a;
  uint32_t b;
} jc_adler;

static uint32_t *crc_slot(int64_t o) {
  if (o == 0) jc_throw_null();
  return (uint32_t *)((char *)(intptr_t)o + 8);
}

void jc_crc32_init(int64_t o) {
  if (o == 0) jc_throw_null();
  *crc_slot(o) = 0;
}

void jc_crc32_reset(int64_t o) { *crc_slot(o) = 0; }

static void crc_update_bytes(uint32_t *crc, const uint8_t *p, int32_t n) {
  crc_init();
  uint32_t c = *crc ^ 0xFFFFFFFFu;
  for (int32_t i = 0; i < n; i++) c = g_crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  *crc = c ^ 0xFFFFFFFFu;
}

void jc_crc32_update1(int64_t o, int32_t b) {
  uint8_t v = (uint8_t)(b & 0xFF);
  crc_update_bytes(crc_slot(o), &v, 1);
}

void jc_crc32_update_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  crc_update_bytes(crc_slot(o), (const uint8_t *)a->data + off, len);
}

int64_t jc_crc32_value(int64_t o) { return (int64_t)*crc_slot(o); }

static jc_adler *adler_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return (jc_adler *)((char *)(intptr_t)o + 8);
}

void jc_adler32_init(int64_t o) {
  jc_adler *a = adler_of(o);
  a->a = 1;
  a->b = 0;
}

void jc_adler32_reset(int64_t o) { jc_adler32_init(o); }

static void adler_update(jc_adler *s, const uint8_t *p, int32_t n) {
  uint32_t a = s->a, b = s->b;
  for (int32_t i = 0; i < n; i++) {
    a = (a + p[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  s->a = a;
  s->b = b;
}

void jc_adler32_update1(int64_t o, int32_t b) {
  uint8_t v = (uint8_t)(b & 0xFF);
  adler_update(adler_of(o), &v, 1);
}

void jc_adler32_update_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  adler_update(adler_of(o), (const uint8_t *)a->data + off, len);
}

int64_t jc_adler32_value(int64_t o) {
  jc_adler *a = adler_of(o);
  return (int64_t)((a->b << 16) | a->a);
}

/* --------------------------------------------------------- zlib deflate/inflate */

typedef struct jc_deflate {
  int64_t input;   /* byte[] */
  int32_t inlen;
  uint8_t *out;    /* produced zlib stream */
  int32_t outlen;
  int32_t outcap;
  int32_t produced; /* bytes handed to the caller */
  int32_t finished;
  int32_t level;
} jc_deflate;

static jc_deflate *deflate_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_deflate *d = *(jc_deflate **)((char *)(intptr_t)o + 8);
  if (d == NULL) jc_throw_null();
  return d;
}

static void deflate_new_slot(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_deflate *d = (jc_deflate *)GC_MALLOC(sizeof(jc_deflate));
  memset(d, 0, sizeof *d);
  *(jc_deflate **)((char *)(intptr_t)o + 8) = d;
}

void jc_deflater_init(int64_t o) { deflate_new_slot(o); }

void jc_deflater_init_level(int64_t o, int32_t level) {
  deflate_new_slot(o);
  deflate_of(o)->level = level;
}

void jc_deflater_set_input(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_deflate *d = deflate_of(o);
  d->input = arr;
  d->inlen = len;
  d->outlen = 0;
  d->produced = 0;
  d->finished = 0;
}

static void deflate_emit(jc_deflate *d, const uint8_t *p, int32_t n) {
  if (d->outlen + n > d->outcap) {
    int32_t cap = d->outcap ? d->outcap : 256;
    while (d->outlen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (d->outlen > 0) memcpy(grown, d->out, (size_t)d->outlen);
    d->out = grown;
    d->outcap = cap;
  }
  memcpy(d->out + d->outlen, p, (size_t)n);
  d->outlen += n;
}

/* Stored-block zlib stream: valid DEFLATE, no compression. */
static void deflate_build(jc_deflate *d) {
  if (d->outlen > 0 || d->input == 0) return;
  jc_array *a = (jc_array *)(intptr_t)d->input;
  const uint8_t *src = (const uint8_t *)a->data;
  int32_t total = d->inlen;
  uint8_t hdr[2] = {0x78, 0x01};
  deflate_emit(d, hdr, 2);
  int32_t pos = 0;
  do {
    int32_t chunk = total - pos;
    if (chunk > 65535) chunk = 65535;
    int32_t last = pos + chunk >= total;
    uint8_t bh[5];
    bh[0] = (uint8_t)(last ? 1 : 0);
    bh[1] = (uint8_t)(chunk & 0xFF);
    bh[2] = (uint8_t)((chunk >> 8) & 0xFF);
    bh[3] = (uint8_t)(~chunk & 0xFF);
    bh[4] = (uint8_t)((~chunk >> 8) & 0xFF);
    deflate_emit(d, bh, 5);
    if (chunk > 0) deflate_emit(d, src + pos, chunk);
    pos += chunk;
  } while (pos < total);
  /* Adler-32 of the input. */
  uint32_t s1 = 1, s2 = 0;
  for (int32_t i = 0; i < total; i++) {
    s1 = (s1 + src[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }
  uint32_t adler = (s2 << 16) | s1;
  uint8_t tail[4] = {(uint8_t)(adler >> 24), (uint8_t)(adler >> 16), (uint8_t)(adler >> 8), (uint8_t)adler};
  deflate_emit(d, tail, 4);
  d->finished = 1;
}

int32_t jc_deflater_deflate(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_deflate *d = deflate_of(o);
  deflate_build(d);
  int32_t n = d->outlen - d->produced;
  if (n > len) n = len;
  if (n > 0) memcpy(a->data + off, d->out + d->produced, (size_t)n);
  d->produced += n;
  return n;
}

int32_t jc_deflater_finished(int64_t o) {
  jc_deflate *d = deflate_of(o);
  deflate_build(d);
  return d->produced >= d->outlen;
}

int64_t jc_deflater_total_out(int64_t o) { return deflate_of(o)->produced; }
int32_t jc_deflater_needs_input(int64_t o) { return deflate_of(o)->produced == 0; }

void jc_deflater_finish(int64_t o) { deflate_build(deflate_of(o)); }

void jc_deflater_reset(int64_t o) {
  jc_deflate *d = deflate_of(o);
  d->inlen = 0;
  d->outlen = 0;
  d->produced = 0;
  d->finished = 0;
}

void jc_deflater_end(int64_t o) { jc_deflater_reset(o); }

/* ---- inflate ---- */

typedef struct jc_inflate {
  const uint8_t *in;
  int32_t inlen;
  int32_t inpos;
  uint32_t bitbuf;
  int32_t bitcnt;
  uint8_t *out;
  int32_t outlen;
  int32_t outcap;
  int32_t outpos;
  int32_t done;
  int32_t err;
  int32_t total_in;
  int32_t raw; /* 1 for a bare deflate stream (gzip payload) */
} jc_inflate;

static jc_inflate *inflate_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_inflate *f = *(jc_inflate **)((char *)(intptr_t)o + 8);
  if (f == NULL) jc_throw_null();
  return f;
}

static void inflate_new_slot(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  *(jc_inflate **)((char *)(intptr_t)o + 8) = f;
}

void jc_inflater_init(int64_t o) { inflate_new_slot(o); }

static void inflate_set_input_ptr(jc_inflate *f, const uint8_t *p, int32_t n) {
  f->in = p;
  f->inlen = n;
  f->inpos = 0;
  f->bitbuf = 0;
  f->bitcnt = 0;
  f->outlen = 0;
  f->outpos = 0;
  f->done = 0;
  f->err = 0;
}

void jc_inflater_set_input(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  inflate_set_input_ptr(inflate_of(o), (const uint8_t *)a->data + off, len);
}

int32_t jc_inflater_needs_input(int64_t o) {
  jc_inflate *f = inflate_of(o);
  return !f->done && f->inlen == 0;
}

static void inflate_zlib(jc_inflate *f);

static void inflate_ensure(jc_inflate *f) {
  if (!f->done && !f->err && f->inlen > f->inpos + 2 && f->outlen == 0) inflate_zlib(f);
}

int32_t jc_inflater_finished(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  if (f->err) return 1;
  return f->done && f->outpos >= f->outlen;
}

int64_t jc_inflater_total_out(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  return f->outpos;
}
int32_t jc_inflater_remaining(int64_t o) {
  jc_inflate *f = inflate_of(o);
  return f->inlen - f->inpos;
}

void jc_inflater_reset(int64_t o) {
  jc_inflate *f = inflate_of(o);
  f->inlen = 0;
  f->outlen = 0;
  f->outpos = 0;
  f->done = 0;
  f->err = 0;
}

void jc_inflater_end(int64_t o) { jc_inflater_reset(o); }

static void infl_out(jc_inflate *f, uint8_t b) {
  if (f->outlen == f->outcap) {
    int32_t cap = f->outcap ? f->outcap * 2 : 1024;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (f->outlen > 0) memcpy(grown, f->out, (size_t)f->outlen);
    f->out = grown;
    f->outcap = cap;
  }
  f->out[f->outlen++] = b;
}

static int32_t infl_bits(jc_inflate *f, int32_t need) {
  uint32_t v = f->bitbuf;
  while (f->bitcnt < need) {
    if (f->inpos >= f->inlen) {
      f->err = 1;
      return 0;
    }
    v |= (uint32_t)f->in[f->inpos++] << f->bitcnt;
    f->bitcnt += 8;
  }
  f->bitbuf = v >> need;
  f->bitcnt -= need;
  return (int32_t)(v & ((1u << need) - 1));
}

typedef struct {
  int32_t count[16];
  int32_t sym[288];
} huff;

static void huff_build(huff *h, const uint8_t *lens, int32_t n) {
  for (int32_t i = 0; i < 16; i++) h->count[i] = 0;
  for (int32_t i = 0; i < n; i++) h->count[lens[i]]++;
  int32_t offs[16];
  offs[0] = 0;
  offs[1] = 0;
  for (int32_t i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->count[i];
  for (int32_t i = 0; i < n; i++) {
    if (lens[i] != 0) h->sym[offs[lens[i]]++] = i;
  }
}

static int32_t huff_decode(jc_inflate *f, const huff *h) {
  int32_t code = 0, first = 0, index = 0;
  for (int32_t len = 1; len < 16; len++) {
    int32_t bit = infl_bits(f, 1);
    if (f->err) return -1;
    code |= bit;
    int32_t count = h->count[len];
    if (code - first < count) return h->sym[index + (code - first)];
    index += count;
    first += count;
    first <<= 1;
    code <<= 1;
  }
  f->err = 1;
  return -1;
}

static const int32_t len_base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                     35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const int32_t len_extra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                      3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const int32_t dist_base[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
                                      193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                      4097, 6145, 8193, 12289, 16385, 24577};
static const int32_t dist_extra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
                                       6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static void inflate_codes(jc_inflate *f, const huff *lit, const huff *dist) {
  for (;;) {
    int32_t sym = huff_decode(f, lit);
    if (sym < 0) return;
    if (sym < 256) {
      infl_out(f, (uint8_t)sym);
      continue;
    }
    if (sym == 256) return;
    int32_t li = sym - 257;
    if (li >= 29) {
      f->err = 1;
      return;
    }
    int32_t length = len_base[li] + infl_bits(f, len_extra[li]);
    int32_t ds = huff_decode(f, dist);
    if (ds < 0 || ds >= 30) {
      f->err = 1;
      return;
    }
    int32_t distance = dist_base[ds] + infl_bits(f, dist_extra[ds]);
    if (f->err) return;
    if (distance > f->outlen) {
      f->err = 1;
      return;
    }
    for (int32_t i = 0; i < length; i++) infl_out(f, f->out[f->outlen - distance]);
  }
}

static void inflate_block(jc_inflate *f, int32_t fixed) {
  huff lit, dist;
  if (fixed) {
    uint8_t lens[288];
    for (int32_t i = 0; i < 144; i++) lens[i] = 8;
    for (int32_t i = 144; i < 256; i++) lens[i] = 9;
    for (int32_t i = 256; i < 280; i++) lens[i] = 7;
    for (int32_t i = 280; i < 288; i++) lens[i] = 8;
    huff_build(&lit, lens, 288);
    uint8_t dl[30];
    for (int32_t i = 0; i < 30; i++) dl[i] = 5;
    huff_build(&dist, dl, 30);
  } else {
    int32_t hlit = infl_bits(f, 5) + 257;
    int32_t hdist = infl_bits(f, 5) + 1;
    int32_t hclen = infl_bits(f, 4) + 4;
    static const int32_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t cl[19];
    memset(cl, 0, sizeof cl);
    for (int32_t i = 0; i < hclen; i++) cl[order[i]] = (uint8_t)infl_bits(f, 3);
    huff clh;
    huff_build(&clh, cl, 19);
    uint8_t lens[320];
    memset(lens, 0, sizeof lens);
    int32_t i = 0;
    while (i < hlit + hdist) {
      int32_t sym = huff_decode(f, &clh);
      if (sym < 0) return;
      if (sym < 16) {
        lens[i++] = (uint8_t)sym;
      } else if (sym == 16) {
        if (i == 0) {
          f->err = 1;
          return;
        }
        uint8_t prev = lens[i - 1];
        int32_t rep = 3 + infl_bits(f, 2);
        while (rep-- > 0 && i < hlit + hdist) lens[i++] = prev;
      } else if (sym == 17) {
        int32_t rep = 3 + infl_bits(f, 3);
        while (rep-- > 0 && i < hlit + hdist) lens[i++] = 0;
      } else {
        int32_t rep = 11 + infl_bits(f, 7);
        while (rep-- > 0 && i < hlit + hdist) lens[i++] = 0;
      }
    }
    huff_build(&lit, lens, hlit);
    huff_build(&dist, lens + hlit, hdist);
  }
  inflate_codes(f, &lit, &dist);
}

/* inflate_zlib decodes a zlib-wrapped stream into f->out. */
static void inflate_zlib(jc_inflate *f) {
  if (f->raw) {
    f->inpos = 0;
    f->bitbuf = 0;
    f->bitcnt = 0;
  } else {
    if (f->inlen < 2) {
      f->err = 1;
      return;
    }
    uint8_t cmf = f->in[0], flg = f->in[1];
    if ((cmf & 0x0F) != 8 || ((cmf << 8) | flg) % 31 != 0) {
      f->err = 1;
      return;
    }
    f->inpos = 2;
    f->bitbuf = 0;
    f->bitcnt = 0;
  }
  int32_t last = 0;
  while (!last) {
    last = infl_bits(f, 1);
    int32_t type = infl_bits(f, 2);
    if (f->err) return;
    if (type == 0) {
      f->bitbuf = 0;
      f->bitcnt = 0;
      if (f->inpos + 4 > f->inlen) {
        f->err = 1;
        return;
      }
      int32_t len = f->in[f->inpos] | (f->in[f->inpos + 1] << 8);
      f->inpos += 4;
      if (f->inpos + len > f->inlen) {
        f->err = 1;
        return;
      }
      for (int32_t i = 0; i < len; i++) infl_out(f, f->in[f->inpos++]);
    } else if (type == 1) {
      inflate_block(f, 1);
    } else if (type == 2) {
      inflate_block(f, 0);
    } else {
      f->err = 1;
      return;
    }
    if (f->err) return;
  }
  /* The Adler-32 trailer is part of the zlib stream; Inflater reports it as
     consumed, so getRemaining() matches the JVM. */
  if (!f->raw && f->inpos + 4 <= f->inlen) f->inpos += 4;
  f->done = 1;
}

int32_t jc_inflater_inflate(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  int32_t n = f->outlen - f->outpos;
  if (n > len) n = len;
  if (n > 0) memcpy(a->data + off, f->out + f->outpos, (size_t)n);
  f->outpos += n;
  return n;
}

/* InflaterInputStream: slurp the stream, then inflate from memory. */
static int64_t slurp_stream(int64_t stream, int32_t *outLen) {
  int32_t cap = 4096, len = 0;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (len == cap) {
      cap *= 2;
      uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
      if (len > 0) memcpy(grown, buf, (size_t)len);
      buf = grown;
    }
    int32_t n = jc_stream_read_bytes(stream, buf + len, cap - len);
    if (n <= 0) break;
    len += n;
  }
  *outLen = len;
  return (int64_t)(intptr_t)buf;
}

int32_t jc_gzip_stream_init(int64_t o, int64_t stream);

int64_t jc_inflater_stream_init(int64_t o, int64_t stream) {
  if (o == 0) jc_throw_null();
  /* GZIPInputStream inherits this constructor through InflaterInputStream; the
     intrinsic lookup finds the super entry first, so dispatch on the class. */
  jc_class *k = jc_class_of(o);
  if (k != NULL && strcmp(k->name, "java/util/zip/GZIPInputStream") == 0) {
    jc_gzip_stream_init(o, stream);
    return o;
  }
  int32_t len = 0;
  uint8_t *bytes = (uint8_t *)(intptr_t)slurp_stream(stream, &len);
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  *(jc_inflate **)((char *)(intptr_t)o + 8) = f;
  inflate_set_input_ptr(f, bytes, len);
  return o;
}

int32_t jc_gzip_stream_init(int64_t o, int64_t stream) {
  if (o == 0) jc_throw_null();
  int32_t len = 0;
  uint8_t *bytes = (uint8_t *)(intptr_t)slurp_stream(stream, &len);
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  *(jc_inflate **)((char *)(intptr_t)o + 8) = f;
  if (len < 18 || bytes[0] != 0x1f || bytes[1] != 0x8b || bytes[2] != 8) return 0;
  int32_t off = 10;
  uint8_t flags = bytes[3];
  if (flags & 4) {
    int32_t xlen = bytes[off] | (bytes[off + 1] << 8);
    off += 2 + xlen;
  }
  if (flags & 8) {
    while (off < len && bytes[off] != 0) off++;
    off++;
  }
  if (flags & 16) {
    while (off < len && bytes[off] != 0) off++;
    off++;
  }
  if (flags & 2) off += 2;
  if (off > len) return 0;
  inflate_set_input_ptr(f, bytes + off, len - off);
  f->raw = 1;
  return 1;
}

int32_t jc_inflater_stream_read(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  int32_t n = f->outlen - f->outpos;
  if (n > len) n = len;
  if (n <= 0) return (f->done && f->outpos >= f->outlen) ? -1 : 0;
  memcpy(a->data + off, f->out + f->outpos, (size_t)n);
  f->outpos += n;
  return n;
}

int32_t jc_inflater_stream_read1(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  if (f->outpos >= f->outlen) return f->done ? -1 : 0;
  return f->out[f->outpos++];
}

void jc_inflater_stream_close(int64_t o) {
  jc_inflate *f = inflate_of(o);
  f->outpos = f->outlen;
  f->done = 1;
}

/* ------------------------------------------------------------ ZIP archives */

typedef struct zip_entry {
  int64_t name;
  int64_t size;
  int64_t csize;
  int64_t crc;
  int32_t method;
  int32_t dir;
  int64_t localOff;
  uint8_t *packed;
  int32_t packedLen;
  uint8_t *plain;
  int32_t plainLen;
  int32_t plainPos;
} zip_entry;

typedef struct jc_zipout {
  int64_t out;
  zip_entry **entries;
  int32_t count;
  int32_t cap;
  uint8_t *arc;
  int32_t arclen;
  int32_t arccap;
  int64_t dname;
  uint8_t *ddata;
  int32_t dlen;
  int32_t dcap;
  int32_t inEntry;
  int32_t finished;
} jc_zipout;

typedef struct jc_zipin {
  uint8_t *arc;
  int32_t len;
  zip_entry **entries;
  int32_t count;
  int32_t next;
} jc_zipin;

static int64_t str_utf8(const uint8_t *p, int32_t n) {
  return (int64_t)(intptr_t)jc_string_from_utf8((const char *)p, n);
}

static void put16(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}

static void put32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

static uint32_t get32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static zip_entry *zentry_of(int64_t o) {
  if (o == 0) jc_throw_null();
  zip_entry *e = *(zip_entry **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}

static int64_t zentry_wrap(zip_entry *e) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/zip/ZipEntry"));
  *(zip_entry **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

void jc_zent_init(int64_t o, int64_t name) {
  if (o == 0 || name == 0) jc_throw_null();
  zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
  memset(e, 0, sizeof *e);
  e->name = name;
  e->method = 0;
  jc_string *s = (jc_string *)(intptr_t)name;
  e->dir = s->length > 0 && s->chars[s->length - 1] == '/' ? 1 : 0;
  *(zip_entry **)((char *)(intptr_t)o + 8) = e;
}

int64_t jc_zent_getName(int64_t o) { return zentry_of(o)->name; }
int64_t jc_zent_getSize(int64_t o) { return zentry_of(o)->size; }
int64_t jc_zent_getCompressedSize(int64_t o) { return zentry_of(o)->csize; }
int64_t jc_zent_getCrc(int64_t o) { return zentry_of(o)->crc; }
int32_t jc_zent_getMethod(int64_t o) { return zentry_of(o)->method; }
int32_t jc_zent_isDirectory(int64_t o) { return zentry_of(o)->dir; }
void jc_zent_setMethod(int64_t o, int32_t m) { zentry_of(o)->method = m; }
void jc_zent_setTime(int64_t o, int64_t t) { (void)o; (void)t; }
void jc_zent_setSize(int64_t o, int64_t s) { zentry_of(o)->size = s; }
void jc_zent_setCrc(int64_t o, int64_t c) { zentry_of(o)->crc = c; }

/* string bytes as UTF-8 for the archive */
static uint8_t *str_bytes(int64_t s, int32_t *outLen) {
  jc_string *str = (jc_string *)(intptr_t)s;
  uint8_t *b = (uint8_t *)GC_MALLOC((size_t)str->length * 3 + 1);
  int32_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) {
      b[n++] = (uint8_t)c;
    } else if (c < 0x800) {
      b[n++] = (uint8_t)(0xC0 | (c >> 6));
      b[n++] = (uint8_t)(0x80 | (c & 0x3F));
    } else {
      b[n++] = (uint8_t)(0xE0 | (c >> 12));
      b[n++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      b[n++] = (uint8_t)(0x80 | (c & 0x3F));
    }
  }
  *outLen = n;
  return b;
}

static jc_zipout *zipout_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_zipout *z = *(jc_zipout **)((char *)(intptr_t)o + 8);
  if (z == NULL) jc_throw_null();
  return z;
}

static void zipout_append(jc_zipout *z, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  if (z->arclen + n > z->arccap) {
    int32_t cap = z->arccap ? z->arccap : 4096;
    while (z->arclen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->arclen > 0) memcpy(grown, z->arc, (size_t)z->arclen);
    z->arc = grown;
    z->arccap = cap;
  }
  memcpy(z->arc + z->arclen, p, (size_t)n);
  z->arclen += n;
}

static void zip_deliver(int64_t out, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  memcpy(a->data, p, (size_t)n);
  jc_class *k = jc_class_of(out);
  if (k != NULL && strcmp(k->name, "java/io/ByteArrayOutputStream") == 0) {
    jc_baos_write(out, (int64_t)(intptr_t)a, 0, n);
    return;
  }
  jc_os_write_arr(out, (int64_t)(intptr_t)a, 0, n);
}

static uint32_t crc_of(const uint8_t *p, int32_t n) {
  crc_init();
  uint32_t c = 0xFFFFFFFFu;
  for (int32_t i = 0; i < n; i++) c = g_crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

void jc_zipout_init(int64_t o, int64_t out) {
  if (o == 0 || out == 0) jc_throw_null();
  jc_zipout *z = (jc_zipout *)GC_MALLOC(sizeof(jc_zipout));
  memset(z, 0, sizeof *z);
  z->out = out;
  *(jc_zipout **)((char *)(intptr_t)o + 8) = z;
}

static void zipout_close_entry(jc_zipout *z) {
  if (!z->inEntry) return;
  z->inEntry = 0;
  int32_t nameLen = 0;
  uint8_t *nb = str_bytes(z->dname, &nameLen);
  uint32_t crc = crc_of(z->ddata, z->dlen);
  uint64_t off = (uint64_t)z->arclen;
  uint8_t hdr[30];
  put32(hdr, 0x04034b50u);
  put16(hdr + 4, 20);
  put16(hdr + 6, 0);
  put16(hdr + 8, 0); /* stored */
  put16(hdr + 10, 0);
  put16(hdr + 12, 0);
  put32(hdr + 14, crc);
  put32(hdr + 18, (uint32_t)z->dlen);
  put32(hdr + 22, (uint32_t)z->dlen);
  put16(hdr + 26, (uint32_t)nameLen);
  put16(hdr + 28, 0);
  zipout_append(z, hdr, 30);
  zipout_append(z, nb, nameLen);
  zipout_append(z, z->ddata, z->dlen);
  zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
  memset(e, 0, sizeof *e);
  e->name = z->dname;
  e->size = z->dlen;
  e->csize = z->dlen;
  e->crc = crc;
  e->method = 0;
  e->dir = nameLen > 0 && nb[nameLen - 1] == '/' ? 1 : 0;
  e->localOff = (int64_t)off;
  if (z->count == z->cap) {
    int32_t cap = z->cap ? z->cap * 2 : 8;
    zip_entry **grown = (zip_entry **)GC_MALLOC(sizeof(zip_entry *) * (size_t)cap);
    if (z->count > 0) memcpy(grown, z->entries, sizeof(zip_entry *) * (size_t)z->count);
    z->entries = grown;
    z->cap = cap;
  }
  z->entries[z->count++] = e;
  z->dlen = 0;
  z->dname = 0;
}

void jc_zipout_putNextEntry(int64_t o, int64_t entryObj) {
  jc_zipout *z = zipout_of(o);
  zip_entry *e = zentry_of(entryObj);
  zipout_close_entry(z);
  z->dname = e->name;
  z->dlen = 0;
  z->inEntry = 1;
}

void jc_zipout_write1(int64_t o, int32_t b) {
  jc_zipout *z = zipout_of(o);
  if (!z->inEntry) return;
  if (z->dlen == z->dcap) {
    int32_t cap = z->dcap ? z->dcap * 2 : 256;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->dlen > 0) memcpy(grown, z->ddata, (size_t)z->dlen);
    z->ddata = grown;
    z->dcap = cap;
  }
  z->ddata[z->dlen++] = (uint8_t)(b & 0xFF);
}

void jc_zipout_write_raw(int64_t o, const uint8_t *p, int32_t n) {
  jc_zipout *z = zipout_of(o);
  if (!z->inEntry || n <= 0) return;
  if (z->dlen + n > z->dcap) {
    int32_t cap = z->dcap ? z->dcap : 256;
    while (z->dlen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->dlen > 0) memcpy(grown, z->ddata, (size_t)z->dlen);
    z->ddata = grown;
    z->dcap = cap;
  }
  memcpy(z->ddata + z->dlen, p, (size_t)n);
  z->dlen += n;
}

void jc_zipout_flush(int64_t o) { (void)o; }

void jc_zipout_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_zipout *z = zipout_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (!z->inEntry || len == 0) return;
  if (z->dlen + len > z->dcap) {
    int32_t cap = z->dcap ? z->dcap : 256;
    while (z->dlen + len > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->dlen > 0) memcpy(grown, z->ddata, (size_t)z->dlen);
    z->ddata = grown;
    z->dcap = cap;
  }
  memcpy(z->ddata + z->dlen, a->data + off, (size_t)len);
  z->dlen += len;
}

void jc_zipout_closeEntry(int64_t o) { zipout_close_entry(zipout_of(o)); }

void jc_zipout_finish(int64_t o) {
  jc_zipout *z = zipout_of(o);
  if (z->finished) return;
  zipout_close_entry(z);
  uint64_t cdStart = (uint64_t)z->arclen;
  for (int32_t i = 0; i < z->count; i++) {
    zip_entry *e = z->entries[i];
    int32_t nameLen = 0;
    uint8_t *nb = str_bytes(e->name, &nameLen);
    uint8_t c[46];
    put32(c, 0x02014b50u);
    put16(c + 4, 20);
    put16(c + 6, 20);
    put16(c + 8, 0);
    put16(c + 10, 0);
    put16(c + 12, 0);
    put16(c + 14, 0);
    put32(c + 16, (uint32_t)e->crc);
    put32(c + 20, (uint32_t)e->csize);
    put32(c + 24, (uint32_t)e->size);
    put16(c + 28, (uint32_t)nameLen);
    put16(c + 30, 0);
    put16(c + 32, 0);
    put16(c + 34, 0);
    put16(c + 36, 0);
    put32(c + 38, 0);
    put32(c + 42, (uint32_t)e->localOff);
    zipout_append(z, c, 46);
    zipout_append(z, nb, nameLen);
  }
  uint32_t cdSize = (uint32_t)((uint64_t)z->arclen - cdStart);
  uint8_t eocd[22];
  put32(eocd, 0x06054b50u);
  put16(eocd + 4, 0);
  put16(eocd + 6, 0);
  put16(eocd + 8, (uint32_t)z->count);
  put16(eocd + 10, (uint32_t)z->count);
  put32(eocd + 12, cdSize);
  put32(eocd + 16, (uint32_t)cdStart);
  put16(eocd + 20, 0);
  zipout_append(z, eocd, 22);
  zip_deliver(z->out, z->arc, z->arclen);
  z->finished = 1;
}

void jc_zipout_close(int64_t o) { jc_zipout_finish(o); }

/* ---------------- ZipInputStream ---------------- */

static jc_zipin *zipin_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_zipin *z = *(jc_zipin **)((char *)(intptr_t)o + 8);
  if (z == NULL) jc_throw_null();
  return z;
}

static void zip_parse(/* out */ zip_entry ***outEntries, int32_t *outCount,
                      uint8_t *arc, int32_t len) {
  *outEntries = NULL;
  *outCount = 0;
  if (len < 22) return;
  int32_t eocd = -1;
  for (int32_t i = len - 22; i >= 0 && i >= len - 22 - 65535; i--) {
    if (arc[i] == 0x50 && arc[i + 1] == 0x4b && arc[i + 2] == 5 && arc[i + 3] == 6) {
      eocd = i;
      break;
    }
  }
  if (eocd < 0) return;
  int32_t count = (int32_t)get16(arc + eocd + 10);
  int32_t cdOff = (int32_t)get32(arc + eocd + 16);
  zip_entry **entries = (zip_entry **)GC_MALLOC(sizeof(zip_entry *) * (size_t)(count > 0 ? count : 1));
  int32_t pos = cdOff;
  int32_t parsed = 0;
  for (int32_t i = 0; i < count && pos + 46 <= len; i++) {
    if (get32(arc + pos) != 0x02014b50u) break;
    int32_t method = (int32_t)get16(arc + pos + 10);
    int64_t crc = (int64_t)get32(arc + pos + 16);
    int64_t csize = (int64_t)get32(arc + pos + 20);
    int64_t usize = (int64_t)get32(arc + pos + 24);
    int32_t nameLen = (int32_t)get16(arc + pos + 28);
    int32_t extraLen = (int32_t)get16(arc + pos + 30);
    int32_t commentLen = (int32_t)get16(arc + pos + 32);
    int32_t localOff = (int32_t)get32(arc + pos + 42);
    if (pos + 46 + nameLen > len) break;
    zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
    memset(e, 0, sizeof *e);
    e->name = str_utf8(arc + pos + 46, nameLen);
    e->method = method;
    e->crc = crc;
    e->csize = csize;
    e->size = usize;
    e->dir = nameLen > 0 && arc[pos + 46 + nameLen - 1] == '/' ? 1 : 0;
    e->localOff = localOff;
    if (localOff + 30 <= len && get32(arc + localOff) == 0x04034b50u) {
      int32_t ln = (int32_t)get16(arc + localOff + 26);
      int32_t le = (int32_t)get16(arc + localOff + 28);
      int32_t dataOff = localOff + 30 + ln + le;
      if (dataOff + (int32_t)csize <= len) {
        e->packed = arc + dataOff;
        e->packedLen = (int32_t)csize;
      }
    }
    entries[i] = e;
    parsed++;
    pos += 46 + nameLen + extraLen + commentLen;
  }
  *outEntries = entries;
  *outCount = parsed;
}

int64_t jc_zipin_init(int64_t o, int64_t stream) {
  if (o == 0 || stream == 0) jc_throw_null();
  int32_t len = 0;
  uint8_t *arc = (uint8_t *)(intptr_t)slurp_stream(stream, &len);
  jc_zipin *z = (jc_zipin *)GC_MALLOC(sizeof(jc_zipin));
  memset(z, 0, sizeof *z);
  z->arc = arc;
  z->len = len;
  *(jc_zipin **)((char *)(intptr_t)o + 8) = z;
  zip_parse(&z->entries, &z->count, arc, len);
  return o;
}

static void zip_entry_unpack(zip_entry *e) {
  if (e->plain != NULL || e->packed == NULL) return;
  if (e->method == 0) {
    e->plain = e->packed;
    e->plainLen = e->packedLen;
    return;
  }
  if (e->method != 8) return;
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  f->in = e->packed;
  f->inlen = e->packedLen;
  f->raw = 1;
  inflate_zlib(f);
  e->plain = f->out;
  e->plainLen = f->outlen;
}

int64_t jc_zipin_getNextEntry(int64_t o) {
  jc_zipin *z = zipin_of(o);
  if (z->next >= z->count) return 0;
  zip_entry *e = z->entries[z->next++];
  zip_entry_unpack(e);
  e->plainPos = 0;
  return zentry_wrap(e);
}

int32_t jc_zipin_read1(int64_t o) {
  jc_zipin *z = zipin_of(o);
  if (z->next == 0 || z->next > z->count) return -1;
  zip_entry *e = z->entries[z->next - 1];
  if (e->plain == NULL || e->plainPos >= e->plainLen) return -1;
  return e->plain[e->plainPos++];
}

int32_t jc_zipin_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_zipin *z = zipin_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (z->next == 0 || z->next > z->count) return -1;
  zip_entry *e = z->entries[z->next - 1];
  if (e->plain == NULL) return -1;
  int32_t avail = e->plainLen - e->plainPos;
  if (avail <= 0) return -1;
  int32_t n = avail < len ? avail : len;
  memcpy(a->data + off, e->plain + e->plainPos, (size_t)n);
  e->plainPos += n;
  return n;
}

void jc_zipin_closeEntry(int64_t o) {
  jc_zipin *z = zipin_of(o);
  if (z->next > 0 && z->next <= z->count) {
    zip_entry *e = z->entries[z->next - 1];
    if (e->plain != NULL) e->plainPos = e->plainLen;
  }
}

void jc_zipin_close(int64_t o) {
  jc_zipin *z = zipin_of(o);
  z->next = z->count;
}

/* ------------------------------------------------------------ ZipFile */

typedef struct jc_zipfile {
  uint8_t *arc;
  int32_t len;
  zip_entry **entries;
  int32_t count;
  int64_t name;
} jc_zipfile;

static jc_zipfile *zipfile_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_zipfile *z = *(jc_zipfile **)((char *)(intptr_t)o + 8);
  if (z == NULL) jc_throw_null();
  return z;
}

static uint8_t *read_file_bytes(const char *path, int32_t *outLen) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) {
    jc_class *k = jc_class_for_name("java/io/FileNotFoundException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, path);
  }
  int32_t cap = 4096, len = 0;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
  for (;;) {
    if (len == cap) {
      cap *= 2;
      uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
      memcpy(grown, buf, (size_t)len);
      buf = grown;
    }
    size_t got = fread(buf + len, 1, (size_t)(cap - len), f);
    len += (int32_t)got;
    if (got == 0) break;
  }
  fclose(f);
  *outLen = len;
  return buf;
}

static void zipfile_open(int64_t o, int64_t nameStr) {
  if (o == 0) jc_throw_null();
  char *path = NULL;
  {
    jc_string *s = (jc_string *)(intptr_t)nameStr;
    path = (char *)GC_MALLOC((size_t)s->length * 3 + 1);
    int32_t n = 0;
    for (int32_t i = 0; i < s->length; i++) {
      uint32_t c = s->chars[i];
      if (c < 0x80) {
        path[n++] = (char)c;
      } else if (c < 0x800) {
        path[n++] = (char)(0xC0 | (c >> 6));
        path[n++] = (char)(0x80 | (c & 0x3F));
      } else {
        path[n++] = (char)(0xE0 | (c >> 12));
        path[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
        path[n++] = (char)(0x80 | (c & 0x3F));
      }
    }
    path[n] = 0;
  }
  jc_zipfile *z = (jc_zipfile *)GC_MALLOC(sizeof(jc_zipfile));
  memset(z, 0, sizeof *z);
  z->arc = read_file_bytes(path, &z->len);
  z->name = nameStr;
  zip_parse(&z->entries, &z->count, z->arc, z->len);
  *(jc_zipfile **)((char *)(intptr_t)o + 8) = z;
}

void jc_zipfile_init(int64_t o, int64_t name) { zipfile_open(o, name); }

void jc_zipfile_init_file(int64_t o, int64_t file) {
  if (file == 0) jc_throw_null();
  if (jc_file_isDirectory(file)) {
    jc_class *k = jc_class_for_name("java/io/FileNotFoundException");
    jc_throw_class(k, "is a directory");
  }
  zipfile_open(o, jc_file_getPath(file));
}

int32_t jc_zipfile_size(int64_t o) { return zipfile_of(o)->count; }

int64_t jc_zipfile_getName(int64_t o) { return zipfile_of(o)->name; }

static char *zip_to_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) {
      out[n++] = (char)c;
    } else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = '\0';
  return out;
}

int64_t jc_jar_entry_for(int64_t jarObj, int64_t nameStr) {
  jc_zipfile *z = zipfile_of(jarObj);
  if (nameStr == 0) return 0;
  for (int32_t i = 0; i < z->count; i++) {
    if (jc_str_equals(z->entries[i]->name, nameStr)) {
      jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/jar/JarEntry"));
      *(zip_entry **)((char *)o + 8) = z->entries[i];
      return (int64_t)(intptr_t)o;
    }
  }
  return 0;
}

int64_t jc_zip_read_entry_bytes(int64_t pathStr, int64_t entryStr) {
  if (pathStr == 0 || entryStr == 0) jc_throw_null();
  char *path = zip_to_utf8(pathStr);
  int32_t len = 0;
  uint8_t *arc = read_file_bytes(path, &len);
  /* JMOD files carry a four-byte magic header before the zip payload. */
  if (len >= 4 && arc[0] == 'J' && arc[1] == 'M') {
    arc += 4;
    len -= 4;
  }
  zip_entry **entries = NULL;
  int32_t count = 0;
  zip_parse(&entries, &count, arc, len);
  for (int32_t i = 0; i < count; i++) {
    if (jc_str_equals(entries[i]->name, entryStr)) {
      zip_entry_unpack(entries[i]);
      if (entries[i]->plain == NULL) return 0;
      jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), entries[i]->plainLen, 1);
      if (entries[i]->plainLen > 0)
        memcpy(a->data, entries[i]->plain, (size_t)entries[i]->plainLen);
      return (int64_t)(intptr_t)a;
    }
  }
  return 0;
}

int64_t jc_zipfile_getEntry(int64_t o, int64_t name) {
  jc_zipfile *z = zipfile_of(o);
  if (name == 0) return 0;
  for (int32_t i = 0; i < z->count; i++) {
    if (jc_str_equals(z->entries[i]->name, name)) return zentry_wrap(z->entries[i]);
  }
  return 0;
}

int64_t jc_zipfile_getInputStream(int64_t o, int64_t entryObj) {
  (void)o;
  zip_entry *e = zentry_of(entryObj);
  zip_entry_unpack(e);
  if (e->plain == NULL) {
    jc_class *k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "cannot read zip entry");
  }
  return jc_input_stream_bytes(e->plain, e->plainLen);
}

int64_t jc_zipfile_entries(int64_t o) {
  jc_zipfile *z = zipfile_of(o);
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  jc_object *list = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t listId = (int64_t)(intptr_t)list;
  jc_list_init(listId);
  for (int32_t i = 0; i < z->count; i++) jc_list_add(listId, zentry_wrap(z->entries[i]));
  /* enumeration state: list at +8, index at +16 (class jc/EntryEnum Size 24) */
  *(int64_t *)((char *)enumObj + 8) = listId;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}

int32_t jc_enum_hasMore(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t idx = *(int32_t *)((char *)(intptr_t)o + 16);
  return idx < jc_list_size(list);
}

int64_t jc_enum_next(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t idx = *(int32_t *)((char *)(intptr_t)o + 16);
  if (idx >= jc_list_size(list)) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    jc_throw_class(k, "no more elements");
  }
  *(int32_t *)((char *)(intptr_t)o + 16) = idx + 1;
  return jc_list_get(list, idx);
}

void jc_zipfile_close(int64_t o) {
  jc_zipfile *z = zipfile_of(o);
  z->count = 0;
}
