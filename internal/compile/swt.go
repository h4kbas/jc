package compile

import "fmt"

// SWT compatibility surface: a headless-safe widget toolkit model backed by
// runtime/jc_swt.c. The common widget, event, graphics and layout types let
// unmodified SWT hello-window programs compile and run natively; an optional
// OpenGL canvas bridges to the basic OpenGL state in runtime/jc_gl.c.

var swtReq = []string{
	"org/eclipse/swt/SWT", "org/eclipse/swt/SWTException", "org/eclipse/swt/SWTError",
	"org/eclipse/swt/widgets/Display", "org/eclipse/swt/widgets/Widget",
	"org/eclipse/swt/widgets/Control", "org/eclipse/swt/widgets/Composite",
	"org/eclipse/swt/widgets/Decorations", "org/eclipse/swt/widgets/Shell",
	"org/eclipse/swt/widgets/Label", "org/eclipse/swt/widgets/Button",
	"org/eclipse/swt/widgets/Text", "org/eclipse/swt/widgets/List",
	"org/eclipse/swt/widgets/Canvas", "org/eclipse/swt/widgets/Event",
	"org/eclipse/swt/widgets/Listener", "org/eclipse/swt/widgets/Monitor",
	"org/eclipse/swt/graphics/Point", "org/eclipse/swt/graphics/Rectangle",
	"org/eclipse/swt/graphics/RGB", "org/eclipse/swt/graphics/Color",
	"org/eclipse/swt/graphics/Font", "org/eclipse/swt/graphics/Image",
	"org/eclipse/swt/graphics/GC", "org/eclipse/swt/graphics/Device", "org/eclipse/swt/graphics/FontData",
	"org/eclipse/swt/graphics/DeviceData", "org/eclipse/swt/graphics/Drawable",
	"org/eclipse/swt/layout/Layout", "org/eclipse/swt/layout/FillLayout",
	"org/eclipse/swt/layout/RowLayout", "org/eclipse/swt/layout/GridLayout",
	"org/eclipse/swt/layout/GridData",
	"org/eclipse/swt/events/TypedEvent", "org/eclipse/swt/events/SelectionEvent",
	"org/eclipse/swt/events/SelectionListener", "org/eclipse/swt/events/SelectionAdapter",
	"org/eclipse/swt/events/PaintEvent", "org/eclipse/swt/events/PaintListener",
	"org/eclipse/swt/events/PaintAdapter", "org/eclipse/swt/events/DisposeEvent",
	"org/eclipse/swt/events/DisposeListener", "org/eclipse/swt/events/DisposeAdapter",
	"org/eclipse/swt/events/KeyEvent", "org/eclipse/swt/events/KeyListener",
	"org/eclipse/swt/events/KeyAdapter", "org/eclipse/swt/events/MouseEvent",
	"org/eclipse/swt/events/MouseListener", "org/eclipse/swt/events/MouseAdapter",
	"org/eclipse/swt/events/ModifyEvent", "org/eclipse/swt/events/ModifyListener",
	"org/eclipse/swt/events/ModifyAdapter", "org/eclipse/swt/events/VerifyEvent",
	"org/eclipse/swt/events/VerifyListener", "org/eclipse/swt/events/VerifyAdapter",
	"org/eclipse/swt/events/FocusEvent", "org/eclipse/swt/events/FocusListener",
	"org/eclipse/swt/events/FocusAdapter", "org/eclipse/swt/events/ShellEvent",
	"org/eclipse/swt/events/ShellListener", "org/eclipse/swt/events/ShellAdapter",
	"org/eclipse/swt/events/ControlEvent", "org/eclipse/swt/events/ControlListener",
	"org/eclipse/swt/events/ControlAdapter",
	"org/eclipse/swt/opengl/GLData", "org/eclipse/swt/opengl/GLCanvas",
	"java/lang/Object", "java/lang/String", "java/lang/Runnable",
	"java/util/ArrayList", "java/util/Iterator", "java/util/NoSuchElementException",
	"java/lang/RuntimeException", "java/lang/IllegalArgumentException",
	"[Lorg/eclipse/swt/widgets/Shell;", "[Lorg/eclipse/swt/widgets/Monitor;",
	"[Lorg/eclipse/swt/widgets/Control;", "[Ljava/lang/String;",
}

func eventFields(base int, names ...string) map[string]int {
	f := map[string]int{}
	for i, n := range names {
		f[n] = base + i*8
	}
	return f
}

func init() {
	eventOffset := func(names ...string) map[string]int { return eventFields(8, names...) }

	eventFieldsMap := eventOffset(
		"displayLorg/eclipse/swt/widgets/Display;",
		"dataLjava/lang/Object;",
		"widgetLorg/eclipse/swt/widgets/Widget;",
		"typeI", "xI", "yI", "widthI", "heightI", "detailI", "buttonI", "characterC",
		"keyCodeI", "stateMaskI", "startI", "endI", "indexI",
		"textLjava/lang/String;", "doitZ", "itemLjava/lang/Object;",
		"gcLorg/eclipse/swt/graphics/GC;", "countI", "timeI", "xRootI", "yRootI",
	)
	typedFields := map[string]int{
		"displayLorg/eclipse/swt/widgets/Display;": 16,
		"widgetLorg/eclipse/swt/widgets/Widget;":   24,
		"timeI":                                    32,
		"dataLjava/lang/Object;":                   40,
	}
	selectionFields := eventFields(48, "xI", "yI", "widthI", "heightI", "detailI",
		"stateMaskI", "textLjava/lang/String;", "doitZ")
	typedEventSize := 48
	for _, m := range eventFieldsMap {
		if m+8 > 208 {
			panic("event field overflow")
		}
	}

	defs := map[string]builtinDef{
		"org/eclipse/swt/SWT":                 {Name: "org/eclipse/swt/SWT", Super: "java/lang/Object", Size: 8},
		"org/eclipse/swt/SWTException":        {Name: "org/eclipse/swt/SWTException", Super: "java/lang/RuntimeException", Size: 48},
		"org/eclipse/swt/SWTError":            {Name: "org/eclipse/swt/SWTError", Super: "java/lang/Error", Size: 48},
		"org/eclipse/swt/graphics/DeviceData": {Name: "org/eclipse/swt/graphics/DeviceData", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/Device":     {Name: "org/eclipse/swt/graphics/Device", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/Point": {Name: "org/eclipse/swt/graphics/Point", Super: "java/lang/Object", Size: 24,
			Fields: map[string]int{"xI": 8, "yI": 16}},
		"org/eclipse/swt/graphics/Rectangle": {Name: "org/eclipse/swt/graphics/Rectangle", Super: "java/lang/Object", Size: 40,
			Fields: map[string]int{"xI": 8, "yI": 16, "widthI": 24, "heightI": 32}},
		"org/eclipse/swt/graphics/RGB": {Name: "org/eclipse/swt/graphics/RGB", Super: "java/lang/Object", Size: 32,
			Fields: map[string]int{"redI": 8, "greenI": 16, "blueI": 24}},
		"org/eclipse/swt/graphics/Color":      {Name: "org/eclipse/swt/graphics/Color", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/Font":       {Name: "org/eclipse/swt/graphics/Font", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/FontData":   {Name: "org/eclipse/swt/graphics/FontData", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/Image":      {Name: "org/eclipse/swt/graphics/Image", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/GC":         {Name: "org/eclipse/swt/graphics/GC", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/graphics/Drawable":   {Name: "org/eclipse/swt/graphics/Drawable", Super: "java/lang/Object", IsIface: true, Size: 8},
		"org/eclipse/swt/widgets/Display":     {Name: "org/eclipse/swt/widgets/Display", Super: "org/eclipse/swt/graphics/Device", Size: 16},
		"org/eclipse/swt/widgets/Monitor":     {Name: "org/eclipse/swt/widgets/Monitor", Super: "org/eclipse/swt/graphics/Device", Size: 16},
		"org/eclipse/swt/widgets/Widget":      {Name: "org/eclipse/swt/widgets/Widget", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/widgets/Control":     {Name: "org/eclipse/swt/widgets/Control", Super: "org/eclipse/swt/widgets/Widget", Size: 16},
		"org/eclipse/swt/widgets/Composite":   {Name: "org/eclipse/swt/widgets/Composite", Super: "org/eclipse/swt/widgets/Control", Size: 16},
		"org/eclipse/swt/widgets/Decorations": {Name: "org/eclipse/swt/widgets/Decorations", Super: "org/eclipse/swt/widgets/Composite", Size: 16},
		"org/eclipse/swt/widgets/Shell":       {Name: "org/eclipse/swt/widgets/Shell", Super: "org/eclipse/swt/widgets/Decorations", Size: 16},
		"org/eclipse/swt/widgets/Label":       {Name: "org/eclipse/swt/widgets/Label", Super: "org/eclipse/swt/widgets/Control", Size: 16},
		"org/eclipse/swt/widgets/Button":      {Name: "org/eclipse/swt/widgets/Button", Super: "org/eclipse/swt/widgets/Control", Size: 16},
		"org/eclipse/swt/widgets/Text":        {Name: "org/eclipse/swt/widgets/Text", Super: "org/eclipse/swt/widgets/Control", Size: 16},
		"org/eclipse/swt/widgets/List":        {Name: "org/eclipse/swt/widgets/List", Super: "org/eclipse/swt/widgets/Control", Size: 16},
		"org/eclipse/swt/widgets/Canvas":      {Name: "org/eclipse/swt/widgets/Canvas", Super: "org/eclipse/swt/widgets/Composite", Size: 16},
		"org/eclipse/swt/widgets/Menu":        {Name: "org/eclipse/swt/widgets/Menu", Super: "org/eclipse/swt/widgets/Widget", Size: 16},
		"org/eclipse/swt/widgets/Event":       {Name: "org/eclipse/swt/widgets/Event", Super: "java/lang/Object", Size: 208, Fields: eventFieldsMap},
		"org/eclipse/swt/widgets/Listener": {Name: "org/eclipse/swt/widgets/Listener", Super: "java/lang/Object", IsIface: true,
			Methods: [][2]string{{"handleEvent", "(Lorg/eclipse/swt/widgets/Event;)V"}}},
		"org/eclipse/swt/events/TypedEvent": {Name: "org/eclipse/swt/events/TypedEvent", Super: "java/util/EventObject",
			Size: typedEventSize, Fields: typedFields},
		"org/eclipse/swt/events/SelectionEvent": {Name: "org/eclipse/swt/events/SelectionEvent", Super: "org/eclipse/swt/events/TypedEvent",
			Size: 112, Fields: selectionFields},
		"org/eclipse/swt/events/PaintEvent": {Name: "org/eclipse/swt/events/PaintEvent", Super: "org/eclipse/swt/events/TypedEvent",
			Size: 96, Fields: eventFields(48, "xI", "yI", "widthI", "heightI", "gcLorg/eclipse/swt/graphics/GC;", "countI")},
		"org/eclipse/swt/events/KeyEvent": {Name: "org/eclipse/swt/events/KeyEvent", Super: "org/eclipse/swt/events/TypedEvent",
			Size: 96, Fields: eventFields(48, "characterC", "keyCodeI", "stateMaskI", "doitZ")},
		"org/eclipse/swt/events/MouseEvent": {Name: "org/eclipse/swt/events/MouseEvent", Super: "org/eclipse/swt/events/TypedEvent",
			Size: 96, Fields: eventFields(48, "xI", "yI", "buttonI", "stateMaskI", "countI")},
		"org/eclipse/swt/events/ModifyEvent": {Name: "org/eclipse/swt/events/ModifyEvent", Super: "org/eclipse/swt/events/TypedEvent", Size: 48},
		"org/eclipse/swt/events/VerifyEvent": {Name: "org/eclipse/swt/events/VerifyEvent", Super: "org/eclipse/swt/events/TypedEvent",
			Size: 96, Fields: eventFields(48, "startI", "endI", "textLjava/lang/String;", "doitZ", "detailI")},
		"org/eclipse/swt/events/FocusEvent":   {Name: "org/eclipse/swt/events/FocusEvent", Super: "org/eclipse/swt/events/TypedEvent", Size: 48},
		"org/eclipse/swt/events/DisposeEvent": {Name: "org/eclipse/swt/events/DisposeEvent", Super: "org/eclipse/swt/events/TypedEvent", Size: 48},
		"org/eclipse/swt/events/ShellEvent": {Name: "org/eclipse/swt/events/ShellEvent", Super: "org/eclipse/swt/events/TypedEvent",
			Size: 56, Fields: map[string]int{"doitZ": 48}},
		"org/eclipse/swt/events/ControlEvent": {Name: "org/eclipse/swt/events/ControlEvent", Super: "org/eclipse/swt/events/TypedEvent", Size: 48},
		"org/eclipse/swt/opengl/GLData": {Name: "org/eclipse/swt/opengl/GLData", Super: "java/lang/Object", Size: 128,
			Fields: map[string]int{
				"doubleBufferZ": 8, "stencilSizeI": 16, "samplesI": 24, "depthSizeI": 32,
				"alphaSizeI": 40, "redSizeI": 48, "greenSizeI": 56, "blueSizeI": 64,
				"numSamplesI": 72, "sampleBuffersI": 80, "shareContextZ": 88,
				"majorVersionI": 96, "minorVersionI": 104, "profileI": 112, "apiI": 120,
			}},
		"org/eclipse/swt/opengl/GLCanvas": {Name: "org/eclipse/swt/opengl/GLCanvas", Super: "org/eclipse/swt/widgets/Canvas", Size: 16},
		"org/eclipse/swt/layout/Layout": {Name: "org/eclipse/swt/layout/Layout", Super: "java/lang/Object", IsIface: true, Size: 8,
			Methods: [][2]string{{"computeSize", "(Lorg/eclipse/swt/widgets/Composite;IIZ)Lorg/eclipse/swt/graphics/Point;"},
				{"layout", "(Lorg/eclipse/swt/widgets/Composite;Z)V"}}},
		"org/eclipse/swt/layout/FillLayout": {Name: "org/eclipse/swt/layout/FillLayout", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/layout/RowLayout":  {Name: "org/eclipse/swt/layout/RowLayout", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/layout/GridLayout": {Name: "org/eclipse/swt/layout/GridLayout", Super: "java/lang/Object", Size: 16},
		"org/eclipse/swt/layout/GridData": {Name: "org/eclipse/swt/layout/GridData", Super: "java/lang/Object", Size: 80,
			Fields: map[string]int{
				"horizontalAlignmentI": 8, "verticalAlignmentI": 16, "widthHintI": 24,
				"heightHintI": 32, "horizontalIndentI": 40, "verticalIndentI": 48,
				"horizontalSpanI": 56, "verticalSpanI": 64, "grabExcessHorizontalSpaceZ": 72,
			}},
	}
	// Event listener interfaces and adapter base classes.
	listeners := []struct{ name, method, evt string }{
		{"Selection", "widgetSelected", "SelectionEvent"},
		{"Paint", "paintControl", "PaintEvent"},
		{"Dispose", "dispose", "DisposeEvent"},
		{"Modify", "modifyText", "ModifyEvent"},
		{"Verify", "verifyText", "VerifyEvent"},
		{"Focus", "focusGained", "FocusEvent"},
		{"Focus", "focusLost", "FocusEvent"},
		{"Shell", "shellClosed", "ShellEvent"},
		{"Control", "controlResized", "ControlEvent"},
	}
	_ = listeners
	mkEventIface := func(short, methods string, sigs ...[2]string) {
		n := "org/eclipse/swt/events/" + short + "Listener"
		defs[n] = builtinDef{Name: n, Super: "java/lang/Object", IsIface: true, Methods: sigs}
		ad := "org/eclipse/swt/events/" + short + "Adapter"
		defs[ad] = builtinDef{Name: ad, Super: "java/lang/Object", Size: 16, Methods: sigs}
		builtinIfaces[ad] = []string{n}
		_ = methods
	}
	mkEventIface("Selection", "", [2]string{"widgetSelected", "(Lorg/eclipse/swt/events/SelectionEvent;)V"}, [2]string{"widgetDefaultSelected", "(Lorg/eclipse/swt/events/SelectionEvent;)V"})
	mkEventIface("Paint", "", [2]string{"paintControl", "(Lorg/eclipse/swt/events/PaintEvent;)V"})
	mkEventIface("Dispose", "", [2]string{"dispose", "(Lorg/eclipse/swt/events/DisposeEvent;)V"})
	mkEventIface("Key", "", [2]string{"keyPressed", "(Lorg/eclipse/swt/events/KeyEvent;)V"}, [2]string{"keyReleased", "(Lorg/eclipse/swt/events/KeyEvent;)V"})
	mkEventIface("Mouse", "", [2]string{"mouseDown", "(Lorg/eclipse/swt/events/MouseEvent;)V"}, [2]string{"mouseUp", "(Lorg/eclipse/swt/events/MouseEvent;)V"}, [2]string{"mouseDoubleClick", "(Lorg/eclipse/swt/events/MouseEvent;)V"})
	mkEventIface("Modify", "", [2]string{"modifyText", "(Lorg/eclipse/swt/events/ModifyEvent;)V"})
	mkEventIface("Verify", "", [2]string{"verifyText", "(Lorg/eclipse/swt/events/VerifyEvent;)V"})
	mkEventIface("Focus", "", [2]string{"focusGained", "(Lorg/eclipse/swt/events/FocusEvent;)V"}, [2]string{"focusLost", "(Lorg/eclipse/swt/events/FocusEvent;)V"})
	mkEventIface("Shell", "", [2]string{"shellClosed", "(Lorg/eclipse/swt/events/ShellEvent;)V"}, [2]string{"shellActivated", "(Lorg/eclipse/swt/events/ShellEvent;)V"}, [2]string{"shellDeactivated", "(Lorg/eclipse/swt/events/ShellEvent;)V"}, [2]string{"shellDeiconified", "(Lorg/eclipse/swt/events/ShellEvent;)V"}, [2]string{"shellIconified", "(Lorg/eclipse/swt/events/ShellEvent;)V"})
	mkEventIface("Control", "", [2]string{"controlMoved", "(Lorg/eclipse/swt/events/ControlEvent;)V"}, [2]string{"controlResized", "(Lorg/eclipse/swt/events/ControlEvent;)V"})
	for name, def := range defs {
		builtinDefs[name] = def
	}
	builtinIfaces["org/eclipse/swt/events/DisposeEvent"] = []string{"java/io/Serializable"}
	builtinIfaces["org/eclipse/swt/events/SelectionEvent"] = []string{"java/io/Serializable"}
	builtinIfaces["org/eclipse/swt/events/TypedEvent"] = []string{"java/io/Serializable"}
	builtinIfaces["org/eclipse/swt/widgets/Canvas"] = []string{"org/eclipse/swt/graphics/Drawable"}
	builtinIfaces["org/eclipse/swt/widgets/Composite"] = []string{"org/eclipse/swt/graphics/Drawable"}
	builtinIfaces["org/eclipse/swt/opengl/GLCanvas"] = []string{"org/eclipse/swt/graphics/Drawable"}
	builtinIfaces["org/eclipse/swt/layout/FillLayout"] = []string{"org/eclipse/swt/layout/Layout"}
	builtinIfaces["org/eclipse/swt/layout/RowLayout"] = []string{"org/eclipse/swt/layout/Layout"}
	builtinIfaces["org/eclipse/swt/layout/GridLayout"] = []string{"org/eclipse/swt/layout/Layout"}
	builtinIfaces["org/eclipse/swt/widgets/Display"] = []string{"org/eclipse/swt/graphics/Drawable"}
	builtinIfaces["org/eclipse/swt/graphics/Image"] = []string{"org/eclipse/swt/graphics/Drawable"}

	// SWT style and event constants (values match Eclipse SWT).
	swtConsts := map[string]int{
		"NONE": 0, "KEYCODE_BIT": 1 << 24, "ALT": 1 << 16, "SHIFT": 1 << 17,
		"CTRL": 1 << 18, "COMMAND": 1 << 22, "BUTTON1": 1 << 19, "BUTTON2": 1 << 20,
		"BUTTON3": 1 << 21, "BUTTON4": 1 << 23, "BUTTON5": 1 << 25,
		"MODIFIER_MASK": (1 << 16) | (1 << 17) | (1 << 18) | (1 << 22) | (1 << 19) | (1 << 20) | (1 << 21) | (1 << 23) | (1 << 25),
		"UP":            0x10000 | 1, "DOWN": 0x10000 | 2, "LEFT": 0x10000 | 3, "RIGHT": 0x10000 | 4,
		"ESC": 27, "CR": '\r', "LF": '\n', "TAB": '\t', "DEL": 127, "SPACE": ' ',
		"SELECTED": 1 << 15, "CHECKED": 1 << 5, "PUSH": 1 << 3, "RADIO": 1 << 4,
		"TOGGLE": 1<<1 | 1<<4, "CHECK": 1<<5 | 1<<4, "DROP_DOWN": 1 << 1,
		"ARROW": 1 << 2, "SINGLE": 1 << 2, "MULTI": 1 << 9, "READ_ONLY": 1 << 3,
		"WRAP": 1 << 6, "PASSWORD": 1 << 7, "BORDER": 1 << 10, "H_SCROLL": 1 << 8,
		"V_SCROLL": 1 << 10, "HORIZONTAL": 1 << 8, "VERTICAL": 1 << 9,
		"LEFT_TO_RIGHT": 1 << 26, "RIGHT_TO_LEFT": 1 << 25,
		"SHELL_TRIM":  (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 6),
		"DIALOG_TRIM": (1 << 1) | (1 << 2) | (1 << 3),
		"TITLE":       1 << 2, "CLOSE": 1 << 3, "MIN": 1 << 5, "MAX": 1 << 6,
		"RESIZE": 1 << 4, "ON_TOP": 1 << 12, "TOOL": 1 << 2, "NO_TRIM": 1 << 3,
		"APPLICATION_MODAL": 1 << 13, "PRIMARY_MODAL": 1 << 14, "SYSTEM_MODAL": 1 << 15,
		"Activate": 26, "Arm": 30, "Close": 21, "Collapse": 18, "Deactivate": 27,
		"DefaultSelection": 14, "Deiconify": 20, "Dispose": 1, "DragDetect": 29,
		"Expand": 17, "FocusIn": 15, "FocusOut": 16, "Hide": 23, "Iconify": 19,
		"KeyDown": 31, "KeyUp": 32, "MenuDetect": 35, "Modify": 24, "MouseDown": 3,
		"MouseDoubleClick": 8, "MouseEnter": 6, "MouseExit": 7, "MouseHover": 36,
		"MouseMove": 5, "MouseUp": 4, "MouseWheel": 37, "Move": 10, "Paint": 9,
		"Resize": 11, "Selection": 13, "Show": 22, "Verify": 25,
		"COLOR_WHITE": 1, "COLOR_BLACK": 2, "COLOR_RED": 3, "COLOR_DARK_RED": 4,
		"COLOR_GREEN": 5, "COLOR_DARK_GREEN": 6, "COLOR_YELLOW": 7, "COLOR_DARK_YELLOW": 8,
		"COLOR_BLUE": 9, "COLOR_DARK_BLUE": 10, "COLOR_MAGENTA": 11, "COLOR_DARK_MAGENTA": 12,
		"COLOR_CYAN": 13, "COLOR_DARK_CYAN": 14, "COLOR_GRAY": 15, "COLOR_DARK_GRAY": 16,
		"OK": 0x200, "CANCEL": 0x201, "YES": 0x202, "NO": 0x203, "RETRY": 0x204,
		"ABORT": 0x205, "IGNORE": 0x206, "ERROR_UNSPECIFIED": 1,
	}
	for k, v := range swtConsts {
		staticKinds["org/eclipse/swt/SWT."+k] = fmt.Sprintf("lit_%d", v)
	}

	m := intrinsics
	add := func(owner, name, desc string, in *Intrinsic) {
		if in.Instance && len(in.Params) > 0 {
			in.Recv = true
		}
		if len(in.Requires) == 0 {
			in.Requires = swtReq
		}
		m[intKey(owner, name, desc)] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true})
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		add(owner, name, desc, &Intrinsic{Sym: sym, Ret: ret, Params: params})
	}

	// SWT static helpers and exceptions.
	stat("org/eclipse/swt/SWT", "getPlatform", "()Ljava/lang/String;", "jc_swt_platform0", "i64")
	stat("org/eclipse/swt/SWT", "getVersion", "()I", "jc_swt_version0", "i32")
	stat("org/eclipse/swt/SWT", "error", "(I)V", "jc_swt_error", "void", "i32")
	stat("org/eclipse/swt/SWT", "error", "(ILjava/lang/String;)V", "jc_swt_error_msg", "void", "i32", "i64")
	stat("org/eclipse/swt/SWT", "error", "(ILjava/lang/Throwable;)V", "jc_swt_error_throwable", "void", "i32", "i64")
	stat("org/eclipse/swt/SWT", "error", "(ILjava/lang/String;Ljava/lang/Throwable;)V", "jc_swt_error_full", "void", "i32", "i64", "i64")
	inst("org/eclipse/swt/SWTException", "<init>", "(I)V", "jc_swt_exc_init", "void", "i32")
	inst("org/eclipse/swt/SWTException", "<init>", "(ILjava/lang/String;)V", "jc_swt_exc_init_msg", "void", "i32", "i64")
	inst("org/eclipse/swt/SWTException", "getCode", "()I", "jc_swt_exc_code", "i32")

	// Display.
	inst("org/eclipse/swt/widgets/Display", "<init>", "()V", "jc_swt_display_init", "void")
	inst("org/eclipse/swt/widgets/Display", "<init>", "(Lorg/eclipse/swt/graphics/DeviceData;)V", "jc_swt_display_init_data", "void", "i64")
	stat("org/eclipse/swt/widgets/Display", "getDefault", "()Lorg/eclipse/swt/widgets/Display;", "jc_swt_display_get_default", "i64")
	stat("org/eclipse/swt/widgets/Display", "getCurrent", "()Lorg/eclipse/swt/widgets/Display;", "jc_swt_display_get_current", "i64")
	inst("org/eclipse/swt/widgets/Display", "dispose", "()V", "jc_swt_display_dispose", "void")
	inst("org/eclipse/swt/widgets/Display", "isDisposed", "()Z", "jc_swt_display_is_disposed", "i32")
	inst("org/eclipse/swt/widgets/Display", "readAndDispatch", "()Z", "jc_swt_display_read_and_dispatch", "i32")
	inst("org/eclipse/swt/widgets/Display", "sleep", "()V", "jc_swt_display_sleep", "void")
	inst("org/eclipse/swt/widgets/Display", "wake", "()V", "", "void")
	inst("org/eclipse/swt/widgets/Display", "asyncExec", "(Ljava/lang/Runnable;)V", "jc_swt_display_async_exec", "void", "i64")
	inst("org/eclipse/swt/widgets/Display", "syncExec", "(Ljava/lang/Runnable;)V", "jc_swt_display_sync_exec", "void", "i64")
	inst("org/eclipse/swt/widgets/Display", "timerExec", "(ILjava/lang/Runnable;)V", "jc_swt_display_timer_exec", "void", "i32", "i64")
	inst("org/eclipse/swt/widgets/Display", "getShells", "()[Lorg/eclipse/swt/widgets/Shell;", "jc_swt_display_get_shells", "i64")
	inst("org/eclipse/swt/widgets/Display", "getActiveShell", "()Lorg/eclipse/swt/widgets/Shell;", "jc_swt_display_get_active_shell", "i64")
	inst("org/eclipse/swt/widgets/Display", "getFocusControl", "()Lorg/eclipse/swt/widgets/Control;", "jc_swt_display_get_focus_control", "i64")
	inst("org/eclipse/swt/widgets/Display", "getBounds", "()Lorg/eclipse/swt/graphics/Rectangle;", "jc_swt_display_get_bounds", "i64")
	inst("org/eclipse/swt/widgets/Display", "getClientArea", "()Lorg/eclipse/swt/graphics/Rectangle;", "jc_swt_display_get_bounds", "i64")
	inst("org/eclipse/swt/widgets/Display", "getPrimaryMonitor", "()Lorg/eclipse/swt/widgets/Monitor;", "jc_swt_display_get_primary_monitor", "i64")
	inst("org/eclipse/swt/widgets/Display", "getMonitors", "()[Lorg/eclipse/swt/widgets/Monitor;", "jc_swt_display_get_monitors", "i64")
	inst("org/eclipse/swt/widgets/Display", "getSystemColor", "(I)Lorg/eclipse/swt/graphics/Color;", "jc_swt_display_get_system_color", "i64", "i32")
	inst("org/eclipse/swt/widgets/Display", "beep", "()V", "", "void")
	inst("org/eclipse/swt/widgets/Display", "setAppName", "(Ljava/lang/String;)V", "jc_swt_display_set_app_name", "void", "i64")
	inst("org/eclipse/swt/widgets/Display", "getAppName", "()Ljava/lang/String;", "jc_swt_display_get_app_name", "i64")
	inst("org/eclipse/swt/widgets/Display", "setApplicationName", "(Ljava/lang/String;)V", "jc_swt_display_set_app_name", "void", "i64")
	inst("org/eclipse/swt/widgets/Display", "getApplicationName", "()Ljava/lang/String;", "jc_swt_display_get_app_name", "i64")
	inst("org/eclipse/swt/widgets/Display", "getPlatform", "()Ljava/lang/String;", "jc_swt_platform", "i64")
	inst("org/eclipse/swt/widgets/Display", "getDoubleClickTime", "()I", "jc_swt_display_double_click_time", "i32")
	inst("org/eclipse/swt/widgets/Display", "getVersion", "()I", "jc_swt_version", "i32")
	inst("org/eclipse/swt/graphics/Device", "<init>", "()V", "jc_swt_device_init", "void")
	inst("org/eclipse/swt/graphics/Device", "dispose", "()V", "jc_swt_device_dispose", "void")
	inst("org/eclipse/swt/graphics/Device", "isDisposed", "()Z", "jc_swt_widget_is_disposed", "i32")
	inst("org/eclipse/swt/graphics/Device", "getSystemColor", "(I)Lorg/eclipse/swt/graphics/Color;", "jc_swt_display_get_system_color", "i64", "i32")
	inst("org/eclipse/swt/widgets/Display", "getDPI", "()Lorg/eclipse/swt/graphics/Point;", "jc_swt_display_get_dpi", "i64")
	inst("org/eclipse/swt/widgets/Display", "getSystemFont", "()Lorg/eclipse/swt/graphics/Font;", "jc_swt_display_get_system_font", "i64")

	// Widget.
	inst("org/eclipse/swt/widgets/Widget", "dispose", "()V", "jc_swt_widget_dispose", "void")
	inst("org/eclipse/swt/widgets/Widget", "isDisposed", "()Z", "jc_swt_widget_is_disposed", "i32")
	inst("org/eclipse/swt/widgets/Widget", "getData", "()Ljava/lang/Object;", "jc_swt_widget_get_data", "i64")
	inst("org/eclipse/swt/widgets/Widget", "getData", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_swt_widget_get_data_key", "i64", "i64")
	inst("org/eclipse/swt/widgets/Widget", "setData", "(Ljava/lang/Object;)V", "jc_swt_widget_set_data", "void", "i64")
	inst("org/eclipse/swt/widgets/Widget", "setData", "(Ljava/lang/String;Ljava/lang/Object;)V", "jc_swt_widget_set_data_key", "void", "i64", "i64")
	inst("org/eclipse/swt/widgets/Widget", "getDisplay", "()Lorg/eclipse/swt/widgets/Display;", "jc_swt_widget_get_display", "i64")
	inst("org/eclipse/swt/widgets/Widget", "getStyle", "()I", "jc_swt_widget_get_style", "i32")
	inst("org/eclipse/swt/widgets/Widget", "getParent", "()Lorg/eclipse/swt/widgets/Composite;", "jc_swt_widget_get_parent", "i64")
	inst("org/eclipse/swt/widgets/Widget", "addListener", "(ILorg/eclipse/swt/widgets/Listener;)V", "jc_swt_widget_add_listener", "void", "i32", "i64")
	inst("org/eclipse/swt/widgets/Widget", "removeListener", "(ILorg/eclipse/swt/widgets/Listener;)V", "jc_swt_widget_remove_listener", "void", "i32", "i64")
	inst("org/eclipse/swt/widgets/Widget", "notifyListeners", "(ILorg/eclipse/swt/widgets/Event;)V", "jc_swt_widget_notify_listeners", "void", "i32", "i64")
	inst("org/eclipse/swt/widgets/Widget", "addDisposeListener", "(Lorg/eclipse/swt/events/DisposeListener;)V", "jc_swt_widget_add_dispose_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Widget", "removeDisposeListener", "(Lorg/eclipse/swt/events/DisposeListener;)V", "jc_swt_widget_remove_listener_obj", "void", "i64")
	inst("org/eclipse/swt/widgets/Widget", "toString", "()Ljava/lang/String;", "jc_swt_widget_to_string", "i64")

	// Control (methods are inherited by Composite/Shell/Label/Button/Text/Canvas/GLCanvas).
	inst("org/eclipse/swt/widgets/Control", "setText", "(Ljava/lang/String;)V", "jc_swt_widget_set_text", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getText", "()Ljava/lang/String;", "jc_swt_widget_get_text", "i64")
	inst("org/eclipse/swt/widgets/Control", "setBounds", "(IIII)V", "jc_swt_widget_set_bounds", "void", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/widgets/Control", "setBounds", "(Lorg/eclipse/swt/graphics/Rectangle;)V", "jc_swt_widget_set_bounds_rect", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getBounds", "()Lorg/eclipse/swt/graphics/Rectangle;", "jc_swt_widget_get_bounds", "i64")
	inst("org/eclipse/swt/widgets/Control", "setLocation", "(II)V", "jc_swt_widget_set_location", "void", "i32", "i32")
	inst("org/eclipse/swt/widgets/Control", "setLocation", "(Lorg/eclipse/swt/graphics/Point;)V", "jc_swt_widget_set_location_point", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getLocation", "()Lorg/eclipse/swt/graphics/Point;", "jc_swt_widget_get_location", "i64")
	inst("org/eclipse/swt/widgets/Control", "setSize", "(II)V", "jc_swt_widget_set_size", "void", "i32", "i32")
	inst("org/eclipse/swt/widgets/Control", "setSize", "(Lorg/eclipse/swt/graphics/Point;)V", "jc_swt_widget_set_size_point", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getSize", "()Lorg/eclipse/swt/graphics/Point;", "jc_swt_widget_get_size", "i64")
	inst("org/eclipse/swt/widgets/Control", "setVisible", "(Z)V", "jc_swt_widget_set_visible", "void", "i32")
	inst("org/eclipse/swt/widgets/Control", "getVisible", "()Z", "jc_swt_widget_get_visible", "i32")
	inst("org/eclipse/swt/widgets/Control", "isVisible", "()Z", "jc_swt_widget_get_visible", "i32")
	inst("org/eclipse/swt/widgets/Control", "setEnabled", "(Z)V", "jc_swt_widget_set_enabled", "void", "i32")
	inst("org/eclipse/swt/widgets/Control", "isEnabled", "()Z", "jc_swt_widget_get_enabled", "i32")
	inst("org/eclipse/swt/widgets/Control", "setLayoutData", "(Ljava/lang/Object;)V", "jc_swt_widget_set_layout_data", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getLayoutData", "()Ljava/lang/Object;", "jc_swt_widget_get_layout_data", "i64")
	inst("org/eclipse/swt/widgets/Control", "pack", "()V", "jc_swt_widget_pack", "void")
	inst("org/eclipse/swt/widgets/Control", "pack", "(Z)V", "jc_swt_widget_pack_bool", "void", "i32")
	inst("org/eclipse/swt/widgets/Control", "setToolTipText", "(Ljava/lang/String;)V", "jc_swt_widget_set_tooltip", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getToolTipText", "()Ljava/lang/String;", "jc_swt_widget_get_tooltip", "i64")
	inst("org/eclipse/swt/widgets/Control", "setRedraw", "(Z)V", "", "void", "i32")
	inst("org/eclipse/swt/widgets/Control", "redraw", "()V", "jc_swt_widget_redraw", "void")
	inst("org/eclipse/swt/widgets/Control", "redraw", "(IIIIZ)V", "jc_swt_widget_redraw_area", "void", "i32", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/widgets/Control", "update", "()V", "jc_swt_widget_redraw", "void")
	inst("org/eclipse/swt/widgets/Control", "setFocus", "()V", "jc_swt_widget_set_focus", "void")
	inst("org/eclipse/swt/widgets/Control", "isFocusControl", "()Z", "jc_swt_widget_is_focus", "i32")
	inst("org/eclipse/swt/widgets/Control", "getShell", "()Lorg/eclipse/swt/widgets/Shell;", "jc_swt_widget_get_shell", "i64")
	inst("org/eclipse/swt/widgets/Control", "getDisplay", "()Lorg/eclipse/swt/widgets/Display;", "jc_swt_widget_get_display", "i64")
	inst("org/eclipse/swt/widgets/Control", "computeSize", "(II)Lorg/eclipse/swt/graphics/Point;", "jc_swt_widget_compute_size", "i64", "i32", "i32")
	inst("org/eclipse/swt/widgets/Control", "addPaintListener", "(Lorg/eclipse/swt/events/PaintListener;)V", "jc_swt_widget_add_paint_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "removePaintListener", "(Lorg/eclipse/swt/events/PaintListener;)V", "jc_swt_widget_remove_listener_obj", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "addKeyListener", "(Lorg/eclipse/swt/events/KeyListener;)V", "jc_swt_widget_add_key_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "addMouseListener", "(Lorg/eclipse/swt/events/MouseListener;)V", "jc_swt_widget_add_mouse_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "addFocusListener", "(Lorg/eclipse/swt/events/FocusListener;)V", "jc_swt_widget_add_focus_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "addControlListener", "(Lorg/eclipse/swt/events/ControlListener;)V", "jc_swt_widget_add_control_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "setBackground", "(Lorg/eclipse/swt/graphics/Color;)V", "jc_swt_widget_set_bg", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getBackground", "()Lorg/eclipse/swt/graphics/Color;", "jc_swt_widget_get_bg", "i64")
	inst("org/eclipse/swt/widgets/Control", "setForeground", "(Lorg/eclipse/swt/graphics/Color;)V", "jc_swt_widget_set_fg", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getForeground", "()Lorg/eclipse/swt/graphics/Color;", "jc_swt_widget_get_fg", "i64")
	inst("org/eclipse/swt/widgets/Control", "setFont", "(Lorg/eclipse/swt/graphics/Font;)V", "jc_swt_widget_set_font", "void", "i64")
	inst("org/eclipse/swt/widgets/Control", "getFont", "()Lorg/eclipse/swt/graphics/Font;", "jc_swt_widget_get_font", "i64")
	inst("org/eclipse/swt/widgets/Control", "getClientArea", "()Lorg/eclipse/swt/graphics/Rectangle;", "jc_swt_widget_get_client_area", "i64")

	// Composite.
	inst("org/eclipse/swt/widgets/Composite", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_composite_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Composite", "setLayout", "(Lorg/eclipse/swt/layout/Layout;)V", "jc_swt_composite_set_layout", "void", "i64")
	inst("org/eclipse/swt/widgets/Composite", "getLayout", "()Lorg/eclipse/swt/layout/Layout;", "jc_swt_widget_get_layout", "i64")
	inst("org/eclipse/swt/widgets/Composite", "layout", "()V", "jc_swt_widget_redraw", "void")
	inst("org/eclipse/swt/widgets/Composite", "layout", "(Z)V", "", "void", "i32")
	inst("org/eclipse/swt/widgets/Composite", "getChildren", "()[Lorg/eclipse/swt/widgets/Control;", "jc_swt_composite_get_children", "i64")
	inst("org/eclipse/swt/widgets/Composite", "getShell", "()Lorg/eclipse/swt/widgets/Shell;", "jc_swt_widget_get_shell", "i64")
	inst("org/eclipse/swt/widgets/Composite", "getClientArea", "()Lorg/eclipse/swt/graphics/Rectangle;", "jc_swt_widget_get_client_area", "i64")

	// Shell.
	inst("org/eclipse/swt/widgets/Shell", "<init>", "(Lorg/eclipse/swt/widgets/Display;)V", "jc_swt_shell_init0", "void", "i64")
	inst("org/eclipse/swt/widgets/Shell", "<init>", "(Lorg/eclipse/swt/widgets/Display;I)V", "jc_swt_shell_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Shell", "<init>", "(Lorg/eclipse/swt/widgets/Display;ILorg/eclipse/swt/widgets/Shell;)V", "jc_swt_shell_init_parent", "void", "i64", "i32", "i64")
	inst("org/eclipse/swt/widgets/Shell", "<init>", "(Lorg/eclipse/swt/widgets/Display;II)V", "jc_swt_shell_init_extra", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/widgets/Shell", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_composite_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Shell", "open", "()V", "jc_swt_shell_open", "void")
	inst("org/eclipse/swt/widgets/Shell", "close", "()V", "jc_swt_shell_close", "void")
	inst("org/eclipse/swt/widgets/Shell", "forceActive", "()V", "jc_swt_shell_force_active", "void")
	inst("org/eclipse/swt/widgets/Shell", "setActive", "()V", "jc_swt_shell_force_active", "void")
	inst("org/eclipse/swt/widgets/Shell", "getShell", "()Lorg/eclipse/swt/widgets/Shell;", "jc_swt_widget_get_shell", "i64")
	inst("org/eclipse/swt/widgets/Shell", "addShellListener", "(Lorg/eclipse/swt/events/ShellListener;)V", "jc_swt_shell_add_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Shell", "removeShellListener", "(Lorg/eclipse/swt/events/ShellListener;)V", "jc_swt_widget_remove_listener_obj", "void", "i64")
	inst("org/eclipse/swt/widgets/Shell", "setDefaultButton", "(Lorg/eclipse/swt/widgets/Button;)V", "jc_swt_shell_set_default_button", "void", "i64")
	inst("org/eclipse/swt/widgets/Shell", "getDefaultButton", "()Lorg/eclipse/swt/widgets/Button;", "jc_swt_shell_get_default_button", "i64")
	inst("org/eclipse/swt/widgets/Shell", "setMenuBar", "(Lorg/eclipse/swt/widgets/Menu;)V", "jc_swt_shell_set_menu_bar", "void", "i64")
	inst("org/eclipse/swt/widgets/Shell", "getMenuBar", "()Lorg/eclipse/swt/widgets/Menu;", "jc_swt_shell_get_menu_bar", "i64")
	inst("org/eclipse/swt/widgets/Shell", "setFullScreen", "(Z)V", "jc_swt_widget_set_fullscreen", "void", "i32")
	inst("org/eclipse/swt/widgets/Shell", "getFullScreen", "()Z", "jc_swt_widget_get_fullscreen", "i32")
	inst("org/eclipse/swt/widgets/Shell", "setMinimized", "(Z)V", "jc_swt_widget_set_minimized", "void", "i32")
	inst("org/eclipse/swt/widgets/Shell", "getMinimized", "()Z", "jc_swt_widget_get_minimized", "i32")
	inst("org/eclipse/swt/widgets/Shell", "setMaximized", "(Z)V", "jc_swt_widget_set_maximized", "void", "i32")
	inst("org/eclipse/swt/widgets/Shell", "getMaximized", "()Z", "jc_swt_widget_get_maximized", "i32")

	// Label.
	inst("org/eclipse/swt/widgets/Label", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_control_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Label", "<init>", "(Lorg/eclipse/swt/widgets/Composite;II)V", "jc_swt_control_init_extra", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/widgets/Label", "setAlignment", "(I)V", "jc_swt_widget_set_alignment", "void", "i32")
	inst("org/eclipse/swt/widgets/Label", "getAlignment", "()I", "jc_swt_widget_get_alignment", "i32")
	inst("org/eclipse/swt/widgets/Label", "setImage", "(Lorg/eclipse/swt/graphics/Image;)V", "jc_swt_widget_set_image", "void", "i64")
	inst("org/eclipse/swt/widgets/Label", "getImage", "()Lorg/eclipse/swt/graphics/Image;", "jc_swt_widget_get_image", "i64")

	// Button.
	inst("org/eclipse/swt/widgets/Button", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_control_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Button", "<init>", "(Lorg/eclipse/swt/widgets/Composite;II)V", "jc_swt_control_init_extra", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/widgets/Button", "addSelectionListener", "(Lorg/eclipse/swt/events/SelectionListener;)V", "jc_swt_widget_add_selection_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Button", "removeSelectionListener", "(Lorg/eclipse/swt/events/SelectionListener;)V", "jc_swt_widget_remove_listener_obj", "void", "i64")
	inst("org/eclipse/swt/widgets/Button", "setSelection", "(Z)V", "jc_swt_widget_set_selection", "void", "i32")
	inst("org/eclipse/swt/widgets/Button", "getSelection", "()Z", "jc_swt_widget_get_selection", "i32")
	inst("org/eclipse/swt/widgets/Button", "setText", "(Ljava/lang/String;)V", "jc_swt_widget_set_text", "void", "i64")
	inst("org/eclipse/swt/widgets/Button", "getText", "()Ljava/lang/String;", "jc_swt_widget_get_text", "i64")
	inst("org/eclipse/swt/widgets/Button", "setImage", "(Lorg/eclipse/swt/graphics/Image;)V", "jc_swt_widget_set_image", "void", "i64")
	inst("org/eclipse/swt/widgets/Button", "getImage", "()Lorg/eclipse/swt/graphics/Image;", "jc_swt_widget_get_image", "i64")
	inst("org/eclipse/swt/widgets/Button", "setAlignment", "(I)V", "jc_swt_widget_set_alignment", "void", "i32")
	inst("org/eclipse/swt/widgets/Button", "getAlignment", "()I", "jc_swt_widget_get_alignment", "i32")

	// Text.
	inst("org/eclipse/swt/widgets/Text", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_control_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Text", "<init>", "(Lorg/eclipse/swt/widgets/Composite;II)V", "jc_swt_control_init_extra", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/widgets/Text", "setEditable", "(Z)V", "jc_swt_widget_set_editable", "void", "i32")
	inst("org/eclipse/swt/widgets/Text", "getEditable", "()Z", "jc_swt_widget_get_editable", "i32")
	inst("org/eclipse/swt/widgets/Text", "setSelection", "(II)V", "jc_swt_text_set_selection", "void", "i32", "i32")
	inst("org/eclipse/swt/widgets/Text", "setSelection", "(I)V", "jc_swt_text_set_selection_one", "void", "i32")
	inst("org/eclipse/swt/widgets/Text", "getSelection", "()I", "jc_swt_text_get_selection", "i32")
	inst("org/eclipse/swt/widgets/Text", "getSelectionCount", "()I", "jc_swt_text_get_selection_count", "i32")
	inst("org/eclipse/swt/widgets/Text", "getSelectionText", "()Ljava/lang/String;", "jc_swt_text_get_selection_text", "i64")
	inst("org/eclipse/swt/widgets/Text", "selectAll", "()V", "jc_swt_text_select_all", "void")
	inst("org/eclipse/swt/widgets/Text", "clearSelection", "()V", "jc_swt_text_clear_selection", "void")
	inst("org/eclipse/swt/widgets/Text", "append", "(Ljava/lang/String;)V", "jc_swt_text_append", "void", "i64")
	inst("org/eclipse/swt/widgets/Text", "insert", "(Ljava/lang/String;)V", "jc_swt_text_insert", "void", "i64")
	inst("org/eclipse/swt/widgets/Text", "setEchoChar", "(C)V", "", "void", "i32")
	inst("org/eclipse/swt/widgets/Text", "setMessage", "(Ljava/lang/String;)V", "jc_swt_widget_set_tooltip", "void", "i64")
	inst("org/eclipse/swt/widgets/Text", "setTextLimit", "(I)V", "", "void", "i32")
	inst("org/eclipse/swt/widgets/Text", "getLineCount", "()I", "jc_swt_text_line_count", "i32")
	inst("org/eclipse/swt/widgets/Text", "addModifyListener", "(Lorg/eclipse/swt/events/ModifyListener;)V", "jc_swt_widget_add_modify_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Text", "addVerifyListener", "(Lorg/eclipse/swt/events/VerifyListener;)V", "jc_swt_widget_add_verify_listener", "void", "i64")
	inst("org/eclipse/swt/widgets/Text", "addSelectionListener", "(Lorg/eclipse/swt/events/SelectionListener;)V", "jc_swt_widget_add_selection_listener", "void", "i64")

	// List.
	inst("org/eclipse/swt/widgets/List", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_control_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/List", "<init>", "(Lorg/eclipse/swt/widgets/Composite;II)V", "jc_swt_control_init_extra", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/widgets/List", "add", "(Ljava/lang/String;)V", "jc_swt_list_add", "void", "i64")
	inst("org/eclipse/swt/widgets/List", "add", "(Ljava/lang/String;I)V", "jc_swt_list_add_at", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/List", "getItem", "(I)Ljava/lang/String;", "jc_swt_list_get_item", "i64", "i32")
	inst("org/eclipse/swt/widgets/List", "setItem", "(ILjava/lang/String;)V", "jc_swt_list_set_item", "void", "i32", "i64")
	inst("org/eclipse/swt/widgets/List", "getItemCount", "()I", "jc_swt_list_get_item_count", "i32")
	inst("org/eclipse/swt/widgets/List", "getItems", "()[Ljava/lang/String;", "jc_swt_list_get_items", "i64")
	inst("org/eclipse/swt/widgets/List", "getSelectionIndex", "()I", "jc_swt_list_get_selection_index", "i32")
	inst("org/eclipse/swt/widgets/List", "setSelection", "(I)V", "jc_swt_list_set_selection", "void", "i32")
	inst("org/eclipse/swt/widgets/List", "select", "(I)V", "jc_swt_list_select", "void", "i32")
	inst("org/eclipse/swt/widgets/List", "deselectAll", "()V", "jc_swt_list_deselect_all", "void")
	inst("org/eclipse/swt/widgets/List", "removeAll", "()V", "jc_swt_list_remove_all", "void")
	inst("org/eclipse/swt/widgets/List", "remove", "(I)V", "jc_swt_list_remove", "void", "i32")
	inst("org/eclipse/swt/widgets/List", "addSelectionListener", "(Lorg/eclipse/swt/events/SelectionListener;)V", "jc_swt_widget_add_selection_listener", "void", "i64")

	// Canvas / GLCanvas.
	inst("org/eclipse/swt/widgets/Canvas", "<init>", "(Lorg/eclipse/swt/widgets/Composite;I)V", "jc_swt_composite_init", "void", "i64", "i32")
	inst("org/eclipse/swt/widgets/Canvas", "scroll", "(IIIIII)V", "", "void", "i32", "i32", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/opengl/GLData", "<init>", "()V", "jc_swt_gldata_init", "void")
	inst("org/eclipse/swt/opengl/GLCanvas", "<init>", "(Lorg/eclipse/swt/widgets/Composite;ILorg/eclipse/swt/opengl/GLData;)V", "jc_swt_glcanvas_init", "void", "i64", "i32", "i64")
	inst("org/eclipse/swt/opengl/GLCanvas", "<init>", "(Lorg/eclipse/swt/widgets/Composite;ILorg/eclipse/swt/opengl/GLData;I)V", "jc_swt_glcanvas_init_mode", "void", "i64", "i32", "i64", "i32")
	inst("org/eclipse/swt/opengl/GLCanvas", "setCurrent", "()V", "jc_swt_glcanvas_set_current", "void")
	inst("org/eclipse/swt/opengl/GLCanvas", "swapBuffers", "()V", "jc_swt_glcanvas_swap_buffers", "void")
	inst("org/eclipse/swt/opengl/GLCanvas", "isCurrent", "()Z", "jc_swt_glcanvas_is_current", "i32")

	// Geometry.
	inst("org/eclipse/swt/graphics/Point", "<init>", "()V", "jc_swt_point_init0", "void")
	inst("org/eclipse/swt/graphics/Point", "<init>", "(II)V", "jc_swt_point_init", "void", "i32", "i32")
	inst("org/eclipse/swt/graphics/Point", "toString", "()Ljava/lang/String;", "jc_swt_point_to_string", "i64")
	inst("org/eclipse/swt/graphics/Rectangle", "<init>", "()V", "jc_swt_rect_init0", "void")
	inst("org/eclipse/swt/graphics/Rectangle", "<init>", "(IIII)V", "jc_swt_rect_init", "void", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/Rectangle", "toString", "()Ljava/lang/String;", "jc_swt_rect_to_string", "i64")
	inst("org/eclipse/swt/graphics/Rectangle", "contains", "(II)Z", "jc_swt_rect_contains", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/Rectangle", "contains", "(Lorg/eclipse/swt/graphics/Point;)Z", "jc_swt_rect_contains_point", "i32", "i64")
	inst("org/eclipse/swt/graphics/RGB", "<init>", "(III)V", "jc_swt_rgb_init", "void", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/RGB", "toString", "()Ljava/lang/String;", "jc_swt_rgb_to_string", "i64")

	// Color, Font, Image, GC.
	inst("org/eclipse/swt/graphics/Color", "<init>", "(III)V", "jc_swt_color_init", "void", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/Color", "<init>", "(Lorg/eclipse/swt/graphics/Device;III)V", "jc_swt_color_init_device", "void", "i64", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/Color", "<init>", "(Lorg/eclipse/swt/graphics/Device;Lorg/eclipse/swt/graphics/RGB;)V", "jc_swt_color_init_rgb", "void", "i64", "i64")
	inst("org/eclipse/swt/graphics/Color", "getRed", "()I", "jc_swt_color_get_red", "i32")
	inst("org/eclipse/swt/graphics/Color", "getGreen", "()I", "jc_swt_color_get_green", "i32")
	inst("org/eclipse/swt/graphics/Color", "getBlue", "()I", "jc_swt_color_get_blue", "i32")
	inst("org/eclipse/swt/graphics/Color", "getRGB", "()Lorg/eclipse/swt/graphics/RGB;", "jc_swt_color_get_rgb", "i64")
	inst("org/eclipse/swt/graphics/Color", "dispose", "()V", "jc_swt_resource_dispose", "void")
	inst("org/eclipse/swt/graphics/Color", "isDisposed", "()Z", "jc_swt_resource_is_disposed", "i32")
	inst("org/eclipse/swt/graphics/Font", "<init>", "(Lorg/eclipse/swt/graphics/Device;Ljava/lang/String;IIZ)V", "jc_swt_font_init", "void", "i64", "i64", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/Font", "<init>", "(Lorg/eclipse/swt/graphics/Device;Lorg/eclipse/swt/graphics/FontData;)V", "jc_swt_font_init_data", "void", "i64", "i64")
	inst("org/eclipse/swt/graphics/Font", "dispose", "()V", "jc_swt_resource_dispose", "void")
	inst("org/eclipse/swt/graphics/Font", "isDisposed", "()Z", "jc_swt_resource_is_disposed", "i32")
	inst("org/eclipse/swt/graphics/Image", "<init>", "(Lorg/eclipse/swt/graphics/Device;II)V", "jc_swt_image_init", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/graphics/Image", "<init>", "(Lorg/eclipse/swt/graphics/Device;Ljava/lang/String;)V", "jc_swt_image_init_path", "void", "i64", "i64")
	inst("org/eclipse/swt/graphics/Image", "dispose", "()V", "jc_swt_resource_dispose", "void")
	inst("org/eclipse/swt/graphics/Image", "isDisposed", "()Z", "jc_swt_resource_is_disposed", "i32")
	inst("org/eclipse/swt/graphics/GC", "<init>", "(Lorg/eclipse/swt/graphics/Drawable;)V", "jc_swt_gc_init", "void", "i64")
	inst("org/eclipse/swt/graphics/GC", "dispose", "()V", "jc_swt_resource_dispose", "void")
	inst("org/eclipse/swt/graphics/GC", "setBackground", "(Lorg/eclipse/swt/graphics/Color;)V", "", "void", "i64")
	inst("org/eclipse/swt/graphics/GC", "setForeground", "(Lorg/eclipse/swt/graphics/Color;)V", "", "void", "i64")
	inst("org/eclipse/swt/graphics/GC", "setLineWidth", "(I)V", "", "void", "i32")
	inst("org/eclipse/swt/graphics/GC", "fillRectangle", "(IIII)V", "", "void", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/GC", "drawRectangle", "(IIII)V", "", "void", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/GC", "drawLine", "(IIII)V", "", "void", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/graphics/GC", "drawText", "(Ljava/lang/String;II)V", "", "void", "i64", "i32", "i32")
	inst("org/eclipse/swt/graphics/FontData", "<init>", "()V", "", "void")

	// Layouts.
	inst("org/eclipse/swt/layout/FillLayout", "<init>", "()V", "jc_swt_layout_init0", "void")
	inst("org/eclipse/swt/layout/FillLayout", "<init>", "(I)V", "jc_swt_layout_init", "void", "i32")
	inst("org/eclipse/swt/layout/FillLayout", "setSpacing", "(I)V", "", "void", "i32")
	inst("org/eclipse/swt/layout/RowLayout", "<init>", "()V", "jc_swt_layout_init0", "void")
	inst("org/eclipse/swt/layout/RowLayout", "<init>", "(I)V", "jc_swt_layout_init", "void", "i32")
	inst("org/eclipse/swt/layout/GridLayout", "<init>", "()V", "jc_swt_layout_init0", "void")
	inst("org/eclipse/swt/layout/GridLayout", "<init>", "(I)V", "jc_swt_layout_init", "void", "i32")
	inst("org/eclipse/swt/layout/GridLayout", "<init>", "(IZ)V", "jc_swt_layout_init_bool", "void", "i32", "i32")
	inst("org/eclipse/swt/layout/GridData", "<init>", "()V", "jc_swt_griddata_init0", "void")
	inst("org/eclipse/swt/layout/GridData", "<init>", "(II)V", "jc_swt_griddata_init2", "void", "i32", "i32")
	inst("org/eclipse/swt/layout/GridData", "<init>", "(IIII)V", "jc_swt_griddata_init4", "void", "i32", "i32", "i32", "i32")
	inst("org/eclipse/swt/layout/GridData", "<init>", "(IIIIII)V", "jc_swt_griddata_init6", "void", "i32", "i32", "i32", "i32", "i32", "i32")
}
