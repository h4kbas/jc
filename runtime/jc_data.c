/* java.io byte-array, data and buffered streams. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------- ByteArrayOutputStream */

typedef struct jc_baos {
  uint8_t *buf;
  int32_t cap;
} jc_baos;

static jc_baos *baos_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_baos *b = *(jc_baos **)((char *)(intptr_t)o + 8);
  if (b == NULL) jc_throw_null();
  return b;
}

/* The protected Java field count lives in the object slot after the backing
   pointer so compiled subclasses can read and write it like HotSpot. */
static int32_t baos_len(int64_t o) {
  return (int32_t)*(int64_t *)((char *)(intptr_t)o + 16);
}

static void baos_set_len(int64_t o, int32_t len) {
  *(int64_t *)((char *)(intptr_t)o + 16) = (int64_t)len;
}

static void baos_ensure(int64_t o, jc_baos *b, int32_t extra) {
  int32_t len = baos_len(o);
  if (len + extra <= b->cap) return;
  int32_t cap = b->cap ? b->cap : 32;
  while (cap < len + extra) cap *= 2;
  uint8_t *grown = (uint8_t *)GC_MALLOC((size_t)cap);
  if (len) memcpy(grown, b->buf, (size_t)len);
  b->buf = grown;
  b->cap = cap;
}

void jc_baos_init(int64_t o) {
  jc_baos *b = (jc_baos *)GC_MALLOC(sizeof(jc_baos));
  memset(b, 0, sizeof *b);
  *(jc_baos **)((char *)(intptr_t)o + 8) = b;
  baos_set_len(o, 0);
}

void jc_baos_write1(int64_t o, int32_t v) {
  jc_baos *b = baos_of(o);
  baos_ensure(o, b, 1);
  int32_t len = baos_len(o);
  b->buf[len] = (uint8_t)v;
  baos_set_len(o, len + 1);
}

void jc_baos_write_bytes(int64_t o, const void *p, int32_t n) {
  jc_baos *b = baos_of(o);
  baos_ensure(o, b, n);
  int32_t len = baos_len(o);
  if (n > 0) memcpy(b->buf + len, p, (size_t)n);
  baos_set_len(o, len + n);
}

void jc_baos_write(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  jc_baos_write_bytes(o, (uint8_t *)a->data + off, len);
}

void jc_baos_write_raw(int64_t o, const void *p, int32_t n) {
  if (n <= 0) return;
  jc_baos *b = baos_of(o);
  baos_ensure(o, b, n);
  int32_t len = baos_len(o);
  memcpy(b->buf + len, p, (size_t)n);
  baos_set_len(o, len + n);
}

int64_t jc_baos_toByteArray(int64_t o) {
  jc_baos *b = baos_of(o);
  int32_t len = baos_len(o);
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), len, 1);
  if (len > 0) memcpy(a->data, b->buf, (size_t)len);
  return (int64_t)(intptr_t)a;
}

int32_t jc_baos_size(int64_t o) { return baos_len(o); }

void jc_baos_reset(int64_t o) {
  (void)baos_of(o);
  baos_set_len(o, 0);
}

int64_t jc_baos_to_string(int64_t o) {
  jc_baos *b = baos_of(o);
  return jc_string_from_utf8((const char *)b->buf, baos_len(o));
}

void jc_baos_writeTo(int64_t o, int64_t out) {
  jc_baos *b = baos_of(o);
  jc_stream_write_bytes(out, b->buf, baos_len(o));
}

/* --------------------------------------------------- ByteArrayInputStream */

void jc_bais_init(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  uint8_t *copy = (uint8_t *)GC_MALLOC((size_t)(len > 0 ? len : 1));
  if (len > 0) memcpy(copy, (uint8_t *)a->data + off, (size_t)len);
  int64_t s = jc_input_stream_bytes(copy, len);
  *(void **)((char *)(intptr_t)o + 8) = *(void **)((char *)(intptr_t)s + 8);
}

/* -------------------------------------------------------- Data streams */

static int32_t is_baos(int64_t o) {
  jc_class *k = jc_class_of(o);
  return k != NULL && strcmp(k->name, "java/io/ByteArrayOutputStream") == 0;
}

static void data_write(int64_t out, const uint8_t *p, int32_t n) {
  if (out == 0) jc_throw_null();
  if (is_baos(out)) {
    jc_baos *b = baos_of(out);
    baos_ensure(out, b, n);
    int32_t len = baos_len(out);
    if (n > 0) memcpy(b->buf + len, p, (size_t)n);
    baos_set_len(out, len + n);
    return;
  }
  jc_stream_write_bytes(out, p, n);
}

static int32_t data_read(int64_t in, uint8_t *p, int32_t n) {
  if (in == 0) jc_throw_null();
  return jc_stream_read_bytes(in, p, n);
}

void jc_dos_init(int64_t o, int64_t out) {
  if (out == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = out;
}

static int64_t dos_of(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t out = *(int64_t *)((char *)(intptr_t)o + 8);
  if (out == 0) jc_throw_null();
  return out;
}

void jc_dos_write1(int64_t o, int32_t v) { uint8_t b = (uint8_t)v; data_write(dos_of(o), &b, 1); }

void jc_dos_write(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  data_write(dos_of(o), (uint8_t *)a->data + off, len);
}

void jc_dos_writeShort(int64_t o, int32_t v) {
  uint8_t b[2] = {(uint8_t)(v >> 8), (uint8_t)v};
  data_write(dos_of(o), b, 2);
}

void jc_dos_writeChar(int64_t o, int32_t v) { jc_dos_writeShort(o, v); }

void jc_dos_writeInt(int64_t o, int32_t v) {
  uint8_t b[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  data_write(dos_of(o), b, 4);
}

void jc_dos_writeLong(int64_t o, int64_t v) {
  uint8_t b[8];
  for (int i = 0; i < 8; i++) b[i] = (uint8_t)(v >> (56 - 8 * i));
  data_write(dos_of(o), b, 8);
}

void jc_dos_writeFloat(int64_t o, int64_t bits) { jc_dos_writeInt(o, (int32_t)(uint32_t)bits); }
void jc_dos_writeDouble(int64_t o, int64_t bits) { jc_dos_writeLong(o, bits); }

void jc_dos_writeBoolean(int64_t o, int32_t v) { jc_dos_write1(o, v ? 1 : 0); }
void jc_dos_writeByte(int64_t o, int32_t v) { jc_dos_write1(o, v); }

/* writeUTF encodes modified UTF-8 with a two byte length prefix. */
void jc_dos_writeUTF(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  int32_t cap = str->length * 3 + 2;
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)cap);
  int32_t n = 2;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c >= 1 && c <= 0x7F) {
      buf[n++] = (uint8_t)c;
    } else if (c <= 0x7FF) {
      buf[n++] = (uint8_t)(0xC0 | (c >> 6));
      buf[n++] = (uint8_t)(0x80 | (c & 0x3F));
    } else {
      buf[n++] = (uint8_t)(0xE0 | (c >> 12));
      buf[n++] = (uint8_t)(0x80 | ((c >> 6) & 0x3F));
      buf[n++] = (uint8_t)(0x80 | (c & 0x3F));
    }
  }
  buf[0] = (uint8_t)((n - 2) >> 8);
  buf[1] = (uint8_t)(n - 2);
  data_write(dos_of(o), buf, n);
}

void jc_dos_flush(int64_t o) {
  int64_t out = dos_of(o);
  if (!is_baos(out)) jc_os_flush(out);
}

int32_t jc_dos_size(int64_t o) {
  int64_t out = dos_of(o);
  return is_baos(out) ? baos_len(out) : 0;
}

void jc_dos_close(int64_t o) {
  int64_t out = dos_of(o);
  jc_is_close_virtual(out);
}

/* ---------------------------------------------------------- DataInputStream */

static int64_t dis_of(int64_t o) {
  if (o == 0) jc_throw_null();
  int64_t in = *(int64_t *)((char *)(intptr_t)o + 8);
  if (in == 0) jc_throw_null();
  return in;
}

void jc_dis_init(int64_t o, int64_t in) {
  if (in == 0) jc_throw_null();
  *(int64_t *)((char *)(intptr_t)o + 8) = in;
}

static void read_exact(int64_t in, uint8_t *p, int32_t n) {
  int32_t got = data_read(in, p, n);
  if (got != n) {
    jc_class *k = jc_class_for_name("java/io/EOFException");
    if (k == NULL) k = jc_class_for_name("java/io/IOException");
    jc_throw_class(k, "unexpected end of stream");
  }
}

int32_t jc_dis_read1(int64_t o) { return jc_is_read1(dis_of(o)); }

int32_t jc_dis_read(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (len < 0) len = a->length - off;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  return jc_stream_read_bytes(dis_of(o), (uint8_t *)a->data + off, len);
}

int32_t jc_dis_readBoolean(int64_t o) {
  uint8_t b;
  read_exact(dis_of(o), &b, 1);
  return b != 0;
}

int32_t jc_dis_readByte(int64_t o) {
  uint8_t b;
  read_exact(dis_of(o), &b, 1);
  return (int8_t)b;
}

int32_t jc_dis_readUnsignedByte(int64_t o) {
  uint8_t b;
  read_exact(dis_of(o), &b, 1);
  return b;
}

int32_t jc_dis_readShort(int64_t o) {
  uint8_t b[2];
  read_exact(dis_of(o), b, 2);
  return (int16_t)((b[0] << 8) | b[1]);
}

int32_t jc_dis_readUnsignedShort(int64_t o) {
  uint8_t b[2];
  read_exact(dis_of(o), b, 2);
  return (b[0] << 8) | b[1];
}

int32_t jc_dis_readChar(int64_t o) { return jc_dis_readUnsignedShort(o); }

int32_t jc_dis_readInt(int64_t o) {
  uint8_t b[4];
  read_exact(dis_of(o), b, 4);
  return (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3]);
}

int64_t jc_dis_readLong(int64_t o) {
  uint8_t b[8];
  read_exact(dis_of(o), b, 8);
  uint64_t v = 0;
  for (int i = 0; i < 8; i++) v = (v << 8) | b[i];
  return (int64_t)v;
}

int64_t jc_dis_readFloat(int64_t o) { return (int64_t)(uint32_t)jc_dis_readInt(o); }
int64_t jc_dis_readDouble(int64_t o) { return jc_dis_readLong(o); }

void jc_dis_readFully(int64_t o, int64_t arr) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  read_exact(dis_of(o), (uint8_t *)a->data, a->length);
}

int64_t jc_dis_readUTF(int64_t o) {
  int32_t n = jc_dis_readUnsignedShort(o);
  uint8_t *buf = (uint8_t *)GC_MALLOC((size_t)n + 1);
  read_exact(dis_of(o), buf, n);
  char *out = (char *)GC_MALLOC((size_t)n * 3 + 1);
  int32_t k = 0;
  for (int32_t i = 0; i < n;) {
    uint32_t c = buf[i++];
    if (c >= 0xE0) {
      c = ((c & 0x0F) << 12) | ((buf[i] & 0x3F) << 6) | (buf[i + 1] & 0x3F);
      i += 2;
    } else if (c >= 0xC0) {
      c = ((c & 0x1F) << 6) | (buf[i] & 0x3F);
      i += 1;
    }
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
  out[k] = '\0';
  return jc_string_from_utf8(out, k);
}

int32_t jc_dis_available(int64_t o) { return jc_is_available(dis_of(o)); }
int64_t jc_dis_skipBytes(int64_t o, int64_t n) { return jc_is_skip(dis_of(o), n); }

void jc_dis_close(int64_t o) { jc_is_close_virtual(dis_of(o)); }

/* ------------------------------------------- Buffered input/output streams */

void jc_buffered_in_init(int64_t o, int64_t in) {
  jc_filter_in_init(o, in);
}

void jc_buffered_out_init(int64_t o, int64_t out) {
  jc_filter_out_init(o, out);
}

void jc_dis_readFully_range(int64_t o, int64_t arr, int32_t off, int32_t len) {
  if (arr == 0) jc_throw_null();
  jc_array *a = (jc_array *)(intptr_t)arr;
  if (off < 0 || len < 0 || off + len > a->length) jc_throw_aioobe();
  read_exact(dis_of(o), (uint8_t *)a->data + off, len);
}

int64_t jc_dis_readLine(int64_t o) {
  int64_t in = dis_of(o);
  int64_t sb = jc_sb_new();
  int any = 0;
  for (;;) {
    int c = jc_is_read1(in);
    if (c < 0) break;
    any = 1;
    if (c == '\n') break;
    if (c == '\r') {
      int c2 = jc_is_read1(in);
      if (c2 >= 0 && c2 != '\n') {
        /* no general pushback available; preserve common CRLF files */
      }
      break;
    }
    jc_sb_append_char(sb, c);
  }
  if (!any) return 0;
  return jc_sb_to_string(sb);
}

void jc_dos_writeBytes(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  for (int32_t i = 0; i < str->length; i++) jc_dos_write1(o, (uint8_t)str->chars[i]);
}

void jc_dos_writeChars(int64_t o, int64_t s) {
  if (s == 0) jc_throw_null();
  jc_string *str = (jc_string *)(intptr_t)s;
  for (int32_t i = 0; i < str->length; i++) jc_dos_writeChar(o, str->chars[i]);
}
