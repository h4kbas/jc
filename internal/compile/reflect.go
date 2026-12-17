package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// reflectMethod and reflectField are one entry of a class's reflection table.
type reflectMethod struct {
	ci         *ClassInfo
	name       string
	desc       string
	sym        string
	access     uint16
	ctor       bool
	static     bool
	pcount     int
	params     []classfile.Parameter
	exceptions []string
}

type reflectField struct {
	name   string
	desc   string
	access uint16
	static bool
	sym    string
	offset int
}

// EmitReflectTables emits the per-class method/field metadata used by
// Class.forName, Method.invoke, Constructor.newInstance and Field get/set.
func (w *World) EmitReflectTables(m *llvm.Module) (string, int) {
	byClass := map[*ClassInfo][]reflectMethod{}
	fields := map[*ClassInfo][]reflectField{}
	var order []*ClassInfo
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		var ms []reflectMethod
		for _, cfm := range ci.CF.Methods {
			if cfm.Name == "<clinit>" {
				continue
			}
			mi := ci.Methods[cfm.Name+cfm.Descriptor]
			if mi == nil {
				continue
			}
			abstract := cfm.AccessFlags&classfile.AccAbstract != 0
			native := cfm.AccessFlags&classfile.AccNative != 0
			if cfm.Code == nil && !abstract && !native {
				continue
			}
			if (cfm.Code != nil || native) && !w.IsReached(mi.Sym) {
				continue
			}
			pcount := len(mi.Sig.Params)
			static := cfm.AccessFlags&classfile.AccStatic != 0
			if !static {
				pcount++
			}
			sym := ""
			if cfm.Code != nil || native {
				sym = mi.Sym
			}
			ms = append(ms, reflectMethod{
				ci: ci, name: cfm.Name, desc: cfm.Descriptor, sym: sym,
				access: cfm.AccessFlags, ctor: cfm.Name == "<init>", static: static, pcount: pcount,
				params: cfm.Parameters, exceptions: append([]string(nil), cfm.Exceptions...),
			})
		}
		var fs []reflectField
		for _, f := range ci.CF.Fields {
			key := f.Name + f.Descriptor
			if f.AccessFlags&classfile.AccStatic != 0 {
				sf := ci.Statics[key]
				if sf == nil || !w.IsReached("") {
					// static slots exist even when unused at runtime
				}
				if sf == nil {
					continue
				}
				fs = append(fs, reflectField{name: f.Name, desc: f.Descriptor,
					access: f.AccessFlags, static: true, sym: sf.Sym})
				continue
			}
			off, ok := ci.Fields[key]
			if !ok {
				continue
			}
			fs = append(fs, reflectField{name: f.Name, desc: f.Descriptor,
				access: f.AccessFlags, offset: off})
		}
		if len(ms) == 0 && len(fs) == 0 {
			continue
		}
		byClass[ci] = ms
		fields[ci] = fs
		order = append(order, ci)
	}
	if len(order) == 0 {
		return "", 0
	}
	var sb strings.Builder
	fmt.Fprintf(&sb, "@jc_reflect = internal global [%d x %%jc_reflect_class] [", len(order))
	for i, ci := range order {
		if i > 0 {
			sb.WriteString(", ")
		}
		ms := byClass[ci]
		fs := fields[ci]
		msym, mcount := "ptr null", 0
		if len(ms) > 0 {
			msym = "ptr @" + reflectMethodsSym(ci.Name)
			mcount = len(ms)
			var mb strings.Builder
			fmt.Fprintf(&mb, "@%s = internal global [%d x %%jc_reflect_method] [", reflectMethodsSym(ci.Name), len(ms))
			for j, rm := range ms {
				if j > 0 {
					mb.WriteString(", ")
				}
				ctor := 0
				if rm.ctor {
					ctor = 1
				}
				fn := "ptr null"
				if rm.sym != "" {
					fn = "ptr @" + rm.sym
				}
				paramNames, paramAccess, paramCount := "ptr null", "ptr null", 0
				if len(rm.params) > 0 {
					paramCount = len(rm.params)
					namesSym := fmt.Sprintf("PN_%s_%d", mangle(ci.Name), j)
					accessSym := fmt.Sprintf("PA_%s_%d", mangle(ci.Name), j)
					var nb strings.Builder
					fmt.Fprintf(&nb, "@%s = internal global [%d x ptr] [", namesSym, len(rm.params))
					for k, prm := range rm.params {
						if k > 0 {
							nb.WriteString(", ")
						}
						if prm.Name != "" {
							fmt.Fprintf(&nb, "ptr @raw.%d", w.RawID(prm.Name))
						} else {
							nb.WriteString("ptr null")
						}
					}
					nb.WriteString("]")
					m.AddGlobal(nb.String())
					var ab strings.Builder
					fmt.Fprintf(&ab, "@%s = internal global [%d x i32] [", accessSym, len(rm.params))
					for k, prm := range rm.params {
						if k > 0 {
							ab.WriteString(", ")
						}
						fmt.Fprintf(&ab, "i32 %d", prm.AccessFlags)
					}
					ab.WriteString("]")
					m.AddGlobal(ab.String())
					paramNames = "ptr @" + namesSym
					paramAccess = "ptr @" + accessSym
				}
				excPtr, excCount := "ptr null", 0
				if len(rm.exceptions) > 0 {
					excSym := fmt.Sprintf("RMX_%s_%d", mangle(ci.Name), j)
					var xb strings.Builder
					fmt.Fprintf(&xb, "@%s = internal global [%d x ptr] [", excSym, len(rm.exceptions))
					for k, ex := range rm.exceptions {
						if k > 0 {
							xb.WriteString(", ")
						}
						fmt.Fprintf(&xb, "ptr @%s", classSym(ex))
					}
					xb.WriteString("]")
					m.AddGlobal(xb.String())
					excPtr = "ptr @" + excSym
					excCount = len(rm.exceptions)
				}
				fmt.Fprintf(&mb, "%%jc_reflect_method { ptr @raw.%d, ptr @raw.%d, %s, i32 %d, i32 %d, i32 %d, i32 0, %s, %s, i32 %d, i32 0, %s, i32 %d, i32 0 }",
					w.RawID(rm.name), w.RawID(rm.desc), fn, rm.access, rm.pcount, ctor,
					paramNames, paramAccess, paramCount, excPtr, excCount)
			}
			mb.WriteString("]")
			m.AddGlobal(mb.String())
		}
		fsym, fcount := "ptr null", 0
		if len(fs) > 0 {
			fsym = "ptr @" + reflectFieldsSym(ci.Name)
			fcount = len(fs)
			var fb strings.Builder
			fmt.Fprintf(&fb, "@%s = internal global [%d x %%jc_reflect_field] [", reflectFieldsSym(ci.Name), len(fs))
			for j, rf := range fs {
				if j > 0 {
					fb.WriteString(", ")
				}
				addr := "i64 0"
				if rf.static {
					addr = "i64 ptrtoint (ptr @" + rf.sym + " to i64)"
				}
				fmt.Fprintf(&fb, "%%jc_reflect_field { ptr @raw.%d, ptr @raw.%d, %s, i32 %d, i32 %d }",
					w.RawID(rf.name), w.RawID(rf.desc), addr, rf.offset, rf.access)
			}
			fb.WriteString("]")
			m.AddGlobal(fb.String())
		}
		init := "ptr null"
		if w.InitSet[ci.Name] {
			init = "ptr @" + ensureSym(ci.Name)
		}
		fmt.Fprintf(&sb, "%%jc_reflect_class { ptr @%s, %s, i32 %d, %s, i32 %d, %s }",
			classSym(ci.Name), msym, mcount, fsym, fcount, init)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_reflect", len(order)
}

func reflectMethodsSym(class string) string { return "RM_" + mangle(class) }
func reflectFieldsSym(class string) string  { return "RF_" + mangle(class) }

// EmitReflectionStub emits a method body that throws at runtime. It is used for
// methods that only reflection can reach and whose bytecode needs JDK APIs the
// compiler cannot lower.
func EmitReflectionStub(w *World, mod *llvm.Module, mi *MethodInfo) {
	ret := "i64"
	if mi.Sig.Return.Kind == classfile.Void {
		ret = "void"
	}
	var params []llvm.Arg
	if !mi.Static {
		params = append(params, llvm.Arg{Type: "i64"})
	}
	for range mi.Sig.Params {
		params = append(params, llvm.Arg{Type: "i64"})
	}
	fn := mod.Function(mi.Sym, ret, params)
	b := fn.Cur()
	name := mi.Owner.Name + "." + mi.Name
	b.CallVoid("@jc_unsupported_method", llvm.Arg{Type: "ptr", Val: "@raw." + fmt.Sprint(w.RawID(name))})
	if ret == "void" {
		b.RetVoid()
		return
	}
	b.Ret("i64", "0")
}
