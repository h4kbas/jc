package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/llvm"
)

// EmitResources embeds classpath resources for getResourceAsStream,
// Properties.load and ServiceLoader.
func (w *World) EmitResources(m *llvm.Module) (string, int) {
	if !w.needsResources || len(w.Resources) == 0 {
		return "", 0
	}
	var sb strings.Builder
	for i, r := range w.Resources {
		m.AddGlobal(fmt.Sprintf("@jc_resdata.%d = private unnamed_addr constant %s", i, byteArrayLit(r.Data)))
	}
	fmt.Fprintf(&sb, "@jc_resources = internal global [%d x %%jc_resource] [", len(w.Resources))
	for i, r := range w.Resources {
		if i > 0 {
			sb.WriteString(", ")
		}
		urlRef := "ptr null"
		if r.URL != "" {
			urlRef = fmt.Sprintf("ptr @raw.%d", w.RawID(r.URL))
		}
		fmt.Fprintf(&sb, "%%jc_resource { ptr @raw.%d, ptr @jc_resdata.%d, i32 %d, %s }",
			w.RawID(r.Name), i, len(r.Data), urlRef)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_resources", len(w.Resources)
}

// byteArrayLit renders a byte slice as an LLVM constant with an exact length.
func byteArrayLit(data []byte) string {
	if len(data) == 0 {
		return "[1 x i8] zeroinitializer"
	}
	var sb strings.Builder
	sb.WriteString(fmt.Sprintf("[%d x i8] c\"", len(data)))
	sb.WriteString(escapeIR(string(data)))
	sb.WriteString("\"")
	return sb.String()
}
