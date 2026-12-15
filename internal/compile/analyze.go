package compile

import (
	"fmt"

	"github.com/h4kbas/jc/internal/classfile"
)

// Slot kinds used for operand stack simulation. Category 2 values occupy two
// JVM slots but one analysis entry.
const (
	kInt    byte = 1
	kFloat  byte = 2
	kRef    byte = 3
	kLong   byte = 4
	kDouble byte = 5
)

func kindWidth(k byte) int {
	if k == kLong || k == kDouble {
		return 2
	}
	return 1
}

func isCat2(k byte) bool { return k == kLong || k == kDouble }

func kindOfType(t classfile.Type) byte {
	switch t.Kind {
	case classfile.Long:
		return kLong
	case classfile.Double:
		return kDouble
	case classfile.Float:
		return kFloat
	case classfile.Object, classfile.Array:
		return kRef
	case classfile.Void:
		return 0
	}
	return kInt
}

// Analysis holds stack shapes for each bytecode offset.
type Analysis struct {
	Before map[int][]byte
	After  map[int][]byte
	Shuf   map[int][]int // dup family: destination slot -> source slot
	Pops   map[int]int
	Pushes map[int]int
	Instrs []classfile.Instr
	Index  map[int]classfile.Instr
}

func slotOffsets(kinds []byte) []int {
	out := make([]int, len(kinds))
	off := 0
	for i, k := range kinds {
		out[i] = off
		off += kindWidth(k)
	}
	return out
}

func slotDepth(kinds []byte) int {
	d := 0
	for _, k := range kinds {
		d += kindWidth(k)
	}
	return d
}

// Analyze computes the operand stack shape before and after every instruction.
func Analyze(cf *classfile.Class, m *classfile.Method) (*Analysis, error) {
	if m.Code == nil {
		return nil, fmt.Errorf("%s.%s: no code", cf.Name, m.Name)
	}
	ins, err := classfile.Decode(m.Code.Bytes)
	if err != nil {
		return nil, fmt.Errorf("%s.%s: %w", cf.Name, m.Name, err)
	}
	a := &Analysis{
		Before: map[int][]byte{}, After: map[int][]byte{}, Shuf: map[int][]int{},
		Pops: map[int]int{}, Pushes: map[int]int{}, Instrs: ins, Index: map[int]classfile.Instr{},
	}
	for _, in := range ins {
		a.Index[in.PC] = in
	}
	a.Before[0] = []byte{}
	queued := map[int]bool{0: true}
	queue := []int{0}
	for _, e := range m.Code.Exceptions {
		if e.CatchType != "" {
			// verify class exists lazily
		}
		if err := mergeInto(a.Before, int(e.HandlerPC), []byte{kRef}); err != nil {
			return nil, fmt.Errorf("%s.%s: handler %d: %w", cf.Name, m.Name, e.HandlerPC, err)
		}
		if !queued[int(e.HandlerPC)] {
			queued[int(e.HandlerPC)] = true
			queue = append(queue, int(e.HandlerPC))
		}
	}
	for len(queue) > 0 {
		pc := queue[0]
		queue = queue[1:]
		in, ok := a.Index[pc]
		if !ok {
			return nil, fmt.Errorf("%s.%s: branch into the middle of instruction at %d", cf.Name, m.Name, pc)
		}
		before := a.Before[pc]
		after, shuf, err := simulate(cf, in, before)
		if err != nil {
			return nil, fmt.Errorf("%s.%s at pc %d (%s): %w", cf.Name, m.Name, pc, classfile.OpcodeName(in.Op), err)
		}
		a.After[pc] = after
		a.Shuf[pc] = shuf
		a.Pops[pc] = len(before)
		a.Pushes[pc] = len(after)
		var succ []int
		if in.IsBranch() {
			succ = append(succ, in.Off)
		}
		switch in.Op {
		case classfile.OpGoto, classfile.OpGotoW:
		case classfile.OpTableswitch, classfile.OpLookupswitch:
			succ = append(succ, in.Jmp...)
			succ = append(succ, in.Def)
		case classfile.OpIreturn, classfile.OpLreturn, classfile.OpFreturn, classfile.OpDreturn,
			classfile.OpAreturn, classfile.OpReturn, classfile.OpAthrow, classfile.OpRet:
		default:
			succ = append(succ, pc+in.Len)
		}
		for _, s := range succ {
			if s < 0 || s > len(m.Code.Bytes) {
				return nil, fmt.Errorf("%s.%s: bad branch target %d at pc %d", cf.Name, m.Name, s, pc)
			}
			if err := mergeInto(a.Before, s, after); err != nil {
				return nil, fmt.Errorf("%s.%s at pc %d -> %d: %w", cf.Name, m.Name, pc, s, err)
			}
			if !queued[s] {
				queued[s] = true
				queue = append(queue, s)
			}
		}
	}
	return a, nil
}

func mergeInto(frames map[int][]byte, pc int, in []byte) error {
	cur, exists := frames[pc]
	if !exists {
		frames[pc] = append([]byte(nil), in...)
		return nil
	}
	if len(cur) != len(in) {
		return fmt.Errorf("stack depth %d != %d", len(cur), len(in))
	}
	out := make([]byte, len(cur))
	for i := range cur {
		a, b := cur[i], in[i]
		if a == b {
			out[i] = a
			continue
		}
		// null (ref) merged with any reference stays a reference
		if a == kRef || b == kRef {
			if isCat2(a) || isCat2(b) {
				return fmt.Errorf("cannot merge reference with category 2 value")
			}
			out[i] = kRef
			continue
		}
		if isCat2(a) != isCat2(b) {
			return fmt.Errorf("stack kind mismatch at %d: %d vs %d", i, a, b)
		}
		out[i] = a
	}
	frames[pc] = out
	return nil
}

func simulate(cf *classfile.Class, in classfile.Instr, before []byte) ([]byte, []int, error) {
	st := append([]byte(nil), before...)
	pop := func() (byte, error) {
		if len(st) == 0 {
			return 0, fmt.Errorf("operand stack underflow")
		}
		v := st[len(st)-1]
		st = st[:len(st)-1]
		return v, nil
	}
	popRef := func() error {
		v, err := pop()
		if err != nil {
			return err
		}
		if v != kRef {
			return fmt.Errorf("expected reference, got kind %d", v)
		}
		return nil
	}
	push := func(k byte) { st = append(st, k) }

	fieldDesc := func(idx uint16) (string, error) {
		owner, name, desc := cf.Pool.Member(idx)
		if desc == "" {
			return "", fmt.Errorf("bad field reference %s.%s", owner, name)
		}
		return desc, nil
	}
	fieldKind := func(idx uint16) (byte, error) {
		d, err := fieldDesc(idx)
		if err != nil {
			return 0, err
		}
		t, err := classfile.ParseFieldType(d)
		if err != nil {
			return 0, err
		}
		return kindOfType(t), nil
	}
	methodSig := func(idx uint16) (classfile.MethodSig, error) {
		owner, name, desc := cf.Pool.Member(idx)
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return sig, fmt.Errorf("bad method reference %s.%s%s", owner, name, desc)
		}
		return sig, nil
	}
	popArgs := func(sig classfile.MethodSig) error {
		for i := len(sig.Params) - 1; i >= 0; i-- {
			if _, err := pop(); err != nil {
				return err
			}
		}
		return nil
	}

	op := in.Op
	if in.Wide {
		op = in.WideOp
		switch op {
		case classfile.OpIinc:
			return st, nil, nil
		case classfile.OpIload, classfile.OpFload, classfile.OpAload:
			push(kInt)
			if op == classfile.OpFload {
				st[len(st)-1] = kFloat
			} else if op == classfile.OpAload {
				st[len(st)-1] = kRef
			}
			return st, nil, nil
		case classfile.OpLload, classfile.OpDload:
			if op == classfile.OpLload {
				push(kLong)
			} else {
				push(kDouble)
			}
			return st, nil, nil
		case classfile.OpIstore, classfile.OpFstore, classfile.OpAstore, classfile.OpLstore, classfile.OpDstore:
			if _, err := pop(); err != nil {
				return nil, nil, err
			}
			return st, nil, nil
		}
	}

	switch {
	case op == classfile.OpNop:
	case op == classfile.OpAconstNull:
		push(kRef)
	case op >= classfile.OpIconstM1 && op <= classfile.OpIconst5:
		push(kInt)
	case op == classfile.OpLconst0 || op == classfile.OpLconst1:
		push(kLong)
	case op >= classfile.OpFconst0 && op <= classfile.OpFconst2:
		push(kFloat)
	case op == classfile.OpDconst0 || op == classfile.OpDconst1:
		push(kDouble)
	case op == classfile.OpBipush || op == classfile.OpSipush:
		push(kInt)
	case op == classfile.OpLdc || op == classfile.OpLdcW || op == classfile.OpLdc2W:
		switch cf.Pool.Tag(in.Idx) {
		case classfile.TagInteger:
			push(kInt)
		case classfile.TagFloat:
			push(kFloat)
		case classfile.TagLong:
			push(kLong)
		case classfile.TagDouble:
			push(kDouble)
		case classfile.TagString, classfile.TagClass, classfile.TagMethodType, classfile.TagMethodHandle:
			push(kRef)
		case classfile.TagDynamic:
			_, name, desc := cf.Pool.Dynamic(in.Idx)
			t, err := classfile.ParseFieldType(desc)
			if err != nil {
				return nil, nil, fmt.Errorf("dynamic constant %s: %w", name, err)
			}
			push(kindOfType(t))
		default:
			return nil, nil, fmt.Errorf("unsupported ldc constant tag %d", cf.Pool.Tag(in.Idx))
		}
	case op >= classfile.OpIload0 && op <= classfile.OpIload3:
		push(kInt)
	case op >= classfile.OpLload0 && op <= classfile.OpLload3:
		push(kLong)
	case op >= classfile.OpFload0 && op <= classfile.OpFload3:
		push(kFloat)
	case op >= classfile.OpDload0 && op <= classfile.OpDload3:
		push(kDouble)
	case op >= classfile.OpAload0 && op <= classfile.OpAload3:
		push(kRef)
	case op == classfile.OpIload:
		push(kInt)
	case op == classfile.OpLload:
		push(kLong)
	case op == classfile.OpFload:
		push(kFloat)
	case op == classfile.OpDload:
		push(kDouble)
	case op == classfile.OpAload:
		push(kRef)
	case op >= classfile.OpIstore0 && op <= classfile.OpIstore3, op >= classfile.OpFstore0 && op <= classfile.OpFstore3,
		op >= classfile.OpAstore0 && op <= classfile.OpAstore3, op == classfile.OpIstore, op == classfile.OpFstore, op == classfile.OpAstore:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpLstore0 && op <= classfile.OpLstore3, op >= classfile.OpDstore0 && op <= classfile.OpDstore3,
		op == classfile.OpLstore, op == classfile.OpDstore:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIaload || op == classfile.OpBaload || op == classfile.OpCaload || op == classfile.OpSaload:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kInt)
	case op == classfile.OpLaload:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kLong)
	case op == classfile.OpFaload:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kFloat)
	case op == classfile.OpDaload:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kDouble)
	case op == classfile.OpAaload:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kRef)
	case op == classfile.OpIastore || op == classfile.OpFastore || op == classfile.OpAastore ||
		op == classfile.OpBastore || op == classfile.OpCastore || op == classfile.OpSastore ||
		op == classfile.OpLastore || op == classfile.OpDastore:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIinc:
		// no stack effect
	case op == classfile.OpPop:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpPop2:
		v, err := pop()
		if err != nil {
			return nil, nil, err
		}
		if !isCat2(v) {
			if _, err := pop(); err != nil {
				return nil, nil, err
			}
		}
	case op == classfile.OpDup, op == classfile.OpDupX1, op == classfile.OpDupX2,
		op == classfile.OpDup2, op == classfile.OpDup2X1, op == classfile.OpDup2X2, op == classfile.OpSwap:
		afterKinds, dst, err := dupShuffle(op, before)
		if err != nil {
			return nil, nil, err
		}
		return afterKinds, dst, nil
	case op == classfile.OpIadd || op == classfile.OpIsub || op == classfile.OpImul ||
		op == classfile.OpIdiv || op == classfile.OpIrem || op == classfile.OpIand ||
		op == classfile.OpIor || op == classfile.OpIxor || op == classfile.OpIshl ||
		op == classfile.OpIshr || op == classfile.OpIushr:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kInt)
	case op == classfile.OpLadd || op == classfile.OpLsub || op == classfile.OpLmul ||
		op == classfile.OpLdiv || op == classfile.OpLrem || op == classfile.OpLand ||
		op == classfile.OpLor || op == classfile.OpLxor:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kLong)
	case op == classfile.OpLshl || op == classfile.OpLshr || op == classfile.OpLushr:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kLong)
	case op == classfile.OpFadd || op == classfile.OpFsub || op == classfile.OpFmul ||
		op == classfile.OpFdiv || op == classfile.OpFrem:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kFloat)
	case op == classfile.OpDadd || op == classfile.OpDsub || op == classfile.OpDmul ||
		op == classfile.OpDdiv || op == classfile.OpDrem:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kDouble)
	case op == classfile.OpIneg || op == classfile.OpFneg:
		if len(st) == 0 {
			return nil, nil, fmt.Errorf("operand stack underflow")
		}
	case op == classfile.OpLneg || op == classfile.OpDneg:
		if len(st) == 0 {
			return nil, nil, fmt.Errorf("operand stack underflow")
		}
	case op >= classfile.OpI2l && op <= classfile.OpI2s:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		switch op {
		case classfile.OpI2l:
			push(kLong)
		case classfile.OpI2f:
			push(kFloat)
		case classfile.OpI2d:
			push(kDouble)
		case classfile.OpL2i:
			push(kInt)
		case classfile.OpL2f:
			push(kFloat)
		case classfile.OpL2d:
			push(kDouble)
		case classfile.OpF2i:
			push(kInt)
		case classfile.OpF2l:
			push(kLong)
		case classfile.OpF2d:
			push(kDouble)
		case classfile.OpD2i:
			push(kInt)
		case classfile.OpD2l:
			push(kLong)
		case classfile.OpD2f:
			push(kFloat)
		case classfile.OpI2b, classfile.OpI2c, classfile.OpI2s:
			push(kInt)
		}
	case op == classfile.OpLcmp || op == classfile.OpDcmpl || op == classfile.OpDcmpg || op == classfile.OpFcmpl || op == classfile.OpFcmpg:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kInt)
	case op >= classfile.OpIfeq && op <= classfile.OpIfle:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIfAcmpeq || op == classfile.OpIfAcmpne:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIfnull || op == classfile.OpIfnonnull:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpGoto || op == classfile.OpGotoW:
	case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIreturn || op == classfile.OpFreturn || op == classfile.OpAreturn || op == classfile.OpReturn:
		if op != classfile.OpReturn {
			if _, err := pop(); err != nil {
				return nil, nil, err
			}
		}
	case op == classfile.OpLreturn || op == classfile.OpDreturn:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpGetstatic:
		k, err := fieldKind(in.Idx)
		if err != nil {
			return nil, nil, err
		}
		push(k)
	case op == classfile.OpPutstatic:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpGetfield:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		k, err := fieldKind(in.Idx)
		if err != nil {
			return nil, nil, err
		}
		push(k)
	case op == classfile.OpPutfield:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		if err := popRef(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpInvokevirtual || op == classfile.OpInvokespecial || op == classfile.OpInvokestatic || op == classfile.OpInvokeinterface:
		sig, err := methodSig(in.Idx)
		if err != nil {
			return nil, nil, err
		}
		if err := popArgs(sig); err != nil {
			return nil, nil, err
		}
		if op != classfile.OpInvokestatic {
			if err := popRef(); err != nil {
				return nil, nil, err
			}
		}
		if k := kindOfType(sig.Return); k != 0 {
			push(k)
		}
	case op == classfile.OpInvokedynamic:
		_, name, desc := cf.Pool.InvokeDynamic(in.Idx)
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return nil, nil, fmt.Errorf("invokedynamic %s: %w", name, err)
		}
		if err := popArgs(sig); err != nil {
			return nil, nil, err
		}
		if k := kindOfType(sig.Return); k != 0 {
			push(k)
		}
	case op == classfile.OpNew:
		push(kRef)
	case op == classfile.OpNewarray || op == classfile.OpAnewarray:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
		push(kRef)
	case op == classfile.OpArraylength:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kInt)
	case op == classfile.OpAthrow:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpCheckcast:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kRef)
	case op == classfile.OpInstanceof:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
		push(kInt)
	case op == classfile.OpMonitorenter || op == classfile.OpMonitorexit:
		if err := popRef(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpMultianewarray:
		for i := 0; i < int(in.U16); i++ {
			if _, err := pop(); err != nil {
				return nil, nil, err
			}
		}
		push(kRef)
	default:
		return nil, nil, fmt.Errorf("unsupported opcode 0x%02x", op)
	}
	return st, nil, nil
}

// dupShuffle returns the resulting stack kinds and, for each destination slot,
// the source slot it must be copied from.
func dupShuffle(op byte, before []byte) ([]byte, []int, error) {
	offs := slotOffsets(before)
	// values as lists of source slots, bottom first
	vals := make([][]int, len(before))
	for i, k := range before {
		slots := make([]int, 0, kindWidth(k))
		for j := 0; j < kindWidth(k); j++ {
			slots = append(slots, offs[i]+j)
		}
		vals[i] = slots
	}
	kinds := make([][]byte, len(before))
	for i, k := range before {
		n := kindWidth(k)
		kk := make([]byte, n)
		for j := 0; j < n; j++ {
			kk[j] = k
		}
		kinds[i] = kk
	}
	if len(vals) == 0 {
		return nil, nil, fmt.Errorf("operand stack underflow")
	}
	top := vals[len(vals)-1]
	topKind := before[len(before)-1]
	switch op {
	case classfile.OpDup:
		if isCat2(topKind) {
			return nil, nil, fmt.Errorf("dup on category 2 value")
		}
		vals = append(vals, clone(top))
		kinds = append(kinds, cloneB(kinds[len(kinds)-1]))
	case classfile.OpDupX1:
		if len(vals) < 2 || isCat2(topKind) || isCat2(before[len(before)-2]) {
			return nil, nil, fmt.Errorf("bad dup_x1")
		}
		a, b := vals[len(vals)-1], vals[len(vals)-2]
		ka, kb := kinds[len(kinds)-1], kinds[len(kinds)-2]
		vals = append(vals[:len(vals)-2], a, b, clone(a))
		kinds = append(kinds[:len(kinds)-2], ka, kb, cloneB(ka))
	case classfile.OpDupX2:
		if len(vals) < 2 {
			return nil, nil, fmt.Errorf("bad dup_x2")
		}
		if isCat2(topKind) {
			return nil, nil, fmt.Errorf("dup_x2 on category 2 value")
		}
		a := vals[len(vals)-1]
		ka := kinds[len(kinds)-1]
		if isCat2(before[len(before)-2]) {
			b := vals[len(vals)-2]
			kb := kinds[len(kinds)-2]
			vals = append(vals[:len(vals)-2], a, b, clone(a))
			kinds = append(kinds[:len(kinds)-2], ka, kb, cloneB(ka))
		} else {
			if len(vals) < 3 {
				return nil, nil, fmt.Errorf("bad dup_x2")
			}
			b, c := vals[len(vals)-2], vals[len(vals)-3]
			kb, kc := kinds[len(kinds)-2], kinds[len(kinds)-3]
			vals = append(vals[:len(vals)-3], a, c, b, clone(a))
			kinds = append(kinds[:len(kinds)-3], ka, kc, kb, cloneB(ka))
		}
	case classfile.OpDup2:
		if isCat2(topKind) {
			vals = append(vals, clone(top))
			kinds = append(kinds, cloneB(kinds[len(kinds)-1]))
		} else {
			if len(vals) < 2 {
				return nil, nil, fmt.Errorf("bad dup2")
			}
			a, b := vals[len(vals)-1], vals[len(vals)-2]
			ka, kb := kinds[len(kinds)-1], kinds[len(kinds)-2]
			vals = append(vals, clone(b), clone(a))
			kinds = append(kinds, cloneB(kb), cloneB(ka))
		}
	case classfile.OpDup2X1:
		if len(vals) < 2 {
			return nil, nil, fmt.Errorf("bad dup2_x1")
		}
		a := vals[len(vals)-1]
		ka := kinds[len(kinds)-1]
		if isCat2(topKind) {
			if isCat2(before[len(before)-2]) {
				return nil, nil, fmt.Errorf("bad dup2_x1")
			}
			b := vals[len(vals)-2]
			kb := kinds[len(kinds)-2]
			vals = append(vals[:len(vals)-2], a, b, clone(a))
			kinds = append(kinds[:len(kinds)-2], ka, kb, cloneB(ka))
		} else {
			if len(vals) < 3 || isCat2(before[len(before)-2]) {
				return nil, nil, fmt.Errorf("bad dup2_x1")
			}
			b, c := vals[len(vals)-2], vals[len(vals)-3]
			kb, kc := kinds[len(kinds)-2], kinds[len(kinds)-3]
			vals = append(vals[:len(vals)-3], b, a, c, clone(b), clone(a))
			kinds = append(kinds[:len(kinds)-3], kb, ka, kc, cloneB(kb), cloneB(ka))
		}
	case classfile.OpDup2X2:
		if len(vals) < 2 {
			return nil, nil, fmt.Errorf("bad dup2_x2")
		}
		a := vals[len(vals)-1]
		ka := kinds[len(kinds)-1]
		if isCat2(topKind) {
			b := vals[len(vals)-2]
			kb := kinds[len(kinds)-2]
			if isCat2(before[len(before)-2]) {
				vals = append(vals[:len(vals)-2], a, b, clone(a))
				kinds = append(kinds[:len(kinds)-2], ka, kb, cloneB(ka))
			} else {
				if len(vals) < 3 {
					return nil, nil, fmt.Errorf("bad dup2_x2")
				}
				c := vals[len(vals)-3]
				kc := kinds[len(kinds)-3]
				vals = append(vals[:len(vals)-3], a, c, b, clone(a))
				kinds = append(kinds[:len(kinds)-3], ka, kc, kb, cloneB(ka))
			}
		} else {
			if len(vals) < 3 {
				return nil, nil, fmt.Errorf("bad dup2_x2")
			}
			b := vals[len(vals)-2]
			c := vals[len(vals)-3]
			kb, kc := kinds[len(kinds)-2], kinds[len(kinds)-3]
			if isCat2(before[len(before)-2]) {
				// form 3: v3, v2(cat2), v1(cat1) -> v2, v1, v3, v2, v1
				vals = append(vals[:len(vals)-3], b, a, c, clone(b), clone(a))
				kinds = append(kinds[:len(kinds)-3], kb, ka, kc, cloneB(kb), cloneB(ka))
				break
			}
			if isCat2(before[len(before)-3]) {
				vals = append(vals[:len(vals)-3], b, a, c, clone(b), clone(a))
				kinds = append(kinds[:len(kinds)-3], kb, ka, kc, cloneB(kb), cloneB(ka))
			} else {
				if len(vals) < 4 {
					return nil, nil, fmt.Errorf("bad dup2_x2")
				}
				d := vals[len(vals)-4]
				kd := kinds[len(kinds)-4]
				vals = append(vals[:len(vals)-4], b, a, d, c, clone(b), clone(a))
				kinds = append(kinds[:len(kinds)-4], kb, ka, kd, kc, cloneB(kb), cloneB(ka))
			}
		}
	case classfile.OpSwap:
		if len(vals) < 2 || isCat2(topKind) || isCat2(before[len(before)-2]) {
			return nil, nil, fmt.Errorf("bad swap")
		}
		a, b := vals[len(vals)-1], vals[len(vals)-2]
		ka, kb := kinds[len(kinds)-1], kinds[len(kinds)-2]
		vals = append(vals[:len(vals)-2], a, b)
		kinds = append(kinds[:len(kinds)-2], ka, kb)
	default:
		return nil, nil, fmt.Errorf("not a stack shuffle opcode")
	}
	var afterKinds []byte
	var src []int
	for i := range vals {
		afterKinds = append(afterKinds, kinds[i][0])
		src = append(src, vals[i]...)
	}
	// Slots in `src` are indices into the *original* slot layout.
	_ = slotDepth(afterKinds)
	return afterKinds, src, nil
}

func clone(v []int) []int    { return append([]int(nil), v...) }
func cloneB(v []byte) []byte { return append([]byte(nil), v...) }
