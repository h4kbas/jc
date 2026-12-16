package classfile

import "encoding/binary"

// Module-related access flags (JVMS 4.7.25-4.7.27).
const (
	AccOpen        = 0x0020 // module ACC_OPEN, requires ACC_TRANSITIVE
	AccTransitive  = 0x0020
	AccStaticPhase = 0x0040
)

// ModuleRequire is one entry of a Module attribute's requires table.
type ModuleRequire struct {
	Module  string
	Flags   uint16
	Version string
}

// ModuleExport is one entry of an exports or opens table. To is empty for an
// unqualified export/open. Package is in internal slash form as stored in the
// class file (for example "com/example/app").
type ModuleExport struct {
	Package string
	Flags   uint16
	To      []string
}

// ModuleProvide is one entry of a Module attribute's provides table. Service
// and Providers are internal class names.
type ModuleProvide struct {
	Service   string
	Providers []string
}

// ModuleInfo is the decoded Module attribute of a module-info.class.
type ModuleInfo struct {
	Name      string
	Flags     uint16
	Version   string
	MainClass string
	Requires  []ModuleRequire
	Exports   []ModuleExport
	Opens     []ModuleExport
	Uses      []string
	Provides  []ModuleProvide
}

// IsModule reports whether the class is a module descriptor.
func (c *Class) IsModule() bool { return c.AccessFlags&AccModule != 0 }

func (p Pool) moduleName(i uint16) string {
	if int(i) < len(p) && i != 0 && p[i].tag == TagModule {
		return p.UTF8(p[i].a)
	}
	return ""
}

func (p Pool) packageName(i uint16) string {
	if int(i) < len(p) && i != 0 && p[i].tag == TagPackage {
		return p.UTF8(p[i].a)
	}
	return ""
}

func parseModule(data []byte, pool Pool) *ModuleInfo {
	if len(data) < 8 {
		return nil
	}
	r := &reader{b: data}
	m := &ModuleInfo{}
	m.Name = pool.moduleName(r.u2())
	m.Flags = r.u2()
	ver := r.u2()
	if ver != 0 {
		m.Version = pool.UTF8(ver)
	}
	nreq := int(r.u2())
	for i := 0; i < nreq; i++ {
		req := ModuleRequire{Module: pool.moduleName(r.u2()), Flags: r.u2()}
		if v := r.u2(); v != 0 {
			req.Version = pool.UTF8(v)
		}
		m.Requires = append(m.Requires, req)
	}
	nexp := int(r.u2())
	for i := 0; i < nexp; i++ {
		e := ModuleExport{Package: pool.packageName(r.u2()), Flags: r.u2()}
		nto := int(r.u2())
		for j := 0; j < nto; j++ {
			if name := pool.moduleName(r.u2()); name != "" {
				e.To = append(e.To, name)
			}
		}
		m.Exports = append(m.Exports, e)
	}
	nopen := int(r.u2())
	for i := 0; i < nopen; i++ {
		o := ModuleExport{Package: pool.packageName(r.u2()), Flags: r.u2()}
		nto := int(r.u2())
		for j := 0; j < nto; j++ {
			if name := pool.moduleName(r.u2()); name != "" {
				o.To = append(o.To, name)
			}
		}
		m.Opens = append(m.Opens, o)
	}
	nuses := int(r.u2())
	for i := 0; i < nuses; i++ {
		if name := pool.ClassName(r.u2()); name != "" {
			m.Uses = append(m.Uses, name)
		}
	}
	nprov := int(r.u2())
	for i := 0; i < nprov; i++ {
		p := ModuleProvide{Service: pool.ClassName(r.u2())}
		np := int(r.u2())
		for j := 0; j < np; j++ {
			if name := pool.ClassName(r.u2()); name != "" {
				p.Providers = append(p.Providers, name)
			}
		}
		m.Provides = append(m.Provides, p)
	}
	return m
}

func parseModulePackages(data []byte, pool Pool) []string {
	if len(data) < 2 {
		return nil
	}
	r := &reader{b: data}
	n := int(r.u2())
	out := make([]string, 0, n)
	for i := 0; i < n; i++ {
		if pkg := pool.packageName(r.u2()); pkg != "" {
			out = append(out, pkg)
		}
	}
	return out
}

// ParseModuleInfo decodes a module-info.class directly. It returns an error if
// the class does not carry a Module attribute.
func ParseModuleInfo(data []byte) (*ModuleInfo, error) {
	c, err := Parse(data)
	if err != nil {
		return nil, err
	}
	if c.Module == nil {
		return nil, &moduleParseError{name: c.Name}
	}
	return c.Module, nil
}

type moduleParseError struct{ name string }

func (e *moduleParseError) Error() string { return "classfile: " + e.name + " has no Module attribute" }

// versionBytes is kept here to make clear the version index is a UTF8 entry.
var _ = binary.BigEndian
