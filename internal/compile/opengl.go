package compile

import "fmt"

// LWJGL-compatible OpenGL compatibility surface. Constants and the common
// fixed-function plus shader/buffer entry points are backed by the headless
// OpenGL state in runtime/jc_gl.c (the same calls work on GLCanvas contexts).

var glReq = []string{
	"org/lwjgl/opengl/GL11", "org/lwjgl/opengl/GL15", "org/lwjgl/opengl/GL20",
	"org/lwjgl/opengl/GL30", "org/lwjgl/opengl/GL", "org/lwjgl/opengl/GLCapabilities",
	"org/lwjgl/opengl/Display", "org/lwjgl/opengl/DisplayMode",
	"org/lwjgl/opengl/PixelFormat",
	"java/lang/String", "java/lang/IllegalArgumentException",
	"java/lang/CharSequence", "[Ljava/lang/CharSequence;",
	"java/nio/ByteBuffer", "[F", "[I", "[D", "[B", "[Z", "[Ljava/lang/String;",
}

func addGLClass(name, super string, size int) {
	builtinDefs[name] = builtinDef{Name: name, Super: super, Size: size}
}

func init() {
	for _, name := range []string{
		"GL11", "GL12", "GL13", "GL14", "GL15", "GL20", "GL21", "GL30",
		"GL31", "GL32", "GL33", "GL40", "GL41", "GL42", "GL43", "GL44", "GL45", "GL46",
	} {
		addGLClass("org/lwjgl/opengl/"+name, "java/lang/Object", 8)
	}
	addGLClass("org/lwjgl/opengl/GL", "java/lang/Object", 8)
	capsFields := map[string]int{}
	capsVersions := []string{"11", "12", "13", "14", "15", "20", "21", "30", "31", "32", "33", "40", "41", "42", "43", "44", "45", "46"}
	for i, v := range capsVersions {
		capsFields["OpenGL"+v+"Z"] = 8 + i*8
	}
	builtinDefs["org/lwjgl/opengl/GLCapabilities"] = builtinDef{
		Name: "org/lwjgl/opengl/GLCapabilities", Super: "java/lang/Object", Size: 160, Fields: capsFields,
	}
	addGLClass("org/lwjgl/opengl/Display", "java/lang/Object", 8)
	addGLClass("org/lwjgl/opengl/DisplayMode", "java/lang/Object", 40)
	addGLClass("org/lwjgl/opengl/PixelFormat", "java/lang/Object", 16)

	// GL constants (shared across the versioned GL classes).
	consts := map[string]int{
		"GL_FALSE": 0, "GL_TRUE": 1, "GL_ZERO": 0, "GL_ONE": 1,
		"GL_POINTS": 0x0000, "GL_LINES": 0x0001, "GL_LINE_LOOP": 0x0002,
		"GL_LINE_STRIP": 0x0003, "GL_TRIANGLES": 0x0004, "GL_TRIANGLE_STRIP": 0x0005,
		"GL_TRIANGLE_FAN": 0x0006, "GL_QUADS": 0x0007, "GL_QUAD_STRIP": 0x0008, "GL_POLYGON": 0x0009,
		"GL_DEPTH_BUFFER_BIT": 0x0100, "GL_STENCIL_BUFFER_BIT": 0x0400, "GL_COLOR_BUFFER_BIT": 0x4000,
		"GL_BLEND": 0x0BE2, "GL_DEPTH_TEST": 0x0B71, "GL_CULL_FACE": 0x0B44,
		"GL_LIGHTING": 0x0B50, "GL_TEXTURE_2D": 0x0DE1, "GL_LINE_SMOOTH": 0x0B20,
		"GL_MULTISAMPLE": 0x809D, "GL_SCISSOR_TEST": 0x0C11, "GL_ALPHA_TEST": 0x0BC0,
		"GL_SRC_ALPHA": 0x0302, "GL_ONE_MINUS_SRC_ALPHA": 0x0303, "GL_DST_COLOR": 0x0306,
		"GL_LEQUAL": 0x0203, "GL_LESS": 0x0201, "GL_ALWAYS": 0x0207, "GL_GREATER": 0x0204,
		"GL_NEVER": 0x0200, "GL_EQUAL": 0x0202, "GL_NOTEQUAL": 0x0205, "GL_GEQUAL": 0x0206,
		"GL_PROJECTION": 0x1701, "GL_MODELVIEW": 0x1700, "GL_TEXTURE": 0x1702,
		"GL_COLOR": 0x1800, "GL_DEPTH": 0x1801, "GL_STENCIL": 0x1802,
		"GL_VENDOR": 0x1F00, "GL_RENDERER": 0x1F01, "GL_VERSION": 0x1F02, "GL_EXTENSIONS": 0x1F03,
		"GL_SHADING_LANGUAGE_VERSION": 0x8B8C,
		"GL_NO_ERROR":                 0, "GL_INVALID_ENUM": 0x0500, "GL_INVALID_VALUE": 0x0501,
		"GL_INVALID_OPERATION": 0x0502, "GL_OUT_OF_MEMORY": 0x0505,
		"GL_FLOAT": 0x1406, "GL_DOUBLE": 0x140A, "GL_INT": 0x1404,
		"GL_UNSIGNED_INT": 0x1405, "GL_BYTE": 0x1400, "GL_UNSIGNED_BYTE": 0x1401,
		"GL_SHORT": 0x1402, "GL_UNSIGNED_SHORT": 0x1403, "GL_BOOL": 0x8B56,
		"GL_ARRAY_BUFFER": 0x8892, "GL_ELEMENT_ARRAY_BUFFER": 0x8893,
		"GL_STATIC_DRAW": 0x88E4, "GL_DYNAMIC_DRAW": 0x88E8, "GL_STREAM_DRAW": 0x88E0,
		"GL_VERTEX_SHADER": 0x8B31, "GL_FRAGMENT_SHADER": 0x8B30,
		"GL_COMPILE_STATUS": 0x8B81, "GL_LINK_STATUS": 0x8B82,
		"GL_INFO_LOG_LENGTH": 0x8B84, "GL_SHADER_SOURCE_LENGTH": 0x8B88,
		"GL_TEXTURE0": 0x84C0, "GL_TEXTURE_MIN_FILTER": 0x2801, "GL_TEXTURE_MAG_FILTER": 0x2800,
		"GL_TEXTURE_WRAP_S": 0x2802, "GL_TEXTURE_WRAP_T": 0x2803,
		"GL_LINEAR": 0x2601, "GL_NEAREST": 0x2600, "GL_CLAMP_TO_EDGE": 0x812F,
		"GL_REPEAT": 0x2901, "GL_RGBA": 0x1908, "GL_RGB": 0x1907,
		"GL_RGBA8": 0x8058, "GL_RGB8": 0x8051, "GL_RED": 0x1903,
		"GL_CURRENT_PROGRAM": 0x8B8D, "GL_VIEWPORT": 0x0BA2,
		"GL_MAX_TEXTURE_SIZE": 0x0D33, "GL_MAX_VERTEX_ATTRIBS": 0x8869,
		"GL_ARRAY_BUFFER_BINDING": 0x8894, "GL_ELEMENT_ARRAY_BUFFER_BINDING": 0x8895,
		"GL_VERTEX_ARRAY_BINDING": 0x85B5, "GL_ACTIVE_TEXTURE": 0x84E0,
		"GL_FRONT": 0x0404, "GL_BACK": 0x0405, "GL_FRONT_AND_BACK": 0x0408,
		"GL_FILL": 0x1B02, "GL_LINE": 0x1B01, "GL_POINT": 0x1B00,
		"GL_MODELVIEW_MATRIX": 0x0BA6, "GL_PROJECTION_MATRIX": 0x0BA7,
		"GL_TEXTURE_MATRIX": 0x0BA8, "GL_MATRIX_MODE": 0x0BA0,
		"GL_FRAMEBUFFER": 0x8D40, "GL_RENDERBUFFER": 0x8D41,
		"GL_FRAMEBUFFER_COMPLETE": 0x8CD5, "GL_COLOR_ATTACHMENT0": 0x8CE0,
		"GL_DEPTH_ATTACHMENT":    0x8D00,
		"GL_FRAMEBUFFER_BINDING": 0x8CA6, "GL_RENDERBUFFER_BINDING": 0x8CA7,
		"GL_UNPACK_ALIGNMENT": 0x0CF5, "GL_PACK_ALIGNMENT": 0x0D05,
		"GL_LINEAR_MIPMAP_LINEAR": 0x2703, "GL_TEXTURE_MAX_ANISOTROPY_EXT": 0x84FE,
		"GL_FUNC_ADD": 0x8006, "GL_SRC_ALPHA_SATURATE": 0x0308,
	}
	glConstHolders := []string{
		"org/lwjgl/opengl/GL11", "org/lwjgl/opengl/GL12", "org/lwjgl/opengl/GL13",
		"org/lwjgl/opengl/GL14", "org/lwjgl/opengl/GL15", "org/lwjgl/opengl/GL20",
		"org/lwjgl/opengl/GL21", "org/lwjgl/opengl/GL30", "org/lwjgl/opengl/GL31",
		"org/lwjgl/opengl/GL32", "org/lwjgl/opengl/GL33", "org/lwjgl/opengl/GL40",
		"org/lwjgl/opengl/GL41", "org/lwjgl/opengl/GL42", "org/lwjgl/opengl/GL43",
		"org/lwjgl/opengl/GL44", "org/lwjgl/opengl/GL45", "org/lwjgl/opengl/GL46",
		"org/lwjgl/opengl/GL",
	}
	for _, cls := range glConstHolders {
		for k, v := range consts {
			staticKinds[cls+"."+k] = fmt.Sprintf("lit_%d", v)
		}
	}

	m := intrinsics
	stat := func(owner, name, desc, sym, ret string, params ...string) {
		key := intKey(owner, name, desc)
		if _, exists := m[key]; exists {
			panic("duplicate intrinsic " + owner + "." + name + desc)
		}
		in := &Intrinsic{Sym: sym, Ret: ret, Params: params, Requires: glReq}
		m[key] = in
	}
	inst := func(owner, name, desc, sym, ret string, params ...string) {
		key := intKey(owner, name, desc)
		if _, exists := m[key]; exists {
			panic("duplicate intrinsic " + owner + "." + name + desc)
		}
		in := &Intrinsic{Sym: sym, Ret: ret, Params: append([]string{"i64"}, params...), Instance: true, Recv: true, Requires: glReq}
		m[key] = in
	}

	// GL capabilities and LWJGL Display.
	stat("org/lwjgl/opengl/GL", "createCapabilities", "()Lorg/lwjgl/opengl/GLCapabilities;", "jc_gl_capabilities", "i64")
	stat("org/lwjgl/opengl/GL", "createCapabilities", "(Z)Lorg/lwjgl/opengl/GLCapabilities;", "jc_gl_capabilities_ext", "i64", "i32")
	stat("org/lwjgl/opengl/GL", "getCapabilities", "()Lorg/lwjgl/opengl/GLCapabilities;", "jc_gl_get_capabilities", "i64")
	stat("org/lwjgl/opengl/GL", "setCapabilities", "(Lorg/lwjgl/opengl/GLCapabilities;)V", "jc_gl_set_capabilities", "void", "i64")
	stat("org/lwjgl/opengl/GL", "getFunctionProvider", "()Ljava/lang/Object;", "jc_gl_function_provider0", "i64")
	stat("org/lwjgl/opengl/GL", "getFunctionProvider", "(Ljava/lang/String;)Ljava/lang/Object;", "jc_gl_function_provider1", "i64", "i64")
	stat("org/lwjgl/opengl/Display", "create", "()V", "jc_gl_display_create", "void")
	stat("org/lwjgl/opengl/Display", "create", "(Lorg/lwjgl/opengl/PixelFormat;)V", "jc_gl_display_create_pf", "void", "i64")
	stat("org/lwjgl/opengl/Display", "destroy", "()V", "jc_gl_display_destroy", "void")
	stat("org/lwjgl/opengl/Display", "update", "()V", "jc_gl_display_update", "void")
	stat("org/lwjgl/opengl/Display", "isCreated", "()Z", "jc_gl_display_is_created", "i32")
	stat("org/lwjgl/opengl/Display", "isActive", "()Z", "jc_gl_display_is_created", "i32")
	stat("org/lwjgl/opengl/Display", "processMessages", "()V", "jc_gl_display_update", "void")
	stat("org/lwjgl/opengl/Display", "setTitle", "(Ljava/lang/String;)V", "", "void", "i64")
	stat("org/lwjgl/opengl/Display", "setDisplayMode", "(Lorg/lwjgl/opengl/DisplayMode;)V", "", "void", "i64")
	stat("org/lwjgl/opengl/Display", "setDisplayMode", "(II)V", "jc_gl_display_set_mode", "void", "i32", "i32")
	stat("org/lwjgl/opengl/Display", "getWidth", "()I", "jc_gl_display_width", "i32")
	stat("org/lwjgl/opengl/Display", "getHeight", "()I", "jc_gl_display_height", "i32")
	stat("org/lwjgl/opengl/Display", "sync", "(I)V", "jc_gl_display_sync", "void", "i32")
	inst("org/lwjgl/opengl/DisplayMode", "<init>", "(II)V", "jc_gl_display_mode_init", "void", "i32", "i32")
	inst("org/lwjgl/opengl/DisplayMode", "<init>", "(III)V", "jc_gl_display_mode_init3", "void", "i32", "i32", "i32")
	inst("org/lwjgl/opengl/PixelFormat", "<init>", "()V", "", "void")

	// Core GL11 fixed-function state and drawing.
	core := func(name, desc, ret string, params ...string) {
		stat("org/lwjgl/opengl/GL11", name, desc, "jc_gl_"+name, ret, params...)
	}
	core("glClear", "(I)V", "void", "i32")
	core("glClearColor", "(FFFF)V", "void", "i64", "i64", "i64", "i64")
	core("glClearDepth", "(D)V", "void", "i64")
	core("glClearStencil", "(I)V", "void", "i32")
	core("glEnable", "(I)V", "void", "i32")
	core("glDisable", "(I)V", "void", "i32")
	core("glIsEnabled", "(I)Z", "i32", "i32")
	core("glViewport", "(IIII)V", "void", "i32", "i32", "i32", "i32")
	core("glScissor", "(IIII)V", "void", "i32", "i32", "i32", "i32")
	core("glColor3f", "(FFF)V", "void", "i64", "i64", "i64")
	core("glColor4f", "(FFFF)V", "void", "i64", "i64", "i64", "i64")
	core("glColor3d", "(DDD)V", "void", "i64", "i64", "i64")
	core("glColor4d", "(DDDD)V", "void", "i64", "i64", "i64", "i64")
	core("glColor3fv", "([F)V", "void", "i64")
	core("glColor4fv", "([F)V", "void", "i64")
	core("glColor4ub", "(BBBB)V", "void", "i32", "i32", "i32", "i32")
	core("glBegin", "(I)V", "void", "i32")
	core("glEnd", "()V", "void")
	core("glVertex2f", "(FF)V", "void", "i64", "i64")
	core("glVertex2d", "(DD)V", "void", "i64", "i64")
	core("glVertex2i", "(II)V", "void", "i32", "i32")
	core("glVertex3f", "(FFF)V", "void", "i64", "i64", "i64")
	core("glVertex3d", "(DDD)V", "void", "i64", "i64", "i64")
	core("glVertex3i", "(III)V", "void", "i32", "i32", "i32")
	core("glVertex4f", "(FFFF)V", "void", "i64", "i64", "i64", "i64")
	core("glVertex2fv", "([F)V", "void", "i64")
	core("glVertex3fv", "([F)V", "void", "i64")
	core("glNormal3f", "(FFF)V", "void", "i64", "i64", "i64")
	core("glTexCoord2f", "(FF)V", "void", "i64", "i64")
	core("glTexCoord2d", "(DD)V", "void", "i64", "i64")
	core("glMatrixMode", "(I)V", "void", "i32")
	core("glLoadIdentity", "()V", "void")
	core("glPushMatrix", "()V", "void")
	core("glPopMatrix", "()V", "void")
	core("glOrtho", "(DDDDDD)V", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	core("glFrustum", "(DDDDDD)V", "void", "i64", "i64", "i64", "i64", "i64", "i64")
	core("glTranslatef", "(FFF)V", "void", "i64", "i64", "i64")
	core("glTranslated", "(DDD)V", "void", "i64", "i64", "i64")
	core("glRotatef", "(FFFF)V", "void", "i64", "i64", "i64", "i64")
	core("glRotated", "(DDDD)V", "void", "i64", "i64", "i64", "i64")
	core("glScalef", "(FFF)V", "void", "i64", "i64", "i64")
	core("glScaled", "(DDD)V", "void", "i64", "i64", "i64")
	core("glLoadMatrixf", "([F)V", "void", "i64")
	core("glLoadMatrixd", "([D)V", "void", "i64")
	core("glMultMatrixf", "([F)V", "void", "i64")
	core("glMultMatrixd", "([D)V", "void", "i64")
	core("glFlush", "()V", "void")
	core("glFinish", "()V", "void")
	core("glGetError", "()I", "i32")
	core("glGetString", "(I)Ljava/lang/String;", "i64", "i32")
	core("glGetIntegerv", "(I[I)V", "void", "i32", "i64")
	core("glGetInteger", "(I)I", "i32", "i32")
	core("glGetFloatv", "(I[F)V", "void", "i32", "i64")
	core("glGetBooleanv", "(I[Z)V", "void", "i32", "i64")
	core("glGetDoublev", "(I[D)V", "void", "i32", "i64")
	core("glDepthFunc", "(I)V", "void", "i32")
	core("glDepthMask", "(Z)V", "void", "i32")
	core("glDepthRange", "(DD)V", "void", "i64", "i64")
	core("glBlendFunc", "(II)V", "void", "i32", "i32")
	core("glBlendFuncSeparate", "(IIII)V", "void", "i32", "i32", "i32", "i32")
	core("glBlendEquation", "(I)V", "void", "i32")
	core("glLineWidth", "(F)V", "void", "i64")
	core("glPointSize", "(F)V", "void", "i64")
	core("glPolygonMode", "(II)V", "void", "i32", "i32")
	core("glShadeModel", "(I)V", "void", "i32")
	core("glCullFace", "(I)V", "void", "i32")
	core("glFrontFace", "(I)V", "void", "i32")
	core("glPixelStorei", "(II)V", "void", "i32", "i32")
	core("glActiveTexture", "(I)V", "void", "i32")
	core("glGenTextures", "()I", "i32")
	stat("org/lwjgl/opengl/GL11", "glGenTextures", "([I)V", "jc_gl_glGenTextures_arr", "void", "i64")
	core("glDeleteTextures", "(I)V", "void", "i32")
	stat("org/lwjgl/opengl/GL11", "glDeleteTextures", "([I)V", "jc_gl_glDeleteTextures_arr", "void", "i64")
	core("glBindTexture", "(II)V", "void", "i32", "i32")
	core("glIsTexture", "(I)Z", "i32", "i32")
	core("glTexParameteri", "(III)V", "void", "i32", "i32", "i32")
	core("glTexParameterf", "(IIF)V", "void", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glTexImage2D", "(IIIIIIIILjava/nio/ByteBuffer;)V", "jc_gl_glTexImage2D_bb", "void", "i32", "i32", "i32", "i32", "i32", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glTexImage2D", "(IIIIIIII[B)V", "jc_gl_glTexImage2D_bytes", "void", "i32", "i32", "i32", "i32", "i32", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glTexSubImage2D", "(IIIIIIIILjava/nio/ByteBuffer;)V", "jc_gl_glTexSubImage2D_bb", "void", "i32", "i32", "i32", "i32", "i32", "i32", "i32", "i32", "i64")
	core("glGenLists", "(I)I", "i32", "i32")
	core("glNewList", "(II)V", "void", "i32", "i32")
	core("glEndList", "()V", "void")
	core("glCallList", "(I)V", "void", "i32")
	core("glCallLists", "([B)V", "void", "i64")
	core("glDeleteLists", "(II)V", "void", "i32", "i32")
	core("glDrawArrays", "(III)V", "void", "i32", "i32", "i32")
	core("glDrawElements", "(IIII)V", "void", "i32", "i32", "i32", "i32")
	stat("org/lwjgl/opengl/GL11", "glDrawElements", "(IIILjava/nio/ByteBuffer;)V", "jc_gl_glDrawElements_bb", "void", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glReadPixels", "(IIIIII[B)V", "jc_gl_glReadPixels_bytes", "void", "i32", "i32", "i32", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glReadPixels", "(IIIIIILjava/nio/ByteBuffer;)V", "jc_gl_glReadPixels_bb", "void", "i32", "i32", "i32", "i32", "i32", "i32", "i64")
	core("glEnableClientState", "(I)V", "void", "i32")
	core("glDisableClientState", "(I)V", "void", "i32")
	stat("org/lwjgl/opengl/GL11", "glVertexPointer", "(III[B)V", "jc_gl_glVertexPointer_bytes", "void", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glVertexPointer", "(IIILjava/nio/ByteBuffer;)V", "jc_gl_glVertexPointer_bb", "void", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glColorPointer", "(III[B)V", "jc_gl_glColorPointer_bytes", "void", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL11", "glColorPointer", "(IIILjava/nio/ByteBuffer;)V", "jc_gl_glColorPointer_bb", "void", "i32", "i32", "i32", "i64")
	core("glTexCoordPointer", "(III[B)V", "void", "i32", "i32", "i32", "i64")

	// GL15 buffers.
	buf := func(name, desc, ret string, params ...string) {
		stat("org/lwjgl/opengl/GL15", name, desc, "jc_gl_"+name, ret, params...)
	}
	buf("glGenBuffers", "()I", "i32")
	stat("org/lwjgl/opengl/GL15", "glGenBuffers", "([I)V", "jc_gl_glGenBuffers_arr", "void", "i64")
	buf("glDeleteBuffers", "(I)V", "void", "i32")
	stat("org/lwjgl/opengl/GL15", "glDeleteBuffers", "([I)V", "jc_gl_glDeleteBuffers_arr", "void", "i64")
	buf("glBindBuffer", "(II)V", "void", "i32", "i32")
	stat("org/lwjgl/opengl/GL15", "glBufferData", "(IJI)V", "jc_gl_glBufferData_size", "void", "i32", "i64", "i32")
	stat("org/lwjgl/opengl/GL15", "glBufferData", "(I[FI)V", "jc_gl_glBufferData_farr", "void", "i32", "i64", "i32")
	stat("org/lwjgl/opengl/GL15", "glBufferData", "(I[II)V", "jc_gl_glBufferData_iarr", "void", "i32", "i64", "i32")
	stat("org/lwjgl/opengl/GL15", "glBufferData", "(I[BI)V", "jc_gl_glBufferData_barr", "void", "i32", "i64", "i32")
	stat("org/lwjgl/opengl/GL15", "glBufferData", "(ILjava/nio/ByteBuffer;I)V", "jc_gl_glBufferData_bb", "void", "i32", "i64", "i32")
	stat("org/lwjgl/opengl/GL15", "glBufferSubData", "(IJI[B)V", "jc_gl_glBufferSubData_bytes", "void", "i32", "i64", "i32", "i64")
	stat("org/lwjgl/opengl/GL15", "glBufferSubData", "(IJLjava/nio/ByteBuffer;)V", "jc_gl_glBufferSubData_bb", "void", "i32", "i64", "i64")

	// GL20 shaders and vertex attributes.
	sh := func(name, desc, ret string, params ...string) {
		stat("org/lwjgl/opengl/GL20", name, desc, "jc_gl_"+name, ret, params...)
	}
	sh("glCreateShader", "(I)I", "i32", "i32")
	sh("glShaderSource", "(ILjava/lang/CharSequence;)V", "void", "i32", "i64")
	stat("org/lwjgl/opengl/GL20", "glShaderSource", "(I[Ljava/lang/CharSequence;)V", "jc_gl_glShaderSource_arr", "void", "i32", "i64")
	sh("glCompileShader", "(I)V", "void", "i32")
	sh("glGetShaderiv", "(II[I)V", "void", "i32", "i32", "i64")
	sh("glGetShaderi", "(II)I", "i32", "i32", "i32")
	sh("glGetShaderInfoLog", "(I)Ljava/lang/String;", "i64", "i32")
	sh("glGetShaderSource", "(I)Ljava/lang/String;", "i64", "i32")
	sh("glDeleteShader", "(I)V", "void", "i32")
	sh("glIsShader", "(I)Z", "i32", "i32")
	sh("glCreateProgram", "()I", "i32")
	sh("glAttachShader", "(II)V", "void", "i32", "i32")
	sh("glDetachShader", "(II)V", "void", "i32", "i32")
	sh("glLinkProgram", "(I)V", "void", "i32")
	sh("glUseProgram", "(I)V", "void", "i32")
	sh("glDeleteProgram", "(I)V", "void", "i32")
	sh("glIsProgram", "(I)Z", "i32", "i32")
	sh("glValidateProgram", "(I)V", "void", "i32")
	sh("glGetProgramiv", "(II[I)V", "void", "i32", "i32", "i64")
	sh("glGetProgrami", "(II)I", "i32", "i32", "i32")
	sh("glGetProgramInfoLog", "(I)Ljava/lang/String;", "i64", "i32")
	sh("glBindAttribLocation", "(IILjava/lang/CharSequence;)V", "void", "i32", "i32", "i64")
	sh("glGetAttribLocation", "(ILjava/lang/CharSequence;)I", "i32", "i32", "i64")
	sh("glGetUniformLocation", "(ILjava/lang/CharSequence;)I", "i32", "i32", "i64")
	sh("glUniform1i", "(II)V", "void", "i32", "i32")
	sh("glUniform1f", "(IF)V", "void", "i32", "i64")
	sh("glUniform2f", "(IFF)V", "void", "i32", "i64", "i64")
	sh("glUniform3f", "(IFFF)V", "void", "i32", "i64", "i64", "i64")
	sh("glUniform4f", "(IFFFF)V", "void", "i32", "i64", "i64", "i64", "i64")
	sh("glUniform1fv", "(I[F)V", "void", "i32", "i64")
	sh("glUniform2fv", "(I[F)V", "void", "i32", "i64")
	sh("glUniform3fv", "(I[F)V", "void", "i32", "i64")
	sh("glUniform4fv", "(I[F)V", "void", "i32", "i64")
	sh("glUniformMatrix4fv", "(IZ[F)V", "void", "i32", "i32", "i64")
	sh("glEnableVertexAttribArray", "(I)V", "void", "i32")
	sh("glDisableVertexAttribArray", "(I)V", "void", "i32")
	sh("glVertexAttribPointer", "(IIIZIJ)V", "void", "i32", "i32", "i32", "i32", "i32", "i64")
	stat("org/lwjgl/opengl/GL20", "glVertexAttribPointer", "(IIIZII)V", "jc_gl_glVertexAttribPointer_i", "void", "i32", "i32", "i32", "i32", "i32", "i32")
	stat("org/lwjgl/opengl/GL20", "glVertexAttribPointer", "(IIIZIF)V", "jc_gl_glVertexAttribPointer_f", "void", "i32", "i32", "i32", "i32", "i32", "i64")

	// GL30 vertex arrays and misc.
	v30 := func(name, desc, ret string, params ...string) {
		stat("org/lwjgl/opengl/GL30", name, desc, "jc_gl_"+name, ret, params...)
	}
	v30("glGenVertexArrays", "()I", "i32")
	stat("org/lwjgl/opengl/GL30", "glGenVertexArrays", "([I)V", "jc_gl_glGenVertexArrays_arr", "void", "i64")
	v30("glBindVertexArray", "(I)V", "void", "i32")
	v30("glDeleteVertexArrays", "(I)V", "void", "i32")
	stat("org/lwjgl/opengl/GL30", "glDeleteVertexArrays", "([I)V", "jc_gl_glDeleteVertexArrays_arr", "void", "i64")
	v30("glGenerateMipmap", "(I)V", "void", "i32")
	v30("glGetStringi", "(II)Ljava/lang/String;", "i64", "i32", "i32")
	v30("glBindFragDataLocation", "(IILjava/lang/CharSequence;)V", "void", "i32", "i32", "i64")
}
