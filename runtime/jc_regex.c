/* Small backtracking-free recursive regex engine over UTF-16, enough for the
   java.util.regex surface used by libraries (groups, classes, quantifiers,
   alternation, anchors, case-insensitive flag). */
#include "jc.h"
#include "jc_regex.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { N_CHAR = 1, N_ANY, N_CLASS, N_SEQ, N_ALT, N_STAR, N_GROUP, N_BOL, N_EOL };

typedef struct ReRange {
  uint32_t lo, hi;
  struct ReRange *next;
} ReRange;

typedef struct ReNode {
  int type;
  uint32_t ch;
  ReRange *ranges;
  int neg;
  struct ReNode *a, *b;
  int min, max;
} ReNode;

typedef struct {
  const uint16_t *p;
  int n;
  int i;
  int flags;
  int error;
} Parser;

typedef struct {
  ReNode *root;
  uint16_t *src;
  int len;
  int flags;
} JcPattern;

typedef struct {
  JcPattern *pat;
  uint16_t *text;
  int len;
  int lastStart;
  int lastEnd;
  int found;
  int next;
} JcMatcher;

static ReNode *node(int type) {
  ReNode *n = (ReNode *)GC_MALLOC(sizeof(ReNode));
  n->type = type;
  n->min = 1;
  n->max = 1;
  return n;
}

/* ---------------------------------------------------------------- parser */

static int peek(Parser *ps) { return ps->i < ps->n ? ps->p[ps->i] : -1; }
static int take(Parser *ps) { return ps->i < ps->n ? ps->p[ps->i++] : -1; }

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static ReNode *parseAlt(Parser *ps);

static void addRange(ReNode *cls, uint32_t lo, uint32_t hi) {
  ReRange *r = (ReRange *)GC_MALLOC(sizeof(ReRange));
  r->lo = lo;
  r->hi = hi;
  r->next = cls->ranges;
  cls->ranges = r;
}

static int parseEscape(Parser *ps, uint32_t *out) {
  int c = take(ps);
  switch (c) {
    case 'd': case 'D': case 'w': case 'W': case 's': case 'S': return -1;
    case 'n': *out = '\n'; return 0;
    case 'r': *out = '\r'; return 0;
    case 't': *out = '\t'; return 0;
    case 'f': *out = '\f'; return 0;
    case 'e': *out = 27; return 0;
    case 'a': *out = 7; return 0;
    case 'x': {
      int v = 0, k = 0;
      while (k < 2) {
        int h = hexval(peek(ps));
        if (h < 0) break;
        v = v * 16 + h;
        take(ps);
        k++;
      }
      *out = (uint32_t)v;
      return 0;
    }
    case 'u': {
      int v = 0;
      for (int k = 0; k < 4; k++) {
        int h = hexval(peek(ps));
        if (h < 0) break;
        v = v * 16 + h;
        take(ps);
      }
      *out = (uint32_t)v;
      return 0;
    }
    default:
      *out = (uint32_t)c;
      return 0;
  }
}

static ReNode *classEscape(int c) {
  ReNode *cls = node(N_CLASS);
  switch (c) {
    case 'd': addRange(cls, '0', '9'); break;
    case 'D': addRange(cls, 0, '0' - 1); addRange(cls, '9' + 1, 0xFFFF); break;
    case 'w':
      addRange(cls, 'a', 'z'); addRange(cls, 'A', 'Z'); addRange(cls, '0', '9');
      addRange(cls, '_', '_');
      break;
    case 'W':
      addRange(cls, 0, '0' - 1); addRange(cls, '9' + 1, 'A' - 1);
      addRange(cls, 'Z' + 1, '_' - 1); addRange(cls, 'z' + 1, 0xFFFF);
      break;
    case 's':
      addRange(cls, ' ', ' '); addRange(cls, '\t', '\t'); addRange(cls, '\n', '\n');
      addRange(cls, 0x0B, 0x0C); addRange(cls, '\r', '\r');
      break;
    case 'S': cls->neg = 1; {
      addRange(cls, ' ', ' '); addRange(cls, '\t', '\t'); addRange(cls, '\n', '\n');
      addRange(cls, 0x0B, 0x0C); addRange(cls, '\r', '\r');
      break;
    }
  }
  return cls;
}

static ReNode *parseAtom(Parser *ps) {
  int c = peek(ps);
  if (c == -1 || c == ')' || c == '|') return NULL;
  take(ps);
  switch (c) {
    case '(': {
      if (peek(ps) == '?' && ps->i + 1 < ps->n && ps->p[ps->i + 1] == ':') {
        ps->i += 2;
      } else if (peek(ps) == '?') {
        /* inline flags like (?i) are ignored */
        ps->i++;
        while (peek(ps) == 'i' || peek(ps) == 'm' || peek(ps) == 's' || peek(ps) == 'u' ||
               peek(ps) == 'd' || peek(ps) == '-') {
          take(ps);
        }
        if (peek(ps) == ')') {
          take(ps);
          return node(N_SEQ);
        }
        if (peek(ps) == ':') take(ps);
      }
      ReNode *inner = parseAlt(ps);
      if (peek(ps) == ')') take(ps);
      ReNode *g = node(N_GROUP);
      g->a = inner;
      return g;
    }
    case '[': {
      ReNode *cls = node(N_CLASS);
      if (peek(ps) == '^') {
        take(ps);
        cls->neg = 1;
      }
      while (peek(ps) != -1 && peek(ps) != ']') {
        uint32_t lo;
        if (peek(ps) == '\\') {
          take(ps);
          int e = peek(ps);
          if (e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' || e == 'S') {
            take(ps);
            ReNode *sub = classEscape(e);
            for (ReRange *r = sub->ranges; r; r = r->next) addRange(cls, r->lo, r->hi);
            continue;
          }
          if (parseEscape(ps, &lo) != 0) continue;
        } else {
          lo = (uint32_t)take(ps);
        }
        if (peek(ps) == '-' && ps->i + 1 < ps->n && ps->p[ps->i + 1] != ']') {
          take(ps);
          uint32_t hi;
          if (peek(ps) == '\\') {
            take(ps);
            if (parseEscape(ps, &hi) != 0) hi = lo;
          } else {
            hi = (uint32_t)take(ps);
          }
          addRange(cls, lo, hi);
        } else {
          addRange(cls, lo, lo);
        }
      }
      if (peek(ps) == ']') take(ps);
      return cls;
    }
    case '.':
      return node(N_ANY);
    case '^':
      return node(N_BOL);
    case '$':
      return node(N_EOL);
    case '\\': {
      int e = peek(ps);
      if (e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' || e == 'S') {
        take(ps);
        return classEscape(e);
      }
      uint32_t v = 0;
      if (parseEscape(ps, &v) != 0) return NULL;
      ReNode *n = node(N_CHAR);
      n->ch = v;
      return n;
    }
    default: {
      ReNode *n = node(N_CHAR);
      n->ch = (uint32_t)c;
      return n;
    }
  }
}

static ReNode *parseRepeat(Parser *ps) {
  ReNode *a = parseAtom(ps);
  if (!a) return NULL;
  for (;;) {
    int c = peek(ps);
    int min = 1, max = 1;
    if (c == '*') {
      take(ps);
      min = 0;
      max = -1;
    } else if (c == '+') {
      take(ps);
      min = 1;
      max = -1;
    } else if (c == '?') {
      take(ps);
      min = 0;
      max = 1;
    } else if (c == '{') {
      int save = ps->i;
      take(ps);
      int n1 = 0, ok = 0;
      while (peek(ps) >= '0' && peek(ps) <= '9') {
        n1 = n1 * 10 + (take(ps) - '0');
        ok = 1;
      }
      if (!ok || (peek(ps) != ',' && peek(ps) != '}')) {
        ps->i = save;
        break;
      }
      min = n1;
      max = n1;
      if (peek(ps) == ',') {
        take(ps);
        if (peek(ps) == '}') {
          max = -1;
        } else {
          int n2 = 0;
          while (peek(ps) >= '0' && peek(ps) <= '9') n2 = n2 * 10 + (take(ps) - '0');
          max = n2;
        }
      }
      if (peek(ps) != '}') {
        ps->i = save;
        break;
      }
      take(ps);
    } else {
      break;
    }
    ReNode *s = node(N_STAR);
    s->a = a;
    s->min = min;
    s->max = max;
    a = s;
    if (peek(ps) == '?') take(ps); /* lazy modifier: treated as greedy */
  }
  return a;
}

static ReNode *parseSeq(Parser *ps) {
  ReNode *left = NULL;
  while (peek(ps) != -1 && peek(ps) != '|' && peek(ps) != ')') {
    ReNode *r = parseRepeat(ps);
    if (!r) break;
    if (!left) {
      left = r;
    } else {
      ReNode *s = node(N_SEQ);
      s->a = left;
      s->b = r;
      left = s;
    }
  }
  return left ? left : node(N_SEQ);
}

static ReNode *parseAlt(Parser *ps) {
  ReNode *left = parseSeq(ps);
  while (peek(ps) == '|') {
    take(ps);
    ReNode *right = parseSeq(ps);
    ReNode *a = node(N_ALT);
    a->a = left;
    a->b = right;
    left = a;
  }
  return left;
}

/* ---------------------------------------------------------------- match */

typedef struct End {
  int pos;
  struct End *next;
} End;

typedef struct {
  const uint16_t *s;
  int len;
  int flags;
} Mctx;

static End *matchNode(Mctx *c, ReNode *n, int pos);

static End *cons(int pos, End *next) {
  End *e = (End *)GC_MALLOC(sizeof(End));
  e->pos = pos;
  e->next = next;
  return e;
}

static int classHas(ReNode *cls, uint32_t ch) {
  for (ReRange *r = cls->ranges; r; r = r->next) {
    if (ch >= r->lo && ch <= r->hi) return cls->neg ? 0 : 1;
  }
  return cls->neg ? 1 : 0;
}

static uint32_t lowerCh(uint32_t c) {
  if (c >= 'A' && c <= 'Z') return c + 32;
  if (c < 128) return c;
  return c;
}

static End *matchStar(Mctx *c, ReNode *n, int pos) {
  int cap = c->len + 2;
  int *frontier = (int *)GC_MALLOC(sizeof(int) * (size_t)cap);
  int *next = (int *)GC_MALLOC(sizeof(int) * (size_t)cap);
  unsigned char *seen = (unsigned char *)GC_MALLOC((size_t)cap);
  /* ends are collected shortest-first, then reversed so greedy quantifiers
   * try the longest repetition first, matching java.util.regex. */
  int *res = NULL;
  int rn = 0, rcap = 0;
  int fn = 1;
  frontier[0] = pos;
  int count = 0;
  while (fn > 0) {
    if (count >= n->min) {
      for (int i = 0; i < fn; i++) {
        if (rn == rcap) {
          rcap = rcap ? rcap * 2 : 16;
          int *grown = (int *)GC_MALLOC(sizeof(int) * (size_t)rcap);
          if (res != NULL) memcpy(grown, res, sizeof(int) * (size_t)rn);
          res = grown;
        }
        res[rn++] = frontier[i];
      }
    }
    if (n->max >= 0 && count >= n->max) break;
    int nn = 0;
    memset(seen, 0, (size_t)cap);
    for (int i = 0; i < fn; i++) {
      for (End *e = matchNode(c, n->a, frontier[i]); e; e = e->next) {
        if (e->pos >= 0 && e->pos <= c->len && !seen[e->pos]) {
          seen[e->pos] = 1;
          next[nn++] = e->pos;
        }
      }
    }
    if (nn == 0) break;
    int *t = frontier;
    frontier = next;
    next = t;
    fn = nn;
    count++;
  }
  End *out = NULL;
  for (int i = 0; i < rn; i++) out = cons(res[i], out);
  return out;
}

static End *matchNode(Mctx *c, ReNode *n, int pos) {
  if (!n) return cons(pos, NULL);
  switch (n->type) {
    case N_SEQ: {
      End *out = NULL;
      End **tail = &out;
      unsigned char *seen = (unsigned char *)GC_MALLOC((size_t)c->len + 2);
      for (End *e = matchNode(c, n->a, pos); e; e = e->next) {
        for (End *f = matchNode(c, n->b, e->pos); f; f = f->next) {
          if (f->pos < 0 || f->pos > c->len || seen[f->pos]) continue;
          seen[f->pos] = 1;
          *tail = cons(f->pos, NULL);
          tail = &(*tail)->next;
        }
      }
      return out;
    }
    case N_ALT: {
      End *a = matchNode(c, n->a, pos);
      End *b = matchNode(c, n->b, pos);
      if (!a) return b;
      End *t = a;
      while (t->next) t = t->next;
      t->next = b;
      return a;
    }
    case N_GROUP:
      return matchNode(c, n->a, pos);
    case N_STAR:
      return matchStar(c, n, pos);
    case N_CHAR: {
      if (pos >= c->len) return NULL;
      uint32_t ch = c->s[pos];
      if (c->flags & 2) {
        if (lowerCh(ch) != lowerCh(n->ch)) return NULL;
      } else if (ch != n->ch) {
        return NULL;
      }
      return cons(pos + 1, NULL);
    }
    case N_ANY:
      if (pos >= c->len) return NULL;
      if (c->s[pos] == '\n' || c->s[pos] == '\r') return NULL;
      return cons(pos + 1, NULL);
    case N_CLASS: {
      if (pos >= c->len) return NULL;
      uint32_t ch = c->s[pos];
      int hit = classHas(n, ch);
      if (!hit && (c->flags & 2)) hit = classHas(n, lowerCh(ch)) || classHas(n, ch - 32);
      return hit ? cons(pos + 1, NULL) : NULL;
    }
    case N_BOL:
      return (pos == 0 || c->s[pos - 1] == '\n') ? cons(pos, NULL) : NULL;
    case N_EOL:
      return (pos == c->len || c->s[pos] == '\n') ? cons(pos, NULL) : NULL;
  }
  return NULL;
}

/* ---------------------------------------------------------------- objects */

static JcPattern *pattern_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(JcPattern **)((char *)(intptr_t)o + 8);
}

static JcMatcher *matcher_of(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(JcMatcher **)((char *)(intptr_t)o + 8);
}

static void seq_text(int64_t seq, uint16_t **out, int *len) {
  if (seq == 0) jc_throw_null();
  jc_object *obj = (jc_object *)(intptr_t)seq;
  if (strcmp(obj->klass->name, "java/lang/String") == 0) {
    jc_string *s = (jc_string *)(intptr_t)seq;
    *out = s->chars;
    *len = s->length;
    return;
  }
  if (strcmp(obj->klass->name, "java/lang/StringBuilder") == 0) {
    jc_sb *sb = (jc_sb *)(intptr_t)seq;
    *out = sb->data;
    *len = sb->len;
    return;
  }
  *out = NULL;
  *len = 0;
}

int64_t jc_pattern_compile_flags(int64_t pat, int32_t flags) {
  uint16_t *src;
  int len;
  seq_text(pat, &src, &len);
  if (!src) {
    jc_string *s = (jc_string *)(intptr_t)pat;
    src = s->chars;
    len = s->length;
  }
  Parser ps = {src, len, 0, flags, 0};
  JcPattern *p = (JcPattern *)GC_MALLOC(sizeof(JcPattern));
  p->root = parseAlt(&ps);
  p->src = src;
  p->len = len;
  p->flags = flags;
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/regex/Pattern"));
  *(JcPattern **)((char *)o + 8) = p;
  return (int64_t)(intptr_t)o;
}

int64_t jc_pattern_compile(int64_t pat) { return jc_pattern_compile_flags(pat, 0); }

int64_t jc_pattern_matcher(int64_t pat, int64_t seq) {
  JcPattern *p = pattern_of(pat);
  uint16_t *text;
  int len;
  seq_text(seq, &text, &len);
  jc_object *o = (jc_object *)jc_alloc(jc_class_for_name("java/util/regex/Matcher"));
  JcMatcher *m = (JcMatcher *)GC_MALLOC(sizeof(JcMatcher));
  m->pat = p;
  m->text = text;
  m->len = len;
  m->lastStart = 0;
  m->lastEnd = 0;
  m->found = 0;
  m->next = 0;
  *(JcMatcher **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

static int64_t str_from_utf16(const uint16_t *src, int len) {
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = jc_class_for_name("java/lang/String");
  s->length = len;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len) memcpy(s->chars, src, sizeof(uint16_t) * (size_t)len);
  s->chars[len] = 0;
  return (int64_t)(intptr_t)s;
}

int64_t jc_pattern_source(int64_t pat) {
  JcPattern *p = pattern_of(pat);
  return str_from_utf16(p->src, p->len);
}

static int run_from(JcMatcher *m, int start, int full, int *outEnd) {
  Mctx c = {m->text, m->len, m->pat->flags};
  for (End *e = matchNode(&c, m->pat->root, start); e; e = e->next) {
    if (!full || e->pos == m->len) {
      *outEnd = e->pos;
      return 1;
    }
  }
  return 0;
}

int32_t jc_matcher_matches(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  int end;
  if (run_from(m, 0, 1, &end)) {
    m->found = 1;
    m->lastStart = 0;
    m->lastEnd = end;
    m->next = end;
    return 1;
  }
  m->found = 0;
  return 0;
}

int32_t jc_matcher_lookingAt(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  int end;
  if (run_from(m, 0, 0, &end)) {
    m->found = 1;
    m->lastStart = 0;
    m->lastEnd = end;
    m->next = end;
    return 1;
  }
  m->found = 0;
  return 0;
}

int32_t jc_matcher_find_from(int64_t mo, int32_t from) {
  JcMatcher *m = matcher_of(mo);
  int end;
  if (from < 0) from = 0;
  for (int i = from; i <= m->len; i++) {
    if (run_from(m, i, 0, &end)) {
      m->found = 1;
      m->lastStart = i;
      m->lastEnd = end;
      m->next = end > i ? end : i + 1;
      return 1;
    }
  }
  m->found = 0;
  m->next = m->len + 1;
  return 0;
}

int32_t jc_matcher_find(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  return jc_matcher_find_from(mo, m->next);
}

int64_t jc_matcher_group(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  if (!m->found) return 0;
  return str_from_utf16(m->text + m->lastStart, m->lastEnd - m->lastStart);
}

int32_t jc_matcher_start(int64_t mo) { return matcher_of(mo)->lastStart; }
int32_t jc_matcher_end(int64_t mo) { return matcher_of(mo)->lastEnd; }

static int64_t replace_with(int64_t mo, int64_t replObj, int all) {
  JcMatcher *m = matcher_of(mo);
  uint16_t *rep;
  int replen;
  seq_text(replObj, &rep, &replen);
  int64_t out = jc_sb_new();
  int last = 0;
  while (jc_matcher_find_from(mo, last)) {
    for (int i = last; i < m->lastStart; i++) jc_sb_append_char(out, m->text[i]);
    for (int i = 0; i < replen; i++) jc_sb_append_char(out, rep[i]);
    last = m->lastEnd > m->lastStart ? m->lastEnd : m->lastStart + 1;
    if (!all) break;
  }
  for (int i = last; i < m->len; i++) jc_sb_append_char(out, m->text[i]);
  return jc_sb_to_string(out);
}

int64_t jc_matcher_replaceAll(int64_t mo, int64_t repl) { return replace_with(mo, repl, 1); }
int64_t jc_matcher_replaceFirst(int64_t mo, int64_t repl) { return replace_with(mo, repl, 0); }

int32_t jc_string_matches(int64_t s, int64_t pat) {
  int64_t p = jc_pattern_compile(pat);
  int64_t m = jc_pattern_matcher(p, s);
  return jc_matcher_matches(m);
}

int64_t jc_string_replaceAll(int64_t s, int64_t pat, int64_t repl) {
  int64_t p = jc_pattern_compile(pat);
  int64_t m = jc_pattern_matcher(p, s);
  return jc_matcher_replaceAll(m, repl);
}

int64_t jc_string_replaceFirst(int64_t s, int64_t pat, int64_t repl) {
  int64_t p = jc_pattern_compile(pat);
  int64_t m = jc_pattern_matcher(p, s);
  return jc_matcher_replaceFirst(m, repl);
}

int64_t jc_string_split(int64_t s, int64_t pat) {
  uint16_t *text;
  int len;
  seq_text(s, &text, &len);
  JcPattern *p = pattern_of(jc_pattern_compile(pat));
  Mctx c = {text, len, p->flags};
  int64_t parts[512];
  int n = 0;
  int last = 0;
  int i = 0;
  while (i <= len && n < 511) {
    int found = -1, end = -1;
    for (; i <= len; i++) {
      for (End *e = matchNode(&c, p->root, i); e; e = e->next) {
        found = i;
        end = e->pos;
        break;
      }
      if (found >= 0) break;
    }
    if (found < 0) break;
    parts[n++] = str_from_utf16(text + last, found - last);
    last = end > found ? end : found + 1;
    i = last;
  }
  parts[n++] = str_from_utf16(text + last, len - last);
  while (n > 0 && ((jc_string *)(intptr_t)parts[n - 1])->length == 0) n--;
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/String;"), n, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int k = 0; k < n; k++) slots[k] = parts[k];
  return (int64_t)(intptr_t)a;
}
