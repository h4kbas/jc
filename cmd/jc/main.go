// Command jc compiles Java class files to native binaries through LLVM.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"sort"
	"strconv"
	"strings"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/compile"
)

func main() {
	if len(os.Args) < 2 {
		usage()
		os.Exit(2)
	}
	switch os.Args[1] {
	case "build":
		if err := build(os.Args[2:]); err != nil {
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(1)
		}
	case "run":
		out, args, err := run(os.Args[2:])
		if err != nil {
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(1)
		}
		cmd := exec.Command(out, args...)
		cmd.Stdin, cmd.Stdout, cmd.Stderr = os.Stdin, os.Stdout, os.Stderr
		if err := cmd.Run(); err != nil {
			if ee, ok := err.(*exec.ExitError); ok {
				os.Exit(ee.ExitCode())
			}
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(1)
		}
	case "bundle":
		if err := bundle(os.Args[2:]); err != nil {
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(1)
		}
	case "runtime":
		if err := buildRuntime(os.Args[2:]); err != nil {
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(1)
		}
	case "targets":
		targets()
	case "version":
		fmt.Println("jc 0.1.0")
	case "help", "-h", "--help":
		usage()
	default:
		usage()
		os.Exit(2)
	}
}

func usage() {
	fmt.Fprintln(os.Stderr, `jc - Java to native compiler

usage:
  jc build [flags] <input>
  jc run   [flags] <input> [-- program args]
  jc bundle [flags] <app.jar>
  jc runtime [flags] [triple]
  jc targets
  jc version

input: .java file, .class file, .jar or a directory of .class files

flags:
  -o <path>        output binary (default: input base name)
  -main <class>    entry class when the input is ambiguous
  -cp <path>       extra classpath entries (separated by : )
  -target <triple> target triple (default: host)
  -release <n>     javac --release level (default: 8)
  -enable-preview  pass --enable-preview to javac
  -O <level>       llc optimization level (default: 2)
  -runtime-lib <p> use a prebuilt libjc.a instead of building one

bundle flags:
  -o <dir>         output directory (required)
  -main <class>    entry class when the jar has no Main-Class
  -emit-ir         keep the generated .ll file
  -S               keep the assembly next to the binary
  -v               verbose command output`)
}

// bundle packages a jar with a trimmed JVM runtime. This is the escape hatch
// for applications outside the native subset: the result is self-contained but
// runs on a bundled HotSpot, not on jc's native runtime.
func bundle(args []string) error {
	fs := flag.NewFlagSet("bundle", flag.ContinueOnError)
	out := fs.String("o", "", "output directory")
	mainClass := fs.String("main", "", "entry class")
	if err := fs.Parse(args); err != nil {
		return err
	}
	if *out == "" || fs.NArg() != 1 {
		return fmt.Errorf("usage: jc bundle -o <dir> [-main <class>] <app.jar>")
	}
	jarPath := fs.Arg(0)
	if !strings.HasSuffix(jarPath, ".jar") {
		return fmt.Errorf("bundle input must be a jar")
	}
	if st, err := os.Stat(jarPath); err != nil || st.IsDir() {
		return fmt.Errorf("jar not found: %s", jarPath)
	}
	main := strings.ReplaceAll(*mainClass, ".", "/")
	if main == "" {
		m, err := compile.JarMainClass(jarPath)
		if err != nil {
			return fmt.Errorf("%v; pass -main <class>", err)
		}
		main = m
	}
	if st, err := os.Stat(*out); err == nil {
		entries, _ := os.ReadDir(*out)
		if st.IsDir() && len(entries) > 0 {
			return fmt.Errorf("output directory %s is not empty", *out)
		}
	}
	if err := os.MkdirAll(*out, 0o755); err != nil {
		return err
	}
	jlink, err := findJDKTool("jlink")
	if err != nil {
		return err
	}
	appJar := filepath.Join(*out, "app.jar")
	if err := copyFile(jarPath, appJar); err != nil {
		return err
	}
	runtimeDir := filepath.Join(*out, "runtime")
	modules := "java.se,jdk.unsupported,jdk.crypto.ec,jdk.zipfs,jdk.management,jdk.naming.dns,jdk.localedata,jdk.charsets"
	cmd := exec.Command(jlink, "--output", runtimeDir, "--add-modules", modules,
		"--strip-debug", "--no-header-files", "--no-man-pages", "--compress=zip-6")
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	if err := cmd.Run(); err != nil {
		return fmt.Errorf("jlink: %w (a JDK with jmods is required)", err)
	}
	launcher := fmt.Sprintf("#!/bin/sh\ndir=$(CDPATH= cd -- \"$(dirname -- \"$0\")\" && pwd)\nexec \"$dir/runtime/bin/java\" -cp \"$dir/app.jar\" %s \"$@\"\n", strings.ReplaceAll(main, "/", "."))
	runPath := filepath.Join(*out, "run")
	if err := os.WriteFile(runPath, []byte(launcher), 0o755); err != nil {
		return err
	}
	bat := fmt.Sprintf("@echo off\r\nset dir=%%~dp0\r\n\"%%dir%%runtime\\bin\\java.exe\" -cp \"%%dir%%app.jar\" %s %%*\r\n", strings.ReplaceAll(main, "/", "."))
	if err := os.WriteFile(filepath.Join(*out, "run.bat"), []byte(bat), 0o644); err != nil {
		return err
	}
	size := dirSize(*out)
	fmt.Printf("bundled %s -> %s (%s, main %s)\n", jarPath, *out, humanSize(size), strings.ReplaceAll(main, "/", "."))
	return nil
}

func findJDKTool(name string) (string, error) {
	if p, err := exec.LookPath(name); err == nil {
		return p, nil
	}
	if jh := os.Getenv("JAVA_HOME"); jh != "" {
		cand := filepath.Join(jh, "bin", name)
		if _, err := os.Stat(cand); err == nil {
			return cand, nil
		}
	}
	if javac, err := exec.LookPath("javac"); err == nil {
		cand := filepath.Join(filepath.Dir(javac), name)
		if _, err := os.Stat(cand); err == nil {
			return cand, nil
		}
	}
	return "", fmt.Errorf("%s not found (a full JDK is required)", name)
}

func copyFile(src, dst string) error {
	in, err := os.Open(src)
	if err != nil {
		return err
	}
	defer in.Close()
	out, err := os.Create(dst)
	if err != nil {
		return err
	}
	if _, err := io.Copy(out, in); err != nil {
		out.Close()
		return err
	}
	return out.Close()
}

func dirSize(dir string) int64 {
	var total int64
	filepath.Walk(dir, func(_ string, info os.FileInfo, err error) error {
		if err == nil && !info.IsDir() {
			total += info.Size()
		}
		return nil
	})
	return total
}

func humanSize(n int64) string {
	const unit = 1024
	if n < unit {
		return fmt.Sprintf("%d B", n)
	}
	div, exp := int64(unit), 0
	for m := n / unit; m >= unit; m /= unit {
		div *= unit
		exp++
	}
	return fmt.Sprintf("%.1f %cB", float64(n)/float64(div), "KMGTPE"[exp])
}

func buildRuntime(args []string) error {
	o, rest, err := parseFlags(args)
	if err != nil {
		return err
	}
	triple := o.target
	if triple == "" {
		triple = hostTriple()
	}
	if len(rest) > 0 {
		triple = rest[0]
	}
	t, ok := lookupTarget(triple)
	if !ok {
		return fmt.Errorf("unknown target %q (see `jc targets`)", triple)
	}
	lib, err := ensureRuntimeLib(o, t)
	if err != nil {
		return err
	}
	fmt.Println(lib)
	return nil
}

func targets() {
	for _, t := range targetList {
		fmt.Printf("%-28s zig:%-22s gc:%v\n", t.Triple, t.Zig, t.GC)
	}
}

type target struct {
	Triple string
	Zig    string
	GC     bool
}

var targetList = []target{
	{Triple: "arm64-apple-macosx11.0.0", Zig: "aarch64-macos", GC: true},
	{Triple: "x86_64-apple-macosx10.15.0", Zig: "x86_64-macos", GC: true},
	{Triple: "x86_64-unknown-linux-gnu", Zig: "x86_64-linux-gnu"},
	{Triple: "aarch64-unknown-linux-gnu", Zig: "aarch64-linux-gnu"},
	{Triple: "x86_64-pc-windows-gnu", Zig: "x86_64-windows-gnu"},
	{Triple: "aarch64-pc-windows-gnu", Zig: "aarch64-windows-gnu"},
	{Triple: "x86_64-unknown-linux-musl", Zig: "x86_64-linux-musl"},
	{Triple: "aarch64-unknown-linux-musl", Zig: "aarch64-linux-musl"},
	{Triple: "x86_64-unknown-freebsd", Zig: "x86_64-freebsd"},
	{Triple: "riscv64-unknown-linux-gnu", Zig: "riscv64-linux-gnu"},
	{Triple: "powerpc64le-unknown-linux-gnu", Zig: "powerpc64le-linux-gnu"},
}

func hostTriple() string {
	switch runtime.GOOS + "/" + runtime.GOARCH {
	case "darwin/arm64":
		return "arm64-apple-macosx11.0.0"
	case "darwin/amd64":
		return "x86_64-apple-macosx10.15.0"
	case "linux/amd64":
		return "x86_64-unknown-linux-gnu"
	case "linux/arm64":
		return "aarch64-unknown-linux-gnu"
	}
	return ""
}

type options struct {
	out        string
	main       string
	cp         string
	target     string
	release    string
	enablePrev bool
	opt        string
	runtimeLib string
	emitIR     bool
	asm        bool
	verbose    bool
}

func parseFlags(args []string) (*options, []string, error) {
	o := &options{}
	fs := flag.NewFlagSet("jc", flag.ContinueOnError)
	fs.StringVar(&o.out, "o", "", "output")
	fs.StringVar(&o.main, "main", "", "main class")
	fs.StringVar(&o.cp, "cp", "", "classpath")
	fs.StringVar(&o.target, "target", "", "target triple")
	fs.StringVar(&o.release, "release", "8", "javac release")
	fs.BoolVar(&o.enablePrev, "enable-preview", false, "javac --enable-preview")
	fs.StringVar(&o.opt, "O", "2", "llc -O level")
	fs.StringVar(&o.runtimeLib, "runtime-lib", "", "use this prebuilt libjc.a")
	fs.BoolVar(&o.emitIR, "emit-ir", false, "keep IR")
	fs.BoolVar(&o.asm, "S", false, "keep assembly")
	fs.BoolVar(&o.verbose, "v", false, "verbose")
	if err := fs.Parse(args); err != nil {
		return nil, nil, err
	}
	return o, fs.Args(), nil
}

func run(args []string) (string, []string, error) {
	var progArgs []string
	for i, a := range args {
		if a == "--" {
			progArgs = args[i+1:]
			args = args[:i]
			break
		}
	}
	o, rest, err := parseFlags(args)
	if err != nil {
		return "", nil, err
	}
	if len(rest) == 0 {
		return "", nil, fmt.Errorf("no input file")
	}
	if o.out == "" {
		o.out = strings.TrimSuffix(filepath.Base(rest[0]), filepath.Ext(rest[0]))
	}
	if err := buildInput(o, rest); err != nil {
		return "", nil, err
	}
	return o.out, progArgs, nil
}

func build(args []string) error {
	o, rest, err := parseFlags(args)
	if err != nil {
		return err
	}
	if len(rest) == 0 {
		return fmt.Errorf("no input file")
	}
	if o.out == "" {
		o.out = strings.TrimSuffix(filepath.Base(rest[0]), filepath.Ext(rest[0]))
	}
	return buildInput(o, rest)
}

func buildInput(o *options, inputs []string) error {
	var cleanup func()
	classPath := splitPath(o.cp)
	for _, in := range inputs {
		st, err := os.Stat(in)
		if err != nil {
			return err
		}
		switch {
		case st.IsDir():
			classPath = append(classPath, in)
		case strings.HasSuffix(in, ".java"):
			dir, err := compileJava(o, inputs)
			if err != nil {
				return err
			}
			cleanup = func() { os.RemoveAll(dir) }
			classPath = append(classPath, dir)
		case strings.HasSuffix(in, ".jar"):
			classPath = append(classPath, in)
		case strings.HasSuffix(in, ".class"):
			classPath = append(classPath, filepath.Dir(in))
		default:
			return fmt.Errorf("unsupported input %s", in)
		}
	}
	if cleanup != nil {
		defer cleanup()
	}

	loader, err := compile.NewLoader(classPath)
	if err != nil {
		return err
	}
	mainClass := ""
	switch {
	case o.main != "":
		mainClass = strings.ReplaceAll(o.main, ".", "/")
	default:
		mainClass, err = findMain(loader, classPath, inputs)
		if err != nil {
			return err
		}
	}
	if mainClass == "" {
		return fmt.Errorf("no main class found; pass -main <class>")
	}

	w := compile.NewWorld(loader)
	if err := w.Load(mainClass); err != nil {
		return err
	}
	entry := w.MainClassInfo.Methods["main([Ljava/lang/String;)V"]
	if entry == nil {
		return fmt.Errorf("%s has no main(String[]) method", mainClass)
	}
	if err := w.Reachable(entry); err != nil {
		return err
	}
	mod, err := w.Compile(mainClass)
	if err != nil {
		return err
	}
	tgt := o.target
	if tgt == "" {
		tgt = hostTriple()
		if tgt == "" {
			return fmt.Errorf("unsupported host platform %s/%s", runtime.GOOS, runtime.GOARCH)
		}
	}
	t, ok := lookupTarget(tgt)
	if !ok {
		return fmt.Errorf("unknown target %q (see `jc targets`)", tgt)
	}

	irPath := strings.TrimSuffix(o.out, filepath.Ext(o.out)) + ".ll"
	if err := os.WriteFile(irPath, []byte(mod.String()), 0o644); err != nil {
		return err
	}
	objPath := strings.TrimSuffix(o.out, filepath.Ext(o.out)) + ".o"
	llc, err := findLLC()
	if err != nil {
		return err
	}
	llcArgs := []string{"-O=" + o.opt, "-filetype=obj", "-mtriple=" + t.Triple, "-o", objPath}
	llcArgs = append(llcArgs, targetLLCFlags(t)...)
	llcArgs = append(llcArgs, irPath)
	runCmd(o, llc, llcArgs...)
	rtLib := o.runtimeLib
	if rtLib == "" {
		rtLib, err = ensureRuntimeLib(o, t)
		if err != nil {
			return err
		}
	}
	link(o, t, []string{objPath, rtLib}, o.out)
	if !o.emitIR {
		os.Remove(irPath)
	}
	if !o.asm {
		os.Remove(objPath)
	}
	fmt.Println("built", o.out)
	return nil
}

func lookupTarget(triple string) (target, bool) {
	for _, t := range targetList {
		if t.Triple == triple {
			return t, true
		}
	}
	return target{}, false
}

func compileJava(o *options, files []string) (string, error) {
	javac, err := exec.LookPath("javac")
	if err != nil {
		if jh := os.Getenv("JAVA_HOME"); jh != "" {
			cand := filepath.Join(jh, "bin", "javac")
			if _, e := os.Stat(cand); e == nil {
				javac = cand
			}
		}
	}
	if javac == "" {
		return "", fmt.Errorf("javac not found (install a JDK or use .class/.jar input)")
	}
	dir, err := os.MkdirTemp("", "jc-classes-")
	if err != nil {
		return "", err
	}
	args := []string{"-d", dir, "--release", o.release, "-Xlint:-options"}
	if o.enablePrev {
		args = append(args, "--enable-preview")
	}
	if o.cp != "" {
		args = append(args, "-cp", strings.Join(append(splitPath(o.cp), dir), string(os.PathListSeparator)))
	}
	args = append(args, files...)
	cmd := exec.Command(javac, args...)
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	if err := cmd.Run(); err != nil {
		os.RemoveAll(dir)
		return "", fmt.Errorf("javac: %w", err)
	}
	return dir, nil
}

func splitPath(p string) []string {
	if p == "" {
		return nil
	}
	var out []string
	for _, part := range strings.Split(p, string(os.PathListSeparator)) {
		if part != "" {
			out = append(out, part)
		}
	}
	return out
}

// findMain scans the classpath for a class with a main(String[]) method.
func findMain(l *compile.Loader, classPath []string, inputs []string) (string, error) {
	var candidates []string
	seen := map[string]bool{}
	check := func(name string) {
		if seen[name] {
			return
		}
		seen[name] = true
		cf, err := l.Resolve(name)
		if err != nil {
			return
		}
		if m := cf.Method("main", "([Ljava/lang/String;)V"); m != nil && m.AccessFlags&classfile.AccStatic != 0 {
			candidates = append(candidates, name)
		}
	}
	addFile := func(path string) {
		ext := filepath.Ext(path)
		if ext == ".class" {
			data, err := os.ReadFile(path)
			if err != nil {
				return
			}
			cf, err := classfile.Parse(data)
			if err != nil {
				return
			}
			check(cf.Name)
			return
		}
		if ext == ".jar" {
			if name, err := compile.JarMainClass(path); err == nil {
				check(name)
			}
		}
	}
	for _, in := range inputs {
		st, err := os.Stat(in)
		if err != nil {
			return "", err
		}
		if st.IsDir() {
			filepath.Walk(in, func(p string, info os.FileInfo, err error) error {
				if err == nil && !info.IsDir() && strings.HasSuffix(p, ".class") {
					addFile(p)
				}
				return nil
			})
			continue
		}
		if strings.HasSuffix(in, ".java") {
			// Compiled classes live in the temporary directory: scan it.
			continue
		}
		addFile(in)
	}
	// For .java inputs, scan classpath dirs produced by javac.
	for _, dir := range classPath {
		st, err := os.Stat(dir)
		if err != nil || !st.IsDir() {
			continue
		}
		filepath.Walk(dir, func(p string, info os.FileInfo, err error) error {
			if err == nil && !info.IsDir() && strings.HasSuffix(p, ".class") {
				addFile(p)
			}
			return nil
		})
	}
	if len(candidates) == 1 {
		return candidates[0], nil
	}
	if len(candidates) == 0 {
		return "", fmt.Errorf("no public static void main(String[]) found")
	}
	return "", fmt.Errorf("multiple main classes found (%s); pass -main", strings.Join(candidates, ", "))
}

func findLLC() (string, error) {
	if p, err := exec.LookPath("llc"); err == nil {
		return p, nil
	}
	// Homebrew keeps LLVM keg-only: search for llc binaries.
	matches, _ := filepath.Glob("/opt/homebrew/opt/llvm*/bin/llc")
	if len(matches) > 0 {
		return matches[len(matches)-1], nil
	}
	matches, _ = filepath.Glob("/usr/local/opt/llvm*/bin/llc")
	if len(matches) > 0 {
		return matches[len(matches)-1], nil
	}
	if p, err := exec.LookPath("llc-22"); err == nil {
		return p, nil
	}
	return "", fmt.Errorf("llc not found: install LLVM (brew install llvm)")
}

func runtimePaths() (dir string) {
	_, file, _, _ := runtime.Caller(0)
	return filepath.Join(filepath.Dir(filepath.Dir(filepath.Dir(file))), "runtime")
}

func versionCompare(a, b string) int {
	as, bs := strings.Split(a, "."), strings.Split(b, ".")
	for i := 0; i < len(as) || i < len(bs); i++ {
		av, bv := "", ""
		if i < len(as) {
			av = as[i]
		}
		if i < len(bs) {
			bv = bs[i]
		}
		ai, aerr := strconv.Atoi(av)
		bi, berr := strconv.Atoi(bv)
		if aerr == nil && berr == nil {
			if ai != bi {
				if ai > bi {
					return 1
				}
				return -1
			}
		} else if av != bv {
			if av > bv {
				return 1
			}
			return -1
		}
	}
	return 0
}

func gcPrefix() (inc, lib string) {
	var candidates []string
	if p := os.Getenv("JC_GC_PREFIX"); p != "" {
		candidates = append(candidates, p)
	}
	dataDirs := []string{}
	if d := os.Getenv("MISE_DATA_DIR"); d != "" {
		dataDirs = append(dataDirs, d)
	}
	if home, err := os.UserHomeDir(); err == nil {
		dataDirs = append(dataDirs, filepath.Join(home, ".local", "share", "mise"))
	}
	for _, dir := range dataDirs {
		matches, _ := filepath.Glob(filepath.Join(dir, "installs", "conda-bdw-gc", "*"))
		var versions []string
		for _, m := range matches {
			if fi, err := os.Lstat(m); err == nil && fi.IsDir() {
				versions = append(versions, m)
			}
		}
		sort.Slice(versions, func(i, j int) bool {
			return versionCompare(filepath.Base(versions[i]), filepath.Base(versions[j])) > 0
		})
		candidates = append(candidates, versions...)
	}
	candidates = append(candidates, "/opt/homebrew/opt/bdw-gc", "/usr/local/opt/bdw-gc", "/usr")
	for _, p := range candidates {
		if _, err := os.Stat(filepath.Join(p, "include", "gc.h")); err == nil {
			return "-I" + filepath.Join(p, "include"), filepath.Join(p, "lib")
		}
	}
	return "", ""
}

// repoDir is the checkout root that holds runtime/ and build/.
func repoDir() string { return filepath.Dir(runtimePaths()) }

// findAr locates an llvm-ar (target independent) or the system ar.
func findAr() (string, error) {
	if p, err := exec.LookPath("llvm-ar"); err == nil {
		return p, nil
	}
	if llc, err := findLLC(); err == nil {
		cand := filepath.Join(filepath.Dir(llc), "llvm-ar")
		if _, err := os.Stat(cand); err == nil {
			return cand, nil
		}
	}
	if p, err := exec.LookPath("ar"); err == nil {
		return p, nil
	}
	return "", fmt.Errorf("ar not found: install LLVM")
}

// runtimeSources returns all C sources and headers of the runtime.
func runtimeSources() (srcs, hdrs []string, err error) {
	dir := runtimePaths()
	srcs, err = filepath.Glob(filepath.Join(dir, "*.c"))
	if err != nil {
		return nil, nil, err
	}
	hdrs, _ = filepath.Glob(filepath.Join(dir, "*.h"))
	sort.Strings(srcs)
	sort.Strings(hdrs)
	if len(srcs) == 0 {
		return nil, nil, fmt.Errorf("runtime sources not found in %s", dir)
	}
	return srcs, hdrs, nil
}

// runtimeLibPath is build/lib/<triple>/libjc.a.
func runtimeLibPath(t target) string {
	return filepath.Join(repoDir(), "build", "lib", t.Triple, "libjc.a")
}

// ensureRuntimeLib compiles the runtime into a static archive for the target,
// rebuilding it when any source or header is newer than the archive.
func ensureRuntimeLib(o *options, t target) (string, error) {
	srcs, hdrs, err := runtimeSources()
	if err != nil {
		return "", err
	}
	lib := runtimeLibPath(t)
	fresh := true
	if st, err := os.Stat(lib); err == nil {
		for _, f := range append(append([]string(nil), srcs...), hdrs...) {
			fi, err := os.Stat(f)
			if err != nil || fi.ModTime().After(st.ModTime()) {
				fresh = false
				break
			}
		}
	} else {
		fresh = false
	}
	if fresh {
		return lib, nil
	}
	if err := os.MkdirAll(filepath.Dir(lib), 0o755); err != nil {
		return "", err
	}
	host := t.Triple == hostTriple()
	var cc string
	if host {
		cc = "clang"
		if _, err := exec.LookPath(cc); err != nil {
			return "", fmt.Errorf("clang not found")
		}
	} else {
		cc = "zig"
		if _, err := exec.LookPath(cc); err != nil {
			return "", fmt.Errorf("cross compilation needs zig in PATH")
		}
	}
	objDir := filepath.Join(filepath.Dir(lib), "obj")
	if err := os.MkdirAll(objDir, 0o755); err != nil {
		return "", err
	}
	var objs []string
	for _, src := range srcs {
		obj := filepath.Join(objDir, strings.TrimSuffix(filepath.Base(src), ".c")+".o")
		var args []string
		if host {
			args = []string{"-O2", "-c", src, "-o", obj, "-I" + runtimePaths()}
			if inc, _ := gcPrefix(); inc != "" {
				args = append(args, inc)
			}
		} else {
			args = []string{"cc", "-target", t.Zig, "-O2", "-DJC_NO_GC", "-c", src, "-o", obj, "-I" + runtimePaths()}
		}
		runCmd(o, cc, args...)
		objs = append(objs, obj)
	}
	ar, err := findAr()
	if err != nil {
		return "", err
	}
	runCmd(o, ar, append([]string{"rcs", lib}, objs...)...)
	if o.verbose {
		fmt.Fprintln(os.Stderr, "runtime library:", lib)
	}
	return lib, nil
}

func link(o *options, t target, objs []string, out string) {
	host := t.Triple == hostTriple()
	extra := windowsLinkFlags(t)
	if host {
		linkOut := out
		linkDir := ""
		if runtime.GOOS == "darwin" {
			// Apple ld64 hashes the output leaf filename into LC_UUID and uses
			// it as the ad-hoc code-signing identifier. Link to a stable leaf
			// in a temporary sibling directory, pin the signing identifier with
			// -install_name, then rename into place. -no_uuid is not an option:
			// modern dyld refuses binaries without LC_UUID.
			dir, err := os.MkdirTemp(filepath.Dir(out), ".jc-link-")
			if err != nil {
				fmt.Fprintf(os.Stderr, "jc: %v\n", err)
				os.Exit(1)
			}
			linkDir = dir
			defer os.RemoveAll(linkDir)
			linkOut = filepath.Join(linkDir, "jc")
		}
		args := append(append([]string(nil), objs...), "-o", linkOut)
		if runtime.GOOS == "linux" {
			args = append(args, "-no-pie")
		}
		if runtime.GOOS == "darwin" {
			args = append(args, "-Wl,-install_name,jc")
		}
		if _, lib := gcPrefix(); lib != "" {
			args = append(args, "-L"+lib, "-lgc")
			if lib != "/usr/lib" && lib != "/usr/local/lib" {
				args = append(args, "-Wl,-rpath,"+lib)
			}
		}
		args = append(args, extra...)
		args = append(args, "-lm")
		runCmd(o, "clang", args...)
		if linkDir != "" {
			if err := os.Rename(linkOut, out); err != nil {
				fmt.Fprintf(os.Stderr, "jc: %v\n", err)
				os.Exit(1)
			}
		}
		return
	}
	args := append(append([]string{"cc", "-target", t.Zig}, objs...), "-o", out)
	args = append(args, extra...)
	runCmd(o, "zig", args...)
}

// targetLLCFlags adds backend flags some targets need to match the system ABI.
func targetLLCFlags(t target) []string {
	if strings.HasPrefix(t.Triple, "riscv64") {
		// llc defaults RISC-V to the soft-float ABI; zig's sysroot is lp64d.
		return []string{"-mattr=+m,+a,+f,+d,+c", "-target-abi=lp64d"}
	}
	return nil
}

// windowsLinkFlags links the Winsock library for windows targets.
func windowsLinkFlags(t target) []string {
	if strings.Contains(t.Triple, "windows") {
		return []string{"-lws2_32"}
	}
	return nil
}

func runCmd(o *options, name string, args ...string) {
	cmd := exec.Command(name, args...)
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	if o.verbose {
		b, _ := json.Marshal(append([]string{name}, args...))
		fmt.Fprintln(os.Stderr, string(b))
	}
	if err := cmd.Run(); err != nil {
		fmt.Fprintf(os.Stderr, "jc: %s failed: %v\n", name, err)
		os.Exit(1)
	}
}
