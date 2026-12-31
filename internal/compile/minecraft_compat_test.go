package compile

import (
	"testing"

	"github.com/h4kbas/jc/internal/classfile"
)

func TestRecordSiteUsesFieldHandleNameForLabels(t *testing.T) {
	w := classfile.NewClassWriter(61, classfile.AccPublic|classfile.AccSuper, "demo/ObfRecord", "java/lang/Record")
	w.AddField(classfile.AccPrivate, "a", "I", nil)
	bsmDesc := "(Ljava/lang/invoke/MethodHandles$Lookup;Ljava/lang/String;Ljava/lang/invoke/TypeDescriptor;Ljava/lang/Class;Ljava/lang/String;[Ljava/lang/invoke/MethodHandle;)Ljava/lang/Object;"
	bsmHandle := w.MethodHandle(6, w.Methodref("java/lang/runtime/ObjectMethods", "bootstrap", bsmDesc))
	argClass := w.Class("demo/ObfRecord")
	names := w.String("displayName")
	fieldHandle := w.MethodHandle(1, w.Fieldref("demo/ObfRecord", "a", "I"))
	bsmIdx := w.BootstrapMethod(bsmHandle, argClass, names, fieldHandle)
	siteIdx := w.InvokeDynamic(bsmIdx, "toString", "(Ldemo/ObfRecord;)Ljava/lang/String;")

	cf, err := classfile.Parse(w.Bytes())
	if err != nil {
		t.Fatalf("parse record class: %v", err)
	}
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		t.Fatal("missing bootstrap method")
	}
	rm, err := parseRecordSite(cf, siteIdx, bsm)
	if err != nil {
		t.Fatalf("parseRecordSite: %v", err)
	}
	if len(rm.Parts) != 1 {
		t.Fatalf("parts = %d, want 1", len(rm.Parts))
	}
	part := rm.Parts[0]
	if part.Name != "displayName" {
		t.Fatalf("display label = %q, want displayName", part.Name)
	}
	if part.FieldName != "a" {
		t.Fatalf("field name = %q, want a", part.FieldName)
	}

	world := NewWorld(nil)
	object := world.mustClass("java/lang/Object")
	ci := &ClassInfo{Name: rm.Class, CF: cf, Sup: object,
		Fields: map[string]int{}, Statics: map[string]*StaticField{}, Methods: map[string]*MethodInfo{}, Slots: map[string]int{}}
	world.Classes[ci.Name] = ci
	world.Order = append(world.Order, ci.Name)
	if err := world.layout(); err != nil {
		t.Fatalf("layout: %v", err)
	}
	if _, err := world.FieldOffset(rm.Class, part.FieldName, part.Desc); err != nil {
		t.Fatalf("record field %q missing: %v", part.FieldName, err)
	}
	if _, err := world.FieldOffset(rm.Class, part.Name, part.Desc); err == nil {
		t.Fatalf("display label %q should not be a field", part.Name)
	}
}

func TestMinecraftFilesWriteStringBuiltins(t *testing.T) {
	for _, desc := range []string{
		"(Ljava/nio/file/Path;Ljava/lang/CharSequence;[Ljava/nio/file/OpenOption;)Ljava/nio/file/Path;",
		"(Ljava/nio/file/Path;Ljava/lang/CharSequence;Ljava/nio/charset/Charset;[Ljava/nio/file/OpenOption;)Ljava/nio/file/Path;",
	} {
		if intrinsics[intKey("java/nio/file/Files", "writeString", desc)] == nil {
			t.Fatalf("missing Files.writeString%s", desc)
		}
	}
}

func TestMinecraftOptionalBridgesRegistered(t *testing.T) {
	for _, owner := range []string{
		"org/apache/log4j/Logger", "org/apache/log4j/Level",
		"io/netty/internal/tcnative/SSL", "io/netty/internal/tcnative/SSLContext",
		"com/github/luben/zstd/Zstd",
		"com/aayushatharva/brotli4j/encoder/BrotliEncoderChannel",
	} {
		if _, ok := builtinDefs[owner]; !ok {
			t.Fatalf("missing builtin %s", owner)
		}
	}
	if _, ok := staticKinds["org/apache/log4j/Level.INFO"]; !ok {
		t.Fatal("missing Log4j Level.INFO constant")
	}
	if _, ok := staticKinds["io/netty/internal/tcnative/SSL.SSL_ERROR_SSL"]; !ok {
		t.Fatal("missing tcnative SSL constant")
	}
	if in := intrinsics[intKey("com/sun/jna/Pointer", "getWideString", "(J)Ljava/lang/String;")]; in == nil || in.Sym != "jc_jna_pointer_getWideString" {
		t.Fatal("missing JNA Pointer.getWideString intrinsic")
	}
	if in := intrinsics[intKey("io/netty/internal/tcnative/Library", "initialize", "(Ljava/lang/String;Ljava/lang/String;)Z")]; in == nil || in.Sym != "jc_mc_tcnative_library_initialize" {
		t.Fatal("missing failing tcnative Library.initialize stub")
	}
}
