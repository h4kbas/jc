/* java.util.zip checksums, deflate/inflate, gzip and zip/jar streams. */
#include "jc.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

int64_t jc_checksum_value(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  const char *n = k != NULL ? k->name : "";
  if (strcmp(n, "java/util/zip/Adler32") == 0) return jc_adler32_value(o);
  return jc_crc32_value(o);
}

void jc_checksum_update1(int64_t o, int32_t b) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  const char *n = k != NULL ? k->name : "";
  if (strcmp(n, "java/util/zip/Adler32") == 0) jc_adler32_update1(o, b);
  else jc_crc32_update1(o, b);
}

void jc_checksum_update_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  const char *n = k != NULL ? k->name : "";
  if (strcmp(n, "java/util/zip/Adler32") == 0) jc_adler32_update_arr(o, arr, off, len);
  else jc_crc32_update_arr(o, arr, off, len);
}

/* --------------------------------------------------------- Deflater */

typedef struct jc_deflate {
  uint8_t *in;
  int32_t inlen;
  int32_t incap;
  int32_t emitted;
  uint8_t *dict;
  int32_t dictlen;
  uint8_t *out;
  int32_t outlen;
  int32_t outcap;
  int32_t produced;
  int32_t level;
  int32_t strategy;
  int32_t nowrap;
  int32_t finishReq;
  int32_t finishEmitted;
  int32_t headerEmitted;
  int32_t unconsumed;
  int32_t flushReq;
  int32_t totalIn;
  int64_t totalOut;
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
  d->level = 6;
  d->strategy = 0;
  *(jc_deflate **)((char *)(intptr_t)o + 8) = d;
}

void jc_deflater_init(int64_t o) { deflate_new_slot(o); }

void jc_deflater_init_level(int64_t o, int32_t level) {
  deflate_new_slot(o);
  deflate_of(o)->level = level < 0 ? 6 : level;
}

void jc_deflater_init_level_nowrap(int64_t o, int32_t level, int32_t nowrap) {
  deflate_new_slot(o);
  jc_deflate *d = deflate_of(o);
  d->level = level < 0 ? 6 : level;
  d->nowrap = nowrap;
}

static void deflate_append(jc_deflate *d, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  if (d->inlen + n > d->incap) {
    int32_t cap = d->incap ? d->incap : 256;
    while (d->inlen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (d->inlen > 0) memcpy(grown, d->in, (size_t)d->inlen);
    d->in = grown;
    d->incap = cap;
  }
  memcpy(d->in + d->inlen, p, (size_t)n);
  d->inlen += n;
}

static void deflate_queue(jc_deflate *d, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  if (d->produced >= d->outlen) {
    d->produced = 0;
    d->outlen = 0;
  }
  if (d->outlen + n > d->outcap) {
    int32_t cap = d->outcap ? d->outcap : 512;
    while (d->outlen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (d->outlen > 0) memcpy(grown, d->out, (size_t)d->outlen);
    d->out = grown;
    d->outcap = cap;
  }
  memcpy(d->out + d->outlen, p, (size_t)n);
  d->outlen += n;
}

static void deflate_ensure_header(jc_deflate *d) {
  if (d->headerEmitted) return;
  int32_t n = 0;
  uint8_t *h = jc_deflate_header(d->level, d->dict, d->dictlen, d->nowrap, &n);
  deflate_queue(d, h, n);
  d->headerEmitted = 1;
}

static void deflate_emit_part(jc_deflate *d, int32_t final) {
  deflate_ensure_header(d);
  int32_t pending = d->inlen - d->emitted;
  const uint8_t *dict = d->emitted == 0 ? d->dict : NULL;
  int32_t dictlen = d->emitted == 0 ? d->dictlen : 0;
  int32_t n = 0;
  uint8_t *part = jc_deflate_part(d->in + d->emitted, pending, dict, dictlen,
                                  d->level, d->strategy, final, &n);
  deflate_queue(d, part, n);
  d->emitted = d->inlen;
  d->totalIn = d->emitted;
  if (final) {
    int32_t tn = 0;
    uint8_t *tail = jc_deflate_trailer(d->in, d->inlen, d->nowrap, &tn);
    deflate_queue(d, tail, tn);
    d->finishEmitted = 1;
  }
}

void jc_deflater_set_input(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_deflate *d = deflate_of(o);
  deflate_append(d, (const uint8_t *)a->data + off, len);
  d->unconsumed = 1;
}

void jc_deflater_set_dictionary(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > 32768) {
    off += len - 32768;
    len = 32768;
  }
  jc_deflate *d = deflate_of(o);
  d->dict = (uint8_t *)GC_MALLOC((size_t)(len > 0 ? len : 1));
  if (len > 0) memcpy(d->dict, (const uint8_t *)a->data + off, (size_t)len);
  d->dictlen = len;
}

void jc_deflater_set_level(int64_t o, int32_t level) {
  jc_deflate *d = deflate_of(o);
  d->level = level < 0 ? 6 : level;
}

void jc_deflater_set_strategy(int64_t o, int32_t strategy) {
  jc_deflate *d = deflate_of(o);
  d->strategy = strategy;
}

static int32_t deflater_deflate_common(int64_t o, int64_t arr, int32_t off,
                                       int32_t len, int32_t flush) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_deflate *d = deflate_of(o);
  int32_t wantFlush = flush != 0 || d->flushReq;
  d->flushReq = 0;
  if (d->finishReq) {
    if (!d->finishEmitted) deflate_emit_part(d, 1);
    d->unconsumed = 0;
  } else if (d->emitted < d->inlen) {
    deflate_emit_part(d, 0);
    d->unconsumed = 0;
  } else if (wantFlush) {
    if (d->produced >= d->outlen) {
      deflate_ensure_header(d);
      int32_t n = 0;
      uint8_t *part = jc_deflate_part(NULL, 0, NULL, 0, d->level,
                                      d->strategy, 0, &n);
      deflate_queue(d, part, n);
    }
  }
  int32_t n = d->outlen - d->produced;
  if (n > len) n = len;
  if (n < 0) n = 0;
  if (n > 0) memcpy((uint8_t *)a->data + off, d->out + d->produced, (size_t)n);
  d->produced += n;
  d->totalOut += n;
  if (d->produced >= d->outlen) {
    d->produced = 0;
    d->outlen = 0;
  }
  return n;
}

int32_t jc_deflater_deflate(int64_t o, int64_t arr, int32_t off, int32_t len) {
  return deflater_deflate_common(o, arr, off, len, 0);
}

int32_t jc_deflater_deflate_flush(int64_t o, int64_t arr, int32_t off, int32_t len, int32_t flush) {
  return deflater_deflate_common(o, arr, off, len, flush);
}

int32_t jc_deflater_finished(int64_t o) {
  jc_deflate *d = deflate_of(o);
  return d->finishReq && d->finishEmitted && d->produced >= d->outlen;
}

int64_t jc_deflater_total_out(int64_t o) { return deflate_of(o)->totalOut; }
int64_t jc_deflater_total_in(int64_t o) { return deflate_of(o)->totalIn; }
int32_t jc_deflater_getTotalOut(int64_t o) { return (int32_t)deflate_of(o)->totalOut; }
int32_t jc_deflater_getTotalIn(int64_t o) { return deflate_of(o)->totalIn; }
int32_t jc_deflater_needs_input(int64_t o) { return deflate_of(o)->unconsumed ? 0 : 1; }

int32_t jc_deflater_get_adler(int64_t o) {
  jc_deflate *d = deflate_of(o);
  if (d->nowrap) return 1;
  uint32_t s1 = 1, s2 = 0;
  for (int32_t i = 0; i < d->inlen; i++) {
    s1 = (s1 + d->in[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }
  return (int32_t)((s2 << 16) | s1);
}

void jc_deflater_finish(int64_t o) { deflate_of(o)->finishReq = 1; }
void jc_deflater_flush(int64_t o) { deflate_of(o)->flushReq = 1; }

void jc_deflater_reset(int64_t o) {
  jc_deflate *d = deflate_of(o);
  d->inlen = 0;
  d->emitted = 0;
  d->outlen = 0;
  d->produced = 0;
  d->finishReq = 0;
  d->finishEmitted = 0;
  d->headerEmitted = 0;
  d->unconsumed = 0;
  d->flushReq = 0;
  d->totalIn = 0;
  d->totalOut = 0;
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
  int32_t dictOutLen;
  int32_t done;
  int32_t err;
  int32_t total_in;
  int32_t raw; /* 1 for a bare deflate stream (from gzip or raw Inflater) */
  int32_t decoded;
  int32_t needDict;
  int32_t starved;
  int32_t inputPending;
  uint8_t *acc;
  int32_t acclen;
  int32_t accap;
  uint8_t *dict;
  int32_t dictlen;
} jc_inflate;

static jc_inflate *inflate_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_inflate *f = *(jc_inflate **)((char *)(intptr_t)o + 8);
  if (f == NULL) jc_throw_null();
  return f;
}

static void inflate_new_slot(int64_t o, int32_t raw) {
  if (o == 0) jc_throw_null();
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  f->raw = raw;
  *(jc_inflate **)((char *)(intptr_t)o + 8) = f;
}

void jc_inflater_init(int64_t o) { inflate_new_slot(o, 0); }
void jc_inflater_init_nowrap(int64_t o, int32_t nowrap) { inflate_new_slot(o, nowrap); }

static void inflate_set_input_ptr(jc_inflate *f, const uint8_t *p, int32_t n) {
  f->in = p;
  f->inlen = n;
  f->inpos = 0;
  f->bitbuf = 0;
  f->bitcnt = 0;
  f->outlen = 0;
  f->outpos = 0;
  f->dictOutLen = 0;
  f->done = 0;
  f->err = 0;
  f->decoded = 0;
  f->needDict = 0;
  f->total_in = 0;
  f->starved = 0;
  f->inputPending = 0;
  f->acc = (uint8_t *)p;
  f->acclen = n;
  f->accap = n;
}

void jc_inflater_set_input(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len <= 0) return;
  jc_inflate *f = inflate_of(o);
  if (f->acclen + len > f->accap) {
    int32_t cap = f->accap ? f->accap : 256;
    while (f->acclen + len > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (f->acclen > 0) memcpy(grown, f->acc, (size_t)f->acclen);
    f->acc = grown;
    f->accap = cap;
  }
  memcpy(f->acc + f->acclen, (const uint8_t *)a->data + off, (size_t)len);
  f->acclen += len;
  f->inputPending = 1;
  f->in = f->acc;
  f->inlen = f->acclen;
}

void jc_inflater_set_dictionary(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > 32768) {
    off += len - 32768;
    len = 32768;
  }
  jc_inflate *f = inflate_of(o);
  f->dict = (uint8_t *)GC_MALLOC((size_t)(len > 0 ? len : 1));
  if (len > 0) memcpy(f->dict, (const uint8_t *)a->data + off, (size_t)len);
  f->dictlen = len;
  f->needDict = 0;
  f->decoded = 0;
  f->done = 0;
  f->err = 0;
  f->starved = 0;
  f->outlen = 0;
  f->outpos = 0;
  f->dictOutLen = 0;
  f->in = f->acc;
  f->inlen = f->acclen;
  f->inpos = 0;
  f->bitbuf = 0;
  f->bitcnt = 0;
}

static void inflate_run(jc_inflate *f);

static void inflate_ensure(jc_inflate *f) {
  if (f->decoded || f->err || f->needDict) return;
  const uint8_t *src = f->acc != NULL ? f->acc : f->in;
  int32_t srclen = f->acc != NULL ? f->acclen : f->inlen;
  if (srclen <= 0) return;
  jc_inflate tmp;
  memset(&tmp, 0, sizeof tmp);
  tmp.raw = f->raw;
  tmp.dict = f->dict;
  tmp.dictlen = f->dictlen;
  tmp.in = src;
  tmp.inlen = srclen;
  inflate_run(&tmp);
  if (tmp.needDict) {
    f->needDict = 1;
    return;
  }
  if (tmp.err) {
    f->err = 1;
    f->decoded = 1;
    return;
  }
  if (tmp.starved && !tmp.done) return;
  f->out = tmp.out;
  f->outlen = tmp.outlen;
  f->outcap = tmp.outcap;
  f->outpos = tmp.outpos;
  f->dictOutLen = tmp.dictOutLen;
  f->done = tmp.done;
  f->inpos = tmp.inpos;
  f->total_in = tmp.total_in;
  f->in = src;
  f->inlen = srclen;
  f->decoded = 1;
  f->err = 0;
  f->needDict = 0;
  f->starved = 0;
  f->bitbuf = 0;
  f->bitcnt = 0;
}

int32_t jc_inflater_needs_input(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  if (f->out != NULL && f->outpos < f->outlen) return 0;
  return f->inputPending ? 0 : 1;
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
  int64_t n = f->outpos - f->dictOutLen;
  return n > 0 ? n : 0;
}

int64_t jc_inflater_total_in(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  return f->inpos;
}
int32_t jc_inflater_getTotalOut(int64_t o) { return (int32_t)jc_inflater_total_out(o); }
int32_t jc_inflater_getTotalIn(int64_t o) { return (int32_t)jc_inflater_total_in(o); }
int32_t jc_inflater_needs_dictionary(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  return f->needDict;
}

int32_t jc_inflater_get_adler(int64_t o) {
  jc_inflate *f = inflate_of(o);
  if (f->raw) return 0;
  jc_inflate tmp = *f;
  jc_inflate *g = &tmp;
  uint32_t s1 = 1, s2 = 0;
  int32_t n = g->outpos - g->dictOutLen;
  if (n > 0) {
    const uint8_t *p = g->out + g->dictOutLen;
    for (int32_t i = 0; i < n; i++) {
      s1 = (s1 + p[i]) % 65521u;
      s2 = (s2 + s1) % 65521u;
    }
  }
  return (int32_t)((s2 << 16) | s1);
}

int32_t jc_inflater_remaining(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  int32_t total = f->acc != NULL ? f->acclen : f->inlen;
  int32_t r = total - f->inpos;
  return r > 0 ? r : 0;
}

void jc_inflater_reset(int64_t o) {
  jc_inflate *f = inflate_of(o);
  f->in = NULL;
  f->inlen = 0;
  f->inpos = 0;
  f->bitbuf = 0;
  f->bitcnt = 0;
  f->out = NULL;
  f->outlen = 0;
  f->outcap = 0;
  f->outpos = 0;
  f->dictOutLen = 0;
  f->done = 0;
  f->err = 0;
  f->decoded = 0;
  f->needDict = 0;
  f->starved = 0;
  f->inputPending = 0;
  f->acc = NULL;
  f->acclen = 0;
  f->accap = 0;
  f->total_in = 0;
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
  if (need == 0) return 0;
  uint32_t v = f->bitbuf;
  while (f->bitcnt < need) {
    if (f->inpos >= f->inlen) {
      f->starved = 1;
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
    if (f->err || f->starved) return -1;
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
    if (f->err || f->starved) return;
    int32_t ds = huff_decode(f, dist);
    if (f->starved) return;
    if (ds < 0 || ds >= 30) {
      f->err = 1;
      return;
    }
    int32_t distance = dist_base[ds] + infl_bits(f, dist_extra[ds]);
    if (f->err || f->starved) return;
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
    if (f->err || f->starved) return;
    static const int32_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    uint8_t cl[19];
    memset(cl, 0, sizeof cl);
    for (int32_t i = 0; i < hclen; i++) cl[order[i]] = (uint8_t)infl_bits(f, 3);
    if (f->err || f->starved) return;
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
        if (f->err || f->starved) return;
        while (rep-- > 0 && i < hlit + hdist) lens[i++] = prev;
      } else if (sym == 17) {
        int32_t rep = 3 + infl_bits(f, 3);
        if (f->err || f->starved) return;
        while (rep-- > 0 && i < hlit + hdist) lens[i++] = 0;
      } else {
        int32_t rep = 11 + infl_bits(f, 7);
        if (f->err || f->starved) return;
        while (rep-- > 0 && i < hlit + hdist) lens[i++] = 0;
      }
    }
    huff_build(&lit, lens, hlit);
    huff_build(&dist, lens + hlit, hdist);
  }
  inflate_codes(f, &lit, &dist);
}

/* inflate_run decodes a zlib or raw stream into f->out. */
static void inflate_run(jc_inflate *f) {
  if (!f->raw && f->inlen >= 2) {
    uint8_t cmf = f->in[0], flg = f->in[1];
    if ((cmf & 0x0F) != 8 || ((cmf << 8) | flg) % 31 != 0) {
      f->decoded = 1;
      f->err = 1;
      return;
    }
    if ((flg & 0x20) && f->dictlen == 0) {
      f->needDict = 1;
      f->decoded = 0;
      f->outlen = 0;
      f->outpos = 0;
      f->dictOutLen = 0;
      f->done = 0;
      f->inpos = 2;
      return;
    }
  }
  f->needDict = 0;
  f->decoded = 1;
  f->outlen = 0;
  f->outpos = 0;
  f->dictOutLen = 0;
  if (f->dictlen > 0 && f->dict != NULL) {
    if (f->outcap < f->dictlen + 1024) {
      f->outcap = f->dictlen + 1024;
      f->out = (uint8_t *)GC_MALLOC((size_t)f->outcap);
    }
    memcpy(f->out, f->dict, (size_t)f->dictlen);
    f->outlen = f->dictlen;
    f->outpos = f->dictlen;
    f->dictOutLen = f->dictlen;
  }
  if (f->raw) {
    f->inpos = 0;
    f->bitbuf = 0;
    f->bitcnt = 0;
  } else {
    if (f->inlen < 2) {
      f->starved = 1;
      return;
    }
    uint8_t cmf = f->in[0], flg = f->in[1];
    if ((cmf & 0x0F) != 8 || ((cmf << 8) | flg) % 31 != 0) {
      f->err = 1;
      return;
    }
    f->inpos = 2;
    if (flg & 0x20) {
      if (f->inpos + 4 > f->inlen) {
        f->starved = 1;
        return;
      }
      f->inpos += 4;
    }
    f->bitbuf = 0;
    f->bitcnt = 0;
  }
  int32_t last = 0;
  while (!last) {
    last = infl_bits(f, 1);
    int32_t type = infl_bits(f, 2);
    if (f->err || f->starved) return;
    if (type == 0) {
      f->bitbuf = 0;
      f->bitcnt = 0;
      if (f->inpos + 4 > f->inlen) {
        f->starved = 1;
        return;
      }
      int32_t len = f->in[f->inpos] | (f->in[f->inpos + 1] << 8);
      f->inpos += 4;
      if (f->inpos + len > f->inlen) {
        f->starved = 1;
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
    if (f->err || f->starved) return;
  }
  if (!f->raw) {
    if (f->inpos + 4 > f->inlen) {
      f->starved = 1;
      return;
    }
    f->inpos += 4;
  }
  f->total_in = f->inpos;
  f->done = 1;
}

int32_t jc_inflater_inflate(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  f->inputPending = 0;
  int32_t n = f->outlen - f->outpos;
  if (n > len) n = len;
  if (n < 0) n = 0;
  if (n > 0) memcpy((uint8_t *)a->data + off, f->out + f->outpos, (size_t)n);
  f->outpos += n;
  return n;
}

/* InflaterInputStream/GZIPInputStream: slurp the wrapped stream then inflate. */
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

int64_t jc_inflater_stream_init(int64_t o, int64_t stream) {
  if (o == 0 || stream == 0) jc_throw_null();
  int32_t len = 0;
  uint8_t *bytes = (uint8_t *)(intptr_t)slurp_stream(stream, &len);
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  *(jc_inflate **)((char *)(intptr_t)o + 8) = f;
  inflate_set_input_ptr(f, bytes, len);
  return o;
}

static int32_t gzip_header_end(const uint8_t *bytes, int32_t len, int32_t start) {
  if (start + 10 > len) return -1;
  if (bytes[start] != 0x1f || bytes[start + 1] != 0x8b || bytes[start + 2] != 8) return -1;
  int32_t off = start + 10;
  uint8_t flags = bytes[start + 3];
  if (flags & 4) {
    if (off + 2 > len) return -1;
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
  if (off > len) return -1;
  return off;
}

int32_t jc_gzip_stream_init(int64_t o, int64_t stream) {
  if (o == 0 || stream == 0) jc_throw_null();
  int32_t len = 0;
  uint8_t *bytes = (uint8_t *)(intptr_t)slurp_stream(stream, &len);
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  *(jc_inflate **)((char *)(intptr_t)o + 8) = f;
  int32_t off = gzip_header_end(bytes, len, 0);
  if (off < 0) return 0;
  int32_t firstOff = off;
  uint8_t *combined = NULL;
  int32_t combinedLen = 0, combinedCap = 0;
  int32_t members = 0;
  for (;;) {
    jc_inflate *m = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
    memset(m, 0, sizeof *m);
    m->raw = 1;
    inflate_set_input_ptr(m, bytes + off, len - off);
    inflate_run(m);
    if (m->err || m->starved || !m->done) return 0;
    int32_t plen = m->outlen;
    if (combinedLen + plen > combinedCap) {
      int32_t cap = combinedCap ? combinedCap : (plen > 0 ? plen : 256);
      while (combinedLen + plen > cap) cap *= 2;
      uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
      if (combinedLen > 0) memcpy(grown, combined, (size_t)combinedLen);
      combined = grown;
      combinedCap = cap;
    }
    if (plen > 0) memcpy(combined + combinedLen, m->out, (size_t)plen);
    combinedLen += plen;
    members++;
    int32_t memberEnd = off + m->inpos + 8; /* CRC32 + ISIZE trailer */
    if (memberEnd >= len - 17) break;
    int32_t nextOff = gzip_header_end(bytes, len, memberEnd);
    if (nextOff < 0) break;
    off = nextOff;
  }
  (void)firstOff;
  (void)members;
  f->out = combined;
  f->outlen = combinedLen;
  f->outcap = combinedCap;
  f->outpos = 0;
  f->done = 1;
  f->decoded = 1;
  f->raw = 1;
  return 1;
}

int32_t jc_gzip_stream_init_buf(int64_t o, int64_t stream, int32_t size) {
  (void)size;
  return jc_gzip_stream_init(o, stream);
}

int32_t jc_inflater_stream_read_into(int64_t o, void *dst, int32_t len) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  int32_t n = f->outlen - f->outpos;
  if (n <= 0) return (f->done || f->err) ? -1 : 0;
  if (n > len) n = len;
  memcpy(dst, f->out + f->outpos, (size_t)n);
  f->outpos += n;
  return n;
}

int32_t jc_inflater_stream_read(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return jc_inflater_stream_read_into(o, (uint8_t *)a->data + off, len);
}

int32_t jc_inflater_stream_read1(int64_t o) {
  jc_inflate *f = inflate_of(o);
  inflate_ensure(f);
  if (f->outpos >= f->outlen) return (f->done || f->err) ? -1 : 0;
  return f->out[f->outpos++];
}

void jc_inflater_stream_close(int64_t o) {
  jc_inflate *f = inflate_of(o);
  if (f == NULL) return;
  f->outpos = f->outlen;
  f->done = 1;
}

/* ------------------------------- GZIPOutputStream / DeflaterOutputStream */

static void throw_io_msg(const char *msg) {
  jc_class *k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

typedef struct jc_zout {
  int64_t out;
  int32_t isGzip;
  int32_t syncFlush;
  int32_t level;
  int32_t strategy;
  int32_t nowrap;
  int32_t finished;
  int32_t headerWritten;
  int32_t anyPart;
  uint8_t *dict;
  int32_t dictlen;
  uint8_t *buf;
  int32_t len;
  int32_t cap;
  uint32_t crc;
  uint32_t adlerA;
  uint32_t adlerB;
  uint32_t totalIn;
} jc_zout;

static jc_zout *zout_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_zout *z = *(jc_zout **)((char *)(intptr_t)o + 8);
  if (z == NULL) jc_throw_null();
  return z;
}

static uint32_t crc_update_value(uint32_t crc, const uint8_t *p, int32_t n) {
  crc_init();
  uint32_t c = crc ^ 0xFFFFFFFFu;
  for (int32_t i = 0; i < n; i++) c = g_crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

static void zout_append(jc_zout *z, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  if (z->len + n > z->cap) {
    int32_t cap = z->cap ? z->cap : 512;
    while (z->len + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->len > 0) memcpy(grown, z->buf, (size_t)z->len);
    z->buf = grown;
    z->cap = cap;
  }
  memcpy(z->buf + z->len, p, (size_t)n);
  z->len += n;
}

static void zout_ensure_header(jc_zout *z) {
  if (z->headerWritten) return;
  if (z->isGzip) {
    uint8_t hdr[10] = {0x1f, 0x8b, 0x08, 0x00, 0, 0, 0, 0, 0x00, 0x00};
    jc_stream_write_bytes(z->out, hdr, 10);
  } else if (!z->nowrap) {
    int32_t n = 0;
    uint8_t *h = jc_deflate_header(z->level, z->dict, z->dictlen, 0, &n);
    if (n > 0) jc_stream_write_bytes(z->out, h, n);
  }
  z->headerWritten = 1;
}

static void zout_emit_part(jc_zout *z, int32_t final) {
  zout_ensure_header(z);
  const uint8_t *dict = z->anyPart ? NULL : z->dict;
  int32_t dictlen = z->anyPart ? 0 : z->dictlen;
  int32_t n = 0;
  uint8_t *part = jc_deflate_part(z->buf, z->len, dict, dictlen,
                                  z->level, z->strategy, final, &n);
  if (n > 0) jc_stream_write_bytes(z->out, part, n);
  z->len = 0;
  z->anyPart = 1;
  if (final) {
    if (z->isGzip) {
      uint32_t crc = z->crc;
      uint32_t isize = z->totalIn;
      uint8_t tail[8] = {
          (uint8_t)(crc & 0xFF), (uint8_t)((crc >> 8) & 0xFF),
          (uint8_t)((crc >> 16) & 0xFF), (uint8_t)((crc >> 24) & 0xFF),
          (uint8_t)(isize & 0xFF), (uint8_t)((isize >> 8) & 0xFF),
          (uint8_t)((isize >> 16) & 0xFF), (uint8_t)((isize >> 24) & 0xFF)};
      jc_stream_write_bytes(z->out, tail, 8);
    } else if (!z->nowrap) {
      uint32_t ad = (z->adlerB << 16) | z->adlerA;
      uint8_t tail[4] = {(uint8_t)(ad >> 24), (uint8_t)(ad >> 16),
                         (uint8_t)(ad >> 8), (uint8_t)ad};
      jc_stream_write_bytes(z->out, tail, 4);
    }
  }
}

static void zout_init_fields(jc_zout *z, int64_t out, int32_t isGzip,
                             int32_t level, int32_t strategy, int32_t nowrap,
                             int32_t sync, const uint8_t *dict, int32_t dictlen) {
  memset(z, 0, sizeof *z);
  z->out = out;
  z->isGzip = isGzip;
  z->syncFlush = sync;
  z->level = level < 0 ? 6 : level;
  z->strategy = strategy;
  z->nowrap = isGzip ? 1 : nowrap;
  z->adlerA = 1;
  if (dictlen > 0 && dict != NULL) {
    if (dictlen > 32768) {
      dict += dictlen - 32768;
      dictlen = 32768;
    }
    z->dict = (uint8_t *)GC_MALLOC((size_t)dictlen);
    memcpy(z->dict, dict, (size_t)dictlen);
    z->dictlen = dictlen;
  }
}

void jc_gzipout_init(int64_t o, int64_t out, int32_t size) {
  if (o == 0 || out == 0) jc_throw_null();
  (void)size;
  jc_zout *z = (jc_zout *)GC_MALLOC(sizeof(jc_zout));
  zout_init_fields(z, out, 1, 6, 0, 1, 0, NULL, 0);
  *(jc_zout **)((char *)(intptr_t)o + 8) = z;
}

void jc_gzipout_init_sync(int64_t o, int64_t out, int32_t size, int32_t sync) {
  if (o == 0 || out == 0) jc_throw_null();
  (void)size;
  jc_zout *z = (jc_zout *)GC_MALLOC(sizeof(jc_zout));
  zout_init_fields(z, out, 1, 6, 0, 1, sync, NULL, 0);
  *(jc_zout **)((char *)(intptr_t)o + 8) = z;
}

void jc_gzipout_init_bool(int64_t o, int64_t out, int32_t sync) {
  if (o == 0 || out == 0) jc_throw_null();
  jc_zout *z = (jc_zout *)GC_MALLOC(sizeof(jc_zout));
  zout_init_fields(z, out, 1, 6, 0, 1, sync, NULL, 0);
  *(jc_zout **)((char *)(intptr_t)o + 8) = z;
}

void jc_deflaterout_init(int64_t o, int64_t out, int32_t sync) {
  if (o == 0 || out == 0) jc_throw_null();
  jc_zout *z = (jc_zout *)GC_MALLOC(sizeof(jc_zout));
  zout_init_fields(z, out, 0, 6, 0, 0, sync, NULL, 0);
  *(jc_zout **)((char *)(intptr_t)o + 8) = z;
}

void jc_deflaterout_init_def(int64_t o, int64_t out, int64_t deflater, int32_t sync) {
  if (o == 0 || out == 0) jc_throw_null();
  int32_t level = 6, strategy = 0, nowrap = 0;
  uint8_t *dict = NULL;
  int32_t dictlen = 0;
  if (deflater != 0) {
    jc_deflate *d = deflate_of(deflater);
    level = d->level;
    strategy = d->strategy;
    nowrap = d->nowrap;
    dict = d->dict;
    dictlen = d->dictlen;
  }
  jc_zout *z = (jc_zout *)GC_MALLOC(sizeof(jc_zout));
  zout_init_fields(z, out, 0, level, strategy, nowrap, sync, dict, dictlen);
  *(jc_zout **)((char *)(intptr_t)o + 8) = z;
}

void jc_deflaterout_init_def_size(int64_t o, int64_t out, int64_t deflater,
                                  int32_t size, int32_t sync) {
  (void)size;
  jc_deflaterout_init_def(o, out, deflater, sync);
}

void jc_gzipout_set_level(int64_t o, int32_t level) {
  zout_of(o)->level = level < 0 ? 6 : level;
}

void jc_gzipout_write_bytes(int64_t o, const void *src, int32_t n) {
  jc_zout *z = zout_of(o);
  if (z->finished) throw_io_msg("write beyond end of stream");
  if (n <= 0) return;
  const uint8_t *p = (const uint8_t *)src;
  zout_append(z, p, n);
  if (z->isGzip) z->crc = crc_update_value(z->crc, p, n);
  uint32_t a = z->adlerA, b = z->adlerB;
  for (int32_t i = 0; i < n; i++) {
    a = (a + p[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  z->adlerA = a;
  z->adlerB = b;
  z->totalIn += (uint32_t)n;
}

void jc_gzipout_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_gzipout_write_bytes(o, (const uint8_t *)a->data + off, len);
}

void jc_gzipout_write1(int64_t o, int32_t b) {
  uint8_t v = (uint8_t)(b & 0xFF);
  jc_gzipout_write_bytes(o, &v, 1);
}

void jc_gzipout_finish(int64_t o) {
  jc_zout *z = zout_of(o);
  if (z->finished) return;
  zout_emit_part(z, 1);
  z->finished = 1;
}

void jc_gzipout_flush(int64_t o) {
  jc_zout *z = zout_of(o);
  if (!z->finished && z->syncFlush && z->len > 0) zout_emit_part(z, 0);
  if (!z->finished) jc_os_flush(z->out);
  else jc_os_flush(z->out);
}

void jc_gzipout_close(int64_t o) {
  jc_zout *z = zout_of(o);
  if (!z->finished) jc_gzipout_finish(o);
  jc_os_close(z->out);
}

/* ---------------------------------------------------- Checked streams */

static void checksum_update_obj(int64_t cks, const uint8_t *p, int32_t n) {
  if (cks == 0) jc_throw_null();
  if (n <= 0) return;
  jc_class *k = jc_class_of(cks);
  const char *name = k != NULL ? k->name : "";
  if (strcmp(name, "java/util/zip/CRC32") == 0) {
    crc_update_bytes(crc_slot(cks), p, n);
  } else if (strcmp(name, "java/util/zip/Adler32") == 0) {
    adler_update(adler_of(cks), p, n);
  }
}

typedef struct jc_checked {
  int64_t stream;
  int64_t checksum;
  int64_t count;
} jc_checked;

static jc_checked *checked_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_checked *c = *(jc_checked **)((char *)(intptr_t)o + 8);
  if (c == NULL) jc_throw_null();
  return c;
}

void jc_checked_in_init(int64_t o, int64_t in, int64_t checksum) {
  if (o == 0 || in == 0 || checksum == 0) jc_throw_null();
  jc_checked *c = (jc_checked *)GC_MALLOC(sizeof(jc_checked));
  c->stream = in;
  c->checksum = checksum;
  c->count = 0;
  *(jc_checked **)((char *)(intptr_t)o + 8) = c;
}

int32_t jc_checked_in_read_into(int64_t o, void *dst, int32_t n) {
  jc_checked *c = checked_of(o);
  if (n <= 0) return 0;
  int32_t got = jc_stream_read_bytes(c->stream, dst, n);
  if (got > 0) {
    checksum_update_obj(c->checksum, (const uint8_t *)dst, got);
    c->count += got;
  }
  return got;
}

int32_t jc_checked_in_read1(int64_t o) {
  jc_checked *c = checked_of(o);
  uint8_t b;
  int32_t got = jc_stream_read_bytes(c->stream, &b, 1);
  if (got <= 0) return -1;
  checksum_update_obj(c->checksum, &b, 1);
  c->count++;
  return b;
}

int32_t jc_checked_in_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return jc_checked_in_read_into(o, (uint8_t *)a->data + off, len);
}

int64_t jc_checked_in_skip(int64_t o, int64_t n) {
  if (n <= 0) return 0;
  jc_checked *c = checked_of(o);
  uint8_t buf[512];
  int64_t done = 0;
  while (done < n) {
    int32_t want = (int32_t)((n - done) > (int64_t)sizeof buf ? (int64_t)sizeof buf : (n - done));
    int32_t got = jc_stream_read_bytes(c->stream, buf, want);
    if (got <= 0) break;
    checksum_update_obj(c->checksum, buf, got);
    c->count += got;
    done += got;
  }
  return done;
}

int64_t jc_checked_in_getChecksum(int64_t o) { return checked_of(o)->checksum; }
int32_t jc_checked_in_available(int64_t o) { return jc_is_available(checked_of(o)->stream); }
void jc_checked_in_close(int64_t o) { jc_is_close(checked_of(o)->stream); }

void jc_checked_out_init(int64_t o, int64_t out, int64_t checksum) {
  if (o == 0 || out == 0 || checksum == 0) jc_throw_null();
  jc_checked *c = (jc_checked *)GC_MALLOC(sizeof(jc_checked));
  c->stream = out;
  c->checksum = checksum;
  c->count = 0;
  *(jc_checked **)((char *)(intptr_t)o + 8) = c;
}

void jc_checked_out_write_bytes(int64_t o, const void *src, int32_t n) {
  jc_checked *c = checked_of(o);
  if (n <= 0) return;
  checksum_update_obj(c->checksum, (const uint8_t *)src, n);
  c->count += n;
  jc_stream_write_bytes(c->stream, src, n);
}

void jc_checked_out_write1(int64_t o, int32_t b) {
  uint8_t v = (uint8_t)(b & 0xFF);
  jc_checked_out_write_bytes(o, &v, 1);
}

void jc_checked_out_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_checked_out_write_bytes(o, (const uint8_t *)a->data + off, len);
}

int64_t jc_checked_out_getChecksum(int64_t o) { return checked_of(o)->checksum; }
int64_t jc_checked_out_count(int64_t o) { return checked_of(o)->count; }
void jc_checked_out_flush(int64_t o) { jc_os_flush(checked_of(o)->stream); }
void jc_checked_out_close(int64_t o) { jc_os_close(checked_of(o)->stream); }

/* ------------------------------------------------------------ ZIP archives */

typedef struct zip_entry {
  int64_t name;
  uint64_t size;
  uint64_t csize;
  uint64_t crc;
  int32_t method;
  int32_t dir;
  int32_t encrypted;
  int32_t methodSet;
  int64_t localOff;
  uint8_t *packed;
  int64_t packedLen;
  uint8_t *plain;
  int32_t plainLen;
  int32_t plainPos;
  int64_t time;
  uint8_t *extra;
  int32_t extraLen;
  int64_t comment;
  int64_t attrs;
} zip_entry;

typedef struct jc_zipout {
  int64_t out;
  zip_entry **entries;
  int32_t count;
  int32_t cap;
  uint8_t *arc;
  int64_t arclen;
  int64_t arccap;
  int64_t dname;
  uint8_t *ddata;
  int32_t dlen;
  int32_t dcap;
  int32_t dmethod;
  int32_t inEntry;
  int32_t finished;
  int32_t method;
  int32_t level;
  int32_t isJar;
  int32_t manifestPending;
  int64_t manifest;
  int64_t dtime;
  uint8_t *comment;
  int32_t commentLen;
} jc_zipout;

typedef struct jc_zipin {
  uint8_t *arc;
  int32_t len;
  zip_entry **entries;
  int32_t count;
  int32_t next;
  int64_t manifest;
  int32_t manifestLoaded;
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

static void put64(uint8_t *p, uint64_t v) {
  for (int i = 0; i < 8; i++) p[i] = (uint8_t)((v >> (8 * i)) & 0xFF);
}

static uint32_t get16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

static uint32_t get32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t get64(const uint8_t *p) {
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v |= (uint64_t)p[i] << (8 * i);
  return v;
}

static void dos_time_from_ms(int64_t ms, uint16_t *outDate, uint16_t *outTime) {
  if (ms <= 0) {
    *outDate = 0;
    *outTime = 0;
    return;
  }
  time_t t = (time_t)(ms / 1000);
  struct tm tm;
  memset(&tm, 0, sizeof tm);
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  int32_t year = tm.tm_year + 1900;
  if (year < 1980) {
    *outDate = (uint16_t)((1 << 5) | 1);
    *outTime = 0;
    return;
  }
  if (year > 2107) year = 2107;
  *outDate = (uint16_t)(((year - 1980) << 9) | ((tm.tm_mon + 1) << 5) | tm.tm_mday);
  *outTime = (uint16_t)((tm.tm_hour << 11) | (tm.tm_min << 5) | (tm.tm_sec / 2));
}

static int64_t ms_from_dos_time(uint16_t date, uint16_t timev) {
  if (date == 0 && timev == 0) return 0;
  int32_t day = date & 31;
  int32_t mon = (date >> 5) & 15;
  int32_t year = 1980 + ((date >> 9) & 127);
  int32_t sec = (timev & 31) * 2;
  int32_t min = (timev >> 5) & 63;
  int32_t hour = (timev >> 11) & 31;
  struct tm tm;
  memset(&tm, 0, sizeof tm);
  tm.tm_year = year - 1900;
  tm.tm_mon = mon - 1;
  tm.tm_mday = day;
  tm.tm_hour = hour;
  tm.tm_min = min;
  tm.tm_sec = sec;
  tm.tm_isdst = -1;
  time_t t = mktime(&tm);
  if (t == (time_t)-1) return 0;
  return (int64_t)t * 1000;
}

static void throw_zip(const char *msg) {
  jc_class *k = jc_class_for_name("java/util/zip/ZipException");
  if (k == NULL) k = jc_class_for_name("java/io/IOException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

static zip_entry *zentry_of(int64_t o) {
  if (o == 0) jc_throw_null();
  zip_entry *e = *(zip_entry **)((char *)(intptr_t)o + 8);
  if (e == NULL) jc_throw_null();
  return e;
}

static int64_t zentry_wrap(zip_entry *e, const char *clsName) {
  jc_class *k = jc_class_for_name(clsName);
  if (k == NULL) k = jc_class_for_name("java/util/zip/ZipEntry");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(zip_entry **)((char *)o + 8) = e;
  return (int64_t)(intptr_t)o;
}

void jc_zent_init(int64_t o, int64_t name) {
  if (o == 0 || name == 0) jc_throw_null();
  zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
  memset(e, 0, sizeof *e);
  e->name = name;
  e->method = -1;
  e->time = -1;
  jc_string *s = (jc_string *)(intptr_t)name;
  e->dir = s->length > 0 && s->chars[s->length - 1] == '/' ? 1 : 0;
  *(zip_entry **)((char *)(intptr_t)o + 8) = e;
}

void jc_zent_init_copy(int64_t o, int64_t srcObj) {
  if (o == 0 || srcObj == 0) jc_throw_null();
  zip_entry *src = zentry_of(srcObj);
  zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
  *e = *src;
  *(zip_entry **)((char *)(intptr_t)o + 8) = e;
}

int64_t jc_zent_getName(int64_t o) { return zentry_of(o)->name; }
int64_t jc_zent_getSize(int64_t o) { return (int64_t)zentry_of(o)->size; }
int64_t jc_zent_getCompressedSize(int64_t o) { return (int64_t)zentry_of(o)->csize; }
int64_t jc_zent_getCrc(int64_t o) { return (int64_t)zentry_of(o)->crc; }
int32_t jc_zent_getMethod(int64_t o) { return zentry_of(o)->method; }
int32_t jc_zent_isDirectory(int64_t o) { return zentry_of(o)->dir; }
int64_t jc_zent_getTime(int64_t o) { return zentry_of(o)->time; }
void jc_zent_setTime(int64_t o, int64_t t) { zentry_of(o)->time = t; }
void jc_zent_setMethod(int64_t o, int32_t m) {
  zip_entry *e = zentry_of(o);
  e->method = m;
  e->methodSet = 1;
}
void jc_zent_setSize(int64_t o, int64_t s) { zentry_of(o)->size = (uint64_t)s; }
void jc_zent_setCompressedSize(int64_t o, int64_t s) { zentry_of(o)->csize = (uint64_t)s; }
void jc_zent_setCrc(int64_t o, int64_t c) { zentry_of(o)->crc = (uint64_t)c; }
void jc_zent_setComment(int64_t o, int64_t s) { zentry_of(o)->comment = s; }
int64_t jc_zent_getComment(int64_t o) { return zentry_of(o)->comment; }
void jc_zent_setExtra(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  zip_entry *e = zentry_of(o);
  e->extra = (uint8_t *)GC_MALLOC((size_t)(a->length > 0 ? a->length : 1));
  if (a->length > 0) memcpy(e->extra, a->data, (size_t)a->length);
  e->extraLen = a->length;
}
int64_t jc_zent_getExtra(int64_t o) {
  zip_entry *e = zentry_of(o);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), e->extraLen, 1);
  if (e->extraLen > 0) memcpy(a->data, e->extra, (size_t)e->extraLen);
  return (int64_t)(intptr_t)a;
}
int64_t jc_zent_getAttributes(int64_t o) {
  zip_entry *e = zentry_of(o);
  return e->attrs;
}
int64_t jc_zent_getCertificates(int64_t o) {
  (void)o;
  return 0;
}
int64_t jc_zent_getCodeSigners(int64_t o) {
  (void)o;
  return 0;
}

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

static void zipout_append(jc_zipout *z, const uint8_t *p, int64_t n) {
  if (n <= 0) return;
  if (z->arclen + n > z->arccap) {
    int64_t cap = z->arccap ? z->arccap : 4096;
    while (z->arclen + n > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->arclen > 0) memcpy(grown, z->arc, (size_t)z->arclen);
    z->arc = grown;
    z->arccap = cap;
  }
  memcpy(z->arc + z->arclen, p, (size_t)n);
  z->arclen += n;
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
  z->method = 8;
  z->level = -1;
  *(jc_zipout **)((char *)(intptr_t)o + 8) = z;
}

void jc_jarout_init(int64_t o, int64_t out, int64_t manifest) {
  jc_zipout_init(o, out);
  jc_zipout *z = zipout_of(o);
  z->isJar = 1;
  z->manifest = manifest;
  z->manifestPending = manifest != 0;
}

void jc_zipout_set_method(int64_t o, int32_t m) { zipout_of(o)->method = m; }
void jc_zipout_set_level(int64_t o, int32_t level) { zipout_of(o)->level = level; }
void jc_zipout_setComment(int64_t o, int64_t s) {
  jc_zipout *z = zipout_of(o);
  if (s == 0) {
    z->comment = NULL;
    z->commentLen = 0;
    return;
  }
  int32_t n = 0;
  uint8_t *b = str_bytes(s, &n);
  if (n > 0xFFFF) {
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "ZIP file comment too long");
  }
  z->comment = b;
  z->commentLen = n;
}

static void zipout_put_data_entry(jc_zipout *z, int64_t name, const uint8_t *data,
                                  int32_t len, int32_t method);

/* Manifest helpers live in jc_jar.c. */
uint8_t *jc_manifest_to_bytes(int64_t manifest, int32_t *outLen);
int64_t jc_manifest_new_bytes(const uint8_t *p, int32_t n);

static void jarout_write_manifest(jc_zipout *z) {
  if (!z->isJar || !z->manifestPending) return;
  z->manifestPending = 0;
  int32_t mlen = 0;
  uint8_t *mb = NULL;
  if (z->manifest != 0) mb = jc_manifest_to_bytes(z->manifest, &mlen);
  int64_t name = (int64_t)(intptr_t)jc_string_from_utf8("META-INF/MANIFEST.MF", 20);
  zipout_put_data_entry(z, name, mb, mlen, 8);
}

static void zipout_close_entry(jc_zipout *z) {
  if (!z->inEntry) return;
  z->inEntry = 0;
  int32_t nameLen = 0;
  uint8_t *nb = str_bytes(z->dname, &nameLen);
  uint32_t crc = crc_of(z->ddata, z->dlen);
  uint64_t off = (uint64_t)z->arclen;
  int32_t method = z->dmethod;
  uint8_t *packed = z->ddata;
  int64_t csize = z->dlen;
  uint8_t *temp = NULL;
  if (method == 8) {
    int32_t clen = 0;
    int32_t lvl = z->level < 0 ? 6 : z->level;
    temp = jc_deflate_data(z->ddata, z->dlen, NULL, 0, lvl, 0, 1, &clen);
    packed = temp;
    csize = clen;
  } else {
    method = 0;
  }
  uint64_t usize = (uint64_t)z->dlen;
  int32_t needZip64 = (usize > 0xFFFFFFFFull || (uint64_t)csize > 0xFFFFFFFFull);
  uint8_t extra[20];
  int32_t extraLen = 0;
  if (needZip64) {
    put16(extra, 0x0001);
    put16(extra + 2, 16);
    put64(extra + 4, usize);
    put64(extra + 12, (uint64_t)csize);
    extraLen = 20;
  }
  uint16_t dosDate = 0, dosTime = 0;
  dos_time_from_ms(z->dtime, &dosDate, &dosTime);
  uint8_t hdr[30];
  put32(hdr, 0x04034b50u);
  put16(hdr + 4, needZip64 ? 45 : 20);
  put16(hdr + 6, 0);
  put16(hdr + 8, (uint32_t)method);
  put16(hdr + 10, (uint32_t)dosTime);
  put16(hdr + 12, (uint32_t)dosDate);
  put32(hdr + 14, crc);
  put32(hdr + 18, needZip64 ? 0xFFFFFFFFu : (uint32_t)csize);
  put32(hdr + 22, needZip64 ? 0xFFFFFFFFu : (uint32_t)usize);
  put16(hdr + 26, (uint32_t)nameLen);
  put16(hdr + 28, (uint32_t)extraLen);
  zipout_append(z, hdr, 30);
  zipout_append(z, nb, nameLen);
  if (extraLen) zipout_append(z, extra, extraLen);
  zipout_append(z, packed, csize);

  zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
  memset(e, 0, sizeof *e);
  e->name = z->dname;
  e->size = usize;
  e->csize = (uint64_t)csize;
  e->crc = crc;
  e->method = method;
  e->dir = nameLen > 0 && nb[nameLen - 1] == '/' ? 1 : 0;
  e->localOff = (int64_t)off;
  e->time = z->dtime;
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

static void zipout_put_data_entry(jc_zipout *z, int64_t name, const uint8_t *data,
                                  int32_t len, int32_t method) {
  zipout_close_entry(z);
  z->dname = name;
  z->dmethod = method;
  z->dlen = 0;
  if (len > 0) {
    if (len > z->dcap) {
      z->ddata = (uint8_t *)GC_MALLOC((size_t)len);
      z->dcap = len;
    }
    memcpy(z->ddata, data, (size_t)len);
    z->dlen = len;
  }
  z->inEntry = 1;
}

void jc_zipout_putNextEntry(int64_t o, int64_t entryObj) {
  jc_zipout *z = zipout_of(o);
  zip_entry *e = zentry_of(entryObj);
  jarout_write_manifest(z);
  zipout_close_entry(z);
  z->dname = e->name;
  z->dlen = 0;
  z->dtime = e->time;
  int32_t method = e->methodSet ? e->method : (e->method >= 0 ? e->method : z->method);
  if (e->dir && method < 0) method = 0;
  z->dmethod = method;
  z->inEntry = 1;
}

void jc_jarout_putNextEntry(int64_t o, int64_t entryObj) {
  jc_zipout_putNextEntry(o, entryObj);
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

void jc_zipout_write_bytes(int64_t o, const void *src, int32_t len) {
  jc_zipout *z = zipout_of(o);
  if (!z->inEntry || len <= 0) return;
  if (z->dlen + len > z->dcap) {
    int32_t cap = z->dcap ? z->dcap : 256;
    while (z->dlen + len > cap) cap *= 2;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (z->dlen > 0) memcpy(grown, z->ddata, (size_t)z->dlen);
    z->ddata = grown;
    z->dcap = cap;
  }
  memcpy(z->ddata + z->dlen, src, (size_t)len);
  z->dlen += len;
}

void jc_zipout_write_raw(int64_t o, const uint8_t *p, int32_t n) {
  jc_zipout_write_bytes(o, p, n);
}

void jc_zipout_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_zipout_write_bytes(o, (const uint8_t *)a->data + off, len);
}

void jc_zipout_closeEntry(int64_t o) { zipout_close_entry(zipout_of(o)); }

void jc_zipout_finish(int64_t o) {
  jc_zipout *z = zipout_of(o);
  if (z->finished) return;
  jarout_write_manifest(z);
  zipout_close_entry(z);
  uint64_t cdStart = (uint64_t)z->arclen;
  for (int32_t i = 0; i < z->count; i++) {
    zip_entry *e = z->entries[i];
    int32_t nameLen = 0;
    uint8_t *nb = str_bytes(e->name, &nameLen);
    int32_t needUsize = e->size > 0xFFFFFFFFull;
    int32_t needCsize = e->csize > 0xFFFFFFFFull;
    int32_t needOff = (uint64_t)e->localOff > 0xFFFFFFFFull;
    int32_t z64 = needUsize || needCsize || needOff;
    uint8_t extra[40];
    int32_t extraLen = 0;
    if (z64) {
      int32_t count = (needUsize ? 1 : 0) + (needCsize ? 1 : 0) + (needOff ? 1 : 0);
      put16(extra, 0x0001);
      put16(extra + 2, (uint32_t)(count * 8));
      int32_t at = 4;
      if (needUsize) {
        put64(extra + at, e->size);
        at += 8;
      }
      if (needCsize) {
        put64(extra + at, e->csize);
        at += 8;
      }
      if (needOff) {
        put64(extra + at, (uint64_t)e->localOff);
        at += 8;
      }
      extraLen = at;
    }
    int32_t commentLen = 0;
    uint8_t *cb = NULL;
    if (e->comment != 0) cb = str_bytes(e->comment, &commentLen);
    uint16_t edosDate = 0, edosTime = 0;
    dos_time_from_ms(e->time, &edosDate, &edosTime);
    uint8_t c[46];
    put32(c, 0x02014b50u);
    put16(c + 4, z64 ? 45 : 20);
    put16(c + 6, z64 ? 45 : 20);
    put16(c + 8, 0);
    put16(c + 10, (uint32_t)e->method);
    put16(c + 12, (uint32_t)edosTime);
    put16(c + 14, (uint32_t)edosDate);
    put32(c + 16, (uint32_t)e->crc);
    put32(c + 20, needCsize ? 0xFFFFFFFFu : (uint32_t)e->csize);
    put32(c + 24, needUsize ? 0xFFFFFFFFu : (uint32_t)e->size);
    put16(c + 28, (uint32_t)nameLen);
    put16(c + 30, (uint32_t)extraLen);
    put16(c + 32, (uint32_t)commentLen);
    put16(c + 34, 0);
    put16(c + 36, 0);
    put32(c + 38, 0);
    put32(c + 42, needOff ? 0xFFFFFFFFu : (uint32_t)e->localOff);
    zipout_append(z, c, 46);
    zipout_append(z, nb, nameLen);
    if (extraLen) zipout_append(z, extra, extraLen);
    if (commentLen) zipout_append(z, cb, commentLen);
  }
  uint64_t cdSize = (uint64_t)z->arclen - cdStart;
  int32_t needZip64 = z->count > 0xFFFF || cdSize > 0xFFFFFFFFull || cdStart > 0xFFFFFFFFull;
  if (needZip64) {
    uint64_t z64off = (uint64_t)z->arclen;
    uint8_t ze[56];
    put32(ze, 0x06064b50u);
    put64(ze + 4, 44);
    put16(ze + 12, 45);
    put16(ze + 14, 45);
    put32(ze + 16, 0);
    put32(ze + 20, 0);
    put64(ze + 24, (uint64_t)z->count);
    put64(ze + 32, (uint64_t)z->count);
    put64(ze + 40, cdSize);
    put64(ze + 48, cdStart);
    zipout_append(z, ze, 56);
    uint8_t loc[20];
    put32(loc, 0x07064b50u);
    put32(loc + 4, 0);
    put64(loc + 8, z64off);
    put32(loc + 16, 1);
    zipout_append(z, loc, 20);
  }
  uint8_t eocd[22];
  put32(eocd, 0x06054b50u);
  put16(eocd + 4, 0);
  put16(eocd + 6, 0);
  put16(eocd + 8, z->count > 0xFFFF ? 0xFFFF : (uint32_t)z->count);
  put16(eocd + 10, z->count > 0xFFFF ? 0xFFFF : (uint32_t)z->count);
  put32(eocd + 12, cdSize > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)cdSize);
  put32(eocd + 16, cdStart > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)cdStart);
  put16(eocd + 20, z->commentLen > 0 ? (uint32_t)z->commentLen : 0);
  zipout_append(z, eocd, 22);
  if (z->commentLen > 0) zipout_append(z, z->comment, z->commentLen);
  jc_stream_write_bytes(z->out, z->arc, (int32_t)z->arclen);
  z->finished = 1;
}

void jc_zipout_close(int64_t o) {
  jc_zipout *z = zipout_of(o);
  jc_zipout_finish(o);
  jc_os_close(z->out);
}
void jc_jarout_close(int64_t o) { jc_zipout_close(o); }
void jc_zipout_flush(int64_t o) { (void)o; }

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
  int32_t min = len - 22 - 65535;
  if (min < 0) min = 0;
  for (int32_t i = len - 22; i >= min; i--) {
    if (arc[i] == 0x50 && arc[i + 1] == 0x4b && arc[i + 2] == 5 && arc[i + 3] == 6) {
      eocd = i;
      break;
    }
  }
  if (eocd < 0) return;
  uint64_t count = get16(arc + eocd + 10);
  uint64_t cdOff = get32(arc + eocd + 16);
  if (eocd >= 20 && get32(arc + eocd - 20) == 0x07064b50u) {
    uint64_t z64off = get64(arc + eocd - 12);
    if (z64off + 56 <= (uint64_t)len && get32(arc + z64off) == 0x06064b50u) {
      count = get64(arc + z64off + 32);
      cdOff = get64(arc + z64off + 48);
    }
  } else if (count == 0xFFFF || cdOff == 0xFFFFFFFFull) {
    /* Try scanning for the ZIP64 locator anywhere in the tail. */
    for (int32_t i = eocd - 20; i >= 0 && i >= eocd - 64; i--) {
      if (get32(arc + i) == 0x07064b50u) {
        uint64_t z64off = get64(arc + i + 8);
        if (z64off + 56 <= (uint64_t)len && get32(arc + z64off) == 0x06064b50u) {
          count = get64(arc + z64off + 32);
          cdOff = get64(arc + z64off + 48);
          break;
        }
      }
    }
  }
  if (cdOff >= (uint64_t)len) return;
  uint64_t maxCount = ((uint64_t)len - cdOff) / 46 + 1;
  if (count > maxCount) count = maxCount;
  int32_t icount = (int32_t)count;
  zip_entry **entries = (zip_entry **)GC_MALLOC(sizeof(zip_entry *) * (size_t)(icount > 0 ? icount : 1));
  uint64_t pos = cdOff;
  int32_t parsed = 0;
  for (int32_t i = 0; i < icount && pos + 46 <= (uint64_t)len; i++) {
    if (get32(arc + pos) != 0x02014b50u) break;
    int32_t flags = (int32_t)get16(arc + pos + 8);
    int32_t method = (int32_t)get16(arc + pos + 10);
    uint16_t ctime = (uint16_t)get16(arc + pos + 12);
    uint16_t cdate = (uint16_t)get16(arc + pos + 14);
    int64_t crc = (int64_t)get32(arc + pos + 16);
    uint64_t csize = get32(arc + pos + 20);
    uint64_t usize = get32(arc + pos + 24);
    int32_t nameLen = (int32_t)get16(arc + pos + 28);
    int32_t extraLen = (int32_t)get16(arc + pos + 30);
    int32_t commentLen = (int32_t)get16(arc + pos + 32);
    uint64_t localOff = get32(arc + pos + 42);
    if (pos + 46 + (uint64_t)nameLen > (uint64_t)len) break;
    int32_t needUsize = usize == 0xFFFFFFFFull;
    int32_t needCsize = csize == 0xFFFFFFFFull;
    int32_t needOff = localOff == 0xFFFFFFFFull;
    if (needUsize || needCsize || needOff) {
      uint64_t ep = pos + 46 + nameLen;
      uint64_t ee = ep + extraLen;
      if (ee > (uint64_t)len) ee = len;
      while (ep + 4 <= ee) {
        uint32_t id = get16(arc + ep);
        uint32_t sz = get16(arc + ep + 2);
        ep += 4;
        if (ep + sz > ee) break;
        if (id == 0x0001) {
          uint64_t p = ep;
          if (needUsize && p + 8 <= ep + sz) {
            usize = get64(arc + p);
            p += 8;
          }
          if (needCsize && p + 8 <= ep + sz) {
            csize = get64(arc + p);
            p += 8;
          }
          if (needOff && p + 8 <= ep + sz) {
            localOff = get64(arc + p);
            p += 8;
          }
        }
        ep += sz;
      }
    }
    zip_entry *e = (zip_entry *)GC_MALLOC(sizeof(zip_entry));
    memset(e, 0, sizeof *e);
    e->name = str_utf8(arc + pos + 46, nameLen);
    e->method = method;
    e->crc = (uint64_t)crc;
    e->csize = csize;
    e->size = usize;
    e->encrypted = (flags & 1) || (flags & 0x40) ? 1 : 0;
    e->dir = nameLen > 0 && arc[pos + 46 + nameLen - 1] == '/' ? 1 : 0;
    e->localOff = (int64_t)localOff;
    e->time = ms_from_dos_time(cdate, ctime);
    if (extraLen > 0 && pos + 46 + nameLen + extraLen <= (uint64_t)len) {
      e->extra = (uint8_t *)GC_MALLOC((size_t)extraLen);
      memcpy(e->extra, arc + pos + 46 + nameLen, (size_t)extraLen);
      e->extraLen = extraLen;
    }
    if (commentLen > 0 && pos + 46 + nameLen + extraLen + commentLen <= (uint64_t)len) {
      e->comment = str_utf8(arc + pos + 46 + nameLen + extraLen, commentLen);
    }
    if (localOff + 30 <= (uint64_t)len && get32(arc + localOff) == 0x04034b50u) {
      int32_t lflags = (int32_t)get16(arc + localOff + 6);
      if (lflags & 1) e->encrypted = 1;
      int32_t ln = (int32_t)get16(arc + localOff + 26);
      int32_t le = (int32_t)get16(arc + localOff + 28);
      uint64_t dataOff = localOff + 30 + (uint64_t)ln + (uint64_t)le;
      if (dataOff <= (uint64_t)len && csize <= (uint64_t)len - dataOff) {
        e->packed = arc + dataOff;
        e->packedLen = (int64_t)csize;
      }
    }
    entries[i] = e;
    parsed++;
    pos += 46 + (uint64_t)nameLen + (uint64_t)extraLen + (uint64_t)commentLen;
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

int64_t jc_jarin_init(int64_t o, int64_t stream, int32_t verify) {
  (void)verify;
  return jc_zipin_init(o, stream);
}

static void zip_entry_unpack(zip_entry *e) {
  if (e->plain != NULL || e->packed == NULL) {
    if (e->encrypted) throw_zip("encrypted ZIP entry not supported");
    return;
  }
  if (e->encrypted) throw_zip("encrypted ZIP entry not supported");
  if (e->method == 0) {
    e->plain = e->packed;
    e->plainLen = (int32_t)e->packedLen;
    return;
  }
  if (e->method != 8) throw_zip("unsupported compression method");
  jc_inflate *f = (jc_inflate *)GC_MALLOC(sizeof(jc_inflate));
  memset(f, 0, sizeof *f);
  f->in = e->packed;
  f->inlen = (int32_t)e->packedLen;
  f->raw = 1;
  inflate_run(f);
  if (f->err || f->starved || !f->done) throw_zip("invalid compressed entry");
  e->plain = f->out;
  e->plainLen = f->outlen;
}

static int32_t zipin_is_jar(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/util/jar/JarInputStream") == 0;
}

int64_t jc_zipin_getNextEntry(int64_t o) {
  jc_zipin *z = zipin_of(o);
  if (z->next >= z->count) return 0;
  zip_entry *e = z->entries[z->next++];
  zip_entry_unpack(e);
  e->plainPos = 0;
  return zentry_wrap(e, zipin_is_jar(o) ? "java/util/jar/JarEntry" : "java/util/zip/ZipEntry");
}

static int32_t entry_is_manifest(zip_entry *e) {
  if (!e || !e->name) return 0;
  jc_string *s = (jc_string *)(intptr_t)e->name;
  if (s->length != 20) return 0;
  const char *want = "META-INF/MANIFEST.MF";
  for (int32_t j = 0; j < s->length; j++) {
    uint32_t c = s->chars[j];
    char lc = (char)((c >= 'a' && c <= 'z') ? c - 32 : c);
    char wl = (want[j] >= 'a' && want[j] <= 'z') ? (char)(want[j] - 32) : want[j];
    if (lc != wl) return 0;
  }
  return 1;
}

static zip_entry *zip_find_manifest(zip_entry **entries, int32_t count) {
  for (int32_t i = 0; i < count; i++) {
    if (entry_is_manifest(entries[i])) return entries[i];
  }
  return NULL;
}

static int64_t zip_load_manifest(zip_entry **entries, int32_t count,
                                 int64_t *cache, int32_t *loaded) {
  if (*loaded) return *cache;
  *loaded = 1;
  zip_entry *me = zip_find_manifest(entries, count);
  if (!me) {
    *cache = 0;
    return 0;
  }
  zip_entry_unpack(me);
  *cache = jc_manifest_new_bytes(me->plain, me->plainLen);
  return *cache;
}

static void zip_entry_attach_attrs(zip_entry *e, int64_t manifest) {
  if (!e) return;
  e->attrs = manifest ? jc_manifest_getAttributes(manifest, e->name) : 0;
}

int64_t jc_jarin_getNextEntry(int64_t o) {
  jc_zipin *z = zipin_of(o);
  while (z->next < z->count) {
    zip_entry *e = z->entries[z->next++];
    if (entry_is_manifest(e)) continue;
    zip_entry_unpack(e);
    e->plainPos = 0;
    int64_t manifest = zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded);
    zip_entry_attach_attrs(e, manifest);
    return zentry_wrap(e, "java/util/jar/JarEntry");
  }
  return 0;
}

static int32_t zipin_read_into(jc_zipin *z, void *dst, int32_t len) {
  if (z->next == 0 || z->next > z->count) return -1;
  zip_entry *e = z->entries[z->next - 1];
  if (e->plain == NULL) return -1;
  int32_t avail = e->plainLen - e->plainPos;
  if (avail <= 0) return -1;
  int32_t n = avail < len ? avail : len;
  memcpy(dst, e->plain + e->plainPos, (size_t)n);
  e->plainPos += n;
  return n;
}

int32_t jc_zipin_read_into(int64_t o, void *dst, int32_t len) {
  return zipin_read_into(zipin_of(o), dst, len);
}

int32_t jc_zipin_read1(int64_t o) {
  jc_zipin *z = zipin_of(o);
  if (z->next == 0 || z->next > z->count) return -1;
  zip_entry *e = z->entries[z->next - 1];
  if (e->plain == NULL || e->plainPos >= e->plainLen) return -1;
  return e->plain[e->plainPos++];
}

int32_t jc_zipin_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return zipin_read_into(zipin_of(o), (uint8_t *)a->data + off, len);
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

/* ----------------------------------------------------- JarInputStream extras */

int64_t jc_jarin_getManifest(int64_t o) {
  jc_zipin *z = zipin_of(o);
  return zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded);
}

/* ------------------------------------------------------------ ZipFile */

typedef struct jc_zipfile {
  uint8_t *arc;
  int32_t len;
  zip_entry **entries;
  int32_t count;
  int64_t name;
  int32_t isJar;
  int64_t manifest;
  int32_t manifestLoaded;
  int64_t comment;
  int32_t deleteOnClose;
} jc_zipfile;

static jc_zipfile *zipfile_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_zipfile *z = *(jc_zipfile **)((char *)(intptr_t)o + 8);
  if (z == NULL) jc_throw_null();
  return z;
}

static uint8_t *read_file_bytes(const char *path, int32_t *outLen) {
  FILE *f = jc_sys_fopen(path, "rb");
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
      if (len > 0) memcpy(grown, buf, (size_t)len);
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

#define ZIP_OPEN_READ 1
#define ZIP_OPEN_DELETE 4

static void zipfile_validate_mode(int32_t mode) {
  if (mode != ZIP_OPEN_READ && mode != (ZIP_OPEN_READ | ZIP_OPEN_DELETE)) {
    char msg[64];
    snprintf(msg, sizeof msg, "Illegal mode: 0x%x", (unsigned)mode);
    jc_class *k = jc_class_for_name("java/lang/IllegalArgumentException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, msg);
  }
}

static void zipfile_open(int64_t o, int64_t nameStr, int32_t isJar, int32_t mode) {
  zipfile_validate_mode(mode);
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
  z->isJar = isJar;
  z->deleteOnClose = (mode & ZIP_OPEN_DELETE) ? 1 : 0;
  zip_parse(&z->entries, &z->count, z->arc, z->len);
  *(jc_zipfile **)((char *)(intptr_t)o + 8) = z;
  for (int32_t i = 0; i < z->count; i++) {
    if (z->entries[i]->encrypted) throw_zip("invalid CEN header (encrypted entry)");
  }
  if (z->len >= 22) {
    int32_t min = z->len - 22 - 65535;
    if (min < 0) min = 0;
    for (int32_t i = z->len - 22; i >= min; i--) {
      if (z->arc[i] == 0x50 && z->arc[i + 1] == 0x4b &&
          z->arc[i + 2] == 5 && z->arc[i + 3] == 6) {
        int32_t clen = (int32_t)get16(z->arc + i + 20);
        if (clen > 0 && i + 22 + clen <= z->len)
          z->comment = str_utf8(z->arc + i + 22, clen);
        break;
      }
    }
  }
}

void jc_zipfile_init(int64_t o, int64_t name) { zipfile_open(o, name, 0, ZIP_OPEN_READ); }
void jc_jarfile_init(int64_t o, int64_t name) { zipfile_open(o, name, 1, ZIP_OPEN_READ); }
void jc_zipfile_init_name_cs(int64_t o, int64_t name, int64_t cs) { (void)cs; zipfile_open(o, name, 0, ZIP_OPEN_READ); }
void jc_jarfile_init_name_cs(int64_t o, int64_t name, int64_t cs) { (void)cs; zipfile_open(o, name, 1, ZIP_OPEN_READ); }
void jc_zipfile_init_name_mode(int64_t o, int64_t name, int32_t mode) { zipfile_open(o, name, 0, mode); }
void jc_jarfile_init_name_flag(int64_t o, int64_t name, int32_t verify) { (void)verify; zipfile_open(o, name, 1, ZIP_OPEN_READ); }

static void zipfile_init_file_impl(int64_t o, int64_t file, int32_t isJar, int32_t mode) {
  zipfile_validate_mode(mode);
  if (file == 0) jc_throw_null();
  if (jc_file_isDirectory(file)) {
    jc_class *k = jc_class_for_name("java/io/FileNotFoundException");
    jc_throw_class(k, "is a directory");
  }
  zipfile_open(o, jc_file_getPath(file), isJar, mode);
}

void jc_zipfile_init_file(int64_t o, int64_t file) { zipfile_init_file_impl(o, file, 0, ZIP_OPEN_READ); }
void jc_jarfile_init_file(int64_t o, int64_t file) { zipfile_init_file_impl(o, file, 1, ZIP_OPEN_READ); }
void jc_zipfile_init_file_mode(int64_t o, int64_t file, int32_t mode) { zipfile_init_file_impl(o, file, 0, mode); }
void jc_zipfile_init_file_mode_cs(int64_t o, int64_t file, int32_t mode, int64_t cs) { (void)cs; zipfile_init_file_impl(o, file, 0, mode); }
void jc_zipfile_init_file_cs(int64_t o, int64_t file, int64_t cs) { (void)cs; zipfile_init_file_impl(o, file, 0, ZIP_OPEN_READ); }
void jc_jarfile_init_file_flag(int64_t o, int64_t file, int32_t verify) { (void)verify; zipfile_init_file_impl(o, file, 1, ZIP_OPEN_READ); }
void jc_jarfile_init_file_flag_mode(int64_t o, int64_t file, int32_t verify, int32_t mode) { (void)verify; zipfile_init_file_impl(o, file, 1, mode); }
int64_t jc_zipfile_getComment(int64_t o) { return zipfile_of(o)->comment; }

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
  int64_t manifest = zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded);
  for (int32_t i = 0; i < z->count; i++) {
    if (jc_str_equals(z->entries[i]->name, nameStr)) {
      zip_entry_attach_attrs(z->entries[i], manifest);
      jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/jar/JarEntry"));
      *(zip_entry **)((char *)o + 8) = z->entries[i];
      return (int64_t)(intptr_t)o;
    }
  }
  return 0;
}

int32_t jc_zip_find_entry_prefix(int64_t pathStr, const char *prefix, int32_t skip, int64_t *outName) {
  if (pathStr == 0 || prefix == NULL || outName == NULL) return 0;
  char *path = zip_to_utf8(pathStr);
  if (path == NULL) return 0;
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) return 0;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0) { fclose(f); return 0; }
  uint8_t *arc = (uint8_t *)malloc((size_t)sz);
  if (arc == NULL) { fclose(f); return 0; }
  size_t got = fread(arc, 1, (size_t)sz, f);
  fclose(f);
  if ((long)got != sz) { free(arc); return 0; }
  zip_entry **entries = NULL;
  int32_t count = 0;
  zip_parse(&entries, &count, arc, (int32_t)sz);
  int32_t found = 0;
  size_t plen = strlen(prefix);
  for (int32_t i = 0; i < count; i++) {
    if (entries[i]->dir || entries[i]->name == 0) continue;
    jc_string *s = (jc_string *)(intptr_t)entries[i]->name;
    if ((size_t)s->length < plen) continue;
    int32_t ok = 1;
    for (size_t j = 0; j < plen; j++) {
      if ((uint32_t)s->chars[j] != (uint32_t)(unsigned char)prefix[j]) { ok = 0; break; }
    }
    if (!ok) continue;
    if (skip > 0) { skip--; continue; }
    *outName = entries[i]->name;
    found = 1;
    break;
  }
  free(arc);
  return found;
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
  int64_t manifest = z->isJar ? zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded) : 0;
  for (int32_t i = 0; i < z->count; i++) {
    if (jc_str_equals(z->entries[i]->name, name)) {
      if (z->isJar) zip_entry_attach_attrs(z->entries[i], manifest);
      return zentry_wrap(z->entries[i], z->isJar ? "java/util/jar/JarEntry" : "java/util/zip/ZipEntry");
    }
  }
  return 0;
}

int64_t jc_jarfile_getJarEntry(int64_t o, int64_t name) {
  jc_zipfile *z = zipfile_of(o);
  if (name == 0) return 0;
  int64_t manifest = zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded);
  for (int32_t i = 0; i < z->count; i++) {
    if (jc_str_equals(z->entries[i]->name, name)) {
      zip_entry_attach_attrs(z->entries[i], manifest);
      return zentry_wrap(z->entries[i], "java/util/jar/JarEntry");
    }
  }
  return 0;
}

int64_t jc_zipfile_getInputStream(int64_t o, int64_t entryObj) {
  (void)o;
  zip_entry *e = zentry_of(entryObj);
  zip_entry_unpack(e);
  if (e->plain == NULL) throw_zip("cannot read zip entry");
  return jc_input_stream_bytes(e->plain, e->plainLen);
}

int64_t jc_jarfile_getManifest(int64_t o) {
  jc_zipfile *z = zipfile_of(o);
  return zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded);
}

int64_t jc_zipfile_entries(int64_t o) {
  jc_zipfile *z = zipfile_of(o);
  int64_t manifest = z->isJar ? zip_load_manifest(z->entries, z->count, &z->manifest, &z->manifestLoaded) : 0;
  jc_object *enumObj = (jc_object *)jc_alloc(jc_class_for_name("jc/EntryEnum"));
  jc_object *list = (jc_object *)jc_alloc(jc_class_for_name("java/util/ArrayList"));
  int64_t listId = (int64_t)(intptr_t)list;
  jc_list_init(listId);
  for (int32_t i = 0; i < z->count; i++) {
    if (z->isJar) zip_entry_attach_attrs(z->entries[i], manifest);
    jc_list_add(listId, zentry_wrap(z->entries[i], z->isJar ? "java/util/jar/JarEntry" : "java/util/zip/ZipEntry"));
  }
  *(int64_t *)((char *)enumObj + 8) = listId;
  *(int32_t *)((char *)enumObj + 16) = 0;
  return (int64_t)(intptr_t)enumObj;
}

static void *enum_custom_method(int64_t o, const char *name) {
  if (o == 0) return NULL;
  jc_class *k = jc_class_of(o);
  if (k == NULL || k->name == NULL || strcmp(k->name, "jc/EntryEnum") == 0 ||
      strcmp(k->name, "jc/CollectionEnum") == 0) return NULL;
  jc_class *iface = jc_class_for_name("java/util/Enumeration");
  void *fn = iface != NULL ? jc_itab_lookup_opt(k, iface, name,
      strcmp(name, "hasMoreElements") == 0 ? "()Z" : "()Ljava/lang/Object;") : NULL;
  if (fn == NULL) fn = jc_reflect_method_fn(k, name,
      strcmp(name, "hasMoreElements") == 0 ? "()Z" : "()Ljava/lang/Object;");
  return fn;
}

static void *collection_enum_iter_method(int64_t it, const char *name, const char *desc) {
  if (it == 0) return NULL;
  jc_class *k = jc_class_of(it);
  if (k == NULL) return NULL;
  void *fn = jc_reflect_method_fn(k, name, desc);
  if (fn != NULL) return fn;
  jc_class *iface = jc_class_for_name("java/util/Iterator");
  return iface != NULL ? jc_itab_lookup_opt(k, iface, name, desc) : NULL;
}

static int32_t collection_enum_iter_has_next(int64_t it) {
  if (it == 0) jc_throw_null();
  void *fn = collection_enum_iter_method(it, "hasNext", "()Z");
  if (fn != NULL) {
    int64_t args[1] = {it}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      return 0;
    }
    return res != 0;
  }
  return jc_iter_hasNext(it);
}

static int64_t collection_enum_iter_next(int64_t it) {
  if (it == 0) jc_throw_null();
  void *fn = collection_enum_iter_method(it, "next", "()Ljava/lang/Object;");
  if (fn != NULL) {
    int64_t args[1] = {it}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      return 0;
    }
    return res;
  }
  return jc_iter_next(it);
}

int64_t jc_collections_enumeration(int64_t coll) {
  if (coll == 0) jc_throw_null();
  jc_class *k = jc_class_of(coll);
  void *fn = k != NULL ? jc_reflect_method_fn(k, "iterator", "()Ljava/util/Iterator;") : NULL;
  if (fn == NULL && k != NULL) {
    jc_class *iface = jc_class_for_name("java/lang/Iterable");
    if (iface != NULL) fn = jc_itab_lookup_opt(k, iface, "iterator", "()Ljava/util/Iterator;");
  }
  int64_t it = 0;
  if (fn != NULL) {
    int64_t args[1] = {coll}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      jc_throw_null();
    }
    it = res;
  } else {
    it = jc_coll_iterator(coll);
  }
  if (it == 0) jc_throw_null();
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("jc/CollectionEnum"));
  *(int64_t *)((char *)o + 8) = it;
  return (int64_t)(intptr_t)o;
}

int32_t jc_enum_hasMore(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  if (k != NULL && k->name != NULL && strcmp(k->name, "jc/CollectionEnum") == 0) {
    int64_t it = *(int64_t *)((char *)(intptr_t)o + 8);
    return collection_enum_iter_has_next(it);
  }
  void *fn = enum_custom_method(o, "hasMoreElements");
  if (fn != NULL) {
    int64_t args[1] = {o}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      return 0;
    }
    return res != 0;
  }
  int64_t list = *(int64_t *)((char *)(intptr_t)o + 8);
  int32_t idx = *(int32_t *)((char *)(intptr_t)o + 16);
  return idx < jc_list_size(list);
}

int64_t jc_enum_next(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *k = jc_class_of(o);
  if (k != NULL && k->name != NULL && strcmp(k->name, "jc/CollectionEnum") == 0) {
    int64_t it = *(int64_t *)((char *)(intptr_t)o + 8);
    return collection_enum_iter_next(it);
  }
  void *fn = enum_custom_method(o, "nextElement");
  if (fn != NULL) {
    int64_t args[1] = {o}, res = 0, exc = 0;
    if (jc_java_call_caught(fn, 1, args, 1, &res, &exc) != 0) {
      if (exc != 0) jc_throw(exc);
      return 0;
    }
    return res;
  }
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
  if (z->deleteOnClose) {
    z->deleteOnClose = 0;
    char *path = zip_to_utf8(z->name);
    if (path != NULL) remove(path);
  }
}

/* ------------------------------------------------------- ZipFS archive I/O */

typedef struct jc_zbuf {
  uint8_t *p;
  size_t len;
  size_t cap;
} jc_zbuf;

static void zbuf_append(jc_zbuf *b, const uint8_t *p, size_t n) {
  if (b->len + n > b->cap) {
    size_t cap = b->cap ? b->cap : 256;
    while (b->len + n > cap) cap *= 2;
    uint8_t *np = (uint8_t *)GC_MALLOC(cap);
    if (b->len > 0) memcpy(np, b->p, b->len);
    b->p = np;
    b->cap = cap;
  }
  if (n > 0) memcpy(b->p + b->len, p, n);
  b->len += n;
}

static int32_t zip_has_eocd(const uint8_t *arc, int32_t len) {
  if (len < 22) return 0;
  int32_t min = len - 22 - 65535;
  if (min < 0) min = 0;
  for (int32_t i = len - 22; i >= min; i--) {
    if (arc[i] == 0x50 && arc[i + 1] == 0x4b && arc[i + 2] == 5 && arc[i + 3] == 6)
      return 1;
  }
  return 0;
}

int32_t jc_zipfs_read_archive(const char *path, jc_zipfs_entry **outEntries,
                              int32_t *outCount) {
  *outEntries = NULL;
  *outCount = 0;
  FILE *f = jc_sys_fopen(path, "rb");
  if (f == NULL) return -1;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
  long n = ftell(f);
  if (n < 0) { fclose(f); return -1; }
  fseek(f, 0, SEEK_SET);
  uint8_t *arc = (uint8_t *)GC_MALLOC((size_t)(n > 0 ? n : 1));
  size_t got = n > 0 ? fread(arc, 1, (size_t)n, f) : 0;
  fclose(f);
  if ((long)got != n) return -1;
  int32_t len = (int32_t)n;
  if (!zip_has_eocd(arc, len)) return -2;
  zip_entry **entries = NULL;
  int32_t count = 0;
  zip_parse(&entries, &count, arc, len);
  jc_zipfs_entry *out = (jc_zipfs_entry *)GC_MALLOC(
      sizeof(jc_zipfs_entry) * (size_t)(count > 0 ? count : 1));
  int32_t k = 0;
  for (int32_t i = 0; i < count; i++) {
    zip_entry *e = entries[i];
    if (e == NULL || e->name == 0) continue;
    zip_entry_unpack(e);
    if (e->encrypted) throw_zip("encrypted ZIP entry not supported");
    if (e->method != 0 && e->method != 8 && !e->dir)
      throw_zip("unsupported compression method");
    unsigned char *nb = (unsigned char *)zip_to_utf8(e->name);
    if (nb == NULL) continue;
    int32_t nl = (int32_t)strlen((char *)nb);
    if (nl == 0) continue;
    int32_t isdir = e->dir || nb[nl - 1] == '/';
    char *name = (char *)GC_MALLOC((size_t)nl + 1);
    memcpy(name, nb, (size_t)nl + 1);
    out[k].name = name;
    out[k].is_dir = isdir;
    out[k].mtime = e->time;
    if (!isdir && e->plain != NULL && e->plainLen > 0) {
      out[k].data = (uint8_t *)GC_MALLOC((size_t)e->plainLen);
      memcpy(out[k].data, e->plain, (size_t)e->plainLen);
      out[k].len = e->plainLen;
    } else {
      out[k].data = NULL;
      out[k].len = 0;
    }
    k++;
  }
  *outEntries = out;
  *outCount = k;
  return 0;
}

int32_t jc_zipfs_write_archive(const char *path, const jc_zipfs_entry *entries,
                               int32_t count) {
  jc_zbuf b;
  memset(&b, 0, sizeof b);
  uint32_t *offsets = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(count > 0 ? count : 1));
  uint32_t *crcs = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(count > 0 ? count : 1));
  uint32_t *sizes = (uint32_t *)GC_MALLOC(sizeof(uint32_t) * (size_t)(count > 0 ? count : 1));
  uint16_t *dates = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(count > 0 ? count : 1));
  uint16_t *times = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(count > 0 ? count : 1));
  for (int32_t i = 0; i < count; i++) {
    const jc_zipfs_entry *e = &entries[i];
    const char *raw = e->name ? e->name : "";
    while (*raw == '/') raw++;
    size_t nl = strlen(raw);
    int isdir = e->is_dir || (nl > 0 && raw[nl - 1] == '/');
    size_t nameLen = nl + ((isdir && (nl == 0 || raw[nl - 1] != '/')) ? 1 : 0);
    char *name = (char *)GC_MALLOC(nameLen + 1);
    memcpy(name, raw, nl);
    if (nameLen > nl) name[nl] = '/';
    name[nameLen] = 0;
    uint32_t usize = isdir ? 0 : (uint32_t)(e->len > 0 ? e->len : 0);
    const uint8_t *data = isdir ? NULL : e->data;
    uint32_t crc = data && usize > 0 ? crc_of(data, (int32_t)usize) : 0;
    uint16_t dosDate = 0, dosTime = 0;
    dos_time_from_ms(e->mtime, &dosDate, &dosTime);
    offsets[i] = (uint32_t)b.len;
    crcs[i] = crc;
    sizes[i] = usize;
    dates[i] = dosDate;
    times[i] = dosTime;
    uint8_t hdr[30];
    memset(hdr, 0, sizeof hdr);
    put32(hdr, 0x04034b50u);
    put16(hdr + 4, 20);
    put16(hdr + 6, 0x0800);
    put16(hdr + 8, 0);
    put16(hdr + 10, dosTime);
    put16(hdr + 12, dosDate);
    put32(hdr + 14, crc);
    put32(hdr + 18, usize);
    put32(hdr + 22, usize);
    put16(hdr + 26, (uint32_t)nameLen);
    put16(hdr + 28, 0);
    zbuf_append(&b, hdr, sizeof hdr);
    zbuf_append(&b, (const uint8_t *)name, nameLen);
    if (data && usize > 0) zbuf_append(&b, data, usize);
  }
  uint32_t cdStart = (uint32_t)b.len;
  static const uint8_t empty[1] = {0};
  for (int32_t i = 0; i < count; i++) {
    const jc_zipfs_entry *e = &entries[i];
    const char *raw = e->name ? e->name : "";
    while (*raw == '/') raw++;
    size_t nl = strlen(raw);
    int isdir = e->is_dir || (nl > 0 && raw[nl - 1] == '/');
    size_t nameLen = nl + ((isdir && (nl == 0 || raw[nl - 1] != '/')) ? 1 : 0);
    char *name = (char *)GC_MALLOC(nameLen + 1);
    memcpy(name, raw, nl);
    if (nameLen > nl) name[nl] = '/';
    name[nameLen] = 0;
    (void)empty;
    uint8_t c[46];
    memset(c, 0, sizeof c);
    put32(c, 0x02014b50u);
    put16(c + 4, 20);
    put16(c + 6, 20);
    put16(c + 8, 0x0800);
    put16(c + 10, 0);
    put16(c + 12, times[i]);
    put16(c + 14, dates[i]);
    put32(c + 16, crcs[i]);
    put32(c + 20, sizes[i]);
    put32(c + 24, sizes[i]);
    put16(c + 28, (uint32_t)nameLen);
    put16(c + 30, 0);
    put16(c + 32, 0);
    put16(c + 34, 0);
    put16(c + 36, 0);
    put32(c + 38, 0);
    put32(c + 42, offsets[i]);
    zbuf_append(&b, c, sizeof c);
    zbuf_append(&b, (const uint8_t *)name, nameLen);
  }
  uint32_t cdSize = (uint32_t)b.len - cdStart;
  uint8_t eocd[22];
  memset(eocd, 0, sizeof eocd);
  put32(eocd, 0x06054b50u);
  put16(eocd + 8, (uint32_t)count);
  put16(eocd + 10, (uint32_t)count);
  put32(eocd + 12, cdSize);
  put32(eocd + 16, cdStart);
  zbuf_append(&b, eocd, sizeof eocd);
  FILE *f = jc_sys_fopen(path, "wb");
  if (f == NULL) return -1;
  size_t wrote = b.len > 0 ? fwrite(b.p, 1, b.len, f) : 0;
  int close_rc = fclose(f);
  return wrote == b.len && close_rc == 0 ? 0 : -1;
}

/* One-shot zlib inflate for image codecs (returns GC-managed buffer). */
uint8_t *jc_zlib_inflate_bytes(const uint8_t *in, int32_t inLen, int32_t *outLen) {
  jc_inflate f;
  memset(&f, 0, sizeof f);
  f.in = in;
  f.inlen = inLen;
  inflate_run(&f);
  if (f.err || f.starved || !f.done) {
    if (outLen) *outLen = -1;
    return NULL;
  }
  if (outLen) *outLen = f.outlen;
  return f.out;
}
