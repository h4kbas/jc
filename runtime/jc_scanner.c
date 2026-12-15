/* java.util.Scanner over an in-memory text buffer. */
#include "jc.h"

#include <stdlib.h>
#include <string.h>

typedef struct jc_scanner {
  int64_t text;  /* jc_string */
  int32_t pos;
  int64_t delim; /* delimiter string, 0 for whitespace */
} jc_scanner;

static jc_scanner *scan_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_scanner *s = *(jc_scanner **)((char *)(intptr_t)o + 8);
  if (s == NULL) jc_throw_null();
  return s;
}

static jc_string *S(int64_t v) { return (jc_string *)(intptr_t)v; }

static int32_t is_space(uint16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == 0x0B;
}

static int32_t match_at(jc_scanner *s, int32_t pos, int64_t delim) {
  if (delim == 0) return 0;
  jc_string *d = S(delim);
  if (d->length == 0 || pos + d->length > S(s->text)->length) return 0;
  for (int32_t i = 0; i < d->length; i++) {
    if (S(s->text)->chars[pos + i] != d->chars[i]) return 0;
  }
  return d->length;
}

static int32_t skip_delims(jc_scanner *s) {
  jc_string *t = S(s->text);
  for (;;) {
    if (s->pos >= t->length) return 0;
    if (s->delim != 0) {
      int32_t n = match_at(s, s->pos, s->delim);
      if (n == 0) return 1;
      s->pos += n;
      continue;
    }
    if (!is_space(t->chars[s->pos])) return 1;
    s->pos++;
  }
}

static int64_t scan_token(jc_scanner *s) {
  if (!skip_delims(s)) return 0;
  jc_string *t = S(s->text);
  int32_t start = s->pos;
  while (s->pos < t->length) {
    if (s->delim != 0) {
      int32_t n = match_at(s, s->pos, s->delim);
      if (n > 0) break;
    } else if (is_space(t->chars[s->pos])) {
      break;
    }
    s->pos++;
  }
  return jc_str_substring(s->text, start, s->pos);
}

static int64_t new_scanner(int64_t text) {
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/Scanner"));
  jc_scanner *s = (jc_scanner *)GC_MALLOC(sizeof(jc_scanner));
  s->text = text;
  s->pos = 0;
  s->delim = 0;
  *(jc_scanner **)((char *)o + 8) = s;
  return (int64_t)(intptr_t)o;
}

void jc_scanner_init_string(int64_t o, int64_t text) {
  if (o == 0 || text == 0) jc_throw_null();
  jc_scanner *s = (jc_scanner *)GC_MALLOC(sizeof(jc_scanner));
  s->text = text;
  s->pos = 0;
  s->delim = 0;
  *(jc_scanner **)((char *)(intptr_t)o + 8) = s;
}

void jc_scanner_init_stream(int64_t o, int64_t stream) {
  if (o == 0 || stream == 0) jc_throw_null();
  int32_t len = 0;
  char *data = jc_stream_slurp(stream, &len);
  jc_scanner *s = (jc_scanner *)GC_MALLOC(sizeof(jc_scanner));
  s->text = jc_string_from_utf8(data, len);
  s->pos = 0;
  s->delim = 0;
  *(jc_scanner **)((char *)(intptr_t)o + 8) = s;
}

void jc_scanner_init_file(int64_t o, int64_t path) {
  if (o == 0 || path == 0) jc_throw_null();
  int64_t f = (int64_t)(intptr_t)jc_alloc(jc_class_for_name("java/io/FileInputStream"));
  jc_is_init_file(f, jc_file_getPath(path));
  jc_scanner_init_stream(o, f);
}

void jc_scanner_useDelimiter(int64_t o, int64_t delim) {
  if (delim == 0) jc_throw_null();
  scan_of(o)->delim = delim;
}

int32_t jc_scanner_hasNext(int64_t o) {
  jc_scanner *s = scan_of(o);
  int32_t save = s->pos;
  int32_t ok = skip_delims(s);
  s->pos = save;
  return ok;
}

int32_t jc_scanner_hasNextLine(int64_t o) {
  jc_scanner *s = scan_of(o);
  return s->pos < S(s->text)->length;
}

int64_t jc_scanner_next(int64_t o) {
  jc_scanner *s = scan_of(o);
  int64_t tok = scan_token(s);
  if (tok == 0) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "no more tokens");
  }
  return tok;
}

int64_t jc_scanner_nextLine(int64_t o) {
  jc_scanner *s = scan_of(o);
  jc_string *t = S(s->text);
  if (s->pos >= t->length) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
    jc_throw_class(k, "no line found");
    return 0;
  }
  int32_t start = s->pos;
  while (s->pos < t->length && t->chars[s->pos] != '\n') s->pos++;
  int32_t end = s->pos;
  if (end > start && t->chars[end - 1] == '\r') end--;
  if (s->pos < t->length) s->pos++;
  return jc_str_substring(s->text, start, end);
}

static void mismatch(const char *msg) {
  jc_class *k = jc_class_for_name("java/util/InputMismatchException");
  if (k == NULL) k = jc_class_for_name("java/util/NoSuchElementException");
  if (k == NULL) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg);
}

int32_t jc_scanner_nextInt(int64_t o) {
  jc_scanner *s = scan_of(o);
  int64_t tok = scan_token(s);
  if (tok == 0) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    jc_throw_class(k, "no more tokens");
    return 0;
  }
  return jc_string_to_int(tok);
}

int64_t jc_scanner_nextLong(int64_t o) {
  jc_scanner *s = scan_of(o);
  int64_t tok = scan_token(s);
  if (tok == 0) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    jc_throw_class(k, "no more tokens");
    return 0;
  }
  return jc_string_to_long(tok);
}

int64_t jc_scanner_nextDouble(int64_t o) {
  jc_scanner *s = scan_of(o);
  int64_t tok = scan_token(s);
  if (tok == 0) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    jc_throw_class(k, "no more tokens");
    return 0;
  }
  return jc_double_parse(tok);
}

int64_t jc_scanner_nextFloat(int64_t o) {
  jc_scanner *s = scan_of(o);
  int64_t tok = scan_token(s);
  if (tok == 0) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    jc_throw_class(k, "no more tokens");
    return 0;
  }
  return jc_float_parse(tok);
}

int32_t jc_scanner_nextBoolean(int64_t o) {
  jc_scanner *s = scan_of(o);
  int64_t tok = scan_token(s);
  if (tok == 0) {
    jc_class *k = jc_class_for_name("java/util/NoSuchElementException");
    jc_throw_class(k, "no more tokens");
    return 0;
  }
  jc_string *t = S(tok);
  if (t->length == 4) {
    uint16_t c0 = t->chars[0] | 0x20;
    if (c0 == 't' && (t->chars[1] | 0x20) == 'r' && (t->chars[2] | 0x20) == 'u' &&
        (t->chars[3] | 0x20) == 'e') {
      return 1;
    }
  }
  return 0;
}

void jc_scanner_close(int64_t o) { (void)o; (void)mismatch; (void)new_scanner; }
