package compile

import "github.com/h4kbas/jc/internal/classfile"

// legacyReturnTargets maps each ret instruction PC to the PCs that can follow
// a jsr/jsr_w calling the subroutine containing that ret. Old class files
// (compiled for Java 5 and earlier) use jsr/ret for finally blocks; we resolve
// them statically because the return address on the stack is always one of
// the instruction offsets directly following a jsr.
func legacyReturnTargets(ins []classfile.Instr) map[int][]int {
	byPC := make(map[int]classfile.Instr, len(ins))
	for _, in := range ins {
		byPC[in.PC] = in
	}
	type site struct{ target, retPC int }
	var sites []site
	for _, in := range ins {
		if in.Op == classfile.OpJsr || in.Op == classfile.OpJsrW {
			sites = append(sites, site{target: in.Off, retPC: in.PC + in.Len})
		}
	}
	retTargets := map[int][]int{}
	for _, s := range sites {
		seenPC := map[int]bool{}
		seenRet := map[int]bool{}
		queue := []int{s.target}
		for len(queue) > 0 {
			pc := queue[0]
			queue = queue[1:]
			if seenPC[pc] {
				continue
			}
			seenPC[pc] = true
			in, ok := byPC[pc]
			if !ok {
				continue
			}
			var succ []int
			switch {
			case in.Op == classfile.OpJsr || in.Op == classfile.OpJsrW:
				succ = append(succ, in.Off, in.PC+in.Len)
			case in.IsBranch():
				succ = append(succ, in.Off)
				if in.Op != classfile.OpGoto && in.Op != classfile.OpGotoW {
					succ = append(succ, in.PC+in.Len)
				}
			case in.Op == classfile.OpTableswitch || in.Op == classfile.OpLookupswitch:
				succ = append(succ, in.Def)
				succ = append(succ, in.Jmp...)
			case in.Op == classfile.OpRet:
				if !seenRet[pc] {
					seenRet[pc] = true
					retTargets[pc] = append(retTargets[pc], s.retPC)
				}
			case in.Op == classfile.OpGoto || in.Op == classfile.OpGotoW:
				succ = append(succ, in.Off)
			case in.Op == classfile.OpIreturn || in.Op == classfile.OpLreturn ||
				in.Op == classfile.OpFreturn || in.Op == classfile.OpDreturn ||
				in.Op == classfile.OpAreturn || in.Op == classfile.OpReturn ||
				in.Op == classfile.OpAthrow:
				// No successor.
			default:
				if _, ok := byPC[in.PC+in.Len]; ok {
					succ = append(succ, in.PC+in.Len)
				}
			}
			queue = append(queue, succ...)
		}
	}
	return retTargets
}
