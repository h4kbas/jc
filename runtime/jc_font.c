/* Platform font rasterization bridge for Java2D.
 * FreeType is loaded dynamically on Unix and CoreText/CoreGraphics on macOS,
 * so no build-time dependency is required; iOS links the system frameworks
 * and Windows links DirectWrite. */
#include "jc.h"
#include "jc_font.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void lower_copy(char *dst, size_t cap, const char *src) {
  if (cap == 0) return;
  size_t n = 0;
  if (src) {
    for (; src[n] && n + 1 < cap; n++) dst[n] = (char)tolower((unsigned char)src[n]);
  }
  dst[n] = 0;
}

/* 0 = sans, 1 = serif, 2 = monospaced */
static int font_kind(const char *family) {
  char low[128];
  lower_copy(low, sizeof low, family ? family : "Dialog");
  if (strstr(low, "mono") || strstr(low, "courier") || strstr(low, "dialoginput") ||
      strstr(low, "consolas") || strstr(low, "menlo"))
    return 2;
  if ((strstr(low, "serif") && !strstr(low, "sans")) || strstr(low, "times"))
    return 1;
  return 0;
}

#if !defined(_WIN32) && !defined(__APPLE__)

/* ------------------------------------------------------------- FreeType */
typedef signed long FT_Long;
typedef unsigned long FT_ULong;
typedef signed int FT_Int;
typedef unsigned int FT_UInt;
typedef signed short FT_Short;
typedef unsigned short FT_UShort;
typedef unsigned char FT_Byte;
typedef signed char FT_Char;
typedef long FT_Fixed;
typedef long FT_Pos;
typedef int FT_Error;
typedef unsigned long FT_Glyph_Format;

typedef struct FT_Generic_ {
  void *data;
  void (*finalizer)(void *);
} FT_Generic;
typedef struct FT_Vector_ { FT_Pos x, y; } FT_Vector;
typedef struct FT_BBox_ { FT_Pos xMin, yMin, xMax, yMax; } FT_BBox;
typedef struct FT_Glyph_Metrics_ {
  FT_Pos width, height;
  FT_Pos horiBearingX, horiBearingY, horiAdvance;
  FT_Pos vertBearingX, vertBearingY, vertAdvance;
} FT_Glyph_Metrics;
typedef struct FT_Bitmap_ {
  unsigned int rows;
  unsigned int width;
  int pitch;
  unsigned char *buffer;
  unsigned short num_grays;
  unsigned char pixel_mode;
  unsigned char palette_mode;
  void *palette;
} FT_Bitmap;
typedef struct FT_Outline_ {
  short n_contours;
  short n_points;
  FT_Vector *points;
  char *tags;
  short *contours;
  int flags;
} FT_Outline;
typedef struct FT_GlyphSlotRec_ {
  void *library;
  void *face;
  void *next;
  FT_UInt glyph_index;
  FT_Generic generic;
  FT_Glyph_Metrics metrics;
  FT_Fixed linearHoriAdvance;
  FT_Fixed linearVertAdvance;
  FT_Vector advance;
  FT_Glyph_Format format;
  FT_Bitmap bitmap;
  FT_Int bitmap_left;
  FT_Int bitmap_top;
  FT_Outline outline;
  FT_UInt num_subglyphs;
  void *subglyphs;
  void *control_data;
  long control_len;
  FT_Pos lsb_delta;
  FT_Pos rsb_delta;
  void *other;
  void *internal;
} FT_GlyphSlotRec;
typedef struct FT_ListRec_ { void *head, *tail; } FT_ListRec;
typedef struct FT_FaceRec_ {
  FT_Long num_faces;
  FT_Long face_index;
  FT_Long face_flags;
  FT_Long style_flags;
  FT_Long num_glyphs;
  char *family_name;
  char *style_name;
  FT_Int num_fixed_sizes;
  void *available_sizes;
  FT_Int num_charmaps;
  void *charmaps;
  FT_Generic generic;
  FT_BBox bbox;
  FT_UShort units_per_EM;
  FT_Short ascender, descender, height;
  FT_Short max_advance_width, max_advance_height;
  FT_Short underline_position, underline_thickness;
  void *glyph;
  void *size;
  void *charmap;
  void *driver;
  void *memory;
  void *stream;
  FT_ListRec sizes_list;
  FT_Generic autohint;
  void *extensions;
  void *internal;
} FT_FaceRec;

typedef FT_Error (*ft_init_lib)(void **);
typedef FT_Error (*ft_done_lib)(void *);
typedef FT_Error (*ft_new_face)(void *, const char *, FT_Long, void **);
typedef FT_Error (*ft_done_face)(void *);
typedef FT_Error (*ft_set_pixel_sizes)(void *, FT_UInt, FT_UInt);
typedef FT_UInt (*ft_get_char_index)(void *, FT_ULong);
typedef FT_Error (*ft_load_glyph)(void *, FT_UInt, FT_Int);
typedef FT_Error (*ft_render_glyph)(void *, int);

static int g_ft_tried, g_ft_ok;
static void *g_ft_lib;
static ft_done_lib p_ft_done_lib;
static ft_new_face p_ft_new_face;
static ft_done_face p_ft_done_face;
static ft_set_pixel_sizes p_ft_set_pixel_sizes;
static ft_get_char_index p_ft_get_char_index;
static ft_load_glyph p_ft_load_glyph;
static ft_render_glyph p_ft_render_glyph;

#define JC_FT_CACHE 16
typedef struct jc_ft_face_entry { char path[512]; void *face; } jc_ft_face_entry;
static jc_ft_face_entry g_ft_faces[JC_FT_CACHE];
static int g_ft_face_count;

static int ft_init(void) {
  if (g_ft_tried) return g_ft_ok;
  g_ft_tried = 1;
  static const char *libs[] = {
    "libfreetype.so.6", "libfreetype.so", "libfreetype.so.2",
    "libfreetype.so.23", "libfreetype.so.22", NULL
  };
  for (int i = 0; libs[i] && !g_ft_lib; i++) g_ft_lib = jc_dl_open(libs[i]);
  if (!g_ft_lib) g_ft_lib = jc_dl_open_search("freetype");
  if (!g_ft_lib) return 0;
  ft_init_lib init = (ft_init_lib)jc_dl_symbol(g_ft_lib, "FT_Init_FreeType");
  p_ft_done_lib = (ft_done_lib)jc_dl_symbol(g_ft_lib, "FT_Done_FreeType");
  p_ft_new_face = (ft_new_face)jc_dl_symbol(g_ft_lib, "FT_New_Face");
  p_ft_done_face = (ft_done_face)jc_dl_symbol(g_ft_lib, "FT_Done_Face");
  p_ft_set_pixel_sizes = (ft_set_pixel_sizes)jc_dl_symbol(g_ft_lib, "FT_Set_Pixel_Sizes");
  p_ft_get_char_index = (ft_get_char_index)jc_dl_symbol(g_ft_lib, "FT_Get_Char_Index");
  p_ft_load_glyph = (ft_load_glyph)jc_dl_symbol(g_ft_lib, "FT_Load_Glyph");
  p_ft_render_glyph = (ft_render_glyph)jc_dl_symbol(g_ft_lib, "FT_Render_Glyph");
  if (!init || !p_ft_new_face || !p_ft_set_pixel_sizes || !p_ft_get_char_index ||
      !p_ft_load_glyph || !p_ft_render_glyph) {
    jc_dl_close(g_ft_lib); g_ft_lib = NULL; return 0;
  }
  void *lib = NULL;
  if (init(&lib) != 0 || !lib) { jc_dl_close(g_ft_lib); g_ft_lib = NULL; return 0; }
  g_ft_lib = lib;
  g_ft_ok = 1;
  return 1;
}

static const char *const ft_sans_regular[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
  "/usr/share/fonts/dejavu/DejaVuSans.ttf",
  "/usr/share/fonts/TTF/DejaVuSans.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
  "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
  "/usr/share/fonts/gnu-free/FreeSans.ttf",
  "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
  "/usr/share/fonts/noto/NotoSans-Regular.ttf",
  "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
  "/system/fonts/Roboto-Regular.ttf",
  "/system/fonts/DroidSans.ttf",
  "/system/fonts/NotoSans-Regular.ttf",
  NULL
};
static const char *const ft_sans_bold[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
  "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
  "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
  "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf",
  "/usr/share/fonts/gnu-free/FreeSansBold.ttf",
  "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
  "/usr/share/fonts/noto/NotoSans-Bold.ttf",
  "/usr/share/fonts/truetype/ubuntu/Ubuntu-B.ttf",
  "/system/fonts/Roboto-Bold.ttf",
  "/system/fonts/DroidSans-Bold.ttf",
  "/system/fonts/NotoSans-Bold.ttf",
  NULL
};
static const char *const ft_sans_italic[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSans-Oblique.ttf",
  "/usr/share/fonts/dejavu/DejaVuSans-Oblique.ttf",
  "/usr/share/fonts/TTF/DejaVuSans-Oblique.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf",
  "/usr/share/fonts/liberation/LiberationSans-Italic.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSansOblique.ttf",
  "/usr/share/fonts/gnu-free/FreeSansOblique.ttf",
  "/usr/share/fonts/truetype/noto/NotoSans-Italic.ttf",
  "/usr/share/fonts/noto/NotoSans-Italic.ttf",
  "/system/fonts/Roboto-Italic.ttf",
  NULL
};
static const char *const ft_sans_bolditalic[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf",
  "/usr/share/fonts/dejavu/DejaVuSans-BoldOblique.ttf",
  "/usr/share/fonts/TTF/DejaVuSans-BoldOblique.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf",
  "/usr/share/fonts/liberation/LiberationSans-BoldItalic.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSansBoldOblique.ttf",
  "/usr/share/fonts/gnu-free/FreeSansBoldOblique.ttf",
  "/usr/share/fonts/truetype/noto/NotoSans-BoldItalic.ttf",
  "/usr/share/fonts/noto/NotoSans-BoldItalic.ttf",
  "/system/fonts/Roboto-BoldItalic.ttf",
  NULL
};
static const char *const ft_serif_regular[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf",
  "/usr/share/fonts/dejavu/DejaVuSerif.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf",
  "/usr/share/fonts/liberation/LiberationSerif-Regular.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSerif.ttf",
  "/usr/share/fonts/gnu-free/FreeSerif.ttf",
  "/usr/share/fonts/truetype/noto/NotoSerif-Regular.ttf",
  "/system/fonts/NotoSerif-Regular.ttf",
  NULL
};
static const char *const ft_serif_bold[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf",
  "/usr/share/fonts/dejavu/DejaVuSerif-Bold.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf",
  "/usr/share/fonts/liberation/LiberationSerif-Bold.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSerifBold.ttf",
  "/usr/share/fonts/gnu-free/FreeSerifBold.ttf",
  "/usr/share/fonts/truetype/noto/NotoSerif-Bold.ttf",
  NULL
};
static const char *const ft_serif_italic[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Italic.ttf",
  "/usr/share/fonts/dejavu/DejaVuSerif-Italic.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf",
  "/usr/share/fonts/liberation/LiberationSerif-Italic.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSerifItalic.ttf",
  "/usr/share/fonts/gnu-free/FreeSerifItalic.ttf",
  "/usr/share/fonts/truetype/noto/NotoSerif-Italic.ttf",
  NULL
};
static const char *const ft_serif_bolditalic[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSerif-BoldItalic.ttf",
  "/usr/share/fonts/dejavu/DejaVuSerif-BoldItalic.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationSerif-BoldItalic.ttf",
  "/usr/share/fonts/liberation/LiberationSerif-BoldItalic.ttf",
  "/usr/share/fonts/truetype/freefont/FreeSerifBoldItalic.ttf",
  "/usr/share/fonts/gnu-free/FreeSerifBoldItalic.ttf",
  "/usr/share/fonts/truetype/noto/NotoSerif-BoldItalic.ttf",
  NULL
};
static const char *const ft_mono_regular[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
  "/usr/share/fonts/dejavu/DejaVuSansMono.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
  "/usr/share/fonts/liberation/LiberationMono-Regular.ttf",
  "/usr/share/fonts/truetype/freefont/FreeMono.ttf",
  "/usr/share/fonts/gnu-free/FreeMono.ttf",
  "/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf",
  "/system/fonts/DroidSansMono.ttf",
  "/system/fonts/RobotoMono-Regular.ttf",
  NULL
};
static const char *const ft_mono_bold[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
  "/usr/share/fonts/dejavu/DejaVuSansMono-Bold.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf",
  "/usr/share/fonts/liberation/LiberationMono-Bold.ttf",
  "/usr/share/fonts/truetype/freefont/FreeMonoBold.ttf",
  "/usr/share/fonts/gnu-free/FreeMonoBold.ttf",
  "/system/fonts/DroidSansMono-Bold.ttf",
  "/system/fonts/RobotoMono-Bold.ttf",
  NULL
};
static const char *const ft_mono_italic[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Oblique.ttf",
  "/usr/share/fonts/dejavu/DejaVuSansMono-Oblique.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationMono-Italic.ttf",
  "/usr/share/fonts/liberation/LiberationMono-Italic.ttf",
  "/usr/share/fonts/truetype/freefont/FreeMonoOblique.ttf",
  "/usr/share/fonts/gnu-free/FreeMonoOblique.ttf",
  "/system/fonts/RobotoMono-Italic.ttf",
  NULL
};
static const char *const ft_mono_bolditalic[] = {
  "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-BoldOblique.ttf",
  "/usr/share/fonts/dejavu/DejaVuSansMono-BoldOblique.ttf",
  "/usr/share/fonts/truetype/liberation/LiberationMono-BoldItalic.ttf",
  "/usr/share/fonts/liberation/LiberationMono-BoldItalic.ttf",
  "/usr/share/fonts/truetype/freefont/FreeMonoBoldOblique.ttf",
  "/usr/share/fonts/gnu-free/FreeMonoBoldOblique.ttf",
  "/system/fonts/RobotoMono-BoldItalic.ttf",
  NULL
};

static void *ft_open_face(const char *path) {
  if (!path || !path[0]) return NULL;
  for (int i = 0; i < g_ft_face_count; i++) {
    if (strcmp(g_ft_faces[i].path, path) == 0) return g_ft_faces[i].face;
  }
  void *face = NULL;
  if (p_ft_new_face(g_ft_lib, path, 0, &face) != 0 || !face) return NULL;
  int slot = g_ft_face_count < JC_FT_CACHE ? g_ft_face_count++ : (g_ft_face_count % JC_FT_CACHE);
  snprintf(g_ft_faces[slot].path, sizeof g_ft_faces[slot].path, "%s", path);
  g_ft_faces[slot].face = face;
  return face;
}

/* ------------------------------------------------------- fontconfig */
typedef struct jc_fc_fontset { int nfont; int sfont; void **fonts; } jc_fc_fontset;
typedef void *(*fc_load_config_fn)(void);
typedef void *(*fc_name_parse_fn)(const char *);
typedef int (*fc_pattern_add_int_fn)(void *, const char *, int);
typedef int (*fc_pattern_add_double_fn)(void *, const char *, double);
typedef int (*fc_pattern_add_str_fn)(void *, const char *, const unsigned char *);
typedef int (*fc_substitute_fn)(void *, void *, int);
typedef void (*fc_default_sub_fn)(void *);
typedef void *(*fc_font_match_fn)(void *, void *, int *);
typedef int (*fc_pattern_get_str_fn)(void *, const char *, int, unsigned char **);
typedef int (*fc_pattern_get_int_fn)(void *, const char *, int, int *);
typedef void (*fc_pattern_destroy_fn)(void *);
typedef void (*fc_config_destroy_fn)(void *);
typedef void *(*fc_config_get_fonts_fn)(void *, int);

static int g_fc_tried, g_fc_ok;
static void *g_fc_lib, *g_fc_config;
static fc_name_parse_fn p_fc_name_parse;
static fc_pattern_add_int_fn p_fc_pattern_add_int;
static fc_pattern_add_double_fn p_fc_pattern_add_double;
static fc_substitute_fn p_fc_config_substitute;
static fc_default_sub_fn p_fc_default_substitute;
static fc_font_match_fn p_fc_font_match;
static fc_pattern_get_str_fn p_fc_pattern_get_string;
static fc_pattern_get_int_fn p_fc_pattern_get_int;
static fc_pattern_destroy_fn p_fc_pattern_destroy;
static fc_config_get_fonts_fn p_fc_config_get_fonts;
static char g_fc_path_buf[4][512];
static int g_fc_path_slot;

static int fc_init(void) {
  if (g_fc_tried) return g_fc_ok;
  g_fc_tried = 1;
  static const char *libs[] = {
    "libfontconfig.so.1", "libfontconfig.so",
    "/usr/lib/x86_64-linux-gnu/libfontconfig.so.1",
    "/usr/lib/aarch64-linux-gnu/libfontconfig.so.1",
    "libfontconfig.1.dylib", "libfontconfig.dylib", NULL
  };
  for (int i = 0; libs[i] && !g_fc_lib; i++) g_fc_lib = jc_dl_open(libs[i]);
  if (!g_fc_lib) g_fc_lib = jc_dl_open_search("fontconfig");
  if (!g_fc_lib) return 0;
  fc_load_config_fn load = (fc_load_config_fn)jc_dl_symbol(g_fc_lib, "FcInitLoadConfigAndFonts");
  p_fc_name_parse = (fc_name_parse_fn)jc_dl_symbol(g_fc_lib, "FcNameParse");
  p_fc_pattern_add_int = (fc_pattern_add_int_fn)jc_dl_symbol(g_fc_lib, "FcPatternAddInteger");
  p_fc_pattern_add_double = (fc_pattern_add_double_fn)jc_dl_symbol(g_fc_lib, "FcPatternAddDouble");
  p_fc_config_substitute = (fc_substitute_fn)jc_dl_symbol(g_fc_lib, "FcConfigSubstitute");
  p_fc_default_substitute = (fc_default_sub_fn)jc_dl_symbol(g_fc_lib, "FcDefaultSubstitute");
  p_fc_font_match = (fc_font_match_fn)jc_dl_symbol(g_fc_lib, "FcFontMatch");
  p_fc_pattern_get_string = (fc_pattern_get_str_fn)jc_dl_symbol(g_fc_lib, "FcPatternGetString");
  p_fc_pattern_get_int = (fc_pattern_get_int_fn)jc_dl_symbol(g_fc_lib, "FcPatternGetInteger");
  p_fc_pattern_destroy = (fc_pattern_destroy_fn)jc_dl_symbol(g_fc_lib, "FcPatternDestroy");
  p_fc_config_get_fonts = (fc_config_get_fonts_fn)jc_dl_symbol(g_fc_lib, "FcConfigGetFonts");
  if (!load || !p_fc_name_parse || !p_fc_font_match || !p_fc_pattern_get_string) return 0;
  g_fc_config = load();
  if (!g_fc_config) return 0;
  g_fc_ok = 1;
  return 1;
}

static const char *fc_find_path(const char *family, int style) {
  if (!fc_init()) return NULL;
  char pattern[256];
  snprintf(pattern, sizeof pattern, "%s:weight=%s:slant=%s",
           (family && family[0]) ? family : "sans-serif",
           (style & 1) ? "bold" : "regular",
           (style & 2) ? "italic" : "roman");
  void *pat = p_fc_name_parse(pattern);
  if (!pat) return NULL;
  if (p_fc_pattern_add_int) {
    p_fc_pattern_add_int(pat, "weight", (style & 1) ? 200 : 80);
    p_fc_pattern_add_int(pat, "slant", (style & 2) ? 100 : 0);
  }
  if (p_fc_config_substitute) p_fc_config_substitute(g_fc_config, pat, 0);
  if (p_fc_default_substitute) p_fc_default_substitute(pat);
  int result = 0;
  void *match = p_fc_font_match(g_fc_config, pat, &result);
  if (p_fc_pattern_destroy) p_fc_pattern_destroy(pat);
  if (!match) return NULL;
  unsigned char *file = NULL;
  int ok = p_fc_pattern_get_string(match, "file", 0, &file);
  const char *out = NULL;
  if (ok == 0 && file && file[0]) {
    int slot = g_fc_path_slot++ & 3;
    snprintf(g_fc_path_buf[slot], sizeof g_fc_path_buf[slot], "%s", (const char *)file);
    out = g_fc_path_buf[slot];
  }
  if (p_fc_pattern_destroy) p_fc_pattern_destroy(match);
  return out;
}

static int fc_style_of_pattern(void *pat) {
  int weight = 80, slant = 0;
  if (p_fc_pattern_get_int) {
    p_fc_pattern_get_int(pat, "weight", 0, &weight);
    p_fc_pattern_get_int(pat, "slant", 0, &slant);
  }
  return (weight >= 180 ? 1 : 0) | (slant >= 90 ? 2 : 0);
}

static int fc_family_count_cached;
static char **fc_family_cache;

static int fc_cmp_cstr(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void fc_build_families(void) {
  if (!fc_init() || !p_fc_config_get_fonts || fc_family_cache) return;
  jc_fc_fontset *fset = (jc_fc_fontset *)p_fc_config_get_fonts(g_fc_config, 0);
  if (!fset || fset->nfont <= 0) return;
  char **tmp = (char **)GC_MALLOC(sizeof(char *) * (size_t)fset->nfont);
  int n = 0;
  for (int i = 0; i < fset->nfont; i++) {
    void *pat = fset->fonts[i];
    if (!pat) continue;
    for (int idx = 0; idx < 4; idx++) {
      unsigned char *fam = NULL;
      if (p_fc_pattern_get_string(pat, "family", idx, &fam) != 0 || !fam) break;
      if (!fam[0]) continue;
      int dup = 0;
      for (int j = 0; j < n; j++) if (strcmp(tmp[j], (const char *)fam) == 0) { dup = 1; break; }
      if (!dup) {
        size_t len = strlen((const char *)fam);
        char *copy = (char *)GC_MALLOC(len + 1);
        memcpy(copy, fam, len + 1);
        tmp[n++] = copy;
      }
    }
  }
  if (n > 1) qsort(tmp, (size_t)n, sizeof(char *), fc_cmp_cstr);
  fc_family_cache = tmp;
  fc_family_count_cached = n;
}

static void *ft_find_face(const char *family, int style) {
  const char *env = getenv("JC_FONT_PATH");
  if (env && env[0]) {
    void *f = ft_open_face(env);
    if (f) return f;
  }
  const char *fcpath = fc_find_path(family, style);
  if (fcpath) {
    void *f = ft_open_face(fcpath);
    if (f) return f;
  }
  int kind = font_kind(family);
  const char *const *styled = ft_sans_regular;
  const char *const *regular = ft_sans_regular;
  if (kind == 1) {
    regular = ft_serif_regular;
    styled = style == 1 ? ft_serif_bold : style == 2 ? ft_serif_italic :
             style == 3 ? ft_serif_bolditalic : ft_serif_regular;
  } else if (kind == 2) {
    regular = ft_mono_regular;
    styled = style == 1 ? ft_mono_bold : style == 2 ? ft_mono_italic :
             style == 3 ? ft_mono_bolditalic : ft_mono_regular;
  } else {
    regular = ft_sans_regular;
    styled = style == 1 ? ft_sans_bold : style == 2 ? ft_sans_italic :
             style == 3 ? ft_sans_bolditalic : ft_sans_regular;
  }
  for (int i = 0; styled[i]; i++) {
    void *f = ft_open_face(styled[i]);
    if (f) return f;
  }
  if (styled != regular) {
    for (int i = 0; regular[i]; i++) {
      void *f = ft_open_face(regular[i]);
      if (f) return f;
    }
  }
  return NULL;
}

static int ft_glyph(const char *family, int style, int size, int cp, jc_glyph_bitmap *out) {
  if (!ft_init()) return 0;
  void *face = ft_find_face(family, style);
  if (!face) return 0;
  if (p_ft_set_pixel_sizes(face, 0, (FT_UInt)size) != 0) return 0;
  FT_ULong ch = (FT_ULong)cp;
  FT_UInt idx = p_ft_get_char_index(face, ch);
  if (idx == 0 && ch != '?') idx = p_ft_get_char_index(face, (FT_ULong)'?');
  if (p_ft_load_glyph(face, idx, 0) != 0) return 0;
  FT_FaceRec *fr = (FT_FaceRec *)face;
  FT_GlyphSlotRec *slot = (FT_GlyphSlotRec *)fr->glyph;
  if (!slot) return 0;
  if (p_ft_render_glyph(slot, 0) != 0) return 0;
  FT_Bitmap *bm = &slot->bitmap;
  int32_t w = (int32_t)bm->width, h = (int32_t)bm->rows;
  int32_t adv = (int32_t)(slot->advance.x / 64.0 + 0.5);
  out->width = w; out->height = h;
  out->left = slot->bitmap_left;
  out->top = slot->bitmap_top;
  out->advance = adv;
  out->alpha = NULL;
  if (w <= 0 || h <= 0) return 1;
  uint8_t *px = (uint8_t *)GC_MALLOC_ATOMIC((size_t)w * (size_t)h);
  if (!px) return 0;
  memset(px, 0, (size_t)w * (size_t)h);
  for (int32_t y = 0; y < h; y++) {
    if (bm->pixel_mode == 2) { /* FT_PIXEL_MODE_GRAY */
      const uint8_t *src = bm->buffer + (size_t)y * (size_t)bm->pitch;
      for (int32_t x = 0; x < w; x++) px[(size_t)y * (size_t)w + (size_t)x] = src[x];
    } else if (bm->pixel_mode == 1) { /* FT_PIXEL_MODE_MONO */
      const uint8_t *src = bm->buffer + (size_t)y * (size_t)bm->pitch;
      for (int32_t x = 0; x < w; x++) {
        int bit = (src[x >> 3] >> (7 - (x & 7))) & 1;
        px[(size_t)y * (size_t)w + (size_t)x] = bit ? 255 : 0;
      }
    } else if (bm->pixel_mode == 7) { /* FT_PIXEL_MODE_BGRA */
      const uint8_t *src = bm->buffer + (size_t)y * (size_t)bm->pitch;
      for (int32_t x = 0; x < w; x++) px[(size_t)y * (size_t)w + (size_t)x] = src[x * 4 + 3];
    }
  }
  out->alpha = px;
  return 1;
}

const char *jc_font_backend_name(void) { return ft_init() ? "FreeType" : "bitmap"; }

int jc_font_rasterize_glyph(const char *family, int32_t style, int32_t size,
                            int32_t codepoint, jc_glyph_bitmap *out) {
  if (!out) return 0;
  memset(out, 0, sizeof(*out));
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  return ft_glyph(family, style, size, codepoint, out);
}

int jc_font_query_metrics(const char *family, int32_t style, int32_t size,
                          jc_font_metrics *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  if (!ft_init()) return 0;
  void *face = ft_find_face(family, style);
  if (!face) return 0;
  FT_FaceRec *fr = (FT_FaceRec *)face;
  int upem = fr->units_per_EM ? fr->units_per_EM : 1000;
  int asc = (int)((double)fr->ascender * size / upem + 0.5);
  int desc = (int)(-(double)fr->descender * size / upem + 0.5);
  if (asc <= 0) asc = (int)(size * 0.8 + 0.5);
  if (desc <= 0) desc = (int)(size * 0.2 + 0.5);
  int adv = (int)(size * 0.6 + 0.5);
  if (p_ft_set_pixel_sizes(face, 0, (FT_UInt)size) == 0) {
    FT_UInt idx = p_ft_get_char_index ? p_ft_get_char_index(face, (FT_ULong)'W') : 0;
    if (idx && p_ft_load_glyph && p_ft_load_glyph(face, idx, 0) == 0) {
      FT_GlyphSlotRec *slot = (FT_GlyphSlotRec *)fr->glyph;
      if (slot && slot->advance.x > 0) adv = (int)(slot->advance.x / 64.0 + 0.5);
    }
  }
  out->ascent = asc; out->descent = desc; out->leading = 0;
  out->height = asc + desc;
  out->max_ascent = asc; out->max_descent = desc; out->max_advance = adv;
  return 1;
}

int32_t jc_font_char_width(const char *family, int32_t style, int32_t size,
                           int32_t codepoint) {
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  if (!ft_init()) return 0;
  void *face = ft_find_face(family, style);
  if (!face) return 0;
  if (p_ft_set_pixel_sizes(face, 0, (FT_UInt)size) != 0) return 0;
  FT_ULong ch = (FT_ULong)(codepoint > 0 ? codepoint : ' ');
  FT_UInt idx = p_ft_get_char_index ? p_ft_get_char_index(face, ch) : 0;
  if (idx == 0 && ch != '?') idx = p_ft_get_char_index ? p_ft_get_char_index(face, (FT_ULong)'?') : 0;
  if (p_ft_load_glyph && p_ft_load_glyph(face, idx, 0) == 0) {
    FT_FaceRec *fr = (FT_FaceRec *)face;
    FT_GlyphSlotRec *slot = (FT_GlyphSlotRec *)fr->glyph;
    if (slot) return (int32_t)(slot->advance.x / 64.0 + 0.5);
  }
  return (int32_t)(size * 0.6 + 0.5);
}

int32_t jc_font_text_width(const char *family, int32_t style, int32_t size,
                           const uint32_t *codepoints, int32_t count) {
  if (!codepoints || count <= 0) return 0;
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  if (!ft_init()) return 0;
  void *face = ft_find_face(family, style);
  if (!face) return 0;
  if (p_ft_set_pixel_sizes(face, 0, (FT_UInt)size) != 0) return 0;
  FT_FaceRec *fr = (FT_FaceRec *)face;
  int32_t total = 0;
  for (int32_t i = 0; i < count; i++) {
    uint32_t cp = codepoints[i];
    if (cp == '\n' || cp == '\r') continue;
    FT_ULong ch = (FT_ULong)(cp ? cp : ' ');
    FT_UInt idx = p_ft_get_char_index ? p_ft_get_char_index(face, ch) : 0;
    if (idx == 0 && ch != '?') idx = p_ft_get_char_index ? p_ft_get_char_index(face, (FT_ULong)'?') : 0;
    int32_t adv = (int32_t)(size * 0.6 + 0.5);
    if (p_ft_load_glyph && p_ft_load_glyph(face, idx, 0) == 0) {
      FT_GlyphSlotRec *slot = (FT_GlyphSlotRec *)fr->glyph;
      if (slot) adv = (int32_t)(slot->advance.x / 64.0 + 0.5);
    }
    total += adv;
  }
  return total;
}

int jc_font_family_count(void) {
  fc_build_families();
  return fc_family_count_cached;
}

const char *jc_font_family_name(int index) {
  fc_build_families();
  if (index < 0 || index >= fc_family_count_cached) return NULL;
  return fc_family_cache[index];
}

#elif defined(__APPLE__)

/* ------------------------------------------------------------- CoreText */
typedef double CGFloat;
typedef uint16_t UniChar;
typedef uint16_t CGGlyph;
typedef long CFIndex;
typedef const void *CFStringRef;
typedef const void *CFAllocatorRef;
typedef const void *CFTypeRef;
typedef const void *CTFontRef;
typedef const void *CGColorSpaceRef;
typedef void *CGContextRef;
typedef struct CGPoint { CGFloat x, y; } CGPoint;
typedef struct CGSize { CGFloat width, height; } CGSize;
typedef struct CGRect { CGPoint origin; CGSize size; } CGRect;

typedef CFStringRef (*ct_cf_string_create_fn)(CFAllocatorRef, const char *, uint32_t);
typedef void (*ct_cf_release_fn)(CFTypeRef);
typedef CTFontRef (*ct_font_create_fn)(CFStringRef, CGFloat, const void *);
typedef int (*ct_font_glyphs_fn)(CTFontRef, const UniChar *, CGGlyph *, CFIndex);
typedef double (*ct_font_advances_fn)(CTFontRef, int, const CGGlyph *, CGSize *, CFIndex);
typedef void (*ct_font_draw_fn)(CTFontRef, const CGGlyph *, const CGPoint *, size_t, CGContextRef);
typedef CGColorSpaceRef (*cg_colorspace_gray_fn)(void);
typedef void (*cg_colorspace_release_fn)(CGColorSpaceRef);
typedef CGContextRef (*cg_bitmap_context_create_fn)(void *, size_t, size_t, size_t, size_t,
                                                    CGColorSpaceRef, uint32_t);
typedef void (*cg_context_release_fn)(CGContextRef);
typedef void (*cg_context_set_antialias_fn)(CGContextRef, int);
typedef void (*cg_context_set_gray_fill_fn)(CGContextRef, CGFloat, CGFloat);
typedef void (*cg_context_fill_rect_fn)(CGContextRef, CGRect);

static ct_cf_string_create_fn p_cf_string_create;
static ct_cf_release_fn p_cf_release;
static ct_font_create_fn p_ct_font_create;
static ct_font_glyphs_fn p_ct_font_glyphs;
static ct_font_advances_fn p_ct_font_advances;
static ct_font_draw_fn p_ct_font_draw;
static cg_colorspace_gray_fn p_cg_colorspace_gray;
static cg_colorspace_release_fn p_cg_colorspace_release;
static cg_bitmap_context_create_fn p_cg_bitmap_context_create;
static cg_context_release_fn p_cg_context_release;
static cg_context_set_antialias_fn p_cg_context_set_antialias;
static cg_context_set_gray_fill_fn p_cg_context_set_gray_fill;
static cg_context_fill_rect_fn p_cg_context_fill_rect;

static int g_ct_tried, g_ct_ok;
#if !defined(JC_PLATFORM_IOS)
static void *g_ct_handle, *g_cg_handle, *g_cf_handle;
#endif

#if defined(JC_PLATFORM_IOS)
extern CFStringRef CFStringCreateWithCString(CFAllocatorRef, const char *, uint32_t);
extern void CFRelease(CFTypeRef);
extern CTFontRef CTFontCreateWithName(CFStringRef, CGFloat, const void *);
extern int CTFontGetGlyphsForCharacters(CTFontRef, const UniChar *, CGGlyph *, CFIndex);
extern double CTFontGetAdvancesForGlyphs(CTFontRef, int, const CGGlyph *, CGSize *, CFIndex);
extern void CTFontDrawGlyphs(CTFontRef, const CGGlyph *, const CGPoint *, size_t, CGContextRef);
extern CGColorSpaceRef CGColorSpaceCreateDeviceGray(void);
extern void CGColorSpaceRelease(CGColorSpaceRef);
extern CGContextRef CGBitmapContextCreate(void *, size_t, size_t, size_t, size_t,
                                          CGColorSpaceRef, uint32_t);
extern void CGContextRelease(CGContextRef);
extern void CGContextSetShouldAntialias(CGContextRef, int);
extern void CGContextSetGrayFillColor(CGContextRef, CGFloat, CGFloat);
extern void CGContextFillRect(CGContextRef, CGRect);

static int ct_init(void) {
  if (g_ct_tried) return g_ct_ok;
  g_ct_tried = 1;
  p_cf_string_create = CFStringCreateWithCString;
  p_cf_release = CFRelease;
  p_ct_font_create = CTFontCreateWithName;
  p_ct_font_glyphs = CTFontGetGlyphsForCharacters;
  p_ct_font_advances = CTFontGetAdvancesForGlyphs;
  p_ct_font_draw = CTFontDrawGlyphs;
  p_cg_colorspace_gray = CGColorSpaceCreateDeviceGray;
  p_cg_colorspace_release = CGColorSpaceRelease;
  p_cg_bitmap_context_create = CGBitmapContextCreate;
  p_cg_context_release = CGContextRelease;
  p_cg_context_set_antialias = CGContextSetShouldAntialias;
  p_cg_context_set_gray_fill = CGContextSetGrayFillColor;
  p_cg_context_fill_rect = CGContextFillRect;
  g_ct_ok = p_cf_string_create && p_cf_release && p_ct_font_create &&
            p_ct_font_glyphs && p_ct_font_advances && p_ct_font_draw &&
            p_cg_colorspace_gray && p_cg_colorspace_release &&
            p_cg_bitmap_context_create && p_cg_context_release &&
            p_cg_context_set_antialias && p_cg_context_set_gray_fill &&
            p_cg_context_fill_rect;
  return g_ct_ok;
}
#else
static void *ct_open_framework(const char *name) {
  char path[256];
  snprintf(path, sizeof path, "/System/Library/Frameworks/%s.framework/%s", name, name);
  return jc_dl_open(path);
}

static void ct_close_frameworks(void *ct, void *cg, void *cf) {
  if (ct) jc_dl_close(ct);
  if (cg) jc_dl_close(cg);
  if (cf) jc_dl_close(cf);
}

static int ct_init(void) {
  if (g_ct_tried) return g_ct_ok;
  g_ct_tried = 1;
  void *ct = ct_open_framework("CoreText");
  void *cg = ct_open_framework("CoreGraphics");
  void *cf = ct_open_framework("CoreFoundation");
  if (!ct || !cg || !cf) {
    ct_close_frameworks(ct, cg, cf);
    return 0;
  }
  g_ct_handle = ct; g_cg_handle = cg; g_cf_handle = cf;
  p_cf_string_create = (ct_cf_string_create_fn)jc_dl_symbol(cf, "CFStringCreateWithCString");
  p_cf_release = (ct_cf_release_fn)jc_dl_symbol(cf, "CFRelease");
  p_ct_font_create = (ct_font_create_fn)jc_dl_symbol(ct, "CTFontCreateWithName");
  p_ct_font_glyphs = (ct_font_glyphs_fn)jc_dl_symbol(ct, "CTFontGetGlyphsForCharacters");
  p_ct_font_advances = (ct_font_advances_fn)jc_dl_symbol(ct, "CTFontGetAdvancesForGlyphs");
  p_ct_font_draw = (ct_font_draw_fn)jc_dl_symbol(ct, "CTFontDrawGlyphs");
  p_cg_colorspace_gray = (cg_colorspace_gray_fn)jc_dl_symbol(cg, "CGColorSpaceCreateDeviceGray");
  p_cg_colorspace_release = (cg_colorspace_release_fn)jc_dl_symbol(cg, "CGColorSpaceRelease");
  p_cg_bitmap_context_create =
      (cg_bitmap_context_create_fn)jc_dl_symbol(cg, "CGBitmapContextCreate");
  p_cg_context_release = (cg_context_release_fn)jc_dl_symbol(cg, "CGContextRelease");
  p_cg_context_set_antialias =
      (cg_context_set_antialias_fn)jc_dl_symbol(cg, "CGContextSetShouldAntialias");
  p_cg_context_set_gray_fill =
      (cg_context_set_gray_fill_fn)jc_dl_symbol(cg, "CGContextSetGrayFillColor");
  p_cg_context_fill_rect = (cg_context_fill_rect_fn)jc_dl_symbol(cg, "CGContextFillRect");
  if (!p_cf_string_create || !p_cf_release || !p_ct_font_create ||
      !p_ct_font_glyphs || !p_ct_font_advances || !p_ct_font_draw ||
      !p_cg_colorspace_gray || !p_cg_colorspace_release ||
      !p_cg_bitmap_context_create || !p_cg_context_release ||
      !p_cg_context_set_antialias || !p_cg_context_set_gray_fill ||
      !p_cg_context_fill_rect) {
    ct_close_frameworks(ct, cg, cf);
    return 0;
  }
  g_ct_ok = 1;
  return 1;
}
#endif

static int g_ct_row0_top = -1;

static int ct_probe_row0_top(void) {
  if (g_ct_row0_top >= 0) return g_ct_row0_top;
  g_ct_row0_top = 0;
  CGColorSpaceRef cs = p_cg_colorspace_gray();
  if (!cs) return 0;
  uint8_t buf[4] = {0, 0, 0, 0};
  CGContextRef ctx = p_cg_bitmap_context_create(buf, 2, 2, 8, 2, cs, 0);
  p_cg_colorspace_release(cs);
  if (!ctx) return 0;
  p_cg_context_set_gray_fill(ctx, 1.0, 1.0);
  CGRect r = {{0.0, 0.0}, {1.0, 1.0}};
  p_cg_context_fill_rect(ctx, r);
  p_cg_context_release(ctx);
  if (buf[2] != 0 && buf[0] == 0) g_ct_row0_top = 1;
  return g_ct_row0_top;
}

static const char *ct_font_name(const char *family, int style) {
  int kind = font_kind(family);
  if (kind == 2) {
    if (style == 1) return "Courier-Bold";
    if (style == 2) return "Courier-Oblique";
    if (style == 3) return "Courier-BoldOblique";
    return "Courier";
  }
  if (kind == 1) {
    if (style == 1) return "Times-Bold";
    if (style == 2) return "Times-Italic";
    if (style == 3) return "Times-BoldItalic";
    return "Times-Roman";
  }
  if (style == 1) return "Helvetica-Bold";
  if (style == 2) return "Helvetica-Oblique";
  if (style == 3) return "Helvetica-BoldOblique";
  return "Helvetica";
}

static int ct_glyph(const char *family, int style, int size, int cp, jc_glyph_bitmap *out) {
  if (!ct_init()) return 0;
  CFStringRef cfname = p_cf_string_create(NULL, ct_font_name(family, style), 0x08000100u);
  if (!cfname) return 0;
  CTFontRef font = p_ct_font_create(cfname, (CGFloat)size, NULL);
  p_cf_release(cfname);
  if (!font) return 0;
  UniChar uch = (UniChar)(cp & 0xffff);
  CGGlyph glyph = 0;
  if (!p_ct_font_glyphs(font, &uch, &glyph, 1)) {
    uch = '?';
    if (!p_ct_font_glyphs(font, &uch, &glyph, 1)) { p_cf_release(font); return 0; }
  }
  CGSize adv = {0, 0};
  p_ct_font_advances(font, 0, &glyph, &adv, 1);
  int dim = size * 3 + 16;
  if (dim < 32) dim = 32;
  if (dim > 1024) dim = 1024;
  CGFloat base_x = (CGFloat)(size + 8);
  CGFloat base_y = (CGFloat)(size + 8);
  uint8_t *buf = (uint8_t *)GC_MALLOC_ATOMIC((size_t)dim * (size_t)dim);
  if (!buf) { p_cf_release(font); return 0; }
  memset(buf, 0, (size_t)dim * (size_t)dim);
  CGColorSpaceRef cs = p_cg_colorspace_gray();
  if (!cs) { p_cf_release(font); return 0; }
  CGContextRef ctx = p_cg_bitmap_context_create(buf, (size_t)dim, (size_t)dim, 8, (size_t)dim, cs, 0);
  p_cg_colorspace_release(cs);
  if (!ctx) { p_cf_release(font); return 0; }
  p_cg_context_set_antialias(ctx, 1);
  p_cg_context_set_gray_fill(ctx, 1.0, 1.0);
  CGPoint pos = {base_x, base_y};
  p_ct_font_draw(font, &glyph, &pos, 1, ctx);
  p_cg_context_release(ctx);
  p_cf_release(font);
  int row0_top = ct_probe_row0_top();
  int minx = dim, miny = dim, maxx = -1, maxy = -1;
  for (int r = 0; r < dim; r++) {
    int yc = row0_top ? (dim - 1 - r) : r;
    for (int c = 0; c < dim; c++) {
      if (buf[(size_t)r * (size_t)dim + (size_t)c] == 0) continue;
      if (c < minx) minx = c;
      if (c > maxx) maxx = c;
      if (yc < miny) miny = yc;
      if (yc > maxy) maxy = yc;
    }
  }
  out->advance = (int32_t)(adv.width + 0.5);
  out->alpha = NULL;
  if (maxx < minx || maxy < miny) {
    out->width = out->height = out->left = out->top = 0;
    return 1;
  }
  int w = maxx - minx + 1, h = maxy - miny + 1;
  uint8_t *px = (uint8_t *)GC_MALLOC_ATOMIC((size_t)w * (size_t)h);
  if (!px) return 0;
  for (int j = 0; j < h; j++) {
    int yc = maxy - j;
    int r = row0_top ? (dim - 1 - yc) : yc;
    for (int i = 0; i < w; i++) {
      px[(size_t)j * (size_t)w + (size_t)i] =
          buf[(size_t)r * (size_t)dim + (size_t)(minx + i)];
    }
  }
  out->width = w; out->height = h;
  out->left = (int32_t)(minx - (int)base_x);
  out->top = (int32_t)(maxy - (int)base_y);
  out->alpha = px;
  return 1;
}

const char *jc_font_backend_name(void) { return ct_init() ? "CoreText" : "bitmap"; }

int jc_font_rasterize_glyph(const char *family, int32_t style, int32_t size,
                            int32_t codepoint, jc_glyph_bitmap *out) {
  if (!out) return 0;
  memset(out, 0, sizeof(*out));
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  return ct_glyph(family, style, size, codepoint, out);
}

static CTFontRef ct_make_font(const char *family, int style, int size) {
  if (!ct_init()) return NULL;
  CFStringRef cfname = p_cf_string_create(NULL, ct_font_name(family, style), 0x08000100u);
  if (!cfname) return NULL;
  CTFontRef font = p_ct_font_create(cfname, (CGFloat)size, NULL);
  p_cf_release(cfname);
  return font;
}

int jc_font_query_metrics(const char *family, int32_t style, int32_t size,
                          jc_font_metrics *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  CTFontRef font = ct_make_font(family, style, size);
  if (!font) return 0;
  double asc = size * 0.8, desc = size * 0.2, lead = 0, adv = size * 0.6;
#if !defined(JC_PLATFORM_IOS)
  double (*get_asc)(CTFontRef) = (double (*)(CTFontRef))jc_dl_symbol(g_ct_handle, "CTFontGetAscent");
  double (*get_desc)(CTFontRef) = (double (*)(CTFontRef))jc_dl_symbol(g_ct_handle, "CTFontGetDescent");
  double (*get_lead)(CTFontRef) = (double (*)(CTFontRef))jc_dl_symbol(g_ct_handle, "CTFontGetLeading");
  double (*get_adv)(CTFontRef, int, const CGGlyph *, CGSize *, CFIndex) =
      (double (*)(CTFontRef, int, const CGGlyph *, CGSize *, CFIndex))
      jc_dl_symbol(g_ct_handle, "CTFontGetAdvancesForGlyphs");
  if (get_asc) asc = get_asc(font);
  if (get_desc) desc = get_desc(font);
  if (get_lead) lead = get_lead(font);
  CGGlyph glyph = 0;
  UniChar wc = 'W';
  if (get_adv && p_ct_font_glyphs && p_ct_font_glyphs(font, &wc, &glyph, 1)) {
    CGSize sz = {0, 0};
    get_adv(font, 0, &glyph, &sz, 1);
    if (sz.width > 0) adv = sz.width;
  }
#endif
  p_cf_release(font);
  out->ascent = (int32_t)(asc + 0.5);
  out->descent = (int32_t)(desc + 0.5);
  out->leading = (int32_t)(lead + 0.5);
  out->height = out->ascent + out->descent + out->leading;
  out->max_ascent = out->ascent;
  out->max_descent = out->descent;
  out->max_advance = (int32_t)(adv + 0.5);
  return 1;
}

int32_t jc_font_char_width(const char *family, int32_t style, int32_t size,
                           int32_t codepoint) {
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  jc_glyph_bitmap gb;
  if (ct_glyph(family, style, size, codepoint, &gb)) return gb.advance;
  return (int32_t)(size * 0.6 + 0.5);
}

int32_t jc_font_text_width(const char *family, int32_t style, int32_t size,
                           const uint32_t *codepoints, int32_t count) {
  if (!codepoints || count <= 0) return 0;
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  CTFontRef font = ct_make_font(family, style, size);
  if (!font) return 0;
  int32_t total = 0;
  UniChar chars[256];
  CGGlyph glyphs[256];
  int32_t i = 0;
  while (i < count) {
    int n = 0;
    while (i < count && n < 256) {
      uint32_t cp = codepoints[i++];
      if (cp == '\n' || cp == '\r') continue;
      if (cp >= 0x10000) {
        cp -= 0x10000;
        chars[n++] = (UniChar)(0xD800 + (cp >> 10));
        if (n < 256) chars[n++] = (UniChar)(0xDC00 + (cp & 0x3ff));
      } else {
        chars[n++] = (UniChar)cp;
      }
    }
    if (n <= 0) continue;
    if (p_ct_font_glyphs(font, chars, glyphs, (CFIndex)n)) {
      CGSize *sizes = (CGSize *)GC_MALLOC_ATOMIC(sizeof(CGSize) * (size_t)n);
      if (sizes) {
        p_ct_font_advances(font, 0, glyphs, sizes, (CFIndex)n);
        for (int j = 0; j < n; j++) total += (int32_t)(sizes[j].width + 0.5);
      }
    }
  }
  p_cf_release(font);
  return total;
}

static int g_ct_family_count;
static char **g_ct_families;

static void ct_build_families(void) {
  if (g_ct_families) return;
  static const char *fallback[] = {"Dialog", "DialogInput", "Monospaced", "SansSerif", "Serif"};
#if !defined(JC_PLATFORM_IOS)
  if (ct_init() && g_cf_handle && g_ct_handle) {
    typedef const void *(*cf_array_fn)(void);
    typedef long (*cf_count_fn)(const void *);
    typedef const void *(*cf_at_fn)(const void *, long);
    typedef int (*cf_get_cstr_fn)(const void *, char *, long, uint32_t);
    typedef void (*cf_release_fn)(const void *);
    cf_array_fn copy_fams = (cf_array_fn)jc_dl_symbol(g_ct_handle, "CTFontManagerCopyAvailableFontFamilyNames");
    cf_count_fn count = (cf_count_fn)jc_dl_symbol(g_cf_handle, "CFArrayGetCount");
    cf_at_fn at = (cf_at_fn)jc_dl_symbol(g_cf_handle, "CFArrayGetValueAtIndex");
    cf_get_cstr_fn getc = (cf_get_cstr_fn)jc_dl_symbol(g_cf_handle, "CFStringGetCString");
    cf_release_fn rel = (cf_release_fn)jc_dl_symbol(g_cf_handle, "CFRelease");
    if (copy_fams && count && at && getc) {
      const void *arr = copy_fams();
      if (arr) {
        long n = count(arr);
        if (n > 0 && n < 10000) {
          char **tmp = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
          int k = 0;
          for (long i = 0; i < n; i++) {
            const void *s = at(arr, i);
            char buf[256];
            if (s && getc(s, buf, sizeof buf, 0x08000100u) && buf[0]) {
              int dup = 0;
              for (int j = 0; j < k; j++) if (strcmp(tmp[j], buf) == 0) { dup = 1; break; }
              if (!dup) {
                size_t len = strlen(buf);
                char *copy = (char *)GC_MALLOC(len + 1);
                memcpy(copy, buf, len + 1);
                tmp[k++] = copy;
              }
            }
          }
          if (rel) rel(arr);
          if (k > 0) { g_ct_families = tmp; g_ct_family_count = k; return; }
        } else if (rel) rel(arr);
      }
    }
  }
#endif
  int n = (int)(sizeof(fallback) / sizeof(fallback[0]));
  char **tmp = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  for (int i = 0; i < n; i++) {
    size_t len = strlen(fallback[i]);
    char *copy = (char *)GC_MALLOC(len + 1);
    memcpy(copy, fallback[i], len + 1);
    tmp[i] = copy;
  }
  g_ct_families = tmp;
  g_ct_family_count = n;
}

int jc_font_family_count(void) { ct_build_families(); return g_ct_family_count; }

const char *jc_font_family_name(int index) {
  ct_build_families();
  if (index < 0 || index >= g_ct_family_count) return NULL;
  return g_ct_families[index];
}

#elif defined(_WIN32)

/* ---------------------------------------------------------- DirectWrite */
#include <windows.h>
#include <dwrite.h>

static int g_dw_tried, g_dw_ok;
static IDWriteFactory *g_dw_factory;

static const GUID JC_IID_IDWriteFactory = {
  0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}
};

static int dw_init(void) {
  if (g_dw_tried) return g_dw_ok;
  g_dw_tried = 1;
  IUnknown *unk = NULL;
  HRESULT hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                   (REFIID)&JC_IID_IDWriteFactory, &unk);
  if (SUCCEEDED(hr) && unk) {
    g_dw_factory = (IDWriteFactory *)unk;
    g_dw_ok = 1;
  }
  return g_dw_ok;
}

static const wchar_t *dw_family_name(const char *family, int kind) {
  if (kind == 2) return L"Consolas";
  if (kind == 1) return L"Times New Roman";
  (void)family;
  return L"Segoe UI";
}

static int dw_glyph(const char *family, int style, int size, int cp, jc_glyph_bitmap *out) {
  if (!dw_init()) return 0;
  int kind = font_kind(family);
  IDWriteFontCollection *coll = NULL;
  if (FAILED(g_dw_factory->lpVtbl->GetSystemFontCollection(g_dw_factory, &coll, FALSE)) || !coll)
    return 0;
  const wchar_t *cand[3];
  cand[0] = dw_family_name(family, kind);
  cand[1] = kind == 1 ? L"Times New Roman" : kind == 2 ? L"Courier New" : L"Arial";
  cand[2] = kind == 1 ? L"Georgia" : kind == 2 ? L"Consolas" : L"Tahoma";
  UINT32 famIndex = 0;
  BOOL found = FALSE;
  for (int i = 0; i < 3; i++) {
    if (SUCCEEDED(coll->lpVtbl->FindFamilyName(coll, cand[i], &famIndex, &found)) && found) break;
    found = FALSE;
  }
  if (!found) { coll->lpVtbl->Release(coll); return 0; }
  IDWriteFontFamily *fam = NULL;
  if (FAILED(coll->lpVtbl->GetFontFamily(coll, famIndex, &fam)) || !fam) {
    coll->lpVtbl->Release(coll); return 0;
  }
  coll->lpVtbl->Release(coll);
  IDWriteFont *font = NULL;
  DWRITE_FONT_WEIGHT weight = (style & 1) ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
  DWRITE_FONT_STYLE fstyle = (style & 2) ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
  if (FAILED(fam->lpVtbl->GetFirstMatchingFont(fam, weight, DWRITE_FONT_STRETCH_NORMAL,
                                              fstyle, &font)) || !font) {
    fam->lpVtbl->Release(fam); return 0;
  }
  fam->lpVtbl->Release(fam);
  IDWriteFontFace *face = NULL;
  if (FAILED(font->lpVtbl->CreateFontFace(font, &face)) || !face) {
    font->lpVtbl->Release(font); return 0;
  }
  font->lpVtbl->Release(font);
  UINT32 cp32 = (UINT32)(cp & 0xffff);
  UINT16 gid = 0;
  if (FAILED(face->lpVtbl->GetGlyphIndices(face, &cp32, 1, &gid))) {
    face->lpVtbl->Release(face); return 0;
  }
  if (gid == 0 && cp != '?') {
    cp32 = '?';
    if (FAILED(face->lpVtbl->GetGlyphIndices(face, &cp32, 1, &gid))) {
      face->lpVtbl->Release(face); return 0;
    }
  }
  DWRITE_GLYPH_METRICS gm;
  memset(&gm, 0, sizeof gm);
  face->lpVtbl->GetDesignGlyphMetrics(face, &gid, 1, &gm, FALSE);
  DWRITE_GLYPH_RUN run;
  memset(&run, 0, sizeof run);
  run.fontFace = face;
  run.fontEmSize = (FLOAT)size;
  run.glyphCount = 1;
  run.glyphIndices = &gid;
  IDWriteGlyphRunAnalysis *ana = NULL;
  HRESULT hr = g_dw_factory->lpVtbl->CreateGlyphRunAnalysis(
      g_dw_factory, &run, 1.0f, NULL, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
      DWRITE_MEASURING_MODE_NATURAL, 0.0f, 0.0f, &ana);
  if (FAILED(hr) || !ana) { face->lpVtbl->Release(face); return 0; }
  RECT bounds;
  memset(&bounds, 0, sizeof bounds);
  if (FAILED(ana->lpVtbl->GetAlphaTextureBounds(ana, DWRITE_TEXTURE_ALIASED_1x1, &bounds))) {
    ana->lpVtbl->Release(ana); face->lpVtbl->Release(face); return 0;
  }
  int32_t w = (int32_t)(bounds.right - bounds.left);
  int32_t h = (int32_t)(bounds.bottom - bounds.top);
  DWRITE_FONT_METRICS fm;
  memset(&fm, 0, sizeof fm);
  face->lpVtbl->GetMetrics(face, &fm);
  uint16_t upem = fm.designUnitsPerEm ? fm.designUnitsPerEm : 1000;
  out->advance = (int32_t)((double)gm.advanceWidth * (double)size / (double)upem + 0.5);
  out->width = w > 0 ? w : 0;
  out->height = h > 0 ? h : 0;
  out->left = (int32_t)bounds.left;
  out->top = -(int32_t)bounds.top;
  out->alpha = NULL;
  if (w <= 0 || h <= 0) {
    ana->lpVtbl->Release(ana); face->lpVtbl->Release(face); return 1;
  }
  uint8_t *px = (uint8_t *)GC_MALLOC_ATOMIC((size_t)w * (size_t)h);
  if (!px) { ana->lpVtbl->Release(ana); face->lpVtbl->Release(face); return 0; }
  if (FAILED(ana->lpVtbl->CreateAlphaTexture(ana, DWRITE_TEXTURE_ALIASED_1x1, &bounds,
                                             px, (UINT32)((size_t)w * (size_t)h)))) {
    ana->lpVtbl->Release(ana); face->lpVtbl->Release(face); return 0;
  }
  ana->lpVtbl->Release(ana);
  face->lpVtbl->Release(face);
  out->alpha = px;
  return 1;
}

const char *jc_font_backend_name(void) { return dw_init() ? "DirectWrite" : "bitmap"; }

int jc_font_rasterize_glyph(const char *family, int32_t style, int32_t size,
                            int32_t codepoint, jc_glyph_bitmap *out) {
  if (!out) return 0;
  memset(out, 0, sizeof(*out));
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  return dw_glyph(family, style, size, codepoint, out);
}

int jc_font_query_metrics(const char *family, int32_t style, int32_t size,
                          jc_font_metrics *out) {
  if (!out) return 0;
  memset(out, 0, sizeof *out);
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  if (!dw_init()) return 0;
  IDWriteFontCollection *coll = NULL;
  if (FAILED(g_dw_factory->lpVtbl->GetSystemFontCollection(g_dw_factory, &coll, FALSE)) || !coll)
    return 0;
  int kind = font_kind(family);
  const wchar_t *cand[3];
  cand[0] = dw_family_name(family, kind);
  cand[1] = kind == 1 ? L"Times New Roman" : kind == 2 ? L"Courier New" : L"Arial";
  cand[2] = kind == 1 ? L"Georgia" : kind == 2 ? L"Consolas" : L"Tahoma";
  UINT32 famIndex = 0; BOOL found = FALSE;
  for (int i = 0; i < 3; i++) {
    if (SUCCEEDED(coll->lpVtbl->FindFamilyName(coll, cand[i], &famIndex, &found)) && found) break;
    found = FALSE;
  }
  if (!found) { coll->lpVtbl->Release(coll); return 0; }
  IDWriteFontFamily *fam = NULL;
  if (FAILED(coll->lpVtbl->GetFontFamily(coll, famIndex, &fam)) || !fam) {
    coll->lpVtbl->Release(coll); return 0;
  }
  coll->lpVtbl->Release(coll);
  IDWriteFont *font = NULL;
  DWRITE_FONT_WEIGHT weight = (style & 1) ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
  DWRITE_FONT_STYLE fstyle = (style & 2) ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
  if (FAILED(fam->lpVtbl->GetFirstMatchingFont(fam, weight, DWRITE_FONT_STRETCH_NORMAL,
                                              fstyle, &font)) || !font) {
    fam->lpVtbl->Release(fam); return 0;
  }
  fam->lpVtbl->Release(fam);
  IDWriteFontFace *face = NULL;
  if (FAILED(font->lpVtbl->CreateFontFace(font, &face)) || !face) {
    font->lpVtbl->Release(font); return 0;
  }
  font->lpVtbl->Release(font);
  DWRITE_FONT_METRICS fm;
  memset(&fm, 0, sizeof fm);
  face->lpVtbl->GetMetrics(face, &fm);
  face->lpVtbl->Release(face);
  double upem = fm.designUnitsPerEm ? (double)fm.designUnitsPerEm : 1000.0;
  int asc = (int)((double)fm.ascent * size / upem + 0.5);
  int desc = (int)((double)fm.descent * size / upem + 0.5);
  int lead = (int)((double)fm.lineGap * size / upem + 0.5);
  int adv = (int)((double)fm.designUnitsPerEm * 0.6 * size / upem + 0.5);
  if (asc <= 0) asc = (int)(size * 0.8 + 0.5);
  if (desc <= 0) desc = (int)(size * 0.2 + 0.5);
  out->ascent = asc; out->descent = desc; out->leading = lead;
  out->height = asc + desc + lead;
  out->max_ascent = asc; out->max_descent = desc; out->max_advance = adv;
  return 1;
}

int32_t jc_font_char_width(const char *family, int32_t style, int32_t size,
                           int32_t codepoint) {
  if (size <= 0) size = 12;
  if (size > 512) size = 512;
  jc_glyph_bitmap gb;
  if (dw_glyph(family, style, size, codepoint, &gb)) return gb.advance;
  return (int32_t)(size * 0.6 + 0.5);
}

int32_t jc_font_text_width(const char *family, int32_t style, int32_t size,
                           const uint32_t *codepoints, int32_t count) {
  if (!codepoints || count <= 0) return 0;
  int32_t total = 0;
  for (int32_t i = 0; i < count; i++) {
    if (codepoints[i] == '\n' || codepoints[i] == '\r') continue;
    total += jc_font_char_width(family, style, size, (int32_t)codepoints[i]);
  }
  return total;
}

static int g_dw_family_count;
static char **g_dw_families;
static void dw_build_families(void) {
  if (g_dw_families) return;
  static const char *fallback[] = {"Segoe UI", "Arial", "Consolas", "Times New Roman", "Courier New"};
  int n = 5;
  char **tmp = (char **)GC_MALLOC(sizeof(char *) * (size_t)n);
  for (int i = 0; i < n; i++) {
    size_t len = strlen(fallback[i]);
    char *copy = (char *)GC_MALLOC(len + 1);
    memcpy(copy, fallback[i], len + 1);
    tmp[i] = copy;
  }
  g_dw_families = tmp; g_dw_family_count = n;
}
int jc_font_family_count(void) { dw_build_families(); return g_dw_family_count; }
const char *jc_font_family_name(int index) {
  dw_build_families();
  if (index < 0 || index >= g_dw_family_count) return NULL;
  return g_dw_families[index];
}

#endif
