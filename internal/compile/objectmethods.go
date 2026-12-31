package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// recordMethod describes one ObjectMethods bootstrap call site: the generated
// toString/equals/hashCode of a record.
type recordMethod struct {
	Class string
	Name  string
	Parts []recordPart
}

type recordPart struct {
	Name      string // display label from the ObjectMethods names argument
	FieldName string // actual backing field/accessor name from the handle
	Type      classfile.Type
	Desc      string
}

// parseRecordSite decodes a java/lang/runtime/ObjectMethods bootstrap.
func parseRecordSite(cf *classfile.Class, idx uint16, bsm *classfile.BootstrapMethod) (*recordMethod, error) {
	_, siteName, desc := cf.Pool.InvokeDynamic(idx)
	if len(bsm.Args) < 2 {
		return nil, fmt.Errorf("invokedynamic %s%s: ObjectMethods bootstrap has %d arguments", siteName, desc, len(bsm.Args))
	}
	rm := &recordMethod{Class: cf.Pool.ClassName(bsm.Args[0]), Name: siteName}
	names := strings.Split(cf.Pool.StringConst(bsm.Args[1]), ";")
	for i, arg := range bsm.Args[2:] {
		_, _, name, gdesc := cf.Pool.MethodHandle(arg)
		if name == "" {
			return nil, fmt.Errorf("invokedynamic %s: component %d has no accessor", siteName, i)
		}
		// Bootstrap arguments are field handles ("T") or accessor handles
		// ("()T"); both name the record component.
		fdesc := gdesc
		if strings.HasPrefix(gdesc, "()") {
			fdesc = gdesc[2:]
		}
		if fdesc == "" {
			return nil, fmt.Errorf("invokedynamic %s: component %s has descriptor %q", siteName, name, gdesc)
		}
		t, err := classfile.ParseFieldType(fdesc)
		if err != nil {
			return nil, fmt.Errorf("invokedynamic %s: component %s: %w", siteName, name, err)
		}
		label := name
		if i < len(names) && names[i] != "" {
			label = names[i]
		}
		rm.Parts = append(rm.Parts, recordPart{Name: label, FieldName: name, Type: t, Desc: fdesc})
	}
	return rm, nil
}

// emitRecordMethod lowers a record's generated toString/equals/hashCode.
func (l *lowerer) emitRecordMethod(in classfile.Instr, before, after []byte, rm *recordMethod) error {
	_, _, desc := l.cf.Pool.InvokeDynamic(in.Idx)
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		return fmt.Errorf("record %s.%s: %w", rm.Class, rm.Name, err)
	}
	vals := l.popN(before, len(sig.Params))
	if len(vals) == 0 {
		return fmt.Errorf("record %s.%s: no receiver argument", rm.Class, rm.Name)
	}
	self := vals[0]
	switch rm.Name {
	case "toString":
		return l.emitRecordToString(in, rm, self, after)
	case "hashCode":
		return l.emitRecordHashCode(in, rm, self, after)
	case "equals":
		if len(vals) != 2 {
			return fmt.Errorf("record %s.equals: %d arguments", rm.Class, len(vals))
		}
		return l.emitRecordEquals(in, rm, self, vals[1], after)
	}
	return fmt.Errorf("record %s: unsupported ObjectMethods method %q", rm.Class, rm.Name)
}

func (l *lowerer) recordField(rm *recordMethod, part recordPart, obj string) (string, error) {
	off, err := l.w.FieldOffset(rm.Class, part.FieldName, part.Desc)
	if err != nil {
		return "", err
	}
	p := l.b.GEP1("i8", l.asObj(obj), fmt.Sprint(off))
	return l.loadVal(p), nil
}

func (l *lowerer) emitRecordToString(in classfile.Instr, rm *recordMethod, self string, after []byte) error {
	l.setPC(in.PC)
	sb := l.fromPtr(l.callRet("ptr", "jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym("java/lang/StringBuilder")}))
	l.callRet("void", "jc_sb_init", llvm.Arg{Type: "i64", Val: sb})
	appendLit := func(s string) {
		id := l.w.StrID(s)
		v := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
		l.callRet("void", "jc_sb_append_str", llvm.Arg{Type: "i64", Val: sb}, llvm.Arg{Type: "i64", Val: v})
	}
	appendLit(recordSimpleName(rm.Class) + "[")
	for i, part := range rm.Parts {
		if i > 0 {
			appendLit(", ")
		}
		appendLit(part.Name + "=")
		v, err := l.recordField(rm, part, self)
		if err != nil {
			return err
		}
		if err := l.appendTyped(sb, part.Type, v); err != nil {
			return err
		}
	}
	appendLit("]")
	l.push(after, l.callRet("i64", "jc_sb_to_string", llvm.Arg{Type: "i64", Val: sb}))
	return nil
}

func (l *lowerer) emitRecordHashCode(in classfile.Instr, rm *recordMethod, self string, after []byte) error {
	l.setPC(in.PC)
	h := "0"
	for _, part := range rm.Parts {
		v, err := l.recordField(rm, part, self)
		if err != nil {
			return err
		}
		hi := l.componentHash(part.Type, v)
		h = l.b.Binop("mul", "i32", h, "31")
		h = l.b.Binop("add", "i32", h, hi)
	}
	l.push(after, l.sext32(h))
	return nil
}

// componentHash matches the JVM's per-component hash used by records.
func (l *lowerer) componentHash(t classfile.Type, v string) string {
	switch t.Kind {
	case classfile.Void:
		return "0"
	case classfile.Boolean:
		cond := l.b.Icmp("ne", "i32", l.trunc32(v), "0")
		return l.b.Select(cond, "i32", "1231", "1237")
	case classfile.Long:
		return l.trunc32(l.b.Binop("xor", "i64", v, l.b.Binop("lshr", "i64", v, "32")))
	case classfile.Double:
		bits := l.callRet("i64", "jc_double_bits", llvm.Arg{Type: "i64", Val: v})
		return l.trunc32(l.b.Binop("xor", "i64", bits, l.b.Binop("lshr", "i64", bits, "32")))
	case classfile.Float:
		return l.callRet("i32", "jc_float_bits", llvm.Arg{Type: "i64", Val: v})
	case classfile.Object, classfile.Array:
		isNull := l.b.Icmp("eq", "i64", v, "0")
		hash := l.callRet("i32", "jc_obj_hashCode", llvm.Arg{Type: "i64", Val: v})
		return l.b.Select(isNull, "i32", "0", hash)
	}
	return l.trunc32(v)
}

func (l *lowerer) emitRecordEquals(in classfile.Instr, rm *recordMethod, self, other string, after []byte) error {
	l.setPC(in.PC)
	fn := l.fn
	resP := l.b.Alloca("i32", "omres")
	l.b.Store("i32", "1", resP)
	done := fmt.Sprintf("omdone%d", in.PC)
	fail := fmt.Sprintf("omfail%d", in.PC)
	l.b.Br(fmt.Sprintf("omnull%d", in.PC))

	// Null or foreign types are not equal.
	nullCheck := fn.Block(fmt.Sprintf("omnull%d", in.PC))
	l.b = nullCheck
	isNull := nullCheck.Icmp("eq", "i64", other, "0")
	nullCheck.CondBr(isNull, fail, fmt.Sprintf("ominst%d", in.PC))

	inst := fn.Block(fmt.Sprintf("ominst%d", in.PC))
	l.b = inst
	ok := inst.Call("i32", "@jc_instanceof", llvm.Arg{Type: "i64", Val: other},
		llvm.Arg{Type: "ptr", Val: "@" + classSym(rm.Class)})
	notInst := inst.Icmp("eq", "i32", ok, "0")
	inst.CondBr(notInst, fail, fmt.Sprintf("omcmp%d_0", in.PC))

	for i, part := range rm.Parts {
		check := fn.Block(fmt.Sprintf("omcmp%d_%d", in.PC, i))
		l.b = check
		a, err := l.recordField(rm, part, self)
		if err != nil {
			return err
		}
		off, err := l.w.FieldOffset(rm.Class, part.FieldName, part.Desc)
		if err != nil {
			return err
		}
		bp := check.GEP1("i8", l.asObj(other), fmt.Sprint(off))
		b := check.Load("i64", bp)
		var same string
		switch part.Type.Kind {
		case classfile.Object, classfile.Array:
			same = check.Icmp("ne", "i32",
				check.Call("i32", "@jc_obj_equals", llvm.Arg{Type: "i64", Val: a}, llvm.Arg{Type: "i64", Val: b}), "0")
		case classfile.Float:
			same = check.Icmp("eq", "i32",
				check.Call("i32", "@jc_float_compare", llvm.Arg{Type: "i64", Val: a}, llvm.Arg{Type: "i64", Val: b}), "0")
		case classfile.Double:
			same = check.Icmp("eq", "i32",
				check.Call("i32", "@jc_double_compare", llvm.Arg{Type: "i64", Val: a}, llvm.Arg{Type: "i64", Val: b}), "0")
		case classfile.Long:
			same = check.Icmp("eq", "i64", a, b)
		default:
			same = check.Icmp("eq", "i32", check.Cast("trunc", "i64", "i32", a), check.Cast("trunc", "i64", "i32", b))
		}
		next := fmt.Sprintf("omcmp%d_%d", in.PC, i+1)
		check.CondBr(same, next, fail)
	}
	last := fn.Block(fmt.Sprintf("omcmp%d_%d", in.PC, len(rm.Parts)))
	l.b = last
	last.Br(done)

	failBlock := fn.Block(fail)
	failBlock.Store("i32", "0", resP)
	failBlock.Br(done)

	res := fn.Block(done)
	l.b = res
	resv := res.Load("i32", resP)
	l.push(after, l.sext32(resv))
	return nil
}

// recordSimpleName mirrors Class.getSimpleName for a record.
func recordSimpleName(internal string) string {
	name := internal
	if i := strings.LastIndexByte(name, '/'); i >= 0 {
		name = name[i+1:]
	}
	if i := strings.LastIndexByte(name, '$'); i >= 0 {
		name = name[i+1:]
	}
	// Local and anonymous classes carry a numeric prefix after the '$'
	// (e.g. Outer$1Local); Class.getSimpleName strips it.
	i := 0
	for i < len(name) && name[i] >= '0' && name[i] <= '9' {
		i++
	}
	return name[i:]
}
