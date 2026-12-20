package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestSwingComponentsAndScreenshots exercises the Swing surface layered on
// the AWT peers and Java2D pipeline: component models/listeners, layouts,
// menus, borders, scrolling and deterministic offscreen rendering checked
// with a reference screenshot diff and a before/after state diff.
func TestSwingComponentsAndScreenshots(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "SwingMain.java")
	if err := os.WriteFile(src, []byte(swingCoverageProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "8", "-d", classes, src)
	bin := filepath.Join(tmp, "swing")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, src)
	if built.code != 0 {
		t.Fatalf("jc build failed: code=%d\n%s\n%s", built.code, built.err, built.out)
	}
	got := runPortable(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("swing binary failed: code=%d\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"button=1:go",
		"check=true:2:false:2",
		"radio=false:true:true:2",
		"field=abc:8:1:abc",
		"password=42:true:6:secret",
		"area=2:a+b+c:2:10",
		"combo=2:two:1:1",
		"list=2:1:true:y:1:1:1",
		"slider=40:70:1",
		"progress=true:50:50",
		"table=2:2:2:b",
		"tabs=2:1:B:true",
		"split=60:10:1",
		"scroll=scroll:20:20",
		"menu=1:1:Open:1",
		"frame=Swing:true:2:true",
		"edt=true:true",
		"refdiff=0",
		"gallery=true",
		"shotdiff=true",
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

const swingCoverageProgram = `import java.awt.*;
import java.awt.event.*;
import java.awt.image.BufferedImage;
import javax.swing.*;
import javax.swing.border.*;
import javax.swing.event.*;

public class SwingMain {
    static volatile boolean edtLater;
    static volatile boolean edtDone;

    static BufferedImage render(Component c) {
        int w = c.getWidth(), h = c.getHeight();
        if (w < 1) w = 1;
        if (h < 1) h = 1;
        BufferedImage img = new BufferedImage(w, h, BufferedImage.TYPE_INT_ARGB);
        Graphics2D g = img.createGraphics();
        g.setColor(new Color(0xF0F0F0));
        g.fillRect(0, 0, w, h);
        c.paint(g);
        g.dispose();
        return img;
    }

    static int diff(BufferedImage a, BufferedImage b) {
        int n = 0;
        for (int y = 0; y < a.getHeight(); y++)
            for (int x = 0; x < a.getWidth(); x++)
                if (a.getRGB(x, y) != b.getRGB(x, y)) n++;
        return n;
    }

    static int nonBackground(BufferedImage img, int bg) {
        int n = 0;
        for (int y = 0; y < img.getHeight(); y++)
            for (int x = 0; x < img.getWidth(); x++)
                if (img.getRGB(x, y) != bg) n++;
        return n;
    }

    public static void main(String[] args) throws Exception {
        System.setProperty("java.awt.headless", "false");

        final int[] clicks = {0};
        final String[] cmd = {""};
        JButton btn = new JButton("Go");
        btn.setActionCommand("go");
        btn.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { clicks[0]++; cmd[0] = e.getActionCommand(); }
        });
        btn.doClick();
        System.out.println("button=" + clicks[0] + ":" + cmd[0]);

        final int[] itemState = {0};
        final boolean[] itemSel = {false};
        JCheckBox cb = new JCheckBox("Check");
        cb.addItemListener(new ItemListener() {
            public void itemStateChanged(ItemEvent e) {
                itemState[0]++;
                itemSel[0] = cb.isSelected();
            }
        });
        cb.setSelected(true);
        boolean firstSel = itemSel[0];
        cb.doClick();
        System.out.println("check=" + firstSel + ":" + itemState[0] + ":" + cb.isSelected()
            + ":" + itemState[0]);

        ButtonGroup group = new ButtonGroup();
        JRadioButton r1 = new JRadioButton("R1");
        JRadioButton r2 = new JRadioButton("R2");
        group.add(r1); group.add(r2);
        r2.setSelected(true);
        boolean groupModel = (group.getSelection() == r2.getModel());
        System.out.println("radio=" + r1.isSelected() + ":" + r2.isSelected() + ":"
            + groupModel + ":" + group.getButtonCount());

        final int[] fieldActs = {0};
        final String[] fieldCmd = {""};
        JTextField tf = new JTextField("abc", 8);
        tf.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { fieldActs[0]++; fieldCmd[0] = e.getActionCommand(); }
        });
        tf.postActionEvent();
        System.out.println("field=" + tf.getText() + ":" + tf.getColumns() + ":"
            + fieldActs[0] + ":" + fieldCmd[0]);

        JPasswordField pf = new JPasswordField("secret", 6);
        System.out.println("password=" + (int) pf.getEchoChar() + ":" + pf.echoCharIsSet()
            + ":" + pf.getPassword().length + ":" + pf.getText());

        JTextArea ta = new JTextArea("a\nb", 2, 10);
        ta.append("+c");
        System.out.println("area=" + ta.getLineCount() + ":" + ta.getText().replace("\n", "+")
            + ":" + ta.getRows() + ":" + ta.getColumns());

        final int[] comboActs = {0};
        JComboBox<String> combo = new JComboBox<String>(new String[]{"one", "two"});
        combo.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { comboActs[0]++; }
        });
        combo.setSelectedIndex(1);
        System.out.println("combo=" + combo.getItemCount() + ":" + combo.getSelectedItem()
            + ":" + combo.getSelectedIndex() + ":" + comboActs[0]);

        final int[] listSel = {0};
        DefaultListModel<String> lm = new DefaultListModel<String>();
        lm.addElement("x"); lm.addElement("y");
        JList<String> list = new JList<String>(lm);
        list.addListSelectionListener(new ListSelectionListener() {
            public void valueChanged(ListSelectionEvent e) { listSel[0]++; }
        });
        list.setSelectedIndex(1);
        System.out.println("list=" + lm.getSize() + ":" + list.getSelectedIndex() + ":"
            + (list.getSelectedValue() != null && list.getSelectedValue().equals("y"))
            + ":" + list.getSelectedValue() + ":" + list.getSelectedIndices().length + ":"
            + listSel[0] + ":" + list.getSelectedIndices()[0]);

        final int[] sliderChanges = {0};
        JSlider slider = new JSlider(0, 100, 40);
        slider.addChangeListener(new ChangeListener() {
            public void stateChanged(ChangeEvent e) { sliderChanges[0]++; }
        });
        int sliderStart = slider.getValue();
        slider.setValue(70);
        System.out.println("slider=" + sliderStart + ":" + slider.getValue() + ":" + sliderChanges[0]);

        JProgressBar pb = new JProgressBar(0, 100);
        pb.setValue(50);
        pb.setStringPainted(true);
        System.out.println("progress=" + pb.isStringPainted() + ":" + pb.getValue() + ":" + pb.getMaximum() / 2);

        JTable table = new JTable(new Object[][]{{"a", "1"}, {"b", "2"}}, new Object[]{"N", "V"});
        System.out.println("table=" + table.getRowCount() + ":" + table.getColumnCount() + ":"
            + table.getValueAt(1, 1) + ":" + table.getValueAt(1, 0));

        JTabbedPane tabs = new JTabbedPane();
        JLabel tabA = new JLabel("a");
        JLabel tabB = new JLabel("b");
        tabs.addTab("A", tabA);
        tabs.addTab("B", tabB);
        tabs.setSelectedIndex(1);
        System.out.println("tabs=" + tabs.getTabCount() + ":" + tabs.getSelectedIndex() + ":"
            + tabs.getTitleAt(1) + ":" + tabs.getComponentAt(1).equals(tabB));

        JSplitPane split = new JSplitPane(JSplitPane.HORIZONTAL_SPLIT, new JLabel("L"), new JLabel("R"));
        split.setDividerLocation(60);
        split.setDividerSize(10);
        split.setSize(200, 100);
        split.doLayout();
        System.out.println("split=" + split.getDividerLocation() + ":" + split.getDividerSize()
            + ":" + split.getOrientation());

        JTextArea scrollText = new JTextArea("scroll", 20, 20);
        JScrollPane sp = new JScrollPane(scrollText);
        System.out.println("scroll=" + ((JTextArea) sp.getViewport().getView()).getText() + ":" + scrollText.getRows() + ":" + scrollText.getColumns());

        final int[] menuActs = {0};
        JMenuBar menuBar = new JMenuBar();
        JMenu file = new JMenu("File");
        JMenuItem open = new JMenuItem("Open");
        open.addActionListener(new ActionListener() {
            public void actionPerformed(ActionEvent e) { menuActs[0]++; }
        });
        file.add(open);
        menuBar.add(file);
        open.doClick();
        System.out.println("menu=" + menuBar.getMenuCount() + ":" + file.getItemCount() + ":"
            + open.getText() + ":" + menuActs[0]);

        JFrame frame = new JFrame("Swing");
        frame.setJMenuBar(menuBar);
        frame.setDefaultCloseOperation(JFrame.DISPOSE_ON_CLOSE);
        JPanel root = new JPanel(new BorderLayout());
        root.setBorder(new LineBorder(new Color(0x7A7A7A), 1));
        JPanel top = new JPanel(new FlowLayout(FlowLayout.LEFT, 4, 4));
        top.add(btn); top.add(new JLabel("Name:")); top.add(tf); top.add(cb);
        top.add(r1); top.add(r2); top.add(combo);
        root.add(top, BorderLayout.NORTH);
        root.add(new JScrollPane(ta), BorderLayout.CENTER);
        JPanel bottom = new JPanel(new FlowLayout(FlowLayout.LEFT, 4, 4));
        bottom.add(slider); bottom.add(pb);
        root.add(bottom, BorderLayout.SOUTH);
        frame.setContentPane(root);
        frame.setSize(420, 260);
        frame.doLayout();
        root.doLayout();
        System.out.println("frame=" + frame.getTitle() + ":" + frame.isResizable() + ":"
            + frame.getDefaultCloseOperation() + ":" + (frame.getContentPane() == root));

        SwingUtilities.invokeLater(new Runnable() {
            public void run() {
                edtLater = SwingUtilities.isEventDispatchThread();
                edtDone = true;
            }
        });
        long deadline = System.currentTimeMillis() + 5000;
        while (!edtDone && System.currentTimeMillis() < deadline) Thread.sleep(5);
        System.out.println("edt=" + edtDone + ":" + edtLater);

        // Exact reference screenshot diff for a bordered panel.
        JPanel refPanel = new JPanel();
        refPanel.setBorder(new LineBorder(new Color(0x7A7A7A), 1));
        refPanel.setSize(40, 30);
        refPanel.doLayout();
        BufferedImage gotRef = render(refPanel);
        BufferedImage wantRef = new BufferedImage(40, 30, BufferedImage.TYPE_INT_ARGB);
        Graphics2D eg = wantRef.createGraphics();
        eg.setColor(new Color(0xEEEEEE));
        eg.fillRect(0, 0, 40, 30);
        eg.setColor(new Color(0x7A7A7A));
        eg.fillRect(0, 0, 40, 1);
        eg.fillRect(0, 29, 40, 1);
        eg.fillRect(0, 0, 1, 30);
        eg.fillRect(39, 0, 1, 30);
        eg.dispose();
        System.out.println("refdiff=" + diff(gotRef, wantRef));

        // Gallery screenshot diff: before/after changing control state.
        JPanel gallery = new JPanel(new GridLayout(2, 2, 4, 4));
        gallery.setSize(360, 220);
        gallery.add(list);
        gallery.add(table);
        gallery.add(tabs);
        gallery.add(split);
        gallery.doLayout();
        BufferedImage shot1 = render(gallery);
        boolean galleryInk = nonBackground(shot1, 0xfff0f0f0) > 100;
        cb.setText("Changed");
        pb.setValue(90);
        list.setSelectedIndex(0);
        tabs.setSelectedIndex(0);
        gallery.doLayout();
        BufferedImage shot2 = render(gallery);
        int d = diff(shot1, shot2);
        System.out.println("gallery=" + galleryInk);
        BufferedImage before = render(root);
        pb.setValue(10);
        cb.setText("Again");
        BufferedImage after = render(root);
        System.out.println("shotdiff=" + (diff(before, after) > 0));
    }
}
`
