package compile

import (
	"github.com/h4kbas/jc/internal/classfile"
)

// bitset is a small growable set of token indices used by escape analysis.
type bitset []uint64

func (b bitset) clone() bitset {
	if len(b) == 0 {
		return nil
	}
	c := make(bitset, len(b))
	copy(c, b)
	return c
}

func (b *bitset) add(i int) bool {
	w := i / 64
	if len(*b) <= w {
		n := make(bitset, w+1)
		copy(n, *b)
		*b = n
	}
	bit := uint64(1) << uint(i%64)
	if (*b)[w]&bit != 0 {
		return false
	}
	(*b)[w] |= bit
	return true
}

func (b *bitset) union(o bitset) bool {
	if len(o) == 0 {
		return false
	}
	if len(*b) < len(o) {
		n := make(bitset, len(o))
		copy(n, *b)
		*b = n
	}
	changed := false
	for i, x := range o {
		if x == 0 {
			continue
		}
		before := (*b)[i]
		(*b)[i] |= x
		if (*b)[i] != before {
			changed = true
		}
	}
	return changed
}

func (b bitset) has(i int) bool {
	w := i / 64
	return w < len(b) && b[w]&(uint64(1)<<uint(i%64)) != 0
}

func (b bitset) each(fn func(int)) {
	for w, x := range b {
		for x != 0 {
			bit := x & -x
			idx := w*64 + trailingZeros(bit)
			fn(idx)
			x &^= bit
		}
	}
}

func trailingZeros(x uint64) int {
	n := 0
	for x&1 == 0 {
		x >>= 1
		n++
	}
	return n
}

func bitsetCount(b bitset) int {
	n := 0
	for _, x := range b {
		for x != 0 {
			n++
			x &^= x & -x
		}
	}
	return n
}

// escSummary describes how a method's reference parameters escape. Parameter
// positions include the receiver at 0 for instance methods. escape marks
// parameters that may be stored somewhere outside the method call; retAlias
// marks parameters whose object identity may be returned.
type escSummary struct {
	escape        bitset
	retAlias      bitset
	retAllocPC    int    // new PC whose object is the sole returned value, or -1
	retAllocClass string // class allocated at retAllocPC
}

// stackAlloc describes a non-escaping allocation lowered to a stack slot.
type stackAlloc struct {
	ptr   string
	words int
}

// stackSite is an allocation site selected for stack storage.
type stackSite struct {
	size int
}

// callStackSite is a direct factory call whose returned allocation can use a
// caller stack slot through the callee's specialized entry point.
type callStackSite struct {
	target  *MethodInfo
	allocPC int
	size    int
}

// escapePlan lists the stack-storage opportunities discovered in one method.
type escapePlan struct {
	newSites  map[int]stackSite
	callSites map[int]callStackSite
}

// allocSpec describes a specialized factory function generated for one
// returned-allocation site.
type allocSpec struct {
	ci      *ClassInfo
	mi      *MethodInfo
	allocPC int
	sym     string
	emitted bool
}

// escState is the abstract state at one bytecode offset. Locals are indexed by
// JVM local slot; stack entries follow the logical operand stack (category 2
// entries occupy one entry but are never references).
type escState struct {
	locals []bitset
	stack  []bitset
}

func (s *escState) clone() *escState {
	n := &escState{locals: make([]bitset, len(s.locals)), stack: make([]bitset, len(s.stack))}
	for i, b := range s.locals {
		n.locals[i] = b.clone()
	}
	for i, b := range s.stack {
		n.stack[i] = b.clone()
	}
	return n
}

func bitsetEqual(a, b bitset) bool {
	n := len(a)
	if len(b) > n {
		n = len(b)
	}
	for i := 0; i < n; i++ {
		var x, y uint64
		if i < len(a) {
			x = a[i]
		}
		if i < len(b) {
			y = b[i]
		}
		if x != y {
			return false
		}
	}
	return true
}

// mergeState unions src into dst and reports whether dst changed.
func mergeState(dst, src *escState) bool {
	changed := false
	for i, b := range src.locals {
		if len(b) == 0 {
			continue
		}
		if dst.locals[i].union(b) {
			changed = true
		}
	}
	for i, b := range src.stack {
		if len(b) == 0 {
			continue
		}
		if dst.stack[i].union(b) {
			changed = true
		}
	}
	return changed
}

// escapeCall describes a call target for escape propagation.
type escapeCall struct {
	known    bool
	direct   *escSummary
	noEscape bool // intrinsic known not to retain its arguments
}

// buildEscapeSummaries computes interprocedural parameter escape summaries for
// every compiled bytecode method. It is a monotone fixed point: initial
// summaries assume no parameter escapes, and the body scan adds escape and
// return-alias facts until nothing changes.
func (w *World) buildEscapeSummaries() error {
	w.escSummaries = map[string]*escSummary{}
	w.escMethods = map[string]*MethodInfo{}
	w.escapeFailed = map[string]bool{}
	w.methodAnalyses = map[string]*Analysis{}
	type methodAnalysis struct {
		ci     *ClassInfo
		mi     *MethodInfo
		an     *Analysis
		failed bool
		deps   map[string]bool
	}
	recordFailure := func(mi *MethodInfo, err error) bool {
		w.escapeFailed[mi.Sym] = true
		if w.collectErrors {
			w.issues = append(w.issues, CompileIssue{
				Method:  mi.Owner.Name + "." + mi.Name + mi.Desc,
				Error:   err.Error(),
				Stubbed: w.reflectionOnly[mi.Sym],
			})
			return true
		}
		return w.canStubUnsupported(mi)
	}
	var methods []methodAnalysis
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci.CF == nil {
			continue
		}
		for _, m := range ci.CF.Methods {
			if m.Code == nil {
				continue
			}
			mi := ci.Methods[m.Name+m.Descriptor]
			if mi == nil || !w.IsReached(mi.Sym) {
				continue
			}
			an, err := analyze(ci.CF, m, w)
			if err != nil {
				if recordFailure(mi, err) {
					continue
				}
				return err
			}
			if w.checkOnly {
				// Check mode validates each method during lowering; do not
				// retain analyses for every method in the graph at once.
				continue
			}
			methods = append(methods, methodAnalysis{ci: ci, mi: mi, an: an})
			w.methodAnalyses[mi.Sym] = an
			w.escMethods[mi.Sym] = mi
			w.escSummaries[mi.Sym] = &escSummary{retAllocPC: -1}
		}
	}
	if w.checkOnly {
		return nil
	}
	symIndex := make(map[string]int, len(methods))
	for i := range methods {
		symIndex[methods[i].mi.Sym] = i
	}
	// Dependency-driven worklist: a method only needs re-summarising when one
	// of its direct callees gains escape/alias facts. The old global loop
	// rescanned every method on each propagation hop, which dominated dense
	// call graphs.
	callers := make(map[string][]int)
	queue := make([]int, 0, len(methods))
	queued := make([]bool, len(methods))
	push := func(i int) {
		if !queued[i] && !methods[i].failed {
			queued[i] = true
			queue = append(queue, i)
		}
	}
	for i := range methods {
		push(i)
	}
	for len(queue) > 0 {
		i := queue[0]
		queue = queue[1:]
		queued[i] = false
		ma := &methods[i]
		if ma.failed {
			continue
		}
		deps := map[string]bool{}
		old := w.escSummaries[ma.mi.Sym]
		ns, err := w.summarizeMethod(ma.ci, ma.mi, ma.an, func(target *MethodInfo) {
			deps[target.Sym] = true
		})
		if err != nil {
			if recordFailure(ma.mi, err) {
				ma.failed = true
				delete(w.escSummaries, ma.mi.Sym)
				delete(w.escMethods, ma.mi.Sym)
				// Recompute direct callers that previously saw this summary.
				for dep := range ma.deps {
					for _, ci := range callers[dep] {
						push(ci)
					}
				}
				continue
			}
			return err
		}
		if ma.deps == nil {
			ma.deps = map[string]bool{}
		}
		for dep := range deps {
			if !ma.deps[dep] {
				ma.deps[dep] = true
				if _, ok := symIndex[dep]; ok {
					callers[dep] = append(callers[dep], i)
				}
			}
		}
		changed := old.escape.union(ns.escape) || old.retAlias.union(ns.retAlias)
		if changed {
			for dep := range ma.deps {
				for _, ci := range callers[dep] {
					push(ci)
				}
			}
		}
	}
	for i := range methods {
		ma := &methods[i]
		if ma.failed {
			continue
		}
		if pc, cls, ok := w.findReturnAlloc(ma.ci, ma.mi, ma.an); ok {
			s := w.escSummaries[ma.mi.Sym]
			s.retAllocPC = pc
			s.retAllocClass = cls
		}
	}
	return nil
}

// callTarget resolves a direct non-intrinsic method target for a call
// instruction, mirroring the devirtualization rules used by lowering.
func (w *World) callTarget(cf *classfile.Class, in classfile.Instr) *MethodInfo {
	owner, name, desc := cf.Pool.Member(in.Idx)
	switch in.Op {
	case classfile.OpInvokestatic, classfile.OpInvokespecial:
		mi, err := w.lookupMethod(owner, name, desc)
		if err != nil {
			return nil
		}
		return mi
	case classfile.OpInvokevirtual:
		ci := w.mustClass(owner)
		if ci == nil {
			return nil
		}
		t, err := w.lookupMethod(owner, name, desc)
		if err != nil {
			return nil
		}
		if isPrivateMethod(t) {
			if w.sameNest(w.mustClass(cf.Name), t.Owner) {
				return t
			}
			return nil
		}
		if !w.devirtualizable(ci, t) {
			return nil
		}
		return t
	case classfile.OpInvokeinterface:
		sym, ok := w.ifaceMono[owner+"|"+name+"|"+desc]
		if !ok {
			return nil
		}
		return w.escMethods[sym]
	}
	return nil
}

// findReturnAlloc finds a new instruction in the method whose object escapes
// only through a single return value. Such an allocation can be redirected to
// caller-owned stack storage when the call result itself is non-escaping.
func (w *World) findReturnAlloc(ci *ClassInfo, mi *MethodInfo, an *Analysis) (int, string, bool) {
	if kindOfType(mi.Sig.Return) != kRef {
		return 0, "", false
	}
	siteToken := map[int]int{}
	tokenClass := map[int]string{}
	next := 0
	for _, in := range an.Instrs {
		if in.Op == classfile.OpNew {
			siteToken[in.PC] = next
			tokenClass[next] = ci.CF.Pool.ClassName(in.Idx)
			next++
		}
		if in.Op == classfile.OpInvokedynamic {
			return 0, "", false
		}
	}
	if next == 0 {
		return 0, "", false
	}
	escapedOther := make(bitset, (next+63)/64)
	returned := make(bitset, (next+63)/64)
	badReturn := false
	run, err := newEscRunner(w, ci, mi, an, true)
	if err != nil {
		return 0, "", false
	}
	run.newToken = func(pc int) bitset {
		tok, ok := siteToken[pc]
		if !ok {
			return nil
		}
		var s bitset
		s.add(tok)
		return s
	}
	run.onEscape = func(set bitset) { escapedOther.union(set) }
	run.onReturn = func(set bitset) {
		if bitsetCount(set) != 1 {
			badReturn = true
			return
		}
		returned.union(set)
	}
	run.initialLocals = make([]bitset, int(mi.M.Code.MaxLocals))
	if err := run.run(); err != nil {
		return 0, "", false
	}
	if badReturn || bitsetCount(returned) != 1 {
		return 0, "", false
	}
	liveIn := localLiveness(an, mi.M)
	var site int = -1
	returned.each(func(i int) { site = i })
	if site < 0 || escapedOther.has(site) {
		return 0, "", false
	}
	pc := -1
	for p, tok := range siteToken {
		if tok == site {
			pc = p
			break
		}
	}
	if pc < 0 {
		return 0, "", false
	}
	if prevLiveAtSite(run.states[pc], liveIn[pc], site) {
		return 0, "", false
	}
	name := tokenClass[site]
	cls := w.mustClass(name)
	if cls == nil || cls.CF == nil || cls.IsBuiltin || cls.IsArray || cls.IsIface || cls.Synthetic || cls.Size <= 0 {
		return 0, "", false
	}
	if w.resolveFinalizeMI(cls) != nil {
		return 0, "", false
	}
	return pc, name, true
}

func (w *World) summarizeMethod(ci *ClassInfo, mi *MethodInfo, an *Analysis, onCall func(*MethodInfo)) (*escSummary, error) {
	res := &escSummary{}
	run, err := newEscRunner(w, ci, mi, an, false)
	if err != nil {
		return nil, err
	}
	run.onCall = onCall
	run.onEscape = func(set bitset) { res.escape.union(set) }
	run.onReturn = func(set bitset) { res.retAlias.union(set) }
	run.newToken = func(pc int) bitset { return nil }
	initialLocals := make([]bitset, int(mi.M.Code.MaxLocals))
	slot := 0
	pos := 0
	if !mi.Static {
		initialLocals[slot].add(pos)
		pos++
		slot++
	}
	for _, p := range mi.Sig.Params {
		if kindOfType(p) == kRef {
			initialLocals[slot].add(pos)
		}
		pos++
		slot += p.Kind.Slots()
	}
	run.initialLocals = initialLocals
	if err := run.run(); err != nil {
		return nil, err
	}
	return res, nil
}

// analyzeMethodEscape runs the intraprocedural reference flow for a method and
// returns the allocation PCs that can safely live in stack storage.
func (w *World) analyzeMethodEscape(ci *ClassInfo, mi *MethodInfo, an *Analysis) (*escapePlan, error) {
	siteToken := map[int]int{}
	tokenClass := map[int]string{}
	tokenCall := map[int]*MethodInfo{}
	tokenCallPC := map[int]int{}
	next := 0
	for _, in := range an.Instrs {
		switch in.Op {
		case classfile.OpNew:
			name := ci.CF.Pool.ClassName(in.Idx)
			siteToken[in.PC] = next
			tokenClass[next] = name
			next++
		case classfile.OpInvokevirtual, classfile.OpInvokespecial, classfile.OpInvokestatic, classfile.OpInvokeinterface:
			owner, name, desc := ci.CF.Pool.Member(in.Idx)
			if w.intrinsicFor(owner, name, desc) != nil {
				continue
			}
			target := w.callTarget(ci.CF, in)
			if target == nil {
				continue
			}
			sum := w.escSummaries[target.Sym]
			if sum == nil || sum.retAllocPC < 0 || sum.retAllocClass == "" {
				continue
			}
			if sig, err := classfile.ParseMethodSig(desc); err != nil || kindOfType(sig.Return) != kRef {
				continue
			}
			siteToken[in.PC] = next
			tokenClass[next] = sum.retAllocClass
			tokenCall[next] = target
			tokenCallPC[next] = sum.retAllocPC
			next++
		}
	}
	if next == 0 {
		return &escapePlan{}, nil
	}
	escaped := make(bitset, (next+63)/64)
	run, err := newEscRunner(w, ci, mi, an, true)
	if err != nil {
		return nil, err
	}
	run.callTokens = map[int]bitset{}
	for pc, tok := range siteToken {
		if tokenCall[tok] != nil {
			var b bitset
			b.add(tok)
			run.callTokens[pc] = b
		}
	}
	run.newToken = func(pc int) bitset {
		if tokenCall != nil {
			if tok, ok := siteToken[pc]; ok && tokenCall[tok] == nil {
				var s bitset
				s.add(tok)
				return s
			}
		}
		return nil
	}
	run.onEscape = func(set bitset) { escaped.union(set) }
	run.onReturn = func(set bitset) { escaped.union(set) }
	run.initialLocals = make([]bitset, int(mi.M.Code.MaxLocals))
	if err := run.run(); err != nil {
		return nil, err
	}
	liveIn := localLiveness(an, mi.M)
	plan := &escapePlan{newSites: map[int]stackSite{}, callSites: map[int]callStackSite{}}
	for pc, tok := range siteToken {
		if escaped.has(tok) {
			continue
		}
		name := tokenClass[tok]
		cls := w.mustClass(name)
		if cls == nil || cls.CF == nil || cls.IsBuiltin || cls.IsArray || cls.IsIface || cls.Synthetic || cls.Size <= 0 {
			continue
		}
		if w.resolveFinalizeMI(cls) != nil {
			continue
		}
		if prevLiveAtSite(run.states[pc], liveIn[pc], tok) {
			continue
		}
		if target := tokenCall[tok]; target != nil {
			plan.callSites[pc] = callStackSite{target: target, allocPC: tokenCallPC[tok], size: cls.Size}
		} else {
			plan.newSites[pc] = stackSite{size: cls.Size}
		}
	}
	return plan, nil
}

// buildCFG returns normal and exception-handler successors per bytecode PC.
func buildCFG(a *Analysis, m *classfile.Method) map[int][]int {
	succ := map[int][]int{}
	subReturns := subroutineReturnPCs(a.Instrs)
	for _, in := range a.Instrs {
		var s []int
		op := in.Op
		if in.Wide {
			op = in.WideOp
		}
		switch {
		case op == classfile.OpJsr || op == classfile.OpJsrW:
			s = append(s, in.Off)
		case op == classfile.OpRet:
			s = append(s, subReturns...)
		case op >= classfile.OpIfeq && op <= classfile.OpIfle,
			op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple,
			op == classfile.OpIfAcmpeq || op == classfile.OpIfAcmpne,
			op == classfile.OpIfnull || op == classfile.OpIfnonnull:
			s = append(s, in.Off, in.PC+in.Len)
		case op == classfile.OpGoto || op == classfile.OpGotoW:
			s = append(s, in.Off)
		case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
			s = append(s, in.Jmp...)
			s = append(s, in.Def)
		case op == classfile.OpIreturn || op == classfile.OpLreturn || op == classfile.OpFreturn ||
			op == classfile.OpDreturn || op == classfile.OpAreturn || op == classfile.OpReturn || op == classfile.OpAthrow:
			// no normal successor
		default:
			s = append(s, in.PC+in.Len)
		}
		for _, e := range m.Code.Exceptions {
			if in.PC >= int(e.StartPC) && in.PC < int(e.EndPC) {
				s = append(s, int(e.HandlerPC))
			}
		}
		succ[in.PC] = s
	}
	return succ
}

// prevLiveAtSite reports whether an earlier instance of the same allocation
// site may still be live when the new instruction runs.
func prevLiveAtSite(st *escState, live bitset, tok int) bool {
	if st == nil {
		return false
	}
	for _, set := range st.stack {
		if set.has(tok) {
			return true
		}
	}
	for slot, set := range st.locals {
		if set.has(tok) && live.has(slot) {
			return true
		}
	}
	return false
}

// localRW returns the local slots read and written by an instruction.
func localRW(in classfile.Instr) (uses, defs []int) {
	op := in.Op
	idx := int(in.U16)
	if in.Wide {
		op = in.WideOp
	}
	base := func(v byte, start byte) int { return int(v - start) }
	switch {
	case op == classfile.OpIload || op == classfile.OpFload || op == classfile.OpAload:
		uses = append(uses, idx)
	case op == classfile.OpLload || op == classfile.OpDload:
		uses = append(uses, idx, idx+1)
	case op >= classfile.OpIload0 && op <= classfile.OpIload3:
		uses = append(uses, base(op, classfile.OpIload0))
	case op >= classfile.OpLload0 && op <= classfile.OpLload3:
		i := base(op, classfile.OpLload0)
		uses = append(uses, i, i+1)
	case op >= classfile.OpFload0 && op <= classfile.OpFload3:
		uses = append(uses, base(op, classfile.OpFload0))
	case op >= classfile.OpDload0 && op <= classfile.OpDload3:
		i := base(op, classfile.OpDload0)
		uses = append(uses, i, i+1)
	case op >= classfile.OpAload0 && op <= classfile.OpAload3:
		uses = append(uses, base(op, classfile.OpAload0))
	case op == classfile.OpIstore || op == classfile.OpFstore || op == classfile.OpAstore:
		defs = append(defs, idx)
	case op == classfile.OpLstore || op == classfile.OpDstore:
		defs = append(defs, idx, idx+1)
	case op >= classfile.OpIstore0 && op <= classfile.OpIstore3:
		defs = append(defs, base(op, classfile.OpIstore0))
	case op >= classfile.OpLstore0 && op <= classfile.OpLstore3:
		i := base(op, classfile.OpLstore0)
		defs = append(defs, i, i+1)
	case op >= classfile.OpFstore0 && op <= classfile.OpFstore3:
		defs = append(defs, base(op, classfile.OpFstore0))
	case op >= classfile.OpDstore0 && op <= classfile.OpDstore3:
		i := base(op, classfile.OpDstore0)
		defs = append(defs, i, i+1)
	case op >= classfile.OpAstore0 && op <= classfile.OpAstore3:
		defs = append(defs, base(op, classfile.OpAstore0))
	case op == classfile.OpIinc:
		uses = append(uses, idx)
		defs = append(defs, idx)
	case op == classfile.OpRet:
		uses = append(uses, idx)
	}
	return uses, defs
}

// localLiveness computes live-in local slot sets per bytecode offset.
func localLiveness(a *Analysis, m *classfile.Method) map[int]bitset {
	succ := buildCFG(a, m)
	pred := map[int][]int{}
	for pc, ss := range succ {
		for _, s := range ss {
			pred[s] = append(pred[s], pc)
		}
	}
	uses := map[int]bitset{}
	defs := map[int]bitset{}
	for _, in := range a.Instrs {
		u, d := localRW(in)
		us := uses[in.PC]
		for _, i := range u {
			if i >= 0 {
				us.add(i)
			}
		}
		uses[in.PC] = us
		ds := defs[in.PC]
		for _, i := range d {
			if i >= 0 {
				ds.add(i)
			}
		}
		defs[in.PC] = ds
	}
	liveIn := map[int]bitset{}
	queue := make([]int, 0, len(a.Instrs))
	queued := map[int]bool{}
	for _, in := range a.Instrs {
		queue = append(queue, in.PC)
		queued[in.PC] = true
	}
	for len(queue) > 0 {
		pc := queue[0]
		queue = queue[1:]
		queued[pc] = false
		var out bitset
		for _, s := range succ[pc] {
			out.union(liveIn[s])
		}
		// in = (out - defs) | uses
		var next bitset
		for w := 0; w < len(out) || w < len(uses[pc]); w++ {
			var ow uint64
			if w < len(out) {
				ow = out[w]
			}
			var uw uint64
			if w < len(uses[pc]) {
				uw = uses[pc][w]
			}
			var dw uint64
			if w < len(defs[pc]) {
				dw = defs[pc][w]
			}
			v := (ow &^ dw) | uw
			if v != 0 {
				if len(next) <= w {
					n := make(bitset, w+1)
					copy(n, next)
					next = n
				}
				next[w] = v
			}
		}
		if !bitsetEqual(liveIn[pc], next) {
			liveIn[pc] = next
			for _, p := range pred[pc] {
				if !queued[p] {
					queued[p] = true
					queue = append(queue, p)
				}
			}
		}
	}
	return liveIn
}

type escRunner struct {
	w     *World
	ci    *ClassInfo
	mi    *MethodInfo
	cf    *classfile.Class
	an    *Analysis
	m     *classfile.Method
	local bool // true: allocation-site tracking; false: parameter summaries

	initialLocals []bitset
	newToken      func(pc int) bitset
	onCall        func(*MethodInfo)
	onEscape      func(bitset)
	onReturn      func(bitset)

	succ   map[int][]int
	states map[int]*escState
	// callTokens maps a direct factory call PC to the token representing its
	// returned allocation in intraprocedural mode.
	callTokens map[int]bitset
}

func newEscRunner(w *World, ci *ClassInfo, mi *MethodInfo, an *Analysis, local bool) (*escRunner, error) {
	return &escRunner{w: w, ci: ci, mi: mi, cf: ci.CF, an: an, m: mi.M, local: local}, nil
}

func (r *escRunner) callInfo(owner, name, desc string, op byte, idx uint16) escapeCall {
	if intr := r.w.intrinsicFor(owner, name, desc); intr != nil {
		// Object identity/initialisation helpers and explicit no-ops do not
		// retain the receiver or arguments. Every other intrinsic is opaque.
		switch intr.Sym {
		case "jc_obj_class", "jc_obj_hashCode", "jc_obj_equals", "jc_obj_toString", "jc_noop":
			return escapeCall{known: true, noEscape: true}
		case "":
			if name == "<init>" && desc == "()V" {
				return escapeCall{known: true, noEscape: true}
			}
		}
		return escapeCall{}
	}
	target := r.w.callTarget(r.cf, classfile.Instr{Op: op, Idx: idx})
	if target == nil {
		return escapeCall{}
	}
	if target.M == nil || target.M.Code == nil {
		return escapeCall{}
	}
	if r.onCall != nil {
		r.onCall(target)
	}
	s := r.w.escSummaries[target.Sym]
	if s == nil {
		return escapeCall{}
	}
	return escapeCall{known: true, direct: s}
}

// run performs the worklist dataflow over bytecode offsets.
func (r *escRunner) run() error {
	maxLocals := int(r.m.Code.MaxLocals)
	initial := &escState{locals: make([]bitset, maxLocals), stack: nil}
	copy(initial.locals, r.initialLocals)
	inStates := map[int]*escState{}
	r.states = inStates
	queued := map[int]bool{}
	queue := []int{}

	pushEdge := func(pc int, st *escState) {
		if _, ok := r.an.Index[pc]; !ok {
			return
		}
		cur := inStates[pc]
		if cur == nil {
			inStates[pc] = st.clone()
			if !queued[pc] {
				queued[pc] = true
				queue = append(queue, pc)
			}
			return
		}
		if mergeState(cur, st) && !queued[pc] {
			queued[pc] = true
			queue = append(queue, pc)
		}
	}
	pushEdge(0, initial)
	r.succ = buildCFG(r.an, r.m)
	for len(queue) > 0 {
		pc := queue[0]
		queue = queue[1:]
		queued[pc] = false
		in, ok := r.an.Index[pc]
		if !ok {
			continue
		}
		st := inStates[pc]
		after, err := r.simulate(in, st)
		if err != nil {
			return err
		}
		// Normal successor edges.
		for _, n := range r.normalSucc(in) {
			pushEdge(n, after)
		}
		// Exception edges preserve locals from the pre-instruction state and
		// push the thrown exception (not a tracked allocation/parameter).
		for _, e := range r.m.Code.Exceptions {
			if pc >= int(e.StartPC) && pc < int(e.EndPC) {
				hs := &escState{locals: make([]bitset, maxLocals), stack: make([]bitset, 1)}
				for i, b := range st.locals {
					hs.locals[i] = b.clone()
				}
				pushEdge(int(e.HandlerPC), hs)
			}
		}
	}
	return nil
}

func (r *escRunner) normalSucc(in classfile.Instr) []int {
	var s []int
	op := in.Op
	if in.Wide {
		op = in.WideOp
	}
	switch {
	case op == classfile.OpJsr || op == classfile.OpJsrW:
		s = append(s, in.Off)
	case op == classfile.OpRet:
		s = append(s, subroutineReturnPCs(r.an.Instrs)...)
	case op >= classfile.OpIfeq && op <= classfile.OpIfle,
		op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple,
		op == classfile.OpIfAcmpeq || op == classfile.OpIfAcmpne,
		op == classfile.OpIfnull || op == classfile.OpIfnonnull:
		s = append(s, in.Off, in.PC+in.Len)
	case op == classfile.OpGoto || op == classfile.OpGotoW:
		s = append(s, in.Off)
	case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
		s = append(s, in.Jmp...)
		s = append(s, in.Def)
	case op == classfile.OpIreturn || op == classfile.OpLreturn || op == classfile.OpFreturn ||
		op == classfile.OpDreturn || op == classfile.OpAreturn || op == classfile.OpReturn || op == classfile.OpAthrow:
		// no normal successor
	default:
		s = append(s, in.PC+in.Len)
	}
	return s
}

// simulate transfers reference tokens through one instruction.
func (r *escRunner) simulate(in classfile.Instr, before *escState) (*escState, error) {
	st := before.clone()
	op := in.Op
	if in.Wide {
		op = in.WideOp
	}
	pop := func() bitset {
		if len(st.stack) == 0 {
			return nil
		}
		v := st.stack[len(st.stack)-1]
		st.stack = st.stack[:len(st.stack)-1]
		return v
	}
	push := func(v bitset) { st.stack = append(st.stack, v) }
	popN := func(n int) []bitset {
		out := make([]bitset, n)
		for i := n - 1; i >= 0; i-- {
			out[i] = pop()
		}
		return out
	}
	escape := func(v bitset) { r.onEscape(v) }

	if in.Wide {
		switch op {
		case classfile.OpIinc:
			return st, nil
		case classfile.OpIload, classfile.OpFload, classfile.OpLload, classfile.OpDload:
			push(nil)
			return st, nil
		case classfile.OpAload:
			idx := int(in.U16)
			var v bitset
			if idx < len(st.locals) {
				v = st.locals[idx]
			}
			push(v)
			return st, nil
		case classfile.OpIstore, classfile.OpFstore, classfile.OpLstore, classfile.OpDstore:
			pop()
			idx := int(in.U16)
			if idx < len(st.locals) {
				st.locals[idx] = nil
			}
			return st, nil
		case classfile.OpAstore:
			v := pop()
			idx := int(in.U16)
			if idx < len(st.locals) {
				st.locals[idx] = v
			}
			return st, nil
		}
	}

	switch {
	case op == classfile.OpNop:
	case op == classfile.OpAconstNull || op >= classfile.OpIconstM1 && op <= classfile.OpIconst5 ||
		op == classfile.OpLconst0 || op == classfile.OpLconst1 ||
		op >= classfile.OpFconst0 && op <= classfile.OpFconst2 ||
		op == classfile.OpDconst0 || op == classfile.OpDconst1 ||
		op == classfile.OpBipush || op == classfile.OpSipush ||
		op == classfile.OpLdc || op == classfile.OpLdcW || op == classfile.OpLdc2W:
		push(nil)
	case op >= classfile.OpIload0 && op <= classfile.OpDload3 ||
		op == classfile.OpIload || op == classfile.OpLload || op == classfile.OpFload || op == classfile.OpDload:
		push(nil)
	case op >= classfile.OpAload0 && op <= classfile.OpAload3:
		idx := int(op - classfile.OpAload0)
		var v bitset
		if idx < len(st.locals) {
			v = st.locals[idx]
		}
		push(v)
	case op == classfile.OpAload:
		idx := int(in.U16)
		var v bitset
		if idx < len(st.locals) {
			v = st.locals[idx]
		}
		push(v)
	case op == classfile.OpIstore || op == classfile.OpFstore || op == classfile.OpLstore || op == classfile.OpDstore:
		pop()
		idx := int(in.U16)
		if idx < len(st.locals) {
			st.locals[idx] = nil
		}
	case op >= classfile.OpIstore0 && op <= classfile.OpIstore3:
		pop()
		idx := int(op - classfile.OpIstore0)
		if idx < len(st.locals) {
			st.locals[idx] = nil
		}
	case op >= classfile.OpLstore0 && op <= classfile.OpLstore3:
		pop()
		idx := int(op - classfile.OpLstore0)
		if idx < len(st.locals) {
			st.locals[idx] = nil
		}
	case op >= classfile.OpFstore0 && op <= classfile.OpFstore3:
		pop()
		idx := int(op - classfile.OpFstore0)
		if idx < len(st.locals) {
			st.locals[idx] = nil
		}
	case op >= classfile.OpDstore0 && op <= classfile.OpDstore3:
		pop()
		idx := int(op - classfile.OpDstore0)
		if idx < len(st.locals) {
			st.locals[idx] = nil
		}
	case op == classfile.OpAstore:
		v := pop()
		idx := int(in.U16)
		if idx < len(st.locals) {
			st.locals[idx] = v
		}
	case op >= classfile.OpAstore0 && op <= classfile.OpAstore3:
		v := pop()
		idx := int(op - classfile.OpAstore0)
		if idx < len(st.locals) {
			st.locals[idx] = v
		}
	case op == classfile.OpIinc:
	case op >= classfile.OpIaload && op <= classfile.OpSaload:
		pop() // index
		pop() // array
		push(nil)
	case op >= classfile.OpIastore && op <= classfile.OpSastore:
		val := pop()
		pop() // index
		pop() // array
		if op == classfile.OpAastore {
			escape(val)
		}
	case op == classfile.OpArraylength:
		pop()
		push(nil)
	case op == classfile.OpPop:
		pop()
	case op == classfile.OpPop2:
		pop()
		if len(st.stack) > 0 {
			// Category-2 values occupy one logical entry; only pop a second
			// entry when the first was a single-slot value. Reconstructing
			// kind from Before is exact and simpler.
		}
		if len(before.stack) >= 2 {
			kinds := r.an.Before[in.PC]
			if len(kinds) >= 2 {
				top := kinds[len(kinds)-1]
				if top != kLong && top != kDouble {
					pop()
				}
			}
		}
	case op == classfile.OpDup || op == classfile.OpDupX1 || op == classfile.OpDupX2 ||
		op == classfile.OpDup2 || op == classfile.OpDup2X1 || op == classfile.OpDup2X2 || op == classfile.OpSwap:
		// Rebuild the stack through the same shuffle map used by lowering.
		srcs := r.an.Shuf[in.PC]
		beforeKinds := r.an.Before[in.PC]
		afterKinds := r.an.After[in.PC]
		beforeOffs := slotOffsets(beforeKinds)
		afterOffs := slotOffsets(afterKinds)
		slotSet := map[int]bitset{}
		for i, k := range beforeKinds {
			if k == kRef && i < len(before.stack) {
				slotSet[beforeOffs[i]] = before.stack[i]
			}
		}
		ns := make([]bitset, len(afterKinds))
		for i, k := range afterKinds {
			if k != kRef {
				continue
			}
			destOff := afterOffs[i]
			if destOff < len(srcs) {
				ns[i] = slotSet[srcs[destOff]]
			}
		}
		st.stack = ns
	case op == classfile.OpIadd || op == classfile.OpIsub || op == classfile.OpImul ||
		op == classfile.OpIdiv || op == classfile.OpIrem || op == classfile.OpIand ||
		op == classfile.OpIor || op == classfile.OpIxor || op == classfile.OpIshl ||
		op == classfile.OpIshr || op == classfile.OpIushr ||
		op == classfile.OpLadd || op == classfile.OpLsub || op == classfile.OpLmul ||
		op == classfile.OpLdiv || op == classfile.OpLrem || op == classfile.OpLand ||
		op == classfile.OpLor || op == classfile.OpLxor || op == classfile.OpLshl ||
		op == classfile.OpLshr || op == classfile.OpLushr ||
		op == classfile.OpFadd || op == classfile.OpFsub || op == classfile.OpFmul ||
		op == classfile.OpFdiv || op == classfile.OpFrem ||
		op == classfile.OpDadd || op == classfile.OpDsub || op == classfile.OpDmul ||
		op == classfile.OpDdiv || op == classfile.OpDrem ||
		op == classfile.OpLcmp || op == classfile.OpDcmpl || op == classfile.OpDcmpg ||
		op == classfile.OpFcmpl || op == classfile.OpFcmpg:
		pop()
		pop()
		push(nil)
	case op == classfile.OpIneg || op == classfile.OpFneg || op == classfile.OpLneg || op == classfile.OpDneg:
		v := pop()
		push(v)
	case op >= classfile.OpI2l && op <= classfile.OpI2s:
		pop()
		push(nil)
	case op >= classfile.OpIfeq && op <= classfile.OpIfle:
		pop()
	case op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple:
		pop()
		pop()
	case op == classfile.OpIfAcmpeq || op == classfile.OpIfAcmpne:
		pop()
		pop()
	case op == classfile.OpIfnull || op == classfile.OpIfnonnull:
		pop()
	case op == classfile.OpGoto || op == classfile.OpGotoW:
	case op == classfile.OpJsr || op == classfile.OpJsrW:
		push(nil)
	case op == classfile.OpRet:
	case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
		pop()
	case op == classfile.OpAreturn:
		v := pop()
		r.onReturn(v)
	case op == classfile.OpIreturn || op == classfile.OpLreturn || op == classfile.OpFreturn ||
		op == classfile.OpDreturn:
		pop()
	case op == classfile.OpReturn:
	case op == classfile.OpGetstatic:
		push(nil)
	case op == classfile.OpPutstatic:
		v := pop()
		escape(v)
	case op == classfile.OpGetfield:
		pop()
		push(nil)
	case op == classfile.OpPutfield:
		v := pop()
		pop() // receiver
		escape(v)
	case op == classfile.OpInvokevirtual || op == classfile.OpInvokespecial ||
		op == classfile.OpInvokestatic || op == classfile.OpInvokeinterface:
		owner, name, desc := r.cf.Pool.Member(in.Idx)
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return nil, err
		}
		instance := op != classfile.OpInvokestatic
		nvals := len(sig.Params)
		if instance {
			nvals++
		}
		vals := popN(nvals)
		ci := r.callInfo(owner, name, desc, op, in.Idx)
		if !ci.known {
			for _, v := range vals {
				escape(v)
			}
		} else if !ci.noEscape && ci.direct != nil {
			for i, v := range vals {
				if ci.direct.escape.has(i) {
					escape(v)
				}
			}
		}
		var result bitset
		if ci.known && !ci.noEscape && ci.direct != nil {
			for i, v := range vals {
				if ci.direct.retAlias.has(i) {
					result.union(v)
				}
			}
		}
		if r.local && kindOfType(sig.Return) != 0 {
			if tok, ok := r.callTokens[in.PC]; ok {
				result = tok
			}
		}
		if kindOfType(sig.Return) != 0 {
			push(result)
		}
	case op == classfile.OpInvokedynamic:
		_, _, desc := r.cf.Pool.InvokeDynamic(in.Idx)
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return nil, err
		}
		vals := popN(len(sig.Params))
		for _, v := range vals {
			escape(v)
		}
		if kindOfType(sig.Return) != 0 {
			push(nil)
		}
	case op == classfile.OpNew:
		v := r.newToken(in.PC)
		push(v)
	case op == classfile.OpNewarray || op == classfile.OpAnewarray:
		pop()
		push(nil)
	case op == classfile.OpMultianewarray:
		for i := 0; i < int(in.U16); i++ {
			pop()
		}
		push(nil)
	case op == classfile.OpCheckcast:
		v := pop()
		push(v)
	case op == classfile.OpInstanceof:
		pop()
		push(nil)
	case op == classfile.OpAthrow:
		v := pop()
		escape(v)
	case op == classfile.OpMonitorenter || op == classfile.OpMonitorexit:
		v := pop()
		escape(v)
	default:
		// Should be unreachable: Analyze accepted the instruction.
	}
	return st, nil
}
