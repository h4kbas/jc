// Package llvm emits textual LLVM IR. It intentionally stays small: only the
// constructs the Java compiler needs are modelled.
package llvm

import (
	"fmt"
	"strings"
)

// Arg is one call argument with its IR type.
type Arg struct {
	Type string
	Val  string
}

// Func is one function definition.
type Func struct {
	Name   string
	Ret    string
	Params []Arg
	Blocks []*Block
	cur    *Block
	tmp    int
	attrs  string
	dry    bool
}

// Block is a basic block.
type Block struct {
	f     *Func
	Label string
	Insts []string
	Term  string
}

// Module is a translation unit.
type Module struct {
	Source string
	// SourceFilename is embedded in the object file as the STT_FILE symbol.
	// Keep it stable so artifacts do not depend on the output path.
	SourceFilename string
	types          []string
	globals        []string
	decls          []string
	funcs          []*Func
	funcIndex      map[string]*Func
	externs        map[string]bool
	Triple         string
	DataLayout     string
	dry            bool
}

func NewModule(source string) *Module {
	return &Module{Source: source, SourceFilename: "jc", funcIndex: map[string]*Func{}, externs: map[string]bool{}}
}

// NewDryModule creates a module that validates lowering without retaining or
// formatting LLVM IR. Check mode uses it for large graphs where emitted text
// would dominate time and memory.
func NewDryModule(source string) *Module {
	return &Module{Source: source, SourceFilename: "jc", funcIndex: map[string]*Func{}, externs: map[string]bool{}, dry: true}
}

// AddType records a named type definition line.
func (m *Module) AddType(line string) {
	if m.dry {
		return
	}
	m.types = append(m.types, line)
}

// RawDecl appends a raw declaration line.
func (m *Module) RawDecl(line string) {
	if m.dry {
		return
	}
	m.decls = append(m.decls, line)
}

// AddGlobal records a global variable definition line.
func (m *Module) AddGlobal(line string) {
	if m.dry {
		return
	}
	m.globals = append(m.globals, line)
}

// Extern declares an external function once.
func (m *Module) Extern(name, ret string, params []string, variadic bool) {
	if m.dry {
		return
	}
	if m.externs[name] {
		return
	}
	m.externs[name] = true
	ps := make([]string, len(params))
	copy(ps, params)
	if variadic {
		ps = append(ps, "...")
	}
	m.decls = append(m.decls, fmt.Sprintf("declare %s @%s(%s)", ret, name, strings.Join(ps, ", ")))
}

// HasExtern reports whether a declaration was emitted.
func (m *Module) HasExtern(name string) bool { return m.externs[name] }

// Function starts a function definition.
func (m *Module) Function(name, ret string, params []Arg) *Func {
	f := &Func{Name: name, Ret: ret, Params: params, attrs: "uwtable alignstack(16)", dry: m.dry}
	if m.dry {
		return f
	}
	m.funcs = append(m.funcs, f)
	m.funcIndex[name] = f
	return f
}

// SetAttrs sets function attributes emitted on the define line, such as
// "uwtable alignstack(16)".
func (f *Func) SetAttrs(attrs string) { f.attrs = attrs }

// Func returns a defined function by name.
func (m *Module) Func(name string) *Func { return m.funcIndex[name] }

// RemoveFunc drops a partially emitted function so it can be replaced.
func (m *Module) RemoveFunc(name string) {
	if m.dry {
		return
	}
	f := m.funcIndex[name]
	if f == nil {
		return
	}
	delete(m.funcIndex, name)
	for i, fn := range m.funcs {
		if fn == f {
			m.funcs = append(m.funcs[:i], m.funcs[i+1:]...)
			break
		}
	}
}

// Block starts (or switches to) a basic block.
func (f *Func) Block(label string) *Block {
	b := &Block{f: f, Label: label}
	if !f.dry {
		f.Blocks = append(f.Blocks, b)
	}
	f.cur = b
	return b
}

// Cur returns the current block, starting one if needed.
func (f *Func) Cur() *Block {
	if f.cur == nil {
		f.cur = &Block{f: f, Label: "entry"}
		if !f.dry {
			f.Blocks = append(f.Blocks, f.cur)
		}
	}
	return f.cur
}

// Tmp allocates a fresh SSA name.
func (f *Func) Tmp() string {
	if f.dry {
		return "%v"
	}
	s := fmt.Sprintf("%%t%d", f.tmp)
	f.tmp++
	return s
}

func (b *Block) emit(s string) {
	if b.f.dry {
		return
	}
	b.Insts = append(b.Insts, "  "+s)
}

// Alloca allocates a stack slot and returns the pointer value.
func (b *Block) Alloca(typ, name string) string {
	if b.f.dry {
		return "%a"
	}
	b.emit(fmt.Sprintf("%%%s = alloca %s", name, typ))
	return "%" + name
}

// Load loads a value of type typ from ptr.
func (b *Block) Load(typ, ptr string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = load %s, ptr %s", n, typ, ptr))
	return n
}

// Store writes val of type typ to ptr.
func (b *Block) Store(typ, val, ptr string) {
	if b.f.dry {
		return
	}
	b.emit(fmt.Sprintf("store %s %s, ptr %s", typ, val, ptr))
}

// LoadVolatile loads a value that must not be promoted across setjmp/longjmp.
func (b *Block) LoadVolatile(typ, ptr string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = load volatile %s, ptr %s", n, typ, ptr))
	return n
}

// StoreVolatile writes a value that must not be promoted across setjmp/longjmp.
func (b *Block) StoreVolatile(typ, val, ptr string) {
	if b.f.dry {
		return
	}
	b.emit(fmt.Sprintf("store volatile %s %s, ptr %s", typ, val, ptr))
}

// LoadAtomic emits an atomic load with the given LLVM ordering and alignment.
func (b *Block) LoadAtomic(typ, ptr, ordering, align string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = load atomic %s, ptr %s %s, align %s", n, typ, ptr, ordering, align))
	return n
}

// StoreAtomic emits an atomic store with the given LLVM ordering and alignment.
func (b *Block) StoreAtomic(typ, val, ptr, ordering, align string) {
	if b.f.dry {
		return
	}
	b.emit(fmt.Sprintf("store atomic %s %s, ptr %s %s, align %s", typ, val, ptr, ordering, align))
}

// Fence emits an atomic fence with the given LLVM ordering.
func (b *Block) Fence(ordering string) {
	if b.f.dry {
		return
	}
	b.emit(fmt.Sprintf("fence %s", ordering))
}

// Binop emits a binary instruction.
func (b *Block) Binop(op, typ, a, c string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = %s %s %s, %s", n, op, typ, a, c))
	return n
}

// Unop emits a unary instruction.
func (b *Block) Unop(op, typ, val string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = %s %s %s", n, op, typ, val))
	return n
}

// Cast emits a conversion instruction.
func (b *Block) Cast(op, from, to, val string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = %s %s %s to %s", n, op, from, val, to))
	return n
}

// Icmp emits an integer comparison producing i1.
func (b *Block) Icmp(pred, typ, a, c string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = icmp %s %s %s, %s", n, pred, typ, a, c))
	return n
}

// Fcmp emits a floating point comparison producing i1.
func (b *Block) Fcmp(pred, typ, a, c string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = fcmp %s %s %s, %s", n, pred, typ, a, c))
	return n
}

// Select emits select.
func (b *Block) Select(cond, typ, a, c string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = select i1 %s, %s %s, %s %s", n, cond, typ, a, typ, c))
	return n
}

// Call emits a call instruction and returns the result value ("" for void).
func (b *Block) Call(ret string, callee string, args ...Arg) string {
	return b.call(ret, callee, "", args)
}

// CallFrom emits a call through a function pointer of the given signature.
func (b *Block) CallFrom(ret, fnptr, sig string, args ...Arg) string {
	return b.call(ret, fnptr, sig, args)
}

func (b *Block) call(ret, callee, sig string, args []Arg) string {
	if b.f.dry {
		if ret == "void" {
			return ""
		}
		return "%v"
	}
	as := make([]string, len(args))
	for i, a := range args {
		as[i] = a.Type + " " + a.Val
	}
	callArgs := "(" + strings.Join(as, ", ") + ")"
	if sig != "" {
		callArgs = sig + " " + callArgs
	}
	if ret == "void" {
		b.emit(fmt.Sprintf("call void %s%s", callee, callArgs))
		return ""
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = call %s %s%s", n, ret, callee, callArgs))
	return n
}

// CallVoid emits a void call.
func (b *Block) CallVoid(callee string, args ...Arg) {
	b.Call("void", callee, args...)
}

// Br emits an unconditional branch.
func (b *Block) Br(label string) {
	if b.f.dry {
		b.Term = "x"
		return
	}
	b.Term = "  br label %" + label
}

// CondBr emits a conditional branch.
func (b *Block) CondBr(cond, t, f string) {
	if b.f.dry {
		b.Term = "x"
		return
	}
	b.Term = fmt.Sprintf("  br i1 %s, label %%%s, label %%%s", cond, t, f)
}

// RetVoid emits a void return.
func (b *Block) RetVoid() {
	if b.f.dry {
		b.Term = "x"
		return
	}
	b.Term = "  ret void"
}

// Ret emits a typed return.
func (b *Block) Ret(typ, val string) {
	if b.f.dry {
		b.Term = "x"
		return
	}
	b.Term = fmt.Sprintf("  ret %s %s", typ, val)
}

// RawTerm sets an arbitrary terminator instruction body (without newline).
func (b *Block) RawTerm(s string) {
	if b.f.dry {
		b.Term = "x"
		return
	}
	b.Term = "  " + s
}

// Unreachable emits unreachable.
func (b *Block) Unreachable() {
	if b.f.dry {
		b.Term = "x"
		return
	}
	b.Term = "  unreachable"
}

// Raw emits an arbitrary instruction.
func (b *Block) Raw(format string, args ...any) {
	if b.f.dry {
		return
	}
	b.emit(fmt.Sprintf(format, args...))
}

// GEP1 emits a GEP with one index.
func (b *Block) GEP1(typ, ptr, idx string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = getelementptr inbounds %s, ptr %s, i64 %s", n, typ, ptr, idx))
	return n
}

// GEP2 emits a two-index GEP (array element).
func (b *Block) GEP2(typ, ptr, i, j string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = getelementptr inbounds %s, ptr %s, i64 %s, i64 %s", n, typ, ptr, i, j))
	return n
}

// GlobalAddr returns a pointer to a global.
func (b *Block) GlobalAddr(typ, name string) string {
	if b.f.dry {
		return "%v"
	}
	n := b.f.Tmp()
	b.emit(fmt.Sprintf("%s = getelementptr inbounds %s, ptr @%s, i64 0", n, typ, name))
	return n
}

func (m *Module) String() string {
	var sb strings.Builder
	fmt.Fprintf(&sb, "; generated by jc from %s\n", m.Source)
	if m.SourceFilename != "" {
		fmt.Fprintf(&sb, "source_filename = %q\n", m.SourceFilename)
	}
	if m.Triple != "" {
		fmt.Fprintf(&sb, "target triple = %q\n", m.Triple)
	}
	if m.DataLayout != "" {
		fmt.Fprintf(&sb, "target datalayout = %q\n", m.DataLayout)
	}
	sb.WriteString("\n")
	for _, t := range m.types {
		sb.WriteString(t + "\n")
	}
	if len(m.types) > 0 {
		sb.WriteString("\n")
	}
	for _, g := range m.globals {
		sb.WriteString(g + "\n")
	}
	if len(m.globals) > 0 {
		sb.WriteString("\n")
	}
	for _, d := range m.decls {
		sb.WriteString(d + "\n")
	}
	if len(m.decls) > 0 {
		sb.WriteString("\n")
	}
	for _, f := range m.funcs {
		sb.WriteString(f.render())
		sb.WriteString("\n")
	}
	return sb.String()
}

func (f *Func) render() string {
	ps := make([]string, len(f.Params))
	for i, p := range f.Params {
		ps[i] = p.Type + " %a" + fmt.Sprint(i)
	}
	var sb strings.Builder
	attrs := ""
	if f.attrs != "" {
		attrs = " " + f.attrs
	}
	fmt.Fprintf(&sb, "define %s @%s(%s)%s {\n", f.Ret, f.Name, strings.Join(ps, ", "), attrs)
	// Parameter allocas belong to the entry block, so materialise them as
	// instructions of the first block instead of the prologue.
	if len(f.Blocks) == 0 {
		f.Block("entry")
	}
	entry := f.Blocks[0]
	alloca := make([]string, 0, len(f.Params)*2)
	for i, p := range f.Params {
		alloca = append(alloca, fmt.Sprintf("  %%p%d = alloca %s", i, p.Type))
		alloca = append(alloca, fmt.Sprintf("  store %s %%a%d, ptr %%p%d", p.Type, i, i))
	}
	// Emit the entry block: allocas, then its own instructions.
	fmt.Fprintf(&sb, "%s:\n", entry.Label)
	for _, a := range alloca {
		sb.WriteString(a + "\n")
	}
	for _, in := range entry.Insts {
		sb.WriteString(in + "\n")
	}
	if entry.Term != "" {
		sb.WriteString(entry.Term + "\n")
	}
	if len(f.Blocks) > 1 && entry.Term == "" {
		fmt.Fprintf(&sb, "  br label %%%s\n", f.Blocks[1].Label)
	}
	for _, b := range f.Blocks[1:] {
		fmt.Fprintf(&sb, "\n%s:\n", b.Label)
		for _, in := range b.Insts {
			sb.WriteString(in + "\n")
		}
		if b.Term != "" {
			sb.WriteString(b.Term + "\n")
		}
	}
	sb.WriteString("}\n")
	return sb.String()
}

// ParamRef returns the alloca pointer for a parameter.
func ParamRef(i int) string { return fmt.Sprintf("%%p%d", i) }
