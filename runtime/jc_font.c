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

static void *ft_find_face(const char *family, int style) {
  const char *env = getenv("JC_FONT_PATH");
  if (env && env[0]) {
    void *f = ft_open_face(env);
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

#endif
