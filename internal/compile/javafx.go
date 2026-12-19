package compile

import (
	"fmt"
	"sort"
	"strings"
)

// JavaFX compatibility surface: a portable, headless scene graph, controls,
// properties, events, geometry, Canvas and imaging model backed by
// runtime/jc_javafx.c. JavaFX is not part of the JDK, so these classes are
// runtime-defined builtins just like SWT/OpenGL.

const (
	fxOpVisible = 1 + iota
	fxOpManaged
	fxOpDisable
	fxOpFocusTraversable
	fxOpFocused
	fxOpMouseTransparent
	fxOpOpacity
	fxOpLayoutX
	fxOpLayoutY
	fxOpTranslateX
	fxOpTranslateY
	fxOpTranslateZ
	fxOpScaleX
	fxOpScaleY
	fxOpRotate
	fxOpPrefWidth
	fxOpPrefHeight
	fxOpMinWidth
	fxOpMinHeight
	fxOpMaxWidth
	fxOpMaxHeight
	fxOpX
	fxOpY
	fxOpWidth
	fxOpHeight
	fxOpRadius
	fxOpRx
	fxOpRy
	fxOpStartX
	fxOpStartY
	fxOpEndX
	fxOpEndY
	fxOpCenterX
	fxOpCenterY
	fxOpArcWidth
	fxOpArcHeight
	fxOpStrokeWidth
	fxOpSpacing
	fxOpHgap
	fxOpVgap
	fxOpFitWidth
	fxOpFitHeight
	fxOpPreserveRatio
	fxOpSmooth
	fxOpWrapText
	fxOpEditable
	fxOpSelected
	fxOpSelectedIndex
	fxOpPrefColumnCount
	fxOpPrefRowCount
	fxOpWrapLength
	fxOpOrientation
	fxOpAlignment
	fxOpContentDisplay
	fxOpProgress
	fxOpMin
	fxOpMax
	fxOpValueDouble
	fxOpBlockIncrement
	fxOpTabClosingPolicy
	fxOpMajorTickUnit
	fxOpShowTickMarks
	fxOpSnapToTicks
	fxOpExpanded
	fxOpCollapsible
	fxOpClosable
	fxOpDefaultButton
	fxOpCancelButton
	fxOpResizable
	fxOpFullScreen
	fxOpMaximized
	fxOpIconified
	fxOpAlwaysOnTop
	fxOpFitToWidth
	fxOpFitToHeight
	fxOpPannable
	fxOpSelectionMode
)

const (
	fxOpText = 101 + iota
	fxOpPromptText
	fxOpFill
	fxOpStroke
	fxOpFont
	fxOpGraphic
	fxOpTooltip
	fxOpContent
	fxOpImage
	fxOpValueObj
	fxOpId
	fxOpStyle
	fxOpStyleClass
	fxOpChildren
	fxOpScene
	fxOpParent
	fxOpUserData
	fxOpBackground
	fxOpPadding
	fxOpItems
	fxOpSelectionModel
	fxOpTabs
	fxOpGraphicsContext
	fxOpTitle
	fxOpOnAction
	fxOpOnMouseClicked
	fxOpOnMousePressed
	fxOpOnMouseReleased
	fxOpOnKeyPressed
	fxOpOnKeyReleased
	fxOpOnShown
	fxOpOnHidden
	fxOpOnCloseRequest
	fxOpOnMouseEntered
	fxOpOnMouseExited
	fxOpOnMouseMoved
	fxOpOnMouseDragged
	fxOpOnKeyTyped
	fxOpOnDragDetected
	fxOpOnDragOver
	fxOpOnDragDropped
	fxOpOnScroll
	fxOpTextFill
	fxOpOnSelectionChanged
	fxOpToggleGroup
	fxOpClip
	fxOpCursor
	fxOpOnFinished
	fxOpEventType
	fxOpSource
	fxOpTarget
	fxOpMenus
	fxOpColumns
	fxOpPanes
	fxOpSelectedItem
)

const (
	fxPropText = 1 + iota
	fxPropValue
	fxPropSelected
	fxPropProgress
	fxPropOpacity
	fxPropVisible
	fxPropDisable
	fxPropWidth
	fxPropHeight
	fxPropX
	fxPropY
	fxPropPrefWidth
	fxPropPrefHeight
)

var fxReq = []string{
	"javafx/application/Application", "javafx/application/Platform",
	"javafx/stage/Stage", "javafx/stage/Window", "javafx/stage/Screen",
	"javafx/scene/Scene", "javafx/scene/Node", "javafx/scene/Parent",
	"javafx/scene/Group", "javafx/scene/control/Control",
	"javafx/collections/ObservableList", "javafx/collections/ObservableMap",
	"javafx/collections/ObservableSet", "javafx/collections/ListChangeListener",
	"javafx/collections/ListChangeListener$Change",
	"javafx/beans/Observable", "javafx/beans/InvalidationListener",
	"javafx/beans/value/ObservableValue", "javafx/beans/value/ChangeListener",
	"javafx/beans/property/Property", "javafx/beans/property/ReadOnlyProperty",
	"javafx/event/Event", "javafx/event/EventType", "javafx/event/EventHandler",
	"javafx/event/EventTarget", "javafx/event/ActionEvent",
	"javafx/scene/input/MouseEvent", "javafx/scene/input/KeyEvent",
	"javafx/scene/paint/Color", "javafx/scene/paint/Paint",
	"javafx/collections/impl/ObservableListWrapper", "javafx/collections/impl/ObservableMapWrapper",
	"javafx/collections/impl/ObservableSetWrapper", "jc/FxPixelReader", "jc/FxPixelWriter",
	"javafx/scene/control/Toggle", "javafx/stage/WindowEvent",
	"javafx/scene/text/Font", "javafx/scene/image/Image",
	"javafx/scene/image/WritableImage", "javafx/scene/image/ImageView",
	"javafx/scene/image/PixelReader", "javafx/scene/image/PixelWriter",
	"javafx/geometry/Insets", "javafx/geometry/Point2D",
	"javafx/geometry/Rectangle2D", "javafx/geometry/BoundingBox",
	"javafx/geometry/Bounds", "javafx/scene/canvas/Canvas",
	"javafx/scene/canvas/GraphicsContext",
	"java/lang/Object", "java/lang/String", "java/lang/Runnable", "java/awt/image/BufferedImage",
	"java/lang/IllegalArgumentException", "java/lang/IllegalStateException",
	"java/util/ArrayList", "java/util/HashMap", "java/util/HashSet",
	"java/util/List", "java/util/Map", "java/util/Set", "java/util/Collection",
	"java/util/Iterator", "java/util/NoSuchElementException",
	"java/lang/Class", "java/lang/Enum", "[Ljava/lang/Object;",
	"[Ljava/lang/String;", "[Ljavafx/scene/Node;", "[Ljavafx/scene/control/Tab;",
	"[Ljavafx/stage/Screen;", "[Ljavafx/animation/KeyFrame;",
}

func fxAdd(owner, name, desc string, in *Intrinsic) {
	if in.Instance && len(in.Params) > 0 && in.Recv == false {
		in.Recv = true
	}
	if len(in.Requires) == 0 {
		in.Requires = fxReq
	}
	intrinsics[intKey(owner, name, desc)] = in
}

func fxInst(owner, name, desc, sym, ret string, params ...any) *Intrinsic {
	var real, extra, extraTypes []string
	for _, p := range params {
		switch v := p.(type) {
		case string:
			if strings.Contains(v, " ") {
				parts := strings.SplitN(v, " ", 2)
				extra = append(extra, v)
				extraTypes = append(extraTypes, parts[0])
			} else {
				real = append(real, v)
			}
		case int:
			extra = append(extra, fmt.Sprintf("i32 %d", v))
			extraTypes = append(extraTypes, "i32")
		case int32:
			extra = append(extra, fmt.Sprintf("i32 %d", v))
			extraTypes = append(extraTypes, "i32")
		}
	}
	allParams := append(append([]string{"i64"}, real...), extraTypes...)
	in := &Intrinsic{Sym: sym, Ret: ret, Params: allParams, Instance: true, Recv: true, Extra: extra}
	fxAdd(owner, name, desc, in)
	return in
}

func fxStat(owner, name, desc, sym, ret string, params ...string) *Intrinsic {
	in := &Intrinsic{Sym: sym, Ret: ret, Params: params}
	fxAdd(owner, name, desc, in)
	return in
}

func fxInstOp(owner, name, desc, sym, ret string, op int, params ...string) {
	ps := append([]string{"i64"}, params...)
	ps = append(ps, "i32")
	in := &Intrinsic{Sym: sym, Ret: ret, Params: ps, Instance: true, Recv: true,
		Extra: []string{fmt.Sprintf("i32 %d", op)}}
	fxAdd(owner, name, desc, in)
}

func fxInstOp2(owner, name, desc, sym, ret string, op int, params ...string) {
	ps := append([]string{"i64"}, params...)
	ps = append(ps, "i32")
	in := &Intrinsic{Sym: sym, Ret: ret, Params: ps, Instance: true, Recv: true,
		Extra: []string{fmt.Sprintf("i32 %d", op)}}
	fxAdd(owner, name, desc, in)
}

func fxNoop(owner, name, desc string, params ...string) {
	in := &Intrinsic{Sym: "", Ret: "void", Params: append([]string{"i64"}, params...), Instance: true, Recv: true}
	fxAdd(owner, name, desc, in)
}

func fxNoopStat(owner, name, desc string, params ...string) {
	fxAdd(owner, name, desc, &Intrinsic{Sym: "", Ret: "void", Params: params})
}

func fxDrop(owner, name, desc string, params ...any) {
	var ps []string
	ps = append(ps, "i64")
	for _, p := range params {
		if s, ok := p.(string); ok {
			ps = append(ps, s)
		}
	}
	fxAdd(owner, name, desc, &Intrinsic{Sym: "", Ret: "void", Params: ps, Instance: true, Recv: true, DropArgs: true})
}

func fxInstConst(owner, name, desc, sym, ret string, extra int32, params ...string) {
	ps := append([]string{"i64"}, params...)
	ps = append(ps, "i32")
	in := &Intrinsic{Sym: sym, Ret: ret, Params: ps, Instance: true, Recv: true,
		Extra: []string{fmt.Sprintf("i32 %d", extra)}}
	fxAdd(owner, name, desc, in)
}

func fxStatConst(owner, name, desc, sym, ret string, extra int32, params ...string) {
	ps := append([]string{}, params...)
	ps = append(ps, "i32")
	in := &Intrinsic{Sym: sym, Ret: ret, Params: ps,
		Extra: []string{fmt.Sprintf("i32 %d", extra)}}
	fxAdd(owner, name, desc, in)
}

func fxBoolProp(owner, name, desc string) {
	fxInstOp(owner, name, desc, "jc_fx_node_get_b", "i32", fxOpVisible)
}

func fxAddClass(name, super string, size int) {
	builtinDefs[name] = builtinDef{Name: name, Super: super, Size: size}
}

func fxAddIface(name string, supers []string, methods ...[2]string) {
	builtinDefs[name] = builtinDef{Name: name, Super: "java/lang/Object", Size: 8, IsIface: true, Methods: methods}
	if len(supers) > 0 {
		builtinIfaces[name] = supers
	}
}

func init() {
	// ---------------- class layouts and hierarchy ----------------
	for name, super := range map[string]string{
		"javafx/application/Application":                "java/lang/Object",
		"javafx/stage/Window":                           "java/lang/Object",
		"javafx/stage/Stage":                            "javafx/stage/Window",
		"javafx/stage/Screen":                           "java/lang/Object",
		"javafx/scene/Scene":                            "java/lang/Object",
		"javafx/scene/Node":                             "java/lang/Object",
		"javafx/scene/Parent":                           "javafx/scene/Node",
		"javafx/scene/Group":                            "javafx/scene/Parent",
		"javafx/scene/layout/Region":                    "javafx/scene/Parent",
		"javafx/scene/layout/Pane":                      "javafx/scene/layout/Region",
		"javafx/scene/layout/StackPane":                 "javafx/scene/layout/Pane",
		"javafx/scene/layout/HBox":                      "javafx/scene/layout/Pane",
		"javafx/scene/layout/VBox":                      "javafx/scene/layout/Pane",
		"javafx/scene/layout/FlowPane":                  "javafx/scene/layout/Pane",
		"javafx/scene/layout/GridPane":                  "javafx/scene/layout/Pane",
		"javafx/scene/layout/BorderPane":                "javafx/scene/layout/Pane",
		"javafx/scene/layout/AnchorPane":                "javafx/scene/layout/Pane",
		"javafx/scene/layout/TilePane":                  "javafx/scene/layout/Pane",
		"javafx/scene/control/Control":                  "javafx/scene/layout/Region",
		"javafx/scene/control/Labeled":                  "javafx/scene/control/Control",
		"javafx/scene/control/Label":                    "javafx/scene/control/Labeled",
		"javafx/scene/control/ButtonBase":               "javafx/scene/control/Labeled",
		"javafx/scene/control/Button":                   "javafx/scene/control/ButtonBase",
		"javafx/scene/control/ToggleButton":             "javafx/scene/control/ButtonBase",
		"javafx/scene/control/CheckBox":                 "javafx/scene/control/ButtonBase",
		"javafx/scene/control/RadioButton":              "javafx/scene/control/ToggleButton",
		"javafx/scene/control/Hyperlink":                "javafx/scene/control/ButtonBase",
		"javafx/scene/control/TextInputControl":         "javafx/scene/control/Control",
		"javafx/scene/control/TextField":                "javafx/scene/control/TextInputControl",
		"javafx/scene/control/PasswordField":            "javafx/scene/control/TextField",
		"javafx/scene/control/TextArea":                 "javafx/scene/control/TextInputControl",
		"javafx/scene/control/ChoiceBox":                "javafx/scene/control/Control",
		"javafx/scene/control/ComboBoxBase":             "javafx/scene/control/Control",
		"javafx/scene/control/ComboBox":                 "javafx/scene/control/ComboBoxBase",
		"javafx/scene/control/ListView":                 "javafx/scene/control/Control",
		"javafx/scene/control/ScrollPane":               "javafx/scene/control/Control",
		"javafx/scene/control/TabPane":                  "javafx/scene/control/Control",
		"javafx/scene/control/Tab":                      "java/lang/Object",
		"javafx/scene/control/MenuBar":                  "javafx/scene/control/Control",
		"javafx/scene/control/MenuItem":                 "java/lang/Object",
		"javafx/scene/control/Menu":                     "javafx/scene/control/MenuItem",
		"javafx/scene/control/CheckMenuItem":            "javafx/scene/control/MenuItem",
		"javafx/scene/control/RadioMenuItem":            "javafx/scene/control/MenuItem",
		"javafx/scene/control/SeparatorMenuItem":        "javafx/scene/control/MenuItem",
		"javafx/scene/control/ContextMenu":              "java/lang/Object",
		"javafx/scene/control/Tooltip":                  "java/lang/Object",
		"javafx/scene/control/Slider":                   "javafx/scene/control/Control",
		"javafx/scene/control/ProgressBar":              "javafx/scene/control/Control",
		"javafx/scene/control/ProgressIndicator":        "javafx/scene/control/Control",
		"javafx/scene/control/Separator":                "javafx/scene/control/Control",
		"javafx/scene/control/TitledPane":               "javafx/scene/control/Labeled",
		"javafx/scene/control/Accordion":                "javafx/scene/control/Control",
		"javafx/scene/control/ToggleGroup":              "java/lang/Object",
		"javafx/scene/control/SelectionModel":           "java/lang/Object",
		"javafx/scene/control/SingleSelectionModel":     "javafx/scene/control/SelectionModel",
		"javafx/scene/control/MultipleSelectionModel":   "javafx/scene/control/SelectionModel",
		"javafx/scene/shape/Shape":                      "javafx/scene/Node",
		"javafx/scene/shape/Rectangle":                  "javafx/scene/shape/Shape",
		"javafx/scene/shape/Circle":                     "javafx/scene/shape/Shape",
		"javafx/scene/shape/Ellipse":                    "javafx/scene/shape/Shape",
		"javafx/scene/shape/Line":                       "javafx/scene/shape/Shape",
		"javafx/scene/shape/Polygon":                    "javafx/scene/shape/Shape",
		"javafx/scene/shape/Polyline":                   "javafx/scene/shape/Shape",
		"javafx/scene/shape/Path":                       "javafx/scene/shape/Shape",
		"javafx/scene/shape/PathElement":                "java/lang/Object",
		"javafx/scene/shape/MoveTo":                     "javafx/scene/shape/PathElement",
		"javafx/scene/shape/LineTo":                     "javafx/scene/shape/PathElement",
		"javafx/scene/shape/CubicCurveTo":               "javafx/scene/shape/PathElement",
		"javafx/scene/shape/QuadCurveTo":                "javafx/scene/shape/PathElement",
		"javafx/scene/shape/ClosePath":                  "javafx/scene/shape/PathElement",
		"javafx/scene/text/Text":                        "javafx/scene/shape/Shape",
		"javafx/scene/canvas/Canvas":                    "javafx/scene/Node",
		"javafx/scene/canvas/GraphicsContext":           "java/lang/Object",
		"javafx/scene/image/Image":                      "java/lang/Object",
		"javafx/scene/image/WritableImage":              "javafx/scene/image/Image",
		"javafx/scene/image/ImageView":                  "javafx/scene/Node",
		"javafx/scene/input/InputEvent":                 "javafx/event/Event",
		"javafx/scene/input/MouseEvent":                 "javafx/scene/input/InputEvent",
		"javafx/scene/input/KeyEvent":                   "javafx/scene/input/InputEvent",
		"javafx/scene/paint/Paint":                      "java/lang/Object",
		"javafx/scene/paint/Color":                      "javafx/scene/paint/Paint",
		"javafx/scene/paint/LinearGradient":             "javafx/scene/paint/Paint",
		"javafx/scene/paint/RadialGradient":             "javafx/scene/paint/Paint",
		"javafx/scene/text/Font":                        "java/lang/Object",
		"javafx/geometry/Insets":                        "java/lang/Object",
		"javafx/geometry/Point2D":                       "java/lang/Object",
		"javafx/geometry/Dimension2D":                   "java/lang/Object",
		"javafx/geometry/Bounds":                        "java/lang/Object",
		"javafx/geometry/Rectangle2D":                   "javafx/geometry/Bounds",
		"javafx/geometry/BoundingBox":                   "javafx/geometry/Bounds",
		"javafx/event/Event":                            "java/lang/Object",
		"javafx/event/ActionEvent":                      "javafx/event/Event",
		"javafx/event/EventType":                        "java/lang/Object",
		"javafx/beans/property/ObjectPropertyBase":      "java/lang/Object",
		"javafx/beans/property/ObjectProperty":          "javafx/beans/property/ObjectPropertyBase",
		"javafx/beans/property/SimpleObjectProperty":    "javafx/beans/property/ObjectProperty",
		"javafx/beans/property/ReadOnlyObjectWrapper":   "javafx/beans/property/SimpleObjectProperty",
		"javafx/beans/property/StringPropertyBase":      "java/lang/Object",
		"javafx/beans/property/StringProperty":          "javafx/beans/property/StringPropertyBase",
		"javafx/beans/property/SimpleStringProperty":    "javafx/beans/property/StringProperty",
		"javafx/beans/property/ReadOnlyStringWrapper":   "javafx/beans/property/SimpleStringProperty",
		"javafx/beans/property/StringBinding":           "javafx/beans/property/StringProperty",
		"javafx/beans/property/BooleanPropertyBase":     "java/lang/Object",
		"javafx/beans/property/BooleanProperty":         "javafx/beans/property/BooleanPropertyBase",
		"javafx/beans/property/SimpleBooleanProperty":   "javafx/beans/property/BooleanProperty",
		"javafx/beans/property/ReadOnlyBooleanWrapper":  "javafx/beans/property/SimpleBooleanProperty",
		"javafx/beans/property/IntegerPropertyBase":     "java/lang/Object",
		"javafx/beans/property/IntegerProperty":         "javafx/beans/property/IntegerPropertyBase",
		"javafx/beans/property/SimpleIntegerProperty":   "javafx/beans/property/IntegerProperty",
		"javafx/beans/property/ReadOnlyIntegerWrapper":  "javafx/beans/property/SimpleIntegerProperty",
		"javafx/beans/property/DoublePropertyBase":      "java/lang/Object",
		"javafx/beans/property/DoubleProperty":          "javafx/beans/property/DoublePropertyBase",
		"javafx/beans/property/SimpleDoubleProperty":    "javafx/beans/property/DoubleProperty",
		"javafx/beans/property/ReadOnlyDoubleWrapper":   "javafx/beans/property/SimpleDoubleProperty",
		"javafx/beans/property/LongPropertyBase":        "java/lang/Object",
		"javafx/beans/property/LongProperty":            "javafx/beans/property/LongPropertyBase",
		"javafx/beans/property/SimpleLongProperty":      "javafx/beans/property/LongProperty",
		"javafx/beans/property/ReadOnlyLongWrapper":     "javafx/beans/property/SimpleLongProperty",
		"javafx/beans/property/FloatPropertyBase":       "java/lang/Object",
		"javafx/beans/property/FloatProperty":           "javafx/beans/property/FloatPropertyBase",
		"javafx/beans/property/SimpleFloatProperty":     "javafx/beans/property/FloatProperty",
		"javafx/beans/property/ReadOnlyFloatWrapper":    "javafx/beans/property/SimpleFloatProperty",
		"javafx/beans/binding/Bindings":                 "java/lang/Object",
		"javafx/beans/binding/StringExpression":         "java/lang/Object",
		"javafx/collections/FXCollections":              "java/lang/Object",
		"javafx/collections/impl/ObservableListWrapper": "java/util/ArrayList",
		"javafx/collections/impl/ObservableMapWrapper":  "java/util/HashMap",
		"javafx/collections/impl/ObservableSetWrapper":  "java/util/HashSet",
		"javafx/scene/paint/Color$1":                    "java/lang/Object",
	} {
		fxAddClass(name, super, 16)
	}
	// Fix explicit sizes/aliases.
	for _, n := range []string{"javafx/collections/impl/ObservableListWrapper"} {
		builtinDefs[n] = builtinDef{Name: n, Super: "java/util/ArrayList", Size: 24}
	}
	for _, n := range []string{"javafx/collections/impl/ObservableMapWrapper"} {
		builtinDefs[n] = builtinDef{Name: n, Super: "java/util/HashMap", Size: 56}
	}
	for _, n := range []string{"javafx/collections/impl/ObservableSetWrapper"} {
		builtinDefs[n] = builtinDef{Name: n, Super: "java/util/HashSet", Size: 16}
	}
	for _, n := range []string{
		"javafx/scene/layout/Background", "javafx/scene/layout/Border", "javafx/scene/Cursor",
		"javafx/scene/SnapshotParameters", "javafx/scene/effect/Effect", "javafx/event/EventDispatchChain",
		"javafx/util/Callback", "javafx/scene/input/ScrollEvent", "javafx/stage/WindowEvent", "javafx/scene/control/ScrollPane$ScrollBarPolicy",
		"javafx/scene/control/TabPane$TabSelectionModel", "javafx/scene/input/DragEvent",
	} {
		if _, ok := builtinDefs[n]; !ok {
			builtinDefs[n] = builtinDef{Name: n, Super: "java/lang/Object", Size: 16}
		}
	}
	// Enum-like value classes.
	for _, n := range []string{
		"javafx/geometry/Pos", "javafx/geometry/HPos", "javafx/geometry/VPos",
		"javafx/geometry/Orientation", "javafx/geometry/Side",
		"javafx/scene/layout/Priority", "javafx/stage/StageStyle",
		"javafx/stage/Modality", "javafx/scene/text/TextAlignment",
		"javafx/scene/control/OverrunStyle", "javafx/scene/control/ContentDisplay",
		"javafx/scene/control/SelectionMode", "javafx/scene/input/MouseButton",
		"javafx/scene/input/KeyCode", "javafx/scene/control/TabPane$TabClosingPolicy",
		"javafx/scene/input/TransferMode", "javafx/animation/Duration",
		"javafx/animation/KeyValue", "javafx/animation/KeyFrame",
		"javafx/animation/Timeline", "javafx/animation/Animation",
		"javafx/application/Platform", "javafx/scene/control/Dialog",
		"javafx/scene/control/Alert", "javafx/scene/control/ButtonType",
		"javafx/scene/control/Alert$AlertType", "javafx/scene/control/ProgressBar",
	} {
		if _, ok := builtinDefs[n]; !ok {
			builtinDefs[n] = builtinDef{Name: n, Super: "java/lang/Object", Size: 16}
		}
	}
	for _, n := range []string{
		"javafx/geometry/Pos", "javafx/geometry/HPos", "javafx/geometry/VPos",
		"javafx/geometry/Orientation", "javafx/geometry/Side",
		"javafx/scene/layout/Priority", "javafx/stage/StageStyle",
		"javafx/stage/Modality", "javafx/scene/text/TextAlignment",
		"javafx/scene/control/OverrunStyle", "javafx/scene/control/ContentDisplay",
		"javafx/scene/control/SelectionMode", "javafx/scene/input/MouseButton",
		"javafx/scene/input/KeyCode", "javafx/scene/control/TabPane$TabClosingPolicy",
		"javafx/scene/input/TransferMode",
	} {
		builtinDefs[n] = builtinDef{Name: n, Super: "java/lang/Enum", Size: 24}
	}
	fxAddIface("javafx/beans/Observable", nil, [2]string{"addListener", "(Ljavafx/beans/InvalidationListener;)V"}, [2]string{"removeListener", "(Ljavafx/beans/InvalidationListener;)V"})
	fxAddIface("javafx/beans/InvalidationListener", nil, [2]string{"invalidated", "(Ljavafx/beans/Observable;)V"})
	fxAddIface("javafx/beans/value/ObservableValue", []string{"javafx/beans/Observable"},
		[2]string{"getValue", "()Ljava/lang/Object;"},
		[2]string{"addListener", "(Ljavafx/beans/value/ChangeListener;)V"},
		[2]string{"removeListener", "(Ljavafx/beans/value/ChangeListener;)V"})
	fxAddIface("javafx/beans/value/ChangeListener", nil,
		[2]string{"changed", "(Ljavafx/beans/value/ObservableValue;Ljava/lang/Object;Ljava/lang/Object;)V"})
	for _, n := range []string{"javafx/beans/value/ObservableObjectValue", "javafx/beans/value/ObservableStringValue", "javafx/beans/value/ObservableBooleanValue", "javafx/beans/value/ObservableIntegerValue", "javafx/beans/value/ObservableDoubleValue", "javafx/beans/value/ObservableNumberValue"} {
		fxAddIface(n, []string{"javafx/beans/value/ObservableValue"})
	}
	for _, n := range []string{"javafx/beans/value/WritableValue", "javafx/beans/value/WritableObjectValue", "javafx/beans/value/WritableStringValue", "javafx/beans/value/WritableBooleanValue", "javafx/beans/value/WritableIntegerValue", "javafx/beans/value/WritableDoubleValue"} {
		fxAddIface(n, nil, [2]string{"getValue", "()Ljava/lang/Object;"}, [2]string{"setValue", "(Ljava/lang/Object;)V"})
	}
	fxAddIface("javafx/beans/property/ReadOnlyProperty", []string{"javafx/beans/value/ObservableValue"},
		[2]string{"getBean", "()Ljava/lang/Object;"}, [2]string{"getName", "()Ljava/lang/String;"})
	fxAddIface("javafx/beans/property/Property", []string{"javafx/beans/property/ReadOnlyProperty", "javafx/beans/value/WritableValue"},
		[2]string{"setValue", "(Ljava/lang/Object;)V"}, [2]string{"bind", "(Ljavafx/beans/value/ObservableValue;)V"},
		[2]string{"unbind", "()V"}, [2]string{"isBound", "()Z"},
		[2]string{"bindBidirectional", "(Ljavafx/beans/property/Property;)V"},
		[2]string{"unbindBidirectional", "(Ljavafx/beans/property/Property;)V"})
	fxAddIface("javafx/event/EventHandler", nil, [2]string{"handle", "(Ljavafx/event/Event;)V"})
	fxAddIface("javafx/event/EventTarget", nil, [2]string{"buildEventDispatchChain", "(Ljavafx/event/EventDispatchChain;)Ljavafx/event/EventDispatchChain;"})
	fxAddIface("javafx/collections/ListChangeListener", nil, [2]string{"onChanged", "(Ljavafx/collections/ListChangeListener$Change;)V"})
	fxAddIface("javafx/scene/image/PixelReader", nil,
		[2]string{"getArgb", "(II)I"}, [2]string{"getColor", "(II)Ljavafx/scene/paint/Color;"})
	fxAddIface("javafx/scene/image/PixelWriter", nil,
		[2]string{"setArgb", "(III)V"}, [2]string{"setColor", "(IILjavafx/scene/paint/Color;)V"})
	fxAddClass("jc/FxPixelReader", "java/lang/Object", 16)
	fxAddClass("jc/FxPixelWriter", "java/lang/Object", 16)
	builtinIfaces["jc/FxPixelReader"] = []string{"javafx/scene/image/PixelReader"}
	builtinIfaces["jc/FxPixelWriter"] = []string{"javafx/scene/image/PixelWriter"}

	// Observable collection interfaces.
	fxAddIface("javafx/collections/ObservableList", []string{"java/util/List"},
		[2]string{"add", "(Ljava/lang/Object;)Z"}, [2]string{"add", "(ILjava/lang/Object;)V"},
		[2]string{"addAll", "(Ljava/util/Collection;)Z"}, [2]string{"addAll", "([Ljava/lang/Object;)Z"},
		[2]string{"get", "(I)Ljava/lang/Object;"}, [2]string{"set", "(ILjava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"remove", "(I)Ljava/lang/Object;"}, [2]string{"remove", "(Ljava/lang/Object;)Z"},
		[2]string{"size", "()I"}, [2]string{"clear", "()V"}, [2]string{"isEmpty", "()Z"},
		[2]string{"contains", "(Ljava/lang/Object;)Z"}, [2]string{"indexOf", "(Ljava/lang/Object;)I"},
		[2]string{"iterator", "()Ljava/util/Iterator;"}, [2]string{"toArray", "()[Ljava/lang/Object;"},
		[2]string{"toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;"},
		[2]string{"addListener", "(Ljavafx/collections/ListChangeListener;)V"},
		[2]string{"removeListener", "(Ljavafx/collections/ListChangeListener;)V"})
	fxAddIface("javafx/collections/ObservableMap", []string{"java/util/Map"},
		[2]string{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"get", "(Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;"},
		[2]string{"containsKey", "(Ljava/lang/Object;)Z"}, [2]string{"size", "()I"},
		[2]string{"isEmpty", "()Z"}, [2]string{"clear", "()V"},
		[2]string{"keySet", "()Ljava/util/Set;"})
	fxAddIface("javafx/collections/ObservableSet", []string{"java/util/Set"},
		[2]string{"add", "(Ljava/lang/Object;)Z"}, [2]string{"remove", "(Ljava/lang/Object;)Z"},
		[2]string{"contains", "(Ljava/lang/Object;)Z"}, [2]string{"size", "()I"},
		[2]string{"isEmpty", "()Z"}, [2]string{"clear", "()V"},
		[2]string{"iterator", "()Ljava/util/Iterator;"})
	fxAddClass("javafx/collections/ListChangeListener$Change", "java/lang/Object", 16)
	builtinDefs["javafx/collections/ListChangeListener$Change"] = builtinDef{Name: "javafx/collections/ListChangeListener$Change", Super: "java/lang/Object", Size: 16}

	// Property base interfaces and implementations.
	for _, n := range []string{
		"javafx/beans/property/ObjectPropertyBase", "javafx/beans/property/ObjectProperty",
		"javafx/beans/property/StringPropertyBase", "javafx/beans/property/StringProperty",
		"javafx/beans/property/BooleanPropertyBase", "javafx/beans/property/BooleanProperty",
		"javafx/beans/property/IntegerPropertyBase", "javafx/beans/property/IntegerProperty",
		"javafx/beans/property/DoublePropertyBase", "javafx/beans/property/DoubleProperty",
		"javafx/beans/property/LongPropertyBase", "javafx/beans/property/LongProperty",
		"javafx/beans/property/FloatPropertyBase", "javafx/beans/property/FloatProperty",
	} {
		builtinIfaces[n] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableValue"}
	}
	for _, n := range []string{
		"javafx/beans/property/SimpleObjectProperty", "javafx/beans/property/SimpleStringProperty",
	} {
		builtinIfaces[n] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableObjectValue"}
	}
	builtinIfaces["javafx/beans/property/SimpleBooleanProperty"] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableBooleanValue"}
	builtinIfaces["javafx/beans/property/SimpleIntegerProperty"] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableIntegerValue"}
	builtinIfaces["javafx/beans/property/SimpleDoubleProperty"] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableDoubleValue"}
	builtinIfaces["javafx/beans/property/SimpleLongProperty"] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableValue"}
	builtinIfaces["javafx/beans/property/SimpleFloatProperty"] = []string{"javafx/beans/property/Property", "javafx/beans/value/ObservableValue"}

	// ---------------- property intrinsics ----------------
	propKinds := map[string]int{
		"javafx/beans/property/StringProperty":  1,
		"javafx/beans/property/BooleanProperty": 2,
		"javafx/beans/property/IntegerProperty": 3,
		"javafx/beans/property/DoubleProperty":  4,
		"javafx/beans/property/LongProperty":    5,
		"javafx/beans/property/FloatProperty":   6,
		"javafx/beans/property/ObjectProperty":  0,
	}
	propOwners := []string{
		"javafx/beans/property/ObjectPropertyBase", "javafx/beans/property/ObjectProperty",
		"javafx/beans/property/SimpleObjectProperty", "javafx/beans/property/ReadOnlyObjectWrapper",
		"javafx/beans/property/StringPropertyBase", "javafx/beans/property/StringProperty",
		"javafx/beans/property/SimpleStringProperty", "javafx/beans/property/ReadOnlyStringWrapper",
		"javafx/beans/property/StringBinding",
		"javafx/beans/property/BooleanPropertyBase", "javafx/beans/property/BooleanProperty",
		"javafx/beans/property/SimpleBooleanProperty", "javafx/beans/property/ReadOnlyBooleanWrapper",
		"javafx/beans/property/IntegerPropertyBase", "javafx/beans/property/IntegerProperty",
		"javafx/beans/property/SimpleIntegerProperty", "javafx/beans/property/ReadOnlyIntegerWrapper",
		"javafx/beans/property/DoublePropertyBase", "javafx/beans/property/DoubleProperty",
		"javafx/beans/property/SimpleDoubleProperty", "javafx/beans/property/ReadOnlyDoubleWrapper",
		"javafx/beans/property/LongPropertyBase", "javafx/beans/property/LongProperty",
		"javafx/beans/property/SimpleLongProperty", "javafx/beans/property/ReadOnlyLongWrapper",
		"javafx/beans/property/FloatPropertyBase", "javafx/beans/property/FloatProperty",
		"javafx/beans/property/SimpleFloatProperty", "javafx/beans/property/ReadOnlyFloatWrapper",
	}
	// Constructors for simple/wrapper property classes.
	spropClasses := []string{
		"javafx/beans/property/SimpleObjectProperty", "javafx/beans/property/ReadOnlyObjectWrapper",
		"javafx/beans/property/SimpleStringProperty", "javafx/beans/property/ReadOnlyStringWrapper",
		"javafx/beans/property/SimpleBooleanProperty", "javafx/beans/property/ReadOnlyBooleanWrapper",
		"javafx/beans/property/SimpleIntegerProperty", "javafx/beans/property/ReadOnlyIntegerWrapper",
		"javafx/beans/property/SimpleDoubleProperty", "javafx/beans/property/ReadOnlyDoubleWrapper",
		"javafx/beans/property/SimpleLongProperty", "javafx/beans/property/ReadOnlyLongWrapper",
		"javafx/beans/property/SimpleFloatProperty", "javafx/beans/property/ReadOnlyFloatWrapper",
		"javafx/beans/property/StringBinding",
	}
	for _, owner := range spropClasses {
		kind := 0
		for base, k := range propKinds {
			if len(owner) >= len("javafx/beans/property/") && owner == base || (base == "javafx/beans/property/StringProperty" && (owner == "javafx/beans/property/SimpleStringProperty" || owner == "javafx/beans/property/ReadOnlyStringWrapper" || owner == "javafx/beans/property/StringBinding")) {
				kind = k
			}
		}
		if len(owner) > 20 {
			for _, kw := range []struct{ s, k string }{{"String", "StringProperty"}, {"Boolean", "BooleanProperty"}, {"Integer", "IntegerProperty"}, {"Double", "DoubleProperty"}, {"Long", "LongProperty"}, {"Float", "FloatProperty"}, {"Object", "ObjectProperty"}} {
				if containsStr(owner, kw.s) {
					kind = propKinds["javafx/beans/property/"+kw.k]
				}
			}
		}
		fxInstConst(owner, "<init>", "()V", "jc_fx_prop_init0", "void", int32(kind))
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;)V", "jc_fx_prop_init_v", "void", int32(kind), "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;)V", "jc_fx_prop_init_bn", "void", int32(kind), "i64", "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/Object;)V", "jc_fx_prop_init_bnv", "void", int32(kind), "i64", "i64", "i64")
		fxInstConst(owner, "<init>", "(I)V", "jc_fx_prop_init_v", "void", int32(kind), "i64")
		fxInstConst(owner, "<init>", "(J)V", "jc_fx_prop_init_v", "void", int32(kind), "i64")
		fxInstConst(owner, "<init>", "(Z)V", "jc_fx_prop_init_v", "void", int32(kind), "i64")
		fxInstConst(owner, "<init>", "(D)V", "jc_fx_prop_init_v", "void", int32(kind), "i64")
		fxInstConst(owner, "<init>", "(F)V", "jc_fx_prop_init_v", "void", int32(kind), "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;I)V", "jc_fx_prop_init_bnv", "void", int32(kind), "i64", "i64", "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Z)V", "jc_fx_prop_init_bnv", "void", int32(kind), "i64", "i64", "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;D)V", "jc_fx_prop_init_bnv", "void", int32(kind), "i64", "i64", "i64")
	}
	for _, owner := range []string{
		"javafx/beans/property/SimpleStringProperty", "javafx/beans/property/ReadOnlyStringWrapper",
		"javafx/beans/property/StringBinding",
	} {
		fxInstConst(owner, "<init>", "(Ljava/lang/String;)V", "jc_fx_prop_init_v", "void", 1, "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/String;)V", "jc_fx_prop_init_bnv", "void", 1, "i64", "i64", "i64")
	}
	for _, owner := range []string{"javafx/beans/property/SimpleBooleanProperty", "javafx/beans/property/ReadOnlyBooleanWrapper"} {
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Z)V", "jc_fx_prop_init_bnv", "void", 2, "i64", "i64", "i64")
	}
	for _, owner := range []string{"javafx/beans/property/SimpleIntegerProperty", "javafx/beans/property/ReadOnlyIntegerWrapper"} {
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;I)V", "jc_fx_prop_init_bnv", "void", 3, "i64", "i64", "i64")
	}
	for _, owner := range []string{"javafx/beans/property/SimpleLongProperty", "javafx/beans/property/ReadOnlyLongWrapper"} {
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;J)V", "jc_fx_prop_init_bnv", "void", 5, "i64", "i64", "i64")
	}
	for _, owner := range []string{"javafx/beans/property/SimpleDoubleProperty", "javafx/beans/property/ReadOnlyDoubleWrapper"} {
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;D)V", "jc_fx_prop_init_bnv", "void", 4, "i64", "i64", "i64")
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;F)V", "jc_fx_prop_init_bnv", "void", 4, "i64", "i64", "i64")
	}
	for _, owner := range []string{"javafx/beans/property/SimpleFloatProperty", "javafx/beans/property/ReadOnlyFloatWrapper"} {
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;F)V", "jc_fx_prop_init_bnv", "void", 6, "i64", "i64", "i64")
	}
	for _, owner := range []string{"javafx/beans/property/SimpleObjectProperty", "javafx/beans/property/ReadOnlyObjectWrapper"} {
		fxInstConst(owner, "<init>", "(Ljava/lang/Object;Ljava/lang/String;Ljava/lang/Object;)V", "jc_fx_prop_init_bnv", "void", 0, "i64", "i64", "i64")
	}
	for _, owner := range propOwners {
		fxInst(owner, "getBean", "()Ljava/lang/Object;", "jc_fx_prop_get_bean", "i64")
		fxInst(owner, "getName", "()Ljava/lang/String;", "jc_fx_prop_get_name", "i64")
		fxInst(owner, "getValue", "()Ljava/lang/Object;", "jc_fx_prop_get_value", "i64")
		fxInst(owner, "setValue", "(Ljava/lang/Object;)V", "jc_fx_prop_set_value", "void", "i64")
		fxInst(owner, "bind", "(Ljavafx/beans/value/ObservableValue;)V", "jc_fx_prop_bind", "void", "i64")
		fxInst(owner, "unbind", "()V", "jc_fx_prop_unbind", "void")
		fxInst(owner, "isBound", "()Z", "jc_fx_prop_is_bound", "i32")
		fxInst(owner, "bindBidirectional", "(Ljavafx/beans/property/Property;)V", "jc_fx_prop_bind_bidir", "void", "i64")
		fxInst(owner, "unbindBidirectional", "(Ljavafx/beans/property/Property;)V", "jc_fx_prop_unbind_bidir", "void", "i64")
		fxInst(owner, "addListener", "(Ljavafx/beans/value/ChangeListener;)V", "jc_fx_prop_add_change", "void", "i64")
		fxInst(owner, "removeListener", "(Ljavafx/beans/value/ChangeListener;)V", "jc_fx_prop_remove_change", "void", "i64")
		fxInst(owner, "addListener", "(Ljavafx/beans/InvalidationListener;)V", "jc_fx_prop_add_inval", "void", "i64")
		fxInst(owner, "removeListener", "(Ljavafx/beans/InvalidationListener;)V", "jc_fx_prop_remove_inval", "void", "i64")
		fxInst(owner, "get", "()Ljava/lang/Object;", "jc_fx_prop_get_value", "i64")
		fxInst(owner, "get", "()Ljava/lang/String;", "jc_fx_prop_get_o", "i64")
		fxInst(owner, "get", "()Z", "jc_fx_prop_get_i", "i32")
		fxInst(owner, "get", "()I", "jc_fx_prop_get_i", "i32")
		fxInst(owner, "get", "()J", "jc_fx_prop_get_l", "i64")
		fxInst(owner, "get", "()D", "jc_fx_prop_get_d", "i64")
		fxInst(owner, "get", "()F", "jc_fx_prop_get_d", "i64")
		fxInst(owner, "set", "(Ljava/lang/Object;)V", "jc_fx_prop_set_value", "void", "i64")
		fxInst(owner, "set", "(Ljava/lang/String;)V", "jc_fx_prop_set_o", "void", "i64")
		fxInst(owner, "set", "(Z)V", "jc_fx_prop_set_i", "void", "i32")
		fxInst(owner, "set", "(I)V", "jc_fx_prop_set_i", "void", "i32")
		fxInst(owner, "set", "(J)V", "jc_fx_prop_set_l", "void", "i64")
		fxInst(owner, "set", "(D)V", "jc_fx_prop_set_d", "void", "i64")
		fxInst(owner, "set", "(F)V", "jc_fx_prop_set_d", "void", "i64")
		fxInst(owner, "toString", "()Ljava/lang/String;", "jc_fx_prop_to_string", "i64")
		fxInst(owner, "equals", "(Ljava/lang/Object;)Z", "jc_fx_obj_equals", "i32", "i64")
		fxInst(owner, "hashCode", "()I", "jc_fx_obj_hash", "i32")
	}
	// Interface alias property methods.
	for _, owner := range []string{"javafx/beans/value/ObservableValue", "javafx/beans/property/ReadOnlyProperty", "javafx/beans/property/Property"} {
		fxInst(owner, "getValue", "()Ljava/lang/Object;", "jc_fx_prop_get_value", "i64")
		fxInst(owner, "setValue", "(Ljava/lang/Object;)V", "jc_fx_prop_set_value", "void", "i64")
		fxInst(owner, "addListener", "(Ljavafx/beans/value/ChangeListener;)V", "jc_fx_prop_add_change", "void", "i64")
		fxInst(owner, "removeListener", "(Ljavafx/beans/value/ChangeListener;)V", "jc_fx_prop_remove_change", "void", "i64")
		fxInst(owner, "addListener", "(Ljavafx/beans/InvalidationListener;)V", "jc_fx_prop_add_inval", "void", "i64")
		fxInst(owner, "removeListener", "(Ljavafx/beans/InvalidationListener;)V", "jc_fx_prop_remove_inval", "void", "i64")
		fxInst(owner, "getBean", "()Ljava/lang/Object;", "jc_fx_prop_get_bean", "i64")
		fxInst(owner, "getName", "()Ljava/lang/String;", "jc_fx_prop_get_name", "i64")
		fxInst(owner, "bind", "(Ljavafx/beans/value/ObservableValue;)V", "jc_fx_prop_bind", "void", "i64")
		fxInst(owner, "unbind", "()V", "jc_fx_prop_unbind", "void")
		fxInst(owner, "isBound", "()Z", "jc_fx_prop_is_bound", "i32")
		fxInst(owner, "bindBidirectional", "(Ljavafx/beans/property/Property;)V", "jc_fx_prop_bind_bidir", "void", "i64")
		fxInst(owner, "unbindBidirectional", "(Ljavafx/beans/property/Property;)V", "jc_fx_prop_unbind_bidir", "void", "i64")
	}

	// ---------------- Node base ----------------
	nodeOwners := []string{"javafx/scene/Node", "javafx/scene/Parent", "javafx/scene/layout/Region", "javafx/scene/layout/Pane"}
	allNodeOwners := append(append([]string{}, nodeOwners...),
		"javafx/scene/Group", "javafx/scene/layout/StackPane", "javafx/scene/layout/HBox",
		"javafx/scene/layout/VBox", "javafx/scene/layout/FlowPane", "javafx/scene/layout/GridPane",
		"javafx/scene/layout/BorderPane", "javafx/scene/layout/AnchorPane", "javafx/scene/layout/TilePane",
		"javafx/scene/control/Control", "javafx/scene/control/Labeled", "javafx/scene/control/Label",
		"javafx/scene/control/ButtonBase", "javafx/scene/control/Button", "javafx/scene/control/ToggleButton",
		"javafx/scene/control/CheckBox", "javafx/scene/control/RadioButton", "javafx/scene/control/Hyperlink",
		"javafx/scene/control/TextInputControl", "javafx/scene/control/TextField", "javafx/scene/control/PasswordField",
		"javafx/scene/control/TextArea", "javafx/scene/control/ChoiceBox", "javafx/scene/control/ComboBoxBase",
		"javafx/scene/control/ComboBox", "javafx/scene/control/ListView", "javafx/scene/control/ScrollPane",
		"javafx/scene/control/TabPane", "javafx/scene/control/MenuBar", "javafx/scene/control/Slider",
		"javafx/scene/control/ProgressBar", "javafx/scene/control/ProgressIndicator", "javafx/scene/control/Separator",
		"javafx/scene/control/TitledPane", "javafx/scene/control/Accordion",
		"javafx/scene/shape/Shape", "javafx/scene/shape/Rectangle", "javafx/scene/shape/Circle",
		"javafx/scene/shape/Ellipse", "javafx/scene/shape/Line", "javafx/scene/shape/Polygon",
		"javafx/scene/shape/Polyline", "javafx/scene/shape/Path", "javafx/scene/text/Text",
		"javafx/scene/canvas/Canvas", "javafx/scene/image/ImageView")
	for _, owner := range allNodeOwners {
		// common node methods
		fxInstOp2(owner, "setVisible", "(Z)V", "jc_fx_node_set_b", "void", fxOpVisible, "i32")
		fxInstOp2(owner, "isVisible", "()Z", "jc_fx_node_get_b", "i32", fxOpVisible)
		fxInstOp2(owner, "setManaged", "(Z)V", "jc_fx_node_set_b", "void", fxOpManaged, "i32")
		fxInstOp2(owner, "isManaged", "()Z", "jc_fx_node_get_b", "i32", fxOpManaged)
		fxInstOp2(owner, "setDisable", "(Z)V", "jc_fx_node_set_b", "void", fxOpDisable, "i32")
		fxInstOp2(owner, "isDisable", "()Z", "jc_fx_node_get_b", "i32", fxOpDisable)
		fxInstOp2(owner, "isDisabled", "()Z", "jc_fx_node_get_b", "i32", fxOpDisable)
		fxInstOp2(owner, "setFocusTraversable", "(Z)V", "jc_fx_node_set_b", "void", fxOpFocusTraversable, "i32")
		fxInstOp2(owner, "isFocusTraversable", "()Z", "jc_fx_node_get_b", "i32", fxOpFocusTraversable)
		fxInstOp2(owner, "isFocused", "()Z", "jc_fx_node_get_b", "i32", fxOpFocused)
		fxInstOp2(owner, "setMouseTransparent", "(Z)V", "jc_fx_node_set_b", "void", fxOpMouseTransparent, "i32")
		fxInstOp2(owner, "isMouseTransparent", "()Z", "jc_fx_node_get_b", "i32", fxOpMouseTransparent)
		for _, d := range []struct{ n, op string }{
			{"Opacity", "fxOpOpacity"}, {"LayoutX", "fxOpLayoutX"}, {"LayoutY", "fxOpLayoutY"},
			{"TranslateX", "fxOpTranslateX"}, {"TranslateY", "fxOpTranslateY"}, {"TranslateZ", "fxOpTranslateZ"},
			{"ScaleX", "fxOpScaleX"}, {"ScaleY", "fxOpScaleY"}, {"Rotate", "fxOpRotate"},
			{"PrefWidth", "fxOpPrefWidth"}, {"PrefHeight", "fxOpPrefHeight"},
			{"MinWidth", "fxOpMinWidth"}, {"MinHeight", "fxOpMinHeight"},
			{"MaxWidth", "fxOpMaxWidth"}, {"MaxHeight", "fxOpMaxHeight"},
			{"LocalToParentTransform?", ""},
		} {
			if d.op == "" {
				continue
			}
			op := fxNodeOp(d.op)
			fxInstOp2(owner, "get"+d.n, "()D", "jc_fx_node_get_d", "i64", op)
			fxInstOp2(owner, "set"+d.n, "(D)V", "jc_fx_node_set_d", "void", op, "i64")
		}
		fxInstOp2(owner, "getLayoutBounds", "()Ljavafx/geometry/Bounds;", "jc_fx_node_get_o", "i64", 160)
		fxInstOp2(owner, "getBoundsInParent", "()Ljavafx/geometry/Bounds;", "jc_fx_node_get_o", "i64", 161)
		fxInstOp2(owner, "getBoundsInLocal", "()Ljavafx/geometry/Bounds;", "jc_fx_node_get_o", "i64", 162)
		fxInst(owner, "getId", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64") // replaced below op-specific
		// Correct id/style/accessors use op constants via separate registrations.
		fxInstOp2(owner, "setId", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpId, "i64")
		fxInstOp2(owner, "getId", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpId)
		fxInstOp2(owner, "setStyle", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpStyle, "i64")
		fxInstOp2(owner, "getStyle", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpStyle)
		fxInstOp2(owner, "setUserData", "(Ljava/lang/Object;)V", "jc_fx_node_set_o", "void", fxOpUserData, "i64")
		fxInstOp2(owner, "getUserData", "()Ljava/lang/Object;", "jc_fx_node_get_o", "i64", fxOpUserData)
		fxInstOp2(owner, "getProperties", "()Ljavafx/collections/ObservableMap;", "jc_fx_node_get_o", "i64", 163)
		fxInstOp2(owner, "getStyleClass", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpStyleClass)
		fxInstOp2(owner, "getChildrenUnmodifiable", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpChildren)
		fxInstOp2(owner, "getChildren", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpChildren)
		fxInstOp2(owner, "getScene", "()Ljavafx/scene/Scene;", "jc_fx_node_get_o", "i64", fxOpScene)
		fxInstOp2(owner, "getParent", "()Ljavafx/scene/Parent;", "jc_fx_node_get_o", "i64", fxOpParent)
		fxInstOp2(owner, "setOpacity", "(D)V", "jc_fx_node_set_d", "void", fxOpOpacity, "i64")
		fxInstOp2(owner, "getOpacity", "()D", "jc_fx_node_get_d", "i64", fxOpOpacity)
		fxInstOp2(owner, "setTranslateX", "(D)V", "jc_fx_node_set_d", "void", fxOpTranslateX, "i64")
		fxInstOp2(owner, "setTranslateY", "(D)V", "jc_fx_node_set_d", "void", fxOpTranslateY, "i64")
		fxInstOp2(owner, "setScaleX", "(D)V", "jc_fx_node_set_d", "void", fxOpScaleX, "i64")
		fxInstOp2(owner, "setScaleY", "(D)V", "jc_fx_node_set_d", "void", fxOpScaleY, "i64")
		fxInstOp2(owner, "setRotate", "(D)V", "jc_fx_node_set_d", "void", fxOpRotate, "i64")
		fxInstOp2(owner, "setLayoutX", "(D)V", "jc_fx_node_set_d", "void", fxOpLayoutX, "i64")
		fxInstOp2(owner, "setLayoutY", "(D)V", "jc_fx_node_set_d", "void", fxOpLayoutY, "i64")
		fxInst(owner, "requestFocus", "()V", "jc_fx_node_request_focus", "void")
		fxInst(owner, "autosize", "()V", "jc_fx_node_autosize", "void")
		fxInst(owner, "resize", "(DD)V", "jc_fx_node_resize", "void", "i64", "i64")
		fxInst(owner, "relocate", "(DD)V", "jc_fx_node_relocate", "void", "i64", "i64")
		fxInst(owner, "setLayoutX", "(D)V", "jc_fx_node_set_d", "void", fxOpLayoutX, "i64")
		fxInst(owner, "setLayoutY", "(D)V", "jc_fx_node_set_d", "void", fxOpLayoutY, "i64")
		fxDrop(owner, "toFront", "()V")
		fxDrop(owner, "toBack", "()V")
		fxDrop(owner, "applyCss", "()V")
		fxDrop(owner, "layout", "()V")
		fxInst(owner, "snapshot", "(Ljavafx/scene/SnapshotParameters;Ljavafx/scene/image/WritableImage;)Ljavafx/scene/image/WritableImage;", "jc_fx_node_snapshot", "i64", "i64", "i64")
		fxInst(owner, "lookup", "(Ljava/lang/String;)Ljavafx/scene/Node;", "jc_fx_node_lookup", "i64", "i64")
		fxInst(owner, "fireEvent", "(Ljavafx/event/Event;)V", "jc_fx_node_fire_event", "void", "i64")
		fxInst(owner, "addEventHandler", "(Ljavafx/event/EventType;Ljavafx/event/EventHandler;)V", "jc_fx_node_add_event_handler", "void", "i64", "i64")
		fxInst(owner, "removeEventHandler", "(Ljavafx/event/EventType;Ljavafx/event/EventHandler;)V", "jc_fx_node_remove_event_handler", "void", "i64", "i64")
		fxInst(owner, "setCursor", "(Ljavafx/scene/Cursor;)V", "jc_fx_node_set_o", "void", fxOpCursor, "i64")
		fxInst(owner, "getCursor", "()Ljavafx/scene/Cursor;", "jc_fx_node_get_o", "i64", fxOpCursor)
		fxInst(owner, "setClip", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpClip, "i64")
		fxInst(owner, "getClip", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", fxOpClip)
		fxDrop(owner, "startFullDrag", "()V")
		fxDrop(owner, "setPickOnBounds", "(Z)V")
		fxInst(owner, "setOnMouseClicked", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseClicked, "i64")
		fxInst(owner, "getOnMouseClicked", "()Ljavafx/event/EventHandler;", "jc_fx_node_get_o", "i64", fxOpOnMouseClicked)
		fxInst(owner, "setOnMousePressed", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMousePressed, "i64")
		fxInst(owner, "setOnMouseReleased", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseReleased, "i64")
		fxInst(owner, "setOnMouseEntered", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseEntered, "i64")
		fxInst(owner, "setOnMouseExited", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseExited, "i64")
		fxInst(owner, "setOnMouseMoved", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseMoved, "i64")
		fxInst(owner, "setOnMouseDragged", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseDragged, "i64")
		fxInst(owner, "setOnKeyPressed", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnKeyPressed, "i64")
		fxInst(owner, "setOnKeyReleased", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnKeyReleased, "i64")
		fxInst(owner, "setOnKeyTyped", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnKeyTyped, "i64")
		fxInst(owner, "setOnScroll", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnScroll, "i64")
		fxInst(owner, "setOnDragDetected", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnDragDetected, "i64")
		fxInst(owner, "setOnDragOver", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnDragOver, "i64")
		fxInst(owner, "setOnDragDropped", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnDragDropped, "i64")
		// Node op property accessors
		for _, p := range []struct{ n, op string }{
			{"TextProperty", "fxPropText"}, {"ValueProperty", "fxPropValue"},
			{"SelectedProperty", "fxPropSelected"}, {"ProgressProperty", "fxPropProgress"},
			{"OpacityProperty", "fxPropOpacity"}, {"VisibleProperty", "fxPropVisible"},
			{"DisableProperty", "fxPropDisable"}, {"WidthProperty", "fxPropWidth"},
			{"HeightProperty", "fxPropHeight"}, {"XProperty", "fxPropX"}, {"YProperty", "fxPropY"},
		} {
			ret := "Ljavafx/beans/property/StringProperty;"
			switch p.op {
			case "fxPropSelected", "fxPropVisible", "fxPropDisable":
				ret = "Ljavafx/beans/property/BooleanProperty;"
			case "fxPropProgress", "fxPropOpacity", "fxPropWidth", "fxPropHeight", "fxPropX", "fxPropY":
				ret = "Ljavafx/beans/property/DoubleProperty;"
			case "fxPropValue":
				ret = "Ljavafx/beans/property/ObjectProperty;"
			}
			fxInstOp2(owner, "get"+p.n, "()"+ret, "jc_fx_node_get_prop", "i64", fxPropOp(p.op))
			fxInstOp2(owner, p.n, "()"+ret, "jc_fx_node_get_prop", "i64", fxPropOp(p.op))
		}
	}
	// Remove accidental duplicate method registration problem? We registered getLayoutX twice etc overwriting same key fine.
	// Constructors for all node classes (generic, class name drives defaults in C).
	for _, n := range []string{
		"javafx/scene/Node", "javafx/scene/Parent", "javafx/scene/Group",
		"javafx/scene/layout/Region", "javafx/scene/layout/Pane", "javafx/scene/layout/StackPane",
		"javafx/scene/layout/HBox", "javafx/scene/layout/VBox", "javafx/scene/layout/FlowPane",
		"javafx/scene/layout/GridPane", "javafx/scene/layout/BorderPane", "javafx/scene/layout/AnchorPane",
		"javafx/scene/layout/TilePane", "javafx/scene/control/Control", "javafx/scene/control/Labeled",
		"javafx/scene/control/Label", "javafx/scene/control/ButtonBase", "javafx/scene/control/Button",
		"javafx/scene/control/ToggleButton", "javafx/scene/control/CheckBox", "javafx/scene/control/RadioButton",
		"javafx/scene/control/Hyperlink", "javafx/scene/control/TextInputControl", "javafx/scene/control/TextField",
		"javafx/scene/control/PasswordField", "javafx/scene/control/TextArea", "javafx/scene/control/ChoiceBox",
		"javafx/scene/control/ComboBoxBase", "javafx/scene/control/ComboBox", "javafx/scene/control/ListView",
		"javafx/scene/control/ScrollPane", "javafx/scene/control/TabPane", "javafx/scene/control/MenuBar",
		"javafx/scene/control/Slider", "javafx/scene/control/ProgressBar", "javafx/scene/control/ProgressIndicator",
		"javafx/scene/control/Separator", "javafx/scene/control/TitledPane", "javafx/scene/control/Accordion",
		"javafx/scene/shape/Shape", "javafx/scene/shape/Rectangle", "javafx/scene/shape/Circle",
		"javafx/scene/shape/Ellipse", "javafx/scene/shape/Line", "javafx/scene/shape/Polygon",
		"javafx/scene/shape/Polyline", "javafx/scene/shape/Path", "javafx/scene/text/Text",
		"javafx/scene/canvas/Canvas", "javafx/scene/image/ImageView",
	} {
		fxInst(n, "<init>", "()V", "jc_fx_init0", "void")
	}
	// Common constructors with string, string+node, node, nodes array, double(s).
	for _, n := range []string{"javafx/scene/control/Label", "javafx/scene/control/Button", "javafx/scene/control/ToggleButton", "javafx/scene/control/CheckBox", "javafx/scene/control/RadioButton", "javafx/scene/control/Hyperlink", "javafx/scene/control/Tooltip"} {
		fxInst(n, "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
		fxInst(n, "<init>", "(Ljava/lang/String;Ljavafx/scene/Node;)V", "jc_fx_init_so", "void", "i64", "i64")
	}
	for _, n := range []string{"javafx/scene/control/Label", "javafx/scene/control/Button", "javafx/scene/control/ToggleButton", "javafx/scene/control/CheckBox", "javafx/scene/control/RadioButton", "javafx/scene/control/Hyperlink"} {
		fxInst(n, "<init>", "(Ljavafx/scene/Node;)V", "jc_fx_init_o", "void", "i64")
	}
	// Text controls constructors
	for _, n := range []string{"javafx/scene/control/TextField", "javafx/scene/control/PasswordField"} {
		fxInst(n, "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	}
	fxInst("javafx/scene/control/TextArea", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/control/TextArea", "<init>", "(II)V", "jc_fx_init_ii", "void", "i32", "i32")
	fxInst("javafx/scene/control/TextArea", "<init>", "(Ljava/lang/String;II)V", "jc_fx_init_sii", "void", "i64", "i32", "i32")
	fxInst("javafx/scene/control/ChoiceBox", "<init>", "(Ljavafx/collections/ObservableList;)V", "jc_fx_init_items", "void", "i64")
	fxInst("javafx/scene/control/ComboBox", "<init>", "(Ljavafx/collections/ObservableList;)V", "jc_fx_init_items", "void", "i64")
	fxInst("javafx/scene/control/ListView", "<init>", "(Ljavafx/collections/ObservableList;)V", "jc_fx_init_items", "void", "i64")
	fxInst("javafx/scene/control/ScrollPane", "<init>", "(Ljavafx/scene/Node;)V", "jc_fx_init_o", "void", "i64")
	fxInst("javafx/scene/control/TitledPane", "<init>", "(Ljava/lang/String;Ljavafx/scene/Node;)V", "jc_fx_init_so", "void", "i64", "i64")
	fxInst("javafx/scene/control/Slider", "<init>", "(DD)V", "jc_fx_init_dd", "void", "i64", "i64")
	fxInst("javafx/scene/control/ProgressBar", "<init>", "(D)V", "jc_fx_init_d", "void", "i64")
	fxInst("javafx/scene/control/ProgressIndicator", "<init>", "(D)V", "jc_fx_init_d", "void", "i64")
	fxInst("javafx/scene/control/Separator", "<init>", "(Ljavafx/geometry/Orientation;)V", "jc_fx_init_o", "void", "i64")
	for _, n := range []string{"javafx/scene/layout/HBox", "javafx/scene/layout/VBox"} {
		fxInst(n, "<init>", "(D)V", "jc_fx_init_d", "void", "i64")
		fxInst(n, "<init>", "([Ljavafx/scene/Node;)V", "jc_fx_init_nodes", "void", "i64")
		fxInst(n, "<init>", "(D[Ljavafx/scene/Node;)V", "jc_fx_init_dnodes", "void", "i64", "i64")
	}
	fxInst("javafx/scene/layout/FlowPane", "<init>", "(DD)V", "jc_fx_init_dd", "void", "i64", "i64")
	fxInst("javafx/scene/Group", "<init>", "([Ljavafx/scene/Node;)V", "jc_fx_init_nodes", "void", "i64")
	fxInst("javafx/scene/layout/StackPane", "<init>", "([Ljavafx/scene/Node;)V", "jc_fx_init_nodes", "void", "i64")
	// layout methods
	for _, n := range []string{"javafx/scene/layout/Pane", "javafx/scene/layout/StackPane", "javafx/scene/layout/HBox", "javafx/scene/layout/VBox", "javafx/scene/layout/FlowPane", "javafx/scene/layout/GridPane", "javafx/scene/layout/BorderPane", "javafx/scene/layout/AnchorPane", "javafx/scene/layout/TilePane", "javafx/scene/Group", "javafx/scene/Parent"} {
		fxInstOp2(n, "getChildren", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpChildren)
		fxInstOp2(n, "getChildrenUnmodifiable", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpChildren)
	}
	for _, n := range []string{"javafx/scene/layout/Pane", "javafx/scene/layout/HBox", "javafx/scene/layout/VBox", "javafx/scene/layout/FlowPane", "javafx/scene/layout/GridPane", "javafx/scene/layout/BorderPane", "javafx/scene/layout/StackPane"} {
		fxInst(n, "add", "(Ljavafx/scene/Node;)V", "jc_fx_node_add_child", "void", "i64")
		fxInst(n, "add", "(Ljavafx/scene/Node;II)V", "jc_fx_node_add_child_grid", "void", "i64", "i32", "i32")
		fxInst(n, "add", "(Ljavafx/scene/Node;IIII)V", "jc_fx_node_add_child_gridspan", "void", "i64", "i32", "i32", "i32", "i32")
		fxInstOp2(n, "getChildren", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpChildren)
	}
	for _, n := range []string{"javafx/scene/layout/HBox", "javafx/scene/layout/VBox"} {
		fxInstOp2(n, "setSpacing", "(D)V", "jc_fx_node_set_d", "void", fxOpSpacing, "i64")
		fxInstOp2(n, "getSpacing", "()D", "jc_fx_node_get_d", "i64", fxOpSpacing)
		fxInstOp2(n, "setAlignment", "(Ljavafx/geometry/Pos;)V", "jc_fx_node_set_o", "void", fxOpAlignment, "i64")
		fxInstOp2(n, "getAlignment", "()Ljavafx/geometry/Pos;", "jc_fx_node_get_o", "i64", fxOpAlignment)
		fxInstOp2(n, "setFillWidth", "(Z)V", "jc_fx_node_set_b", "void", fxOpFitToWidth, "i32")
		fxInstOp2(n, "isFillWidth", "()Z", "jc_fx_node_get_b", "i32", fxOpFitToWidth)
		fxInst(n, "setHgrow", "(Ljavafx/scene/Node;Ljavafx/scene/layout/Priority;)V", "", "void", "i64", "i64")
		fxInst(n, "setVgrow", "(Ljavafx/scene/Node;Ljavafx/scene/layout/Priority;)V", "", "void", "i64", "i64")
	}
	fxInstOp2("javafx/scene/layout/FlowPane", "setHgap", "(D)V", "jc_fx_node_set_d", "void", fxOpHgap, "i64")
	fxInstOp2("javafx/scene/layout/FlowPane", "getHgap", "()D", "jc_fx_node_get_d", "i64", fxOpHgap)
	fxInstOp2("javafx/scene/layout/FlowPane", "setVgap", "(D)V", "jc_fx_node_set_d", "void", fxOpVgap, "i64")
	fxInstOp2("javafx/scene/layout/FlowPane", "getVgap", "()D", "jc_fx_node_get_d", "i64", fxOpVgap)
	fxInstOp2("javafx/scene/layout/FlowPane", "setOrientation", "(Ljavafx/geometry/Orientation;)V", "jc_fx_node_set_o", "void", fxOpOrientation, "i64")
	fxInstOp2("javafx/scene/layout/FlowPane", "getOrientation", "()Ljavafx/geometry/Orientation;", "jc_fx_node_get_o", "i64", fxOpOrientation)
	fxInst("javafx/scene/layout/FlowPane", "<init>", "(Ljavafx/geometry/Orientation;DD)V", "jc_fx_init_odd", "void", "i64", "i64", "i64")
	for _, n := range []string{"javafx/scene/layout/GridPane", "javafx/scene/layout/AnchorPane"} {
		fxInstOp2(n, "setHgap", "(D)V", "jc_fx_node_set_d", "void", fxOpHgap, "i64")
		fxInstOp2(n, "setVgap", "(D)V", "jc_fx_node_set_d", "void", fxOpVgap, "i64")
		fxInst(n, "setHgrow", "(Ljavafx/scene/Node;Ljavafx/scene/layout/Priority;)V", "", "void", "i64", "i64")
		fxInst(n, "setVgrow", "(Ljavafx/scene/Node;Ljavafx/scene/layout/Priority;)V", "", "void", "i64", "i64")
	}
	for _, n := range []string{"javafx/scene/layout/BorderPane"} {
		for _, side := range []struct{ N, op string }{{"Center", "fxOpContent"}, {"Top", "fxOpPadding"}, {"Bottom", "fxOpBackground"}, {"Left", "fxOpGraphic"}, {"Right", "fxOpTooltip"}} {
			_ = side
		}
		fxInstOp2(n, "setCenter", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", 164, "i64")
		fxInstOp2(n, "getCenter", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", 164)
		fxInstOp2(n, "setTop", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", 165, "i64")
		fxInstOp2(n, "setBottom", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", 166, "i64")
		fxInstOp2(n, "setLeft", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", 167, "i64")
		fxInstOp2(n, "setRight", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", 168, "i64")
		fxInstOp2(n, "getTop", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", 165)
		fxInstOp2(n, "getBottom", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", 166)
	}
	// Region/layout common properties.
	for _, n := range []string{"javafx/scene/layout/Region", "javafx/scene/layout/Pane", "javafx/scene/layout/HBox", "javafx/scene/layout/VBox", "javafx/scene/layout/FlowPane", "javafx/scene/layout/GridPane", "javafx/scene/layout/BorderPane", "javafx/scene/layout/StackPane", "javafx/scene/layout/AnchorPane", "javafx/scene/control/Control", "javafx/scene/control/Labeled", "javafx/scene/control/Label", "javafx/scene/control/ButtonBase", "javafx/scene/control/Button", "javafx/scene/control/TextField", "javafx/scene/control/TextArea"} {
		fxInstOp2(n, "getWidth", "()D", "jc_fx_node_get_d", "i64", fxOpWidth)
		fxInstOp2(n, "getHeight", "()D", "jc_fx_node_get_d", "i64", fxOpHeight)
		fxInstOp2(n, "getPrefWidth", "()D", "jc_fx_node_get_d", "i64", fxOpPrefWidth)
		fxInstOp2(n, "getPrefHeight", "()D", "jc_fx_node_get_d", "i64", fxOpPrefHeight)
		fxInstOp2(n, "setPrefWidth", "(D)V", "jc_fx_node_set_d", "void", fxOpPrefWidth, "i64")
		fxInstOp2(n, "setPrefHeight", "(D)V", "jc_fx_node_set_d", "void", fxOpPrefHeight, "i64")
		fxInstOp2(n, "setMinWidth", "(D)V", "jc_fx_node_set_d", "void", fxOpMinWidth, "i64")
		fxInstOp2(n, "setMinHeight", "(D)V", "jc_fx_node_set_d", "void", fxOpMinHeight, "i64")
		fxInstOp2(n, "setMaxWidth", "(D)V", "jc_fx_node_set_d", "void", fxOpMaxWidth, "i64")
		fxInstOp2(n, "setMaxHeight", "(D)V", "jc_fx_node_set_d", "void", fxOpMaxHeight, "i64")
		fxInstOp2(n, "getMinWidth", "()D", "jc_fx_node_get_d", "i64", fxOpMinWidth)
		fxInstOp2(n, "getMinHeight", "()D", "jc_fx_node_get_d", "i64", fxOpMinHeight)
		fxInstOp2(n, "getMaxWidth", "()D", "jc_fx_node_get_d", "i64", fxOpMaxWidth)
		fxInstOp2(n, "getMaxHeight", "()D", "jc_fx_node_get_d", "i64", fxOpMaxHeight)
		fxInstOp2(n, "setPadding", "(Ljavafx/geometry/Insets;)V", "jc_fx_node_set_o", "void", fxOpPadding, "i64")
		fxInstOp2(n, "getPadding", "()Ljavafx/geometry/Insets;", "jc_fx_node_get_o", "i64", fxOpPadding)
		fxInstOp2(n, "setBackground", "(Ljavafx/scene/layout/Background;)V", "jc_fx_node_set_o", "void", fxOpBackground, "i64")
		fxInstOp2(n, "getBackground", "()Ljavafx/scene/layout/Background;", "jc_fx_node_get_o", "i64", fxOpBackground)
		fxInst(n, "setPrefSize", "(DD)V", "jc_fx_node_set_dd", "void", "i64", "i64")
		fxDrop(n, "setMinSize", "(DD)V")
		fxDrop(n, "setMaxSize", "(DD)V")
		fxInst(n, "getWidthProperty", "()Ljavafx/beans/property/ReadOnlyDoubleProperty;", "jc_fx_node_get_prop", "i64", "i32 "+fmt.Sprint(fxPropWidth))
	}
	// Labeled/controls.
	labeled := []string{"javafx/scene/control/Labeled", "javafx/scene/control/Label", "javafx/scene/control/ButtonBase", "javafx/scene/control/Button", "javafx/scene/control/ToggleButton", "javafx/scene/control/CheckBox", "javafx/scene/control/RadioButton", "javafx/scene/control/Hyperlink", "javafx/scene/control/TextField", "javafx/scene/control/PasswordField", "javafx/scene/control/TextArea", "javafx/scene/control/TitledPane"}
	for _, n := range labeled {
		fxInstOp2(n, "setText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpText, "i64")
		fxInstOp2(n, "getText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpText)
		fxInstOp2(n, "textProperty", "()Ljavafx/beans/property/StringProperty;", "jc_fx_node_get_prop", "i64", fxPropText)
		fxInstOp2(n, "setTextFill", "(Ljavafx/scene/paint/Paint;)V", "jc_fx_node_set_o", "void", fxOpTextFill, "i64")
		fxInstOp2(n, "getTextFill", "()Ljavafx/scene/paint/Paint;", "jc_fx_node_get_o", "i64", fxOpTextFill)
		fxInstOp2(n, "setFont", "(Ljavafx/scene/text/Font;)V", "jc_fx_node_set_o", "void", fxOpFont, "i64")
		fxInstOp2(n, "getFont", "()Ljavafx/scene/text/Font;", "jc_fx_node_get_o", "i64", fxOpFont)
		fxInstOp2(n, "setGraphic", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpGraphic, "i64")
		fxInstOp2(n, "getGraphic", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", fxOpGraphic)
		fxInstOp2(n, "setAlignment", "(Ljavafx/geometry/Pos;)V", "jc_fx_node_set_o", "void", fxOpAlignment, "i64")
		fxInstOp2(n, "setWrapText", "(Z)V", "jc_fx_node_set_b", "void", fxOpWrapText, "i32")
		fxInstOp2(n, "isWrapText", "()Z", "jc_fx_node_get_b", "i32", fxOpWrapText)
		fxInstOp2(n, "setWrapLength", "(D)V", "jc_fx_node_set_d", "void", fxOpWrapLength, "i64")
		fxInstOp2(n, "setContentDisplay", "(Ljavafx/scene/control/ContentDisplay;)V", "jc_fx_node_set_o", "void", fxOpContentDisplay, "i64")
		fxInstOp2(n, "setOnAction", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnAction, "i64")
		fxInstOp2(n, "getOnAction", "()Ljavafx/event/EventHandler;", "jc_fx_node_get_o", "i64", fxOpOnAction)
		fxInstOp2(n, "onActionProperty", "()Ljavafx/beans/property/ObjectProperty;", "jc_fx_node_get_o", "i64", fxOpOnAction)
		fxInstOp2(n, "setTooltip", "(Ljavafx/scene/control/Tooltip;)V", "jc_fx_node_set_o", "void", fxOpTooltip, "i64")
		fxInst(n, "fire", "()V", "jc_fx_node_fire_action", "void")
	}
	for _, n := range []string{"javafx/scene/control/Button", "javafx/scene/control/ToggleButton", "javafx/scene/control/CheckBox", "javafx/scene/control/RadioButton", "javafx/scene/control/Hyperlink"} {
		fxInstOp2(n, "setDefaultButton", "(Z)V", "jc_fx_node_set_b", "void", fxOpDefaultButton, "i32")
		fxInstOp2(n, "isDefaultButton", "()Z", "jc_fx_node_get_b", "i32", fxOpDefaultButton)
		fxInstOp2(n, "setCancelButton", "(Z)V", "jc_fx_node_set_b", "void", fxOpCancelButton, "i32")
		fxInstOp2(n, "isCancelButton", "()Z", "jc_fx_node_get_b", "i32", fxOpCancelButton)
		fxInstOp2(n, "setSelected", "(Z)V", "jc_fx_node_set_b", "void", fxOpSelected, "i32")
		fxInstOp2(n, "isSelected", "()Z", "jc_fx_node_get_b", "i32", fxOpSelected)
		fxInstOp2(n, "selectedProperty", "()Ljavafx/beans/property/BooleanProperty;", "jc_fx_node_get_prop", "i64", fxPropSelected)
		fxInstOp2(n, "setToggleGroup", "(Ljavafx/scene/control/ToggleGroup;)V", "jc_fx_node_set_o", "void", fxOpToggleGroup, "i64")
		fxInstOp2(n, "getToggleGroup", "()Ljavafx/scene/control/ToggleGroup;", "jc_fx_node_get_o", "i64", fxOpToggleGroup)
		fxInst(n, "fire", "()V", "jc_fx_node_fire_action", "void")
	}
	// Text input methods.
	ti := []string{"javafx/scene/control/TextInputControl", "javafx/scene/control/TextField", "javafx/scene/control/PasswordField", "javafx/scene/control/TextArea"}
	for _, n := range ti {
		fxInstOp2(n, "setText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpText, "i64")
		fxInstOp2(n, "getText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpText)
		fxInstOp2(n, "textProperty", "()Ljavafx/beans/property/StringProperty;", "jc_fx_node_get_prop", "i64", fxPropText)
		fxInstOp2(n, "setPromptText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpPromptText, "i64")
		fxInstOp2(n, "getPromptText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpPromptText)
		fxInstOp2(n, "setEditable", "(Z)V", "jc_fx_node_set_b", "void", fxOpEditable, "i32")
		fxInstOp2(n, "isEditable", "()Z", "jc_fx_node_get_b", "i32", fxOpEditable)
		fxInstOp2(n, "setPrefColumnCount", "(I)V", "jc_fx_node_set_i", "void", fxOpPrefColumnCount, "i32")
		fxInstOp2(n, "getPrefColumnCount", "()I", "jc_fx_node_get_i", "i32", fxOpPrefColumnCount)
		fxInstOp2(n, "setPrefRowCount", "(I)V", "jc_fx_node_set_i", "void", fxOpPrefRowCount, "i32")
		fxInstOp2(n, "setOnAction", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnAction, "i64")
		fxInst(n, "appendText", "(Ljava/lang/String;)V", "jc_fx_text_append", "void", "i64")
		fxInst(n, "insertText", "(ILjava/lang/String;)V", "jc_fx_text_insert", "void", "i32", "i64")
		fxInst(n, "deleteText", "(II)V", "jc_fx_text_delete", "void", "i32", "i32")
		fxDrop(n, "selectAll", "()V")
		fxInst(n, "getLength", "()I", "jc_fx_text_length", "i32")
		fxInst(n, "getSelectedText", "()Ljava/lang/String;", "jc_fx_noop_str", "i64")
		fxDrop(n, "positionCaret", "(I)V")
		fxDrop(n, "deselect", "()V")
	}
	fxInstOp2("javafx/scene/control/TextArea", "setWrapText", "(Z)V", "jc_fx_node_set_b", "void", fxOpWrapText, "i32")
	fxInstOp2("javafx/scene/control/TextArea", "isWrapText", "()Z", "jc_fx_node_get_b", "i32", fxOpWrapText)
	// ChoiceBox / ComboBox / ListView / SelectionModel / TabPane.
	for _, n := range []string{"javafx/scene/control/ChoiceBox", "javafx/scene/control/ComboBoxBase", "javafx/scene/control/ComboBox", "javafx/scene/control/ListView"} {
		fxInstOp2(n, "getItems", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpItems)
		fxInstOp2(n, "setItems", "(Ljavafx/collections/ObservableList;)V", "jc_fx_node_set_o", "void", fxOpItems, "i64")
		fxInstOp2(n, "getValue", "()Ljava/lang/Object;", "jc_fx_node_get_o", "i64", fxOpValueObj)
		fxInstOp2(n, "setValue", "(Ljava/lang/Object;)V", "jc_fx_node_set_o", "void", fxOpValueObj, "i64")
		fxInstOp2(n, "valueProperty", "()Ljavafx/beans/property/ObjectProperty;", "jc_fx_node_get_prop", "i64", fxPropValue)
		fxInstOp2(n, "setOnAction", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnAction, "i64")
		fxInstOp2(n, "getOnAction", "()Ljavafx/event/EventHandler;", "jc_fx_node_get_o", "i64", fxOpOnAction)
		fxDrop(n, "show", "()V")
		fxDrop(n, "hide", "()V")
		fxInst(n, "getSelectionModel", "()Ljavafx/scene/control/SelectionModel;", "jc_fx_node_get_selection", "i64")
		fxInst(n, "getSelectionModel", "()Ljavafx/scene/control/SingleSelectionModel;", "jc_fx_node_get_selection", "i64")
		fxInst(n, "getSelectionModel", "()Ljavafx/scene/control/MultipleSelectionModel;", "jc_fx_node_get_selection", "i64")
	}
	fxInstOp2("javafx/scene/control/ComboBox", "setPromptText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpPromptText, "i64")
	fxInstOp2("javafx/scene/control/ComboBox", "getPromptText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpPromptText)
	fxInstOp2("javafx/scene/control/ComboBox", "setEditable", "(Z)V", "jc_fx_node_set_b", "void", fxOpEditable, "i32")
	fxInst("javafx/scene/control/ChoiceBox", "getSelectionModel", "()Ljavafx/scene/control/SingleSelectionModel;", "jc_fx_node_get_selection", "i64")
	// Selection model methods
	for _, n := range []string{"javafx/scene/control/SelectionModel", "javafx/scene/control/SingleSelectionModel", "javafx/scene/control/MultipleSelectionModel"} {
		fxInst(n, "getSelectedItem", "()Ljava/lang/Object;", "jc_fx_sel_get_item", "i64")
		fxInst(n, "setSelectedItem", "(Ljava/lang/Object;)V", "jc_fx_sel_set_item", "void", "i64")
		fxInst(n, "getSelectedIndex", "()I", "jc_fx_sel_get_index", "i32")
		fxInst(n, "setSelectedIndex", "(I)V", "jc_fx_sel_set_index", "void", "i32")
		fxInst(n, "select", "(I)V", "jc_fx_sel_set_index", "void", "i32")
		fxInst(n, "select", "(Ljava/lang/Object;)V", "jc_fx_sel_set_item", "void", "i64")
		fxInst(n, "clearSelection", "()V", "jc_fx_sel_clear", "void")
		fxInst(n, "getSelectedIndices", "()Ljava/util/List;", "jc_fx_sel_indices", "i64")
		fxInst(n, "selectedItemProperty", "()Ljavafx/beans/property/ObjectProperty;", "jc_fx_sel_prop", "i64", "i32 1")
		fxInst(n, "selectedIndexProperty", "()Ljavafx/beans/property/IntegerProperty;", "jc_fx_sel_prop", "i64", "i32 2")
		fxDrop(n, "setSelectionMode", "(Ljavafx/scene/control/SelectionMode;)V", "i64")
	}
	fxDrop("javafx/scene/control/ListView", "setCellFactory", "(Ljavafx/util/Callback;)V", "i64")
	fxInstOp2("javafx/scene/control/ListView", "setOnMouseClicked", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnMouseClicked, "i64")
	fxInst("javafx/scene/control/ListView", "getItems", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(fxOpItems))
	fxInst("javafx/scene/control/TabPane", "getTabs", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(fxOpTabs))
	fxInst("javafx/scene/control/TabPane", "getSelectionModel", "()Ljavafx/scene/control/SingleSelectionModel;", "jc_fx_node_get_selection", "i64")
	fxDrop("javafx/scene/control/TabPane", "setTabClosingPolicy", "(Ljavafx/scene/control/TabPane$TabClosingPolicy;)V", "i64")
	fxInst("javafx/scene/control/Tab", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/Tab", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/control/Tab", "<init>", "(Ljava/lang/String;Ljavafx/scene/Node;)V", "jc_fx_init_so", "void", "i64", "i64")
	fxInstOp2("javafx/scene/control/Tab", "setContent", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpContent, "i64")
	fxInstOp2("javafx/scene/control/Tab", "getContent", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", fxOpContent)
	fxInstOp2("javafx/scene/control/Tab", "setText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpText, "i64")
	fxInstOp2("javafx/scene/control/Tab", "getText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpText)
	fxInstOp2("javafx/scene/control/Tab", "setClosable", "(Z)V", "jc_fx_node_set_b", "void", fxOpClosable, "i32")
	fxInstOp2("javafx/scene/control/Tab", "isClosable", "()Z", "jc_fx_node_get_b", "i32", fxOpClosable)
	fxInstOp2("javafx/scene/control/Tab", "setDisable", "(Z)V", "jc_fx_node_set_b", "void", fxOpDisable, "i32")
	fxInstOp2("javafx/scene/control/Tab", "isDisable", "()Z", "jc_fx_node_get_b", "i32", fxOpDisable)
	fxInstOp2("javafx/scene/control/Tab", "setGraphic", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpGraphic, "i64")
	fxInstOp2("javafx/scene/control/Tab", "setOnSelectionChanged", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnSelectionChanged, "i64")
	fxInst("javafx/scene/control/Tab", "setOnClosed", "(Ljavafx/event/EventHandler;)V", "", "void", "i64")
	fxInst("javafx/scene/control/ScrollPane", "<init>", "(Ljavafx/scene/Node;)V", "jc_fx_init_o", "void", "i64")
	fxInstOp2("javafx/scene/control/ScrollPane", "setContent", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpContent, "i64")
	fxInstOp2("javafx/scene/control/ScrollPane", "getContent", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", fxOpContent)
	fxInstOp2("javafx/scene/control/ScrollPane", "setFitToWidth", "(Z)V", "jc_fx_node_set_b", "void", fxOpFitToWidth, "i32")
	fxInstOp2("javafx/scene/control/ScrollPane", "isFitToWidth", "()Z", "jc_fx_node_get_b", "i32", fxOpFitToWidth)
	fxInstOp2("javafx/scene/control/ScrollPane", "setFitToHeight", "(Z)V", "jc_fx_node_set_b", "void", fxOpFitToHeight, "i32")
	fxInstOp2("javafx/scene/control/ScrollPane", "isFitToHeight", "()Z", "jc_fx_node_get_b", "i32", fxOpFitToHeight)
	fxInstOp2("javafx/scene/control/ScrollPane", "setPannable", "(Z)V", "jc_fx_node_set_b", "void", fxOpPannable, "i32")
	fxDrop("javafx/scene/control/ScrollPane", "setHbarPolicy", "(Ljavafx/scene/control/ScrollPane$ScrollBarPolicy;)V", "i64")
	fxDrop("javafx/scene/control/ScrollPane", "setVbarPolicy", "(Ljavafx/scene/control/ScrollPane$ScrollBarPolicy;)V", "i64")
	// Menus.
	fxInst("javafx/scene/control/MenuItem", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/MenuItem", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/control/MenuItem", "<init>", "(Ljava/lang/String;Ljavafx/scene/Node;)V", "jc_fx_init_so", "void", "i64", "i64")
	fxInst("javafx/scene/control/Menu", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/Menu", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/control/Menu", "<init>", "(Ljava/lang/String;[Ljavafx/scene/Node;)V", "jc_fx_init_so", "void", "i64", "i64")
	fxInst("javafx/scene/control/CheckMenuItem", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/control/CheckMenuItem", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/RadioMenuItem", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/control/SeparatorMenuItem", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/ContextMenu", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/ContextMenu", "<init>", "([Ljavafx/scene/control/MenuItem;)V", "jc_fx_init_nodes", "void", "i64")
	for _, n := range []string{"javafx/scene/control/MenuItem", "javafx/scene/control/Menu", "javafx/scene/control/CheckMenuItem", "javafx/scene/control/RadioMenuItem"} {
		fxInstOp2(n, "setText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpText, "i64")
		fxInstOp2(n, "getText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpText)
		fxInstOp2(n, "setOnAction", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", fxOpOnAction, "i64")
		fxInstOp2(n, "getOnAction", "()Ljavafx/event/EventHandler;", "jc_fx_node_get_o", "i64", fxOpOnAction)
		fxInstOp2(n, "setDisable", "(Z)V", "jc_fx_node_set_b", "void", fxOpDisable, "i32")
		fxInstOp2(n, "isDisable", "()Z", "jc_fx_node_get_b", "i32", fxOpDisable)
		fxInstOp2(n, "setGraphic", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpGraphic, "i64")
		fxInstOp2(n, "setVisible", "(Z)V", "jc_fx_node_set_b", "void", fxOpVisible, "i32")
		fxInst(n, "fire", "()V", "jc_fx_node_fire_action", "void")
	}
	for _, n := range []string{"javafx/scene/control/Menu", "javafx/scene/control/ContextMenu"} {
		fxInstOp2(n, "getItems", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpItems)
	}
	fxInstOp2("javafx/scene/control/MenuBar", "getMenus", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpMenus)
	fxInst("javafx/scene/control/MenuBar", "<init>", "([Ljavafx/scene/control/Menu;)V", "jc_fx_init_nodes", "void", "i64")
	fxDrop("javafx/scene/control/MenuBar", "setUseSystemMenuBar", "(Z)V")
	fxInstOp2("javafx/scene/control/CheckMenuItem", "setSelected", "(Z)V", "jc_fx_node_set_b", "void", fxOpSelected, "i32")
	fxInst("javafx/scene/control/CheckMenuItem", "isSelected", "()Z", "jc_fx_node_get_b", "i32", "i32 "+fmt.Sprint(fxOpSelected))
	fxInst("javafx/scene/control/CheckMenuItem", "selectedProperty", "()Ljavafx/beans/property/BooleanProperty;", "jc_fx_node_get_prop", "i64", "i32 "+fmt.Sprint(fxPropSelected))
	fxInstOp2("javafx/scene/control/RadioMenuItem", "setSelected", "(Z)V", "jc_fx_node_set_b", "void", fxOpSelected, "i32")
	fxInst("javafx/scene/control/RadioMenuItem", "isSelected", "()Z", "jc_fx_node_get_b", "i32", "i32 "+fmt.Sprint(fxOpSelected))
	fxInst("javafx/scene/control/RadioMenuItem", "selectedProperty", "()Ljavafx/beans/property/BooleanProperty;", "jc_fx_node_get_prop", "i64", "i32 "+fmt.Sprint(fxPropSelected))
	fxInst("javafx/scene/control/Tooltip", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInstOp2("javafx/scene/control/Tooltip", "setText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpText, "i64")
	fxInstOp2("javafx/scene/control/Tooltip", "getText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpText)
	fxDrop("javafx/scene/control/Tooltip", "show", "(Ljavafx/scene/Node;DD)V", "i64", "i64", "i64")
	fxDrop("javafx/scene/control/Tooltip", "hide", "()V")
	// Slider / Progress / Separator / TitledPane / Accordion.
	fxInstOp2("javafx/scene/control/Slider", "setMin", "(D)V", "jc_fx_node_set_d", "void", fxOpMin, "i64")
	fxInstOp2("javafx/scene/control/Slider", "getMin", "()D", "jc_fx_node_get_d", "i64", fxOpMin)
	fxInstOp2("javafx/scene/control/Slider", "setMax", "(D)V", "jc_fx_node_set_d", "void", fxOpMax, "i64")
	fxInstOp2("javafx/scene/control/Slider", "getMax", "()D", "jc_fx_node_get_d", "i64", fxOpMax)
	fxInstOp2("javafx/scene/control/Slider", "setValue", "(D)V", "jc_fx_node_set_d", "void", fxOpValueDouble, "i64")
	fxInstOp2("javafx/scene/control/Slider", "getValue", "()D", "jc_fx_node_get_d", "i64", fxOpValueDouble)
	fxInstOp2("javafx/scene/control/Slider", "setBlockIncrement", "(D)V", "jc_fx_node_set_d", "void", fxOpBlockIncrement, "i64")
	fxInstOp2("javafx/scene/control/Slider", "setMajorTickUnit", "(D)V", "jc_fx_node_set_d", "void", fxOpMajorTickUnit, "i64")
	fxInstOp2("javafx/scene/control/Slider", "setShowTickMarks", "(Z)V", "jc_fx_node_set_b", "void", fxOpShowTickMarks, "i32")
	fxInstOp2("javafx/scene/control/Slider", "setSnapToTicks", "(Z)V", "jc_fx_node_set_b", "void", fxOpSnapToTicks, "i32")
	fxInstOp2("javafx/scene/control/Slider", "setOrientation", "(Ljavafx/geometry/Orientation;)V", "jc_fx_node_set_o", "void", fxOpOrientation, "i64")
	fxInstOp2("javafx/scene/control/Slider", "valueProperty", "()Ljavafx/beans/property/DoubleProperty;", "jc_fx_node_get_prop", "i64", fxPropValue)
	for _, n := range []string{"javafx/scene/control/ProgressBar", "javafx/scene/control/ProgressIndicator"} {
		fxInstOp2(n, "setProgress", "(D)V", "jc_fx_node_set_d", "void", fxOpProgress, "i64")
		fxInstOp2(n, "getProgress", "()D", "jc_fx_node_get_d", "i64", fxOpProgress)
		fxInstOp2(n, "progressProperty", "()Ljavafx/beans/property/DoubleProperty;", "jc_fx_node_get_prop", "i64", fxPropProgress)
	}
	fxInstOp2("javafx/scene/control/TitledPane", "setContent", "(Ljavafx/scene/Node;)V", "jc_fx_node_set_o", "void", fxOpContent, "i64")
	fxInstOp2("javafx/scene/control/TitledPane", "getContent", "()Ljavafx/scene/Node;", "jc_fx_node_get_o", "i64", fxOpContent)
	fxInstOp2("javafx/scene/control/TitledPane", "setExpanded", "(Z)V", "jc_fx_node_set_b", "void", fxOpExpanded, "i32")
	fxInstOp2("javafx/scene/control/TitledPane", "isExpanded", "()Z", "jc_fx_node_get_b", "i32", fxOpExpanded)
	fxInstOp2("javafx/scene/control/TitledPane", "setCollapsible", "(Z)V", "jc_fx_node_set_b", "void", fxOpCollapsible, "i32")
	fxInstOp2("javafx/scene/control/Accordion", "getPanes", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", fxOpPanes)
	fxInst("javafx/scene/control/ToggleGroup", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/scene/control/ToggleGroup", "getToggles", "()Ljavafx/collections/ObservableList;", "jc_fx_toggle_group_toggles", "i64")
	fxInst("javafx/scene/control/ToggleGroup", "getSelectedToggle", "()Ljavafx/scene/control/Toggle;", "jc_fx_toggle_group_selected", "i64")
	fxInst("javafx/scene/control/ToggleGroup", "selectToggle", "(Ljavafx/scene/control/Toggle;)V", "jc_fx_toggle_group_select", "void", "i64")
	fxInstOp2("javafx/scene/control/ToggleButton", "setToggleGroup", "(Ljavafx/scene/control/ToggleGroup;)V", "jc_fx_node_set_o", "void", fxOpToggleGroup, "i64")
	fxInstOp2("javafx/scene/control/ToggleButton", "getToggleGroup", "()Ljavafx/scene/control/ToggleGroup;", "jc_fx_node_get_o", "i64", fxOpToggleGroup)

	// ---------------- shapes ----------------
	for _, n := range []string{"javafx/scene/shape/Shape", "javafx/scene/shape/Rectangle", "javafx/scene/shape/Circle", "javafx/scene/shape/Ellipse", "javafx/scene/shape/Line", "javafx/scene/shape/Polygon", "javafx/scene/shape/Polyline", "javafx/scene/shape/Path", "javafx/scene/text/Text"} {
		fxInstOp2(n, "setFill", "(Ljavafx/scene/paint/Paint;)V", "jc_fx_node_set_o", "void", fxOpFill, "i64")
		fxInstOp2(n, "getFill", "()Ljavafx/scene/paint/Paint;", "jc_fx_node_get_o", "i64", fxOpFill)
		fxInst(n, "fillProperty", "()Ljavafx/beans/property/ObjectProperty;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(fxOpFill))
		fxInstOp2(n, "setStroke", "(Ljavafx/scene/paint/Paint;)V", "jc_fx_node_set_o", "void", fxOpStroke, "i64")
		fxInstOp2(n, "getStroke", "()Ljavafx/scene/paint/Paint;", "jc_fx_node_get_o", "i64", fxOpStroke)
		fxInst(n, "strokeProperty", "()Ljavafx/beans/property/ObjectProperty;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(fxOpStroke))
		fxInstOp2(n, "setStrokeWidth", "(D)V", "jc_fx_node_set_d", "void", fxOpStrokeWidth, "i64")
		fxInstOp2(n, "getStrokeWidth", "()D", "jc_fx_node_get_d", "i64", fxOpStrokeWidth)
		fxInstOp2(n, "setSmooth", "(Z)V", "jc_fx_node_set_b", "void", fxOpSmooth, "i32")
	}
	// shape geometry
	shapeProps := map[string][][2]string{
		"javafx/scene/shape/Rectangle": {{"X", "fxOpX"}, {"Y", "fxOpY"}, {"Width", "fxOpWidth"}, {"Height", "fxOpHeight"}, {"ArcWidth", "fxOpArcWidth"}, {"ArcHeight", "fxOpArcHeight"}},
		"javafx/scene/shape/Circle":    {{"CenterX", "fxOpCenterX"}, {"CenterY", "fxOpCenterY"}, {"Radius", "fxOpRadius"}},
		"javafx/scene/shape/Ellipse":   {{"CenterX", "fxOpCenterX"}, {"CenterY", "fxOpCenterY"}, {"RadiusX", "fxOpRx"}, {"RadiusY", "fxOpRy"}},
		"javafx/scene/shape/Line":      {{"StartX", "fxOpStartX"}, {"StartY", "fxOpStartY"}, {"EndX", "fxOpEndX"}, {"EndY", "fxOpEndY"}},
	}
	for cls, props := range shapeProps {
		for _, p := range props {
			op := fxNodeOp(p[1])
			fxInstOp2(cls, "get"+p[0], "()D", "jc_fx_node_get_d", "i64", op)
			fxInstOp2(cls, "set"+p[0], "(D)V", "jc_fx_node_set_d", "void", op, "i64")
		}
	}
	fxInst("javafx/scene/shape/Rectangle", "<init>", "(DD)V", "jc_fx_init_dd", "void", "i64", "i64")
	fxInst("javafx/scene/shape/Rectangle", "<init>", "(DDDD)V", "jc_fx_init_dddd", "void", "i64", "i64", "i64", "i64")
	fxInst("javafx/scene/shape/Circle", "<init>", "(D)V", "jc_fx_init_d", "void", "i64")
	fxInst("javafx/scene/shape/Circle", "<init>", "(DDD)V", "jc_fx_init_ddd", "void", "i64", "i64", "i64")
	fxInst("javafx/scene/shape/Ellipse", "<init>", "(DD)V", "jc_fx_init_dd", "void", "i64", "i64")
	fxInst("javafx/scene/shape/Ellipse", "<init>", "(DDDD)V", "jc_fx_init_dddd", "void", "i64", "i64", "i64", "i64")
	fxInst("javafx/scene/shape/Line", "<init>", "(DDDD)V", "jc_fx_init_dddd", "void", "i64", "i64", "i64", "i64")
	fxInst("javafx/scene/shape/Polygon", "<init>", "([D)V", "jc_fx_init_darr", "void", "i64")
	fxInst("javafx/scene/shape/Polyline", "<init>", "([D)V", "jc_fx_init_darr", "void", "i64")
	fxInst("javafx/scene/shape/Polygon", "getPoints", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", "i32 170")
	fxInst("javafx/scene/shape/Polyline", "getPoints", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", "i32 170")
	fxInst("javafx/scene/shape/Path", "getElements", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", "i32 171")
	for _, n := range []string{"javafx/scene/shape/MoveTo", "javafx/scene/shape/LineTo", "javafx/scene/shape/CubicCurveTo", "javafx/scene/shape/QuadCurveTo", "javafx/scene/shape/ClosePath"} {
		fxInst(n, "<init>", "()V", "jc_fx_init0", "void")
		fxInst(n, "<init>", "(DD)V", "jc_fx_init_dd", "void", "i64", "i64")
		fxInst(n, "<init>", "(DDDD)V", "jc_fx_init_dddd", "void", "i64", "i64", "i64", "i64")
		fxDrop(n, "<init>", "(DDDDDD)V")
		for _, p := range [][2]string{{"X", "fxOpX"}, {"Y", "fxOpY"}, {"ControlX", "fxOpCenterX"}, {"ControlY", "fxOpCenterY"}, {"ControlX1", "fxOpStartX"}, {"ControlY1", "fxOpStartY"}, {"ControlX2", "fxOpEndX"}, {"ControlY2", "fxOpEndY"}} {
			op := fxNodeOp(p[1])
			fxInstOp2(n, "get"+p[0], "()D", "jc_fx_node_get_d", "i64", op)
			fxInstOp2(n, "set"+p[0], "(D)V", "jc_fx_node_set_d", "void", op, "i64")
		}
	}
	// Text class (actual package javafx.scene.text.Text in old code? Keep both via class mapping? We use javafx/scene/text/Text? Wait class above created javafx/scene/text/Text, but actual JavaFX is javafx.scene.text.Text.)
	fxInst("javafx/scene/text/Text", "<init>", "(Ljava/lang/String;)V", "jc_fx_init_s", "void", "i64")
	fxInst("javafx/scene/text/Text", "<init>", "(DDLjava/lang/String;)V", "jc_fx_init_dds", "void", "i64", "i64", "i64")
	fxInstOp2("javafx/scene/text/Text", "setText", "(Ljava/lang/String;)V", "jc_fx_node_set_o", "void", fxOpText, "i64")
	fxInstOp2("javafx/scene/text/Text", "getText", "()Ljava/lang/String;", "jc_fx_node_get_o", "i64", fxOpText)
	fxInstOp2("javafx/scene/text/Text", "setX", "(D)V", "jc_fx_node_set_d", "void", fxOpX, "i64")
	fxInstOp2("javafx/scene/text/Text", "setY", "(D)V", "jc_fx_node_set_d", "void", fxOpY, "i64")
	fxInstOp2("javafx/scene/text/Text", "setFont", "(Ljavafx/scene/text/Font;)V", "jc_fx_node_set_o", "void", fxOpFont, "i64")
	fxInstOp2("javafx/scene/text/Text", "getFont", "()Ljavafx/scene/text/Font;", "jc_fx_node_get_o", "i64", fxOpFont)
	fxInstOp2("javafx/scene/text/Text", "setTextAlignment", "(Ljavafx/scene/text/TextAlignment;)V", "jc_fx_node_set_o", "void", fxOpAlignment, "i64")

	// ---------------- Canvas / GraphicsContext ----------------
	fxInst("javafx/scene/canvas/Canvas", "<init>", "(DD)V", "jc_fx_init_dd", "void", "i64", "i64")
	fxInstOp2("javafx/scene/canvas/Canvas", "getWidth", "()D", "jc_fx_node_get_d", "i64", fxOpWidth)
	fxInstOp2("javafx/scene/canvas/Canvas", "getHeight", "()D", "jc_fx_node_get_d", "i64", fxOpHeight)
	fxInst("javafx/scene/canvas/Canvas", "getGraphicsContext2D", "()Ljavafx/scene/canvas/GraphicsContext;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(fxOpGraphicsContext))
	fxInst("javafx/scene/canvas/Canvas", "getGraphicsContext", "()Ljavafx/scene/canvas/GraphicsContext;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(fxOpGraphicsContext))
	gc := "javafx/scene/canvas/GraphicsContext"
	fxInst(gc, "setFill", "(Ljavafx/scene/paint/Paint;)V", "jc_fx_gc_set", "void", "i64", "i32 1")
	fxInst(gc, "setStroke", "(Ljavafx/scene/paint/Paint;)V", "jc_fx_gc_set", "void", "i64", "i32 2")
	fxInst(gc, "setLineWidth", "(D)V", "jc_fx_gc_set_d", "void", "i64", "i32 3")
	fxInst(gc, "setGlobalAlpha", "(D)V", "jc_fx_gc_set_d", "void", "i64", "i32 4")
	fxInst(gc, "fillRect", "(DDDD)V", "jc_fx_gc_fill_rect", "void", "i64", "i64", "i64", "i64")
	fxInst(gc, "strokeRect", "(DDDD)V", "jc_fx_gc_stroke_rect", "void", "i64", "i64", "i64", "i64")
	fxInst(gc, "clearRect", "(DDDD)V", "jc_fx_gc_clear_rect", "void", "i64", "i64", "i64", "i64")
	fxInst(gc, "fillOval", "(DDDD)V", "jc_fx_gc_fill_oval", "void", "i64", "i64", "i64", "i64")
	fxInst(gc, "strokeOval", "(DDDD)V", "jc_fx_gc_stroke_oval", "void", "i64", "i64", "i64", "i64")
	fxInst(gc, "strokeLine", "(DDDD)V", "jc_fx_gc_stroke_line", "void", "i64", "i64", "i64", "i64")
	fxInst(gc, "fillText", "(Ljava/lang/String;DD)V", "jc_fx_gc_fill_text", "void", "i64", "i64", "i64")
	fxInst(gc, "strokeText", "(Ljava/lang/String;DD)V", "jc_fx_gc_stroke_text", "void", "i64", "i64", "i64")
	fxDrop(gc, "strokePolyline", "([D[D)V")
	fxInst(gc, "beginPath", "()V", "jc_fx_gc_path", "void", "i32 1")
	fxInst(gc, "moveTo", "(DD)V", "jc_fx_gc_path_dd", "void", "i32 2", "i64", "i64")
	fxInst(gc, "lineTo", "(DD)V", "jc_fx_gc_path_dd", "void", "i32 3", "i64", "i64")
	fxInst(gc, "closePath", "()V", "jc_fx_gc_path", "void", "i32 4")
	fxDrop(gc, "fill", "()V")
	fxDrop(gc, "stroke", "()V")
	fxDrop(gc, "save", "()V")
	fxDrop(gc, "restore", "()V")
	fxDrop(gc, "translate", "(DD)V")
	fxDrop(gc, "rotate", "(D)V")
	fxDrop(gc, "scale", "(DD)V")
	fxDrop(gc, "drawImage", "(Ljavafx/scene/image/Image;DD)V")

	// ---------------- Image / ImageView / PixelReader/Writer ----------------
	fxInst("javafx/scene/image/WritableImage", "<init>", "(II)V", "jc_fx_image_init_wh", "void", "i32", "i32")
	fxInst("javafx/scene/image/Image", "<init>", "(Ljava/lang/String;)V", "jc_fx_image_init_url", "void", "i64")
	fxInst("javafx/scene/image/Image", "<init>", "(Ljava/lang/String;Z)V", "jc_fx_image_init_url_bool", "void", "i64", "i32")
	fxInst("javafx/scene/image/Image", "<init>", "(DD)V", "jc_fx_image_init_wh_d", "void", "i64", "i64")
	fxInst("javafx/scene/image/Image", "<init>", "(Ljava/io/InputStream;)V", "jc_fx_image_init_stream", "void", "i64")
	for _, n := range []string{"javafx/scene/image/Image", "javafx/scene/image/WritableImage"} {
		fxInst(n, "getWidth", "()D", "jc_fx_image_get_d", "i64", "i32 1")
		fxInst(n, "getHeight", "()D", "jc_fx_image_get_d", "i64", "i32 2")
		fxInst(n, "isError", "()Z", "jc_fx_image_is_error", "i32")
		fxInst(n, "getPixelReader", "()Ljavafx/scene/image/PixelReader;", "jc_fx_image_pixel_reader", "i64")
	}
	fxInst("javafx/scene/image/WritableImage", "getPixelWriter", "()Ljavafx/scene/image/PixelWriter;", "jc_fx_image_pixel_writer", "i64")
	for _, n := range []string{"javafx/scene/image/PixelReader", "jc/FxPixelReader"} {
		fxInst(n, "getArgb", "(II)I", "jc_fx_pixel_get_argb", "i32", "i32", "i32")
		fxInst(n, "getColor", "(II)Ljavafx/scene/paint/Color;", "jc_fx_pixel_get_color", "i64", "i32", "i32")
	}
	for _, n := range []string{"javafx/scene/image/PixelWriter", "jc/FxPixelWriter"} {
		fxInst(n, "setArgb", "(III)V", "jc_fx_pixel_set_argb", "void", "i32", "i32", "i32")
		fxInst(n, "setColor", "(IILjavafx/scene/paint/Color;)V", "jc_fx_pixel_set_color", "void", "i32", "i32", "i64")
	}
	fxInst("javafx/scene/image/ImageView", "<init>", "(Ljavafx/scene/image/Image;)V", "jc_fx_init_o", "void", "i64")
	fxInst("javafx/scene/image/ImageView", "<init>", "(Ljavafx/scene/image/Image;DD)V", "jc_fx_init_odd", "void", "i64", "i64", "i64")
	fxInstOp2("javafx/scene/image/ImageView", "setImage", "(Ljavafx/scene/image/Image;)V", "jc_fx_node_set_o", "void", fxOpImage, "i64")
	fxInstOp2("javafx/scene/image/ImageView", "getImage", "()Ljavafx/scene/image/Image;", "jc_fx_node_get_o", "i64", fxOpImage)
	fxInstOp2("javafx/scene/image/ImageView", "setFitWidth", "(D)V", "jc_fx_node_set_d", "void", fxOpFitWidth, "i64")
	fxInstOp2("javafx/scene/image/ImageView", "setFitHeight", "(D)V", "jc_fx_node_set_d", "void", fxOpFitHeight, "i64")
	fxInstOp2("javafx/scene/image/ImageView", "setPreserveRatio", "(Z)V", "jc_fx_node_set_b", "void", fxOpPreserveRatio, "i32")
	fxInstOp2("javafx/scene/image/ImageView", "setSmooth", "(Z)V", "jc_fx_node_set_b", "void", fxOpSmooth, "i32")

	// ---------------- Paint / Color / Font ----------------
	fxInst("javafx/scene/paint/Color", "<init>", "(DDD)V", "jc_fx_color_init3", "void", "i64", "i64", "i64")
	fxInst("javafx/scene/paint/Color", "<init>", "(DDDD)V", "jc_fx_color_init4", "void", "i64", "i64", "i64", "i64")
	fxStat("javafx/scene/paint/Color", "rgb", "(III)Ljavafx/scene/paint/Color;", "jc_fx_color_rgb", "i64", "i32", "i32", "i32")
	fxStat("javafx/scene/paint/Color", "rgb", "(IIID)Ljavafx/scene/paint/Color;", "jc_fx_color_rgbd", "i64", "i32", "i32", "i32", "i64")
	fxStat("javafx/scene/paint/Color", "rgba", "(IIII)Ljavafx/scene/paint/Color;", "jc_fx_color_rgba_i", "i64", "i32", "i32", "i32", "i32")
	fxStat("javafx/scene/paint/Color", "rgba", "(IIID)Ljavafx/scene/paint/Color;", "jc_fx_color_rgba_d", "i64", "i32", "i32", "i32", "i64")
	fxStat("javafx/scene/paint/Color", "web", "(Ljava/lang/String;)Ljavafx/scene/paint/Color;", "jc_fx_color_web", "i64", "i64")
	fxStat("javafx/scene/paint/Color", "color", "(DDD)Ljavafx/scene/paint/Color;", "jc_fx_color_color3", "i64", "i64", "i64", "i64")
	fxStat("javafx/scene/paint/Color", "color", "(DDDD)Ljavafx/scene/paint/Color;", "jc_fx_color_color4", "i64", "i64", "i64", "i64", "i64")
	fxStat("javafx/scene/paint/Color", "gray", "(D)Ljavafx/scene/paint/Color;", "jc_fx_color_gray", "i64", "i64")
	fxStat("javafx/scene/paint/Color", "hsb", "(DDD)Ljavafx/scene/paint/Color;", "jc_fx_color_hsb", "i64", "i64", "i64", "i64")
	fxStat("javafx/scene/paint/Color", "valueOf", "(Ljava/lang/String;)Ljavafx/scene/paint/Color;", "jc_fx_color_web", "i64", "i64")
	for _, n := range []string{"javafx/scene/paint/Color", "javafx/scene/paint/Paint"} {
		for _, g := range []struct{ n, which string }{{"getRed", "1"}, {"getGreen", "2"}, {"getBlue", "3"}, {"getOpacity", "4"}, {"getAlpha", "4"}} {
			fxInst(n, g.n, "()D", "jc_fx_color_get_d", "i64", "i32 "+g.which)
		}
		fxInst(n, "equals", "(Ljava/lang/Object;)Z", "jc_fx_color_equals", "i32", "i64")
		fxInst(n, "hashCode", "()I", "jc_fx_color_hash", "i32")
		fxInst(n, "toString", "()Ljava/lang/String;", "jc_fx_color_to_string", "i64")
	}
	fxInst("javafx/scene/paint/Color", "deriveColor", "(DDDD)Ljavafx/scene/paint/Color;", "jc_fx_color_derive", "i64", "i64", "i64", "i64", "i64")
	fxInst("javafx/scene/paint/Color", "brighter", "()Ljavafx/scene/paint/Color;", "jc_fx_color_brighter", "i64")
	fxInst("javafx/scene/paint/Color", "darker", "()Ljavafx/scene/paint/Color;", "jc_fx_color_darker", "i64")
	fxInst("javafx/scene/paint/Color", "interpolate", "(Ljavafx/scene/paint/Color;D)Ljavafx/scene/paint/Color;", "jc_fx_color_interpolate", "i64", "i64", "i64")
	// Gradients minimal
	for _, n := range []string{"javafx/scene/paint/LinearGradient", "javafx/scene/paint/RadialGradient"} {
		fxDrop(n, "<init>", "(DDDD[Ljavafx/scene/paint/Stop;)V")
		fxDrop(n, "<init>", "(DDD[Ljavafx/scene/paint/Stop;)V")
	}
	fxAddClass("javafx/scene/paint/Stop", "java/lang/Object", 16)
	fxInst("javafx/scene/paint/Stop", "<init>", "(DLjavafx/scene/paint/Paint;)V", "jc_fx_init_do", "void", "i64", "i64")
	fxInst("javafx/scene/text/Font", "<init>", "(Ljava/lang/String;D)V", "jc_fx_font_init", "void", "i64", "i64")
	fxInst("javafx/scene/text/Font", "<init>", "(Ljava/lang/String;Ljavafx/scene/text/FontWeight;Ljavafx/scene/text/FontPosture;D)V", "jc_fx_font_init_wp", "void", "i64", "i64", "i64", "i64")
	fxStat("javafx/scene/text/Font", "font", "(Ljava/lang/String;D)Ljavafx/scene/text/Font;", "jc_fx_font_font1", "i64", "i64", "i64")
	fxStat("javafx/scene/text/Font", "font", "(Ljava/lang/String;Ljava/lang/String;D)Ljavafx/scene/text/Font;", "jc_fx_font_font2", "i64", "i64", "i64", "i64")
	fxStat("javafx/scene/text/Font", "font", "(D)Ljavafx/scene/text/Font;", "jc_fx_font_font_size", "i64", "i64")
	fxStat("javafx/scene/text/Font", "getDefault", "()Ljavafx/scene/text/Font;", "jc_fx_font_default", "i64")
	for _, n := range []string{"javafx/scene/text/Font"} {
		fxInst(n, "getFamily", "()Ljava/lang/String;", "jc_fx_font_prop", "i64", "i32 1")
		fxInst(n, "getName", "()Ljava/lang/String;", "jc_fx_font_prop", "i64", "i32 1")
		fxInst(n, "getStyle", "()Ljava/lang/String;", "jc_fx_font_prop", "i64", "i32 2")
		fxInst(n, "getSize", "()D", "jc_fx_font_size", "i64")
		fxInst(n, "toString", "()Ljava/lang/String;", "jc_fx_font_to_string", "i64")
		fxInst(n, "equals", "(Ljava/lang/Object;)Z", "jc_fx_font_equals", "i32", "i64")
	}
	for _, n := range []string{"javafx/scene/text/FontWeight", "javafx/scene/text/FontPosture"} {
		fxAddClass(n, "java/lang/Enum", 24)
	}
	fxAddClass("javafx/scene/paint/Stop", "java/lang/Object", 16)

	// ---------------- Geometry ----------------
	fxInst("javafx/geometry/Insets", "<init>", "()V", "jc_fx_insets_init0", "void")
	fxInst("javafx/geometry/Insets", "<init>", "(D)V", "jc_fx_insets_init1", "void", "i64")
	fxInst("javafx/geometry/Insets", "<init>", "(DDDD)V", "jc_fx_insets_init4", "void", "i64", "i64", "i64", "i64")
	for _, p := range []struct{ n, which string }{{"Top", "1"}, {"Right", "2"}, {"Bottom", "3"}, {"Left", "4"}} {
		fxInst("javafx/geometry/Insets", "get"+p.n, "()D", "jc_fx_insets_get", "i64", "i32 "+p.which)
		fxInst("javafx/geometry/Insets", "set"+p.n, "(D)V", "jc_fx_insets_set", "void", "i64", "i32 "+p.which)
	}
	fxInst("javafx/geometry/Insets", "equals", "(Ljava/lang/Object;)Z", "jc_fx_insets_equals", "i32", "i64")
	fxInst("javafx/geometry/Insets", "hashCode", "()I", "jc_fx_obj_hash", "i32")
	fxInst("javafx/geometry/Insets", "toString", "()Ljava/lang/String;", "jc_fx_insets_to_string", "i64")
	fxInst("javafx/geometry/Point2D", "<init>", "(DD)V", "jc_fx_point_init", "void", "i64", "i64")
	for _, p := range []string{"X", "Y"} {
		fxInst("javafx/geometry/Point2D", "get"+p, "()D", "jc_fx_point_get", "i64", "i32 "+map[string]string{"X": "1", "Y": "2"}[p])
	}
	fxInst("javafx/geometry/Point2D", "distance", "(DD)D", "jc_fx_point_distance", "i64", "i64", "i64")
	fxInst("javafx/geometry/Point2D", "distance", "(Ljavafx/geometry/Point2D;)D", "jc_fx_point_distance_p", "i64", "i64")
	fxInst("javafx/geometry/Point2D", "add", "(DD)Ljavafx/geometry/Point2D;", "jc_fx_point_op", "i64", "i64", "i64")
	fxInst("javafx/geometry/Point2D", "subtract", "(DD)Ljavafx/geometry/Point2D;", "jc_fx_point_sub", "i64", "i64", "i64")
	fxInst("javafx/geometry/Point2D", "toString", "()Ljava/lang/String;", "jc_fx_point_to_string", "i64")
	fxInst("javafx/geometry/Dimension2D", "<init>", "(DD)V", "jc_fx_dim_init", "void", "i64", "i64")
	fxInst("javafx/geometry/Dimension2D", "getWidth", "()D", "jc_fx_dim_get", "i64", "i32 1")
	fxInst("javafx/geometry/Dimension2D", "getHeight", "()D", "jc_fx_dim_get", "i64", "i32 2")
	fxInst("javafx/geometry/Rectangle2D", "<init>", "(DDDD)V", "jc_fx_rect_init", "void", "i64", "i64", "i64", "i64")
	fxInst("javafx/geometry/BoundingBox", "<init>", "(DDDD)V", "jc_fx_rect_init", "void", "i64", "i64", "i64", "i64")
	fxInst("javafx/geometry/BoundingBox", "<init>", "(DD)V", "jc_fx_rect_init_wh", "void", "i64", "i64")
	fxInst("javafx/geometry/BoundingBox", "<init>", "(DDDDDD)V", "jc_fx_rect_init3d", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	for _, n := range []string{"javafx/geometry/Rectangle2D", "javafx/geometry/BoundingBox", "javafx/geometry/Bounds"} {
		for _, p := range []struct{ n, which string }{{"MinX", "1"}, {"MinY", "2"}, {"Width", "3"}, {"Height", "4"}, {"MaxX", "5"}, {"MaxY", "6"}, {"MinZ", "7"}, {"MaxZ", "8"}, {"Depth", "9"}} {
			fxInst(n, "get"+p.n, "()D", "jc_fx_rect_get", "i64", "i32 "+p.which)
		}
		fxInst(n, "isEmpty", "()Z", "jc_fx_rect_empty", "i32")
		fxInst(n, "contains", "(DD)Z", "jc_fx_rect_contains", "i32", "i64", "i64")
		fxInst(n, "contains", "(Ljavafx/geometry/Point2D;)Z", "jc_fx_rect_contains_p", "i32", "i64")
		fxInst(n, "intersects", "(DDDD)Z", "jc_fx_rect_intersects", "i32", "i64", "i64", "i64", "i64")
		fxInst(n, "toString", "()Ljava/lang/String;", "jc_fx_rect_to_string", "i64")
	}

	// ---------------- Scene / Window / Stage / Screen ----------------
	fxInst("javafx/scene/Scene", "<init>", "(Ljavafx/scene/Parent;)V", "jc_fx_scene_init", "void", "i64", "i64 0", "i64 0")
	fxInst("javafx/scene/Scene", "<init>", "(Ljavafx/scene/Parent;DD)V", "jc_fx_scene_init", "void", "i64", "i64", "i64")
	fxInst("javafx/scene/Scene", "<init>", "(Ljavafx/scene/Parent;Ljavafx/scene/paint/Paint;)V", "jc_fx_scene_init_fill", "void", "i64", "i64")
	fxInst("javafx/scene/Scene", "<init>", "(Ljavafx/scene/Parent;DDLjavafx/scene/paint/Paint;)V", "jc_fx_scene_init4", "void", "i64", "i64", "i64", "i64")
	fxInst("javafx/scene/Scene", "<init>", "(Ljavafx/scene/Parent;DDZ)V", "jc_fx_scene_init_bool", "void", "i64", "i64", "i64", "i32")
	fxInstOp2("javafx/scene/Scene", "setRoot", "(Ljavafx/scene/Parent;)V", "jc_fx_scene_set_o", "void", 1, "i64")
	fxInstOp2("javafx/scene/Scene", "getRoot", "()Ljavafx/scene/Parent;", "jc_fx_scene_get_o", "i64", 1)
	fxInstOp2("javafx/scene/Scene", "setFill", "(Ljavafx/scene/paint/Paint;)V", "jc_fx_scene_set_o", "void", 2, "i64")
	fxInstOp2("javafx/scene/Scene", "getFill", "()Ljavafx/scene/paint/Paint;", "jc_fx_scene_get_o", "i64", 2)
	fxInstOp2("javafx/scene/Scene", "getWidth", "()D", "jc_fx_scene_get_d", "i64", 1)
	fxInstOp2("javafx/scene/Scene", "getHeight", "()D", "jc_fx_scene_get_d", "i64", 2)
	fxInst("javafx/scene/Scene", "getStylesheets", "()Ljavafx/collections/ObservableList;", "jc_fx_scene_get_o", "i64", "i32 3")
	fxInst("javafx/scene/Scene", "getWindow", "()Ljavafx/stage/Window;", "jc_fx_scene_get_o", "i64", "i32 4")
	fxInst("javafx/scene/Scene", "getFocusOwner", "()Ljavafx/scene/Node;", "jc_fx_scene_focus_owner", "i64")
	fxInst("javafx/scene/Scene", "getRoot", "()Ljavafx/scene/Parent;", "jc_fx_scene_get_o", "i64", "i32 1")
	fxInst("javafx/scene/Scene", "lookup", "(Ljava/lang/String;)Ljavafx/scene/Node;", "jc_fx_scene_lookup", "i64", "i64")
	fxInst("javafx/scene/Scene", "setCursor", "(Ljavafx/scene/Cursor;)V", "jc_fx_scene_set_o", "void", "i32 5", "i64")
	fxInst("javafx/scene/Scene", "snapshot", "(Ljavafx/scene/image/WritableImage;)Ljavafx/scene/image/WritableImage;", "jc_fx_scene_snapshot", "i64", "i64")
	fxInst("javafx/scene/Scene", "setOnKeyPressed", "(Ljavafx/event/EventHandler;)V", "jc_fx_scene_set_o", "void", "i32 6", "i64")
	fxInst("javafx/scene/Scene", "setOnMouseClicked", "(Ljavafx/event/EventHandler;)V", "jc_fx_scene_set_o", "void", "i32 7", "i64")
	fxInst("javafx/stage/Window", "setScene", "(Ljavafx/scene/Scene;)V", "jc_fx_stage_set_o", "void", "i32 1", "i64")
	fxInst("javafx/stage/Window", "getScene", "()Ljavafx/scene/Scene;", "jc_fx_stage_get_o", "i64", "i32 1")
	fxInst("javafx/stage/Window", "show", "()V", "jc_fx_stage_show", "void")
	fxInst("javafx/stage/Window", "hide", "()V", "jc_fx_stage_hide", "void")
	fxInst("javafx/stage/Window", "close", "()V", "jc_fx_stage_hide", "void")
	fxInst("javafx/stage/Window", "setX", "(D)V", "jc_fx_stage_set_d", "void", "i32 1", "i64")
	fxInst("javafx/stage/Window", "setY", "(D)V", "jc_fx_stage_set_d", "void", "i32 2", "i64")
	fxInst("javafx/stage/Window", "getX", "()D", "jc_fx_stage_get_d", "i64", "i32 1")
	fxInst("javafx/stage/Window", "getY", "()D", "jc_fx_stage_get_d", "i64", "i32 2")
	fxInst("javafx/stage/Window", "setWidth", "(D)V", "jc_fx_stage_set_d", "void", "i32 3", "i64")
	fxInst("javafx/stage/Window", "setHeight", "(D)V", "jc_fx_stage_set_d", "void", "i32 4", "i64")
	fxInst("javafx/stage/Window", "getWidth", "()D", "jc_fx_stage_get_d", "i64", "i32 3")
	fxInst("javafx/stage/Window", "getHeight", "()D", "jc_fx_stage_get_d", "i64", "i32 4")
	fxInst("javafx/stage/Window", "isShowing", "()Z", "jc_fx_stage_get_b", "i32", "i32 1")
	fxInst("javafx/stage/Window", "setOnShown", "(Ljavafx/event/EventHandler;)V", "jc_fx_stage_set_o", "void", "i32 10", "i64")
	fxInst("javafx/stage/Window", "setOnHidden", "(Ljavafx/event/EventHandler;)V", "jc_fx_stage_set_o", "void", "i32 11", "i64")
	fxInst("javafx/stage/Window", "setOnCloseRequest", "(Ljavafx/event/EventHandler;)V", "jc_fx_stage_set_o", "void", "i32 12", "i64")
	fxInst("javafx/stage/Window", "getOnCloseRequest", "()Ljavafx/event/EventHandler;", "jc_fx_stage_get_o", "i64", "i32 12")
	for _, n := range []string{"javafx/stage/Window", "javafx/stage/Stage"} {
		fxInstOp2(n, "setResizable", "(Z)V", "jc_fx_stage_set_b", "void", 20, "i32")
		fxInstOp2(n, "isResizable", "()Z", "jc_fx_stage_get_b", "i32", 20)
		fxInst(n, "sizeToScene", "()V", "jc_fx_stage_size_to_scene", "void")
		fxInst(n, "centerOnScreen", "()V", "jc_fx_stage_center", "void")
		fxDrop(n, "requestFocus", "()V")
		fxDrop(n, "toFront", "()V")
	}
	fxInst("javafx/stage/Stage", "<init>", "()V", "jc_fx_stage_init", "void")
	fxInst("javafx/stage/Stage", "<init>", "(Ljavafx/stage/StageStyle;)V", "jc_fx_stage_init_style", "void", "i64")
	fxInst("javafx/stage/Stage", "setTitle", "(Ljava/lang/String;)V", "jc_fx_stage_set_o", "void", "i32 2", "i64")
	fxInst("javafx/stage/Stage", "getTitle", "()Ljava/lang/String;", "jc_fx_stage_get_o", "i64", "i32 2")
	fxInst("javafx/stage/Stage", "setScene", "(Ljavafx/scene/Scene;)V", "jc_fx_stage_set_o", "void", "i32 1", "i64")
	fxInst("javafx/stage/Stage", "getScene", "()Ljavafx/scene/Scene;", "jc_fx_stage_get_o", "i64", "i32 1")
	fxInst("javafx/stage/Stage", "showAndWait", "()V", "jc_fx_stage_show_and_wait", "void")
	fxInst("javafx/stage/Stage", "close", "()V", "jc_fx_stage_hide", "void")
	fxInst("javafx/stage/Stage", "setFullScreen", "(Z)V", "jc_fx_stage_set_b", "void", "i32 21", "i32")
	fxInst("javafx/stage/Stage", "isFullScreen", "()Z", "jc_fx_stage_get_b", "i32", "i32 21")
	fxInst("javafx/stage/Stage", "setMaximized", "(Z)V", "jc_fx_stage_set_b", "void", "i32 22", "i32")
	fxInst("javafx/stage/Stage", "setIconified", "(Z)V", "jc_fx_stage_set_b", "void", "i32 23", "i32")
	fxInst("javafx/stage/Stage", "setAlwaysOnTop", "(Z)V", "jc_fx_stage_set_b", "void", "i32 24", "i32")
	fxInst("javafx/stage/Stage", "initOwner", "(Ljavafx/stage/Window;)V", "jc_fx_stage_set_o", "void", "i32 13", "i64")
	fxInst("javafx/stage/Stage", "initModality", "(Ljavafx/stage/Modality;)V", "jc_fx_stage_set_o", "void", "i32 14", "i64")
	fxInst("javafx/stage/Stage", "initStyle", "(Ljavafx/stage/StageStyle;)V", "jc_fx_stage_set_o", "void", "i32 15", "i64")
	fxInst("javafx/stage/Stage", "getStyle", "()Ljavafx/stage/StageStyle;", "jc_fx_stage_get_o", "i64", "i32 15")
	fxInst("javafx/stage/Stage", "getModality", "()Ljavafx/stage/Modality;", "jc_fx_stage_get_o", "i64", "i32 14")
	fxInst("javafx/stage/Stage", "getOwner", "()Ljavafx/stage/Window;", "jc_fx_stage_get_o", "i64", "i32 13")
	fxInst("javafx/stage/Stage", "setMinWidth", "(D)V", "jc_fx_stage_set_d", "void", "i32 25", "i64")
	fxInst("javafx/stage/Stage", "setMinHeight", "(D)V", "jc_fx_stage_set_d", "void", "i32 26", "i64")
	fxInst("javafx/stage/Stage", "setMaxWidth", "(D)V", "jc_fx_stage_set_d", "void", "i32 27", "i64")
	fxInst("javafx/stage/Stage", "setMaxHeight", "(D)V", "jc_fx_stage_set_d", "void", "i32 28", "i64")
	fxStat("javafx/stage/Screen", "getPrimary", "()Ljavafx/stage/Screen;", "jc_fx_screen_primary", "i64")
	fxStat("javafx/stage/Screen", "getScreens", "()Ljava/util/List;", "jc_fx_screen_all", "i64")
	fxInst("javafx/stage/Screen", "getBounds", "()Ljavafx/geometry/Rectangle2D;", "jc_fx_screen_bounds", "i64", "i32 1")
	fxInst("javafx/stage/Screen", "getVisualBounds", "()Ljavafx/geometry/Rectangle2D;", "jc_fx_screen_bounds", "i64", "i32 2")
	fxInst("javafx/stage/Screen", "getOutputScaleX", "()D", "jc_fx_screen_scale", "i64")
	fxInst("javafx/stage/Screen", "getOutputScaleY", "()D", "jc_fx_screen_scale", "i64")
	fxInst("javafx/stage/Screen", "getDpi", "()D", "jc_fx_screen_dpi", "i64")
	for _, n := range []string{"javafx/stage/Window", "javafx/stage/Stage"} {
		fxInstOp2(n, "setWidth", "(D)V", "jc_fx_stage_set_d", "void", 3, "i64")
		fxInstOp2(n, "setHeight", "(D)V", "jc_fx_stage_set_d", "void", 4, "i64")
	}

	// ---------------- Application / Platform ----------------
	fxAddClass("javafx/application/Application", "java/lang/Object", 16)
	fxInst("javafx/application/Application", "<init>", "()V", "jc_fx_app_init", "void")
	fxStat("javafx/application/Application", "launch", "([Ljava/lang/String;)V", "jc_fxlaunch", "void", "i64")
	intrinsics[intKey("javafx/application/Application", "launch", "([Ljava/lang/String;)V")].CallerArg = true
	addExtraRuntimeDecl("jc_fxlaunch", "void", "i64", "ptr")
	fxStat("javafx/application/Application", "launch", "(Ljava/lang/Class;[Ljava/lang/String;)V", "jc_fx_launch_class", "void", "i64", "i64")
	fxStat("javafx/application/Platform", "runLater", "(Ljava/lang/Runnable;)V", "jc_fx_platform_run_later", "void", "i64")
	fxStat("javafx/application/Platform", "exit", "()V", "jc_fx_platform_exit", "void")
	fxStat("javafx/application/Platform", "isFxApplicationThread", "()Z", "jc_fx_platform_is_fx", "i32")
	fxStat("javafx/application/Platform", "setImplicitExit", "(Z)V", "jc_fx_noop_i_stat", "void", "i32")
	fxStat("javafx/application/Platform", "requestNextPulse", "()V", "jc_fx_noop0", "void")
	fxStat("javafx/application/Platform", "startup", "(Ljava/lang/Runnable;)V", "jc_fx_platform_run_later", "void", "i64")

	// ---------------- Events ----------------
	fxInst("javafx/event/EventType", "<init>", "(Ljava/lang/String;)V", "jc_fx_event_type_init", "void", "i64")
	fxInst("javafx/event/EventType", "<init>", "()V", "jc_fx_event_type_init0", "void")
	fxInst("javafx/event/EventType", "getName", "()Ljava/lang/String;", "jc_fx_event_type_name", "i64")
	fxInst("javafx/event/EventType", "toString", "()Ljava/lang/String;", "jc_fx_event_type_name", "i64")
	fxInst("javafx/event/Event", "<init>", "(Ljavafx/event/EventType;)V", "jc_fx_event_init", "void", "i64")
	fxInst("javafx/event/Event", "<init>", "(Ljava/lang/Object;Ljava/lang/Object;Ljavafx/event/EventType;)V", "jc_fx_event_init3", "void", "i64", "i64", "i64")
	fxInst("javafx/event/ActionEvent", "<init>", "()V", "jc_fx_event_init0", "void")
	fxInst("javafx/event/ActionEvent", "<init>", "(Ljava/lang/Object;Ljavafx/event/EventTarget;)V", "jc_fx_event_init2", "void", "i64", "i64")
	for _, n := range []string{"javafx/event/Event", "javafx/event/ActionEvent", "javafx/scene/input/InputEvent", "javafx/scene/input/MouseEvent", "javafx/scene/input/KeyEvent", "javafx/scene/input/ScrollEvent", "javafx/stage/WindowEvent"} {
		if _, ok := builtinDefs[n]; !ok {
			fxAddClass(n, "javafx/event/Event", 24)
		}
		fxInstOp2(n, "getSource", "()Ljava/lang/Object;", "jc_fx_event_get_o", "i64", fxOpSource)
		fxInstOp2(n, "getTarget", "()Ljavafx/event/EventTarget;", "jc_fx_event_get_o", "i64", fxOpTarget)
		fxInstOp2(n, "getEventType", "()Ljavafx/event/EventType;", "jc_fx_event_get_o", "i64", fxOpEventType)
		fxInst(n, "consume", "()V", "jc_fx_event_set_b", "void", "i32 1", "i32 1")
		fxInstOp2(n, "isConsumed", "()Z", "jc_fx_event_get_b", "i32", 1)
		fxInst(n, "copyFor", "(Ljava/lang/Object;Ljavafx/event/EventTarget;)Ljavafx/event/Event;", "jc_fx_event_copy", "i64", "i64", "i64")
		fxInst(n, "toString", "()Ljava/lang/String;", "jc_fx_event_to_string", "i64")
	}
	fxInstOp2("javafx/event/ActionEvent", "getTarget", "()Ljavafx/event/EventTarget;", "jc_fx_event_get_o", "i64", fxOpTarget)
	fxInst("javafx/event/ActionEvent", "getTarget", "()Ljavafx/event/EventTarget;", "jc_fx_event_get_o", "i64", "i32 "+fmt.Sprint(fxOpTarget))
	fxInst("javafx/scene/input/MouseEvent", "getX", "()D", "jc_fx_event_get_d", "i64", "i32 1")
	fxInst("javafx/scene/input/MouseEvent", "getY", "()D", "jc_fx_event_get_d", "i64", "i32 2")
	fxInst("javafx/scene/input/MouseEvent", "getSceneX", "()D", "jc_fx_event_get_d", "i64", "i32 1")
	fxInst("javafx/scene/input/MouseEvent", "getSceneY", "()D", "jc_fx_event_get_d", "i64", "i32 2")
	fxInst("javafx/scene/input/MouseEvent", "getClickCount", "()I", "jc_fx_event_get_i", "i32", "i32 1")
	fxInst("javafx/scene/input/MouseEvent", "getButton", "()Ljavafx/scene/input/MouseButton;", "jc_fx_event_get_o", "i64", "i32 3")
	fxInst("javafx/scene/input/MouseEvent", "isPrimaryButtonDown", "()Z", "jc_fx_event_get_b", "i32", "i32 2")
	fxInst("javafx/scene/input/KeyEvent", "getCode", "()Ljavafx/scene/input/KeyCode;", "jc_fx_event_get_o", "i64", "i32 4")
	fxInst("javafx/scene/input/KeyEvent", "getText", "()Ljava/lang/String;", "jc_fx_event_get_o", "i64", "i32 5")
	fxInst("javafx/scene/input/KeyEvent", "getCharacter", "()Ljava/lang/String;", "jc_fx_event_get_o", "i64", "i32 5")
	fxInst("javafx/scene/input/KeyEvent", "isShiftDown", "()Z", "jc_fx_event_get_b", "i32", "i32 3")
	fxInst("javafx/scene/input/KeyEvent", "isControlDown", "()Z", "jc_fx_event_get_b", "i32", "i32 4")
	fxInst("javafx/scene/input/KeyEvent", "isAltDown", "()Z", "jc_fx_event_get_b", "i32", "i32 5")
	fxStat("javafx/event/Event", "fireEvent", "(Ljavafx/event/EventTarget;Ljavafx/event/Event;)V", "jc_fx_event_fire_static", "void", "i64", "i64")

	// ---------------- FXCollections / Bindings ----------------
	fxStat("javafx/collections/FXCollections", "observableArrayList", "()Ljavafx/collections/ObservableList;", "jc_fx_list_new", "i64")
	fxStat("javafx/collections/FXCollections", "observableArrayList", "([Ljava/lang/Object;)Ljavafx/collections/ObservableList;", "jc_fx_list_new_arr", "i64", "i64")
	fxStat("javafx/collections/FXCollections", "observableArrayList", "(Ljava/util/Collection;)Ljavafx/collections/ObservableList;", "jc_fx_list_new_coll", "i64", "i64")
	fxStat("javafx/collections/FXCollections", "observableHashMap", "()Ljavafx/collections/ObservableMap;", "jc_fx_map_new", "i64")
	fxStat("javafx/collections/FXCollections", "observableHashSet", "()Ljavafx/collections/ObservableSet;", "jc_fx_set_new", "i64")
	fxStat("javafx/collections/FXCollections", "observableHashSet", "([Ljava/lang/Object;)Ljavafx/collections/ObservableSet;", "jc_fx_set_new_arr", "i64", "i64")
	fxStat("javafx/collections/FXCollections", "singletonList", "(Ljava/lang/Object;)Ljavafx/collections/ObservableList;", "jc_fx_list_singleton", "i64", "i64")
	fxStat("javafx/collections/FXCollections", "emptyObservableList", "()Ljavafx/collections/ObservableList;", "jc_fx_list_new", "i64")
	fxStat("javafx/collections/FXCollections", "unmodifiableObservableList", "(Ljavafx/collections/ObservableList;)Ljavafx/collections/ObservableList;", "jc_fx_list_unmodifiable", "i64", "i64")
	for _, n := range []string{"javafx/collections/ObservableList", "javafx/collections/ObservableMap", "javafx/collections/ObservableSet"} {
		// ObservableList itself already has methods; list wrapper inherited ArrayList.
		_ = n
	}
	fxInst("javafx/collections/ObservableList", "add", "(Ljava/lang/Object;)Z", "jc_fx_list_add_dispatch", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "add", "(ILjava/lang/Object;)V", "jc_fx_list_add_at_dispatch", "void", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "addAll", "(Ljava/util/Collection;)Z", "jc_fx_list_addall_dispatch", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "addAll", "([Ljava/lang/Object;)Z", "jc_fx_list_addall_arr_dispatch", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "get", "(I)Ljava/lang/Object;", "jc_fx_list_get_dispatch", "i64", "i32")
	fxInst("javafx/collections/ObservableList", "set", "(ILjava/lang/Object;)Ljava/lang/Object;", "jc_fx_list_set_dispatch", "i64", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "remove", "(I)Ljava/lang/Object;", "jc_fx_list_remove_at_dispatch", "i64", "i32")
	fxInst("javafx/collections/ObservableList", "remove", "(Ljava/lang/Object;)Z", "jc_fx_list_remove_obj_dispatch", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "size", "()I", "jc_fx_list_size_dispatch", "i32")
	fxInst("javafx/collections/ObservableList", "isEmpty", "()Z", "jc_fx_list_isempty_dispatch", "i32")
	fxInst("javafx/collections/ObservableList", "clear", "()V", "jc_fx_list_clear_dispatch", "void")
	fxInst("javafx/collections/ObservableList", "contains", "(Ljava/lang/Object;)Z", "jc_fx_list_contains_dispatch", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "indexOf", "(Ljava/lang/Object;)I", "jc_fx_list_indexof_dispatch", "i32", "i64")
	fxInst("javafx/collections/ObservableList", "iterator", "()Ljava/util/Iterator;", "jc_fx_list_iterator_dispatch", "i64")
	fxInst("javafx/collections/ObservableList", "toArray", "()[Ljava/lang/Object;", "jc_fx_list_toarray_dispatch", "i64")
	fxDrop("javafx/collections/ObservableList", "addListener", "(Ljavafx/collections/ListChangeListener;)V", "i64")
	fxDrop("javafx/collections/ObservableList", "removeListener", "(Ljavafx/collections/ListChangeListener;)V", "i64")
	// Map wrapper dispatch for interface variable calls.
	for _, m := range [][3]string{
		{"put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;", "jc_fx_map_put_dispatch"},
		{"get", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_fx_map_get_dispatch"},
		{"remove", "(Ljava/lang/Object;)Ljava/lang/Object;", "jc_fx_map_remove_dispatch"},
		{"containsKey", "(Ljava/lang/Object;)Z", "jc_fx_map_contains_dispatch"},
		{"size", "()I", "jc_fx_map_size_dispatch"},
		{"isEmpty", "()Z", "jc_fx_map_isempty_dispatch"},
		{"clear", "()V", "jc_fx_map_clear_dispatch"},
		{"keySet", "()Ljava/util/Set;", "jc_fx_map_keyset_dispatch"},
	} {
		var params []any
		if m[0] == "put" || m[0] == "get" || m[0] == "remove" || m[0] == "containsKey" {
			params = append(params, "i64")
		}
		if m[0] == "put" {
			params = append(params, "i64")
		}
		ret := "i64"
		if m[0] == "containsKey" || m[0] == "isEmpty" {
			ret = "i32"
		}
		if m[0] == "size" {
			ret = "i32"
		}
		if m[0] == "clear" {
			ret = "void"
		}
		fxInst("javafx/collections/ObservableMap", m[0], m[1], m[2], ret, params...)
	}
	for _, m := range [][3]string{
		{"add", "(Ljava/lang/Object;)Z", "jc_fx_set_add_dispatch"},
		{"remove", "(Ljava/lang/Object;)Z", "jc_fx_set_remove_dispatch"},
		{"contains", "(Ljava/lang/Object;)Z", "jc_fx_set_contains_dispatch"},
		{"size", "()I", "jc_fx_set_size_dispatch"},
		{"isEmpty", "()Z", "jc_fx_set_isempty_dispatch"},
		{"clear", "()V", "jc_fx_set_clear_dispatch"},
		{"iterator", "()Ljava/util/Iterator;", "jc_fx_set_iterator_dispatch"},
	} {
		var params []any
		if m[0] == "add" || m[0] == "remove" || m[0] == "contains" {
			params = append(params, "i64")
		}
		ret := "i64"
		if m[0] == "add" || m[0] == "remove" || m[0] == "contains" || m[0] == "size" || m[0] == "isEmpty" {
			ret = "i32"
		}
		if m[0] == "clear" {
			ret = "void"
		}
		fxInst("javafx/collections/ObservableSet", m[0], m[1], m[2], ret, params...)
	}
	fxStat("javafx/beans/binding/Bindings", "concat", "([Ljava/lang/Object;)Ljavafx/beans/binding/StringExpression;", "jc_fx_bindings_concat", "i64", "i64")
	fxStat("javafx/beans/binding/Bindings", "concat", "([Ljava/lang/Object;)Ljavafx/beans/property/StringProperty;", "jc_fx_bindings_concat", "i64", "i64")
	fxInst("javafx/beans/binding/StringExpression", "getValue", "()Ljava/lang/String;", "jc_fx_prop_get_o", "i64")
	fxInst("javafx/beans/binding/StringExpression", "asString", "()Ljavafx/beans/property/StringProperty;", "jc_fx_noop_i64", "i64")

	// ---------------- Animation minimal ----------------
	fxStat("javafx/animation/Duration", "millis", "(D)Ljavafx/animation/Duration;", "jc_fx_duration_new", "i64", "i64")
	fxStat("javafx/animation/Duration", "seconds", "(D)Ljavafx/animation/Duration;", "jc_fx_duration_seconds", "i64", "i64")
	fxStat("javafx/animation/Duration", "minutes", "(D)Ljavafx/animation/Duration;", "jc_fx_duration_minutes", "i64", "i64")
	fxDrop("javafx/animation/KeyValue", "<init>", "(Ljavafx/beans/value/WritableValue;Ljava/lang/Object;)V")
	fxDrop("javafx/animation/KeyValue", "<init>", "(Ljavafx/beans/value/WritableValue;Ljava/lang/Object;Ljavafx/animation/Interpolator;)V")
	fxDrop("javafx/animation/KeyFrame", "<init>", "(Ljavafx/util/Duration;)V")
	fxDrop("javafx/animation/KeyFrame", "<init>", "(Ljavafx/animation/Duration;[Ljavafx/animation/KeyValue;)V")
	fxDrop("javafx/animation/KeyFrame", "<init>", "(Ljavafx/animation/Duration;Ljavafx/event/EventHandler;[Ljavafx/animation/KeyValue;)V")
	fxDrop("javafx/animation/KeyFrame", "<init>", "(Ljavafx/animation/Duration;Ljavafx/event/EventHandler;[Ljavafx/scene/Node;)V")
	fxInst("javafx/animation/Timeline", "<init>", "()V", "jc_fx_init0", "void")
	fxInst("javafx/animation/Timeline", "<init>", "([Ljavafx/animation/KeyFrame;)V", "jc_fx_init_nodes", "void", "i64")
	fxDrop("javafx/animation/Animation", "play", "()V")
	fxDrop("javafx/animation/Animation", "playFromStart", "()V")
	fxDrop("javafx/animation/Animation", "stop", "()V")
	fxDrop("javafx/animation/Animation", "pause", "()V")
	fxDrop("javafx/animation/Animation", "setCycleCount", "(I)V")
	fxInst("javafx/animation/Animation", "setOnFinished", "(Ljavafx/event/EventHandler;)V", "jc_fx_node_set_o", "void", "i32 "+fmt.Sprint(fxOpOnFinished), "i64")
	fxInst("javafx/animation/Animation", "getStatus", "()Ljavafx/animation/Animation$Status;", "jc_fx_noop_i64", "i64")
	fxAddClass("javafx/animation/Animation$Status", "java/lang/Enum", 24)
	fxAddClass("javafx/animation/Interpolator", "java/lang/Object", 8)
	fxInst("javafx/animation/Timeline", "getKeyFrames", "()Ljavafx/collections/ObservableList;", "jc_fx_node_get_o", "i64", "i32 173")

	// ---------------- ToggleGroup / utility methods ----------------
	// Toggle group stored as node-like state with items list.
	fxInst("javafx/scene/control/ToggleGroup", "getProperties", "()Ljava/util/Map;", "jc_fx_node_get_o", "i64", "i32 "+fmt.Sprint(163))
	fxAddIface("javafx/scene/control/Toggle", nil, [2]string{"isSelected", "()Z"}, [2]string{"setSelected", "(Z)V"})
	builtinIfaces["javafx/scene/control/CheckBox"] = []string{"javafx/scene/control/Toggle"}
	builtinIfaces["javafx/scene/control/ToggleButton"] = []string{"javafx/scene/control/Toggle"}
	builtinIfaces["javafx/scene/control/RadioButton"] = []string{"javafx/scene/control/Toggle"}
	fxInst("javafx/scene/control/CheckBox", "isSelected", "()Z", "jc_fx_node_get_b", "i32", "i32 "+fmt.Sprint(fxOpSelected))
	fxInst("javafx/scene/control/ToggleButton", "isSelected", "()Z", "jc_fx_node_get_b", "i32", "i32 "+fmt.Sprint(fxOpSelected))
	fxInst("javafx/scene/control/RadioButton", "isSelected", "()Z", "jc_fx_node_get_b", "i32", "i32 "+fmt.Sprint(fxOpSelected))
	// Static constants and colors.
	fxInitStaticConstants()
	// Small no-op helpers C side declarations.
	addExtraRuntimeDecl("jc_fx_static_obj", "i64", "i32")
	addExtraRuntimeDecl("jc_fx_static_str", "i64", "i32")
}

func containsStr(s, sub string) bool {
	for i := 0; i+len(sub) <= len(s); i++ {
		if s[i:i+len(sub)] == sub {
			return true
		}
	}
	return false
}

func fxNodeOp(name string) int {
	switch name {
	case "fxOpVisible":
		return fxOpVisible
	case "fxOpOpacity":
		return fxOpOpacity
	case "fxOpLayoutX":
		return fxOpLayoutX
	case "fxOpLayoutY":
		return fxOpLayoutY
	case "fxOpTranslateX":
		return fxOpTranslateX
	case "fxOpTranslateY":
		return fxOpTranslateY
	case "fxOpTranslateZ":
		return fxOpTranslateZ
	case "fxOpScaleX":
		return fxOpScaleX
	case "fxOpScaleY":
		return fxOpScaleY
	case "fxOpRotate":
		return fxOpRotate
	case "fxOpPrefWidth":
		return fxOpPrefWidth
	case "fxOpPrefHeight":
		return fxOpPrefHeight
	case "fxOpMinWidth":
		return fxOpMinWidth
	case "fxOpMinHeight":
		return fxOpMinHeight
	case "fxOpMaxWidth":
		return fxOpMaxWidth
	case "fxOpMaxHeight":
		return fxOpMaxHeight
	case "fxOpX":
		return fxOpX
	case "fxOpY":
		return fxOpY
	case "fxOpWidth":
		return fxOpWidth
	case "fxOpHeight":
		return fxOpHeight
	case "fxOpRadius":
		return fxOpRadius
	case "fxOpRx":
		return fxOpRx
	case "fxOpRy":
		return fxOpRy
	case "fxOpStartX":
		return fxOpStartX
	case "fxOpStartY":
		return fxOpStartY
	case "fxOpEndX":
		return fxOpEndX
	case "fxOpEndY":
		return fxOpEndY
	case "fxOpCenterX":
		return fxOpCenterX
	case "fxOpCenterY":
		return fxOpCenterY
	case "fxOpArcWidth":
		return fxOpArcWidth
	case "fxOpArcHeight":
		return fxOpArcHeight
	case "fxOpSpacing":
		return fxOpSpacing
	case "fxOpHgap":
		return fxOpHgap
	case "fxOpVgap":
		return fxOpVgap
	}
	return 0
}

func fxPropOp(name string) int {
	switch name {
	case "fxPropText":
		return fxPropText
	case "fxPropValue":
		return fxPropValue
	case "fxPropSelected":
		return fxPropSelected
	case "fxPropProgress":
		return fxPropProgress
	case "fxPropOpacity":
		return fxPropOpacity
	case "fxPropVisible":
		return fxPropVisible
	case "fxPropDisable":
		return fxPropDisable
	case "fxPropWidth":
		return fxPropWidth
	case "fxPropHeight":
		return fxPropHeight
	case "fxPropX":
		return fxPropX
	case "fxPropY":
		return fxPropY
	case "fxPropPrefWidth":
		return fxPropPrefWidth
	case "fxPropPrefHeight":
		return fxPropPrefHeight
	}
	return 0
}

func fxInitStaticConstants() {
	idx := 0
	colors := []string{
		"BLACK", "WHITE", "RED", "GREEN", "BLUE", "YELLOW", "CYAN", "MAGENTA",
		"GRAY", "DARKGRAY", "LIGHTGRAY", "ORANGE", "PINK", "TRANSPARENT", "PURPLE", "BROWN", "GOLD",
	}
	for _, n := range colors {
		staticKinds["javafx/scene/paint/Color."+n] = fmt.Sprintf("fxobj_%d", idx)
		idx++
	}
	enums := map[string][]string{
		"javafx/geometry/Pos":                           {"TOP_LEFT", "TOP_CENTER", "TOP_RIGHT", "CENTER_LEFT", "CENTER", "CENTER_RIGHT", "BOTTOM_LEFT", "BOTTOM_CENTER", "BOTTOM_RIGHT", "BASELINE_LEFT", "BASELINE_CENTER", "BASELINE_RIGHT"},
		"javafx/geometry/HPos":                          {"LEFT", "CENTER", "RIGHT"},
		"javafx/geometry/VPos":                          {"TOP", "CENTER", "BASELINE", "BOTTOM"},
		"javafx/geometry/Orientation":                   {"HORIZONTAL", "VERTICAL"},
		"javafx/geometry/Side":                          {"TOP", "RIGHT", "BOTTOM", "LEFT"},
		"javafx/scene/layout/Priority":                  {"ALWAYS", "SOMETIMES", "NEVER"},
		"javafx/stage/StageStyle":                       {"DECORATED", "UNDECORATED", "TRANSPARENT", "UTILITY", "UNIFIED"},
		"javafx/stage/Modality":                         {"NONE", "WINDOW_MODAL", "APPLICATION_MODAL"},
		"javafx/scene/text/TextAlignment":               {"LEFT", "CENTER", "RIGHT", "JUSTIFY"},
		"javafx/scene/control/OverrunStyle":             {"ELLIPSIS", "WORD_ELLIPSIS", "CENTER_ELLIPSIS", "LEADING_ELLIPSIS", "CENTER_WORD_ELLIPSIS", "CLIP"},
		"javafx/scene/control/ContentDisplay":           {"TOP", "CENTER", "BOTTOM", "LEFT", "RIGHT", "GRAPHIC_ONLY", "TEXT_ONLY"},
		"javafx/scene/control/SelectionMode":            {"SINGLE", "MULTIPLE"},
		"javafx/scene/input/MouseButton":                {"NONE", "PRIMARY", "MIDDLE", "SECONDARY"},
		"javafx/scene/control/TabPane$TabClosingPolicy": {"UNAVAILABLE", "SELECTED_TAB", "ALL_TABS"},
		"javafx/scene/input/TransferMode":               {"COPY", "MOVE", "LINK", "COPY_OR_MOVE"},
		"javafx/scene/text/FontWeight":                  {"THIN", "EXTRA_LIGHT", "LIGHT", "NORMAL", "MEDIUM", "SEMI_BOLD", "BOLD", "EXTRA_BOLD", "BLACK"},
		"javafx/scene/text/FontPosture":                 {"REGULAR", "ITALIC"},
		"javafx/animation/Animation$Status":             {"STOPPED", "PAUSED", "RUNNING"},
		"javafx/scene/control/Alert$AlertType":          {"NONE", "INFORMATION", "WARNING", "CONFIRMATION", "ERROR"},
	}
	classes := make([]string, 0, len(enums))
	for cls := range enums {
		classes = append(classes, cls)
	}
	sort.Strings(classes)
	for _, cls := range classes {
		for _, n := range enums[cls] {
			staticKinds[cls+"."+n] = fmt.Sprintf("fxobj_%d", idx)
			idx++
		}
	}
	keys := []string{"ENTER", "ESCAPE", "SPACE", "TAB", "BACK_SPACE", "DELETE", "LEFT", "RIGHT", "UP", "DOWN",
		"HOME", "END", "PAGE_UP", "PAGE_DOWN", "SHIFT", "CONTROL", "ALT", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "DIGIT0", "DIGIT1", "DIGIT2", "DIGIT3", "DIGIT4", "DIGIT5", "DIGIT6", "DIGIT7", "DIGIT8", "DIGIT9"}
	for _, n := range keys {
		staticKinds["javafx/scene/input/KeyCode."+n] = fmt.Sprintf("fxobj_%d", idx)
		idx++
	}
	evTypes := map[string][]string{
		"javafx/event/ActionEvent":      {"ACTION"},
		"javafx/scene/input/MouseEvent": {"MOUSE_CLICKED", "MOUSE_PRESSED", "MOUSE_RELEASED", "MOUSE_ENTERED", "MOUSE_EXITED", "MOUSE_MOVED", "MOUSE_DRAGGED"},
		"javafx/scene/input/KeyEvent":   {"KEY_PRESSED", "KEY_RELEASED", "KEY_TYPED"},
		"javafx/stage/WindowEvent":      {"WINDOW_SHOWING", "WINDOW_SHOWN", "WINDOW_HIDING", "WINDOW_HIDDEN", "WINDOW_CLOSE_REQUEST"},
	}
	evClasses := make([]string, 0, len(evTypes))
	for cls := range evTypes {
		evClasses = append(evClasses, cls)
	}
	sort.Strings(evClasses)
	for _, cls := range evClasses {
		for _, n := range evTypes[cls] {
			staticKinds[cls+"."+n] = fmt.Sprintf("fxevt_%d", idx)
			idx++
		}
	}
	staticKinds["javafx/scene/text/Font.DEFAULT_FAMILY"] = "fxstr_0"
}
