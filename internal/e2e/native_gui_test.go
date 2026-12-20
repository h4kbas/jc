package e2e

import (
	"os"
	"path/filepath"
	"runtime"
	"strings"
	"testing"
)

// TestNativeGUISwingPeers opens a real native Swing window, captures it with
// java.awt.Robot, checks native font metrics and delivers a synthesized native
// mouse click to the Swing EDT. It is opt-in (JC_NATIVE_GUI_TEST=1) so the fast
// portable T4 suite still runs on display-less hosts; CI drives it under Xvfb.
func TestNativeGUISwingPeers(t *testing.T) {
	if os.Getenv("JC_NATIVE_GUI_TEST") != "1" {
		t.Skip("set JC_NATIVE_GUI_TEST=1 on a host with a display server")
	}
	if runtime.GOOS == "linux" && os.Getenv("DISPLAY") == "" {
		t.Skip("DISPLAY not set")
	}
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "NativeSwing.java")
	if err := os.WriteFile(src, []byte(nativeSwingProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "native-swing")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	t.Setenv("JC_GUI", "native")
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("native swing binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"headless=false",
		"screen=true:true",
		"fonts=true:true",
		"metrics=true",
		"shot=true:true",
		"click=1",
		"disposed=true",
	}
	lines := strings.Split(strings.TrimRight(got.out, "\n"), "\n")
	if len(lines) != len(want) {
		t.Fatalf("got %d lines, want %d\nstdout:\n%s\nstderr:\n%s", len(lines), len(want), got.out, got.err)
	}
	for i, w := range want {
		if lines[i] != w {
			t.Fatalf("line %d = %q, want %q\nfull stdout:\n%s\nstderr:\n%s", i+1, lines[i], w, got.out, got.err)
		}
	}
}

// TestNativeGUIJavaFXPeers exercises the native Glass peer path for JavaFX:
// Stage.show creates a native window, renders the scene graph into it and
// Robot captures the rendered pixels. Skips when OpenJFX jars are absent.
func TestNativeGUIJavaFXPeers(t *testing.T) {
	if os.Getenv("JC_NATIVE_GUI_TEST") != "1" {
		t.Skip("set JC_NATIVE_GUI_TEST=1 on a host with a display server")
	}
	if runtime.GOOS == "linux" && os.Getenv("DISPLAY") == "" {
		t.Skip("DISPLAY not set")
	}
	need(t, "javac")
	jc := buildJC(t)
	root := repoRoot(t)
	jars := []string{
		javaFXJar(t, root, "base"),
		javaFXJar(t, root, "graphics"),
		javaFXJar(t, root, "controls"),
	}
	cp := strings.Join(jars, string(os.PathListSeparator))
	tmp := t.TempDir()
	src := filepath.Join(tmp, "NativeFX.java")
	if err := os.WriteFile(src, []byte(nativeFXProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-cp", cp, "-d", classes, src)
	bin := filepath.Join(tmp, "native-fx")
	built := run(t, "", jc, "build", "-cp", cp, "-o", bin, filepath.Join(classes, "NativeFX.class"))
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	t.Setenv("JC_GUI", "native")
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("native javafx binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"showing=true",
		"shot=true:true",
		"hidden=true",
	}
	lines := strings.Split(strings.TrimRight(got.out, "\n"), "\n")
	if len(lines) != len(want) {
		t.Fatalf("got %d lines, want %d\nstdout:\n%s\nstderr:\n%s", len(lines), len(want), got.out, got.err)
	}
	for i, w := range want {
		if lines[i] != w {
			t.Fatalf("line %d = %q, want %q\nfull stdout:\n%s\nstderr:\n%s", i+1, lines[i], w, got.out, got.err)
		}
	}
}

const nativeSwingProgram = `import java.awt.*;
import java.awt.event.*;
import java.awt.image.BufferedImage;
import javax.swing.*;

public class NativeSwing {
    static volatile int clicks = 0;
    static class PaintPanel extends JPanel {
        PaintPanel() { setOpaque(true); setLayout(null); }
        protected void paintComponent(Graphics g) {
            super.paintComponent(g);
            g.setColor(new Color(10, 20, 200));
            g.fillRect(0, 0, getWidth(), getHeight());
            g.setColor(new Color(20, 200, 30));
            g.fillRect(8, 8, 20, 20);
        }
    }
    public static void main(String[] args) throws Exception {
        System.setProperty("java.awt.headless", "false");
        System.out.println("headless=" + GraphicsEnvironment.isHeadless());
        Toolkit tk = Toolkit.getDefaultToolkit();
        Dimension d = tk.getScreenSize();
        System.out.println("screen=" + (d.width > 0 && d.height > 0) + ":" + (tk.getScreenResolution() > 0));
        String[] fams = GraphicsEnvironment.getLocalGraphicsEnvironment().getAvailableFontFamilyNames();
        int fonts = GraphicsEnvironment.getLocalGraphicsEnvironment().getAllFonts().length;
        System.out.println("fonts=" + (fams.length > 0) + ":" + (fonts > 0));
        Font font = new Font("Dialog", Font.BOLD, 16);
        FontMetrics fm = tk.getFontMetrics(font);
        System.out.println("metrics=" + (fm.getAscent() > 0 && fm.getDescent() > 0
            && fm.getHeight() > 0 && fm.stringWidth("Hello World") > 0));
        JFrame frame = new JFrame("Native");
        frame.setDefaultCloseOperation(JFrame.DISPOSE_ON_CLOSE);
        PaintPanel panel = new PaintPanel();
        final JButton button = new JButton("Click");
        button.setBounds(40, 40, 90, 30);
        button.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { clicks++; }
        });
        panel.add(button);
        frame.setContentPane(panel);
        frame.setSize(180, 120);
        frame.setLocation(30, 30);
        frame.setVisible(true);
        Thread.sleep(300);
        Robot robot = new Robot();
        Point loc = frame.getLocationOnScreen();
        BufferedImage shot = robot.createScreenCapture(new Rectangle(loc.x, loc.y, frame.getWidth(), frame.getHeight()));
        int blue = 0;
        for (int y = 0; y < shot.getHeight(); y++) {
            for (int x = 0; x < shot.getWidth(); x++) {
                int p = shot.getRGB(x, y);
                int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
                if (r < 60 && g < 60 && b > 150) blue++;
            }
        }
        System.out.println("shot=" + (shot.getWidth() == 180 && shot.getHeight() == 120) + ":" + (blue > 100));
        Point bp = button.getLocationOnScreen();
        robot.mouseMove(bp.x + button.getWidth() / 2, bp.y + button.getHeight() / 2);
        robot.mousePress(InputEvent.BUTTON1_DOWN_MASK);
        robot.mouseRelease(InputEvent.BUTTON1_DOWN_MASK);
        Thread.sleep(300);
        System.out.println("click=" + clicks);
        frame.dispose();
        System.out.println("disposed=" + !frame.isShowing());
    }
}
`

const nativeFXProgram = `import javafx.application.Application;
import javafx.scene.Scene;
import javafx.scene.layout.Pane;
import javafx.scene.paint.Color;
import javafx.scene.shape.Rectangle;
import javafx.stage.Stage;
import java.awt.Point;
import java.awt.Robot;
import java.awt.image.BufferedImage;

public class NativeFX extends Application {
    public static void main(String[] args) { launch(args); }
    public void start(Stage stage) throws Exception {
        Pane root = new Pane();
        Rectangle rect = new Rectangle(0, 0, 200, 150);
        rect.setFill(Color.rgb(20, 200, 40));
        root.getChildren().add(rect);
        Scene scene = new Scene(root, 200, 150);
        stage.setTitle("NativeFX");
        stage.setX(50);
        stage.setY(50);
        stage.setScene(scene);
        stage.show();
        System.out.println("showing=" + stage.isShowing());
        Thread.sleep(250);
        Robot robot = new Robot();
        BufferedImage shot = robot.createScreenCapture(new java.awt.Rectangle(50, 50, 200, 150));
        int green = 0;
        for (int y = 0; y < shot.getHeight(); y++) {
            for (int x = 0; x < shot.getWidth(); x++) {
                int p = shot.getRGB(x, y);
                int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
                if (g > 150 && r < 80 && b < 100) green++;
            }
        }
        System.out.println("shot=" + (shot.getWidth() == 200 && shot.getHeight() == 150) + ":" + (green > 100));
        stage.close();
        System.out.println("hidden=" + !stage.isShowing());
    }
}
`
