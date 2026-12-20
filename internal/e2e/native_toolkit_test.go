package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestNativeSWTAndLWJGLToolkits verifies the opt-in native toolkit path:
// real SWT/LWJGL shared libraries are loaded and probed, a real X11/GLX
// window and OpenGL context are created, and LWJGL calls (state, queries and
// shader compilation) reach the platform libGL rather than only the model.
func TestNativeSWTAndLWJGLToolkits(t *testing.T) {
	if os.Getenv("JC_NATIVE_GUI_TEST") != "1" {
		t.Skip("set JC_NATIVE_GUI_TEST=1 on a host with a display server")
	}
	if runtime.GOOS != "linux" {
		t.Skip("real X11/GLX toolkit test runs on Linux/Xvfb")
	}
	if os.Getenv("DISPLAY") == "" {
		t.Skip("DISPLAY not set")
	}
	need(t, "clang", "javac")
	jc := buildJC(t)
	tmp := t.TempDir()

	swtLib := filepath.Join(tmp, "libswt-fake."+sharedExt())
	swtSrc := filepath.Join(tmp, "swt_probe.c")
	if err := os.WriteFile(swtSrc, []byte(`#include <stddef.h>
static int calls;
void *Java_org_eclipse_swt_internal_gtk_OS_gtk_1check_1version(void *env, void *cls, int a, int b, int c) {
  (void)env; (void)cls; calls++;
  if (a == 999 && b == 999 && c == 999) return (void *)"probe";
  return NULL;
}
`), 0o644); err != nil {
		t.Fatal(err)
	}
	buildTestLib(t, tmp, swtLib, swtSrc)

	lwjglLib := filepath.Join(tmp, "liblwjgl-fake."+sharedExt())
	lwjglSrc := filepath.Join(tmp, "lwjgl_probe.c")
	if err := os.WriteFile(lwjglSrc, []byte(`const char *lwjgl_GetVersion(void) { return "3.3.3"; }
`), 0o644); err != nil {
		t.Fatal(err)
	}
	buildTestLib(t, tmp, lwjglLib, lwjglSrc)

	src := filepath.Join(tmp, "src")
	files := map[string]string{
		"Main.java": `import org.eclipse.swt.SWT;
import org.eclipse.swt.opengl.*;
import org.eclipse.swt.widgets.*;
import org.lwjgl.opengl.*;

public class Main {
  public static void main(String[] args) {
    Display display = new Display();
    Shell shell = new Shell(display);
    shell.setText("Native SWT");
    shell.setSize(240, 160);
    shell.open();
    GLCanvas canvas = new GLCanvas(shell, SWT.NONE, new GLData());
    canvas.setBounds(0, 0, 240, 160);
    canvas.setCurrent();
    GL.createCapabilities();
    String vendor = GL11.glGetString(GL11.GL_VENDOR);
    String version = GL11.glGetString(GL11.GL_VERSION);
    int err0 = GL11.glGetError();
    GL11.glClearColor(0.2f, 0.4f, 0.6f, 1.0f);
    GL11.glClear(GL11.GL_COLOR_BUFFER_BIT);
    GL11.glViewport(0, 0, 240, 160);
    GL11.glFinish();
    int maxTex = GL11.glGetInteger(0x0D33);
    System.out.println("native-gl=" + (vendor != null && vendor.length() > 0 && !"jc".equals(vendor))
      + ":" + (version != null && version.length() > 0));
    System.out.println("gl-call=" + (maxTex > 0) + ":" + (GL11.glGetError() == 0) + ":" + err0);
    int vs = GL20.glCreateShader(GL20.GL_VERTEX_SHADER);
    GL20.glShaderSource(vs, "#version 110\nvoid main() { gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }\n");
    GL20.glCompileShader(vs);
    int[] vok = new int[1];
    GL20.glGetShaderiv(vs, GL20.GL_COMPILE_STATUS, vok);
    int fs = GL20.glCreateShader(GL20.GL_FRAGMENT_SHADER);
    GL20.glShaderSource(fs, "#version 110\nvoid main() { gl_FragColor = vec4(1.0, 0.5, 0.25, 1.0); }\n");
    GL20.glCompileShader(fs);
    int[] fok = new int[1];
    GL20.glGetShaderiv(fs, GL20.GL_COMPILE_STATUS, fok);
    int p = GL20.glCreateProgram();
    GL20.glAttachShader(p, vs);
    GL20.glAttachShader(p, fs);
    GL20.glLinkProgram(p);
    int[] lok = new int[1];
    GL20.glGetProgramiv(p, GL20.GL_LINK_STATUS, lok);
    System.out.println("shader=" + (vs > 0) + ":" + (p > 0) + ":" + vok[0] + ":" + fok[0] + ":" + lok[0]);
    GL20.glUseProgram(p);
    GL20.glDeleteProgram(p);
    GL20.glDeleteShader(vs);
    GL20.glDeleteShader(fs);
    System.out.println("gl-end=" + GL11.glGetError());
    canvas.swapBuffers();
    shell.close();
    System.out.println("closed=" + shell.isDisposed());
    display.dispose();
  }
}
`,
		"org/eclipse/swt/SWT.java": `package org.eclipse.swt;
public class SWT { public static final int NONE = 0; }
`,
		"org/eclipse/swt/opengl/GLData.java": `package org.eclipse.swt.opengl;
public class GLData { public boolean doubleBuffer = true; public int depthSize = 24; }
`,
		"org/eclipse/swt/opengl/GLCanvas.java": `package org.eclipse.swt.opengl;
import org.eclipse.swt.widgets.*;
public class GLCanvas extends Canvas {
  public GLCanvas(Composite p, int s, GLData d) { super(p, s); }
  public void setCurrent() {} public void swapBuffers() {} public boolean isCurrent() { return false; }
}
`,
		"org/eclipse/swt/widgets/Canvas.java": `package org.eclipse.swt.widgets;
public class Canvas extends Composite { public Canvas(Composite p, int s) { super(p, s); } }
`,
		"org/eclipse/swt/widgets/Composite.java": `package org.eclipse.swt.widgets;
public class Composite extends Control { public Composite(Composite p, int s) {} }
`,
		"org/eclipse/swt/widgets/Control.java": `package org.eclipse.swt.widgets;
public class Control extends Widget {
  public void setText(String s) {} public String getText() { return null; }
  public void setBounds(int x, int y, int w, int h) {} public void setSize(int w, int h) {}
}
`,
		"org/eclipse/swt/widgets/Display.java": `package org.eclipse.swt.widgets;
public class Display {
  public Display() {} public void dispose() {} public boolean isDisposed() { return false; }
  public boolean readAndDispatch() { return false; }
}
`,
		"org/eclipse/swt/widgets/Shell.java": `package org.eclipse.swt.widgets;
public class Shell extends Composite {
  public Shell(Display d) { super(null, 0); }
  public Shell(Display d, int s) { super(null, s); }
  public void open() {} public void close() {} public void setText(String s) {} public String getText() { return null; }
  public void setSize(int w, int h) {} public void setBounds(int x, int y, int w, int h) {}
}
`,
		"org/eclipse/swt/widgets/Widget.java": `package org.eclipse.swt.widgets;
public class Widget { public void dispose() {} public boolean isDisposed() { return false; } }
`,
		"org/lwjgl/opengl/GL.java": `package org.lwjgl.opengl;
public class GL { public static GLCapabilities createCapabilities() { return null; } }
`,
		"org/lwjgl/opengl/GLCapabilities.java": `package org.lwjgl.opengl;
public class GLCapabilities {}
`,
		"org/lwjgl/opengl/GL11.java": `package org.lwjgl.opengl;
public class GL11 {
  public static final int GL_COLOR_BUFFER_BIT=0x4000, GL_VENDOR=0x1F00, GL_VERSION=0x1F02;
  public static String glGetString(int n) { return null; }
  public static int glGetError() { return 0; }
  public static void glClearColor(float r, float g, float b, float a) {}
  public static void glClear(int m) {} public static void glViewport(int x, int y, int w, int h) {}
  public static void glFinish() {} public static int glGetInteger(int n) { return 0; }
}
`,
		"org/lwjgl/opengl/GL20.java": `package org.lwjgl.opengl;
public class GL20 {
  public static final int GL_VERTEX_SHADER=0x8B31, GL_FRAGMENT_SHADER=0x8B30,
    GL_COMPILE_STATUS=0x8B81, GL_LINK_STATUS=0x8B82;
  public static int glCreateShader(int t) { return 0; }
  public static void glShaderSource(int s, CharSequence src) {}
  public static void glCompileShader(int s) {}
  public static void glGetShaderiv(int s, int p, int[] out) {}
  public static void glDeleteShader(int s) {}
  public static int glCreateProgram() { return 0; }
  public static void glAttachShader(int p, int s) {}
  public static void glLinkProgram(int p) {}
  public static void glUseProgram(int p) {}
  public static void glGetProgramiv(int p, int pn, int[] out) {}
  public static void glDeleteProgram(int p) {}
}
`,
	}
	for name, code := range files {
		path := filepath.Join(src, name)
		if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
			t.Fatal(err)
		}
		if err := os.WriteFile(path, []byte(code), 0o644); err != nil {
			t.Fatal(err)
		}
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	var sources []string
	for name := range files {
		sources = append(sources, filepath.Join(src, name))
	}
	javac(t, append([]string{"--release", "8", "-d", classes}, sources...)...)
	bin := filepath.Join(tmp, "native-toolkit")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, filepath.Join(src, "Main.java"))
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	t.Setenv("JC_GUI", "native")
	t.Setenv("JC_SWT_LIBRARY", swtLib)
	t.Setenv("JC_LWJGL_LIBRARY", lwjglLib)
	t.Setenv("JC_TOOLKIT_TRACE", "1")
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("native toolkit binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	for _, want := range []string{
		"native-gl=true:true",
		"gl-call=true:true:0",
		"shader=true:true:1:1:1",
		"gl-end=0",
		"closed=true",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("missing %q in stdout:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
	for _, want := range []string{
		"jc-toolkit: swt loaded=1 probe=1",
		"jc-toolkit: lwjgl loaded=1 probe=1",
	} {
		if !strings.Contains(got.err, want) {
			t.Fatalf("missing %q in stderr:\n%s", want, got.err)
		}
	}
}

func sharedExt() string {
	if runtime.GOOS == "darwin" || runtime.GOOS == "windows" {
		return "dylib"
	}
	return "so"
}

func buildTestLib(t *testing.T, dir, out, src string) {
	t.Helper()
	args := []string{"-shared", "-fPIC", src, "-o", out}
	r := run(t, dir, "clang", args...)
	if r.code != 0 {
		t.Fatalf("compile shared library: %s\n%s", r.err, r.out)
	}
}
