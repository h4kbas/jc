package compile

import (
	"fmt"
	"strings"
)

func javaClassName(internal string) string {
	return strings.ReplaceAll(internal, "/", ".")
}

func javaTypeDisplay(desc string) string {
	dims := 0
	for len(desc) > 0 && desc[0] == '[' {
		dims++
		desc = desc[1:]
	}
	base := "?"
	if len(desc) > 0 {
		switch desc[0] {
		case 'Z':
			base = "boolean"
		case 'B':
			base = "byte"
		case 'C':
			base = "char"
		case 'S':
			base = "short"
		case 'I':
			base = "int"
		case 'J':
			base = "long"
		case 'F':
			base = "float"
		case 'D':
			base = "double"
		case 'V':
			base = "void"
		case 'L':
			if end := strings.IndexByte(desc, ';'); end > 1 {
				base = javaClassName(desc[1:end])
				base = strings.TrimPrefix(base, "java.lang.")
			}
		}
	}
	for i := 0; i < dims; i++ {
		base += "[]"
	}
	return base
}

func javaMethodDisplay(owner, name, desc string) string {
	ownerName := javaClassName(owner)
	if ownerName == "java.lang.String" {
		ownerName = "String"
	} else if ownerName == "java.lang.Object" {
		ownerName = "Object"
	}
	var params []string
	if strings.HasPrefix(desc, "(") {
		i := 1
		for i < len(desc) && desc[i] != ')' {
			start := i
			for i < len(desc) && desc[i] == '[' {
				i++
			}
			if i < len(desc) {
				if desc[i] == 'L' {
					if semi := strings.IndexByte(desc[i:], ';'); semi >= 0 {
						i += semi + 1
					} else {
						i = len(desc)
					}
				} else {
					i++
				}
			}
			params = append(params, javaTypeDisplay(desc[start:i]))
		}
	}
	return fmt.Sprintf("%s.%s(%s)", ownerName, name, strings.Join(params, ", "))
}
func (w *World) methodDisplay(owner, name, desc string) string {
	key := owner + "|" + name + desc
	if w.methodDisplayCache != nil {
		if s, ok := w.methodDisplayCache[key]; ok {
			return s
		}
	} else {
		w.methodDisplayCache = map[string]string{}
	}
	s := javaMethodDisplay(owner, name, desc)
	w.methodDisplayCache[key] = s
	return s
}

func (v *verifier) methodDisplay(owner, name, desc string) string {
	if w, ok := v.res.(*World); ok {
		return w.methodDisplay(owner, name, desc)
	}
	return javaMethodDisplay(owner, name, desc)
}
