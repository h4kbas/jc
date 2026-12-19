/* javax.imageio runtime: streams, registry/SPI, readers/writers and transforms. */
#include "jc.h"
#include "jc_codecs.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Shared image helpers exposed by jc_awt.c. */
extern int64_t jc_awt_image_new(int32_t w, int32_t h, int32_t type);
extern int32_t jc_awt_image_width(int64_t o);
extern int32_t jc_awt_image_height(int64_t o);
extern int32_t jc_awt_image_type(int64_t o);
extern uint32_t *jc_awt_image_pixels(int64_t o);

static int64_t new_metadata(const char *fmt);
void jc_img_stream_write_arr_off(int64_t o, int64_t arr, int32_t off, int32_t len);
void jc_img_reader_setInput3(int64_t o, int64_t input, int32_t seek_only, int32_t ignore_meta);
void jc_img_writer_setOutput(int64_t o, int64_t out);
int64_t jc_img_raster_createCompatibleWritableRaster2(int64_t o, int32_t w, int32_t h);
static int64_t new_list(void);
static int64_t new_obj(const char *name);
int64_t jc_img_iioImage_init_render(int64_t img, int64_t thumbs, int64_t meta);
int64_t jc_img_iioImage_init_raster(int64_t raster, int64_t thumbs, int64_t meta);
int64_t jc_img_iioImage_getRenderedImage(int64_t o);

static int64_t S(const char *s) {
  return s ? jc_string_from_utf8(s, (int32_t)strlen(s)) : 0;
}
static char *C(int64_t s) {
  if (s == 0) return NULL;
  jc_string *st = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)st->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < st->length; i++) {
    uint32_t c = st->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}
static int is_eq(int64_t s, const char *cs) {
  if (!s) return cs == NULL;
  char *u = C(s);
  return strcasecmp(u, cs) == 0;
}
static void throw_cls(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}
static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}
static void *state_at(int64_t o, int off, size_t sz) {
  if (o == 0) jc_throw_null();
  void **slot = (void **)((char *)(intptr_t)o + off);
  if (*slot == NULL) {
    void *p = GC_MALLOC(sz);
    memset(p, 0, sz);
    *slot = p;
  }
  return *slot;
}
static void *state8(int64_t o, size_t sz) { return state_at(o, 8, sz); }
static void *peek8(int64_t o) { return o ? *(void **)((char *)(intptr_t)o + 8) : NULL; }
static int class_is(int64_t o, const char *name) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  return k && k->name && strcmp(k->name, name) == 0;
}
static int class_has_prefix(int64_t o, const char *prefix) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  return k && k->name && strncmp(k->name, prefix, strlen(prefix)) == 0;
}
static int64_t new_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  if (l) jc_list_init(l);
  return l;
}
static int64_t new_byte_array(int32_t n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  return (int64_t)(intptr_t)a;
}
static int64_t string_array(const char *const *items, int32_t n) {
  jc_class *k = jc_class_for_name("[Ljava/lang/String;");
  int64_t a = (int64_t)(intptr_t)jc_newarray(k, n, 8);
  for (int32_t i = 0; i < n; i++) {
    jc_array *ar = (jc_array *)(intptr_t)a;
    *(int64_t *)(ar->data + (size_t)i * 8) = S(items[i]);
  }
  return a;
}
static double bits_d(int64_t b) { double d; memcpy(&d, &b, 8); return d; }
static int64_t d_bits(double d) { int64_t b; memcpy(&b, &d, 8); return b; }
static float bits_f(int64_t b) { float f; uint32_t u = (uint32_t)b; memcpy(&f, &u, 4); return f; }
static int64_t f_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return (int64_t)(uint64_t)u; }

static int64_t call_method(int64_t target, const char *name, const char *desc,
                           const int64_t *args, int32_t nargs) {
  if (!target) return 0;
  void *fn = jc_reflect_method_fn(jc_class_of(target), name, desc);
  if (!fn) return 0;
  int64_t argv[10] = {0};
  if (nargs + 1 > 10) return 0;
  argv[0] = target;
  for (int32_t i = 0; i < nargs; i++) argv[i + 1] = args[i];
  int64_t out = 0;
  int rc = jc_call_with_loader_caught(jc_class_of(target), fn, argv, nargs + 1, &out);
  if (rc != 0) return 0;
  return out;
}

/* ------------------------------------------------------------ byte streams */
typedef struct img_stream {
  uint32_t magic;
  uint8_t *data;
  int32_t len, cap, pos;
  int32_t is_out, closed;
  int32_t bitoff;
  int32_t markpos;
  int32_t le;
  int64_t target; /* OutputStream or InputStream target */
  char *path;
  int32_t dirty;
} img_stream;
#define IMG_STREAM_MAGIC 0x494D4753u

static int is_stream_cls(int64_t o) {
  if (!o) return 0;
  return class_has_prefix(o, "javax/imageio/stream/");
}
static img_stream *stream_of(int64_t o) {
  if (!o) jc_throw_null();
  img_stream *s = (img_stream *)peek8(o);
  if (!s || s->magic != IMG_STREAM_MAGIC) {
    s = (img_stream *)state8(o, sizeof(img_stream));
    s->magic = IMG_STREAM_MAGIC;
  }
  return s;
}
static void stream_reserve(img_stream *s, int32_t extra) {
  if (s->len + extra <= s->cap) return;
  int32_t cap = s->cap ? s->cap : 256;
  while (cap < s->len + extra) cap *= 2;
  uint8_t *nd = (uint8_t *)GC_MALLOC((size_t)cap);
  if (s->len > 0) memcpy(nd, s->data, (size_t)s->len);
  s->data = nd; s->cap = cap;
}
static void stream_append(img_stream *s, const uint8_t *p, int32_t n) {
  if (n <= 0) return;
  stream_reserve(s, n);
  memcpy(s->data + s->len, p, (size_t)n);
  s->len += n;
  s->dirty = 1;
}
static uint8_t *read_file_bytes(const char *path, int32_t *outlen) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz < 0) { fclose(f); return NULL; }
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)(sz > 0 ? sz : 1));
  size_t rd = sz > 0 ? fread(buf, 1, (size_t)sz, f) : 0;
  fclose(f);
  *outlen = (int32_t)rd;
  return buf;
}
static int write_file_bytes(const char *path, const uint8_t *p, int32_t n) {
  FILE *f = fopen(path, "wb");
  if (!f) return -1;
  size_t wr = n > 0 ? fwrite(p, 1, (size_t)n, f) : 0;
  int rc = fclose(f);
  return wr == (size_t)n && rc == 0 ? 0 : -1;
}
static void stream_sync(img_stream *s) {
  if (!s || !s->is_out || !s->dirty) return;
  if (s->target) {
    jc_out_write_bytes_any(s->target, s->data, s->len);
  } else if (s->path) {
    write_file_bytes(s->path, s->data, s->len);
  }
  s->dirty = 0;
}
static int64_t make_input_stream_bytes(const uint8_t *p, int32_t n) {
  int64_t o = new_obj("javax/imageio/stream/MemoryCacheImageInputStream");
  img_stream *s = stream_of(o);
  s->magic = IMG_STREAM_MAGIC;
  s->is_out = 0;
  s->data = (uint8_t *)p;
  s->len = n; s->cap = n; s->pos = 0;
  return o;
}
static int64_t make_output_stream(void) {
  int64_t o = new_obj("javax/imageio/stream/MemoryCacheImageOutputStream");
  img_stream *s = stream_of(o);
  s->magic = IMG_STREAM_MAGIC;
  s->is_out = 1;
  return o;
}
static int64_t stream_from_input_object(int64_t obj) {
  if (!obj) return 0;
  if (is_stream_cls(obj)) return obj;
  if (class_is(obj, "java/io/File")) {
    char *p = C(jc_file_getPath(obj));
    int32_t n = 0;
    uint8_t *b = read_file_bytes(p, &n);
    if (!b) throw_cls("java/io/FileNotFoundException", p);
    int64_t st = make_input_stream_bytes(b, n);
    stream_of(st)->target = obj;
    return st;
  }
  if (class_is(obj, "[B") || class_has_prefix(obj, "[B")) {
    jc_array *a = (jc_array *)(intptr_t)obj;
    uint8_t *b = (uint8_t *)GC_MALLOC((size_t)(a->length > 0 ? a->length : 1));
    if (a->length > 0) memcpy(b, a->data, (size_t)a->length);
    return make_input_stream_bytes(b, a->length);
  }
  int64_t bytes = jc_is_read_all_bytes(obj);
  jc_array *a = (jc_array *)(intptr_t)bytes;
  return make_input_stream_bytes((const uint8_t *)a->data, a->length);
}
static int64_t stream_from_output_object(int64_t obj) {
  if (!obj) return 0;
  if (is_stream_cls(obj)) return obj;
  int64_t st = make_output_stream();
  img_stream *s = stream_of(st);
  if (class_is(obj, "java/io/File")) {
    s->path = C(jc_file_getPath(obj));
    int64_t existing = 0;
    int32_t existing_n = 0;
    (void)existing; (void)existing_n;
  } else {
    s->target = obj;
  }
  return st;
}
static int64_t slurp_object_bytes(int64_t obj, int32_t *outlen) {
  if (is_stream_cls(obj)) {
    img_stream *s = stream_of(obj);
    uint8_t *p = (uint8_t *)GC_MALLOC((size_t)(s->len > 0 ? s->len : 1));
    if (s->len > 0) memcpy(p, s->data, (size_t)s->len);
    *outlen = s->len;
    if (s->pos > 0 && s->pos <= s->len) {
      int32_t rn = s->len - s->pos;
      uint8_t *q = (uint8_t *)GC_MALLOC((size_t)(rn > 0 ? rn : 1));
      if (rn > 0) memcpy(q, s->data + s->pos, (size_t)rn);
      *outlen = rn;
      return (int64_t)(intptr_t)q;
    }
    return (int64_t)(intptr_t)p;
  }
  if (class_is(obj, "java/io/File")) {
    return (int64_t)(intptr_t)read_file_bytes(C(jc_file_getPath(obj)), outlen);
  }
  if (class_is(obj, "[B")) {
    jc_array *a = (jc_array *)(intptr_t)obj;
    *outlen = a->length;
    return (int64_t)(intptr_t)a->data;
  }
  int64_t bytes = jc_is_read_all_bytes(obj);
  jc_array *a = (jc_array *)(intptr_t)bytes;
  uint8_t *p = (uint8_t *)GC_MALLOC((size_t)(a->length > 0 ? a->length : 1));
  if (a->length > 0) memcpy(p, a->data, (size_t)a->length);
  *outlen = a->length;
  return (int64_t)(intptr_t)p;
}

void jc_img_stream_ctor_file_in(int64_t o, int64_t file) {
  img_stream *s = stream_of(o);
  s->magic = IMG_STREAM_MAGIC;
  char *path = C(jc_file_getPath(file));
  int32_t n = 0;
  uint8_t *b = read_file_bytes(path, &n);
  if (!b) throw_cls("java/io/FileNotFoundException", path);
  s->data = b; s->len = n; s->cap = n; s->pos = 0; s->is_out = 0;
}
void jc_img_stream_ctor_file_out(int64_t o, int64_t file) {
  img_stream *s = stream_of(o);
  s->magic = IMG_STREAM_MAGIC;
  s->path = C(jc_file_getPath(file));
  s->is_out = 1;
}
void jc_img_stream_ctor_input(int64_t o, int64_t in) {
  img_stream *s = stream_of(o);
  s->magic = IMG_STREAM_MAGIC;
  int64_t bytes = jc_is_read_all_bytes(in);
  jc_array *a = (jc_array *)(intptr_t)bytes;
  uint8_t *b = (uint8_t *)GC_MALLOC((size_t)(a->length > 0 ? a->length : 1));
  if (a->length > 0) memcpy(b, a->data, (size_t)a->length);
  s->data = b; s->len = a->length; s->cap = a->length; s->pos = 0; s->is_out = 0;
}
void jc_img_stream_ctor_output(int64_t o, int64_t out) {
  img_stream *s = stream_of(o);
  s->magic = IMG_STREAM_MAGIC;
  s->target = out; s->is_out = 1;
}

/* Stream Java methods. */
int32_t jc_img_stream_read(int64_t o) {
  img_stream *s = stream_of(o);
  if (s->pos >= s->len) return -1;
  return s->data[s->pos++];
}
int32_t jc_img_stream_read_arr_off(int64_t o, int64_t arr, int32_t off, int32_t len) {
  img_stream *s = stream_of(o);
  if (!arr) { throw_cls("java/lang/NullPointerException", NULL); return 0; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) throw_cls("java/lang/IndexOutOfBoundsException", NULL);
  int32_t n = s->len - s->pos;
  if (n <= 0) return -1;
  if (n > len) n = len;
  if (n > 0) memcpy((uint8_t *)a->data + off, s->data + s->pos, (size_t)n);
  s->pos += n;
  return n;
}
int32_t jc_img_stream_read_arr(int64_t o, int64_t arr) {
  if (!arr) { throw_cls("java/lang/NullPointerException", NULL); return 0; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  return jc_img_stream_read_arr_off(o, arr, 0, a->length);
}
int32_t jc_img_stream_read_arr_count(int64_t o, int64_t arr, int32_t off, int32_t len) {
  return jc_img_stream_read_arr_off(o, arr, off, len);
}
int32_t jc_img_stream_read1(int64_t o) { return jc_img_stream_read(o); }
int32_t jc_img_stream_read_byte1(int64_t o) {
  int64_t v = jc_img_stream_read(o);
  if (v < 0) throw_cls("java/io/EOFException", NULL);
  int32_t b = (int32_t)v;
  if (b >= 128) b -= 256;
  return b;
}
int32_t jc_img_stream_read_ubyte(int64_t o) {
  int64_t v = jc_img_stream_read(o);
  if (v < 0) throw_cls("java/io/EOFException", NULL);
  return (int32_t)v;
}
int32_t jc_img_stream_read_bool(int64_t o) { return jc_img_stream_read_ubyte(o) != 0; }
int32_t jc_img_stream_read_short(int64_t o) {
  img_stream *s = stream_of(o);
  uint8_t b[2];
  for (int i = 0; i < 2; i++) { int32_t v = jc_img_stream_read(o); if (v < 0) throw_cls("java/io/EOFException", NULL); b[s->le ? 1 - i : i] = (uint8_t)v; }
  return (int16_t)((b[0] << 8) | b[1]);
}
int32_t jc_img_stream_read_ushort(int64_t o) {
  img_stream *s = stream_of(o);
  uint8_t b[2];
  for (int i = 0; i < 2; i++) { int32_t v = jc_img_stream_read(o); if (v < 0) throw_cls("java/io/EOFException", NULL); b[s->le ? 1 - i : i] = (uint8_t)v; }
  return (b[0] << 8) | b[1];
}
int32_t jc_img_stream_read_char(int64_t o) { return jc_img_stream_read_ushort(o); }
int32_t jc_img_stream_read_int(int64_t o) {
  img_stream *s = stream_of(o);
  uint8_t b[4];
  for (int i = 0; i < 4; i++) { int32_t v = jc_img_stream_read(o); if (v < 0) throw_cls("java/io/EOFException", NULL); b[s->le ? 3 - i : i] = (uint8_t)v; }
  return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3]);
}
int64_t jc_img_stream_read_uint(int64_t o) { return (uint32_t)jc_img_stream_read_int(o); }
int64_t jc_img_stream_read_long(int64_t o) {
  uint32_t hi = (uint32_t)jc_img_stream_read_int(o);
  uint32_t lo = (uint32_t)jc_img_stream_read_int(o);
  return (int64_t)(((uint64_t)hi << 32) | lo);
}
int64_t jc_img_stream_read_float(int64_t o) { uint32_t u = (uint32_t)jc_img_stream_read_int(o); float f; memcpy(&f, &u, 4); return f_bits(f); }
int64_t jc_img_stream_read_double(int64_t o) { uint64_t u = (uint64_t)jc_img_stream_read_long(o); double d; memcpy(&d, &u, 8); return d_bits(d); }
void jc_img_stream_read_fully(int64_t o, int64_t arr, int32_t off, int32_t len) {
  img_stream *s = stream_of(o);
  if (!arr) { throw_cls("java/lang/NullPointerException", NULL); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) throw_cls("java/lang/IndexOutOfBoundsException", NULL);
  for (int32_t i = 0; i < len; i++) {
    int64_t v = jc_img_stream_read(o);
    if (v < 0) throw_cls("java/io/EOFException", NULL);
    ((uint8_t *)a->data)[off + i] = (uint8_t)v;
  }
  (void)s;
}
void jc_img_stream_read_fully_all(int64_t o, int64_t arr) {
  if (!arr) { throw_cls("java/lang/NullPointerException", NULL); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_img_stream_read_fully(o, arr, 0, a->length);
}
int64_t jc_img_stream_getpos(int64_t o) { return stream_of(o)->pos; }
int64_t jc_img_stream_length(int64_t o) { return stream_of(o)->len; }
int32_t jc_img_stream_get_bitoff(int64_t o) { return stream_of(o)->bitoff; }
void jc_img_stream_set_bitoff(int64_t o, int32_t v) { stream_of(o)->bitoff = v; }
int32_t jc_img_stream_read_bit(int64_t o) {
  img_stream *s = stream_of(o);
  if (s->bitoff == 0) {
    int64_t v = jc_img_stream_read(o);
    if (v < 0) throw_cls("java/io/EOFException", NULL);
    s->data[s->pos - 1] = (uint8_t)v;
    s->bitoff = 8;
  }
  int32_t b = (s->data[s->pos - 1] >> (s->bitoff - 1)) & 1;
  s->bitoff--;
  return b;
}
int64_t jc_img_stream_read_bits(int64_t o, int32_t n) {
  int64_t v = 0;
  for (int32_t i = 0; i < n; i++) v = (v << 1) | jc_img_stream_read_bit(o);
  return v;
}
int32_t jc_img_stream_skip_bytes(int64_t o, int32_t n) {
  img_stream *s = stream_of(o);
  if (n < 0) throw_cls("java/lang/IllegalArgumentException", NULL);
  int32_t rem = s->len - s->pos;
  int32_t k = n < rem ? n : rem;
  s->pos += k;
  return k;
}
int64_t jc_img_stream_skip_bytes_long(int64_t o, int64_t n) {
  if (n < 0) throw_cls("java/lang/IllegalArgumentException", NULL);
  img_stream *s = stream_of(o);
  int64_t rem = s->len - s->pos;
  int64_t k = n < rem ? n : rem;
  s->pos += (int32_t)k;
  return k;
}
void jc_img_stream_seek(int64_t o, int64_t pos) {
  img_stream *s = stream_of(o);
  if (pos < 0) throw_cls("java/io/IOException", "negative seek");
  if (s->is_out && pos > s->cap) { stream_reserve(s, (int32_t)pos - s->len); }
  s->pos = (int32_t)pos;
  if (s->is_out && s->pos > s->len) { memset(s->data + s->len, 0, (size_t)(s->pos - s->len)); s->len = s->pos; }
  s->bitoff = 0;
}
void jc_img_stream_mark(int64_t o) { stream_of(o)->markpos = stream_of(o)->pos; }
void jc_img_stream_reset(int64_t o) { img_stream *s = stream_of(o); s->pos = s->markpos; s->bitoff = 0; }
void jc_img_stream_flush_before(int64_t o, int64_t pos) { (void)o; (void)pos; }
void jc_img_stream_flush(int64_t o) { stream_sync(stream_of(o)); }
int64_t jc_img_stream_flushed_pos(int64_t o) { (void)o; return 0; }
int32_t jc_img_stream_is_cached(int64_t o) { (void)o; return 1; }
int32_t jc_img_stream_is_cached_mem(int64_t o) { (void)o; return 1; }
int32_t jc_img_stream_is_cached_file(int64_t o) { (void)o; return 0; }
void jc_img_stream_close(int64_t o) {
  img_stream *s = stream_of(o);
  if (s->closed) return;
  stream_sync(s);
  s->closed = 1;
}
int64_t jc_img_stream_byteorder_get(int64_t o) {
  img_stream *s = stream_of(o);
  return jc_byteorder_const(s->le);
}
void jc_img_stream_byteorder_set(int64_t o, int64_t order) {
  img_stream *s = stream_of(o);
  s->le = jc_byteorder_le(order);
}
/* output methods */
void jc_img_stream_write1(int64_t o, int32_t b) {
  img_stream *s = stream_of(o);
  if (!s->is_out) throw_cls("java/io/IOException", "not an output stream");
  uint8_t v = (uint8_t)b;
  if (s->pos > s->len) {
    stream_reserve(s, s->pos - s->len);
    memset(s->data + s->len, 0, (size_t)(s->pos - s->len));
    s->len = s->pos;
  }
  if (s->pos == s->len) {
    stream_append(s, &v, 1);
    s->pos = s->len;
  } else {
    s->data[s->pos++] = v;
    s->dirty = 1;
  }
}
void jc_img_stream_write_arr(int64_t o, int64_t arr) {
  if (!arr) { throw_cls("java/lang/NullPointerException", NULL); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  jc_img_stream_write_arr_off(o, arr, 0, a->length);
}
void jc_img_stream_write_arr_off(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (!arr) { throw_cls("java/lang/NullPointerException", NULL); return; }
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) throw_cls("java/lang/IndexOutOfBoundsException", NULL);
  if (len <= 0) return;
  img_stream *s = stream_of(o);
  if (!s->is_out) throw_cls("java/io/IOException", "not an output stream");
  if (s->pos == s->len) { stream_append(s, (uint8_t *)a->data + off, len); s->pos = s->len; return; }
  if (s->pos > s->len) { stream_reserve(s, s->pos - s->len); memset(s->data + s->len, 0, (size_t)(s->pos - s->len)); s->len = s->pos; }
  int32_t end = s->pos + len;
  if (end > s->len) { stream_reserve(s, end - s->len); memset(s->data + s->len, 0, (size_t)(end - s->len)); s->len = end; }
  memcpy(s->data + s->pos, (uint8_t *)a->data + off, (size_t)len);
  s->pos = end; s->dirty = 1;
}
void jc_img_stream_write_bool(int64_t o, int32_t v) { jc_img_stream_write1(o, v ? 1 : 0); }
void jc_img_stream_write_byte(int64_t o, int32_t v) { jc_img_stream_write1(o, v); }
void jc_img_stream_write_short(int64_t o, int32_t v) {
  img_stream *s = stream_of(o);
  uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
  if (s->le) { uint8_t t = b[0]; b[0] = b[1]; b[1] = t; }
  for (int i = 0; i < 2; i++) jc_img_stream_write1(o, b[i]);
}
void jc_img_stream_write_char(int64_t o, int32_t v) { jc_img_stream_write_short(o, v); }
void jc_img_stream_write_int(int64_t o, int32_t v) {
  img_stream *s = stream_of(o);
  uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  if (s->le) { uint8_t t = b[0]; b[0] = b[3]; b[3] = t; t = b[1]; b[1] = b[2]; b[2] = t; }
  for (int i = 0; i < 4; i++) jc_img_stream_write1(o, b[i]);
}
void jc_img_stream_write_long(int64_t o, int64_t v) {
  img_stream *s = stream_of(o);
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)((uint64_t)v >> (56 - i * 8));
  if (s->le) for (int i = 0; i < 4; i++) { uint8_t t = b[i]; b[i] = b[7 - i]; b[7 - i] = t; }
  for (int i = 0; i < 8; i++) jc_img_stream_write1(o, b[i]);
}
void jc_img_stream_write_float(int64_t o, int64_t bits) { jc_img_stream_write_int(o, (int32_t)bits); }
void jc_img_stream_write_double(int64_t o, int64_t bits) { jc_img_stream_write_long(o, bits); }
void jc_img_stream_write_bit(int64_t o, int32_t v) {
  img_stream *s = stream_of(o);
  if (s->bitoff == 0) { jc_img_stream_write1(o, 0); s->pos--; }
  if (s->pos >= s->len) s->pos = s->len;
  if (s->pos == 0) { jc_img_stream_write1(o, 0); s->pos--; s->len = s->pos + 1; }
  if (s->bitoff == 0) { s->data[s->pos] = 0; s->pos++; s->len = s->pos; s->bitoff = 8; }
  if (v) s->data[s->pos - 1] |= (uint8_t)(1 << (s->bitoff - 1));
  s->bitoff--;
  s->dirty = 1;
}
void jc_img_stream_write_bits(int64_t o, int64_t v, int32_t n) {
  for (int32_t i = n - 1; i >= 0; i--) jc_img_stream_write_bit(o, (int32_t)((v >> i) & 1));
}
/* ------------------------------------------------------------ registry/SPI */
typedef struct img_spi {
  int32_t fmt;
  int32_t is_writer;
  int64_t names, suffixes, mimes, vendor, version, plugin;
} img_spi;
static int64_t g_providers = 0;
static int64_t g_registry = 0;
static int g_use_cache = 1;
static int64_t g_cache_dir = 0;

static const char *fmt_name(int32_t fmt) {
  switch (fmt) {
    case JC_IMG_FMT_PNG: return "png";
    case JC_IMG_FMT_JPEG: return "jpeg";
    case JC_IMG_FMT_GIF: return "gif";
    case JC_IMG_FMT_BMP: return "bmp";
    case JC_IMG_FMT_WBMP: return "wbmp";
    default: return NULL;
  }
}
static const char *fmt_upper(int32_t fmt) {
  switch (fmt) {
    case JC_IMG_FMT_PNG: return "PNG";
    case JC_IMG_FMT_JPEG: return "JPEG";
    case JC_IMG_FMT_GIF: return "GIF";
    case JC_IMG_FMT_BMP: return "BMP";
    case JC_IMG_FMT_WBMP: return "WBMP";
    default: return NULL;
  }
}
static int32_t format_from_name(const char *s) {
  if (!s) return -1;
  if (strcasecmp(s, "png") == 0) return JC_IMG_FMT_PNG;
  if (strcasecmp(s, "jpeg") == 0 || strcasecmp(s, "jpg") == 0) return JC_IMG_FMT_JPEG;
  if (strcasecmp(s, "gif") == 0) return JC_IMG_FMT_GIF;
  if (strcasecmp(s, "bmp") == 0) return JC_IMG_FMT_BMP;
  if (strcasecmp(s, "wbmp") == 0) return JC_IMG_FMT_WBMP;
  if (strcasecmp(s, "image/png") == 0 || strcasecmp(s, "image/x-png") == 0) return JC_IMG_FMT_PNG;
  if (strcasecmp(s, "image/jpeg") == 0) return JC_IMG_FMT_JPEG;
  if (strcasecmp(s, "image/gif") == 0) return JC_IMG_FMT_GIF;
  if (strcasecmp(s, "image/bmp") == 0) return JC_IMG_FMT_BMP;
  if (strcasecmp(s, "image/vnd.wap.wbmp") == 0) return JC_IMG_FMT_WBMP;
  return -1;
}
static int32_t spi_fmt(int64_t o, int32_t *is_writer) {
  if (is_writer) *is_writer = 0;
  if (!o) return -1;
  if (class_is(o, "javax/imageio/spi/ImageReaderSpi") || class_is(o, "javax/imageio/spi/ImageWriterSpi")) {
    img_spi *sp = (img_spi *)peek8(o);
    if (sp) { if (is_writer) *is_writer = sp->is_writer; return sp->fmt; }
  }
  return -1;
}
static int64_t make_spi_obj(int32_t fmt, int32_t is_writer) {
  int64_t o = new_obj(is_writer ? "javax/imageio/spi/ImageWriterSpi" : "javax/imageio/spi/ImageReaderSpi");
  img_spi *sp = (img_spi *)state8(o, sizeof(img_spi));
  sp->fmt = fmt; sp->is_writer = is_writer;
  return o;
}
void jc_img_spi_ctor_common_fields(int64_t o, int32_t is_writer, int64_t vendor, int64_t version,
                                  int64_t names, int64_t suffixes, int64_t mimes, int64_t plugin) {
  img_spi *sp = (img_spi *)state8(o, sizeof(img_spi));
  sp->fmt = -1; sp->is_writer = is_writer;
  sp->vendor = vendor; sp->version = version; sp->names = names;
  sp->suffixes = suffixes; sp->mimes = mimes; sp->plugin = plugin;
}
void jc_img_readerSpi_ctor_long(int64_t o, int64_t vendor, int64_t version, int64_t names,
                                int64_t suffixes, int64_t mimes, int64_t plugin,
                                int64_t inputTypes, int64_t writerSpiNames, int32_t stdStream,
                                int64_t nativeStream, int64_t nativeStreamCls, int64_t extraStream,
                                int64_t extraStreamCls, int32_t stdImage, int64_t nativeImage,
                                int64_t nativeImageCls, int64_t extraImage, int64_t extraImageCls) {
  (void)inputTypes; (void)writerSpiNames; (void)stdStream; (void)nativeStream; (void)nativeStreamCls;
  (void)extraStream; (void)extraStreamCls; (void)stdImage; (void)nativeImage; (void)nativeImageCls;
  (void)extraImage; (void)extraImageCls;
  jc_img_spi_ctor_common_fields(o, 0, vendor, version, names, suffixes, mimes, plugin);
}
void jc_img_writerSpi_ctor_long(int64_t o, int64_t vendor, int64_t version, int64_t names,
                                int64_t suffixes, int64_t mimes, int64_t plugin,
                                int64_t outputTypes, int64_t readerSpiNames, int32_t stdStream,
                                int64_t nativeStream, int64_t nativeStreamCls, int64_t extraStream,
                                int64_t extraStreamCls, int32_t stdImage, int64_t nativeImage,
                                int64_t nativeImageCls, int64_t extraImage, int64_t extraImageCls) {
  (void)outputTypes; (void)readerSpiNames; (void)stdStream; (void)nativeStream; (void)nativeStreamCls;
  (void)extraStream; (void)extraStreamCls; (void)stdImage; (void)nativeImage; (void)nativeImageCls;
  (void)extraImage; (void)extraImageCls;
  jc_img_spi_ctor_common_fields(o, 1, vendor, version, names, suffixes, mimes, plugin);
}
static void ensure_registry(void) {
  if (g_providers) return;
  g_providers = new_list();
  for (int32_t f = 0; f <= 4; f++) jc_list_add(g_providers, make_spi_obj(f, 0));
  for (int32_t f = 0; f <= 4; f++) jc_list_add(g_providers, make_spi_obj(f, 1));
}
static int32_t provider_matches(int64_t p, int32_t want_writer, int32_t fmt) {
  int32_t iw = 0;
  int32_t pf = spi_fmt(p, &iw);
  if (pf >= 0 && iw != want_writer) return 0;
  if (pf >= 0 && fmt >= 0 && pf != fmt) return 0;
  return 1;
}
static int64_t providers_iterator(int32_t want_writer, int32_t fmt, int32_t filter_kind) {
  ensure_registry();
  int64_t out = new_list();
  int32_t n = jc_list_size(g_providers);
  for (int32_t i = 0; i < n; i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0;
    int32_t pf = spi_fmt(p, &iw);
    if (pf >= 0 && iw != want_writer) continue;
    if (fmt >= 0 && pf >= 0 && pf != fmt) continue;
    if (pf < 0) {
      /* custom provider: inspect via callbacks */
      if (filter_kind == 0) {
        int64_t names = call_method(p, "getFormatNames", "()[Ljava/lang/String;", NULL, 0);
        if (names) {
          jc_array *a = (jc_array *)(intptr_t)names;
          int found = 0;
          for (int32_t j = 0; j < a->length; j++) {
            int64_t s = *(int64_t *)(a->data + (size_t)j * 8);
            if (fmt >= 0 && is_eq(s, fmt_name(fmt))) { found = 1; break; }
            if (fmt < 0) { found = 1; break; }
          }
          if (!found) continue;
        }
      }
    }
    jc_list_add(out, p);
  }
  return jc_list_iterator(out);
}
static void register_provider(int64_t p) {
  ensure_registry();
  if (!p) return;
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) if (jc_list_get(g_providers, i) == p) return;
  jc_list_add(g_providers, p);
}

int64_t jc_img_IIORegistry_getDefaultInstance(void) {
  ensure_registry();
  if (!g_registry) g_registry = new_obj("javax/imageio/spi/IIORegistry");
  return g_registry;
}
void jc_img_ServiceRegistry_register1(int64_t reg, int64_t p) { (void)reg; register_provider(p); }
int32_t jc_img_ServiceRegistry_register2(int64_t reg, int64_t p, int64_t cat) { (void)reg; (void)cat; register_provider(p); return 1; }
void jc_img_ServiceRegistry_registerAll(int64_t reg, int64_t it) {
  (void)reg;
  if (!it) return;
  if (class_is(it, "java/util/ArrayList") || class_is(it, "java/util/List")) {
    for (int32_t i = 0; i < jc_list_size(it); i++) register_provider(jc_list_get(it, i));
    return;
  }
  for (;;) {
    int64_t hv = call_method(it, "hasNext", "()Z", NULL, 0);
    if (!hv) break;
    int64_t p = call_method(it, "next", "()Ljava/lang/Object;", NULL, 0);
    if (!p) break;
    register_provider(p);
  }
}
int32_t jc_img_ServiceRegistry_contains(int64_t reg, int64_t p) {
  (void)reg; ensure_registry();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) if (jc_list_get(g_providers, i) == p) return 1;
  return 0;
}
void jc_img_ServiceRegistry_deregister1(int64_t reg, int64_t p) {
  (void)reg; ensure_registry();
  jc_list_remove_obj(g_providers, p);
}
int32_t jc_img_ServiceRegistry_deregister2(int64_t reg, int64_t p, int64_t cat) {
  (void)reg; (void)cat; ensure_registry(); return jc_list_remove_obj(g_providers, p) ? 1 : 0;
}
void jc_img_ServiceRegistry_deregisterAll(int64_t reg) { (void)reg; if (g_providers) jc_list_clear(g_providers); }
void jc_img_ServiceRegistry_deregisterAllCat(int64_t reg, int64_t cat) { (void)reg; (void)cat; if (g_providers) jc_list_clear(g_providers); }
int64_t jc_img_ServiceRegistry_getServiceProviders(int64_t reg, int64_t type, int32_t ordered) {
  (void)reg; (void)ordered;
  ensure_registry();
  int64_t out = new_list();
  int32_t n = jc_list_size(g_providers);
  for (int32_t i = 0; i < n; i++) {
    int64_t p = jc_list_get(g_providers, i);
    if (type && !jc_instanceof(p, (jc_class *)(intptr_t)type)) continue;
    jc_list_add(out, p);
  }
  return jc_list_iterator(out);
}
int64_t jc_img_ServiceRegistry_getServiceProvidersFilter(int64_t reg, int64_t type, int64_t filter, int32_t ordered) {
  (void)reg; (void)ordered; ensure_registry();
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    if (type && !call_method(type, "isInstance", "(Ljava/lang/Object;)Z", &p, 1)) continue;
    if (filter) {
      int64_t ok = call_method(filter, "filter", "(Ljava/lang/Object;)Z", &p, 1);
      if (!ok) continue;
    }
    jc_list_add(out, p);
  }
  return jc_list_iterator(out);
}
int64_t jc_img_ServiceRegistry_getServiceProviderByClass(int64_t reg, int64_t cls) {
  (void)reg; ensure_registry();
  jc_class *want = (jc_class *)(intptr_t)cls;
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    if (cls && jc_class_of(p) == want) return p;
  }
  return 0;
}
int32_t jc_img_ServiceRegistry_setOrdering(int64_t reg, int64_t cat, int64_t a, int64_t b) { (void)reg; (void)cat; (void)a; (void)b; return 0; }
int32_t jc_img_ServiceRegistry_unsetOrdering(int64_t reg, int64_t cat, int64_t a, int64_t b) { (void)reg; (void)cat; (void)a; (void)b; return 0; }
int64_t jc_img_ServiceRegistry_getCategories(int64_t reg) { (void)reg; return jc_list_iterator(new_list()); }
int64_t jc_img_ServiceRegistry_lookupProviders(int64_t cls) { (void)cls; return providers_iterator(0, -1, 1); }

/* SPI instance methods. */
int64_t jc_img_spi_getFormatNames(int64_t o) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) {
    img_spi *sp = (img_spi *)peek8(o);
    if (sp && sp->names) return sp->names;
    int64_t r = call_method(o, "getFormatNames", "()[Ljava/lang/String;", NULL, 0);
    return r;
  }
  const char *items[3]; int32_t n = 0;
  items[n++] = fmt_name(f);
  const char *up = fmt_upper(f);
  if (strcmp(up, fmt_name(f)) != 0) items[n++] = up;
  if (f == JC_IMG_FMT_JPEG) items[n++] = "jpg";
  return string_array(items, n);
}
int64_t jc_img_spi_getFileSuffixes(int64_t o) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) {
    img_spi *sp = (img_spi *)peek8(o);
    if (sp && sp->suffixes) return sp->suffixes;
    return call_method(o, "getFileSuffixes", "()[Ljava/lang/String;", NULL, 0);
  }
  if (f == JC_IMG_FMT_JPEG) { const char *it[] = {"jpeg", "jpg"}; return string_array(it, 2); }
  const char *it[] = {fmt_name(f)};
  return string_array(it, 1);
}
int64_t jc_img_spi_getMIMETypes(int64_t o) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) {
    img_spi *sp = (img_spi *)peek8(o);
    if (sp && sp->mimes) return sp->mimes;
    return call_method(o, "getMIMETypes", "()[Ljava/lang/String;", NULL, 0);
  }
  switch (f) {
    case JC_IMG_FMT_PNG: { const char *it[] = {"image/png", "image/x-png"}; return string_array(it, 2); }
    case JC_IMG_FMT_JPEG: { const char *it[] = {"image/jpeg"}; return string_array(it, 1); }
    case JC_IMG_FMT_GIF: { const char *it[] = {"image/gif"}; return string_array(it, 1); }
    case JC_IMG_FMT_BMP: { const char *it[] = {"image/bmp"}; return string_array(it, 1); }
    case JC_IMG_FMT_WBMP: { const char *it[] = {"image/vnd.wap.wbmp"}; return string_array(it, 1); }
  }
  const char *it[] = {""};
  return string_array(it, 0);
}
int64_t jc_img_spi_getVendorName(int64_t o) {
  img_spi *sp = (img_spi *)peek8(o);
  return sp && sp->vendor ? sp->vendor : S("JC");
}
int64_t jc_img_spi_getVersion(int64_t o) {
  img_spi *sp = (img_spi *)peek8(o);
  return sp && sp->version ? sp->version : S("1.0");
}
int64_t jc_img_spi_getDescription(int64_t o, int64_t locale) {
  (void)locale;
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) { int64_t r = call_method(o, "getDescription", "(Ljava/util/Locale;)Ljava/lang/String;", &locale, 1); if (r) return r; return S("Image SPI"); }
  char buf[128];
  snprintf(buf, sizeof buf, "%s %s image %s", fmt_upper(f >= 0 ? f : 0), fmt_name(f >= 0 ? f : 0), iw ? "writer" : "reader");
  return S(buf);
}
int64_t jc_img_spi_getPluginClassName(int64_t o) {
  img_spi *sp = (img_spi *)peek8(o);
  return sp && sp->plugin ? sp->plugin : S("javax.imageio.spi.ImageReaderWriterSpi");
}
int64_t jc_img_spi_getInputTypes(int64_t o) { (void)o; return 0; }
int64_t jc_img_spi_getOutputTypes(int64_t o) { (void)o; return 0; }
int64_t jc_img_spi_getWriterSpiNames(int64_t o) { (void)o; return 0; }
int64_t jc_img_spi_getReaderSpiNames(int64_t o) { (void)o; return 0; }
int32_t jc_img_spi_isFormatLossless(int64_t o) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  return f != JC_IMG_FMT_JPEG;
}
int32_t jc_img_spi_canDecodeInput(int64_t o, int64_t input) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) return call_method(o, "canDecodeInput", "(Ljava/lang/Object;)Z", &input, 1);
  int32_t n = 0;
  int64_t p = slurp_object_bytes(input, &n);
  if (!p || n <= 0) return 0;
  return jc_codec_detect((const uint8_t *)(intptr_t)p, n) == f;
}
int32_t jc_img_spi_canEncodeImage_type(int64_t o, int64_t type) { (void)o; (void)type; return 1; }
int32_t jc_img_spi_canEncodeImage_img(int64_t o, int64_t img) { (void)o; (void)img; return 1; }
int32_t jc_img_spi_isOwnReader(int64_t o, int64_t r) { (void)o; (void)r; return 0; }
int32_t jc_img_spi_isOwnWriter(int64_t o, int64_t w) { (void)o; (void)w; return 0; }

/* Reader/writer state (declared early for SPI factories). */
typedef struct img_reader {
  int32_t fmt;
  jc_img_frame *frames;
  int32_t nframes;
  int32_t decoded;
  int64_t input;
  int64_t spi;
  int32_t seek_forward, ignore_meta, min_index;
  int64_t locale;
  int32_t aborted;
} img_reader;
typedef struct img_writer {
  int32_t fmt;
  int64_t output;
  int64_t spi;
  int64_t locale;
  int32_t aborted;
} img_writer;

static int64_t new_reader(int32_t fmt, int64_t spi);
static int64_t new_writer(int32_t fmt, int64_t spi);

static int64_t spi_create_reader(int64_t o, int32_t with_arg, int64_t arg) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) {
    int64_t r;
    if (with_arg) r = call_method(o, "createReaderInstance", "(Ljava/lang/Object;)Ljavax/imageio/ImageReader;", &arg, 1);
    else {
      r = call_method(o, "createReaderInstance", "()Ljavax/imageio/ImageReader;", NULL, 0);
      if (!r) r = call_method(o, "createReaderInstance", "(Ljava/lang/Object;)Ljavax/imageio/ImageReader;", NULL, 0);
    }
    return r;
  }
  int64_t r = new_reader(f, o);
  if (with_arg) jc_img_reader_setInput3(r, arg, 0, 0);
  return r;
}
int64_t jc_img_readerSpi_createReaderInstance0(int64_t o) { return spi_create_reader(o, 0, 0); }
int64_t jc_img_readerSpi_createReaderInstance1(int64_t o, int64_t arg) { return spi_create_reader(o, 1, arg); }
static int64_t spi_create_writer(int64_t o, int32_t with_arg, int64_t arg) {
  int32_t iw = 0; int32_t f = spi_fmt(o, &iw);
  if (f < 0) {
    int64_t w;
    if (with_arg) w = call_method(o, "createWriterInstance", "(Ljava/lang/Object;)Ljavax/imageio/ImageWriter;", &arg, 1);
    else {
      w = call_method(o, "createWriterInstance", "()Ljavax/imageio/ImageWriter;", NULL, 0);
      if (!w) w = call_method(o, "createWriterInstance", "(Ljava/lang/Object;)Ljavax/imageio/ImageWriter;", NULL, 0);
    }
    return w;
  }
  int64_t w = new_writer(f, o);
  if (with_arg) jc_img_writer_setOutput(w, arg);
  return w;
}
int64_t jc_img_writerSpi_createWriterInstance0(int64_t o) { return spi_create_writer(o, 0, 0); }
int64_t jc_img_writerSpi_createWriterInstance1(int64_t o, int64_t arg) { return spi_create_writer(o, 1, arg); }

/* ------------------------------------------------------------ ImageIO static */
int64_t jc_img_read_stream(int64_t stream);
static int64_t decode_to_image(int32_t fmt, const uint8_t *data, int32_t len, int32_t index,
                               jc_img_frame **frames_out, int32_t *nframes_out);

void jc_img_scanForPlugins(void) { ensure_registry(); }
void jc_img_setUseCache(int32_t v) { g_use_cache = v != 0; }
int32_t jc_img_getUseCache(void) { return g_use_cache; }
void jc_img_setCacheDirectory(int64_t f) { g_cache_dir = f; }
int64_t jc_img_getCacheDirectory(void) { return g_cache_dir; }
int64_t jc_img_createImageInputStream(int64_t obj) { return stream_from_input_object(obj); }
int64_t jc_img_createImageOutputStream(int64_t obj) { return stream_from_output_object(obj); }

int64_t jc_img_readerFormatNames(void) {
  const char *it[] = {"PNG","png","JPEG","jpeg","jpg","JPG","GIF","gif","BMP","bmp","WBMP","wbmp"};
  return string_array(it, (int32_t)(sizeof(it) / sizeof(it[0])));
}
int64_t jc_img_writerFormatNames(void) { return jc_img_readerFormatNames(); }
int64_t jc_img_readerFileSuffixes(void) {
  const char *it[] = {"png","jpeg","jpg","gif","bmp","wbmp"};
  return string_array(it, 6);
}
int64_t jc_img_writerFileSuffixes(void) { return jc_img_readerFileSuffixes(); }
int64_t jc_img_readerMIMETypes(void) {
  const char *it[] = {"image/png","image/x-png","image/jpeg","image/gif","image/bmp","image/vnd.wap.wbmp"};
  return string_array(it, 6);
}
int64_t jc_img_writerMIMETypes(void) { return jc_img_readerMIMETypes(); }

static int32_t spi_names_match(int64_t p, const char *name) {
  if (!name) return 0;
  int64_t names = call_method(p, "getFormatNames", "()[Ljava/lang/String;", NULL, 0);
  if (!names) {
    img_spi *sp = (img_spi *)peek8(p);
    if (sp && sp->names) names = sp->names;
  }
  if (!names) return 0;
  jc_array *a = (jc_array *)(intptr_t)names;
  for (int32_t j = 0; j < a->length; j++) {
    int64_t item = *(int64_t *)(a->data + (size_t)j * 8);
    if (is_eq(item, name)) return 1;
  }
  return 0;
}
static int64_t readers_from_providers(int32_t fmt) {
  if (fmt == -2) return jc_list_iterator(new_list());
  ensure_registry();
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0; int32_t pf = spi_fmt(p, &iw);
    if (iw) continue;
    if (pf >= 0 && fmt >= 0 && pf != fmt) continue;
    if (pf < 0 && fmt >= 0) {
      if (!spi_names_match(p, fmt_name(fmt))) continue;
    }
    int64_t r = spi_create_reader(p, 0, 0);
    if (r) jc_list_add(out, r);
  }
  return jc_list_iterator(out);
}
static int64_t readers_for_name(const char *name) {
  int32_t f = format_from_name(name);
  if (f >= 0) return readers_from_providers(f);
  ensure_registry();
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0; int32_t pf = spi_fmt(p, &iw);
    if (iw) continue;
    if (pf >= 0) continue;
    if (!spi_names_match(p, name)) continue;
    int64_t r = spi_create_reader(p, 0, 0);
    if (r) jc_list_add(out, r);
  }
  return jc_list_iterator(out);
}
static int64_t writers_from_providers(int32_t fmt) {
  if (fmt == -2) return jc_list_iterator(new_list());
  ensure_registry();
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0; int32_t pf = spi_fmt(p, &iw);
    if (!iw) continue;
    if (pf >= 0 && fmt >= 0 && pf != fmt) continue;
    if (pf < 0 && fmt >= 0) {
      if (!spi_names_match(p, fmt_name(fmt))) continue;
    }
    int64_t w = spi_create_writer(p, 0, 0);
    if (w) jc_list_add(out, w);
  }
  return jc_list_iterator(out);
}
static int64_t writers_for_name(const char *name) {
  int32_t f = format_from_name(name);
  if (f >= 0) return writers_from_providers(f);
  ensure_registry();
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0; int32_t pf = spi_fmt(p, &iw);
    if (!iw || pf >= 0) continue;
    if (!spi_names_match(p, name)) continue;
    int64_t w = spi_create_writer(p, 0, 0);
    if (w) jc_list_add(out, w);
  }
  return jc_list_iterator(out);
}
int64_t jc_img_getImageReadersByFormatName(int64_t name) {
  return readers_for_name(C(name));
}
int64_t jc_img_getImageReadersBySuffix(int64_t name) { return jc_img_getImageReadersByFormatName(name); }
int64_t jc_img_getImageReadersByMIMEType(int64_t name) { return jc_img_getImageReadersByFormatName(name); }
int64_t jc_img_getImageWritersByFormatName(int64_t name) {
  return writers_for_name(C(name));
}
int64_t jc_img_getImageWritersBySuffix(int64_t name) { return jc_img_getImageWritersByFormatName(name); }
int64_t jc_img_getImageWritersByMIMEType(int64_t name) { return jc_img_getImageWritersByFormatName(name); }
int64_t jc_img_getImageReaders(int64_t input) {
  int32_t n = 0;
  int64_t p = slurp_object_bytes(input, &n);
  if (!p || n <= 0) return readers_from_providers(-2);
  int32_t f = jc_codec_detect((const uint8_t *)(intptr_t)p, n);
  if (f < 0) return readers_from_providers(-2);
  return readers_from_providers(f);
}
int64_t jc_img_getImageWriter(int64_t reader) {
  int32_t f = -1;
  if (reader) { img_reader *r = (img_reader *)peek8(reader); if (r) f = r->fmt; }
  if (f < 0) {
    int64_t it = writers_from_providers(-1);
    (void)it;
    return 0;
  }
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0; int32_t pf = spi_fmt(p, &iw);
    if (iw && (pf < 0 || pf == f)) { int64_t w = spi_create_writer(p, 0, 0); if (w) jc_list_add(out, w); }
  }
  return jc_list_size(out) ? jc_list_get(out, 0) : 0;
}
int64_t jc_img_getImageReader(int64_t writer) {
  int32_t f = -1;
  if (writer) { img_writer *w = (img_writer *)peek8(writer); if (w) f = w->fmt; }
  if (f < 0) return 0;
  int64_t out = new_list();
  for (int32_t i = 0; i < jc_list_size(g_providers); i++) {
    int64_t p = jc_list_get(g_providers, i);
    int32_t iw = 0; int32_t pf = spi_fmt(p, &iw);
    if (!iw && (pf < 0 || pf == f)) { int64_t r = spi_create_reader(p, 0, 0); if (r) jc_list_add(out, r); }
  }
  return jc_list_size(out) ? jc_list_get(out, 0) : 0;
}
int64_t jc_img_getImageWriters(int64_t type, int64_t format) {
  (void)type;
  return writers_for_name(C(format));
}
int64_t jc_img_getImageTranscoders(int64_t r, int64_t w) { (void)r; (void)w; return jc_list_iterator(new_list()); }

int64_t jc_img_read_file(int64_t file) {
  int32_t n = 0;
  char *path = C(jc_file_getPath(file));
  uint8_t *p = read_file_bytes(path, &n);
  if (!p) throw_cls("javax/imageio/IIOException", "Can't read input file!");
  return decode_to_image(-1, p, n, 0, NULL, NULL);
}
int64_t jc_img_read_input(int64_t in) {
  int64_t bytes = jc_is_read_all_bytes(in);
  jc_array *a = (jc_array *)(intptr_t)bytes;
  uint8_t *p = (uint8_t *)GC_MALLOC((size_t)(a->length > 0 ? a->length : 1));
  if (a->length > 0) memcpy(p, a->data, (size_t)a->length);
  return decode_to_image(-1, p, a->length, 0, NULL, NULL);
}
int64_t jc_img_read_url(int64_t url) {
  int64_t stream = call_method(url, "openStream", "()Ljava/io/InputStream;", NULL, 0);
  if (!stream) throw_cls("javax/imageio/IIOException", "Can't read URL!");
  return jc_img_read_input(stream);
}
int64_t jc_img_read_stream(int64_t st) {
  img_stream *s = stream_of(st);
  int32_t start = s->pos;
  int32_t n = s->len - start;
  uint8_t *p = (uint8_t *)GC_MALLOC((size_t)(n > 0 ? n : 1));
  if (n > 0) memcpy(p, s->data + start, (size_t)n);
  return decode_to_image(-1, p, n, 0, NULL, NULL);
}
static int32_t imageio_write_to_stream(int64_t img, int64_t format, int64_t outobj) {
  char *s = C(format);
  int32_t f = format_from_name(s);
  if (f < 0) throw_cls("java/lang/IllegalArgumentException", "unsupported format");
  if (!img) throw_cls("java/lang/IllegalArgumentException", "null image");
  int32_t w = jc_awt_image_width(img);
  int32_t h = jc_awt_image_height(img);
  uint32_t *pix = jc_awt_image_pixels(img);
  int32_t len = 0;
  uint8_t *enc = jc_codec_encode(f, pix, w, h, &len, 75);
  if (!enc || len <= 0) throw_cls("javax/imageio/IIOException", "encode failed");
  if (is_stream_cls(outobj)) {
    img_stream *s2 = stream_of(outobj);
    if (!s2->is_out) throw_cls("java/io/IOException", "not output");
    stream_append(s2, enc, len);
    s2->pos = s2->len;
    stream_sync(s2);
  } else if (class_is(outobj, "java/io/File")) {
    write_file_bytes(C(jc_file_getPath(outobj)), enc, len);
  } else {
    jc_out_write_bytes_any(outobj, enc, len);
  }
  return 1;
}
int32_t jc_img_write_stream(int64_t img, int64_t format, int64_t out) {
  return imageio_write_to_stream(img, format, stream_from_output_object(out));
}
int32_t jc_img_write_file(int64_t img, int64_t format, int64_t file) {
  return imageio_write_to_stream(img, format, file);
}
int32_t jc_img_write_output(int64_t img, int64_t format, int64_t out) {
  return imageio_write_to_stream(img, format, out);
}

/* ------------------------------------------------------------ decode/image */
static int32_t has_alpha_pixels(const uint32_t *pix, int32_t n) {
  for (int32_t i = 0; i < n; i++) if (((pix[i] >> 24) & 255) != 255) return 1;
  return 0;
}
static int64_t image_from_frame(const jc_img_frame *f) {
  int32_t type = has_alpha_pixels(f->pix, f->w * f->h) ? 2 : 1;
  int64_t img = jc_awt_image_new(f->w, f->h, type);
  uint32_t *dst = jc_awt_image_pixels(img);
  memcpy(dst, f->pix, sizeof(uint32_t) * (size_t)f->w * (size_t)f->h);
  return img;
}
static int64_t decode_to_image(int32_t fmt, const uint8_t *data, int32_t len, int32_t index,
                               jc_img_frame **frames_out, int32_t *nframes_out) {
  int32_t got = fmt;
  jc_img_frame *frames = NULL;
  int32_t nframes = 0;
  int32_t rc = jc_codec_decode(data, len, &got, &frames, &nframes);
  if (rc < 0 || !frames || nframes <= 0) {
    throw_cls("javax/imageio/IIOException", "Unsupported or corrupt image");
    return 0;
  }
  if (frames_out) { *frames_out = frames; *nframes_out = nframes; return rc; }
  if (index < 0 || index >= nframes) index = 0;
  return image_from_frame(&frames[index]);
}

/* ------------------------------------------------------------ ImageReader */
static int64_t new_reader(int32_t fmt, int64_t spi) {
  int64_t o = new_obj("javax/imageio/ImageReader");
  img_reader *r = (img_reader *)state8(o, sizeof(img_reader));
  r->fmt = fmt; r->spi = spi;
  return o;
}
static img_reader *reader_of(int64_t o) { return (img_reader *)state8(o, sizeof(img_reader)); }
static void reader_decode(img_reader *r, int64_t input) {
  if (r->decoded && r->input == input) return;
  int32_t n = 0;
  int64_t p = slurp_object_bytes(input, &n);
  if (!p || n <= 0) throw_cls("javax/imageio/IIOException", "No input");
  int32_t got = r->fmt;
  jc_img_frame *frames = NULL;
  int32_t nf = 0;
  int32_t rc = jc_codec_decode((const uint8_t *)(intptr_t)p, n, &got, &frames, &nf);
  if (rc < 0 || !frames || nf <= 0) throw_cls("javax/imageio/IIOException", "Can't decode image");
  r->fmt = rc; r->frames = frames; r->nframes = nf; r->decoded = 1; r->input = input;
}
void jc_img_reader_init(int64_t o, int64_t spi) {
  img_reader *r = reader_of(o);
  r->spi = spi;
  if (spi) { int32_t iw = 0; int32_t f = spi_fmt(spi, &iw); if (f >= 0) r->fmt = f; }
}
int64_t jc_img_reader_getFormatName(int64_t o) {
  int32_t iw = 0; int32_t f = spi_fmt(reader_of(o)->spi, &iw);
  if (f < 0 && reader_of(o)->fmt >= 0) f = reader_of(o)->fmt;
  return S(fmt_name(f >= 0 ? f : 0));
}
int64_t jc_img_reader_getOriginatingProvider(int64_t o) { return reader_of(o)->spi; }
void jc_img_reader_setInput3(int64_t o, int64_t input, int32_t seek_only, int32_t ignore_meta) {
  img_reader *r = reader_of(o);
  r->input = input; r->seek_forward = seek_only != 0; r->ignore_meta = ignore_meta != 0;
  r->decoded = 0; r->min_index = 0;
}
void jc_img_reader_setInput1(int64_t o, int64_t input) { jc_img_reader_setInput3(o, input, 0, 0); }
void jc_img_reader_setInput2(int64_t o, int64_t input, int32_t seek_only) { jc_img_reader_setInput3(o, input, seek_only, 0); }
int64_t jc_img_reader_getInput(int64_t o) { return reader_of(o)->input; }
int32_t jc_img_reader_isSeekForwardOnly(int64_t o) { return reader_of(o)->seek_forward; }
int32_t jc_img_reader_isIgnoringMetadata(int64_t o) { return reader_of(o)->ignore_meta; }
int32_t jc_img_reader_getMinIndex(int64_t o) { return reader_of(o)->min_index; }
int64_t jc_img_reader_getAvailableLocales(int64_t o) { (void)o; return 0; }
void jc_img_reader_setLocale(int64_t o, int64_t loc) { reader_of(o)->locale = loc; }
int64_t jc_img_reader_getLocale(int64_t o) { return reader_of(o)->locale; }
int32_t jc_img_reader_getNumImages(int64_t o, int32_t allow_search) {
  (void)allow_search;
  img_reader *r = reader_of(o);
  if (!r->decoded) reader_decode(r, r->input);
  return r->nframes;
}
int32_t jc_img_reader_getWidth(int64_t o, int32_t index) {
  img_reader *r = reader_of(o);
  if (!r->decoded) reader_decode(r, r->input);
  if (index < 0 || index >= r->nframes) throw_cls("java/lang/IndexOutOfBoundsException", "image index");
  return r->frames[index].w;
}
int32_t jc_img_reader_getHeight(int64_t o, int32_t index) {
  img_reader *r = reader_of(o);
  if (!r->decoded) reader_decode(r, r->input);
  if (index < 0 || index >= r->nframes) throw_cls("java/lang/IndexOutOfBoundsException", "image index");
  return r->frames[index].h;
}
int32_t jc_img_reader_isRandomAccessEasy(int64_t o, int32_t index) { (void)o; (void)index; return 1; }
int64_t jc_img_reader_getAspectRatio(int64_t o, int32_t index) {
  int32_t w = jc_img_reader_getWidth(o, index), h = jc_img_reader_getHeight(o, index);
  return d_bits(h ? (double)w / (double)h : 0.0);
}
int64_t jc_img_reader_getRawImageType(int64_t o, int32_t index) {
  (void)o; (void)index; return 0;
}
int64_t jc_img_reader_getImageTypes(int64_t o, int32_t index) {
  (void)index;
  int64_t list = new_list();
  int64_t spec = new_obj("javax/imageio/ImageTypeSpecifier");
  int32_t *st = (int32_t *)state8(spec, 16);
  img_reader *r = reader_of(o);
  st[0] = 2; (void)r;
  jc_list_add(list, spec);
  return jc_list_iterator(list);
}
int64_t jc_img_reader_getDefaultReadParam(int64_t o) {
  (void)o; return new_obj("javax/imageio/ImageReadParam");
}
int64_t jc_img_reader_getStreamMetadata(int64_t o) { (void)o; return new_metadata("javax_imageio_1.0"); }

/* Param state shared. */
typedef struct img_param {
  int64_t sourceRegion;
  int32_t sxs, sys, sxoff, syoff;
  int64_t sourceBands, destType, destOffset, controller;
  int64_t destination, destBands;
  int32_t canRender;
  int64_t sourceRenderSize;
  int32_t minPass, numPass;
  int32_t canWriteTiles, tilingMode, tilingSet, tileW, tileH, tileGridX, tileGridY, canOffsetTiles;
  int64_t preferredTileSizes;
  int32_t canWriteProgressive, progressiveMode;
  int32_t canWriteCompressed, compressionMode;
  int64_t compressionTypes, compressionType;
  double compressionQuality;
  int64_t locale;
  int32_t inited;
} img_param;
static img_param *param_of(int64_t o) {
  img_param *p = (img_param *)state8(o, sizeof(img_param));
  if (!p->inited) {
    p->sxs = 1; p->sys = 1; p->compressionMode = 0; p->progressiveMode = 0;
    p->compressionQuality = 1.0; p->tilingMode = 0; p->inited = 1;
  }
  return p;
}

static int64_t new_metadata(const char *fmt) {
  int64_t m = new_obj("javax/imageio/metadata/IIOMetadata");
  if (m) *(int64_t *)state8(m, 16) = S(fmt);
  return m;
}
int64_t jc_img_reader_getStreamMetadata2(int64_t o, int64_t fmt, int64_t set) { (void)o; (void)set; return new_metadata(C(fmt) ? C(fmt) : "javax_imageio_1.0"); }
int64_t jc_img_reader_getImageMetadata(int64_t o, int32_t index) {
  (void)index;
  img_reader *r = reader_of(o);
  char buf[64];
  snprintf(buf, sizeof buf, "javax_imageio_%s_1.0", r->fmt == JC_IMG_FMT_JPEG ? "jpeg" : fmt_name(r->fmt));
  return new_metadata(buf);
}
int64_t jc_img_reader_getImageMetadata2(int64_t o, int32_t index, int64_t fmt, int64_t set) {
  (void)index; (void)o; (void)set; return new_metadata(C(fmt) ? C(fmt) : "javax_imageio_1.0");
}
static int64_t reader_read_impl(int64_t o, int32_t index, int64_t param) {
  img_reader *r = reader_of(o);
  if (!r->decoded) reader_decode(r, r->input);
  if (index < 0 || index >= r->nframes) throw_cls("java/lang/IndexOutOfBoundsException", "image index");
  jc_img_frame *fr = &r->frames[index];
  img_param *pm = param ? param_of(param) : NULL;
  int32_t sx = 0, sy = 0, sw = fr->w, sh = fr->h;
  int32_t sxs = 1, sys = 1, sxoff = 0, syoff = 0;
  int64_t dest = 0;
  if (pm) {
    if (pm->sourceRegion) {
      int32_t rx = (int32_t)*(int64_t *)((char *)(intptr_t)pm->sourceRegion + 8);
      int32_t ry = (int32_t)*(int64_t *)((char *)(intptr_t)pm->sourceRegion + 16);
      int32_t rw = (int32_t)*(int64_t *)((char *)(intptr_t)pm->sourceRegion + 24);
      int32_t rh = (int32_t)*(int64_t *)((char *)(intptr_t)pm->sourceRegion + 32);
      if (rx < 0) rx = 0; if (ry < 0) ry = 0;
      if (rx < fr->w && ry < fr->h) { sx = rx; sy = ry; sw = rw < fr->w - rx ? rw : fr->w - rx; sh = rh < fr->h - ry ? rh : fr->h - ry; }
      else { sw = 0; sh = 0; }
    }
    sxs = pm->sxs > 0 ? pm->sxs : 1; sys = pm->sys > 0 ? pm->sys : 1;
    sxoff = pm->sxoff; syoff = pm->syoff;
    dest = pm->destination;
  }
  int32_t ow = sw > 0 ? (sw - sxoff + sxs - 1) / sxs : 0;
  int32_t oh = sh > 0 ? (sh - syoff + sys - 1) / sys : 0;
  if (ow < 0) ow = 0; if (oh < 0) oh = 0;
  if (dest) {
    ow = jc_awt_image_width(dest); oh = jc_awt_image_height(dest);
    uint32_t *dp = jc_awt_image_pixels(dest);
    for (int32_t y = 0; y < oh; y++) for (int32_t x = 0; x < ow; x++) {
      int32_t px = sx + sxoff + x * sxs, py = sy + syoff + y * sys;
      dp[y * ow + x] = (px >= 0 && py >= 0 && px < fr->w && py < fr->h) ? fr->pix[py * fr->w + px] : 0;
    }
    return dest;
  }
  if (ow <= 0 || oh <= 0) throw_cls("java/lang/IllegalArgumentException", "empty source region");
  int64_t img = jc_awt_image_new(ow, oh, 2);
  uint32_t *dp = jc_awt_image_pixels(img);
  for (int32_t y = 0; y < oh; y++) for (int32_t x = 0; x < ow; x++) {
    int32_t px = sx + sxoff + x * sxs, py = sy + syoff + y * sys;
    dp[y * ow + x] = (px >= 0 && py >= 0 && px < fr->w && py < fr->h) ? fr->pix[py * fr->w + px] : 0;
  }
  return img;
}
int64_t jc_img_reader_read1(int64_t o, int32_t index) { return reader_read_impl(o, index, 0); }
int64_t jc_img_reader_read2(int64_t o, int32_t index, int64_t param) { return reader_read_impl(o, index, param); }
int64_t jc_img_reader_readAll(int64_t o, int32_t index, int64_t param) {
  int64_t img = reader_read_impl(o, index, param);
  return jc_img_iioImage_init_render(img, 0, 0);
}
int64_t jc_img_reader_readAllIter(int64_t o, int64_t params) { (void)o; (void)params; return jc_list_iterator(new_list()); }
int32_t jc_img_reader_canReadRaster(int64_t o) { (void)o; return 0; }
int64_t jc_img_reader_readRaster(int64_t o, int32_t index, int64_t param) { (void)o; (void)index; (void)param; return 0; }
int32_t jc_img_reader_isImageTiled(int64_t o, int32_t index) { (void)o; (void)index; return 0; }
int32_t jc_img_reader_getTileWidth(int64_t o, int32_t index) { return jc_img_reader_getWidth(o, index); }
int32_t jc_img_reader_getTileHeight(int64_t o, int32_t index) { return jc_img_reader_getHeight(o, index); }
int32_t jc_img_reader_getTileGridXOffset(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int32_t jc_img_reader_getTileGridYOffset(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int64_t jc_img_reader_readTile(int64_t o, int32_t index, int32_t tx, int32_t ty) { (void)tx; (void)ty; return jc_img_reader_read1(o, index); }
int32_t jc_img_reader_supportsThumbnails(int64_t o) { (void)o; return 0; }
int32_t jc_img_reader_hasThumbnails(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int32_t jc_img_reader_getNumThumbnails(int64_t o, int32_t i) { (void)o; (void)i; return 0; }
int32_t jc_img_reader_getThumbnailWidth(int64_t o, int32_t i, int32_t t) { (void)o; (void)i; (void)t; return 0; }
int32_t jc_img_reader_getThumbnailHeight(int64_t o, int32_t i, int32_t t) { (void)o; (void)i; (void)t; return 0; }
int64_t jc_img_reader_readThumbnail(int64_t o, int32_t i, int32_t t) { (void)o; (void)i; (void)t; return 0; }
void jc_img_reader_abort(int64_t o) { reader_of(o)->aborted = 1; }
int32_t jc_img_reader_abortRequested(int64_t o) { return reader_of(o)->aborted; }
void jc_img_reader_clearAbort(int64_t o) { reader_of(o)->aborted = 0; }
void jc_img_reader_reset(int64_t o) { img_reader *r = reader_of(o); r->decoded = 0; r->frames = NULL; r->nframes = 0; r->aborted = 0; }
void jc_img_reader_dispose(int64_t o) { jc_img_reader_reset(o); }
void jc_img_reader_noop2(int64_t o, int64_t x) { (void)o; (void)x; }

/* ------------------------------------------------------------ ImageWriter */
static int64_t new_writer(int32_t fmt, int64_t spi) {
  int64_t o = new_obj("javax/imageio/ImageWriter");
  img_writer *w = (img_writer *)state8(o, sizeof(img_writer));
  w->fmt = fmt; w->spi = spi;
  return o;
}
static img_writer *writer_of(int64_t o) { return (img_writer *)state8(o, sizeof(img_writer)); }
void jc_img_writer_init(int64_t o, int64_t spi) {
  img_writer *w = writer_of(o);
  w->spi = spi;
  if (spi) { int32_t iw = 0; int32_t f = spi_fmt(spi, &iw); if (f >= 0) w->fmt = f; }
}
int64_t jc_img_writer_getOriginatingProvider(int64_t o) { return writer_of(o)->spi; }
void jc_img_writer_setOutput(int64_t o, int64_t out) { writer_of(o)->output = out; }
int64_t jc_img_writer_getOutput(int64_t o) { return writer_of(o)->output; }
int64_t jc_img_writer_getAvailableLocales(int64_t o) { (void)o; return 0; }
void jc_img_writer_setLocale(int64_t o, int64_t l) { writer_of(o)->locale = l; }
int64_t jc_img_writer_getLocale(int64_t o) { return writer_of(o)->locale; }
int64_t jc_img_writer_getDefaultWriteParam(int64_t o) {
  int64_t p = new_obj("javax/imageio/ImageWriteParam");
  img_writer *w = writer_of(o);
  img_param *pm = param_of(p);
  pm->canWriteCompressed = 1;
  pm->canWriteProgressive = (w->fmt == JC_IMG_FMT_JPEG || w->fmt == JC_IMG_FMT_PNG) ? 1 : 0;
  const char *types[1] = {w->fmt == JC_IMG_FMT_JPEG ? "JPEG" : fmt_upper(w->fmt)};
  pm->compressionTypes = string_array(types, 1);
  return p;
}
int64_t jc_img_writer_getDefaultStreamMetadata(int64_t o, int64_t param) { (void)o; (void)param; return new_metadata("javax_imageio_1.0"); }
int64_t jc_img_writer_getDefaultImageMetadata(int64_t o, int64_t type, int64_t param) {
  (void)type; (void)param;
  img_writer *w = writer_of(o);
  char buf[64]; snprintf(buf, sizeof buf, "javax_imageio_%s_1.0", w->fmt == JC_IMG_FMT_JPEG ? "jpeg" : fmt_name(w->fmt));
  return new_metadata(buf);
}
int64_t jc_img_writer_convertStreamMetadata(int64_t o, int64_t meta, int64_t param) { (void)o; (void)param; return meta; }
int64_t jc_img_writer_convertImageMetadata(int64_t o, int64_t meta, int64_t type, int64_t param) { (void)o; (void)type; (void)param; return meta; }
int32_t jc_img_writer_getNumThumbnailsSupported(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d) { (void)o; (void)a; (void)b; (void)c; (void)d; return 0; }
int64_t jc_img_writer_getPreferredThumbnailSizes(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d) { (void)o; (void)a; (void)b; (void)c; (void)d; return 0; }
int32_t jc_img_writer_canWriteRasters(int64_t o) { (void)o; return 0; }
static void writer_write_image(int64_t o, int64_t img, int64_t param) {
  img_writer *w = writer_of(o);
  int32_t quality = 75;
  if (param) {
    img_param *pm = param_of(param);
    if (pm->compressionMode != 0 && pm->compressionQuality > 0) quality = (int32_t)(pm->compressionQuality * 100.0 + 0.5);
  }
  int32_t iw = jc_awt_image_width(img), ih = jc_awt_image_height(img);
  uint32_t *pix = jc_awt_image_pixels(img);
  int32_t len = 0;
  uint8_t *enc = jc_codec_encode(w->fmt, pix, iw, ih, &len, quality);
  if (!enc || len <= 0) throw_cls("javax/imageio/IIOException", "encode failed");
  int64_t out = w->output;
  if (!out) throw_cls("java/lang/IllegalStateException", "No output set");
  if (is_stream_cls(out)) {
    img_stream *s = stream_of(out);
    stream_append(s, enc, len);
    s->pos = s->len;
    stream_sync(s);
  } else if (class_is(out, "java/io/File")) {
    write_file_bytes(C(jc_file_getPath(out)), enc, len);
  } else {
    jc_out_write_bytes_any(out, enc, len);
  }
}
void jc_img_writer_writeMetaImage(int64_t o, int64_t meta, int64_t iioimg, int64_t param) {
  (void)meta;
  if (!iioimg) throw_cls("java/lang/IllegalArgumentException", "null image");
  int64_t img = jc_img_iioImage_getRenderedImage(iioimg);
  if (!img) throw_cls("java/lang/IllegalArgumentException", "no rendered image");
  writer_write_image(o, img, param);
}
void jc_img_writer_writeIIOImage(int64_t o, int64_t iioimg) { jc_img_writer_writeMetaImage(o, 0, iioimg, 0); }
void jc_img_writer_writeRenderedImage(int64_t o, int64_t img) { writer_write_image(o, img, 0); }
int32_t jc_img_writer_canWriteSequence(int64_t o) { (void)o; return 0; }
void jc_img_writer_sequenceNoop1(int64_t o, int64_t a) { (void)o; (void)a; }
void jc_img_writer_sequenceNoop2(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }

/* Writer misc no-op / listener methods. */
void jc_img_writer_noop1(int64_t o) { (void)o; }
void jc_img_writer_noop2(int64_t o, int64_t a) { (void)o; (void)a; }
void jc_img_writer_noop3(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }
int32_t jc_img_writer_false1(int64_t o) { (void)o; return 0; }
int32_t jc_img_writer_false2(int64_t o, int32_t a) { (void)o; (void)a; return 0; }
void jc_img_writer_replaceMeta(int64_t o, int32_t idx, int64_t meta) { (void)o; (void)idx; (void)meta; }
void jc_img_writer_replaceStreamMeta(int64_t o, int64_t meta) { (void)o; (void)meta; }
void jc_img_writer_writeInsert(int64_t o, int32_t idx, int64_t iioimg, int64_t param) { (void)idx; jc_img_writer_writeMetaImage(o, 0, iioimg, param); }
void jc_img_writer_removeImage(int64_t o, int32_t idx) { (void)o; (void)idx; }
void jc_img_writer_prepareEmpty(int64_t o, int64_t a, int64_t b, int32_t c, int32_t d, int64_t e, int64_t f, int64_t g) { (void)o;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; }
void jc_img_writer_prepareInsertEmpty(int64_t o, int32_t i, int64_t a, int32_t c, int32_t d, int64_t e, int64_t f, int64_t g) { (void)o;(void)i;(void)a;(void)c;(void)d;(void)e;(void)f;(void)g; }
void jc_img_writer_prepareReplace(int64_t o, int32_t i, int64_t rect) { (void)o;(void)i;(void)rect; }
void jc_img_writer_replacePixelsImg(int64_t o, int64_t img, int64_t p) { (void)o;(void)img;(void)p; }
void jc_img_writer_replacePixelsRaster(int64_t o, int64_t r, int64_t p) { (void)o;(void)r;(void)p; }
void jc_img_writer_abort(int64_t o) { writer_of(o)->aborted = 1; }
int32_t jc_img_writer_abortRequested(int64_t o) { return writer_of(o)->aborted; }
void jc_img_writer_clearAbort(int64_t o) { writer_of(o)->aborted = 0; }

/* ------------------------------------------------------------ params */
void jc_img_iioParam_setSourceRegion(int64_t o, int64_t r) { param_of(o)->sourceRegion = r; }
int64_t jc_img_iioParam_getSourceRegion(int64_t o) { return param_of(o)->sourceRegion; }
void jc_img_iioParam_setSourceSubsampling(int64_t o, int32_t x, int32_t y, int32_t xo, int32_t yo) {
  if (x <= 0 || y <= 0 || xo < 0 || yo < 0 || xo >= x || yo >= y) throw_cls("java/lang/IllegalArgumentException", "subsampling");
  img_param *p = param_of(o); p->sxs = x; p->sys = y; p->sxoff = xo; p->syoff = yo;
}
int32_t jc_img_iioParam_getSourceXSubsampling(int64_t o) { return param_of(o)->sxs; }
int32_t jc_img_iioParam_getSourceYSubsampling(int64_t o) { return param_of(o)->sys; }
int32_t jc_img_iioParam_getSubsamplingXOffset(int64_t o) { return param_of(o)->sxoff; }
int32_t jc_img_iioParam_getSubsamplingYOffset(int64_t o) { return param_of(o)->syoff; }
void jc_img_iioParam_setSourceBands(int64_t o, int64_t a) { param_of(o)->sourceBands = a; }
int64_t jc_img_iioParam_getSourceBands(int64_t o) { return param_of(o)->sourceBands; }
void jc_img_iioParam_setDestinationType(int64_t o, int64_t t) { param_of(o)->destType = t; }
int64_t jc_img_iioParam_getDestinationType(int64_t o) { return param_of(o)->destType; }
void jc_img_iioParam_setDestinationOffset(int64_t o, int64_t p) { param_of(o)->destOffset = p; }
int64_t jc_img_iioParam_getDestinationOffset(int64_t o) { return param_of(o)->destOffset; }
void jc_img_iioParam_setController(int64_t o, int64_t c) { param_of(o)->controller = c; }
int64_t jc_img_iioParam_getController(int64_t o) { return param_of(o)->controller; }
int64_t jc_img_iioParam_getDefaultController(int64_t o) { (void)o; return 0; }
int32_t jc_img_iioParam_hasController(int64_t o) { return param_of(o)->controller != 0; }
int32_t jc_img_iioParam_activateController(int64_t o) { (void)o; return 0; }

void jc_img_readParam_setDestination(int64_t o, int64_t d) { param_of(o)->destination = d; }
int64_t jc_img_readParam_getDestination(int64_t o) { return param_of(o)->destination; }
void jc_img_readParam_setDestinationBands(int64_t o, int64_t a) { param_of(o)->destBands = a; }
int64_t jc_img_readParam_getDestinationBands(int64_t o) { return param_of(o)->destBands; }
int32_t jc_img_readParam_canSetSourceRenderSize(int64_t o) { return param_of(o)->canRender; }
void jc_img_readParam_setSourceRenderSize(int64_t o, int64_t d) { param_of(o)->sourceRenderSize = d; }
int64_t jc_img_readParam_getSourceRenderSize(int64_t o) { return param_of(o)->sourceRenderSize; }
void jc_img_readParam_setSourceProgressivePasses(int64_t o, int32_t min, int32_t n) {
  img_param *p = param_of(o); p->minPass = min; p->numPass = n;
}
int32_t jc_img_readParam_getSourceMinProgressivePass(int64_t o) { return param_of(o)->minPass; }
int32_t jc_img_readParam_getSourceMaxProgressivePass(int64_t o) { return param_of(o)->minPass; }
int32_t jc_img_readParam_getSourceNumProgressivePasses(int64_t o) { return param_of(o)->numPass; }

int64_t jc_img_writeParam_getLocale(int64_t o) { return param_of(o)->locale; }
int32_t jc_img_writeParam_canWriteTiles(int64_t o) { return param_of(o)->canWriteTiles; }
int32_t jc_img_writeParam_canOffsetTiles(int64_t o) { return param_of(o)->canOffsetTiles; }
void jc_img_writeParam_setTilingMode(int64_t o, int32_t m) { param_of(o)->tilingMode = m; }
int32_t jc_img_writeParam_getTilingMode(int64_t o) { return param_of(o)->tilingMode; }
int64_t jc_img_writeParam_getPreferredTileSizes(int64_t o) { return param_of(o)->preferredTileSizes; }
void jc_img_writeParam_setTiling(int64_t o, int32_t w, int32_t h, int32_t x, int32_t y) {
  img_param *p = param_of(o); p->tileW = w; p->tileH = h; p->tileGridX = x; p->tileGridY = y; p->tilingSet = 1;
}
void jc_img_writeParam_unsetTiling(int64_t o) { param_of(o)->tilingSet = 0; }
int32_t jc_img_writeParam_getTileWidth(int64_t o) { return param_of(o)->tileW; }
int32_t jc_img_writeParam_getTileHeight(int64_t o) { return param_of(o)->tileH; }
int32_t jc_img_writeParam_getTileGridXOffset(int64_t o) { return param_of(o)->tileGridX; }
int32_t jc_img_writeParam_getTileGridYOffset(int64_t o) { return param_of(o)->tileGridY; }
int32_t jc_img_writeParam_canWriteProgressive(int64_t o) { return param_of(o)->canWriteProgressive; }
void jc_img_writeParam_setProgressiveMode(int64_t o, int32_t m) { param_of(o)->progressiveMode = m; }
int32_t jc_img_writeParam_getProgressiveMode(int64_t o) { return param_of(o)->progressiveMode; }
int32_t jc_img_writeParam_canWriteCompressed(int64_t o) { return param_of(o)->canWriteCompressed; }
void jc_img_writeParam_setCompressionMode(int64_t o, int32_t m) {
  img_param *p = param_of(o);
  if (m == 0) { p->compressionMode = m; return; }
  if (!p->canWriteCompressed) throw_cls("java/lang/UnsupportedOperationException", "not compressed");
  p->compressionMode = m;
}
int32_t jc_img_writeParam_getCompressionMode(int64_t o) { return param_of(o)->compressionMode; }
int64_t jc_img_writeParam_getCompressionTypes(int64_t o) { return param_of(o)->compressionTypes; }
void jc_img_writeParam_setCompressionType(int64_t o, int64_t t) { param_of(o)->compressionType = t; }
int64_t jc_img_writeParam_getCompressionType(int64_t o) { return param_of(o)->compressionType; }
void jc_img_writeParam_unsetCompression(int64_t o) { img_param *p = param_of(o); p->compressionMode = 0; p->compressionType = 0; p->compressionQuality = 1.0; }
int64_t jc_img_writeParam_getLocalizedCompressionTypeName(int64_t o) { return param_of(o)->compressionType; }
int32_t jc_img_writeParam_isCompressionLossless(int64_t o) { (void)o; return 0; }
void jc_img_writeParam_setCompressionQuality(int64_t o, int64_t fbits) { param_of(o)->compressionQuality = bits_f(fbits); }
int64_t jc_img_writeParam_getCompressionQuality(int64_t o) { return f_bits((float)param_of(o)->compressionQuality); }
int64_t jc_img_writeParam_getBitRate(int64_t o, int64_t fbits) { (void)o; (void)fbits; return f_bits(-1.0f); }
int64_t jc_img_writeParam_getCompressionQualityDescriptions(int64_t o) { (void)o; return string_array(NULL, 0); }
int64_t jc_img_writeParam_getCompressionQualityValues(int64_t o) { (void)o; return 0; }

/* ------------------------------------------------------------ IIOImage */

void jc_img_iioImage_ctor_render(int64_t o, int64_t img, int64_t thumbs, int64_t meta) {
  void **st = (void **)state8(o, 32);
  st[0] = (void *)img; st[1] = (void *)thumbs; st[2] = (void *)meta; st[3] = 0;
}
void jc_img_iioImage_ctor_raster(int64_t o, int64_t raster, int64_t thumbs, int64_t meta) {
  void **st = (void **)state8(o, 32);
  st[0] = 0; st[1] = (void *)thumbs; st[2] = (void *)meta; st[3] = (void *)raster;
}

int64_t jc_img_iioImage_init_render(int64_t img, int64_t thumbs, int64_t meta) {
  int64_t o = new_obj("javax/imageio/IIOImage");
  void **st = (void **)state8(o, 24);
  st[0] = (void *)img; st[1] = (void *)thumbs; st[2] = (void *)meta;
  return o;
}
int64_t jc_img_iioImage_init_raster(int64_t raster, int64_t thumbs, int64_t meta) {
  int64_t o = new_obj("javax/imageio/IIOImage");
  void **st = (void **)state8(o, 32);
  st[0] = 0; st[1] = (void *)thumbs; st[2] = (void *)meta; st[3] = (void *)raster;
  return o;
}
int64_t jc_img_iioImage_getRenderedImage(int64_t o) {
  if (!o) return 0;
  void **st = (void **)state8(o, 32);
  return (int64_t)(intptr_t)st[0];
}
void jc_img_iioImage_setRenderedImage(int64_t o, int64_t img) { ((void **)state8(o, 32))[0] = (void *)img; }
int32_t jc_img_iioImage_hasRaster(int64_t o) { return o && ((void **)state8(o, 32))[3] != NULL; }
int64_t jc_img_iioImage_getRaster(int64_t o) { return o ? (int64_t)(intptr_t)((void **)state8(o, 32))[3] : 0; }
void jc_img_iioImage_setRaster(int64_t o, int64_t r) { ((void **)state8(o, 32))[3] = (void *)r; if (r) ((void **)state8(o, 32))[0] = 0; }
int32_t jc_img_iioImage_getNumThumbnails(int64_t o) {
  int64_t list = o ? (int64_t)(intptr_t)((void **)state8(o, 32))[1] : 0;
  return list ? jc_list_size(list) : 0;
}
int64_t jc_img_iioImage_getThumbnail(int64_t o, int32_t i) {
  int64_t list = o ? (int64_t)(intptr_t)((void **)state8(o, 32))[1] : 0;
  if (!list || i < 0 || i >= jc_list_size(list)) throw_cls("java/lang/IndexOutOfBoundsException", "thumbnail");
  return jc_list_get(list, i);
}
int64_t jc_img_iioImage_getThumbnails(int64_t o) { return o ? (int64_t)(intptr_t)((void **)state8(o, 32))[1] : 0; }
void jc_img_iioImage_setThumbnails(int64_t o, int64_t list) { ((void **)state8(o, 32))[1] = (void *)list; }
int64_t jc_img_iioImage_getMetadata(int64_t o) { return o ? (int64_t)(intptr_t)((void **)state8(o, 32))[2] : 0; }
void jc_img_iioImage_setMetadata(int64_t o, int64_t m) { ((void **)state8(o, 32))[2] = (void *)m; }

/* ------------------------------------------------------- ImageTypeSpecifier */
int64_t jc_img_typeSpec_createFromBufferedImageType(int32_t t) {
  int64_t o = new_obj("javax/imageio/ImageTypeSpecifier");
  int32_t *st = (int32_t *)state8(o, 16);
  st[0] = t;
  return o;
}
int64_t jc_img_typeSpec_createFromRenderedImage(int64_t img) {
  int32_t t = img ? jc_awt_image_type(img) : 2;
  return jc_img_typeSpec_createFromBufferedImageType(t);
}
void jc_img_typeSpec_init_cm(int64_t o, int64_t cm, int64_t sm) {
  int32_t *st = (int32_t *)state8(o, 16);
  st[0] = 2; (void)cm; (void)sm;
}
void jc_img_typeSpec_init_img(int64_t o, int64_t img) {
  int32_t *st = (int32_t *)state8(o, 16);
  st[0] = img ? jc_awt_image_type(img) : 2;
}
int32_t jc_img_typeSpec_getBufferedImageType(int64_t o) {
  int32_t *st = (int32_t *)state8(o, 16);
  return st[0] ? st[0] : 2;
}
int32_t jc_img_typeSpec_getNumComponents(int64_t o) { int32_t t = jc_img_typeSpec_getBufferedImageType(o); return (t == 10 || t == 11 || t == 12) ? 1 : (t == 1 ? 3 : 4); }
int32_t jc_img_typeSpec_getNumBands(int64_t o) { return jc_img_typeSpec_getNumComponents(o); }
int32_t jc_img_typeSpec_getBitsPerBand(int64_t o, int32_t band) { (void)o; (void)band; return 8; }
int64_t jc_img_typeSpec_getColorModel(int64_t o) {
  (void)o; int64_t cm = new_obj("java/awt/image/ColorModel");
  int32_t *st = (int32_t *)state8(cm, 8); st[0] = 2; return cm;
}
int64_t jc_img_typeSpec_getSampleModel(int64_t o) { (void)o; return new_obj("java/awt/image/SampleModel"); }
int64_t jc_img_typeSpec_getSampleModel2(int64_t o, int32_t w, int32_t h) { (void)o; (void)w; (void)h; return new_obj("java/awt/image/SampleModel"); }
int64_t jc_img_typeSpec_createBufferedImage(int64_t o, int32_t w, int32_t h) {
  int32_t t = jc_img_typeSpec_getBufferedImageType(o);
  return jc_awt_image_new(w, h, t);
}
int32_t jc_img_typeSpec_equals(int64_t a, int64_t b) {
  return a && b && jc_img_typeSpec_getBufferedImageType(a) == jc_img_typeSpec_getBufferedImageType(b);
}
int32_t jc_img_typeSpec_hashCode(int64_t o) { return jc_img_typeSpec_getBufferedImageType(o) * 31; }

/* ------------------------------------------------------------ metadata */
int32_t jc_img_metadata_isReadOnly(int64_t o) { (void)o; return 1; }
int32_t jc_img_metadata_isStandardFormatSupported(int64_t o) { (void)o; return 1; }
int64_t jc_img_metadata_getNativeMetadataFormatName(int64_t o) {
  return o ? *(int64_t *)state8(o, 16) : S("javax_imageio_1.0");
}
int64_t jc_img_metadata_getMetadataFormatNames(int64_t o) {
  const char *names[1]; int32_t n = 0;
  int64_t nm = jc_img_metadata_getNativeMetadataFormatName(o);
  char *s = C(nm); names[n++] = s ? s : "javax_imageio_1.0";
  return string_array(names, n);
}
int64_t jc_img_metadata_getExtraMetadataFormatNames(int64_t o) { (void)o; return 0; }
int64_t jc_img_metadata_getAsTree(int64_t o, int64_t format) { (void)o; (void)format; return 0; }
void jc_img_metadata_reset(int64_t o) { (void)o; }
void jc_img_metadata_noop2(int64_t o, int64_t a) { (void)o; (void)a; }
int64_t jc_img_metadata_getController(int64_t o) { (void)o; return 0; }
void jc_img_noop_i2(int64_t o, int32_t a, int32_t b) { (void)o; (void)a; (void)b; }

/* ------------------------------------------------------ AffineTransform helpers */
typedef struct img_affine { double a, b, c, d, e, f; } img_affine;
static img_affine *affine_of(int64_t o, int32_t create) {
  if (!o) { img_affine z = {1,0,0,1,0,0}; (void)z; return NULL; }
  void *p = peek8(o);
  if (!p && create) p = state8(o, sizeof(img_affine));
  return (img_affine *)p;
}
int64_t jc_img_affine_getScaleInstance(int64_t ax, int64_t ay) {
  int64_t t = new_obj("java/awt/geom/AffineTransform");
  img_affine *a = (img_affine *)state8(t, sizeof(img_affine));
  a->a = bits_d(ax); a->d = bits_d(ay); a->b = a->c = a->e = a->f = 0;
  return t;
}
int64_t jc_img_affine_getTranslateInstance(int64_t tx, int64_t ty) {
  int64_t t = new_obj("java/awt/geom/AffineTransform");
  img_affine *a = (img_affine *)state8(t, sizeof(img_affine));
  a->a = 1; a->d = 1; a->e = bits_d(tx); a->f = bits_d(ty); a->b = a->c = 0;
  return t;
}
static int64_t new_affine(double a, double b, double c, double d, double e, double f) {
  int64_t t = new_obj("java/awt/geom/AffineTransform");
  img_affine *af = (img_affine *)state8(t, sizeof(img_affine));
  af->a = a; af->b = b; af->c = c; af->d = d; af->e = e; af->f = f;
  return t;
}
int64_t jc_img_affine_getRotateInstance1(int64_t th) {
  double t = bits_d(th), c = cos(t), s = sin(t);
  return new_affine(c, s, -s, c, 0, 0);
}
int64_t jc_img_affine_getRotateInstance2(int64_t th, int64_t x, int64_t y) {
  double t = bits_d(th), c = cos(t), s = sin(t), px = bits_d(x), py = bits_d(y);
  return new_affine(c, s, -s, c, px - c * px + s * py, py - s * px - c * py);
}
int64_t jc_img_affine_getRotateInstance3(int64_t th, int64_t x, int64_t y) { return jc_img_affine_getRotateInstance2(th, x, y); }
int64_t jc_img_affine_getShearInstance(int64_t shx, int64_t shy) {
  return new_affine(1, bits_d(shy), bits_d(shx), 1, 0, 0);
}
void jc_img_affine_shear(int64_t o, int64_t shx, int64_t shy) {
  img_affine *a = affine_of(o, 1); if (!a) return;
  double sx = bits_d(shx), sy = bits_d(shy);
  double na = a->a + a->c * sy, nb = a->b + a->d * sy;
  double nc = a->a * sx + a->c, nd = a->b * sx + a->d;
  a->a = na; a->b = nb; a->c = nc; a->d = nd;
}
void jc_img_affine_concatenate(int64_t o, int64_t tx) {
  img_affine *a = affine_of(o, 1); img_affine *b = affine_of(tx, 0);
  if (!a || !b) return;
  img_affine r;
  r.a = a->a * b->a + a->b * b->c;
  r.b = a->a * b->b + a->b * b->d;
  r.c = a->c * b->a + a->d * b->c;
  r.d = a->c * b->b + a->d * b->d;
  r.e = a->e * b->a + a->f * b->c + b->e;
  r.f = a->e * b->b + a->f * b->d + b->f;
  *a = r;
}
void jc_img_affine_preConcatenate(int64_t o, int64_t tx) {
  img_affine *a = affine_of(o, 1); img_affine *b = affine_of(tx, 0);
  if (!a || !b) return;
  img_affine r;
  r.a = b->a * a->a + b->b * a->c;
  r.b = b->a * a->b + b->b * a->d;
  r.c = b->c * a->a + b->d * a->c;
  r.d = b->c * a->b + b->d * a->d;
  r.e = b->e * a->a + b->f * a->c + a->e;
  r.f = b->e * a->b + b->f * a->d + a->f;
  *a = r;
}
void jc_img_affine_setToIdentity(int64_t o) { img_affine *a = affine_of(o, 1); if (a) { a->a=1;a->b=0;a->c=0;a->d=1;a->e=0;a->f=0; } }
void jc_img_affine_setToTranslation(int64_t o, int64_t tx, int64_t ty) { img_affine *a = affine_of(o, 1); if (a) { a->a=1;a->b=0;a->c=0;a->d=1;a->e=bits_d(tx);a->f=bits_d(ty); } }
void jc_img_affine_setToScale(int64_t o, int64_t sx, int64_t sy) { img_affine *a = affine_of(o, 1); if (a) { a->a=bits_d(sx);a->b=0;a->c=0;a->d=bits_d(sy);a->e=0;a->f=0; } }
void jc_img_affine_setToRotation1(int64_t o, int64_t th) { img_affine *a = affine_of(o, 1); if (a) { double t=bits_d(th),c=cos(t),s=sin(t); a->a=c;a->b=s;a->c=-s;a->d=c;a->e=0;a->f=0; } }
void jc_img_affine_setToShear(int64_t o, int64_t sx, int64_t sy) { img_affine *a = affine_of(o, 1); if (a) { a->a=1;a->b=bits_d(sy);a->c=bits_d(sx);a->d=1;a->e=0;a->f=0; } }
void jc_img_affine_transform_points(int64_t o, int64_t src, int32_t srcOff, int64_t dst, int32_t dstOff, int32_t n) {
  img_affine *a = affine_of(o, 0);
  double aa = a ? a->a : 1, ab = a ? a->b : 0, ac = a ? a->c : 0, ad = a ? a->d : 1, ae = a ? a->e : 0, af = a ? a->f : 0;
  int64_t *sarr = (int64_t *)(intptr_t)src; (void)sarr;
  jc_array *sa = (jc_array *)(intptr_t)src, *da = (jc_array *)(intptr_t)dst;
  for (int32_t i = 0; i < n; i++) {
    double x, y;
    if (sa->elem_size == 8) { x = ((double *)sa->data)[srcOff + i * 2]; y = ((double *)sa->data)[srcOff + i * 2 + 1]; }
    else { x = ((float *)sa->data)[srcOff + i * 2]; y = ((float *)sa->data)[srcOff + i * 2 + 1]; }
    double nx = aa * x + ac * y + ae, ny = ab * x + ad * y + af;
    if (da->elem_size == 8) { ((double *)da->data)[dstOff + i * 2] = nx; ((double *)da->data)[dstOff + i * 2 + 1] = ny; }
    else { ((float *)da->data)[dstOff + i * 2] = (float)nx; ((float *)da->data)[dstOff + i * 2 + 1] = (float)ny; }
  }
}

/* ------------------------------------------------------------ transform ops */
typedef struct img_affineop { img_affine xf; int32_t interp; int64_t hints; } img_affineop;
static img_affineop *affop_of(int64_t o) { return (img_affineop *)state8(o, sizeof(img_affineop)); }
static void affop_init_common(int64_t o, int64_t xf, int32_t interp, int64_t hints) {
  img_affineop *op = affop_of(o);
  img_affine *a = affine_of(xf, 0);
  op->xf.a = 1; op->xf.b = 0; op->xf.c = 0; op->xf.d = 1; op->xf.e = 0; op->xf.f = 0;
  if (a) op->xf = *a;
  op->interp = interp;
  op->hints = hints;
}
extern int64_t jc_awt_static_obj(int32_t idx);
static int32_t affine_interp_from_hints(int64_t hints) {
  if (!hints) return 1; /* TYPE_NEAREST_NEIGHBOR */
  void *st = peek8(hints);
  if (!st) return 1;
  int64_t map = *(int64_t *)st;
  if (!map) return 1;
  int64_t key = jc_awt_static_obj(25); /* RenderingHints.KEY_INTERPOLATION */
  int64_t val = jc_map_get(map, key);
  if (!val) return 1;
  if (val == jc_awt_static_obj(36)) return 1; /* VALUE_INTERPOLATION_NEAREST_NEIGHBOR */
  if (val == jc_awt_static_obj(35)) return 2; /* VALUE_INTERPOLATION_BILINEAR */
  if (val == jc_awt_static_obj(37)) return 3; /* VALUE_INTERPOLATION_BICUBIC */
  return 1;
}
void jc_img_affineop_init_hints(int64_t o, int64_t xf, int64_t hints) {
  affop_init_common(o, xf, affine_interp_from_hints(hints), hints);
}
void jc_img_affineop_init_type(int64_t o, int64_t xf, int32_t type) {
  if (type < 1 || type > 3) throw_cls("java/lang/IllegalArgumentException", "Unknown interpolation type");
  affop_init_common(o, xf, type, 0);
}
int32_t jc_img_affineop_getInterpolationType(int64_t o) { return affop_of(o)->interp; }
int64_t jc_img_affineop_getTransform(int64_t o) {
  img_affineop *op = affop_of(o);
  return new_affine(op->xf.a, op->xf.b, op->xf.c, op->xf.d, op->xf.e, op->xf.f);
}
int64_t jc_img_affineop_getRenderingHints(int64_t o) { return affop_of(o)->hints; }

static int64_t new_rect2d(double x, double y, double w, double h) {
  int64_t r = new_obj("java/awt/geom/Rectangle2D$Double");
  double *st = (double *)state8(r, 32);
  st[0] = x; st[1] = y; st[2] = w; st[3] = h;
  return r;
}
static void affop_bounds(const img_affine *a, double w, double h, double *minx, double *miny, double *maxx, double *maxy) {
  double xs[4] = {0, w, w, 0}, ys[4] = {0, 0, h, h};
  *minx = *miny = 1e30; *maxx = *maxy = -1e30;
  for (int i = 0; i < 4; i++) {
    double x = a->a * xs[i] + a->c * ys[i] + a->e;
    double y = a->b * xs[i] + a->d * ys[i] + a->f;
    if (x < *minx) *minx = x; if (x > *maxx) *maxx = x;
    if (y < *miny) *miny = y; if (y > *maxy) *maxy = y;
  }
}
int64_t jc_img_affineop_getBounds2D_img(int64_t o, int64_t img) {
  img_affineop *op = affop_of(o);
  double minx, miny, maxx, maxy;
  affop_bounds(&op->xf, jc_awt_image_width(img), jc_awt_image_height(img), &minx, &miny, &maxx, &maxy);
  return new_rect2d(minx, miny, maxx - minx, maxy - miny);
}
static uint32_t sample_img_bilinear(const uint32_t *pix, int32_t w, int32_t h, double sx, double sy, int interp) {
  if (sx < 0 || sy < 0 || sx >= w || sy >= h) return 0;
  if (interp == 1) {
    int32_t x = (int32_t)floor(sx), y = (int32_t)floor(sy);
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
    return pix[y * w + x];
  }
  double fx = sx - 0.5, fy = sy - 0.5;
  int32_t x0 = (int32_t)floor(fx), y0 = (int32_t)floor(fy);
  double tx = fx - x0, ty = fy - y0;
  double out[4] = {0,0,0,0};
  for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
    int32_t x = x0 + i, y = y0 + j;
    double wt = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
    uint32_t v = (x >= 0 && y >= 0 && x < w && y < h) ? pix[y * w + x] : 0;
    out[0] += wt * ((v >> 24) & 255);
    out[1] += wt * ((v >> 16) & 255);
    out[2] += wt * ((v >> 8) & 255);
    out[3] += wt * (v & 255);
  }
  uint32_t a = (uint32_t)(out[0] + 0.5), r = (uint32_t)(out[1] + 0.5), g = (uint32_t)(out[2] + 0.5), b = (uint32_t)(out[3] + 0.5);
  return (a << 24) | (r << 16) | (g << 8) | b;
}
int64_t jc_img_affineop_createCompatibleDestImage(int64_t o, int64_t src, int64_t cm) {
  (void)cm;
  img_affineop *op = affop_of(o);
  double minx, miny, maxx, maxy;
  int32_t sw = jc_awt_image_width(src), sh = jc_awt_image_height(src);
  affop_bounds(&op->xf, sw, sh, &minx, &miny, &maxx, &maxy);
  int32_t w = (int32_t)ceil(maxx), h = (int32_t)ceil(maxy);
  if (w <= 0) w = (int32_t)ceil(maxx - minx);
  if (h <= 0) h = (int32_t)ceil(maxy - miny);
  if (w <= 0) w = sw; if (h <= 0) h = sh;
  int32_t type = jc_awt_image_type(src);
  if (type == 0) type = 2;
  return jc_awt_image_new(w, h, type);
}
int64_t jc_img_affineop_filter(int64_t o, int64_t src, int64_t dst) {
  if (!src) throw_cls("java/lang/NullPointerException", "src");
  img_affineop *op = affop_of(o);
  if (!dst) dst = jc_img_affineop_createCompatibleDestImage(o, src, 0);
  int32_t sw = jc_awt_image_width(src), sh = jc_awt_image_height(src);
  int32_t dw = jc_awt_image_width(dst), dh = jc_awt_image_height(dst);
  const uint32_t *sp = jc_awt_image_pixels(src);
  uint32_t *dp = jc_awt_image_pixels(dst);
  double det = op->xf.a * op->xf.d - op->xf.b * op->xf.c;
  if (fabs(det) < 1e-12) throw_cls("java/awt/image/RasterFormatException", "non-invertible transform");
  double ia = op->xf.d / det, ib = -op->xf.b / det, ic = -op->xf.c / det, id = op->xf.a / det;
  double ie = (op->xf.c * op->xf.f - op->xf.d * op->xf.e) / det;
  double iff = (op->xf.b * op->xf.e - op->xf.a * op->xf.f) / det;
  for (int32_t y = 0; y < dh; y++) for (int32_t x = 0; x < dw; x++) {
    double dx = x + 0.5, dy = y + 0.5;
    double sx = ia * dx + ic * dy + ie;
    double sy = ib * dx + id * dy + iff;
    dp[y * dw + x] = sample_img_bilinear(sp, sw, sh, sx, sy, op->interp == 0 ? 0 : 1);
  }
  return dst;
}
int64_t jc_img_affineop_getPoint2D(int64_t o, int64_t src, int64_t dst) {
  img_affineop *op = affop_of(o);
  double x = 0, y = 0;
  if (src) {
    if (class_is(src, "java/awt/geom/Point2D$Double") || class_is(src, "java/awt/geom/Point2D$Float")) {
      double *p = (double *)peek8(src);
      if (class_is(src, "java/awt/geom/Point2D$Double")) { x = p[0]; y = p[1]; }
      else { float *fp = (float *)p; x = fp[0]; y = fp[1]; }
    } else if (class_is(src, "java/awt/Point")) { x = *(int64_t *)((char *)(intptr_t)src + 8); y = *(int64_t *)((char *)(intptr_t)src + 16); }
  }
  double nx = op->xf.a * x + op->xf.c * y + op->xf.e;
  double ny = op->xf.b * x + op->xf.d * y + op->xf.f;
  if (!dst) dst = new_obj("java/awt/geom/Point2D$Double");
  if (class_is(dst, "java/awt/Point")) { *(int64_t *)((char *)(intptr_t)dst + 8) = (int64_t)nx; *(int64_t *)((char *)(intptr_t)dst + 16) = (int64_t)ny; }
  else if (class_is(dst, "java/awt/geom/Point2D$Float")) { float *p = (float *)state8(dst, 8); p[0] = (float)nx; p[1] = (float)ny; }
  else { double *p = (double *)state8(dst, 16); p[0] = nx; p[1] = ny; }
  return dst;
}

/* RescaleOp */
typedef struct img_rescaleop { int32_t n; double scale[4], off[4]; int64_t hints; } img_rescaleop;
static img_rescaleop *rescale_of(int64_t o) { return (img_rescaleop *)state8(o, sizeof(img_rescaleop)); }
void jc_img_rescaleop_init_scalars(int64_t o, int64_t sb, int64_t ob, int64_t hints) {
  img_rescaleop *op = rescale_of(o);
  op->n = 1; op->scale[0] = bits_f(sb); op->off[0] = bits_f(ob); op->hints = hints;
}
static float farr_get(int64_t arr, int32_t i, int32_t fallback) {
  if (!arr) return (float)fallback;
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (i < 0 || i >= a->length) return (float)fallback;
  if (a->elem_size == 4) { uint32_t u = *(uint32_t *)(a->data + (size_t)i * 4); float f; memcpy(&f, &u, 4); return f; }
  double d = *(double *)(a->data + (size_t)i * 8);
  return (float)d;
}
void jc_img_rescaleop_init_arrays(int64_t o, int64_t sa, int64_t oa, int64_t hints) {
  img_rescaleop *op = rescale_of(o);
  int32_t sn = sa ? ((jc_array *)(intptr_t)sa)->length : 0;
  int32_t on = oa ? ((jc_array *)(intptr_t)oa)->length : 0;
  if (sn != on || (sn != 1 && sn != 3 && sn != 4)) throw_cls("java/lang/IllegalArgumentException", "lengths");
  op->n = sn; op->hints = hints;
  for (int32_t i = 0; i < sn && i < 4; i++) { op->scale[i] = farr_get(sa, i, 1); op->off[i] = farr_get(oa, i, 0); }
}
int64_t jc_img_rescaleop_getScaleFactors(int64_t o, int64_t arr) {
  img_rescaleop *op = rescale_of(o);
  if (!arr) arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[F"), op->n, 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < op->n && i < a->length; i++) { float f = (float)op->scale[i]; if (a->elem_size == 4) memcpy(a->data + (size_t)i * 4, &f, 4); else ((double *)a->data)[i] = f; }
  return arr;
}
int64_t jc_img_rescaleop_getOffsets(int64_t o, int64_t arr) {
  img_rescaleop *op = rescale_of(o);
  if (!arr) arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[F"), op->n, 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < op->n && i < a->length; i++) { float f = (float)op->off[i]; if (a->elem_size == 4) memcpy(a->data + (size_t)i * 4, &f, 4); else ((double *)a->data)[i] = f; }
  return arr;
}
int32_t jc_img_rescaleop_getNumFactors(int64_t o) { return rescale_of(o)->n; }
int64_t jc_img_rescaleop_getRenderingHints(int64_t o) { return rescale_of(o)->hints; }
static int32_t clampi(double v) { if (v < 0) return 0; if (v > 255) return 255; return (int32_t)(v + 0.5); }
static int32_t clamp_trunc(double v) { if (v <= 0) return 0; if (v >= 255) return 255; return (int32_t)v; }
int64_t jc_img_rescaleop_createCompatibleDestImage(int64_t o, int64_t src, int64_t cm) {
  (void)o; (void)cm;
  int32_t t = jc_awt_image_type(src); if (!t) t = 2;
  return jc_awt_image_new(jc_awt_image_width(src), jc_awt_image_height(src), t);
}
int64_t jc_img_rescaleop_filter(int64_t o, int64_t src, int64_t dst) {
  if (!src) throw_cls("java/lang/NullPointerException", "src");
  img_rescaleop *op = rescale_of(o);
  if (!dst) dst = jc_img_rescaleop_createCompatibleDestImage(o, src, 0);
  int32_t w = jc_awt_image_width(src), h = jc_awt_image_height(src);
  const uint32_t *sp = jc_awt_image_pixels(src);
  uint32_t *dp = jc_awt_image_pixels(dst);
  for (int32_t i = 0; i < w * h; i++) {
    uint32_t v = sp[i];
    double a = (v >> 24) & 255, r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
    if (op->n == 1) { r = r * op->scale[0] + op->off[0]; g = g * op->scale[0] + op->off[0]; b = b * op->scale[0] + op->off[0]; }
    else if (op->n == 3) { r = r * op->scale[0] + op->off[0]; g = g * op->scale[1] + op->off[1]; b = b * op->scale[2] + op->off[2]; }
    else { r = r * op->scale[0] + op->off[0]; g = g * op->scale[1] + op->off[1]; b = b * op->scale[2] + op->off[2]; a = a * op->scale[3] + op->off[3]; }
    dp[i] = ((uint32_t)clamp_trunc(a) << 24) | ((uint32_t)clamp_trunc(r) << 16) | ((uint32_t)clamp_trunc(g) << 8) | (uint32_t)clamp_trunc(b);
  }
  return dst;
}
int64_t jc_img_rescaleop_getPoint2D(int64_t o, int64_t src, int64_t dst) { (void)o; return dst ? dst : src; }
int64_t jc_img_rescaleop_getBounds2D(int64_t o, int64_t img) {
  (void)o; return new_rect2d(0, 0, jc_awt_image_width(img), jc_awt_image_height(img));
}

/* LookupTable implementations */
typedef struct img_lut { int32_t comps, offset, entries, is_short; int64_t rows; } img_lut;
static img_lut *lut_of(int64_t o) { return (img_lut *)state8(o, sizeof(img_lut)); }
static int64_t lut_init_obj(int64_t o, int32_t comps, int32_t offset, int32_t is_short, int64_t data) {
  img_lut *l = lut_of(o);
  l->comps = comps; l->offset = offset; l->is_short = is_short;
  l->rows = data;
  jc_array *a = (jc_array *)(intptr_t)data;
  l->entries = a ? a->length : 0;
  if (a && a->elem_size == 8) {
    l->comps = a->length > 0 ? a->length : 1;
    int64_t first = *(int64_t *)a->data;
    jc_array *fa = (jc_array *)(intptr_t)first;
    l->entries = fa ? fa->length : 0;
  }
  return o;
}
void jc_img_bytelut_init_array2(int64_t o, int32_t off, int64_t data) { lut_init_obj(o, 1, off, 0, data); }
void jc_img_bytelut_init_bytes(int64_t o, int32_t off, int64_t data) { lut_init_obj(o, 1, off, 0, data); }
void jc_img_shortlut_init_array2(int64_t o, int32_t off, int64_t data) { lut_init_obj(o, 1, off, 1, data); }
void jc_img_shortlut_init_shorts(int64_t o, int32_t off, int64_t data) { lut_init_obj(o, 1, off, 1, data); }
int64_t jc_img_lut_getTable(int64_t o) { return lut_of(o)->rows; }
int32_t jc_img_lut_getNumComponents(int64_t o) { return lut_of(o)->comps; }
int32_t jc_img_lut_getOffset(int64_t o) { return lut_of(o)->offset; }
static int64_t lut_lookup_val(img_lut *l, int32_t band, int32_t v) {
  if (!l->rows) return v;
  int32_t idx = v + l->offset;
  int64_t row = 0;
  if (l->comps > 1) {
    jc_array *rows = (jc_array *)(intptr_t)l->rows;
    int32_t bi = band < rows->length ? band : rows->length - 1;
    row = *(int64_t *)(rows->data + (size_t)bi * (size_t)rows->elem_size);
  } else row = l->rows;
  if (!row) return v;
  jc_array *ta = (jc_array *)(intptr_t)row;
  if (idx < 0 || idx >= ta->length) return v;
  if (ta->elem_size == 1) {
    int32_t x = (int32_t)(int8_t)ta->data[idx];
    if (l->is_short) return x;
    return x & 255;
  }
  if (ta->elem_size == 2) return (int32_t)(int16_t)(((uint16_t *)ta->data)[idx]);
  return (int32_t)(((int32_t *)ta->data)[idx]);
}
int64_t jc_img_lut_lookupPixel(int64_t o, int64_t src, int64_t dst) {
  img_lut *l = lut_of(o);
  if (!src) return dst;
  jc_array *sa = (jc_array *)(intptr_t)src;
  if (!dst) dst = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), sa->length, 4);
  jc_array *da = (jc_array *)(intptr_t)dst;
  for (int32_t i = 0; i < sa->length && i < da->length; i++) {
    int32_t v = sa->elem_size == 4 ? ((int32_t *)sa->data)[i] : (int32_t)((int64_t *)sa->data)[i];
    int32_t r = (int32_t)lut_lookup_val(l, i, v);
    if (da->elem_size == 4) ((int32_t *)da->data)[i] = r; else ((int64_t *)da->data)[i] = r;
  }
  return dst;
}
typedef struct img_lookupop { int64_t table, hints; } img_lookupop;
void jc_img_lookupop_init(int64_t o, int64_t table, int64_t hints) {
  img_lookupop *op = (img_lookupop *)state8(o, sizeof(img_lookupop));
  op->table = table; op->hints = hints;
}
int64_t jc_img_lookupop_getTable(int64_t o) { return ((img_lookupop *)state8(o, sizeof(img_lookupop)))->table; }
int64_t jc_img_lookupop_getRenderingHints(int64_t o) { return ((img_lookupop *)state8(o, sizeof(img_lookupop)))->hints; }
int64_t jc_img_lookupop_createCompatibleDestImage(int64_t o, int64_t src, int64_t cm) {
  (void)o; (void)cm; int32_t t = jc_awt_image_type(src); if (!t) t = 2;
  return jc_awt_image_new(jc_awt_image_width(src), jc_awt_image_height(src), t);
}
int64_t jc_img_lookupop_filter(int64_t o, int64_t src, int64_t dst) {
  if (!src) throw_cls("java/lang/NullPointerException", "src");
  img_lookupop *op = (img_lookupop *)state8(o, sizeof(img_lookupop));
  img_lut *l = lut_of(op->table);
  if (!dst) dst = jc_img_lookupop_createCompatibleDestImage(o, src, 0);
  int32_t w = jc_awt_image_width(src), h = jc_awt_image_height(src);
  const uint32_t *sp = jc_awt_image_pixels(src);
  uint32_t *dp = jc_awt_image_pixels(dst);
  for (int32_t i = 0; i < w * h; i++) {
    uint32_t v = sp[i];
    int32_t a = (v >> 24) & 255, r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
    int32_t nr = (int32_t)lut_lookup_val(l, 0, r);
    int32_t ng = (int32_t)lut_lookup_val(l, l->comps > 1 ? 1 : 0, g);
    int32_t nb = (int32_t)lut_lookup_val(l, l->comps > 1 ? 2 : 0, b);
    int32_t na = l->comps >= 4 ? (int32_t)lut_lookup_val(l, 3, a) : a;
    dp[i] = ((uint32_t)clampi(na) << 24) | ((uint32_t)clampi(nr) << 16) | ((uint32_t)clampi(ng) << 8) | (uint32_t)clampi(nb);
  }
  return dst;
}
int64_t jc_img_lookupop_getPoint2D(int64_t o, int64_t src, int64_t dst) { (void)o; return dst ? dst : src; }
int64_t jc_img_lookupop_getBounds2D(int64_t o, int64_t img) { (void)o; return new_rect2d(0, 0, jc_awt_image_width(img), jc_awt_image_height(img)); }

/* ColorConvertOp */
typedef struct img_ccop { int32_t src_type, dst_type, has_src, has_dst; int64_t hints, profiles; } img_ccop;
static int32_t cs_type_of(int64_t cs) {
  if (!cs) return 0;
  void *st = peek8(cs);
  if (st) return *(int32_t *)st;
  return 1000;
}
void jc_img_ccop_init_hints(int64_t o, int64_t hints) {
  img_ccop *op = (img_ccop *)state8(o, sizeof(img_ccop)); op->hints = hints;
}
void jc_img_ccop_init_cs(int64_t o, int64_t cs, int64_t hints) {
  img_ccop *op = (img_ccop *)state8(o, sizeof(img_ccop));
  op->hints = hints; op->dst_type = cs_type_of(cs); op->has_dst = 1;
}
void jc_img_ccop_init_cs2(int64_t o, int64_t src, int64_t dst, int64_t hints) {
  img_ccop *op = (img_ccop *)state8(o, sizeof(img_ccop));
  op->hints = hints; op->src_type = cs_type_of(src); op->dst_type = cs_type_of(dst); op->has_src = 1; op->has_dst = 1;
}
void jc_img_ccop_init_profiles(int64_t o, int64_t profiles, int64_t hints) {
  img_ccop *op = (img_ccop *)state8(o, sizeof(img_ccop)); op->profiles = profiles; op->hints = hints;
}
int64_t jc_img_ccop_getICC_Profiles(int64_t o) { return ((img_ccop *)state8(o, sizeof(img_ccop)))->profiles; }
int64_t jc_img_ccop_getRenderingHints(int64_t o) { return ((img_ccop *)state8(o, sizeof(img_ccop)))->hints; }
int64_t jc_img_ccop_createCompatibleDestImage(int64_t o, int64_t src, int64_t cm) {
  (void)o; (void)cm; int32_t t = jc_awt_image_type(src); if (!t) t = 2;
  return jc_awt_image_new(jc_awt_image_width(src), jc_awt_image_height(src), t);
}
int64_t jc_img_ccop_filter(int64_t o, int64_t src, int64_t dst) {
  if (!src) throw_cls("java/lang/NullPointerException", "src");
  img_ccop *op = (img_ccop *)state8(o, sizeof(img_ccop));
  if (!dst) dst = jc_img_ccop_createCompatibleDestImage(o, src, 0);
  int32_t w = jc_awt_image_width(src), h = jc_awt_image_height(src);
  const uint32_t *sp = jc_awt_image_pixels(src);
  uint32_t *dp = jc_awt_image_pixels(dst);
  int to_gray = op->has_dst && op->dst_type == 1003; /* CS_GRAY = 1003 */
  int to_rgb = op->has_dst && op->dst_type == 1000;
  for (int32_t i = 0; i < w * h; i++) {
    uint32_t v = sp[i];
    uint32_t a = (v >> 24) & 255, r = (v >> 16) & 255, g = (v >> 8) & 255, b = v & 255;
    if (to_gray) {
      uint32_t y = (uint32_t)((299 * r + 587 * g + 114 * b) / 1000);
      r = g = b = y;
    } else if (to_rgb) {
      /* assume grayscale source if R==G==B, otherwise identity */
    }
    dp[i] = (a << 24) | (r << 16) | (g << 8) | b;
  }
  return dst;
}
int64_t jc_img_ccop_getPoint2D(int64_t o, int64_t src, int64_t dst) { (void)o; return dst ? dst : src; }
int64_t jc_img_ccop_getBounds2D(int64_t o, int64_t img) { (void)o; return new_rect2d(0, 0, jc_awt_image_width(img), jc_awt_image_height(img)); }

/* Kernel / ConvolveOp */
typedef struct img_kernel { int32_t w, h, n; float *data; } img_kernel;
static img_kernel *kernel_of(int64_t o) { return (img_kernel *)state8(o, sizeof(img_kernel)); }
void jc_img_kernel_init(int64_t o, int32_t w, int32_t h, int64_t arr) {
  img_kernel *k = kernel_of(o);
  k->w = w; k->h = h; k->n = w * h;
  k->data = (float *)GC_MALLOC(sizeof(float) * (size_t)(k->n > 0 ? k->n : 1));
  for (int32_t i = 0; i < k->n; i++) k->data[i] = farr_get(arr, i, 0);
}
int32_t jc_img_kernel_getWidth(int64_t o) { return kernel_of(o)->w; }
int32_t jc_img_kernel_getHeight(int64_t o) { return kernel_of(o)->h; }
int32_t jc_img_kernel_getXOrigin(int64_t o) { return (kernel_of(o)->w - 1) / 2; }
int32_t jc_img_kernel_getYOrigin(int64_t o) { return (kernel_of(o)->h - 1) / 2; }
int64_t jc_img_kernel_getKernelData(int64_t o, int64_t arr) {
  img_kernel *k = kernel_of(o);
  if (!arr) arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[F"), k->n, 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < k->n && i < a->length; i++) {
    float f = k->data[i];
    if (a->elem_size == 4) memcpy(a->data + (size_t)i * 4, &f, 4); else ((double *)a->data)[i] = f;
  }
  return arr;
}
int64_t jc_img_kernel_clone(int64_t o) {
  img_kernel *k = kernel_of(o);
  int64_t n = new_obj("java/awt/image/Kernel");
  img_kernel *nk = kernel_of(n);
  nk->w = k->w; nk->h = k->h; nk->n = k->n;
  nk->data = (float *)GC_MALLOC(sizeof(float) * (size_t)(k->n > 0 ? k->n : 1));
  if (k->n > 0) memcpy(nk->data, k->data, sizeof(float) * (size_t)k->n);
  return n;
}
typedef struct img_convop { int64_t kernel, hints; int32_t edge; } img_convop;
void jc_img_convop_init(int64_t o, int64_t kernel, int32_t edge, int64_t hints) {
  img_convop *op = (img_convop *)state8(o, sizeof(img_convop));
  op->kernel = kernel; op->edge = edge; op->hints = hints;
}
void jc_img_convop_init1(int64_t o, int64_t kernel) { jc_img_convop_init(o, kernel, 0, 0); }
int32_t jc_img_convop_getEdgeCondition(int64_t o) { return ((img_convop *)state8(o, sizeof(img_convop)))->edge; }
int64_t jc_img_convop_getKernel(int64_t o) { return ((img_convop *)state8(o, sizeof(img_convop)))->kernel; }
int64_t jc_img_convop_getRenderingHints(int64_t o) { return ((img_convop *)state8(o, sizeof(img_convop)))->hints; }
int64_t jc_img_convop_createCompatibleDestImage(int64_t o, int64_t src, int64_t cm) {
  (void)o; (void)cm; int32_t t = jc_awt_image_type(src); if (!t) t = 2;
  return jc_awt_image_new(jc_awt_image_width(src), jc_awt_image_height(src), t);
}
int64_t jc_img_convop_filter(int64_t o, int64_t src, int64_t dst) {
  if (!src) throw_cls("java/lang/NullPointerException", "src");
  img_convop *op = (img_convop *)state8(o, sizeof(img_convop));
  img_kernel *k = kernel_of(op->kernel);
  if (!dst) dst = jc_img_convop_createCompatibleDestImage(o, src, 0);
  int32_t w = jc_awt_image_width(src), h = jc_awt_image_height(src);
  const uint32_t *sp = jc_awt_image_pixels(src);
  uint32_t *dp = jc_awt_image_pixels(dst);
  int32_t ox = (k->w - 1) / 2, oy = (k->h - 1) / 2;
  for (int32_t y = 0; y < h; y++) for (int32_t x = 0; x < w; x++) {
    uint32_t orig = sp[y * w + x];
    if (op->edge == 1 && (x < ox || y < oy || x >= w - ox || y >= h - oy)) { dp[y * w + x] = orig; continue; }
    double sum[4] = {0,0,0,0};
    for (int32_t ky = 0; ky < k->h; ky++) for (int32_t kx = 0; kx < k->w; kx++) {
      int32_t px = x + kx - ox, py = y + ky - oy;
      uint32_t v = (px >= 0 && py >= 0 && px < w && py < h) ? sp[py * w + px] : 0;
      float kv = k->data[ky * k->w + kx];
      sum[0] += kv * ((v >> 24) & 255); sum[1] += kv * ((v >> 16) & 255);
      sum[2] += kv * ((v >> 8) & 255); sum[3] += kv * (v & 255);
    }
    dp[y * w + x] = ((uint32_t)clampi(sum[0]) << 24) | ((uint32_t)clampi(sum[1]) << 16) | ((uint32_t)clampi(sum[2]) << 8) | (uint32_t)clampi(sum[3]);
  }
  return dst;
}
int64_t jc_img_convop_getPoint2D(int64_t o, int64_t src, int64_t dst) { (void)o; return dst ? dst : src; }
int64_t jc_img_convop_getBounds2D(int64_t o, int64_t img) { (void)o; return new_rect2d(0, 0, jc_awt_image_width(img), jc_awt_image_height(img)); }

/* ------------------------------------------------------------ Raster */
typedef struct img_raster { uint32_t magic; int64_t image; int32_t x, y, w, h; } img_raster;
#define IMG_RASTER_MAGIC 0x52415354u
static img_raster *raster_of(int64_t o) {
  img_raster *r = (img_raster *)state8(o, sizeof(img_raster));
  if (r->magic != IMG_RASTER_MAGIC) { memset(r, 0, sizeof *r); r->magic = IMG_RASTER_MAGIC; }
  return r;
}
static int64_t new_raster_for_image(int64_t img, int32_t x, int32_t y, int32_t w, int32_t h) {
  int64_t r = new_obj("java/awt/image/WritableRaster");
  img_raster *rs = raster_of(r);
  rs->image = img; rs->x = x; rs->y = y; rs->w = w; rs->h = h;
  return r;
}
int32_t jc_img_buffered_getWidth(int64_t img) { return jc_awt_image_width(img); }
int32_t jc_img_buffered_getHeight(int64_t img) { return jc_awt_image_height(img); }
int64_t jc_img_buffered_getColorModel(int64_t img) {
  int64_t cm = new_obj("java/awt/image/ColorModel");
  int32_t *st = (int32_t *)state8(cm, 8);
  st[0] = jc_awt_image_type(img);
  return cm;
}
int64_t jc_img_buffered_getRaster(int64_t img) {
  return new_raster_for_image(img, 0, 0, jc_awt_image_width(img), jc_awt_image_height(img));
}
int64_t jc_img_buffered_getData(int64_t img) { return jc_img_buffered_getRaster(img); }
int64_t jc_img_buffered_getDataRect(int64_t img, int64_t rect) {
  int32_t x = 0, y = 0, w = jc_awt_image_width(img), h = jc_awt_image_height(img);
  if (rect) { x = (int32_t)*(int64_t *)((char *)(intptr_t)rect + 8); y = (int32_t)*(int64_t *)((char *)(intptr_t)rect + 16); w = (int32_t)*(int64_t *)((char *)(intptr_t)rect + 24); h = (int32_t)*(int64_t *)((char *)(intptr_t)rect + 32); }
  return new_raster_for_image(img, x, y, w, h);
}
int64_t jc_img_buffered_getTile(int64_t img, int32_t tx, int32_t ty) { (void)tx; (void)ty; return jc_img_buffered_getRaster(img); }
int64_t jc_img_buffered_getWritableTile(int64_t img, int32_t tx, int32_t ty) { (void)tx; (void)ty; return jc_img_buffered_getRaster(img); }
int32_t jc_img_buffered_getMinX(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_getMinY(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_getNumXTiles(int64_t o) { (void)o; return 1; }
int32_t jc_img_buffered_getNumYTiles(int64_t o) { (void)o; return 1; }
int32_t jc_img_buffered_getMinTileX(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_getMinTileY(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_getTileWidth(int64_t o) { return jc_awt_image_width(o); }
int32_t jc_img_buffered_getTileHeight(int64_t o) { return jc_awt_image_height(o); }
int32_t jc_img_buffered_getTileGridXOffset(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_getTileGridYOffset(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_isAlphaPremultiplied(int64_t o) { (void)o; return 0; }
int32_t jc_img_buffered_getTransparency(int64_t o) {
  int32_t t = jc_awt_image_type(o);
  if (t == 2 || t == 3 || t == 6 || t == 7) return 3;
  return 1;
}
int64_t jc_img_buffered_getSources(int64_t o) { (void)o; return new_obj("java/util/Vector"); }
int64_t jc_img_buffered_getPropertyNames(int64_t o) { (void)o; return 0; }
int64_t jc_img_buffered_getProperty(int64_t o, int64_t name) { (void)o; (void)name; return 0; }
void jc_img_buffered_coerceData(int64_t o, int32_t premult) { (void)o; (void)premult; }
int32_t jc_img_raster_getWidth(int64_t o) { img_raster *r = raster_of(o); return r->image ? jc_awt_image_width(r->image) : r->w; }
int32_t jc_img_raster_getHeight(int64_t o) { img_raster *r = raster_of(o); return r->image ? jc_awt_image_height(r->image) : r->h; }
int32_t jc_img_raster_getMinX(int64_t o) { img_raster *r = raster_of(o); return r->x; }
int32_t jc_img_raster_getMinY(int64_t o) { img_raster *r = raster_of(o); return r->y; }
int32_t jc_img_raster_getNumBands(int64_t o) { (void)o; return 4; }
int32_t jc_img_raster_getTransferType(int64_t o) { (void)o; return 3; }
int64_t jc_img_raster_getDataBuffer(int64_t o) { (void)o; return new_obj("java/awt/image/DataBuffer"); }
int64_t jc_img_raster_getSampleModel(int64_t o) { (void)o; return new_obj("java/awt/image/SampleModel"); }
int32_t jc_img_raster_getSample(int64_t o, int32_t x, int32_t y, int32_t band) {
  img_raster *r = raster_of(o);
  if (!r->image) return 0;
  int32_t w = jc_awt_image_width(r->image), h = jc_awt_image_height(r->image);
  int32_t px = x + r->x, py = y + r->y;
  if (px < 0 || py < 0 || px >= w || py >= h) return 0;
  uint32_t v = jc_awt_image_pixels(r->image)[py * w + px];
  switch (band) { case 0: return (v >> 16) & 255; case 1: return (v >> 8) & 255; case 2: return v & 255; case 3: return (v >> 24) & 255; default: return 0; }
}
int64_t jc_img_raster_getSampleFloat(int64_t o, int32_t x, int32_t y, int32_t band) { return f_bits((float)jc_img_raster_getSample(o, x, y, band)); }
int64_t jc_img_raster_getSampleDouble(int64_t o, int32_t x, int32_t y, int32_t band) { return d_bits((double)jc_img_raster_getSample(o, x, y, band)); }
int64_t jc_img_raster_getPixel(int64_t o, int32_t x, int32_t y, int64_t arr) {
  if (!arr) arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), 4, 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length && i < 4; i++) {
    int32_t v = jc_img_raster_getSample(o, x, y, i);
    if (a->elem_size == 4) ((int32_t *)a->data)[i] = v; else ((int64_t *)a->data)[i] = v;
  }
  return arr;
}
int64_t jc_img_raster_getPixels(int64_t o, int32_t x, int32_t y, int32_t w, int32_t h, int64_t arr) {
  if (!arr) arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), w * h * 4, 4);
  jc_array *a = (jc_array *)(intptr_t)arr;
  int32_t k = 0;
  for (int32_t yy = 0; yy < h; yy++) for (int32_t xx = 0; xx < w; xx++) for (int32_t b = 0; b < 4 && k < a->length; b++, k++) {
    int32_t v = jc_img_raster_getSample(o, x + xx, y + yy, b);
    if (a->elem_size == 4) ((int32_t *)a->data)[k] = v; else ((int64_t *)a->data)[k] = v;
  }
  return arr;
}
void jc_img_raster_setSample(int64_t o, int32_t x, int32_t y, int32_t band, int32_t val) {
  img_raster *r = raster_of(o);
  if (!r->image) return;
  int32_t w = jc_awt_image_width(r->image), h = jc_awt_image_height(r->image);
  int32_t px = x + r->x, py = y + r->y;
  if (px < 0 || py < 0 || px >= w || py >= h) return;
  uint32_t *p = &jc_awt_image_pixels(r->image)[py * w + px];
  uint32_t v = *p;
  switch (band) {
    case 0: v = (v & 0xff00ffffu) | ((uint32_t)(val & 255) << 16); break;
    case 1: v = (v & 0xffff00ffu) | ((uint32_t)(val & 255) << 8); break;
    case 2: v = (v & 0xffffff00u) | (uint32_t)(val & 255); break;
    case 3: v = (v & 0x00ffffffu) | ((uint32_t)(val & 255) << 24); break;
  }
  *p = v;
}
void jc_img_raster_setPixel(int64_t o, int32_t x, int32_t y, int64_t arr) {
  if (!arr) return;
  jc_array *a = (jc_array *)(intptr_t)arr;
  for (int32_t i = 0; i < a->length && i < 4; i++) {
    int32_t v = a->elem_size == 4 ? ((int32_t *)a->data)[i] : (int32_t)((int64_t *)a->data)[i];
    jc_img_raster_setSample(o, x, y, i, v);
  }
}
int64_t jc_img_raster_getBounds(int64_t o) {
  img_raster *r = raster_of(o);
  int64_t b = new_obj("java/awt/Rectangle");
  *(int64_t *)((char *)(intptr_t)b + 8) = r->x;
  *(int64_t *)((char *)(intptr_t)b + 16) = r->y;
  *(int64_t *)((char *)(intptr_t)b + 24) = jc_img_raster_getWidth(o);
  *(int64_t *)((char *)(intptr_t)b + 32) = jc_img_raster_getHeight(o);
  return b;
}
int64_t jc_img_raster_createCompatibleWritableRaster(int64_t o) { return jc_img_raster_createCompatibleWritableRaster2(o, jc_img_raster_getWidth(o), jc_img_raster_getHeight(o)); }
int64_t jc_img_raster_createCompatibleWritableRaster2(int64_t o, int32_t w, int32_t h) {
  (void)o; return new_raster_for_image(jc_awt_image_new(w, h, 2), 0, 0, w, h);
}
void jc_img_buffered_setData(int64_t img, int64_t r) {
  img_raster *rs = raster_of(r);
  if (!rs->image) return;
  int32_t w = jc_awt_image_width(img), h = jc_awt_image_height(img);
  int32_t rw = jc_awt_image_width(rs->image), rh = jc_awt_image_height(rs->image);
  const uint32_t *sp = jc_awt_image_pixels(rs->image);
  uint32_t *dp = jc_awt_image_pixels(img);
  for (int32_t y = 0; y < h && y < rh; y++) for (int32_t x = 0; x < w && x < rw; x++) dp[y * w + x] = sp[y * rw + x];
}
int64_t jc_img_buffered_copyData(int64_t img, int64_t r) {
  if (!r) return 0;
  jc_img_buffered_setData(r, img);
  return r;
}

/* ---------------------------------------------------------- ColorModel/Space */
int32_t jc_img_colormodel_hasAlpha(int64_t o) {
  int32_t *st = (int32_t *)state8(o, 8);
  int32_t t = st[0];
  return t == 2 || t == 3 || t == 6 || t == 7 || t == 0;
}
int32_t jc_img_colormodel_isAlphaPremultiplied(int64_t o) {
  int32_t *st = (int32_t *)state8(o, 8);
  return st[0] == 3 || st[0] == 7;
}
int32_t jc_img_colormodel_getNumComponents(int64_t o) { return jc_img_colormodel_hasAlpha(o) ? 4 : 3; }
int32_t jc_img_colormodel_getNumColorComponents(int64_t o) {
  int32_t *st = (int32_t *)state8(o, 8);
  return (st[0] == 10 || st[0] == 11 || st[0] == 12) ? 1 : 3;
}
int32_t jc_img_colormodel_getTransparency(int64_t o) { return jc_img_colormodel_hasAlpha(o) ? 3 : 1; }
int32_t jc_img_colormodel_getComponentSize(int64_t o, int32_t i) { (void)o; (void)i; return 8; }
int64_t jc_img_colormodel_getColorSpace(int64_t o) {
  (void)o; int64_t cs = new_obj("java/awt/color/ColorSpace");
  int32_t *st = (int32_t *)state8(cs, 8); st[0] = 1000; return cs;
}
int64_t jc_img_colorspace_getInstance(int32_t type) {
  int64_t cs = new_obj("java/awt/color/ColorSpace");
  int32_t *st = (int32_t *)state8(cs, 8); st[0] = type; return cs;
}
int32_t jc_img_colorspace_getType(int64_t o) {
  void *p = peek8(o); return p ? *(int32_t *)p : 1000;
}
int32_t jc_img_colorspace_getNumComponents_cs(int64_t o) { return jc_img_colorspace_getType(o) == 1003 ? 1 : 3; }
int32_t jc_img_colorspace_isCS_sRGB(int64_t o) { return jc_img_colorspace_getType(o) == 1000; }

/* Interface dispatchers for BufferedImageOp / RasterOp variables. */
static const char *op_class_name(int64_t o) {
  return o ? jc_class_of(o)->name : "";
}
int64_t jc_img_bufferedop_filter(int64_t o, int64_t src, int64_t dst) {
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0) return jc_img_affineop_filter(o, src, dst);
  if (strcmp(n, "java/awt/image/RescaleOp") == 0) return jc_img_rescaleop_filter(o, src, dst);
  if (strcmp(n, "java/awt/image/LookupOp") == 0) return jc_img_lookupop_filter(o, src, dst);
  if (strcmp(n, "java/awt/image/ColorConvertOp") == 0) return jc_img_ccop_filter(o, src, dst);
  if (strcmp(n, "java/awt/image/ConvolveOp") == 0) return jc_img_convop_filter(o, src, dst);
  return dst ? dst : src;
}
int64_t jc_img_bufferedop_getBounds2D(int64_t o, int64_t img) {
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0) return jc_img_affineop_getBounds2D_img(o, img);
  if (strcmp(n, "java/awt/image/RescaleOp") == 0) return jc_img_rescaleop_getBounds2D(o, img);
  if (strcmp(n, "java/awt/image/LookupOp") == 0) return jc_img_lookupop_getBounds2D(o, img);
  if (strcmp(n, "java/awt/image/ColorConvertOp") == 0) return jc_img_ccop_getBounds2D(o, img);
  if (strcmp(n, "java/awt/image/ConvolveOp") == 0) return jc_img_convop_getBounds2D(o, img);
  return new_rect2d(0, 0, 0, 0);
}
int64_t jc_img_bufferedop_createCompatibleDestImage(int64_t o, int64_t src, int64_t cm) {
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0) return jc_img_affineop_createCompatibleDestImage(o, src, cm);
  if (strcmp(n, "java/awt/image/RescaleOp") == 0) return jc_img_rescaleop_createCompatibleDestImage(o, src, cm);
  if (strcmp(n, "java/awt/image/LookupOp") == 0) return jc_img_lookupop_createCompatibleDestImage(o, src, cm);
  if (strcmp(n, "java/awt/image/ColorConvertOp") == 0) return jc_img_ccop_createCompatibleDestImage(o, src, cm);
  if (strcmp(n, "java/awt/image/ConvolveOp") == 0) return jc_img_convop_createCompatibleDestImage(o, src, cm);
  return jc_awt_image_new(jc_awt_image_width(src), jc_awt_image_height(src), 2);
}
int64_t jc_img_bufferedop_getPoint2D(int64_t o, int64_t src, int64_t dst) {
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0) return jc_img_affineop_getPoint2D(o, src, dst);
  return dst ? dst : src;
}
int64_t jc_img_bufferedop_getRenderingHints(int64_t o) {
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0) return jc_img_affineop_getRenderingHints(o);
  if (strcmp(n, "java/awt/image/RescaleOp") == 0) return jc_img_rescaleop_getRenderingHints(o);
  if (strcmp(n, "java/awt/image/LookupOp") == 0) return jc_img_lookupop_getRenderingHints(o);
  if (strcmp(n, "java/awt/image/ColorConvertOp") == 0) return jc_img_ccop_getRenderingHints(o);
  if (strcmp(n, "java/awt/image/ConvolveOp") == 0) return jc_img_convop_getRenderingHints(o);
  return 0;
}
static int64_t raster_image_or_alloc(int64_t r, int32_t w, int32_t h) {
  img_raster *rs = raster_of(r);
  if (rs->image) return rs->image;
  return jc_awt_image_new(w > 0 ? w : 1, h > 0 ? h : 1, 2);
}
int64_t jc_img_rasterop_filter(int64_t o, int64_t src, int64_t dst) {
  img_raster *sr = raster_of(src);
  int64_t simg = raster_image_or_alloc(src, sr->w, sr->h);
  int64_t dimg = 0;
  if (dst) {
    img_raster *dr = raster_of(dst);
    dimg = dr->image ? dr->image : jc_awt_image_new(sr->w > 0 ? sr->w : 1, sr->h > 0 ? sr->h : 1, 2);
  }
  int64_t out = jc_img_bufferedop_filter(o, simg, dimg);
  if (dst) {
    img_raster *dr = raster_of(dst);
    if (!dr->image) { dr->image = out; dr->x = 0; dr->y = 0; dr->w = jc_awt_image_width(out); dr->h = jc_awt_image_height(out); }
    return dst;
  }
  return new_raster_for_image(out, 0, 0, jc_awt_image_width(out), jc_awt_image_height(out));
}
int64_t jc_img_rasterop_getBounds2D(int64_t o, int64_t raster) {
  img_raster *rs = raster_of(raster);
  int32_t w = rs->image ? jc_awt_image_width(rs->image) : rs->w;
  int32_t h = rs->image ? jc_awt_image_height(rs->image) : rs->h;
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0) {
    img_affineop *op = affop_of(o);
    double minx, miny, maxx, maxy;
    affop_bounds(&op->xf, w, h, &minx, &miny, &maxx, &maxy);
    return new_rect2d(minx, miny, maxx - minx, maxy - miny);
  }
  return new_rect2d(0, 0, w, h);
}
int64_t jc_img_rasterop_createCompatibleDestRaster(int64_t o, int64_t raster) {
  img_raster *rs = raster_of(raster);
  int32_t w = rs->image ? jc_awt_image_width(rs->image) : rs->w;
  int32_t h = rs->image ? jc_awt_image_height(rs->image) : rs->h;
  const char *n = op_class_name(o);
  if (strcmp(n, "java/awt/image/AffineTransformOp") == 0 && rs->image) {
    int64_t out = jc_img_affineop_createCompatibleDestImage(o, rs->image, 0);
    return new_raster_for_image(out, 0, 0, jc_awt_image_width(out), jc_awt_image_height(out));
  }
  return new_raster_for_image(jc_awt_image_new(w > 0 ? w : 1, h > 0 ? h : 1, 2), 0, 0, w > 0 ? w : 1, h > 0 ? h : 1);
}
void jc_img_affine_rotate_anchor(int64_t o, int64_t th, int64_t ax, int64_t ay) {
  img_affine *a = affine_of(o, 1); if (!a) return;
  double t = bits_d(th), x = bits_d(ax), y = bits_d(ay), c = cos(t), s = sin(t);
  double r0 = c, r1 = s, r2 = -s, r3 = c;
  double r4 = x - c * x + s * y, r5 = y - s * x - c * y;
  img_affine r;
  r.a = a->a * r0 + a->b * r2;
  r.b = a->a * r1 + a->b * r3;
  r.c = a->c * r0 + a->d * r2;
  r.d = a->c * r1 + a->d * r3;
  r.e = a->e * r0 + a->f * r2 + r4;
  r.f = a->e * r1 + a->f * r3 + r5;
  *a = r;
}
int64_t jc_img_affine_getMatrix(int64_t o, int64_t arr) {
  img_affine *a = affine_of(o, 0);
  double m[6] = {1,0,0,1,0,0};
  if (a) { m[0]=a->a; m[1]=a->b; m[2]=a->c; m[3]=a->d; m[4]=a->e; m[5]=a->f; }
  if (!arr) arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[D"), 6, 8);
  jc_array *da = (jc_array *)(intptr_t)arr;
  for (int i = 0; i < 6 && i < da->length; i++) {
    if (da->elem_size == 8) ((double *)da->data)[i] = m[i]; else ((float *)da->data)[i] = (float)m[i];
  }
  return arr;
}
