/* java.nio charsets, java.nio.file basics, ByteBuffer and java.util.Base64. */
#include "jc.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#define jc_mkdir(p) _mkdir(p)
#else
#define jc_mkdir(p) mkdir(p, 0777)
#endif

static char *to_utf8(int64_t s) {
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

static int64_t str_cstr(const char *b) { return jc_string_from_utf8(b, (int32_t)strlen(b)); }
static jc_array *A(int64_t v) { return (jc_array *)(intptr_t)v; }

/* ------------------------------------------------------------ charsets */

static const char *charset_names[6] = {"UTF-8", "UTF-16", "ISO-8859-1", "US-ASCII",
                                       "UTF-16BE", "UTF-16LE"};

int64_t jc_charset(int32_t id) {
  static int64_t cache[6];
  if (id < 0) id = 0;
  if (id > 5) id = 0;
  if (cache[id] == 0) {
    jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/charset/Charset"));
    *(int64_t *)((char *)o + 8) = str_cstr(charset_names[id]);
    cache[id] = (int64_t)(intptr_t)o;
  }
  return cache[id];
}

int64_t jc_charset_name(int64_t cs) {
  if (cs == 0) jc_throw_null();
  return *(int64_t *)((char *)(intptr_t)cs + 8);
}

static const char *charset_of(int64_t cs) {
  if (cs == 0) return "UTF-8";
  int64_t name = *(int64_t *)((char *)(intptr_t)cs + 8);
  return name != 0 ? to_utf8(name) : "UTF-8";
}

/* encode_charset converts UTF-16 text to bytes with the requested charset. */
static char *encode_charset(const jc_string *str, const char *charset, int32_t *outLen) {
  if (strcmp(charset, "ISO-8859-1") == 0 || strcmp(charset, "US-ASCII") == 0) {
    char *out = (char *)GC_MALLOC((size_t)str->length + 1);
    for (int32_t i = 0; i < str->length; i++) {
      uint16_t c = str->chars[i];
      out[i] = (c < 256 && (charset[0] == 'I' || c < 128)) ? (char)c : '?';
    }
    *outLen = str->length;
    return out;
  }
  if (strcmp(charset, "UTF-16BE") == 0 || strcmp(charset, "UTF-16LE") == 0 ||
      strcmp(charset, "UTF-16") == 0) {
    int le = strcmp(charset, "UTF-16LE") == 0;
    int bom = strcmp(charset, "UTF-16") == 0;
    int32_t n = str->length;
    char *out = (char *)GC_MALLOC((size_t)n * 2 + 2);
    int32_t k = 0;
    if (bom) {
      out[k++] = (char)0xFE;
      out[k++] = (char)0xFF;
    }
    for (int32_t i = 0; i < n; i++) {
      uint16_t c = str->chars[i];
      if (le) {
        out[k++] = (char)(c & 0xFF);
        out[k++] = (char)(c >> 8);
      } else {
        out[k++] = (char)(c >> 8);
        out[k++] = (char)(c & 0xFF);
      }
    }
    *outLen = k;
    return out;
  }
  /* UTF-8 */
  size_t cap = (size_t)str->length * 3 + 1;
  char *out = (char *)GC_MALLOC(cap);
  size_t k = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) {
      out[k++] = (char)c;
    } else if (c < 0x800) {
      out[k++] = (char)(0xC0 | (c >> 6));
      out[k++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[k++] = (char)(0xE0 | (c >> 12));
      out[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[k++] = (char)(0x80 | (c & 0x3F));
    }
  }
  *outLen = (int32_t)k;
  return out;
}

/* decode_charset converts bytes to a Java string. */
static int64_t decode_charset(const char *data, int32_t len, const char *charset) {
  if (strcmp(charset, "ISO-8859-1") == 0 || strcmp(charset, "US-ASCII") == 0) {
    char *out = (char *)GC_MALLOC((size_t)len * 2 + 1);
    int32_t k = 0;
    for (int32_t i = 0; i < len; i++) {
      uint8_t c = (uint8_t)data[i];
      if (c < 0x80) {
        out[k++] = (char)c;
      } else {
        out[k++] = (char)(0xC0 | (c >> 6));
        out[k++] = (char)(0x80 | (c & 0x3F));
      }
    }
    return jc_string_from_utf8(out, k);
  }
  if (strcmp(charset, "UTF-16BE") == 0 || strcmp(charset, "UTF-16LE") == 0 ||
      strcmp(charset, "UTF-16") == 0) {
    int le = strcmp(charset, "UTF-16LE") == 0;
    int pos = 0;
    if (strcmp(charset, "UTF-16") == 0 && len >= 2) {
      if ((uint8_t)data[0] == 0xFE && (uint8_t)data[1] == 0xFF) {
        pos = 2;
      } else if ((uint8_t)data[0] == 0xFF && (uint8_t)data[1] == 0xFE) {
        pos = 2;
        le = 1;
      }
    }
    char *out = (char *)GC_MALLOC((size_t)len * 2 + 1);
    int32_t k = 0;
    for (int32_t i = pos; i + 1 < len; i += 2) {
      uint32_t c = le ? ((uint8_t)data[i] | ((uint32_t)(uint8_t)data[i + 1] << 8))
                      : (((uint32_t)(uint8_t)data[i] << 8) | (uint8_t)data[i + 1]);
      if (c < 0x80) {
        out[k++] = (char)c;
      } else if (c < 0x800) {
        out[k++] = (char)(0xC0 | (c >> 6));
        out[k++] = (char)(0x80 | (c & 0x3F));
      } else {
        out[k++] = (char)(0xE0 | (c >> 12));
        out[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
        out[k++] = (char)(0x80 | (c & 0x3F));
      }
    }
    return jc_string_from_utf8(out, k);
  }
  return jc_string_from_utf8(data, len);
}

int64_t jc_str_getbytes_cs(int64_t s, int64_t cs) {
  if (s == 0) jc_throw_null();
  int32_t len = 0;
  char *bytes = encode_charset((jc_string *)(intptr_t)s, charset_of(cs), &len);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  if (len > 0) memcpy(a->data, bytes, (size_t)len);
  return (int64_t)(intptr_t)a;
}

void jc_str_init_bytes_cs(int64_t o, int64_t arr, int64_t cs) {
  if (o == 0 || arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  int64_t v = decode_charset((const char *)a->data, a->length, charset_of(cs));
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)v;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

void jc_str_init_bytes_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (o == 0 || arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int64_t v = decode_charset((const char *)a->data + off, len, "UTF-8");
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)v;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

void jc_str_init_bytes_range_name(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t name) {
  (void)name;
  jc_str_init_bytes_range(o, arr, off, len);
}

void jc_str_init_bytes_range_cs(int64_t o, int64_t arr, int32_t off, int32_t len, int64_t cs) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int64_t v = decode_charset((const char *)a->data + off, len, charset_of(cs));
  jc_string *dst = (jc_string *)(intptr_t)o;
  jc_string *src = (jc_string *)(intptr_t)v;
  dst->length = src->length;
  dst->hash = 0;
  dst->chars = src->chars;
}

/* ----------------------------------------------------------- ByteBuffer */

typedef struct jc_bb {
  int64_t arr;
  int32_t pos;
  int32_t limit;
  int32_t cap;
  int32_t le;
} jc_bb;

static jc_bb *bb_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_bb *b = *(jc_bb **)((char *)(intptr_t)o + 8);
  if (b == NULL) jc_throw_null();
  return b;
}

static int64_t new_bb(int64_t arr) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/ByteBuffer"));
  jc_bb *b = (jc_bb *)GC_MALLOC(sizeof(jc_bb));
  memset(b, 0, sizeof *b);
  b->arr = arr;
  b->cap = arr != 0 ? A(arr)->length : 0;
  b->limit = b->cap;
  *(jc_bb **)((char *)o + 8) = b;
  return (int64_t)(intptr_t)o;
}

int64_t jc_bb_allocate(int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  return new_bb((int64_t)(intptr_t)a);
}

int64_t jc_bb_wrap(int64_t arr) {
  if (arr == 0) jc_throw_null();
  return new_bb(arr);
}

int64_t jc_bb_wrap_range(int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_array *copy = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  if (len > 0) memcpy(copy->data, (char *)a->data + off, (size_t)len);
  return new_bb((int64_t)(intptr_t)copy);
}

int64_t jc_bb_array(int64_t o) { return bb_of(o)->arr; }
int32_t jc_bb_arrayOffset(int64_t o) { (void)o; return 0; }
int32_t jc_bb_capacity(int64_t o) { return bb_of(o)->cap; }
int32_t jc_bb_position(int64_t o) { return bb_of(o)->pos; }
int32_t jc_bb_limit(int64_t o) { return bb_of(o)->limit; }
int32_t jc_bb_remaining(int64_t o) { return bb_of(o)->limit - bb_of(o)->pos; }
int32_t jc_bb_hasRemaining(int64_t o) { return bb_of(o)->pos < bb_of(o)->limit; }

int64_t jc_bb_position_set(int64_t o, int32_t v) {
  jc_bb *b = bb_of(o);
  if (v < 0 || v > b->limit) jc_throw_aioobe();
  b->pos = v;
  return o;
}
int64_t jc_bb_limit_set(int64_t o, int32_t v) {
  jc_bb *b = bb_of(o);
  if (v < 0 || v > b->cap) jc_throw_aioobe();
  b->limit = v;
  if (b->pos > v) b->pos = v;
  return o;
}
int64_t jc_bb_flip(int64_t o) {
  jc_bb *b = bb_of(o);
  b->limit = b->pos;
  b->pos = 0;
  return o;
}
int64_t jc_bb_clear(int64_t o) {
  jc_bb *b = bb_of(o);
  b->pos = 0;
  b->limit = b->cap;
  return o;
}
int64_t jc_bb_rewind(int64_t o) {
  bb_of(o)->pos = 0;
  return o;
}
int64_t jc_bb_order(int64_t o, int32_t le) {
  bb_of(o)->le = le;
  return o;
}

static uint8_t *bb_ptr(jc_bb *b, int32_t need) {
  if (b->pos + need > b->limit) jc_throw_aioobe();
  uint8_t *p = (uint8_t *)A(b->arr)->data + b->pos;
  b->pos += need;
  return p;
}

int32_t jc_bb_get_index(int64_t o, int32_t idx) {
  jc_bb *b = bb_of(o);
  jc_array *a = A(b->arr);
  if (idx < 0 || idx >= b->limit) jc_throw_aioobe();
  return ((uint8_t *)a->data)[idx];
}

int32_t jc_bb_get(int64_t o) {
  jc_bb *b = bb_of(o);
  return bb_ptr(b, 1)[0];
}
int64_t jc_bb_get_bytes(int64_t o, int64_t dst, int32_t off, int32_t len) {
  jc_bb *b = bb_of(o);
  if (dst == 0) jc_throw_null();
  jc_array *a = A(dst);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > b->limit - b->pos) len = b->limit - b->pos;
  if (len > 0) memcpy((char *)a->data + off, (char *)A(b->arr)->data + b->pos, (size_t)len);
  b->pos += len;
  return o;
}
int64_t jc_bb_put_byte(int64_t o, int32_t v) {
  jc_bb *b = bb_of(o);
  *bb_ptr(b, 1) = (uint8_t)v;
  return o;
}
int64_t jc_bb_put_bytes(int64_t o, int64_t src, int32_t off, int32_t len) {
  jc_bb *b = bb_of(o);
  if (src == 0) jc_throw_null();
  jc_array *a = A(src);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > b->limit - b->pos) len = b->limit - b->pos;
  if (len > 0) memcpy((char *)A(b->arr)->data + b->pos, (char *)a->data + off, (size_t)len);
  b->pos += len;
  return o;
}
int64_t jc_bb_put_buffer(int64_t o, int64_t src) {
  jc_bb *b = bb_of(o);
  jc_bb *s = bb_of(src);
  int32_t len = s->limit - s->pos;
  if (len > b->limit - b->pos) len = b->limit - b->pos;
  if (len > 0) memcpy((char *)A(b->arr)->data + b->pos, (char *)A(s->arr)->data + s->pos, (size_t)len);
  b->pos += len;
  s->pos += len;
  return o;
}

static uint64_t read_bits(jc_bb *b, int32_t n) {
  uint8_t *p = bb_ptr(b, n);
  uint64_t v = 0;
  if (b->le) {
    for (int32_t i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
  } else {
    for (int32_t i = 0; i < n; i++) v = (v << 8) | p[i];
  }
  return v;
}

static void write_bits(jc_bb *b, uint64_t v, int32_t n) {
  uint8_t *p = bb_ptr(b, n);
  if (b->le) {
    for (int32_t i = 0; i < n; i++) {
      p[i] = (uint8_t)(v & 0xFF);
      v >>= 8;
    }
  } else {
    for (int32_t i = n - 1; i >= 0; i--) {
      p[i] = (uint8_t)(v & 0xFF);
      v >>= 8;
    }
  }
}

int32_t jc_bb_getShort(int64_t o) { return (int16_t)read_bits(bb_of(o), 2); }
int32_t jc_bb_getInt(int64_t o) { return (int32_t)read_bits(bb_of(o), 4); }
int64_t jc_bb_getLong(int64_t o) { return (int64_t)read_bits(bb_of(o), 8); }
int64_t jc_bb_getFloat(int64_t o) {
  uint32_t bits = (uint32_t)read_bits(bb_of(o), 4);
  return (int64_t)bits;
}
int64_t jc_bb_getDouble(int64_t o) { return (int64_t)read_bits(bb_of(o), 8); }
int64_t jc_bb_putShort(int64_t o, int32_t v) {
  write_bits(bb_of(o), (uint16_t)v, 2);
  return o;
}
int64_t jc_bb_putInt(int64_t o, int32_t v) {
  write_bits(bb_of(o), (uint32_t)v, 4);
  return o;
}
int64_t jc_bb_putLong(int64_t o, int64_t v) {
  write_bits(bb_of(o), (uint64_t)v, 8);
  return o;
}
int64_t jc_bb_putFloat(int64_t o, int64_t bits) {
  write_bits(bb_of(o), (uint32_t)bits, 4);
  return o;
}
int64_t jc_bb_putDouble(int64_t o, int64_t bits) {
  write_bits(bb_of(o), (uint64_t)bits, 8);
  return o;
}

/* -------------------------------------------------------------- Base64 */

static const char b64chars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static const char b64urlchars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

int64_t jc_base64_encoder(int32_t url) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Base64$Encoder"));
  *(int32_t *)((char *)o + 8) = url;
  return (int64_t)(intptr_t)o;
}

int64_t jc_base64_decoder(int32_t url) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Base64$Decoder"));
  *(int32_t *)((char *)o + 8) = url;
  return (int64_t)(intptr_t)o;
}

int64_t jc_base64_encode(int64_t enc, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  const char *tbl = *(int32_t *)((char *)(intptr_t)enc + 8) ? b64urlchars : b64chars;
  int32_t n = a->length;
  int32_t outLen = ((n + 2) / 3) * 4;
  char *out = (char *)GC_MALLOC((size_t)outLen + 1);
  const uint8_t *src = (const uint8_t *)a->data;
  int32_t k = 0;
  for (int32_t i = 0; i < n; i += 3) {
    uint32_t v = (uint32_t)src[i] << 16;
    if (i + 1 < n) v |= (uint32_t)src[i + 1] << 8;
    if (i + 2 < n) v |= src[i + 2];
    out[k++] = tbl[(v >> 18) & 0x3F];
    out[k++] = tbl[(v >> 12) & 0x3F];
    out[k++] = i + 1 < n ? tbl[(v >> 6) & 0x3F] : '=';
    out[k++] = i + 2 < n ? tbl[v & 0x3F] : '=';
  }
  jc_array *res = (jc_array *)jc_newarray(jc_class_for_name("[B"), k, 1);
  if (k > 0) memcpy(res->data, out, (size_t)k);
  return (int64_t)(intptr_t)res;
}

int64_t jc_base64_encodeString(int64_t enc, int64_t arr) {
  int64_t bytes = jc_base64_encode(enc, arr);
  jc_array *a = A(bytes);
  return jc_string_from_utf8((const char *)a->data, a->length);
}

static int b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+' || c == '-') return 62;
  if (c == '/' || c == '_') return 63;
  return -1;
}

int64_t jc_base64_decode(int64_t dec, int64_t text) {
  (void)dec;
  if (text == 0) jc_throw_null();
  char *s = to_utf8(text);
  size_t n = strlen(s);
  uint8_t *out = (uint8_t *)GC_MALLOC(n / 4 * 3 + 3);
  size_t k = 0;
  uint32_t buf = 0;
  int bits = 0;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == '=' || s[i] == '\n' || s[i] == '\r') continue;
    int v = b64val(s[i]);
    if (v < 0) continue;
    buf = (buf << 6) | (uint32_t)v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out[k++] = (uint8_t)((buf >> bits) & 0xFF);
    }
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), (int32_t)k, 1);
  if (k > 0) memcpy(a->data, out, k);
  return (int64_t)(intptr_t)a;
}

/* -------------------------------------------------- RandomAccessFile / FileChannel */

typedef struct jc_raf {
  FILE *fp;
  int32_t closed;
} jc_raf;

static jc_raf *raf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_raf *r = *(jc_raf **)((char *)(intptr_t)o + 8);
  if (r == NULL || r->fp == NULL) jc_throw_null();
  return r;
}

void jc_raf_init(int64_t o, int64_t path, int64_t mode) {
  if (o == 0 || path == 0) jc_throw_null();
  char *p = to_utf8(path);
  char *m = to_utf8(mode);
  const char *fm = "rb";
  int32_t rw = m != NULL && m[0] == 'r' && m[1] == 'w';
  if (rw) fm = "r+b";
  FILE *fp = fopen(p, fm);
  if (fp == NULL && rw) fp = fopen(p, "w+b");
  if (fp == NULL) {
    jc_class *k = jc_class_for_name("java/io/FileNotFoundException");
    jc_throw_class(k, p);
  }
  jc_raf *r = (jc_raf *)GC_MALLOC(sizeof(jc_raf));
  r->fp = fp;
  r->closed = 0;
  *(jc_raf **)((char *)(intptr_t)o + 8) = r;
}

void jc_raf_init_file(int64_t o, int64_t file, int64_t mode) {
  if (file == 0) jc_throw_null();
  jc_raf_init(o, jc_file_getPath(file), mode);
}

int32_t jc_raf_read(int64_t o) {
  jc_raf *r = raf_of(o);
  int c = fgetc(r->fp);
  return c == EOF ? -1 : c;
}

int32_t jc_raf_read_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_raf *r = raf_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  size_t got = fread(a->data + off, 1, (size_t)len, r->fp);
  if (got == 0 && len > 0) return -1;
  return (int32_t)got;
}

void jc_raf_read_fully(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_raf *r = raf_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  int32_t done = 0;
  while (done < len) {
    size_t got = fread(a->data + off + done, 1, (size_t)(len - done), r->fp);
    if (got == 0) {
      jc_class *k = jc_class_for_name("java/io/EOFException");
      jc_throw_class(k, "eof");
    }
    done += (int32_t)got;
  }
}

void jc_raf_write1(int64_t o, int32_t b) {
  jc_raf *r = raf_of(o);
  fputc(b & 0xFF, r->fp);
  fflush(r->fp);
}

void jc_raf_write_arr(int64_t o, int64_t arr, int32_t off, int32_t len) {
  jc_raf *r = raf_of(o);
  if (arr == 0) jc_throw_null();
  jc_array *a = A(arr);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  fwrite(a->data + off, 1, (size_t)len, r->fp);
  fflush(r->fp);
}

void jc_raf_seek(int64_t o, int64_t pos) {
  jc_raf *r = raf_of(o);
  if (fseek(r->fp, (long)pos, SEEK_SET) != 0) {
    jc_class *k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "seek failed");
  }
}

int64_t jc_raf_pos(int64_t o) {
  jc_raf *r = raf_of(o);
  return (int64_t)ftell(r->fp);
}

int64_t jc_raf_length(int64_t o) {
  jc_raf *r = raf_of(o);
  long cur = ftell(r->fp);
  fseek(r->fp, 0, SEEK_END);
  long end = ftell(r->fp);
  fseek(r->fp, cur, SEEK_SET);
  return (int64_t)end;
}

void jc_raf_set_length(int64_t o, int64_t len) {
  jc_raf *r = raf_of(o);
  fflush(r->fp);
#ifdef _WIN32
  if (_chsize_s(_fileno(r->fp), (long long)len) != 0) {
#else
  if (ftruncate(fileno(r->fp), (off_t)len) != 0) {
#endif
    jc_class *k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "truncate failed");
  }
}

void jc_raf_close(int64_t o) {
  jc_raf *r = raf_of(o);
  if (!r->closed) {
    fclose(r->fp);
    r->closed = 1;
    r->fp = NULL;
  }
}

int64_t jc_raf_getChannel(int64_t o) {
  jc_raf *r = raf_of(o);
  jc_object *ch = (jc_object *)jc_alloc(jc_class_for_name("java/nio/channels/FileChannel"));
  jc_raf *c = (jc_raf *)GC_MALLOC(sizeof(jc_raf));
  c->fp = r->fp;
  c->closed = 0;
  *(jc_raf **)((char *)ch + 8) = c;
  return (int64_t)(intptr_t)ch;
}

int32_t jc_fc_read(int64_t o, int64_t bb) {
  jc_raf *r = raf_of(o);
  jc_bb *b = bb_of(bb);
  int32_t n = b->limit - b->pos;
  if (n <= 0) return 0;
  jc_array *a = A(b->arr);
  size_t got = fread(a->data + b->pos, 1, (size_t)n, r->fp);
  b->pos += (int32_t)got;
  return got == 0 ? -1 : (int32_t)got;
}

int32_t jc_fc_write(int64_t o, int64_t bb) {
  jc_raf *r = raf_of(o);
  jc_bb *b = bb_of(bb);
  int32_t n = b->limit - b->pos;
  if (n <= 0) return 0;
  jc_array *a = A(b->arr);
  size_t put = fwrite(a->data + b->pos, 1, (size_t)n, r->fp);
  fflush(r->fp);
  b->pos += (int32_t)put;
  return (int32_t)put;
}

int32_t jc_fc_read_at(int64_t o, int64_t bb, int64_t pos) {
  jc_raf *r = raf_of(o);
  long cur = ftell(r->fp);
  fseek(r->fp, (long)pos, SEEK_SET);
  int32_t n = jc_fc_read(o, bb);
  fseek(r->fp, cur, SEEK_SET);
  return n;
}

int32_t jc_fc_write_at(int64_t o, int64_t bb, int64_t pos) {
  jc_raf *r = raf_of(o);
  long cur = ftell(r->fp);
  fseek(r->fp, (long)pos, SEEK_SET);
  int32_t n = jc_fc_write(o, bb);
  fseek(r->fp, cur, SEEK_SET);
  return n;
}

int64_t jc_fc_size(int64_t o) {
  jc_raf *r = raf_of(o);
  long cur = ftell(r->fp);
  fseek(r->fp, 0, SEEK_END);
  long end = ftell(r->fp);
  fseek(r->fp, cur, SEEK_SET);
  return (int64_t)end;
}

int64_t jc_fc_position(int64_t o) {
  jc_raf *r = raf_of(o);
  return (int64_t)ftell(r->fp);
}

int64_t jc_fc_position_set(int64_t o, int64_t pos) {
  raf_of(o);
  jc_raf_seek(o, pos);
  return o;
}

int64_t jc_fc_truncate(int64_t o, int64_t len) {
  raf_of(o);
  jc_raf_set_length(o, len);
  return o;
}

void jc_fc_force(int64_t o) {
  jc_raf *r = raf_of(o);
  fflush(r->fp);
}

void jc_fc_close(int64_t o) {
  jc_raf *r = raf_of(o);
  if (!r->closed) {
    fclose(r->fp);
    r->closed = 1;
    r->fp = NULL;
  }
}
