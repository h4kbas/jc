package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/llvm"
)

// AotRedefineEnabled reports whether the compiled image can redefine or
// retransform its AOT classes. Native JVMTI agents need the debug runtime,
// while java.lang.instrument and the Attach API are detected from reachable
// classes.
func (w *World) AotRedefineEnabled() bool {
	if w.buildFlagsSet {
		return w.aotRedefine
	}
	if w.DebugBuild() {
		return true
	}
	for _, name := range w.Order {
		if strings.HasPrefix(name, "java/lang/instrument/") ||
			strings.HasPrefix(name, "sun/instrument/") ||
			strings.HasPrefix(name, "com/sun/tools/attach/") ||
			name == "jc/Attach" {
			return true
		}
	}
	return false
}

// HasAOTBytes reports whether the loader kept the original class-file bytes for
// a compiled class.
func (w *World) HasAOTBytes(ci *ClassInfo) bool {
	if ci == nil || ci.CF == nil || w.Loader == nil {
		return false
	}
	raw, ok := w.Loader.RawBytes(ci.Name)
	return ok && len(raw) > 0
}

// EmitAotBytesTable emits the original class-file bytes for AOT classes so the
// runtime can validate, retransform and redefine them.
func (w *World) EmitAotBytesTable(m *llvm.Module) (string, int) {
	if !w.AotRedefineEnabled() {
		return "null", 0
	}
	type entry struct {
		ci  *ClassInfo
		raw []byte
	}
	var entries []entry
	for _, name := range w.Order {
		ci := w.Classes[name]
		if !w.HasAOTBytes(ci) {
			continue
		}
		raw, _ := w.Loader.RawBytes(name)
		entries = append(entries, entry{ci: ci, raw: raw})
	}
	if len(entries) == 0 {
		return "null", 0
	}
	for i, e := range entries {
		m.AddGlobal(fmt.Sprintf("@AOTB_%d = internal constant [%d x i8] c\"%s\"",
			i, len(e.raw), escapeIR(string(e.raw))))
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_aot_classes = internal global [%d x %%jc_aot_class_bytes] [", len(entries))
	for i, e := range entries {
		if i > 0 {
			sb.WriteString(", ")
		}
		fmt.Fprintf(&sb, "%%jc_aot_class_bytes { ptr @%s, ptr @AOTB_%d, i32 %d, i32 0 }",
			classSym(e.ci.Name), i, len(e.raw))
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_aot_classes", len(entries)
}
