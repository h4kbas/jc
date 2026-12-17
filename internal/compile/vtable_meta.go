package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/llvm"
)

// EmitVTableMeta emits the vtable slot name/descriptor metadata used when a
// runtime-defined class overrides methods of a compiled superclass. It is only
// needed (and only emitted) when runtime bytecode definition is possible.
func (w *World) EmitVTableMeta(m *llvm.Module) (string, int) {
	if !w.dynamicCode {
		return "", 0
	}
	type entry struct {
		ci    *ClassInfo
		name  string
		desc  string
		nams  []string
		desc2 []string
	}
	var order []entry
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil || len(ci.VTable) == 0 {
			continue
		}
		e := entry{ci: ci}
		for _, mi := range ci.VTable {
			if mi == nil {
				e.nams = append(e.nams, "")
				e.desc2 = append(e.desc2, "")
				continue
			}
			e.nams = append(e.nams, mi.Name)
			e.desc2 = append(e.desc2, mi.Desc)
		}
		order = append(order, e)
	}
	if len(order) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_vtable_meta = internal global [%d x %%jc_vtable_meta] [", len(order))
	for i, e := range order {
		if i > 0 {
			sb.WriteString(", ")
		}
		nsym := vtableNamesSym(e.ci.Name)
		dsym := vtableDescsSym(e.ci.Name)
		var nb, db strings.Builder
		fmt.Fprintf(&nb, "@%s = internal global [%d x ptr] [", nsym, len(e.nams))
		fmt.Fprintf(&db, "@%s = internal global [%d x ptr] [", dsym, len(e.desc2))
		for j := range e.nams {
			if j > 0 {
				nb.WriteString(", ")
				db.WriteString(", ")
			}
			if e.nams[j] == "" {
				nb.WriteString("ptr null")
				db.WriteString("ptr null")
			} else {
				fmt.Fprintf(&nb, "ptr @raw.%d", w.RawID(e.nams[j]))
				fmt.Fprintf(&db, "ptr @raw.%d", w.RawID(e.desc2[j]))
			}
		}
		nb.WriteString("]")
		db.WriteString("]")
		m.AddGlobal(nb.String())
		m.AddGlobal(db.String())
		fmt.Fprintf(&sb, "%%jc_vtable_meta { ptr @%s, i32 %d, ptr @%s, ptr @%s }",
			classSym(e.ci.Name), len(e.nams), nsym, dsym)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_vtable_meta", len(order)
}

func vtableNamesSym(name string) string { return "VTN_" + mangle(name) }
func vtableDescsSym(name string) string { return "VTD_" + mangle(name) }
