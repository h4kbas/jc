/* Image codec primitives for ImageIO: PNG, JPEG, GIF, BMP and WBMP. */
#ifndef JC_CODECS_H
#define JC_CODECS_H

#include <stdint.h>

typedef struct jc_img_frame {
  int32_t w, h, delay;
  uint32_t *pix; /* ARGB */
} jc_img_frame;

/* Format enumeration used by ImageIO. */
#define JC_IMG_FMT_PNG 0
#define JC_IMG_FMT_JPEG 1
#define JC_IMG_FMT_GIF 2
#define JC_IMG_FMT_BMP 3
#define JC_IMG_FMT_WBMP 4
#define JC_IMG_FMT_UNKNOWN -1

int32_t jc_codec_detect(const uint8_t *data, int32_t len);
int32_t jc_codec_decode(const uint8_t *data, int32_t len, int32_t *fmt_out,
                        jc_img_frame **frames_out, int32_t *nframes_out);
uint8_t *jc_codec_encode(int32_t fmt, const uint32_t *pix, int32_t w, int32_t h,
                         int32_t *outlen, int32_t quality);

#endif
