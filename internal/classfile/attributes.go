package classfile

import "encoding/binary"

// parseClassList decodes a u2 count followed by u2 CONSTANT_Class indices.
// It is used by Exceptions, PermittedSubclasses, and NestMembers.
func parseClassList(data []byte, pool Pool) []string {
	if len(data) < 2 {
		return nil
	}
	r := &reader{b: data}
	n := int(r.u2())
	out := make([]string, 0, n)
	for i := 0; i < n; i++ {
		name := pool.ClassName(r.u2())
		if name != "" {
			out = append(out, name)
		}
	}
	return out
}

func parseBootstrapMethods(data []byte, pool Pool) []BootstrapMethod {
	r := &reader{b: data}
	n := int(r.u2())
	out := make([]BootstrapMethod, 0, n)
	for i := 0; i < n; i++ {
		bm := BootstrapMethod{MethodHandle: r.u2()}
		an := int(r.u2())
		if an > 0 {
			bm.Args = make([]uint16, 0, an)
			for j := 0; j < an; j++ {
				bm.Args = append(bm.Args, r.u2())
			}
		}
		out = append(out, bm)
	}
	return out
}

func parseParameters(data []byte, pool Pool) []Parameter {
	r := &reader{b: data}
	n := int(r.u1())
	out := make([]Parameter, 0, n)
	for i := 0; i < n; i++ {
		nameIdx := r.u2()
		flags := r.u2()
		name := ""
		if nameIdx != 0 {
			name = pool.UTF8(nameIdx)
		}
		out = append(out, Parameter{Name: name, AccessFlags: flags, Flags: flags})
	}
	return out
}

func parseInnerClasses(data []byte, pool Pool) []InnerClass {
	r := &reader{b: data}
	n := int(r.u2())
	out := make([]InnerClass, 0, n)
	for i := 0; i < n; i++ {
		inner := pool.ClassName(r.u2())
		outer := pool.ClassName(r.u2())
		nameIdx := r.u2()
		flags := r.u2()
		innerName := ""
		if nameIdx != 0 {
			innerName = pool.UTF8(nameIdx)
		}
		out = append(out, InnerClass{
			Inner: inner, Name: inner,
			Outer: outer, OuterName: outer,
			InnerName: innerName, AccessFlags: flags,
		})
	}
	return out
}

func parseRecord(data []byte, pool Pool) []RecordComponent {
	r := &reader{b: data}
	n := int(r.u2())
	out := make([]RecordComponent, 0, n)
	for i := 0; i < n; i++ {
		name := pool.UTF8(r.u2())
		desc := pool.UTF8(r.u2())
		attrs := parseAttributes(r, pool)
		rc := RecordComponent{Name: name, Descriptor: desc, Attributes: attrs}
		if d, ok := findAttr(attrs, "Signature"); ok && len(d) >= 2 {
			rc.Signature = pool.UTF8(binary.BigEndian.Uint16(d))
		}
		out = append(out, rc)
	}
	return out
}

func parseLineNumbers(attrs []Attribute) []LineNumber {
	var out []LineNumber
	for _, a := range attrs {
		if a.Name != "LineNumberTable" {
			continue
		}
		r := &reader{b: a.Data}
		n := int(r.u2())
		for i := 0; i < n; i++ {
			out = append(out, LineNumber{PC: r.u2(), Line: r.u2()})
		}
	}
	return out
}

func parseLocalVariables(attrs []Attribute, pool Pool) []LocalVar {
	var out []LocalVar
	for _, a := range attrs {
		if a.Name != "LocalVariableTable" {
			continue
		}
		r := &reader{b: a.Data}
		n := int(r.u2())
		for i := 0; i < n; i++ {
			lv := LocalVar{
				StartPC: r.u2(), Length: r.u2(),
				Name: pool.UTF8(r.u2()), Descriptor: pool.UTF8(r.u2()),
				Index: r.u2(),
			}
			lv.Slot = lv.Index
			out = append(out, lv)
		}
	}
	return out
}
