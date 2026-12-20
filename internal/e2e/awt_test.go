package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestAWTPeersAndEventLoop exercises the portable AWT surface end to end:
// headless gating, peers/controls/menus/layouts and listener dispatch, EDT
// invokeLater/invokeAndWait/posting, graphics/images, fonts, clipboard and
// virtual printing. The program is compiled with javac and run natively; the
// output is deterministic and checked line by line.
func TestAWTPeersAndEventLoop(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "AwtMain.java")
	if err := os.WriteFile(src, []byte(awtCoverageProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)

	bin := filepath.Join(tmp, "awt")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	got := runPortable(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("awt binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"headless=true:gate=frame+clip",
		"headless2=false:screen=1920x1080:96",
		"env=5:Dialog:5",
		"frame=Main:false:200x100:0,0,200,20:0,20,20,80:20,20,180,80",
		"flow=6,7,30,20;42,7,20,20",
		"grid=0,0,48,28:52,0:52,32",
		"card=false:true",
		"menu=1:4:Open:true:true:Save:true",
		"controls=abc:10:42:true",
		"text=line1+2:2:20:line1+2",
		"check=Check:false:2:false:false:true:true",
		"choice=2:1:two",
		"list=2:true:2:a:2",
		"scroll=1:7:0:100:10:2:10:5:7",
		"boxes=1:true:true",
		"container=11",
		"dialog=D2:false:false",
		"action=1:go-cmd",
		"window=opened:closed:false",
		"edt-later=true:1:false",
		"edt-andwait=true:11:true:false",
		"edt-post=1",
		"image=8x8:1:ffff0000:ff0000ff:2x2:On",
		"font=Dialog:Dialog:16:1:true:false:false",
		"derived=0:10",
		"metrics=21:19:4:0:20:5:13:9:Dialog",
		"clip=TestClip:true:2:clip-text:next:one:true",
		"sysclip=System Clipboard:sys:application/x-java-serialized-object:java.lang.String",
		"flavor=java.awt.datatransfer.DataFlavor[mimetype=text/plain;representationclass=java.lang.String;charset=utf-8]",
		"printjob=AWTPRINT:2:true:3",
		"page=1:612x792:0:300x200:20,10,260,180",
		"print=3:p0:612x792:true,p1:612x792:true,p2:612x792:true,",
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

const awtCoverageProgram = `import java.awt.*;
import java.awt.datatransfer.*;
import java.awt.event.*;
import java.awt.image.BufferedImage;
import java.awt.print.*;

public class AwtMain {
    static volatile boolean edtLater;
    static volatile boolean edtAndWait;
    static volatile boolean nestedThrew;
    static volatile int ticks;

    static String flavorStringFromHelper() throws ClassNotFoundException {
        return new DataFlavor("text/plain; charset=utf-8; class=java.lang.String").toString();
    }

    static int printCalls;
    static String printSeen = "";
    static PrinterJob activeJob;

    static class PrintProbe implements Printable {
        public int print(Graphics graphics, PageFormat pageFormat, int pageIndex) {
            printCalls++;
            String tag = "p" + pageIndex + ":" + (int) pageFormat.getWidth() + "x" + (int) pageFormat.getHeight();
            if (graphics instanceof PrinterGraphics) {
                PrinterGraphics pg = (PrinterGraphics) graphics;
                tag += ":" + (pg.getPrinterJob() == activeJob);
            }
            printSeen += tag + ",";
            graphics.setColor(Color.BLACK);
            graphics.fillRect(0, 0, 8, 8);
            return Printable.PAGE_EXISTS;
        }
    }

    public static void main(String[] args) throws Exception {
        boolean headless = GraphicsEnvironment.isHeadless();
        String gate = "";
        try { new Frame(); } catch (HeadlessException e) { gate += "frame"; }
        try { Toolkit.getDefaultToolkit().getSystemClipboard(); } catch (HeadlessException e) { gate += "+clip"; }
        System.out.println("headless=" + headless + ":gate=" + gate);

        System.setProperty("java.awt.headless", "false");
        Toolkit tk = Toolkit.getDefaultToolkit();
        System.out.println("headless2=" + GraphicsEnvironment.isHeadless() + ":screen="
            + (int) tk.getScreenSize().getWidth() + "x" + (int) tk.getScreenSize().getHeight() + ":" + tk.getScreenResolution());
        String[] fams = GraphicsEnvironment.getLocalGraphicsEnvironment().getAvailableFontFamilyNames();
        System.out.println("env=" + fams.length + ":" + fams[0] + ":"
            + GraphicsEnvironment.getLocalGraphicsEnvironment().getAllFonts().length);

        // Components, layouts, menus and listener dispatch.
        Frame frame = new Frame("Init");
        frame.setTitle("Main");
        frame.setResizable(false);
        frame.setSize(200, 100);
        BorderLayout border = new BorderLayout(2, 3);
        frame.setLayout(border);
        final String[] wseen = {""};
        frame.addWindowListener(new WindowListener() {
            public void windowOpened(WindowEvent e) { wseen[0] += "opened"; }
            public void windowClosing(WindowEvent e) {}
            public void windowClosed(WindowEvent e) { wseen[0] += ":closed"; }
            public void windowIconified(WindowEvent e) {}
            public void windowDeiconified(WindowEvent e) {}
            public void windowActivated(WindowEvent e) {}
            public void windowDeactivated(WindowEvent e) {}
        });

        Button north = new Button("Go");
        north.setPreferredSize(new Dimension(100, 20));
        north.setActionCommand("go-cmd");
        final int[] acts = {0};
        final String[] acmd = {""};
        north.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { acts[0]++; acmd[0] = e.getActionCommand(); }
        });

        Panel center = new Panel(new FlowLayout(FlowLayout.LEFT, 6, 7));
        center.setPreferredSize(new Dimension(80, 40));
        Button flow1 = new Button("F1");
        flow1.setPreferredSize(new Dimension(30, 20));
        Label flow2 = new Label("F2", Label.CENTER);
        flow2.setPreferredSize(new Dimension(20, 20));
        center.add(flow1);
        center.add(flow2);
        Label west = new Label("W");
        west.setPreferredSize(new Dimension(20, 30));
        frame.add(north, BorderLayout.NORTH);
        frame.add(center, BorderLayout.CENTER);
        frame.add(west, BorderLayout.WEST);
        frame.doLayout();
        center.doLayout();
        System.out.println("frame=" + frame.getTitle() + ":" + frame.isResizable() + ":"
            + frame.getWidth() + "x" + frame.getHeight() + ":"
            + north.getX() + "," + north.getY() + "," + north.getWidth() + "," + north.getHeight() + ":"
            + west.getX() + "," + west.getY() + "," + west.getWidth() + "," + west.getHeight() + ":"
            + center.getX() + "," + center.getY() + "," + center.getWidth() + "," + center.getHeight());
        System.out.println("flow=" + flow1.getX() + "," + flow1.getY() + "," + flow1.getWidth() + "," + flow1.getHeight()
            + ";" + flow2.getX() + "," + flow2.getY() + "," + flow2.getWidth() + "," + flow2.getHeight());

        Panel grid = new Panel(new GridLayout(2, 2, 4, 4));
        grid.setSize(100, 60);
        Label g0 = new Label("g0"); g0.setPreferredSize(new Dimension(10, 10));
        Label g1 = new Label("g1"); g1.setPreferredSize(new Dimension(10, 10));
        Label g2 = new Label("g2"); g2.setPreferredSize(new Dimension(10, 10));
        Label g3 = new Label("g3"); g3.setPreferredSize(new Dimension(10, 10));
        grid.add(g0); grid.add(g1); grid.add(g2); grid.add(g3);
        grid.doLayout();
        System.out.println("grid=" + g0.getX() + "," + g0.getY() + "," + g0.getWidth() + "," + g0.getHeight()
            + ":" + g1.getX() + "," + g1.getY() + ":" + g3.getX() + "," + g3.getY());

        CardLayout cards = new CardLayout(1, 1);
        Panel cardPanel = new Panel(cards);
        cardPanel.setSize(50, 30);
        Label cardA = new Label("A");
        Label cardB = new Label("B");
        cardPanel.add(cardA);
        cardPanel.add(cardB);
        cards.addLayoutComponent(cardA, "a");
        cards.addLayoutComponent(cardB, "b");
        cards.show(cardPanel, "b");
        cardPanel.doLayout();
        System.out.println("card=" + cardA.isVisible() + ":" + cardB.isVisible());

        MenuBar bar = new MenuBar();
        Menu file = new Menu("File");
        MenuItem open = new MenuItem("Open");
        CheckboxMenuItem wrap = new CheckboxMenuItem("Wrap", true);
        MenuShortcut sc = new MenuShortcut(83, true);
        MenuItem save = new MenuItem("Save", sc);
        file.add(open);
        file.add(wrap);
        file.add(save);
        file.addSeparator();
        bar.add(file);
        frame.setMenuBar(bar);
        System.out.println("menu=" + frame.getMenuBar().getMenuCount() + ":" + bar.getMenu(0).getItemCount()
            + ":" + open.getLabel() + ":" + open.isEnabled() + ":" + wrap.getState() + ":"
            + save.getActionCommand() + ":" + sc.usesShiftModifier());

        TextField field = new TextField("abc", 10);
        field.setEchoChar('*');
        final TextArea area = new TextArea("line1", 2, 20);
        final String[] textSeen = {""};
        area.addTextListener(new TextListener() {
            public void textValueChanged(TextEvent e) { textSeen[0] = area.getText(); }
        });
        area.append("+2");
        final Checkbox check = new Checkbox("Check", true);
        final String[] itemSeen = {""};
        check.addItemListener(new ItemListener() {
            public void itemStateChanged(ItemEvent e) { itemSeen[0] = e.getStateChange() + ":" + check.getState(); }
        });
        check.setState(false);
        Choice choice = new Choice();
        choice.add("one"); choice.add("two"); choice.select("two");
        List list = new List(3, true);
        list.add("a"); list.add("b"); list.select(0); list.select(1);
        CheckboxGroup group = new CheckboxGroup();
        Checkbox r1 = new Checkbox("R1", group, true);
        Checkbox r2 = new Checkbox("R2", group, false);
        r2.setState(true);
        Scrollbar barScroll = new Scrollbar(Scrollbar.VERTICAL, 5, 10, 0, 100);
        barScroll.setUnitIncrement(2);
        final String[] adjSeen = {""};
        barScroll.addAdjustmentListener(new AdjustmentListener() {
            public void adjustmentValueChanged(AdjustmentEvent e) {
                adjSeen[0] = e.getAdjustmentType() + ":" + e.getValue();
            }
        });
        barScroll.setValue(7);
        ScrollPane scrollPane = new ScrollPane();
        scrollPane.add(new Label("in"));
        Canvas canvas = new Canvas();
        canvas.setSize(20, 10);
        System.out.println("controls=" + field.getText() + ":" + field.getColumns() + ":"
            + (int) field.getEchoChar() + ":" + field.echoCharIsSet());
        System.out.println("text=" + area.getText() + ":" + area.getRows() + ":" + area.getColumns() + ":" + textSeen[0]);
        System.out.println("check=" + check.getLabel() + ":" + check.getState() + ":" + itemSeen[0]
            + ":" + r1.getState() + ":" + r2.getState() + ":" + (group.getSelectedCheckbox() == r2));
        System.out.println("choice=" + choice.getItemCount() + ":" + choice.getSelectedIndex() + ":" + choice.getSelectedItem());
        System.out.println("list=" + list.getItemCount() + ":" + list.isMultipleMode() + ":"
            + list.getSelectedIndexes().length + ":" + list.getSelectedItem() + ":" + list.getSelectedItems().length);
        System.out.println("scroll=" + barScroll.getOrientation() + ":" + barScroll.getValue() + ":"
            + barScroll.getMinimum() + ":" + barScroll.getMaximum() + ":" + barScroll.getVisibleAmount()
            + ":" + barScroll.getUnitIncrement() + ":" + barScroll.getBlockIncrement() + ":" + adjSeen[0]);
        System.out.println("boxes=" + scrollPane.getComponentCount() + ":" + canvas.contains(5, 5) + ":" + canvas.isVisible());

        final int[] cevents = {0};
        Panel eventPanel = new Panel();
        eventPanel.addContainerListener(new ContainerListener() {
            public void componentAdded(ContainerEvent e) { cevents[0]++; }
            public void componentRemoved(ContainerEvent e) { cevents[0] += 10; }
        });
        Button kid = new Button("Kid");
        eventPanel.add(kid);
        eventPanel.remove(kid);
        System.out.println("container=" + cevents[0]);

        Dialog dialog = new Dialog(frame, "D", true);
        dialog.setTitle("D2");
        dialog.setModal(false);
        dialog.setResizable(false);
        System.out.println("dialog=" + dialog.getTitle() + ":" + dialog.isModal() + ":" + dialog.isResizable());

        north.dispatchEvent(new ActionEvent(north, ActionEvent.ACTION_PERFORMED, north.getActionCommand()));
        System.out.println("action=" + acts[0] + ":" + acmd[0]);
        frame.setVisible(false);
        frame.setVisible(true);
        frame.dispose();
        System.out.println("window=" + wseen[0] + ":" + frame.isShowing());

        // EDT: invokeLater, invokeAndWait and posted component events.
        EventQueue.invokeLater(new Runnable() {
            public void run() {
                edtLater = EventQueue.isDispatchThread();
                ticks++;
            }
        });
        long deadline = System.currentTimeMillis() + 5000;
        while (ticks < 1 && System.currentTimeMillis() < deadline) {
            Thread.sleep(5);
        }
        System.out.println("edt-later=" + edtLater + ":" + ticks + ":" + EventQueue.isDispatchThread());

        EventQueue.invokeAndWait(new Runnable() {
            public void run() {
                edtAndWait = EventQueue.isDispatchThread();
                ticks += 10;
                try {
                    EventQueue.invokeAndWait(new Runnable() { public void run() {} });
                } catch (Error ex) {
                    nestedThrew = true;
                } catch (Exception ex) {
                    nestedThrew = true;
                }
            }
        });
        System.out.println("edt-andwait=" + edtAndWait + ":" + ticks + ":" + nestedThrew + ":" + EventQueue.isDispatchThread());

        final int[] posted = {0};
        Button postBtn = new Button("Post");
        postBtn.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { posted[0]++; }
        });
        Toolkit.getDefaultToolkit().getSystemEventQueue().postEvent(
            new ActionEvent(postBtn, ActionEvent.ACTION_PERFORMED, "posted"));
        deadline = System.currentTimeMillis() + 5000;
        while (posted[0] < 1 && System.currentTimeMillis() < deadline) {
            Thread.sleep(5);
        }
        System.out.println("edt-post=" + posted[0]);

        // Graphics and images.
        BufferedImage img = new BufferedImage(8, 8, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = img.createGraphics();
        g.setColor(Color.RED);
        g.fillRect(0, 0, 8, 8);
        int red = img.getRGB(0, 0);
        g.setColor(Color.BLUE);
        g.fillRect(2, 2, 4, 4);
        int blue = img.getRGB(3, 3);
        BufferedImage sub = img.getSubimage(2, 2, 2, 2);
        g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        System.out.println("image=" + img.getWidth() + "x" + img.getHeight() + ":" + img.getType()
            + ":" + Integer.toHexString(red) + ":" + Integer.toHexString(blue) + ":"
            + sub.getWidth() + "x" + sub.getHeight() + ":" + g.getRenderingHint(RenderingHints.KEY_ANTIALIASING));

        // Fonts and metrics.
        Font font = new Font("Dialog", Font.BOLD, 16);
        Font derived = font.deriveFont(Font.PLAIN, 10.0f);
        FontMetrics fm = g.getFontMetrics(font);
        System.out.println("font=" + font.getName() + ":" + font.getFamily() + ":" + font.getSize()
            + ":" + font.getStyle() + ":" + font.isBold() + ":" + font.isItalic() + ":" + font.isPlain());
        System.out.println("derived=" + derived.getStyle() + ":" + derived.getSize());
        System.out.println("metrics=" + fm.getHeight() + ":" + fm.getAscent() + ":" + fm.getDescent()
            + ":" + fm.getLeading() + ":" + fm.getMaxAscent() + ":" + fm.getMaxDescent()
            + ":" + fm.stringWidth("Hi") + ":" + fm.charWidth('W') + ":" + fm.getFont().getName());

        // Clipboard and data flavors.
        Clipboard clip = new Clipboard("TestClip");
        final String[] clipLost = {""};
        ClipboardOwner owner1 = new ClipboardOwner() {
            public void lostOwnership(Clipboard c, Transferable t) { clipLost[0] += "one"; }
        };
        ClipboardOwner owner2 = new ClipboardOwner() {
            public void lostOwnership(Clipboard c, Transferable t) { clipLost[0] += "two"; }
        };
        StringSelection sel = new StringSelection("clip-text");
        clip.setContents(sel, owner1);
        boolean avail = clip.isDataFlavorAvailable(DataFlavor.stringFlavor);
        int flavors = clip.getAvailableDataFlavors().length;
        String data1 = (String) clip.getData(DataFlavor.stringFlavor);
        clip.setContents(new StringSelection("next"), owner2);
        String data2 = (String) clip.getData(DataFlavor.stringFlavor);
        Clipboard sysClip = Toolkit.getDefaultToolkit().getSystemClipboard();
        sysClip.setContents(new StringSelection("sys"), null);
        System.out.println("clip=" + clip.getName() + ":" + avail + ":" + flavors + ":"
            + data1 + ":" + data2 + ":" + clipLost[0] + ":" + sel.isDataFlavorSupported(DataFlavor.stringFlavor));
        System.out.println("sysclip=" + sysClip.getName() + ":" + sysClip.getData(DataFlavor.stringFlavor)
            + ":" + DataFlavor.stringFlavor.getPrimaryType() + "/" + DataFlavor.stringFlavor.getSubType()
            + ":" + DataFlavor.stringFlavor.getParameter("class"));
        String flavorStr = flavorStringFromHelper();
        System.gc();
        System.out.println("flavor=" + flavorStr);

        // Virtual printing.
        PrinterJob job = PrinterJob.getPrinterJob();
        job.setJobName("AWTPRINT");
        job.setCopies(2);
        PageFormat portrait = job.defaultPage();
        Paper paper = new Paper();
        paper.setSize(200, 300);
        paper.setImageableArea(10, 20, 180, 260);
        PageFormat landscape = new PageFormat();
        landscape.setPaper(paper);
        landscape.setOrientation(PageFormat.LANDSCAPE);
        Book book = new Book();
        PrintProbe probe = new PrintProbe();
        book.append(probe, portrait, 3);
        activeJob = job;
        job.setPageable(book);
        job.print();
        job.cancel();
        System.out.println("printjob=" + job.getJobName() + ":" + job.getCopies() + ":"
            + job.isCancelled() + ":" + book.getNumberOfPages());
        System.out.println("page=" + portrait.getOrientation() + ":" + (int) portrait.getWidth() + "x"
            + (int) portrait.getHeight() + ":" + landscape.getOrientation() + ":"
            + (int) landscape.getWidth() + "x" + (int) landscape.getHeight() + ":"
            + (int) landscape.getImageableX() + "," + (int) landscape.getImageableY() + ","
            + (int) landscape.getImageableWidth() + "," + (int) landscape.getImageableHeight());
        System.out.println("print=" + printCalls + ":" + printSeen);
    }
}
`
