/* java.nio charsets, java.nio.file basics, ByteBuffer and java.util.Base64. */
#include "jc.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#define jc_mkdir(p) _mkdir(p)
#else
#define jc_mkdir(p) mkdir(p, 0777)
#endif
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif
#include <pthread.h>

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

/* ----------------------------------------------------------- ByteBuffer */

typedef struct jc_bb {
  int64_t arr;
  int32_t pos;
  int32_t limit;
  int32_t cap;
  int32_t le;
  int32_t is_direct;
  int32_t offset;
  int32_t _pad_off;
  void *direct;
  void *mmap_info;
  int32_t mapped;
  int32_t readonly;
  int32_t map_mode;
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

static uint8_t *bb_base(jc_bb *b) {
  if (b->is_direct) return (uint8_t *)b->direct + b->offset;
  return (uint8_t *)A(b->arr)->data + b->offset;
}

int64_t jc_bb_new_direct(void *address, int64_t capacity) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/nio/ByteBuffer"));
  jc_bb *b = (jc_bb *)GC_MALLOC(sizeof(jc_bb));
  memset(b, 0, sizeof *b);
  b->direct = address;
  b->is_direct = 1;
  b->cap = (int32_t)capacity;
  b->limit = b->cap;
  *(jc_bb **)((char *)o + 8) = b;
  return (int64_t)(intptr_t)o;
}

void *jc_bb_direct_address(int64_t o) {
  jc_bb *b = bb_of(o);
  return b->direct;
}

int64_t jc_bb_direct_capacity(int64_t o) {
  jc_bb *b = bb_of(o);
  return b->is_direct ? (int64_t)b->cap : -1;
}

int64_t jc_bb_allocate(int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  return new_bb((int64_t)(intptr_t)a);
}

int64_t jc_bb_allocate_direct(int32_t n) {
  if (n < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "capacity < 0");
    return 0;
  }
  void *mem = calloc(1, n > 0 ? (size_t)n : 1);
  if (mem == NULL) {
    jc_throw_class(jc_class_for_name("java/lang/OutOfMemoryError"),
                   "Unable to allocate direct buffer");
    return 0;
  }
  return jc_bb_new_direct(mem, n);
}

int32_t jc_bb_isDirect(int64_t o) { return bb_of(o)->is_direct; }

int32_t jc_buffer_isDirect(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_class *bb = jc_class_for_name("java/nio/ByteBuffer");
  if (bb != NULL && jc_instanceof(o, bb)) return jc_bb_isDirect(o);
  return 0;
}

int32_t jc_bb_hasArray(int64_t o) {
  jc_bb *b = bb_of(o);
  return !b->is_direct && !b->readonly;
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

int64_t jc_bb_array(int64_t o) {
  jc_bb *b = bb_of(o);
  if (b->is_direct) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "direct buffer has no accessible backing array");
    return 0;
  }
  if (b->readonly) {
    jc_throw_class(jc_class_for_name("java/nio/ReadOnlyBufferException"),
                   "read-only buffer");
    return 0;
  }
  return b->arr;
}
int32_t jc_bb_arrayOffset(int64_t o) {
  jc_bb *b = bb_of(o);
  if (b->is_direct) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "direct buffer has no accessible backing array");
    return 0;
  }
  if (b->readonly) {
    jc_throw_class(jc_class_for_name("java/nio/ReadOnlyBufferException"),
                   "read-only buffer");
    return 0;
  }
  return b->offset;
}
int32_t jc_bb_capacity(int64_t o) { return bb_of(o)->cap; }
void *jc_bb_data(int64_t o) { return bb_base(bb_of(o)); }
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
int64_t jc_bb_compact(int64_t o) {
  jc_bb *b = bb_of(o);
  int32_t rem = b->limit - b->pos;
  if (rem > 0 && b->pos > 0) {
    uint8_t *base = bb_base(b);
    memmove(base, base + b->pos, (size_t)rem);
  }
  b->pos = rem;
  b->limit = b->cap;
  return o;
}
int64_t jc_byteorder_const(int32_t little) {
  static int64_t cache[2];
  int32_t idx = little ? 1 : 0;
  if (cache[idx] == 0) {
    jc_class *k = jc_class_for_name("java/nio/ByteOrder");
    jc_object *o = (jc_object *)jc_alloc(k);
    *(int64_t *)((char *)o + 8) = idx;
    cache[idx] = (int64_t)(intptr_t)o;
  }
  return cache[idx];
}

int32_t jc_byteorder_le(int64_t order) {
  if (order == 0) jc_throw_null();
  jc_class *k = jc_class_of(order);
  if (k == NULL || k->name == NULL || strcmp(k->name, "java/nio/ByteOrder") != 0)
    jc_throw_classcast();
  return (int32_t)*(int64_t *)((char *)(intptr_t)order + 8);
}

int64_t jc_bb_order(int64_t o, int64_t order) {
  bb_of(o)->le = jc_byteorder_le(order);
  return o;
}

int64_t jc_byteorder_toString(int64_t order) {
  if (order == 0) jc_throw_null();
  jc_class *k = jc_class_of(order);
  if (k == NULL || k->name == NULL || strcmp(k->name, "java/nio/ByteOrder") != 0)
    jc_throw_classcast();
  int64_t le = *(int64_t *)((char *)(intptr_t)order + 8);
  const char *s = le ? "LITTLE_ENDIAN" : "BIG_ENDIAN";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static uint8_t *bb_ptr(jc_bb *b, int32_t need) {
  if (b->pos + need > b->limit) jc_throw_aioobe();
  uint8_t *p = bb_base(b) + b->pos;
  b->pos += need;
  return p;
}

int32_t jc_bb_get_index(int64_t o, int32_t idx) {
  jc_bb *b = bb_of(o);
  if (idx < 0 || idx >= b->limit) jc_throw_aioobe();
  return bb_base(b)[idx];
}

int32_t jc_bb_get(int64_t o) {
  jc_bb *b = bb_of(o);
  return bb_ptr(b, 1)[0];
}

void *jc_bb_write_ptr(int64_t o, int32_t *maxOut) {
  jc_bb *b = bb_of(o);
  int32_t rem = b->limit - b->pos;
  if (maxOut) *maxOut = rem > 0 ? rem : 0;
  if (rem <= 0) return NULL;
  return bb_base(b) + b->pos;
}

void *jc_bb_read_ptr(int64_t o, int32_t *maxOut) {
  return jc_bb_write_ptr(o, maxOut);
}

void jc_bb_commit_write(int64_t o, int32_t n) {
  jc_bb *b = bb_of(o);
  if (n <= 0) return;
  if (b->pos + n > b->limit) n = b->limit - b->pos;
  b->pos += n;
}
int64_t jc_bb_get_bytes(int64_t o, int64_t dst, int32_t off, int32_t len) {
  jc_bb *b = bb_of(o);
  if (dst == 0) jc_throw_null();
  jc_array *a = A(dst);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > b->limit - b->pos) len = b->limit - b->pos;
  if (len > 0) memcpy((char *)a->data + off, (char *)bb_base(b) + b->pos, (size_t)len);
  b->pos += len;
  return o;
}
static void bb_check_writable(jc_bb *b) {
  if (b->readonly) {
    jc_throw_class(jc_class_for_name("java/nio/ReadOnlyBufferException"),
                   "read-only buffer");
  }
}

int64_t jc_bb_put_index(int64_t o, int32_t idx, int32_t v) {
  jc_bb *b = bb_of(o);
  bb_check_writable(b);
  if (idx < 0 || idx >= b->limit) jc_throw_aioobe();
  bb_base(b)[idx] = (uint8_t)v;
  return o;
}

int64_t jc_bb_put_byte(int64_t o, int32_t v) {
  jc_bb *b = bb_of(o);
  bb_check_writable(b);
  *bb_ptr(b, 1) = (uint8_t)v;
  return o;
}
int64_t jc_bb_put_bytes(int64_t o, int64_t src, int32_t off, int32_t len) {
  jc_bb *b = bb_of(o);
  bb_check_writable(b);
  if (src == 0) jc_throw_null();
  jc_array *a = A(src);
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  if (len > b->limit - b->pos) len = b->limit - b->pos;
  if (len > 0) memcpy((char *)bb_base(b) + b->pos, (char *)a->data + off, (size_t)len);
  b->pos += len;
  return o;
}
int64_t jc_bb_put_buffer(int64_t o, int64_t src) {
  jc_bb *b = bb_of(o);
  bb_check_writable(b);
  jc_bb *s = bb_of(src);
  int32_t len = s->limit - s->pos;
  if (len > b->limit - b->pos) len = b->limit - b->pos;
  if (len > 0) memcpy((char *)bb_base(b) + b->pos, (char *)bb_base(s) + s->pos, (size_t)len);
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
  bb_check_writable(b);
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

static uint64_t read_bits_at(jc_bb *b, int32_t idx, int32_t n) {
  if (idx < 0 || idx + n > b->limit) jc_throw_aioobe();
  const uint8_t *p = bb_base(b) + idx;
  uint64_t v = 0;
  if (b->le) {
    for (int32_t i = n - 1; i >= 0; i--) v = (v << 8) | p[i];
  } else {
    for (int32_t i = 0; i < n; i++) v = (v << 8) | p[i];
  }
  return v;
}

static void write_bits_at(jc_bb *b, int32_t idx, uint64_t v, int32_t n) {
  bb_check_writable(b);
  if (idx < 0 || idx + n > b->limit) jc_throw_aioobe();
  uint8_t *p = bb_base(b) + idx;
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

int32_t jc_bb_getChar(int64_t o) { return (uint16_t)read_bits(bb_of(o), 2); }
int64_t jc_bb_putChar(int64_t o, int32_t v) {
  write_bits(bb_of(o), (uint16_t)v, 2);
  return o;
}
int32_t jc_bb_getShort(int64_t o) { return (int16_t)read_bits(bb_of(o), 2); }
int32_t jc_bb_getInt(int64_t o) { return (int32_t)read_bits(bb_of(o), 4); }
int64_t jc_bb_getLong(int64_t o) { return (int64_t)read_bits(bb_of(o), 8); }
int64_t jc_bb_getFloat(int64_t o) {
  uint32_t bits = (uint32_t)read_bits(bb_of(o), 4);
  return (int64_t)bits;
}
int64_t jc_bb_getDouble(int64_t o) { return (int64_t)read_bits(bb_of(o), 8); }
int32_t jc_bb_getChar_at(int64_t o, int32_t idx) { return (uint16_t)read_bits_at(bb_of(o), idx, 2); }
int32_t jc_bb_getShort_at(int64_t o, int32_t idx) { return (int16_t)read_bits_at(bb_of(o), idx, 2); }
int32_t jc_bb_getInt_at(int64_t o, int32_t idx) { return (int32_t)read_bits_at(bb_of(o), idx, 4); }
int64_t jc_bb_getLong_at(int64_t o, int32_t idx) { return (int64_t)read_bits_at(bb_of(o), idx, 8); }
int64_t jc_bb_getFloat_at(int64_t o, int32_t idx) {
  uint32_t bits = (uint32_t)read_bits_at(bb_of(o), idx, 4);
  return (int64_t)bits;
}
int64_t jc_bb_getDouble_at(int64_t o, int32_t idx) {
  return (int64_t)read_bits_at(bb_of(o), idx, 8);
}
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
int64_t jc_bb_putChar_at(int64_t o, int32_t idx, int32_t v) {
  write_bits_at(bb_of(o), idx, (uint16_t)v, 2);
  return o;
}
int64_t jc_bb_putShort_at(int64_t o, int32_t idx, int32_t v) {
  write_bits_at(bb_of(o), idx, (uint16_t)v, 2);
  return o;
}
int64_t jc_bb_putInt_at(int64_t o, int32_t idx, int32_t v) {
  write_bits_at(bb_of(o), idx, (uint32_t)v, 4);
  return o;
}
int64_t jc_bb_putLong_at(int64_t o, int32_t idx, int64_t v) {
  write_bits_at(bb_of(o), idx, (uint64_t)v, 8);
  return o;
}
int64_t jc_bb_putFloat_at(int64_t o, int32_t idx, int64_t bits) {
  write_bits_at(bb_of(o), idx, (uint32_t)bits, 4);
  return o;
}
int64_t jc_bb_putDouble_at(int64_t o, int32_t idx, int64_t bits) {
  write_bits_at(bb_of(o), idx, (uint64_t)bits, 8);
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
  int32_t writable;
} jc_raf;

static void release_locks_for_fd(int fd);

static jc_raf *raf_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_raf *r = *(jc_raf **)((char *)(intptr_t)o + 8);
  if (r == NULL || r->fp == NULL) jc_throw_null();
  return r;
}

static int jc_raf_fd(jc_raf *r) {
  if (r == NULL || r->fp == NULL || r->closed) return -1;
#ifdef _WIN32
  return _fileno(r->fp);
#else
  return fileno(r->fp);
#endif
}

void jc_raf_init(int64_t o, int64_t path, int64_t mode) {
  if (o == 0 || path == 0) jc_throw_null();
  char *p = to_utf8(path);
  char *m = to_utf8(mode);
  const char *fm = "rb";
  int32_t rw = m != NULL && (strcmp(m, "rw") == 0 || strcmp(m, "rws") == 0 ||
                             strcmp(m, "rwd") == 0);
  if (rw) fm = "r+b";
  FILE *fp = jc_sys_fopen(p, fm);
  if (fp == NULL && rw) fp = jc_sys_fopen(p, "w+b");
  if (fp == NULL) {
    jc_class *k = jc_class_for_name("java/io/FileNotFoundException");
    jc_throw_class(k, p);
  }
  jc_raf *r = (jc_raf *)GC_MALLOC(sizeof(jc_raf));
  r->fp = fp;
  r->closed = 0;
  r->writable = rw;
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
    release_locks_for_fd(jc_raf_fd(r));
    fclose(r->fp);
    r->closed = 1;
    r->fp = NULL;
  }
}

static void fc_add_opt(int32_t ord, int32_t *read, int32_t *write, int32_t *append,
                       int32_t *trunc, int32_t *create, int32_t *createNew) {
  if (ord == 0) *read = 1;
  else if (ord == 1) *write = 1;
  else if (ord == 2) { *append = 1; *write = 1; }
  else if (ord == 3) *trunc = 1;
  else if (ord == 4) *create = 1;
  else if (ord == 5) { *createNew = 1; *create = 1; }
}

int64_t jc_fc_open(int64_t pathObj, int64_t opts, int64_t attrs) {
  (void)attrs;
  if (pathObj == 0) jc_throw_null();
  if (jc_zipfs_path_is_zip(pathObj)) {
    jc_throw_class(jc_class_for_name("java/lang/UnsupportedOperationException"),
                   "FileChannel.open on zipfs path not supported");
    return 0;
  }
  int64_t pathStr = jc_path_toString(pathObj);
  char *path = to_utf8(pathStr);
  int32_t rd = 0, wr = 0, app = 0, trunc = 0, create = 0, createNew = 0;
  if (opts != 0) {
    jc_class *ok = jc_class_of(opts);
    if (ok != NULL && ok->name != NULL && ok->name[0] == '[') {
      jc_array *a = (jc_array *)(intptr_t)opts;
      for (int32_t i = 0; i < a->length; i++) {
        int64_t v = *(int64_t *)(a->data + (size_t)i * 8);
        if (v == 0) jc_throw_null();
        fc_add_opt(jc_fs_opt_ordinal(v), &rd, &wr, &app, &trunc, &create, &createNew);
      }
    } else {
      int64_t it = jc_coll_iterator(opts);
      while (it != 0 && jc_iter_hasNext(it)) {
        int64_t v = jc_iter_next(it);
        if (v == 0) jc_throw_null();
        fc_add_opt(jc_fs_opt_ordinal(v), &rd, &wr, &app, &trunc, &create, &createNew);
      }
    }
  }
  if (!rd && !wr && !app) rd = 1;
  if (app && trunc) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "APPEND and TRUNCATE_EXISTING are incompatible");
    return 0;
  }
  struct stat st;
  int exists = stat(path, &st) == 0;
  if (exists && S_ISDIR(st.st_mode)) {
    jc_throw_class(jc_class_for_name("java/io/IOException"), "Is a directory");
    return 0;
  }
  if (createNew && exists) {
    jc_throw_class(jc_class_for_name("java/nio/file/FileAlreadyExistsException"), path);
    return 0;
  }
  if (!exists && !create && !createNew) {
    jc_throw_class(jc_class_for_name("java/nio/file/NoSuchFileException"), path);
    return 0;
  }
  int writable = wr || app;
  const char *mode;
  if (createNew || (writable && (trunc || (create && !exists)))) mode = "w+b";
  else if (writable && app) mode = "a+b";
  else if (writable) mode = "r+b";
  else mode = "rb";
  FILE *fp = jc_sys_fopen(path, mode);
  if (fp == NULL && !writable && create && !exists) {
    FILE *nf = jc_sys_fopen(path, "w+b");
    if (nf != NULL) {
      fclose(nf);
      fp = jc_sys_fopen(path, "rb");
    }
  }
  if (fp == NULL) {
    jc_throw_class(jc_class_for_name("java/io/IOException"), "cannot open file");
    return 0;
  }
  jc_object *ch = (jc_object *)jc_alloc(jc_class_for_name("java/nio/channels/FileChannel"));
  jc_raf *r = (jc_raf *)GC_MALLOC(sizeof(jc_raf));
  memset(r, 0, sizeof *r);
  r->fp = fp;
  r->closed = 0;
  r->writable = writable;
  *(jc_raf **)((char *)ch + 8) = r;
  return (int64_t)(intptr_t)ch;
}

int32_t jc_fc_isOpen(int64_t o) {
  if (o == 0) return 0;
  jc_raf *r = *(jc_raf **)((char *)(intptr_t)o + 8);
  return r != NULL && !r->closed && r->fp != NULL;
}

int64_t jc_raf_getChannel(int64_t o) {
  jc_raf *r = raf_of(o);
  jc_object *ch = (jc_object *)jc_alloc(jc_class_for_name("java/nio/channels/FileChannel"));
  jc_raf *c = (jc_raf *)GC_MALLOC(sizeof(jc_raf));
  memset(c, 0, sizeof *c);
  int fd = jc_raf_fd(r);
  if (fd >= 0) {
#ifdef _WIN32
    int nfd = _dup(fd);
    c->fp = nfd >= 0 ? _fdopen(nfd, "r+b") : NULL;
#else
    int nfd = dup(fd);
    int flags = fcntl(fd, F_GETFL);
    const char *mode = (flags & O_ACCMODE) == O_RDONLY ? "rb" :
                       (flags & O_ACCMODE) == O_WRONLY ? "wb" : "r+b";
    c->fp = nfd >= 0 ? fdopen(nfd, mode) : NULL;
#endif
  }
  c->closed = c->fp == NULL;
  c->writable = r->writable;
  *(jc_raf **)((char *)ch + 8) = c;
  return (int64_t)(intptr_t)ch;
}

int32_t jc_fc_read(int64_t o, int64_t bb) {
  jc_raf *r = raf_of(o);
  jc_bb *b = bb_of(bb);
  int32_t n = b->limit - b->pos;
  if (n <= 0) return 0;
  size_t got = fread(bb_base(b) + b->pos, 1, (size_t)n, r->fp);
  b->pos += (int32_t)got;
  return got == 0 ? -1 : (int32_t)got;
}

int32_t jc_fc_write(int64_t o, int64_t bb) {
  jc_raf *r = raf_of(o);
  jc_bb *b = bb_of(bb);
  int32_t n = b->limit - b->pos;
  if (n <= 0) return 0;
  size_t put = fwrite(bb_base(b) + b->pos, 1, (size_t)n, r->fp);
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

void jc_fc_force(int64_t o, int32_t metaData) {
  (void)metaData;
  jc_raf *r = raf_of(o);
  fflush(r->fp);
  int fd = jc_raf_fd(r);
  if (fd >= 0) {
#ifdef _WIN32
    HANDLE h = (HANDLE)(intptr_t)_get_osfhandle(fd);
    if (h != INVALID_HANDLE_VALUE) FlushFileBuffers(h);
#else
    fsync(fd);
#endif
  }
}

/* ------------------------------------------------- FileChannel map / locks */

int64_t jc_mapmode_of(int32_t ordinal) {
  jc_class *k = jc_class_for_name("java/nio/channels/FileChannel$MapMode");
  jc_object *o = (jc_object *)jc_alloc(k);
  *(int32_t *)((char *)o + 8) = ordinal;
  return (int64_t)(intptr_t)o;
}

int64_t jc_mapmode_name(int64_t o) {
  int32_t ord = o != 0 ? *(int32_t *)((char *)(intptr_t)o + 8) : 0;
  const char *n = ord == 0 ? "READ_ONLY" : ord == 1 ? "READ_WRITE" : "PRIVATE";
  return str_cstr(n);
}

int64_t jc_fc_map(int64_t o, int64_t modeObj, int64_t pos, int64_t size) {
  jc_raf *r = raf_of(o);
  if (modeObj == 0) jc_throw_null();
  if (pos < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Negative position");
    return 0;
  }
  if (size < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Negative size");
    return 0;
  }
  if (pos > 0x7fffffffffffffffLL - size) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Position + size overflow");
    return 0;
  }
  if (size > 0x7fffffffLL) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Size exceeds Integer.MAX_VALUE");
    return 0;
  }
  int mode = *(int32_t *)((char *)(intptr_t)modeObj + 8);
  if (mode < 0 || mode > 2) mode = 0;
  if (mode != JC_MMAP_READ && !r->writable) {
    jc_throw_class(jc_class_for_name("java/nio/channels/NonWritableChannelException"),
                   "channel is not open for writing");
    return 0;
  }
  int fd = jc_raf_fd(r);
  if (fd < 0) {
    jc_throw_class(jc_class_for_name("java/io/IOException"), "channel is closed");
    return 0;
  }
  int64_t end = pos + size;
  int64_t cur = jc_fc_size(o);
  if (end > cur) {
    if (!r->writable) {
      jc_throw_class(jc_class_for_name("java/io/IOException"),
                     "Channel not open for writing - cannot extend file to required size");
      return 0;
    }
    jc_raf_set_length(o, end);
  }
  jc_object *bo = (jc_object *)jc_alloc(jc_class_for_name("java/nio/MappedByteBuffer"));
  jc_bb *b = (jc_bb *)GC_MALLOC(sizeof(jc_bb));
  memset(b, 0, sizeof *b);
  b->mapped = 1;
  b->map_mode = mode;
  b->is_direct = 1;
  b->readonly = (mode == JC_MMAP_READ);
  b->cap = (int32_t)size;
  b->limit = b->cap;
  if (size > 0) {
    jc_mmap *mm = (jc_mmap *)GC_MALLOC(sizeof(jc_mmap));
    if (jc_mmap_file(fd, (uint64_t)pos, (uint64_t)size, mode, mm) != 0) {
      char msg[256];
      char errbuf[192];
      jc_sys_error_string(jc_sys_error(), errbuf, sizeof errbuf);
      snprintf(msg, sizeof msg, "mmap failed: %s", errbuf);
      jc_throw_class(jc_class_for_name("java/io/IOException"), msg);
      return 0;
    }
    b->direct = mm->data;
    b->mmap_info = mm;
  }
  *(jc_bb **)((char *)bo + 8) = b;
  return (int64_t)(intptr_t)bo;
}

typedef struct jc_filelock {
  int fd;
  int64_t position;
  int64_t size;
  uint64_t id0;
  uint64_t id1;
  int64_t channel;
  int32_t shared;
  int32_t valid;
  struct jc_filelock *next;
} jc_filelock;


static void throw_io_msg(const char *prefix, int err);

int64_t jc_bb_mapped_load(int64_t o) {
  (void)bb_of(o);
  return o;
}

int64_t jc_bb_mapped_force_all(int64_t o) {
  jc_bb *b = bb_of(o);
  if (b->mmap_info != NULL && jc_mmap_flush((jc_mmap *)b->mmap_info, 1) != 0) {
    throw_io_msg("mmap force failed", jc_sys_error());
  }
  return o;
}

int64_t jc_bb_mapped_force(int64_t o, int32_t index, int32_t length) {
  jc_bb *b = bb_of(o);
  if (index < 0 || length < 0 ||
      (int64_t)index + (int64_t)length > (int64_t)b->cap) {
    char msg[96];
    snprintf(msg, sizeof msg, "Range [%d, %d + %d) out of bounds for length %d",
             index, index, length, b->cap);
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), msg);
    return 0;
  }
  if (b->mmap_info != NULL && jc_mmap_flush((jc_mmap *)b->mmap_info, 1) != 0) {
    throw_io_msg("mmap force failed", jc_sys_error());
  }
  return o;
}

int32_t jc_bb_mapped_isReadOnly(int64_t o) {
  return bb_of(o)->readonly;
}

int32_t jc_bb_isReadOnly(int64_t o) {
  return bb_of(o)->readonly;
}
int32_t jc_bb_le(int64_t o) { return bb_of(o)->le; }
int64_t jc_bb_order_get(int64_t o) { return jc_byteorder_const(bb_of(o)->le); }
static int64_t bb_clone(int64_t o, int32_t readonly) {
  jc_bb *s = bb_of(o);
  jc_class *k = jc_class_for_name("java/nio/ByteBuffer");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_bb *b = (jc_bb *)GC_MALLOC(sizeof(jc_bb));
  *b = *s;
  if (readonly) b->readonly = 1;
  *(jc_bb **)((char *)obj + 8) = b;
  return (int64_t)(intptr_t)obj;
}
int64_t jc_bb_duplicate(int64_t o) { return bb_clone(o, 0); }
int64_t jc_bb_asReadOnlyBuffer(int64_t o) { return bb_clone(o, 1); }
int64_t jc_bb_slice(int64_t o) {
  jc_bb *s = bb_of(o);
  int32_t rem = s->limit - s->pos;
  if (rem < 0) rem = 0;
  jc_class *k = jc_class_for_name("java/nio/ByteBuffer");
  jc_object *obj = (jc_object *)jc_alloc(k);
  jc_bb *b = (jc_bb *)GC_MALLOC(sizeof(jc_bb));
  *b = *s;
  b->offset = s->offset + s->pos;
  b->pos = 0;
  b->limit = rem;
  b->cap = rem;
  *(jc_bb **)((char *)obj + 8) = b;
  return (int64_t)(intptr_t)obj;
}

int32_t jc_bb_mapped_isLoaded(int64_t o) {
  (void)o;
  return 1;
}

static pthread_mutex_t g_flock_mu = PTHREAD_MUTEX_INITIALIZER;
static jc_filelock *g_flocks;

static int64_t lock_len_platform(int64_t pos, int64_t size) {
  return size >= 0x7fffffffffffffffLL - pos ? 0 : size;
}

static void release_locks_for_fd(int fd) {
  if (fd < 0) return;
  pthread_mutex_lock(&g_flock_mu);
  for (jc_filelock *l = g_flocks; l != NULL; l = l->next) {
    if (l->valid && l->fd == fd) {
      jc_file_unlock_range(l->fd, l->position, lock_len_platform(l->position, l->size));
      l->valid = 0;
    }
  }
  pthread_mutex_unlock(&g_flock_mu);
}

static void throw_io_msg(const char *prefix, int err) {
  char errbuf[192];
  char msg[384];
  jc_sys_error_string(err, errbuf, sizeof errbuf);
  snprintf(msg, sizeof msg, "%s: %s", prefix, errbuf);
  jc_throw_class(jc_class_for_name("java/io/IOException"), msg);
}

int64_t jc_fc_lock(int64_t o, int64_t pos, int64_t size, int32_t shared, int32_t nonblock) {
  jc_raf *r = raf_of(o);
  if (!shared && !r->writable) {
    jc_throw_class(jc_class_for_name("java/nio/channels/NonWritableChannelException"),
                   "channel is not open for writing");
    return 0;
  }
  if (pos < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Negative position");
    return 0;
  }
  if (size < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Negative size");
    return 0;
  }
  if (size == 0) {
    size = 0x7fffffffffffffffLL - pos;
  } else if (pos > 0x7fffffffffffffffLL - size) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                   "Negative position + size");
    return 0;
  }
  int fd = jc_raf_fd(r);
  if (fd < 0) {
    jc_throw_class(jc_class_for_name("java/io/IOException"), "channel is closed");
    return 0;
  }
  uint64_t id0 = 0, id1 = 0;
  jc_file_identity(fd, &id0, &id1);
  int64_t end = size >= 0x7fffffffffffffffLL - pos ? 0x7fffffffffffffffLL : pos + size;
  pthread_mutex_lock(&g_flock_mu);
  for (jc_filelock *l = g_flocks; l != NULL; l = l->next) {
    if (!l->valid || l->id0 != id0 || l->id1 != id1) continue;
    int64_t le = l->size >= 0x7fffffffffffffffLL - l->position ? 0x7fffffffffffffffLL : l->position + l->size;
    if (pos < le && l->position < end) {
      pthread_mutex_unlock(&g_flock_mu);
      jc_throw_class(jc_class_for_name("java/nio/channels/OverlappingFileLockException"),
                     "overlapping file lock");
      return 0;
    }
  }
  pthread_mutex_unlock(&g_flock_mu);
  int rc = jc_file_lock_range(fd, pos, lock_len_platform(pos, size), shared, nonblock);
  if (rc == 1) return 0;
  if (rc < 0) {
    throw_io_msg("lock failed", jc_sys_error());
    return 0;
  }
  jc_filelock *l = (jc_filelock *)GC_MALLOC(sizeof *l);
  memset(l, 0, sizeof *l);
  l->fd = fd;
  l->position = pos;
  l->size = size;
  l->id0 = id0;
  l->id1 = id1;
  l->channel = o;
  l->shared = shared;
  l->valid = 1;
  pthread_mutex_lock(&g_flock_mu);
  l->next = g_flocks;
  g_flocks = l;
  pthread_mutex_unlock(&g_flock_mu);
  jc_object *lo = (jc_object *)jc_alloc(jc_class_for_name("java/nio/channels/FileLock"));
  *(jc_filelock **)((char *)lo + 8) = l;
  return (int64_t)(intptr_t)lo;
}

void jc_doc_filelock_init(int64_t o, int64_t channel, int64_t position, int64_t size, int32_t shared) {
  if (o == 0) jc_throw_null();
  jc_filelock *l = (jc_filelock *)GC_MALLOC(sizeof(jc_filelock));
  memset(l, 0, sizeof *l);
  l->fd = -1;
  l->position = position;
  l->size = size;
  l->channel = channel;
  l->shared = shared;
  l->valid = 1;
  *(jc_filelock **)((char *)(intptr_t)o + 8) = l;
}

static jc_filelock *filelock_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_filelock *l = *(jc_filelock **)((char *)(intptr_t)o + 8);
  if (l == NULL) jc_throw_null();
  return l;
}

void jc_filelock_release(int64_t o) {
  jc_filelock *l = filelock_of(o);
  pthread_mutex_lock(&g_flock_mu);
  if (l->valid) {
    jc_file_unlock_range(l->fd, l->position, lock_len_platform(l->position, l->size));
    l->valid = 0;
  }
  pthread_mutex_unlock(&g_flock_mu);
}

int32_t jc_filelock_isValid(int64_t o) { return filelock_of(o)->valid; }
int32_t jc_filelock_isShared(int64_t o) { return filelock_of(o)->shared; }
int32_t jc_filelock_isExclusive(int64_t o) { return !filelock_of(o)->shared; }
int64_t jc_filelock_position(int64_t o) { return filelock_of(o)->position; }
int64_t jc_filelock_size(int64_t o) { return filelock_of(o)->size; }
int64_t jc_filelock_channel(int64_t o) { return filelock_of(o)->channel; }

void jc_fc_close(int64_t o) {
  jc_raf *r = raf_of(o);
  if (!r->closed) {
    int fd = jc_raf_fd(r);
    release_locks_for_fd(fd);
    fclose(r->fp);
    r->closed = 1;
    r->fp = NULL;
  }
}
