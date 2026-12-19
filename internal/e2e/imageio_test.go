package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestImageIOAndImageCodecs differentially checks image transforms, the
// ImageIO registry/SPIs and streams, and native PNG/JPEG/GIF/BMP/WBMP codecs
// against HotSpot, including roundtrips and cross-reader/writer fixtures.
func TestImageIOAndImageCodecs(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "ImgTest.java")
	if err := os.WriteFile(src, []byte(imageIOTestProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	jcBin := filepath.Join(tmp, "imgtest")
	built := run(t, tmp, jc, "build", "-cp", classes, "-o", jcBin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	jvm := func(args ...string) result {
		return run(t, tmp, "java", append([]string{"-cp", classes, "ImgTest"}, args...)...)
	}
	jcb := func(args ...string) result {
		return run(t, tmp, jcBin, args...)
	}
	runMode := func(name string, args ...string) {
		t.Helper()
		want := jvm(args...)
		if want.code != 0 {
			t.Fatalf("%s JVM failed: code=%d\nstdout:\n%s\nstderr:\n%s", name, want.code, want.out, want.err)
		}
		got := jcb(args...)
		if got.code != 0 {
			t.Fatalf("%s jc failed: code=%d\nstdout:\n%s\nstderr:\n%s", name, got.code, got.out, got.err)
		}
		if got.out != want.out {
			t.Fatalf("%s output mismatch\n--- JVM ---\n%s\n--- jc ---\n%s", name, want.out, got.out)
		}
	}

	t.Run("transforms", func(t *testing.T) {
		runMode("transforms", "transforms")
		got := jcb("transforms")
		for _, line := range []string{
			"nn_type=1",
			"hint_types=2:1:3:1",
			"nn_uniform=ff000064:ff000064:8x8",
			"rs1_alpha=1x1:ff1e1638:ff1e1619",
			"gray_ok=true",
			"conv_ok=true",
		} {
			if !hasLine(got.out, line) {
				t.Fatalf("missing transform expectation %q in:\n%s", line, got.out)
			}
		}
	})

	t.Run("registry", func(t *testing.T) {
		runMode("registry", "registry")
		got := jcb("registry")
		for _, line := range []string{
			"names=true:true:true:true:true:true",
			"mimes=true:true:true:true:true:true",
			"suffixes=true:true:true:true:true:true:true",
			"fmt_png=true:true:png:true:true",
			"fmt_jpeg=true:true:jpeg:true:true",
			"fmt_gif=true:true:gif:true:true",
			"fmt_bmp=true:true:bmp:true:true",
			"fmt_wbmp=true:true:wbmp:true:true",
			"providers=true:true",
			"custom=true:true:custom",
			"custom_gone=true",
		} {
			if !hasLine(got.out, line) {
				t.Fatalf("missing registry expectation %q in:\n%s", line, got.out)
			}
		}
	})

	t.Run("streams", func(t *testing.T) {
		runMode("streams", "streams")
		got := jcb("streams")
		for _, line := range []string{
			"stream_hex=12345678abcd01fb0102030405060708:16",
			"stream_vals=12345678:abcd:1:-5:102030405060708",
			"le=78563412cdab:12345678:abcd:true",
		} {
			if !hasLine(got.out, line) {
				t.Fatalf("missing stream expectation %q in:\n%s", line, got.out)
			}
		}
	})

	t.Run("codecs", func(t *testing.T) {
		jvmDir := filepath.Join(tmp, "jvm-codecs")
		jcDir := filepath.Join(tmp, "jc-codecs")
		if err := os.MkdirAll(jvmDir, 0o755); err != nil {
			t.Fatal(err)
		}
		if err := os.MkdirAll(jcDir, 0o755); err != nil {
			t.Fatal(err)
		}
		for name, r := range map[string]result{
			"jvm gen": jvm("gen", jvmDir),
			"jc gen":  jcb("gen", jcDir),
		} {
			if r.code != 0 || strings.TrimSpace(r.out) != "gen=true" {
				t.Fatalf("%s failed: code=%d out=%q err=%q", name, r.code, r.out, r.err)
			}
		}
		want := strings.Join([]string{
			"read_png=true:true:true:10x7",
			"read_jpeg=true:true:true:16x12",
			"read_gif=true:true:true:10x7",
			"read_bmp=true:true:true:10x7",
			"read_wbmp=true:true:true:10x7",
		}, "\n") + "\n"
		cases := []struct {
			name string
			run  func(...string) result
			dir  string
		}{
			{"jvm reads jvm", jvm, jvmDir},
			{"jc reads jvm", jcb, jvmDir},
			{"jvm reads jc", jvm, jcDir},
			{"jc reads jc", jcb, jcDir},
		}
		for _, tc := range cases {
			r := tc.run("inspect", tc.dir)
			if r.code != 0 {
				t.Fatalf("%s failed: code=%d\nstdout:\n%s\nstderr:\n%s", tc.name, r.code, r.out, r.err)
			}
			if r.out != want {
				t.Fatalf("%s output mismatch\n--- got ---\n%s\n--- want ---\n%s", tc.name, r.out, want)
			}
		}
	})

	t.Run("reader-writer-streams", func(t *testing.T) {
		jvmDir := filepath.Join(tmp, "jvm-rw")
		jcDir := filepath.Join(tmp, "jc-rw")
		if err := os.MkdirAll(jvmDir, 0o755); err != nil {
			t.Fatal(err)
		}
		if err := os.MkdirAll(jcDir, 0o755); err != nil {
			t.Fatal(err)
		}
		wantRun := jvm("rw", jvmDir)
		if wantRun.code != 0 {
			t.Fatalf("JVM rw failed: code=%d\n%s\n%s", wantRun.code, wantRun.out, wantRun.err)
		}
		gotRun := jcb("rw", jcDir)
		if gotRun.code != 0 {
			t.Fatalf("jc rw failed: code=%d\n%s\n%s", gotRun.code, gotRun.out, gotRun.err)
		}
		if gotRun.out != wantRun.out {
			t.Fatalf("rw output mismatch\n--- JVM ---\n%s\n--- jc ---\n%s", wantRun.out, gotRun.out)
		}
		want := strings.Join([]string{
			"rw_png=true:true:true",
			"rw_jpeg=true:true:true",
			"rw_gif=true:true:true",
			"rw_bmp=true:true:true",
			"rw_wbmp=true:true:true",
			"sub=3x2:true",
			"write_param=true:2",
		}, "\n") + "\n"
		if gotRun.out != want {
			t.Fatalf("rw output mismatch\n--- got ---\n%s\n--- want ---\n%s", gotRun.out, want)
		}
	})
}

func hasLine(out, line string) bool {
	for _, l := range strings.Split(strings.TrimRight(out, "\n"), "\n") {
		if l == line {
			return true
		}
	}
	return false
}

const imageIOTestProgram = `import java.awt.Rectangle;
import java.awt.RenderingHints;
import java.awt.color.ColorSpace;
import java.awt.geom.AffineTransform;
import java.awt.image.BufferedImage;
import java.awt.image.BufferedImageOp;
import java.awt.image.ByteLookupTable;
import java.awt.image.RescaleOp;
import java.awt.image.AffineTransformOp;
import java.awt.image.LookupOp;
import java.awt.image.ColorConvertOp;
import java.awt.image.ConvolveOp;
import java.awt.image.Kernel;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.ByteOrder;
import java.util.Iterator;
import java.util.Locale;
import javax.imageio.IIOImage;
import javax.imageio.ImageIO;
import javax.imageio.ImageReadParam;
import javax.imageio.ImageReader;
import javax.imageio.ImageWriteParam;
import javax.imageio.ImageWriter;
import javax.imageio.spi.IIORegistry;
import javax.imageio.spi.ImageReaderSpi;
import javax.imageio.spi.ImageWriterSpi;
import javax.imageio.stream.FileImageInputStream;
import javax.imageio.stream.FileImageOutputStream;
import javax.imageio.stream.ImageInputStream;
import javax.imageio.stream.ImageOutputStream;
import javax.imageio.stream.MemoryCacheImageInputStream;
import javax.imageio.stream.MemoryCacheImageOutputStream;

public class ImgTest {
    static final String[] FORMATS = {"png", "jpeg", "gif", "bmp", "wbmp"};

    static String ext(String fmt) { return fmt.equals("jpeg") ? "jpg" : fmt; }
    static String lower(String s) { return s.toLowerCase(); }
    static boolean has(String[] a, String want) {
        for (int i = 0; i < a.length; i++) if (a[i] != null && lower(a[i]).equals(want)) return true;
        return false;
    }
    static String hex(byte[] b) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < b.length && i < 32; i++) {
            int v = b[i] & 255;
            if (v < 16) sb.append('0');
            sb.append(Integer.toHexString(v));
        }
        return sb.toString();
    }
    static String hx(int v) {
        String s = Integer.toHexString(v);
        while (s.length() < 8) s = "0" + s;
        return s;
    }
    static int hash(BufferedImage im) {
        int h = 1;
        for (int y = 0; y < im.getHeight(); y++)
            for (int x = 0; x < im.getWidth(); x++) h = h * 31 + im.getRGB(x, y);
        return h;
    }
    static void dump(String name, BufferedImage im) {
        System.out.println(name + "=" + im.getWidth() + "x" + im.getHeight() + ":" + hx(hash(im)) + ":" + hx(im.getRGB(0, 0)));
    }

    static BufferedImage transformSource() {
        BufferedImage im = new BufferedImage(4, 4, BufferedImage.TYPE_INT_ARGB);
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < 4; x++)
                im.setRGB(x, y, ((0x80 + x * 20) << 24) | ((x * 50 + 20) << 16)
                        | ((y * 50 + 30) << 8) | ((x + y) * 20 + 15));
        return im;
    }

    static void transforms() {
        BufferedImage src = transformSource();
        dump("src", src);
        AffineTransformOp nn = new AffineTransformOp(AffineTransform.getScaleInstance(2.0, 2.0),
                AffineTransformOp.TYPE_NEAREST_NEIGHBOR);
        System.out.println("nn_type=" + nn.getInterpolationType());
        BufferedImageOp asInterface = nn;
        dump("nn2x", asInterface.filter(src, null));
        dump("nnHalf", new AffineTransformOp(AffineTransform.getScaleInstance(0.5, 0.5),
                AffineTransformOp.TYPE_NEAREST_NEIGHBOR).filter(src, null));
        dump("nnTrans", new AffineTransformOp(AffineTransform.getTranslateInstance(1.3, 0.7),
                AffineTransformOp.TYPE_NEAREST_NEIGHBOR).filter(src, null));
        RenderingHints hb = new RenderingHints(RenderingHints.KEY_INTERPOLATION,
                RenderingHints.VALUE_INTERPOLATION_BILINEAR);
        RenderingHints hn = new RenderingHints(RenderingHints.KEY_INTERPOLATION,
                RenderingHints.VALUE_INTERPOLATION_NEAREST_NEIGHBOR);
        RenderingHints hc = new RenderingHints(RenderingHints.KEY_INTERPOLATION,
                RenderingHints.VALUE_INTERPOLATION_BICUBIC);
        System.out.println("hint_types="
                + new AffineTransformOp(new AffineTransform(), hb).getInterpolationType() + ":"
                + new AffineTransformOp(new AffineTransform(), hn).getInterpolationType() + ":"
                + new AffineTransformOp(new AffineTransform(), hc).getInterpolationType() + ":"
                + new AffineTransformOp(new AffineTransform(), (RenderingHints) null).getInterpolationType());

        BufferedImage uniform = new BufferedImage(4, 4, BufferedImage.TYPE_INT_ARGB);
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) uniform.setRGB(x, y, 0xff000064);
        BufferedImage scaled = new AffineTransformOp(AffineTransform.getScaleInstance(2.0, 2.0),
                AffineTransformOp.TYPE_NEAREST_NEIGHBOR).filter(uniform, null);
        System.out.println("nn_uniform=" + hx(scaled.getRGB(0, 0)) + ":" + hx(scaled.getRGB(1, 1))
                + ":" + scaled.getWidth() + "x" + scaled.getHeight());

        BufferedImage alpha = new BufferedImage(1, 1, BufferedImage.TYPE_INT_ARGB);
        alpha.setRGB(0, 0, 0xff3c2d32);
        dump("rs1_alpha", new RescaleOp(0.5f, 0f, null).filter(alpha, null));
        dump("rs1", new RescaleOp(0.5f, 10f, null).filter(src, null));
        dump("rs3", new RescaleOp(new float[]{0.5f, 0.25f, 0.75f},
                new float[]{10f, 20f, 30f}, null).filter(src, null));
        dump("rs4", new RescaleOp(new float[]{0.5f, 0.25f, 0.75f, 0.8f},
                new float[]{10f, 20f, 30f, 40f}, null).filter(src, null));

        byte[] inv = new byte[256];
        for (int i = 0; i < 256; i++) inv[i] = (byte) (255 - i);
        dump("lookup", new LookupOp(new ByteLookupTable(0, inv), null).filter(src, null));

        BufferedImage gray = new ColorConvertOp(ColorSpace.getInstance(ColorSpace.CS_GRAY), null)
                .filter(src, null);
        int gp = gray.getRGB(0, 0);
        boolean grayOk = gray.getWidth() == 4 && gray.getHeight() == 4
                && ((gp >> 16) & 255) == ((gp >> 8) & 255) && ((gp >> 8) & 255) == (gp & 255);
        System.out.println("gray_ok=" + grayOk);
        Kernel k = new Kernel(3, 3, new float[]{1f / 9f, 1f / 9f, 1f / 9f,
                1f / 9f, 1f / 9f, 1f / 9f, 1f / 9f, 1f / 9f, 1f / 9f});
        ConvolveOp co = new ConvolveOp(k, ConvolveOp.EDGE_NO_OP, null);
        BufferedImage conv = co.filter(src, null);
        System.out.println("conv_ok=" + (conv.getWidth() == 4 && conv.getHeight() == 4
                && co.getKernel().getWidth() == 3 && co.getEdgeCondition() == ConvolveOp.EDGE_NO_OP));
    }

    static class CustomReaderSpi extends ImageReaderSpi {
        public CustomReaderSpi() {}
        public String getVendorName() { return "JC"; }
        public String getVersion() { return "1.0"; }
        public String[] getFormatNames() { return new String[]{"custom"}; }
        public String[] getFileSuffixes() { return new String[]{"cus"}; }
        public String[] getMIMETypes() { return new String[]{"image/x-custom"}; }
        public String getPluginClassName() { return "ImgTest$CustomReaderSpi"; }
        public String getDescription(Locale l) { return "custom reader"; }
        public boolean canDecodeInput(Object source) { return false; }
        public ImageReader createReaderInstance(Object extension) { return null; }
    }

    static void registry() throws Exception {
        System.out.println("names=" + has(ImageIO.getReaderFormatNames(), "png")
                + ":" + has(ImageIO.getReaderFormatNames(), "jpeg")
                + ":" + has(ImageIO.getReaderFormatNames(), "gif")
                + ":" + has(ImageIO.getReaderFormatNames(), "bmp")
                + ":" + has(ImageIO.getReaderFormatNames(), "wbmp")
                + ":" + has(ImageIO.getWriterFormatNames(), "wbmp"));
        System.out.println("mimes=" + has(ImageIO.getReaderMIMETypes(), "image/png")
                + ":" + has(ImageIO.getReaderMIMETypes(), "image/jpeg")
                + ":" + has(ImageIO.getReaderMIMETypes(), "image/gif")
                + ":" + has(ImageIO.getReaderMIMETypes(), "image/bmp")
                + ":" + has(ImageIO.getReaderMIMETypes(), "image/vnd.wap.wbmp")
                + ":" + has(ImageIO.getWriterMIMETypes(), "image/png"));
        System.out.println("suffixes=" + has(ImageIO.getReaderFileSuffixes(), "png")
                + ":" + has(ImageIO.getReaderFileSuffixes(), "jpg")
                + ":" + has(ImageIO.getReaderFileSuffixes(), "jpeg")
                + ":" + has(ImageIO.getReaderFileSuffixes(), "gif")
                + ":" + has(ImageIO.getReaderFileSuffixes(), "bmp")
                + ":" + has(ImageIO.getReaderFileSuffixes(), "wbmp")
                + ":" + has(ImageIO.getWriterFileSuffixes(), "jpg"));
        for (int i = 0; i < FORMATS.length; i++) {
            String fmt = FORMATS[i];
            Iterator<ImageReader> rit = ImageIO.getImageReadersByFormatName(fmt);
            boolean hr = rit.hasNext();
            String rname = hr ? lower(rit.next().getFormatName()) : "";
            Iterator<ImageWriter> wit = ImageIO.getImageWritersByFormatName(fmt);
            boolean hw = wit.hasNext();
            ImageWriter w = hw ? wit.next() : null;
            boolean mapped = false;
            if (hr && hw) {
                Iterator<ImageReader> r2 = ImageIO.getImageReadersByFormatName(fmt);
                ImageReader rr = r2.next();
                ImageWriter w2 = ImageIO.getImageWriter(rr);
                ImageReader r3 = ImageIO.getImageReader(w);
                mapped = w2 != null && r3 != null && lower(r3.getFormatName()).equals(fmt);
            }
            boolean bySuffix = ImageIO.getImageReadersBySuffix(ext(fmt)).hasNext()
                    && ImageIO.getImageWritersBySuffix(ext(fmt)).hasNext();
            System.out.println("fmt_" + fmt + "=" + hr + ":" + hw + ":" + rname + ":" + mapped + ":" + bySuffix);
        }
        IIORegistry reg = IIORegistry.getDefaultInstance();
        int nr = 0, nw = 0;
        Iterator<ImageReaderSpi> rit = reg.getServiceProviders(ImageReaderSpi.class, true);
        while (rit.hasNext()) { rit.next(); nr++; }
        Iterator<ImageWriterSpi> wit = reg.getServiceProviders(ImageWriterSpi.class, true);
        while (wit.hasNext()) { wit.next(); nw++; }
        System.out.println("providers=" + (nr > 0) + ":" + (nw > 0));
        CustomReaderSpi custom = new CustomReaderSpi();
        reg.registerServiceProvider(custom);
        boolean seen = false;
        Iterator<ImageReaderSpi> cit = reg.getServiceProviders(ImageReaderSpi.class, true);
        while (cit.hasNext()) { if (cit.next() == custom) seen = true; }
        System.out.println("custom=" + reg.contains(custom) + ":" + seen + ":" + custom.getFormatNames()[0]);
        reg.deregisterServiceProvider(custom);
        System.out.println("custom_gone=" + (!reg.contains(custom)));
    }

    static void streams() throws Exception {
        ByteArrayOutputStream bos = new ByteArrayOutputStream();
        MemoryCacheImageOutputStream out = new MemoryCacheImageOutputStream(bos);
        out.writeInt(0x12345678);
        out.writeShort(0xabcd);
        out.writeBoolean(true);
        out.writeByte(-5);
        out.writeLong(0x0102030405060708L);
        out.flush();
        byte[] bytes = bos.toByteArray();
        out.close();
        System.out.println("stream_hex=" + hex(bytes) + ":" + bytes.length);
        MemoryCacheImageInputStream in = new MemoryCacheImageInputStream(new ByteArrayInputStream(bytes));
        int b = in.readBoolean() ? 1 : 0;
        in.close();
        MemoryCacheImageInputStream in2 = new MemoryCacheImageInputStream(new ByteArrayInputStream(bytes));
        System.out.println("stream_vals=" + Integer.toHexString(in2.readInt()) + ":"
                + Integer.toHexString(in2.readUnsignedShort()) + ":" + (in2.readBoolean() ? 1 : 0) + ":"
                + in2.readByte() + ":" + Long.toHexString(in2.readLong()));
        in2.close();
        ByteArrayOutputStream bos2 = new ByteArrayOutputStream();
        MemoryCacheImageOutputStream le = new MemoryCacheImageOutputStream(bos2);
        le.setByteOrder(ByteOrder.LITTLE_ENDIAN);
        le.writeInt(0x12345678);
        le.writeShort(0xabcd);
        le.flush();
        byte[] leBytes = bos2.toByteArray();
        le.close();
        MemoryCacheImageInputStream leIn = new MemoryCacheImageInputStream(new ByteArrayInputStream(leBytes));
        leIn.setByteOrder(ByteOrder.LITTLE_ENDIAN);
        System.out.println("le=" + hex(leBytes) + ":" + Integer.toHexString(leIn.readInt()) + ":"
                + Integer.toHexString(leIn.readUnsignedShort()) + ":" + (leIn.getByteOrder() == ByteOrder.LITTLE_ENDIAN));
        leIn.close();
        System.out.println("bool=" + b);
    }

    static BufferedImage sourceFor(String fmt) {
        if (fmt.equals("wbmp")) {
            BufferedImage im = new BufferedImage(10, 7, BufferedImage.TYPE_BYTE_BINARY);
            for (int y = 0; y < 7; y++)
                for (int x = 0; x < 10; x++)
                    im.setRGB(x, y, ((x / 2 + y / 2) % 2 == 0) ? 0xffffffff : 0xff000000);
            return im;
        }
        if (fmt.equals("gif") || fmt.equals("bmp")) {
            BufferedImage im = new BufferedImage(10, 7, BufferedImage.TYPE_INT_RGB);
            int[] pal = {0xff102030, 0xffe04020, 0xff20c060, 0xfff0e020};
            for (int y = 0; y < 7; y++)
                for (int x = 0; x < 10; x++)
                    im.setRGB(x, y, pal[(x / 2 + y) % pal.length]);
            return im;
        }
        if (fmt.equals("png")) {
            BufferedImage im = new BufferedImage(10, 7, BufferedImage.TYPE_INT_ARGB);
            int[] pal = {0xff102030, 0xc0e04020, 0x8020c060, 0x40f0e020, 0x00ff00ff, 0xffffffff};
            for (int y = 0; y < 7; y++)
                for (int x = 0; x < 10; x++)
                    im.setRGB(x, y, pal[(x + y * 2) % pal.length]);
            return im;
        }
        BufferedImage im = new BufferedImage(16, 12, BufferedImage.TYPE_INT_RGB);
        for (int y = 0; y < 12; y++)
            for (int x = 0; x < 16; x++) {
                int r = (x < 8) ? (x * 30 + 10) : (230 - (x - 8) * 20);
                int g = (y < 6) ? (y * 35 + 20) : (220 - (y - 6) * 25);
                int bl = ((x / 4 + y / 3) % 3 == 0) ? 40 : 190;
                im.setRGB(x, y, 0xff000000 | (r << 16) | (g << 8) | bl);
            }
        return im;
    }

    static boolean pixelsMatch(BufferedImage a, BufferedImage b, String fmt) {
        if (a == null || b == null) return false;
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return false;
        if (fmt.equals("jpeg")) {
            int sum = 0;
            int n = a.getWidth() * a.getHeight();
            for (int y = 0; y < a.getHeight(); y++)
                for (int x = 0; x < a.getWidth(); x++) {
                    int pa = a.getRGB(x, y), pb = b.getRGB(x, y);
                    int dr = ((pa >> 16) & 255) - ((pb >> 16) & 255); if (dr < 0) dr = -dr;
                    int dg = ((pa >> 8) & 255) - ((pb >> 8) & 255); if (dg < 0) dg = -dg;
                    int db = (pa & 255) - (pb & 255); if (db < 0) db = -db;
                    sum += dr + dg + db;
                }
            return sum <= n * 3 * 35;
        }
        for (int y = 0; y < a.getHeight(); y++)
            for (int x = 0; x < a.getWidth(); x++)
                if (a.getRGB(x, y) != b.getRGB(x, y)) return false;
        return true;
    }

    static void gen(String dirName) throws Exception {
        File dir = new File(dirName);
        dir.mkdirs();
        for (int i = 0; i < FORMATS.length; i++) {
            String fmt = FORMATS[i];
            BufferedImage im = sourceFor(fmt);
            File f = new File(dir, "test." + ext(fmt));
            boolean ok = ImageIO.write(im, fmt, f);
            if (!ok || !f.isFile() || f.length() == 0) throw new RuntimeException("write failed " + fmt);
        }
        System.out.println("gen=true");
    }

    static void inspect(String dirName) throws Exception {
        File dir = new File(dirName);
        for (int i = 0; i < FORMATS.length; i++) {
            String fmt = FORMATS[i];
            File f = new File(dir, "test." + ext(fmt));
            BufferedImage want = sourceFor(fmt);
            BufferedImage byFile = ImageIO.read(f);
            FileInputStream fis = new FileInputStream(f);
            BufferedImage byStream = ImageIO.read(fis);
            fis.close();
            FileImageInputStream fiis = new FileImageInputStream(f);
            BufferedImage byImageStream = ImageIO.read(fiis);
            System.out.println("read_" + fmt + "=" + pixelsMatch(want, byFile, fmt) + ":"
                    + pixelsMatch(want, byStream, fmt) + ":" + pixelsMatch(want, byImageStream, fmt)
                    + ":" + byFile.getWidth() + "x" + byFile.getHeight());
        }
    }

    static void readerWriter(String dirName) throws Exception {
        File dir = new File(dirName);
        dir.mkdirs();
        for (int i = 0; i < FORMATS.length; i++) {
            String fmt = FORMATS[i];
            BufferedImage src = sourceFor(fmt);
            File f = new File(dir, "rw." + ext(fmt));
            ImageWriter w = ImageIO.getImageWritersByFormatName(fmt).next();
            ImageOutputStream fos = new FileImageOutputStream(f);
            w.setOutput(fos);
            w.write(src);
            fos.flush();
            fos.close();
            ImageReader r = ImageIO.getImageReadersByFormatName(fmt).next();
            ImageInputStream fis = new FileImageInputStream(f);
            r.setInput(fis);
            int n = r.getNumImages(true);
            BufferedImage back = r.read(0);
            boolean ok = n == 1 && r.getWidth(0) == src.getWidth() && r.getHeight(0) == src.getHeight()
                    && pixelsMatch(src, back, fmt);
            fis.close();
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            ImageWriter w2 = ImageIO.getImageWritersByFormatName(fmt).next();
            ImageOutputStream mos = new MemoryCacheImageOutputStream(bos);
            w2.setOutput(mos);
            w2.write(src);
            mos.flush();
            mos.close();
            byte[] data = bos.toByteArray();
            ImageReader r2 = ImageIO.getImageReadersByFormatName(fmt).next();
            ImageInputStream mis = new MemoryCacheImageInputStream(new ByteArrayInputStream(data));
            r2.setInput(mis);
            BufferedImage back2 = r2.read(0);
            boolean ok2 = pixelsMatch(src, back2, fmt);
            mis.close();
            System.out.println("rw_" + fmt + "=" + ok + ":" + ok2 + ":" + (data.length > 0));
        }
        // ImageReadParam region/subsampling on PNG
        BufferedImage png = sourceFor("png");
        ByteArrayOutputStream pngOut = new ByteArrayOutputStream();
        ImageIO.write(png, "png", pngOut);
        ImageReader pr = ImageIO.getImageReadersByFormatName("png").next();
        ImageInputStream pis = new MemoryCacheImageInputStream(new ByteArrayInputStream(pngOut.toByteArray()));
        pr.setInput(pis);
        ImageReadParam p = pr.getDefaultReadParam();
        p.setSourceRegion(new Rectangle(1, 1, 6, 4));
        p.setSourceSubsampling(2, 2, 0, 0);
        BufferedImage sub = pr.read(0, p);
        boolean subOk = sub.getWidth() == 3 && sub.getHeight() == 2;
        for (int y = 0; y < 2 && subOk; y++)
            for (int x = 0; x < 3; x++)
                if (sub.getRGB(x, y) != png.getRGB(1 + x * 2, 1 + y * 2)) { subOk = false; break; }
        pis.close();
        System.out.println("sub=" + sub.getWidth() + "x" + sub.getHeight() + ":" + subOk);
        // ImageWriteParam + IIOImage with explicit compression
        ByteArrayOutputStream wpOut = new ByteArrayOutputStream();
        ImageWriter pw = ImageIO.getImageWritersByFormatName("png").next();
        ImageOutputStream wos = new MemoryCacheImageOutputStream(wpOut);
        pw.setOutput(wos);
        ImageWriteParam wparam = pw.getDefaultWriteParam();
        wparam.setCompressionMode(ImageWriteParam.MODE_EXPLICIT);
        wparam.setCompressionQuality(0.5f);
        pw.write(null, new IIOImage(png, null, null), wparam);
        wos.flush();
        wos.close();
        BufferedImage wpBack = ImageIO.read(new ByteArrayInputStream(wpOut.toByteArray()));
        System.out.println("write_param=" + pixelsMatch(png, wpBack, "png") + ":" + wparam.getCompressionMode());
    }

    public static void main(String[] args) throws Exception {
        if (args.length == 0) throw new RuntimeException("mode required");
        String mode = args[0];
        if (mode.equals("transforms")) transforms();
        else if (mode.equals("registry")) registry();
        else if (mode.equals("streams")) streams();
        else if (mode.equals("gen")) gen(args[1]);
        else if (mode.equals("inspect")) inspect(args[1]);
        else if (mode.equals("rw")) readerWriter(args[1]);
        else throw new RuntimeException("unknown mode " + mode);
    }
}
`
