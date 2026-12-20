/* Real SWT/LWJGL shared-library probing and native X11/GLX context support.
 *
 * Libraries are resolved through jc_dl_* (dlopen/LoadLibrary) so binaries
 * built by jc do not link X11, GL or toolkit libraries at build time.  When
 * a display server and libGL are present, GLCanvas/LWJGL Display create a
 * real native window and GLX context; otherwise jc_swt.c/jc_gl.c keep using
 * their deterministic headless models. */
#include "jc.h"
#include "jc_toolkit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <dirent.h>
#endif

static int tk_env_disabled(const char *name) {
  const char *v = getenv(name);
  if (!v || !v[0]) return 0;
  return strcmp(v, "0") == 0 || strcmp(v, "off") == 0 ||
         strcmp(v, "none") == 0 || strcmp(v, "headless") == 0 ||
         strcmp(v, "portable") == 0;
}

int jc_tk_native_enabled(void) {
  if (tk_env_disabled("JC_TOOLKIT")) return 0;
  if (tk_env_disabled("JC_GUI")) return 0;
  return 1;
}

/* ------------------------------------------------------ library loading */

static void *g_swt_lib, *g_lwjgl_lib;
static int g_swt_tried, g_lwjgl_tried;
static int g_swt_probe, g_lwjgl_probe;
static char g_swt_path[1024], g_lwjgl_path[1024];

static int tk_try_open(const char *name, void **out, char *path, size_t cap) {
  if (!name || !name[0]) return 0;
  void *h = jc_dl_open(name);
  if (!h) h = jc_dl_open_search(name);
  if (!h) return 0;
  *out = h;
  snprintf(path, cap, "%s", name);
  return 1;
}

static int tk_try_list(const char *envname, void **out, char *path, size_t cap) {
  const char *v = getenv(envname);
  if (!v || !v[0]) return 0;
  char *copy = (char *)malloc(strlen(v) + 1);
  if (!copy) return 0;
  strcpy(copy, v);
  int ok = 0;
#if defined(_WIN32)
  const char *sep = ";";
#else
  const char *sep = ":";
#endif
  char *tok = copy;
  while (tok && *tok && !ok) {
    char *end = strpbrk(tok, sep);
    if (end) *end = '\0';
    while (*tok == ' ' || *tok == '\t') tok++;
    if (*tok) ok = tk_try_open(tok, out, path, cap);
    tok = end ? end + 1 : NULL;
  }
  free(copy);
  return ok;
}

#if !defined(_WIN32)
static int tk_rank_name(const char *name, int swt) {
  if (!name || !name[0]) return 0;
  if (swt) {
    if (!strstr(name, "swt")) return 0;
    if (strstr(name, ".so") || strstr(name, ".dylib")) {
      int rank = 1;
      if (strstr(name, "pi3") || strstr(name, "gtk")) rank += 4;
      if (strstr(name, "pi4")) rank += 3;
      if (strstr(name, "awt")) rank += 1;
      if (strstr(name, "webkit") || strstr(name, "gnome")) rank = 1;
      return rank;
    }
    return 0;
  }
  if (strncmp(name, "liblwjgl", 8) == 0) {
    if (strstr(name, ".so") || strstr(name, ".dylib")) {
      int rank = 2;
      if (strcmp(name, "liblwjgl.so") == 0 || strcmp(name, "liblwjgl.dylib") == 0) rank = 5;
      else if (strstr(name, "64")) rank = 4;
      if (strstr(name, "opengl") || strstr(name, "openal") || strstr(name, "stb")) rank = 0;
      return rank;
    }
  }
  return 0;
}

static int tk_scan_dir(const char *dir, int swt, char *best, size_t cap, int *best_rank) {
  if (!dir || !dir[0]) return 0;
  DIR *d = opendir(dir);
  if (!d) return 0;
  int found = 0;
  struct dirent *ent;
  while ((ent = readdir(d)) != NULL) {
    int rank = tk_rank_name(ent->d_name, swt);
    if (rank <= *best_rank) continue;
    char full[1024];
    if (snprintf(full, sizeof full, "%s/%s", dir, ent->d_name) >= (int)sizeof full) continue;
    snprintf(best, cap, "%s", full);
    *best_rank = rank;
    found = 1;
  }
  closedir(d);
  return found;
}

static int tk_scan_paths(const char *envname, int swt, void **out, char *path, size_t cap) {
  char best[1024] = {0};
  int best_rank = 0;
  const char *envs[2] = {envname, "java.library.path"};
  for (int e = 0; e < 2; e++) {
    const char *v = getenv(envs[e]);
    if (!v || !v[0]) continue;
    char *copy = (char *)malloc(strlen(v) + 1);
    if (!copy) continue;
    strcpy(copy, v);
    char *save = NULL;
    char *tok = strtok_r(copy, ":", &save);
    while (tok) {
      tk_scan_dir(tok, swt, best, sizeof best, &best_rank);
      tok = strtok_r(NULL, ":", &save);
    }
    free(copy);
  }
  static const char *dirs[] = {
    ".", "/usr/lib", "/usr/local/lib", "/usr/lib64",
    "/usr/lib/x86_64-linux-gnu", "/usr/lib/aarch64-linux-gnu",
    "/usr/lib/arm-linux-gnueabihf", "/opt/swt/lib",
    "/opt/homebrew/lib", "/usr/local/lib64", NULL
  };
  for (int i = 0; dirs[i]; i++) tk_scan_dir(dirs[i], swt, best, sizeof best, &best_rank);
  if (!best[0]) return 0;
  if (!tk_try_open(best, out, path, cap)) return 0;
  return 1;
}
#endif

static int tk_load_library(int swt, void **out, char *path, size_t cap, const char *envname) {
  /* Explicit library path/name first. */
  if (tk_try_list(envname, out, path, cap)) return 1;
  if (tk_try_list(swt ? "SWT_LIBRARY" : "LWJGL_LIBRARY", out, path, cap)) return 1;
  /* Common SONAMEs, then scan configured and standard library directories. */
  static const char *swt_names[] = {
    "swt-pi3-gtk", "swt-pi4-gtk", "swt-pi2-gtk", "swt-gtk",
    "swt-awt-gtk", "swt-cocoa", "swt-win32", "swt", NULL
  };
  static const char *lwjgl_names[] = {
    "lwjgl", "lwjgl64", "lwjgl32", "lwjgl3", NULL
  };
  const char **names = swt ? swt_names : lwjgl_names;
  for (int i = 0; names[i]; i++) {
    if (tk_try_open(names[i], out, path, cap)) return 1;
  }
#if !defined(_WIN32)
  const char *scan_env = swt ? "JC_SWT_PATH" : "JC_LWJGL_PATH";
  if (tk_scan_paths(scan_env, swt, out, path, cap)) return 1;
#endif
  return 0;
}

static int tk_probe_swt(void *lib) {
  if (!lib) return 0;
  static const char *names[] = {
    "Java_org_eclipse_swt_internal_gtk_OS_gtk_1check_1version",
    "Java_org_eclipse_swt_internal_gtk_OS__1gtk_1check_1version",
    NULL
  };
  for (int i = 0; names[i]; i++) {
    void *sym = jc_dl_symbol(lib, names[i]);
    if (!sym) continue;
#if !defined(_WIN32)
    /* gtk_check_version(999,999,999) always returns a diagnostic string when
     * GTK is usable.  The wrapper ignores its JNIEnv/jclass arguments. */
    typedef void *(*check_fn)(void *, void *, int, int, int);
    check_fn fn = (check_fn)sym;
    void *r = fn(NULL, NULL, 999, 999, 999);
    return r != NULL;
#else
    return 1;
#endif
  }
  return 0;
}

static int tk_probe_lwjgl(void *lib) {
  if (!lib) return 0;
  static const char *names[] = {
    "JNI_OnLoad", "lwjgl_init", "lwjglInit", "lwjglGetVersion",
    "lwjgl_GetVersion", "Java_org_lwjgl_Sys_getVersion",
    "Java_org_lwjgl_opengl_LinuxDisplay_nGetVersion", NULL
  };
  for (int i = 0; names[i]; i++) {
    if (jc_dl_symbol(lib, names[i])) return 1;
  }
  return 0;
}

static void tk_trace(const char *kind, void *lib, const char *path, int probe) {
  const char *trace = getenv("JC_TOOLKIT_TRACE");
  if (!trace || !trace[0] || strcmp(trace, "0") == 0) return;
  fprintf(stderr, "jc-toolkit: %s loaded=%d probe=%d lib=%s\n",
          kind, lib != NULL, probe, path && path[0] ? path : "");
}

int jc_tk_swt_available(void) {
  if (g_swt_tried) return g_swt_lib != NULL;
  g_swt_tried = 1;
  if (!jc_tk_native_enabled()) return 0;
  if (tk_load_library(1, &g_swt_lib, g_swt_path, sizeof g_swt_path, "JC_SWT_LIBRARY")) {
    g_swt_probe = tk_probe_swt(g_swt_lib);
  }
  tk_trace("swt", g_swt_lib, g_swt_path, g_swt_probe);
  return g_swt_lib != NULL;
}

int jc_tk_lwjgl_available(void) {
  if (g_lwjgl_tried) return g_lwjgl_lib != NULL;
  g_lwjgl_tried = 1;
  if (!jc_tk_native_enabled()) return 0;
  if (tk_load_library(0, &g_lwjgl_lib, g_lwjgl_path, sizeof g_lwjgl_path, "JC_LWJGL_LIBRARY")) {
    g_lwjgl_probe = tk_probe_lwjgl(g_lwjgl_lib);
  }
  tk_trace("lwjgl", g_lwjgl_lib, g_lwjgl_path, g_lwjgl_probe);
  return g_lwjgl_lib != NULL;
}

int jc_tk_swt_loaded(void) { return g_swt_lib != NULL; }
int jc_tk_lwjgl_loaded(void) { return g_lwjgl_lib != NULL; }
const char *jc_tk_swt_library(void) { return g_swt_path[0] ? g_swt_path : NULL; }
const char *jc_tk_lwjgl_library(void) { return g_lwjgl_path[0] ? g_lwjgl_path : NULL; }
int jc_tk_swt_probe(void) { return g_swt_probe; }
int jc_tk_lwjgl_probe(void) { return g_lwjgl_probe; }

/* ---------------------------------------------------- native X11 + GLX */

#if defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)

typedef void *tk_display;
typedef unsigned long tk_window;
typedef unsigned long tk_colormap;
typedef unsigned long tk_atom;
typedef void *tk_visual;
typedef void *tk_glx_context;

typedef struct {
  tk_visual visual;
  unsigned long visualid;
  int screen;
  int depth;
  int class;
  unsigned long red_mask, green_mask, blue_mask;
  int colormap_size;
  int bits_per_rgb;
} tk_visual_info;

typedef struct {
  unsigned long background_pixmap;
  unsigned long background_pixel;
  unsigned long border_pixmap;
  unsigned long border_pixel;
  unsigned long bit_gravity;
  unsigned long win_gravity;
  unsigned long backing_store;
  unsigned long backing_planes;
  unsigned long backing_pixel;
  int save_under;
  long event_mask;
  long do_not_propagate_mask;
  int override_redirect;
  tk_colormap colormap;
  void *cursor;
} tk_window_attrs;

typedef tk_display (*tk_xopen_fn)(const char *);
typedef int (*tk_xclose_fn)(tk_display *);
typedef int (*tk_xscreen_fn)(tk_display *);
typedef tk_window (*tk_xroot_fn)(tk_display *, int);
typedef tk_colormap (*tk_xcolormap_fn)(tk_display *, tk_window, tk_visual, int);
typedef tk_window (*tk_xcreate_fn)(tk_display *, tk_window, int, int, unsigned,
                                   unsigned, unsigned, int, unsigned, tk_visual,
                                   unsigned long, tk_window_attrs *);
typedef int (*tk_xdestroy_fn)(tk_display *, tk_window);
typedef int (*tk_xstore_fn)(tk_display *, tk_window, const char *);
typedef int (*tk_xmap_fn)(tk_display *, tk_window);
typedef int (*tk_xunmap_fn)(tk_display *, tk_window);
typedef int (*tk_xflush_fn)(tk_display *);
typedef int (*tk_xmove_fn)(tk_display *, tk_window, int, int);
typedef int (*tk_xresize_fn)(tk_display *, tk_window, unsigned, unsigned);
typedef tk_atom (*tk_xInternAtom_fn)(tk_display *, const char *, int);
typedef int (*tk_xwmprotocols_fn)(tk_display *, tk_window, tk_atom *, int);
typedef tk_atom (*tk_xintern_fn)(tk_display *, const char *, int);
typedef int (*tk_xfree_fn)(void *);
typedef tk_visual_info *(*tk_choose_visual_fn)(tk_display *, int, int *);
typedef tk_glx_context (*tk_create_context_fn)(tk_display *, tk_visual_info *, tk_glx_context, int);
typedef int (*tk_make_current_fn)(tk_display *, tk_window, tk_glx_context);
typedef void (*tk_swap_fn)(tk_display *, tk_window);
typedef void (*tk_destroy_context_fn)(tk_display *, tk_glx_context);
typedef void *(*tk_get_proc_fn)(const unsigned char *);

static void *g_xlib, *g_gllib;
static tk_display g_dpy;
static tk_window g_win;
static tk_colormap g_cmap;
static tk_visual_info *g_vi;
static tk_glx_context g_ctx;
static int g_screen, g_gl_w, g_gl_h;
static int g_gl_tried;
static tk_atom g_wm_delete;

static tk_xclose_fn p_xclose;
static tk_xroot_fn p_xroot;
static tk_xcolormap_fn p_xcolormap;
static tk_xcreate_fn p_xcreate;
static tk_xdestroy_fn p_xdestroy;
static tk_xstore_fn p_xstore;
static tk_xmap_fn p_xmap;
static tk_xunmap_fn p_xunmap;
static tk_xflush_fn p_xflush;
static tk_xmove_fn p_xmove;
static tk_xresize_fn p_xresize;
static tk_xintern_fn p_xintern;
static tk_xwmprotocols_fn p_xwmprotocols;
static tk_xfree_fn p_xfree;
static tk_choose_visual_fn p_choose_visual;
static tk_create_context_fn p_create_context;
static tk_make_current_fn p_make_current;
static tk_swap_fn p_swap;
static tk_destroy_context_fn p_destroy_context;
static tk_get_proc_fn p_get_proc;

static void *tk_xsym(const char *name) { return jc_dl_symbol(g_xlib, name); }
static void *tk_glsym(const char *name) {
  if (p_get_proc && g_dpy && g_ctx) {
    void *p = p_get_proc((const unsigned char *)name);
    if (p) return p;
  }
  if (g_gllib) {
    void *p = jc_dl_symbol(g_gllib, name);
    if (p) return p;
  }
  return jc_dl_default_symbol(name);
}

static int tk_gl_load(void) {
  if (g_gl_tried) return g_xlib && g_gllib;
  g_gl_tried = 1;
  if (!jc_tk_native_enabled()) return 0;
  const char *display = getenv("DISPLAY");
  if (!display || !display[0]) return 0;
  static const char *xlibs[] = {"libX11.so.6", "libX11.so", NULL};
  for (int i = 0; xlibs[i] && !g_xlib; i++) g_xlib = jc_dl_open(xlibs[i]);
  if (!g_xlib) g_xlib = jc_dl_open_search("X11");
  static const char *gllibs[] = {"libGL.so.1", "libGL.so", "libGLX.so.0", NULL};
  for (int i = 0; gllibs[i] && !g_gllib; i++) g_gllib = jc_dl_open(gllibs[i]);
  if (!g_gllib) g_gllib = jc_dl_open_search("GL");
  if (!g_xlib || !g_gllib) return 0;

  p_xclose = (tk_xclose_fn)tk_xsym("XCloseDisplay");
  p_xroot = (tk_xroot_fn)tk_xsym("XRootWindow");
  p_xcolormap = (tk_xcolormap_fn)tk_xsym("XCreateColormap");
  p_xcreate = (tk_xcreate_fn)tk_xsym("XCreateWindow");
  p_xdestroy = (tk_xdestroy_fn)tk_xsym("XDestroyWindow");
  p_xstore = (tk_xstore_fn)tk_xsym("XStoreName");
  p_xmap = (tk_xmap_fn)tk_xsym("XMapWindow");
  p_xunmap = (tk_xunmap_fn)tk_xsym("XUnmapWindow");
  p_xflush = (tk_xflush_fn)tk_xsym("XFlush");
  p_xmove = (tk_xmove_fn)tk_xsym("XMoveWindow");
  p_xresize = (tk_xresize_fn)tk_xsym("XResizeWindow");
  p_xintern = (tk_xintern_fn)tk_xsym("XInternAtom");
  p_xwmprotocols = (tk_xwmprotocols_fn)tk_xsym("XSetWMProtocols");
  p_xfree = (tk_xfree_fn)tk_xsym("XFree");
  tk_xopen_fn p_xopen = (tk_xopen_fn)tk_xsym("XOpenDisplay");
  typedef int (*tk_xscreen_fn)(tk_display *);
  tk_xscreen_fn p_xscreen = (tk_xscreen_fn)tk_xsym("XDefaultScreen");

  p_choose_visual = (tk_choose_visual_fn)tk_glsym("glXChooseVisual");
  p_create_context = (tk_create_context_fn)tk_glsym("glXCreateContext");
  p_make_current = (tk_make_current_fn)tk_glsym("glXMakeCurrent");
  p_swap = (tk_swap_fn)tk_glsym("glXSwapBuffers");
  p_destroy_context = (tk_destroy_context_fn)tk_glsym("glXDestroyContext");
  p_get_proc = (tk_get_proc_fn)tk_glsym("glXGetProcAddressARB");
  if (!p_get_proc) p_get_proc = (tk_get_proc_fn)tk_glsym("glXGetProcAddress");
  if (!p_xopen || !p_xscreen || !p_xroot || !p_xcolormap || !p_xcreate ||
      !p_xdestroy || !p_xmap || !p_choose_visual || !p_create_context ||
      !p_make_current || !p_swap || !p_destroy_context) return 0;
  g_screen = 0;
  g_dpy = p_xopen(NULL);
  if (!g_dpy) return 0;
  g_screen = p_xscreen(g_dpy);
  return 1;
}

int jc_tk_gl_create(const char *title, int x, int y, int w, int h) {
  if (g_ctx && g_win) {
    if (title && p_xstore) p_xstore(g_dpy, g_win, title);
    if (w > 0 && h > 0 && (w != g_gl_w || h != g_gl_h)) {
      g_gl_w = w; g_gl_h = h;
      if (p_xresize) p_xresize(g_dpy, g_win, (unsigned)w, (unsigned)h);
    }
    if (p_xmove && x >= 0 && y >= 0) p_xmove(g_dpy, g_win, x, y);
    if (p_xflush) p_xflush(g_dpy);
    return 1;
  }
  if (!tk_gl_load()) return 0;
  if (w < 1) w = 640;
  if (h < 1) h = 480;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  int attrs[] = {
    4 /* GLX_RGBA */, 5 /* GLX_DOUBLEBUFFER */, 8 /* RED_SIZE */, 8,
    9 /* GREEN_SIZE */, 8, 10 /* BLUE_SIZE */, 8, 11 /* ALPHA_SIZE */, 8,
    12 /* DEPTH_SIZE */, 24, 13 /* STENCIL_SIZE */, 8, 0
  };
  g_vi = p_choose_visual(g_dpy, g_screen, attrs);
  if (!g_vi) {
    int simple[] = {4, 5, 12, 24, 0};
    g_vi = p_choose_visual(g_dpy, g_screen, simple);
  }
  if (!g_vi) return 0;
  tk_window root = p_xroot ? p_xroot(g_dpy, g_screen) : 0;
  g_cmap = p_xcolormap ? p_xcolormap(g_dpy, root, g_vi->visual, 0) : 0;
  tk_window_attrs swa;
  memset(&swa, 0, sizeof swa);
  swa.colormap = g_cmap;
  swa.event_mask = (1L << 15) | (1L << 17) | (1L << 0) | (1L << 2) |
                   (1L << 3) | (1L << 6) | (1L << 21);
  g_win = p_xcreate(g_dpy, root, x, y, (unsigned)w, (unsigned)h, 0,
                    g_vi->depth, 1 /* InputOutput */, g_vi->visual,
                    (1UL << 13) | (1UL << 11), &swa);
  if (!g_win) return 0;
  if (title && p_xstore) p_xstore(g_dpy, g_win, title);
  if (p_xintern) g_wm_delete = p_xintern(g_dpy, "WM_DELETE_WINDOW", 0);
  if (g_wm_delete && p_xwmprotocols) p_xwmprotocols(g_dpy, g_win, &g_wm_delete, 1);
  if (p_xmap) p_xmap(g_dpy, g_win);
  if (p_xflush) p_xflush(g_dpy);
  g_ctx = p_create_context(g_dpy, g_vi, NULL, 1);
  if (!g_ctx) {
    if (p_xdestroy) p_xdestroy(g_dpy, g_win);
    g_win = 0;
    return 0;
  }
  if (!p_make_current(g_dpy, g_win, g_ctx)) {
    p_destroy_context(g_dpy, g_ctx);
    g_ctx = NULL;
    p_xdestroy(g_dpy, g_win);
    g_win = 0;
    return 0;
  }
  g_gl_w = w;
  g_gl_h = h;
  return 1;
}

void jc_tk_gl_destroy(void) {
  if (!g_dpy) return;
  if (p_make_current) p_make_current(g_dpy, 0, NULL);
  if (g_ctx && p_destroy_context) p_destroy_context(g_dpy, g_ctx);
  if (g_win && p_xdestroy) p_xdestroy(g_dpy, g_win);
  if (g_vi && p_xfree) p_xfree(g_vi);
  if (p_xflush) p_xflush(g_dpy);
  g_ctx = NULL; g_win = 0; g_vi = NULL; g_cmap = 0;
  g_gl_w = g_gl_h = 0;
}

void jc_tk_gl_swap(void) {
  if (g_dpy && g_win && p_swap) {
    p_swap(g_dpy, g_win);
    if (p_xflush) p_xflush(g_dpy);
  }
}

int jc_tk_gl_active(void) { return g_ctx && g_win && g_dpy; }
void jc_tk_gl_set_title(const char *title) {
  if (g_dpy && g_win && p_xstore) {
    p_xstore(g_dpy, g_win, title ? title : "");
    if (p_xflush) p_xflush(g_dpy);
  }
}
void jc_tk_gl_resize(int w, int h) {
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  g_gl_w = w; g_gl_h = h;
  if (g_dpy && g_win && p_xresize) {
    p_xresize(g_dpy, g_win, (unsigned)w, (unsigned)h);
    if (p_xflush) p_xflush(g_dpy);
  }
}
int jc_tk_gl_width(void) { return g_gl_w; }
int jc_tk_gl_height(void) { return g_gl_h; }
void *jc_tk_gl_proc(const char *name) {
  if (!g_ctx || !g_win || !g_dpy) return NULL;
  return tk_glsym(name);
}

#else

int jc_tk_gl_create(const char *title, int x, int y, int w, int h) {
  (void)title; (void)x; (void)y; (void)w; (void)h; return 0;
}
void jc_tk_gl_destroy(void) {}
void jc_tk_gl_swap(void) {}
int jc_tk_gl_active(void) { return 0; }
void jc_tk_gl_set_title(const char *title) { (void)title; }
void jc_tk_gl_resize(int w, int h) { (void)w; (void)h; }
int jc_tk_gl_width(void) { return 0; }
int jc_tk_gl_height(void) { return 0; }
void *jc_tk_gl_proc(const char *name) { (void)name; return NULL; }

#endif
