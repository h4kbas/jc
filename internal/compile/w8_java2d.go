package compile

import "fmt"

// W8 Java2D rendering pipeline, shapes, paints, transforms and platform font
// rasterization. Runtime implementation: runtime/jc_awt.c and runtime/jc_font.c.
var java2dReq = append(append([]string{}, awtReq...), []string{
	"java/awt/AlphaComposite",
	"java/awt/BasicStroke",
	"java/awt/geom/Ellipse2D",
	"java/awt/Font",
	"java/awt/GradientPaint",
	"java/awt/Graphics2D",
	"java/awt/GraphicsEnvironment",
	"java/awt/Robot",
	"java/awt/DisplayMode",
	"java/awt/MouseInfo",
	"java/awt/PointerInfo",
	"[Ljava/awt/DisplayMode;",
	"java/awt/LinearGradientPaint",
	"java/awt/RadialGradientPaint",
	"java/awt/TexturePaint",
	"java/awt/font/FontRenderContext",
	"java/awt/geom/Arc2D",
	"java/awt/geom/Arc2D$Double",
	"java/awt/geom/Arc2D$Float",
	"java/awt/geom/Area",
	"java/awt/geom/Ellipse2D$Double",
	"java/awt/geom/Ellipse2D$Float",
	"java/awt/geom/Path2D",
	"java/awt/geom/Path2D$Double",
	"java/awt/geom/Path2D$Float",
	"java/awt/geom/RoundRectangle2D",
	"java/awt/geom/RoundRectangle2D$Double",
	"java/awt/geom/RoundRectangle2D$Float",
	"[F",
	"[Ljava/awt/Color;",
	"java/awt/MultipleGradientPaint$CycleMethod",
	"java/awt/MultipleGradientPaint",
	"java/awt/Transparency",
}...)

func java2dArgCount(desc string) int {
	n := 0
	i := 1
	for i < len(desc) && desc[i] != ')' {
		if desc[i] == '[' {
			i++
			continue
		}
		if desc[i] == 'L' {
			for i < len(desc) && desc[i] != ';' {
				i++
			}
			i++
			n++
			continue
		}
		i++
		n++
	}
	return n
}

func java2dIntrinsic(owner, name, desc, kind string, op int) *Intrinsic {
	runKind := kind
	recv := true
	if len(kind) == 2 && kind[0] == 's' {
		recv = false
		runKind = kind[1:]
	}
	sym, ret := "jc_awt_l", "i64"
	switch runKind {
	case "i":
		sym, ret = "jc_awt_i", "i32"
	case "v":
		sym, ret = "jc_awt_v", "void"
	}
	if !recv {
		switch runKind {
		case "i":
			sym = "jc_awts_i"
		case "l":
			sym = "jc_awts_l"
		case "v":
			sym = "jc_awts_v"
		}
	}
	params := make([]string, 0, 16)
	if recv {
		params = append(params, "i64")
	}
	for i := 0; i < 15; i++ {
		params = append(params, "i64")
	}
	extra := make([]string, 0, 15)
	for i := java2dArgCount(desc); i < 14; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra, fmt.Sprintf("i32 %d", op))
	return &Intrinsic{Sym: sym, Ret: ret, Params: params, Instance: recv, Recv: recv, Requires: java2dReq, Extra: extra}
}

func init() {
	for name, def := range map[string]builtinDef{"java/awt/geom/Path2D": {Name: "java/awt/geom/Path2D", Super: "java/lang/Object", Size: 16},
		"java/awt/geom/Path2D$Double":                {Name: "java/awt/geom/Path2D$Double", Super: "java/awt/geom/Path2D", Size: 16},
		"java/awt/geom/Path2D$Float":                 {Name: "java/awt/geom/Path2D$Float", Super: "java/awt/geom/Path2D", Size: 16},
		"java/awt/geom/Ellipse2D":                    {Name: "java/awt/geom/Ellipse2D", Super: "java/lang/Object", Size: 16},
		"java/awt/geom/Ellipse2D$Double":             {Name: "java/awt/geom/Ellipse2D$Double", Super: "java/awt/geom/Ellipse2D", Size: 16},
		"java/awt/geom/Ellipse2D$Float":              {Name: "java/awt/geom/Ellipse2D$Float", Super: "java/awt/geom/Ellipse2D", Size: 16},
		"java/awt/geom/RoundRectangle2D":             {Name: "java/awt/geom/RoundRectangle2D", Super: "java/lang/Object", Size: 16},
		"java/awt/geom/RoundRectangle2D$Double":      {Name: "java/awt/geom/RoundRectangle2D$Double", Super: "java/awt/geom/RoundRectangle2D", Size: 16},
		"java/awt/geom/RoundRectangle2D$Float":       {Name: "java/awt/geom/RoundRectangle2D$Float", Super: "java/awt/geom/RoundRectangle2D", Size: 16},
		"java/awt/geom/Arc2D":                        {Name: "java/awt/geom/Arc2D", Super: "java/lang/Object", Size: 16},
		"java/awt/geom/Arc2D$Double":                 {Name: "java/awt/geom/Arc2D$Double", Super: "java/awt/geom/Arc2D", Size: 16},
		"java/awt/geom/Arc2D$Float":                  {Name: "java/awt/geom/Arc2D$Float", Super: "java/awt/geom/Arc2D", Size: 16},
		"java/awt/geom/Area":                         {Name: "java/awt/geom/Area", Super: "java/lang/Object", Size: 16},
		"java/awt/GradientPaint":                     {Name: "java/awt/GradientPaint", Super: "java/lang/Object", Size: 16},
		"java/awt/LinearGradientPaint":               {Name: "java/awt/LinearGradientPaint", Super: "java/awt/MultipleGradientPaint", Size: 16},
		"java/awt/RadialGradientPaint":               {Name: "java/awt/RadialGradientPaint", Super: "java/awt/MultipleGradientPaint", Size: 16},
		"java/awt/MultipleGradientPaint":             {Name: "java/awt/MultipleGradientPaint", Super: "java/lang/Object", Size: 16},
		"java/awt/MultipleGradientPaint$CycleMethod": {Name: "java/awt/MultipleGradientPaint$CycleMethod", Super: "java/lang/Object", Size: 16},
		"java/awt/TexturePaint":                      {Name: "java/awt/TexturePaint", Super: "java/lang/Object", Size: 16},
		"java/awt/AlphaComposite":                    {Name: "java/awt/AlphaComposite", Super: "java/lang/Object", Size: 16},
		"java/awt/Transparency":                      {Name: "java/awt/Transparency", Super: "java/lang/Object", Size: 8},
		"java/awt/Robot":                             {Name: "java/awt/Robot", Super: "java/lang/Object", Size: 16},
		"java/awt/DisplayMode":                       {Name: "java/awt/DisplayMode", Super: "java/lang/Object", Size: 16},
		"java/awt/MouseInfo":                         {Name: "java/awt/MouseInfo", Super: "java/lang/Object", Size: 8},
		"java/awt/PointerInfo":                       {Name: "java/awt/PointerInfo", Super: "java/lang/Object", Size: 24},
	} {
		builtinDefs[name] = def
	}
	for name, list := range map[string][]string{"java/awt/geom/Path2D": {"java/awt/Shape", "java/lang/Cloneable"},
		"java/awt/geom/Path2D$Double":           {"java/awt/Shape", "java/lang/Cloneable"},
		"java/awt/geom/Path2D$Float":            {"java/awt/Shape", "java/lang/Cloneable"},
		"java/awt/geom/Ellipse2D":               {"java/awt/Shape"},
		"java/awt/geom/Ellipse2D$Double":        {"java/awt/Shape"},
		"java/awt/geom/Ellipse2D$Float":         {"java/awt/Shape"},
		"java/awt/geom/RoundRectangle2D":        {"java/awt/Shape"},
		"java/awt/geom/RoundRectangle2D$Double": {"java/awt/Shape"},
		"java/awt/geom/RoundRectangle2D$Float":  {"java/awt/Shape"},
		"java/awt/geom/Arc2D":                   {"java/awt/Shape"},
		"java/awt/geom/Arc2D$Double":            {"java/awt/Shape"},
		"java/awt/geom/Arc2D$Float":             {"java/awt/Shape"},
		"java/awt/geom/Area":                    {"java/awt/Shape", "java/lang/Cloneable"},
		"java/awt/GradientPaint":                {"java/awt/Paint"},
		"java/awt/LinearGradientPaint":          {"java/awt/Paint"},
		"java/awt/RadialGradientPaint":          {"java/awt/Paint"},
		"java/awt/MultipleGradientPaint":        {"java/awt/Paint"},
		"java/awt/TexturePaint":                 {"java/awt/Paint"},
		"java/awt/AlphaComposite":               {"java/awt/Composite"},
	} {
		builtinIfaces[name] = list
	}
	for k, v := range map[string]string{
		"java/awt/geom/Path2D.WIND_EVEN_ODD":                  "lit_0",
		"java/awt/geom/Path2D.WIND_NON_ZERO":                  "lit_1",
		"java/awt/geom/Arc2D.OPEN":                            "lit_0",
		"java/awt/geom/Arc2D.CHORD":                           "lit_1",
		"java/awt/geom/Arc2D.PIE":                             "lit_2",
		"java/awt/AlphaComposite.CLEAR":                       "lit_1",
		"java/awt/AlphaComposite.SRC":                         "lit_2",
		"java/awt/AlphaComposite.SRC_OVER":                    "lit_3",
		"java/awt/AlphaComposite.DST_OVER":                    "lit_4",
		"java/awt/AlphaComposite.SRC_IN":                      "lit_5",
		"java/awt/AlphaComposite.DST_IN":                      "lit_6",
		"java/awt/AlphaComposite.SRC_OUT":                     "lit_7",
		"java/awt/AlphaComposite.DST_OUT":                     "lit_8",
		"java/awt/AlphaComposite.DST":                         "lit_9",
		"java/awt/AlphaComposite.SRC_ATOP":                    "lit_10",
		"java/awt/AlphaComposite.DST_ATOP":                    "lit_11",
		"java/awt/AlphaComposite.XOR":                         "lit_12",
		"java/awt/Transparency.OPAQUE":                        "lit_1",
		"java/awt/Transparency.BITMASK":                       "lit_2",
		"java/awt/Transparency.TRANSLUCENT":                   "lit_3",
		"java/awt/MultipleGradientPaint$CycleMethod.NO_CYCLE": "awtobj_47",
		"java/awt/MultipleGradientPaint$CycleMethod.REFLECT":  "awtobj_48",
		"java/awt/MultipleGradientPaint$CycleMethod.REPEAT":   "awtobj_49",
	} {
		staticKinds[k] = v
	}
	reg := func(owner, name, desc, kind string, op int) {
		intrinsics[awtOpKey(owner, name, desc)] = java2dIntrinsic(owner, name, desc, kind, op)
	}
	reg("java/awt/geom/Path2D$Double", "<init>", "()V", "v", 1182)
	reg("java/awt/geom/Path2D$Double", "<init>", "(I)V", "v", 1183)
	reg("java/awt/geom/Path2D$Float", "<init>", "()V", "v", 1184)
	reg("java/awt/geom/Path2D$Float", "<init>", "(I)V", "v", 1185)
	reg("java/awt/geom/Path2D$Double", "<init>", "(Ljava/awt/geom/Shape;)V", "v", 1186)
	reg("java/awt/geom/Path2D$Float", "<init>", "(Ljava/awt/geom/Shape;)V", "v", 1187)
	reg("java/awt/geom/Path2D", "moveTo", "(DD)V", "v", 1188)
	reg("java/awt/geom/Path2D", "lineTo", "(DD)V", "v", 1189)
	reg("java/awt/geom/Path2D", "quadTo", "(DDDD)V", "v", 1190)
	reg("java/awt/geom/Path2D", "curveTo", "(DDDDDD)V", "v", 1191)
	reg("java/awt/geom/Path2D", "closePath", "()V", "v", 1192)
	reg("java/awt/geom/Path2D", "reset", "()V", "v", 1193)
	reg("java/awt/geom/Path2D", "getCurrentPoint", "()Ljava/awt/geom/Point2D;", "l", 1194)
	reg("java/awt/geom/Path2D", "getWindingRule", "()I", "i", 1195)
	reg("java/awt/geom/Path2D", "setWindingRule", "(I)V", "v", 1196)
	reg("java/awt/geom/Path2D", "contains", "(DD)Z", "i", 1197)
	reg("java/awt/geom/Path2D", "contains", "(Ljava/awt/geom/Point2D;)Z", "i", 1198)
	reg("java/awt/geom/Path2D", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 1199)
	reg("java/awt/geom/Path2D", "getBounds", "()Ljava/awt/Rectangle;", "l", 1200)
	reg("java/awt/geom/Path2D", "transform", "(Ljava/awt/geom/AffineTransform;)V", "v", 1201)
	reg("java/awt/geom/Path2D$Double", "moveTo", "(DD)V", "v", 1202)
	reg("java/awt/geom/Path2D$Double", "lineTo", "(DD)V", "v", 1203)
	reg("java/awt/geom/Path2D$Double", "quadTo", "(DDDD)V", "v", 1204)
	reg("java/awt/geom/Path2D$Double", "curveTo", "(DDDDDD)V", "v", 1205)
	reg("java/awt/geom/Path2D$Double", "closePath", "()V", "v", 1206)
	reg("java/awt/geom/Path2D$Double", "reset", "()V", "v", 1207)
	reg("java/awt/geom/Path2D$Double", "getCurrentPoint", "()Ljava/awt/geom/Point2D;", "l", 1208)
	reg("java/awt/geom/Path2D$Double", "getWindingRule", "()I", "i", 1209)
	reg("java/awt/geom/Path2D$Double", "setWindingRule", "(I)V", "v", 1210)
	reg("java/awt/geom/Path2D$Double", "contains", "(DD)Z", "i", 1211)
	reg("java/awt/geom/Path2D$Double", "contains", "(Ljava/awt/geom/Point2D;)Z", "i", 1212)
	reg("java/awt/geom/Path2D$Double", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 1213)
	reg("java/awt/geom/Path2D$Double", "getBounds", "()Ljava/awt/Rectangle;", "l", 1214)
	reg("java/awt/geom/Path2D$Double", "transform", "(Ljava/awt/geom/AffineTransform;)V", "v", 1215)
	reg("java/awt/geom/Path2D$Float", "moveTo", "(DD)V", "v", 1216)
	reg("java/awt/geom/Path2D$Float", "lineTo", "(DD)V", "v", 1217)
	reg("java/awt/geom/Path2D$Float", "quadTo", "(DDDD)V", "v", 1218)
	reg("java/awt/geom/Path2D$Float", "curveTo", "(DDDDDD)V", "v", 1219)
	reg("java/awt/geom/Path2D$Float", "closePath", "()V", "v", 1220)
	reg("java/awt/geom/Path2D$Float", "reset", "()V", "v", 1221)
	reg("java/awt/geom/Path2D$Float", "getCurrentPoint", "()Ljava/awt/geom/Point2D;", "l", 1222)
	reg("java/awt/geom/Path2D$Float", "getWindingRule", "()I", "i", 1223)
	reg("java/awt/geom/Path2D$Float", "setWindingRule", "(I)V", "v", 1224)
	reg("java/awt/geom/Path2D$Float", "contains", "(DD)Z", "i", 1225)
	reg("java/awt/geom/Path2D$Float", "contains", "(Ljava/awt/geom/Point2D;)Z", "i", 1226)
	reg("java/awt/geom/Path2D$Float", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 1227)
	reg("java/awt/geom/Path2D$Float", "getBounds", "()Ljava/awt/Rectangle;", "l", 1228)
	reg("java/awt/geom/Path2D$Float", "transform", "(Ljava/awt/geom/AffineTransform;)V", "v", 1229)
	reg("java/awt/geom/Ellipse2D$Double", "<init>", "(DDDD)V", "v", 1230)
	reg("java/awt/geom/Ellipse2D$Double", "<init>", "()V", "v", 1231)
	reg("java/awt/geom/Ellipse2D$Float", "<init>", "(FFFF)V", "v", 1232)
	reg("java/awt/geom/Ellipse2D$Float", "<init>", "()V", "v", 1233)
	reg("java/awt/geom/RoundRectangle2D$Double", "<init>", "(DDDDDD)V", "v", 1234)
	reg("java/awt/geom/RoundRectangle2D$Double", "<init>", "()V", "v", 1235)
	reg("java/awt/geom/RoundRectangle2D$Float", "<init>", "(FFFFFF)V", "v", 1236)
	reg("java/awt/geom/RoundRectangle2D$Float", "<init>", "()V", "v", 1237)
	reg("java/awt/geom/RoundRectangle2D", "getArcWidth", "()D", "l", 1238)
	reg("java/awt/geom/RoundRectangle2D", "getArcHeight", "()D", "l", 1239)
	reg("java/awt/geom/RoundRectangle2D$Double", "getArcWidth", "()D", "l", 1240)
	reg("java/awt/geom/RoundRectangle2D$Double", "getArcHeight", "()D", "l", 1241)
	reg("java/awt/geom/RoundRectangle2D$Float", "getArcWidth", "()D", "l", 1242)
	reg("java/awt/geom/RoundRectangle2D$Float", "getArcHeight", "()D", "l", 1243)
	reg("java/awt/geom/Arc2D$Double", "<init>", "(DDDDDDI)V", "v", 1244)
	reg("java/awt/geom/Arc2D$Double", "<init>", "()V", "v", 1245)
	reg("java/awt/geom/Arc2D$Double", "<init>", "(IIIIIII)V", "v", 1246)
	reg("java/awt/geom/Arc2D$Float", "<init>", "(FFFFFFI)V", "v", 1247)
	reg("java/awt/geom/Arc2D$Float", "<init>", "()V", "v", 1248)
	reg("java/awt/geom/Arc2D", "getAngleStart", "()D", "l", 1249)
	reg("java/awt/geom/Arc2D", "getAngleExtent", "()D", "l", 1250)
	reg("java/awt/geom/Arc2D", "getArcType", "()I", "i", 1251)
	reg("java/awt/geom/Arc2D$Double", "getAngleStart", "()D", "l", 1252)
	reg("java/awt/geom/Arc2D$Double", "getAngleExtent", "()D", "l", 1253)
	reg("java/awt/geom/Arc2D$Double", "getArcType", "()I", "i", 1254)
	reg("java/awt/geom/Arc2D$Float", "getAngleStart", "()D", "l", 1255)
	reg("java/awt/geom/Arc2D$Float", "getAngleExtent", "()D", "l", 1256)
	reg("java/awt/geom/Arc2D$Float", "getArcType", "()I", "i", 1257)
	reg("java/awt/geom/Area", "<init>", "(Ljava/awt/geom/Shape;)V", "v", 1258)
	reg("java/awt/geom/Area", "contains", "(DD)Z", "i", 1259)
	reg("java/awt/geom/Area", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 1260)
	reg("java/awt/geom/Area", "isEmpty", "()Z", "i", 1261)
	reg("java/awt/geom/Area", "transform", "(Ljava/awt/geom/AffineTransform;)V", "v", 1262)
	reg("java/awt/GradientPaint", "<init>", "(FFLjava/awt/Color;FFLjava/awt/Color;)V", "v", 1263)
	reg("java/awt/GradientPaint", "<init>", "(FFLjava/awt/Color;FFLjava/awt/Color;Z)V", "v", 1264)
	reg("java/awt/GradientPaint", "getPoint1", "()Ljava/awt/geom/Point2D;", "l", 1265)
	reg("java/awt/GradientPaint", "getPoint2", "()Ljava/awt/geom/Point2D;", "l", 1266)
	reg("java/awt/GradientPaint", "getColor1", "()Ljava/awt/Color;", "l", 1267)
	reg("java/awt/GradientPaint", "getColor2", "()Ljava/awt/Color;", "l", 1268)
	reg("java/awt/GradientPaint", "isCyclic", "()Z", "i", 1269)
	reg("java/awt/LinearGradientPaint", "<init>", "(FFFF[F[Ljava/awt/Color;)V", "v", 1270)
	reg("java/awt/LinearGradientPaint", "<init>", "(FFFF[F[Ljava/awt/Color;Ljava/awt/MultipleGradientPaint$CycleMethod;)V", "v", 1271)
	reg("java/awt/LinearGradientPaint", "<init>", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;[F[Ljava/awt/Color;)V", "v", 1272)
	reg("java/awt/LinearGradientPaint", "getStartPoint", "()Ljava/awt/geom/Point2D;", "l", 1273)
	reg("java/awt/LinearGradientPaint", "getEndPoint", "()Ljava/awt/geom/Point2D;", "l", 1274)
	reg("java/awt/LinearGradientPaint", "getFractions", "()[F", "l", 1275)
	reg("java/awt/LinearGradientPaint", "getColors", "()[Ljava/awt/Color;", "l", 1276)
	reg("java/awt/LinearGradientPaint", "getCycleMethod", "()Ljava/awt/MultipleGradientPaint$CycleMethod;", "l", 1277)
	reg("java/awt/RadialGradientPaint", "<init>", "(FFF[F[Ljava/awt/Color;)V", "v", 1278)
	reg("java/awt/RadialGradientPaint", "<init>", "(Ljava/awt/geom/Point2D;F[F[Ljava/awt/Color;)V", "v", 1279)
	reg("java/awt/RadialGradientPaint", "getCenterPoint", "()Ljava/awt/geom/Point2D;", "l", 1280)
	reg("java/awt/RadialGradientPaint", "getRadius", "()F", "l", 1281)
	reg("java/awt/RadialGradientPaint", "getFractions", "()[F", "l", 1282)
	reg("java/awt/RadialGradientPaint", "getColors", "()[Ljava/awt/Color;", "l", 1283)
	reg("java/awt/TexturePaint", "<init>", "(Ljava/awt/image/BufferedImage;Ljava/awt/geom/Rectangle2D;)V", "v", 1284)
	reg("java/awt/TexturePaint", "getImage", "()Ljava/awt/image/BufferedImage;", "l", 1285)
	reg("java/awt/TexturePaint", "getAnchorRect", "()Ljava/awt/geom/Rectangle2D;", "l", 1286)
	reg("java/awt/AlphaComposite", "getInstance", "(I)Ljava/awt/AlphaComposite;", "sl", 1287)
	reg("java/awt/AlphaComposite", "getInstance", "(IF)Ljava/awt/AlphaComposite;", "sl", 1288)
	reg("java/awt/AlphaComposite", "getRule", "()I", "i", 1289)
	reg("java/awt/AlphaComposite", "getAlpha", "()F", "l", 1290)
	reg("java/awt/AlphaComposite", "equals", "(Ljava/lang/Object;)Z", "i", 1291)
	reg("java/awt/AlphaComposite", "hashCode", "()I", "i", 1292)
	reg("java/awt/AlphaComposite", "derive", "(IF)Ljava/awt/AlphaComposite;", "l", 1293)
	reg("java/awt/BasicStroke", "<init>", "(FIIF[FF)V", "v", 1294)
	reg("java/awt/BasicStroke", "getMiterLimit", "()F", "l", 1295)
	reg("java/awt/BasicStroke", "getDashArray", "()[F", "l", 1296)
	reg("java/awt/BasicStroke", "getDashPhase", "()F", "l", 1297)
	reg("java/awt/Graphics2D", "setBackground", "(Ljava/awt/Color;)V", "v", 1298)
	reg("java/awt/Graphics2D", "getBackground", "()Ljava/awt/Color;", "l", 1299)
	reg("java/awt/Graphics2D", "drawImage", "(Ljava/awt/Image;Ljava/awt/geom/AffineTransform;Ljava/awt/image/ImageObserver;)Z", "i", 1300)
	reg("java/awt/Graphics2D", "hit", "(Ljava/awt/geom/Rectangle2D;Ljava/awt/Shape;Z)Z", "i", 1301)
	reg("java/awt/Font", "getStringBounds", "(Ljava/lang/String;Ljava/awt/font/FontRenderContext;)Ljava/awt/geom/Rectangle2D;", "l", 1302)
	reg("java/awt/Font", "getStringBounds", "([CIILjava/awt/font/FontRenderContext;)Ljava/awt/geom/Rectangle2D;", "l", 1303)
	reg("java/awt/Font", "getMaxCharBounds", "(Ljava/awt/font/FontRenderContext;)Ljava/awt/geom/Rectangle2D;", "l", 1304)
	reg("java/awt/Font", "getNumGlyphs", "()I", "i", 1305)
	reg("java/awt/Font", "getMissingGlyphCode", "()I", "i", 1306)
	reg("java/awt/Font", "getTransform", "()Ljava/awt/geom/AffineTransform;", "l", 1307)
	reg("java/awt/font/FontRenderContext", "equals", "(Ljava/lang/Object;)Z", "i", 1308)
	reg("java/awt/font/FontRenderContext", "hashCode", "()I", "i", 1309)
	reg("java/awt/GraphicsEnvironment", "getAvailableFontFamilyNames", "(Ljava/util/Locale;)[Ljava/lang/String;", "sl", 1310)
	reg("java/awt/Robot", "<init>", "()V", "v", 2237)
	reg("java/awt/Robot", "<init>", "(Ljava/awt/GraphicsDevice;)V", "v", 2238)
	reg("java/awt/Robot", "mouseMove", "(II)V", "v", 2239)
	reg("java/awt/Robot", "mousePress", "(I)V", "v", 2240)
	reg("java/awt/Robot", "mouseRelease", "(I)V", "v", 2241)
	reg("java/awt/Robot", "keyPress", "(I)V", "v", 2242)
	reg("java/awt/Robot", "keyRelease", "(I)V", "v", 2243)
	reg("java/awt/Robot", "mouseWheel", "(I)V", "v", 2244)
	reg("java/awt/Robot", "createScreenCapture", "(Ljava/awt/Rectangle;)Ljava/awt/image/BufferedImage;", "l", 2245)
	reg("java/awt/Robot", "getPixelColor", "(II)Ljava/awt/Color;", "l", 2246)
	reg("java/awt/Robot", "delay", "(I)V", "v", 2247)
	reg("java/awt/Robot", "setAutoDelay", "(I)V", "v", 2248)
	reg("java/awt/Robot", "setAutoWaitForIdle", "(Z)V", "v", 2249)
	reg("java/awt/Robot", "waitForIdle", "()V", "v", 2250)
	reg("java/awt/Robot", "getAutoDelay", "()I", "i", 2251)
	reg("java/awt/Robot", "isAutoWaitForIdle", "()Z", "i", 2252)
	reg("java/awt/DisplayMode", "<init>", "(IIII)V", "v", 2253)
	reg("java/awt/DisplayMode", "getWidth", "()I", "i", 2254)
	reg("java/awt/DisplayMode", "getHeight", "()I", "i", 2255)
	reg("java/awt/DisplayMode", "getRefreshRate", "()I", "i", 2256)
	reg("java/awt/DisplayMode", "getBitDepth", "()I", "i", 2257)
	reg("java/awt/GraphicsDevice", "getDisplayMode", "()Ljava/awt/DisplayMode;", "l", 2258)
	reg("java/awt/GraphicsDevice", "getAvailableDisplayModes", "()[Ljava/awt/DisplayMode;", "l", 2259)
	reg("java/awt/MouseInfo", "getPointerInfo", "()Ljava/awt/PointerInfo;", "sl", 2260)
	reg("java/awt/MouseInfo", "getNumberOfButtons", "()I", "si", 2261)
	reg("java/awt/PointerInfo", "<init>", "(Ljava/awt/GraphicsDevice;Ljava/awt/Point;I)V", "v", 2262)
	reg("java/awt/PointerInfo", "getLocation", "()Ljava/awt/Point;", "l", 2263)
	reg("java/awt/PointerInfo", "getDevice", "()Ljava/awt/GraphicsDevice;", "l", 2264)
	reg("java/awt/geom/Ellipse2D", "getX", "()D", "l", 224)
	reg("java/awt/geom/Ellipse2D$Double", "getX", "()D", "l", 224)
	reg("java/awt/geom/Ellipse2D$Float", "getX", "()D", "l", 224)
	reg("java/awt/geom/Ellipse2D", "getY", "()D", "l", 225)
	reg("java/awt/geom/Ellipse2D$Double", "getY", "()D", "l", 225)
	reg("java/awt/geom/Ellipse2D$Float", "getY", "()D", "l", 225)
	reg("java/awt/geom/Ellipse2D", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/Ellipse2D$Double", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/Ellipse2D$Float", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/Ellipse2D", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/Ellipse2D$Double", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/Ellipse2D$Float", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/Ellipse2D", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/Ellipse2D$Double", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/Ellipse2D$Float", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/Ellipse2D", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/Ellipse2D$Double", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/Ellipse2D$Float", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/Ellipse2D", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/Ellipse2D$Double", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/Ellipse2D$Float", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/Ellipse2D", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/Ellipse2D$Double", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/Ellipse2D$Float", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/Ellipse2D$Double", "getX", "()D", "l", 234)
	reg("java/awt/geom/Ellipse2D$Double", "getY", "()D", "l", 235)
	reg("java/awt/geom/Ellipse2D$Double", "getWidth", "()D", "l", 236)
	reg("java/awt/geom/Ellipse2D$Double", "getHeight", "()D", "l", 237)
	reg("java/awt/geom/Ellipse2D$Float", "getX", "()D", "l", 234)
	reg("java/awt/geom/Ellipse2D$Float", "getY", "()D", "l", 235)
	reg("java/awt/geom/Ellipse2D$Float", "getWidth", "()D", "l", 236)
	reg("java/awt/geom/Ellipse2D$Float", "getHeight", "()D", "l", 237)
	reg("java/awt/geom/RoundRectangle2D", "getX", "()D", "l", 224)
	reg("java/awt/geom/RoundRectangle2D$Double", "getX", "()D", "l", 224)
	reg("java/awt/geom/RoundRectangle2D$Float", "getX", "()D", "l", 224)
	reg("java/awt/geom/RoundRectangle2D", "getY", "()D", "l", 225)
	reg("java/awt/geom/RoundRectangle2D$Double", "getY", "()D", "l", 225)
	reg("java/awt/geom/RoundRectangle2D$Float", "getY", "()D", "l", 225)
	reg("java/awt/geom/RoundRectangle2D", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/RoundRectangle2D$Double", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/RoundRectangle2D$Float", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/RoundRectangle2D", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/RoundRectangle2D$Double", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/RoundRectangle2D$Float", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/RoundRectangle2D", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/RoundRectangle2D$Double", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/RoundRectangle2D$Float", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/RoundRectangle2D", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/RoundRectangle2D$Double", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/RoundRectangle2D$Float", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/RoundRectangle2D", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/RoundRectangle2D$Double", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/RoundRectangle2D$Float", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/RoundRectangle2D", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/RoundRectangle2D$Double", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/RoundRectangle2D$Float", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/RoundRectangle2D$Double", "getX", "()D", "l", 234)
	reg("java/awt/geom/RoundRectangle2D$Double", "getY", "()D", "l", 235)
	reg("java/awt/geom/RoundRectangle2D$Double", "getWidth", "()D", "l", 236)
	reg("java/awt/geom/RoundRectangle2D$Double", "getHeight", "()D", "l", 237)
	reg("java/awt/geom/RoundRectangle2D$Float", "getX", "()D", "l", 234)
	reg("java/awt/geom/RoundRectangle2D$Float", "getY", "()D", "l", 235)
	reg("java/awt/geom/RoundRectangle2D$Float", "getWidth", "()D", "l", 236)
	reg("java/awt/geom/RoundRectangle2D$Float", "getHeight", "()D", "l", 237)
	reg("java/awt/geom/Arc2D", "getX", "()D", "l", 224)
	reg("java/awt/geom/Arc2D$Double", "getX", "()D", "l", 224)
	reg("java/awt/geom/Arc2D$Float", "getX", "()D", "l", 224)
	reg("java/awt/geom/Arc2D", "getY", "()D", "l", 225)
	reg("java/awt/geom/Arc2D$Double", "getY", "()D", "l", 225)
	reg("java/awt/geom/Arc2D$Float", "getY", "()D", "l", 225)
	reg("java/awt/geom/Arc2D", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/Arc2D$Double", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/Arc2D$Float", "getWidth", "()D", "l", 226)
	reg("java/awt/geom/Arc2D", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/Arc2D$Double", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/Arc2D$Float", "getHeight", "()D", "l", 227)
	reg("java/awt/geom/Arc2D", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/Arc2D$Double", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/Arc2D$Float", "getBounds2D", "()Ljava/awt/geom/Rectangle2D;", "l", 228)
	reg("java/awt/geom/Arc2D", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/Arc2D$Double", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/Arc2D$Float", "getBounds", "()Ljava/awt/Rectangle;", "l", 229)
	reg("java/awt/geom/Arc2D", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/Arc2D$Double", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/Arc2D$Float", "contains", "(DD)Z", "i", 230)
	reg("java/awt/geom/Arc2D", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/Arc2D$Double", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/Arc2D$Float", "intersects", "(DDDD)Z", "i", 231)
	reg("java/awt/geom/Arc2D$Double", "getX", "()D", "l", 234)
	reg("java/awt/geom/Arc2D$Double", "getY", "()D", "l", 235)
	reg("java/awt/geom/Arc2D$Double", "getWidth", "()D", "l", 236)
	reg("java/awt/geom/Arc2D$Double", "getHeight", "()D", "l", 237)
	reg("java/awt/geom/Arc2D$Float", "getX", "()D", "l", 234)
	reg("java/awt/geom/Arc2D$Float", "getY", "()D", "l", 235)
	reg("java/awt/geom/Arc2D$Float", "getWidth", "()D", "l", 236)
	reg("java/awt/geom/Arc2D$Float", "getHeight", "()D", "l", 237)
	reg("java/awt/BasicStroke", "<init>", "(FII)V", "v", 1311)
	reg("java/awt/LinearGradientPaint", "<init>", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;[F[Ljava/awt/Color;Ljava/awt/MultipleGradientPaint$CycleMethod;)V", "v", 1312)
	reg("java/awt/Graphics2D", "drawString", "(Ljava/lang/String;FF)V", "v", 1313)

}
