// Command jc compiles Java class files to native binaries through LLVM.
package main

import (
	"encoding/json"
	"errors"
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
	"sync"
	"time"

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
	case "check":
		supported, err := checkInput(os.Args[2:])
		if err != nil {
			if errors.Is(err, errCheckTimedOut) {
				os.Exit(124)
			}
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(2)
		}
		if !supported {
			os.Exit(1)
		}
	case "bundle":
		if err := bundle(os.Args[2:]); err != nil {
			fmt.Fprintln(os.Stderr, "jc:", err)
			os.Exit(1)
		}
	case "jcmd":
		os.Exit(runJcmd(os.Args[2:]))
	case "jmap":
		os.Exit(runJmap(os.Args[2:]))
	case "jstack":
		os.Exit(runJstack(os.Args[2:]))
	case "jstat":
		os.Exit(runJstat(os.Args[2:]))
	case "jps":
		os.Exit(runJps(os.Args[2:]))
	case "jar":
		os.Exit(runJar(os.Args[2:]))
	case "javap":
		os.Exit(runJavap(os.Args[2:]))
	case "jdeps":
		os.Exit(runJdeps(os.Args[2:]))
	case "jshell":
		os.Exit(runJshell(os.Args[2:]))
	case "jfr":
		os.Exit(runJfr(os.Args[2:]))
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
  jc check [flags] <input>
  jc bundle [flags] <app.jar>
  jc runtime [flags] [triple]
  jc jcmd [-l] <pid> [command [arguments]]
  jc jmap [-histo[:live]|-heap|-clstats|-dump:[live,]format=b,file=<file>] <pid>
  jc jstack [-l] <pid>
  jc jstat [-class|-gc|-gcutil|-compiler] <pid>
  jc jps [-l]
  jc jar {c|t|x|u}[fvmM0] <jarfile> [files]
  jc javap [-c] [-p] [-s] [-cp <path>] <class>...
  jc jdeps [-s] [-v] <jar|class|dir>...
  jc jshell [args...]
  jc jfr [summary <file> | args...]
  jc targets
  jc version

input: .java file, .class file, .jar or a directory of .class files

flags:
  -o <path>        output binary (default: input base name)
  -main <class>    entry class when the input is ambiguous
  -cp <path>       extra classpath entries (separated by : )
  -javaagent <jar>[=opts] attach a java agent before main (repeatable)
  -agentpath <path>[=opts] load a native JVMTI agent library (repeatable)
  -agentlib <name>[=opts] load a native agent library or jdwp (repeatable)
  -module-path <p> module path entries (separated by : )
  -m <module>      main module, optionally module/class
  -add-modules <m> comma-separated root modules (or ALL-MODULE-PATH)
  -target <triple> target triple (default: host)
  -release <n>     javac --release level (default: 8)
  -enable-preview  pass --enable-preview to javac
  -O <level>       llc optimization level (default: 2)
  -runtime-lib <p> use a prebuilt libjc.a instead of building one
  -static          link a fully static executable (no-GC runtime)
  -sysroot <dir>   target sysroot (or JC_SYSROOT / JC_<TARGET>_SYSROOT)
  -lto             link-time optimization across generated IR and the C runtime
  -pgo <mode>      off, generate (instrument; profile written to -pgo-out), auto,
                   or path to a .profdata/.profraw profile to optimize with
  -pgo-out <path>  default profile path baked into a -pgo generate build
                   (default: <output>.profraw)
  -pgo-generate    alias for -pgo generate
  -pgo-use <path>  alias for -pgo <path> (use an existing profile)

check flags:
  -json            print the compatibility report as JSON
  -timeout <sec>   abort after this many seconds and report the timed-out phase
  -reduced         check only the driver-reachable class graph for dense JARs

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
	if err := prepareTargetOptions(o, t); err != nil {
		return err
	}
	lib, err := ensureRuntimeLib(o, t, false)
	if err != nil {
		return err
	}
	fmt.Println(lib)
	return nil
}

func targets() {
	for _, t := range targetList {
		extra := ""
		if t.SysrootEnv != "" {
			extra += " sysroot:" + t.SysrootEnv
		}
		if len(t.Restrictions) > 0 {
			extra += " restrictions:" + strings.Join(t.Restrictions, ",")
		}
		fmt.Printf("%-34s zig:%-24s gc:%v%s\n", t.Triple, t.Zig, t.GC, extra)
	}
}

type target struct {
	Triple          string
	Zig             string
	GC              bool
	Platform        string
	SysrootEnv      string
	RequiresSysroot bool
	Restrictions    []string
}

var targetList = []target{
	{Triple: "arm64-apple-macosx11.0.0", Zig: "aarch64-macos", GC: true, Platform: "darwin"},
	{Triple: "x86_64-apple-macosx10.15.0", Zig: "x86_64-macos", GC: true, Platform: "darwin"},
	{Triple: "x86_64-unknown-linux-gnu", Zig: "x86_64-linux-gnu", Platform: "linux"},
	{Triple: "aarch64-unknown-linux-gnu", Zig: "aarch64-linux-gnu", Platform: "linux"},
	{Triple: "x86_64-pc-windows-gnu", Zig: "x86_64-windows-gnu", Platform: "windows"},
	{Triple: "aarch64-pc-windows-gnu", Zig: "aarch64-windows-gnu", Platform: "windows"},
	{Triple: "x86_64-unknown-linux-musl", Zig: "x86_64-linux-musl", Platform: "linux"},
	{Triple: "aarch64-unknown-linux-musl", Zig: "aarch64-linux-musl", Platform: "linux"},
	{Triple: "x86_64-unknown-freebsd", Zig: "x86_64-freebsd", Platform: "freebsd"},
	{Triple: "riscv64-unknown-linux-gnu", Zig: "riscv64-linux-gnu", Platform: "linux"},
	{Triple: "powerpc64le-unknown-linux-gnu", Zig: "powerpc64le-linux-gnu", Platform: "linux"},
	{Triple: "aarch64-linux-android", Zig: "aarch64-linux-android", Platform: "android", SysrootEnv: "JC_ANDROID_SYSROOT", RequiresSysroot: true,
		Restrictions: []string{"process-sandbox", "load-library-packaged-only", "proc-info-limited"}},
	{Triple: "x86_64-linux-android", Zig: "x86_64-linux-android", Platform: "android", SysrootEnv: "JC_ANDROID_SYSROOT", RequiresSysroot: true,
		Restrictions: []string{"process-sandbox", "load-library-packaged-only", "proc-info-limited"}},
	{Triple: "arm64-apple-ios15.0.0", Zig: "aarch64-ios", Platform: "ios", SysrootEnv: "JC_IOS_SYSROOT", RequiresSysroot: true,
		Restrictions: []string{"no-process-spawn", "no-dynamic-loading", "no-proc-filesystem"}},
	{Triple: "arm64-apple-ios15.0.0-simulator", Zig: "aarch64-ios-simulator", Platform: "ios", SysrootEnv: "JC_IOS_SYSROOT", RequiresSysroot: true,
		Restrictions: []string{"no-process-spawn", "no-dynamic-loading", "no-proc-filesystem"}},
	{Triple: "x86_64-apple-ios15.0.0-simulator", Zig: "x86_64-ios-simulator", Platform: "ios", SysrootEnv: "JC_IOS_SYSROOT", RequiresSysroot: true,
		Restrictions: []string{"no-process-spawn", "no-dynamic-loading", "no-proc-filesystem"}},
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
	out         string
	main        string
	cp          string
	modulePath  string
	module      string
	addModules  string
	addExports  string
	addOpens    string
	target      string
	release     string
	enablePrev  bool
	parameters  bool
	javacArgs   multiFlag
	opt         string
	runtimeLib  string
	static      bool
	sysroot     string
	lto         bool
	pgo         string
	pgoOut      string
	pgoGenerate bool
	pgoUse      string
	json        bool
	timeout     float64
	reduced     bool
	phaseHook   func(string)
	emitIR      bool
	asm         bool
	verbose     bool
	tolerant    bool
	agents      multiFlag
	agentPaths  multiFlag
	agentLibs   multiFlag
	vmOpts      multiFlag
}

type multiFlag []string

func (m *multiFlag) String() string { return strings.Join(*m, ",") }
func (m *multiFlag) Set(v string) error {
	*m = append(*m, v)
	return nil
}

func isVMRuntimeOption(a string) bool {
	return strings.HasPrefix(a, "-XX:") || strings.HasPrefix(a, "-Xlog:") ||
		strings.HasPrefix(a, "-Xmx") || strings.HasPrefix(a, "-Xms")
}

func parseFlags(args []string) (*options, []string, error) {
	var norm []string
	var vmOpts []string
	for _, a := range args {
		if strings.HasPrefix(a, "-javaagent:") {
			norm = append(norm, "-javaagent", a[len("-javaagent:"):])
		} else if strings.HasPrefix(a, "-javaagent=") {
			norm = append(norm, "-javaagent", a[len("-javaagent="):])
		} else if strings.HasPrefix(a, "-agentpath:") {
			norm = append(norm, "-agentpath", a[len("-agentpath:"):])
		} else if strings.HasPrefix(a, "-agentpath=") {
			norm = append(norm, "-agentpath", a[len("-agentpath="):])
		} else if strings.HasPrefix(a, "-agentlib:") {
			norm = append(norm, "-agentlib", a[len("-agentlib:"):])
		} else if strings.HasPrefix(a, "-agentlib=") {
			norm = append(norm, "-agentlib", a[len("-agentlib="):])
		} else if isVMRuntimeOption(a) {
			vmOpts = append(vmOpts, a)
		} else {
			norm = append(norm, a)
		}
	}
	args = norm
	o := &options{vmOpts: vmOpts}
	fs := flag.NewFlagSet("jc", flag.ContinueOnError)
	fs.StringVar(&o.out, "o", "", "output")
	fs.StringVar(&o.main, "main", "", "main class")
	fs.StringVar(&o.cp, "cp", "", "classpath")
	fs.Var(&o.agents, "javaagent", "java agent jar (repeatable)")
	fs.Var(&o.agentPaths, "agentpath", "native JVMTI agent path (repeatable)")
	fs.Var(&o.agentLibs, "agentlib", "native agent library name (repeatable)")
	fs.StringVar(&o.modulePath, "module-path", "", "module path")
	fs.StringVar(&o.modulePath, "modulePath", "", "module path")
	fs.StringVar(&o.module, "m", "", "main module")
	fs.StringVar(&o.module, "module", "", "main module")
	fs.StringVar(&o.addModules, "add-modules", "", "root modules")
	fs.StringVar(&o.addModules, "addModules", "", "root modules")
	fs.StringVar(&o.addExports, "add-exports", "", "additional module exports")
	fs.StringVar(&o.addOpens, "add-opens", "", "additional module opens")
	fs.StringVar(&o.target, "target", "", "target triple")
	fs.StringVar(&o.release, "release", "8", "javac release")
	fs.BoolVar(&o.enablePrev, "enable-preview", false, "javac --enable-preview")
	fs.BoolVar(&o.parameters, "parameters", false, "javac -parameters (keep parameter names for reflection)")
	fs.Var(&o.javacArgs, "javac-arg", "extra javac argument for .java inputs (repeatable)")
	fs.StringVar(&o.opt, "O", "2", "llc -O level")
	fs.StringVar(&o.runtimeLib, "runtime-lib", "", "use this prebuilt libjc.a")
	fs.BoolVar(&o.static, "static", false, "link a fully static executable (no-GC runtime)")
	fs.StringVar(&o.sysroot, "sysroot", "", "target sysroot directory")
	fs.BoolVar(&o.lto, "lto", false, "link-time optimization across IR and runtime")
	fs.BoolVar(&o.lto, "flto", false, "alias for -lto")
	fs.StringVar(&o.pgo, "pgo", "", "PGO mode: off, generate, auto, or profile path")
	fs.StringVar(&o.pgoOut, "pgo-out", "", "default profile path for -pgo generate")
	fs.BoolVar(&o.pgoGenerate, "pgo-generate", false, "alias for -pgo generate")
	fs.StringVar(&o.pgoUse, "pgo-use", "", "alias for -pgo <profile>")
	fs.BoolVar(&o.json, "json", false, "JSON output (check)")
	fs.Float64Var(&o.timeout, "timeout", 0, "abort check after this many seconds and report the timed-out phase")
	fs.BoolVar(&o.reduced, "reduced", false, "check only the driver-reachable class graph (skip optional-jar sweeps and reflection expansion)")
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

type program struct {
	world     *compile.World
	mainClass string
	target    target
	cleanup   func()
}

// loadProgram resolves the input/classpath, loads the class closure and
// computes reachability. It is shared by build and check.
func loadProgram(o *options, inputs []string, check bool) (p *program, err error) {
	var cleanup func()
	defer func() {
		if err != nil && cleanup != nil {
			cleanup()
		}
	}()
	classPath := splitPath(o.cp)
	type parsedAgent struct {
		class      string
		options    string
		hasOptions bool
	}
	var agents []parsedAgent
	for _, spec := range o.agents {
		jar := spec
		options := ""
		hasOptions := false
		if i := strings.IndexByte(spec, '='); i >= 0 {
			jar = spec[:i]
			options = spec[i+1:]
			hasOptions = true
		}
		if !strings.HasSuffix(jar, ".jar") {
			return nil, fmt.Errorf("javaagent requires a jar: %s", jar)
		}
		if st, err := os.Stat(jar); err != nil || st.IsDir() {
			return nil, fmt.Errorf("javaagent jar not found: %s", jar)
		}
		cls, err := compile.JarManifestAttr(jar, "Premain-Class")
		if err != nil {
			return nil, fmt.Errorf("javaagent %s: %w", jar, err)
		}
		cls = strings.ReplaceAll(strings.TrimSpace(cls), ".", "/")
		if cls == "" {
			return nil, fmt.Errorf("javaagent %s has empty Premain-Class", jar)
		}
		classPath = append(classPath, jar)
		agents = append(agents, parsedAgent{class: cls, options: options, hasOptions: hasOptions})
	}
	var inputPaths []string
	compiledJava := false
	for _, in := range inputs {
		st, err := os.Stat(in)
		if err != nil {
			return nil, err
		}
		switch {
		case st.IsDir():
			classPath = append(classPath, in)
			inputPaths = append(inputPaths, in)
		case strings.HasSuffix(in, ".java"):
			if compiledJava {
				continue
			}
			dir, err := compileJava(o, inputs)
			if err != nil {
				return nil, err
			}
			cleanup = func() { os.RemoveAll(dir) }
			classPath = append(classPath, dir)
			inputPaths = append(inputPaths, dir)
			compiledJava = true
		case strings.HasSuffix(in, ".jar"):
			classPath = append(classPath, in)
			inputPaths = append(inputPaths, in)
		case strings.HasSuffix(in, ".class"):
			classPath = append(classPath, filepath.Dir(in))
			inputPaths = append(inputPaths, filepath.Dir(in))
		default:
			return nil, fmt.Errorf("unsupported input %s", in)
		}
	}

	loader, err := compile.NewLoader(classPath)
	if err != nil {
		return nil, err
	}
	if o.modulePath != "" {
		if err := loader.AddModulePath(splitPath(o.modulePath)); err != nil {
			return nil, err
		}
	}
	seenInput := map[string]bool{}
	for _, p := range inputPaths {
		abs, _ := filepath.Abs(p)
		if seenInput[abs] {
			continue
		}
		seenInput[abs] = true
		if err := loader.RegisterInput(p); err != nil {
			return nil, err
		}
	}
	moduleRoots := []string{}
	mainClass := ""
	moduleMain := ""
	if o.module != "" {
		mod, cls := o.module, ""
		if i := strings.IndexByte(mod, '/'); i >= 0 {
			cls = mod[i+1:]
			mod = mod[:i]
		}
		if mod == "" {
			return nil, fmt.Errorf("invalid -m value %q", o.module)
		}
		moduleRoots = append(moduleRoots, mod)
		if cls != "" {
			mainClass = strings.ReplaceAll(cls, ".", "/")
		} else if loc, ok := loader.Modules[mod]; ok && loc.MainClass != "" {
			mainClass = loc.MainClass
		} else {
			moduleMain = mod
		}
	}
	if mainClass == "" && o.main != "" {
		mainClass = strings.ReplaceAll(o.main, ".", "/")
	} else if mainClass == "" && moduleMain != "" {
		mainClass, err = findMainInModule(loader, moduleMain)
		if err != nil {
			return nil, err
		}
	} else if mainClass == "" {
		mainClass, err = findMain(loader, classPath, inputs)
		if err != nil {
			return nil, err
		}
	}
	if mainClass == "" {
		return nil, fmt.Errorf("no main class found; pass -main <class> or -m <module>")
	}
	if len(moduleRoots) == 0 && len(loader.InputModules) > 0 {
		if m, ok := loader.ClassModules[mainClass]; ok && contains(loader.InputModules, m) {
			moduleRoots = append(moduleRoots, m)
		} else if len(loader.InputModules) == 1 {
			moduleRoots = append(moduleRoots, loader.InputModules[0])
		}
	}

	tgt := o.target
	if tgt == "" {
		tgt = hostTriple()
		if tgt == "" {
			return nil, fmt.Errorf("unsupported host platform %s/%s", runtime.GOOS, runtime.GOARCH)
		}
	}
	t, ok := lookupTarget(tgt)
	if !ok {
		return nil, fmt.Errorf("unknown target %q (see `jc targets`)", tgt)
	}

	type parsedNativeAgent struct {
		name, options string
		hasOptions    bool
		isPath        bool
	}
	var nativeAgents []parsedNativeAgent
	parseNative := func(specs []string, isPath bool) {
		for _, spec := range specs {
			name, options := spec, ""
			hasOptions := false
			if i := strings.IndexByte(spec, '='); i >= 0 {
				name, options, hasOptions = spec[:i], spec[i+1:], true
			}
			if name != "" {
				nativeAgents = append(nativeAgents, parsedNativeAgent{name: name, options: options, hasOptions: hasOptions, isPath: isPath})
			}
		}
	}
	parseNative(o.agentPaths, true)
	parseNative(o.agentLibs, false)
	w := compile.NewWorld(loader)
	w.VmOptions = append([]string(nil), o.vmOpts...)
	for _, a := range agents {
		w.Agents = append(w.Agents, compile.AgentConfig{
			Class: a.class, Options: a.options, HasOptions: a.hasOptions,
		})
	}
	for _, a := range nativeAgents {
		w.JvmtiAgents = append(w.JvmtiAgents, compile.JvmtiAgentConfig{
			Name: a.name, Options: a.options, HasOptions: a.hasOptions, IsPath: a.isPath,
		})
	}
	w.Target = t.Triple
	w.TargetRestrictions = targetRestrictions(t)
	w.Tolerant = o.tolerant
	w.ModuleRoots = moduleRoots
	if o.addModules != "" {
		w.AddModules = []string{o.addModules}
	}
	if o.addExports != "" {
		w.AddExports = []string{o.addExports}
	}
	if o.addOpens != "" {
		w.AddOpens = []string{o.addOpens}
	}
	w.PhaseHook = o.phaseHook
	w.Reduced = check && o.reduced
	var loadErr error
	if check {
		loadErr = w.LoadForCheck(mainClass)
	} else {
		loadErr = w.Load(mainClass)
	}
	if loadErr != nil {
		return nil, loadErr
	}
	entry := w.MainClassInfo.Methods["main([Ljava/lang/String;)V"]
	if entry == nil {
		return nil, fmt.Errorf("%s has no main(String[]) method", mainClass)
	}
	if err := w.Reachable(entry); err != nil {
		return nil, err
	}
	return &program{world: w, mainClass: mainClass, target: t, cleanup: cleanup}, nil
}

var errCheckTimedOut = errors.New("check timed out")

type checkProgress struct {
	mu         sync.Mutex
	phase      string
	phaseStart time.Time
	durations  map[string]int64
	limit      float64
}

func newCheckProgress(limit float64) *checkProgress {
	now := time.Now()
	return &checkProgress{
		phase: "load", phaseStart: now, durations: map[string]int64{},
		limit: limit,
	}
}

func (p *checkProgress) setPhase(phase string) {
	p.mu.Lock()
	defer p.mu.Unlock()
	now := time.Now()
	if p.phase != "" && !p.phaseStart.IsZero() {
		p.durations[p.phase] += now.Sub(p.phaseStart).Milliseconds()
	}
	p.phase = phase
	p.phaseStart = now
}

func (p *checkProgress) snapshot() (string, *compile.CheckTimings) {
	p.mu.Lock()
	defer p.mu.Unlock()
	d := map[string]int64{}
	for k, v := range p.durations {
		d[k] = v
	}
	phase := p.phase
	if phase != "" && phase != "done" && !p.phaseStart.IsZero() {
		d[phase] += time.Since(p.phaseStart).Milliseconds()
	}
	t := &compile.CheckTimings{
		ClassLoadMs:       d["load"],
		LayoutMs:          d["layout"],
		BuildVtablesMs:    d["buildVtables"],
		CollectIndyMs:     d["collectIndy"],
		MarkMonomorphicMs: d["markMonomorphic"],
		ReachabilityMs:    d["reachability"],
		ScanMs:            d["scan"],
		CompileMs:         d["compile"],
	}
	t.TotalMs = t.ClassLoadMs + t.LayoutMs + t.BuildVtablesMs + t.CollectIndyMs +
		t.MarkMonomorphicMs + t.ReachabilityMs + t.ScanMs + t.CompileMs
	return phase, t
}

// checkInput reports whether the input's reachable dependencies are fully
// supported by native compilation. Exit status is 0 when fully supported.
func checkInput(args []string) (bool, error) {
	o, rest, err := parseFlags(args)
	if err != nil {
		return false, err
	}
	o.tolerant = true
	if len(rest) == 0 {
		return false, fmt.Errorf("no input file")
	}
	progress := newCheckProgress(o.timeout)
	o.phaseHook = progress.setPhase
	type outcome struct {
		res *compile.CheckResult
		err error
	}
	done := make(chan outcome, 1)
	go func() {
		p, err := loadProgram(o, rest, true)
		if err != nil {
			done <- outcome{err: err}
			return
		}
		if p.cleanup != nil {
			defer p.cleanup()
		}
		done <- outcome{res: p.world.Check()}
	}()

	var res *compile.CheckResult
	if o.timeout > 0 {
		timer := time.NewTimer(time.Duration(o.timeout * float64(time.Second)))
		defer timer.Stop()
		select {
		case out := <-done:
			if out.err != nil {
				return false, out.err
			}
			res = out.res
		case <-timer.C:
			phase, timings := progress.snapshot()
			if phase == "" || phase == "done" {
				phase = "unknown"
			}
			res = &compile.CheckResult{
				TimedOut:     true,
				TimeoutPhase: phase,
				Timings:      timings,
				Error:        fmt.Sprintf("timed out after %gs during %s", o.timeout, phase),
			}
			if err := writeCheckResult(res, rest, o.json); err != nil {
				return false, err
			}
			return false, errCheckTimedOut
		}
	} else {
		out := <-done
		if out.err != nil {
			return false, out.err
		}
		res = out.res
	}
	if err := writeCheckResult(res, rest, o.json); err != nil {
		return false, err
	}
	return res.Supported, nil
}

func writeCheckResult(res *compile.CheckResult, inputs []string, asJSON bool) error {
	if asJSON {
		enc := json.NewEncoder(os.Stdout)
		enc.SetIndent("", "  ")
		enc.SetEscapeHTML(false)
		return enc.Encode(res)
	}
	printCheck(res, inputs)
	return nil
}

func printCheck(res *compile.CheckResult, inputs []string) {
	fmt.Printf("input: %s\n", strings.Join(inputs, ", "))
	fmt.Printf("main: %s\n", res.MainClass)
	switch {
	case res.TimedOut:
		fmt.Printf("status: timed out during phase %s\n", res.TimeoutPhase)
	case res.Supported:
		fmt.Println("status: fully supported")
	case res.Buildable:
		fmt.Println("status: not fully supported (jc build succeeds with runtime stubs)")
	default:
		fmt.Println("status: not supported")
	}
	if res.Error != "" {
		fmt.Printf("error: %s\n", res.Error)
	}
	if res.Timings != nil {
		t := res.Timings
		fmt.Printf("timings: total=%dms load=%dms layout=%dms vtables=%dms indy=%dms monomorphic=%dms reach=%dms scan=%dms compile=%dms\n",
			t.TotalMs, t.ClassLoadMs, t.LayoutMs, t.BuildVtablesMs, t.CollectIndyMs,
			t.MarkMonomorphicMs, t.ReachabilityMs, t.ScanMs, t.CompileMs)
	}
	fmt.Printf("dependencies: %d application, %d JDK\n",
		len(res.ApplicationDependencies), len(res.JDKDependencies))
	if len(res.UnsupportedDependencies) > 0 {
		fmt.Println("unsupported dependencies:")
		for _, d := range res.UnsupportedDependencies {
			fmt.Printf("  - %s %s", d.Kind, d.Name)
			if d.UsedBy != "" {
				fmt.Printf(" (used by %s)", d.UsedBy)
			}
			if d.Reason != "" && !strings.Contains(d.Reason, d.Name) {
				fmt.Printf(": %s", d.Reason)
			}
			fmt.Println()
		}
	}
	if res.TimedOut {
		fmt.Println("recommendation: raise -timeout or use the reduced-graph mode for CI reports")
	} else if !res.Supported {
		if res.Buildable {
			fmt.Println("recommendation: jc build may succeed, but unsupported dependencies can fail at runtime; use `jc bundle` when full JVM compatibility is required")
		} else {
			fmt.Println("recommendation: use `jc bundle` for a JVM-backed package or remove the unsupported dependencies")
		}
	}
}

func buildInput(o *options, inputs []string) error {
	p, err := loadProgram(o, inputs, false)
	if err != nil {
		return err
	}
	if p.cleanup != nil {
		defer p.cleanup()
	}
	w, mainClass, t := p.world, p.mainClass, p.target
	if deps := w.TargetRestrictionDeps(targetRestrictions(t)); len(deps) > 0 {
		return fmt.Errorf("target %s restriction: %s (%s)", t.Triple, deps[0].Name, deps[0].Reason)
	}
	if err := prepareTargetOptions(o, t); err != nil {
		return err
	}
	mod, err := w.Compile(mainClass)
	if err != nil {
		return err
	}
	plan, err := resolvePGO(o)
	if err != nil {
		return err
	}
	if o.runtimeLib != "" && (o.lto || plan.mode != "") {
		return fmt.Errorf("-runtime-lib cannot be combined with -lto or PGO")
	}
	profilePath := plan.profile
	if plan.mode == "use" {
		var cleanupProfile func()
		profilePath, cleanupProfile, err = prepareProfile(o, plan.profile)
		if err != nil {
			return err
		}
		defer cleanupProfile()
	}
	if plan.mode == "generate" && t.Triple != hostTriple() {
		return fmt.Errorf("PGO profile generation is only supported for the host target")
	}

	irPath := strings.TrimSuffix(o.out, filepath.Ext(o.out)) + ".ll"
	mod.Triple = t.Triple
	if err := os.WriteFile(irPath, []byte(mod.String()), 0o644); err != nil {
		return err
	}
	objPath := strings.TrimSuffix(o.out, filepath.Ext(o.out)) + ".o"
	var objs []string
	profileRuntime := false
	if o.lto || plan.mode != "" {
		objs, profileRuntime, err = buildMergedObject(o, t, irPath, objPath, plan, profilePath, w.DebugBuild())
		if err != nil {
			return err
		}
	} else {
		llc, err := findLLC()
		if err != nil {
			return err
		}
		input := irPath
		optPath := strings.TrimSuffix(objPath, ".o") + ".bc"
		if opt, _ := findLLVMTool("opt"); opt != "" {
			runCmd(o, opt, "-"+optLevel(o.opt), irPath, "-o", optPath)
			input = optPath
			defer os.Remove(optPath)
		}
		llcArgs := []string{"-O=" + o.opt, "-filetype=obj", "-mtriple=" + t.Triple, "-o", objPath}
		llcArgs = append(llcArgs, targetLLCFlags(t)...)
		llcArgs = append(llcArgs, input)
		runCmd(o, llc, llcArgs...)
		rtLib := o.runtimeLib
		if rtLib == "" {
			rtLib, err = ensureRuntimeLib(o, t, w.DebugBuild())
			if err != nil {
				return err
			}
		}
		objs = []string{objPath, rtLib}
	}
	link(o, t, objs, o.out, profileRuntime)
	if !o.emitIR {
		os.Remove(irPath)
	}
	if !o.asm {
		os.Remove(objPath)
	}
	fmt.Println("built", o.out)
	return nil
}

type pgoPlan struct {
	mode    string // "", "generate", or "use"
	profile string
	out     string
}

func resolvePGO(o *options) (pgoPlan, error) {
	plan := pgoPlan{out: o.pgoOut}
	use := strings.TrimSpace(o.pgoUse)
	gen := o.pgoGenerate
	if raw := strings.TrimSpace(o.pgo); raw != "" {
		lower := strings.ToLower(raw)
		switch {
		case lower == "off" || lower == "none" || lower == "false":
		case lower == "generate" || lower == "gen" || lower == "instrument":
			gen = true
		case lower == "auto":
			if _, err := os.Stat("default.pgo"); err == nil {
				use = "default.pgo"
			}
		case strings.HasPrefix(lower, "use:") || strings.HasPrefix(lower, "use="):
			use = raw[len("use:"):]
		case strings.HasPrefix(lower, "generate:") || strings.HasPrefix(lower, "generate="):
			gen = true
			if rest := raw[len("generate:"):]; rest != "" {
				plan.out = rest
			}
		default:
			use = raw
		}
	}
	if gen && use != "" {
		return plan, fmt.Errorf("-pgo generate and -pgo use cannot be combined")
	}
	switch {
	case gen:
		plan.mode = "generate"
		if plan.out == "" {
			plan.out = o.out + ".profraw"
		}
	case use != "":
		plan.mode = "use"
		plan.profile = use
		if o.pgoOut != "" {
			return plan, fmt.Errorf("-pgo-out is only valid with profile generation")
		}
		if _, err := os.Stat(plan.profile); err != nil {
			return plan, fmt.Errorf("PGO profile %s: %w", plan.profile, err)
		}
	}
	return plan, nil
}

// prepareProfile returns a .profdata file for opt, merging .profraw input
// (or a directory of raw profiles) when needed.
func prepareProfile(o *options, path string) (string, func(), error) {
	st, err := os.Stat(path)
	if err != nil {
		return "", nil, err
	}
	var raw []string
	if st.IsDir() {
		raw, err = filepath.Glob(filepath.Join(path, "*.profraw"))
		if err != nil || len(raw) == 0 {
			return "", nil, fmt.Errorf("no .profraw files in %s", path)
		}
	} else if strings.HasSuffix(path, ".profraw") {
		raw = []string{path}
	} else {
		return path, func() {}, nil
	}
	profdata, err := findLLVMTool("llvm-profdata")
	if err != nil {
		return "", nil, err
	}
	tmp, err := os.CreateTemp("", "jc-profile-*.profdata")
	if err != nil {
		return "", nil, err
	}
	tmpName := tmp.Name()
	tmp.Close()
	runCmd(o, profdata, append([]string{"merge", "-o", tmpName}, raw...)...)
	return tmpName, func() { os.Remove(tmpName) }, nil
}

func escapeLLVMString(s string) string {
	var sb strings.Builder
	for _, b := range []byte(s) {
		if b >= 32 && b < 127 && b != '"' && b != '\\' {
			sb.WriteByte(b)
		} else {
			fmt.Fprintf(&sb, "\\%02X", b)
		}
	}
	return sb.String()
}

func bakeProfileFilename(path, profilePath, triple string) error {
	f, err := os.OpenFile(path, os.O_APPEND|os.O_WRONLY, 0o644)
	if err != nil {
		return err
	}
	defer f.Close()
	data := []byte(profilePath)
	// Match clang's lowering for the target: Mach-O does not support COMDATs
	// and uses a weak hidden definition instead.
	if strings.Contains(triple, "apple") || strings.Contains(triple, "darwin") {
		_, err = fmt.Fprintf(f, "\n@__llvm_profile_filename = weak hidden constant [%d x i8] c\"%s\\00\"\n",
			len(data)+1, escapeLLVMString(profilePath))
		return err
	}
	_, err = fmt.Fprintf(f, "\n$__llvm_profile_filename = comdat any\n@__llvm_profile_filename = hidden constant [%d x i8] c\"%s\\00\", comdat\n",
		len(data)+1, escapeLLVMString(profilePath))
	return err
}

func optLevel(v string) string {
	switch v {
	case "s":
		return "Os"
	case "z":
		return "Oz"
	}
	return "O" + v
}

func buildMergedObject(o *options, t target, irPath, objPath string, plan pgoPlan, profilePath string, debug bool) ([]string, bool, error) {
	tmp, err := os.MkdirTemp("", "jc-lto-")
	if err != nil {
		return nil, false, err
	}
	defer os.RemoveAll(tmp)
	rtBC, extraObjs, err := ensureRuntimeBitcode(o, t, debug)
	if err != nil {
		return nil, false, err
	}
	genBC := filepath.Join(tmp, "generated.bc")
	if _, err := exec.LookPath("clang"); err != nil {
		return nil, false, fmt.Errorf("clang not found")
	}
	runCmd(o, "clang", "--target="+t.Triple, "-O0", "-x", "ir", "-c", "-emit-llvm", irPath, "-o", genBC)
	merged := filepath.Join(tmp, "merged.bc")
	llvmLink, err := findLLVMTool("llvm-link")
	if err != nil {
		return nil, false, err
	}
	runCmd(o, llvmLink, "-o", merged, rtBC, genBC)
	opt, err := findLLVMTool("opt")
	if err != nil {
		return nil, false, err
	}
	llc, err := findLLC()
	if err != nil {
		return nil, false, err
	}
	compile := func(input string) {
		args := []string{"-O=" + o.opt, "-filetype=obj", "-mtriple=" + t.Triple, "-o", objPath}
		args = append(args, targetLLCFlags(t)...)
		args = append(args, input)
		runCmd(o, llc, args...)
	}
	profileRuntime := false
	switch plan.mode {
	case "generate":
		instLL := filepath.Join(tmp, "instrumented.ll")
		runCmd(o, opt, "-S", "-passes=pgo-instr-gen,instrprof", merged, "-o", instLL)
		if err := bakeProfileFilename(instLL, plan.out, t.Triple); err != nil {
			return nil, false, err
		}
		compile(instLL)
		profileRuntime = true
	case "use":
		optimized := filepath.Join(tmp, "optimized.bc")
		runCmd(o, opt, "-passes=pgo-instr-use,default<"+optLevel(o.opt)+">",
			"--pgo-test-profile-file="+profilePath, merged, "-o", optimized)
		compile(optimized)
	default:
		optimized := filepath.Join(tmp, "optimized.bc")
		runCmd(o, opt, "-"+optLevel(o.opt), merged, "-o", optimized)
		compile(optimized)
	}
	return append([]string{objPath}, extraObjs...), profileRuntime, nil
}

func lookupTarget(triple string) (target, bool) {
	norm := normalizeTargetTriple(triple)
	for _, t := range targetList {
		if t.Triple == triple || t.Triple == norm {
			return t, true
		}
	}
	// Android API-level suffixes (for example aarch64-linux-android28) map to
	// the base Android target; iOS deployment versions share the same target
	// metadata as long as the arch and simulator suffix match.
	for _, t := range targetList {
		if t.Platform == "ios" {
			reqSim := strings.HasSuffix(norm, "-simulator")
			tSim := strings.HasSuffix(t.Triple, "-simulator")
			if reqSim != tSim {
				continue
			}
			if strings.HasPrefix(t.Triple, "arm64-apple-ios") && strings.HasPrefix(norm, "arm64-apple-ios") {
				out := t
				out.Triple = triple
				return out, true
			}
			if strings.HasPrefix(t.Triple, "x86_64-apple-ios") && strings.HasPrefix(norm, "x86_64-apple-ios") {
				out := t
				out.Triple = triple
				return out, true
			}
		}
	}
	return target{}, false
}

func normalizeTargetTriple(triple string) string {
	t := triple
	t = strings.Replace(t, "-unknown-linux-android", "-linux-android", 1)
	if i := strings.Index(t, "linux-android"); i >= 0 {
		base := t[:i+len("linux-android")]
		rest := t[i+len("linux-android"):]
		j := 0
		for j < len(rest) && rest[j] >= '0' && rest[j] <= '9' {
			j++
		}
		t = base + rest[j:]
	}
	if strings.HasPrefix(t, "aarch64-apple-ios") {
		t = "arm64" + strings.TrimPrefix(t, "aarch64")
	}
	return t
}

func targetRestrictions(t target) []string {
	out := make([]string, len(t.Restrictions))
	copy(out, t.Restrictions)
	return out
}

func envTripleKey(triple string) string {
	var b strings.Builder
	for _, r := range strings.ToUpper(triple) {
		switch {
		case r >= 'A' && r <= 'Z', r >= '0' && r <= '9':
			b.WriteRune(r)
		default:
			b.WriteByte('_')
		}
	}
	return "JC_SYSROOT_" + b.String()
}

func androidNDKSysroot() string {
	for _, key := range []string{"ANDROID_NDK_ROOT", "ANDROID_NDK_HOME", "ANDROID_NDK"} {
		root := os.Getenv(key)
		if root == "" {
			continue
		}
		matches, _ := filepath.Glob(filepath.Join(root, "toolchains", "llvm", "prebuilt", "*", "sysroot"))
		for _, m := range matches {
			if st, err := os.Stat(m); err == nil && st.IsDir() {
				return m
			}
		}
	}
	return ""
}

func resolveSysroot(o *options, t target) (string, error) {
	type candidate struct {
		value  string
		source string
	}
	var candidates []candidate
	if o.sysroot != "" {
		candidates = append(candidates, candidate{o.sysroot, "-sysroot"})
	}
	for _, key := range []string{envTripleKey(t.Triple), t.SysrootEnv, "JC_SYSROOT"} {
		if key == "" {
			continue
		}
		if v := os.Getenv(key); v != "" {
			candidates = append(candidates, candidate{v, key})
		}
	}
	if t.Platform == "android" {
		if v := androidNDKSysroot(); v != "" {
			candidates = append(candidates, candidate{v, "Android NDK"})
		}
	}
	if t.Platform == "ios" {
		for _, key := range []string{"IOS_SDKROOT", "SDKROOT"} {
			if v := os.Getenv(key); v != "" {
				candidates = append(candidates, candidate{v, key})
			}
		}
	}
	for _, c := range candidates {
		path := c.value
		abs, err := filepath.Abs(path)
		if err == nil {
			path = abs
		}
		st, err := os.Stat(path)
		if err != nil || !st.IsDir() {
			return "", fmt.Errorf("target %s: sysroot %q from %s is not a directory", t.Triple, c.value, c.source)
		}
		return path, nil
	}
	if t.RequiresSysroot {
		hint := t.SysrootEnv
		if hint == "" {
			hint = envTripleKey(t.Triple)
		}
		return "", fmt.Errorf("target %s requires a sysroot: pass -sysroot <dir> or set %s (or JC_SYSROOT)", t.Triple, hint)
	}
	return "", nil
}

func prepareTargetOptions(o *options, t target) error {
	if o.static && (t.Platform == "ios" || t.Platform == "darwin" || strings.Contains(t.Triple, "apple-macosx")) {
		return fmt.Errorf("target %s does not support static executables", t.Triple)
	}
	root, err := resolveSysroot(o, t)
	if err != nil {
		return err
	}
	o.sysroot = root
	return nil
}

func sysrootFlag(o *options) []string {
	if o.sysroot == "" {
		return nil
	}
	return []string{"--sysroot=" + o.sysroot}
}

// compileGC reports whether the runtime archive and link step use Boehm GC.
// Cross targets and static host builds use the no-GC fallback allocator.
func compileGC(o *options, t target) bool {
	return t.Triple == hostTriple() && !o.static
}

// staticRuntimeVariant is true when the static runtime archive must be kept
// separate from the ordinary host GC archive.
func staticRuntimeVariant(o *options, t target) bool {
	return o.static && t.Triple == hostTriple()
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
	if o.parameters {
		args = append(args, "-parameters")
	}
	if o.addModules != "" {
		args = append(args, "--add-modules", o.addModules)
	}
	args = append(args, o.javacArgs...)
	if o.modulePath != "" {
		args = append(args, "--module-path", o.modulePath)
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

func contains(list []string, v string) bool {
	for _, x := range list {
		if x == v {
			return true
		}
	}
	return false
}

// findMainInModule locates the unique main(String[]) class inside a module.
func findMainInModule(l *compile.Loader, module string) (string, error) {
	loc, ok := l.Modules[module]
	if !ok {
		return "", fmt.Errorf("module not found: %s", module)
	}
	var candidates []string
	for _, name := range loc.Classes {
		cf, err := l.Resolve(name)
		if err != nil {
			continue
		}
		if m := cf.Method("main", "([Ljava/lang/String;)V"); m != nil && m.AccessFlags&classfile.AccStatic != 0 {
			candidates = append(candidates, name)
		}
	}
	sort.Strings(candidates)
	if len(candidates) == 1 {
		return candidates[0], nil
	}
	if len(candidates) == 0 {
		return "", fmt.Errorf("module %s has no main class; pass -m %s/<class>", module, module)
	}
	return "", fmt.Errorf("multiple main classes found in module %s (%s); pass -m %s/<class>", module, strings.Join(candidates, ", "), module)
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

func findLLVMTool(name string) (string, error) {
	if p, err := exec.LookPath(name); err == nil {
		return p, nil
	}
	if llc, err := findLLC(); err == nil {
		cand := filepath.Join(filepath.Dir(llc), name)
		if _, err := os.Stat(cand); err == nil {
			return cand, nil
		}
	}
	for _, pat := range []string{"/opt/homebrew/opt/llvm*/bin/" + name, "/usr/local/opt/llvm*/bin/" + name} {
		matches, _ := filepath.Glob(pat)
		if len(matches) > 0 {
			return matches[len(matches)-1], nil
		}
	}
	return "", fmt.Errorf("%s not found: install LLVM", name)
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

// runtimeSources returns all C sources and headers of the runtime. Debug
// sources (JVMTI/JDWP/JDI) are only included in debug runtime archives so
// normal binaries keep their release code layout and performance.
func runtimeSources(debug bool) (srcs, hdrs []string, err error) {
	dir := runtimePaths()
	debugOnly := map[string]bool{
		"jc_jvmti.c": true,
		"jc_jdwp.c":  true,
		"jc_jdi.c":   true,
	}
	for _, sub := range []string{"", "bearssl"} {
		s, gerr := filepath.Glob(filepath.Join(dir, sub, "*.c"))
		if gerr != nil {
			return nil, nil, gerr
		}
		for _, f := range s {
			if !debug && debugOnly[filepath.Base(f)] {
				continue
			}
			srcs = append(srcs, f)
		}
		h, _ := filepath.Glob(filepath.Join(dir, sub, "*.h"))
		hdrs = append(hdrs, h...)
	}
	sort.Strings(srcs)
	sort.Strings(hdrs)
	if len(srcs) == 0 {
		return nil, nil, fmt.Errorf("runtime sources not found in %s", dir)
	}
	return srcs, hdrs, nil
}

func runtimeIncludeFlags() []string {
	dir := runtimePaths()
	return []string{"-I" + dir, "-I" + filepath.Join(dir, "bearssl")}
}

// runtimeLibPath is build/lib/<triple>/libjc.a (or libjc-static.a for the
// no-GC host static variant), with a separate debug archive when needed.
func runtimeLibPath(o *options, t target, debug bool) string {
	name := "libjc.a"
	if staticRuntimeVariant(o, t) {
		name = "libjc-static.a"
	}
	if debug {
		name = strings.Replace(name, ".a", "-debug.a", 1)
	}
	return filepath.Join(repoDir(), "build", "lib", t.Triple, name)
}

func runtimeStampPath(lib string) string { return lib + ".stamp" }

func runtimeStampKey(o *options, t target, bitcode, debug bool) string {
	return fmt.Sprintf("triple=%s\nzig=%s\nsysroot=%s\ngc=%v\nbitcode=%v\ndebug=%v\n",
		t.Triple, t.Zig, o.sysroot, compileGC(o, t), bitcode, debug)
}

func runtimeArchiveFresh(o *options, t target, lib string, srcs, hdrs []string, bitcode, debug bool) bool {
	if !pathFresh(lib, srcs, hdrs) {
		return false
	}
	b, err := os.ReadFile(runtimeStampPath(lib))
	return err == nil && string(b) == runtimeStampKey(o, t, bitcode, debug)
}

func writeRuntimeStamp(o *options, t target, lib string, bitcode, debug bool) {
	_ = os.WriteFile(runtimeStampPath(lib), []byte(runtimeStampKey(o, t, bitcode, debug)), 0o644)
}

// ensureRuntimeLib compiles the runtime into a static archive for the target,
// rebuilding it when any source or header is newer than the archive.
func ensureRuntimeLib(o *options, t target, debug bool) (string, error) {
	srcs, hdrs, err := runtimeSources(debug)
	if err != nil {
		return "", err
	}
	lib := runtimeLibPath(o, t, debug)
	if runtimeArchiveFresh(o, t, lib, srcs, hdrs, false, debug) {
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
	if debug {
		objDir += "-debug"
	}
	if err := os.MkdirAll(objDir, 0o755); err != nil {
		return "", err
	}
	// Remove stale objects from a previous sysroot/GC/target configuration.
	_ = os.RemoveAll(objDir)
	if err := os.MkdirAll(objDir, 0o755); err != nil {
		return "", err
	}
	useGC := compileGC(o, t)
	var objs []string
	for _, src := range srcs {
		obj := filepath.Join(objDir, strings.TrimSuffix(filepath.Base(src), ".c")+".o")
		var args []string
		if host {
			args = append([]string{"-O2", "-funwind-tables"}, sysrootFlag(o)...)
			if debug {
				args = append(args, "-DJC_DEBUG")
			}
			if !useGC {
				args = append(args, "-DJC_NO_GC")
			} else if inc, _ := gcPrefix(); inc != "" {
				args = append(args, inc)
			}
			if t.Platform == "android" || t.Platform == "ios" {
				args = append(args, "-fPIC")
			}
			args = append(args, "-c", src, "-o", obj)
			args = append(args, runtimeIncludeFlags()...)
			if !strings.Contains(t.Triple, "windows") {
				args = append(args, "-fasynchronous-unwind-tables")
			}
		} else {
			args = append([]string{"cc", "-target", t.Zig, "-O2", "-funwind-tables"}, sysrootFlag(o)...)
			if debug {
				args = append(args, "-DJC_DEBUG")
			}
			if !useGC {
				args = append(args, "-DJC_NO_GC")
			}
			if t.Platform == "android" || t.Platform == "ios" {
				args = append(args, "-fPIC")
			}
			args = append(args, "-c", src, "-o", obj)
			args = append(args, runtimeIncludeFlags()...)
		}
		runCmd(o, cc, args...)
		objs = append(objs, obj)
	}
	ar, err := findAr()
	if err != nil {
		return "", err
	}
	os.Remove(lib)
	// D keeps the archive deterministic across builds and timestamps.
	runCmd(o, ar, append([]string{"rcsD", lib}, objs...)...)
	writeRuntimeStamp(o, t, lib, false, debug)
	if o.verbose {
		fmt.Fprintln(os.Stderr, "runtime library:", lib)
	}
	return lib, nil
}

// runtimeBitcodePath is the merged LLVM bitcode runtime for LTO/PGO.
func runtimeBitcodePath(o *options, t target, debug bool) string {
	name := "libjc.bc"
	if staticRuntimeVariant(o, t) {
		name = "libjc-static.bc"
	}
	if debug {
		name = strings.Replace(name, ".bc", "-debug.bc", 1)
	}
	return filepath.Join(repoDir(), "build", "lib", t.Triple, name)
}

func pathFresh(lib string, srcs, hdrs []string) bool {
	st, err := os.Stat(lib)
	if err != nil {
		return false
	}
	for _, f := range append(append([]string(nil), srcs...), hdrs...) {
		fi, err := os.Stat(f)
		if err != nil || fi.ModTime().After(st.ModTime()) {
			return false
		}
	}
	return true
}

// ltoExcludedRuntimeSources are compiled as native objects alongside the LTO
// bitcode instead of being merged into it. Keeping the large javadoc/compiler
// tooling module out of the merged bitcode keeps LTO codegen stable on macOS
// and avoids optimizing unused tooling paths into every binary.
var ltoExcludedRuntimeSources = map[string]bool{"jc_javadoc.c": true}

// ensureRuntimeBitcode compiles the C runtime sources to LLVM bitcode so LTO
// and PGO can optimize across the generated Java IR and runtime calls. It also
// returns native objects for any runtime sources excluded from the merge.
func ensureRuntimeBitcode(o *options, t target, debug bool) (string, []string, error) {
	srcs, hdrs, err := runtimeSources(debug)
	if err != nil {
		return "", nil, err
	}
	lib := runtimeBitcodePath(o, t, debug)
	if err := os.MkdirAll(filepath.Dir(lib), 0o755); err != nil {
		return "", nil, err
	}
	host := t.Triple == hostTriple()
	var cc string
	if host {
		cc = "clang"
		if _, err := exec.LookPath(cc); err != nil {
			return "", nil, fmt.Errorf("clang not found")
		}
	} else {
		cc = "zig"
		if _, err := exec.LookPath(cc); err != nil {
			return "", nil, fmt.Errorf("cross compilation needs zig in PATH")
		}
	}
	useGC := compileGC(o, t)
	var bitcodeSrcs []string
	var extraSrcs []string
	for _, src := range srcs {
		if ltoExcludedRuntimeSources[filepath.Base(src)] {
			extraSrcs = append(extraSrcs, src)
		} else {
			bitcodeSrcs = append(bitcodeSrcs, src)
		}
	}
	var extraObjs []string
	for _, src := range extraSrcs {
		name := strings.TrimSuffix(filepath.Base(src), ".c") + "-lto.o"
		if debug {
			name = strings.TrimSuffix(name, ".o") + "-debug.o"
		}
		obj := filepath.Join(filepath.Dir(lib), name)
		extraObjs = append(extraObjs, obj)
		if runtimeArchiveFresh(o, t, obj, []string{src}, hdrs, true, debug) {
			continue
		}
		var args []string
		if host {
			args = append([]string{"--target=" + t.Triple, "-O2", "-funwind-tables"}, sysrootFlag(o)...)
		} else {
			args = append([]string{"cc", "-target", t.Zig, "-O2", "-funwind-tables"}, sysrootFlag(o)...)
		}
		if debug {
			args = append(args, "-DJC_DEBUG")
		}
		if !useGC {
			args = append(args, "-DJC_NO_GC")
		} else if inc, _ := gcPrefix(); inc != "" {
			args = append(args, inc)
		}
		if t.Platform == "android" || t.Platform == "ios" {
			args = append(args, "-fPIC")
		}
		args = append(args, "-c", src, "-o", obj)
		args = append(args, runtimeIncludeFlags()...)
		if host && !strings.Contains(t.Triple, "windows") {
			args = append(args, "-fasynchronous-unwind-tables")
		}
		runCmd(o, cc, args...)
		writeRuntimeStamp(o, t, obj, true, debug)
	}
	if runtimeArchiveFresh(o, t, lib, srcs, hdrs, true, debug) {
		return lib, extraObjs, nil
	}
	objDir := filepath.Join(filepath.Dir(lib), "obj-bc")
	if debug {
		objDir += "-debug"
	}
	_ = os.RemoveAll(objDir)
	if err := os.MkdirAll(objDir, 0o755); err != nil {
		return "", nil, err
	}
	var objs []string
	for _, src := range bitcodeSrcs {
		obj := filepath.Join(objDir, strings.TrimSuffix(filepath.Base(src), ".c")+".bc")
		var args []string
		if host {
			args = append([]string{"--target=" + t.Triple, "-O2", "-funwind-tables", "-emit-llvm"}, sysrootFlag(o)...)
			if debug {
				args = append(args, "-DJC_DEBUG")
			}
			if !useGC {
				args = append(args, "-DJC_NO_GC")
			} else if inc, _ := gcPrefix(); inc != "" {
				args = append(args, inc)
			}
			if t.Platform == "android" || t.Platform == "ios" {
				args = append(args, "-fPIC")
			}
			args = append(args, "-c", src, "-o", obj)
			args = append(args, runtimeIncludeFlags()...)
			if !strings.Contains(t.Triple, "windows") {
				args = append(args, "-fasynchronous-unwind-tables")
			}
		} else {
			args = append([]string{"cc", "-target", t.Zig, "-O2", "-funwind-tables"}, sysrootFlag(o)...)
			if debug {
				args = append(args, "-DJC_DEBUG")
			}
			if !useGC {
				args = append(args, "-DJC_NO_GC")
			}
			if t.Platform == "android" || t.Platform == "ios" {
				args = append(args, "-fPIC")
			}
			args = append(args, "-emit-llvm", "-c", src, "-o", obj)
			args = append(args, runtimeIncludeFlags()...)
		}
		runCmd(o, cc, args...)
		objs = append(objs, obj)
	}
	llvmLink, err := findLLVMTool("llvm-link")
	if err != nil {
		return "", nil, err
	}
	os.Remove(lib)
	runCmd(o, llvmLink, append([]string{"-o", lib}, objs...)...)
	writeRuntimeStamp(o, t, lib, true, debug)
	if o.verbose {
		fmt.Fprintln(os.Stderr, "runtime bitcode:", lib)
	}
	return lib, extraObjs, nil
}

func link(o *options, t target, objs []string, out string, profileRuntime bool) {
	host := t.Triple == hostTriple()
	apple := t.Platform == "ios" || t.Platform == "darwin" || strings.Contains(t.Triple, "apple-macosx") || strings.Contains(t.Triple, "apple-ios")
	extra := windowsLinkFlags(t)
	// macOS loads CoreText/CoreGraphics dynamically so cross builds need no
	// Apple sysroot or framework flags; iOS uses the system frameworks.
	if t.Platform == "ios" || strings.Contains(t.Triple, "apple-ios") {
		extra = append(extra, "-framework", "CoreText", "-framework", "CoreGraphics", "-framework", "CoreFoundation")
	}
	// Apple ld64/lld embeds the output leaf name in the ad-hoc code signature
	// identifier (and hashes that identifier into the signature). Link to a
	// stable leaf name in a temporary sibling directory, then rename into place
	// so output path and filename do not affect reproducibility.
	linkOut := out
	linkDir := ""
	if apple {
		dir, err := os.MkdirTemp(filepath.Dir(out), ".jc-link-")
		if err != nil {
			fmt.Fprintf(os.Stderr, "jc: %v\n", err)
			os.Exit(1)
		}
		linkDir = dir
		defer os.RemoveAll(linkDir)
		linkOut = filepath.Join(linkDir, "jc")
	}
	finish := func() {
		if linkDir != "" {
			if err := os.Rename(linkOut, out); err != nil {
				fmt.Fprintf(os.Stderr, "jc: %v\n", err)
				os.Exit(1)
			}
		}
	}
	if host {
		var args []string
		if profileRuntime {
			args = append(args, "-fprofile-instr-generate")
		}
		args = append(args, objs...)
		args = append(args, "-o", linkOut)
		args = append(args, sysrootFlag(o)...)
		if runtime.GOOS == "linux" {
			args = append(args, "-no-pie")
			if !o.static {
				args = append(args, "-rdynamic")
			}
		}
		if runtime.GOOS == "darwin" {
			args = append(args, "-Wl,-install_name,jc")
		}
		if o.static {
			args = append(args, "-static")
		}
		if compileGC(o, t) {
			if _, lib := gcPrefix(); lib != "" {
				args = append(args, "-L"+lib, "-lgc")
				if lib != "/usr/lib" && lib != "/usr/local/lib" {
					args = append(args, "-Wl,-rpath,"+lib)
				}
			}
		}
		args = append(args, extra...)
		args = append(args, "-lm")
		if runtime.GOOS == "linux" {
			args = append(args, "-ldl")
		}
		runCmd(o, "clang", args...)
		finish()
		return
	}
	args := []string{"cc", "-target", t.Zig}
	if profileRuntime {
		args = append(args, "-fprofile-instr-generate")
	}
	args = append(args, sysrootFlag(o)...)
	if o.static {
		args = append(args, "-static")
	}
	args = append(args, objs...)
	args = append(args, "-o", linkOut)
	args = append(args, extra...)
	runCmd(o, "zig", args...)
	finish()
}

// targetLLCFlags adds backend flags some targets need to match the system ABI.
func targetLLCFlags(t target) []string {
	var flags []string
	if strings.HasPrefix(t.Triple, "riscv64") {
		// llc defaults RISC-V to the soft-float ABI; zig's sysroot is lp64d.
		flags = append(flags, "-mattr=+m,+a,+f,+d,+c", "-target-abi=lp64d")
	}
	if t.Platform == "android" || t.Platform == "ios" {
		// Android and iOS executables are position independent.
		flags = append(flags, "-relocation-model=pic")
	}
	return flags
}

// windowsLinkFlags links the Winsock library for windows targets.
func windowsLinkFlags(t target) []string {
	if strings.Contains(t.Triple, "windows") {
		return []string{"-lws2_32", "-ladvapi32", "-lshell32", "-ldwrite", "-lole32"}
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
