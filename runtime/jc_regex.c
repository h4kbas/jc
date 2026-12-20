/* Backtracking java.util.regex engine over UTF-16.
   Supports capture groups, backreferences, lookaround, greedy/reluctant/
   possessive quantifiers, named groups, embedded flags, comments mode,
   Unicode classes/properties, Pattern.split and replacement expansion. */
#include "jc.h"
#include "jc_regex.h"
#include "jc_regex_unicode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  N_CHAR = 1, N_ANY, N_CLASS, N_CLASS_INT, N_SEQ, N_ALT, N_REPEAT, N_GROUP,
  N_BOL, N_EOL, N_BOS, N_EOS, N_EOS_Z, N_BOUND, N_BACKREF,
  N_BACKREF_NAME, N_LOOK, N_ATOMIC, N_EMPTY, N_QUOTED
};

enum { MODE_GREEDY = 0, MODE_LAZY = 1, MODE_POSSESSIVE = 2 };

enum {
  FLAG_UNIX_LINES = 1,
  FLAG_CASE_INSENSITIVE = 2,
  FLAG_COMMENTS = 4,
  FLAG_MULTILINE = 8,
  FLAG_LITERAL = 16,
  FLAG_DOTALL = 32,
  FLAG_UNICODE_CASE = 64,
  FLAG_CANON_EQ = 128,
  FLAG_UNICODE_CHARACTER_CLASS = 256
};

typedef struct ReRange {
  uint32_t lo, hi;
  struct ReRange *next;
} ReRange;

enum {
  UP_CAT = 1, UP_SCRIPT, UP_PROP, UP_BLOCK,
  UP_ASCII_LOWER, UP_ASCII_UPPER, UP_ASCII_ASCII, UP_ASCII_ALPHA,
  UP_ASCII_DIGIT, UP_ASCII_ALNUM, UP_ASCII_PUNCT, UP_ASCII_GRAPH,
  UP_ASCII_PRINT, UP_ASCII_BLANK, UP_ASCII_CNTRL, UP_ASCII_XDIGIT,
  UP_ASCII_SPACE,
  UP_UNI_LOWER, UP_UNI_UPPER, UP_UNI_ALPHA, UP_UNI_DIGIT,
  UP_UNI_ALNUM, UP_UNI_PUNCT, UP_UNI_GRAPH, UP_UNI_PRINT,
  UP_UNI_BLANK, UP_UNI_CNTRL, UP_UNI_XDIGIT, UP_UNI_SPACE,
  UP_WORD_ASCII, UP_WORD_UNI, UP_DIGIT_ASCII, UP_DIGIT_UNI,
  UP_SPACE_ASCII, UP_SPACE_UNI, UP_JAVA_MIRRORED
};

typedef struct UniPred {
  int kind;
  int neg;
  char cat[4];
  const UniNamedSet *set;
  uint32_t lo, hi;
  struct UniPred *next;
} UniPred;

typedef struct ReNode {
  int type;
  int flags;
  uint32_t ch;
  ReRange *ranges;
  UniPred *preds;
  int neg;
  struct ReNode *a, *b;
  int min, max;
  int mode;
  int group;
  int lookBehind, lookNeg;
  int num;
  uint16_t *digits;
  int digitLen;
  uint16_t *name;
  int nameLen;
  uint16_t *qtext;
  int qlen;
} ReNode;

typedef struct {
  uint16_t *name;
  int len;
  int group;
} NameEntry;

typedef struct {
  ReNode *root;
  uint16_t *src;
  int len;
  int flags;
  int ngroups;
  NameEntry *names;
  int nnames, capnames;
} JcPattern;

typedef struct {
  JcPattern *pat;
  int64_t patObj;
  uint16_t *text;
  int len;
  int *caps;       /* last successful match, 2 slots per group */
  int found;
  int next;        /* next search position for find() */
  int regionStart;
  int regionEnd;
} JcMatcher;

typedef struct {
  const uint16_t *p;
  int n;
  int i;
  int flags;
  JcPattern *pat;
  int error;
} Parser;

/* ------------------------------------------------------- unicode helpers */

static int uni_range_contains(const UniRange *r, int n, uint32_t cp) {
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < r[mid].lo) hi = mid - 1;
    else if (cp > r[mid].hi) lo = mid + 1;
    else return 1;
  }
  return 0;
}

static int uni_set_contains(const UniNamedSet *s, uint32_t cp) {
  if (!s) return 0;
  return uni_range_contains(s->r, s->n, cp);
}

static const UniCase *uni_case_lookup(uint32_t cp) {
  int lo = 0, hi = uni_case_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_case[mid].cp) hi = mid - 1;
    else if (cp > uni_case[mid].cp) lo = mid + 1;
    else return &uni_case[mid];
  }
  return NULL;
}

static uint32_t uni_lower(uint32_t cp) {
  if (cp >= 'A' && cp <= 'Z') return cp + 32;
  const UniCase *c = uni_case_lookup(cp);
  return c ? c->lower : cp;
}
static uint32_t uni_upper(uint32_t cp) {
  if (cp >= 'a' && cp <= 'z') return cp - 32;
  const UniCase *c = uni_case_lookup(cp);
  return c ? c->upper : cp;
}
static uint32_t uni_fold(uint32_t cp) {
  const UniCase *c = uni_case_lookup(cp);
  return c ? c->fold : cp;
}

/* Shared Unicode simple case mappings for string helpers. */
uint32_t jc_unicode_lower(uint32_t cp) { return uni_lower(cp); }
uint32_t jc_unicode_upper(uint32_t cp) { return uni_upper(cp); }
uint32_t jc_unicode_fold(uint32_t cp) { return uni_fold(cp); }

static int uni_category_index(uint32_t cp) {
  int lo = 0, hi = uni_cat_count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) >> 1;
    if (cp < uni_cat_ranges[mid].lo) hi = mid - 1;
    else if (cp > uni_cat_ranges[mid].hi) lo = mid + 1;
    else return uni_cat_ranges[mid].cat;
  }
  return UC_CN;
}

static void norm_name(const char *in, char *out, int cap) {
  int k = 0;
  for (; *in && k < cap - 1; in++) {
    char c = *in;
    if (c == '_' || c == '-' || c == ' ' || c == '\t') continue;
    if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    out[k++] = c;
  }
  out[k] = 0;
}

static void norm_name_u16(const uint16_t *in, int len, char *out, int cap) {
  int k = 0;
  for (int i = 0; i < len && k < cap - 1; i++) {
    uint32_t c = in[i];
    if (c == '_' || c == '-' || c == ' ' || c == '\t') continue;
    if (c >= 'A' && c <= 'Z') c += 32;
    if (c < 128) out[k++] = (char)c;
  }
  out[k] = 0;
}

static const char *const uni_cat_aliases[][2] = {
  {"letter", "l"}, {"uppercaseletter", "lu"}, {"lowercaseletter", "ll"},
  {"titlecaseletter", "lt"}, {"modifierletter", "lm"}, {"otherletter", "lo"},
  {"mark", "m"}, {"nonspacingmark", "mn"}, {"spacingmark", "mc"},
  {"enclosingmark", "me"}, {"number", "n"}, {"decimaldigitnumber", "nd"},
  {"letternumber", "nl"}, {"othernumber", "no"}, {"punctuation", "p"},
  {"connectorpunctuation", "pc"}, {"dashpunctuation", "pd"},
  {"openpunctuation", "ps"}, {"closepunctuation", "pe"},
  {"initialquotepunctuation", "pi"}, {"finalquotepunctuation", "pf"},
  {"otherpunctuation", "po"}, {"symbol", "s"}, {"mathsymbol", "sm"},
  {"currencysymbol", "sc"}, {"modifiersymbol", "sk"}, {"othersymbol", "so"},
  {"separator", "z"}, {"spaceseparator", "zs"}, {"lineseparator", "zl"},
  {"paragraphseparator", "zp"}, {"other", "c"}, {"control", "cc"},
  {"format", "cf"}, {"surrogate", "cs"}, {"privateuse", "co"},
  {"unassigned", "cn"}, {NULL, NULL}
};

static const char *canonical_cat_spec(const char *norm) {
  if (strlen(norm) <= 2) return norm;
  for (int i = 0; uni_cat_aliases[i][0]; i++) {
    if (strcmp(norm, uni_cat_aliases[i][0]) == 0) return uni_cat_aliases[i][1];
  }
  return norm;
}

static char lower_ascii(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static int cat_spec_matches(uint32_t cp, const char *spec0) {
  const char *spec = canonical_cat_spec(spec0);
  int ci = uni_category_index(cp);
  const char *code = uni_cat_names[ci];
  if (strlen(spec) == 1) return lower_ascii(code[0]) == lower_ascii(spec[0]);
  if (strlen(spec) == 2)
    return lower_ascii(code[0]) == lower_ascii(spec[0]) &&
           lower_ascii(code[1]) == lower_ascii(spec[1]);
  return 0;
}

static int uni_alpha(uint32_t cp) {
  int ci = uni_category_index(cp);
  const char *c = uni_cat_names[ci];
  if (c[0] == 'L' || (c[0] == 'N' && c[1] == 'l')) return 1;
  const UniNamedSet *set = NULL;
  for (int i = 0; i < uni_prop_set_count; i++) {
    if (strcmp(uni_prop_sets[i].name, "Other_Alphabetic") == 0) { set = &uni_prop_sets[i]; break; }
  }
  return set ? uni_set_contains(set, cp) : 0;
}

static int uni_lowercase(uint32_t cp) {
  if (uni_category_index(cp) == UC_Ll) return 1;
  for (int i = 0; i < uni_prop_set_count; i++)
    if (strcmp(uni_prop_sets[i].name, "Other_Lowercase") == 0)
      return uni_set_contains(&uni_prop_sets[i], cp);
  return 0;
}
static int uni_uppercase(uint32_t cp) {
  if (uni_category_index(cp) == UC_Lu) return 1;
  for (int i = 0; i < uni_prop_set_count; i++)
    if (strcmp(uni_prop_sets[i].name, "Other_Uppercase") == 0)
      return uni_set_contains(&uni_prop_sets[i], cp);
  return 0;
}
static int uni_whitespace(uint32_t cp) {
  for (int i = 0; i < uni_prop_set_count; i++)
    if (strcmp(uni_prop_sets[i].name, "White_Space") == 0)
      return uni_set_contains(&uni_prop_sets[i], cp);
  return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0x0b || cp == 0x0c;
}
static int uni_hex_digit(uint32_t cp) {
  for (int i = 0; i < uni_prop_set_count; i++)
    if (strcmp(uni_prop_sets[i].name, "Hex_Digit") == 0)
      return uni_set_contains(&uni_prop_sets[i], cp);
  return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'f') || (cp >= 'A' && cp <= 'F');
}
static int uni_word(uint32_t cp) {
  if (uni_alpha(cp)) return 1;
  int ci = uni_category_index(cp);
  const char *c = uni_cat_names[ci];
  if (c[0] == 'M' || (c[0] == 'N' && c[1] == 'd') || (c[0] == 'P' && c[1] == 'c')) return 1;
  for (int i = 0; i < uni_prop_set_count; i++)
    if (strcmp(uni_prop_sets[i].name, "Join_Control") == 0)
      return uni_set_contains(&uni_prop_sets[i], cp);
  return 0;
}

static int ascii_word(uint32_t cp) {
  return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
         (cp >= '0' && cp <= '9') || cp == '_';
}
static int ascii_space(uint32_t cp) {
  return cp == ' ' || cp == '\t' || cp == '\n' || cp == 0x0b || cp == 0x0c || cp == '\r';
}

static int uni_pred_base(UniPred *p, uint32_t cp) {
  int ci = uni_category_index(cp);
  const char *c = uni_cat_names[ci];
  switch (p->kind) {
    case UP_CAT: return cat_spec_matches(cp, p->cat);
    case UP_SCRIPT: return uni_set_contains(p->set, cp);
    case UP_PROP: return uni_set_contains(p->set, cp);
    case UP_BLOCK: return cp >= p->lo && cp <= p->hi;
    case UP_ASCII_LOWER: return cp >= 'a' && cp <= 'z';
    case UP_ASCII_UPPER: return cp >= 'A' && cp <= 'Z';
    case UP_ASCII_ASCII: return cp <= 0x7f;
    case UP_ASCII_ALPHA: return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z');
    case UP_ASCII_DIGIT: return cp >= '0' && cp <= '9';
    case UP_ASCII_ALNUM: return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9');
    case UP_ASCII_PUNCT:
      return (cp >= 0x21 && cp <= 0x2f) || (cp >= 0x3a && cp <= 0x40) ||
             (cp >= 0x5b && cp <= 0x60) || (cp >= 0x7b && cp <= 0x7e);
    case UP_ASCII_GRAPH: return cp >= 0x21 && cp <= 0x7e;
    case UP_ASCII_PRINT: return cp >= 0x20 && cp <= 0x7e;
    case UP_ASCII_BLANK: return cp == ' ' || cp == '\t';
    case UP_ASCII_CNTRL: return cp <= 0x1f || cp == 0x7f;
    case UP_ASCII_XDIGIT: return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'f') || (cp >= 'A' && cp <= 'F');
    case UP_ASCII_SPACE: return ascii_space(cp);
    case UP_UNI_LOWER: return uni_lowercase(cp);
    case UP_UNI_UPPER: return uni_uppercase(cp);
    case UP_UNI_ALPHA: return uni_alpha(cp);
    case UP_UNI_DIGIT: return ci == UC_Nd;
    case UP_UNI_ALNUM: return uni_alpha(cp) || ci == UC_Nd;
    case UP_UNI_PUNCT: return c[0] == 'P';
    case UP_UNI_GRAPH: return !(uni_whitespace(cp) || c[0] == 'C' || ci == UC_CN);
    case UP_UNI_PRINT: return !(c[0] == 'C' || ci == UC_CN) && !(uni_whitespace(cp) && cp != ' ');
    case UP_UNI_BLANK: return c[1] == 's' && c[0] == 'Z' ? 1 : (cp == '\t' || cp == 0x20);
    case UP_UNI_CNTRL: return ci == UC_Cc;
    case UP_UNI_XDIGIT: return uni_hex_digit(cp);
    case UP_UNI_SPACE: return uni_whitespace(cp);
    case UP_WORD_ASCII: return ascii_word(cp);
    case UP_WORD_UNI: return uni_word(cp);
    case UP_DIGIT_ASCII: return cp >= '0' && cp <= '9';
    case UP_DIGIT_UNI: return ci == UC_Nd;
    case UP_SPACE_ASCII: return ascii_space(cp);
    case UP_SPACE_UNI: return uni_whitespace(cp);
    case UP_JAVA_MIRRORED: return 0;
  }
  return 0;
}

static int uni_pred_match(UniPred *p, uint32_t cp) {
  int hit = uni_pred_base(p, cp);
  return p->neg ? !hit : hit;
}

/* Common Unicode blocks (normalized names). */
static const struct { const char *name; uint32_t lo, hi; } uni_blocks[] = {
  {"basiclatin",0x0000,0x007F}, {"latinsupplement",0x0080,0x00FF},
  {"latinextendeda",0x0100,0x017F}, {"latinextendedb",0x0180,0x024F},
  {"ipaextensions",0x0250,0x02AF}, {"spacingmodifierletters",0x02B0,0x02FF},
  {"combiningdiacriticalmarks",0x0300,0x036F}, {"greekandcoptic",0x0370,0x03FF},
  {"greek",0x0370,0x03FF}, {"cyrillic",0x0400,0x04FF},
  {"cyrillicsupplement",0x0500,0x052F}, {"armenian",0x0530,0x058F},
  {"hebrew",0x0590,0x05FF}, {"arabic",0x0600,0x06FF},
  {"arabicsupplement",0x0750,0x077F}, {"syriac",0x0700,0x074F},
  {"thaana",0x0780,0x07BF}, {"nko",0x07C0,0x07FF},
  {"devanagari",0x0900,0x097F}, {"bengali",0x0980,0x09FF},
  {"gurmukhi",0x0A00,0x0A7F}, {"gujarati",0x0A80,0x0AFF},
  {"oriya",0x0B00,0x0B7F}, {"tamil",0x0B80,0x0BFF},
  {"telugu",0x0C00,0x0C7F}, {"kannada",0x0C80,0x0CFF},
  {"malayalam",0x0D00,0x0D7F}, {"sinhala",0x0D80,0x0DFF},
  {"thai",0x0E00,0x0E7F}, {"lao",0x0E80,0x0EFF},
  {"tibetan",0x0F00,0x0FFF}, {"myanmar",0x1000,0x109F},
  {"georgian",0x10A0,0x10FF}, {"hanguljamo",0x1100,0x11FF},
  {"ethiopic",0x1200,0x137F}, {"cherokee",0x13A0,0x13FF},
  {"ogham",0x1680,0x169F}, {"runic",0x16A0,0x16FF},
  {"khmer",0x1780,0x17FF}, {"mongolian",0x1800,0x18AF},
  {"limbu",0x1900,0x194F}, {"taile",0x1950,0x197F},
  {"newtailue",0x1980,0x19DF}, {"buginese",0x1A00,0x1A1F},
  {"balinese",0x1B00,0x1B7F}, {"sundanese",0x1B80,0x1BBF},
  {"batak",0x1BC0,0x1BFF}, {"lepcha",0x1C00,0x1C4F},
  {"olchiki",0x1C50,0x1C7F}, {"phoneticextensions",0x1D00,0x1D7F},
  {"latinextendedadditional",0x1E00,0x1EFF}, {"greekextended",0x1F00,0x1FFF},
  {"generalpunctuation",0x2000,0x206F}, {"superscriptsandsubscripts",0x2070,0x209F},
  {"currencysymbols",0x20A0,0x20CF}, {"letterlikesymbols",0x2100,0x214F},
  {"numberforms",0x2150,0x218F}, {"arrows",0x2190,0x21FF},
  {"mathematicaloperators",0x2200,0x22FF}, {"miscellaneoustechnical",0x2300,0x23FF},
  {"boxdrawing",0x2500,0x257F}, {"blockelements",0x2580,0x259F},
  {"geometricshapes",0x25A0,0x25FF}, {"miscellaneoussymbols",0x2600,0x26FF},
  {"dingbats",0x2700,0x27BF}, {"braillepatterns",0x2800,0x28FF},
  {"cjkradicalssupplement",0x2E80,0x2EFF}, {"kangxiradicals",0x2F00,0x2FDF},
  {"cjksymbolsandpunctuation",0x3000,0x303F}, {"hiragana",0x3040,0x309F},
  {"katakana",0x30A0,0x30FF}, {"bopomofo",0x3100,0x312F},
  {"hangulcompatibilityjamo",0x3130,0x318F}, {"kanbun",0x3190,0x319F},
  {"bopomofoextended",0x31A0,0x31BF}, {"cjkstrokes",0x31C0,0x31EF},
  {"katakanaphoneticextensions",0x31F0,0x31FF},
  {"enclosedcjklettersandmonths",0x3200,0x32FF},
  {"cjkcompatibility",0x3300,0x33FF},
  {"cjkunifiedideographsextensiona",0x3400,0x4DBF},
  {"yijinghexagramsymbols",0x4DC0,0x4DFF},
  {"cjkunifiedideographs",0x4E00,0x9FFF},
  {"yisyllables",0xA000,0xA48F}, {"yiradicals",0xA490,0xA4CF},
  {"hangulsyllables",0xAC00,0xD7AF}, {"hanguljamoextendeda",0xA960,0xA97F},
  {"hanguljamoextendedb",0xD7B0,0xD7FF},
  {"highsurrogates",0xD800,0xDB7F}, {"highprivateusesurrogates",0xDB80,0xDBFF},
  {"lowsurrogates",0xDC00,0xDFFF}, {"privateusearea",0xE000,0xF8FF},
  {"cjkcompatibilityideographs",0xF900,0xFAFF},
  {"alphabeticpresentationforms",0xFB00,0xFB4F},
  {"arabicpresentationformsa",0xFB50,0xFDFF},
  {"variationselectors",0xFE00,0xFE0F},
  {"verticalforms",0xFE10,0xFE1F}, {"combininghalfmarks",0xFE20,0xFE2F},
  {"cjkcompatibilityforms",0xFE30,0xFE4F},
  {"smallformvariants",0xFE50,0xFE6F},
  {"arabicpresentationformsb",0xFE70,0xFEFF},
  {"halfwidthandfullwidthforms",0xFF00,0xFFEF},
  {"specials",0xFFF0,0xFFFF},
  {"linearbsyllabary",0x10000,0x1007F}, {"linearbideograms",0x10080,0x100FF},
  {"aegeannumbers",0x10100,0x1013F}, {"ancientgreeknumbers",0x10140,0x1018F},
  {"ancientgreekmusicalnotation",0x1D200,0x1D24F},
  {"musicalsymbols",0x1D100,0x1D1FF},
  {"mathematicalalphanumericsymbols",0x1D400,0x1D7FF},
  {"emoticons",0x1F600,0x1F64F},
  {"miscellaneoussymbolsandpictographs",0x1F300,0x1F5FF},
  {"transportandmapsymbols",0x1F680,0x1F6FF},
  {"supplementalsymbolsandpictographs",0x1F900,0x1F9FF},
  {"cjkunifiedideographsextensionb",0x20000,0x2A6DF},
  {"cjkunifiedideographsextensionc",0x2A700,0x2B73F},
  {"cjkunifiedideographsextensiond",0x2B740,0x2B81F},
  {"cjkcompatibilityideographssupplement",0x2F800,0x2FA1F},
  {NULL,0,0}
};

/* ---------------------------------------------------------------- parser */

static ReNode *node(int type) {
  ReNode *n = (ReNode *)GC_MALLOC(sizeof(ReNode));
  n->type = type;
  n->min = 1;
  n->max = 1;
  n->group = -1;
  return n;
}

static void addRangeNode(ReNode *cls, uint32_t lo, uint32_t hi) {
  if (lo > hi) return;
  ReRange *r = (ReRange *)GC_MALLOC(sizeof(ReRange));
  r->lo = lo;
  r->hi = hi;
  r->next = cls->ranges;
  cls->ranges = r;
}

static void addClassPred(ReNode *cls, int kind, int neg) {
  UniPred *p = (UniPred *)GC_MALLOC(sizeof(UniPred));
  p->kind = kind;
  p->neg = neg;
  p->next = cls->preds;
  cls->preds = p;
}

static int peek(Parser *ps) { return ps->i < ps->n ? ps->p[ps->i] : -1; }
static int take(Parser *ps) { return ps->i < ps->n ? ps->p[ps->i++] : -1; }
static uint32_t takeCodepoint(Parser *ps) {
  uint32_t c = (uint32_t)take(ps);
  if (c >= 0xD800 && c <= 0xDBFF && ps->i < ps->n) {
    uint32_t d = ps->p[ps->i];
    if (d >= 0xDC00 && d <= 0xDFFF) {
      ps->i++;
      return 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00);
    }
  }
  return c;
}

static void skipIgnorable(Parser *ps) {
  if (!(ps->flags & FLAG_COMMENTS)) return;
  for (;;) {
    while (ps->i < ps->n) {
      uint16_t c = ps->p[ps->i];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == 0x0b) ps->i++;
      else break;
    }
    if (ps->i < ps->n && ps->p[ps->i] == '#') {
      while (ps->i < ps->n && ps->p[ps->i] != '\n' && ps->p[ps->i] != '\r') ps->i++;
      continue;
    }
    break;
  }
}

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static ReNode *parseAlt(Parser *ps);
static ReNode *buildLiteralSequence(const uint16_t *src, int len, int flags);

static int parseEscapeChar(Parser *ps, uint32_t *out) {
  int c = take(ps);
  switch (c) {
    case 'n': *out = '\n'; return 0;
    case 'r': *out = '\r'; return 0;
    case 't': *out = '\t'; return 0;
    case 'f': *out = '\f'; return 0;
    case 'e': *out = 27; return 0;
    case 'a': *out = 7; return 0;
    case 'x': {
      if (peek(ps) == '{') {
        take(ps);
        uint32_t v = 0;
        while (peek(ps) != -1 && peek(ps) != '}') {
          int h = hexval(peek(ps));
          if (h < 0) break;
          v = v * 16 + (uint32_t)h;
          take(ps);
        }
        if (peek(ps) == '}') take(ps);
        *out = v;
        return 0;
      }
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
    case 'c': {
      int ch = take(ps);
      *out = (uint32_t)(ch & 0x1f);
      return 0;
    }
    default:
      *out = (uint32_t)c;
      return 0;
  }
}

static UniPred *makePred(int kind, int neg) {
  UniPred *p = (UniPred *)GC_MALLOC(sizeof(UniPred));
  p->kind = kind;
  p->neg = neg;
  return p;
}

static const UniNamedSet *find_named_set(const UniNamedSet *sets, int count, const char *norm) {
  for (int i = 0; i < count; i++) {
    char tmp[128];
    norm_name(sets[i].name, tmp, sizeof(tmp));
    if (strcmp(tmp, norm) == 0) return &sets[i];
  }
  return NULL;
}

static void setPredCat(UniPred *p, const char *spec) {
  strncpy(p->cat, spec, 3);
  p->cat[3] = 0;
}

/* Build predicate for \p{name}. Returns NULL if unrecognized. */
static UniPred *predForProperty(Parser *ps, const char *norm, int neg) {
  char buff[128];
  strncpy(buff, norm, sizeof(buff) - 1);
  buff[sizeof(buff) - 1] = 0;

  const char *eq = strchr(buff, '=');
  if (eq) {
    char lhs[64];
    int llen = (int)(eq - buff);
    if (llen >= (int)sizeof(lhs)) llen = (int)sizeof(lhs) - 1;
    memcpy(lhs, buff, (size_t)llen);
    lhs[llen] = 0;
    const char *rhs = eq + 1;
    if (strcmp(lhs, "gc") == 0 || strcmp(lhs, "generalcategory") == 0) {
      UniPred *p = makePred(UP_CAT, neg);
      setPredCat(p, canonical_cat_spec(rhs));
      return p;
    }
    if (strcmp(lhs, "sc") == 0 || strcmp(lhs, "script") == 0) {
      const UniNamedSet *s = find_named_set(uni_script_sets, uni_script_set_count, rhs);
      if (s) { UniPred *p = makePred(UP_SCRIPT, neg); p->set = s; return p; }
      return NULL;
    }
    if (strcmp(lhs, "blk") == 0 || strcmp(lhs, "block") == 0 || strcmp(lhs, "inblock") == 0) {
      const char *b = rhs;
      for (int i = 0; uni_blocks[i].name; i++) {
        if (strcmp(uni_blocks[i].name, b) == 0) {
          UniPred *p = makePred(UP_BLOCK, neg);
          p->lo = uni_blocks[i].lo; p->hi = uni_blocks[i].hi;
          return p;
        }
      }
      return NULL;
    }
  }

  /* POSIX classes: ASCII unless UNICODE_CHARACTER_CLASS is active. */
  int ucc = (ps->flags & FLAG_UNICODE_CHARACTER_CLASS) != 0;
  if (strcmp(buff, "lower") == 0) return makePred(ucc ? UP_UNI_LOWER : UP_ASCII_LOWER, neg);
  if (strcmp(buff, "upper") == 0) return makePred(ucc ? UP_UNI_UPPER : UP_ASCII_UPPER, neg);
  if (strcmp(buff, "ascii") == 0) return makePred(UP_ASCII_ASCII, neg);
  if (strcmp(buff, "alpha") == 0) return makePred(ucc ? UP_UNI_ALPHA : UP_ASCII_ALPHA, neg);
  if (strcmp(buff, "digit") == 0) return makePred(ucc ? UP_UNI_DIGIT : UP_ASCII_DIGIT, neg);
  if (strcmp(buff, "alnum") == 0) return makePred(ucc ? UP_UNI_ALNUM : UP_ASCII_ALNUM, neg);
  if (strcmp(buff, "punct") == 0) return makePred(ucc ? UP_UNI_PUNCT : UP_ASCII_PUNCT, neg);
  if (strcmp(buff, "graph") == 0) return makePred(ucc ? UP_UNI_GRAPH : UP_ASCII_GRAPH, neg);
  if (strcmp(buff, "print") == 0) return makePred(ucc ? UP_UNI_PRINT : UP_ASCII_PRINT, neg);
  if (strcmp(buff, "blank") == 0) return makePred(ucc ? UP_UNI_BLANK : UP_ASCII_BLANK, neg);
  if (strcmp(buff, "cntrl") == 0) return makePred(ucc ? UP_UNI_CNTRL : UP_ASCII_CNTRL, neg);
  if (strcmp(buff, "xdigit") == 0) return makePred(ucc ? UP_UNI_XDIGIT : UP_ASCII_XDIGIT, neg);
  if (strcmp(buff, "space") == 0) return makePred(ucc ? UP_UNI_SPACE : UP_ASCII_SPACE, neg);

  if (strcmp(buff, "javalowercase") == 0) return makePred(UP_UNI_LOWER, neg);
  if (strcmp(buff, "javauppercase") == 0) return makePred(UP_UNI_UPPER, neg);
  if (strcmp(buff, "javawhitespace") == 0) return makePred(UP_UNI_SPACE, neg);
  if (strcmp(buff, "javadigit") == 0) return makePred(UP_UNI_DIGIT, neg);
  if (strcmp(buff, "javaletter") == 0) {
    UniPred *p = makePred(UP_CAT, neg); setPredCat(p, "l"); return p;
  }
  if (strcmp(buff, "javaletterordigit") == 0) return makePred(UP_UNI_ALNUM, neg);
  if (strcmp(buff, "javaideographic") == 0) {
    UniPred *p = makePred(UP_CAT, neg); setPredCat(p, "lo");
    // Ideographic isn't all Lo; use property if available below
    const UniNamedSet *s = find_named_set(uni_prop_sets, uni_prop_set_count, "ideographic");
    if (s) { p = makePred(UP_PROP, neg); p->set = s; }
    return p;
  }
  if (strcmp(buff, "javamirrored") == 0) return makePred(UP_JAVA_MIRRORED, neg);

  /* IsXxx and direct script/block/property/category names. */
  const char *name = buff;
  if (name[0] == 'i' && name[1] == 's') name += 2;
  if (name[0] == 'i' && name[1] == 'n' && name[2]) {
    for (int i = 0; uni_blocks[i].name; i++) {
      if (strcmp(uni_blocks[i].name, name + 2) == 0) {
        UniPred *p = makePred(UP_BLOCK, neg);
        p->lo = uni_blocks[i].lo; p->hi = uni_blocks[i].hi;
        return p;
      }
    }
  }
  /* Composed binary properties. */
  if (strcmp(name, "alphabetic") == 0 || strcmp(name, "letter") == 0) {
    if (strcmp(name, "letter") == 0) { UniPred *p = makePred(UP_CAT, neg); setPredCat(p, "l"); return p; }
    return makePred(UP_UNI_ALPHA, neg);
  }
  if (strcmp(name, "lowercase") == 0) return makePred(UP_UNI_LOWER, neg);
  if (strcmp(name, "uppercase") == 0) return makePred(UP_UNI_UPPER, neg);
  if (strcmp(name, "whitespace") == 0 || strcmp(name, "space") == 0) return makePred(UP_UNI_SPACE, neg);
  if (strcmp(name, "titlecase") == 0) { UniPred *p = makePred(UP_CAT, neg); setPredCat(p, "lt"); return p; }
  if (strcmp(name, "digit") == 0) return makePred(UP_UNI_DIGIT, neg);
  if (strcmp(name, "alnum") == 0) return makePred(UP_UNI_ALNUM, neg);
  if (strcmp(name, "punct") == 0 || strcmp(name, "punctuation") == 0) {
    UniPred *p = makePred(UP_CAT, neg); setPredCat(p, "p"); return p;
  }
  if (strcmp(name, "control") == 0 || strcmp(name, "cntrl") == 0) {
    UniPred *p = makePred(UP_CAT, neg); setPredCat(p, "cc"); return p;
  }
  if (strcmp(name, "ascii") == 0) return makePred(UP_ASCII_ASCII, neg);
  if (strcmp(name, "alpha") == 0) return makePred(UP_UNI_ALPHA, neg);
  if (strcmp(name, "lower") == 0) return makePred(UP_UNI_LOWER, neg);
  if (strcmp(name, "upper") == 0) return makePred(UP_UNI_UPPER, neg);
  if (strcmp(name, "ideographic") == 0) {
    const UniNamedSet *s = find_named_set(uni_prop_sets, uni_prop_set_count, "ideographic");
    if (s) { UniPred *p = makePred(UP_PROP, neg); p->set = s; return p; }
  }
  if (strcmp(name, "joincontrol") == 0) {
    const UniNamedSet *s = find_named_set(uni_prop_sets, uni_prop_set_count, "joincontrol");
    if (s) { UniPred *p = makePred(UP_PROP, neg); p->set = s; return p; }
  }

  /* Script names */
  {
    const UniNamedSet *s = find_named_set(uni_script_sets, uni_script_set_count, name);
    if (s) { UniPred *p = makePred(UP_SCRIPT, neg); p->set = s; return p; }
  }
  /* General properties */
  {
    const UniNamedSet *s = find_named_set(uni_prop_sets, uni_prop_set_count, name);
    if (s) { UniPred *p = makePred(UP_PROP, neg); p->set = s; return p; }
  }
  /* Blocks (also accepted without the In prefix, e.g. IsBasicLatin) */
  {
    for (int i = 0; uni_blocks[i].name; i++) {
      if (strcmp(uni_blocks[i].name, name) == 0) {
        UniPred *p = makePred(UP_BLOCK, neg);
        p->lo = uni_blocks[i].lo; p->hi = uni_blocks[i].hi;
        return p;
      }
    }
  }
  /* Categories */
  {
    char cat[8];
    strncpy(cat, canonical_cat_spec(name), sizeof(cat) - 1);
    cat[sizeof(cat) - 1] = 0;
    int ok = (strlen(cat) == 1 &&
              strchr("clmnpsz", lower_ascii(cat[0])) != NULL) ||
             (strlen(cat) == 2 && strchr("clmnpsz", lower_ascii(cat[0])) != NULL &&
              lower_ascii(cat[1]) >= 'a' && lower_ascii(cat[1]) <= 'z');
    if (ok) { UniPred *p = makePred(UP_CAT, neg); setPredCat(p, cat); return p; }
  }
  return NULL;
}

static UniPred *parsePropertyEscape(Parser *ps, int neg) {
  uint16_t buf[128];
  int blen = 0;
  if (peek(ps) == '{') {
    take(ps);
    while (peek(ps) != -1 && peek(ps) != '}') {
      int c = take(ps);
      if (blen < (int)(sizeof(buf) / sizeof(buf[0]))) buf[blen++] = (uint16_t)c;
    }
    if (peek(ps) == '}') take(ps);
  } else {
    int c = take(ps);
    if (c != -1) buf[blen++] = (uint16_t)c;
  }
  char norm[128];
  norm_name_u16(buf, blen, norm, sizeof(norm));
  return predForProperty(ps, norm, neg);
}

static ReNode *classEscapeNode(Parser *ps, int e) {
  ReNode *cls = node(N_CLASS);
  int ucc = (ps->flags & FLAG_UNICODE_CHARACTER_CLASS) != 0;
  switch (e) {
    case 'd': addClassPred(cls, ucc ? UP_DIGIT_UNI : UP_DIGIT_ASCII, 0); break;
    case 'D': addClassPred(cls, ucc ? UP_DIGIT_UNI : UP_DIGIT_ASCII, 1); break;
    case 'w': addClassPred(cls, ucc ? UP_WORD_UNI : UP_WORD_ASCII, 0); break;
    case 'W': addClassPred(cls, ucc ? UP_WORD_UNI : UP_WORD_ASCII, 1); break;
    case 's': addClassPred(cls, ucc ? UP_SPACE_UNI : UP_SPACE_ASCII, 0); break;
    case 'S': addClassPred(cls, ucc ? UP_SPACE_UNI : UP_SPACE_ASCII, 1); break;
    case 'h': {
      static const uint32_t hs[] = {0x0009,0x0020,0x00A0,0x1680,0x180E,0x2000,0x2001,0x2002,0x2003,0x2004,0x2005,0x2006,0x2007,0x2008,0x2009,0x200A,0x202F,0x205F,0x3000};
      for (size_t i = 0; i < sizeof(hs)/sizeof(hs[0]); i++) addRangeNode(cls, hs[i], hs[i]);
      break;
    }
    case 'H': {
      UniPred *p = makePred(UP_ASCII_SPACE, 0);
      (void)p;
      // approximated with horizontal whitespace ranges + neg
      static const uint32_t hs[] = {0x0009,0x0020,0x00A0,0x1680,0x180E,0x2000,0x2001,0x2002,0x2003,0x2004,0x2005,0x2006,0x2007,0x2008,0x2009,0x200A,0x202F,0x205F,0x3000};
      for (size_t i = 0; i < sizeof(hs)/sizeof(hs[0]); i++) addRangeNode(cls, hs[i], hs[i]);
      cls->neg = 1;
      break;
    }
    case 'v': {
      static const uint32_t vs[] = {0x000A,0x000B,0x000C,0x000D,0x0085,0x2028,0x2029};
      for (size_t i = 0; i < sizeof(vs)/sizeof(vs[0]); i++) addRangeNode(cls, vs[i], vs[i]);
      break;
    }
    case 'V': {
      static const uint32_t vs[] = {0x000A,0x000B,0x000C,0x000D,0x0085,0x2028,0x2029};
      for (size_t i = 0; i < sizeof(vs)/sizeof(vs[0]); i++) addRangeNode(cls, vs[i], vs[i]);
      cls->neg = 1;
      break;
    }
    case 'R': {
      // Any Unicode linebreak sequence: approximate CRLF, LF, CR, NEL, LS, PS.
      ReNode *a = node(N_CLASS);
      addRangeNode(a, '\n', '\n'); addRangeNode(a, '\r', '\r');
      addRangeNode(a, 0x85, 0x85); addRangeNode(a, 0x2028, 0x2029);
      ReNode *crlf = node(N_SEQ);
      ReNode *cr = node(N_CHAR); cr->ch = '\r'; cr->flags = ps->flags;
      ReNode *lf = node(N_CHAR); lf->ch = '\n'; lf->flags = ps->flags;
      crlf->a = cr; crlf->b = lf;
      ReNode *alt = node(N_ALT);
      alt->a = crlf; alt->b = a;
      return alt;
    }
    default: {
      uint32_t v = 0;
      // caller consumed backslash but not this char; parse from e manually
      // handle common \x, \u already via helper with synthesized? Use direct.
      if (e == 'x' || e == 'u' || e == 'c' || e == 'n' || e == 'r' || e == 't' || e == 'f' || e == 'e' || e == 'a') {
        // back up one char and let parseEscapeChar consume it
        ps->i--;
        parseEscapeChar(ps, &v);
      } else {
        v = (uint32_t)e;
      }
      ReNode *ch = node(N_CHAR);
      ch->ch = v;
      ch->flags = ps->flags;
      return ch;
    }
  }
  cls->flags = ps->flags;
  return cls;
}

static ReNode *parseCharClass(Parser *ps);

static void copyClassParts(ReNode *dst, ReNode *src) {
  for (ReRange *r = src->ranges; r; r = r->next) addRangeNode(dst, r->lo, r->hi);
  for (UniPred *p = src->preds; p; p = p->next) {
    UniPred *cp = (UniPred *)GC_MALLOC(sizeof(UniPred));
    *cp = *p; cp->next = dst->preds; dst->preds = cp;
  }
}

static void parseClassItems(Parser *ps, ReNode *cls, int *pfirst) {
  for (;;) {
    if (ps->flags & FLAG_COMMENTS) skipIgnorable(ps);
    int c = peek(ps);
    if (c == -1) break;
    if (c == ']' && !*pfirst) break;
    if (c == '&' && ps->i + 1 < ps->n && ps->p[ps->i + 1] == '&') break;
    *pfirst = 0;
    int isClass = 0;
    uint32_t lo = 0;
    if (c == '\\') {
      take(ps);
      int e = peek(ps);
      if (e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' || e == 'S' ||
          e == 'h' || e == 'H' || e == 'v' || e == 'V') {
        take(ps);
        ReNode *sub = classEscapeNode(ps, e);
        if (sub->type == N_CLASS) {
          copyClassParts(cls, sub);
          if (sub->neg) cls->neg = !cls->neg;
        }
        isClass = 1;
      } else if (e == 'p' || e == 'P') {
        take(ps);
        UniPred *p = parsePropertyEscape(ps, e == 'P');
        if (p) { p->next = cls->preds; cls->preds = p; }
        isClass = 1;
      } else if (e == 'b') {
        take(ps);
        lo = 8;
      } else if (e == 'Q') {
        take(ps);
        while (peek(ps) != -1) {
          if (peek(ps) == '\\' && ps->i + 1 < ps->n && ps->p[ps->i + 1] == 'E') {
            ps->i += 2;
            break;
          }
          uint32_t qc = takeCodepoint(ps);
          addRangeNode(cls, qc, qc);
        }
        isClass = 1;
      } else {
        if (parseEscapeChar(ps, &lo) != 0) lo = 0;
      }
    } else if (c == '[') {
      take(ps);
      ReNode *sub = parseCharClass(ps);
      copyClassParts(cls, sub);
      isClass = 1;
    } else {
      lo = takeCodepoint(ps);
    }
    if (isClass) continue;
    if (peek(ps) == '-' && ps->i + 1 < ps->n && ps->p[ps->i + 1] != ']' &&
        !(ps->p[ps->i + 1] == '&' && ps->i + 2 < ps->n && ps->p[ps->i + 2] == '&')) {
      take(ps);
      uint32_t hi = 0;
      if (peek(ps) == '\\') {
        take(ps);
        int e = peek(ps);
        if (e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' || e == 'S' ||
            e == 'p' || e == 'P' || e == 'h' || e == 'H' || e == 'v' || e == 'V') {
          addRangeNode(cls, lo, lo);
          addRangeNode(cls, '-', '-');
          continue;
        }
        parseEscapeChar(ps, &hi);
      } else {
        hi = takeCodepoint(ps);
      }
      addRangeNode(cls, lo, hi);
    } else {
      addRangeNode(cls, lo, lo);
    }
  }
}

static ReNode *parseCharClass(Parser *ps) {
  // '[' consumed by caller
  ReNode *cls = node(N_CLASS);
  cls->flags = ps->flags;
  if (peek(ps) == '^') { take(ps); cls->neg = 1; }
  int first = 1;
  ReNode *cur = cls;
  for (;;) {
    parseClassItems(ps, cur, &first);
    if (peek(ps) == '&' && ps->i + 1 < ps->n && ps->p[ps->i + 1] == '&') {
      take(ps); take(ps);
      ReNode *right;
      int rfirst = 1;
      if (peek(ps) == '[') {
        take(ps);
        right = parseCharClass(ps);
      } else {
        right = node(N_CLASS);
        right->flags = ps->flags;
        parseClassItems(ps, right, &rfirst);
      }
      ReNode *inter = node(N_CLASS_INT);
      inter->flags = ps->flags;
      inter->a = cur;
      inter->b = right;
      cur = inter;
      first = 0;
      continue;
    }
    if (peek(ps) == ']') { take(ps); break; }
    if (peek(ps) == -1) break;
    // Safety: consume unknown token to avoid an infinite loop.
    if (peek(ps) == '&') { take(ps); continue; }
    break;
  }
  return cur;
}

static ReNode *parseQuoted(Parser *ps) {
  // \Q consumed
  uint16_t *buf = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(ps->n + 1));
  int len = 0;
  while (peek(ps) != -1) {
    if (peek(ps) == '\\' && ps->i + 1 < ps->n && ps->p[ps->i + 1] == 'E') {
      ps->i += 2;
      break;
    }
    buf[len++] = (uint16_t)take(ps);
  }
  ReNode *n = node(N_QUOTED);
  n->flags = ps->flags;
  n->qtext = buf;
  n->qlen = len;
  return n;
}

static void addName(JcPattern *p, const uint16_t *name, int len, int group) {
  if (p->nnames == p->capnames) {
    int cap = p->capnames ? p->capnames * 2 : 8;
    NameEntry *arr = (NameEntry *)GC_MALLOC(sizeof(NameEntry) * (size_t)cap);
    if (p->names && p->nnames) memcpy(arr, p->names, sizeof(NameEntry) * (size_t)p->nnames);
    p->names = arr;
    p->capnames = cap;
  }
  uint16_t *copy = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len) memcpy(copy, name, sizeof(uint16_t) * (size_t)len);
  copy[len] = 0;
  p->names[p->nnames].name = copy;
  p->names[p->nnames].len = len;
  p->names[p->nnames].group = group;
  p->nnames++;
}

static int flagBit(int c) {
  switch (c) {
    case 'd': return FLAG_UNIX_LINES;
    case 'i': return FLAG_CASE_INSENSITIVE;
    case 'x': return FLAG_COMMENTS;
    case 'm': return FLAG_MULTILINE;
    case 's': return FLAG_DOTALL;
    case 'u': return FLAG_UNICODE_CASE;
    case 'U': return FLAG_UNICODE_CHARACTER_CLASS | FLAG_UNICODE_CASE;
    case 'c': return FLAG_CANON_EQ;
  }
  return 0;
}

static ReNode *parseAtom(Parser *ps) {
  skipIgnorable(ps);
  int c = peek(ps);
  if (c == -1 || c == ')' || c == '|') return NULL;
  take(ps);
  switch (c) {
    case '(': {
      int outerFlags = ps->flags;
      if (peek(ps) == '?') {
        take(ps);
        int q = peek(ps);
        if (q == ':') {
          take(ps);
          ReNode *inner = parseAlt(ps);
          if (peek(ps) == ')') take(ps);
          ps->flags = outerFlags;
          return inner ? inner : node(N_EMPTY);
        }
        if (q == '=' || q == '!') {
          take(ps);
          ReNode *inner = parseAlt(ps);
          if (peek(ps) == ')') take(ps);
          ps->flags = outerFlags;
          ReNode *n = node(N_LOOK);
          n->flags = outerFlags;
          n->lookBehind = 0;
          n->lookNeg = (q == '!');
          n->a = inner ? inner : node(N_EMPTY);
          return n;
        }
        if (q == '<') {
          take(ps);
          int q2 = peek(ps);
          if (q2 == '=' || q2 == '!') {
            take(ps);
            ReNode *inner = parseAlt(ps);
            if (peek(ps) == ')') take(ps);
            ps->flags = outerFlags;
            ReNode *n = node(N_LOOK);
            n->flags = outerFlags;
            n->lookBehind = 1;
            n->lookNeg = (q2 == '!');
            n->a = inner ? inner : node(N_EMPTY);
            return n;
          }
          // named group
          uint16_t name[128];
          int nlen = 0;
          while (peek(ps) != -1 && peek(ps) != '>' && nlen < 127) name[nlen++] = (uint16_t)take(ps);
          if (peek(ps) == '>') take(ps);
          int idx = ++ps->pat->ngroups;
          addName(ps->pat, name, nlen, idx);
          ReNode *inner = parseAlt(ps);
          if (peek(ps) == ')') take(ps);
          ps->flags = outerFlags;
          ReNode *g = node(N_GROUP);
          g->group = idx;
          g->a = inner ? inner : node(N_EMPTY);
          return g;
        }
        if (q == '>') {
          take(ps);
          ReNode *inner = parseAlt(ps);
          if (peek(ps) == ')') take(ps);
          ps->flags = outerFlags;
          ReNode *n = node(N_ATOMIC);
          n->a = inner ? inner : node(N_EMPTY);
          return n;
        }
        if (q == '#') {
          take(ps);
          while (peek(ps) != -1 && peek(ps) != ')') take(ps);
          if (peek(ps) == ')') take(ps);
          ReNode *n = node(N_EMPTY);
          n->flags = outerFlags;
          return n;
        }
        // embedded flags: (?imsx-imsx) or (?imsx-imsx:...)
        int set = 0, clear = 0, any = 0, neg = 0;
        while (peek(ps) != -1) {
          int ch = peek(ps);
          if (ch == '-') { take(ps); neg = 1; continue; }
          int bit = flagBit(ch);
          if (!bit) break;
          take(ps);
          any = 1;
          if (neg) clear |= bit; else set |= bit;
        }
        if (any && (peek(ps) == ':' || peek(ps) == ')')) {
          int newFlags = (ps->flags | set) & ~clear;
          if (peek(ps) == ':') {
            take(ps);
            ps->flags = newFlags;
            ReNode *inner = parseAlt(ps);
            if (peek(ps) == ')') take(ps);
            ps->flags = outerFlags;
            return inner ? inner : node(N_EMPTY);
          }
          take(ps);
          ps->flags = newFlags;
          ReNode *n = node(N_EMPTY);
          n->flags = newFlags;
          return n;
        }
        // Unknown (?...) form: parse as noncapturing group.
        ReNode *inner = parseAlt(ps);
        if (peek(ps) == ')') take(ps);
        ps->flags = outerFlags;
        return inner ? inner : node(N_EMPTY);
      }
      int idx = ++ps->pat->ngroups;
      ReNode *inner = parseAlt(ps);
      if (peek(ps) == ')') take(ps);
      ps->flags = outerFlags;
      ReNode *g = node(N_GROUP);
      g->group = idx;
      g->a = inner ? inner : node(N_EMPTY);
      return g;
    }
    case '[':
      return parseCharClass(ps);
    case '.': {
      ReNode *n = node(N_ANY);
      n->flags = ps->flags;
      return n;
    }
    case '^': {
      ReNode *n = node(N_BOL);
      n->flags = ps->flags;
      return n;
    }
    case '$': {
      ReNode *n = node(N_EOL);
      n->flags = ps->flags;
      return n;
    }
    case '\\': {
      int e = peek(ps);
      if (e == 'Q') {
        take(ps);
        return parseQuoted(ps);
      }
      if (e == 'd' || e == 'D' || e == 'w' || e == 'W' || e == 's' || e == 'S' ||
          e == 'h' || e == 'H' || e == 'v' || e == 'V' || e == 'R') {
        take(ps);
        return classEscapeNode(ps, e);
      }
      if (e == 'p' || e == 'P') {
        take(ps);
        UniPred *p = parsePropertyEscape(ps, e == 'P');
        ReNode *n = node(N_CLASS);
        n->flags = ps->flags;
        if (p) { p->next = n->preds; n->preds = p; }
        return n;
      }
      if (e == 'b' || e == 'B') {
        take(ps);
        ReNode *n = node(N_BOUND);
        n->flags = ps->flags;
        n->neg = (e == 'B');
        return n;
      }
      if (e == 'A') { take(ps); ReNode *n = node(N_BOS); n->flags = ps->flags; return n; }
      if (e == 'z') { take(ps); ReNode *n = node(N_EOS); n->flags = ps->flags; return n; }
      if (e == 'Z') { take(ps); ReNode *n = node(N_EOS_Z); n->flags = ps->flags; return n; }
      if (e == 'G') { take(ps); ReNode *n = node(N_BOS); n->flags = ps->flags; return n; }
      if (e >= '1' && e <= '9') {
        uint16_t digs[32];
        int dl = 0;
        while (peek(ps) >= '0' && peek(ps) <= '9' && dl < 31) digs[dl++] = (uint16_t)take(ps);
        ReNode *n = node(N_BACKREF);
        n->flags = ps->flags;
        n->digitLen = dl;
        n->digits = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(dl + 1));
        memcpy(n->digits, digs, sizeof(uint16_t) * (size_t)dl);
        n->digits[dl] = 0;
        return n;
      }
      if (e == '0') {
        take(ps);
        uint32_t v = 0;
        int k = 0;
        while (peek(ps) >= '0' && peek(ps) <= '7' && k < 3) {
          v = v * 8 + (uint32_t)(take(ps) - '0');
          k++;
        }
        ReNode *n = node(N_CHAR);
        n->flags = ps->flags;
        n->ch = v;
        return n;
      }
      if (e == 'k' && ps->i + 1 < ps->n && ps->p[ps->i + 1] == '<') {
        take(ps); take(ps);
        uint16_t name[128];
        int nl = 0;
        while (peek(ps) != -1 && peek(ps) != '>' && nl < 127) name[nl++] = (uint16_t)take(ps);
        if (peek(ps) == '>') take(ps);
        ReNode *n = node(N_BACKREF_NAME);
        n->flags = ps->flags;
        n->nameLen = nl;
        n->name = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(nl + 1));
        memcpy(n->name, name, sizeof(uint16_t) * (size_t)nl);
        n->name[nl] = 0;
        return n;
      }
      uint32_t v = 0;
      if (parseEscapeChar(ps, &v) != 0) return NULL;
      ReNode *n = node(N_CHAR);
      n->flags = ps->flags;
      n->ch = v;
      return n;
    }
    default: {
      uint32_t cp = (uint32_t)c;
      if (cp >= 0xD800 && cp <= 0xDBFF && peek(ps) >= 0xDC00 && peek(ps) <= 0xDFFF) {
        uint32_t d = (uint32_t)take(ps);
        cp = 0x10000 + ((cp - 0xD800) << 10) + (d - 0xDC00);
      }
      ReNode *n = node(N_CHAR);
      n->flags = ps->flags;
      n->ch = cp;
      return n;
    }
  }
}

static int quantifierStarts(Parser *ps) {
  skipIgnorable(ps);
  int c = peek(ps);
  if (c == '*' || c == '+' || c == '?') return 1;
  if (c == '{' && ps->i + 1 < ps->n && ps->p[ps->i + 1] >= '0' && ps->p[ps->i + 1] <= '9') return 1;
  return 0;
}

static ReNode *applyQuantifiers(Parser *ps, ReNode *a) {
  for (;;) {
    skipIgnorable(ps);
    int c = peek(ps);
    int min = 1, max = 1;
    int isQuant = 0;
    if (c == '*') { take(ps); min = 0; max = -1; isQuant = 1; }
    else if (c == '+') { take(ps); min = 1; max = -1; isQuant = 1; }
    else if (c == '?') { take(ps); min = 0; max = 1; isQuant = 1; }
    else if (c == '{') {
      int save = ps->i;
      take(ps);
      int n1 = 0, ok = 0;
      while (peek(ps) >= '0' && peek(ps) <= '9') { n1 = n1 * 10 + (take(ps) - '0'); ok = 1; }
      if (!ok || (peek(ps) != ',' && peek(ps) != '}')) { ps->i = save; break; }
      min = n1; max = n1;
      if (peek(ps) == ',') {
        take(ps);
        if (peek(ps) == '}') max = -1;
        else {
          int n2 = 0, ok2 = 0;
          while (peek(ps) >= '0' && peek(ps) <= '9') { n2 = n2 * 10 + (take(ps) - '0'); ok2 = 1; }
          if (!ok2) { ps->i = save; break; }
          max = n2;
        }
      }
      if (peek(ps) != '}') { ps->i = save; break; }
      take(ps);
      if (max >= 0 && max < min) max = min;
      isQuant = 1;
    } else {
      break;
    }
    if (!isQuant) break;
    int mode = MODE_GREEDY;
    if (peek(ps) == '?') { take(ps); mode = MODE_LAZY; }
    else if (peek(ps) == '+') { take(ps); mode = MODE_POSSESSIVE; }
    ReNode *s = node(N_REPEAT);
    s->a = a; s->min = min; s->max = max; s->mode = mode; s->flags = ps->flags;
    a = s;
  }
  return a;
}

static ReNode *parseRepeat(Parser *ps) {
  ReNode *a = parseAtom(ps);
  if (!a) return NULL;
  if (a->type == N_QUOTED) {
    if (!quantifierStarts(ps)) return a;
    if (a->qlen == 0) return applyQuantifiers(ps, a);
    /* Split the quoted text into code points; the final code point takes the quantifier. */
    uint32_t cp = a->qtext[0];
    int i = 1;
    ReNode *left = NULL;
    int start = 0;
    while (i <= a->qlen) {
      if (1) {
        if (cp >= 0xD800 && cp <= 0xDBFF && i < a->qlen &&
            a->qtext[i] >= 0xDC00 && a->qtext[i] <= 0xDFFF) {
          cp = 0x10000 + ((cp - 0xD800) << 10) + (a->qtext[i++] - 0xDC00);
        }
      }
      if (i >= a->qlen) {
        ReNode *last = node(N_CHAR);
        last->flags = a->flags;
        last->ch = cp;
        ReNode *lq = applyQuantifiers(ps, last);
        if (!left) return lq;
        ReNode *seq = node(N_SEQ);
        seq->a = left; seq->b = lq;
        return seq;
      }
      ReNode *ch = node(N_CHAR);
      ch->flags = a->flags;
      ch->ch = cp;
      if (!left) left = ch;
      else { ReNode *seq = node(N_SEQ); seq->a = left; seq->b = ch; left = seq; }
      cp = a->qtext[i++];
      (void)start;
    }
  }
  return applyQuantifiers(ps, a);
}

static ReNode *parseSeq(Parser *ps) {
  ReNode *left = NULL;
  for (;;) {
    skipIgnorable(ps);
    int c = peek(ps);
    if (c == -1 || c == '|' || c == ')') break;
    ReNode *r = parseRepeat(ps);
    if (!r) break;
    if (r->type == N_QUOTED) {
      ReNode *lit = buildLiteralSequence(r->qtext, r->qlen, r->flags);
      if (lit->type == N_EMPTY) {
        if (!left) left = lit;
      } else if (!left) left = lit;
      else { ReNode *seq = node(N_SEQ); seq->a = left; seq->b = lit; left = seq; }
      continue;
    }
    if (!left) left = r;
    else {
      ReNode *s = node(N_SEQ);
      s->a = left; s->b = r;
      left = s;
    }
  }
  if (!left) { ReNode *e = node(N_EMPTY); e->flags = ps->flags; return e; }
  return left;
}

static ReNode *parseAlt(Parser *ps) {
  ReNode *left = parseSeq(ps);
  for (;;) {
    skipIgnorable(ps);
    if (peek(ps) != '|') break;
    take(ps);
    ReNode *right = parseSeq(ps);
    ReNode *a = node(N_ALT);
    a->a = left; a->b = right;
    left = a;
  }
  return left;
}

static int lookupGroupName(JcPattern *p, const uint16_t *name, int len) {
  for (int i = 0; i < p->nnames; i++) {
    if (p->names[i].len == len &&
        (len == 0 || memcmp(p->names[i].name, name, sizeof(uint16_t) * (size_t)len) == 0))
      return p->names[i].group;
  }
  return -1;
}

static ReNode *resolveNode(ReNode *n, JcPattern *p) {
  if (!n) return NULL;
  n->a = resolveNode(n->a, p);
  n->b = resolveNode(n->b, p);
  if (n->type == N_BACKREF) {
    int digits[32];
    int dl = n->digitLen;
    for (int i = 0; i < dl; i++) digits[i] = n->digits[i] - '0';
    int prefix = 0;
    int used = 0;
    for (int i = 0; i < dl; i++) {
      int cand = prefix * 10 + digits[i];
      if (cand >= 1 && cand <= p->ngroups) { prefix = cand; used = i + 1; }
      else break;
    }
    if (used == 0) {
      // No group matched; turn into literal digits.
      ReNode *left = NULL;
      for (int i = 0; i < dl; i++) {
        ReNode *ch = node(N_CHAR);
        ch->flags = n->flags;
        ch->ch = (uint32_t)n->digits[i];
        if (!left) left = ch;
        else { ReNode *s = node(N_SEQ); s->a = left; s->b = ch; left = s; }
      }
      return left ? left : node(N_EMPTY);
    }
    n->group = prefix;
    if (used < dl) {
      ReNode *left = n;
      for (int i = used; i < dl; i++) {
        ReNode *ch = node(N_CHAR);
        ch->flags = n->flags;
        ch->ch = (uint32_t)n->digits[i];
        ReNode *s = node(N_SEQ);
        s->a = left; s->b = ch; left = s;
      }
      return left;
    }
  } else if (n->type == N_BACKREF_NAME) {
    n->group = lookupGroupName(p, n->name, n->nameLen);
  }
  return n;
}

static ReNode *buildLiteralSequence(const uint16_t *src, int len, int flags) {
  ReNode *left = NULL;
  for (int i = 0; i < len;) {
    uint32_t cp = src[i++];
    if (cp >= 0xD800 && cp <= 0xDBFF && i < len && src[i] >= 0xDC00 && src[i] <= 0xDFFF) {
      cp = 0x10000 + ((cp - 0xD800) << 10) + (src[i++] - 0xDC00);
    }
    ReNode *ch = node(N_CHAR);
    ch->flags = flags;
    ch->ch = cp;
    if (!left) left = ch;
    else { ReNode *s = node(N_SEQ); s->a = left; s->b = ch; left = s; }
  }
  if (!left) { ReNode *e = node(N_EMPTY); e->flags = flags; return e; }
  return left;
}

/* --------------------------------------------------------------- matching */

typedef struct State {
  const uint16_t *s;
  int len;
  int ngroups;
  int *caps;
  int steps;
} State;

enum { C_NODE = 1, C_CAPTURE_END, C_REPEAT, C_END_AT, C_ACCEPT };

typedef struct Cont {
  int kind;
  struct Cont *next;
  ReNode *node;
  int group;
  int target;
  ReNode *rep;
  int mode;
  int count;
  int prevPos;
  int *out;
} Cont;

static int matchNode(ReNode *n, int pos, State *st, Cont *cont);
static int matchCont(int pos, State *st, Cont *cont);

static int *caps_save(State *st) {
  if (st->ngroups <= 0) return NULL;
  size_t n = (size_t)(2 * (st->ngroups + 1));
  int *a = (int *)malloc(sizeof(int) * n);
  if (a) memcpy(a, st->caps, sizeof(int) * n);
  return a;
}
static void caps_restore(State *st, int *a) {
  if (!a) return;
  size_t n = (size_t)(2 * (st->ngroups + 1));
  memcpy(st->caps, a, sizeof(int) * n);
}

static int isLineTerm(uint32_t cp, int flags) {
  if (flags & FLAG_UNIX_LINES) return cp == '\n';
  return cp == '\n' || cp == '\r' || cp == 0x85 || cp == 0x2028 || cp == 0x2029;
}

static int cpLenAt(const uint16_t *s, int len, int pos) {
  if (pos < len && s[pos] >= 0xD800 && s[pos] <= 0xDBFF && pos + 1 < len &&
      s[pos + 1] >= 0xDC00 && s[pos + 1] <= 0xDFFF) return 2;
  return 1;
}
static uint32_t cpAt(const uint16_t *s, int len, int pos, int *adv) {
  if (pos >= len) { if (adv) *adv = 0; return 0; }
  uint32_t c = s[pos];
  if (c >= 0xD800 && c <= 0xDBFF && pos + 1 < len && s[pos + 1] >= 0xDC00 && s[pos + 1] <= 0xDFFF) {
    c = 0x10000 + ((c - 0xD800) << 10) + (s[pos + 1] - 0xDC00);
    if (adv) *adv = 2;
  } else if (adv) *adv = 1;
  return c;
}

static int pred_ci_eligible(UniPred *p) {
  /* ASCII predefined classes (\w, \d, \s, POSIX ASCII) are tested
     literally by Java's case-insensitive matcher; Unicode properties and
     explicit ranges participate in simple case folding. */
  switch (p->kind) {
    case UP_ASCII_LOWER: case UP_ASCII_UPPER: case UP_ASCII_ASCII:
    case UP_ASCII_ALPHA: case UP_ASCII_DIGIT: case UP_ASCII_ALNUM:
    case UP_ASCII_PUNCT: case UP_ASCII_GRAPH: case UP_ASCII_PRINT:
    case UP_ASCII_BLANK: case UP_ASCII_CNTRL: case UP_ASCII_XDIGIT:
    case UP_ASCII_SPACE: case UP_WORD_ASCII: case UP_DIGIT_ASCII:
    case UP_SPACE_ASCII: case UP_JAVA_MIRRORED:
      return 0;
  }
  return 1;
}

static int classHasRaw(ReNode *cls, uint32_t cp) {
  for (ReRange *r = cls->ranges; r; r = r->next) {
    if (cp >= r->lo && cp <= r->hi) return 1;
  }
  for (UniPred *p = cls->preds; p; p = p->next) {
    if (uni_pred_match(p, cp)) return 1;
  }
  return 0;
}

static int classHasRawCI(ReNode *cls, uint32_t cp, int unicodeCi) {
  if (classHasRaw(cls, cp)) return 1;
  for (ReRange *r = cls->ranges; r; r = r->next) {
    if (!unicodeCi) {
      uint32_t lo = (cp >= 'A' && cp <= 'Z') ? cp + 32 : cp;
      uint32_t up = (cp >= 'a' && cp <= 'z') ? cp - 32 : cp;
      if ((lo >= r->lo && lo <= r->hi) || (up >= r->lo && up <= r->hi)) return 1;
    } else {
      uint32_t lo = uni_lower(cp), up = uni_upper(cp), fo = uni_fold(cp);
      if ((lo >= r->lo && lo <= r->hi) || (up >= r->lo && up <= r->hi) ||
          (fo >= r->lo && fo <= r->hi)) return 1;
    }
  }
  if (!unicodeCi) {
    uint32_t lo = (cp >= 'A' && cp <= 'Z') ? cp + 32 : cp;
    uint32_t up = (cp >= 'a' && cp <= 'z') ? cp - 32 : cp;
    for (UniPred *p = cls->preds; p; p = p->next) {
      if (!pred_ci_eligible(p)) continue;
      if (uni_pred_match(p, lo) || uni_pred_match(p, up)) return 1;
    }
  } else {
    uint32_t lo = uni_lower(cp), up = uni_upper(cp), fo = uni_fold(cp);
    for (UniPred *p = cls->preds; p; p = p->next) {
      if (!pred_ci_eligible(p)) continue;
      if (uni_pred_match(p, lo) || uni_pred_match(p, up) || uni_pred_match(p, fo)) return 1;
    }
  }
  return 0;
}

static int classHas(ReNode *cls, uint32_t cp) {
  int hit = classHasRaw(cls, cp);
  return cls->neg ? !hit : hit;
}

static int classHasCI(ReNode *cls, uint32_t cp, int unicodeCi) {
  int hit = classHasRawCI(cls, cp, unicodeCi);
  return cls->neg ? !hit : hit;
}

static int charsEqual(uint32_t a, uint32_t b, int flags) {
  if (a == b) return 1;
  if (!(flags & FLAG_CASE_INSENSITIVE)) return 0;
  if (flags & (FLAG_UNICODE_CASE | FLAG_UNICODE_CHARACTER_CLASS)) {
    if (uni_fold(a) == uni_fold(b)) return 1;
    uint32_t ua = uni_upper(a), ub = uni_upper(b);
    if (ua == ub) return 1;
    uint32_t la = uni_lower(a), lb = uni_lower(b);
    if (la == lb) return 1;
    return uni_lower(ua) == uni_lower(ub);
  }
  if (a >= 'A' && a <= 'Z') a += 32;
  if (b >= 'A' && b <= 'Z') b += 32;
  return a == b;
}

static int classMatchFlags(ReNode *cls, uint32_t cp, int flags) {
  int ci = (flags & FLAG_CASE_INSENSITIVE) != 0;
  int unicodeCi = (flags & (FLAG_UNICODE_CASE | FLAG_UNICODE_CHARACTER_CLASS)) != 0;
  if (!ci) return classHas(cls, cp);
  return classHasCI(cls, cp, unicodeCi);
}

static int classNodeMatch(ReNode *n, uint32_t cp, int flags) {
  if (n->type == N_CLASS_INT)
    return classNodeMatch(n->a, cp, flags) && classNodeMatch(n->b, cp, flags);
  return classMatchFlags(n, cp, flags);
}

static int wordAt(State *st, int pos, int flags) {
  if (pos < 0 || pos >= st->len) return 0;
  uint32_t cp = cpAt(st->s, st->len, pos, NULL);
  if (flags & FLAG_UNICODE_CHARACTER_CLASS) return uni_word(cp);
  return ascii_word(cp);
}

static int matchRepeatImpl(ReNode *n, int mode, int count, int pos, State *st, Cont *cont, int prevPos);

static int matchNodeInner(ReNode *n, int pos, State *st, Cont *cont) {
  if (!n) return matchCont(pos, st, cont);
  switch (n->type) {
    case N_SEQ: {
      Cont c;
      memset(&c, 0, sizeof(c));
      c.kind = C_NODE; c.next = cont; c.node = n->b;
      return matchNode(n->a, pos, st, &c);
    }
    case N_ALT: {
      if (matchNode(n->a, pos, st, cont)) return 1;
      return matchNode(n->b, pos, st, cont);
    }
    case N_GROUP: {
      if (n->group <= 0) return matchNode(n->a, pos, st, cont);
      int g = n->group;
      st->caps[2 * g] = pos;
      st->caps[2 * g + 1] = -1;
      Cont c;
      memset(&c, 0, sizeof(c));
      c.kind = C_CAPTURE_END; c.next = cont; c.group = g;
      return matchNode(n->a, pos, st, &c);
    }
    case N_REPEAT: {
      if (n->mode == MODE_POSSESSIVE) {
        int endPos = -1;
        Cont acc;
        memset(&acc, 0, sizeof(acc));
        acc.kind = C_ACCEPT; acc.out = &endPos;
        if (!matchRepeatImpl(n, MODE_GREEDY, 0, pos, st, &acc, -1)) return 0;
        return matchCont(endPos, st, cont);
      }
      return matchRepeatImpl(n, n->mode, 0, pos, st, cont, -1);
    }
    case N_ATOMIC: {
      int endPos = -1;
      Cont acc;
      memset(&acc, 0, sizeof(acc));
      acc.kind = C_ACCEPT; acc.out = &endPos;
      if (!matchNode(n->a, pos, st, &acc)) return 0;
      return matchCont(endPos, st, cont);
    }
    case N_LOOK: {
      if (!n->lookBehind) {
        if (!n->lookNeg) {
          int endPos = -1;
          Cont acc;
          memset(&acc, 0, sizeof(acc));
          acc.kind = C_ACCEPT; acc.out = &endPos;
          if (!matchNode(n->a, pos, st, &acc)) return 0;
          return matchCont(pos, st, cont);
        } else {
          int endPos = -1;
          Cont acc;
          memset(&acc, 0, sizeof(acc));
          acc.kind = C_ACCEPT; acc.out = &endPos;
          if (matchNode(n->a, pos, st, &acc)) return 0;
          return matchCont(pos, st, cont);
        }
      } else {
        if (!n->lookNeg) {
          for (int start = pos; start >= 0; start--) {
            Cont endc;
            memset(&endc, 0, sizeof(endc));
            endc.kind = C_END_AT; endc.target = pos;
            if (matchNode(n->a, start, st, &endc)) {
              return matchCont(pos, st, cont);
            }
          }
          return 0;
        } else {
          for (int start = pos; start >= 0; start--) {
            Cont endc;
            memset(&endc, 0, sizeof(endc));
            endc.kind = C_END_AT; endc.target = pos;
            if (matchNode(n->a, start, st, &endc)) return 0;
          }
          return matchCont(pos, st, cont);
        }
      }
    }
    case N_CHAR: {
      if (pos >= st->len) return 0;
      int adv = 0;
      uint32_t ch = cpAt(st->s, st->len, pos, &adv);
      if (!charsEqual(ch, n->ch, n->flags)) return 0;
      return matchCont(pos + adv, st, cont);
    }
    case N_ANY: {
      if (pos >= st->len) return 0;
      int adv = cpLenAt(st->s, st->len, pos);
      uint32_t ch = cpAt(st->s, st->len, pos, NULL);
      if (!(n->flags & FLAG_DOTALL) && isLineTerm(ch, n->flags)) return 0;
      return matchCont(pos + adv, st, cont);
    }
    case N_CLASS: {
      if (pos >= st->len) return 0;
      int adv = 0;
      uint32_t ch = cpAt(st->s, st->len, pos, &adv);
      if (!classMatchFlags(n, ch, n->flags)) return 0;
      return matchCont(pos + adv, st, cont);
    }
    case N_CLASS_INT: {
      if (pos >= st->len) return 0;
      int adv = 0;
      uint32_t ch = cpAt(st->s, st->len, pos, &adv);
      if (!classNodeMatch(n, ch, n->flags)) return 0;
      return matchCont(pos + adv, st, cont);
    }
    case N_BOL: {
      int ok;
      if (n->flags & FLAG_MULTILINE) {
        if (pos == 0) ok = 1;
        else {
          uint32_t prev = st->s[pos - 1];
          ok = isLineTerm(prev, n->flags);
        }
      } else ok = (pos == 0);
      return ok ? matchCont(pos, st, cont) : 0;
    }
    case N_EOL: {
      int ok = 0;
      if (n->flags & FLAG_MULTILINE) {
        if (pos == st->len) ok = 1;
        else ok = isLineTerm(st->s[pos], n->flags);
      } else {
        if (pos == st->len) ok = 1;
        else {
          uint32_t c = st->s[pos];
          if (isLineTerm(c, n->flags)) {
            if (pos + 1 == st->len) ok = 1;
            else if (c == '\r' && st->s[pos + 1] == '\n' && pos + 2 == st->len) ok = 1;
          }
        }
      }
      return ok ? matchCont(pos, st, cont) : 0;
    }
    case N_BOS:
      return pos == 0 ? matchCont(pos, st, cont) : 0;
    case N_EOS:
      return pos == st->len ? matchCont(pos, st, cont) : 0;
    case N_EOS_Z: {
      if (pos == st->len) return matchCont(pos, st, cont);
      uint32_t c = st->s[pos];
      if (isLineTerm(c, n->flags)) {
        if (pos + 1 == st->len) return matchCont(pos, st, cont);
        if (c == '\r' && st->s[pos + 1] == '\n' && pos + 2 == st->len) return matchCont(pos, st, cont);
      }
      return 0;
    }
    case N_BOUND: {
      int left = wordAt(st, pos - 1, n->flags);
      int right = wordAt(st, pos, n->flags);
      int hit = (left != right);
      if (n->neg) hit = !hit;
      return hit ? matchCont(pos, st, cont) : 0;
    }
    case N_BACKREF: {
      int g = n->group;
      if (g <= 0 || g > st->ngroups) return 0;
      int gs = st->caps[2 * g], ge = st->caps[2 * g + 1];
      if (gs < 0 || ge < 0) return 0;
      int glen = ge - gs;
      if (pos + glen > st->len) return 0;
      for (int i = 0; i < glen; i++) {
        uint32_t a = st->s[pos + i], b = st->s[gs + i];
        if (!charsEqual(a, b, n->flags)) return 0;
      }
      return matchCont(pos + glen, st, cont);
    }
    case N_BACKREF_NAME: {
      int g = n->group;
      if (g <= 0 || g > st->ngroups) return 0;
      int gs = st->caps[2 * g], ge = st->caps[2 * g + 1];
      if (gs < 0 || ge < 0) return 0;
      int glen = ge - gs;
      if (pos + glen > st->len) return 0;
      for (int i = 0; i < glen; i++) {
        uint32_t a = st->s[pos + i], b = st->s[gs + i];
        if (!charsEqual(a, b, n->flags)) return 0;
      }
      return matchCont(pos + glen, st, cont);
    }
    case N_EMPTY:
    case N_QUOTED:
      return matchCont(pos, st, cont);
  }
  return 0;
}

static int matchNode(ReNode *n, int pos, State *st, Cont *cont) {
  if (++st->steps > 4000000) return 0;
  int *save = caps_save(st);
  int ok = matchNodeInner(n, pos, st, cont);
  if (!ok) caps_restore(st, save);
  if (save) free(save);
  return ok;
}

static int matchRepeatImpl(ReNode *n, int mode, int count, int pos, State *st, Cont *cont, int prevPos) {
  int canMore = (n->max < 0 || count < n->max);
  int zeroBlocked = (n->max < 0 && count >= n->min && prevPos == pos && prevPos >= 0);
  if (mode == MODE_GREEDY) {
    if (canMore && !zeroBlocked) {
      Cont c;
      memset(&c, 0, sizeof(c));
      c.kind = C_REPEAT; c.next = cont; c.rep = n; c.mode = mode;
      c.count = count + 1; c.prevPos = pos;
      if (matchNode(n->a, pos, st, &c)) return 1;
    }
    if (count >= n->min) return matchCont(pos, st, cont);
    return 0;
  } else { // lazy
    if (count >= n->min) {
      if (matchCont(pos, st, cont)) return 1;
    }
    if (canMore && !zeroBlocked) {
      Cont c;
      memset(&c, 0, sizeof(c));
      c.kind = C_REPEAT; c.next = cont; c.rep = n; c.mode = mode;
      c.count = count + 1; c.prevPos = pos;
      return matchNode(n->a, pos, st, &c);
    }
    return 0;
  }
}

static int matchCont(int pos, State *st, Cont *cont) {
  if (!cont) return 1;
  int *save = caps_save(st);
  int ok = 0;
  switch (cont->kind) {
    case C_NODE:
      ok = matchNode(cont->node, pos, st, cont->next);
      break;
    case C_CAPTURE_END:
      st->caps[2 * cont->group + 1] = pos;
      ok = matchCont(pos, st, cont->next);
      break;
    case C_REPEAT:
      ok = matchRepeatImpl(cont->rep, cont->mode, cont->count, pos, st, cont->next, cont->prevPos);
      break;
    case C_END_AT:
      if (pos == cont->target) ok = matchCont(pos, st, cont->next);
      break;
    case C_ACCEPT:
      if (cont->out) *(cont->out) = pos;
      ok = 1;
      break;
  }
  if (!ok) caps_restore(st, save);
  if (save) free(save);
  return ok;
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

static int64_t str_from_utf16(const uint16_t *src, int len) {
  jc_string *s = (jc_string *)GC_MALLOC(sizeof(jc_string));
  s->klass = jc_class_for_name("java/lang/String");
  s->length = len;
  s->hash = 0;
  s->chars = (uint16_t *)GC_MALLOC(sizeof(uint16_t) * (size_t)(len + 1));
  if (len && src) memcpy(s->chars, src, sizeof(uint16_t) * (size_t)len);
  s->chars[len] = 0;
  return (int64_t)(intptr_t)s;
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
  if (flags & FLAG_UNICODE_CHARACTER_CLASS) flags |= FLAG_UNICODE_CASE;
  JcPattern *p = (JcPattern *)GC_MALLOC(sizeof(JcPattern));
  p->src = src;
  p->len = len;
  p->flags = flags;
  p->ngroups = 0;
  if (flags & FLAG_LITERAL) {
    p->root = buildLiteralSequence(src, len, flags & ~FLAG_LITERAL);
  } else {
    Parser ps = {src, len, 0, flags, p, 0};
    p->root = parseAlt(&ps);
    p->flags = ps.flags;
    p->root = resolveNode(p->root, p);
  }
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
  m->patObj = pat;
  m->text = text;
  m->len = len;
  m->caps = (int *)GC_MALLOC(sizeof(int) * (size_t)(2 * (p->ngroups + 1)));
  for (int i = 0; i < 2 * (p->ngroups + 1); i++) m->caps[i] = -1;
  m->found = 0;
  m->next = 0;
  m->regionStart = 0;
  m->regionEnd = len;
  *(JcMatcher **)((char *)o + 8) = m;
  return (int64_t)(intptr_t)o;
}

int64_t jc_pattern_source(int64_t pat) {
  JcPattern *p = pattern_of(pat);
  return str_from_utf16(p->src, p->len);
}

int32_t jc_pattern_flags(int64_t pat) { return pattern_of(pat)->flags; }

int64_t jc_matcher_pattern(int64_t mo) { return matcher_of(mo)->patObj; }

static void matcher_reset_state(JcMatcher *m) {
  int n = 2 * (m->pat->ngroups + 1);
  for (int i = 0; i < n; i++) m->caps[i] = -1;
  m->found = 0;
  m->next = m->regionStart;
}

void jc_matcher_reset(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  matcher_reset_state(m);
}

void jc_matcher_reset_seq(int64_t mo, int64_t seq) {
  JcMatcher *m = matcher_of(mo);
  uint16_t *text;
  int len;
  seq_text(seq, &text, &len);
  m->text = text;
  m->len = len;
  m->regionStart = 0;
  m->regionEnd = len;
  matcher_reset_state(m);
}

int64_t jc_matcher_region(int64_t mo, int32_t start, int32_t end) {
  JcMatcher *m = matcher_of(mo);
  if (start < 0 || end < start || end > m->len) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "region out of bounds");
    return mo;
  }
  m->regionStart = start;
  m->regionEnd = end;
  matcher_reset_state(m);
  return mo;
}

int32_t jc_matcher_regionStart(int64_t mo) { return matcher_of(mo)->regionStart; }
int32_t jc_matcher_regionEnd(int64_t mo) { return matcher_of(mo)->regionEnd; }

static int run_from(JcMatcher *m, int start, int full, int *outStart, int *outEnd) {
  State st;
  st.s = m->text;
  st.len = m->regionEnd;
  st.ngroups = m->pat->ngroups;
  st.steps = 0;
  size_t ncap = (size_t)(2 * (st.ngroups + 1));
  st.caps = (int *)malloc(sizeof(int) * ncap);
  if (!st.caps) return 0;
  for (size_t i = 0; i < ncap; i++) st.caps[i] = -1;
  int endPos = -1;
  Cont acc;
  memset(&acc, 0, sizeof(acc));
  acc.kind = C_ACCEPT;
  acc.out = &endPos;
  int ok;
  if (full) {
    Cont fullc;
    memset(&fullc, 0, sizeof(fullc));
    fullc.kind = C_END_AT;
    fullc.target = m->regionEnd;
    fullc.next = &acc;
    ok = matchNode(m->pat->root, start, &st, &fullc);
  } else {
    ok = matchNode(m->pat->root, start, &st, &acc);
  }
  if (ok) {
    st.caps[0] = start;
    st.caps[1] = endPos;
    if (m->caps) memcpy(m->caps, st.caps, sizeof(int) * ncap);
    m->found = 1;
    *outStart = start;
    *outEnd = endPos;
  }
  free(st.caps);
  return ok;
}

int32_t jc_matcher_matches(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  matcher_reset_state(m);
  int s = 0, e = 0;
  if (run_from(m, m->regionStart, 1, &s, &e)) {
    m->next = e;
    return 1;
  }
  m->found = 0;
  return 0;
}

int32_t jc_matcher_lookingAt(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  matcher_reset_state(m);
  int s = 0, e = 0;
  if (run_from(m, m->regionStart, 0, &s, &e)) {
    m->next = e > s ? e : s + 1;
    return 1;
  }
  m->found = 0;
  return 0;
}

static int find_from_internal(JcMatcher *m, int from) {
  if (from < m->regionStart) from = m->regionStart;
  for (int i = from; i <= m->regionEnd;) {
    int s = 0, e = 0;
    if (run_from(m, i, 0, &s, &e)) {
      m->next = e > i ? e : i + cpLenAt(m->text, m->regionEnd, i);
      if (m->next <= i) m->next = i + 1;
      return 1;
    }
    if (i == m->regionEnd) break;
    i += cpLenAt(m->text, m->regionEnd, i);
  }
  m->found = 0;
  m->next = m->regionEnd + 1;
  return 0;
}

int32_t jc_matcher_find_from(int64_t mo, int32_t from) {
  JcMatcher *m = matcher_of(mo);
  matcher_reset_state(m);
  if (from < 0 || from > m->len) jc_throw_index(from, m->len);
  return find_from_internal(m, from);
}

int32_t jc_matcher_find(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  return find_from_internal(m, m->next);
}

int32_t jc_matcher_groupCount(int64_t mo) {
  return matcher_of(mo)->pat->ngroups;
}

static int groupIndexValue(JcMatcher *m, int g, int *start, int *end) {
  if (g < 0 || g > m->pat->ngroups) return 0;
  if (!m->found) return 0;
  int s = m->caps[2 * g], e = m->caps[2 * g + 1];
  if (s < 0 || e < 0) return 0;
  *start = s; *end = e;
  return 1;
}

int64_t jc_matcher_group_i(int64_t mo, int32_t g);

static void matcher_check_match(JcMatcher *m) {
  if (!m->found)
    jc_throw_class(jc_class_for_name("java/lang/IllegalStateException"), "No match found");
}

int64_t jc_matcher_group(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  matcher_check_match(m);
  return jc_matcher_group_i(mo, 0);
}

int64_t jc_matcher_group_i(int64_t mo, int32_t g) {
  JcMatcher *m = matcher_of(mo);
  matcher_check_match(m);
  if (g < 0 || g > m->pat->ngroups)
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "No group");
  int s, e;
  if (!groupIndexValue(m, g, &s, &e)) return 0;
  return str_from_utf16(m->text + s, e - s);
}

int64_t jc_matcher_group_name(int64_t mo, int64_t nameObj) {
  JcMatcher *m = matcher_of(mo);
  uint16_t *name;
  int len;
  seq_text(nameObj, &name, &len);
  matcher_check_match(m);
  int g = lookupGroupName(m->pat, name, len);
  if (g < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No group with name");
    return 0;
  }
  return jc_matcher_group_i(mo, g);
}

int32_t jc_matcher_start(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  matcher_check_match(m);
  int s, e;
  if (!groupIndexValue(m, 0, &s, &e)) return -1;
  return s;
}
int32_t jc_matcher_end(int64_t mo) {
  JcMatcher *m = matcher_of(mo);
  matcher_check_match(m);
  int s, e;
  if (!groupIndexValue(m, 0, &s, &e)) return -1;
  return e;
}
int32_t jc_matcher_start_i(int64_t mo, int32_t g) {
  JcMatcher *m = matcher_of(mo);
  matcher_check_match(m);
  int s, e;
  if (g < 0 || g > m->pat->ngroups) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "No group");
    return -1;
  }
  if (!groupIndexValue(m, g, &s, &e)) return -1;
  return s;
}
int32_t jc_matcher_end_i(int64_t mo, int32_t g) {
  JcMatcher *m = matcher_of(mo);
  matcher_check_match(m);
  int s, e;
  if (g < 0 || g > m->pat->ngroups) {
    jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), "No group");
    return -1;
  }
  if (!groupIndexValue(m, g, &s, &e)) return -1;
  return e;
}
int32_t jc_matcher_start_name(int64_t mo, int64_t nameObj) {
  JcMatcher *m = matcher_of(mo);
  uint16_t *name; int len;
  seq_text(nameObj, &name, &len);
  matcher_check_match(m);
  int g = lookupGroupName(m->pat, name, len);
  if (g < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No group with name");
    return -1;
  }
  return jc_matcher_start_i(mo, g);
}
int32_t jc_matcher_end_name(int64_t mo, int64_t nameObj) {
  JcMatcher *m = matcher_of(mo);
  uint16_t *name; int len;
  seq_text(nameObj, &name, &len);
  matcher_check_match(m);
  int g = lookupGroupName(m->pat, name, len);
  if (g < 0) {
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No group with name");
    return -1;
  }
  return jc_matcher_end_i(mo, g);
}

/* Append group references in a Java replacement string. */
static void append_replacement(int64_t sb, JcMatcher *m, const uint16_t *rep, int replen) {
  for (int i = 0; i < replen; i++) {
    uint16_t c = rep[i];
    if (c == '\\') {
      if (i + 1 >= replen) {
        jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                       "character to be escaped is missing");
        return;
      }
      jc_sb_append_char(sb, rep[++i]);
      continue;
    }
    if (c != '$') {
      jc_sb_append_char(sb, c);
      continue;
    }
    if (i + 1 < replen && rep[i + 1] == '{') {
      int j = i + 2;
      while (j < replen && rep[j] != '}') j++;
      int g = lookupGroupName(m->pat, rep + i + 2, j - (i + 2));
      if (g < 0) {
        jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "No group with name");
        return;
      }
      int s, e;
      if (groupIndexValue(m, g, &s, &e)) {
        for (int k = s; k < e; k++) jc_sb_append_char(sb, m->text[k]);
      }
      i = (j < replen) ? j : replen;
      continue;
    }
    int j = i + 1;
    if (j >= replen) {
      jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"),
                     "Illegal group reference: group index is missing");
      return;
    }
    if (rep[j] >= '0' && rep[j] <= '9') {
      int refNum = rep[j] - '0';
      j++;
      while (j < replen) {
        int nextDigit = rep[j] - '0';
        if (nextDigit < 0 || nextDigit > 9) break;
        int newRefNum = refNum * 10 + nextDigit;
        if (newRefNum > m->pat->ngroups) break;
        refNum = newRefNum;
        j++;
      }
      if (refNum < 0 || refNum > m->pat->ngroups) {
        char msg[40];
        snprintf(msg, sizeof(msg), "No group %d", refNum);
        jc_throw_class(jc_class_for_name("java/lang/IndexOutOfBoundsException"), msg);
        return;
      }
      int s, e;
      if (groupIndexValue(m, refNum, &s, &e))
        for (int k = s; k < e; k++) jc_sb_append_char(sb, m->text[k]);
      i = j - 1;
      continue;
    }
    jc_throw_class(jc_class_for_name("java/lang/IllegalArgumentException"), "Illegal group reference");
    return;
  }
}

static int64_t replace_with(int64_t mo, int64_t replObj, int all) {
  JcMatcher *m = matcher_of(mo);
  uint16_t *rep;
  int replen;
  seq_text(replObj, &rep, &replen);
  matcher_reset_state(m);
  int64_t out = jc_sb_new();
  int cursor = 0;
  int search = 0;
  while (search <= m->len && find_from_internal(m, search)) {
    int s = m->caps[0], e = m->caps[1];
    for (int i = cursor; i < s; i++) jc_sb_append_char(out, m->text[i]);
    append_replacement(out, m, rep, replen);
    cursor = e;
    if (e > s) search = e;
    else search = s + 1;
    if (!all) break;
  }
  for (int i = cursor; i < m->len; i++) jc_sb_append_char(out, m->text[i]);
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

int32_t jc_pattern_matches(int64_t pat, int64_t seq) {
  int64_t p = jc_pattern_compile(pat);
  int64_t m = jc_pattern_matcher(p, seq);
  return jc_matcher_matches(m);
}

int64_t jc_pattern_quote(int64_t s) {
  uint16_t *text;
  int len;
  seq_text(s, &text, &len);
  int64_t sb = jc_sb_new();
  jc_sb_append_char(sb, '\\');
  jc_sb_append_char(sb, 'Q');
  for (int i = 0; i < len; i++) jc_sb_append_char(sb, text[i]);
  jc_sb_append_char(sb, '\\');
  jc_sb_append_char(sb, 'E');
  return jc_sb_to_string(sb);
}

int64_t jc_quote_replacement(int64_t s) {
  uint16_t *text;
  int len;
  seq_text(s, &text, &len);
  int64_t sb = jc_sb_new();
  for (int i = 0; i < len; i++) {
    uint16_t c = text[i];
    if (c == '\\' || c == '$') jc_sb_append_char(sb, '\\');
    jc_sb_append_char(sb, c);
  }
  return jc_sb_to_string(sb);
}

/* -------------------------------------------------------------- splitting */

static int64_t split_impl(JcPattern *p, const uint16_t *text, int len, int32_t limit) {
  int64_t *parts = NULL;
  int n = 0, cap = 0;
  int index = 0;
  int matchLimited = limit > 0;
  int64_t matcherObj = 0;
  JcMatcher *m = NULL;
  // Create internal matcher state without allocating a Java object.
  m = (JcMatcher *)GC_MALLOC(sizeof(JcMatcher));
  m->pat = p;
  m->patObj = 0;
  m->text = (uint16_t *)text;
  m->len = len;
  m->caps = (int *)GC_MALLOC(sizeof(int) * (size_t)(2 * (p->ngroups + 1)));
  for (int i = 0; i < 2 * (p->ngroups + 1); i++) m->caps[i] = -1;
  m->found = 0;
  m->next = 0;
  m->regionStart = 0;
  m->regionEnd = len;
  (void)matcherObj;
  int search = 0;
  while (search <= len && find_from_internal(m, search)) {
    int ms = m->caps[0], me = m->caps[1];
    if (!matchLimited || n < limit - 1) {
      if (index == 0 && index == ms && ms == me) {
        search = me + 1;
        continue;
      }
      if (n == cap) {
        int nc = cap ? cap * 2 : 8;
        int64_t *np = (int64_t *)malloc(sizeof(int64_t) * (size_t)nc);
        if (parts) { memcpy(np, parts, sizeof(int64_t) * (size_t)n); free(parts); }
        parts = np; cap = nc;
      }
      parts[n++] = str_from_utf16(text + index, ms - index);
      index = me;
      search = me > ms ? me : ms + 1;
    } else {
      if (n == cap) {
        int nc = cap ? cap * 2 : 8;
        int64_t *np = (int64_t *)malloc(sizeof(int64_t) * (size_t)nc);
        if (parts) { memcpy(np, parts, sizeof(int64_t) * (size_t)n); free(parts); }
        parts = np; cap = nc;
      }
      parts[n++] = str_from_utf16(text + index, len - index);
      index = len;
      break;
    }
  }
  if (index == 0) {
    if (n == cap) {
      int nc = cap ? cap * 2 : 8;
      int64_t *np = (int64_t *)malloc(sizeof(int64_t) * (size_t)nc);
      if (parts) { memcpy(np, parts, sizeof(int64_t) * (size_t)n); free(parts); }
      parts = np; cap = nc;
    }
    parts[n++] = str_from_utf16(text, len);
  } else if (!matchLimited || n < limit) {
    if (n == cap) {
      int nc = cap ? cap * 2 : 8;
      int64_t *np = (int64_t *)malloc(sizeof(int64_t) * (size_t)nc);
      if (parts) { memcpy(np, parts, sizeof(int64_t) * (size_t)n); free(parts); }
      parts = np; cap = nc;
    }
    parts[n++] = str_from_utf16(text + index, len - index);
  }
  int resultSize = n;
  if (limit == 0) {
    while (resultSize > 0 && ((jc_string *)(intptr_t)parts[resultSize - 1])->length == 0) resultSize--;
  }
  jc_array *a = (jc_array *)jc_newarray(jc_class_for_name("[Ljava/lang/String;"), resultSize, 8);
  int64_t *slots = (int64_t *)a->data;
  for (int k = 0; k < resultSize; k++) slots[k] = parts[k];
  if (parts) free(parts);
  return (int64_t)(intptr_t)a;
}

int64_t jc_string_split(int64_t s, int64_t pat) {
  uint16_t *text;
  int len;
  seq_text(s, &text, &len);
  JcPattern *p = pattern_of(jc_pattern_compile(pat));
  return split_impl(p, text, len, 0);
}

int64_t jc_string_split_limit(int64_t s, int64_t regex, int32_t limit) {
  uint16_t *text;
  int len;
  seq_text(s, &text, &len);
  JcPattern *p = pattern_of(jc_pattern_compile(regex));
  return split_impl(p, text, len, limit);
}

int64_t jc_pattern_split(int64_t pat, int64_t seq) {
  JcPattern *p = pattern_of(pat);
  uint16_t *text;
  int len;
  seq_text(seq, &text, &len);
  return split_impl(p, text, len, 0);
}

int64_t jc_pattern_split_limit(int64_t pat, int64_t seq, int32_t limit) {
  JcPattern *p = pattern_of(pat);
  uint16_t *text;
  int len;
  seq_text(seq, &text, &len);
  return split_impl(p, text, len, limit);
}
