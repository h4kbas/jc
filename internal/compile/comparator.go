package compile

import (
	"fmt"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// A Comparator built by Comparator.comparing/comparingInt/thenComparing*/reversed.
// Layout: +8 fn (Function or ToIntFunction, 0 = identity), +16 kind (0 object,
// 1 int), +24 tiebreak fn, +32 tiebreak kind, +40 reversed flag.
const (
	cmpFnOffset   = objectHeaderSize
	cmpKindOffset = objectHeaderSize + 8
	cmpFn2Offset  = objectHeaderSize + 16
	cmpKind2Off   = objectHeaderSize + 24
	cmpRevOffset  = objectHeaderSize + 32
	cmpSize       = objectHeaderSize + 40
)

func (w *World) usesComparator() bool {
	names := map[string]bool{
		"comparing": true, "comparingInt": true,
		"thenComparing": true, "thenComparingInt": true, "reversed": true,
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
		SynFields: []SynField{
			{Name: "fn", Desc: "J"}, {Name: "kind", Desc: "I"},
			{Name: "fn2", Desc: "J"}, {Name: "kind2", Desc: "I"},
			{Name: "rev", Desc: "I"},
		},
		Statics: map[string]*StaticField{},
		Methods: map[string]*MethodInfo{},
		Slots:   map[string]int{},
		Size:    cmpSize,
	}
	cc.Fields = map[string]int{
		"fn J": cmpFnOffset, "kind I": cmpKindOffset,
		"fn2 J": cmpFn2Offset, "kind2 I": cmpKind2Off, "rev I": cmpRevOffset,
	}
	mi := &MethodInfo{Owner: cc, Name: "compare", Desc: "(Ljava/lang/Object;Ljava/lang/Object;)I",
		Sig: sig, Sym: "CMP_0"}
	cc.Methods["compare(Ljava/lang/Object;Ljava/lang/Object;)I"] = mi
	w.Classes[cc.Name] = cc
	w.Order = append(w.Order, cc.Name)
	w.CmpClass = cc
	w.CmpMethod = mi
}

// applyKey emits a key extractor call for one value and returns the key value.
func (w *World) applyKey(l *lowerer, fnv, kindv, aval, tag string) string {
	b := l.b
	res := b.Alloca("i64", "ck"+tag)
	b.Store("i64", aval, res)
	isInt := b.Binop("icmp ne", "i32", kindv, "0")
	b.CondBr(isInt, "ki"+tag, "ko"+tag)
	fn := l.fn
	b = fn.Block("ki" + tag)
	l.b = b
	ik := b.Load("ptr", l.asObj(fnv))
	ia := l.callRet("ptr", "jc_itab_lookup", llvm.Arg{Type: "ptr", Val: ik},
		llvm.Arg{Type: "ptr", Val: "@" + classSym("java/util/function/ToIntFunction")},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID("applyAsInt"))},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID("(Ljava/lang/Object;)I"))})
	iv := b.CallFrom("i32", ia, "", llvm.Arg{Type: "i64", Val: fnv}, llvm.Arg{Type: "i64", Val: aval})
	b.Store("i64", l.sext32(iv), res)
	b.Br("kd" + tag)
	b = fn.Block("ko" + tag)
	l.b = b
	ofn := b.Load("ptr", l.asObj(fnv))
	oa := l.callRet("ptr", "jc_itab_lookup", llvm.Arg{Type: "ptr", Val: ofn},
		llvm.Arg{Type: "ptr", Val: "@" + classSym("java/util/function/Function")},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID("apply"))},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID("(Ljava/lang/Object;)Ljava/lang/Object;"))})
	ov := b.CallFrom("i64", oa, "", llvm.Arg{Type: "i64", Val: fnv}, llvm.Arg{Type: "i64", Val: aval})
	b.Store("i64", ov, res)
	b.Br("kd" + tag)
	b = fn.Block("kd" + tag)
	l.b = b
	return b.Load("i64", res)
}

// cmpKeys compares two keys and returns -1/0/1.
func (w *World) cmpKeys(l *lowerer, ka, kb, kindv, tag string) string {
	b := l.b
	res := b.Alloca("i32", "cc"+tag)
	isInt := b.Binop("icmp ne", "i32", kindv, "0")
	b.CondBr(isInt, "ci"+tag, "co"+tag)
	fn := l.fn
	b = fn.Block("ci" + tag)
	l.b = b
	d := b.Binop("sub", "i64", ka, kb)
	lt := b.Binop("icmp slt", "i64", d, "0")
	gt := b.Binop("icmp sgt", "i64", d, "0")
	one := b.Select(lt, "i32", "-1", "0")
	minusOne := b.Select(gt, "i32", "1", "0")
	r := b.Binop("add", "i32", one, minusOne)
	b.Store("i32", r, res)
	b.Br("cd" + tag)
	b = fn.Block("co" + tag)
	l.b = b
	n := l.callRet("i32", "jc_natural_compare", llvm.Arg{Type: "i64", Val: ka}, llvm.Arg{Type: "i64", Val: kb})
	b.Store("i32", n, res)
	b.Br("cd" + tag)
	b = fn.Block("cd" + tag)
	l.b = b
	return b.Load("i32", res)
}

// EmitComparatorBodies emits compare() for the generated comparator class.
func (w *World) EmitComparatorBodies(m *llvm.Module) error {
	if w.CmpMethod == nil {
		return nil
	}
	fn := m.Function(w.CmpMethod.Sym, "i32", []llvm.Arg{{Type: "i64"}, {Type: "i64"}, {Type: "i64"}})
	b := fn.Cur()
	l := &lowerer{w: w, ci: w.CmpClass, fn: fn, b: b}
	self := l.asObj("%a0")
	fn1 := b.Load("i64", b.GEP1("i8", self, fmt.Sprint(cmpFnOffset)))
	kind1 := b.Load("i32", b.GEP1("i8", self, fmt.Sprint(cmpKindOffset)))
	fn2 := b.Load("i64", b.GEP1("i8", self, fmt.Sprint(cmpFn2Offset)))
	kind2 := b.Load("i32", b.GEP1("i8", self, fmt.Sprint(cmpKind2Off)))
	rev := b.Load("i32", b.GEP1("i8", self, fmt.Sprint(cmpRevOffset)))

	b2 := l.b
	kaP := b2.Alloca("i64", "coka")
	kbP := b2.Alloca("i64", "cokb")
	b2.Store("i64", "%a1", kaP)
	b2.Store("i64", "%a2", kbP)
	has1 := b2.Binop("icmp ne", "i64", b2.Load("i64", b2.GEP1("i8", self, fmt.Sprint(cmpFnOffset))), "0")
	b2.CondBr(has1, "k1", "c1")

	fn.Block("k1")
	l.b = fn.Cur()
	l.b.Store("i64", w.applyKey(l, fn1, kind1, "%a1", "1a"), kaP)
	l.b.Store("i64", w.applyKey(l, fn1, kind1, "%a2", "1b"), kbP)
	l.b.Br("c1")

	b = fn.Block("c1")
	l.b = b
	c1 := w.cmpKeys(l, l.b.Load("i64", kaP), l.b.Load("i64", kbP), kind1, "1")
	b = l.b
	nonZero := b.Binop("icmp ne", "i32", c1, "0")
	rev1 := b.Binop("icmp ne", "i32", rev, "0")
	nv := b.Binop("sub", "i32", "0", c1)
	r1 := b.Select(rev1, "i32", nv, c1)
	b.CondBr(nonZero, "r1", "tie")

	b = fn.Block("r1")
	b.Ret("i32", r1)

	b = fn.Block("tie")
	l.b = b
	has2 := b.Binop("icmp ne", "i64", fn2, "0")
	b.CondBr(has2, "k2", "zero")

	b = fn.Block("k2")
	l.b = b
	k2a := w.applyKey(l, fn2, kind2, "%a1", "2a")
	k2b := w.applyKey(l, fn2, kind2, "%a2", "2b")
	c2 := w.cmpKeys(l, k2a, k2b, kind2, "2")
	b = l.b
	rev2 := b.Binop("icmp ne", "i32", rev, "0")
	nv2 := b.Binop("sub", "i32", "0", c2)
	b.Ret("i32", b.Select(rev2, "i32", nv2, c2))

	b = fn.Block("zero")
	b.Ret("i32", "0")
	return nil
}
