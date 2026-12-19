/* JavaFX compatibility runtime: portable headless scene graph, controls,
 * properties/bindings, geometry, events, Canvas 2D and WritableImage.
 * JavaFX is not part of the JDK, so this mirrors the portable SWT/OpenGL
 * approach: deterministic in-process behavior backed by the AWT pixel
 * buffers and platform font rasterizer. */
#include "jc.h"
#include "jc_gui.h"
#include "jc_font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Shared AWT BufferedImage helpers (runtime/jc_awt.c). */
int64_t jc_awt_image_new(int32_t w, int32_t h, int32_t type);
int32_t jc_awt_image_width(int64_t o);
int32_t jc_awt_image_height(int64_t o);
uint32_t *jc_awt_image_pixels(int64_t o);

static int64_t S(const char *s) {
  return s ? jc_string_from_utf8(s, (int32_t)strlen(s)) : 0;
}
static char *U(int64_t s) {
  if (s == 0) return NULL;
  jc_string *str = (jc_string *)(intptr_t)s;
  char *out = (char *)GC_MALLOC((size_t)str->length * 3 + 1);
  size_t n = 0;
  for (int32_t i = 0; i < str->length; i++) {
    uint32_t c = str->chars[i];
    if (c < 0x80) out[n++] = (char)c;
    else if (c < 0x800) { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
    else { out[n++] = (char)(0xE0 | (c >> 12)); out[n++] = (char)(0x80 | ((c >> 6) & 0x3F)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
  return out;
}
static double bits_d(int64_t b) { double d; memcpy(&d, &b, 8); return d; }
static int64_t d_bits(double d) { int64_t b; memcpy(&b, &d, 8); return b; }
static void throw_cls(const char *cls, const char *msg) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) k = jc_class_for_name("java/lang/RuntimeException");
  jc_throw_class(k, msg ? msg : "");
}
static int64_t new_obj(const char *name) {
  jc_class *k = jc_class_for_name(name);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_alloc(k);
}
static void *state_at(int64_t o, int off, size_t sz) {
  if (o == 0) jc_throw_null();
  void **slot = (void **)((char *)(intptr_t)o + off);
  if (*slot == NULL) {
    void *p = GC_MALLOC(sz);
    memset(p, 0, sz);
    *slot = p;
  }
  return *slot;
}
static void *state8(int64_t o, size_t sz) { return state_at(o, 8, sz); }
static int64_t new_array_ref(const char *cls, int32_t n) {
  jc_class *k = jc_class_for_name(cls);
  if (!k) return 0;
  return (int64_t)(intptr_t)jc_newarray(k, n, 8);
}
static int32_t arr_len(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static int64_t arr_get(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return 0;
  return *(int64_t *)(ar->data + (size_t)i * (size_t)ar->elem_size);
}
static void arr_set(int64_t a, int32_t i, int64_t v) {
  if (!a) return;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return;
  *(int64_t *)(ar->data + (size_t)i * (size_t)ar->elem_size) = v;
}
static int32_t arr_len_i32(int64_t a) { return a ? ((jc_array *)(intptr_t)a)->length : 0; }
static double arr_get_d(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return 0;
  if (ar->elem_size == 8) return *(double *)(ar->data + (size_t)i * 8);
  if (ar->elem_size == 4) { float f; memcpy(&f, ar->data + (size_t)i * 4, 4); return f; }
  return 0;
}
static int class_is_name(int64_t o, const char *name) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  return k && k->name && strcmp(k->name, name) == 0;
}
static int class_name_is(int64_t o, const char *name) { return class_is_name(o, name); }
static const char *cls_name(int64_t o) {
  if (!o) return "";
  jc_class *k = jc_class_of(o);
  return (k && k->name) ? k->name : "";
}
static int64_t box_int(int32_t v) { return jc_box(jc_class_for_name("java/lang/Integer"), v); }
static int64_t box_long(int64_t v) { return jc_box(jc_class_for_name("java/lang/Long"), v); }
static int64_t box_bool(int32_t v) { return jc_box(jc_class_for_name("java/lang/Boolean"), v); }
static int64_t box_double(double v) { int64_t b = d_bits(v); return jc_box(jc_class_for_name("java/lang/Double"), b); }

static int64_t fx_new_list(void) {
  int64_t o = new_obj("javafx/collections/impl/ObservableListWrapper");
  if (!o) o = new_obj("java/util/ArrayList");
  if (o) jc_list_init(o);
  return o;
}
static int64_t fx_new_map(void) {
  int64_t o = new_obj("javafx/collections/impl/ObservableMapWrapper");
  if (!o) o = new_obj("java/util/HashMap");
  if (o) jc_map_init(o);
  return o;
}
static int64_t fx_new_set(void) {
  int64_t o = new_obj("javafx/collections/impl/ObservableSetWrapper");
  if (!o) o = new_obj("java/util/HashSet");
  if (o) jc_hashset_init(o);
  return o;
}
static void fx_list_add(int64_t l, int64_t v) {
  if (!l) return;
  jc_list_add(l, v);
}
static int64_t fx_list_get(int64_t l, int32_t i) {
  if (!l) return 0;
  int32_t n = jc_list_size(l);
  if (i < 0 || i >= n) return 0;
  return jc_list_get(l, i);
}
static void fx_list_add_all_arr(int64_t l, int64_t a) {
  if (!l || !a) return;
  int32_t n = arr_len(a);
  for (int32_t i = 0; i < n; i++) jc_list_add(l, arr_get(a, i));
}
static int64_t fx_list_with_arr(int64_t a) {
  int64_t l = fx_new_list();
  fx_list_add_all_arr(l, a);
  return l;
}

/* -------------------------------------------------------- static objects */
enum { FX_STATIC_COLOR = 0, FX_STATIC_ENUM = 1, FX_STATIC_EVENT = 2 };
typedef struct fx_static_spec {
  int kind;
  const char *cls;
  const char *name;
  uint32_t argb;
} fx_static_spec;

static const fx_static_spec g_fx_static[] = {
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "BLACK", 0xff000000},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "WHITE", 0xffffffff},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "RED", 0xffff0000},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "GREEN", 0xff008000},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "BLUE", 0xff0000ff},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "YELLOW", 0xffffff00},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "CYAN", 0xff00ffff},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "MAGENTA", 0xffff00ff},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "GRAY", 0xff808080},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "DARKGRAY", 0xffa9a9a9},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "LIGHTGRAY", 0xffc0c0c0},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "ORANGE", 0xffffa500},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "PINK", 0xffffc0cb},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "TRANSPARENT", 0x00000000},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "PURPLE", 0xff800080},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "BROWN", 0xffa52a2a},
  {FX_STATIC_COLOR, "javafx/scene/paint/Color", "GOLD", 0xffffd700},
  {FX_STATIC_ENUM, "javafx/animation/Animation$Status", "STOPPED", 0},
  {FX_STATIC_ENUM, "javafx/animation/Animation$Status", "PAUSED", 0},
  {FX_STATIC_ENUM, "javafx/animation/Animation$Status", "RUNNING", 0},
  {FX_STATIC_ENUM, "javafx/geometry/HPos", "LEFT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/HPos", "CENTER", 0},
  {FX_STATIC_ENUM, "javafx/geometry/HPos", "RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Orientation", "HORIZONTAL", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Orientation", "VERTICAL", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "TOP_LEFT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "TOP_CENTER", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "TOP_RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "CENTER_LEFT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "CENTER", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "CENTER_RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "BOTTOM_LEFT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "BOTTOM_CENTER", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "BOTTOM_RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "BASELINE_LEFT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "BASELINE_CENTER", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Pos", "BASELINE_RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Side", "TOP", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Side", "RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Side", "BOTTOM", 0},
  {FX_STATIC_ENUM, "javafx/geometry/Side", "LEFT", 0},
  {FX_STATIC_ENUM, "javafx/geometry/VPos", "TOP", 0},
  {FX_STATIC_ENUM, "javafx/geometry/VPos", "CENTER", 0},
  {FX_STATIC_ENUM, "javafx/geometry/VPos", "BASELINE", 0},
  {FX_STATIC_ENUM, "javafx/geometry/VPos", "BOTTOM", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/Alert$AlertType", "NONE", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/Alert$AlertType", "INFORMATION", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/Alert$AlertType", "WARNING", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/Alert$AlertType", "CONFIRMATION", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/Alert$AlertType", "ERROR", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "TOP", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "CENTER", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "BOTTOM", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "LEFT", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "GRAPHIC_ONLY", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/ContentDisplay", "TEXT_ONLY", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/OverrunStyle", "ELLIPSIS", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/OverrunStyle", "WORD_ELLIPSIS", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/OverrunStyle", "CENTER_ELLIPSIS", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/OverrunStyle", "LEADING_ELLIPSIS", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/OverrunStyle", "CENTER_WORD_ELLIPSIS", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/OverrunStyle", "CLIP", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/SelectionMode", "SINGLE", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/SelectionMode", "MULTIPLE", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/TabPane$TabClosingPolicy", "UNAVAILABLE", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/TabPane$TabClosingPolicy", "SELECTED_TAB", 0},
  {FX_STATIC_ENUM, "javafx/scene/control/TabPane$TabClosingPolicy", "ALL_TABS", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/MouseButton", "NONE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/MouseButton", "PRIMARY", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/MouseButton", "MIDDLE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/MouseButton", "SECONDARY", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/TransferMode", "COPY", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/TransferMode", "MOVE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/TransferMode", "LINK", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/TransferMode", "COPY_OR_MOVE", 0},
  {FX_STATIC_ENUM, "javafx/scene/layout/Priority", "ALWAYS", 0},
  {FX_STATIC_ENUM, "javafx/scene/layout/Priority", "SOMETIMES", 0},
  {FX_STATIC_ENUM, "javafx/scene/layout/Priority", "NEVER", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontPosture", "REGULAR", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontPosture", "ITALIC", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "THIN", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "EXTRA_LIGHT", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "LIGHT", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "NORMAL", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "MEDIUM", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "SEMI_BOLD", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "BOLD", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "EXTRA_BOLD", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/FontWeight", "BLACK", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/TextAlignment", "LEFT", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/TextAlignment", "CENTER", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/TextAlignment", "RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/scene/text/TextAlignment", "JUSTIFY", 0},
  {FX_STATIC_ENUM, "javafx/stage/Modality", "NONE", 0},
  {FX_STATIC_ENUM, "javafx/stage/Modality", "WINDOW_MODAL", 0},
  {FX_STATIC_ENUM, "javafx/stage/Modality", "APPLICATION_MODAL", 0},
  {FX_STATIC_ENUM, "javafx/stage/StageStyle", "DECORATED", 0},
  {FX_STATIC_ENUM, "javafx/stage/StageStyle", "UNDECORATED", 0},
  {FX_STATIC_ENUM, "javafx/stage/StageStyle", "TRANSPARENT", 0},
  {FX_STATIC_ENUM, "javafx/stage/StageStyle", "UTILITY", 0},
  {FX_STATIC_ENUM, "javafx/stage/StageStyle", "UNIFIED", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "ENTER", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "ESCAPE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "SPACE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "TAB", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "BACK_SPACE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DELETE", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "LEFT", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "RIGHT", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "UP", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DOWN", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "HOME", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "END", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "PAGE_UP", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "PAGE_DOWN", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "SHIFT", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "CONTROL", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "ALT", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "A", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "B", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "C", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "D", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "E", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "F", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "G", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "H", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "I", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "J", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "K", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "L", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "M", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "N", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "O", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "P", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "Q", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "R", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "S", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "T", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "U", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "V", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "W", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "X", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "Y", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "Z", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT0", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT1", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT2", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT3", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT4", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT5", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT6", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT7", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT8", 0},
  {FX_STATIC_ENUM, "javafx/scene/input/KeyCode", "DIGIT9", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "ACTION", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "KEY_PRESSED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "KEY_RELEASED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "KEY_TYPED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_CLICKED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_PRESSED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_RELEASED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_ENTERED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_EXITED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_MOVED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "MOUSE_DRAGGED", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "WINDOW_SHOWING", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "WINDOW_SHOWN", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "WINDOW_HIDING", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "WINDOW_HIDDEN", 0},
  {FX_STATIC_EVENT, "javafx/event/EventType", "WINDOW_CLOSE_REQUEST", 0},
};

static int64_t g_fx_static_cache[256];
static int32_t g_fx_static_init[256];

typedef struct fx_color {
  double r, g, b, a;
} fx_color;
typedef struct fx_prop fx_prop;
typedef struct fx_node fx_node;

static int64_t fx_make_color_d(double r, double g, double b, double a) {
  int64_t o = new_obj("javafx/scene/paint/Color");
  fx_color *c = (fx_color *)state8(o, sizeof(fx_color));
  c->r = r; c->g = g; c->b = b; c->a = a;
  return o;
}
static int64_t fx_make_color_argb(uint32_t argb) {
  return fx_make_color_d(((argb >> 16) & 255) / 255.0,
                         ((argb >> 8) & 255) / 255.0,
                         (argb & 255) / 255.0,
                         ((argb >> 24) & 255) / 255.0);
}
static fx_color *fx_color_of(int64_t o) {
  if (!o) return NULL;
  return (fx_color *)state8(o, sizeof(fx_color));
}
static uint32_t fx_color_argb(int64_t o) {
  fx_color *c = fx_color_of(o);
  if (!c) return 0xff000000u;
  uint32_t a = (uint32_t)lround(c->a * 255.0), r = (uint32_t)lround(c->r * 255.0);
  uint32_t g = (uint32_t)lround(c->g * 255.0), b = (uint32_t)lround(c->b * 255.0);
  return (a << 24) | (r << 16) | (g << 8) | b;
}
static uint32_t fx_paint_argb(int64_t paint) {
  if (!paint) return 0xff000000u;
  if (class_name_is(paint, "javafx/scene/paint/Color")) return fx_color_argb(paint);
  return 0xff000000u;
}

int64_t jc_fx_static_obj(int32_t idx) {
  if (idx < 0 || idx >= (int32_t)(sizeof(g_fx_static) / sizeof(g_fx_static[0]))) return 0;
  if (g_fx_static_cache[idx]) return g_fx_static_cache[idx];
  const fx_static_spec *sp = &g_fx_static[idx];
  int64_t o = 0;
  if (sp->kind == FX_STATIC_COLOR) {
    o = fx_make_color_argb(sp->argb);
  } else if (sp->kind == FX_STATIC_EVENT) {
    o = new_obj("javafx/event/EventType");
    if (o) {
      void **slot = (void **)((char *)(intptr_t)o + 8);
      *slot = (void *)S(sp->name);
    }
  } else {
    o = new_obj(sp->cls);
    if (o) {
      jc_enum *e = (jc_enum *)(intptr_t)o;
      e->name = (jc_string *)(intptr_t)S(sp->name);
      e->ordinal = 0;
    }
  }
  g_fx_static_cache[idx] = o;
  g_fx_static_init[idx] = 1;
  return o;
}
int64_t jc_fx_static_str(int32_t idx) {
  static const char *strs[] = {"System", "Dialog", "Regular", "13.0"};
  if (idx < 0 || idx >= (int32_t)(sizeof(strs) / sizeof(strs[0]))) return S("");
  return S(strs[idx]);
}

/* -------------------------------------------------------------- property */
struct fx_prop {
  int32_t magic;
  int32_t kind; /* 0 object 1 string 2 bool 3 int 4 double 5 long 6 float */
  int64_t value, old_value, bean, name;
  int64_t change_listeners, inval_listeners;
  int64_t bound_source;
  int64_t *deps;
  int32_t ndeps, capdeps, bound_bidir;
  int64_t owner;
  int32_t owner_op;
  int32_t firing;
};
#define FX_PROP_MAGIC 0x46585052

static fx_prop *fx_prop_of(int64_t o) {
  if (!o) jc_throw_null();
  fx_prop *p = (fx_prop *)state8(o, sizeof(fx_prop));
  if (p->magic != FX_PROP_MAGIC) {
    p->magic = FX_PROP_MAGIC;
    p->change_listeners = fx_new_list();
    p->inval_listeners = fx_new_list();
  }
  return p;
}
static int32_t fx_prop_equal(fx_prop *p, int64_t a, int64_t b) {
  if (p->kind == 1 || p->kind == 0) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    return jc_obj_equals(a, b);
  }
  return a == b;
}
static void fx_prop_set_raw(int64_t po, int64_t nv) {
  fx_prop *p = fx_prop_of(po);
  if (p->kind == 1 && nv == 0) nv = S("");
  p->value = nv;
}
static void fx_call_cb_void(int64_t target, const char *iface, const char *name,
                            const char *desc, const int64_t *args, int32_t nargs);
static void fx_node_apply_prop(int64_t owner, int32_t op, int64_t raw);

static void fx_prop_assign(int64_t po, int64_t nv, int32_t notify) {
  fx_prop *p = fx_prop_of(po);
  if (p->kind == 1 && nv == 0) nv = S("");
  if (p->kind == 4 || p->kind == 6) {
    if (nv == p->value) return;
  } else if (fx_prop_equal(p, nv, p->value) && p->firing) {
    return;
  }
  int64_t old = p->value;
  if (p->kind != 4 && p->kind != 6 && fx_prop_equal(p, old, nv)) return;
  p->old_value = old;
  p->value = nv;
  if (p->owner) fx_node_apply_prop(p->owner, p->owner_op, nv);
  if (!notify || p->firing) return;
  p->firing = 1;
  if (p->inval_listeners) {
    int32_t n = jc_list_size(p->inval_listeners);
    for (int32_t i = 0; i < n; i++) {
      int64_t l = jc_list_get(p->inval_listeners, i);
      fx_call_cb_void(l, "javafx/beans/InvalidationListener", "invalidated",
                      "(Ljavafx/beans/Observable;)V", &po, 1);
    }
  }
  if (p->change_listeners) {
    int32_t n = jc_list_size(p->change_listeners);
    if (p->kind == 2 || p->kind == 3) {
      int64_t av[3] = {po, box_int((int32_t)old), box_int((int32_t)nv)};
      for (int32_t i = 0; i < n; i++) {
        int64_t l = jc_list_get(p->change_listeners, i);
        fx_call_cb_void(l, "javafx/beans/value/ChangeListener", "changed",
                        "(Ljavafx/beans/value/ObservableValue;Ljava/lang/Object;Ljava/lang/Object;)V", av, 3);
      }
    } else if (p->kind == 4 || p->kind == 6) {
      int64_t av[3] = {po, box_double(bits_d(old)), box_double(bits_d(nv))};
      for (int32_t i = 0; i < n; i++) {
        int64_t l = jc_list_get(p->change_listeners, i);
        fx_call_cb_void(l, "javafx/beans/value/ChangeListener", "changed",
                        "(Ljavafx/beans/value/ObservableValue;Ljava/lang/Object;Ljava/lang/Object;)V", av, 3);
      }
    } else {
      int64_t av[3] = {po, old, nv};
      for (int32_t i = 0; i < n; i++) {
        int64_t l = jc_list_get(p->change_listeners, i);
        fx_call_cb_void(l, "javafx/beans/value/ChangeListener", "changed",
                        "(Ljavafx/beans/value/ObservableValue;Ljava/lang/Object;Ljava/lang/Object;)V", av, 3);
      }
    }
  }
  for (int32_t i = 0; i < p->ndeps; i++) {
    int64_t dep = p->deps[i];
    if (!dep) continue;
    fx_prop *dp = fx_prop_of(dep);
    if (dp->firing) continue;
    dp->firing = 0;
    fx_prop_assign(dep, nv, 1);
  }
  p->firing = 0;
}

static void fx_prop_add_dep(fx_prop *p, int64_t dep) {
  if (!dep) return;
  for (int32_t i = 0; i < p->ndeps; i++) if (p->deps[i] == dep) return;
  if (p->ndeps == p->capdeps) {
    int32_t cap = p->capdeps ? p->capdeps * 2 : 4;
    int64_t *nd = (int64_t *)GC_MALLOC(sizeof(int64_t) * (size_t)cap);
    if (p->ndeps > 0) memcpy(nd, p->deps, sizeof(int64_t) * (size_t)p->ndeps);
    p->deps = nd; p->capdeps = cap;
  }
  p->deps[p->ndeps++] = dep;
}
static void fx_prop_remove_dep(fx_prop *p, int64_t dep) {
  for (int32_t i = 0; i < p->ndeps; i++) {
    if (p->deps[i] == dep) {
      for (int32_t j = i + 1; j < p->ndeps; j++) p->deps[j - 1] = p->deps[j];
      p->ndeps--;
      return;
    }
  }
}

void jc_fx_prop_init0(int64_t o, int32_t kind) {
  fx_prop *p = fx_prop_of(o);
  p->kind = kind;
  p->value = kind == 1 ? S("") : 0;
}
void jc_fx_prop_init_v(int64_t o, int64_t v, int32_t kind) {
  fx_prop *p = fx_prop_of(o);
  p->kind = kind;
  p->value = (kind == 1 && v == 0) ? S("") : v;
}
void jc_fx_prop_init_bn(int64_t o, int64_t bean, int64_t name, int32_t kind) {
  jc_fx_prop_init0(o, kind);
  fx_prop *p = fx_prop_of(o);
  p->bean = bean; p->name = name;
}
void jc_fx_prop_init_bnv(int64_t o, int64_t bean, int64_t name, int64_t v, int32_t kind) {
  jc_fx_prop_init_v(o, v, kind);
  fx_prop *p = fx_prop_of(o);
  p->bean = bean; p->name = name;
}
int64_t jc_fx_prop_get_o(int64_t o) { return fx_prop_of(o)->value; }
int32_t jc_fx_prop_get_i(int64_t o) { return (int32_t)fx_prop_of(o)->value; }
int64_t jc_fx_prop_get_l(int64_t o) { return fx_prop_of(o)->value; }
int64_t jc_fx_prop_get_d(int64_t o) {
  fx_prop *p = fx_prop_of(o);
  if (p->kind == 4 || p->kind == 6) return p->value;
  if (p->kind == 3 || p->kind == 5) return d_bits((double)(int64_t)p->value);
  if (p->kind == 2) return d_bits((double)(int32_t)p->value);
  return d_bits((double)p->value);
}
int64_t jc_fx_prop_get_value(int64_t o) {
  fx_prop *p = fx_prop_of(o);
  switch (p->kind) {
    case 2: return box_bool((int32_t)p->value);
    case 3: return box_int((int32_t)p->value);
    case 4: return box_double(bits_d(p->value));
    case 5: return box_long(p->value);
    case 6: return box_double(bits_d(p->value));
    default: return p->value;
  }
}
void jc_fx_prop_set_o(int64_t o, int64_t v) { fx_prop_assign(o, v, 1); }
void jc_fx_prop_set_i(int64_t o, int32_t v) { fx_prop_assign(o, (int64_t)v, 1); }
void jc_fx_prop_set_l(int64_t o, int64_t v) { fx_prop_assign(o, v, 1); }
void jc_fx_prop_set_d(int64_t o, int64_t v) { fx_prop_assign(o, v, 1); }
void jc_fx_prop_set_value(int64_t o, int64_t v) {
  fx_prop *p = fx_prop_of(o);
  if (!v && p->kind != 0 && p->kind != 1) { fx_prop_assign(o, 0, 1); return; }
  if (p->kind == 2 || p->kind == 3 || p->kind == 5) {
    int64_t raw = (p->kind == 3 || p->kind == 2) ? (int64_t)(int32_t)jc_unbox(v) : jc_unbox(v);
    fx_prop_assign(o, raw, 1);
  } else if (p->kind == 4 || p->kind == 6) {
    double d = 0;
    if (class_name_is(v, "java/lang/Double")) d = bits_d(jc_unbox(v));
    else if (class_name_is(v, "java/lang/Float")) d = (double)(float)jc_unbox(v);
    else if (class_name_is(v, "java/lang/Integer")) d = (double)(int32_t)jc_unbox(v);
    fx_prop_assign(o, d_bits(d), 1);
  } else {
    fx_prop_assign(o, v, 1);
  }
}
void jc_fx_prop_bind(int64_t o, int64_t src) {
  fx_prop *p = fx_prop_of(o);
  if (p->bound_source) fx_prop_remove_dep(fx_prop_of(p->bound_source), o);
  p->bound_source = src;
  if (src) {
    fx_prop *sp = fx_prop_of(src);
    fx_prop_add_dep(sp, o);
    p->value = sp->value;
  }
}
void jc_fx_prop_unbind(int64_t o) {
  fx_prop *p = fx_prop_of(o);
  if (p->bound_source) fx_prop_remove_dep(fx_prop_of(p->bound_source), o);
  p->bound_source = 0;
}
int32_t jc_fx_prop_is_bound(int64_t o) { return fx_prop_of(o)->bound_source != 0; }
void jc_fx_prop_bind_bidir(int64_t o, int64_t other) {
  if (!other) return;
  fx_prop_add_dep(fx_prop_of(o), other);
  fx_prop_add_dep(fx_prop_of(other), o);
  fx_prop_of(o)->bound_bidir = 1;
  fx_prop_of(other)->bound_bidir = 1;
}
void jc_fx_prop_unbind_bidir(int64_t o, int64_t other) {
  if (!other) return;
  fx_prop_remove_dep(fx_prop_of(o), other);
  fx_prop_remove_dep(fx_prop_of(other), o);
}
void jc_fx_prop_add_change(int64_t o, int64_t l) {
  if (!l) return;
  fx_prop *p = fx_prop_of(o);
  if (!p->change_listeners) p->change_listeners = fx_new_list();
  jc_list_add(p->change_listeners, l);
}
void jc_fx_prop_remove_change(int64_t o, int64_t l) {
  if (!l) return;
  fx_prop *p = fx_prop_of(o);
  if (p->change_listeners) jc_list_remove_obj(p->change_listeners, l);
}
void jc_fx_prop_add_inval(int64_t o, int64_t l) {
  if (!l) return;
  fx_prop *p = fx_prop_of(o);
  if (!p->inval_listeners) p->inval_listeners = fx_new_list();
  jc_list_add(p->inval_listeners, l);
}
void jc_fx_prop_remove_inval(int64_t o, int64_t l) {
  if (!l) return;
  fx_prop *p = fx_prop_of(o);
  if (p->inval_listeners) jc_list_remove_obj(p->inval_listeners, l);
}
int64_t jc_fx_prop_get_bean(int64_t o) { return fx_prop_of(o)->bean; }
int64_t jc_fx_prop_get_name(int64_t o) { return fx_prop_of(o)->name; }
int64_t jc_fx_prop_to_string(int64_t o) {
  fx_prop *p = fx_prop_of(o);
  char buf[64];
  snprintf(buf, sizeof buf, "Property[%s]", p->name ? U(p->name) : "");
  return S(buf);
}

/* --------------------------------------------------------------- geometry */
typedef struct fx_insets { double top, right, bottom, left; } fx_insets;
typedef struct fx_point { double x, y; } fx_point;
typedef struct fx_dim { double w, h; } fx_dim;
typedef struct fx_rect { double minx, miny, w, h, minz, depth; } fx_rect;

void jc_fx_insets_init0(int64_t o) { fx_insets *v = (fx_insets *)state8(o, sizeof(*v)); memset(v, 0, sizeof(*v)); }
void jc_fx_insets_init1(int64_t o, int64_t d) {
  fx_insets *v = (fx_insets *)state8(o, sizeof(*v));
  v->top = v->right = v->bottom = v->left = bits_d(d);
}
void jc_fx_insets_init4(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d) {
  fx_insets *v = (fx_insets *)state8(o, sizeof(*v));
  v->top = bits_d(a); v->right = bits_d(b); v->bottom = bits_d(c); v->left = bits_d(d);
}
int64_t jc_fx_insets_get(int64_t o, int32_t which) {
  fx_insets *v = (fx_insets *)state8(o, sizeof(*v));
  double r = which == 1 ? v->top : which == 2 ? v->right : which == 3 ? v->bottom : v->left;
  return d_bits(r);
}
void jc_fx_insets_set(int64_t o, int64_t val, int32_t which) {
  fx_insets *v = (fx_insets *)state8(o, sizeof(*v));
  double r = bits_d(val);
  if (which == 1) v->top = r; else if (which == 2) v->right = r;
  else if (which == 3) v->bottom = r; else v->left = r;
}
int32_t jc_fx_insets_equals(int64_t o, int64_t other) {
  if (!other || !class_name_is(other, "javafx/geometry/Insets")) return 0;
  fx_insets *a = (fx_insets *)state8(o, sizeof(*a));
  fx_insets *b = (fx_insets *)state8(other, sizeof(*b));
  return a->top == b->top && a->right == b->right && a->bottom == b->bottom && a->left == b->left;
}
int64_t jc_fx_insets_to_string(int64_t o) {
  fx_insets *v = (fx_insets *)state8(o, sizeof(*v));
  char buf[160];
  snprintf(buf, sizeof buf, "Insets [top=%.1f, right=%.1f, bottom=%.1f, left=%.1f]", v->top, v->right, v->bottom, v->left);
  return S(buf);
}
void jc_fx_point_init(int64_t o, int64_t x, int64_t y) {
  fx_point *p = (fx_point *)state8(o, sizeof(*p));
  p->x = bits_d(x); p->y = bits_d(y);
}
int64_t jc_fx_point_get(int64_t o, int32_t which) {
  fx_point *p = (fx_point *)state8(o, sizeof(*p));
  return d_bits(which == 1 ? p->x : p->y);
}
int64_t jc_fx_point_distance(int64_t o, int64_t x, int64_t y) {
  fx_point *p = (fx_point *)state8(o, sizeof(*p));
  double dx = p->x - bits_d(x), dy = p->y - bits_d(y);
  return d_bits(sqrt(dx * dx + dy * dy));
}
int64_t jc_fx_point_distance_p(int64_t o, int64_t other) {
  fx_point *a = (fx_point *)state8(o, sizeof(*a));
  fx_point *b = (fx_point *)state8(other, sizeof(*b));
  double dx = a->x - b->x, dy = a->y - b->y;
  return d_bits(sqrt(dx * dx + dy * dy));
}
int64_t jc_fx_point_op(int64_t o, int64_t x, int64_t y) {
  fx_point *p = (fx_point *)state8(o, sizeof(*p));
  int64_t r = new_obj("javafx/geometry/Point2D");
  fx_point *q = (fx_point *)state8(r, sizeof(*q));
  q->x = p->x + bits_d(x); q->y = p->y + bits_d(y);
  return r;
}
int64_t jc_fx_point_sub(int64_t o, int64_t x, int64_t y) {
  fx_point *p = (fx_point *)state8(o, sizeof(*p));
  int64_t r = new_obj("javafx/geometry/Point2D");
  fx_point *q = (fx_point *)state8(r, sizeof(*q));
  q->x = p->x - bits_d(x); q->y = p->y - bits_d(y);
  return r;
}
int64_t jc_fx_point_to_string(int64_t o) {
  fx_point *p = (fx_point *)state8(o, sizeof(*p));
  char buf[120]; snprintf(buf, sizeof buf, "Point2D [x=%.1f, y=%.1f]", p->x, p->y);
  return S(buf);
}
void jc_fx_dim_init(int64_t o, int64_t w, int64_t h) {
  fx_dim *d = (fx_dim *)state8(o, sizeof(*d)); d->w = bits_d(w); d->h = bits_d(h);
}
int64_t jc_fx_dim_get(int64_t o, int32_t which) {
  fx_dim *d = (fx_dim *)state8(o, sizeof(*d)); return d_bits(which == 1 ? d->w : d->h);
}
void jc_fx_rect_init(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r));
  r->minx = bits_d(x); r->miny = bits_d(y); r->w = bits_d(w); r->h = bits_d(h); r->minz = 0; r->depth = 0;
}
void jc_fx_rect_init_wh(int64_t o, int64_t w, int64_t h) { jc_fx_rect_init(o, 0, 0, w, h); }
void jc_fx_rect_init3d(int64_t o, int64_t x, int64_t y, int64_t z, int64_t w, int64_t h, int64_t d) {
  jc_fx_rect_init(o, x, y, w, h);
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r));
  r->minz = bits_d(z); r->depth = bits_d(d);
}
int64_t jc_fx_rect_get(int64_t o, int32_t which) {
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r));
  double v = 0;
  switch (which) {
    case 1: v = r->minx; break; case 2: v = r->miny; break;
    case 3: v = r->w; break; case 4: v = r->h; break;
    case 5: v = r->minx + r->w; break; case 6: v = r->miny + r->h; break;
    case 7: v = r->minz; break; case 8: v = r->minz + r->depth; break;
    case 9: v = r->depth; break;
  }
  return d_bits(v);
}
int32_t jc_fx_rect_empty(int64_t o) {
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r)); return r->w <= 0 || r->h <= 0;
}
int32_t jc_fx_rect_contains(int64_t o, int64_t x, int64_t y) {
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r));
  double px = bits_d(x), py = bits_d(y);
  return px >= r->minx && py >= r->miny && px < r->minx + r->w && py < r->miny + r->h;
}
int32_t jc_fx_rect_contains_p(int64_t o, int64_t p) {
  fx_point *pt = (fx_point *)state8(p, sizeof(*pt));
  return jc_fx_rect_contains(o, d_bits(pt->x), d_bits(pt->y));
}
int32_t jc_fx_rect_intersects(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r));
  double ox = bits_d(x), oy = bits_d(y), ow = bits_d(w), oh = bits_d(h);
  return !(ox >= r->minx + r->w || ox + ow <= r->minx || oy >= r->miny + r->h || oy + oh <= r->miny);
}
int64_t jc_fx_rect_to_string(int64_t o) {
  fx_rect *r = (fx_rect *)state8(o, sizeof(*r));
  char buf[160]; snprintf(buf, sizeof buf, "Rectangle2D [x=%.1f, y=%.1f, width=%.1f, height=%.1f]", r->minx, r->miny, r->w, r->h);
  return S(buf);
}

/* ------------------------------------------------------------ color/font */
void jc_fx_color_init3(int64_t o, int64_t r, int64_t g, int64_t b) {
  fx_color *c = fx_color_of(o); c->r = bits_d(r); c->g = bits_d(g); c->b = bits_d(b); c->a = 1;
}
void jc_fx_color_init4(int64_t o, int64_t r, int64_t g, int64_t b, int64_t a) {
  fx_color *c = fx_color_of(o); c->r = bits_d(r); c->g = bits_d(g); c->b = bits_d(b); c->a = bits_d(a);
}
int64_t jc_fx_color_get_d(int64_t o, int32_t which) {
  fx_color *c = fx_color_of(o);
  double v = which == 1 ? c->r : which == 2 ? c->g : which == 3 ? c->b : c->a;
  return d_bits(v);
}
int64_t jc_fx_color_rgb(int32_t r, int32_t g, int32_t b) {
  return fx_make_color_d(r / 255.0, g / 255.0, b / 255.0, 1.0);
}
int64_t jc_fx_color_rgbd(int32_t r, int32_t g, int32_t b, int64_t a) {
  return fx_make_color_d(r / 255.0, g / 255.0, b / 255.0, bits_d(a));
}
int64_t jc_fx_color_rgba_i(int32_t r, int32_t g, int32_t b, int32_t a) {
  return fx_make_color_d(r / 255.0, g / 255.0, b / 255.0, a / 255.0);
}
int64_t jc_fx_color_rgba_d(int32_t r, int32_t g, int32_t b, int64_t a) {
  return fx_make_color_d(r / 255.0, g / 255.0, b / 255.0, bits_d(a));
}
static int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
int64_t jc_fx_color_web(int64_t str) {
  char *s = U(str);
  if (!s) return fx_make_color_d(0, 0, 0, 1);
  const char *p = s;
  if (*p == '#') p++;
  size_t n = strlen(p);
  unsigned v = 0;
  for (size_t i = 0; i < n; i++) { int h = hexval(p[i]); if (h < 0) break; v = (v << 4) | (unsigned)h; }
  if (n == 6) return fx_make_color_d(((v >> 16) & 255) / 255.0, ((v >> 8) & 255) / 255.0, (v & 255) / 255.0, 1.0);
  if (n == 8) return fx_make_color_d(((v >> 16) & 255) / 255.0, ((v >> 8) & 255) / 255.0, (v & 255) / 255.0, ((v >> 24) & 255) / 255.0);
  if (n == 3) return fx_make_color_d(((v >> 8) & 15) / 15.0, ((v >> 4) & 15) / 15.0, (v & 15) / 15.0, 1.0);
  if (strcmp(s, "red") == 0) return jc_fx_color_rgb(255, 0, 0);
  if (strcmp(s, "green") == 0) return jc_fx_color_rgb(0, 128, 0);
  if (strcmp(s, "blue") == 0) return jc_fx_color_rgb(0, 0, 255);
  if (strcmp(s, "white") == 0) return jc_fx_color_rgb(255, 255, 255);
  if (strcmp(s, "black") == 0) return jc_fx_color_rgb(0, 0, 0);
  if (strcmp(s, "yellow") == 0) return jc_fx_color_rgb(255, 255, 0);
  if (strcmp(s, "cyan") == 0) return jc_fx_color_rgb(0, 255, 255);
  if (strcmp(s, "magenta") == 0) return jc_fx_color_rgb(255, 0, 255);
  if (strcmp(s, "gray") == 0 || strcmp(s, "grey") == 0) return jc_fx_color_rgb(128, 128, 128);
  if (strcmp(s, "orange") == 0) return jc_fx_color_rgb(255, 165, 0);
  return fx_make_color_d(0, 0, 0, 1);
}
int64_t jc_fx_color_color3(int64_t r, int64_t g, int64_t b) {
  return fx_make_color_d(bits_d(r), bits_d(g), bits_d(b), 1);
}
int64_t jc_fx_color_color4(int64_t r, int64_t g, int64_t b, int64_t a) {
  return fx_make_color_d(bits_d(r), bits_d(g), bits_d(b), bits_d(a));
}
int64_t jc_fx_color_gray(int64_t d) {
  double v = bits_d(d); return fx_make_color_d(v, v, v, 1);
}
static void fx_hsb_to_rgb(double h, double s, double v, double *r, double *g, double *b) {
  if (s <= 0) { *r = *g = *b = v; return; }
  h = h - floor(h);
  double hh = h * 6.0;
  int i = (int)floor(hh);
  double f = hh - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  switch (i % 6) {
    case 0: *r=v; *g=t; *b=p; break; case 1: *r=q; *g=v; *b=p; break;
    case 2: *r=p; *g=v; *b=t; break; case 3: *r=p; *g=q; *b=v; break;
    case 4: *r=t; *g=p; *b=v; break; default: *r=v; *g=p; *b=q; break;
  }
}
int64_t jc_fx_color_hsb(int64_t h, int64_t s, int64_t b) {
  double r, g, bl; fx_hsb_to_rgb(bits_d(h), bits_d(s), bits_d(b), &r, &g, &bl);
  return fx_make_color_d(r, g, bl, 1);
}
int64_t jc_fx_color_derive(int64_t o, int64_t h, int64_t s, int64_t b, int64_t a) {
  fx_color *c = fx_color_of(o);
  double r, g, bl; fx_hsb_to_rgb(bits_d(h), bits_d(s), bits_d(b), &r, &g, &bl);
  double op = bits_d(a) * c->a;
  return fx_make_color_d(r, g, bl, op);
}
int64_t jc_fx_color_brighter(int64_t o) {
  fx_color *c = fx_color_of(o);
  double f = 1.0 / 0.7;
  return fx_make_color_d(fmin(1, c->r*f), fmin(1, c->g*f), fmin(1, c->b*f), c->a);
}
int64_t jc_fx_color_darker(int64_t o) {
  fx_color *c = fx_color_of(o);
  return fx_make_color_d(c->r*0.7, c->g*0.7, c->b*0.7, c->a);
}
int64_t jc_fx_color_interpolate(int64_t o, int64_t other, int64_t t) {
  fx_color *a = fx_color_of(o), *b = fx_color_of(other);
  double f = bits_d(t);
  return fx_make_color_d(a->r + (b->r-a->r)*f, a->g + (b->g-a->g)*f, a->b + (b->b-a->b)*f, a->a + (b->a-a->a)*f);
}
int32_t jc_fx_color_equals(int64_t a, int64_t b) {
  if (!b || !class_name_is(b, "javafx/scene/paint/Color")) return 0;
  fx_color *x = fx_color_of(a), *y = fx_color_of(b);
  return x->r == y->r && x->g == y->g && x->b == y->b && x->a == y->a;
}
int32_t jc_fx_color_hash(int64_t o) { return (int32_t)fx_color_argb(o); }
int64_t jc_fx_color_to_string(int64_t o) {
  fx_color *c = fx_color_of(o); char buf[160];
  snprintf(buf, sizeof buf, "Color [red=%.2f, green=%.2f, blue=%.2f, opacity=%.2f]", c->r, c->g, c->b, c->a);
  return S(buf);
}
int32_t jc_fx_obj_equals(int64_t a, int64_t b) { return jc_obj_equals(a, b); }
int32_t jc_fx_obj_hash(int64_t o) { return (int32_t)((uint64_t)o >> 4); }

/* ------------------------------------------------------------------- font */
typedef struct fx_font { int64_t family; double size; int32_t style; } fx_font;
static fx_font *fx_font_of(int64_t o) {
  if (!o) return NULL;
  return (fx_font *)state8(o, sizeof(fx_font));
}
static int64_t fx_font_new(int64_t family, double size, int32_t style) {
  int64_t o = new_obj("javafx/scene/text/Font");
  fx_font *f = fx_font_of(o);
  f->family = family ? family : S("Dialog");
  f->size = size > 0 ? size : 13.0;
  f->style = style;
  return o;
}
void jc_fx_font_init(int64_t o, int64_t family, int64_t size) {
  fx_font *f = fx_font_of(o);
  f->family = family ? family : S("Dialog");
  f->size = bits_d(size);
  f->style = 0;
}
void jc_fx_font_init_wp(int64_t o, int64_t family, int64_t weight, int64_t posture, int64_t size) {
  (void)weight; (void)posture;
  jc_fx_font_init(o, family, size);
}
int64_t jc_fx_font_font1(int64_t family, int64_t size) {
  return fx_font_new(family ? family : S("Dialog"), bits_d(size), 0);
}
int64_t jc_fx_font_font2(int64_t family, int64_t style, int64_t size) {
  int32_t st = 0;
  if (style && strstr(U(style), "Bold")) st |= 1;
  if (style && strstr(U(style), "Italic")) st |= 2;
  return fx_font_new(family ? family : S("Dialog"), bits_d(size), st);
}
int64_t jc_fx_font_font_size(int64_t size) { return fx_font_new(S("System"), bits_d(size), 0); }
int64_t jc_fx_font_default(void) { return fx_font_new(S("System"), 13.0, 0); }
int64_t jc_fx_font_prop(int64_t o, int32_t which) {
  fx_font *f = fx_font_of(o);
  if (!f) return which == 1 ? S("System") : S("Regular");
  if (which == 1) return f->family;
  return S(f->style == 3 ? "Bold Italic" : f->style == 1 ? "Bold" : f->style == 2 ? "Italic" : "Regular");
}
int64_t jc_fx_font_size(int64_t o) {
  fx_font *f = fx_font_of(o); return d_bits(f ? f->size : 13.0);
}
int64_t jc_fx_font_to_string(int64_t o) {
  fx_font *f = fx_font_of(o); char buf[256];
  snprintf(buf, sizeof buf, "Font [family=%s, name=%s, size=%.1f, style=%s]",
           f && f->family ? U(f->family) : "System", f && f->family ? U(f->family) : "System",
           f ? f->size : 13.0, f && f->style ? "Bold" : "Regular");
  return S(buf);
}
int32_t jc_fx_font_equals(int64_t a, int64_t b) {
  if (!b || !class_name_is(b, "javafx/scene/text/Font")) return 0;
  fx_font *x = fx_font_of(a), *y = fx_font_of(b);
  return x && y && x->size == y->size && x->style == y->style && jc_str_equals(x->family, y->family);
}

/* -------------------------------------------------------------- node state */
typedef struct fx_gc {
  int64_t canvas;
  int64_t fill, stroke;
  double line_width, alpha, path_x, path_y;
  int32_t path_started;
} fx_gc;
static fx_gc *fx_gc_of(int64_t o) { return (fx_gc *)state8(o, sizeof(fx_gc)); }
struct fx_node {
  int32_t magic;
  int32_t visible, managed, disabled, focus_traversable, focused, mouse_transparent;
  int32_t preserve_ratio, smooth, wrap_text, editable, selected, closable;
  int32_t default_button, cancel_button, expanded, collapsible, show_tick_marks, snap_to_ticks;
  int32_t orientation, alignment, content_display, selected_index, pref_cols, pref_rows;
  double opacity, layout_x, layout_y, tx, ty, tz, sx, sy, rotate;
  double pref_w, pref_h, min_w, min_h, max_w, max_h;
  double x, y, w, h, radius, rx, ry, start_x, start_y, end_x, end_y, cx, cy;
  double arc_w, arc_h, stroke_w, spacing, hgap, vgap, fit_w, fit_h, wrap_len;
  double progress, min, max, value_d, block_inc, major_tick;
  int64_t parent, scene, children, text, id, style, style_class, user_data, props;
  int64_t fill, stroke, font, graphic, tooltip, image, selection_model, items, text_fill, toggle_group;
  int64_t selection, background, padding, content, cursor, clip, value_obj, prompt_text;
  int64_t orientation_obj, alignment_obj, content_display_obj;
  int64_t on_action, on_mouse_clicked, on_mouse_pressed, on_mouse_released;
  int64_t on_key_pressed, on_key_released, on_key_typed;
  int64_t on_mouse_entered, on_mouse_exited, on_mouse_moved, on_mouse_dragged;
  int64_t on_drag_detected, on_drag_over, on_drag_dropped, on_scroll;
  int64_t on_shown, on_hidden, on_close_request, on_selection_changed, on_finished;
  int64_t text_prop, value_prop, selected_prop, progress_prop, opacity_prop;
  int64_t visible_prop, disable_prop, width_prop, height_prop, x_prop, y_prop, prefw_prop, prefh_prop;
  int64_t graphics_context, offscreen;
  int64_t top, bottom, left, right;
  void *handlers;
  int32_t nhandlers, caphandlers;
  int32_t kind;
};
#define FX_NODE_MAGIC 0x46584E44

typedef struct fx_handler_pair { int64_t type, handler; } fx_handler_pair;

static fx_node *fx_node_of(int64_t o) {
  if (!o) jc_throw_null();
  fx_node *n = (fx_node *)state8(o, sizeof(fx_node));
  if (n->magic != FX_NODE_MAGIC) {
    memset(n, 0, sizeof(*n));
    n->magic = FX_NODE_MAGIC;
    n->visible = 1; n->managed = 1; n->opacity = 1;
    n->sx = 1; n->sy = 1;
    n->focus_traversable = 1;
    n->min = 0; n->max = 100; n->stroke_w = 1;
  }
  return n;
}
static void fx_sync_text_prop(fx_node *n, int64_t text) {
  if (n && n->text_prop) {
    fx_prop *p = fx_prop_of(n->text_prop);
    p->value = text ? text : S("");
  }
}
static void fx_sync_bool_prop(fx_node *n, int64_t prop, int32_t v) {
  if (n && prop) fx_prop_of(prop)->value = (int64_t)v;
}
static void fx_sync_d_prop(int64_t prop, double v) {
  if (prop) fx_prop_of(prop)->value = d_bits(v);
}
static int32_t fx_is_toggle_like(int64_t o) {
  const char *c = cls_name(o);
  return strstr(c, "CheckBox") || strstr(c, "ToggleButton") || strstr(c, "RadioButton");
}

void jc_fx_init0(int64_t o) {
  (void)fx_node_of(o);
}
static void fx_set_defaults(int64_t o) {
  fx_node *n = fx_node_of(o);
  const char *c = cls_name(o);
  if (strstr(c, "Rectangle") || strstr(c, "Circle") || strstr(c, "Ellipse") || strstr(c, "Line") || strstr(c, "Polygon") || strstr(c, "Polyline") || strstr(c, "Path") || strstr(c, "Text")) {
    n->fill = fx_make_color_argb(0xff000000);
  }
  if (strstr(c, "Label") || strstr(c, "Button") || strstr(c, "TextField") || strstr(c, "TextArea") || strstr(c, "CheckBox") || strstr(c, "Radio") || strstr(c, "ComboBox") || strstr(c, "ChoiceBox") || strstr(c, "ListView") || strstr(c, "Tab") || strstr(c, "Menu") || strstr(c, "Tooltip") || strstr(c, "TitledPane") || strstr(c, "Hyperlink")) {
    if (!n->text) n->text = S("");
    if (!n->text_fill) n->text_fill = fx_make_color_argb(0xff000000);
  }
  if (!n->font) n->font = jc_fx_font_default();
}
void jc_fx_init_s(int64_t o, int64_t text) {
  fx_node *n = fx_node_of(o); n->text = text; fx_set_defaults(o);
  if (!n->text) n->text = S("");
  fx_sync_text_prop(n, n->text);
}
void jc_fx_init_so(int64_t o, int64_t text, int64_t arg) {
  fx_node *n = fx_node_of(o); n->text = text; fx_set_defaults(o);
  if (!n->text) n->text = S("");
  if (strstr(cls_name(o), "TitledPane") || strstr(cls_name(o), "ScrollPane")) n->content = arg;
  else if (strstr(cls_name(o), "Menu")) n->items = fx_new_list();
  else n->graphic = arg;
  fx_sync_text_prop(n, n->text);
}
void jc_fx_init_o(int64_t o, int64_t arg) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  if (strstr(cls_name(o), "ImageView")) n->image = arg;
  else if (strstr(cls_name(o), "ScrollPane")) n->content = arg;
  else n->graphic = arg;
}
void jc_fx_init_sii(int64_t o, int64_t text, int32_t a, int32_t b) {
  jc_fx_init_s(o, text); fx_node *n = fx_node_of(o); n->pref_rows = a; n->pref_cols = b;
}
void jc_fx_init_ii(int64_t o, int32_t a, int32_t b) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o); n->pref_rows = a; n->pref_cols = b;
}
void jc_fx_init_d(int64_t o, int64_t d) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  const char *c = cls_name(o);
  double v = bits_d(d);
  if (strstr(c, "Circle")) n->radius = v;
  else if (strstr(c, "Progress")) n->progress = v;
  else if (strstr(c, "HBox") || strstr(c, "VBox")) n->spacing = v;
  else n->pref_w = v;
}
void jc_fx_init_dd(int64_t o, int64_t a, int64_t b) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  const char *c = cls_name(o); double x = bits_d(a), y = bits_d(b);
  if (strstr(c, "Rectangle") || strstr(c, "Ellipse")) { n->w = x; n->h = y; }
  else if (strstr(c, "FlowPane")) { n->hgap = x; n->vgap = y; }
  else if (strstr(c, "Slider")) { n->min = x; n->max = y; n->value_d = x; }
  else if (strstr(c, "Canvas") || strstr(c, "ImageView")) { n->w = x; n->h = y; }
  else { n->w = x; n->h = y; }
}
void jc_fx_init_ddd(int64_t o, int64_t a, int64_t b, int64_t c) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  const char *cl = cls_name(o);
  double x = bits_d(a), y = bits_d(b), z = bits_d(c);
  if (strstr(cl, "Circle")) { n->cx = x; n->cy = y; n->radius = z; }
  else if (strstr(cl, "MoveTo") || strstr(cl, "LineTo")) { n->x = x; n->y = y; }
}
void jc_fx_init_dddd(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  const char *cl = cls_name(o);
  double x = bits_d(a), y = bits_d(b), w = bits_d(c), h = bits_d(d);
  if (strstr(cl, "Rectangle")) { n->x = x; n->y = y; n->w = w; n->h = h; }
  else if (strstr(cl, "Ellipse")) { n->cx = x; n->cy = y; n->rx = w; n->ry = h; }
  else if (strstr(cl, "Line")) { n->start_x = x; n->start_y = y; n->end_x = w; n->end_y = h; }
  else if (strstr(cl, "MoveTo") || strstr(cl, "LineTo")) { n->x = x; n->y = y; }
  else if (strstr(cl, "Rectangle")) { n->x=x; n->y=y; n->w=w; n->h=h; }
  else { n->x = x; n->y = y; n->w = w; n->h = h; }
}
void jc_fx_init_dds(int64_t o, int64_t x, int64_t y, int64_t s) {
  jc_fx_init_s(o, s); fx_node *n = fx_node_of(o); n->x = bits_d(x); n->y = bits_d(y);
}
void jc_fx_init_do(int64_t o, int64_t d, int64_t paint) {
  fx_node *n = fx_node_of(o); n->value_d = bits_d(d); n->fill = paint;
}
void jc_fx_init_odd(int64_t o, int64_t obj, int64_t a, int64_t b) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  const char *c = cls_name(o);
  if (strstr(c, "ImageView")) { n->image = obj; n->fit_w = bits_d(a); n->fit_h = bits_d(b); }
  else { n->orientation_obj = obj; n->hgap = bits_d(a); n->vgap = bits_d(b); }
}
void jc_fx_init_darr(int64_t o, int64_t arr) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  n->items = fx_new_list();
  int32_t len = arr_len(arr ? 0 : 0);
  (void)len;
  /* double[] array has elem_size 8 but jc_array length */
  if (arr) {
    jc_array *ar = (jc_array *)(intptr_t)arr;
    for (int32_t i = 0; i < ar->length; i++) jc_list_add(n->items, box_double(*(double *)(ar->data + (size_t)i * 8)));
  }
}
void jc_fx_init_nodes(int64_t o, int64_t arr) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o);
  const char *c = cls_name(o);
  if (strstr(c, "MenuBar")) { n->items = fx_new_list(); } else n->children = fx_new_list();
  int64_t l = strstr(c, "MenuBar") ? n->items : n->children;
  if (arr) {
    int32_t len = arr_len(arr);
    for (int32_t i = 0; i < len; i++) {
      int64_t ch = arr_get(arr, i);
      jc_list_add(l, ch);
      fx_node *cn = fx_node_of(ch);
      cn->parent = o;
    }
  }
}
void jc_fx_init_dnodes(int64_t o, int64_t spacing, int64_t arr) {
  jc_fx_init_nodes(o, arr);
  fx_node_of(o)->spacing = bits_d(spacing);
}
void jc_fx_init_items(int64_t o, int64_t items) {
  fx_node *n = fx_node_of(o); fx_set_defaults(o); n->items = items;
}
void jc_fx_init_dd6(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f) {
  (void)o; (void)a; (void)b; (void)c; (void)d; (void)e; (void)f;
}
void jc_fx_init_dd3o(int64_t o, int64_t a, int64_t b, int64_t c, int64_t arr) { (void)a;(void)b;(void)c;(void)arr; jc_fx_init0(o); }
void jc_fx_init_dd4o(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d, int64_t arr) { (void)a;(void)b;(void)c;(void)d;(void)arr; jc_fx_init0(o); }

/* ------------------------------------------------------ callbacks & events */
static void fx_call_cb_void(int64_t target, const char *iface, const char *name,
                            const char *desc, const int64_t *args, int32_t nargs) {
  if (!target) return;
  jc_class *ik = jc_class_for_name(iface);
  void *fn = NULL;
  if (ik) fn = jc_itab_lookup_opt(jc_class_of(target), ik, name, desc);
  if (!fn) fn = jc_reflect_method_fn(jc_class_of(target), name, desc);
  if (!fn) return;
  int64_t argv[8] = {0};
  argv[0] = target;
  for (int32_t i = 0; i < nargs && i < 7; i++) argv[i + 1] = args ? args[i] : 0;
  int64_t out = 0;
  if (jc_call_with_loader_caught(jc_class_of(target), fn, argv, nargs + 1, &out) != 0 && out != 0) jc_throw(out);
}
static int64_t fx_call_cb(int64_t target, const char *iface, const char *name,
                          const char *desc, const int64_t *args, int32_t nargs) {
  if (!target) return 0;
  jc_class *ik = jc_class_for_name(iface);
  void *fn = NULL;
  if (ik) fn = jc_itab_lookup_opt(jc_class_of(target), ik, name, desc);
  if (!fn) fn = jc_reflect_method_fn(jc_class_of(target), name, desc);
  if (!fn) return 0;
  int64_t argv[8] = {0};
  argv[0] = target;
  for (int32_t i = 0; i < nargs && i < 7; i++) argv[i + 1] = args ? args[i] : 0;
  int64_t out = 0;
  int rc = jc_call_with_loader_caught(jc_class_of(target), fn, argv, nargs + 1, &out);
  if (rc != 0) { if (out != 0) jc_throw(out); return 0; }
  return out;
}
static void fx_invoke_handler(int64_t h, int64_t ev) {
  if (!h) return;
  int64_t av[1] = {ev};
  fx_call_cb_void(h, "javafx/event/EventHandler", "handle", "(Ljavafx/event/Event;)V", av, 1);
}

typedef struct fx_event {
  int64_t source, target, event_type;
  int32_t consumed;
  double x, y;
  int32_t click_count, primary, shift, ctrl, alt;
  int64_t button, code, text;
} fx_event;
static fx_event *fx_event_of(int64_t o) { return (fx_event *)state8(o, sizeof(fx_event)); }
void jc_fx_event_type_init(int64_t o, int64_t name) {
  *(int64_t *)((char *)(intptr_t)o + 8) = name;
}
void jc_fx_event_type_init0(int64_t o) { *(int64_t *)((char *)(intptr_t)o + 8) = S(""); }
int64_t jc_fx_event_type_name(int64_t o) {
  int64_t n = *(int64_t *)((char *)(intptr_t)o + 8);
  return n ? n : S("");
}
void jc_fx_event_init0(int64_t o) {
  fx_event *e = fx_event_of(o);
  e->event_type = jc_fx_static_obj(155);
}
void jc_fx_event_init(int64_t o, int64_t type) {
  fx_event *e = fx_event_of(o); e->event_type = type;
}
void jc_fx_event_init2(int64_t o, int64_t source, int64_t target) {
  fx_event *e = fx_event_of(o); e->source = source; e->target = target; e->event_type = jc_fx_static_obj(155);
}
void jc_fx_event_init3(int64_t o, int64_t source, int64_t target, int64_t type) {
  fx_event *e = fx_event_of(o); e->source = source; e->target = target; e->event_type = type;
}
int64_t jc_fx_event_get_o(int64_t o, int32_t op) {
  fx_event *e = fx_event_of(o);
  if (op == 101 || op == 150) return e->source;
  if (op == 102 || op == 151) return e->target;
  if (op == 103 || op == 149) return e->event_type;
  if (op == 3) return e->button;
  if (op == 4) return e->code;
  if (op == 5) return e->text;
  return 0;
}
int32_t jc_fx_event_get_b(int64_t o, int32_t which) {
  fx_event *e = fx_event_of(o);
  if (which == 1) return e->consumed;
  if (which == 2) return e->primary;
  if (which == 3) return e->shift;
  if (which == 4) return e->ctrl;
  if (which == 5) return e->alt;
  return 0;
}
int32_t jc_fx_event_get_i(int64_t o, int32_t which) {
  fx_event *e = fx_event_of(o);
  return which == 1 ? e->click_count : 0;
}
int64_t jc_fx_event_get_d(int64_t o, int32_t which) {
  fx_event *e = fx_event_of(o);
  return d_bits(which == 1 ? e->x : e->y);
}
void jc_fx_event_set_b(int64_t o, int32_t v, int32_t which) {
  fx_event *e = fx_event_of(o);
  if (which == 1) e->consumed = v;
}
int64_t jc_fx_event_copy(int64_t o, int64_t source, int64_t target) {
  fx_event *e = fx_event_of(o);
  int64_t ne = new_obj("javafx/event/Event");
  fx_event *c = fx_event_of(ne);
  *c = *e; c->source = source; c->target = target;
  return ne;
}
int64_t jc_fx_event_to_string(int64_t o) {
  fx_event *e = fx_event_of(o);
  char buf[128]; snprintf(buf, sizeof buf, "Event[type=%s, consumed=%d]", e->event_type ? U(jc_fx_event_type_name(e->event_type)) : "", e->consumed);
  return S(buf);
}
static void fx_node_event_by_op(int64_t node, int32_t op, int64_t ev) {
  fx_node *n = fx_node_of(node);
  int64_t h = 0;
  switch (op) {
    case 125: h = n->on_action; break;
    case 126: h = n->on_mouse_clicked; break;
    case 127: h = n->on_mouse_pressed; break;
    case 128: h = n->on_mouse_released; break;
    case 129: h = n->on_key_pressed; break;
    case 130: h = n->on_key_released; break;
    case 131: h = n->on_shown; break;
    case 132: h = n->on_hidden; break;
    case 133: h = n->on_close_request; break;
    case 134: h = n->on_mouse_entered; break;
    case 135: h = n->on_mouse_exited; break;
    case 136: h = n->on_mouse_moved; break;
    case 137: h = n->on_mouse_dragged; break;
    case 138: h = n->on_key_typed; break;
    case 139: h = n->on_drag_detected; break;
    case 140: h = n->on_drag_over; break;
    case 141: h = n->on_drag_dropped; break;
    case 142: h = n->on_scroll; break;
    case 144: h = n->on_selection_changed; break;
    case 148: h = n->on_finished; break;
  }
  if (h) fx_invoke_handler(h, ev);
  if (n->handlers) {
    fx_handler_pair *hp = (fx_handler_pair *)n->handlers;
    for (int32_t i = 0; i < n->nhandlers; i++) {
      int64_t type = hp[i].type;
      if (!type) continue;
      int64_t et = ((fx_event *)state8(ev, sizeof(fx_event)))->event_type;
      if (type == et) fx_invoke_handler(hp[i].handler, ev);
    }
  }
}
static int64_t fx_make_action_event(int64_t node) {
  int64_t ev = new_obj("javafx/event/ActionEvent");
  if (ev) jc_fx_event_init2(ev, node, node);
  return ev;
}
void jc_fx_node_fire_action(int64_t o) {
  fx_node *n = fx_node_of(o);
  if (fx_is_toggle_like(o)) {
    n->selected = !n->selected;
    fx_sync_bool_prop(n, n->selected_prop, n->selected);
    if (n->selected && n->toggle_group) {
      fx_node *g = fx_node_of(n->toggle_group);
      int64_t toggles = g->items;
      if (toggles) {
        int32_t cnt = jc_list_size(toggles);
        for (int32_t i = 0; i < cnt; i++) {
          int64_t t = jc_list_get(toggles, i);
          if (t && t != o) {
            fx_node *tn = fx_node_of(t);
            tn->selected = 0;
            fx_sync_bool_prop(tn, tn->selected_prop, 0);
          }
        }
      }
    }
  }
  int64_t ev = fx_make_action_event(o);
  fx_node_event_by_op(o, 125, ev);
}
void jc_fx_node_fire_event(int64_t o, int64_t ev) {
  if (!ev) return;
  fx_event *e = fx_event_of(ev);
  if (class_name_is(ev, "javafx/event/ActionEvent")) { fx_node_event_by_op(o, 125, ev); return; }
  const char *c = class_name_is(ev, "javafx/scene/input/MouseEvent") ? "Mouse" :
                  class_name_is(ev, "javafx/scene/input/KeyEvent") ? "Key" : "";
  if (strcmp(c, "Mouse") == 0) {
    if (e->event_type == jc_fx_static_obj(159)) fx_node_event_by_op(o, 126, ev);
    else if (e->event_type == jc_fx_static_obj(160)) fx_node_event_by_op(o, 127, ev);
    else if (e->event_type == jc_fx_static_obj(161)) fx_node_event_by_op(o, 128, ev);
  } else if (strcmp(c, "Key") == 0) {
    if (e->event_type == jc_fx_static_obj(156)) fx_node_event_by_op(o, 129, ev);
    else if (e->event_type == jc_fx_static_obj(157)) fx_node_event_by_op(o, 130, ev);
  }
}
void jc_fx_node_add_event_handler(int64_t o, int64_t type, int64_t handler) {
  fx_node *n = fx_node_of(o);
  if (n->nhandlers == n->caphandlers) {
    int32_t cap = n->caphandlers ? n->caphandlers * 2 : 4;
    fx_handler_pair *nh = (fx_handler_pair *)GC_MALLOC(sizeof(fx_handler_pair) * (size_t)cap);
    if (n->handlers) memcpy(nh, n->handlers, sizeof(fx_handler_pair) * (size_t)n->nhandlers);
    n->handlers = nh; n->caphandlers = cap;
  }
  ((fx_handler_pair *)n->handlers)[n->nhandlers].type = type;
  ((fx_handler_pair *)n->handlers)[n->nhandlers].handler = handler;
  n->nhandlers++;
}
void jc_fx_node_remove_event_handler(int64_t o, int64_t type, int64_t handler) {
  fx_node *n = fx_node_of(o);
  if (!n->handlers) return;
  fx_handler_pair *hp = (fx_handler_pair *)n->handlers;
  for (int32_t i = 0; i < n->nhandlers; i++) {
    if (hp[i].type == type && hp[i].handler == handler) {
      for (int32_t j = i + 1; j < n->nhandlers; j++) hp[j - 1] = hp[j];
      n->nhandlers--;
      return;
    }
  }
}
void jc_fx_event_fire_static(int64_t target, int64_t ev) {
  if (target) jc_fx_node_fire_event(target, ev);
}

/* --------------------------------------------------------------- node API */
static int64_t fx_node_default_color(fx_node *n, int64_t color) {
  if (color) return color;
  return fx_make_color_argb(0xff000000);
}

int32_t jc_fx_node_get_b(int64_t o, int32_t op) {
  fx_node *n = fx_node_of(o);
  switch (op) {
    case 1: return n->visible; case 2: return n->managed; case 3: return n->disabled;
    case 4: return n->focus_traversable; case 5: return n->focused; case 6: return n->mouse_transparent;
    case 43: return n->preserve_ratio; case 44: return n->smooth; case 45: return n->wrap_text;
    case 46: return n->editable; case 47: return n->selected; case 62: return n->show_tick_marks;
    case 63: return n->snap_to_ticks; case 64: return n->expanded; case 65: return n->collapsible;
    case 66: return n->closable; case 67: return n->default_button; case 68: return n->cancel_button;
  }
  return 0;
}
void jc_fx_node_set_b(int64_t o, int32_t v, int32_t op) {
  fx_node *n = fx_node_of(o);
  switch (op) {
    case 1: n->visible = v; fx_sync_bool_prop(n, n->visible_prop, v); break;
    case 2: n->managed = v; break; case 3: n->disabled = v; fx_sync_bool_prop(n, n->disable_prop, v); break;
    case 4: n->focus_traversable = v; break; case 5: n->focused = v; break;
    case 6: n->mouse_transparent = v; break;
    case 43: n->preserve_ratio = v; break; case 44: n->smooth = v; break;
    case 45: n->wrap_text = v; break; case 46: n->editable = v; break;
    case 47:
      n->selected = v; fx_sync_bool_prop(n, n->selected_prop, v);
      if (v && n->toggle_group) {
        fx_node *g = fx_node_of(n->toggle_group);
        if (g->items) {
          int32_t cnt = jc_list_size(g->items);
          for (int32_t i = 0; i < cnt; i++) {
            int64_t t = jc_list_get(g->items, i);
            if (t && t != o) { fx_node *tn = fx_node_of(t); tn->selected = 0; fx_sync_bool_prop(tn, tn->selected_prop, 0); }
          }
        }
      }
      break;
    case 62: n->show_tick_marks = v; break; case 63: n->snap_to_ticks = v; break;
    case 64: n->expanded = v; break; case 65: n->collapsible = v; break;
    case 66: n->closable = v; break; case 67: n->default_button = v; break;
    case 68: n->cancel_button = v; break;
  }
}
int32_t jc_fx_node_get_i(int64_t o, int32_t op) {
  fx_node *n = fx_node_of(o);
  switch (op) {
    case 48: return n->selected_index; case 49: return n->pref_cols; case 50: return n->pref_rows;
    case 52: return n->orientation; case 53: return n->alignment; case 54: return n->content_display;
  }
  return 0;
}
void jc_fx_node_set_i(int64_t o, int32_t v, int32_t op) {
  fx_node *n = fx_node_of(o);
  switch (op) {
    case 48: n->selected_index = v; break; case 49: n->pref_cols = v; break;
    case 50: n->pref_rows = v; break; case 52: n->orientation = v; break;
    case 53: n->alignment = v; break; case 54: n->content_display = v; break;
  }
}
int64_t jc_fx_node_get_d(int64_t o, int32_t op) {
  fx_node *n = fx_node_of(o);
  double v = 0;
  switch (op) {
    case 7: v = n->opacity; break; case 8: v = n->layout_x; break; case 9: v = n->layout_y; break;
    case 10: v = n->tx; break; case 11: v = n->ty; break; case 12: v = n->tz; break;
    case 13: v = n->sx; break; case 14: v = n->sy; break; case 15: v = n->rotate; break;
    case 16: v = n->pref_w; break; case 17: v = n->pref_h; break;
    case 18: v = n->min_w; break; case 19: v = n->min_h; break;
    case 20: v = n->max_w; break; case 21: v = n->max_h; break;
    case 22: v = n->x; break; case 23: v = n->y; break;
    case 24: v = n->w; break; case 25: v = n->h; break;
    case 26: v = n->radius; break; case 27: v = n->rx; break; case 28: v = n->ry; break;
    case 29: v = n->start_x; break; case 30: v = n->start_y; break;
    case 31: v = n->end_x; break; case 32: v = n->end_y; break;
    case 33: v = n->cx; break; case 34: v = n->cy; break;
    case 35: v = n->arc_w; break; case 36: v = n->arc_h; break;
    case 37: v = n->stroke_w; break; case 38: v = n->spacing; break;
    case 39: v = n->hgap; break; case 40: v = n->vgap; break;
    case 41: v = n->fit_w; break; case 42: v = n->fit_h; break;
    case 51: v = n->wrap_len; break; case 55: v = n->progress; break;
    case 56: v = n->min; break; case 57: v = n->max; break;
    case 58: v = n->value_d; break; case 59: v = n->block_inc; break;
    case 61: v = n->major_tick; break;
  }
  return d_bits(v);
}
void jc_fx_node_set_d(int64_t o, int64_t raw, int32_t op) {
  fx_node *n = fx_node_of(o); double v = bits_d(raw);
  switch (op) {
    case 7: n->opacity = v; fx_sync_d_prop(n->opacity_prop, v); break;
    case 8: n->layout_x = v; break; case 9: n->layout_y = v; break;
    case 10: n->tx = v; break; case 11: n->ty = v; break; case 12: n->tz = v; break;
    case 13: n->sx = v; break; case 14: n->sy = v; break; case 15: n->rotate = v; break;
    case 16: n->pref_w = v; fx_sync_d_prop(n->prefw_prop, v); break;
    case 17: n->pref_h = v; fx_sync_d_prop(n->prefh_prop, v); break;
    case 18: n->min_w = v; break; case 19: n->min_h = v; break;
    case 20: n->max_w = v; break; case 21: n->max_h = v; break;
    case 22: n->x = v; fx_sync_d_prop(n->x_prop, v); break;
    case 23: n->y = v; fx_sync_d_prop(n->y_prop, v); break;
    case 24: n->w = v; fx_sync_d_prop(n->width_prop, v); break;
    case 25: n->h = v; fx_sync_d_prop(n->height_prop, v); break;
    case 26: n->radius = v; break; case 27: n->rx = v; break; case 28: n->ry = v; break;
    case 29: n->start_x = v; break; case 30: n->start_y = v; break;
    case 31: n->end_x = v; break; case 32: n->end_y = v; break;
    case 33: n->cx = v; break; case 34: n->cy = v; break;
    case 35: n->arc_w = v; break; case 36: n->arc_h = v; break;
    case 37: n->stroke_w = v; break; case 38: n->spacing = v; break;
    case 39: n->hgap = v; break; case 40: n->vgap = v; break;
    case 41: n->fit_w = v; break; case 42: n->fit_h = v; break;
    case 51: n->wrap_len = v; break; case 55: n->progress = v; fx_sync_d_prop(n->progress_prop, v); break;
    case 56: n->min = v; break; case 57: n->max = v; break;
    case 58: n->value_d = v; break; case 59: n->block_inc = v; break;
    case 61: n->major_tick = v; break;
  }
}
void jc_fx_node_set_dd(int64_t o, int64_t a, int64_t b) {
  fx_node *n = fx_node_of(o);
  n->pref_w = bits_d(a); n->pref_h = bits_d(b);
}
static int64_t fx_get_or_make_list(int64_t *slot) {
  if (!*slot) *slot = fx_new_list();
  return *slot;
}
static int64_t fx_get_or_make_map(int64_t *slot) {
  if (!*slot) *slot = fx_new_map();
  return *slot;
}
int64_t jc_fx_node_get_o(int64_t o, int32_t op) {
  fx_node *n = fx_node_of(o);
  switch (op) {
    case 101: return n->text ? n->text : S("");
    case 102: return n->prompt_text ? n->prompt_text : S("");
    case 103: return n->fill ? n->fill : fx_make_color_argb(0xff000000);
    case 104: return n->stroke ? n->stroke : fx_make_color_argb(0xff000000);
    case 105: if (!n->font) n->font = jc_fx_font_default(); return n->font;
    case 106: return n->graphic;
    case 107: return n->tooltip;
    case 108: return n->content;
    case 109: return n->image;
    case 110: return n->value_obj;
    case 111: return n->id ? n->id : S("");
    case 112: return n->style ? n->style : S("");
    case 113: return fx_get_or_make_list(&n->style_class);
    case 114: return fx_get_or_make_list(&n->children);
    case 115: return n->scene;
    case 116: return n->parent;
    case 117: return n->user_data;
    case 118: return n->background;
    case 119: return n->padding;
    case 120: return fx_get_or_make_list(&n->items);
    case 121:
      if (!n->selection_model) {
        int64_t sm = new_obj("javafx/scene/control/SingleSelectionModel");
        fx_node *s = fx_node_of(sm);
        s->parent = o;
        n->selection_model = sm;
      }
      return n->selection_model;
    case 122: return fx_get_or_make_list(&n->items);
    case 123:
      if (!n->graphics_context) {
        int64_t gc = new_obj("javafx/scene/canvas/GraphicsContext");
        fx_gc *g = fx_gc_of(gc);
        g->canvas = o;
        n->graphics_context = gc;
        if (!n->offscreen && n->w > 0 && n->h > 0) {
          n->offscreen = jc_awt_image_new((int32_t)n->w, (int32_t)n->h, 2);
        }
      }
      return n->graphics_context;
    case 124: return n->text; /* title stored in text for now */
    case 125: return n->on_action;
    case 126: return n->on_mouse_clicked;
    case 127: return n->on_mouse_pressed;
    case 128: return n->on_mouse_released;
    case 129: return n->on_key_pressed;
    case 130: return n->on_key_released;
    case 131: return n->on_shown;
    case 132: return n->on_hidden;
    case 133: return n->on_close_request;
    case 134: return n->on_mouse_entered;
    case 135: return n->on_mouse_exited;
    case 136: return n->on_mouse_moved;
    case 137: return n->on_mouse_dragged;
    case 138: return n->on_key_typed;
    case 139: return n->on_drag_detected;
    case 140: return n->on_drag_over;
    case 141: return n->on_drag_dropped;
    case 142: return n->on_scroll;
    case 143: return n->text_fill ? n->text_fill : fx_make_color_argb(0xff000000);
    case 144: return n->on_selection_changed;
    case 145: return n->toggle_group;
    case 146: return n->clip;
    case 147: return n->cursor;
    case 148: return n->on_finished;
    case 149: return n->orientation_obj;
    case 150: return n->selection; /* selection item */
    case 151: return 0;
    case 152: return 0;
    case 153: return 0;
    case 154: return n->fill;
    case 160: case 161: case 162: {
      int64_t b = new_obj("javafx/geometry/BoundingBox");
      double x = n->x + n->layout_x + (op == 161 ? n->tx : 0);
      double y = n->y + n->layout_y + (op == 161 ? n->ty : 0);
      jc_fx_rect_init(b, d_bits(x), d_bits(y), d_bits(n->w), d_bits(n->h));
      return b;
    }
    case 163: return fx_get_or_make_map(&n->props);
    case 164: return n->content;
    case 165: return n->top;
    case 166: return n->bottom;
    case 167: return n->left;
    case 168: return n->right;
    case 170: case 171: return fx_get_or_make_list(&n->items);
    case 173: return fx_get_or_make_list(&n->items);
  }
  return 0;
}
static void fx_node_apply_prop(int64_t owner, int32_t op, int64_t raw) {
  fx_node *n = fx_node_of(owner);
  switch (op) {
    case 1: n->text = raw ? raw : S(""); break;
    case 2: n->value_obj = raw; break;
    case 3: n->selected = (int32_t)raw; break;
    case 4: n->progress = bits_d(raw); break;
    case 5: n->opacity = bits_d(raw); break;
    case 6: n->visible = (int32_t)raw; break;
    case 7: n->disabled = (int32_t)raw; break;
    case 8: n->w = bits_d(raw); break;
    case 9: n->h = bits_d(raw); break;
    case 10: n->x = bits_d(raw); break;
    case 11: n->y = bits_d(raw); break;
    case 12: n->pref_w = bits_d(raw); break;
    case 13: n->pref_h = bits_d(raw); break;
  }
}
void jc_fx_node_set_o(int64_t o, int64_t v, int32_t op) {
  fx_node *n = fx_node_of(o);
  switch (op) {
    case 101: n->text = v ? v : S(""); fx_sync_text_prop(n, n->text); break;
    case 102: n->prompt_text = v; break;
    case 103: n->fill = v; break;
    case 104: n->stroke = v; break;
    case 105: n->font = v ? v : jc_fx_font_default(); break;
    case 106: n->graphic = v; break;
    case 107: n->tooltip = v; break;
    case 108: n->content = v; if (v) fx_node_of(v)->parent = o; break;
    case 109: n->image = v; break;
    case 110: n->value_obj = v; if (n->value_prop) fx_prop_of(n->value_prop)->value = v; break;
    case 111: n->id = v; break;
    case 112: n->style = v; break;
    case 113: n->style_class = v; break;
    case 114: n->children = v; break;
    case 115: n->scene = v; break;
    case 116: n->parent = v; break;
    case 117: n->user_data = v; break;
    case 118: n->background = v; break;
    case 119: n->padding = v; break;
    case 120: n->items = v; break;
    case 121: n->selection_model = v; break;
    case 122: n->items = v; break;
    case 124: n->text = v; break;
    case 125: n->on_action = v; break;
    case 126: n->on_mouse_clicked = v; break;
    case 127: n->on_mouse_pressed = v; break;
    case 128: n->on_mouse_released = v; break;
    case 129: n->on_key_pressed = v; break;
    case 130: n->on_key_released = v; break;
    case 131: n->on_shown = v; break;
    case 132: n->on_hidden = v; break;
    case 133: n->on_close_request = v; break;
    case 134: n->on_mouse_entered = v; break;
    case 135: n->on_mouse_exited = v; break;
    case 136: n->on_mouse_moved = v; break;
    case 137: n->on_mouse_dragged = v; break;
    case 138: n->on_key_typed = v; break;
    case 139: n->on_drag_detected = v; break;
    case 140: n->on_drag_over = v; break;
    case 141: n->on_drag_dropped = v; break;
    case 142: n->on_scroll = v; break;
    case 143: n->text_fill = v; break;
    case 144: n->on_selection_changed = v; break;
    case 145: n->toggle_group = v;
      if (v) {
        fx_node *g = fx_node_of(v);
        if (!g->items) g->items = fx_new_list();
        jc_list_add(g->items, o);
        if (n->selected) g->selection = o;
      }
      break;
    case 146: n->clip = v; break;
    case 147: n->cursor = v; break;
    case 148: n->on_finished = v; break;
    case 149: n->orientation_obj = v; break;
    case 150: n->selection = v; break;
    case 154: n->fill = v; break;
    case 164: n->content = v; break;
    case 165: n->top = v; break;
    case 166: n->bottom = v; break;
    case 167: n->left = v; break;
    case 168: n->right = v; break;
  }
}
int64_t jc_fx_node_get_prop(int64_t o, int32_t field) {
  fx_node *n = fx_node_of(o);
  int64_t *slot = NULL;
  int kind = 0;
  int64_t initial = 0;
  switch (field) {
    case 1: slot = &n->text_prop; kind = 1; initial = n->text ? n->text : S(""); break;
    case 2: slot = &n->value_prop; kind = 0; initial = n->value_obj; break;
    case 3: slot = &n->selected_prop; kind = 2; initial = n->selected; break;
    case 4: slot = &n->progress_prop; kind = 4; initial = d_bits(n->progress); break;
    case 5: slot = &n->opacity_prop; kind = 4; initial = d_bits(n->opacity); break;
    case 6: slot = &n->visible_prop; kind = 2; initial = n->visible; break;
    case 7: slot = &n->disable_prop; kind = 2; initial = n->disabled; break;
    case 8: slot = &n->width_prop; kind = 4; initial = d_bits(n->w); break;
    case 9: slot = &n->height_prop; kind = 4; initial = d_bits(n->h); break;
    case 10: slot = &n->x_prop; kind = 4; initial = d_bits(n->x); break;
    case 11: slot = &n->y_prop; kind = 4; initial = d_bits(n->y); break;
    case 12: slot = &n->prefw_prop; kind = 4; initial = d_bits(n->pref_w); break;
    case 13: slot = &n->prefh_prop; kind = 4; initial = d_bits(n->pref_h); break;
  }
  if (!slot) return 0;
  if (!*slot) {
    const char *cls = kind == 1 ? "javafx/beans/property/SimpleStringProperty" :
                      kind == 2 ? "javafx/beans/property/SimpleBooleanProperty" :
                      kind == 3 ? "javafx/beans/property/SimpleIntegerProperty" :
                      kind == 4 ? "javafx/beans/property/SimpleDoubleProperty" :
                                  "javafx/beans/property/SimpleObjectProperty";
    *slot = new_obj(cls);
    jc_fx_prop_init_v(*slot, initial, kind);
    fx_prop *p = fx_prop_of(*slot);
    p->owner = o; p->owner_op = field;
  }
  return *slot;
}
int64_t jc_fx_node_get_selection(int64_t o) {
  return jc_fx_node_get_o(o, 121);
}
void jc_fx_node_add_child(int64_t o, int64_t child) {
  fx_node *n = fx_node_of(o);
  int64_t l = fx_get_or_make_list(&n->children);
  jc_list_add(l, child);
  if (child) { fx_node *c = fx_node_of(child); c->parent = o; }
}
void jc_fx_node_add_child_grid(int64_t o, int64_t child, int32_t col, int32_t row) {
  jc_fx_node_add_child(o, child);
  fx_node *c = fx_node_of(child);
  c->layout_x = col * 80.0; c->layout_y = row * 32.0;
}
void jc_fx_node_add_child_gridspan(int64_t o, int64_t child, int32_t col, int32_t row, int32_t cs, int32_t rs) {
  (void)cs; (void)rs; jc_fx_node_add_child_grid(o, child, col, row);
}
void jc_fx_node_request_focus(int64_t o) {
  fx_node *n = fx_node_of(o); n->focused = 1;
  if (n->parent) { fx_node *p = fx_node_of(n->parent); p->focused = 0; }
}
void jc_fx_node_autosize(int64_t o) {
  fx_node *n = fx_node_of(o);
  const char *c = cls_name(o);
  if (n->pref_w > 0) n->w = n->pref_w;
  else if (strstr(c, "Button")) n->w = 80;
  else if (strstr(c, "Label")) n->w = n->text ? strlen(U(n->text)) * 7.0 + 8 : 20;
  else if (strstr(c, "TextField")) n->w = 120;
  else if (strstr(c, "TextArea")) n->w = 200;
  if (n->pref_h > 0) n->h = n->pref_h;
  else if (strstr(c, "Label") || strstr(c, "Button") || strstr(c, "TextField") || strstr(c, "CheckBox")) n->h = 24;
  else if (strstr(c, "TextArea")) n->h = 80;
  fx_sync_d_prop(n->width_prop, n->w); fx_sync_d_prop(n->height_prop, n->h);
}
void jc_fx_node_resize(int64_t o, int64_t w, int64_t h) {
  fx_node *n = fx_node_of(o); n->w = bits_d(w); n->h = bits_d(h);
  fx_sync_d_prop(n->width_prop, n->w); fx_sync_d_prop(n->height_prop, n->h);
}
void jc_fx_node_relocate(int64_t o, int64_t x, int64_t y) {
  fx_node *n = fx_node_of(o); n->x = bits_d(x); n->y = bits_d(y);
}
int64_t jc_fx_node_lookup(int64_t o, int64_t sel) {
  if (!o || !sel) return 0;
  char *s = U(sel);
  if (!s || !*s) return 0;
  if (s[0] == '#') {
    if (class_name_is(o, "javafx/scene/Scene")) {
      fx_node *n = fx_node_of(o); /* not node state for scene, handled below */
      (void)n;
    }
    fx_node *n = fx_node_of(o);
    if (n->id && strcmp(U(n->id), s + 1) == 0) return o;
  } else if (s[0] == '.') {
    fx_node *n = fx_node_of(o);
    if (n->style_class) {
      int32_t cnt = jc_list_size(n->style_class);
      for (int32_t i = 0; i < cnt; i++) {
        int64_t sc = jc_list_get(n->style_class, i);
        if (sc && strcmp(U(sc), s + 1) == 0) return o;
      }
    }
  } else if (strcmp(cls_name(o), s) == 0) {
    return o;
  }
  fx_node *n = fx_node_of(o);
  int64_t ch = n->children;
  if (ch) {
    int32_t cnt = jc_list_size(ch);
    for (int32_t i = 0; i < cnt; i++) {
      int64_t r = jc_fx_node_lookup(jc_list_get(ch, i), sel);
      if (r) return r;
    }
  }
  return 0;
}
void jc_fx_node_add_child_dummy(int64_t o, int64_t c);

/* ------------------------------------------------------------ text input */
static void fx_node_set_text_obj(int64_t o, int64_t s) { jc_fx_node_set_o(o, s, 101); }
void jc_fx_text_append(int64_t o, int64_t s) {
  fx_node *n = fx_node_of(o);
  const char *a = n->text ? U(n->text) : "";
  const char *b = s ? U(s) : "";
  char *buf = (char *)GC_MALLOC(strlen(a) + strlen(b) + 1);
  strcpy(buf, a); strcat(buf, b);
  fx_node_set_text_obj(o, S(buf));
}
void jc_fx_text_insert(int64_t o, int32_t pos, int64_t s) {
  fx_node *n = fx_node_of(o);
  const char *a = n->text ? U(n->text) : "";
  const char *b = s ? U(s) : "";
  size_t la = strlen(a), lb = strlen(b);
  if (pos < 0) pos = 0;
  if ((size_t)pos > la) pos = (int32_t)la;
  char *buf = (char *)GC_MALLOC(la + lb + 1);
  memcpy(buf, a, (size_t)pos);
  memcpy(buf + pos, b, lb);
  memcpy(buf + pos + lb, a + pos, la - (size_t)pos + 1);
  fx_node_set_text_obj(o, S(buf));
}
void jc_fx_text_delete(int64_t o, int32_t start, int32_t end) {
  fx_node *n = fx_node_of(o);
  const char *a = n->text ? U(n->text) : "";
  size_t la = strlen(a);
  if (start < 0) start = 0; if (end < start) end = start;
  if ((size_t)start > la) start = (int32_t)la;
  if ((size_t)end > la) end = (int32_t)la;
  char *buf = (char *)GC_MALLOC(la - (size_t)(end - start) + 1);
  memcpy(buf, a, (size_t)start);
  memcpy(buf + start, a + end, la - (size_t)end + 1);
  fx_node_set_text_obj(o, S(buf));
}
int32_t jc_fx_text_length(int64_t o) {
  fx_node *n = fx_node_of(o);
  if (!n->text) return 0;
  jc_string *st = (jc_string *)(intptr_t)n->text;
  return st->length;
}

/* -------------------------------------------------------------- selection */
typedef struct fx_sel { int64_t item; int32_t index; int64_t prop_item, prop_index; } fx_sel;
static fx_sel *fx_sel_of(int64_t o) { return (fx_sel *)state8(o, sizeof(fx_sel)); }
int64_t jc_fx_sel_get_item(int64_t o) { return fx_sel_of(o)->item; }
void jc_fx_sel_set_item(int64_t o, int64_t item) {
  fx_sel *s = fx_sel_of(o); s->item = item;
  fx_node *sm = fx_node_of(o);
  if (sm->parent) {
    fx_node *p = fx_node_of(sm->parent);
    p->value_obj = item; p->selection = item;
    if (p->items) {
      int32_t n = jc_list_size(p->items);
      for (int32_t i = 0; i < n; i++) if (jc_list_get(p->items, i) == item) { s->index = i; p->selected_index = i; break; }
    }
  }
  if (s->prop_item) fx_prop_assign(s->prop_item, item, 1);
  if (s->prop_index) fx_prop_assign(s->prop_index, s->index, 1);
}
int32_t jc_fx_sel_get_index(int64_t o) { return fx_sel_of(o)->index; }
void jc_fx_sel_set_index(int64_t o, int32_t idx) {
  fx_sel *s = fx_sel_of(o); s->index = idx;
  fx_node *sm = fx_node_of(o);
  if (sm->parent) {
    fx_node *p = fx_node_of(sm->parent);
    p->selected_index = idx;
    if (p->items && idx >= 0 && idx < jc_list_size(p->items)) {
      s->item = jc_list_get(p->items, idx);
      p->value_obj = s->item; p->selection = s->item;
    }
  }
  if (s->prop_index) fx_prop_assign(s->prop_index, idx, 1);
  if (s->prop_item) fx_prop_assign(s->prop_item, s->item, 1);
}
void jc_fx_sel_clear(int64_t o) {
  fx_sel *s = fx_sel_of(o); s->item = 0; s->index = -1;
}
int64_t jc_fx_sel_indices(int64_t o) {
  fx_sel *s = fx_sel_of(o);
  int64_t l = fx_new_list();
  if (s->index >= 0) jc_list_add(l, box_int(s->index));
  return l;
}
int64_t jc_fx_sel_prop(int64_t o, int32_t which) {
  fx_sel *s = fx_sel_of(o);
  int64_t *slot = which == 1 ? &s->prop_item : &s->prop_index;
  if (!*slot) {
    *slot = new_obj(which == 1 ? "javafx/beans/property/SimpleObjectProperty" : "javafx/beans/property/SimpleIntegerProperty");
    jc_fx_prop_init_v(*slot, which == 1 ? s->item : s->index, which == 1 ? 0 : 3);
  }
  return *slot;
}

/* --------------------------------------------------------------- Canvas GC */
static uint32_t *fx_canvas_pix(fx_node *c, int32_t *w, int32_t *h) {
  if (!c->offscreen) {
    int32_t cw = c->w > 0 ? (int32_t)c->w : 1;
    int32_t ch = c->h > 0 ? (int32_t)c->h : 1;
    c->offscreen = jc_awt_image_new(cw, ch, 2);
  }
  *w = jc_awt_image_width(c->offscreen);
  *h = jc_awt_image_height(c->offscreen);
  return jc_awt_image_pixels(c->offscreen);
}
static void fx_px_blend(uint32_t *pix, int32_t w, int32_t h, int32_t x, int32_t y, uint32_t argb, double alpha) {
  if (!pix || x < 0 || y < 0 || x >= w || y >= h) return;
  double sa = ((argb >> 24) & 255) / 255.0 * alpha;
  if (sa <= 0) return;
  uint32_t *dst = &pix[y * w + x];
  double da = ((*dst >> 24) & 255) / 255.0;
  double oa = sa + da * (1 - sa);
  if (oa <= 0) { *dst = 0; return; }
  int sr = (argb >> 16) & 255, sg = (argb >> 8) & 255, sb = argb & 255;
  int dr = (*dst >> 16) & 255, dg = (*dst >> 8) & 255, db = *dst & 255;
  int rr = (int)((sr * sa + dr * da * (1 - sa)) / oa);
  int rg = (int)((sg * sa + dg * da * (1 - sa)) / oa);
  int rb = (int)((sb * sa + db * da * (1 - sa)) / oa);
  *dst = ((uint32_t)(int)(oa * 255.0) << 24) | ((uint32_t)rr << 16) | ((uint32_t)rg << 8) | (uint32_t)rb;
}
static void fx_fill_rect_px(uint32_t *pix, int32_t W, int32_t H, double x, double y, double w, double h, uint32_t argb, double alpha) {
  int32_t x0 = (int32_t)floor(x), y0 = (int32_t)floor(y);
  int32_t x1 = (int32_t)ceil(x + w), y1 = (int32_t)ceil(y + h);
  for (int32_t yy = y0; yy < y1; yy++)
    for (int32_t xx = x0; xx < x1; xx++) fx_px_blend(pix, W, H, xx, yy, argb, alpha);
}
static void fx_stroke_rect_px(uint32_t *pix, int32_t W, int32_t H, double x, double y, double w, double h, uint32_t argb, double alpha, double lw) {
  if (lw <= 0) lw = 1;
  fx_fill_rect_px(pix, W, H, x, y, w, lw, argb, alpha);
  fx_fill_rect_px(pix, W, H, x, y + h - lw, w, lw, argb, alpha);
  fx_fill_rect_px(pix, W, H, x, y, lw, h, argb, alpha);
  fx_fill_rect_px(pix, W, H, x + w - lw, y, lw, h, argb, alpha);
}
static void fx_draw_line_px(uint32_t *pix, int32_t W, int32_t H, double x0d, double y0d, double x1d, double y1d, uint32_t argb, double alpha, double lw) {
  int32_t x0 = (int32_t)lround(x0d), y0 = (int32_t)lround(y0d);
  int32_t x1 = (int32_t)lround(x1d), y1 = (int32_t)lround(y1d);
  int32_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int32_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int32_t err = dx + dy;
  int32_t thick = lw > 1 ? (int32_t)lround(lw) : 1;
  for (;;) {
    for (int32_t ty = -thick / 2; ty <= thick / 2; ty++)
      for (int32_t tx = -thick / 2; tx <= thick / 2; tx++)
        fx_px_blend(pix, W, H, x0 + tx, y0 + ty, argb, alpha);
    if (x0 == x1 && y0 == y1) break;
    int32_t e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
static void fx_fill_oval_px(uint32_t *pix, int32_t W, int32_t H, double x, double y, double w, double h, uint32_t argb, double alpha) {
  if (w <= 0 || h <= 0) return;
  double cx = x + w / 2, cy = y + h / 2, rx = w / 2, ry = h / 2;
  for (int32_t yy = (int32_t)floor(y); yy <= (int32_t)ceil(y + h); yy++)
    for (int32_t xx = (int32_t)floor(x); xx <= (int32_t)ceil(x + w); xx++) {
      double dx = (xx + 0.5 - cx) / rx, dy = (yy + 0.5 - cy) / ry;
      if (dx * dx + dy * dy <= 1.0) fx_px_blend(pix, W, H, xx, yy, argb, alpha);
    }
}
static void fx_draw_text_px(uint32_t *pix, int32_t W, int32_t H, double x, double y,
                            int64_t text, uint32_t argb, double alpha, int64_t font, double scale) {
  if (!text) return;
  jc_string *st = (jc_string *)(intptr_t)text;
  fx_font *f = fx_font_of(font);
  double size = f ? f->size : 13.0;
  int32_t style = f ? f->style : 0;
  char *family = f && f->family ? U(f->family) : (char *)"Dialog";
  double pen = x * scale;
  double base = y * scale;
  for (int32_t i = 0; i < st->length; i++) {
    jc_glyph_bitmap g;
    memset(&g, 0, sizeof g);
    int32_t cp = st->chars[i];
    if (!jc_font_rasterize_glyph(family, style, (int32_t)lround(size * scale), cp, &g)) {
      /* fallback: simple block for non-space chars */
      if (cp != ' ') {
        int32_t gx = (int32_t)lround(pen), gy = (int32_t)lround(base - size * scale * 0.8);
        fx_fill_rect_px(pix, W, H, gx, gy, 6 * scale, size * scale * 0.8, argb, alpha);
      }
      pen += size * scale * 0.6;
      continue;
    }
    if (g.alpha) {
      int32_t gx = (int32_t)lround(pen + g.left);
      int32_t gy = (int32_t)lround(base - g.top);
      for (int32_t row = 0; row < g.height; row++)
        for (int32_t col = 0; col < g.width; col++) {
          uint8_t a = g.alpha[row * g.width + col];
          if (a) fx_px_blend(pix, W, H, gx + col, gy + row, argb, alpha * (a / 255.0));
        }
    }
    pen += g.advance > 0 ? g.advance : size * scale * 0.6;
  }
}
static void fx_gc_ensure_canvas(fx_gc *g, fx_node **cn, int32_t *W, int32_t *H, uint32_t **pix) {
  *cn = fx_node_of(g->canvas);
  *pix = fx_canvas_pix(*cn, W, H);
}
void jc_fx_gc_set(int64_t o, int64_t paint, int32_t which) {
  fx_gc *g = fx_gc_of(o);
  if (which == 1) g->fill = paint; else if (which == 2) g->stroke = paint;
}
void jc_fx_gc_set_d(int64_t o, int64_t d, int32_t which) {
  fx_gc *g = fx_gc_of(o);
  if (which == 3) g->line_width = bits_d(d); else if (which == 4) g->alpha = bits_d(d);
}
void jc_fx_gc_fill_rect(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double alpha = g->alpha > 0 ? g->alpha : 1.0;
  fx_fill_rect_px(pix, W, H, bits_d(x), bits_d(y), bits_d(w), bits_d(h), fx_paint_argb(g->fill), alpha);
}
void jc_fx_gc_stroke_rect(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double alpha = g->alpha > 0 ? g->alpha : 1.0;
  fx_stroke_rect_px(pix, W, H, bits_d(x), bits_d(y), bits_d(w), bits_d(h), fx_paint_argb(g->stroke), alpha, g->line_width);
}
void jc_fx_gc_clear_rect(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double fx = bits_d(x), fy = bits_d(y), fw = bits_d(w), fh = bits_d(h);
  for (int32_t yy = (int32_t)floor(fy); yy < (int32_t)ceil(fy + fh); yy++)
    for (int32_t xx = (int32_t)floor(fx); xx < (int32_t)ceil(fx + fw); xx++)
      if (pix && xx >= 0 && yy >= 0 && xx < W && yy < H) pix[yy * W + xx] = 0;
}
void jc_fx_gc_fill_oval(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double alpha = g->alpha > 0 ? g->alpha : 1.0;
  fx_fill_oval_px(pix, W, H, bits_d(x), bits_d(y), bits_d(w), bits_d(h), fx_paint_argb(g->fill), alpha);
}
void jc_fx_gc_stroke_oval(int64_t o, int64_t x, int64_t y, int64_t w, int64_t h) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double alpha = g->alpha > 0 ? g->alpha : 1.0;
  double fx = bits_d(x), fy = bits_d(y), fw = bits_d(w), fh = bits_d(h);
  uint32_t col = fx_paint_argb(g->stroke);
  for (int32_t yy = (int32_t)floor(fy); yy <= (int32_t)ceil(fy + fh); yy++)
    for (int32_t xx = (int32_t)floor(fx); xx <= (int32_t)ceil(fx + fw); xx++) {
      double dx = (xx + 0.5 - (fx + fw / 2)) / (fw / 2), dy = (yy + 0.5 - (fy + fh / 2)) / (fh / 2);
      double d = dx * dx + dy * dy;
      if (d <= 1.0 && d >= 0.75) fx_px_blend(pix, W, H, xx, yy, col, alpha);
    }
  (void)c;
}
void jc_fx_gc_stroke_line(int64_t o, int64_t x1, int64_t y1, int64_t x2, int64_t y2) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double alpha = g->alpha > 0 ? g->alpha : 1.0;
  fx_draw_line_px(pix, W, H, bits_d(x1), bits_d(y1), bits_d(x2), bits_d(y2), fx_paint_argb(g->stroke), alpha, g->line_width);
}
void jc_fx_gc_fill_text(int64_t o, int64_t s, int64_t x, int64_t y) {
  fx_gc *g = fx_gc_of(o); fx_node *c; int32_t W, H; uint32_t *pix;
  fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
  double alpha = g->alpha > 0 ? g->alpha : 1.0;
  fx_draw_text_px(pix, W, H, bits_d(x), bits_d(y), s, fx_paint_argb(g->fill), alpha, 0, 1.0);
}
void jc_fx_gc_stroke_text(int64_t o, int64_t s, int64_t x, int64_t y) {
  jc_fx_gc_fill_text(o, s, x, y);
}
void jc_fx_gc_path(int64_t o, int32_t op) {
  fx_gc *g = fx_gc_of(o);
  if (op == 1) g->path_started = 0;
}
void jc_fx_gc_path_dd(int64_t o, int64_t x, int64_t y, int32_t op) {
  fx_gc *g = fx_gc_of(o);
  double nx = bits_d(x), ny = bits_d(y);
  if (op == 3 && g->path_started) {
    fx_node *c; int32_t W, H; uint32_t *pix;
    fx_gc_ensure_canvas(g, &c, &W, &H, &pix);
    fx_draw_line_px(pix, W, H, g->path_x, g->path_y, nx, ny, fx_paint_argb(g->stroke), g->alpha > 0 ? g->alpha : 1.0, g->line_width);
  }
  g->path_x = nx; g->path_y = ny; g->path_started = 1;
}

/* ------------------------------------------------------ image / pixel I/O */
typedef struct fx_image { int32_t w, h, error; int64_t awt; } fx_image;
static fx_image *fx_image_of(int64_t o) { return (fx_image *)state8(o, sizeof(fx_image)); }
static int64_t fx_image_make(int32_t w, int32_t h) {
  int64_t o = new_obj("javafx/scene/image/WritableImage");
  if (!o) o = new_obj("javafx/scene/image/Image");
  fx_image *im = fx_image_of(o);
  im->w = w > 0 ? w : 1; im->h = h > 0 ? h : 1;
  im->awt = jc_awt_image_new(im->w, im->h, 2);
  return o;
}
void jc_fx_image_init_wh(int64_t o, int32_t w, int32_t h) {
  fx_image *im = fx_image_of(o);
  im->w = w > 0 ? w : 1; im->h = h > 0 ? h : 1;
  im->awt = jc_awt_image_new(im->w, im->h, 2);
}
void jc_fx_image_init_wh_d(int64_t o, int64_t w, int64_t h) {
  jc_fx_image_init_wh(o, (int32_t)bits_d(w), (int32_t)bits_d(h));
}
void jc_fx_image_init_url(int64_t o, int64_t url) {
  (void)url; jc_fx_image_init_wh(o, 1, 1);
}
void jc_fx_image_init_url_bool(int64_t o, int64_t url, int32_t bg) {
  (void)bg; jc_fx_image_init_url(o, url);
}
void jc_fx_image_init_stream(int64_t o, int64_t in) { (void)in; jc_fx_image_init_wh(o, 1, 1); }
int64_t jc_fx_image_get_d(int64_t o, int32_t which) {
  fx_image *im = fx_image_of(o);
  return d_bits(which == 1 ? im->w : im->h);
}
int32_t jc_fx_image_is_error(int64_t o) { return fx_image_of(o)->error; }
static int64_t fx_image_ensure_awt(int64_t o) {
  fx_image *im = fx_image_of(o);
  if (!im->awt) im->awt = jc_awt_image_new(im->w > 0 ? im->w : 1, im->h > 0 ? im->h : 1, 2);
  return im->awt;
}
int64_t jc_fx_image_pixel_reader(int64_t o) {
  int64_t r = new_obj("jc/FxPixelReader");
  *(int64_t *)((char *)(intptr_t)r + 8) = o;
  return r;
}
int64_t jc_fx_image_pixel_writer(int64_t o) {
  int64_t w = new_obj("jc/FxPixelWriter");
  *(int64_t *)((char *)(intptr_t)w + 8) = o;
  return w;
}
static uint32_t *fx_pixel_buf(int64_t o, int32_t *w, int32_t *h) {
  fx_image *im = fx_image_of(o);
  int64_t awt = fx_image_ensure_awt(o);
  *w = jc_awt_image_width(awt); *h = jc_awt_image_height(awt);
  im->w = *w; im->h = *h;
  return jc_awt_image_pixels(awt);
}
static int64_t fx_image_unwrap(int64_t o) {
  if (o && (class_name_is(o, "jc/FxPixelReader") || class_name_is(o, "jc/FxPixelWriter"))) {
    return *(int64_t *)((char *)(intptr_t)o + 8);
  }
  return o;
}
int32_t jc_fx_pixel_get_argb(int64_t o, int32_t x, int32_t y) {
  o = fx_image_unwrap(o);
  int64_t awt = fx_image_ensure_awt(o);
  int32_t w = jc_awt_image_width(awt), h = jc_awt_image_height(awt);
  uint32_t *pix = jc_awt_image_pixels(awt);
  if (!pix || x < 0 || y < 0 || x >= w || y >= h) return 0;
  return (int32_t)pix[y * w + x];
}
int64_t jc_fx_pixel_get_color(int64_t o, int32_t x, int32_t y) {
  return fx_make_color_argb((uint32_t)jc_fx_pixel_get_argb(fx_image_unwrap(o), x, y));
}
void jc_fx_pixel_set_argb(int64_t o, int32_t x, int32_t y, int32_t argb) {
  o = fx_image_unwrap(o);
  int32_t w, h; uint32_t *pix = fx_pixel_buf(o, &w, &h);
  if (!pix || x < 0 || y < 0 || x >= w || y >= h) return;
  pix[y * w + x] = (uint32_t)argb;
}
void jc_fx_pixel_set_color(int64_t o, int32_t x, int32_t y, int64_t color) {
  jc_fx_pixel_set_argb(o, x, y, (int32_t)fx_color_argb(color));
}

/* ----------------------------------------------------------- layout/render */
static void fx_text_metrics(int64_t text, int64_t font, double *w, double *h) {
  fx_font *f = fx_font_of(font);
  double size = f ? f->size : 13.0;
  int32_t len = 0;
  if (text) len = ((jc_string *)(intptr_t)text)->length;
  *w = len * size * 0.55;
  *h = size + 4;
}
static void fx_layout_node(int64_t o, double avail_w, double avail_h) {
  if (!o) return;
  fx_node *n = fx_node_of(o);
  const char *c = cls_name(o);
  if (n->pref_w > 0) n->w = n->pref_w;
  if (n->pref_h > 0) n->h = n->pref_h;
  if (strstr(c, "Button")) { if (n->w <= 0) n->w = 80; if (n->h <= 0) n->h = 28; }
  else if (strstr(c, "TextField") || strstr(c, "ChoiceBox") || strstr(c, "ComboBox")) { if (n->w <= 0) n->w = 120; if (n->h <= 0) n->h = 26; }
  else if (strstr(c, "TextArea")) { if (n->w <= 0) n->w = 200; if (n->h <= 0) n->h = 80; }
  else if (strstr(c, "Label") || strstr(c, "CheckBox") || strstr(c, "RadioButton")) {
    double tw = 20, th = 20; fx_text_metrics(n->text, n->font, &tw, &th);
    if (n->w <= 0) n->w = tw + (strstr(c, "CheckBox") || strstr(c, "RadioButton") ? 22 : 4);
    if (n->h <= 0) n->h = th;
  } else if (strstr(c, "ScrollPane") || strstr(c, "TabPane") || strstr(c, "ListView") || strstr(c, "TitledPane")) {
    if (n->w <= 0) n->w = avail_w > 0 ? avail_w : 240; if (n->h <= 0) n->h = avail_h > 0 ? avail_h : 160;
  }
  if (n->w <= 0 && avail_w > 0) n->w = avail_w;
  if (n->h <= 0 && avail_h > 0) n->h = avail_h;
  if (strstr(c, "VBox")) {
    double y = 0, x = 0;
    double spacing = n->spacing > 0 ? n->spacing : 0;
    if (n->children) {
      int32_t cnt = jc_list_size(n->children);
      for (int32_t i = 0; i < cnt; i++) {
        int64_t ch = jc_list_get(n->children, i); fx_node *cn = fx_node_of(ch);
        fx_layout_node(ch, n->w, -1);
        cn->x = x + cn->layout_x; cn->y = y + cn->layout_y;
        y += cn->h + spacing;
      }
    }
    if (n->h <= 0) n->h = y;
    if (n->w <= 0) n->w = 100;
  } else if (strstr(c, "HBox") || strstr(c, "FlowPane")) {
    double x = 0, y = 0, row_h = 0;
    double spacing = n->spacing > 0 ? n->spacing : (n->hgap > 0 ? n->hgap : 0);
    double maxw = n->w > 0 ? n->w : 10000;
    if (n->children) {
      int32_t cnt = jc_list_size(n->children);
      for (int32_t i = 0; i < cnt; i++) {
        int64_t ch = jc_list_get(n->children, i); fx_node *cn = fx_node_of(ch);
        fx_layout_node(ch, -1, -1);
        if (strstr(c, "FlowPane") && x > 0 && x + cn->w > maxw) { x = 0; y += row_h + (n->vgap > 0 ? n->vgap : 0); row_h = 0; }
        cn->x = x + cn->layout_x; cn->y = y + cn->layout_y;
        x += cn->w + spacing;
        if (cn->h > row_h) row_h = cn->h;
      }
    }
    if (n->h <= 0) n->h = y + row_h;
    if (n->w <= 0) n->w = x;
  } else if (strstr(c, "BorderPane")) {
    if (n->top) { fx_node *t = fx_node_of(n->top); fx_layout_node(n->top, n->w, -1); t->x = 0; t->y = 0; if (n->w <= 0) n->w = t->w; }
    double top_h = n->top ? fx_node_of(n->top)->h : 0;
    if (n->bottom) { fx_node *b = fx_node_of(n->bottom); fx_layout_node(n->bottom, n->w, -1); b->x = 0; b->y = n->h - b->h; }
    double bottom_h = n->bottom ? fx_node_of(n->bottom)->h : 0;
    if (n->left) { fx_node *l = fx_node_of(n->left); fx_layout_node(n->left, -1, n->h - top_h - bottom_h); l->x = 0; l->y = top_h; }
    double left_w = n->left ? fx_node_of(n->left)->w : 0;
    if (n->right) { fx_node *r = fx_node_of(n->right); fx_layout_node(n->right, -1, n->h - top_h - bottom_h); r->x = n->w - r->w; r->y = top_h; }
    double right_w = n->right ? fx_node_of(n->right)->w : 0;
    if (n->content) { fx_node *cc = fx_node_of(n->content); fx_layout_node(n->content, n->w - left_w - right_w, n->h - top_h - bottom_h); cc->x = left_w; cc->y = top_h; }
    if (n->w <= 0) n->w = 100; if (n->h <= 0) n->h = 100;
  } else if (strstr(c, "StackPane") || strstr(c, "Group")) {
    if (n->children) {
      int32_t cnt = jc_list_size(n->children);
      for (int32_t i = 0; i < cnt; i++) {
        int64_t ch = jc_list_get(n->children, i); fx_node *cn = fx_node_of(ch);
        fx_layout_node(ch, n->w, n->h);
        if (strstr(c, "StackPane") && n->w > 0) { cn->x = (n->w - cn->w) / 2; cn->y = (n->h - cn->h) / 2; }
      }
    }
    if (n->w <= 0) n->w = 100; if (n->h <= 0) n->h = 100;
  } else if (n->children) {
    int32_t cnt = jc_list_size(n->children);
    for (int32_t i = 0; i < cnt; i++) fx_layout_node(jc_list_get(n->children, i), n->w, n->h);
  }
  if (strstr(c, "Region") || strstr(c, "Pane") || strstr(c, "Group") || strstr(c, "Control") || strstr(c, "Labeled") || strstr(c, "Button") || strstr(c, "Label")) {
    if (n->w <= 0) n->w = 100;
    fx_sync_d_prop(n->width_prop, n->w); fx_sync_d_prop(n->height_prop, n->h);
  }
}
static void fx_render_node(int64_t o, uint32_t *pix, int32_t W, int32_t H, double ox, double oy, double alpha) {
  if (!o) return;
  fx_node *n = fx_node_of(o);
  if (!n->visible) return;
  const char *c = cls_name(o);
  double a = alpha * (n->opacity > 0 ? n->opacity : 1.0);
  double x = ox + n->x + n->layout_x + n->tx;
  double y = oy + n->y + n->layout_y + n->ty;
  if (strstr(c, "Rectangle")) {
    uint32_t col = fx_paint_argb(n->fill);
    fx_fill_rect_px(pix, W, H, x, y, n->w, n->h, col, a);
    if (n->stroke) fx_stroke_rect_px(pix, W, H, x, y, n->w, n->h, fx_paint_argb(n->stroke), a, n->stroke_w);
  } else if (strstr(c, "Circle")) {
    uint32_t col = fx_paint_argb(n->fill);
    double cx = x + n->cx, cy = y + n->cy;
    fx_fill_oval_px(pix, W, H, cx - n->radius, cy - n->radius, n->radius * 2, n->radius * 2, col, a);
  } else if (strstr(c, "Ellipse")) {
    uint32_t col = fx_paint_argb(n->fill);
    double cx = x + n->cx, cy = y + n->cy;
    fx_fill_oval_px(pix, W, H, cx - n->rx, cy - n->ry, n->rx * 2, n->ry * 2, col, a);
  } else if (strstr(c, "Line")) {
    fx_draw_line_px(pix, W, H, x + n->start_x, y + n->start_y, x + n->end_x, y + n->end_y,
                    fx_paint_argb(n->stroke ? n->stroke : n->fill), a, n->stroke_w);
  } else if (strstr(c, "Polygon") || strstr(c, "Polyline")) {
    if (n->items) {
      int32_t cnt = jc_list_size(n->items);
      double px = 0, py = 0; int has = 0;
      for (int32_t i = 0; i + 1 < cnt; i += 2) {
        int64_t xo = jc_list_get(n->items, i), yo = jc_list_get(n->items, i + 1);
        double dx = x + jc_unbox(xo), dy = y + jc_unbox(yo);
        if (has) fx_draw_line_px(pix, W, H, px, py, dx, dy, fx_paint_argb(n->stroke ? n->stroke : n->fill), a, n->stroke_w);
        px = dx; py = dy; has = 1;
      }
    }
  } else if (strstr(c, "Text") && !strstr(c, "TextArea") && !strstr(c, "TextField")) {
    fx_draw_text_px(pix, W, H, x, y, n->text, fx_paint_argb(n->fill), a, n->font, 1.0);
  } else if (strstr(c, "CheckBox") || strstr(c, "RadioButton")) {
    fx_stroke_rect_px(pix, W, H, x, y + 3, 14, 14, 0xff333333, a, 1);
    if (n->selected) fx_fill_rect_px(pix, W, H, x + 3, y + 6, 8, 8, 0xff333333, a);
    fx_draw_text_px(pix, W, H, x + 20, y + 14, n->text, fx_paint_argb(n->text_fill), a, n->font, 1.0);
  } else if (strstr(c, "Button") || strstr(c, "Label") || strstr(c, "Hyperlink")) {
    if (strstr(c, "Button")) {
      fx_fill_rect_px(pix, W, H, x, y, n->w, n->h, 0xffe0e0e0, a);
      fx_stroke_rect_px(pix, W, H, x, y, n->w, n->h, 0xff888888, a, 1);
      fx_draw_text_px(pix, W, H, x + 8, y + n->h * 0.66, n->text, fx_paint_argb(n->text_fill), a, n->font, 1.0);
    } else {
      fx_draw_text_px(pix, W, H, x + 2, y + n->h * 0.72, n->text, fx_paint_argb(n->text_fill), a, n->font, 1.0);
    }
  } else if (strstr(c, "TextField") || strstr(c, "TextArea") || strstr(c, "PasswordField") || strstr(c, "ComboBox") || strstr(c, "ChoiceBox")) {
    fx_fill_rect_px(pix, W, H, x, y, n->w, n->h, 0xffffffff, a);
    fx_stroke_rect_px(pix, W, H, x, y, n->w, n->h, 0xff888888, a, 1);
    int64_t text = n->text;
    if (strstr(c, "PasswordField") && text) {
      int32_t len = ((jc_string *)(intptr_t)text)->length;
      char *stars = (char *)GC_MALLOC((size_t)len + 1);
      memset(stars, '*', (size_t)len); stars[len] = 0; text = S(stars);
    }
    fx_draw_text_px(pix, W, H, x + 5, y + 17, text ? text : n->prompt_text, fx_paint_argb(n->text_fill), a, n->font, 1.0);
  } else if (strstr(c, "ImageView")) {
    if (n->image) {
      fx_image *im = fx_image_of(n->image);
      int64_t awt = fx_image_ensure_awt(n->image);
      int32_t sw = jc_awt_image_width(awt), sh = jc_awt_image_height(awt);
      uint32_t *sp = jc_awt_image_pixels(awt);
      double dw = n->fit_w > 0 ? n->fit_w : sw, dh = n->fit_h > 0 ? n->fit_h : sh;
      if (n->preserve_ratio && sw > 0 && sh > 0) {
        double s = fmin(dw / sw, dh / sh); dw = sw * s; dh = sh * s;
      }
      for (int32_t yy = 0; yy < (int32_t)dh; yy++)
        for (int32_t xx = 0; xx < (int32_t)dw; xx++) {
          int32_t sx = sw > 0 ? (int32_t)(xx * sw / (dw > 0 ? dw : 1)) : 0;
          int32_t sy = sh > 0 ? (int32_t)(yy * sh / (dh > 0 ? dh : 1)) : 0;
          if (sp && sx < sw && sy < sh) fx_px_blend(pix, W, H, (int32_t)(x + xx), (int32_t)(y + yy), sp[sy * sw + sx], a);
        }
      (void)im;
    }
  } else if (strstr(c, "Canvas")) {
    if (!n->offscreen && n->w > 0 && n->h > 0) n->offscreen = jc_awt_image_new((int32_t)n->w, (int32_t)n->h, 2);
    if (n->offscreen) {
      int32_t sw = jc_awt_image_width(n->offscreen), sh = jc_awt_image_height(n->offscreen);
      uint32_t *sp = jc_awt_image_pixels(n->offscreen);
      for (int32_t yy = 0; yy < sh; yy++)
        for (int32_t xx = 0; xx < sw; xx++) {
          uint32_t p = sp ? sp[yy * sw + xx] : 0;
          if ((p >> 24) != 0) fx_px_blend(pix, W, H, (int32_t)x + xx, (int32_t)y + yy, p, a);
        }
    }
  } else if (strstr(c, "TabPane") && n->items) {
    fx_fill_rect_px(pix, W, H, x, y, n->w, 24, 0xfff0f0f0, a);
    int32_t cnt = jc_list_size(n->items);
    for (int32_t i = 0; i < cnt; i++) {
      int64_t t = jc_list_get(n->items, i); fx_node *tn = fx_node_of(t);
      fx_draw_text_px(pix, W, H, x + 8 + i * 80, y + 17, tn->text, 0xff000000, a, tn->font, 1.0);
      if (i == n->selected_index && tn->content) {
        fx_node *cn = fx_node_of(tn->content);
        cn->x = 0; cn->y = 0; cn->w = n->w; cn->h = n->h - 24;
        fx_layout_node(tn->content, cn->w, cn->h);
        fx_render_node(tn->content, pix, W, H, x, y + 24, a);
      }
    }
  } else if (strstr(c, "ScrollPane") && n->content) {
    fx_node *cn = fx_node_of(n->content);
    cn->x = 0; cn->y = 0; cn->w = n->w; cn->h = n->h;
    fx_layout_node(n->content, cn->w, cn->h);
    fx_render_node(n->content, pix, W, H, x, y, a);
  } else if (strstr(c, "TitledPane") && n->content) {
    fx_fill_rect_px(pix, W, H, x, y, n->w, 24, 0xffe8e8e8, a);
    fx_draw_text_px(pix, W, H, x + 6, y + 17, n->text, 0xff000000, a, n->font, 1.0);
    if (n->expanded) {
      fx_node *cn = fx_node_of(n->content);
      cn->x = 0; cn->y = 0; cn->w = n->w; cn->h = n->h > 24 ? n->h - 24 : 0;
      fx_layout_node(n->content, cn->w, cn->h);
      fx_render_node(n->content, pix, W, H, x, y + 24, a);
    }
  }
  if (n->children) {
    int32_t cnt = jc_list_size(n->children);
    for (int32_t i = 0; i < cnt; i++) fx_render_node(jc_list_get(n->children, i), pix, W, H, x, y, a);
  }
}
int64_t jc_fx_node_snapshot(int64_t o, int64_t params, int64_t image) {
  (void)params;
  fx_node *n = fx_node_of(o);
  int32_t w = n->w > 0 ? (int32_t)n->w : 64, h = n->h > 0 ? (int32_t)n->h : 64;
  int64_t img = image;
  if (!img) img = fx_image_make(w, h);
  int32_t iw, ih;
  uint32_t *pix = fx_pixel_buf(img, &iw, &ih);
  if (!pix) return img;
  memset(pix, 0, sizeof(uint32_t) * (size_t)iw * (size_t)ih);
  fx_layout_node(o, w, h);
  fx_render_node(o, pix, iw, ih, 0, 0, 1.0);
  return img;
}

/* ------------------------------------------------------------ scene/stage */
typedef struct fx_scene {
  int64_t root, fill, stylesheets, window, focus_owner, on_key, on_mouse, cursor;
  double w, h;
} fx_scene;
static fx_scene *fx_scene_of(int64_t o) { return (fx_scene *)state8(o, sizeof(fx_scene)); }
void jc_fx_scene_init(int64_t o, int64_t root, int64_t w, int64_t h) {
  fx_scene *s = fx_scene_of(o);
  s->root = root; s->w = bits_d(w); s->h = bits_d(h);
  s->fill = fx_make_color_argb(0xffffffff);
  s->stylesheets = fx_new_list();
  if (root) { fx_node *n = fx_node_of(root); n->scene = o; }
}
void jc_fx_scene_init_bool(int64_t o, int64_t root, int64_t w, int64_t h, int32_t z) {
  (void)z; jc_fx_scene_init(o, root, w, h);
}
void jc_fx_scene_init_fill(int64_t o, int64_t root, int64_t fill) {
  jc_fx_scene_init(o, root, 0, 0);
  fx_scene_of(o)->fill = fill;
}
void jc_fx_scene_init4(int64_t o, int64_t root, int64_t w, int64_t h, int64_t fill) {
  jc_fx_scene_init(o, root, w, h);
  fx_scene_of(o)->fill = fill;
}
int64_t jc_fx_scene_get_o(int64_t o, int32_t op) {
  fx_scene *s = fx_scene_of(o);
  switch (op) {
    case 1: return s->root; case 2: return s->fill; case 3: if (!s->stylesheets) s->stylesheets = fx_new_list(); return s->stylesheets;
    case 4: return s->window; case 5: return s->cursor; case 6: return s->on_key; case 7: return s->on_mouse;
  }
  return 0;
}
void jc_fx_scene_set_o(int64_t o, int64_t v, int32_t op) {
  fx_scene *s = fx_scene_of(o);
  switch (op) {
    case 1: s->root = v; if (v) fx_node_of(v)->scene = o; break;
    case 2: s->fill = v; break; case 3: s->stylesheets = v; break; case 4: s->window = v; break;
    case 5: s->cursor = v; break; case 6: s->on_key = v; break; case 7: s->on_mouse = v; break;
  }
}
int64_t jc_fx_scene_get_d(int64_t o, int32_t op) {
  fx_scene *s = fx_scene_of(o);
  return d_bits(op == 1 ? s->w : s->h);
}
int64_t jc_fx_scene_focus_owner(int64_t o) {
  fx_scene *s = fx_scene_of(o);
  if (s->focus_owner) return s->focus_owner;
  if (!s->root) return 0;
  fx_node *r = fx_node_of(s->root);
  return r->focused ? s->root : 0;
}
int64_t jc_fx_scene_lookup(int64_t o, int64_t sel) {
  fx_scene *s = fx_scene_of(o);
  if (!s->root) return 0;
  return jc_fx_node_lookup(s->root, sel);
}
int64_t jc_fx_scene_snapshot(int64_t o, int64_t img) {
  fx_scene *s = fx_scene_of(o);
  int32_t w = (int32_t)(s->w > 0 ? s->w : 300), h = (int32_t)(s->h > 0 ? s->h : 200);
  if (!img) img = fx_image_make(w, h);
  int32_t iw, ih; uint32_t *pix = fx_pixel_buf(img, &iw, &ih);
  if (!pix) return img;
  uint32_t bg = fx_paint_argb(s->fill);
  for (int32_t i = 0; i < iw * ih; i++) pix[i] = bg;
  if (s->root) {
    fx_layout_node(s->root, s->w > 0 ? s->w : iw, s->h > 0 ? s->h : ih);
    fx_render_node(s->root, pix, iw, ih, 0, 0, 1.0);
  }
  return img;
}

typedef struct fx_win {
  int64_t scene, title, owner, modality, style, on_shown, on_hidden, on_close;
  double x, y, w, h, minw, minh, maxw, maxh;
  int32_t showing, resizable, fullscreen, maximized, iconified, always_top;
  int32_t native_win, native_dirty;
  int64_t native_last_render;
} fx_win;
static void fx_native_window_sync(int64_t o);
static void fx_native_window_hide(int64_t o);
static void fx_native_window_destroy(int64_t o);
static void fx_native_present(int64_t o);
static void fx_native_mark_dirty(int64_t o);
static fx_win *fx_win_of(int64_t o) { return (fx_win *)state8(o, sizeof(fx_win)); }
void jc_fx_stage_init(int64_t o) {
  fx_win *w = fx_win_of(o);
  w->resizable = 1; w->w = 300; w->h = 200;
  w->style = jc_fx_static_obj(97);
  w->modality = jc_fx_static_obj(94);
}
void jc_fx_stage_init_style(int64_t o, int64_t style) {
  jc_fx_stage_init(o); fx_win_of(o)->style = style;
}
int64_t jc_fx_stage_get_o(int64_t o, int32_t op) {
  fx_win *w = fx_win_of(o);
  switch (op) {
    case 1: return w->scene; case 2: return w->title; case 10: return w->on_shown;
    case 11: return w->on_hidden; case 12: return w->on_close; case 13: return w->owner;
    case 14: return w->modality; case 15: return w->style;
  }
  return 0;
}
void jc_fx_stage_set_o(int64_t o, int64_t v, int32_t op) {
  fx_win *w = fx_win_of(o);
  switch (op) {
    case 1: w->scene = v; if (v) fx_scene_of(v)->window = o; w->native_dirty = 1; break;
    case 2:
      w->title = v;
      if (w->native_win) {
        char *t = v ? U(v) : NULL;
        jc_gui_window_set_title(w->native_win, t ? t : "");
      }
      break;
    case 10: w->on_shown = v; break;
    case 11: w->on_hidden = v; break; case 12: w->on_close = v; break;
    case 13: w->owner = v; break; case 14: w->modality = v; break; case 15: w->style = v; break;
  }
}
int64_t jc_fx_stage_get_d(int64_t o, int32_t op) {
  fx_win *w = fx_win_of(o);
  double v = op == 1 ? w->x : op == 2 ? w->y : op == 3 ? w->w : w->h;
  return d_bits(v);
}
void jc_fx_stage_set_d(int64_t o, int64_t raw, int32_t op) {
  fx_win *w = fx_win_of(o); double v = bits_d(raw);
  if (op == 1) w->x = v; else if (op == 2) w->y = v; else if (op == 3) w->w = v; else if (op == 4) w->h = v;
  else if (op == 25) w->minw = v; else if (op == 26) w->minh = v; else if (op == 27) w->maxw = v; else if (op == 28) w->maxh = v;
  if (w->native_win) {
    if (op == 1 || op == 2) jc_gui_window_move(w->native_win, (int)w->x, (int)w->y);
    if (op == 3 || op == 4) jc_gui_window_resize(w->native_win, (int)w->w, (int)w->h);
    w->native_dirty = 1;
  }
  if ((op == 3 || op == 4) && w->scene) {
    fx_scene *sc = fx_scene_of(w->scene);
    if (op == 3) sc->w = v; else sc->h = v;
  }
}
int32_t jc_fx_stage_get_b(int64_t o, int32_t op) {
  fx_win *w = fx_win_of(o);
  if (op == 1) return w->showing;
  if (op == 20) return w->resizable;
  if (op == 21) return w->fullscreen;
  if (op == 22) return w->maximized;
  if (op == 23) return w->iconified;
  if (op == 24) return w->always_top;
  return 0;
}
void jc_fx_stage_set_b(int64_t o, int32_t v, int32_t op) {
  fx_win *w = fx_win_of(o);
  if (op == 20) w->resizable = v; else if (op == 21) w->fullscreen = v;
  else if (op == 22) w->maximized = v; else if (op == 23) w->iconified = v;
  else if (op == 24) w->always_top = v;
  if (w->native_win) w->native_dirty = 1;
}
static int64_t fx_make_window_event(int64_t stage, int32_t type_idx) {
  int64_t ev = new_obj("javafx/event/Event");
  fx_event *e = fx_event_of(ev);
  e->source = stage; e->target = stage;
  e->event_type = jc_fx_static_obj(type_idx);
  return ev;
}
void jc_fx_stage_show(int64_t o) {
  fx_win *w = fx_win_of(o);
  w->showing = 1;
  if (w->scene) {
    fx_scene *s = fx_scene_of(w->scene);
    if (s->w <= 0 && w->w > 0) s->w = w->w;
    if (s->h <= 0 && w->h > 0) s->h = w->h;
    if (s->root) fx_layout_node(s->root, s->w, s->h);
  }
  fx_native_window_sync(o);
  fx_native_present(o);
  if (w->on_shown) {
    int64_t ev = fx_make_window_event(o, 167);
    fx_invoke_handler(w->on_shown, ev);
  }
}
void jc_fx_stage_show_and_wait(int64_t o) { jc_fx_stage_show(o); }
void jc_fx_stage_hide(int64_t o) {
  fx_win *w = fx_win_of(o);
  w->showing = 0;
  fx_native_window_hide(o);
  if (w->on_hidden) {
    int64_t ev = fx_make_window_event(o, 169);
    fx_invoke_handler(w->on_hidden, ev);
  }
}
void jc_fx_stage_size_to_scene(int64_t o) {
  fx_win *w = fx_win_of(o);
  if (!w->scene) return;
  fx_scene *s = fx_scene_of(w->scene);
  if (s->root) {
    fx_layout_node(s->root, 0, 0);
    fx_node *r = fx_node_of(s->root);
    if (r->w > 0) w->w = r->w;
    if (r->h > 0) w->h = r->h;
    if (s->w <= 0) s->w = w->w;
    if (s->h <= 0) s->h = w->h;
  }
}
void jc_fx_stage_center(int64_t o) {
  fx_win *w = fx_win_of(o);
  int sw = 1920, sh = 1080;
  if (jc_gui_available()) jc_gui_screen_size(&sw, &sh);
  w->x = (sw - w->w) / 2; w->y = (sh - w->h) / 2;
  if (w->native_win) jc_gui_window_move(w->native_win, (int)w->x, (int)w->y);
}

typedef struct fx_screen { int64_t bounds, visual; } fx_screen;
static int64_t g_fx_primary_screen, g_fx_screen_list;
int64_t jc_fx_screen_primary(void) {
  if (!g_fx_primary_screen) {
    g_fx_primary_screen = new_obj("javafx/stage/Screen");
    fx_screen *s = (fx_screen *)state8(g_fx_primary_screen, sizeof(fx_screen));
    int sw = 1920, sh = 1080;
    if (jc_gui_available()) jc_gui_screen_size(&sw, &sh);
    int64_t b = new_obj("javafx/geometry/Rectangle2D");
    jc_fx_rect_init(b, 0, 0, d_bits((double)sw), d_bits((double)sh));
    s->bounds = b; s->visual = b;
  }
  return g_fx_primary_screen;
}
int64_t jc_fx_screen_all(void) {
  if (!g_fx_screen_list) {
    g_fx_screen_list = fx_new_list();
    jc_list_add(g_fx_screen_list, jc_fx_screen_primary());
  }
  return g_fx_screen_list;
}
int64_t jc_fx_screen_bounds(int64_t o, int32_t which) {
  (void)o; (void)which;
  int sw = 1920, sh = 1080;
  if (jc_gui_available()) jc_gui_screen_size(&sw, &sh);
  int64_t b = new_obj("javafx/geometry/Rectangle2D");
  jc_fx_rect_init(b, 0, 0, d_bits((double)sw), d_bits((double)sh));
  return b;
}
int64_t jc_fx_screen_scale(int64_t o) { (void)o; return d_bits(1.0); }
int64_t jc_fx_screen_dpi(int64_t o) {
  (void)o;
  int dpi = jc_gui_available() ? jc_gui_screen_dpi() : 0;
  return d_bits(dpi > 0 ? (double)dpi : 96.0);
}

/* ------------------------------------------ native Glass peer backend */
static int64_t g_fx_native_windows[JC_GUI_MAX_WINDOWS + 1];
static int g_fx_gui_inited, g_fx_gui_ok;

static int fx_gui_active(void) {
  if (g_fx_gui_inited) return g_fx_gui_ok;
  g_fx_gui_inited = 1;
  if (jc_gui_available() && jc_gui_init()) {
    g_fx_gui_ok = 1;
    atexit(jc_gui_shutdown);
  }
  return g_fx_gui_ok;
}

static void fx_native_mark_dirty(int64_t o) {
  if (!o) return;
  fx_win *w = fx_win_of(o);
  w->native_dirty = 1;
}

static void fx_native_window_hide(int64_t o) {
  if (!o) return;
  fx_win *w = fx_win_of(o);
  if (w->native_win) jc_gui_window_show(w->native_win, 0);
  w->native_dirty = 0;
}

static void fx_native_window_destroy(int64_t o) {
  if (!o) return;
  fx_win *w = fx_win_of(o);
  if (w->native_win > 0) {
    if (w->native_win <= JC_GUI_MAX_WINDOWS) g_fx_native_windows[w->native_win] = 0;
    jc_gui_window_destroy(w->native_win);
    w->native_win = 0;
  }
  w->native_dirty = 0;
}

static void fx_native_window_sync(int64_t o) {
  if (!fx_gui_active()) return;
  fx_win *w = fx_win_of(o);
  if (!w->native_win) {
    char *title = w->title ? U(w->title) : NULL;
    int width = (int)(w->w > 0 ? w->w : 300);
    int height = (int)(w->h > 0 ? w->h : 200);
    if (w->scene) {
      fx_scene *sc = fx_scene_of(w->scene);
      if (sc->w > 0) width = (int)sc->w;
      if (sc->h > 0) height = (int)sc->h;
      w->w = width; w->h = height;
    }
    int x = w->x != 0 ? (int)w->x : -1;
    int y = w->y != 0 ? (int)w->y : -1;
    if (x < 0 || y < 0) {
      int sw = 0, sh = 0;
      if (jc_gui_screen_size(&sw, &sh) && sw > 0) { x = (sw - width) / 2; y = (sh - height) / 2; }
      else { x = 0; y = 0; }
    }
    w->native_win = jc_gui_window_create(title ? title : "JavaFX", x, y, width, height,
                                         w->resizable ? 1 : 0, 0);
    if (w->native_win > 0 && w->native_win <= JC_GUI_MAX_WINDOWS)
      g_fx_native_windows[w->native_win] = o;
  }
  if (w->native_win) {
    int width = (int)(w->w > 0 ? w->w : 300);
    int height = (int)(w->h > 0 ? w->h : 200);
    jc_gui_window_move(w->native_win, (int)w->x, (int)w->y);
    jc_gui_window_resize(w->native_win, width, height);
    jc_gui_window_show(w->native_win, 1);
    w->native_dirty = 1;
  }
}

static void fx_native_present(int64_t o) {
  if (!o || !fx_gui_active()) return;
  fx_win *w = fx_win_of(o);
  if (!w->native_win || !w->scene) return;
  fx_scene *s = fx_scene_of(w->scene);
  int32_t width = (int32_t)(s->w > 0 ? s->w : (w->w > 0 ? w->w : 300));
  int32_t height = (int32_t)(s->h > 0 ? s->h : (w->h > 0 ? w->h : 200));
  if (width <= 0) width = 1;
  if (height <= 0) height = 1;
  if (w->w <= 0) w->w = width;
  if (w->h <= 0) w->h = height;
  if (s->w <= 0) s->w = width;
  if (s->h <= 0) s->h = height;
  uint32_t *pix = (uint32_t *)GC_MALLOC_ATOMIC(sizeof(uint32_t) * (size_t)width * (size_t)height);
  if (!pix) return;
  uint32_t bg = fx_paint_argb(s->fill);
  for (int32_t i = 0; i < width * height; i++) pix[i] = bg;
  if (s->root) {
    fx_layout_node(s->root, width, height);
    fx_render_node(s->root, pix, width, height, 0, 0, 1.0);
  }
  jc_gui_window_present(w->native_win, pix, width, height);
  w->native_dirty = 0;
  w->native_last_render = jc_gui_now_ms();
}

static int64_t fx_find_native_stage(int id) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS) return 0;
  return g_fx_native_windows[id];
}

static int64_t fx_hit_node(int64_t o, double x, double y, double ox, double oy) {
  if (!o) return 0;
  fx_node *n = fx_node_of(o);
  if (!n->visible) return 0;
  double nx = ox + n->x + n->layout_x + n->tx;
  double ny = oy + n->y + n->layout_y + n->ty;
  if (n->children) {
    for (int32_t i = jc_list_size(n->children) - 1; i >= 0; i--) {
      int64_t hit = fx_hit_node(jc_list_get(n->children, i), x, y, nx, ny);
      if (hit) return hit;
    }
  }
  if (n->w > 0 && n->h > 0 && x >= nx && y >= ny && x < nx + n->w && y < ny + n->h)
    return o;
  return 0;
}

static int64_t fx_key_static_obj(int32_t keycode) {
  if (keycode >= 'A' && keycode <= 'Z') return jc_fx_static_obj(119 + keycode - 'A');
  if (keycode >= '0' && keycode <= '9') return jc_fx_static_obj(145 + keycode - '0');
  switch (keycode) {
    case 10: case 13: return jc_fx_static_obj(102);
    case 27: return jc_fx_static_obj(103);
    case 32: return jc_fx_static_obj(104);
    case 9: return jc_fx_static_obj(105);
    case 8: return jc_fx_static_obj(106);
    case 127: return jc_fx_static_obj(107);
    case 37: return jc_fx_static_obj(108);
    case 39: return jc_fx_static_obj(109);
    case 38: return jc_fx_static_obj(110);
    case 40: return jc_fx_static_obj(111);
    case 36: return jc_fx_static_obj(112);
    case 35: return jc_fx_static_obj(113);
    case 33: return jc_fx_static_obj(114);
    case 34: return jc_fx_static_obj(115);
    case 16: return jc_fx_static_obj(116);
    case 17: return jc_fx_static_obj(117);
    case 18: return jc_fx_static_obj(118);
    default: return 0;
  }
}

static void fx_fire_native_mouse(int64_t stage, const jc_gui_event *gev, int32_t type_idx, int32_t op) {
  fx_win *w = fx_win_of(stage);
  if (!w->scene) return;
  fx_scene *s = fx_scene_of(w->scene);
  int64_t target = s->root ? fx_hit_node(s->root, (double)gev->x, (double)gev->y, 0, 0) : 0;
  if (!target) target = s->root;
  if (!target) return;
  int64_t ev = new_obj("javafx/scene/input/MouseEvent");
  fx_event *e = fx_event_of(ev);
  e->source = target; e->target = target;
  e->event_type = jc_fx_static_obj(type_idx);
  e->x = (double)gev->x; e->y = (double)gev->y;
  e->click_count = gev->click_count > 0 ? gev->click_count : (op == 126 ? 1 : 0);
  e->button = gev->button == 1 ? jc_fx_static_obj(69) :
              gev->button == 2 ? jc_fx_static_obj(70) :
              gev->button == 3 ? jc_fx_static_obj(71) : jc_fx_static_obj(68);
  e->primary = gev->button == 1;
  e->shift = (gev->state & 1) != 0; e->ctrl = (gev->state & 2) != 0;
  e->alt = (gev->state & 8) != 0;
  fx_node_event_by_op(target, op, ev);
  if (op == 126) {
    const char *cn = cls_name(target);
    if (strstr(cn, "Button") || strstr(cn, "CheckBox") || strstr(cn, "ToggleButton") ||
        strstr(cn, "RadioButton") || strstr(cn, "Hyperlink")) {
      fx_node *tn = fx_node_of(target);
      if (strstr(cn, "CheckBox") || strstr(cn, "ToggleButton") || strstr(cn, "RadioButton")) {
        tn->selected = !tn->selected;
        fx_sync_bool_prop(tn, tn->selected_prop, tn->selected);
      }
      if (tn->on_action) {
        int64_t aev = fx_make_action_event(target);
        fx_node_event_by_op(target, 125, aev);
      }
    }
  }
  if (s->on_mouse && op == 126) fx_invoke_handler(s->on_mouse, ev);
  w->native_dirty = 1;
}

static void fx_fire_native_key(int64_t stage, const jc_gui_event *gev, int32_t type_idx, int32_t op) {
  fx_win *w = fx_win_of(stage);
  if (!w->scene) return;
  fx_scene *s = fx_scene_of(w->scene);
  int64_t target = s->focus_owner ? s->focus_owner : s->root;
  int64_t ev = new_obj("javafx/scene/input/KeyEvent");
  fx_event *e = fx_event_of(ev);
  e->source = target ? target : stage;
  e->target = target ? target : stage;
  e->event_type = jc_fx_static_obj(type_idx);
  e->code = fx_key_static_obj(gev->keycode);
  if (gev->codepoint > 0) {
    char buf[8]; int n = 0; uint32_t cp = gev->codepoint;
    if (cp < 0x80) buf[n++] = (char)cp;
    else if (cp < 0x800) { buf[n++] = (char)(0xC0 | (cp >> 6)); buf[n++] = (char)(0x80 | (cp & 0x3f)); }
    else { buf[n++] = (char)(0xE0 | (cp >> 12)); buf[n++] = (char)(0x80 | ((cp >> 6) & 0x3f)); buf[n++] = (char)(0x80 | (cp & 0x3f)); }
    buf[n] = 0; e->text = S(buf);
  }
  e->shift = (gev->state & 1) != 0; e->ctrl = (gev->state & 2) != 0;
  e->alt = (gev->state & 8) != 0;
  if (target) fx_node_event_by_op(target, op, ev);
  if (s->on_key) fx_invoke_handler(s->on_key, ev);
  w->native_dirty = 1;
}

static void fx_native_pump(void) {
  if (!fx_gui_active()) return;
  jc_gui_event ev;
  for (int i = 0; i < 64; i++) {
    if (!jc_gui_poll_event(&ev)) break;
    int64_t stage = fx_find_native_stage(ev.window);
    if (!stage) continue;
    fx_win *w = fx_win_of(stage);
    switch (ev.type) {
      case JC_GUI_EVENT_WINDOW_CLOSE: {
        int64_t cev = new_obj("javafx/stage/WindowEvent");
        fx_event *ce = fx_event_of(cev);
        ce->source = stage; ce->target = stage;
        ce->event_type = jc_fx_static_obj(170);
        if (w->on_close) fx_invoke_handler(w->on_close, cev);
        if (!ce->consumed) jc_fx_stage_hide(stage);
        break;
      }
      case JC_GUI_EVENT_WINDOW_RESIZE:
        if (ev.width > 0 && ev.height > 0) {
          w->w = ev.width; w->h = ev.height;
          if (w->scene) { fx_scene *s = fx_scene_of(w->scene); s->w = ev.width; s->h = ev.height; }
          w->native_dirty = 1;
        }
        break;
      case JC_GUI_EVENT_MOUSE_DOWN:
        fx_fire_native_mouse(stage, &ev, 160, 127);
        break;
      case JC_GUI_EVENT_MOUSE_UP:
        fx_fire_native_mouse(stage, &ev, 161, 128);
        fx_fire_native_mouse(stage, &ev, 159, 126);
        break;
      case JC_GUI_EVENT_MOUSE_MOVE:
        fx_fire_native_mouse(stage, &ev, 164, 136);
        break;
      case JC_GUI_EVENT_KEY_DOWN:
        fx_fire_native_key(stage, &ev, 156, 129);
        break;
      case JC_GUI_EVENT_KEY_UP:
        fx_fire_native_key(stage, &ev, 157, 130);
        break;
      case JC_GUI_EVENT_CHAR:
        fx_fire_native_key(stage, &ev, 158, 138);
        break;
      case JC_GUI_EVENT_WINDOW_EXPOSE:
        w->native_dirty = 1;
        break;
      default:
        break;
    }
  }
  int64_t now = jc_gui_now_ms();
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
    int64_t stage = g_fx_native_windows[i];
    if (!stage) continue;
    fx_win *w = fx_win_of(stage);
    if (w->native_win && w->showing && (w->native_dirty || now - w->native_last_render > 100))
      fx_native_present(stage);
  }
}

/* ------------------------------------------------ application / platform */
void jc_fx_app_init(int64_t o) { (void)o; }
static int32_t g_fx_exit;
static void fx_run_app(jc_class *caller, int64_t args) {
  (void)args;
  if (!caller) return;
  int64_t app = (int64_t)(intptr_t)jc_alloc(caller);
  int64_t out = 0;
  void *init = jc_reflect_method_fn(caller, "init", "()V");
  if (init) {
    int64_t av[1] = {app};
    if (jc_call_with_loader_caught(caller, init, av, 1, &out) != 0 && out) jc_throw(out);
  }
  int64_t stage = new_obj("javafx/stage/Stage");
  jc_fx_stage_init(stage);
  void *start = jc_reflect_method_fn(caller, "start", "(Ljavafx/stage/Stage;)V");
  if (start) {
    int64_t av[2] = {app, stage};
    if (jc_call_with_loader_caught(caller, start, av, 2, &out) != 0 && out) jc_throw(out);
  }
  while (!g_fx_exit && fx_gui_active()) {
    int any = 0;
    for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
      int64_t stage = g_fx_native_windows[i];
      if (stage && fx_win_of(stage)->showing && fx_win_of(stage)->native_win) { any = 1; break; }
    }
    if (!any) break;
    fx_native_pump();
    jc_sleep_ns(10 * 1000000ULL);
  }
  void *stop = jc_reflect_method_fn(caller, "stop", "()V");
  if (stop) {
    int64_t av[1] = {app};
    if (jc_call_with_loader_caught(caller, stop, av, 1, &out) != 0 && out) jc_throw(out);
  }
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
    int64_t stage = g_fx_native_windows[i];
    if (stage) fx_native_window_destroy(stage);
  }
  g_fx_exit = 1;
}
void jc_fxlaunch(int64_t args, jc_class *caller) { fx_run_app(caller, args); }
void jc_fx_launch_class(int64_t cls, int64_t args) {
  jc_class *caller = jc_is_class_object(cls) ? (jc_class *)(intptr_t)cls : NULL;
  fx_run_app(caller, args);
}
void jc_fx_platform_run_later(int64_t runnable) {
  if (!runnable) return;
  int64_t av[1] = {runnable};
  fx_call_cb_void(runnable, "java/lang/Runnable", "run", "()V", NULL, 0);
  (void)av;
}
void jc_fx_platform_exit(void) { g_fx_exit = 1; }
int32_t jc_fx_platform_is_fx(void) { return 1; }

/* -------------------------------------------------------------- collections */
int64_t jc_fx_list_new(void) { return fx_new_list(); }
int64_t jc_fx_list_new_arr(int64_t arr) { return fx_list_with_arr(arr); }
int64_t jc_fx_list_new_coll(int64_t coll) {
  int64_t l = fx_new_list();
  if (coll) jc_list_addAll(l, coll);
  return l;
}
int64_t jc_fx_list_singleton(int64_t item) {
  int64_t l = fx_new_list(); jc_list_add(l, item); return l;
}
int64_t jc_fx_list_unmodifiable(int64_t l) { return l; }
int64_t jc_fx_map_new(void) { return fx_new_map(); }
int64_t jc_fx_set_new(void) { return fx_new_set(); }
int64_t jc_fx_set_new_arr(int64_t arr) {
  int64_t s = fx_new_set();
  if (arr) { int32_t n = arr_len(arr); for (int32_t i = 0; i < n; i++) jc_set_add(s, arr_get(arr, i)); }
  return s;
}
int32_t jc_fx_list_add_dispatch(int64_t l, int64_t v) { return jc_list_add(l, v); }
void jc_fx_list_add_at_dispatch(int64_t l, int64_t i, int32_t idx) { jc_list_add_at(l, idx, i); }
int32_t jc_fx_list_addall_dispatch(int64_t l, int64_t coll) { return jc_list_addAll(l, coll); }
int32_t jc_fx_list_addall_arr_dispatch(int64_t l, int64_t arr) {
  if (!l || !arr) return 0;
  int32_t n = arr_len(arr);
  if (n == 0) return 0;
  for (int32_t i = 0; i < n; i++) jc_list_add(l, arr_get(arr, i));
  return 1;
}
int64_t jc_fx_list_get_dispatch(int64_t l, int32_t i) { return jc_list_get(l, i); }
int64_t jc_fx_list_set_dispatch(int64_t l, int64_t v, int32_t i) { return jc_list_set(l, i, v); }
int64_t jc_fx_list_remove_at_dispatch(int64_t l, int32_t i) { return jc_list_remove_at(l, i); }
int32_t jc_fx_list_remove_obj_dispatch(int64_t l, int64_t v) { return jc_list_remove_obj(l, v); }
int32_t jc_fx_list_size_dispatch(int64_t l) { return jc_list_size(l); }
int32_t jc_fx_list_isempty_dispatch(int64_t l) { return jc_list_size(l) == 0; }
void jc_fx_list_clear_dispatch(int64_t l) { jc_list_clear(l); }
int32_t jc_fx_list_contains_dispatch(int64_t l, int64_t v) { return jc_list_contains(l, v); }
int32_t jc_fx_list_indexof_dispatch(int64_t l, int64_t v) { return jc_list_index_of(l, v); }
int64_t jc_fx_list_iterator_dispatch(int64_t l) { return jc_list_iterator(l); }
int64_t jc_fx_list_toarray_dispatch(int64_t l) {
  int64_t a = new_array_ref("[Ljava/lang/Object;", jc_list_size(l));
  for (int32_t i = 0; i < arr_len(a); i++) arr_set(a, i, jc_list_get(l, i));
  return a;
}
int64_t jc_fx_map_put_dispatch(int64_t m, int64_t k, int64_t v) { return jc_map_put(m, k, v); }
int64_t jc_fx_map_get_dispatch(int64_t m, int64_t k) { return jc_map_get(m, k); }
int64_t jc_fx_map_remove_dispatch(int64_t m, int64_t k) { return jc_map_remove(m, k); }
int32_t jc_fx_map_contains_dispatch(int64_t m, int64_t k) { return jc_map_contains(m, k); }
int32_t jc_fx_map_size_dispatch(int64_t m) { return jc_map_size(m); }
int32_t jc_fx_map_isempty_dispatch(int64_t m) { return jc_map_size(m) == 0; }
void jc_fx_map_clear_dispatch(int64_t m) { jc_map_clear(m); }
int64_t jc_fx_map_keyset_dispatch(int64_t m) { return jc_map_keySet(m); }
int32_t jc_fx_set_add_dispatch(int64_t s, int64_t v) { return jc_set_add(s, v); }
int32_t jc_fx_set_remove_dispatch(int64_t s, int64_t v) { return jc_set_remove(s, v); }
int32_t jc_fx_set_contains_dispatch(int64_t s, int64_t v) { return jc_set_contains(s, v); }
int32_t jc_fx_set_size_dispatch(int64_t s) { return jc_set_size(s); }
int32_t jc_fx_set_isempty_dispatch(int64_t s) { return jc_set_size(s) == 0; }
void jc_fx_set_clear_dispatch(int64_t s) { jc_set_clear(s); }
int64_t jc_fx_set_iterator_dispatch(int64_t s) { return jc_set_iterator(s); }
int64_t jc_fx_bindings_concat(int64_t arr) {
  int64_t p = new_obj("javafx/beans/property/SimpleStringProperty");
  jc_fx_prop_init_v(p, 0, 1);
  int64_t l = fx_new_list();
  int32_t total = 0;
  if (arr) {
    int32_t n = arr_len(arr);
    for (int32_t i = 0; i < n; i++) {
      int64_t item = arr_get(arr, i);
      int64_t s = 0;
      if (item && strstr(cls_name(item), "Property")) s = jc_fx_prop_get_value(item);
      else if (item && !class_name_is(item, "java/lang/String")) s = jc_obj_toString(item);
      else s = item;
      if (s) { char *u = U(s); total += (int32_t)strlen(u); }
      jc_list_add(l, s);
    }
  }
  char *buf = (char *)GC_MALLOC((size_t)total + 1);
  size_t pos = 0;
  int32_t n = jc_list_size(l);
  for (int32_t i = 0; i < n; i++) {
    int64_t s = jc_list_get(l, i);
    if (!s) continue;
    const char *u = U(s);
    size_t len = strlen(u);
    memcpy(buf + pos, u, len); pos += len;
  }
  buf[pos] = 0;
  jc_fx_prop_set_o(p, S(buf));
  return p;
}

/* --------------------------------------------------------------- animation */
int64_t jc_fx_duration_new(int64_t ms) { (void)ms; int64_t o = new_obj("javafx/animation/Duration"); *(int64_t *)((char *)(intptr_t)o + 8) = ms; return o; }
int64_t jc_fx_duration_seconds(int64_t s) { return jc_fx_duration_new((int64_t)(bits_d(s) * 1000.0)); }
int64_t jc_fx_duration_minutes(int64_t m) { return jc_fx_duration_new((int64_t)(bits_d(m) * 60000.0)); }
int64_t jc_fx_toggle_group_toggles(int64_t o) { fx_node *n = fx_node_of(o); if (!n->items) n->items = fx_new_list(); return n->items; }
int64_t jc_fx_toggle_group_selected(int64_t o) { return fx_node_of(o)->selection; }
void jc_fx_toggle_group_select(int64_t o, int64_t toggle) {
  fx_node *g = fx_node_of(o);
  if (g->items) {
    int32_t n = jc_list_size(g->items);
    for (int32_t i = 0; i < n; i++) {
      int64_t t = jc_list_get(g->items, i);
      fx_node *tn = fx_node_of(t);
      int32_t sel = t == toggle;
      tn->selected = sel;
      fx_sync_bool_prop(tn, tn->selected_prop, sel);
    }
  }
  g->selection = toggle;
}

/* ------------------------------------------------------------- no-op shims */
void jc_fx_noop0(void) {}
void jc_fx_noop_obj(int64_t o) { (void)o; }
int64_t jc_fx_noop_i64(int64_t o) { (void)o; return 0; }
int64_t jc_fx_noop_str(int64_t o) { (void)o; return S(""); }
void jc_fx_noop_o(int64_t o) { (void)o; }
void jc_fx_noop_d(int64_t o, int64_t a) { (void)o; (void)a; }
void jc_fx_noop_i(int64_t o, int32_t a) { (void)o; (void)a; }
void jc_fx_noop_i_stat(int32_t a) { (void)a; }
void jc_fx_noop_dd(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }
void jc_fx_noop_oo(int64_t o, int64_t a, int64_t b) { (void)o; (void)a; (void)b; }
void jc_fx_noop_odd(int64_t o, int64_t a, int64_t b, int64_t c) { (void)o; (void)a; (void)b; (void)c; }
void jc_fx_noop_ooo(int64_t o, int64_t a, int64_t b, int64_t c) { (void)o; (void)a; (void)b; (void)c; }
void jc_fx_noop_dd3o(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d) { (void)o;(void)a;(void)b;(void)c;(void)d; }
void jc_fx_noop_dd4o(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e) { (void)o;(void)a;(void)b;(void)c;(void)d;(void)e; }
void jc_fx_noop_dd6(int64_t o, int64_t a, int64_t b, int64_t c, int64_t d, int64_t e, int64_t f) { (void)o;(void)a;(void)b;(void)c;(void)d;(void)e;(void)f; }
