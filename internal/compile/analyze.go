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
	Before    map[int][]byte
	After     map[int][]byte
	BeforeSrc map[int][]string // source labels for NPE messages, aligned with Before
	Shuf      map[int][]int    // dup family: destination slot -> source slot
	Pops      map[int]int
	Pushes    map[int]int
	Instrs    []classfile.Instr
	Index     map[int]classfile.Instr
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

// Analyze verifies the method and computes operand stack shapes before and
// after every reachable (or stack-map covered) instruction.
func Analyze(cf *classfile.Class, m *classfile.Method) (*Analysis, error) {
	return analyze(cf, m, nil)
}

// subroutineReturnPCs lists the continuation offsets of every jsr/jsr_w in a
// method, used by legacy subroutine control flow and lowering.
func subroutineReturnPCs(ins []classfile.Instr) []int {
	var out []int
	seen := map[int]bool{}
	for _, in := range ins {
		if in.Op == classfile.OpJsr || in.Op == classfile.OpJsrW {
			pc := in.PC + in.Len
			if !seen[pc] {
				seen[pc] = true
				out = append(out, pc)
			}
		}
	}
	return out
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
