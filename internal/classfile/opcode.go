package classfile

import (
	"encoding/binary"
	"fmt"
)

// Opcodes used by the compiler.
const (
	OpNop             = 0x00
	OpAconstNull      = 0x01
	OpIconstM1        = 0x02
	OpIconst0         = 0x03
	OpIconst5         = 0x08
	OpLconst0         = 0x09
	OpLconst1         = 0x0a
	OpFconst0         = 0x0b
	OpFconst1         = 0x0c
	OpFconst2         = 0x0d
	OpDconst0         = 0x0e
	OpDconst1         = 0x0f
	OpBipush          = 0x10
	OpSipush          = 0x11
	OpLdc             = 0x12
	OpLdcW            = 0x13
	OpLdc2W           = 0x14
	OpIload           = 0x15
	OpLload           = 0x16
	OpFload           = 0x17
	OpDload           = 0x18
	OpAload           = 0x19
	OpIload0          = 0x1a
	OpIload3          = 0x1d
	OpLload0          = 0x1e
	OpLload3          = 0x21
	OpFload0          = 0x22
	OpFload3          = 0x25
	OpDload0          = 0x26
	OpDload3          = 0x29
	OpAload0          = 0x2a
	OpAload3          = 0x2d
	OpIaload          = 0x2e
	OpLaload          = 0x2f
	OpFaload          = 0x30
	OpDaload          = 0x31
	OpAaload          = 0x32
	OpBaload          = 0x33
	OpCaload          = 0x34
	OpSaload          = 0x35
	OpIstore          = 0x36
	OpLstore          = 0x37
	OpFstore          = 0x38
	OpDstore          = 0x39
	OpAstore          = 0x3a
	OpIstore0         = 0x3b
	OpIstore3         = 0x3e
	OpLstore0         = 0x3f
	OpLstore3         = 0x42
	OpFstore0         = 0x43
	OpFstore3         = 0x46
	OpDstore0         = 0x47
	OpDstore3         = 0x4a
	OpAstore0         = 0x4b
	OpAstore3         = 0x4e
	OpIastore         = 0x4f
	OpLastore         = 0x50
	OpFastore         = 0x51
	OpDastore         = 0x52
	OpAastore         = 0x53
	OpBastore         = 0x54
	OpCastore         = 0x55
	OpSastore         = 0x56
	OpPop             = 0x57
	OpPop2            = 0x58
	OpDup             = 0x59
	OpDupX1           = 0x5a
	OpDupX2           = 0x5b
	OpDup2            = 0x5c
	OpDup2X1          = 0x5d
	OpDup2X2          = 0x5e
	OpSwap            = 0x5f
	OpIadd            = 0x60
	OpLadd            = 0x61
	OpFadd            = 0x62
	OpDadd            = 0x63
	OpIsub            = 0x64
	OpLsub            = 0x65
	OpFsub            = 0x66
	OpDsub            = 0x67
	OpImul            = 0x68
	OpLmul            = 0x69
	OpFmul            = 0x6a
	OpDmul            = 0x6b
	OpIdiv            = 0x6c
	OpLdiv            = 0x6d
	OpFdiv            = 0x6e
	OpDdiv            = 0x6f
	OpIrem            = 0x70
	OpLrem            = 0x71
	OpFrem            = 0x72
	OpDrem            = 0x73
	OpIneg            = 0x74
	OpLneg            = 0x75
	OpFneg            = 0x76
	OpDneg            = 0x77
	OpIshl            = 0x78
	OpLshl            = 0x79
	OpIshr            = 0x7a
	OpLshr            = 0x7b
	OpIushr           = 0x7c
	OpLushr           = 0x7d
	OpIand            = 0x7e
	OpLand            = 0x7f
	OpIor             = 0x80
	OpLor             = 0x81
	OpIxor            = 0x82
	OpLxor            = 0x83
	OpIinc            = 0x84
	OpI2l             = 0x85
	OpI2f             = 0x86
	OpI2d             = 0x87
	OpL2i             = 0x88
	OpL2f             = 0x89
	OpL2d             = 0x8a
	OpF2i             = 0x8b
	OpF2l             = 0x8c
	OpF2d             = 0x8d
	OpD2i             = 0x8e
	OpD2l             = 0x8f
	OpD2f             = 0x90
	OpI2b             = 0x91
	OpI2c             = 0x92
	OpI2s             = 0x93
	OpLcmp            = 0x94
	OpFcmpl           = 0x95
	OpFcmpg           = 0x96
	OpDcmpl           = 0x97
	OpDcmpg           = 0x98
	OpIfeq            = 0x99
	OpIfne            = 0x9a
	OpIflt            = 0x9b
	OpIfge            = 0x9c
	OpIfgt            = 0x9d
	OpIfle            = 0x9e
	OpIfIcmpeq        = 0x9f
	OpIfIcmpne        = 0xa0
	OpIfIcmplt        = 0xa1
	OpIfIcmpge        = 0xa2
	OpIfIcmpgt        = 0xa3
	OpIfIcmple        = 0xa4
	OpIfAcmpeq        = 0xa5
	OpIfAcmpne        = 0xa6
	OpGoto            = 0xa7
	OpJsr             = 0xa8
	OpRet             = 0xa9
	OpTableswitch     = 0xaa
	OpLookupswitch    = 0xab
	OpIreturn         = 0xac
	OpLreturn         = 0xad
	OpFreturn         = 0xae
	OpDreturn         = 0xaf
	OpAreturn         = 0xb0
	OpReturn          = 0xb1
	OpGetstatic       = 0xb2
	OpPutstatic       = 0xb3
	OpGetfield        = 0xb4
	OpPutfield        = 0xb5
	OpInvokevirtual   = 0xb6
	OpInvokespecial   = 0xb7
	OpInvokestatic    = 0xb8
	OpInvokeinterface = 0xb9
	OpInvokedynamic   = 0xba
	OpNew             = 0xbb
	OpNewarray        = 0xbc
	OpAnewarray       = 0xbd
	OpArraylength     = 0xbe
	OpAthrow          = 0xbf
	OpCheckcast       = 0xc0
	OpInstanceof      = 0xc1
	OpMonitorenter    = 0xc2
	OpMonitorexit     = 0xc3
	OpWide            = 0xc4
	OpMultianewarray  = 0xc5
	OpIfnull          = 0xc6
	OpIfnonnull       = 0xc7
	OpGotoW           = 0xc8
	OpJsrW            = 0xc9
)

// Instr is one decoded bytecode instruction.
type Instr struct {
	PC   int
	Op   byte
	Len  int
	I8   int8
	I16  int16
	U16  uint16
	I32  int32
	Off  int     // absolute branch target
	Idx  uint16  // constant pool index
	Idx2 uint16  // second index (iinc, multianewarray dims)
	Low  int32   // tableswitch
	High int32   // tableswitch
	Def  int     // switch default target
	Jmp  []int   // switch case targets
	Key  []int32 // lookupswitch keys
	Wide bool
	// WideOp is the wrapped opcode for `wide` instructions.
	WideOp byte
}

func (in *Instr) IsBranch() bool {
	switch in.Op {
	case OpGoto, OpGotoW, OpIfeq, OpIfne, OpIflt, OpIfge, OpIfgt, OpIfle,
		OpIfIcmpeq, OpIfIcmpne, OpIfIcmplt, OpIfIcmpge, OpIfIcmpgt, OpIfIcmple,
		OpIfAcmpeq, OpIfAcmpne, OpIfnull, OpIfnonnull:
		return true
	}
	return false
}

func (in *Instr) IsReturn() bool {
	if in.Wide {
		return in.WideOp == OpRet
	}
	switch in.Op {
	case OpIreturn, OpLreturn, OpFreturn, OpDreturn, OpAreturn, OpReturn, OpAthrow, OpRet:
		return true
	}
	return false
}

// Decode decodes all instructions in a Code attribute.
func Decode(code []byte) ([]Instr, error) {
	var out []Instr
	for pc := 0; pc < len(code); {
		in, err := decodeAt(code, pc)
		if err != nil {
			return nil, err
		}
		out = append(out, in)
		pc += in.Len
	}
	return out, nil
}

func decodeAt(code []byte, pc int) (Instr, error) {
	in := Instr{PC: pc, Op: code[pc]}
	at := func(off int) (byte, error) {
		if pc+off >= len(code) {
			return 0, fmt.Errorf("truncated instruction at %d", pc)
		}
		return code[pc+off], nil
	}
	u16 := func(off int) (uint16, error) {
		if pc+off+2 > len(code) {
			return 0, fmt.Errorf("truncated instruction at %d", pc)
		}
		return binary.BigEndian.Uint16(code[pc+off:]), nil
	}
	s16 := func(off int) (int16, error) {
		v, err := u16(off)
		return int16(v), err
	}
	u32 := func(off int) (uint32, error) {
		if pc+off+4 > len(code) {
			return 0, fmt.Errorf("truncated instruction at %d", pc)
		}
		return binary.BigEndian.Uint32(code[pc+off:]), nil
	}

	switch {
	case in.Op == OpBipush:
		b, err := at(1)
		if err != nil {
			return in, err
		}
		in.I8 = int8(b)
		in.Len = 2
	case in.Op == OpSipush:
		v, err := s16(1)
		if err != nil {
			return in, err
		}
		in.I16 = v
		in.Len = 3
	case in.Op == OpLdc:
		b, err := at(1)
		if err != nil {
			return in, err
		}
		in.Idx = uint16(b)
		in.Len = 2
	case in.Op == OpLdcW || in.Op == OpLdc2W:
		v, err := u16(1)
		if err != nil {
			return in, err
		}
		in.Idx = v
		in.Len = 3
	case in.Op >= OpIload && in.Op <= OpAload, in.Op >= OpIstore && in.Op <= OpAstore, in.Op == OpRet:
		b, err := at(1)
		if err != nil {
			return in, err
		}
		in.U16 = uint16(b)
		in.Len = 2
	case in.Op == OpIinc:
		b, err := at(1)
		if err != nil {
			return in, err
		}
		c, err := at(2)
		if err != nil {
			return in, err
		}
		in.U16 = uint16(b)
		in.I8 = int8(c)
		in.I16 = int16(int8(c))
		in.Len = 3
	case in.Op >= OpIfeq && in.Op <= OpIfAcmpne, in.Op == OpGoto, in.Op == OpJsr,
		in.Op == OpIfnull, in.Op == OpIfnonnull:
		v, err := s16(1)
		if err != nil {
			return in, err
		}
		in.Off = pc + int(v)
		in.Len = 3
	case in.Op == OpGotoW || in.Op == OpJsrW:
		v, err := u32(1)
		if err != nil {
			return in, err
		}
		in.Off = pc + int(int32(v))
		in.Len = 5
	case in.Op == OpTableswitch:
		p := pc + 1
		for p%4 != 0 {
			p++
		}
		get := func(o int) (int32, error) {
			if p+o+4 > len(code) {
				return 0, fmt.Errorf("truncated tableswitch at %d", pc)
			}
			return int32(binary.BigEndian.Uint32(code[p+o:])), nil
		}
		def, err := get(0)
		if err != nil {
			return in, err
		}
		low, err := get(4)
		if err != nil {
			return in, err
		}
		high, err := get(8)
		if err != nil {
			return in, err
		}
		n := int(high-low) + 1
		if n < 0 || n > 1<<20 {
			return in, fmt.Errorf("bad tableswitch at %d", pc)
		}
		in.Def = pc + int(def)
		in.Low, in.High = low, high
		for i := 0; i < n; i++ {
			off, err := get(12 + 4*i)
			if err != nil {
				return in, err
			}
			in.Jmp = append(in.Jmp, pc+int(off))
		}
		in.Len = p + 12 + 4*n - pc
	case in.Op == OpLookupswitch:
		p := pc + 1
		for p%4 != 0 {
			p++
		}
		get := func(o int) (int32, error) {
			if p+o+4 > len(code) {
				return 0, fmt.Errorf("truncated lookupswitch at %d", pc)
			}
			return int32(binary.BigEndian.Uint32(code[p+o:])), nil
		}
		def, err := get(0)
		if err != nil {
			return in, err
		}
		npairs, err := get(4)
		if err != nil {
			return in, err
		}
		in.Def = pc + int(def)
		if npairs < 0 || npairs > 1<<20 {
			return in, fmt.Errorf("bad lookupswitch at %d", pc)
		}
		for i := 0; i < int(npairs); i++ {
			k, err := get(8 + 8*i)
			if err != nil {
				return in, err
			}
			off, err := get(12 + 8*i)
			if err != nil {
				return in, err
			}
			in.Key = append(in.Key, k)
			in.Jmp = append(in.Jmp, pc+int(off))
		}
		in.Len = p + 8 + 8*int(npairs) - pc
	case in.Op == OpGetstatic || in.Op == OpPutstatic || in.Op == OpGetfield || in.Op == OpPutfield ||
		in.Op == OpInvokevirtual || in.Op == OpInvokespecial || in.Op == OpInvokestatic ||
		in.Op == OpNew || in.Op == OpAnewarray || in.Op == OpCheckcast || in.Op == OpInstanceof:
		v, err := u16(1)
		if err != nil {
			return in, err
		}
		in.Idx = v
		in.Len = 3
	case in.Op == OpInvokeinterface:
		v, err := u16(1)
		if err != nil {
			return in, err
		}
		count, err := at(3)
		if err != nil {
			return in, err
		}
		zero, err := at(4)
		if err != nil {
			return in, err
		}
		if count == 0 {
			return in, fmt.Errorf("invokeinterface count is zero at %d", pc)
		}
		if zero != 0 {
			return in, fmt.Errorf("invokeinterface reserved byte is %d at %d", zero, pc)
		}
		in.Idx = v
		in.Idx2 = uint16(count)
		in.Len = 5
	case in.Op == OpInvokedynamic:
		v, err := u16(1)
		if err != nil {
			return in, err
		}
		b3, err := at(3)
		if err != nil {
			return in, err
		}
		b4, err := at(4)
		if err != nil {
			return in, err
		}
		if b3 != 0 || b4 != 0 {
			return in, fmt.Errorf("invokedynamic reserved bytes are %d,%d at %d", b3, b4, pc)
		}
		in.Idx = v
		in.Idx2 = 0
		in.Len = 5
	case in.Op == OpMultianewarray:
		v, err := u16(1)
		if err != nil {
			return in, err
		}
		in.Idx = v
		d, err := at(3)
		if err != nil {
			return in, err
		}
		in.U16 = uint16(d)
		in.Len = 4
	case in.Op == OpNewarray:
		b, err := at(1)
		if err != nil {
			return in, err
		}
		in.U16 = uint16(b)
		in.Len = 2
	case in.Op == OpWide:
		wop, err := at(1)
		if err != nil {
			return in, err
		}
		switch wop {
		case OpIload, OpFload, OpAload, OpLload, OpDload,
			OpIstore, OpFstore, OpAstore, OpLstore, OpDstore, OpIinc, OpRet:
		default:
			return in, fmt.Errorf("wide has invalid opcode 0x%02x at %d", wop, pc)
		}
		in.Wide = true
		in.WideOp = wop
		v, err := u16(2)
		if err != nil {
			return in, err
		}
		in.U16 = v
		if wop == OpIinc {
			c, err := s16(4)
			if err != nil {
				return in, err
			}
			in.I16 = c
			in.Len = 6
		} else {
			in.Len = 4
		}
	default:
		if in.Op > OpJsrW {
			return in, fmt.Errorf("reserved opcode 0x%02x at %d", in.Op, pc)
		}
		// All remaining opcodes take no operands.
		in.Len = 1
	}
	return in, nil
}

// OpcodeName gives a readable name for diagnostics.
func OpcodeName(op byte) string {
	if n, ok := opcodeNames[op]; ok {
		return n
	}
	return fmt.Sprintf("op_0x%02x", op)
}

var opcodeNames = map[byte]string{
	OpNop: "nop", OpAconstNull: "aconst_null", OpIconstM1: "iconst_m1", OpIconst0: "iconst_0",
	OpBipush: "bipush", OpSipush: "sipush", OpLdc: "ldc", OpLdcW: "ldc_w", OpLdc2W: "ldc2_w",
	OpIload: "iload", OpLload: "lload", OpFload: "fload", OpDload: "dload", OpAload: "aload",
	OpIstore: "istore", OpLstore: "lstore", OpFstore: "fstore", OpDstore: "dstore", OpAstore: "astore",
	OpIaload: "iaload", OpLaload: "laload", OpFaload: "faload", OpDaload: "daload",
	OpAaload: "aaload", OpBaload: "baload", OpCaload: "caload", OpSaload: "saload",
	OpIastore: "iastore", OpLastore: "lastore", OpFastore: "fastore", OpDastore: "dastore",
	OpAastore: "aastore", OpBastore: "bastore", OpCastore: "castore", OpSastore: "sastore",
	OpPop: "pop", OpPop2: "pop2", OpDup: "dup", OpDupX1: "dup_x1", OpDupX2: "dup_x2",
	OpDup2: "dup2", OpDup2X1: "dup2_x1", OpDup2X2: "dup2_x2", OpSwap: "swap",
	OpIadd: "iadd", OpLadd: "ladd", OpFadd: "fadd", OpDadd: "dadd",
	OpIsub: "isub", OpLsub: "lsub", OpFsub: "fsub", OpDsub: "dsub",
	OpImul: "imul", OpLmul: "lmul", OpFmul: "fmul", OpDmul: "dmul",
	OpIdiv: "idiv", OpLdiv: "ldiv", OpFdiv: "fdiv", OpDdiv: "ddiv",
	OpIrem: "irem", OpLrem: "lrem", OpFrem: "frem", OpDrem: "drem",
	OpIneg: "ineg", OpLneg: "lneg", OpFneg: "fneg", OpDneg: "dneg",
	OpIshl: "ishl", OpLshl: "lshl", OpIshr: "ishr", OpLshr: "lshr",
	OpIushr: "iushr", OpLushr: "lushr", OpIand: "iand", OpLand: "land",
	OpIor: "ior", OpLor: "lor", OpIxor: "ixor", OpLxor: "lxor",
	OpIinc: "iinc", OpI2l: "i2l", OpI2f: "i2f", OpI2d: "i2d",
	OpL2i: "l2i", OpL2f: "l2f", OpL2d: "l2d", OpF2i: "f2i", OpF2l: "f2l", OpF2d: "f2d",
	OpD2i: "d2i", OpD2l: "d2l", OpD2f: "d2f", OpI2b: "i2b", OpI2c: "i2c", OpI2s: "i2s",
	OpLcmp: "lcmp", OpFcmpl: "fcmpl", OpFcmpg: "fcmpg", OpDcmpl: "dcmpl", OpDcmpg: "dcmpg",
	OpIfeq: "ifeq", OpIfne: "ifne", OpIflt: "iflt", OpIfge: "ifge", OpIfgt: "ifgt", OpIfle: "ifle",
	OpIfIcmpeq: "if_icmpeq", OpIfIcmpne: "if_icmpne", OpIfIcmplt: "if_icmplt",
	OpIfIcmpge: "if_icmpge", OpIfIcmpgt: "if_icmpgt", OpIfIcmple: "if_icmple",
	OpIfAcmpeq: "if_acmpeq", OpIfAcmpne: "if_acmpne", OpGoto: "goto", OpTableswitch: "tableswitch",
	OpLookupswitch: "lookupswitch", OpIreturn: "ireturn", OpLreturn: "lreturn", OpFreturn: "freturn",
	OpDreturn: "dreturn", OpAreturn: "areturn", OpReturn: "return", OpGetstatic: "getstatic",
	OpPutstatic: "putstatic", OpGetfield: "getfield", OpPutfield: "putfield",
	OpInvokevirtual: "invokevirtual", OpInvokespecial: "invokespecial", OpInvokestatic: "invokestatic",
	OpInvokeinterface: "invokeinterface", OpInvokedynamic: "invokedynamic", OpNew: "new",
	OpNewarray: "newarray", OpAnewarray: "anewarray", OpArraylength: "arraylength", OpAthrow: "athrow",
	OpCheckcast: "checkcast", OpInstanceof: "instanceof", OpMultianewarray: "multianewarray",
	OpJsr: "jsr", OpRet: "ret", OpIfnull: "ifnull", OpIfnonnull: "ifnonnull",
	OpGotoW: "goto_w", OpJsrW: "jsr_w", OpWide: "wide",
}
