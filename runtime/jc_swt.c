/* SWT compatibility runtime: headless widget model, events, layouts and
 * graphics resource values. Basic but deterministic so SWT hello-window code
 * runs without a display server; GLCanvas hooks live in jc_gl.c. */
#include "jc.h"
#include "jc_gui.h"
#include "jc_toolkit.h"

#include <stdio.h>
#include <string.h>

#define SWT_DISPLAY_MAGIC 0x44535054
#define SWT_WIDGET_MAGIC  0x57494447
#define SWT_RES_MAGIC     0x52455321
#define SWT_COLOR_MAGIC   0x434F4C21

#define KIND_WIDGET   1
#define KIND_COMPOSITE 2
#define KIND_SHELL    3
#define KIND_LABEL    4
#define KIND_BUTTON   5
#define KIND_TEXT     6
#define KIND_LIST     7
#define KIND_CANVAS   8
#define KIND_GLCANVAS 9

typedef struct swt_vec {
  int64_t *items;
  int32_t n, cap;
} swt_vec;

typedef struct swt_task {
  uint64_t due;
  int64_t order;
  int64_t runnable;
} swt_task;

typedef struct swt_display {
  int32_t magic;
  int32_t disposed;
  int64_t app_name;
  int64_t system_font;
  swt_vec shells;
  swt_task *tasks;
  int32_t ntask, captask;
  int64_t next_order;
  int64_t active_shell;
  int64_t focus_control;
  int64_t last_display;
} swt_display;

typedef struct swt_widget {
  int32_t magic;
  int32_t kind;
  int64_t display;
  int64_t parent;
  int32_t style, disposed, visible, enabled, editable, checked, alignment;
  int32_t x, y, w, h;
  int64_t text, tooltip, layout_data, image;
  int64_t data_obj;
  swt_vec data_keys, data_vals;
  swt_vec children;
  swt_vec listener_kind, listener_obj;
  swt_vec selection, paint, dispose, key, mouse, focus, control, modify, verify, shell;
  swt_vec items;
  int64_t layout, default_button, menu_bar;
  int64_t color_bg, color_fg, font;
  int32_t fullscreen, minimized, maximized;
  int32_t sel_start, sel_end;
  int32_t native_win;
  int32_t native_visible;
} swt_widget;

typedef struct swt_resource {
  int32_t magic;
  int32_t disposed;
  int64_t kind;
} swt_resource;

typedef struct swt_color {
  int32_t magic;
  int32_t disposed;
  int32_t r, g, b;
} swt_color;

void jc_swt_display_init(int64_t o);
void jc_swt_exc_init_msg(int64_t o, int32_t code, int64_t msg);
void jc_swt_widget_dispose(int64_t o);
void jc_swt_shell_close(int64_t o);
void jc_swt_color_init(int64_t o, int32_t r, int32_t g, int32_t b);
void jc_swt_rect_init(int64_t o, int32_t x, int32_t y, int32_t w, int32_t h);
void jc_swt_point_init(int64_t o, int32_t x, int32_t y);
void jc_swt_rgb_init(int64_t o, int32_t r, int32_t g, int32_t b);
void jc_swt_widget_notify_listeners(int64_t o, int32_t type, int64_t evt);

static int64_t g_default_display;
static int64_t g_current_display;

/* ------------------------------------------------------------- helpers */

static int64_t swt_str(const char *s) {
  if (!s) s = "";
  return jc_string_from_utf8(s, (int32_t)strlen(s));
}

static char *swt_utf8(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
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

static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}

static int64_t get_ref(int64_t o, int off) {
  if (!o) return 0;
  return *(int64_t *)((char *)(intptr_t)o + off);
}

static void set_ref(int64_t o, int off, int64_t v) {
  if (!o) return;
  *(int64_t *)((char *)(intptr_t)o + off) = v;
}

static int32_t get_i32(int64_t o, int off) {
  if (!o) return 0;
  return *(int32_t *)((char *)(intptr_t)o + off);
}

static void set_i32(int64_t o, int off, int32_t v) {
  if (!o) return;
  *(int32_t *)((char *)(intptr_t)o + off) = v;
}

static int class_is(int64_t o, const char *name) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  for (; k; k = k->super) {
    if (k->name && strcmp(k->name, name) == 0) return 1;
  }
  return 0;
}

static void vec_push(swt_vec *v, int64_t x) {
  if (v->n == v->cap) {
    int32_t cap = v->cap ? v->cap * 2 : 4;
    int64_t *items = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (v->n > 0) memcpy(items, v->items, sizeof(int64_t) * (size_t)v->n);
    if (v->items) GC_FREE(v->items);
    v->items = items;
    v->cap = cap;
  }
  v->items[v->n++] = x;
}

static int32_t vec_index(swt_vec *v, int64_t x) {
  for (int32_t i = 0; i < v->n; i++) if (v->items[i] == x) return i;
  return -1;
}

static void vec_remove(swt_vec *v, int64_t x) {
  int32_t i = vec_index(v, x);
  if (i < 0) return;
  for (int32_t j = i + 1; j < v->n; j++) v->items[j - 1] = v->items[j];
  v->n--;
}

static int64_t new_ref_array(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}

static void ref_array_set(int64_t a, int i, int64_t v) {
  if (!a) return;
  jc_array *arr = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= arr->length) return;
  *(int64_t *)(arr->data + (size_t)i * (size_t)arr->elem_size) = v;
}

static int64_t ptr_to_obj(void *p) { return (int64_t)(intptr_t)p; }
static void *obj_to_ptr(int64_t o) { return (void *)(intptr_t)o; }

static swt_display *display_state(int64_t o) {
  if (!o) return NULL;
  swt_display *d = (swt_display *)get_ref(o, 8);
  if (!d || d->magic != SWT_DISPLAY_MAGIC) return NULL;
  return d;
}

static swt_display *display_ensure(int64_t o) {
  if (!o) { jc_throw_null(); return NULL; }
  swt_display *d = display_state(o);
  if (!d) {
    d = (swt_display *)GC_MALLOC(sizeof *d);
    memset(d, 0, sizeof *d);
    d->magic = SWT_DISPLAY_MAGIC;
    set_ref(o, 8, ptr_to_obj(d));
  }
  return d;
}

static swt_widget *widget_state(int64_t o) {
  if (!o) return NULL;
  swt_widget *w = (swt_widget *)get_ref(o, 8);
  if (!w || w->magic != SWT_WIDGET_MAGIC) return NULL;
  return w;
}

static swt_widget *widget_ensure(int64_t o) {
  if (!o) { jc_throw_null(); return NULL; }
  swt_widget *w = widget_state(o);
  if (!w) {
    w = (swt_widget *)GC_MALLOC(sizeof *w);
    memset(w, 0, sizeof *w);
    w->magic = SWT_WIDGET_MAGIC;
    w->enabled = 1;
    w->w = 64;
    w->h = 24;
    set_ref(o, 8, ptr_to_obj(w));
  }
  return w;
}

static int swt_native_ready(void) {
  if (!jc_tk_native_enabled()) return 0;
  if (!jc_gui_available()) return 0;
  return jc_gui_init();
}

static void swt_native_title(int64_t w, char *buf, size_t cap) {
  swt_widget *st = widget_state(w);
  if (!st) { snprintf(buf, cap, "SWT"); return; }
  if (st->text) {
    char *u = swt_utf8(st->text);
    if (u) { snprintf(buf, cap, "%s", u); return; }
  }
  if (st->kind == KIND_GLCANVAS) snprintf(buf, cap, "SWT GLCanvas");
  else snprintf(buf, cap, "SWT");
}

static void swt_native_shell_sync(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || w->kind != KIND_SHELL || w->disposed) return;
  if (!swt_native_ready()) return;
  char title[256];
  swt_native_title(o, title, sizeof title);
  int resizable = (w->style & (1 << 4)) != 0;
  int undecorated = (w->style & (1 << 3)) != 0;
  if (!w->native_win) {
    w->native_win = jc_gui_window_create(title, w->x, w->y,
        w->w > 0 ? w->w : 1, w->h > 0 ? w->h : 1, resizable, undecorated);
  } else {
    jc_gui_window_set_title(w->native_win, title);
    jc_gui_window_move(w->native_win, w->x, w->y);
    jc_gui_window_resize(w->native_win, w->w > 0 ? w->w : 1, w->h > 0 ? w->h : 1);
  }
  if (w->native_win && w->native_visible != (w->visible ? 1 : 0)) {
    jc_gui_window_show(w->native_win, w->visible ? 1 : 0);
    w->native_visible = w->visible ? 1 : 0;
  }
}

static void swt_native_destroy(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  if (w->kind == KIND_GLCANVAS && jc_tk_gl_active()) jc_tk_gl_destroy();
  if (w->native_win) {
    jc_gui_window_show(w->native_win, 0);
    jc_gui_window_destroy(w->native_win);
    w->native_win = 0;
    w->native_visible = 0;
  }
}

static swt_resource *resource_state(int64_t o) {
  if (!o) return NULL;
  swt_resource *r = (swt_resource *)get_ref(o, 8);
  if (!r || r->magic != SWT_RES_MAGIC) return NULL;
  return r;
}

static swt_resource *resource_ensure(int64_t o) {
  if (!o) { jc_throw_null(); return NULL; }
  swt_resource *r = resource_state(o);
  if (!r) {
    r = (swt_resource *)GC_MALLOC(sizeof *r);
    memset(r, 0, sizeof *r);
    r->magic = SWT_RES_MAGIC;
    set_ref(o, 8, ptr_to_obj(r));
  }
  return r;
}

static swt_color *color_state(int64_t o) {
  if (!o) return NULL;
  swt_color *c = (swt_color *)get_ref(o, 8);
  if (!c || c->magic != SWT_COLOR_MAGIC) return NULL;
  return c;
}

static swt_color *color_ensure(int64_t o) {
  if (!o) { jc_throw_null(); return NULL; }
  swt_color *c = color_state(o);
  if (!c) {
    c = (swt_color *)GC_MALLOC(sizeof *c);
    memset(c, 0, sizeof *c);
    c->magic = SWT_COLOR_MAGIC;
    set_ref(o, 8, ptr_to_obj(c));
  }
  return c;
}

static int64_t default_display(void) {
  if (g_default_display && class_is(g_default_display, "org/eclipse/swt/widgets/Display")) {
    swt_display *d = display_state(g_default_display);
    if (d && !d->disposed) return g_default_display;
  }
  int64_t d = new_obj("org/eclipse/swt/widgets/Display");
  jc_swt_display_init(d);
  return d;
}

static void swt_throw(int32_t code, const char *msg) {
  int64_t e = new_obj("org/eclipse/swt/SWTException");
  jc_swt_exc_init_msg(e, code, swt_str(msg ? msg : "SWT error"));
  jc_throw(e);
}

/* ------------------------------------------------------------- listeners */

static void call_iface(int64_t listener, const char *iface, const char *method,
                       const char *desc, int64_t evt) {
  if (!listener) return;
  jc_class *ik = jc_class_for_name(iface);
  if (ik) {
    void *fn = jc_itab_lookup_opt(jc_class_of(listener), ik, method, desc);
    if (fn) {
      ((void (*)(int64_t, int64_t))fn)(listener, evt);
      return;
    }
  }
  int64_t args[1] = {evt};
  int64_t out = 0;
  jc_reflect_try_invoke(listener, method, 1, args, &out);
}

static void call_run(int64_t r) {
  if (!r) return;
  jc_class *ik = jc_class_for_name("java/lang/Runnable");
  if (ik) {
    void *fn = jc_itab_lookup_opt(jc_class_of(r), ik, "run", "()V");
    if (fn) {
      ((void (*)(int64_t))fn)(r);
      return;
    }
  }
  int64_t out = 0;
  jc_reflect_try_invoke(r, "run", 0, NULL, &out);
}

static int64_t make_event(int64_t widget, int32_t type) {
  int64_t e = new_obj("org/eclipse/swt/widgets/Event");
  swt_widget *w = widget_state(widget);
  set_ref(e, 8, w ? w->display : 0);
  set_ref(e, 24, widget);
  set_i32(e, 32, type);
  set_i32(e, 144, 1);
  set_i32(e, 176, (int32_t)(jc_clock_monotonic_ns() / 1000000ULL));
  return e;
}

static int64_t make_typed_event(const char *cls, int64_t widget, int32_t type, int64_t src) {
  int64_t e = new_obj(cls);
  swt_widget *w = widget_state(widget);
  set_ref(e, 8, widget); /* EventObject.source */
  set_ref(e, 16, w ? w->display : 0);
  set_ref(e, 24, widget);
  set_i32(e, 32, (int32_t)(jc_clock_monotonic_ns() / 1000000ULL));
  set_ref(e, 40, src ? get_ref(src, 16) : 0); /* data */
  if (src) {
    /* copy common coordinates from generic Event offsets */
    set_i32(e, 48, get_i32(src, 40));
    set_i32(e, 56, get_i32(src, 48));
    set_i32(e, 64, get_i32(src, 56));
    set_i32(e, 72, get_i32(src, 64));
  }
  (void)type;
  return e;
}

static void invoke_event_vec(swt_vec *v, const char *iface, const char *method,
                             const char *desc, int64_t evt) {
  if (!v || v->n == 0) return;
  int32_t n = v->n;
  int64_t items[n];
  memcpy(items, v->items, sizeof(int64_t) * (size_t)n);
  for (int32_t i = 0; i < n; i++)
    call_iface(items[i], iface, method, desc, evt);
}

static void fire_dispose(int64_t o, swt_widget *w) {
  if (w->dispose.n == 0) return;
  int64_t evt = new_obj("org/eclipse/swt/events/DisposeEvent");
  set_ref(evt, 8, o);
  set_ref(evt, 16, w->display);
  set_ref(evt, 24, o);
  invoke_event_vec(&w->dispose, "org/eclipse/swt/events/DisposeListener", "dispose",
                   "(Lorg/eclipse/swt/events/DisposeEvent;)V", evt);
}

/* ----------------------------------------------------------- geometry */

void jc_swt_point_init0(int64_t o) {
  set_i32(o, 8, 0);
  set_i32(o, 16, 0);
}
void jc_swt_point_init(int64_t o, int32_t x, int32_t y) {
  set_i32(o, 8, x);
  set_i32(o, 16, y);
}
int64_t jc_swt_point_to_string(int64_t o) {
  char buf[96];
  snprintf(buf, sizeof buf, "Point {%d, %d}", get_i32(o, 8), get_i32(o, 16));
  return swt_str(buf);
}
void jc_swt_rect_init0(int64_t o) {
  set_i32(o, 8, 0); set_i32(o, 16, 0); set_i32(o, 24, 0); set_i32(o, 32, 0);
}
void jc_swt_rect_init(int64_t o, int32_t x, int32_t y, int32_t w, int32_t h) {
  set_i32(o, 8, x); set_i32(o, 16, y); set_i32(o, 24, w); set_i32(o, 32, h);
}
int64_t jc_swt_rect_to_string(int64_t o) {
  char buf[128];
  snprintf(buf, sizeof buf, "Rectangle {%d, %d, %d, %d}", get_i32(o, 8), get_i32(o, 16),
           get_i32(o, 24), get_i32(o, 32));
  return swt_str(buf);
}
int32_t jc_swt_rect_contains(int64_t o, int32_t x, int32_t y) {
  int32_t rx = get_i32(o, 8), ry = get_i32(o, 16), rw = get_i32(o, 24), rh = get_i32(o, 32);
  return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}
int32_t jc_swt_rect_contains_point(int64_t o, int64_t p) {
  return jc_swt_rect_contains(o, get_i32(p, 8), get_i32(p, 16));
}
void jc_swt_rgb_init(int64_t o, int32_t r, int32_t g, int32_t b) {
  set_i32(o, 8, r); set_i32(o, 16, g); set_i32(o, 24, b);
}
int64_t jc_swt_rgb_to_string(int64_t o) {
  char buf[96];
  snprintf(buf, sizeof buf, "RGB {%d, %d, %d}", get_i32(o, 8), get_i32(o, 16), get_i32(o, 24));
  return swt_str(buf);
}

/* -------------------------------------------------------------- colors */

void jc_swt_color_init(int64_t o, int32_t r, int32_t g, int32_t b) {
  swt_color *c = color_ensure(o);
  c->r = r; c->g = g; c->b = b;
}
void jc_swt_color_init_device(int64_t o, int64_t dev, int32_t r, int32_t g, int32_t b) {
  (void)dev;
  jc_swt_color_init(o, r, g, b);
}
void jc_swt_color_init_rgb(int64_t o, int64_t dev, int64_t rgb) {
  (void)dev;
  jc_swt_color_init(o, get_i32(rgb, 8), get_i32(rgb, 16), get_i32(rgb, 24));
}
int32_t jc_swt_color_get_red(int64_t o) { swt_color *c = color_state(o); return c ? c->r : 0; }
int32_t jc_swt_color_get_green(int64_t o) { swt_color *c = color_state(o); return c ? c->g : 0; }
int32_t jc_swt_color_get_blue(int64_t o) { swt_color *c = color_state(o); return c ? c->b : 0; }
int64_t jc_swt_color_get_rgb(int64_t o) {
  swt_color *c = color_state(o);
  int64_t rgb = new_obj("org/eclipse/swt/graphics/RGB");
  jc_swt_rgb_init(rgb, c ? c->r : 0, c ? c->g : 0, c ? c->b : 0);
  return rgb;
}

/* ---------------------------------------------------------- resources */

void jc_swt_resource_init(int64_t o) { (void)resource_ensure(o); }
void jc_swt_resource_dispose(int64_t o) {
  swt_color *c = color_state(o);
  if (c) { c->disposed = 1; return; }
  swt_resource *r = resource_state(o);
  if (r) r->disposed = 1;
}
int32_t jc_swt_resource_is_disposed(int64_t o) {
  swt_color *c = color_state(o);
  if (c) return c->disposed;
  swt_resource *r = resource_state(o);
  return r ? r->disposed : 1;
}
void jc_swt_font_init(int64_t o, int64_t dev, int64_t name, int32_t h, int32_t style, int32_t strike) {
  (void)dev; (void)name; (void)h; (void)style; (void)strike;
  resource_ensure(o);
}
void jc_swt_font_init_data(int64_t o, int64_t dev, int64_t data) {
  (void)dev; (void)data; resource_ensure(o);
}
void jc_swt_image_init(int64_t o, int64_t dev, int32_t w, int32_t h) {
  (void)dev; (void)w; (void)h; resource_ensure(o);
}
void jc_swt_image_init_path(int64_t o, int64_t dev, int64_t path) {
  (void)dev; (void)path; resource_ensure(o);
}
void jc_swt_gc_init(int64_t o, int64_t drawable) { (void)drawable; resource_ensure(o); }
void jc_swt_layout_init0(int64_t o) { (void)o; }
void jc_swt_layout_init(int64_t o, int32_t style) { (void)o; (void)style; }
void jc_swt_layout_init_bool(int64_t o, int32_t cols, int32_t equal) { (void)o; (void)cols; (void)equal; }
void jc_swt_griddata_init0(int64_t o) { (void)o; }
void jc_swt_griddata_init2(int64_t o, int32_t h, int32_t v) { set_i32(o, 8, h); set_i32(o, 16, v); }
void jc_swt_griddata_init4(int64_t o, int32_t h, int32_t v, int32_t w, int32_t hh) {
  set_i32(o, 8, h); set_i32(o, 16, v); set_i32(o, 24, w); set_i32(o, 32, hh);
}
void jc_swt_griddata_init6(int64_t o, int32_t h, int32_t v, int32_t w, int32_t hh, int32_t hs, int32_t vs) {
  set_i32(o, 8, h); set_i32(o, 16, v); set_i32(o, 24, w); set_i32(o, 32, hh);
  set_i32(o, 56, hs); set_i32(o, 64, vs);
}

/* ------------------------------------------------------------- display */

static void display_init_common(int64_t o) {
  swt_display *d = display_ensure(o);
  if (!d->app_name) d->app_name = swt_str("jc");
  d->last_display = o;
  g_current_display = o;
  if (!g_default_display) g_default_display = o;
  /* Probe/load a real SWT native library when available.  The widget model
   * stays deterministic; native windows are provided by the display peer. */
  (void)jc_tk_swt_available();
}

void jc_swt_device_init(int64_t o) { (void)resource_ensure(o); }
void jc_swt_device_dispose(int64_t o) { jc_swt_resource_dispose(o); }
void jc_swt_display_init(int64_t o) { display_init_common(o); }
void jc_swt_display_init_data(int64_t o, int64_t dd) { (void)dd; display_init_common(o); }

int64_t jc_swt_display_get_default(void) { return default_display(); }
int64_t jc_swt_display_get_current(void) {
  if (g_current_display) {
    swt_display *d = display_state(g_current_display);
    if (d && !d->disposed) return g_current_display;
  }
  return default_display();
}
int64_t jc_swt_display_getAppName(int64_t o) { (void)o; return default_display(); }

void jc_swt_display_dispose(int64_t o) {
  swt_display *d = display_state(o);
  if (!d || d->disposed) return;
  d->disposed = 1;
  for (int32_t i = 0; i < d->shells.n; i++) {
    int64_t s = d->shells.items[i];
    swt_widget *w = widget_state(s);
    if (w && !w->disposed) jc_swt_widget_dispose(s);
  }
  if (g_default_display == o) g_default_display = 0;
  if (g_current_display == o) g_current_display = 0;
}
int32_t jc_swt_display_is_disposed(int64_t o) {
  swt_display *d = display_state(o);
  return d ? d->disposed : 1;
}
void jc_swt_display_sleep(int64_t o) { (void)o; }

static void schedule_task(int64_t o, int64_t runnable, uint64_t delay_ms) {
  if (!runnable) return;
  swt_display *d = display_ensure(o);
  if (d->ntask == d->captask) {
    int32_t cap = d->captask ? d->captask * 2 : 4;
    swt_task *nt = (swt_task *)GC_MALLOC(sizeof(swt_task) * (size_t)cap);
    if (d->ntask > 0) memcpy(nt, d->tasks, sizeof(swt_task) * (size_t)d->ntask);
    if (d->tasks) GC_FREE(d->tasks);
    d->tasks = nt;
    d->captask = cap;
  }
  swt_task *t = &d->tasks[d->ntask++];
  t->due = jc_clock_monotonic_ns() + delay_ms * 1000000ULL;
  t->order = d->next_order++;
  t->runnable = runnable;
}
void jc_swt_display_async_exec(int64_t o, int64_t r) { schedule_task(o, r, 0); }
void jc_swt_display_sync_exec(int64_t o, int64_t r) {
  swt_display *d = display_state(o);
  if (d && d->disposed) swt_throw(1, "Device is disposed");
  call_run(r);
}
void jc_swt_display_timer_exec(int64_t o, int32_t ms, int64_t r) {
  if (ms < 0) return;
  schedule_task(o, r, (uint64_t)ms);
}
int32_t jc_swt_display_read_and_dispatch(int64_t o) {
  swt_display *d = display_state(o);
  if (!d || d->disposed) return 0;
  if (swt_native_ready()) {
    jc_gui_event gev;
    while (jc_gui_poll_event(&gev)) {
      if (gev.type == JC_GUI_EVENT_WINDOW_RESIZE) {
        for (int32_t i = 0; i < d->shells.n; i++) {
          int64_t s = d->shells.items[i];
          swt_widget *w = widget_state(s);
          if (w && !w->disposed && w->native_win == gev.window) {
            w->x = gev.x; w->y = gev.y; w->w = gev.width; w->h = gev.height;
            if (w->control.n > 0) {
              int64_t evt = make_event(s, 11);
              set_i32(evt, 40, gev.x); set_i32(evt, 48, gev.y);
              set_i32(evt, 56, gev.width); set_i32(evt, 64, gev.height);
              jc_swt_widget_notify_listeners(s, 11, evt);
            }
          }
        }
      } else if (gev.type == JC_GUI_EVENT_WINDOW_CLOSE) {
        for (int32_t i = 0; i < d->shells.n; i++) {
          int64_t s = d->shells.items[i];
          swt_widget *w = widget_state(s);
          if (w && !w->disposed && w->native_win == gev.window) {
            jc_swt_shell_close(s);
            break;
          }
        }
      }
    }
  }
  uint64_t now = jc_clock_monotonic_ns();
  int32_t best = -1;
  for (int32_t i = 0; i < d->ntask; i++) {
    if (d->tasks[i].due > now) continue;
    if (best < 0 || d->tasks[i].order < d->tasks[best].order) best = i;
  }
  if (best < 0) return 0;
  int64_t r = d->tasks[best].runnable;
  for (int32_t j = best + 1; j < d->ntask; j++) d->tasks[j - 1] = d->tasks[j];
  d->ntask--;
  call_run(r);
  return 1;
}
int64_t jc_swt_display_get_shells(int64_t o) {
  swt_display *d = display_ensure(o);
  int32_t n = 0;
  for (int32_t i = 0; i < d->shells.n; i++) {
    swt_widget *w = widget_state(d->shells.items[i]);
    if (w && !w->disposed) n++;
  }
  int64_t arr = new_ref_array("[Lorg/eclipse/swt/widgets/Shell;", n);
  int32_t j = 0;
  for (int32_t i = 0; i < d->shells.n; i++) {
    swt_widget *w = widget_state(d->shells.items[i]);
    if (w && !w->disposed) ref_array_set(arr, j++, d->shells.items[i]);
  }
  return arr;
}
int64_t jc_swt_display_get_active_shell(int64_t o) {
  swt_display *d = display_ensure(o);
  if (d->active_shell) {
    swt_widget *w = widget_state(d->active_shell);
    if (w && !w->disposed) return d->active_shell;
  }
  for (int32_t i = d->shells.n - 1; i >= 0; i--) {
    swt_widget *w = widget_state(d->shells.items[i]);
    if (w && !w->disposed && w->visible) return d->shells.items[i];
  }
  return 0;
}
int64_t jc_swt_display_get_focus_control(int64_t o) {
  swt_display *d = display_ensure(o);
  return d->focus_control;
}
int64_t jc_swt_display_get_bounds(int64_t o) {
  (void)o;
  int64_t r = new_obj("org/eclipse/swt/graphics/Rectangle");
  int sw = 1280, sh = 800;
  if (swt_native_ready()) {
    int nw = 0, nh = 0;
    if (jc_gui_screen_size(&nw, &nh) && nw > 0 && nh > 0) { sw = nw; sh = nh; }
  }
  jc_swt_rect_init(r, 0, 0, sw, sh);
  return r;
}
int64_t jc_swt_display_get_primary_monitor(int64_t o) {
  (void)o;
  return new_obj("org/eclipse/swt/widgets/Monitor");
}
int64_t jc_swt_display_get_monitors(int64_t o) {
  (void)o;
  int64_t arr = new_ref_array("[Lorg/eclipse/swt/widgets/Monitor;", 1);
  ref_array_set(arr, 0, new_obj("org/eclipse/swt/widgets/Monitor"));
  return arr;
}
int64_t jc_swt_display_get_system_color(int64_t o, int32_t id) {
  (void)o;
  int r = 0, g = 0, b = 0;
  switch (id) {
    case 1: r = 255; g = 255; b = 255; break;
    case 2: r = 0; g = 0; b = 0; break;
    case 3: r = 255; g = 0; b = 0; break;
    case 4: r = 127; g = 0; b = 0; break;
    case 5: r = 0; g = 255; b = 0; break;
    case 6: r = 0; g = 127; b = 0; break;
    case 7: r = 255; g = 255; b = 0; break;
    case 8: r = 127; g = 127; b = 0; break;
    case 9: r = 0; g = 0; b = 255; break;
    case 10: r = 0; g = 0; b = 127; break;
    case 11: r = 255; g = 0; b = 255; break;
    case 12: r = 127; g = 0; b = 127; break;
    case 13: r = 0; g = 255; b = 255; break;
    case 14: r = 0; g = 127; b = 127; break;
    case 15: r = 192; g = 192; b = 192; break;
    case 16: r = 127; g = 127; b = 127; break;
  }
  int64_t c = new_obj("org/eclipse/swt/graphics/Color");
  jc_swt_color_init(c, r, g, b);
  return c;
}
void jc_swt_display_set_app_name(int64_t o, int64_t name) {
  swt_display *d = display_ensure(o);
  d->app_name = name ? name : swt_str("jc");
}
int64_t jc_swt_display_get_app_name(int64_t o) {
  swt_display *d = display_ensure(o);
  return d->app_name ? d->app_name : swt_str("jc");
}
int64_t jc_swt_display_get_dpi(int64_t o) {
  (void)o;
  int dpi = 96;
  if (swt_native_ready()) {
    int native_dpi = jc_gui_screen_dpi();
    if (native_dpi > 0) dpi = native_dpi;
  }
  int64_t p = new_obj("org/eclipse/swt/graphics/Point");
  jc_swt_point_init(p, dpi, dpi);
  return p;
}
int64_t jc_swt_display_get_system_font(int64_t o) {
  swt_display *d = display_ensure(o);
  if (!d->system_font) {
    int64_t f = new_obj("org/eclipse/swt/graphics/Font");
    resource_ensure(f);
    d->system_font = f;
  }
  return d->system_font;
}
int32_t jc_swt_double_click_time(void) { return 500; }
int32_t jc_swt_display_double_click_time(int64_t o) { (void)o; return 500; }
int64_t jc_swt_platform0(void) {
#if defined(_WIN32)
  return swt_str("win32");
#elif defined(__APPLE__)
  return swt_str("cocoa");
#else
  return swt_str("gtk");
#endif
}
int64_t jc_swt_platform(int64_t o) { (void)o; return jc_swt_platform0(); }
int32_t jc_swt_version0(void) { return 4950; }
int32_t jc_swt_version(int64_t o) { (void)o; return jc_swt_version0(); }

/* ------------------------------------------------------------- errors */

void jc_swt_exc_init(int64_t o, int32_t code) {
  jc_throwable_init(o, 0);
  set_i32(o, 40, code);
}
void jc_swt_exc_init_msg(int64_t o, int32_t code, int64_t msg) {
  jc_throwable_init(o, msg);
  set_i32(o, 40, code);
}
int32_t jc_swt_exc_code(int64_t o) { return get_i32(o, 40); }
void jc_swt_error(int32_t code) { swt_throw(code, "SWT error"); }
void jc_swt_error_msg(int32_t code, int64_t msg) {
  char *u = swt_utf8(msg);
  swt_throw(code, u ? u : "SWT error");
}
void jc_swt_error_throwable(int32_t code, int64_t t) { (void)t; jc_swt_error(code); }
void jc_swt_error_full(int32_t code, int64_t msg, int64_t t) {
  (void)t;
  jc_swt_error_msg(code, msg);
}

/* ------------------------------------------------------------- widgets */

static int widget_kind_for(int64_t o) {
  jc_class *k = jc_class_of(o);
  const char *n = k && k->name ? k->name : "";
  if (strcmp(n, "org/eclipse/swt/widgets/Shell") == 0) return KIND_SHELL;
  if (strcmp(n, "org/eclipse/swt/opengl/GLCanvas") == 0) return KIND_GLCANVAS;
  if (strcmp(n, "org/eclipse/swt/widgets/Canvas") == 0) return KIND_CANVAS;
  if (strcmp(n, "org/eclipse/swt/widgets/Composite") == 0 ||
      strcmp(n, "org/eclipse/swt/widgets/Decorations") == 0) return KIND_COMPOSITE;
  if (strcmp(n, "org/eclipse/swt/widgets/Label") == 0) return KIND_LABEL;
  if (strcmp(n, "org/eclipse/swt/widgets/Button") == 0) return KIND_BUTTON;
  if (strcmp(n, "org/eclipse/swt/widgets/Text") == 0) return KIND_TEXT;
  if (strcmp(n, "org/eclipse/swt/widgets/List") == 0) return KIND_LIST;
  return KIND_WIDGET;
}

static void widget_init_common(int64_t o, int64_t parent, int32_t style, int force_kind) {
  swt_widget *w = widget_ensure(o);
  w->kind = force_kind ? force_kind : widget_kind_for(o);
  w->style = style;
  w->enabled = 1;
  w->w = 64;
  w->h = 24;
  if (parent) {
    swt_widget *pw = widget_state(parent);
    if (pw) {
      w->display = pw->display;
      w->parent = parent;
      vec_push(&pw->children, o);
      if (pw->style & (1 << 15)) w->visible = 1;
    } else if (class_is(parent, "org/eclipse/swt/widgets/Display")) {
      w->display = parent;
    } else {
      w->display = default_display();
    }
  }
  if (!w->display) w->display = default_display();
  if (w->kind == KIND_SHELL) {
    swt_display *d = display_state(w->display);
    if (d) vec_push(&d->shells, o);
  }
}

void jc_swt_control_init(int64_t o, int64_t parent, int32_t style) {
  widget_init_common(o, parent, style, 0);
}
void jc_swt_control_init_extra(int64_t o, int64_t parent, int32_t style, int32_t extra) {
  (void)extra;
  widget_init_common(o, parent, style, 0);
}
void jc_swt_composite_init(int64_t o, int64_t parent, int32_t style) {
  widget_init_common(o, parent, style, widget_kind_for(o));
}
void jc_swt_shell_init0(int64_t o, int64_t display) {
  widget_init_common(o, display, 0, KIND_SHELL);
}
void jc_swt_shell_init(int64_t o, int64_t display, int32_t style) {
  widget_init_common(o, display, style, KIND_SHELL);
}
void jc_swt_shell_init_parent(int64_t o, int64_t display, int32_t style, int64_t parent) {
  (void)parent;
  widget_init_common(o, display, style, KIND_SHELL);
}
void jc_swt_shell_init_extra(int64_t o, int64_t display, int32_t style, int32_t extra) {
  (void)extra;
  widget_init_common(o, display, style, KIND_SHELL);
}
int32_t jc_swt_native_loaded(void) { return jc_tk_swt_loaded(); }
int32_t jc_swt_native_probe(void) { return jc_tk_swt_probe(); }

void jc_swt_gldata_init(int64_t o) {
  set_i32(o, 8, 1);
  set_i32(o, 32, 24);
  set_i32(o, 96, 3);
  set_i32(o, 104, 2);
}
void jc_swt_glcanvas_init(int64_t o, int64_t parent, int32_t style, int64_t data) {
  (void)data;
  widget_init_common(o, parent, style, KIND_GLCANVAS);
}
void jc_swt_glcanvas_init_mode(int64_t o, int64_t parent, int32_t style, int64_t data, int32_t mode) {
  (void)data; (void)mode;
  widget_init_common(o, parent, style, KIND_GLCANVAS);
}

void jc_swt_widget_dispose(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || w->disposed) return;
  for (int32_t i = 0; i < w->children.n; i++) jc_swt_widget_dispose(w->children.items[i]);
  swt_native_destroy(o);
  fire_dispose(o, w);
  w->disposed = 1;
  swt_widget *p = widget_state(w->parent);
  if (p) vec_remove(&p->children, o);
  if (w->kind == KIND_SHELL) {
    swt_display *d = display_state(w->display);
    if (d && d->active_shell == o) d->active_shell = 0;
  }
}
int32_t jc_swt_widget_is_disposed(int64_t o) {
  swt_widget *w = widget_state(o);
  if (w) return w->disposed;
  swt_display *d = display_state(o);
  if (d) return d->disposed;
  swt_resource *r = resource_state(o);
  if (r) return r->disposed;
  swt_color *c = color_state(o);
  if (c) return c->disposed;
  return 1;
}
int64_t jc_swt_widget_get_display(int64_t o) {
  swt_widget *w = widget_state(o);
  return w ? w->display : 0;
}
int32_t jc_swt_widget_get_style(int64_t o) {
  swt_widget *w = widget_state(o);
  return w ? w->style : 0;
}
int64_t jc_swt_widget_get_parent(int64_t o) {
  swt_widget *w = widget_state(o);
  return w ? w->parent : 0;
}
int64_t jc_swt_widget_get_shell(int64_t o) {
  int64_t cur = o;
  swt_widget *w = widget_state(cur);
  if (w && w->kind == KIND_SHELL) return cur;
  while (w && w->parent) {
    cur = w->parent;
    w = widget_state(cur);
    if (w && w->kind == KIND_SHELL) return cur;
  }
  return 0;
}
void jc_swt_widget_set_text(int64_t o, int64_t text) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  w->text = text;
  if (w->kind == KIND_SHELL) swt_native_shell_sync(o);
  if (w->kind == KIND_TEXT && w->modify.n > 0) {
    int64_t evt = new_obj("org/eclipse/swt/events/ModifyEvent");
    set_ref(evt, 8, o); set_ref(evt, 16, w->display); set_ref(evt, 24, o);
    invoke_event_vec(&w->modify, "org/eclipse/swt/events/ModifyListener", "modifyText",
                     "(Lorg/eclipse/swt/events/ModifyEvent;)V", evt);
  }
}
int64_t jc_swt_widget_get_text(int64_t o) {
  swt_widget *w = widget_state(o);
  return w && w->text ? w->text : swt_str("");
}
void jc_swt_widget_set_bounds(int64_t o, int32_t x, int32_t y, int32_t w, int32_t h) {
  swt_widget *st = widget_state(o);
  if (!st) return;
  st->x = x; st->y = y; st->w = w; st->h = h;
  if (st->kind == KIND_SHELL) swt_native_shell_sync(o);
  else if (st->kind == KIND_GLCANVAS && jc_tk_gl_active()) jc_tk_gl_resize(w, h);
}
void jc_swt_widget_set_bounds_rect(int64_t o, int64_t r) {
  jc_swt_widget_set_bounds(o, get_i32(r, 8), get_i32(r, 16), get_i32(r, 24), get_i32(r, 32));
}
int64_t jc_swt_widget_get_bounds(int64_t o) {
  swt_widget *w = widget_state(o);
  int64_t r = new_obj("org/eclipse/swt/graphics/Rectangle");
  jc_swt_rect_init(r, w ? w->x : 0, w ? w->y : 0, w ? w->w : 0, w ? w->h : 0);
  return r;
}
void jc_swt_widget_set_location(int64_t o, int32_t x, int32_t y) {
  swt_widget *w = widget_state(o);
  if (w) {
    w->x = x; w->y = y;
    if (w->kind == KIND_SHELL) swt_native_shell_sync(o);
  }
}
void jc_swt_widget_set_location_point(int64_t o, int64_t p) {
  jc_swt_widget_set_location(o, get_i32(p, 8), get_i32(p, 16));
}
int64_t jc_swt_widget_get_location(int64_t o) {
  swt_widget *w = widget_state(o);
  int64_t p = new_obj("org/eclipse/swt/graphics/Point");
  jc_swt_point_init(p, w ? w->x : 0, w ? w->y : 0);
  return p;
}
void jc_swt_widget_set_size(int64_t o, int32_t w, int32_t h) {
  swt_widget *st = widget_state(o);
  if (st) {
    st->w = w; st->h = h;
    if (st->kind == KIND_SHELL) swt_native_shell_sync(o);
    else if (st->kind == KIND_GLCANVAS && jc_tk_gl_active()) jc_tk_gl_resize(w, h);
  }
}
void jc_swt_widget_set_size_point(int64_t o, int64_t p) {
  jc_swt_widget_set_size(o, get_i32(p, 8), get_i32(p, 16));
}
int64_t jc_swt_widget_get_size(int64_t o) {
  swt_widget *w = widget_state(o);
  int64_t p = new_obj("org/eclipse/swt/graphics/Point");
  jc_swt_point_init(p, w ? w->w : 0, w ? w->h : 0);
  return p;
}
void jc_swt_widget_set_visible(int64_t o, int32_t v) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  w->visible = v != 0;
  if (w->visible && w->kind == KIND_SHELL) {
    swt_display *d = display_state(w->display);
    if (d) d->active_shell = o;
  }
  if (w->kind == KIND_SHELL) swt_native_shell_sync(o);
}
int32_t jc_swt_widget_get_visible(int64_t o) {
  swt_widget *w = widget_state(o);
  return w ? w->visible : 0;
}
void jc_swt_widget_set_enabled(int64_t o, int32_t v) {
  swt_widget *w = widget_state(o); if (w) w->enabled = v != 0;
}
int32_t jc_swt_widget_get_enabled(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->enabled : 0;
}
void jc_swt_widget_set_layout_data(int64_t o, int64_t d) {
  swt_widget *w = widget_state(o); if (w) w->layout_data = d;
}
int64_t jc_swt_widget_get_layout_data(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->layout_data : 0;
}
void jc_swt_composite_set_layout(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w) w->layout = l;
}
int64_t jc_swt_widget_get_layout(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->layout : 0;
}
int64_t jc_swt_composite_get_children(int64_t o) {
  swt_widget *w = widget_state(o);
  int32_t n = w ? w->children.n : 0;
  int64_t arr = new_ref_array("[Lorg/eclipse/swt/widgets/Control;", n);
  for (int32_t i = 0; i < n; i++) ref_array_set(arr, i, w->children.items[i]);
  return arr;
}
static int32_t text_len(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || !w->text) return 0;
  return ((jc_string *)(intptr_t)w->text)->length;
}
void jc_swt_widget_pack(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  if (w->kind == KIND_SHELL && w->children.n > 0) {
    int32_t maxx = 0, maxy = 0;
    for (int32_t i = 0; i < w->children.n; i++) {
      swt_widget *c = widget_state(w->children.items[i]);
      if (c && c->x + c->w > maxx) maxx = c->x + c->w;
      if (c && c->y + c->h > maxy) maxy = c->y + c->h;
    }
    if (maxx > 0) w->w = maxx;
    if (maxy > 0) w->h = maxy;
    swt_native_shell_sync(o);
    return;
  }
  int32_t len = w->text ? ((jc_string *)(intptr_t)w->text)->length : 0;
  w->w = len > 0 ? len * 8 + 16 : 64;
  w->h = 24;
}
void jc_swt_widget_pack_bool(int64_t o, int32_t b) { (void)b; jc_swt_widget_pack(o); }
int64_t jc_swt_widget_compute_size(int64_t o, int32_t wHint, int32_t hHint) {
  swt_widget *w = widget_state(o);
  int32_t len = w && w->text ? ((jc_string *)(intptr_t)w->text)->length : 0;
  int32_t width = wHint > 0 ? wHint : (len > 0 ? len * 8 + 16 : 64);
  int32_t height = hHint > 0 ? hHint : 24;
  int64_t p = new_obj("org/eclipse/swt/graphics/Point");
  jc_swt_point_init(p, width, height);
  return p;
}
void jc_swt_widget_set_tooltip(int64_t o, int64_t t) {
  swt_widget *w = widget_state(o); if (w) w->tooltip = t;
}
int64_t jc_swt_widget_get_tooltip(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->tooltip : 0;
}
void jc_swt_widget_redraw(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || w->disposed) return;
  if (w->paint.n == 0) return;
  int64_t evt = make_event(o, 9);
  jc_swt_widget_notify_listeners(o, 9, evt);
}
void jc_swt_widget_redraw_area(int64_t o, int32_t x, int32_t y, int32_t w, int32_t h, int32_t all) {
  (void)x; (void)y; (void)w; (void)h; (void)all;
  jc_swt_widget_redraw(o);
}
void jc_swt_widget_set_focus(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  swt_display *d = display_state(w->display);
  if (d) d->focus_control = o;
}
int32_t jc_swt_widget_is_focus(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w) return 0;
  swt_display *d = display_state(w->display);
  return d && d->focus_control == o;
}
int64_t jc_swt_widget_get_client_area(int64_t o) {
  swt_widget *w = widget_state(o);
  int64_t r = new_obj("org/eclipse/swt/graphics/Rectangle");
  jc_swt_rect_init(r, 0, 0, w ? w->w : 0, w ? w->h : 0);
  return r;
}
int64_t jc_swt_widget_get_data(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->data_obj : 0;
}
void jc_swt_widget_set_data(int64_t o, int64_t v) {
  swt_widget *w = widget_state(o); if (w) w->data_obj = v;
}
void jc_swt_widget_set_data_key(int64_t o, int64_t key, int64_t val) {
  swt_widget *w = widget_state(o);
  if (!w || !key) return;
  for (int32_t i = 0; i < w->data_keys.n; i++) {
    if (jc_str_equals(w->data_keys.items[i], key)) {
      w->data_vals.items[i] = val;
      return;
    }
  }
  vec_push(&w->data_keys, key);
  vec_push(&w->data_vals, val);
}
int64_t jc_swt_widget_get_data_key(int64_t o, int64_t key) {
  swt_widget *w = widget_state(o);
  if (!w || !key) return 0;
  for (int32_t i = 0; i < w->data_keys.n; i++) {
    if (jc_str_equals(w->data_keys.items[i], key)) return w->data_vals.items[i];
  }
  return 0;
}
int64_t jc_swt_widget_to_string(int64_t o) {
  jc_class *k = jc_class_of(o);
  return swt_str(k && k->name ? k->name : "Widget");
}
void jc_swt_widget_set_alignment(int64_t o, int32_t a) {
  swt_widget *w = widget_state(o); if (w) w->alignment = a;
}
int32_t jc_swt_widget_get_alignment(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->alignment : 0;
}
void jc_swt_widget_set_editable(int64_t o, int32_t e) {
  swt_widget *w = widget_state(o); if (w) w->editable = e != 0;
}
int32_t jc_swt_widget_get_editable(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->editable : 0;
}
void jc_swt_widget_set_selection(int64_t o, int32_t v) {
  swt_widget *w = widget_state(o); if (w) w->checked = v != 0;
}
int32_t jc_swt_widget_get_selection(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->checked : 0;
}
void jc_swt_widget_set_image(int64_t o, int64_t img) {
  swt_widget *w = widget_state(o); if (w) w->image = img;
}
int64_t jc_swt_widget_get_image(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->image : 0;
}
void jc_swt_widget_set_bg(int64_t o, int64_t c) {
  swt_widget *w = widget_state(o); if (w) w->color_bg = c;
}
int64_t jc_swt_widget_get_bg(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->color_bg : 0;
}
void jc_swt_widget_set_fg(int64_t o, int64_t c) {
  swt_widget *w = widget_state(o); if (w) w->color_fg = c;
}
int64_t jc_swt_widget_get_fg(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->color_fg : 0;
}
void jc_swt_widget_set_font(int64_t o, int64_t f) {
  swt_widget *w = widget_state(o); if (w) w->font = f;
}
int64_t jc_swt_widget_get_font(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->font : 0;
}
void jc_swt_widget_set_fullscreen(int64_t o, int32_t v) {
  swt_widget *w = widget_state(o); if (w) w->fullscreen = v != 0;
}
int32_t jc_swt_widget_get_fullscreen(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->fullscreen : 0;
}
void jc_swt_widget_set_minimized(int64_t o, int32_t v) {
  swt_widget *w = widget_state(o); if (w) w->minimized = v != 0;
}
int32_t jc_swt_widget_get_minimized(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->minimized : 0;
}
void jc_swt_widget_set_maximized(int64_t o, int32_t v) {
  swt_widget *w = widget_state(o); if (w) w->maximized = v != 0;
}
int32_t jc_swt_widget_get_maximized(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->maximized : 0;
}

/* ---------------------------------------------------------- event adders */

void jc_swt_widget_add_listener(int64_t o, int32_t kind, int64_t listener) {
  swt_widget *w = widget_state(o);
  if (!w || !listener) return;
  vec_push(&w->listener_kind, kind);
  vec_push(&w->listener_obj, listener);
}
void jc_swt_widget_remove_listener(int64_t o, int32_t kind, int64_t listener) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  for (int32_t i = 0; i < w->listener_obj.n; i++) {
    if (w->listener_kind.items[i] == kind && w->listener_obj.items[i] == listener) {
      for (int32_t j = i + 1; j < w->listener_obj.n; j++) {
        w->listener_kind.items[j - 1] = w->listener_kind.items[j];
        w->listener_obj.items[j - 1] = w->listener_obj.items[j];
      }
      w->listener_obj.n--;
      w->listener_kind.n--;
      return;
    }
  }
}
void jc_swt_widget_remove_listener_obj(int64_t o, int64_t listener) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  vec_remove(&w->selection, listener);
  vec_remove(&w->paint, listener);
  vec_remove(&w->dispose, listener);
  vec_remove(&w->key, listener);
  vec_remove(&w->mouse, listener);
  vec_remove(&w->focus, listener);
  vec_remove(&w->control, listener);
  vec_remove(&w->modify, listener);
  vec_remove(&w->verify, listener);
  vec_remove(&w->shell, listener);
}
void jc_swt_widget_add_selection_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->selection, l);
}
void jc_swt_widget_add_paint_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->paint, l);
}
void jc_swt_widget_add_dispose_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->dispose, l);
}
void jc_swt_widget_add_key_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->key, l);
}
void jc_swt_widget_add_mouse_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->mouse, l);
}
void jc_swt_widget_add_focus_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->focus, l);
}
void jc_swt_widget_add_control_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->control, l);
}
void jc_swt_widget_add_modify_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->modify, l);
}
void jc_swt_widget_add_verify_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->verify, l);
}
void jc_swt_shell_add_listener(int64_t o, int64_t l) {
  swt_widget *w = widget_state(o); if (w && l) vec_push(&w->shell, l);
}

/* ------------------------------------------------------------ notify */

void jc_swt_widget_notify_listeners(int64_t o, int32_t type, int64_t evt) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  int created = 0;
  if (!evt) { evt = make_event(o, type); created = 1; }
  int is_sub = class_is(evt, "org/eclipse/swt/events/TypedEvent");
  if (!is_sub) {
    set_ref(evt, 8, w->display);
    set_ref(evt, 24, o);
    set_i32(evt, 32, type);
    if (created) set_i32(evt, 144, 1);
  }
  /* Generic Listener listeners matching this event type. */
  for (int32_t i = 0; i < w->listener_obj.n; i++) {
    if (w->listener_kind.items[i] != type) continue;
    call_iface(w->listener_obj.items[i], "org/eclipse/swt/widgets/Listener", "handleEvent",
               "(Lorg/eclipse/swt/widgets/Event;)V", evt);
  }
  if (type == 13 || type == 14) { /* Selection / DefaultSelection */
    if (w->selection.n > 0) {
      int64_t se = make_typed_event("org/eclipse/swt/events/SelectionEvent", o, type, evt);
      set_i32(se, 80, get_i32(evt, 72));   /* detail */
      set_i32(se, 88, get_i32(evt, 104));  /* stateMask */
      set_ref(se, 96, get_ref(evt, 136));  /* text */
      set_i32(se, 104, get_i32(evt, 144)); /* doit */
      const char *m = type == 13 ? "widgetSelected" : "widgetDefaultSelected";
      invoke_event_vec(&w->selection, "org/eclipse/swt/events/SelectionListener", m,
                       "(Lorg/eclipse/swt/events/SelectionEvent;)V", se);
    }
  } else if (type == 9) { /* Paint */
    if (w->paint.n > 0) {
      int64_t pe = make_typed_event("org/eclipse/swt/events/PaintEvent", o, type, evt);
      set_ref(pe, 80, get_ref(evt, 160));
      set_i32(pe, 88, get_i32(evt, 168));
      invoke_event_vec(&w->paint, "org/eclipse/swt/events/PaintListener", "paintControl",
                       "(Lorg/eclipse/swt/events/PaintEvent;)V", pe);
    }
  } else if (type == 31 || type == 32) { /* KeyDown / KeyUp */
    if (w->key.n > 0) {
      int64_t ke = make_typed_event("org/eclipse/swt/events/KeyEvent", o, type, evt);
      set_i32(ke, 48, get_i32(evt, 88));
      set_i32(ke, 56, get_i32(evt, 96));
      set_i32(ke, 64, get_i32(evt, 104));
      set_i32(ke, 72, get_i32(evt, 144));
      const char *m = type == 31 ? "keyPressed" : "keyReleased";
      invoke_event_vec(&w->key, "org/eclipse/swt/events/KeyListener", m,
                       "(Lorg/eclipse/swt/events/KeyEvent;)V", ke);
    }
  } else if (type == 3 || type == 4 || type == 8) { /* Mouse down/up/double */
    if (w->mouse.n > 0) {
      int64_t me = make_typed_event("org/eclipse/swt/events/MouseEvent", o, type, evt);
      set_i32(me, 64, get_i32(evt, 80));
      set_i32(me, 72, get_i32(evt, 104));
      set_i32(me, 80, get_i32(evt, 168));
      const char *m = type == 3 ? "mouseDown" : (type == 4 ? "mouseUp" : "mouseDoubleClick");
      invoke_event_vec(&w->mouse, "org/eclipse/swt/events/MouseListener", m,
                       "(Lorg/eclipse/swt/events/MouseEvent;)V", me);
    }
  } else if (type == 15 || type == 16) { /* FocusIn / FocusOut */
    if (w->focus.n > 0) {
      int64_t fe = make_typed_event("org/eclipse/swt/events/FocusEvent", o, type, evt);
      const char *m = type == 15 ? "focusGained" : "focusLost";
      invoke_event_vec(&w->focus, "org/eclipse/swt/events/FocusListener", m,
                       "(Lorg/eclipse/swt/events/FocusEvent;)V", fe);
    }
  } else if (type == 10 || type == 11) { /* Move / Resize */
    if (w->control.n > 0) {
      int64_t ce = make_typed_event("org/eclipse/swt/events/ControlEvent", o, type, evt);
      const char *m = type == 10 ? "controlMoved" : "controlResized";
      invoke_event_vec(&w->control, "org/eclipse/swt/events/ControlListener", m,
                       "(Lorg/eclipse/swt/events/ControlEvent;)V", ce);
    }
  } else if (type == 24) { /* Modify */
    if (w->modify.n > 0) {
      int64_t me = make_typed_event("org/eclipse/swt/events/ModifyEvent", o, type, evt);
      invoke_event_vec(&w->modify, "org/eclipse/swt/events/ModifyListener", "modifyText",
                       "(Lorg/eclipse/swt/events/ModifyEvent;)V", me);
    }
  } else if (type == 25) { /* Verify */
    if (w->verify.n > 0) {
      int64_t ve = make_typed_event("org/eclipse/swt/events/VerifyEvent", o, type, evt);
      set_i32(ve, 48, get_i32(evt, 112));
      set_i32(ve, 56, get_i32(evt, 120));
      set_ref(ve, 64, get_ref(evt, 136));
      set_i32(ve, 72, get_i32(evt, 144));
      set_i32(ve, 80, get_i32(evt, 72));
      invoke_event_vec(&w->verify, "org/eclipse/swt/events/VerifyListener", "verifyText",
                       "(Lorg/eclipse/swt/events/VerifyEvent;)V", ve);
    }
  } else if (w->shell.n > 0) {
    int64_t she = make_typed_event("org/eclipse/swt/events/ShellEvent", o, type, evt);
    set_i32(she, 48, get_i32(evt, 144));
    const char *m = NULL;
    if (type == 21) m = "shellClosed";
    else if (type == 26) m = "shellActivated";
    else if (type == 27) m = "shellDeactivated";
    else if (type == 19) m = "shellIconified";
    else if (type == 20) m = "shellDeiconified";
    if (m) {
      invoke_event_vec(&w->shell, "org/eclipse/swt/events/ShellListener", m,
                       "(Lorg/eclipse/swt/events/ShellEvent;)V", she);
      set_i32(evt, 144, get_i32(she, 48));
    }
  }
}

/* --------------------------------------------------------------- shell */

void jc_swt_shell_open(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || w->disposed) swt_throw(1, "Widget is disposed");
  w->visible = 1;
  swt_display *d = display_state(w->display);
  if (d) d->active_shell = o;
  swt_native_shell_sync(o);
  if (w->paint.n > 0) jc_swt_widget_redraw(o);
  for (int32_t i = 0; i < w->children.n; i++) {
    swt_widget *c = widget_state(w->children.items[i]);
    if (c && c->paint.n > 0) jc_swt_widget_redraw(w->children.items[i]);
  }
}
void jc_swt_shell_close(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || w->disposed) return;
  int64_t evt = make_event(o, 21);
  jc_swt_widget_notify_listeners(o, 21, evt);
  if (get_i32(evt, 144)) jc_swt_widget_dispose(o);
}
void jc_swt_shell_force_active(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  swt_display *d = display_state(w->display);
  if (d) d->active_shell = o;
}
void jc_swt_shell_set_default_button(int64_t o, int64_t b) {
  swt_widget *w = widget_state(o); if (w) w->default_button = b;
}
int64_t jc_swt_shell_get_default_button(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->default_button : 0;
}
void jc_swt_shell_set_menu_bar(int64_t o, int64_t m) {
  swt_widget *w = widget_state(o); if (w) w->menu_bar = m;
}
int64_t jc_swt_shell_get_menu_bar(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->menu_bar : 0;
}

/* ---------------------------------------------------------------- text */

static void text_fire_modify(int64_t o, swt_widget *w) {
  if (w->modify.n == 0) return;
  int64_t evt = new_obj("org/eclipse/swt/events/ModifyEvent");
  set_ref(evt, 8, o); set_ref(evt, 16, w->display); set_ref(evt, 24, o);
  invoke_event_vec(&w->modify, "org/eclipse/swt/events/ModifyListener", "modifyText",
                   "(Lorg/eclipse/swt/events/ModifyEvent;)V", evt);
}
static int32_t clamp_sel(int64_t o, int32_t i) {
  int32_t len = text_len(o);
  if (i < 0) return 0;
  if (i > len) return len;
  return i;
}
void jc_swt_text_set_selection(int64_t o, int32_t start, int32_t end) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  start = clamp_sel(o, start);
  end = clamp_sel(o, end);
  if (start > end) { int32_t t = start; start = end; end = t; }
  w->sel_start = start; w->sel_end = end;
}
void jc_swt_text_set_selection_one(int64_t o, int32_t pos) {
  int32_t p = clamp_sel(o, pos);
  jc_swt_text_set_selection(o, p, p);
}
int32_t jc_swt_text_get_selection(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->sel_start : 0;
}
int32_t jc_swt_text_get_selection_count(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->sel_end - w->sel_start : 0;
}
int64_t jc_swt_text_get_selection_text(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || !w->text) return swt_str("");
  return jc_str_substring(w->text, w->sel_start, w->sel_end);
}
void jc_swt_text_select_all(int64_t o) {
  swt_widget *w = widget_state(o);
  if (w) { w->sel_start = 0; w->sel_end = text_len(o); }
}
void jc_swt_text_clear_selection(int64_t o) {
  swt_widget *w = widget_state(o);
  if (w) w->sel_end = w->sel_start;
}
void jc_swt_text_append(int64_t o, int64_t s) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  if (!w->text) w->text = swt_str("");
  if (s) w->text = jc_str_concat(w->text, s);
  text_fire_modify(o, w);
}
void jc_swt_text_insert(int64_t o, int64_t s) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  if (!w->text) w->text = swt_str("");
  if (!s) return;
  int32_t len = text_len(o);
  int32_t pos = w->sel_start;
  if (pos < 0) pos = 0;
  if (pos > len) pos = len;
  int64_t before = jc_str_substring(w->text, 0, pos);
  int64_t after = jc_str_substring(w->text, pos, len);
  w->text = jc_str_concat(jc_str_concat(before, s), after);
  text_fire_modify(o, w);
}
int32_t jc_swt_text_line_count(int64_t o) {
  swt_widget *w = widget_state(o);
  if (!w || !w->text) return 1;
  jc_string *s = (jc_string *)(intptr_t)w->text;
  int32_t n = 1;
  for (int32_t i = 0; i < s->length; i++) if (s->chars[i] == '\n') n++;
  return n;
}

/* ---------------------------------------------------------------- list */

void jc_swt_list_add(int64_t o, int64_t s) {
  swt_widget *w = widget_state(o); if (w) vec_push(&w->items, s ? s : swt_str(""));
}
void jc_swt_list_add_at(int64_t o, int64_t s, int32_t idx) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  if (idx < 0 || idx > w->items.n) idx = w->items.n;
  vec_push(&w->items, 0);
  for (int32_t i = w->items.n - 1; i > idx; i--) w->items.items[i] = w->items.items[i - 1];
  w->items.items[idx] = s ? s : swt_str("");
}
int64_t jc_swt_list_get_item(int64_t o, int32_t i) {
  swt_widget *w = widget_state(o);
  if (!w || i < 0 || i >= w->items.n) swt_throw(1, "Index out of bounds");
  return w->items.items[i];
}
void jc_swt_list_set_item(int64_t o, int32_t i, int64_t s) {
  swt_widget *w = widget_state(o);
  if (!w || i < 0 || i >= w->items.n) swt_throw(1, "Index out of bounds");
  w->items.items[i] = s ? s : swt_str("");
}
int32_t jc_swt_list_get_item_count(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->items.n : 0;
}
int64_t jc_swt_list_get_items(int64_t o) {
  swt_widget *w = widget_state(o);
  int32_t n = w ? w->items.n : 0;
  int64_t arr = new_ref_array("[Ljava/lang/String;", n);
  for (int32_t i = 0; i < n; i++) ref_array_set(arr, i, w->items.items[i]);
  return arr;
}
int32_t jc_swt_list_get_selection_index(int64_t o) {
  swt_widget *w = widget_state(o); return w ? w->sel_start : -1;
}
void jc_swt_list_set_selection(int64_t o, int32_t i) {
  swt_widget *w = widget_state(o);
  if (!w) return;
  if (i < -1 || i >= w->items.n) swt_throw(1, "Index out of bounds");
  w->sel_start = i;
}
void jc_swt_list_select(int64_t o, int32_t i) {
  swt_widget *w = widget_state(o);
  if (!w || i < 0 || i >= w->items.n) swt_throw(1, "Index out of bounds");
  w->sel_start = i;
}
void jc_swt_list_deselect_all(int64_t o) {
  swt_widget *w = widget_state(o); if (w) w->sel_start = -1;
}
void jc_swt_list_remove_all(int64_t o) {
  swt_widget *w = widget_state(o); if (w) w->items.n = 0;
}
void jc_swt_list_remove(int64_t o, int32_t i) {
  swt_widget *w = widget_state(o);
  if (!w || i < 0 || i >= w->items.n) swt_throw(1, "Index out of bounds");
  for (int32_t j = i + 1; j < w->items.n; j++) w->items.items[j - 1] = w->items.items[j];
  w->items.n--;
  if (w->sel_start == i) w->sel_start = -1;
}
