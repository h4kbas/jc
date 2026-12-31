package compile

import (
	"fmt"
	"math"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// lowerOpts customises a lowered function. It is used to emit specialized
// factory clones that write their returned object into a caller stack slot.
type lowerOpts struct {
	sym     string
	allocPC int
}

// LowerMethod emits one Java method as LLVM IR.
func LowerMethod(w *World, ci *ClassInfo, mi *MethodInfo, mod *llvm.Module) error {
	return lowerMethod(w, ci, mi, mod, nil)
}

func lowerMethod(w *World, ci *ClassInfo, mi *MethodInfo, mod *llvm.Module, opts *lowerOpts) error {
	cf := ci.CF
	m := mi.M
	if m.Code == nil {
		return nil
	}
	var an *Analysis
	var err error
	if w.methodAnalyses != nil {
		an = w.methodAnalyses[mi.Sym]
	}
	if an == nil {
		an, err = analyze(cf, m, w)
		if err != nil {
			return err
		}
	}
	ret := "i64"
	if mi.Sig.Return.Kind == classfile.Void {
		ret = "void"
	}
	params := []llvm.Arg{}
	if !mi.Static {
		params = append(params, llvm.Arg{Type: "i64"})
	}
	for range mi.Sig.Params {
		params = append(params, llvm.Arg{Type: "i64"})
	}
	fnSym := mi.Sym
	allocPtr := ""
	if opts != nil {
		if opts.sym != "" {
			fnSym = opts.sym
		}
		if opts.allocPC >= 0 {
			allocPtr = fmt.Sprintf("%%a%d", len(params))
			params = append(params, llvm.Arg{Type: "ptr"})
		}
	}
	fn := mod.Function(fnSym, ret, params)
	// Keep Java method entry points cache-line aligned so generated hot loops
	// do not shift across fetch boundaries when runtime code size changes.
	fn.SetAttrs("uwtable alignstack(16) align 64")
	var bounds map[int]boundsCheck
	if !w.checkOnly {
		bounds = analyzeBounds(cf, m, an)
	}
	synchronized := m.AccessFlags&classfile.AccSynchronized != 0
	l := &lowerer{
		w: w, ci: ci, cf: cf, mi: mi, a: an, fn: fn, mod: mod,
		bounds:    bounds,
		maxLocals: int(m.Code.MaxLocals), maxStack: int(m.Code.MaxStack),
		labels: map[int]string{}, hasHandlers: len(m.Code.Exceptions) > 0 || synchronized,
		traceOn: w.Traces, debugHooks: w.DebugBuild(),
		stackAllocs: map[int]*stackAlloc{},
		stackCalls:  map[int]callStackSite{}, allocPtrs: map[int]string{},
	}
	if opts != nil && opts.allocPC >= 0 && allocPtr != "" {
		l.allocPtrs[opts.allocPC] = allocPtr
	}
	var plan *escapePlan
	if w.checkOnly {
		plan = &escapePlan{}
	} else {
		plan, err = w.analyzeMethodEscape(ci, mi, an)
		if err != nil {
			return err
		}
	}
	stackSites := plan.newSites
	if w.Traces {
		l.lines = map[int]int{}
		for pc, line := range m.Code.LineNumberTable(cf.Pool) {
			l.lines[int(pc)] = int(line)
		}
	}
	l.localsType = fmt.Sprintf("[%d x i64]", maxInt(l.maxLocals, 1))
	l.stackType = fmt.Sprintf("[%d x i64]", maxInt(l.maxStack, 1))
	entry := fn.Cur()
	l.b = entry
	l.localsP = entry.Alloca(l.localsType, "locals")
	l.stackP = entry.Alloca(l.stackType, "stack")
	if l.hasHandlers || l.w.Traces || l.w.Frames {
		l.frameP = entry.Alloca("ptr", "frame")
	}
	if len(stackSites) > 0 || len(plan.callSites) > 0 {
		allSites := map[int]int{}
		for pc, site := range stackSites {
			allSites[pc] = site.size
		}
		for pc, site := range plan.callSites {
			allSites[pc] = site.size
			l.stackCalls[pc] = site
		}
		pcs := make([]int, 0, len(allSites))
		for pc := range allSites {
			pcs = append(pcs, pc)
		}
		sort.Ints(pcs)
		for _, pc := range pcs {
			words := (allSites[pc] + 7) / 8
			if words < 1 {
				words = 1
			}
			name := l.fn.Tmp()
			entry.Raw("%s = alloca [%d x i64], align 8", name, words)
			l.stackAllocs[pc] = &stackAlloc{ptr: name, words: words}
		}
	}

	// Copy parameters into local slots.
	slot := 0
	arg := 0
	if !mi.Static {
		l.storeVal(l.localPtr(0), "%a0")
		arg = 1
		slot = 1
	}
	for i := range mi.Sig.Params {
		l.storeVal(l.localPtr(slot), fmt.Sprintf("%%a%d", arg+i))
		slot += mi.Sig.Params[i].Kind.Slots()
	}
	// Track the defining loader of the executing class so static field
	// accesses and class initialisation are scoped to the right class copy.
	l.enterClass = "@" + classSym(ci.Name)
	if mi.Static {
		l.enterSelf = "0"
	} else {
		l.enterSelf = "%a0"
	}
	loaderSlot := entry.Alloca("i64", "loader")
	if l.w.AotRedefineEnabled() && l.w.HasAOTBytes(ci) {
		argc := len(mi.Sig.Params)
		if !mi.Static {
			argc++
		}
		l.emitAotRedefineCheck(argc)
	}
	// Guard against native stack exhaustion before touching the frame.
	l.b.CallVoid("@jc_stack_check")
	prevLoader := l.b.Call("i64", "@jc_method_enter",
		llvm.Arg{Type: "ptr", Val: l.enterClass}, llvm.Arg{Type: "i64", Val: l.enterSelf})
	l.b.Store("i64", prevLoader, loaderSlot)
	l.loaderP = loaderSlot
	// Entry safepoint poll so long-running calls observe collector requests.
	l.safepointPoll()
	if l.debugHooks {
		l.emitDebugMethodEntry()
	}

	if mi.M.AccessFlags&classfile.AccSynchronized != 0 {
		mon := l.loadVal(l.localPtr(0))
		if mi.Static {
			mon = l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(ci.Name)))
		}
		l.b.CallVoid("@jc_monitor_enter", llvm.Arg{Type: "i64", Val: mon})
		l.syncMon = mon
	}

	if l.hasHandlers || l.w.Traces || l.w.Frames {
		f := l.b.Call("ptr", "@jc_frame_push")
		l.b.Store("ptr", f, l.frameP)
		if l.w.Traces || l.w.Frames {
			l.b.CallVoid("@jc_frame_meta", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(ci.Name))},
				llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(m.Name))})
			if ci.CF.SourceFile != "" {
				l.b.CallVoid("@jc_frame_source", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", w.RawID(ci.CF.SourceFile))})
			}
			if l.w.Frames && !l.w.Traces {
				firstLine := 0
				for _, ln := range m.Code.LineNumberTable(cf.Pool) {
					if firstLine == 0 || int(ln) < firstLine {
						firstLine = int(ln)
					}
				}
				if firstLine > 0 {
					l.b.CallVoid("@jc_set_pc_line", llvm.Arg{Type: "i32", Val: "0"},
						llvm.Arg{Type: "i32", Val: fmt.Sprint(firstLine)})
				}
			}
		}
		if l.hasHandlers {
			l.b.CallVoid("@jc_frame_arm")
			r := l.callSetjmp(l.b, f)
			failed := l.b.Icmp("ne", "i32", r, "0")
			l.b.CondBr(failed, "catch", l.label(0))
		} else {
			l.b.Br(l.label(0))
		}
	} else {
		l.b.Br(l.label(0))
	}

	leaders := map[int]bool{0: true}
	subReturns := subroutineReturnPCs(an.Instrs)
	for _, in := range an.Instrs {
		if _, reachable := an.Before[in.PC]; !reachable {
			continue
		}
		op := in.Op
		if in.Wide {
			op = in.WideOp
		}
		switch {
		case op == classfile.OpJsr || op == classfile.OpJsrW:
			leaders[in.Off] = true
		case op == classfile.OpRet:
			for _, pc := range subReturns {
				leaders[pc] = true
			}
		case in.IsBranch():
			leaders[in.Off] = true
			leaders[in.PC+in.Len] = true
		case in.Op == classfile.OpTableswitch || in.Op == classfile.OpLookupswitch:
			for _, t := range in.Jmp {
				leaders[t] = true
			}
			leaders[in.Def] = true
			leaders[in.PC+in.Len] = true
		case in.IsReturn():
			leaders[in.PC+in.Len] = true
		}
	}
	for _, e := range m.Code.Exceptions {
		leaders[int(e.HandlerPC)] = true
	}

	var b *llvm.Block
	for _, in := range an.Instrs {
		if _, reachable := an.Before[in.PC]; !reachable {
			continue
		}
		if leaders[in.PC] || b == nil {
			if l.b != nil && l.b.Term == "" {
				l.b.Br(l.label(in.PC))
			}
			b = fn.Block(l.label(in.PC))
			l.b = b
		}
		if l.b.Term != "" {
			return fmt.Errorf("%s.%s: instruction at %d after terminator", cf.Name, m.Name, in.PC)
		}
		if err := l.emit(in); err != nil {
			return fmt.Errorf("%s.%s at pc %d (%s): %w", cf.Name, m.Name, in.PC, classfile.OpcodeName(in.Op), err)
		}
	}
	if l.b != nil && l.b.Term == "" {
		l.b.Unreachable()
	}
	if l.hasHandlers {
		if err := l.emitHandlerDispatch(); err != nil {
			return err
		}
	}
	return nil
}

// callSetjmp emits the platform setjmp call into a handler frame. Windows
// routes setjmp through _setjmpex; AArch64 also needs the entry stack pointer.
func (l *lowerer) callSetjmp(b *llvm.Block, frame string) string {
	if strings.Contains(l.w.Target, "windows") {
		var ctx string
		if strings.HasPrefix(l.w.Target, "aarch64") {
			ctx = b.Call("ptr", "@llvm.sponentry.p0")
		} else {
			ctx = b.Call("ptr", "@llvm.frameaddress.p0", llvm.Arg{Type: "i32", Val: "0"})
		}
		return b.Call("i32", "@__intrinsic_setjmpex",
			llvm.Arg{Type: "ptr", Val: frame}, llvm.Arg{Type: "ptr", Val: ctx})
	}
	return b.Call("i32", "@setjmp", llvm.Arg{Type: "ptr", Val: frame})
}

func maxInt(a, b int) int {
	if a > b {
		return a
	}
	return b
}

type lowerer struct {
	w           *World
	ci          *ClassInfo
	cf          *classfile.Class
	mi          *MethodInfo
	a           *Analysis
	fn          *llvm.Func
	mod         *llvm.Module
	b           *llvm.Block
	bounds      map[int]boundsCheck
	localsP     string
	stackP      string
	frameP      string
	loaderP     string
	enterClass  string
	enterSelf   string
	localsType  string
	stackType   string
	maxLocals   int
	maxStack    int
	curPC       int
	labels      map[int]string
	hasHandlers bool
	lines       map[int]int
	traceOn     bool
	// syncMon holds the monitor object of a synchronized method, empty when
	// the method is not synchronized.
	syncMon string
	// stackAllocs maps new and factory-call PCs proven non-escaping to stack slots.
	stackAllocs map[int]*stackAlloc
	// stackCalls maps factory call PCs that use a specialized callee and slot.
	stackCalls map[int]callStackSite
	// allocPtrs maps new PCs in a specialized clone to the hidden stack-slot arg.
	allocPtrs map[int]string
	// debugHooks emits JVMTI/JDWP method-entry, per-PC and method-exit hooks
	// when the binary is built with native debug agents.
	debugHooks bool
}

func (l *lowerer) label(pc int) string {
	if s, ok := l.labels[pc]; ok {
		return s
	}
	s := fmt.Sprintf("L%d", pc)
	l.labels[pc] = s
	return s
}

// safepointPoll emits a cheap inline check of the stop flag and only calls the
// runtime to park when a stop is actually in progress. Loop backedges poll on
// every iteration, so an unconditional call here dominates tight loops.
func (l *lowerer) safepointPoll() {
	stop := l.b.LoadAtomic("i32", "@jc_safepoint_stop", "acquire", "4")
	need := l.b.Icmp("ne", "i32", stop, "0")
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	slowLbl, contLbl := "sp_slow_"+base, "sp_cont_"+base
	l.b.CondBr(need, slowLbl, contLbl)
	slow := l.fn.Block(slowLbl)
	slow.CallVoid("@jc_safepoint_poll")
	slow.Br(contLbl)
	l.b = l.fn.Block(contLbl)
}

// emitAotRedefineCheck dispatches to an overlay interpreter when the AOT class
// method was redefined or retransformed at runtime. Compiled call sites remain
// unchanged and enter this check at method entry.
func (l *lowerer) emitAotRedefineCheck(argc int) {
	if argc < 0 {
		argc = 0
	}
	b := l.b
	arrArg := "null"
	if argc > 0 {
		arr := b.Alloca(fmt.Sprintf("[%d x i64]", argc), "aot_args")
		for i := 0; i < argc; i++ {
			ptr := l.fn.Tmp()
			b.Raw("%s = getelementptr inbounds [%d x i64], ptr %s, i64 0, i64 %d",
				ptr, argc, arr, i)
			b.Store("i64", fmt.Sprintf("%%a%d", i), ptr)
		}
		arrArg = arr
	}
	handled := b.Alloca("i32", "aot_handled")
	b.Store("i32", "0", handled)
	active := b.LoadAtomic("i32", "@jc_aot_redef_active", "acquire", "4")
	need := b.Icmp("ne", "i32", active, "0")
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	lookupLbl := "aot_lookup_" + base
	retLbl := "aot_ret_" + base
	bodyLbl := "aot_body_" + base
	b.CondBr(need, lookupLbl, bodyLbl)

	lookup := l.fn.Block(lookupLbl)
	res := lookup.Call("i64", "@jc_aot_invoke_redefined",
		llvm.Arg{Type: "ptr", Val: "@" + classSym(l.ci.Name)},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(l.mi.Name))},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(l.mi.Desc))},
		llvm.Arg{Type: "ptr", Val: arrArg},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(argc)},
		llvm.Arg{Type: "ptr", Val: handled})
	hv := lookup.Load("i32", handled)
	ok := lookup.Icmp("ne", "i32", hv, "0")
	lookup.CondBr(ok, retLbl, bodyLbl)

	retb := l.fn.Block(retLbl)
	if l.fn.Ret == "void" {
		retb.RetVoid()
	} else {
		retb.Ret("i64", res)
	}
	l.b = l.fn.Block(bodyLbl)
}

func isBootstrapClassName(name string) bool {
	return strings.HasPrefix(name, "java/") || strings.HasPrefix(name, "javax/") ||
		strings.HasPrefix(name, "jdk/") || strings.HasPrefix(name, "sun/") ||
		strings.HasPrefix(name, "com/sun/")
}

// descHasConstrainedType reports whether a method/field descriptor contains a
// non-bootstrap reference type.  Loader constraint checks only compare such
// types, so primitive/bootstrap-only signatures can skip the runtime call.
func descHasConstrainedType(desc string) bool {
	i := 0
	checkType := func() bool {
		for i < len(desc) && desc[i] == '[' {
			i++
		}
		if i >= len(desc) {
			return false
		}
		if desc[i] == 'L' {
			end := strings.IndexByte(desc[i+1:], ';')
			if end < 0 {
				i = len(desc)
				return false
			}
			name := desc[i+1 : i+1+end]
			i += end + 2
			return !isBootstrapClassName(name)
		}
		i++
		return false
	}
	if i < len(desc) && desc[i] == '(' {
		i++
		for i < len(desc) && desc[i] != ')' {
			if checkType() {
				return true
			}
		}
		if i < len(desc) {
			i++
		}
	}
	return i < len(desc) && checkType()
}

// checkLoaderConstraint validates that a symbolic reference from this class
// resolves to consistent class identities across the two defining loaders.
func (l *lowerer) checkLoaderConstraint(owner, desc string) {
	if l.ci == nil || l.ci.Name == "" || owner == "" {
		return
	}
	if !descHasConstrainedType(desc) {
		return
	}
	if l.w.ClassRef(owner) == nil || l.w.ClassRef(l.ci.Name) == nil {
		return
	}
	need := l.b.LoadAtomic("i32", "@jc_has_custom_loaders", "acquire", "4")
	cond := l.b.Icmp("ne", "i32", need, "0")
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	slowLbl, contLbl := "lc_slow_"+base, "lc_cont_"+base
	l.b.CondBr(cond, slowLbl, contLbl)
	slow := l.fn.Block(slowLbl)
	slow.CallVoid("@jc_check_loader_constraint",
		llvm.Arg{Type: "ptr", Val: "@" + classSym(l.ci.Name)},
		llvm.Arg{Type: "ptr", Val: "@" + classSym(owner)},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(desc))})
	slow.Br(contLbl)
	l.b = l.fn.Block(contLbl)
}

// ensureInit runs the class initialiser before first use.
func (l *lowerer) ensureInit(name string) {
	if name == "" {
		return
	}
	if l.w.InitSet[name] {
		l.b.CallVoid("@" + ensureSym(name))
	}
}

// nullChecked returns the receiver as a pointer, throwing NPE in a cold block
// when it is null. Inlining the check avoids a call on every field access.
func (l *lowerer) nullChecked(recv, msg string) string {
	p := l.fn.Tmp()
	l.b.Raw("%s = inttoptr i64 %s to ptr", p, recv)
	cond := l.fn.Tmp()
	l.b.Raw("%s = icmp eq i64 %s, 0", cond, recv)
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	nullLbl, okLbl := "npe_"+base, "nn_"+base
	l.b.CondBr(cond, nullLbl, okLbl)
	nb := l.fn.Block(nullLbl)
	if msg != "" {
		id := l.w.RawID(msg)
		nb.CallVoid("@jc_throw_null_msg", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", id)})
	} else {
		nb.CallVoid("@jc_throw_null")
	}
	nb.Raw("unreachable")
	l.b = l.fn.Block(okLbl)
	return p
}

// npePlace returns the JDK-style quoted source clause for the operand fromEnd
// (1 = top) at pc, falling back to a generic placeholder when unavailable.
func (l *lowerer) npePlace(pc int, before []byte, fromEnd int) string {
	srcs := l.a.BeforeSrc[pc]
	i := len(before) - fromEnd
	if i >= 0 && i < len(srcs) && srcs[i] != "" {
		return srcs[i]
	}
	return `"<local?>"`
}

func (l *lowerer) npeMsg(pc int, before []byte, fromEnd int, format string, args ...interface{}) string {
	place := l.npePlace(pc, before, fromEnd)
	all := append([]interface{}{}, args...)
	all = append(all, place)
	return fmt.Sprintf(format, all...)
}

func arrayNpeType(kind int) string {
	switch kind {
	case 0:
		return "byte/boolean"
	case 1:
		return "char"
	case 2:
		return "short"
	case 3:
		return "int"
	case 4:
		return "long"
	case 5:
		return "object"
	case 6:
		return "float"
	case 7:
		return "double"
	}
	return "object"
}

// arrayPtr validates the array and index and returns a pointer to the element.
// kind: 0 bool, 1 char, 2 short, 3 int, 4 long, 5 ref, 6 float, 7 double.
func (l *lowerer) arrayPtr(arr, idx32 string, kind int, pc int, nullMsg string) string {
	objp := l.nullChecked(arr, nullMsg)
	check := l.bounds[pc]
	lowerProven := check.flags&boundLowerProven != 0
	upperProven := check.flags&boundUpperProven != 0
	if !lowerProven || !upperProven {
		var cond, length string
		if !upperProven {
			lenp := l.b.GEP1("i8", objp, "8")
			length = l.b.Load("i32", lenp)
		}
		switch {
		case !lowerProven && !upperProven:
			cond = l.fn.Tmp()
			l.b.Raw("%s = icmp ult i32 %s, %s", cond, idx32, length)
		case lowerProven:
			cond = l.fn.Tmp()
			l.b.Raw("%s = icmp slt i32 %s, %s", cond, idx32, length)
		default: // upper proven, only the lower bound remains
			cond = l.fn.Tmp()
			l.b.Raw("%s = icmp sge i32 %s, 0", cond, idx32)
		}
		base := strings.TrimPrefix(l.fn.Tmp(), "%")
		badLbl, okLbl := "oob_"+base, "idx_"+base
		l.b.CondBr(cond, okLbl, badLbl)
		bb := l.fn.Block(badLbl)
		if length == "" {
			lenp := bb.GEP1("i8", objp, "8")
			length = bb.Load("i32", lenp)
		}
		bb.CallVoid("@jc_throw_index", llvm.Arg{Type: "i32", Val: idx32}, llvm.Arg{Type: "i32", Val: length})
		bb.Raw("unreachable")
		l.b = l.fn.Block(okLbl)
	}
	size := []int{1, 2, 2, 4, 8, 8, 4, 8}[kind]
	idx64 := l.fn.Tmp()
	l.b.Raw("%s = sext i32 %s to i64", idx64, idx32)
	off := l.fn.Tmp()
	l.b.Raw("%s = mul i64 %s, %d", off, idx64, size)
	off2 := l.fn.Tmp()
	l.b.Raw("%s = add i64 %s, 16", off2, off)
	p := l.fn.Tmp()
	l.b.Raw("%s = getelementptr i8, ptr %s, i64 %s", p, objp, off2)
	return p
}

func (l *lowerer) setPC(pc int) {
	if !l.hasHandlers && !l.w.Traces {
		return
	}
	if l.w.Traces {
		line := 0
		best := -1
		for start, ln := range l.lines {
			if start <= pc && start > best {
				best = start
				line = ln
			}
		}
		l.b.CallVoid("@jc_set_pc_line", llvm.Arg{Type: "i32", Val: fmt.Sprint(pc)},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(line)})
		return
	}
	l.b.CallVoid("@jc_set_pc", llvm.Arg{Type: "i32", Val: fmt.Sprint(pc)})
}

func (l *lowerer) localPtr(idx int) string {
	n := l.fn.Tmp()
	l.b.Raw("%s = getelementptr inbounds %s, ptr %s, i64 0, i64 %d", n, l.localsType, l.localsP, idx)
	return n
}

func (l *lowerer) stackPtr(off int) string {
	n := l.fn.Tmp()
	l.b.Raw("%s = getelementptr inbounds %s, ptr %s, i64 0, i64 %d", n, l.stackType, l.stackP, off)
	return n
}

// Methods that arm a setjmp frame can resume in the catch block via longjmp.
// LLVM must treat local/stack slots as memory that survives that second return
// instead of promoting them to SSA values along only the normal CFG path.
func (l *lowerer) loadVal(ptr string) string {
	if l.hasHandlers {
		return l.b.LoadVolatile("i64", ptr)
	}
	return l.b.Load("i64", ptr)
}

func (l *lowerer) storeVal(ptr, v string) {
	if l.hasHandlers {
		l.b.StoreVolatile("i64", v, ptr)
		return
	}
	l.b.Store("i64", v, ptr)
}

// operand loads the n-th value counted from the top (1 = top).
func (l *lowerer) operand(before []byte, fromEnd int) string {
	offs := slotOffsets(before)
	i := len(before) - fromEnd
	return l.loadVal(l.stackPtr(offs[i]))
}

// popN loads the last n values in stack order (bottom first).
func (l *lowerer) popN(before []byte, n int) []string {
	out := make([]string, n)
	for i := 0; i < n; i++ {
		out[i] = l.operand(before, n-i)
	}
	return out
}

// push stores vals as the newest values of the after frame.
func (l *lowerer) push(after []byte, vals ...string) {
	offs := slotOffsets(after)
	start := len(after) - len(vals)
	for i, v := range vals {
		l.storeVal(l.stackPtr(offs[start+i]), v)
	}
}

func (l *lowerer) f32(v string) string {
	return l.b.Cast("bitcast", "i32", "float", l.trunc32(v))
}

func (l *lowerer) f32bits(v string) string {
	return l.b.Cast("zext", "i32", "i64", l.b.Cast("bitcast", "float", "i32", v))
}

func (l *lowerer) f64(v string) string     { return l.b.Cast("bitcast", "i64", "double", v) }
func (l *lowerer) f64bits(v string) string { return l.b.Cast("bitcast", "double", "i64", v) }

func (l *lowerer) trunc32(v string) string { return l.b.Cast("trunc", "i64", "i32", v) }
func (l *lowerer) sext32(v string) string  { return l.b.Cast("sext", "i32", "i64", v) }
func (l *lowerer) asInt(v string) string   { return l.sext32(l.trunc32(v)) }
func (l *lowerer) asObj(v string) string   { return l.b.Cast("inttoptr", "i64", "ptr", v) }
func (l *lowerer) fromPtr(v string) string { return l.b.Cast("ptrtoint", "ptr", "i64", v) }

func (l *lowerer) callRet(ret, sym string, args ...llvm.Arg) string {
	return l.b.Call(ret, "@"+sym, args...)
}

func (l *lowerer) debugClassPtr() llvm.Arg {
	return llvm.Arg{Type: "ptr", Val: "@" + classSym(l.ci.Name)}
}

func (l *lowerer) debugRawArg(s string) llvm.Arg {
	return llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(s))}
}

func (l *lowerer) emitDebugMethodEntry() {
	l.b.CallVoid("@jc_jvmti_method_entry",
		l.debugClassPtr(), l.debugRawArg(l.mi.Name), l.debugRawArg(l.mi.Desc),
		llvm.Arg{Type: "ptr", Val: l.localsP},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(l.maxLocals)},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(int(l.mi.M.AccessFlags))})
}

func (l *lowerer) emitDebugBeforePC(pc int) {
	l.b.CallVoid("@jc_jvmti_before_pc",
		l.debugClassPtr(), l.debugRawArg(l.mi.Name), l.debugRawArg(l.mi.Desc),
		llvm.Arg{Type: "i32", Val: fmt.Sprint(pc)},
		llvm.Arg{Type: "ptr", Val: l.localsP},
		llvm.Arg{Type: "i32", Val: fmt.Sprint(l.maxLocals)})
}

func (l *lowerer) emitDebugMethodExit(retVal string) {
	l.b.CallVoid("@jc_jvmti_method_exit",
		l.debugClassPtr(), l.debugRawArg(l.mi.Name), l.debugRawArg(l.mi.Desc),
		llvm.Arg{Type: "i64", Val: retVal})
}

func (l *lowerer) emit(in classfile.Instr) error {
	op := in.Op
	if in.Wide {
		op = in.WideOp
	}
	l.curPC = in.PC
	if l.debugHooks {
		l.emitDebugBeforePC(in.PC)
	}
	before := l.a.Before[in.PC]
	after := l.a.After[in.PC]
	switch {
	// ---------------------------------------------------------- constants
	case op == classfile.OpNop:
		return nil
	case op == classfile.OpAconstNull:
		l.push(after, "0")
	case op == classfile.OpIconstM1:
		l.push(after, "-1")
	case op >= classfile.OpIconst0 && op <= classfile.OpIconst5:
		l.push(after, fmt.Sprint(int(op-classfile.OpIconst0)))
	case op == classfile.OpLconst0:
		l.push(after, "0")
	case op == classfile.OpLconst1:
		l.push(after, "1")
	case op == classfile.OpFconst0:
		l.push(after, "0")
	case op == classfile.OpFconst1:
		l.push(after, fmt.Sprint(int64(math.Float32bits(1))))
	case op == classfile.OpFconst2:
		l.push(after, fmt.Sprint(int64(math.Float32bits(2))))
	case op == classfile.OpDconst0:
		l.push(after, "0")
	case op == classfile.OpDconst1:
		l.push(after, fmt.Sprint(int64(math.Float64bits(1))))
	case op == classfile.OpBipush:
		l.push(after, fmt.Sprint(int64(in.I8)))
	case op == classfile.OpSipush:
		l.push(after, fmt.Sprint(int64(in.I16)))
	case op == classfile.OpLdc || op == classfile.OpLdcW || op == classfile.OpLdc2W:
		return l.emitLdc(in, after)

	// ---------------------------------------------------------- loads/stores
	case op == classfile.OpIload || op == classfile.OpLload || op == classfile.OpFload || op == classfile.OpDload || op == classfile.OpAload:
		v := l.loadVal(l.localPtr(int(in.U16)))
		l.push(after, v)
	case op >= classfile.OpIload0 && op <= classfile.OpIload3:
		l.push(after, l.loadVal(l.localPtr(int(op-classfile.OpIload0))))
	case op >= classfile.OpLload0 && op <= classfile.OpLload3:
		l.push(after, l.loadVal(l.localPtr(int(op-classfile.OpLload0))))
	case op >= classfile.OpFload0 && op <= classfile.OpFload3:
		l.push(after, l.loadVal(l.localPtr(int(op-classfile.OpFload0))))
	case op >= classfile.OpDload0 && op <= classfile.OpDload3:
		l.push(after, l.loadVal(l.localPtr(int(op-classfile.OpDload0))))
	case op >= classfile.OpAload0 && op <= classfile.OpAload3:
		l.push(after, l.loadVal(l.localPtr(int(op-classfile.OpAload0))))
	case op == classfile.OpIstore || op == classfile.OpLstore || op == classfile.OpFstore || op == classfile.OpDstore || op == classfile.OpAstore:
		l.storeVal(l.localPtr(int(in.U16)), l.operand(before, 1))
	case op >= classfile.OpIstore0 && op <= classfile.OpIstore3:
		l.storeVal(l.localPtr(int(op-classfile.OpIstore0)), l.operand(before, 1))
	case op >= classfile.OpLstore0 && op <= classfile.OpLstore3:
		l.storeVal(l.localPtr(int(op-classfile.OpLstore0)), l.operand(before, 1))
	case op >= classfile.OpFstore0 && op <= classfile.OpFstore3:
		l.storeVal(l.localPtr(int(op-classfile.OpFstore0)), l.operand(before, 1))
	case op >= classfile.OpDstore0 && op <= classfile.OpDstore3:
		l.storeVal(l.localPtr(int(op-classfile.OpDstore0)), l.operand(before, 1))
	case op >= classfile.OpAstore0 && op <= classfile.OpAstore3:
		l.storeVal(l.localPtr(int(op-classfile.OpAstore0)), l.operand(before, 1))
	case op == classfile.OpIinc:
		ptr := l.localPtr(int(in.U16))
		v := l.trunc32(l.loadVal(ptr))
		sum := l.b.Binop("add", "i32", v, fmt.Sprint(int64(in.I16)))
		l.storeVal(ptr, l.sext32(sum))

	// ---------------------------------------------------------- arrays
	case op >= classfile.OpIaload && op <= classfile.OpSaload:
		l.setPC(in.PC)
		arr, idx := l.operand(before, 2), l.trunc32(l.operand(before, 1))
		kind := map[byte]int{
			classfile.OpIaload: 3, classfile.OpLaload: 4, classfile.OpFaload: 6, classfile.OpDaload: 7,
			classfile.OpAaload: 5, classfile.OpBaload: 0, classfile.OpCaload: 1, classfile.OpSaload: 2,
		}[op]
		pty := []string{"i8", "i16", "i16", "i32", "i64", "i64", "i32", "i64"}[kind]
		msg := l.npeMsg(in.PC, before, 2, "Cannot load from %s array because %s is null", arrayNpeType(kind))
		res := l.b.Load(pty, l.arrayPtr(arr, idx, kind, in.PC, msg))
		switch kind {
		case 0:
			res = l.b.Cast("sext", "i8", "i64", res)
		case 1:
			res = l.b.Cast("zext", "i16", "i64", res)
		case 2:
			res = l.b.Cast("sext", "i16", "i64", res)
		case 3, 6:
			res = l.b.Cast("sext", "i32", "i64", res)
		}
		l.push(after, res)
	case op >= classfile.OpIastore && op <= classfile.OpSastore:
		l.setPC(in.PC)
		arr, idx, val := l.operand(before, 3), l.trunc32(l.operand(before, 2)), l.operand(before, 1)
		kind := map[byte]int{
			classfile.OpIastore: 3, classfile.OpLastore: 4, classfile.OpFastore: 6, classfile.OpDastore: 7,
			classfile.OpAastore: 5, classfile.OpBastore: 0, classfile.OpCastore: 1, classfile.OpSastore: 2,
		}[op]
		pty := []string{"i8", "i16", "i16", "i32", "i64", "i64", "i32", "i64"}[kind]
		var sv string
		switch kind {
		case 0:
			sv = l.b.Cast("trunc", "i64", "i8", val)
		case 1, 2:
			sv = l.b.Cast("trunc", "i64", "i16", val)
		case 3, 6:
			sv = l.trunc32(val)
		default:
			sv = val
		}
		msg := l.npeMsg(in.PC, before, 3, "Cannot store to %s array because %s is null", arrayNpeType(kind))
		ptr := l.arrayPtr(arr, idx, kind, in.PC, msg)
		if kind == 5 {
			l.callRet("void", "jc_check_array_store", llvm.Arg{Type: "i64", Val: arr}, llvm.Arg{Type: "i64", Val: val})
		}
		l.b.Store(pty, sv, ptr)
	case op == classfile.OpArraylength:
		l.setPC(in.PC)
		// jc_array: klass at +0, length at +8. Inline the null check and load.
		msg := l.npeMsg(in.PC, before, 1, "Cannot read the array length because %s is null")
		objp := l.nullChecked(l.operand(before, 1), msg)
		p := l.b.GEP1("i8", objp, "8")
		res := l.b.Load("i32", p)
		l.push(after, l.sext32(res))
	case op == classfile.OpNewarray:
		l.setPC(in.PC)
		prim := map[uint16]byte{4: 'Z', 5: 'C', 6: 'F', 7: 'D', 8: 'B', 9: 'S', 10: 'I', 11: 'J'}[in.U16]
		if prim == 0 {
			return fmt.Errorf("bad newarray type %d", in.U16)
		}
		name := "[" + string(prim)
		arrCls := l.w.ClassRef(name)
		if arrCls == nil {
			return fmt.Errorf("array class %s", name)
		}
		size := elemSize(prim)
		res := l.callRet("ptr", "jc_newarray", llvm.Arg{Type: "ptr", Val: "@" + classSym(name)},
			llvm.Arg{Type: "i32", Val: l.trunc32(l.operand(before, 1))}, llvm.Arg{Type: "i32", Val: fmt.Sprint(size)})
		l.push(after, l.fromPtr(res))
	case op == classfile.OpAnewarray:
		l.setPC(in.PC)
		comp := l.cf.Pool.ClassName(in.Idx)
		name := "[" + arrayDesc(comp)
		if l.w.ClassRef(name) == nil {
			return fmt.Errorf("array class %s", name)
		}
		res := l.callRet("ptr", "jc_newarray", llvm.Arg{Type: "ptr", Val: "@" + classSym(name)},
			llvm.Arg{Type: "i32", Val: l.trunc32(l.operand(before, 1))}, llvm.Arg{Type: "i32", Val: "8"})
		l.push(after, l.fromPtr(res))
	case op == classfile.OpMultianewarray:
		l.setPC(in.PC)
		name := l.cf.Pool.ClassName(in.Idx)
		dims := int(in.U16)
		if l.w.ClassRef(name) == nil {
			return fmt.Errorf("array class %s", name)
		}
		scratch := l.b.Alloca(fmt.Sprintf("[%d x i32]", maxInt(dims, 1)), "dims")
		vals := l.popN(before, dims)
		for i, v := range vals {
			p := l.b.GEP2(fmt.Sprintf("[%d x i32]", maxInt(dims, 1)), scratch, "0", fmt.Sprint(i))
			l.b.Store("i32", l.trunc32(v), p)
		}
		res := l.callRet("ptr", "jc_multianewarray", llvm.Arg{Type: "ptr", Val: "@" + classSym(name)},
			llvm.Arg{Type: "i32", Val: fmt.Sprint(dims)}, llvm.Arg{Type: "ptr", Val: scratch})
		l.push(after, l.fromPtr(res))

	// ---------------------------------------------------------- stack ops
	case op == classfile.OpPop || op == classfile.OpPop2:
		return nil
	case op == classfile.OpDup || op == classfile.OpDupX1 || op == classfile.OpDupX2 ||
		op == classfile.OpDup2 || op == classfile.OpDup2X1 || op == classfile.OpDup2X2 || op == classfile.OpSwap:
		srcs := l.a.Shuf[in.PC]
		vals := make([]string, len(srcs))
		for i, src := range srcs {
			vals[i] = l.loadVal(l.stackPtr(src))
		}
		for i, v := range vals {
			l.storeVal(l.stackPtr(i), v)
		}
		return nil

	// ---------------------------------------------------------- arithmetic
	case op == classfile.OpIadd || op == classfile.OpIsub || op == classfile.OpImul ||
		op == classfile.OpIdiv || op == classfile.OpIrem || op == classfile.OpIand ||
		op == classfile.OpIor || op == classfile.OpIxor || op == classfile.OpIshl ||
		op == classfile.OpIshr || op == classfile.OpIushr:
		return l.emitIntArith(op, before, after)
	case op == classfile.OpLadd || op == classfile.OpLsub || op == classfile.OpLmul ||
		op == classfile.OpLdiv || op == classfile.OpLrem || op == classfile.OpLand ||
		op == classfile.OpLor || op == classfile.OpLxor:
		a, c := l.operand(before, 2), l.operand(before, 1)
		instr := map[byte]string{
			classfile.OpLadd: "add", classfile.OpLsub: "sub", classfile.OpLmul: "mul",
			classfile.OpLand: "and", classfile.OpLor: "or", classfile.OpLxor: "xor",
		}[op]
		if instr != "" {
			l.push(after, l.b.Binop(instr, "i64", a, c))
		} else if op == classfile.OpLdiv {
			l.setPC(in.PC)
			l.push(after, l.callRet("i64", "jc_ldiv", llvm.Arg{Type: "i64", Val: a}, llvm.Arg{Type: "i64", Val: c}))
		} else {
			l.setPC(in.PC)
			l.push(after, l.callRet("i64", "jc_lrem", llvm.Arg{Type: "i64", Val: a}, llvm.Arg{Type: "i64", Val: c}))
		}
	case op == classfile.OpLshl || op == classfile.OpLshr || op == classfile.OpLushr:
		a, c := l.operand(before, 2), l.b.Binop("and", "i64", l.operand(before, 1), "63")
		instr := map[byte]string{classfile.OpLshl: "shl", classfile.OpLshr: "ashr", classfile.OpLushr: "lshr"}[op]
		l.push(after, l.b.Binop(instr, "i64", a, c))
	case op == classfile.OpFadd || op == classfile.OpFsub || op == classfile.OpFmul || op == classfile.OpFdiv || op == classfile.OpFrem:
		a, c := l.f32(l.operand(before, 2)), l.f32(l.operand(before, 1))
		instr := map[byte]string{classfile.OpFadd: "fadd", classfile.OpFsub: "fsub", classfile.OpFmul: "fmul", classfile.OpFdiv: "fdiv", classfile.OpFrem: "frem"}[op]
		l.push(after, l.f32bits(l.b.Binop(instr, "float", a, c)))
	case op == classfile.OpDadd || op == classfile.OpDsub || op == classfile.OpDmul || op == classfile.OpDdiv || op == classfile.OpDrem:
		a, c := l.f64(l.operand(before, 2)), l.f64(l.operand(before, 1))
		instr := map[byte]string{classfile.OpDadd: "fadd", classfile.OpDsub: "fsub", classfile.OpDmul: "fmul", classfile.OpDdiv: "fdiv", classfile.OpDrem: "frem"}[op]
		l.push(after, l.f64bits(l.b.Binop(instr, "double", a, c)))
	case op == classfile.OpIneg:
		l.push(after, l.sext32(l.b.Binop("sub", "i32", "0", l.trunc32(l.operand(before, 1)))))
	case op == classfile.OpLneg:
		l.push(after, l.b.Binop("sub", "i64", "0", l.operand(before, 1)))
	case op == classfile.OpFneg:
		l.push(after, l.f32bits(l.b.Unop("fneg", "float", l.f32(l.operand(before, 1)))))
	case op == classfile.OpDneg:
		l.push(after, l.f64bits(l.b.Unop("fneg", "double", l.f64(l.operand(before, 1)))))

	// ---------------------------------------------------------- conversions
	case op >= classfile.OpI2l && op <= classfile.OpI2s:
		return l.emitConvert(op, before, after)

	// ---------------------------------------------------------- comparisons
	case op == classfile.OpLcmp:
		a, c := l.operand(before, 2), l.operand(before, 1)
		lt := l.b.Icmp("slt", "i64", a, c)
		gt := l.b.Icmp("sgt", "i64", a, c)
		res := l.b.Select(lt, "i64", "-1", l.b.Select(gt, "i64", "1", "0"))
		l.push(after, res)
	case op == classfile.OpFcmpl || op == classfile.OpFcmpg:
		a, c := l.f32(l.operand(before, 2)), l.f32(l.operand(before, 1))
		l.push(after, l.floatCmp("float", a, c, op == classfile.OpFcmpg))
	case op == classfile.OpDcmpl || op == classfile.OpDcmpg:
		a, c := l.f64(l.operand(before, 2)), l.f64(l.operand(before, 1))
		l.push(after, l.floatCmp("double", a, c, op == classfile.OpDcmpg))

	// ---------------------------------------------------------- branches
	case op >= classfile.OpIfeq && op <= classfile.OpIfle:
		a := l.trunc32(l.operand(before, 1))
		pred := map[byte]string{classfile.OpIfeq: "eq", classfile.OpIfne: "ne", classfile.OpIflt: "slt",
			classfile.OpIfge: "sge", classfile.OpIfgt: "sgt", classfile.OpIfle: "sle"}[op]
		cond := l.b.Icmp(pred, "i32", a, "0")
		if in.Off <= in.PC {
			l.safepointPoll()
		}
		l.b.CondBr(cond, l.label(in.Off), l.label(in.PC+in.Len))
	case op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple:
		a, c := l.trunc32(l.operand(before, 2)), l.trunc32(l.operand(before, 1))
		pred := map[byte]string{classfile.OpIfIcmpeq: "eq", classfile.OpIfIcmpne: "ne", classfile.OpIfIcmplt: "slt",
			classfile.OpIfIcmpge: "sge", classfile.OpIfIcmpgt: "sgt", classfile.OpIfIcmple: "sle"}[op]
		cond := l.b.Icmp(pred, "i32", a, c)
		if in.Off <= in.PC {
			l.safepointPoll()
		}
		l.b.CondBr(cond, l.label(in.Off), l.label(in.PC+in.Len))
	case op == classfile.OpIfAcmpeq || op == classfile.OpIfAcmpne:
		a, c := l.operand(before, 2), l.operand(before, 1)
		pred := "eq"
		if op == classfile.OpIfAcmpne {
			pred = "ne"
		}
		cond := l.b.Icmp(pred, "i64", a, c)
		if in.Off <= in.PC {
			l.safepointPoll()
		}
		l.b.CondBr(cond, l.label(in.Off), l.label(in.PC+in.Len))
	case op == classfile.OpIfnull || op == classfile.OpIfnonnull:
		a := l.operand(before, 1)
		pred := "eq"
		if op == classfile.OpIfnonnull {
			pred = "ne"
		}
		cond := l.b.Icmp(pred, "i64", a, "0")
		if in.Off <= in.PC {
			l.safepointPoll()
		}
		l.b.CondBr(cond, l.label(in.Off), l.label(in.PC+in.Len))
	case op == classfile.OpGoto || op == classfile.OpGotoW:
		if in.Off <= in.PC {
			l.safepointPoll()
		}
		l.b.Br(l.label(in.Off))
	case op == classfile.OpJsr || op == classfile.OpJsrW:
		l.push(after, fmt.Sprint(int64(in.PC+in.Len)))
		if in.Off <= in.PC {
			l.safepointPoll()
		}
		l.b.Br(l.label(in.Off))
	case op == classfile.OpRet:
		val := l.loadVal(l.localPtr(int(in.U16)))
		returns := subroutineReturnPCs(l.a.Instrs)
		if len(returns) == 0 {
			return fmt.Errorf("ret without matching jsr")
		}
		if len(returns) == 1 {
			if returns[0] <= in.PC {
				l.safepointPoll()
			}
			l.b.Br(l.label(returns[0]))
			break
		}
		badLbl := fmt.Sprintf("ret_bad_%d", in.PC)
		var sb strings.Builder
		fmt.Fprintf(&sb, "switch i64 %s, label %%%s [", val, badLbl)
		for _, rpc := range returns {
			fmt.Fprintf(&sb, "\n    i64 %d, label %%%s", rpc, l.label(rpc))
		}
		sb.WriteString("\n  ]")
		if returns[0] <= in.PC {
			l.safepointPoll()
		}
		l.b.RawTerm(sb.String())
		bb := l.fn.Block(badLbl)
		bb.Unreachable()
	case op == classfile.OpTableswitch:
		key := l.trunc32(l.operand(before, 1))
		var sb strings.Builder
		fmt.Fprintf(&sb, "switch i32 %s, label %%%s [", key, l.label(in.Def))
		for i, t := range in.Jmp {
			fmt.Fprintf(&sb, "\n    i32 %d, label %%%s", int64(in.Low)+int64(i), l.label(t))
		}
		sb.WriteString("\n  ]")
		lp := false
		for _, t := range in.Jmp {
			if t <= in.PC {
				lp = true
			}
		}
		if in.Def <= in.PC {
			lp = true
		}
		if lp {
			l.safepointPoll()
		}
		l.b.RawTerm(sb.String())
	case op == classfile.OpLookupswitch:
		key := l.trunc32(l.operand(before, 1))
		var sb strings.Builder
		fmt.Fprintf(&sb, "switch i32 %s, label %%%s [", key, l.label(in.Def))
		for i, t := range in.Jmp {
			fmt.Fprintf(&sb, "\n    i32 %d, label %%%s", in.Key[i], l.label(t))
		}
		sb.WriteString("\n  ]")
		lp := in.Def <= in.PC
		for _, t := range in.Jmp {
			if t <= in.PC {
				lp = true
			}
		}
		if lp {
			l.safepointPoll()
		}
		l.b.RawTerm(sb.String())

	// ---------------------------------------------------------- returns
	case op == classfile.OpIreturn || op == classfile.OpLreturn || op == classfile.OpFreturn || op == classfile.OpDreturn || op == classfile.OpAreturn:
		v := l.operand(before, 1)
		l.constructorFreeze()
		l.releaseLock()
		l.framePop()
		l.leaveLoader()
		if l.debugHooks {
			l.emitDebugMethodExit(v)
		}
		l.b.Ret("i64", v)
	case op == classfile.OpReturn:
		l.constructorFreeze()
		l.releaseLock()
		l.framePop()
		l.leaveLoader()
		if l.debugHooks {
			l.emitDebugMethodExit("0")
		}
		l.b.RetVoid()

	// ---------------------------------------------------------- fields
	case op == classfile.OpGetstatic:
		return l.emitGetstatic(in, after)
	case op == classfile.OpPutstatic:
		return l.emitPutstatic(in, before)
	case op == classfile.OpGetfield:
		l.setPC(in.PC)
		owner, name, desc := l.cf.Pool.Member(in.Idx)
		l.checkLoaderConstraint(owner, desc)
		off, flags, err := l.w.FieldInfo(owner, name, desc)
		if err != nil {
			return err
		}
		msg := l.npeMsg(in.PC, before, 1, "Cannot read field \"%s\" because %s is null", name)
		objp := l.nullChecked(l.operand(before, 1), msg)
		p := l.b.GEP1("i8", objp, fmt.Sprint(off))
		switch {
		case flags&classfile.AccVolatile != 0:
			l.push(after, l.b.LoadAtomic("i64", p, "seq_cst", "8"))
		case flags&classfile.AccFinal != 0:
			// Final field reads pair with the release store at initialization
			// and the constructor-exit freeze barrier.
			l.push(after, l.b.LoadAtomic("i64", p, "acquire", "8"))
		default:
			l.push(after, l.loadVal(p))
		}
	case op == classfile.OpPutfield:
		l.setPC(in.PC)
		owner, name, desc := l.cf.Pool.Member(in.Idx)
		l.checkLoaderConstraint(owner, desc)
		off, flags, err := l.w.FieldInfo(owner, name, desc)
		if err != nil {
			return err
		}
		val, recv := l.operand(before, 1), l.operand(before, 2)
		msg := l.npeMsg(in.PC, before, 2, "Cannot assign field \"%s\" because %s is null", name)
		objp := l.nullChecked(recv, msg)
		p := l.b.GEP1("i8", objp, fmt.Sprint(off))
		switch {
		case flags&classfile.AccVolatile != 0:
			l.b.StoreAtomic("i64", val, p, "seq_cst", "8")
		case flags&classfile.AccFinal != 0:
			l.b.StoreAtomic("i64", val, p, "release", "8")
		default:
			l.storeVal(p, val)
		}

	// ---------------------------------------------------------- invokes
	case op == classfile.OpInvokevirtual || op == classfile.OpInvokespecial || op == classfile.OpInvokestatic || op == classfile.OpInvokeinterface:
		return l.emitInvoke(in, before, after)
	case op == classfile.OpInvokedynamic:
		return l.emitIndy(in, before, after)

	// ---------------------------------------------------------- objects
	case op == classfile.OpNew:
		l.setPC(in.PC)
		name := l.cf.Pool.ClassName(in.Idx)
		if l.w.ClassRef(name) == nil {
			return fmt.Errorf("class %s", name)
		}
		l.ensureInit(name)
		if ptr, ok := l.allocPtrs[in.PC]; ok {
			cls := l.w.mustClass(name)
			words := (cls.Size + 7) / 8
			if words < 1 {
				words = 1
			}
			for w := 0; w < words; w++ {
				p := l.b.GEP1("i8", ptr, fmt.Sprint(w*8))
				l.b.Store("i64", "0", p)
			}
			l.b.Store("ptr", "@"+classSym(name), ptr)
			l.push(after, l.fromPtr(ptr))
			break
		}
		if sa := l.stackAllocs[in.PC]; sa != nil {
			for w := 0; w < sa.words; w++ {
				p := l.b.GEP1("i8", sa.ptr, fmt.Sprint(w*8))
				l.b.Store("i64", "0", p)
			}
			l.b.Store("ptr", "@"+classSym(name), sa.ptr)
			l.push(after, l.fromPtr(sa.ptr))
			break
		}
		sym := "jc_alloc"
		res := l.callRet("ptr", sym, llvm.Arg{Type: "ptr", Val: "@" + classSym(name)})
		l.push(after, l.fromPtr(res))
	case op == classfile.OpCheckcast:
		l.setPC(in.PC)
		name := l.cf.Pool.ClassName(in.Idx)
		if l.w.ClassRef(name) == nil {
			return fmt.Errorf("class %s", name)
		}
		obj := l.operand(before, 1)
		res := l.callRet("i64", "jc_checkcast", llvm.Arg{Type: "i64", Val: obj}, llvm.Arg{Type: "ptr", Val: "@" + classSym(name)})
		l.push(after, res)
	case op == classfile.OpInstanceof:
		name := l.cf.Pool.ClassName(in.Idx)
		if l.w.ClassRef(name) == nil {
			return fmt.Errorf("class %s", name)
		}
		obj := l.operand(before, 1)
		res := l.callRet("i32", "jc_instanceof", llvm.Arg{Type: "i64", Val: obj}, llvm.Arg{Type: "ptr", Val: "@" + classSym(name)})
		l.push(after, l.sext32(res))
	case op == classfile.OpAthrow:
		l.setPC(in.PC)
		val := l.operand(before, 1)
		msg := l.npeMsg(in.PC, before, 1, "Cannot throw exception because %s is null")
		l.nullChecked(val, msg)
		l.callRet("void", "jc_throw", llvm.Arg{Type: "i64", Val: val})
		l.b.Unreachable()
	case op == classfile.OpMonitorenter:
		l.setPC(in.PC)
		val := l.operand(before, 1)
		msg := l.npeMsg(in.PC, before, 1, "Cannot enter synchronized block because %s is null")
		l.nullChecked(val, msg)
		l.callRet("void", "jc_monitor_enter", llvm.Arg{Type: "i64", Val: val})
	case op == classfile.OpMonitorexit:
		l.setPC(in.PC)
		val := l.operand(before, 1)
		msg := l.npeMsg(in.PC, before, 1, "Cannot exit synchronized block because %s is null")
		l.nullChecked(val, msg)
		l.callRet("void", "jc_monitor_exit", llvm.Arg{Type: "i64", Val: val})
	}
	return nil
}

func isRefDescriptor(desc string) bool {
	return len(desc) > 0 && (desc[0] == 'L' || desc[0] == '[')
}

func (l *lowerer) trunc16(v string) string { return l.b.Cast("trunc", "i64", "i16", v) }

func (l *lowerer) emitIntArith(op byte, before, after []byte) error {
	a, c := l.trunc32(l.operand(before, 2)), l.trunc32(l.operand(before, 1))
	instr := map[byte]string{
		classfile.OpIadd: "add", classfile.OpIsub: "sub", classfile.OpImul: "mul",
		classfile.OpIand: "and", classfile.OpIor: "or", classfile.OpIxor: "xor",
	}[op]
	if instr != "" {
		l.push(after, l.sext32(l.b.Binop(instr, "i32", a, c)))
		return nil
	}
	switch op {
	case classfile.OpIdiv, classfile.OpIrem:
		l.setPC(l.curPC)
		sym := "jc_idiv"
		if op == classfile.OpIrem {
			sym = "jc_irem"
		}
		l.push(after, l.callRet("i64", sym, llvm.Arg{Type: "i64", Val: l.asInt(l.operand(before, 2))},
			llvm.Arg{Type: "i64", Val: l.asInt(l.operand(before, 1))}))
	case classfile.OpIshl, classfile.OpIshr, classfile.OpIushr:
		cnt := l.b.Binop("and", "i32", c, "31")
		sh := map[byte]string{classfile.OpIshl: "shl", classfile.OpIshr: "ashr", classfile.OpIushr: "lshr"}[op]
		l.push(after, l.sext32(l.b.Binop(sh, "i32", a, cnt)))
	}
	return nil
}

func (l *lowerer) emitConvert(op byte, before, after []byte) error {
	v := l.operand(before, 1)
	switch op {
	case classfile.OpI2l:
		l.push(after, l.asInt(v))
	case classfile.OpL2i:
		l.push(after, l.asInt(v))
	case classfile.OpI2f:
		l.push(after, l.f32bits(l.b.Cast("sitofp", "i32", "float", l.trunc32(v))))
	case classfile.OpI2d:
		l.push(after, l.f64bits(l.b.Cast("sitofp", "i32", "double", l.trunc32(v))))
	case classfile.OpL2f:
		l.push(after, l.f32bits(l.b.Cast("sitofp", "i64", "float", v)))
	case classfile.OpL2d:
		l.push(after, l.f64bits(l.b.Cast("sitofp", "i64", "double", v)))
	case classfile.OpF2i:
		l.push(after, l.callRet("i64", "jc_f2i", llvm.Arg{Type: "i64", Val: v}))
	case classfile.OpF2l:
		l.push(after, l.callRet("i64", "jc_f2l", llvm.Arg{Type: "i64", Val: v}))
	case classfile.OpF2d:
		l.push(after, l.f64bits(l.b.Cast("fpext", "float", "double", l.f32(v))))
	case classfile.OpD2i:
		l.push(after, l.callRet("i64", "jc_d2i", llvm.Arg{Type: "i64", Val: v}))
	case classfile.OpD2l:
		l.push(after, l.callRet("i64", "jc_d2l", llvm.Arg{Type: "i64", Val: v}))
	case classfile.OpD2f:
		l.push(after, l.f32bits(l.b.Cast("fptrunc", "double", "float", l.f64(v))))
	case classfile.OpI2b:
		s := l.b.Cast("trunc", "i64", "i8", v)
		l.push(after, l.sext32(l.b.Cast("sext", "i8", "i32", s)))
	case classfile.OpI2s:
		s := l.b.Cast("trunc", "i64", "i16", v)
		l.push(after, l.sext32(l.b.Cast("sext", "i16", "i32", s)))
	case classfile.OpI2c:
		l.push(after, l.sext32(l.b.Binop("and", "i32", l.trunc32(v), "65535")))
	}
	return nil
}

func (l *lowerer) floatCmp(typ, a, c string, nanGreater bool) string {
	uno := l.b.Fcmp("uno", typ, a, c)
	lt := l.b.Fcmp("olt", typ, a, c)
	gt := l.b.Fcmp("ogt", typ, a, c)
	nan := "-1"
	if nanGreater {
		nan = "1"
	}
	res := l.b.Select(lt, "i64", "-1", l.b.Select(gt, "i64", "1", "0"))
	return l.b.Select(uno, "i64", nan, res)
}

// hasFinalFields reports whether this class declares an instance final field.
func (l *lowerer) hasFinalFields() bool {
	if l.ci == nil || l.ci.CF == nil {
		return false
	}
	for _, f := range l.ci.CF.Fields {
		if f.AccessFlags&classfile.AccStatic == 0 && f.AccessFlags&classfile.AccFinal != 0 {
			return true
		}
	}
	return false
}

// constructorFreeze emits the JMM final-field freeze barrier at constructor
// exit so writes performed during construction are published before the
// object reference can escape.
func (l *lowerer) constructorFreeze() {
	if l.mi != nil && l.mi.Name == "<init>" && l.hasFinalFields() {
		// seq_cst keeps the freeze barrier in backend output on weak targets
		// (a standalone release fence can be dropped without an adjacent atomic).
		l.b.Fence("seq_cst")
	}
}

// releaseLock leaves the monitor of a synchronized method.
func (l *lowerer) releaseLock() {
	if l.syncMon == "" {
		return
	}
	l.b.CallVoid("@jc_monitor_exit", llvm.Arg{Type: "i64", Val: l.syncMon})
}

func (l *lowerer) framePop() {
	if l.hasHandlers || l.w.Traces || l.w.Frames {
		l.b.CallVoid("@jc_frame_pop")
	}
}

func (l *lowerer) leaveLoader() {
	if l.loaderP == "" {
		return
	}
	prev := l.b.Load("i64", l.loaderP)
	l.b.CallVoid("@jc_method_leave", llvm.Arg{Type: "i64", Val: prev})
}

func (l *lowerer) reenterLoader() {
	if l.loaderP == "" {
		return
	}
	prev := l.b.Load("i64", l.loaderP)
	l.b.CallVoid("@jc_method_reenter", llvm.Arg{Type: "ptr", Val: l.enterClass},
		llvm.Arg{Type: "i64", Val: l.enterSelf}, llvm.Arg{Type: "i64", Val: prev})
}

func elemSize(prim byte) int {
	switch prim {
	case 'Z', 'B':
		return 1
	case 'C', 'S':
		return 2
	case 'I', 'F':
		return 4
	}
	return 8
}

func arrayDesc(comp string) string {
	if strings.HasPrefix(comp, "[") {
		return comp
	}
	return "L" + comp + ";"
}

func (l *lowerer) emitLdc(in classfile.Instr, after []byte) error {
	pool := l.cf.Pool
	switch pool.Tag(in.Idx) {
	case classfile.TagInteger:
		l.push(after, fmt.Sprint(int64(pool.IntConst(in.Idx))))
	case classfile.TagLong:
		l.push(after, fmt.Sprint(pool.LongConst(in.Idx)))
	case classfile.TagFloat:
		l.push(after, fmt.Sprint(int64(math.Float32bits(pool.FloatConst(in.Idx)))))
	case classfile.TagDouble:
		l.push(after, fmt.Sprint(int64(math.Float64bits(pool.DoubleConst(in.Idx)))))
	case classfile.TagString:
		id := l.w.StrID(pool.StringConst(in.Idx))
		v := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
		l.push(after, v)
	case classfile.TagClass:
		name := pool.ClassName(in.Idx)
		if l.w.ClassRef(name) == nil {
			return fmt.Errorf("class %s", name)
		}
		l.push(after, l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(name))))
	case classfile.TagMethodType:
		desc := pool.MethodType(in.Idx)
		id := l.w.StrID(desc)
		str := l.b.Load("i64", fmt.Sprintf("@str.%d", id))
		v := l.callRet("i64", "jc_mt_from_desc", llvm.Arg{Type: "i64", Val: str},
			llvm.Arg{Type: "i64", Val: "0"})
		l.push(after, v)
	case classfile.TagMethodHandle:
		kind, owner, name, desc := pool.MethodHandle(in.Idx)
		if l.w.ClassRef(owner) == nil {
			return fmt.Errorf("class %s", owner)
		}
		caller := "null"
		if l.ci != nil && l.ci.Name != "" {
			caller = "@" + classSym(l.ci.Name)
		}
		nid := l.w.StrID(name)
		did := l.w.StrID(desc)
		v := l.callRet("i64", "jc_mh_link_const",
			llvm.Arg{Type: "i32", Val: fmt.Sprint(kind)},
			llvm.Arg{Type: "i64", Val: l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(owner)))},
			llvm.Arg{Type: "i64", Val: l.b.Load("i64", fmt.Sprintf("@str.%d", nid))},
			llvm.Arg{Type: "i64", Val: l.b.Load("i64", fmt.Sprintf("@str.%d", did))},
			llvm.Arg{Type: "ptr", Val: caller})
		l.push(after, v)
	case classfile.TagDynamic:
		bsmIdx, _, _ := l.cf.Pool.Dynamic(in.Idx)
		bsm := l.cf.Bootstrap(bsmIdx)
		owner := ""
		if bsm != nil {
			_, owner, _, _ = l.cf.Pool.MethodHandle(bsm.MethodHandle)
		}
		if owner != "java/lang/invoke/ConstantBootstraps" {
			return l.emitGenericCondy(in, after)
		}
		plan, err := l.w.planConstantBootstrap(l.cf, in.Idx)
		if err != nil {
			return err
		}
		l.setPC(in.PC)
		v, err := l.emitConstantBootstrap(plan)
		if err != nil {
			return err
		}
		l.push(after, v)
	default:
		return fmt.Errorf("unsupported ldc constant tag %d", pool.Tag(in.Idx))
	}
	return nil
}

func (l *lowerer) emitGetstatic(in classfile.Instr, after []byte) error {
	owner, name, desc := l.cf.Pool.Member(in.Idx)
	if name == "TYPE" && desc == "Ljava/lang/Class;" && strings.HasPrefix(owner, "java/") {
		prim := map[string]string{
			"java/lang/Integer": "int", "java/lang/Long": "long", "java/lang/Short": "short",
			"java/lang/Byte": "byte", "java/lang/Character": "char", "java/lang/Boolean": "boolean",
			"java/lang/Float": "float", "java/lang/Double": "double", "java/lang/Void": "void",
		}[owner]
		if prim == "" {
			prim = owner
		}
		if l.w.ClassRef(prim) == nil {
			l.w.mustClass(prim)
		}
		l.push(after, l.fromPtr(l.b.GlobalAddr("%jc_class", classSym(prim))))
		return nil
	}
	if kind, ok := staticFieldIntrinsic(owner, name); ok {
		v, err := l.emitStaticIntrinsic(kind)
		if err != nil {
			return err
		}
		l.push(after, v)
		return nil
	}
	sf, err := l.w.StaticField(owner, name, desc)
	if err != nil {
		return err
	}
	l.setPC(in.PC)
	l.checkLoaderConstraint(sf.Owner.Name, desc)
	l.ensureInit(sf.Owner.Name)
	self := "0"
	if !l.mi.Static {
		self = l.loadVal(l.localPtr(0))
	}
	getSym := "jc_static_get"
	if isRefDescriptor(desc) {
		getSym = "jc_static_get_ref"
	}
	if sf.Access&classfile.AccVolatile != 0 {
		if isRefDescriptor(desc) {
			getSym = "jc_static_get_ref_ordered"
		} else {
			getSym = "jc_static_get_ordered"
		}
	}
	l.push(after, l.callRet("i64", getSym,
		llvm.Arg{Type: "ptr", Val: "@" + classSym(sf.Owner.Name)},
		llvm.Arg{Type: "i64", Val: self},
		llvm.Arg{Type: "ptr", Val: "@" + sf.Sym}))
	return nil
}

func (l *lowerer) emitPutstatic(in classfile.Instr, before []byte) error {
	owner, name, desc := l.cf.Pool.Member(in.Idx)
	if _, ok := staticFieldIntrinsic(owner, name); ok {
		return nil // System.out and constants are read-only
	}
	sf, err := l.w.StaticField(owner, name, desc)
	if err != nil {
		return err
	}
	l.setPC(in.PC)
	l.checkLoaderConstraint(sf.Owner.Name, desc)
	l.ensureInit(sf.Owner.Name)
	self := "0"
	if !l.mi.Static {
		self = l.loadVal(l.localPtr(0))
	}
	putSym := "jc_static_put"
	if isRefDescriptor(desc) {
		putSym = "jc_static_put_ref"
	}
	if sf.Access&classfile.AccVolatile != 0 {
		if isRefDescriptor(desc) {
			putSym = "jc_static_put_ref_ordered"
		} else {
			putSym = "jc_static_put_ordered"
		}
	}
	l.callRet("void", putSym,
		llvm.Arg{Type: "ptr", Val: "@" + classSym(sf.Owner.Name)},
		llvm.Arg{Type: "i64", Val: self},
		llvm.Arg{Type: "ptr", Val: "@" + sf.Sym},
		llvm.Arg{Type: "i64", Val: l.operand(before, 1)})
	return nil
}

func (l *lowerer) emitInvoke(in classfile.Instr, before, after []byte) error {
	owner, name, desc := l.cf.Pool.Member(in.Idx)
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		return err
	}
	instance := in.Op != classfile.OpInvokestatic
	vals := l.popN(before, len(sig.Params)+btoi(instance))
	var recv string
	if instance {
		recv = vals[0]
		vals = vals[1:]
	}

	if instance && name != "<init>" {
		l.setPC(in.PC)
		msg := l.npeMsg(in.PC, before, len(sig.Params)+1,
			"Cannot invoke \"%s\" because %s is null", l.w.methodDisplay(owner, name, desc))
		l.nullChecked(recv, msg)
	}
	res, haveRes, err := l.callInvoke(in, owner, name, desc, sig, instance, recv, vals)
	if err != nil {
		return err
	}
	if haveRes && kindOfType(sig.Return) != 0 {
		l.push(after, res)
	}
	return nil
}

// callInvoke performs the call and returns a stack-ready i64 result.
func (l *lowerer) callInvoke(in classfile.Instr, owner, name, desc string, sig classfile.MethodSig, instance bool, recv string, vals []string) (string, bool, error) {
	if instance && in.Op != classfile.OpInvokespecial && name == "write" &&
		(desc == "([B)V" || desc == "([BII)V" || desc == "(I)V") {
		if done, err := l.tryFilterOutWrite(in, owner, desc, recv, vals); err != nil || done {
			return "", false, err
		}
	}
	if intr := l.w.intrinsicFor(owner, name, desc); intr != nil {
		if l.w.intrinsicNeedsDynamic(in.Op, owner, name, desc) {
			return l.callInterfaceIntrinsicFallback(in, owner, name, desc, sig, recv, vals, intr)
		}
		return l.callIntrinsic(in, owner, name, desc, sig, recv, vals, intr)
	}

	l.checkLoaderConstraint(owner, desc)
	var args []llvm.Arg
	if instance {
		args = append(args, llvm.Arg{Type: "i64", Val: recv})
	}
	for _, v := range vals {
		args = append(args, llvm.Arg{Type: "i64", Val: v})
	}
	rtype := retLLVM(sig.Return)
	if sc, ok := l.stackCalls[in.PC]; ok {
		slot := l.stackAllocs[in.PC]
		specSym := sc.target.Sym + "$stk"
		if _, exists := l.w.allocSpecs[specSym]; !exists {
			l.w.allocSpecs[specSym] = &allocSpec{ci: sc.target.Owner, mi: sc.target, allocPC: sc.allocPC, sym: specSym}
		}
		l.setPC(in.PC)
		if in.Op == classfile.OpInvokestatic {
			l.ensureInit(sc.target.Owner.Name)
		}
		out := l.callRet(rtype, specSym, append(args, llvm.Arg{Type: "ptr", Val: slot.ptr})...)
		if sig.Return.Kind == classfile.Void {
			return "", false, nil
		}
		return out, true, nil
	}
	var out string
	switch in.Op {
	case classfile.OpInvokestatic:
		mi, err := l.w.lookupMethod(owner, name, desc)
		if err != nil {
			return "", false, err
		}
		if mi.M == nil || (mi.M.Code == nil && !mi.Native) {
			return "", false, fmt.Errorf("no implementation for %s.%s%s", owner, name, desc)
		}
		l.setPC(in.PC)
		l.ensureInit(mi.Owner.Name)
		out = l.callRet(rtype, mi.Sym, args...)
	case classfile.OpInvokespecial:
		mi, err := l.w.lookupMethod(owner, name, desc)
		if err != nil {
			return "", false, err
		}
		if mi.M == nil {
			return "", false, fmt.Errorf("no implementation for %s.%s%s", owner, name, desc)
		}
		if mi.Abstract {
			// Covariant bridge methods in library classes can invoke an
			// abstract superclass declaration (for example Guava's
			// ImmutableSet.iterator). Dispatch through the receiver's vtable
			// slot so the concrete override runs.
			ci := l.w.mustClass(owner)
			if ci == nil {
				return "", false, fmt.Errorf("unknown class %s", owner)
			}
			slot, ok := l.w.findSlot(ci, name, desc)
			if !ok {
				return "", false, fmt.Errorf("no virtual slot for %s.%s%s", owner, name, desc)
			}
			l.setPC(in.PC)
			out = l.emitVtableCall(rtype, slot, recv, args)
			break
		}
		l.setPC(in.PC)
		out = l.callRet(rtype, mi.Sym, args...)
	case classfile.OpInvokevirtual:
		ci := l.w.mustClass(owner)
		if ci == nil {
			return "", false, fmt.Errorf("unknown class %s", owner)
		}
		if target, err := l.w.lookupMethod(owner, name, desc); err == nil && isPrivateMethod(target) {
			if target.M == nil || (target.M.Code == nil && !target.Native) {
				return "", false, fmt.Errorf("no implementation for %s.%s%s", owner, name, desc)
			}
			l.setPC(in.PC)
			if !l.w.sameNest(l.ci, target.Owner) {
				l.throwIllegalAccessError(target, name, desc)
				if sig.Return.Kind == classfile.Void {
					return "", false, nil
				}
				return "0", true, nil
			}
			out = l.callRet(rtype, target.Sym, args...)
			break
		}
		// Closed-world specialization: final methods/classes, classes
		// without compiled subclasses, and class hierarchies where every
		// concrete subtype resolves to the same implementation bind directly.
		if target := l.w.virtualTarget(ci, name, desc); target != nil {
			l.setPC(in.PC)
			out = l.callRet(rtype, target.Sym, args...)
			break
		}
		slot, ok := l.w.findSlot(ci, name, desc)
		if !ok {
			return "", false, fmt.Errorf("no virtual slot for %s.%s%s", owner, name, desc)
		}
		l.setPC(in.PC)
		out = l.emitVtableCall(rtype, slot, recv, args)
	case classfile.OpInvokeinterface:
		if l.w.mustClass(owner) == nil {
			return "", false, fmt.Errorf("unknown interface %s", owner)
		}
		if sym, ok := l.w.ifaceMono[owner+"|"+name+"|"+desc]; ok {
			l.setPC(in.PC)
			out = l.callRet(rtype, sym, args...)
			break
		}
		l.setPC(in.PC)
		obj := l.asObj(recv)
		klass := l.b.Load("ptr", obj)
		nameID := l.w.RawID(name)
		descID := l.w.RawID(desc)
		fn := l.interfaceTarget(klass, owner, nameID, descID)
		out = l.callFrom(rtype, fn, args...)
	default:
		return "", false, fmt.Errorf("bad invoke opcode")
	}
	if rtype == "void" {
		return "", false, nil
	}
	return out, true, nil
}

// callIntrinsic lowers a direct runtime-intrinsic call.
func (l *lowerer) callIntrinsic(in classfile.Instr, owner, name, desc string, sig classfile.MethodSig, recv string, vals []string, intr *Intrinsic) (string, bool, error) {
	// Runtime intrinsics can throw; record the call site so exception
	// handler ranges match the instruction that raised.
	l.setPC(in.PC)
	var callArgs []llvm.Arg
	if intr.ClassArg {
		callArgs = append(callArgs, llvm.Arg{Type: "ptr", Val: "@" + classSym(owner)})
	}
	if intr.Recv {
		callArgs = append(callArgs, l.conv("i64", recv))
	}
	if intr.DropArgs {
		if intr.Sym != "" {
			l.callRet(intr.Ret, intr.Sym)
		}
		return "", false, nil
	}
	rest := intr.Params[btoi(intr.Recv):]
	if len(rest) != len(vals)+len(intr.Extra) {
		return "", false, fmt.Errorf("intrinsic %s.%s%s takes %d args, stack has %d", owner, name, desc, len(rest), len(vals))
	}
	for i, t := range rest[:len(vals)] {
		callArgs = append(callArgs, l.conv(t, vals[i]))
	}
	for _, e := range intr.Extra {
		parts := strings.SplitN(e, " ", 2)
		val := "0"
		if len(parts) == 2 {
			val = parts[1]
		}
		callArgs = append(callArgs, llvm.Arg{Type: parts[0], Val: val})
	}
	if intr.StaticClass != "" {
		if l.w.ClassRef(intr.StaticClass) == nil {
			return "", false, fmt.Errorf("class %s", intr.StaticClass)
		}
		callArgs = append(callArgs, llvm.Arg{Type: "ptr", Val: "@" + classSym(intr.StaticClass)})
	}
	if intr.CallerArg {
		caller := "null"
		if l.ci != nil && l.ci.Name != "" {
			caller = "@" + classSym(l.ci.Name)
		}
		callArgs = append(callArgs, llvm.Arg{Type: "ptr", Val: caller})
	}
	if intr.Sym == "" {
		if intr.Self {
			return recv, true, nil
		}
		return "", false, nil
	}
	sym := intr.Sym
	if intr.Dispatch != "" && in.Op != classfile.OpInvokespecial {
		sym = intr.Dispatch
	}
	if intr.Sym == "jc_throwable_fillInStackTrace" && in.Op == classfile.OpInvokevirtual {
		sym = "jc_throwable_fillInStackTraceVirtual"
	}
	if in.Op == classfile.OpInvokevirtual && intr.VirtualSym != "" {
		sym = intr.VirtualSym
	}
	out := l.callRet(intr.Ret, sym, callArgs...)
	if sig.Return.Kind == classfile.Void {
		return "", false, nil
	}
	if intr.Self {
		return recv, true, nil
	}
	return l.convRet(intr.Ret, out), true, nil
}

// callInterfaceIntrinsicFallback dispatches an invokeinterface/invokevirtual
// whose declared type also has a runtime intrinsic. Compiled/synthetic
// implementations must win over the intrinsic; runtime builtin receivers
// without a compiled entry fall back to the intrinsic implementation.
func (l *lowerer) callInterfaceIntrinsicFallback(in classfile.Instr, owner, name, desc string, sig classfile.MethodSig, recv string, vals []string, intr *Intrinsic) (string, bool, error) {
	if l.w.mustClass(owner) == nil {
		return "", false, fmt.Errorf("unknown interface %s", owner)
	}
	l.setPC(in.PC)
	k64 := l.callRet("i64", "jc_obj_class", llvm.Arg{Type: "i64", Val: recv})
	klass := l.asObj(k64)
	nameID := l.w.RawID(name)
	descID := l.w.RawID(desc)
	var fn string
	if in.Op == classfile.OpInvokeinterface {
		fn = l.b.Call("ptr", "@jc_itab_lookup_compiled",
			llvm.Arg{Type: "ptr", Val: klass},
			llvm.Arg{Type: "ptr", Val: "@" + classSym(owner)},
			llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", nameID)},
			llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", descID)})
	} else {
		fn = l.b.Call("ptr", "@jc_virtual_lookup_compiled",
			llvm.Arg{Type: "ptr", Val: klass},
			llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", nameID)},
			llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", descID)})
	}
	hasFn := l.b.Icmp("ne", "ptr", fn, "null")
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	dynLbl, intrLbl, doneLbl := "ifin_dyn_"+base, "ifin_intr_"+base, "ifin_done_"+base
	l.b.CondBr(hasFn, dynLbl, intrLbl)

	args := []llvm.Arg{{Type: "i64", Val: recv}}
	for _, v := range vals {
		args = append(args, llvm.Arg{Type: "i64", Val: v})
	}
	rtype := retLLVM(sig.Return)
	dyn := l.fn.Block(dynLbl)
	l.b = dyn
	var dynOut string
	if rtype == "void" {
		l.callFrom("void", fn, args...)
	} else {
		dynOut = l.callFrom(rtype, fn, args...)
	}
	dyn.Br(doneLbl)

	intrBlock := l.fn.Block(intrLbl)
	l.b = intrBlock
	intrOut, haveIntr, err := l.callIntrinsic(in, owner, name, desc, sig, recv, vals, intr)
	if err != nil {
		return "", false, err
	}
	intrBlock.Br(doneLbl)

	done := l.fn.Block(doneLbl)
	l.b = done
	if rtype == "void" {
		return "", false, nil
	}
	if !haveIntr {
		intrOut = "0"
	}
	out := l.fn.Tmp()
	done.Raw("%s = phi i64 [ %s, %%%s ], [ %s, %%%s ]", out, dynOut, dynLbl, intrOut, intrLbl)
	return out, true, nil
}

// throwIllegalAccessError raises java.lang.IllegalAccessError for an
// invokevirtual whose resolved private method is not accessible from the
// current class. It branches so lowering can continue emitting unreachable IR.
func (l *lowerer) throwIllegalAccessError(target *MethodInfo, name, desc string) {
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	throwLbl, contLbl := "iae_"+base, "iaec_"+base
	l.b.RawTerm(fmt.Sprintf("br i1 true, label %%%s, label %%%s", throwLbl, contLbl))
	tb := l.fn.Block(throwLbl)
	const errClass = "java/lang/IllegalAccessError"
	l.w.mustClass(errClass)
	cls := tb.Call("ptr", "@jc_class_for_name",
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(errClass))})
	owner := ""
	if target != nil && target.Owner != nil {
		owner = target.Owner.Name
	}
	msg := fmt.Sprintf("class %s tried to access private method '%s.%s%s'",
		strings.ReplaceAll(l.ci.Name, "/", "."), strings.ReplaceAll(owner, "/", "."), name, desc)
	tb.CallVoid("@jc_throw_class", llvm.Arg{Type: "ptr", Val: cls},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(msg))})
	tb.Raw("unreachable")
	l.b = l.fn.Block(contLbl)
}

// interfaceTarget resolves an interface method through a per-call-site inline
// cache. The hot path checks the cached receiver class and loads the cached
// function pointer; only a miss enters jc_itab_lookup via jc_ic_resolve.
// tryFilterOutWrite lowers FilterOutputStream.write(byte[]) to the JDK's
// per-byte write(int) loop when the closed-world subclass overrides write(int).
func (l *lowerer) tryFilterOutWrite(in classfile.Instr, owner, desc, recv string, vals []string) (bool, error) {
	ci := l.w.mustClass(owner)
	fos := l.w.mustClass("java/io/FilterOutputStream")
	os := l.w.mustClass("java/io/OutputStream")
	if ci == nil || fos == nil || os == nil || !l.w.isSubclassOf(ci, os) {
		return false, nil
	}
	var target *MethodInfo
	expect := ""
	builtinWriteInt := desc == "(I)V" && ci.CF == nil && (ci.Name == "java/io/FilterOutputStream" || ci.Name == "java/io/OutputStream")
	builtinWriteArr := desc != "(I)V" && ci.CF == nil && (ci.Name == "java/io/FilterOutputStream" || ci.Name == "java/io/OutputStream")
	if ci.CF != nil && desc != "(I)V" {
		if mi, err := l.w.lookupMethod(ci.Name, "write", "(I)V"); err == nil && mi != nil &&
			mi.M != nil && mi.M.Code != nil && l.w.IsReached(mi.Sym) {
			target = mi
			if mi.Owner == ci {
				expect = ci.Name
			}
		}
	} else if builtinWriteInt || builtinWriteArr {
		for _, n := range l.w.Order {
			c := l.w.Classes[n]
			if c.CF == nil || c.IsIface || c.IsArray || !l.w.isSubclassOf(c, fos) {
				continue
			}
			mi, ok := c.Methods["write(I)V"]
			if !ok || mi.M == nil || mi.M.Code == nil || !l.w.IsReached(mi.Sym) {
				continue
			}
			if target == nil {
				target = mi
				expect = n
			} else if target.Sym != mi.Sym {
				return false, nil
			}
		}
	}
	if target == nil {
		return false, nil
	}
	expectVal := "null"
	if expect != "" {
		expectVal = "@" + classSym(expect)
	}
	l.setPC(in.PC)
	if desc == "(I)V" {
		l.b.CallVoid("@jc_filter_out_write1_cb",
			llvm.Arg{Type: "i64", Val: recv},
			llvm.Arg{Type: "i32", Val: l.trunc32(vals[0])},
			llvm.Arg{Type: "ptr", Val: expectVal},
			llvm.Arg{Type: "ptr", Val: "@" + target.Sym})
		return true, nil
	}
	arr := vals[0]
	var off, length string
	if desc == "([B)V" {
		off = "0"
		arrp := l.nullChecked(arr, "")
		length = l.b.Load("i32", l.b.GEP1("i8", arrp, "8"))
	} else {
		off = l.trunc32(vals[1])
		length = l.trunc32(vals[2])
	}
	l.b.CallVoid("@jc_filter_out_write_arr_cb",
		llvm.Arg{Type: "i64", Val: recv},
		llvm.Arg{Type: "i64", Val: arr},
		llvm.Arg{Type: "i32", Val: off},
		llvm.Arg{Type: "i32", Val: length},
		llvm.Arg{Type: "ptr", Val: expectVal},
		llvm.Arg{Type: "ptr", Val: "@" + target.Sym})
	return true, nil
}

func (l *lowerer) interfaceTarget(klass, iface string, nameID, descID int) string {
	icName := fmt.Sprintf("ic.%d", l.w.icSeq)
	l.w.icSeq++
	l.mod.AddGlobal("@" + icName + " = internal global ptr null")
	entry := l.fn.Tmp()
	l.b.Raw("%s = load atomic ptr, ptr @%s acquire, align 8", entry, icName)
	has := l.b.Icmp("ne", "ptr", entry, "null")
	base := strings.TrimPrefix(l.fn.Tmp(), "%")
	checkLbl, missLbl, hitLbl, doneLbl := "ic_chk_"+base, "ic_miss_"+base, "ic_hit_"+base, "ic_done_"+base
	l.b.CondBr(has, checkLbl, missLbl)

	check := l.fn.Block(checkLbl)
	cachedK := check.Load("ptr", entry)
	same := check.Icmp("eq", "ptr", klass, cachedK)
	check.CondBr(same, hitLbl, missLbl)

	hit := l.fn.Block(hitLbl)
	fnHit := hit.Load("ptr", hit.GEP1("i8", entry, "8"))
	hit.Br(doneLbl)

	miss := l.fn.Block(missLbl)
	fnMiss := miss.Call("ptr", "@jc_ic_resolve",
		llvm.Arg{Type: "ptr", Val: klass},
		llvm.Arg{Type: "ptr", Val: "@" + classSym(iface)},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", nameID)},
		llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", descID)},
		llvm.Arg{Type: "ptr", Val: "@" + icName})
	miss.Br(doneLbl)

	done := l.fn.Block(doneLbl)
	fn := l.fn.Tmp()
	done.Raw("%s = phi ptr [ %s, %%%s ], [ %s, %%%s ]", fn, fnHit, hitLbl, fnMiss, missLbl)
	l.b = done
	return fn
}

func (l *lowerer) emitVtableCall(rtype string, slot int, recv string, args []llvm.Arg) string {
	obj := l.asObj(recv)
	klass := l.b.Load("ptr", obj)
	vt := l.b.Load("ptr", l.b.GEP1("i8", klass, "32"))
	fn := l.b.Load("ptr", l.b.GEP1("i8", vt, fmt.Sprint(slot*8)))
	return l.callFrom(rtype, fn, args...)
}

func (l *lowerer) callFrom(ret, fn string, args ...llvm.Arg) string {
	return l.b.CallFrom(ret, fn, "", args...)
}

func (w *World) findSlot(ci *ClassInfo, name, desc string) (int, bool) {
	for c := ci; c != nil; c = c.Sup {
		if s, ok := c.Slots[name+desc]; ok {
			return s, true
		}
	}
	return 0, false
}

func btoi(b bool) int {
	if b {
		return 1
	}
	return 0
}

func retLLVM(t classfile.Type) string {
	if t.Kind == classfile.Void {
		return "void"
	}
	return "i64"
}

// conv adapts a stack value to a runtime parameter type.
func (l *lowerer) conv(typ, val string) llvm.Arg {
	switch typ {
	case "i32":
		return llvm.Arg{Type: "i32", Val: l.trunc32(val)}
	case "ptr":
		return llvm.Arg{Type: "ptr", Val: l.asObj(val)}
	}
	return llvm.Arg{Type: "i64", Val: val}
}

// convRet turns a runtime return value into a canonical stack value.
func (l *lowerer) convRet(typ, val string) string {
	switch typ {
	case "i32":
		return l.sext32(val)
	case "ptr":
		return l.fromPtr(val)
	case "i64":
		return val
	}
	return val
}

func (l *lowerer) emitHandlerDispatch() error {
	fn := l.fn
	m := l.mi.M
	b := fn.Block("catch")
	l.b = b
	pcv := b.Call("i32", "@jc_get_pc")
	entries := m.Code.Exceptions
	b.Br("chk0")
	next := "chk0"
	for i, e := range entries {
		if _, ok := l.a.Before[int(e.HandlerPC)]; !ok {
			continue // unreachable handler in legacy bytecode
		}
		chk := fn.Block(next)
		ge := chk.Icmp("sge", "i32", pcv, fmt.Sprint(int(e.StartPC)))
		lt := chk.Icmp("slt", "i32", pcv, fmt.Sprint(int(e.EndPC)))
		inRange := chk.Binop("and", "i1", ge, lt)
		nextLabel := fmt.Sprintf("chk%d", i+1)
		if e.CatchType == "" {
			chk.CondBr(inRange, fmt.Sprintf("take%d", i), nextLabel)
		} else {
			if l.w.ClassRef(e.CatchType) == nil {
				return fmt.Errorf("handler class %s", e.CatchType)
			}
			inst := fn.Block(fmt.Sprintf("inst%d", i))
			chk.CondBr(inRange, inst.Label, nextLabel)
			exc := inst.Call("i64", "@jc_pending")
			match := inst.Call("i32", "@jc_instanceof", llvm.Arg{Type: "i64", Val: exc},
				llvm.Arg{Type: "ptr", Val: "@" + classSym(e.CatchType)})
			ok := inst.Icmp("ne", "i32", match, "0")
			inst.CondBr(ok, fmt.Sprintf("take%d", i), nextLabel)
		}
		take := fn.Block(fmt.Sprintf("take%d", i))
		l.b = take
		l.reenterLoader()
		exc := take.Call("i64", "@jc_take_pending")
		l.storeVal(l.stackPtr(0), exc)
		f := take.Call("ptr", "@jc_frame_push")
		take.Store("ptr", f, l.frameP)
		if l.w.Traces || l.w.Frames {
			take.CallVoid("@jc_frame_meta", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(l.ci.Name))},
				llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(l.mi.Name))})
			if l.ci.CF != nil && l.ci.CF.SourceFile != "" {
				take.CallVoid("@jc_frame_source", llvm.Arg{Type: "ptr", Val: fmt.Sprintf("@raw.%d", l.w.RawID(l.ci.CF.SourceFile))})
			}
		}
		take.CallVoid("@jc_frame_arm")
		r := l.callSetjmp(take, f)
		failed := take.Icmp("ne", "i32", r, "0")
		take.CondBr(failed, "catch", l.label(int(e.HandlerPC)))
		next = nextLabel
	}
	last := fn.Block(next)
	l.b = last
	l.releaseLock()
	l.leaveLoader()
	last.CallVoid("@jc_rethrow")
	last.Unreachable()
	return nil
}
