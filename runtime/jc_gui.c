/* Native display peers for AWT/Swing and JavaFX/Glass.
 *
 * The layer owns a small set of native windows and translates platform input
 * and window events into a uniform queue.  Rendering is software-rasterized
 * by the Java2D/JavaFX code and uploaded with jc_gui_window_present, which
 * keeps the runtime independent of GL/OpenGL development headers while still
 * creating real OS windows, using the native screen size/DPI and accepting
 * native keyboard/mouse events. */
#include "jc.h"
#include "jc_gui.h"
#include "jc_sys.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#define JC_GUI_BACKEND_WIN32 1
#elif defined(__APPLE__) && !defined(JC_PLATFORM_IOS)
#define JC_GUI_BACKEND_COCOA 1
#elif defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
#define JC_GUI_BACKEND_X11 1
#endif

#if !defined(JC_GUI_BACKEND_WIN32) && !defined(JC_GUI_BACKEND_COCOA) && !defined(JC_GUI_BACKEND_X11)
#define JC_GUI_BACKEND_NONE 1
#endif

#define JC_GUI_MAX_EVENTS 512
#define JC_GUI_NO_WINDOW (-1)

/* Shared event ring.  Platform callbacks and the event pump both enqueue here. */
static jc_gui_event g_events[JC_GUI_MAX_EVENTS];
static int g_ev_head, g_ev_tail;

static int64_t now_ms_impl(void) {
  return (int64_t)(jc_clock_monotonic_ns() / 1000000ULL);
}

int64_t jc_gui_now_ms(void) { return now_ms_impl(); }

static void push_event(const jc_gui_event *ev) {
  int next = (g_ev_tail + 1) % JC_GUI_MAX_EVENTS;
  if (next == g_ev_head) return; /* drop oldest would reorder; drop newest */
  g_events[g_ev_tail] = *ev;
  if (g_events[g_ev_tail].timestamp_ms == 0) g_events[g_ev_tail].timestamp_ms = now_ms_impl();
  g_ev_tail = next;
}

static int pop_event(jc_gui_event *ev) {
  if (!ev || g_ev_head == g_ev_tail) return 0;
  *ev = g_events[g_ev_head];
  g_ev_head = (g_ev_head + 1) % JC_GUI_MAX_EVENTS;
  return 1;
}

int jc_gui_inject_event(const jc_gui_event *ev) {
  if (!ev) return 0;
  push_event(ev);
  return 1;
}

static int gui_env_disabled(void) {
  const char *mode = getenv("JC_GUI");
  if (!mode || !mode[0]) return 0;
  if (strcmp(mode, "0") == 0 || strcmp(mode, "off") == 0 ||
      strcmp(mode, "none") == 0 || strcmp(mode, "headless") == 0 ||
      strcmp(mode, "portable") == 0) return 1;
  if (strcmp(mode, "auto") == 0 || strcmp(mode, "1") == 0 ||
      strcmp(mode, "on") == 0 || strcmp(mode, "native") == 0) return 0;
  return 0;
}

/* Map platform key symbols to Java AWT virtual-key codes. */
static int map_vk(int code, int ascii_like) {
  if (code >= 'a' && code <= 'z') return code - 'a' + 'A';
  if (code >= 'A' && code <= 'Z') return code;
  if (code >= '0' && code <= '9') return code;
  switch (code) {
    case 8: return 8;      /* backspace */
    case 9: return 9;      /* tab */
    case 10: return 10;    /* enter */
    case 13: return 10;    /* return -> VK_ENTER */
    case 27: return 27;    /* escape */
    case 32: return 32;    /* space */
    case 127: return 127;  /* delete */
    case 37: return 37;
    case 38: return 38;
    case 39: return 39;
    case 40: return 40;
    case 33: return 33;
    case 34: return 34;
    case 35: return 35;
    case 36: return 36;
    case 16: return 16;
    case 17: return 17;
    case 18: return 18;
    case 112: return 112;
    case 113: return 113;
    case 114: return 114;
    case 115: return 115;
    case 116: return 116;
    case 117: return 117;
    case 118: return 118;
    case 119: return 119;
    case 120: return 120;
    case 121: return 121;
    case 122: return 122;
    case 123: return 123;
    default: break;
  }
  if (ascii_like > 0 && ascii_like < 128) {
    if (ascii_like >= 'a' && ascii_like <= 'z') return ascii_like - 'a' + 'A';
    return ascii_like;
  }
  return 0;
}

#if defined(JC_GUI_BACKEND_X11)

/* --------------------------------------------------------------- X11 */
typedef struct XDisplay XDisplay;
typedef unsigned long XWindow;
typedef unsigned long XAtom;
typedef unsigned long XTime;
typedef unsigned long XKeySym;
typedef void *XGC;

typedef struct jc_ximage {
  int width, height, xoffset, format;
  char *data;
  int byte_order, bitmap_unit, bitmap_bit_order, bitmap_pad;
  int depth, bytes_per_line, bits_per_pixel;
  unsigned long red_mask, green_mask, blue_mask;
  void *obdata;
  struct {
    void *create_image;
    void *destroy_image;
    void *get_pixel;
    void *put_pixel;
    void *sub_image;
    void *add_pixel;
  } f;
} jc_ximage;

typedef XDisplay *(*x_open_display_fn)(const char *);
typedef int (*x_close_display_fn)(XDisplay *);
typedef int (*x_default_screen_fn)(XDisplay *);
typedef XWindow (*x_root_window_fn)(XDisplay *, int);
typedef int (*x_display_width_fn)(XDisplay *, int);
typedef int (*x_display_height_fn)(XDisplay *, int);
typedef int (*x_display_width_mm_fn)(XDisplay *, int);
typedef int (*x_display_height_mm_fn)(XDisplay *, int);
typedef int (*x_default_depth_fn)(XDisplay *, int);
typedef void *(*x_default_visual_fn)(XDisplay *, int);
typedef int (*x_black_pixel_fn)(XDisplay *, int);
typedef int (*x_white_pixel_fn)(XDisplay *, int);
typedef XWindow (*x_create_simple_window_fn)(XDisplay *, XWindow, int, int,
                                             unsigned, unsigned, unsigned,
                                             unsigned long, unsigned long);
typedef int (*x_destroy_window_fn)(XDisplay *, XWindow);
typedef int (*x_map_window_fn)(XDisplay *, XWindow);
typedef int (*x_unmap_window_fn)(XDisplay *, XWindow);
typedef int (*x_store_name_fn)(XDisplay *, XWindow, const char *);
typedef int (*x_select_input_fn)(XDisplay *, XWindow, long);
typedef int (*x_flush_fn)(XDisplay *);
typedef int (*x_sync_fn)(XDisplay *, int);
typedef int (*x_pending_fn)(XDisplay *);
typedef int (*x_next_event_fn)(XDisplay *, void *);
typedef int (*x_check_event_fn)(XDisplay *, void *);
typedef XAtom (*x_intern_atom_fn)(XDisplay *, const char *, int);
typedef int (*x_set_wm_protocols_fn)(XDisplay *, XWindow, XAtom *, int);
typedef int (*x_move_window_fn)(XDisplay *, XWindow, int, int);
typedef int (*x_resize_window_fn)(XDisplay *, XWindow, unsigned, unsigned);
typedef int (*x_move_resize_window_fn)(XDisplay *, XWindow, int, int,
                                       unsigned, unsigned);
typedef XGC (*x_create_gc_fn)(XDisplay *, unsigned long, void *);
typedef int (*x_free_gc_fn)(XDisplay *, XGC);
typedef int (*x_put_image_fn)(XDisplay *, XWindow, XGC, jc_ximage *, int, int,
                              int, int, unsigned, unsigned);
typedef jc_ximage *(*x_create_image_fn)(XDisplay *, void *, unsigned, int, int,
                                        char *, unsigned, unsigned, int, int);
typedef jc_ximage *(*x_get_image_fn)(XDisplay *, XWindow, int, int,
                                     unsigned, unsigned, unsigned long, int);
typedef int (*x_destroy_image_fn)(jc_ximage *);
typedef int (*x_lookup_string_fn)(void *, char *, int, XKeySym *, void *);
typedef int (*x_keysym_to_keycode_fn)(XDisplay *, XKeySym);
typedef int (*x_warp_pointer_fn)(XDisplay *, XWindow, XWindow, int, int,
                                 unsigned, unsigned, int, int);
typedef int (*x_init_threads_fn)(void);

static void *g_xlib;
static XDisplay *g_xdisplay;
static int g_xscreen;
static XWindow g_xroot;
static int g_xw, g_xh;
static int g_xdpi = 96;
static int g_xinited, g_xok;
static int g_xdefault_depth;
static void *g_xdefault_visual;
static XGC g_xgc;
static XAtom g_wm_delete;
static int g_xfocus_window;
static int g_xptr_x, g_xptr_y;

static x_open_display_fn p_x_open_display;
static x_close_display_fn p_x_close_display;
static x_default_screen_fn p_x_default_screen;
static x_root_window_fn p_x_root_window;
static x_display_width_fn p_x_display_width;
static x_display_height_fn p_x_display_height;
static x_display_width_mm_fn p_x_display_width_mm;
static x_display_height_mm_fn p_x_display_height_mm;
static x_default_depth_fn p_x_default_depth;
static x_default_visual_fn p_x_default_visual;
static x_black_pixel_fn p_x_black_pixel;
static x_create_simple_window_fn p_x_create_simple_window;
static x_destroy_window_fn p_x_destroy_window;
static x_map_window_fn p_x_map_window;
static x_unmap_window_fn p_x_unmap_window;
static x_store_name_fn p_x_store_name;
static x_select_input_fn p_x_select_input;
static x_flush_fn p_x_flush;
static x_sync_fn p_x_sync;
static x_pending_fn p_x_pending;
static x_next_event_fn p_x_next_event;
static x_check_event_fn p_x_check_event;
static x_intern_atom_fn p_x_intern_atom;
static x_set_wm_protocols_fn p_x_set_wm_protocols;
static x_move_window_fn p_x_move_window;
static x_resize_window_fn p_x_resize_window;
static x_move_resize_window_fn p_x_move_resize_window;
static x_create_gc_fn p_x_create_gc;
static x_free_gc_fn p_x_free_gc;
static x_put_image_fn p_x_put_image;
static x_create_image_fn p_x_create_image;
static x_get_image_fn p_x_get_image;
static x_destroy_image_fn p_x_destroy_image;
static x_lookup_string_fn p_x_lookup_string;
static x_keysym_to_keycode_fn p_x_keysym_to_keycode;
static x_warp_pointer_fn p_x_warp_pointer;

typedef struct jc_xwin {
  int used;
  XWindow win;
  int x, y, w, h;
  int visible;
  int resizable;
  int undecorated;
} jc_xwin;
static jc_xwin g_xwins[JC_GUI_MAX_WINDOWS + 1];

static void *xsym(const char *name) {
  return jc_dl_symbol(g_xlib, name);
}

static int x11_open(void) {
  if (g_xinited) return g_xok;
  g_xinited = 1;
  const char *env = getenv("DISPLAY");
  if (gui_env_disabled() || !env || !env[0]) return 0;
  static const char *libs[] = {"libX11.so.6", "libX11.so", "libX11.so.3", NULL};
  for (int i = 0; libs[i] && !g_xlib; i++) g_xlib = jc_dl_open(libs[i]);
  if (!g_xlib) g_xlib = jc_dl_open_search("X11");
  if (!g_xlib) return 0;
  p_x_open_display = (x_open_display_fn)xsym("XOpenDisplay");
  p_x_close_display = (x_close_display_fn)xsym("XCloseDisplay");
  p_x_default_screen = (x_default_screen_fn)xsym("XDefaultScreen");
  p_x_root_window = (x_root_window_fn)xsym("XRootWindow");
  p_x_display_width = (x_display_width_fn)xsym("XDisplayWidth");
  p_x_display_height = (x_display_height_fn)xsym("XDisplayHeight");
  p_x_display_width_mm = (x_display_width_mm_fn)xsym("XDisplayWidthMM");
  p_x_display_height_mm = (x_display_height_mm_fn)xsym("XDisplayHeightMM");
  p_x_default_depth = (x_default_depth_fn)xsym("XDefaultDepth");
  p_x_default_visual = (x_default_visual_fn)xsym("XDefaultVisual");
  p_x_black_pixel = (x_black_pixel_fn)xsym("XBlackPixel");
  p_x_create_simple_window = (x_create_simple_window_fn)xsym("XCreateSimpleWindow");
  p_x_destroy_window = (x_destroy_window_fn)xsym("XDestroyWindow");
  p_x_map_window = (x_map_window_fn)xsym("XMapWindow");
  p_x_unmap_window = (x_unmap_window_fn)xsym("XUnmapWindow");
  p_x_store_name = (x_store_name_fn)xsym("XStoreName");
  p_x_select_input = (x_select_input_fn)xsym("XSelectInput");
  p_x_flush = (x_flush_fn)xsym("XFlush");
  p_x_sync = (x_sync_fn)xsym("XSync");
  p_x_pending = (x_pending_fn)xsym("XPending");
  p_x_next_event = (x_next_event_fn)xsym("XNextEvent");
  p_x_check_event = (x_check_event_fn)xsym("XCheckTypedEvent");
  p_x_intern_atom = (x_intern_atom_fn)xsym("XInternAtom");
  p_x_set_wm_protocols = (x_set_wm_protocols_fn)xsym("XSetWMProtocols");
  p_x_move_window = (x_move_window_fn)xsym("XMoveWindow");
  p_x_resize_window = (x_resize_window_fn)xsym("XResizeWindow");
  p_x_move_resize_window = (x_move_resize_window_fn)xsym("XMoveResizeWindow");
  p_x_create_gc = (x_create_gc_fn)xsym("XCreateGC");
  p_x_free_gc = (x_free_gc_fn)xsym("XFreeGC");
  p_x_put_image = (x_put_image_fn)xsym("XPutImage");
  p_x_create_image = (x_create_image_fn)xsym("XCreateImage");
  p_x_get_image = (x_get_image_fn)xsym("XGetImage");
  p_x_destroy_image = (x_destroy_image_fn)xsym("XDestroyImage");
  p_x_lookup_string = (x_lookup_string_fn)xsym("XLookupString");
  p_x_keysym_to_keycode = (x_keysym_to_keycode_fn)xsym("XKeysymToKeycode");
  p_x_warp_pointer = (x_warp_pointer_fn)xsym("XWarpPointer");
  x_init_threads_fn init_threads = (x_init_threads_fn)xsym("XInitThreads");
  if (!p_x_open_display || !p_x_default_screen || !p_x_create_simple_window ||
      !p_x_map_window || !p_x_select_input || !p_x_put_image ||
      !p_x_create_image || !p_x_next_event) {
    return 0;
  }
  if (init_threads) init_threads();
  g_xdisplay = p_x_open_display(NULL);
  if (!g_xdisplay) return 0;
  g_xscreen = p_x_default_screen(g_xdisplay);
  g_xroot = p_x_root_window(g_xdisplay, g_xscreen);
  g_xw = p_x_display_width(g_xdisplay, g_xscreen);
  g_xh = p_x_display_height(g_xdisplay, g_xscreen);
  int wmm = p_x_display_width_mm ? p_x_display_width_mm(g_xdisplay, g_xscreen) : 0;
  if (wmm > 0 && g_xw > 0) {
    int dpi = (int)((double)g_xw * 25.4 / (double)wmm + 0.5);
    if (dpi >= 48 && dpi <= 480) g_xdpi = dpi;
  }
  g_xdefault_depth = p_x_default_depth ? p_x_default_depth(g_xdisplay, g_xscreen) : 24;
  g_xdefault_visual = p_x_default_visual ? p_x_default_visual(g_xdisplay, g_xscreen) : NULL;
  if (p_x_create_gc) g_xgc = p_x_create_gc(g_xdisplay, g_xroot, NULL);
  if (p_x_intern_atom) g_wm_delete = p_x_intern_atom(g_xdisplay, "WM_DELETE_WINDOW", 0);
  g_xok = 1;
  return 1;
}

static XWindow x11_window_of_id(int id) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return 0;
  return g_xwins[id].win;
}

static int x11_window_id_of(XWindow w) {
  if (!w) return 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_xwins[i].used && g_xwins[i].win == w) return i;
  return 0;
}

static int x11_window_at(int x, int y, int *ox, int *oy) {
  int best = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
    if (!g_xwins[i].used || !g_xwins[i].visible) continue;
    jc_xwin *w = &g_xwins[i];
    if (x >= w->x && y >= w->y && x < w->x + w->w && y < w->y + w->h) {
      best = i;
      if (ox) *ox = x - w->x;
      if (oy) *oy = y - w->y;
      break;
    }
  }
  return best;
}

static int x11_focus_window_impl(void) {
  if (g_xfocus_window > 0 && g_xfocus_window <= JC_GUI_MAX_WINDOWS &&
      g_xwins[g_xfocus_window].used) return g_xfocus_window;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_xwins[i].used && g_xwins[i].visible) return i;
  return 0;
}

static int map_x_key(int keycode, XKeySym *sym_out, uint32_t *cp_out) {
  char buf[16] = {0};
  XKeySym sym = 0;
  int len = 0;
  if (p_x_lookup_string && g_xdisplay) {
    /* Synthesize a minimal XKeyEvent for XLookupString; only keycode and
       display fields are consulted by the core lookup. */
    long fake_key[12];
    memset(fake_key, 0, sizeof fake_key);
    /* Layout: type=2, display at byte16, keycode at byte76 */
    ((int *)fake_key)[0] = 2;
    *(void **)((char *)fake_key + 16) = g_xdisplay;
    *(unsigned int *)((char *)fake_key + 76) = (unsigned int)keycode;
    len = p_x_lookup_string(fake_key, buf, (int)sizeof buf, &sym, NULL);
  }
  int vk = 0;
  switch (sym) {
    case 0xff08: vk = 8; break;
    case 0xff09: vk = 9; break;
    case 0xff0d: vk = 10; break;
    case 0xff1b: vk = 27; break;
    case 0x0020: vk = 32; break;
    case 0xffff: vk = 127; break;
    case 0xff51: vk = 37; break;
    case 0xff52: vk = 38; break;
    case 0xff53: vk = 39; break;
    case 0xff54: vk = 40; break;
    case 0xff55: vk = 33; break;
    case 0xff56: vk = 34; break;
    case 0xff50: vk = 36; break;
    case 0xff57: vk = 35; break;
    case 0xffe1: vk = 16; break;
    case 0xffe3: vk = 17; break;
    case 0xffe9: vk = 18; break;
    case 0xffbe: vk = 112; break;
    case 0xffbf: vk = 113; break;
    case 0xffc0: vk = 114; break;
    case 0xffc1: vk = 115; break;
    case 0xffc2: vk = 116; break;
    case 0xffc3: vk = 117; break;
    case 0xffc4: vk = 118; break;
    case 0xffc5: vk = 119; break;
    case 0xffc6: vk = 120; break;
    case 0xffc7: vk = 121; break;
    case 0xffc8: vk = 122; break;
    case 0xffc9: vk = 123; break;
    default:
      if (sym >= 0x20 && sym <= 0x7e) vk = map_vk((int)sym, (int)sym);
      else if (sym >= 0x1000000 && sym <= 0x110ffff) vk = map_vk((int)(sym - 0x1000000), (int)(sym - 0x1000000));
      break;
  }
  if (sym_out) *sym_out = sym;
  if (cp_out) *cp_out = (len >= 1) ? (uint32_t)(unsigned char)buf[0] : (uint32_t)(sym >= 0x20 && sym <= 0x7e ? sym : 0);
  return vk;
}

static void x11_translate(void *raw) {
  long *e = (long *)raw;
  int type = (int)(e[0] & 0xffffffffL);
  jc_gui_event ev;
  memset(&ev, 0, sizeof ev);
  ev.timestamp_ms = now_ms_impl();
  switch (type) {
    case 2: /* KeyPress */
    case 3: /* KeyRelease */ {
      XWindow w = (XWindow)e[3];
      ev.window = x11_window_id_of(w);
      if (!ev.window) return;
      ev.x = (int)(uint32_t)(e[7] & 0xffffffffL);
      ev.y = (int)(uint32_t)((e[7] >> 32) & 0xffffffffL);
      ev.state = (int)(uint32_t)(e[9] & 0xffffffffL);
      int keycode = (int)(uint32_t)((e[9] >> 32) & 0xffffffffL);
      ev.keycode = map_x_key(keycode, NULL, &ev.codepoint);
      ev.type = type == 2 ? JC_GUI_EVENT_KEY_DOWN : JC_GUI_EVENT_KEY_UP;
      push_event(&ev);
      if (type == 2 && ev.codepoint >= 0x20) {
        jc_gui_event ce = ev;
        ce.type = JC_GUI_EVENT_CHAR;
        push_event(&ce);
      }
      break;
    }
    case 4: /* ButtonPress */
    case 5: /* ButtonRelease */ {
      XWindow w = (XWindow)e[3];
      ev.window = x11_window_id_of(w);
      if (!ev.window) return;
      ev.x = (int)(uint32_t)(e[7] & 0xffffffffL);
      ev.y = (int)(uint32_t)((e[7] >> 32) & 0xffffffffL);
      ev.state = (int)(uint32_t)(e[9] & 0xffffffffL);
      int button = (int)(uint32_t)((e[9] >> 32) & 0xffffffffL);
      if (button >= 4 && button <= 5) {
        ev.type = JC_GUI_EVENT_MOUSE_WHEEL;
        ev.button = button;
        push_event(&ev);
        break;
      }
      ev.button = button == 1 ? 1 : button == 2 ? 2 : button == 3 ? 3 : 0;
      ev.type = type == 4 ? JC_GUI_EVENT_MOUSE_DOWN : JC_GUI_EVENT_MOUSE_UP;
      if (type == 4) ev.click_count = 1;
      push_event(&ev);
      break;
    }
    case 6: /* MotionNotify */ {
      XWindow w = (XWindow)e[3];
      ev.window = x11_window_id_of(w);
      if (!ev.window) return;
      ev.x = (int)(uint32_t)(e[7] & 0xffffffffL);
      ev.y = (int)(uint32_t)((e[7] >> 32) & 0xffffffffL);
      ev.state = (int)(uint32_t)(e[9] & 0xffffffffL);
      ev.type = JC_GUI_EVENT_MOUSE_MOVE;
      push_event(&ev);
      break;
    }
    case 12: /* Expose */ {
      XWindow w = (XWindow)e[3];
      ev.window = x11_window_id_of(w);
      if (!ev.window) return;
      ev.type = JC_GUI_EVENT_WINDOW_EXPOSE;
      push_event(&ev);
      break;
    }
    case 9: /* FocusIn */
    case 10: /* FocusOut */ {
      XWindow w = (XWindow)e[3];
      ev.window = x11_window_id_of(w);
      if (!ev.window) return;
      if (type == 9) g_xfocus_window = ev.window; else if (g_xfocus_window == ev.window) g_xfocus_window = 0;
      ev.type = type == 9 ? JC_GUI_EVENT_WINDOW_FOCUS_IN : JC_GUI_EVENT_WINDOW_FOCUS_OUT;
      push_event(&ev);
      break;
    }
    case 22: /* ConfigureNotify */ {
      XWindow w = (XWindow)e[4];
      int id = x11_window_id_of(w);
      if (!id) return;
      int x = (int)(uint32_t)(e[5] & 0xffffffffL);
      int y = (int)(uint32_t)((e[5] >> 32) & 0xffffffffL);
      int ww = (int)(uint32_t)(e[6] & 0xffffffffL);
      int wh = (int)(uint32_t)((e[6] >> 32) & 0xffffffffL);
      if (ww <= 0 || wh <= 0) return;
      jc_xwin *win = &g_xwins[id];
      int changed = (win->w != ww || win->h != wh || win->x != x || win->y != y);
      win->x = x; win->y = y; win->w = ww; win->h = wh;
      if (changed) {
        ev.window = id; ev.x = x; ev.y = y; ev.width = ww; ev.height = wh;
        ev.type = JC_GUI_EVENT_WINDOW_RESIZE;
        push_event(&ev);
      }
      break;
    }
    case 17: /* DestroyNotify */ {
      XWindow w = (XWindow)e[4];
      int id = x11_window_id_of(w);
      if (!id) return;
      ev.window = id; ev.type = JC_GUI_EVENT_WINDOW_CLOSE;
      push_event(&ev);
      break;
    }
    case 33: /* ClientMessage */ {
      XWindow w = (XWindow)e[3];
      int id = x11_window_id_of(w);
      if (!id) return;
      XAtom mt = (XAtom)e[4];
      XAtom data0 = (XAtom)e[6];
      if (mt && data0 == g_wm_delete) {
        ev.window = id; ev.type = JC_GUI_EVENT_WINDOW_CLOSE;
        push_event(&ev);
      }
      break;
    }
    default:
      break;
  }
}

static void x11_pump(int timeout_ms) {
  if (!g_xok || !g_xdisplay) return;
  if (p_x_flush) p_x_flush(g_xdisplay);
  if (!p_x_pending || !p_x_pending(g_xdisplay)) {
    if (timeout_ms > 0) jc_sleep_ns((uint64_t)timeout_ms * 1000000ULL);
    return;
  }
  while (p_x_pending && p_x_pending(g_xdisplay) > 0) {
    long evraw[32];
    memset(evraw, 0, sizeof evraw);
    p_x_next_event(g_xdisplay, (void *)evraw);
    x11_translate(evraw);
  }
}

static int x11_capture(uint32_t *argb, int w, int h) {
  if (!g_xok || !g_xdisplay || !p_x_get_image || !argb || w <= 0 || h <= 0) return 0;
  int sw = g_xw > 0 ? g_xw : w, sh = g_xh > 0 ? g_xh : h;
  if (w > sw) w = sw;
  if (h > sh) h = sh;
  jc_ximage *img = p_x_get_image(g_xdisplay, g_xroot, 0, 0, (unsigned)w, (unsigned)h, ~0UL, 2);
  if (!img) return 0;
  uint32_t (*get_pixel)(jc_ximage *, int, int) = NULL;
  if (img->f.get_pixel) memcpy(&get_pixel, &img->f.get_pixel, sizeof get_pixel);
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      unsigned long p = 0;
      if (get_pixel) p = (unsigned long)get_pixel(img, x, y);
      else if (img->bits_per_pixel == 32 && img->data) p = ((uint32_t *)img->data)[(size_t)y * (size_t)(img->bytes_per_line / 4) + (size_t)x];
      else if (img->bits_per_pixel == 16 && img->data) p = ((uint16_t *)img->data)[(size_t)y * (size_t)(img->bytes_per_line / 2) + (size_t)x];
      uint32_t r = 0, g = 0, b = 0;
      if (img->red_mask) {
        int rs = __builtin_ctzll((unsigned long long)img->red_mask);
        int rb = (64 - __builtin_clzll((unsigned long long)img->red_mask)) - rs;
        r = (uint32_t)((p & img->red_mask) >> rs);
        if (rb > 8) r >>= (rb - 8);
      }
      if (img->green_mask) {
        int gs = __builtin_ctzll((unsigned long long)img->green_mask);
        int gb = (64 - __builtin_clzll((unsigned long long)img->green_mask)) - gs;
        g = (uint32_t)((p & img->green_mask) >> gs);
        if (gb > 8) g >>= (gb - 8);
      }
      if (img->blue_mask) {
        int bs = __builtin_ctzll((unsigned long long)img->blue_mask);
        int bb = (64 - __builtin_clzll((unsigned long long)img->blue_mask)) - bs;
        b = (uint32_t)((p & img->blue_mask) >> bs);
        if (bb > 8) b >>= (bb - 8);
      }
      if (!img->red_mask && !img->green_mask && !img->blue_mask) {
        r = (uint32_t)((p >> 16) & 0xff); g = (uint32_t)((p >> 8) & 0xff); b = (uint32_t)(p & 0xff);
      }
      argb[(size_t)y * (size_t)w + (size_t)x] = 0xff000000u | (r << 16) | (g << 8) | b;
    }
  }
  if (p_x_destroy_image) p_x_destroy_image(img);
  return 1;
}

static int x11_init_impl(void) {
  if (!x11_open()) return 0;
  return 1;
}

static void x11_shutdown_impl(void) {
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
    if (g_xwins[i].used) {
      if (p_x_destroy_window && g_xdisplay) p_x_destroy_window(g_xdisplay, g_xwins[i].win);
      g_xwins[i].used = 0;
    }
  }
  if (g_xgc && p_x_free_gc && g_xdisplay) p_x_free_gc(g_xdisplay, g_xgc);
  g_xgc = NULL;
  if (g_xdisplay && p_x_close_display) p_x_close_display(g_xdisplay);
  g_xdisplay = NULL;
  g_xok = 0;
}

static int x11_window_create_impl(const char *title, int x, int y, int w, int h,
                                  int resizable, int undecorated) {
  if (!x11_init_impl()) return 0;
  int id = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) if (!g_xwins[i].used) { id = i; break; }
  if (!id) return 0;
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  unsigned long black = p_x_black_pixel ? (unsigned long)p_x_black_pixel(g_xdisplay, g_xscreen) : 0;
  XWindow win = p_x_create_simple_window(g_xdisplay, g_xroot, x, y, (unsigned)w, (unsigned)h,
                                         0, black, black);
  if (!win) return 0;
  jc_xwin *cw = &g_xwins[id];
  memset(cw, 0, sizeof *cw);
  cw->used = 1; cw->win = win; cw->x = x; cw->y = y; cw->w = w; cw->h = h;
  cw->resizable = resizable ? 1 : 0; cw->undecorated = undecorated ? 1 : 0;
  if (title && p_x_store_name) p_x_store_name(g_xdisplay, win, title);
  long mask = (1L << 0) | (1L << 1) | (1L << 2) | (1L << 3) | (1L << 6) |
              (1L << 15) | (1L << 17) | (1L << 21);
  if (p_x_select_input) p_x_select_input(g_xdisplay, win, mask);
  if (g_wm_delete && p_x_set_wm_protocols) p_x_set_wm_protocols(g_xdisplay, win, &g_wm_delete, 1);
  if (p_x_flush) p_x_flush(g_xdisplay);
  return id;
}

static void x11_window_set_title_impl(int id, const char *title) {
  if (!g_xok || !g_xdisplay || !p_x_store_name) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return;
  p_x_store_name(g_xdisplay, g_xwins[id].win, title ? title : "");
  if (p_x_flush) p_x_flush(g_xdisplay);
}

static void x11_window_move_impl(int id, int x, int y) {
  if (!g_xok || !g_xdisplay || !p_x_move_window) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return;
  g_xwins[id].x = x; g_xwins[id].y = y;
  p_x_move_window(g_xdisplay, g_xwins[id].win, x, y);
  if (p_x_flush) p_x_flush(g_xdisplay);
}

static void x11_window_resize_impl(int id, int w, int h) {
  if (!g_xok || !g_xdisplay || !p_x_resize_window) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return;
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  g_xwins[id].w = w; g_xwins[id].h = h;
  p_x_resize_window(g_xdisplay, g_xwins[id].win, (unsigned)w, (unsigned)h);
  if (p_x_flush) p_x_flush(g_xdisplay);
}

static void x11_window_show_impl(int id, int show) {
  if (!g_xok || !g_xdisplay) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return;
  g_xwins[id].visible = show ? 1 : 0;
  if (show && p_x_map_window) p_x_map_window(g_xdisplay, g_xwins[id].win);
  if (!show && p_x_unmap_window) p_x_unmap_window(g_xdisplay, g_xwins[id].win);
  if (show) g_xfocus_window = id;
  if (p_x_flush) p_x_flush(g_xdisplay);
}

static void x11_window_present_impl(int id, const uint32_t *argb, int w, int h) {
  if (!g_xok || !g_xdisplay || !argb || w <= 0 || h <= 0) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return;
  if (!p_x_create_image || !p_x_put_image) return;
  jc_ximage *img = p_x_create_image(g_xdisplay, g_xdefault_visual,
                                    (unsigned)(g_xdefault_depth > 0 ? g_xdefault_depth : 24),
                                    2, 0, (char *)argb, (unsigned)w, (unsigned)h, 32, 0);
  if (!img) return;
  if (p_x_put_image) p_x_put_image(g_xdisplay, g_xwins[id].win, g_xgc, img, 0, 0, 0, 0, (unsigned)w, (unsigned)h);
  /* XDestroyImage would free the caller's framebuffer; detach it first. */
  img->data = NULL;
  if (p_x_destroy_image) p_x_destroy_image(img);
  if (p_x_flush) p_x_flush(g_xdisplay);
}

static void x11_window_destroy_impl(int id) {
  if (!g_xok || !g_xdisplay) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return;
  if (p_x_destroy_window) p_x_destroy_window(g_xdisplay, g_xwins[id].win);
  if (g_xfocus_window == id) g_xfocus_window = 0;
  g_xwins[id].used = 0;
  if (p_x_flush) p_x_flush(g_xdisplay);
}

static int x11_window_geometry_impl(int id, int *x, int *y, int *w, int *h) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_xwins[id].used) return 0;
  if (x) *x = g_xwins[id].x;
  if (y) *y = g_xwins[id].y;
  if (w) *w = g_xwins[id].w;
  if (h) *h = g_xwins[id].h;
  return 1;
}

static void x11_pointer_pos_impl(int *x, int *y) {
  if (x) *x = g_xptr_x;
  if (y) *y = g_xptr_y;
}

static void x11_pointer_move_impl(int x, int y) {
  g_xptr_x = x; g_xptr_y = y;
  if (g_xok && g_xdisplay && p_x_warp_pointer) {
    p_x_warp_pointer(g_xdisplay, g_xroot, g_xroot, 0, 0, 0, 0, x, y);
    if (p_x_flush) p_x_flush(g_xdisplay);
  }
}

/* Public dispatch wrappers for X11. */
static int x11_available(void) {
  if (gui_env_disabled()) return 0;
  if (g_xok) return 1;
  /* Try a lightweight display open, closing it again if we are just probing. */
  if (!x11_open()) return 0;
  return 1;
}

#endif /* X11 */

#if defined(JC_GUI_BACKEND_COCOA)
#include <pthread.h>

/* ------------------------------------------------------------- Cocoa */
typedef void *jc_id;
typedef void *jc_sel;
typedef struct jc_cgpoint { double x, y; } jc_cgpoint;
typedef struct jc_cgsize { double w, h; } jc_cgsize;
typedef struct jc_cgrect { jc_cgpoint origin; jc_cgsize size; } jc_cgrect;

typedef void *(*objc_get_class_fn)(const char *);
typedef jc_sel (*sel_register_fn)(const char *);
typedef jc_id (*objc_alloc_class_fn)(jc_id, jc_sel);
typedef jc_id (*objc_init_fn)(jc_id, jc_sel);
typedef void (*objc_msg_void_fn)(jc_id, jc_sel);
typedef void (*objc_msg_int_fn)(jc_id, jc_sel, long);
typedef void (*objc_msg_bool_fn)(jc_id, jc_sel, int);
typedef void (*objc_msg_ptr_fn)(jc_id, jc_sel, void *);
typedef jc_id (*objc_msg_id_fn)(jc_id, jc_sel);
typedef jc_id (*objc_msg_id_ptr_fn)(jc_id, jc_sel, void *);
typedef jc_id (*objc_msg_id_cstr_fn)(jc_id, jc_sel, const char *);
typedef long (*objc_msg_long_fn)(jc_id, jc_sel);
typedef int (*objc_msg_boolret_fn)(jc_id, jc_sel);
typedef unsigned long (*objc_msg_ulong_fn)(jc_id, jc_sel);
typedef double (*objc_msg_double_fn)(jc_id, jc_sel);
typedef jc_cgpoint (*objc_msg_point_fn)(jc_id, jc_sel);
typedef jc_cgrect (*objc_msg_rect_fn)(jc_id, jc_sel);
typedef jc_id (*objc_msg_init_window_fn)(jc_id, jc_sel, jc_cgrect, unsigned long, unsigned long, int);
typedef jc_id (*objc_msg_present_fn)(jc_id, jc_sel, void *);
typedef void (*objc_msg_rect_arg_fn)(jc_id, jc_sel, jc_cgrect);
typedef jc_id (*objc_msg_event_fn)(jc_id, jc_sel, unsigned long, jc_id, const char *, int, long, int);

static void *g_objc, *g_appkit, *g_cg, *g_cf;
static jc_id g_nsapp;
static jc_id g_nsview_class, g_nswindow_class;
static int g_cocoa_inited, g_cocoa_ok;
static int g_cocoa_focus, g_cocoa_ptr_x, g_cocoa_ptr_y;
static int g_cocoa_w, g_cocoa_h, g_cocoa_dpi = 96;

static objc_get_class_fn p_objc_get_class;
static sel_register_fn p_sel_register;
static void *p_objc_msg;
static void *p_objc_msg_stret;

/* Native window table. */
typedef struct jc_cwin {
  int used;
  jc_id window;
  jc_id view;
  jc_id delegate;
  int x, y, w, h;
  int visible;
  void *cgimage;
  uint32_t *pixels;
  int pixw, pixh;
} jc_cwin;
static jc_cwin g_cwins[JC_GUI_MAX_WINDOWS + 1];

/* AppKit only permits window/event work on the process main thread.  Worker
 * threads (the AWT EDT, JavaFX timers, ...) enqueue mutations here; the main
 * thread drains them from jc_gui_main_pump during Thread.sleep and from the
 * JavaFX run loop. */
typedef enum {
  COC_TASK_CREATE, COC_TASK_TITLE, COC_TASK_MOVE, COC_TASK_RESIZE,
  COC_TASK_SHOW, COC_TASK_PRESENT, COC_TASK_DESTROY
} cocoa_task_kind;
typedef struct cocoa_task {
  cocoa_task_kind kind;
  int id, x, y, w, h, flags;
  char *title;
  uint32_t *pix;
  struct cocoa_task *next;
} cocoa_task;
static pthread_mutex_t g_cocoa_qmu = PTHREAD_MUTEX_INITIALIZER;
static cocoa_task *g_cocoa_qhead, *g_cocoa_qtail;

static int cocoa_is_main(void) { return pthread_main_np() != 0; }
static void cocoa_exec_task(cocoa_task *t);
static void cocoa_drain_tasks(void) {
  for (;;) {
    pthread_mutex_lock(&g_cocoa_qmu);
    cocoa_task *t = g_cocoa_qhead;
    if (t) {
      g_cocoa_qhead = t->next;
      if (!g_cocoa_qhead) g_cocoa_qtail = NULL;
    }
    pthread_mutex_unlock(&g_cocoa_qmu);
    if (!t) break;
    cocoa_exec_task(t);
    free(t->title);
    free(t->pix);
    free(t);
  }
}
static void cocoa_submit_task(cocoa_task *t) {
  if (!t) return;
  if (cocoa_is_main()) {
    cocoa_drain_tasks();
    cocoa_exec_task(t);
    free(t->title);
    free(t->pix);
    free(t);
  } else {
    pthread_mutex_lock(&g_cocoa_qmu);
    if (g_cocoa_qtail) g_cocoa_qtail->next = t;
    else g_cocoa_qhead = t;
    g_cocoa_qtail = t;
    pthread_mutex_unlock(&g_cocoa_qmu);
  }
}

static void *cocoa_sym(void *h, const char *name) { return jc_dl_symbol(h, name); }

static jc_sel coc_sel(const char *name) {
  return p_sel_register ? p_sel_register(name) : NULL;
}

static jc_id coc_class(const char *name) {
  return p_objc_get_class ? p_objc_get_class(name) : NULL;
}

/* objc_msgSend typed wrappers. */
#define COC_MSG(ret, fn_type, obj, selname, ...) \
  ((fn_type)p_objc_msg)((jc_id)(obj), coc_sel(selname), ##__VA_ARGS__)

static jc_id coc_msg0_id(jc_id o, const char *sel) {
  return ((objc_msg_id_fn)p_objc_msg)(o, coc_sel(sel));
}
static void coc_msg0_void(jc_id o, const char *sel) {
  ((objc_msg_void_fn)p_objc_msg)(o, coc_sel(sel));
}
static long coc_msg0_long(jc_id o, const char *sel) {
  return ((objc_msg_long_fn)p_objc_msg)(o, coc_sel(sel));
}
static int coc_msg0_bool(jc_id o, const char *sel) {
  return ((objc_msg_boolret_fn)p_objc_msg)(o, coc_sel(sel));
}
static unsigned long coc_msg0_ulong(jc_id o, const char *sel) {
  return ((objc_msg_ulong_fn)p_objc_msg)(o, coc_sel(sel));
}
static double coc_msg0_double(jc_id o, const char *sel) {
  return ((objc_msg_double_fn)p_objc_msg)(o, coc_sel(sel));
}
static jc_id coc_msg1_id(jc_id o, const char *sel, jc_id a) {
  return ((objc_msg_id_ptr_fn)p_objc_msg)(o, coc_sel(sel), a);
}
static jc_id coc_msg1_cstr(jc_id o, const char *sel, const char *a) {
  return ((objc_msg_id_cstr_fn)p_objc_msg)(o, coc_sel(sel), a);
}
static void coc_msg1_int(jc_id o, const char *sel, long a) {
  ((objc_msg_int_fn)p_objc_msg)(o, coc_sel(sel), a);
}
static void coc_msg1_bool(jc_id o, const char *sel, int a) {
  ((objc_msg_bool_fn)p_objc_msg)(o, coc_sel(sel), a);
}
static void coc_msg1_ptr(jc_id o, const char *sel, void *a) {
  ((objc_msg_ptr_fn)p_objc_msg)(o, coc_sel(sel), a);
}

static jc_cgpoint coc_msg_point(jc_id o, const char *sel) {
#if defined(__x86_64__)
  jc_cgpoint r;
  if (p_objc_msg_stret)
    ((void (*)(void *, jc_id, jc_sel))p_objc_msg_stret)(&r, o, coc_sel(sel));
  else
    r = ((objc_msg_point_fn)p_objc_msg)(o, coc_sel(sel));
  return r;
#else
  return ((objc_msg_point_fn)p_objc_msg)(o, coc_sel(sel));
#endif
}

static int cocoa_ensure_idle(void);

static void cocoa_draw_view(jc_id self, jc_sel cmd, jc_cgrect dirty) {
  (void)cmd; (void)dirty;
  int id = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_cwins[i].used && g_cwins[i].view == self) { id = i; break; }
  if (!id || !g_cwins[id].cgimage) return;
  jc_id nsctx = coc_msg0_id(coc_class("NSGraphicsContext"), "currentContext");
  if (!nsctx) return;
  void *cgctx = (void *)((uintptr_t(*)(jc_id, jc_sel))p_objc_msg)(nsctx, coc_sel("CGContext"));
  if (!cgctx) return;
  typedef void (*ctx_save_fn)(void *);
  typedef void (*ctx_restore_fn)(void *);
  typedef void (*ctx_translate_fn)(void *, double, double);
  typedef void (*ctx_scale_fn)(void *, double, double);
  typedef void (*ctx_draw_image_fn)(void *, void *, jc_cgrect);
  typedef void (*cf_release_fn)(const void *);
  static ctx_save_fn save_fn; static ctx_restore_fn restore_fn;
  static ctx_translate_fn trans_fn; static ctx_scale_fn scale_fn;
  static ctx_draw_image_fn draw_fn; static cf_release_fn rel_fn;
  if (!save_fn) {
    save_fn = (ctx_save_fn)cocoa_sym(g_cg, "CGContextSaveGState");
    restore_fn = (ctx_restore_fn)cocoa_sym(g_cg, "CGContextRestoreGState");
    trans_fn = (ctx_translate_fn)cocoa_sym(g_cg, "CGContextTranslateCTM");
    scale_fn = (ctx_scale_fn)cocoa_sym(g_cg, "CGContextScaleCTM");
    draw_fn = (ctx_draw_image_fn)cocoa_sym(g_cg, "CGContextDrawImage");
    rel_fn = (cf_release_fn)cocoa_sym(g_cf, "CFRelease");
  }
  if (!save_fn || !draw_fn) return;
  jc_cwin *cw = &g_cwins[id];
  save_fn(cgctx);
  trans_fn(cgctx, 0, (double)cw->h);
  scale_fn(cgctx, 1, -1);
  jc_cgrect rect = {{0, 0}, {(double)cw->w, (double)cw->h}};
  draw_fn(cgctx, cw->cgimage, rect);
  restore_fn(cgctx);
  if (rel_fn) rel_fn(cw->cgimage);
  cw->cgimage = NULL;
}

static int cocoa_accepts_first(jc_id self, jc_sel cmd) { (void)self; (void)cmd; return 1; }

static void cocoa_mouse_event(jc_id self, jc_sel cmd, jc_id ev, int type) {
  (void)cmd;
  int id = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_cwins[i].used && g_cwins[i].view == self) { id = i; break; }
  if (!id) return;
  jc_cgpoint pt = coc_msg_point(ev, "locationInWindow");
  jc_gui_event out;
  memset(&out, 0, sizeof out);
  out.type = type;
  out.window = id;
  out.x = (int)pt.x;
  out.y = (int)((double)g_cwins[id].h - pt.y);
  out.button = 1;
  out.click_count = type == JC_GUI_EVENT_MOUSE_DOWN ? 1 : 0;
  unsigned long flags = coc_msg0_ulong(ev, "modifierFlags");
  if (flags & (1UL << 17)) out.state |= 1;
  if (flags & (1UL << 18)) out.state |= 2;
  if (flags & (1UL << 19)) out.state |= 8;
  if (flags & (1UL << 20)) out.state |= 4;
  push_event(&out);
}

static void cocoa_mouse_down(jc_id self, jc_sel cmd, jc_id ev) { cocoa_mouse_event(self, cmd, ev, JC_GUI_EVENT_MOUSE_DOWN); }
static void cocoa_mouse_up(jc_id self, jc_sel cmd, jc_id ev) { cocoa_mouse_event(self, cmd, ev, JC_GUI_EVENT_MOUSE_UP); }
static void cocoa_mouse_move(jc_id self, jc_sel cmd, jc_id ev) { cocoa_mouse_event(self, cmd, ev, JC_GUI_EVENT_MOUSE_MOVE); }

static int cocoa_window_at_impl(int x, int y, int *rx, int *ry) {
  for (int i = JC_GUI_MAX_WINDOWS; i >= 1; i--) {
    if (!g_cwins[i].used || !g_cwins[i].visible) continue;
    jc_cwin *w = &g_cwins[i];
    if (x >= w->x && y >= w->y && x < w->x + w->w && y < w->y + w->h) {
      if (rx) *rx = x - w->x;
      if (ry) *ry = y - w->y;
      return i;
    }
  }
  return 0;
}
static int cocoa_focus_window_impl(void) {
  if (g_cocoa_focus > 0 && g_cocoa_focus <= JC_GUI_MAX_WINDOWS && g_cwins[g_cocoa_focus].used)
    return g_cocoa_focus;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_cwins[i].used && g_cwins[i].visible) return i;
  return 0;
}

static void cocoa_key_event(jc_id self, jc_sel cmd, jc_id ev, int down) {
  (void)cmd;
  int id = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_cwins[i].used && g_cwins[i].view == self) { id = i; break; }
  if (!id) return;
  jc_gui_event out;
  memset(&out, 0, sizeof out);
  out.window = id;
  out.type = down ? JC_GUI_EVENT_KEY_DOWN : JC_GUI_EVENT_KEY_UP;
  unsigned long keycode = coc_msg0_ulong(ev, "keyCode");
  int vk = (int)keycode;
  /* macOS virtual key codes for letters/numbers are not ASCII; map basics. */
  switch (keycode) {
    case 36: vk = 10; break; case 51: vk = 8; break; case 48: vk = 9; break;
    case 53: vk = 27; break; case 49: vk = 32; break; case 117: vk = 127; break;
    case 123: vk = 37; break; case 124: vk = 39; break; case 125: vk = 40; break;
    case 126: vk = 38; break; case 115: vk = 36; break; case 119: vk = 35; break;
    case 121: vk = 34; break; case 116: vk = 33; break;
    case 0: vk = 'A'; break; case 1: vk = 'S'; break; case 2: vk = 'D'; break;
    case 3: vk = 'F'; break; case 4: vk = 'H'; break; case 5: vk = 'G'; break;
    case 6: vk = 'Z'; break; case 7: vk = 'X'; break; case 8: vk = 'C'; break;
    case 9: vk = 'V'; break; case 11: vk = 'B'; break; case 12: vk = 'Q'; break;
    case 13: vk = 'W'; break; case 14: vk = 'E'; break; case 15: vk = 'R'; break;
    case 16: vk = 'Y'; break; case 17: vk = 'T'; break;
    case 18: vk = '1'; break; case 19: vk = '2'; break; case 20: vk = '3'; break;
    case 21: vk = '4'; break; case 23: vk = '5'; break; case 22: vk = '6'; break;
    case 26: vk = '7'; break; case 28: vk = '8'; break; case 25: vk = '9'; break;
    case 29: vk = '0'; break;
    default: break;
  }
  out.keycode = map_vk(vk, 0);
  jc_id chars = coc_msg0_id(ev, "characters");
  if (chars) {
    const char *utf8 = (const char *)((const char *(*)(jc_id, jc_sel))p_objc_msg)(chars, coc_sel("UTF8String"));
    if (utf8 && utf8[0]) out.codepoint = (unsigned char)utf8[0];
  }
  if (!out.codepoint && out.keycode >= 32 && out.keycode < 127) out.codepoint = (uint32_t)out.keycode;
  unsigned long flags = coc_msg0_ulong(ev, "modifierFlags");
  if (flags & (1UL << 17)) out.state |= 1;
  if (flags & (1UL << 18)) out.state |= 2;
  if (flags & (1UL << 19)) out.state |= 8;
  if (flags & (1UL << 20)) out.state |= 4;
  push_event(&out);
  if (down && out.codepoint >= 32) {
    jc_gui_event ce = out; ce.type = JC_GUI_EVENT_CHAR; push_event(&ce);
  }
}

static void cocoa_key_down(jc_id self, jc_sel cmd, jc_id ev) { cocoa_key_event(self, cmd, ev, 1); }
static void cocoa_key_up(jc_id self, jc_sel cmd, jc_id ev) { cocoa_key_event(self, cmd, ev, 0); }

static int cocoa_window_should_close(jc_id self, jc_sel cmd, jc_id sender) {
  (void)cmd; (void)sender;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_cwins[i].used && g_cwins[i].delegate == self) {
      jc_gui_event ev; memset(&ev, 0, sizeof ev);
      ev.type = JC_GUI_EVENT_WINDOW_CLOSE; ev.window = i;
      push_event(&ev);
      return 0; /* AWT/FX runtime decides whether to hide/dispose */
    }
  return 1;
}

static void cocoa_window_resized(jc_id self, jc_sel cmd, jc_id note) {
  (void)cmd; (void)note;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) {
    if (g_cwins[i].used && g_cwins[i].delegate == self) {
      jc_id frame = coc_msg0_id(g_cwins[i].window, "frame");
      (void)frame;
      jc_gui_event ev; memset(&ev, 0, sizeof ev);
      ev.type = JC_GUI_EVENT_WINDOW_RESIZE; ev.window = i;
      ev.width = g_cwins[i].w; ev.height = g_cwins[i].h;
      push_event(&ev);
      break;
    }
  }
}

static void cocoa_register_view_class(void) {
  static int done = 0;
  if (done) return;
  done = 1;
  typedef jc_id (*class_fn)(jc_id, jc_id, const char *);
  typedef int (*add_method_fn)(jc_id, jc_sel, void *, const char *);
  typedef void (*reg_pair_fn)(jc_id);
  class_fn alloc = (class_fn)cocoa_sym(g_objc, "objc_allocateClassPair");
  add_method_fn add = (add_method_fn)cocoa_sym(g_objc, "class_addMethod");
  reg_pair_fn reg = (reg_pair_fn)cocoa_sym(g_objc, "objc_registerClassPair");
  if (!alloc || !add || !reg) return;
  jc_id nsview = coc_class("NSView");
  jc_id cls = alloc(nsview, "JCView", 0);
  if (cls) {
    add(cls, coc_sel("drawRect:"), (void *)cocoa_draw_view, "v@:{CGRect={CGPoint=dd}{CGSize=dd}}");
    add(cls, coc_sel("acceptsFirstResponder"), (void *)cocoa_accepts_first, "c@:");
    add(cls, coc_sel("mouseDown:"), (void *)cocoa_mouse_down, "v@:@");
    add(cls, coc_sel("mouseUp:"), (void *)cocoa_mouse_up, "v@:@");
    add(cls, coc_sel("mouseDragged:"), (void *)cocoa_mouse_move, "v@:@");
    add(cls, coc_sel("mouseMoved:"), (void *)cocoa_mouse_move, "v@:@");
    add(cls, coc_sel("keyDown:"), (void *)cocoa_key_down, "v@:@");
    add(cls, coc_sel("keyUp:"), (void *)cocoa_key_up, "v@:@");
    reg(cls);
    g_nsview_class = cls;
  }
  jc_id nsobj = coc_class("NSObject");
  jc_id dcls = alloc(nsobj, "JCWindowDelegate", 0);
  if (dcls) {
    add(dcls, coc_sel("windowShouldClose:"), (void *)cocoa_window_should_close, "c@:@");
    add(dcls, coc_sel("windowDidResize:"), (void *)cocoa_window_resized, "v@:@");
    reg(dcls);
    g_nswindow_class = dcls;
  }
}

static int cocoa_open(void) {
  if (g_cocoa_inited) return g_cocoa_ok;
  if (!cocoa_is_main()) return 0;
  g_cocoa_inited = 1;
  if (gui_env_disabled()) return 0;
  g_objc = jc_dl_open("/usr/lib/libobjc.A.dylib");
  if (!g_objc) g_objc = jc_dl_open("/usr/lib/libobjc.dylib");
  if (!g_objc) g_objc = jc_dl_open(NULL);
  g_cg = jc_dl_open("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics");
  g_cf = jc_dl_open("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation");
  g_appkit = jc_dl_open("/System/Library/Frameworks/AppKit.framework/AppKit");
  if (!g_objc || !g_cg || !g_cf || !g_appkit) return 0;
  p_objc_get_class = (objc_get_class_fn)cocoa_sym(g_objc, "objc_getClass");
  p_sel_register = (sel_register_fn)cocoa_sym(g_objc, "sel_registerName");
  p_objc_msg = cocoa_sym(g_objc, "objc_msgSend");
#if defined(__x86_64__)
  p_objc_msg_stret = cocoa_sym(g_objc, "objc_msgSend_stret");
#endif
  if (!p_objc_get_class || !p_sel_register || !p_objc_msg) return 0;
  jc_id appcls = coc_class("NSApplication");
  if (!appcls) return 0;
  g_nsapp = coc_msg0_id(appcls, "sharedApplication");
  if (!g_nsapp) return 0;
  coc_msg1_int(g_nsapp, "setActivationPolicy:", 0);
  coc_msg0_void(g_nsapp, "finishLaunching");
  /* Query main screen size/DPI through CoreGraphics display APIs. */
  uint32_t main_display = 0;
  uint32_t (*main_display_fn)(void) = (uint32_t (*)(void))cocoa_sym(g_cg, "CGMainDisplayID");
  if (main_display_fn) main_display = main_display_fn();
  jc_cgrect (*bounds_fn)(uint32_t) = (jc_cgrect (*)(uint32_t))cocoa_sym(g_cg, "CGDisplayBounds");
  if (bounds_fn) {
    jc_cgrect b = bounds_fn(main_display);
    g_cocoa_w = (int)b.size.w; g_cocoa_h = (int)b.size.h;
  }
  if (g_cocoa_w <= 0) g_cocoa_w = 1440;
  if (g_cocoa_h <= 0) g_cocoa_h = 900;
  g_cocoa_dpi = 96;
  cocoa_register_view_class();
  g_cocoa_ok = 1;
  return 1;
}

static int cocoa_available(void) {
  if (gui_env_disabled()) return 0;
  if (g_cocoa_ok) return 1;
  return cocoa_open();
}

static int cocoa_init_impl(void) { return cocoa_open(); }

static jc_id cocoa_nsstring(const char *s) {
  jc_id cls = coc_class("NSString");
  if (!cls) return NULL;
  return coc_msg1_cstr(cls, "stringWithUTF8String:", s ? s : "");
}

static void cocoa_provider_release(void *info, const void *data, size_t size) {
  (void)data; (void)size; free(info);
}

static void cocoa_present_direct(int id, uint32_t *pixels, int w, int h) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) { free(pixels); return; }
  if (!g_cocoa_ok || !pixels || w <= 0 || h <= 0) { free(pixels); return; }
  /* Keep the latest window framebuffer for screen readback.  macOS may deny
   * CGDisplayCreateImage in headless/CI sessions; Robot capture then composites
   * the process's own visible windows from these buffers. */
  jc_cwin *cw = &g_cwins[id];
  uint32_t *snap = (uint32_t *)malloc((size_t)w * (size_t)h * sizeof(uint32_t));
  if (snap) {
    memcpy(snap, pixels, (size_t)w * (size_t)h * sizeof(uint32_t));
    free(cw->pixels);
    cw->pixels = snap;
    cw->pixw = w;
    cw->pixh = h;
  }
  typedef void *(*provider_fn)(void *, const void *, size_t, void (*)(void *, const void *, size_t));
  typedef void *(*image_fn)(size_t, size_t, size_t, size_t, size_t, void *, uint32_t, void *, const void *, int, int);
  typedef void *(*cs_create_fn)(void);
  typedef void (*cf_release_fn)(const void *);
  static provider_fn provf; static image_fn imgf; static cs_create_fn csf; static cf_release_fn cfrel;
  if (!provf) {
    provf = (provider_fn)cocoa_sym(g_cg, "CGDataProviderCreateWithData");
    imgf = (image_fn)cocoa_sym(g_cg, "CGImageCreate");
    csf = (cs_create_fn)cocoa_sym(g_cg, "CGColorSpaceCreateDeviceRGB");
    cfrel = (cf_release_fn)cocoa_sym(g_cf, "CFRelease");
  }
  if (!provf || !imgf || !csf || !cfrel) { free(pixels); return; }
  void *cs = csf();
  if (!cs) { free(pixels); return; }
  void *provider = provf(pixels, pixels, (size_t)w * (size_t)h * 4, cocoa_provider_release);
  if (!provider) { cfrel(cs); free(pixels); return; }
  void *image = imgf((size_t)w, (size_t)h, 8, 32, (size_t)w * 4, cs, 8194u,
                     provider, NULL, 0, 0);
  cfrel(provider);
  cfrel(cs);
  if (!image) return;
  if (cw->view) {
    jc_id layer = coc_msg0_id(cw->view, "layer");
    if (layer) {
      coc_msg1_ptr(layer, "setContents:", image);
      coc_msg0_void(layer, "setNeedsDisplay");
    }
    coc_msg1_bool(cw->view, "setNeedsDisplay:", 1);
    coc_msg0_void(cw->view, "displayIfNeeded");
  }
  /* The layer retains its contents; release our reference after uploading. */
  cfrel(image);
}

static void cocoa_destroy_direct(int id) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  if (g_cocoa_ok && g_cwins[id].window) {
    coc_msg1_id(g_cwins[id].window, "orderOut:", NULL);
    coc_msg0_void(g_cwins[id].window, "close");
  }
  free(g_cwins[id].pixels);
  g_cwins[id].pixels = NULL;
  g_cwins[id].pixw = 0;
  g_cwins[id].pixh = 0;
  g_cwins[id].used = 0;
}

static void cocoa_exec_task(cocoa_task *t) {
  if (!t || !g_cocoa_ok) return;
  if (t->id <= 0 || t->id > JC_GUI_MAX_WINDOWS || !g_cwins[t->id].used) return;
  jc_cwin *cw = &g_cwins[t->id];
  switch (t->kind) {
    case COC_TASK_CREATE: {
      jc_id wincls = coc_class("NSWindow");
      if (!wincls) break;
      unsigned long style = (t->flags & 2) ? 0 : (1UL | 2UL | 4UL | ((t->flags & 1) ? 8UL : 0UL));
      jc_cgrect rect = {{(double)t->x, (double)t->y}, {(double)t->w, (double)t->h}};
      jc_id win = ((objc_msg_init_window_fn)p_objc_msg)(coc_msg0_id(wincls, "alloc"),
          coc_sel("initWithContentRect:styleMask:backing:defer:"), rect, style, 2, 0);
      if (!win) break;
      jc_id ns_title = cocoa_nsstring(t->title ? t->title : "");
      if (ns_title) coc_msg1_id(win, "setTitle:", ns_title);
      coc_msg1_bool(win, "setReleasedWhenClosed:", 0);
      jc_id view = NULL;
      jc_cgrect view_rect = {{0, 0}, {(double)t->w, (double)t->h}};
      if (g_nsview_class) view = ((jc_id (*)(jc_id, jc_sel, jc_cgrect))p_objc_msg)(
          coc_msg0_id(g_nsview_class, "alloc"), coc_sel("initWithFrame:"), view_rect);
      if (view) {
        coc_msg1_id(win, "setContentView:", view);
        coc_msg1_bool(view, "setWantsLayer:", 1);
        coc_msg1_id(win, "makeFirstResponder:", view);
      }
      jc_id delegate = g_nswindow_class ? coc_msg0_id(coc_msg0_id(g_nswindow_class, "alloc"), "init") : NULL;
      if (delegate) coc_msg1_id(win, "setDelegate:", delegate);
      cw->window = win; cw->view = view; cw->delegate = delegate;
      break;
    }
    case COC_TASK_TITLE: {
      jc_id ns_title = cocoa_nsstring(t->title ? t->title : "");
      if (ns_title && cw->window) coc_msg1_id(cw->window, "setTitle:", ns_title);
      break;
    }
    case COC_TASK_MOVE: {
      cw->x = t->x; cw->y = t->y;
      jc_cgpoint pt = {(double)t->x, (double)((double)g_cocoa_h - t->y - cw->h)};
      ((void (*)(jc_id, jc_sel, jc_cgpoint))p_objc_msg)(cw->window,
          coc_sel("setFrameOrigin:"), pt);
      break;
    }
    case COC_TASK_RESIZE: {
      if (t->w < 1) t->w = 1; if (t->h < 1) t->h = 1;
      cw->w = t->w; cw->h = t->h;
      jc_cgrect frame = {{0, 0}, {(double)t->w, (double)t->h}};
      ((void (*)(jc_id, jc_sel, jc_cgsize))p_objc_msg)(cw->window,
          coc_sel("setContentSize:"), frame.size);
      break;
    }
    case COC_TASK_SHOW: {
      cw->visible = t->flags ? 1 : 0;
      if (t->flags) {
        g_cocoa_focus = t->id;
        ((void (*)(jc_id, jc_sel, jc_id))p_objc_msg)(cw->window,
            coc_sel("makeKeyAndOrderFront:"), cw->view);
        coc_msg1_bool(g_nsapp, "activateIgnoringOtherApps:", 1);
      } else {
        ((void (*)(jc_id, jc_sel, jc_id))p_objc_msg)(cw->window,
            coc_sel("orderOut:"), NULL);
      }
      break;
    }
    case COC_TASK_PRESENT: {
      uint32_t *pix = t->pix;
      t->pix = NULL;
      cocoa_present_direct(t->id, pix, t->w, t->h);
      break;
    }
    case COC_TASK_DESTROY:
      cocoa_destroy_direct(t->id);
      break;
  }
}

static int cocoa_window_create_impl(const char *title, int x, int y, int w, int h,
                                    int resizable, int undecorated) {
  if (!cocoa_open()) return 0;
  int id = 0;
  pthread_mutex_lock(&g_cocoa_qmu);
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) if (!g_cwins[i].used) { id = i; break; }
  if (id) {
    memset(&g_cwins[id], 0, sizeof g_cwins[id]);
    g_cwins[id].used = 1;
    g_cwins[id].x = x; g_cwins[id].y = y; g_cwins[id].w = w; g_cwins[id].h = h;
  }
  pthread_mutex_unlock(&g_cocoa_qmu);
  if (!id) return 0;
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) { g_cwins[id].used = 0; return 0; }
  t->kind = COC_TASK_CREATE; t->id = id; t->x = x; t->y = y; t->w = w; t->h = h;
  t->flags = (resizable ? 1 : 0) | (undecorated ? 2 : 0);
  t->title = title ? strdup(title) : NULL;
  cocoa_submit_task(t);
  return id;
}

static void cocoa_window_set_title_impl(int id, const char *title) {
  if (!g_cocoa_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) return;
  t->kind = COC_TASK_TITLE; t->id = id; t->title = title ? strdup(title) : NULL;
  cocoa_submit_task(t);
}

static void cocoa_window_move_impl(int id, int x, int y) {
  if (!g_cocoa_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) return;
  t->kind = COC_TASK_MOVE; t->id = id; t->x = x; t->y = y;
  cocoa_submit_task(t);
}

static void cocoa_window_resize_impl(int id, int w, int h) {
  if (!g_cocoa_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) return;
  t->kind = COC_TASK_RESIZE; t->id = id; t->w = w; t->h = h;
  cocoa_submit_task(t);
}

static void cocoa_window_show_impl(int id, int show) {
  if (!g_cocoa_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) return;
  t->kind = COC_TASK_SHOW; t->id = id; t->flags = show ? 1 : 0;
  cocoa_submit_task(t);
}

static void cocoa_window_present_impl(int id, const uint32_t *argb, int w, int h) {
  if (!g_cocoa_ok || !argb || w <= 0 || h <= 0) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  size_t n = (size_t)w * (size_t)h;
  uint32_t *copy = (uint32_t *)malloc(n * sizeof(uint32_t));
  if (!copy) return;
  memcpy(copy, argb, n * sizeof(uint32_t));
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) { free(copy); return; }
  t->kind = COC_TASK_PRESENT; t->id = id; t->w = w; t->h = h; t->pix = copy;
  cocoa_submit_task(t);
}

static void cocoa_window_destroy_impl(int id) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return;
  cocoa_task *t = (cocoa_task *)calloc(1, sizeof *t);
  if (!t) return;
  t->kind = COC_TASK_DESTROY; t->id = id;
  cocoa_submit_task(t);
}

static int cocoa_window_geometry_impl(int id, int *x, int *y, int *w, int *h) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_cwins[id].used) return 0;
  if (x) *x = g_cwins[id].x;
  if (y) *y = g_cwins[id].y;
  if (w) *w = g_cwins[id].w;
  if (h) *h = g_cwins[id].h;
  return 1;
}

static int cocoa_capture(uint32_t *argb, int w, int h) {
  if (!g_cocoa_ok || !argb || w <= 0 || h <= 0) return 0;
  typedef void *(*display_image_fn)(uint32_t);
  typedef void *(*cs_create_fn)(void);
  typedef void *(*bitmap_ctx_fn)(void *, size_t, size_t, size_t, size_t, void *, uint32_t);
  typedef void (*draw_image_fn)(void *, void *, jc_cgrect);
  typedef void (*ctx_release_fn)(void *);
  typedef void (*cf_release_fn)(const void *);
  typedef uint32_t (*main_display_fn)(void);
  display_image_fn dimg = (display_image_fn)cocoa_sym(g_cg, "CGDisplayCreateImage");
  main_display_fn maind = (main_display_fn)cocoa_sym(g_cg, "CGMainDisplayID");
  cs_create_fn csf = (cs_create_fn)cocoa_sym(g_cg, "CGColorSpaceCreateDeviceRGB");
  bitmap_ctx_fn bmpf = (bitmap_ctx_fn)cocoa_sym(g_cg, "CGBitmapContextCreate");
  draw_image_fn drawf = (draw_image_fn)cocoa_sym(g_cg, "CGContextDrawImage");
  ctx_release_fn relctx = (ctx_release_fn)cocoa_sym(g_cg, "CGContextRelease");
  cf_release_fn cfrel = (cf_release_fn)cocoa_sym(g_cf, "CFRelease");
  memset(argb, 0, (size_t)w * (size_t)h * 4);
  int captured = 0;
  if (dimg && maind && csf && bmpf && drawf && relctx) {
    void *img = dimg(maind());
    if (img) {
      void *cs = csf();
      if (cs) {
        void *ctx = bmpf(argb, (size_t)w, (size_t)h, 8, (size_t)w * 4, cs, 8194u);
        if (ctx) {
          jc_cgrect r = {{0, 0}, {(double)w, (double)h}};
          drawf(ctx, img, r);
          relctx(ctx);
          captured = 1;
        }
        if (cfrel) cfrel(cs);
      }
      if (cfrel) cfrel(img);
    }
  }
  /* Composite this process's visible native windows.  This both makes capture
   * deterministic when display capture is denied and keeps the presented
   * framebuffer visible over a blank/desktop-only capture. */
  for (int id = 1; id <= JC_GUI_MAX_WINDOWS; id++) {
    jc_cwin *cw = &g_cwins[id];
    if (!cw->used || !cw->visible || !cw->pixels || cw->pixw <= 0 || cw->pixh <= 0) continue;
    for (int y = 0; y < cw->pixh; y++) {
      int sy = cw->y + y;
      if (sy < 0 || sy >= h) continue;
      for (int x = 0; x < cw->pixw; x++) {
        int sx = cw->x + x;
        if (sx < 0 || sx >= w) continue;
        uint32_t p = cw->pixels[(size_t)y * (size_t)cw->pixw + (size_t)x];
        argb[(size_t)sy * (size_t)w + (size_t)sx] = 0xff000000u | (p & 0x00ffffffu);
      }
    }
    captured = 1;
  }
  for (size_t i = 0; i < (size_t)w * (size_t)h; i++) argb[i] |= 0xff000000u;
  return captured;
}

static void cocoa_pump(int timeout_ms) {
  if (!g_cocoa_ok || !cocoa_is_main()) return;
  cocoa_drain_tasks();
  /* Pull one pending event at a time; delegate/view callbacks push into queue. */
  typedef jc_id (*next_event_fn)(jc_id, jc_sel, unsigned long, jc_id, jc_id, int);
  typedef void (*send_event_fn)(jc_id, jc_sel, jc_id);
  next_event_fn next = (next_event_fn)p_objc_msg;
  send_event_fn send = (send_event_fn)p_objc_msg;
  jc_id datems = coc_class("NSDate");
  jc_id distant = datems ? coc_msg0_id(datems, "distantPast") : NULL;
  jc_id mode = cocoa_nsstring("kCFRunLoopDefaultMode");
  jc_id ev = next(g_nsapp, coc_sel("nextEventMatchingMask:untilDate:inMode:dequeue:"),
                  ~0UL, distant, mode, 1);
  if (ev) {
    jc_id win = coc_msg0_id(ev, "window");
    int wid = 0;
    if (win) {
      for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
        if (g_cwins[i].used && g_cwins[i].window == win) { wid = i; break; }
    }
    if (wid) {
      long type = coc_msg0_long(ev, "type");
      if (type == 5 || type == 6) { /* mouseMoved / dragged */
        jc_cgpoint pt = coc_msg_point(ev, "locationInWindow");
        jc_gui_event out; memset(&out, 0, sizeof out);
        out.type = JC_GUI_EVENT_MOUSE_MOVE; out.window = wid;
        out.x = (int)pt.x; out.y = (int)((double)g_cwins[wid].h - pt.y);
        push_event(&out);
      }
    }
    send(g_nsapp, coc_sel("sendEvent:"), ev);
  } else if (timeout_ms > 0) {
    jc_sleep_ns((uint64_t)timeout_ms * 1000000ULL);
  }
}

static void cocoa_shutdown_impl(void) {
  if (cocoa_is_main()) cocoa_drain_tasks();
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_cwins[i].used) cocoa_destroy_direct(i);
  g_cocoa_ok = 0;
}

static void cocoa_pointer_pos_impl(int *x, int *y) { if (x) *x = g_cocoa_ptr_x; if (y) *y = g_cocoa_ptr_y; }
static void cocoa_pointer_move_impl(int x, int y) { g_cocoa_ptr_x = x; g_cocoa_ptr_y = y; }

#endif /* COCOA */

#if defined(JC_GUI_BACKEND_WIN32)
#include <windows.h>

/* ------------------------------------------------------------- Win32 */
typedef ATOM (WINAPI *reg_class_fn)(const WNDCLASSA *);
typedef HWND (WINAPI *create_window_fn)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
typedef LRESULT (WINAPI *def_window_proc_fn)(HWND, UINT, WPARAM, LPARAM);
typedef BOOL (WINAPI *show_window_fn)(HWND, int);
typedef BOOL (WINAPI *update_window_fn)(HWND);
typedef BOOL (WINAPI *destroy_window_fn)(HWND);
typedef BOOL (WINAPI *set_window_text_fn)(HWND, LPCSTR);
typedef BOOL (WINAPI *move_window_fn)(HWND, int, int, int, int, BOOL);
typedef BOOL (WINAPI *peek_message_fn)(LPMSG, HWND, UINT, UINT, UINT);
typedef BOOL (WINAPI *translate_fn)(const MSG *);
typedef LRESULT (WINAPI *dispatch_fn)(const MSG *);
typedef BOOL (WINAPI *get_window_rect_fn)(HWND, LPRECT);
typedef BOOL (WINAPI *adjust_rect_fn)(LPRECT, DWORD, BOOL);
typedef HDC (WINAPI *get_dc_fn)(HWND);
typedef int (WINAPI *release_dc_fn)(HWND, HDC);
typedef HDC (WINAPI *begin_paint_fn)(HWND, PAINTSTRUCT *);
typedef BOOL (WINAPI *end_paint_fn)(HWND, const PAINTSTRUCT *);
typedef BOOL (WINAPI *invalidate_rect_fn)(HWND, const RECT *, BOOL);
typedef int (WINAPI *stretch_dibits_fn)(HDC, int, int, int, int, int, int, int, int, const void *, const BITMAPINFO *, UINT, DWORD);
typedef int (WINAPI *get_system_metrics_fn)(int);
typedef BOOL (WINAPI *set_cursor_pos_fn)(int, int);
typedef BOOL (WINAPI *get_cursor_pos_fn)(LPPOINT);
typedef HDC (WINAPI *create_compatible_dc_fn)(HDC);
typedef HBITMAP (WINAPI *create_compatible_bitmap_fn)(HDC, int, int);
typedef HGDIOBJ (WINAPI *select_object_fn)(HDC, HGDIOBJ);
typedef BOOL (WINAPI *bitblt_fn)(HDC, int, int, int, int, HDC, int, int, DWORD);
typedef BOOL (WINAPI *delete_object_fn)(HGDIOBJ);
typedef BOOL (WINAPI *delete_dc_fn)(HDC);
typedef int (WINAPI *get_dibits_fn)(HDC, HBITMAP, UINT, UINT, LPVOID, const BITMAPINFO *, UINT);
typedef HMODULE (WINAPI *load_lib_fn)(LPCSTR);
typedef FARPROC (WINAPI *get_proc_fn)(HMODULE, LPCSTR);

static void *g_wuser, *g_wgdi;
static int g_win_inited, g_win_ok;
static int g_win_w, g_win_h, g_win_dpi = 96;
static int g_win_focus;
static int g_win_ptr_x, g_win_ptr_y;

static reg_class_fn p_reg_class;
static create_window_fn p_create_window;
static def_window_proc_fn p_def_window_proc;
static show_window_fn p_show_window;
static update_window_fn p_update_window;
static destroy_window_fn p_destroy_window;
static set_window_text_fn p_set_window_text;
static move_window_fn p_move_window;
static peek_message_fn p_peek_message;
static translate_fn p_translate;
static dispatch_fn p_dispatch;
static get_window_rect_fn p_get_window_rect;
static adjust_rect_fn p_adjust_rect;
static get_dc_fn p_get_dc;
static release_dc_fn p_release_dc;
static begin_paint_fn p_begin_paint;
static end_paint_fn p_end_paint;
static invalidate_rect_fn p_invalidate_rect;
static stretch_dibits_fn p_stretch_dibits;
static get_system_metrics_fn p_get_system_metrics;
static set_cursor_pos_fn p_set_cursor_pos;
static get_cursor_pos_fn p_get_cursor_pos;
static create_compatible_dc_fn p_create_compatible_dc;
static create_compatible_bitmap_fn p_create_compatible_bitmap;
static select_object_fn p_select_object;
static bitblt_fn p_bitblt;
static delete_object_fn p_delete_object;
static delete_dc_fn p_delete_dc;
static get_dibits_fn p_get_dibits;

typedef struct jc_wwin {
  int used, visible;
  HWND hwnd;
  int x, y, w, h;
  int resizable, undecorated;
} jc_wwin;
static jc_wwin g_wwins[JC_GUI_MAX_WINDOWS + 1];

static void *wsym(void *h, const char *name) { return jc_dl_symbol(h, name); }

static LRESULT CALLBACK jc_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  int id = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_wwins[i].used && g_wwins[i].hwnd == hwnd) { id = i; break; }
  jc_gui_event ev; memset(&ev, 0, sizeof ev);
  ev.window = id;
  switch (msg) {
    case WM_CLOSE: ev.type = JC_GUI_EVENT_WINDOW_CLOSE; push_event(&ev); return 0;
    case WM_SIZE:
      if (id) {
        int w = (int)LOWORD(lp), h = (int)HIWORD(lp);
        if (w > 0 && h > 0 && (g_wwins[id].w != w || g_wwins[id].h != h)) {
          g_wwins[id].w = w; g_wwins[id].h = h;
          ev.type = JC_GUI_EVENT_WINDOW_RESIZE; ev.width = w; ev.height = h;
          push_event(&ev);
        }
      }
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      if (p_begin_paint) p_begin_paint(hwnd, &ps);
      if (id) { ev.type = JC_GUI_EVENT_WINDOW_EXPOSE; push_event(&ev); }
      if (p_end_paint) p_end_paint(hwnd, &ps);
      return 0;
    }
    case WM_SETFOCUS:
      g_win_focus = id; ev.type = JC_GUI_EVENT_WINDOW_FOCUS_IN; push_event(&ev); return 0;
    case WM_KILLFOCUS:
      if (g_win_focus == id) g_win_focus = 0;
      ev.type = JC_GUI_EVENT_WINDOW_FOCUS_OUT; push_event(&ev); return 0;
    case WM_MOUSEMOVE:
      ev.type = JC_GUI_EVENT_MOUSE_MOVE; ev.x = (int)(short)LOWORD(lp); ev.y = (int)(short)HIWORD(lp);
      ev.state = (wp & MK_SHIFT) ? 1 : 0; if (wp & MK_CONTROL) ev.state |= 2;
      push_event(&ev); return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: {
      int down = msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN;
      ev.type = down ? JC_GUI_EVENT_MOUSE_DOWN : JC_GUI_EVENT_MOUSE_UP;
      ev.x = (int)(short)LOWORD(lp); ev.y = (int)(short)HIWORD(lp);
      ev.button = (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) ? 1 :
                  (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) ? 3 : 2;
      if (down) ev.click_count = 1;
      push_event(&ev); return 0;
    }
    case WM_KEYDOWN: case WM_KEYUP:
      ev.type = msg == WM_KEYDOWN ? JC_GUI_EVENT_KEY_DOWN : JC_GUI_EVENT_KEY_UP;
      ev.keycode = map_vk((int)wp, (int)wp);
      push_event(&ev); return 0;
    case WM_CHAR:
      ev.type = JC_GUI_EVENT_CHAR; ev.codepoint = (uint32_t)wp; push_event(&ev); return 0;
    case WM_DESTROY:
      if (id) { ev.type = JC_GUI_EVENT_WINDOW_CLOSE; push_event(&ev); }
      return 0;
    default: break;
  }
  return p_def_window_proc ? p_def_window_proc(hwnd, msg, wp, lp) : 0;
}

static int win32_open(void) {
  if (g_win_inited) return g_win_ok;
  g_win_inited = 1;
  if (gui_env_disabled()) return 0;
  HMODULE u = GetModuleHandleA("user32.dll"); if (!u) u = LoadLibraryA("user32.dll");
  HMODULE g = GetModuleHandleA("gdi32.dll"); if (!g) g = LoadLibraryA("gdi32.dll");
  if (!u || !g) return 0;
  g_wuser = u; g_wgdi = g;
#define WS(name, var) var = (void *)GetProcAddress(u, name); if (!var) return 0
  WS("RegisterClassA", p_reg_class); WS("CreateWindowExA", p_create_window);
  WS("DefWindowProcA", p_def_window_proc); WS("ShowWindow", p_show_window);
  WS("UpdateWindow", p_update_window); WS("DestroyWindow", p_destroy_window);
  WS("SetWindowTextA", p_set_window_text); WS("MoveWindow", p_move_window);
  WS("PeekMessageA", p_peek_message); WS("TranslateMessage", p_translate);
  WS("DispatchMessageA", p_dispatch); WS("GetWindowRect", p_get_window_rect);
  WS("AdjustWindowRect", p_adjust_rect); WS("GetDC", p_get_dc);
  WS("ReleaseDC", p_release_dc); WS("BeginPaint", p_begin_paint);
  WS("EndPaint", p_end_paint); WS("InvalidateRect", p_invalidate_rect);
  WS("StretchDIBits", p_stretch_dibits); WS("GetSystemMetrics", p_get_system_metrics);
  WS("SetCursorPos", p_set_cursor_pos); WS("GetCursorPos", p_get_cursor_pos);
#undef WS
#define WG(name, var) var = (void *)GetProcAddress(g, name); if (!var) return 0
  WG("CreateCompatibleDC", p_create_compatible_dc);
  WG("CreateCompatibleBitmap", p_create_compatible_bitmap);
  WG("SelectObject", p_select_object); WG("BitBlt", p_bitblt);
  WG("DeleteObject", p_delete_object); WG("DeleteDC", p_delete_dc);
  WG("GetDIBits", p_get_dibits);
#undef WG
  WNDCLASSA wc; memset(&wc, 0, sizeof wc);
  wc.lpfnWndProc = jc_wnd_proc; wc.hInstance = GetModuleHandleA(NULL);
  wc.lpszClassName = "JCWindow"; wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
  if (!p_reg_class(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 0;
  g_win_w = p_get_system_metrics(SM_CXSCREEN);
  g_win_h = p_get_system_metrics(SM_CYSCREEN);
  if (g_win_w <= 0) g_win_w = 1024;
  if (g_win_h <= 0) g_win_h = 768;
  g_win_dpi = 96;
  g_win_ok = 1;
  return 1;
}

static int win32_available(void) { return gui_env_disabled() ? 0 : win32_open(); }
static int win32_init_impl(void) { return win32_open(); }

static int win32_window_create_impl(const char *title, int x, int y, int w, int h,
                                    int resizable, int undecorated) {
  if (!win32_open()) return 0;
  int id = 0;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++) if (!g_wwins[i].used) { id = i; break; }
  if (!id) return 0;
  DWORD style = WS_POPUP;
  if (!undecorated) style |= WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  if (resizable) style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
  RECT rc = {0, 0, w, h};
  if (p_adjust_rect) p_adjust_rect(&rc, style, FALSE);
  HWND hwnd = p_create_window(0, "JCWindow", title ? title : "", style,
                              x, y, rc.right - rc.left, rc.bottom - rc.top,
                              NULL, NULL, GetModuleHandleA(NULL), NULL);
  if (!hwnd) return 0;
  jc_wwin *cw = &g_wwins[id];
  memset(cw, 0, sizeof *cw);
  cw->used = 1; cw->hwnd = hwnd; cw->x = x; cw->y = y; cw->w = w; cw->h = h;
  cw->resizable = resizable; cw->undecorated = undecorated;
  return id;
}
static void win32_window_set_title_impl(int id, const char *title) {
  if (g_win_ok && id > 0 && id <= JC_GUI_MAX_WINDOWS && g_wwins[id].used)
    p_set_window_text(g_wwins[id].hwnd, title ? title : "");
}
static void win32_window_move_impl(int id, int x, int y) {
  if (!g_win_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_wwins[id].used) return;
  g_wwins[id].x = x; g_wwins[id].y = y;
  p_move_window(g_wwins[id].hwnd, x, y, g_wwins[id].w, g_wwins[id].h, TRUE);
}
static void win32_window_resize_impl(int id, int w, int h) {
  if (!g_win_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_wwins[id].used) return;
  if (w < 1) w = 1; if (h < 1) h = 1;
  g_wwins[id].w = w; g_wwins[id].h = h;
  p_move_window(g_wwins[id].hwnd, g_wwins[id].x, g_wwins[id].y, w, h, TRUE);
}
static void win32_window_show_impl(int id, int show) {
  if (!g_win_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_wwins[id].used) return;
  g_wwins[id].visible = show ? 1 : 0;
  p_show_window(g_wwins[id].hwnd, show ? SW_SHOW : SW_HIDE);
  if (show && p_update_window) p_update_window(g_wwins[id].hwnd);
}
static void win32_window_present_impl(int id, const uint32_t *argb, int w, int h) {
  if (!g_win_ok || !argb || w <= 0 || h <= 0) return;
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_wwins[id].used) return;
  HDC dc = p_get_dc(g_wwins[id].hwnd);
  if (!dc) return;
  BITMAPINFO bmi; memset(&bmi, 0, sizeof bmi);
  bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bmi.bmiHeader.biWidth = w;
  bmi.bmiHeader.biHeight = -h;
  bmi.bmiHeader.biPlanes = 1;
  bmi.bmiHeader.biBitCount = 32;
  bmi.bmiHeader.biCompression = BI_RGB;
  p_stretch_dibits(dc, 0, 0, w, h, 0, 0, 0, h, argb, &bmi, DIB_RGB_COLORS, SRCCOPY);
  p_release_dc(g_wwins[id].hwnd, dc);
}
static void win32_window_destroy_impl(int id) {
  if (!g_win_ok || id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_wwins[id].used) return;
  p_destroy_window(g_wwins[id].hwnd);
  g_wwins[id].used = 0;
}
static int win32_window_geometry_impl(int id, int *x, int *y, int *w, int *h) {
  if (id <= 0 || id > JC_GUI_MAX_WINDOWS || !g_wwins[id].used) return 0;
  if (x) *x = g_wwins[id].x; if (y) *y = g_wwins[id].y;
  if (w) *w = g_wwins[id].w; if (h) *h = g_wwins[id].h;
  return 1;
}
static int win32_window_at_impl(int x, int y, int *rx, int *ry) {
  for (int i = JC_GUI_MAX_WINDOWS; i >= 1; i--) {
    if (!g_wwins[i].used || !g_wwins[i].visible) continue;
    jc_wwin *w = &g_wwins[i];
    if (x >= w->x && y >= w->y && x < w->x + w->w && y < w->y + w->h) {
      if (rx) *rx = x - w->x;
      if (ry) *ry = y - w->y;
      return i;
    }
  }
  return 0;
}
static int win32_focus_window_impl(void) {
  if (g_win_focus > 0 && g_win_focus <= JC_GUI_MAX_WINDOWS && g_wwins[g_win_focus].used)
    return g_win_focus;
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_wwins[i].used && g_wwins[i].visible) return i;
  return 0;
}

static void win32_pump(int timeout_ms) {
  if (!g_win_ok) return;
  MSG msg;
  int got = 0;
  while (p_peek_message(&msg, NULL, 0, 0, PM_REMOVE)) {
    p_translate(&msg);
    p_dispatch(&msg);
    got = 1;
  }
  if (!got && timeout_ms > 0) jc_sleep_ns((uint64_t)timeout_ms * 1000000ULL);
}
static int win32_capture(uint32_t *argb, int w, int h) {
  if (!g_win_ok || !argb || w <= 0 || h <= 0) return 0;
  HDC screen = p_get_dc(NULL);
  if (!screen) return 0;
  HDC mem = p_create_compatible_dc(screen);
  HBITMAP bmp = p_create_compatible_bitmap(screen, w, h);
  if (!mem || !bmp) { if (mem) p_delete_dc(mem); if (bmp) p_delete_object(bmp); p_release_dc(NULL, screen); return 0; }
  HGDIOBJ old = p_select_object(mem, bmp);
  int ok = p_bitblt(mem, 0, 0, w, h, screen, 0, 0, SRCCOPY);
  p_select_object(mem, old);
  BITMAPINFO bmi; memset(&bmi, 0, sizeof bmi);
  bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bmi.bmiHeader.biWidth = w;
  bmi.bmiHeader.biHeight = -h;
  bmi.bmiHeader.biPlanes = 1;
  bmi.bmiHeader.biBitCount = 32;
  bmi.bmiHeader.biCompression = BI_RGB;
  if (ok) p_get_dibits(mem, bmp, 0, (UINT)h, argb, &bmi, DIB_RGB_COLORS);
  p_delete_object(bmp); p_delete_dc(mem); p_release_dc(NULL, screen);
  if (!ok) return 0;
  for (int i = 0; i < w * h; i++) argb[i] |= 0xff000000u;
  return 1;
}
static void win32_shutdown_impl(void) {
  for (int i = 1; i <= JC_GUI_MAX_WINDOWS; i++)
    if (g_wwins[i].used) win32_window_destroy_impl(i);
  g_win_ok = 0;
}
static void win32_pointer_pos_impl(int *x, int *y) {
  POINT pt; if (p_get_cursor_pos && p_get_cursor_pos(&pt)) { g_win_ptr_x = pt.x; g_win_ptr_y = pt.y; }
  if (x) *x = g_win_ptr_x; if (y) *y = g_win_ptr_y;
}
static void win32_pointer_move_impl(int x, int y) {
  g_win_ptr_x = x; g_win_ptr_y = y;
  if (p_set_cursor_pos) p_set_cursor_pos(x, y);
}
#endif /* WIN32 */

/* ---------------------------------------------------------- public API */
int jc_gui_available(void) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_available();
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_available();
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_available();
#else
  (void)gui_env_disabled();
  return 0;
#endif
}

int jc_gui_init(void) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_init_impl();
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_init_impl();
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_init_impl();
#else
  return 0;
#endif
}

void jc_gui_shutdown(void) {
#if defined(JC_GUI_BACKEND_X11)
  x11_shutdown_impl();
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_shutdown_impl();
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_shutdown_impl();
#endif
}

const char *jc_gui_backend_name(void) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_available() ? "x11" : "none";
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_available() ? "cocoa" : "none";
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_available() ? "win32" : "none";
#else
  return "none";
#endif
}

int jc_gui_screen_size(int *w, int *h) {
#if defined(JC_GUI_BACKEND_X11)
  if (!x11_available()) return 0;
  if (w) *w = g_xw; if (h) *h = g_xh; return 1;
#elif defined(JC_GUI_BACKEND_COCOA)
  if (!cocoa_available()) return 0;
  if (w) *w = g_cocoa_w; if (h) *h = g_cocoa_h; return 1;
#elif defined(JC_GUI_BACKEND_WIN32)
  if (!win32_available()) return 0;
  if (w) *w = g_win_w; if (h) *h = g_win_h; return 1;
#else
  (void)w; (void)h; return 0;
#endif
}

int jc_gui_screen_dpi(void) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_available() ? g_xdpi : 0;
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_available() ? g_cocoa_dpi : 0;
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_available() ? g_win_dpi : 0;
#else
  return 0;
#endif
}

int jc_gui_window_create(const char *title, int x, int y, int w, int h,
                         int resizable, int undecorated) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_window_create_impl(title, x, y, w, h, resizable, undecorated);
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_window_create_impl(title, x, y, w, h, resizable, undecorated);
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_window_create_impl(title, x, y, w, h, resizable, undecorated);
#else
  (void)title; (void)x; (void)y; (void)w; (void)h; (void)resizable; (void)undecorated;
  return 0;
#endif
}

void jc_gui_window_set_title(int id, const char *title) {
#if defined(JC_GUI_BACKEND_X11)
  x11_window_set_title_impl(id, title);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_window_set_title_impl(id, title);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_window_set_title_impl(id, title);
#else
  (void)id; (void)title;
#endif
}

void jc_gui_window_move(int id, int x, int y) {
#if defined(JC_GUI_BACKEND_X11)
  x11_window_move_impl(id, x, y);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_window_move_impl(id, x, y);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_window_move_impl(id, x, y);
#else
  (void)id; (void)x; (void)y;
#endif
}

void jc_gui_window_resize(int id, int w, int h) {
#if defined(JC_GUI_BACKEND_X11)
  x11_window_resize_impl(id, w, h);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_window_resize_impl(id, w, h);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_window_resize_impl(id, w, h);
#else
  (void)id; (void)w; (void)h;
#endif
}

void jc_gui_window_show(int id, int show) {
#if defined(JC_GUI_BACKEND_X11)
  x11_window_show_impl(id, show);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_window_show_impl(id, show);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_window_show_impl(id, show);
#else
  (void)id; (void)show;
#endif
}

void jc_gui_window_present(int id, const uint32_t *argb, int w, int h) {
#if defined(JC_GUI_BACKEND_X11)
  x11_window_present_impl(id, argb, w, h);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_window_present_impl(id, argb, w, h);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_window_present_impl(id, argb, w, h);
#else
  (void)id; (void)argb; (void)w; (void)h;
#endif
}

void jc_gui_window_destroy(int id) {
#if defined(JC_GUI_BACKEND_X11)
  x11_window_destroy_impl(id);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_window_destroy_impl(id);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_window_destroy_impl(id);
#else
  (void)id;
#endif
}

int jc_gui_window_geometry(int id, int *x, int *y, int *w, int *h) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_window_geometry_impl(id, x, y, w, h);
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_window_geometry_impl(id, x, y, w, h);
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_window_geometry_impl(id, x, y, w, h);
#else
  (void)id; (void)x; (void)y; (void)w; (void)h; return 0;
#endif
}

static void gui_pump(int timeout_ms) {
#if defined(JC_GUI_BACKEND_X11)
  x11_pump(timeout_ms);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_pump(timeout_ms);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_pump(timeout_ms);
#else
  if (timeout_ms > 0) jc_sleep_ns((uint64_t)timeout_ms * 1000000ULL);
#endif
}

void jc_gui_main_pump(void) {
#if defined(JC_GUI_BACKEND_COCOA)
  if (g_cocoa_ok && cocoa_is_main()) cocoa_pump(0);
#endif
}

int jc_gui_poll_event(jc_gui_event *ev) {
  if (pop_event(ev)) return 1;
  gui_pump(0);
  return pop_event(ev);
}

int jc_gui_wait_event(jc_gui_event *ev, int timeout_ms) {
  int64_t deadline = now_ms_impl() + (timeout_ms < 0 ? 0 : timeout_ms);
  for (;;) {
    if (jc_gui_poll_event(ev)) return 1;
    if (timeout_ms <= 0) return 0;
    if (now_ms_impl() >= deadline) return 0;
    gui_pump(5);
  }
}

int jc_gui_capture_screen(uint32_t *argb, int w, int h) {
#if defined(JC_GUI_BACKEND_X11)
  return x11_capture(argb, w, h);
#elif defined(JC_GUI_BACKEND_COCOA)
  return cocoa_capture(argb, w, h);
#elif defined(JC_GUI_BACKEND_WIN32)
  return win32_capture(argb, w, h);
#else
  (void)argb; (void)w; (void)h; return 0;
#endif
}

void jc_gui_pointer_pos(int *x, int *y) {
#if defined(JC_GUI_BACKEND_X11)
  x11_pointer_pos_impl(x, y);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_pointer_pos_impl(x, y);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_pointer_pos_impl(x, y);
#else
  if (x) *x = 0; if (y) *y = 0;
#endif
}

void jc_gui_pointer_move(int x, int y) {
#if defined(JC_GUI_BACKEND_X11)
  x11_pointer_move_impl(x, y);
#elif defined(JC_GUI_BACKEND_COCOA)
  cocoa_pointer_move_impl(x, y);
#elif defined(JC_GUI_BACKEND_WIN32)
  win32_pointer_move_impl(x, y);
#else
  (void)x; (void)y;
#endif
}

int jc_gui_window_at(int x, int y, int *rx, int *ry) {
#if defined(JC_GUI_BACKEND_X11)
  if (!x11_available()) return 0;
  return x11_window_at(x, y, rx, ry);
#elif defined(JC_GUI_BACKEND_COCOA)
  if (!cocoa_available()) return 0;
  return cocoa_window_at_impl(x, y, rx, ry);
#elif defined(JC_GUI_BACKEND_WIN32)
  if (!win32_available()) return 0;
  return win32_window_at_impl(x, y, rx, ry);
#else
  (void)x; (void)y; (void)rx; (void)ry; return 0;
#endif
}

int jc_gui_focus_window(void) {
#if defined(JC_GUI_BACKEND_X11)
  if (!x11_available()) return 0;
  return x11_focus_window_impl();
#elif defined(JC_GUI_BACKEND_COCOA)
  if (!cocoa_available()) return 0;
  return cocoa_focus_window_impl();
#elif defined(JC_GUI_BACKEND_WIN32)
  if (!win32_available()) return 0;
  return win32_focus_window_impl();
#else
  return 0;
#endif
}
