/* Native toolkit integration for SWT and LWJGL/OpenGL.
 *
 * The portable SWT/OpenGL models stay usable on every target.  When a native
 * display is reachable (and JC_GUI/JC_TOOLKIT do not request the portable
 * backend), this layer additionally probes for installed SWT/LWJGL shared
 * libraries and creates a real X11/GLX window and OpenGL context so the LWJGL
 * entry points can forward to the platform OpenGL library. */
#ifndef JC_TOOLKIT_H
#define JC_TOOLKIT_H

#include <stdint.h>

/* True unless JC_GUI/JC_TOOLKIT explicitly asks for a portable/headless run. */
int jc_tk_native_enabled(void);

/* Attempt to load real SWT and LWJGL native libraries.  Lazy and idempotent;
 * JC_SWT_LIBRARY / JC_LWJGL_LIBRARY (plus *_PATH) select explicit libraries. */
int jc_tk_swt_available(void);
int jc_tk_lwjgl_available(void);
int jc_tk_swt_loaded(void);
int jc_tk_lwjgl_loaded(void);
const char *jc_tk_swt_library(void);
const char *jc_tk_lwjgl_library(void);
int jc_tk_swt_probe(void);
int jc_tk_lwjgl_probe(void);

/* Real platform window + OpenGL context (X11/GLX on Linux/BSD).  All calls
 * safely return 0/no-op when no display or GLX is available. */
int jc_tk_gl_create(const char *title, int x, int y, int w, int h);
void jc_tk_gl_destroy(void);
void jc_tk_gl_swap(void);
int jc_tk_gl_active(void);
void jc_tk_gl_set_title(const char *title);
void jc_tk_gl_resize(int w, int h);
int jc_tk_gl_width(void);
int jc_tk_gl_height(void);
void *jc_tk_gl_proc(const char *name);

#endif
