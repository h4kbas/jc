package compile

import (
	"fmt"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// EmitDebugTables emits AOT method bytecode, line and local-variable metadata
// used by JVMTI/JDWP breakpoints, line tables and stack frame inspection.
func (w *World) EmitDebugTables(m *llvm.Module) (string, int, string, int) {
	if !w.DebugBuild() {
		return "null", 0, "null", 0
	}
	type classEntry struct {
		name string
		src  int
	}
	var classes []classEntry
	type methodEntry struct {
		ci       *ClassInfo
		m        *classfile.Method
		codeSym  string
		lineSym  string
		localSym string
		lines    []lineEntry
		locals   []localEntry
	}
	var methods []methodEntry
	for _, cname := range w.Order {
		ci := w.Classes[cname]
		if ci.CF == nil {
			continue
		}
		if ci.CF.SourceFile != "" {
			classes = append(classes, classEntry{name: cname, src: w.RawID(ci.CF.SourceFile)})
		}
		for _, cfm := range ci.CF.Methods {
			if cfm.Code == nil || len(cfm.Code.Bytes) == 0 {
				continue
			}
			me := methodEntry{ci: ci, m: cfm}
			lineMap := cfm.Code.LineNumberTable(ci.CF.Pool)
			keys := make([]int, 0, len(lineMap))
			for pc := range lineMap {
				keys = append(keys, int(pc))
			}
			sort.Ints(keys)
			for _, pc := range keys {
				me.lines = append(me.lines, lineEntry{bci: pc, line: int(lineMap[uint16(pc)])})
			}
			for _, lv := range cfm.Code.LocalVariableTable(ci.CF.Pool) {
				me.locals = append(me.locals, localEntry{
					name: lv.Name, desc: lv.Descriptor,
					start: int(lv.StartPC), length: int(lv.Length), slot: int(lv.Index),
				})
			}
			methods = append(methods, me)
		}
	}

	debugClassSym, debugClassCount := "null", 0
	if len(classes) > 0 {
		var sb strings.Builder
		debugClassSym = "@jc_debug_classes"
		debugClassCount = len(classes)
		fmt.Fprintf(&sb, "@jc_debug_classes = internal global [%d x %%jc_debug_class] [", len(classes))
		for i, c := range classes {
			if i > 0 {
				sb.WriteString(", ")
			}
			fmt.Fprintf(&sb, "%%jc_debug_class { ptr @%s, ptr @raw.%d }", classSym(c.name), c.src)
		}
		sb.WriteString("]")
		m.AddGlobal(sb.String())
	}

	debugMethodSym, debugMethodCount := "null", 0
	if len(methods) > 0 {
		debugMethodSym = "@jc_debug_methods"
		debugMethodCount = len(methods)
		for i := range methods {
			me := &methods[i]
			codeName := fmt.Sprintf("DBG_code_%d", i)
			me.codeSym = "ptr @" + codeName
			code := me.m.Code.Bytes
			m.AddGlobal(fmt.Sprintf("@%s = private unnamed_addr constant [%d x i8] c\"%s\"",
				codeName, len(code), escapeIR(string(code))))
			if len(me.lines) > 0 {
				lineName := fmt.Sprintf("DBG_lines_%d", i)
				me.lineSym = "ptr @" + lineName
				var lb strings.Builder
				fmt.Fprintf(&lb, "@%s = internal global [%d x %%jc_debug_line] [", lineName, len(me.lines))
				for j, ln := range me.lines {
					if j > 0 {
						lb.WriteString(", ")
					}
					fmt.Fprintf(&lb, "%%jc_debug_line { i32 %d, i32 %d }", ln.bci, ln.line)
				}
				lb.WriteString("]")
				m.AddGlobal(lb.String())
			} else {
				me.lineSym = "ptr null"
			}
			if len(me.locals) > 0 {
				localName := fmt.Sprintf("DBG_locals_%d", i)
				me.localSym = "ptr @" + localName
				var lb strings.Builder
				fmt.Fprintf(&lb, "@%s = internal global [%d x %%jc_debug_local] [", localName, len(me.locals))
				for j, lv := range me.locals {
					if j > 0 {
						lb.WriteString(", ")
					}
					fmt.Fprintf(&lb, "%%jc_debug_local { ptr @raw.%d, ptr @raw.%d, i32 %d, i32 %d, i32 %d, i32 0 }",
						w.RawID(lv.name), w.RawID(lv.desc), lv.start, lv.length, lv.slot)
				}
				lb.WriteString("]")
				m.AddGlobal(lb.String())
			} else {
				me.localSym = "ptr null"
			}
		}
		var sb strings.Builder
		fmt.Fprintf(&sb, "@jc_debug_methods = internal global [%d x %%jc_debug_method] [", len(methods))
		for i, me := range methods {
			if i > 0 {
				sb.WriteString(", ")
			}
			fmt.Fprintf(&sb, "%%jc_debug_method { ptr @%s, ptr @raw.%d, ptr @raw.%d, %s, i32 %d, i32 %d, i32 %d, i32 %d, %s, i32 %d, i32 0, %s, i32 %d, i32 0 }",
				classSym(me.ci.Name), w.RawID(me.m.Name), w.RawID(me.m.Descriptor),
				me.codeSym, len(me.m.Code.Bytes), int(me.m.Code.MaxLocals), int(me.m.Code.MaxStack),
				int(me.m.AccessFlags), me.lineSym, len(me.lines), me.localSym, len(me.locals))
		}
		sb.WriteString("]")
		m.AddGlobal(sb.String())
	}
	return debugClassSym, debugClassCount, debugMethodSym, debugMethodCount
}

type lineEntry struct{ bci, line int }
type localEntry struct {
	name, desc    string
	start, length int
	slot          int
}
