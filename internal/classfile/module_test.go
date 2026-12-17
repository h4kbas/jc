package classfile

import "testing"

func TestParseModuleInfo(t *testing.T) {
	// module demo.mod @1.2 { requires transitive java.logging; exports demo.api to demo.app; opens demo.impl; uses demo.spi.Service; provides demo.spi.Service with demo.impl.ServiceImpl; }
	pool := []entry{
		{},
		{tag: TagUtf8, str: "module-info"},
		{tag: TagUtf8, str: "Module"},
		{tag: TagModule, a: 4}, // 3: demo.mod
		{tag: TagUtf8, str: "demo.mod"},
		{tag: TagModule, a: 6}, // 5: java.logging
		{tag: TagUtf8, str: "java.logging"},
		{tag: TagUtf8, str: "1.2"},
		{tag: TagPackage, a: 9}, // 8: demo/api
		{tag: TagUtf8, str: "demo/api"},
		{tag: TagPackage, a: 11}, // 10: demo/impl
		{tag: TagUtf8, str: "demo/impl"},
		{tag: TagModule, a: 13}, // 12: demo.app
		{tag: TagUtf8, str: "demo.app"},
		{tag: TagClass, a: 15}, // 14: demo/spi/Service
		{tag: TagUtf8, str: "demo/spi/Service"},
		{tag: TagClass, a: 17}, // 16: demo/impl/ServiceImpl
		{tag: TagUtf8, str: "demo/impl/ServiceImpl"},
	}
	mod := []byte{
		0, 3, // module_index
		0, 0x0020, // ACC_OPEN
		0, 7, // version "1.2"
		0, 1, // requires
		0, 5, 0, 0x0020, 0, 0,
		0, 2, // exports
		0, 8, 0, 0, 0, 1, 0, 12,
		0, 11, 0x10, 0, 0, 0,
		0, 1, // opens
		0, 10, 0, 0, 0, 0,
		0, 1, // uses
		0, 14,
		0, 1, // provides
		0, 14, 0, 1, 0, 16,
	}
	var attrs []byte
	attrs = appendU2(attrs, 1) // attribute count
	attrs = appendU2(attrs, 2) // "Module"
	attrs = appendU4(attrs, uint32(len(mod)))
	attrs = append(attrs, mod...)

	var raw []byte
	raw = append(raw, 0xCA, 0xFE, 0xBA, 0xBE)
	raw = appendU2(raw, 0)
	raw = appendU2(raw, 53)
	raw = appendU2(raw, uint16(len(pool)))
	for i := 1; i < len(pool); i++ {
		e := pool[i]
		raw = append(raw, e.tag)
		switch e.tag {
		case TagUtf8:
			raw = appendU2(raw, uint16(len(e.str)))
			raw = append(raw, e.str...)
		case TagModule, TagPackage, TagClass:
			raw = appendU2(raw, e.a)
		}
	}
	raw = appendU2(raw, AccModule)
	raw = appendU2(raw, 1) // this_class -> module-info
	raw = appendU2(raw, 0) // super_class
	raw = appendU2(raw, 0) // interfaces
	raw = appendU2(raw, 0) // fields
	raw = appendU2(raw, 0) // methods
	raw = append(raw, attrs...)

	c, err := Parse(raw)
	if err != nil {
		t.Fatalf("Parse: %v", err)
	}
	if !c.IsModule() || c.Module == nil {
		t.Fatal("missing Module attribute")
	}
	m := c.Module
	if m.Name != "demo.mod" || m.Flags != 0x0020 || m.Version != "1.2" {
		t.Fatalf("module header = %+v", m)
	}
	if len(m.Requires) != 1 || m.Requires[0].Module != "java.logging" || m.Requires[0].Flags != 0x0020 {
		t.Fatalf("requires = %+v", m.Requires)
	}
	if len(m.Exports) != 2 || m.Exports[0].Package != "demo/api" || len(m.Exports[0].To) != 1 ||
		m.Exports[0].To[0] != "demo.app" || m.Exports[1].Flags != 0x1000 {
		t.Fatalf("exports = %+v", m.Exports)
	}
	if len(m.Opens) != 1 || m.Opens[0].Package != "demo/impl" {
		t.Fatalf("opens = %+v", m.Opens)
	}
	if len(m.Uses) != 1 || m.Uses[0] != "demo/spi/Service" {
		t.Fatalf("uses = %+v", m.Uses)
	}
	if len(m.Provides) != 1 || m.Provides[0].Service != "demo/spi/Service" ||
		len(m.Provides[0].Providers) != 1 || m.Provides[0].Providers[0] != "demo/impl/ServiceImpl" {
		t.Fatalf("provides = %+v", m.Provides)
	}
}

func appendU2(b []byte, v uint16) []byte { return append(b, byte(v>>8), byte(v)) }
func appendU4(b []byte, v uint32) []byte {
	return append(b, byte(v>>24), byte(v>>16), byte(v>>8), byte(v))
}
