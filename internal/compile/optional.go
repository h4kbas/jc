package compile

import (
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
)

// optionalExternalPrefixes are platform/ecosystem packages that are optional
// for a JVM application. A missing class in one of these packages is modeled
// as an opaque missing dependency instead of aborting native builds; any method
// that needs one is emitted as a throwing stub. Check still reports the gap.
var optionalExternalPrefixes = []string{
	"android/",
	"androidx/",
	"com/android/",
	"dalvik/",
	"org/bouncycastle/",
	"org/conscrypt/",
	"org/openjsse/",
	"org/codehaus/mojo/animal_sniffer/",
}

func isOptionalExternalClass(name string) bool {
	for _, prefix := range optionalExternalPrefixes {
		if strings.HasPrefix(name, prefix) {
			return true
		}
	}
	return false
}

// canStubUnsupported reports whether a method that fails lowering may safely
// be replaced with a throwing stub. Reflection-only methods already use this
// fallback; native builds also allow methods that depend on missing optional
// external classes so unreachable mobile/TLS-provider paths do not abort.
func (w *World) canStubUnsupported(mi *MethodInfo) bool {
	if mi == nil {
		return false
	}
	if w.reflectionOnly[mi.Sym] {
		return true
	}
	return w.methodUsesOptionalMissing(mi)
}

func (w *World) methodUsesOptionalMissing(mi *MethodInfo) bool {
	if mi == nil || mi.Owner == nil || mi.Owner.CF == nil || mi.M == nil {
		return false
	}
	cf := mi.Owner.CF
	missing := func(name string) bool {
		if name == "" {
			return false
		}
		for strings.HasPrefix(name, "[") {
			name = name[1:]
		}
		if strings.HasPrefix(name, "L") && strings.HasSuffix(name, ";") {
			name = name[1 : len(name)-1]
		}
		if !isOptionalExternalClass(name) {
			return false
		}
		ci := w.Classes[name]
		return ci != nil && ci.Missing
	}
	missingDesc := func(desc string) bool {
		for i := 0; i < len(desc); i++ {
			if desc[i] != 'L' {
				continue
			}
			j := strings.IndexByte(desc[i+1:], ';')
			if j < 0 {
				break
			}
			if missing(desc[i+1 : i+1+j]) {
				return true
			}
			i += j + 1
		}
		return false
	}
	if missingDesc(mi.Desc) {
		return true
	}
	if mi.M.Code == nil {
		return false
	}
	for _, ex := range mi.M.Code.Exceptions {
		if missing(ex.CatchType) {
			return true
		}
	}
	ins, err := classfile.Decode(mi.M.Code.Bytes)
	if err != nil {
		// A method that cannot be decoded will fail lowering; treat optional
		// missing references found anywhere in the class as the fallback.
		for _, name := range referenced(cf) {
			if missing(name) {
				return true
			}
		}
		return false
	}
	for _, in := range ins {
		switch in.Op {
		case classfile.OpInvokevirtual, classfile.OpInvokespecial,
			classfile.OpInvokestatic, classfile.OpInvokeinterface:
			owner, _, desc := cf.Pool.Member(in.Idx)
			if missing(owner) || missingDesc(desc) {
				return true
			}
		case classfile.OpGetstatic, classfile.OpPutstatic,
			classfile.OpGetfield, classfile.OpPutfield:
			owner, _, desc := cf.Pool.Member(in.Idx)
			if missing(owner) || missingDesc(desc) {
				return true
			}
		case classfile.OpNew, classfile.OpAnewarray, classfile.OpCheckcast,
			classfile.OpInstanceof, classfile.OpMultianewarray:
			if missing(cf.Pool.ClassName(in.Idx)) {
				return true
			}
		case classfile.OpLdc, classfile.OpLdcW, classfile.OpLdc2W:
			if cf.Pool.Tag(in.Idx) == classfile.TagClass && missing(cf.Pool.ClassName(in.Idx)) {
				return true
			}
		case classfile.OpInvokedynamic:
			_, _, desc := cf.Pool.InvokeDynamic(in.Idx)
			if missingDesc(desc) {
				return true
			}
		}
	}
	return false
}
