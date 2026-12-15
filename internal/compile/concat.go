package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// emitIndy dispatches an invokedynamic instruction on its bootstrap method.
func (l *lowerer) emitIndy(in classfile.Instr, before, after []byte) error {
	bsmIdx, name, desc := l.cf.Pool.InvokeDynamic(in.Idx)
	bsm := l.cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return fmt.Errorf("invokedynamic %s%s: bootstrap method #%d is missing", name, desc, bsmIdx)
	}
	_, owner, bsmName, _ := l.cf.Pool.MethodHandle(bsm.MethodHandle)
	switch owner {
	case "java/lang/invoke/LambdaMetafactory":
		return l.emitInvokedynamic(in, before, after)
	case "java/lang/invoke/StringConcatFactory":
		return l.emitConcat(in, before, after, bsmName, bsm)
	case "java/lang/runtime/ObjectMethods":
		rm, err := parseRecordSite(l.cf, in.Idx, bsm)
		if err != nil {
			return err
		}
		return l.emitRecordMethod(in, before, after, rm)
	case "java/lang/invoke/ConstantBootstraps":
		return l.emitIndyConstantBootstrap(in, before, after)
	case "java/lang/runtime/SwitchBootstraps":
		return l.emitSwitchBootstrap(in, before, after, bsmName, bsm)
	}
	return fmt.Errorf("invokedynamic %s%s: unsupported bootstrap %s.%s", name, desc, owner, bsmName)
}

// emitConcat lowers StringConcatFactory call sites into StringBuilder appends.
func (l *lowerer) emitConcat(in classfile.Instr, before, after []byte, bsmName string, bsm *classfile.BootstrapMethod) error {
	_, siteName, desc := l.cf.Pool.InvokeDynamic(in.Idx)
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		return fmt.Errorf("invokedynamic %s: %w", siteName, err)
	}
	if l.w.mustClass("java/lang/StringBuilder") == nil {
		return fmt.Errorf("invokedynamic %s: StringBuilder is not available", siteName)
	}
	vals := l.popN(before, len(sig.Params))
	l.setPC(in.PC)

	recipe := strings.Repeat("\u0001", len(sig.Params))
	var constants []string
	if bsmName == "makeConcatWithConstants" && len(bsm.Args) > 0 {
		recipe = l.cf.Pool.StringConst(bsm.Args[0])
		for _, a := range bsm.Args[1:] {
			constants = append(constants, l.cf.Pool.StringConst(a))
		}
	}
	sb := l.fromPtr(l.callRet("ptr", "jc_alloc", llvm.Arg{Type: "ptr", Val: "@" + classSym("java/lang/StringBuilder")}))
	l.callRet("void", "jc_sb_init", llvm.Arg{Type: "i64", Val: sb})

	argi, coni := 0, 0
	var literal strings.Builder
	flushLiteral := func() {
		if literal.Len() == 0 {
			return
		}
		id := l.w.StrID(literal.String())
		v := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
		l.callRet("void", "jc_sb_append_str", llvm.Arg{Type: "i64", Val: sb}, llvm.Arg{Type: "i64", Val: v})
		literal.Reset()
	}
	for _, ch := range recipe {
		switch ch {
		case '\u0001':
			flushLiteral()
			if argi >= len(vals) {
				return fmt.Errorf("invokedynamic %s: recipe has more arguments than the call site", siteName)
			}
			if err := l.appendTyped(sb, sig.Params[argi], vals[argi]); err != nil {
				return err
			}
			argi++
		case '\u0002':
			flushLiteral()
			if coni >= len(constants) {
				return fmt.Errorf("invokedynamic %s: recipe references a missing constant", siteName)
			}
			lit := constants[coni]
			coni++
			id := l.w.StrID(lit)
			v := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
			l.callRet("void", "jc_sb_append_str", llvm.Arg{Type: "i64", Val: sb}, llvm.Arg{Type: "i64", Val: v})
		default:
			literal.WriteRune(ch)
		}
	}
	flushLiteral()
	res := l.callRet("i64", "jc_sb_to_string", llvm.Arg{Type: "i64", Val: sb})
	l.push(after, res)
	return nil
}

// appendTyped appends one concatenation operand with the JVM's formatting.
func (l *lowerer) appendTyped(sb string, t classfile.Type, val string) error {
	call := func(sym, typ string) {
		v := val
		if typ == "i32" {
			v = l.trunc32(val)
		}
		l.callRet("void", sym, llvm.Arg{Type: "i64", Val: sb}, llvm.Arg{Type: typ, Val: v})
	}
	switch t.Kind {
	case classfile.Boolean:
		call("jc_sb_append_bool", "i32")
	case classfile.Char:
		call("jc_sb_append_char", "i32")
	case classfile.Float:
		call("jc_sb_append_float", "i64")
	case classfile.Double:
		call("jc_sb_append_double", "i64")
	case classfile.Long:
		call("jc_sb_append_long", "i64")
	case classfile.Byte, classfile.Short, classfile.Int:
		call("jc_sb_append_int", "i32")
	case classfile.Void:
		return fmt.Errorf("void operand in string concatenation")
	default:
		call("jc_sb_append_obj", "i64")
	}
	return nil
}

// concatSite reports the literal strings a StringConcatFactory call site
// interns, so reachability can keep them alive.
func (w *World) concatSite(cf *classfile.Class, idx uint16) ([]string, bool) {
	bsmIdx, _, _ := cf.Pool.InvokeDynamic(idx)
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, false
	}
	_, owner, bsmName, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner != "java/lang/invoke/StringConcatFactory" {
		return nil, false
	}
	var out []string
	if bsmName == "makeConcatWithConstants" && len(bsm.Args) > 0 {
		out = append(out, cf.Pool.StringConst(bsm.Args[0]))
		for _, a := range bsm.Args[1:] {
			out = append(out, cf.Pool.StringConst(a))
		}
	}
	return out, true
}
