package compile

import "github.com/h4kbas/jc/internal/classfile"

// TargetRestrictions on World holds platform restriction tokens for targets
// such as iOS where process spawning and dynamic loading are unavailable.
// Tokens come from the driver target table (for example "no-process-spawn").
type targetRestriction struct {
	token  string
	reason string
	match  func(owner, name string) bool
}

var targetRestrictionRules = []targetRestriction{
	{
		token:  "no-process-spawn",
		reason: "process creation is not available on iOS",
		match: func(owner, name string) bool {
			switch owner {
			case "java/lang/ProcessBuilder", "java/lang/Process",
				"java/lang/ProcessBuilder$Redirect", "java/lang/ProcessBuilder$Redirect$Type",
				"java/lang/ProcessHandle", "java/lang/ProcessHandle$Info",
				"java/lang/ProcessHandleImpl", "java/lang/ProcessHandleImpl$Info":
				return true
			case "java/lang/Runtime":
				return name == "exec"
			}
			return false
		},
	},
	{
		token:  "no-dynamic-loading",
		reason: "loading native code at runtime is not available on iOS",
		match: func(owner, name string) bool {
			switch owner {
			case "java/lang/System":
				return name == "load" || name == "loadLibrary" || name == "mapLibraryName"
			case "java/lang/Runtime":
				return name == "load" || name == "loadLibrary"
			}
			return false
		},
	},
}

func activeRestrictionRules(tokens []string) []targetRestriction {
	if len(tokens) == 0 {
		return nil
	}
	want := map[string]bool{}
	for _, t := range tokens {
		want[t] = true
	}
	var out []targetRestriction
	for _, r := range targetRestrictionRules {
		if want[r.token] {
			out = append(out, r)
		}
	}
	return out
}

// scanRestrictedDependencies walks reachable bytecode and reports references
// to APIs forbidden by the selected target's restriction tokens.
func (w *World) scanRestrictedDependencies(tokens []string) []Dependency {
	rules := activeRestrictionRules(tokens)
	if len(rules) == 0 {
		return nil
	}
	var out []Dependency
	seen := map[string]bool{}
	add := func(name, usedBy, reason string) {
		key := "restriction|" + name + "|" + usedBy
		if seen[key] {
			return
		}
		seen[key] = true
		out = append(out, Dependency{Kind: "restriction", Name: name, UsedBy: usedBy, Reason: reason})
	}
	for _, cname := range w.Order {
		ci := w.Classes[cname]
		if ci == nil || ci.CF == nil {
			continue
		}
		for _, cfm := range ci.CF.Methods {
			mi := ci.Methods[cfm.Name+cfm.Descriptor]
			if cfm.Code == nil || mi == nil || !w.IsReached(mi.Sym) {
				continue
			}
			usedBy := ci.Name + "." + cfm.Name + cfm.Descriptor
			ins, err := classfile.Decode(cfm.Code.Bytes)
			if err != nil {
				continue
			}
			for _, in := range ins {
				switch in.Op {
				case classfile.OpInvokevirtual, classfile.OpInvokespecial,
					classfile.OpInvokestatic, classfile.OpInvokeinterface:
					owner, mname, _ := ci.CF.Pool.Member(in.Idx)
					if owner == "" {
						continue
					}
					for _, rule := range rules {
						if rule.match(owner, mname) {
							name := owner
							if mname != "" {
								name += "." + mname
							}
							add(name, usedBy, rule.reason)
						}
					}
				}
			}
		}
	}
	// Deterministic order independent of pool/class traversal details.
	for i := 1; i < len(out); i++ {
		for j := i; j > 0; j-- {
			a, b := out[j-1], out[j]
			if a.Name < b.Name || (a.Name == b.Name && a.UsedBy <= b.UsedBy) {
				break
			}
			out[j-1], out[j] = out[j], out[j-1]
		}
	}
	return out
}

// TargetRestrictionDeps returns target restriction violations for the loaded
// world. The driver calls this before building so forbidden APIs fail early.
func (w *World) TargetRestrictionDeps(tokens []string) []Dependency {
	return w.scanRestrictedDependencies(tokens)
}
