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

#endif
