package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
)

// mhRuntimeClasses is the set of runtime classes and wrapper/array types
// referenced by the java.lang.invoke runtime.
var mhRuntimeClasses = []string{
	"java/lang/invoke/MethodHandles", "java/lang/invoke/MethodHandles$Lookup",
	"java/lang/invoke/MethodHandle", "java/lang/invoke/MethodType",
	"java/lang/invoke/CallSite", "java/lang/invoke/ConstantCallSite",
	"java/lang/invoke/MutableCallSite", "java/lang/invoke/VolatileCallSite",
	"java/lang/invoke/WrongMethodTypeException", "java/lang/invoke/VarHandle",
	"java/lang/invoke/MethodHandleInfo", "java/lang/reflect/Method",
	"java/lang/reflect/Field", "java/lang/reflect/Constructor",
	"java/lang/reflect/Member", "java/lang/Throwable", "java/util/Iterator",
	"java/lang/AssertionError",
	"java/lang/Object", "java/lang/Class", "java/lang/String", "java/lang/Number",
	"java/lang/Boolean", "java/lang/Byte", "java/lang/Character", "java/lang/Short",
	"java/lang/Integer", "java/lang/Long", "java/lang/Float", "java/lang/Double",
	"java/lang/IllegalArgumentException", "java/lang/IllegalAccessException",
	"java/lang/NoSuchMethodException", "java/lang/NoSuchFieldException",
	"java/lang/ClassNotFoundException", "java/lang/UnsupportedOperationException",
	"java/lang/NullPointerException", "java/lang/ClassCastException",
	"java/lang/ArrayIndexOutOfBoundsException",
	"[Ljava/lang/Object;", "[Ljava/lang/Class;", "[Ljava/lang/invoke/MethodHandle;",
	"java/util/List", "java/util/ArrayList", "java/lang/ClassLoader",
	"int", "long", "short", "byte", "char", "boolean", "float", "double", "void",
	"[I", "[J", "[S", "[B", "[C", "[Z", "[F", "[D", "[Ljava/lang/String;",
}

const mhMaxInvokeArgs = 16

// dynamicMethodHandleIntrinsic lowers the signature-polymorphic
// MethodHandle.invoke/invokeExact methods. The exact call site descriptor and
// up to 16 argument slots are passed to the runtime, which checks the handle
// type (exact) or applies asType-style conversions (invoke).
func (w *World) dynamicMethodHandleIntrinsic(owner, name, desc string) *Intrinsic {
	if owner != "java/lang/invoke/MethodHandle" {
		return nil
	}
	if name != "invokeExact" && name != "invoke" && name != "invokeBasic" {
		return nil
	}
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil || len(sig.Params) > mhMaxInvokeArgs {
		return nil
	}
	exact := "1"
	if name == "invoke" {
		exact = "0"
	}
	extra := make([]string, 0, mhMaxInvokeArgs-len(sig.Params)+2)
	for i := len(sig.Params); i < mhMaxInvokeArgs; i++ {
		extra = append(extra, "i64 0")
	}
	extra = append(extra,
		fmt.Sprintf("ptr @raw.%d", w.RawID(desc)),
		fmt.Sprintf("i32 %s", exact))
	total := 1 + len(sig.Params) + len(extra)
	params := make([]string, total)
	for i := range params {
		params[i] = "i64"
	}
	return &Intrinsic{
		Sym:      "jc_mh_invoke",
		Ret:      "i64",
		Params:   params,
		Instance: true,
		Recv:     true,
		Extra:    extra,
		Requires: mhRuntimeClasses,
	}
}

func isMethodHandleIntrinsic(sym string) bool {
	return strings.HasPrefix(sym, "jc_mh_") || strings.HasPrefix(sym, "jc_mt_") ||
		strings.HasPrefix(sym, "jc_callsite_")
}
