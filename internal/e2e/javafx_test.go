package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

// TestJavaFXSceneGraphControlsAndProperties exercises the portable JavaFX
// compatibility runtime: Application.launch lifecycle, Stage/Scene, controls,
// layouts, properties/bindings/listeners, events, WritableImage pixels and
// scene snapshots.
func TestJavaFXSceneGraphControlsAndProperties(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	tmp := t.TempDir()
	src := filepath.Join(tmp, "src")
	files := map[string]string{
		"Main.java": `import javafx.application.Application;
import javafx.application.Platform;
import javafx.scene.Scene;
import javafx.scene.control.*;
import javafx.scene.layout.*;
import javafx.scene.paint.Color;
import javafx.scene.shape.Rectangle;
import javafx.scene.image.WritableImage;
import javafx.stage.Stage;
import javafx.geometry.Insets;
import javafx.geometry.Pos;
import javafx.beans.property.*;

public class Main extends Application {
  static String seen = "";
  public static void main(String[] args) { launch(args); }
  public void start(Stage stage) {
    Label label = new Label("Hello");
    Button button = new Button("Click");
    StringProperty p = new SimpleStringProperty("Init");
    BooleanProperty bp = new SimpleBooleanProperty(false);
    bp.addListener((obs, o, n) -> seen += "bp=" + o + "->" + n + ";");
    bp.set(true);
    p.set("Changed");
    label.textProperty().bind(p);
    p.set("Bound");
    button.setOnAction(e -> { label.setText("Clicked"); seen += "action=" + (e.getTarget() == button) + ";"; });
    VBox root = new VBox(10);
    root.setPadding(new Insets(5));
    root.setAlignment(Pos.CENTER);
    root.getChildren().addAll(label, button);
    Scene scene = new Scene(root, 320, 240);
    stage.setTitle("HelloFX");
    stage.setScene(scene);
    stage.show();
    button.fire();
    System.out.println("title=" + stage.getTitle() + " root=" + (scene.getRoot() == root));
    System.out.println("label=" + label.getText() + " children=" + root.getChildren().size());
    System.out.println("prop=" + p.get() + " bp=" + bp.get() + " seen=" + seen);
    WritableImage img = new WritableImage(10, 10);
    img.getPixelWriter().setArgb(1, 2, 0xffff0000);
    System.out.println("px=" + Integer.toHexString(img.getPixelReader().getArgb(1, 2)));
    Rectangle rect = new Rectangle(10, 10);
    rect.setFill(Color.RED);
    Scene shapeScene = new Scene(new javafx.scene.Group(rect), 10, 10);
    WritableImage snap = shapeScene.snapshot(null);
    System.out.println("snap=" + (int)snap.getWidth() + "x" + (int)snap.getHeight()
        + ":" + Integer.toHexString(snap.getPixelReader().getArgb(2, 2)));
    Platform.runLater(() -> System.out.println("later=true"));
    stage.close();
    System.out.println("showing=" + stage.isShowing());
  }
  public void stop() { System.out.println("stop=true"); }
}
`,
		"javafx/application/Application.java": `package javafx.application;
public abstract class Application {
  public static void launch(String... args) {}
  public static void launch(Class<? extends Application> c, String... args) {}
  public void init() {}
  public abstract void start(javafx.stage.Stage stage);
  public void stop() {}
}
`,
		"javafx/application/Platform.java": `package javafx.application;
public class Platform {
  public static void runLater(Runnable r) {}
  public static void exit() {}
  public static boolean isFxApplicationThread() { return false; }
  public static void setImplicitExit(boolean b) {}
}
`,
		"javafx/stage/Stage.java": `package javafx.stage;
public class Stage {
  public Stage() {}
  public void setTitle(String t) {}
  public String getTitle() { return null; }
  public void setScene(javafx.scene.Scene s) {}
  public javafx.scene.Scene getScene() { return null; }
  public void show() {}
  public void showAndWait() {}
  public void close() {}
  public void hide() {}
  public boolean isShowing() { return false; }
}
`,
		"javafx/scene/Node.java": `package javafx.scene;
public class Node {
  public void setOnMouseClicked(javafx.event.EventHandler<? super javafx.scene.input.MouseEvent> h) {}
  public void setId(String id) {}
  public Node lookup(String s) { return null; }
}
`,
		"javafx/scene/Parent.java": `package javafx.scene;
public class Parent extends Node {
  public javafx.collections.ObservableList<Node> getChildrenUnmodifiable() { return null; }
}
`,
		"javafx/scene/Group.java": `package javafx.scene;
public class Group extends Parent {
  public Group() {}
  public Group(Node... children) {}
}
`,
		"javafx/scene/Scene.java": `package javafx.scene;
import javafx.scene.image.WritableImage;
public class Scene {
  public Scene(Parent root) {}
  public Scene(Parent root, double w, double h) {}
  public Parent getRoot() { return null; }
  public double getWidth() { return 0; }
  public double getHeight() { return 0; }
  public WritableImage snapshot(WritableImage img) { return null; }
}
`,
		"javafx/scene/control/Control.java": `package javafx.scene.control;
import javafx.scene.Node;
public class Control extends Node {
  public void setTooltip(Tooltip t) {}
  public void setStyle(String s) {}
}
`,
		"javafx/scene/control/Labeled.java": `package javafx.scene.control;
import javafx.beans.property.StringProperty;
import javafx.scene.text.Font;
public class Labeled extends Control {
  public void setText(String t) {}
  public String getText() { return null; }
  public StringProperty textProperty() { return null; }
  public void setFont(Font f) {}
}
`,
		"javafx/scene/control/Label.java": `package javafx.scene.control;
public class Label extends Labeled {
  public Label() {}
  public Label(String t) {}
}
`,
		"javafx/scene/control/ButtonBase.java": `package javafx.scene.control;
import javafx.event.*;
public class ButtonBase extends Labeled {
  public void setOnAction(EventHandler<ActionEvent> h) {}
  public EventHandler<ActionEvent> getOnAction() { return null; }
  public void fire() {}
}
`,
		"javafx/scene/control/Button.java": `package javafx.scene.control;
public class Button extends ButtonBase {
  public Button() {}
  public Button(String t) {}
}
`,
		"javafx/scene/control/Tooltip.java": `package javafx.scene.control;
public class Tooltip { public Tooltip(String t) {} }
`,
		"javafx/scene/layout/Region.java": `package javafx.scene.layout;
import javafx.scene.Parent;
import javafx.geometry.Insets;
public class Region extends Parent {
  public void setPadding(Insets i) {}
  public Insets getPadding() { return null; }
  public void setPrefWidth(double w) {}
  public double getWidth() { return 0; }
  public double getHeight() { return 0; }
}
`,
		"javafx/scene/layout/Pane.java": `package javafx.scene.layout;
import javafx.collections.ObservableList;
import javafx.scene.Node;
public class Pane extends Region {
  public ObservableList<Node> getChildren() { return null; }
}
`,
		"javafx/scene/layout/VBox.java": `package javafx.scene.layout;
import javafx.geometry.Pos;
import javafx.scene.Node;
public class VBox extends Pane {
  public VBox() {}
  public VBox(double spacing) {}
  public VBox(Node... children) {}
  public VBox(double spacing, Node... children) {}
  public void setSpacing(double s) {}
  public void setAlignment(Pos p) {}
}
`,
		"javafx/geometry/Insets.java": `package javafx.geometry;
public class Insets {
  public Insets(double t) {}
  public Insets(double t, double r, double b, double l) {}
  public double getTop() { return 0; }
}
`,
		"javafx/geometry/Pos.java": `package javafx.geometry;
public enum Pos { TOP_LEFT, TOP_CENTER, TOP_RIGHT, CENTER_LEFT, CENTER, CENTER_RIGHT, BOTTOM_LEFT, BOTTOM_CENTER, BOTTOM_RIGHT }
`,
		"javafx/event/Event.java": `package javafx.event;
public class Event {
  public Object getSource() { return null; }
  public EventTarget getTarget() { return null; }
  public EventType<?> getEventType() { return null; }
  public void consume() {}
  public boolean isConsumed() { return false; }
}
`,
		"javafx/event/EventTarget.java": `package javafx.event;
public interface EventTarget {}
`,
		"javafx/event/EventType.java": `package javafx.event;
public class EventType<T extends Event> { public EventType(String name) {} public String getName() { return null; } }
`,
		"javafx/event/ActionEvent.java": `package javafx.event;
public class ActionEvent extends Event {
  public ActionEvent() {}
  public ActionEvent(Object s, EventTarget t) {}
}
`,
		"javafx/event/EventHandler.java": `package javafx.event;
public interface EventHandler<T extends Event> { void handle(T e); }
`,
		"javafx/beans/value/ObservableValue.java": `package javafx.beans.value;
public interface ObservableValue<T> {}
`,
		"javafx/beans/value/ChangeListener.java": `package javafx.beans.value;
public interface ChangeListener<T> { void changed(ObservableValue<? extends T> obs, T o, T n); }
`,
		"javafx/beans/property/StringProperty.java": `package javafx.beans.property;
import javafx.beans.value.ObservableValue;
public abstract class StringProperty implements ObservableValue<String> {
  public String get() { return null; }
  public void set(String s) {}
  public void bind(ObservableValue<? extends String> v) {}
  public void addListener(javafx.beans.value.ChangeListener<? super String> l) {}
}
`,
		"javafx/beans/property/SimpleStringProperty.java": `package javafx.beans.property;
public class SimpleStringProperty extends StringProperty {
  public SimpleStringProperty() {}
  public SimpleStringProperty(String v) {}
  public String get() { return null; }
  public void set(String s) {}
  public void bind(javafx.beans.value.ObservableValue<? extends String> v) {}
  public void addListener(javafx.beans.value.ChangeListener<? super String> l) {}
}
`,
		"javafx/beans/property/BooleanProperty.java": `package javafx.beans.property;
public abstract class BooleanProperty {
  public boolean get() { return false; }
  public void set(boolean b) {}
  public void addListener(javafx.beans.value.ChangeListener<? super Boolean> l) {}
}
`,
		"javafx/beans/property/SimpleBooleanProperty.java": `package javafx.beans.property;
public class SimpleBooleanProperty extends BooleanProperty {
  public SimpleBooleanProperty() {}
  public SimpleBooleanProperty(boolean v) {}
  public boolean get() { return false; }
  public void set(boolean b) {}
  public void addListener(javafx.beans.value.ChangeListener<? super Boolean> l) {}
}
`,
		"javafx/scene/text/Font.java": `package javafx.scene.text;
public class Font {
  public Font(String f, double s) {}
  public static Font font(String f, double s) { return null; }
  public double getSize() { return 0; }
}
`,
		"javafx/scene/image/Image.java": `package javafx.scene.image;
public class Image {
  public Image(String url) {}
  public double getWidth() { return 0; }
  public double getHeight() { return 0; }
  public PixelReader getPixelReader() { return null; }
}
`,
		"javafx/scene/image/WritableImage.java": `package javafx.scene.image;
public class WritableImage extends Image {
  public WritableImage(int w, int h) { super(""); }
  public PixelWriter getPixelWriter() { return null; }
}
`,
		"javafx/scene/image/PixelWriter.java": `package javafx.scene.image;
public interface PixelWriter {
  void setArgb(int x, int y, int argb);
  void setColor(int x, int y, javafx.scene.paint.Color c);
}
`,
		"javafx/scene/image/PixelReader.java": `package javafx.scene.image;
public interface PixelReader {
  int getArgb(int x, int y);
  javafx.scene.paint.Color getColor(int x, int y);
}
`,
		"javafx/scene/paint/Paint.java": `package javafx.scene.paint;
public class Paint {}
`,
		"javafx/scene/paint/Color.java": `package javafx.scene.paint;
public class Color extends Paint {
  public static final Color RED = null;
  public Color(double r, double g, double b, double a) {}
  public static Color rgb(int r, int g, int b) { return null; }
  public double getRed() { return 0; }
}
`,
		"javafx/scene/shape/Shape.java": `package javafx.scene.shape;
import javafx.scene.Node;
import javafx.scene.paint.Paint;
public class Shape extends Node {
  public void setFill(Paint p) {}
  public Paint getFill() { return null; }
}
`,
		"javafx/scene/shape/Rectangle.java": `package javafx.scene.shape;
public class Rectangle extends Shape {
  public Rectangle() {}
  public Rectangle(double w, double h) {}
  public Rectangle(double x, double y, double w, double h) {}
  public void setWidth(double w) {}
  public void setHeight(double h) {}
}
`,
		"javafx/collections/ObservableList.java": `package javafx.collections;
import java.util.List;
public interface ObservableList<E> extends List<E> {
  boolean addAll(E... elements);
  void addListener(ListChangeListener<? super E> l);
}
`,
		"javafx/collections/ListChangeListener.java": `package javafx.collections;
public interface ListChangeListener<E> { void onChanged(Change<? extends E> c); interface Change<E> {} }
`,
		"javafx/collections/FXCollections.java": `package javafx.collections;
public class FXCollections {
  public static <E> ObservableList<E> observableArrayList() { return null; }
}
`,
		"javafx/scene/input/MouseEvent.java": `package javafx.scene.input;
public class MouseEvent extends javafx.event.Event {
  public double getX() { return 0; }
  public double getY() { return 0; }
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
	bin := filepath.Join(tmp, "javafx")
	built := run(t, "", jc, "build", "-release", "8", "-cp", classes, "-o", bin, filepath.Join(src, "Main.java"))
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, tmp, bin)
	if got.code != 0 {
		t.Fatalf("binary failed: code=%d\n%s\n%s", got.code, got.out, got.err)
	}
	want := []string{
		"title=HelloFX root=true",
		"label=Clicked children=2",
		"prop=Bound bp=true seen=bp=0->1;action=true;",
		"px=ffff0000",
		"snap=10x10:ffff0000",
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
