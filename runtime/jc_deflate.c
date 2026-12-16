/* Real DEFLATE compressor used by Deflater, GZIPOutputStream and zip archives.
 *
 * The implementation uses a hash-chain LZ77 matcher with configurable levels
 * and strategies, and emits stored, fixed-Huffman or dynamic-Huffman blocks.
 * A preset dictionary can be supplied and is used as match history without
 * being copied into the output.
 */
#include "jc.h"

#include <stdint.h>
#include <string.h>

static const int32_t z_len_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const int32_t z_len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const int32_t z_dist_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097,
    6145, 8193, 12289, 16385, 24577};
static const int32_t z_dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

/* --------------------------------------------------------------- bit writer */

typedef struct {
  uint8_t *buf;
  int32_t len;
  int32_t cap;
  uint32_t cur;
  int32_t nbits;
} z_bitw;

static void bw_init(z_bitw *b) {
  memset(b, 0, sizeof *b);
  b->cap = 256;
  b->buf = (uint8_t *)GC_MALLOC((size_t)b->cap);
}

static void bw_byte(z_bitw *b, uint8_t v) {
  if (b->len == b->cap) {
    int32_t cap = b->cap ? b->cap * 2 : 256;
    uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
    if (b->len > 0) memcpy(grown, b->buf, (size_t)b->len);
    b->buf = grown;
    b->cap = cap;
  }
  b->buf[b->len++] = v;
}

static void bw_bytes(z_bitw *b, const uint8_t *p, int32_t n) {
  for (int32_t i = 0; i < n; i++) bw_byte(b, p[i]);
}

/* Write n bits, least-significant bit first (used for headers and extras). */
static void bw_bits(z_bitw *b, uint32_t v, int32_t n) {
  for (int32_t i = 0; i < n; i++) {
    b->cur |= ((v >> i) & 1u) << b->nbits;
    b->nbits++;
    if (b->nbits == 8) {
      bw_byte(b, (uint8_t)b->cur);
      b->cur = 0;
      b->nbits = 0;
    }
  }
}

/* Write a Huffman code, most-significant bit first. */
static void bw_code(z_bitw *b, uint32_t code, int32_t n) {
  for (int32_t i = n - 1; i >= 0; i--) {
    b->cur |= ((code >> i) & 1u) << b->nbits;
    b->nbits++;
    if (b->nbits == 8) {
      bw_byte(b, (uint8_t)b->cur);
      b->cur = 0;
      b->nbits = 0;
    }
  }
}

static void bw_flush(z_bitw *b) {
  if (b->nbits > 0) {
    bw_byte(b, (uint8_t)b->cur);
    b->cur = 0;
    b->nbits = 0;
  }
}

/* ------------------------------------------------------------ token stream */

typedef struct {
  uint16_t sym;      /* literal 0..255 or length symbol 257..285 */
  uint16_t extra;    /* length extra bits value */
  uint8_t ebits;
  uint8_t dsym;      /* distance symbol 0..29, or 255 for a literal */
  uint16_t dextra;
  uint8_t debits;
} z_tok;

#define Z_MAX_CHAIN 1024
#define Z_HASH_BITS 15
#define Z_HASH_SIZE (1 << Z_HASH_BITS)
#define Z_HASH_MASK (Z_HASH_SIZE - 1)

typedef struct {
  const uint8_t *src;
  int32_t total;
  int32_t *head;
  int32_t *prev;
  int32_t level;
  int32_t strategy;
  int32_t max_chain;
  int32_t nice;
} z_matcher;

static uint32_t z_hash(const uint8_t *p) {
  uint32_t v = ((uint32_t)p[0] << 10) ^ ((uint32_t)p[1] << 5) ^ p[2];
  return v & Z_HASH_MASK;
}

static void z_insert(z_matcher *m, int32_t pos) {
  if (pos + 2 >= m->total) return;
  uint32_t h = z_hash(m->src + pos);
  m->prev[pos] = m->head[h];
  m->head[h] = pos;
}

static void z_find_match(z_matcher *m, int32_t pos, int32_t *outLen, int32_t *outDist) {
  *outLen = 0;
  *outDist = 0;
  if (pos + 2 >= m->total) return;
  int32_t maxlen = m->total - pos;
  if (maxlen > 258) maxlen = 258;
  if (maxlen < 3) return;
  if (m->strategy == 2) return; /* HUFFMAN_ONLY */
  if (m->strategy == 3) {       /* RLE: only distance-1 runs of 3..258 */
    if (pos > 0 && m->src[pos] == m->src[pos - 1]) {
      int32_t len = 1;
      while (len < maxlen && m->src[pos + len] == m->src[pos - 1 + len]) len++;
      if (len >= 3) {
        *outLen = len;
        *outDist = 1;
      }
    }
    return;
  }
  uint32_t h = z_hash(m->src + pos);
  int32_t cur = m->head[h];
  int32_t best = 0, bestDist = 0;
  int32_t chain = 0;
  while (cur >= 0 && chain < m->max_chain) {
    int32_t dist = pos - cur;
    if (dist > 32768) break;
    if (dist > 0 && m->src[cur] == m->src[pos] &&
        m->src[cur + best] == m->src[pos + best]) {
      int32_t len = 0;
      while (len < maxlen && m->src[cur + len] == m->src[pos + len]) len++;
      if (len > best) {
        best = len;
        bestDist = dist;
        if (len >= m->nice) break;
      }
    }
    cur = m->prev[cur];
    chain++;
  }
  if (best >= 3) {
    if (m->strategy == 1 && best == 3 && bestDist > 4096) return; /* FILTERED */
    *outLen = best;
    *outDist = bestDist;
  }
}

/* --------------------------------------------------- Huffman length builder */

/* build_lengths creates canonical code lengths <= maxbits. It rebuilds with
 * frequency scaling until the ordinary Huffman tree fits the depth limit.
 * With a single active symbol we emit a one-bit code (as zlib does). */
static void build_lengths(const uint32_t *freq, int32_t n, uint8_t *lens, int32_t maxbits) {
  memset(lens, 0, (size_t)n);
  int32_t active = 0, only = -1;
  for (int32_t i = 0; i < n; i++) {
    if (freq[i] != 0) {
      active++;
      only = i;
    }
  }
  if (active == 0) return;
  if (active == 1) {
    lens[only] = 1;
    return;
  }
  uint64_t weight[600];
  int32_t left[600], right[600], parent[600], symOf[600];
  int32_t posOf[300];
  int32_t depth[600];
  for (int32_t shift = 0; shift < 32; shift++) {
    int32_t nodes = 0;
    for (int32_t i = 0; i < n; i++) {
      if (freq[i] == 0) continue;
      uint64_t w = (uint64_t)freq[i] >> shift;
      if (w == 0) w = 1;
      weight[nodes] = w;
      left[nodes] = right[nodes] = -1;
      parent[nodes] = -1;
      symOf[nodes] = i;
      posOf[i] = nodes;
      nodes++;
    }
    int32_t live[600];
    for (int32_t i = 0; i < nodes; i++) live[i] = 1;
    int32_t roots = nodes;
    while (roots > 1) {
      int32_t a = -1, b = -1;
      for (int32_t i = 0; i < nodes; i++) {
        if (!live[i]) continue;
        if (a < 0 || weight[i] < weight[a]) {
          b = a;
          a = i;
        } else if (b < 0 || weight[i] < weight[b]) {
          b = i;
        }
      }
      if (a < 0 || b < 0) break;
      live[a] = 0;
      live[b] = 0;
      int32_t idx = nodes++;
      weight[idx] = weight[a] + weight[b];
      left[idx] = a;
      right[idx] = b;
      parent[idx] = -1;
      parent[a] = idx;
      parent[b] = idx;
      symOf[idx] = -1;
      live[idx] = 1;
      roots--;
    }
    int32_t root = nodes - 1;
    for (int32_t i = 0; i < nodes; i++) depth[i] = 0;
    /* Iterative depth propagation from root: nodes were created in order, so
       walking backwards from root visits parents before children. */
    depth[root] = 0;
    for (int32_t i = root; i >= 0; i--) {
      if (left[i] >= 0) {
        depth[left[i]] = depth[i] + 1;
        depth[right[i]] = depth[i] + 1;
      }
    }
    int32_t maxd = 0;
    for (int32_t i = 0; i < nodes; i++) {
      if (symOf[i] >= 0) {
        if (depth[i] > maxd) maxd = depth[i];
      }
    }
    if (maxd <= maxbits) {
      for (int32_t i = 0; i < nodes; i++) {
        if (symOf[i] >= 0) lens[symOf[i]] = (uint8_t)depth[i];
      }
      return;
    }
  }
}

typedef struct {
  uint32_t code[320];
  uint8_t len[320];
} z_codes;

static void make_codes(const uint8_t *lens, int32_t n, z_codes *c) {
  int32_t count[16];
  uint32_t next[16];
  memset(count, 0, sizeof count);
  memset(next, 0, sizeof next);
  memset(c->code, 0, sizeof c->code);
  memset(c->len, 0, sizeof c->len);
  int32_t maxlen = 0;
  for (int32_t i = 0; i < n; i++) {
    c->len[i] = lens[i];
    if (lens[i] > 15) return;
    if (lens[i] > 0) {
      count[lens[i]]++;
      if (lens[i] > maxlen) maxlen = lens[i];
    }
  }
  uint32_t code = 0;
  int32_t maxbits = maxlen < 15 ? maxlen : 15;
  for (int32_t bits = 1; bits <= maxbits; bits++) {
    code = (code + (uint32_t)count[bits - 1]) << 1;
    next[bits] = code;
  }
  for (int32_t i = 0; i < n; i++) {
    int32_t l = lens[i];
    if (l > 0) c->code[i] = next[l]++;
  }
}

static void fixed_lit_codes(z_codes *c) {
  memset(c->len, 0, sizeof c->len);
  memset(c->code, 0, sizeof c->code);
  for (int32_t i = 0; i <= 143; i++) {
    c->len[i] = 8;
    c->code[i] = (uint32_t)(0x30 + i);
  }
  for (int32_t i = 144; i <= 255; i++) {
    c->len[i] = 9;
    c->code[i] = (uint32_t)(0x190 + (i - 144));
  }
  for (int32_t i = 256; i <= 279; i++) {
    c->len[i] = 7;
    c->code[i] = (uint32_t)(i - 256);
  }
  for (int32_t i = 280; i <= 287; i++) {
    c->len[i] = 8;
    c->code[i] = (uint32_t)(0xC0 + (i - 280));
  }
}

/* ------------------------------------------------------------- block writers */

static void encode_tokens(z_bitw *bw, const z_tok *toks, int32_t ntok,
                          const z_codes *lit, const z_codes *dist) {
  for (int32_t i = 0; i < ntok; i++) {
    const z_tok *t = &toks[i];
    bw_code(bw, lit->code[t->sym], lit->len[t->sym]);
    if (t->dsym != 255) {
      if (t->ebits) bw_bits(bw, t->extra, t->ebits);
      bw_code(bw, dist->code[t->dsym], dist->len[t->dsym]);
      if (t->debits) bw_bits(bw, t->dextra, t->debits);
    }
  }
  bw_code(bw, lit->code[256], lit->len[256]);
}

static void write_fixed_block(z_bitw *bw, const z_tok *toks, int32_t ntok, int32_t final) {
  bw_bits(bw, (uint32_t)(final ? 1 : 0), 1);
  bw_bits(bw, 1, 2);
  z_codes lit, dist;
  fixed_lit_codes(&lit);
  uint8_t dl[30];
  for (int32_t i = 0; i < 30; i++) dl[i] = 5;
  make_codes(dl, 30, &dist);
  encode_tokens(bw, toks, ntok, &lit, &dist);
}

typedef struct {
  uint8_t sym;
  uint8_t ebits;
  uint8_t eval;
} cl_item;

static void write_dynamic_block(z_bitw *bw, const z_tok *toks, int32_t ntok, int32_t final) {
  uint32_t lfreq[286], dfreq[30];
  memset(lfreq, 0, sizeof lfreq);
  memset(dfreq, 0, sizeof dfreq);
  for (int32_t i = 0; i < ntok; i++) {
    lfreq[toks[i].sym]++;
    if (toks[i].dsym != 255) dfreq[toks[i].dsym]++;
  }
  lfreq[256]++;
  uint8_t llens[286], dlens[30];
  build_lengths(lfreq, 286, llens, 15);
  build_lengths(dfreq, 30, dlens, 15);
  int32_t anyDist = 0;
  for (int32_t i = 0; i < 30; i++) {
    if (dlens[i] != 0) anyDist = 1;
  }
  if (!anyDist) dlens[0] = 1;

  int32_t hlit = 286;
  while (hlit > 257 && llens[hlit - 1] == 0) hlit--;
  int32_t hdist = 30;
  while (hdist > 1 && dlens[hdist - 1] == 0) hdist--;

  uint8_t all[316];
  for (int32_t i = 0; i < hlit; i++) all[i] = llens[i];
  for (int32_t i = 0; i < hdist; i++) all[hlit + i] = dlens[i];
  int32_t total = hlit + hdist;

  cl_item items[632];
  int32_t nitems = 0;
  for (int32_t i = 0; i < total;) {
    int32_t j = i + 1;
    while (j < total && all[j] == all[i]) j++;
    int32_t run = j - i;
    if (all[i] == 0) {
      while (run > 0) {
        if (run >= 11) {
          int32_t take = run > 138 ? 138 : run;
          items[nitems].sym = 18;
          items[nitems].ebits = 7;
          items[nitems].eval = (uint8_t)(take - 11);
          nitems++;
          run -= take;
        } else if (run >= 3) {
          int32_t take = run > 10 ? 10 : run;
          items[nitems].sym = 17;
          items[nitems].ebits = 3;
          items[nitems].eval = (uint8_t)(take - 3);
          nitems++;
          run -= take;
        } else {
          items[nitems].sym = 0;
          items[nitems].ebits = 0;
          items[nitems].eval = 0;
          nitems++;
          run--;
        }
      }
    } else {
      items[nitems].sym = all[i];
      items[nitems].ebits = 0;
      items[nitems].eval = 0;
      nitems++;
      run--;
      while (run > 0) {
        if (run >= 3) {
          int32_t take = run > 6 ? 6 : run;
          items[nitems].sym = 16;
          items[nitems].ebits = 2;
          items[nitems].eval = (uint8_t)(take - 3);
          nitems++;
          run -= take;
        } else {
          items[nitems].sym = all[i];
          items[nitems].ebits = 0;
          items[nitems].eval = 0;
          nitems++;
          run--;
        }
      }
    }
    i = j;
  }

  uint32_t clfreq[19];
  memset(clfreq, 0, sizeof clfreq);
  for (int32_t i = 0; i < nitems; i++) clfreq[items[i].sym]++;
  uint8_t cllens[19];
  build_lengths(clfreq, 19, cllens, 7);
  z_codes cl, lit, dist;
  make_codes(cllens, 19, &cl);
  make_codes(llens, hlit, &lit);
  make_codes(dlens, hdist, &dist);
  static const int32_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  int32_t hclen = 19;
  while (hclen > 4 && cllens[order[hclen - 1]] == 0) hclen--;

  bw_bits(bw, (uint32_t)(final ? 1 : 0), 1);
  bw_bits(bw, 2, 2);
  bw_bits(bw, (uint32_t)(hlit - 257), 5);
  bw_bits(bw, (uint32_t)(hdist - 1), 5);
  bw_bits(bw, (uint32_t)(hclen - 4), 4);
  for (int32_t i = 0; i < hclen; i++) bw_bits(bw, cllens[order[i]], 3);
  for (int32_t i = 0; i < nitems; i++) {
    cl_item *it = &items[i];
    bw_code(bw, cl.code[it->sym], cl.len[it->sym]);
    if (it->ebits) bw_bits(bw, it->eval, it->ebits);
  }
  encode_tokens(bw, toks, ntok, &lit, &dist);
}

static void write_stored_block(z_bitw *bw, const uint8_t *data, int32_t len, int32_t final) {
  bw_bits(bw, (uint32_t)(final ? 1 : 0), 1);
  bw_bits(bw, 0, 2);
  bw_flush(bw);
  uint8_t hdr[4];
  hdr[0] = (uint8_t)(len & 0xFF);
  hdr[1] = (uint8_t)((len >> 8) & 0xFF);
  hdr[2] = (uint8_t)(~len & 0xFF);
  hdr[3] = (uint8_t)((~len >> 8) & 0xFF);
  bw_bytes(bw, hdr, 4);
  bw_bytes(bw, data, len);
}

/* --------------------------------------------------------------- public API */

static void write_zlib_header(z_bitw *bw, int32_t level,
                              const uint8_t *dict, int32_t dictLen) {
  if (dictLen < 0) dictLen = 0;
  if (dictLen > 32768) dictLen = 32768;
  uint8_t hdr[2];
  hdr[0] = 0x78;
  uint8_t flg = 0;
  if (level <= 1) flg = 0x00;
  else if (level <= 5) flg = 0x40;
  else if (level == 6) flg = 0x80;
  else flg = 0xC0;
  if (dictLen > 0) flg |= 0x20;
  int32_t mod = ((int32_t)hdr[0] * 256 + flg) % 31;
  if (mod != 0) flg = (uint8_t)(flg + (31 - mod));
  hdr[1] = flg;
  bw_bytes(bw, hdr, 2);
  if (dictLen > 0) {
    uint32_t s1 = 1, s2 = 0;
    for (int32_t i = 0; i < dictLen; i++) {
      s1 = (s1 + dict[i]) % 65521u;
      s2 = (s2 + s1) % 65521u;
    }
    uint32_t ad = (s2 << 16) | s1;
    uint8_t db[4] = {(uint8_t)(ad >> 24), (uint8_t)(ad >> 16),
                     (uint8_t)(ad >> 8), (uint8_t)ad};
    bw_bytes(bw, db, 4);
  }
}

static void write_zlib_trailer(z_bitw *bw, const uint8_t *in, int32_t inLen) {
  uint32_t s1 = 1, s2 = 0;
  for (int32_t i = 0; i < inLen; i++) {
    s1 = (s1 + in[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }
  uint32_t ad = (s2 << 16) | s1;
  uint8_t tail[4] = {(uint8_t)(ad >> 24), (uint8_t)(ad >> 16),
                     (uint8_t)(ad >> 8), (uint8_t)ad};
  bw_bytes(bw, tail, 4);
}

static void deflate_write_blocks(z_bitw *bw, const uint8_t *in, int32_t inLen,
                                 const uint8_t *dict, int32_t dictLen,
                                 int32_t level, int32_t strategy,
                                 int32_t final) {
  if (level < 0) level = 6;
  if (level > 9) level = 9;
  if (strategy < 0 || strategy > 4) strategy = 0;
  if (dictLen < 0) dictLen = 0;
  if (dictLen > 32768) dictLen = 32768;

  if (level == 0) {
    if (inLen == 0) {
      if (final) write_stored_block(bw, NULL, 0, 1);
      return;
    }
    int32_t pos = 0;
    do {
      int32_t chunk = inLen - pos;
      if (chunk > 65535) chunk = 65535;
      int32_t last = pos + chunk >= inLen;
      write_stored_block(bw, in + pos, chunk, final && last);
      pos += chunk;
    } while (pos < inLen);
  } else if (inLen == 0) {
    if (final) write_fixed_block(bw, NULL, 0, 1);
  } else {
    int32_t total = dictLen + inLen;
    uint8_t *src = (uint8_t *)GC_MALLOC((size_t)total);
    if (dictLen > 0) memcpy(src, dict, (size_t)dictLen);
    memcpy(src + dictLen, in, (size_t)inLen);

    z_matcher m;
    memset(&m, 0, sizeof m);
    m.src = src;
    m.total = total;
    m.level = level;
    m.strategy = strategy;
    m.max_chain = 4;
    m.nice = 8;
    if (level == 2) { m.max_chain = 8; m.nice = 16; }
    else if (level == 3) { m.max_chain = 16; m.nice = 32; }
    else if (level == 4) { m.max_chain = 32; m.nice = 64; }
    else if (level == 5) { m.max_chain = 64; m.nice = 128; }
    else if (level == 6) { m.max_chain = 128; m.nice = 128; }
    else if (level == 7) { m.max_chain = 256; m.nice = 256; }
    else if (level == 8) { m.max_chain = 512; m.nice = 258; }
    else if (level >= 9) { m.max_chain = Z_MAX_CHAIN; m.nice = 258; }
    if (strategy == 4) m.strategy = 0; /* FIXED still uses LZ77; block forced below */
    if (strategy == 1) { /* FILTERED uses a slightly shallower chain */
      if (m.max_chain > 64) m.max_chain = 64;
      m.strategy = 1;
    }
    int useHash = (strategy != 2 && strategy != 3);
    if (useHash) {
      m.head = (int32_t *)GC_MALLOC(sizeof(int32_t) * Z_HASH_SIZE);
      m.prev = (int32_t *)GC_MALLOC(sizeof(int32_t) * (size_t)total);
      for (int32_t i = 0; i < Z_HASH_SIZE; i++) m.head[i] = -1;
      for (int32_t i = 0; i < total; i++) m.prev[i] = -1;
      for (int32_t i = 0; i < dictLen; i++) z_insert(&m, i);
    }

    enum { BATCH = 8192 };
    z_tok *toks = (z_tok *)GC_MALLOC(sizeof(z_tok) * BATCH);
    int32_t ntok = 0;
    int32_t pos = dictLen;
    int32_t forceFixed = (strategy == 4);
    while (pos < total) {
      int32_t len = 0, dist = 0;
      if (pos + 2 < total && strategy != 2) z_find_match(&m, pos, &len, &dist);
      if (len >= 3) {
        int32_t li = 0;
        while (li < 28 && len >= z_len_base[li + 1]) li++;
        int32_t di = 0;
        while (di < 29 && dist >= z_dist_base[di + 1]) di++;
        z_tok *t = &toks[ntok++];
        t->sym = (uint16_t)(257 + li);
        t->extra = (uint16_t)(len - z_len_base[li]);
        t->ebits = (uint8_t)z_len_extra[li];
        t->dsym = (uint8_t)di;
        t->dextra = (uint16_t)(dist - z_dist_base[di]);
        t->debits = (uint8_t)z_dist_extra[di];
        int32_t end = pos + len;
        if (end > total) end = total;
        if (useHash) {
          for (int32_t k = pos; k < end; k++) z_insert(&m, k);
        }
        pos = end;
      } else {
        z_tok *t = &toks[ntok++];
        t->sym = src[pos];
        t->extra = 0;
        t->ebits = 0;
        t->dsym = 255;
        t->dextra = 0;
        t->debits = 0;
        if (useHash) z_insert(&m, pos);
        pos++;
      }
      if (ntok == BATCH || pos >= total) {
        int32_t last = pos >= total;
        int useDynamic = !forceFixed && ntok >= 8;
        if (useDynamic && last) {
          int32_t rawLen = inLen;
          if (rawLen < 48) useDynamic = 0;
        }
        if (useDynamic) write_dynamic_block(bw, toks, ntok, final && last);
        else write_fixed_block(bw, toks, ntok, final && last);
        ntok = 0;
      }
    }
  }
}

uint8_t *jc_deflate_data(const uint8_t *in, int32_t inLen,
                         const uint8_t *dict, int32_t dictLen,
                         int32_t level, int32_t strategy, int32_t nowrap,
                         int32_t *outLen) {
  if (level < 0) level = 6;
  if (level > 9) level = 9;
  z_bitw bw;
  bw_init(&bw);
  if (!nowrap) write_zlib_header(&bw, level, dict, dictLen);
  deflate_write_blocks(&bw, in, inLen, dict, dictLen, level, strategy, 1);
  bw_flush(&bw);
  if (!nowrap) write_zlib_trailer(&bw, in, inLen);
  *outLen = bw.len;
  return bw.buf;
}

uint8_t *jc_deflate_header(int32_t level, const uint8_t *dict, int32_t dictLen,
                           int32_t nowrap, int32_t *outLen) {
  if (level < 0) level = 6;
  if (level > 9) level = 9;
  z_bitw bw;
  bw_init(&bw);
  if (!nowrap) write_zlib_header(&bw, level, dict, dictLen);
  bw_flush(&bw);
  *outLen = bw.len;
  return bw.buf;
}

uint8_t *jc_deflate_part(const uint8_t *in, int32_t inLen,
                         const uint8_t *dict, int32_t dictLen,
                         int32_t level, int32_t strategy, int32_t final,
                         int32_t *outLen) {
  z_bitw bw;
  bw_init(&bw);
  deflate_write_blocks(&bw, in, inLen, dict, dictLen, level, strategy, final);
  if (!final) write_stored_block(&bw, NULL, 0, 0);
  bw_flush(&bw);
  *outLen = bw.len;
  return bw.buf;
}

uint8_t *jc_deflate_trailer(const uint8_t *in, int32_t inLen, int32_t nowrap,
                            int32_t *outLen) {
  z_bitw bw;
  bw_init(&bw);
  if (!nowrap) write_zlib_trailer(&bw, in, inLen);
  bw_flush(&bw);
  *outLen = bw.len;
  return bw.buf;
}
