/* Basic OpenGL runtime: headless-safe GL state machine plus LWJGL-style
 * capability/display entry points. Fixed-function transforms, buffers, shader
 * and texture object lifecycles, queries and errors are modeled so simple
 * OpenGL programs compile and run deterministically on every target. */
#include "jc.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define GL_MAX_OBJ 4096

static int32_t g_gl_init;
static int32_t g_gl_error;
static float g_clear_color[4] = {0, 0, 0, 1};
static double g_clear_depth = 1.0;
static int32_t g_clear_stencil;
static int32_t g_viewport[4] = {0, 0, 640, 480};
static int32_t g_scissor[4] = {0, 0, 640, 480};
static uint8_t g_enabled[4096];
static int32_t g_matrix_mode = 0x1700;
static float g_mv[16], g_proj[16];
static float g_mv_stack[32][16], g_proj_stack[32][16];
static int32_t g_mv_depth, g_proj_depth;
static float g_color[4] = {1, 1, 1, 1};
static int32_t g_current_program, g_bound_texture, g_bound_array_buf, g_bound_elem_buf;
static int32_t g_bound_vao, g_active_texture = 0x84C0;
static int32_t g_bound_tex_target;
static int32_t g_next_tex = 1, g_next_buf = 1, g_next_shader = 1;
static int32_t g_next_program = 1, g_next_vao = 1, g_next_list = 1;
static uint8_t g_tex_used[GL_MAX_OBJ], g_buf_used[GL_MAX_OBJ];
static uint8_t g_shader_used[GL_MAX_OBJ], g_program_used[GL_MAX_OBJ];
static uint8_t g_vao_used[GL_MAX_OBJ], g_list_used[GL_MAX_OBJ];
static int32_t g_gl_frames;
static int32_t g_gl_current;
static int32_t g_lwjgl_created, g_lwjgl_w = 640, g_lwjgl_h = 480;
static int64_t g_caps_obj;
static int32_t g_vertex_count, g_draw_calls;

static float gl_f(int64_t bits) {
  uint32_t u = (uint32_t)bits;
  float f;
  memcpy(&f, &u, 4);
  return f;
}
static double gl_d(int64_t bits) {
  double d;
  memcpy(&d, &bits, 8);
  return d;
}
static int64_t swt_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}
static char *obj_utf8(int64_t o) {
  if (o == 0) return NULL;
  if (jc_class_of(o) && strcmp(jc_class_of(o)->name, "java/lang/String") != 0) {
    int64_t s = jc_invoke_object_toString(o);
    if (s) o = s;
  }
  jc_string *str = (jc_string *)(intptr_t)o;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) {
      out[n++] = (char)(0xC0 | (c >> 6));
      out[n++] = (char)(0x80 | (c & 0x3F));
    } else {
      out[n++] = (char)(0xE0 | (c >> 12));
      out[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
      out[n++] = (char)(0x80 | (c & 0x3F));
    }
  }
  out[n] = 0;
  return out;
}

static void mat_identity(float *m) {
  for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}
static float *cur_mat(void) {
  return g_matrix_mode == 0x1701 ? g_proj : g_mv;
}
static void gl_ensure(void) {
  if (g_gl_init) return;
  g_gl_init = 1;
  mat_identity(g_mv);
  mat_identity(g_proj);
}
static void mat_mul(float *dst, const float *b) {
  float out[16];
  for (int col = 0; col < 4; col++) {
    for (int row = 0; row < 4; row++) {
      float s = 0;
      for (int k = 0; k < 4; k++) s += dst[k * 4 + row] * b[col * 4 + k];
      out[col * 4 + row] = s;
    }
  }
  memcpy(dst, out, sizeof out);
}
static void mat_translate(float x, float y, float z) {
  float *m = cur_mat();
  m[12] += m[0] * x + m[4] * y + m[8] * z;
  m[13] += m[1] * x + m[5] * y + m[9] * z;
  m[14] += m[2] * x + m[6] * y + m[10] * z;
  m[15] += m[3] * x + m[7] * y + m[11] * z;
}
static void mat_scale(float x, float y, float z) {
  float *m = cur_mat();
  for (int i = 0; i < 4; i++) { m[i] *= x; m[4 + i] *= y; m[8 + i] *= z; }
}
static void mat_rotate(float angle, float x, float y, float z) {
  const float d2r = 3.14159265358979323846f / 180.0f;
  float a = angle * d2r, c = cosf(a), s = sinf(a);
  float len = sqrtf(x * x + y * y + z * z);
  if (len == 0) return;
  x /= len; y /= len; z /= len;
  float r[16];
  mat_identity(r);
  r[0] = c + x * x * (1 - c); r[4] = x * y * (1 - c) - z * s; r[8] = x * z * (1 - c) + y * s;
  r[1] = y * x * (1 - c) + z * s; r[5] = c + y * y * (1 - c); r[9] = y * z * (1 - c) - x * s;
  r[2] = z * x * (1 - c) - y * s; r[6] = z * y * (1 - c) + x * s; r[10] = c + z * z * (1 - c);
  mat_mul(cur_mat(), r);
}
static void mat_ortho(double l, double r, double b, double t, double n, double f) {
  if (r == l || t == b || f == n) return;
  float o[16];
  mat_identity(o);
  o[0] = (float)(2.0 / (r - l));
  o[5] = (float)(2.0 / (t - b));
  o[10] = (float)(-2.0 / (f - n));
  o[12] = (float)(-(r + l) / (r - l));
  o[13] = (float)(-(t + b) / (t - b));
  o[14] = (float)(-(f + n) / (f - n));
  mat_mul(cur_mat(), o);
}
static void mat_frustum(double l, double r, double b, double t, double n, double f) {
  if (r == l || t == b || f == n || n == 0) return;
  float o[16];
  memset(o, 0, sizeof o);
  o[0] = (float)(2 * n / (r - l));
  o[5] = (float)(2 * n / (t - b));
  o[8] = (float)((r + l) / (r - l));
  o[9] = (float)((t + b) / (t - b));
  o[10] = (float)(-(f + n) / (f - n));
  o[11] = -1.0f;
  o[14] = (float)(-(2 * f * n) / (f - n));
  mat_mul(cur_mat(), o);
}

static int32_t arr_len(int64_t a) {
  return a ? ((jc_array *)(intptr_t)a)->length : 0;
}
static void arr_set_i32(int64_t a, int i, int32_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  *(int32_t *)(arr->data + (size_t)i * (size_t)arr->elem_size) = v;
}
static void arr_set_f32(int64_t a, int i, float v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  memcpy(arr->data + (size_t)i * (size_t)arr->elem_size, &v, 4);
}
static void arr_set_f64(int64_t a, int i, double v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  memcpy(arr->data + (size_t)i * (size_t)arr->elem_size, &v, 8);
}
static float arr_get_f32(int64_t a, int i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  float v = 0;
  memcpy(&v, arr->data + (size_t)i * (size_t)arr->elem_size, 4);
  return v;
}
static double arr_get_f64(int64_t a, int i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  double v = 0;
  memcpy(&v, arr->data + (size_t)i * (size_t)arr->elem_size, 8);
  return v;
}
static int32_t arr_get_i32(int64_t a, int i) {
  if (!a) return 0;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return 0;
  return *(int32_t *)(arr->data + (size_t)i * (size_t)arr->elem_size);
}

/* ---------------------------------------------------------- capabilities */

int64_t jc_gl_capabilities(void) {
  gl_ensure();
  if (!g_caps_obj) {
    jc_class *k = jc_class_for_name("org/lwjgl/opengl/GLCapabilities");
    g_caps_obj = k ? (int64_t)(intptr_t)jc_alloc(k) : 0;
    if (g_caps_obj) {
      for (int i = 0; i < 18; i++)
        *(int32_t *)((char *)(intptr_t)g_caps_obj + 8 + i * 8) = 1;
    }
  }
  return g_caps_obj;
}
int64_t jc_gl_capabilities_ext(int32_t ext) { (void)ext; return jc_gl_capabilities(); }
int64_t jc_gl_get_capabilities(void) { return jc_gl_capabilities(); }
void jc_gl_set_capabilities(int64_t c) { g_caps_obj = c; }
int64_t jc_gl_function_provider0(void) { return 0; }
int64_t jc_gl_function_provider1(int64_t name) { (void)name; return 0; }

/* ------------------------------------------------------------- LWJGL Display */

void jc_gl_display_create(void) { gl_ensure(); g_lwjgl_created = 1; }
void jc_gl_display_create_pf(int64_t pf) { (void)pf; jc_gl_display_create(); }
void jc_gl_display_destroy(void) { g_lwjgl_created = 0; }
void jc_gl_display_update(void) {}
int32_t jc_gl_display_is_created(void) { return g_lwjgl_created; }
void jc_gl_display_set_mode(int32_t w, int32_t h) { g_lwjgl_w = w; g_lwjgl_h = h; }
int32_t jc_gl_display_width(void) { return g_lwjgl_w; }
int32_t jc_gl_display_height(void) { return g_lwjgl_h; }
void jc_gl_display_sync(int32_t fps) { (void)fps; }
void jc_gl_display_mode_init(int64_t o, int32_t w, int32_t h) {
  *(int32_t *)((char *)(intptr_t)o + 8) = w;
  *(int32_t *)((char *)(intptr_t)o + 16) = h;
}
void jc_gl_display_mode_init3(int64_t o, int32_t w, int32_t h, int32_t freq) {
  jc_gl_display_mode_init(o, w, h);
  *(int32_t *)((char *)(intptr_t)o + 24) = freq;
}

/* --------------------------------------------------------------- GLCanvas */

void jc_swt_glcanvas_set_current(int64_t o) { (void)o; gl_ensure(); g_gl_current = 1; }
void jc_swt_glcanvas_swap_buffers(int64_t o) { (void)o; gl_ensure(); g_gl_frames++; }
int32_t jc_swt_glcanvas_is_current(int64_t o) { (void)o; return g_gl_current; }

/* ------------------------------------------------------------ GL11 state */

void jc_gl_glClear(int32_t mask) { (void)mask; gl_ensure(); g_draw_calls++; }
void jc_gl_glClearColor(int64_t r, int64_t g, int64_t b, int64_t a) {
  g_clear_color[0] = gl_f(r); g_clear_color[1] = gl_f(g);
  g_clear_color[2] = gl_f(b); g_clear_color[3] = gl_f(a);
}
void jc_gl_glClearDepth(int64_t d) { g_clear_depth = gl_d(d); }
void jc_gl_glClearStencil(int32_t s) { g_clear_stencil = s; }
void jc_gl_glEnable(int32_t cap) { if (cap >= 0 && cap < 4096) g_enabled[cap] = 1; }
void jc_gl_glDisable(int32_t cap) { if (cap >= 0 && cap < 4096) g_enabled[cap] = 0; }
int32_t jc_gl_glIsEnabled(int32_t cap) { return cap >= 0 && cap < 4096 ? g_enabled[cap] : 0; }
void jc_gl_glViewport(int32_t x, int32_t y, int32_t w, int32_t h) {
  g_viewport[0] = x; g_viewport[1] = y; g_viewport[2] = w; g_viewport[3] = h;
}
void jc_gl_glScissor(int32_t x, int32_t y, int32_t w, int32_t h) {
  g_scissor[0] = x; g_scissor[1] = y; g_scissor[2] = w; g_scissor[3] = h;
}
void jc_gl_glColor3f(int64_t r, int64_t g, int64_t b) {
  g_color[0] = gl_f(r); g_color[1] = gl_f(g); g_color[2] = gl_f(b); g_color[3] = 1;
}
void jc_gl_glColor4f(int64_t r, int64_t g, int64_t b, int64_t a) {
  g_color[0] = gl_f(r); g_color[1] = gl_f(g); g_color[2] = gl_f(b); g_color[3] = gl_f(a);
}
void jc_gl_glColor3d(int64_t r, int64_t g, int64_t b) {
  g_color[0] = (float)gl_d(r); g_color[1] = (float)gl_d(g); g_color[2] = (float)gl_d(b); g_color[3] = 1;
}
void jc_gl_glColor4d(int64_t r, int64_t g, int64_t b, int64_t a) {
  g_color[0] = (float)gl_d(r); g_color[1] = (float)gl_d(g);
  g_color[2] = (float)gl_d(b); g_color[3] = (float)gl_d(a);
}
void jc_gl_glColor3fv(int64_t a) {
  g_color[0] = arr_get_f32(a, 0); g_color[1] = arr_get_f32(a, 1);
  g_color[2] = arr_get_f32(a, 2); g_color[3] = 1;
}
void jc_gl_glColor4fv(int64_t a) {
  g_color[0] = arr_get_f32(a, 0); g_color[1] = arr_get_f32(a, 1);
  g_color[2] = arr_get_f32(a, 2); g_color[3] = arr_get_f32(a, 3);
}
void jc_gl_glColor4ub(int32_t r, int32_t g, int32_t b, int32_t a) {
  g_color[0] = (float)(r & 255) / 255.0f; g_color[1] = (float)(g & 255) / 255.0f;
  g_color[2] = (float)(b & 255) / 255.0f; g_color[3] = (float)(a & 255) / 255.0f;
}
void jc_gl_glBegin(int32_t mode) { (void)mode; g_vertex_count = 0; }
void jc_gl_glEnd(void) { g_draw_calls++; }
void jc_gl_glVertex2f(int64_t x, int64_t y) { (void)x; (void)y; g_vertex_count++; }
void jc_gl_glVertex2d(int64_t x, int64_t y) { (void)x; (void)y; g_vertex_count++; }
void jc_gl_glVertex2i(int32_t x, int32_t y) { (void)x; (void)y; g_vertex_count++; }
void jc_gl_glVertex3f(int64_t x, int64_t y, int64_t z) { (void)x; (void)y; (void)z; g_vertex_count++; }
void jc_gl_glVertex3d(int64_t x, int64_t y, int64_t z) { (void)x; (void)y; (void)z; g_vertex_count++; }
void jc_gl_glVertex3i(int32_t x, int32_t y, int32_t z) { (void)x; (void)y; (void)z; g_vertex_count++; }
void jc_gl_glVertex4f(int64_t x, int64_t y, int64_t z, int64_t w) { (void)x; (void)y; (void)z; (void)w; g_vertex_count++; }
void jc_gl_glVertex2fv(int64_t a) { (void)a; g_vertex_count++; }
void jc_gl_glVertex3fv(int64_t a) { (void)a; g_vertex_count++; }
void jc_gl_glNormal3f(int64_t x, int64_t y, int64_t z) { (void)x; (void)y; (void)z; }
void jc_gl_glTexCoord2f(int64_t u, int64_t v) { (void)u; (void)v; }
void jc_gl_glTexCoord2d(int64_t u, int64_t v) { (void)u; (void)v; }
void jc_gl_glMatrixMode(int32_t mode) { g_matrix_mode = mode; }
void jc_gl_glLoadIdentity(void) { gl_ensure(); mat_identity(cur_mat()); }
void jc_gl_glPushMatrix(void) {
  gl_ensure();
  if (g_matrix_mode == 0x1701) {
    if (g_proj_depth < 32) memcpy(g_proj_stack[g_proj_depth++], g_proj, sizeof g_proj);
  } else if (g_mv_depth < 32) memcpy(g_mv_stack[g_mv_depth++], g_mv, sizeof g_mv);
}
void jc_gl_glPopMatrix(void) {
  gl_ensure();
  if (g_matrix_mode == 0x1701) {
    if (g_proj_depth > 0) memcpy(g_proj, g_proj_stack[--g_proj_depth], sizeof g_proj);
  } else if (g_mv_depth > 0) memcpy(g_mv, g_mv_stack[--g_mv_depth], sizeof g_mv);
}
void jc_gl_glOrtho(int64_t l, int64_t r, int64_t b, int64_t t, int64_t n, int64_t f) {
  gl_ensure(); mat_ortho(gl_d(l), gl_d(r), gl_d(b), gl_d(t), gl_d(n), gl_d(f));
}
void jc_gl_glFrustum(int64_t l, int64_t r, int64_t b, int64_t t, int64_t n, int64_t f) {
  gl_ensure(); mat_frustum(gl_d(l), gl_d(r), gl_d(b), gl_d(t), gl_d(n), gl_d(f));
}
void jc_gl_glTranslatef(int64_t x, int64_t y, int64_t z) {
  gl_ensure(); mat_translate(gl_f(x), gl_f(y), gl_f(z));
}
void jc_gl_glTranslated(int64_t x, int64_t y, int64_t z) {
  gl_ensure(); mat_translate((float)gl_d(x), (float)gl_d(y), (float)gl_d(z));
}
void jc_gl_glRotatef(int64_t a, int64_t x, int64_t y, int64_t z) {
  gl_ensure(); mat_rotate(gl_f(a), gl_f(x), gl_f(y), gl_f(z));
}
void jc_gl_glRotated(int64_t a, int64_t x, int64_t y, int64_t z) {
  gl_ensure(); mat_rotate((float)gl_d(a), (float)gl_d(x), (float)gl_d(y), (float)gl_d(z));
}
void jc_gl_glScalef(int64_t x, int64_t y, int64_t z) {
  gl_ensure(); mat_scale(gl_f(x), gl_f(y), gl_f(z));
}
void jc_gl_glScaled(int64_t x, int64_t y, int64_t z) {
  gl_ensure(); mat_scale((float)gl_d(x), (float)gl_d(y), (float)gl_d(z));
}
void jc_gl_glLoadMatrixf(int64_t a) {
  gl_ensure(); float *m = cur_mat();
  for (int i = 0; i < 16; i++) m[i] = arr_get_f32(a, i);
}
void jc_gl_glLoadMatrixd(int64_t a) {
  gl_ensure(); float *m = cur_mat();
  for (int i = 0; i < 16; i++) m[i] = (float)arr_get_f64(a, i);
}
void jc_gl_glMultMatrixf(int64_t a) {
  gl_ensure(); float t[16];
  for (int i = 0; i < 16; i++) t[i] = arr_get_f32(a, i);
  mat_mul(cur_mat(), t);
}
void jc_gl_glMultMatrixd(int64_t a) {
  gl_ensure(); float t[16];
  for (int i = 0; i < 16; i++) t[i] = (float)arr_get_f64(a, i);
  mat_mul(cur_mat(), t);
}
void jc_gl_glFlush(void) {}
void jc_gl_glFinish(void) {}
int32_t jc_gl_glGetError(void) { int32_t e = g_gl_error; g_gl_error = 0; return e; }
int64_t jc_gl_glGetString(int32_t name) {
  switch (name) {
    case 0x1F00: return swt_str("jc");
    case 0x1F01: return swt_str("jc OpenGL (headless)");
    case 0x1F02: return swt_str("4.5 (Core Profile) jc");
    case 0x8B8C: return swt_str("4.50");
    case 0x1F03: return swt_str("GL_ARB_multitexture GL_ARB_vertex_buffer_object GL_ARB_shader_objects");
    default: return swt_str("");
  }
}
int64_t jc_gl_glGetStringi(int32_t name, int32_t index) {
  (void)name;
  if (index == 0) return swt_str("GL_ARB_multitexture");
  if (index == 1) return swt_str("GL_ARB_vertex_buffer_object");
  if (index == 2) return swt_str("GL_ARB_shader_objects");
  return swt_str("");
}
static int32_t get_int_value(int32_t pname) {
  gl_ensure();
  switch (pname) {
    case 0x0BA2: return g_viewport[2];
    case 0x0D33: return 16384;
    case 0x8869: return 16;
    case 0x8B8D: return g_current_program;
    case 0x8894: return g_bound_array_buf;
    case 0x8895: return g_bound_elem_buf;
    case 0x85B5: return g_bound_vao;
    case 0x84E0: return g_active_texture;
    case 0x0BA0: return g_matrix_mode;
    case 0x821B: return 4;
    case 0x821C: return 5;
    default: return 0;
  }
}
void jc_gl_glGetIntegerv(int32_t pname, int64_t out) {
  if (pname == 0x0BA2) {
    for (int i = 0; i < 4; i++) arr_set_i32(out, i, g_viewport[i]);
    return;
  }
  if (pname == 0x0C10) { /* GL_SCISSOR_BOX */
    for (int i = 0; i < 4; i++) arr_set_i32(out, i, g_scissor[i]);
    return;
  }
  arr_set_i32(out, 0, get_int_value(pname));
}
int32_t jc_gl_glGetInteger(int32_t pname) { return get_int_value(pname); }
void jc_gl_glGetFloatv(int32_t pname, int64_t out) {
  gl_ensure();
  float *m = NULL;
  if (pname == 0x0BA6) m = g_mv;
  else if (pname == 0x0BA7) m = g_proj;
  if (m) {
    for (int i = 0; i < 16; i++) arr_set_f32(out, i, m[i]);
    return;
  }
  if (pname == 0x0BA2) {
    for (int i = 0; i < 4; i++) arr_set_f32(out, i, (float)g_viewport[i]);
    return;
  }
  if (pname >= 0x0B00 && pname <= 0x0B12) {
    int idx = pname - 0x0B00;
    arr_set_f32(out, 0, idx >= 0 && idx < 4 ? g_color[idx] : 0);
    return;
  }
  arr_set_f32(out, 0, (float)get_int_value(pname));
}
void jc_gl_glGetDoublev(int32_t pname, int64_t out) {
  gl_ensure();
  float *m = NULL;
  if (pname == 0x0BA6) m = g_mv;
  else if (pname == 0x0BA7) m = g_proj;
  if (m) {
    for (int i = 0; i < 16; i++) arr_set_f64(out, i, (double)m[i]);
    return;
  }
  if (pname == 0x0BA2) {
    for (int i = 0; i < 4; i++) arr_set_f64(out, i, (double)g_viewport[i]);
    return;
  }
  arr_set_f64(out, 0, (double)get_int_value(pname));
}
void jc_gl_glGetBooleanv(int32_t pname, int64_t out) {
  if (!out) return;
  jc_array *arr = (jc_array *)(intptr_t)out;
  if (arr->length > 0) arr->data[0] = (char)jc_gl_glIsEnabled(pname);
}
void jc_gl_glDepthFunc(int32_t f) { (void)f; }
void jc_gl_glDepthMask(int32_t f) { (void)f; }
void jc_gl_glDepthRange(int64_t n, int64_t f) { (void)n; (void)f; }
void jc_gl_glBlendFunc(int32_t s, int32_t d) { (void)s; (void)d; }
void jc_gl_glBlendFuncSeparate(int32_t a, int32_t b, int32_t c, int32_t d) {
  (void)a; (void)b; (void)c; (void)d;
}
void jc_gl_glBlendEquation(int32_t m) { (void)m; }
void jc_gl_glLineWidth(int64_t w) { (void)w; }
void jc_gl_glPointSize(int64_t s) { (void)s; }
void jc_gl_glPolygonMode(int32_t f, int32_t m) { (void)f; (void)m; }
void jc_gl_glShadeModel(int32_t m) { (void)m; }
void jc_gl_glCullFace(int32_t m) { (void)m; }
void jc_gl_glFrontFace(int32_t m) { (void)m; }
void jc_gl_glPixelStorei(int32_t p, int32_t v) { (void)p; (void)v; }
void jc_gl_glActiveTexture(int32_t t) { g_active_texture = t; }

static int32_t next_id(int32_t *next, uint8_t *used) {
  int32_t id = *next;
  if (id <= 0 || id >= GL_MAX_OBJ) id = 1;
  for (int32_t tries = 0; tries < GL_MAX_OBJ; tries++) {
    if (!used[id]) { used[id] = 1; *next = id + 1; return id; }
    if (++id >= GL_MAX_OBJ) id = 1;
  }
  return 0;
}
int32_t jc_gl_glGenTextures(void) { return next_id(&g_next_tex, g_tex_used); }
void jc_gl_glGenTextures_arr(int64_t a) {
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) arr_set_i32(a, i, jc_gl_glGenTextures());
}
void jc_gl_glDeleteTextures(int32_t id) { if (id > 0 && id < GL_MAX_OBJ) g_tex_used[id] = 0; }
void jc_gl_glDeleteTextures_arr(int64_t a) {
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_gl_glDeleteTextures(arr_get_i32(a, i));
}
void jc_gl_glBindTexture(int32_t target, int32_t id) { g_bound_tex_target = target; g_bound_texture = id; }
int32_t jc_gl_glIsTexture(int32_t id) { return id > 0 && id < GL_MAX_OBJ ? g_tex_used[id] : 0; }
void jc_gl_glTexParameteri(int32_t t, int32_t p, int32_t v) { (void)t; (void)p; (void)v; }
void jc_gl_glTexParameterf(int32_t t, int32_t p, int64_t v) { (void)t; (void)p; (void)v; }
void jc_gl_glTexImage2D_bb(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                           int32_t f, int32_t g, int32_t h, int64_t p) {
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)p;
}
void jc_gl_glTexImage2D_bytes(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                              int32_t f, int32_t g, int32_t h, int64_t p) {
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)p;
}
void jc_gl_glTexSubImage2D_bb(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                              int32_t f, int32_t g, int32_t h, int64_t p) {
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)p;
}
int32_t jc_gl_glGenLists(int32_t range) { (void)range; return next_id(&g_next_list, g_list_used); }
void jc_gl_glNewList(int32_t list, int32_t mode) { (void)list; (void)mode; }
void jc_gl_glEndList(void) {}
void jc_gl_glCallList(int32_t list) { (void)list; g_draw_calls++; }
void jc_gl_glCallLists(int64_t lists) { (void)lists; g_draw_calls++; }
void jc_gl_glDeleteLists(int32_t list, int32_t range) {
  (void)range;
  if (list > 0 && list < GL_MAX_OBJ) g_list_used[list] = 0;
}
void jc_gl_glDrawArrays(int32_t mode, int32_t first, int32_t count) {
  (void)mode; (void)first; g_vertex_count += count; g_draw_calls++;
}
void jc_gl_glDrawElements(int32_t mode, int32_t count, int32_t type, int32_t indices) {
  (void)mode; (void)type; (void)indices; g_vertex_count += count; g_draw_calls++;
}
void jc_gl_glDrawElements_bb(int32_t mode, int32_t count, int32_t type, int64_t indices) {
  (void)mode; (void)type; (void)indices; g_vertex_count += count; g_draw_calls++;
}
void jc_gl_glReadPixels_bytes(int32_t x, int32_t y, int32_t w, int32_t h, int32_t f, int32_t t, int64_t p) {
  (void)x; (void)y; (void)w; (void)h; (void)f; (void)t; (void)p;
}
void jc_gl_glReadPixels_bb(int32_t x, int32_t y, int32_t w, int32_t h, int32_t f, int32_t t, int64_t p) {
  (void)x; (void)y; (void)w; (void)h; (void)f; (void)t; (void)p;
}
void jc_gl_glEnableClientState(int32_t c) { jc_gl_glEnable(c); }
void jc_gl_glDisableClientState(int32_t c) { jc_gl_glDisable(c); }
void jc_gl_glVertexPointer_bytes(int32_t s, int32_t t, int32_t st, int64_t p) { (void)s; (void)t; (void)st; (void)p; }
void jc_gl_glVertexPointer_bb(int32_t s, int32_t t, int32_t st, int64_t p) { (void)s; (void)t; (void)st; (void)p; }
void jc_gl_glColorPointer_bytes(int32_t s, int32_t t, int32_t st, int64_t p) { (void)s; (void)t; (void)st; (void)p; }
void jc_gl_glColorPointer_bb(int32_t s, int32_t t, int32_t st, int64_t p) { (void)s; (void)t; (void)st; (void)p; }
void jc_gl_glTexCoordPointer(int32_t s, int32_t t, int32_t st, int64_t p) { (void)s; (void)t; (void)st; (void)p; }

/* ------------------------------------------------------------- GL15 buffers */

int32_t jc_gl_glGenBuffers(void) { return next_id(&g_next_buf, g_buf_used); }
void jc_gl_glGenBuffers_arr(int64_t a) {
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) arr_set_i32(a, i, jc_gl_glGenBuffers());
}
void jc_gl_glDeleteBuffers(int32_t id) { if (id > 0 && id < GL_MAX_OBJ) g_buf_used[id] = 0; }
void jc_gl_glDeleteBuffers_arr(int64_t a) {
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_gl_glDeleteBuffers(arr_get_i32(a, i));
}
void jc_gl_glBindBuffer(int32_t target, int32_t id) {
  if (target == 0x8892) g_bound_array_buf = id;
  else if (target == 0x8893) g_bound_elem_buf = id;
}
void jc_gl_glBufferData_size(int32_t t, int64_t size, int32_t usage) { (void)t; (void)size; (void)usage; }
void jc_gl_glBufferData_farr(int32_t t, int64_t a, int32_t u) { (void)t; (void)a; (void)u; }
void jc_gl_glBufferData_iarr(int32_t t, int64_t a, int32_t u) { (void)t; (void)a; (void)u; }
void jc_gl_glBufferData_barr(int32_t t, int64_t a, int32_t u) { (void)t; (void)a; (void)u; }
void jc_gl_glBufferData_bb(int32_t t, int64_t a, int32_t u) { (void)t; (void)a; (void)u; }
void jc_gl_glBufferSubData_bytes(int32_t t, int64_t o, int32_t s, int64_t a) {
  (void)t; (void)o; (void)s; (void)a;
}
void jc_gl_glBufferSubData_bb(int32_t t, int64_t o, int64_t a) { (void)t; (void)o; (void)a; }

/* -------------------------------------------------------- GL20 shaders etc */

int32_t jc_gl_glCreateShader(int32_t type) {
  (void)type;
  return next_id(&g_next_shader, g_shader_used);
}
void jc_gl_glShaderSource(int32_t s, int64_t src) {
  (void)s; char *u = obj_utf8(src); (void)u;
}
void jc_gl_glShaderSource_arr(int32_t s, int64_t srcs) {
  (void)s;
  int32_t n = arr_len(srcs);
  for (int32_t i = 0; i < n; i++) {
    jc_array *a = (jc_array *)(intptr_t)srcs;
    if (i < a->length) {
      int64_t it = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
      char *u = obj_utf8(it); (void)u;
    }
  }
}
void jc_gl_glCompileShader(int32_t s) { (void)s; }
void jc_gl_glGetShaderiv(int32_t s, int32_t pname, int64_t out) {
  (void)s;
  int32_t v = 0;
  if (pname == 0x8B81) v = 1;
  else if (pname == 0x8B84 || pname == 0x8B88) v = 1;
  else if (pname == 0x8B80) v = 0x8B31;
  arr_set_i32(out, 0, v);
}
int32_t jc_gl_glGetShaderi(int32_t s, int32_t pname) {
  if (pname == 0x8B81) return 1;
  if (pname == 0x8B84 || pname == 0x8B88) return 1;
  if (pname == 0x8B80) return 0x8B31;
  (void)s;
  return 0;
}
int64_t jc_gl_glGetShaderInfoLog(int32_t s) { (void)s; return swt_str(""); }
int64_t jc_gl_glGetShaderSource(int32_t s) { (void)s; return swt_str(""); }
void jc_gl_glDeleteShader(int32_t s) { if (s > 0 && s < GL_MAX_OBJ) g_shader_used[s] = 0; }
int32_t jc_gl_glIsShader(int32_t s) { return s > 0 && s < GL_MAX_OBJ ? g_shader_used[s] : 0; }
int32_t jc_gl_glCreateProgram(void) { return next_id(&g_next_program, g_program_used); }
void jc_gl_glAttachShader(int32_t p, int32_t s) { (void)p; (void)s; }
void jc_gl_glDetachShader(int32_t p, int32_t s) { (void)p; (void)s; }
void jc_gl_glLinkProgram(int32_t p) { (void)p; }
void jc_gl_glUseProgram(int32_t p) { g_current_program = p; }
void jc_gl_glDeleteProgram(int32_t p) {
  if (p > 0 && p < GL_MAX_OBJ) g_program_used[p] = 0;
  if (g_current_program == p) g_current_program = 0;
}
int32_t jc_gl_glIsProgram(int32_t p) { return p > 0 && p < GL_MAX_OBJ ? g_program_used[p] : 0; }
void jc_gl_glValidateProgram(int32_t p) { (void)p; }
void jc_gl_glGetProgramiv(int32_t p, int32_t pname, int64_t out) {
  (void)p;
  int32_t v = 0;
  if (pname == 0x8B82) v = 1;
  else if (pname == 0x8B84) v = 1;
  else if (pname == 0x8B86 || pname == 0x8B89) v = 1;
  arr_set_i32(out, 0, v);
}
int32_t jc_gl_glGetProgrami(int32_t p, int32_t pname) {
  (void)p;
  if (pname == 0x8B82 || pname == 0x8B84 || pname == 0x8B86 || pname == 0x8B89) return 1;
  return 0;
}
int64_t jc_gl_glGetProgramInfoLog(int32_t p) { (void)p; return swt_str(""); }
static int32_t name_hash(const char *s) {
  uint32_t h = 2166136261u;
  for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return (int32_t)(h & 0x7fffffff);
}
void jc_gl_glBindAttribLocation(int32_t p, int32_t idx, int64_t name) {
  (void)p; (void)idx; (void)name;
}
int32_t jc_gl_glGetAttribLocation(int32_t p, int64_t name) {
  (void)p; char *u = obj_utf8(name);
  if (u && u[0] == 'a') return 0;
  int32_t h = name_hash(u);
  return h % 8;
}
int32_t jc_gl_glGetUniformLocation(int32_t p, int64_t name) {
  if (p <= 0 || p >= GL_MAX_OBJ || !g_program_used[p]) return -1;
  char *u = obj_utf8(name);
  int32_t h = name_hash(u);
  return (h % 512) + 1;
}
void jc_gl_glUniform1i(int32_t l, int32_t v) { (void)l; (void)v; }
void jc_gl_glUniform1f(int32_t l, int64_t v) { (void)l; (void)v; }
void jc_gl_glUniform2f(int32_t l, int64_t a, int64_t b) { (void)l; (void)a; (void)b; }
void jc_gl_glUniform3f(int32_t l, int64_t a, int64_t b, int64_t c) { (void)l; (void)a; (void)b; (void)c; }
void jc_gl_glUniform4f(int32_t l, int64_t a, int64_t b, int64_t c, int64_t d) {
  (void)l; (void)a; (void)b; (void)c; (void)d;
}
void jc_gl_glUniform1fv(int32_t l, int64_t v) { (void)l; (void)v; }
void jc_gl_glUniform2fv(int32_t l, int64_t v) { (void)l; (void)v; }
void jc_gl_glUniform3fv(int32_t l, int64_t v) { (void)l; (void)v; }
void jc_gl_glUniform4fv(int32_t l, int64_t v) { (void)l; (void)v; }
void jc_gl_glUniformMatrix4fv(int32_t l, int32_t t, int64_t v) { (void)l; (void)t; (void)v; }
void jc_gl_glEnableVertexAttribArray(int32_t i) { if (i >= 0 && i < 4096) g_enabled[i + 2048] = 1; }
void jc_gl_glDisableVertexAttribArray(int32_t i) { if (i >= 0 && i < 4096) g_enabled[i + 2048] = 0; }
void jc_gl_glVertexAttribPointer(int32_t idx, int32_t size, int32_t type, int32_t norm,
                                 int32_t stride, int64_t ptr) {
  (void)idx; (void)size; (void)type; (void)norm; (void)stride; (void)ptr;
}
void jc_gl_glVertexAttribPointer_i(int32_t idx, int32_t size, int32_t type, int32_t norm,
                                   int32_t stride, int32_t ptr) {
  jc_gl_glVertexAttribPointer(idx, size, type, norm, stride, ptr);
}
void jc_gl_glVertexAttribPointer_f(int32_t idx, int32_t size, int32_t type, int32_t norm,
                                   int32_t stride, int64_t ptr) {
  jc_gl_glVertexAttribPointer(idx, size, type, norm, stride, ptr);
}

/* --------------------------------------------------------- GL30 VAOs etc */

int32_t jc_gl_glGenVertexArrays(void) { return next_id(&g_next_vao, g_vao_used); }
void jc_gl_glGenVertexArrays_arr(int64_t a) {
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) arr_set_i32(a, i, jc_gl_glGenVertexArrays());
}
void jc_gl_glBindVertexArray(int32_t v) { g_bound_vao = v; }
void jc_gl_glDeleteVertexArrays(int32_t v) { if (v > 0 && v < GL_MAX_OBJ) g_vao_used[v] = 0; }
void jc_gl_glDeleteVertexArrays_arr(int64_t a) {
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_gl_glDeleteVertexArrays(arr_get_i32(a, i));
}
void jc_gl_glGenerateMipmap(int32_t t) { (void)t; }
void jc_gl_glBindFragDataLocation(int32_t p, int32_t color, int64_t name) {
  (void)p; (void)color; (void)name;
}
