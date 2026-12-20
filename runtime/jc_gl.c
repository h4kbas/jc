/* Basic OpenGL runtime: headless-safe GL state machine plus LWJGL-style
 * capability/display entry points. Fixed-function transforms, buffers, shader
 * and texture object lifecycles, queries and errors are modeled so simple
 * OpenGL programs compile and run deterministically on every target. */
#include "jc.h"
#include "jc_toolkit.h"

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

static int gl_native(void) { return jc_tk_gl_active(); }
static void *gl_proc(const char *name) { return jc_tk_gl_proc(name); }
static void *gl_arr_data(int64_t a) {
  return a ? (void *)((jc_array *)(intptr_t)a)->data : NULL;
}
static const char *gl_real_string(int32_t name) {
  static const char *(*fn)(unsigned int);
  if (!fn) fn = (const char *(*)(unsigned int))gl_proc("glGetString");
  if (!fn) return NULL;
  return fn((unsigned int)name);
}
static void gl_real_get_ints(int32_t pname, int32_t *out, int n) {
  static void (*fn)(unsigned int, int *);
  if (!fn) fn = (void (*)(unsigned int, int *))gl_proc("glGetIntegerv");
  if (fn) fn((unsigned int)pname, out);
  else if (out && n > 0) out[0] = 0;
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

void jc_gl_display_create(void) {
  gl_ensure();
  (void)jc_tk_lwjgl_available();
  g_lwjgl_created = 1;
  if (jc_tk_native_enabled() && jc_tk_gl_create("LWJGL", 50, 50, g_lwjgl_w, g_lwjgl_h)) {
    int w = jc_tk_gl_width(), h = jc_tk_gl_height();
    if (w > 0) g_lwjgl_w = w;
    if (h > 0) g_lwjgl_h = h;
  }
}
void jc_gl_display_create_pf(int64_t pf) { (void)pf; jc_gl_display_create(); }
void jc_gl_display_destroy(void) {
  if (gl_native()) jc_tk_gl_destroy();
  g_lwjgl_created = 0;
}
void jc_gl_display_update(void) { if (gl_native()) jc_tk_gl_swap(); }
int32_t jc_gl_display_is_created(void) { return g_lwjgl_created || gl_native(); }
void jc_gl_display_set_mode(int32_t w, int32_t h) {
  g_lwjgl_w = w; g_lwjgl_h = h;
  if (gl_native()) jc_tk_gl_resize(w, h);
}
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

void jc_swt_glcanvas_set_current(int64_t o) {
  (void)o; gl_ensure();
  (void)jc_tk_lwjgl_available();
  if (jc_tk_native_enabled() && jc_tk_gl_create("SWT GLCanvas", 60, 60, 320, 240)) {
    g_gl_current = 1;
    return;
  }
  g_gl_current = 1;
}
void jc_swt_glcanvas_swap_buffers(int64_t o) {
  (void)o; gl_ensure(); g_gl_frames++;
  if (gl_native()) jc_tk_gl_swap();
}
int32_t jc_swt_glcanvas_is_current(int64_t o) { (void)o; return g_gl_current || gl_native(); }

/* ------------------------------------------------------------ GL11 state */

void jc_gl_glClear(int32_t mask) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glClear");
    if (fn) { fn((unsigned int)mask); return; }
  }
  (void)mask; gl_ensure(); g_draw_calls++;
}
void jc_gl_glClearColor(int64_t r, int64_t g, int64_t b, int64_t a) {
  if (gl_native()) {
    static void (*fn)(float, float, float, float);
    if (!fn) fn = (void (*)(float, float, float, float))gl_proc("glClearColor");
    if (fn) { fn(gl_f(r), gl_f(g), gl_f(b), gl_f(a)); return; }
  }
  g_clear_color[0] = gl_f(r); g_clear_color[1] = gl_f(g);
  g_clear_color[2] = gl_f(b); g_clear_color[3] = gl_f(a);
}
void jc_gl_glClearDepth(int64_t d) {
  if (gl_native()) {
    static void (*fn)(double);
    if (!fn) fn = (void (*)(double))gl_proc("glClearDepth");
    if (fn) { fn(gl_d(d)); return; }
  }
  g_clear_depth = gl_d(d);
}
void jc_gl_glClearStencil(int32_t s) {
  if (gl_native()) {
    static void (*fn)(int);
    if (!fn) fn = (void (*)(int))gl_proc("glClearStencil");
    if (fn) { fn(s); return; }
  }
  g_clear_stencil = s;
}
void jc_gl_glEnable(int32_t cap) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glEnable");
    if (fn) { fn((unsigned int)cap); return; }
  }
  if (cap >= 0 && cap < 4096) g_enabled[cap] = 1;
}
void jc_gl_glDisable(int32_t cap) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glDisable");
    if (fn) { fn((unsigned int)cap); return; }
  }
  if (cap >= 0 && cap < 4096) g_enabled[cap] = 0;
}
int32_t jc_gl_glIsEnabled(int32_t cap) {
  if (gl_native()) {
    static unsigned char (*fn)(unsigned int);
    if (!fn) fn = (unsigned char (*)(unsigned int))gl_proc("glIsEnabled");
    if (fn) return fn((unsigned int)cap) ? 1 : 0;
  }
  return cap >= 0 && cap < 4096 ? g_enabled[cap] : 0;
}
void jc_gl_glViewport(int32_t x, int32_t y, int32_t w, int32_t h) {
  if (gl_native()) {
    static void (*fn)(int, int, int, int);
    if (!fn) fn = (void (*)(int, int, int, int))gl_proc("glViewport");
    if (fn) { fn(x, y, w, h); return; }
  }
  g_viewport[0] = x; g_viewport[1] = y; g_viewport[2] = w; g_viewport[3] = h;
}
void jc_gl_glScissor(int32_t x, int32_t y, int32_t w, int32_t h) {
  if (gl_native()) {
    static void (*fn)(int, int, int, int);
    if (!fn) fn = (void (*)(int, int, int, int))gl_proc("glScissor");
    if (fn) { fn(x, y, w, h); return; }
  }
  g_scissor[0] = x; g_scissor[1] = y; g_scissor[2] = w; g_scissor[3] = h;
}
void jc_gl_glColor3f(int64_t r, int64_t g, int64_t b) {
  if (gl_native()) {
    static void (*fn)(float, float, float);
    if (!fn) fn = (void (*)(float, float, float))gl_proc("glColor3f");
    if (fn) { fn(gl_f(r), gl_f(g), gl_f(b)); return; }
  }
  g_color[0] = gl_f(r); g_color[1] = gl_f(g); g_color[2] = gl_f(b); g_color[3] = 1;
}
void jc_gl_glColor4f(int64_t r, int64_t g, int64_t b, int64_t a) {
  if (gl_native()) {
    static void (*fn)(float, float, float, float);
    if (!fn) fn = (void (*)(float, float, float, float))gl_proc("glColor4f");
    if (fn) { fn(gl_f(r), gl_f(g), gl_f(b), gl_f(a)); return; }
  }
  g_color[0] = gl_f(r); g_color[1] = gl_f(g); g_color[2] = gl_f(b); g_color[3] = gl_f(a);
}
void jc_gl_glColor3d(int64_t r, int64_t g, int64_t b) {
  if (gl_native()) {
    static void (*fn)(double, double, double);
    if (!fn) fn = (void (*)(double, double, double))gl_proc("glColor3d");
    if (fn) { fn(gl_d(r), gl_d(g), gl_d(b)); return; }
  }
  g_color[0] = (float)gl_d(r); g_color[1] = (float)gl_d(g); g_color[2] = (float)gl_d(b); g_color[3] = 1;
}
void jc_gl_glColor4d(int64_t r, int64_t g, int64_t b, int64_t a) {
  if (gl_native()) {
    static void (*fn)(double, double, double, double);
    if (!fn) fn = (void (*)(double, double, double, double))gl_proc("glColor4d");
    if (fn) { fn(gl_d(r), gl_d(g), gl_d(b), gl_d(a)); return; }
  }
  g_color[0] = (float)gl_d(r); g_color[1] = (float)gl_d(g);
  g_color[2] = (float)gl_d(b); g_color[3] = (float)gl_d(a);
}
void jc_gl_glColor3fv(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const float *);
    if (!fn) fn = (void (*)(const float *))gl_proc("glColor3fv");
    if (fn) { fn((const float *)gl_arr_data(a)); return; }
  }
  g_color[0] = arr_get_f32(a, 0); g_color[1] = arr_get_f32(a, 1);
  g_color[2] = arr_get_f32(a, 2); g_color[3] = 1;
}
void jc_gl_glColor4fv(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const float *);
    if (!fn) fn = (void (*)(const float *))gl_proc("glColor4fv");
    if (fn) { fn((const float *)gl_arr_data(a)); return; }
  }
  g_color[0] = arr_get_f32(a, 0); g_color[1] = arr_get_f32(a, 1);
  g_color[2] = arr_get_f32(a, 2); g_color[3] = arr_get_f32(a, 3);
}
void jc_gl_glColor4ub(int32_t r, int32_t g, int32_t b, int32_t a) {
  if (gl_native()) {
    static void (*fn)(unsigned char, unsigned char, unsigned char, unsigned char);
    if (!fn) fn = (void (*)(unsigned char, unsigned char, unsigned char, unsigned char))gl_proc("glColor4ub");
    if (fn) { fn((unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a); return; }
  }
  g_color[0] = (float)(r & 255) / 255.0f; g_color[1] = (float)(g & 255) / 255.0f;
  g_color[2] = (float)(b & 255) / 255.0f; g_color[3] = (float)(a & 255) / 255.0f;
}
void jc_gl_glBegin(int32_t mode) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glBegin");
    if (fn) { fn((unsigned int)mode); return; }
  }
  (void)mode; g_vertex_count = 0;
}
void jc_gl_glEnd(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glEnd");
    if (fn) { fn(); return; }
  }
  g_draw_calls++;
}
void jc_gl_glVertex2f(int64_t x, int64_t y) {
  if (gl_native()) {
    static void (*fn)(float, float);
    if (!fn) fn = (void (*)(float, float))gl_proc("glVertex2f");
    if (fn) { fn(gl_f(x), gl_f(y)); return; }
  }
  (void)x; (void)y; g_vertex_count++;
}
void jc_gl_glVertex2d(int64_t x, int64_t y) {
  if (gl_native()) {
    static void (*fn)(double, double);
    if (!fn) fn = (void (*)(double, double))gl_proc("glVertex2d");
    if (fn) { fn(gl_d(x), gl_d(y)); return; }
  }
  (void)x; (void)y; g_vertex_count++;
}
void jc_gl_glVertex2i(int32_t x, int32_t y) {
  if (gl_native()) {
    static void (*fn)(int, int);
    if (!fn) fn = (void (*)(int, int))gl_proc("glVertex2i");
    if (fn) { fn(x, y); return; }
  }
  (void)x; (void)y; g_vertex_count++;
}
void jc_gl_glVertex3f(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(float, float, float);
    if (!fn) fn = (void (*)(float, float, float))gl_proc("glVertex3f");
    if (fn) { fn(gl_f(x), gl_f(y), gl_f(z)); return; }
  }
  (void)x; (void)y; (void)z; g_vertex_count++;
}
void jc_gl_glVertex3d(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(double, double, double);
    if (!fn) fn = (void (*)(double, double, double))gl_proc("glVertex3d");
    if (fn) { fn(gl_d(x), gl_d(y), gl_d(z)); return; }
  }
  (void)x; (void)y; (void)z; g_vertex_count++;
}
void jc_gl_glVertex3i(int32_t x, int32_t y, int32_t z) {
  if (gl_native()) {
    static void (*fn)(int, int, int);
    if (!fn) fn = (void (*)(int, int, int))gl_proc("glVertex3i");
    if (fn) { fn(x, y, z); return; }
  }
  (void)x; (void)y; (void)z; g_vertex_count++;
}
void jc_gl_glVertex4f(int64_t x, int64_t y, int64_t z, int64_t w) {
  if (gl_native()) {
    static void (*fn)(float, float, float, float);
    if (!fn) fn = (void (*)(float, float, float, float))gl_proc("glVertex4f");
    if (fn) { fn(gl_f(x), gl_f(y), gl_f(z), gl_f(w)); return; }
  }
  (void)x; (void)y; (void)z; (void)w; g_vertex_count++;
}
void jc_gl_glVertex2fv(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const float *);
    if (!fn) fn = (void (*)(const float *))gl_proc("glVertex2fv");
    if (fn) { fn((const float *)gl_arr_data(a)); return; }
  }
  (void)a; g_vertex_count++;
}
void jc_gl_glVertex3fv(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const float *);
    if (!fn) fn = (void (*)(const float *))gl_proc("glVertex3fv");
    if (fn) { fn((const float *)gl_arr_data(a)); return; }
  }
  (void)a; g_vertex_count++;
}
void jc_gl_glNormal3f(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(float, float, float);
    if (!fn) fn = (void (*)(float, float, float))gl_proc("glNormal3f");
    if (fn) { fn(gl_f(x), gl_f(y), gl_f(z)); return; }
  }
  (void)x; (void)y; (void)z;
}
void jc_gl_glTexCoord2f(int64_t u, int64_t v) {
  if (gl_native()) {
    static void (*fn)(float, float);
    if (!fn) fn = (void (*)(float, float))gl_proc("glTexCoord2f");
    if (fn) { fn(gl_f(u), gl_f(v)); return; }
  }
  (void)u; (void)v;
}
void jc_gl_glTexCoord2d(int64_t u, int64_t v) {
  if (gl_native()) {
    static void (*fn)(double, double);
    if (!fn) fn = (void (*)(double, double))gl_proc("glTexCoord2d");
    if (fn) { fn(gl_d(u), gl_d(v)); return; }
  }
  (void)u; (void)v;
}
void jc_gl_glMatrixMode(int32_t mode) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glMatrixMode");
    if (fn) { fn((unsigned int)mode); return; }
  }
  g_matrix_mode = mode;
}
void jc_gl_glLoadIdentity(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glLoadIdentity");
    if (fn) { fn(); return; }
  }
  gl_ensure(); mat_identity(cur_mat());
}
void jc_gl_glPushMatrix(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glPushMatrix");
    if (fn) { fn(); return; }
  }
  gl_ensure();
  if (g_matrix_mode == 0x1701) {
    if (g_proj_depth < 32) memcpy(g_proj_stack[g_proj_depth++], g_proj, sizeof g_proj);
  } else if (g_mv_depth < 32) memcpy(g_mv_stack[g_mv_depth++], g_mv, sizeof g_mv);
}
void jc_gl_glPopMatrix(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glPopMatrix");
    if (fn) { fn(); return; }
  }
  gl_ensure();
  if (g_matrix_mode == 0x1701) {
    if (g_proj_depth > 0) memcpy(g_proj, g_proj_stack[--g_proj_depth], sizeof g_proj);
  } else if (g_mv_depth > 0) memcpy(g_mv, g_mv_stack[--g_mv_depth], sizeof g_mv);
}
void jc_gl_glOrtho(int64_t l, int64_t r, int64_t b, int64_t t, int64_t n, int64_t f) {
  if (gl_native()) {
    static void (*fn)(double, double, double, double, double, double);
    if (!fn) fn = (void (*)(double, double, double, double, double, double))gl_proc("glOrtho");
    if (fn) { fn(gl_d(l), gl_d(r), gl_d(b), gl_d(t), gl_d(n), gl_d(f)); return; }
  }
  gl_ensure(); mat_ortho(gl_d(l), gl_d(r), gl_d(b), gl_d(t), gl_d(n), gl_d(f));
}
void jc_gl_glFrustum(int64_t l, int64_t r, int64_t b, int64_t t, int64_t n, int64_t f) {
  if (gl_native()) {
    static void (*fn)(double, double, double, double, double, double);
    if (!fn) fn = (void (*)(double, double, double, double, double, double))gl_proc("glFrustum");
    if (fn) { fn(gl_d(l), gl_d(r), gl_d(b), gl_d(t), gl_d(n), gl_d(f)); return; }
  }
  gl_ensure(); mat_frustum(gl_d(l), gl_d(r), gl_d(b), gl_d(t), gl_d(n), gl_d(f));
}
void jc_gl_glTranslatef(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(float, float, float);
    if (!fn) fn = (void (*)(float, float, float))gl_proc("glTranslatef");
    if (fn) { fn(gl_f(x), gl_f(y), gl_f(z)); return; }
  }
  gl_ensure(); mat_translate(gl_f(x), gl_f(y), gl_f(z));
}
void jc_gl_glTranslated(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(double, double, double);
    if (!fn) fn = (void (*)(double, double, double))gl_proc("glTranslated");
    if (fn) { fn(gl_d(x), gl_d(y), gl_d(z)); return; }
  }
  gl_ensure(); mat_translate((float)gl_d(x), (float)gl_d(y), (float)gl_d(z));
}
void jc_gl_glRotatef(int64_t a, int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(float, float, float, float);
    if (!fn) fn = (void (*)(float, float, float, float))gl_proc("glRotatef");
    if (fn) { fn(gl_f(a), gl_f(x), gl_f(y), gl_f(z)); return; }
  }
  gl_ensure(); mat_rotate(gl_f(a), gl_f(x), gl_f(y), gl_f(z));
}
void jc_gl_glRotated(int64_t a, int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(double, double, double, double);
    if (!fn) fn = (void (*)(double, double, double, double))gl_proc("glRotated");
    if (fn) { fn(gl_d(a), gl_d(x), gl_d(y), gl_d(z)); return; }
  }
  gl_ensure(); mat_rotate((float)gl_d(a), (float)gl_d(x), (float)gl_d(y), (float)gl_d(z));
}
void jc_gl_glScalef(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(float, float, float);
    if (!fn) fn = (void (*)(float, float, float))gl_proc("glScalef");
    if (fn) { fn(gl_f(x), gl_f(y), gl_f(z)); return; }
  }
  gl_ensure(); mat_scale(gl_f(x), gl_f(y), gl_f(z));
}
void jc_gl_glScaled(int64_t x, int64_t y, int64_t z) {
  if (gl_native()) {
    static void (*fn)(double, double, double);
    if (!fn) fn = (void (*)(double, double, double))gl_proc("glScaled");
    if (fn) { fn(gl_d(x), gl_d(y), gl_d(z)); return; }
  }
  gl_ensure(); mat_scale((float)gl_d(x), (float)gl_d(y), (float)gl_d(z));
}
void jc_gl_glLoadMatrixf(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const float *);
    if (!fn) fn = (void (*)(const float *))gl_proc("glLoadMatrixf");
    if (fn) { fn((const float *)gl_arr_data(a)); return; }
  }
  gl_ensure(); float *m = cur_mat();
  for (int i = 0; i < 16; i++) m[i] = arr_get_f32(a, i);
}
void jc_gl_glLoadMatrixd(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const double *);
    if (!fn) fn = (void (*)(const double *))gl_proc("glLoadMatrixd");
    if (fn) { fn((const double *)gl_arr_data(a)); return; }
  }
  gl_ensure(); float *m = cur_mat();
  for (int i = 0; i < 16; i++) m[i] = (float)arr_get_f64(a, i);
}
void jc_gl_glMultMatrixf(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const float *);
    if (!fn) fn = (void (*)(const float *))gl_proc("glMultMatrixf");
    if (fn) { fn((const float *)gl_arr_data(a)); return; }
  }
  gl_ensure(); float t[16];
  for (int i = 0; i < 16; i++) t[i] = arr_get_f32(a, i);
  mat_mul(cur_mat(), t);
}
void jc_gl_glMultMatrixd(int64_t a) {
  if (gl_native()) {
    static void (*fn)(const double *);
    if (!fn) fn = (void (*)(const double *))gl_proc("glMultMatrixd");
    if (fn) { fn((const double *)gl_arr_data(a)); return; }
  }
  gl_ensure(); float t[16];
  for (int i = 0; i < 16; i++) t[i] = (float)arr_get_f64(a, i);
  mat_mul(cur_mat(), t);
}
void jc_gl_glFlush(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glFlush");
    if (fn) { fn(); return; }
  }
}
void jc_gl_glFinish(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glFinish");
    if (fn) { fn(); return; }
  }
}
int32_t jc_gl_glGetError(void) {
  if (gl_native()) {
    static unsigned int (*fn)(void);
    if (!fn) fn = (unsigned int (*)(void))gl_proc("glGetError");
    if (fn) return (int32_t)fn();
  }
  int32_t e = g_gl_error; g_gl_error = 0; return e;
}
int64_t jc_gl_glGetString(int32_t name) {
  if (gl_native()) {
    const char *s = gl_real_string(name);
    if (s) return swt_str(s);
  }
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
  if (gl_native()) {
    static const char *(*fn)(unsigned int, unsigned int);
    if (!fn) fn = (const char *(*)(unsigned int, unsigned int))gl_proc("glGetStringi");
    if (fn) { const char *s = fn((unsigned int)name, (unsigned int)index); return swt_str(s ? s : ""); }
  }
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
  if (gl_native()) {
    if (pname == 0x0BA2 || pname == 0x0C10) gl_real_get_ints(pname, (int32_t *)gl_arr_data(out), 4);
    else gl_real_get_ints(pname, (int32_t *)gl_arr_data(out), 1);
    return;
  }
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
int32_t jc_gl_glGetInteger(int32_t pname) {
  if (gl_native()) {
    int32_t v = 0;
    gl_real_get_ints(pname, &v, 1);
    return v;
  }
  return get_int_value(pname);
}
void jc_gl_glGetFloatv(int32_t pname, int64_t out) {
  if (gl_native()) {
    static void (*fn)(unsigned int, float *);
    if (!fn) fn = (void (*)(unsigned int, float *))gl_proc("glGetFloatv");
    if (fn) { fn((unsigned int)pname, (float *)gl_arr_data(out)); return; }
  }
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
  if (gl_native()) {
    static void (*fn)(unsigned int, double *);
    if (!fn) fn = (void (*)(unsigned int, double *))gl_proc("glGetDoublev");
    if (fn) { fn((unsigned int)pname, (double *)gl_arr_data(out)); return; }
  }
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
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned char *);
    if (!fn) fn = (void (*)(unsigned int, unsigned char *))gl_proc("glGetBooleanv");
    if (fn) { fn((unsigned int)pname, (unsigned char *)gl_arr_data(out)); return; }
  }
  jc_array *arr = (jc_array *)(intptr_t)out;
  if (arr->length > 0) arr->data[0] = (char)jc_gl_glIsEnabled(pname);
}
void jc_gl_glDepthFunc(int32_t f) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glDepthFunc");
    if (fn) { fn((unsigned int)f); return; }
  }
  (void)f;
}
void jc_gl_glDepthMask(int32_t f) {
  if (gl_native()) {
    static void (*fn)(unsigned char);
    if (!fn) fn = (void (*)(unsigned char))gl_proc("glDepthMask");
    if (fn) { fn(f ? 1 : 0); return; }
  }
  (void)f;
}
void jc_gl_glDepthRange(int64_t n, int64_t f) {
  if (gl_native()) {
    static void (*fn)(double, double);
    if (!fn) fn = (void (*)(double, double))gl_proc("glDepthRange");
    if (fn) { fn(gl_d(n), gl_d(f)); return; }
  }
  (void)n; (void)f;
}
void jc_gl_glBlendFunc(int32_t s, int32_t d) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glBlendFunc");
    if (fn) { fn((unsigned int)s, (unsigned int)d); return; }
  }
  (void)s; (void)d;
}
void jc_gl_glBlendFuncSeparate(int32_t a, int32_t b, int32_t c, int32_t d) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, unsigned int, unsigned int))gl_proc("glBlendFuncSeparate");
    if (fn) { fn((unsigned int)a, (unsigned int)b, (unsigned int)c, (unsigned int)d); return; }
  }
  (void)a; (void)b; (void)c; (void)d;
}
void jc_gl_glBlendEquation(int32_t m) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glBlendEquation");
    if (fn) { fn((unsigned int)m); return; }
  }
  (void)m;
}
void jc_gl_glLineWidth(int64_t w) {
  if (gl_native()) {
    static void (*fn)(float);
    if (!fn) fn = (void (*)(float))gl_proc("glLineWidth");
    if (fn) { fn(gl_f(w)); return; }
  }
  (void)w;
}
void jc_gl_glPointSize(int64_t s) {
  if (gl_native()) {
    static void (*fn)(float);
    if (!fn) fn = (void (*)(float))gl_proc("glPointSize");
    if (fn) { fn(gl_f(s)); return; }
  }
  (void)s;
}
void jc_gl_glPolygonMode(int32_t f, int32_t m) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glPolygonMode");
    if (fn) { fn((unsigned int)f, (unsigned int)m); return; }
  }
  (void)f; (void)m;
}
void jc_gl_glShadeModel(int32_t m) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glShadeModel");
    if (fn) { fn((unsigned int)m); return; }
  }
  (void)m;
}
void jc_gl_glCullFace(int32_t m) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glCullFace");
    if (fn) { fn((unsigned int)m); return; }
  }
  (void)m;
}
void jc_gl_glFrontFace(int32_t m) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glFrontFace");
    if (fn) { fn((unsigned int)m); return; }
  }
  (void)m;
}
void jc_gl_glPixelStorei(int32_t p, int32_t v) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int);
    if (!fn) fn = (void (*)(unsigned int, int))gl_proc("glPixelStorei");
    if (fn) { fn((unsigned int)p, v); return; }
  }
  (void)p; (void)v;
}
void jc_gl_glActiveTexture(int32_t t) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glActiveTexture");
    if (fn) { fn((unsigned int)t); return; }
  }
  g_active_texture = t;
}

static int32_t next_id(int32_t *next, uint8_t *used) {
  int32_t id = *next;
  if (id <= 0 || id >= GL_MAX_OBJ) id = 1;
  for (int32_t tries = 0; tries < GL_MAX_OBJ; tries++) {
    if (!used[id]) { used[id] = 1; *next = id + 1; return id; }
    if (++id >= GL_MAX_OBJ) id = 1;
  }
  return 0;
}
int32_t jc_gl_glGenTextures(void) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int *);
    if (!fn) fn = (void (*)(int, unsigned int *))gl_proc("glGenTextures");
    if (fn) { unsigned int id = 0; fn(1, &id); return (int32_t)id; }
  }
  return next_id(&g_next_tex, g_tex_used);
}
void jc_gl_glGenTextures_arr(int64_t a) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int *);
    if (!fn) fn = (void (*)(int, unsigned int *))gl_proc("glGenTextures");
    if (fn) { fn(arr_len(a), (unsigned int *)gl_arr_data(a)); return; }
  }
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) arr_set_i32(a, i, jc_gl_glGenTextures());
}
void jc_gl_glDeleteTextures(int32_t id) {
  if (gl_native()) {
    static void (*fn)(int, const unsigned int *);
    if (!fn) fn = (void (*)(int, const unsigned int *))gl_proc("glDeleteTextures");
    if (fn) { unsigned int v = (unsigned int)id; fn(1, &v); return; }
  }
  if (id > 0 && id < GL_MAX_OBJ) g_tex_used[id] = 0;
}
void jc_gl_glDeleteTextures_arr(int64_t a) {
  if (gl_native()) {
    static void (*fn)(int, const unsigned int *);
    if (!fn) fn = (void (*)(int, const unsigned int *))gl_proc("glDeleteTextures");
    if (fn) { fn(arr_len(a), (const unsigned int *)gl_arr_data(a)); return; }
  }
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_gl_glDeleteTextures(arr_get_i32(a, i));
}
void jc_gl_glBindTexture(int32_t target, int32_t id) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glBindTexture");
    if (fn) { fn((unsigned int)target, (unsigned int)id); return; }
  }
  g_bound_tex_target = target; g_bound_texture = id;
}
int32_t jc_gl_glIsTexture(int32_t id) {
  if (gl_native()) {
    static unsigned char (*fn)(unsigned int);
    if (!fn) fn = (unsigned char (*)(unsigned int))gl_proc("glIsTexture");
    if (fn) return fn((unsigned int)id) ? 1 : 0;
  }
  return id > 0 && id < GL_MAX_OBJ ? g_tex_used[id] : 0;
}
void jc_gl_glTexParameteri(int32_t t, int32_t p, int32_t v) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, int))gl_proc("glTexParameteri");
    if (fn) { fn((unsigned int)t, (unsigned int)p, v); return; }
  }
  (void)t; (void)p; (void)v;
}
void jc_gl_glTexParameterf(int32_t t, int32_t p, int64_t v) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, float);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, float))gl_proc("glTexParameterf");
    if (fn) { fn((unsigned int)t, (unsigned int)p, gl_f(v)); return; }
  }
  (void)t; (void)p; (void)v;
}
void jc_gl_glTexImage2D_bb(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                           int32_t f, int32_t g, int32_t h, int64_t p) {
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)p;
}
void jc_gl_glTexImage2D_bytes(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                              int32_t f, int32_t g, int32_t h, int64_t p) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const unsigned char *);
    if (!fn) fn = (void (*)(unsigned int, int, int, int, int, int, unsigned int, unsigned int, const unsigned char *))gl_proc("glTexImage2D");
    if (fn) { fn((unsigned int)a, b, c, d, e, f, (unsigned int)g, (unsigned int)h, (const unsigned char *)gl_arr_data(p)); return; }
  }
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)p;
}
void jc_gl_glTexSubImage2D_bb(int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                              int32_t f, int32_t g, int32_t h, int64_t p) {
  (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; (void)h; (void)p;
}
int32_t jc_gl_glGenLists(int32_t range) {
  if (gl_native()) {
    static unsigned int (*fn)(int);
    if (!fn) fn = (unsigned int (*)(int))gl_proc("glGenLists");
    if (fn) return (int32_t)fn(range);
  }
  (void)range; return next_id(&g_next_list, g_list_used);
}
void jc_gl_glNewList(int32_t list, int32_t mode) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glNewList");
    if (fn) { fn((unsigned int)list, (unsigned int)mode); return; }
  }
  (void)list; (void)mode;
}
void jc_gl_glEndList(void) {
  if (gl_native()) {
    static void (*fn)(void);
    if (!fn) fn = (void (*)(void))gl_proc("glEndList");
    if (fn) { fn(); return; }
  }
}
void jc_gl_glCallList(int32_t list) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glCallList");
    if (fn) { fn((unsigned int)list); return; }
  }
  (void)list; g_draw_calls++;
}
void jc_gl_glCallLists(int64_t lists) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int, const void *);
    if (!fn) fn = (void (*)(int, unsigned int, const void *))gl_proc("glCallLists");
    if (fn) { fn(arr_len(lists), 0x1401, gl_arr_data(lists)); return; }
  }
  (void)lists; g_draw_calls++;
}
void jc_gl_glDeleteLists(int32_t list, int32_t range) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int);
    if (!fn) fn = (void (*)(unsigned int, int))gl_proc("glDeleteLists");
    if (fn) { fn((unsigned int)list, range); return; }
  }
  (void)range;
  if (list > 0 && list < GL_MAX_OBJ) g_list_used[list] = 0;
}
void jc_gl_glDrawArrays(int32_t mode, int32_t first, int32_t count) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, int);
    if (!fn) fn = (void (*)(unsigned int, int, int))gl_proc("glDrawArrays");
    if (fn) { fn((unsigned int)mode, first, count); return; }
  }
  (void)mode; (void)first; g_vertex_count += count; g_draw_calls++;
}
void jc_gl_glDrawElements(int32_t mode, int32_t count, int32_t type, int32_t indices) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, unsigned int, const void *);
    if (!fn) fn = (void (*)(unsigned int, int, unsigned int, const void *))gl_proc("glDrawElements");
    if (fn) { fn((unsigned int)mode, count, (unsigned int)type, (const void *)(intptr_t)indices); return; }
  }
  (void)mode; (void)type; (void)indices; g_vertex_count += count; g_draw_calls++;
}
void jc_gl_glDrawElements_bb(int32_t mode, int32_t count, int32_t type, int64_t indices) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, unsigned int, const void *);
    if (!fn) fn = (void (*)(unsigned int, int, unsigned int, const void *))gl_proc("glDrawElements");
    if (fn) { fn((unsigned int)mode, count, (unsigned int)type, (const void *)(intptr_t)indices); return; }
  }
  (void)mode; (void)type; (void)indices; g_vertex_count += count; g_draw_calls++;
}
void jc_gl_glReadPixels_bytes(int32_t x, int32_t y, int32_t w, int32_t h, int32_t f, int32_t t, int64_t p) {
  if (gl_native()) {
    static void (*fn)(int, int, int, int, unsigned int, unsigned int, void *);
    if (!fn) fn = (void (*)(int, int, int, int, unsigned int, unsigned int, void *))gl_proc("glReadPixels");
    if (fn) { fn(x, y, w, h, (unsigned int)f, (unsigned int)t, gl_arr_data(p)); return; }
  }
  (void)x; (void)y; (void)w; (void)h; (void)f; (void)t; (void)p;
}
void jc_gl_glReadPixels_bb(int32_t x, int32_t y, int32_t w, int32_t h, int32_t f, int32_t t, int64_t p) {
  (void)x; (void)y; (void)w; (void)h; (void)f; (void)t; (void)p;
}
void jc_gl_glEnableClientState(int32_t c) { jc_gl_glEnable(c); }
void jc_gl_glDisableClientState(int32_t c) { jc_gl_glDisable(c); }
void jc_gl_glVertexPointer_bytes(int32_t s, int32_t t, int32_t st, int64_t p) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int, int, const void *);
    if (!fn) fn = (void (*)(int, unsigned int, int, const void *))gl_proc("glVertexPointer");
    if (fn) { fn(s, (unsigned int)t, st, gl_arr_data(p)); return; }
  }
  (void)s; (void)t; (void)st; (void)p;
}
void jc_gl_glVertexPointer_bb(int32_t s, int32_t t, int32_t st, int64_t p) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int, int, const void *);
    if (!fn) fn = (void (*)(int, unsigned int, int, const void *))gl_proc("glVertexPointer");
    if (fn) { fn(s, (unsigned int)t, st, (const void *)(intptr_t)p); return; }
  }
  (void)s; (void)t; (void)st; (void)p;
}
void jc_gl_glColorPointer_bytes(int32_t s, int32_t t, int32_t st, int64_t p) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int, int, const void *);
    if (!fn) fn = (void (*)(int, unsigned int, int, const void *))gl_proc("glColorPointer");
    if (fn) { fn(s, (unsigned int)t, st, gl_arr_data(p)); return; }
  }
  (void)s; (void)t; (void)st; (void)p;
}
void jc_gl_glColorPointer_bb(int32_t s, int32_t t, int32_t st, int64_t p) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int, int, const void *);
    if (!fn) fn = (void (*)(int, unsigned int, int, const void *))gl_proc("glColorPointer");
    if (fn) { fn(s, (unsigned int)t, st, (const void *)(intptr_t)p); return; }
  }
  (void)s; (void)t; (void)st; (void)p;
}
void jc_gl_glTexCoordPointer(int32_t s, int32_t t, int32_t st, int64_t p) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int, int, const void *);
    if (!fn) fn = (void (*)(int, unsigned int, int, const void *))gl_proc("glTexCoordPointer");
    if (fn) { fn(s, (unsigned int)t, st, gl_arr_data(p)); return; }
  }
  (void)s; (void)t; (void)st; (void)p;
}

/* ------------------------------------------------------------- GL15 buffers */

int32_t jc_gl_glGenBuffers(void) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int *);
    if (!fn) fn = (void (*)(int, unsigned int *))gl_proc("glGenBuffers");
    if (fn) { unsigned int id = 0; fn(1, &id); return (int32_t)id; }
  }
  return next_id(&g_next_buf, g_buf_used);
}
void jc_gl_glGenBuffers_arr(int64_t a) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int *);
    if (!fn) fn = (void (*)(int, unsigned int *))gl_proc("glGenBuffers");
    if (fn) { fn(arr_len(a), (unsigned int *)gl_arr_data(a)); return; }
  }
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) arr_set_i32(a, i, jc_gl_glGenBuffers());
}
void jc_gl_glDeleteBuffers(int32_t id) {
  if (gl_native()) {
    static void (*fn)(int, const unsigned int *);
    if (!fn) fn = (void (*)(int, const unsigned int *))gl_proc("glDeleteBuffers");
    if (fn) { unsigned int v = (unsigned int)id; fn(1, &v); return; }
  }
  if (id > 0 && id < GL_MAX_OBJ) g_buf_used[id] = 0;
}
void jc_gl_glDeleteBuffers_arr(int64_t a) {
  if (gl_native()) {
    static void (*fn)(int, const unsigned int *);
    if (!fn) fn = (void (*)(int, const unsigned int *))gl_proc("glDeleteBuffers");
    if (fn) { fn(arr_len(a), (const unsigned int *)gl_arr_data(a)); return; }
  }
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_gl_glDeleteBuffers(arr_get_i32(a, i));
}
void jc_gl_glBindBuffer(int32_t target, int32_t id) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glBindBuffer");
    if (fn) { fn((unsigned int)target, (unsigned int)id); return; }
  }
  if (target == 0x8892) g_bound_array_buf = id;
  else if (target == 0x8893) g_bound_elem_buf = id;
}
void jc_gl_glBufferData_size(int32_t t, int64_t size, int32_t usage) {
  if (gl_native()) {
    static void (*fn)(unsigned int, long, const void *, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, long, const void *, unsigned int))gl_proc("glBufferData");
    if (fn) { fn((unsigned int)t, (long)size, NULL, (unsigned int)usage); return; }
  }
  (void)t; (void)size; (void)usage;
}
void jc_gl_glBufferData_farr(int32_t t, int64_t a, int32_t u) {
  if (gl_native()) {
    static void (*fn)(unsigned int, long, const void *, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, long, const void *, unsigned int))gl_proc("glBufferData");
    if (fn) { long bytes = (long)arr_len(a) * 4; fn((unsigned int)t, bytes, gl_arr_data(a), (unsigned int)u); return; }
  }
  (void)t; (void)a; (void)u;
}
void jc_gl_glBufferData_iarr(int32_t t, int64_t a, int32_t u) {
  if (gl_native()) {
    static void (*fn)(unsigned int, long, const void *, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, long, const void *, unsigned int))gl_proc("glBufferData");
    if (fn) { long bytes = (long)arr_len(a) * 4; fn((unsigned int)t, bytes, gl_arr_data(a), (unsigned int)u); return; }
  }
  (void)t; (void)a; (void)u;
}
void jc_gl_glBufferData_barr(int32_t t, int64_t a, int32_t u) {
  if (gl_native()) {
    static void (*fn)(unsigned int, long, const void *, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, long, const void *, unsigned int))gl_proc("glBufferData");
    if (fn) { long bytes = (long)arr_len(a); fn((unsigned int)t, bytes, gl_arr_data(a), (unsigned int)u); return; }
  }
  (void)t; (void)a; (void)u;
}
void jc_gl_glBufferData_bb(int32_t t, int64_t a, int32_t u) { (void)t; (void)a; (void)u; }
void jc_gl_glBufferSubData_bytes(int32_t t, int64_t o, int32_t s, int64_t a) {
  if (gl_native()) {
    static void (*fn)(unsigned int, long, long, const void *);
    if (!fn) fn = (void (*)(unsigned int, long, long, const void *))gl_proc("glBufferSubData");
    if (fn) { fn((unsigned int)t, (long)o, (long)s, gl_arr_data(a)); return; }
  }
  (void)t; (void)o; (void)s; (void)a;
}
void jc_gl_glBufferSubData_bb(int32_t t, int64_t o, int64_t a) { (void)t; (void)o; (void)a; }

/* -------------------------------------------------------- GL20 shaders etc */

int32_t jc_gl_glCreateShader(int32_t type) {
  if (gl_native()) {
    static unsigned int (*fn)(unsigned int);
    if (!fn) fn = (unsigned int (*)(unsigned int))gl_proc("glCreateShader");
    if (fn) return (int32_t)fn((unsigned int)type);
  }
  (void)type;
  return next_id(&g_next_shader, g_shader_used);
}
void jc_gl_glShaderSource(int32_t s, int64_t src) {
  char *u = obj_utf8(src);
  if (gl_native()) {
    static void (*fn)(unsigned int, int, const char *const *, const int *);
    if (!fn) fn = (void (*)(unsigned int, int, const char *const *, const int *))gl_proc("glShaderSource");
    if (fn) { const char *str = u ? u : ""; fn((unsigned int)s, 1, &str, NULL); return; }
  }
  (void)s;
}
void jc_gl_glShaderSource_arr(int32_t s, int64_t srcs) {
  int32_t n = arr_len(srcs);
  char **strs = (char **)GC_MALLOC(sizeof(char *) * (size_t)(n > 0 ? n : 1));
  for (int32_t i = 0; i < n; i++) {
    jc_array *a = (jc_array *)(intptr_t)srcs;
    if (i < a->length) {
      int64_t it = *(int64_t *)(a->data + (size_t)i * (size_t)a->elem_size);
      strs[i] = obj_utf8(it);
    }
  }
  if (gl_native() && n > 0) {
    static void (*fn)(unsigned int, int, const char *const *, const int *);
    if (!fn) fn = (void (*)(unsigned int, int, const char *const *, const int *))gl_proc("glShaderSource");
    if (fn) { fn((unsigned int)s, n, (const char *const *)strs, NULL); GC_FREE(strs); return; }
  }
  if (strs) GC_FREE(strs);
  (void)s;
}
void jc_gl_glCompileShader(int32_t s) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glCompileShader");
    if (fn) { fn((unsigned int)s); return; }
  }
  (void)s;
}
void jc_gl_glGetShaderiv(int32_t s, int32_t pname, int64_t out) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, int *);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, int *))gl_proc("glGetShaderiv");
    if (fn) { fn((unsigned int)s, (unsigned int)pname, (int *)gl_arr_data(out)); return; }
  }
  (void)s;
  int32_t v = 0;
  if (pname == 0x8B81) v = 1;
  else if (pname == 0x8B84 || pname == 0x8B88) v = 1;
  else if (pname == 0x8B80) v = 0x8B31;
  arr_set_i32(out, 0, v);
}
int32_t jc_gl_glGetShaderi(int32_t s, int32_t pname) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, int *);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, int *))gl_proc("glGetShaderiv");
    if (fn) { int v = 0; fn((unsigned int)s, (unsigned int)pname, &v); return v; }
  }
  if (pname == 0x8B81) return 1;
  if (pname == 0x8B84 || pname == 0x8B88) return 1;
  if (pname == 0x8B80) return 0x8B31;
  (void)s;
  return 0;
}
int64_t jc_gl_glGetShaderInfoLog(int32_t s) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, int *, char *);
    if (!fn) fn = (void (*)(unsigned int, int, int *, char *))gl_proc("glGetShaderInfoLog");
    if (fn) {
      char buf[2048]; int len = 0; buf[0] = 0;
      fn((unsigned int)s, (int)sizeof buf, &len, buf);
      return swt_str(buf);
    }
  }
  (void)s; return swt_str("");
}
int64_t jc_gl_glGetShaderSource(int32_t s) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, int *, char *);
    if (!fn) fn = (void (*)(unsigned int, int, int *, char *))gl_proc("glGetShaderSource");
    if (fn) {
      char buf[2048]; int len = 0; buf[0] = 0;
      fn((unsigned int)s, (int)sizeof buf, &len, buf);
      return swt_str(buf);
    }
  }
  (void)s; return swt_str("");
}
void jc_gl_glDeleteShader(int32_t s) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glDeleteShader");
    if (fn) { fn((unsigned int)s); return; }
  }
  if (s > 0 && s < GL_MAX_OBJ) g_shader_used[s] = 0;
}
int32_t jc_gl_glIsShader(int32_t s) {
  if (gl_native()) {
    static unsigned char (*fn)(unsigned int);
    if (!fn) fn = (unsigned char (*)(unsigned int))gl_proc("glIsShader");
    if (fn) return fn((unsigned int)s) ? 1 : 0;
  }
  return s > 0 && s < GL_MAX_OBJ ? g_shader_used[s] : 0;
}
int32_t jc_gl_glCreateProgram(void) {
  if (gl_native()) {
    static unsigned int (*fn)(void);
    if (!fn) fn = (unsigned int (*)(void))gl_proc("glCreateProgram");
    if (fn) return (int32_t)fn();
  }
  return next_id(&g_next_program, g_program_used);
}
void jc_gl_glAttachShader(int32_t p, int32_t s) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glAttachShader");
    if (fn) { fn((unsigned int)p, (unsigned int)s); return; }
  }
  (void)p; (void)s;
}
void jc_gl_glDetachShader(int32_t p, int32_t s) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int);
    if (!fn) fn = (void (*)(unsigned int, unsigned int))gl_proc("glDetachShader");
    if (fn) { fn((unsigned int)p, (unsigned int)s); return; }
  }
  (void)p; (void)s;
}
void jc_gl_glLinkProgram(int32_t p) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glLinkProgram");
    if (fn) { fn((unsigned int)p); return; }
  }
  (void)p;
}
void jc_gl_glUseProgram(int32_t p) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glUseProgram");
    if (fn) { fn((unsigned int)p); return; }
  }
  g_current_program = p;
}
void jc_gl_glDeleteProgram(int32_t p) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glDeleteProgram");
    if (fn) { fn((unsigned int)p); return; }
  }
  if (p > 0 && p < GL_MAX_OBJ) g_program_used[p] = 0;
  if (g_current_program == p) g_current_program = 0;
}
int32_t jc_gl_glIsProgram(int32_t p) {
  if (gl_native()) {
    static unsigned char (*fn)(unsigned int);
    if (!fn) fn = (unsigned char (*)(unsigned int))gl_proc("glIsProgram");
    if (fn) return fn((unsigned int)p) ? 1 : 0;
  }
  return p > 0 && p < GL_MAX_OBJ ? g_program_used[p] : 0;
}
void jc_gl_glValidateProgram(int32_t p) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glValidateProgram");
    if (fn) { fn((unsigned int)p); return; }
  }
  (void)p;
}
void jc_gl_glGetProgramiv(int32_t p, int32_t pname, int64_t out) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, int *);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, int *))gl_proc("glGetProgramiv");
    if (fn) { fn((unsigned int)p, (unsigned int)pname, (int *)gl_arr_data(out)); return; }
  }
  (void)p;
  int32_t v = 0;
  if (pname == 0x8B82) v = 1;
  else if (pname == 0x8B84) v = 1;
  else if (pname == 0x8B86 || pname == 0x8B89) v = 1;
  arr_set_i32(out, 0, v);
}
int32_t jc_gl_glGetProgrami(int32_t p, int32_t pname) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, int *);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, int *))gl_proc("glGetProgramiv");
    if (fn) { int v = 0; fn((unsigned int)p, (unsigned int)pname, &v); return v; }
  }
  (void)p;
  if (pname == 0x8B82 || pname == 0x8B84 || pname == 0x8B86 || pname == 0x8B89) return 1;
  return 0;
}
int64_t jc_gl_glGetProgramInfoLog(int32_t p) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, int *, char *);
    if (!fn) fn = (void (*)(unsigned int, int, int *, char *))gl_proc("glGetProgramInfoLog");
    if (fn) {
      char buf[2048]; int len = 0; buf[0] = 0;
      fn((unsigned int)p, (int)sizeof buf, &len, buf);
      return swt_str(buf);
    }
  }
  (void)p; return swt_str("");
}
static int32_t name_hash(const char *s) {
  uint32_t h = 2166136261u;
  for (; s && *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return (int32_t)(h & 0x7fffffff);
}
void jc_gl_glBindAttribLocation(int32_t p, int32_t idx, int64_t name) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, const char *);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, const char *))gl_proc("glBindAttribLocation");
    if (fn) { char *u = obj_utf8(name); fn((unsigned int)p, (unsigned int)idx, u ? u : ""); return; }
  }
  (void)p; (void)idx; (void)name;
}
int32_t jc_gl_glGetAttribLocation(int32_t p, int64_t name) {
  char *u = obj_utf8(name);
  if (gl_native()) {
    static int (*fn)(unsigned int, const char *);
    if (!fn) fn = (int (*)(unsigned int, const char *))gl_proc("glGetAttribLocation");
    if (fn) return fn((unsigned int)p, u ? u : "");
  }
  (void)p;
  if (u && u[0] == 'a') return 0;
  int32_t h = name_hash(u);
  return h % 8;
}
int32_t jc_gl_glGetUniformLocation(int32_t p, int64_t name) {
  char *u = obj_utf8(name);
  if (gl_native()) {
    static int (*fn)(unsigned int, const char *);
    if (!fn) fn = (int (*)(unsigned int, const char *))gl_proc("glGetUniformLocation");
    if (fn) return fn((unsigned int)p, u ? u : "");
  }
  if (p <= 0 || p >= GL_MAX_OBJ || !g_program_used[p]) return -1;
  int32_t h = name_hash(u);
  return (h % 512) + 1;
}
void jc_gl_glUniform1i(int32_t l, int32_t v) {
  if (gl_native()) {
    static void (*fn)(int, int);
    if (!fn) fn = (void (*)(int, int))gl_proc("glUniform1i");
    if (fn) { fn(l, v); return; }
  }
  (void)l; (void)v;
}
void jc_gl_glUniform1f(int32_t l, int64_t v) {
  if (gl_native()) {
    static void (*fn)(int, float);
    if (!fn) fn = (void (*)(int, float))gl_proc("glUniform1f");
    if (fn) { fn(l, gl_f(v)); return; }
  }
  (void)l; (void)v;
}
void jc_gl_glUniform2f(int32_t l, int64_t a, int64_t b) {
  if (gl_native()) {
    static void (*fn)(int, float, float);
    if (!fn) fn = (void (*)(int, float, float))gl_proc("glUniform2f");
    if (fn) { fn(l, gl_f(a), gl_f(b)); return; }
  }
  (void)l; (void)a; (void)b;
}
void jc_gl_glUniform3f(int32_t l, int64_t a, int64_t b, int64_t c) {
  if (gl_native()) {
    static void (*fn)(int, float, float, float);
    if (!fn) fn = (void (*)(int, float, float, float))gl_proc("glUniform3f");
    if (fn) { fn(l, gl_f(a), gl_f(b), gl_f(c)); return; }
  }
  (void)l; (void)a; (void)b; (void)c;
}
void jc_gl_glUniform4f(int32_t l, int64_t a, int64_t b, int64_t c, int64_t d) {
  if (gl_native()) {
    static void (*fn)(int, float, float, float, float);
    if (!fn) fn = (void (*)(int, float, float, float, float))gl_proc("glUniform4f");
    if (fn) { fn(l, gl_f(a), gl_f(b), gl_f(c), gl_f(d)); return; }
  }
  (void)l; (void)a; (void)b; (void)c; (void)d;
}
void jc_gl_glUniform1fv(int32_t l, int64_t v) {
  if (gl_native()) {
    static void (*fn)(int, int, const float *);
    if (!fn) fn = (void (*)(int, int, const float *))gl_proc("glUniform1fv");
    if (fn) { fn(l, arr_len(v), (const float *)gl_arr_data(v)); return; }
  }
  (void)l; (void)v;
}
void jc_gl_glUniform2fv(int32_t l, int64_t v) {
  if (gl_native()) {
    static void (*fn)(int, int, const float *);
    if (!fn) fn = (void (*)(int, int, const float *))gl_proc("glUniform2fv");
    if (fn) { fn(l, arr_len(v) / 2, (const float *)gl_arr_data(v)); return; }
  }
  (void)l; (void)v;
}
void jc_gl_glUniform3fv(int32_t l, int64_t v) {
  if (gl_native()) {
    static void (*fn)(int, int, const float *);
    if (!fn) fn = (void (*)(int, int, const float *))gl_proc("glUniform3fv");
    if (fn) { fn(l, arr_len(v) / 3, (const float *)gl_arr_data(v)); return; }
  }
  (void)l; (void)v;
}
void jc_gl_glUniform4fv(int32_t l, int64_t v) {
  if (gl_native()) {
    static void (*fn)(int, int, const float *);
    if (!fn) fn = (void (*)(int, int, const float *))gl_proc("glUniform4fv");
    if (fn) { fn(l, arr_len(v) / 4, (const float *)gl_arr_data(v)); return; }
  }
  (void)l; (void)v;
}
void jc_gl_glUniformMatrix4fv(int32_t l, int32_t t, int64_t v) {
  if (gl_native()) {
    static void (*fn)(int, int, unsigned char, const float *);
    if (!fn) fn = (void (*)(int, int, unsigned char, const float *))gl_proc("glUniformMatrix4fv");
    if (fn) { fn(l, arr_len(v) / 16, t ? 1 : 0, (const float *)gl_arr_data(v)); return; }
  }
  (void)l; (void)t; (void)v;
}
void jc_gl_glEnableVertexAttribArray(int32_t i) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glEnableVertexAttribArray");
    if (fn) { fn((unsigned int)i); return; }
  }
  if (i >= 0 && i < 4096) g_enabled[i + 2048] = 1;
}
void jc_gl_glDisableVertexAttribArray(int32_t i) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glDisableVertexAttribArray");
    if (fn) { fn((unsigned int)i); return; }
  }
  if (i >= 0 && i < 4096) g_enabled[i + 2048] = 0;
}
void jc_gl_glVertexAttribPointer(int32_t idx, int32_t size, int32_t type, int32_t norm,
                                 int32_t stride, int64_t ptr) {
  if (gl_native()) {
    static void (*fn)(unsigned int, int, unsigned int, unsigned char, int, const void *);
    if (!fn) fn = (void (*)(unsigned int, int, unsigned int, unsigned char, int, const void *))gl_proc("glVertexAttribPointer");
    if (fn) { fn((unsigned int)idx, size, (unsigned int)type, norm ? 1 : 0, stride, (const void *)(intptr_t)ptr); return; }
  }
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

int32_t jc_gl_glGenVertexArrays(void) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int *);
    if (!fn) fn = (void (*)(int, unsigned int *))gl_proc("glGenVertexArrays");
    if (fn) { unsigned int id = 0; fn(1, &id); return (int32_t)id; }
  }
  return next_id(&g_next_vao, g_vao_used);
}
void jc_gl_glGenVertexArrays_arr(int64_t a) {
  if (gl_native()) {
    static void (*fn)(int, unsigned int *);
    if (!fn) fn = (void (*)(int, unsigned int *))gl_proc("glGenVertexArrays");
    if (fn) { fn(arr_len(a), (unsigned int *)gl_arr_data(a)); return; }
  }
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) arr_set_i32(a, i, jc_gl_glGenVertexArrays());
}
void jc_gl_glBindVertexArray(int32_t v) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glBindVertexArray");
    if (fn) { fn((unsigned int)v); return; }
  }
  g_bound_vao = v;
}
void jc_gl_glDeleteVertexArrays(int32_t v) {
  if (gl_native()) {
    static void (*fn)(int, const unsigned int *);
    if (!fn) fn = (void (*)(int, const unsigned int *))gl_proc("glDeleteVertexArrays");
    if (fn) { unsigned int x = (unsigned int)v; fn(1, &x); return; }
  }
  if (v > 0 && v < GL_MAX_OBJ) g_vao_used[v] = 0;
}
void jc_gl_glDeleteVertexArrays_arr(int64_t a) {
  if (gl_native()) {
    static void (*fn)(int, const unsigned int *);
    if (!fn) fn = (void (*)(int, const unsigned int *))gl_proc("glDeleteVertexArrays");
    if (fn) { fn(arr_len(a), (const unsigned int *)gl_arr_data(a)); return; }
  }
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_gl_glDeleteVertexArrays(arr_get_i32(a, i));
}
void jc_gl_glGenerateMipmap(int32_t t) {
  if (gl_native()) {
    static void (*fn)(unsigned int);
    if (!fn) fn = (void (*)(unsigned int))gl_proc("glGenerateMipmap");
    if (fn) { fn((unsigned int)t); return; }
  }
  (void)t;
}
void jc_gl_glBindFragDataLocation(int32_t p, int32_t color, int64_t name) {
  if (gl_native()) {
    static void (*fn)(unsigned int, unsigned int, const char *);
    if (!fn) fn = (void (*)(unsigned int, unsigned int, const char *))gl_proc("glBindFragDataLocation");
    if (fn) { char *u = obj_utf8(name); fn((unsigned int)p, (unsigned int)color, u ? u : ""); return; }
  }
  (void)p; (void)color; (void)name;
}
