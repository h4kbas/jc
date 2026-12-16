package compile

import (
	"fmt"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
)

// Kind values for the compiler's generic type tree. They mirror the runtime
// jc_type_node kinds used by AnnotatedType reflection.
const (
	typeNodeClass = iota
	typeNodeArray
	typeNodeParam
	typeNodeVar
	typeNodeWildcard
)

// typeNode is one node in a reflected Java type. Class nodes cover both class
// types and primitive types; param nodes carry type arguments; var and
// wildcard nodes carry bounds.
type typeNode struct {
	Kind         int
	Name         string // internal class/primitive name, or type variable name
	Desc         string // JVM descriptor for class/primitive/array raw types
	Args         []*typeNode
	Elem         *typeNode
	Bounds       []*typeNode
	Lower        bool // wildcard super bound
	Owner        *typeNode
	LexicalOwner *typeNode // enclosing class for a nested class (static or inner)
	ParamKind    int       // type variable declaration: 0 unknown, 1 class, 2 method
	ParamIndex   int       // type variable declaration index
	BoundOffset  int       // skipped empty class-bound slot in the JVMS signature
}

type typeVarInfo struct {
	bounds      []*typeNode
	index       int
	boundOffset int
}

func primitiveName(desc string) string {
	switch desc {
	case "Z":
		return "boolean"
	case "B":
		return "byte"
	case "C":
		return "char"
	case "S":
		return "short"
	case "I":
		return "int"
	case "J":
		return "long"
	case "F":
		return "float"
	case "D":
		return "double"
	case "V":
		return "void"
	}
	return desc
}

// typeNodeFromDescriptor parses a JVM descriptor into a generic type tree.
func typeNodeFromDescriptor(desc string) *typeNode {
	t, rest, err := parseTypeNodeDescriptor(desc)
	if err != nil || rest != "" {
		return &typeNode{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"}
	}
	return t
}

func parseTypeNodeDescriptor(s string) (*typeNode, string, error) {
	if s == "" {
		return nil, "", fmt.Errorf("empty descriptor")
	}
	if s[0] == '[' {
		dims := 0
		for dims < len(s) && s[dims] == '[' {
			dims++
		}
		elem, _, err := parseTypeNodeDescriptor(s[dims:])
		if err != nil {
			return nil, "", err
		}
		// Build nested array nodes so each dimension has its own component.
		cur := elem
		for i := 0; i < dims; i++ {
			n := &typeNode{Kind: typeNodeArray, Elem: cur}
			cur = n
		}
		fillArrayDescriptors(cur)
		return cur, "", nil
	}
	if s[0] == 'L' {
		end := strings.IndexByte(s, ';')
		if end < 0 {
			return nil, "", fmt.Errorf("unterminated descriptor")
		}
		name := s[1:end]
		return &typeNode{Kind: typeNodeClass, Name: name, Desc: s[:end+1]}, s[end+1:], nil
	}
	switch s[0] {
	case 'Z', 'B', 'C', 'S', 'I', 'J', 'F', 'D', 'V':
		d := s[:1]
		return &typeNode{Kind: typeNodeClass, Name: primitiveName(d), Desc: d}, s[1:], nil
	}
	return nil, "", fmt.Errorf("bad descriptor %q", s)
}

func fillArrayDescriptors(n *typeNode) string {
	if n == nil {
		return ""
	}
	if n.Kind == typeNodeArray {
		desc := "[" + fillArrayDescriptors(n.Elem)
		n.Desc = desc
		return desc
	}
	if n.Kind == typeNodeClass {
		return n.Desc
	}
	if n.Kind == typeNodeParam {
		if n.Desc == "" {
			n.Desc = "L" + n.Name + ";"
		}
		return n.Desc
	}
	return "Ljava/lang/Object;"
}

// sigParser parses Java generic signatures (JVMS 4.7.9.1).
type sigParser struct {
	s string
	p int
}

func (sp *sigParser) peek() byte {
	if sp.p >= len(sp.s) {
		return 0
	}
	return sp.s[sp.p]
}

func (sp *sigParser) take(c byte) bool {
	if sp.peek() == c {
		sp.p++
		return true
	}
	return false
}

func (sp *sigParser) ident() string {
	start := sp.p
	for sp.p < len(sp.s) {
		c := sp.s[sp.p]
		if c == ';' || c == '<' || c == '>' || c == ':' || c == '.' || c == '/' || c == '[' {
			break
		}
		sp.p++
	}
	return sp.s[start:sp.p]
}

// parseTypeParams parses an optional <T extends ...> list and returns a map
// from variable name to bound type nodes.
func (sp *sigParser) parseTypeParams() map[string]typeVarInfo {
	out := map[string]typeVarInfo{}
	if !sp.take('<') {
		return out
	}
	idx := 0
	for sp.peek() != '>' && sp.peek() != 0 {
		name := sp.ident()
		if name == "" {
			break
		}
		var bounds []*typeNode
		boundIndex := 0
		boundOffset := 0
		for sp.take(':') {
			var b *typeNode
			switch sp.peek() {
			case 'L', '[', 'T':
				b = sp.parseRefType()
			default:
				// Empty class bound: next token is ':' or '>'.
				b = nil
			}
			if b != nil {
				if len(bounds) == 0 {
					boundOffset = boundIndex
				}
				bounds = append(bounds, b)
			}
			boundIndex++
		}
		if len(bounds) == 0 {
			bounds = append(bounds, &typeNode{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"})
		}
		out[name] = typeVarInfo{bounds: bounds, index: idx, boundOffset: boundOffset}
		idx++
	}
	sp.take('>')
	return out
}

func (sp *sigParser) parseRefType() *typeNode {
	switch sp.peek() {
	case 'L':
		return sp.parseClassType()
	case '[':
		sp.p++
		comp := sp.parseJavaType()
		n := &typeNode{Kind: typeNodeArray, Elem: comp}
		fillArrayDescriptors(n)
		return n
	case 'T':
		sp.p++
		start := sp.p
		for sp.p < len(sp.s) && sp.s[sp.p] != ';' {
			sp.p++
		}
		name := sp.s[start:sp.p]
		sp.take(';')
		return &typeNode{Kind: typeNodeVar, Name: name}
	}
	return &typeNode{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"}
}

func (sp *sigParser) parseJavaType() *typeNode {
	if sp.peek() == 'L' || sp.peek() == '[' || sp.peek() == 'T' {
		return sp.parseRefType()
	}
	start := sp.p
	if sp.p < len(sp.s) {
		sp.p++
	}
	d := sp.s[start:sp.p]
	return &typeNode{Kind: typeNodeClass, Name: primitiveName(d), Desc: d}
}

func (sp *sigParser) parseTypeArgs() []*typeNode {
	var args []*typeNode
	if !sp.take('<') {
		return nil
	}
	for sp.peek() != '>' && sp.peek() != 0 {
		switch sp.peek() {
		case '*':
			sp.p++
			args = append(args, &typeNode{Kind: typeNodeWildcard,
				Bounds: []*typeNode{{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"}}})
		case '+':
			sp.p++
			args = append(args, &typeNode{Kind: typeNodeWildcard, Bounds: []*typeNode{sp.parseRefType()}})
		case '-':
			sp.p++
			args = append(args, &typeNode{Kind: typeNodeWildcard, Lower: true, Bounds: []*typeNode{sp.parseRefType()}})
		default:
			args = append(args, sp.parseRefType())
		}
	}
	sp.take('>')
	return args
}

func (sp *sigParser) parseClassType() *typeNode {
	sp.take('L')
	var nameBuilder strings.Builder
	var cur *typeNode
	for sp.p < len(sp.s) {
		start := sp.p
		for sp.p < len(sp.s) {
			c := sp.s[sp.p]
			if c == ';' || c == '<' || c == '.' {
				break
			}
			sp.p++
		}
		part := sp.s[start:sp.p]
		if nameBuilder.Len() > 0 {
			nameBuilder.WriteByte('$')
		}
		nameBuilder.WriteString(part)
		rawName := nameBuilder.String()
		args := sp.parseTypeArgs()
		node := &typeNode{Kind: typeNodeClass, Name: rawName, Desc: "L" + rawName + ";"}
		if len(args) > 0 || cur != nil {
			// A member class of a parameterized owner is itself exposed as a
			// ParameterizedType (possibly with zero own type arguments).
			node = &typeNode{Kind: typeNodeParam, Name: rawName, Desc: "L" + rawName + ";", Args: args, Owner: cur}
		}
		if cur == nil {
			// Nested classes written with '$' still expose their enclosing
			// class as ParameterizedType.getOwnerType(), even when static.
			if dollar := strings.LastIndexByte(rawName, '$'); dollar > 0 {
				ownerName := rawName[:dollar]
				node.LexicalOwner = &typeNode{Kind: typeNodeClass, Name: ownerName, Desc: "L" + ownerName + ";"}
			}
		}
		cur = node
		if sp.take('.') {
			continue
		}
		sp.take(';')
		break
	}
	if cur == nil {
		return &typeNode{Kind: typeNodeClass, Name: "java/lang/Object", Desc: "Ljava/lang/Object;"}
	}
	return cur
}

// parseClassSignature returns superclass and interface type trees.
func parseClassSignature(sig string) (*typeNode, []*typeNode, map[string]typeVarInfo) {
	sp := &sigParser{s: sig}
	vars := sp.parseTypeParams()
	if sp.peek() == 0 {
		return nil, nil, vars
	}
	super := sp.parseClassType()
	var ifaces []*typeNode
	for sp.p < len(sp.s) {
		if sp.peek() != 'L' {
			break
		}
		ifaces = append(ifaces, sp.parseClassType())
	}
	return super, ifaces, vars
}

type methodSigTypes struct {
	Params []*typeNode
	Return *typeNode
	Throws []*typeNode
	Vars   map[string]typeVarInfo
}

// parseMethodSignature parses a method Signature attribute. Fallback
// descriptor parsing is used by callers when no signature is present.
func parseMethodSignature(sig string) methodSigTypes {
	sp := &sigParser{s: sig}
	out := methodSigTypes{Vars: sp.parseTypeParams()}
	if !sp.take('(') {
		return out
	}
	for sp.peek() != ')' && sp.peek() != 0 {
		out.Params = append(out.Params, sp.parseJavaType())
	}
	sp.take(')')
	if sp.peek() == 'V' {
		sp.p++
		out.Return = &typeNode{Kind: typeNodeClass, Name: "void", Desc: "V"}
	} else {
		out.Return = sp.parseJavaType()
	}
	for sp.peek() == '^' {
		sp.p++
		if sp.peek() == 'T' {
			out.Throws = append(out.Throws, sp.parseRefType())
		} else {
			out.Throws = append(out.Throws, sp.parseClassType())
		}
	}
	return out
}

// resolve type variables in a tree enough to expose useful bounds/names.
func attachVarBounds(n *typeNode, vars map[string]typeVarInfo, kind int) *typeNode {
	if n == nil {
		return nil
	}
	switch n.Kind {
	case typeNodeVar:
		if info, ok := vars[n.Name]; ok && n.ParamKind == 0 {
			n.ParamKind = kind
			n.ParamIndex = info.index
			n.BoundOffset = info.boundOffset
			n.Bounds = info.bounds
		}
	case typeNodeArray:
		n.Elem = attachVarBounds(n.Elem, vars, kind)
		fillArrayDescriptors(n)
	case typeNodeParam:
		for i := range n.Args {
			n.Args[i] = attachVarBounds(n.Args[i], vars, kind)
		}
		n.Owner = attachVarBounds(n.Owner, vars, kind)
		n.LexicalOwner = attachVarBounds(n.LexicalOwner, vars, kind)
	case typeNodeWildcard:
		for i := range n.Bounds {
			n.Bounds[i] = attachVarBounds(n.Bounds[i], vars, kind)
		}
	}
	return n
}

type namedTypeVar struct {
	name string
	info typeVarInfo
}

// orderedTypeVars returns type parameters in declaration order.
func orderedTypeVars(vars map[string]typeVarInfo) []namedTypeVar {
	out := make([]namedTypeVar, 0, len(vars))
	for i := 0; i < len(vars); i++ {
		for name, info := range vars {
			if info.index == i {
				out = append(out, namedTypeVar{name: name, info: info})
				break
			}
		}
	}
	return out
}

// declVarNode builds a TypeVariable tree for a type parameter declaration.
func declVarNode(name string, info typeVarInfo, kind int, scope map[string]typeVarInfo) *typeNode {
	n := &typeNode{Kind: typeNodeVar, Name: name, ParamKind: kind, ParamIndex: info.index, BoundOffset: info.boundOffset}
	for _, b := range info.bounds {
		n.Bounds = append(n.Bounds, attachVarBounds(b, scope, kind))
	}
	return n
}

// classReceiverTree returns the generic receiver type of an instance method or
// constructor: the declaring class instantiated with its own type parameters.
func classReceiverTree(className string, vars map[string]typeVarInfo) *typeNode {
	raw := &typeNode{Kind: typeNodeClass, Name: className, Desc: "L" + className + ";"}
	if len(vars) == 0 {
		return raw
	}
	n := &typeNode{Kind: typeNodeParam, Name: className, Desc: "L" + className + ";"}
	for _, tv := range orderedTypeVars(vars) {
		n.Args = append(n.Args, declVarNode(tv.name, tv.info, 1, vars))
	}
	return n
}

// methodTypeTrees builds method parameter/return/throws trees from a classfile
// method, using its generic Signature when present.
func methodTypeTrees(m *classfile.Method, declaringClass string) methodSigTypes {
	if m.Signature != "" {
		mt := parseMethodSignature(m.Signature)
		// Compiler-generated leading parameters (inner-class receiver, enum
		// name/ordinal, captured locals) are absent from the Signature
		// attribute but present in the descriptor and MethodParameters.
		descParams := descriptorParamTrees(m.Descriptor)
		if len(mt.Params) < len(descParams) {
			offset := len(descParams) - len(mt.Params)
			aligned := make([]*typeNode, 0, len(descParams))
			aligned = append(aligned, descParams[:offset]...)
			aligned = append(aligned, mt.Params...)
			mt.Params = aligned
		}
		for i := range mt.Params {
			mt.Params[i] = attachVarBounds(mt.Params[i], mt.Vars, 2)
		}
		if mt.Return != nil {
			mt.Return = attachVarBounds(mt.Return, mt.Vars, 2)
		}
		for i := range mt.Throws {
			mt.Throws[i] = attachVarBounds(mt.Throws[i], mt.Vars, 2)
		}
		// Constructors do not have a return signature; Java reflection reports
		// the declaring class as the annotated return type.
		if m.Name == "<init>" {
			mt.Return = &typeNode{Kind: typeNodeClass, Name: declaringClass, Desc: "L" + declaringClass + ";"}
		}
		return mt
	}
	sig, err := classfile.ParseMethodSig(m.Descriptor)
	var out methodSigTypes
	if err != nil {
		return out
	}
	_ = sig
	out.Params = append(out.Params, descriptorParamTrees(m.Descriptor)...)
	if sig.Return.Kind == classfile.Void {
		out.Return = &typeNode{Kind: typeNodeClass, Name: "void", Desc: "V"}
	} else {
		out.Return = descriptorReturnTree(m.Descriptor)
	}
	if m.Name == "<init>" {
		out.Return = &typeNode{Kind: typeNodeClass, Name: declaringClass, Desc: "L" + declaringClass + ";"}
	}
	return out
}

func splitDescriptorMethod(desc string) (params []string, ret string) {
	if !strings.HasPrefix(desc, "(") {
		return nil, "V"
	}
	i := 1
	for i < len(desc) && desc[i] != ')' {
		s := i
		for i < len(desc) && desc[i] == '[' {
			i++
		}
		if i < len(desc) && desc[i] == 'L' {
			for i < len(desc) && desc[i] != ';' {
				i++
			}
			if i < len(desc) {
				i++
			}
		} else if i < len(desc) {
			i++
		}
		params = append(params, desc[s:i])
	}
	if i < len(desc) && desc[i] == ')' {
		i++
	}
	ret = desc[i:]
	if ret == "" {
		ret = "V"
	}
	return params, ret
}

func descriptorParamTrees(desc string) []*typeNode {
	ps, _ := splitDescriptorMethod(desc)
	out := make([]*typeNode, 0, len(ps))
	for _, p := range ps {
		out = append(out, typeNodeFromDescriptor(p))
	}
	return out
}

func descriptorReturnTree(desc string) *typeNode {
	_, r := splitDescriptorMethod(desc)
	return typeNodeFromDescriptor(r)
}

func fieldTypeTree(f *classfile.Field) *typeNode {
	if f.Signature != "" {
		sp := &sigParser{s: f.Signature}
		n := sp.parseRefType()
		return attachVarBounds(n, nil, 0)
	}
	return typeNodeFromDescriptor(f.Descriptor)
}

func recordComponentTypeTree(rc classfile.RecordComponent) *typeNode {
	if rc.Signature != "" {
		sp := &sigParser{s: rc.Signature}
		n := sp.parseRefType()
		return attachVarBounds(n, nil, 0)
	}
	return typeNodeFromDescriptor(rc.Descriptor)
}
