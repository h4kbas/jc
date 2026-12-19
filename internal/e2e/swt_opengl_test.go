package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestSWTAndOpenGL compiles an SWT hello-window program with minimal API
// stubs (so javac can resolve the external types) and runs it natively.
// SWT widget/event behavior and basic OpenGL state are verified without a
// display server; callback interfaces dispatch into compiled Java code.
func TestSWTAndOpenGL(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "src")
	files := map[string]string{
		"Main.java": `import org.eclipse.swt.SWT;
import org.eclipse.swt.events.*;
import org.eclipse.swt.graphics.*;
import org.eclipse.swt.opengl.*;
import org.eclipse.swt.widgets.*;
import org.lwjgl.opengl.*;

public class Main {
  static String seen = "";
  public static void main(String[] args) {
    Display display = new Display();
    Shell shell = new Shell(display);
    shell.setText("Hello SWT");
    shell.setSize(320, 120);
    Label label = new Label(shell, SWT.NONE);
    label.setText("Hello, World!");
    label.setBounds(10, 10, 160, 24);
    Button button = new Button(shell, SWT.PUSH);
    button.setText("Click");
    button.addSelectionListener(new SelectionAdapter() {
      public void widgetSelected(SelectionEvent e) { seen = "clicked:" + e.widget; }
    });
    shell.open();
    System.out.println("title=" + shell.getText() + " size=" + shell.getSize().x + "x" + shell.getSize().y);
    System.out.println("label=" + label.getText() + " bounds=" + label.getBounds().x + "," + label.getBounds().y + "," + label.getBounds().width + "," + label.getBounds().height);
    System.out.println("visible=" + shell.isVisible() + " active=" + (display.getActiveShell() == shell));
    button.setSelection(true);
    button.notifyListeners(SWT.Selection, new Event());
    System.out.println("selection=" + button.getSelection() + " seen=" + seen);
    final int[] ticks = {0};
    display.asyncExec(new Runnable() { public void run() { ticks[0]++; } });
    display.syncExec(new Runnable() { public void run() { ticks[0] += 10; } });
    System.out.println("dispatch=" + display.readAndDispatch() + " dispatch2=" + display.readAndDispatch() + " ticks=" + ticks[0]);
    GLData data = new GLData();
    GLCanvas canvas = new GLCanvas(shell, SWT.NONE, data);
    canvas.setCurrent();
    System.out.println("canvas=" + canvas.isCurrent());
    GL.createCapabilities();
    GL11.glClearColor(0.1f, 0.2f, 0.3f, 1.0f);
    GL11.glEnable(GL11.GL_DEPTH_TEST);
    GL11.glClear(GL11.GL_COLOR_BUFFER_BIT);
    GL11.glBegin(GL11.GL_TRIANGLES);
    GL11.glVertex2f(0f, 0f); GL11.glVertex2f(1f, 0f); GL11.glVertex2f(0f, 1f);
    GL11.glEnd();
    System.out.println("gl=" + GL11.glGetError() + ":" + GL11.glGetString(GL11.GL_VENDOR) + ":" + GL11.glGetString(GL11.GL_VERSION));
    System.out.println("glint=" + GL11.glGetInteger(0x0D33) + ":" + (GL11.glGenTextures() > 0));
    int vs = GL20.glCreateShader(GL20.GL_VERTEX_SHADER);
    GL20.glShaderSource(vs, "void main(){}");
    GL20.glCompileShader(vs);
    int[] ok = new int[1];
    GL20.glGetShaderiv(vs, GL20.GL_COMPILE_STATUS, ok);
    int p = GL20.glCreateProgram();
    GL20.glAttachShader(p, vs); GL20.glLinkProgram(p); GL20.glUseProgram(p);
    int loc = GL20.glGetUniformLocation(p, "uColor");
    System.out.println("shader=" + (vs > 0) + ":" + ok[0] + ":" + (p > 0) + ":" + (loc >= 0));
    canvas.swapBuffers();
    shell.close();
    System.out.println("closed=" + shell.isDisposed());
    display.dispose();
    System.out.println("disposed=" + display.isDisposed());
  }
}
`,
		"org/eclipse/swt/SWT.java": `package org.eclipse.swt;
public class SWT {
  public static final int NONE = 0, PUSH = 8, SHELL_TRIM = 124;
  public static final int Close = 21, Selection = 13, DefaultSelection = 14, Paint = 9, Dispose = 1;
  public static final int ERROR_UNSPECIFIED = 1;
}
`,
		"org/eclipse/swt/events/PaintEvent.java": `package org.eclipse.swt.events;
public class PaintEvent extends TypedEvent { public int x,y,width,height,count; public org.eclipse.swt.graphics.GC gc; }
`,
		"org/eclipse/swt/events/PaintListener.java": `package org.eclipse.swt.events;
public interface PaintListener { void paintControl(PaintEvent e); }
`,
		"org/eclipse/swt/events/SelectionAdapter.java": `package org.eclipse.swt.events;
public abstract class SelectionAdapter implements SelectionListener { public void widgetSelected(SelectionEvent e){} public void widgetDefaultSelected(SelectionEvent e){} }
`,
		"org/eclipse/swt/events/SelectionEvent.java": `package org.eclipse.swt.events;
public class SelectionEvent extends TypedEvent { public int x,y,width,height,detail,stateMask; public String text; public boolean doit; }
`,
		"org/eclipse/swt/events/SelectionListener.java": `package org.eclipse.swt.events;
public interface SelectionListener { void widgetSelected(SelectionEvent e); void widgetDefaultSelected(SelectionEvent e); }
`,
		"org/eclipse/swt/events/ShellEvent.java": `package org.eclipse.swt.events;
public class ShellEvent extends TypedEvent { public boolean doit; }
`,
		"org/eclipse/swt/events/ShellListener.java": `package org.eclipse.swt.events;
public interface ShellListener { void shellClosed(ShellEvent e); }
`,
		"org/eclipse/swt/events/TypedEvent.java": `package org.eclipse.swt.events;
import org.eclipse.swt.widgets.*;
public class TypedEvent { public Object source, data; public Display display; public Widget widget; public long time; }
`,
		"org/eclipse/swt/graphics/GC.java": `package org.eclipse.swt.graphics;
public class GC { public void dispose(){} }
`,
		"org/eclipse/swt/graphics/Point.java": `package org.eclipse.swt.graphics;
public class Point { public int x, y; public Point(){} public Point(int x,int y){this.x=x;this.y=y;} }
`,
		"org/eclipse/swt/graphics/Rectangle.java": `package org.eclipse.swt.graphics;
public class Rectangle { public int x,y,width,height; public Rectangle(){} public Rectangle(int x,int y,int w,int h){this.x=x;this.y=y;width=w;height=h;} }
`,
		"org/eclipse/swt/opengl/GLCanvas.java": `package org.eclipse.swt.opengl;
import org.eclipse.swt.widgets.*;
public class GLCanvas extends Canvas {
  public GLCanvas(Composite p,int s,GLData d){super(p,s);} public void setCurrent(){} public void swapBuffers(){} public boolean isCurrent(){return false;}
}
`,
		"org/eclipse/swt/opengl/GLData.java": `package org.eclipse.swt.opengl;
public class GLData { public boolean doubleBuffer = true; public int depthSize = 24; }
`,
		"org/eclipse/swt/widgets/Button.java": `package org.eclipse.swt.widgets;
import org.eclipse.swt.events.*;
public class Button extends Control { public Button(Composite p,int s){} public void setText(String s){} public String getText(){return null;} public void addSelectionListener(SelectionListener l){} public void setSelection(boolean b){} public boolean getSelection(){return false;} }
`,
		"org/eclipse/swt/widgets/Canvas.java": `package org.eclipse.swt.widgets;
public class Canvas extends Composite { public Canvas(Composite p,int s){super(p,s);} }
`,
		"org/eclipse/swt/widgets/Composite.java": `package org.eclipse.swt.widgets;
public class Composite extends Control { public Composite(Composite p,int s){} public Control[] getChildren(){return null;} }
`,
		"org/eclipse/swt/widgets/Control.java": `package org.eclipse.swt.widgets;
import org.eclipse.swt.events.*; import org.eclipse.swt.graphics.*;
public class Control extends Widget {
  public void setText(String s){} public String getText(){return null;}
  public void setBounds(int x,int y,int w,int h){} public void setBounds(Rectangle r){} public Rectangle getBounds(){return null;}
  public void setSize(int w,int h){} public Point getSize(){return null;} public Point getLocation(){return null;}
  public void setVisible(boolean v){} public boolean isVisible(){return false;} public boolean getVisible(){return false;}
  public void setEnabled(boolean e){} public boolean isEnabled(){return false;}
  public void setLayoutData(Object o){} public Object getLayoutData(){return null;} public void pack(){}
  public void setToolTipText(String s){} public String getToolTipText(){return null;}
  public void redraw(){} public void update(){} public void setFocus(){} public Shell getShell(){return null;}
  public Point computeSize(int w,int h){return null;} public void addPaintListener(PaintListener l){}
  public void addSelectionListener(SelectionListener l){}
  public Rectangle getClientArea(){return null;}
}
`,
		"org/eclipse/swt/widgets/Display.java": `package org.eclipse.swt.widgets;
public class Display {
  public Display(){} public void dispose(){} public boolean isDisposed(){return false;}
  public boolean readAndDispatch(){return false;} public void sleep(){} public void wake(){}
  public void asyncExec(Runnable r){} public void syncExec(Runnable r){} public void timerExec(int ms, Runnable r){}
  public Shell[] getShells(){return null;} public Shell getActiveShell(){return null;} public void beep(){}
}
`,
		"org/eclipse/swt/widgets/Event.java": `package org.eclipse.swt.widgets;
import org.eclipse.swt.graphics.*;
public class Event { public Display display; public Object data; public Widget widget; public int type,x,y,width,height,detail,button,keyCode,stateMask; public char character; public String text; public boolean doit; public GC gc; }
`,
		"org/eclipse/swt/widgets/Label.java": `package org.eclipse.swt.widgets;
public class Label extends Control { public Label(Composite p,int s){} public void setText(String s){} public String getText(){return null;} }
`,
		"org/eclipse/swt/widgets/Listener.java": `package org.eclipse.swt.widgets;
public interface Listener { void handleEvent(Event e); }
`,
		"org/eclipse/swt/widgets/Shell.java": `package org.eclipse.swt.widgets;
import org.eclipse.swt.events.*;
public class Shell extends Composite {
  public Shell(Display d){super(null,0);} public Shell(Display d,int s){super(null,s);}
  public void open(){} public void close(){} public void setText(String s){} public String getText(){return null;}
  public void setSize(int w,int h){} public void setBounds(int x,int y,int w,int h){}
  public void setDefaultButton(Button b){} public Button getDefaultButton(){return null;}
  public void addShellListener(ShellListener l){}
}
`,
		"org/eclipse/swt/widgets/Text.java": `package org.eclipse.swt.widgets;
public class Text extends Control { public Text(Composite p,int s){} public void setText(String s){} public String getText(){return null;} public void setEditable(boolean b){} public void setSelection(int i){} public void setSelection(int a,int b){} public String getSelectionText(){return null;} }
`,
		"org/eclipse/swt/widgets/Widget.java": `package org.eclipse.swt.widgets;
public class Widget { public void dispose(){} public boolean isDisposed(){return false;} public Object getData(){return null;} public void setData(Object o){} public void setData(String k,Object v){} public Object getData(String k){return null;} public Display getDisplay(){return null;} public int getStyle(){return 0;} public void notifyListeners(int t, Event e){} }
`,
		"org/lwjgl/opengl/GL.java": `package org.lwjgl.opengl;
public class GL { public static GLCapabilities createCapabilities(){return null;} public static GLCapabilities getCapabilities(){return null;} }
`,
		"org/lwjgl/opengl/GL11.java": `package org.lwjgl.opengl;
public class GL11 {
  public static final int GL_COLOR_BUFFER_BIT=0x4000, GL_DEPTH_TEST=0x0B71, GL_VENDOR=0x1F00, GL_VERSION=0x1F02, GL_TRIANGLES=4;
  public static void glClearColor(float r,float g,float b,float a){}
  public static void glClear(int m){} public static void glEnable(int c){}
  public static void glBegin(int m){} public static void glVertex2f(float x,float y){} public static void glEnd(){}
  public static int glGetError(){return 0;} public static String glGetString(int n){return null;}
  public static int glGenTextures(){return 0;} public static int glGetInteger(int n){return 0;}
}
`,
		"org/lwjgl/opengl/GL20.java": `package org.lwjgl.opengl;
public class GL20 {
  public static final int GL_VERTEX_SHADER=0x8B31, GL_FRAGMENT_SHADER=0x8B30, GL_COMPILE_STATUS=0x8B81, GL_LINK_STATUS=0x8B82;
  public static int glCreateShader(int t){return 0;} public static void glShaderSource(int s,CharSequence src){}
  public static void glCompileShader(int s){} public static void glGetShaderiv(int s,int p,int[] out){}
  public static void glDeleteShader(int s){} public static int glCreateProgram(){return 0;}
  public static void glAttachShader(int p,int s){} public static void glLinkProgram(int p){}
  public static void glUseProgram(int p){} public static int glGetUniformLocation(int p,CharSequence n){return 0;}
  public static void glDeleteProgram(int p){}
}
`,
		"org/lwjgl/opengl/GLCapabilities.java": `package org.lwjgl.opengl;
public class GLCapabilities {}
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
	bin := filepath.Join(tmp, "swt-opengl")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, filepath.Join(src, "Main.java"))
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("binary failed: code=%d\n%s\n%s", got.code, got.err, got.out)
	}
	for _, want := range []string{
		"title=Hello SWT size=320x120",
		"label=Hello, World! bounds=10,10,160,24",
		"visible=true active=true",
		"selection=true seen=clicked:",
		"dispatch=true dispatch2=false ticks=11",
		"canvas=true",
		"gl=0:jc:4.5 (Core Profile) jc",
		"glint=16384:true",
		"shader=true:1:true:true",
		"closed=true",
		"disposed=true",
	} {
		if !strings.Contains(got.out, want) {
			t.Fatalf("missing %q in output:\n%s\nstderr:\n%s", want, got.out, got.err)
		}
	}
}
