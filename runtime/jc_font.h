/* Platform font rasterization bridge for Java2D text.
 * Rasterizes glyphs with FreeType (Unix), CoreText (Apple) or DirectWrite
 * (Windows), falling back to the embedded bitmap font in jc_java2d_impl.h. */
#ifndef JC_FONT_H
#define JC_FONT_H

#include <stdint.h>

typedef struct jc_glyph_bitmap {
  int32_t width;
  int32_t height;
  int32_t left;     /* x offset from pen to left edge */
  int32_t top;      /* y offset from baseline to top edge (positive up) */
  int32_t advance;  /* horizontal advance in pixels */
  const uint8_t *alpha; /* width*height row-major coverage, NULL if empty */
} jc_glyph_bitmap;

/* Returns 1 when the platform backend produced a glyph (possibly empty),
 * 0 when the embedded fallback should be used. */
int jc_font_rasterize_glyph(const char *family, int32_t style, int32_t size,
                            int32_t codepoint, jc_glyph_bitmap *out);

/* "FreeType", "CoreText", "DirectWrite" or "bitmap". */
const char *jc_font_backend_name(void);

/* Native font metrics and text measurement.  Returns 1 when the platform
 * backend resolved the face, 0 when callers should use their fallback. */
typedef struct jc_font_metrics {
  int32_t ascent, descent, leading, height;
  int32_t max_ascent, max_descent, max_advance;
} jc_font_metrics;
int jc_font_query_metrics(const char *family, int32_t style, int32_t size,
                          jc_font_metrics *out);
int32_t jc_font_char_width(const char *family, int32_t style, int32_t size,
                           int32_t codepoint);
int32_t jc_font_text_width(const char *family, int32_t style, int32_t size,
                           const uint32_t *codepoints, int32_t count);

/* Installed system font families (fontconfig on Unix, CoreText on macOS,
 * DirectWrite on Windows).  Used by GraphicsEnvironment. */
int jc_font_family_count(void);
const char *jc_font_family_name(int index);

#endif
