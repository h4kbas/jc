package compile

import (
	"sort"
	"strings"
	"time"

	"github.com/h4kbas/jc/internal/classfile"
)

// CompileIssue is one method (or compiler phase) that failed to lower.
type CompileIssue struct {
	Method  string `json:"method"`
	Error   string `json:"error"`
	Stubbed bool   `json:"stubbed,omitempty"`
}

// Dependency describes one unsupported class, method, field or bootstrap that
// prevents an input from being fully supported natively.
type Dependency struct {
	Kind   string `json:"kind"`
	Name   string `json:"name"`
	UsedBy string `json:"usedBy,omitempty"`
	Reason string `json:"reason,omitempty"`
}

// CheckTimings breaks a compatibility check into its major phases so slow or
// timed-out dense class graphs can be diagnosed from the JSON report.
type CheckTimings struct {
	ClassLoadMs       int64 `json:"classLoadMs"`
	LayoutMs          int64 `json:"layoutMs"`
	BuildVtablesMs    int64 `json:"buildVtablesMs"`
	CollectIndyMs     int64 `json:"collectIndyMs"`
	MarkMonomorphicMs int64 `json:"markMonomorphicMs"`
	ReachabilityMs    int64 `json:"reachabilityMs"`
	ScanMs            int64 `json:"scanMs"`
	CompileMs         int64 `json:"compileMs"`
	TotalMs           int64 `json:"totalMs"`
}

// CheckResult is the compatibility report for one native compilation unit.
type CheckResult struct {
	MainClass               string         `json:"mainClass"`
	Supported               bool           `json:"supported"`
	Buildable               bool           `json:"buildable"`
	TimedOut                bool           `json:"timedOut,omitempty"`
	TimeoutPhase            string         `json:"timeoutPhase,omitempty"`
	Timings                 *CheckTimings  `json:"timings,omitempty"`
	ApplicationDependencies []string       `json:"applicationDependencies,omitempty"`
	JDKDependencies         []string       `json:"jdkDependencies,omitempty"`
	UnsupportedDependencies []Dependency   `json:"unsupportedDependencies,omitempty"`
	Issues                  []CompileIssue `json:"issues,omitempty"`
	Error                   string         `json:"error,omitempty"`
}

// Check dry-runs lowering for a loaded world and reports whether its reachable
// dependencies are fully supported by jc's native compiler. Supported is true
// only when every reachable dependency compiles without fallback stubs;
// Buildable reports whether `jc build` itself would succeed (reflection-only
// methods may be emitted as throwing stubs).
func (w *World) Check() *CheckResult {
	start := time.Now()
	w.setPhase("scan")
	res := &CheckResult{MainClass: w.MainClass}
	seenClass := map[string]bool{}
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil || ci.IsArray || seenClass[name] {
			continue
		}
		seenClass[name] = true
		switch {
		case ci.CF != nil:
			res.ApplicationDependencies = append(res.ApplicationDependencies, name)
		case isJdkClass(name):
			res.JDKDependencies = append(res.JDKDependencies, name)
		}
	}
	sort.Strings(res.ApplicationDependencies)
	sort.Strings(res.JDKDependencies)

	deps := w.scanUnsupportedDependencies()
	restricted := w.scanRestrictedDependencies(w.TargetRestrictions)
	deps = append(deps, restricted...)
	w.Timings.ScanMs = time.Since(start).Milliseconds()
	seenDep := map[string]bool{}
	addDep := func(d Dependency) {
		key := d.Kind + "|" + d.Name + "|" + d.UsedBy
		if seenDep[key] {
			return
		}
		seenDep[key] = true
		res.UnsupportedDependencies = append(res.UnsupportedDependencies, d)
	}
	for _, d := range deps {
		addDep(d)
	}

	w.issues = nil
	w.collectErrors = true
	w.checkOnly = true
	compileStart := time.Now()
	w.setPhase("compile")
	_, err := w.Compile(w.MainClass)
	w.collectErrors = false
	w.checkOnly = false
	w.Timings.CompileMs = time.Since(compileStart).Milliseconds()
	w.setPhase("done")
	res.Issues = append(res.Issues, w.issues...)
	res.Buildable = err == nil
	for _, issue := range res.Issues {
		if !issue.Stubbed {
			res.Buildable = false
		}
		addDep(dependencyForIssue(issue))
	}
	var missingClasses []string
	for _, name := range w.Order {
		if ci := w.Classes[name]; ci != nil && ci.Missing {
			missingClasses = append(missingClasses, name)
			res.Buildable = false
		}
	}
	if len(missingClasses) > 0 {
		hasClassDep := map[string]bool{}
		for _, d := range res.UnsupportedDependencies {
			if d.Kind == "class" {
				hasClassDep[d.Name] = true
			}
		}
		for _, name := range missingClasses {
			if !hasClassDep[name] {
				addDep(Dependency{Kind: "class", Name: name, Reason: "class not found on classpath"})
			}
		}
	}
	if err != nil {
		res.Error = err.Error()
		res.Buildable = false
		addDep(Dependency{Kind: "compile", Name: "input", Reason: err.Error()})
	}
	sort.SliceStable(res.UnsupportedDependencies, func(i, j int) bool {
		a, b := res.UnsupportedDependencies[i], res.UnsupportedDependencies[j]
		if a.Kind != b.Kind {
			return a.Kind < b.Kind
		}
		if a.Name != b.Name {
			return a.Name < b.Name
		}
		return a.UsedBy < b.UsedBy
	})
	if len(restricted) > 0 {
		res.Buildable = false
	}
	res.Supported = res.Buildable && len(res.UnsupportedDependencies) == 0 && len(res.Issues) == 0
	timings := w.Timings
	timings.TotalMs = timings.ClassLoadMs + timings.LayoutMs + timings.BuildVtablesMs +
		timings.CollectIndyMs + timings.MarkMonomorphicMs + timings.ReachabilityMs +
		timings.ScanMs + timings.CompileMs
	res.Timings = &timings
	return res
}

func dependencyForIssue(issue CompileIssue) Dependency {
	msg := issue.Error
	patterns := []struct {
		kind   string
		prefix string
	}{
		{"method", "no method "},
		{"method", "no implementation for "},
		{"field", "no field "},
		{"field", "no static field "},
		{"class", "unknown class "},
		{"bootstrap", "unsupported bootstrap "},
	}
	for _, p := range patterns {
		if i := strings.Index(msg, p.prefix); i >= 0 {
			name := strings.TrimSpace(msg[i+len(p.prefix):])
			return Dependency{Kind: p.kind, Name: name, UsedBy: issue.Method, Reason: msg}
		}
	}
	kind := "compile"
	name := issue.Method
	if name == "" {
		name = "input"
	}
	return Dependency{Kind: kind, Name: name, UsedBy: issue.Method, Reason: msg}
}

// scanUnsupportedDependencies walks the reachable bytecode and reports JDK
// classes/methods/fields/bootstraps that the runtime does not provide. It
// complements the lowering dry run by collecting every unsupported reference
// rather than only the first error in each method.
func (w *World) scanUnsupportedDependencies() []Dependency {
	var out []Dependency
	seen := map[string]bool{}
	add := func(kind, name, usedBy, reason string) {
		if name == "" {
			return
		}
		key := kind + "|" + name + "|" + usedBy
		if seen[key] {
			return
		}
		seen[key] = true
		out = append(out, Dependency{Kind: kind, Name: name, UsedBy: usedBy, Reason: reason})
	}
	var checkClass func(name, usedBy, reason string)
	checkClass = func(name, usedBy, reason string) {
		if name == "" {
			return
		}
		if strings.HasPrefix(name, "[") {
			for strings.HasPrefix(name, "[") {
				name = name[1:]
			}
			if strings.HasPrefix(name, "L") && strings.HasSuffix(name, ";") {
				name = name[1 : len(name)-1]
			} else {
				return
			}
		}
		if ci := w.Classes[name]; ci != nil && ci.CF != nil {
			return
		}
		if ci := w.Classes[name]; ci != nil && ci.Missing {
			add("class", name, usedBy, "class not found on classpath")
			return
		}
		if !isJdkClass(name) {
			return
		}
		if _, ok := builtinClass(name); ok {
			return
		}
		add("class", name, usedBy, reason)
	}
	checkIndy := func(cf *classfile.Class, idx uint16, usedBy string) {
		bsmIdx, _, desc := cf.Pool.InvokeDynamic(idx)
		bsm := cf.Bootstrap(bsmIdx)
		if bsm == nil {
			add("bootstrap", "invokedynamic #"+itoa(int(idx)), usedBy, "bootstrap method is missing")
			return
		}
		_, owner, bsmName, _ := cf.Pool.MethodHandle(bsm.MethodHandle)
		var err error
		switch owner {
		case "java/lang/invoke/LambdaMetafactory":
			_, err = parseLambdaSite(cf, idx)
		case "java/lang/invoke/StringConcatFactory":
			if _, ok := w.concatSite(cf, idx); !ok {
				add("bootstrap", owner+"."+bsmName, usedBy, "invalid StringConcatFactory call site "+desc)
			}
			return
		case "java/lang/runtime/ObjectMethods":
			_, err = parseRecordSite(cf, idx, bsm)
		case "java/lang/invoke/ConstantBootstraps":
			_, err = w.planConstantBootstrap(cf, idx)
		case "java/lang/runtime/SwitchBootstraps":
			_, err = parseSwitchSite(cf, idx, bsm)
		default:
			var gsite *genericIndySite
			gsite, err = parseGenericIndySite(cf, idx)
			if err == nil {
				_, err = w.lookupGenericIndyBootstrap(gsite)
			}
		}
		if err != nil {
			add("bootstrap", owner+"."+bsmName, usedBy, err.Error())
		}
	}
	checkedOwner := map[string]bool{}
	for _, name := range w.Order {
		ci := w.Classes[name]
		if ci == nil || ci.CF == nil {
			continue
		}
		for _, cfm := range ci.CF.Methods {
			mi := ci.Methods[cfm.Name+cfm.Descriptor]
			if cfm.Code == nil || mi == nil || !w.IsReached(mi.Sym) {
				continue
			}
			usedBy := ci.Name + "." + cfm.Name + cfm.Descriptor
			if !checkedOwner[name] {
				checkedOwner[name] = true
				if ci.Sup != nil && ci.Sup.CF == nil {
					checkClass(ci.Sup.Name, usedBy, "superclass is not supported")
				}
				for _, in := range ci.Ifaces {
					if in != nil && in.CF == nil {
						checkClass(in.Name, usedBy, "interface is not supported")
					}
				}
			}
			for _, ex := range cfm.Code.Exceptions {
				checkClass(ex.CatchType, usedBy, "exception type is not supported")
			}
			ins, err := classfile.Decode(cfm.Code.Bytes)
			if err != nil {
				continue // lowering reports verification/decode errors
			}
			for _, in := range ins {
				switch in.Op {
				case classfile.OpInvokevirtual, classfile.OpInvokespecial,
					classfile.OpInvokestatic, classfile.OpInvokeinterface:
					owner, mname, desc := ci.CF.Pool.Member(in.Idx)
					if owner == "" {
						continue
					}
					if w.intrinsicFor(owner, mname, desc) != nil {
						continue
					}
					if in.Op == classfile.OpInvokeinterface {
						checkClass(owner, usedBy, "interface is not supported")
						continue
					}
					if _, err := w.lookupMethod(owner, mname, desc); err != nil {
						add("method", owner+"."+mname+desc, usedBy, err.Error())
						checkClass(owner, usedBy, "JDK class is not supported")
					}
				case classfile.OpGetstatic, classfile.OpPutstatic:
					owner, fname, desc := ci.CF.Pool.Member(in.Idx)
					if owner == "" {
						continue
					}
					if fname == "TYPE" && desc == "Ljava/lang/Class;" && strings.HasPrefix(owner, "java/") {
						continue
					}
					if _, ok := staticFieldIntrinsic(owner, fname); ok {
						continue
					}
					if _, err := w.StaticField(owner, fname, desc); err != nil {
						add("field", owner+"."+fname+":"+desc, usedBy, err.Error())
						checkClass(owner, usedBy, "JDK class is not supported")
					}
				case classfile.OpGetfield, classfile.OpPutfield:
					owner, fname, desc := ci.CF.Pool.Member(in.Idx)
					if owner == "" {
						continue
					}
					if _, err := w.FieldOffset(owner, fname, desc); err != nil {
						add("field", owner+"."+fname+":"+desc, usedBy, err.Error())
						checkClass(owner, usedBy, "JDK class is not supported")
					}
				case classfile.OpNew, classfile.OpAnewarray, classfile.OpCheckcast,
					classfile.OpInstanceof, classfile.OpMultianewarray:
					checkClass(ci.CF.Pool.ClassName(in.Idx), usedBy, "JDK class is not supported")
				case classfile.OpLdc, classfile.OpLdcW, classfile.OpLdc2W:
					switch ci.CF.Pool.Tag(in.Idx) {
					case classfile.TagClass:
						checkClass(ci.CF.Pool.ClassName(in.Idx), usedBy, "JDK class is not supported")
					case classfile.TagDynamic:
						bsmIdx, _, _ := ci.CF.Pool.Dynamic(in.Idx)
						bsm := ci.CF.Bootstrap(bsmIdx)
						owner := ""
						if bsm != nil {
							_, owner, _, _ = ci.CF.Pool.MethodHandle(bsm.MethodHandle)
						}
						if owner == "java/lang/invoke/ConstantBootstraps" {
							if _, err := w.planConstantBootstrap(ci.CF, in.Idx); err != nil {
								add("bootstrap", "ConstantBootstraps", usedBy, err.Error())
							}
						} else if site, err := parseGenericCondySite(ci.CF, in.Idx); err != nil {
							add("bootstrap", "dynamic", usedBy, err.Error())
						} else if _, err := w.lookupGenericCondyBootstrap(site); err != nil {
							add("bootstrap", site.Owner+"."+site.BsmName, usedBy, err.Error())
						}
					}
				case classfile.OpInvokedynamic:
					checkIndy(ci.CF, in.Idx, usedBy)
				}
			}
		}
	}
	return out
}

func itoa(n int) string {
	if n == 0 {
		return "0"
	}
	var b [20]byte
	i := len(b)
	neg := n < 0
	if neg {
		n = -n
	}
	for n > 0 {
		i--
		b[i] = byte('0' + n%10)
		n /= 10
	}
	if neg {
		i--
		b[i] = '-'
	}
	return string(b[i:])
}
