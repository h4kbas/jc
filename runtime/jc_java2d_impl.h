/* Java2D rendering pipeline and embedded font rasterizer.
 * Included by jc_awt.c after the shared AWT helpers. */
#include "jc_font.h"

/* 8x13 ASCII glyph cells (32..126), row-major eighth-bits-per-column. */
static const uint8_t awt_font_glyphs[95][13] = {
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 32 space */
  {0x00,0x00,0x40,0x40,0x40,0x40,0x40,0x40,0x00,0x40,0x00,0x00,0x00}, /* 33 ! */
  {0x00,0x00,0xe0,0xe0,0xa0,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 34 " */
  {0x00,0x00,0x28,0x28,0x7c,0x78,0x68,0xfc,0x50,0x50,0x00,0x00,0x00}, /* 35 # */
  {0x00,0x00,0x78,0xf8,0xf0,0x70,0x38,0x3c,0xfc,0x78,0x30,0x00,0x00}, /* 36 $ */
  {0x00,0x00,0x62,0xf2,0x94,0x74,0x09,0x0a,0x12,0x13,0x00,0x00,0x00}, /* 37 % */
  {0x00,0x00,0x38,0x68,0x68,0x30,0x74,0xcc,0xcc,0x7e,0x00,0x00,0x00}, /* 38 & */
  {0x00,0x00,0xc0,0xc0,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 39 ' */
  {0x00,0x00,0x20,0x20,0x40,0x40,0x40,0x40,0x40,0x40,0x60,0x20,0x00}, /* 40 ( */
  {0x00,0x00,0x40,0x40,0x60,0x20,0x20,0x20,0x20,0x60,0x40,0x40,0x00}, /* 41 ) */
  {0x00,0x00,0x20,0x70,0x60,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 42 * */
  {0x00,0x00,0x00,0x00,0x00,0x10,0x10,0xfc,0x10,0x10,0x00,0x00,0x00}, /* 43 + */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x40,0x40,0x00}, /* 44 , */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x60,0x60,0x00,0x00,0x00,0x00,0x00}, /* 45 - */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x40,0x00,0x00,0x00}, /* 46 . */
  {0x00,0x00,0x20,0x20,0x20,0x40,0x40,0x40,0x80,0x80,0x00,0x00,0x00}, /* 47 / */
  {0x00,0x00,0x30,0x48,0xcc,0xcc,0xcc,0xcc,0x48,0x78,0x00,0x00,0x00}, /* 48 0 */
  {0x00,0x00,0x10,0x30,0x70,0x10,0x10,0x10,0x10,0x10,0x00,0x00,0x00}, /* 49 1 */
  {0x00,0x00,0x38,0x4c,0xcc,0x0c,0x38,0x60,0x40,0xfc,0x00,0x00,0x00}, /* 50 2 */
  {0x00,0x00,0x70,0x48,0x48,0x18,0x18,0x0c,0xcc,0x78,0x00,0x00,0x00}, /* 51 3 */
  {0x00,0x00,0x18,0x18,0x38,0x78,0x58,0xfc,0x18,0x18,0x00,0x00,0x00}, /* 52 4 */
  {0x00,0x00,0x78,0x40,0x40,0x78,0x4c,0x0c,0xcc,0x78,0x00,0x00,0x00}, /* 53 5 */
  {0x00,0x00,0x38,0x68,0x40,0xf8,0xcc,0xcc,0x4c,0x78,0x00,0x00,0x00}, /* 54 6 */
  {0x00,0x00,0xfc,0x0c,0x08,0x10,0x10,0x20,0x20,0x60,0x00,0x00,0x00}, /* 55 7 */
  {0x00,0x00,0x38,0x48,0x48,0x78,0x78,0xcc,0xcc,0x78,0x00,0x00,0x00}, /* 56 8 */
  {0x00,0x00,0x30,0x48,0xcc,0xcc,0x7c,0x0c,0x48,0x78,0x00,0x00,0x00}, /* 57 9 */
  {0x00,0x00,0x00,0x00,0x40,0x40,0x00,0x00,0x00,0x40,0x00,0x00,0x00}, /* 58 : */
  {0x00,0x00,0x00,0x00,0x40,0x00,0x00,0x00,0x00,0x40,0x40,0x40,0x00}, /* 59 ; */
  {0x00,0x00,0x00,0x00,0x00,0x0c,0x70,0xc0,0x38,0x0c,0x00,0x00,0x00}, /* 60 < */
  {0x00,0x00,0x00,0x00,0x00,0x00,0xfc,0x00,0xfc,0x00,0x00,0x00,0x00}, /* 61 = */
  {0x00,0x00,0x00,0x00,0x00,0xe0,0x38,0x0c,0x38,0xc0,0x00,0x00,0x00}, /* 62 > */
  {0x00,0x00,0x78,0x4c,0x4c,0x18,0x10,0x10,0x00,0x30,0x00,0x00,0x00}, /* 63 ? */
  {0x00,0x00,0x1f,0x20,0x4f,0x5b,0xd3,0xd2,0xdf,0x61,0x3b,0x0e,0x00}, /* 64 @ */
  {0x00,0x00,0x18,0x38,0x28,0x2c,0x6c,0x7c,0x46,0xc2,0x00,0x00,0x00}, /* 65 A */
  {0x00,0x00,0x7c,0x46,0x46,0x7c,0x7e,0x42,0x46,0x7c,0x00,0x00,0x00}, /* 66 B */
  {0x00,0x00,0x3c,0x66,0x42,0xc0,0xc0,0xc2,0x42,0x3c,0x00,0x00,0x00}, /* 67 C */
  {0x00,0x00,0x7c,0x46,0x42,0x42,0x42,0x42,0x46,0x7c,0x00,0x00,0x00}, /* 68 D */
  {0x00,0x00,0x7e,0x40,0x40,0x7c,0x7c,0x40,0x40,0x7e,0x00,0x00,0x00}, /* 69 E */
  {0x00,0x00,0x7c,0x40,0x40,0x7c,0x78,0x40,0x40,0x40,0x00,0x00,0x00}, /* 70 F */
  {0x00,0x00,0x3e,0x62,0x40,0xc0,0xcf,0xc1,0x63,0x3f,0x00,0x00,0x00}, /* 71 G */
  {0x00,0x00,0x42,0x42,0x42,0x7e,0x7e,0x42,0x42,0x42,0x00,0x00,0x00}, /* 72 H */
  {0x00,0x00,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x00,0x00,0x00}, /* 73 I */
  {0x00,0x00,0x08,0x08,0x08,0x08,0x08,0x88,0xc8,0x78,0x00,0x00,0x00}, /* 74 J */
  {0x00,0x00,0x46,0x4c,0x58,0x70,0x78,0x4c,0x44,0x46,0x00,0x00,0x00}, /* 75 K */
  {0x00,0x00,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x7c,0x00,0x00,0x00}, /* 76 L */
  {0x00,0x00,0x61,0x63,0x63,0x73,0x57,0x55,0x5d,0x4d,0x00,0x00,0x00}, /* 77 M */
  {0x00,0x00,0x62,0x62,0x72,0x52,0x4a,0x4e,0x46,0x46,0x00,0x00,0x00}, /* 78 N */
  {0x00,0x00,0x3e,0x63,0xc1,0xc1,0xc1,0xc1,0x63,0x3e,0x00,0x00,0x00}, /* 79 O */
  {0x00,0x00,0x7c,0x46,0x46,0x4e,0x78,0x40,0x40,0x40,0x00,0x00,0x00}, /* 80 P */
  {0x00,0x00,0x3e,0x63,0xc1,0xc1,0xc1,0xc1,0x67,0x3f,0x01,0x00,0x00}, /* 81 Q */
  {0x00,0x00,0x7c,0x42,0x42,0x7e,0x7e,0x42,0x42,0x42,0x00,0x00,0x00}, /* 82 R */
  {0x00,0x00,0x7c,0x46,0x40,0x78,0x1c,0x06,0x46,0x7c,0x00,0x00,0x00}, /* 83 S */
  {0x00,0x00,0xfe,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x00,0x00,0x00}, /* 84 T */
  {0x00,0x00,0x42,0x42,0x42,0x42,0x42,0x42,0x42,0x3c,0x00,0x00,0x00}, /* 85 U */
  {0x00,0x00,0xc6,0x46,0x44,0x64,0x2c,0x28,0x38,0x18,0x00,0x00,0x00}, /* 86 V */
  {0x00,0x00,0xcc,0xcc,0x4e,0x5a,0x72,0x73,0x33,0x31,0x00,0x00,0x00}, /* 87 W */
  {0x00,0x00,0x46,0x64,0x28,0x18,0x38,0x2c,0x64,0xc6,0x00,0x00,0x00}, /* 88 X */
  {0x00,0x00,0xc2,0x66,0x2c,0x38,0x18,0x10,0x10,0x10,0x00,0x00,0x00}, /* 89 Y */
  {0x00,0x00,0xfe,0x0c,0x08,0x18,0x30,0x60,0x40,0xfe,0x00,0x00,0x00}, /* 90 Z */
  {0x00,0x00,0x60,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x60,0x40}, /* 91 [ */
  {0x00,0x00,0x80,0x80,0x00,0x40,0x40,0x40,0x20,0x20,0x00,0x00,0x00}, /* 92 backslash */
  {0x00,0x00,0xc0,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0xc0,0x40}, /* 93 ] */
  {0x00,0x00,0x20,0x70,0x50,0x58,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 94 ^ */
  {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xfc,0x00}, /* 95 _ */
  {0x00,0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* 96 ` */
  {0x00,0x00,0x00,0x00,0x78,0x48,0x18,0xf8,0xc8,0xfc,0x00,0x00,0x00}, /* 97 a */
  {0x00,0x00,0xc0,0xc0,0xf8,0xcc,0xc4,0xc4,0xcc,0xf8,0x00,0x00,0x00}, /* 98 b */
  {0x00,0x00,0x00,0x00,0x70,0x48,0xc0,0xc0,0xc8,0x78,0x00,0x00,0x00}, /* 99 c */
  {0x00,0x00,0x0c,0x0c,0x7c,0x4c,0xcc,0xcc,0xcc,0x7c,0x00,0x00,0x00}, /* 100 d */
  {0x00,0x00,0x00,0x00,0x78,0x48,0xfc,0xf8,0xc8,0x78,0x00,0x00,0x00}, /* 101 e */
  {0x00,0x00,0x60,0x40,0xe0,0x40,0x40,0x40,0x40,0x40,0x00,0x00,0x00}, /* 102 f */
  {0x00,0x00,0x00,0x00,0x78,0x4c,0xcc,0xcc,0xcc,0x7c,0x08,0x78,0x30}, /* 103 g */
  {0x00,0x00,0xc0,0xc0,0xf8,0xc8,0xc8,0xc8,0xc8,0xc8,0x00,0x00,0x00}, /* 104 h */
  {0x00,0x00,0x40,0x00,0x40,0x40,0x40,0x40,0x40,0x40,0x00,0x00,0x00}, /* 105 i */
  {0x00,0x00,0x40,0x00,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0xc0,0x80}, /* 106 j */
  {0x00,0x00,0xc0,0xc0,0xc8,0xd0,0xf0,0xd0,0xd8,0xc8,0x00,0x00,0x00}, /* 107 k */
  {0x00,0x00,0xc0,0xc0,0xc0,0xc0,0xc0,0xc0,0xc0,0xc0,0x00,0x00,0x00}, /* 108 l */
  {0x00,0x00,0x00,0x00,0x7f,0xc9,0xc9,0xc9,0xc9,0xc9,0x00,0x00,0x00}, /* 109 m */
  {0x00,0x00,0x00,0x00,0x78,0xc8,0xc8,0xc8,0xc8,0xc8,0x00,0x00,0x00}, /* 110 n */
  {0x00,0x00,0x00,0x00,0x78,0x48,0xcc,0xcc,0xc8,0x78,0x00,0x00,0x00}, /* 111 o */
  {0x00,0x00,0x00,0x00,0x78,0xcc,0xc4,0xc4,0xcc,0xf8,0xc0,0xc0,0x00}, /* 112 p */
  {0x00,0x00,0x00,0x00,0x7c,0x4c,0xcc,0xcc,0xcc,0x7c,0x0c,0x0c,0x00}, /* 113 q */
  {0x00,0x00,0x00,0x00,0x70,0xc0,0xc0,0xc0,0xc0,0xc0,0x00,0x00,0x00}, /* 114 r */
  {0x00,0x00,0x00,0x00,0x70,0xc8,0x60,0x38,0xc8,0x78,0x00,0x00,0x00}, /* 115 s */
  {0x00,0x00,0x00,0x40,0xe0,0x40,0x40,0x40,0x40,0x60,0x00,0x00,0x00}, /* 116 t */
  {0x00,0x00,0x00,0x00,0x48,0xc8,0xc8,0xc8,0xc8,0x78,0x00,0x00,0x00}, /* 117 u */
  {0x00,0x00,0x00,0x00,0x88,0xc8,0x58,0x50,0x70,0x30,0x00,0x00,0x00}, /* 118 v */
  {0x00,0x00,0x00,0x00,0x99,0xdb,0x5a,0x7e,0x66,0x64,0x00,0x00,0x00}, /* 119 w */
  {0x00,0x00,0x00,0x00,0xc8,0x50,0x30,0x30,0x50,0xc8,0x00,0x00,0x00}, /* 120 x */
  {0x00,0x00,0x00,0x00,0x88,0xc8,0x50,0x50,0x70,0x20,0x20,0x60,0x00}, /* 121 y */
  {0x00,0x00,0x00,0x00,0xf8,0x18,0x30,0x20,0x40,0xf8,0x00,0x00,0x00}, /* 122 z */
  {0x00,0x00,0x60,0x40,0x40,0x40,0x40,0xc0,0x40,0x40,0x40,0x60,0x00}, /* 123 { */
  {0x00,0x00,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x40,0x00}, /* 124 | */
  {0x00,0x00,0x40,0x60,0x60,0x60,0x20,0x20,0x60,0x60,0x60,0x40,0x00}, /* 125 } */
  {0x00,0x00,0x00,0x00,0x00,0x60,0xb8,0x00,0x00,0x00,0x00,0x00,0x00}, /* 126 ~ */
};

/* ---------------------------------------------------------- transforms */
static void j2d_xf_identity(double *m) {
  m[0]=1; m[1]=0; m[2]=0; m[3]=1; m[4]=0; m[5]=0;
}
static void j2d_xf_init(awt_graphics *g) {
  if (!g) return;
  if (!g->xfInit) { j2d_xf_identity(g->xf); g->xfInit=1; }
}
static void j2d_xf_apply(const double *m, double x, double y, double *ox, double *oy) {
  *ox = m[0]*x + m[2]*y + m[4];
  *oy = m[1]*x + m[3]*y + m[5];
}
static int j2d_xf_inverse(const double *m, double *inv) {
  double det = m[0]*m[3] - m[1]*m[2];
  if (fabs(det) < 1e-12) return 0;
  inv[0]=m[3]/det; inv[1]=-m[1]/det; inv[2]=-m[2]/det; inv[3]=m[0]/det;
  inv[4]=(m[2]*m[5]-m[3]*m[4])/det;
  inv[5]=(m[1]*m[4]-m[0]*m[5])/det;
  return 1;
}
static void j2d_xf_concat(awt_graphics *g, double a, double b, double c, double d, double e, double f) {
  j2d_xf_init(g);
  double m[6], o[6];
  memcpy(o, g->xf, sizeof(o));
  m[0]=o[0]*a+o[2]*b; m[1]=o[1]*a+o[3]*b;
  m[2]=o[0]*c+o[2]*d; m[3]=o[1]*c+o[3]*d;
  m[4]=o[0]*e+o[2]*f+o[4]; m[5]=o[1]*e+o[3]*f+o[5];
  memcpy(g->xf, m, sizeof(m));
}
static void j2d_xf_set(awt_graphics *g, const double *m) {
  j2d_xf_init(g);
  if (m) memcpy(g->xf, m, sizeof(g->xf)); else j2d_xf_identity(g->xf);
}
static void j2d_xf_from_obj(awt_graphics *g, int64_t obj) {
  j2d_xf_init(g);
  if (!obj) { j2d_xf_identity(g->xf); return; }
  awt_affine *a = (awt_affine *)state8(obj, sizeof(awt_affine));
  g->xf[0]=a->a; g->xf[1]=a->b; g->xf[2]=a->c;
  g->xf[3]=a->d; g->xf[4]=a->e; g->xf[5]=a->f;
}
static int64_t j2d_xf_new_identity(void) {
  int64_t t = new_obj("java/awt/geom/AffineTransform");
  awt_affine *a = (awt_affine *)state8(t, sizeof(awt_affine));
  a->a=1; a->b=0; a->c=0; a->d=1; a->e=0; a->f=0;
  return t;
}

/* ------------------------------------------------------------- paths */
typedef struct j2d_cmd { int32_t type; double p[6]; } j2d_cmd;
typedef struct j2d_path {
  int32_t winding;
  int32_t n, cap;
  j2d_cmd *cmd;
  double cx, cy, sx, sy;
  int32_t has;
} j2d_path;
typedef struct j2d_round { double x,y,w,h,aw,ah; } j2d_round;
typedef struct j2d_arc { double x,y,w,h,start,extent; int32_t type; } j2d_arc;
typedef struct j2d_ac { int32_t rule; float alpha; } j2d_ac;
typedef struct j2d_frc { awt_affine xf; int32_t aa, frac; } j2d_frc;

enum { J2D_MOVE=0, J2D_LINE=1, J2D_QUAD=2, J2D_CUBIC=3, J2D_CLOSE=4 };

static j2d_path *j2d_path_of(int64_t o) {
  j2d_path *p = (j2d_path *)state8(o, sizeof(j2d_path));
  if (p && p->winding == 0 && p->n == 0 && p->cap == 0 && !p->cmd) p->winding = 1;
  return p;
}
static void j2d_path_clear(j2d_path *p) {
  if (!p) return;
  p->n=0; p->has=0; p->cx=p->cy=p->sx=p->sy=0;
}
static void j2d_path_push(j2d_path *p, int32_t type, double a, double b, double c, double d, double e, double f) {
  if (!p) return;
  if (p->n >= p->cap) {
    int32_t nc = p->cap ? p->cap * 2 : 16;
    j2d_cmd *np = (j2d_cmd *)GC_MALLOC(sizeof(j2d_cmd) * (size_t)nc);
    if (p->cmd && p->n) memcpy(np, p->cmd, sizeof(j2d_cmd) * (size_t)p->n);
    p->cmd = np; p->cap = nc;
  }
  j2d_cmd *cm = &p->cmd[p->n++];
  cm->type = type;
  cm->p[0]=a; cm->p[1]=b; cm->p[2]=c; cm->p[3]=d; cm->p[4]=e; cm->p[5]=f;
}
static void j2d_path_move(j2d_path *p, double x, double y) {
  if (!p) return;
  j2d_path_push(p, J2D_MOVE, x, y, 0,0,0,0);
  p->cx=p->sx=x; p->cy=p->sy=y; p->has=1;
}
static void j2d_path_line(j2d_path *p, double x, double y) {
  if (!p) return;
  if (!p->has) { j2d_path_move(p, x, y); return; }
  j2d_path_push(p, J2D_LINE, x, y, 0,0,0,0);
  p->cx=x; p->cy=y;
}
static void j2d_path_quad(j2d_path *p, double cx, double cy, double x, double y) {
  if (!p) return;
  if (!p->has) { j2d_path_move(p, cx, cy); }
  j2d_path_push(p, J2D_QUAD, cx, cy, x, y, 0,0);
  p->cx=x; p->cy=y;
}
static void j2d_path_cubic(j2d_path *p, double c1x, double c1y, double c2x, double c2y, double x, double y) {
  if (!p) return;
  if (!p->has) { j2d_path_move(p, c1x, c1y); }
  j2d_path_push(p, J2D_CUBIC, c1x, c1y, c2x, c2y, x, y);
  p->cx=x; p->cy=y;
}
static void j2d_path_close(j2d_path *p) {
  if (!p || !p->has) return;
  j2d_path_push(p, J2D_CLOSE, 0,0,0,0,0,0);
  p->cx=p->sx; p->cy=p->sy;
}
static void j2d_path_add_rect(j2d_path *p, double x, double y, double w, double h) {
  j2d_path_move(p, x, y);
  j2d_path_line(p, x+w, y);
  j2d_path_line(p, x+w, y+h);
  j2d_path_line(p, x, y+h);
  j2d_path_close(p);
}
static void j2d_path_add_ellipse(j2d_path *p, double x, double y, double w, double h) {
  double rx=w/2, ry=h/2, cx=x+rx, cy=y+ry;
  double k=0.5522847498307936;
  j2d_path_move(p, cx+rx, cy);
  j2d_path_cubic(p, cx+rx, cy+ry*k, cx+rx*k, cy+ry, cx, cy+ry);
  j2d_path_cubic(p, cx-rx*k, cy+ry, cx-rx, cy+ry*k, cx-rx, cy);
  j2d_path_cubic(p, cx-rx, cy-ry*k, cx-rx*k, cy-ry, cx, cy-ry);
  j2d_path_cubic(p, cx+rx*k, cy-ry, cx+rx, cy-ry*k, cx+rx, cy);
  j2d_path_close(p);
}
static void j2d_path_add_roundrect(j2d_path *p, double x, double y, double w, double h, double aw, double ah) {
  if (aw <= 0 || ah <= 0) { j2d_path_add_rect(p, x, y, w, h); return; }
  double rx=fmin(aw/2, w/2), ry=fmin(ah/2, h/2), k=0.5522847498307936;
  j2d_path_move(p, x+rx, y);
  j2d_path_line(p, x+w-rx, y);
  j2d_path_cubic(p, x+w-rx+rx*k, y, x+w, y+ry-ry*k, x+w, y+ry);
  j2d_path_line(p, x+w, y+h-ry);
  j2d_path_cubic(p, x+w, y+h-ry+ry*k, x+w-rx+rx*k, y+h, x+w-rx, y+h);
  j2d_path_line(p, x+rx, y+h);
  j2d_path_cubic(p, x+rx-rx*k, y+h, x, y+h-ry+ry*k, x, y+h-ry);
  j2d_path_line(p, x, y+ry);
  j2d_path_cubic(p, x, y+ry-ry*k, x+rx-rx*k, y, x+rx, y);
  j2d_path_close(p);
}
static void j2d_path_add_arc(j2d_path *p, double x, double y, double w, double h,
                             double start, double extent, int32_t type) {
  if (w <= 0 || h <= 0 || fabs(extent) < 1e-9) return;
  if (fabs(extent) >= 360.0) { j2d_path_add_ellipse(p, x, y, w, h); return; }
  double cx=x+w/2, cy=y+h/2, rx=w/2, ry=h/2;
  int n = (int)fmax(8, fabs(extent) / 8.0);
  double a0 = start * 3.14159265358979323846 / 180.0;
  double ae = extent * 3.14159265358979323846 / 180.0;
  int i;
  double px = cx + rx * cos(a0), py = cy - ry * sin(a0);
  if (type == 1 || type == 2) j2d_path_move(p, cx, cy);
  j2d_path_move(p, px, py);
  for (i=1;i<=n;i++) {
    double a=a0+ae*i/n;
    j2d_path_line(p, cx+rx*cos(a), cy-ry*sin(a));
  }
  if (type == 1 || type == 2) j2d_path_close(p);
}

static int64_t j2d_simple_bounds(int64_t o, double *x, double *y, double *w, double *h);
static void j2d_path_from_shape(j2d_path *out, int64_t o);
static void j2d_path_copy(j2d_path *dst, const j2d_path *src) {
  if (!dst || !src) return;
  j2d_path_clear(dst);
  dst->winding = src->winding ? src->winding : 1;
  if (src->n > 0) {
    dst->cmd = (j2d_cmd *)GC_MALLOC(sizeof(j2d_cmd) * (size_t)src->n);
    memcpy(dst->cmd, src->cmd, sizeof(j2d_cmd) * (size_t)src->n);
    dst->n = dst->cap = src->n;
  }
  dst->cx=src->cx; dst->cy=src->cy; dst->sx=src->sx; dst->sy=src->sy; dst->has=src->has;
}
static int64_t j2d_shape_class_is(int64_t o, const char *sub) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  return k && k->name && strstr(k->name, sub) != NULL;
}
static void j2d_path_from_shape(j2d_path *out, int64_t o) {
  j2d_path_clear(out);
  out->winding = 1;
  if (!o) return;
  const char *n = jc_class_of(o)->name;
  if (strstr(n, "Path2D") || strstr(n, "Area")) {
    j2d_path *src = j2d_path_of(o);
    if (src) j2d_path_copy(out, src);
    return;
  }
  if (strstr(n, "Ellipse2D")) {
    double x=0,y=0,w=0,h=0;
    if (strcmp(n, "java/awt/Rectangle") == 0) { int32_t ix,iy,iw,ih; rect_get_i(o,&ix,&iy,&iw,&ih); x=ix;y=iy;w=iw;h=ih; }
    else { awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r)); x=r->x;y=r->y;w=r->w;h=r->h; }
    j2d_path_add_ellipse(out,x,y,w,h); return;
  }
  if (strstr(n, "RoundRectangle2D")) {
    j2d_round *r=(j2d_round*)state8(o,sizeof(*r));
    j2d_path_add_roundrect(out,r->x,r->y,r->w,r->h,r->aw,r->ah); return;
  }
  if (strstr(n, "Arc2D")) {
    j2d_arc *r=(j2d_arc*)state8(o,sizeof(*r));
    j2d_path_add_arc(out,r->x,r->y,r->w,r->h,r->start,r->extent,r->type); return;
  }
  if (strstr(n, "Line2D")) {
    awt_line2d *l=(awt_line2d*)state8(o,sizeof(*l));
    j2d_path_move(out,l->x1,l->y1); j2d_path_line(out,l->x2,l->y2); return;
  }
  if (strcmp(n,"java/awt/Polygon")==0) {
    int64_t xs=*(int64_t*)((char*)(intptr_t)o+8);
    int64_t ys=*(int64_t*)((char*)(intptr_t)o+16);
    int32_t cnt=(int32_t)*(int64_t*)((char*)(intptr_t)o+24);
    if (cnt > 0 && xs && ys) {
      j2d_path_move(out, arr_i(xs,0), arr_i(ys,0));
      for (int32_t i=1;i<cnt;i++) j2d_path_line(out, arr_i(xs,i), arr_i(ys,i));
      j2d_path_close(out);
    }
    return;
  }
  double x=0,y=0,w=0,h=0;
  if (strcmp(n,"java/awt/Rectangle")==0) { int32_t ix,iy,iw,ih; rect_get_i(o,&ix,&iy,&iw,&ih); x=ix;y=iy;w=iw;h=ih; }
  else if (strcmp(n,"java/awt/geom/Line2D$Double")==0) {
    awt_line2d *l=(awt_line2d*)state8(o,sizeof(*l));
    j2d_path_move(out,l->x1,l->y1); j2d_path_line(out,l->x2,l->y2); return;
  } else { get_bounds_any(o,&x,&y,&w,&h); }
  j2d_path_add_rect(out,x,y,w,h);
}
static int j2d_path_bounds(const j2d_path *p, double *bx, double *by, double *bw, double *bh) {
  int any=0; double x0=0,y0=0,x1=0,y1=0;
  if (!p) return 0;
  for (int32_t i=0;i<p->n;i++) {
    const j2d_cmd *c=&p->cmd[i];
    int pts = c->type==J2D_MOVE||c->type==J2D_LINE ? 2 :
              c->type==J2D_QUAD ? 4 : c->type==J2D_CUBIC ? 6 : 0;
    if (c->type == J2D_MOVE && !p->has) { /* keep bounds */ }
    for (int k=0;k<pts;k+=2) {
      double x=c->p[k], y=c->p[k+1];
      if (!any) { x0=x1=x; y0=y1=y; any=1; }
      else { if (x<x0)x0=x; if(x>x1)x1=x; if(y<y0)y0=y; if(y>y1)y1=y; }
    }
  }
  if (!any) return 0;
  *bx=x0; *by=y0; *bw=x1-x0; *bh=y1-y0;
  return 1;
}
static int64_t j2d_simple_bounds(int64_t o, double *x, double *y, double *w, double *h) {
  if (!o) { *x=*y=*w=*h=0; return 0; }
  if (j2d_shape_class_is(o,"Path2D") || j2d_shape_class_is(o,"Area")) {
    return j2d_path_bounds(j2d_path_of(o),x,y,w,h);
  }
  get_bounds_any(o,x,y,w,h);
  return 1;
}

/* -------------------------------------------------- flattened polygons */
typedef struct j2d_poly { double *pts; int32_t n, cap; int32_t closed; } j2d_poly;
typedef struct j2d_polys { j2d_poly *p; int32_t n, cap; } j2d_polys;
static void j2d_poly_add(j2d_poly *p, double x, double y) {
  if (p->n >= p->cap) {
    int32_t nc = p->cap ? p->cap*2 : 16;
    double *np = (double*)GC_MALLOC(sizeof(double)*2*(size_t)nc);
    if (p->pts && p->n) memcpy(np,p->pts,sizeof(double)*2*(size_t)p->n);
    p->pts=np; p->cap=nc;
  }
  p->pts[2*p->n]=x; p->pts[2*p->n+1]=y; p->n++;
}
static j2d_poly *j2d_polys_new(j2d_polys *ps) {
  if (ps->n >= ps->cap) {
    int32_t nc = ps->cap ? ps->cap*2 : 4;
    j2d_poly *np=(j2d_poly*)GC_MALLOC(sizeof(j2d_poly)*(size_t)nc);
    if (ps->p && ps->n) memcpy(np,ps->p,sizeof(j2d_poly)*(size_t)ps->n);
    ps->p=np; ps->cap=nc;
  }
  j2d_poly *p=&ps->p[ps->n++];
  memset(p,0,sizeof(*p));
  return p;
}
static void j2d_flatten(const j2d_path *path, j2d_polys *ps) {
  memset(ps,0,sizeof(*ps));
  if (!path || path->n == 0) return;
  j2d_poly *cur=NULL;
  double cx=0,cy=0,sx=0,sy=0; int has=0;
  for (int32_t i=0;i<path->n;i++) {
    const j2d_cmd *c=&path->cmd[i];
    if (c->type==J2D_MOVE) {
      cur=j2d_polys_new(ps); j2d_poly_add(cur,c->p[0],c->p[1]);
      cx=sx=c->p[0]; cy=sy=c->p[1]; has=1;
    } else if (c->type==J2D_LINE) {
      if (!has) { cur=j2d_polys_new(ps); j2d_poly_add(cur,c->p[0],c->p[1]); sx=c->p[0]; sy=c->p[1]; has=1; }
      else { if (!cur) cur=j2d_polys_new(ps); j2d_poly_add(cur,c->p[0],c->p[1]); }
      cx=c->p[0]; cy=c->p[1];
    } else if (c->type==J2D_QUAD) {
      if (!cur) cur=j2d_polys_new(ps);
      double px=cx,py=cy, qx=c->p[0],qy=c->p[1], x=c->p[2],y=c->p[3];
      for (int k=1;k<=16;k++) {
        double t=k/16.0, u=1-t;
        j2d_poly_add(cur, u*u*px+2*u*t*qx+t*t*x, u*u*py+2*u*t*qy+t*t*y);
      }
      cx=x; cy=y;
    } else if (c->type==J2D_CUBIC) {
      if (!cur) cur=j2d_polys_new(ps);
      double px=cx,py=cy, a=c->p[0],b=c->p[1], d=c->p[2],e=c->p[3], x=c->p[4],y=c->p[5];
      for (int k=1;k<=24;k++) {
        double t=k/24.0, u=1-t;
        j2d_poly_add(cur, u*u*u*px+3*u*u*t*a+3*u*t*t*d+t*t*t*x,
                          u*u*u*py+3*u*u*t*b+3*u*t*t*e+t*t*t*y);
      }
      cx=x; cy=y;
    } else if (c->type==J2D_CLOSE) {
      if (cur) cur->closed=1;
      cx=sx; cy=sy;
    }
  }
}
static double j2d_dist2_seg(double px, double py, double x1, double y1, double x2, double y2) {
  double dx=x2-x1, dy=y2-y1, l2=dx*dx+dy*dy;
  double t = l2 > 1e-18 ? ((px-x1)*dx+(py-y1)*dy)/l2 : 0;
  if (t<0) t=0; if (t>1) t=1;
  double qx=x1+t*dx-px, qy=y1+t*dy-py;
  return qx*qx+qy*qy;
}
static int j2d_inside_fill(const j2d_polys *ps, double x, double y, int32_t winding) {
  int crossings=0, wn=0;
  for (int32_t k=0;k<ps->n;k++) {
    const j2d_poly *p=&ps->p[k];
    if (p->n < 2) continue;
    int cnt=p->n;
    for (int32_t i=0,j=cnt-1;i<cnt;j=i++) {
      double xi=p->pts[2*i], yi=p->pts[2*i+1];
      double xj=p->pts[2*j], yj=p->pts[2*j+1];
      if ((yi > y) != (yj > y)) {
        double cr = (xj-xi)*(y-yi)-(yj-yi)*(x-xi);
        double ix = (xj-xi)*(y-yi)/(yj-yi)+xi;
        if (x < ix) crossings++;
        if (yj > yi) { if (cr > 0 && x < ix) wn++; }
        else { if (cr < 0 && x < ix) wn--; }
      }
    }
  }
  return winding ? (wn != 0) : ((crossings & 1) != 0);
}
static int j2d_inside_stroke(const j2d_polys *ps, double x, double y, double width) {
  double r2=(width*0.5)*(width*0.5);
  for (int32_t k=0;k<ps->n;k++) {
    const j2d_poly *p=&ps->p[k];
    if (p->n == 0) continue;
    if (p->n == 1) {
      double dx=p->pts[0]-x, dy=p->pts[1]-y;
      if (dx*dx+dy*dy <= r2) return 1;
      continue;
    }
    for (int32_t i=0;i+1<p->n;i++) {
      if (j2d_dist2_seg(x,y,p->pts[2*i],p->pts[2*i+1],p->pts[2*i+2],p->pts[2*i+3]) <= r2) return 1;
    }
    if (p->closed) {
      if (j2d_dist2_seg(x,y,p->pts[2*(p->n-1)],p->pts[2*(p->n-1)+1],p->pts[0],p->pts[1]) <= r2) return 1;
    }
  }
  return 0;
}

/* ----------------------------------------------------------- compositing */
static uint32_t j2d_color_at(int64_t c) { return (uint32_t)color_argb(c); }
static void j2d_put_dev(awt_graphics *g, int32_t x, int32_t y, uint32_t argb, double coverage) {
  if (!g || !g->pix) return;
  if (x < 0 || y < 0 || x >= g->w || y >= g->h) return;
  if (g->hasClip && (x < g->clipX || y < g->clipY || x >= g->clipX+g->clipW || y >= g->clipY+g->clipH)) return;
  if (g->xorMode) {
    if (coverage > 0.5) g->pix[y*g->w+x] ^= (uint32_t)color_argb(g->xorColor);
    return;
  }
  int rule = 3; double compAlpha = 1.0;
  if (g->composite && strcmp(jc_class_of(g->composite)->name, "java/awt/AlphaComposite") == 0) {
    j2d_ac *ac = (j2d_ac*)state8(g->composite, sizeof(j2d_ac));
    if (ac) { rule = ac->rule; compAlpha = ac->alpha; }
  }
  if (coverage < 0) coverage = 0;
  if (coverage > 1) coverage = 1;
  double sr=((argb>>16)&255)/255.0, sg=((argb>>8)&255)/255.0, sb=(argb&255)/255.0;
  double sa=((argb>>24)&255)/255.0 * coverage * compAlpha;
  uint32_t old=g->pix[y*g->w+x];
  double dr=((old>>16)&255)/255.0, dg=((old>>8)&255)/255.0, db=(old&255)/255.0;
  double da=((old>>24)&255)/255.0;
  double fa=1, fb=1-sa;
  switch (rule) {
    case 1: fa=0; fb=0; break;                 /* CLEAR */
    case 2: fa=1; fb=0; break;                 /* SRC */
    case 3: fa=1; fb=1-sa; break;              /* SRC_OVER */
    case 4: fa=1-da; fb=1; break;              /* DST_OVER */
    case 5: fa=da; fb=0; break;                /* SRC_IN */
    case 6: fa=0; fb=sa; break;                /* DST_IN */
    case 7: fa=1-da; fb=0; break;              /* SRC_OUT */
    case 8: fa=0; fb=1-sa; break;              /* DST_OUT */
    case 9: fa=0; fb=1; break;                 /* DST */
    case 10: fa=da; fb=1-sa; break;            /* SRC_ATOP */
    case 11: fa=1-da; fb=sa; break;            /* DST_ATOP */
    case 12: fa=1-da; fb=1-sa; break;          /* XOR */
    default: break;
  }
  double wsa=sa*fa, wda=da*fb;
  double oa=wsa+wda;
  double orr=sr*wsa+dr*wda, og=sg*wsa+dg*wda, ob=sb*wsa+db*wda;
  if (oa > 1e-9) { orr/=oa; og/=oa; ob/=oa; }
  int ri=(int)(orr*255+0.5), gi=(int)(og*255+0.5), bi=(int)(ob*255+0.5), ai=(int)(oa*255+0.5);
  if (ri<0)ri=0; if(ri>255)ri=255; if(gi<0)gi=0; if(gi>255)gi=255; if(bi<0)bi=0; if(bi>255)bi=255; if(ai<0)ai=0; if(ai>255)ai=255;
  if (ai==0) g->pix[y*g->w+x] = 0;
  else g->pix[y*g->w+x] = ((uint32_t)ai<<24)|((uint32_t)ri<<16)|((uint32_t)gi<<8)|(uint32_t)bi;
}

/* -------------------------------------------------------------- paints */
typedef struct j2d_gpaint { float x1,y1,x2,y2; uint32_t c1,c2; int32_t cyclic; } j2d_gpaint;
typedef struct j2d_lingrad { float x1,y1,x2,y2; int32_t n; float *fr; uint32_t *cols; int32_t cycle; } j2d_lingrad;
typedef struct j2d_radgrad { float cx,cy,r; int32_t n; float *fr; uint32_t *cols; } j2d_radgrad;
typedef struct j2d_texpaint { int64_t image; double x,y,w,h; } j2d_texpaint;

static float j2d_arr_f(int64_t arr, int32_t i) {
  uint32_t u=(uint32_t)arr_i(arr,i); float f; memcpy(&f,&u,4); return f;
}
static uint32_t j2d_lerp_argb(uint32_t a, uint32_t b, double t) {
  if (t<0) t=0; if (t>1) t=1;
  int32_t ar=(a>>16)&255, ag=(a>>8)&255, ab=a&255, aa=(a>>24)&255;
  int32_t br=(b>>16)&255, bg=(b>>8)&255, bb=b&255, ba=(b>>24)&255;
  int32_t r=(int32_t)(ar+(br-ar)*t+0.5), g=(int32_t)(ag+(bg-ag)*t+0.5);
  int32_t bl=(int32_t)(ab+(bb-ab)*t+0.5), al=(int32_t)(aa+(ba-aa)*t+0.5);
  if (r<0) r=0; if (r>255) r=255; if (g<0) g=0; if (g>255) g=255;
  if (bl<0) bl=0; if (bl>255) bl=255; if (al<0) al=0; if (al>255) al=255;
  return ((uint32_t)al<<24)|((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)bl;
}
static uint32_t j2d_gradient_color(const float *fr, const uint32_t *cols, int32_t n, double t, int32_t cycle) {
  if (n <= 0) return 0;
  if (cycle==2) { t = t - floor(t); }
  else if (cycle==1) {
    double f=floor(t); t=t-f; if (((long long)f)&1) t=1-t;
  }
  if (t <= fr[0]) return cols[0];
  if (t >= fr[n-1]) return cols[n-1];
  for (int32_t i=1;i<n;i++) {
    if (t <= fr[i]) {
      double span=fr[i]-fr[i-1];
      double u=span>1e-9?(t-fr[i-1])/span:0;
      return j2d_lerp_argb(cols[i-1],cols[i],u);
    }
  }
  return cols[n-1];
}
static uint32_t j2d_paint_at(awt_graphics *g, double x, double y) {
  int64_t p=g->paint;
  if (!p) return j2d_color_at(g->color);
  const char *n=jc_class_of(p)->name;
  if (strcmp(n,"java/awt/Color")==0) return j2d_color_at(p);
  if (strcmp(n,"java/awt/GradientPaint")==0) {
    j2d_gpaint *gp=(j2d_gpaint*)state8(p,sizeof(*gp));
    double dx=gp->x2-gp->x1, dy=gp->y2-gp->y1, l2=dx*dx+dy*dy;
    double t=l2>1e-12?((x-gp->x1)*dx+(y-gp->y1)*dy)/l2:0;
    if (gp->cyclic) { t=t-floor(t); }
    return j2d_lerp_argb(gp->c1,gp->c2,t);
  }
  if (strcmp(n,"java/awt/LinearGradientPaint")==0) {
    j2d_lingrad *lg=(j2d_lingrad*)state8(p,sizeof(*lg));
    double dx=lg->x2-lg->x1, dy=lg->y2-lg->y1, l2=dx*dx+dy*dy;
    double t=l2>1e-12?((x-lg->x1)*dx+(y-lg->y1)*dy)/l2:0;
    return j2d_gradient_color(lg->fr,lg->cols,lg->n,t,lg->cycle);
  }
  if (strcmp(n,"java/awt/RadialGradientPaint")==0) {
    j2d_radgrad *rg=(j2d_radgrad*)state8(p,sizeof(*rg));
    double dx=x-rg->cx, dy=y-rg->cy;
    double t=rg->r>1e-9?sqrt(dx*dx+dy*dy)/rg->r:0;
    return j2d_gradient_color(rg->fr,rg->cols,rg->n,t,0);
  }
  if (strcmp(n,"java/awt/TexturePaint")==0) {
    j2d_texpaint *tp=(j2d_texpaint*)state8(p,sizeof(*tp));
    if (!tp->image || tp->w<=0 || tp->h<=0) return 0;
    awt_image *im=image_of(tp->image);
    if (!im || im->w<=0 || im->h<=0) return 0;
    double tx=fmod(x-tp->x,tp->w); if(tx<0)tx+=tp->w;
    double ty=fmod(y-tp->y,tp->h); if(ty<0)ty+=tp->h;
    int sx=(int)(tx*im->w/tp->w), sy=(int)(ty*im->h/tp->h);
    if(sx<0)sx=0; if(sx>=im->w)sx=im->w-1; if(sy<0)sy=0; if(sy>=im->h)sy=im->h-1;
    return im->pix[sy*im->w+sx];
  }
  return j2d_color_at(g->color);
}

/* ------------------------------------------------------------- rendering */
static int j2d_hint_on(awt_graphics *g, int32_t keyIdx, int32_t onIdx) {
  if (!g || !g->hints) return 0;
  int64_t k=jc_awt_static_obj(keyIdx);
  int64_t v=jc_map_get(g->hints,k);
  if (!v) return 0;
  if (v==jc_awt_static_obj(onIdx)) return 1;
  if (jc_class_of(v) && strcmp(jc_class_of(v)->name,"java/lang/String")==0) return seq(v,"On");
  return 0;
}
static int j2d_aa(awt_graphics *g) { return j2d_hint_on(g,22,26); }
static int j2d_text_aa(awt_graphics *g) { return j2d_hint_on(g,23,29) || j2d_hint_on(g,22,26); }
static double j2d_stroke_width(awt_graphics *g) {
  if (!g || !g->stroke) return 1.0;
  int64_t *st=(int64_t*)state8(g->stroke,48);
  if (!st) return 1.0;
  float w=bits_f(st[0]);
  return w>0?w:1.0;
}
static void j2d_render_path(awt_graphics *g, const j2d_path *path, int fill) {
  if (!g || !g->pix || !path || path->n==0) return;
  j2d_xf_init(g);
  double inv[6];
  if (!j2d_xf_inverse(g->xf,inv)) return;
  j2d_polys polys;
  j2d_flatten(path,&polys);
  if (polys.n==0) return;
  double bx,by,bw,bh;
  if (!j2d_path_bounds(path,&bx,&by,&bw,&bh)) return;
  double sw=fill?0:j2d_stroke_width(g);
  double pad=fill?0:sw;
  double csx=bx-pad, csy=by-pad, cw=bw+2*pad, ch=bh+2*pad;
  double x0=csx,y0=csy,x1=csx+cw,y1=csy+ch;
  double dx0,dy0,dx1,dy1,tx,ty;
  j2d_xf_apply(g->xf,x0,y0,&dx0,&dy0); j2d_xf_apply(g->xf,x1,y0,&tx,&ty);
  dx1=dx0; dy1=dy0;
  double ptsx[4]={x0,x1,x1,x0}, ptsy[4]={y0,y0,y1,y1};
  for (int i=0;i<4;i++) {
    double px,py; j2d_xf_apply(g->xf,ptsx[i],ptsy[i],&px,&py);
    if (i==0 || px<dx0) dx0=px; if (i==0 || py<dy0) dy0=py;
    if (i==0 || px>dx1) dx1=px; if (i==0 || py>dy1) dy1=py;
  }
  int ix0=(int)floor(dx0)-1, iy0=(int)floor(dy0)-1;
  int ix1=(int)ceil(dx1)+1, iy1=(int)ceil(dy1)+1;
  if (g->hasClip) {
    if (ix0<g->clipX) ix0=g->clipX; if (iy0<g->clipY) iy0=g->clipY;
    int cx1=g->clipX+g->clipW, cy1=g->clipY+g->clipH;
    if (ix1>cx1) ix1=cx1; if (iy1>cy1) iy1=cy1;
  }
  if (ix0<0) ix0=0; if (iy0<0) iy0=0;
  if (ix1>g->w) ix1=g->w; if (iy1>g->h) iy1=g->h;
  int aa= fill ? j2d_aa(g) : j2d_aa(g);
  int ns = aa ? 4 : 1;
  int32_t winding = path->winding ? path->winding : 1;
  for (int dy=iy0; dy<iy1; dy++) {
    for (int dx=ix0; dx<ix1; dx++) {
      int hits=0; double sumx=0,sumy=0;
      for (int sy=0; sy<ns; sy++) for (int sx=0; sx<ns; sx++) {
        double ddx=dx+(sx+0.5)/ns, ddy=dy+(sy+0.5)/ns;
        double ux,uy; j2d_xf_apply(inv,ddx,ddy,&ux,&uy);
        int inside = fill ? j2d_inside_fill(&polys,ux,uy,winding) : j2d_inside_stroke(&polys,ux,uy,sw);
        if (inside) { hits++; sumx+=ux; sumy+=uy; }
      }
      if (!hits) continue;
      double cov=(double)hits/(double)(ns*ns);
      double ux=sumx/hits, uy=sumy/hits;
      uint32_t col=j2d_paint_at(g,ux,uy);
      if (((col>>24)&255)==0 && cov<=0) continue;
      j2d_put_dev(g,dx,dy,col,cov);
    }
  }
}
static void j2d_clear_rect(awt_graphics *g, int32_t x, int32_t y, int32_t w, int32_t h, int32_t argb) {
  if (!g || !g->pix) return;
  j2d_xf_init(g);
  if (w<0){x+=w;w=-w;} if(h<0){y+=h;h=-h;}
  for(int32_t yy=0;yy<h;yy++) for(int32_t xx=0;xx<w;xx++) {
    double ddx,ddy; j2d_xf_apply(g->xf,x+xx+0.5,y+yy+0.5,&ddx,&ddy);
    int dx=(int)floor(ddx), dy=(int)floor(ddy);
    if(dx<0||dy<0||dx>=g->w||dy>=g->h) continue;
    if(g->hasClip && (dx<g->clipX||dy<g->clipY||dx>=g->clipX+g->clipW||dy>=g->clipY+g->clipH)) continue;
    g->pix[dy*g->w+dx]=(uint32_t)argb;
  }
}
static void j2d_draw_shape(awt_graphics *g, int64_t shape, int fill) {
  if (!g || !shape) return;
  j2d_path p; memset(&p,0,sizeof(p)); p.winding=1;
  j2d_path_from_shape(&p,shape);
  j2d_render_path(g,&p,fill);
}
static void j2d_stroke_shape(awt_graphics *g, int64_t shape) { j2d_draw_shape(g,shape,0); }
static void j2d_fill_rect_xy(awt_graphics *g, double x, double y, double w, double h) {
  j2d_path p; memset(&p,0,sizeof(p)); p.winding=1;
  j2d_path_add_rect(&p,x,y,w,h);
  j2d_render_path(g,&p,1);
}
static void j2d_stroke_rect_xy(awt_graphics *g, double x, double y, double w, double h) {
  j2d_path p; memset(&p,0,sizeof(p)); p.winding=1;
  j2d_path_add_rect(&p,x,y,w,h);
  j2d_render_path(g,&p,0);
}
static void j2d_stroke_line_xy(awt_graphics *g, double x1, double y1, double x2, double y2) {
  j2d_path p; memset(&p,0,sizeof(p)); p.winding=1;
  j2d_path_move(&p,x1,y1); j2d_path_line(&p,x2,y2);
  j2d_render_path(g,&p,0);
}
static void j2d_fill_ellipse_xy(awt_graphics *g, double x, double y, double w, double h, int fill) {
  j2d_path p; memset(&p,0,sizeof(p)); p.winding=1;
  j2d_path_add_ellipse(&p,x,y,w,h);
  j2d_render_path(g,&p,fill);
}

/* ------------------------------------------------------------- images */
static uint32_t j2d_sample_image(awt_image *im, double sx, double sy, int interp) {
  if (!im || im->w<=0 || im->h<=0) return 0;
  if (sx<0) sx=0; if (sy<0) sy=0;
  if (sx>im->w-1e-9) sx=im->w-1e-9; if (sy>im->h-1e-9) sy=im->h-1e-9;
  if (!interp) {
    int ix=(int)floor(sx), iy=(int)floor(sy);
    if(ix<0)ix=0;if(iy<0)iy=0;if(ix>=im->w)ix=im->w-1;if(iy>=im->h)iy=im->h-1;
    return im->pix[iy*im->w+ix];
  }
  int x0=(int)floor(sx), y0=(int)floor(sy), x1=x0+1, y1=y0+1;
  if(x0<0)x0=0;if(y0<0)y0=0;if(x1>=im->w)x1=im->w-1;if(y1>=im->h)y1=im->h-1;
  double fx=sx-floor(sx), fy=sy-floor(sy);
  uint32_t c00=im->pix[y0*im->w+x0], c10=im->pix[y0*im->w+x1];
  uint32_t c01=im->pix[y1*im->w+x0], c11=im->pix[y1*im->w+x1];
  uint32_t r00=j2d_lerp_argb(c00,c10,fx), r01=j2d_lerp_argb(c01,c11,fx);
  return j2d_lerp_argb(r00,r01,fy);
}
static void j2d_draw_image_impl(awt_graphics *g, int64_t img, double dx, double dy, double dw, double dh, int hasTx, int64_t txObj) {
  if (!g || !g->pix || !img) return;
  awt_image *im=image_of(img);
  if (!im || im->w<=0 || im->h<=0) return;
  j2d_xf_init(g);
  double save[6]; memcpy(save,g->xf,sizeof(save));
  if (hasTx) {
    double tx[6]; j2d_xf_identity(tx);
    if (txObj) { awt_affine *a=(awt_affine*)state8(txObj,sizeof(*a)); tx[0]=a->a;tx[1]=a->b;tx[2]=a->c;tx[3]=a->d;tx[4]=a->e;tx[5]=a->f; }
    j2d_xf_concat(g,tx[0],tx[1],tx[2],tx[3],tx[4],tx[5]);
  }
  double inv[6];
  if (!j2d_xf_inverse(g->xf,inv)) { memcpy(g->xf,save,sizeof(save)); return; }
  double x0=dx,y0=dy,x1=dx+dw,y1=dy+dh;
  double ddx0=0,ddy0=0,ddx1=0,ddy1=0;
  double px[4]={x0,x1,x1,x0}, py[4]={y0,y0,y1,y1};
  for (int i=0;i<4;i++) {
    double ax,ay; j2d_xf_apply(g->xf,px[i],py[i],&ax,&ay);
    if(i==0||ax<ddx0)ddx0=ax; if(i==0||ay<ddy0)ddy0=ay;
    if(i==0||ax>ddx1)ddx1=ax; if(i==0||ay>ddy1)ddy1=ay;
  }
  int ix0=(int)floor(ddx0)-1, iy0=(int)floor(ddy0)-1;
  int ix1=(int)ceil(ddx1)+1, iy1=(int)ceil(ddy1)+1;
  if(g->hasClip){ if(ix0<g->clipX)ix0=g->clipX; if(iy0<g->clipY)iy0=g->clipY; int cx1=g->clipX+g->clipW,cy1=g->clipY+g->clipH; if(ix1>cx1)ix1=cx1; if(iy1>cy1)iy1=cy1; }
  if(ix0<0)ix0=0; if(iy0<0)iy0=0; if(ix1>g->w)ix1=g->w; if(iy1>g->h)iy1=g->h;
  int interp=0;
  if (g->hints) {
    int64_t k=jc_awt_static_obj(25);
    int64_t v=jc_map_get(g->hints,k);
    if (v && (v==jc_awt_static_obj(35)||v==jc_awt_static_obj(37))) interp=1;
  }
  double rw = dw!=0?dw:im->w, rh=dh!=0?dh:im->h;
  for (int pyi=iy0;pyi<iy1;pyi++) for (int pxi=ix0;pxi<ix1;pxi++) {
    double ux,uy; j2d_xf_apply(inv,pxi+0.5,pyi+0.5,&ux,&uy);
    if (ux<x0||uy<y0||ux>=x1||uy>=y1) continue;
    double sx=(ux-x0)/rw*im->w, sy=(uy-y0)/rh*im->h;
    uint32_t col=j2d_sample_image(im,sx,sy,interp);
    if (((col>>24)&255)==0) continue;
    j2d_put_dev(g,pxi,pyi,col,1.0);
  }
  memcpy(g->xf,save,sizeof(save));
}

/* --------------------------------------------------------------- fonts */
static uint8_t j2d_glyph_mask(int32_t ch, int gx, int gy) {
  if (gx<0||gx>=8||gy<0||gy>=13) return 0;
  if (ch < 32 || ch > 126) ch = '?';
  return (awt_font_glyphs[ch-32][gy] >> (7-gx)) & 1;
}
static uint8_t j2d_glyph_pixel(int32_t ch, int style, double gx, double gy) {
  if (gx<0||gx>=8||gy<0||gy>=13) return 0;
  if (style & 2) gx -= (12.0-gy) * 0.22; /* italic */
  int ix=(int)floor(gx), iy=(int)floor(gy);
  uint8_t m=j2d_glyph_mask(ch,ix,iy);
  if ((style & 1) && !m) m=j2d_glyph_mask(ch,ix-1,iy); /* bold smear */
  if ((style & 1) && !m) m=j2d_glyph_mask(ch,ix+1,iy);
  return m;
}
static double j2d_glyph_alpha_at(const jc_glyph_bitmap *gb, int32_t x, int32_t y) {
  if (!gb->alpha || x < 0 || y < 0 || x >= gb->width || y >= gb->height) return 0.0;
  return (double)gb->alpha[(size_t)y * (size_t)gb->width + (size_t)x] / 255.0;
}
static double j2d_glyph_sample(const jc_glyph_bitmap *gb, double bx, double by) {
  double fx = bx - 0.5, fy = by - 0.5;
  int32_t x0 = (int32_t)floor(fx), y0 = (int32_t)floor(fy);
  double tx = fx - x0, ty = fy - y0;
  double a00 = j2d_glyph_alpha_at(gb, x0, y0);
  double a10 = j2d_glyph_alpha_at(gb, x0 + 1, y0);
  double a01 = j2d_glyph_alpha_at(gb, x0, y0 + 1);
  double a11 = j2d_glyph_alpha_at(gb, x0 + 1, y0 + 1);
  return (a00 * (1.0 - tx) + a10 * tx) * (1.0 - ty) +
         (a01 * (1.0 - tx) + a11 * tx) * ty;
}
static void j2d_draw_glyph_run(awt_graphics *g, int64_t font, double x, double y,
                               const int32_t *chars, int32_t n) {
  if (!g || !g->pix || n<=0) return;
  j2d_xf_init(g);
  double inv[6];
  if (!j2d_xf_inverse(g->xf,inv)) return;
  int32_t size=font_size_of(font);
  if (size<=0) size=12;
  awt_font *ft=font_of(font);
  int32_t style=ft?ft->style:0;
  const char *family="Dialog";
  char *family_alloc=NULL;
  if (ft && ft->name) { family_alloc=U(ft->name); if (family_alloc) family=family_alloc; }
  int aa=j2d_text_aa(g);
  int ns=aa?4:1;
  double pen=x;
  for (int32_t ci=0;ci<n;ci++) {
    int32_t ch=chars[ci];
    double adv=font_char_width(font,ch);
    if (ch=='\n') { pen=x; y+=size+2; continue; }
    if (ch=='\r') continue;
    if (ch!=' ' && ch!='\t' && adv>0) {
      jc_glyph_bitmap gb;
      memset(&gb,0,sizeof(gb));
      if (jc_font_rasterize_glyph(family,style,size,ch,&gb)) {
        if (gb.alpha && gb.width>0 && gb.height>0) {
          double gx0=pen+gb.left, gy0=y-gb.top;
          double gw=gb.width, gh=gb.height;
          double px[4]={gx0,gx0+gw,gx0+gw,gx0}, py[4]={gy0,gy0,gy0+gh,gy0+gh};
          double dx0=0,dy0=0,dx1=0,dy1=0;
          for(int i=0;i<4;i++){ double ax,ay; j2d_xf_apply(g->xf,px[i],py[i],&ax,&ay);
            if(i==0||ax<dx0)dx0=ax; if(i==0||ay<dy0)dy0=ay; if(i==0||ax>dx1)dx1=ax; if(i==0||ay>dy1)dy1=ay; }
          int ix0=(int)floor(dx0)-1, iy0=(int)floor(dy0)-1;
          int ix1=(int)ceil(dx1)+1, iy1=(int)ceil(dy1)+1;
          if(g->hasClip){if(ix0<g->clipX)ix0=g->clipX;if(iy0<g->clipY)iy0=g->clipY;int cx1=g->clipX+g->clipW,cy1=g->clipY+g->clipH;if(ix1>cx1)ix1=cx1;if(iy1>cy1)iy1=cy1;}
          if(ix0<0)ix0=0;if(iy0<0)iy0=0;if(ix1>g->w)ix1=g->w;if(iy1>g->h)iy1=g->h;
          for(int pyi=iy0;pyi<iy1;pyi++) for(int pxi=ix0;pxi<ix1;pxi++) {
            double cov=0, sux=pen, suy=y;
            if (aa) {
              double ux,uy; j2d_xf_apply(inv,pxi+0.5,pyi+0.5,&ux,&uy);
              double bx=ux-gx0, by=uy-gy0;
              if (bx>=0&&by>=0&&bx<gw&&by<gh) {
                cov=j2d_glyph_sample(&gb,bx,by);
                sux=ux; suy=uy;
              }
            } else {
              double ux,uy; j2d_xf_apply(inv,pxi+0.5,pyi+0.5,&ux,&uy);
              double bx=ux-gx0, by=uy-gy0;
              if (bx>=0&&by>=0&&bx<gw&&by<gh) {
                double a=j2d_glyph_alpha_at(&gb,(int32_t)floor(bx),(int32_t)floor(by));
                if (a>=0.5) { cov=1.0; sux=ux; suy=uy; }
              }
            }
            if (cov<=0) continue;
            uint32_t col=j2d_paint_at(g,sux,suy);
            j2d_put_dev(g,pxi,pyi,col,cov);
          }
        }
      } else {
        double gw=fmax(1.0,adv), gh=size;
        double gx0=pen, gy0=y-size*0.78;
        double px[4]={gx0,gx0+gw,gx0+gw,gx0}, py[4]={gy0,gy0,gy0+gh,gy0+gh};
        double dx0=0,dy0=0,dx1=0,dy1=0;
        for(int i=0;i<4;i++){ double ax,ay; j2d_xf_apply(g->xf,px[i],py[i],&ax,&ay);
          if(i==0||ax<dx0)dx0=ax; if(i==0||ay<dy0)dy0=ay; if(i==0||ax>dx1)dx1=ax; if(i==0||ay>dy1)dy1=ay; }
        int ix0=(int)floor(dx0)-1, iy0=(int)floor(dy0)-1;
        int ix1=(int)ceil(dx1)+1, iy1=(int)ceil(dy1)+1;
        if(g->hasClip){if(ix0<g->clipX)ix0=g->clipX;if(iy0<g->clipY)iy0=g->clipY;int cx1=g->clipX+g->clipW,cy1=g->clipY+g->clipH;if(ix1>cx1)ix1=cx1;if(iy1>cy1)iy1=cy1;}
        if(ix0<0)ix0=0;if(iy0<0)iy0=0;if(ix1>g->w)ix1=g->w;if(iy1>g->h)iy1=g->h;
        for(int pyi=iy0;pyi<iy1;pyi++) for(int pxi=ix0;pxi<ix1;pxi++) {
          int hits=0; double sux=0,suy=0;
          for(int sy=0;sy<ns;sy++) for(int sx=0;sx<ns;sx++) {
            double ddx=pxi+(sx+0.5)/ns, ddy=pyi+(sy+0.5)/ns;
            double ux,uy; j2d_xf_apply(inv,ddx,ddy,&ux,&uy);
            if(ux<gx0||uy<gy0||ux>=gx0+gw||uy>=gy0+gh) continue;
            double srcx=(ux-gx0)/gw*8.0, srcy=(uy-gy0)/gh*13.0;
            if (j2d_glyph_pixel(ch,style,srcx,srcy)) { hits++; sux+=ux; suy+=uy; }
          }
          if (!hits) continue;
          double cov=(double)hits/(double)(ns*ns);
          uint32_t col=j2d_paint_at(g,hits?sux/hits:pen,hits?suy/hits:y);
          j2d_put_dev(g,pxi,pyi,col,cov);
        }
      }
    }
    pen+=adv;
  }
}
static void j2d_draw_string(awt_graphics *g, int64_t str, double x, double y) {
  if (!g) return;
  if (!str) { throw_cls("java/lang/NullPointerException", NULL); return; }
  jc_string *s=(jc_string*)(intptr_t)str;
  int32_t *tmp=(int32_t*)GC_MALLOC(sizeof(int32_t)*(size_t)(s->length>0?s->length:1));
  for(int32_t i=0;i<s->length;i++) tmp[i]=s->chars[i];
  j2d_draw_glyph_run(g,g->font,x,y,tmp,s->length);
}
static void j2d_draw_chars(awt_graphics *g, int64_t arr, int32_t off, int32_t len, double x, double y) {
  if (!g || !arr || len<=0) return;
  int32_t *tmp=(int32_t*)GC_MALLOC(sizeof(int32_t)*(size_t)len);
  for (int32_t i=0;i<len;i++) tmp[i]=arr_i(arr,off+i);
  j2d_draw_glyph_run(g,g->font,x,y,tmp,len);
}
static void j2d_draw_bytes(awt_graphics *g, int64_t arr, int32_t off, int32_t len, double x, double y) {
  if (!g || !arr || len<=0) return;
  jc_array *a=(jc_array*)(intptr_t)arr;
  unsigned char *b=(unsigned char*)a->data;
  int32_t *tmp=(int32_t*)GC_MALLOC(sizeof(int32_t)*(size_t)len);
  for (int32_t i=0;i<len;i++) tmp[i]=b[off+i];
  j2d_draw_glyph_run(g,g->font,x,y,tmp,len);
}

/* ---------------------------------------------------------- misc helpers */
static int64_t j2d_new_rect2d(double x, double y, double w, double h) {
  int64_t r=new_obj("java/awt/geom/Rectangle2D$Double");
  awt_rect2d *rr=(awt_rect2d*)state8(r,sizeof(*rr));
  rr->x=x; rr->y=y; rr->w=w; rr->h=h; return r;
}
static int64_t j2d_new_point2d(double x, double y) {
  int64_t p=new_obj("java/awt/geom/Point2D$Double");
  awt_point2d *pp=(awt_point2d*)state8(p,sizeof(*pp));
  pp->x=x; pp->y=y; return p;
}
static void j2d_parse_gradient_arrays(int64_t frac, int64_t colors, int32_t *outN, float **outFr, uint32_t **outCols) {
  int32_t nf=frac?arr_len(frac):0;
  int32_t nc=colors?arr_len(colors):0;
  int32_t n=nf<nc?nf:nc;
  if (n<=0) n=2;
  float *fr=(float*)GC_MALLOC_ATOMIC(sizeof(float)*(size_t)n);
  uint32_t *cs=(uint32_t*)GC_MALLOC_ATOMIC(sizeof(uint32_t)*(size_t)n);
  for (int32_t i=0;i<n;i++) {
    fr[i] = (nf>0 && i<nf) ? j2d_arr_f(frac,i) : (i==0?0.0f:1.0f);
    if (i>0 && fr[i]<fr[i-1]) fr[i]=fr[i-1];
    uint32_t c = (nc>0 && i<nc) ? (uint32_t)color_argb(arr_get(colors,i)) : 0xff000000u;
    cs[i]=c;
  }
  *outN=n; *outFr=fr; *outCols=cs;
}
static int32_t j2d_cycle_of(int64_t obj) {
  if (!obj) return 0;
  int32_t v=*(int32_t*)((char*)(intptr_t)obj+8);
  if (v<0||v>2) v=0;
  return v;
}
static int64_t j2d_cycle_obj(int32_t v) {
  if (v<0||v>2) v=0;
  return jc_awt_static_obj(38+v);
}
static void j2d_set_frc(int64_t o, int64_t tx, int aa, int frac) {
  j2d_frc *f=(j2d_frc*)state8(o, sizeof(j2d_frc));
  memset(f,0,sizeof(*f));
  f->xf.a=1; f->xf.d=1;
  if (tx) { awt_affine *a=(awt_affine*)state8(tx,sizeof(*a)); f->xf=*a; }
  f->aa=aa; f->frac=frac;
}
static int64_t j2d_new_frc(int aa, int frac) {
  int64_t o=new_obj("java/awt/font/FontRenderContext");
  j2d_set_frc(o,0,aa,frac);
  return o;
}

/* ------------------------------------------------------- op dispatcher */
static int64_t j2d_dispatch(int32_t op, int64_t o,
                            int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                            int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                            int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                            int64_t a12, int64_t a13, int *handled) {
  (void)a8;(void)a9;(void)a10;(void)a11;(void)a12;(void)a13;
  *handled=1;
  switch (op) {
    /* Path2D */
    case AWT_Path2D_Double__init_:
    case AWT_Path2D_Double__init__2:
    case AWT_Path2D_Double__init__3:
    case AWT_Path2D_Float__init_:
    case AWT_Path2D_Float__init__2:
    case AWT_Path2D_Float__init__3: {
      j2d_path *p=j2d_path_of(o); j2d_path_clear(p); p->winding=1;
      if (op==AWT_Path2D_Double__init__2 || op==AWT_Path2D_Float__init__2) p->winding=(int32_t)a0?1:0;
      else if (op==AWT_Path2D_Double__init__3 || op==AWT_Path2D_Float__init__3) j2d_path_from_shape(p,a0);
      return 0;
    }
    case AWT_Path2D_moveTo: case AWT_Path2D_Double_moveTo: case AWT_Path2D_Float_moveTo:
      j2d_path_move(j2d_path_of(o),bits_d(a0),bits_d(a1)); return 0;
    case AWT_Path2D_lineTo: case AWT_Path2D_Double_lineTo: case AWT_Path2D_Float_lineTo:
      j2d_path_line(j2d_path_of(o),bits_d(a0),bits_d(a1)); return 0;
    case AWT_Path2D_quadTo: case AWT_Path2D_Double_quadTo: case AWT_Path2D_Float_quadTo:
      j2d_path_quad(j2d_path_of(o),bits_d(a0),bits_d(a1),bits_d(a2),bits_d(a3)); return 0;
    case AWT_Path2D_curveTo: case AWT_Path2D_Double_curveTo: case AWT_Path2D_Float_curveTo:
      j2d_path_cubic(j2d_path_of(o),bits_d(a0),bits_d(a1),bits_d(a2),bits_d(a3),bits_d(a4),bits_d(a5)); return 0;
    case AWT_Path2D_closePath: case AWT_Path2D_Double_closePath: case AWT_Path2D_Float_closePath:
      j2d_path_close(j2d_path_of(o)); return 0;
    case AWT_Path2D_reset: case AWT_Path2D_Double_reset: case AWT_Path2D_Float_reset:
      j2d_path_clear(j2d_path_of(o)); return 0;
    case AWT_Path2D_getCurrentPoint: case AWT_Path2D_Double_getCurrentPoint: case AWT_Path2D_Float_getCurrentPoint: {
      j2d_path *p=j2d_path_of(o);
      return p->has ? j2d_new_point2d(p->cx,p->cy) : 0;
    }
    case AWT_Path2D_getWindingRule: case AWT_Path2D_Double_getWindingRule: case AWT_Path2D_Float_getWindingRule:
      return j2d_path_of(o)->winding ? 1 : 0;
    case AWT_Path2D_setWindingRule: case AWT_Path2D_Double_setWindingRule: case AWT_Path2D_Float_setWindingRule:
      j2d_path_of(o)->winding=(int32_t)a0?1:0; return 0;
    case AWT_Path2D_contains: case AWT_Path2D_Double_contains: case AWT_Path2D_Float_contains: {
      j2d_path *p=j2d_path_of(o); j2d_polys ps; j2d_flatten(p,&ps);
      return j2d_inside_fill(&ps,bits_d(a0),bits_d(a1),p->winding);
    }
    case AWT_Path2D_contains_2: case AWT_Path2D_Double_contains_2: case AWT_Path2D_Float_contains_2: {
      double x=0,y=0;
      if (a0) {
        if(strcmp(jc_class_of(a0)->name,"java/awt/geom/Point2D$Double")==0){ awt_point2d *pp=(awt_point2d*)state8(a0,sizeof(*pp)); x=pp->x;y=pp->y; }
        else if(strcmp(jc_class_of(a0)->name,"java/awt/Point")==0){ x=point_x(a0);y=point_y(a0); }
        else { double *q=(double*)state8(a0,16); x=q[0];y=q[1]; }
      }
      j2d_path *p=j2d_path_of(o); j2d_polys ps; j2d_flatten(p,&ps);
      return j2d_inside_fill(&ps,x,y,p->winding);
    }
    case AWT_Path2D_getBounds2D: case AWT_Path2D_Double_getBounds2D: case AWT_Path2D_Float_getBounds2D: case AWT_Area_getBounds2D: {
      double x=0,y=0,w=0,h=0; j2d_path_bounds(j2d_path_of(o),&x,&y,&w,&h);
      return j2d_new_rect2d(x,y,w,h);
    }
    case AWT_Path2D_getBounds: case AWT_Path2D_Double_getBounds: case AWT_Path2D_Float_getBounds: {
      double x=0,y=0,w=0,h=0; j2d_path_bounds(j2d_path_of(o),&x,&y,&w,&h);
      return new_rect((int32_t)x,(int32_t)y,(int32_t)w,(int32_t)h);
    }
    case AWT_Path2D_transform: case AWT_Path2D_Double_transform: case AWT_Path2D_Float_transform: case AWT_Area_transform: {
      if (!a0) return 0;
      awt_affine *t=(awt_affine*)state8(a0,sizeof(*t));
      j2d_path *p=j2d_path_of(o);
      for (int32_t i=0;i<p->n;i++) {
        j2d_cmd *c=&p->cmd[i];
        int pts=c->type==J2D_MOVE||c->type==J2D_LINE?2:c->type==J2D_QUAD?4:c->type==J2D_CUBIC?6:0;
        for(int k=0;k<pts;k+=2){
          double x=c->p[k],y=c->p[k+1];
          c->p[k]=t->a*x+t->c*y+t->e; c->p[k+1]=t->b*x+t->d*y+t->f;
        }
      }
      {
        double x=p->cx,y=p->cy; p->cx=t->a*x+t->c*y+t->e; p->cy=t->b*x+t->d*y+t->f;
        x=p->sx;y=p->sy; p->sx=t->a*x+t->c*y+t->e; p->sy=t->b*x+t->d*y+t->f;
      }
      return 0;
    }
    /* Ellipse2D / RoundRectangle2D / Arc2D / Area */
    case AWT_Ellipse2D_Double__init_: {
      awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r));
      r->x=bits_d(a0);r->y=bits_d(a1);r->w=bits_d(a2);r->h=bits_d(a3); return 0;
    }
    case AWT_Ellipse2D_Double__init__2: memset(state8(o,sizeof(awt_rect2d)),0,sizeof(awt_rect2d)); return 0;
    case AWT_Ellipse2D_Float__init_: {
      awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r));
      r->x=bits_f(a0);r->y=bits_f(a1);r->w=bits_f(a2);r->h=bits_f(a3); return 0;
    }
    case AWT_Ellipse2D_Float__init__2: memset(state8(o,sizeof(awt_rect2d)),0,sizeof(awt_rect2d)); return 0;
    case AWT_RoundRectangle2D_Double__init_: {
      j2d_round *r=(j2d_round*)state8(o,sizeof(*r));
      r->x=bits_d(a0);r->y=bits_d(a1);r->w=bits_d(a2);r->h=bits_d(a3);r->aw=bits_d(a4);r->ah=bits_d(a5); return 0;
    }
    case AWT_RoundRectangle2D_Double__init__2: memset(state8(o,sizeof(j2d_round)),0,sizeof(j2d_round)); return 0;
    case AWT_RoundRectangle2D_Float__init_: {
      j2d_round *r=(j2d_round*)state8(o,sizeof(*r));
      r->x=bits_f(a0);r->y=bits_f(a1);r->w=bits_f(a2);r->h=bits_f(a3);r->aw=bits_f(a4);r->ah=bits_f(a5); return 0;
    }
    case AWT_RoundRectangle2D_Float__init__2: memset(state8(o,sizeof(j2d_round)),0,sizeof(j2d_round)); return 0;
    case AWT_RoundRectangle2D_getArcWidth: case AWT_RoundRectangle2D_Double_getArcWidth: case AWT_RoundRectangle2D_Float_getArcWidth:
      return d_bits(((j2d_round*)state8(o,sizeof(j2d_round)))->aw);
    case AWT_RoundRectangle2D_getArcHeight: case AWT_RoundRectangle2D_Double_getArcHeight: case AWT_RoundRectangle2D_Float_getArcHeight:
      return d_bits(((j2d_round*)state8(o,sizeof(j2d_round)))->ah);
    case AWT_Arc2D_Double__init_: {
      j2d_arc *r=(j2d_arc*)state8(o,sizeof(*r));
      r->x=bits_d(a0);r->y=bits_d(a1);r->w=bits_d(a2);r->h=bits_d(a3);
      r->start=bits_d(a4);r->extent=bits_d(a5);r->type=(int32_t)a6; return 0;
    }
    case AWT_Arc2D_Double__init__2: memset(state8(o,sizeof(j2d_arc)),0,sizeof(j2d_arc)); return 0;
    case AWT_Arc2D_Double__init__3: {
      j2d_arc *r=(j2d_arc*)state8(o,sizeof(*r));
      r->x=(int32_t)a0;r->y=(int32_t)a1;r->w=(int32_t)a2;r->h=(int32_t)a3;
      r->start=(int32_t)a4;r->extent=(int32_t)a5;r->type=(int32_t)a6; return 0;
    }
    case AWT_Arc2D_Float__init_: {
      j2d_arc *r=(j2d_arc*)state8(o,sizeof(*r));
      r->x=bits_f(a0);r->y=bits_f(a1);r->w=bits_f(a2);r->h=bits_f(a3);
      r->start=bits_f(a4);r->extent=bits_f(a5);r->type=(int32_t)a6; return 0;
    }
    case AWT_Arc2D_Float__init__2: memset(state8(o,sizeof(j2d_arc)),0,sizeof(j2d_arc)); return 0;
    case AWT_Arc2D_getAngleStart: case AWT_Arc2D_Double_getAngleStart: case AWT_Arc2D_Float_getAngleStart:
      return d_bits(((j2d_arc*)state8(o,sizeof(j2d_arc)))->start);
    case AWT_Arc2D_getAngleExtent: case AWT_Arc2D_Double_getAngleExtent: case AWT_Arc2D_Float_getAngleExtent:
      return d_bits(((j2d_arc*)state8(o,sizeof(j2d_arc)))->extent);
    case AWT_Arc2D_getArcType: case AWT_Arc2D_Double_getArcType: case AWT_Arc2D_Float_getArcType:
      return ((j2d_arc*)state8(o,sizeof(j2d_arc)))->type;
    case AWT_Area__init_: {
      j2d_path *p=j2d_path_of(o); j2d_path_from_shape(p,a0); return 0;
    }
    case AWT_Area_contains: {
      j2d_path *p=j2d_path_of(o); j2d_polys ps; j2d_flatten(p,&ps);
      return j2d_inside_fill(&ps,bits_d(a0),bits_d(a1),p->winding);
    }
    case AWT_Area_isEmpty: {
      j2d_path *p=j2d_path_of(o); double x,y,w,h; return !j2d_path_bounds(p,&x,&y,&w,&h);
    }
    /* Paints */
    case AWT_GradientPaint__init_:
    case AWT_GradientPaint__init__2: {
      j2d_gpaint *gp=(j2d_gpaint*)state8(o,sizeof(*gp));
      gp->x1=bits_f(a0); gp->y1=bits_f(a1); gp->c1=j2d_color_at(a2);
      gp->x2=bits_f(a3); gp->y2=bits_f(a4); gp->c2=j2d_color_at(a5);
      gp->cyclic=op==AWT_GradientPaint__init__2?(int32_t)a6:0; return 0;
    }
    case AWT_GradientPaint_getPoint1: { j2d_gpaint *g=(j2d_gpaint*)state8(o,sizeof(*g)); return j2d_new_point2d(g->x1,g->y1); }
    case AWT_GradientPaint_getPoint2: { j2d_gpaint *g=(j2d_gpaint*)state8(o,sizeof(*g)); return j2d_new_point2d(g->x2,g->y2); }
    case AWT_GradientPaint_getColor1: { j2d_gpaint *g=(j2d_gpaint*)state8(o,sizeof(*g)); return make_color((int32_t)g->c1); }
    case AWT_GradientPaint_getColor2: { j2d_gpaint *g=(j2d_gpaint*)state8(o,sizeof(*g)); return make_color((int32_t)g->c2); }
    case AWT_GradientPaint_isCyclic: return ((j2d_gpaint*)state8(o,sizeof(j2d_gpaint)))->cyclic;
    case AWT_LinearGradientPaint__init_:
    case AWT_LinearGradientPaint__init__2: {
      j2d_lingrad *lg=(j2d_lingrad*)state8(o,sizeof(*lg));
      memset(lg,0,sizeof(*lg));
      lg->x1=bits_f(a0);lg->y1=bits_f(a1);lg->x2=bits_f(a2);lg->y2=bits_f(a3);
      j2d_parse_gradient_arrays(a4,a5,&lg->n,&lg->fr,&lg->cols);
      lg->cycle=op==AWT_LinearGradientPaint__init__2?j2d_cycle_of(a6):0;
      return 0;
    }
    case AWT_LinearGradientPaint__init__3: {
      j2d_lingrad *lg=(j2d_lingrad*)state8(o,sizeof(*lg)); memset(lg,0,sizeof(*lg));
      if(a0){ if(strstr(jc_class_of(a0)->name,"Double")==0){ awt_point2d *p=(awt_point2d*)state8(a0,sizeof(*p));lg->x1=p->x;lg->y1=p->y; } else { awt_point2d *p=(awt_point2d*)state8(a0,sizeof(*p));lg->x1=p->x;lg->y1=p->y; } }
      if(a1){ awt_point2d *p=(awt_point2d*)state8(a1,sizeof(*p));lg->x2=p->x;lg->y2=p->y; }
      j2d_parse_gradient_arrays(a2,a3,&lg->n,&lg->fr,&lg->cols);
      return 0;
    }
    case AWT_LinearGradientPaint__init__4: {
      j2d_lingrad *lg=(j2d_lingrad*)state8(o,sizeof(*lg)); memset(lg,0,sizeof(*lg));
      if(a0){ awt_point2d *p=(awt_point2d*)state8(a0,sizeof(*p));lg->x1=p->x;lg->y1=p->y; }
      if(a1){ awt_point2d *p=(awt_point2d*)state8(a1,sizeof(*p));lg->x2=p->x;lg->y2=p->y; }
      j2d_parse_gradient_arrays(a2,a3,&lg->n,&lg->fr,&lg->cols);
      lg->cycle=j2d_cycle_of(a4);
      return 0;
    }
    case AWT_LinearGradientPaint_getStartPoint: { j2d_lingrad *g=(j2d_lingrad*)state8(o,sizeof(*g)); return j2d_new_point2d(g->x1,g->y1); }
    case AWT_LinearGradientPaint_getEndPoint: { j2d_lingrad *g=(j2d_lingrad*)state8(o,sizeof(*g)); return j2d_new_point2d(g->x2,g->y2); }
    case AWT_LinearGradientPaint_getFractions: case AWT_RadialGradientPaint_getFractions: {
      int32_t n=0; float *fr=NULL; uint32_t *cols=NULL;
      if(strcmp(jc_class_of(o)->name,"java/awt/RadialGradientPaint")==0){ j2d_radgrad *r=(j2d_radgrad*)state8(o,sizeof(*r)); n=r->n;fr=r->fr; }
      else { j2d_lingrad *r=(j2d_lingrad*)state8(o,sizeof(*r)); n=r->n;fr=r->fr; }
      int64_t arr=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[F"),n,4);
      for(int32_t i=0;i<n;i++){ uint32_t u; float f=fr[i]; memcpy(&u,&f,4); arr_i_set(arr,i,(int32_t)u); }
      return arr;
    }
    case AWT_LinearGradientPaint_getColors: case AWT_RadialGradientPaint_getColors: {
      int32_t n=0; uint32_t *cols=NULL;
      if(strcmp(jc_class_of(o)->name,"java/awt/RadialGradientPaint")==0){ j2d_radgrad *r=(j2d_radgrad*)state8(o,sizeof(*r)); n=r->n;cols=r->cols; }
      else { j2d_lingrad *r=(j2d_lingrad*)state8(o,sizeof(*r)); n=r->n;cols=r->cols; }
      int64_t arr=new_array_ref("[Ljava/awt/Color;",n);
      for(int32_t i=0;i<n;i++) arr_set(arr,i,make_color((int32_t)cols[i]));
      return arr;
    }
    case AWT_LinearGradientPaint_getCycleMethod:
      return j2d_cycle_obj(((j2d_lingrad*)state8(o,sizeof(j2d_lingrad)))->cycle);
    case AWT_RadialGradientPaint__init_: {
      j2d_radgrad *rg=(j2d_radgrad*)state8(o,sizeof(*rg)); memset(rg,0,sizeof(*rg));
      rg->cx=bits_f(a0);rg->cy=bits_f(a1);rg->r=bits_f(a2);
      j2d_parse_gradient_arrays(a3,a4,&rg->n,&rg->fr,&rg->cols); return 0;
    }
    case AWT_RadialGradientPaint__init__2: {
      j2d_radgrad *rg=(j2d_radgrad*)state8(o,sizeof(*rg)); memset(rg,0,sizeof(*rg));
      if(a0){ awt_point2d *p=(awt_point2d*)state8(a0,sizeof(*p)); rg->cx=p->x;rg->cy=p->y; }
      rg->r=bits_f(a1);
      j2d_parse_gradient_arrays(a2,a3,&rg->n,&rg->fr,&rg->cols); return 0;
    }
    case AWT_RadialGradientPaint_getCenterPoint: { j2d_radgrad *g=(j2d_radgrad*)state8(o,sizeof(*g)); return j2d_new_point2d(g->cx,g->cy); }
    case AWT_RadialGradientPaint_getRadius: { j2d_radgrad *g=(j2d_radgrad*)state8(o,sizeof(*g)); return f_bits(g->r); }
    case AWT_TexturePaint__init_: {
      j2d_texpaint *tp=(j2d_texpaint*)state8(o,sizeof(*tp)); memset(tp,0,sizeof(*tp));
      tp->image=a0; get_bounds_any(a1,&tp->x,&tp->y,&tp->w,&tp->h); return 0;
    }
    case AWT_TexturePaint_getImage: return ((j2d_texpaint*)state8(o,sizeof(j2d_texpaint)))->image;
    case AWT_TexturePaint_getAnchorRect: { j2d_texpaint *t=(j2d_texpaint*)state8(o,sizeof(*t)); return j2d_new_rect2d(t->x,t->y,t->w,t->h); }
    /* AlphaComposite */
    case AWT_AlphaComposite_getInstance:
    case AWT_AlphaComposite_getInstance_2: {
      int64_t ac=new_obj("java/awt/AlphaComposite");
      j2d_ac *s=(j2d_ac*)state8(ac,sizeof(j2d_ac));
      s->rule=(int32_t)a0; s->alpha=op==AWT_AlphaComposite_getInstance_2?bits_f(a1):1.0f; return ac;
    }
    case AWT_AlphaComposite_getRule: return ((j2d_ac*)state8(o,sizeof(j2d_ac)))->rule;
    case AWT_AlphaComposite_getAlpha: return f_bits(((j2d_ac*)state8(o,sizeof(j2d_ac)))->alpha);
    case AWT_AlphaComposite_equals: {
      if(!a0 || strcmp(jc_class_of(a0)->name,"java/awt/AlphaComposite")!=0) return 0;
      j2d_ac *x=(j2d_ac*)state8(o,sizeof(j2d_ac)), *y=(j2d_ac*)state8(a0,sizeof(j2d_ac));
      return x->rule==y->rule && x->alpha==y->alpha;
    }
    case AWT_AlphaComposite_hashCode: {
      j2d_ac *x=(j2d_ac*)state8(o,sizeof(j2d_ac)); int32_t ab; memcpy(&ab,&x->alpha,4);
      return x->rule*31+ab;
    }
    case AWT_AlphaComposite_derive: {
      int64_t ac=new_obj("java/awt/AlphaComposite");
      j2d_ac *s=(j2d_ac*)state8(ac,sizeof(j2d_ac));
      s->rule=(int32_t)a0; s->alpha=bits_f(a1); return ac;
    }
    /* BasicStroke */
    case AWT_BasicStroke__init__3: {
      int64_t *st=(int64_t*)state8(o,48); memset(st,0,48);
      st[0]=f_bits(bits_f(a0));
      ((int32_t*)((char*)st+8))[0]=(int32_t)a1;
      ((int32_t*)((char*)st+12))[0]=(int32_t)a2;
      float miter=10.0f; memcpy((char*)st+16,&miter,4);
      return 0;
    }
    case AWT_BasicStroke__init_: {
      int64_t *st=(int64_t*)state8(o,48); memset(st,0,48);
      st[0]=f_bits(bits_f(a0));
      ((int32_t*)((char*)st+8))[0]=(int32_t)a1;
      ((int32_t*)((char*)st+12))[0]=(int32_t)a2;
      float miter=bits_f(a3); if(miter<=0)miter=10.0f;
      memcpy((char*)st+16,&miter,4);
      ((int64_t*)((char*)st+24))[0]=a4;
      float phase=bits_f(a5); memcpy((char*)st+20,&phase,4);
      return 0;
    }
    case AWT_BasicStroke_getMiterLimit: {
      int64_t *st=(int64_t*)state8(o,48); float m; memcpy(&m,(char*)st+16,4);
      return f_bits(m>0?m:10.0f);
    }
    case AWT_BasicStroke_getDashArray: { int64_t *st=(int64_t*)state8(o,48); return ((int64_t*)((char*)st+24))[0]; }
    case AWT_BasicStroke_getDashPhase: { int64_t *st=(int64_t*)state8(o,48); float p; memcpy(&p,(char*)st+20,4); return f_bits(p); }
    /* Graphics2D */
    case AWT_Graphics2D_setBackground: { gfx_of(o)->background=a0; return 0; }
    case AWT_Graphics2D_getBackground: {
      awt_graphics *g=gfx_of(o);
      if(!g->background) g->background=make_color(0xffffffff);
      return g->background;
    }
    case AWT_Graphics2D_drawImage: {
      awt_graphics *g=gfx_of(o);
      awt_image *im=image_of(a0);
      j2d_draw_image_impl(g,a0,0,0,im?im->w:0,im?im->h:0,1,a1);
      return 1;
    }
    case AWT_Graphics2D_drawString_2:
      j2d_draw_string(gfx_of(o),a0,bits_f(a1),bits_f(a2));
      return 0;
    case AWT_Graphics2D_hit: {
      awt_graphics *g=gfx_of(o);
      double rx=0,ry=0,rw=0,rh=0,sx=0,sy=0,sw=0,sh=0;
      if(a0) get_bounds_any(a0,&rx,&ry,&rw,&rh);
      j2d_simple_bounds(a1,&sx,&sy,&sw,&sh);
      if (a2 && g->stroke) { double w=j2d_stroke_width(g); sx-=w; sy-=w; sw+=2*w; sh+=2*w; }
      double inv[6]; j2d_xf_init(g);
      if(!j2d_xf_inverse(g->xf,inv)) return 0;
      double c[4][2]={{rx,ry},{rx+rw,ry},{rx+rw,ry+rh},{rx,ry+rh}};
      double x0=0,y0=0,x1=0,y1=0;
      for(int i=0;i<4;i++){ double ax,ay; j2d_xf_apply(inv,c[i][0],c[i][1],&ax,&ay);
        if(i==0||ax<x0)x0=ax; if(i==0||ay<y0)y0=ay; if(i==0||ax>x1)x1=ax; if(i==0||ay>y1)y1=ay; }
      return !(x1<sx||x0>sx+sw||y1<sy||y0>sy+sh);
    }
    /* Fonts */
    case AWT_Font_getStringBounds: {
      int64_t s=a0; double w=font_str_width(o,s), h=font_size_of(o)+5.0;
      return j2d_new_rect2d(0,font_size_of(o)+3,w,h);
    }
    case AWT_Font_getStringBounds_2: {
      int32_t off=(int32_t)a1, len=(int32_t)a2; double w=0;
      for(int32_t i=0;i<len;i++) w+=font_char_width(o,arr_i(a0,off+i));
      return j2d_new_rect2d(0,font_size_of(o)+3,w,font_size_of(o)+5.0);
    }
    case AWT_Font_getMaxCharBounds: {
      double w=font_char_width(o,'W'); if (w < font_size_of(o)*0.8) w=font_size_of(o)*0.8;
      return j2d_new_rect2d(0,font_size_of(o)+3,w,font_size_of(o)+5.0);
    }
    case AWT_Font_getNumGlyphs: return 95;
    case AWT_Font_getMissingGlyphCode: return 0;
    case AWT_Font_getTransform: return j2d_xf_new_identity();
    case AWT_FontRenderContext_equals: {
      if(!a0 || strcmp(jc_class_of(a0)->name,"java/awt/font/FontRenderContext")!=0) return 0;
      j2d_frc *x=(j2d_frc*)state8(o,sizeof(j2d_frc)), *y=(j2d_frc*)state8(a0,sizeof(j2d_frc));
      return x->aa==y->aa && x->frac==y->frac && memcmp(&x->xf,&y->xf,sizeof(x->xf))==0;
    }
    case AWT_FontRenderContext_hashCode: {
      j2d_frc *x=(j2d_frc*)state8(o,sizeof(j2d_frc));
      return (int32_t)(x->xf.a*31+x->xf.e*17+x->aa*3+x->frac);
    }
    case AWT_GraphicsEnvironment_getAvailableFontFamilyNames_locale: {
      static const char *fb[] = {"Dialog", "DialogInput", "Monospaced", "SansSerif", "Serif"};
      int n = native_gui_active() ? jc_font_family_count() : 0;
      if (n > 0) {
        int64_t arr = new_array_ref("[Ljava/lang/String;", n);
        for (int i = 0; i < n; i++) {
          const char *nm = jc_font_family_name(i);
          arr_set(arr, i, S(nm ? nm : ""));
        }
        return arr;
      }
      int64_t arr=new_array_ref("[Ljava/lang/String;",5);
      for(int i=0;i<5;i++) arr_set(arr,i,S(fb[i]));
      return arr;
    }
    default:
      *handled=0;
      return 0;
  }
}
