package compile

import (
	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// A Comparator built by Comparator.comparing/comparingInt/thenComparing*/
// reversed/nullsFirst/nullsLast. Layout: +8 pointer to the runtime comparator
// state (an immutable list of comparison steps).
const (
	cmpStateOffset = objectHeaderSize
	cmpSize        = objectHeaderSize + 8
)

func (w *World) usesComparator() bool {
	names := map[string]bool{
		"comparing": true, "comparingInt": true, "comparingLong": true, "comparingDouble": true,
		"thenComparing": true, "thenComparingInt": true, "thenComparingLong": true, "thenComparingDouble": true,
		"reversed": true, "nullsFirst": true, "nullsLast": true,
	}
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		for i := 1; i < len(ci.CF.Pool); i++ {
			tag := ci.CF.Pool.Tag(uint16(i))
			if tag != classfile.TagMethodref && tag != classfile.TagInterfaceMethodref {
				continue
			}
			owner, mname, _ := ci.CF.Pool.Member(uint16(i))
			if owner == "java/util/Comparator" && names[mname] {
				return true
			}
			if owner == "java/util/Collections" && mname == "reverseOrder" {
				return true
			}
			if (owner == "java/util/TreeMap" || owner == "java/util/SortedMap" ||
				owner == "java/util/NavigableMap") &&
				(mname == "comparator" || mname == "descendingMap") {
				return true
			}
		}
	}
	return false
}

// buildComparatorClass creates jc/ComparatorImpl implementing compare().
func (w *World) buildComparatorClass() {
	iface := w.mustClass("java/util/Comparator")
	if iface == nil {
		return
	}
	obj := w.mustClass("java/lang/Object")
	sig, err := classfile.ParseMethodSig("(Ljava/lang/Object;Ljava/lang/Object;)I")
	if err != nil {
		return
	}
	cc := &ClassInfo{
		Name: "jc/ComparatorImpl", Synthetic: true, Sup: obj, Ifaces: []*ClassInfo{iface},
		SynFields: []SynField{{Name: "state", Desc: "J"}},
		Statics:   map[string]*StaticField{},
		Methods:   map[string]*MethodInfo{},
		Slots:     map[string]int{},
		Size:      cmpSize,
	}
	cc.Fields = map[string]int{"state J": cmpStateOffset}
	mi := &MethodInfo{Owner: cc, Name: "compare", Desc: "(Ljava/lang/Object;Ljava/lang/Object;)I",
		Sig: sig, Sym: "CMP_0"}
	cc.Methods["compare(Ljava/lang/Object;Ljava/lang/Object;)I"] = mi
	w.Classes[cc.Name] = cc
	w.Order = append(w.Order, cc.Name)
	w.CmpClass = cc
	w.CmpMethod = mi
}

// EmitComparatorBodies emits compare() for the generated comparator class.
// The comparison steps and interface dispatch live in runtime/jc_runtime.c.
func (w *World) EmitComparatorBodies(m *llvm.Module) error {
	if w.CmpMethod == nil {
		return nil
	}
	fn := m.Function(w.CmpMethod.Sym, "i32", []llvm.Arg{{Type: "i64"}, {Type: "i64"}, {Type: "i64"}})
	b := fn.Cur()
	r := b.Call("i32", "@jc_comparator_compare",
		llvm.Arg{Type: "i64", Val: "%a0"},
		llvm.Arg{Type: "i64", Val: "%a1"},
		llvm.Arg{Type: "i64", Val: "%a2"})
	b.Ret("i32", r)
	return nil
}
