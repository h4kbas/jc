package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestJavaFXSceneGraphControlsAndProperties exercises the portable headless
// JavaFX compatibility runtime against the real OpenJFX 21 API jars: the app
// is compiled with javac using javafx-base/graphics/controls jars, then jc
// builds and runs the resulting bytecode with those jars on the classpath.
// Covers Application.launch, Stage/Scene, controls, layouts, properties and
// bindings, events, Canvas, WritableImage pixels and scene snapshots.
func TestJavaFXSceneGraphControlsAndProperties(t *testing.T) {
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
	src := filepath.Join(tmp, "Main.java")
	if err := os.WriteFile(src, []byte(javaFXProgram), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	if err := os.MkdirAll(classes, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "21", "-cp", cp, "-d", classes, src)
	bin := filepath.Join(tmp, "javafx")
	built := run(t, "", jc, "build", "-cp", cp, "-o", bin, filepath.Join(classes, "Main.class"))
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := runPortable(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("binary failed: code=%d\n%s\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"title=HelloFX root=true",
		"label=Clicked children=2 row=2",
		"field=Init:Type:false",
		"prop=Bound bp=true ip=3 concat=v=Bound seen=bp=0->1;action=true;",
		"px=ffff0000",
		"snap=10x10:ff008000",
		"canvas=ff0000ff",
		"later=true",
		"showing=false",
		"stop=true",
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

func javaFXJar(t *testing.T, root, module string) string {
	t.Helper()
	matches, err := filepath.Glob(filepath.Join(root, "testdata/jars", "javafx-"+module+"-*.jar"))
	if err != nil {
		t.Fatal(err)
	}
	for _, path := range matches {
		if st, err := os.Stat(path); err == nil && st.Size() > 100000 {
			return path
		}
	}
	t.Skipf("OpenJFX %s jar missing; run scripts/fetch-test-jars.sh", module)
	return ""
}

const javaFXProgram = `import javafx.application.Application;
import javafx.application.Platform;
import javafx.scene.Scene;
import javafx.scene.control.*;
import javafx.scene.layout.*;
import javafx.scene.paint.Color;
import javafx.scene.shape.Rectangle;
import javafx.scene.shape.Circle;
import javafx.scene.canvas.Canvas;
import javafx.scene.image.WritableImage;
import javafx.stage.Stage;
import javafx.geometry.Insets;
import javafx.geometry.Pos;
import javafx.beans.property.*;
import javafx.beans.binding.Bindings;

public class Main extends Application {
  static String seen = "";
  public static void main(String[] args) { launch(args); }
  public void start(Stage stage) {
    Label label = new Label("Hello");
    Button button = new Button("Click");
    TextField field = new TextField("Init");
    field.setPromptText("Type");
    field.setEditable(false);
    StringProperty p = new SimpleStringProperty("Init");
    BooleanProperty bp = new SimpleBooleanProperty(false);
    IntegerProperty ip = new SimpleIntegerProperty(2);
    bp.addListener((obs, o, n) -> seen += "bp=" + o + "->" + n + ";");
    bp.set(true);
    ip.set(3);
    p.set("Changed");
    label.textProperty().bind(p);
    p.set("Bound");
    button.setOnAction(e -> { label.setText("Clicked"); seen += "action=" + (e.getTarget() == button) + ";"; });
    HBox row = new HBox(4, label, button);
    VBox root = new VBox(10);
    root.setPadding(new Insets(5));
    root.setAlignment(Pos.CENTER);
    root.getChildren().addAll(row, field);
    Scene scene = new Scene(root, 320, 240);
    stage.setTitle("HelloFX");
    stage.setScene(scene);
    stage.show();
    button.fire();
    String bound = Bindings.concat("v=", p).getValue();
    System.out.println("title=" + stage.getTitle() + " root=" + (scene.getRoot() == root));
    System.out.println("label=" + label.getText() + " children=" + root.getChildren().size() + " row=" + row.getChildren().size());
    System.out.println("field=" + field.getText() + ":" + field.getPromptText() + ":" + field.isEditable());
    System.out.println("prop=" + p.get() + " bp=" + bp.get() + " ip=" + ip.get() + " concat=" + bound + " seen=" + seen);
    WritableImage img = new WritableImage(10, 10);
    img.getPixelWriter().setArgb(1, 2, 0xffff0000);
    System.out.println("px=" + Integer.toHexString(img.getPixelReader().getArgb(1, 2)));
    Rectangle rect = new Rectangle(10, 10);
    rect.setFill(Color.RED);
    Circle circle = new Circle(2, 2, 2);
    circle.setFill(Color.GREEN);
    Scene shapeScene = new Scene(new javafx.scene.Group(rect, circle), 10, 10);
    WritableImage snap = shapeScene.snapshot(null);
    System.out.println("snap=" + (int)snap.getWidth() + "x" + (int)snap.getHeight()
        + ":" + Integer.toHexString(snap.getPixelReader().getArgb(2, 2)));
    Canvas canvas = new Canvas(8, 8);
    canvas.getGraphicsContext2D().setFill(Color.BLUE);
    canvas.getGraphicsContext2D().fillRect(0, 0, 8, 8);
    WritableImage csnap = new Scene(new javafx.scene.Group(canvas), 8, 8).snapshot(null);
    System.out.println("canvas=" + Integer.toHexString(csnap.getPixelReader().getArgb(3, 3)));
    Platform.runLater(() -> System.out.println("later=true"));
    stage.close();
    System.out.println("showing=" + stage.isShowing());
  }
  public void stop() { System.out.println("stop=true"); }
}
`
