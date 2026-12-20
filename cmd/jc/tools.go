package main

import (
	"archive/zip"
	"encoding/binary"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"time"

	"github.com/h4kbas/jc/internal/classfile"
	"github.com/h4kbas/jc/internal/compile"
)

func toolFail(prefix string, err error) int {
	if err == nil {
		err = fmt.Errorf("failed")
	}
	fmt.Fprintf(os.Stderr, "jc: %s: %v\n", prefix, err)
	return 1
}

// ---------------- jar ----------------

type jarOptions struct {
	create, list, extract, update    bool
	verbose, noManifest, storeOnly   bool
	jarFile, manifestFile, mainClass string
	operands                         []string
}

func parseJarArgs(args []string) (*jarOptions, error) {
	o := &jarOptions{}
	i := 0
	if len(args) == 0 {
		return nil, fmt.Errorf("usage: jc jar {c|t|x|u}[fvmM0] <jarfile> [files]")
	}
	// Classic style: first token is a combined flag string without dash.
	if !strings.HasPrefix(args[0], "-") {
		flags := args[0]
		i = 1
		for _, c := range flags {
			switch c {
			case 'c':
				o.create = true
			case 't':
				o.list = true
			case 'x':
				o.extract = true
			case 'u':
				o.update = true
			case 'v':
				o.verbose = true
			case 'M':
				o.noManifest = true
			case '0':
				o.storeOnly = true
			case 'f':
				if i >= len(args) {
					return nil, fmt.Errorf("-f requires a jar file")
				}
				o.jarFile = args[i]
				i++
			case 'm':
				if i >= len(args) {
					return nil, fmt.Errorf("-m requires a manifest file")
				}
				o.manifestFile = args[i]
				i++
			case 'e':
				if i >= len(args) {
					return nil, fmt.Errorf("-e requires a main class")
				}
				o.mainClass = args[i]
				i++
			case 'C':
				if i+1 >= len(args) {
					return nil, fmt.Errorf("-C requires directory and file")
				}
				o.operands = append(o.operands, "-C", args[i], args[i+1])
				i += 2
			default:
				// ignore option letters like i; unknown letters error
				if c != 'i' {
					return nil, fmt.Errorf("unsupported jar flag %q", c)
				}
			}
		}
		o.operands = append(o.operands, args[i:]...)
		return o, nil
	}
	for i < len(args) {
		a := args[i]
		if a == "-C" {
			if i+2 >= len(args) {
				return nil, fmt.Errorf("-C requires directory and file")
			}
			o.operands = append(o.operands, "-C", args[i+1], args[i+2])
			i += 3
			continue
		}
		if a == "-c" || a == "--create" {
			o.create = true
		} else if a == "-t" || a == "--list" {
			o.list = true
		} else if a == "-x" || a == "--extract" {
			o.extract = true
		} else if a == "-u" || a == "--update" {
			o.update = true
		} else if a == "-v" || a == "--verbose" {
			o.verbose = true
		} else if a == "-M" || a == "--no-manifest" {
			o.noManifest = true
		} else if a == "-0" || a == "--store-only" {
			o.storeOnly = true
		} else if a == "-f" || a == "--file" {
			i++
			if i >= len(args) {
				return nil, fmt.Errorf("-f requires a jar file")
			}
			o.jarFile = args[i]
		} else if strings.HasPrefix(a, "--file=") {
			o.jarFile = strings.TrimPrefix(a, "--file=")
		} else if a == "-m" || a == "--manifest" {
			i++
			if i >= len(args) {
				return nil, fmt.Errorf("-m requires a manifest file")
			}
			o.manifestFile = args[i]
		} else if strings.HasPrefix(a, "--manifest=") {
			o.manifestFile = strings.TrimPrefix(a, "--manifest=")
		} else if a == "-e" || a == "--main-class" {
			i++
			if i >= len(args) {
				return nil, fmt.Errorf("-e requires a main class")
			}
			o.mainClass = args[i]
			o.manifestFile = ""
		} else if strings.HasPrefix(a, "--main-class=") {
			o.mainClass = strings.TrimPrefix(a, "--main-class=")
		} else if a == "-h" || a == "--help" {
			fmt.Println("usage: jc jar {c|t|x|u}[fvmM0] <jarfile> [files]")
			os.Exit(0)
		} else if strings.HasPrefix(a, "-") && len(a) > 2 && !strings.HasPrefix(a, "--") {
			// Combined short flags such as -cvf
			for _, c := range a[1:] {
				switch c {
				case 'c':
					o.create = true
				case 't':
					o.list = true
				case 'x':
					o.extract = true
				case 'u':
					o.update = true
				case 'v':
					o.verbose = true
				case 'M':
					o.noManifest = true
				case '0':
					o.storeOnly = true
				case 'f', 'm', 'e':
					return nil, fmt.Errorf("combined long flags with arguments are not supported")
				}
			}
		} else {
			o.operands = append(o.operands, a)
		}
		i++
	}
	return o, nil
}

type jarInputEntry struct {
	name string
	data []byte
	mode os.FileMode
	dir  bool
}

func jarCollectOperands(ops []string) ([]jarInputEntry, error) {
	var out []jarInputEntry
	addFile := func(path, rel string) error {
		st, err := os.Stat(path)
		if err != nil {
			return err
		}
		if st.IsDir() {
			return filepath.Walk(path, func(p string, info os.FileInfo, err error) error {
				if err != nil {
					return err
				}
				if info.IsDir() {
					return nil
				}
				r, err := filepath.Rel(path, p)
				if err != nil {
					return err
				}
				name := filepath.ToSlash(r)
				if rel != "" && rel != "." {
					name = filepath.ToSlash(filepath.Join(rel, r))
				}
				data, err := os.ReadFile(p)
				if err != nil {
					return err
				}
				out = append(out, jarInputEntry{name: name, data: data, mode: info.Mode()})
				return nil
			})
		}
		data, err := os.ReadFile(path)
		if err != nil {
			return err
		}
		name := rel
		if name == "" || name == "." {
			name = filepath.Base(path)
		}
		out = append(out, jarInputEntry{name: filepath.ToSlash(name), data: data, mode: st.Mode()})
		return nil
	}
	for i := 0; i < len(ops); i++ {
		op := ops[i]
		if op == "-C" {
			if i+2 >= len(ops) {
				return nil, fmt.Errorf("-C requires directory and file")
			}
			dir := ops[i+1]
			target := ops[i+2]
			i += 2
			full := target
			if !filepath.IsAbs(target) {
				full = filepath.Join(dir, target)
			}
			rel := target
			if target == "." {
				rel = ""
			}
			if err := addFile(full, rel); err != nil {
				return nil, err
			}
			continue
		}
		if err := addFile(op, ""); err != nil {
			return nil, err
		}
	}
	return out, nil
}

func jarBuildManifest(o *jarOptions, existing []byte) ([]byte, error) {
	if o.noManifest {
		return nil, nil
	}
	var text string
	if o.manifestFile != "" {
		data, err := os.ReadFile(o.manifestFile)
		if err != nil {
			return nil, err
		}
		text = string(data)
	} else if existing != nil {
		text = string(existing)
	} else {
		text = "Manifest-Version: 1.0\r\nCreated-By: jc\r\n\r\n"
	}
	if !strings.HasSuffix(text, "\n") {
		text += "\r\n"
	}
	if !strings.Contains(strings.ToLower(text), "manifest-version:") {
		text = "Manifest-Version: 1.0\r\n" + text
	}
	if o.mainClass != "" {
		// Replace existing Main-Class line or append to main section.
		lines := strings.Split(strings.ReplaceAll(text, "\r\n", "\n"), "\n")
		replaced := false
		for i, line := range lines {
			if strings.HasPrefix(strings.ToLower(line), "main-class:") {
				lines[i] = "Main-Class: " + o.mainClass
				replaced = true
				break
			}
			if line == "" {
				break
			}
		}
		if !replaced {
			idx := 0
			for idx < len(lines) && lines[idx] != "" {
				idx++
			}
			line := "Main-Class: " + o.mainClass
			lines = append(lines[:idx], append([]string{line}, lines[idx:]...)...)
		}
		text = strings.Join(lines, "\r\n")
		if !strings.HasSuffix(text, "\r\n\r\n") {
			text = strings.TrimRight(text, "\r\n") + "\r\n\r\n"
		}
	}
	if !strings.HasSuffix(text, "\r\n\r\n") && !strings.HasSuffix(text, "\n\n") {
		text += "\r\n"
	}
	return []byte(text), nil
}

func jarWriteZip(path string, entries []jarInputEntry, manifest []byte, storeOnly bool) error {
	tmp := path + ".tmp"
	f, err := os.Create(tmp)
	if err != nil {
		return err
	}
	zw := zip.NewWriter(f)
	writeEntry := func(name string, data []byte, store bool) error {
		h := &zip.FileHeader{Name: name, Method: zip.Deflate}
		if store {
			h.Method = zip.Store
		}
		h.Modified = time.Now()
		w, err := zw.CreateHeader(h)
		if err != nil {
			return err
		}
		_, err = w.Write(data)
		return err
	}
	if manifest != nil {
		if err := writeEntry("META-INF/MANIFEST.MF", manifest, storeOnly); err != nil {
			f.Close()
			os.Remove(tmp)
			return err
		}
	}
	for _, e := range entries {
		if e.name == "META-INF/MANIFEST.MF" && manifest != nil {
			continue
		}
		if err := writeEntry(e.name, e.data, storeOnly); err != nil {
			f.Close()
			os.Remove(tmp)
			return err
		}
	}
	if err := zw.Close(); err != nil {
		f.Close()
		os.Remove(tmp)
		return err
	}
	if err := f.Close(); err != nil {
		os.Remove(tmp)
		return err
	}
	return os.Rename(tmp, path)
}

func runJar(args []string) int {
	if len(args) > 0 && strings.HasPrefix(args[0], "-") && !strings.HasPrefix(args[0], "--") && len(args[0]) > 2 {
		args = append([]string{args[0][1:]}, args[1:]...)
	}
	o, err := parseJarArgs(args)
	if err != nil {
		return toolFail("jar", err)
	}
	modeCount := 0
	for _, b := range []bool{o.create, o.list, o.extract, o.update} {
		if b {
			modeCount++
		}
	}
	if modeCount != 1 || o.jarFile == "" {
		return toolFail("jar", fmt.Errorf("specify one of c, t, x, u and a jar file"))
	}
	if o.list {
		zr, err := zip.OpenReader(o.jarFile)
		if err != nil {
			return toolFail("jar", err)
		}
		defer zr.Close()
		for _, f := range zr.File {
			if o.verbose {
				fmt.Printf("%8d %s %s\n", f.UncompressedSize64, f.Modified.Format("2006-01-02 15:04"), f.Name)
			} else {
				fmt.Println(f.Name)
			}
		}
		return 0
	}
	if o.extract {
		zr, err := zip.OpenReader(o.jarFile)
		if err != nil {
			return toolFail("jar", err)
		}
		defer zr.Close()
		for _, f := range zr.File {
			name := filepath.FromSlash(f.Name)
			if filepath.IsAbs(name) || strings.HasPrefix(filepath.Clean(name), "..") {
				continue
			}
			if f.FileInfo().IsDir() {
				if err := os.MkdirAll(name, 0o755); err != nil {
					return toolFail("jar", err)
				}
				continue
			}
			if err := os.MkdirAll(filepath.Dir(name), 0o755); err != nil {
				return toolFail("jar", err)
			}
			rc, err := f.Open()
			if err != nil {
				return toolFail("jar", err)
			}
			data, err := io.ReadAll(rc)
			rc.Close()
			if err != nil {
				return toolFail("jar", err)
			}
			if err := os.WriteFile(name, data, 0o644); err != nil {
				return toolFail("jar", err)
			}
			if o.verbose {
				fmt.Printf("inflated: %s\n", f.Name)
			}
		}
		return 0
	}
	// create or update
	entries, err := jarCollectOperands(o.operands)
	if err != nil {
		return toolFail("jar", err)
	}
	if o.update {
		zr, err := zip.OpenReader(o.jarFile)
		if err != nil {
			return toolFail("jar", err)
		}
		var existing []jarInputEntry
		var manifest []byte
		for _, f := range zr.File {
			rc, err := f.Open()
			if err != nil {
				zr.Close()
				return toolFail("jar", err)
			}
			data, err := io.ReadAll(rc)
			rc.Close()
			if err != nil {
				zr.Close()
				return toolFail("jar", err)
			}
			if f.Name == "META-INF/MANIFEST.MF" {
				manifest = data
				continue
			}
			existing = append(existing, jarInputEntry{name: f.Name, data: data})
		}
		zr.Close()
		byName := map[string]int{}
		for i, e := range existing {
			byName[e.name] = i
		}
		for _, e := range entries {
			if idx, ok := byName[e.name]; ok {
				existing[idx] = e
			} else {
				byName[e.name] = len(existing)
				existing = append(existing, e)
			}
		}
		newManifest, err := jarBuildManifest(o, manifest)
		if err != nil {
			return toolFail("jar", err)
		}
		if err := jarWriteZip(o.jarFile, existing, newManifest, o.storeOnly); err != nil {
			return toolFail("jar", err)
		}
		return 0
	}
	manifest, err := jarBuildManifest(o, nil)
	if err != nil {
		return toolFail("jar", err)
	}
	if err := jarWriteZip(o.jarFile, entries, manifest, o.storeOnly); err != nil {
		return toolFail("jar", err)
	}
	return 0
}

// ---------------- javap ----------------

func toolModifiers(flags uint16, kind string) string {
	var m []string
	if flags&classfile.AccPublic != 0 {
		m = append(m, "public")
	}
	if flags&classfile.AccProtected != 0 {
		m = append(m, "protected")
	}
	if flags&classfile.AccPrivate != 0 {
		m = append(m, "private")
	}
	if flags&classfile.AccAbstract != 0 && kind != "field" {
		m = append(m, "abstract")
	}
	if flags&classfile.AccStatic != 0 {
		m = append(m, "static")
	}
	if flags&classfile.AccFinal != 0 {
		m = append(m, "final")
	}
	if flags&classfile.AccInterface != 0 && kind == "class" {
		m = append(m, "interface")
	}
	if flags&classfile.AccNative != 0 {
		m = append(m, "native")
	}
	if flags&classfile.AccSynchronized != 0 && kind == "method" {
		m = append(m, "synchronized")
	}
	if flags&classfile.AccEnum != 0 {
		m = append(m, "enum")
	}
	if flags&classfile.AccAnnotation != 0 {
		m = append(m, "annotation")
	}
	if flags&classfile.AccVolatile != 0 && kind == "field" {
		m = append(m, "volatile")
	}
	if flags&classfile.AccTransient != 0 && kind == "field" {
		m = append(m, "transient")
	}
	if flags&classfile.AccVarargs != 0 && kind == "method" {
		m = append(m, "varargs")
	}
	if flags&classfile.AccStrict != 0 {
		m = append(m, "strictfp")
	}
	return strings.Join(m, " ")
}

func descriptorJava(desc string) string {
	i := 0
	var parse func() string
	parse = func() string {
		if i >= len(desc) {
			return ""
		}
		switch desc[i] {
		case '[':
			i++
			return parse() + "[]"
		case 'L':
			j := strings.IndexByte(desc[i:], ';')
			if j < 0 {
				return desc[i+1:]
			}
			name := desc[i+1 : i+j]
			i += j + 1
			return strings.ReplaceAll(name, "/", ".")
		case 'B':
			i++
			return "byte"
		case 'C':
			i++
			return "char"
		case 'D':
			i++
			return "double"
		case 'F':
			i++
			return "float"
		case 'I':
			i++
			return "int"
		case 'J':
			i++
			return "long"
		case 'S':
			i++
			return "short"
		case 'Z':
			i++
			return "boolean"
		case 'V':
			i++
			return "void"
		}
		i++
		return string(desc[i-1])
	}
	return parse()
}

func typeJava(t classfile.Type) string {
	switch t.Kind {
	case classfile.Object:
		return strings.ReplaceAll(t.Name, "/", ".")
	case classfile.Array:
		n := t.Array
		if n == 0 {
			n = strings.Count(t.Name, "[")
		}
		base := t.Name
		if n > 0 && len(base) >= n {
			base = base[n:]
		}
		switch {
		case strings.HasPrefix(base, "L") && strings.HasSuffix(base, ";"):
			base = strings.ReplaceAll(base[1:len(base)-1], "/", ".")
		case base == "Z":
			base = "boolean"
		case base == "B":
			base = "byte"
		case base == "C":
			base = "char"
		case base == "S":
			base = "short"
		case base == "I":
			base = "int"
		case base == "J":
			base = "long"
		case base == "F":
			base = "float"
		case base == "D":
			base = "double"
		}
		return base + strings.Repeat("[]", n)
	default:
		return t.Kind.String()
	}
}

func methodSignatureJava(owner, name, desc string) string {
	sig, err := classfile.ParseMethodSig(desc)
	if err != nil {
		return name + desc
	}
	params := make([]string, 0, len(sig.Params))
	for _, p := range sig.Params {
		params = append(params, typeJava(p))
	}
	if name == "<init>" {
		name = strings.ReplaceAll(owner, "/", ".")
		if i := strings.LastIndexByte(name, '.'); i >= 0 {
			name = name[i+1:]
		}
	} else if name == "<clinit>" {
		name = "static {}"
	}
	return fmt.Sprintf("%s %s(%s)", typeJava(sig.Return), name, strings.Join(params, ", "))
}

func javapOpcodeName(op byte) string {
	if n := classfile.OpcodeName(op); !strings.HasPrefix(n, "op_0x") {
		return n
	}
	names := map[byte]string{
		0x02: "iconst_m1", 0x03: "iconst_0", 0x04: "iconst_1", 0x05: "iconst_2",
		0x06: "iconst_3", 0x07: "iconst_4", 0x08: "iconst_5",
		0x09: "lconst_0", 0x0a: "lconst_1", 0x0b: "fconst_0", 0x0c: "fconst_1",
		0x0d: "fconst_2", 0x0e: "dconst_0", 0x0f: "dconst_1",
		0x1a: "iload_0", 0x1b: "iload_1", 0x1c: "iload_2", 0x1d: "iload_3",
		0x1e: "lload_0", 0x1f: "lload_1", 0x20: "lload_2", 0x21: "lload_3",
		0x22: "fload_0", 0x23: "fload_1", 0x24: "fload_2", 0x25: "fload_3",
		0x26: "dload_0", 0x27: "dload_1", 0x28: "dload_2", 0x29: "dload_3",
		0x2a: "aload_0", 0x2b: "aload_1", 0x2c: "aload_2", 0x2d: "aload_3",
		0x3b: "istore_0", 0x3c: "istore_1", 0x3d: "istore_2", 0x3e: "istore_3",
		0x3f: "lstore_0", 0x40: "lstore_1", 0x41: "lstore_2", 0x42: "lstore_3",
		0x43: "fstore_0", 0x44: "fstore_1", 0x45: "fstore_2", 0x46: "fstore_3",
		0x47: "dstore_0", 0x48: "dstore_1", 0x49: "dstore_2", 0x4a: "dstore_3",
		0x4b: "astore_0", 0x4c: "astore_1", 0x4d: "astore_2", 0x4e: "astore_3",
		0xc2: "monitorenter", 0xc3: "monitorexit", 0xca: "breakpoint",
		0xfe: "impdep1", 0xff: "impdep2",
	}
	if n, ok := names[op]; ok {
		return n
	}
	return fmt.Sprintf("op_0x%02x", op)
}

func javapInline(cf *classfile.Class, in classfile.Instr) string {
	pool := cf.Pool
	var arg string
	switch in.Op {
	case classfile.OpBipush:
		arg = fmt.Sprint(in.I8)
	case classfile.OpSipush:
		arg = fmt.Sprint(in.I16)
	case classfile.OpLdc, classfile.OpLdcW, classfile.OpLdc2W:
		switch pool.Tag(in.Idx) {
		case classfile.TagInteger:
			arg = fmt.Sprint(pool.IntConst(in.Idx))
		case classfile.TagFloat:
			arg = fmt.Sprint(pool.FloatConst(in.Idx))
		case classfile.TagLong:
			arg = fmt.Sprint(pool.LongConst(in.Idx))
		case classfile.TagDouble:
			arg = fmt.Sprint(pool.DoubleConst(in.Idx))
		case classfile.TagString:
			arg = strconv.Quote(pool.StringConst(in.Idx))
		case classfile.TagClass:
			arg = "class " + strings.ReplaceAll(pool.ClassName(in.Idx), "/", ".")
		case classfile.TagMethodHandle:
			k, o, n, d := pool.MethodHandle(in.Idx)
			arg = fmt.Sprintf("MethodHandle #%d:%d %s.%s:%s", in.Idx, k, o, n, d)
		default:
			arg = fmt.Sprintf("#%d", in.Idx)
		}
	case classfile.OpGetstatic, classfile.OpPutstatic, classfile.OpGetfield, classfile.OpPutfield:
		o, n, d := pool.Member(in.Idx)
		arg = fmt.Sprintf("// Field %s.%s:%s", strings.ReplaceAll(o, "/", "."), n, d)
	case classfile.OpInvokevirtual, classfile.OpInvokespecial, classfile.OpInvokestatic, classfile.OpInvokeinterface:
		o, n, d := pool.Member(in.Idx)
		arg = fmt.Sprintf("// Method %s.%s:%s", strings.ReplaceAll(o, "/", "."), n, d)
	case classfile.OpInvokedynamic:
		_, n, d := pool.InvokeDynamic(in.Idx)
		arg = fmt.Sprintf("// InvokeDynamic #%d:%s:%s", in.Idx, n, d)
	case classfile.OpNew, classfile.OpAnewarray, classfile.OpCheckcast, classfile.OpInstanceof:
		arg = "class " + strings.ReplaceAll(pool.ClassName(in.Idx), "/", ".")
	case classfile.OpMultianewarray:
		arg = fmt.Sprintf("class %s,  %d", strings.ReplaceAll(pool.ClassName(in.Idx), "/", "."), in.U16)
	case classfile.OpNewarray:
		names := map[uint16]string{4: "boolean", 5: "char", 6: "float", 7: "double", 8: "byte", 9: "short", 10: "int", 11: "long"}
		arg = names[in.U16]
	case classfile.OpIinc:
		arg = fmt.Sprintf("%d, %d", in.U16, in.I16)
	case classfile.OpIload, classfile.OpLload, classfile.OpFload, classfile.OpDload, classfile.OpAload,
		classfile.OpIstore, classfile.OpLstore, classfile.OpFstore, classfile.OpDstore, classfile.OpAstore, classfile.OpRet:
		arg = fmt.Sprint(in.U16)
	case classfile.OpWide:
		if in.WideOp == classfile.OpIinc {
			arg = fmt.Sprintf("%d, %d", in.U16, in.I16)
		} else {
			arg = fmt.Sprint(in.U16)
		}
	default:
		if in.IsBranch() {
			arg = fmt.Sprint(in.Off)
		} else if in.Op == classfile.OpTableswitch || in.Op == classfile.OpLookupswitch {
			var parts []string
			for _, t := range in.Jmp {
				parts = append(parts, strconv.Itoa(t))
			}
			arg = "{ " + strings.Join(parts, ", ") + " }"
		}
	}
	if arg == "" {
		return javapOpcodeName(in.Op)
	}
	return javapOpcodeName(in.Op) + " " + arg
}

func javapResolveClass(cp []string, name string) ([]byte, string, error) {
	if strings.HasSuffix(name, ".class") {
		data, err := os.ReadFile(name)
		return data, name, err
	}
	internal := strings.ReplaceAll(strings.TrimSuffix(name, ".class"), ".", "/") + ".class"
	for _, entry := range cp {
		st, err := os.Stat(entry)
		if err != nil {
			continue
		}
		if st.IsDir() {
			p := filepath.Join(entry, filepath.FromSlash(internal))
			if data, err := os.ReadFile(p); err == nil {
				return data, p, nil
			}
		} else if strings.HasSuffix(entry, ".jar") {
			zr, err := zip.OpenReader(entry)
			if err != nil {
				continue
			}
			for _, f := range zr.File {
				if f.Name == internal {
					rc, err := f.Open()
					if err != nil {
						zr.Close()
						break
					}
					data, _ := io.ReadAll(rc)
					rc.Close()
					zr.Close()
					return data, entry + ":" + f.Name, nil
				}
			}
			zr.Close()
		}
	}
	// Also try the current directory by default.
	p := filepath.FromSlash(internal)
	if data, err := os.ReadFile(p); err == nil {
		return data, p, nil
	}
	return nil, "", fmt.Errorf("class %s not found", name)
}

func runJavap(args []string) int {
	showCode, showPrivate, showSigs, verbose := false, false, false, false
	var cp []string
	var classes []string
	for i := 0; i < len(args); i++ {
		a := args[i]
		switch {
		case a == "-c":
			showCode = true
		case a == "-p" || a == "-private":
			showPrivate = true
		case a == "-s":
			showSigs = true
		case a == "-v":
			verbose = true
			showCode = true
		case a == "-l":
		case a == "-classpath" || a == "-cp":
			i++
			if i < len(args) {
				cp = append(cp, filepath.SplitList(args[i])...)
			}
		case strings.HasPrefix(a, "-classpath="):
			cp = append(cp, filepath.SplitList(strings.TrimPrefix(a, "-classpath="))...)
		case a == "-sysinfo":
		case a == "-h" || a == "--help":
			fmt.Println("usage: jc javap [-c] [-p] [-s] [-cp <path>] <class>...")
			return 0
		case strings.HasPrefix(a, "-"):
			// ignore unknown flags for compatibility
		default:
			classes = append(classes, a)
		}
	}
	if len(classes) == 0 {
		return toolFail("javap", fmt.Errorf("usage: jc javap [-c] [-p] <class>..."))
	}
	for _, name := range classes {
		data, origin, err := javapResolveClass(cp, name)
		if err != nil {
			fmt.Fprintln(os.Stderr, "jc: javap:", err)
			continue
		}
		cf, err := classfile.Parse(data)
		if err != nil {
			fmt.Fprintln(os.Stderr, "jc: javap:", err)
			continue
		}
		_ = origin
		if verbose {
			fmt.Printf("Classfile %s (version %d.%d)\n", origin, cf.Major, cf.Minor)
		}
		if cf.SourceFile != "" {
			fmt.Printf("Compiled from \"%s\"\n", cf.SourceFile)
		}
		mods := toolModifiers(cf.AccessFlags, "class")
		kind := "class"
		if cf.IsInterface() {
			kind = "interface"
		}
		nameJava := strings.ReplaceAll(cf.Name, "/", ".")
		header := strings.TrimSpace(mods + " " + kind + " " + nameJava)
		if cf.SuperName != "" && cf.SuperName != "java/lang/Object" {
			header += " extends " + strings.ReplaceAll(cf.SuperName, "/", ".")
		}
		if len(cf.Interfaces) > 0 {
			var ifs []string
			for _, in := range cf.Interfaces {
				ifs = append(ifs, strings.ReplaceAll(in, "/", "."))
			}
			header += " implements " + strings.Join(ifs, ", ")
		}
		fmt.Println(header + " {")
		for _, f := range cf.Fields {
			if !showPrivate && f.AccessFlags&classfile.AccPrivate != 0 {
				continue
			}
			fm := toolModifiers(f.AccessFlags, "field")
			fmt.Printf("  %s %s %s;\n", fm, descriptorJava(f.Descriptor), f.Name)
			if showSigs {
				fmt.Printf("    descriptor: %s\n", f.Descriptor)
			}
		}
		for _, m := range cf.Methods {
			if !showPrivate && m.AccessFlags&classfile.AccPrivate != 0 && !showCode {
				continue
			}
			mm := toolModifiers(m.AccessFlags, "method")
			sig := methodSignatureJava(cf.Name, m.Name, m.Descriptor)
			if strings.TrimSpace(mm) != "" {
				fmt.Printf("  %s %s;\n", mm, sig)
			} else {
				fmt.Printf("  %s;\n", sig)
			}
			if showSigs {
				fmt.Printf("    descriptor: %s\n", m.Descriptor)
			}
			if showCode && m.Code != nil {
				fmt.Println("    Code:")
				instrs, err := classfile.Decode(m.Code.Bytes)
				if err != nil {
					fmt.Printf("      <invalid code: %v>\n", err)
					continue
				}
				for _, in := range instrs {
					fmt.Printf("       %3d: %s\n", in.PC, javapInline(cf, in))
				}
			}
		}
		fmt.Println("}")
	}
	return 0
}

// ---------------- jdeps ----------------

func jdepsClassesFromInput(path string) ([]*classfile.Class, string, error) {
	st, err := os.Stat(path)
	if err != nil {
		// maybe class name
		data, _, err2 := javapResolveClass(nil, path)
		if err2 != nil {
			return nil, "", err
		}
		cf, err2 := classfile.Parse(data)
		if err2 != nil {
			return nil, "", err2
		}
		return []*classfile.Class{cf}, path, nil
	}
	if st.IsDir() {
		var classes []*classfile.Class
		err := filepath.Walk(path, func(p string, info os.FileInfo, err error) error {
			if err != nil || info.IsDir() || !strings.HasSuffix(p, ".class") {
				return nil
			}
			data, err := os.ReadFile(p)
			if err != nil {
				return nil
			}
			if cf, err := classfile.Parse(data); err == nil {
				classes = append(classes, cf)
			}
			return nil
		})
		return classes, path, err
	}
	if strings.HasSuffix(path, ".jar") {
		zr, err := zip.OpenReader(path)
		if err != nil {
			return nil, path, err
		}
		defer zr.Close()
		var classes []*classfile.Class
		for _, f := range zr.File {
			if !strings.HasSuffix(f.Name, ".class") || strings.HasPrefix(f.Name, "META-INF/") || strings.HasSuffix(f.Name, "module-info.class") {
				continue
			}
			rc, err := f.Open()
			if err != nil {
				continue
			}
			data, _ := io.ReadAll(rc)
			rc.Close()
			if cf, err := classfile.Parse(data); err == nil {
				classes = append(classes, cf)
			}
		}
		return classes, path, nil
	}
	data, err := os.ReadFile(path)
	if err != nil {
		return nil, path, err
	}
	cf, err := classfile.Parse(data)
	if err != nil {
		return nil, path, err
	}
	return []*classfile.Class{cf}, path, nil
}

func jdepsRefsFromDesc(desc string, out map[string]bool) {
	for i := 0; i < len(desc); i++ {
		if desc[i] == 'L' {
			j := strings.IndexByte(desc[i:], ';')
			if j < 0 {
				break
			}
			cls := desc[i+1 : i+j]
			if slash := strings.LastIndexByte(cls, '/'); slash > 0 {
				out[cls[:slash]] = true
			}
			i += j
		}
	}
}

func jdepsReferencedPackages(cf *classfile.Class) map[string]bool {
	out := map[string]bool{}
	pool := cf.Pool
	for i := 1; i < len(pool); i++ {
		switch pool.Tag(uint16(i)) {
		case classfile.TagClass:
			name := pool.ClassName(uint16(i))
			if slash := strings.LastIndexByte(name, '/'); slash > 0 {
				out[name[:slash]] = true
			}
		case classfile.TagFieldref, classfile.TagMethodref, classfile.TagInterfaceMethodref:
			owner, _, desc := pool.Member(uint16(i))
			if slash := strings.LastIndexByte(owner, '/'); slash > 0 {
				out[owner[:slash]] = true
			}
			jdepsRefsFromDesc(desc, out)
		case classfile.TagMethodType:
			jdepsRefsFromDesc(pool.MethodType(uint16(i)), out)
		case classfile.TagInvokeDynamic:
			_, _, desc := pool.InvokeDynamic(uint16(i))
			jdepsRefsFromDesc(desc, out)
		case classfile.TagDynamic:
			_, _, desc := pool.Dynamic(uint16(i))
			jdepsRefsFromDesc(desc, out)
		}
	}
	return out
}

func jdepsTargetForPackage(pkg string) string {
	if mod := compile.JDKModuleForPackage(pkg); mod != "" {
		return mod
	}
	return strings.ReplaceAll(pkg, "/", ".")
}

func runJdeps(args []string) int {
	summary, verbose := false, false
	var inputs []string
	for i := 0; i < len(args); i++ {
		a := args[i]
		switch {
		case a == "-s" || a == "-summary":
			summary = true
		case a == "-v" || strings.HasPrefix(a, "-verbose"):
			verbose = true
			summary = false
		case a == "-cp" || a == "-classpath" || a == "--class-path":
			i++
			if i < len(args) {
				_ = args[i]
			}
		case strings.HasPrefix(a, "-cp=") || strings.HasPrefix(a, "--class-path="):
		case a == "-h" || a == "--help":
			fmt.Println("usage: jc jdeps [-s] [-v] <jar|class|dir>...")
			return 0
		case strings.HasPrefix(a, "-"):
			// ignore other flags
		default:
			inputs = append(inputs, a)
		}
	}
	if len(inputs) == 0 {
		return toolFail("jdeps", fmt.Errorf("missing input"))
	}
	for _, in := range inputs {
		classes, label, err := jdepsClassesFromInput(in)
		if err != nil {
			return toolFail("jdeps", err)
		}
		selfPkgs := map[string]bool{}
		for _, cf := range classes {
			if slash := strings.LastIndexByte(cf.Name, '/'); slash > 0 {
				selfPkgs[cf.Name[:slash]] = true
			}
		}
		summaryDeps := map[string]bool{}
		type classLine struct {
			name string
			deps map[string]bool
		}
		var lines []classLine
		for _, cf := range classes {
			deps := jdepsReferencedPackages(cf)
			agg := map[string]bool{}
			for pkg := range deps {
				if selfPkgs[pkg] {
					continue
				}
				t := jdepsTargetForPackage(pkg)
				agg[t] = true
				summaryDeps[t] = true
			}
			lines = append(lines, classLine{name: strings.ReplaceAll(cf.Name, "/", "."), deps: agg})
		}
		if verbose {
			for _, l := range lines {
				if len(l.deps) == 0 {
					continue
				}
				fmt.Printf("%s\n", l.name)
				var ds []string
				for d := range l.deps {
					ds = append(ds, d)
				}
				sort.Strings(ds)
				for _, d := range ds {
					fmt.Printf("   -> %s\n", d)
				}
			}
		} else if summary {
			var ds []string
			for d := range summaryDeps {
				ds = append(ds, d)
			}
			sort.Strings(ds)
			for _, d := range ds {
				fmt.Printf("%s -> %s\n", label, d)
			}
			if len(ds) == 0 {
				fmt.Printf("%s ->\n", label)
			}
		} else {
			for _, l := range lines {
				var ds []string
				for d := range l.deps {
					ds = append(ds, d)
				}
				sort.Strings(ds)
				for _, d := range ds {
					fmt.Printf("%s -> %s\n", l.name, d)
				}
			}
		}
	}
	return 0
}

// ---------------- jfr ----------------

const jfrMagic = "JCJFR1\x00\x00"

func jfrSummary(path string) error {
	data, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	if len(data) < 8 || string(data[:8]) != jfrMagic {
		return fmt.Errorf("not a JC JFR recording file")
	}
	off := 8
	readU32 := func() (uint32, error) {
		if off+4 > len(data) {
			return 0, io.ErrUnexpectedEOF
		}
		v := binary.BigEndian.Uint32(data[off:])
		off += 4
		return v, nil
	}
	readU64 := func() (uint64, error) {
		if off+8 > len(data) {
			return 0, io.ErrUnexpectedEOF
		}
		v := binary.BigEndian.Uint64(data[off:])
		off += 8
		return v, nil
	}
	readStr := func() (string, error) {
		n, err := readU32()
		if err != nil {
			return "", err
		}
		if off+int(n) > len(data) {
			return "", io.ErrUnexpectedEOF
		}
		s := string(data[off : off+int(n)])
		off += int(n)
		return s, nil
	}
	count, err := readU32()
	if err != nil {
		return err
	}
	fmt.Printf("JFR recording: %s (%d events)\n", path, count)
	types := map[string]int{}
	for i := uint32(0); i < count; i++ {
		name, err := readStr()
		if err != nil {
			return err
		}
		types[name]++
		start, err := readU64()
		if err != nil {
			return err
		}
		end, err := readU64()
		if err != nil {
			return err
		}
		nf, err := readU32()
		if err != nil {
			return err
		}
		fmt.Printf("%s start=%dns end=%dns duration=%dns\n", name, start, end, end-start)
		for j := uint32(0); j < nf; j++ {
			fn, err := readStr()
			if err != nil {
				return err
			}
			if _, err := readU32(); err != nil {
				return err
			}
			fv, err := readStr()
			if err != nil {
				return err
			}
			fmt.Printf("  %s = %s\n", fn, fv)
		}
	}
	var names []string
	for n := range types {
		names = append(names, n)
	}
	sort.Strings(names)
	for _, n := range names {
		fmt.Printf("%s: %d\n", n, types[n])
	}
	return nil
}

func execHostTool(name string, args []string) int {
	path := name
	if jh := os.Getenv("JAVA_HOME"); jh != "" {
		cand := filepath.Join(jh, "bin", name)
		if st, err := os.Stat(cand); err == nil && !st.IsDir() {
			path = cand
		}
	}
	cmd := exec.Command(path, args...)
	cmd.Stdin, cmd.Stdout, cmd.Stderr = os.Stdin, os.Stdout, os.Stderr
	if err := cmd.Run(); err != nil {
		if ee, ok := err.(*exec.ExitError); ok {
			return ee.ExitCode()
		}
		fmt.Fprintf(os.Stderr, "jc: %s: %v\n", name, err)
		return 1
	}
	return 0
}

func runJfr(args []string) int {
	if len(args) > 0 && (args[0] == "summary" || args[0] == "print") {
		if len(args) < 2 {
			fmt.Fprintln(os.Stderr, "jc: jfr: missing recording file")
			return 2
		}
		if data, err := os.ReadFile(args[1]); err == nil && len(data) >= 8 && string(data[:8]) == jfrMagic {
			if err := jfrSummary(args[1]); err != nil {
				return toolFail("jfr", err)
			}
			return 0
		}
	}
	return execHostTool("jfr", args)
}

func runJshell(args []string) int {
	return execHostTool("jshell", args)
}
