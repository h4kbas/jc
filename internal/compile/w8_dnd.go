package compile

import "fmt"

// java.datatransfer and java.awt.dnd clipboard/drag-and-drop integration.
// Runtime implementation: runtime/jc_awt.c (DataTransfer and DnD sections).

var dndReq = append(append([]string{}, awtReq...),
	"[Ljava/awt/datatransfer/FlavorMap;",
	"[Ljava/awt/datatransfer/FlavorListener;",
	"[Ljava/awt/dnd/DragGestureRecognizer;",
	"[Ljava/awt/dnd/DragSourceListener;",
	"[Ljava/awt/dnd/DragSourceMotionListener;",
	"[Ljava/awt/dnd/DropTargetListener;",
	"[Ljava/awt/event/InputEvent;",
	"[Ljava/lang/Object;",
	"java/awt/datatransfer/FlavorEvent",
	"java/awt/datatransfer/FlavorListener",
	"java/awt/datatransfer/FlavorMap",
	"java/awt/datatransfer/FlavorTable",
	"java/awt/datatransfer/SystemFlavorMap",
	"java/awt/dnd/DnDConstants",
	"java/awt/dnd/DragGestureEvent",
	"java/awt/dnd/DragGestureListener",
	"java/awt/dnd/DragGestureRecognizer",
	"java/awt/dnd/DragSource",
	"java/awt/dnd/DragSourceContext",
	"java/awt/dnd/DragSourceDragEvent",
	"java/awt/dnd/DragSourceDropEvent",
	"java/awt/dnd/DragSourceEvent",
	"java/awt/dnd/DragSourceListener",
	"java/awt/dnd/DragSourceMotionListener",
	"java/awt/dnd/DropTarget",
	"java/awt/dnd/DropTargetContext",
	"java/awt/dnd/DropTargetDragEvent",
	"java/awt/dnd/DropTargetDropEvent",
	"java/awt/dnd/DropTargetEvent",
	"java/awt/dnd/DropTargetListener",
	"java/awt/dnd/InvalidDnDOperationException",
	"java/io/InputStream",
	"java/io/Reader",
	"java/lang/IllegalStateException",
	"java/util/ArrayList",
	"java/util/EventObject",
	"java/util/EventListener",
	"java/util/HashMap",
	"java/util/Iterator",
	"java/util/List",
	"java/util/Map",
	"java/util/TooManyListenersException",
)

func dndA(owner, name, desc, sym, ret string, nargs, op int) {
	extra := make([]string, 0, 15-nargs)
	for i := 0; i < 14-nargs; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra, fmt.Sprintf("i32 %d", op))
	params := make([]string, 1+nargs+len(extra))
	for i := range params {
		params[i] = "i64"
	}
	intrinsics[awtOpKey(owner, name, desc)] = &Intrinsic{
		Sym: sym, Ret: ret, Params: params, Instance: true, Recv: true, Requires: dndReq,
		Extra: extra,
	}
}

func dndS(owner, name, desc, sym, ret string, nargs, op int) {
	extra := make([]string, 0, 15-nargs)
	for i := 0; i < 14-nargs; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra, fmt.Sprintf("i32 %d", op))
	params := make([]string, nargs+len(extra))
	for i := range params {
		params[i] = "i64"
	}
	intrinsics[awtOpKey(owner, name, desc)] = &Intrinsic{
		Sym: sym, Ret: ret, Params: params, Requires: dndReq, Extra: extra,
	}
}

func init() {
	for name, def := range map[string]builtinDef{
		"java/awt/datatransfer/FlavorEvent":   {Name: "java/awt/datatransfer/FlavorEvent", Super: "java/util/EventObject", Size: 24},
		"java/util/TooManyListenersException": {Name: "java/util/TooManyListenersException", Super: "java/lang/Exception", Size: 24},
		"java/awt/datatransfer/FlavorListener": {Name: "java/awt/datatransfer/FlavorListener", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"flavorsChanged", "(Ljava/awt/datatransfer/FlavorEvent;)V"}}},
		"java/awt/datatransfer/FlavorMap": {Name: "java/awt/datatransfer/FlavorMap", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"getNativesForFlavors", "([Ljava/awt/datatransfer/DataFlavor;)Ljava/util/Map;"}, {"getFlavorsForNatives", "([Ljava/lang/String;)Ljava/util/Map;"}}},
		"java/awt/datatransfer/FlavorTable": {Name: "java/awt/datatransfer/FlavorTable", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"getNativesForFlavor", "(Ljava/awt/datatransfer/DataFlavor;)Ljava/util/List;"}, {"getFlavorsForNative", "(Ljava/lang/String;)Ljava/util/List;"}}},
		"java/awt/datatransfer/SystemFlavorMap":     {Name: "java/awt/datatransfer/SystemFlavorMap", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/DnDConstants":                 {Name: "java/awt/dnd/DnDConstants", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/InvalidDnDOperationException": {Name: "java/awt/dnd/InvalidDnDOperationException", Super: "java/lang/IllegalStateException", Size: 24},
		"java/awt/dnd/DragSource":                   {Name: "java/awt/dnd/DragSource", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/DragGestureEvent":             {Name: "java/awt/dnd/DragGestureEvent", Super: "java/util/EventObject", Size: 24},
		"java/awt/dnd/DragGestureRecognizer":        {Name: "java/awt/dnd/DragGestureRecognizer", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/DragSourceContext":            {Name: "java/awt/dnd/DragSourceContext", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/DragSourceEvent":              {Name: "java/awt/dnd/DragSourceEvent", Super: "java/util/EventObject", Size: 24},
		"java/awt/dnd/DragSourceDragEvent":          {Name: "java/awt/dnd/DragSourceDragEvent", Super: "java/awt/dnd/DragSourceEvent", Size: 24},
		"java/awt/dnd/DragSourceDropEvent":          {Name: "java/awt/dnd/DragSourceDropEvent", Super: "java/awt/dnd/DragSourceEvent", Size: 24},
		"java/awt/dnd/DropTarget":                   {Name: "java/awt/dnd/DropTarget", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/DropTargetContext":            {Name: "java/awt/dnd/DropTargetContext", Super: "java/lang/Object", Size: 16},
		"java/awt/dnd/DropTargetEvent":              {Name: "java/awt/dnd/DropTargetEvent", Super: "java/util/EventObject", Size: 24},
		"java/awt/dnd/DropTargetDragEvent":          {Name: "java/awt/dnd/DropTargetDragEvent", Super: "java/awt/dnd/DropTargetEvent", Size: 24},
		"java/awt/dnd/DropTargetDropEvent":          {Name: "java/awt/dnd/DropTargetDropEvent", Super: "java/awt/dnd/DropTargetEvent", Size: 24},
		"java/awt/dnd/DragGestureListener": {Name: "java/awt/dnd/DragGestureListener", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"dragGestureRecognized", "(Ljava/awt/dnd/DragGestureEvent;)V"}}},
		"java/awt/dnd/DragSourceListener": {Name: "java/awt/dnd/DragSourceListener", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"dragEnter", "(Ljava/awt/dnd/DragSourceDragEvent;)V"}, {"dragOver", "(Ljava/awt/dnd/DragSourceDragEvent;)V"}, {"dropActionChanged", "(Ljava/awt/dnd/DragSourceDragEvent;)V"}, {"dragExit", "(Ljava/awt/dnd/DragSourceEvent;)V"}, {"dragDropEnd", "(Ljava/awt/dnd/DragSourceDropEvent;)V"}}},
		"java/awt/dnd/DragSourceMotionListener": {Name: "java/awt/dnd/DragSourceMotionListener", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"dragMouseMoved", "(Ljava/awt/dnd/DragSourceDragEvent;)V"}}},
		"java/awt/dnd/DropTargetListener": {Name: "java/awt/dnd/DropTargetListener", Super: "java/lang/Object", Size: 8, IsIface: true,
			Methods: [][2]string{{"dragEnter", "(Ljava/awt/dnd/DropTargetDragEvent;)V"}, {"dragOver", "(Ljava/awt/dnd/DropTargetDragEvent;)V"}, {"dropActionChanged", "(Ljava/awt/dnd/DropTargetDragEvent;)V"}, {"dragExit", "(Ljava/awt/dnd/DropTargetEvent;)V"}, {"drop", "(Ljava/awt/dnd/DropTargetDropEvent;)V"}}},
	} {
		builtinDefs[name] = def
	}
	for name, list := range map[string][]string{
		"java/awt/datatransfer/DataFlavor":      {"java/io/Externalizable", "java/lang/Cloneable"},
		"java/awt/datatransfer/FlavorListener":  {"java/util/EventListener"},
		"java/awt/datatransfer/FlavorTable":     {"java/awt/datatransfer/FlavorMap"},
		"java/awt/datatransfer/SystemFlavorMap": {"java/awt/datatransfer/FlavorTable", "java/awt/datatransfer/FlavorMap"},
		"java/awt/dnd/DragGestureListener":      {"java/util/EventListener"},
		"java/awt/dnd/DragSource":               {"java/io/Serializable"},
		"java/awt/dnd/DragGestureRecognizer":    {"java/io/Serializable"},
		"java/awt/dnd/DragSourceContext":        {"java/awt/dnd/DragSourceListener", "java/awt/dnd/DragSourceMotionListener", "java/io/Serializable"},
		"java/awt/dnd/DragSourceListener":       {"java/util/EventListener"},
		"java/awt/dnd/DragSourceMotionListener": {"java/util/EventListener"},
		"java/awt/dnd/DropTarget":               {"java/awt/dnd/DropTargetListener", "java/io/Serializable"},
		"java/awt/dnd/DropTargetListener":       {"java/util/EventListener"},
		"java/awt/dnd/DropTargetContext":        {"java/io/Serializable"},
	} {
		builtinIfaces[name] = list
	}

	for k, v := range map[string]string{
		"java/awt/datatransfer/DataFlavor.javaRemoteObjectMimeType": "awtstr_15",
		"java/awt/datatransfer/DataFlavor.selectionHtmlFlavor":      "awtobj_38",
		"java/awt/datatransfer/DataFlavor.fragmentHtmlFlavor":       "awtobj_39",
		"java/awt/datatransfer/DataFlavor.allHtmlFlavor":            "awtobj_40",
		"java/awt/dnd/DragSource.DefaultCopyDrop":                   "awtobj_41",
		"java/awt/dnd/DragSource.DefaultMoveDrop":                   "awtobj_42",
		"java/awt/dnd/DragSource.DefaultLinkDrop":                   "awtobj_43",
		"java/awt/dnd/DragSource.DefaultCopyNoDrop":                 "awtobj_44",
		"java/awt/dnd/DragSource.DefaultMoveNoDrop":                 "awtobj_45",
		"java/awt/dnd/DragSource.DefaultLinkNoDrop":                 "awtobj_46",
		"java/awt/dnd/DnDConstants.ACTION_NONE":                     "lit_0",
		"java/awt/dnd/DnDConstants.ACTION_COPY":                     "lit_1",
		"java/awt/dnd/DnDConstants.ACTION_MOVE":                     "lit_2",
		"java/awt/dnd/DnDConstants.ACTION_COPY_OR_MOVE":             "lit_3",
		"java/awt/dnd/DnDConstants.ACTION_LINK":                     "lit_1073741824",
		"java/awt/dnd/DnDConstants.ACTION_REFERENCE":                "lit_1073741824",
	} {
		staticKinds[k] = v
	}

	dndA("java/awt/datatransfer/DataFlavor", "getTextPlainUnicodeFlavor", "()Ljava/awt/datatransfer/DataFlavor;", "jc_awt_l", "i64", 0, 1000)
	dndS("java/awt/datatransfer/DataFlavor", "getTextPlainUnicodeFlavor", "()Ljava/awt/datatransfer/DataFlavor;", "jc_awts_l", "i64", 0, 1001)
	dndS("java/awt/datatransfer/DataFlavor", "selectBestTextFlavor", "([Ljava/awt/datatransfer/DataFlavor;)Ljava/awt/datatransfer/DataFlavor;", "jc_awts_l", "i64", 1, 1002)
	dndA("java/awt/datatransfer/DataFlavor", "getReaderForText", "(Ljava/awt/datatransfer/Transferable;)Ljava/io/Reader;", "jc_awt_l", "i64", 1, 1003)
	dndA("java/awt/datatransfer/DataFlavor", "equals", "(Ljava/awt/datatransfer/DataFlavor;)Z", "jc_awt_i", "i32", 1, 1004)
	dndA("java/awt/datatransfer/DataFlavor", "equals", "(Ljava/lang/String;)Z", "jc_awt_i", "i32", 1, 1005)
	dndA("java/awt/datatransfer/DataFlavor", "hashCode", "()I", "jc_awt_i", "i32", 0, 1006)
	dndA("java/awt/datatransfer/DataFlavor", "isMimeTypeSerializedObject", "()Z", "jc_awt_i", "i32", 0, 1007)
	dndA("java/awt/datatransfer/DataFlavor", "getDefaultRepresentationClass", "()Ljava/lang/Class;", "jc_awt_l", "i64", 0, 1008)
	dndA("java/awt/datatransfer/DataFlavor", "getDefaultRepresentationClassAsString", "()Ljava/lang/String;", "jc_awt_l", "i64", 0, 1009)
	dndA("java/awt/datatransfer/DataFlavor", "isFlavorSerializedObjectType", "()Z", "jc_awt_i", "i32", 0, 1010)
	dndA("java/awt/datatransfer/DataFlavor", "isFlavorRemoteObjectType", "()Z", "jc_awt_i", "i32", 0, 1011)
	dndA("java/awt/datatransfer/DataFlavor", "clone", "()Ljava/lang/Object;", "jc_awt_l", "i64", 0, 1012)
	dndA("java/awt/datatransfer/FlavorEvent", "<init>", "(Ljava/awt/datatransfer/Clipboard;)V", "jc_awt_v", "void", 1, 1013)
	dndS("java/awt/datatransfer/SystemFlavorMap", "getDefaultFlavorMap", "()Ljava/awt/datatransfer/FlavorMap;", "jc_awts_l", "i64", 0, 1014)
	dndA("java/awt/datatransfer/SystemFlavorMap", "getNativesForFlavors", "([Ljava/awt/datatransfer/DataFlavor;)Ljava/util/Map;", "jc_awt_l", "i64", 1, 1015)
	dndA("java/awt/datatransfer/SystemFlavorMap", "getFlavorsForNatives", "([Ljava/lang/String;)Ljava/util/Map;", "jc_awt_l", "i64", 1, 1016)
	dndA("java/awt/datatransfer/SystemFlavorMap", "getNativesForFlavor", "(Ljava/awt/datatransfer/DataFlavor;)Ljava/util/List;", "jc_awt_l", "i64", 1, 1017)
	dndA("java/awt/datatransfer/SystemFlavorMap", "getFlavorsForNative", "(Ljava/lang/String;)Ljava/util/List;", "jc_awt_l", "i64", 1, 1018)
	dndA("java/awt/datatransfer/SystemFlavorMap", "addUnencodedNativeForFlavor", "(Ljava/awt/datatransfer/DataFlavor;Ljava/lang/String;)V", "jc_awt_v", "void", 2, 1019)
	dndA("java/awt/datatransfer/SystemFlavorMap", "setNativesForFlavor", "(Ljava/awt/datatransfer/DataFlavor;[Ljava/lang/String;)V", "jc_awt_v", "void", 2, 1020)
	dndA("java/awt/datatransfer/SystemFlavorMap", "addFlavorForUnencodedNative", "(Ljava/lang/String;Ljava/awt/datatransfer/DataFlavor;)V", "jc_awt_v", "void", 2, 1021)
	dndA("java/awt/datatransfer/SystemFlavorMap", "setFlavorsForNative", "(Ljava/lang/String;[Ljava/awt/datatransfer/DataFlavor;)V", "jc_awt_v", "void", 2, 1022)
	dndS("java/awt/datatransfer/SystemFlavorMap", "encodeJavaMIMEType", "(Ljava/lang/String;)Ljava/lang/String;", "jc_awts_l", "i64", 1, 1023)
	dndS("java/awt/datatransfer/SystemFlavorMap", "encodeDataFlavor", "(Ljava/awt/datatransfer/DataFlavor;)Ljava/lang/String;", "jc_awts_l", "i64", 1, 1024)
	dndS("java/awt/datatransfer/SystemFlavorMap", "isJavaMIMEType", "(Ljava/lang/String;)Z", "jc_awts_i", "i32", 1, 1025)
	dndS("java/awt/datatransfer/SystemFlavorMap", "decodeJavaMIMEType", "(Ljava/lang/String;)Ljava/lang/String;", "jc_awts_l", "i64", 1, 1026)
	dndS("java/awt/datatransfer/SystemFlavorMap", "decodeDataFlavor", "(Ljava/lang/String;)Ljava/awt/datatransfer/DataFlavor;", "jc_awts_l", "i64", 1, 1027)
	dndA("java/awt/datatransfer/Clipboard", "addFlavorListener", "(Ljava/awt/datatransfer/FlavorListener;)V", "jc_awt_v", "void", 1, 1028)
	dndA("java/awt/datatransfer/Clipboard", "removeFlavorListener", "(Ljava/awt/datatransfer/FlavorListener;)V", "jc_awt_v", "void", 1, 1029)
	dndA("java/awt/datatransfer/Clipboard", "getFlavorListeners", "()[Ljava/awt/datatransfer/FlavorListener;", "jc_awt_l", "i64", 0, 1030)
	dndA("java/awt/dnd/InvalidDnDOperationException", "<init>", "()V", "jc_awt_v", "void", 0, 1031)
	dndA("java/awt/dnd/InvalidDnDOperationException", "<init>", "(Ljava/lang/String;)V", "jc_awt_v", "void", 1, 1032)
	dndA("java/awt/dnd/DragSource", "<init>", "()V", "jc_awt_v", "void", 0, 1033)
	dndS("java/awt/dnd/DragSource", "getDefaultDragSource", "()Ljava/awt/dnd/DragSource;", "jc_awts_l", "i64", 0, 1034)
	dndS("java/awt/dnd/DragSource", "isDragImageSupported", "()Z", "jc_awts_i", "i32", 0, 1035)
	dndA("java/awt/dnd/DragSource", "startDrag", "(Ljava/awt/dnd/DragGestureEvent;Ljava/awt/Cursor;Ljava/awt/Image;Ljava/awt/Point;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 6, 1036)
	dndA("java/awt/dnd/DragSource", "startDrag", "(Ljava/awt/dnd/DragGestureEvent;Ljava/awt/Cursor;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 4, 1037)
	dndA("java/awt/dnd/DragSource", "startDrag", "(Ljava/awt/dnd/DragGestureEvent;Ljava/awt/Cursor;Ljava/awt/Image;Ljava/awt/Point;Ljava/awt/datatransfer/Transferable;)V", "jc_awt_v", "void", 5, 1038)
	dndA("java/awt/dnd/DragSource", "startDrag", "(Ljava/awt/dnd/DragGestureEvent;Ljava/awt/Cursor;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;Ljava/awt/datatransfer/FlavorMap;)V", "jc_awt_v", "void", 5, 1039)
	dndA("java/awt/dnd/DragSource", "startDrag", "(Ljava/awt/dnd/DragGestureEvent;Ljava/awt/Cursor;Ljava/awt/Image;Ljava/awt/Point;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;Ljava/awt/datatransfer/FlavorMap;)V", "jc_awt_v", "void", 7, 1040)
	dndA("java/awt/dnd/DragSource", "getFlavorMap", "()Ljava/awt/datatransfer/FlavorMap;", "jc_awt_l", "i64", 0, 1041)
	dndA("java/awt/dnd/DragSource", "createDragGestureRecognizer", "(Ljava/lang/Class;Ljava/awt/Component;ILjava/awt/dnd/DragGestureListener;)Ljava/awt/dnd/DragGestureRecognizer;", "jc_awt_l", "i64", 4, 1042)
	dndA("java/awt/dnd/DragSource", "createDefaultDragGestureRecognizer", "(Ljava/awt/Component;ILjava/awt/dnd/DragGestureListener;)Ljava/awt/dnd/DragGestureRecognizer;", "jc_awt_l", "i64", 3, 1043)
	dndA("java/awt/dnd/DragSource", "addDragSourceListener", "(Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 1, 1044)
	dndA("java/awt/dnd/DragSource", "removeDragSourceListener", "(Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 1, 1045)
	dndA("java/awt/dnd/DragSource", "getDragSourceListeners", "()[Ljava/awt/dnd/DragSourceListener;", "jc_awt_l", "i64", 0, 1046)
	dndA("java/awt/dnd/DragSource", "addDragSourceMotionListener", "(Ljava/awt/dnd/DragSourceMotionListener;)V", "jc_awt_v", "void", 1, 1047)
	dndA("java/awt/dnd/DragSource", "removeDragSourceMotionListener", "(Ljava/awt/dnd/DragSourceMotionListener;)V", "jc_awt_v", "void", 1, 1048)
	dndA("java/awt/dnd/DragSource", "getDragSourceMotionListeners", "()[Ljava/awt/dnd/DragSourceMotionListener;", "jc_awt_l", "i64", 0, 1049)
	dndS("java/awt/dnd/DragSource", "getDragThreshold", "()I", "jc_awts_i", "i32", 0, 1050)
	dndA("java/awt/dnd/DragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;Ljava/awt/Component;ILjava/awt/dnd/DragGestureListener;)V", "jc_awt_v", "void", 4, 1051)
	dndA("java/awt/dnd/DragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;Ljava/awt/Component;I)V", "jc_awt_v", "void", 3, 1052)
	dndA("java/awt/dnd/DragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;Ljava/awt/Component;)V", "jc_awt_v", "void", 2, 1053)
	dndA("java/awt/dnd/DragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;)V", "jc_awt_v", "void", 1, 1054)
	dndA("java/awt/dnd/DragGestureRecognizer", "registerListeners", "()V", "jc_awt_v", "void", 0, 1055)
	dndA("java/awt/dnd/DragGestureRecognizer", "unregisterListeners", "()V", "jc_awt_v", "void", 0, 1056)
	dndA("java/awt/dnd/DragGestureRecognizer", "getDragSource", "()Ljava/awt/dnd/DragSource;", "jc_awt_l", "i64", 0, 1057)
	dndA("java/awt/dnd/DragGestureRecognizer", "getComponent", "()Ljava/awt/Component;", "jc_awt_l", "i64", 0, 1058)
	dndA("java/awt/dnd/DragGestureRecognizer", "setComponent", "(Ljava/awt/Component;)V", "jc_awt_v", "void", 1, 1059)
	dndA("java/awt/dnd/DragGestureRecognizer", "getSourceActions", "()I", "jc_awt_i", "i32", 0, 1060)
	dndA("java/awt/dnd/DragGestureRecognizer", "setSourceActions", "(I)V", "jc_awt_v", "void", 1, 1061)
	dndA("java/awt/dnd/DragGestureRecognizer", "getTriggerEvent", "()Ljava/awt/event/InputEvent;", "jc_awt_l", "i64", 0, 1062)
	dndA("java/awt/dnd/DragGestureRecognizer", "resetRecognizer", "()V", "jc_awt_v", "void", 0, 1063)
	dndA("java/awt/dnd/DragGestureRecognizer", "addDragGestureListener", "(Ljava/awt/dnd/DragGestureListener;)V", "jc_awt_v", "void", 1, 1064)
	dndA("java/awt/dnd/DragGestureRecognizer", "removeDragGestureListener", "(Ljava/awt/dnd/DragGestureListener;)V", "jc_awt_v", "void", 1, 1065)
	dndA("java/awt/dnd/DragGestureRecognizer", "fireDragGestureRecognized", "(ILjava/awt/Point;)V", "jc_awt_v", "void", 2, 1066)
	dndA("java/awt/dnd/DragGestureRecognizer", "appendEvent", "(Ljava/awt/event/InputEvent;)V", "jc_awt_v", "void", 1, 1067)
	dndA("java/awt/dnd/DragGestureEvent", "<init>", "(Ljava/awt/dnd/DragGestureRecognizer;ILjava/awt/Point;Ljava/util/List;)V", "jc_awt_v", "void", 4, 1068)
	dndA("java/awt/dnd/DragGestureEvent", "getSourceAsDragGestureRecognizer", "()Ljava/awt/dnd/DragGestureRecognizer;", "jc_awt_l", "i64", 0, 1069)
	dndA("java/awt/dnd/DragGestureEvent", "getComponent", "()Ljava/awt/Component;", "jc_awt_l", "i64", 0, 1070)
	dndA("java/awt/dnd/DragGestureEvent", "getDragSource", "()Ljava/awt/dnd/DragSource;", "jc_awt_l", "i64", 0, 1071)
	dndA("java/awt/dnd/DragGestureEvent", "getDragOrigin", "()Ljava/awt/Point;", "jc_awt_l", "i64", 0, 1072)
	dndA("java/awt/dnd/DragGestureEvent", "iterator", "()Ljava/util/Iterator;", "jc_awt_l", "i64", 0, 1073)
	dndA("java/awt/dnd/DragGestureEvent", "toArray", "()[Ljava/lang/Object;", "jc_awt_l", "i64", 0, 1074)
	dndA("java/awt/dnd/DragGestureEvent", "toArray", "([Ljava/lang/Object;)[Ljava/lang/Object;", "jc_awt_l", "i64", 1, 1075)
	dndA("java/awt/dnd/DragGestureEvent", "getDragAction", "()I", "jc_awt_i", "i32", 0, 1076)
	dndA("java/awt/dnd/DragGestureEvent", "getTriggerEvent", "()Ljava/awt/event/InputEvent;", "jc_awt_l", "i64", 0, 1077)
	dndA("java/awt/dnd/DragGestureEvent", "startDrag", "(Ljava/awt/Cursor;Ljava/awt/datatransfer/Transferable;)V", "jc_awt_v", "void", 2, 1078)
	dndA("java/awt/dnd/DragGestureEvent", "startDrag", "(Ljava/awt/Cursor;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 3, 1079)
	dndA("java/awt/dnd/DragGestureEvent", "startDrag", "(Ljava/awt/Cursor;Ljava/awt/Image;Ljava/awt/Point;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 5, 1080)
	dndA("java/awt/dnd/DragSourceContext", "<init>", "(Ljava/awt/dnd/DragGestureEvent;Ljava/awt/Cursor;Ljava/awt/Image;Ljava/awt/Point;Ljava/awt/datatransfer/Transferable;Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 6, 1081)
	dndA("java/awt/dnd/DragSourceContext", "getDragSource", "()Ljava/awt/dnd/DragSource;", "jc_awt_l", "i64", 0, 1082)
	dndA("java/awt/dnd/DragSourceContext", "getComponent", "()Ljava/awt/Component;", "jc_awt_l", "i64", 0, 1083)
	dndA("java/awt/dnd/DragSourceContext", "getTrigger", "()Ljava/awt/dnd/DragGestureEvent;", "jc_awt_l", "i64", 0, 1084)
	dndA("java/awt/dnd/DragSourceContext", "getSourceActions", "()I", "jc_awt_i", "i32", 0, 1085)
	dndA("java/awt/dnd/DragSourceContext", "setCursor", "(Ljava/awt/Cursor;)V", "jc_awt_v", "void", 1, 1086)
	dndA("java/awt/dnd/DragSourceContext", "getCursor", "()Ljava/awt/Cursor;", "jc_awt_l", "i64", 0, 1087)
	dndA("java/awt/dnd/DragSourceContext", "addDragSourceListener", "(Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 1, 1088)
	dndA("java/awt/dnd/DragSourceContext", "removeDragSourceListener", "(Ljava/awt/dnd/DragSourceListener;)V", "jc_awt_v", "void", 1, 1089)
	dndA("java/awt/dnd/DragSourceContext", "transferablesFlavorsChanged", "()V", "jc_awt_v", "void", 0, 1090)
	dndA("java/awt/dnd/DragSourceContext", "dragEnter", "(Ljava/awt/dnd/DragSourceDragEvent;)V", "jc_awt_v", "void", 1, 1091)
	dndA("java/awt/dnd/DragSourceContext", "dragOver", "(Ljava/awt/dnd/DragSourceDragEvent;)V", "jc_awt_v", "void", 1, 1092)
	dndA("java/awt/dnd/DragSourceContext", "dragExit", "(Ljava/awt/dnd/DragSourceEvent;)V", "jc_awt_v", "void", 1, 1093)
	dndA("java/awt/dnd/DragSourceContext", "dropActionChanged", "(Ljava/awt/dnd/DragSourceDragEvent;)V", "jc_awt_v", "void", 1, 1094)
	dndA("java/awt/dnd/DragSourceContext", "dragDropEnd", "(Ljava/awt/dnd/DragSourceDropEvent;)V", "jc_awt_v", "void", 1, 1095)
	dndA("java/awt/dnd/DragSourceContext", "dragMouseMoved", "(Ljava/awt/dnd/DragSourceDragEvent;)V", "jc_awt_v", "void", 1, 1096)
	dndA("java/awt/dnd/DragSourceContext", "getTransferable", "()Ljava/awt/datatransfer/Transferable;", "jc_awt_l", "i64", 0, 1097)
	dndA("java/awt/dnd/DragSourceContext", "updateCurrentCursor", "(III)V", "jc_awt_v", "void", 3, 1098)
	dndA("java/awt/dnd/DragSourceEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;)V", "jc_awt_v", "void", 1, 1099)
	dndA("java/awt/dnd/DragSourceEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;II)V", "jc_awt_v", "void", 3, 1100)
	dndA("java/awt/dnd/DragSourceEvent", "getDragSourceContext", "()Ljava/awt/dnd/DragSourceContext;", "jc_awt_l", "i64", 0, 1101)
	dndA("java/awt/dnd/DragSourceEvent", "getLocation", "()Ljava/awt/Point;", "jc_awt_l", "i64", 0, 1102)
	dndA("java/awt/dnd/DragSourceEvent", "getX", "()I", "jc_awt_i", "i32", 0, 1103)
	dndA("java/awt/dnd/DragSourceEvent", "getY", "()I", "jc_awt_i", "i32", 0, 1104)
	dndA("java/awt/dnd/DragSourceDragEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;III)V", "jc_awt_v", "void", 4, 1105)
	dndA("java/awt/dnd/DragSourceDragEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;IIIII)V", "jc_awt_v", "void", 6, 1106)
	dndA("java/awt/dnd/DragSourceDragEvent", "getTargetActions", "()I", "jc_awt_i", "i32", 0, 1107)
	dndA("java/awt/dnd/DragSourceDragEvent", "getGestureModifiers", "()I", "jc_awt_i", "i32", 0, 1108)
	dndA("java/awt/dnd/DragSourceDragEvent", "getGestureModifiersEx", "()I", "jc_awt_i", "i32", 0, 1109)
	dndA("java/awt/dnd/DragSourceDragEvent", "getUserAction", "()I", "jc_awt_i", "i32", 0, 1110)
	dndA("java/awt/dnd/DragSourceDragEvent", "getDropAction", "()I", "jc_awt_i", "i32", 0, 1111)
	dndA("java/awt/dnd/DragSourceDropEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;IZ)V", "jc_awt_v", "void", 3, 1112)
	dndA("java/awt/dnd/DragSourceDropEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;IZII)V", "jc_awt_v", "void", 5, 1113)
	dndA("java/awt/dnd/DragSourceDropEvent", "<init>", "(Ljava/awt/dnd/DragSourceContext;)V", "jc_awt_v", "void", 1, 1114)
	dndA("java/awt/dnd/DragSourceDropEvent", "getDropSuccess", "()Z", "jc_awt_i", "i32", 0, 1115)
	dndA("java/awt/dnd/DragSourceDropEvent", "getDropAction", "()I", "jc_awt_i", "i32", 0, 1116)
	dndA("java/awt/dnd/DropTarget", "<init>", "(Ljava/awt/Component;ILjava/awt/dnd/DropTargetListener;ZLjava/awt/datatransfer/FlavorMap;)V", "jc_awt_v", "void", 5, 1117)
	dndA("java/awt/dnd/DropTarget", "<init>", "(Ljava/awt/Component;ILjava/awt/dnd/DropTargetListener;Z)V", "jc_awt_v", "void", 4, 1118)
	dndA("java/awt/dnd/DropTarget", "<init>", "()V", "jc_awt_v", "void", 0, 1119)
	dndA("java/awt/dnd/DropTarget", "<init>", "(Ljava/awt/Component;Ljava/awt/dnd/DropTargetListener;)V", "jc_awt_v", "void", 2, 1120)
	dndA("java/awt/dnd/DropTarget", "<init>", "(Ljava/awt/Component;ILjava/awt/dnd/DropTargetListener;)V", "jc_awt_v", "void", 3, 1121)
	dndA("java/awt/dnd/DropTarget", "setComponent", "(Ljava/awt/Component;)V", "jc_awt_v", "void", 1, 1122)
	dndA("java/awt/dnd/DropTarget", "getComponent", "()Ljava/awt/Component;", "jc_awt_l", "i64", 0, 1123)
	dndA("java/awt/dnd/DropTarget", "setDefaultActions", "(I)V", "jc_awt_v", "void", 1, 1124)
	dndA("java/awt/dnd/DropTarget", "getDefaultActions", "()I", "jc_awt_i", "i32", 0, 1125)
	dndA("java/awt/dnd/DropTarget", "setActive", "(Z)V", "jc_awt_v", "void", 1, 1126)
	dndA("java/awt/dnd/DropTarget", "isActive", "()Z", "jc_awt_i", "i32", 0, 1127)
	dndA("java/awt/dnd/DropTarget", "addDropTargetListener", "(Ljava/awt/dnd/DropTargetListener;)V", "jc_awt_v", "void", 1, 1128)
	dndA("java/awt/dnd/DropTarget", "removeDropTargetListener", "(Ljava/awt/dnd/DropTargetListener;)V", "jc_awt_v", "void", 1, 1129)
	dndA("java/awt/dnd/DropTarget", "dragEnter", "(Ljava/awt/dnd/DropTargetDragEvent;)V", "jc_awt_v", "void", 1, 1130)
	dndA("java/awt/dnd/DropTarget", "dragOver", "(Ljava/awt/dnd/DropTargetDragEvent;)V", "jc_awt_v", "void", 1, 1131)
	dndA("java/awt/dnd/DropTarget", "dropActionChanged", "(Ljava/awt/dnd/DropTargetDragEvent;)V", "jc_awt_v", "void", 1, 1132)
	dndA("java/awt/dnd/DropTarget", "dragExit", "(Ljava/awt/dnd/DropTargetEvent;)V", "jc_awt_v", "void", 1, 1133)
	dndA("java/awt/dnd/DropTarget", "drop", "(Ljava/awt/dnd/DropTargetDropEvent;)V", "jc_awt_v", "void", 1, 1134)
	dndA("java/awt/dnd/DropTarget", "getFlavorMap", "()Ljava/awt/datatransfer/FlavorMap;", "jc_awt_l", "i64", 0, 1135)
	dndA("java/awt/dnd/DropTarget", "setFlavorMap", "(Ljava/awt/datatransfer/FlavorMap;)V", "jc_awt_v", "void", 1, 1136)
	dndA("java/awt/dnd/DropTarget", "addNotify", "()V", "jc_awt_v", "void", 0, 1137)
	dndA("java/awt/dnd/DropTarget", "removeNotify", "()V", "jc_awt_v", "void", 0, 1138)
	dndA("java/awt/dnd/DropTarget", "getDropTargetContext", "()Ljava/awt/dnd/DropTargetContext;", "jc_awt_l", "i64", 0, 1139)
	dndA("java/awt/dnd/DropTarget", "createDropTargetContext", "()Ljava/awt/dnd/DropTargetContext;", "jc_awt_l", "i64", 0, 1140)
	dndA("java/awt/dnd/DropTargetContext", "getDropTarget", "()Ljava/awt/dnd/DropTarget;", "jc_awt_l", "i64", 0, 1141)
	dndA("java/awt/dnd/DropTargetContext", "getComponent", "()Ljava/awt/Component;", "jc_awt_l", "i64", 0, 1142)
	dndA("java/awt/dnd/DropTargetContext", "setTargetActions", "(I)V", "jc_awt_v", "void", 1, 1143)
	dndA("java/awt/dnd/DropTargetContext", "getTargetActions", "()I", "jc_awt_i", "i32", 0, 1144)
	dndA("java/awt/dnd/DropTargetContext", "dropComplete", "(Z)V", "jc_awt_v", "void", 1, 1145)
	dndA("java/awt/dnd/DropTargetContext", "acceptDrag", "(I)V", "jc_awt_v", "void", 1, 1146)
	dndA("java/awt/dnd/DropTargetContext", "rejectDrag", "()V", "jc_awt_v", "void", 0, 1147)
	dndA("java/awt/dnd/DropTargetContext", "acceptDrop", "(I)V", "jc_awt_v", "void", 1, 1148)
	dndA("java/awt/dnd/DropTargetContext", "rejectDrop", "()V", "jc_awt_v", "void", 0, 1149)
	dndA("java/awt/dnd/DropTargetContext", "getCurrentDataFlavors", "()[Ljava/awt/datatransfer/DataFlavor;", "jc_awt_l", "i64", 0, 1150)
	dndA("java/awt/dnd/DropTargetContext", "getCurrentDataFlavorsAsList", "()Ljava/util/List;", "jc_awt_l", "i64", 0, 1151)
	dndA("java/awt/dnd/DropTargetContext", "isDataFlavorSupported", "(Ljava/awt/datatransfer/DataFlavor;)Z", "jc_awt_i", "i32", 1, 1152)
	dndA("java/awt/dnd/DropTargetContext", "getTransferable", "()Ljava/awt/datatransfer/Transferable;", "jc_awt_l", "i64", 0, 1153)
	dndA("java/awt/dnd/DropTargetContext", "createTransferableProxy", "(Ljava/awt/datatransfer/Transferable;Z)Ljava/awt/datatransfer/Transferable;", "jc_awt_l", "i64", 2, 1154)
	dndA("java/awt/dnd/DropTargetEvent", "<init>", "(Ljava/awt/dnd/DropTargetContext;)V", "jc_awt_v", "void", 1, 1155)
	dndA("java/awt/dnd/DropTargetEvent", "getDropTargetContext", "()Ljava/awt/dnd/DropTargetContext;", "jc_awt_l", "i64", 0, 1156)
	dndA("java/awt/dnd/DropTargetDragEvent", "<init>", "(Ljava/awt/dnd/DropTargetContext;Ljava/awt/Point;II)V", "jc_awt_v", "void", 4, 1157)
	dndA("java/awt/dnd/DropTargetDragEvent", "getLocation", "()Ljava/awt/Point;", "jc_awt_l", "i64", 0, 1158)
	dndA("java/awt/dnd/DropTargetDragEvent", "getCurrentDataFlavors", "()[Ljava/awt/datatransfer/DataFlavor;", "jc_awt_l", "i64", 0, 1159)
	dndA("java/awt/dnd/DropTargetDragEvent", "getCurrentDataFlavorsAsList", "()Ljava/util/List;", "jc_awt_l", "i64", 0, 1160)
	dndA("java/awt/dnd/DropTargetDragEvent", "isDataFlavorSupported", "(Ljava/awt/datatransfer/DataFlavor;)Z", "jc_awt_i", "i32", 1, 1161)
	dndA("java/awt/dnd/DropTargetDragEvent", "getSourceActions", "()I", "jc_awt_i", "i32", 0, 1162)
	dndA("java/awt/dnd/DropTargetDragEvent", "getDropAction", "()I", "jc_awt_i", "i32", 0, 1163)
	dndA("java/awt/dnd/DropTargetDragEvent", "getTransferable", "()Ljava/awt/datatransfer/Transferable;", "jc_awt_l", "i64", 0, 1164)
	dndA("java/awt/dnd/DropTargetDragEvent", "acceptDrag", "(I)V", "jc_awt_v", "void", 1, 1165)
	dndA("java/awt/dnd/DropTargetDragEvent", "rejectDrag", "()V", "jc_awt_v", "void", 0, 1166)
	dndA("java/awt/dnd/DropTargetDropEvent", "<init>", "(Ljava/awt/dnd/DropTargetContext;Ljava/awt/Point;II)V", "jc_awt_v", "void", 4, 1167)
	dndA("java/awt/dnd/DropTargetDropEvent", "<init>", "(Ljava/awt/dnd/DropTargetContext;Ljava/awt/Point;IIZ)V", "jc_awt_v", "void", 5, 1168)
	dndA("java/awt/dnd/DropTargetDropEvent", "getLocation", "()Ljava/awt/Point;", "jc_awt_l", "i64", 0, 1169)
	dndA("java/awt/dnd/DropTargetDropEvent", "getCurrentDataFlavors", "()[Ljava/awt/datatransfer/DataFlavor;", "jc_awt_l", "i64", 0, 1170)
	dndA("java/awt/dnd/DropTargetDropEvent", "getCurrentDataFlavorsAsList", "()Ljava/util/List;", "jc_awt_l", "i64", 0, 1171)
	dndA("java/awt/dnd/DropTargetDropEvent", "isDataFlavorSupported", "(Ljava/awt/datatransfer/DataFlavor;)Z", "jc_awt_i", "i32", 1, 1172)
	dndA("java/awt/dnd/DropTargetDropEvent", "getSourceActions", "()I", "jc_awt_i", "i32", 0, 1173)
	dndA("java/awt/dnd/DropTargetDropEvent", "getDropAction", "()I", "jc_awt_i", "i32", 0, 1174)
	dndA("java/awt/dnd/DropTargetDropEvent", "getTransferable", "()Ljava/awt/datatransfer/Transferable;", "jc_awt_l", "i64", 0, 1175)
	dndA("java/awt/dnd/DropTargetDropEvent", "acceptDrop", "(I)V", "jc_awt_v", "void", 1, 1176)
	dndA("java/awt/dnd/DropTargetDropEvent", "rejectDrop", "()V", "jc_awt_v", "void", 0, 1177)
	dndA("java/awt/dnd/DropTargetDropEvent", "dropComplete", "(Z)V", "jc_awt_v", "void", 1, 1178)
	dndA("java/awt/dnd/DropTargetDropEvent", "isLocalTransfer", "()Z", "jc_awt_i", "i32", 0, 1179)
	dndA("java/awt/Component", "setDropTarget", "(Ljava/awt/dnd/DropTarget;)V", "jc_awt_v", "void", 1, 1180)
	dndA("java/awt/Component", "getDropTarget", "()Ljava/awt/dnd/DropTarget;", "jc_awt_l", "i64", 0, 1181)

}

func init() {
	builtinDefs["java/awt/dnd/MouseDragGestureRecognizer"] = builtinDef{
		Name: "java/awt/dnd/MouseDragGestureRecognizer", Super: "java/awt/dnd/DragGestureRecognizer", Size: 16,
	}
	builtinIfaces["java/awt/dnd/MouseDragGestureRecognizer"] = []string{
		"java/awt/event/MouseListener", "java/awt/event/MouseMotionListener",
	}
	builtinDefs["java/awt/dnd/peer/DropTargetPeer"] = builtinDef{
		Name: "java/awt/dnd/peer/DropTargetPeer", Super: "java/lang/Object", Size: 8, IsIface: true,
		Methods: [][2]string{{"addDropTarget", "(Ljava/awt/dnd/DropTarget;)V"}, {"removeDropTarget", "(Ljava/awt/dnd/DropTarget;)V"}},
	}
	builtinDefs["java/awt/dnd/peer/DropTargetContextPeer"] = builtinDef{
		Name: "java/awt/dnd/peer/DropTargetContextPeer", Super: "java/lang/Object", Size: 8, IsIface: true,
		Methods: [][2]string{
			{"setTargetActions", "(I)V"}, {"getTargetActions", "()I"},
			{"getDropTarget", "()Ljava/awt/dnd/DropTarget;"},
			{"getTransferDataFlavors", "()[Ljava/awt/datatransfer/DataFlavor;"},
			{"getTransferable", "()Ljava/awt/datatransfer/Transferable;"},
			{"isTransferableJVMLocal", "()Z"},
			{"acceptDrag", "(I)V"}, {"rejectDrag", "()V"},
			{"acceptDrop", "(I)V"}, {"rejectDrop", "()V"},
			{"dropComplete", "(Z)V"},
		},
	}
	for _, p := range []string{"java/awt/dnd/peer/DropTargetPeer", "java/awt/dnd/peer/DropTargetContextPeer"} {
		dndReq = append(dndReq, p)
	}
	dndA("java/awt/dnd/MouseDragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;Ljava/awt/Component;ILjava/awt/dnd/DragGestureListener;)V", "jc_awt_v", "void", 4, 1051)
	dndA("java/awt/dnd/MouseDragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;Ljava/awt/Component;I)V", "jc_awt_v", "void", 3, 1052)
	dndA("java/awt/dnd/MouseDragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;Ljava/awt/Component;)V", "jc_awt_v", "void", 2, 1053)
	dndA("java/awt/dnd/MouseDragGestureRecognizer", "<init>", "(Ljava/awt/dnd/DragSource;)V", "jc_awt_v", "void", 1, 1054)
	for _, m := range [][3]interface{}{
		{"registerListeners", "()V", 0},
		{"unregisterListeners", "()V", 0},
		{"mouseClicked", "(Ljava/awt/event/MouseEvent;)V", 1},
		{"mousePressed", "(Ljava/awt/event/MouseEvent;)V", 1},
		{"mouseReleased", "(Ljava/awt/event/MouseEvent;)V", 1},
		{"mouseEntered", "(Ljava/awt/event/MouseEvent;)V", 1},
		{"mouseExited", "(Ljava/awt/event/MouseEvent;)V", 1},
		{"mouseDragged", "(Ljava/awt/event/MouseEvent;)V", 1},
		{"mouseMoved", "(Ljava/awt/event/MouseEvent;)V", 1},
	} {
		dndA("java/awt/dnd/MouseDragGestureRecognizer", m[0].(string), m[1].(string),
			"jc_awt_v", "void", m[2].(int), 1055)
	}
}
