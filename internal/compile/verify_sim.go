package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
)

func (v *verifier) simulate(in classfile.Instr, before *vFrame) (*vFrame, []int, error) {
	op := in.Op
	if in.Wide {
		switch in.WideOp {
		case classfile.OpIload, classfile.OpFload, classfile.OpAload,
			classfile.OpLload, classfile.OpDload,
			classfile.OpIstore, classfile.OpFstore, classfile.OpAstore,
			classfile.OpLstore, classfile.OpDstore, classfile.OpIinc, classfile.OpRet:
		default:
			return nil, nil, fmt.Errorf("bad wide opcode 0x%02x", in.WideOp)
		}
		op = in.WideOp
	}
	locals := append([]vType(nil), before.locals...)
	st := append([]vType(nil), before.stack...)
	var shuf []int

	pop := func() (vType, error) {
		if len(st) == 0 {
			return vType{}, fmt.Errorf("operand stack underflow")
		}
		t := st[len(st)-1]
		st = st[:len(st)-1]
		return t, nil
	}
	push := func(t vType) { st = append(st, t) }
	popWant := func(want vType, what string) (vType, error) {
		t, err := pop()
		if err != nil {
			return t, err
		}
		if !v.assignable(t, want) {
			return t, fmt.Errorf("%s expects %s, got %s", what, want, t)
		}
		return t, nil
	}
	popInt := func(what string) error { _, err := popWant(vType{kind: vInt}, what); return err }
	popLong := func(what string) error { _, err := popWant(vType{kind: vLong}, what); return err }
	popFloat := func(what string) error { _, err := popWant(vType{kind: vFloat}, what); return err }
	popDouble := func(what string) error { _, err := popWant(vType{kind: vDouble}, what); return err }
	popRefLike := func(what string) (vType, error) {
		t, err := pop()
		if err != nil {
			return t, err
		}
		switch t.kind {
		case vNull, vRef, vUninitThis, vUninit:
			return t, nil
		}
		return t, fmt.Errorf("%s expects reference, got %s", what, t)
	}
	popRefStore := func(what string) (vType, error) {
		t, err := pop()
		if err != nil {
			return t, err
		}
		switch t.kind {
		case vNull, vRef, vUninitThis, vUninit, vReturn:
			return t, nil
		}
		return t, fmt.Errorf("%s expects reference, got %s", what, t)
	}
	popRefInit := func(what string) (vType, error) {
		t, err := popRefLike(what)
		if err != nil {
			return t, err
		}
		if t.kind == vUninit || t.kind == vUninitThis {
			return t, fmt.Errorf("%s uses uninitialized reference %s", what, t)
		}
		return t, nil
	}

	load := func(kind vKind, idx int, what string) error {
		if idx < 0 || idx >= v.maxLocals {
			return fmt.Errorf("%s local index %d outside max_locals %d", what, idx, v.maxLocals)
		}
		if kind == vLong || kind == vDouble {
			if idx+1 >= v.maxLocals {
				return fmt.Errorf("%s local %d+1 outside max_locals %d", what, idx, v.maxLocals)
			}
		}
		got := locals[idx]
		if got.kind != kind {
			return fmt.Errorf("%s expects local %d of type %s, got %s", what, idx, vType{kind: kind}, got)
		}
		push(got)
		return nil
	}
	setLocal1 := func(idx int, t vType) {
		if idx > 0 && locals[idx-1].isCat2() {
			locals[idx-1] = vType{kind: vTop}
		}
		locals[idx] = t
	}
	setLocal2 := func(idx int, t vType) {
		if idx > 0 && locals[idx-1].isCat2() {
			locals[idx-1] = vType{kind: vTop}
		}
		if idx+2 < len(locals) && locals[idx+1].isCat2() {
			locals[idx+2] = vType{kind: vTop}
		}
		locals[idx] = t
		locals[idx+1] = vType{kind: vTop}
	}
	store := func(kind vKind, idx int, what string) error {
		if idx < 0 || idx >= v.maxLocals {
			return fmt.Errorf("%s local index %d outside max_locals %d", what, idx, v.maxLocals)
		}
		if kind == vLong || kind == vDouble {
			if idx+1 >= v.maxLocals {
				return fmt.Errorf("%s local %d+1 outside max_locals %d", what, idx, v.maxLocals)
			}
			t, err := popWant(vType{kind: kind}, what)
			if err != nil {
				return err
			}
			setLocal2(idx, t)
			return nil
		}
		var t vType
		var err error
		if kind == vRef {
			t, err = popRefStore(what)
		} else {
			t, err = popWant(vType{kind: kind}, what)
		}
		if err != nil {
			return err
		}
		setLocal1(idx, t)
		return nil
	}
	fieldType := func(idx uint16, what string) (owner string, t vType, err error) {
		owner, name, desc := v.cf.Pool.Member(idx)
		if owner == "" || desc == "" {
			return "", vType{}, fmt.Errorf("%s: bad field reference #%d", what, idx)
		}
		ft, perr := classfile.ParseFieldType(desc)
		if perr != nil || ft.Kind == classfile.Void {
			return "", vType{}, fmt.Errorf("%s: bad field descriptor %s.%s%s", what, owner, name, desc)
		}
		t, err = typeFromDesc(ft)
		return owner, t, err
	}
	methodSig := func(idx uint16, what string) (owner, name, desc string, sig classfile.MethodSig, err error) {
		owner, name, desc = v.cf.Pool.Member(idx)
		if owner == "" || desc == "" {
			return "", "", "", sig, fmt.Errorf("%s: bad method reference #%d", what, idx)
		}
		sig, err = classfile.ParseMethodSig(desc)
		if err != nil {
			return "", "", "", sig, fmt.Errorf("%s: bad method reference %s.%s%s", what, owner, name, desc)
		}
		return owner, name, desc, sig, nil
	}
	popArgs := func(sig classfile.MethodSig, what string) error {
		for i := len(sig.Params) - 1; i >= 0; i-- {
			want, err := typeFromDesc(sig.Params[i])
			if err != nil {
				return err
			}
			if _, err := popWant(want, what+" argument"); err != nil {
				return err
			}
		}
		return nil
	}
	pushReturn := func(sig classfile.MethodSig, src string, srcRet bool) error {
		if sig.Return.Kind == classfile.Void {
			return nil
		}
		t, err := typeFromDesc(sig.Return)
		if err != nil {
			return err
		}
		if (t.kind == vRef || t.kind == vNull) && src != "" {
			t.src = src
			t.srcRet = srcRet
		}
		push(t)
		return nil
	}

	replaceUninit := func(from vType, to vType) {
		for i := range locals {
			if sameVType(locals[i], from) {
				locals[i] = to
			}
		}
		for i := range st {
			if sameVType(st[i], from) {
				st[i] = to
			}
		}
	}
	uninitClass := func(offset int) (string, bool) {
		in, ok := v.index[offset]
		if !ok || in.Op != classfile.OpNew {
			return "", false
		}
		name := v.cf.Pool.ClassName(in.Idx)
		if name == "" || strings.HasPrefix(name, "[") {
			return "", false
		}
		return name, true
	}
	primitiveArrayDesc := func(opcode byte) (string, bool) {
		switch opcode {
		case classfile.OpIaload, classfile.OpIastore:
			return "[I", true
		case classfile.OpLaload, classfile.OpLastore:
			return "[J", true
		case classfile.OpFaload, classfile.OpFastore:
			return "[F", true
		case classfile.OpDaload, classfile.OpDastore:
			return "[D", true
		case classfile.OpBaload, classfile.OpBastore:
			return "", true // [B or [Z
		case classfile.OpCaload, classfile.OpCastore:
			return "[C", true
		case classfile.OpSaload, classfile.OpSastore:
			return "[S", true
		}
		return "", false
	}
	requireArray := func(t vType, desc string, booleanToo bool, what string) error {
		if t.kind == vNull {
			return nil
		}
		if t.kind != vRef || !strings.HasPrefix(t.name, "[") {
			return fmt.Errorf("%s arrayref expects array, got %s", what, t)
		}
		if desc == "" {
			if booleanToo && (t.name == "[B" || t.name == "[Z") {
				return nil
			}
			return fmt.Errorf("%s arrayref expects boolean[] or byte[], got %s", what, t)
		}
		if t.name != desc {
			return fmt.Errorf("%s arrayref expects %s, got %s", what, desc, t)
		}
		return nil
	}
	arrayComp := func(t vType, what string) (vType, error) {
		if t.kind == vNull {
			return vType{kind: vNull}, nil
		}
		if t.kind != vRef || !strings.HasPrefix(t.name, "[") {
			return vType{}, fmt.Errorf("%s expects reference array, got %s", what, t)
		}
		comp := t.name[1:]
		if strings.HasPrefix(comp, "[") {
			return refType(comp), nil
		}
		if strings.HasPrefix(comp, "L") && strings.HasSuffix(comp, ";") {
			return refType(comp[1 : len(comp)-1]), nil
		}
		return vType{}, fmt.Errorf("%s expects reference array, got %s", what, t)
	}

	// ---------------------------------------------------------- wide index ops
	if in.Wide {
		idx := int(in.U16)
		var err error
		switch op {
		case classfile.OpIload:
			err = load(vInt, idx, "iload")
		case classfile.OpFload:
			err = load(vFloat, idx, "fload")
		case classfile.OpAload:
			err = loadRefLocal(locals, idx, v, push)
		case classfile.OpLload:
			err = load(vLong, idx, "lload")
		case classfile.OpDload:
			err = load(vDouble, idx, "dload")
		case classfile.OpIstore:
			err = store(vInt, idx, "istore")
		case classfile.OpFstore:
			err = store(vFloat, idx, "fstore")
		case classfile.OpAstore:
			err = store(vRef, idx, "astore")
		case classfile.OpLstore:
			err = store(vLong, idx, "lstore")
		case classfile.OpDstore:
			err = store(vDouble, idx, "dstore")
		case classfile.OpIinc:
			if idx >= v.maxLocals || locals[idx].kind != vInt {
				got := vType{kind: vTop}
				if idx >= 0 && idx < len(locals) {
					got = locals[idx]
				}
				err = fmt.Errorf("iinc expects int local %d, got %s", idx, got)
			}
		case classfile.OpRet:
			if v.typeChecking {
				err = fmt.Errorf("jsr/ret instructions are not allowed with type checking (class file version %d)", v.cf.Major)
			} else if idx >= v.maxLocals || locals[idx].kind != vReturn {
				got := vType{kind: vTop}
				if idx >= 0 && idx < len(locals) {
					got = locals[idx]
				}
				err = fmt.Errorf("ret expects returnAddress local %d, got %s", idx, got)
			}
		}
		return finish(before, locals, st, shuf, err)
	}

	// ---------------------------------------------------------- constants
	switch {
	case op == classfile.OpNop:
	case op == classfile.OpAconstNull:
		push(vType{kind: vNull})
	case op >= classfile.OpIconstM1 && op <= classfile.OpIconst5:
		push(vType{kind: vInt})
	case op == classfile.OpLconst0 || op == classfile.OpLconst1:
		push(vType{kind: vLong})
	case op >= classfile.OpFconst0 && op <= classfile.OpFconst2:
		push(vType{kind: vFloat})
	case op == classfile.OpDconst0 || op == classfile.OpDconst1:
		push(vType{kind: vDouble})
	case op == classfile.OpBipush || op == classfile.OpSipush:
		push(vType{kind: vInt})
	case op == classfile.OpLdc || op == classfile.OpLdcW || op == classfile.OpLdc2W:
		tag := v.cf.Pool.Tag(in.Idx)
		var t vType
		switch tag {
		case classfile.TagInteger:
			t = vType{kind: vInt}
		case classfile.TagFloat:
			t = vType{kind: vFloat}
		case classfile.TagLong:
			t = vType{kind: vLong}
		case classfile.TagDouble:
			t = vType{kind: vDouble}
		case classfile.TagString:
			t = refType("java/lang/String")
		case classfile.TagClass:
			t = refType("java/lang/Class")
		case classfile.TagMethodType:
			t = refType("java/lang/invoke/MethodType")
		case classfile.TagMethodHandle:
			t = refType("java/lang/invoke/MethodHandle")
		case classfile.TagDynamic:
			_, name, desc := v.cf.Pool.Dynamic(in.Idx)
			ft, err := classfile.ParseFieldType(desc)
			if err != nil || ft.Kind == classfile.Void {
				return nil, nil, fmt.Errorf("bad dynamic constant %s:%s", name, desc)
			}
			t, err = typeFromDesc(ft)
			if err != nil {
				return nil, nil, err
			}
		default:
			return nil, nil, fmt.Errorf("unsupported ldc constant tag %d", tag)
		}
		if op == classfile.OpLdc2W && !t.isCat2() {
			return nil, nil, fmt.Errorf("ldc2_w requires category 2 constant, got %s", t)
		}
		if op != classfile.OpLdc2W && t.isCat2() {
			return nil, nil, fmt.Errorf("%s cannot load category 2 constant %s", classfile.OpcodeName(op), t)
		}
		push(t)

	// ---------------------------------------------------------- loads
	case op >= classfile.OpIload0 && op <= classfile.OpIload3:
		if err := load(vInt, int(op-classfile.OpIload0), "iload"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIload:
		if err := load(vInt, int(in.U16), "iload"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpLload0 && op <= classfile.OpLload3:
		if err := load(vLong, int(op-classfile.OpLload0), "lload"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpLload:
		if err := load(vLong, int(in.U16), "lload"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpFload0 && op <= classfile.OpFload3:
		if err := load(vFloat, int(op-classfile.OpFload0), "fload"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpFload:
		if err := load(vFloat, int(in.U16), "fload"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpDload0 && op <= classfile.OpDload3:
		if err := load(vDouble, int(op-classfile.OpDload0), "dload"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpDload:
		if err := load(vDouble, int(in.U16), "dload"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpAload0 && op <= classfile.OpAload3:
		if err := loadRefLocal(locals, int(op-classfile.OpAload0), v, push); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpAload:
		if err := loadRefLocal(locals, int(in.U16), v, push); err != nil {
			return nil, nil, err
		}

	// ---------------------------------------------------------- stores
	case op >= classfile.OpIstore0 && op <= classfile.OpIstore3:
		if err := store(vInt, int(op-classfile.OpIstore0), "istore"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIstore:
		if err := store(vInt, int(in.U16), "istore"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpLstore0 && op <= classfile.OpLstore3:
		if err := store(vLong, int(op-classfile.OpLstore0), "lstore"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpLstore:
		if err := store(vLong, int(in.U16), "lstore"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpFstore0 && op <= classfile.OpFstore3:
		if err := store(vFloat, int(op-classfile.OpFstore0), "fstore"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpFstore:
		if err := store(vFloat, int(in.U16), "fstore"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpDstore0 && op <= classfile.OpDstore3:
		if err := store(vDouble, int(op-classfile.OpDstore0), "dstore"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpDstore:
		if err := store(vDouble, int(in.U16), "dstore"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpAstore0 && op <= classfile.OpAstore3:
		if err := store(vRef, int(op-classfile.OpAstore0), "astore"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpAstore:
		if err := store(vRef, int(in.U16), "astore"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIinc:
		idx := int(in.U16)
		if idx >= v.maxLocals || locals[idx].kind != vInt {
			got := vType{kind: vTop}
			if idx >= 0 && idx < len(locals) {
				got = locals[idx]
			}
			return nil, nil, fmt.Errorf("iinc expects int local %d, got %s", idx, got)
		}

	// ---------------------------------------------------------- arrays
	case op >= classfile.OpIaload && op <= classfile.OpSaload:
		if err := popInt("array index"); err != nil {
			return nil, nil, err
		}
		arr, err := popRefInit("array load")
		if err != nil {
			return nil, nil, err
		}
		if op == classfile.OpAaload {
			comp, err := arrayComp(arr, "aaload")
			if err != nil {
				return nil, nil, err
			}
			push(comp)
		} else {
			desc, _ := primitiveArrayDesc(op)
			if err := requireArray(arr, desc, op == classfile.OpBaload, "array load"); err != nil {
				return nil, nil, err
			}
			switch op {
			case classfile.OpIaload, classfile.OpBaload, classfile.OpCaload, classfile.OpSaload:
				push(vType{kind: vInt})
			case classfile.OpLaload:
				push(vType{kind: vLong})
			case classfile.OpFaload:
				push(vType{kind: vFloat})
			case classfile.OpDaload:
				push(vType{kind: vDouble})
			}
		}
	case op >= classfile.OpIastore && op <= classfile.OpSastore:
		var val vType
		var err error
		switch op {
		case classfile.OpIastore, classfile.OpBastore, classfile.OpCastore, classfile.OpSastore:
			val, err = popWant(vType{kind: vInt}, "array store value")
		case classfile.OpLastore:
			val, err = popWant(vType{kind: vLong}, "array store value")
		case classfile.OpFastore:
			val, err = popWant(vType{kind: vFloat}, "array store value")
		case classfile.OpDastore:
			val, err = popWant(vType{kind: vDouble}, "array store value")
		case classfile.OpAastore:
			val, err = popRefInit("aastore value")
		}
		if err != nil {
			return nil, nil, err
		}
		if err := popInt("array store index"); err != nil {
			return nil, nil, err
		}
		arr, err := popRefInit("array store")
		if err != nil {
			return nil, nil, err
		}
		if op == classfile.OpAastore {
			comp, err := arrayComp(arr, "aastore")
			if err != nil {
				return nil, nil, err
			}
			if comp.kind != vNull && !v.assignable(val, comp) {
				return nil, nil, fmt.Errorf("aastore value %s is not assignable to array component %s", val, comp)
			}
		} else {
			desc, _ := primitiveArrayDesc(op)
			if err := requireArray(arr, desc, op == classfile.OpBastore, "array store"); err != nil {
				return nil, nil, err
			}
		}

	// ---------------------------------------------------------- stack ops
	case op == classfile.OpPop:
		if _, err := pop(); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpPop2:
		t, err := pop()
		if err != nil {
			return nil, nil, err
		}
		if !t.isCat2() {
			if _, err := pop(); err != nil {
				return nil, nil, err
			}
		}
	case op == classfile.OpDup || op == classfile.OpDupX1 || op == classfile.OpDupX2 ||
		op == classfile.OpDup2 || op == classfile.OpDup2X1 || op == classfile.OpDup2X2 || op == classfile.OpSwap:
		var err error
		st, err = dupTypes(op, st)
		if err != nil {
			return nil, nil, err
		}
		_, src, err := dupShuffle(op, kindsOfStack(before.stack))
		if err != nil {
			return nil, nil, err
		}
		shuf = src

	// ---------------------------------------------------------- arithmetic
	case op == classfile.OpIadd || op == classfile.OpIsub || op == classfile.OpImul ||
		op == classfile.OpIdiv || op == classfile.OpIrem || op == classfile.OpIand ||
		op == classfile.OpIor || op == classfile.OpIxor || op == classfile.OpIshl ||
		op == classfile.OpIshr || op == classfile.OpIushr:
		if err := popInt("int arithmetic"); err != nil {
			return nil, nil, err
		}
		if err := popInt("int arithmetic"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vInt})
	case op == classfile.OpLadd || op == classfile.OpLsub || op == classfile.OpLmul ||
		op == classfile.OpLdiv || op == classfile.OpLrem || op == classfile.OpLand ||
		op == classfile.OpLor || op == classfile.OpLxor:
		if err := popLong("long arithmetic"); err != nil {
			return nil, nil, err
		}
		if err := popLong("long arithmetic"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vLong})
	case op == classfile.OpLshl || op == classfile.OpLshr || op == classfile.OpLushr:
		if err := popInt("long shift amount"); err != nil {
			return nil, nil, err
		}
		if err := popLong("long shift"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vLong})
	case op == classfile.OpFadd || op == classfile.OpFsub || op == classfile.OpFmul ||
		op == classfile.OpFdiv || op == classfile.OpFrem:
		if err := popFloat("float arithmetic"); err != nil {
			return nil, nil, err
		}
		if err := popFloat("float arithmetic"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vFloat})
	case op == classfile.OpDadd || op == classfile.OpDsub || op == classfile.OpDmul ||
		op == classfile.OpDdiv || op == classfile.OpDrem:
		if err := popDouble("double arithmetic"); err != nil {
			return nil, nil, err
		}
		if err := popDouble("double arithmetic"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vDouble})
	case op == classfile.OpIneg:
		if err := popInt("ineg"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vInt})
	case op == classfile.OpLneg:
		if err := popLong("lneg"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vLong})
	case op == classfile.OpFneg:
		if err := popFloat("fneg"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vFloat})
	case op == classfile.OpDneg:
		if err := popDouble("dneg"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vDouble})
	case op >= classfile.OpI2l && op <= classfile.OpI2s:
		var from, to vKind
		switch op {
		case classfile.OpI2l:
			from, to = vInt, vLong
		case classfile.OpI2f:
			from, to = vInt, vFloat
		case classfile.OpI2d:
			from, to = vInt, vDouble
		case classfile.OpL2i:
			from, to = vLong, vInt
		case classfile.OpL2f:
			from, to = vLong, vFloat
		case classfile.OpL2d:
			from, to = vLong, vDouble
		case classfile.OpF2i:
			from, to = vFloat, vInt
		case classfile.OpF2l:
			from, to = vFloat, vLong
		case classfile.OpF2d:
			from, to = vFloat, vDouble
		case classfile.OpD2i:
			from, to = vDouble, vInt
		case classfile.OpD2l:
			from, to = vDouble, vLong
		case classfile.OpD2f:
			from, to = vDouble, vFloat
		case classfile.OpI2b, classfile.OpI2c, classfile.OpI2s:
			from, to = vInt, vInt
		}
		if _, err := popWant(vType{kind: from}, "conversion"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: to})
	case op == classfile.OpLcmp:
		if err := popLong("lcmp"); err != nil {
			return nil, nil, err
		}
		if err := popLong("lcmp"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vInt})
	case op == classfile.OpFcmpl || op == classfile.OpFcmpg:
		if err := popFloat("float compare"); err != nil {
			return nil, nil, err
		}
		if err := popFloat("float compare"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vInt})
	case op == classfile.OpDcmpl || op == classfile.OpDcmpg:
		if err := popDouble("double compare"); err != nil {
			return nil, nil, err
		}
		if err := popDouble("double compare"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vInt})

	// ---------------------------------------------------------- branches
	case op >= classfile.OpIfeq && op <= classfile.OpIfle:
		if err := popInt("conditional branch"); err != nil {
			return nil, nil, err
		}
	case op >= classfile.OpIfIcmpeq && op <= classfile.OpIfIcmple:
		if err := popInt("int comparison"); err != nil {
			return nil, nil, err
		}
		if err := popInt("int comparison"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIfAcmpeq || op == classfile.OpIfAcmpne:
		if _, err := popRefLike("reference comparison"); err != nil {
			return nil, nil, err
		}
		if _, err := popRefLike("reference comparison"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpIfnull || op == classfile.OpIfnonnull:
		if _, err := popRefLike("null check"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpGoto || op == classfile.OpGotoW:
	case op == classfile.OpTableswitch || op == classfile.OpLookupswitch:
		if err := popInt("switch"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpJsr || op == classfile.OpJsrW:
		if v.typeChecking {
			return nil, nil, fmt.Errorf("jsr/ret instructions are not allowed with type checking (class file version %d)", v.cf.Major)
		}
		push(vType{kind: vReturn})
	case op == classfile.OpRet:
		if v.typeChecking {
			return nil, nil, fmt.Errorf("jsr/ret instructions are not allowed with type checking (class file version %d)", v.cf.Major)
		}
		idx := int(in.U16)
		if idx >= v.maxLocals || locals[idx].kind != vReturn {
			got := vType{kind: vTop}
			if idx >= 0 && idx < len(locals) {
				got = locals[idx]
			}
			return nil, nil, fmt.Errorf("ret expects returnAddress local %d, got %s", idx, got)
		}

	// ---------------------------------------------------------- returns
	case op == classfile.OpIreturn || op == classfile.OpLreturn || op == classfile.OpFreturn ||
		op == classfile.OpDreturn || op == classfile.OpAreturn || op == classfile.OpReturn:
		sig, err := v.methodSig()
		if err != nil {
			return nil, nil, err
		}
		if op == classfile.OpReturn {
			if sig.Return.Kind != classfile.Void {
				return nil, nil, fmt.Errorf("return in method returning %s", sig.Return)
			}
			break
		}
		if sig.Return.Kind == classfile.Void {
			return nil, nil, fmt.Errorf("%s in void method", classfile.OpcodeName(op))
		}
		want, err := typeFromDesc(sig.Return)
		if err != nil {
			return nil, nil, err
		}
		var actual vType
		if op == classfile.OpAreturn {
			actual, err = popRefInit("areturn")
			if err != nil {
				return nil, nil, err
			}
		} else {
			actual, err = pop()
			if err != nil {
				return nil, nil, err
			}
		}
		if !v.assignable(actual, want) {
			return nil, nil, fmt.Errorf("return type %s is not assignable to %s", actual, want)
		}
	case op == classfile.OpAthrow:
		t, err := popRefInit("athrow")
		if err != nil {
			return nil, nil, err
		}
		if t.kind == vRef && !v.throwableType(t) {
			return nil, nil, fmt.Errorf("athrow expects Throwable, got %s", t)
		}

	// ---------------------------------------------------------- fields
	case op == classfile.OpGetstatic:
		owner, t, err := fieldType(in.Idx, "getstatic")
		if err != nil {
			return nil, nil, err
		}
		if t.kind == vRef || t.kind == vNull {
			_, fname, _ := v.cf.Pool.Member(in.Idx)
			t.src = strings.ReplaceAll(owner, "/", ".") + "." + fname
		}
		push(t)
	case op == classfile.OpPutstatic:
		_, t, err := fieldType(in.Idx, "putstatic")
		if err != nil {
			return nil, nil, err
		}
		if _, err := popWant(t, "putstatic"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpGetfield:
		owner, t, err := fieldType(in.Idx, "getfield")
		if err != nil {
			return nil, nil, err
		}
		ref, err := popRefInit("getfield receiver")
		if err != nil {
			return nil, nil, err
		}
		if ref.kind == vRef && !v.assignable(ref, refType(owner)) {
			return nil, nil, fmt.Errorf("getfield receiver %s is not assignable to %s", ref, owner)
		}
		if t.kind == vRef || t.kind == vNull {
			_, fname, _ := v.cf.Pool.Member(in.Idx)
			if ref.src != "" {
				t.src = ref.src + "." + fname
			}
			t.srcRet = false
		}
		push(t)
	case op == classfile.OpPutfield:
		owner, t, err := fieldType(in.Idx, "putfield")
		if err != nil {
			return nil, nil, err
		}
		if _, err := popWant(t, "putfield value"); err != nil {
			return nil, nil, err
		}
		ref, err := popRefLike("putfield receiver")
		if err != nil {
			return nil, nil, err
		}
		if ref.kind == vUninitThis {
			if owner != v.cf.Name {
				return nil, nil, fmt.Errorf("putfield on uninitializedThis for foreign field %s", owner)
			}
		} else {
			if ref.kind == vUninit {
				return nil, nil, fmt.Errorf("putfield on uninitialized object %s", ref)
			}
			if ref.kind == vRef && !v.assignable(ref, refType(owner)) {
				return nil, nil, fmt.Errorf("putfield receiver %s is not assignable to %s", ref, owner)
			}
		}

	// ---------------------------------------------------------- invocations
	case op == classfile.OpInvokevirtual || op == classfile.OpInvokespecial ||
		op == classfile.OpInvokestatic || op == classfile.OpInvokeinterface:
		owner, name, desc, sig, err := methodSig(in.Idx, classfile.OpcodeName(op))
		if err != nil {
			return nil, nil, err
		}
		if op == classfile.OpInvokeinterface {
			expected := 1 // receiver slot
			for _, p := range sig.Params {
				expected += p.Kind.Slots()
			}
			if int(in.Idx2) != expected {
				return nil, nil, fmt.Errorf("invokeinterface count %d does not match method descriptor (expected %d argument slots including receiver)", in.Idx2, expected)
			}
		}
		if err := popArgs(sig, classfile.OpcodeName(op)); err != nil {
			return nil, nil, err
		}
		if op == classfile.OpInvokestatic {
			disp := v.methodDisplay(owner, name, desc)
			if err := pushReturn(sig, disp, true); err != nil {
				return nil, nil, err
			}
			break
		}
		recv, err := pop()
		if err != nil {
			return nil, nil, err
		}
		if op == classfile.OpInvokespecial && name == "<init>" {
			if sig.Return.Kind != classfile.Void {
				return nil, nil, fmt.Errorf("constructor %s.<init> must return void", owner)
			}
			switch recv.kind {
			case vUninitThis:
				if owner != v.cf.Name && owner != v.cf.SuperName {
					return nil, nil, fmt.Errorf("invokespecial <init> on uninitializedThis must target %s or %s, got %s",
						v.cf.Name, v.cf.SuperName, owner)
				}
				replaceUninit(recv, refType(v.cf.Name))
			case vUninit:
				cls, ok := uninitClass(recv.offset)
				if !ok || owner != cls {
					return nil, nil, fmt.Errorf("invokespecial <init> target %s does not match new %s", owner, cls)
				}
				replaceUninit(recv, refType(cls))
			default:
				return nil, nil, fmt.Errorf("invokespecial <init> expects uninitialized receiver, got %s", recv)
			}
			break
		}
		if recv.kind == vUninit || recv.kind == vUninitThis {
			return nil, nil, fmt.Errorf("%s receiver is uninitialized: %s", classfile.OpcodeName(op), recv)
		}
		if recv.kind != vNull && recv.kind != vRef {
			return nil, nil, fmt.Errorf("%s receiver expects reference, got %s", classfile.OpcodeName(op), recv)
		}
		if recv.kind == vRef && !v.assignable(recv, refType(owner)) {
			return nil, nil, fmt.Errorf("%s receiver %s is not assignable to %s", classfile.OpcodeName(op), recv, owner)
		}
		disp := javaMethodDisplay(owner, name, desc)
		if err := pushReturn(sig, disp, true); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpInvokedynamic:
		_, name, desc := v.cf.Pool.InvokeDynamic(in.Idx)
		sig, err := classfile.ParseMethodSig(desc)
		if err != nil {
			return nil, nil, fmt.Errorf("invokedynamic %s: %w", name, err)
		}
		if err := popArgs(sig, "invokedynamic"); err != nil {
			return nil, nil, err
		}
		if err := pushReturn(sig, "", false); err != nil {
			return nil, nil, err
		}

	// ---------------------------------------------------------- objects/arrays
	case op == classfile.OpNew:
		name := v.cf.Pool.ClassName(in.Idx)
		if v.cf.Pool.Tag(in.Idx) != classfile.TagClass || name == "" || strings.HasPrefix(name, "[") {
			return nil, nil, fmt.Errorf("new requires a class reference")
		}
		push(vType{kind: vUninit, offset: in.PC})
	case op == classfile.OpNewarray:
		var desc string
		switch in.U16 {
		case 4:
			desc = "[Z"
		case 5:
			desc = "[C"
		case 6:
			desc = "[F"
		case 7:
			desc = "[D"
		case 8:
			desc = "[B"
		case 9:
			desc = "[S"
		case 10:
			desc = "[I"
		case 11:
			desc = "[J"
		default:
			return nil, nil, fmt.Errorf("newarray bad atype %d", in.U16)
		}
		if err := popInt("newarray length"); err != nil {
			return nil, nil, err
		}
		push(refType(desc))
	case op == classfile.OpAnewarray:
		if v.cf.Pool.Tag(in.Idx) != classfile.TagClass {
			return nil, nil, fmt.Errorf("anewarray requires class reference")
		}
		name := v.cf.Pool.ClassName(in.Idx)
		if name == "" {
			return nil, nil, fmt.Errorf("anewarray empty class reference")
		}
		if err := popInt("anewarray length"); err != nil {
			return nil, nil, err
		}
		if strings.HasPrefix(name, "[") {
			name = "[" + name
		} else {
			name = "[L" + name + ";"
		}
		push(refType(name))
	case op == classfile.OpArraylength:
		arr, err := popRefInit("arraylength")
		if err != nil {
			return nil, nil, err
		}
		if arr.kind == vRef && !strings.HasPrefix(arr.name, "[") {
			return nil, nil, fmt.Errorf("arraylength expects array, got %s", arr)
		}
		push(vType{kind: vInt})
	case op == classfile.OpCheckcast:
		if v.cf.Pool.Tag(in.Idx) != classfile.TagClass {
			return nil, nil, fmt.Errorf("checkcast requires class reference")
		}
		name := v.cf.Pool.ClassName(in.Idx)
		if name == "" {
			return nil, nil, fmt.Errorf("checkcast empty class reference")
		}
		castRef, err := popRefInit("checkcast")
		if err != nil {
			return nil, nil, err
		}
		out := refType(name)
		out.src = castRef.src
		out.srcRet = castRef.srcRet
		push(out)
	case op == classfile.OpInstanceof:
		if v.cf.Pool.Tag(in.Idx) != classfile.TagClass {
			return nil, nil, fmt.Errorf("instanceof requires class reference")
		}
		if _, err := popRefInit("instanceof"); err != nil {
			return nil, nil, err
		}
		push(vType{kind: vInt})
	case op == classfile.OpMonitorenter || op == classfile.OpMonitorexit:
		if _, err := popRefInit("monitor"); err != nil {
			return nil, nil, err
		}
	case op == classfile.OpMultianewarray:
		if v.cf.Pool.Tag(in.Idx) != classfile.TagClass {
			return nil, nil, fmt.Errorf("multianewarray requires class reference")
		}
		name := v.cf.Pool.ClassName(in.Idx)
		dims := int(in.U16)
		if name == "" || !strings.HasPrefix(name, "[") || dims < 1 {
			return nil, nil, fmt.Errorf("multianewarray bad array class %s dims %d", name, dims)
		}
		if dims > len(name)-len(strings.TrimLeft(name, "[")) {
			return nil, nil, fmt.Errorf("multianewarray dimensions %d exceed array class %s", dims, name)
		}
		for i := 0; i < dims; i++ {
			if err := popInt("multianewarray dim"); err != nil {
				return nil, nil, err
			}
		}
		push(refType(name))
	default:
		return nil, nil, fmt.Errorf("unsupported opcode 0x%02x", op)
	}

	// Validate that no uninitialised local aliases remain. This is implicit in
	// the instruction checks above; keep the compiler happy for helper use.
	_ = loadRefLocal
	return finish(before, locals, st, shuf, nil)
}

func (v *verifier) throwableType(t vType) bool {
	if t.kind == vNull {
		return true
	}
	if t.kind != vRef {
		return false
	}
	if w, ok := v.res.(*World); ok {
		if strings.HasPrefix(t.name, "[") || t.name == "java/lang/Object" {
			return false
		}
		c := w.Classes[t.name]
		if c == nil {
			return true
		}
		for p := c; p != nil; p = p.Sup {
			if p.Name == "java/lang/Throwable" {
				return true
			}
			if p.CF == nil {
				if _, known := builtinClass(p.Name); !known {
					// Opaque JDK stub; its superclass chain is unavailable.
					return true
				}
			}
		}
		return false
	}
	if v.assignable(t, refType("java/lang/Throwable")) {
		return true
	}
	if strings.HasPrefix(t.name, "[") || t.name == "java/lang/Object" {
		return false
	}
	// With the local resolver only the current class hierarchy is known;
	// allow other non-array reference types conservatively.
	return true
}

func loadRefLocal(locals []vType, idx int, v *verifier, push func(vType)) error {
	if idx < 0 || idx >= v.maxLocals {
		return fmt.Errorf("aload local index %d outside max_locals %d", idx, v.maxLocals)
	}
	t := locals[idx]
	switch t.kind {
	case vNull, vRef, vUninitThis, vUninit:
		t.src = v.localPlace(idx)
		t.srcRet = false
		push(t)
		return nil
	}
	return fmt.Errorf("aload expects reference local %d, got %s", idx, t)
}

func (v *verifier) localPlace(idx int) string {
	if v.localPlaces == nil {
		v.localPlaces = map[int]string{}
	} else if s, ok := v.localPlaces[idx]; ok {
		return s
	}
	static := v.m.AccessFlags&classfile.AccStatic != 0
	slot := 0
	if !static {
		if idx == 0 {
			v.localPlaces[idx] = "this"
			return "this"
		}
		slot = 1
	}
	sig, err := v.methodSig()
	if err == nil {
		for i, p := range sig.Params {
			t, terr := typeFromDesc(p)
			width := 1
			if terr == nil && t.isCat2() {
				width = 2
			}
			if idx >= slot && idx < slot+width {
				out := fmt.Sprintf("<parameter%d>", i+1)
				v.localPlaces[idx] = out
				return out
			}
			slot += width
		}
	}
	out := fmt.Sprintf("<local%d>", idx)
	v.localPlaces[idx] = out
	return out
}

func finish(before *vFrame, locals []vType, st []vType, shuf []int, err error) (*vFrame, []int, error) {
	if err != nil {
		return nil, nil, err
	}
	return &vFrame{locals: locals, stack: st}, shuf, nil
}

func dupTypes(op byte, st []vType) ([]vType, error) {
	if len(st) == 0 {
		return nil, fmt.Errorf("operand stack underflow")
	}
	top := st[len(st)-1]
	switch op {
	case classfile.OpDup:
		if top.isCat2() {
			return nil, fmt.Errorf("dup on category 2 value")
		}
		return append(st, top), nil
	case classfile.OpDupX1:
		if len(st) < 2 || top.isCat2() || st[len(st)-2].isCat2() {
			return nil, fmt.Errorf("bad dup_x1")
		}
		a, b := st[len(st)-1], st[len(st)-2]
		out := append([]vType(nil), st[:len(st)-2]...)
		return append(out, a, b, a), nil
	case classfile.OpDupX2:
		if len(st) < 2 || top.isCat2() {
			return nil, fmt.Errorf("bad dup_x2")
		}
		a := st[len(st)-1]
		b := st[len(st)-2]
		if b.isCat2() {
			out := append([]vType(nil), st[:len(st)-2]...)
			return append(out, a, b, a), nil
		}
		if len(st) < 3 {
			return nil, fmt.Errorf("bad dup_x2")
		}
		c := st[len(st)-3]
		out := append([]vType(nil), st[:len(st)-3]...)
		return append(out, a, c, b, a), nil
	case classfile.OpDup2:
		if top.isCat2() {
			return append(st, top), nil
		}
		if len(st) < 2 || st[len(st)-2].isCat2() {
			return nil, fmt.Errorf("bad dup2")
		}
		a, b := st[len(st)-1], st[len(st)-2]
		return append(st, b, a), nil
	case classfile.OpDup2X1:
		if len(st) < 2 {
			return nil, fmt.Errorf("bad dup2_x1")
		}
		a := st[len(st)-1]
		if a.isCat2() {
			b := st[len(st)-2]
			if b.isCat2() {
				return nil, fmt.Errorf("bad dup2_x1")
			}
			out := append([]vType(nil), st[:len(st)-2]...)
			return append(out, a, b, a), nil
		}
		if len(st) < 3 || st[len(st)-2].isCat2() || st[len(st)-3].isCat2() {
			return nil, fmt.Errorf("bad dup2_x1")
		}
		b, c := st[len(st)-2], st[len(st)-3]
		out := append([]vType(nil), st[:len(st)-3]...)
		return append(out, b, a, c, b, a), nil
	case classfile.OpDup2X2:
		if len(st) < 2 {
			return nil, fmt.Errorf("bad dup2_x2")
		}
		a := st[len(st)-1]
		if a.isCat2() {
			b := st[len(st)-2]
			if b.isCat2() {
				out := append([]vType(nil), st[:len(st)-2]...)
				return append(out, a, b, a), nil
			}
			if len(st) < 3 {
				return nil, fmt.Errorf("bad dup2_x2")
			}
			c := st[len(st)-3]
			if c.isCat2() {
				return nil, fmt.Errorf("bad dup2_x2")
			}
			out := append([]vType(nil), st[:len(st)-3]...)
			return append(out, a, c, b, a), nil
		}
		if len(st) < 3 {
			return nil, fmt.Errorf("bad dup2_x2")
		}
		b := st[len(st)-2]
		c := st[len(st)-3]
		if b.isCat2() {
			if len(st) < 3 {
				return nil, fmt.Errorf("bad dup2_x2")
			}
			out := append([]vType(nil), st[:len(st)-3]...)
			return append(out, b, a, c, b, a), nil
		}
		if c.isCat2() {
			out := append([]vType(nil), st[:len(st)-3]...)
			return append(out, b, a, c, b, a), nil
		}
		if len(st) < 4 || st[len(st)-4].isCat2() {
			return nil, fmt.Errorf("bad dup2_x2")
		}
		d := st[len(st)-4]
		out := append([]vType(nil), st[:len(st)-4]...)
		return append(out, b, a, d, c, b, a), nil
	case classfile.OpSwap:
		if len(st) < 2 || top.isCat2() || st[len(st)-2].isCat2() {
			return nil, fmt.Errorf("bad swap")
		}
		out := append([]vType(nil), st...)
		out[len(out)-1], out[len(out)-2] = out[len(out)-2], out[len(out)-1]
		return out, nil
	}
	return nil, fmt.Errorf("not a stack shuffle opcode")
}
