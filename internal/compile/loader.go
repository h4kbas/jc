package compile

import (
	"archive/zip"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
)

// Loader resolves JVM internal class names against a classpath.
type Loader struct {
	Dirs  []string
	Jars  []*zip.Reader
	cache map[string]*classfile.Class
	raw   map[string][]byte
}

// NewLoader opens every classpath entry.
func NewLoader(paths []string) (*Loader, error) {
	l := &Loader{cache: map[string]*classfile.Class{}, raw: map[string][]byte{}}
	for _, p := range paths {
		st, err := os.Stat(p)
		if err != nil {
			return nil, fmt.Errorf("classpath %s: %w", p, err)
		}
		if st.IsDir() {
			l.Dirs = append(l.Dirs, p)
			continue
		}
		zr, err := zip.OpenReader(p)
		if err != nil {
			return nil, fmt.Errorf("classpath %s: %w", p, err)
		}
		l.Jars = append(l.Jars, &zr.Reader)
	}
	return l, nil
}

// Resolve loads a class by internal name.
func (l *Loader) Resolve(name string) (*classfile.Class, error) {
	if c, ok := l.cache[name]; ok {
		return c, nil
	}
	file := name + ".class"
	for _, d := range l.Dirs {
		data, err := os.ReadFile(filepath.Join(d, filepath.FromSlash(file)))
		if err == nil {
			c, err := classfile.Parse(data)
			if err != nil {
				return nil, err
			}
			l.cache[name] = c
			l.raw[name] = data
			return c, nil
		}
	}
	for _, zr := range l.Jars {
		for _, f := range zr.File {
			if f.Name != file {
				continue
			}
			rc, err := f.Open()
			if err != nil {
				return nil, err
			}
			data, err := io.ReadAll(rc)
			rc.Close()
			if err != nil {
				return nil, err
			}
			c, err := classfile.Parse(data)
			if err != nil {
				return nil, err
			}
			l.cache[name] = c
			l.raw[name] = data
			return c, nil
		}
	}
	return nil, fmt.Errorf("not on classpath")
}

// RawBytes returns the class-file bytes for a resolved classpath class.
func (l *Loader) RawBytes(name string) ([]byte, bool) {
	b, ok := l.raw[name]
	return b, ok
}

// ClassNames lists every class file in the classpath entries. It is only used
// when a program calls Unsafe.defineClass, so classes that are referenced only
// through runtime-supplied bytes are still part of the compiled world.
func (l *Loader) ClassNames() []string {
	seen := map[string]bool{}
	for _, d := range l.Dirs {
		_ = filepath.Walk(d, func(p string, info os.FileInfo, err error) error {
			if err != nil || info == nil || info.IsDir() || !strings.HasSuffix(p, ".class") {
				return nil
			}
			rel, err := filepath.Rel(d, p)
			if err != nil {
				return nil
			}
			name := strings.TrimSuffix(filepath.ToSlash(rel), ".class")
			if name == "module-info" || strings.HasPrefix(name, "META-INF/") {
				return nil
			}
			seen[name] = true
			return nil
		})
	}
	for _, zr := range l.Jars {
		for _, f := range zr.File {
			if f.FileInfo().IsDir() || !strings.HasSuffix(f.Name, ".class") {
				continue
			}
			name := strings.TrimSuffix(f.Name, ".class")
			if name == "module-info" || strings.HasPrefix(name, "META-INF/") {
				continue
			}
			seen[name] = true
		}
	}
	out := make([]string, 0, len(seen))
	for name := range seen {
		out = append(out, name)
	}
	sort.Strings(out)
	return out
}

// Resource is one non-class file found on the classpath.
type Resource struct {
	Name string
	Data []byte
}

// Resources collects non-class resources from every classpath entry.
func (l *Loader) Resources() ([]Resource, error) {
	seen := map[string]bool{}
	var out []Resource
	for _, d := range l.Dirs {
		err := filepath.Walk(d, func(p string, info os.FileInfo, err error) error {
			if err != nil || info == nil || info.IsDir() {
				return nil
			}
			if strings.HasSuffix(p, ".class") {
				return nil
			}
			rel, err := filepath.Rel(d, p)
			if err != nil {
				return nil
			}
			name := filepath.ToSlash(rel)
			if seen[name] {
				return nil
			}
			data, err := os.ReadFile(p)
			if err != nil {
				return nil
			}
			seen[name] = true
			out = append(out, Resource{Name: name, Data: data})
			return nil
		})
		if err != nil {
			return nil, err
		}
	}
	for _, zr := range l.Jars {
		for _, f := range zr.File {
			if f.FileInfo().IsDir() || strings.HasSuffix(f.Name, ".class") {
				continue
			}
			if seen[f.Name] {
				continue
			}
			rc, err := f.Open()
			if err != nil {
				continue
			}
			data, err := io.ReadAll(rc)
			rc.Close()
			if err != nil {
				continue
			}
			seen[f.Name] = true
			out = append(out, Resource{Name: f.Name, Data: data})
		}
	}
	return out, nil
}

// JarMainClass reads the Main-Class attribute of a jar manifest.
func JarMainClass(path string) (string, error) {
	zr, err := zip.OpenReader(path)
	if err != nil {
		return "", err
	}
	defer zr.Close()
	for _, f := range zr.File {
		if !strings.EqualFold(f.Name, "META-INF/MANIFEST.MF") {
			continue
		}
		rc, err := f.Open()
		if err != nil {
			return "", err
		}
		data, err := io.ReadAll(rc)
		rc.Close()
		if err != nil {
			return "", err
		}
		for _, line := range strings.Split(string(data), "\n") {
			line = strings.TrimRight(line, "\r")
			if strings.HasPrefix(line, "Main-Class:") {
				return strings.ReplaceAll(strings.TrimSpace(strings.TrimPrefix(line, "Main-Class:")), ".", "/"), nil
			}
		}
	}
	return "", fmt.Errorf("jar has no Main-Class")
}
