package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestJava2DRenderingAndFonts exercises the Java2D pipeline natively: shapes,
// paths, antialiasing, affine transforms, strokes, paints/compositing,
// transformed image drawing and embedded font rasterization.
func TestJava2DRenderingAndFonts(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "Java2DMain.java")
	if err := os.WriteFile(src, []byte(java2dCoverageProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "java2d")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	got := runPortable(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("java2d binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"path=true:false:true",
		"shapes=true:true:true:2:90",
		"aa=true:true",
		"transform=true:true:true:true:2",
		"stroke=true:true:true",
		"gradient=true:true:true",
		"text=true:true:true:95",
		"image=true:true",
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

const java2dCoverageProgram = `import java.awt.*;
import java.awt.font.FontRenderContext;
import java.awt.geom.*;
import java.awt.image.BufferedImage;

public class Java2DMain {
    static BufferedImage black(int w, int h) {
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_ARGB);
        Graphics2D g = img.createGraphics();
        g.setColor(Color.BLACK);
        g.fillRect(0, 0, w, h);
        g.dispose();
        return img;
    }
    public static void main(String[] args) {
        BufferedImage img = black(32, 32);
        Graphics2D g = img.createGraphics();
        Path2D.Double path = new Path2D.Double();
        path.moveTo(2, 2);
        path.lineTo(28, 2);
        path.lineTo(2, 28);
        path.closePath();
        g.setColor(Color.RED);
        g.fill(path);
        System.out.println("path=" + path.contains(10, 10) + ":" + path.contains(20, 20)
            + ":" + (img.getRGB(5, 5) == 0xffff0000));

        BufferedImage shapeImg = black(32, 32);
        Graphics2D sg = shapeImg.createGraphics();
        sg.setColor(Color.WHITE);
        sg.fill(new Ellipse2D.Double(4, 4, 24, 24));
        Arc2D.Double arc = new Arc2D.Double(0, 0, 20, 20, 0, 90, Arc2D.PIE);
        RoundRectangle2D.Double rr = new RoundRectangle2D.Double(0, 0, 10, 10, 4, 4);
        System.out.println("shapes=" + (shapeImg.getRGB(16, 16) == 0xffffffff)
            + ":" + (shapeImg.getRGB(5, 5) == 0xff000000)
            + ":" + (rr.getArcWidth() == 4.0 && rr.getArcHeight() == 4.0)
            + ":" + arc.getArcType() + ":" + (int) arc.getAngleExtent());

        long sumOff = 0, sumOn = 0;
        BufferedImage off = black(32, 32);
        Graphics2D go = off.createGraphics();
        go.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_OFF);
        go.setColor(Color.WHITE);
        go.fill(new Ellipse2D.Double(4, 4, 21, 21));
        BufferedImage on = black(32, 32);
        Graphics2D gn = on.createGraphics();
        gn.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        gn.setColor(Color.WHITE);
        gn.fill(new Ellipse2D.Double(4, 4, 21, 21));
        for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
            int po = off.getRGB(x, y), pn = on.getRGB(x, y);
            sumOff += ((po >> 16) & 255) + ((po >> 8) & 255) + (po & 255);
            sumOn += ((pn >> 16) & 255) + ((pn >> 8) & 255) + (pn & 255);
        }
        System.out.println("aa=" + (sumOn != sumOff) + ":" + (sumOn > 0));

        BufferedImage ti = black(16, 16);
        Graphics2D tg = ti.createGraphics();
        tg.scale(2.0, 2.0);
        tg.setColor(Color.RED);
        tg.fillRect(1, 1, 2, 2);
        System.out.println("transform=" + (ti.getRGB(2, 2) == 0xffff0000)
            + ":" + (ti.getRGB(5, 5) == 0xffff0000)
            + ":" + (ti.getRGB(1, 1) == 0xff000000)
            + ":" + (ti.getRGB(6, 6) == 0xff000000)
            + ":" + (int) tg.getTransform().getScaleX());

        BufferedImage si = black(16, 16);
        Graphics2D sxg = si.createGraphics();
        sxg.setColor(Color.WHITE);
        sxg.setStroke(new BasicStroke(4f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        sxg.drawLine(2, 8, 13, 8);
        System.out.println("stroke=" + (si.getRGB(8, 8) == 0xffffffff)
            + ":" + (si.getRGB(8, 6) == 0xffffffff)
            + ":" + (si.getRGB(8, 5) == 0xff000000));

        BufferedImage gi = black(32, 8);
        Graphics2D gg = gi.createGraphics();
        gg.setPaint(new GradientPaint(0f, 0f, Color.RED, 31f, 0f, Color.BLUE));
        gg.fillRect(0, 0, 32, 8);
        int gl = gi.getRGB(0, 4), gr = gi.getRGB(31, 4);
        boolean gradOk = ((gl >> 16) & 255) > 200 && (gl & 255) < 60
            && (gr & 255) > 200 && ((gr >> 16) & 255) < 60;
        BufferedImage ci = black(4, 4);
        Graphics2D cg = ci.createGraphics();
        cg.setComposite(AlphaComposite.getInstance(AlphaComposite.SRC_OVER, 0.5f));
        cg.setColor(Color.WHITE);
        cg.fillRect(0, 0, 4, 4);
        int cp = ci.getRGB(0, 0);
        int cr = (cp >> 16) & 255;
        boolean compOk = cr >= 126 && cr <= 130 && ((cp & 255) >= 126) && ((cp >> 24) & 255) == 255;
        System.out.println("gradient=" + gradOk + ":" + compOk + ":" + (gradOk && compOk));

        BufferedImage txt = black(64, 20);
        Graphics2D tdg = txt.createGraphics();
        tdg.setColor(Color.WHITE);
        Font font = new Font("Dialog", Font.BOLD, 14);
        tdg.setFont(font);
        tdg.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        tdg.drawString("Hi", 2.0f, 15.0f);
        int ink = 0;
        for (int y = 0; y < 20; y++) for (int x = 0; x < 64; x++) {
            if ((txt.getRGB(x, y) & 0xffffff) != 0) ink++;
        }
        Rectangle2D fb = font.getStringBounds("Hi", new FontRenderContext(null, false, false));
        System.out.println("text=" + (ink > 0) + ":" + (fb.getWidth() > 0)
            + ":" + (fb.getHeight() > 0) + ":" + font.getNumGlyphs());

        BufferedImage src = new BufferedImage(2, 2, BufferedImage.TYPE_INT_ARGB);
        src.setRGB(0, 0, 0xffff0000);
        src.setRGB(1, 0, 0xff00ff00);
        src.setRGB(0, 1, 0xff0000ff);
        src.setRGB(1, 1, 0xffffffff);
        BufferedImage dst = black(8, 8);
        Graphics2D dg = dst.createGraphics();
        AffineTransform tx = new AffineTransform();
        tx.translate(2, 2);
        tx.scale(2, 2);
        dg.drawImage(src, tx, null);
        System.out.println("image=" + (dst.getRGB(3, 3) == 0xffff0000)
            + ":" + (dst.getRGB(5, 5) == 0xffffffff));
    }
}
`
