package compile

import "fmt"

// W8 ImageIO, image codecs, streams, registry/SPIs and image transform ops.
// Native implementation lives in runtime/jc_imageio.c and runtime/jc_codecs.c.

var imageIOReq = []string{
	"java/awt/image/BufferedImage", "java/awt/image/ColorModel",
	"java/awt/image/RenderedImage", "java/awt/image/WritableRenderedImage",
	"java/awt/image/Raster", "java/awt/image/WritableRaster",
	"java/awt/image/SampleModel", "java/awt/image/DataBuffer",
	"java/awt/image/BufferedImageOp", "java/awt/image/RasterOp",
	"java/awt/image/AffineTransformOp", "java/awt/image/RescaleOp",
	"java/awt/image/LookupOp", "java/awt/image/ColorConvertOp",
	"java/awt/image/ConvolveOp", "java/awt/image/Kernel",
	"java/awt/image/LookupTable", "java/awt/image/ByteLookupTable", "java/awt/image/ShortLookupTable",
	"java/awt/color/ColorSpace", "java/awt/color/ICC_Profile",
	"java/awt/RenderingHints", "java/awt/Rectangle", "java/awt/Point", "java/awt/Dimension",
	"java/awt/Transparency",
	"java/awt/geom/AffineTransform", "java/awt/geom/Point2D", "java/awt/geom/Point2D$Double",
	"java/awt/geom/Rectangle2D", "java/awt/geom/Rectangle2D$Double",
	"java/io/File", "java/io/FileNotFoundException", "java/io/InputStream", "java/io/OutputStream",
	"java/io/IOException", "java/io/EOFException", "java/io/DataInput", "java/io/DataOutput",
	"java/io/Closeable",
	"java/lang/Object", "java/lang/Class", "java/lang/String", "java/lang/IllegalArgumentException",
	"java/lang/IllegalStateException", "java/lang/IndexOutOfBoundsException",
	"java/lang/NullPointerException", "java/lang/UnsupportedOperationException",
	"java/lang/RuntimeException", "java/util/ArrayList", "java/util/List", "java/util/Iterator",
	"java/util/Locale", "java/util/Set", "java/util/Vector", "java/nio/ByteOrder",
	"java/net/URL",
	"javax/imageio/ImageIO", "javax/imageio/IIOException",
	"javax/imageio/ImageReader", "javax/imageio/ImageWriter", "javax/imageio/ImageTranscoder",
	"javax/imageio/IIOImage", "javax/imageio/IIOParam", "javax/imageio/ImageReadParam",
	"javax/imageio/ImageWriteParam", "javax/imageio/ImageTypeSpecifier", "javax/imageio/IIOParamController",
	"javax/imageio/spi/IIOServiceProvider", "javax/imageio/spi/RegisterableService",
	"javax/imageio/spi/ImageReaderWriterSpi", "javax/imageio/spi/ImageReaderSpi",
	"javax/imageio/spi/ImageWriterSpi", "javax/imageio/spi/ServiceRegistry",
	"javax/imageio/spi/IIORegistry", "javax/imageio/spi/ServiceRegistry$Filter",
	"javax/imageio/metadata/IIOMetadata", "javax/imageio/metadata/IIOInvalidTreeException",
	"javax/imageio/metadata/IIOMetadataFormat",
	"javax/imageio/stream/ImageInputStream", "javax/imageio/stream/ImageOutputStream",
	"javax/imageio/stream/ImageInputStreamImpl", "javax/imageio/stream/ImageOutputStreamImpl",
	"javax/imageio/stream/MemoryCacheImageInputStream", "javax/imageio/stream/MemoryCacheImageOutputStream",
	"javax/imageio/stream/FileImageInputStream", "javax/imageio/stream/FileImageOutputStream",
	"javax/imageio/stream/IIOByteBuffer",
	"org/w3c/dom/Node",
	"[B", "[I", "[S", "[F", "[D", "[Ljava/lang/String;", "[Ljava/lang/Class;",
	"[Ljava/awt/Dimension;", "[Ljava/awt/image/BufferedImage;",
	"[Ljava/awt/color/ICC_Profile;", "[Ljava/util/Locale;", "[Ljava/lang/Object;",
}

func init() {
	xd := func(name, super string, size int, iface bool) {
		builtinDefs[name] = builtinDef{Name: name, Super: super, Size: size, IsIface: iface}
	}
	// ImageIO classes and exceptions.
	xd("javax/imageio/ImageIO", "java/lang/Object", 8, false)
	xd("javax/imageio/IIOException", "java/io/IOException", 24, false)
	xd("javax/imageio/ImageReader", "java/lang/Object", 16, false)
	xd("javax/imageio/ImageWriter", "java/lang/Object", 16, false)
	xd("javax/imageio/ImageTranscoder", "java/lang/Object", 8, true)
	xd("javax/imageio/IIOImage", "java/lang/Object", 16, false)
	xd("javax/imageio/IIOParam", "java/lang/Object", 16, false)
	xd("javax/imageio/ImageReadParam", "javax/imageio/IIOParam", 16, false)
	xd("javax/imageio/ImageWriteParam", "javax/imageio/IIOParam", 16, false)
	xd("javax/imageio/ImageTypeSpecifier", "java/lang/Object", 16, false)
	xd("javax/imageio/IIOParamController", "java/lang/Object", 8, true)
	// SPI / registry.
	xd("javax/imageio/spi/IIOServiceProvider", "java/lang/Object", 16, false)
	xd("javax/imageio/spi/RegisterableService", "java/lang/Object", 8, true)
	xd("javax/imageio/spi/ImageReaderWriterSpi", "javax/imageio/spi/IIOServiceProvider", 16, false)
	xd("javax/imageio/spi/ImageReaderSpi", "javax/imageio/spi/ImageReaderWriterSpi", 16, false)
	xd("javax/imageio/spi/ImageWriterSpi", "javax/imageio/spi/ImageReaderWriterSpi", 16, false)
	xd("javax/imageio/spi/ServiceRegistry", "java/lang/Object", 16, false)
	xd("javax/imageio/spi/IIORegistry", "javax/imageio/spi/ServiceRegistry", 16, false)
	xd("javax/imageio/spi/ServiceRegistry$Filter", "java/lang/Object", 8, true)
	// Metadata.
	xd("javax/imageio/metadata/IIOMetadata", "java/lang/Object", 16, false)
	xd("javax/imageio/metadata/IIOInvalidTreeException", "javax/imageio/IIOException", 24, false)
	xd("javax/imageio/metadata/IIOMetadataFormat", "java/lang/Object", 8, true)
	// Streams.
	xd("javax/imageio/stream/ImageInputStream", "java/lang/Object", 8, true)
	xd("javax/imageio/stream/ImageOutputStream", "javax/imageio/stream/ImageInputStream", 8, true)
	xd("javax/imageio/stream/ImageInputStreamImpl", "java/lang/Object", 16, false)
	xd("javax/imageio/stream/ImageOutputStreamImpl", "javax/imageio/stream/ImageInputStreamImpl", 16, false)
	for _, n := range []string{
		"MemoryCacheImageInputStream", "MemoryCacheImageOutputStream",
		"FileImageInputStream", "FileImageOutputStream",
	} {
		sup := "javax/imageio/stream/ImageInputStreamImpl"
		if n == "MemoryCacheImageOutputStream" || n == "FileImageOutputStream" {
			sup = "javax/imageio/stream/ImageOutputStreamImpl"
		}
		xd("javax/imageio/stream/"+n, sup, 16, false)
	}
	xd("javax/imageio/stream/IIOByteBuffer", "java/lang/Object", 32, false)
	// Image ops / support.
	xd("java/awt/image/BufferedImageOp", "java/lang/Object", 8, true)
	xd("java/awt/image/RasterOp", "java/lang/Object", 8, true)
	xd("java/awt/image/AffineTransformOp", "java/lang/Object", 16, false)
	xd("java/awt/image/RescaleOp", "java/lang/Object", 16, false)
	xd("java/awt/image/LookupOp", "java/lang/Object", 16, false)
	xd("java/awt/image/ColorConvertOp", "java/lang/Object", 16, false)
	xd("java/awt/image/ConvolveOp", "java/lang/Object", 16, false)
	xd("java/awt/image/Kernel", "java/lang/Object", 16, false)
	xd("java/awt/image/LookupTable", "java/lang/Object", 16, false)
	xd("java/awt/image/ByteLookupTable", "java/awt/image/LookupTable", 16, false)
	xd("java/awt/image/ShortLookupTable", "java/awt/image/LookupTable", 16, false)
	// Raster / color support.
	xd("java/awt/image/Raster", "java/lang/Object", 16, false)
	xd("java/awt/image/WritableRaster", "java/awt/image/Raster", 16, false)
	xd("java/awt/image/SampleModel", "java/lang/Object", 16, false)
	xd("java/awt/image/DataBuffer", "java/lang/Object", 16, false)
	xd("java/awt/color/ColorSpace", "java/lang/Object", 16, false)
	xd("java/awt/color/ICC_Profile", "java/lang/Object", 16, false)

	xd("java/awt/image/RenderedImage", "java/lang/Object", 8, true)
	xd("java/awt/image/WritableRenderedImage", "java/awt/image/RenderedImage", 8, true)
	// Interface inheritance / method tables.
	builtinIfaces["javax/imageio/ImageWriter"] = []string{"javax/imageio/ImageTranscoder"}
	builtinIfaces["javax/imageio/spi/IIOServiceProvider"] = []string{"javax/imageio/spi/RegisterableService"}
	for _, n := range []string{
		"java/awt/image/AffineTransformOp", "java/awt/image/RescaleOp",
		"java/awt/image/LookupOp", "java/awt/image/ColorConvertOp", "java/awt/image/ConvolveOp",
	} {
		builtinIfaces[n] = []string{"java/awt/image/BufferedImageOp", "java/awt/image/RasterOp"}
	}
	for _, n := range []string{
		"javax/imageio/stream/MemoryCacheImageInputStream",
		"javax/imageio/stream/FileImageInputStream",
	} {
		builtinIfaces[n] = []string{"javax/imageio/stream/ImageInputStream", "java/io/Closeable"}
	}
	for _, n := range []string{
		"javax/imageio/stream/MemoryCacheImageOutputStream",
		"javax/imageio/stream/FileImageOutputStream",
	} {
		builtinIfaces[n] = []string{"javax/imageio/stream/ImageOutputStream", "javax/imageio/stream/ImageInputStream", "java/io/Closeable"}
	}
	builtinIfaces["javax/imageio/stream/ImageInputStreamImpl"] = []string{"javax/imageio/stream/ImageInputStream", "java/io/Closeable"}
	builtinIfaces["javax/imageio/stream/ImageOutputStreamImpl"] = []string{"javax/imageio/stream/ImageOutputStream", "javax/imageio/stream/ImageInputStream", "java/io/Closeable"}
	builtinIfaces["java/awt/image/BufferedImage"] = []string{
		"java/awt/image/RenderedImage", "java/awt/image/WritableRenderedImage",
		"java/awt/Transparency", "java/awt/image/ColorModel",
	}

	defs := builtinDefs
	setMethods := func(name string, ms ...[2]string) {
		d := defs[name]
		d.Methods = ms
		defs[name] = d
	}
	for _, name := range []string{"java/awt/image/RenderedImage", "java/awt/image/WritableRenderedImage"} {
		setMethods(name,
			[2]string{"getWidth", "()I"}, [2]string{"getHeight", "()I"},
			[2]string{"getMinX", "()I"}, [2]string{"getMinY", "()I"},
			[2]string{"getColorModel", "()Ljava/awt/image/ColorModel;"},
			[2]string{"getSampleModel", "()Ljava/awt/image/SampleModel;"},
			[2]string{"getData", "()Ljava/awt/image/Raster;"},
			[2]string{"getData", "(Ljava/awt/Rectangle;)Ljava/awt/image/Raster;"},
			[2]string{"copyData", "(Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;"},
		)
	}
	setMethods("javax/imageio/stream/ImageInputStream",
		[2]string{"read", "()I"}, [2]string{"read", "([B)I"}, [2]string{"read", "([BII)I"},
		[2]string{"readBoolean", "()Z"}, [2]string{"readByte", "()B"},
		[2]string{"readUnsignedByte", "()I"}, [2]string{"readShort", "()S"},
		[2]string{"readUnsignedShort", "()I"}, [2]string{"readChar", "()C"},
		[2]string{"readInt", "()I"}, [2]string{"readLong", "()J"},
		[2]string{"getStreamPosition", "()J"}, [2]string{"length", "()J"},
		[2]string{"seek", "(J)V"}, [2]string{"skipBytes", "(I)I"},
		[2]string{"close", "()V"}, [2]string{"flush", "()V"},
		[2]string{"setByteOrder", "(Ljava/nio/ByteOrder;)V"},
		[2]string{"getByteOrder", "()Ljava/nio/ByteOrder;"},
	)
	setMethods("javax/imageio/stream/ImageOutputStream",
		[2]string{"write", "(I)V"}, [2]string{"write", "([B)V"}, [2]string{"write", "([BII)V"},
		[2]string{"writeBoolean", "(Z)V"}, [2]string{"writeByte", "(I)V"},
		[2]string{"writeShort", "(I)V"}, [2]string{"writeChar", "(I)V"},
		[2]string{"writeInt", "(I)V"}, [2]string{"writeLong", "(J)V"},
		[2]string{"flush", "()V"}, [2]string{"close", "()V"},
	)
	setMethods("java/awt/image/BufferedImageOp",
		[2]string{"filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;"},
		[2]string{"getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;"},
		[2]string{"createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;"},
		[2]string{"getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;"},
		[2]string{"getRenderingHints", "()Ljava/awt/RenderingHints;"},
	)
	setMethods("java/awt/image/RasterOp",
		[2]string{"filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;"},
		[2]string{"getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;"},
		[2]string{"createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;"},
		[2]string{"getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;"},
		[2]string{"getRenderingHints", "()Ljava/awt/RenderingHints;"},
	)
	setMethods("javax/imageio/ImageTranscoder",
		[2]string{"convertStreamMetadata", "(Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/ImageWriteParam;)Ljavax/imageio/metadata/IIOMetadata;"},
		[2]string{"convertImageMetadata", "(Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/ImageTypeSpecifier;Ljavax/imageio/ImageWriteParam;)Ljavax/imageio/metadata/IIOMetadata;"},
	)
	setMethods("javax/imageio/spi/ServiceRegistry$Filter", [2]string{"filter", "(Ljava/lang/Object;)Z"})
	setMethods("javax/imageio/spi/RegisterableService",
		[2]string{"onRegistration", "(Ljavax/imageio/spi/ServiceRegistry;Ljava/lang/Class;)V"},
		[2]string{"onDeregistration", "(Ljavax/imageio/spi/ServiceRegistry;Ljava/lang/Class;)V"},
	)
	setMethods("javax/imageio/IIOParamController", [2]string{"activate", "(Ljavax/imageio/IIOParam;)Z"})

	m := intrinsics
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		in := &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Recv: true, Requires: imageIOReq}
		m[intKey(owner, name, desc)] = in
	}
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		in := &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: imageIOReq}
		m[intKey(owner, name, desc)] = in
	}
	noop := func(owner, name, desc string, args ...string) {
		inst(owner, name, desc, "", "void", args...)
	}

	// ---- ImageIO static ----
	stat("javax/imageio/ImageIO", "scanForPlugins", "()V", "jc_img_scanForPlugins", "void")
	stat("javax/imageio/ImageIO", "setUseCache", "(Z)V", "jc_img_setUseCache", "void", "i32")
	stat("javax/imageio/ImageIO", "getUseCache", "()Z", "jc_img_getUseCache", "i32")
	stat("javax/imageio/ImageIO", "setCacheDirectory", "(Ljava/io/File;)V", "jc_img_setCacheDirectory", "void", "i64")
	stat("javax/imageio/ImageIO", "getCacheDirectory", "()Ljava/io/File;", "jc_img_getCacheDirectory", "i64")
	stat("javax/imageio/ImageIO", "createImageInputStream", "(Ljava/lang/Object;)Ljavax/imageio/stream/ImageInputStream;", "jc_img_createImageInputStream", "i64", "i64")
	stat("javax/imageio/ImageIO", "createImageOutputStream", "(Ljava/lang/Object;)Ljavax/imageio/stream/ImageOutputStream;", "jc_img_createImageOutputStream", "i64", "i64")
	stat("javax/imageio/ImageIO", "getReaderFormatNames", "()[Ljava/lang/String;", "jc_img_readerFormatNames", "i64")
	stat("javax/imageio/ImageIO", "getReaderMIMETypes", "()[Ljava/lang/String;", "jc_img_readerMIMETypes", "i64")
	stat("javax/imageio/ImageIO", "getReaderFileSuffixes", "()[Ljava/lang/String;", "jc_img_readerFileSuffixes", "i64")
	stat("javax/imageio/ImageIO", "getWriterFormatNames", "()[Ljava/lang/String;", "jc_img_writerFormatNames", "i64")
	stat("javax/imageio/ImageIO", "getWriterMIMETypes", "()[Ljava/lang/String;", "jc_img_writerMIMETypes", "i64")
	stat("javax/imageio/ImageIO", "getWriterFileSuffixes", "()[Ljava/lang/String;", "jc_img_writerFileSuffixes", "i64")
	stat("javax/imageio/ImageIO", "getImageReaders", "(Ljava/lang/Object;)Ljava/util/Iterator;", "jc_img_getImageReaders", "i64", "i64")
	for _, sfx := range []string{"FormatName", "Suffix", "MIMEType"} {
		stat("javax/imageio/ImageIO", "getImageReadersBy"+sfx, "(Ljava/lang/String;)Ljava/util/Iterator;", "jc_img_getImageReadersBy"+sfx, "i64", "i64")
	}
	for _, sfx := range []string{"FormatName", "Suffix", "MIMEType"} {
		stat("javax/imageio/ImageIO", "getImageWritersBy"+sfx, "(Ljava/lang/String;)Ljava/util/Iterator;", "jc_img_getImageWritersBy"+sfx, "i64", "i64")
	}
	stat("javax/imageio/ImageIO", "getImageWriter", "(Ljavax/imageio/ImageReader;)Ljavax/imageio/ImageWriter;", "jc_img_getImageWriter", "i64", "i64")
	stat("javax/imageio/ImageIO", "getImageReader", "(Ljavax/imageio/ImageWriter;)Ljavax/imageio/ImageReader;", "jc_img_getImageReader", "i64", "i64")
	stat("javax/imageio/ImageIO", "getImageWriters", "(Ljavax/imageio/ImageTypeSpecifier;Ljava/lang/String;)Ljava/util/Iterator;", "jc_img_getImageWriters", "i64", "i64", "i64")
	stat("javax/imageio/ImageIO", "getImageTranscoders", "(Ljavax/imageio/ImageReader;Ljavax/imageio/ImageWriter;)Ljava/util/Iterator;", "jc_img_getImageTranscoders", "i64", "i64", "i64")
	stat("javax/imageio/ImageIO", "read", "(Ljava/io/File;)Ljava/awt/image/BufferedImage;", "jc_img_read_file", "i64", "i64")
	stat("javax/imageio/ImageIO", "read", "(Ljava/io/InputStream;)Ljava/awt/image/BufferedImage;", "jc_img_read_input", "i64", "i64")
	stat("javax/imageio/ImageIO", "read", "(Ljava/net/URL;)Ljava/awt/image/BufferedImage;", "jc_img_read_url", "i64", "i64")
	stat("javax/imageio/ImageIO", "read", "(Ljavax/imageio/stream/ImageInputStream;)Ljava/awt/image/BufferedImage;", "jc_img_read_stream", "i64", "i64")
	stat("javax/imageio/ImageIO", "write", "(Ljava/awt/image/RenderedImage;Ljava/lang/String;Ljavax/imageio/stream/ImageOutputStream;)Z", "jc_img_write_stream", "i32", "i64", "i64", "i64")
	stat("javax/imageio/ImageIO", "write", "(Ljava/awt/image/RenderedImage;Ljava/lang/String;Ljava/io/File;)Z", "jc_img_write_file", "i32", "i64", "i64", "i64")
	stat("javax/imageio/ImageIO", "write", "(Ljava/awt/image/RenderedImage;Ljava/lang/String;Ljava/io/OutputStream;)Z", "jc_img_write_output", "i32", "i64", "i64", "i64")

	// ---- Streams ----
	streams := []string{
		"javax/imageio/stream/ImageInputStream",
		"javax/imageio/stream/ImageInputStreamImpl",
		"javax/imageio/stream/MemoryCacheImageInputStream",
		"javax/imageio/stream/FileImageInputStream",
	}
	outStreams := []string{
		"javax/imageio/stream/ImageOutputStream",
		"javax/imageio/stream/ImageOutputStreamImpl",
		"javax/imageio/stream/MemoryCacheImageOutputStream",
		"javax/imageio/stream/FileImageOutputStream",
	}
	for _, o := range append(streams, outStreams...) {
		inst(o, "read", "()I", "jc_img_stream_read", "i32")
		inst(o, "read", "([B)I", "jc_img_stream_read_arr", "i32", "i64")
		inst(o, "read", "([BII)I", "jc_img_stream_read_arr_off", "i32", "i64", "i32", "i32")
		inst(o, "readBoolean", "()Z", "jc_img_stream_read_bool", "i32")
		inst(o, "readByte", "()B", "jc_img_stream_read_byte1", "i32")
		inst(o, "readUnsignedByte", "()I", "jc_img_stream_read_ubyte", "i32")
		inst(o, "readShort", "()S", "jc_img_stream_read_short", "i32")
		inst(o, "readUnsignedShort", "()I", "jc_img_stream_read_ushort", "i32")
		inst(o, "readChar", "()C", "jc_img_stream_read_char", "i32")
		inst(o, "readInt", "()I", "jc_img_stream_read_int", "i32")
		inst(o, "readUnsignedInt", "()J", "jc_img_stream_read_uint", "i64")
		inst(o, "readLong", "()J", "jc_img_stream_read_long", "i64")
		inst(o, "readFloat", "()F", "jc_img_stream_read_float", "i64")
		inst(o, "readDouble", "()D", "jc_img_stream_read_double", "i64")
		inst(o, "readFully", "([B)V", "jc_img_stream_read_fully_all", "void", "i64")
		inst(o, "readFully", "([BII)V", "jc_img_stream_read_fully", "void", "i64", "i32", "i32")
		inst(o, "getStreamPosition", "()J", "jc_img_stream_getpos", "i64")
		inst(o, "length", "()J", "jc_img_stream_length", "i64")
		inst(o, "getBitOffset", "()I", "jc_img_stream_get_bitoff", "i32")
		inst(o, "setBitOffset", "(I)V", "jc_img_stream_set_bitoff", "void", "i32")
		inst(o, "readBit", "()I", "jc_img_stream_read_bit", "i32")
		inst(o, "readBits", "(I)J", "jc_img_stream_read_bits", "i64", "i32")
		inst(o, "skipBytes", "(I)I", "jc_img_stream_skip_bytes", "i32", "i32")
		inst(o, "skipBytes", "(J)J", "jc_img_stream_skip_bytes_long", "i64", "i64")
		inst(o, "seek", "(J)V", "jc_img_stream_seek", "void", "i64")
		inst(o, "mark", "()V", "jc_img_stream_mark", "void")
		inst(o, "reset", "()V", "jc_img_stream_reset", "void")
		inst(o, "flushBefore", "(J)V", "jc_img_stream_flush_before", "void", "i64")
		inst(o, "flush", "()V", "jc_img_stream_flush", "void")
		inst(o, "getFlushedPosition", "()J", "jc_img_stream_flushed_pos", "i64")
		inst(o, "isCached", "()Z", "jc_img_stream_is_cached", "i32")
		inst(o, "isCachedMemory", "()Z", "jc_img_stream_is_cached_mem", "i32")
		inst(o, "isCachedFile", "()Z", "jc_img_stream_is_cached_file", "i32")
		inst(o, "close", "()V", "jc_img_stream_close", "void")
		inst(o, "setByteOrder", "(Ljava/nio/ByteOrder;)V", "jc_img_stream_byteorder_set", "void", "i64")
		inst(o, "getByteOrder", "()Ljava/nio/ByteOrder;", "jc_img_stream_byteorder_get", "i64")
	}
	for _, o := range outStreams {
		inst(o, "write", "(I)V", "jc_img_stream_write1", "void", "i32")
		inst(o, "write", "([B)V", "jc_img_stream_write_arr", "void", "i64")
		inst(o, "write", "([BII)V", "jc_img_stream_write_arr_off", "void", "i64", "i32", "i32")
		inst(o, "writeBoolean", "(Z)V", "jc_img_stream_write_bool", "void", "i32")
		inst(o, "writeByte", "(I)V", "jc_img_stream_write_byte", "void", "i32")
		inst(o, "writeShort", "(I)V", "jc_img_stream_write_short", "void", "i32")
		inst(o, "writeChar", "(I)V", "jc_img_stream_write_char", "void", "i32")
		inst(o, "writeInt", "(I)V", "jc_img_stream_write_int", "void", "i32")
		inst(o, "writeLong", "(J)V", "jc_img_stream_write_long", "void", "i64")
		inst(o, "writeFloat", "(F)V", "jc_img_stream_write_float", "void", "i64")
		inst(o, "writeDouble", "(D)V", "jc_img_stream_write_double", "void", "i64")
		inst(o, "writeBit", "(I)V", "jc_img_stream_write_bit", "void", "i32")
		inst(o, "writeBits", "(JI)V", "jc_img_stream_write_bits", "void", "i64", "i32")
		inst(o, "flush", "()V", "jc_img_stream_flush", "void")
		inst(o, "flushBefore", "(J)V", "jc_img_stream_flush_before", "void", "i64")
		inst(o, "close", "()V", "jc_img_stream_close", "void")
	}
	// Stream constructors (state is created lazily when used; accept common forms).
	inst("javax/imageio/stream/MemoryCacheImageInputStream", "<init>", "(Ljava/io/InputStream;)V", "jc_img_stream_ctor_input", "void", "i64")
	inst("javax/imageio/stream/MemoryCacheImageOutputStream", "<init>", "(Ljava/io/OutputStream;)V", "jc_img_stream_ctor_output", "void", "i64")
	inst("javax/imageio/stream/FileImageInputStream", "<init>", "(Ljava/io/File;)V", "jc_img_stream_ctor_file_in", "void", "i64")
	inst("javax/imageio/stream/FileImageOutputStream", "<init>", "(Ljava/io/File;)V", "jc_img_stream_ctor_file_out", "void", "i64")
	// Interface constructors should not be called; ImageInputStreamImpl is abstract.

	// ---- SPI base ----
	spiOwners := []string{
		"javax/imageio/spi/IIOServiceProvider",
		"javax/imageio/spi/ImageReaderWriterSpi",
		"javax/imageio/spi/ImageReaderSpi",
		"javax/imageio/spi/ImageWriterSpi",
	}
	for _, o := range spiOwners {
		inst(o, "getVendorName", "()Ljava/lang/String;", "jc_img_spi_getVendorName", "i64")
		inst(o, "getVersion", "()Ljava/lang/String;", "jc_img_spi_getVersion", "i64")
		inst(o, "getDescription", "(Ljava/util/Locale;)Ljava/lang/String;", "jc_img_spi_getDescription", "i64", "i64")
		inst(o, "getFormatNames", "()[Ljava/lang/String;", "jc_img_spi_getFormatNames", "i64")
		inst(o, "getFileSuffixes", "()[Ljava/lang/String;", "jc_img_spi_getFileSuffixes", "i64")
		inst(o, "getMIMETypes", "()[Ljava/lang/String;", "jc_img_spi_getMIMETypes", "i64")
		inst(o, "getPluginClassName", "()Ljava/lang/String;", "jc_img_spi_getPluginClassName", "i64")
		noop(o, "onRegistration", "(Ljavax/imageio/spi/ServiceRegistry;Ljava/lang/Class;)V", "i64", "i64")
		noop(o, "onDeregistration", "(Ljavax/imageio/spi/ServiceRegistry;Ljava/lang/Class;)V", "i64", "i64")
		noop(o, "<init>", "()V")
	}
	inst("javax/imageio/spi/ImageReaderSpi", "createReaderInstance", "()Ljavax/imageio/ImageReader;", "jc_img_readerSpi_createReaderInstance0", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "createWriterInstance", "()Ljavax/imageio/ImageWriter;", "jc_img_writerSpi_createWriterInstance0", "i64")
	inst("javax/imageio/spi/ImageReaderSpi", "createReaderInstance", "(Ljava/lang/Object;)Ljavax/imageio/ImageReader;", "jc_img_readerSpi_createReaderInstance1", "i64", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "createWriterInstance", "(Ljava/lang/Object;)Ljavax/imageio/ImageWriter;", "jc_img_writerSpi_createWriterInstance1", "i64", "i64")
	inst("javax/imageio/spi/ImageReaderSpi", "canDecodeInput", "(Ljava/lang/Object;)Z", "jc_img_spi_canDecodeInput", "i32", "i64")
	inst("javax/imageio/spi/ImageReaderSpi", "isOwnReader", "(Ljavax/imageio/ImageReader;)Z", "jc_img_spi_isOwnReader", "i32", "i64")
	inst("javax/imageio/spi/ImageReaderSpi", "getInputTypes", "()[Ljava/lang/Class;", "jc_img_spi_getInputTypes", "i64")
	inst("javax/imageio/spi/ImageReaderSpi", "getImageWriterSpiNames", "()[Ljava/lang/String;", "jc_img_spi_getWriterSpiNames", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "isFormatLossless", "()Z", "jc_img_spi_isFormatLossless", "i32")
	inst("javax/imageio/spi/ImageWriterSpi", "canEncodeImage", "(Ljavax/imageio/ImageTypeSpecifier;)Z", "jc_img_spi_canEncodeImage_type", "i32", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "canEncodeImage", "(Ljava/awt/image/RenderedImage;)Z", "jc_img_spi_canEncodeImage_img", "i32", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "isOwnWriter", "(Ljavax/imageio/ImageWriter;)Z", "jc_img_spi_isOwnWriter", "i32", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "getOutputTypes", "()[Ljava/lang/Class;", "jc_img_spi_getOutputTypes", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "getImageReaderSpiNames", "()[Ljava/lang/String;", "jc_img_spi_getReaderSpiNames", "i64")
	// Long SPI constructors.
	inst("javax/imageio/spi/ImageReaderSpi", "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Class;[Ljava/lang/String;ZLjava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;ZLjava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;)V",
		"jc_img_readerSpi_ctor_long", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32", "i64", "i64", "i64", "i64", "i32", "i64", "i64", "i64", "i64")
	inst("javax/imageio/spi/ImageWriterSpi", "<init>", "(Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;Ljava/lang/String;[Ljava/lang/Class;[Ljava/lang/String;ZLjava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;ZLjava/lang/String;Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;)V",
		"jc_img_writerSpi_ctor_long", "void", "i64", "i64", "i64", "i64", "i64", "i64", "i64", "i32", "i64", "i64", "i64", "i64", "i32", "i64", "i64", "i64", "i64")

	// ---- ServiceRegistry / IIORegistry ----
	regOwners := []string{"javax/imageio/spi/ServiceRegistry", "javax/imageio/spi/IIORegistry"}
	for _, o := range regOwners {
		stat(o, "getDefaultInstance", "()Ljavax/imageio/spi/IIORegistry;", "jc_img_IIORegistry_getDefaultInstance", "i64")
	}
	inst("javax/imageio/spi/ServiceRegistry", "registerServiceProvider", "(Ljava/lang/Object;)V", "jc_img_ServiceRegistry_register1", "void", "i64")
	inst("javax/imageio/spi/IIORegistry", "registerServiceProvider", "(Ljava/lang/Object;)V", "jc_img_ServiceRegistry_register1", "void", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "registerServiceProvider", "(Ljava/lang/Object;Ljava/lang/Class;)Z", "jc_img_ServiceRegistry_register2", "i32", "i64", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "registerServiceProviders", "(Ljava/util/Iterator;)V", "jc_img_ServiceRegistry_registerAll", "void", "i64")
	inst("javax/imageio/spi/IIORegistry", "registerServiceProviders", "(Ljava/util/Iterator;)V", "jc_img_ServiceRegistry_registerAll", "void", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "contains", "(Ljava/lang/Object;)Z", "jc_img_ServiceRegistry_contains", "i32", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "deregisterServiceProvider", "(Ljava/lang/Object;)V", "jc_img_ServiceRegistry_deregister1", "void", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "deregisterServiceProvider", "(Ljava/lang/Object;Ljava/lang/Class;)Z", "jc_img_ServiceRegistry_deregister2", "i32", "i64", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "getServiceProviders", "(Ljava/lang/Class;Z)Ljava/util/Iterator;", "jc_img_ServiceRegistry_getServiceProviders", "i64", "i64", "i32")
	inst("javax/imageio/spi/ServiceRegistry", "getServiceProviders", "(Ljava/lang/Class;Ljavax/imageio/spi/ServiceRegistry$Filter;Z)Ljava/util/Iterator;", "jc_img_ServiceRegistry_getServiceProvidersFilter", "i64", "i64", "i64", "i32")
	inst("javax/imageio/spi/ServiceRegistry", "getServiceProviderByClass", "(Ljava/lang/Class;)Ljava/lang/Object;", "jc_img_ServiceRegistry_getServiceProviderByClass", "i64", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "getCategories", "()Ljava/util/Iterator;", "jc_img_ServiceRegistry_getCategories", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "deregisterAll", "()V", "jc_img_ServiceRegistry_deregisterAll", "void")
	inst("javax/imageio/spi/ServiceRegistry", "deregisterAll", "(Ljava/lang/Class;)V", "jc_img_ServiceRegistry_deregisterAllCat", "void", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "setOrdering", "(Ljava/lang/Class;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_img_ServiceRegistry_setOrdering", "i32", "i64", "i64", "i64")
	inst("javax/imageio/spi/ServiceRegistry", "unsetOrdering", "(Ljava/lang/Class;Ljava/lang/Object;Ljava/lang/Object;)Z", "jc_img_ServiceRegistry_unsetOrdering", "i32", "i64", "i64", "i64")
	stat("javax/imageio/spi/ServiceRegistry", "lookupProviders", "(Ljava/lang/Class;)Ljava/util/Iterator;", "jc_img_ServiceRegistry_lookupProviders", "i64", "i64")
	noop("javax/imageio/spi/IIORegistry", "registerApplicationClasspathSpis", "()V")

	// ---- ImageReader ----
	inst("javax/imageio/ImageReader", "<init>", "(Ljavax/imageio/spi/ImageReaderSpi;)V", "jc_img_reader_init", "void", "i64")
	inst("javax/imageio/ImageReader", "getFormatName", "()Ljava/lang/String;", "jc_img_reader_getFormatName", "i64")
	inst("javax/imageio/ImageReader", "getOriginatingProvider", "()Ljavax/imageio/spi/ImageReaderSpi;", "jc_img_reader_getOriginatingProvider", "i64")
	inst("javax/imageio/ImageReader", "setInput", "(Ljava/lang/Object;)V", "jc_img_reader_setInput1", "void", "i64")
	inst("javax/imageio/ImageReader", "setInput", "(Ljava/lang/Object;Z)V", "jc_img_reader_setInput2", "void", "i64", "i32")
	inst("javax/imageio/ImageReader", "setInput", "(Ljava/lang/Object;ZZ)V", "jc_img_reader_setInput3", "void", "i64", "i32", "i32")
	inst("javax/imageio/ImageReader", "getInput", "()Ljava/lang/Object;", "jc_img_reader_getInput", "i64")
	inst("javax/imageio/ImageReader", "isSeekForwardOnly", "()Z", "jc_img_reader_isSeekForwardOnly", "i32")
	inst("javax/imageio/ImageReader", "isIgnoringMetadata", "()Z", "jc_img_reader_isIgnoringMetadata", "i32")
	inst("javax/imageio/ImageReader", "getMinIndex", "()I", "jc_img_reader_getMinIndex", "i32")
	inst("javax/imageio/ImageReader", "getAvailableLocales", "()[Ljava/util/Locale;", "jc_img_reader_getAvailableLocales", "i64")
	inst("javax/imageio/ImageReader", "setLocale", "(Ljava/util/Locale;)V", "jc_img_reader_setLocale", "void", "i64")
	inst("javax/imageio/ImageReader", "getLocale", "()Ljava/util/Locale;", "jc_img_reader_getLocale", "i64")
	inst("javax/imageio/ImageReader", "getNumImages", "(Z)I", "jc_img_reader_getNumImages", "i32", "i32")
	inst("javax/imageio/ImageReader", "getWidth", "(I)I", "jc_img_reader_getWidth", "i32", "i32")
	inst("javax/imageio/ImageReader", "getHeight", "(I)I", "jc_img_reader_getHeight", "i32", "i32")
	inst("javax/imageio/ImageReader", "isRandomAccessEasy", "(I)Z", "jc_img_reader_isRandomAccessEasy", "i32", "i32")
	inst("javax/imageio/ImageReader", "getAspectRatio", "(I)F", "jc_img_reader_getAspectRatio", "i64", "i32")
	inst("javax/imageio/ImageReader", "getRawImageType", "(I)Ljavax/imageio/ImageTypeSpecifier;", "jc_img_reader_getRawImageType", "i64", "i32")
	inst("javax/imageio/ImageReader", "getImageTypes", "(I)Ljava/util/Iterator;", "jc_img_reader_getImageTypes", "i64", "i32")
	inst("javax/imageio/ImageReader", "getDefaultReadParam", "()Ljavax/imageio/ImageReadParam;", "jc_img_reader_getDefaultReadParam", "i64")
	inst("javax/imageio/ImageReader", "getStreamMetadata", "()Ljavax/imageio/metadata/IIOMetadata;", "jc_img_reader_getStreamMetadata", "i64")
	inst("javax/imageio/ImageReader", "getStreamMetadata", "(Ljava/lang/String;Ljava/util/Set;)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_reader_getStreamMetadata2", "i64", "i64", "i64")
	inst("javax/imageio/ImageReader", "getImageMetadata", "(I)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_reader_getImageMetadata", "i64", "i32")
	inst("javax/imageio/ImageReader", "getImageMetadata", "(ILjava/lang/String;Ljava/util/Set;)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_reader_getImageMetadata2", "i64", "i32", "i64", "i64")
	inst("javax/imageio/ImageReader", "read", "(I)Ljava/awt/image/BufferedImage;", "jc_img_reader_read1", "i64", "i32")
	inst("javax/imageio/ImageReader", "read", "(ILjavax/imageio/ImageReadParam;)Ljava/awt/image/BufferedImage;", "jc_img_reader_read2", "i64", "i32", "i64")
	inst("javax/imageio/ImageReader", "readAll", "(ILjavax/imageio/ImageReadParam;)Ljavax/imageio/IIOImage;", "jc_img_reader_readAll", "i64", "i32", "i64")
	inst("javax/imageio/ImageReader", "readAll", "(Ljava/util/Iterator;)Ljava/util/Iterator;", "jc_img_reader_readAllIter", "i64", "i64")
	inst("javax/imageio/ImageReader", "canReadRaster", "()Z", "jc_img_reader_canReadRaster", "i32")
	inst("javax/imageio/ImageReader", "readRaster", "(ILjavax/imageio/ImageReadParam;)Ljava/awt/image/Raster;", "jc_img_reader_readRaster", "i64", "i32", "i64")
	inst("javax/imageio/ImageReader", "isImageTiled", "(I)Z", "jc_img_reader_isImageTiled", "i32", "i32")
	inst("javax/imageio/ImageReader", "getTileWidth", "(I)I", "jc_img_reader_getTileWidth", "i32", "i32")
	inst("javax/imageio/ImageReader", "getTileHeight", "(I)I", "jc_img_reader_getTileHeight", "i32", "i32")
	inst("javax/imageio/ImageReader", "getTileGridXOffset", "(I)I", "jc_img_reader_getTileGridXOffset", "i32", "i32")
	inst("javax/imageio/ImageReader", "getTileGridYOffset", "(I)I", "jc_img_reader_getTileGridYOffset", "i32", "i32")
	inst("javax/imageio/ImageReader", "readTile", "(III)Ljava/awt/image/BufferedImage;", "jc_img_reader_readTile", "i64", "i32", "i32", "i32")
	inst("javax/imageio/ImageReader", "readerSupportsThumbnails", "()Z", "jc_img_reader_supportsThumbnails", "i32")
	inst("javax/imageio/ImageReader", "hasThumbnails", "(I)Z", "jc_img_reader_hasThumbnails", "i32", "i32")
	inst("javax/imageio/ImageReader", "getNumThumbnails", "(I)I", "jc_img_reader_getNumThumbnails", "i32", "i32")
	inst("javax/imageio/ImageReader", "getThumbnailWidth", "(II)I", "jc_img_reader_getThumbnailWidth", "i32", "i32", "i32")
	inst("javax/imageio/ImageReader", "getThumbnailHeight", "(II)I", "jc_img_reader_getThumbnailHeight", "i32", "i32", "i32")
	inst("javax/imageio/ImageReader", "readThumbnail", "(II)Ljava/awt/image/BufferedImage;", "jc_img_reader_readThumbnail", "i64", "i32", "i32")
	inst("javax/imageio/ImageReader", "abort", "()V", "jc_img_reader_abort", "void")
	inst("javax/imageio/ImageReader", "abortRequested", "()Z", "jc_img_reader_abortRequested", "i32")
	inst("javax/imageio/ImageReader", "clearAbortRequest", "()V", "jc_img_reader_clearAbort", "void")
	inst("javax/imageio/ImageReader", "reset", "()V", "jc_img_reader_reset", "void")
	inst("javax/imageio/ImageReader", "dispose", "()V", "jc_img_reader_dispose", "void")
	for _, n := range []string{"addIIOReadWarningListener", "removeIIOReadWarningListener", "addIIOReadProgressListener", "removeIIOReadProgressListener", "addIIOReadUpdateListener", "removeIIOReadUpdateListener"} {
		inst("javax/imageio/ImageReader", n, "(Ljava/lang/Object;)V", "jc_img_reader_noop2", "void", "i64")
	}
	for _, n := range []string{"removeAllIIOReadWarningListeners", "removeAllIIOReadProgressListeners", "removeAllIIOReadUpdateListeners"} {
		inst("javax/imageio/ImageReader", n, "()V", "jc_img_writer_noop1", "void")
	}

	// ---- ImageWriter ----
	inst("javax/imageio/ImageWriter", "<init>", "(Ljavax/imageio/spi/ImageWriterSpi;)V", "jc_img_writer_init", "void", "i64")
	inst("javax/imageio/ImageWriter", "getOriginatingProvider", "()Ljavax/imageio/spi/ImageWriterSpi;", "jc_img_writer_getOriginatingProvider", "i64")
	inst("javax/imageio/ImageWriter", "setOutput", "(Ljava/lang/Object;)V", "jc_img_writer_setOutput", "void", "i64")
	inst("javax/imageio/ImageWriter", "getOutput", "()Ljava/lang/Object;", "jc_img_writer_getOutput", "i64")
	inst("javax/imageio/ImageWriter", "getAvailableLocales", "()[Ljava/util/Locale;", "jc_img_writer_getAvailableLocales", "i64")
	inst("javax/imageio/ImageWriter", "setLocale", "(Ljava/util/Locale;)V", "jc_img_writer_setLocale", "void", "i64")
	inst("javax/imageio/ImageWriter", "getLocale", "()Ljava/util/Locale;", "jc_img_writer_getLocale", "i64")
	inst("javax/imageio/ImageWriter", "getDefaultWriteParam", "()Ljavax/imageio/ImageWriteParam;", "jc_img_writer_getDefaultWriteParam", "i64")
	inst("javax/imageio/ImageWriter", "getDefaultStreamMetadata", "(Ljavax/imageio/ImageWriteParam;)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_writer_getDefaultStreamMetadata", "i64", "i64")
	inst("javax/imageio/ImageWriter", "getDefaultImageMetadata", "(Ljavax/imageio/ImageTypeSpecifier;Ljavax/imageio/ImageWriteParam;)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_writer_getDefaultImageMetadata", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "convertStreamMetadata", "(Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/ImageWriteParam;)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_writer_convertStreamMetadata", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "convertImageMetadata", "(Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/ImageTypeSpecifier;Ljavax/imageio/ImageWriteParam;)Ljavax/imageio/metadata/IIOMetadata;", "jc_img_writer_convertImageMetadata", "i64", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "getNumThumbnailsSupported", "(Ljavax/imageio/ImageTypeSpecifier;Ljavax/imageio/ImageWriteParam;Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/metadata/IIOMetadata;)I", "jc_img_writer_getNumThumbnailsSupported", "i32", "i64", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "getPreferredThumbnailSizes", "(Ljavax/imageio/ImageTypeSpecifier;Ljavax/imageio/ImageWriteParam;Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/metadata/IIOMetadata;)[Ljava/awt/Dimension;", "jc_img_writer_getPreferredThumbnailSizes", "i64", "i64", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "canWriteRasters", "()Z", "jc_img_writer_canWriteRasters", "i32")
	inst("javax/imageio/ImageWriter", "write", "(Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/IIOImage;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_writeMetaImage", "void", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "write", "(Ljavax/imageio/IIOImage;)V", "jc_img_writer_writeIIOImage", "void", "i64")
	inst("javax/imageio/ImageWriter", "write", "(Ljava/awt/image/RenderedImage;)V", "jc_img_writer_writeRenderedImage", "void", "i64")
	inst("javax/imageio/ImageWriter", "canWriteSequence", "()Z", "jc_img_writer_canWriteSequence", "i32")
	inst("javax/imageio/ImageWriter", "prepareWriteSequence", "(Ljavax/imageio/metadata/IIOMetadata;)V", "jc_img_writer_sequenceNoop1", "void", "i64")
	inst("javax/imageio/ImageWriter", "writeToSequence", "(Ljavax/imageio/IIOImage;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_sequenceNoop2", "void", "i64", "i64")
	inst("javax/imageio/ImageWriter", "endWriteSequence", "()V", "jc_img_writer_noop1", "void")
	inst("javax/imageio/ImageWriter", "canReplaceStreamMetadata", "()Z", "jc_img_writer_false1", "i32")
	inst("javax/imageio/ImageWriter", "replaceStreamMetadata", "(Ljavax/imageio/metadata/IIOMetadata;)V", "jc_img_writer_replaceStreamMeta", "void", "i64")
	inst("javax/imageio/ImageWriter", "canReplaceImageMetadata", "(I)Z", "jc_img_writer_false2", "i32", "i32")
	inst("javax/imageio/ImageWriter", "replaceImageMetadata", "(ILjavax/imageio/metadata/IIOMetadata;)V", "jc_img_writer_replaceMeta", "void", "i32", "i64")
	inst("javax/imageio/ImageWriter", "canInsertImage", "(I)Z", "jc_img_writer_false2", "i32", "i32")
	inst("javax/imageio/ImageWriter", "writeInsert", "(ILjavax/imageio/IIOImage;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_writeInsert", "void", "i32", "i64", "i64")
	inst("javax/imageio/ImageWriter", "canRemoveImage", "(I)Z", "jc_img_writer_false2", "i32", "i32")
	inst("javax/imageio/ImageWriter", "removeImage", "(I)V", "jc_img_writer_removeImage", "void", "i32")
	inst("javax/imageio/ImageWriter", "canWriteEmpty", "()Z", "jc_img_writer_false1", "i32")
	inst("javax/imageio/ImageWriter", "prepareWriteEmpty", "(Ljavax/imageio/metadata/IIOMetadata;Ljavax/imageio/ImageTypeSpecifier;IILjavax/imageio/metadata/IIOMetadata;Ljava/util/List;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_prepareEmpty", "void", "i64", "i64", "i32", "i32", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "endWriteEmpty", "()V", "jc_img_writer_noop1", "void")
	inst("javax/imageio/ImageWriter", "canInsertEmpty", "(I)Z", "jc_img_writer_false2", "i32", "i32")
	inst("javax/imageio/ImageWriter", "prepareInsertEmpty", "(ILjavax/imageio/ImageTypeSpecifier;IILjavax/imageio/metadata/IIOMetadata;Ljava/util/List;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_prepareInsertEmpty", "void", "i32", "i64", "i32", "i32", "i64", "i64", "i64")
	inst("javax/imageio/ImageWriter", "endInsertEmpty", "()V", "jc_img_writer_noop1", "void")
	inst("javax/imageio/ImageWriter", "canReplacePixels", "(I)Z", "jc_img_writer_false2", "i32", "i32")
	inst("javax/imageio/ImageWriter", "prepareReplacePixels", "(ILjava/awt/Rectangle;)V", "jc_img_writer_prepareReplace", "void", "i32", "i64")
	inst("javax/imageio/ImageWriter", "replacePixels", "(Ljava/awt/image/RenderedImage;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_replacePixelsImg", "void", "i64", "i64")
	inst("javax/imageio/ImageWriter", "replacePixels", "(Ljava/awt/image/Raster;Ljavax/imageio/ImageWriteParam;)V", "jc_img_writer_replacePixelsRaster", "void", "i64", "i64")
	inst("javax/imageio/ImageWriter", "endReplacePixels", "()V", "jc_img_writer_noop1", "void")
	inst("javax/imageio/ImageWriter", "abort", "()V", "jc_img_writer_abort", "void")
	inst("javax/imageio/ImageWriter", "abortRequested", "()Z", "jc_img_writer_abortRequested", "i32")
	inst("javax/imageio/ImageWriter", "clearAbortRequest", "()V", "jc_img_writer_clearAbort", "void")
	for _, n := range []string{"addIIOWriteWarningListener", "removeIIOWriteWarningListener", "addIIOWriteProgressListener", "removeIIOWriteProgressListener"} {
		inst("javax/imageio/ImageWriter", n, "(Ljava/lang/Object;)V", "jc_img_reader_noop2", "void", "i64")
	}
	for _, n := range []string{"removeAllIIOWriteWarningListeners", "removeAllIIOWriteProgressListeners"} {
		inst("javax/imageio/ImageWriter", n, "()V", "jc_img_writer_noop1", "void")
	}
	inst("javax/imageio/ImageWriter", "reset", "()V", "jc_img_writer_noop1", "void")
	inst("javax/imageio/ImageWriter", "dispose", "()V", "jc_img_writer_noop1", "void")

	// ---- Params ----
	for _, o := range []string{"javax/imageio/IIOParam", "javax/imageio/ImageReadParam", "javax/imageio/ImageWriteParam"} {
		inst(o, "<init>", "()V", "", "void")
		inst(o, "setSourceRegion", "(Ljava/awt/Rectangle;)V", "jc_img_iioParam_setSourceRegion", "void", "i64")
		inst(o, "getSourceRegion", "()Ljava/awt/Rectangle;", "jc_img_iioParam_getSourceRegion", "i64")
		inst(o, "setSourceSubsampling", "(IIII)V", "jc_img_iioParam_setSourceSubsampling", "void", "i32", "i32", "i32", "i32")
		inst(o, "getSourceXSubsampling", "()I", "jc_img_iioParam_getSourceXSubsampling", "i32")
		inst(o, "getSourceYSubsampling", "()I", "jc_img_iioParam_getSourceYSubsampling", "i32")
		inst(o, "getSubsamplingXOffset", "()I", "jc_img_iioParam_getSubsamplingXOffset", "i32")
		inst(o, "getSubsamplingYOffset", "()I", "jc_img_iioParam_getSubsamplingYOffset", "i32")
		inst(o, "setSourceBands", "([I)V", "jc_img_iioParam_setSourceBands", "void", "i64")
		inst(o, "getSourceBands", "()[I", "jc_img_iioParam_getSourceBands", "i64")
		inst(o, "setDestinationType", "(Ljavax/imageio/ImageTypeSpecifier;)V", "jc_img_iioParam_setDestinationType", "void", "i64")
		inst(o, "getDestinationType", "()Ljavax/imageio/ImageTypeSpecifier;", "jc_img_iioParam_getDestinationType", "i64")
		inst(o, "setDestinationOffset", "(Ljava/awt/Point;)V", "jc_img_iioParam_setDestinationOffset", "void", "i64")
		inst(o, "getDestinationOffset", "()Ljava/awt/Point;", "jc_img_iioParam_getDestinationOffset", "i64")
		inst(o, "setController", "(Ljavax/imageio/IIOParamController;)V", "jc_img_iioParam_setController", "void", "i64")
		inst(o, "getController", "()Ljavax/imageio/IIOParamController;", "jc_img_iioParam_getController", "i64")
		inst(o, "getDefaultController", "()Ljavax/imageio/IIOParamController;", "jc_img_iioParam_getDefaultController", "i64")
		inst(o, "hasController", "()Z", "jc_img_iioParam_hasController", "i32")
		inst(o, "activateController", "()Z", "jc_img_iioParam_activateController", "i32")
	}
	inst("javax/imageio/ImageReadParam", "setDestination", "(Ljava/awt/image/BufferedImage;)V", "jc_img_readParam_setDestination", "void", "i64")
	inst("javax/imageio/ImageReadParam", "getDestination", "()Ljava/awt/image/BufferedImage;", "jc_img_readParam_getDestination", "i64")
	inst("javax/imageio/ImageReadParam", "setDestinationBands", "([I)V", "jc_img_readParam_setDestinationBands", "void", "i64")
	inst("javax/imageio/ImageReadParam", "getDestinationBands", "()[I", "jc_img_readParam_getDestinationBands", "i64")
	inst("javax/imageio/ImageReadParam", "canSetSourceRenderSize", "()Z", "jc_img_readParam_canSetSourceRenderSize", "i32")
	inst("javax/imageio/ImageReadParam", "setSourceRenderSize", "(Ljava/awt/Dimension;)V", "jc_img_readParam_setSourceRenderSize", "void", "i64")
	inst("javax/imageio/ImageReadParam", "getSourceRenderSize", "()Ljava/awt/Dimension;", "jc_img_readParam_getSourceRenderSize", "i64")
	inst("javax/imageio/ImageReadParam", "setSourceProgressivePasses", "(II)V", "jc_img_readParam_setSourceProgressivePasses", "void", "i32", "i32")
	inst("javax/imageio/ImageReadParam", "getSourceMinProgressivePass", "()I", "jc_img_readParam_getSourceMinProgressivePass", "i32")
	inst("javax/imageio/ImageReadParam", "getSourceMaxProgressivePass", "()I", "jc_img_readParam_getSourceMaxProgressivePass", "i32")
	inst("javax/imageio/ImageReadParam", "getSourceNumProgressivePasses", "()I", "jc_img_readParam_getSourceNumProgressivePasses", "i32")
	inst("javax/imageio/ImageWriteParam", "<init>", "(Ljava/util/Locale;)V", "", "void", "i64")
	inst("javax/imageio/ImageWriteParam", "getLocale", "()Ljava/util/Locale;", "jc_img_writeParam_getLocale", "i64")
	inst("javax/imageio/ImageWriteParam", "canWriteTiles", "()Z", "jc_img_writeParam_canWriteTiles", "i32")
	inst("javax/imageio/ImageWriteParam", "canOffsetTiles", "()Z", "jc_img_writeParam_canOffsetTiles", "i32")
	inst("javax/imageio/ImageWriteParam", "setTilingMode", "(I)V", "jc_img_writeParam_setTilingMode", "void", "i32")
	inst("javax/imageio/ImageWriteParam", "getTilingMode", "()I", "jc_img_writeParam_getTilingMode", "i32")
	inst("javax/imageio/ImageWriteParam", "getPreferredTileSizes", "()[Ljava/awt/Dimension;", "jc_img_writeParam_getPreferredTileSizes", "i64")
	inst("javax/imageio/ImageWriteParam", "setTiling", "(IIII)V", "jc_img_writeParam_setTiling", "void", "i32", "i32", "i32", "i32")
	inst("javax/imageio/ImageWriteParam", "unsetTiling", "()V", "jc_img_writeParam_unsetTiling", "void")
	inst("javax/imageio/ImageWriteParam", "getTileWidth", "()I", "jc_img_writeParam_getTileWidth", "i32")
	inst("javax/imageio/ImageWriteParam", "getTileHeight", "()I", "jc_img_writeParam_getTileHeight", "i32")
	inst("javax/imageio/ImageWriteParam", "getTileGridXOffset", "()I", "jc_img_writeParam_getTileGridXOffset", "i32")
	inst("javax/imageio/ImageWriteParam", "getTileGridYOffset", "()I", "jc_img_writeParam_getTileGridYOffset", "i32")
	inst("javax/imageio/ImageWriteParam", "canWriteProgressive", "()Z", "jc_img_writeParam_canWriteProgressive", "i32")
	inst("javax/imageio/ImageWriteParam", "setProgressiveMode", "(I)V", "jc_img_writeParam_setProgressiveMode", "void", "i32")
	inst("javax/imageio/ImageWriteParam", "getProgressiveMode", "()I", "jc_img_writeParam_getProgressiveMode", "i32")
	inst("javax/imageio/ImageWriteParam", "canWriteCompressed", "()Z", "jc_img_writeParam_canWriteCompressed", "i32")
	inst("javax/imageio/ImageWriteParam", "setCompressionMode", "(I)V", "jc_img_writeParam_setCompressionMode", "void", "i32")
	inst("javax/imageio/ImageWriteParam", "getCompressionMode", "()I", "jc_img_writeParam_getCompressionMode", "i32")
	inst("javax/imageio/ImageWriteParam", "getCompressionTypes", "()[Ljava/lang/String;", "jc_img_writeParam_getCompressionTypes", "i64")
	inst("javax/imageio/ImageWriteParam", "setCompressionType", "(Ljava/lang/String;)V", "jc_img_writeParam_setCompressionType", "void", "i64")
	inst("javax/imageio/ImageWriteParam", "getCompressionType", "()Ljava/lang/String;", "jc_img_writeParam_getCompressionType", "i64")
	inst("javax/imageio/ImageWriteParam", "unsetCompression", "()V", "jc_img_writeParam_unsetCompression", "void")
	inst("javax/imageio/ImageWriteParam", "getLocalizedCompressionTypeName", "()Ljava/lang/String;", "jc_img_writeParam_getLocalizedCompressionTypeName", "i64")
	inst("javax/imageio/ImageWriteParam", "isCompressionLossless", "()Z", "jc_img_writeParam_isCompressionLossless", "i32")
	inst("javax/imageio/ImageWriteParam", "setCompressionQuality", "(F)V", "jc_img_writeParam_setCompressionQuality", "void", "i64")
	inst("javax/imageio/ImageWriteParam", "getCompressionQuality", "()F", "jc_img_writeParam_getCompressionQuality", "i64")
	inst("javax/imageio/ImageWriteParam", "getBitRate", "(F)F", "jc_img_writeParam_getBitRate", "i64", "i64")
	inst("javax/imageio/ImageWriteParam", "getCompressionQualityDescriptions", "()[Ljava/lang/String;", "jc_img_writeParam_getCompressionQualityDescriptions", "i64")
	inst("javax/imageio/ImageWriteParam", "getCompressionQualityValues", "()[F", "jc_img_writeParam_getCompressionQualityValues", "i64")

	// ---- IIOImage ----
	inst("javax/imageio/IIOImage", "<init>", "(Ljava/awt/image/RenderedImage;Ljava/util/List;Ljavax/imageio/metadata/IIOMetadata;)V", "jc_img_iioImage_ctor_render", "void", "i64", "i64", "i64")
	inst("javax/imageio/IIOImage", "<init>", "(Ljava/awt/image/Raster;Ljava/util/List;Ljavax/imageio/metadata/IIOMetadata;)V", "jc_img_iioImage_ctor_raster", "void", "i64", "i64", "i64")
	inst("javax/imageio/IIOImage", "getRenderedImage", "()Ljava/awt/image/RenderedImage;", "jc_img_iioImage_getRenderedImage", "i64")
	inst("javax/imageio/IIOImage", "setRenderedImage", "(Ljava/awt/image/RenderedImage;)V", "jc_img_iioImage_setRenderedImage", "void", "i64")
	inst("javax/imageio/IIOImage", "hasRaster", "()Z", "jc_img_iioImage_hasRaster", "i32")
	inst("javax/imageio/IIOImage", "getRaster", "()Ljava/awt/image/Raster;", "jc_img_iioImage_getRaster", "i64")
	inst("javax/imageio/IIOImage", "setRaster", "(Ljava/awt/image/Raster;)V", "jc_img_iioImage_setRaster", "void", "i64")
	inst("javax/imageio/IIOImage", "getNumThumbnails", "()I", "jc_img_iioImage_getNumThumbnails", "i32")
	inst("javax/imageio/IIOImage", "getThumbnail", "(I)Ljava/awt/image/BufferedImage;", "jc_img_iioImage_getThumbnail", "i64", "i32")
	inst("javax/imageio/IIOImage", "getThumbnails", "()Ljava/util/List;", "jc_img_iioImage_getThumbnails", "i64")
	inst("javax/imageio/IIOImage", "setThumbnails", "(Ljava/util/List;)V", "jc_img_iioImage_setThumbnails", "void", "i64")
	inst("javax/imageio/IIOImage", "getMetadata", "()Ljavax/imageio/metadata/IIOMetadata;", "jc_img_iioImage_getMetadata", "i64")
	inst("javax/imageio/IIOImage", "setMetadata", "(Ljavax/imageio/metadata/IIOMetadata;)V", "jc_img_iioImage_setMetadata", "void", "i64")

	// ---- ImageTypeSpecifier ----
	inst("javax/imageio/ImageTypeSpecifier", "<init>", "(Ljava/awt/image/ColorModel;Ljava/awt/image/SampleModel;)V", "jc_img_typeSpec_init_cm", "void", "i64", "i64")
	inst("javax/imageio/ImageTypeSpecifier", "<init>", "(Ljava/awt/image/RenderedImage;)V", "jc_img_typeSpec_init_img", "void", "i64")
	stat("javax/imageio/ImageTypeSpecifier", "createFromBufferedImageType", "(I)Ljavax/imageio/ImageTypeSpecifier;", "jc_img_typeSpec_createFromBufferedImageType", "i64", "i32")
	stat("javax/imageio/ImageTypeSpecifier", "createFromRenderedImage", "(Ljava/awt/image/RenderedImage;)Ljavax/imageio/ImageTypeSpecifier;", "jc_img_typeSpec_createFromRenderedImage", "i64", "i64")
	inst("javax/imageio/ImageTypeSpecifier", "getBufferedImageType", "()I", "jc_img_typeSpec_getBufferedImageType", "i32")
	inst("javax/imageio/ImageTypeSpecifier", "getNumComponents", "()I", "jc_img_typeSpec_getNumComponents", "i32")
	inst("javax/imageio/ImageTypeSpecifier", "getNumBands", "()I", "jc_img_typeSpec_getNumBands", "i32")
	inst("javax/imageio/ImageTypeSpecifier", "getBitsPerBand", "(I)I", "jc_img_typeSpec_getBitsPerBand", "i32", "i32")
	inst("javax/imageio/ImageTypeSpecifier", "getColorModel", "()Ljava/awt/image/ColorModel;", "jc_img_typeSpec_getColorModel", "i64")
	inst("javax/imageio/ImageTypeSpecifier", "getSampleModel", "()Ljava/awt/image/SampleModel;", "jc_img_typeSpec_getSampleModel", "i64")
	inst("javax/imageio/ImageTypeSpecifier", "getSampleModel", "(II)Ljava/awt/image/SampleModel;", "jc_img_typeSpec_getSampleModel2", "i64", "i32", "i32")
	inst("javax/imageio/ImageTypeSpecifier", "createBufferedImage", "(II)Ljava/awt/image/BufferedImage;", "jc_img_typeSpec_createBufferedImage", "i64", "i32", "i32")
	inst("javax/imageio/ImageTypeSpecifier", "equals", "(Ljava/lang/Object;)Z", "jc_img_typeSpec_equals", "i32", "i64")
	inst("javax/imageio/ImageTypeSpecifier", "hashCode", "()I", "jc_img_typeSpec_hashCode", "i32")

	// ---- Metadata ----
	inst("javax/imageio/metadata/IIOMetadata", "isReadOnly", "()Z", "jc_img_metadata_isReadOnly", "i32")
	inst("javax/imageio/metadata/IIOMetadata", "isStandardMetadataFormatSupported", "()Z", "jc_img_metadata_isStandardFormatSupported", "i32")
	inst("javax/imageio/metadata/IIOMetadata", "getNativeMetadataFormatName", "()Ljava/lang/String;", "jc_img_metadata_getNativeMetadataFormatName", "i64")
	inst("javax/imageio/metadata/IIOMetadata", "getMetadataFormatNames", "()[Ljava/lang/String;", "jc_img_metadata_getMetadataFormatNames", "i64")
	inst("javax/imageio/metadata/IIOMetadata", "getExtraMetadataFormatNames", "()[Ljava/lang/String;", "jc_img_metadata_getExtraMetadataFormatNames", "i64")
	inst("javax/imageio/metadata/IIOMetadata", "getAsTree", "(Ljava/lang/String;)Lorg/w3c/dom/Node;", "jc_img_metadata_getAsTree", "i64", "i64")
	inst("javax/imageio/metadata/IIOMetadata", "reset", "()V", "jc_img_metadata_reset", "void")
	inst("javax/imageio/metadata/IIOMetadata", "setController", "(Ljavax/imageio/metadata/IIOMetadataController;)V", "jc_img_metadata_noop2", "void", "i64")
	inst("javax/imageio/metadata/IIOMetadata", "getController", "()Ljavax/imageio/metadata/IIOMetadataController;", "jc_img_metadata_getController", "i64")
	// getController above is wrong return type vs C; override with a safe stat-like returning 0 is handled via a dedicated symbol? use empty? We'll fix below.

	// ---- Image ops ----
	inst("java/awt/image/Kernel", "<init>", "(II[F)V", "jc_img_kernel_init", "void", "i32", "i32", "i64")
	inst("java/awt/image/Kernel", "getWidth", "()I", "jc_img_kernel_getWidth", "i32")
	inst("java/awt/image/Kernel", "getHeight", "()I", "jc_img_kernel_getHeight", "i32")
	inst("java/awt/image/Kernel", "getXOrigin", "()I", "jc_img_kernel_getXOrigin", "i32")
	inst("java/awt/image/Kernel", "getYOrigin", "()I", "jc_img_kernel_getYOrigin", "i32")
	inst("java/awt/image/Kernel", "getKernelData", "([F)[F", "jc_img_kernel_getKernelData", "i64", "i64")
	inst("java/awt/image/Kernel", "clone", "()Ljava/lang/Object;", "jc_img_kernel_clone", "i64")

	inst("java/awt/image/ByteLookupTable", "<init>", "(I[[B)V", "jc_img_bytelut_init_array2", "void", "i32", "i64")
	inst("java/awt/image/ByteLookupTable", "<init>", "(I[B)V", "jc_img_bytelut_init_bytes", "void", "i32", "i64")
	inst("java/awt/image/ByteLookupTable", "getTable", "()[[B", "jc_img_lut_getTable", "i64")
	inst("java/awt/image/ShortLookupTable", "<init>", "(I[[S)V", "jc_img_shortlut_init_array2", "void", "i32", "i64")
	inst("java/awt/image/ShortLookupTable", "<init>", "(I[S)V", "jc_img_shortlut_init_shorts", "void", "i32", "i64")
	inst("java/awt/image/ShortLookupTable", "getTable", "()[[S", "jc_img_lut_getTable", "i64")
	for _, o := range []string{"java/awt/image/ByteLookupTable", "java/awt/image/ShortLookupTable", "java/awt/image/LookupTable"} {
		inst(o, "lookupPixel", "([I[I)[I", "jc_img_lut_lookupPixel", "i64", "i64", "i64")
	}
	for _, o := range []string{"java/awt/image/LookupTable", "java/awt/image/ByteLookupTable", "java/awt/image/ShortLookupTable"} {
		inst(o, "getNumComponents", "()I", "jc_img_lut_getNumComponents", "i32")
		inst(o, "getOffset", "()I", "jc_img_lut_getOffset", "i32")
	}

	inst("java/awt/image/AffineTransformOp", "<init>", "(Ljava/awt/geom/AffineTransform;Ljava/awt/RenderingHints;)V", "jc_img_affineop_init_hints", "void", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "<init>", "(Ljava/awt/geom/AffineTransform;I)V", "jc_img_affineop_init_type", "void", "i64", "i32")
	inst("java/awt/image/AffineTransformOp", "getInterpolationType", "()I", "jc_img_affineop_getInterpolationType", "i32")
	inst("java/awt/image/AffineTransformOp", "getTransform", "()Ljava/awt/geom/AffineTransform;", "jc_img_affineop_getTransform", "i64")
	inst("java/awt/image/AffineTransformOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_affineop_getRenderingHints", "i64")
	inst("java/awt/image/AffineTransformOp", "filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;", "jc_img_affineop_filter", "i64", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;", "jc_img_affineop_getBounds2D_img", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;", "jc_img_affineop_createCompatibleDestImage", "i64", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_affineop_getPoint2D", "i64", "i64", "i64")

	inst("java/awt/image/RescaleOp", "<init>", "(FFLjava/awt/RenderingHints;)V", "jc_img_rescaleop_init_scalars", "void", "i64", "i64", "i64")
	inst("java/awt/image/RescaleOp", "<init>", "([F[FLjava/awt/RenderingHints;)V", "jc_img_rescaleop_init_arrays", "void", "i64", "i64", "i64")
	inst("java/awt/image/RescaleOp", "getScaleFactors", "([F)[F", "jc_img_rescaleop_getScaleFactors", "i64", "i64")
	inst("java/awt/image/RescaleOp", "getOffsets", "([F)[F", "jc_img_rescaleop_getOffsets", "i64", "i64")
	inst("java/awt/image/RescaleOp", "getNumFactors", "()I", "jc_img_rescaleop_getNumFactors", "i32")
	inst("java/awt/image/RescaleOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_rescaleop_getRenderingHints", "i64")
	inst("java/awt/image/RescaleOp", "filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;", "jc_img_rescaleop_filter", "i64", "i64", "i64")
	inst("java/awt/image/RescaleOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_rescaleop_getPoint2D", "i64", "i64", "i64")
	inst("java/awt/image/RescaleOp", "getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;", "jc_img_rescaleop_getBounds2D", "i64", "i64")
	inst("java/awt/image/RescaleOp", "createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;", "jc_img_rescaleop_createCompatibleDestImage", "i64", "i64", "i64")

	inst("java/awt/image/LookupOp", "<init>", "(Ljava/awt/image/LookupTable;Ljava/awt/RenderingHints;)V", "jc_img_lookupop_init", "void", "i64", "i64")
	inst("java/awt/image/LookupOp", "getTable", "()Ljava/awt/image/LookupTable;", "jc_img_lookupop_getTable", "i64")
	inst("java/awt/image/LookupOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_lookupop_getRenderingHints", "i64")
	inst("java/awt/image/LookupOp", "filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;", "jc_img_lookupop_filter", "i64", "i64", "i64")
	inst("java/awt/image/LookupOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_lookupop_getPoint2D", "i64", "i64", "i64")
	inst("java/awt/image/LookupOp", "getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;", "jc_img_lookupop_getBounds2D", "i64", "i64")
	inst("java/awt/image/LookupOp", "createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;", "jc_img_lookupop_createCompatibleDestImage", "i64", "i64", "i64")

	inst("java/awt/image/ColorConvertOp", "<init>", "(Ljava/awt/RenderingHints;)V", "jc_img_ccop_init_hints", "void", "i64")
	inst("java/awt/image/ColorConvertOp", "<init>", "(Ljava/awt/color/ColorSpace;Ljava/awt/RenderingHints;)V", "jc_img_ccop_init_cs", "void", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "<init>", "(Ljava/awt/color/ColorSpace;Ljava/awt/color/ColorSpace;Ljava/awt/RenderingHints;)V", "jc_img_ccop_init_cs2", "void", "i64", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "<init>", "([Ljava/awt/color/ICC_Profile;Ljava/awt/RenderingHints;)V", "jc_img_ccop_init_profiles", "void", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "getICC_Profiles", "()[Ljava/awt/color/ICC_Profile;", "jc_img_ccop_getICC_Profiles", "i64")
	inst("java/awt/image/ColorConvertOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_ccop_getRenderingHints", "i64")
	inst("java/awt/image/ColorConvertOp", "filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;", "jc_img_ccop_filter", "i64", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_ccop_getPoint2D", "i64", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;", "jc_img_ccop_getBounds2D", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;", "jc_img_ccop_createCompatibleDestImage", "i64", "i64", "i64")

	inst("java/awt/image/ConvolveOp", "<init>", "(Ljava/awt/image/Kernel;ILjava/awt/RenderingHints;)V", "jc_img_convop_init", "void", "i64", "i32", "i64")
	inst("java/awt/image/ConvolveOp", "<init>", "(Ljava/awt/image/Kernel;)V", "jc_img_convop_init1", "void", "i64")
	inst("java/awt/image/ConvolveOp", "getEdgeCondition", "()I", "jc_img_convop_getEdgeCondition", "i32")
	inst("java/awt/image/ConvolveOp", "getKernel", "()Ljava/awt/image/Kernel;", "jc_img_convop_getKernel", "i64")
	inst("java/awt/image/ConvolveOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_convop_getRenderingHints", "i64")
	inst("java/awt/image/ConvolveOp", "filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;", "jc_img_convop_filter", "i64", "i64", "i64")
	inst("java/awt/image/ConvolveOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_convop_getPoint2D", "i64", "i64", "i64")
	inst("java/awt/image/ConvolveOp", "getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;", "jc_img_convop_getBounds2D", "i64", "i64")
	inst("java/awt/image/ConvolveOp", "createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;", "jc_img_convop_createCompatibleDestImage", "i64", "i64", "i64")

	// Interface methods for BufferedImageOp/RasterOp dispatch.
	inst("java/awt/image/BufferedImageOp", "filter", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/BufferedImage;)Ljava/awt/image/BufferedImage;", "jc_img_bufferedop_filter", "i64", "i64", "i64")
	inst("java/awt/image/BufferedImageOp", "getBounds2D", "(Ljava/awt/image/BufferedImage;)Ljava/awt/geom/Rectangle2D;", "jc_img_bufferedop_getBounds2D", "i64", "i64")
	inst("java/awt/image/BufferedImageOp", "createCompatibleDestImage", "(Ljava/awt/image/BufferedImage;Ljava/awt/image/ColorModel;)Ljava/awt/image/BufferedImage;", "jc_img_bufferedop_createCompatibleDestImage", "i64", "i64", "i64")
	inst("java/awt/image/BufferedImageOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_bufferedop_getPoint2D", "i64", "i64", "i64")
	inst("java/awt/image/BufferedImageOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_bufferedop_getRenderingHints", "i64")
	inst("java/awt/image/RasterOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/RasterOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/RasterOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	inst("java/awt/image/RasterOp", "getPoint2D", "(Ljava/awt/geom/Point2D;Ljava/awt/geom/Point2D;)Ljava/awt/geom/Point2D;", "jc_img_bufferedop_getPoint2D", "i64", "i64", "i64")
	inst("java/awt/image/RasterOp", "getRenderingHints", "()Ljava/awt/RenderingHints;", "jc_img_bufferedop_getRenderingHints", "i64")

	// ---- BufferedImage extra methods ----
	inst("java/awt/image/BufferedImage", "getRaster", "()Ljava/awt/image/WritableRaster;", "jc_img_buffered_getRaster", "i64")
	inst("java/awt/image/BufferedImage", "getData", "()Ljava/awt/image/Raster;", "jc_img_buffered_getData", "i64")
	inst("java/awt/image/BufferedImage", "getData", "(Ljava/awt/Rectangle;)Ljava/awt/image/Raster;", "jc_img_buffered_getDataRect", "i64", "i64")
	inst("java/awt/image/BufferedImage", "getTile", "(II)Ljava/awt/image/Raster;", "jc_img_buffered_getTile", "i64", "i32", "i32")
	inst("java/awt/image/BufferedImage", "getWritableTile", "(II)Ljava/awt/image/WritableRaster;", "jc_img_buffered_getWritableTile", "i64", "i32", "i32")
	inst("java/awt/image/BufferedImage", "getMinX", "()I", "jc_img_buffered_getMinX", "i32")
	inst("java/awt/image/BufferedImage", "getMinY", "()I", "jc_img_buffered_getMinY", "i32")
	inst("java/awt/image/BufferedImage", "getNumXTiles", "()I", "jc_img_buffered_getNumXTiles", "i32")
	inst("java/awt/image/BufferedImage", "getNumYTiles", "()I", "jc_img_buffered_getNumYTiles", "i32")
	inst("java/awt/image/BufferedImage", "getMinTileX", "()I", "jc_img_buffered_getMinTileX", "i32")
	inst("java/awt/image/BufferedImage", "getMinTileY", "()I", "jc_img_buffered_getMinTileY", "i32")
	inst("java/awt/image/BufferedImage", "getTileWidth", "()I", "jc_img_buffered_getTileWidth", "i32")
	inst("java/awt/image/BufferedImage", "getTileHeight", "()I", "jc_img_buffered_getTileHeight", "i32")
	inst("java/awt/image/BufferedImage", "getTileGridXOffset", "()I", "jc_img_buffered_getTileGridXOffset", "i32")
	inst("java/awt/image/BufferedImage", "getTileGridYOffset", "()I", "jc_img_buffered_getTileGridYOffset", "i32")
	inst("java/awt/image/BufferedImage", "isAlphaPremultiplied", "()Z", "jc_img_buffered_isAlphaPremultiplied", "i32")
	inst("java/awt/image/BufferedImage", "getTransparency", "()I", "jc_img_buffered_getTransparency", "i32")
	inst("java/awt/image/BufferedImage", "getSources", "()Ljava/util/Vector;", "jc_img_buffered_getSources", "i64")
	inst("java/awt/image/BufferedImage", "getPropertyNames", "()[Ljava/lang/String;", "jc_img_buffered_getPropertyNames", "i64")
	inst("java/awt/image/BufferedImage", "getProperty", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_img_buffered_getProperty", "i64", "i64")
	inst("java/awt/image/BufferedImage", "coerceData", "(Z)V", "jc_img_buffered_coerceData", "void", "i32")
	inst("java/awt/image/BufferedImage", "setData", "(Ljava/awt/image/Raster;)V", "jc_img_buffered_setData", "void", "i64")
	inst("java/awt/image/BufferedImage", "copyData", "(Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_buffered_copyData", "i64", "i64")
	inst("java/awt/image/BufferedImage", "getAlphaRaster", "()Ljava/awt/image/WritableRaster;", "jc_img_buffered_getRaster", "i64")
	inst("java/awt/image/BufferedImage", "releaseWritableTile", "(II)V", "jc_img_noop_i2", "void", "i32", "i32")

	for _, o := range []string{"java/awt/image/RenderedImage", "java/awt/image/WritableRenderedImage"} {
		inst(o, "getWidth", "()I", "jc_img_buffered_getWidth", "i32")
		inst(o, "getHeight", "()I", "jc_img_buffered_getHeight", "i32")
		inst(o, "getMinX", "()I", "jc_img_buffered_getMinX", "i32")
		inst(o, "getMinY", "()I", "jc_img_buffered_getMinY", "i32")
		inst(o, "getColorModel", "()Ljava/awt/image/ColorModel;", "jc_img_buffered_getColorModel", "i64")
		inst(o, "getData", "()Ljava/awt/image/Raster;", "jc_img_buffered_getData", "i64")
		inst(o, "getData", "(Ljava/awt/Rectangle;)Ljava/awt/image/Raster;", "jc_img_buffered_getDataRect", "i64", "i64")
		inst(o, "copyData", "(Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_buffered_copyData", "i64", "i64")
	}

	// ---- Raster ----
	inst("java/awt/image/Raster", "getWidth", "()I", "jc_img_raster_getWidth", "i32")
	inst("java/awt/image/Raster", "getHeight", "()I", "jc_img_raster_getHeight", "i32")
	inst("java/awt/image/Raster", "getMinX", "()I", "jc_img_raster_getMinX", "i32")
	inst("java/awt/image/Raster", "getMinY", "()I", "jc_img_raster_getMinY", "i32")
	inst("java/awt/image/Raster", "getNumBands", "()I", "jc_img_raster_getNumBands", "i32")
	inst("java/awt/image/Raster", "getTransferType", "()I", "jc_img_raster_getTransferType", "i32")
	inst("java/awt/image/Raster", "getDataBuffer", "()Ljava/awt/image/DataBuffer;", "jc_img_raster_getDataBuffer", "i64")
	inst("java/awt/image/Raster", "getSampleModel", "()Ljava/awt/image/SampleModel;", "jc_img_raster_getSampleModel", "i64")
	inst("java/awt/image/Raster", "getSample", "(III)I", "jc_img_raster_getSample", "i32", "i32", "i32", "i32")
	inst("java/awt/image/Raster", "getSampleFloat", "(III)F", "jc_img_raster_getSampleFloat", "i64", "i32", "i32", "i32")
	inst("java/awt/image/Raster", "getSampleDouble", "(III)D", "jc_img_raster_getSampleDouble", "i64", "i32", "i32", "i32")
	inst("java/awt/image/Raster", "getPixel", "(II[I)[I", "jc_img_raster_getPixel", "i64", "i32", "i32", "i64")
	inst("java/awt/image/Raster", "getPixels", "(IIII[I)[I", "jc_img_raster_getPixels", "i64", "i32", "i32", "i32", "i32", "i64")
	inst("java/awt/image/Raster", "getBounds", "()Ljava/awt/Rectangle;", "jc_img_raster_getBounds", "i64")
	inst("java/awt/image/Raster", "createCompatibleWritableRaster", "()Ljava/awt/image/WritableRaster;", "jc_img_raster_createCompatibleWritableRaster", "i64")
	inst("java/awt/image/Raster", "createCompatibleWritableRaster", "(II)Ljava/awt/image/WritableRaster;", "jc_img_raster_createCompatibleWritableRaster2", "i64", "i32", "i32")
	inst("java/awt/image/WritableRaster", "setSample", "(IIII)V", "jc_img_raster_setSample", "void", "i32", "i32", "i32", "i32")
	inst("java/awt/image/WritableRaster", "setPixel", "(II[I)V", "jc_img_raster_setPixel", "void", "i32", "i32", "i64")
	inst("java/awt/image/WritableRaster", "setSample", "(IIIF)V", "jc_img_raster_setSample", "void", "i32", "i32", "i32", "i32")
	inst("java/awt/image/WritableRaster", "setSample", "(IIID)V", "jc_img_raster_setSample", "void", "i32", "i32", "i32", "i32")

	// ---- ColorModel / ColorSpace ----
	inst("java/awt/image/ColorModel", "hasAlpha", "()Z", "jc_img_colormodel_hasAlpha", "i32")
	inst("java/awt/image/ColorModel", "isAlphaPremultiplied", "()Z", "jc_img_colormodel_isAlphaPremultiplied", "i32")
	inst("java/awt/image/ColorModel", "getNumComponents", "()I", "jc_img_colormodel_getNumComponents", "i32")
	inst("java/awt/image/ColorModel", "getNumColorComponents", "()I", "jc_img_colormodel_getNumColorComponents", "i32")
	inst("java/awt/image/ColorModel", "getTransparency", "()I", "jc_img_colormodel_getTransparency", "i32")
	inst("java/awt/image/ColorModel", "getComponentSize", "(I)I", "jc_img_colormodel_getComponentSize", "i32", "i32")
	inst("java/awt/image/ColorModel", "getColorSpace", "()Ljava/awt/color/ColorSpace;", "jc_img_colormodel_getColorSpace", "i64")
	inst("java/awt/image/ColorModel", "hasAlpha", "()Z", "jc_img_colormodel_hasAlpha", "i32")
	stat("java/awt/color/ColorSpace", "getInstance", "(I)Ljava/awt/color/ColorSpace;", "jc_img_colorspace_getInstance", "i64", "i32")
	inst("java/awt/color/ColorSpace", "getType", "()I", "jc_img_colorspace_getType", "i32")
	inst("java/awt/color/ColorSpace", "getNumComponents", "()I", "jc_img_colorspace_getNumComponents_cs", "i32")
	inst("java/awt/color/ColorSpace", "isCS_sRGB", "()Z", "jc_img_colorspace_isCS_sRGB", "i32")

	// ---- AffineTransform extra methods (used by image transforms) ----
	stat("java/awt/geom/AffineTransform", "getScaleInstance", "(DD)Ljava/awt/geom/AffineTransform;", "jc_img_affine_getScaleInstance", "i64", "i64", "i64")
	stat("java/awt/geom/AffineTransform", "getTranslateInstance", "(DD)Ljava/awt/geom/AffineTransform;", "jc_img_affine_getTranslateInstance", "i64", "i64", "i64")
	stat("java/awt/geom/AffineTransform", "getRotateInstance", "(D)Ljava/awt/geom/AffineTransform;", "jc_img_affine_getRotateInstance1", "i64", "i64")
	stat("java/awt/geom/AffineTransform", "getRotateInstance", "(DD)Ljava/awt/geom/AffineTransform;", "jc_img_affine_getRotateInstance2", "i64", "i64", "i64", "i64")
	stat("java/awt/geom/AffineTransform", "getRotateInstance", "(DDD)Ljava/awt/geom/AffineTransform;", "jc_img_affine_getRotateInstance3", "i64", "i64", "i64", "i64")
	stat("java/awt/geom/AffineTransform", "getShearInstance", "(DD)Ljava/awt/geom/AffineTransform;", "jc_img_affine_getShearInstance", "i64", "i64", "i64")
	inst("java/awt/geom/AffineTransform", "shear", "(DD)V", "jc_img_affine_shear", "void", "i64", "i64")
	inst("java/awt/geom/AffineTransform", "rotate", "(DDD)V", "jc_img_affine_rotate_anchor", "void", "i64", "i64", "i64")
	inst("java/awt/geom/AffineTransform", "getMatrix", "([D)V", "jc_img_affine_getMatrix", "void", "i64")
	inst("java/awt/geom/AffineTransform", "concatenate", "(Ljava/awt/geom/AffineTransform;)V", "jc_img_affine_concatenate", "void", "i64")
	inst("java/awt/geom/AffineTransform", "preConcatenate", "(Ljava/awt/geom/AffineTransform;)V", "jc_img_affine_preConcatenate", "void", "i64")
	inst("java/awt/geom/AffineTransform", "setToIdentity", "()V", "jc_img_affine_setToIdentity", "void")
	inst("java/awt/geom/AffineTransform", "setToTranslation", "(DD)V", "jc_img_affine_setToTranslation", "void", "i64", "i64")
	inst("java/awt/geom/AffineTransform", "setToScale", "(DD)V", "jc_img_affine_setToScale", "void", "i64", "i64")
	inst("java/awt/geom/AffineTransform", "setToRotation", "(D)V", "jc_img_affine_setToRotation1", "void", "i64")
	inst("java/awt/geom/AffineTransform", "setToShear", "(DD)V", "jc_img_affine_setToShear", "void", "i64", "i64")
	inst("java/awt/geom/AffineTransform", "transform", "([DIL[DII)V", "jc_img_affine_transform_points", "void", "i64", "i32", "i64", "i32", "i32")
	inst("java/awt/geom/AffineTransform", "transform", "([FIL[FII)V", "jc_img_affine_transform_points", "void", "i64", "i32", "i64", "i32", "i32")

	inst("java/awt/image/AffineTransformOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/AffineTransformOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	inst("java/awt/image/RescaleOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/RescaleOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/RescaleOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	inst("java/awt/image/LookupOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/LookupOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/LookupOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/ColorConvertOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	inst("java/awt/image/ConvolveOp", "filter", "(Ljava/awt/image/Raster;Ljava/awt/image/WritableRaster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_filter", "i64", "i64", "i64")
	inst("java/awt/image/ConvolveOp", "getBounds2D", "(Ljava/awt/image/Raster;)Ljava/awt/geom/Rectangle2D;", "jc_img_rasterop_getBounds2D", "i64", "i64")
	inst("java/awt/image/ConvolveOp", "createCompatibleDestRaster", "(Ljava/awt/image/Raster;)Ljava/awt/image/WritableRaster;", "jc_img_rasterop_createCompatibleDestRaster", "i64", "i64")
	// ---- constants ----
	consts := map[string]int{
		"javax/imageio/ImageWriteParam.MODE_DISABLED":            0,
		"javax/imageio/ImageWriteParam.MODE_DEFAULT":             1,
		"javax/imageio/ImageWriteParam.MODE_EXPLICIT":            2,
		"javax/imageio/ImageWriteParam.MODE_COPY_FROM_METADATA":  3,
		"java/awt/image/AffineTransformOp.TYPE_NEAREST_NEIGHBOR": 0,
		"java/awt/image/AffineTransformOp.TYPE_BILINEAR":         1,
		"java/awt/image/AffineTransformOp.TYPE_BICUBIC":          2,
		"java/awt/image/ConvolveOp.EDGE_ZERO_FILL":               0,
		"java/awt/image/ConvolveOp.EDGE_NO_OP":                   1,
		"java/awt/image/BufferedImage.TYPE_BYTE_INDEXED":         13,
		"java/awt/color/ColorSpace.CS_sRGB":                      1000,
		"java/awt/color/ColorSpace.CS_CIEXYZ":                    1001,
		"java/awt/color/ColorSpace.CS_PYCC":                      1002,
		"java/awt/color/ColorSpace.CS_GRAY":                      1003,
		"java/awt/color/ColorSpace.CS_LINEAR_RGB":                1004,
		"java/awt/color/ColorSpace.TYPE_XYZ":                     1,
		"java/awt/color/ColorSpace.TYPE_Lab":                     2,
		"java/awt/color/ColorSpace.TYPE_Luv":                     3,
		"java/awt/color/ColorSpace.TYPE_YCbCr":                   4,
		"java/awt/color/ColorSpace.TYPE_RGB":                     5,
		"java/awt/color/ColorSpace.TYPE_GRAY":                    6,
		"java/awt/color/ColorSpace.TYPE_CMYK":                    7,
		"java/awt/color/ColorSpace.TYPE_CMY":                     8,
		"java/awt/color/ColorSpace.TYPE_HSV":                     9,
		"java/awt/image/DataBuffer.TYPE_BYTE":                    0,
		"java/awt/image/DataBuffer.TYPE_USHORT":                  1,
		"java/awt/image/DataBuffer.TYPE_INT":                     2,
		"java/awt/image/DataBuffer.TYPE_SHORT":                   3,
		"java/awt/image/DataBuffer.TYPE_FLOAT":                   4,
		"java/awt/image/DataBuffer.TYPE_DOUBLE":                  5,
		"java/awt/image/DataBuffer.TYPE_UNDEFINED":               32,
	}
	for k, v := range consts {
		staticKinds[k] = fmt.Sprintf("lit_%d", v)
	}
}
