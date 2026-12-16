package compile

import (
	"archive/zip"
	"bufio"
	"bytes"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"sort"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/llvm"
)

// moduleLocation is one module found on the module path or among modular
// inputs. Descriptor is nil for automatic modules.
type moduleLocation struct {
	Name       string
	Descriptor *classfile.ModuleInfo
	Automatic  bool
	Dir        string
	Jar        *zip.Reader
	JarPath    string
	MainClass  string // internal name, may be empty
	Classes    []string
	Packages   []string // dotted package names
}

func dottedModule(s string) string { return s }
func dottedPackage(internal string) string {
	return strings.ReplaceAll(strings.TrimSuffix(internal, "/"), "/", ".")
}
func internalClass(dotted string) string { return strings.ReplaceAll(dotted, ".", "/") }
func dottedClass(internal string) string { return strings.ReplaceAll(internal, "/", ".") }

func (l *Loader) hasDir(path string) bool {
	want, _ := filepath.Abs(path)
	for _, d := range l.Dirs {
		if got, err := filepath.Abs(d); err == nil && got == want {
			return true
		}
	}
	return false
}

func (l *Loader) hasJar(path string) bool {
	want, _ := filepath.Abs(path)
	for _, p := range l.JarPaths {
		if got, err := filepath.Abs(p); err == nil && got == want {
			return true
		}
	}
	return false
}

// AddModulePath scans --module-path entries and makes their classes resolvable.
func (l *Loader) AddModulePath(paths []string) error {
	for _, p := range paths {
		if p == "" {
			continue
		}
		if err := l.scanModulePathEntry(p, false); err != nil {
			return fmt.Errorf("module path %s: %w", p, err)
		}
	}
	return nil
}

// RegisterInput scans one input path (directory or jar) and records it as a
// modular input when it contains a module-info.class.
func (l *Loader) RegisterInput(path string) error {
	st, err := os.Stat(path)
	if err != nil {
		return err
	}
	if st.IsDir() {
		if _, err := os.Stat(filepath.Join(path, "module-info.class")); err == nil {
			return l.scanModulePathEntry(path, true)
		}
		return nil
	}
	if strings.HasSuffix(path, ".jar") || strings.HasSuffix(path, ".jmod") {
		if _, err := os.Stat(path); err == nil {
			if hasZipEntry(path, "module-info.class") {
				return l.scanModulePathEntry(path, true)
			}
		}
	}
	return nil
}

func hasZipEntry(path, name string) bool {
	zr, err := zip.OpenReader(path)
	if err != nil {
		return false
	}
	defer zr.Close()
	for _, f := range zr.File {
		if f.Name == name {
			return true
		}
	}
	return false
}

func readZipEntry(zr *zip.Reader, name string) ([]byte, bool) {
	for _, f := range zr.File {
		if f.Name != name {
			continue
		}
		rc, err := f.Open()
		if err != nil {
			return nil, false
		}
		data, err := io.ReadAll(rc)
		rc.Close()
		if err != nil {
			return nil, false
		}
		return data, true
	}
	return nil, false
}

func manifestValue(data []byte, key string) string {
	sc := bufio.NewScanner(bytes.NewReader(data))
	prefix := strings.ToLower(key) + ":"
	var out strings.Builder
	cont := false
	for sc.Scan() {
		line := strings.TrimSuffix(sc.Text(), "\r")
		if cont && len(line) > 0 && line[0] == ' ' {
			out.WriteString(strings.TrimSpace(line))
			continue
		}
		cont = false
		lower := strings.ToLower(line)
		if strings.HasPrefix(lower, prefix) {
			out.Reset()
			out.WriteString(strings.TrimSpace(line[len(prefix):]))
			cont = true
		}
	}
	return out.String()
}

// automaticModuleName derives the automatic module name from a jar or
// directory filename following the java.lang.module.ModuleFinder rules.
func automaticModuleName(path string) string {
	base := filepath.Base(path)
	base = strings.TrimSuffix(base, ".jar")
	base = strings.TrimSuffix(base, ".jmod")
	// Strip a trailing version beginning with a digit part.
	for i := 0; i < len(base)-1; i++ {
		if base[i] != '-' {
			continue
		}
		next := base[i+1]
		if next >= '0' && next <= '9' {
			base = base[:i]
			break
		}
	}
	var sb strings.Builder
	lastDot := true
	for _, r := range base {
		ok := r == '_' || (r >= 'a' && r <= 'z') || (r >= 'A' && r <= 'Z') || (r >= '0' && r <= '9')
		if ok {
			sb.WriteRune(r)
			lastDot = false
		} else if !lastDot {
			sb.WriteByte('.')
			lastDot = true
		}
	}
	name := strings.Trim(sb.String(), ".")
	if name == "" {
		name = "automatic"
	}
	return name
}

func packagesFromClasses(classes []string) []string {
	seen := map[string]bool{}
	var out []string
	for _, c := range classes {
		pkg := ""
		if i := strings.LastIndexByte(c, '/'); i >= 0 {
			pkg = dottedPackage(c[:i])
		}
		if pkg != "" && !seen[pkg] {
			seen[pkg] = true
			out = append(out, pkg)
		}
	}
	sort.Strings(out)
	return out
}

func modulePackagesFromDescriptor(m *classfile.ModuleInfo, classes []string) []string {
	seen := map[string]bool{}
	var out []string
	add := func(p string) {
		p = strings.ReplaceAll(strings.TrimSuffix(p, "/"), "/", ".")
		if p != "" && !seen[p] {
			seen[p] = true
			out = append(out, p)
		}
	}
	if m != nil {
		for _, p := range m.Exports {
			add(p.Package)
		}
		for _, p := range m.Opens {
			add(p.Package)
		}
	}
	for _, p := range packagesFromClasses(classes) {
		add(p)
	}
	sort.Strings(out)
	return out
}

func (l *Loader) recordModuleLoc(loc *moduleLocation) {
	if loc == nil || loc.Name == "" {
		return
	}
	if _, exists := l.Modules[loc.Name]; !exists {
		l.Modules[loc.Name] = loc
	}
	for _, c := range loc.Classes {
		if _, ok := l.ClassModules[c]; !ok {
			l.ClassModules[c] = loc.Name
		}
	}
}

func (l *Loader) scanModulePathEntry(path string, input bool) error {
	abs, _ := filepath.Abs(path)
	key := abs
	if l.scannedMods == nil {
		l.scannedMods = map[string]bool{}
	}
	st, err := os.Stat(path)
	if err != nil {
		return err
	}
	if st.IsDir() {
		// A directory with module-info.class is one exploded module.
		if data, err := os.ReadFile(filepath.Join(path, "module-info.class")); err == nil {
			cf, err := classfile.Parse(data)
			if err != nil {
				return err
			}
			if cf.Module == nil {
				return fmt.Errorf("module-info.class has no Module attribute")
			}
			classes := scanDirClasses(path)
			loc := &moduleLocation{Name: dottedModule(cf.Module.Name), Descriptor: cf.Module,
				Dir: path, Classes: classes, Packages: modulePackagesFromDescriptor(cf.Module, classes)}
			if cf.ModuleMainClass != "" {
				loc.MainClass = cf.ModuleMainClass
			}
			if !l.hasDir(path) {
				l.Dirs = append(l.Dirs, path)
			}
			if !l.scannedMods[key] {
				l.scannedMods[key] = true
				l.recordModuleLoc(loc)
				if input {
					l.InputModules = append(l.InputModules, loc.Name)
				}
			}
			return nil
		}
		// Otherwise it may be a directory of modules. Recurse into immediate
		// child modules (jars or exploded directories).
		entries, err := os.ReadDir(path)
		if err != nil {
			return err
		}
		found := false
		for _, e := range entries {
			if e.IsDir() {
				if _, err := os.Stat(filepath.Join(path, e.Name(), "module-info.class")); err == nil {
					if err := l.scanModulePathEntry(filepath.Join(path, e.Name()), input); err != nil {
						return err
					}
					found = true
				}
				continue
			}
			name := e.Name()
			if strings.HasSuffix(name, ".jar") || strings.HasSuffix(name, ".jmod") {
				if err := l.scanModulePathEntry(filepath.Join(path, name), input); err != nil {
					return err
				}
				found = true
			}
		}
		if found {
			return nil
		}
		// Treat a plain directory of classes as an automatic module only on
		// the module path; classpath/input directories stay unnamed.
		if !input {
			classes := scanDirClasses(path)
			if len(classes) > 0 {
				loc := &moduleLocation{Name: automaticModuleName(path), Automatic: true,
					Dir: path, Classes: classes, Packages: packagesFromClasses(classes)}
				if !l.hasDir(path) {
					l.Dirs = append(l.Dirs, path)
				}
				if !l.scannedMods[key] {
					l.scannedMods[key] = true
					l.recordModuleLoc(loc)
				}
				return nil
			}
		}
		return nil
	}

	// Jar or JMOD file.
	if l.scannedMods[key] {
		if input {
			for _, m := range l.Modules {
				if m.JarPath != "" {
					if a, _ := filepath.Abs(m.JarPath); a == key {
						if !containsString(l.InputModules, m.Name) {
							l.InputModules = append(l.InputModules, m.Name)
						}
					}
				}
			}
		}
		return nil
	}
	if strings.HasSuffix(strings.ToLower(path), ".jmod") {
		return fmt.Errorf("JMOD module path entries are not supported; use jars or exploded modules")
	}
	zr, err := zip.OpenReader(path)
	if err != nil {
		return err
	}
	classes, packages, moduleInfo, mainAttr := scanJarClasses(zr)
	loc := &moduleLocation{Jar: &zr.Reader, JarPath: path, Classes: classes}
	if moduleInfo != nil {
		loc.Name = dottedModule(moduleInfo.Name)
		loc.Descriptor = moduleInfo
		loc.Packages = modulePackagesFromDescriptor(moduleInfo, classes)
		if moduleInfo.MainClass != "" {
			loc.MainClass = moduleInfo.MainClass
		}
	} else {
		name := ""
		if manifest, ok := readZipEntry(&zr.Reader, "META-INF/MANIFEST.MF"); ok {
			name = manifestValue(manifest, "Automatic-Module-Name")
			if mainAttr == "" {
				mainAttr = manifestValue(manifest, "Main-Class")
			}
		}
		if name == "" {
			name = automaticModuleName(path)
		}
		loc.Name = name
		loc.Automatic = true
		loc.Packages = packages
		if mainAttr != "" {
			loc.MainClass = strings.ReplaceAll(mainAttr, ".", "/")
		}
	}
	if !l.hasJar(path) {
		l.Jars = append(l.Jars, &zr.Reader)
		l.JarPaths = append(l.JarPaths, path)
	}
	l.scannedMods[key] = true
	l.recordModuleLoc(loc)
	if input {
		l.InputModules = append(l.InputModules, loc.Name)
	}
	return nil
}

func containsString(s []string, v string) bool {
	for _, x := range s {
		if x == v {
			return true
		}
	}
	return false
}

func scanDirClasses(dir string) []string {
	var out []string
	_ = filepath.Walk(dir, func(p string, info os.FileInfo, err error) error {
		if err != nil || info == nil || info.IsDir() || !strings.HasSuffix(p, ".class") {
			return nil
		}
		rel, err := filepath.Rel(dir, p)
		if err != nil {
			return nil
		}
		name := strings.TrimSuffix(filepath.ToSlash(rel), ".class")
		if name == "module-info" || strings.HasPrefix(name, "META-INF/") {
			return nil
		}
		out = append(out, name)
		return nil
	})
	sort.Strings(out)
	return out
}

func scanJarClasses(zr *zip.ReadCloser) (classes, packages []string, mod *classfile.ModuleInfo, mainAttr string) {
	if data, ok := readZipEntry(&zr.Reader, "module-info.class"); ok {
		if cf, err := classfile.Parse(data); err == nil && cf.Module != nil {
			mod = cf.Module
		}
	}
	mainAttr = manifestValue(mustZipEntry(&zr.Reader, "META-INF/MANIFEST.MF"), "Main-Class")
	seen := map[string]bool{}
	for _, f := range zr.File {
		if f.FileInfo().IsDir() || !strings.HasSuffix(f.Name, ".class") {
			continue
		}
		name := strings.TrimSuffix(f.Name, ".class")
		if name == "module-info" || strings.HasPrefix(name, "META-INF/") {
			continue
		}
		if !seen[name] {
			seen[name] = true
			classes = append(classes, name)
		}
	}
	sort.Strings(classes)
	packages = packagesFromClasses(classes)
	return
}

func mustZipEntry(zr *zip.Reader, name string) []byte {
	d, _ := readZipEntry(zr, name)
	return d
}

// ---------- World module graph and metadata ----------

// RuntimeModule is one resolved module descriptor plus its readability graph.
type RuntimeModule struct {
	Name      string
	Version   string
	Flags     uint16
	Automatic bool
	JDK       bool
	Requires  []RuntimeModuleRequire
	Exports   []RuntimeModuleExport
	Opens     []RuntimeModuleExport
	Uses      []string // dotted class names
	Provides  []RuntimeModuleProvide
	Packages  []string // dotted package names
	MainClass string   // dotted class name
	Reads     []string // dotted module names
	Boot      bool     // resolved into the boot layer
}

type RuntimeModuleRequire struct {
	Module  string
	Flags   uint16
	Version string
}

type RuntimeModuleExport struct {
	Package string
	Flags   uint16
	To      []string
}

type RuntimeModuleProvide struct {
	Service   string
	Providers []string
}

// jdkModuleForPackage maps a package (internal slash form) to a standard JDK
// module. Only loaded packages are advertised, but this gives useful module
// identity for the common platform APIs.
func jdkModuleForPackage(pkg string) string {
	switch {
	case pkg == "java/lang/module" || strings.HasPrefix(pkg, "java/lang/module/"):
		return "java.base"
	case strings.HasPrefix(pkg, "java/sql/"):
		return "java.sql"
	case strings.HasPrefix(pkg, "java/awt/"), strings.HasPrefix(pkg, "javax/swing/"),
		strings.HasPrefix(pkg, "javax/accessibility/"), strings.HasPrefix(pkg, "javax/imageio/"),
		strings.HasPrefix(pkg, "javax/print/"), strings.HasPrefix(pkg, "javax/sound/"):
		return "java.desktop"
	case strings.HasPrefix(pkg, "java/xml/"), strings.HasPrefix(pkg, "javax/xml/"),
		strings.HasPrefix(pkg, "org/w3c/dom/"), strings.HasPrefix(pkg, "org/xml/sax/"):
		return "java.xml"
	case strings.HasPrefix(pkg, "javax/management/"), strings.HasPrefix(pkg, "java/lang/management/"):
		return "java.management"
	case strings.HasPrefix(pkg, "javax/naming/"):
		return "java.naming"
	case strings.HasPrefix(pkg, "javax/script/"):
		return "java.scripting"
	case strings.HasPrefix(pkg, "java/util/logging/"):
		return "java.logging"
	case strings.HasPrefix(pkg, "javax/crypto/"), strings.HasPrefix(pkg, "javax/net/ssl/"),
		strings.HasPrefix(pkg, "java/security/cert/"):
		return "java.base"
	case strings.HasPrefix(pkg, "java/net/http/"):
		return "java.net.http"
	case strings.HasPrefix(pkg, "javax/sql/"):
		return "java.sql"
	case strings.HasPrefix(pkg, "javax/transaction/"):
		return "java.transaction.xa"
	case strings.HasPrefix(pkg, "java/rmi/"), strings.HasPrefix(pkg, "javax/rmi/"):
		return "java.rmi"
	case strings.HasPrefix(pkg, "java/util/jar/") || strings.HasPrefix(pkg, "java/util/zip/") ||
		strings.HasPrefix(pkg, "javax/instrument/") || strings.HasPrefix(pkg, "java/lang/instrument/"):
		if strings.HasPrefix(pkg, "java/lang/instrument/") {
			return "java.instrument"
		}
		return "java.base"
	case strings.HasPrefix(pkg, "java/time/"), strings.HasPrefix(pkg, "java/text/"),
		strings.HasPrefix(pkg, "java/math/"), strings.HasPrefix(pkg, "java/security/"),
		strings.HasPrefix(pkg, "java/io/"), strings.HasPrefix(pkg, "java/nio/"),
		strings.HasPrefix(pkg, "java/net/"), strings.HasPrefix(pkg, "java/util/"),
		strings.HasPrefix(pkg, "java/lang/"), strings.HasPrefix(pkg, "java/util/concurrent/"),
		strings.HasPrefix(pkg, "java/util/function/"), strings.HasPrefix(pkg, "java/util/stream/"),
		strings.HasPrefix(pkg, "java/util/regex/"), strings.HasPrefix(pkg, "sun/"),
		strings.HasPrefix(pkg, "com/sun/") || pkg == "java":
		return "java.base"
	}
	return "java.base"
}

func isJDKModuleName(name string) bool {
	return strings.HasPrefix(name, "java.") || strings.HasPrefix(name, "jdk.")
}

func (w *World) ensureJDKModule(name string) *RuntimeModule {
	if w.Modules == nil {
		w.Modules = map[string]*RuntimeModule{}
	}
	if m, ok := w.Modules[name]; ok {
		return m
	}
	flags := uint16(0)
	req := []RuntimeModuleRequire{}
	if name != "java.base" {
		req = append(req, RuntimeModuleRequire{Module: "java.base", Flags: classfile.AccMandated})
	}
	m := &RuntimeModule{Name: name, JDK: true, Flags: flags, Requires: req, Reads: []string{name, "java.base"}, Boot: true}
	w.Modules[name] = m
	return m
}

func (w *World) runtimeModuleFromLocation(loc *moduleLocation, boot bool) *RuntimeModule {
	rt := &RuntimeModule{Name: loc.Name, Automatic: loc.Automatic, Boot: boot, Packages: append([]string{}, loc.Packages...)}
	if loc.Descriptor != nil {
		rt.Version = loc.Descriptor.Version
		rt.Flags = loc.Descriptor.Flags
		for _, r := range loc.Descriptor.Requires {
			rt.Requires = append(rt.Requires, RuntimeModuleRequire{Module: r.Module, Flags: r.Flags, Version: r.Version})
		}
		for _, e := range loc.Descriptor.Exports {
			rt.Exports = append(rt.Exports, RuntimeModuleExport{Package: dottedPackage(e.Package), Flags: e.Flags, To: append([]string{}, e.To...)})
		}
		for _, o := range loc.Descriptor.Opens {
			rt.Opens = append(rt.Opens, RuntimeModuleExport{Package: dottedPackage(o.Package), Flags: o.Flags, To: append([]string{}, o.To...)})
		}
		for _, u := range loc.Descriptor.Uses {
			rt.Uses = append(rt.Uses, dottedClass(u))
		}
		for _, p := range loc.Descriptor.Provides {
			prov := RuntimeModuleProvide{Service: dottedClass(p.Service)}
			for _, impl := range p.Providers {
				prov.Providers = append(prov.Providers, dottedClass(impl))
			}
			rt.Provides = append(rt.Provides, prov)
		}
	} else if loc.Automatic {
		rt.Requires = append(rt.Requires, RuntimeModuleRequire{Module: "java.base", Flags: classfile.AccMandated})
	}
	if loc.MainClass != "" {
		rt.MainClass = dottedClass(loc.MainClass)
	}
	pkgSeen := map[string]bool{}
	for _, p := range rt.Packages {
		pkgSeen[p] = true
	}
	for _, e := range rt.Exports {
		if !pkgSeen[e.Package] {
			pkgSeen[e.Package] = true
			rt.Packages = append(rt.Packages, e.Package)
		}
	}
	for _, o := range rt.Opens {
		if !pkgSeen[o.Package] {
			pkgSeen[o.Package] = true
			rt.Packages = append(rt.Packages, o.Package)
		}
	}
	sort.Strings(rt.Packages)
	return rt
}

func (w *World) resolveModules() error {
	if w.Modules == nil {
		w.Modules = map[string]*RuntimeModule{}
	}
	w.ensureJDKModule("java.base")
	roots := append([]string{}, w.ModuleRoots...)
	if len(roots) == 0 && len(w.Loader.InputModules) > 0 && w.ModuleRoots == nil {
		roots = append(roots, w.Loader.InputModules...)
	}
	adds := append([]string{}, w.AddModules...)
	for _, add := range adds {
		if add == "ALL-MODULE-PATH" {
			for name := range w.Loader.Modules {
				roots = append(roots, name)
			}
			continue
		}
		for _, part := range strings.Split(add, ",") {
			part = strings.TrimSpace(part)
			if part != "" {
				roots = append(roots, part)
			}
		}
	}
	// De-duplicate roots and resolve requires closure.
	var queue []string
	seen := map[string]bool{}
	addModule := func(name string, requiredBy string) error {
		if name == "" || seen[name] {
			return nil
		}
		loc, ok := w.Loader.Modules[name]
		if !ok {
			if isJDKModuleName(name) {
				w.ensureJDKModule(name)
				seen[name] = true
				w.ModuleOrder = append(w.ModuleOrder, name)
				return nil
			}
			if requiredBy != "" {
				return fmt.Errorf("module %s not found, required by %s", name, requiredBy)
			}
			return fmt.Errorf("module not found: %s", name)
		}
		seen[name] = true
		rt := w.runtimeModuleFromLocation(loc, true)
		w.Modules[name] = rt
		w.ModuleOrder = append(w.ModuleOrder, name)
		queue = append(queue, name)
		return nil
	}
	for _, r := range roots {
		if err := addModule(r, ""); err != nil {
			return err
		}
	}
	for len(queue) > 0 {
		name := queue[0]
		queue = queue[1:]
		rt := w.Modules[name]
		for _, req := range rt.Requires {
			if req.Module == "java.base" {
				w.ensureJDKModule("java.base")
				seen["java.base"] = true
				if !containsString(w.ModuleOrder, "java.base") {
					w.ModuleOrder = append(w.ModuleOrder, "java.base")
				}
				continue
			}
			if _, ok := w.Loader.Modules[req.Module]; !ok {
				if isJDKModuleName(req.Module) {
					w.ensureJDKModule(req.Module)
					if !seen[req.Module] {
						seen[req.Module] = true
						w.ModuleOrder = append(w.ModuleOrder, req.Module)
					}
					continue
				}
				if req.Flags&classfile.AccStaticPhase != 0 {
					continue
				}
				return fmt.Errorf("module %s not found, required by %s", req.Module, name)
			}
			if !seen[req.Module] {
				if err := addModule(req.Module, name); err != nil {
					return err
				}
			}
		}
	}
	// java.base is always resolved in the boot layer.
	if !seen["java.base"] {
		w.ensureJDKModule("java.base")
		w.ModuleOrder = append([]string{"java.base"}, w.ModuleOrder...)
	}
	// Keep unresolved module-path modules as available metadata (boot=false)
	// so ModuleFinder/Configuration can resolve them into custom layers.
	var avail []string
	for name := range w.Loader.Modules {
		if _, ok := w.Modules[name]; !ok {
			avail = append(avail, name)
		}
	}
	sort.Strings(avail)
	for _, name := range avail {
		loc := w.Loader.Modules[name]
		rt := w.runtimeModuleFromLocation(loc, false)
		w.Modules[name] = rt
		w.ModuleOrder = append(w.ModuleOrder, name)
	}
	w.finalizeThisModuleReads()
	return nil
}

func (w *World) finalizeThisModuleReads() {
	// Recompute readability after the module set is known.
	resolved := map[string]bool{}
	for _, name := range w.ModuleOrder {
		resolved[name] = true
	}
	for _, name := range w.ModuleOrder {
		m := w.Modules[name]
		if m == nil {
			continue
		}
		read := map[string]bool{name: true}
		if resolved["java.base"] {
			read["java.base"] = true
		}
		if m.Automatic {
			for other := range resolved {
				read[other] = true
			}
		}
		// A module reads the modules it requires, plus the modules that its
		// required modules re-export via `requires transitive`.
		exportedSeen := map[string]bool{}
		var addExported func(mod string)
		addExported = func(mod string) {
			t := w.Modules[mod]
			if t == nil {
				return
			}
			for _, req := range t.Requires {
				if req.Flags&classfile.AccTransitive == 0 || !resolved[req.Module] {
					continue
				}
				read[req.Module] = true
				if !exportedSeen[req.Module] {
					exportedSeen[req.Module] = true
					addExported(req.Module)
				}
			}
		}
		t := w.Modules[name]
		if t != nil {
			for _, req := range t.Requires {
				if resolved[req.Module] {
					read[req.Module] = true
					addExported(req.Module)
				}
			}
		}
		m.Reads = m.Reads[:0]
		for target := range read {
			m.Reads = append(m.Reads, target)
		}
		sort.Strings(m.Reads)
	}
}

// finalizeModules fills in JDK package ownership and class->module bindings
// after the class closure is loaded.
func (w *World) finalizeModules() {
	if w.Modules == nil {
		return
	}
	// Ensure every loaded class has a module binding.
	if w.ClassModule == nil {
		w.ClassModule = map[string]string{}
	}
	// Collect packages per JDK module from loaded classes.
	pkgSeen := map[string]map[string]bool{}
	for name := range w.SelectedClasses() {
		pkg := ""
		if i := strings.LastIndexByte(name, '/'); i >= 0 {
			pkg = dottedPackage(name[:i])
		}
		mod := ""
		if m, ok := w.Loader.ClassModules[name]; ok {
			if _, resolved := w.Modules[m]; resolved {
				mod = m
			}
		}
		if mod == "" && (strings.HasPrefix(name, "java/") || strings.HasPrefix(name, "javax/") ||
			strings.HasPrefix(name, "jdk/") || strings.HasPrefix(name, "sun/") ||
			strings.HasPrefix(name, "com/sun/") || strings.HasPrefix(name, "org/w3c/") ||
			strings.HasPrefix(name, "org/xml/")) {
			mod = jdkModuleForPackage(name)
			w.ensureJDKModule(mod)
			if !containsString(w.ModuleOrder, mod) {
				w.ModuleOrder = append(w.ModuleOrder, mod)
			}
		}
		if mod != "" {
			w.ClassModule[name] = mod
			m := w.Modules[mod]
			if m != nil && pkg != "" {
				if !containsString(m.Packages, pkg) {
					m.Packages = append(m.Packages, pkg)
				}
				if pkgSeen[mod] == nil {
					pkgSeen[mod] = map[string]bool{}
				}
				pkgSeen[mod][pkg] = true
			}
		}
	}
	for _, m := range w.Modules {
		sort.Strings(m.Packages)
		if m.JDK {
			have := map[string]bool{}
			for _, e := range m.Exports {
				have[e.Package] = true
			}
			for _, pkg := range m.Packages {
				if have[pkg] || strings.HasPrefix(pkg, "jdk.internal.") ||
					strings.HasPrefix(pkg, "sun.") || strings.HasPrefix(pkg, "com.sun.") {
					continue
				}
				m.Exports = append(m.Exports, RuntimeModuleExport{Package: pkg})
				have[pkg] = true
			}
		}
		// Automatic modules implicitly read all resolved modules.
		if m.Automatic {
			for _, other := range w.ModuleOrder {
				if !containsString(m.Reads, other) {
					m.Reads = append(m.Reads, other)
				}
			}
			sort.Strings(m.Reads)
		}
	}
	w.applyModuleOverrides()
	w.finalizeThisModuleReads()
}

func splitAddSpecs(raw []string) []string {
	var out []string
	for _, r := range raw {
		var cur string
		for _, part := range strings.Split(r, ",") {
			part = strings.TrimSpace(part)
			if part == "" {
				continue
			}
			if eq := strings.IndexByte(part, '='); eq > 0 && strings.Contains(part[:eq], "/") {
				if cur != "" {
					out = append(out, cur)
				}
				cur = part
			} else if cur != "" {
				cur += "," + part
			}
		}
		if cur != "" {
			out = append(out, cur)
		}
	}
	return out
}

func (w *World) applyModuleOverrides() {
	apply := func(specs []string, open bool) {
		for _, spec := range splitAddSpecs(specs) {
			eq := strings.IndexByte(spec, '=')
			if eq <= 0 {
				continue
			}
			left := strings.TrimSpace(spec[:eq])
			slash := strings.IndexByte(left, '/')
			if slash <= 0 {
				continue
			}
			modName := left[:slash]
			pkg := strings.ReplaceAll(left[slash+1:], "/", ".")
			mod := w.Modules[modName]
			if mod == nil {
				continue
			}
			var targets []string
			for _, t := range strings.Split(spec[eq+1:], ",") {
				t = strings.TrimSpace(t)
				if t != "" {
					targets = append(targets, t)
				}
			}
			e := RuntimeModuleExport{Package: pkg, To: targets}
			if open {
				mod.Opens = append(mod.Opens, e)
			} else {
				mod.Exports = append(mod.Exports, e)
			}
			seen := false
			for _, p := range mod.Packages {
				if p == pkg {
					seen = true
					break
				}
			}
			if !seen {
				mod.Packages = append(mod.Packages, pkg)
				sort.Strings(mod.Packages)
			}
		}
	}
	apply(w.AddExports, false)
	apply(w.AddOpens, true)
}

func (w *World) SelectedClasses() map[string]bool {
	out := map[string]bool{}
	for _, n := range w.Order {
		out[n] = true
	}
	return out
}

// EmitModuleMeta emits the resolved module descriptors, readability graph and
// class-to-module bindings as compact runtime metadata.
func (w *World) EmitModuleMeta(m *llvm.Module) (string, int, string, int) {
	order := append([]string{}, w.ModuleOrder...)
	seen := map[string]bool{}
	var uniq []string
	for _, name := range order {
		if name == "" || seen[name] {
			continue
		}
		if _, ok := w.Modules[name]; !ok {
			continue
		}
		seen[name] = true
		uniq = append(uniq, name)
	}
	var extra []string
	for name := range w.Modules {
		if !seen[name] {
			extra = append(extra, name)
		}
	}
	sort.Strings(extra)
	uniq = append(uniq, extra...)
	sort.Strings(uniq)
	if len(uniq) == 0 {
		return "", 0, "", 0
	}
	idx := map[string]int{}
	for i, name := range uniq {
		idx[name] = i
	}
	var refs []string
	for i, name := range uniq {
		mod := w.Modules[name]
		var sb strings.Builder
		version := mod.Version
		mainClass := mod.MainClass
		auto := 0
		if mod.Automatic {
			auto = 1
		}
		jdk := 0
		if mod.JDK {
			jdk = 1
		}
		boot := 0
		if mod.Boot {
			boot = 1
		}
		fmt.Fprintf(&sb, "M\t%s\t%s\t%d\t%d\t%s\t%d\t%d\n", mod.Name, version, mod.Flags, auto, mainClass, jdk, boot)
		for _, r := range mod.Requires {
			fmt.Fprintf(&sb, "R\t%s\t%d\t%s\n", r.Module, r.Flags, r.Version)
		}
		for _, e := range mod.Exports {
			fmt.Fprintf(&sb, "E\t%s\t%d\t%s\n", e.Package, e.Flags, strings.Join(e.To, ","))
		}
		for _, o := range mod.Opens {
			fmt.Fprintf(&sb, "O\t%s\t%d\t%s\n", o.Package, o.Flags, strings.Join(o.To, ","))
		}
		for _, u := range mod.Uses {
			fmt.Fprintf(&sb, "U\t%s\n", u)
		}
		for _, p := range mod.Provides {
			fmt.Fprintf(&sb, "P\t%s\t%s\n", p.Service, strings.Join(p.Providers, ","))
		}
		for _, pkg := range mod.Packages {
			fmt.Fprintf(&sb, "K\t%s\n", pkg)
		}
		for _, read := range mod.Reads {
			if read == name {
				continue
			}
			if _, ok := idx[read]; ok {
				fmt.Fprintf(&sb, "D\t%s\n", read)
			}
		}
		sym := fmt.Sprintf("@jc_modmeta.%d", i)
		m.AddGlobal(fmt.Sprintf("%s = private unnamed_addr constant %s", sym, cStringLit(sb.String())))
		refs = append(refs, "ptr "+sym)
	}
	metaSym := "@jc_modules_meta"
	m.AddGlobal(fmt.Sprintf("%s = internal global [%d x ptr] [%s]", metaSym, len(refs), strings.Join(refs, ", ")))

	var bindings []string
	modOf := func(name string) int {
		if mod, ok := w.ClassModule[name]; ok {
			if i, ok := idx[mod]; ok {
				return i
			}
		}
		return -1
	}
	for _, name := range w.Order {
		bi := modOf(name)
		bindings = append(bindings, fmt.Sprintf("%%jc_class_module { ptr @%s, i32 %d, i32 0 }", classSym(name), bi))
	}
	bindSym := "@jc_class_modules"
	m.AddGlobal(fmt.Sprintf("%s = internal global [%d x %%jc_class_module] [%s]", bindSym, len(bindings), strings.Join(bindings, ", ")))
	return metaSym, len(refs), bindSym, len(bindings)
}
