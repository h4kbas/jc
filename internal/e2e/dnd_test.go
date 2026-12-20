package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestClipboardDragAndDrop exercises java.datatransfer flavors, FlavorMap,
// clipboard listeners and the portable in-process drag-and-drop pipeline.
func TestClipboardDragAndDrop(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "DndMain.java")
	if err := os.WriteFile(src, []byte(dndCoverageProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "dnd")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	got := runPortable(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("dnd binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"flavor=text:plain:java.io.InputStream:UTF-8:true",
		"reader=true:java.io.Reader",
		"html=selection:fragment:all",
		"select=true",
		"fm=UTF8_STRING:true:text/plain",
		"clip=2:1:two:lost:one",
		"dt=true:true:3",
		"dnd=enter:1:true;over;drop:1:true:drag:end=true:1",
		"src=true:true",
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

const dndCoverageProgram = `import java.awt.*;
import java.awt.datatransfer.*;
import java.awt.dnd.*;
import java.awt.event.*;

public class DndMain {
    static String log = "";
    static String get(Transferable t, DataFlavor f) {
        try { return String.valueOf(t.getTransferData(f)); } catch (Exception e) { return "ERR"; }
    }
    public static void main(String[] args) throws Exception {
        System.setProperty("java.awt.headless", "false");
        DataFlavor plain = new DataFlavor("text/plain; charset=UTF-8");
        System.out.println("flavor=" + plain.getPrimaryType() + ":" + plain.getSubType() + ":"
            + plain.getRepresentationClass().getName() + ":" + plain.getParameter("charset")
            + ":" + plain.equals("text/plain"));
        DataFlavor reader = new DataFlavor("text/plain; class=java.io.Reader; charset=UTF-8");
        System.out.println("reader=" + reader.isRepresentationClassReader() + ":"
            + reader.getRepresentationClass().getName());
        System.out.println("html=" + DataFlavor.selectionHtmlFlavor.getParameter("document") + ":"
            + DataFlavor.fragmentHtmlFlavor.getParameter("document") + ":"
            + DataFlavor.allHtmlFlavor.getParameter("document"));
        System.out.println("select=" + DataFlavor.selectBestTextFlavor(new DataFlavor[]{
            DataFlavor.imageFlavor, plain, DataFlavor.stringFlavor}).equals(DataFlavor.stringFlavor));
        FlavorMap fm = SystemFlavorMap.getDefaultFlavorMap();
        System.out.println("fm=" + fm.getNativesForFlavors(new DataFlavor[]{DataFlavor.stringFlavor}).get(DataFlavor.stringFlavor)
            + ":" + SystemFlavorMap.isJavaMIMEType(SystemFlavorMap.encodeDataFlavor(DataFlavor.stringFlavor))
            + ":" + SystemFlavorMap.decodeJavaMIMEType("JAVA_DATAFLAVOR:text/plain"));

        Clipboard clip = new Clipboard("C");
        final int[] fl = {0};
        clip.addFlavorListener(new FlavorListener() {
            public void flavorsChanged(FlavorEvent e) { fl[0]++; }
        });
        ClipboardOwner o1 = new ClipboardOwner() {
            public void lostOwnership(Clipboard c, Transferable t) {
                log += "lost:" + get(t, DataFlavor.stringFlavor);
            }
        };
        clip.setContents(new StringSelection("one"), o1);
        ClipboardOwner o2 = new ClipboardOwner() {
            public void lostOwnership(Clipboard c, Transferable t) {
                log += ":two:" + get(t, DataFlavor.stringFlavor);
            }
        };
        clip.setContents(new StringSelection("two"), o2);
        System.out.println("clip=" + fl[0] + ":" + clip.getFlavorListeners().length + ":"
            + clip.getData(DataFlavor.stringFlavor) + ":" + log);

        Frame src = new Frame("src");
        src.setBounds(0, 0, 100, 100);
        src.setVisible(true);
        Frame dst = new Frame("dst");
        dst.setBounds(200, 0, 100, 100);
        dst.setVisible(true);
        final String[] dndLog = {""};
        DropTarget dt = new DropTarget(dst, DnDConstants.ACTION_COPY_OR_MOVE, new DropTargetListener() {
            public void dragEnter(DropTargetDragEvent e) {
                dndLog[0] += "enter:" + e.getDropAction() + ":"
                    + e.isDataFlavorSupported(DataFlavor.stringFlavor) + ";";
                e.acceptDrag(DnDConstants.ACTION_COPY);
            }
            public void dragOver(DropTargetDragEvent e) { dndLog[0] += "over;"; }
            public void dropActionChanged(DropTargetDragEvent e) {}
            public void dragExit(DropTargetEvent e) { dndLog[0] += "exit;"; }
            public void drop(DropTargetDropEvent e) {
                dndLog[0] += "drop:" + e.getDropAction() + ":"
                    + e.isDataFlavorSupported(DataFlavor.stringFlavor);
                e.acceptDrop(DnDConstants.ACTION_COPY);
                dndLog[0] += ":" + get(e.getTransferable(), DataFlavor.stringFlavor);
                e.dropComplete(true);
            }
        }, true);
        System.out.println("dt=" + dt.isActive() + ":" + (dst.getDropTarget() == dt) + ":"
            + dt.getDefaultActions());
        DragSource ds = DragSource.getDefaultDragSource();
        final DragSourceListener dsl = new DragSourceListener() {
            public void dragEnter(DragSourceDragEvent e) { log += "dsEnter;"; }
            public void dragOver(DragSourceDragEvent e) {}
            public void dropActionChanged(DragSourceDragEvent e) {}
            public void dragExit(DragSourceEvent e) {}
            public void dragDropEnd(DragSourceDropEvent e) {
                dndLog[0] += ":end=" + e.getDropSuccess() + ":" + e.getDropAction();
            }
        };
        DragGestureRecognizer rec = ds.createDefaultDragGestureRecognizer(src,
            DnDConstants.ACTION_COPY, new DragGestureListener() {
                public void dragGestureRecognized(DragGestureEvent e) {
                    log += "gesture:" + (DragSource.getDragThreshold() == 5);
                    e.startDrag(Cursor.getDefaultCursor(), new StringSelection("drag"), dsl);
                }
            });
        src.dispatchEvent(new MouseEvent(src, MouseEvent.MOUSE_PRESSED,
            System.currentTimeMillis(), InputEvent.BUTTON1_MASK, 10, 10, 1, false, MouseEvent.BUTTON1));
        src.dispatchEvent(new MouseEvent(src, MouseEvent.MOUSE_DRAGGED,
            System.currentTimeMillis(), InputEvent.BUTTON1_MASK, 30, 10, 0, false, MouseEvent.NOBUTTON));
        System.out.println("dnd=" + dndLog[0]);
        System.out.println("src=" + (rec.getComponent() == src) + ":" + (rec.getTriggerEvent() != null));
    }
}
`
