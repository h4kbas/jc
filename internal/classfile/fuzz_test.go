package classfile

import (
	"os"
	"path/filepath"
	"testing"
)

// FuzzParse feeds arbitrary bytes to the class-file parser. Truncated or
// corrupt input must produce an error, never a panic.
func FuzzParse(f *testing.F) {
	if data, err := os.ReadFile(filepath.Join("testdata", "Hello.class")); err == nil {
		f.Add(data)
		for _, n := range []int{0, 4, 8, 16, 32, len(data) / 2} {
			if n <= len(data) {
				f.Add(data[:n])
			}
		}
	}
	f.Add([]byte{0xCA, 0xFE, 0xBA, 0xBE})
	f.Add([]byte{0xCA, 0xFE, 0xBA, 0xBE, 0, 0, 0, 52})
	f.Add([]byte{})
	f.Fuzz(func(t *testing.T, data []byte) {
		c, err := Parse(data)
		if err != nil || c == nil {
			return
		}
		_ = c.IsInterface()
		_ = c.IsPublic()
		_, _ = c.Attr("Code")
		for _, m := range c.Methods {
			_ = m.Name
			if m.Code != nil {
				_, _ = Decode(m.Code.Bytes)
			}
		}
		for _, fl := range c.Fields {
			_ = fl.Constant
		}
		if len(c.Bootstraps) > 0 {
			_ = c.Bootstrap(0)
		}
	})
}
