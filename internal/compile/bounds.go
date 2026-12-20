package compile

import "github.com/h4kbas/jc/internal/classfile"

// Bounds-check elimination works on a closed, intra-procedural abstract state.
// It tracks two facts about local int values: non-negativity and an upper
// bound relative to the length of a local array reference. Facts are must
// facts: control-flow joins intersect them and local stores kill them.
const (
	boundLowerProven uint8 = 1 << iota
	boundUpperProven
)

type boundsCheck struct {
	flags uint8
}

type bval struct {
	kind  uint8
	local int
	val   int64
}

const (
	bvUnknown uint8 = iota
	bvRefLocal
	bvIntLocal
	bvConst
	bvLen
)

type factKind uint8

const (
	factNonNeg factKind = iota
	factLtLen
)

type factIdxKind uint8

const (
	idxLocal factIdxKind = iota
	idxConst
)

type factIdx struct {
	kind  factIdxKind
	local int
	val   int64
}

type boundFact struct {
	kind factKind
	idx  factIdx
	arr  int
}

type boundState struct {
	stack    []bval
	facts    map[boundFact]bool
	lenAlias map[int]int // int local holding a copy of array local's length
}

func newBoundState(stack []bval) *boundState {
	return &boundState{
		stack:    stack,
		facts:    map[boundFact]bool{},
		lenAlias: map[int]int{},
	}
}

func cloneBoundState(s *boundState) *boundState {
	out := newBoundState(append([]bval(nil), s.stack...))
	for k := range s.facts {
		out.facts[k] = true
	}
	for k, v := range s.lenAlias {
		out.lenAlias[k] = v
	}
	return out
}

// mergeBoundState intersects src into dst and reports whether dst changed.
func mergeBoundState(dst, src *boundState) bool {
	changed := false
	n := len(dst.stack)
	if len(src.stack) > n {
		n = len(src.stack)
	}
	if len(dst.stack) != n {
		ns := make([]bval, n)
		copy(ns, dst.stack)
		dst.stack = ns
		changed = true
	}
	if len(src.stack) != n {
		for i := range dst.stack {
			if dst.stack[i].kind != bvUnknown {
				dst.stack[i] = bval{}
				changed = true
			}
		}
	} else {
		for i := range dst.stack {
			if dst.stack[i] != src.stack[i] && dst.stack[i].kind != bvUnknown {
				dst.stack[i] = bval{}
				changed = true
			}
		}
	}
	for k := range dst.facts {
		if !src.facts[k] {
			delete(dst.facts, k)
			changed = true
		}
	}
	for k, v := range dst.lenAlias {
		if sv, ok := src.lenAlias[k]; !ok || sv != v {
			delete(dst.lenAlias, k)
			changed = true
		}
	}
	return changed
}

func killIntFacts(st *boundState, slot int) {
	for k := range st.facts {
		if k.idx.kind == idxLocal && k.idx.local == slot {
			delete(st.facts, k)
		}
	}
}

func killRefFacts(st *boundState, slot int) {
	for k := range st.facts {
		if k.kind == factLtLen && k.arr == slot {
			delete(st.facts, k)
		}
	}
	for local, arr := range st.lenAlias {
		if arr == slot {
			delete(st.lenAlias, local)
		}
	}
}

func hasNonNeg(facts map[boundFact]bool, slot int) bool {
	return facts[boundFact{kind: factNonNeg, idx: factIdx{kind: idxLocal, local: slot}}]
}

func hasLtLen(facts map[boundFact]bool, slot int) bool {
	for k := range facts {
		if k.kind == factLtLen && k.idx.kind == idxLocal && k.idx.local == slot {
			return true
		}
	}
	return false
}

func idxKindOf(v bval) (factIdx, bool) {
	switch v.kind {
	case bvIntLocal:
		return factIdx{kind: idxLocal, local: v.local}, true
	case bvConst:
		return factIdx{kind: idxConst, val: v.val}, true
	}
	return factIdx{}, false
}

func valueNonNeg(v bval, facts map[boundFact]bool) bool {
	switch v.kind {
	case bvConst:
		return v.val >= 0
	case bvLen:
		return true
	case bvIntLocal:
		return hasNonNeg(facts, v.local)
	}
	return false
}

func addFacts(st *boundState, facts []boundFact) {
	for _, f := range facts {
		st.facts[f] = true
	}
}

func branchFactSets(op byte, a, b bval) (trueAdd, falseAdd []boundFact) {
	if op >= classfile.OpIfeq && op <= classfile.OpIfle {
		idx, ok := idxKindOf(a)
		if !ok {
			return nil, nil
		}
		f := boundFact{kind: factNonNeg, idx: idx}
		switch op {
		case classfile.OpIfeq:
			trueAdd = append(trueAdd, f)
		case classfile.OpIfne:
			falseAdd = append(falseAdd, f)
		case classfile.OpIflt:
			falseAdd = append(falseAdd, f)
		case classfile.OpIfge:
			trueAdd = append(trueAdd, f)
		case classfile.OpIfgt:
			trueAdd = append(trueAdd, f)
		case classfile.OpIfle:
			falseAdd = append(falseAdd, f)
		}
		return trueAdd, falseAdd
	}
	if op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple {
		if idx, ok := idxKindOf(a); ok && b.kind == bvLen && b.local >= 0 {
			f := boundFact{kind: factLtLen, idx: idx, arr: b.local}
			switch op {
			case classfile.OpIfIcmplt:
				trueAdd = append(trueAdd, f)
			case classfile.OpIfIcmpge:
				falseAdd = append(falseAdd, f)
			}
		}
		if idx, ok := idxKindOf(b); ok && a.kind == bvLen && a.local >= 0 {
			f := boundFact{kind: factLtLen, idx: idx, arr: a.local}
			switch op {
			case classfile.OpIfIcmpgt:
				trueAdd = append(trueAdd, f)
			case classfile.OpIfIcmple:
				falseAdd = append(falseAdd, f)
			}
		}
	}
	return trueAdd, falseAdd
}

func shuffleBoundStack(before []bval, beforeKinds, afterKinds []byte, shuf []int) []bval {
	out := make([]bval, len(afterKinds))
	if len(shuf) == 0 {
		return out
	}
	offsBefore := slotOffsets(beforeKinds)
	offsAfter := slotOffsets(afterKinds)
	for i := range out {
		slot := offsAfter[i]
		if slot >= len(shuf) {
			continue
		}
		src := shuf[slot]
		for j, bo := range offsBefore {
			if j >= len(before) {
				break
			}
			if src >= bo && src < bo+kindWidth(beforeKinds[j]) {
				out[i] = before[j]
				break
			}
		}
	}
	return out
}

// analyzeBounds computes which array bounds checks at each instruction are
// provably redundant. It is a conservative must-analysis; missing a fact only
// leaves an ordinary runtime check in place.
func analyzeBounds(cf *classfile.Class, m *classfile.Method, an *Analysis) map[int]boundsCheck {
	out := map[int]boundsCheck{}
	if m.Code == nil {
		return out
	}
	states := map[int]*boundState{}
	subReturns := subroutineReturnPCs(an.Instrs)
	queue := make([]int, 0, len(an.Before))
	inQueue := map[int]bool{}
	enqueue := func(pc int) {
		if !inQueue[pc] {
			inQueue[pc] = true
			queue = append(queue, pc)
		}
	}
	initialStack := make([]bval, len(an.Before[0]))
	if _, ok := an.Before[0]; ok {
		states[0] = newBoundState(initialStack)
		enqueue(0)
	}
	// Exception handlers can be entered from any protected instruction, so
	// they start with no facts and an unknown exception on the stack.
	for _, e := range m.Code.Exceptions {
		h := int(e.HandlerPC)
		if _, ok := states[h]; !ok {
			states[h] = newBoundState(make([]bval, len(an.Before[h])))
			enqueue(h)
		}
	}
	propagate := func(target int, st *boundState) {
		if _, ok := an.Before[target]; !ok {
			return
		}
		existing, ok := states[target]
		if !ok {
			states[target] = cloneBoundState(st)
			enqueue(target)
			return
		}
		if mergeBoundState(existing, st) {
			enqueue(target)
		}
	}

	for len(queue) > 0 {
		pc := queue[0]
		queue = queue[1:]
		inQueue[pc] = false
		in, ok := an.Index[pc]
		if !ok {
			continue
		}
		st := states[pc]
		before := st.stack
		if len(before) != len(an.Before[pc]) {
			before = make([]bval, len(an.Before[pc]))
			st.stack = before
		}
		cur := cloneBoundState(st)
		cur.stack = append([]bval(nil), before...)
		op := in.Op
		if in.Wide {
			op = in.WideOp
		}

		var trueAdd, falseAdd []boundFact
		if op >= classfile.OpIfeq && op <= classfile.OpIfle {
			if len(before) >= 1 {
				trueAdd, falseAdd = branchFactSets(op, before[len(before)-1], bval{})
			}
		} else if op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple {
			if len(before) >= 2 {
				trueAdd, falseAdd = branchFactSets(op, before[len(before)-2], before[len(before)-1])
			}
		}

		// Record array access checks before modifying the stack.
		if (op >= classfile.OpIaload && op <= classfile.OpSaload) || (op >= classfile.OpIastore && op <= classfile.OpSastore) {
			var arr, idx bval
			if op <= classfile.OpSaload {
				if len(before) >= 2 {
					arr, idx = before[len(before)-2], before[len(before)-1]
				}
			} else if len(before) >= 3 {
				arr, idx = before[len(before)-3], before[len(before)-2]
			}
			var flags uint8
			if valueNonNeg(idx, cur.facts) {
				flags |= boundLowerProven
			}
			if arr.kind == bvRefLocal {
				if ik, ok := idxKindOf(idx); ok {
					if cur.facts[boundFact{kind: factLtLen, idx: ik, arr: arr.local}] {
						flags |= boundUpperProven
					}
				}
			}
			out[pc] = boundsCheck{flags: flags}
		}

		drop := func(n int) {
			if n > len(cur.stack) {
				n = len(cur.stack)
			}
			cur.stack = cur.stack[:len(cur.stack)-n]
		}
		push := func(v bval) { cur.stack = append(cur.stack, v) }
		loadSlot := func() int {
			if op == classfile.OpIload || op == classfile.OpLload || op == classfile.OpFload ||
				op == classfile.OpDload || op == classfile.OpAload ||
				op == classfile.OpIstore || op == classfile.OpLstore || op == classfile.OpFstore ||
				op == classfile.OpDstore || op == classfile.OpAstore {
				return int(in.U16)
			}
			switch {
			case op >= classfile.OpIload0 && op <= classfile.OpIload3:
				return int(op - classfile.OpIload0)
			case op >= classfile.OpLload0 && op <= classfile.OpLload3:
				return int(op-classfile.OpLload0) + 0
			case op >= classfile.OpFload0 && op <= classfile.OpFload3:
				return int(op - classfile.OpFload0)
			case op >= classfile.OpDload0 && op <= classfile.OpDload3:
				return int(op - classfile.OpDload0)
			case op >= classfile.OpAload0 && op <= classfile.OpAload3:
				return int(op - classfile.OpAload0)
			case op >= classfile.OpIstore0 && op <= classfile.OpIstore3:
				return int(op - classfile.OpIstore0)
			case op >= classfile.OpLstore0 && op <= classfile.OpLstore3:
				return int(op - classfile.OpLstore0)
			case op >= classfile.OpFstore0 && op <= classfile.OpFstore3:
				return int(op - classfile.OpFstore0)
			case op >= classfile.OpDstore0 && op <= classfile.OpDstore3:
				return int(op - classfile.OpDstore0)
			case op >= classfile.OpAstore0 && op <= classfile.OpAstore3:
				return int(op - classfile.OpAstore0)
			}
			return 0
		}

		switch {
		case op == classfile.OpNop:
		case op == classfile.OpAconstNull:
			push(bval{})
		case op == classfile.OpIconstM1:
			push(bval{kind: bvConst, val: -1})
		case op >= classfile.OpIconst0 && op <= classfile.OpIconst5:
			push(bval{kind: bvConst, val: int64(op - classfile.OpIconst0)})
		case op >= classfile.OpLconst0 && op <= classfile.OpDconst1:
			push(bval{})
		case op == classfile.OpBipush:
			push(bval{kind: bvConst, val: int64(in.I8)})
		case op == classfile.OpSipush:
			push(bval{kind: bvConst, val: int64(in.I16)})
		case op == classfile.OpLdc || op == classfile.OpLdcW:
			if cf.Pool.Tag(in.Idx) == classfile.TagInteger {
				push(bval{kind: bvConst, val: int64(cf.Pool.IntConst(in.Idx))})
			} else {
				push(bval{})
			}
		case op == classfile.OpLdc2W:
			push(bval{})
		case op == classfile.OpIload || (op >= classfile.OpIload0 && op <= classfile.OpIload3):
			slot := loadSlot()
			if arr, ok := cur.lenAlias[slot]; ok {
				push(bval{kind: bvLen, local: arr})
			} else {
				push(bval{kind: bvIntLocal, local: slot})
			}
		case op == classfile.OpLload || op == classfile.OpFload || op == classfile.OpDload ||
			(op >= classfile.OpLload0 && op <= classfile.OpDload3):
			push(bval{})
		case op == classfile.OpAload || (op >= classfile.OpAload0 && op <= classfile.OpAload3):
			slot := loadSlot()
			push(bval{kind: bvRefLocal, local: slot})
		case op == classfile.OpIstore || (op >= classfile.OpIstore0 && op <= classfile.OpIstore3):
			slot := loadSlot()
			var src bval
			if len(cur.stack) > 0 {
				src = cur.stack[len(cur.stack)-1]
			}
			nonNeg := valueNonNeg(src, cur.facts)
			lenArr, isLen := src.local, src.kind == bvLen
			killIntFacts(cur, slot)
			delete(cur.lenAlias, slot)
			if isLen && lenArr >= 0 {
				cur.lenAlias[slot] = lenArr
			}
			if nonNeg {
				cur.facts[boundFact{kind: factNonNeg, idx: factIdx{kind: idxLocal, local: slot}}] = true
			}
			drop(1)
		case op == classfile.OpLstore || op == classfile.OpDstore ||
			(op >= classfile.OpLstore0 && op <= classfile.OpLstore3) ||
			(op >= classfile.OpDstore0 && op <= classfile.OpDstore3):
			slot := loadSlot()
			killIntFacts(cur, slot)
			if slot+1 < int(m.Code.MaxLocals) {
				killIntFacts(cur, slot+1)
			}
			delete(cur.lenAlias, slot)
			delete(cur.lenAlias, slot+1)
			drop(1)
		case op == classfile.OpFstore || (op >= classfile.OpFstore0 && op <= classfile.OpFstore3):
			drop(1)
		case op == classfile.OpAstore || (op >= classfile.OpAstore0 && op <= classfile.OpAstore3):
			slot := loadSlot()
			killRefFacts(cur, slot)
			drop(1)
		case op == classfile.OpIinc:
			slot := int(in.U16)
			delta := int64(in.I16)
			oldNonNeg := hasNonNeg(cur.facts, slot)
			oldUpper := hasLtLen(cur.facts, slot)
			killIntFacts(cur, slot)
			delete(cur.lenAlias, slot)
			// A non-negative value only stays non-negative past a positive
			// increment when it is below an array length (so +1 cannot wrap).
			if oldNonNeg && (delta == 0 || (delta == 1 && oldUpper)) {
				cur.facts[boundFact{kind: factNonNeg, idx: factIdx{kind: idxLocal, local: slot}}] = true
			}
		case op >= classfile.OpIaload && op <= classfile.OpSaload:
			drop(2)
			push(bval{})
		case op >= classfile.OpIastore && op <= classfile.OpSastore:
			drop(3)
		case op == classfile.OpArraylength:
			arr := bval{}
			if len(cur.stack) > 0 {
				arr = cur.stack[len(cur.stack)-1]
			}
			drop(1)
			if arr.kind == bvRefLocal {
				push(bval{kind: bvLen, local: arr.local})
			} else {
				push(bval{kind: bvLen, local: -1})
			}
		case op == classfile.OpNewarray || op == classfile.OpAnewarray:
			drop(1)
			push(bval{})
		case op == classfile.OpMultianewarray:
			drop(int(in.U16))
			push(bval{})
		case op == classfile.OpNew:
			push(bval{})
		case op == classfile.OpDup || op == classfile.OpDupX1 || op == classfile.OpDupX2 ||
			op == classfile.OpDup2 || op == classfile.OpDup2X1 || op == classfile.OpDup2X2 || op == classfile.OpSwap:
			cur.stack = shuffleBoundStack(cur.stack, an.Before[pc], an.After[pc], an.Shuf[pc])
		case op == classfile.OpPop || op == classfile.OpPop2:
			if len(an.After[pc]) <= len(cur.stack) {
				cur.stack = cur.stack[:len(an.After[pc])]
			}
		case op == classfile.OpIadd || op == classfile.OpIsub || op == classfile.OpImul ||
			op == classfile.OpIdiv || op == classfile.OpIrem || op == classfile.OpIneg ||
			op == classfile.OpIshl || op == classfile.OpIshr || op == classfile.OpIushr ||
			op == classfile.OpIand || op == classfile.OpIor || op == classfile.OpIxor ||
			op == classfile.OpLadd || op == classfile.OpLsub || op == classfile.OpLmul ||
			op == classfile.OpLdiv || op == classfile.OpLrem || op == classfile.OpLneg ||
			op == classfile.OpLshl || op == classfile.OpLshr || op == classfile.OpLushr ||
			op == classfile.OpLand || op == classfile.OpLor || op == classfile.OpLxor ||
			op == classfile.OpFadd || op == classfile.OpFsub || op == classfile.OpFmul ||
			op == classfile.OpFdiv || op == classfile.OpFrem || op == classfile.OpFneg ||
			op == classfile.OpDadd || op == classfile.OpDsub || op == classfile.OpDmul ||
			op == classfile.OpDdiv || op == classfile.OpDrem || op == classfile.OpDneg:
			if op == classfile.OpIneg || op == classfile.OpLneg || op == classfile.OpFneg || op == classfile.OpDneg {
				drop(1)
				push(bval{})
			} else {
				drop(2)
				push(bval{})
			}
		case op == classfile.OpLcmp || op == classfile.OpFcmpl || op == classfile.OpFcmpg ||
			op == classfile.OpDcmpl || op == classfile.OpDcmpg:
			drop(2)
			push(bval{})
		case op >= classfile.OpI2l && op <= classfile.OpI2s:
			// checkcast preserves the reference value; conversions produce a
			// different numeric value and lose symbolic bounds information.
			drop(1)
			push(bval{})
		case op == classfile.OpCheckcast:
			// Keep the current symbolic reference value.
		case op == classfile.OpInstanceof:
			drop(1)
			push(bval{})
		case op == classfile.OpGetstatic:
			push(bval{})
		case op == classfile.OpPutstatic:
			drop(1)
		case op == classfile.OpGetfield:
			drop(1)
			push(bval{})
		case op == classfile.OpPutfield:
			drop(2)
		case op == classfile.OpInvokevirtual || op == classfile.OpInvokespecial ||
			op == classfile.OpInvokestatic || op == classfile.OpInvokeinterface:
			owner, name, desc := cf.Pool.Member(in.Idx)
			_ = owner
			_ = name
			if sig, err := classfile.ParseMethodSig(desc); err == nil {
				popN := len(sig.Params)
				if op != classfile.OpInvokestatic {
					popN++
				}
				drop(popN)
				if sig.Return.Kind != classfile.Void {
					push(bval{})
				}
			} else {
				cur.stack = make([]bval, len(an.After[pc]))
			}
		case op == classfile.OpInvokedynamic:
			_, _, desc := cf.Pool.InvokeDynamic(in.Idx)
			if sig, err := classfile.ParseMethodSig(desc); err == nil {
				drop(len(sig.Params))
				if sig.Return.Kind != classfile.Void {
					push(bval{})
				}
			} else {
				cur.stack = make([]bval, len(an.After[pc]))
			}
		case op >= classfile.OpIfeq && op <= classfile.OpIfAcmpne:
			if op <= classfile.OpIfle {
				drop(1)
			} else {
				drop(2)
			}
		case op == classfile.OpIfnull || op == classfile.OpIfnonnull:
			drop(1)
		case op == classfile.OpGoto || op == classfile.OpGotoW:
		case op == classfile.OpJsr || op == classfile.OpJsrW:
			push(bval{})
		case op == classfile.OpRet:
		case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
			drop(1)
		case op == classfile.OpMonitorenter || op == classfile.OpMonitorexit:
			drop(1)
		case op == classfile.OpIreturn || op == classfile.OpLreturn || op == classfile.OpFreturn ||
			op == classfile.OpDreturn || op == classfile.OpAreturn || op == classfile.OpAthrow:
			drop(1)
		case op == classfile.OpReturn:
		default:
			cur.stack = make([]bval, len(an.After[pc]))
		}
		if len(cur.stack) > len(an.After[pc]) {
			cur.stack = cur.stack[:len(an.After[pc])]
		}
		for len(cur.stack) < len(an.After[pc]) {
			cur.stack = append(cur.stack, bval{})
		}

		switch {
		case op == classfile.OpGoto || op == classfile.OpGotoW:
			propagate(in.Off, cur)
		case op == classfile.OpJsr || op == classfile.OpJsrW:
			propagate(in.Off, cur)
		case op == classfile.OpRet:
			for _, target := range subReturns {
				propagate(target, cur)
			}
		case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
			propagate(in.Def, cur)
			for _, t := range in.Jmp {
				propagate(t, cur)
			}
		case op >= classfile.OpIfeq && op <= classfile.OpIfle ||
			op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple ||
			op >= classfile.OpIfAcmpeq && op <= classfile.OpIfAcmpne ||
			op == classfile.OpIfnull || op == classfile.OpIfnonnull:
			target := cloneBoundState(cur)
			addFacts(target, trueAdd)
			propagate(in.Off, target)
			fall := cloneBoundState(cur)
			addFacts(fall, falseAdd)
			propagate(pc+in.Len, fall)
		case in.IsReturn():
		default:
			propagate(pc+in.Len, cur)
		}
	}
	return out
}
