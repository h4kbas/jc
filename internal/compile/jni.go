package compile

import (
	"fmt"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// EmitJNIWrapper emits the Java-side trampoline for a native method. It packs
// the receiver/arguments into an i64 array and hands control to the runtime,
// which resolves the JNI symbol and performs the C ABI call.
func EmitJNIWrapper(w *World, m *llvm.Module, ci *ClassInfo, mi *MethodInfo) {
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
	fn := m.Function(mi.Sym, ret, params)
	b := fn.Cur()
	n := len(mi.Sig.Params)
	recv := "0"
	argBase := 0
	if !mi.Static {
		recv = "%a0"
		argBase = 1
	}
	args := "null"
	if n > 0 {
		all := b.Alloca(fmt.Sprintf("[%d x i64]", n), "jniargs")
		for i := 0; i < n; i++ {
			p := b.GEP1("i64", all, fmt.Sprint(i))
			b.Store("i64", fmt.Sprintf("%%a%d", argBase+i), p)
		}
		args = all
	}
	sync := 0
	if mi.M != nil && mi.M.AccessFlags&classfile.AccSynchronized != 0 {
		sync = 1
	}
	static := 0
	if mi.Static {
		static = 1
	}
	callArgs := []llvm.Arg{
		{Type: "ptr", Val: "@" + classSym(ci.Name)},
		{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(mi.Name))},
		{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(mi.Desc))},
		{Type: "i32", Val: fmt.Sprint(static)},
		{Type: "i32", Val: fmt.Sprint(sync)},
		{Type: "i64", Val: recv},
		{Type: "ptr", Val: args},
		{Type: "i32", Val: fmt.Sprint(n)},
	}
	res := b.Call("i64", "@jc_jni_invoke_native", callArgs...)
	if ret == "void" {
		b.RetVoid()
		return
	}
	b.Ret("i64", res)
}

// EmitJNITables emits per-class method and field metadata used by the JNIEnv
// lookup and upcall functions. Native methods point at their generated
// trampolines, so upcalls can also re-enter Java and native code uniformly.
func (w *World) EmitJNITables(m *llvm.Module) (string, int) {
	type jniMethodEntry struct {
		ci     *ClassInfo
		name   string
		desc   string
		sym    string
		access uint16
		static bool
		ctor   bool
		native bool
	}
	type jniFieldEntry struct {
		ci     *ClassInfo
		name   string
		desc   string
		access uint16
		static bool
		sym    string
		offset int
	}
	byClass := map[*ClassInfo][]jniMethodEntry{}
	fields := map[*ClassInfo][]jniFieldEntry{}
	var order []*ClassInfo
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		var ms []jniMethodEntry
		for _, cfm := range ci.CF.Methods {
			if cfm.Name == "<clinit>" {
				continue
			}
			mi := ci.Methods[cfm.Name+cfm.Descriptor]
			if mi == nil {
				continue
			}
			sym := ""
			if w.IsReached(mi.Sym) && (cfm.Code != nil || cfm.AccessFlags&classfile.AccNative != 0) {
				sym = mi.Sym
			}
			ms = append(ms, jniMethodEntry{
				ci: ci, name: cfm.Name, desc: cfm.Descriptor, sym: sym,
				access: cfm.AccessFlags, static: cfm.AccessFlags&classfile.AccStatic != 0,
				ctor: cfm.Name == "<init>", native: cfm.AccessFlags&classfile.AccNative != 0,
			})
		}
		sort.Slice(ms, func(i, j int) bool {
			if ms[i].name != ms[j].name {
				return ms[i].name < ms[j].name
			}
			return ms[i].desc < ms[j].desc
		})
		var fs []jniFieldEntry
		for _, f := range ci.CF.Fields {
			key := f.Name + f.Descriptor
			if f.AccessFlags&classfile.AccStatic != 0 {
				sf := ci.Statics[key]
				if sf == nil {
					continue
				}
				fs = append(fs, jniFieldEntry{ci: ci, name: f.Name, desc: f.Descriptor,
					access: f.AccessFlags, static: true, sym: sf.Sym})
				continue
			}
			off, ok := ci.Fields[key]
			if !ok {
				continue
			}
			fs = append(fs, jniFieldEntry{ci: ci, name: f.Name, desc: f.Descriptor,
				access: f.AccessFlags, offset: off})
		}
		sort.Slice(fs, func(i, j int) bool {
			if fs[i].name != fs[j].name {
				return fs[i].name < fs[j].name
			}
			return fs[i].desc < fs[j].desc
		})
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
	fmt.Fprintf(&sb, "@jc_jni_classes = internal global [%d x %%jc_jni_class] [", len(order))
	for i, ci := range order {
		if i > 0 {
			sb.WriteString(", ")
		}
		ms := byClass[ci]
		fs := fields[ci]
		msym, mcount := "ptr null", 0
		if len(ms) > 0 {
			msym = "ptr @" + jniMethodsSym(ci.Name)
			mcount = len(ms)
			var mb strings.Builder
			fmt.Fprintf(&mb, "@%s = internal global [%d x %%jc_jni_method] [", jniMethodsSym(ci.Name), len(ms))
			for j, rm := range ms {
				if j > 0 {
					mb.WriteString(", ")
				}
				fn := "ptr null"
				if rm.sym != "" {
					fn = "ptr @" + rm.sym
				}
				flags := 0
				if rm.static {
					flags |= 1
				}
				if rm.ctor {
					flags |= 2
				}
				if rm.native {
					flags |= 4
				}
				fmt.Fprintf(&mb, "%%jc_jni_method { ptr @%s, ptr @raw.%d, ptr @raw.%d, %s, i32 %d, i32 %d }",
					classSym(ci.Name), w.RawID(rm.name), w.RawID(rm.desc), fn, rm.access, flags)
			}
			mb.WriteString("]")
			m.AddGlobal(mb.String())
		}
		fsym, fcount := "ptr null", 0
		if len(fs) > 0 {
			fsym = "ptr @" + jniFieldsSym(ci.Name)
			fcount = len(fs)
			var fb strings.Builder
			fmt.Fprintf(&fb, "@%s = internal global [%d x %%jc_jni_field] [", jniFieldsSym(ci.Name), len(fs))
			for j, rf := range fs {
				if j > 0 {
					fb.WriteString(", ")
				}
				addr := "i64 0"
				if rf.static {
					addr = "i64 ptrtoint (ptr @" + rf.sym + " to i64)"
				}
				flags := 0
				if rf.static {
					flags = 1
				}
				fmt.Fprintf(&fb, "%%jc_jni_field { ptr @%s, ptr @raw.%d, ptr @raw.%d, %s, i32 %d, i32 %d, i32 %d, i32 0 }",
					classSym(ci.Name), w.RawID(rf.name), w.RawID(rf.desc), addr, rf.offset, rf.access, flags)
			}
			fb.WriteString("]")
			m.AddGlobal(fb.String())
		}
		fmt.Fprintf(&sb, "%%jc_jni_class { ptr @%s, %s, i32 %d, i32 0, %s, i32 %d, i32 0 }",
			classSym(ci.Name), msym, mcount, fsym, fcount)
	}
	sb.WriteString("]")
	m.AddGlobal(sb.String())
	return "@jc_jni_classes", len(order)
}

func jniMethodsSym(class string) string { return "JM_" + mangle(class) }
func jniFieldsSym(class string) string  { return "JF_" + mangle(class) }
