package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// switch label kinds shared between the lowering code and the runtime helper.
const (
	switchLabelClass  = 0
	switchLabelString = 1
	switchLabelInt    = 2
)

type switchLabel struct {
	Kind  int
	Class string
	Str   string
	Int   int32
}

type switchSite struct {
	Kind   string // typeSwitch or enumSwitch
	Labels []switchLabel
}

type switchTable struct {
	Sym    string
	Labels []switchLabel
}

// parseSwitchSite decodes a java.lang.runtime.SwitchBootstraps call site.
func parseSwitchSite(cf *classfile.Class, idx uint16, bsm *classfile.BootstrapMethod) (*switchSite, error) {
	bsmIdx, name, desc := cf.Pool.InvokeDynamic(idx)
	_ = bsmIdx
	if bsm == nil {
		return nil, fmt.Errorf("invokedynamic %s%s: bootstrap method is missing", name, desc)
	}
	_, owner, bsmName, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner != "java/lang/runtime/SwitchBootstraps" {
		return nil, fmt.Errorf("invokedynamic %s%s: unsupported bootstrap %s.%s", name, desc, owner, bsmName)
	}
	if bsmName != "typeSwitch" && bsmName != "enumSwitch" {
		return nil, fmt.Errorf("invokedynamic %s%s: unsupported SwitchBootstraps method %s", name, desc, bsmName)
	}
	site := &switchSite{Kind: bsmName}
	for i, arg := range bsm.Args {
		switch cf.Pool.Tag(arg) {
		case classfile.TagClass:
			class := cf.Pool.ClassName(arg)
			if class == "" {
				return nil, fmt.Errorf("invokedynamic %s%s: label %d has an empty class name", name, desc, i)
			}
			site.Labels = append(site.Labels, switchLabel{Kind: switchLabelClass, Class: class})
		case classfile.TagString:
			site.Labels = append(site.Labels, switchLabel{Kind: switchLabelString, Str: cf.Pool.StringConst(arg)})
		case classfile.TagInteger:
			site.Labels = append(site.Labels, switchLabel{Kind: switchLabelInt, Int: cf.Pool.IntConst(arg)})
		default:
			return nil, fmt.Errorf("invokedynamic %s%s: unsupported SwitchBootstraps label %d tag %d",
				name, desc, i, cf.Pool.Tag(arg))
		}
	}
	return site, nil
}

// switchSiteInfo reports a SwitchBootstraps call site without failing.
func (w *World) switchSiteInfo(cf *classfile.Class, idx uint16) (*switchSite, bool) {
	bsmIdx, _, _ := cf.Pool.InvokeDynamic(idx)
	bsm := cf.Bootstrap(bsmIdx)
	if bsm == nil {
		return nil, false
	}
	_, owner, _, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
	if owner != "java/lang/runtime/SwitchBootstraps" {
		return nil, false
	}
	site, err := parseSwitchSite(cf, idx, bsm)
	if err != nil {
		return nil, false
	}
	return site, true
}

func (l *lowerer) emitSwitchBootstrap(in classfile.Instr, before, after []byte, bsmName string, bsm *classfile.BootstrapMethod) error {
	site, err := parseSwitchSite(l.cf, in.Idx, bsm)
	if err != nil {
		return err
	}
	_, _, desc := l.cf.Pool.InvokeDynamic(in.Idx)
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		return fmt.Errorf("SwitchBootstraps.%s %s: %w", bsmName, desc, err)
	}
	if len(sig.Params) != 2 || sig.Return.Kind != classfile.Int {
		return fmt.Errorf("SwitchBootstraps.%s %s: expected (Object,int)int", bsmName, desc)
	}
	vals := l.popN(before, 2)
	selector := vals[0]
	restart := l.trunc32(vals[1])
	l.setPC(in.PC)
	sym := fmt.Sprintf("SWL_%s_%d", mangle(l.mi.Sym), in.PC)
	l.w.SwitchTables = append(l.w.SwitchTables, switchTable{Sym: sym, Labels: site.Labels})
	labelPtr := "null"
	if len(site.Labels) > 0 {
		labelPtr = "@" + sym
	}
	fn := "jc_switch_type"
	if site.Kind == "enumSwitch" {
		fn = "jc_switch_enum"
	}
	res := l.callRet("i32", fn,
		llvm.Arg{Type: "i64", Val: selector},
		llvm.Arg{Type: "i32", Val: restart},
		llvm.Arg{Type: "ptr", Val: labelPtr},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(len(site.Labels))})
	l.push(after, l.sext32(res))
	return nil
}

func (w *World) emitSwitchTables(m *llvm.Module) {
	for _, t := range w.SwitchTables {
		if len(t.Labels) == 0 {
			continue
		}
		parts := make([]string, 0, len(t.Labels))
		for _, lab := range t.Labels {
			switch lab.Kind {
			case switchLabelClass:
				parts = append(parts, fmt.Sprintf("%%jc_switch_label { i32 %d, i32 0, ptr @%s }",
					switchLabelClass, classSym(lab.Class)))
			case switchLabelString:
				id := w.StrID(lab.Str)
				parts = append(parts, fmt.Sprintf("%%jc_switch_label { i32 %d, i32 0, ptr @str.%d }",
					switchLabelString, id))
			case switchLabelInt:
				parts = append(parts, fmt.Sprintf("%%jc_switch_label { i32 %d, i32 %d, ptr null }",
					switchLabelInt, lab.Int))
			}
		}
		m.AddGlobal(fmt.Sprintf("@%s = internal global [%d x %%jc_switch_label] [%s]",
			t.Sym, len(parts), strings.Join(parts, ", ")))
	}
}
