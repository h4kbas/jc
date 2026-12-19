/* Self-contained image codecs used by javax.imageio. */
#include "jc.h"
#include "jc_codecs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t *jc_deflate_data(const uint8_t *in, int32_t inLen,
                                const uint8_t *dict, int32_t dictLen,
                                int32_t level, int32_t strategy, int32_t nowrap,
                                int32_t *outLen);
extern uint8_t *jc_zlib_inflate_bytes(const uint8_t *in, int32_t inLen, int32_t *outLen);

static void *img_alloc(size_t n) {
  void *p = GC_MALLOC(n > 0 ? n : 1);
  if (p) memset(p, 0, n > 0 ? n : 1);
  return p;
}

typedef struct {
  uint8_t *p;
  int32_t len, cap;
} ibuf;

static void ibuf_reserve(ibuf *b, int32_t extra) {
  if (b->len + extra <= b->cap) return;
  int32_t cap = b->cap ? b->cap : 256;
  while (cap < b->len + extra) cap *= 2;
  uint8_t *np = (uint8_t *)img_alloc((size_t)cap);
  if (b->len > 0) memcpy(np, b->p, (size_t)b->len);
  b->p = np;
  b->cap = cap;
}
static void ibuf_put(ibuf *b, const void *p, int32_t n) {
  if (n <= 0) return;
  ibuf_reserve(b, n);
  memcpy(b->p + b->len, p, (size_t)n);
  b->len += n;
}
static void ibuf_byte(ibuf *b, uint8_t v) { ibuf_put(b, &v, 1); }
static void ibuf_be16(ibuf *b, uint32_t v) {
  uint8_t t[2] = {(uint8_t)(v >> 8), (uint8_t)v};
  ibuf_put(b, t, 2);
}
static void ibuf_be32(ibuf *b, uint32_t v) {
  uint8_t t[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  ibuf_put(b, t, 4);
}
static void ibuf_le16(ibuf *b, uint32_t v) {
  uint8_t t[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
  ibuf_put(b, t, 2);
}
static void ibuf_le32(ibuf *b, uint32_t v) {
  uint8_t t[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
  ibuf_put(b, t, 4);
}

static uint16_t rd_be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t rd_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint16_t rd_le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd_le32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint32_t crc32_bytes(const uint8_t *p, int32_t n) {
  static uint32_t table[256];
  static int init = 0;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    init = 1;
  }
  uint32_t c = 0xffffffffu;
  for (int32_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 255] ^ (c >> 8);
  return c ^ 0xffffffffu;
}

static uint32_t paeth(uint8_t a, uint8_t b, uint8_t c) {
  int p = (int)a + (int)b - (int)c;
  int pa = abs(p - (int)a), pb = abs(p - (int)b), pc = abs(p - (int)c);
  if (pa <= pb && pa <= pc) return a;
  if (pb <= pc) return b;
  return c;
}

/* ---------------------------------------------------------------- PNG */

static int32_t png_decode(const uint8_t *data, int32_t len, jc_img_frame **frames_out,
                          int32_t *nframes_out) {
  if (len < 33 || memcmp(data, "\x89PNG\r\n\x1a\n", 8) != 0) return -1;
  int32_t pos = 8;
  int32_t w = 0, h = 0, bitdepth = 0, colortype = 0, interlace = 0;
  uint8_t pal[256 * 3], trns[256];
  int32_t pal_n = 0, trns_n = 0, has_trns = 0;
  uint16_t trns_gray = 0;
  int has_gray_trns = 0;
  ibuf idat;
  memset(&idat, 0, sizeof idat);
  while (pos + 12 <= len) {
    uint32_t clen = rd_be32(data + pos);
    const uint8_t *ctype = data + pos + 4;
    if ((int64_t)pos + 12 + (int64_t)clen > len) return -1;
    const uint8_t *cd = data + pos + 8;
    if (memcmp(ctype, "IHDR", 4) == 0) {
      if (clen < 13) return -1;
      w = (int32_t)rd_be32(cd);
      h = (int32_t)rd_be32(cd + 4);
      bitdepth = cd[8];
      colortype = cd[9];
      if (cd[10] != 0 || cd[11] != 0) return -1;
      interlace = cd[12];
      if (w <= 0 || h <= 0 || w > 32768 || h > 32768) return -1;
    } else if (memcmp(ctype, "PLTE", 4) == 0) {
      pal_n = (int32_t)(clen / 3);
      if (pal_n > 256) pal_n = 256;
      memcpy(pal, cd, (size_t)pal_n * 3);
    } else if (memcmp(ctype, "tRNS", 4) == 0) {
      has_trns = 1;
      if (colortype == 3) {
        trns_n = (int32_t)clen;
        if (trns_n > 256) trns_n = 256;
        memcpy(trns, cd, (size_t)trns_n);
      } else if (colortype == 0 && clen >= 2) {
        trns_gray = rd_be16(cd);
        has_gray_trns = 1;
      }
    } else if (memcmp(ctype, "IDAT", 4) == 0) {
      ibuf_put(&idat, cd, (int32_t)clen);
    } else if (memcmp(ctype, "IEND", 4) == 0) {
      break;
    }
    pos += (int32_t)clen + 12;
  }
  if (w == 0 || h == 0 || idat.len == 0 || interlace != 0) return -1;
  int32_t channels;
  switch (colortype) {
    case 0: channels = 1; break;
    case 2: channels = 3; break;
    case 3: channels = 1; break;
    case 4: channels = 2; break;
    case 6: channels = 4; break;
    default: return -1;
  }
  int32_t outlen = 0;
  uint8_t *raw = jc_zlib_inflate_bytes(idat.p, idat.len, &outlen);
  if (!raw || outlen < 0) return -1;
  int32_t bits_per_pixel = channels * bitdepth;
  int32_t bpp = (bits_per_pixel + 7) / 8;
  if (bpp < 1) bpp = 1;
  int32_t stride = (w * bits_per_pixel + 7) / 8;
  int32_t need = (stride + 1) * h;
  if (outlen < need) return -1;
  uint8_t *prev = (uint8_t *)img_alloc((size_t)stride + 8);
  uint8_t *row = (uint8_t *)img_alloc((size_t)stride + 8);
  uint32_t *out = (uint32_t *)img_alloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
  const uint8_t *sp = raw;
  for (int32_t y = 0; y < h; y++) {
    uint8_t filter = *sp++;
    for (int32_t i = 0; i < stride; i++) {
      uint8_t a = i >= bpp ? row[i - bpp] : 0;
      uint8_t b = prev[i];
      uint8_t c = i >= bpp ? prev[i - bpp] : 0;
      uint8_t x = sp[i];
      uint8_t v;
      switch (filter) {
        case 0: v = x; break;
        case 1: v = (uint8_t)(x + a); break;
        case 2: v = (uint8_t)(x + b); break;
        case 3: v = (uint8_t)(x + ((a + b) >> 1)); break;
        case 4: v = (uint8_t)(x + paeth(a, b, c)); break;
        default: return -1;
      }
      row[i] = v;
    }
    sp += stride;
    for (int32_t x = 0; x < w; x++) {
      uint32_t r = 0, g = 0, b = 0, a = 255;
      if (bitdepth < 8) {
        int32_t bitpos = x * bitdepth;
        int32_t shift = 8 - bitdepth - (bitpos & 7);
        uint32_t val = (row[bitpos >> 3] >> shift) & ((1u << bitdepth) - 1u);
        if (colortype == 3) {
          uint32_t idx = val;
          if ((int32_t)idx < pal_n) {
            r = pal[idx * 3]; g = pal[idx * 3 + 1]; b = pal[idx * 3 + 2];
          }
          a = (int32_t)idx < trns_n ? trns[idx] : 255;
        } else {
          uint32_t gray = val * 255u / ((1u << bitdepth) - 1u);
          r = g = b = gray;
          if (has_gray_trns) {
            uint32_t orig = val;
            if (orig == trns_gray) a = 0;
          }
        }
      } else if (bitdepth == 8) {
        const uint8_t *p = row + x * channels;
        if (colortype == 0) {
          r = g = b = p[0];
          if (has_gray_trns && p[0] == (trns_gray & 255)) a = 0;
        } else if (colortype == 2) {
          r = p[0]; g = p[1]; b = p[2];
        } else if (colortype == 3) {
          uint32_t idx = p[0];
          if ((int32_t)idx < pal_n) {
            r = pal[idx * 3]; g = pal[idx * 3 + 1]; b = pal[idx * 3 + 2];
          }
          a = (int32_t)idx < trns_n ? trns[idx] : 255;
        } else if (colortype == 4) {
          r = g = b = p[0]; a = p[1];
        } else {
          r = p[0]; g = p[1]; b = p[2]; a = p[3];
        }
      } else if (bitdepth == 16) {
        const uint8_t *p = row + x * channels * 2;
        if (colortype == 0) {
          r = g = b = p[0];
          if (has_gray_trns && rd_be16(p) == trns_gray) a = 0;
        } else if (colortype == 2) {
          r = p[0]; g = p[2]; b = p[4];
        } else if (colortype == 4) {
          r = g = b = p[0]; a = p[2];
        } else if (colortype == 6) {
          r = p[0]; g = p[2]; b = p[4]; a = p[6];
        } else {
          return -1;
        }
      } else {
        return -1;
      }
      out[y * w + x] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    memcpy(prev, row, (size_t)stride);
  }
  (void)has_trns;
  jc_img_frame *fr = (jc_img_frame *)img_alloc(sizeof(jc_img_frame));
  fr->w = w; fr->h = h; fr->delay = 0; fr->pix = out;
  *frames_out = fr;
  *nframes_out = 1;
  return JC_IMG_FMT_PNG;
}

static uint8_t *png_encode(const uint32_t *pix, int32_t w, int32_t h, int32_t *outlen) {
  int has_alpha = 0;
  for (int32_t i = 0; i < w * h; i++) if (((pix[i] >> 24) & 255) != 255) { has_alpha = 1; break; }
  int32_t channels = has_alpha ? 4 : 3;
  int32_t stride = w * channels;
  ibuf raw;
  memset(&raw, 0, sizeof raw);
  uint8_t *line = (uint8_t *)img_alloc((size_t)stride + 1);
  for (int32_t y = 0; y < h; y++) {
    line[0] = 0;
    for (int32_t x = 0; x < w; x++) {
      uint32_t v = pix[y * w + x];
      uint8_t *p = line + 1 + x * channels;
      p[0] = (uint8_t)(v >> 16);
      p[1] = (uint8_t)(v >> 8);
      p[2] = (uint8_t)v;
      if (has_alpha) p[3] = (uint8_t)(v >> 24);
    }
    ibuf_put(&raw, line, stride + 1);
  }
  int32_t zlen = 0;
  uint8_t *z = jc_deflate_data(raw.p, raw.len, NULL, 0, 6, 0, 0, &zlen);
  ibuf out;
  memset(&out, 0, sizeof out);
  ibuf_put(&out, "\x89PNG\r\n\x1a\n", 8);
  ibuf_be32(&out, 13); ibuf_put(&out, "IHDR", 4);
  ibuf_be32(&out, (uint32_t)w); ibuf_be32(&out, (uint32_t)h);
  ibuf_byte(&out, 8); ibuf_byte(&out, has_alpha ? 6 : 2);
  ibuf_byte(&out, 0); ibuf_byte(&out, 0); ibuf_byte(&out, 0);
  ibuf_be32(&out, crc32_bytes(out.p + out.len - 17, 17));
  ibuf_be32(&out, (uint32_t)zlen); ibuf_put(&out, "IDAT", 4);
  ibuf_put(&out, z, zlen);
  ibuf_be32(&out, crc32_bytes(out.p + out.len - (zlen + 4), zlen + 4));
  ibuf_be32(&out, 0); ibuf_put(&out, "IEND", 4);
  ibuf_be32(&out, crc32_bytes(out.p + out.len - 4, 4));
  *outlen = out.len;
  return out.p;
}

/* ---------------------------------------------------------------- BMP */

static int32_t bmp_decode(const uint8_t *data, int32_t len, jc_img_frame **frames_out,
                          int32_t *nframes_out) {
  if (len < 26 || data[0] != 'B' || data[1] != 'M') return -1;
  uint32_t offbits = rd_le32(data + 10);
  uint32_t hdr = rd_le32(data + 14);
  if (hdr < 12) return -1;
  int32_t w = 0, h = 0, bpp = 0, comp = 0;
  uint32_t rmask = 0, gmask = 0, bmask = 0, amask = 0;
  const uint8_t *pal = NULL;
  int32_t pal_entry = 0, pal_n = 0;
  int32_t top_down = 0;
  if (hdr == 12) {
    w = rd_le16(data + 18); h = rd_le16(data + 20); bpp = rd_le16(data + 24);
    pal_entry = 3; pal = data + 26;
  } else {
    if (len < 54) return -1;
    w = (int32_t)rd_le32(data + 18);
    h = (int32_t)rd_le32(data + 22);
    bpp = rd_le16(data + 28);
    comp = (int32_t)rd_le32(data + 30);
    if (h < 0) { h = -h; top_down = 1; }
    if (hdr >= 40) {
      uint32_t clrused = rd_le32(data + 46);
      pal_entry = 4;
      pal = data + 14 + hdr;
      if (clrused > 0) pal_n = (int32_t)clrused;
    }
    if (hdr >= 52) {
      rmask = rd_le32(data + 54); gmask = rd_le32(data + 58);
      bmask = rd_le32(data + 62); amask = rd_le32(data + 66);
    }
    if (hdr >= 56 && (rmask || gmask || bmask)) {
      /* V3/V4 masks already present */
    } else if (comp == 3 && len >= 66) {
      rmask = rd_le32(data + 54); gmask = rd_le32(data + 58); bmask = rd_le32(data + 62);
    }
  }
  if (w <= 0 || h <= 0 || w > 32768 || h > 32768) return -1;
  if (comp != 0 && comp != 3) return -1;
  if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 16 && bpp != 24 && bpp != 32) return -1;
  if (bpp <= 8 && pal_n == 0) pal_n = 1 << bpp;
  int32_t stride = ((w * bpp + 31) / 32) * 4;
  if ((int64_t)offbits + (int64_t)stride * h > len) return -1;
  uint32_t *out = (uint32_t *)img_alloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
  for (int32_t y = 0; y < h; y++) {
    int32_t sy = top_down ? y : (h - 1 - y);
    const uint8_t *row = data + offbits + (int64_t)sy * stride;
    for (int32_t x = 0; x < w; x++) {
      uint32_t r = 0, g = 0, b = 0, a = 255;
      if (bpp == 1 || bpp == 4 || bpp == 8) {
        uint32_t idx;
        if (bpp == 8) idx = row[x];
        else if (bpp == 4) idx = (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 15;
        else idx = (row[x >> 3] >> (7 - (x & 7))) & 1;
        if ((int32_t)idx < pal_n && pal) {
          if (pal_entry == 3) { b = pal[idx * 3]; g = pal[idx * 3 + 1]; r = pal[idx * 3 + 2]; }
          else { b = pal[idx * 4]; g = pal[idx * 4 + 1]; r = pal[idx * 4 + 2]; a = pal[idx * 4 + 3]; if (a == 0) a = 255; }
        }
      } else if (bpp == 24) {
        b = row[x * 3]; g = row[x * 3 + 1]; r = row[x * 3 + 2];
      } else if (bpp == 32) {
        b = row[x * 4]; g = row[x * 4 + 1]; r = row[x * 4 + 2]; a = row[x * 4 + 3];
        if (comp == 3 || (rmask | gmask | bmask | amask)) {
          uint32_t v = rd_le32(row + x * 4);
          if (rmask) r = (v & rmask) ? (uint32_t)(((v & rmask) >> __builtin_ctz(rmask)) * 255u / ((rmask >> __builtin_ctz(rmask)) ? (rmask >> __builtin_ctz(rmask)) : 1)) : 0;
          if (gmask) g = (v & gmask) ? (uint32_t)(((v & gmask) >> __builtin_ctz(gmask)) * 255u / ((gmask >> __builtin_ctz(gmask)) ? (gmask >> __builtin_ctz(gmask)) : 1)) : 0;
          if (bmask) b = (v & bmask) ? (uint32_t)(((v & bmask) >> __builtin_ctz(bmask)) * 255u / ((bmask >> __builtin_ctz(bmask)) ? (bmask >> __builtin_ctz(bmask)) : 1)) : 0;
          if (amask) a = (v & amask) ? (uint32_t)(((v & amask) >> __builtin_ctz(amask)) * 255u / ((amask >> __builtin_ctz(amask)) ? (amask >> __builtin_ctz(amask)) : 1)) : 0;
        }
      } else if (bpp == 16) {
        uint32_t v = rd_le16(row + x * 2);
        if (comp == 3 && (rmask | gmask | bmask)) {
          if (rmask) { int s = __builtin_ctz(rmask), n = 32 - __builtin_clz(rmask >> s); r = ((v & rmask) >> s) * 255u / ((1u << n) - 1); }
          if (gmask) { int s = __builtin_ctz(gmask), n = 32 - __builtin_clz(gmask >> s); g = ((v & gmask) >> s) * 255u / ((1u << n) - 1); }
          if (bmask) { int s = __builtin_ctz(bmask), n = 32 - __builtin_clz(bmask >> s); b = ((v & bmask) >> s) * 255u / ((1u << n) - 1); }
        } else {
          r = ((v >> 10) & 31) * 255 / 31;
          g = ((v >> 5) & 31) * 255 / 31;
          b = (v & 31) * 255 / 31;
        }
      }
      out[y * w + x] = (a << 24) | (r << 16) | (g << 8) | b;
    }
  }
  jc_img_frame *fr = (jc_img_frame *)img_alloc(sizeof(jc_img_frame));
  fr->w = w; fr->h = h; fr->delay = 0; fr->pix = out;
  *frames_out = fr; *nframes_out = 1;
  return JC_IMG_FMT_BMP;
}

static uint8_t *bmp_encode(const uint32_t *pix, int32_t w, int32_t h, int32_t *outlen) {
  int has_alpha = 0;
  for (int32_t i = 0; i < w * h; i++) if (((pix[i] >> 24) & 255) != 255) { has_alpha = 1; break; }
  int32_t bpp = has_alpha ? 32 : 24;
  int32_t stride = ((w * bpp + 31) / 32) * 4;
  int32_t data_size = stride * h;
  int32_t file_size = 54 + data_size;
  ibuf out; memset(&out, 0, sizeof out);
  ibuf_byte(&out, 'B'); ibuf_byte(&out, 'M');
  ibuf_le32(&out, (uint32_t)file_size);
  ibuf_le32(&out, 0); ibuf_le32(&out, 54);
  ibuf_le32(&out, 40);
  ibuf_le32(&out, (uint32_t)w); ibuf_le32(&out, (uint32_t)h);
  ibuf_le16(&out, 1); ibuf_le16(&out, (uint32_t)bpp);
  ibuf_le32(&out, 0); ibuf_le32(&out, (uint32_t)data_size);
  ibuf_le32(&out, 2835); ibuf_le32(&out, 2835);
  ibuf_le32(&out, 0); ibuf_le32(&out, 0);
  uint8_t *row = (uint8_t *)img_alloc((size_t)stride);
  for (int32_t y = h - 1; y >= 0; y--) {
    memset(row, 0, (size_t)stride);
    for (int32_t x = 0; x < w; x++) {
      uint32_t v = pix[y * w + x];
      uint8_t *p = row + x * (bpp / 8);
      p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16);
      if (bpp == 32) p[3] = (uint8_t)(v >> 24);
    }
    ibuf_put(&out, row, stride);
  }
  *outlen = out.len;
  return out.p;
}

/* ---------------------------------------------------------------- WBMP */

static int32_t wbmp_decode(const uint8_t *data, int32_t len, jc_img_frame **frames_out,
                           int32_t *nframes_out) {
  if (len < 4 || data[0] != 0) return -1;
  int32_t pos = 2;
  uint32_t w = 0, h = 0;
  int shift = 0;
  while (pos < len && (data[pos] & 0x80)) { w |= (uint32_t)(data[pos++] & 0x7f) << shift; shift += 7; }
  if (pos >= len) return -1;
  w |= (uint32_t)data[pos++] << shift;
  shift = 0;
  while (pos < len && (data[pos] & 0x80)) { h |= (uint32_t)(data[pos++] & 0x7f) << shift; shift += 7; }
  if (pos >= len) return -1;
  h |= (uint32_t)data[pos++] << shift;
  if (w == 0 || h == 0 || w > 32768 || h > 32768) return -1;
  int32_t stride = ((int32_t)w + 7) / 8;
  if (pos + stride * (int32_t)h > len) return -1;
  uint32_t *out = (uint32_t *)img_alloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
  for (uint32_t y = 0; y < h; y++) {
    const uint8_t *row = data + pos + (int64_t)y * stride;
    for (uint32_t x = 0; x < w; x++) {
      int bit = (row[x >> 3] >> (7 - (x & 7))) & 1;
      out[y * w + x] = bit ? 0xffffffffu : 0xff000000u;
    }
  }
  jc_img_frame *fr = (jc_img_frame *)img_alloc(sizeof(jc_img_frame));
  fr->w = (int32_t)w; fr->h = (int32_t)h; fr->delay = 0; fr->pix = out;
  *frames_out = fr; *nframes_out = 1;
  return JC_IMG_FMT_WBMP;
}

static void wbmp_uvarint(ibuf *b, uint32_t v) {
  uint8_t tmp[5]; int n = 0;
  tmp[n++] = (uint8_t)(v & 0x7f);
  v >>= 7;
  while (v) { tmp[n++] = (uint8_t)((v & 0x7f) | 0x80); v >>= 7; }
  for (int i = n - 1; i >= 0; i--) ibuf_byte(b, tmp[i]);
}

static uint8_t *wbmp_encode(const uint32_t *pix, int32_t w, int32_t h, int32_t *outlen) {
  ibuf out; memset(&out, 0, sizeof out);
  ibuf_byte(&out, 0); ibuf_byte(&out, 0);
  wbmp_uvarint(&out, (uint32_t)w); wbmp_uvarint(&out, (uint32_t)h);
  int32_t stride = (w + 7) / 8;
  uint8_t *row = (uint8_t *)img_alloc((size_t)stride);
  for (int32_t y = 0; y < h; y++) {
    memset(row, 0, (size_t)stride);
    for (int32_t x = 0; x < w; x++) {
      uint32_t v = pix[y * w + x];
      int lum = (((v >> 16) & 255) * 299 + ((v >> 8) & 255) * 587 + (v & 255) * 114) / 1000;
      int black = (((v >> 24) & 255) < 128) || lum < 128;
      if (!black) row[x >> 3] |= (uint8_t)(0x80 >> (x & 7));
    }
    ibuf_put(&out, row, stride);
  }
  *outlen = out.len;
  return out.p;
}

/* ---------------------------------------------------------------- GIF */

typedef struct {
  const uint8_t *p;
  int32_t len, pos;
  uint8_t cur;
  int32_t nbits;
} gif_bits;

static int32_t gif_read_code(gif_bits *b, int32_t size) {
  int32_t v = 0;
  for (int32_t i = 0; i < size; i++) {
    if (b->nbits == 0) {
      if (b->pos >= b->len) return -1;
      b->cur = b->p[b->pos++];
      b->nbits = 8;
    }
    v |= ((b->cur >> (8 - b->nbits)) & 1) << i;
    b->nbits--;
  }
  return v;
}

static int32_t gif_decode_lzw(const uint8_t *sub, int32_t sublen, int32_t min_code,
                              uint8_t *out, int32_t outcap) {
  int32_t clear = 1 << min_code, end = clear + 1;
  int32_t code_size = min_code + 1;
  int32_t next = end + 1;
  uint16_t prefix[4096];
  uint8_t suffix[4096];
  uint8_t stack[4096];
  for (int i = 0; i < clear; i++) { prefix[i] = 0; suffix[i] = (uint8_t)i; }
  gif_bits b;
  b.p = sub; b.len = sublen; b.pos = 0; b.cur = 0; b.nbits = 0;
  int32_t prev = -1, outn = 0;
  uint8_t first = 0;
  for (;;) {
    int32_t code = gif_read_code(&b, code_size);
    if (code < 0 || code == end) break;
    if (code == clear) {
      code_size = min_code + 1;
      next = end + 1;
      prev = -1;
      continue;
    }
    int32_t in = code;
    int32_t sp = 0;
    if (code >= next) {
      if (prev < 0) break;
      code = prev;
      stack[sp++] = first;
    } else if (code > 4095) {
      break;
    }
    int guard = 0;
    while (code >= clear && guard++ < 4096) {
      stack[sp++] = suffix[code];
      code = prefix[code];
      if (code == 0 && sp > 4095) break;
    }
    if (sp >= 4096) break;
    first = suffix[code];
    stack[sp++] = first;
    while (sp > 0) {
      if (outn < outcap) out[outn++] = stack[--sp];
      else sp--;
    }
    if (prev >= 0 && next < 4096) {
      prefix[next] = (uint16_t)prev;
      suffix[next] = first;
      next++;
      if (next == (1 << code_size) && code_size < 12) code_size++;
    }
    prev = in;
  }
  return outn;
}

static int32_t gif_decode(const uint8_t *data, int32_t len, jc_img_frame **frames_out,
                          int32_t *nframes_out) {
  if (len < 13 || (memcmp(data, "GIF87a", 6) != 0 && memcmp(data, "GIF89a", 6) != 0)) return -1;
  int32_t canvas_w = rd_le16(data + 6), canvas_h = rd_le16(data + 8);
  uint8_t packed = data[10];
  uint8_t global[256 * 3];
  int32_t global_n = 0;
  int32_t pos = 13;
  if (packed & 0x80) {
    global_n = 1 << ((packed & 7) + 1);
    if (pos + global_n * 3 > len) return -1;
    memcpy(global, data + pos, (size_t)global_n * 3);
    pos += global_n * 3;
  }
  uint32_t *canvas = (uint32_t *)img_alloc(sizeof(uint32_t) * (size_t)canvas_w * (size_t)canvas_h);
  for (int32_t i = 0; i < canvas_w * canvas_h; i++) canvas[i] = 0;
  jc_img_frame *frames = NULL;
  int32_t nframes = 0, fcap = 0;
  int32_t gce_trans = -1, gce_delay = 0;
  while (pos < len) {
    uint8_t intro = data[pos++];
    if (intro == 0x3b) break;
    if (intro == 0x21) {
      if (pos >= len) break;
      uint8_t label = data[pos++];
      if (label == 0xf9 && pos + 6 <= len) {
        uint8_t size = data[pos++];
        if (size >= 4 && pos + size + 1 <= len) {
          uint8_t flags = data[pos];
          gce_trans = (flags & 1) ? data[pos + 3] : -1;
          gce_delay = rd_le16(data + pos + 1) * 10;
        }
        pos += size;
        if (pos < len && data[pos] == 0) pos++;
      } else {
        while (pos < len) {
          uint8_t sz = data[pos++];
          if (sz == 0) break;
          pos += sz;
        }
      }
      continue;
    }
    if (intro != 0x2c) break;
    if (pos + 9 > len) break;
    int32_t ix = rd_le16(data + pos), iy = rd_le16(data + pos + 2);
    int32_t iw = rd_le16(data + pos + 4), ih = rd_le16(data + pos + 6);
    uint8_t ipacked = data[pos + 8];
    pos += 9;
    uint8_t pal[256 * 3];
    int32_t pal_n = global_n;
    memcpy(pal, global, sizeof pal);
    if (ipacked & 0x80) {
      pal_n = 1 << ((ipacked & 7) + 1);
      if (pos + pal_n * 3 > len) break;
      memcpy(pal, data + pos, (size_t)pal_n * 3);
      pos += pal_n * 3;
    }
    int interlace = (ipacked & 0x40) != 0;
    if (pos >= len) break;
    uint8_t min_code = data[pos++];
    ibuf sub; memset(&sub, 0, sizeof sub);
    while (pos < len) {
      uint8_t sz = data[pos++];
      if (sz == 0) break;
      if (pos + sz > len) { pos = len; break; }
      ibuf_put(&sub, data + pos, sz);
      pos += sz;
    }
    int32_t npix = iw * ih;
    uint8_t *indices = (uint8_t *)img_alloc((size_t)(npix > 0 ? npix : 1));
    int32_t got = gif_decode_lzw(sub.p, sub.len, min_code, indices, npix);
    if (got < npix) memset(indices + (got > 0 ? got : 0), 0, (size_t)(npix - (got > 0 ? got : 0)));
    if (nframes == fcap) {
      int32_t nc = fcap ? fcap * 2 : 4;
      jc_img_frame *nf = (jc_img_frame *)img_alloc(sizeof(jc_img_frame) * (size_t)nc);
      if (nframes > 0) memcpy(nf, frames, sizeof(jc_img_frame) * (size_t)nframes);
      frames = nf; fcap = nc;
    }
    frames[nframes].w = canvas_w; frames[nframes].h = canvas_h;
    frames[nframes].delay = gce_delay;
    frames[nframes].pix = (uint32_t *)img_alloc(sizeof(uint32_t) * (size_t)canvas_w * (size_t)canvas_h);
    memcpy(frames[nframes].pix, canvas, sizeof(uint32_t) * (size_t)canvas_w * (size_t)canvas_h);
    int32_t pass_start[4] = {0, 4, 2, 1}, pass_step[4] = {8, 8, 4, 2};
    int32_t row = 0;
    int passes = interlace ? 4 : 1;
    for (int32_t pass = 0; pass < passes; pass++) {
      int32_t y0 = interlace ? pass_start[pass] : 0;
      int32_t ys = interlace ? pass_step[pass] : 1;
      for (int32_t y = y0; y < ih; y += ys, row++) {
        if (y * iw >= npix) continue;
        for (int32_t x = 0; x < iw; x++) {
          if (row * iw + x >= npix) break;
          uint8_t idx = indices[row * iw + x];
          int32_t dx = ix + x, dy = iy + y;
          if (dx < 0 || dy < 0 || dx >= canvas_w || dy >= canvas_h) continue;
          if ((int32_t)idx == gce_trans) continue;
          uint32_t rgb = 0;
          if ((int32_t)idx < pal_n) rgb = 0xff000000u | ((uint32_t)pal[idx * 3] << 16) | ((uint32_t)pal[idx * 3 + 1] << 8) | pal[idx * 3 + 2];
          if (frames[nframes].pix[dy * canvas_w + dx] == 0 || (frames[nframes].pix[dy * canvas_w + dx] >> 24) != 0) {
            /* compose onto previous frame copy, preserving transparency */
          }
          frames[nframes].pix[dy * canvas_w + dx] = rgb;
          if ((int32_t)idx != gce_trans) canvas[dy * canvas_w + dx] = rgb;
        }
      }
    }
    nframes++;
    gce_trans = -1; gce_delay = 0;
  }
  if (nframes == 0) return -1;
  *frames_out = frames; *nframes_out = nframes;
  return JC_IMG_FMT_GIF;
}

typedef struct { uint8_t len; uint32_t code; } gif_code;

static uint8_t *gif_encode(const uint32_t *pix, int32_t w, int32_t h, int32_t *outlen) {
  uint32_t colors[256];
  int32_t ncolors = 0;
  int has_trans = 0;
  uint32_t palette[256];
  int32_t npal = 0;
  for (int32_t i = 0; i < w * h; i++) {
    uint32_t v = pix[i];
    if (((v >> 24) & 255) < 128) { has_trans = 1; continue; }
    uint32_t rgb = v & 0xffffff;
    int found = -1;
    for (int32_t j = 0; j < ncolors; j++) if (colors[j] == rgb) { found = j; break; }
    if (found < 0 && ncolors < (has_trans ? 255 : 256)) colors[ncolors++] = rgb;
  }
  if (has_trans) {
    palette[npal++] = 0;
  }
  for (int32_t i = 0; i < ncolors && npal < 256; i++) palette[npal++] = colors[i];
  if (ncolors == 0 && !has_trans) palette[npal++] = 0;
  int32_t transparent_idx = has_trans ? 0 : -1;
  if (has_trans && npal > 1) {
    /* index 0 remains transparent black */
  }
  /* If too many colors, fall back to a 6x6x6 web-safe palette. */
  if (ncolors >= (has_trans ? 255 : 256) && npal >= 255) {
    npal = 0;
    if (has_trans) palette[npal++] = 0;
    int32_t limit = has_trans ? 255 : 256;
    int32_t cube = 6 * 6 * 6;
    for (int32_t r = 0; r < 6 && npal < limit; r++)
      for (int32_t g = 0; g < 6 && npal < limit; g++)
        for (int32_t b = 0; b < 6 && npal < limit; b++)
          palette[npal++] = ((r * 51) << 16) | ((g * 51) << 8) | (b * 51);
    int32_t grays = limit - npal;
    for (int32_t i = 0; i < grays; i++) {
      int32_t v = (i * 255) / (grays > 1 ? grays - 1 : 1);
      palette[npal++] = (v << 16) | (v << 8) | v;
    }
  }
  int32_t bits = 1;
  while ((1 << bits) < npal && bits < 8) bits++;
  npal = 1 << bits;
  for (int32_t i = ncolors; i < npal; i++) palette[i] = 0;
  uint8_t *idx = (uint8_t *)img_alloc((size_t)w * (size_t)h);
  for (int32_t i = 0; i < w * h; i++) {
    uint32_t v = pix[i];
    if (((v >> 24) & 255) < 128) { idx[i] = (uint8_t)(transparent_idx >= 0 ? transparent_idx : 0); continue; }
    uint32_t rgb = v & 0xffffff;
    int best = 0; int bestd = 1 << 30;
    for (int32_t j = 0; j < npal; j++) {
      if ((int32_t)j == transparent_idx) continue;
      uint32_t c = palette[j];
      int dr = (int)((rgb >> 16) & 255) - (int)((c >> 16) & 255);
      int dg = (int)((rgb >> 8) & 255) - (int)((c >> 8) & 255);
      int db = (int)(rgb & 255) - (int)(c & 255);
      int d = dr * dr + dg * dg + db * db;
      if (d < bestd) { bestd = d; best = j; }
    }
    idx[i] = (uint8_t)best;
  }
  ibuf out; memset(&out, 0, sizeof out);
  ibuf_put(&out, "GIF89a", 6);
  ibuf_le16(&out, (uint32_t)w); ibuf_le16(&out, (uint32_t)h);
  ibuf_byte(&out, (uint8_t)(0x80 | ((bits - 1) << 4) | (bits - 1)));
  ibuf_byte(&out, 0); ibuf_byte(&out, 0);
  for (int32_t i = 0; i < npal; i++) {
    ibuf_byte(&out, (uint8_t)(palette[i] >> 16));
    ibuf_byte(&out, (uint8_t)(palette[i] >> 8));
    ibuf_byte(&out, (uint8_t)palette[i]);
  }
  if (has_trans) {
    ibuf_byte(&out, 0x21); ibuf_byte(&out, 0xf9); ibuf_byte(&out, 4);
    ibuf_byte(&out, 1); ibuf_le16(&out, 0); ibuf_byte(&out, 0); ibuf_byte(&out, 0);
  }
  ibuf_byte(&out, 0x2c);
  ibuf_le16(&out, 0); ibuf_le16(&out, 0); ibuf_le16(&out, (uint32_t)w); ibuf_le16(&out, (uint32_t)h);
  ibuf_byte(&out, 0);
  uint8_t min_code = (uint8_t)(bits < 2 ? 2 : bits);
  ibuf_byte(&out, min_code);
  /* LZW stream emitted as literal codes with periodic clear codes. */
  ibuf sub; memset(&sub, 0, sizeof sub);
  uint32_t bitbuf = 0; int32_t bitcnt = 0;
  int32_t code_size = min_code + 1;
  int32_t next = (1 << min_code) + 2;
  int32_t since_clear = 0;
  #define GIF_PUT(code, sz) do { \
    bitbuf |= ((uint32_t)(code) & ((1u << (sz)) - 1u)) << bitcnt; \
    bitcnt += (sz); \
    while (bitcnt >= 8) { ibuf_byte(&sub, (uint8_t)bitbuf); bitbuf >>= 8; bitcnt -= 8; } \
  } while (0)
  GIF_PUT(1 << min_code, code_size);
  for (int32_t i = 0; i < w * h; i++) {
    if (since_clear >= 250) {
      GIF_PUT(1 << min_code, code_size);
      code_size = min_code + 1;
      next = (1 << min_code) + 2;
      since_clear = 0;
    }
    GIF_PUT(idx[i], code_size);
    since_clear++;
    /* Decoder grows its table on each code; keep code_size consistent. */
    if (since_clear > 1) {
      next++;
      if (next == (1 << code_size) && code_size < 12) code_size++;
    }
  }
  GIF_PUT((1 << min_code) + 1, code_size);
  if (bitcnt > 0) ibuf_byte(&sub, (uint8_t)bitbuf);
  #undef GIF_PUT
  for (int32_t p = 0; p < sub.len; ) {
    int32_t n = sub.len - p;
    if (n > 255) n = 255;
    ibuf_byte(&out, (uint8_t)n);
    ibuf_put(&out, sub.p + p, n);
    p += n;
  }
  ibuf_byte(&out, 0);
  ibuf_byte(&out, 0x3b);
  *outlen = out.len;
  return out.p;
}

/* ---------------------------------------------------------------- JPEG */

typedef struct {
  uint8_t bits[17];
  uint8_t vals[257];
  int32_t nvals;
  int32_t maxcode[18];
  int32_t valoff[18];
  int32_t decode[512];
  int32_t decbits;
} jpeg_huff;

static void jpeg_build_huff(jpeg_huff *h) {
  int32_t code = 0, k = 0;
  memset(h->maxcode, 0, sizeof h->maxcode);
  memset(h->valoff, 0, sizeof h->valoff);
  for (int32_t len = 1; len <= 16; len++) {
    h->valoff[len] = k;
    if (h->bits[len]) {
      code += h->bits[len];
      h->maxcode[len] = code - 1;
      k += h->bits[len];
    } else {
      h->maxcode[len] = -1;
    }
    code <<= 1;
  }
  h->nvals = k;
  h->decbits = 0;
  for (int32_t len = 1; len <= 16; len++) {
    if (len > 9) break;
    h->decbits = len;
  }
  /* Build direct lookup table for codes up to 9 bits. */
  int32_t c = 0, idx = 0;
  for (int32_t i = 0; i < 512; i++) h->decode[i] = -1;
  for (int32_t len = 1; len <= 16; len++) {
    for (int32_t i = 0; i < h->bits[len]; i++, idx++, c++) {
      if (len <= 9) {
        int32_t shift = 9 - len;
        int32_t base = c << shift;
        for (int32_t j = 0; j < (1 << shift); j++) h->decode[base + j] = (idx << 5) | len;
      }
    }
    c <<= 1;
  }
}

typedef struct {
  const uint8_t *p;
  int32_t len, pos;
  uint32_t buf;
  int32_t nbits;
  int32_t eof;
} jpeg_bits;

static void jpeg_br_init(jpeg_bits *b, const uint8_t *p, int32_t len, int32_t pos) {
  b->p = p; b->len = len; b->pos = pos; b->buf = 0; b->nbits = 0; b->eof = 0;
}
static int32_t jpeg_br_bit(jpeg_bits *b) {
  if (b->nbits == 0) {
    if (b->pos >= b->len) { b->eof = 1; return 0; }
    uint8_t c = b->p[b->pos++];
    if (c == 0xff) {
      while (b->pos < b->len && b->p[b->pos] == 0xff) b->pos++;
      if (b->pos < b->len) {
        uint8_t m = b->p[b->pos];
        if (m == 0) { b->pos++; }
        else { /* marker reached */ b->pos--; b->eof = 1; return 0; }
      }
    }
    b->buf = c;
    b->nbits = 8;
  }
  b->nbits--;
  return (b->buf >> b->nbits) & 1;
}
static int32_t jpeg_br_bits(jpeg_bits *b, int32_t n) {
  int32_t v = 0;
  for (int32_t i = 0; i < n; i++) v = (v << 1) | jpeg_br_bit(b);
  return v;
}
static int32_t jpeg_huff_decode(jpeg_bits *b, jpeg_huff *h) {
  int32_t code = 0;
  for (int32_t len = 1; len <= 16; len++) {
    code = (code << 1) | jpeg_br_bit(b);
    if (b->eof) return -1;
    if (h->maxcode[len] >= 0 && code <= h->maxcode[len]) {
      int32_t idx = h->valoff[len] + (code - (h->maxcode[len] - h->bits[len] + 1));
      if (idx >= 0 && idx < h->nvals) return h->vals[idx];
    }
  }
  return -1;
}
static int32_t jpeg_extend(int32_t v, int32_t n) {
  if (n == 0) return 0;
  if (v < (1 << (n - 1))) v -= (1 << n) - 1;
  return v;
}

static void jpeg_idct(const int32_t *in, uint8_t *out, int32_t stride) {
  static double c[8][8];
  static int init = 0;
  if (!init) {
    for (int i = 0; i < 8; i++)
      for (int j = 0; j < 8; j++)
        c[i][j] = (j == 0 ? 1.0 / sqrt(2.0) : 1.0) * cos((2.0 * i + 1.0) * j * M_PI / 16.0) / 2.0;
    init = 1;
  }
  double tmp[64];
  for (int32_t y = 0; y < 8; y++)
    for (int32_t x = 0; x < 8; x++) {
      double s = 0;
      for (int32_t u = 0; u < 8; u++) s += c[x][u] * in[y * 8 + u];
      tmp[y * 8 + x] = s;
    }
  for (int32_t x = 0; x < 8; x++)
    for (int32_t y = 0; y < 8; y++) {
      double s = 0;
      for (int32_t v = 0; v < 8; v++) s += c[y][v] * tmp[v * 8 + x];
      int32_t val = (int32_t)floor(s + 128.5);
      if (val < 0) val = 0;
      if (val > 255) val = 255;
      out[y * stride + x] = (uint8_t)val;
    }
}

typedef struct {
  int32_t id, h, v, tq;
  int32_t dht_dc, dht_ac;
  int32_t bw, bh;
  uint8_t *plane;
  int32_t pw, ph;
} jpeg_comp;

static int32_t jpeg_decode(const uint8_t *data, int32_t len, jc_img_frame **frames_out,
                           int32_t *nframes_out) {
  if (len < 4 || data[0] != 0xff || data[1] != 0xd8) return -1;
  uint8_t qt[4][64];
  int32_t hasq[4] = {0, 0, 0, 0};
  jpeg_huff hdc[4], hac[4];
  memset(hdc, 0, sizeof hdc); memset(hac, 0, sizeof hac);
  int32_t ncomp = 0, w = 0, h = 0;
  jpeg_comp comps[4];
  memset(comps, 0, sizeof comps);
  int32_t restart_interval = 0;
  int32_t pos = 2;
  int32_t scan_left = 0;
  while (pos < len) {
    if (data[pos] != 0xff) { pos++; continue; }
    while (pos < len && data[pos] == 0xff) pos++;
    if (pos >= len) break;
    uint8_t marker = data[pos++];
    if (marker == 0xd9) break;
    if (marker == 0xd8 || marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
    if (pos + 2 > len) break;
    int32_t seglen = (data[pos] << 8) | data[pos + 1];
    if (seglen < 2 || pos + seglen > len) break;
    const uint8_t *seg = data + pos + 2;
    int32_t slen = seglen - 2;
    if (marker == 0xdb) {
      int32_t p = 0;
      while (p < slen) {
        uint8_t pq = seg[p] >> 4, tq = seg[p] & 15;
        p++;
        if (tq >= 4) break;
        if (pq == 0 && p + 64 <= slen) {
          for (int i = 0; i < 64; i++) qt[tq][i] = seg[p + i];
          p += 64; hasq[tq] = 1;
        } else if (pq == 1 && p + 128 <= slen) {
          for (int i = 0; i < 64; i++) qt[tq][i] = (uint8_t)(seg[p + i * 2] << 8 | seg[p + i * 2 + 1]);
          p += 128; hasq[tq] = 1;
        } else break;
      }
    } else if (marker == 0xc4) {
      int32_t p = 0;
      while (p + 17 <= slen) {
        uint8_t tc = seg[p] >> 4, th = seg[p] & 15;
        p++;
        if (th >= 4) break;
        jpeg_huff *hh = tc == 0 ? &hdc[th] : &hac[th];
        memset(hh, 0, sizeof *hh);
        int32_t sum = 0;
        for (int i = 1; i <= 16; i++) { hh->bits[i] = seg[p++]; sum += hh->bits[i]; }
        if (sum > 256 || p + sum > slen) break;
        for (int i = 0; i < sum; i++) hh->vals[i] = seg[p++];
        jpeg_build_huff(hh);
      }
    } else if (marker == 0xc0 || marker == 0xc1) {
      if (slen < 6) break;
      int32_t prec = seg[0];
      if (prec != 8) break;
      h = (seg[1] << 8) | seg[2];
      w = (seg[3] << 8) | seg[4];
      ncomp = seg[5];
      if (ncomp < 1 || ncomp > 4 || slen < 6 + ncomp * 3) break;
      for (int32_t i = 0; i < ncomp; i++) {
        comps[i].id = seg[6 + i * 3];
        comps[i].h = seg[7 + i * 3] >> 4;
        comps[i].v = seg[7 + i * 3] & 15;
        comps[i].tq = seg[8 + i * 3];
        comps[i].dht_dc = 0; comps[i].dht_ac = 0;
        if (comps[i].h < 1 || comps[i].h > 4 || comps[i].v < 1 || comps[i].v > 4) break;
      }
    } else if (marker == 0xc2) {
      /* Progressive JPEG is not supported. */
      return -1;
    } else if (marker == 0xdd) {
      if (slen >= 2) restart_interval = (seg[0] << 8) | seg[1];
    } else if (marker == 0xda) {
      if (ncomp == 0 || slen < 1) break;
      int32_t ns = seg[0];
      if (ns < 1 || ns > 4 || slen < 1 + ns * 2 + 3) break;
      int32_t scan_comp[4] = {-1, -1, -1, -1};
      for (int32_t i = 0; i < ns; i++) {
        int32_t cid = seg[1 + i * 2];
        int32_t td = seg[2 + i * 2] >> 4, ta = seg[2 + i * 2] & 15;
        int found = -1;
        for (int32_t j = 0; j < ncomp; j++) if (comps[j].id == cid) { found = j; break; }
        if (found < 0) break;
        scan_comp[i] = found;
        comps[found].dht_dc = td; comps[found].dht_ac = ta;
      }
      int maxH = 1, maxV = 1;
      for (int32_t i = 0; i < ncomp; i++) { if (comps[i].h > maxH) maxH = comps[i].h; if (comps[i].v > maxV) maxV = comps[i].v; }
      int32_t mcu_w = (w + maxH * 8 - 1) / (maxH * 8);
      int32_t mcu_h = (h + maxV * 8 - 1) / (maxV * 8);
      for (int32_t i = 0; i < ncomp; i++) {
        comps[i].bw = mcu_w * comps[i].h;
        comps[i].bh = mcu_h * comps[i].v;
        comps[i].pw = comps[i].bw * 8;
        comps[i].ph = comps[i].bh * 8;
        comps[i].plane = (uint8_t *)img_alloc((size_t)comps[i].pw * (size_t)comps[i].ph);
      }
      jpeg_bits br;
      jpeg_br_init(&br, data, len, pos + seglen);
      int32_t dc_pred[4] = {0, 0, 0, 0};
      int32_t mcu_count = 0;
      for (int32_t my = 0; my < mcu_h; my++) {
        for (int32_t mx = 0; mx < mcu_w; mx++) {
          if (restart_interval > 0 && mcu_count > 0 && (mcu_count % restart_interval) == 0) {
            br.nbits = 0;
            while (br.pos < br.len) {
              if (br.p[br.pos] == 0xff && br.pos + 1 < br.len && br.p[br.pos + 1] >= 0xd0 && br.p[br.pos + 1] <= 0xd7) {
                br.pos += 2; break;
              }
              br.pos++;
            }
            for (int i = 0; i < 4; i++) dc_pred[i] = 0;
          }
          for (int32_t si = 0; si < ns; si++) {
            int32_t ci = scan_comp[si];
            jpeg_comp *cp = &comps[ci];
            for (int32_t by = 0; by < cp->v; by++) {
              for (int32_t bx = 0; bx < cp->h; bx++) {
                int32_t blk[64];
                memset(blk, 0, sizeof blk);
                int32_t cat = jpeg_huff_decode(&br, &hdc[cp->dht_dc]);
                if (cat < 0 || cat > 16) return -1;
                int32_t diff = jpeg_extend(jpeg_br_bits(&br, cat), cat);
                dc_pred[ci] += diff;
                if (!hasq[cp->tq]) return -1;
                blk[0] = dc_pred[ci] * qt[cp->tq][0];
                const uint8_t *zig = (const uint8_t *)"\x00\x01\x08\x10\x09\x02\x03\x0a\x11\x18\x20\x19\x12\x0b\x04\x05\x0c\x13\x1a\x21\x28\x30\x29\x22\x1b\x14\x0d\x06\x07\x0e\x15\x1c\x23\x2a\x31\x38\x39\x32\x2b\x24\x1d\x16\x0f\x17\x1e\x25\x2c\x33\x3a\x3b\x34\x2d\x26\x1f\x27\x2e\x35\x3c\x3d\x36\x2f\x37\x3e\x3f";
                int32_t k = 1;
                while (k < 64) {
                  int32_t rs = jpeg_huff_decode(&br, &hac[cp->dht_ac]);
                  if (rs < 0) return -1;
                  if (rs == 0) break;
                  int32_t r = rs >> 4, s = rs & 15;
                  if (rs == 0xf0) { k += 16; continue; }
                  if (s == 0 || k + r >= 64) break;
                  k += r;
                  int32_t v = jpeg_extend(jpeg_br_bits(&br, s), s);
                  blk[zig[k]] = v * qt[cp->tq][zig[k]];
                  k++;
                }
                uint8_t outblk[64];
                uint8_t stride = 8;
                jpeg_idct(blk, outblk, stride);
                int32_t px = (mx * cp->h + bx) * 8;
                int32_t py = (my * cp->v + by) * 8;
                for (int32_t yy = 0; yy < 8; yy++) {
                  if (py + yy >= cp->ph) break;
                  memcpy(cp->plane + (py + yy) * cp->pw + px, outblk + yy * 8, 8);
                }
              }
            }
          }
          mcu_count++;
          if (br.eof) { my = mcu_h; break; }
        }
      }
      pos = br.pos;
      if (pos < len) {
        /* scan to next marker */
        while (pos < len) {
          if (data[pos++] == 0xff) {
            while (pos < len && data[pos] == 0xff) pos++;
            if (pos < len && data[pos] == 0) { pos++; continue; }
            pos--;
            break;
          }
        }
      }
      continue;
    }
    pos += seglen;
  }
  if (ncomp == 0 || w <= 0 || h <= 0) return -1;
  uint32_t *out = (uint32_t *)img_alloc(sizeof(uint32_t) * (size_t)w * (size_t)h);
  int maxH = 1, maxV = 1;
  for (int32_t i = 0; i < ncomp; i++) { if (comps[i].h > maxH) maxH = comps[i].h; if (comps[i].v > maxV) maxV = comps[i].v; }
  for (int32_t y = 0; y < h; y++) {
    for (int32_t x = 0; x < w; x++) {
      int32_t sx = x * maxH / maxH;
      int32_t sy = y * maxV / maxV;
      (void)sx; (void)sy;
      uint8_t vals[4];
      for (int32_t c = 0; c < ncomp; c++) {
        jpeg_comp *cp = &comps[c];
        int32_t cx = x * cp->h / maxH;
        int32_t cy = y * cp->v / maxV;
        if (cx >= cp->pw) cx = cp->pw - 1;
        if (cy >= cp->ph) cy = cp->ph - 1;
        vals[c] = cp->plane[cy * cp->pw + cx];
      }
      uint32_t r, g, b;
      if (ncomp == 1) {
        r = g = b = vals[0];
      } else {
        double Y = vals[0], Cb = vals[1] - 128.0, Cr = vals[2] - 128.0;
        int rr = (int)floor(Y + 1.402 * Cr + 0.5);
        int gg = (int)floor(Y - 0.344136 * Cb - 0.714136 * Cr + 0.5);
        int bb = (int)floor(Y + 1.772 * Cb + 0.5);
        if (rr < 0) rr = 0; if (rr > 255) rr = 255;
        if (gg < 0) gg = 0; if (gg > 255) gg = 255;
        if (bb < 0) bb = 0; if (bb > 255) bb = 255;
        r = (uint32_t)rr; g = (uint32_t)gg; b = (uint32_t)bb;
      }
      out[y * w + x] = 0xff000000u | (r << 16) | (g << 8) | b;
    }
  }
  jc_img_frame *fr = (jc_img_frame *)img_alloc(sizeof(jc_img_frame));
  fr->w = w; fr->h = h; fr->delay = 0; fr->pix = out;
  *frames_out = fr; *nframes_out = 1;
  return JC_IMG_FMT_JPEG;
}

/* Baseline JPEG encoder with 4:4:4 sampling and simple custom Huffman tables. */
typedef struct { uint8_t *p; int32_t len, cap; uint32_t buf; int32_t nbits; } jpeg_bw;
static void jbw_byte(jpeg_bw *b, uint8_t v) {
  if (b->len == b->cap) {
    int32_t cap = b->cap ? b->cap * 2 : 1024;
    uint8_t *np = (uint8_t *)img_alloc((size_t)cap);
    if (b->len > 0) memcpy(np, b->p, (size_t)b->len);
    b->p = np; b->cap = cap;
  }
  b->p[b->len++] = v;
}
static void jbw_bits(jpeg_bw *b, uint32_t v, int32_t n) {
  for (int32_t i = n - 1; i >= 0; i--) {
    b->buf = (b->buf << 1) | ((v >> i) & 1u);
    b->nbits++;
    if (b->nbits == 8) {
      uint8_t c = (uint8_t)b->buf;
      jbw_byte(b, c);
      if (c == 0xff) jbw_byte(b, 0);
      b->buf = 0; b->nbits = 0;
    }
  }
}
static void jbw_flush(jpeg_bw *b) {
  if (b->nbits > 0) {
    jbw_bits(b, (1u << (8 - b->nbits)) - 1u, 8 - b->nbits);
  }
}

typedef struct { uint16_t len[256]; uint16_t code[256]; uint8_t huffval[256]; int32_t n; } jenc_huff;
static void jenc_build(jenc_huff *h, const uint8_t *syms, int32_t n, int32_t bitslen) {
  memset(h, 0, sizeof *h);
  h->n = n;
  for (int32_t i = 0; i < n; i++) { h->len[syms[i]] = (uint16_t)bitslen; h->huffval[i] = syms[i]; }
  uint32_t code = 0;
  for (int32_t l = 1; l <= 16; l++) {
    for (int32_t i = 0; i < n; i++) {
      if (h->len[syms[i]] == l) h->code[syms[i]] = (uint16_t)code++;
    }
    code <<= 1;
  }
}
static const uint8_t jpeg_zigzag[64] = {
  0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,
  12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
  35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
  58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};
static const uint8_t jpeg_std_luma_q[64] = {
  16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55,
  14,13,16,24,40,57,69,56, 14,17,22,29,51,87,80,62,
  18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92,
  49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99
};
static const uint8_t jpeg_std_chroma_q[64] = {
  17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99,
  24,26,56,99,99,99,99,99, 47,66,99,99,99,99,99,99,
  99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99,
  99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99
};

static int32_t jpeg_cat(int32_t v) {
  if (v < 0) v = -v;
  int32_t n = 0;
  while (v) { n++; v >>= 1; }
  return n;
}
static void jpeg_fdct(const double *in, double *out) {
  static double c[8][8];
  static int init = 0;
  if (!init) {
    for (int i = 0; i < 8; i++)
      for (int j = 0; j < 8; j++)
        c[i][j] = (j == 0 ? 1.0 / sqrt(2.0) : 1.0) * cos((2.0 * i + 1.0) * j * M_PI / 16.0) / 2.0;
    init = 1;
  }
  double tmp[64];
  for (int32_t y = 0; y < 8; y++)
    for (int32_t u = 0; u < 8; u++) {
      double s = 0;
      for (int32_t x = 0; x < 8; x++) s += in[y * 8 + x] * c[x][u];
      tmp[y * 8 + u] = s;
    }
  for (int32_t u = 0; u < 8; u++)
    for (int32_t v = 0; v < 8; v++) {
      double s = 0;
      for (int32_t y = 0; y < 8; y++) s += tmp[y * 8 + u] * c[y][v];
      out[v * 8 + u] = s;
    }
}
static void jpeg_write_block(jpeg_bw *bw, const double *src, const uint8_t *q, int32_t *dc_pred,
                             jenc_huff *hd, jenc_huff *ha) {
  double dct[64];
  jpeg_fdct(src, dct);
  int32_t coef[64];
  for (int32_t i = 0; i < 64; i++) {
    int32_t z = jpeg_zigzag[i];
    int32_t val = (int32_t)floor(dct[z] / (double)(q[i] ? q[i] : 1) + (dct[z] >= 0 ? 0.5 : -0.5));
    coef[i] = val;
  }
  int32_t diff = coef[0] - *dc_pred;
  *dc_pred = coef[0];
  int32_t cat = jpeg_cat(diff);
  if (cat > 11) cat = 11;
  jbw_bits(bw, hd->code[cat], hd->len[cat]);
  if (cat > 0) {
    int32_t bits = diff < 0 ? diff + (1 << cat) - 1 : diff;
    jbw_bits(bw, (uint32_t)bits & ((1u << cat) - 1u), cat);
  }
  int32_t run = 0;
  for (int32_t i = 1; i < 64; i++) {
    int32_t v = coef[i];
    if (v == 0) { run++; continue; }
    while (run >= 16) {
      jbw_bits(bw, ha->code[0xf0], ha->len[0xf0]);
      run -= 16;
    }
    int32_t s = jpeg_cat(v);
    if (s > 10) s = 10;
    int32_t sym = (run << 4) | s;
    jbw_bits(bw, ha->code[sym], ha->len[sym]);
    int32_t bits = v < 0 ? v + (1 << s) - 1 : v;
    jbw_bits(bw, (uint32_t)bits & ((1u << s) - 1u), s);
    run = 0;
  }
  if (run > 0) jbw_bits(bw, ha->code[0x00], ha->len[0x00]);
}

static uint8_t *jpeg_encode(const uint32_t *pix, int32_t w, int32_t h, int32_t *outlen, int32_t quality) {
  if (quality <= 0) quality = 75;
  if (quality > 100) quality = 100;
  int32_t scale = quality < 50 ? 5000 / quality : 200 - quality * 2;
  uint8_t ql[64], qc[64];
  for (int i = 0; i < 64; i++) {
    int32_t vl = (jpeg_std_luma_q[i] * scale + 50) / 100;
    int32_t vc = (jpeg_std_chroma_q[i] * scale + 50) / 100;
    if (vl < 1) vl = 1; if (vl > 255) vl = 255;
    if (vc < 1) vc = 1; if (vc > 255) vc = 255;
    ql[i] = (uint8_t)vl; qc[i] = (uint8_t)vc;
  }
  /* Custom uniform Huffman tables: DC 0..11 (4 bits), AC symbols (8 bits). */
  jenc_huff hd, ha;
  uint8_t dc_syms[12];
  for (int i = 0; i < 12; i++) dc_syms[i] = (uint8_t)i;
  jenc_build(&hd, dc_syms, 12, 4);
  uint8_t ac_syms[256]; int32_t nac = 0;
  ac_syms[nac++] = 0x00;
  for (int sym = 0x01; sym <= 0xef; sym++) {
    int run = sym >> 4, size = sym & 15;
    if (size >= 1 && size <= 10) ac_syms[nac++] = (uint8_t)sym;
    else if (sym == 0xf0) ac_syms[nac++] = 0xf0;
  }
  /* ensure 0xF0 present (it falls outside 0x01..0xef) */
  ac_syms[nac++] = 0xf0;
  jenc_build(&ha, ac_syms, nac, 8);

  ibuf out; memset(&out, 0, sizeof out);
  ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xd8);
  ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xe0);
  ibuf_be16(&out, 16); ibuf_put(&out, "JFIF\0", 5);
  ibuf_byte(&out, 1); ibuf_byte(&out, 1); ibuf_byte(&out, 1);
  ibuf_be16(&out, 1); ibuf_be16(&out, 1); ibuf_byte(&out, 0); ibuf_byte(&out, 0);
  /* DQT */
  ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xdb);
  ibuf_be16(&out, 2 + 65 * 2);
  ibuf_byte(&out, 0);
  for (int i = 0; i < 64; i++) ibuf_byte(&out, ql[i]);
  ibuf_byte(&out, 1);
  for (int i = 0; i < 64; i++) ibuf_byte(&out, qc[i]);
  /* SOF0 */
  ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xc0);
  ibuf_be16(&out, 17);
  ibuf_byte(&out, 8);
  ibuf_be16(&out, (uint32_t)h); ibuf_be16(&out, (uint32_t)w);
  ibuf_byte(&out, 3);
  ibuf_byte(&out, 1); ibuf_byte(&out, 0x11); ibuf_byte(&out, 0);
  ibuf_byte(&out, 2); ibuf_byte(&out, 0x11); ibuf_byte(&out, 1);
  ibuf_byte(&out, 3); ibuf_byte(&out, 0x11); ibuf_byte(&out, 1);
  /* DHT: DC0, DC1, AC0, AC1 all same uniform tables */
  for (int t = 0; t < 4; t++) {
    jenc_huff *hh = (t < 2) ? &hd : &ha;
    int isdc = (t < 2);
    ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xc4);
    int32_t hlen = 1 + 16 + hh->n;
    ibuf_be16(&out, (uint32_t)(hlen + 2));
    ibuf_byte(&out, (uint8_t)((isdc ? 0 : 1) << 4 | (t & 1)));
    int32_t rem = hh->n;
    for (int l = 1; l <= 16; l++) {
      int32_t cnt = 0;
      if (isdc ? l == 4 : l == 8) cnt = rem;
      ibuf_byte(&out, (uint8_t)cnt);
      rem -= cnt;
    }
    ibuf_put(&out, hh->huffval, hh->n);
  }
  /* SOS */
  ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xda);
  ibuf_be16(&out, 12);
  ibuf_byte(&out, 3);
  ibuf_byte(&out, 1); ibuf_byte(&out, 0x00);
  ibuf_byte(&out, 2); ibuf_byte(&out, 0x11);
  ibuf_byte(&out, 3); ibuf_byte(&out, 0x11);
  ibuf_byte(&out, 0); ibuf_byte(&out, 63); ibuf_byte(&out, 0);

  jpeg_bw bw; memset(&bw, 0, sizeof bw);
  int32_t dc_y = 0, dc_cb = 0, dc_cr = 0;
  int32_t bw_blocks = (w + 7) / 8, bh_blocks = (h + 7) / 8;
  double yblk[64], cbblk[64], crblk[64];
  for (int32_t by = 0; by < bh_blocks; by++) {
    for (int32_t bx = 0; bx < bw_blocks; bx++) {
      for (int32_t yy = 0; yy < 8; yy++) {
        for (int32_t xx = 0; xx < 8; xx++) {
          int32_t px = bx * 8 + xx, py = by * 8 + yy;
          if (px >= w) px = w - 1;
          if (py >= h) py = h - 1;
          uint32_t v = pix[py * w + px];
          double r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
          double y = 0.299 * r + 0.587 * g + 0.114 * b;
          double cb = -0.168736 * r - 0.331264 * g + 0.5 * b + 128.0;
          double cr = 0.5 * r - 0.418688 * g - 0.081312 * b + 128.0;
          yblk[yy * 8 + xx] = y - 128.0;
          cbblk[yy * 8 + xx] = cb - 128.0;
          crblk[yy * 8 + xx] = cr - 128.0;
        }
      }
      jpeg_write_block(&bw, yblk, ql, &dc_y, &hd, &ha);
      jpeg_write_block(&bw, cbblk, qc, &dc_cb, &hd, &ha);
      jpeg_write_block(&bw, crblk, qc, &dc_cr, &hd, &ha);
    }
  }
  jbw_flush(&bw);
  ibuf_put(&out, bw.p, bw.len);
  ibuf_byte(&out, 0xff); ibuf_byte(&out, 0xd9);
  *outlen = out.len;
  return out.p;
}

/* ------------------------------------------------------------ dispatch */

int32_t jc_codec_detect(const uint8_t *data, int32_t len) {
  if (len >= 8 && memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0) return JC_IMG_FMT_PNG;
  if (len >= 3 && data[0] == 0xff && data[1] == 0xd8 && data[2] == 0xff) return JC_IMG_FMT_JPEG;
  if (len >= 6 && (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0)) return JC_IMG_FMT_GIF;
  if (len >= 2 && data[0] == 'B' && data[1] == 'M') return JC_IMG_FMT_BMP;
  if (len >= 4 && data[0] == 0 && data[1] == 0) return JC_IMG_FMT_WBMP;
  return JC_IMG_FMT_UNKNOWN;
}

int32_t jc_codec_decode(const uint8_t *data, int32_t len, int32_t *fmt_out,
                        jc_img_frame **frames_out, int32_t *nframes_out) {
  *frames_out = NULL; *nframes_out = 0;
  int32_t fmt = jc_codec_detect(data, len);
  int32_t rc = -1;
  switch (fmt) {
    case JC_IMG_FMT_PNG: rc = png_decode(data, len, frames_out, nframes_out); break;
    case JC_IMG_FMT_JPEG: rc = jpeg_decode(data, len, frames_out, nframes_out); break;
    case JC_IMG_FMT_GIF: rc = gif_decode(data, len, frames_out, nframes_out); break;
    case JC_IMG_FMT_BMP: rc = bmp_decode(data, len, frames_out, nframes_out); break;
    case JC_IMG_FMT_WBMP: rc = wbmp_decode(data, len, frames_out, nframes_out); break;
    default: break;
  }
  if (fmt_out) *fmt_out = rc >= 0 ? rc : fmt;
  return rc;
}

uint8_t *jc_codec_encode(int32_t fmt, const uint32_t *pix, int32_t w, int32_t h,
                         int32_t *outlen, int32_t quality) {
  switch (fmt) {
    case JC_IMG_FMT_PNG: return png_encode(pix, w, h, outlen);
    case JC_IMG_FMT_JPEG: return jpeg_encode(pix, w, h, outlen, quality);
    case JC_IMG_FMT_GIF: return gif_encode(pix, w, h, outlen);
    case JC_IMG_FMT_BMP: return bmp_encode(pix, w, h, outlen);
    case JC_IMG_FMT_WBMP: return wbmp_encode(pix, w, h, outlen);
    default: *outlen = -1; return NULL;
  }
}
