/* W8 AWT peers, event loop, fonts, images, clipboard and printing.
 * Portable headless implementation with a single in-process raster backend. */
#include "jc.h"
#include "jc_awt_ops.h"
#include "jc_gui.h"
#include "jc_font.h"

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------- helpers */
void jc_evt_init(int64_t o, int64_t source);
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
static int seq(int64_t a, const char *s) {
  if (!a || !s) return 0;
  char *u = U(a);
  int r = strcmp(u, s) == 0;
  return r;
}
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
static void *state16(int64_t o, size_t sz) { return state_at(o, 16, sz); }
static void *peek8(int64_t o) {
  if (o == 0) return NULL;
  return *(void **)((char *)(intptr_t)o + 8);
}
static void *peek16(int64_t o) {
  if (o == 0) return NULL;
  return *(void **)((char *)(intptr_t)o + 16);
}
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
static int32_t arr_i(int64_t a, int32_t i) {
  if (!a) return 0;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return 0;
  if (ar->elem_size == 4) return *(int32_t *)(ar->data + (size_t)i * 4);
  return (int32_t)*(int64_t *)(ar->data + (size_t)i * (size_t)ar->elem_size);
}
static void arr_i_set(int64_t a, int32_t i, int32_t v) {
  if (!a) return;
  jc_array *ar = (jc_array *)(intptr_t)a;
  if (i < 0 || i >= ar->length) return;
  if (ar->elem_size == 4) *(int32_t *)(ar->data + (size_t)i * 4) = v;
  else *(int64_t *)(ar->data + (size_t)i * (size_t)ar->elem_size) = v;
}
static int64_t new_list(void) {
  int64_t l = new_obj("java/util/ArrayList");
  if (l) jc_list_init(l);
  return l;
}
static int64_t new_map(void) {
  int64_t m = new_obj("java/util/HashMap");
  if (m) jc_map_init(m);
  return m;
}
static int64_t boxi(int32_t v) { return jc_box(jc_class_for_name("java/lang/Integer"), v); }
static int64_t boxl(int64_t v) { return jc_box(jc_class_for_name("java/lang/Long"), v); }

static double bits_d(int64_t b) { double d; memcpy(&d, &b, 8); return d; }
static int64_t d_bits(double d) { int64_t b; memcpy(&b, &d, 8); return b; }
static float bits_f(int64_t b) { float f; uint32_t u = (uint32_t)b; memcpy(&f, &u, 4); return f; }
static int64_t f_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return (int64_t)(uint64_t)u; }

static int32_t is_headless(void) {
  int64_t v = jc_system_getProperty(S("java.awt.headless"));
  if (v == 0) return 1;
  char *u = U(v);
  return !(strcmp(u, "false") == 0 || strcmp(u, "FALSE") == 0);
}
static void throw_headless(void) {
  throw_cls("java/awt/HeadlessException", NULL);
}

static int native_gui_active(void);
static void awt_native_pump(void);
static void awt_native_window_sync(int64_t o);
static void awt_native_window_hide(int64_t o);
static void awt_native_window_destroy(int64_t o);
static void awt_native_window_render(int64_t o);
static void awt_native_mark_dirty(int64_t o);
static void awt_native_bounds_changed(int64_t o);

static int swing_action_listener_call(int64_t target, int64_t ev);

/* Invoke an interface/class callback via itab. args excludes receiver. */
static int64_t call_cb(int64_t target, const char *iface, const char *name,
                       const char *desc, const int64_t *args, int32_t nargs, int32_t *failed) {
  if (failed) *failed = 0;
  if (!target) return 0;
  jc_class *ik = jc_class_for_name(iface);
  if (!ik) return 0;
  void *fn = jc_itab_lookup_opt(jc_class_of(target), ik, name, desc);
  if (!fn) fn = jc_reflect_method_fn(jc_class_of(target), name, desc);
  if (!fn) {
    if (strcmp(name, "actionPerformed") == 0 &&
        strcmp(desc, "(Ljava/awt/event/ActionEvent;)V") == 0) {
      for (jc_class *k = jc_class_of(target); k; k = k->super) {
        if (k->name && strcmp(k->name, "javax/swing/AbstractAction") == 0) {
          if (swing_action_listener_call(target, args ? args[0] : 0)) return 0;
          break;
        }
      }
    }
    return 0;
  }
  int64_t argv[8] = {0, 0, 0, 0, 0, 0, 0, 0};
  argv[0] = target;
  for (int32_t i = 0; i < nargs && i < 7; i++) argv[i + 1] = args ? args[i] : 0;
  int64_t out = 0;
  int rc = jc_call_with_loader_caught(jc_class_of(target), fn, argv, nargs + 1, &out);
  if (rc != 0) {
    if (failed) *failed = 1;
    return 0;
  }
  return out;
}

/* ------------------------------------------------------------- events */
typedef struct awt_event {
  int64_t source;
  int64_t command;
  int64_t when;
  int32_t id;
  int32_t modifiers;
  int32_t x, y;
  int32_t clickCount, button;
  int32_t keyCode, keyChar, keyLocation;
  int32_t scrollAmount, scrollType, wheelRotation;
  int32_t oldState, newState, changeFlags;
  int32_t consumed, temporary, valueAdjusting, stateChange;
  int32_t adjustmentType;
  int32_t flags;
  double preciseWheel;
  int64_t arg;
  int64_t arg2;
  int64_t arg3;
  int64_t arg4;
} awt_event;

static awt_event *ev_of(int64_t o) {
  return (awt_event *)state16(o, sizeof(awt_event));
}
static int64_t mk_event(const char *cls, int64_t source, int32_t id) {
  int64_t e = new_obj(cls);
  awt_event *ev = ev_of(e);
  ev->source = source;
  ev->id = id;
  ev->when = (int64_t)time(NULL) * 1000;
  jc_evt_init(e, source);
  return e;
}

/* ------------------------------------------------------------ clipboard */
typedef struct awt_flavor {
  int64_t mime;
  int64_t human;
  int64_t repCls;
} awt_flavor;

typedef struct awt_clip {
  int64_t name;
  int64_t contents;
  int64_t owner;
  int64_t listeners;
} awt_clip;

typedef struct awt_comp awt_comp;
static awt_comp *comp_of(int64_t o);

/* --------------------------------------------------------------- queue */
typedef struct awt_node {
  int64_t event;
  struct awt_node *next;
} awt_node;
typedef struct awt_wait {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  int32_t done;
  int32_t init;
} awt_wait;
typedef struct awt_eq {
  pthread_mutex_t mu;
  pthread_cond_t cv;
  awt_node *head;
  awt_node *tail;
  awt_node *peek;
  int32_t init;
  int32_t alive;
  int64_t current;
  int64_t last_time;
} awt_eq;

static int64_t g_system_eq = 0;
static int64_t g_current_event = 0;
static int64_t g_most_recent_time = 0;
static pthread_t g_edt;
static volatile int g_edt_started = 0;
static volatile int g_edt_ready = 0;
static pthread_mutex_t g_edt_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_edt_cv = PTHREAD_COND_INITIALIZER;

static awt_eq *eq_of(int64_t o) {
  awt_eq *q = (awt_eq *)state8(o, sizeof(awt_eq));
  if (!q->init) {
    pthread_mutex_init(&q->mu, NULL);
    pthread_cond_init(&q->cv, NULL);
    q->init = 1;
    q->alive = 1;
  }
  return q;
}
static void eq_push_locked(awt_eq *q, int64_t ev) {
  awt_node *n = (awt_node *)GC_MALLOC(sizeof(awt_node));
  n->event = ev;
  n->next = NULL;
  if (q->tail) q->tail->next = n;
  else q->head = n;
  q->tail = n;
  jc_cond_signal(&q->cv);
}

static void dispatch_event_obj(int64_t ev);

static void *edt_main(void *arg) {
  (void)arg;
  jc_stack_init_current();
  jc_safepoint_register_current();
  jc_thread_current_mark_daemon();
  g_edt = pthread_self();
  __atomic_store_n(&g_edt_started, 1, __ATOMIC_RELEASE);
  pthread_mutex_lock(&g_edt_mu);
  g_edt_ready = 1;
  jc_cond_broadcast(&g_edt_cv);
  pthread_mutex_unlock(&g_edt_mu);
  for (;;) {
    awt_native_pump();
    awt_eq *q = eq_of(g_system_eq);
    pthread_mutex_lock(&q->mu);
    while (!q->head) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      ts.tv_nsec += 10 * 1000 * 1000;
      if (ts.tv_nsec >= 1000 * 1000 * 1000) { ts.tv_sec++; ts.tv_nsec -= 1000 * 1000 * 1000; }
      jc_cond_timedwait(&q->cv, &q->mu, &ts);
      if (!q->head) {
        pthread_mutex_unlock(&q->mu);
        awt_native_pump();
        pthread_mutex_lock(&q->mu);
      }
    }
    awt_node *n = q->head;
    q->head = n->next;
    if (!q->head) q->tail = NULL;
    pthread_mutex_unlock(&q->mu);
    int64_t ev = n->event;
    g_current_event = ev;
    dispatch_event_obj(ev);
    g_current_event = 0;
    awt_event *e = (awt_event *)peek16(ev);
    if (e && e->arg3) {
      awt_wait *w = (awt_wait *)(intptr_t)e->arg3;
      pthread_mutex_lock(&w->mu);
      w->done = 1;
      jc_cond_signal(&w->cv);
      pthread_mutex_unlock(&w->mu);
    }
  }
  return NULL;
}
static void edt_ensure(void) {
  if (__atomic_load_n(&g_edt_started, __ATOMIC_ACQUIRE)) return;
  pthread_mutex_lock(&g_edt_mu);
  if (!g_edt_started) {
    pthread_t t;
#ifndef JC_NO_GC
    int rc = GC_pthread_create(&t, NULL, edt_main, NULL);
#else
    int rc = pthread_create(&t, NULL, edt_main, NULL);
#endif
    if (rc == 0) {
      while (!g_edt_ready) jc_cond_wait(&g_edt_cv, &g_edt_mu);
      g_edt = t;
      pthread_detach(t);
    }
  }
  pthread_mutex_unlock(&g_edt_mu);
}
static int64_t system_eq(void) {
  if (!g_system_eq) {
    g_system_eq = new_obj("java/awt/EventQueue");
    eq_of(g_system_eq);
  }
  return g_system_eq;
}
static void eq_post(int64_t qo, int64_t ev) {
  if (!ev) jc_throw_null();
  awt_eq *q = eq_of(qo);
  g_most_recent_time = (int64_t)time(NULL) * 1000;
  pthread_mutex_lock(&q->mu);
  eq_push_locked(q, ev);
  pthread_mutex_unlock(&q->mu);
  if (qo == g_system_eq) edt_ensure();
}
static int64_t eq_pop_block(int64_t qo) {
  awt_eq *q = eq_of(qo);
  for (;;) {
    pthread_mutex_lock(&q->mu);
    if (!q->head) {
      struct timespec ts;
      clock_gettime(CLOCK_REALTIME, &ts);
      ts.tv_nsec += 10 * 1000 * 1000;
      if (ts.tv_nsec >= 1000 * 1000 * 1000) { ts.tv_sec++; ts.tv_nsec -= 1000 * 1000 * 1000; }
      jc_cond_timedwait(&q->cv, &q->mu, &ts);
    }
    if (q->head) {
      awt_node *n = q->head;
      q->head = n->next;
      if (!q->head) q->tail = NULL;
      pthread_mutex_unlock(&q->mu);
      return n->event;
    }
    pthread_mutex_unlock(&q->mu);
    awt_native_pump();
  }
}
static int64_t eq_peek(int64_t qo, int32_t want) {
  awt_eq *q = eq_of(qo);
  pthread_mutex_lock(&q->mu);
  int64_t found = 0;
  for (awt_node *n = q->head; n; n = n->next) {
    if (want == 0) { found = n->event; break; }
    awt_event *e = (awt_event *)peek16(n->event);
    if (e && e->id == want) { found = n->event; break; }
  }
  pthread_mutex_unlock(&q->mu);
  return found;
}

/* --------------------------------------------------------- component/state */
struct awt_comp {
  int64_t name;
  int64_t parent;
  int32_t x, y, w, h;
  int32_t visible, enabled, showing, focusable, focusOwner, valid;
  int32_t displayable, lightweight, opaque, is_container;
  int32_t modal, resizable, undecorated, active, multipleMode, editable;
  int32_t echoSet, alignment, rows, columns, selectedIndex, visibleRows;
  int32_t orientation, mode, scrollValue, scrollMin, scrollMax, scrollVisible, unitInc, blockInc;
  int32_t state, extendedState, defaultCloseOperation;
  int32_t selStart, selEnd, echoChar;
  int32_t prefW, prefH, prefSet, minW, minH, minSet, maxW, maxH, maxSet;
  int64_t fg, bg, font, cursor;
  int64_t layout;
  int64_t listeners;
  int64_t components;
  int64_t owner, title, iconImage, menuBar;
  int64_t text, actionCommand, group, items, selected;
  int64_t backbuffer;
  int64_t shortcut;
  int64_t actionListeners;
  int64_t dropTarget;
  int64_t self;
  int32_t native_win;
  int32_t native_dirty;
  int64_t native_last_render;
  void *swing;
};
static awt_comp *comp_of(int64_t o) {
  awt_comp *c = (awt_comp *)state8(o, sizeof(awt_comp));
  if (!c->visible && !c->displayable && c->listeners == 0) {
    /* freshly zeroed: defaults are set by constructors */
  }
  return c;
}
static void comp_init(int64_t o, int32_t is_container, int32_t lightweight) {
  awt_comp *c = comp_of(o);
  c->self = o;
  c->visible = 1;
  c->enabled = 1;
  c->valid = 1;
  c->focusable = 1;
  c->lightweight = lightweight;
  c->is_container = is_container;
  c->alignment = 1;
  c->opaque = is_container;
  c->listeners = new_map();
  if (is_container) {
    c->components = new_list();
  }
  c->fg = new_obj("java/awt/Color");
  if (c->fg) *(int32_t *)((char *)(intptr_t)c->fg + 8) = (int32_t)0xff000000;
  c->bg = new_obj("java/awt/Color");
  if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = (int32_t)0xffc0c0c0;
}
static int64_t comp_listeners(awt_comp *c, const char *iface, int32_t create) {
  if (!c->listeners) c->listeners = new_map();
  int64_t key = S(iface);
  int64_t l = jc_map_get(c->listeners, key);
  if (!l && create) {
    l = new_list();
    jc_map_put(c->listeners, key, l);
  }
  return l;
}
static void comp_add_listener(int64_t o, const char *iface, int64_t listener) {
  if (!listener) return;
  awt_comp *c = comp_of(o);
  int64_t l = comp_listeners(c, iface, 1);
  jc_list_add(l, listener);
}
static void comp_remove_listener(int64_t o, const char *iface, int64_t listener) {
  awt_comp *c = comp_of(o);
  int64_t l = comp_listeners(c, iface, 0);
  if (!l) return;
  for (int32_t i = 0; i < jc_list_size(l); i++) {
    if (jc_list_get(l, i) == listener) { jc_list_remove_at(l, i); return; }
  }
}
static int64_t comp_get_listeners(int64_t o, const char *iface, const char *arr) {
  awt_comp *c = comp_of(o);
  int64_t l = comp_listeners(c, iface, 0);
  int32_t n = l ? jc_list_size(l) : 0;
  int64_t a = new_array_ref(arr, n);
  for (int32_t i = 0; i < n; i++) arr_set(a, i, jc_list_get(l, i));
  return a;
}
static void dispatch_listeners(int64_t comp, const char *iface, const char *method,
                               const char *desc, int64_t ev) {
  awt_comp *c = comp_of(comp);
  int64_t l = comp_listeners(c, iface, 0);
  if (!l) return;
  int32_t n = jc_list_size(l);
  for (int32_t i = 0; i < n; i++) {
    int64_t listener = jc_list_get(l, i);
    int64_t av[1] = {ev};
    call_cb(listener, iface, method, desc, av, 1, NULL);
  }
}

static int64_t default_font(void);
static int64_t default_font_obj(void) {
  static int64_t f = 0;
  if (!f) {
    f = new_obj("java/awt/Font");
    if (f) {
      int64_t *st = (int64_t *)state8(f, 24);
      st[0] = S("Dialog");
      ((int32_t *)((char *)st + 8))[0] = 0;
      ((int32_t *)((char *)st + 12))[0] = 12;
    }
  }
  return f;
}
static int64_t default_font(void) { return default_font_obj(); }

static void dnd_handle_mouse_event(int64_t src, int64_t ev);
static void dispatch_event_obj(int64_t ev) {
  if (!ev) return;
  awt_event *e = (awt_event *)peek16(ev);
  if (!e) return;
  int64_t src = e->source;
  int32_t id = e->id;
  if (id == 1200) { /* InvocationEvent */
    if (e->arg) {
      call_cb(e->arg, "java/lang/Runnable", "run", "()V", NULL, 0, NULL);
    }
    return;
  }
  if (!src) return;
  jc_class *sk = jc_class_of(src);
  /* java.awt.Component.dispatchEvent is installed as a callback when possible */
  int64_t av[1] = {ev};
  int32_t failed = 0;
  int64_t r = call_cb(src, "java/awt/event/ActiveEvent", "dispatch", "()V", NULL, 0, &failed);
  (void)r; (void)av;
  if (strcmp(sk->name, "java/awt/Component") == 0 || (sk->super && strstr(sk->name, "awt/"))) {
    /* Direct dispatch below handles all standard AWT listener kinds. */
  }
  switch (id) {
    case 1001:
      dispatch_listeners(src, "java/awt/event/ActionListener", "actionPerformed",
                         "(Ljava/awt/event/ActionEvent;)V", ev);
      break;
    case 500: case 501: case 502: case 504: case 505: {
      const char *m = id == 500 ? "mouseClicked" : id == 501 ? "mousePressed" :
                      id == 502 ? "mouseReleased" : id == 504 ? "mouseEntered" : "mouseExited";
      dispatch_listeners(src, "java/awt/event/MouseListener", m,
                         "(Ljava/awt/event/MouseEvent;)V", ev);
      dnd_handle_mouse_event(src, ev);
      break;
    }
    case 503: case 506: {
      const char *m = id == 503 ? "mouseMoved" : "mouseDragged";
      dispatch_listeners(src, "java/awt/event/MouseMotionListener", m,
                         "(Ljava/awt/event/MouseEvent;)V", ev);
      dnd_handle_mouse_event(src, ev);
      break;
    }
    case 507:
      dispatch_listeners(src, "java/awt/event/MouseWheelListener", "mouseWheelMoved",
                         "(Ljava/awt/event/MouseWheelEvent;)V", ev);
      break;
    case 400: case 401: case 402: {
      const char *m = id == 400 ? "keyTyped" : id == 401 ? "keyPressed" : "keyReleased";
      dispatch_listeners(src, "java/awt/event/KeyListener", m,
                         "(Ljava/awt/event/KeyEvent;)V", ev);
      break;
    }
    case 1004: case 1005:
      dispatch_listeners(src, "java/awt/event/FocusListener",
                         id == 1004 ? "focusGained" : "focusLost",
                         "(Ljava/awt/event/FocusEvent;)V", ev);
      break;
    case 200: case 201: case 202: case 203: case 204: case 205: case 206: {
      const char *m = id == 200 ? "windowOpened" : id == 201 ? "windowClosing" :
                      id == 202 ? "windowClosed" : id == 203 ? "windowIconified" :
                      id == 204 ? "windowDeiconified" : id == 205 ? "windowActivated" : "windowDeactivated";
      dispatch_listeners(src, "java/awt/event/WindowListener", m,
                         "(Ljava/awt/event/WindowEvent;)V", ev);
      break;
    }
    case 207:
      dispatch_listeners(src, "java/awt/event/WindowStateListener", "windowStateChanged",
                         "(Ljava/awt/event/WindowEvent;)V", ev);
      break;
    case 208: case 209:
      dispatch_listeners(src, "java/awt/event/WindowFocusListener",
                         id == 208 ? "windowGainedFocus" : "windowLostFocus",
                         "(Ljava/awt/event/WindowEvent;)V", ev);
      break;
    case 300: case 301:
      dispatch_listeners(src, "java/awt/event/ContainerListener",
                         id == 300 ? "componentAdded" : "componentRemoved",
                         "(Ljava/awt/event/ContainerEvent;)V", ev);
      break;
    case 701:
      dispatch_listeners(src, "java/awt/event/ItemListener", "itemStateChanged",
                         "(Ljava/awt/event/ItemEvent;)V", ev);
      break;
    case 900:
      dispatch_listeners(src, "java/awt/event/TextListener", "textValueChanged",
                         "(Ljava/awt/event/TextEvent;)V", ev);
      break;
    case 601:
      dispatch_listeners(src, "java/awt/event/AdjustmentListener", "adjustmentValueChanged",
                         "(Ljava/awt/event/AdjustmentEvent;)V", ev);
      break;
    case 1400:
      dispatch_listeners(src, "java/awt/event/HierarchyListener", "hierarchyChanged",
                         "(Ljava/awt/event/HierarchyEvent;)V", ev);
      break;
    case 100: case 101: case 102: case 103: {
      const char *m = id == 100 ? "componentMoved" : id == 101 ? "componentResized" :
                      id == 102 ? "componentShown" : "componentHidden";
      dispatch_listeners(src, "java/awt/event/ComponentListener", m,
                         "(Ljava/awt/event/ComponentEvent;)V", ev);
      break;
    }
    default: break;
  }
}

/* ------------------------------------------------------------ geometry */
typedef struct awt_point2d { double x, y; } awt_point2d;
typedef struct awt_rect2d { double x, y, w, h; } awt_rect2d;
typedef struct awt_line2d { double x1, y1, x2, y2; } awt_line2d;
typedef struct awt_affine { double a, b, c, d, e, f; } awt_affine;
typedef struct awt_layout {
  int64_t map, target, aux;
  int32_t a, b, c, d, e, f;
} awt_layout;
typedef struct awt_image {
  int32_t w, h, type;
  uint32_t *pix;
  int64_t source;
} awt_image;
typedef struct awt_graphics {
  int64_t image;
  uint32_t *pix;
  int32_t w, h;
  int32_t clipX, clipY, clipW, clipH, hasClip;
  int32_t tx, ty;
  int32_t xorMode;
  int64_t xorColor;
  int64_t color, font, clipShape, paint, stroke, composite, transform;
  int64_t hints;
  int64_t printerJob;
  double xf[6];
  int32_t xfInit;
  int64_t background;
} awt_graphics;

static int32_t point_x(int64_t p) { return p ? (int32_t)*(int64_t *)((char *)(intptr_t)p + 8) : 0; }
static int32_t point_y(int64_t p) { return p ? (int32_t)*(int64_t *)((char *)(intptr_t)p + 16) : 0; }
static void set_point(int64_t p, int32_t x, int32_t y) {
  if (!p) return;
  *(int64_t *)((char *)(intptr_t)p + 8) = x;
  *(int64_t *)((char *)(intptr_t)p + 16) = y;
}
static int32_t dim_w(int64_t d) { return d ? (int32_t)*(int64_t *)((char *)(intptr_t)d + 8) : 0; }
static int32_t dim_h(int64_t d) { return d ? (int32_t)*(int64_t *)((char *)(intptr_t)d + 16) : 0; }
static void set_dim(int64_t d, int32_t w, int32_t h) {
  if (!d) return;
  *(int64_t *)((char *)(intptr_t)d + 8) = w;
  *(int64_t *)((char *)(intptr_t)d + 16) = h;
}
static void rect_get_i(int64_t r, int32_t *x, int32_t *y, int32_t *w, int32_t *h) {
  if (!r) { *x=*y=*w=*h=0; return; }
  *x = (int32_t)*(int64_t *)((char *)(intptr_t)r + 8);
  *y = (int32_t)*(int64_t *)((char *)(intptr_t)r + 16);
  *w = (int32_t)*(int64_t *)((char *)(intptr_t)r + 24);
  *h = (int32_t)*(int64_t *)((char *)(intptr_t)r + 32);
}
static void rect_set_i(int64_t r, int32_t x, int32_t y, int32_t w, int32_t h) {
  if (!r) return;
  *(int64_t *)((char *)(intptr_t)r + 8) = x;
  *(int64_t *)((char *)(intptr_t)r + 16) = y;
  *(int64_t *)((char *)(intptr_t)r + 24) = w;
  *(int64_t *)((char *)(intptr_t)r + 32) = h;
}
static int64_t new_point(int32_t x, int32_t y) { int64_t p = new_obj("java/awt/Point"); set_point(p,x,y); return p; }
static int64_t new_dim(int32_t w, int32_t h) { int64_t d = new_obj("java/awt/Dimension"); set_dim(d,w,h); return d; }
static int64_t new_rect(int32_t x, int32_t y, int32_t w, int32_t h) { int64_t r = new_obj("java/awt/Rectangle"); rect_set_i(r,x,y,w,h); return r; }

static void get_bounds_any(int64_t o, double *x, double *y, double *w, double *h) {
  *x=*y=*w=*h=0;
  if (!o) return;
  jc_class *k = jc_class_of(o);
  const char *n = k ? k->name : "";
  if (strcmp(n, "java/awt/Rectangle") == 0) {
    int32_t ix,iy,iw,ih; rect_get_i(o,&ix,&iy,&iw,&ih);
    *x=ix; *y=iy; *w=iw; *h=ih;
    return;
  }
  if (strcmp(n, "java/awt/geom/Point2D$Double") == 0) {
    awt_point2d *p = (awt_point2d *)state8(o, sizeof(*p));
    *x=p->x; *y=p->y;
    return;
  }
  if (strcmp(n, "java/awt/Point") == 0) {
    *x = point_x(o); *y = point_y(o);
    return;
  }
  awt_rect2d *r = (awt_rect2d *)state8(o, sizeof(*r));
  *x=r->x; *y=r->y; *w=r->w; *h=r->h;
}

/* --------------------------------------------------------------- color */
static int32_t color_argb(int64_t c) {
  if (!c) return 0xff000000;
  return *(int32_t *)((char *)(intptr_t)c + 8);
}
static int64_t make_color(int32_t argb) {
  int64_t c = new_obj("java/awt/Color");
  if (c) *(int32_t *)((char *)(intptr_t)c + 8) = argb;
  return c;
}
static void rgb_to_hsb(int r, int g, int b, float *h, float *s, float *v) {
  float rf = r/255.0f, gf = g/255.0f, bf = b/255.0f;
  float max = rf > gf ? (rf > bf ? rf : bf) : (gf > bf ? gf : bf);
  float min = rf < gf ? (rf < bf ? rf : bf) : (gf < bf ? gf : bf);
  float d = max - min;
  *v = max;
  *s = max == 0 ? 0 : d / max;
  if (d == 0) *h = 0;
  else if (max == rf) *h = fmodf((gf - bf) / d, 6.0f) / 6.0f;
  else if (max == gf) *h = ((bf - rf) / d + 2.0f) / 6.0f;
  else *h = ((rf - gf) / d + 4.0f) / 6.0f;
  if (*h < 0) *h += 1.0f;
}
static int32_t hsb_to_rgb(float h, float s, float v) {
  if (s <= 0) { int c = (int)(v * 255 + 0.5f); return 0xff000000 | (c<<16) | (c<<8) | c; }
  h = h - (float)floor(h);
  float hh = h * 6.0f;
  int i = (int)floorf(hh);
  float f = hh - i;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
  float r, g, b;
  switch (i % 6) {
    case 0: r=v; g=t; b=p; break;
    case 1: r=q; g=v; b=p; break;
    case 2: r=p; g=v; b=t; break;
    case 3: r=p; g=q; b=v; break;
    case 4: r=t; g=p; b=v; break;
    default: r=v; g=p; b=q; break;
  }
  int ri=(int)(r*255+0.5f), gi=(int)(g*255+0.5f), bi=(int)(b*255+0.5f);
  return 0xff000000 | (ri<<16) | (gi<<8) | bi;
}

/* ---------------------------------------------------------------- fonts */
typedef struct awt_font { int64_t name; int32_t style; int32_t size; } awt_font;
static awt_font *font_of(int64_t f) {
  if (!f) return font_of(default_font());
  static awt_font fallback;
  int64_t *st = (int64_t *)state8(f, sizeof(awt_font));
  return (awt_font *)st;
}
static int32_t font_size_of(int64_t f) {
  awt_font *ft = font_of(f);
  return ft && ft->size > 0 ? ft->size : 12;
}
static int font_is_mono(int64_t f) {
  awt_font *ft = font_of(f);
  if (!ft || !ft->name) return 0;
  char *u = U(ft->name);
  int mono = strstr(u, "Mono") != NULL || strstr(u, "Courier") != NULL || strstr(u, "mono") != NULL;
  return mono;
}
static int font_native_metrics(int64_t f, jc_font_metrics *out) {
  if (!native_gui_active() || !out) return 0;
  awt_font *ft = font_of(f);
  char *fam = (ft && ft->name) ? U(ft->name) : NULL;
  return jc_font_query_metrics(fam ? fam : "Dialog", ft ? ft->style : 0,
                               font_size_of(f), out);
}
static int32_t font_char_width(int64_t f, int32_t ch) {
  if (ch == '\n' || ch == '\r') return 0;
  int32_t sz = font_size_of(f);
  if (native_gui_active()) {
    awt_font *ft = font_of(f);
    char *fam = (ft && ft->name) ? U(ft->name) : NULL;
    int32_t w = jc_font_char_width(fam ? fam : "Dialog", ft ? ft->style : 0, sz, ch);
    if (w > 0) return w;
  }
  if (font_is_mono(f)) return (int32_t)((sz * 60 + 50) / 100);
  if (ch == ' ' || ch == 'i' || ch == 'l' || ch == 'I' || ch == '.' || ch == ',') return (sz * 3 + 5) / 12;
  if (ch >= 0x1100) return sz;
  return (sz * 7 + 6) / 12;
}
static int32_t font_str_width(int64_t f, int64_t str) {
  if (!str) return 0;
  jc_string *st = (jc_string *)(intptr_t)str;
  if (native_gui_active() && st->length > 0) {
    awt_font *ft = font_of(f);
    char *fam = (ft && ft->name) ? U(ft->name) : NULL;
    uint32_t *cps = (uint32_t *)GC_MALLOC_ATOMIC(sizeof(uint32_t) * (size_t)st->length);
    if (cps) {
      for (int32_t i = 0; i < st->length; i++) cps[i] = st->chars[i];
      int32_t w = jc_font_text_width(fam ? fam : "Dialog", ft ? ft->style : 0,
                                     font_size_of(f), cps, st->length);
      if (w > 0) return w;
    }
  }
  int32_t w = 0;
  for (int32_t i = 0; i < st->length; i++) w += font_char_width(f, st->chars[i]);
  return w;
}

/* --------------------------------------------------------------- images */
static awt_image *image_of(int64_t o) {
  awt_image *im = (awt_image *)state8(o, sizeof(awt_image));
  return im;
}
static int32_t image_type_default_alpha(int32_t type) {
  if (type == 2 || type == 3 || type == 6 || type == 7) return 0;
  return 0xff000000;
}
static int64_t make_image(int32_t w, int32_t h, int32_t type, const char *cls) {
  int64_t o = new_obj(cls ? cls : "java/awt/image/BufferedImage");
  awt_image *im = image_of(o);
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  im->w = w; im->h = h; im->type = type;
  im->pix = (uint32_t *)GC_MALLOC_ATOMIC(sizeof(uint32_t) * (size_t)w * (size_t)h);
  uint32_t fill = (uint32_t)image_type_default_alpha(type);
  for (int32_t i = 0; i < w * h; i++) im->pix[i] = fill;
  return o;
}

/* Image codec/ImageIO helpers shared with runtime/jc_imageio.c. */
int64_t jc_awt_image_new(int32_t w, int32_t h, int32_t type) {
  return make_image(w, h, type, "java/awt/image/BufferedImage");
}
int32_t jc_awt_image_width(int64_t o) { return image_of(o)->w; }
int32_t jc_awt_image_height(int64_t o) { return image_of(o)->h; }
int32_t jc_awt_image_type(int64_t o) { return image_of(o)->type; }
uint32_t *jc_awt_image_pixels(int64_t o) { return image_of(o)->pix; }

static awt_graphics *gfx_of(int64_t o) {
  return (awt_graphics *)state8(o, sizeof(awt_graphics));
}
static void j2d_put_dev(awt_graphics *g, int32_t x, int32_t y, uint32_t argb, double coverage);
static int64_t make_graphics_for_image(int64_t imgObj, const char *cls) {
  int64_t go = new_obj(cls ? cls : "java/awt/Graphics");
  awt_graphics *g = gfx_of(go);
  awt_image *im = image_of(imgObj);
  g->image = imgObj;
  g->pix = im->pix;
  g->w = im->w; g->h = im->h;
  g->clipX = 0; g->clipY = 0; g->clipW = im->w; g->clipH = im->h;
  g->color = make_color(0xff000000);
  g->font = default_font();
  g->background = make_color(0xffffffff);
  g->xf[0] = 1; g->xf[1] = 0; g->xf[2] = 0; g->xf[3] = 1; g->xf[4] = 0; g->xf[5] = 0;
  g->xfInit = 1;
  return go;
}
static void g_put(awt_graphics *g, int32_t x, int32_t y, uint32_t argb) {
  if (!g || !g->pix) return;
  if (!g->xfInit) { g->xf[0]=1; g->xf[3]=1; g->xfInit=1; }
  double ux=x+0.5, uy=y+0.5;
  double dxd=g->xf[0]*ux+g->xf[2]*uy+g->xf[4];
  double dyd=g->xf[1]*ux+g->xf[3]*uy+g->xf[5];
  j2d_put_dev(g,(int32_t)floor(dxd),(int32_t)floor(dyd),argb,1.0);
}
static void g_fill(awt_graphics *g, int32_t x0, int32_t y0, int32_t w, int32_t h, int32_t argb) {
  if (!g || !g->pix) return;
  if (w < 0) { x0 += w; w = -w; }
  if (h < 0) { y0 += h; h = -h; }
  for (int32_t y = 0; y < h; y++)
    for (int32_t x = 0; x < w; x++)
      g_put(g, x0 + x, y0 + y, (uint32_t)argb);
}
static void g_line(awt_graphics *g, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t argb) {
  int32_t dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int32_t dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int32_t err = dx + dy;
  for (;;) {
    g_put(g, x0, y0, (uint32_t)argb);
    if (x0 == x1 && y0 == y1) break;
    int32_t e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
static void g_oval(awt_graphics *g, int32_t x, int32_t y, int32_t w, int32_t h, int32_t argb, int fill) {
  if (w <= 0 || h <= 0) return;
  double cx = x + w / 2.0, cy = y + h / 2.0;
  double rx = w / 2.0, ry = h / 2.0;
  for (int32_t yy = 0; yy < h; yy++) {
    for (int32_t xx = 0; xx < w; xx++) {
      double dx = (x + xx + 0.5 - cx) / rx;
      double dy = (y + yy + 0.5 - cy) / ry;
      double d = dx * dx + dy * dy;
      if (fill) {
        if (d <= 1.0) g_put(g, x + xx, y + yy, (uint32_t)argb);
      } else {
        if (d <= 1.0 && d >= 0.72) g_put(g, x + xx, y + yy, (uint32_t)argb);
      }
    }
  }
}
static void g_poly(awt_graphics *g, int64_t xs, int64_t ys, int32_t n, int32_t argb, int fill) {
  if (!xs || !ys || n <= 0) return;
  if (fill) {
    int32_t miny = arr_i(ys, 0), maxy = miny;
    for (int32_t i = 1; i < n; i++) { int32_t y = arr_i(ys, i); if (y < miny) miny = y; if (y > maxy) maxy = y; }
    for (int32_t y = miny; y <= maxy; y++) {
      for (int32_t x = -1; x < 10000; x++) {
        /* scan using polygon crossing test only over bounding x range */
      }
      int32_t minx = arr_i(xs, 0), maxx = minx;
      for (int32_t i = 1; i < n; i++) { int32_t x = arr_i(xs, i); if (x < minx) minx = x; if (x > maxx) maxx = x; }
      for (int32_t x = minx; x <= maxx; x++) {
        double px = x + 0.5, py = y + 0.5;
        int inside = 0;
        for (int32_t i = 0, j = n - 1; i < n; j = i++) {
          double xi = arr_i(xs, i) + 0.5, yi = arr_i(ys, i) + 0.5;
          double xj = arr_i(xs, j) + 0.5, yj = arr_i(ys, j) + 0.5;
          if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) inside = !inside;
        }
        if (inside) g_put(g, x, y, (uint32_t)argb);
      }
    }
  } else {
    for (int32_t i = 0; i < n; i++) {
      int32_t j = (i + 1) % n;
      g_line(g, arr_i(xs, i), arr_i(ys, i), arr_i(xs, j), arr_i(ys, j), argb);
    }
  }
}


/* ------------------------------------------------------- layout support */
static awt_layout *layout_of(int64_t o) {
  return (awt_layout *)state8(o, sizeof(awt_layout));
}
static int64_t swing_comp_pref(int64_t o, int is_h, int *handled);
static int64_t comp_pref_w(awt_comp *c) {
  if (c->prefSet) return c->prefW;
  int h = 0;
  int64_t v = swing_comp_pref(c->self, 0, &h);
  if (h) return v;
  return c->w > 0 ? c->w : 80;
}
static int64_t comp_pref_h(awt_comp *c) {
  if (c->prefSet) return c->prefH;
  int h = 0;
  int64_t v = swing_comp_pref(c->self, 1, &h);
  if (h) return v;
  return c->h > 0 ? c->h : 24;
}
static void set_child_bounds(int64_t child, int32_t x, int32_t y, int32_t w, int32_t h) {
  if (!child) return;
  awt_comp *cc = comp_of(child);
  if (cc->x != x || cc->y != y || cc->w != w || cc->h != h) {
    cc->x=x; cc->y=y; cc->w=w; cc->h=h; cc->valid=0;
  }
}
static int64_t layout_preferred(int64_t lo, int64_t container, int32_t min) {
  awt_layout *l=layout_of(lo);
  awt_comp *c=comp_of(container);
  int32_t n=c->components?jc_list_size(c->components):0;
  int32_t maxw=0,maxh=0,sumw=0,sumh=0;
  for(int32_t i=0;i<n;i++){
    int64_t ch=jc_list_get(c->components,i); awt_comp *cc=comp_of(ch);
    int32_t cw=(int32_t)(min&&cc->minSet?cc->minW:comp_pref_w(cc));
    int32_t chh=(int32_t)(min&&cc->minSet?cc->minH:comp_pref_h(cc));
    if(cw>maxw)maxw=cw; if(chh>maxh)maxh=chh; sumw+=cw; sumh+=chh;
  }
  const char *ln=jc_class_of(lo)->name;
  int32_t w,h;
  if (strcmp(ln,"java/awt/FlowLayout")==0) {
    int32_t hg=l->c, vg=l->d;
    int32_t rowW=0, rowH=0, totalW=0, totalH=0, rows=1;
    for(int32_t i=0;i<n;i++){
      awt_comp *cc=comp_of(jc_list_get(c->components,i));
      int32_t cw=(int32_t)comp_pref_w(cc), ch=(int32_t)comp_pref_h(cc);
      if (rowW>0 && rowW+hg+cw > (c->w>0?c->w:10000)) { totalW=rowW>totalW?rowW:totalW; totalH+=rowH+vg; rows++; rowW=0; rowH=0; }
      rowW += (rowW?hg:0)+cw; if(ch>rowH)rowH=ch;
    }
    totalW=rowW>totalW?rowW:totalW; totalH+=rowH;
    w=totalW+2*hg; h=totalH+2*vg;
    if(rows==1&&n==0){w=2*hg;h=2*vg;}
  } else if (strcmp(ln,"java/awt/GridLayout")==0) {
    int32_t rows=l->a, cols=l->b, hg=l->c, vg=l->d;
    if (rows<=0) rows = cols>0 ? (n+cols-1)/cols : (n>0?n:1);
    if (cols<=0) cols = (n+rows-1)/rows;
    w = cols*maxw + (cols-1)*hg;
    h = rows*maxh + (rows-1)*vg;
  } else if (strcmp(ln,"java/awt/BorderLayout")==0) {
    int32_t hg=l->c, vg=l->d;
    int32_t northH=0,southH=0,westW=0,eastW=0,centerW=0,centerH=0;
    if (l->map) {
      int64_t map=l->map;
      int64_t v;
      v=jc_map_get(map,S("North")); if(v){awt_comp *cc=comp_of(v); northH+=comp_pref_h(cc); if(comp_pref_w(cc)>centerW)centerW=comp_pref_w(cc);}
      v=jc_map_get(map,S("South")); if(v){awt_comp *cc=comp_of(v); southH+=comp_pref_h(cc); if(comp_pref_w(cc)>centerW)centerW=comp_pref_w(cc);}
      v=jc_map_get(map,S("West")); if(v){awt_comp *cc=comp_of(v); westW+=comp_pref_w(cc); if(comp_pref_h(cc)>centerH)centerH=comp_pref_h(cc);}
      v=jc_map_get(map,S("East")); if(v){awt_comp *cc=comp_of(v); eastW+=comp_pref_w(cc); if(comp_pref_h(cc)>centerH)centerH=comp_pref_h(cc);}
      v=jc_map_get(map,S("Center")); if(v){awt_comp *cc=comp_of(v); centerW=comp_pref_w(cc); centerH=comp_pref_h(cc);}
    }
    w=westW+centerW+eastW+2*hg;
    h=northH+centerH+southH+2*vg;
  } else if (strcmp(ln,"java/awt/CardLayout")==0) {
    w=maxw; h=maxh;
  } else if (strcmp(ln,"java/awt/BoxLayout")==0) {
    int32_t axis=l->a;
    if (axis==0||axis==2) { w=sumw; h=maxh; }
    else { w=maxw; h=sumh; }
  } else {
    w=maxw; h=maxh;
  }
  return new_dim(w,h);
}
static void layout_apply(int64_t lo, int64_t container) {
  awt_comp *c=comp_of(container);
  int32_t n=c->components?jc_list_size(c->components):0;
  const char *ln=jc_class_of(lo)->name;
  awt_layout *l=layout_of(lo);
  int32_t cw=c->w, ch=c->h;
  if (cw<=0) { int64_t d=layout_preferred(lo,container,0); cw=dim_w(d); ch=dim_h(d); }
  if (strcmp(ln,"java/awt/FlowLayout")==0) {
    int32_t hg=l->c, vg=l->d;
    int32_t x=hg, y=vg, rowH=0;
    for(int32_t i=0;i<n;i++){
      int64_t child=jc_list_get(c->components,i); awt_comp *cc=comp_of(child);
      int32_t w=(int32_t)comp_pref_w(cc), h=(int32_t)comp_pref_h(cc);
      if (x>hg && x+w+hg>cw) { x=hg; y+=rowH+vg; rowH=0; }
      set_child_bounds(child,x,y,w,h);
      x+=w+hg; if(h>rowH)rowH=h;
    }
  } else if (strcmp(ln,"java/awt/GridLayout")==0) {
    int32_t rows=l->a, cols=l->b, hg=l->c, vg=l->d;
    if (n==0) return;
    if(rows<=0) rows = cols>0 ? (n+cols-1)/cols : n;
    if(cols<=0) cols = (n+rows-1)/rows;
    int32_t cellW=(cw-(cols-1)*hg)/cols, cellH=(ch-(rows-1)*vg)/rows;
    for(int32_t i=0;i<n;i++){
      int32_t r=i/cols, col=i%cols;
      set_child_bounds(jc_list_get(c->components,i),col*(cellW+hg),r*(cellH+vg),cellW,cellH);
    }
  } else if (strcmp(ln,"java/awt/BorderLayout")==0) {
    int32_t hg=l->c, vg=l->d;
    int32_t northH=0,southH=0,westW=0,eastW=0;
    if (l->map) {
      int64_t v;
      v=jc_map_get(l->map,S("North")); if(v){awt_comp *cc=comp_of(v); northH=comp_pref_h(cc); set_child_bounds(v,0,0,cw,northH);}
      v=jc_map_get(l->map,S("South")); if(v){awt_comp *cc=comp_of(v); southH=comp_pref_h(cc); set_child_bounds(v,0,ch-southH,cw,southH);}
      v=jc_map_get(l->map,S("West")); if(v){awt_comp *cc=comp_of(v); westW=comp_pref_w(cc); set_child_bounds(v,0,northH,westW,ch-northH-southH);}
      v=jc_map_get(l->map,S("East")); if(v){awt_comp *cc=comp_of(v); eastW=comp_pref_w(cc); set_child_bounds(v,cw-eastW,northH,eastW,ch-northH-southH);}
      v=jc_map_get(l->map,S("Center")); if(v) set_child_bounds(v,westW,northH,cw-westW-eastW,ch-northH-southH);
    }
  } else if (strcmp(ln,"java/awt/CardLayout")==0) {
    for(int32_t i=0;i<n;i++){
      int64_t child=jc_list_get(c->components,i); awt_comp *cc=comp_of(child);
      cc->visible = (l->target && child==l->target) || (!l->target && i==0);
      set_child_bounds(child,0,0,cw,ch);
    }
  } else if (strcmp(ln,"java/awt/BoxLayout")==0) {
    int32_t axis=l->a;
    if (axis==0||axis==2) {
      int32_t x=0;
      for(int32_t i=0;i<n;i++){ int64_t child=jc_list_get(c->components,i); awt_comp *cc=comp_of(child);
        set_child_bounds(child,x,0,(int32_t)comp_pref_w(cc),ch); x+=(int32_t)comp_pref_w(cc); }
    } else {
      int32_t y=0;
      for(int32_t i=0;i<n;i++){ int64_t child=jc_list_get(c->components,i); awt_comp *cc=comp_of(child);
        set_child_bounds(child,0,y,cw,(int32_t)comp_pref_h(cc)); y+=(int32_t)comp_pref_h(cc); }
    }
  } else {
    /* custom LayoutManager callback */
    int64_t av[1]={container};
    call_cb(lo,"java/awt/LayoutManager","layoutContainer","(Ljava/awt/Container;)V",av,1,NULL);
  }
}

int64_t jc_awt_static_obj(int32_t idx);
int64_t jc_awt_static_str(int32_t idx);


static int32_t stringsel_supports(int64_t flavor) {
  if (!flavor) return 0;
  awt_flavor *f = (awt_flavor *)state8(flavor, sizeof(*f));
  char *m = U(f->mime ? f->mime : S(""));
  if (strncasecmp(m, "text/plain", 10) == 0) return 1;
  if (strncasecmp(m, "application/x-java-serialized-object", 37) == 0) {
    const char *cn = f->repCls ? ((jc_class *)(intptr_t)f->repCls)->name : "";
    if (strcmp(cn, "java/lang/String") == 0) return 1;
  }
  int64_t sf = jc_awt_static_obj(13);
  if (sf) {
    awt_flavor *g = (awt_flavor *)state8(sf, sizeof(*g));
    if (g->mime && strcasecmp(m, U(g->mime)) == 0) return 1;
  }
  return 0;
}
static int32_t contents_is_string_selection(int64_t contents) {
  if (!contents) return 0;
  jc_class *k = jc_class_of(contents);
  return k && strcmp(k->name, "java/awt/datatransfer/StringSelection") == 0;
}


static void fire_item_event(int64_t src, int64_t item, int32_t stateChange) {
  int64_t ev=new_obj("java/awt/event/ItemEvent");
  awt_event *e=ev_of(ev); e->source=src; e->id=701; e->arg=item; e->stateChange=stateChange; e->when=(int64_t)time(NULL)*1000;
  jc_evt_init(ev,src);
  dispatch_listeners(src,"java/awt/event/ItemListener","itemStateChanged","(Ljava/awt/event/ItemEvent;)V",ev);
}
static void fire_adjust_event(int64_t src, int32_t type, int32_t value) {
  int64_t ev=new_obj("java/awt/event/AdjustmentEvent");
  awt_event *e=ev_of(ev); e->source=src; e->id=601; e->adjustmentType=type; e->x=value; e->when=(int64_t)time(NULL)*1000;
  jc_evt_init(ev,src);
  dispatch_listeners(src,"java/awt/event/AdjustmentListener","adjustmentValueChanged","(Ljava/awt/event/AdjustmentEvent;)V",ev);
}
static void fire_text_event(int64_t src) {
  int64_t ev=new_obj("java/awt/event/TextEvent");
  awt_event *e=ev_of(ev); e->source=src; e->id=900; e->when=(int64_t)time(NULL)*1000;
  jc_evt_init(ev,src);
  dispatch_listeners(src,"java/awt/event/TextListener","textValueChanged","(Ljava/awt/event/TextEvent;)V",ev);
}


static int64_t make_string_reader(int64_t str) {
  int64_t r = new_obj("java/io/StringReader");
  if (r) jc_reader_init(r, str);
  return r;
}
/* -------------------------------------------- java.datatransfer helpers */
static int mime_param(const char *m, const char *key, char *out, int cap) {
  if (!m || !key) return 0;
  const char *p = strchr(m, ';');
  while (p) {
    p++;
    while (*p == ' ' || *p == '\t') p++;
    const char *eq = strchr(p, '=');
    if (!eq) break;
    const char *semi = strchr(p, ';');
    if (semi && eq > semi) { p = semi; continue; }
    int klen = (int)(eq - p);
    while (klen > 0 && (p[klen-1] == ' ' || p[klen-1] == '\t')) klen--;
    int ok = (int)strlen(key) == klen;
    for (int i = 0; ok && i < klen; i++)
      if (tolower((unsigned char)p[i]) != tolower((unsigned char)key[i])) ok = 0;
    if (ok) {
      const char *v = eq + 1;
      while (*v == ' ' || *v == '\t') v++;
      int n = semi ? (int)(semi - v) : (int)strlen(v);
      while (n > 0 && (v[n-1] == ' ' || v[n-1] == '\t')) n--;
      if (n >= cap) n = cap - 1;
      memcpy(out, v, (size_t)n);
      out[n] = 0;
      return 1;
    }
    p = semi;
  }
  return 0;
}
static void mime_base_lower(const char *m, char *out, int cap) {
  if (!m) { if (cap > 0) out[0] = 0; return; }
  const char *semi = strchr(m, ';');
  int n = semi ? (int)(semi - m) : (int)strlen(m);
  while (n > 0 && (m[n-1] == ' ' || m[n-1] == '\t')) n--;
  int start = 0;
  while (start < n && (m[start] == ' ' || m[start] == '\t')) start++;
  int k = 0;
  for (int i = start; i < n && k + 1 < cap; i++) out[k++] = (char)tolower((unsigned char)m[i]);
  out[k] = 0;
}
static int64_t flavor_class_for_name(const char *name) {
  if (!name || !*name) return 0;
  char buf[512]; int k = 0;
  for (const char *p = name; *p && k < 511; p++) buf[k++] = (*p == '.') ? '/' : *p;
  buf[k] = 0;
  jc_class *c = jc_class_for_name(buf);
  return c ? (int64_t)(intptr_t)c : 0;
}
static const char *class_name_slash(int64_t cls) {
  return cls ? ((jc_class *)(intptr_t)cls)->name : "";
}
static void class_name_dotted(int64_t cls, char *out, int cap) {
  const char *n = class_name_slash(cls);
  int k = 0;
  for (; *n && k + 1 < cap; n++) out[k++] = (*n == '/') ? '.' : *n;
  out[k] = 0;
}
static int64_t mk_flavor(const char *mime, const char *human, const char *rep) {
  int64_t o = new_obj("java/awt/datatransfer/DataFlavor");
  awt_flavor *f = (awt_flavor *)state8(o, sizeof(*f));
  f->mime = mime ? S(mime) : 0;
  f->human = human ? S(human) : 0;
  f->repCls = rep ? flavor_class_for_name(rep) : 0;
  return o;
}
static int32_t is_flavor_obj(int64_t o) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  for (; k; k = k->super)
    if (strcmp(k->name, "java/awt/datatransfer/DataFlavor") == 0) return 1;
  return 0;
}
static int32_t mime_equal_ci(const char *a, const char *b) {
  if (!a) a = "";
  if (!b) b = "";
  return strcasecmp(a, b) == 0;
}
static int32_t mime_base_equal_ci(const char *a, const char *b) {
  char ba[512], bb[512];
  mime_base_lower(a, ba, sizeof ba);
  mime_base_lower(b, bb, sizeof bb);
  return strcmp(ba, bb) == 0;
}
static int32_t flavor_supports_mime(int64_t flavor) {
  if (!flavor) return 0;
  awt_flavor *f = (awt_flavor *)state8(flavor, sizeof(*f));
  char *m = U(f->mime ? f->mime : S(""));
  if (strncasecmp(m, "text/plain", 10) == 0) return 1;
  if (strncasecmp(m, "application/x-java-serialized-object", 37) == 0) {
    const char *cn = class_name_slash(f->repCls);
    if (strcmp(cn, "java/lang/String") == 0) return 1;
  }
  return 0;
}
static int64_t transferable_flavors(int64_t t) {
  if (!t) return new_array_ref("[Ljava/awt/datatransfer/DataFlavor;", 0);
  if (contents_is_string_selection(t)) {
    int64_t arr = new_array_ref("[Ljava/awt/datatransfer/DataFlavor;", 2);
    arr_set(arr, 0, jc_awt_static_obj(13));
    arr_set(arr, 1, jc_awt_static_obj(14));
    return arr;
  }
  int64_t r = call_cb(t, "java/awt/datatransfer/Transferable", "getTransferDataFlavors",
                      "()[Ljava/awt/datatransfer/DataFlavor;", NULL, 0, NULL);
  return r ? r : new_array_ref("[Ljava/awt/datatransfer/DataFlavor;", 0);
}
static int32_t transferable_supports(int64_t t, int64_t f) {
  if (!t || !f) return 0;
  if (contents_is_string_selection(t)) return stringsel_supports(f);
  int64_t args[1] = {f};
  return call_cb(t, "java/awt/datatransfer/Transferable", "isDataFlavorSupported",
                 "(Ljava/awt/datatransfer/DataFlavor;)Z", args, 1, NULL) != 0;
}
static int64_t stringsel_data(int64_t t, int64_t f) {
  if (!f || !stringsel_supports(f)) {
    throw_cls("java/awt/datatransfer/UnsupportedFlavorException", "Unsupported flavor");
    return 0;
  }
  int64_t *st = (int64_t *)state8(t, 16);
  awt_flavor *fl = (awt_flavor *)state8(f, sizeof(*fl));
  char *m = U(fl->mime ? fl->mime : S(""));
  if (strncasecmp(m, "text/plain", 10) == 0) {
    const char *cn = class_name_slash(fl->repCls);
    if (strcmp(cn, "java/lang/String") == 0) return st[0];
    return make_string_reader(st[0]);
  }
  return st[0];
}
static int64_t transferable_data(int64_t t, int64_t f) {
  if (!t || !f) return 0;
  if (contents_is_string_selection(t)) return stringsel_data(t, f);
  if (!transferable_supports(t, f)) {
    throw_cls("java/awt/datatransfer/UnsupportedFlavorException", "Unsupported flavor");
    return 0;
  }
  int64_t args[1] = {f};
  return call_cb(t, "java/awt/datatransfer/Transferable", "getTransferData",
                 "(Ljava/awt/datatransfer/DataFlavor;)Ljava/lang/Object;", args, 1, NULL);
}
static int32_t object_is_reader(int64_t v) {
  if (!v) return 0;
  jc_class *k = jc_class_of(v);
  for (; k; k = k->super) if (strcmp(k->name, "java/io/Reader") == 0) return 1;
  return 0;
}
static int32_t object_is_string(int64_t v) {
  return v && strcmp(jc_class_of(v)->name, "java/lang/String") == 0;
}
static int32_t flavor_text_rank(int64_t f) {
  if (!f) return -1;
  awt_flavor *fl = (awt_flavor *)state8(f, sizeof(*fl));
  const char *cn = class_name_slash(fl->repCls);
  char *m = U(fl->mime ? fl->mime : S(""));
  if (strcmp(cn, "java/io/Reader") == 0) return 9;
  if (strcmp(cn, "java/lang/String") == 0) return 8;
  if (strncmp(m, "text/", 5) == 0) {
    if (strcmp(cn, "java/io/InputStream") == 0) return 6;
    return 5;
  }
  if (strncasecmp(m, "application/x-java-serialized-object", 37) == 0) return 4;
  return -1;
}
static uint32_t ci_hash(const char *s) {
  uint32_t h = 0;
  if (!s) return 0;
  for (; *s; s++) h = h * 31u + (uint32_t)tolower((unsigned char)*s);
  return h;
}
static int64_t flavor_to_string(int64_t o) {
  awt_flavor *f = (awt_flavor *)state8(o, sizeof(*f));
  char *m = U(f->mime ? f->mime : S(""));
  char base[512]; mime_base_lower(m, base, sizeof base);
  char rep[512]; class_name_dotted(f->repCls, rep, sizeof rep);
  char *out = (char *)GC_MALLOC(2048); int k = 0;
  const char *prefix = "java.awt.datatransfer.DataFlavor[mimetype=";
  for (const char *p = prefix; *p && k < 2047; p++) out[k++] = *p;
  for (char *p = base; *p && k < 2047; p++) out[k++] = *p;
  const char *mid = ";representationclass=";
  for (const char *p = mid; *p && k < 2047; p++) out[k++] = *p;
  for (char *p = rep; *p && k < 2047; p++) out[k++] = *p;
  const char *p = strchr(m, ';');
  while (p) {
    p++;
    while (*p == ' ' || *p == '\t') p++;
    const char *semi = strchr(p, ';');
    int n = semi ? (int)(semi - p) : (int)strlen(p);
    char seg[512]; if (n > 511) n = 511;
    memcpy(seg, p, (size_t)n); seg[n] = 0;
    while (n > 0 && (seg[n-1] == ' ' || seg[n-1] == '\t')) seg[--n] = 0;
    if (strncasecmp(seg, "class=", 6) != 0 && seg[0]) {
      if (k < 2047) out[k++] = ';';
      for (int i = 0; seg[i] && k < 2047; i++) out[k++] = seg[i];
    }
    p = semi;
  }
  if (k < 2047) out[k++] = ']';
  out[k] = 0;
  return S(out);
}

/* ---------------------------------------------------- clipboard/FM helpers */
static void flavor_listeners_add(int64_t o, int64_t l) {
  if (!l) return;
  awt_clip *c = (awt_clip *)state8(o, sizeof(*c));
  if (!c->listeners) c->listeners = new_list();
  for (int32_t i = 0; i < jc_list_size(c->listeners); i++)
    if (jc_list_get(c->listeners, i) == l) return;
  jc_list_add(c->listeners, l);
}
static void flavor_listeners_remove(int64_t o, int64_t l) {
  awt_clip *c = (awt_clip *)state8(o, sizeof(*c));
  if (!c->listeners) return;
  for (int32_t i = 0; i < jc_list_size(c->listeners); i++)
    if (jc_list_get(c->listeners, i) == l) { jc_list_remove_at(c->listeners, i); return; }
}
static void clipboard_notify_flavors(int64_t o) {
  awt_clip *c = (awt_clip *)state8(o, sizeof(*c));
  if (!c->listeners || jc_list_size(c->listeners) == 0) return;
  int64_t ev = new_obj("java/awt/datatransfer/FlavorEvent");
  jc_evt_init(ev, o);
  int32_t n = jc_list_size(c->listeners);
  for (int32_t i = 0; i < n; i++) {
    int64_t l = jc_list_get(c->listeners, i);
    int64_t av[1] = {ev};
    call_cb(l, "java/awt/datatransfer/FlavorListener", "flavorsChanged",
            "(Ljava/awt/datatransfer/FlavorEvent;)V", av, 1, NULL);
  }
}

typedef struct awt_fmap { int64_t nf, fn; int32_t seeded; } awt_fmap;
static const char *flavor_mime_u(int64_t flavor, char *buf, int cap) {
  buf[0] = 0;
  if (!flavor) return buf;
  awt_flavor *f = (awt_flavor *)state8(flavor, sizeof(*f));
  char *u = U(f->mime ? f->mime : S(""));
  snprintf(buf, (size_t)cap, "%s", u ? u : "");
  return buf;
}
static int64_t fmap_list_get(int64_t map, const char *key) {
  if (!map) return 0;
  return jc_map_get(map, S(key));
}
static void fmap_list_put(int64_t map, const char *key, int64_t list) {
  jc_map_put(map, S(key), list);
}
static void fmap_list_add_unique(int64_t map, const char *key, int64_t val) {
  char k[512]; snprintf(k, sizeof k, "%s", key ? key : "");
  int64_t lst = fmap_list_get(map, k);
  if (!lst) { lst = new_list(); fmap_list_put(map, k, lst); }
  for (int32_t i = 0; i < jc_list_size(lst); i++)
    if (jc_list_get(lst, i) == val) return;
  jc_list_add(lst, val);
}
static void fmap_seed(int64_t o) {
  awt_fmap *fm = (awt_fmap *)state8(o, sizeof(*fm));
  if (!fm->nf) fm->nf = new_map();
  if (!fm->fn) fm->fn = new_map();
  if (fm->seeded) return;
  fm->seeded = 1;
  int64_t sf = jc_awt_static_obj(13);
  if (sf) {
    char key[512]; flavor_mime_u(sf, key, sizeof key);
    int64_t lst = new_list(); jc_list_add(lst, S("UTF8_STRING")); fmap_list_put(fm->nf, key, lst);
    int64_t fl = new_list(); jc_list_add(fl, sf); fmap_list_put(fm->fn, "UTF8_STRING", fl);
  }
}
static int64_t fmap_default(void) {
  int64_t o = new_obj("java/awt/datatransfer/SystemFlavorMap");
  if (o) fmap_seed(o);
  return o;
}
static int64_t fmap_copy_list(int64_t src) {
  int64_t out = new_list();
  if (src) for (int32_t i = 0; i < jc_list_size(src); i++) jc_list_add(out, jc_list_get(src, i));
  return out;
}

/* ------------------------------------------------------------- DnD state */
typedef struct awt_dragsource { int64_t listeners, motions, flavorMap; } awt_dragsource;
typedef struct awt_recog {
  int64_t source, component, listener, events, trigger;
  int32_t actions, triggered;
} awt_recog;
typedef struct awt_gesture_event {
  int64_t recognizer, origin, events;
  int32_t action;
} awt_gesture_event;
typedef struct awt_drag_ctx {
  int64_t source, trigger, cursor, image, offset, transferable, listener;
  int32_t sourceActions, targetActions, dropAction, success;
} awt_drag_ctx;
typedef struct awt_drag_event {
  int64_t context, location;
  int32_t dropAction, targetActions, gestureModifiers, userAction, success;
} awt_drag_event;
typedef struct awt_drop_target {
  int64_t component, listener, flavorMap, context;
  int32_t defaultActions, active;
} awt_drop_target;
typedef struct awt_drop_ctx {
  int64_t target, transferable, flavors, location;
  int32_t targetActions, dropAction, sourceActions, accepted, dropAccepted, dropComplete, inDrop, isLocal;
} awt_drop_ctx;
typedef struct awt_drop_event {
  int64_t context, location;
  int32_t sourceActions, dropAction, accepted, dropAccepted, dropComplete, isLocal;
} awt_drop_event;

static int64_t dnd_flavors_list(int64_t t) {
  int64_t arr = transferable_flavors(t);
  int64_t l = new_list();
  int32_t n = arr_len(arr);
  for (int32_t i = 0; i < n; i++) jc_list_add(l, arr_get(arr, i));
  return l;
}
static int64_t g_dnd_recogs = 0;
static int64_t g_dnd_targets = 0;

static int64_t dnd_list(int64_t *slot) {
  if (!*slot) *slot = new_list();
  return *slot;
}
static void dnd_list_add_unique(int64_t l, int64_t v) {
  if (!l || !v) return;
  for (int32_t i = 0; i < jc_list_size(l); i++) if (jc_list_get(l, i) == v) return;
  jc_list_add(l, v);
}
static void dnd_list_remove(int64_t l, int64_t v) {
  if (!l) return;
  for (int32_t i = 0; i < jc_list_size(l); i++)
    if (jc_list_get(l, i) == v) { jc_list_remove_at(l, i); return; }
}
static int64_t dnd_array_from_list(int64_t l, const char *arrcls) {
  int32_t n = l ? jc_list_size(l) : 0;
  int64_t a = new_array_ref(arrcls, n);
  for (int32_t i = 0; i < n; i++) arr_set(a, i, jc_list_get(l, i));
  return a;
}
static awt_recog *recog_of(int64_t o) { return (awt_recog *)state8(o, sizeof(awt_recog)); }
static awt_dragsource *dragsource_of(int64_t o) {
  awt_dragsource *d = (awt_dragsource *)state8(o, sizeof(awt_dragsource));
  if (!d->listeners) d->listeners = new_list();
  if (!d->motions) d->motions = new_list();
  return d;
}
static awt_gesture_event *gesture_of(int64_t o) { return (awt_gesture_event *)state16(o, sizeof(awt_gesture_event)); }
static awt_drag_ctx *dragctx_of(int64_t o) { return (awt_drag_ctx *)state8(o, sizeof(awt_drag_ctx)); }
static awt_drag_event *dragevt_of(int64_t o) { return (awt_drag_event *)state16(o, sizeof(awt_drag_event)); }
static awt_drop_target *droptarget_of(int64_t o) { return (awt_drop_target *)state8(o, sizeof(awt_drop_target)); }
static awt_drop_ctx *dropctx_of(int64_t o) { return (awt_drop_ctx *)state8(o, sizeof(awt_drop_ctx)); }
static awt_drop_event *dropevt_of(int64_t o) { return (awt_drop_event *)state16(o, sizeof(awt_drop_event)); }

static int64_t dnd_gesture_component(int64_t ge) {
  if (!ge) return 0;
  awt_gesture_event *g = gesture_of(ge);
  if (!g->recognizer) return 0;
  awt_recog *r = recog_of(g->recognizer);
  return r->component;
}
static int64_t dnd_gesture_source(int64_t ge) {
  if (!ge) return 0;
  awt_gesture_event *g = gesture_of(ge);
  if (!g->recognizer) return 0;
  awt_recog *r = recog_of(g->recognizer);
  return r->source;
}
static int64_t dnd_ctx_make(int64_t source, int64_t trigger, int64_t cursor,
                            int64_t image, int64_t offset, int64_t transferable,
                            int64_t listener) {
  int64_t o = new_obj("java/awt/dnd/DragSourceContext");
  awt_drag_ctx *c = dragctx_of(o);
  memset(c, 0, sizeof(*c));
  c->source = source;
  c->trigger = trigger;
  c->cursor = cursor;
  c->image = image;
  c->offset = offset;
  c->transferable = transferable;
  c->listener = listener;
  awt_gesture_event *g = trigger ? gesture_of(trigger) : NULL;
  c->sourceActions = g && g->action ? g->action : 1;
  return o;
}
static int64_t dnd_mk_gesture(int64_t recognizer, int32_t action, int64_t origin, int64_t events) {
  int64_t o = new_obj("java/awt/dnd/DragGestureEvent");
  awt_gesture_event *g = gesture_of(o);
  memset(g, 0, sizeof(*g));
  g->recognizer = recognizer;
  g->action = action;
  g->origin = origin ? origin : new_point(0, 0);
  g->events = events ? events : new_list();
  jc_evt_init(o, recognizer);
  return o;
}
static void dragctx_dispatch(int64_t ctx, const char *method, const char *desc, int64_t ev) {
  awt_drag_ctx *c = dragctx_of(ctx);
  int64_t av[1] = {ev};
  if (c->listener) {
    call_cb(c->listener, "java/awt/dnd/DragSourceListener", method, desc, av, 1, NULL);
  }
  if (c->source) {
    awt_dragsource *d = dragsource_of(c->source);
    int32_t n = jc_list_size(d->listeners);
    for (int32_t i = 0; i < n; i++) {
      int64_t l = jc_list_get(d->listeners, i);
      if (l && l != c->listener)
        call_cb(l, "java/awt/dnd/DragSourceListener", method, desc, av, 1, NULL);
    }
  }
}
static void dragctx_dispatch_motion(int64_t ctx, int64_t ev) {
  awt_drag_ctx *c = dragctx_of(ctx);
  int64_t av[1] = {ev};
  if (c->listener)
    call_cb(c->listener, "java/awt/dnd/DragSourceMotionListener", "dragMouseMoved",
            "(Ljava/awt/dnd/DragSourceDragEvent;)V", av, 1, NULL);
  if (c->source) {
    awt_dragsource *d = dragsource_of(c->source);
    int32_t n = jc_list_size(d->motions);
    for (int32_t i = 0; i < n; i++) {
      int64_t l = jc_list_get(d->motions, i);
      if (l && l != c->listener)
        call_cb(l, "java/awt/dnd/DragSourceMotionListener", "dragMouseMoved",
                "(Ljava/awt/dnd/DragSourceDragEvent;)V", av, 1, NULL);
    }
  }
}
static int64_t dnd_mk_drag_event(const char *cls, int64_t ctx, int32_t dropAction,
                                 int32_t targetActions, int32_t mods,
                                 int32_t x, int32_t y, int32_t hasLoc) {
  int64_t o = new_obj(cls);
  awt_drag_event *e = dragevt_of(o);
  memset(e, 0, sizeof(*e));
  e->context = ctx;
  e->dropAction = dropAction;
  e->targetActions = targetActions;
  e->gestureModifiers = mods;
  e->userAction = dropAction;
  if (hasLoc) e->location = new_point(x, y);
  jc_evt_init(o, ctx);
  return o;
}
static int64_t dnd_mk_src_drop_event(int64_t ctx, int32_t dropAction, int32_t success,
                                     int32_t x, int32_t y, int32_t hasLoc) {
  int64_t o = new_obj("java/awt/dnd/DragSourceDropEvent");
  awt_drag_event *e = dragevt_of(o);
  memset(e, 0, sizeof(*e));
  e->context = ctx;
  e->dropAction = dropAction;
  e->success = success;
  if (hasLoc) e->location = new_point(x, y);
  jc_evt_init(o, ctx);
  return o;
}

static void dnd_bind_target(int64_t target, int64_t comp) {
  if (!target) return;
  awt_drop_target *dt = droptarget_of(target);
  int64_t old = dt->component;
  if (old && old != comp) {
    awt_comp *oc = comp_of(old);
    if (oc->dropTarget == target) oc->dropTarget = 0;
  }
  dt->component = comp;
  if (comp) {
    awt_comp *nc = comp_of(comp);
    int64_t oldt = nc->dropTarget;
    if (oldt && oldt != target) {
      awt_drop_target *ot = droptarget_of(oldt);
      if (ot->component == comp) ot->component = 0;
    }
    nc->dropTarget = target;
  }
}
static void dnd_set_component_target(int64_t comp, int64_t target) {
  if (!comp) return;
  if (target) { dnd_bind_target(target, comp); return; }
  int64_t old = comp_of(comp)->dropTarget;
  if (old) {
    awt_drop_target *dt = droptarget_of(old);
    if (dt->component == comp) dt->component = 0;
  }
  comp_of(comp)->dropTarget = 0;
}
static void dnd_target_set_active(int64_t target, int32_t active) {
  awt_drop_target *dt = droptarget_of(target);
  if (dt->active == active) return;
  dt->active = active;
  int64_t l = dnd_list(&g_dnd_targets);
  if (active) dnd_list_add_unique(l, target);
  else dnd_list_remove(l, target);
}
static void dnd_dt_init(int64_t o, int64_t comp, int32_t actions, int64_t listener,
                        int32_t active, int64_t fmap) {
  awt_drop_target *dt = droptarget_of(o);
  memset(dt, 0, sizeof(*dt));
  dt->defaultActions = actions;
  dt->listener = listener;
  dt->flavorMap = fmap ? fmap : fmap_default();
  if (comp) dnd_bind_target(o, comp);
  if (active) dnd_target_set_active(o, 1);
}
static int64_t dnd_drop_context(int64_t target) {
  awt_drop_target *dt = droptarget_of(target);
  if (!dt->context) {
    dt->context = new_obj("java/awt/dnd/DropTargetContext");
    awt_drop_ctx *c = dropctx_of(dt->context);
    memset(c, 0, sizeof(*c));
    c->target = target;
  }
  return dt->context;
}
static void droptarget_dispatch(int64_t target, const char *method, const char *desc, int64_t ev) {
  awt_drop_target *dt = droptarget_of(target);
  if (!dt->listener) return;
  int64_t av[1] = {ev};
  call_cb(dt->listener, "java/awt/dnd/DropTargetListener", method, desc, av, 1, NULL);
}
static int64_t dnd_mk_drop_drag_event(int64_t ctx, int64_t point, int32_t sourceActions, int32_t dropAction) {
  int64_t o = new_obj("java/awt/dnd/DropTargetDragEvent");
  awt_drop_event *e = dropevt_of(o);
  memset(e, 0, sizeof(*e));
  e->context = ctx;
  e->location = point;
  e->sourceActions = sourceActions;
  e->dropAction = dropAction;
  e->accepted = 1;
  jc_evt_init(o, ctx);
  if (ctx) {
    awt_drop_ctx *c = dropctx_of(ctx);
    c->location = point;
    c->sourceActions = sourceActions;
    c->dropAction = dropAction;
  }
  return o;
}
static int64_t dnd_mk_drop_event(const char *cls, int64_t ctx, int32_t sourceActions, int32_t dropAction) {
  int64_t o = new_obj(cls);
  awt_drop_event *e = dropevt_of(o);
  memset(e, 0, sizeof(*e));
  e->context = ctx;
  e->sourceActions = sourceActions;
  e->dropAction = dropAction;
  jc_evt_init(o, ctx);
  return o;
}
static int64_t dnd_mk_drop_drop_event(int64_t ctx, int64_t point, int32_t sourceActions, int32_t dropAction, int32_t local) {
  int64_t o = new_obj("java/awt/dnd/DropTargetDropEvent");
  awt_drop_event *e = dropevt_of(o);
  memset(e, 0, sizeof(*e));
  e->context = ctx;
  e->location = point;
  e->sourceActions = sourceActions;
  e->dropAction = dropAction;
  e->accepted = 1;
  e->isLocal = local;
  jc_evt_init(o, ctx);
  if (ctx) {
    awt_drop_ctx *c = dropctx_of(ctx);
    c->location = point;
    c->sourceActions = sourceActions;
    c->dropAction = dropAction;
    c->isLocal = local;
  }
  return o;
}
static int64_t dnd_find_target(int32_t x, int32_t y) {
  if (!g_dnd_targets) return 0;
  int32_t n = jc_list_size(g_dnd_targets);
  for (int32_t i = 0; i < n; i++) {
    int64_t t = jc_list_get(g_dnd_targets, i);
    awt_drop_target *dt = droptarget_of(t);
    if (!dt->active || !dt->component) continue;
    awt_comp *c = comp_of(dt->component);
    if (x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h) return t;
  }
  for (int32_t i = 0; i < n; i++) {
    int64_t t = jc_list_get(g_dnd_targets, i);
    awt_drop_target *dt = droptarget_of(t);
    if (dt->active && dt->component) return t;
  }
  return 0;
}
static void dnd_start(int64_t ds, int64_t gesture, int64_t cursor, int64_t image,
                      int64_t offset, int64_t transferable, int64_t listener, int64_t fmap) {
  if (!gesture || !transferable) {
    throw_cls("java/awt/dnd/InvalidDnDOperationException", "invalid drag operation");
    return;
  }
  if (ds && fmap) dragsource_of(ds)->flavorMap = fmap;
  int64_t ctx = dnd_ctx_make(ds ? ds : dnd_gesture_source(gesture), gesture, cursor,
                             image, offset, transferable, listener);
  awt_drag_ctx *dc = dragctx_of(ctx);
  int32_t x = 0, y = 0;
  awt_gesture_event *g = gesture_of(gesture);
  if (g->origin) { x = point_x(g->origin); y = point_y(g->origin); }
  int32_t action = dc->sourceActions ? dc->sourceActions : 1;
  int64_t enter = dnd_mk_drag_event("java/awt/dnd/DragSourceDragEvent", ctx,
                                    action, action, 0, x, y, 1);
  dragctx_dispatch(ctx, "dragEnter", "(Ljava/awt/dnd/DragSourceDragEvent;)V", enter);
  int64_t target = dnd_find_target(x, y);
  int32_t success = 0, dropped = 0;
  if (target) {
    awt_drop_target *dt = droptarget_of(target);
    int64_t tctx_id = dnd_drop_context(target);
    awt_drop_ctx *tctx = dropctx_of(tctx_id);
    tctx->transferable = transferable;
    tctx->targetActions = action;
    tctx->dropAction = action;
    tctx->sourceActions = action;
    tctx->accepted = 1;
    tctx->dropAccepted = 0;
    tctx->dropComplete = 0;
    tctx->inDrop = 1;
    tctx->isLocal = 1;
    int32_t lx = x, ly = y;
    if (dt->component) { awt_comp *c = comp_of(dt->component); lx -= c->x; ly -= c->y; }
    int64_t point = new_point(lx, ly);
    tctx->location = point;
    int64_t de = dnd_mk_drop_drag_event(tctx_id, point, action, action);
    tctx->accepted = 1;
    droptarget_dispatch(target, "dragEnter", "(Ljava/awt/dnd/DropTargetDragEvent;)V", de);
    int64_t over = dnd_mk_drop_drag_event(tctx_id, point, action, tctx->dropAction);
    droptarget_dispatch(target, "dragOver", "(Ljava/awt/dnd/DropTargetDragEvent;)V", over);
    if (tctx->accepted) {
      int64_t drop = dnd_mk_drop_drop_event(tctx_id, point, action, tctx->dropAction, 1);
      droptarget_dispatch(target, "drop", "(Ljava/awt/dnd/DropTargetDropEvent;)V", drop);
      success = tctx->dropAccepted && tctx->dropComplete;
      dropped = tctx->dropAction;
    } else {
      int64_t exit = dnd_mk_drop_event("java/awt/dnd/DropTargetEvent", tctx_id, 0, 0);
      droptarget_dispatch(target, "dragExit", "(Ljava/awt/dnd/DropTargetEvent;)V", exit);
    }
    tctx->inDrop = 0;
  }
  if (!success) {
    int64_t exit = dnd_mk_drag_event("java/awt/dnd/DragSourceEvent", ctx, 0, 0, 0, x, y, 1);
    dragctx_dispatch(ctx, "dragExit", "(Ljava/awt/dnd/DragSourceEvent;)V", exit);
  }
  dc->dropAction = dropped;
  dc->success = success;
  int64_t end = dnd_mk_src_drop_event(ctx, dropped, success, x, y, 1);
  dragctx_dispatch(ctx, "dragDropEnd", "(Ljava/awt/dnd/DragSourceDropEvent;)V", end);
}
static void dnd_fire_gesture(int64_t rec_id, int32_t action, int64_t point, int64_t events) {
  awt_recog *r = recog_of(rec_id);
  if (!r->listener) return;
  int64_t ge = dnd_mk_gesture(rec_id, action, point, events);
  int64_t av[1] = {ge};
  call_cb(r->listener, "java/awt/dnd/DragGestureListener", "dragGestureRecognized",
          "(Ljava/awt/dnd/DragGestureEvent;)V", av, 1, NULL);
}
static void dnd_handle_mouse_event(int64_t src, int64_t ev) {
  if (!src || !ev || !g_dnd_recogs) return;
  awt_event *me = ev_of(ev);
  if (!me) return;
  int32_t id = me->id;
  if (id != 501 && id != 506 && id != 502) return;
  int32_t n = jc_list_size(g_dnd_recogs);
  for (int32_t i = 0; i < n; i++) {
    int64_t rid = jc_list_get(g_dnd_recogs, i);
    awt_recog *r = recog_of(rid);
    if (r->component != src) continue;
    if (id == 501) {
      r->events = new_list();
      jc_list_add(r->events, ev);
      r->trigger = ev;
      r->triggered = 0;
    } else if (id == 506) {
      if (!r->events) r->events = new_list();
      jc_list_add(r->events, ev);
      r->trigger = ev;
      if (!r->triggered && r->listener && jc_list_size(r->events) >= 2) {
        int64_t first = jc_list_get(r->events, 0);
        awt_event *fe = ev_of(first);
        int32_t dx = me->x - (fe ? fe->x : me->x);
        int32_t dy = me->y - (fe ? fe->y : me->y);
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx >= 5 || dy >= 5) {
          r->triggered = 1;
          dnd_fire_gesture(rid, r->actions, new_point(me->x, me->y), r->events);
        }
      }
    } else if (id == 502) {
      r->triggered = 0;
      r->events = new_list();
      r->trigger = 0;
    }
  }
}
#include "jc_java2d_impl.h"
#include "jc_swing_impl.h"

/* ------------------------------------------------- native display peers */
static int64_t g_native_awt_windows[JC_GUI_MAX_WINDOWS + 1];

static int native_gui_active(void) {
  static int inited = 0;
  static int ok = 0;
  if (inited) return ok;
  inited = 1;
  if (jc_gui_available() && jc_gui_init()) {
    ok = 1;
    atexit(jc_gui_shutdown);
    (void)system_eq();
    edt_ensure();
  }
  return ok;
}

static int64_t awt_window_ancestor(int64_t o) {
  for (int guard = 0; o && guard < 64; guard++) {
    awt_comp *c = comp_of(o);
    if (c->native_win) return o;
    if (c->parent) { o = c->parent; continue; }
    jc_class *k = jc_class_of(o);
    for (; k; k = k->super) {
      if (k->name && (strcmp(k->name, "java/awt/Window") == 0 ||
                      strcmp(k->name, "java/awt/Frame") == 0 ||
                      strcmp(k->name, "java/awt/Dialog") == 0 ||
                      strcmp(k->name, "javax/swing/JFrame") == 0 ||
                      strcmp(k->name, "javax/swing/JDialog") == 0 ||
                      strcmp(k->name, "javax/swing/JWindow") == 0))
        return o;
    }
    break;
  }
  return 0;
}

static void awt_paint_basic_rec(int64_t o, int64_t g);

static void awt_paint_basic_rec(int64_t o, int64_t g) {
  if (!o || !g) return;
  awt_comp *c = comp_of(o);
  if (!c->visible) return;
  awt_graphics *gg = gfx_of(g);
  if (!gg || !gg->pix) return;
  awt_graphics saved = *gg;
  if (c->opaque || c->is_container) {
    int32_t bg = c->bg ? color_argb(c->bg) : 0xffc0c0c0;
    sw_fill(gg, 0, 0, c->w, c->h, bg);
  }
  void *paint_fn = jc_reflect_method_fn(jc_class_of(o), "paint", "(Ljava/awt/Graphics;)V");
  if (paint_fn) {
    int64_t argv[2] = {o, g};
    int64_t out = 0;
    jc_call_with_loader_caught(jc_class_of(o), paint_fn, argv, 2, &out);
  } else {
    const char *cn = jc_class_of(o)->name;
    if (c->text && (strstr(cn, "Label") || strstr(cn, "Button") || strstr(cn, "Checkbox") ||
                    strstr(cn, "CheckboxMenuItem") || strstr(cn, "MenuItem"))) {
      int64_t oldfont = gg->font;
      if (c->font) gg->font = c->font;
      if (strstr(cn, "Button") || strstr(cn, "Checkbox")) {
        sw_fill(gg, 1, 1, c->w - 2, c->h - 2, 0xffe0e0e0);
        sw_frame(gg, 0, 0, c->w, c->h, 0xff808080);
      }
      sw_set_color(gg, c->fg ? color_argb(c->fg) : 0xff000000);
      j2d_draw_string(gg, c->text, 4.0, (double)(c->h / 2 + 4));
      gg->font = oldfont;
    }
  }
  if (c->components) {
    int32_t n = jc_list_size(c->components);
    for (int32_t i = 0; i < n; i++) {
      int64_t ch = jc_list_get(c->components, i);
      awt_comp *cc = comp_of(ch);
      if (!cc->visible) continue;
      awt_graphics child = saved;
      double ox = cc->x, oy = cc->y;
      if (!child.xfInit) { child.xf[0]=1; child.xf[1]=0; child.xf[2]=0; child.xf[3]=1; child.xfInit=1; }
      child.xf[4] += ox; child.xf[5] += oy;
      int64_t cg = new_obj("java/awt/Graphics");
      awt_graphics *cgp = gfx_of(cg);
      *cgp = child;
      cgp->w = cc->x + cc->w; cgp->h = cc->y + cc->h;
      awt_paint_basic_rec(ch, cg);
    }
  }
  *gg = saved;
}

static void awt_native_render_window(int64_t o) {
  if (!o || !native_gui_active()) return;
  awt_comp *c = comp_of(o);
  if (!c->native_win) return;
  int32_t w = c->w > 0 ? c->w : 1, h = c->h > 0 ? c->h : 1;
  int64_t img = make_image(w, h, 2, "java/awt/image/BufferedImage");
  awt_image *im = image_of(img);
  if (!im || !im->pix) return;
  uint32_t bg = c->bg ? (uint32_t)color_argb(c->bg) : 0xffc0c0c0u;
  for (int32_t i = 0; i < w * h; i++) im->pix[i] = bg;
  int64_t g = make_graphics_for_image(img, "java/awt/Graphics2D");
  if (c->swing) {
    sw_layout(o);
    sw_paint_tree(o, g);
  } else {
    awt_paint_basic_rec(o, g);
  }
  c->backbuffer = img;
  jc_gui_window_present(c->native_win, im->pix, w, h);
  c->native_dirty = 0;
  c->native_last_render = jc_gui_now_ms();
}

static void awt_native_window_sync(int64_t o) {
  if (!o || !native_gui_active()) return;
  awt_comp *c = comp_of(o);
  if (!c->native_win) {
    char *title = c->title ? U(c->title) : NULL;
    int w = c->w > 0 ? c->w : 1, h = c->h > 0 ? c->h : 1;
    c->native_win = jc_gui_window_create(title ? title : "JC", c->x, c->y, w, h,
                                         c->resizable ? 1 : 0, c->undecorated ? 1 : 0);
    if (c->native_win > 0 && c->native_win <= JC_GUI_MAX_WINDOWS)
      g_native_awt_windows[c->native_win] = o;
  }
  if (c->native_win) {
    jc_gui_window_move(c->native_win, c->x, c->y);
    jc_gui_window_resize(c->native_win, c->w > 0 ? c->w : 1, c->h > 0 ? c->h : 1);
    jc_gui_window_show(c->native_win, 1);
    awt_native_render_window(o);
  }
}

static void awt_native_window_hide(int64_t o) {
  if (!o) return;
  awt_comp *c = comp_of(o);
  if (c->native_win) jc_gui_window_show(c->native_win, 0);
}

static void awt_native_window_destroy(int64_t o) {
  if (!o) return;
  awt_comp *c = comp_of(o);
  if (c->native_win > 0) {
    if (c->native_win <= JC_GUI_MAX_WINDOWS) g_native_awt_windows[c->native_win] = 0;
    jc_gui_window_destroy(c->native_win);
    c->native_win = 0;
  }
  c->native_dirty = 0;
}

static void awt_native_mark_dirty(int64_t o) {
  int64_t win = awt_window_ancestor(o);
  if (win) comp_of(win)->native_dirty = 1;
}

static void awt_native_bounds_changed(int64_t o) {
  awt_comp *c = comp_of(o);
  if (c->native_win) {
    jc_gui_window_move(c->native_win, c->x, c->y);
    jc_gui_window_resize(c->native_win, c->w > 0 ? c->w : 1, c->h > 0 ? c->h : 1);
  }
  awt_native_mark_dirty(o);
}

static int64_t awt_deepest_at(int64_t o, int32_t x, int32_t y, int32_t *lx, int32_t *ly) {
  awt_comp *c = comp_of(o);
  if (!c->visible || x < 0 || y < 0 || x >= c->w || y >= c->h) return 0;
  if (c->swing) {
    swing_extra *s = (swing_extra *)c->swing;
    if (s->contentPane && s->contentPane != o) {
      awt_comp *cc = comp_of(s->contentPane);
      if (cc->w > 0 && cc->h > 0 && x >= cc->x && y >= cc->y &&
          x < cc->x + cc->w && y < cc->y + cc->h) {
        int64_t hit = awt_deepest_at(s->contentPane, x - cc->x, y - cc->y, lx, ly);
        if (hit) return hit;
      }
    }
  }
  if (c->components) {
    for (int32_t i = jc_list_size(c->components) - 1; i >= 0; i--) {
      int64_t ch = jc_list_get(c->components, i);
      awt_comp *cc = comp_of(ch);
      int64_t hit = awt_deepest_at(ch, x - cc->x, y - cc->y, lx, ly);
      if (hit) return hit;
    }
  }
  *lx = x; *ly = y;
  return o;
}

static int64_t awt_find_native_window(int id, int32_t *x, int32_t *y) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS) return 0;
  int64_t o = g_native_awt_windows[id];
  if (!o) return 0;
  if (x) *x = 0;
  if (y) *y = 0;
  return o;
}

static void awt_native_post_mouse(int64_t source, int32_t id, int32_t x, int32_t y,
                                  int32_t button, int32_t click, int32_t state) {
  if (!source) return;
  int64_t ev = new_obj("java/awt/event/MouseEvent");
  awt_event *e = ev_of(ev);
  e->source = source; e->id = id; e->when = (int64_t)time(NULL) * 1000;
  e->modifiers = state; e->x = x; e->y = y; e->button = button; e->clickCount = click;
  jc_evt_init(ev, source);
  eq_post(system_eq(), ev);
}

static void awt_native_post_key(int64_t source, int32_t id, int32_t keycode,
                                int32_t keychar, int32_t state) {
  if (!source) return;
  int64_t ev = new_obj("java/awt/event/KeyEvent");
  awt_event *e = ev_of(ev);
  e->source = source; e->id = id; e->when = (int64_t)time(NULL) * 1000;
  e->modifiers = state; e->keyCode = keycode; e->keyChar = keychar;
  jc_evt_init(ev, source);
  eq_post(system_eq(), ev);
}

static void awt_native_post_window(int64_t source, int32_t id) {
  if (!source) return;
  int64_t ev = new_obj("java/awt/event/WindowEvent");
  awt_event *e = ev_of(ev);
  e->source = source; e->id = id; e->when = (int64_t)time(NULL) * 1000;
  jc_evt_init(ev, source);
  eq_post(system_eq(), ev);
}

static void awt_native_handle_event(const jc_gui_event *gev) {
  int32_t lx = 0, ly = 0;
  int64_t win = awt_find_native_window(gev->window, NULL, NULL);
  if (!win) return;
  awt_comp *wc = comp_of(win);
  switch (gev->type) {
    case JC_GUI_EVENT_WINDOW_CLOSE:
      awt_native_post_window(win, 201);
      wc->visible = 0; wc->showing = 0;
      awt_native_window_hide(win);
      break;
    case JC_GUI_EVENT_WINDOW_RESIZE:
      if (gev->width > 0 && gev->height > 0) {
        if (wc->w != gev->width || wc->h != gev->height) {
          wc->w = gev->width; wc->h = gev->height; wc->valid = 0;
          int64_t ev = new_obj("java/awt/event/ComponentEvent");
          awt_event *ce = ev_of(ev);
          ce->source = win; ce->id = 101; ce->when = (int64_t)time(NULL) * 1000;
          jc_evt_init(ev, win);
          eq_post(system_eq(), ev);
        }
        wc->native_dirty = 1;
      }
      break;
    case JC_GUI_EVENT_WINDOW_EXPOSE:
    case JC_GUI_EVENT_WINDOW_FOCUS_IN:
    case JC_GUI_EVENT_WINDOW_FOCUS_OUT:
      if (gev->type == JC_GUI_EVENT_WINDOW_EXPOSE) wc->native_dirty = 1;
      break;
    case JC_GUI_EVENT_MOUSE_MOVE:
    case JC_GUI_EVENT_MOUSE_DOWN:
    case JC_GUI_EVENT_MOUSE_UP: {
      int64_t target = awt_deepest_at(win, gev->x, gev->y, &lx, &ly);
      if (!target) { target = win; lx = gev->x; ly = gev->y; }
      int32_t id = gev->type == JC_GUI_EVENT_MOUSE_DOWN ? 501 :
                   gev->type == JC_GUI_EVENT_MOUSE_UP ? 502 : 503;
      if (gev->type == JC_GUI_EVENT_MOUSE_UP) {
        awt_native_post_mouse(target, 502, lx, ly, gev->button, 0, gev->state);
        awt_native_post_mouse(target, 500, lx, ly, gev->button, 1, gev->state);
      } else {
        awt_native_post_mouse(target, id, lx, ly, gev->button, gev->click_count, gev->state);
      }
      if (gev->type == JC_GUI_EVENT_MOUSE_UP) {
        const char *cn = jc_class_of(target)->name;
        if (strstr(cn, "Button")) {
          int64_t ev = new_obj("java/awt/event/ActionEvent");
          awt_event *ae = ev_of(ev);
          ae->source = target; ae->id = 1001; ae->when = (int64_t)time(NULL) * 1000;
          ae->command = comp_of(target)->actionCommand ? comp_of(target)->actionCommand : comp_of(target)->text;
          jc_evt_init(ev, target);
          eq_post(system_eq(), ev);
        }
      }
      wc->native_dirty = 1;
      break;
    }
    case JC_GUI_EVENT_KEY_DOWN:
    case JC_GUI_EVENT_KEY_UP:
    case JC_GUI_EVENT_CHAR:
      awt_native_post_key(win, gev->type == JC_GUI_EVENT_KEY_DOWN ? 401 :
                          gev->type == JC_GUI_EVENT_KEY_UP ? 402 : 400,
                          gev->keycode, (int32_t)gev->codepoint, gev->state);
      break;
    default:
      break;
  }
}

static void awt_native_pump(void) {
  if (!native_gui_active()) return;
  jc_gui_event ev;
  for (int i = 0; i < 64; i++) {
    if (!jc_gui_poll_event(&ev)) break;
    awt_native_handle_event(&ev);
  }
  int64_t now = jc_gui_now_ms();
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
    int64_t o = g_native_awt_windows[i];
    if (!o) continue;
    awt_comp *c = comp_of(o);
    if (c->native_win && c->showing && (c->native_dirty || now - c->native_last_render > 100)) {
      awt_native_render_window(o);
    }
  }
}

/* ------------------------------------------------------------- Robot */
static void awt_robot_inject_mouse(int32_t type, int32_t button, int32_t click) {
  int px = 0, py = 0, rx = 0, ry = 0;
  jc_gui_pointer_pos(&px, &py);
  int id = jc_gui_window_at(px, py, &rx, &ry);
  if (!id) return;
  jc_gui_event ev;
  memset(&ev, 0, sizeof ev);
  ev.type = type; ev.window = id; ev.x = rx; ev.y = ry;
  ev.button = button; ev.click_count = click;
  jc_gui_inject_event(&ev);
}
static void awt_robot_inject_key(int32_t type, int32_t keycode) {
  int id = jc_gui_focus_window();
  if (!id) {
    int px = 0, py = 0, rx = 0, ry = 0;
    jc_gui_pointer_pos(&px, &py);
    id = jc_gui_window_at(px, py, &rx, &ry);
  }
  if (!id) return;
  jc_gui_event ev;
  memset(&ev, 0, sizeof ev);
  ev.type = type; ev.window = id; ev.keycode = keycode;
  if (keycode >= 32 && keycode < 127) ev.codepoint = (uint32_t)keycode;
  else if (keycode == 10) ev.codepoint = '\n';
  else if (keycode == 9) ev.codepoint = '\t';
  jc_gui_inject_event(&ev);
  if (type == JC_GUI_EVENT_KEY_DOWN && ev.codepoint >= 32 && ev.codepoint < 127) {
    jc_gui_event ce = ev; ce.type = JC_GUI_EVENT_CHAR;
    jc_gui_inject_event(&ce);
  }
}

/* ----------------------------------------------------------- dispatcher */
static int64_t awt_dispatch(int32_t op, int64_t o,
                            int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                            int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                            int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                            int64_t a12, int64_t a13) {
  (void)a13;
  switch (op) {
    /* ---------------- events */
    case AWT_AWTEvent_init_init: {
      awt_event *e = ev_of(o);
      e->source = a0; e->id = (int32_t)a1; e->when = (int64_t)time(NULL)*1000;
      jc_evt_init(o, a0);
      return 0;
    }
    case AWT_AWTEvent_getID: return ev_of(o)->id;
    case AWT_AWTEvent_setSource: {
      ev_of(o)->source = a0;
      *(int64_t *)((char *)(intptr_t)o + 8) = a0;
      return 0;
    }
    case AWT_ActionEvent_getID:
    case AWT_ActionEvent_getActionCommand:
    case AWT_ActionEvent_getModifiers:
    case AWT_ActionEvent_getWhen: {
      awt_event *e = ev_of(o);
      if (op == AWT_ActionEvent_getID) return e->id;
      if (op == AWT_ActionEvent_getActionCommand) return e->command;
      if (op == AWT_ActionEvent_getWhen) return e->when;
      return e->modifiers;
    }
    case AWT_ActionEvent_init_init: {
      awt_event *e = ev_of(o);
      e->source = a0; e->id = (int32_t)a1; e->command = a2;
      e->when = (int64_t)time(NULL)*1000;
      jc_evt_init(o, a0);
      return 0;
    }
    case AWT_ActionEvent_init_init_2: {
      awt_event *e = ev_of(o);
      e->source = a0; e->id = (int32_t)a1; e->command = a2; e->when = a3; e->modifiers = (int32_t)a4;
      jc_evt_init(o, a0);
      return 0;
    }
    case AWT_ComponentEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; jc_evt_init(o, a0); return 0;
    }
    case AWT_ComponentEvent_getComponent: return ev_of(o)->source;
    case AWT_ContainerEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->arg = a2; jc_evt_init(o, a0); return 0;
    }
    case AWT_ContainerEvent_getContainer: return ev_of(o)->source;
    case AWT_ContainerEvent_getChild: return ev_of(o)->arg;
    case AWT_WindowEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; jc_evt_init(o, a0); return 0;
    }
    case AWT_WindowEvent_init_init_2: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->arg = a2; jc_evt_init(o, a0); return 0;
    }
    case AWT_WindowEvent_init_init_3: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->oldState = (int32_t)a2; e->newState = (int32_t)a3; jc_evt_init(o, a0); return 0;
    }
    case AWT_WindowEvent_init_init_4: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->arg = a2; e->oldState = (int32_t)a3; e->newState = (int32_t)a4; jc_evt_init(o, a0); return 0;
    }
    case AWT_WindowEvent_getWindow: return ev_of(o)->source;
    case AWT_WindowEvent_getOppositeWindow: return ev_of(o)->arg;
    case AWT_WindowEvent_getOldState: return ev_of(o)->oldState;
    case AWT_WindowEvent_getNewState: return ev_of(o)->newState;
    case AWT_WindowEvent_getChangedState: return ev_of(o)->oldState;
    case AWT_FocusEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; jc_evt_init(o, a0); return 0;
    }
    case AWT_FocusEvent_init_init_2: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->temporary = (int32_t)a2; jc_evt_init(o, a0); return 0;
    }
    case AWT_FocusEvent_init_init_3: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->temporary = (int32_t)a2; e->arg = a3; jc_evt_init(o, a0); return 0;
    }
    case AWT_FocusEvent_isTemporary: return ev_of(o)->temporary;
    case AWT_FocusEvent_getOppositeComponent: return ev_of(o)->arg;
    case AWT_InputEvent_getWhen: return ev_of(o)->when;
    case AWT_InputEvent_getModifiers: return ev_of(o)->modifiers;
    case AWT_InputEvent_getModifiersEx: return ev_of(o)->modifiers;
    case AWT_InputEvent_isShiftDown: return (ev_of(o)->modifiers & 1) != 0;
    case AWT_InputEvent_isControlDown: return (ev_of(o)->modifiers & 2) != 0;
    case AWT_InputEvent_isMetaDown: return (ev_of(o)->modifiers & 4) != 0;
    case AWT_InputEvent_isAltDown: return (ev_of(o)->modifiers & 8) != 0;
    case AWT_InputEvent_isAltGraphDown: return (ev_of(o)->modifiers & 32) != 0;
    case AWT_InputEvent_consume: ev_of(o)->consumed = 1; return 0;
    case AWT_InputEvent_isConsumed: return ev_of(o)->consumed;
    case AWT_InputEvent_getModifiersExText: {
      int32_t m = (int32_t)a0;
      char buf[128]; buf[0] = 0;
      if (m & 64) strcat(buf, "Shift");
      if (m & 128) { if (buf[0]) strcat(buf, "+"); strcat(buf, "Ctrl"); }
      if (m & 256) { if (buf[0]) strcat(buf, "+"); strcat(buf, "Meta"); }
      if (m & 512) { if (buf[0]) strcat(buf, "+"); strcat(buf, "Alt"); }
      if (m & 1024) { if (buf[0]) strcat(buf, "+"); strcat(buf, "Button1"); }
      if (m & 2048) { if (buf[0]) strcat(buf, "+"); strcat(buf, "Button2"); }
      if (m & 4096) { if (buf[0]) strcat(buf, "+"); strcat(buf, "Button3"); }
      return S(buf);
    }
    case AWT_MouseEvent_init_init:
    case AWT_MouseEvent_init_init_2:
    case AWT_MouseEvent_init_init_3: {
      awt_event *e = ev_of(o);
      e->source = a0; e->id = (int32_t)a1; e->when = a2; e->modifiers = (int32_t)a3;
      e->x = (int32_t)a4; e->y = (int32_t)a5; e->clickCount = (int32_t)a6;
      if (op == AWT_MouseEvent_init_init) {
        e->button = 0;
      } else if (op == AWT_MouseEvent_init_init_2) {
        e->button = (int32_t)a8;
      } else {
        e->button = (int32_t)a10;
      }
      jc_evt_init(o, a0);
      return 0;
    }
    case AWT_MouseEvent_getX: return ev_of(o)->x;
    case AWT_MouseEvent_getY: return ev_of(o)->y;
    case AWT_MouseEvent_getPoint: return new_point(ev_of(o)->x, ev_of(o)->y);
    case AWT_MouseEvent_getClickCount: return ev_of(o)->clickCount;
    case AWT_MouseEvent_getButton: return ev_of(o)->button;
    case AWT_MouseEvent_translatePoint: ev_of(o)->x += (int32_t)a0; ev_of(o)->y += (int32_t)a1; return 0;
    case AWT_MouseEvent_getLocationOnScreen: return new_point(ev_of(o)->x, ev_of(o)->y);
    case AWT_MouseWheelEvent_init_init:
    case AWT_MouseWheelEvent_init_init_2: {
      awt_event *e = ev_of(o);
      e->source = a0; e->id = (int32_t)a1; e->when = a2; e->modifiers = (int32_t)a3;
      e->x = (int32_t)a4; e->y = (int32_t)a5; e->clickCount = (int32_t)a6;
      if (op == AWT_MouseWheelEvent_init_init) {
        e->scrollType = (int32_t)a8; e->scrollAmount = (int32_t)a9; e->wheelRotation = (int32_t)a10;
        e->preciseWheel = (double)e->wheelRotation;
      } else {
        e->button = (int32_t)a8;
        e->scrollType = (int32_t)a10; e->scrollAmount = (int32_t)a11; e->wheelRotation = (int32_t)a12;
        e->preciseWheel = (double)e->wheelRotation;
      }
      jc_evt_init(o, a0);
      return 0;
    }
    case AWT_MouseWheelEvent_getWheelRotation: return ev_of(o)->wheelRotation;
    case AWT_MouseWheelEvent_getScrollAmount: return ev_of(o)->scrollAmount;
    case AWT_MouseWheelEvent_getScrollType: return ev_of(o)->scrollType;
    case AWT_MouseWheelEvent_getPreciseWheelRotation: return d_bits(ev_of(o)->preciseWheel);
    case AWT_KeyEvent_init_init:
    case AWT_KeyEvent_init_init_2:
    case AWT_KeyEvent_init_init_3: {
      awt_event *e = ev_of(o);
      e->source = a0; e->id = (int32_t)a1; e->when = a2; e->modifiers = (int32_t)a3;
      e->keyCode = (int32_t)a4;
      if (op == AWT_KeyEvent_init_init_2 || op == AWT_KeyEvent_init_init_3) e->keyChar = (int32_t)a5;
      if (op == AWT_KeyEvent_init_init_3) { e->keyLocation = (int32_t)a6; }
      jc_evt_init(o, a0);
      return 0;
    }
    case AWT_KeyEvent_getKeyCode: return ev_of(o)->keyCode;
    case AWT_KeyEvent_getKeyChar: return ev_of(o)->keyChar;
    case AWT_KeyEvent_getKeyLocation: return ev_of(o)->keyLocation;
    case AWT_KeyEvent_isActionKey: {
      int32_t k = ev_of(o)->keyCode;
      return k == 10 || k == 8 || k == 9 || k == 27 || (k >= 33 && k <= 40) || k == 127 || k == 155;
    }
    case AWT_KeyEvent_getKeyText: {
      int32_t k = (int32_t)a0;
      char buf[64];
      if (k >= 65 && k <= 90) { buf[0]=(char)k; buf[1]=0; }
      else if (k >= 48 && k <= 57) { buf[0]=(char)k; buf[1]=0; }
      else switch (k) {
        case 10: strcpy(buf,"Enter"); break;
        case 8: strcpy(buf,"Backspace"); break;
        case 9: strcpy(buf,"Tab"); break;
        case 27: strcpy(buf,"Escape"); break;
        case 32: strcpy(buf,"Space"); break;
        case 37: strcpy(buf,"Left"); break;
        case 38: strcpy(buf,"Up"); break;
        case 39: strcpy(buf,"Right"); break;
        case 40: strcpy(buf,"Down"); break;
        case 127: strcpy(buf,"Delete"); break;
        case 16: strcpy(buf,"Shift"); break;
        case 17: strcpy(buf,"Ctrl"); break;
        case 18: strcpy(buf,"Alt"); break;
        default: snprintf(buf,sizeof buf,"Unknown keyCode: 0x%x", k); break;
      }
      return S(buf);
    }
    case AWT_KeyEvent_getKeyModifiersText: {
      int32_t m = (int32_t)a0;
      char buf[128]; buf[0]=0;
      if (m & 1) strcat(buf,"Shift");
      if (m & 2) { if(buf[0]) strcat(buf,"+"); strcat(buf,"Ctrl"); }
      if (m & 8) { if(buf[0]) strcat(buf,"+"); strcat(buf,"Alt"); }
      if (m & 4) { if(buf[0]) strcat(buf,"+"); strcat(buf,"Meta"); }
      return S(buf);
    }
    case AWT_InvocationEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = 1200; e->arg = a1;
      e->when = (int64_t)time(NULL)*1000; jc_evt_init(o, a0); return 0;
    }
    case AWT_InvocationEvent_init_init_2: {
      awt_event *e = ev_of(o); e->source = a0; e->id = 1200; e->arg = a1; e->arg2 = a2;
      e->when = (int64_t)time(NULL)*1000; jc_evt_init(o, a0); return 0;
    }
    case AWT_PaintEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->arg = a2; jc_evt_init(o, a0); return 0;
    }
    case AWT_PaintEvent_getUpdateRect: return ev_of(o)->arg;
    case AWT_TextEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; jc_evt_init(o, a0); return 0;
    }
    case AWT_ItemEvent_init_init: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->arg = a2; e->stateChange = (int32_t)a3;
      jc_evt_init(o, a0); return 0;
    }
    case AWT_ItemEvent_getItem: return ev_of(o)->arg;
    case AWT_ItemEvent_getItemSelectable: return ev_of(o)->source;
    case AWT_ItemEvent_getStateChange: return ev_of(o)->stateChange;
    case AWT_AdjustmentEvent_init_init:
    case AWT_AdjustmentEvent_init_init_2: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->adjustmentType = (int32_t)a2;
      e->x = (int32_t)a3;
      if (op == AWT_AdjustmentEvent_init_init_2) e->valueAdjusting = (int32_t)a4;
      jc_evt_init(o, a0); return 0;
    }
    case AWT_AdjustmentEvent_getAdjustable: return ev_of(o)->source;
    case AWT_AdjustmentEvent_getValue: return ev_of(o)->x;
    case AWT_AdjustmentEvent_getAdjustmentType: return ev_of(o)->adjustmentType;
    case AWT_AdjustmentEvent_getValueIsAdjusting: return ev_of(o)->valueAdjusting;
    case AWT_HierarchyEvent_init_init:
    case AWT_HierarchyEvent_init_init_2: {
      awt_event *e = ev_of(o); e->source = a0; e->id = (int32_t)a1; e->arg = a2; e->arg2 = a3;
      if (op == AWT_HierarchyEvent_init_init_2) e->when = a4;
      jc_evt_init(o, a0); return 0;
    }
    case AWT_HierarchyEvent_getChanged: return ev_of(o)->arg;
    case AWT_HierarchyEvent_getChangedParent: return ev_of(o)->arg2;
    case AWT_HierarchyEvent_getChangeFlags: return ev_of(o)->when;

    /* ---------------- EventQueue */
    case AWT_EventQueue_init_init: eq_of(o); return 0;
    case AWT_EventQueue_postEvent: eq_post(o, a0); return 0;
    case AWT_EventQueue_getNextEvent: return eq_pop_block(o);
    case AWT_EventQueue_peekEvent: return eq_peek(o, 0);
    case AWT_EventQueue_peekEvent_2: return eq_peek(o, (int32_t)a0);
    case AWT_EventQueue_getMostRecentEventTime: return g_most_recent_time;
    case AWT_EventQueue_getCurrentEvent: return g_current_event;
    case AWT_EventQueue_isDispatchThread:
      return g_edt_started && pthread_equal(g_edt, pthread_self());
    case AWT_EventQueue_invokeLater: {
      int64_t r = a0;
      int64_t ev = new_obj("java/awt/event/InvocationEvent");
      awt_event *e = ev_of(ev); e->id = 1200; e->arg = r; e->when = (int64_t)time(NULL)*1000;
      eq_post(system_eq(), ev);
      return 0;
    }
    case AWT_EventQueue_invokeAndWait: {
      int64_t r = a0;
      if (g_edt_started && pthread_equal(g_edt, pthread_self())) {
        throw_cls("java/lang/Error", "Cannot call invokeAndWait from the event dispatcher thread");
        return 0;
      }
      awt_wait *w = (awt_wait *)GC_MALLOC(sizeof(awt_wait));
      memset(w, 0, sizeof(*w));
      pthread_mutex_init(&w->mu, NULL);
      pthread_cond_init(&w->cv, NULL);
      int64_t ev = new_obj("java/awt/event/InvocationEvent");
      awt_event *e = ev_of(ev); e->id = 1200; e->arg = r; e->when = (int64_t)time(NULL)*1000;
      e->arg3 = (int64_t)(intptr_t)w;
      eq_post(system_eq(), ev);
      pthread_mutex_lock(&w->mu);
      while (!w->done) jc_cond_wait(&w->cv, &w->mu);
      pthread_mutex_unlock(&w->mu);
      return 0;
    }
    case AWT_EventQueue_push: return 0;

    /* ---------------- Toolkit / environment */
    case AWT_Toolkit_getDefaultToolkit: {
      static int64_t tk = 0;
      if (!tk) tk = new_obj("java/awt/Toolkit");
      return tk;
    }
    case AWT_Toolkit_getSystemEventQueue: return system_eq();
    case AWT_Toolkit_getScreenSize: {
      if (is_headless()) { throw_headless(); return 0; }
      int sw = 0, sh = 0;
      if (native_gui_active() && jc_gui_screen_size(&sw, &sh) && sw > 0 && sh > 0)
        return new_dim(sw, sh);
      return new_dim(1920, 1080);
    }
    case AWT_Toolkit_getScreenResolution: {
      if (is_headless()) { throw_headless(); return 0; }
      int dpi = native_gui_active() ? jc_gui_screen_dpi() : 0;
      return dpi > 0 ? dpi : 96;
    }
    case AWT_Toolkit_getScreenInsets: {
      int64_t ins = new_obj("java/awt/Insets");
      *(int64_t *)((char *)(intptr_t)ins + 8) = 0;
      *(int64_t *)((char *)(intptr_t)ins + 16) = 0;
      *(int64_t *)((char *)(intptr_t)ins + 24) = 0;
      *(int64_t *)((char *)(intptr_t)ins + 32) = 0;
      return ins;
    }
    case AWT_Toolkit_getFontMetrics: {
      int64_t fm = new_obj("java/awt/FontMetrics");
      int64_t *st = (int64_t *)state8(fm, 16);
      st[0] = a0 ? a0 : default_font();
      return fm;
    }
    case AWT_Toolkit_sync:
    case AWT_Toolkit_beep: return 0;
    case AWT_Toolkit_getSystemClipboard:
    case AWT_Toolkit_getSystemSelection: {
      if (is_headless()) { throw_headless(); return 0; }
      static int64_t sysClip = 0, sysSel = 0;
      int64_t *slot = op == AWT_Toolkit_getSystemClipboard ? &sysClip : &sysSel;
      if (!*slot) {
        *slot = new_obj("java/awt/datatransfer/Clipboard");
        awt_clip *cp = (awt_clip *)state8(*slot, sizeof(awt_clip));
        cp->name = S(op == AWT_Toolkit_getSystemClipboard ? "System Clipboard" : "System Selection");
      }
      return *slot;
    }
    case AWT_Toolkit_getMenuShortcutKeyMask: return 2;
    case AWT_Toolkit_getMenuShortcutKeyMaskEx: return 128;
    case AWT_Toolkit_createImage:
    case AWT_Toolkit_createImage_2:
    case AWT_Toolkit_createImage_3:
    case AWT_Toolkit_getImage: {
      int32_t w = 1, h = 1;
      if (op == AWT_Toolkit_createImage_2) { w = (int32_t)a1; h = (int32_t)a2; }
      if (op == AWT_Toolkit_createImage || op == AWT_Toolkit_createImage_2) {
        int64_t bytes = a0;
        if (bytes) {
          int32_t n = arr_len(bytes);
          unsigned char *p = (unsigned char *)((jc_array *)(intptr_t)bytes)->data;
          if (n >= 24 && p[0] == 0x89 && p[1] == 'P' && p[2] == 'N' && p[3] == 'G') {
            uint32_t pw = ((uint32_t)p[16]<<24)|((uint32_t)p[17]<<16)|((uint32_t)p[18]<<8)|p[19];
            uint32_t ph = ((uint32_t)p[20]<<24)|((uint32_t)p[21]<<16)|((uint32_t)p[22]<<8)|p[23];
            if (pw > 0 && ph > 0 && pw < 8192 && ph < 8192) { w = (int32_t)pw; h = (int32_t)ph; }
          }
        }
      }
      return make_image(w, h, 2, "java/awt/Image");
    }
    case AWT_Toolkit_prepareImage: return 1;
    case AWT_Toolkit_checkImage: return 32;
    case AWT_Toolkit_getBestCursorSize: return new_dim(32, 32);
    case AWT_Toolkit_getMaximumCursorColors: return 256;
    case AWT_Toolkit_createCustomCursor: {
      int64_t c = new_obj("java/awt/Cursor");
      *(int32_t *)((char *)(intptr_t)c + 8) = -1;
      return c;
    }
    case AWT_Toolkit_getProperty: {
      int64_t v = jc_system_getProperty(a0);
      return v ? v : a1;
    }
    case AWT_Toolkit_isAlwaysOnTopSupported: return 0;
    case AWT_GraphicsEnvironment_isHeadless: return is_headless();
    case AWT_GraphicsEnvironment_getLocalGraphicsEnvironment: {
      static int64_t ge = 0;
      if (!ge) ge = new_obj("java/awt/GraphicsEnvironment");
      return ge;
    }
    case AWT_GraphicsEnvironment_getAvailableFontFamilyNames: {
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
      int64_t arr = new_array_ref("[Ljava/lang/String;", 5);
      for (int i = 0; i < 5; i++) arr_set(arr, i, S(fb[i]));
      return arr;
    }
    case AWT_GraphicsEnvironment_getAllFonts: {
      static const char *fb[] = {"Dialog", "DialogInput", "Monospaced", "SansSerif", "Serif"};
      int n = native_gui_active() ? jc_font_family_count() : 0;
      if (n <= 0) n = 5;
      int64_t arr = new_array_ref("[Ljava/awt/Font;", n);
      for (int i = 0; i < n; i++) {
        int64_t f = new_obj("java/awt/Font");
        awt_font *ft = (awt_font *)state8(f, sizeof(awt_font));
        const char *nm = n > 5 ? jc_font_family_name(i) : fb[i];
        ft->name = S(nm ? nm : "Dialog"); ft->style = 0; ft->size = 12;
        arr_set(arr, i, f);
      }
      return arr;
    }
    case AWT_GraphicsEnvironment_getDefaultScreenDevice: {
      static int64_t gd = 0;
      if (!gd) gd = new_obj("java/awt/GraphicsDevice");
      return gd;
    }
    case AWT_GraphicsEnvironment_getScreenDevices: {
      int64_t arr = new_array_ref("[Ljava/awt/GraphicsDevice;", 1);
      arr_set(arr, 0, new_obj("java/awt/GraphicsDevice"));
      return arr;
    }
    case AWT_GraphicsEnvironment_getCenterPoint: {
      int sw = 1920, sh = 1080;
      if (native_gui_active()) jc_gui_screen_size(&sw, &sh);
      return new_point(sw / 2, sh / 2);
    }
    case AWT_GraphicsDevice_getDefaultConfiguration: return new_obj("java/awt/GraphicsConfiguration");
    case AWT_GraphicsDevice_getIDstring: return S("Default Screen Device");
    case AWT_GraphicsDevice_getType: return 0;
    case AWT_GraphicsConfiguration_getBounds: {
      int sw = 1920, sh = 1080;
      if (native_gui_active()) jc_gui_screen_size(&sw, &sh);
      return new_rect(0, 0, sw, sh);
    }
    case AWT_GraphicsConfiguration_getDevice: return new_obj("java/awt/GraphicsDevice");
    case AWT_GraphicsConfiguration_createCompatibleImage:
      return make_image((int32_t)a0, (int32_t)a1, 2, "java/awt/image/BufferedImage");
    case AWT_GraphicsConfiguration_createCompatibleImage_2:
      return make_image((int32_t)a0, (int32_t)a1, (int32_t)a2, "java/awt/image/BufferedImage");
    case AWT_GraphicsConfiguration_getDefaultTransform: {
      int64_t t = new_obj("java/awt/geom/AffineTransform");
      awt_affine *af = (awt_affine *)state8(t, sizeof(awt_affine));
      af->a=1; af->d=1;
      return t;
    }

    /* ---------------- Point/Dimension/Rectangle/Insets/Polygon */
    case AWT_Point_init_init: set_point(o, 0, 0); return 0;
    case AWT_Point_init_init_2: set_point(o, (int32_t)a0, (int32_t)a1); return 0;
    case AWT_Point_init_init_3: set_point(o, (int32_t)bits_d(a0), (int32_t)bits_d(a1)); return 0;
    case AWT_Point_init_init_4: set_point(o, point_x(a0), point_y(a0)); return 0;
    case AWT_Point_getX: return d_bits((double)point_x(o));
    case AWT_Point_getY: return d_bits((double)point_y(o));
    case AWT_Point_getLocation: return new_point(point_x(o), point_y(o));
    case AWT_Point_setLocation: set_point(o, (int32_t)bits_d(a0), (int32_t)bits_d(a1)); return 0;
    case AWT_Point_setLocation_2: set_point(o, (int32_t)a0, (int32_t)a1); return 0;
    case AWT_Point_setLocation_3: set_point(o, point_x(a0), point_y(a0)); return 0;
    case AWT_Point_translate: set_point(o, point_x(o)+(int32_t)a0, point_y(o)+(int32_t)a1); return 0;
    case AWT_Point_distance: {
      double dx = point_x(o)-point_x(a0), dy = point_y(o)-point_y(a0);
      return d_bits(sqrt(dx*dx+dy*dy));
    }
    case AWT_Point_distance_2: {
      double dx = point_x(o)-bits_d(a0), dy = point_y(o)-bits_d(a1);
      return d_bits(sqrt(dx*dx+dy*dy));
    }
    case AWT_Point_distanceSq: {
      double dx = point_x(o)-point_x(a0), dy = point_y(o)-point_y(a0);
      return d_bits(dx*dx+dy*dy);
    }
    case AWT_Point_distanceSq_2: {
      double dx = point_x(o)-bits_d(a0), dy = point_y(o)-bits_d(a1);
      return d_bits(dx*dx+dy*dy);
    }
    case AWT_Point_equals: return a0 && strcmp(jc_class_of(a0)->name, "java/awt/Point")==0 &&
                                 point_x(o)==point_x(a0) && point_y(o)==point_y(a0);
    case AWT_Point_hashCode: return (int32_t)(point_x(o)*31 + point_y(o));
    case AWT_Point_toString: {
      char b[128]; snprintf(b,sizeof b,"java.awt.Point[x=%d,y=%d]", point_x(o), point_y(o)); return S(b);
    }
    case AWT_Dimension_init_init: set_dim(o,0,0); return 0;
    case AWT_Dimension_init_init_2: set_dim(o,(int32_t)a0,(int32_t)a1); return 0;
    case AWT_Dimension_init_init_3: set_dim(o,dim_w(a0),dim_h(a0)); return 0;
    case AWT_Dimension_getWidth: return d_bits((double)dim_w(o));
    case AWT_Dimension_getHeight: return d_bits((double)dim_h(o));
    case AWT_Dimension_getSize: return new_dim(dim_w(o), dim_h(o));
    case AWT_Dimension_setSize: set_dim(o,(int32_t)bits_d(a0),(int32_t)bits_d(a1)); return 0;
    case AWT_Dimension_setSize_2: set_dim(o,(int32_t)a0,(int32_t)a1); return 0;
    case AWT_Dimension_setSize_3: set_dim(o,dim_w(a0),dim_h(a0)); return 0;
    case AWT_Dimension_equals: return a0 && strcmp(jc_class_of(a0)->name,"java/awt/Dimension")==0 &&
                                      dim_w(o)==dim_w(a0) && dim_h(o)==dim_h(a0);
    case AWT_Dimension_hashCode: return (int32_t)(dim_w(o)*31 + dim_h(o));
    case AWT_Dimension_toString: {
      char b[128]; snprintf(b,sizeof b,"java.awt.Dimension[width=%d,height=%d]", dim_w(o), dim_h(o)); return S(b);
    }
    case AWT_Rectangle_init_init: rect_set_i(o,0,0,0,0); return 0;
    case AWT_Rectangle_init_init_2: rect_set_i(o,(int32_t)a0,(int32_t)a1,(int32_t)a2,(int32_t)a3); return 0;
    case AWT_Rectangle_init_init_3: rect_set_i(o, point_x(a0), point_y(a0), dim_w(a1), dim_h(a1)); return 0;
    case AWT_Rectangle_init_init_4: rect_set_i(o, point_x(a0), point_y(a0), 0, 0); return 0;
    case AWT_Rectangle_init_init_5: rect_set_i(o, 0, 0, dim_w(a0), dim_h(a0)); return 0;
    case AWT_Rectangle_init_init_6: { int32_t x,y,w,h; rect_get_i(a0,&x,&y,&w,&h); rect_set_i(o,x,y,w,h); return 0; }
    case AWT_Rectangle_getX: return d_bits((double)(int32_t)*(int64_t *)((char *)(intptr_t)o+8));
    case AWT_Rectangle_getY: return d_bits((double)(int32_t)*(int64_t *)((char *)(intptr_t)o+16));
    case AWT_Rectangle_getWidth: return d_bits((double)(int32_t)*(int64_t *)((char *)(intptr_t)o+24));
    case AWT_Rectangle_getHeight: return d_bits((double)(int32_t)*(int64_t *)((char *)(intptr_t)o+32));
    case AWT_Rectangle_getLocation: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); return new_point(x,y); }
    case AWT_Rectangle_getSize: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); return new_dim(w,h); }
    case AWT_Rectangle_setLocation: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); rect_set_i(o,(int32_t)a0,(int32_t)a1,w,h); return 0; }
    case AWT_Rectangle_setLocation_2: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); rect_set_i(o,point_x(a0),point_y(a0),w,h); return 0; }
    case AWT_Rectangle_setSize: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); rect_set_i(o,x,y,(int32_t)a0,(int32_t)a1); return 0; }
    case AWT_Rectangle_setSize_2: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); rect_set_i(o,x,y,dim_w(a0),dim_h(a0)); return 0; }
    case AWT_Rectangle_setBounds: rect_set_i(o,(int32_t)a0,(int32_t)a1,(int32_t)a2,(int32_t)a3); return 0;
    case AWT_Rectangle_setBounds_2: { int32_t x,y,w,h; rect_get_i(a0,&x,&y,&w,&h); rect_set_i(o,x,y,w,h); return 0; }
    case AWT_Rectangle_translate: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); rect_set_i(o,x+(int32_t)a0,y+(int32_t)a1,w,h); return 0; }
    case AWT_Rectangle_grow: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); rect_set_i(o,x-(int32_t)a0,y-(int32_t)a1,w+2*(int32_t)a0,h+2*(int32_t)a1); return 0; }
    case AWT_Rectangle_add: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t nx=(int32_t)a0, ny=(int32_t)a1;
      int32_t x0 = x < nx ? x : nx, y0 = y < ny ? y : ny;
      int32_t x1 = (x+w) > nx ? (x+w) : nx, y1 = (y+h) > ny ? (y+h) : ny;
      rect_set_i(o,x0,y0,x1-x0,y1-y0);
      return 0;
    }
    case AWT_Rectangle_add_2: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t nx=point_x(a0), ny=point_y(a0);
      int32_t x0 = x < nx ? x : nx, y0 = y < ny ? y : ny;
      int32_t x1 = (x+w) > nx ? (x+w) : nx, y1 = (y+h) > ny ? (y+h) : ny;
      rect_set_i(o,x0,y0,x1-x0,y1-y0); return 0;
    }
    case AWT_Rectangle_add_3: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t rx,ry,rw,rh; rect_get_i(a0,&rx,&ry,&rw,&rh);
      int32_t x0=x<rx?x:rx, y0=y<ry?y:ry;
      int32_t x1=(x+w)>(rx+rw)?(x+w):(rx+rw), y1=(y+h)>(ry+rh)?(y+h):(ry+rh);
      rect_set_i(o,x0,y0,x1-x0,y1-y0); return 0;
    }
    case AWT_Rectangle_contains: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      return (int32_t)a0>=x && (int32_t)a1>=y && (int32_t)a0<x+w && (int32_t)a1<y+h;
    }
    case AWT_Rectangle_contains_2: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      return point_x(a0)>=x && point_y(a0)>=y && point_x(a0)<x+w && point_y(a0)<y+h;
    }
    case AWT_Rectangle_contains_3: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t rx,ry,rw,rh; rect_get_i(a0,&rx,&ry,&rw,&rh);
      return rx>=x && ry>=y && rx+rw<=x+w && ry+rh<=y+h;
    }
    case AWT_Rectangle_intersects: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t rx,ry,rw,rh; rect_get_i(a0,&rx,&ry,&rw,&rh);
      return x < rx+rw && rx < x+w && y < ry+rh && ry < y+h;
    }
    case AWT_Rectangle_intersection: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t rx,ry,rw,rh; rect_get_i(a0,&rx,&ry,&rw,&rh);
      int32_t x0=x>rx?x:rx, y0=y>ry?y:ry;
      int32_t x1=(x+w)<(rx+rw)?(x+w):(rx+rw), y1=(y+h)<(ry+rh)?(y+h):(ry+rh);
      return new_rect(x0,y0,x1>x0?x1-x0:0,y1>y0?y1-y0:0);
    }
    case AWT_Rectangle_union: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int32_t rx,ry,rw,rh; rect_get_i(a0,&rx,&ry,&rw,&rh);
      int32_t x0=x<rx?x:rx, y0=y<ry?y:ry;
      int32_t x1=(x+w)>(rx+rw)?(x+w):(rx+rw), y1=(y+h)>(ry+rh)?(y+h):(ry+rh);
      return new_rect(x0,y0,x1-x0,y1-y0);
    }
    case AWT_Rectangle_createIntersection:
    case AWT_Rectangle_createUnion: {
      double rx,ry,rw,rh; get_bounds_any(a0,&rx,&ry,&rw,&rh);
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      int64_t r2 = new_obj("java/awt/geom/Rectangle2D$Double");
      awt_rect2d *st = (awt_rect2d *)state8(r2, sizeof(*st));
      if (op == AWT_Rectangle_createIntersection) {
        double x0=x>rx?x:rx, y0=y>ry?y:ry;
        double x1=(x+w)<(rx+rw)?(x+w):(rx+rw), y1=(y+h)<(ry+rh)?(y+h):(ry+rh);
        st->x=x0; st->y=y0; st->w=x1>x0?x1-x0:0; st->h=y1>y0?y1-y0:0;
      } else {
        double x0=x<rx?x:rx, y0=y<ry?y:ry;
        double x1=(x+w)>(rx+rw)?(x+w):(rx+rw), y1=(y+h)>(ry+rh)?(y+h):(ry+rh);
        st->x=x0; st->y=y0; st->w=x1-x0; st->h=y1-y0;
      }
      return r2;
    }
    case AWT_Rectangle_isEmpty: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); return w<=0 || h<=0; }
    case AWT_Rectangle_getCenterX: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); return d_bits(x+w/2.0); }
    case AWT_Rectangle_getCenterY: { int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); return d_bits(y+h/2.0); }
    case AWT_Rectangle_equals: {
      if (!a0 || strcmp(jc_class_of(a0)->name,"java/awt/Rectangle")!=0) return 0;
      int32_t x,y,w,h, rx,ry,rw,rh; rect_get_i(o,&x,&y,&w,&h); rect_get_i(a0,&rx,&ry,&rw,&rh);
      return x==rx && y==ry && w==rw && h==rh;
    }
    case AWT_Rectangle_hashCode: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h); return (int32_t)(((x*37+y)*37+w)*37+h);
    }
    case AWT_Rectangle_toString: {
      int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
      char b[160]; snprintf(b,sizeof b,"java.awt.Rectangle[x=%d,y=%d,width=%d,height=%d]",x,y,w,h); return S(b);
    }
    case AWT_Insets_init_init: {
      *(int64_t *)((char *)(intptr_t)o+8)=(int32_t)a0;
      *(int64_t *)((char *)(intptr_t)o+16)=(int32_t)a1;
      *(int64_t *)((char *)(intptr_t)o+24)=(int32_t)a2;
      *(int64_t *)((char *)(intptr_t)o+32)=(int32_t)a3; return 0;
    }
    case AWT_Insets_set: {
      *(int64_t *)((char *)(intptr_t)o+8)=(int32_t)a0;
      *(int64_t *)((char *)(intptr_t)o+16)=(int32_t)a1;
      *(int64_t *)((char *)(intptr_t)o+24)=(int32_t)a2;
      *(int64_t *)((char *)(intptr_t)o+32)=(int32_t)a3; return 0;
    }
    case AWT_Insets_equals: {
      if (!a0) return 0;
      for (int i = 0; i < 4; i++)
        if (*(int64_t *)((char *)(intptr_t)o+8+i*8) != *(int64_t *)((char *)(intptr_t)a0+8+i*8)) return 0;
      return 1;
    }
    case AWT_Insets_hashCode: return (int32_t)(*(int64_t *)((char *)(intptr_t)o+8)+*(int64_t *)((char *)(intptr_t)o+16)*3+*(int64_t *)((char *)(intptr_t)o+24)*5+*(int64_t *)((char *)(intptr_t)o+32)*7);
    case AWT_Insets_toString: {
      char b[128];
      snprintf(b,sizeof b,"java.awt.Insets[top=%lld,left=%lld,bottom=%lld,right=%lld]",
        (long long)*(int64_t *)((char *)(intptr_t)o+8),(long long)*(int64_t *)((char *)(intptr_t)o+16),
        (long long)*(int64_t *)((char *)(intptr_t)o+24),(long long)*(int64_t *)((char *)(intptr_t)o+32));
      return S(b);
    }
    case AWT_Polygon_init_init: {
      *(int64_t *)((char *)(intptr_t)o+8)=0; *(int64_t *)((char *)(intptr_t)o+16)=0; *(int64_t *)((char *)(intptr_t)o+24)=0; return 0;
    }
    case AWT_Polygon_init_init_2: {
      *(int64_t *)((char *)(intptr_t)o+8)=a0; *(int64_t *)((char *)(intptr_t)o+16)=a1; *(int64_t *)((char *)(intptr_t)o+24)=(int32_t)a2; return 0;
    }
    case AWT_Polygon_addPoint: {
      int64_t xs = *(int64_t *)((char *)(intptr_t)o+8);
      int64_t ys = *(int64_t *)((char *)(intptr_t)o+16);
      int32_t n = (int32_t)*(int64_t *)((char *)(intptr_t)o+24);
      int64_t nxs = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), n+1, 4);
      int64_t nys = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), n+1, 4);
      for (int32_t i=0;i<n;i++){ arr_i_set(nxs,i,arr_i(xs,i)); arr_i_set(nys,i,arr_i(ys,i)); }
      arr_i_set(nxs,n,(int32_t)a0); arr_i_set(nys,n,(int32_t)a1);
      *(int64_t *)((char *)(intptr_t)o+8)=nxs; *(int64_t *)((char *)(intptr_t)o+16)=nys;
      *(int64_t *)((char *)(intptr_t)o+24)=n+1; return 0;
    }
    case AWT_Polygon_contains:
    case AWT_Polygon_contains_2: {
      int32_t px = op == AWT_Polygon_contains ? (int32_t)a0 : point_x(a0);
      int32_t py = op == AWT_Polygon_contains ? (int32_t)a1 : point_y(a0);
      int64_t xs = *(int64_t *)((char *)(intptr_t)o+8);
      int64_t ys = *(int64_t *)((char *)(intptr_t)o+16);
      int32_t n = (int32_t)*(int64_t *)((char *)(intptr_t)o+24);
      int inside = 0;
      for (int32_t i=0,j=n-1;i<n;j=i++) {
        double xi=arr_i(xs,i)+0.5, yi=arr_i(ys,i)+0.5, xj=arr_i(xs,j)+0.5, yj=arr_i(ys,j)+0.5;
        if (((yi>py+0.5)!=(yj>py+0.5)) && (px+0.5 < (xj-xi)*(py+0.5-yi)/(yj-yi)+xi)) inside=!inside;
      }
      return inside;
    }
    case AWT_Polygon_reset: {
      *(int64_t *)((char *)(intptr_t)o+8)=0; *(int64_t *)((char *)(intptr_t)o+16)=0; *(int64_t *)((char *)(intptr_t)o+24)=0; return 0;
    }
    case AWT_Polygon_getBoundingBox:
    case AWT_Polygon_getBounds: {
      int64_t xs = *(int64_t *)((char *)(intptr_t)o+8);
      int64_t ys = *(int64_t *)((char *)(intptr_t)o+16);
      int32_t n = (int32_t)*(int64_t *)((char *)(intptr_t)o+24);
      if (n <= 0) return new_rect(0,0,0,0);
      int32_t minx=arr_i(xs,0), maxx=minx, miny=arr_i(ys,0), maxy=miny;
      for (int32_t i=1;i<n;i++){ int32_t x=arr_i(xs,i), y=arr_i(ys,i); if(x<minx)minx=x; if(x>maxx)maxx=x; if(y<miny)miny=y; if(y>maxy)maxy=y; }
      return new_rect(minx,miny,maxx-minx,maxy-miny);
    }
    /* ---------------- geometry 2D */
    case AWT_Point2D_getX:
    case AWT_Point2D_Double_getX: {
      if (strcmp(jc_class_of(o)->name,"java/awt/geom/Point2D$Double")==0) {
        awt_point2d *p = (awt_point2d *)state8(o, sizeof(*p)); return d_bits(p->x);
      }
      return d_bits((double)point_x(o));
    }
    case AWT_Point2D_getY:
    case AWT_Point2D_Double_getY: {
      if (strcmp(jc_class_of(o)->name,"java/awt/geom/Point2D$Double")==0) {
        awt_point2d *p = (awt_point2d *)state8(o, sizeof(*p)); return d_bits(p->y);
      }
      return d_bits((double)point_y(o));
    }
    case AWT_Point2D_setLocation:
    case AWT_Point2D_Double_setLocation: {
      awt_point2d *p = (awt_point2d *)state8(o, sizeof(*p));
      p->x = bits_d(a0); p->y = bits_d(a1); return 0;
    }
    case AWT_Point2D_distance:
    case AWT_Point2D_distance_2: {
      double x=0,y=0;
      if (strcmp(jc_class_of(o)->name,"java/awt/geom/Point2D$Double")==0) {
        awt_point2d *p=(awt_point2d*)state8(o,sizeof(*p)); x=p->x; y=p->y;
      } else { x=point_x(o); y=point_y(o); }
      double dx,dy;
      if (op == AWT_Point2D_distance) { dx=x-bits_d(a0); dy=y-bits_d(a1); }
      else {
        if (strcmp(jc_class_of(a0)->name,"java/awt/geom/Point2D$Double")==0) {
          awt_point2d *p=(awt_point2d*)state8(a0,sizeof(*p)); dx=x-p->x; dy=y-p->y;
        } else { dx=x-point_x(a0); dy=y-point_y(a0); }
      }
      return d_bits(sqrt(dx*dx+dy*dy));
    }
    case AWT_Point2D_Double_init_init: { awt_point2d *p=(awt_point2d*)state8(o,sizeof(*p)); p->x=0; p->y=0; return 0; }
    case AWT_Point2D_Double_init_init_2: {
      awt_point2d *p=(awt_point2d*)state8(o,sizeof(*p)); p->x=bits_d(a0); p->y=bits_d(a1); return 0;
    }
    case AWT_Point2D_Double_toString: {
      awt_point2d *p=(awt_point2d*)state8(o,sizeof(*p));
      char b[128]; snprintf(b,sizeof b,"java.awt.geom.Point2D$Double[%g,%g]",p->x,p->y); return S(b);
    }
    case AWT_Rectangle2D_getX:
    case AWT_Rectangle2D_getY:
    case AWT_Rectangle2D_getWidth:
    case AWT_Rectangle2D_getHeight: {
      if (strcmp(jc_class_of(o)->name,"java/awt/Rectangle")==0) {
        int32_t x,y,w,h; rect_get_i(o,&x,&y,&w,&h);
        double v = op==AWT_Rectangle2D_getX?x:op==AWT_Rectangle2D_getY?y:op==AWT_Rectangle2D_getWidth?w:h;
        return d_bits(v);
      }
      awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r));
      double v = op==AWT_Rectangle2D_getX?r->x:op==AWT_Rectangle2D_getY?r->y:op==AWT_Rectangle2D_getWidth?r->w:r->h;
      return d_bits(v);
    }
    case AWT_Rectangle2D_getBounds2D: {
      double x,y,w,h; get_bounds_any(o,&x,&y,&w,&h);
      int64_t r = new_obj("java/awt/geom/Rectangle2D$Double");
      awt_rect2d *s=(awt_rect2d*)state8(r,sizeof(*s)); s->x=x; s->y=y; s->w=w; s->h=h; return r;
    }
    case AWT_Rectangle2D_getBounds: {
      double x,y,w,h; get_bounds_any(o,&x,&y,&w,&h);
      return new_rect((int32_t)x,(int32_t)y,(int32_t)w,(int32_t)h);
    }
    case AWT_Rectangle2D_contains: {
      double x,y,w,h; get_bounds_any(o,&x,&y,&w,&h);
      double px=bits_d(a0), py=bits_d(a1);
      return px>=x && py>=y && px<x+w && py<y+h;
    }
    case AWT_Rectangle2D_intersects: {
      double x,y,w,h; get_bounds_any(o,&x,&y,&w,&h);
      double rx=bits_d(a0), ry=bits_d(a1), rw=bits_d(a2), rh=bits_d(a3);
      return x<rx+rw && rx<x+w && y<ry+rh && ry<y+h;
    }
    case AWT_Rectangle2D_Double_init_init: { awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r)); memset(r,0,sizeof(*r)); return 0; }
    case AWT_Rectangle2D_Double_init_init_2: {
      awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r)); r->x=bits_d(a0); r->y=bits_d(a1); r->w=bits_d(a2); r->h=bits_d(a3); return 0;
    }
    case AWT_Rectangle2D_Double_getX:
    case AWT_Rectangle2D_Double_getY:
    case AWT_Rectangle2D_Double_getWidth:
    case AWT_Rectangle2D_Double_getHeight: {
      awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r));
      double v = op==AWT_Rectangle2D_Double_getX?r->x:op==AWT_Rectangle2D_Double_getY?r->y:op==AWT_Rectangle2D_Double_getWidth?r->w:r->h;
      return d_bits(v);
    }
    case AWT_Rectangle2D_Double_toString: {
      awt_rect2d *r=(awt_rect2d*)state8(o,sizeof(*r));
      char b[160]; snprintf(b,sizeof b,"java.awt.geom.Rectangle2D$Double[x=%g,y=%g,w=%g,h=%g]",r->x,r->y,r->w,r->h); return S(b);
    }
    case AWT_Line2D_getX1:
    case AWT_Line2D_getY1:
    case AWT_Line2D_getX2:
    case AWT_Line2D_getY2:
    case AWT_Line2D_Double_getX1:
    case AWT_Line2D_Double_getY1:
    case AWT_Line2D_Double_getX2:
    case AWT_Line2D_Double_getY2: {
      awt_line2d *l=(awt_line2d*)state8(o,sizeof(*l));
      double v = (op==AWT_Line2D_getX1||op==AWT_Line2D_Double_getX1)?l->x1:
                 (op==AWT_Line2D_getY1||op==AWT_Line2D_Double_getY1)?l->y1:
                 (op==AWT_Line2D_getX2||op==AWT_Line2D_Double_getX2)?l->x2:l->y2;
      return d_bits(v);
    }
    case AWT_Line2D_Double_init_init: {
      awt_line2d *l=(awt_line2d*)state8(o,sizeof(*l)); l->x1=bits_d(a0); l->y1=bits_d(a1); l->x2=bits_d(a2); l->y2=bits_d(a3); return 0;
    }
    case AWT_AffineTransform_init_init: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a)); a->a=1;a->b=0;a->c=0;a->d=1;a->e=0;a->f=0; return 0;
    }
    case AWT_AffineTransform_init_init_2: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      a->a=bits_d(a0);a->b=bits_d(a1);a->c=bits_d(a2);a->d=bits_d(a3);a->e=bits_d(a4);a->f=bits_d(a5); return 0;
    }
    case AWT_AffineTransform_getScaleX: { awt_affine *a=(awt_affine*)state8(o,sizeof(*a)); return d_bits(hypot(a->a,a->b)); }
    case AWT_AffineTransform_getScaleY: { awt_affine *a=(awt_affine*)state8(o,sizeof(*a)); return d_bits(hypot(a->c,a->d)); }
    case AWT_AffineTransform_getTranslateX: { awt_affine *a=(awt_affine*)state8(o,sizeof(*a)); return d_bits(a->e); }
    case AWT_AffineTransform_getTranslateY: { awt_affine *a=(awt_affine*)state8(o,sizeof(*a)); return d_bits(a->f); }
    case AWT_AffineTransform_translate: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      double tx=bits_d(a0), ty=bits_d(a1);
      a->e = tx*a->a + ty*a->c + a->e; a->f = tx*a->b + ty*a->d + a->f; return 0;
    }
    case AWT_AffineTransform_scale: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      double sx=bits_d(a0), sy=bits_d(a1);
      a->a*=sx; a->b*=sx; a->c*=sy; a->d*=sy; return 0;
    }
    case AWT_AffineTransform_rotate: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      double th=bits_d(a0), c=cos(th), s=sin(th);
      double na=a->a*c+a->c*s, nb=a->b*c+a->d*s, nc=-a->a*s+a->c*c, nd=-a->b*s+a->d*c;
      a->a=na;a->b=nb;a->c=nc;a->d=nd; return 0;
    }
    case AWT_AffineTransform_createInverse: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      double det=a->a*a->d-a->b*a->c;
      if (fabs(det) < 1e-12) { throw_cls("java/awt/geom/NoninvertibleTransformException","determinant is 0"); return 0; }
      int64_t t=new_obj("java/awt/geom/AffineTransform");
      awt_affine *r=(awt_affine*)state8(t,sizeof(*r));
      r->a=a->d/det; r->b=-a->b/det; r->c=-a->c/det; r->d=a->a/det;
      r->e=(a->c*a->f-a->d*a->e)/det; r->f=(a->b*a->e-a->a*a->f)/det; return t;
    }
    case AWT_AffineTransform_isIdentity: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      return a->a==1 && a->b==0 && a->c==0 && a->d==1 && a->e==0 && a->f==0;
    }
    case AWT_AffineTransform_transform: {
      awt_affine *a=(awt_affine*)state8(o,sizeof(*a));
      double x=0,y=0;
      if (strcmp(jc_class_of(a0)->name,"java/awt/geom/Point2D$Double")==0) {
        awt_point2d *p=(awt_point2d*)state8(a0,sizeof(*p)); x=p->x; y=p->y;
        p->x=a->a*x+a->c*y+a->e; p->y=a->b*x+a->d*y+a->f;
        return a0;
      }
      if (strcmp(jc_class_of(a0)->name,"java/awt/Point")==0) {
        x=point_x(a0); y=point_y(a0);
        set_point(a0,(int32_t)(a->a*x+a->c*y+a->e),(int32_t)(a->b*x+a->d*y+a->f));
        return a0;
      }
      return a0;
    }
    /* ---------------- Color */
    case AWT_Color_init_init: { *(int32_t *)((char *)(intptr_t)o+8) = 0xff000000 | ((int32_t)a0 & 0xffffff); return 0; }
    case AWT_Color_init_init_2: {
      int32_t r=(int32_t)a0&255, g=(int32_t)a1&255, b=(int32_t)a2&255;
      *(int32_t *)((char *)(intptr_t)o+8)=0xff000000|(r<<16)|(g<<8)|b; return 0;
    }
    case AWT_Color_init_init_3: {
      int32_t r=(int32_t)a0&255, g=(int32_t)a1&255, b=(int32_t)a2&255, al=(int32_t)a3&255;
      *(int32_t *)((char *)(intptr_t)o+8)=(al<<24)|(r<<16)|(g<<8)|b; return 0;
    }
    case AWT_Color_getRed: return (color_argb(o) >> 16) & 255;
    case AWT_Color_getGreen: return (color_argb(o) >> 8) & 255;
    case AWT_Color_getBlue: return color_argb(o) & 255;
    case AWT_Color_getAlpha: return (color_argb(o) >> 24) & 255;
    case AWT_Color_getRGB: return color_argb(o);
    case AWT_Color_brighter: {
      int32_t c=color_argb(o); int r=(c>>16)&255,g=(c>>8)&255,b=c&255,a=(c>>24)&255;
      if (r==0&&g==0&&b==0) return make_color(0xff030303);
      float h,s,v; rgb_to_hsb(r,g,b,&h,&s,&v);
      if (s<0.0001f) v = v*0.7f < 1.0f ? 1.0f : v/0.7f;
      else { v = v/0.7f; if (v>1) v=1; s = s+0.3f; if(s>1) s=1; }
      int vv = hsb_to_rgb(h,s,v);
      return make_color((a<<24)|(vv&0xffffff));
    }
    case AWT_Color_darker: {
      int32_t c=color_argb(o); int r=(c>>16)&255,g=(c>>8)&255,b=c&255,a=(c>>24)&255;
      float h,s,v; rgb_to_hsb(r,g,b,&h,&s,&v);
      v *= 0.7f; s *= 0.7f;
      int vv=hsb_to_rgb(h,s,v);
      return make_color((a<<24)|(vv&0xffffff));
    }
    case AWT_Color_equals: {
      if (!a0) return 0;
      const char *n=jc_class_of(a0)->name;
      if (strcmp(n,"java/awt/Color")!=0) return 0;
      return color_argb(o)==color_argb(a0);
    }
    case AWT_Color_hashCode: return color_argb(o);
    case AWT_Color_toString: {
      int32_t c=color_argb(o); int a=(c>>24)&255,r=(c>>16)&255,g=(c>>8)&255,b=c&255;
      char buf[128];
      if (a==255) snprintf(buf,sizeof buf,"java.awt.Color[r=%d,g=%d,b=%d]",r,g,b);
      else snprintf(buf,sizeof buf,"java.awt.Color[r=%d,g=%d,b=%d,a=%d]",r,g,b,a);
      return S(buf);
    }
    case AWT_Color_HSBtoRGB: return hsb_to_rgb(bits_f(a0),bits_f(a1),bits_f(a2));
    case AWT_Color_getColor:
    case AWT_Color_getColor_2: {
      int64_t p=jc_system_getProperty(a0);
      if (!p) return op==AWT_Color_getColor_2 ? a1 : 0;
      char *u=U(p);
      if (u[0]=='#') u++;
      else if (u[0]=='0' && (u[1]=='x'||u[1]=='X')) u+=2;
      char *end=NULL; long v=strtol(u,&end,16);
      if (!end || *end) return op==AWT_Color_getColor_2 ? a1 : 0;
      return make_color(0xff000000|((int32_t)v&0xffffff));
    }
    case AWT_Color_decode: {
      char *u=U(a0);
      if (u[0]=='#') u++;
      else if (u[0]=='0'&&(u[1]=='x'||u[1]=='X')) u+=2;
      char *end=NULL; long v=strtol(u,&end,16);
      if (!end || *end || end==u) { throw_cls("java/lang/NumberFormatException", "Invalid color"); return 0; }
      return make_color(0xff000000|((int32_t)v&0xffffff));
    }
    case AWT_Cursor_init_init: { *(int32_t *)((char *)(intptr_t)o+8)=(int32_t)a0; return 0; }
    case AWT_Cursor_getPredefinedCursor: {
      int32_t t=(int32_t)a0;
      if (t<0||t>13) { throw_cls("java/lang/IllegalArgumentException","invalid cursor type"); return 0; }
      static int64_t cache[14];
      if (!cache[t]) { cache[t]=new_obj("java/awt/Cursor"); *(int32_t *)((char *)(intptr_t)cache[t]+8)=t; }
      return cache[t];
    }
    case AWT_Cursor_getDefaultCursor: {
      static int64_t dc = 0;
      if (!dc) { dc = new_obj("java/awt/Cursor"); *(int32_t *)((char *)(intptr_t)dc + 8) = 0; }
      return dc;
    }
    case AWT_Cursor_getType: return *(int32_t *)((char *)(intptr_t)o+8);
    case AWT_Cursor_getName:
    case AWT_Cursor_toString: {
      static const char *n[]={"Default Cursor","Crosshair Cursor","Text Cursor","Wait Cursor","Southwest Resize Cursor","Southeast Resize Cursor","Northwest Resize Cursor","Northeast Resize Cursor","North Resize Cursor","South Resize Cursor","West Resize Cursor","East Resize Cursor","Hand Cursor","Move Cursor","Custom Cursor"};
      int32_t t=*(int32_t *)((char *)(intptr_t)o+8);
      const char *s=(t>=-1&&t<=13)?n[t+1]:"Custom Cursor";
      if (op==AWT_Cursor_toString) { char b[64]; snprintf(b,sizeof b,"%s",s); return S(b); }
      return S(s);
    }
    /* ---------------- Fonts */
    case AWT_Font_init_init: {
      awt_font *f=(awt_font*)state8(o,sizeof(*f));
      f->name=a0; f->style=(int32_t)a1; f->size=(int32_t)a2; return 0;
    }
    case AWT_Font_getFamily:
    case AWT_Font_getName: {
      awt_font *f=font_of(o);
      return f->name ? f->name : S("Dialog");
    }
    case AWT_Font_getSize: return font_size_of(o);
    case AWT_Font_getSize2D: return f_bits((float)font_size_of(o));
    case AWT_Font_getStyle: { awt_font *f=font_of(o); return f->style; }
    case AWT_Font_isBold: { awt_font *f=font_of(o); return (f->style & 1) != 0; }
    case AWT_Font_isItalic: { awt_font *f=font_of(o); return (f->style & 2) != 0; }
    case AWT_Font_isPlain: { awt_font *f=font_of(o); return f->style == 0; }
    case AWT_Font_deriveFont:
    case AWT_Font_deriveFont_2:
    case AWT_Font_deriveFont_3: {
      awt_font *f=font_of(o);
      int64_t nf=new_obj("java/awt/Font");
      awt_font *g=(awt_font*)state8(nf,sizeof(*g));
      g->name=f->name; g->style=f->style; g->size=f->size;
      if (op==AWT_Font_deriveFont) g->style=(int32_t)a0;
      else if (op==AWT_Font_deriveFont_2) g->size=(int32_t)(bits_f(a0)+0.5f);
      else { g->style=(int32_t)a0; g->size=(int32_t)(bits_f(a1)+0.5f); }
      return nf;
    }
    case AWT_Font_canDisplay:
    case AWT_Font_canDisplay_2: return 1;
    case AWT_Font_canDisplayUpTo: return -1;
    case AWT_Font_decode: {
      char *u=U(a0);
      char fam[128]; int style=0, size=12;
      char *last=strrchr(u,'-');
      if (last) {
        *last=0;
        int len=strlen(u);
        char *dash2=strrchr(u,'-');
        if (dash2) {
          *dash2=0;
          const char *st=dash2+1;
          if (strcasecmp(st,"BOLD")==0) style=1;
          else if (strcasecmp(st,"ITALIC")==0) style=2;
          else if (strcasecmp(st,"BOLDITALIC")==0) style=3;
          *dash2=0;
          if (strlen(u)==0) strcpy(u,fam);
          int sz=atoi(last+1); if (sz>0) size=sz;
        }
      }
      strncpy(fam,u,sizeof fam-1); fam[sizeof fam-1]=0;
      if (!fam[0]) strcpy(fam,"Dialog");
      int64_t f=new_obj("java/awt/Font");
      awt_font *ft=(awt_font*)state8(f,sizeof(*ft));
      ft->name=S(fam); ft->style=style; ft->size=size; return f;
    }
    case AWT_Font_getFont:
    case AWT_Font_getFont_2: {
      int64_t p=jc_system_getProperty(a0);
      if (!p) return op==AWT_Font_getFont_2 ? a1 : 0;
      char *u=U(p);
      if (!u || !u[0]) return op==AWT_Font_getFont_2 ? a1 : 0;
      int64_t f=new_obj("java/awt/Font");
      awt_font *ft=(awt_font*)state8(f,sizeof(*ft));
      ft->name=S(u); ft->style=0; ft->size=12; return f;
    }
    case AWT_Font_getAttributes: {
      int64_t m=new_map();
      awt_font *f=font_of(o);
      jc_map_put(m,jc_awt_static_obj(18),f->name?f->name:S("Dialog"));
      jc_map_put(m,jc_awt_static_obj(19),jc_box(jc_class_for_name("java/lang/Float"),f_bits((float)f->size)));
      jc_map_put(m,jc_awt_static_obj(20),jc_box(jc_class_for_name("java/lang/Float"),f_bits((f->style&1)?2.0f:1.0f)));
      jc_map_put(m,jc_awt_static_obj(21),jc_box(jc_class_for_name("java/lang/Float"),f_bits((f->style&2)?0.2f:0.0f)));
      return m;
    }
    case AWT_Font_equals: {
      if (!a0) return 0;
      if (strcmp(jc_class_of(a0)->name,"java/awt/Font")!=0) return 0;
      awt_font *f=font_of(o), *g=font_of(a0);
      return f->style==g->style && f->size==g->size &&
        ((f->name==g->name) || (f->name&&g->name&&strcmp(U(f->name),U(g->name))==0));
    }
    case AWT_Font_hashCode: { awt_font *f=font_of(o); return (int32_t)(f->size*31 + f->style); }
    case AWT_Font_toString: {
      awt_font *f=font_of(o);
      char *nm=U(f->name?f->name:S("Dialog"));
      const char *st=f->style==1?"bold":f->style==2?"italic":f->style==3?"bolditalic":"plain";
      char b[256]; snprintf(b,sizeof b,"java.awt.Font[family=%s,name=%s,style=%s,size=%d]",nm,nm,st,f->size);
      return S(b);
    }
    case AWT_FontMetrics_getFont: { int64_t *st=(int64_t*)state8(o,16); return st[0]; }
    case AWT_FontMetrics_getHeight: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.height;
      return font_size_of(st[0])+5;
    }
    case AWT_FontMetrics_getAscent: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.ascent;
      return font_size_of(st[0])+3;
    }
    case AWT_FontMetrics_getDescent: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.descent;
      return font_size_of(st[0])/4;
    }
    case AWT_FontMetrics_getLeading: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.leading;
      return 0;
    }
    case AWT_FontMetrics_getMaxAscent: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.max_ascent;
      return font_size_of(st[0])+4;
    }
    case AWT_FontMetrics_getMaxDescent: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.max_descent;
      return font_size_of(st[0])/3;
    }
    case AWT_FontMetrics_getMaxAdvance: {
      int64_t *st=(int64_t*)state8(o,16); jc_font_metrics m;
      if (font_native_metrics(st[0], &m)) return m.max_advance;
      return font_char_width(st[0],'W');
    }
    case AWT_FontMetrics_stringWidth: {
      int64_t *st=(int64_t*)state8(o,16); return font_str_width(st[0], a0);
    }
    case AWT_FontMetrics_charWidth: { int64_t *st=(int64_t*)state8(o,16); return font_char_width(st[0],(int32_t)a0); }
    case AWT_FontMetrics_charsWidth: {
      int64_t *st=(int64_t*)state8(o,16); int32_t w=0; for (int32_t i=0;i<(int32_t)a2;i++) w += font_char_width(st[0], arr_i(a0,(int32_t)a1+i)); return w;
    }
    case AWT_FontMetrics_bytesWidth: {
      int64_t *st=(int64_t*)state8(o,16); int32_t w=0; for (int32_t i=0;i<(int32_t)a2;i++) w += font_char_width(st[0], ((unsigned char*)((jc_array*)(intptr_t)a0)->data)[(int32_t)a1+i]); return w;
    }
    case AWT_FontMetrics_getWidths: {
      int64_t *st=(int64_t*)state8(o,16);
      int64_t arr=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"),256,4);
      for (int i=0;i<256;i++) arr_i_set(arr,i,font_char_width(st[0],i));
      return arr;
    }
    case AWT_FontMetrics_getWidths_2: {
      int64_t *st=(int64_t*)state8(o,16);
      int32_t n=arr_len(a0); for(int32_t i=0;i<n;i++) arr_i_set(a0,i,font_char_width(st[0],i)); return 0;
    }
    case AWT_FontMetrics_getFontRenderContext:
      return j2d_new_frc(1,0);
    case AWT_FontMetrics_getStringBounds: {
      int64_t *st=(int64_t*)state8(o,16);
      jc_font_metrics m; double asc=font_size_of(st[0])+3, h=font_size_of(st[0])+5;
      if (font_native_metrics(st[0], &m)) { asc=m.ascent; h=m.height; }
      double w=font_str_width(st[0],a0);
      return j2d_new_rect2d(0,asc,w,h);
    }
    case AWT_FontRenderContext_init_init:
      j2d_set_frc(o,0,1,0); return 0;
    case AWT_FontRenderContext_init_init_2:
      j2d_set_frc(o,a0,(int32_t)a1,(int32_t)a2); return 0;
    case AWT_FontRenderContext_isAntiAliased: {
      j2d_frc *f=(j2d_frc*)state8(o,sizeof(j2d_frc)); return f->aa;
    }
    case AWT_FontRenderContext_usesFractionalMetrics: {
      j2d_frc *f=(j2d_frc*)state8(o,sizeof(j2d_frc)); return f->frac;
    }
    case AWT_FontRenderContext_getTransform: {
      j2d_frc *f=(j2d_frc*)state8(o,sizeof(j2d_frc));
      int64_t t=new_obj("java/awt/geom/AffineTransform");
      awt_affine *af=(awt_affine*)state8(t,sizeof(awt_affine)); *af=f->xf; return t;
    }
    /* ---------------- RenderingHints */
    case AWT_RenderingHints_init_init: {
      int64_t *st=(int64_t*)state8(o,16); st[0]=new_map(); if (a0) jc_map_put(st[0],a0,a1); return 0;
    }
    case AWT_RenderingHints_get: {
      int64_t *st=(int64_t*)state8(o,16); return st[0]?jc_map_get(st[0],a0):0;
    }
    case AWT_RenderingHints_put: {
      int64_t *st=(int64_t*)state8(o,16);
      if (!st[0]) st[0]=new_map();
      int64_t old=jc_map_get(st[0],a0); jc_map_put(st[0],a0,a1); return old;
    }
    case AWT_RenderingHints_clone: return o;
    case AWT_RenderingHints_Key_init_init: { *(int32_t*)((char*)(intptr_t)o+8)=(int32_t)a0; return 0; }
    case AWT_RenderingHints_Key_intValue: return *(int32_t*)((char*)(intptr_t)o+8);
    case AWT_RenderingHints_Key_equals: return o==a0;
    case AWT_RenderingHints_Key_hashCode: return *(int32_t*)((char*)(intptr_t)o+8);
    case AWT_RenderingHints_Key_isCompatibleValue: return 1;
    /* ---------------- Images */
    case AWT_Image_init_init: { image_of(o); return 0; }
    case AWT_Image_getWidth:
    case AWT_Image_getHeight: {
      awt_image *im=image_of(o);
      return op==AWT_Image_getWidth?im->w:im->h;
    }
    case AWT_Image_getGraphics: return make_graphics_for_image(o,"java/awt/Graphics");
    case AWT_Image_getScaledInstance: {
      awt_image *im=image_of(o);
      int32_t nw=(int32_t)a0, nh=(int32_t)a1;
      if (nw <= 0 && nh <= 0) { nw=im->w; nh=im->h; }
      else if (nw <= 0) nw = (int32_t)((double)im->w*nh/im->h);
      else if (nh <= 0) nh = (int32_t)((double)im->h*nw/im->w);
      if (nw < 1) nw=1; if (nh < 1) nh=1;
      int64_t ni=make_image(nw,nh,2,"java/awt/Image");
      awt_image *nm=image_of(ni);
      for (int32_t y=0;y<nh;y++) for (int32_t x=0;x<nw;x++) {
        int32_t sx=(int32_t)((int64_t)x*im->w/nw), sy=(int32_t)((int64_t)y*im->h/nh);
        nm->pix[y*nw+x] = im->pix[sy*im->w+sx];
      }
      return ni;
    }
    case AWT_Image_flush: return 0;
    case AWT_BufferedImage_init_init: {
      int32_t w=(int32_t)a0,h=(int32_t)a1,t=(int32_t)a2;
      if (w <= 0 || h <= 0) { throw_cls("java/lang/IllegalArgumentException","Width/height must be > 0"); return 0; }
      awt_image *im=image_of(o);
      im->w=w;im->h=h;im->type=t;
      im->pix=(uint32_t*)GC_MALLOC_ATOMIC(sizeof(uint32_t)*(size_t)w*(size_t)h);
      uint32_t fill=(uint32_t)image_type_default_alpha(t);
      for (int32_t i=0;i<w*h;i++) im->pix[i]=fill; return 0;
    }
    case AWT_BufferedImage_getWidth: return image_of(o)->w;
    case AWT_BufferedImage_getHeight: return image_of(o)->h;
    case AWT_BufferedImage_getType: return image_of(o)->type;
    case AWT_BufferedImage_getRGB: {
      awt_image *im=image_of(o); int32_t x=(int32_t)a0,y=(int32_t)a1;
      if (x<0||y<0||x>=im->w||y>=im->h) { throw_cls("java/lang/ArrayIndexOutOfBoundsException","Coordinate out of bounds"); return 0; }
      return (int32_t)im->pix[y*im->w+x];
    }
    case AWT_BufferedImage_getRGB_2: {
      awt_image *im=image_of(o); int32_t sx=(int32_t)a0,sy=(int32_t)a1,w=(int32_t)a2,h=(int32_t)a3;
      int64_t dst=a4; int32_t off=(int32_t)a5, scansize=(int32_t)a6;
      for (int32_t y=0;y<h;y++) for(int32_t x=0;x<w;x++) {
        int32_t d = (sx+x>=0&&sx+x<im->w&&sy+y>=0&&sy+y<im->h)?(int32_t)im->pix[(sy+y)*im->w+(sx+x)]:0;
        arr_i_set(dst, off + y*scansize + x, d);
      }
      return dst;
    }
    case AWT_BufferedImage_setRGB: {
      awt_image *im=image_of(o); int32_t x=(int32_t)a0,y=(int32_t)a1,v=(int32_t)a2;
      if (x>=0&&y>=0&&x<im->w&&y<im->h) im->pix[y*im->w+x]=(uint32_t)v; return 0;
    }
    case AWT_BufferedImage_setRGB_2: {
      awt_image *im=image_of(o); int32_t sx=(int32_t)a0,sy=(int32_t)a1,w=(int32_t)a2,h=(int32_t)a3;
      int64_t src=a4; int32_t off=(int32_t)a5, scansize=(int32_t)a6;
      for (int32_t y=0;y<h;y++) for(int32_t x=0;x<w;x++) {
        int32_t dx=sx+x, dy=sy+y;
        if (dx>=0&&dy>=0&&dx<im->w&&dy<im->h) im->pix[dy*im->w+dx]=(uint32_t)arr_i(src, off+y*scansize+x);
      }
      return 0;
    }
    case AWT_BufferedImage_createGraphics:
    case AWT_BufferedImage_getGraphics:
      return make_graphics_for_image(o,"java/awt/Graphics2D");
    case AWT_BufferedImage_getSubimage: {
      awt_image *im=image_of(o);
      int32_t x=(int32_t)a0,y=(int32_t)a1,w=(int32_t)a2,h=(int32_t)a3;
      if (x<0||y<0||w<=0||h<=0||x+w>im->w||y+h>im->h) { throw_cls("java/lang/RuntimeException","subimage not within bounds"); return 0; }
      int64_t sub=make_image(w,h,im->type,"java/awt/image/BufferedImage");
      awt_image *sm=image_of(sub);
      for (int32_t yy=0;yy<h;yy++) for(int32_t xx=0;xx<w;xx++) sm->pix[yy*w+xx]=im->pix[(y+yy)*im->w+(x+xx)];
      return sub;
    }
    case AWT_BufferedImage_getColorModel: {
      awt_image *im=image_of(o);
      int64_t cm=new_obj("java/awt/image/ColorModel");
      int32_t *st=(int32_t*)state8(cm,8);
      st[0]=im?im->type:2;
      return cm;
    }
    case AWT_ColorModel_getRGB: return (int32_t)a0;
    case AWT_ColorModel_getRed: return ((int32_t)a0>>16)&255;
    case AWT_ColorModel_getGreen: return ((int32_t)a0>>8)&255;
    case AWT_ColorModel_getBlue: return (int32_t)a0&255;
    case AWT_ColorModel_getAlpha: return ((int32_t)a0>>24)&255;
    case AWT_ColorModel_getPixelSize: return 32;
    /* ---------------- Graphics */
    case AWT_Graphics_getColor: return gfx_of(o)->color;
    case AWT_Graphics_setColor: {
      awt_graphics *g=gfx_of(o); g->color=a0;
      if (a0 && strcmp(jc_class_of(a0)->name,"java/awt/Color")==0) g->paint=a0;
      return 0;
    }
    case AWT_Graphics_getFont: return gfx_of(o)->font;
    case AWT_Graphics_setFont: gfx_of(o)->font = a0 ? a0 : default_font(); return 0;
    case AWT_Graphics_getFontMetrics:
    case AWT_Graphics_getFontMetrics_2: {
      int64_t fm=new_obj("java/awt/FontMetrics");
      int64_t *st=(int64_t*)state8(fm,16);
      if (op==AWT_Graphics_getFontMetrics_2 && a0) st[0]=a0; else st[0]=gfx_of(o)->font;
      return fm;
    }
    case AWT_Graphics_getClip: {
      awt_graphics *g=gfx_of(o);
      if (!g->hasClip) return 0;
      return new_rect(g->clipX,g->clipY,g->clipW,g->clipH);
    }
    case AWT_Graphics_getClipBounds: {
      awt_graphics *g=gfx_of(o);
      if (!g->hasClip) return 0;
      return new_rect(g->clipX,g->clipY,g->clipW,g->clipH);
    }
    case AWT_Graphics_getClipBounds_2: {
      awt_graphics *g=gfx_of(o);
      if (!g->hasClip) return a0;
      rect_set_i(a0,g->clipX,g->clipY,g->clipW,g->clipH);
      return a0;
    }
    case AWT_Graphics_setClip: {
      awt_graphics *g=gfx_of(o);
      g->clipX=(int32_t)a0; g->clipY=(int32_t)a1; g->clipW=(int32_t)a2; g->clipH=(int32_t)a3; g->hasClip=1;
      return 0;
    }
    case AWT_Graphics_setClip_2: {
      awt_graphics *g=gfx_of(o);
      if (!a0) { g->hasClip=0; return 0; }
      if (strcmp(jc_class_of(a0)->name,"java/awt/Rectangle")==0) {
        int32_t x,y,w,h; rect_get_i(a0,&x,&y,&w,&h);
        g->clipX=x; g->clipY=y; g->clipW=w; g->clipH=h; g->hasClip=1;
      } else {
        double x,y,w,h; get_bounds_any(a0,&x,&y,&w,&h);
        g->clipX=(int32_t)x; g->clipY=(int32_t)y; g->clipW=(int32_t)w; g->clipH=(int32_t)h; g->hasClip=1;
      }
      return 0;
    }
    case AWT_Graphics_clipRect: {
      awt_graphics *g=gfx_of(o);
      int32_t x=(int32_t)a0,y=(int32_t)a1,w=(int32_t)a2,h=(int32_t)a3;
      if (!g->hasClip) { g->clipX=x;g->clipY=y;g->clipW=w;g->clipH=h;g->hasClip=1; }
      else {
        int32_t x0=g->clipX>x?g->clipX:x, y0=g->clipY>y?g->clipY:y;
        int32_t x1=(g->clipX+g->clipW)<(x+w)?(g->clipX+g->clipW):(x+w);
        int32_t y1=(g->clipY+g->clipH)<(y+h)?(g->clipY+g->clipH):(y+h);
        g->clipX=x0; g->clipY=y0; g->clipW=x1>x0?x1-x0:0; g->clipH=y1>y0?y1-y0:0;
      }
      return 0;
    }
    case AWT_Graphics_create: {
      int64_t no=new_obj("java/awt/Graphics");
      awt_graphics *src=gfx_of(o), *dst=gfx_of(no);
      *dst=*src;
      return no;
    }
    case AWT_Graphics_create_2: {
      int64_t no=new_obj("java/awt/Graphics");
      awt_graphics *src=gfx_of(o), *dst=gfx_of(no);
      *dst=*src;
      j2d_xf_init(src);
      memcpy(dst->xf,src->xf,sizeof(dst->xf));
      j2d_xf_concat(dst,1,0,0,1,(double)a0,(double)a1);
      double sx0=(double)a0, sy0=(double)a1, sx1=(double)a0+(double)a2, sy1=(double)a1+(double)a3;
      double x0,y0,x1,y1,tx,ty;
      j2d_xf_apply(dst->xf,sx0,sy0,&x0,&y0); j2d_xf_apply(dst->xf,sx1,sy1,&x1,&y1);
      if(x1<x0){tx=x0;x0=x1;x1=tx;} if(y1<y0){ty=y0;y0=y1;y1=ty;}
      int32_t cx0=(int32_t)floor(x0), cy0=(int32_t)floor(y0);
      int32_t cx1=(int32_t)ceil(x1), cy1=(int32_t)ceil(y1);
      if (src->hasClip) {
        if(cx0<src->clipX)cx0=src->clipX; if(cy0<src->clipY)cy0=src->clipY;
        if(cx1>src->clipX+src->clipW)cx1=src->clipX+src->clipW;
        if(cy1>src->clipY+src->clipH)cy1=src->clipY+src->clipH;
      }
      dst->clipX=cx0; dst->clipY=cy0; dst->clipW=cx1>cx0?cx1-cx0:0; dst->clipH=cy1>cy0?cy1-cy0:0;
      dst->hasClip=1;
      return no;
    }
    case AWT_Graphics_dispose: return 0;
    case AWT_Graphics_translate: {
      awt_graphics *g=gfx_of(o);
      j2d_xf_concat(g,1,0,0,1,(double)a0,(double)a1); return 0;
    }
    case AWT_Graphics_setPaintMode: gfx_of(o)->xorMode=0; return 0;
    case AWT_Graphics_setXORMode: { awt_graphics *g=gfx_of(o); g->xorMode=1; g->xorColor=a0?make_color(color_argb(a0)):make_color(0xffffffff); return 0; }
    case AWT_Graphics_drawLine: {
      awt_graphics *g=gfx_of(o);
      j2d_stroke_line_xy(g,(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3); return 0;
    }
    case AWT_Graphics_fillRect:
    case AWT_Graphics_fill3DRect: {
      awt_graphics *g=gfx_of(o);
      j2d_fill_rect_xy(g,(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3); return 0;
    }
    case AWT_Graphics_drawRect:
    case AWT_Graphics_draw3DRect: {
      awt_graphics *g=gfx_of(o);
      j2d_stroke_rect_xy(g,(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3); return 0;
    }
    case AWT_Graphics_clearRect: {
      awt_graphics *g=gfx_of(o);
      int32_t bg=g->background?color_argb(g->background):0xffffffff;
      j2d_clear_rect(g,(int32_t)a0,(int32_t)a1,(int32_t)a2,(int32_t)a3,bg); return 0;
    }
    case AWT_Graphics_drawRoundRect:
    case AWT_Graphics_fillRoundRect: {
      awt_graphics *g=gfx_of(o);
      j2d_path rp; memset(&rp,0,sizeof(rp)); rp.winding=1;
      j2d_path_add_roundrect(&rp,(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3,(double)(int32_t)a4,(double)(int32_t)a5);
      j2d_render_path(g,&rp,op==AWT_Graphics_fillRoundRect); return 0;
    }
    case AWT_Graphics_drawOval:
      j2d_fill_ellipse_xy(gfx_of(o),(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3,0); return 0;
    case AWT_Graphics_fillOval:
      j2d_fill_ellipse_xy(gfx_of(o),(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3,1); return 0;
    case AWT_Graphics_drawArc:
    case AWT_Graphics_fillArc: {
      awt_graphics *g=gfx_of(o);
      j2d_path ap; memset(&ap,0,sizeof(ap)); ap.winding=1;
      j2d_path_add_arc(&ap,(double)(int32_t)a0,(double)(int32_t)a1,(double)(int32_t)a2,(double)(int32_t)a3,(double)(int32_t)a4,(double)(int32_t)a5,1);
      j2d_render_path(g,&ap,op==AWT_Graphics_fillArc); return 0;
    }
    case AWT_Graphics_drawPolygon:
    case AWT_Graphics_fillPolygon:
    case AWT_Graphics_drawPolyline: {
      awt_graphics *g=gfx_of(o); int32_t n=(int32_t)a2;
      j2d_path pp; memset(&pp,0,sizeof(pp)); pp.winding=1;
      if (n>0) {
        j2d_path_move(&pp,arr_i(a0,0),arr_i(a1,0));
        for(int32_t i=1;i<n;i++) j2d_path_line(&pp,arr_i(a0,i),arr_i(a1,i));
        if(op!=AWT_Graphics_drawPolyline) j2d_path_close(&pp);
      }
      j2d_render_path(g,&pp,op==AWT_Graphics_fillPolygon); return 0;
    }
    case AWT_Graphics_drawString:
      j2d_draw_string(gfx_of(o),a0,(double)(int32_t)a1,(double)(int32_t)a2); return 0;
    case AWT_Graphics_drawChars:
      j2d_draw_chars(gfx_of(o),a0,(int32_t)a1,(int32_t)a2,(double)(int32_t)a3,(double)(int32_t)a4); return 0;
    case AWT_Graphics_drawBytes:
      j2d_draw_bytes(gfx_of(o),a0,(int32_t)a1,(int32_t)a2,(double)(int32_t)a3,(double)(int32_t)a4); return 0;
    case AWT_Graphics_drawImage:
    case AWT_Graphics_drawImage_2:
    case AWT_Graphics_drawImage_3:
    case AWT_Graphics_drawImage_4: {
      awt_graphics *g=gfx_of(o);
      int64_t img=a0; if (!img) return 1;
      awt_image *im=image_of(img);
      int32_t dx,dy,dw,dh;
      if (op==AWT_Graphics_drawImage || op==AWT_Graphics_drawImage_3) {
        dx=(int32_t)a1; dy=(int32_t)a2; dw=im->w; dh=im->h;
      } else if (op==AWT_Graphics_drawImage_2) {
        dx=(int32_t)a1; dy=(int32_t)a2; dw=(int32_t)a3; dh=(int32_t)a4;
      } else {
        dx=(int32_t)a1; dy=(int32_t)a2; dw=(int32_t)a3; dh=(int32_t)a4;
      }
      j2d_draw_image_impl(g,img,dx,dy,dw,dh,0,0);
      return 1;
    }
    case AWT_Graphics_drawImage_5: return 1;
    case AWT_Graphics_copyArea: {
      awt_graphics *g=gfx_of(o);
      int32_t sx=(int32_t)a0,sy=(int32_t)a1,w=(int32_t)a2,h=(int32_t)a3,dx=(int32_t)a4,dy=(int32_t)a5;
      if (!g->pix||w<=0||h<=0) return 0;
      uint32_t *tmp=(uint32_t*)GC_MALLOC_ATOMIC(sizeof(uint32_t)*(size_t)w*(size_t)h);
      for (int32_t y=0;y<h;y++) for(int32_t x=0;x<w;x++) {
        double px,py; j2d_xf_init(g); j2d_xf_apply(g->xf,sx+x+0.5,sy+y+0.5,&px,&py);
        int32_t ix=(int32_t)floor(px), iy=(int32_t)floor(py);
        tmp[y*w+x]=(ix>=0&&iy>=0&&ix<g->w&&iy<g->h)?g->pix[iy*g->w+ix]:0;
      }
      for (int32_t y=0;y<h;y++) for(int32_t x=0;x<w;x++) g_put(g,dx+x,dy+y,tmp[y*w+x]);
      return 0;
    }
    case AWT_Graphics_hitClip: {
      awt_graphics *g=gfx_of(o);
      j2d_xf_init(g);
      double x0,y0,x1,y1;
      j2d_xf_apply(g->xf,(double)a0,(double)a1,&x0,&y0);
      j2d_xf_apply(g->xf,(double)((int32_t)a0+(int32_t)a2),(double)((int32_t)a1+(int32_t)a3),&x1,&y1);
      int32_t x=(int32_t)floor(x0), y=(int32_t)floor(y0), w=(int32_t)ceil(x1-x0), h=(int32_t)ceil(y1-y0);
      if (x+w<=g->clipX||y+h<=g->clipY||x>=g->clipX+g->clipW||y>=g->clipY+g->clipH) return 0;
      return 1;
    }
    case AWT_Graphics2D_draw:
    case AWT_Graphics2D_fill: {
      awt_graphics *g=gfx_of(o);
      if (!a0) return 0;
      j2d_draw_shape(g,a0,op==AWT_Graphics2D_fill);
      return 0;
    }
    case AWT_Graphics2D_getRenderingHints: {
      int64_t h=new_obj("java/awt/RenderingHints");
      int64_t *st=(int64_t*)state8(h,16);
      int64_t m=new_map();
      awt_graphics *g=gfx_of(o);
      if (g->hints) {
        for (int i=22;i<=25;i++) {
          int64_t k=jc_awt_static_obj(i);
          int64_t v=jc_map_get(g->hints,k);
          if (v) jc_map_put(m,k,v);
        }
      }
      st[0]=m;
      return h;
    }
    case AWT_Graphics2D_setRenderingHint: {
      awt_graphics *g=gfx_of(o);
      if (!g->hints) g->hints=new_map();
      jc_map_put(g->hints,a0,a1); return 0;
    }
    case AWT_Graphics2D_getRenderingHint: {
      awt_graphics *g=gfx_of(o); return g->hints?jc_map_get(g->hints,a0):0;
    }
    case AWT_Graphics2D_setRenderingHints:
    case AWT_Graphics2D_addRenderingHints: {
      awt_graphics *g=gfx_of(o);
      if (!g->hints || op==AWT_Graphics2D_setRenderingHints) { g->hints=new_map(); }
      if (a0) {
        for (int i=22;i<=25;i++) {
          int64_t k=jc_awt_static_obj(i);
          int64_t v=jc_map_get(a0,k);
          if (v) jc_map_put(g->hints,k,v);
        }
      }
      return 0;
    }
    case AWT_Graphics2D_setPaint: gfx_of(o)->paint=a0; return 0;
    case AWT_Graphics2D_getPaint: {
      awt_graphics *g=gfx_of(o);
      return g->paint ? g->paint : g->color;
    }
    case AWT_Graphics2D_setStroke: gfx_of(o)->stroke=a0; return 0;
    case AWT_Graphics2D_getStroke: return gfx_of(o)->stroke;
    case AWT_Graphics2D_setComposite: gfx_of(o)->composite=a0; return 0;
    case AWT_Graphics2D_getComposite: return gfx_of(o)->composite;
    case AWT_Graphics2D_setTransform: {
      awt_graphics *g=gfx_of(o);
      j2d_xf_from_obj(g,a0);
      g->transform=a0;
      return 0;
    }
    case AWT_Graphics2D_getTransform: {
      awt_graphics *g=gfx_of(o);
      j2d_xf_init(g);
      int64_t t=new_obj("java/awt/geom/AffineTransform");
      awt_affine *af=(awt_affine*)state8(t,sizeof(awt_affine));
      af->a=g->xf[0]; af->b=g->xf[1]; af->c=g->xf[2];
      af->d=g->xf[3]; af->e=g->xf[4]; af->f=g->xf[5];
      return t;
    }
    case AWT_Graphics2D_transform: {
      if (!a0) return 0;
      awt_affine *t=(awt_affine*)state8(a0,sizeof(*t));
      j2d_xf_concat(gfx_of(o),t->a,t->b,t->c,t->d,t->e,t->f);
      return 0;
    }
    case AWT_Graphics2D_clip: {
      if (!a0) return 0;
      awt_graphics *g=gfx_of(o); j2d_xf_init(g);
      double x=0,y=0,w=0,h=0; j2d_simple_bounds(a0,&x,&y,&w,&h);
      double px[4]={x,x+w,x+w,x}, py[4]={y,y,y+h,y+h};
      double x0=0,y0=0,x1=0,y1=0;
      for(int i=0;i<4;i++){ double ax,ay; j2d_xf_apply(g->xf,px[i],py[i],&ax,&ay);
        if(i==0||ax<x0)x0=ax; if(i==0||ay<y0)y0=ay; if(i==0||ax>x1)x1=ax; if(i==0||ay>y1)y1=ay; }
      int32_t cx0=(int32_t)floor(x0), cy0=(int32_t)floor(y0);
      int32_t cx1=(int32_t)ceil(x1), cy1=(int32_t)ceil(y1);
      if (g->hasClip) {
        if(cx0<g->clipX)cx0=g->clipX; if(cy0<g->clipY)cy0=g->clipY;
        if(cx1>g->clipX+g->clipW)cx1=g->clipX+g->clipW;
        if(cy1>g->clipY+g->clipH)cy1=g->clipY+g->clipH;
      }
      g->clipX=cx0; g->clipY=cy0; g->clipW=cx1>cx0?cx1-cx0:0; g->clipH=cy1>cy0?cy1-cy0:0;
      g->hasClip=1;
      return 0;
    }
    case AWT_Graphics2D_rotate: {
      double th=bits_d(a0), c=cos(th), s=sin(th);
      j2d_xf_concat(gfx_of(o),c,s,-s,c,0,0); return 0;
    }
    case AWT_Graphics2D_rotate_2: {
      double th=bits_d(a0), cx=bits_d(a1), cy=bits_d(a2);
      double c=cos(th), s=sin(th);
      j2d_xf_concat(gfx_of(o),1,0,0,1,cx,cy);
      j2d_xf_concat(gfx_of(o),c,s,-s,c,0,0);
      j2d_xf_concat(gfx_of(o),1,0,0,1,-cx,-cy);
      return 0;
    }
    case AWT_Graphics2D_scale:
      j2d_xf_concat(gfx_of(o),bits_d(a0),0,0,bits_d(a1),0,0); return 0;
    case AWT_Graphics2D_shear:
      j2d_xf_concat(gfx_of(o),1,bits_d(a1),bits_d(a0),1,0,0); return 0;
    case AWT_Graphics2D_translate:
      j2d_xf_concat(gfx_of(o),1,0,0,1,bits_d(a0),bits_d(a1)); return 0;
    case AWT_Graphics2D_getFontRenderContext: {
      awt_graphics *g=gfx_of(o);
      return j2d_new_frc(j2d_aa(g),0);
    }
    case AWT_BasicStroke_init_init:
    case AWT_BasicStroke_init_init_2: {
      int64_t *st=(int64_t*)state8(o,48); memset(st,0,48);
      st[0]=f_bits(bits_f(a0));
      ((int32_t*)((char*)st+8))[0]=op==AWT_BasicStroke_init_init_2?(int32_t)a1:2;
      ((int32_t*)((char*)st+12))[0]=op==AWT_BasicStroke_init_init_2?(int32_t)a2:0;
      float miter=op==AWT_BasicStroke_init_init_2?bits_f(a3):10.0f;
      memcpy((char*)st+16,&miter,4);
      return 0;
    }
    case AWT_BasicStroke_getLineWidth: { int64_t *st=(int64_t*)state8(o,48); return st[0]; }
    case AWT_BasicStroke_getEndCap: { int64_t *st=(int64_t*)state8(o,48); return ((int32_t*)((char*)st+8))[0]; }
    case AWT_BasicStroke_getLineJoin: { int64_t *st=(int64_t*)state8(o,48); return ((int32_t*)((char*)st+12))[0]; }
    /* ---------------- Components */
    case AWT_Component_init_init: comp_init(o, 0, 0); return 0;
    case AWT_Component_getName: return comp_of(o)->name;
    case AWT_Component_setName: comp_of(o)->name=a0; return 0;
    case AWT_Component_getParent: return comp_of(o)->parent;
    case AWT_Component_getToolkit: {
      static int64_t tk = 0;
      if (!tk) tk = new_obj("java/awt/Toolkit");
      return tk;
    }
    case AWT_Component_getTreeLock: {
      static int64_t lock = 0;
      if (!lock) lock = new_obj("java/lang/Object");
      return lock;
    }
    case AWT_Component_isValid: return comp_of(o)->valid;
    case AWT_Component_isDisplayable: return comp_of(o)->displayable;
    case AWT_Component_isVisible: return comp_of(o)->visible;
    case AWT_Component_isShowing: return comp_of(o)->showing;
    case AWT_Component_isEnabled: return comp_of(o)->enabled;
    case AWT_Component_setEnabled:
    case AWT_Component_enable_2: comp_of(o)->enabled=(int32_t)a0; return 0;
    case AWT_Component_enable: comp_of(o)->enabled=1; return 0;
    case AWT_Component_disable: comp_of(o)->enabled=0; return 0;
    case AWT_Component_setVisible: {
      awt_comp *c=comp_of(o); int32_t old=c->visible; c->visible=(int32_t)a0;
      const char *cn=jc_class_of(o)->name;
      int iswin = 0;
      for (jc_class *k = jc_class_of(o); k; k = k->super)
        if (k->name && strcmp(k->name,"java/awt/Window")==0) { iswin = 1; break; }
      if (iswin && c->visible && !old) {
        c->displayable=1; c->showing=1;
        awt_native_window_sync(o);
        int64_t ev=new_obj("java/awt/event/WindowEvent");
        awt_event *e=ev_of(ev); e->source=o; e->id=200; e->when=(int64_t)time(NULL)*1000; jc_evt_init(ev,o);
        dispatch_listeners(o,"java/awt/event/WindowListener","windowOpened","(Ljava/awt/event/WindowEvent;)V",ev);
      } else if (iswin && !c->visible) { c->showing=0; awt_native_window_hide(o); }
      awt_native_mark_dirty(o);
      return 0;
    }
    case AWT_Component_show: comp_of(o)->visible=1; return 0;
    case AWT_Component_show_2: comp_of(o)->visible=(int32_t)a0; return 0;
    case AWT_Component_hide: comp_of(o)->visible=0; return 0;
    case AWT_Component_getForeground: return comp_of(o)->fg;
    case AWT_Component_setForeground: comp_of(o)->fg=a0; return 0;
    case AWT_Component_getBackground: return comp_of(o)->bg;
    case AWT_Component_setBackground: comp_of(o)->bg=a0; return 0;
    case AWT_Component_getFont: {
      awt_comp *c=comp_of(o);
      if (!c->font) { /* inherit parent or default */
        awt_comp *p=c->parent?comp_of(c->parent):NULL;
        c->font = p&&p->font ? p->font : default_font();
      }
      return c->font;
    }
    case AWT_Component_setFont: comp_of(o)->font=a0; return 0;
    case AWT_Component_getLocation: return new_point(comp_of(o)->x,comp_of(o)->y);
    case AWT_Component_getLocation_2: {
      awt_comp *c=comp_of(o); if(a0) set_point(a0,c->x,c->y); return a0;
    }
    case AWT_Component_getLocationOnScreen: {
      awt_comp *c=comp_of(o); int32_t x=c->x,y=c->y;
      for(int64_t p=c->parent;p;p=comp_of(p)->parent){ awt_comp *pc=comp_of(p); x+=pc->x; y+=pc->y; }
      return new_point(x,y);
    }
    case AWT_Component_setLocation:
    case AWT_Component_move: comp_of(o)->x=(int32_t)a0; comp_of(o)->y=(int32_t)a1; awt_native_bounds_changed(o); return 0;
    case AWT_Component_setLocation_2: comp_of(o)->x=point_x(a0); comp_of(o)->y=point_y(a0); awt_native_bounds_changed(o); return 0;
    case AWT_Component_getSize: { awt_comp *c=comp_of(o); return new_dim(c->w,c->h); }
    case AWT_Component_getSize_2: { awt_comp *c=comp_of(o); if(a0) set_dim(a0,c->w,c->h); return a0; }
    case AWT_Component_setSize:
    case AWT_Component_resize: { awt_comp *c=comp_of(o); c->w=(int32_t)a0; c->h=(int32_t)a1; c->valid=0; awt_native_bounds_changed(o); return 0; }
    case AWT_Component_setSize_2: { awt_comp *c=comp_of(o); c->w=dim_w(a0); c->h=dim_h(a0); c->valid=0; awt_native_bounds_changed(o); return 0; }
    case AWT_Component_getBounds: { awt_comp *c=comp_of(o); return new_rect(c->x,c->y,c->w,c->h); }
    case AWT_Component_getBounds_2: { awt_comp *c=comp_of(o); if(a0) rect_set_i(a0,c->x,c->y,c->w,c->h); return a0; }
    case AWT_Component_setBounds: {
      awt_comp *c=comp_of(o); c->x=(int32_t)a0;c->y=(int32_t)a1;c->w=(int32_t)a2;c->h=(int32_t)a3;c->valid=0; awt_native_bounds_changed(o); return 0;
    }
    case AWT_Component_setBounds_2: {
      awt_comp *c=comp_of(o); int32_t x,y,w,h; rect_get_i(a0,&x,&y,&w,&h);
      c->x=x;c->y=y;c->w=w;c->h=h;c->valid=0; awt_native_bounds_changed(o); return 0;
    }
    case AWT_Component_getX: return comp_of(o)->x;
    case AWT_Component_getY: return comp_of(o)->y;
    case AWT_Component_getWidth: return comp_of(o)->w;
    case AWT_Component_getHeight: return comp_of(o)->h;
    case AWT_Component_isOpaque: return comp_of(o)->opaque;
    case AWT_Component_getPreferredSize: {
      awt_comp *c=comp_of(o);
      if (c->prefSet) return new_dim(c->prefW,c->prefH);
      if (c->is_container && c->components && jc_list_size(c->components)>0) {
        if (c->layout) {
          int64_t d=layout_preferred(c->layout,o,0);
          c->prefW=dim_w(d); c->prefH=dim_h(d);
          return d;
        }
      }
      return new_dim(c->w>0?c->w:80, c->h>0?c->h:24);
    }
    case AWT_Component_setPreferredSize: {
      awt_comp *c=comp_of(o);
      if(!a0){c->prefSet=0;return 0;}
      c->prefSet=1;c->prefW=dim_w(a0);c->prefH=dim_h(a0);return 0;
    }
    case AWT_Component_isPreferredSizeSet: return comp_of(o)->prefSet;
    case AWT_Component_getMinimumSize: {
      awt_comp *c=comp_of(o);
      if(c->minSet) return new_dim(c->minW,c->minH);
      return c->prefSet?new_dim(c->prefW,c->prefH):new_dim(0,0);
    }
    case AWT_Component_setMinimumSize: {
      awt_comp *c=comp_of(o); if(!a0){c->minSet=0;return 0;}
      c->minSet=1;c->minW=dim_w(a0);c->minH=dim_h(a0);return 0;
    }
    case AWT_Component_isMinimumSizeSet: return comp_of(o)->minSet;
    case AWT_Component_getMaximumSize: {
      awt_comp *c=comp_of(o);
      if(c->maxSet) return new_dim(c->maxW,c->maxH);
      return new_dim(32767,32767);
    }
    case AWT_Component_setMaximumSize: {
      awt_comp *c=comp_of(o); if(!a0){c->maxSet=0;return 0;}
      c->maxSet=1;c->maxW=dim_w(a0);c->maxH=dim_h(a0);return 0;
    }
    case AWT_Component_isMaximumSizeSet: return comp_of(o)->maxSet;
    case AWT_Component_getAlignmentX: return f_bits(0.5f);
    case AWT_Component_getAlignmentY: return f_bits(0.5f);
    case AWT_Component_doLayout:
    case AWT_Component_validate: comp_of(o)->valid=1; return 0;
    case AWT_Component_invalidate:
    case AWT_Component_revalidate: comp_of(o)->valid=0; return 0;
    case AWT_Component_getGraphics: {
      awt_comp *c=comp_of(o);
      int32_t w=c->w>0?c->w:1, h=c->h>0?c->h:1;
      if (!c->backbuffer) c->backbuffer=make_image(w,h,2,"java/awt/image/BufferedImage");
      else { awt_image *im=image_of(c->backbuffer); if(im->w!=w||im->h!=h) c->backbuffer=make_image(w,h,2,"java/awt/image/BufferedImage"); }
      return make_graphics_for_image(c->backbuffer,"java/awt/Graphics");
    }
    case AWT_Component_getFontMetrics: {
      int64_t fm=new_obj("java/awt/FontMetrics");
      int64_t *st=(int64_t*)state8(fm,16);
      st[0]=a0?a0:(comp_of(o)->font?comp_of(o)->font:default_font());
      return fm;
    }
    case AWT_Component_getCursor: return comp_of(o)->cursor;
    case AWT_Component_setCursor: comp_of(o)->cursor=a0; return 0;
    case AWT_Component_isCursorSet: return comp_of(o)->cursor!=0;
    case AWT_Component_getDropTarget: return comp_of(o)->dropTarget;
    case AWT_Component_setDropTarget: dnd_set_component_target(o,a0); return 0;
    case AWT_Component_paint:
    case AWT_Component_update:
    case AWT_Component_paintAll:
    case AWT_Component_print:
    case AWT_Component_printAll:
      if (comp_of(o)->swing) sw_paint_tree(o, a0);
      return 0;
    case AWT_Component_repaint:
    case AWT_Component_repaint_2:
    case AWT_Component_repaint_3:
    case AWT_Component_repaint_4: awt_native_mark_dirty(o); return 0;
    case AWT_Component_createImage:
      return make_image((int32_t)a0,(int32_t)a1,2,"java/awt/Image");
    case AWT_Component_contains: {
      awt_comp *c=comp_of(o); int32_t x=(int32_t)a0,y=(int32_t)a1;
      return x>=0&&y>=0&&x<c->w&&y<c->h;
    }
    case AWT_Component_contains_2: {
      awt_comp *c=comp_of(o); int32_t x=point_x(a0),y=point_y(a0);
      return x>=0&&y>=0&&x<c->w&&y<c->h;
    }
    case AWT_Component_getComponentAt:
    case AWT_Component_getComponentAt_2: {
      awt_comp *c=comp_of(o);
      int32_t x=op==AWT_Component_getComponentAt?(int32_t)a0:point_x(a0);
      int32_t y=op==AWT_Component_getComponentAt?(int32_t)a1:point_y(a0);
      if(x>=0&&y>=0&&x<c->w&&y<c->h) return o;
      return 0;
    }
    case AWT_Component_dispatchEvent: {
      awt_event *e=(awt_event*)peek16(a0);
      if(e && !e->source){ e->source=o; jc_evt_init(a0,o); }
      dispatch_event_obj(a0); return 0;
    }
    case AWT_Component_addComponentListener: case AWT_Component_removeComponentListener: case AWT_Component_getComponentListeners:
    case AWT_Component_addFocusListener: case AWT_Component_removeFocusListener: case AWT_Component_getFocusListeners:
    case AWT_Component_addHierarchyListener: case AWT_Component_removeHierarchyListener: case AWT_Component_getHierarchyListeners:
    case AWT_Component_addKeyListener: case AWT_Component_removeKeyListener: case AWT_Component_getKeyListeners:
    case AWT_Component_addMouseListener: case AWT_Component_removeMouseListener: case AWT_Component_getMouseListeners:
    case AWT_Component_addMouseMotionListener: case AWT_Component_removeMouseMotionListener: case AWT_Component_getMouseMotionListeners:
    case AWT_Component_addMouseWheelListener: case AWT_Component_removeMouseWheelListener: case AWT_Component_getMouseWheelListeners: {
      const char *iface = (op==AWT_Component_addComponentListener||op==AWT_Component_removeComponentListener||op==AWT_Component_getComponentListeners)?"java/awt/event/ComponentListener":
        (op==AWT_Component_addFocusListener||op==AWT_Component_removeFocusListener||op==AWT_Component_getFocusListeners)?"java/awt/event/FocusListener":
        (op==AWT_Component_addHierarchyListener||op==AWT_Component_removeHierarchyListener||op==AWT_Component_getHierarchyListeners)?"java/awt/event/HierarchyListener":
        (op==AWT_Component_addKeyListener||op==AWT_Component_removeKeyListener||op==AWT_Component_getKeyListeners)?"java/awt/event/KeyListener":
        (op==AWT_Component_addMouseListener||op==AWT_Component_removeMouseListener||op==AWT_Component_getMouseListeners)?"java/awt/event/MouseListener":
        (op==AWT_Component_addMouseMotionListener||op==AWT_Component_removeMouseMotionListener||op==AWT_Component_getMouseMotionListeners)?"java/awt/event/MouseMotionListener":"java/awt/event/MouseWheelListener";
      int isadd = op==AWT_Component_addComponentListener||op==AWT_Component_addFocusListener||op==AWT_Component_addHierarchyListener||op==AWT_Component_addKeyListener||op==AWT_Component_addMouseListener||op==AWT_Component_addMouseMotionListener||op==AWT_Component_addMouseWheelListener;
      int isget = !isadd && !(op==AWT_Component_removeComponentListener||op==AWT_Component_removeFocusListener||op==AWT_Component_removeHierarchyListener||op==AWT_Component_removeKeyListener||op==AWT_Component_removeMouseListener||op==AWT_Component_removeMouseMotionListener||op==AWT_Component_removeMouseWheelListener);
      if (isget) {
        char arr[128]; snprintf(arr,sizeof arr,"[L%s;",iface);
        return comp_get_listeners(o,iface,arr);
      }
      if (isadd) comp_add_listener(o,iface,a0); else comp_remove_listener(o,iface,a0);
      return 0;
    }
    case AWT_Component_getListeners: {
      const char *iface = a0 ? jc_class_of(a0)->name : "";
      char arr[160]; snprintf(arr,sizeof arr,"[L%s;",iface);
      return comp_get_listeners(o,iface,arr);
    }
    case AWT_Component_requestFocus: comp_of(o)->focusOwner=1; return 0;
    case AWT_Component_requestFocusInWindow: comp_of(o)->focusOwner=1; return 1;
    case AWT_Component_hasFocus:
    case AWT_Component_isFocusOwner: return comp_of(o)->focusOwner;
    case AWT_Component_isFocusable:
    case AWT_Component_isFocusTraversable: return comp_of(o)->focusable;
    case AWT_Component_setFocusable: comp_of(o)->focusable=(int32_t)a0; return 0;
    case AWT_Component_addNotify: comp_of(o)->displayable=1; comp_of(o)->showing=1; return 0;
    case AWT_Component_removeNotify: comp_of(o)->displayable=0; comp_of(o)->showing=0; return 0;
    case AWT_Component_toString: {
      char *nm=U(comp_of(o)->name?comp_of(o)->name:S(""));
      char b[256]; snprintf(b,sizeof b,"%s[name=%s,x=%d,y=%d,width=%d,height=%d]",jc_class_of(o)->name,nm,comp_of(o)->x,comp_of(o)->y,comp_of(o)->w,comp_of(o)->h);
      for(char *q=b;*q;q++) if(*q=='/') *q='.';
      return S(b);
    }
    /* ---------------- Container */
    case AWT_Container_init_init: comp_init(o,1,0); return 0;
    case AWT_Container_add:
    case AWT_Container_add_2:
    case AWT_Container_add_3:
    case AWT_Container_add_4: {
      awt_comp *c=comp_of(o);
      int64_t child = (op==AWT_Container_add_4) ? a1 : a0;
      if (!c->components) c->components=new_list();
      if (!child) { throw_cls("java/lang/NullPointerException", NULL); return 0; }
      awt_comp *cc=comp_of(child); cc->parent=o;
      int32_t idx=-1;
      if (op==AWT_Container_add_2) idx=(int32_t)a1;
      if (idx>=0 && idx<jc_list_size(c->components)) jc_list_add_at(c->components,idx,child);
      else jc_list_add(c->components,child);
      if (op==AWT_Container_add && c->layout) {
        const char *ln=jc_class_of(c->layout)->name;
        if (strcmp(ln,"java/awt/BorderLayout")==0) {
          awt_layout *l=layout_of(c->layout);
          if(!l->map) l->map=new_map();
          if(!jc_map_get(l->map,S("Center"))) jc_map_put(l->map,S("Center"),child);
        }
      }
      if (op==AWT_Container_add_3 && c->layout) {
        /* BorderLayout positional constraint */
        const char *ln=jc_class_of(c->layout)->name;
        if (strcmp(ln,"java/awt/BorderLayout")==0) {
          awt_layout *l=layout_of(c->layout);
          if(!l->map) l->map=new_map();
          if(a1) jc_map_put(l->map,a1,child);
        }
      }
      if (op==AWT_Container_add_4 && c->layout) {
        const char *ln=jc_class_of(c->layout)->name;
        if (strcmp(ln,"java/awt/BorderLayout")==0) {
          awt_layout *l=layout_of(c->layout);
          if(!l->map) l->map=new_map();
          jc_map_put(l->map,a0,child);
        }
      }
      /* fire container event */
      int64_t ev=new_obj("java/awt/event/ContainerEvent");
      awt_event *e=ev_of(ev); e->source=o; e->id=300; e->arg=child; e->when=(int64_t)time(NULL)*1000;
      jc_evt_init(ev,o);
      dispatch_listeners(o,"java/awt/event/ContainerListener","componentAdded","(Ljava/awt/event/ContainerEvent;)V",ev);
      return (op==AWT_Container_add||op==AWT_Container_add_2||op==AWT_Container_add_4)?child:0;
    }
    case AWT_Container_remove:
    case AWT_Container_remove_2: {
      awt_comp *c=comp_of(o);
      if (!c->components) return 0;
      int32_t idx=-1;
      if (op==AWT_Container_remove_2) idx=(int32_t)a0;
      else for(int32_t i=0;i<jc_list_size(c->components);i++) if(jc_list_get(c->components,i)==a0){idx=i;break;}
      if (idx<0||idx>=jc_list_size(c->components)) return 0;
      int64_t child=jc_list_remove_at(c->components,idx);
      if(child) comp_of(child)->parent=0;
      int64_t ev=new_obj("java/awt/event/ContainerEvent");
      awt_event *e=ev_of(ev); e->source=o; e->id=301; e->arg=child; e->when=(int64_t)time(NULL)*1000;
      jc_evt_init(ev,o);
      dispatch_listeners(o,"java/awt/event/ContainerListener","componentRemoved","(Ljava/awt/event/ContainerEvent;)V",ev);
      return 0;
    }
    case AWT_Container_removeAll: {
      awt_comp *c=comp_of(o);
      if(c->components){ for(int32_t i=0;i<jc_list_size(c->components);i++){ int64_t ch=jc_list_get(c->components,i); if(ch) comp_of(ch)->parent=0; } jc_list_clear(c->components); }
      return 0;
    }
    case AWT_Container_getComponents: {
      awt_comp *c=comp_of(o); int32_t n=c->components?jc_list_size(c->components):0;
      int64_t arr=new_array_ref("[Ljava/awt/Component;",n);
      for(int32_t i=0;i<n;i++) arr_set(arr,i,jc_list_get(c->components,i));
      return arr;
    }
    case AWT_Container_getComponentCount: {
      awt_comp *c=comp_of(o); return c->components?jc_list_size(c->components):0;
    }
    case AWT_Container_getComponent: {
      awt_comp *c=comp_of(o); int32_t i=(int32_t)a0;
      if(!c->components||i<0||i>=jc_list_size(c->components)){throw_cls("java/lang/ArrayIndexOutOfBoundsException","Index out of bounds");return 0;}
      return jc_list_get(c->components,i);
    }
    case AWT_Container_getLayout: return comp_of(o)->layout;
    case AWT_Container_setLayout: comp_of(o)->layout=a0; return 0;
    case AWT_Container_doLayout:
    case AWT_Container_layout: {
      awt_comp *c=comp_of(o);
      if (c->layout) layout_apply(c->layout,o);
      return 0;
    }
    case AWT_Container_validate: comp_of(o)->valid=1; return 0;
    case AWT_Container_invalidate: comp_of(o)->valid=0; return 0;
    case AWT_Container_paintComponents:
    case AWT_Container_printComponents: return 0;
    case AWT_Container_getInsets: {
      int64_t ins=new_obj("java/awt/Insets");
      if (jc_class_of(o)->name && strcmp(jc_class_of(o)->name,"java/awt/Window")==0) { }
      return ins;
    }
    case AWT_Container_addContainerListener:
    case AWT_Container_removeContainerListener:
    case AWT_Container_getContainerListeners: {
      if(op==AWT_Container_addContainerListener) comp_add_listener(o,"java/awt/event/ContainerListener",a0);
      else if(op==AWT_Container_removeContainerListener) comp_remove_listener(o,"java/awt/event/ContainerListener",a0);
      else return comp_get_listeners(o,"java/awt/event/ContainerListener","[Ljava/awt/event/ContainerListener;");
      return 0;
    }
    case AWT_Container_isValidateRoot: return 0;
    case AWT_Container_getComponentAt:
    case AWT_Container_getComponentAt_2: {
      awt_comp *c=comp_of(o);
      int32_t x=op==AWT_Container_getComponentAt?(int32_t)a0:point_x(a0);
      int32_t y=op==AWT_Container_getComponentAt?(int32_t)a1:point_y(a0);
      if(c->components){
        for(int32_t i=jc_list_size(c->components)-1;i>=0;i--){
          int64_t ch=jc_list_get(c->components,i); awt_comp *cc=comp_of(ch);
          if(cc->visible && x>=cc->x && y>=cc->y && x<cc->x+cc->w && y<cc->y+cc->h){
            if(cc->is_container) {
              /* recurse one level through dispatch? simple */
              int64_t sub = call_cb(ch,"java/awt/Component","getComponentAt","(II)Ljava/awt/Component;",(int64_t[]){x-cc->x,y-cc->y},2,NULL);
              if(sub) return sub;
            }
            return ch;
          }
        }
      }
      return 0;
    }
    /* ---------------- Window/Frame/Dialog */
    case AWT_Window_init_init:
    case AWT_Window_init_init_2: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,1,0); awt_comp *c=comp_of(o); c->owner=a0; c->displayable=1; c->showing=c->visible; return 0;
    }
    case AWT_Window_getOwner: return comp_of(o)->owner;
    case AWT_Window_getOwnedWindows: {
      static int64_t empty = -1;
      if (empty == -1) empty = new_array_ref("[Ljava/awt/Window;",0);
      return empty;
    }
    case AWT_Window_pack: {
      awt_comp *c=comp_of(o);
      if (c->layout) {
        int64_t d=layout_preferred(c->layout,o,0);
        c->w=dim_w(d); c->h=dim_h(d);
      } else if (c->prefSet) { c->w=c->prefW; c->h=c->prefH; }
      else {
        int32_t maxw=0,maxh=0;
        if(c->components) for(int32_t i=0;i<jc_list_size(c->components);i++){ awt_comp *cc=comp_of(jc_list_get(c->components,i)); int32_t cw=(int32_t)comp_pref_w(cc),ch=(int32_t)comp_pref_h(cc); if(cw>maxw)maxw=cw; if(ch>maxh)maxh=ch; }
        if(maxw>0||maxh>0){ c->w=maxw; c->h=maxh; }
      }
      awt_native_bounds_changed(o);
      return 0;
    }
    case AWT_Window_setLocationRelativeTo: {
      awt_comp *c=comp_of(o);
      if(a0){ awt_comp *other=comp_of(a0); c->x=(other->w-c->w)/2; c->y=(other->h-c->h)/2; }
      else { c->x=(1920-c->w)/2; c->y=(1080-c->h)/2; }
      return 0;
    }
    case AWT_Window_toFront:
    case AWT_Window_toBack: return 0;
    case AWT_Window_addWindowListener:
    case AWT_Window_removeWindowListener:
    case AWT_Window_getWindowListeners:
    case AWT_Window_addWindowStateListener:
    case AWT_Window_removeWindowStateListener:
    case AWT_Window_addWindowFocusListener:
    case AWT_Window_removeWindowFocusListener: {
      const char *iface = (op==AWT_Window_addWindowListener||op==AWT_Window_removeWindowListener||op==AWT_Window_getWindowListeners)?"java/awt/event/WindowListener":
        (op==AWT_Window_addWindowStateListener||op==AWT_Window_removeWindowStateListener)?"java/awt/event/WindowStateListener":"java/awt/event/WindowFocusListener";
      int isadd = op==AWT_Window_addWindowListener||op==AWT_Window_addWindowStateListener||op==AWT_Window_addWindowFocusListener;
      int isget = op==AWT_Window_getWindowListeners;
      if (isget) {
        char arr[128]; snprintf(arr,sizeof arr,"[L%s;",iface);
        return comp_get_listeners(o,iface,arr);
      }
      if(isadd) comp_add_listener(o,iface,a0); else comp_remove_listener(o,iface,a0);
      return 0;
    }
    case AWT_Window_isActive: return comp_of(o)->active;
    case AWT_Window_dispose: {
      awt_comp *c=comp_of(o); c->visible=0; c->showing=0; c->displayable=0;
      awt_native_window_destroy(o);
      int64_t ev=new_obj("java/awt/event/WindowEvent");
      awt_event *e=ev_of(ev); e->source=o; e->id=202; e->when=(int64_t)time(NULL)*1000; jc_evt_init(ev,o);
      dispatch_listeners(o,"java/awt/event/WindowListener","windowClosed","(Ljava/awt/event/WindowEvent;)V",ev);
      return 0;
    }
    case AWT_Window_getGraphicsConfiguration: return new_obj("java/awt/GraphicsConfiguration");
    case AWT_Frame_init_init:
    case AWT_Frame_init_init_2: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,1,0); awt_comp *c=comp_of(o);
      c->title = op==AWT_Frame_init_init_2 ? a0 : S("");
      c->resizable=1; c->displayable=1; c->showing=c->visible; return 0;
    }
    case AWT_Frame_getTitle: return comp_of(o)->title;
    case AWT_Frame_setTitle: comp_of(o)->title=a0; if(comp_of(o)->native_win){ char *t=U(a0); jc_gui_window_set_title(comp_of(o)->native_win,t); } return 0;
    case AWT_Frame_isResizable: return comp_of(o)->resizable;
    case AWT_Frame_setResizable: comp_of(o)->resizable=(int32_t)a0; return 0;
    case AWT_Frame_getIconImage: return comp_of(o)->iconImage;
    case AWT_Frame_setIconImage: comp_of(o)->iconImage=a0; return 0;
    case AWT_Frame_getMenuBar: return comp_of(o)->menuBar;
    case AWT_Frame_setMenuBar: comp_of(o)->menuBar=a0; return 0;
    case AWT_Frame_remove: return 0;
    case AWT_Frame_getState: return comp_of(o)->state;
    case AWT_Frame_setState: comp_of(o)->state=(int32_t)a0; return 0;
    case AWT_Frame_isUndecorated: return comp_of(o)->undecorated;
    case AWT_Frame_setUndecorated: comp_of(o)->undecorated=(int32_t)a0; return 0;
    case AWT_Frame_getExtendedState: return comp_of(o)->extendedState;
    case AWT_Frame_setExtendedState: comp_of(o)->extendedState=(int32_t)a0; return 0;
    case AWT_Dialog_init_init:
    case AWT_Dialog_init_init_2:
    case AWT_Dialog_init_init_3:
    case AWT_Dialog_init_init_4:
    case AWT_Dialog_init_init_5: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,1,0); awt_comp *c=comp_of(o); c->owner=a0;
      if(op==AWT_Dialog_init_init_2||op==AWT_Dialog_init_init_4) c->title=a1;
      if(op==AWT_Dialog_init_init_3) c->modal=(int32_t)a1;
      if(op==AWT_Dialog_init_init_4) c->modal=(int32_t)a2;
      c->resizable=1; c->displayable=1; c->showing=c->visible; return 0;
    }
    case AWT_Dialog_getTitle: return comp_of(o)->title;
    case AWT_Dialog_setTitle: comp_of(o)->title=a0; if(comp_of(o)->native_win){ char *t=U(a0); jc_gui_window_set_title(comp_of(o)->native_win,t); } return 0;
    case AWT_Dialog_isModal: return comp_of(o)->modal;
    case AWT_Dialog_setModal: comp_of(o)->modal=(int32_t)a0; return 0;
    case AWT_Dialog_isResizable: return comp_of(o)->resizable;
    case AWT_Dialog_setResizable: comp_of(o)->resizable=(int32_t)a0; return 0;
    case AWT_Dialog_isUndecorated: return comp_of(o)->undecorated;
    case AWT_Dialog_setUndecorated: comp_of(o)->undecorated=(int32_t)a0; return 0;
    case AWT_Panel_init_init:
    case AWT_Panel_init_init_2:
      comp_init(o,1,1);
      if(op==AWT_Panel_init_init_2) comp_of(o)->layout=a0;
      return 0;
    case AWT_Canvas_init_init: comp_init(o,0,1); return 0;
    /* ---------------- Controls */
    case AWT_Button_init_init:
    case AWT_Button_init_init_2:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); comp_of(o)->text = op==AWT_Button_init_init_2 ? a0 : S(""); return 0;
    case AWT_Button_getLabel: return comp_of(o)->text;
    case AWT_Button_setLabel: comp_of(o)->text=a0; return 0;
    case AWT_Button_getActionCommand: {
      awt_comp *c=comp_of(o); return c->actionCommand ? c->actionCommand : (c->text?c->text:S(""));
    }
    case AWT_Button_setActionCommand: comp_of(o)->actionCommand=a0; return 0;
    case AWT_Button_addActionListener:
    case AWT_Button_removeActionListener:
    case AWT_Button_getActionListeners:
    case AWT_TextField_addActionListener:
    case AWT_TextField_removeActionListener:
    case AWT_TextField_getActionListeners:
    case AWT_List_addActionListener:
    case AWT_List_removeActionListener:
    case AWT_MenuItem_addActionListener:
    case AWT_MenuItem_removeActionListener:
    case AWT_MenuItem_getActionListeners: {
      int isget = op==AWT_Button_getActionListeners||op==AWT_TextField_getActionListeners||op==AWT_MenuItem_getActionListeners;
      int isadd = op==AWT_Button_addActionListener||op==AWT_TextField_addActionListener||op==AWT_List_addActionListener||op==AWT_MenuItem_addActionListener;
      if(isget) return comp_get_listeners(o,"java/awt/event/ActionListener","[Ljava/awt/event/ActionListener;");
      if(isadd) comp_add_listener(o,"java/awt/event/ActionListener",a0);
      else comp_remove_listener(o,"java/awt/event/ActionListener",a0);
      return 0;
    }
    case AWT_Label_init_init:
    case AWT_Label_init_init_2:
    case AWT_Label_init_init_3:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0);
      comp_of(o)->text = op==AWT_Label_init_init ? S("") : a0;
      comp_of(o)->alignment = op==AWT_Label_init_init_3 ? (int32_t)a1 : 0;
      return 0;
    case AWT_Label_getText: return comp_of(o)->text;
    case AWT_Label_setText: comp_of(o)->text=a0; return 0;
    case AWT_Label_getAlignment: return comp_of(o)->alignment;
    case AWT_Label_setAlignment: comp_of(o)->alignment=(int32_t)a0; return 0;
    case AWT_TextComponent_getText: { awt_comp *c=comp_of(o); return c->text?c->text:S(""); }
    case AWT_TextComponent_setText: {
      awt_comp *c=comp_of(o); c->text=a0?a0:S("");
      if(a0){ int32_t n=((jc_string*)(intptr_t)a0)->length; c->selStart=0; c->selEnd=n; }
      return 0;
    }
    case AWT_TextComponent_getSelectedText: {
      awt_comp *c=comp_of(o);
      int64_t txt=c->text?c->text:S("");
      int32_t n=((jc_string*)(intptr_t)txt)->length;
      int32_t s1=c->selStart,s2=c->selEnd;
      if(s1<0)s1=0;if(s2>n)s2=n;if(s2<s1)s2=s1;
      if(s1==0&&s2==n&&n>0) return txt;
      int64_t sb=jc_sb_new();
      for(int32_t i=s1;i<s2;i++){ jc_string *st=(jc_string*)(intptr_t)txt; jc_sb_append_char(sb,st->chars[i]); }
      return jc_sb_to_string(sb);
    }
    case AWT_TextComponent_select: { awt_comp *c=comp_of(o); c->selStart=(int32_t)a0; c->selEnd=(int32_t)a1; return 0; }
    case AWT_TextComponent_selectAll: {
      awt_comp *c=comp_of(o); int64_t txt=c->text?c->text:S("");
      c->selStart=0; c->selEnd=((jc_string*)(intptr_t)txt)->length; return 0;
    }
    case AWT_TextComponent_getSelectionStart: return comp_of(o)->selStart;
    case AWT_TextComponent_getSelectionEnd: return comp_of(o)->selEnd;
    case AWT_TextComponent_isEditable: return comp_of(o)->editable;
    case AWT_TextComponent_setEditable: comp_of(o)->editable=(int32_t)a0; return 0;
    case AWT_TextField_init_init:
    case AWT_TextField_init_init_2:
    case AWT_TextField_init_init_3:
    case AWT_TextField_init_init_4: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); awt_comp *c=comp_of(o); c->text=S(""); c->editable=1;
      if(op==AWT_TextField_init_init_2) c->text=a0?a0:S("");
      else if(op==AWT_TextField_init_init_3) c->columns=(int32_t)a0;
      else if(op==AWT_TextField_init_init_4){ c->text=a0?a0:S(""); c->columns=(int32_t)a1; }
      return 0;
    }
    case AWT_TextField_getColumns: return comp_of(o)->columns;
    case AWT_TextField_setColumns: comp_of(o)->columns=(int32_t)a0; return 0;
    case AWT_TextField_getEchoChar: return comp_of(o)->echoChar;
    case AWT_TextField_setEchoChar: comp_of(o)->echoChar=(int32_t)a0; comp_of(o)->echoSet=1; return 0;
    case AWT_TextField_echoCharIsSet: return comp_of(o)->echoSet;
    case AWT_TextArea_init_init:
    case AWT_TextArea_init_init_2:
    case AWT_TextArea_init_init_3:
    case AWT_TextArea_init_init_4: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); awt_comp *c=comp_of(o); c->text=S(""); c->editable=1;
      if(op==AWT_TextArea_init_init_2) c->text=a0?a0:S("");
      else if(op==AWT_TextArea_init_init_3){ c->rows=(int32_t)a0; c->columns=(int32_t)a1; }
      else if(op==AWT_TextArea_init_init_4){ c->text=a0?a0:S(""); c->rows=(int32_t)a1; c->columns=(int32_t)a2; }
      return 0;
    }
    case AWT_TextArea_append: {
      awt_comp *c=comp_of(o); int64_t sb=jc_sb_new();
      if(c->text) jc_sb_append_str(sb,c->text);
      if(a0) jc_sb_append_str(sb,a0);
      c->text=jc_sb_to_string(sb); fire_text_event(o); return 0;
    }
    case AWT_TextArea_insert: {
      awt_comp *c=comp_of(o); int64_t txt=c->text?c->text:S(""); int32_t pos=(int32_t)a1;
      int32_t n=((jc_string*)(intptr_t)txt)->length; if(pos<0)pos=0; if(pos>n)pos=n;
      int64_t sb=jc_sb_new();
      for(int32_t i=0;i<pos;i++) jc_sb_append_char(sb,((jc_string*)(intptr_t)txt)->chars[i]);
      if(a0) jc_sb_append_str(sb,a0);
      for(int32_t i=pos;i<n;i++) jc_sb_append_char(sb,((jc_string*)(intptr_t)txt)->chars[i]);
      c->text=jc_sb_to_string(sb); fire_text_event(o); return 0;
    }
    case AWT_TextArea_replaceRange: {
      awt_comp *c=comp_of(o); int64_t txt=c->text?c->text:S(""); int32_t s1=(int32_t)a1,s2=(int32_t)a2;
      int32_t n=((jc_string*)(intptr_t)txt)->length;
      if(s1<0)s1=0;if(s2>n)s2=n;if(s2<s1)s2=s1;
      int64_t sb=jc_sb_new();
      for(int32_t i=0;i<s1;i++) jc_sb_append_char(sb,((jc_string*)(intptr_t)txt)->chars[i]);
      if(a0) jc_sb_append_str(sb,a0);
      for(int32_t i=s2;i<n;i++) jc_sb_append_char(sb,((jc_string*)(intptr_t)txt)->chars[i]);
      c->text=jc_sb_to_string(sb); fire_text_event(o); return 0;
    }
    case AWT_TextArea_getRows: return comp_of(o)->rows;
    case AWT_TextArea_setRows: comp_of(o)->rows=(int32_t)a0; return 0;
    case AWT_TextArea_getColumns: return comp_of(o)->columns;
    case AWT_TextArea_setColumns: comp_of(o)->columns=(int32_t)a0; return 0;
    case AWT_TextArea_addTextListener:
    case AWT_TextArea_removeTextListener:
      if(op==AWT_TextArea_addTextListener) comp_add_listener(o,"java/awt/event/TextListener",a0);
      else comp_remove_listener(o,"java/awt/event/TextListener",a0);
      return 0;
    case AWT_Checkbox_init_init:
    case AWT_Checkbox_init_init_2:
    case AWT_Checkbox_init_init_3:
    case AWT_Checkbox_init_init_4: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); awt_comp *c=comp_of(o);
      if(op==AWT_Checkbox_init_init_2) c->text=a0;
      else if(op==AWT_Checkbox_init_init_3){ c->text=a0; c->state=(int32_t)a1; }
      else if(op==AWT_Checkbox_init_init_4){ c->text=a0; c->group=a1; c->state=(int32_t)a2;
        if(a1 && c->state){ awt_comp *g=comp_of(a1); g->selected=o; }
      }
      return 0;
    }
    case AWT_Checkbox_getLabel: return comp_of(o)->text;
    case AWT_Checkbox_setLabel: comp_of(o)->text=a0; return 0;
    case AWT_Checkbox_getState: return comp_of(o)->state;
    case AWT_Checkbox_setState: {
      awt_comp *c=comp_of(o); int32_t old=c->state; c->state=(int32_t)a0;
      if(c->state && c->group){ awt_comp *g=comp_of(c->group); int64_t oldsel=g->selected;
        if(oldsel && oldsel!=o) comp_of(oldsel)->state=0; g->selected=o; }
      if(old!=c->state) fire_item_event(o,o,c->state?1:2);
      return 0;
    }
    case AWT_Checkbox_getCheckboxGroup: return comp_of(o)->group;
    case AWT_Checkbox_setCheckboxGroup: {
      awt_comp *c=comp_of(o); c->group=a0;
      if(c->state && a0){ awt_comp *g=comp_of(a0); int64_t old=g->selected; if(old&&old!=o) comp_of(old)->state=0; g->selected=o; }
      return 0;
    }
    case AWT_Checkbox_getSelectedObjects: {
      awt_comp *c=comp_of(o); if(!c->state){ int64_t a=new_array_ref("[Ljava/lang/Object;",0); return a; }
      int64_t a=new_array_ref("[Ljava/lang/Object;",1); arr_set(a,0,o); return a;
    }
    case AWT_Checkbox_addItemListener:
    case AWT_Checkbox_removeItemListener:
    case AWT_Checkbox_getItemListeners:
    case AWT_Choice_addItemListener:
    case AWT_Choice_removeItemListener:
    case AWT_List_addItemListener:
    case AWT_List_removeItemListener:
    case AWT_CheckboxMenuItem_addItemListener:
    case AWT_CheckboxMenuItem_removeItemListener: {
      int isget = op==AWT_Checkbox_getItemListeners;
      int isadd = op==AWT_Checkbox_addItemListener||op==AWT_Choice_addItemListener||op==AWT_List_addItemListener||op==AWT_CheckboxMenuItem_addItemListener;
      if(isget) return comp_get_listeners(o,"java/awt/event/ItemListener","[Ljava/awt/event/ItemListener;");
      if(isadd) comp_add_listener(o,"java/awt/event/ItemListener",a0);
      else comp_remove_listener(o,"java/awt/event/ItemListener",a0);
      return 0;
    }
    case AWT_CheckboxGroup_init_init: { awt_comp *g=comp_of(o); g->selected=0; return 0; }
    case AWT_CheckboxGroup_getSelectedCheckbox: { return comp_of(o)->selected; }
    case AWT_CheckboxGroup_setSelectedCheckbox: {
      awt_comp *g=comp_of(o); int64_t old=g->selected;
      if(old && old!=a0) comp_of(old)->state=0;
      g->selected=a0; if(a0) comp_of(a0)->state=1; return 0;
    }
    case AWT_CheckboxGroup_toString: {
      char b[128]; snprintf(b,sizeof b,"java.awt.CheckboxGroup[selectedCheckbox=%s]", comp_of(o)->selected?"selected":"null"); return S(b);
    }
    case AWT_Choice_init_init: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); awt_comp *c=comp_of(o); c->items=new_list(); c->selectedIndex=-1; return 0;
    }
    case AWT_Choice_add:
    case AWT_Choice_addItem: {
      awt_comp *c=comp_of(o); if(!c->items)c->items=new_list();
      jc_list_add(c->items,a0); if(c->selectedIndex<0)c->selectedIndex=0; return 0;
    }
    case AWT_Choice_insert: {
      awt_comp *c=comp_of(o); if(!c->items)c->items=new_list();
      int32_t idx=(int32_t)a1; if(idx<0)idx=0; if(idx>jc_list_size(c->items))idx=jc_list_size(c->items);
      jc_list_add_at(c->items,idx,a0); if(c->selectedIndex<0)c->selectedIndex=0; return 0;
    }
    case AWT_Choice_remove:
    case AWT_Choice_remove_2: {
      awt_comp *c=comp_of(o); if(!c->items)return 0;
      int32_t n=jc_list_size(c->items);
      if(op==AWT_Choice_remove){ char *want=U(a0); for(int32_t i=0;i<n;i++){ int64_t it=jc_list_get(c->items,i); if(it&&want&&strcmp(U(it),want)==0){jc_list_remove_at(c->items,i);break;} } }
      else { int32_t idx=(int32_t)a0; if(idx>=0&&idx<n) jc_list_remove_at(c->items,idx); }
      if(jc_list_size(c->items)==0)c->selectedIndex=-1; else if(c->selectedIndex>=jc_list_size(c->items))c->selectedIndex=jc_list_size(c->items)-1;
      return 0;
    }
    case AWT_Choice_removeAll: { awt_comp *c=comp_of(o); if(c->items)jc_list_clear(c->items); c->selectedIndex=-1; return 0; }
    case AWT_Choice_getItem: {
      awt_comp *c=comp_of(o); int32_t i=(int32_t)a0;
      if(!c->items||i<0||i>=jc_list_size(c->items)){throw_cls("java/lang/ArrayIndexOutOfBoundsException","Index out of bounds");return 0;}
      return jc_list_get(c->items,i);
    }
    case AWT_Choice_getItemCount: { awt_comp *c=comp_of(o); return c->items?jc_list_size(c->items):0; }
    case AWT_Choice_getSelectedIndex: return comp_of(o)->selectedIndex;
    case AWT_Choice_getSelectedItem: {
      awt_comp *c=comp_of(o); if(!c->items||c->selectedIndex<0||c->selectedIndex>=jc_list_size(c->items))return 0;
      return jc_list_get(c->items,c->selectedIndex);
    }
    case AWT_Choice_select:
    case AWT_Choice_select_2: {
      awt_comp *c=comp_of(o); int32_t n=c->items?jc_list_size(c->items):0, old=c->selectedIndex;
      if(op==AWT_Choice_select){ int32_t idx=(int32_t)a0; if(idx>=0&&idx<n)c->selectedIndex=idx; }
      else { char *want=U(a0); if(want) for(int32_t i=0;i<n;i++){ int64_t it=jc_list_get(c->items,i); if(it&&strcmp(U(it),want)==0){c->selectedIndex=i;break;} } }
      if(old!=c->selectedIndex && c->selectedIndex>=0 && c->selectedIndex<n)
        fire_item_event(o,jc_list_get(c->items,c->selectedIndex),1);
      return 0;
    }
    case AWT_Choice_getSelectedObjects: {
      awt_comp *c=comp_of(o);
      int64_t sel=0;
      if(c->items && c->selectedIndex>=0 && c->selectedIndex<jc_list_size(c->items)) sel=jc_list_get(c->items,c->selectedIndex);
      int64_t a=new_array_ref("[Ljava/lang/Object;",sel?1:0);
      if(sel) arr_set(a,0,sel); return a;
    }
    case AWT_List_init_init:
    case AWT_List_init_init_2:
    case AWT_List_init_init_3: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); awt_comp *c=comp_of(o); c->items=new_list(); c->selectedIndex=-1;
      c->selected=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"),0,4);
      if(op!=AWT_List_init_init) c->visibleRows=(int32_t)a0;
      if(op==AWT_List_init_init_3) c->multipleMode=(int32_t)a1;
      return 0;
    }
    case AWT_List_add:
    case AWT_List_add_2:
    case AWT_List_addItem:
    case AWT_List_addItem_2: {
      awt_comp *c=comp_of(o); if(!c->items)c->items=new_list();
      int32_t idx=-1;
      if(op==AWT_List_add_2) idx=(int32_t)a1;
      if(op==AWT_List_addItem_2) idx=(int32_t)a1;
      int32_t oldn=jc_list_size(c->items);
      if(idx>=0&&idx<=oldn) jc_list_add_at(c->items,idx,a0); else jc_list_add(c->items,a0);
      int32_t nn=jc_list_size(c->items);
      int64_t arr=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"),nn,4);
      for(int32_t i=0;i<nn;i++){ int32_t ni=i; if(idx>=0&&i==idx)ni=-1; else if(idx>=0&&i>idx)ni=i-1; if(ni>=0 && arr_i(c->selected,ni)) arr_i_set(arr,i,1); }
      c->selected=arr; return 0;
    }
    case AWT_List_remove:
    case AWT_List_remove_2: {
      awt_comp *c=comp_of(o); if(!c->items)return 0;
      int32_t n=jc_list_size(c->items), idx=-1;
      if(op==AWT_List_remove_2) idx=(int32_t)a0;
      else { char *want=U(a0); if(want) for(int32_t i=0;i<n;i++){ int64_t it=jc_list_get(c->items,i); if(it&&strcmp(U(it),want)==0){idx=i;break;} } }
      if(idx<0||idx>=n)return 0;
      jc_list_remove_at(c->items,idx);
      int32_t nn=jc_list_size(c->items);
      int64_t arr=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"),nn,4);
      for(int32_t i=0;i<nn;i++){ int32_t oi=i<idx?i:i+1; arr_i_set(arr,i,arr_i(c->selected,oi)); }
      c->selected=arr; c->selectedIndex=-1;
      for(int32_t i=0;i<nn;i++) if(arr_i(c->selected,i)){c->selectedIndex=i;break;}
      return 0;
    }
    case AWT_List_removeAll:
    case AWT_List_clear: {
      awt_comp *c=comp_of(o); if(c->items)jc_list_clear(c->items);
      c->selected=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"),0,4);
      c->selectedIndex=-1; return 0;
    }
    case AWT_List_getItem: {
      awt_comp *c=comp_of(o); int32_t i=(int32_t)a0;
      if(!c->items||i<0||i>=jc_list_size(c->items)){throw_cls("java/lang/ArrayIndexOutOfBoundsException","Index out of bounds");return 0;}
      return jc_list_get(c->items,i);
    }
    case AWT_List_getItemCount: { awt_comp *c=comp_of(o); return c->items?jc_list_size(c->items):0; }
    case AWT_List_getSelectedItem: {
      awt_comp *c=comp_of(o);
      if(!c->items)return 0;
      for(int32_t i=0;i<jc_list_size(c->items);i++) if(arr_i(c->selected,i)) return jc_list_get(c->items,i);
      return 0;
    }
    case AWT_List_getSelectedIndex: {
      awt_comp *c=comp_of(o);
      if(!c->items)return -1;
      for(int32_t i=0;i<jc_list_size(c->items);i++) if(arr_i(c->selected,i)) return i;
      return -1;
    }
    case AWT_List_getSelectedIndexes: {
      awt_comp *c=comp_of(o); int32_t n=c->items?jc_list_size(c->items):0;
      int32_t count=0; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)) count++;
      int64_t arr=(int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"),count,4);
      int32_t k=0; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)) arr_i_set(arr,k++,i);
      return arr;
    }
    case AWT_List_getSelectedItems: {
      awt_comp *c=comp_of(o); int32_t n=c->items?jc_list_size(c->items):0;
      int32_t count=0; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)) count++;
      int64_t arr=new_array_ref("[Ljava/lang/String;",count);
      int32_t k=0; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)) arr_set(arr,k++,jc_list_get(c->items,i));
      return arr;
    }
    case AWT_List_getSelectedObjects: {
      awt_comp *c=comp_of(o); int32_t n=c->items?jc_list_size(c->items):0;
      int32_t count=0; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)) count++;
      int64_t arr=new_array_ref("[Ljava/lang/Object;",count);
      int32_t k=0; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)) arr_set(arr,k++,jc_list_get(c->items,i));
      return arr;
    }
    case AWT_List_select:
    case AWT_List_deselect: {
      awt_comp *c=comp_of(o); int32_t n=c->items?jc_list_size(c->items):0, idx=(int32_t)a0;
      if(idx<0||idx>=n)return 0;
      if(op==AWT_List_select && !c->multipleMode){ for(int32_t i=0;i<n;i++) arr_i_set(c->selected,i,0); }
      int32_t was=arr_i(c->selected,idx);
      arr_i_set(c->selected,idx,op==AWT_List_select?1:0);
      c->selectedIndex=-1; for(int32_t i=0;i<n;i++) if(arr_i(c->selected,i)){c->selectedIndex=i;break;}
      if(was!=(op==AWT_List_select?1:0)) fire_item_event(o,jc_list_get(c->items,idx),op==AWT_List_select?1:2);
      return 0;
    }
    case AWT_List_isIndexSelected: {
      awt_comp *c=comp_of(o); return arr_i(c->selected,(int32_t)a0);
    }
    case AWT_List_setMultipleMode: comp_of(o)->multipleMode=(int32_t)a0; return 0;
    case AWT_List_isMultipleMode: return comp_of(o)->multipleMode;
    case AWT_Scrollbar_init_init:
    case AWT_Scrollbar_init_init_2:
    case AWT_Scrollbar_init_init_3: {
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); awt_comp *c=comp_of(o);
      c->orientation=op==AWT_Scrollbar_init_init?1:(int32_t)a0;
      c->scrollMin=0; c->scrollMax=100; c->scrollVisible=10; c->scrollValue=0; c->unitInc=1; c->blockInc=10;
      if(op==AWT_Scrollbar_init_init_3){ c->orientation=(int32_t)a0; c->scrollValue=(int32_t)a1; c->scrollVisible=(int32_t)a2; c->scrollMin=(int32_t)a3; c->scrollMax=(int32_t)a4; }
      return 0;
    }
    case AWT_Scrollbar_getOrientation: return comp_of(o)->orientation;
    case AWT_Scrollbar_getValue: return comp_of(o)->scrollValue;
    case AWT_Scrollbar_setValue: {
      awt_comp *c=comp_of(o); int32_t old=c->scrollValue, v=(int32_t)a0;
      if(v<c->scrollMin)v=c->scrollMin; if(v>c->scrollMax-c->scrollVisible)v=c->scrollMax-c->scrollVisible;
      if(v<0&&c->scrollMin>=0)v=0; c->scrollValue=v;
      if(old!=v) fire_adjust_event(o,5,v);
      return 0;
    }
    case AWT_Scrollbar_getMinimum: return comp_of(o)->scrollMin;
    case AWT_Scrollbar_setMinimum: comp_of(o)->scrollMin=(int32_t)a0; return 0;
    case AWT_Scrollbar_getMaximum: return comp_of(o)->scrollMax;
    case AWT_Scrollbar_setMaximum: comp_of(o)->scrollMax=(int32_t)a0; return 0;
    case AWT_Scrollbar_getVisibleAmount: return comp_of(o)->scrollVisible;
    case AWT_Scrollbar_setVisibleAmount: comp_of(o)->scrollVisible=(int32_t)a0; return 0;
    case AWT_Scrollbar_getUnitIncrement: return comp_of(o)->unitInc;
    case AWT_Scrollbar_setUnitIncrement: comp_of(o)->unitInc=(int32_t)a0; return 0;
    case AWT_Scrollbar_getBlockIncrement: return comp_of(o)->blockInc;
    case AWT_Scrollbar_setBlockIncrement: comp_of(o)->blockInc=(int32_t)a0; return 0;
    case AWT_Scrollbar_addAdjustmentListener:
    case AWT_Scrollbar_removeAdjustmentListener:
    case AWT_Scrollbar_getAdjustmentListeners: {
      if(op==AWT_Scrollbar_getAdjustmentListeners) return comp_get_listeners(o,"java/awt/event/AdjustmentListener","[Ljava/awt/event/AdjustmentListener;");
      if(op==AWT_Scrollbar_addAdjustmentListener) comp_add_listener(o,"java/awt/event/AdjustmentListener",a0);
      else comp_remove_listener(o,"java/awt/event/AdjustmentListener",a0);
      return 0;
    }
    case AWT_Scrollbar_lineUp: case AWT_Scrollbar_lineDown:
    case AWT_Scrollbar_pageUp: case AWT_Scrollbar_pageDown: {
      awt_comp *c=comp_of(o); int32_t delta = op==AWT_Scrollbar_lineUp?-c->unitInc:op==AWT_Scrollbar_lineDown?c->unitInc:op==AWT_Scrollbar_pageUp?-c->blockInc:c->blockInc;
      int32_t v=c->scrollValue+delta; if(v<c->scrollMin)v=c->scrollMin; if(v>c->scrollMax-c->scrollVisible)v=c->scrollMax-c->scrollVisible; c->scrollValue=v;
      return 0;
    }
    case AWT_ScrollPane_init_init:
    case AWT_ScrollPane_init_init_2:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,1,0); return 0;
    /* ---------------- Menus */
    case AWT_MenuComponent_init_init: comp_init(o,0,0); return 0;
    case AWT_MenuComponent_getName: return comp_of(o)->name;
    case AWT_MenuComponent_setName: comp_of(o)->name=a0; return 0;
    case AWT_MenuComponent_getParent: return comp_of(o)->parent;
    case AWT_MenuItem_init_init:
    case AWT_MenuItem_init_init_2:
    case AWT_MenuItem_init_init_3:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0);
      comp_of(o)->text=op==AWT_MenuItem_init_init?S(""):a0;
      comp_of(o)->enabled=1;
      if(op==AWT_MenuItem_init_init_3) comp_of(o)->shortcut=a1;
      return 0;
    case AWT_MenuItem_getLabel: return comp_of(o)->text;
    case AWT_MenuItem_setLabel: comp_of(o)->text=a0; return 0;
    case AWT_MenuItem_getActionCommand: { awt_comp *c=comp_of(o); return c->actionCommand?c->actionCommand:(c->text?c->text:S("")); }
    case AWT_MenuItem_setActionCommand: comp_of(o)->actionCommand=a0; return 0;
    case AWT_MenuItem_isEnabled: return comp_of(o)->enabled;
    case AWT_MenuItem_setEnabled: comp_of(o)->enabled=(int32_t)a0; return 0;
    case AWT_Menu_init_init:
    case AWT_Menu_init_init_2:
    case AWT_Menu_init_init_3:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,1,0);
      comp_of(o)->text=op==AWT_Menu_init_init?S(""):a0;
      return 0;
    case AWT_Menu_add:
    case AWT_Menu_add_2: {
      awt_comp *c=comp_of(o); if(!c->components)c->components=new_list();
      int64_t item = a0;
      if(op==AWT_Menu_add_2){ item=new_obj("java/awt/MenuItem"); awt_comp *ic=comp_of(item); ic->text=a0; ic->enabled=1; }
      comp_of(item)->parent=o; jc_list_add(c->components,item); return item;
    }
    case AWT_Menu_addSeparator: {
      awt_comp *c=comp_of(o); if(!c->components)c->components=new_list();
      int64_t item=new_obj("java/awt/MenuItem"); comp_of(item)->text=S("-"); jc_list_add(c->components,item); return 0;
    }
    case AWT_Menu_getItemCount: { awt_comp *c=comp_of(o); return c->components?jc_list_size(c->components):0; }
    case AWT_Menu_getItem: {
      awt_comp *c=comp_of(o); int32_t i=(int32_t)a0;
      if(!c->components||i<0||i>=jc_list_size(c->components)){throw_cls("java/lang/ArrayIndexOutOfBoundsException","Index out of bounds");return 0;}
      return jc_list_get(c->components,i);
    }
    case AWT_Menu_remove:
    case AWT_Menu_remove_2: {
      awt_comp *c=comp_of(o); if(!c->components)return 0;
      int32_t idx=-1;
      if(op==AWT_Menu_remove) idx=(int32_t)a0;
      else for(int32_t i=0;i<jc_list_size(c->components);i++) if(jc_list_get(c->components,i)==a0){idx=i;break;}
      if(idx>=0&&idx<jc_list_size(c->components)) jc_list_remove_at(c->components,idx);
      return 0;
    }
    case AWT_Menu_removeAll: { awt_comp *c=comp_of(o); if(c->components)jc_list_clear(c->components); return 0; }
    case AWT_CheckboxMenuItem_init_init:
    case AWT_CheckboxMenuItem_init_init_2:
    case AWT_CheckboxMenuItem_init_init_3:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,0,0); comp_of(o)->enabled=1;
      comp_of(o)->text=op==AWT_CheckboxMenuItem_init_init?S(""):a0;
      if(op==AWT_CheckboxMenuItem_init_init_3) comp_of(o)->state=(int32_t)a1;
      return 0;
    case AWT_CheckboxMenuItem_getState: return comp_of(o)->state;
    case AWT_CheckboxMenuItem_setState: comp_of(o)->state=(int32_t)a0; return 0;
    case AWT_MenuBar_init_init:
      if(is_headless()){throw_headless();return 0;}
      comp_init(o,1,0); return 0;
    case AWT_MenuBar_add:
    case AWT_MenuBar_add_2: {
      awt_comp *c=comp_of(o); if(!c->components)c->components=new_list();
      int64_t item=a0;
      if(op==AWT_MenuBar_add_2){ item=new_obj("java/awt/Menu"); awt_comp *mc=comp_of(item); mc->text=a0; mc->components=new_list(); }
      comp_of(item)->parent=o; jc_list_add(c->components,item); return item;
    }
    case AWT_MenuBar_remove:
    case AWT_MenuBar_remove_2: {
      awt_comp *c=comp_of(o); if(!c->components)return 0;
      int32_t idx=-1;
      if(op==AWT_MenuBar_remove) idx=(int32_t)a0;
      else for(int32_t i=0;i<jc_list_size(c->components);i++) if(jc_list_get(c->components,i)==a0){idx=i;break;}
      if(idx>=0&&idx<jc_list_size(c->components)) jc_list_remove_at(c->components,idx);
      return 0;
    }
    case AWT_MenuBar_getMenuCount: { awt_comp *c=comp_of(o); return c->components?jc_list_size(c->components):0; }
    case AWT_MenuBar_getMenu: {
      awt_comp *c=comp_of(o); int32_t i=(int32_t)a0;
      if(!c->components||i<0||i>=jc_list_size(c->components))return 0;
      return jc_list_get(c->components,i);
    }
    case AWT_MenuBar_setHelpMenu: comp_of(o)->selected=a0; return 0;
    case AWT_MenuBar_getHelpMenu: return comp_of(o)->selected;
    case AWT_MenuShortcut_init_init:
    case AWT_MenuShortcut_init_init_2: {
      awt_comp *c=comp_of(o); c->orientation=(int32_t)a0; c->state=op==AWT_MenuShortcut_init_init_2?(int32_t)a1:0; return 0;
    }
    case AWT_MenuShortcut_getKeyCode: return comp_of(o)->orientation;
    case AWT_MenuShortcut_usesShiftModifier: return comp_of(o)->state;
    case AWT_MenuShortcut_equals: {
      if(!a0)return 0;
      return comp_of(o)->orientation==comp_of(a0)->orientation && comp_of(o)->state==comp_of(a0)->state;
    }
    case AWT_MenuShortcut_hashCode: return comp_of(o)->orientation*31+comp_of(o)->state;
    case AWT_MenuShortcut_toString: {
      char b[64]; snprintf(b,sizeof b,"MenuShortcut[%d]",comp_of(o)->orientation); return S(b);
    }
    /* ---------------- Layouts */
    case AWT_FlowLayout_init_init:
    case AWT_FlowLayout_init_init_2:
    case AWT_FlowLayout_init_init_3: {
      awt_layout *l=layout_of(o);
      l->a=op==AWT_FlowLayout_init_init?1:(int32_t)a0;
      l->c=op==AWT_FlowLayout_init_init_3?(int32_t)a1:5;
      l->d=op==AWT_FlowLayout_init_init_3?(int32_t)a2:5;
      return 0;
    }
    case AWT_FlowLayout_getAlignment: return layout_of(o)->a;
    case AWT_FlowLayout_setAlignment: layout_of(o)->a=(int32_t)a0; return 0;
    case AWT_FlowLayout_getHgap: return layout_of(o)->c;
    case AWT_FlowLayout_getVgap: return layout_of(o)->d;
    case AWT_FlowLayout_setHgap: layout_of(o)->c=(int32_t)a0; return 0;
    case AWT_FlowLayout_setVgap: layout_of(o)->d=(int32_t)a0; return 0;
    case AWT_FlowLayout_addLayoutComponent:
    case AWT_FlowLayout_removeLayoutComponent: return 0;
    case AWT_FlowLayout_preferredLayoutSize:
    case AWT_FlowLayout_minimumLayoutSize:
      return layout_preferred(o,a0,op==AWT_FlowLayout_minimumLayoutSize);
    case AWT_FlowLayout_layoutContainer: layout_apply(o,a0); return 0;
    case AWT_FlowLayout_toString: {
      awt_layout *l=layout_of(o); char b[128];
      snprintf(b,sizeof b,"java.awt.FlowLayout[hgap=%d,vgap=%d,align=%d]",l->c,l->d,l->a); return S(b);
    }
    case AWT_BorderLayout_init_init:
    case AWT_BorderLayout_init_init_2: {
      awt_layout *l=layout_of(o); l->map=new_map();
      l->c=op==AWT_BorderLayout_init_init_2?(int32_t)a0:0;
      l->d=op==AWT_BorderLayout_init_init_2?(int32_t)a1:0;
      return 0;
    }
    case AWT_BorderLayout_getHgap: return layout_of(o)->c;
    case AWT_BorderLayout_getVgap: return layout_of(o)->d;
    case AWT_BorderLayout_setHgap: layout_of(o)->c=(int32_t)a0; return 0;
    case AWT_BorderLayout_setVgap: layout_of(o)->d=(int32_t)a0; return 0;
    case AWT_BorderLayout_addLayoutComponent:
    case AWT_BorderLayout_addLayoutComponent_2: {
      awt_layout *l=layout_of(o); if(!l->map)l->map=new_map();
      int64_t key = op==AWT_BorderLayout_addLayoutComponent ? a1 : a0;
      int64_t child = op==AWT_BorderLayout_addLayoutComponent ? a0 : a1;
      if(key) jc_map_put(l->map,key,child);
      return 0;
    }
    case AWT_BorderLayout_removeLayoutComponent: {
      awt_layout *l=layout_of(o); if(!l->map)return 0;
      jc_map *m=(jc_map*)(intptr_t)l->map;
      for(int32_t i=0;i<m->size;i++) if(m->vals[i]==a0){ jc_map_remove(l->map,m->keys[i]); break; }
      return 0;
    }
    case AWT_BorderLayout_getLayoutComponent: {
      awt_layout *l=layout_of(o); return l->map?jc_map_get(l->map,a0):0;
    }
    case AWT_BorderLayout_preferredLayoutSize:
    case AWT_BorderLayout_minimumLayoutSize:
    case AWT_BorderLayout_maximumLayoutSize:
      return layout_preferred(o,a0,op==AWT_BorderLayout_minimumLayoutSize);
    case AWT_BorderLayout_layoutContainer: layout_apply(o,a0); return 0;
    case AWT_BorderLayout_getLayoutAlignmentX:
    case AWT_BorderLayout_getLayoutAlignmentY: return f_bits(0.5f);
    case AWT_BorderLayout_invalidateLayout: return 0;
    case AWT_BorderLayout_toString: {
      awt_layout *l=layout_of(o); char b[128];
      snprintf(b,sizeof b,"java.awt.BorderLayout[hgap=%d,vgap=%d]",l->c,l->d); return S(b);
    }
    case AWT_GridLayout_init_init:
    case AWT_GridLayout_init_init_2:
    case AWT_GridLayout_init_init_3: {
      awt_layout *l=layout_of(o);
      l->a=(int32_t)a0; l->b=(int32_t)a1;
      l->c=op==AWT_GridLayout_init_init_3?(int32_t)a2:0;
      l->d=op==AWT_GridLayout_init_init_3?(int32_t)a3:0;
      return 0;
    }
    case AWT_GridLayout_getRows: return layout_of(o)->a;
    case AWT_GridLayout_setRows: layout_of(o)->a=(int32_t)a0; return 0;
    case AWT_GridLayout_getColumns: return layout_of(o)->b;
    case AWT_GridLayout_setColumns: layout_of(o)->b=(int32_t)a0; return 0;
    case AWT_GridLayout_getHgap: return layout_of(o)->c;
    case AWT_GridLayout_setHgap: layout_of(o)->c=(int32_t)a0; return 0;
    case AWT_GridLayout_getVgap: return layout_of(o)->d;
    case AWT_GridLayout_setVgap: layout_of(o)->d=(int32_t)a0; return 0;
    case AWT_GridLayout_addLayoutComponent:
    case AWT_GridLayout_removeLayoutComponent: return 0;
    case AWT_GridLayout_preferredLayoutSize:
    case AWT_GridLayout_minimumLayoutSize:
      return layout_preferred(o,a0,op==AWT_GridLayout_minimumLayoutSize);
    case AWT_GridLayout_layoutContainer: layout_apply(o,a0); return 0;
    case AWT_GridLayout_toString: {
      awt_layout *l=layout_of(o); char b[128];
      snprintf(b,sizeof b,"java.awt.GridLayout[rows=%d,cols=%d,hgap=%d,vgap=%d]",l->a,l->b,l->c,l->d); return S(b);
    }
    case AWT_CardLayout_init_init:
    case AWT_CardLayout_init_init_2: {
      awt_layout *l=layout_of(o); l->map=new_map();
      l->c=op==AWT_CardLayout_init_init_2?(int32_t)a0:0;
      l->d=op==AWT_CardLayout_init_init_2?(int32_t)a1:0;
      return 0;
    }
    case AWT_CardLayout_addLayoutComponent:
    case AWT_CardLayout_addLayoutComponent_2: {
      awt_layout *l=layout_of(o); if(!l->map)l->map=new_map();
      int64_t name = op==AWT_CardLayout_addLayoutComponent ? a1 : a0;
      int64_t comp = op==AWT_CardLayout_addLayoutComponent ? a0 : a1;
      if(name) jc_map_put(l->map,name,comp);
      if(!l->target) l->target=comp;
      return 0;
    }
    case AWT_CardLayout_removeLayoutComponent: {
      awt_layout *l=layout_of(o); if(!l->map)return 0;
      jc_map *m=(jc_map*)(intptr_t)l->map;
      for(int32_t i=0;i<m->size;i++) if(m->vals[i]==a0){ jc_map_remove(l->map,m->keys[i]); break; }
      if(l->target==a0) l->target=0;
      return 0;
    }
    case AWT_CardLayout_first:
    case AWT_CardLayout_next:
    case AWT_CardLayout_previous:
    case AWT_CardLayout_last:
    case AWT_CardLayout_show: {
      awt_layout *l=layout_of(o); awt_comp *c=comp_of(a0);
      if(!c->components)return 0;
      int32_t n=jc_list_size(c->components), cur=-1;
      for(int32_t i=0;i<n;i++) if(jc_list_get(c->components,i)==l->target){cur=i;break;}
      if(op==AWT_CardLayout_first) l->target=jc_list_get(c->components,0);
      else if(op==AWT_CardLayout_last) l->target=jc_list_get(c->components,n-1);
      else if(op==AWT_CardLayout_next) l->target=jc_list_get(c->components,(cur+1+n)%n);
      else if(op==AWT_CardLayout_previous) l->target=jc_list_get(c->components,(cur-1+n)%n);
      else if(op==AWT_CardLayout_show) {
        int64_t found = l->map ? jc_map_get(l->map,a1) : 0;
        if (!found) {
          char *want=U(a1);
          for(int32_t i=0;i<n;i++){ int64_t ch=jc_list_get(c->components,i); awt_comp *cc=comp_of(ch); if(cc->name && want && strcmp(U(cc->name),want)==0){found=ch;break;} }
        }
        if(found) l->target=found;
      }
      return 0;
    }
    case AWT_CardLayout_preferredLayoutSize:
    case AWT_CardLayout_minimumLayoutSize:
      return layout_preferred(o,a0,op==AWT_CardLayout_minimumLayoutSize);
    case AWT_CardLayout_layoutContainer: layout_apply(o,a0); return 0;
    case AWT_CardLayout_getHgap: return layout_of(o)->c;
    case AWT_CardLayout_getVgap: return layout_of(o)->d;
    case AWT_CardLayout_toString: {
      awt_layout *l=layout_of(o); char b[128];
      snprintf(b,sizeof b,"java.awt.CardLayout[hgap=%d,vgap=%d]",l->c,l->d); return S(b);
    }
    case AWT_BoxLayout_init_init: {
      awt_layout *l=layout_of(o); l->target=a0; l->a=(int32_t)a1; return 0;
    }
    case AWT_BoxLayout_addLayoutComponent:
    case AWT_BoxLayout_removeLayoutComponent: return 0;
    case AWT_BoxLayout_preferredLayoutSize:
    case AWT_BoxLayout_minimumLayoutSize:
    case AWT_BoxLayout_maximumLayoutSize:
      return layout_preferred(o,a0,op==AWT_BoxLayout_minimumLayoutSize);
    case AWT_BoxLayout_layoutContainer: layout_apply(o,a0); return 0;
    case AWT_BoxLayout_getLayoutAlignmentX:
    case AWT_BoxLayout_getLayoutAlignmentY: return f_bits(0.5f);
    case AWT_BoxLayout_invalidateLayout: return 0;
    /* ---------------- DataTransfer */
    case AWT_DataFlavor_init_init: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      memset(f,0,sizeof(*f)); return 0;
    }
    case AWT_DataFlavor_init_init_2:
    case AWT_DataFlavor_init_init_3:
    case AWT_DataFlavor_init_init_4: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      memset(f,0,sizeof(*f));
      char *m=a0?U(a0):(char*)"";
      char base[512], cls[256], norm[1024];
      mime_base_lower(m, base, sizeof base);
      int hascls = mime_param(m, "class", cls, sizeof cls);
      if (hascls && *cls) {
        const char *semi = strchr(m, ';');
        if (semi) snprintf(norm, sizeof norm, "%s%s", base, semi);
        else snprintf(norm, sizeof norm, "%s", base);
      } else if (strchr(base, '/')) {
        const char *semi = strchr(m, ';');
        snprintf(norm, sizeof norm, "%s; class=java.io.InputStream%s", base, semi ? semi : "");
      } else {
        snprintf(norm, sizeof norm, "%s", base);
      }
      f->mime = S(norm);
      if (op == AWT_DataFlavor_init_init_3 || op == AWT_DataFlavor_init_init_4) f->human = a1;
      else f->human = S(base);
      int64_t rep = hascls && *cls ? flavor_class_for_name(cls) : 0;
      if (!rep) rep = (int64_t)(intptr_t)jc_class_for_name("java/io/InputStream");
      f->repCls = rep;
      return 0;
    }
    case AWT_DataFlavor_init_init_5: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      memset(f,0,sizeof(*f));
      f->repCls=a0; f->human=a1;
      const char *cn = a0 ? ((jc_class*)(intptr_t)a0)->name : "java/lang/Object";
      char mime[512]; int k=0;
      const char *prefix="application/x-java-serialized-object; class=";
      while(*prefix&&k<500) mime[k++]=*prefix++;
      for(const char *q=cn;*q&&k<510;q++) mime[k++]=(*q=='/')?'.':*q;
      mime[k]=0; f->mime=S(mime); return 0;
    }
    case AWT_DataFlavor_getMimeType: { awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)); return f->mime; }
    case AWT_DataFlavor_getHumanPresentableName: { awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)); return f->human; }
    case AWT_DataFlavor_setHumanPresentableName: { awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)); f->human=a0; return 0; }
    case AWT_DataFlavor_getRepresentationClass: { awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)); return f->repCls; }
    case AWT_DataFlavor_getPrimaryType:
    case AWT_DataFlavor_getSubType: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)); char *m=U(f->mime?f->mime:S(""));
      char *semi=strchr(m,';'); if(semi)*semi=0;
      for(char *q=m;*q;q++) *q=(char)tolower((unsigned char)*q);
      if(op==AWT_DataFlavor_getPrimaryType){ char *slash=strchr(m,'/'); if(slash)*slash=0; return S(m); }
      char *slash=strchr(m,'/'); return S(slash?slash+1:"");
    }
    case AWT_DataFlavor_getParameter: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      char *key=U(a0); char *m=U(f->mime?f->mime:S(""));
      char out[512];
      if(mime_param(m,key,out,sizeof out)) return S(out);
      return 0;
    }
    case AWT_DataFlavor_equals: {
      if(!a0)return 0;
      if(!is_flavor_obj(a0))return 0;
      if(o==a0)return 1;
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)), *g=(awt_flavor*)state8(a0,sizeof(*g));
      char *m1=U(f->mime?f->mime:S("")), *m2=U(g->mime?g->mime:S(""));
      return strcasecmp(m1,m2)==0 && f->repCls==g->repCls;
    }
    case AWT_DataFlavor_equals_2: {
      if(!a0)return 0;
      if(!is_flavor_obj(a0))return 0;
      if(o==a0)return 1;
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)), *g=(awt_flavor*)state8(a0,sizeof(*g));
      char *m1=U(f->mime?f->mime:S("")), *m2=U(g->mime?g->mime:S(""));
      return strcasecmp(m1,m2)==0 && f->repCls==g->repCls;
    }
    case AWT_DataFlavor_equals_3: {
      if(!a0)return 0;
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      return mime_base_equal_ci(U(f->mime?f->mime:S("")), U(a0));
    }
    case AWT_DataFlavor_hashCode: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      uint32_t h = ci_hash(U(f->mime?f->mime:S(""))) ^ (ci_hash(class_name_slash(f->repCls)) * 31u);
      return (int32_t)h;
    }
    case AWT_DataFlavor_match: {
      if(!a0)return 0;
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f)), *g=(awt_flavor*)state8(a0,sizeof(*g));
      char *m1=U(f->mime?f->mime:S("")), *m2=U(g->mime?g->mime:S(""));
      return mime_equal_ci(m1,m2);
    }
    case AWT_DataFlavor_isMimeTypeEqual:
    case AWT_DataFlavor_isMimeTypeEqual_2: {
      if(op==AWT_DataFlavor_isMimeTypeEqual_2){ if(!a0)return 0; awt_flavor *g=(awt_flavor*)state8(a0,sizeof(*g)); a0=g->mime; }
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      if(!a0)return 0;
      return mime_base_equal_ci(U(f->mime?f->mime:S("")), U(a0));
    }
    case AWT_DataFlavor_isMimeTypeSerializedObject:
    case AWT_DataFlavor_isFlavorSerializedObjectType: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      char *m=U(f->mime?f->mime:S(""));
      return strncasecmp(m,"application/x-java-serialized-object",37)==0;
    }
    case AWT_DataFlavor_isFlavorRemoteObjectType: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      char *m=U(f->mime?f->mime:S(""));
      return strncasecmp(m,"application/x-java-remote-object",31)==0;
    }
    case AWT_DataFlavor_getDefaultRepresentationClass:
      return (int64_t)(intptr_t)jc_class_for_name("java/io/InputStream");
    case AWT_DataFlavor_getDefaultRepresentationClassAsString:
      return S("java.io.InputStream");
    case AWT_DataFlavor_clone: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      int64_t n=new_obj("java/awt/datatransfer/DataFlavor");
      awt_flavor *g=(awt_flavor*)state8(n,sizeof(*g));
      *g=*f; return n;
    }
    case AWT_DataFlavor_getTextPlainUnicodeFlavor:
    case AWT_DataFlavor_getTextPlainUnicodeFlavor_s:
      return mk_flavor("text/plain; class=java.io.InputStream; charset=unicode","Plain Text","java/io/InputStream");
    case AWT_DataFlavor_selectBestTextFlavor: {
      int32_t n=arr_len(a0), best=-1, bestRank=-1;
      for(int32_t i=0;i<n;i++){
        int64_t fl=arr_get(a0,i);
        int32_t rank=flavor_text_rank(fl);
        if(rank>bestRank){bestRank=rank;best=i;}
      }
      return best>=0?arr_get(a0,best):0;
    }
    case AWT_DataFlavor_getReaderForText: {
      if(!a0){throw_cls("java/awt/datatransfer/UnsupportedFlavorException","Unsupported flavor");return 0;}
      if(contents_is_string_selection(a0)){int64_t *st=(int64_t*)state8(a0,16);return make_string_reader(st[0]);}
      int64_t flavors[2]={jc_awt_static_obj(14),jc_awt_static_obj(13)};
      for(int i=0;i<2;i++){
        int64_t fl=flavors[i];
        if(!transferable_supports(a0,fl)) continue;
        int64_t v=transferable_data(a0,fl);
        if(object_is_reader(v)) return v;
        if(object_is_string(v)) return make_string_reader(v);
      }
      int64_t arr=transferable_flavors(a0); int32_t n=arr_len(arr);
      int best=-1, rank=-1;
      for(int32_t i=0;i<n;i++){int32_t r2=flavor_text_rank(arr_get(arr,i)); if(r2>rank){rank=r2;best=i;}}
      if(best>=0){
        int64_t v=transferable_data(a0,arr_get(arr,best));
        if(object_is_reader(v)) return v;
        if(object_is_string(v)) return make_string_reader(v);
      }
      throw_cls("java/awt/datatransfer/UnsupportedFlavorException","Unsupported flavor");
      return 0;
    }
    case AWT_DataFlavor_isRepresentationClassReader:
    case AWT_DataFlavor_isRepresentationClassInputStream:
    case AWT_DataFlavor_isRepresentationClassCharBuffer:
    case AWT_DataFlavor_isRepresentationClassByteBuffer:
    case AWT_DataFlavor_isRepresentationClassSerializable:
    case AWT_DataFlavor_isRepresentationClassRemote: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      const char *cn=class_name_slash(f->repCls);
      if(op==AWT_DataFlavor_isRepresentationClassReader) return strcmp(cn,"java/io/Reader")==0;
      if(op==AWT_DataFlavor_isRepresentationClassInputStream) return strcmp(cn,"java/io/InputStream")==0;
      if(op==AWT_DataFlavor_isRepresentationClassCharBuffer) return strcmp(cn,"java/nio/CharBuffer")==0;
      if(op==AWT_DataFlavor_isRepresentationClassByteBuffer) return strcmp(cn,"java/nio/ByteBuffer")==0;
      if(op==AWT_DataFlavor_isRepresentationClassRemote) return 0;
      return 1;
    }
    case AWT_DataFlavor_isFlavorTextType: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      char *m=U(f->mime?f->mime:S(""));
      return strncasecmp(m,"text/",5)==0;
    }
    case AWT_DataFlavor_isFlavorJavaFileListType: {
      awt_flavor *f=(awt_flavor*)state8(o,sizeof(*f));
      char *m=U(f->mime?f->mime:S(""));
      return strncasecmp(m,"application/x-java-file-list",29)==0;
    }
    case AWT_DataFlavor_toString: return flavor_to_string(o);
    case AWT_Clipboard_init_init: {
      awt_clip *c=(awt_clip*)state8(o,sizeof(*c)); c->name=a0; c->contents=0; c->owner=0; c->listeners=0; return 0;
    }
    case AWT_Clipboard_getName: { awt_clip *c=(awt_clip*)state8(o,sizeof(*c)); return c->name; }
    case AWT_Clipboard_setContents: {
      awt_clip *c=(awt_clip*)state8(o,sizeof(*c));
      int64_t oldOwner=c->owner, oldContents=c->contents;
      c->contents=a0; c->owner=a1;
      if(oldOwner && (oldOwner!=a1 || oldContents!=a0)) {
        int64_t args[2]={o,oldContents};
        call_cb(oldOwner,"java/awt/datatransfer/ClipboardOwner","lostOwnership","(Ljava/awt/datatransfer/Clipboard;Ljava/awt/datatransfer/Transferable;)V",args,2,NULL);
      }
      clipboard_notify_flavors(o);
      return 0;
    }
    case AWT_Clipboard_getContents: { awt_clip *c=(awt_clip*)state8(o,sizeof(*c)); return c->contents; }
    case AWT_Clipboard_getData: {
      awt_clip *c=(awt_clip*)state8(o,sizeof(*c));
      if(!c->contents){ throw_cls("java/lang/IllegalStateException","cannot open system clipboard"); return 0; }
      return transferable_data(c->contents,a0);
    }
    case AWT_Clipboard_getAvailableDataFlavors: {
      awt_clip *c=(awt_clip*)state8(o,sizeof(*c));
      return transferable_flavors(c->contents);
    }
    case AWT_Clipboard_isDataFlavorAvailable: {
      awt_clip *c=(awt_clip*)state8(o,sizeof(*c));
      return transferable_supports(c->contents,a0);
    }
    case AWT_Clipboard_addFlavorListener: flavor_listeners_add(o,a0); return 0;
    case AWT_Clipboard_removeFlavorListener: flavor_listeners_remove(o,a0); return 0;
    case AWT_Clipboard_getFlavorListeners: {
      awt_clip *c=(awt_clip*)state8(o,sizeof(*c));
      return dnd_array_from_list(c->listeners,"[Ljava/awt/datatransfer/FlavorListener;");
    }
    case AWT_FlavorEvent_init: { jc_evt_init(o,a0); return 0; }
    case AWT_SystemFlavorMap_getDefaultFlavorMap: {
      static int64_t def = 0;
      if(!def) def=fmap_default();
      return def;
    }
    case AWT_SystemFlavorMap_getNativesForFlavor: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      char key[512]; flavor_mime_u(a0,key,sizeof key);
      return fmap_copy_list(fmap_list_get(fm->nf,key));
    }
    case AWT_SystemFlavorMap_getFlavorsForNative: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      char *k=U(a0); if(!k) k="";
      return fmap_copy_list(fmap_list_get(fm->fn,k));
    }
    case AWT_SystemFlavorMap_getNativesForFlavors: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      int64_t out=new_map();
      int32_t n=arr_len(a0);
      for(int32_t i=0;i<n;i++){
        int64_t fl=arr_get(a0,i); char key[512]; flavor_mime_u(fl,key,sizeof key);
        int64_t lst=fmap_list_get(fm->nf,key);
        jc_map_put(out,fl,(lst&&jc_list_size(lst)>0)?jc_list_get(lst,0):0);
      }
      return out;
    }
    case AWT_SystemFlavorMap_getFlavorsForNatives: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      int64_t out=new_map();
      int32_t n=arr_len(a0);
      for(int32_t i=0;i<n;i++){
        int64_t ns=arr_get(a0,i); char *key=ns?U(ns):(char*)"";
        int64_t lst=fmap_list_get(fm->fn,key);
        jc_map_put(out,ns,(lst&&jc_list_size(lst)>0)?jc_list_get(lst,0):0);
      }
      return out;
    }
    case AWT_SystemFlavorMap_addUnencodedNativeForFlavor: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      char key[512]; flavor_mime_u(a0,key,sizeof key);
      fmap_list_add_unique(fm->nf,key,a1);
      fmap_list_add_unique(fm->fn,a1?U(a1):"",a0);
      return 0;
    }
    case AWT_SystemFlavorMap_addFlavorForUnencodedNative: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      const char *key=a0?U(a0):"";
      fmap_list_add_unique(fm->fn,key,a1);
      char fkey[512]; flavor_mime_u(a1,fkey,sizeof fkey);
      fmap_list_add_unique(fm->nf,fkey,a0);
      return 0;
    }
    case AWT_SystemFlavorMap_setNativesForFlavor: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      char key[512]; flavor_mime_u(a0,key,sizeof key);
      int64_t lst=new_list(); int32_t n=arr_len(a1);
      for(int32_t i=0;i<n;i++){int64_t ns=arr_get(a1,i);jc_list_add(lst,ns);fmap_list_add_unique(fm->fn,ns?U(ns):"",a0);}
      fmap_list_put(fm->nf,key,lst);
      return 0;
    }
    case AWT_SystemFlavorMap_setFlavorsForNative: {
      fmap_seed(o); awt_fmap *fm=state8(o,sizeof(*fm));
      const char *key=a0?U(a0):"";
      int64_t lst=new_list(); int32_t n=arr_len(a1);
      for(int32_t i=0;i<n;i++){int64_t fl=arr_get(a1,i);jc_list_add(lst,fl);char fkey[512];flavor_mime_u(fl,fkey,sizeof fkey);fmap_list_add_unique(fm->nf,fkey,a0);}
      fmap_list_put(fm->fn,key,lst);
      return 0;
    }
    case AWT_SystemFlavorMap_encodeJavaMIMEType: {
      char *m=a0?U(a0):(char*)"";
      char out[1024]; snprintf(out,sizeof out,"JAVA_DATAFLAVOR:%s",m); return S(out);
    }
    case AWT_SystemFlavorMap_encodeDataFlavor: {
      if(!a0)return 0;
      awt_flavor *f=(awt_flavor*)state8(a0,sizeof(*f));
      char *m=f->mime?U(f->mime):(char*)"";
      char out[1024]; snprintf(out,sizeof out,"JAVA_DATAFLAVOR:%s",m); return S(out);
    }
    case AWT_SystemFlavorMap_isJavaMIMEType: {
      char *s=a0?U(a0):(char*)"";
      return strncmp(s,"JAVA_DATAFLAVOR:",16)==0;
    }
    case AWT_SystemFlavorMap_decodeJavaMIMEType: {
      char *s=a0?U(a0):(char*)"";
      if(strncmp(s,"JAVA_DATAFLAVOR:",16)!=0) return 0;
      return S(s+16);
    }
    case AWT_SystemFlavorMap_decodeDataFlavor: {
      char *s=a0?U(a0):(char*)"";
      if(strncmp(s,"JAVA_DATAFLAVOR:",16)!=0) return 0;
      return mk_flavor(s+16,NULL,NULL);
    }
    case AWT_StringSelection_init_init: { int64_t *st=(int64_t*)state8(o,16); st[0]=a0?a0:S(""); return 0; }
    case AWT_StringSelection_getTransferDataFlavors: {
      int64_t arr=new_array_ref("[Ljava/awt/datatransfer/DataFlavor;",2);
      arr_set(arr,0,jc_awt_static_obj(13));
      arr_set(arr,1,jc_awt_static_obj(14));
      return arr;
    }
    case AWT_StringSelection_isDataFlavorSupported: {
      if(!a0)return 0;
      awt_flavor *f=(awt_flavor*)state8(a0,sizeof(*f));
      char *m=U(f->mime?f->mime:S(""));
      if(strncasecmp(m,"text/plain",10)==0) return 1;
      if(strncasecmp(m,"application/x-java-serialized-object",37)==0) {
        const char *cn=f->repCls?((jc_class*)(intptr_t)f->repCls)->name:"";
        if(strcmp(cn,"java/lang/String")==0) return 1;
      }
      int64_t sf=jc_awt_static_obj(13);
      if(sf) { awt_flavor *g=(awt_flavor*)state8(sf,sizeof(*g)); return strcasecmp(m,U(g->mime))==0; }
      return 0;
    }
    case AWT_StringSelection_getTransferData:
      return stringsel_data(o,a0);
    case AWT_StringSelection_lostOwnership: return 0;
    case AWT_UnsupportedFlavorException_init_init: {
      jc_throwable_init(o,S("Unsupported flavor")); return 0;
    }
    /* ---------------- Drag and Drop */
    case AWT_InvalidDnDOperationException_init:
      jc_throwable_init(o,S("")); return 0;
    case AWT_InvalidDnDOperationException_init_2:
      jc_throwable_init(o,a0?a0:S("")); return 0;
    case AWT_DragSource_init: {
      if(is_headless()){throw_headless();return 0;}
      awt_dragsource *d=dragsource_of(o); d->flavorMap=fmap_default(); return 0;
    }
    case AWT_DragSource_getDefaultDragSource: {
      if(is_headless()){throw_headless();return 0;}
      static int64_t def=0;
      if(!def){ def=new_obj("java/awt/dnd/DragSource"); if(def){awt_dragsource *d=dragsource_of(def);d->flavorMap=fmap_default();} }
      return def;
    }
    case AWT_DragSource_isDragImageSupported: return 0;
    case AWT_DragSource_startDrag:
      dnd_start(o,a0,a1,a2,a3,a4,a5,0); return 0;
    case AWT_DragSource_startDrag_2:
      dnd_start(o,a0,a1,0,0,a2,a3,0); return 0;
    case AWT_DragSource_startDrag_3:
      dnd_start(o,a0,a1,a2,a3,a4,0,0); return 0;
    case AWT_DragSource_startDrag_4:
      dnd_start(o,a0,a1,0,0,a2,a3,a4); return 0;
    case AWT_DragSource_startDrag_5:
      dnd_start(o,a0,a1,a2,a3,a4,a5,a6); return 0;
    case AWT_DragSource_getFlavorMap: {
      awt_dragsource *d=dragsource_of(o); if(!d->flavorMap)d->flavorMap=fmap_default(); return d->flavorMap;
    }
    case AWT_DragSource_createDragGestureRecognizer:
    case AWT_DragSource_createDefaultDragGestureRecognizer: {
      if(is_headless()){throw_headless();return 0;}
      int64_t cls=0, comp=0; int32_t actions=0; int64_t listener=0;
      if(op==AWT_DragSource_createDragGestureRecognizer){
        cls=a0; comp=a1; actions=(int32_t)a2; listener=a3;
      } else {
        cls=(int64_t)(intptr_t)jc_class_for_name("java/awt/dnd/DragGestureRecognizer");
        comp=a0; actions=(int32_t)a1; listener=a2;
      }
      int64_t rec=new_obj("java/awt/dnd/DragGestureRecognizer");
      if(cls&&cls!=(int64_t)(intptr_t)jc_class_for_name("java/awt/dnd/DragGestureRecognizer")){
        const char *cn=class_name_slash(cls);
        if(cn&&*cn){ int64_t r2=new_obj(cn); if(r2)rec=r2; }
      }
      awt_recog *r=recog_of(rec);
      memset(r,0,sizeof(*r)); r->source=o; r->component=comp; r->listener=listener; r->actions=actions; r->events=new_list();
      dnd_list_add_unique(dnd_list(&g_dnd_recogs),rec);
      return rec;
    }
    case AWT_DragSource_addDragSourceListener: dnd_list_add_unique(dragsource_of(o)->listeners,a0); return 0;
    case AWT_DragSource_removeDragSourceListener: dnd_list_remove(dragsource_of(o)->listeners,a0); return 0;
    case AWT_DragSource_getDragSourceListeners:
      return dnd_array_from_list(dragsource_of(o)->listeners,"[Ljava/awt/dnd/DragSourceListener;");
    case AWT_DragSource_addDragSourceMotionListener: dnd_list_add_unique(dragsource_of(o)->motions,a0); return 0;
    case AWT_DragSource_removeDragSourceMotionListener: dnd_list_remove(dragsource_of(o)->motions,a0); return 0;
    case AWT_DragSource_getDragSourceMotionListeners:
      return dnd_array_from_list(dragsource_of(o)->motions,"[Ljava/awt/dnd/DragSourceMotionListener;");
    case AWT_DragSource_getDragThreshold: return 5;

    case AWT_DragGestureRecognizer_init:
    case AWT_DragGestureRecognizer_init_2:
    case AWT_DragGestureRecognizer_init_3:
    case AWT_DragGestureRecognizer_init_4: {
      awt_recog *r=recog_of(o); memset(r,0,sizeof(*r));
      r->events=new_list(); r->actions=3;
      if(op==AWT_DragGestureRecognizer_init){r->source=a0;r->component=a1;r->actions=(int32_t)a2;r->listener=a3;}
      else if(op==AWT_DragGestureRecognizer_init_2){r->source=a0;r->component=a1;r->actions=(int32_t)a2;}
      else if(op==AWT_DragGestureRecognizer_init_3){r->source=a0;r->component=a1;}
      else {r->source=a0;}
      dnd_list_add_unique(dnd_list(&g_dnd_recogs),o);
      return 0;
    }
    case AWT_DragGestureRecognizer_registerListeners:
    case AWT_DragGestureRecognizer_unregisterListeners: return 0;
    case AWT_DragGestureRecognizer_getDragSource: return recog_of(o)->source;
    case AWT_DragGestureRecognizer_getComponent: return recog_of(o)->component;
    case AWT_DragGestureRecognizer_setComponent: recog_of(o)->component=a0; return 0;
    case AWT_DragGestureRecognizer_getSourceActions: return recog_of(o)->actions;
    case AWT_DragGestureRecognizer_setSourceActions: recog_of(o)->actions=(int32_t)a0; return 0;
    case AWT_DragGestureRecognizer_getTriggerEvent: {
      awt_recog *r=recog_of(o);
      if(r->trigger)return r->trigger;
      if(r->events&&jc_list_size(r->events)>0)return jc_list_get(r->events,jc_list_size(r->events)-1);
      return 0;
    }
    case AWT_DragGestureRecognizer_resetRecognizer: {
      awt_recog *r=recog_of(o); r->events=new_list(); r->trigger=0; r->triggered=0; return 0;
    }
    case AWT_DragGestureRecognizer_addDragGestureListener: {
      awt_recog *r=recog_of(o);
      if(r->listener && r->listener!=a0){throw_cls("java/util/TooManyListenersException","Too many listeners");return 0;}
      r->listener=a0; return 0;
    }
    case AWT_DragGestureRecognizer_removeDragGestureListener:
      if(recog_of(o)->listener==a0)recog_of(o)->listener=0; return 0;
    case AWT_DragGestureRecognizer_fireDragGestureRecognized: {
      awt_recog *r=recog_of(o);
      dnd_fire_gesture(o,(int32_t)a0,a1,r->events?r->events:new_list()); return 0;
    }
    case AWT_DragGestureRecognizer_appendEvent: {
      awt_recog *r=recog_of(o); if(!r->events)r->events=new_list();
      jc_list_add(r->events,a0); r->trigger=a0; return 0;
    }

    case AWT_DragGestureEvent_init: {
      awt_gesture_event *g=gesture_of(o); memset(g,0,sizeof(*g));
      g->recognizer=a0; g->action=(int32_t)a1; g->origin=a2?a2:new_point(0,0); g->events=a3?a3:new_list();
      jc_evt_init(o,a0); return 0;
    }
    case AWT_DragGestureEvent_getSourceAsDragGestureRecognizer: return gesture_of(o)->recognizer;
    case AWT_DragGestureEvent_getComponent: return dnd_gesture_component(o);
    case AWT_DragGestureEvent_getDragSource: return dnd_gesture_source(o);
    case AWT_DragGestureEvent_getDragOrigin: return gesture_of(o)->origin;
    case AWT_DragGestureEvent_iterator: {
      awt_gesture_event *g=gesture_of(o); return jc_list_iterator(g->events?g->events:new_list());
    }
    case AWT_DragGestureEvent_toArray:
    case AWT_DragGestureEvent_toArray_2: {
      awt_gesture_event *g=gesture_of(o); int64_t l=g->events?g->events:new_list();
      int32_t n=jc_list_size(l); int64_t arr=0;
      if(op==AWT_DragGestureEvent_toArray_2 && a0 && arr_len(a0)>=n) arr=a0;
      else arr=new_array_ref("[Ljava/lang/Object;",n);
      for(int32_t i=0;i<n;i++) arr_set(arr,i,jc_list_get(l,i));
      return arr;
    }
    case AWT_DragGestureEvent_getDragAction: return gesture_of(o)->action;
    case AWT_DragGestureEvent_getTriggerEvent: {
      awt_gesture_event *g=gesture_of(o); int64_t r=dnd_gesture_source(o); (void)r;
      if(g->recognizer){ awt_recog *rg=recog_of(g->recognizer); if(rg->trigger)return rg->trigger; }
      if(g->events&&jc_list_size(g->events)>0)return jc_list_get(g->events,jc_list_size(g->events)-1);
      return 0;
    }
    case AWT_DragGestureEvent_startDrag:
      dnd_start(dnd_gesture_source(o),o,a0,0,0,a1,0,0); return 0;
    case AWT_DragGestureEvent_startDrag_2:
      dnd_start(dnd_gesture_source(o),o,a0,0,0,a1,a2,0); return 0;
    case AWT_DragGestureEvent_startDrag_3:
      dnd_start(dnd_gesture_source(o),o,a0,a1,a2,a3,a4,0); return 0;

    case AWT_DragSourceContext_init: {
      awt_drag_ctx *c=dragctx_of(o); memset(c,0,sizeof(*c));
      c->source=dnd_gesture_source(a0); c->trigger=a0; c->cursor=a1; c->image=a2;
      c->offset=a3; c->transferable=a4; c->listener=a5;
      awt_gesture_event *g=a0?gesture_of(a0):NULL;
      c->sourceActions=(g&&g->action)?g->action:1;
      return 0;
    }
    case AWT_DragSourceContext_getDragSource: {
      awt_drag_ctx *c=dragctx_of(o); return c->source?c->source:dnd_gesture_source(c->trigger);
    }
    case AWT_DragSourceContext_getComponent: return dnd_gesture_component(dragctx_of(o)->trigger);
    case AWT_DragSourceContext_getTrigger: return dragctx_of(o)->trigger;
    case AWT_DragSourceContext_getSourceActions: return dragctx_of(o)->sourceActions;
    case AWT_DragSourceContext_setCursor: dragctx_of(o)->cursor=a0; return 0;
    case AWT_DragSourceContext_getCursor: return dragctx_of(o)->cursor;
    case AWT_DragSourceContext_addDragSourceListener: {
      awt_drag_ctx *c=dragctx_of(o);
      if(c->listener&&c->listener!=a0){throw_cls("java/util/TooManyListenersException","Too many listeners");return 0;}
      c->listener=a0; return 0;
    }
    case AWT_DragSourceContext_removeDragSourceListener:
      if(dragctx_of(o)->listener==a0)dragctx_of(o)->listener=0; return 0;
    case AWT_DragSourceContext_transferablesFlavorsChanged: return 0;
    case AWT_DragSourceContext_dragEnter:
      dragctx_dispatch(o,"dragEnter","(Ljava/awt/dnd/DragSourceDragEvent;)V",a0); return 0;
    case AWT_DragSourceContext_dragOver:
      dragctx_dispatch(o,"dragOver","(Ljava/awt/dnd/DragSourceDragEvent;)V",a0); return 0;
    case AWT_DragSourceContext_dragExit:
      dragctx_dispatch(o,"dragExit","(Ljava/awt/dnd/DragSourceEvent;)V",a0); return 0;
    case AWT_DragSourceContext_dropActionChanged:
      dragctx_dispatch(o,"dropActionChanged","(Ljava/awt/dnd/DragSourceDragEvent;)V",a0); return 0;
    case AWT_DragSourceContext_dragDropEnd:
      dragctx_dispatch(o,"dragDropEnd","(Ljava/awt/dnd/DragSourceDropEvent;)V",a0); return 0;
    case AWT_DragSourceContext_dragMouseMoved:
      dragctx_dispatch_motion(o,a0); return 0;
    case AWT_DragSourceContext_getTransferable: return dragctx_of(o)->transferable;
    case AWT_DragSourceContext_updateCurrentCursor: return 0;

    case AWT_DragSourceEvent_init: {
      awt_drag_event *e=dragevt_of(o); memset(e,0,sizeof(*e));
      e->context=a0; jc_evt_init(o,a0); return 0;
    }
    case AWT_DragSourceEvent_init_2: {
      awt_drag_event *e=dragevt_of(o); memset(e,0,sizeof(*e));
      e->context=a0; e->location=new_point((int32_t)a1,(int32_t)a2); jc_evt_init(o,a0); return 0;
    }
    case AWT_DragSourceDragEvent_init:
    case AWT_DragSourceDragEvent_init_2: {
      awt_drag_event *e=dragevt_of(o); memset(e,0,sizeof(*e));
      e->context=a0; e->dropAction=(int32_t)a1; e->targetActions=(int32_t)a2;
      e->gestureModifiers=(int32_t)a3; e->userAction=(int32_t)a1;
      if(op==AWT_DragSourceDragEvent_init_2) e->location=new_point((int32_t)a4,(int32_t)a5);
      jc_evt_init(o,a0); return 0;
    }
    case AWT_DragSourceEvent_getDragSourceContext: return dragevt_of(o)->context;
    case AWT_DragSourceEvent_getLocation: return dragevt_of(o)->location;
    case AWT_DragSourceEvent_getX: { awt_drag_event *e=dragevt_of(o); return e->location?point_x(e->location):0; }
    case AWT_DragSourceEvent_getY: { awt_drag_event *e=dragevt_of(o); return e->location?point_y(e->location):0; }
    case AWT_DragSourceDragEvent_getTargetActions: return dragevt_of(o)->targetActions;
    case AWT_DragSourceDragEvent_getGestureModifiers: return dragevt_of(o)->gestureModifiers;
    case AWT_DragSourceDragEvent_getGestureModifiersEx: return dragevt_of(o)->gestureModifiers;
    case AWT_DragSourceDragEvent_getUserAction: return dragevt_of(o)->userAction;
    case AWT_DragSourceDragEvent_getDropAction: return dragevt_of(o)->dropAction;
    case AWT_DragSourceDropEvent_init:
    case AWT_DragSourceDropEvent_init_2:
    case AWT_DragSourceDropEvent_init_3: {
      awt_drag_event *e=dragevt_of(o); memset(e,0,sizeof(*e));
      e->context=a0; e->success=1;
      if(op==AWT_DragSourceDropEvent_init){
        e->dropAction=(int32_t)a1; e->success=(int32_t)a2;
      } else if(op==AWT_DragSourceDropEvent_init_2){
        e->dropAction=(int32_t)a1; e->success=(int32_t)a2; e->location=new_point((int32_t)a3,(int32_t)a4);
      }
      jc_evt_init(o,a0); return 0;
    }
    case AWT_DragSourceDropEvent_getDropSuccess: return dragevt_of(o)->success;
    case AWT_DragSourceDropEvent_getDropAction: return dragevt_of(o)->dropAction;

    case AWT_DropTarget_init:
    case AWT_DropTarget_init_2:
    case AWT_DropTarget_init_3:
    case AWT_DropTarget_init_4:
    case AWT_DropTarget_init_5: {
      if(is_headless()){throw_headless();return 0;}
      if(op==AWT_DropTarget_init) dnd_dt_init(o,a0,(int32_t)a1,a2,(int32_t)a3,a4);
      else if(op==AWT_DropTarget_init_2) dnd_dt_init(o,a0,(int32_t)a1,a2,(int32_t)a3,0);
      else if(op==AWT_DropTarget_init_3) dnd_dt_init(o,0,0,0,0,0);
      else if(op==AWT_DropTarget_init_4) dnd_dt_init(o,a0,3,a1,1,0);
      else dnd_dt_init(o,a0,(int32_t)a1,a2,1,0);
      return 0;
    }
    case AWT_DropTarget_setComponent: {
      if(a0) dnd_bind_target(o,a0);
      else {
        awt_drop_target *dt=droptarget_of(o);
        if(dt->component){awt_comp *oc=comp_of(dt->component);if(oc->dropTarget==o)oc->dropTarget=0;}
        dt->component=0;
      }
      return 0;
    }
    case AWT_DropTarget_getComponent: return droptarget_of(o)->component;
    case AWT_DropTarget_setDefaultActions: droptarget_of(o)->defaultActions=(int32_t)a0; return 0;
    case AWT_DropTarget_getDefaultActions: return droptarget_of(o)->defaultActions;
    case AWT_DropTarget_setActive: dnd_target_set_active(o,a0?1:0); return 0;
    case AWT_DropTarget_isActive: return droptarget_of(o)->active;
    case AWT_DropTarget_addDropTargetListener: {
      awt_drop_target *dt=droptarget_of(o);
      if(dt->listener&&dt->listener!=a0){throw_cls("java/util/TooManyListenersException","Too many listeners");return 0;}
      dt->listener=a0; return 0;
    }
    case AWT_DropTarget_removeDropTargetListener:
      if(droptarget_of(o)->listener==a0)droptarget_of(o)->listener=0; return 0;
    case AWT_DropTarget_dragEnter:
      droptarget_dispatch(o,"dragEnter","(Ljava/awt/dnd/DropTargetDragEvent;)V",a0); return 0;
    case AWT_DropTarget_dragOver:
      droptarget_dispatch(o,"dragOver","(Ljava/awt/dnd/DropTargetDragEvent;)V",a0); return 0;
    case AWT_DropTarget_dropActionChanged:
      droptarget_dispatch(o,"dropActionChanged","(Ljava/awt/dnd/DropTargetDragEvent;)V",a0); return 0;
    case AWT_DropTarget_dragExit:
      droptarget_dispatch(o,"dragExit","(Ljava/awt/dnd/DropTargetEvent;)V",a0); return 0;
    case AWT_DropTarget_drop: {
      awt_drop_event *ev=a0?dropevt_of(a0):NULL;
      awt_drop_ctx *c=(ev&&ev->context)?dropctx_of(ev->context):NULL;
      int32_t started=0;
      if(c&&!c->inDrop){c->inDrop=1;started=1;}
      droptarget_dispatch(o,"drop","(Ljava/awt/dnd/DropTargetDropEvent;)V",a0);
      if(c&&started)c->inDrop=0;
      return 0;
    }
    case AWT_DropTarget_getFlavorMap: {
      awt_drop_target *dt=droptarget_of(o); if(!dt->flavorMap)dt->flavorMap=fmap_default(); return dt->flavorMap;
    }
    case AWT_DropTarget_setFlavorMap: droptarget_of(o)->flavorMap=a0; return 0;
    case AWT_DropTarget_addNotify: dnd_target_set_active(o,1); return 0;
    case AWT_DropTarget_removeNotify: dnd_target_set_active(o,0); return 0;
    case AWT_DropTarget_getDropTargetContext:
    case AWT_DropTarget_createDropTargetContext: return dnd_drop_context(o);

    case AWT_DropTargetContext_getDropTarget: return dropctx_of(o)->target;
    case AWT_DropTargetContext_getComponent: {
      int64_t t=dropctx_of(o)->target; return t?droptarget_of(t)->component:0;
    }
    case AWT_DropTargetContext_setTargetActions: dropctx_of(o)->targetActions=(int32_t)a0; return 0;
    case AWT_DropTargetContext_getTargetActions: return dropctx_of(o)->targetActions;
    case AWT_DropTargetContext_dropComplete: {
      awt_drop_ctx *c=dropctx_of(o);
      if(!c->inDrop){throw_cls("java/awt/dnd/InvalidDnDOperationException","invalid drop operation");return 0;}
      c->dropComplete=a0?1:0; return 0;
    }
    case AWT_DropTargetContext_acceptDrag: {
      awt_drop_ctx *c=dropctx_of(o); c->accepted=1; c->targetActions=(int32_t)a0; c->dropAction=(int32_t)a0; return 0;
    }
    case AWT_DropTargetContext_rejectDrag:
      dropctx_of(o)->accepted=0; dropctx_of(o)->targetActions=0; return 0;
    case AWT_DropTargetContext_acceptDrop: {
      awt_drop_ctx *c=dropctx_of(o); c->accepted=1; c->dropAccepted=1; c->dropAction=(int32_t)a0; c->targetActions=(int32_t)a0; return 0;
    }
    case AWT_DropTargetContext_rejectDrop:
      dropctx_of(o)->dropAccepted=0; dropctx_of(o)->accepted=0; return 0;
    case AWT_DropTargetContext_getCurrentDataFlavors:
      return transferable_flavors(dropctx_of(o)->transferable);
    case AWT_DropTargetContext_getCurrentDataFlavorsAsList:
      return dnd_flavors_list(dropctx_of(o)->transferable);
    case AWT_DropTargetContext_isDataFlavorSupported:
      return transferable_supports(dropctx_of(o)->transferable,a0);
    case AWT_DropTargetContext_getTransferable: {
      awt_drop_ctx *c=dropctx_of(o);
      if(!c->transferable){throw_cls("java/awt/dnd/InvalidDnDOperationException","no transferable");return 0;}
      return c->transferable;
    }
    case AWT_DropTargetContext_createTransferableProxy: return a0;

    case AWT_DropTargetEvent_init: {
      awt_drop_event *e=dropevt_of(o); memset(e,0,sizeof(*e));
      e->context=a0; jc_evt_init(o,a0); return 0;
    }
    case AWT_DropTargetEvent_getDropTargetContext: return dropevt_of(o)->context;
    case AWT_DropTargetDragEvent_init:
    case AWT_DropTargetDropEvent_init:
    case AWT_DropTargetDropEvent_init_2: {
      awt_drop_event *e=dropevt_of(o); memset(e,0,sizeof(*e));
      e->context=a0; e->location=a1; e->sourceActions=(int32_t)a2; e->dropAction=(int32_t)a3;
      e->accepted=1; e->isLocal=1;
      if(op==AWT_DropTargetDropEvent_init_2) e->isLocal=a4?1:0;
      jc_evt_init(o,a0);
      if(a0){
        awt_drop_ctx *c=dropctx_of(a0);
        c->location=a1; c->sourceActions=(int32_t)a2; c->dropAction=(int32_t)a3;
        if(op!=AWT_DropTargetDragEvent_init) c->isLocal=e->isLocal;
      }
      return 0;
    }
    case AWT_DropTargetDragEvent_getLocation:
    case AWT_DropTargetDropEvent_getLocation: return dropevt_of(o)->location;
    case AWT_DropTargetDragEvent_getCurrentDataFlavors:
    case AWT_DropTargetDropEvent_getCurrentDataFlavors: {
      awt_drop_event *e=dropevt_of(o);
      return e->context?transferable_flavors(dropctx_of(e->context)->transferable):new_array_ref("[Ljava/awt/datatransfer/DataFlavor;",0);
    }
    case AWT_DropTargetDragEvent_getCurrentDataFlavorsAsList:
    case AWT_DropTargetDropEvent_getCurrentDataFlavorsAsList: {
      awt_drop_event *e=dropevt_of(o);
      return e->context?dnd_flavors_list(dropctx_of(e->context)->transferable):new_list();
    }
    case AWT_DropTargetDragEvent_isDataFlavorSupported:
    case AWT_DropTargetDropEvent_isDataFlavorSupported: {
      awt_drop_event *e=dropevt_of(o);
      return e->context?transferable_supports(dropctx_of(e->context)->transferable,a0):0;
    }
    case AWT_DropTargetDragEvent_getSourceActions:
    case AWT_DropTargetDropEvent_getSourceActions: return dropevt_of(o)->sourceActions;
    case AWT_DropTargetDragEvent_getDropAction:
    case AWT_DropTargetDropEvent_getDropAction: return dropevt_of(o)->dropAction;
    case AWT_DropTargetDragEvent_getTransferable:
    case AWT_DropTargetDropEvent_getTransferable: {
      awt_drop_event *e=dropevt_of(o);
      if(!e->context)return 0;
      awt_drop_ctx *c=dropctx_of(e->context);
      if(!c->transferable){throw_cls("java/awt/dnd/InvalidDnDOperationException","no transferable");return 0;}
      return c->transferable;
    }
    case AWT_DropTargetDragEvent_acceptDrag: {
      awt_drop_event *e=dropevt_of(o); e->accepted=1; e->dropAction=(int32_t)a0;
      if(e->context){awt_drop_ctx *c=dropctx_of(e->context);c->accepted=1;c->targetActions=(int32_t)a0;c->dropAction=(int32_t)a0;}
      return 0;
    }
    case AWT_DropTargetDragEvent_rejectDrag: {
      awt_drop_event *e=dropevt_of(o); e->accepted=0;
      if(e->context)dropctx_of(e->context)->accepted=0;
      return 0;
    }
    case AWT_DropTargetDropEvent_acceptDrop: {
      awt_drop_event *e=dropevt_of(o); e->dropAccepted=1; e->accepted=1; e->dropAction=(int32_t)a0;
      if(e->context){awt_drop_ctx *c=dropctx_of(e->context);c->accepted=1;c->dropAccepted=1;c->dropAction=(int32_t)a0;c->targetActions=(int32_t)a0;}
      return 0;
    }
    case AWT_DropTargetDropEvent_rejectDrop: {
      awt_drop_event *e=dropevt_of(o); e->dropAccepted=0; e->accepted=0;
      if(e->context){awt_drop_ctx *c=dropctx_of(e->context);c->dropAccepted=0;c->accepted=0;}
      return 0;
    }
    case AWT_DropTargetDropEvent_dropComplete: {
      awt_drop_event *e=dropevt_of(o); e->dropComplete=a0?1:0;
      if(e->context){
        awt_drop_ctx *c=dropctx_of(e->context);
        if(!c->inDrop){throw_cls("java/awt/dnd/InvalidDnDOperationException","invalid drop operation");return 0;}
        c->dropComplete=a0?1:0;
      }
      return 0;
    }
    case AWT_DropTargetDropEvent_isLocalTransfer: return dropevt_of(o)->isLocal;
    /* ---------------- Printing */
    case AWT_Paper_init_init: {
      double *p=(double*)state8(o,48);
      p[0]=612.0; p[1]=792.0; p[2]=0.0; p[3]=0.0; p[4]=612.0; p[5]=792.0; return 0;
    }
    case AWT_Paper_getWidth: return d_bits(((double*)state8(o,48))[0]);
    case AWT_Paper_getHeight: return d_bits(((double*)state8(o,48))[1]);
    case AWT_Paper_setSize: { double *p=(double*)state8(o,48); p[0]=bits_d(a0); p[1]=bits_d(a1); return 0; }
    case AWT_Paper_getImageableX: return d_bits(((double*)state8(o,48))[2]);
    case AWT_Paper_getImageableY: return d_bits(((double*)state8(o,48))[3]);
    case AWT_Paper_getImageableWidth: return d_bits(((double*)state8(o,48))[4]);
    case AWT_Paper_getImageableHeight: return d_bits(((double*)state8(o,48))[5]);
    case AWT_Paper_setImageableArea: {
      double *p=(double*)state8(o,48); p[2]=bits_d(a0); p[3]=bits_d(a1); p[4]=bits_d(a2); p[5]=bits_d(a3); return 0;
    }
    case AWT_Paper_clone: {
      int64_t n=new_obj("java/awt/print/Paper");
      double *p=(double*)state8(o,48), *q=(double*)state8(n,48);
      memcpy(q,p,sizeof(double)*6); return n;
    }
    case AWT_Paper_toString: {
      double *p=(double*)state8(o,48); char b[160];
      snprintf(b,sizeof b,"java.awt.print.Paper, %g, %g, %g, %g, %g, %g",p[2],p[3],p[4],p[5],p[0],p[1]); return S(b);
    }
    case AWT_PageFormat_init_init: {
      int64_t *st=(int64_t*)state8(o,48);
      int64_t pap=new_obj("java/awt/print/Paper");
      double *p=(double*)state8(pap,48); p[0]=612;p[1]=792;p[2]=0;p[3]=0;p[4]=612;p[5]=792;
      st[0]=pap; ((int32_t*)((char*)st+8))[0]=1; return 0;
    }
    case AWT_PageFormat_getPaper: { int64_t *st=(int64_t*)state8(o,48); return st[0]; }
    case AWT_PageFormat_setPaper: { int64_t *st=(int64_t*)state8(o,48); st[0]=a0; return 0; }
    case AWT_PageFormat_getOrientation: { int64_t *st=(int64_t*)state8(o,48); return ((int32_t*)((char*)st+8))[0]; }
    case AWT_PageFormat_setOrientation: { int64_t *st=(int64_t*)state8(o,48); ((int32_t*)((char*)st+8))[0]=(int32_t)a0; return 0; }
    case AWT_PageFormat_getWidth:
    case AWT_PageFormat_getHeight:
    case AWT_PageFormat_getImageableX:
    case AWT_PageFormat_getImageableY:
    case AWT_PageFormat_getImageableWidth:
    case AWT_PageFormat_getImageableHeight: {
      int64_t *st=(int64_t*)state8(o,48);
      int32_t ori=((int32_t*)((char*)st+8))[0];
      double *p = st[0] ? (double*)state8(st[0],48) : NULL;
      double w=p?p[0]:612.0, h=p?p[1]:792.0, ix=p?p[2]:0.0, iy=p?p[3]:0.0, iw=p?p[4]:w, ih=p?p[5]:h;
      int landscape = ori==0 || ori==2;
      if(op==AWT_PageFormat_getWidth) return d_bits(landscape?h:w);
      if(op==AWT_PageFormat_getHeight) return d_bits(landscape?w:h);
      if(op==AWT_PageFormat_getImageableX) return d_bits(landscape?iy:ix);
      if(op==AWT_PageFormat_getImageableY) return d_bits(landscape?ix:iy);
      if(op==AWT_PageFormat_getImageableWidth) return d_bits(landscape?ih:iw);
      return d_bits(landscape?iw:ih);
    }
    case AWT_PageFormat_clone: {
      int64_t sf=new_obj("java/awt/print/PageFormat");
      int64_t *dst=(int64_t*)state8(sf,48), *src=(int64_t*)state8(o,48);
      dst[0]=src[0]; ((int32_t*)((char*)dst+8))[0]=((int32_t*)((char*)src+8))[0]; return sf;
    }
    case AWT_Book_init_init: {
      int64_t *st=(int64_t*)state8(o,16); st[0]=new_list(); st[1]=new_list(); return 0;
    }
    case AWT_Book_append:
    case AWT_Book_append_2: {
      int64_t *st=(int64_t*)state8(o,16);
      int32_t count=op==AWT_Book_append_2?(int32_t)a2:1;
      for(int32_t i=0;i<count;i++){ jc_list_add(st[0],a0); jc_list_add(st[1],a1); }
      return 0;
    }
    case AWT_Book_getNumberOfPages: { int64_t *st=(int64_t*)state8(o,16); return jc_list_size(st[0]); }
    case AWT_Book_getPrintable:
    case AWT_Book_getPageFormat: {
      int64_t *st=(int64_t*)state8(o,16); int32_t i=(int32_t)a0;
      if(i<0||i>=jc_list_size(st[0])){ throw_cls("java/lang/IndexOutOfBoundsException","page index out of bounds"); return 0; }
      return jc_list_get(st[op==AWT_Book_getPrintable?0:1],i);
    }
    case AWT_Book_setPage: {
      int64_t *st=(int64_t*)state8(o,16); int32_t i=(int32_t)a0;
      if(i<0||i>=jc_list_size(st[0])){ throw_cls("java/lang/IndexOutOfBoundsException","page index out of bounds"); return 0; }
      jc_list_set(st[0],i,a1); jc_list_set(st[1],i,a2); return 0;
    }
    case AWT_PrinterJob_getPrinterJob: {
      int64_t pj=new_obj("java/awt/print/PrinterJob");
      int64_t *st=(int64_t*)state8(pj,48);
      st[0]=S("Java Printing"); /* jobName */
      return pj;
    }
    case AWT_PrinterJob_getJobName: { int64_t *st=(int64_t*)state8(o,48); return st[0]; }
    case AWT_PrinterJob_setJobName: { int64_t *st=(int64_t*)state8(o,48); st[0]=a0; return 0; }
    case AWT_PrinterJob_setPrintable: { int64_t *st=(int64_t*)state8(o,48); st[1]=a0; st[2]=0; st[3]=0; return 0; }
    case AWT_PrinterJob_setPrintable_2: { int64_t *st=(int64_t*)state8(o,48); st[1]=a0; st[2]=a1; st[3]=0; return 0; }
    case AWT_PrinterJob_setPageable: { int64_t *st=(int64_t*)state8(o,48); st[3]=a0; return 0; }
    case AWT_PrinterJob_defaultPage:
    case AWT_PrinterJob_defaultPage_2: {
      if(op==AWT_PrinterJob_defaultPage_2 || !a0) {
        int64_t pf=new_obj("java/awt/print/PageFormat");
        int64_t *st=(int64_t*)state8(pf,48);
        int64_t pap=new_obj("java/awt/print/Paper");
        double *p=(double*)state8(pap,48); p[0]=612;p[1]=792;p[2]=0;p[3]=0;p[4]=612;p[5]=792;
        st[0]=pap; ((int32_t*)((char*)st+8))[0]=1;
        if(op==AWT_PrinterJob_defaultPage_2) { int64_t *src=(int64_t*)state8(a0,48); st[0]=src[0]; ((int32_t*)((char*)st+8))[0]=((int32_t*)((char*)src+8))[0]; return a0; }
        return pf;
      }
      return a0;
    }
    case AWT_PrinterJob_pageDialog: return a0 ? a0 : new_obj("java/awt/print/PageFormat");
    case AWT_PrinterJob_printDialog: return 1;
    case AWT_PrinterJob_print: {
      int64_t *st=(int64_t*)state8(o,48);
      int64_t pageable=st[3], printable=st[1], format=st[2];
      int is_book = pageable && strcmp(jc_class_of(pageable)->name,"java/awt/print/Book")==0;
      int64_t *bst = is_book ? (int64_t*)state8(pageable,16) : NULL;
      int32_t npages=1;
      if (pageable) {
        if(is_book) npages=jc_list_size(bst[0]);
        else {
          npages=(int32_t)call_cb(pageable,"java/awt/print/Pageable","getNumberOfPages","()I",NULL,0,NULL);
        }
        if(npages<0)npages=0;
      }
      for(int32_t i=0;i<npages;i++){
        int64_t pr=printable, pf=format;
        if(pageable) {
          if(is_book) {
            pr=jc_list_get(bst[0],i);
            pf=jc_list_get(bst[1],i);
          } else {
            int64_t av[1]={i};
            pr=call_cb(pageable,"java/awt/print/Pageable","getPrintable","(I)Ljava/awt/print/Printable;",av,1,NULL);
            pf=call_cb(pageable,"java/awt/print/Pageable","getPageFormat","(I)Ljava/awt/print/PageFormat;",av,1,NULL);
          }
          if(!pr) continue;
        }
        if(!pf) pf=new_obj("java/awt/print/PageFormat");
        int64_t img=make_image(612,792,2,"java/awt/image/BufferedImage");
        int64_t g=make_graphics_for_image(img,"java/awt/print/PrinterGraphicsImpl");
        gfx_of(g)->printerJob=o;
        int64_t av[3]={g,pf,i};
        call_cb(pr,"java/awt/print/Printable","print","(Ljava/awt/Graphics;Ljava/awt/print/PageFormat;I)I",av,3,NULL);
      }
      return 0;
    }
    case AWT_PrinterJob_cancel: { int64_t *st=(int64_t*)state8(o,48); ((int32_t*)((char*)st+32))[0]=1; return 0; }
    case AWT_PrinterJob_isCancelled: { int64_t *st=(int64_t*)state8(o,48); return ((int32_t*)((char*)st+32))[0]; }
    case AWT_PrinterGraphicsImpl_getPrinterJob: return gfx_of(o)->printerJob;
    /* ---------------- extra AWT surface */
    case AWT_FontMetrics_getStringBounds_2:
    case AWT_FontMetrics_getStringBounds_3: {
      int64_t *st=(int64_t*)state8(o,16);
      int64_t text=a0; int32_t w=0;
      if (op==AWT_FontMetrics_getStringBounds_3 && text) {
        jc_string *ts=(jc_string*)(intptr_t)text;
        int32_t off=(int32_t)a1, len=(int32_t)a2;
        for(int32_t i=0;i<len && off+i<ts->length;i++) w += font_char_width(st[0],ts->chars[off+i]);
      } else {
        w=font_str_width(st[0],text);
      }
      int64_t r=new_obj("java/awt/geom/Rectangle2D$Double");
      awt_rect2d *rr=(awt_rect2d*)state8(r,sizeof(*rr));
      rr->x=0; rr->y=font_size_of(st[0])+3; rr->w=w; rr->h=font_size_of(st[0])+5;
      return r;
    }
    case AWT_Color_RGBtoHSB: {
      float h=0,s=0,v=0; rgb_to_hsb((int32_t)a0,(int32_t)a1,(int32_t)a2,&h,&s,&v);
      int64_t arr=a3;
      if (arr) {
        arr_i_set(arr,0,(int32_t)f_bits(h));
        arr_i_set(arr,1,(int32_t)f_bits(s));
        arr_i_set(arr,2,(int32_t)f_bits(v));
      }
      return arr;
    }
    case AWT_Component_getGraphicsConfiguration: return new_obj("java/awt/GraphicsConfiguration");
    case AWT_TextComponent_addTextListener:
    case AWT_TextComponent_removeTextListener:
      if(op==AWT_TextComponent_addTextListener) comp_add_listener(o,"java/awt/event/TextListener",a0);
      else comp_remove_listener(o,"java/awt/event/TextListener",a0);
      return 0;
    case AWT_PrinterJob_getCopies: { int64_t *st=(int64_t*)state8(o,48); int32_t n=((int32_t*)((char*)st+36))[0]; return n>0?n:1; }
    case AWT_PrinterJob_setCopies: { int64_t *st=(int64_t*)state8(o,48); ((int32_t*)((char*)st+36))[0]=(int32_t)a0; return 0; }
    case AWT_Component_getAccessibleContext: return new_obj("javax/accessibility/AccessibleContext");
    /* ---------------- Robot */
    case AWT_Robot__init_:
    case AWT_Robot__init__2: {
      int32_t *rs = (int32_t *)state8(o, 16);
      memset(rs, 0, 16);
      if (is_headless()) { throw_headless(); return 0; }
      if (!native_gui_active()) {
        throw_cls("java/awt/AWTException", "No native display available");
        return 0;
      }
      return 0;
    }
    case AWT_Robot_mouseMove:
      jc_gui_pointer_move((int32_t)a0, (int32_t)a1);
      awt_robot_inject_mouse(JC_GUI_EVENT_MOUSE_MOVE, 0, 0);
      return 0;
    case AWT_Robot_mousePress: {
      int32_t b = (int32_t)a0;
      if (b & 1024) b = 1; else if (b & 2048) b = 2; else if (b & 4096) b = 3;
      awt_robot_inject_mouse(JC_GUI_EVENT_MOUSE_DOWN, b, 1);
      return 0;
    }
    case AWT_Robot_mouseRelease: {
      int32_t b = (int32_t)a0;
      if (b & 1024) b = 1; else if (b & 2048) b = 2; else if (b & 4096) b = 3;
      awt_robot_inject_mouse(JC_GUI_EVENT_MOUSE_UP, b, 0);
      return 0;
    }
    case AWT_Robot_mouseWheel:
      awt_robot_inject_mouse(JC_GUI_EVENT_MOUSE_WHEEL, (int32_t)a0, 0);
      return 0;
    case AWT_Robot_keyPress:
      awt_robot_inject_key(JC_GUI_EVENT_KEY_DOWN, (int32_t)a0);
      return 0;
    case AWT_Robot_keyRelease:
      awt_robot_inject_key(JC_GUI_EVENT_KEY_UP, (int32_t)a0);
      return 0;
    case AWT_Robot_createScreenCapture: {
      int32_t rx = 0, ry = 0, rw = 1, rh = 1;
      if (a0) rect_get_i(a0, &rx, &ry, &rw, &rh);
      if (rw < 1) rw = 1;
      if (rh < 1) rh = 1;
      int64_t img = make_image(rw, rh, 2, "java/awt/image/BufferedImage");
      awt_image *im = image_of(img);
      int sw = 0, sh = 0;
      if (!native_gui_active() || !jc_gui_screen_size(&sw, &sh) || sw <= 0 || sh <= 0) {
        sw = rx + rw; sh = ry + rh;
      }
      uint32_t *buf = (uint32_t *)GC_MALLOC_ATOMIC(sizeof(uint32_t) * (size_t)sw * (size_t)sh);
      if (!buf) return img;
      memset(buf, 0, sizeof(uint32_t) * (size_t)sw * (size_t)sh);
      jc_gui_capture_screen(buf, sw, sh);
      for (int32_t y = 0; y < rh; y++) {
        for (int32_t x = 0; x < rw; x++) {
          int32_t sx = rx + x, sy = ry + y;
          uint32_t p = 0xff000000u;
          if (sx >= 0 && sy >= 0 && sx < sw && sy < sh) p = buf[(size_t)sy * (size_t)sw + (size_t)sx];
          if (im && im->pix) im->pix[(size_t)y * (size_t)rw + (size_t)x] = p;
        }
      }
      return img;
    }
    case AWT_Robot_getPixelColor: {
      int sw = 0, sh = 0;
      uint32_t argb = 0xff000000u;
      if (native_gui_active() && jc_gui_screen_size(&sw, &sh) && sw > 0 && sh > 0) {
        uint32_t *buf = (uint32_t *)GC_MALLOC_ATOMIC(sizeof(uint32_t) * (size_t)sw * (size_t)sh);
        if (buf) {
          memset(buf, 0, sizeof(uint32_t) * (size_t)sw * (size_t)sh);
          jc_gui_capture_screen(buf, sw, sh);
          int32_t x = (int32_t)a0, y = (int32_t)a1;
          if (x >= 0 && y >= 0 && x < sw && y < sh) argb = buf[(size_t)y * (size_t)sw + (size_t)x];
        }
      }
      return make_color((int32_t)argb);
    }
    case AWT_Robot_delay: {
      int32_t ms = (int32_t)a0;
      if (ms > 0) jc_sleep_ns((uint64_t)ms * 1000000ULL);
      return 0;
    }
    case AWT_Robot_setAutoDelay: {
      int32_t *rs = (int32_t *)state8(o, 16); rs[0] = (int32_t)a0; return 0;
    }
    case AWT_Robot_setAutoWaitForIdle: {
      int32_t *rs = (int32_t *)state8(o, 16); rs[1] = (int32_t)a0; return 0;
    }
    case AWT_Robot_waitForIdle: jc_sleep_ns(5 * 1000000ULL); return 0;
    case AWT_Robot_getAutoDelay: {
      int32_t *rs = (int32_t *)state8(o, 16); return rs[0];
    }
    case AWT_Robot_isAutoWaitForIdle: {
      int32_t *rs = (int32_t *)state8(o, 16); return rs[1] != 0;
    }
    /* ---------------- DisplayMode / MouseInfo */
    case AWT_DisplayMode__init_: {
      int32_t *st = (int32_t *)state8(o, 16);
      st[0] = (int32_t)a0; st[1] = (int32_t)a1;
      st[2] = (int32_t)a2; st[3] = (int32_t)a3;
      return 0;
    }
    case AWT_DisplayMode_getWidth: { int32_t *st=(int32_t*)state8(o,16); return st[0]; }
    case AWT_DisplayMode_getHeight: { int32_t *st=(int32_t*)state8(o,16); return st[1]; }
    case AWT_DisplayMode_getRefreshRate: { int32_t *st=(int32_t*)state8(o,16); return st[3]; }
    case AWT_DisplayMode_getBitDepth: { int32_t *st=(int32_t*)state8(o,16); return st[2]; }
    case AWT_GraphicsDevice_getDisplayMode: {
      int sw = 1920, sh = 1080, dpi = 96;
      if (native_gui_active()) { jc_gui_screen_size(&sw, &sh); dpi = jc_gui_screen_dpi(); }
      int64_t dm = new_obj("java/awt/DisplayMode");
      int32_t *st = (int32_t *)state8(dm, 16);
      st[0] = sw; st[1] = sh; st[2] = 32; st[3] = 60;
      (void)dpi;
      return dm;
    }
    case AWT_GraphicsDevice_getAvailableDisplayModes: {
      int64_t arr = new_array_ref("[Ljava/awt/DisplayMode;", 1);
      arr_set(arr, 0, awt_dispatch(AWT_GraphicsDevice_getDisplayMode, o, 0,0,0,0,0,0,0,0,0,0,0,0,0,0));
      return arr;
    }
    case AWT_MouseInfo_getPointerInfo: {
      int px = 0, py = 0;
      if (native_gui_active()) jc_gui_pointer_pos(&px, &py);
      int64_t pi = new_obj("java/awt/PointerInfo");
      int64_t *st = (int64_t *)state8(pi, 24);
      st[0] = new_obj("java/awt/GraphicsDevice");
      st[1] = new_point(px, py);
      ((int32_t *)((char *)st + 16))[0] = 3;
      return pi;
    }
    case AWT_MouseInfo_getNumberOfButtons: return 3;
    case AWT_PointerInfo__init_: {
      int64_t *st = (int64_t *)state8(o, 24);
      st[0] = a0; st[1] = a1; ((int32_t *)((char *)st + 16))[0] = (int32_t)a2;
      return 0;
    }
    case AWT_PointerInfo_getLocation: {
      int64_t *st = (int64_t *)state8(o, 24);
      return st[1] ? st[1] : new_point(0, 0);
    }
    case AWT_PointerInfo_getDevice: {
      int64_t *st = (int64_t *)state8(o, 24);
      return st[0] ? st[0] : new_obj("java/awt/GraphicsDevice");
    }
    /* ... geometry 2D / color / fonts / graphics appended below ... */
    default: {
      int handled=0;
      int64_t v=j2d_dispatch(op,o,a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13,&handled);
      if (handled) return v;
      return swing_dispatch(op,o,a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13);
    }
  }
  return 0;
}


/* ----------------------------------------------------- static constants */
static int64_t awt_static_cache[64];
int64_t jc_awt_static_obj(int32_t idx) {
  if (idx < 0 || idx >= 64) return 0;
  if (awt_static_cache[idx]) return awt_static_cache[idx];
  int64_t o = 0;
  if (idx <= 12) {
    static const uint32_t cols[13] = {
      0xff000000, 0xffffffff, 0xffff0000, 0xff00ff00, 0xff0000ff, 0xff808080,
      0xffc0c0c0, 0xff404040, 0xff00ffff, 0xffff00ff, 0xffffc800, 0xffffafaf, 0xffffff00
    };
    o = make_color((int32_t)cols[idx]);
  } else if (idx == 13) {
    o = new_obj("java/awt/datatransfer/DataFlavor");
    awt_flavor *f = (awt_flavor *)state8(o, sizeof(*f));
    f->mime = S("application/x-java-serialized-object; class=java.lang.String");
    f->human = S("Unicode String");
    f->repCls = (int64_t)(intptr_t)jc_class_for_name("java/lang/String");
  } else if (idx == 14) {
    o = new_obj("java/awt/datatransfer/DataFlavor");
    awt_flavor *f = (awt_flavor *)state8(o, sizeof(*f));
    f->mime = S("text/plain; class=java.io.InputStream; charset=unicode");
    f->human = S("Plain Text");
    f->repCls = (int64_t)(intptr_t)jc_class_for_name("java/io/InputStream");
  } else if (idx == 15) {
    o = new_obj("java/awt/datatransfer/DataFlavor");
    awt_flavor *f = (awt_flavor *)state8(o, sizeof(*f));
    f->mime = S("image/x-java-image; class=java.awt.Image");
    f->human = S("Image");
    f->repCls = (int64_t)(intptr_t)jc_class_for_name("java/awt/Image");
  } else if (idx == 16) {
    o = new_obj("java/awt/datatransfer/DataFlavor");
    awt_flavor *f = (awt_flavor *)state8(o, sizeof(*f));
    f->mime = S("application/x-java-file-list; class=java.util.List");
    f->human = S("application/x-java-file-list");
    f->repCls = (int64_t)(intptr_t)jc_class_for_name("java/util/List");
  } else if (idx == 17) {
    return awt_static_cache[idx] = S("application/x-java-jvm-local-objectref");
  } else if (idx >= 18 && idx <= 21) {
    o = new_obj("java/awt/font/TextAttribute");
    *(int32_t *)((char *)(intptr_t)o + 8) = idx;
  } else if (idx >= 22 && idx <= 25) {
    o = new_obj("java/awt/RenderingHints$Key");
    *(int32_t *)((char *)(intptr_t)o + 8) = idx;
  } else if (idx >= 26 && idx <= 37) {
    static const char *vals[] = {
      "On", "Off", "Default", "On", "Off", "Default",
      "Quality", "Speed", "Default", "Bilinear", "Nearest Neighbor", "Bicubic"
    };
    o = S(vals[idx - 26]);
  } else if (idx == 38 || idx == 39 || idx == 40) {
    const char *doc = idx == 38 ? "selection" : idx == 39 ? "fragment" : "all";
    char mime[128];
    snprintf(mime, sizeof mime, "text/html; document=%s; class=java.lang.String; charset=Unicode", doc);
    o = mk_flavor(mime, "text/html", "java/lang/String");
  } else if (idx >= 41 && idx <= 46) {
    o = new_obj("java/awt/Cursor");
    if (o) *(int32_t *)((char *)(intptr_t)o + 8) = 0;
  } else if (idx >= 47 && idx <= 49) {
    o = new_obj("java/awt/MultipleGradientPaint$CycleMethod");
    *(int32_t *)((char *)(intptr_t)o + 8) = idx - 47;
  }
  awt_static_cache[idx] = o;
  return o;
}
int64_t jc_awt_static_str(int32_t idx) {
  static const char *strs[] = {
    "North", "South", "East", "West", "Center",
    "Before first line", "After last line", "Before line begins", "After line ends",
    "Dialog", "DialogInput", "SansSerif", "Serif", "Monospaced",
    "application/x-java-serialized-object", "application/x-java-remote-object",
    "Name", "ShortDescription", "LongDescription", "SmallIcon",
    "ActionCommandKey", "AcceleratorKey", "MnemonicKey", "SwingSelectedKey",
    "Enabled", "DisplayedMnemonicIndexKey"
  };
  if (idx < 0 || idx >= (int32_t)(sizeof(strs) / sizeof(strs[0]))) return S("");
  return S(strs[idx]);
}
int64_t jc_awt_string_const(int32_t idx) {
  (void)idx;
  return S("");
}

/* ---------------------------------------------------------- ABI wrappers */
#define AWT_A14 int64_t a0, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, int64_t a6, int64_t a7, int64_t a8, int64_t a9, int64_t a10, int64_t a11, int64_t a12, int64_t a13
#define AWT_CALL(OP, O) awt_dispatch((OP), (O), a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13)
int32_t jc_awt_i(int64_t o, AWT_A14, int32_t op) { return (int32_t)AWT_CALL(op, o); }
int64_t jc_awt_l(int64_t o, AWT_A14, int32_t op) { return AWT_CALL(op, o); }
void jc_awt_v(int64_t o, AWT_A14, int32_t op) { (void)AWT_CALL(op, o); }
int32_t jc_awts_i(AWT_A14, int32_t op) { return (int32_t)AWT_CALL(op, 0); }
int64_t jc_awts_l(AWT_A14, int32_t op) { return AWT_CALL(op, 0); }
void jc_awts_v(AWT_A14, int32_t op) { (void)AWT_CALL(op, 0); }

int64_t jc_awt_pg_get_printer_job(int64_t o) {
  return gfx_of(o)->printerJob;
}


/* Builtin interface method wrappers for java.datatransfer / java.awt.dnd. */
int64_t jc_awt_iface_StringSelection_getTransferDataFlavors(int64_t o) { return jc_awt_l(o, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_StringSelection_getTransferDataFlavors); }
int64_t jc_awt_iface_StringSelection_isDataFlavorSupported(int64_t o, int64_t a0) { return jc_awt_i(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_StringSelection_isDataFlavorSupported); }
int64_t jc_awt_iface_StringSelection_getTransferData(int64_t o, int64_t a0) { return jc_awt_l(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_StringSelection_getTransferData); }
int64_t jc_awt_iface_SystemFlavorMap_getNativesForFlavors(int64_t o, int64_t a0) { return jc_awt_l(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_SystemFlavorMap_getNativesForFlavors); }
int64_t jc_awt_iface_SystemFlavorMap_getFlavorsForNatives(int64_t o, int64_t a0) { return jc_awt_l(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_SystemFlavorMap_getFlavorsForNatives); }
int64_t jc_awt_iface_SystemFlavorMap_getNativesForFlavor(int64_t o, int64_t a0) { return jc_awt_l(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_SystemFlavorMap_getNativesForFlavor); }
int64_t jc_awt_iface_SystemFlavorMap_getFlavorsForNative(int64_t o, int64_t a0) { return jc_awt_l(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_SystemFlavorMap_getFlavorsForNative); }
void jc_awt_iface_DragSourceContext_dragEnter(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DragSourceContext_dragEnter); }
void jc_awt_iface_DragSourceContext_dragOver(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DragSourceContext_dragOver); }
void jc_awt_iface_DragSourceContext_dropActionChanged(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DragSourceContext_dropActionChanged); }
void jc_awt_iface_DragSourceContext_dragExit(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DragSourceContext_dragExit); }
void jc_awt_iface_DragSourceContext_dragDropEnd(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DragSourceContext_dragDropEnd); }
void jc_awt_iface_DragSourceContext_dragMouseMoved(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DragSourceContext_dragMouseMoved); }
void jc_awt_iface_DropTarget_dragEnter(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DropTarget_dragEnter); }
void jc_awt_iface_DropTarget_dragOver(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DropTarget_dragOver); }
void jc_awt_iface_DropTarget_dropActionChanged(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DropTarget_dropActionChanged); }
void jc_awt_iface_DropTarget_dragExit(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DropTarget_dragExit); }
void jc_awt_iface_DropTarget_drop(int64_t o, int64_t a0) { jc_awt_v(o, a0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, AWT_DropTarget_drop); }
int64_t jc_awt_obj_to_string(int64_t o) {
  if (!o) return 0;
  jc_class *k = jc_class_of(o);
  if (!k || !k->name) return 0;
  const char *n = k->name;
  if (strcmp(n, "java/awt/Color") == 0) {
    int32_t c=color_argb(o); int a=(c>>24)&255,r=(c>>16)&255,g=(c>>8)&255,b=c&255;
    char buf[128];
    if (a==255) snprintf(buf,sizeof buf,"java.awt.Color[r=%d,g=%d,b=%d]",r,g,b);
    else snprintf(buf,sizeof buf,"java.awt.Color[r=%d,g=%d,b=%d,a=%d]",r,g,b,a);
    return S(buf);
  }
  if (strcmp(n, "java/awt/Font") == 0) {
    awt_font *f=font_of(o);
    char *nm=U(f->name?f->name:S("Dialog"));
    const char *st=f->style==1?"bold":f->style==2?"italic":f->style==3?"bolditalic":"plain";
    char b[256]; snprintf(b,sizeof b,"java.awt.Font[family=%s,name=%s,style=%s,size=%d]",nm,nm,st,f->size);
    return S(b);
  }
  if (strcmp(n, "java/awt/Insets") == 0) {
    char b[128];
    snprintf(b,sizeof b,"java.awt.Insets[top=%lld,left=%lld,bottom=%lld,right=%lld]",
      (long long)*(int64_t *)((char *)(intptr_t)o+8),(long long)*(int64_t *)((char *)(intptr_t)o+16),
      (long long)*(int64_t *)((char *)(intptr_t)o+24),(long long)*(int64_t *)((char *)(intptr_t)o+32));
    return S(b);
  }
  if (strcmp(n, "java/awt/datatransfer/DataFlavor") == 0) {
    return flavor_to_string(o);
  }
  if (strcmp(n, "java/awt/print/Paper") == 0) {
    double *p=(double*)state8(o,48); char b[160];
    snprintf(b,sizeof b,"java.awt.print.Paper, %g, %g, %g, %g, %g, %g",p[2],p[3],p[4],p[5],p[0],p[1]); return S(b);
  }
  return 0;
}
