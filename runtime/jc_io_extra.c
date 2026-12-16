/* StreamTokenizer, Console and supporting java.io helpers for jc. */
#include "jc.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

static int64_t S(int64_t v) { return v; }

static jc_class *cls(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (k == NULL) k = jc_class_for_name("java/lang/Object");
  return k;
}

static int64_t str_cstr(const char *s) {
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

/* --------------------------------------------------------- StreamTokenizer */

enum {
  CT_WHITESPACE = 1,
  CT_DIGIT = 2,
  CT_ALPHA = 4,
  CT_QUOTE = 8,
  CT_COMMENT = 16
};

#define TT_EOF (-1)
#define TT_EOL 10
#define TT_NUMBER (-2)
#define TT_WORD (-3)
#define TT_NOTHING (-4)
#define ST_NEED_CHAR 0x3fffffff
#define ST_SKIP_LF 0x3ffffffe

typedef struct jc_st {
  int64_t reader;
  int32_t ctype[256];
  int32_t eolSignificant;
  int32_t slashSlash;
  int32_t slashStar;
  int32_t lowerCase;
  int32_t line;
  int32_t peek;
  int32_t pushed;
  int64_t sval;
  double nval;
} jc_st;

static jc_st *st_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_st *st = *(jc_st **)((char *)(intptr_t)o + 8);
  if (st == NULL) jc_throw_null();
  return st;
}

static void st_default_syntax(jc_st *st) {
  for (int i = 0; i < 256; i++) st->ctype[i] = 0;
  for (int i = 'a'; i <= 'z'; i++) st->ctype[i] |= CT_ALPHA;
  for (int i = 'A'; i <= 'Z'; i++) st->ctype[i] |= CT_ALPHA;
  for (int i = 160; i <= 255; i++) st->ctype[i] |= CT_ALPHA;
  for (int i = 0; i <= ' '; i++) st->ctype[i] = CT_WHITESPACE;
  st->ctype['/'] = CT_COMMENT;
  st->ctype['"'] = CT_QUOTE;
  st->ctype['\''] = CT_QUOTE;
  for (int i = '0'; i <= '9'; i++) st->ctype[i] |= CT_DIGIT;
  st->ctype['.'] |= CT_DIGIT;
  st->ctype['-'] |= CT_DIGIT;
  st->eolSignificant = 0;
  st->slashSlash = 0;
  st->slashStar = 0;
  st->lowerCase = 0;
  st->line = 1;
  st->peek = ST_NEED_CHAR;
  st->pushed = 0;
  st->sval = 0;
  st->nval = 0.0;
}

static void st_sync(int64_t o, jc_st *st, int32_t ttype) {
  char *base = (char *)(intptr_t)o;
  *(int32_t *)(base + 16) = ttype;
  *(int64_t *)(base + 24) = st->sval;
  int64_t bits = 0;
  memcpy(&bits, &st->nval, sizeof bits);
  *(int64_t *)(base + 32) = bits;
  *(int32_t *)(base + 40) = st->line;
}

static void st_set_line(int64_t o, jc_st *st) {
  *(int32_t *)((char *)(intptr_t)o + 40) = st->line;
}

static int32_t st_read(jc_st *st) {
  if (st->peek != ST_NEED_CHAR) {
    int32_t c = st->peek;
    st->peek = ST_NEED_CHAR;
    return c;
  }
  return jc_reader_read1(st->reader);
}

static void st_unget(jc_st *st, int32_t c) { st->peek = c; }

static void st_init_common(int64_t o) {
  jc_st *st = (jc_st *)GC_MALLOC(sizeof(jc_st));
  memset(st, 0, sizeof *st);
  st_default_syntax(st);
  *(jc_st **)((char *)(intptr_t)o + 8) = st;
  st_sync(o, st, TT_NOTHING);
}

void jc_st_init_reader(int64_t o, int64_t reader) {
  if (reader == 0) jc_throw_null();
  st_init_common(o);
  st_of(o)->reader = reader;
}

void jc_st_init_stream(int64_t o, int64_t stream) {
  if (stream == 0) jc_throw_null();
  st_init_common(o);
  jc_class *k = cls("java/io/InputStreamReader");
  int64_t r = (int64_t)(intptr_t)jc_alloc(k);
  jc_reader_wrap_stream(r, stream);
  st_of(o)->reader = r;
}

void jc_st_resetSyntax(int64_t o) {
  jc_st *st = st_of(o);
  for (int i = 0; i < 256; i++) st->ctype[i] = 0;
}

void jc_st_wordChars(int64_t o, int32_t low, int32_t hi) {
  jc_st *st = st_of(o);
  if (low < 0) low = 0;
  if (hi > 255) hi = 255;
  for (int i = low; i <= hi; i++) st->ctype[i] |= CT_ALPHA;
}

void jc_st_whitespaceChars(int64_t o, int32_t low, int32_t hi) {
  jc_st *st = st_of(o);
  if (low < 0) low = 0;
  if (hi > 255) hi = 255;
  for (int i = low; i <= hi; i++) st->ctype[i] = CT_WHITESPACE;
}

void jc_st_ordinaryChars(int64_t o, int32_t low, int32_t hi) {
  jc_st *st = st_of(o);
  if (low < 0) low = 0;
  if (hi > 255) hi = 255;
  for (int i = low; i <= hi; i++) st->ctype[i] = 0;
}

void jc_st_ordinaryChar(int64_t o, int32_t ch) {
  jc_st *st = st_of(o);
  if (ch >= 0 && ch < 256) st->ctype[ch] = 0;
}

void jc_st_commentChar(int64_t o, int32_t ch) {
  jc_st *st = st_of(o);
  if (ch >= 0 && ch < 256) st->ctype[ch] = CT_COMMENT;
}

void jc_st_quoteChar(int64_t o, int32_t ch) {
  jc_st *st = st_of(o);
  if (ch >= 0 && ch < 256) st->ctype[ch] = CT_QUOTE;
}

void jc_st_parseNumbers(int64_t o) {
  jc_st *st = st_of(o);
  for (int i = '0'; i <= '9'; i++) st->ctype[i] |= CT_DIGIT;
  st->ctype['.'] |= CT_DIGIT;
  st->ctype['-'] |= CT_DIGIT;
}

void jc_st_eolIsSignificant(int64_t o, int32_t flag) { st_of(o)->eolSignificant = flag != 0; }
void jc_st_slashStarComments(int64_t o, int32_t flag) { st_of(o)->slashStar = flag != 0; }
void jc_st_slashSlashComments(int64_t o, int32_t flag) { st_of(o)->slashSlash = flag != 0; }
void jc_st_lowerCaseMode(int64_t o, int32_t flag) { st_of(o)->lowerCase = flag != 0; }

static int64_t st_make_string(const uint16_t *buf, int32_t len) {
  int64_t s = jc_string_from_utf8("", 0);
  jc_string *js = (jc_string *)(intptr_t)s;
  js->length = len;
  js->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len > 0 ? len : 1));
  if (len > 0) memcpy(js->chars, buf, sizeof(uint16_t) * (size_t)len);
  js->hash = 0;
  return s;
}

static int32_t st_next(int64_t o, jc_st *st) {
  if (st->pushed) {
    st->pushed = 0;
    int32_t t = *(int32_t *)((char *)(intptr_t)o + 16);
    st_set_line(o, st);
    return t;
  }
  int32_t *ct = st->ctype;
  st->sval = 0;

  int32_t c = st->peek;
  st->peek = ST_NEED_CHAR;
  if (c < 0) c = ST_NEED_CHAR;
  if (c == ST_SKIP_LF) {
    c = st_read(st);
    if (c < 0) { st_sync(o, st, TT_EOF); return TT_EOF; }
    if (c == '\n') c = ST_NEED_CHAR;
  }
  if (c == ST_NEED_CHAR) {
    c = st_read(st);
    if (c < 0) { st_sync(o, st, TT_EOF); return TT_EOF; }
  }
  int32_t ttype = c;
  st->peek = ST_NEED_CHAR;
  int32_t ctype = c < 256 ? ct[c] : CT_ALPHA;

  while ((ctype & CT_WHITESPACE) != 0) {
    if (c == '\r') {
      st->line++;
      if (st->eolSignificant) {
        st->peek = ST_SKIP_LF;
        st_sync(o, st, TT_EOL);
        return TT_EOL;
      }
      c = st_read(st);
      if (c == '\n') c = st_read(st);
    } else {
      if (c == '\n') {
        st->line++;
        if (st->eolSignificant) {
          st_sync(o, st, TT_EOL);
          return TT_EOL;
        }
      }
      c = st_read(st);
    }
    if (c < 0) { st_sync(o, st, TT_EOF); return TT_EOF; }
    ctype = c < 256 ? ct[c] : CT_ALPHA;
  }

  if ((ctype & CT_DIGIT) != 0) {
    int32_t neg = 0;
    if (c == '-') {
      c = st_read(st);
      if (c != '.' && (c < '0' || c > '9')) {
        st->peek = c;
        ttype = '-';
        st_sync(o, st, ttype);
        return ttype;
      }
      neg = 1;
    }
    double v = 0;
    int32_t decexp = 0;
    int32_t seendot = 0;
    for (;;) {
      if (c == '.' && seendot == 0) seendot = 1;
      else if (c >= '0' && c <= '9') {
        v = v * 10 + (c - '0');
        decexp += seendot;
      } else break;
      c = st_read(st);
    }
    st->peek = c;
    if (decexp != 0) {
      double denom = 10;
      decexp--;
      while (decexp > 0) {
        denom *= 10;
        decexp--;
      }
      v = v / denom;
    }
    st->nval = neg ? -v : v;
    st_sync(o, st, TT_NUMBER);
    return TT_NUMBER;
  }

  if ((ctype & CT_ALPHA) != 0) {
    uint16_t *buf = (uint16_t *)malloc(sizeof(uint16_t) * 64);
    int32_t cap = 64, i = 0;
    do {
      if (i >= cap) {
        cap *= 2;
        buf = (uint16_t *)realloc(buf, sizeof(uint16_t) * (size_t)cap);
      }
      buf[i++] = (uint16_t)c;
      c = st_read(st);
      ctype = c < 0 ? CT_WHITESPACE : c < 256 ? ct[c] : CT_ALPHA;
    } while ((ctype & (CT_ALPHA | CT_DIGIT)) != 0);
    st->peek = c;
    if (st->lowerCase) {
      for (int32_t k = 0; k < i; k++) {
        if (buf[k] >= 'A' && buf[k] <= 'Z') buf[k] = (uint16_t)(buf[k] - 'A' + 'a');
      }
    }
    st->sval = st_make_string(buf, i);
    free(buf);
    st_sync(o, st, TT_WORD);
    return TT_WORD;
  }

  if ((ctype & CT_QUOTE) != 0) {
    ttype = c;
    uint16_t *buf = (uint16_t *)malloc(sizeof(uint16_t) * 64);
    int32_t cap = 64, i = 0;
    int32_t d = st_read(st);
    while (d >= 0 && d != ttype && d != '\n' && d != '\r') {
      if (d == '\\') {
        c = st_read(st);
        int32_t first = c;
        if (c >= '0' && c <= '7') {
          c = c - '0';
          int32_t c2 = st_read(st);
          if (c2 >= '0' && c2 <= '7') {
            c = (c << 3) + (c2 - '0');
            c2 = st_read(st);
            if (c2 >= '0' && c2 <= '7' && first <= '3') {
              c = (c << 3) + (c2 - '0');
              d = st_read(st);
            } else d = c2;
          } else d = c2;
        } else {
          switch (c) {
            case 'a': c = 7; break;
            case 'b': c = '\b'; break;
            case 'f': c = 12; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'v': c = 11; break;
            default: break;
          }
          d = st_read(st);
        }
      } else {
        c = d;
        d = st_read(st);
      }
      if (i >= cap) {
        cap *= 2;
        buf = (uint16_t *)realloc(buf, sizeof(uint16_t) * (size_t)cap);
      }
      buf[i++] = (uint16_t)c;
    }
    if (d != ttype) st->peek = d;
    st->sval = st_make_string(buf, i);
    free(buf);
    st_sync(o, st, ttype);
    return ttype;
  }

  if (c == '/' && (st->slashSlash || st->slashStar)) {
    c = st_read(st);
    if (c == '*' && st->slashStar) {
      int32_t prevc = 0;
      while ((c = st_read(st)) != '/' || prevc != '*') {
        if (c == '\r') {
          st->line++;
          c = st_read(st);
          if (c == '\n') c = st_read(st);
        } else if (c == '\n') {
          st->line++;
          c = st_read(st);
        }
        if (c < 0) { st_sync(o, st, TT_EOF); return TT_EOF; }
        prevc = c;
      }
      return st_next(o, st);
    } else if (c == '/' && st->slashSlash) {
      while ((c = st_read(st)) != '\n' && c != '\r' && c >= 0) {}
      st->peek = c;
      return st_next(o, st);
    } else {
      if ((ct['/'] & CT_COMMENT) != 0) {
        while ((c = st_read(st)) != '\n' && c != '\r' && c >= 0) {}
        st->peek = c;
        return st_next(o, st);
      } else {
        st->peek = c;
        st_sync(o, st, '/');
        return '/';
      }
    }
  }

  if ((ctype & CT_COMMENT) != 0) {
    while ((c = st_read(st)) != '\n' && c != '\r' && c >= 0) {}
    st->peek = c;
    return st_next(o, st);
  }

  ttype = c;
  st_sync(o, st, ttype);
  return ttype;
}

int32_t jc_st_nextToken(int64_t o) {
  return st_next(o, st_of(o));
}

void jc_st_pushBack(int64_t o) {
  jc_st *st = st_of(o);
  int32_t ttype = *(int32_t *)((char *)(intptr_t)o + 16);
  if (ttype != TT_NOTHING) st->pushed = 1;
}

int32_t jc_st_lineno(int64_t o) {
  jc_st *st = st_of(o);
  st_set_line(o, st);
  return st->line;
}

int64_t jc_st_toString(int64_t o) {
  jc_st *st = st_of(o);
  char *base = (char *)(intptr_t)o;
  int32_t ttype = *(int32_t *)(base + 16);
  int64_t sval = *(int64_t *)(base + 24);
  char buf[512];
  if (ttype == TT_NOTHING) {
    snprintf(buf, sizeof buf, "Token[NOTHING], line %d", st->line);
  } else if (ttype == TT_EOF) {
    snprintf(buf, sizeof buf, "Token[EOF], line %d", st->line);
  } else if (ttype == TT_EOL) {
    snprintf(buf, sizeof buf, "Token[EOL], line %d", st->line);
  } else if (ttype == TT_NUMBER) {
    char nb[64];
    int64_t bits = 0;
    memcpy(&bits, &st->nval, sizeof bits);
    int64_t ds = jc_double_to_string(bits);
    int32_t p = 0;
    if (ds != 0) {
      jc_string *js = (jc_string *)(intptr_t)ds;
      for (int32_t i = 0; i < js->length && p < (int32_t)sizeof(nb) - 1; i++) {
        nb[p++] = js->chars[i] < 128 ? (char)js->chars[i] : '?';
      }
    }
    nb[p] = '\0';
    snprintf(buf, sizeof buf, "Token[n=%s], line %d", nb, st->line);
  } else if (ttype == TT_WORD || (ttype >= 0 && ttype < 256 && (st->ctype[ttype] & CT_QUOTE))) {
    const char *sv = "null";
    if (sval != 0) {
      static char tmp[512];
      jc_class *k = jc_class_of(sval);
      if (k != NULL && strcmp(k->name, "java/lang/String") == 0) {
        jc_string *s = (jc_string *)(intptr_t)sval;
        int32_t n = s->length < 200 ? s->length : 200;
        int32_t p = 0;
        for (int32_t i = 0; i < n && p < (int32_t)sizeof(tmp) - 2; i++) {
          uint32_t ch = s->chars[i];
          tmp[p++] = ch < 128 ? (char)ch : '?';
        }
        tmp[p] = '\0';
        sv = tmp;
      }
    }
    snprintf(buf, sizeof buf, "Token[%s], line %d", sv, st->line);
  } else {
    snprintf(buf, sizeof buf, "Token[%c], line %d", (char)ttype, st->line);
  }
  return str_cstr(buf);
}

/* --------------------------------------------------------------- Console */

typedef struct jc_console {
  int64_t reader;
  int64_t writer;
} jc_console;

static jc_console *console_of(int64_t o) {
  if (o == 0) jc_throw_null();
  jc_console *c = *(jc_console **)((char *)(intptr_t)o + 8);
  if (c == NULL) {
    c = (jc_console *)GC_MALLOC(sizeof(jc_console));
    *(jc_console **)((char *)(intptr_t)o + 8) = c;
  }
  return c;
}

static int32_t stdout_is_tty(void) {
#ifdef _WIN32
  return _isatty(_fileno(stdin)) && _isatty(_fileno(stdout));
#else
  return isatty(fileno(stdin)) && isatty(fileno(stdout));
#endif
}

int64_t jc_system_console(void) {
  static int64_t console;
  if (!stdout_is_tty()) return 0;
  if (console == 0) {
    jc_class *k = cls("java/io/Console");
    console = (int64_t)(intptr_t)jc_alloc(k);
    jc_console *c = (jc_console *)GC_MALLOC(sizeof(jc_console));
    *(jc_console **)((char *)(intptr_t)console + 8) = c;
  }
  return console;
}

static int64_t console_writer_obj(int64_t o) {
  jc_console *c = console_of(o);
  if (c->writer == 0) {
    jc_class *k = cls("java/io/PrintWriter");
    c->writer = (int64_t)(intptr_t)jc_alloc(k);
    jc_writer_stream_init_flush(c->writer, jc_system_out(), 1);
  }
  return c->writer;
}

static int64_t console_reader_obj(int64_t o) {
  jc_console *c = console_of(o);
  if (c->reader == 0) {
    jc_class *k = cls("java/io/InputStreamReader");
    c->reader = (int64_t)(intptr_t)jc_alloc(k);
    jc_reader_wrap_stream(c->reader, jc_system_in());
  }
  return c->reader;
}

int64_t jc_console_writer(int64_t o) { return console_writer_obj(o); }
int64_t jc_console_reader(int64_t o) { return console_reader_obj(o); }

static int64_t console_prompt(int64_t o, int64_t fmt, int64_t args) {
  int64_t text = jc_format(fmt, args);
  int64_t w = console_writer_obj(o);
  jc_writer_write_str(w, text);
  jc_writer_flush(w);
  return text;
}

int64_t jc_console_format(int64_t o, int64_t fmt, int64_t args) {
  int64_t text = jc_format(fmt, args);
  int64_t w = console_writer_obj(o);
  jc_writer_write_str(w, text);
  return o;
}

int64_t jc_console_printf(int64_t o, int64_t fmt, int64_t args) {
  int64_t text = jc_format(fmt, args);
  int64_t w = console_writer_obj(o);
  jc_writer_write_str(w, text);
  return o;
}

int64_t jc_console_readLine(int64_t o) {
  return jc_reader_readLine(console_reader_obj(o));
}

int64_t jc_console_readLine_prompt(int64_t o, int64_t fmt, int64_t args) {
  console_prompt(o, fmt, args);
  return jc_console_readLine(o);
}

static int64_t password_result(int64_t s) {
  if (s == 0) return 0;
  jc_string *str = (jc_string *)(intptr_t)s;
  jc_array *a = (jc_array *)jc_newarray(cls("[C"), str->length, 2);
  if (str->length > 0) memcpy(a->data, str->chars, sizeof(uint16_t) * (size_t)str->length);
  return (int64_t)(intptr_t)a;
}

int64_t jc_console_readPassword(int64_t o) {
  int64_t s = jc_console_readLine(o);
  int64_t w = console_writer_obj(o);
  jc_writer_write_char(w, '\n');
  jc_writer_flush(w);
  return password_result(s);
}

int64_t jc_console_readPassword_prompt(int64_t o, int64_t fmt, int64_t args) {
  console_prompt(o, fmt, args);
  return jc_console_readPassword(o);
}

void jc_console_flush(int64_t o) {
  int64_t w = console_writer_obj(o);
  jc_writer_flush(w);
}

int64_t jc_console_charset(int64_t o) {
  (void)o;
  return jc_charset(0);
}

int64_t jc_ps_charset(int64_t o) {
  (void)o;
  return jc_charset(0);
}
