/* Native java.xml stack: DOM/SAX/StAX parsers, XPath, XSLT, schema
   validation and XML digital signatures (HMAC/SHA). */
#include "jc.h"
#include "jc_crypto_internal.h"
#include "jc_xml_ops.h"
#include "jc_xml_constants.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- helpers */

typedef struct { char *p; int len, cap; } XBuf;

static void buf_init(XBuf *b) { b->p = NULL; b->len = 0; b->cap = 0; }
static void buf_reserve(XBuf *b, int extra) {
  if (b->len + extra + 1 <= b->cap) return;
  int cap = b->cap ? b->cap : 64;
  while (cap < b->len + extra + 1) cap *= 2;
  char *np = (char *)GC_MALLOC((size_t)cap);
  if (b->p && b->len) memcpy(np, b->p, (size_t)b->len);
  b->p = np; b->cap = cap;
}
static void buf_putn(XBuf *b, const char *s, int n) {
  if (n <= 0) return;
  buf_reserve(b, n);
  memcpy(b->p + b->len, s, (size_t)n);
  b->len += n; b->p[b->len] = 0;
}
static void buf_put(XBuf *b, const char *s) { if (s) buf_putn(b, s, (int)strlen(s)); }
static void buf_putc(XBuf *b, char c) { buf_reserve(b, 1); b->p[b->len++] = c; b->p[b->len] = 0; }
static char *buf_str(XBuf *b) { if (!b->p) return ""; return b->p; }

static void *xstate(int64_t o) {
  if (o == 0) jc_throw_null();
  return *(void **)((char *)(intptr_t)o + 8);
}
static void xsetstate(int64_t o, void *p) {
  if (o == 0) jc_throw_null();
  *(void **)((char *)(intptr_t)o + 8) = p;
}
static char *xstrdup(const char *s, int n) {
  char *r = (char *)GC_MALLOC((size_t)n + 1);
  if (n > 0 && s) memcpy(r, s, (size_t)n);
  r[n] = 0;
  return r;
}
static char *xdup(const char *s) { return s ? xstrdup(s, (int)strlen(s)) : NULL; }
static char *to_utf8(const uint16_t *s, int n) {
  XBuf b; buf_init(&b);
  for (int i = 0; i < n; i++) {
    uint32_t c = s[i];
    if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
      c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
    }
    if (c < 0x80) buf_putc(&b, (char)c);
    else if (c < 0x800) { buf_putc(&b, (char)(0xC0 | (c >> 6))); buf_putc(&b, (char)(0x80 | (c & 0x3F))); }
    else if (c < 0x10000) { buf_putc(&b, (char)(0xE0 | (c >> 12))); buf_putc(&b, (char)(0x80 | ((c >> 6) & 0x3F))); buf_putc(&b, (char)(0x80 | (c & 0x3F))); }
    else { buf_putc(&b, (char)(0xF0 | (c >> 18))); buf_putc(&b, (char)(0x80 | ((c >> 12) & 0x3F))); buf_putc(&b, (char)(0x80 | ((c >> 6) & 0x3F))); buf_putc(&b, (char)(0x80 | (c & 0x3F))); }
  }
  return buf_str(&b);
}
static char *jstr_c(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  return to_utf8(str->chars, str->length);
}
static int64_t S(const char *s) {
  if (!s) return 0;
  return jc_string_from_utf8(s, (int)strlen(s));
}
static int streq(const char *a, const char *b) { if (!a || !b) return a == b; return strcmp(a, b) == 0; }

static void xml_throw(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}
static void throw_iae(const char *msg) { xml_throw("java/lang/IllegalArgumentException", msg); }
static void throw_ise(const char *msg) { xml_throw("java/lang/IllegalStateException", msg); }

typedef struct { int line, col; char *publicId, *systemId; } XLoc;
#define X_EXC_LOC_OFF 40
static void set_exc_loc(int64_t exc, int line, int col, const char *pub, const char *sys) {
  XLoc *l = (XLoc *)GC_MALLOC(sizeof(XLoc));
  l->line = line; l->col = col; l->publicId = xdup(pub); l->systemId = xdup(sys);
  *(XLoc **)((char *)(intptr_t)exc + X_EXC_LOC_OFF) = l;
}
static XLoc *get_exc_loc(int64_t exc) {
  if (exc == 0) return NULL;
  return *(XLoc **)((char *)(intptr_t)exc + X_EXC_LOC_OFF);
}
static void emit_parse_event_locator(int64_t state, int line, int col, const char *sys);

static void throw_parse_exc(int line, int col, const char *msg) {
  jc_class *k = jc_class_for_name("org/xml/sax/SAXParseException");
  if (!k) k = jc_class_for_name("org/xml/sax/SAXException");
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  jc_throwable_init(obj, S(msg));
  set_exc_loc(obj, line, col, NULL, NULL);
  jc_throw(obj);
}
static void throw_parse_exc_eh(int64_t eh, int line, int col, const char *msg) {
  jc_class *k = jc_class_for_name("org/xml/sax/SAXParseException");
  if (!k) k = jc_class_for_name("org/xml/sax/SAXException");
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
  jc_throwable_init(obj, S(msg));
  set_exc_loc(obj, line, col, NULL, NULL);
  if (eh) {
    jc_class *iface = jc_class_for_name("org/xml/sax/ErrorHandler");
    void *fn = jc_itab_lookup_opt(jc_class_of(eh), iface, "fatalError", "(Lorg/xml/sax/SAXParseException;)V");
    if (fn) ((void (*)(int64_t, int64_t))fn)(eh, obj);
  }
  jc_throw(obj);
}

/* ---------------------------------------------------------------- XML tree */

enum {
  XN_ELEMENT = 1, XN_ATTR = 2, XN_TEXT = 3, XN_CDATA = 4, XN_PI = 7,
  XN_COMMENT = 8, XN_DOCUMENT = 9, XN_DOCTYPE = 10, XN_FRAGMENT = 11
};

typedef struct XNode XNode;
struct XNode {
  int type;
  char *name, *prefix, *local, *uri, *value;
  XNode *parent, *doc;
  XNode **children; int nchild, ccap;
  XNode **attrs; int nattr, acap;
  char **segs; int nseg, capseg;
  int64_t jobj;
  int line, col;
  int specified, is_id;
  int64_t user_data;
};

typedef struct { XNode *doc; XNode *root; } XSchema;
static void validate_doc_with_schema(XSchema *schema, XNode *doc, int64_t eh);

static XNode *xnode_new(int type) {
  XNode *n = (XNode *)GC_MALLOC(sizeof(XNode));
  memset(n, 0, sizeof *n);
  n->type = type;
  return n;
}
static void xnode_add_child(XNode *p, XNode *c) {
  if (!p || !c) return;
  if (c->parent) {
    XNode *old = c->parent;
    for (int i = 0; i < old->nchild; i++) if (old->children[i] == c) {
      memmove(&old->children[i], &old->children[i + 1], sizeof(XNode *) * (size_t)(old->nchild - i - 1));
      old->nchild--; break;
    }
  }
  if (p->nchild == p->ccap) {
    int nc = p->ccap ? p->ccap * 2 : 4;
    XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
    if (p->nchild) memcpy(arr, p->children, sizeof(XNode *) * (size_t)p->nchild);
    p->children = arr; p->ccap = nc;
  }
  p->children[p->nchild++] = c;
  c->parent = p;
  c->doc = p->type == XN_DOCUMENT ? p : p->doc;
  if (c->doc && c->type == XN_ELEMENT) {
    for (int i = 0; i < c->nchild; i++) if (c->children[i]->doc == 0) c->children[i]->doc = c->doc;
  }
}
static void xnode_remove_child(XNode *p, XNode *c) {
  if (!p || !c) return;
  for (int i = 0; i < p->nchild; i++) if (p->children[i] == c) {
    memmove(&p->children[i], &p->children[i + 1], sizeof(XNode *) * (size_t)(p->nchild - i - 1));
    p->nchild--; c->parent = NULL; return;
  }
}
static XNode *xnode_attr(XNode *e, const char *name) {
  if (!e) return NULL;
  for (int i = 0; i < e->nattr; i++) if (streq(e->attrs[i]->name, name)) return e->attrs[i];
  return NULL;
}
static XNode *xnode_attr_ns(XNode *e, const char *uri, const char *local) {
  if (!e) return NULL;
  for (int i = 0; i < e->nattr; i++) {
    XNode *a = e->attrs[i];
    if (streq(a->local ? a->local : a->name, local) &&
        ((uri == NULL && (a->uri == NULL || !*a->uri)) || streq(a->uri ? a->uri : "", uri ? uri : ""))) return a;
  }
  return NULL;
}
static void xnode_set_attr(XNode *e, const char *name, const char *value) {
  if (!e) return;
  XNode *a = xnode_attr(e, name);
  if (!a) {
    a = xnode_new(XN_ATTR);
    a->name = xdup(name);
    a->value = xdup(value ? value : "");
    a->specified = 1;
    a->parent = e; a->doc = e->doc;
    if (e->nattr == e->acap) {
      int nc = e->acap ? e->acap * 2 : 4;
      XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
      if (e->nattr) memcpy(arr, e->attrs, sizeof(XNode *) * (size_t)e->nattr);
      e->attrs = arr; e->acap = nc;
    }
    e->attrs[e->nattr++] = a;
  } else {
    a->value = xdup(value ? value : "");
  }
}
static void xnode_remove_attr(XNode *e, const char *name) {
  if (!e) return;
  for (int i = 0; i < e->nattr; i++) if (streq(e->attrs[i]->name, name)) {
    memmove(&e->attrs[i], &e->attrs[i + 1], sizeof(XNode *) * (size_t)(e->nattr - i - 1));
    e->nattr--; return;
  }
}
static void xnode_split_qname(const char *qname, char **prefix, char **local) {
  const char *c = qname ? strchr(qname, ':') : NULL;
  if (c) {
    *prefix = xstrdup(qname, (int)(c - qname));
    *local = xdup(c + 1);
  } else {
    *prefix = NULL;
    *local = xdup(qname ? qname : "");
  }
}
static void xnode_set_name(XNode *n, const char *qname, const char *uri, const char *prefix_override) {
  n->name = xdup(qname);
  if (prefix_override) {
    n->prefix = xdup(prefix_override);
    n->local = xdup(qname);
  } else {
    xnode_split_qname(qname, &n->prefix, &n->local);
  }
  n->uri = xdup(uri);
}
static char *xnode_string_value(XNode *n) {
  XBuf b; buf_init(&b);
  if (!n) return "";
  if (n->type == XN_TEXT || n->type == XN_CDATA || n->type == XN_ATTR || n->type == XN_COMMENT || n->type == XN_PI) {
    return xdup(n->value ? n->value : "");
  }
  for (int i = 0; i < n->nchild; i++) {
    XNode *c = n->children[i];
    if (c->type == XN_TEXT || c->type == XN_CDATA) buf_put(&b, c->value ? c->value : "");
    else buf_put(&b, xnode_string_value(c));
  }
  return xdup(buf_str(&b));
}
static XNode *xnode_clone(XNode *n, int deep, XNode *doc) {
  if (!n) return NULL;
  XNode *c = xnode_new(n->type);
  c->name = xdup(n->name); c->prefix = xdup(n->prefix); c->local = xdup(n->local);
  c->uri = xdup(n->uri); c->value = xdup(n->value);
  c->specified = n->specified; c->is_id = n->is_id;
  c->line = n->line; c->col = n->col;
  if (n->nseg) {
    c->segs = (char **)GC_MALLOC(sizeof(char *) * (size_t)n->nseg);
    c->capseg = n->nseg;
    for (int i = 0; i < n->nseg; i++) c->segs[i] = xdup(n->segs[i]);
    c->nseg = n->nseg;
  }
  c->doc = doc; c->parent = NULL;
  if (n->type == XN_ATTR) {
    c->parent = NULL;
  }
  for (int i = 0; i < n->nattr; i++) {
    XNode *a = xnode_clone(n->attrs[i], 1, doc);
    a->parent = c;
    if (c->nattr == c->acap) {
      int nc = c->acap ? c->acap * 2 : 4;
      XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
      if (c->nattr) memcpy(arr, c->attrs, sizeof(XNode *) * (size_t)c->nattr);
      c->attrs = arr; c->acap = nc;
    }
    c->attrs[c->nattr++] = a;
  }
  if (deep) for (int i = 0; i < n->nchild; i++) xnode_add_child(c, xnode_clone(n->children[i], 1, doc));
  if (n->type == XN_DOCUMENT) { c->doc = c; for (int i = 0; i < c->nchild; i++) c->children[i]->doc = c; }
  return c;
}

/* ---------------------------------------------------------------- parser */

typedef struct {
  const char *s; int n, pos, line, col;
  int namespaces;
  int keep_comments;
  int err_line, err_col;
  char *err;
} XParser;

static void xp_advance(XParser *p, int n) {
  for (int i = 0; i < n && p->pos < p->n; i++) {
    if (p->s[p->pos++] == '\n') { p->line++; p->col = 1; } else p->col++;
  }
}
static int xp_starts(XParser *p, const char *t) {
  int l = (int)strlen(t);
  return p->pos + l <= p->n && memcmp(p->s + p->pos, t, (size_t)l) == 0;
}
static void xp_fail(XParser *p, const char *msg) {
  if (!p->err) { p->err = xdup(msg); p->err_line = p->line; p->err_col = p->col; }
}
static void xp_skip_ws(XParser *p) {
  while (p->pos < p->n) {
    char c = p->s[p->pos];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') xp_advance(p, 1);
    else break;
  }
}
static int xp_name(XParser *p, char **out) {
  int st = p->pos;
  while (p->pos < p->n) {
    unsigned char c = (unsigned char)p->s[p->pos];
    if (isalnum(c) || c == '_' || c == '-' || c == '.' || c == ':') xp_advance(p, 1);
    else break;
  }
  if (p->pos == st) return 0;
  *out = xstrdup(p->s + st, p->pos - st);
  return 1;
}
static int xp_hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static void xp_put_utf8(XBuf *b, uint32_t c) {
  if (c < 0x80) buf_putc(b, (char)c);
  else if (c < 0x800) { buf_putc(b, (char)(0xC0 | (c >> 6))); buf_putc(b, (char)(0x80 | (c & 0x3F))); }
  else if (c < 0x10000) { buf_putc(b, (char)(0xE0 | (c >> 12))); buf_putc(b, (char)(0x80 | ((c >> 6) & 0x3F))); buf_putc(b, (char)(0x80 | (c & 0x3F))); }
  else { buf_putc(b, (char)(0xF0 | (c >> 18))); buf_putc(b, (char)(0x80 | ((c >> 12) & 0x3F))); buf_putc(b, (char)(0x80 | ((c >> 6) & 0x3F))); buf_putc(b, (char)(0x80 | (c & 0x3F))); }
}
static char *xp_decode_entities(XParser *p, const char *s, int len, int attr) {
  XBuf b; buf_init(&b);
  for (int i = 0; i < len;) {
    if (s[i] != '&') { buf_putc(&b, s[i++]); continue; }
    int j = i + 1;
    while (j < len && s[j] != ';' && j - i < 32) j++;
    if (j >= len || s[j] != ';') { buf_putc(&b, s[i++]); continue; }
    char ent[32]; int el = j - i - 1;
    if (el > 30) el = 30;
    memcpy(ent, s + i + 1, (size_t)el); ent[el] = 0;
    i = j + 1;
    if (strcmp(ent, "amp") == 0) buf_putc(&b, '&');
    else if (strcmp(ent, "lt") == 0) buf_putc(&b, '<');
    else if (strcmp(ent, "gt") == 0) buf_putc(&b, '>');
    else if (strcmp(ent, "quot") == 0) buf_putc(&b, '"');
    else if (strcmp(ent, "apos") == 0) buf_putc(&b, '\'');
    else if (ent[0] == '#') {
      uint32_t c = 0;
      if (ent[1] == 'x' || ent[1] == 'X') { for (int k = 2; ent[k]; k++) c = c * 16 + (uint32_t)xp_hex(ent[k]); }
      else for (int k = 1; ent[k]; k++) if (ent[k] >= '0' && ent[k] <= '9') c = c * 10 + (uint32_t)(ent[k] - '0');
      xp_put_utf8(&b, c);
    } else { buf_putc(&b, '&'); buf_put(&b, ent); buf_putc(&b, ';'); }
    (void)attr;
  }
  return xdup(buf_str(&b));
}
static char *xnode_lookup_ns(XNode *n, const char *prefix, char **out_prefix) {
  for (XNode *e = n; e; e = e->parent) {
    if (e->type != XN_ELEMENT) continue;
    for (int i = 0; i < e->nattr; i++) {
      XNode *a = e->attrs[i];
      if (prefix && *prefix) {
        if (strncmp(a->name, "xmlns:", 6) == 0 && streq(a->name + 6, prefix)) return a->value;
      } else {
        if (streq(a->name, "xmlns")) return a->value;
      }
    }
  }
  if (prefix && strcmp(prefix, "xml") == 0) return "http://www.w3.org/XML/1998/namespace";
  return NULL;
}
static void xp_resolve_qname(XNode *n, const char *qname, int is_attr, char **prefix, char **local, char **uri) {
  xnode_split_qname(qname, prefix, local);
  if (is_attr && !*prefix) { *uri = NULL; return; }
  const char *ns = xnode_lookup_ns(n, *prefix, NULL);
  *uri = xdup(ns ? ns : "");
}
static void xp_skip_doctype(XParser *p) {
  int depth = 0;
  char quote = 0;
  while (p->pos < p->n) {
    char c = p->s[p->pos];
    if (quote) { if (c == quote) quote = 0; xp_advance(p, 1); continue; }
    if (c == '"' || c == '\'') { quote = c; xp_advance(p, 1); continue; }
    if (c == '[') depth++;
    else if (c == ']') { if (depth > 0) depth--; }
    else if (c == '>' && depth == 0) { xp_advance(p, 1); return; }
    xp_advance(p, 1);
  }
  xp_fail(p, "unterminated DOCTYPE");
}
static void xnode_push_seg(XNode *n, const char *s, int len) {
  if (n->nseg == n->capseg) {
    int nc = n->capseg ? n->capseg * 2 : 4;
    char **ns = (char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
    if (n->nseg) memcpy(ns, n->segs, sizeof(char *) * (size_t)n->nseg);
    n->segs = ns; n->capseg = nc;
  }
  n->segs[n->nseg++] = xstrdup(s, len);
}
static void xp_add_text_seg(XNode *parent, XNode *doc, const char *s, int len) {
  if (len <= 0) return;
  XNode *t = NULL;
  if (parent->nchild > 0 && parent->children[parent->nchild - 1]->type == XN_TEXT) {
    t = parent->children[parent->nchild - 1];
    if (t->nseg == 0 && t->value && *t->value) xnode_push_seg(t, t->value, (int)strlen(t->value));
    XBuf b; buf_init(&b); buf_put(&b, t->value); buf_putn(&b, s, len);
    t->value = xdup(buf_str(&b));
  } else {
    t = xnode_new(XN_TEXT);
    t->name = xdup("#text");
    t->value = xstrdup(s, len);
    t->doc = doc;
    xnode_add_child(parent, t);
  }
  xnode_push_seg(t, s, len);
}
static void xp_add_decoded_text(XNode *parent, XNode *doc, const char *raw, int len) {
  if (len <= 0) return;
  int seg = 0;
  for (int i = 0; i < len;) {
    if (raw[i] != '&') { i++; continue; }
    int j = i + 1;
    while (j < len && raw[j] != ';' && j - i < 32) j++;
    if (j >= len || raw[j] != ';') { i++; continue; }
    if (i > seg) xp_add_text_seg(parent, doc, raw + seg, i - seg);
    char *entRaw = xstrdup(raw + i, j - i + 1);
    char *dec = xp_decode_entities(NULL, entRaw, (int)strlen(entRaw), 0);
    if (dec) xp_add_text_seg(parent, doc, dec, (int)strlen(dec));
    i = j + 1; seg = i;
  }
  if (seg < len) xp_add_text_seg(parent, doc, raw + seg, len - seg);
}
static XNode *xp_parse_element(XParser *p, XNode *parent, XNode *doc, int depth);
static void xp_parse_children(XParser *p, XNode *parent, XNode *doc, int depth) {
  while (p->pos < p->n && !p->err) {
    if (xp_starts(p, "<!--")) {
      xp_advance(p, 4);
      int st = p->pos;
      while (p->pos < p->n && !xp_starts(p, "-->")) xp_advance(p, 1);
      if (p->pos >= p->n) { xp_fail(p, "unterminated comment"); return; }
      char *val = xstrdup(p->s + st, p->pos - st);
      xp_advance(p, 3);
      if (p->keep_comments) {
        XNode *c = xnode_new(XN_COMMENT); c->name = xdup("#comment"); c->value = val; c->doc = doc;
        xnode_add_child(parent, c);
      }
      continue;
    }
    if (xp_starts(p, "<![CDATA[")) {
      xp_advance(p, 9);
      int st = p->pos;
      while (p->pos < p->n && !xp_starts(p, "]]>")) xp_advance(p, 1);
      if (p->pos >= p->n) { xp_fail(p, "unterminated CDATA"); return; }
      char *val = xstrdup(p->s + st, p->pos - st);
      xp_advance(p, 3);
      XNode *c = xnode_new(XN_CDATA); c->name = xdup("#cdata-section"); c->value = val; c->doc = doc;
      xnode_add_child(parent, c);
      continue;
    }
    if (xp_starts(p, "<?")) {
      xp_advance(p, 2);
      char *target = NULL;
      if (!xp_name(p, &target)) { xp_fail(p, "invalid processing instruction"); return; }
      xp_skip_ws(p);
      int st = p->pos;
      while (p->pos < p->n && !xp_starts(p, "?>")) xp_advance(p, 1);
      if (p->pos >= p->n) { xp_fail(p, "unterminated processing instruction"); return; }
      char *data = xstrdup(p->s + st, p->pos - st);
      xp_advance(p, 2);
      XNode *c = xnode_new(XN_PI); c->name = target; c->value = data; c->doc = doc;
      xnode_add_child(parent, c);
      continue;
    }
    if (xp_starts(p, "</")) {
      return;
    }
    if (p->s[p->pos] == '<') {
      XNode *el = xp_parse_element(p, parent, doc, depth + 1);
      if (el && !p->err) xnode_add_child(parent, el);
      continue;
    }
    int st = p->pos;
    while (p->pos < p->n && p->s[p->pos] != '<') xp_advance(p, 1);
    if (p->pos > st) {
      char *raw = xstrdup(p->s + st, p->pos - st);
      xp_add_decoded_text(parent, doc, raw, (int)strlen(raw));
    }
  }
}
static XNode *xp_parse_element(XParser *p, XNode *parent, XNode *doc, int depth) {
  if (depth > 256) { xp_fail(p, "nesting too deep"); return NULL; }
  if (p->s[p->pos] != '<') { xp_fail(p, "expected '<'"); return NULL; }
  xp_advance(p, 1);
  char *qname = NULL;
  if (!xp_name(p, &qname)) { xp_fail(p, "invalid element name"); return NULL; }
  XNode *el = xnode_new(XN_ELEMENT);
  el->name = qname;
  el->line = p->line; el->col = p->col;
  el->doc = doc;
  /* Parse attributes before resolving namespaces. */
  int self_close = 0;
  for (;;) {
    xp_skip_ws(p);
    if (p->pos >= p->n) { xp_fail(p, "unterminated start tag"); return el; }
    if (xp_starts(p, "/>")) { xp_advance(p, 2); self_close = 1; break; }
    if (p->s[p->pos] == '>') { xp_advance(p, 1); break; }
    char *an = NULL;
    if (!xp_name(p, &an)) { xp_fail(p, "invalid attribute name"); return el; }
    xp_skip_ws(p);
    if (p->pos >= p->n || p->s[p->pos] != '=') { xp_fail(p, "expected '=' after attribute"); return el; }
    xp_advance(p, 1);
    xp_skip_ws(p);
    if (p->pos >= p->n || (p->s[p->pos] != '"' && p->s[p->pos] != '\'')) { xp_fail(p, "expected quoted attribute value"); return el; }
    char q = p->s[p->pos]; xp_advance(p, 1);
    int st = p->pos;
    while (p->pos < p->n && p->s[p->pos] != q) {
      if (p->s[p->pos] == '<') { xp_fail(p, "attribute value must not contain '<'"); return el; }
      xp_advance(p, 1);
    }
    if (p->pos >= p->n) { xp_fail(p, "unterminated attribute value"); return el; }
    char *raw = xstrdup(p->s + st, p->pos - st);
    xp_advance(p, 1);
    char *val = xp_decode_entities(p, raw, (int)strlen(raw), 1);
    if (xnode_attr(el, an)) { xp_fail(p, "duplicate attribute"); return el; }
    XNode *a = xnode_new(XN_ATTR);
    a->name = an; a->value = val; a->specified = 1; a->parent = el; a->doc = doc;
    if (el->nattr == el->acap) {
      int nc = el->acap ? el->acap * 2 : 4;
      XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
      if (el->nattr) memcpy(arr, el->attrs, sizeof(XNode *) * (size_t)el->nattr);
      el->attrs = arr; el->acap = nc;
    }
    el->attrs[el->nattr++] = a;
  }
  /* set parent before namespace resolution so declarations on el are visible */
  el->parent = parent;
  if (p->namespaces) {
    xnode_split_qname(el->name, &el->prefix, &el->local);
    const char *ns = xnode_lookup_ns(el, el->prefix, NULL);
    el->uri = xdup(ns ? ns : "");
    for (int i = 0; i < el->nattr; i++) {
      XNode *a = el->attrs[i];
      if (streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0) {
        a->prefix = streq(a->name, "xmlns") ? NULL : xdup("xmlns");
        a->local = streq(a->name, "xmlns") ? xdup("xmlns") : xdup(a->name + 6);
        a->uri = xdup("http://www.w3.org/2000/xmlns/");
        continue;
      }
      xnode_split_qname(a->name, &a->prefix, &a->local);
      if (a->prefix) {
        const char *u = xnode_lookup_ns(el, a->prefix, NULL);
        a->uri = xdup(u ? u : "");
      } else a->uri = NULL;
    }
  }
  if (!self_close) {
    xp_parse_children(p, el, doc, depth);
    if (p->err) return el;
    if (!xp_starts(p, "</")) { xp_fail(p, "expected end tag"); return el; }
    xp_advance(p, 2);
    int end_line = p->line, end_col = p->col;
    char *end = NULL;
    if (!xp_name(p, &end)) { xp_fail(p, "invalid end tag"); return el; }
    if (!streq(end, el->name)) {
      XBuf b; buf_init(&b); buf_put(&b, "mismatched end tag: expected "); buf_put(&b, el->name); buf_put(&b, " got "); buf_put(&b, end);
      if (!p->err) { p->err = xdup(buf_str(&b)); p->err_line = end_line; p->err_col = end_col; }
      return el;
    }
    xp_skip_ws(p);
    if (p->pos >= p->n || p->s[p->pos] != '>') { xp_fail(p, "unterminated end tag"); return el; }
    xp_advance(p, 1);
  }
  return el;
}
static XNode *xml_parse(const char *src, int len, int namespaces, int keep_comments, int *eline, int *ecol, char **emsg) {
  XParser p;
  memset(&p, 0, sizeof p);
  p.s = src; p.n = len; p.pos = 0; p.line = 1; p.col = 1;
  p.namespaces = namespaces; p.keep_comments = keep_comments;
  if (len >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF) p.pos = 3;
  XNode *doc = xnode_new(XN_DOCUMENT);
  doc->name = xdup("#document"); doc->doc = doc;
  int root_count = 0;
  while (p.pos < p.n && !p.err) {
    xp_skip_ws(&p);
    if (p.pos >= p.n) break;
    if (xp_starts(&p, "<!--")) {
      xp_advance(&p, 4);
      int st = p.pos;
      while (p.pos < p.n && !xp_starts(&p, "-->")) xp_advance(&p, 1);
      if (p.pos >= p.n) { xp_fail(&p, "unterminated comment"); break; }
      char *val = xstrdup(p.s + st, p.pos - st);
      xp_advance(&p, 3);
      if (p.keep_comments) {
        XNode *c = xnode_new(XN_COMMENT); c->name = xdup("#comment"); c->value = val; c->doc = doc;
        xnode_add_child(doc, c);
      }
      continue;
    }
    if (xp_starts(&p, "<?")) {
      xp_advance(&p, 2);
      char *target = NULL;
      if (!xp_name(&p, &target)) { xp_fail(&p, "invalid processing instruction"); break; }
      xp_skip_ws(&p);
      int st = p.pos;
      while (p.pos < p.n && !xp_starts(&p, "?>")) xp_advance(&p, 1);
      if (p.pos >= p.n) { xp_fail(&p, "unterminated processing instruction"); break; }
      char *data = xstrdup(p.s + st, p.pos - st);
      xp_advance(&p, 2);
      if (!(streq(target, "xml") && p.line == 1)) {
        XNode *pi = xnode_new(XN_PI); pi->name = target; pi->value = data; pi->doc = doc;
        xnode_add_child(doc, pi);
      }
      continue;
    }
    if (xp_starts(&p, "<!DOCTYPE")) {
      int st = p.pos;
      xp_skip_doctype(&p);
      if (p.err) break;
      XNode *dt = xnode_new(XN_DOCTYPE);
      char *dtname = NULL;
      const char *q = strchr(p.s + st, ' '); (void)q;
      /* first name after DOCTYPE */
      int k = st + 9;
      while (k < p.pos && isspace((unsigned char)p.s[k])) k++;
      int ks = k;
      while (k < p.pos && !isspace((unsigned char)p.s[k]) && p.s[k] != '>') k++;
      dtname = xstrdup(p.s + ks, k - ks);
      dt->name = dtname; dt->doc = doc;
      xnode_add_child(doc, dt);
      continue;
    }
    if (p.s[p.pos] == '<') {
      if (xp_starts(&p, "</")) { xp_fail(&p, "unexpected end tag"); break; }
      XNode *el = xp_parse_element(&p, doc, doc, 1);
      if (p.err) break;
      xnode_add_child(doc, el);
      root_count++;
      continue;
    }
    xp_fail(&p, "content outside root element");
    break;
  }
  if (!p.err && root_count == 0) xp_fail(&p, "no root element");
  if (eline) *eline = p.err_line ? p.err_line : p.line;
  if (ecol) *ecol = p.err_col ? p.err_col : p.col;
  if (emsg) *emsg = p.err;
  if (p.err) return NULL;
  for (int i = 0; i < doc->nchild; i++) doc->children[i]->doc = doc;
  return doc;
}

/* ---------------------------------------------------------------- serializer */

static void xml_escape(XBuf *b, const char *s, int attr) {
  if (!s) return;
  for (; *s; s++) {
    switch (*s) {
    case '&': buf_put(b, "&amp;"); break;
    case '<': buf_put(b, "&lt;"); break;
    case '>': buf_put(b, "&gt;"); break;
    case '"': if (attr) buf_put(b, "&quot;"); else buf_putc(b, *s); break;
    case '\r': if (attr) buf_put(b, "&#13;"); else buf_putc(b, *s); break;
    case '\n': if (attr) buf_put(b, "&#10;"); else buf_putc(b, *s); break;
    case '\t': if (attr) buf_put(b, "&#9;"); else buf_putc(b, *s); break;
    default: buf_putc(b, *s);
    }
  }
}
static int attr_cmp(const void *pa, const void *pb) {
  const XNode *a = *(const XNode *const *)pa;
  const XNode *b = *(const XNode *const *)pb;
  return strcmp(a->name ? a->name : "", b->name ? b->name : "");
}
static int attr_ns_cmp(const void *pa, const void *pb) {
  const XNode *a = *(const XNode *const *)pa;
  const XNode *b = *(const XNode *const *)pb;
  int na = a->prefix && strcmp(a->prefix, "xmlns") == 0;
  int nb = b->prefix && strcmp(b->prefix, "xmlns") == 0;
  if (na != nb) return nb - na;
  return strcmp(a->name ? a->name : "", b->name ? b->name : "");
}
static void xml_serialize_node(XBuf *b, XNode *n, int children, int canonical) {
  if (!n) return;
  switch (n->type) {
  case XN_DOCUMENT:
  case XN_FRAGMENT:
    for (int i = 0; i < n->nchild; i++) xml_serialize_node(b, n->children[i], 1, canonical);
    break;
  case XN_ELEMENT: {
    buf_putc(b, '<'); buf_put(b, n->name ? n->name : "");
    if (n->nattr > 0) {
      XNode **arr = n->attrs;
      if (canonical) {
        arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)n->nattr);
        memcpy(arr, n->attrs, sizeof(XNode *) * (size_t)n->nattr);
        qsort(arr, (size_t)n->nattr, sizeof(XNode *), attr_ns_cmp);
      }
      for (int i = 0; i < n->nattr; i++) {
        XNode *a = arr[i];
        buf_putc(b, ' '); buf_put(b, a->name ? a->name : ""); buf_put(b, "=\"");
        XNode *av = canonical ? a : a;
        xml_escape(b, av->value ? av->value : "", 1);
        buf_putc(b, '"');
      }
    }
    if (n->nchild == 0 && !canonical) { buf_put(b, "/>"); break; }
    if (n->nchild == 0) { buf_put(b, "></"); buf_put(b, n->name ? n->name : ""); buf_putc(b, '>'); break; }
    buf_putc(b, '>');
    for (int i = 0; i < n->nchild; i++) xml_serialize_node(b, n->children[i], 1, canonical);
    buf_put(b, "</"); buf_put(b, n->name ? n->name : ""); buf_putc(b, '>');
    break;
  }
  case XN_TEXT: xml_escape(b, n->value ? n->value : "", 0); break;
  case XN_CDATA: buf_put(b, "<![CDATA["); buf_put(b, n->value ? n->value : ""); buf_put(b, "]]>"); break;
  case XN_COMMENT: if (!canonical || 1) { buf_put(b, "<!--"); buf_put(b, n->value ? n->value : ""); buf_put(b, "-->"); } break;
  case XN_PI: buf_put(b, "<?"); buf_put(b, n->name ? n->name : ""); if (n->value && *n->value) { buf_putc(b, ' '); buf_put(b, n->value); } buf_put(b, "?>"); break;
  case XN_ATTR: xml_escape(b, n->value ? n->value : "", 1); break;
  case XN_DOCTYPE: buf_put(b, "<!DOCTYPE "); buf_put(b, n->name ? n->name : ""); buf_putc(b, '>'); break;
  }
}

/* ---------------------------------------------------------------- wrappers */

typedef struct { XNode **nodes; int n; XNode *owner; int attrs; } XList;
typedef struct { int64_t pub, sys, enc, stream, reader; } XInputSource;
typedef struct {
  int ns_aware, validating, coalescing, ignoring_comments, ignore_ws, expand_entities, xinclude;
  int64_t content_handler, error_handler, dtd_handler, entity_resolver, lexical_handler, locator;
  int64_t schema;
} XReaderState;
typedef struct {
  int ns_aware, validating, coalescing, ignoring_comments, ignore_ws, expand_entities, xinclude;
  int64_t schema;
} XFactoryState;
typedef struct { int64_t sys, stream, reader, pub; } XStreamSource;
typedef struct { int64_t sys, stream, writer; } XStreamResult;
typedef struct { int64_t node, sys; } XDomSource;
typedef struct { int64_t node, next, sys; } XDomResult;
typedef struct { int64_t isrc, sys, reader; } XSaxSource;
typedef struct { int64_t handler, sys; } XSaxResult;
typedef struct { int64_t reader, writer; } XStaxRW;

static int64_t wrap_node(XNode *n);
static XNode *node_of(int64_t o) {
  if (o == 0) return NULL;
  return (XNode *)xstate(o);
}

static int64_t wrap_node(XNode *n) {
  if (!n) return 0;
  if (n->jobj) return n->jobj;
  const char *cls = "org/w3c/dom/Node";
  switch (n->type) {
  case XN_ELEMENT: cls = "org/w3c/dom/Element"; break;
  case XN_ATTR: cls = "org/w3c/dom/Attr"; break;
  case XN_TEXT: cls = "org/w3c/dom/Text"; break;
  case XN_CDATA: cls = "org/w3c/dom/CDATASection"; break;
  case XN_PI: cls = "org/w3c/dom/ProcessingInstruction"; break;
  case XN_COMMENT: cls = "org/w3c/dom/Comment"; break;
  case XN_DOCUMENT: cls = "org/w3c/dom/Document"; break;
  case XN_DOCTYPE: cls = "org/w3c/dom/DocumentType"; break;
  case XN_FRAGMENT: cls = "org/w3c/dom/DocumentFragment"; break;
  }
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  xsetstate(o, n);
  n->jobj = o;
  return o;
}
static int64_t wrap_list_nodes(XNode **nodes, int n, XNode *owner, int attrs) {
  XList *l = (XList *)GC_MALLOC(sizeof(XList));
  l->nodes = nodes; l->n = n; l->owner = owner; l->attrs = attrs;
  jc_class *k = jc_class_for_name("org/w3c/dom/NodeList");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  xsetstate(o, l);
  return o;
}
static XList *list_of(int64_t o) {
  if (o == 0) return NULL;
  return (XList *)xstate(o);
}
static void collect_desc(XNode *n, const char *tag, const char *uri, const char *local, int ns_mode, XList *l) {
  for (int i = 0; i < n->nchild; i++) {
    XNode *c = n->children[i];
    if (c->type == XN_ELEMENT) {
      int match;
      if (ns_mode) {
        const char *cl = c->local ? c->local : c->name;
        const char *cu = c->uri ? c->uri : "";
        int mu = streq(uri, "*") || streq(uri, cu);
        int ml = streq(local, "*") || streq(local, cl);
        match = mu && ml;
      } else {
        match = streq(tag, "*") || streq(tag, c->name);
      }
      if (match) {
        if (l->n % 8 == 0) {
          XNode **nn = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)(l->n + 8));
          if (l->n) memcpy(nn, l->nodes, sizeof(XNode *) * (size_t)l->n);
          l->nodes = nn;
        }
        l->nodes[l->n++] = c;
      }
      collect_desc(c, tag, uri, local, ns_mode, l);
    }
  }
}
static int64_t make_doc(void) {
  XNode *d = xnode_new(XN_DOCUMENT);
  d->name = xdup("#document"); d->doc = d;
  return wrap_node(d);
}
static XNode *doc_of_node(XNode *n) {
  if (!n) return NULL;
  if (n->type == XN_DOCUMENT) return n;
  while (n->parent) n = n->parent;
  return n->type == XN_DOCUMENT ? n : n->doc;
}
static void set_node_qname(XNode *n, const char *uri, const char *qname) {
  n->name = xdup(qname);
  xnode_split_qname(qname, &n->prefix, &n->local);
  n->uri = xdup(uri ? uri : "");
}
static void append_child_x(XNode *parent, XNode *child, XNode *ref) {
  if (!parent || !child) return;
  if (ref && ref->parent == parent) {
    int at = parent->nchild;
    for (int i = 0; i < parent->nchild; i++) if (parent->children[i] == ref) { at = i; break; }
    if (child->parent) xnode_remove_child(child->parent, child);
    if (parent->nchild == parent->ccap) {
      int nc = parent->ccap ? parent->ccap * 2 : 4;
      XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
      if (parent->nchild) memcpy(arr, parent->children, sizeof(XNode *) * (size_t)parent->nchild);
      parent->children = arr; parent->ccap = nc;
    }
    memmove(&parent->children[at + 1], &parent->children[at], sizeof(XNode *) * (size_t)(parent->nchild - at));
    parent->children[at] = child; parent->nchild++;
    child->parent = parent; child->doc = parent->type == XN_DOCUMENT ? parent : parent->doc;
  } else {
    xnode_add_child(parent, child);
  }
}
static void normalize_node(XNode *n) {
  if (!n) return;
  for (int i = 0; i < n->nchild; i++) {
    XNode *c = n->children[i];
    if (c->type == XN_TEXT) {
      while (i + 1 < n->nchild && n->children[i + 1]->type == XN_TEXT) {
        XNode *nx = n->children[i + 1];
        XBuf b; buf_init(&b); buf_put(&b, c->value); buf_put(&b, nx->value);
        c->value = xdup(buf_str(&b));
        xnode_remove_child(n, nx);
      }
      if (!c->value || !*c->value) { xnode_remove_child(n, c); if (i > 0) i--; continue; }
    } else normalize_node(c);
  }
}
static XNode *find_id(XNode *n, const char *id) {
  if (!n || !id) return NULL;
  if (n->type == XN_ELEMENT) {
    const char *names[] = {"Id", "ID", "id", "xml:id"};
    for (int i = 0; i < 4; i++) {
      XNode *a = xnode_attr(n, names[i]);
      if (a && streq(a->value, id)) return n;
    }
  }
  for (int i = 0; i < n->nchild; i++) {
    XNode *r = find_id(n->children[i], id);
    if (r) return r;
  }
  return NULL;
}
static XNode *first_element(XNode *n) {
  if (!n) return NULL;
  for (int i = 0; i < n->nchild; i++) if (n->children[i]->type == XN_ELEMENT) return n->children[i];
  return NULL;
}

/* ------------------------------------------------------------ input / output */

static void read_file_all(const char *path, char **out, int *outlen) {
  if (!path) throw_iae("null path");
  while (strncmp(path, "file://", 7) == 0) path += 7;
  if (strncmp(path, "file:", 5) == 0) path += 5;
  FILE *f = jc_sys_fopen(path, "rb");
  if (!f) xml_throw("java/io/FileNotFoundException", path);
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz < 0) sz = 0;
  char *buf = (char *)GC_MALLOC((size_t)sz + 1);
  size_t got = fread(buf, 1, (size_t)sz, f);
  buf[got] = 0;
  fclose(f);
  *out = buf; *outlen = (int)got;
}
static void read_stream_all(int64_t stream, char **out, int *outlen) {
  if (!stream) jc_throw_null();
  int64_t res = jc_is_read_all_bytes(stream);
  if (!res) { *out = xdup(""); *outlen = 0; return; }
  jc_array *a = (jc_array *)(intptr_t)res;
  char *buf = (char *)GC_MALLOC((size_t)a->length + 1);
  memcpy(buf, a->data, (size_t)a->length);
  buf[a->length] = 0;
  *out = buf; *outlen = a->length;
}
static void read_reader_all(int64_t reader, char **out, int *outlen) {
  if (!reader) jc_throw_null();
  XBuf b; buf_init(&b);
  int chunk = 4096;
  for (;;) {
    jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), chunk, 2);
    int n = jc_reader_read_arr_range(reader, (int64_t)(intptr_t)a, 0, chunk);
    if (n <= 0) break;
    char *u = to_utf8((uint16_t *)a->data, n);
    buf_put(&b, u);
  }
  *out = xdup(buf_str(&b)); *outlen = b.len;
}
static XInputSource *isrc_of(int64_t o) { return o ? (XInputSource *)xstate(o) : NULL; }
static void read_input_source(int64_t isrc, char **out, int *outlen) {
  XInputSource *s = isrc_of(isrc);
  if (!s) { throw_iae("null InputSource"); }
  if (s->stream) { read_stream_all(s->stream, out, outlen); return; }
  if (s->reader) { read_reader_all(s->reader, out, outlen); return; }
  if (s->sys) { read_file_all(jstr_c(s->sys), out, outlen); return; }
  read_file_all("", out, outlen);
}

typedef struct { char *data; int len, pos; } XStrInput;
static void parse_from_isrc(int64_t isrc, const char *literal, int llen, char **out, int *outlen) {
  if (literal) { *out = (char *)literal; *outlen = llen; return; }
  read_input_source(isrc, out, outlen);
}

static void write_path_all(const char *path, const char *data, int len) {
  while (strncmp(path, "file://", 7) == 0) path += 7;
  if (strncmp(path, "file:", 5) == 0) path += 5;
  FILE *f = jc_sys_fopen(path, "wb");
  if (!f) xml_throw("java/io/FileNotFoundException", path);
  if (len > 0) fwrite(data, 1, (size_t)len, f);
  fclose(f);
}
static void write_stream_result(int64_t resultObj, const char *data, int len) {
  if (!resultObj) return;
  jc_class *k = jc_class_of(resultObj);
  const char *cn = k ? k->name : "";
  if (strcmp(cn, "javax/xml/transform/stream/StreamResult") == 0) {
    XStreamResult *r = (XStreamResult *)xstate(resultObj);
    if (!r) return;
    if (r->writer) {
      int64_t s = S(data);
      if (len == 0) s = S("");
      jc_writer_write_str(r->writer, s);
      jc_writer_flush(r->writer);
    } else if (r->stream) {
      jc_stream_write_bytes(r->stream, data, len);
    } else if (r->sys) {
      write_path_all(jstr_c(r->sys), data, len);
    }
  } else if (strcmp(cn, "javax/xml/transform/dom/DOMResult") == 0) {
    XDomResult *r = (XDomResult *)xstate(resultObj);
    if (!r) return;
    char *eline = NULL; char *emsg = NULL; int el = 0, ec = 0;
    XNode *src = xml_parse(data, len, 1, 1, &el, &ec, &emsg);
    (void)eline;
    if (!src) return;
    XNode *target = node_of(r->node);
    if (!target) {
      r->node = make_doc();
      target = node_of(r->node);
    }
    if (target->type == XN_DOCUMENT) {
      for (int i = target->nchild; i > 0; i--) xnode_remove_child(target, target->children[i - 1]);
      for (int i = 0; i < src->nchild; i++) xnode_add_child(target, xnode_clone(src->children[i], 1, target));
    } else {
      for (int i = 0; i < src->nchild; i++) xnode_add_child(target, xnode_clone(src->children[i], 1, doc_of_node(target)));
    }
  }
}

/* ------------------------------------------------------------ SAX callbacks */

static jc_class *sax_iface(const char *name) { return jc_class_for_name(name); }
static void *sax_lookup(int64_t handler, const char *iface, const char *name, const char *desc) {
  if (!handler) return NULL;
  return jc_itab_lookup_opt(jc_class_of(handler), sax_iface(iface), name, desc);
}
static void sax_call_startDocument(int64_t h) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "startDocument", "()V");
  if (fn) ((void (*)(int64_t))fn)(h);
}
static void sax_call_endDocument(int64_t h) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "endDocument", "()V");
  if (fn) ((void (*)(int64_t))fn)(h);
}
static void sax_call_startElement(int64_t h, const char *uri, const char *local, const char *qname, int64_t atts) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "startElement",
                        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Lorg/xml/sax/Attributes;)V");
  if (fn) ((void (*)(int64_t, int64_t, int64_t, int64_t, int64_t))fn)(h, S(uri), S(local), S(qname), atts);
}
static void sax_call_endElement(int64_t h, const char *uri, const char *local, const char *qname) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "endElement",
                        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
  if (fn) ((void (*)(int64_t, int64_t, int64_t, int64_t))fn)(h, S(uri), S(local), S(qname));
}
static void sax_call_startPrefixMapping(int64_t h, const char *prefix, const char *uri) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "startPrefixMapping",
                        "(Ljava/lang/String;Ljava/lang/String;)V");
  if (fn) ((void (*)(int64_t, int64_t, int64_t))fn)(h, S(prefix), S(uri));
}
static void sax_call_endPrefixMapping(int64_t h, const char *prefix) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "endPrefixMapping",
                        "(Ljava/lang/String;)V");
  if (fn) ((void (*)(int64_t, int64_t))fn)(h, S(prefix));
}
static void sax_call_characters(int64_t h, const char *s, int len, int ignorable) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), len, 2);
  uint16_t *u = (uint16_t *)a->data;
  int n = 0;
  for (int i = 0; i < len && n < len;) {
    unsigned char c = (unsigned char)s[i++];
    uint32_t cp = c;
    if (c >= 0xF0 && i + 2 < len) { cp = ((c & 7) << 18) | ((s[i] & 0x3F) << 12) | ((s[i+1] & 0x3F) << 6) | (s[i+2] & 0x3F); i += 3; }
    else if (c >= 0xE0 && i + 1 < len) { cp = ((c & 0xF) << 12) | ((s[i] & 0x3F) << 6) | (s[i+1] & 0x3F); i += 2; }
    else if (c >= 0xC0 && i < len) { cp = ((c & 0x1F) << 6) | (s[i] & 0x3F); i++; }
    if (cp < 0x10000) u[n++] = (uint16_t)cp;
    else { cp -= 0x10000; u[n++] = (uint16_t)(0xD800 + (cp >> 10)); if (n < len) u[n++] = (uint16_t)(0xDC00 + (cp & 0x3FF)); }
  }
  a->length = n;
  const char *name = ignorable ? "ignorableWhitespace" : "characters";
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", name, "([CII)V");
  if (fn) ((void (*)(int64_t, int64_t, int, int))fn)(h, (int64_t)(intptr_t)a, 0, n);
}
static void sax_call_pi(int64_t h, const char *target, const char *data) {
  void *fn = sax_lookup(h, "org/xml/sax/ContentHandler", "processingInstruction",
                        "(Ljava/lang/String;Ljava/lang/String;)V");
  if (fn) ((void (*)(int64_t, int64_t, int64_t))fn)(h, S(target), S(data));
}
static void sax_call_comment(int64_t h, const char *data, int len) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), len, 2);
  uint16_t *u = (uint16_t *)a->data; int n = 0;
  for (int i = 0; i < len && n < len; i++) u[n++] = (unsigned char)data[i];
  a->length = n;
  void *fn = sax_lookup(h, "org/xml/sax/LexicalHandler", "comment", "([CII)V");
  if (fn) ((void (*)(int64_t, int64_t, int, int))fn)(h, (int64_t)(intptr_t)a, 0, n);
}
static int sax_is_ns_decl(XNode *a) {
  return a && a->name && (streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0);
}
static const char *sax_ns_decl_prefix(XNode *a) {
  if (!a || !a->name) return "";
  return streq(a->name, "xmlns") ? "" : a->name + 6;
}
static int64_t make_sax_attributes(XNode *el, int ns_aware) {
  XNode *owner = el;
  if (el && ns_aware) {
    int cnt = 0;
    for (int i = 0; i < el->nattr; i++) if (!sax_is_ns_decl(el->attrs[i])) cnt++;
    if (cnt != el->nattr) {
      owner = xnode_new(XN_ELEMENT);
      owner->name = el->name; owner->prefix = el->prefix; owner->local = el->local;
      owner->uri = el->uri; owner->parent = el->parent; owner->doc = el->doc;
      owner->attrs = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)(cnt > 0 ? cnt : 1));
      owner->acap = cnt; owner->nattr = 0;
      for (int i = 0; i < el->nattr; i++) if (!sax_is_ns_decl(el->attrs[i])) owner->attrs[owner->nattr++] = el->attrs[i];
    }
  }
  XList *l = (XList *)GC_MALLOC(sizeof(XList));
  l->n = owner ? owner->nattr : 0; l->owner = owner; l->attrs = 1;
  l->nodes = owner ? owner->attrs : NULL;
  jc_class *k = jc_class_for_name("org/xml/sax/Attributes");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  xsetstate(o, l);
  return o;
}
static void sax_emit_node(XNode *n, XReaderState *st, int64_t handler, int depth) {
  if (!n || !handler) return;
  if (n->type == XN_ELEMENT) {
    int ns_aware = st && st->ns_aware;
    if (ns_aware) {
      for (int i = 0; i < n->nattr; i++) if (sax_is_ns_decl(n->attrs[i]))
        sax_call_startPrefixMapping(handler, sax_ns_decl_prefix(n->attrs[i]), n->attrs[i]->value ? n->attrs[i]->value : "");
    }
    int64_t atts = make_sax_attributes(n, ns_aware);
    const char *uri = ns_aware ? (n->uri ? n->uri : "") : "";
    const char *local = ns_aware ? (n->local ? n->local : (n->name ? n->name : "")) : "";
    const char *qname = n->name ? n->name : "";
    sax_call_startElement(handler, uri, local, qname, atts);
    if (st->lexical_handler) {
      void *fn = sax_lookup(st->lexical_handler, "org/xml/sax/LexicalHandler", "startCDATA", "()V");
      (void)fn;
    }
    for (int i = 0; i < n->nchild; i++) sax_emit_node(n->children[i], st, handler, depth + 1);
    sax_call_endElement(handler, uri, local, qname);
    if (ns_aware) {
      for (int i = 0; i < n->nattr; i++) if (sax_is_ns_decl(n->attrs[i]))
        sax_call_endPrefixMapping(handler, sax_ns_decl_prefix(n->attrs[i]));
    }
  } else if (n->type == XN_TEXT) {
    if (n->nseg > 0) {
      for (int i = 0; i < n->nseg; i++) if (n->segs[i] && *n->segs[i])
        sax_call_characters(handler, n->segs[i], (int)strlen(n->segs[i]), 0);
    } else if (n->value && *n->value) sax_call_characters(handler, n->value, (int)strlen(n->value), 0);
  } else if (n->type == XN_CDATA) {
    if (n->value) {
      if (st->lexical_handler) {
        void *fn = sax_lookup(st->lexical_handler, "org/xml/sax/LexicalHandler", "startCDATA", "()V");
        if (fn) ((void (*)(int64_t))fn)(st->lexical_handler);
      }
      sax_call_characters(handler, n->value, (int)strlen(n->value), 0);
      if (st->lexical_handler) {
        void *fn = sax_lookup(st->lexical_handler, "org/xml/sax/LexicalHandler", "endCDATA", "()V");
        if (fn) ((void (*)(int64_t))fn)(st->lexical_handler);
      }
    }
  } else if (n->type == XN_COMMENT) {
    if (st->lexical_handler) {
      void *fn = sax_lookup(st->lexical_handler, "org/xml/sax/LexicalHandler", "comment", "([CII)V");
      (void)fn;
      sax_call_comment(st->lexical_handler, n->value ? n->value : "", (int)strlen(n->value ? n->value : ""));
    } else if (handler) {
      sax_call_comment(handler, n->value ? n->value : "", (int)strlen(n->value ? n->value : ""));
    }
  } else if (n->type == XN_PI) {
    sax_call_pi(handler, n->name, n->value ? n->value : "");
  } else if (n->type == XN_DOCUMENT || n->type == XN_FRAGMENT) {
    for (int i = 0; i < n->nchild; i++) sax_emit_node(n->children[i], st, handler, depth + 1);
  }
}
static void sax_emit_doc(XNode *doc, XReaderState *st, int64_t handler) {
  if (!handler) return;
  sax_call_startDocument(handler);
  for (int i = 0; i < doc->nchild; i++) if (doc->children[i]->type != XN_DOCTYPE) sax_emit_node(doc->children[i], st, handler, 0);
  sax_call_endDocument(handler);
}

/* ---------------------------------------------------------------- DOM ops */

static int node_index_child(XNode *p, XNode *c) {
  for (int i = 0; i < p->nchild; i++) if (p->children[i] == c) return i;
  return -1;
}
static XNode *node_from(int64_t v) { return node_of(v); }

static int64_t dom_impl_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  XNode *n = node_from(self);
  switch (op) {
  case XO_node_getNodeName: {
    if (!n) return 0;
    if (n->name) return S(n->name);
    if (n->type == XN_TEXT) return S("#text");
    return S("");
  }
  case XO_node_getNodeValue: {
    if (!n) return 0;
    if (n->type == XN_ELEMENT || n->type == XN_DOCUMENT || n->type == XN_DOCTYPE) return 0;
    return S(n->value ? n->value : "");
  }
  case XO_node_setNodeValue: {
    if (!n) return 0;
    char *v = jstr_c(a);
    if (n->type == XN_TEXT || n->type == XN_ATTR || n->type == XN_CDATA || n->type == XN_COMMENT || n->type == XN_PI) {
      n->value = xdup(v ? v : "");
    }
    return 0;
  }
  case XO_node_getNodeType: return n ? n->type : 0;
  case XO_node_getParentNode: return n ? wrap_node(n->parent) : 0;
  case XO_node_getChildNodes: {
    if (!n) return 0;
    XNode **arr = NULL;
    if (n->nchild) {
      arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)n->nchild);
      memcpy(arr, n->children, sizeof(XNode *) * (size_t)n->nchild);
    }
    return wrap_list_nodes(arr, n->nchild, NULL, 0);
  }
  case XO_node_getFirstChild: return (n && n->nchild) ? wrap_node(n->children[0]) : 0;
  case XO_node_getLastChild: return (n && n->nchild) ? wrap_node(n->children[n->nchild - 1]) : 0;
  case XO_node_getPreviousSibling: {
    if (!n || !n->parent) return 0;
    int i = node_index_child(n->parent, n);
    return i > 0 ? wrap_node(n->parent->children[i - 1]) : 0;
  }
  case XO_node_getNextSibling: {
    if (!n || !n->parent) return 0;
    int i = node_index_child(n->parent, n);
    return (i >= 0 && i + 1 < n->parent->nchild) ? wrap_node(n->parent->children[i + 1]) : 0;
  }
  case XO_node_getAttributes: {
    if (!n) return 0;
    if (n->type != XN_ELEMENT) return 0;
    XList *l = (XList *)GC_MALLOC(sizeof(XList));
    l->owner = n; l->attrs = 1; l->nodes = NULL; l->n = n->nattr;
    jc_class *k = jc_class_for_name("org/w3c/dom/NamedNodeMap");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    xsetstate(o, l);
    return o;
  }
  case XO_node_getOwnerDocument: {
    if (!n) return 0;
    if (n->type == XN_DOCUMENT) return 0;
    return wrap_node(doc_of_node(n));
  }
  case XO_node_insertBefore: {
    XNode *child = node_from(a), *ref = node_from(b);
    if (!n || !child) return 0;
    append_child_x(n, child, ref);
    return wrap_node(child);
  }
  case XO_node_replaceChild: {
    XNode *nw = node_from(a), *old = node_from(b);
    if (!n || !nw || !old) return 0;
    append_child_x(n, nw, old);
    xnode_remove_child(n, old);
    return wrap_node(old);
  }
  case XO_node_removeChild: {
    XNode *child = node_from(a);
    if (!n || !child) return 0;
    xnode_remove_child(n, child);
    return wrap_node(child);
  }
  case XO_node_appendChild: {
    XNode *child = node_from(a);
    if (!child) return 0;
    if (!n) jc_throw_null();
    xnode_add_child(n, child);
    return wrap_node(child);
  }
  case XO_node_hasChildNodes: return (n && n->nchild > 0) ? 1 : 0;
  case XO_node_cloneNode: return n ? wrap_node(xnode_clone(n, (int)a, doc_of_node(n))) : 0;
  case XO_node_normalize: normalize_node(n); return 0;
  case XO_node_getNamespaceURI: return (n && n->uri && *n->uri) ? S(n->uri) : 0;
  case XO_node_getPrefix: return (n && n->prefix) ? S(n->prefix) : 0;
  case XO_node_setPrefix: { if (n) n->prefix = xdup(jstr_c(a)); return 0; }
  case XO_node_getLocalName: return (n && n->local) ? S(n->local) : 0;
  case XO_node_hasAttributes: return (n && n->type == XN_ELEMENT && n->nattr > 0) ? 1 : 0;
  case XO_node_getTextContent: {
    if (!n) return 0;
    if (n->type == XN_DOCUMENT || n->type == XN_FRAGMENT) return 0;
    return S(xnode_string_value(n));
  }
  case XO_node_setTextContent: {
    if (!n) return 0;
    if (n->type == XN_TEXT || n->type == XN_ATTR || n->type == XN_CDATA || n->type == XN_COMMENT || n->type == XN_PI) {
      n->value = xdup(jstr_c(a) ? jstr_c(a) : "");
      return 0;
    }
    for (int i = n->nchild - 1; i >= 0; i--) xnode_remove_child(n, n->children[i]);
    char *v = jstr_c(a);
    if (v && *v) {
      XNode *t = xnode_new(XN_TEXT); t->name = xdup("#text"); t->value = xdup(v); t->doc = doc_of_node(n);
      xnode_add_child(n, t);
    }
    return 0;
  }
  case XO_node_isSameNode: return a == self ? 1 : 0;
  case XO_node_lookupNamespaceURI: {
    const char *pfx = jstr_c(a);
    const char *u = n ? xnode_lookup_ns(n, pfx, NULL) : NULL;
    return u ? S(u) : 0;
  }
  case XO_node_lookupPrefix: {
    const char *uri = jstr_c(a);
    for (XNode *cur = n; cur; cur = cur->parent) {
      if (cur->type != XN_ELEMENT) continue;
      for (int i = 0; i < cur->nattr; i++) {
        XNode *at = cur->attrs[i];
        if (streq(at->name, "xmlns")) { if (streq(at->value, uri)) return S(""); }
        else if (strncmp(at->name, "xmlns:", 6) == 0 && streq(at->value, uri)) return S(at->name + 6);
      }
    }
    return 0;
  }
  case XO_node_isDefaultNamespace: {
    const char *uri = jstr_c(a);
    const char *u = n ? xnode_lookup_ns(n, NULL, NULL) : NULL;
    return streq(u ? u : "", uri ? uri : "") ? 1 : 0;
  }
  case XO_node_getBaseURI: return S("");
  case XO_node_compareDocumentPosition: return 0;
  case XO_node_getFeature: return 0;
  case XO_node_getUserData: return 0;
  case XO_node_setUserData: return 0;
  case XO_elem_getTagName: return (n && n->name) ? S(n->name) : 0;
  case XO_elem_getAttribute: {
    const char *name = jstr_c(a);
    XNode *at = n ? xnode_attr(n, name ? name : "") : NULL;
    return S(at && at->value ? at->value : "");
  }
  case XO_elem_setAttribute: {
    if (!n) return 0;
    const char *name = jstr_c(a), *val = jstr_c(b);
    if (!name) throw_iae("null attribute");
    xnode_set_attr(n, name, val ? val : "");
    return 0;
  }
  case XO_elem_removeAttribute: { if (n) xnode_remove_attr(n, jstr_c(a)); return 0; }
  case XO_elem_hasAttribute: return (n && xnode_attr(n, jstr_c(a))) ? 1 : 0;
  case XO_elem_getAttributeNode: { XNode *at = n ? xnode_attr(n, jstr_c(a)) : NULL; return at ? wrap_node(at) : 0; }
  case XO_elem_setAttributeNode: case XO_elem_setAttributeNodeNS: {
    XNode *at = node_from(a);
    if (!n || !at) return 0;
    XNode *old = xnode_attr(n, at->name);
    if (old) xnode_remove_attr(n, at->name);
    at->parent = n; at->doc = doc_of_node(n);
    if (n->nattr == n->acap) {
      int nc = n->acap ? n->acap * 2 : 4;
      XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
      if (n->nattr) memcpy(arr, n->attrs, sizeof(XNode *) * (size_t)n->nattr);
      n->attrs = arr; n->acap = nc;
    }
    n->attrs[n->nattr++] = at;
    return old ? wrap_node(old) : 0;
  }
  case XO_elem_removeAttributeNode: {
    XNode *at = node_from(a);
    if (!n || !at) return 0;
    for (int i = 0; i < n->nattr; i++) if (n->attrs[i] == at) {
      memmove(&n->attrs[i], &n->attrs[i + 1], sizeof(XNode *) * (size_t)(n->nattr - i - 1));
      n->nattr--; at->parent = NULL; return wrap_node(at);
    }
    return 0;
  }
  case XO_elem_getElementsByTagName: {
    XList *l = (XList *)GC_MALLOC(sizeof(XList));
    l->nodes = NULL; l->n = 0; l->owner = NULL; l->attrs = 0;
    if (n) collect_desc(n, jstr_c(a), NULL, NULL, 0, l);
    return wrap_list_nodes(l->nodes, l->n, NULL, 0);
  }
  case XO_elem_getElementsByTagNameNS: {
    XList *l = (XList *)GC_MALLOC(sizeof(XList));
    l->nodes = NULL; l->n = 0; l->owner = NULL; l->attrs = 0;
    if (n) collect_desc(n, NULL, jstr_c(a), jstr_c(b), 1, l);
    return wrap_list_nodes(l->nodes, l->n, NULL, 0);
  }
  case XO_elem_getAttributeNS: {
    XNode *at = n ? xnode_attr_ns(n, jstr_c(a), jstr_c(b)) : NULL;
    return S(at && at->value ? at->value : "");
  }
  case XO_elem_setAttributeNS: {
    if (!n) return 0;
    const char *uri = jstr_c(a), *qname = jstr_c(b), *val = jstr_c(c);
    if (!qname) throw_iae("null attribute");
    XNode *at = xnode_attr(n, qname);
    if (!at) { xnode_set_attr(n, qname, val ? val : ""); at = xnode_attr(n, qname); }
    else at->value = xdup(val ? val : "");
    set_node_qname(at, uri, qname);
    return 0;
  }
  case XO_elem_removeAttributeNS: {
    if (!n) return 0;
    XNode *at = xnode_attr_ns(n, jstr_c(a), jstr_c(b));
    if (at) xnode_remove_attr(n, at->name);
    return 0;
  }
  case XO_elem_hasAttributeNS: return (n && xnode_attr_ns(n, jstr_c(a), jstr_c(b))) ? 1 : 0;
  case XO_elem_getAttributeNodeNS: { XNode *at = n ? xnode_attr_ns(n, jstr_c(a), jstr_c(b)) : NULL; return at ? wrap_node(at) : 0; }
  case XO_elem_setIdAttribute: case XO_elem_setIdAttributeNS: {
    XNode *at = n ? xnode_attr(n, jstr_c(a)) : NULL;
    if (at && c) at->is_id = 1;
    return 0;
  }
  case XO_elem_getSchemaTypeInfo: return 0;
  case XO_attr_getName: return (n && n->name) ? S(n->name) : 0;
  case XO_attr_getValue: return S(n && n->value ? n->value : "");
  case XO_attr_setValue: if (n) n->value = xdup(jstr_c(a) ? jstr_c(a) : ""); return 0;
  case XO_attr_getOwnerElement: return (n && n->parent) ? wrap_node(n->parent) : 0;
  case XO_attr_getSpecified: return n ? 1 : 0;
  case XO_attr_isId: return (n && n->is_id) ? 1 : 0;
  case XO_cdata_getData: return S(n && n->value ? n->value : "");
  case XO_cdata_setData: if (n) n->value = xdup(jstr_c(a) ? jstr_c(a) : ""); return 0;
  case XO_cdata_getLength: return (n && n->value) ? (int32_t)strlen(n->value) : 0;
  case XO_cdata_substringData: {
    if (!n) return 0;
    char *v = n->value ? n->value : "";
    int len = (int)strlen(v), st = (int)a, off = (int)b;
    if (st < 0 || off < 0 || st + off > len) throw_iae("substringData out of range");
    return S(xstrdup(v + st, off));
  }
  case XO_cdata_appendData: {
    if (!n) return 0;
    XBuf bb; buf_init(&bb); buf_put(&bb, n->value ? n->value : ""); buf_put(&bb, jstr_c(a));
    n->value = xdup(buf_str(&bb)); return 0;
  }
  case XO_cdata_insertData: {
    if (!n) return 0;
    char *v = n->value ? n->value : ""; int len = (int)strlen(v), off = (int)a;
    if (off < 0 || off > len) throw_iae("insertData offset");
    XBuf bb; buf_init(&bb); buf_putn(&bb, v, off); buf_put(&bb, jstr_c(b)); buf_put(&bb, v + off);
    n->value = xdup(buf_str(&bb)); return 0;
  }
  case XO_cdata_deleteData: {
    if (!n) return 0;
    char *v = n->value ? n->value : ""; int len = (int)strlen(v), off = (int)a, cnt = (int)b;
    if (off < 0 || cnt < 0 || off + cnt > len) throw_iae("deleteData range");
    XBuf bb; buf_init(&bb); buf_putn(&bb, v, off); buf_put(&bb, v + off + cnt);
    n->value = xdup(buf_str(&bb)); return 0;
  }
  case XO_cdata_replaceData: {
    if (!n) return 0;
    char *v = n->value ? n->value : ""; int len = (int)strlen(v), off = (int)a, cnt = (int)b;
    if (off < 0 || cnt < 0 || off + cnt > len) throw_iae("replaceData range");
    XBuf bb; buf_init(&bb); buf_putn(&bb, v, off); buf_put(&bb, jstr_c(c)); buf_put(&bb, v + off + cnt);
    n->value = xdup(buf_str(&bb)); return 0;
  }
  case XO_text_splitText: {
    if (!n) return 0;
    char *v = n->value ? n->value : ""; int len = (int)strlen(v), off = (int)a;
    if (off < 0 || off > len) throw_iae("splitText offset");
    XNode *t = xnode_new(XN_TEXT); t->name = xdup("#text"); t->value = xstrdup(v + off, len - off);
    t->doc = doc_of_node(n);
    n->value = xstrdup(v, off);
    if (n->parent) append_child_x(n->parent, t, n->parent->nchild ? NULL : NULL);
    return wrap_node(t);
  }
  case XO_text_getWholeText: return S(n && n->value ? n->value : "");
  case XO_text_isElementContentWhitespace: return 0;
  case XO_doc_getDocumentElement: return n ? wrap_node(first_element(n)) : 0;
  case XO_doc_getDoctype: {
    if (!n) return 0;
    for (int i = 0; i < n->nchild; i++) if (n->children[i]->type == XN_DOCTYPE) return wrap_node(n->children[i]);
    return 0;
  }
  case XO_doc_getImplementation: case XO_builder_getDOMImplementation: {
    jc_class *k = jc_class_for_name("org/w3c/dom/DOMImplementation");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, NULL); return o;
  }
  case XO_doc_createElement: case XO_doc_createElementNS: {
    XNode *doc = n && n->type == XN_DOCUMENT ? n : doc_of_node(n);
    const char *qname = op == XO_doc_createElementNS ? jstr_c(b) : jstr_c(a);
    const char *uri = op == XO_doc_createElementNS ? jstr_c(a) : "";
    if (!qname) throw_iae("null element name");
    XNode *el = xnode_new(XN_ELEMENT); set_node_qname(el, uri ? uri : "", qname); el->doc = doc;
    return wrap_node(el);
  }
  case XO_doc_createTextNode: case XO_doc_createComment: case XO_doc_createCDATASection: {
    int ty = op == XO_doc_createTextNode ? XN_TEXT : op == XO_doc_createComment ? XN_COMMENT : XN_CDATA;
    XNode *x = xnode_new(ty);
    x->name = xdup(ty == XN_TEXT ? "#text" : ty == XN_COMMENT ? "#comment" : "#cdata-section");
    x->value = xdup(jstr_c(a) ? jstr_c(a) : ""); x->doc = doc_of_node(n);
    return wrap_node(x);
  }
  case XO_doc_createProcessingInstruction: {
    XNode *x = xnode_new(XN_PI); x->name = xdup(jstr_c(a)); x->value = xdup(jstr_c(b) ? jstr_c(b) : "");
    x->doc = doc_of_node(n); return wrap_node(x);
  }
  case XO_doc_createAttribute: case XO_doc_createAttributeNS: {
    const char *qname = op == XO_doc_createAttributeNS ? jstr_c(b) : jstr_c(a);
    const char *uri = op == XO_doc_createAttributeNS ? jstr_c(a) : NULL;
    XNode *x = xnode_new(XN_ATTR); set_node_qname(x, uri, qname); x->value = xdup(""); x->specified = 1;
    x->doc = doc_of_node(n); return wrap_node(x);
  }
  case XO_doc_createDocumentFragment: {
    XNode *x = xnode_new(XN_FRAGMENT); x->name = xdup("#document-fragment"); x->doc = doc_of_node(n);
    return wrap_node(x);
  }
  case XO_doc_getElementsByTagName: case XO_doc_getElementsByTagNameNS: {
    XList *l = (XList *)GC_MALLOC(sizeof(XList)); l->nodes = NULL; l->n = 0; l->owner = NULL; l->attrs = 0;
    if (n) {
      if (op == XO_doc_getElementsByTagName) collect_desc(n, jstr_c(a), NULL, NULL, 0, l);
      else collect_desc(n, NULL, jstr_c(a), jstr_c(b), 1, l);
    }
    return wrap_list_nodes(l->nodes, l->n, NULL, 0);
  }
  case XO_doc_importNode: {
    XNode *src = node_from(a); if (!src) return 0;
    XNode *doc = n && n->type == XN_DOCUMENT ? n : doc_of_node(n);
    return wrap_node(xnode_clone(src, (int)b, doc));
  }
  case XO_doc_adoptNode: {
    XNode *src = node_from(a); if (!src) return 0;
    if (src->parent) xnode_remove_child(src->parent, src);
    XNode *doc = n && n->type == XN_DOCUMENT ? n : doc_of_node(n);
    src->doc = doc; return wrap_node(src);
  }
  case XO_doc_getElementById: return n ? wrap_node(find_id(n, jstr_c(a))) : 0;
  case XO_doc_renameNode: {
    XNode *src = node_from(a); if (!src) return 0;
    set_node_qname(src, jstr_c(b), jstr_c(c)); return wrap_node(src);
  }
  case XO_doc_normalizeDocument: normalize_node(n); return 0;
  case XO_domimpl_createDocument: {
    int64_t docObj = make_doc(); XNode *doc = node_of(docObj);
    const char *uri = jstr_c(a), *qname = jstr_c(b);
    if (qname && *qname) {
      XNode *el = xnode_new(XN_ELEMENT); set_node_qname(el, uri ? uri : "", qname); el->doc = doc;
      xnode_add_child(doc, el);
    }
    return docObj;
  }
  case XO_domimpl_hasFeature: return 1;
  case XO_nodelist_getLength: { XList *l = list_of(self); return l ? l->n : 0; }
  case XO_nodelist_item: { XList *l = list_of(self); int i = (int)a; return (l && i >= 0 && i < l->n) ? wrap_node(l->nodes[i]) : 0; }
  case XO_nnm_getLength: { XList *l = list_of(self); return (l && l->owner) ? l->owner->nattr : 0; }
  case XO_nnm_item: {
    XList *l = list_of(self); int i = (int)a;
    if (!l || !l->owner || i < 0 || i >= l->owner->nattr) return 0;
    return wrap_node(l->owner->attrs[i]);
  }
  case XO_nnm_getNamedItem: {
    XList *l = list_of(self); if (!l || !l->owner) return 0;
    XNode *at = xnode_attr(l->owner, jstr_c(a)); return at ? wrap_node(at) : 0;
  }
  case XO_nnm_getNamedItemNS: {
    XList *l = list_of(self); if (!l || !l->owner) return 0;
    XNode *at = xnode_attr_ns(l->owner, jstr_c(a), jstr_c(b)); return at ? wrap_node(at) : 0;
  }
  case XO_nnm_setNamedItem: case XO_nnm_setNamedItemNS: {
    XList *l = list_of(self); XNode *at = node_from(a);
    if (!l || !l->owner || !at) return 0;
    XNode *owner = l->owner;
    XNode *old = at->uri && *at->uri ? xnode_attr_ns(owner, at->uri, at->local) : xnode_attr(owner, at->name);
    if (old) xnode_remove_attr(owner, old->name);
    at->parent = owner; at->doc = doc_of_node(owner);
    if (owner->nattr == owner->acap) {
      int nc = owner->acap ? owner->acap * 2 : 4;
      XNode **arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
      if (owner->nattr) memcpy(arr, owner->attrs, sizeof(XNode *) * (size_t)owner->nattr);
      owner->attrs = arr; owner->acap = nc;
    }
    owner->attrs[owner->nattr++] = at;
    return old ? wrap_node(old) : 0;
  }
  case XO_nnm_removeNamedItem: case XO_nnm_removeNamedItemNS: {
    XList *l = list_of(self); if (!l || !l->owner) return 0;
    XNode *at = op == XO_nnm_removeNamedItem ? xnode_attr(l->owner, jstr_c(a)) : xnode_attr_ns(l->owner, jstr_c(a), jstr_c(b));
    if (!at) return 0;
    xnode_remove_attr(l->owner, at->name);
    return wrap_node(at);
  }
  case XO_doc_getXmlEncoding: case XO_doc_getInputEncoding: return S("UTF-8");
  case XO_doc_getXmlVersion: return S("1.0");
  case XO_doc_getXmlStandalone: return 0;
  case XO_domexc_getCode: return 0;
  }
  *done = 0;
  return 0;
}

/* ---------------------------------------------------------- parser/SAX ops */

static XReaderState *reader_state(int64_t o) { return o ? (XReaderState *)xstate(o) : NULL; }
static XFactoryState *factory_state(int64_t o) { return o ? (XFactoryState *)xstate(o) : NULL; }
static void copy_factory_to_reader(XFactoryState *f, XReaderState *r) {
  if (!f || !r) return;
  r->ns_aware = f->ns_aware; r->validating = f->validating; r->coalescing = f->coalescing;
  r->ignoring_comments = f->ignoring_comments; r->ignore_ws = f->ignore_ws;
  r->expand_entities = f->expand_entities; r->xinclude = f->xinclude; r->schema = f->schema;
}
static int64_t new_reader_obj(const char *cls, XFactoryState *f) {
  jc_class *k = jc_class_for_name(cls);
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  XReaderState *r = (XReaderState *)GC_MALLOC(sizeof(XReaderState));
  memset(r, 0, sizeof *r);
  copy_factory_to_reader(f, r);
  xsetstate(o, r);
  return o;
}
static int64_t new_factory_obj(const char *cls) {
  jc_class *k = jc_class_for_name(cls);
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  XFactoryState *f = (XFactoryState *)GC_MALLOC(sizeof(XFactoryState));
  memset(f, 0, sizeof *f);
  xsetstate(o, f);
  return o;
}
static void reader_parse_bytes(XReaderState *st, const char *data, int len, const char *sysid) {
  char *emsg = NULL; int el = 0, ec = 0;
  XNode *doc = xml_parse(data, len, st ? st->ns_aware : 0, st ? !st->ignoring_comments : 1, &el, &ec, &emsg);
  if (!doc) {
    throw_parse_exc_eh(st ? st->error_handler : 0, el, ec, emsg ? emsg : "XML parse error");
  }
  if (doc) doc->value = xdup(sysid ? sysid : "");
  if (st && st->content_handler) sax_emit_doc(doc, st, st->content_handler);
  doc->jobj = 0;
  if (st && st->content_handler == 0) {
    /* DocumentBuilder style: stash document on the state receiver after return via caller. */
  }
  /* Keep parsed doc alive via a temporary hidden reference. */
  st->locator = (int64_t)(intptr_t)doc;
}
static int64_t reader_parse_doc(XReaderState *st, const char *data, int len, const char *sysid) {
  char *emsg = NULL; int el = 0, ec = 0;
  XNode *doc = xml_parse(data, len, st ? st->ns_aware : 0, st ? !st->ignoring_comments : 1, &el, &ec, &emsg);
  if (!doc) throw_parse_exc_eh(st ? st->error_handler : 0, el, ec, emsg ? emsg : "XML parse error");
  if (st && st->content_handler) sax_emit_doc(doc, st, st->content_handler);
  doc->jobj = 0;
  return wrap_node(doc);
}
static void reader_do_parse_doc_into(XReaderState *st, const char *data, int len, int64_t *outDoc) {
  char *emsg = NULL; int el = 0, ec = 0;
  XNode *doc = xml_parse(data, len, st ? st->ns_aware : 0, st ? !st->ignoring_comments : 1, &el, &ec, &emsg);
  if (!doc) throw_parse_exc_eh(st ? st->error_handler : 0, el, ec, emsg ? emsg : "XML parse error");
  if (st && st->schema) validate_doc_with_schema((XSchema *)xstate(st->schema), doc, st->error_handler);
  if (st && st->coalescing) normalize_node(doc);
  if (st && st->content_handler) sax_emit_doc(doc, st, st->content_handler);
  doc->jobj = 0;
  *outDoc = wrap_node(doc);
}
static int64_t parse_source_to_doc(XReaderState *st, int64_t isrc) {
  char *data = NULL; int len = 0;
  read_input_source(isrc, &data, &len);
  int64_t out = 0;
  reader_do_parse_doc_into(st, data, len, &out);
  return out;
}
static int64_t parse_stream_to_doc(XReaderState *st, int64_t stream) {
  char *data = NULL; int len = 0;
  read_stream_all(stream, &data, &len);
  int64_t out = 0; reader_do_parse_doc_into(st, data, len, &out); return out;
}
static int64_t parse_file_to_doc(XReaderState *st, const char *path) {
  char *data = NULL; int len = 0;
  read_file_all(path, &data, &len);
  int64_t out = 0; reader_do_parse_doc_into(st, data, len, &out); return out;
}
static int64_t parse_sax_any(XReaderState *st, int64_t handler, const char *data, int len) {
  if (handler) st->content_handler = handler;
  char *emsg = NULL; int el = 0, ec = 0;
  XNode *doc = xml_parse(data, len, st->ns_aware, !st->ignoring_comments, &el, &ec, &emsg);
  if (!doc) throw_parse_exc_eh(st->error_handler, el, ec, emsg ? emsg : "XML parse error");
  if (st->schema) validate_doc_with_schema((XSchema *)xstate(st->schema), doc, st->error_handler);
  if (st->coalescing) normalize_node(doc);
  sax_emit_doc(doc, st, st->content_handler);
  return 0;
}
static int64_t parse_sax_isrc(XReaderState *st, int64_t isrc, int64_t handler) {
  char *data = NULL; int len = 0;
  read_input_source(isrc, &data, &len);
  return parse_sax_any(st, handler, data, len);
}
static int64_t parse_sax_file(XReaderState *st, const char *path, int64_t handler) {
  char *data = NULL; int len = 0;
  read_file_all(path, &data, &len);
  return parse_sax_any(st, handler, data, len);
}
static int64_t parse_sax_stream(XReaderState *st, int64_t stream, int64_t handler) {
  char *data = NULL; int len = 0;
  read_stream_all(stream, &data, &len);
  return parse_sax_any(st, handler, data, len);
}

static XLoc *any_loc(int64_t self) {
  if (!self) return NULL;
  jc_class *k = jc_class_of(self);
  if (k && (strcmp(k->name, "org/xml/sax/SAXParseException") == 0)) return get_exc_loc(self);
  return (XLoc *)xstate(self);
}

static int64_t parser_sax_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_xml_struct_noop: return 0;
  case XO_exc_init_msg: {
    char *msg = a ? jstr_c(a) : "";
    jc_throwable_init(self, msg ? S(msg) : 0);
    return 0;
  }
  case XO_xpath_exception_init: {
    *(int16_t *)((char *)(intptr_t)self + 40) = (int16_t)a;
    jc_throwable_init(self, b ? S(jstr_c(b)) : 0);
    return 0;
  }
  case XO_exc_init_msg_cause: {
    char *msg = a ? jstr_c(a) : "";
    int64_t cause = b;
    if (!cause && a && jc_class_of(a) && strstr(jc_class_of(a)->name, "Exception")) cause = a;
    if (cause) jc_throwable_init_cause(self, msg ? S(msg) : 0, cause);
    else jc_throwable_init(self, msg ? S(msg) : 0);
    return 0;
  }
  case XO_exc_getMessage2: return jc_throwable_getMessage(self);
  case XO_exc_getCause2: {
    int64_t v = jc_throwable_getCause(self);
    return v;
  }
  case XO_exc_toString2: return jc_throwable_to_string(self);
  case XO_sax_inputsource_init0: { XInputSource *s = (XInputSource *)GC_MALLOC(sizeof(XInputSource)); memset(s,0,sizeof *s); xsetstate(self,s); return 0; }
  case XO_sax_inputsource_init_sysid: { XInputSource *s = (XInputSource *)GC_MALLOC(sizeof(XInputSource)); memset(s,0,sizeof *s); s->sys=a; xsetstate(self,s); return 0; }
  case XO_sax_inputsource_init_stream: { XInputSource *s = (XInputSource *)GC_MALLOC(sizeof(XInputSource)); memset(s,0,sizeof *s); s->stream=a; xsetstate(self,s); return 0; }
  case XO_sax_inputsource_init_reader: { XInputSource *s = (XInputSource *)GC_MALLOC(sizeof(XInputSource)); memset(s,0,sizeof *s); s->reader=a; xsetstate(self,s); return 0; }
  case XO_sax_inputsource_setPublicId: { isrc_of(self)->pub=a; return 0; }
  case XO_sax_inputsource_getPublicId: { return isrc_of(self)->pub; }
  case XO_sax_inputsource_setSystemId: { isrc_of(self)->sys=a; return 0; }
  case XO_sax_inputsource_getSystemId: { return isrc_of(self)->sys; }
  case XO_sax_inputsource_setEncoding: { isrc_of(self)->enc=a; return 0; }
  case XO_sax_inputsource_getEncoding: { return isrc_of(self)->enc; }
  case XO_sax_inputsource_setByteStream: { isrc_of(self)->stream=a; return 0; }
  case XO_sax_inputsource_getByteStream: { return isrc_of(self)->stream; }
  case XO_sax_inputsource_setCharacterStream: { isrc_of(self)->reader=a; return 0; }
  case XO_sax_inputsource_getCharacterStream: { return isrc_of(self)->reader; }
  case XO_sax_attrs_getLength: { XList *l = list_of(self); return (l && l->owner) ? l->owner->nattr : (l ? l->n : 0); }
  case XO_sax_attrs_getValue_i: {
    XList *l = list_of(self); int i = (int)a;
    if (!l || !l->owner || i < 0 || i >= l->owner->nattr) return 0;
    return S(l->owner->attrs[i]->value ? l->owner->attrs[i]->value : "");
  }
  case XO_sax_attrs_getQName_i: {
    XList *l = list_of(self); int i = (int)a;
    if (!l || !l->owner || i < 0 || i >= l->owner->nattr) return 0;
    return S(l->owner->attrs[i]->name);
  }
  case XO_sax_attrs_getType_i: case XO_sax_attrs_getType_name: case XO_sax_attrs_getType_ns: return S("CDATA");
  case XO_sax_attrs_getValue_name: {
    XList *l = list_of(self); if (!l || !l->owner) return 0;
    XNode *at = xnode_attr(l->owner, jstr_c(a)); return at ? S(at->value) : 0;
  }
  case XO_sax_attrs_getValue_ns: {
    XList *l = list_of(self); if (!l || !l->owner) return 0;
    XNode *at = xnode_attr_ns(l->owner, jstr_c(a), jstr_c(b)); return at ? S(at->value) : 0;
  }
  case XO_sax_attrs_getIndex_name: {
    XList *l = list_of(self); if (!l || !l->owner) return -1;
    for (int i = 0; i < l->owner->nattr; i++) if (streq(l->owner->attrs[i]->name, jstr_c(a))) return i;
    return -1;
  }
  case XO_sax_attrs_getIndex_ns: {
    XList *l = list_of(self); if (!l || !l->owner) return -1;
    for (int i = 0; i < l->owner->nattr; i++) {
      XNode *at = l->owner->attrs[i];
      if (streq(at->local ? at->local : at->name, jstr_c(b)) && streq(at->uri ? at->uri : "", jstr_c(a))) return i;
    }
    return -1;
  }
  case XO_sax_attrs_getLocalName_i: {
    XList *l = list_of(self); int i = (int)a;
    if (!l || !l->owner || i < 0 || i >= l->owner->nattr) return 0;
    return S(l->owner->attrs[i]->local ? l->owner->attrs[i]->local : l->owner->attrs[i]->name);
  }
  case XO_sax_attrs_getURI_i: {
    XList *l = list_of(self); int i = (int)a;
    if (!l || !l->owner || i < 0 || i >= l->owner->nattr) return 0;
    return S(l->owner->attrs[i]->uri ? l->owner->attrs[i]->uri : "");
  }
  case XO_sax_locator_getPublicId: case XO_sax_locator_getSystemId:
  case XO_sax_locator_getLineNumber: case XO_sax_locator_getColumnNumber: {
    XLoc *l = any_loc(self);
    if (op == XO_sax_locator_getPublicId) return (l && l->publicId) ? S(l->publicId) : 0;
    if (op == XO_sax_locator_getSystemId) return (l && l->systemId) ? S(l->systemId) : 0;
    if (!l) return op == XO_sax_locator_getLineNumber ? -1 : -1;
    return op == XO_sax_locator_getLineNumber ? l->line : l->col;
  }
  case XO_sax_default_resolveEntity: return 0;
  case XO_sax_default_error: if (a) jc_throw(a); return 0;
  case XO_doc_factory_newInstance: case XO_doc_factory_newInstance_uri: case XO_doc_factory_newDefaultInstance:
    return new_factory_obj("javax/xml/parsers/DocumentBuilderFactory");
  case XO_doc_factory_newDocumentBuilder: return new_reader_obj("javax/xml/parsers/DocumentBuilder", factory_state(self));
  case XO_doc_factory_setNamespaceAware: { factory_state(self)->ns_aware = a != 0; return 0; }
  case XO_doc_factory_isNamespaceAware: return factory_state(self)->ns_aware;
  case XO_doc_factory_setValidating: { factory_state(self)->validating = a != 0; return 0; }
  case XO_doc_factory_isValidating: return factory_state(self)->validating;
  case XO_doc_factory_setCoalescing: { factory_state(self)->coalescing = a != 0; return 0; }
  case XO_doc_factory_isCoalescing: return factory_state(self)->coalescing;
  case XO_doc_factory_setIgnoringComments: { factory_state(self)->ignoring_comments = a != 0; return 0; }
  case XO_doc_factory_isIgnoringComments: return factory_state(self)->ignoring_comments;
  case XO_doc_factory_setIgnoringElementContentWhitespace: { factory_state(self)->ignore_ws = a != 0; return 0; }
  case XO_doc_factory_isIgnoringElementContentWhitespace: return factory_state(self)->ignore_ws;
  case XO_doc_factory_setExpandEntityReferences: { factory_state(self)->expand_entities = a != 0; return 0; }
  case XO_doc_factory_isExpandEntityReferences: return factory_state(self)->expand_entities;
  case XO_doc_factory_setXIncludeAware: { factory_state(self)->xinclude = a != 0; return 0; }
  case XO_doc_factory_isXIncludeAware: return factory_state(self)->xinclude;
  case XO_doc_factory_setFeature: return 0;
  case XO_doc_factory_getFeature: return 1;
  case XO_doc_factory_setAttribute: return 0;
  case XO_doc_factory_getAttribute: return 0;
  case XO_doc_factory_setSchema: { factory_state(self)->schema = a; return 0; }
  case XO_doc_factory_getSchema: return factory_state(self)->schema;
  case XO_builder_newDocument: return make_doc();
  case XO_builder_parse_inputsource: return parse_source_to_doc(reader_state(self), a);
  case XO_builder_parse_stream: return parse_stream_to_doc(reader_state(self), a);
  case XO_builder_parse_string: { const char *p = jstr_c(a); return parse_file_to_doc(reader_state(self), p); }
  case XO_builder_parse_file: { const char *p = jstr_c(jc_file_getPath(a)); return parse_file_to_doc(reader_state(self), p); }
  case XO_builder_isNamespaceAware: return reader_state(self)->ns_aware;
  case XO_builder_isValidating: return reader_state(self)->validating;
  case XO_builder_setFeature: return 0;
  case XO_builder_getFeature: return 1;
  case XO_builder_getDOMImplementation: {
    jc_class *k = jc_class_for_name("org/w3c/dom/DOMImplementation");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, NULL); return o;
  }
  case XO_sax_factory_newInstance: return new_factory_obj("javax/xml/parsers/SAXParserFactory");
  case XO_sax_factory_newSAXParser: return new_reader_obj("javax/xml/parsers/SAXParser", factory_state(self));
  case XO_sax_factory_setNamespaceAware: { factory_state(self)->ns_aware = a != 0; return 0; }
  case XO_sax_factory_isNamespaceAware: return factory_state(self)->ns_aware;
  case XO_sax_factory_setValidating: { factory_state(self)->validating = a != 0; return 0; }
  case XO_sax_factory_isValidating: return factory_state(self)->validating;
  case XO_sax_factory_setFeature: return 0;
  case XO_sax_factory_getFeature: return 1;
  case XO_sax_factory_setXIncludeAware: { factory_state(self)->xinclude = a != 0; return 0; }
  case XO_sax_factory_setSchema: { factory_state(self)->schema = a; return 0; }
  case XO_sax_parser_parse_inputsource: return parse_sax_isrc(reader_state(self), a, b);
  case XO_sax_parser_parse_string: return parse_sax_file(reader_state(self), jstr_c(a), b);
  case XO_sax_parser_parse_file: return parse_sax_file(reader_state(self), jstr_c(jc_file_getPath(a)), b);
  case XO_sax_parser_parse_stream: return parse_sax_stream(reader_state(self), a, b);
  case XO_sax_parser_getXMLReader: {
    jc_class *k = jc_class_for_name("org/xml/sax/XMLReader");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    XReaderState *src = reader_state(self);
    XReaderState *r = (XReaderState *)GC_MALLOC(sizeof(XReaderState));
    if (src) memcpy(r, src, sizeof *r); else memset(r, 0, sizeof *r);
    xsetstate(o, r); return o;
  }
  case XO_sax_parser_getProperty: return 0;
  case XO_sax_parser_setProperty: {
    char *name = jstr_c(a);
    if (name && strstr(name, "lexical-handler")) reader_state(self)->lexical_handler = b;
    return 0;
  }
  case XO_sax_parser_isNamespaceAware: return reader_state(self)->ns_aware;
  case XO_sax_parser_isValidating: return reader_state(self)->validating;
  case XO_sax_parser_setFeature: return 0;
  case XO_sax_parser_getFeature: return 1;
  case XO_sax_parser_reset: return 0;
  case XO_xmlreader_parse: return parse_sax_isrc(reader_state(self), a, 0);
  case XO_xmlreader_parse_systemId: return parse_sax_file(reader_state(self), jstr_c(a), 0);
  case XO_xmlreader_setContentHandler: { reader_state(self)->content_handler = a; return 0; }
  case XO_xmlreader_getContentHandler: return reader_state(self)->content_handler;
  case XO_xmlreader_setErrorHandler: { reader_state(self)->error_handler = a; return 0; }
  case XO_xmlreader_getErrorHandler: return reader_state(self)->error_handler;
  case XO_xmlreader_setDTDHandler: { reader_state(self)->dtd_handler = a; return 0; }
  case XO_xmlreader_setEntityResolver: { reader_state(self)->entity_resolver = a; return 0; }
  case XO_xmlreader_setFeature: return 0;
  case XO_xmlreader_getFeature: return 1;
  case XO_xmlreader_setProperty: {
    char *name = jstr_c(a);
    if (name && strstr(name, "lexical-handler")) reader_state(self)->lexical_handler = b;
    return 0;
  }
  case XO_xmlreader_getProperty: {
    char *name = jstr_c(a);
    if (name && strstr(name, "lexical-handler")) return reader_state(self)->lexical_handler;
    return 0;
  }
  }
  *done = 0;
  return 0;
}

/* ---------------------------------------------------------------- StAX/QName */

typedef struct { char *ns, *local, *prefix; } XQName;
typedef struct {
  XNode *doc; XNode **nodes; int *types; int nevent, idx; int ns_aware; int closed;
} XStaxReader;
typedef struct {
  int64_t writer, stream;
  XBuf out;
  char **stack; int depth, scap;
  int start_open; /* current start tag has no '>' yet */
  char *start_name;
  int closed;
} XStaxWriter;

static int64_t make_qname_obj(const char *ns, const char *local, const char *prefix) {
  jc_class *k = jc_class_for_name("javax/xml/namespace/QName");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  XQName *q = (XQName *)GC_MALLOC(sizeof(XQName));
  q->ns = xdup(ns ? ns : ""); q->local = xdup(local ? local : ""); q->prefix = xdup(prefix);
  xsetstate(o, q);
  return o;
}
static XQName *qname_of(int64_t o) { return o ? (XQName *)xstate(o) : NULL; }
static void stax_push_event(XStaxReader *r, int type, XNode *n, int *cap) {
  if (r->nevent == *cap) {
    int nc = *cap ? *cap * 2 : 32;
    XNode **nn = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
    int *nt = (int *)GC_MALLOC(sizeof(int) * (size_t)nc);
    if (r->nevent) { memcpy(nn, r->nodes, sizeof(XNode *) * (size_t)r->nevent); memcpy(nt, r->types, sizeof(int) * (size_t)r->nevent); }
    r->nodes = nn; r->types = nt; *cap = nc;
  }
  r->nodes[r->nevent] = n; r->types[r->nevent] = type; r->nevent++;
}
static void stax_flatten(XStaxReader *r, XNode *n, int *cap) {
  if (!n) return;
  if (n->type == XN_DOCUMENT) {
    for (int i = 0; i < n->nchild; i++) {
      XNode *c = n->children[i];
      if (c->type == XN_DOCTYPE) stax_push_event(r, 11, c, cap);
      else if (c->type != XN_COMMENT) stax_flatten(r, c, cap);
    }
    return;
  }
  if (n->type == XN_ELEMENT) {
    stax_push_event(r, 1, n, cap);
    for (int i = 0; i < n->nchild; i++) stax_flatten(r, n->children[i], cap);
    stax_push_event(r, 2, n, cap);
  } else if (n->type == XN_TEXT) {
    if (n->nseg > 1) {
      for (int i = 0; i < n->nseg; i++) {
        if (!n->segs[i] || !*n->segs[i]) continue;
        XNode *sn = xnode_new(XN_TEXT);
        sn->name = xdup("#text"); sn->value = xdup(n->segs[i]);
        sn->doc = n->doc; sn->parent = n->parent; sn->line = n->line; sn->col = n->col;
        stax_push_event(r, 4, sn, cap);
      }
    } else if (n->value && *n->value) stax_push_event(r, 4, n, cap);
  } else if (n->type == XN_CDATA) {
    stax_push_event(r, 4, n, cap);
  } else if (n->type == XN_COMMENT) {
    stax_push_event(r, 5, n, cap);
  } else if (n->type == XN_PI) {
    stax_push_event(r, 3, n, cap);
  }
}
static int64_t stax_new_reader(const char *data, int len, int ns_aware, const char *sysid) {
  char *emsg = NULL; int el = 0, ec = 0;
  XNode *doc = xml_parse(data, len, ns_aware, 1, &el, &ec, &emsg);
  if (!doc) {
    jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamException");
    jc_throw_class(k, emsg ? emsg : "XML parse error");
  }
  XStaxReader *r = (XStaxReader *)GC_MALLOC(sizeof(XStaxReader));
  memset(r, 0, sizeof *r);
  r->doc = doc; r->ns_aware = ns_aware;
  int cap = 0;
  stax_push_event(r, 7, doc, &cap);
  for (int i = 0; i < doc->nchild; i++) if (doc->children[i]->type != XN_DOCTYPE) stax_flatten(r, doc->children[i], &cap);
  stax_push_event(r, 8, doc, &cap);
  r->idx = 0;
  jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamReader");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  xsetstate(o, r);
  (void)sysid;
  return o;
}
static XStaxReader *stax_reader_of(int64_t o) { return o ? (XStaxReader *)xstate(o) : NULL; }
static XNode *stax_cur_node(XStaxReader *r) {
  if (!r || r->idx < 0 || r->idx >= r->nevent) return NULL;
  return r->nodes[r->idx];
}
static int stax_cur_type(XStaxReader *r) {
  if (!r || r->idx < 0 || r->idx >= r->nevent) return 8;
  return r->types[r->idx];
}
static XNode *stax_attr_at(XNode *el, int idx) {
  if (!el || el->type != XN_ELEMENT) return NULL;
  int k = 0;
  for (int i = 0; i < el->nattr; i++) {
    XNode *a = el->attrs[i];
    if (streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0) continue;
    if (k++ == idx) return a;
  }
  return NULL;
}
static int stax_attr_count(XNode *el) {
  if (!el || el->type != XN_ELEMENT) return 0;
  int k = 0;
  for (int i = 0; i < el->nattr; i++) {
    XNode *a = el->attrs[i];
    if (streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0) continue;
    k++;
  }
  return k;
}
static int stax_ns_count(XNode *el) {
  if (!el || el->type != XN_ELEMENT) return 0;
  int k = 0;
  for (int i = 0; i < el->nattr; i++) {
    XNode *a = el->attrs[i];
    if (streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0) k++;
  }
  return k;
}
static XNode *stax_ns_at(XNode *el, int idx) {
  if (!el) return NULL;
  int k = 0;
  for (int i = 0; i < el->nattr; i++) {
    XNode *a = el->attrs[i];
    if (!(streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0)) continue;
    if (k++ == idx) return a;
  }
  return NULL;
}
static jc_array *utf8_to_chars_arr(const char *s, int n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[C"), n > 0 ? n : 1, 2);
  uint16_t *u = (uint16_t *)a->data;
  int out = 0;
  for (int i = 0; i < n && s[i];) {
    unsigned char c = (unsigned char)s[i++];
    uint32_t cp = c;
    if (c >= 0xF0 && i + 2 < n) { cp = ((c & 7) << 18) | ((s[i] & 0x3F) << 12) | ((s[i+1] & 0x3F) << 6) | (s[i+2] & 0x3F); i += 3; }
    else if (c >= 0xE0 && i + 1 < n) { cp = ((c & 0xF) << 12) | ((s[i] & 0x3F) << 6) | (s[i+1] & 0x3F); i += 2; }
    else if (c >= 0xC0 && i < n) { cp = ((c & 0x1F) << 6) | (s[i] & 0x3F); i++; }
    if (cp < 0x10000) u[out++] = (uint16_t)cp;
    else { cp -= 0x10000; u[out++] = (uint16_t)(0xD800 + (cp >> 10)); u[out++] = (uint16_t)(0xDC00 + (cp & 0x3FF)); }
  }
  a->length = out;
  return a;
}
static void wr_append_cdata(XBuf *b, const char *s) {
  if (!s) return;
  for (; *s; s++) {
    if (*s == '&') buf_put(b, "&amp;");
    else if (*s == '<') buf_put(b, "&lt;");
    else if (*s == '>') buf_put(b, "&gt;");
    else buf_putc(b, *s);
  }
}
static void wr_append_attr(XBuf *b, const char *s) {
  if (!s) return;
  for (; *s; s++) {
    if (*s == '&') buf_put(b, "&amp;");
    else if (*s == '<') buf_put(b, "&lt;");
    else if (*s == '"') buf_put(b, "&quot;");
    else if (*s == '\n') buf_put(b, "&#10;");
    else if (*s == '\r') buf_put(b, "&#13;");
    else buf_putc(b, *s);
  }
}
static void stax_writer_close_start(XStaxWriter *w) {
  if (w->start_open) { buf_putc(&w->out, '>'); w->start_open = 0; }
}
static void stax_writer_flush_out(XStaxWriter *w) {
  if (w->out.len <= 0) return;
  if (w->writer) {
    jc_writer_write_str(w->writer, S(w->out.p ? w->out.p : ""));
    jc_writer_flush(w->writer);
  } else if (w->stream) {
    jc_stream_write_bytes(w->stream, w->out.p, w->out.len);
  }
  w->out.len = 0;
}
static void stax_writer_push(XStaxWriter *w, const char *name) {
  if (w->depth == w->scap) {
    int nc = w->scap ? w->scap * 2 : 8;
    char **ns = (char **)GC_MALLOC(sizeof(char *) * (size_t)nc);
    if (w->depth) memcpy(ns, w->stack, sizeof(char *) * (size_t)w->depth);
    w->stack = ns; w->scap = nc;
  }
  w->stack[w->depth++] = xdup(name ? name : "");
}
static const char *stax_writer_top(XStaxWriter *w) {
  return w->depth > 0 ? w->stack[w->depth - 1] : "";
}
static void stax_writer_start(XStaxWriter *w, const char *prefix, const char *local, const char *ns) {
  stax_writer_close_start(w);
  if (w->out.len == 0) {
    /* writer output should not automatically add declaration unless requested */
  }
  XBuf b; buf_init(&b);
  if (prefix && *prefix) { buf_put(&b, prefix); buf_putc(&b, ':'); }
  buf_put(&b, local ? local : "");
  char *qn = xdup(buf_str(&b));
  buf_putc(&w->out, '<'); buf_put(&w->out, qn);
  (void)ns;
  w->start_open = 1;
  stax_writer_push(w, qn);
}

static int64_t stax_qname_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_qname_init_local: {
    XQName *q = (XQName *)GC_MALLOC(sizeof(XQName)); q->ns = xdup(""); q->local = xdup(jstr_c(a)); q->prefix = NULL;
    xsetstate(self, q); return 0;
  }
  case XO_qname_init_ns: {
    XQName *q = (XQName *)GC_MALLOC(sizeof(XQName)); q->ns = xdup(jstr_c(a)); q->local = xdup(jstr_c(b)); q->prefix = NULL;
    xsetstate(self, q); return 0;
  }
  case XO_qname_init_prefix: {
    XQName *q = (XQName *)GC_MALLOC(sizeof(XQName)); q->prefix = xdup(jstr_c(a)); q->ns = xdup(jstr_c(b)); q->local = xdup(jstr_c(c));
    xsetstate(self, q); return 0;
  }
  case XO_qname_getNamespaceURI: { XQName *q = qname_of(self); return S(q && q->ns ? q->ns : ""); }
  case XO_qname_getLocalPart: { XQName *q = qname_of(self); return S(q && q->local ? q->local : ""); }
  case XO_qname_getPrefix: { XQName *q = qname_of(self); return S(q && q->prefix ? q->prefix : ""); }
  case XO_qname_toString: {
    XQName *q = qname_of(self); if (!q) return 0;
    XBuf b; buf_init(&b);
    if (q->ns && *q->ns) { buf_putc(&b, '{'); buf_put(&b, q->ns); buf_putc(&b, '}'); }
    buf_put(&b, q->local ? q->local : ""); return S(buf_str(&b));
  }
  case XO_qname_equals: {
    XQName *x = qname_of(self), *y = qname_of(a);
    if (!x || !y) return 0;
    return streq(x->ns, y->ns) && streq(x->local, y->local) && streq(x->prefix, y->prefix) ? 1 : 0;
  }
  case XO_qname_hashCode: {
    XQName *q = qname_of(self); if (!q) return 0;
    unsigned h = 0;
    const char *parts[3] = {q->ns, q->local, q->prefix};
    for (int k = 0; k < 3; k++) for (const char *p = parts[k]; p && *p; p++) h = h * 31 + (unsigned char)*p;
    return (int32_t)h;
  }
  case XO_qname_valueOf: {
    char *s = jstr_c(a);
    if (!s) throw_iae("null qname");
    if (s[0] == '{') {
      char *end = strchr(s, '}');
      if (end) return make_qname_obj(xstrdup(s + 1, (int)(end - s - 1)), end + 1, NULL);
    }
    return make_qname_obj("", s, NULL);
  }
  }
  *done = 0; return 0;
}

static int64_t stax_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_stax_in_factory_newInstance: case XO_stax_in_factory_newFactory: case XO_xmlin_newDefault: {
    int64_t o = new_factory_obj("javax/xml/stream/XMLInputFactory");
    ((XFactoryState *)xstate(o))->ns_aware = 1;
    return o;
  }
  case XO_stax_out_factory_newInstance: case XO_stax_out_factory_newFactory: case XO_xmlout_newDefault:
    return new_factory_obj("javax/xml/stream/XMLOutputFactory");
  case XO_stax_in_factory_setProperty: case XO_stax_out_factory_setProperty: return 0;
  case XO_stax_in_factory_getProperty: case XO_stax_out_factory_getProperty: return 0;
  case XO_stax_out_factory_isPropertySupported: return 1;
  case XO_stax_in_factory_setNamespaceAware: { factory_state(self)->ns_aware = a != 0; return 0; }
  case XO_stax_in_factory_isNamespaceAware: return factory_state(self)->ns_aware;
  case XO_stax_in_factory_setCoalescing: { factory_state(self)->coalescing = a != 0; return 0; }
  case XO_stax_in_factory_isCoalescing: return factory_state(self)->coalescing;
  case XO_stax_in_factory_setValidating: { factory_state(self)->validating = a != 0; return 0; }
  case XO_stax_in_factory_isValidating: return factory_state(self)->validating;
  case XO_stax_in_factory_setSupportDTD: { factory_state(self)->xinclude = a != 0; return 0; }
  case XO_stax_in_factory_isSupportDTD: return factory_state(self)->xinclude;
  case XO_stax_in_factory_create_stream: case XO_stax_in_factory_create_stream_enc: {
    char *data = NULL; int len = 0; read_stream_all(a, &data, &len);
    return stax_new_reader(data, len, factory_state(self)->ns_aware, NULL);
  }
  case XO_stax_in_factory_create_stream_reader: case XO_stax_in_factory_create_stream_sid_reader: {
    int64_t rd = op == XO_stax_in_factory_create_stream_reader ? a : b;
    char *data = NULL; int len = 0; read_reader_all(rd, &data, &len);
    return stax_new_reader(data, len, factory_state(self)->ns_aware, NULL);
  }
  case XO_stax_in_factory_create_stream_sid_stream: {
    char *data = NULL; int len = 0; read_stream_all(b, &data, &len);
    return stax_new_reader(data, len, factory_state(self)->ns_aware, jstr_c(a));
  }
  case XO_stax_in_factory_create_stream_str: {
    char *data = NULL; int len = 0; read_file_all(jstr_c(a), &data, &len);
    return stax_new_reader(data, len, factory_state(self)->ns_aware, jstr_c(a));
  }
  case XO_stax_reader_hasNext: { XStaxReader *r = stax_reader_of(self); return (r && r->idx < r->nevent - 1) ? 1 : 0; }
  case XO_stax_reader_next: {
    XStaxReader *r = stax_reader_of(self);
    if (!r) return 0;
    if (r->idx < r->nevent - 1) r->idx++;
    return stax_cur_type(r);
  }
  case XO_stax_reader_nextTag: {
    XStaxReader *r = stax_reader_of(self);
    if (!r) return 0;
    for (;;) {
      if (r->idx >= r->nevent - 1) return stax_cur_type(r);
      r->idx++;
      int ty = stax_cur_type(r);
      if (ty == 1 || ty == 2) return ty;
      if (ty == 4 || ty == 12) {
        XNode *n = stax_cur_node(r);
        if (n && n->value) for (char *p = n->value; *p; p++) if (!isspace((unsigned char)*p)) {
          jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamException");
          jc_throw_class(k, "text content in nextTag");
        }
      }
    }
  }
  case XO_stax_reader_getEventType: return stax_cur_type(stax_reader_of(self));
  case XO_stax_reader_getName: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    if (!n || (n->type != XN_ELEMENT && n->type != XN_ATTR && n->type != XN_PI)) return 0;
    return make_qname_obj(n->uri ? n->uri : "", n->local ? n->local : n->name, n->prefix);
  }
  case XO_stax_reader_getLocalName: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    if (!n) return 0;
    const char *v = n->local ? n->local : n->name;
    return S(v ? v : "");
  }
  case XO_stax_reader_getPrefix: { XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r); return S((n && n->prefix) ? n->prefix : ""); }
  case XO_stax_reader_getNamespaceURI: { XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r); return S((n && n->uri) ? n->uri : ""); }
  case XO_stax_reader_isStartElement: return stax_cur_type(stax_reader_of(self)) == 1;
  case XO_stax_reader_isEndElement: return stax_cur_type(stax_reader_of(self)) == 2;
  case XO_stax_reader_isCharacters: { int t = stax_cur_type(stax_reader_of(self)); return t == 4 || t == 12; }
  case XO_stax_reader_isWhiteSpace: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    if (!n || !n->value) return 1;
    for (char *p = n->value; *p; p++) if (!isspace((unsigned char)*p)) return 0;
    return 1;
  }
  case XO_stax_reader_isStartDocument: return stax_cur_type(stax_reader_of(self)) == 7;
  case XO_stax_reader_isEndDocument: return stax_cur_type(stax_reader_of(self)) == 8;
  case XO_stax_reader_getText: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    if (!n) return 0;
    if (n->type == XN_ELEMENT) return S("");
    if (n->type == XN_PI) return S(n->value ? n->value : "");
    return S(n->value ? n->value : "");
  }
  case XO_stax_reader_getTextCharacters: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    const char *v = n && n->value ? n->value : "";
    int len = (int)strlen(v);
    return (int64_t)(intptr_t)utf8_to_chars_arr(v, len);
  }
  case XO_stax_reader_getTextCharacters_range: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    const char *v = n && n->value ? n->value : "";
    jc_array *src = utf8_to_chars_arr(v, (int)strlen(v));
    int start = (int)a, off = (int)b, len = (int)c;
    jc_array *dst = (jc_array *)(intptr_t)d;
    int avail = src->length - start;
    int ncopy = len < avail ? len : avail;
    if (ncopy < 0) ncopy = 0;
    if (dst && off >= 0 && off + ncopy <= dst->length) {
      memcpy((uint16_t *)dst->data + off, (uint16_t *)src->data + start, sizeof(uint16_t) * (size_t)ncopy);
    }
    return ncopy;
  }
  case XO_stax_reader_getTextLength: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    const char *v = n && n->value ? n->value : "";
    jc_array *ca = utf8_to_chars_arr(v, (int)strlen(v)); return ca->length;
  }
  case XO_stax_reader_getTextStart: return 0;
  case XO_stax_reader_getElementText: {
    XStaxReader *r = stax_reader_of(self);
    if (!r || stax_cur_type(r) != 1) {
      jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamException");
      jc_throw_class(k, "not at START_ELEMENT");
    }
    XBuf b; buf_init(&b);
    while (r->idx < r->nevent - 1) {
      r->idx++;
      int t = stax_cur_type(r);
      if (t == 1) {
        jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamException");
        jc_throw_class(k, "elementGetText() function expects text only element but START_ELEMENT was encountered");
      }
      if (t == 2) break;
      if (t == 4 || t == 12) { XNode *n = stax_cur_node(r); buf_put(&b, n && n->value ? n->value : ""); }
    }
    return S(buf_str(&b));
  }
  case XO_stax_reader_getAttributeCount: { XStaxReader *r = stax_reader_of(self); return stax_attr_count(stax_cur_node(r)); }
  case XO_stax_reader_getAttributeName: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_attr_at(stax_cur_node(r), (int)a);
    return at ? make_qname_obj(at->uri ? at->uri : "", at->local ? at->local : at->name, at->prefix) : 0;
  }
  case XO_stax_reader_getAttributeValue_i: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_attr_at(stax_cur_node(r), (int)a);
    return S(at && at->value ? at->value : "");
  }
  case XO_stax_reader_getAttributeValue_ns: {
    XStaxReader *r = stax_reader_of(self); XNode *el = stax_cur_node(r);
    if (!el) return 0;
    const char *uri = jstr_c(a), *loc = jstr_c(b);
    for (int i = 0; i < el->nattr; i++) {
      XNode *at = el->attrs[i];
      if (streq(at->local ? at->local : at->name, loc) && streq(at->uri ? at->uri : "", uri ? uri : "")) return S(at->value);
    }
    return 0;
  }
  case XO_stax_reader_getAttributeLocalName: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_attr_at(stax_cur_node(r), (int)a);
    return S(at ? (at->local ? at->local : at->name) : "");
  }
  case XO_stax_reader_getAttributePrefix: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_attr_at(stax_cur_node(r), (int)a);
    return S((at && at->prefix) ? at->prefix : "");
  }
  case XO_stax_reader_getAttributeNamespace: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_attr_at(stax_cur_node(r), (int)a);
    return S((at && at->uri) ? at->uri : "");
  }
  case XO_stax_reader_getNamespaceCount: { XStaxReader *r = stax_reader_of(self); return stax_ns_count(stax_cur_node(r)); }
  case XO_stax_reader_getNamespacePrefix: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_ns_at(stax_cur_node(r), (int)a);
    if (!at) return 0;
    if (streq(at->name, "xmlns")) return S("");
    return S(at->name + 6);
  }
  case XO_stax_reader_getNamespaceURI_i: {
    XStaxReader *r = stax_reader_of(self); XNode *at = stax_ns_at(stax_cur_node(r), (int)a);
    return S(at ? at->value : "");
  }
  case XO_stax_reader_getLocation: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    XLoc *loc = (XLoc *)GC_MALLOC(sizeof(XLoc)); memset(loc, 0, sizeof *loc);
    loc->line = n && n->line ? n->line : 1; loc->col = n && n->col ? n->col : 1;
    jc_class *k = jc_class_for_name("javax/xml/stream/Location");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, loc); return o;
  }
  case XO_stax_reader_close: { XStaxReader *r = stax_reader_of(self); if (r) r->closed = 1; return 0; }
  case XO_stax_reader_getProperty: return 0;
  case XO_stax_location_getLineNumber: { XLoc *l = any_loc(self); return l ? l->line : -1; }
  case XO_stax_location_getColumnNumber: { XLoc *l = any_loc(self); return l ? l->col : -1; }
  case XO_stax_location_getCharacterOffset: return -1;
  case XO_stax_location_getPublicId: { XLoc *l = any_loc(self); return l && l->publicId ? S(l->publicId) : 0; }
  case XO_stax_location_getSystemId: { XLoc *l = any_loc(self); return l && l->systemId ? S(l->systemId) : 0; }
  case XO_stax_out_factory_create_writer: case XO_stax_out_factory_create_writer_stream:
  case XO_stax_out_factory_create_writer_stream_enc: {
    jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamWriter");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    XStaxWriter *w = (XStaxWriter *)GC_MALLOC(sizeof(XStaxWriter)); memset(w, 0, sizeof *w);
    buf_init(&w->out);
    if (op == XO_stax_out_factory_create_writer) w->writer = a;
    else w->stream = a;
    xsetstate(o, w); return o;
  }
  case XO_stax_writer_writeStartDocument:
  case XO_stax_writer_writeStartDocument_ver:
  case XO_stax_writer_writeStartDocument_ver_enc: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    if (op == XO_stax_writer_writeStartDocument) {
      buf_put(&w->out, "<?xml version=\"1.0\" ?>");
    } else if (op == XO_stax_writer_writeStartDocument_ver) {
      const char *ver = a ? jstr_c(a) : "1.0";
      buf_put(&w->out, "<?xml version=\""); buf_put(&w->out, ver); buf_put(&w->out, "\"?>");
    } else {
      /* StAX signature: writeStartDocument(String encoding, String version). */
      const char *enc = a ? jstr_c(a) : "UTF-8";
      const char *ver = b ? jstr_c(b) : "1.0";
      buf_put(&w->out, "<?xml version=\""); buf_put(&w->out, ver);
      buf_put(&w->out, "\" encoding=\""); buf_put(&w->out, enc); buf_put(&w->out, "\"?>");
    }
    return 0;
  }
  case XO_stax_writer_writeStartElement: case XO_stax_writer_writeStartElement_ns:
  case XO_stax_writer_writeStartElement_ns2: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    if (op == XO_stax_writer_writeStartElement) stax_writer_start(w, NULL, jstr_c(a), NULL);
    else if (op == XO_stax_writer_writeStartElement_ns) stax_writer_start(w, NULL, jstr_c(b), jstr_c(a));
    else stax_writer_start(w, jstr_c(a), jstr_c(b), jstr_c(c));
    return 0;
  }
  case XO_stax_writer_writeEmptyElement: case XO_stax_writer_writeEmptyElement_ns:
  case XO_stax_writer_writeEmptyElement_ns2: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    if (op == XO_stax_writer_writeEmptyElement) stax_writer_start(w, NULL, jstr_c(a), NULL);
    else if (op == XO_stax_writer_writeEmptyElement_ns) stax_writer_start(w, NULL, jstr_c(b), jstr_c(a));
    else stax_writer_start(w, jstr_c(a), jstr_c(b), jstr_c(c));
    if (w->start_open) { buf_put(&w->out, "/>"); w->start_open = 0; } else buf_put(&w->out, "/>");
    w->depth--;
    return 0;
  }
  case XO_stax_writer_writeEndElement: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    if (w->depth <= 0) return 0;
    const char *name = stax_writer_top(w);
    if (w->start_open) { buf_putc(&w->out, '>'); w->start_open = 0; }
    buf_put(&w->out, "</"); buf_put(&w->out, name); buf_putc(&w->out, '>');
    w->depth--; return 0;
  }
  case XO_stax_writer_writeEndDocument: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    while (w->depth > 0) {
      const char *name = stax_writer_top(w);
      if (w->start_open) { buf_putc(&w->out, '>'); w->start_open = 0; }
      buf_put(&w->out, "</"); buf_put(&w->out, name); buf_put(&w->out, ">");
      w->depth--;
    }
    stax_writer_close_start(w); return 0;
  }
  case XO_stax_writer_writeAttribute: case XO_stax_writer_writeAttribute_ns:
  case XO_stax_writer_writeAttribute_ns2: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    const char *name = NULL, *val = NULL;
    if (op == XO_stax_writer_writeAttribute) { name = jstr_c(a); val = jstr_c(b); }
    else if (op == XO_stax_writer_writeAttribute_ns) { name = jstr_c(b); val = jstr_c(c); }
    else {
      XBuf q; buf_init(&q); if (a && *jstr_c(a)) { buf_put(&q, jstr_c(a)); buf_putc(&q, ':'); }
      buf_put(&q, jstr_c(c)); name = xdup(buf_str(&q)); val = jstr_c(d);
    }
    if (!w->start_open) throw_ise("writeAttribute before start element");
    buf_putc(&w->out, ' '); buf_put(&w->out, name ? name : "");
    buf_put(&w->out, "=\""); wr_append_attr(&w->out, val ? val : ""); buf_putc(&w->out, '"');
    return 0;
  }
  case XO_stax_writer_writeNamespace: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    buf_put(&w->out, " xmlns:"); buf_put(&w->out, jstr_c(a)); buf_put(&w->out, "=\""); wr_append_attr(&w->out, jstr_c(b)); buf_putc(&w->out, '"'); return 0;
  }
  case XO_stax_writer_writeDefaultNamespace: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    buf_put(&w->out, " xmlns=\""); wr_append_attr(&w->out, jstr_c(a)); buf_putc(&w->out, '"'); return 0;
  }
  case XO_stax_writer_writeCharacters: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    wr_append_cdata(&w->out, jstr_c(a) ? jstr_c(a) : ""); return 0;
  }
  case XO_stax_writer_writeCharacters_range: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    jc_array *arr = (jc_array *)(intptr_t)a; int off = (int)b, len = (int)c;
    if (arr) {
      int n = off + len <= arr->length ? len : arr->length - off;
      char *u = to_utf8((uint16_t *)arr->data + off, n);
      wr_append_cdata(&w->out, u);
    }
    return 0;
  }
  case XO_stax_writer_writeCData: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    buf_put(&w->out, "<![CDATA["); buf_put(&w->out, jstr_c(a)); buf_put(&w->out, "]]>"); return 0;
  }
  case XO_stax_writer_writeComment: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    buf_put(&w->out, "<!--"); buf_put(&w->out, jstr_c(a)); buf_put(&w->out, "-->"); return 0;
  }
  case XO_stax_writer_writePI: case XO_stax_writer_writePI_data: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    buf_put(&w->out, "<?"); buf_put(&w->out, jstr_c(a));
    if (op == XO_stax_writer_writePI_data && b) { buf_putc(&w->out, ' '); buf_put(&w->out, jstr_c(b)); }
    buf_put(&w->out, "?>"); return 0;
  }
  case XO_stax_writer_writeEntityRef: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    buf_put(&w->out, "&"); buf_put(&w->out, jstr_c(a)); buf_putc(&w->out, ';'); return 0;
  }
  case XO_stax_writer_writeDTD: {
    XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w);
    buf_put(&w->out, jstr_c(a)); return 0;
  }
  case XO_stax_writer_flush: { XStaxWriter *w = (XStaxWriter *)xstate(self); stax_writer_close_start(w); stax_writer_flush_out(w); return 0; }
  case XO_stax_writer_close: {
    XStaxWriter *w = (XStaxWriter *)xstate(self);
    while (w->depth > 0) {
      const char *name = stax_writer_top(w);
      if (w->start_open) { buf_putc(&w->out, '>'); w->start_open = 0; }
      buf_put(&w->out, "</"); buf_put(&w->out, name); buf_putc(&w->out, '>');
      w->depth--;
    }
    stax_writer_close_start(w); stax_writer_flush_out(w); w->closed = 1; return 0;
  }
  case XO_stax_reader_getNamespaceURI_pfx: {
    XStaxReader *r = stax_reader_of(self);
    XNode *n = stax_cur_node(r);
    const char *pfx = jstr_c(a);
    const char *u = n ? xnode_lookup_ns(n, pfx && *pfx ? pfx : NULL, NULL) : NULL;
    if (!u && pfx && streq(pfx, "")) u = xnode_lookup_ns(n, NULL, NULL);
    return u ? S(u) : 0;
  }
  case XO_stax_reader_hasName: {
    XStaxReader *r = stax_reader_of(self);
    int t = stax_cur_type(r);
    return (t == 1 || t == 2 || t == 3 || t == 10) ? 1 : 0;
  }
  case XO_stax_reader_hasText: {
    XStaxReader *r = stax_reader_of(self);
    int t = stax_cur_type(r);
    return (t == 4 || t == 5 || t == 12 || t == 3) ? 1 : 0;
  }
  case XO_stax_reader_getPITarget: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    if (!n || stax_cur_type(r) != 3) return 0;
    return S(n->name ? n->name : "");
  }
  case XO_stax_reader_getPIData: {
    XStaxReader *r = stax_reader_of(self); XNode *n = stax_cur_node(r);
    if (!n || stax_cur_type(r) != 3) return 0;
    return S(n->value ? n->value : "");
  }
  case XO_stax_reader_getEncoding: case XO_stax_reader_getCharacterEncodingScheme: return S("UTF-8");
  case XO_stax_reader_getVersion: return S("1.0");
  case XO_stax_reader_isStandalone: case XO_stax_reader_standaloneSet: return 0;
  case XO_stax_reader_getAttributeType: return S("CDATA");
  case XO_stax_reader_isAttributeSpecified: return 1;
  case XO_stax_reader_require: {
    XStaxReader *r = stax_reader_of(self);
    if (stax_cur_type(r) != (int)a) {
      jc_class *k = jc_class_for_name("javax/xml/stream/XMLStreamException");
      jc_throw_class(k, "unexpected XML stream event");
    }
    return 0;
  }
  case XO_stax_writer_getPrefix: return S("");
  case XO_stax_writer_setPrefix: case XO_stax_writer_setDefaultNamespace:
  case XO_stax_writer_setNamespaceContext: return 0;
  case XO_stax_writer_getNamespaceContext: case XO_stax_writer_getProperty: return 0;
  }
  *done = 0; return 0;
}

/* ---------------------------------------------------------------- XPath */

enum { XV_NODESET = 1, XV_STRING, XV_NUMBER, XV_BOOL };
typedef struct { int type; XNode **nodes; int n, cap; char *str; double num; int b; } XVal;
static XVal xv_nodeset(void) { XVal v; memset(&v, 0, sizeof v); v.type = XV_NODESET; return v; }
static XVal xv_str(const char *s) { XVal v; memset(&v, 0, sizeof v); v.type = XV_STRING; v.str = xdup(s ? s : ""); return v; }
static XVal xv_num(double d) { XVal v; memset(&v, 0, sizeof v); v.type = XV_NUMBER; v.num = d; return v; }
static XVal xv_bool(int b) { XVal v; memset(&v, 0, sizeof v); v.type = XV_BOOL; v.b = b ? 1 : 0; return v; }
static void xv_add(XVal *v, XNode *n) {
  if (!n || v->type != XV_NODESET) return;
  for (int i = 0; i < v->n; i++) if (v->nodes[i] == n) return;
  if (v->n == v->cap) {
    int nc = v->cap ? v->cap * 2 : 8;
    XNode **nn = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)nc);
    if (v->n) memcpy(nn, v->nodes, sizeof(XNode *) * (size_t)v->n);
    v->nodes = nn; v->cap = nc;
  }
  v->nodes[v->n++] = n;
}
static void xv_add_val(XVal *dst, XVal *src) {
  if (dst->type != XV_NODESET || src->type != XV_NODESET) return;
  for (int i = 0; i < src->n; i++) xv_add(dst, src->nodes[i]);
}
static const char *xv_string_value(XVal *v) {
  switch (v->type) {
  case XV_STRING: return v->str ? v->str : "";
  case XV_BOOL: return v->b ? "true" : "false";
  case XV_NUMBER: { char *buf = (char *)GC_MALLOC(64); if (v->num == (long long)v->num) snprintf(buf, 64, "%lld", (long long)v->num); else snprintf(buf, 64, "%g", v->num); return buf; }
  case XV_NODESET: return v->n ? xnode_string_value(v->nodes[0]) : "";
  }
  return "";
}
static char *xv_to_cstr(XVal *v) {
  if (v->type == XV_NODESET) { const char *s = xv_string_value(v); return xdup(s); }
  if (v->type == XV_STRING) return xdup(v->str ? v->str : "");
  return xdup(xv_string_value(v));
}
static double xv_number(XVal *v) {
  if (v->type == XV_NUMBER) return v->num;
  if (v->type == XV_BOOL) return v->b ? 1 : 0;
  const char *s = xv_string_value(v);
  while (*s && isspace((unsigned char)*s)) s++;
  if (!*s) return NAN;
  char *end = NULL;
  double d = strtod(s, &end);
  if (end == s) return NAN;
  return d;
}
static int xv_bool_value(XVal *v) {
  switch (v->type) {
  case XV_BOOL: return v->b;
  case XV_NUMBER: return !isnan(v->num) && v->num != 0;
  case XV_STRING: return v->str && *v->str;
  case XV_NODESET: return v->n > 0;
  }
  return 0;
}
static int xv_test_tok(const XVal *a, int op, const XVal *b);
static int xv_equal(XVal *a, XVal *b) {
  if (a->type == XV_NODESET && b->type == XV_NODESET) {
    for (int i = 0; i < a->n; i++) for (int j = 0; j < b->n; j++)
      if (streq(xnode_string_value(a->nodes[i]), xnode_string_value(b->nodes[j]))) return 1;
    return 0;
  }
  if (a->type == XV_NODESET || b->type == XV_NODESET) {
    XVal *ns = a->type == XV_NODESET ? a : b;
    XVal *o = a->type == XV_NODESET ? b : a;
    for (int i = 0; i < ns->n; i++) {
      XVal tmp = xv_str(xnode_string_value(ns->nodes[i]));
      if (o->type == XV_BOOL) { if (xv_bool_value(&tmp) == o->b) return 1; }
      else if (o->type == XV_NUMBER) { if (xv_number(&tmp) == o->num) return 1; }
      else if (streq(tmp.str, o->str ? o->str : "")) return 1;
    }
    return 0;
  }
  if (a->type == XV_BOOL || b->type == XV_BOOL) return xv_bool_value(a) == xv_bool_value(b);
  if (a->type == XV_NUMBER || b->type == XV_NUMBER) return xv_number(a) == xv_number(b);
  return streq(xv_string_value(a), xv_string_value(b));
}

typedef struct XExpr XExpr;
typedef struct { int axis; int test; char *name; XExpr **preds; int npreds; } XStep;
enum { AX_CHILD, AX_DESCENDANT, AX_DESCENDANT_OR_SELF, AX_SELF, AX_PARENT, AX_ATTRIBUTE, AX_ANCESTOR, AX_ANCESTOR_OR_SELF, AX_FOLLOWING_SIBLING, AX_PRECEDING_SIBLING };
enum { NT_NAME, NT_STAR, NT_NODE, NT_TEXT, NT_COMMENT, NT_PI };
enum { EX_PATH, EX_STEP, EX_FUNC, EX_STR, EX_NUM, EX_BINARY, EX_UNARY, EX_UNION, EX_VAR, EX_FILTER };
struct XExpr {
  int type;
  char *str;
  double num;
  int op;
  XExpr *left, *right;
  XExpr **args; int nargs;
  XStep step;
  XExpr *base;
  XStep *steps; int nsteps;
  XExpr **preds; int npreds;
  int abs;
};

typedef struct { int kind; char *text; double num; } XTok;
enum { TK_END, TK_NAME, TK_STR, TK_NUM, TK_SLASH, TK_DSLASH, TK_AT, TK_DOT, TK_DDOT, TK_STAR, TK_LP, TK_RP, TK_LB, TK_RB, TK_COMMA, TK_PIPE, TK_EQ, TK_NE, TK_LT, TK_LE, TK_GT, TK_GE, TK_PLUS, TK_MINUS, TK_DOLLAR, TK_COLONCOLON };
typedef struct { const char *s; int n, pos; XTok tok; int err; char *errmsg; } XPs;

static void xps_next(XPs *p) {
  while (p->pos < p->n && isspace((unsigned char)p->s[p->pos])) p->pos++;
  if (p->pos >= p->n) { p->tok.kind = TK_END; p->tok.text = NULL; return; }
  char c = p->s[p->pos];
  if (c == '/' && p->pos + 1 < p->n && p->s[p->pos+1] == '/') { p->pos += 2; p->tok.kind = TK_DSLASH; return; }
  if (c == '/' ) { p->pos++; p->tok.kind = TK_SLASH; return; }
  if (c == '"' || c == '\'') {
    p->pos++; int st = p->pos;
    while (p->pos < p->n && p->s[p->pos] != c) p->pos++;
    if (p->pos >= p->n) { p->err = 1; p->errmsg = xdup("unterminated string"); }
    p->tok.kind = TK_STR; p->tok.text = xstrdup(p->s + st, p->pos - st);
    if (p->pos < p->n) p->pos++;
    return;
  }
  if (isdigit((unsigned char)c) || (c == '.' && p->pos + 1 < p->n && isdigit((unsigned char)p->s[p->pos+1]))) {
    int st = p->pos;
    while (p->pos < p->n && (isdigit((unsigned char)p->s[p->pos]) || p->s[p->pos] == '.')) p->pos++;
    if (p->pos < p->n && (p->s[p->pos] == 'e' || p->s[p->pos] == 'E')) {
      p->pos++;
      if (p->pos < p->n && (p->s[p->pos] == '+' || p->s[p->pos] == '-')) p->pos++;
      while (p->pos < p->n && isdigit((unsigned char)p->s[p->pos])) p->pos++;
    }
    p->tok.kind = TK_NUM; p->tok.text = xstrdup(p->s + st, p->pos - st);
    p->tok.num = strtod(p->tok.text, NULL); return;
  }
  if (isalpha((unsigned char)c) || c == '_') {
    int st = p->pos;
    while (p->pos < p->n && (isalnum((unsigned char)p->s[p->pos]) || p->s[p->pos] == '_' || p->s[p->pos] == '-' || p->s[p->pos] == '.' || p->s[p->pos] == ':')) {
      if (p->s[p->pos] == ':' && p->pos + 1 < p->n && p->s[p->pos+1] != ':') { p->pos++; continue; }
      if (p->s[p->pos] == ':' && p->pos + 1 < p->n && p->s[p->pos+1] == ':') break;
      p->pos++;
    }
    p->tok.kind = TK_NAME; p->tok.text = xstrdup(p->s + st, p->pos - st); return;
  }
  switch (c) {
  case '@': p->pos++; p->tok.kind = TK_AT; return;
  case '.': if (p->pos + 1 < p->n && p->s[p->pos+1] == '.') { p->pos += 2; p->tok.kind = TK_DDOT; return; } p->pos++; p->tok.kind = TK_DOT; return;
  case '*': p->pos++; p->tok.kind = TK_STAR; return;
  case '(': p->pos++; p->tok.kind = TK_LP; return;
  case ')': p->pos++; p->tok.kind = TK_RP; return;
  case '[': p->pos++; p->tok.kind = TK_LB; return;
  case ']': p->pos++; p->tok.kind = TK_RB; return;
  case ',': p->pos++; p->tok.kind = TK_COMMA; return;
  case '|': p->pos++; p->tok.kind = TK_PIPE; return;
  case '+': p->pos++; p->tok.kind = TK_PLUS; return;
  case '-': p->pos++; p->tok.kind = TK_MINUS; return;
  case '$': p->pos++; p->tok.kind = TK_DOLLAR; return;
  case '=': p->pos++; p->tok.kind = TK_EQ; return;
  case '!': if (p->pos + 1 < p->n && p->s[p->pos+1] == '=') { p->pos += 2; p->tok.kind = TK_NE; return; } p->err = 1; p->errmsg = xdup("unexpected !"); return;
  case '<': if (p->pos + 1 < p->n && p->s[p->pos+1] == '=') { p->pos += 2; p->tok.kind = TK_LE; return; } p->pos++; p->tok.kind = TK_LT; return;
  case '>': if (p->pos + 1 < p->n && p->s[p->pos+1] == '=') { p->pos += 2; p->tok.kind = TK_GE; return; } p->pos++; p->tok.kind = TK_GT; return;
  case ':': if (p->pos + 1 < p->n && p->s[p->pos+1] == ':') { p->pos += 2; p->tok.kind = TK_COLONCOLON; return; } break;
  }
  p->err = 1; p->errmsg = xdup("unexpected token");
}

static int xps_accept(XPs *p, int kind) { if (p->tok.kind == kind) { xps_next(p); return 1; } return 0; }
static int xps_name_is(XPs *p, const char *s) { return p->tok.kind == TK_NAME && streq(p->tok.text, s); }
static XExpr *xexpr_new(int type) { XExpr *e = (XExpr *)GC_MALLOC(sizeof(XExpr)); memset(e, 0, sizeof *e); e->type = type; return e; }
static XExpr *parse_xexpr(XPs *p);
static XExpr *parse_or(XPs *p);

static int is_node_test_name(const char *s) {
  return streq(s, "text") || streq(s, "node") || streq(s, "comment") || streq(s, "processing-instruction");
}
static void parse_predicates(XPs *p, XExpr ***preds, int *npreds) {
  while (p->tok.kind == TK_LB) {
    xps_next(p);
    XExpr *e = parse_xexpr(p);
    if (p->tok.kind != TK_RB) { p->err = 1; p->errmsg = xdup("expected ]"); return; }
    xps_next(p);
    XExpr **np = (XExpr **)GC_MALLOC(sizeof(XExpr *) * (size_t)(*npreds + 1));
    if (*npreds) memcpy(np, *preds, sizeof(XExpr *) * (size_t)*npreds);
    np[(*npreds)++] = e; *preds = np;
  }
}
static XStep parse_step(XPs *p, int *is_step) {
  XStep st; memset(&st, 0, sizeof st);
  st.axis = AX_CHILD; st.test = NT_NAME;
  *is_step = 1;
  if (p->tok.kind == TK_DOT) { xps_next(p); st.axis = AX_SELF; st.test = NT_NODE; parse_predicates(p, &st.preds, &st.npreds); return st; }
  if (p->tok.kind == TK_DDOT) { xps_next(p); st.axis = AX_PARENT; st.test = NT_NODE; parse_predicates(p, &st.preds, &st.npreds); return st; }
  if (p->tok.kind == TK_AT) { xps_next(p); st.axis = AX_ATTRIBUTE; }
  else if (p->tok.kind == TK_NAME) {
    /* axis:: */
    int save_pos = p->pos; char *save_text = p->tok.text; int save_kind = p->tok.kind;
    char *axis = p->tok.text;
    xps_next(p);
    if (p->tok.kind == TK_COLONCOLON) {
      xps_next(p);
      if (streq(axis, "child")) st.axis = AX_CHILD;
      else if (streq(axis, "descendant")) st.axis = AX_DESCENDANT;
      else if (streq(axis, "descendant-or-self")) st.axis = AX_DESCENDANT_OR_SELF;
      else if (streq(axis, "self")) st.axis = AX_SELF;
      else if (streq(axis, "parent")) st.axis = AX_PARENT;
      else if (streq(axis, "attribute")) st.axis = AX_ATTRIBUTE;
      else if (streq(axis, "ancestor")) st.axis = AX_ANCESTOR;
      else if (streq(axis, "ancestor-or-self")) st.axis = AX_ANCESTOR_OR_SELF;
      else if (streq(axis, "following-sibling")) st.axis = AX_FOLLOWING_SIBLING;
      else if (streq(axis, "preceding-sibling")) st.axis = AX_PRECEDING_SIBLING;
      else { p->err = 1; p->errmsg = xdup("unsupported axis"); return st; }
    } else {
      p->pos = save_pos; p->tok.text = save_text; p->tok.kind = save_kind;
    }
  } else if (p->tok.kind == TK_STAR) {
    xps_next(p); st.test = NT_STAR; parse_predicates(p, &st.preds, &st.npreds); return st;
  } else {
    *is_step = 0; return st;
  }
  if (p->tok.kind == TK_STAR) { xps_next(p); st.test = NT_STAR; }
  else if (p->tok.kind == TK_NAME) {
    if (p->tok.text[0] == ':' && p->tok.text[1] == '*') { xps_next(p); st.test = NT_STAR; }
    else if (is_node_test_name(p->tok.text)) {
      char *fn = p->tok.text; xps_next(p);
      if (fn[0] == 't') st.test = NT_TEXT;
      else if (fn[0] == 'n') st.test = NT_NODE;
      else if (fn[0] == 'c') st.test = NT_COMMENT;
      else st.test = NT_PI;
      if (p->tok.kind == TK_LP) {
        xps_next(p);
        if (p->tok.kind == TK_STR) xps_next(p);
        if (p->tok.kind == TK_RP) xps_next(p);
      }
    } else {
      char *nm = xdup(p->tok.text);
      xps_next(p);
      int nl = (int)strlen(nm);
      if (nl > 0 && nm[nl - 1] == ':' && p->tok.kind == TK_STAR) {
        XBuf qb; buf_init(&qb); buf_put(&qb, nm); buf_putc(&qb, '*');
        st.name = xdup(buf_str(&qb));
        xps_next(p);
      } else st.name = nm;
      st.test = NT_NAME;
    }
  } else {
    *is_step = 0; return st;
  }
  parse_predicates(p, &st.preds, &st.npreds);
  return st;
}
static XExpr *parse_step_expr(XPs *p) {
  if (p->tok.kind == TK_AT || p->tok.kind == TK_DOT || p->tok.kind == TK_DDOT || p->tok.kind == TK_STAR) {
    int is_step = 0; XStep st = parse_step(p, &is_step);
    if (!is_step) return NULL;
    XExpr *e = xexpr_new(EX_STEP); e->step = st; return e;
  }
  if (p->tok.kind == TK_NAME) {
    /* Peek for '(' to identify function vs node test/name. */
    int save = p->pos; XTok saveTok = p->tok;
    char *name = p->tok.text;
    xps_next(p);
    int is_call = p->tok.kind == TK_LP;
    int is_nt = is_node_test_name(name);
    if (!is_call || is_nt) {
      /* Rewind so parse_step sees axis/name properly. */
      /* reinitialize lexer by restoring saved text is awkward; parse_step expects at name */
      p->pos = save; p->tok = saveTok;
      if (!is_call && is_nt) {
        int is_step = 0; XStep st = parse_step(p, &is_step);
        if (!is_step) return NULL;
        if (st.test == NT_NODE || st.test == NT_TEXT || st.test == NT_COMMENT || st.test == NT_PI) {
          XExpr *e = xexpr_new(EX_STEP); e->step = st; return e;
        }
        XExpr *e = xexpr_new(EX_STEP); e->step = st; return e;
      }
      /* Check axis:: peek */
      if (is_call && !is_nt) {
        /* function call */
        p->tok = saveTok; p->pos = save;
        char *fn = p->tok.text; xps_next(p);
        xps_accept(p, TK_LP);
        XExpr *e = xexpr_new(EX_FUNC); e->str = xdup(fn);
        XExpr **args = NULL; int nargs = 0;
        if (p->tok.kind != TK_RP) {
          for (;;) {
            XExpr *arg = parse_xexpr(p);
            XExpr **na = (XExpr **)GC_MALLOC(sizeof(XExpr *) * (size_t)(nargs + 1));
            if (nargs) memcpy(na, args, sizeof(XExpr *) * (size_t)nargs);
            na[nargs++] = arg; args = na;
            if (!xps_accept(p, TK_COMMA)) break;
          }
        }
        e->args = args; e->nargs = nargs;
        if (p->tok.kind != TK_RP) { p->err = 1; p->errmsg = xdup("expected )"); }
        else xps_next(p);
        if (p->tok.kind == TK_LB) {
          XExpr *f = xexpr_new(EX_FILTER); f->left = e; parse_predicates(p, &f->preds, &f->npreds); return f;
        }
        return e;
      }
      /* plain name step: rewind further to before name? parse_step expects current at name */
      p->pos = save; p->tok.kind = TK_NAME; p->tok.text = name;
      int is_step = 0; XStep st = parse_step(p, &is_step);
      if (!is_step) return NULL;
      XExpr *e = xexpr_new(EX_STEP); e->step = st; return e;
    }
    /* function call */
    p->tok = saveTok; p->pos = save;
    char *fn = p->tok.text; xps_next(p);
    xps_accept(p, TK_LP);
    XExpr *e = xexpr_new(EX_FUNC); e->str = xdup(fn);
    XExpr **args = NULL; int nargs = 0;
    if (p->tok.kind != TK_RP) {
      for (;;) {
        XExpr *arg = parse_xexpr(p);
        XExpr **na = (XExpr **)GC_MALLOC(sizeof(XExpr *) * (size_t)(nargs + 1));
        if (nargs) memcpy(na, args, sizeof(XExpr *) * (size_t)nargs);
        na[nargs++] = arg; args = na;
        if (!xps_accept(p, TK_COMMA)) break;
      }
    }
    e->args = args; e->nargs = nargs;
    if (p->tok.kind != TK_RP) { p->err = 1; p->errmsg = xdup("expected )"); }
    else xps_next(p);
    if (p->tok.kind == TK_LB) {
      XExpr *f = xexpr_new(EX_FILTER); f->left = e; parse_predicates(p, &f->preds, &f->npreds); return f;
    }
    return e;
  }
  if (p->tok.kind == TK_LP) {
    xps_next(p); XExpr *e = parse_xexpr(p);
    if (p->tok.kind != TK_RP) { p->err = 1; p->errmsg = xdup("expected )"); }
    else xps_next(p);
    if (p->tok.kind == TK_LB) {
      XExpr *f = xexpr_new(EX_FILTER); f->left = e; parse_predicates(p, &f->preds, &f->npreds); return f;
    }
    return e;
  }
  if (p->tok.kind == TK_STR) { XExpr *e = xexpr_new(EX_STR); e->str = xdup(p->tok.text); xps_next(p); return e; }
  if (p->tok.kind == TK_NUM) { XExpr *e = xexpr_new(EX_NUM); e->num = p->tok.num; xps_next(p); return e; }
  if (p->tok.kind == TK_DOLLAR) {
    xps_next(p);
    XExpr *e = xexpr_new(EX_VAR);
    if (p->tok.kind == TK_NAME) { e->str = xdup(p->tok.text); xps_next(p); }
    else { p->err = 1; p->errmsg = xdup("expected variable name"); }
    return e;
  }
  p->err = 1; p->errmsg = xdup("expected expression");
  return xexpr_new(EX_STR);
}
static void path_add_step(XExpr *path, XStep st) {
  path->steps = (XStep *)GC_MALLOC(sizeof(XStep) * (size_t)(path->nsteps + 1));
  if (path->nsteps) memcpy(path->steps, path->steps - 1, 0);
  /* allocate-copy to avoid realloc of old pointer */
  static XStep *last = NULL; (void)last;
  XStep *ns = (XStep *)GC_MALLOC(sizeof(XStep) * (size_t)(path->nsteps + 1));
  if (path->nsteps) memcpy(ns, path->steps, sizeof(XStep) * (size_t)path->nsteps);
  ns[path->nsteps++] = st; path->steps = ns;
}
static XExpr *parse_path(XPs *p) {
  XExpr *base = NULL;
  XStep *steps = NULL; int nsteps = 0;
  int abs = 0;
  if (xps_accept(p, TK_SLASH)) {
    abs = 1;
    if (p->tok.kind == TK_END || p->tok.kind == TK_RP || p->tok.kind == TK_RB || p->tok.kind == TK_COMMA ||
        p->tok.kind == TK_EQ || p->tok.kind == TK_NE || p->tok.kind == TK_LT || p->tok.kind == TK_LE ||
        p->tok.kind == TK_GT || p->tok.kind == TK_GE || p->tok.kind == TK_PIPE) {
      XExpr *e = xexpr_new(EX_PATH); e->abs = 1; return e;
    }
    int is_step = 0; XStep st = parse_step(p, &is_step);
    if (!is_step) { p->err = 1; p->errmsg = xdup("expected path step"); }
    else {
      steps = (XStep *)GC_MALLOC(sizeof(XStep)); steps[nsteps++] = st;
    }
  } else if (xps_accept(p, TK_DSLASH)) {
    abs = 1;
    XStep ds; memset(&ds, 0, sizeof ds); ds.axis = AX_DESCENDANT_OR_SELF; ds.test = NT_NODE;
    steps = (XStep *)GC_MALLOC(sizeof(XStep)); steps[nsteps++] = ds;
    int is_step = 0; XStep st = parse_step(p, &is_step);
    if (!is_step) { p->err = 1; p->errmsg = xdup("expected path step"); }
    else {
      XStep *ns = (XStep *)GC_MALLOC(sizeof(XStep) * (size_t)(nsteps + 1));
      if (nsteps) memcpy(ns, steps, sizeof(XStep) * (size_t)nsteps);
      ns[nsteps++] = st; steps = ns;
    }
  } else {
    XExpr *first = parse_step_expr(p);
    if (first->type == EX_STEP) {
      steps = (XStep *)GC_MALLOC(sizeof(XStep)); steps[nsteps++] = first->step;
    } else {
      base = first;
    }
  }
  while (p->tok.kind == TK_SLASH || p->tok.kind == TK_DSLASH) {
    int desc = p->tok.kind == TK_DSLASH;
    xps_next(p);
    if (desc) {
      XStep ds; memset(&ds, 0, sizeof ds); ds.axis = AX_DESCENDANT_OR_SELF; ds.test = NT_NODE;
      XStep *ns = (XStep *)GC_MALLOC(sizeof(XStep) * (size_t)(nsteps + 1));
      if (nsteps) memcpy(ns, steps, sizeof(XStep) * (size_t)nsteps);
      ns[nsteps++] = ds; steps = ns;
    }
    int is_step = 0; XStep st = parse_step(p, &is_step);
    if (!is_step) { p->err = 1; p->errmsg = xdup("expected path step"); break; }
    XStep *ns = (XStep *)GC_MALLOC(sizeof(XStep) * (size_t)(nsteps + 1));
    if (nsteps) memcpy(ns, steps, sizeof(XStep) * (size_t)nsteps);
    ns[nsteps++] = st; steps = ns;
  }
  if (!base && !abs && nsteps == 1 && p->tok.kind != TK_END && p->tok.kind != TK_RP && p->tok.kind != TK_RB &&
      p->tok.kind != TK_COMMA && p->tok.kind != TK_PIPE && p->tok.kind != TK_EQ && p->tok.kind != TK_NE &&
      p->tok.kind != TK_LT && p->tok.kind != TK_LE && p->tok.kind != TK_GT && p->tok.kind != TK_GE) {
    /* keep as path anyway */
  }
  XExpr *e = xexpr_new(EX_PATH);
  e->abs = abs; e->base = base; e->steps = steps; e->nsteps = nsteps;
  return e;
}
static XExpr *parse_unary(XPs *p) {
  if (xps_accept(p, TK_MINUS)) {
    XExpr *e = xexpr_new(EX_UNARY); e->op = TK_MINUS; e->left = parse_unary(p); return e;
  }
  return parse_path(p);
}
static XExpr *parse_mul(XPs *p) {
  XExpr *e = parse_unary(p);
  for (;;) {
    int op = 0;
    if (p->tok.kind == TK_STAR) op = '*';
    else if (xps_name_is(p, "div")) op = '/';
    else if (xps_name_is(p, "mod")) op = '%';
    if (!op) break;
    xps_next(p);
    XExpr *r = parse_unary(p);
    XExpr *b = xexpr_new(EX_BINARY); b->op = op; b->left = e; b->right = r; e = b;
  }
  return e;
}
static XExpr *parse_add(XPs *p) {
  XExpr *e = parse_mul(p);
  for (;;) {
    if (p->tok.kind != TK_PLUS && p->tok.kind != TK_MINUS) break;
    int op = p->tok.kind == TK_PLUS ? '+' : '-'; xps_next(p);
    XExpr *r = parse_mul(p);
    XExpr *b = xexpr_new(EX_BINARY); b->op = op; b->left = e; b->right = r; e = b;
  }
  return e;
}
static XExpr *parse_rel(XPs *p) {
  XExpr *e = parse_add(p);
  for (;;) {
    if (p->tok.kind != TK_LT && p->tok.kind != TK_LE && p->tok.kind != TK_GT && p->tok.kind != TK_GE) break;
    int op = p->tok.kind; xps_next(p);
    XExpr *r = parse_add(p);
    XExpr *b = xexpr_new(EX_BINARY); b->op = op; b->left = e; b->right = r; e = b;
  }
  return e;
}
static XExpr *parse_equality(XPs *p) {
  XExpr *e = parse_rel(p);
  for (;;) {
    if (p->tok.kind != TK_EQ && p->tok.kind != TK_NE) break;
    int op = p->tok.kind; xps_next(p);
    XExpr *r = parse_rel(p);
    XExpr *b = xexpr_new(EX_BINARY); b->op = op; b->left = e; b->right = r; e = b;
  }
  return e;
}
static XExpr *parse_and(XPs *p) {
  XExpr *e = parse_equality(p);
  while (xps_name_is(p, "and")) {
    xps_next(p); XExpr *r = parse_equality(p);
    XExpr *b = xexpr_new(EX_BINARY); b->op = 100; b->left = e; b->right = r; e = b;
  }
  return e;
}
static XExpr *parse_or(XPs *p) {
  XExpr *e = parse_and(p);
  while (xps_name_is(p, "or")) {
    xps_next(p); XExpr *r = parse_and(p);
    XExpr *b = xexpr_new(EX_BINARY); b->op = 101; b->left = e; b->right = r; e = b;
  }
  return e;
}
static XExpr *parse_xexpr(XPs *p) {
  XExpr *e = parse_or(p);
  while (xps_accept(p, TK_PIPE)) {
    XExpr *r = parse_or(p);
    XExpr *u = xexpr_new(EX_UNION); u->left = e; u->right = r; e = u;
  }
  return e;
}
static XExpr *xpath_parse(const char *s) {
  XPs p; memset(&p, 0, sizeof p); p.s = s; p.n = (int)strlen(s);
  xps_next(&p);
  XExpr *e = parse_xexpr(&p);
  if (!p.err && p.tok.kind != TK_END) { p.err = 1; p.errmsg = xdup("unexpected trailing token"); }
  if (p.err) {
    jc_class *k = jc_class_for_name("javax/xml/xpath/XPathExpressionException");
    jc_throw_class(k, p.errmsg ? p.errmsg : "invalid XPath expression");
  }
  return e;
}

/* ------------------------------------------------------------ XPath eval */

typedef struct { XNode *node; int pos, size; XNode *doc; int64_t nsctx, varresolver; } XCtx;

static char *nsctx_lookup(int64_t nsctx, const char *prefix) {
  if (!prefix) prefix = "";
  if (streq(prefix, "xml")) return xdup("http://www.w3.org/XML/1998/namespace");
  if (nsctx) {
    jc_class *iface = jc_class_for_name("javax/xml/namespace/NamespaceContext");
    void *fn = jc_itab_lookup_opt(jc_class_of(nsctx), iface, "getNamespaceURI", "(Ljava/lang/String;)Ljava/lang/String;");
    if (fn) {
      int64_t r = ((int64_t (*)(int64_t, int64_t))fn)(nsctx, S(prefix));
      if (r) return jstr_c(r);
    }
  }
  return xdup("");
}
static int xname_test(const char *test, XNode *n, XCtx *ctx) {
  if (!test || !n) return 0;
  if (n->type != XN_ELEMENT && n->type != XN_ATTR) return 0;
  if (test[0] == '*') return 1;
  const char *nuri = n->uri ? n->uri : "";
  const char *colon = strchr(test, ':');
  if (colon) {
    char *pfx = xstrdup(test, (int)(colon - test));
    const char *loc = colon + 1;
    char *uri = nsctx_lookup(ctx->nsctx, pfx);
    int m = streq(uri, nuri) &&
            (streq(loc, "*") || streq(loc, n->local ? n->local : n->name));
    return m;
  }
  if (*nuri) return 0;
  const char *nm = n->local ? n->local : n->name;
  return streq(test, nm) || streq(test, n->name);
}
static int xstep_match(XStep *st, XNode *n, XCtx *ctx) {
  if (!st || !n) return 0;
  switch (st->test) {
  case NT_NODE: return 1;
  case NT_TEXT: return n->type == XN_TEXT || n->type == XN_CDATA;
  case NT_COMMENT: return n->type == XN_COMMENT;
  case NT_PI: return n->type == XN_PI;
  case NT_STAR: {
    if (st->axis == AX_ATTRIBUTE) return n->type == XN_ATTR;
    return n->type == XN_ELEMENT;
  }
  case NT_NAME: return xname_test(st->name, n, ctx);
  }
  return 0;
}
static void axis_collect(XStep *st, XNode *n, XCtx *ctx, XVal *out) {
  if (!n) return;
  switch (st->axis) {
  case AX_SELF: if (xstep_match(st, n, ctx)) xv_add(out, n); break;
  case AX_PARENT: if (n->parent && xstep_match(st, n->parent, ctx)) xv_add(out, n->parent); break;
  case AX_CHILD:
    for (int i = 0; i < n->nchild; i++) if (xstep_match(st, n->children[i], ctx)) xv_add(out, n->children[i]);
    break;
  case AX_ATTRIBUTE:
    for (int i = 0; i < n->nattr; i++) if (xstep_match(st, n->attrs[i], ctx)) xv_add(out, n->attrs[i]);
    break;
  case AX_DESCENDANT: case AX_DESCENDANT_OR_SELF: {
    if (st->axis == AX_DESCENDANT_OR_SELF && xstep_match(st, n, ctx)) xv_add(out, n);
    for (int i = 0; i < n->nchild; i++) {
      XNode *c = n->children[i];
      if (xstep_match(st, c, ctx)) xv_add(out, c);
      XStep sub = *st; sub.axis = AX_DESCENDANT; axis_collect(&sub, c, ctx, out);
    }
    break;
  }
  case AX_ANCESTOR: case AX_ANCESTOR_OR_SELF: {
    XNode *cur = st->axis == AX_ANCESTOR_OR_SELF ? n : n->parent;
    while (cur) { if (xstep_match(st, cur, ctx)) xv_add(out, cur); cur = cur->parent; }
    break;
  }
  case AX_FOLLOWING_SIBLING: {
    if (!n->parent) break;
    int i = node_index_child(n->parent, n);
    for (int j = i + 1; j >= 0 && j < n->parent->nchild; j++) if (xstep_match(st, n->parent->children[j], ctx)) xv_add(out, n->parent->children[j]);
    break;
  }
  case AX_PRECEDING_SIBLING: {
    if (!n->parent) break;
    int i = node_index_child(n->parent, n);
    for (int j = i - 1; j >= 0; j--) if (xstep_match(st, n->parent->children[j], ctx)) xv_add(out, n->parent->children[j]);
    break;
  }
  }
}
static XVal xeval(XExpr *e, XCtx *ctx);
static void xapply_preds(XVal *v, XExpr **preds, int npreds, XCtx *ctx) {
  if (!preds || v->type != XV_NODESET) return;
  for (int pi = 0; pi < npreds; pi++) {
    XNode **keep = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)(v->n > 0 ? v->n : 1));
    int kn = 0;
    int total = v->n;
    for (int i = 0; i < total; i++) {
      XCtx c = *ctx; c.node = v->nodes[i]; c.pos = i + 1; c.size = total;
      XVal pv = xeval(preds[pi], &c);
      int keepit = 0;
      if (pv.type == XV_NUMBER) keepit = (i + 1 == (int)pv.num);
      else keepit = xv_bool_value(&pv);
      if (keepit) keep[kn++] = v->nodes[i];
    }
    v->nodes = keep; v->n = kn; v->cap = kn;
  }
}
static int xval_compare(int op, XVal *a, XVal *b) {
  if (op == '=' || op == TK_EQ) return xv_equal(a, b);
  if (op == TK_NE) return !xv_equal(a, b);
  if (a->type == XV_NODESET || b->type == XV_NODESET) {
    XVal *ns = a->type == XV_NODESET ? a : b;
    XVal *o = a->type == XV_NODESET ? b : a;
    for (int i = 0; i < ns->n; i++) {
      XVal tmp = xv_str(xnode_string_value(ns->nodes[i]));
      double da = xv_number(&tmp), db = xv_number(o);
      if (a->type == XV_NODESET) {
        if (op == TK_LT ? da < db : op == TK_LE ? da <= db : op == TK_GT ? da > db : da >= db) return 1;
      } else {
        if (op == TK_LT ? db < da : op == TK_LE ? db <= da : op == TK_GT ? db > da : db >= da) return 1;
      }
    }
    return 0;
  }
  double da = xv_number(a), db = xv_number(b);
  switch (op) {
  case TK_LT: return da < db;
  case TK_LE: return da <= db;
  case TK_GT: return da > db;
  case TK_GE: return da >= db;
  }
  return 0;
}
static int64_t call_var_resolver(XCtx *ctx, const char *name, XVal *out) {
  if (!ctx->varresolver) return 0;
  jc_class *iface = jc_class_for_name("javax/xml/xpath/XPathVariableResolver");
  void *fn = jc_itab_lookup_opt(jc_class_of(ctx->varresolver), iface, "resolveVariable", "(Ljavax/xml/namespace/QName;)Ljava/lang/Object;");
  if (!fn) return 0;
  int64_t qn = make_qname_obj("", name, NULL);
  int64_t obj = ((int64_t (*)(int64_t, int64_t))fn)(ctx->varresolver, qn);
  if (!obj) { *out = xv_str(""); return 1; }
  jc_class *k = jc_class_of(obj);
  const char *cn = k ? k->name : "";
  if (streq(cn, "java/lang/String")) { *out = xv_str(jstr_c(obj)); return 1; }
  if (streq(cn, "java/lang/Boolean")) { *out = xv_bool(jc_unbox(obj) != 0); return 1; }
  if (streq(cn, "java/lang/Integer") || streq(cn, "java/lang/Long") || streq(cn, "java/lang/Short") || streq(cn, "java/lang/Byte")) {
    *out = xv_num((double)jc_unbox(obj)); return 1;
  }
  if (streq(cn, "java/lang/Double") || streq(cn, "java/lang/Float")) {
    int64_t bits = jc_unbox(obj); double d;
    if (streq(cn, "java/lang/Float")) { uint32_t u = (uint32_t)bits; float f; memcpy(&f, &u, 4); d = f; }
    else memcpy(&d, &bits, 8);
    *out = xv_num(d); return 1;
  }
  return 0;
}
static XVal xeval_func(XExpr *e, XCtx *ctx) {
  const char *fn = e->str ? e->str : "";
  XVal *args = NULL;
  if (e->nargs) {
    args = (XVal *)GC_MALLOC(sizeof(XVal) * (size_t)e->nargs);
    for (int i = 0; i < e->nargs; i++) args[i] = xeval(e->args[i], ctx);
  }
#define ARG_STR(i) ((i) < e->nargs ? xv_string_value(&args[i]) : xnode_string_value(ctx->node))
  if (streq(fn, "position")) return xv_num(ctx->pos);
  if (streq(fn, "last")) return xv_num(ctx->size);
  if (streq(fn, "count")) return xv_num(e->nargs && args[0].type == XV_NODESET ? args[0].n : 0);
  if (streq(fn, "true")) return xv_bool(1);
  if (streq(fn, "false")) return xv_bool(0);
  if (streq(fn, "not")) return xv_bool(e->nargs ? !xv_bool_value(&args[0]) : 0);
  if (streq(fn, "boolean")) return xv_bool(e->nargs ? xv_bool_value(&args[0]) : 0);
  if (streq(fn, "string")) return xv_str(ARG_STR(0));
  if (streq(fn, "number")) {
    if (!e->nargs) { XVal t = xv_str(xnode_string_value(ctx->node)); return xv_num(xv_number(&t)); }
    return xv_num(xv_number(&args[0]));
  }
  if (streq(fn, "name") || streq(fn, "local-name") || streq(fn, "namespace-uri")) {
    XNode *n = ctx->node;
    if (e->nargs && args[0].type == XV_NODESET) n = args[0].n ? args[0].nodes[0] : NULL;
    if (!n) return xv_str("");
    if (streq(fn, "name")) return xv_str(n->name ? n->name : "");
    if (streq(fn, "local-name")) return xv_str(n->local ? n->local : (n->name ? n->name : ""));
    return xv_str(n->uri ? n->uri : "");
  }
  if (streq(fn, "concat")) {
    XBuf b; buf_init(&b);
    for (int i = 0; i < e->nargs; i++) buf_put(&b, xv_string_value(&args[i]));
    return xv_str(buf_str(&b));
  }
  if (streq(fn, "contains")) {
    const char *a = ARG_STR(0), *b = ARG_STR(1); return xv_bool(strstr(a ? a : "", b ? b : "") != NULL);
  }
  if (streq(fn, "starts-with")) {
    const char *a = ARG_STR(0), *b = ARG_STR(1); return xv_bool(strncmp(a ? a : "", b ? b : "", strlen(b ? b : "")) == 0);
  }
  if (streq(fn, "ends-with")) {
    const char *a = ARG_STR(0), *b = ARG_STR(1); int la = (int)strlen(a), lb = (int)strlen(b);
    return xv_bool(la >= lb && memcmp(a + la - lb, b, (size_t)lb) == 0);
  }
  if (streq(fn, "string-length")) { const char *a = ARG_STR(0); return xv_num((double)strlen(a ? a : "")); }
  if (streq(fn, "normalize-space")) {
    const char *a = ARG_STR(0); XBuf b; buf_init(&b); int in = 0;
    for (; a && *a; a++) {
      if (isspace((unsigned char)*a)) { if (b.len && !in) { in = 1; } }
      else { if (in && b.len) buf_putc(&b, ' '); in = 0; buf_putc(&b, *a); }
    }
    return xv_str(buf_str(&b));
  }
  if (streq(fn, "substring")) {
    const char *s = ARG_STR(0);
    double start = e->nargs > 1 ? xv_number(&args[1]) : 1;
    int len = (int)strlen(s ? s : "");
    int st = (int)floor(start + 0.5) - 1;
    int en = len;
    if (e->nargs > 2) {
      double l = xv_number(&args[2]);
      en = st + (int)floor(l + 0.5);
      if (en > len) en = len;
    }
    if (st < 0) st = 0;
    if (en < st) en = st;
    if (st > len) st = len;
    return xv_str(xstrdup(s + st, en - st));
  }
  if (streq(fn, "substring-before") || streq(fn, "substring-after")) {
    const char *s = ARG_STR(0), *t = ARG_STR(1);
    char *p = strstr(s ? s : "", t ? t : "");
    if (!p) return xv_str("");
    if (streq(fn, "substring-before")) return xv_str(xstrdup(s, (int)(p - s)));
    return xv_str(xdup(p + strlen(t)));
  }
  if (streq(fn, "translate")) {
    const char *s = ARG_STR(0), *from = ARG_STR(1), *to = ARG_STR(2);
    XBuf b; buf_init(&b);
    for (; s && *s; s++) {
      const char *p = strchr(from ? from : "", *s);
      if (p) { int idx = (int)(p - from); if (to && idx < (int)strlen(to)) buf_putc(&b, to[idx]); }
      else buf_putc(&b, *s);
    }
    return xv_str(buf_str(&b));
  }
  if (streq(fn, "sum") || streq(fn, "min") || streq(fn, "max")) {
    if (!e->nargs || args[0].type != XV_NODESET) return xv_num(0);
    double sum = 0, mn = INFINITY, mx = -INFINITY;
    for (int i = 0; i < args[0].n; i++) {
      XVal t = xv_str(xnode_string_value(args[0].nodes[i]));
      double d = xv_number(&t); sum += d; if (d < mn) mn = d; if (d > mx) mx = d;
    }
    if (args[0].n == 0) return xv_num(NAN);
    if (streq(fn, "sum")) return xv_num(sum);
    return xv_num(streq(fn, "min") ? mn : mx);
  }
  if (streq(fn, "floor") || streq(fn, "ceiling") || streq(fn, "round")) {
    double d = 0;
    if (e->nargs) d = xv_number(&args[0]);
    else { XVal tv = xv_str(xnode_string_value(ctx->node)); d = xv_number(&tv); }
    if (streq(fn, "floor")) d = floor(d);
    else if (streq(fn, "ceiling")) d = ceil(d);
    else d = floor(d + 0.5);
    return xv_num(d);
  }
#undef ARG_STR
  {
    jc_class *k = jc_class_for_name("javax/xml/xpath/XPathExpressionException");
    XBuf b; buf_init(&b); buf_put(&b, "unknown XPath function: "); buf_put(&b, fn);
    jc_throw_class(k, buf_str(&b));
  }
  return xv_str("");
}
static XVal xeval(XExpr *e, XCtx *ctx) {
  if (!e) return xv_str("");
  switch (e->type) {
  case EX_STR: return xv_str(e->str ? e->str : "");
  case EX_NUM: return xv_num(e->num);
  case EX_VAR: {
    XVal v;
    if (call_var_resolver(ctx, e->str ? e->str : "", &v)) return v;
    return xv_str("");
  }
  case EX_FUNC: return xeval_func(e, ctx);
  case EX_UNARY: { XVal v = xeval(e->left, ctx); return xv_num(-xv_number(&v)); }
  case EX_BINARY: {
    if (e->op == 100) { XVal l = xeval(e->left, ctx); if (!xv_bool_value(&l)) return xv_bool(0); XVal r = xeval(e->right, ctx); return xv_bool(xv_bool_value(&r)); }
    if (e->op == 101) { XVal l = xeval(e->left, ctx); if (xv_bool_value(&l)) return xv_bool(1); XVal r = xeval(e->right, ctx); return xv_bool(xv_bool_value(&r)); }
    if (e->op == TK_EQ || e->op == TK_NE || e->op == TK_LT || e->op == TK_LE || e->op == TK_GT || e->op == TK_GE) {
      XVal l = xeval(e->left, ctx), r = xeval(e->right, ctx);
      return xv_bool(xval_compare(e->op, &l, &r));
    }
    XVal l = xeval(e->left, ctx), r = xeval(e->right, ctx);
    double a = xv_number(&l), b = xv_number(&r);
    switch (e->op) {
    case '+': return xv_num(a + b);
    case '-': return xv_num(a - b);
    case '*': return xv_num(a * b);
    case '/': return xv_num(b == 0 ? ((a < 0 || (a == 0 && signbit(a))) ? -INFINITY : INFINITY) : a / b);
    case '%': return xv_num(b == 0 ? NAN : fmod(a, b));
    }
    return xv_num(0);
  }
  case EX_UNION: {
    XVal l = xeval(e->left, ctx), r = xeval(e->right, ctx), out = xv_nodeset();
    xv_add_val(&out, &l); xv_add_val(&out, &r); return out;
  }
  case EX_FILTER: {
    XVal v = xeval(e->left, ctx);
    xapply_preds(&v, e->preds, e->npreds, ctx);
    return v;
  }
  case EX_STEP: {
    XVal out = xv_nodeset();
    axis_collect(&e->step, ctx->node, ctx, &out);
    xapply_preds(&out, e->step.preds, e->step.npreds, ctx);
    return out;
  }
  case EX_PATH: {
    if (e->base && e->nsteps == 0 && !e->abs) return xeval(e->base, ctx);
    XVal cur;
    if (e->base) {
      cur = xeval(e->base, ctx);
      if (cur.type != XV_NODESET) { cur = xv_nodeset(); if (e->base->type == EX_FUNC || e->base->type == EX_FILTER) xv_add(&cur, ctx->node); }
    } else {
      cur = xv_nodeset();
      if (e->abs) xv_add(&cur, ctx->doc ? ctx->doc : ctx->node);
      else xv_add(&cur, ctx->node);
    }
    for (int si = 0; si < e->nsteps; si++) {
      XStep *st = &e->steps[si];
      XVal next = xv_nodeset();
      for (int ni = 0; ni < cur.n; ni++) {
        XCtx nc = *ctx; nc.node = cur.nodes[ni];
        XVal part = xv_nodeset();
        axis_collect(st, cur.nodes[ni], &nc, &part);
        xapply_preds(&part, st->preds, st->npreds, &nc);
        xv_add_val(&next, &part);
      }
      cur = next;
    }
    return cur;
  }
  }
  return xv_str("");
}
static XVal xpath_eval_expr(const char *expr, XNode *node, int64_t nsctx, int64_t varresolver) {
  XExpr *e = xpath_parse(expr ? expr : "");
  XNode *doc = doc_of_node(node);
  XCtx ctx; memset(&ctx, 0, sizeof ctx);
  ctx.node = node ? node : doc; ctx.doc = doc; ctx.pos = 1; ctx.size = 1;
  ctx.nsctx = nsctx; ctx.varresolver = varresolver;
  return xeval(e, &ctx);
}
static int64_t xval_to_java(XVal *v, const char *rtype) {
  if (!rtype || !*rtype) rtype = "string";
  if (streq(rtype, "nodeset")) {
    XNode **arr = NULL;
    if (v->type == XV_NODESET && v->n) {
      arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)v->n);
      memcpy(arr, v->nodes, sizeof(XNode *) * (size_t)v->n);
    }
    return wrap_list_nodes(arr, v->type == XV_NODESET ? v->n : 0, NULL, 0);
  }
  if (streq(rtype, "node")) {
    return (v->type == XV_NODESET && v->n) ? wrap_node(v->nodes[0]) : 0;
  }
  if (streq(rtype, "boolean")) return v->type && xv_bool_value(v) ? jc_box_true() : jc_box_false();
  if (streq(rtype, "number")) {
    double d = xv_number(v);
    int64_t bits; memcpy(&bits, &d, 8);
    return jc_box(jc_class_for_name("java/lang/Double"), bits);
  }
  return S(xv_string_value(v));
}
static XNode *xpath_object_node(int64_t obj) {
  if (!obj) return NULL;
  jc_class *k = jc_class_of(obj);
  const char *cn = k ? k->name : "";
  if (strncmp(cn, "org/w3c/dom/", 12) == 0) return node_of(obj);
  return NULL;
}
static XNode *xpath_parse_input_source(int64_t isrc) {
  char *data = NULL; int len = 0;
  read_input_source(isrc, &data, &len);
  char *emsg = NULL; int el = 0, ec = 0;
  XNode *doc = xml_parse(data, len, 1, 1, &el, &ec, &emsg);
  if (!doc) {
    jc_class *k = jc_class_for_name("javax/xml/xpath/XPathExpressionException");
    jc_throw_class(k, emsg ? emsg : "XML parse error");
  }
  return doc;
}

/* ---------------------------------------------------------- XPath API ops */

typedef struct { char *expr; int64_t nsctx, varresolver, fnresolver; } XXPathState;
static XXPathState *xp_state(int64_t o) { return o ? (XXPathState *)xstate(o) : NULL; }
static int64_t xp_new_obj(const char *cls, XXPathState *src) {
  jc_class *k = jc_class_for_name(cls);
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  XXPathState *s = (XXPathState *)GC_MALLOC(sizeof(XXPathState));
  memset(s, 0, sizeof *s);
  if (src) { s->nsctx = src->nsctx; s->varresolver = src->varresolver; s->fnresolver = src->fnresolver; }
  xsetstate(o, s);
  return o;
}
static int64_t xp_eval_common(int64_t stateObj, int64_t exprObj, int64_t itemObj, int64_t qnameObj, int use_rtype) {
  XXPathState *s = xp_state(stateObj);
  char *expr = exprObj ? jstr_c(exprObj) : NULL;
  XNode *node = xpath_object_node(itemObj);
  if (!node && itemObj) {
    /* NodeList or String/DOM input */
    jc_class *k = jc_class_of(itemObj);
    if (k && strcmp(k->name, "org/w3c/dom/NodeList") == 0) {
      XList *l = list_of(itemObj); if (l && l->n) node = l->nodes[0];
    } else if (k && strcmp(k->name, "javax/xml/transform/dom/DOMSource") == 0) {
      XDomSource *ds = (XDomSource *)xstate(itemObj); if (ds) node = node_of(ds->node);
    }
  }
  XVal v = xpath_eval_expr(expr, node, s ? s->nsctx : 0, s ? s->varresolver : 0);
  const char *rtype = "string";
  if (use_rtype && qnameObj) {
    XQName *q = qname_of(qnameObj);
    if (q && q->local) rtype = q->local;
  }
  return xval_to_java(&v, rtype);
}
static int64_t xpath_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_xpath_factory_newInstance: case XO_xpath_factory_newInstance_uri:
    return xp_new_obj("javax/xml/xpath/XPathFactory", NULL);
  case XO_xpath_factory_isObjectModelSupported: return 1;
  case XO_xpath_factory_newXPath: return xp_new_obj("javax/xml/xpath/XPath", xp_state(self));
  case XO_xpath_factory_setFeature: return 0;
  case XO_xpath_factory_getFeature: return 1;
  case XO_xpath_factory_setNamespaceContext: case XO_xpath_factory_setVariableResolver: case XO_xpath_factory_setXPathFunctionResolver: {
    XXPathState *s = xp_state(self);
    if (op == XO_xpath_factory_setNamespaceContext) s->nsctx = a;
    else if (op == XO_xpath_factory_setVariableResolver) s->varresolver = a;
    else s->fnresolver = a;
    return 0;
  }
  case XO_xpath_factory_getNamespaceContext: return xp_state(self)->nsctx;
  case XO_xpath_factory_getVariableResolver: return xp_state(self)->varresolver;
  case XO_xpath_factory_getXPathFunctionResolver: return xp_state(self)->fnresolver;
  case XO_xpath_compile: {
    XXPathState *s = xp_state(self);
    int64_t o = xp_new_obj("javax/xml/xpath/XPathExpression", s);
    xp_state(o)->expr = xdup(jstr_c(a));
    return o;
  }
  case XO_xpath_evaluate_obj_qname: return xp_eval_common(self, a, b, c, 1);
  case XO_xpath_evaluate_obj: return xp_eval_common(self, a, b, 0, 0);
  case XO_xpath_evaluate_inputsource: {
    XNode *node = xpath_parse_input_source(b);
    XXPathState *s = xp_state(self);
    XVal v = xpath_eval_expr(jstr_c(a), node, s->nsctx, s->varresolver);
    return xval_to_java(&v, "string");
  }
  case XO_xpath_evaluate_expr_obj_qname: {
    XNode *node = xpath_parse_input_source(b);
    XXPathState *s = xp_state(self);
    XVal v = xpath_eval_expr(jstr_c(a), node, s->nsctx, s->varresolver);
    const char *rtype = "string";
    if (c) { XQName *q = qname_of(c); if (q && q->local) rtype = q->local; }
    return xval_to_java(&v, rtype);
  }
  case XO_xpath_setNamespaceContext: xp_state(self)->nsctx = a; return 0;
  case XO_xpath_getNamespaceContext: return xp_state(self)->nsctx;
  case XO_xpath_setVariableResolver: xp_state(self)->varresolver = a; return 0;
  case XO_xpath_getVariableResolver: return xp_state(self)->varresolver;
  case XO_xpath_setXPathFunctionResolver: xp_state(self)->fnresolver = a; return 0;
  case XO_xpath_getXPathFunctionResolver: return xp_state(self)->fnresolver;
  case XO_xpath_reset: return 0;
  case XO_xp_expr_evaluate_obj_qname: {
    XXPathState *s = xp_state(self);
    char *expr = s && s->expr ? s->expr : "";
    XNode *node = xpath_object_node(a);
    XVal v = xpath_eval_expr(expr, node, s ? s->nsctx : 0, s ? s->varresolver : 0);
    const char *rtype = "string";
    if (b) { XQName *q = qname_of(b); if (q && q->local) rtype = q->local; }
    return xval_to_java(&v, rtype);
  }
  case XO_xp_expr_evaluate_obj: {
    XXPathState *s = xp_state(self);
    XVal v = xpath_eval_expr(s && s->expr ? s->expr : "", xpath_object_node(a), s ? s->nsctx : 0, s ? s->varresolver : 0);
    return xval_to_java(&v, "string");
  }
  case XO_xp_expr_evaluate_inputsource_qname: case XO_xp_expr_evaluate_inputsource: {
    XXPathState *s = xp_state(self);
    XNode *node = xpath_parse_input_source(a);
    XVal v = xpath_eval_expr(s && s->expr ? s->expr : "", node, s ? s->nsctx : 0, s ? s->varresolver : 0);
    const char *rtype = "string";
    if (op == XO_xp_expr_evaluate_inputsource_qname && b) { XQName *q = qname_of(b); if (q && q->local) rtype = q->local; }
    return xval_to_java(&v, rtype);
  }
  }
  *done = 0; return 0;
}

/* ---------------------------------------------------------- Transform/XSLT */

typedef struct { char *key; int64_t val; } XProp;
typedef struct {
  XNode *stylesheet;
  int64_t uriResolver, errorListener;
  XProp *props; int nprops, cprops;
  XProp *params; int nparams, cparams;
} XTransformerState;
typedef struct { int64_t uriResolver, errorListener; } XFormFactory;

static XTransformerState *ts_of(int64_t o) { return o ? (XTransformerState *)xstate(o) : NULL; }
static XStreamSource *ss_of(int64_t o) { return o ? (XStreamSource *)xstate(o) : NULL; }
static XStreamResult *sr_of(int64_t o) { return o ? (XStreamResult *)xstate(o) : NULL; }
static XDomSource *ds_of(int64_t o) { return o ? (XDomSource *)xstate(o) : NULL; }
static XDomResult *dr_of(int64_t o) { return o ? (XDomResult *)xstate(o) : NULL; }

static void prop_set(XProp **arr, int *n, int *cap, const char *key, int64_t val) {
  if (!key) return;
  for (int i = 0; i < *n; i++) if (streq((*arr)[i].key, key)) { (*arr)[i].val = val; return; }
  if (*n == *cap) {
    int nc = *cap ? *cap * 2 : 8;
    XProp *na = (XProp *)GC_MALLOC(sizeof(XProp) * (size_t)nc);
    if (*n) memcpy(na, *arr, sizeof(XProp) * (size_t)*n);
    *arr = na; *cap = nc;
  }
  (*arr)[*n].key = xdup(key); (*arr)[*n].val = val; (*n)++;
}
static int64_t prop_get(XProp *arr, int n, const char *key) {
  for (int i = 0; i < n; i++) if (streq(arr[i].key, key)) return arr[i].val;
  return 0;
}
static char *ts_prop(XTransformerState *ts, const char *key, const char *def) {
  if (ts) {
    int64_t v = prop_get(ts->props, ts->nprops, key);
    if (v) return jstr_c(v);
  }
  return xdup(def ? def : "");
}
static void ts_scan_output(XTransformerState *ts) {
  if (!ts || !ts->stylesheet) return;
  XNode *root = ts->stylesheet;
  if (root->type == XN_DOCUMENT) root = first_element(root);
  if (!root) return;
  for (int i = 0; i < root->nchild; i++) {
    XNode *c = root->children[i];
    if (c->type == XN_ELEMENT && c->local && streq(c->local, "output")) {
      for (int j = 0; j < c->nattr; j++) {
        XNode *a = c->attrs[j];
        if (streq(a->name, "method") || streq(a->name, "omit-xml-declaration") ||
            streq(a->name, "indent") || streq(a->name, "encoding") ||
            streq(a->name, "version")) prop_set(&ts->props, &ts->nprops, &ts->cprops, a->name, S(a->value));
      }
    }
  }
}
static XNode *source_to_node(int64_t srcObj) {
  if (!srcObj) return NULL;
  jc_class *k = jc_class_of(srcObj);
  const char *cn = k ? k->name : "";
  if (strncmp(cn, "org/w3c/dom/", 12) == 0) return node_of(srcObj);
  if (strcmp(cn, "javax/xml/transform/stream/StreamSource") == 0) {
    XStreamSource *s = ss_of(srcObj);
    char *data = NULL; int len = 0;
    if (!s) return NULL;
    if (s->stream) read_stream_all(s->stream, &data, &len);
    else if (s->reader) read_reader_all(s->reader, &data, &len);
    else if (s->sys) read_file_all(jstr_c(s->sys), &data, &len);
    else { data = xdup(""); len = 0; }
    char *emsg = NULL; int el = 0, ec = 0;
    XNode *doc = xml_parse(data, len, 1, 1, &el, &ec, &emsg);
    if (!doc) {
      jc_class *ek = jc_class_for_name("javax/xml/transform/TransformerException");
      jc_throw_class(ek, emsg ? emsg : "XML parse error");
    }
    return doc;
  }
  if (strcmp(cn, "javax/xml/transform/dom/DOMSource") == 0) {
    XDomSource *s = ds_of(srcObj);
    return s ? node_of(s->node) : NULL;
  }
  if (strcmp(cn, "javax/xml/transform/sax/SAXSource") == 0) {
    XSaxSource *s = (XSaxSource *)xstate(srcObj);
    if (s && s->isrc) return xpath_parse_input_source(s->isrc);
    if (s && s->sys) {
      char *data = NULL; int len = 0; read_file_all(jstr_c(s->sys), &data, &len);
      char *emsg = NULL; int el = 0, ec = 0;
      return xml_parse(data, len, 1, 1, &el, &ec, &emsg);
    }
    return NULL;
  }
  if (strcmp(cn, "javax/xml/transform/stax/StAXSource") == 0) {
    XStaxRW *s = (XStaxRW *)xstate(srcObj);
    if (s && s->reader) {
      XStaxReader *r = stax_reader_of(s->reader);
      return r ? r->doc : NULL;
    }
    return NULL;
  }
  return NULL;
}
static void emit_sax_tree(XNode *root, int64_t handler) {
  if (!handler) return;
  XReaderState st; memset(&st, 0, sizeof st);
  sax_emit_doc(root && root->type == XN_DOCUMENT ? root : doc_of_node(root), &st, handler);
}
static void xml_write_result_node(int64_t resultObj, XNode *out, XTransformerState *ts) {
  if (!resultObj) return;
  jc_class *k = jc_class_of(resultObj);
  const char *cn = k ? k->name : "";
  if (strcmp(cn, "javax/xml/transform/dom/DOMResult") == 0) {
    XDomResult *r = dr_of(resultObj);
    if (!r) return;
    XNode *target = node_of(r->node);
    if (!target) { r->node = make_doc(); target = node_of(r->node); }
    if (target->type == XN_DOCUMENT) {
      for (int i = target->nchild; i > 0; i--) xnode_remove_child(target, target->children[i - 1]);
      XNode *src = out;
      if (src && (src->type == XN_FRAGMENT || src->type == XN_DOCUMENT)) {
        for (int i = 0; i < src->nchild; i++) xnode_add_child(target, xnode_clone(src->children[i], 1, target));
      } else if (src) xnode_add_child(target, xnode_clone(src, 1, target));
    } else {
      XNode *src = out;
      if (src && src->type == XN_FRAGMENT) {
        for (int i = 0; i < src->nchild; i++) xnode_add_child(target, xnode_clone(src->children[i], 1, doc_of_node(target)));
      } else if (src) xnode_add_child(target, xnode_clone(src, 1, doc_of_node(target)));
    }
    return;
  }
  if (strcmp(cn, "javax/xml/transform/sax/SAXResult") == 0) {
    XSaxResult *r = (XSaxResult *)xstate(resultObj);
    if (r && r->handler) {
      XNode *doc = out && out->type == XN_DOCUMENT ? out : NULL;
      if (!doc) {
        doc = xnode_new(XN_DOCUMENT); doc->name = xdup("#document"); doc->doc = doc;
        if (out && out->type == XN_FRAGMENT) {
          for (int i = 0; i < out->nchild; i++) xnode_add_child(doc, xnode_clone(out->children[i], 1, doc));
        } else if (out) xnode_add_child(doc, xnode_clone(out, 1, doc));
      }
      emit_sax_tree(doc, r->handler);
    }
    return;
  }
  char *method = ts_prop(ts, "method", "xml");
  char *omit = ts_prop(ts, "omit-xml-declaration", "no");
  XBuf b; buf_init(&b);
  if (streq(method, "text")) {
    if (out) buf_put(&b, xnode_string_value(out));
  } else {
    if (strcmp(cn, "javax/xml/transform/stream/StreamResult") == 0) {
      if (strcmp(omit, "yes") != 0 && !streq(method, "html")) {
        char *enc = ts_prop(ts, "encoding", "UTF-8");
        buf_put(&b, "<?xml version=\"1.0\" encoding=\""); buf_put(&b, enc); buf_put(&b, "\" standalone=\"no\"?>");
      }
    } else if (strcmp(cn, "javax/xml/transform/stax/StAXResult") == 0 && !streq(method, "text")) {
      if (strcmp(omit, "yes") != 0 && !streq(method, "html")) {
        char *enc = ts_prop(ts, "encoding", "UTF-8");
        buf_put(&b, "<?xml version=\"1.0\" encoding=\""); buf_put(&b, enc); buf_put(&b, "\" standalone=\"no\"?>");
      }
    }
    if (out) xml_serialize_node(&b, out, 1, 0);
  }
  if (strcmp(cn, "javax/xml/transform/stream/StreamResult") == 0) {
    write_stream_result(resultObj, buf_str(&b), b.len);
  } else if (strcmp(cn, "javax/xml/transform/stax/StAXResult") == 0) {
    XStaxRW *r = (XStaxRW *)xstate(resultObj);
    if (r && r->writer) {
      XStaxWriter *w = (XStaxWriter *)xstate(r->writer);
      if (w) { buf_put(&w->out, buf_str(&b)); stax_writer_flush_out(w); }
    }
  } else if (strncmp(cn, "org/w3c/dom/", 12) == 0) {
    /* direct node result */
  }
  (void)write_stream_result;
}
static int is_xsl_node(XNode *n, const char *local) {
  return n && n->type == XN_ELEMENT && streq(n->uri ? n->uri : "", "http://www.w3.org/1999/XSL/Transform") &&
         streq(n->local ? n->local : "", local);
}
static char *node_attr(XNode *n, const char *name) {
  XNode *a = n ? xnode_attr(n, name) : NULL;
  return xdup(a && a->value ? a->value : "");
}
static int template_match_simple(XNode *tpl, XNode *node, char *pattern, XNode *doc);
static void process_template_children(XNode *parent, XNode *src, XNode *outParent, XNode *curOut, XTransformerState *ts, XNode *doc);

static void output_append_text(XNode *parent, const char *s) {
  if (!parent || !s || !*s) return;
  if (parent->nchild > 0 && parent->children[parent->nchild - 1]->type == XN_TEXT) {
    XNode *last = parent->children[parent->nchild - 1];
    XBuf b; buf_init(&b); buf_put(&b, last->value); buf_put(&b, s);
    last->value = xdup(buf_str(&b)); return;
  }
  XNode *t = xnode_new(XN_TEXT); t->name = xdup("#text"); t->value = xdup(s); t->doc = doc_of_node(parent);
  xnode_add_child(parent, t);
}
static void output_append_node(XNode *parent, XNode *n, XNode *doc, int deep) {
  if (!parent || !n) return;
  if (n->type == XN_ATTR) {
    if (parent->type == XN_ELEMENT) xnode_set_attr(parent, n->name, n->value ? n->value : "");
    return;
  }
  if (n->type == XN_TEXT || n->type == XN_CDATA || n->type == XN_COMMENT || n->type == XN_PI) {
    XNode *c = xnode_clone(n, 1, doc);
    xnode_add_child(parent, c); return;
  }
  if (n->type == XN_DOCUMENT || n->type == XN_FRAGMENT) {
    for (int i = 0; i < n->nchild; i++) output_append_node(parent, n->children[i], doc, deep);
    return;
  }
  xnode_add_child(parent, xnode_clone(n, deep, doc));
}
static char *eval_expr_string(const char *expr, XNode *node) {
  XVal v = xpath_eval_expr(expr, node, 0, 0);
  return xv_to_cstr(&v);
}
static int eval_expr_bool(const char *expr, XNode *node) {
  XVal v = xpath_eval_expr(expr, node, 0, 0);
  return xv_bool_value(&v);
}
static XVal eval_select(const char *expr, XNode *node) { return xpath_eval_expr(expr, node, 0, 0); }
static void eval_avt(XBuf *b, const char *s, XNode *node) {
  if (!s) return;
  for (int i = 0; s[i];) {
    if (s[i] == '{') {
      int j = i + 1;
      while (s[j] && s[j] != '}') j++;
      char *e = xstrdup(s + i + 1, j - i - 1);
      char *v = eval_expr_string(e, node);
      buf_put(b, v);
      i = s[j] == '}' ? j + 1 : j;
    } else buf_putc(b, s[i++]);
  }
}
static char *xsl_attr_avt(XNode *n, const char *name, XNode *src) {
  char *raw = node_attr(n, name);
  XBuf b; buf_init(&b); eval_avt(&b, raw, src); return xdup(buf_str(&b));
}
static int template_pattern_match(XNode *tpl, XNode *node, XNode *doc) {
  char *pat = node_attr(tpl, "match");
  if (!pat || !*pat) return 0;
  int score = template_match_simple(tpl, node, pat, doc);
  return score;
}
static int template_match_simple(XNode *tpl, XNode *node, char *pattern, XNode *doc) {
  (void)tpl; (void)doc;
  /* strip predicates and evaluate them against the node */
  char *pred = strchr(pattern, '[');
  char *base = pattern;
  if (pred) {
    base = xstrdup(pattern, (int)(pred - pattern));
    char *e = pred + 1; int depth = 1; char *q = e;
    while (*q && depth > 0) { if (*q == '[') depth++; else if (*q == ']') depth--; if (depth > 0) q++; }
    char *pexpr = xstrdup(e, (int)(q - e));
    V:
    {
      XVal pv = xpath_eval_expr(pexpr, node, 0, 0);
      if (!xv_bool_value(&pv)) return 0;
      if (*q == ']') {
        char *rest = q + 1;
        char *p2 = strchr(rest, '[');
        if (p2) { /* handle at most two predicates */ }
      }
    }
  }
  const char *b = base;
  if (strncmp(b, "//", 2) == 0) b += 2;
  if (b[0] == '/') b++;
  char *slash = strrchr(b, '/');
  if (slash) b = slash + 1;
  if (streq(b, "*")) return node->type == XN_ELEMENT ? 1 : 0;
  if (streq(b, "node()")) return 1;
  if (streq(b, "text()")) return node->type == XN_TEXT || node->type == XN_CDATA;
  if (streq(b, "@*")) return node->type == XN_ATTR;
  if (b[0] == '@') {
    return node->type == XN_ATTR && streq(node->name, b + 1);
  }
  if (strncmp(b, "comment()", 9) == 0) return node->type == XN_COMMENT;
  if (node->type == XN_ELEMENT) {
    const char *nm = node->local ? node->local : node->name;
    const char *col = strchr(b, ':');
    if (col) {
      if (streq(col + 1, nm)) return 1;
    } else if (!(node->uri && *node->uri) && (streq(b, nm) || streq(b, node->name))) return 1;
  }
  return 0;
}
static void apply_templates_select(XNode *src, const char *sel, XNode *outParent, XNode *curOut, XTransformerState *ts, XNode *doc, XNode *tplRoot) {
  XVal nodes = sel && *sel ? eval_select(sel, src) : xv_nodeset();
  if ((!sel || !*sel) && src) {
    for (int i = 0; i < src->nchild; i++) xv_add(&nodes, src->children[i]);
  }
  if (nodes.type != XV_NODESET) return;
  XNode *matchTpl = NULL; int best = 0;
  for (int i = 0; i < nodes.n; i++) {
    XNode *node = nodes.nodes[i];
    XNode *chosen = NULL; int chosenScore = -1;
    for (int j = 0; j < tplRoot->nchild; j++) {
      XNode *t = tplRoot->children[j];
      if (!is_xsl_node(t, "template")) continue;
      char *pat = node_attr(t, "match");
      if (!pat || !*pat) continue;
      int sc = template_pattern_match(t, node, doc);
      if (sc && sc > chosenScore) { chosen = t; chosenScore = sc; }
    }
    if (chosen) process_template_children(chosen, node, outParent, curOut, ts, doc);
    else if (node->type == XN_TEXT || node->type == XN_CDATA) {
      output_append_text(outParent, node->value ? node->value : "");
    } else if (node->type == XN_ELEMENT) {
      apply_templates_select(node, "", outParent, curOut, ts, doc, tplRoot);
    }
    matchTpl = chosen; best = chosenScore;
  }
  (void)matchTpl; (void)best;
}
static void process_template_children(XNode *tplOrNode, XNode *src, XNode *outParent, XNode *curOut, XTransformerState *ts, XNode *doc) {
  XNode *tplRoot = ts && ts->stylesheet ? first_element(ts->stylesheet) : NULL;
  for (int i = 0; i < tplOrNode->nchild; i++) {
    XNode *c = tplOrNode->children[i];
    if (c->type == XN_TEXT) {
      if (c->value && *c->value) output_append_text(outParent, c->value);
      continue;
    }
    if (c->type == XN_COMMENT || c->type == XN_PI) continue;
    if (c->type != XN_ELEMENT) continue;
    if (is_xsl_node(c, "value-of")) {
      char *sel = node_attr(c, "select");
      XNode *ctx = src;
      XVal v = eval_select(sel, ctx);
      char *s = xv_to_cstr(&v);
      output_append_text(outParent, s);
      continue;
    }
    if (is_xsl_node(c, "text")) {
      for (int j = 0; j < c->nchild; j++) if (c->children[j]->type == XN_TEXT) output_append_text(outParent, c->children[j]->value);
      continue;
    }
    if (is_xsl_node(c, "apply-templates")) {
      char *sel = node_attr(c, "select");
      apply_templates_select(src, sel, outParent, curOut, ts, doc, tplRoot);
      continue;
    }
    if (is_xsl_node(c, "for-each")) {
      char *sel = node_attr(c, "select");
      XVal nodes = eval_select(sel, src);
      if (nodes.type == XV_NODESET) {
        XNode **arr = nodes.nodes; int n = nodes.n;
        /* simple xsl:sort support */
        for (int si = 0; si < c->nchild; si++) {
          XNode *sc = c->children[si];
          if (is_xsl_node(sc, "sort")) {
            char *sexpr = node_attr(sc, "select");
            char *order = node_attr(sc, "order");
            int desc = streq(order, "descending");
            for (int x = 0; x < n; x++) for (int y = x + 1; y < n; y++) {
              char *ka = eval_expr_string(sexpr, arr[x]);
              char *kb = eval_expr_string(sexpr, arr[y]);
              int cmp = strcmp(ka ? ka : "", kb ? kb : "");
              if ((cmp > 0 && !desc) || (cmp < 0 && desc)) { XNode *tmp = arr[x]; arr[x] = arr[y]; arr[y] = tmp; }
            }
          }
        }
        for (int x = 0; x < n; x++) {
          /* find first non-sort child as body */
          for (int j = 0; j < c->nchild; j++) {
            XNode *body = c->children[j];
            if (is_xsl_node(body, "sort")) continue;
            process_template_children(c, arr[x], outParent, curOut, ts, doc);
            (void)body;
            break;
          }
        }
      }
      continue;
    }
    if (is_xsl_node(c, "if")) {
      char *test = node_attr(c, "test");
      if (eval_expr_bool(test, src)) process_template_children(c, src, outParent, curOut, ts, doc);
      continue;
    }
    if (is_xsl_node(c, "choose")) {
      int done = 0;
      for (int j = 0; j < c->nchild; j++) {
        XNode *ch = c->children[j];
        if (is_xsl_node(ch, "when") && !done) {
          char *test = node_attr(ch, "test");
          if (eval_expr_bool(test, src)) { process_template_children(ch, src, outParent, curOut, ts, doc); done = 1; }
        } else if (is_xsl_node(ch, "otherwise") && !done) {
          process_template_children(ch, src, outParent, curOut, ts, doc); done = 1;
        }
      }
      continue;
    }
    if (is_xsl_node(c, "copy") || is_xsl_node(c, "copy-of")) {
      if (is_xsl_node(c, "copy-of")) {
        char *sel = node_attr(c, "select");
        XVal v = eval_select(sel, src);
        if (v.type == XV_NODESET) for (int j = 0; j < v.n; j++) output_append_node(outParent, v.nodes[j], doc, 1);
        continue;
      }
      if (src->type == XN_ELEMENT) {
        XNode *el = xnode_new(XN_ELEMENT); el->name = xdup(src->name); el->prefix = xdup(src->prefix);
        el->local = xdup(src->local); el->uri = xdup(src->uri); el->doc = doc;
        for (int j = 0; j < src->nattr; j++) xnode_set_attr(el, src->attrs[j]->name, src->attrs[j]->value);
        xnode_add_child(outParent, el);
        process_template_children(c, src, el, el, ts, doc);
      } else if (src->type == XN_ATTR) {
        if (curOut && curOut->type == XN_ELEMENT) xnode_set_attr(curOut, src->name, src->value);
      } else if (src->type == XN_TEXT) output_append_text(outParent, src->value);
      continue;
    }
    if (is_xsl_node(c, "attribute")) {
      char *name = xsl_attr_avt(c, "name", src);
      char *sel = node_attr(c, "select");
      char *val = NULL;
      if (sel && *sel) val = eval_expr_string(sel, src);
      else {
        XNode *tmp = xnode_new(XN_FRAGMENT); tmp->name = xdup("#document-fragment"); tmp->doc = doc;
        process_template_children(c, src, tmp, curOut, ts, doc);
        val = xdup(xnode_string_value(tmp));
      }
      if (curOut && curOut->type == XN_ELEMENT) xnode_set_attr(curOut, name, val ? val : "");
      continue;
    }
    if (is_xsl_node(c, "element")) {
      char *name = xsl_attr_avt(c, "name", src);
      char *uri = xsl_attr_avt(c, "namespace", src);
      XNode *el = xnode_new(XN_ELEMENT); set_node_qname(el, uri ? uri : "", name);
      el->doc = doc; xnode_add_child(outParent, el);
      process_template_children(c, src, el, el, ts, doc);
      continue;
    }
    if (is_xsl_node(c, "comment")) {
      XBuf b; buf_init(&b);
      process_template_children(c, src, outParent, curOut, ts, doc);
      XNode *cm = xnode_new(XN_COMMENT); cm->name = xdup("#comment"); cm->value = xdup(buf_str(&b)); cm->doc = doc;
      xnode_add_child(outParent, cm);
      continue;
    }
    if (is_xsl_node(c, "processing-instruction")) {
      char *name = xsl_attr_avt(c, "name", src);
      XNode *pi = xnode_new(XN_PI); pi->name = xdup(name); pi->value = xdup(""); pi->doc = doc;
      xnode_add_child(outParent, pi);
      continue;
    }
    if (is_xsl_node(c, "variable") || is_xsl_node(c, "param") || is_xsl_node(c, "sort")) continue;
    /* literal result element */
    XNode *el = xnode_new(XN_ELEMENT);
    el->name = xdup(c->name); el->prefix = xdup(c->prefix); el->local = xdup(c->local); el->uri = xdup(c->uri); el->doc = doc;
    for (int j = 0; j < c->nattr; j++) {
      XNode *a = c->attrs[j];
      if (streq(a->name, "xmlns") || strncmp(a->name, "xmlns:", 6) == 0) {
        xnode_set_attr(el, a->name, a->value);
        continue;
      }
      XBuf b; buf_init(&b); eval_avt(&b, a->value, src);
      xnode_set_attr(el, a->name, buf_str(&b));
    }
    xnode_add_child(outParent, el);
    process_template_children(c, src, el, el, ts, doc);
  }
}
static XNode *stylesheet_root(XTransformerState *ts);
static void transform_execute(XTransformerState *ts, int64_t srcObj, int64_t resObj) {
  XNode *src = source_to_node(srcObj);
  if (!src) {
    jc_class *k = jc_class_for_name("javax/xml/transform/TransformerException");
    jc_throw_class(k, "null source");
  }
  XNode *doc = src;
  if (!ts || !ts->stylesheet) {
    /* identity transform */
    XNode *tmp = src;
    if (tmp->type != XN_DOCUMENT && tmp->type != XN_FRAGMENT) {
      doc = xnode_new(XN_DOCUMENT); doc->name = xdup("#document"); doc->doc = doc;
      xnode_add_child(doc, xnode_clone(tmp, 1, doc));
    } else doc = tmp;
    xml_write_result_node(resObj, doc, ts);
    return;
  }
  XNode *root = stylesheet_root(ts);
  if (!root) return;
  XNode *out = xnode_new(XN_FRAGMENT); out->name = xdup("#document-fragment"); out->doc = out;
  /* Find matching root template for document node if any. */
  int matched = 0;
  for (int i = 0; i < root->nchild; i++) {
    XNode *t = root->children[i];
    if (!is_xsl_node(t, "template")) continue;
    char *pat = node_attr(t, "match");
    if (streq(pat, "/")) {
      process_template_children(t, src, out, NULL, ts, doc);
      matched = 1; break;
    }
  }
  if (!matched) {
    /* default: apply templates to root children */
    XNode *fakeRoot = xnode_new(XN_ELEMENT); fakeRoot->name = xdup("__root"); fakeRoot->doc = doc;
    apply_templates_select(src, "", out, NULL, ts, doc, root);
    (void)fakeRoot;
  }
  xml_write_result_node(resObj, out, ts);
}


static XNode *stylesheet_root(XTransformerState *ts) {
  if (!ts || !ts->stylesheet) return NULL;
  XNode *n = ts->stylesheet;
  if (n->type == XN_DOCUMENT) return first_element(n);
  if (n->type == XN_ELEMENT && (is_xsl_node(n, "stylesheet") || is_xsl_node(n, "transform"))) return n;
  return first_element(n);
}
static int64_t new_transformer_obj(XNode *stylesheet) {
  jc_class *k = jc_class_for_name("javax/xml/transform/Transformer");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  XTransformerState *ts = (XTransformerState *)GC_MALLOC(sizeof(XTransformerState));
  memset(ts, 0, sizeof *ts);
  ts->stylesheet = stylesheet;
  xsetstate(o, ts);
  ts_scan_output(ts);
  return o;
}
static int64_t make_properties_obj(XTransformerState *ts) {
  jc_class *k = jc_class_for_name("java/util/Properties");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_props_init(o);
  if (ts) for (int i = 0; i < ts->nprops; i++) {
    int64_t v = ts->props[i].val;
    if (v) jc_props_set(o, S(ts->props[i].key), v);
  }
  return o;
}
static int64_t transform_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_tf_factory_newInstance: case XO_tf_factory_newInstance_uri: {
    jc_class *k = jc_class_for_name("javax/xml/transform/TransformerFactory");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    XFormFactory *fs = (XFormFactory *)GC_MALLOC(sizeof(XFormFactory)); memset(fs, 0, sizeof *fs);
    xsetstate(o, fs); return o;
  }
  case XO_tf_factory_setFeature: return 0;
  case XO_tf_factory_getFeature: return 1;
  case XO_tf_factory_setAttribute: return 0;
  case XO_tf_factory_getAttribute: return 0;
  case XO_tf_factory_newTransformer: return new_transformer_obj(NULL);
  case XO_tf_factory_newTransformer_source: {
    XNode *s = source_to_node(a);
    return new_transformer_obj(s);
  }
  case XO_tf_factory_newTemplates: {
    XNode *s = source_to_node(a);
    jc_class *k = jc_class_for_name("javax/xml/transform/Templates");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    XTransformerState *ts = (XTransformerState *)GC_MALLOC(sizeof(XTransformerState)); memset(ts, 0, sizeof *ts);
    ts->stylesheet = s; ts_scan_output(ts); xsetstate(o, ts); return o;
  }
  case XO_tf_factory_setURIResolver: { ((XFormFactory *)xstate(self))->uriResolver = a; return 0; }
  case XO_tf_factory_getURIResolver: return ((XFormFactory *)xstate(self))->uriResolver;
  case XO_tf_factory_setErrorListener: { ((XFormFactory *)xstate(self))->errorListener = a; return 0; }
  case XO_tf_factory_getErrorListener: return ((XFormFactory *)xstate(self))->errorListener;
  case XO_tf_factory_getAssociatedStylesheet: return 0;
  case XO_transformer_transform: transform_execute(ts_of(self), a, b); return 0;
  case XO_transformer_getOutputProperties: return make_properties_obj(ts_of(self));
  case XO_transformer_setOutputProperty: {
    XTransformerState *ts = ts_of(self); char *k = jstr_c(a);
    prop_set(&ts->props, &ts->nprops, &ts->cprops, k, b);
    return 0;
  }
  case XO_transformer_getOutputProperty: {
    XTransformerState *ts = ts_of(self); char *k = jstr_c(a);
    int64_t v = prop_get(ts->props, ts->nprops, k);
    if (!v) {
      if (streq(k, "method")) v = S("xml");
      else if (streq(k, "omit-xml-declaration")) v = S("no");
      else if (streq(k, "encoding")) v = S("UTF-8");
      else if (streq(k, "version")) v = S("1.0");
    }
    return v;
  }
  case XO_transformer_setParameter: {
    XTransformerState *ts = ts_of(self); char *k = jstr_c(a);
    prop_set(&ts->params, &ts->nparams, &ts->cparams, k, b); return 0;
  }
  case XO_transformer_getParameter: {
    XTransformerState *ts = ts_of(self); return prop_get(ts->params, ts->nparams, jstr_c(a));
  }
  case XO_transformer_clearParameters: { XTransformerState *ts = ts_of(self); ts->nparams = 0; return 0; }
  case XO_transformer_reset: { XTransformerState *ts = ts_of(self); ts->nparams = 0; return 0; }
  case XO_transformer_setURIResolver: { ts_of(self)->uriResolver = a; return 0; }
  case XO_transformer_getURIResolver: return ts_of(self)->uriResolver;
  case XO_transformer_setErrorListener: { ts_of(self)->errorListener = a; return 0; }
  case XO_transformer_getErrorListener: return ts_of(self)->errorListener;
  case XO_templates_newTransformer: {
    XTransformerState *src = ts_of(self);
    return new_transformer_obj(src ? src->stylesheet : NULL);
  }
  case XO_templates_getOutputProperties: return make_properties_obj(ts_of(self));
  /* StreamSource */
  case XO_streamsource_init0: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); xsetstate(self,s); return 0; }
  case XO_streamsource_init_sysid: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); s->sys=a; xsetstate(self,s); return 0; }
  case XO_streamsource_init_file: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); s->sys=jc_file_getPath(a); xsetstate(self,s); return 0; }
  case XO_streamsource_init_stream: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); s->stream=a; xsetstate(self,s); return 0; }
  case XO_streamsource_init_reader: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); s->reader=a; xsetstate(self,s); return 0; }
  case XO_streamsource_setSystemId: ss_of(self)->sys=a; return 0;
  case XO_streamsource_getSystemId: return ss_of(self)->sys;
  case XO_streamsource_setInputStream: ss_of(self)->stream=a; return 0;
  case XO_streamsource_getInputStream: return ss_of(self)->stream;
  case XO_streamsource_setReader: ss_of(self)->reader=a; return 0;
  case XO_streamsource_getReader: return ss_of(self)->reader;
  case XO_streamsource_setPublicId: ss_of(self)->pub=a; return 0;
  case XO_streamsource_getPublicId: return ss_of(self)->pub;
  /* StreamResult */
  case XO_streamresult_init0: { XStreamResult *s = (XStreamResult *)GC_MALLOC(sizeof(XStreamResult)); memset(s,0,sizeof *s); xsetstate(self,s); return 0; }
  case XO_streamresult_init_sysid: { XStreamResult *s = (XStreamResult *)GC_MALLOC(sizeof(XStreamResult)); memset(s,0,sizeof *s); s->sys=a; xsetstate(self,s); return 0; }
  case XO_streamresult_init_file: { XStreamResult *s = (XStreamResult *)GC_MALLOC(sizeof(XStreamResult)); memset(s,0,sizeof *s); s->sys=jc_file_getPath(a); xsetstate(self,s); return 0; }
  case XO_streamresult_init_stream: { XStreamResult *s = (XStreamResult *)GC_MALLOC(sizeof(XStreamResult)); memset(s,0,sizeof *s); s->stream=a; xsetstate(self,s); return 0; }
  case XO_streamresult_init_writer: { XStreamResult *s = (XStreamResult *)GC_MALLOC(sizeof(XStreamResult)); memset(s,0,sizeof *s); s->writer=a; xsetstate(self,s); return 0; }
  case XO_streamresult_setSystemId: sr_of(self)->sys=a; return 0;
  case XO_streamresult_getSystemId: return sr_of(self)->sys;
  case XO_streamresult_setOutputStream: sr_of(self)->stream=a; return 0;
  case XO_streamresult_getOutputStream: return sr_of(self)->stream;
  case XO_streamresult_setWriter: sr_of(self)->writer=a; return 0;
  case XO_streamresult_getWriter: return sr_of(self)->writer;
  /* DOMSource */
  case XO_domsource_init0: { XDomSource *s = (XDomSource *)GC_MALLOC(sizeof(XDomSource)); memset(s,0,sizeof *s); xsetstate(self,s); return 0; }
  case XO_domsource_init_node: { XDomSource *s = (XDomSource *)GC_MALLOC(sizeof(XDomSource)); memset(s,0,sizeof *s); s->node=a; xsetstate(self,s); return 0; }
  case XO_domsource_setNode: ds_of(self)->node=a; return 0;
  case XO_domsource_getNode: return ds_of(self)->node;
  case XO_domsource_setSystemId: ds_of(self)->sys=a; return 0;
  case XO_domsource_getSystemId: return ds_of(self)->sys;
  /* DOMResult */
  case XO_domresult_init0: { XDomResult *r = (XDomResult *)GC_MALLOC(sizeof(XDomResult)); memset(r,0,sizeof *r); xsetstate(self,r); return 0; }
  case XO_domresult_init_node: { XDomResult *r = (XDomResult *)GC_MALLOC(sizeof(XDomResult)); memset(r,0,sizeof *r); r->node=a; xsetstate(self,r); return 0; }
  case XO_domresult_init_node_sysid: { XDomResult *r = (XDomResult *)GC_MALLOC(sizeof(XDomResult)); memset(r,0,sizeof *r); r->node=a; r->sys=b; xsetstate(self,r); return 0; }
  case XO_domresult_setNode: dr_of(self)->node=a; return 0;
  case XO_domresult_getNode: return dr_of(self)->node;
  case XO_domresult_setSystemId: dr_of(self)->sys=a; return 0;
  case XO_domresult_getSystemId: return dr_of(self)->sys;
  case XO_domresult_setNextSibling: dr_of(self)->next=a; return 0;
  case XO_domresult_getNextSibling: return dr_of(self)->next;
  /* SAX Source/Result */
  case XO_saxsource_init0: { XSaxSource *s = (XSaxSource *)GC_MALLOC(sizeof(XSaxSource)); memset(s,0,sizeof *s); xsetstate(self,s); return 0; }
  case XO_saxsource_init_inputsource: { XSaxSource *s = (XSaxSource *)GC_MALLOC(sizeof(XSaxSource)); memset(s,0,sizeof *s); s->isrc=a; xsetstate(self,s); return 0; }
  case XO_saxsource_getInputSource: return ((XSaxSource *)xstate(self))->isrc;
  case XO_saxsource_setInputSource: ((XSaxSource *)xstate(self))->isrc=a; return 0;
  case XO_saxsource_setSystemId: ((XSaxSource *)xstate(self))->sys=a; return 0;
  case XO_saxsource_getSystemId: return ((XSaxSource *)xstate(self))->sys;
  case XO_saxresult_init0: { XSaxResult *r = (XSaxResult *)GC_MALLOC(sizeof(XSaxResult)); memset(r,0,sizeof *r); xsetstate(self,r); return 0; }
  case XO_saxresult_init_handler: { XSaxResult *r = (XSaxResult *)GC_MALLOC(sizeof(XSaxResult)); memset(r,0,sizeof *r); r->handler=a; xsetstate(self,r); return 0; }
  case XO_saxresult_setHandler: ((XSaxResult *)xstate(self))->handler=a; return 0;
  case XO_saxresult_getHandler: return ((XSaxResult *)xstate(self))->handler;
  case XO_saxresult_setSystemId: ((XSaxResult *)xstate(self))->sys=a; return 0;
  case XO_saxresult_getSystemId: return ((XSaxResult *)xstate(self))->sys;
  /* StAX Source/Result wrappers */
  case XO_staxsource_init0: { XStaxRW *s = (XStaxRW *)GC_MALLOC(sizeof(XStaxRW)); memset(s,0,sizeof *s); xsetstate(self,s); return 0; }
  case XO_staxsource_init_reader: { XStaxRW *s = (XStaxRW *)GC_MALLOC(sizeof(XStaxRW)); memset(s,0,sizeof *s); s->reader=a; xsetstate(self,s); return 0; }
  case XO_staxsource_getXMLStreamReader: return ((XStaxRW *)xstate(self))->reader;
  case XO_staxsource_getXMLEventReader: return 0;
  case XO_staxresult_init0: { XStaxRW *r = (XStaxRW *)GC_MALLOC(sizeof(XStaxRW)); memset(r,0,sizeof *r); xsetstate(self,r); return 0; }
  case XO_staxresult_init_writer: { XStaxRW *r = (XStaxRW *)GC_MALLOC(sizeof(XStaxRW)); memset(r,0,sizeof *r); r->writer=a; xsetstate(self,r); return 0; }
  case XO_staxresult_getXMLStreamWriter: return ((XStaxRW *)xstate(self))->writer;
  case XO_staxresult_getXMLEventWriter: return 0;
  case XO_streamsource_init_stream_sysid: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); s->stream=a; s->pub=0; s->sys=b; xsetstate(self,s); return 0; }
  case XO_streamsource_init_reader_sysid: { XStreamSource *s = (XStreamSource *)GC_MALLOC(sizeof(XStreamSource)); memset(s,0,sizeof *s); s->reader=a; s->sys=b; xsetstate(self,s); return 0; }
  case XO_streamsource_isEmpty: { XStreamSource *s = ss_of(self); return (!s || (!s->stream && !s->reader && (!s->sys || !*jstr_c(s->sys)))) ? 1 : 0; }
  case XO_domsource_isEmpty: { XDomSource *s = ds_of(self); return (!s || (!s->node && (!s->sys || !*jstr_c(s->sys)))) ? 1 : 0; }
  case XO_domsource_init_node_sysid: { XDomSource *s = (XDomSource *)GC_MALLOC(sizeof(XDomSource)); memset(s,0,sizeof *s); s->node=a; s->sys=b; xsetstate(self,s); return 0; }
  case XO_domresult_init_node_next: { XDomResult *r = (XDomResult *)GC_MALLOC(sizeof(XDomResult)); memset(r,0,sizeof *r); r->node=a; r->next=b; xsetstate(self,r); return 0; }
  case XO_domresult_init_node_next_sysid: { XDomResult *r = (XDomResult *)GC_MALLOC(sizeof(XDomResult)); memset(r,0,sizeof *r); r->node=a; r->next=b; r->sys=c; xsetstate(self,r); return 0; }
  }
  *done = 0; return 0;
}

/* ---------------------------------------------------------- Validation */

typedef struct { XSchema *schema; int64_t errorHandler, resourceResolver; } XValidator;
typedef struct { int64_t errorHandler, resourceResolver; char *language; } XSchemaFactory;

static int xsd_is(XNode *n, const char *local) {
  return n && n->type == XN_ELEMENT && streq(n->local ? n->local : n->name, local);
}
static XNode *xsd_child(XNode *n, const char *local) {
  if (!n) return NULL;
  for (int i = 0; i < n->nchild; i++) if (xsd_is(n->children[i], local)) return n->children[i];
  return NULL;
}
static XNode *xsd_find_top(XNode *schemaRoot, const char *local, const char *name) {
  if (!schemaRoot || !name) return NULL;
  for (int i = 0; i < schemaRoot->nchild; i++) {
    XNode *c = schemaRoot->children[i];
    if (!xsd_is(c, local)) continue;
    char *nm = node_attr(c, "name");
    if (streq(nm, name)) return c;
  }
  return NULL;
}
static void val_error(int64_t eh, int line, int col, const char *msg, int *had) {
  if (had) (*had)++;
  if (eh) {
    jc_class *k = jc_class_for_name("org/xml/sax/SAXParseException");
    int64_t obj = (int64_t)(intptr_t)jc_alloc(k);
    jc_throwable_init(obj, S(msg));
    set_exc_loc(obj, line, col, NULL, NULL);
    void *fn = jc_itab_lookup_opt(jc_class_of(eh), jc_class_for_name("org/xml/sax/ErrorHandler"), "error", "(Lorg/xml/sax/SAXParseException;)V");
    if (fn) { ((void (*)(int64_t, int64_t))fn)(eh, obj); return; }
  }
  throw_parse_exc(line, col, msg);
}
static int simple_re_class(char c, const char *cls, int n) {
  int neg = 0, i = 0;
  if (i < n && cls[i] == '^') { neg = 1; i++; }
  int hit = 0;
  for (; i < n; i++) {
    if (i + 2 < n && cls[i + 1] == '-') {
      if ((unsigned char)c >= (unsigned char)cls[i] && (unsigned char)c <= (unsigned char)cls[i + 2]) hit = 1;
      i += 2;
    } else if (cls[i] == c) hit = 1;
  }
  return neg ? !hit : hit;
}
static int simple_re_atom(const char *pat, int pi, int pn, char ch, int *next) {
  if (pi >= pn) return 0;
  if (pat[pi] == '\\' && pi + 1 < pn) {
    char e = pat[pi + 1]; *next = pi + 2;
    if (e == 'd') return isdigit((unsigned char)ch);
    if (e == 'w') return isalnum((unsigned char)ch) || ch == '_';
    if (e == 's') return isspace((unsigned char)ch);
    return ch == e;
  }
  if (pat[pi] == '[') {
    int j = pi + 1;
    while (j < pn && pat[j] != ']') j++;
    if (j >= pn) return 0;
    *next = j + 1;
    return simple_re_class(ch, pat + pi + 1, j - pi - 1);
  }
  *next = pi + 1;
  if (pat[pi] == '.') return 1;
  return pat[pi] == ch;
}
static int simple_re_match_at(const char *pat, int pi, int pn, const char *s, int si, int sn) {
  while (pi < pn) {
    int next = pi + 1;
    if (pat[pi] == '\\' && pi + 1 < pn) next = pi + 2;
    else if (pat[pi] == '[') {
      int j = pi + 1; while (j < pn && pat[j] != ']') j++;
      if (j >= pn) return 0; next = j + 1;
    }
    if (next < pn && (pat[next] == '*' || pat[next] == '+' || pat[next] == '?' || pat[next] == '{')) {
      int min = 1, max = 1, after = next + 1;
      char q = pat[next];
      if (q == '*') { min = 0; max = sn; }
      else if (q == '+') { min = 1; max = sn; }
      else if (q == '?') { min = 0; max = 1; }
      else {
        int k = next + 1, m = 0, have_m = 0, have_n = 0, n = 0;
        while (k < pn && isdigit((unsigned char)pat[k])) { m = m * 10 + (pat[k++] - '0'); have_m = 1; }
        if (have_m && k < pn && pat[k] == ',') {
          k++;
          while (k < pn && isdigit((unsigned char)pat[k])) { n = n * 10 + (pat[k++] - '0'); have_n = 1; }
        } else { n = m; have_n = 1; }
        if (have_m && k < pn && pat[k] == '}') {
          min = m; max = have_n ? n : sn; after = k + 1;
        } else {
          int dummy = 0;
          if (si < sn && simple_re_atom(pat, pi, pn, s[si], &dummy)) return simple_re_match_at(pat, next, pn, s, si, sn) && 0;
          if (si >= sn || !simple_re_atom(pat, pi, pn, s[si], &dummy)) return 0;
          si++; pi = next; continue;
        }
      }
      int avail = 0;
      while (si + avail < sn) {
        int adv = 0;
        if (!simple_re_atom(pat, pi, pn, s[si + avail], &adv)) break;
        avail++;
        if (avail >= max) break;
      }
      int hi = avail < max ? avail : max;
      for (int k = hi; k >= min; k--) {
        if (simple_re_match_at(pat, after, pn, s, si + k, sn)) return 1;
      }
      return 0;
    }
    if (si >= sn) return 0;
    int adv = 0;
    if (!simple_re_atom(pat, pi, pn, s[si], &adv)) return 0;
    si++; pi = next;
  }
  return si == sn;
}
static int simple_regex_match(const char *pat, const char *s) {
  if (!pat) return 1;
  int pn = (int)strlen(pat), sn = (int)strlen(s);
  int anchor_start = pn > 0 && pat[0] == '^';
  int anchor_end = pn > 0 && pat[pn - 1] == '$';
  if (anchor_start) { pat++; pn--; }
  if (anchor_end) pn--;
  if (anchor_start) {
    if (!simple_re_match_at(pat, 0, pn, s, 0, sn)) return 0;
    return 1;
  }
  for (int i = 0; i <= sn; i++) if (simple_re_match_at(pat, 0, pn, s, i, sn)) return 1;
  return 0;
}
static int xsd_numeric_ok(const char *s, int integer) {
  if (!s || !*s) return 0;
  if (*s == '+' || *s == '-') s++;
  if (!*s) return 0;
  int digits = 0, dots = 0;
  for (; *s; s++) {
    if (isdigit((unsigned char)*s)) digits++;
    else if (*s == '.' && !integer) dots++;
    else return 0;
  }
  return digits > 0 && dots <= 1;
}
static int xsd_validate_simple_value(const char *val, XNode *typeDecl, char **errmsg) {
  const char *base = NULL;
  XNode *restr = NULL;
  if (typeDecl) {
    char *tname = node_attr(typeDecl, "base");
    if (tname && *tname) base = tname;
    if (!base) {
      const char *ln = typeDecl->local ? typeDecl->local : typeDecl->name;
      if (ln && (streq(ln, "string") || streq(ln, "int") || streq(ln, "integer") || streq(ln, "boolean") ||
                 streq(ln, "decimal") || streq(ln, "double") || streq(ln, "float") || streq(ln, "date") ||
                 streq(ln, "long") || streq(ln, "short"))) base = ln;
    }
    if (!base) {
      XNode *st = xsd_child(typeDecl, "simpleType");
      if (st) {
        restr = xsd_child(st, "restriction");
        if (restr) {
          char *b = node_attr(restr, "base");
          if (b && *b) base = b;
        }
      }
    }
    if (!base) { restr = xsd_child(typeDecl, "restriction"); if (restr) { char *b = node_attr(restr, "base"); if (b && *b) base = b; } }
  }
  if (base) {
    const char *colon = strchr(base, ':');
    if (colon) base = colon + 1;
    if (streq(base, "int") || streq(base, "integer") || streq(base, "long") || streq(base, "short")) {
      if (!xsd_numeric_ok(val, 1)) { *errmsg = xdup("value is not a valid integer"); return 0; }
    } else if (streq(base, "decimal") || streq(base, "double") || streq(base, "float")) {
      if (!xsd_numeric_ok(val, 0)) { *errmsg = xdup("value is not a valid decimal"); return 0; }
    } else if (streq(base, "boolean")) {
      if (!(streq(val, "true") || streq(val, "false") || streq(val, "1") || streq(val, "0"))) { *errmsg = xdup("value is not a valid boolean"); return 0; }
    } else if (streq(base, "date")) {
      if (strlen(val) < 10 || val[4] != '-' || val[7] != '-') { *errmsg = xdup("value is not a valid date"); return 0; }
    }
  }
  if (restr) {
    int has_enum = 0, enum_ok = 0;
    for (int i = 0; i < restr->nchild; i++) {
      XNode *f = restr->children[i];
      if (!f || f->type != XN_ELEMENT) continue;
      const char *ln = f->local ? f->local : f->name;
      if (streq(ln, "pattern")) {
        char *p = node_attr(f, "value");
        if (p && *p && !simple_regex_match(p, val)) { *errmsg = xdup("value does not match pattern"); return 0; }
      } else if (streq(ln, "enumeration")) {
        has_enum = 1;
        char *want = node_attr(f, "value");
        if (streq(want, val)) enum_ok = 1;
      } else if (streq(ln, "minInclusive") || streq(ln, "maxInclusive") || streq(ln, "minLength") || streq(ln, "maxLength")) {
        char *v = node_attr(f, "value");
        double num = atof(val), bound = atof(v);
        if (streq(ln, "minInclusive") && num < bound) { *errmsg = xdup("value below minInclusive"); return 0; }
        if (streq(ln, "maxInclusive") && num > bound) { *errmsg = xdup("value above maxInclusive"); return 0; }
        int len = (int)strlen(val);
        if (streq(ln, "minLength") && len < (int)bound) { *errmsg = xdup("value below minLength"); return 0; }
        if (streq(ln, "maxLength") && len > (int)bound) { *errmsg = xdup("value above maxLength"); return 0; }
      }
    }
    if (has_enum && !enum_ok) { *errmsg = xdup("value is not in enumeration"); return 0; }
  }
  return 1;
}
static XNode *xsd_element_decl(XSchema *schema, XNode *decl);
static int xsd_validate_element(XSchema *schema, XNode *el, XNode *decl, char **errmsg);
static XNode *xsd_type_of(XSchema *schema, XNode *decl, XNode **inlineType) {
  *inlineType = NULL;
  if (!decl) return NULL;
  char *typeName = node_attr(decl, "type");
  if (typeName && *typeName) {
    const char *colon = strchr(typeName, ':');
    const char *base = colon ? colon + 1 : typeName;
    if (streq(base, "string") || streq(base, "int") || streq(base, "integer") || streq(base, "boolean") ||
        streq(base, "decimal") || streq(base, "double") || streq(base, "float") || streq(base, "date")) {
      XNode *fake = xnode_new(XN_ELEMENT); fake->name = xdup(base); fake->local = xdup(base);
      fake->doc = schema->doc; *inlineType = fake; return NULL;
    }
    XNode *ct = xsd_find_top(schema->root, "complexType", base);
    if (ct) return ct;
    XNode *st = xsd_find_top(schema->root, "simpleType", base);
    if (st) { *inlineType = st; return NULL; }
  }
  XNode *ct = xsd_child(decl, "complexType");
  if (ct) return ct;
  XNode *st = xsd_child(decl, "simpleType");
  if (st) *inlineType = st;
  return NULL;
}
static XNode *xsd_element_for_child(XSchema *schema, XNode *particle, char **out_name) {
  XNode *decl = particle;
  if (!decl) return NULL;
  char *ref = node_attr(decl, "ref");
  if (ref && *ref) {
    const char *colon = strchr(ref, ':');
    const char *base = colon ? colon + 1 : ref;
    decl = xsd_find_top(schema->root, "element", base);
  }
  char *name = node_attr(decl, "name");
  if (out_name) *out_name = name;
  return decl;
}
static void xsd_validate_attributes(XSchema *schema, XNode *el, XNode *ct, char **errmsg, int *failed) {
  XNode *attrGroup = NULL;
  if (ct) {
    XNode *sc = xsd_child(ct, "simpleContent");
    if (sc) {
      attrGroup = xsd_child(sc, "extension");
      if (!attrGroup) attrGroup = xsd_child(sc, "restriction");
    }
    if (!attrGroup) {
      XNode *cc = xsd_child(ct, "complexContent");
      if (cc) {
        attrGroup = xsd_child(cc, "extension");
        if (!attrGroup) attrGroup = xsd_child(cc, "restriction");
      }
    }
    if (!attrGroup) attrGroup = ct;
  }
  int anyAttr = 0;
  if (attrGroup) for (int i = 0; i < attrGroup->nchild; i++) if (xsd_is(attrGroup->children[i], "anyAttribute")) anyAttr = 1;
  /* collect declared attributes */
  for (int ai = 0; ai < el->nattr; ai++) {
    XNode *at = el->attrs[ai];
    if (streq(at->name, "xmlns") || strncmp(at->name, "xmlns:", 6) == 0) continue;
    if (strncmp(at->name, "xsi:", 4) == 0) continue;
    if (streq(at->name, "schemaLocation") || streq(at->name, "noNamespaceSchemaLocation")) continue;
    XNode *ad = NULL;
    if (attrGroup) for (int i = 0; i < attrGroup->nchild; i++) {
      XNode *c = attrGroup->children[i];
      if (!xsd_is(c, "attribute")) continue;
      char *nm = node_attr(c, "name");
      if (streq(nm, at->name)) { ad = c; break; }
    }
    if (!ad) {
      if (!anyAttr) { *errmsg = xdup("attribute not allowed"); *failed = 1; return; }
      continue;
    }
    char *typeName = node_attr(ad, "type");
    XNode *fake = NULL;
    if (typeName && *typeName) {
      const char *colon = strchr(typeName, ':');
      const char *base = colon ? colon + 1 : typeName;
      fake = xnode_new(XN_ELEMENT); fake->name = xdup(base); fake->local = xdup(base);
    }
    if (!xsd_validate_simple_value(at->value ? at->value : "", fake, errmsg)) { *failed = 1; return; }
  }
  if (attrGroup) for (int i = 0; i < attrGroup->nchild; i++) {
    XNode *c = attrGroup->children[i];
    if (!xsd_is(c, "attribute")) continue;
    char *use = node_attr(c, "use");
    if (!streq(use, "required")) continue;
    char *nm = node_attr(c, "name");
    if (!xnode_attr(el, nm)) { *errmsg = xdup("missing required attribute"); *failed = 1; return; }
  }
}
static void xsd_validate_group(XSchema *schema, XNode *el, XNode *group, char **errmsg, int *failed) {
  const char *gname = group->local ? group->local : group->name;
  if (streq(gname, "choice")) {
    for (int i = 0; i < el->nchild; i++) {
      XNode *ch = el->children[i];
      if (ch->type != XN_ELEMENT) continue;
      int found = 0;
      for (int j = 0; j < group->nchild; j++) {
        XNode *part = group->children[j];
        if (!part || part->type != XN_ELEMENT) continue;
        if (xsd_is(part, "element")) {
          char *nm = NULL; XNode *decl = xsd_element_for_child(schema, part, &nm);
          if (nm && (streq(nm, ch->local ? ch->local : ch->name) || streq(nm, ch->name))) {
            if (!xsd_validate_element(schema, ch, decl, errmsg)) { *failed = 1; return; }
            found = 1; break;
          }
        }
      }
      if (!found) { *errmsg = xdup("element not allowed in choice"); *failed = 1; return; }
    }
    return;
  }
  /* sequence/all: consume particles in order for sequence */
  int ci = 0;
  for (int j = 0; j < group->nchild; j++) {
    XNode *part = group->children[j];
    if (!part || part->type != XN_ELEMENT) continue;
    if (xsd_is(part, "sequence") || xsd_is(part, "choice") || xsd_is(part, "all")) {
      xsd_validate_group(schema, el, part, errmsg, failed);
      if (*failed) return;
      continue;
    }
    if (!xsd_is(part, "element")) continue;
    char *minS = node_attr(part, "minOccurs");
    char *maxS = node_attr(part, "maxOccurs");
    int min = minS && *minS ? atoi(minS) : 1;
    int max = (maxS && *maxS && !streq(maxS, "unbounded")) ? atoi(maxS) : 1000000;
    char *nm = NULL; XNode *decl = xsd_element_for_child(schema, part, &nm);
    int count = 0;
    /* sequence: consume matching children from current position */
    while (ci < el->nchild && count < max) {
      XNode *ch = el->children[ci];
      if (ch->type != XN_ELEMENT) { ci++; continue; }
      const char *cl = ch->local ? ch->local : ch->name;
      if (!(nm && (streq(nm, cl) || streq(nm, ch->name)))) break;
      if (!xsd_validate_element(schema, ch, decl, errmsg)) { *failed = 1; return; }
      ci++; count++;
    }
    if (count < min) { *errmsg = xdup("missing required element"); *failed = 1; return; }
  }
  while (ci < el->nchild) {
    XNode *ch = el->children[ci++];
    if (ch->type == XN_ELEMENT) { *errmsg = xdup("unexpected element"); *failed = 1; return; }
  }
}
static int xsd_validate_element(XSchema *schema, XNode *el, XNode *decl, char **errmsg) {
  if (!el || el->type != XN_ELEMENT) return 1;
  if (!decl) {
    const char *nm = el->local ? el->local : el->name;
    decl = xsd_find_top(schema->root, "element", nm);
    if (!decl) { *errmsg = xdup("cannot find element declaration"); return 0; }
  }
  char *ref = node_attr(decl, "ref");
  if (ref && *ref) {
    const char *colon = strchr(ref, ':');
    const char *base = colon ? colon + 1 : ref;
    decl = xsd_find_top(schema->root, "element", base);
    if (!decl) { *errmsg = xdup("cannot find referenced element declaration"); return 0; }
  }
  XNode *inlineType = NULL;
  XNode *ct = xsd_type_of(schema, decl, &inlineType);
  int failed = 0;
  if (!inlineType && !ct) {
    /* no type means any content; still check children declarations if any */
  } else if (!inlineType && ct) {
    xsd_validate_attributes(schema, el, ct, errmsg, &failed);
    if (failed) return 0;
    XNode *sc = xsd_child(ct, "simpleContent");
    if (sc) {
      XNode *ext = xsd_child(sc, "extension");
      if (!ext) ext = xsd_child(sc, "restriction");
      char *base = node_attr(ext, "base");
      if (base && *base) {
        const char *colon = strchr(base, ':');
        const char *bn = colon ? colon + 1 : base;
        XNode *fake = xnode_new(XN_ELEMENT); fake->name = xdup(bn); fake->local = xdup(bn);
        for (int i = 0; i < el->nchild; i++) if (el->children[i]->type == XN_ELEMENT) { *errmsg = xdup("element not allowed in simple content"); return 0; }
        if (!xsd_validate_simple_value(xnode_string_value(el), fake, errmsg)) return 0;
      }
      return 1;
    }
    XNode *group = xsd_child(ct, "sequence");
    if (!group) group = xsd_child(ct, "all");
    if (!group) group = xsd_child(ct, "choice");
    if (group) {
      xsd_validate_group(schema, el, group, errmsg, &failed);
      if (failed) return 0;
    } else {
      for (int i = 0; i < el->nchild; i++) if (el->children[i]->type == XN_ELEMENT) { *errmsg = xdup("unexpected element"); return 0; }
    }
  } else if (inlineType) {
    for (int i = 0; i < el->nchild; i++) if (el->children[i]->type == XN_ELEMENT) {
      if (!inlineType->parent && inlineType->type == XN_ELEMENT && streq(inlineType->name, "restriction")) {
        /* simple type: no child elements */
      }
      *errmsg = xdup("element not allowed in simple type"); return 0;
    }
    if (!xsd_validate_simple_value(xnode_string_value(el), inlineType, errmsg)) return 0;
  }
  return 1;
}
static void validate_doc_with_schema(XSchema *schema, XNode *doc, int64_t eh) {
  if (!schema || !schema->root || !doc) return;
  XNode *rootEl = first_element(doc);
  if (!rootEl) throw_parse_exc(1, 1, "no root element");
  char *errmsg = NULL;
  int ok = xsd_validate_element(schema, rootEl, NULL, &errmsg);
  if (!ok) val_error(eh, rootEl->line, rootEl->col, errmsg ? errmsg : "schema validation error", NULL);
}
static int64_t schema_from_source(int64_t srcObj, XSchemaFactory *fs) {
  XNode *doc = source_to_node(srcObj);
  if (!doc) {
    jc_class *k = jc_class_for_name("org/xml/sax/SAXException");
    jc_throw_class(k, "invalid schema source");
  }
  XSchema *sc = (XSchema *)GC_MALLOC(sizeof(XSchema));
  sc->doc = doc; sc->root = first_element(doc);
  jc_class *k = jc_class_for_name("javax/xml/validation/Schema");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  xsetstate(o, sc); (void)fs; return o;
}
static int64_t new_validator_obj(int64_t schemaObj, int64_t schemaFactoryObj) {
  jc_class *k = jc_class_for_name("javax/xml/validation/Validator");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  XValidator *v = (XValidator *)GC_MALLOC(sizeof(XValidator)); memset(v, 0, sizeof *v);
  if (schemaObj) v->schema = (XSchema *)xstate(schemaObj);
  if (schemaFactoryObj) {
    XSchemaFactory *fs = (XSchemaFactory *)xstate(schemaFactoryObj);
    if (fs) { v->errorHandler = fs->errorHandler; v->resourceResolver = fs->resourceResolver; }
  }
  xsetstate(o, v); return o;
}

static int64_t validation_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_sf_factory_newInstance_lang: {
    jc_class *k = jc_class_for_name("javax/xml/validation/SchemaFactory");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k);
    XSchemaFactory *fs = (XSchemaFactory *)GC_MALLOC(sizeof(XSchemaFactory)); memset(fs, 0, sizeof *fs);
    fs->language = xdup(a ? jstr_c(a) : "http://www.w3.org/2001/XMLSchema");
    xsetstate(o, fs); return o;
  }
  case XO_sf_factory_newSchema: {
    XSchema *sc = (XSchema *)GC_MALLOC(sizeof(XSchema)); memset(sc, 0, sizeof *sc);
    jc_class *k = jc_class_for_name("javax/xml/validation/Schema");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, sc); return o;
  }
  case XO_sf_factory_newSchema_source: return schema_from_source(a, (XSchemaFactory *)xstate(self));
  case XO_sf_factory_newSchema_sources: {
    if (!a) return schema_from_source(0, (XSchemaFactory *)xstate(self));
    jc_array *arr = (jc_array *)(intptr_t)a;
    if (arr->length <= 0) {
      XSchema *sc = (XSchema *)GC_MALLOC(sizeof(XSchema)); memset(sc, 0, sizeof *sc);
      jc_class *k = jc_class_for_name("javax/xml/validation/Schema");
      int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, sc); return o;
    }
    int64_t first = ((int64_t *)arr->data)[0];
    return schema_from_source(first, (XSchemaFactory *)xstate(self));
  }
  case XO_sf_factory_newSchema_file: {
    const char *p = jstr_c(jc_file_getPath(a));
    char *data = NULL; int len = 0; read_file_all(p, &data, &len);
    char *emsg = NULL; int el = 0, ec = 0;
    XNode *doc = xml_parse(data, len, 1, 1, &el, &ec, &emsg);
    if (!doc) throw_parse_exc(el, ec, emsg ? emsg : "schema parse error");
    XSchema *sc = (XSchema *)GC_MALLOC(sizeof(XSchema)); sc->doc = doc; sc->root = first_element(doc);
    jc_class *k = jc_class_for_name("javax/xml/validation/Schema");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, sc); return o;
  }
  case XO_sf_factory_newSchema_url: {
    XSchema *sc = (XSchema *)GC_MALLOC(sizeof(XSchema)); memset(sc, 0, sizeof *sc);
    jc_class *k = jc_class_for_name("javax/xml/validation/Schema");
    int64_t o = (int64_t)(intptr_t)jc_alloc(k); xsetstate(o, sc); return o;
  }
  case XO_sf_factory_setErrorHandler: ((XSchemaFactory *)xstate(self))->errorHandler = a; return 0;
  case XO_sf_factory_getErrorHandler: return ((XSchemaFactory *)xstate(self))->errorHandler;
  case XO_sf_factory_setResourceResolver: ((XSchemaFactory *)xstate(self))->resourceResolver = a; return 0;
  case XO_sf_factory_getResourceResolver: return ((XSchemaFactory *)xstate(self))->resourceResolver;
  case XO_sf_factory_setFeature: return 0;
  case XO_sf_factory_getFeature: return 1;
  case XO_sf_factory_setProperty: return 0;
  case XO_sf_factory_getProperty: return 0;
  case XO_sf_factory_isSchemaLanguageSupported: {
    char *lang = jstr_c(a);
    return (lang && (strstr(lang, "XMLSchema") || strstr(lang, "xmlschema") || streq(lang, "http://www.w3.org/2001/XMLSchema"))) ? 1 : 0;
  }
  case XO_schema_newValidator: return new_validator_obj(self, 0);
  case XO_schema_newValidatorHandler: return 0;
  case XO_validator_validate_source:
  case XO_validator_validate_source_result: {
    XValidator *v = (XValidator *)xstate(self);
    XNode *doc = source_to_node(a);
    validate_doc_with_schema(v ? v->schema : NULL, doc, v ? v->errorHandler : 0);
    if (op == XO_validator_validate_source_result && b) {
      XNode *out = doc;
      if (out && out->type != XN_DOCUMENT && out->type != XN_FRAGMENT) {
        XNode *d = xnode_new(XN_DOCUMENT); d->name = xdup("#document"); d->doc = d;
        xnode_add_child(d, xnode_clone(out, 1, d)); out = d;
      }
      xml_write_result_node(b, out, NULL);
    }
    return 0;
  }
  case XO_validator_reset: return 0;
  case XO_validator_setErrorHandler: ((XValidator *)xstate(self))->errorHandler = a; return 0;
  case XO_validator_getErrorHandler: return ((XValidator *)xstate(self))->errorHandler;
  case XO_validator_setResourceResolver: ((XValidator *)xstate(self))->resourceResolver = a; return 0;
  case XO_validator_getResourceResolver: return ((XValidator *)xstate(self))->resourceResolver;
  case XO_validator_setFeature: return 0;
  case XO_validator_getFeature: return 1;
  case XO_validator_setProperty: return 0;
  case XO_validator_getProperty: return 0;
  case XO_validator_getTypeInfoProvider: return 0;
  }
  *done = 0; return 0;
}

/* -------------------------------------------------------- XML Signature */

typedef struct {
  uint32_t h[5]; uint64_t len; uint8_t buf[64]; int blen;
} XSha1;
typedef struct {
  uint32_t h[8]; uint64_t len; uint8_t buf[64]; int blen;
} XSha256;
static uint32_t rol32(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static void sha1_block(XSha1 *c, const uint8_t *p) {
  uint32_t w[80];
  for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) | ((uint32_t)p[i*4+2] << 8) | p[i*4+3];
  for (int i = 16; i < 80; i++) w[i] = rol32(w[i-3] ^ w[i-8] ^ w[i-14] ^ w[i-16], 1);
  uint32_t a = c->h[0], b = c->h[1], cc = c->h[2], d = c->h[3], e = c->h[4];
  for (int i = 0; i < 80; i++) {
    uint32_t f, k;
    if (i < 20) { f = (b & cc) | ((~b) & d); k = 0x5A827999; }
    else if (i < 40) { f = b ^ cc ^ d; k = 0x6ED9EBA1; }
    else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8F1BBCDC; }
    else { f = b ^ cc ^ d; k = 0xCA62C1D6; }
    uint32_t t = rol32(a, 5) + f + e + k + w[i];
    e = d; d = cc; cc = rol32(b, 30); b = a; a = t;
  }
  c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}
static void sha1_init(XSha1 *c) {
  c->h[0]=0x67452301; c->h[1]=0xEFCDAB89; c->h[2]=0x98BADCFE; c->h[3]=0x10325476; c->h[4]=0xC3D2E1F0;
  c->len = 0; c->blen = 0;
}
static void sha1_update(XSha1 *c, const uint8_t *p, size_t n) {
  c->len += n;
  while (n > 0) {
    size_t take = (size_t)(64 - c->blen); if (take > n) take = n;
    memcpy(c->buf + c->blen, p, take); c->blen += (int)take; p += take; n -= take;
    if (c->blen == 64) { sha1_block(c, c->buf); c->blen = 0; }
  }
}
static void sha1_final(XSha1 *c, uint8_t out[20]) {
  uint64_t bits = c->len * 8;
  uint8_t pad = 0x80; sha1_update(c, &pad, 1);
  uint8_t zero = 0; while (c->blen != 56) sha1_update(c, &zero, 1);
  uint8_t lenb[8]; for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)(bits >> (56 - i*8));
  sha1_update(c, lenb, 8);
  for (int i = 0; i < 5; i++) { out[i*4] = (uint8_t)(c->h[i] >> 24); out[i*4+1] = (uint8_t)(c->h[i] >> 16); out[i*4+2] = (uint8_t)(c->h[i] >> 8); out[i*4+3] = (uint8_t)c->h[i]; }
}
static const uint32_t sha256_k[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static void sha256_block(XSha256 *c, const uint8_t *p) {
  uint32_t w[64];
  for (int i = 0; i < 16; i++) w[i] = ((uint32_t)p[i*4] << 24) | ((uint32_t)p[i*4+1] << 16) | ((uint32_t)p[i*4+2] << 8) | p[i*4+3];
  for (int i = 16; i < 64; i++) {
    uint32_t s0 = rol32(w[i-15],25) ^ rol32(w[i-15],14) ^ (w[i-15] >> 3);
    uint32_t s1 = rol32(w[i-2],15) ^ rol32(w[i-2],13) ^ (w[i-2] >> 10);
    w[i] = w[i-16] + s0 + w[i-7] + s1;
  }
  uint32_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7];
  for (int i = 0; i < 64; i++) {
    uint32_t S1 = rol32(e,26) ^ rol32(e,21) ^ rol32(e,7);
    uint32_t ch = (e & f) ^ ((~e) & g);
    uint32_t t1 = h + S1 + ch + sha256_k[i] + w[i];
    uint32_t S0 = rol32(a,30) ^ rol32(a,19) ^ rol32(a,10);
    uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
    uint32_t t2 = S0 + maj;
    h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
  }
  c->h[0]+=a; c->h[1]+=b; c->h[2]+=cc; c->h[3]+=d; c->h[4]+=e; c->h[5]+=f; c->h[6]+=g; c->h[7]+=h;
}
static void sha256_init(XSha256 *c) {
  c->h[0]=0x6a09e667; c->h[1]=0xbb67ae85; c->h[2]=0x3c6ef372; c->h[3]=0xa54ff53a;
  c->h[4]=0x510e527f; c->h[5]=0x9b05688c; c->h[6]=0x1f83d9ab; c->h[7]=0x5be0cd19;
  c->len = 0; c->blen = 0;
}
static void sha256_update(XSha256 *c, const uint8_t *p, size_t n) {
  c->len += n;
  while (n > 0) {
    size_t take = (size_t)(64 - c->blen); if (take > n) take = n;
    memcpy(c->buf + c->blen, p, take); c->blen += (int)take; p += take; n -= take;
    if (c->blen == 64) { sha256_block(c, c->buf); c->blen = 0; }
  }
}
static void sha256_final(XSha256 *c, uint8_t out[32]) {
  uint64_t bits = c->len * 8;
  uint8_t pad = 0x80; sha256_update(c, &pad, 1);
  uint8_t zero = 0; while (c->blen != 56) sha256_update(c, &zero, 1);
  uint8_t lenb[8]; for (int i = 0; i < 8; i++) lenb[i] = (uint8_t)(bits >> (56 - i*8));
  sha256_update(c, lenb, 8);
  for (int i = 0; i < 8; i++) { out[i*4] = (uint8_t)(c->h[i] >> 24); out[i*4+1] = (uint8_t)(c->h[i] >> 16); out[i*4+2] = (uint8_t)(c->h[i] >> 8); out[i*4+3] = (uint8_t)c->h[i]; }
}
static int crypto_hash_alg(const char *alg, const unsigned char *data, int n, unsigned char *out) {
  if (alg && strstr(alg, "sha1")) { XSha1 c; sha1_init(&c); sha1_update(&c, data, (size_t)n); sha1_final(&c, out); return 20; }
  XSha256 c; sha256_init(&c); sha256_update(&c, data, (size_t)n); sha256_final(&c, out); return 32;
}
static int crypto_hmac_alg(const char *alg, const unsigned char *key, int keylen, const unsigned char *data, int n, unsigned char *out) {
  int sha1 = alg && strstr(alg, "sha1");
  int hlen = sha1 ? 20 : 32;
  unsigned char k[64]; memset(k, 0, sizeof k);
  if (keylen > 64) crypto_hash_alg(alg, key, keylen, k); else if (keylen > 0) memcpy(k, key, (size_t)keylen);
  unsigned char ibuf[64], obuf[64];
  for (int i = 0; i < 64; i++) { ibuf[i] = k[i] ^ 0x36; obuf[i] = k[i] ^ 0x5c; }
  unsigned char *tmp = (unsigned char *)GC_MALLOC((size_t)hlen + 64 + (size_t)n);
  unsigned char inner[64];
  unsigned char keypad[64]; memcpy(keypad, ibuf, 64);
  /* inner hash = H(k^ipad || data) */
  unsigned char *innerbuf = (unsigned char *)GC_MALLOC((size_t)n + 64);
  memcpy(innerbuf, keypad, 64); if (n > 0) memcpy(innerbuf + 64, data, (size_t)n);
  unsigned char innerhash[64];
  int ih = crypto_hash_alg(alg, innerbuf, n + 64, innerhash);
  memcpy(tmp, obuf, 64); memcpy(tmp + 64, innerhash, (size_t)ih);
  int oh = crypto_hash_alg(alg, tmp, 64 + ih, out);
  (void)hlen; (void)inner; return oh;
}
static char *b64_encode(const unsigned char *d, int n) {
  const char *tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  XBuf b; buf_init(&b);
  for (int i = 0; i < n; i += 3) {
    int v = (int)d[i] << 16;
    if (i + 1 < n) v |= (int)d[i+1] << 8;
    if (i + 2 < n) v |= d[i+2];
    buf_putc(&b, tbl[(v >> 18) & 63]); buf_putc(&b, tbl[(v >> 12) & 63]);
    buf_putc(&b, i + 1 < n ? tbl[(v >> 6) & 63] : '=');
    buf_putc(&b, i + 2 < n ? tbl[v & 63] : '=');
  }
  return xdup(buf_str(&b));
}
static int b64_val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}
static unsigned char *b64_decode(const char *s, int *outlen) {
  if (!s) { *outlen = 0; return NULL; }
  int n = (int)strlen(s), cap = n * 3 / 4 + 4;
  unsigned char *out = (unsigned char *)GC_MALLOC((size_t)cap);
  int len = 0, acc = 0, bits = 0;
  for (int i = 0; i < n; i++) {
    char c = s[i];
    if (c == '=') break;
    int v = b64_val(c); if (v < 0) continue;
    acc = (acc << 6) | v; bits += 6;
    if (bits >= 8) { bits -= 8; out[len++] = (unsigned char)((acc >> bits) & 0xFF); }
  }
  *outlen = len; return out;
}
static int64_t new_byte_array(const unsigned char *d, int n) {
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[B"), n, 1);
  if (n > 0 && d) memcpy(a->data, d, (size_t)n);
  return (int64_t)(intptr_t)a;
}
static unsigned char *byte_array_data(int64_t obj, int *len) {
  if (!obj) { *len = 0; return NULL; }
  jc_array *a = (jc_array *)(intptr_t)obj;
  *len = a->length;
  unsigned char *d = (unsigned char *)GC_MALLOC((size_t)a->length + 1);
  if (a->length) memcpy(d, a->data, (size_t)a->length);
  return d;
}

typedef struct { char *alg; } XAlg;
typedef struct { char *uri, *type, *id; int64_t digest_method, transforms; unsigned char *digest; int dlen; } XRefState;
typedef struct { int64_t c14n, sig_method, refs; char *id; } XSignedInfoState;
typedef struct { int64_t content; char *id; } XKeyInfoState;
typedef struct { char *name; } XKeyNameState;
typedef struct { unsigned char *val; int len; char *id; } XSigValueState;
typedef struct { int64_t signed_info, key_info, sig_value, objects; char *id; XNode *node; } XSigState;
typedef struct { unsigned char *data; int len; char *alg; } XSecretKey;
typedef struct { int64_t key; XNode *node, *sibling; } XCryptoContext;

static int64_t alloc_state_obj(const char *cls, void *st) {
  jc_class *k = jc_class_for_name(cls);
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  xsetstate(o, st); return o;
}
static int64_t new_arraylist_x(void) {
  jc_class *k = jc_class_for_name("java/util/ArrayList");
  int64_t o = (int64_t)(intptr_t)jc_alloc(k);
  jc_list_init(o); return o;
}
static void list_add_x(int64_t list, int64_t item) {
  if (!list) return;
  jc_list_add(list, item);
}
static int list_count_x(int64_t list) {
  if (!list) return 0;
  jc_class *k = jc_class_of(list);
  if (k && jc_instanceof(list, jc_class_for_name("java/util/List"))) return jc_list_size(list);
  return 0;
}
static int64_t list_get_x(int64_t list, int idx) {
  if (!list || idx < 0 || idx >= list_count_x(list)) return 0;
  return jc_list_get(list, idx);
}
static int key_encoded_bytes(int64_t keyObj, unsigned char **out, int *len) {
  if (!keyObj) { *out = NULL; *len = 0; return 0; }
  jc_class *k = jc_class_of(keyObj);
  if (k && strcmp(k->name, "javax/crypto/spec/SecretKeySpec") == 0) {
    JcKey *sk = jc_key_state(keyObj);
    if (sk && sk->kind == JC_KEY_SECRET) {
      unsigned char *d = (unsigned char *)GC_MALLOC(sk->secret_len + 1);
      if (sk->secret_len) memcpy(d, sk->secret, sk->secret_len);
      *out = d; *len = (int)sk->secret_len; return 1;
    }
  }
  void *fn = jc_itab_lookup_opt(k, jc_class_for_name("java/security/Key"), "getEncoded", "()[B");
  if (!fn) return 0;
  int64_t arr = ((int64_t (*)(int64_t))fn)(keyObj);
  *out = byte_array_data(arr, len);
  return 1;
}
static XNode *mk_xml_el(XNode *doc, const char *local) {
  XNode *n = xnode_new(XN_ELEMENT);
  n->name = xdup(local); n->local = xdup(local);
  n->uri = xdup("http://www.w3.org/2000/09/xmldsig#"); n->doc = doc;
  return n;
}
static XNode *mk_xml_text(XNode *doc, const char *s) {
  XNode *n = xnode_new(XN_TEXT); n->name = xdup("#text"); n->value = xdup(s ? s : ""); n->doc = doc; return n;
}
static XNode *xml_child_local(XNode *n, const char *local) {
  if (!n) return NULL;
  for (int i = 0; i < n->nchild; i++) {
    XNode *c = n->children[i];
    if (c->type == XN_ELEMENT && streq(c->local ? c->local : c->name, local)) return c;
  }
  return NULL;
}
static void serialize_c14n_ex2(XBuf *b, XNode *n, XNode *exclude, const char *parent_ns) {
  if (!n || n == exclude) return;
  switch (n->type) {
  case XN_DOCUMENT: case XN_FRAGMENT:
    for (int i = 0; i < n->nchild; i++) serialize_c14n_ex2(b, n->children[i], exclude, parent_ns);
    break;
  case XN_ELEMENT: {
    buf_putc(b, '<'); buf_put(b, n->name ? n->name : "");
    int has_xmlns = 0;
    const char *explicit_ns = NULL;
    XNode **arr = n->attrs;
    if (n->nattr > 0) {
      arr = (XNode **)GC_MALLOC(sizeof(XNode *) * (size_t)n->nattr);
      memcpy(arr, n->attrs, sizeof(XNode *) * (size_t)n->nattr);
      qsort(arr, (size_t)n->nattr, sizeof(XNode *), attr_ns_cmp);
    }
    for (int i = 0; i < n->nattr; i++) {
      XNode *a = arr[i];
      if (streq(a->name, "xmlns")) { has_xmlns = 1; explicit_ns = a->value ? a->value : ""; }
      buf_putc(b, ' '); buf_put(b, a->name ? a->name : ""); buf_put(b, "=\"");
      xml_escape(b, a->value ? a->value : "", 1); buf_putc(b, '"');
    }
    if (!has_xmlns && n->uri && *n->uri && !(n->prefix && *n->prefix) && !streq(parent_ns ? parent_ns : "", n->uri)) {
      buf_put(b, " xmlns=\""); xml_escape(b, n->uri, 1); buf_putc(b, '"');
    }
    const char *child_ns = parent_ns ? parent_ns : "";
    if (explicit_ns) child_ns = explicit_ns;
    else if (n->uri && !(n->prefix && *n->prefix)) child_ns = n->uri;
    if (n->nchild == 0 && !(n->prefix && *n->prefix) && n->uri && *n->uri) {
      buf_put(b, "></"); buf_put(b, n->name ? n->name : ""); buf_putc(b, '>'); break;
    }
    if (n->nchild == 0) { buf_put(b, "></"); buf_put(b, n->name ? n->name : ""); buf_putc(b, '>'); break; }
    buf_putc(b, '>');
    for (int i = 0; i < n->nchild; i++) serialize_c14n_ex2(b, n->children[i], exclude, child_ns);
    buf_put(b, "</"); buf_put(b, n->name ? n->name : ""); buf_putc(b, '>');
    break;
  }
  case XN_TEXT: xml_escape(b, n->value ? n->value : "", 0); break;
  case XN_CDATA: xml_escape(b, n->value ? n->value : "", 0); break;
  case XN_COMMENT: buf_put(b, "<!--"); buf_put(b, n->value ? n->value : ""); buf_put(b, "-->"); break;
  case XN_PI: buf_put(b, "<?"); buf_put(b, n->name ? n->name : ""); if (n->value && *n->value) { buf_putc(b, ' '); buf_put(b, n->value); } buf_put(b, "?>"); break;
  default: break;
  }
}
static void serialize_c14n_ex(XBuf *b, XNode *n, XNode *exclude) {
  serialize_c14n_ex2(b, n, exclude, "");
}static int ref_has_transform(XRefState *r, const char *needle) {
  int n = list_count_x(r->transforms);
  for (int i = 0; i < n; i++) {
    int64_t tr = list_get_x(r->transforms, i);
    XAlg *a = tr ? (XAlg *)xstate(tr) : NULL;
    if (a && a->alg && strstr(a->alg, needle)) return 1;
  }
  return 0;
}
static XNode *sig_find_desc(XNode *n, const char *local) {
  if (!n) return NULL;
  if (n->type == XN_ELEMENT && streq(n->local ? n->local : n->name, local)) return n;
  for (int i = 0; i < n->nchild; i++) {
    XNode *r = sig_find_desc(n->children[i], local);
    if (r) return r;
  }
  return NULL;
}
static XNode *sig_doc_root(XNode *n) { return doc_of_node(n); }
static int reference_digest_value(XRefState *r, XNode *sigNode, XNode *doc, unsigned char *outdigest, int *outlen) {
  XNode *target = NULL;
  if (!r->uri || !*r->uri) target = doc;
  else if (r->uri[0] == '#') target = find_id(doc, r->uri + 1);
  else target = doc;
  if (!target) return 0;
  int enveloped = ref_has_transform(r, "enveloped");
  XBuf b; buf_init(&b);
  serialize_c14n_ex(&b, target, enveloped ? sigNode : NULL);
  XAlg *dm = r->digest_method ? (XAlg *)xstate(r->digest_method) : NULL;
  *outlen = crypto_hash_alg(dm ? dm->alg : NULL, (const unsigned char *)buf_str(&b), b.len, outdigest);
  return 1;
}
static XNode *detach_node(XNode *n) {
  if (n && n->parent) xnode_remove_child(n->parent, n);
  return n;
}
static int64_t crypto_call(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int *done) {
  *done = 1;
  switch (op) {
  case XO_xmlsig_noop: return 0;
  case XO_secretkeyspec_init: {
    XSecretKey *sk = (XSecretKey *)GC_MALLOC(sizeof(XSecretKey)); memset(sk, 0, sizeof *sk);
    int64_t arr = a; int off = 0, len = 0;
    if (c && jc_class_of(c) && streq(jc_class_of(c)->name, "java/lang/String")) { len = (int)b; off = (int)c; /* wrong order handled below */ }
    if (d && jc_class_of(d) && streq(jc_class_of(d)->name, "java/lang/String")) {
      len = (int)c; off = (int)b; sk->alg = xdup(jstr_c(d));
      unsigned char *all = NULL; int total = 0; all = byte_array_data(arr, &total);
      if (off < 0) off = 0; if (len < 0 || off + len > total) len = total - off;
      sk->data = (unsigned char *)GC_MALLOC((size_t)(len > 0 ? len : 1));
      if (len > 0) memcpy(sk->data, all + off, (size_t)len);
      sk->len = len;
    } else {
      int total = 0; unsigned char *all = byte_array_data(arr, &total);
      sk->data = all; sk->len = total; sk->alg = xdup(b ? jstr_c(b) : "");
    }
    xsetstate(self, sk); return 0;
  }
  case XO_secretkeyspec_getEncoded: {
    XSecretKey *sk = (XSecretKey *)xstate(self);
    if (sk) return new_byte_array(sk->data, sk->len);
    return new_byte_array(NULL, 0);
  }
  case XO_secretkeyspec_getAlgorithm: {
    XSecretKey *sk = (XSecretKey *)xstate(self);
    if (sk && sk->alg) return S(sk->alg);
    jc_class *k = jc_class_of(self);
    if (k && strcmp(k->name, "javax/crypto/spec/SecretKeySpec") != 0) {
      void *fn = jc_itab_lookup_opt(k, jc_class_for_name("java/security/Key"), "getAlgorithm", "()Ljava/lang/String;");
      if (fn) return ((int64_t (*)(int64_t))fn)(self);
    }
    return S("");
  }
  case XO_secretkeyspec_getFormat: {
    jc_class *k = jc_class_of(self);
    if (k && strcmp(k->name, "javax/crypto/spec/SecretKeySpec") == 0) return S("RAW");
    return S("");
  }
  case XO_xsf_newInstance: case XO_xsf_newInstance_str: case XO_xsf_getInstance: case XO_xsf_getInstance0: {
    XAlg *a0 = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(a0, 0, sizeof *a0);
    return alloc_state_obj("javax/xml/crypto/dsig/XMLSignatureFactory", a0);
  }
  case XO_xsf_newXMLSignature_2: case XO_xsf_newXMLSignature_5: {
    XSigState *sg = (XSigState *)GC_MALLOC(sizeof(XSigState)); memset(sg, 0, sizeof *sg);
    sg->signed_info = a; sg->key_info = b;
    if (op == XO_xsf_newXMLSignature_5) { sg->objects = c; sg->id = xdup(d ? jstr_c(d) : NULL); }
    return alloc_state_obj("javax/xml/crypto/dsig/XMLSignature", sg);
  }
  case XO_xsf_newReference_6: {
    XRefState *r = (XRefState *)GC_MALLOC(sizeof(XRefState)); memset(r, 0, sizeof *r);
    r->uri = xdup(a ? jstr_c(a) : NULL); r->digest_method = b; r->transforms = c;
    r->type = xdup(d ? jstr_c(d) : NULL); r->id = xdup(e ? jstr_c(e) : NULL);
    if (f) r->digest = byte_array_data(f, &r->dlen);
    return alloc_state_obj("javax/xml/crypto/dsig/Reference", r);
  }
  case XO_xsf_newDigestMethod: case XO_xsf_newCanonicalizationMethod: case XO_xsf_newSignatureMethod:
  case XO_xsf_newTransform: {
    XAlg *x = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(x, 0, sizeof *x);
    x->alg = xdup(a ? jstr_c(a) : "");
    const char *cls = op == XO_xsf_newDigestMethod ? "javax/xml/crypto/dsig/DigestMethod" :
      op == XO_xsf_newCanonicalizationMethod ? "javax/xml/crypto/dsig/CanonicalizationMethod" :
      op == XO_xsf_newSignatureMethod ? "javax/xml/crypto/dsig/SignatureMethod" : "javax/xml/crypto/dsig/Transform";
    return alloc_state_obj(cls, x);
  }
  case XO_xsf_newReference_2: case XO_xsf_newReference_3: case XO_xsf_newReference_4: case XO_xsf_newReference_5: {
    XRefState *r = (XRefState *)GC_MALLOC(sizeof(XRefState)); memset(r, 0, sizeof *r);
    r->uri = xdup(a ? jstr_c(a) : NULL);
    r->digest_method = b;
    r->transforms = c;
    if (op == XO_xsf_newReference_4) r->type = xdup(d ? jstr_c(d) : NULL);
    else if (op == XO_xsf_newReference_5) { r->type = xdup(d ? jstr_c(d) : NULL); r->id = xdup(e ? jstr_c(e) : NULL); }
    return alloc_state_obj("javax/xml/crypto/dsig/Reference", r);
  }
  case XO_xsf_newSignedInfo_3: case XO_xsf_newSignedInfo_4: {
    XSignedInfoState *s = (XSignedInfoState *)GC_MALLOC(sizeof(XSignedInfoState)); memset(s, 0, sizeof *s);
    s->c14n = a; s->sig_method = b; s->refs = c; if (op == XO_xsf_newSignedInfo_4) s->id = xdup(d ? jstr_c(d) : NULL);
    return alloc_state_obj("javax/xml/crypto/dsig/SignedInfo", s);
  }
  case XO_xsf_newXMLObject: {
    XSignedInfoState *s = (XSignedInfoState *)GC_MALLOC(sizeof(XSignedInfoState)); memset(s, 0, sizeof *s);
    s->refs = a; s->id = xdup(d ? jstr_c(d) : NULL);
    return alloc_state_obj("javax/xml/crypto/dsig/XMLObject", s);
  }
  case XO_xsf_newKeyInfo: case XO_xsf_newKeyInfo_id: case XO_kif_newKeyInfo: case XO_kif_newKeyInfo_id: {
    XKeyInfoState *k = (XKeyInfoState *)GC_MALLOC(sizeof(XKeyInfoState)); memset(k, 0, sizeof *k);
    k->content = a; if (op == XO_xsf_newKeyInfo_id || op == XO_kif_newKeyInfo_id) k->id = xdup(b ? jstr_c(b) : NULL);
    return alloc_state_obj("javax/xml/crypto/dsig/keyinfo/KeyInfo", k);
  }
  case XO_kif_newInstance: case XO_kif_newInstance_str: case XO_kif_getInstance: case XO_kif_getInstance_str: {
    XAlg *a0 = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(a0, 0, sizeof *a0);
    return alloc_state_obj("javax/xml/crypto/dsig/keyinfo/KeyInfoFactory", a0);
  }
  case XO_kif_newKeyName: {
    XKeyNameState *k = (XKeyNameState *)GC_MALLOC(sizeof(XKeyNameState)); memset(k, 0, sizeof *k);
    k->name = xdup(a ? jstr_c(a) : ""); return alloc_state_obj("javax/xml/crypto/dsig/keyinfo/KeyName", k);
  }
  case XO_digest_getAlgorithm: case XO_c14n_getAlgorithm: case XO_sigmethod_getAlgorithm: case XO_transform_getAlgorithm: {
    XAlg *x = self ? (XAlg *)xstate(self) : NULL;
    return S(x && x->alg ? x->alg : "");
  }
  case XO_digest_getParameters: case XO_c14n_getParameters: case XO_sigmethod_getParameters: case XO_transform_getParameters: return 0;
  case XO_ref_getURI: { XRefState *r = (XRefState *)xstate(self); return r && r->uri ? S(r->uri) : 0; }
  case XO_ref_getDigestMethod: return ((XRefState *)xstate(self))->digest_method;
  case XO_ref_getDigestValue: { XRefState *r = (XRefState *)xstate(self); return new_byte_array(r ? r->digest : NULL, r ? r->dlen : 0); }
  case XO_ref_getTransforms: return ((XRefState *)xstate(self))->transforms;
  case XO_ref_getType: { XRefState *r = (XRefState *)xstate(self); return r && r->type ? S(r->type) : 0; }
  case XO_ref_getId: { XRefState *r = (XRefState *)xstate(self); return r && r->id ? S(r->id) : 0; }
  case XO_ref_validate: {
    XRefState *r = (XRefState *)xstate(self);
    XCryptoContext *ctx = a ? (XCryptoContext *)xstate(a) : NULL;
    if (!r || !ctx || !ctx->node) return 0;
    XNode *doc = sig_doc_root(ctx->node);
    unsigned char dig[64]; int dl = 0;
    if (!reference_digest_value(r, sig_find_desc(doc, "Signature"), doc, dig, &dl)) return 0;
    return (dl == r->dlen && memcmp(dig, r->digest, (size_t)dl) == 0) ? 1 : 0;
  }
  case XO_signedinfo_getCanonicalizationMethod: return ((XSignedInfoState *)xstate(self))->c14n;
  case XO_signedinfo_getSignatureMethod: return ((XSignedInfoState *)xstate(self))->sig_method;
  case XO_signedinfo_getReferences: return ((XSignedInfoState *)xstate(self))->refs;
  case XO_signedinfo_getId: { XSignedInfoState *s = (XSignedInfoState *)xstate(self); return s && s->id ? S(s->id) : 0; }
  case XO_sigvalue_getValue: { XSigValueState *s = (XSigValueState *)xstate(self); return new_byte_array(s ? s->val : NULL, s ? s->len : 0); }
  case XO_sigvalue_getId: { XSigValueState *s = (XSigValueState *)xstate(self); return s && s->id ? S(s->id) : 0; }
  case XO_sigvalue_validate: return 1;
  case XO_keyinfo_getContent: { XKeyInfoState *k = (XKeyInfoState *)xstate(self); return k ? k->content : 0; }
  case XO_keyinfo_getId: { XKeyInfoState *k = (XKeyInfoState *)xstate(self); return k && k->id ? S(k->id) : 0; }
  case XO_keyname_getName: { XKeyNameState *k = (XKeyNameState *)xstate(self); return S(k && k->name ? k->name : ""); }
  case XO_xmlsig_getSignedInfo: return ((XSigState *)xstate(self))->signed_info;
  case XO_xmlsig_getKeyInfo: return ((XSigState *)xstate(self))->key_info;
  case XO_xmlsig_getSignatureValue: return ((XSigState *)xstate(self))->sig_value;
  case XO_xmlsig_getObjects: return ((XSigState *)xstate(self))->objects;
  case XO_xmlsig_getId: { XSigState *s = (XSigState *)xstate(self); return s && s->id ? S(s->id) : 0; }
  case XO_context_init_key_node: case XO_context_init_key_node_sibling: {
    XCryptoContext *cx = (XCryptoContext *)GC_MALLOC(sizeof(XCryptoContext)); memset(cx, 0, sizeof *cx);
    cx->key = a; cx->node = node_of(b);
    if (op == XO_context_init_key_node_sibling) cx->sibling = node_of(c);
    xsetstate(self, cx); return 0;
  }
  case XO_context_setProperty: return 0;
  case XO_domctx_setNode: { XCryptoContext *cx = (XCryptoContext *)xstate(self); if (cx) cx->node = node_of(a); return 0; }
  case XO_domctx_getNode: { XCryptoContext *cx = (XCryptoContext *)xstate(self); return cx && cx->node ? wrap_node(cx->node) : 0; }
  case XO_domctx_setParent: case XO_domctx_setNextSibling: {
    XCryptoContext *cx = (XCryptoContext *)xstate(self);
    if (cx) { if (op == XO_domctx_setParent) cx->node = node_of(a); else cx->sibling = node_of(a); }
    return 0;
  }
  case XO_context_getProperty: return 0;
  case XO_context_getKey: { XCryptoContext *cx = (XCryptoContext *)xstate(self); return cx ? cx->key : 0; }
  case XO_context_setKey: { XCryptoContext *cx = (XCryptoContext *)xstate(self); if (cx) cx->key = a; return 0; }
  case XO_context_getParent: { XCryptoContext *cx = (XCryptoContext *)xstate(self); return cx && cx->node ? wrap_node(cx->node) : 0; }
  case XO_context_getNextSibling: { XCryptoContext *cx = (XCryptoContext *)xstate(self); return cx && cx->sibling ? wrap_node(cx->sibling) : 0; }
  case XO_xmlsig_sign: {
    XSigState *sig = (XSigState *)xstate(self);
    XCryptoContext *ctx = a ? (XCryptoContext *)xstate(a) : NULL;
    if (!sig || !sig->signed_info || !ctx || !ctx->node) {
      jc_class *k = jc_class_for_name("javax/xml/crypto/dsig/XMLSignatureException");
      jc_throw_class(k, "cannot sign");
    }
    XNode *parent = ctx->node;
    XNode *doc = parent->type == XN_DOCUMENT ? parent : doc_of_node(parent);
    XNode *sigEl = mk_xml_el(doc, "Signature");
    xnode_set_attr(sigEl, "xmlns", "http://www.w3.org/2000/09/xmldsig#");
    XSignedInfoState *si = (XSignedInfoState *)xstate(sig->signed_info);
    XNode *siEl = mk_xml_el(doc, "SignedInfo");
    xnode_add_child(sigEl, siEl);
    XAlg *c14n = si->c14n ? (XAlg *)xstate(si->c14n) : NULL;
    XAlg *sm = si->sig_method ? (XAlg *)xstate(si->sig_method) : NULL;
    XNode *cm = mk_xml_el(doc, "CanonicalizationMethod");
    xnode_set_attr(cm, "Algorithm", c14n && c14n->alg ? c14n->alg : "http://www.w3.org/TR/2001/REC-xml-c14n-20010315");
    xnode_add_child(siEl, cm);
    XNode *smet = mk_xml_el(doc, "SignatureMethod");
    xnode_set_attr(smet, "Algorithm", sm && sm->alg ? sm->alg : "http://www.w3.org/2000/09/xmldsig#hmac-sha1");
    xnode_add_child(siEl, smet);
    int nrefs = list_count_x(si->refs);
    for (int ri = 0; ri < nrefs; ri++) {
      int64_t refObj = list_get_x(si->refs, ri);
      XRefState *r = refObj ? (XRefState *)xstate(refObj) : NULL;
      if (!r) continue;
      unsigned char dig[64]; int dl = 0;
      if (!reference_digest_value(r, sigEl, doc, dig, &dl)) {
        jc_class *k = jc_class_for_name("javax/xml/crypto/dsig/XMLSignatureException");
        jc_throw_class(k, "invalid reference URI");
      }
      r->digest = (unsigned char *)GC_MALLOC((size_t)dl); memcpy(r->digest, dig, (size_t)dl); r->dlen = dl;
      XNode *rEl = mk_xml_el(doc, "Reference");
      if (r->uri) xnode_set_attr(rEl, "URI", r->uri);
      if (r->type) xnode_set_attr(rEl, "Type", r->type);
      if (r->id) xnode_set_attr(rEl, "Id", r->id);
      int nt = list_count_x(r->transforms);
      if (nt > 0) {
        XNode *tsEl = mk_xml_el(doc, "Transforms");
        for (int ti = 0; ti < nt; ti++) {
          int64_t tr = list_get_x(r->transforms, ti);
          XAlg *ta = tr ? (XAlg *)xstate(tr) : NULL;
          XNode *tEl = mk_xml_el(doc, "Transform");
          xnode_set_attr(tEl, "Algorithm", ta && ta->alg ? ta->alg : "");
          xnode_add_child(tsEl, tEl);
        }
        xnode_add_child(rEl, tsEl);
      }
      XAlg *dm = r->digest_method ? (XAlg *)xstate(r->digest_method) : NULL;
      XNode *dmEl = mk_xml_el(doc, "DigestMethod");
      xnode_set_attr(dmEl, "Algorithm", dm && dm->alg ? dm->alg : "http://www.w3.org/2000/09/xmldsig#sha1");
      xnode_add_child(rEl, dmEl);
      char *b64 = b64_encode(dig, dl);
      XNode *dv = mk_xml_el(doc, "DigestValue"); xnode_add_child(dv, mk_xml_text(doc, b64));
      xnode_add_child(rEl, dv);
      xnode_add_child(siEl, rEl);
    }
    /* Sign canonical SignedInfo. */
    XBuf sb; buf_init(&sb); serialize_c14n_ex(&sb, siEl, NULL);
    unsigned char *key = NULL; int keylen = 0;
    key_encoded_bytes(ctx->key, &key, &keylen);
    unsigned char mac[64]; int ml = crypto_hmac_alg(sm && sm->alg ? sm->alg : NULL, key, keylen, (const unsigned char *)buf_str(&sb), sb.len, mac);
    XSigValueState *sv = sig->sig_value ? (XSigValueState *)xstate(sig->sig_value) : NULL;
    if (!sv) { sv = (XSigValueState *)GC_MALLOC(sizeof(XSigValueState)); memset(sv, 0, sizeof *sv); sig->sig_value = alloc_state_obj("javax/xml/crypto/dsig/XMLSignature$SignatureValue", sv); }
    sv->val = (unsigned char *)GC_MALLOC((size_t)ml); memcpy(sv->val, mac, (size_t)ml); sv->len = ml;
    char *sb64 = b64_encode(mac, ml);
    XNode *svEl = mk_xml_el(doc, "SignatureValue"); xnode_add_child(svEl, mk_xml_text(doc, sb64));
    xnode_add_child(sigEl, svEl);
    if (sig->key_info) {
      XKeyInfoState *ki = (XKeyInfoState *)xstate(sig->key_info);
      XNode *kiEl = mk_xml_el(doc, "KeyInfo");
      if (ki && ki->id) xnode_set_attr(kiEl, "Id", ki->id);
      int nc = ki ? list_count_x(ki->content) : 0;
      for (int ci = 0; ci < nc; ci++) {
        int64_t item = list_get_x(ki->content, ci);
        XKeyNameState *kn = item ? (XKeyNameState *)xstate(item) : NULL;
        if (kn) {
          XNode *knEl = mk_xml_el(doc, "KeyName");
          xnode_add_child(knEl, mk_xml_text(doc, kn->name ? kn->name : ""));
          xnode_add_child(kiEl, knEl);
        }
      }
      xnode_add_child(sigEl, kiEl);
    }
    sig->node = sigEl;
    if (ctx->sibling && ctx->sibling->parent == parent) append_child_x(parent, sigEl, ctx->sibling);
    else xnode_add_child(parent, sigEl);
    return 0;
  }
  case XO_xsf_unmarshalXMLSignature: {
    XCryptoContext *ctx = a ? (XCryptoContext *)xstate(a) : NULL;
    if (!ctx || !ctx->node) {
      jc_class *k = jc_class_for_name("javax/xml/crypto/MarshalException");
      jc_throw_class(k, "missing validation context node");
    }
    XNode *sigEl = ctx->node;
    if (sigEl->type != XN_ELEMENT || !streq(sigEl->local ? sigEl->local : sigEl->name, "Signature"))
      sigEl = sig_find_desc(ctx->node, "Signature");
    if (!sigEl) {
      jc_class *k = jc_class_for_name("javax/xml/crypto/MarshalException");
      jc_throw_class(k, "no Signature element");
    }
    XSigState *sig = (XSigState *)GC_MALLOC(sizeof(XSigState)); memset(sig, 0, sizeof *sig);
    sig->node = sigEl;
    XNode *doc = sig_doc_root(sigEl);
    XNode *siEl = xml_child_local(sigEl, "SignedInfo");
    if (siEl) {
      XSignedInfoState *si = (XSignedInfoState *)GC_MALLOC(sizeof(XSignedInfoState)); memset(si, 0, sizeof *si);
      XNode *cmEl = xml_child_local(siEl, "CanonicalizationMethod");
      XNode *smEl = xml_child_local(siEl, "SignatureMethod");
      XAlg *ca = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(ca, 0, sizeof *ca);
      ca->alg = xdup(cmEl ? node_attr(cmEl, "Algorithm") : "");
      si->c14n = alloc_state_obj("javax/xml/crypto/dsig/CanonicalizationMethod", ca);
      XAlg *sa = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(sa, 0, sizeof *sa);
      sa->alg = xdup(smEl ? node_attr(smEl, "Algorithm") : "");
      si->sig_method = alloc_state_obj("javax/xml/crypto/dsig/SignatureMethod", sa);
      int64_t refs = new_arraylist_x();
      for (int i = 0; i < siEl->nchild; i++) {
        XNode *rEl = siEl->children[i];
        if (!(rEl->type == XN_ELEMENT && streq(rEl->local ? rEl->local : rEl->name, "Reference"))) continue;
        XRefState *r = (XRefState *)GC_MALLOC(sizeof(XRefState)); memset(r, 0, sizeof *r);
        r->uri = xdup(node_attr(rEl, "URI"));
        r->type = xdup(node_attr(rEl, "Type"));
        r->id = xdup(node_attr(rEl, "Id"));
        XNode *dmEl = xml_child_local(rEl, "DigestMethod");
        XAlg *da = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(da, 0, sizeof *da);
        da->alg = xdup(dmEl ? node_attr(dmEl, "Algorithm") : "");
        r->digest_method = alloc_state_obj("javax/xml/crypto/dsig/DigestMethod", da);
        int64_t trs = new_arraylist_x();
        XNode *trsEl = xml_child_local(rEl, "Transforms");
        if (trsEl) for (int j = 0; j < trsEl->nchild; j++) {
          XNode *tEl = trsEl->children[j];
          if (!(tEl->type == XN_ELEMENT && streq(tEl->local ? tEl->local : tEl->name, "Transform"))) continue;
          XAlg *ta = (XAlg *)GC_MALLOC(sizeof(XAlg)); memset(ta, 0, sizeof *ta);
          ta->alg = xdup(node_attr(tEl, "Algorithm"));
          list_add_x(trs, alloc_state_obj("javax/xml/crypto/dsig/Transform", ta));
        }
        r->transforms = trs;
        XNode *dvEl = xml_child_local(rEl, "DigestValue");
        char *txt = dvEl ? xnode_string_value(dvEl) : "";
        r->digest = b64_decode(txt, &r->dlen);
        list_add_x(refs, alloc_state_obj("javax/xml/crypto/dsig/Reference", r));
      }
      si->refs = refs;
      sig->signed_info = alloc_state_obj("javax/xml/crypto/dsig/SignedInfo", si);
    }
    XNode *svEl = xml_child_local(sigEl, "SignatureValue");
    if (svEl) {
      XSigValueState *sv = (XSigValueState *)GC_MALLOC(sizeof(XSigValueState)); memset(sv, 0, sizeof *sv);
      char *txt = xnode_string_value(svEl);
      sv->val = b64_decode(txt, &sv->len);
      sig->sig_value = alloc_state_obj("javax/xml/crypto/dsig/XMLSignature$SignatureValue", sv);
    }
    XNode *kiEl = xml_child_local(sigEl, "KeyInfo");
    if (kiEl) {
      XKeyInfoState *ki = (XKeyInfoState *)GC_MALLOC(sizeof(XKeyInfoState)); memset(ki, 0, sizeof *ki);
      ki->id = xdup(node_attr(kiEl, "Id"));
      int64_t list = new_arraylist_x();
      for (int i = 0; i < kiEl->nchild; i++) {
        XNode *knEl = kiEl->children[i];
        if (knEl->type == XN_ELEMENT && streq(knEl->local ? knEl->local : knEl->name, "KeyName")) {
          XKeyNameState *kn = (XKeyNameState *)GC_MALLOC(sizeof(XKeyNameState)); memset(kn, 0, sizeof *kn);
          kn->name = xdup(xnode_string_value(knEl));
          list_add_x(list, alloc_state_obj("javax/xml/crypto/dsig/keyinfo/KeyName", kn));
        }
      }
      ki->content = list;
      sig->key_info = alloc_state_obj("javax/xml/crypto/dsig/keyinfo/KeyInfo", ki);
    }
    (void)doc;
    return alloc_state_obj("javax/xml/crypto/dsig/XMLSignature", sig);
  }
  case XO_xmlsig_validate: {
    XSigState *sig = (XSigState *)xstate(self);
    XCryptoContext *ctx = a ? (XCryptoContext *)xstate(a) : NULL;
    if (!sig || !ctx || !sig->node) return 0;
    XNode *doc = sig_doc_root(sig->node);
    XSignedInfoState *si = sig->signed_info ? (XSignedInfoState *)xstate(sig->signed_info) : NULL;
    if (!si) return 0;
    int nrefs = list_count_x(si->refs);
    for (int i = 0; i < nrefs; i++) {
      int64_t refObj = list_get_x(si->refs, i);
      XRefState *r = refObj ? (XRefState *)xstate(refObj) : NULL;
      if (!r) return 0;
      unsigned char dig[64]; int dl = 0;
      if (!reference_digest_value(r, sig->node, doc, dig, &dl)) return 0;
      if (dl != r->dlen || memcmp(dig, r->digest, (size_t)dl) != 0) return 0;
    }
    XNode *siEl = xml_child_local(sig->node, "SignedInfo");
    if (!siEl) return 0;
    XBuf sb; buf_init(&sb); serialize_c14n_ex(&sb, siEl, NULL);
    unsigned char *key = NULL; int keylen = 0;
    if (!key_encoded_bytes(ctx->key, &key, &keylen)) return 0;
    XAlg *sm = si->sig_method ? (XAlg *)xstate(si->sig_method) : NULL;
    unsigned char mac[64];
    int ml = crypto_hmac_alg(sm && sm->alg ? sm->alg : NULL, key, keylen, (const unsigned char *)buf_str(&sb), sb.len, mac);
    XSigValueState *sv = sig->sig_value ? (XSigValueState *)xstate(sig->sig_value) : NULL;
    if (!sv || !sv->val) return 0;
    if (ml != sv->len || memcmp(mac, sv->val, (size_t)ml) != 0) return 0;
    return 1;
  }
  }
  *done = 0; return 0;
}

/* ---------------------------------------------------------------- dispatch */

int64_t jc_xml_qname_const(int32_t id) {
  static const char *names[] = {"number", "string", "boolean", "nodeset", "node"};
  if (id < 0 || id >= 5) return 0;
  return make_qname_obj("", names[id], NULL);
}
int64_t jc_xml_const_string(int32_t id) {
  int n = (int)(sizeof(jc_xml_constants) / sizeof(jc_xml_constants[0]));
  if (id < 0 || id >= n) return S("");
  return S(jc_xml_constants[id]);
}
static int64_t xml_dispatch(int32_t op, int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f) {
  int done = 0;
  int64_t r = dom_impl_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = parser_sax_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = stax_qname_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = stax_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = xpath_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = transform_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = validation_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  r = crypto_call(op, self, a, b, c, d, e, f, &done);
  if (done) return r;
  return 0;
}
int64_t jc_xml_ref(int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int32_t op) {
  return xml_dispatch(op, self, a, b, c, d, e, f);
}
int32_t jc_xml_int(int64_t self, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int32_t op) {
  return (int32_t)xml_dispatch(op, self, a, b, c, d, e, f);
}
int64_t jc_xml_sref(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int32_t op) {
  return xml_dispatch(op, 0, a, b, c, d, e, f);
}
int32_t jc_xml_sint(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f, int32_t op) {
  return (int32_t)xml_dispatch(op, 0, a, b, c, d, e, f);
}
