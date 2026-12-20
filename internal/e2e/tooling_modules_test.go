package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestToolingModules(t *testing.T) {
	need(t, "javac")
	jc := buildJC(t)
	root := repoRoot(t)
	m := loadModuleParityManifest(t)
	byName := map[string]moduleParityEntry{}
	for _, e := range m.Modules {
		byName[e.Name] = e
	}
	cases := []struct {
		module string
		want   []string
	}{
		{"jdk.internal.jvmstat", []string{
			"host=localhost", "id=123", "active=true", "uptime=true",
			"version=true", "pattern=true", "attach=true", "cmd=true", "event=true",
		}},
		{"jdk.internal.le", []string{
			"type=dumb", "size=120x40", "flag=true", "ctrl=7",
			"line=hello jline", "hist=1:hello jline", "opt=true",
			"prompt=true", "parsed=jline",
		}},
		{"jdk.internal.vm.ci", []string{
			"kind=Int:1:true:I", "const=1:true:true", "factory=5:true",
			"rt=disabled:JVMCI is not enabled", "prop=true", "empty=true",
			"code=probe:false", "reg=rax:2:CPU", "enum=true:None",
		}},
		{"jdk.jconsole", []string{
			"class=com.sun.tools.jconsole.JConsoleContext", "prop=connectionState",
			"state=CONNECTED", "ctx=true", "tabs=true", "ok",
		}},
		{"jdk.hotspot.agent", []string{
			"modes=0:1:2", "attached=0:true:true", "detach=true",
			"run=true", "name=probe", "vm=8:8:true",
		}},
	}
	for _, tc := range cases {
		tc := tc
		t.Run(tc.module, func(t *testing.T) {
			e, ok := byName[tc.module]
			if !ok {
				t.Fatalf("module %s missing from manifest", tc.module)
			}
			tmp := t.TempDir()
			classes := filepath.Join(tmp, "classes")
			if err := os.MkdirAll(classes, 0o755); err != nil {
				t.Fatal(err)
			}
			src := filepath.Join(root, e.App)
			javac(t, moduleParityJavacArgs(e, classes, src)...)
			bin := filepath.Join(tmp, "main")
			built := run(t, tmp, jc, "build", "-cp", classes, "-o", bin, filepath.Join(classes, "Main.class"))
			if built.code != 0 {
				t.Fatalf("jc build failed\nstdout:\n%s\nstderr:\n%s", built.out, built.err)
			}
			got := run(t, tmp, bin)
			if got.code != 0 {
				t.Fatalf("run failed (exit %d)\nstdout:\n%s\nstderr:\n%s", got.code, got.out, got.err)
			}
			for _, want := range tc.want {
				if !strings.Contains(got.out, want) {
					t.Errorf("missing %q in output:\n%s", want, got.out)
				}
			}
		})
	}
}
