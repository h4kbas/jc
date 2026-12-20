/* Native OS display peer layer used by AWT/Swing and JavaFX/Glass.
 * Backends are loaded dynamically (X11 on Linux/BSD, AppKit on macOS,
 * Win32 on Windows) so applications still link without GUI libraries. */
#ifndef JC_GUI_H
#define JC_GUI_H

#include <stdint.h>

#define JC_GUI_MAX_WINDOWS 32

enum {
  JC_GUI_EVENT_NONE = 0,
  JC_GUI_EVENT_MOUSE_MOVE,
  JC_GUI_EVENT_MOUSE_DOWN,
  JC_GUI_EVENT_MOUSE_UP,
  JC_GUI_EVENT_MOUSE_WHEEL,
  JC_GUI_EVENT_KEY_DOWN,
  JC_GUI_EVENT_KEY_UP,
  JC_GUI_EVENT_CHAR,
  JC_GUI_EVENT_WINDOW_CLOSE,
  JC_GUI_EVENT_WINDOW_RESIZE,
  JC_GUI_EVENT_WINDOW_EXPOSE,
  JC_GUI_EVENT_WINDOW_FOCUS_IN,
  JC_GUI_EVENT_WINDOW_FOCUS_OUT,
  JC_GUI_EVENT_QUIT
};

typedef struct jc_gui_event {
  int32_t type;
  int32_t window;
  int32_t x, y;
  int32_t width, height;
  int32_t button;
  int32_t state;
  int32_t keycode;
  int32_t click_count;
  uint32_t codepoint;
  int64_t timestamp_ms;
} jc_gui_event;

/* True when a display server can be opened and JC_GUI does not request the
 * portable backend.  Safe to call before jc_gui_init. */
int jc_gui_available(void);
int jc_gui_init(void);
void jc_gui_shutdown(void);
const char *jc_gui_backend_name(void);

/* Screen geometry in pixels and DPI.  Returns 0 on success. */
int jc_gui_screen_size(int *w, int *h);
int jc_gui_screen_dpi(void);

/* Windows are identified by small positive handles owned by this layer. */
int jc_gui_window_create(const char *title, int x, int y, int w, int h,
                         int resizable, int undecorated);
void jc_gui_window_set_title(int id, const char *title);
void jc_gui_window_move(int id, int x, int y);
void jc_gui_window_resize(int id, int w, int h);
void jc_gui_window_show(int id, int show);
/* Upload an ARGB (0xAARRGGBB) framebuffer to the native window surface. */
void jc_gui_window_present(int id, const uint32_t *argb, int w, int h);
void jc_gui_window_destroy(int id);
int jc_gui_window_geometry(int id, int *x, int *y, int *w, int *h);

/* Non-blocking / bounded event retrieval. */
int jc_gui_poll_event(jc_gui_event *ev);
/* Pump native work that must run on the process main thread (AppKit). */
void jc_gui_main_pump(void);
int jc_gui_wait_event(jc_gui_event *ev, int timeout_ms);
/* Synthetic input injection (used by java.awt.Robot and headless tests). */
int jc_gui_inject_event(const jc_gui_event *ev);

/* Screen readback (ARGB premultiplied/opaque, top-down). */
int jc_gui_capture_screen(uint32_t *argb, int w, int h);
void jc_gui_pointer_pos(int *x, int *y);
void jc_gui_pointer_move(int x, int y);
/* Native window under screen coordinates, with window-relative coordinates. */
int jc_gui_window_at(int x, int y, int *rx, int *ry);
int jc_gui_focus_window(void);

int64_t jc_gui_now_ms(void);

#endif
