package compile

import (
	"fmt"

	"github.com/h4kbas/jc/internal/classfile"
)

// varHandleOpCodes maps VarHandle access-mode names to the operation codes
// understood by jc_varhandle_op in runtime/jc_atomic.c.
const vhMaxInvokeArgs = 8

var varHandleOpCodes = map[string]int{
	"get": 1, "getVolatile": 2, "getOpaque": 3, "getAcquire": 4,
	"set": 5, "setVolatile": 6, "setOpaque": 7, "setRelease": 8,
	"getAndSet": 9, "getAndSetAcquire": 10, "getAndSetRelease": 11,
	"compareAndSet": 12, "weakCompareAndSetPlain": 13, "weakCompareAndSet": 14,
	"weakCompareAndSetAcquire": 15, "weakCompareAndSetRelease": 16,
	"compareAndExchange": 17, "compareAndExchangeAcquire": 18, "compareAndExchangeRelease": 19,
	"getAndAdd": 20, "getAndAddAcquire": 21, "getAndAddRelease": 22,
	"getAndBitwiseOr": 23, "getAndBitwiseOrAcquire": 24, "getAndBitwiseOrRelease": 25,
	"getAndBitwiseAnd": 26, "getAndBitwiseAndAcquire": 27, "getAndBitwiseAndRelease": 28,
	"getAndBitwiseXor": 29, "getAndBitwiseXorAcquire": 30, "getAndBitwiseXorRelease": 31,
}

// dynamicVarHandleIntrinsic builds the intrinsic for a signature-polymorphic
// VarHandle access method. The exact descriptor is passed to the runtime so it
// can perform boxing/unboxing when javac uses Object-returning call shapes.
func (w *World) dynamicVarHandleIntrinsic(owner, name, desc string) *Intrinsic {
	if owner != "java/lang/invoke/VarHandle" {
		return nil
	}
	op, ok := varHandleOpCodes[name]
	if !ok {
		return nil
	}
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil || len(sig.Params) > vhMaxInvokeArgs {
		return nil
	}
	ret := "i64"
	if sig.Return.Kind == classfile.Void {
		ret = "void"
	}
	// vhMaxInvokeArgs argument slots are always passed, followed by the opcode
	// and descriptor pointer. Params length is receiver + (vals + Extra).
	extra := []string{}
	for i := len(sig.Params); i < vhMaxInvokeArgs; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra, fmt.Sprintf("i32 %d", op), fmt.Sprintf("ptr @raw.%d", w.RawID(desc)))
	params := make([]string, 1+vhMaxInvokeArgs+2)
	for i := range params {
		params[i] = "i64"
	}
	return &Intrinsic{
		Sym:      "jc_varhandle_op",
		Ret:      ret,
		Params:   params,
		Instance: true,
		Recv:     true,
		Extra:    extra,
		Requires: []string{
			"java/lang/invoke/VarHandle",
			"java/lang/Object", "java/lang/Boolean", "java/lang/Byte",
			"java/lang/Character", "java/lang/Short", "java/lang/Integer",
			"java/lang/Long", "java/lang/Float", "java/lang/Double",
			"java/lang/invoke/WrongMethodTypeException", "java/lang/ClassCastException",
			"java/lang/NullPointerException", "java/lang/ArrayIndexOutOfBoundsException",
			"java/lang/UnsupportedOperationException",
		},
	}
}
