/* java.util.Properties backed by the native map. */
#include "jc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int64_t mkstr(const uint16_t *chars, int32_t n) {
  char *bytes = (char *)GC_MALLOC((size_t)n * 3 + 1);
  size_t k = 0;
  for (int32_t i = 0; i < n; i++) {
    uint32_t c = chars[i];
    if (c < 0x80) {
      bytes[k++] = (char)c;
    } else if (c < 0x800) {
      bytes[k++] = (char)(0xC0 | (c >> 6));
      bytes[k++] = (char)(0x80 | (c & 0x3F));
    } else {
      bytes[k++] = (char)(0xE0 | (c >> 12));
      bytes[k++] = (char)(0x80 | ((c >> 6) & 0x3F));
      bytes[k++] = (char)(0x80 | (c & 0x3F));
    }
  }
  return jc_string_from_utf8(bytes, (int32_t)k);
}

void jc_props_init(int64_t o) { jc_map_init(o); }

void jc_props_init_defaults(int64_t o, int64_t defs) {
  jc_map_init(o);
  if (defs == 0) return;
  jc_map *m = (jc_map *)(intptr_t)defs;
  for (int32_t i = 0; i < m->size; i++) jc_map_put(o, m->keys[i], m->vals[i]);
}

/* props_unescape decodes the ISO-8859-1 + \\uXXXX property syntax. */
static int64_t props_unescape(const char *s, int32_t len) {
  uint16_t *out = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  int32_t n = 0;
  for (int32_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    if (c != '\\') {
      out[n++] = (uint16_t)c;
      continue;
    }
    i++;
    if (i >= len) break;
    switch (s[i]) {
      case 't': out[n++] = '\t'; break;
      case 'n': out[n++] = '\n'; break;
      case 'r': out[n++] = '\r'; break;
      case 'f': out[n++] = '\f'; break;
      case 'u': {
        unsigned v = 0;
        for (int k = 0; k < 4 && i + 1 < len; k++) {
          char h = s[++i];
          v <<= 4;
          if (h >= '0' && h <= '9') {
            v |= (unsigned)(h - '0');
          } else if (h >= 'a' && h <= 'f') {
            v |= (unsigned)(h - 'a' + 10);
          } else if (h >= 'A' && h <= 'F') {
            v |= (unsigned)(h - 'A' + 10);
          }
        }
        out[n++] = (uint16_t)v;
        break;
      }
      default:
        out[n++] = (uint16_t)(unsigned char)s[i];
        break;
    }
  }
  return mkstr(out, n);
}

void jc_props_load_stream(int64_t o, int64_t stream) {
  if (o == 0 || stream == 0) jc_throw_null();
  int32_t len = 0;
  char *data = jc_stream_slurp(stream, &len);
  int32_t pos = 0;
  char *line = (char *)GC_MALLOC((size_t)len + 1);
  while (pos < len) {
    /* Build one logical line, joining backslash continuations. */
    int32_t ln = 0;
    for (;;) {
      int32_t lineEnd = pos;
      while (lineEnd < len && data[lineEnd] != '\n' && data[lineEnd] != '\r') lineEnd++;
      int32_t chunk = lineEnd - pos;
      memcpy(line + ln, data + pos, (size_t)chunk);
      ln += chunk;
      pos = lineEnd;
      int consumedEol = 0;
      if (pos < len) {
        consumedEol = 1;
        if (data[pos] == '\r') pos++;
        if (pos < len && data[pos] == '\n') pos++;
      }
      int backslashes = 0;
      int32_t k = ln - 1;
      while (k >= 0 && line[k] == '\\') {
        backslashes++;
        k--;
      }
      if ((backslashes % 2) == 0 || !consumedEol) break;
      /* drop the continuation backslash and leading whitespace */
      ln--;
      while (pos < len && (data[pos] == ' ' || data[pos] == '\t' || data[pos] == '\f')) pos++;
    }
    int32_t end = ln;
    int32_t s = 0;
    while (s < end && (line[s] == ' ' || line[s] == '\t' || line[s] == '\f')) s++;
    if (s >= end || line[s] == '#' || line[s] == '!') continue;
    int32_t sep = -1;
    for (int32_t i = s; i < end; i++) {
      if (line[i] == '\\') {
        i++;
        continue;
      }
      if (line[i] == '=' || line[i] == ':' || line[i] == ' ' || line[i] == '\t') {
        sep = i;
        break;
      }
    }
    int32_t keyEnd = sep < 0 ? end : sep;
    int32_t valStart = sep < 0 ? end : sep;
    if (sep >= 0) {
      while (valStart < end && (line[valStart] == ' ' || line[valStart] == '\t')) valStart++;
      if (valStart < end && (line[valStart] == '=' || line[valStart] == ':')) valStart++;
      while (valStart < end && (line[valStart] == ' ' || line[valStart] == '\t')) valStart++;
    }
    int64_t key = props_unescape(line + s, keyEnd - s);
    int64_t value = props_unescape(line + valStart, end - valStart);
    jc_map_put(o, key, value);
  }
}

int64_t jc_props_get(int64_t o, int64_t key) {
  if (o == 0 || key == 0) return 0;
  return jc_map_get(o, key);
}

int64_t jc_props_get_or(int64_t o, int64_t key, int64_t def) {
  int64_t v = jc_props_get(o, key);
  return v != 0 ? v : def;
}

int64_t jc_props_set(int64_t o, int64_t key, int64_t value) {
  if (o == 0 || key == 0 || value == 0) jc_throw_null();
  int64_t old = jc_map_get(o, key);
  jc_map_put(o, key, value);
  return old;
}

int64_t jc_props_names(int64_t o) {
  if (o == 0) jc_throw_null();
  return jc_map_keySet(o);
}

int32_t jc_props_size(int64_t o) { return jc_map_size(o); }
