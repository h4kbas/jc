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
	Dirs     []string
	Jars     []*zip.Reader
	JarPaths []string
	cache    map[string]*classfile.Class
	jarFiles map[string]*zip.File
	raw      map[string][]byte
	// Modules discovered from --module-path and modular inputs.
	Modules      map[string]*moduleLocation
	ClassModules map[string]string
	InputModules []string
	scannedMods  map[string]bool
}

// NewLoader opens every classpath entry.
func NewLoader(paths []string) (*Loader, error) {
	l := &Loader{cache: map[string]*classfile.Class{}, raw: map[string][]byte{},
		Modules: map[string]*moduleLocation{}, ClassModules: map[string]string{},
		scannedMods: map[string]bool{}}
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
		l.JarPaths = append(l.JarPaths, p)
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
	if l.jarFiles == nil {
		l.jarFiles = map[string]*zip.File{}
		for _, zr := range l.Jars {
			for _, f := range zr.File {
				if f.FileInfo().IsDir() {
					continue
				}
				if _, exists := l.jarFiles[f.Name]; !exists {
					l.jarFiles[f.Name] = f
				}
			}
		}
	}
	if f := l.jarFiles[file]; f != nil {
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
	return nil, fmt.Errorf("not on classpath")
}

// RawBytes returns the class-file bytes for a resolved classpath class.
func (l *Loader) RawBytes(name string) ([]byte, bool) {
	b, ok := l.raw[name]
	return b, ok
}

// ClassNames lists every compiled class file available on the classpath.
func (l *Loader) ClassNames() []string {
	seen := map[string]bool{}
	var out []string
	addFile := func(rel string) {
		rel = strings.TrimSuffix(rel, ".class")
		name := strings.TrimPrefix(filepath.ToSlash(rel), "/")
		if name == "" || name == "module-info" || strings.HasPrefix(name, "META-INF/") {
			return
		}
		if !seen[name] {
			seen[name] = true
			out = append(out, name)
		}
	}
	for _, d := range l.Dirs {
		_ = filepath.Walk(d, func(p string, info os.FileInfo, err error) error {
			if err != nil || info == nil || info.IsDir() || !strings.HasSuffix(p, ".class") {
				return nil
			}
			rel, err := filepath.Rel(d, p)
			if err == nil {
				addFile(rel)
			}
			return nil
		})
	}
	for _, zr := range l.Jars {
		for _, f := range zr.File {
			if !f.FileInfo().IsDir() && strings.HasSuffix(f.Name, ".class") {
				addFile(f.Name)
			}
		}
	}
	sort.Strings(out)
	return out
}

// Resource is one non-class file found on the classpath.
type Resource struct {
	Name string
	Data []byte
	URL  string
}

func fileURLForPath(p string) string {
	abs, err := filepath.Abs(p)
	if err != nil {
		abs = p
	}
	abs = filepath.ToSlash(abs)
	if strings.HasPrefix(abs, "/") {
		return "file:" + abs
	}
	return "file:///" + abs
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
			out = append(out, Resource{Name: name, Data: data, URL: fileURLForPath(p)})
			return nil
		})
		if err != nil {
			return nil, err
		}
	}
	for i, zr := range l.Jars {
		jarPath := ""
		if i < len(l.JarPaths) {
			jarPath = fileURLForPath(l.JarPaths[i])
		}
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
			u := ""
			if jarPath != "" {
				u = "jar:" + jarPath + "!/" + f.Name
			}
			out = append(out, Resource{Name: f.Name, Data: data, URL: u})
		}
	}
	return out, nil
}

// JarManifestAttr reads one main-section attribute from a jar manifest,
// unfolding continuation lines. Attribute names are matched case-insensitively.
func JarManifestAttr(path, attr string) (string, error) {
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
		text := strings.ReplaceAll(string(data), "\r\n", "\n")
		text = strings.ReplaceAll(text, "\r", "\n")
		var lines []string
		for _, raw := range strings.Split(text, "\n") {
			if strings.HasPrefix(raw, " ") && len(lines) > 0 {
				lines[len(lines)-1] += raw[1:]
				continue
			}
			lines = append(lines, raw)
		}
		for _, line := range lines {
			if line == "" {
				break // end of main section
			}
			idx := strings.IndexByte(line, ':')
			if idx <= 0 {
				continue
			}
			if strings.EqualFold(strings.TrimSpace(line[:idx]), attr) {
				return strings.TrimSpace(line[idx+1:]), nil
			}
		}
	}
	return "", fmt.Errorf("jar has no %s", attr)
}

// JarMainClass reads the Main-Class attribute of a jar manifest.
func JarMainClass(path string) (string, error) {
	v, err := JarManifestAttr(path, "Main-Class")
	if err != nil {
		return "", err
	}
	return strings.ReplaceAll(v, ".", "/"), nil
}
