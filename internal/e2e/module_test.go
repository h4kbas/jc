package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func writeTestFile(t *testing.T, path, data string) {
	t.Helper()
	if err := os.MkdirAll(filepath.Dir(path), 0o755); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(path, []byte(data), 0o644); err != nil {
		t.Fatal(err)
	}
}

const moduleLibInfo = `module lib.mod {
    requires transitive java.logging;
    exports p;
    opens p;
    uses p.Svc;
    provides p.Svc with p.Impl;
}
`

const moduleLibService = `package p;
public interface Svc { String hi(); }
`

const moduleLibImpl = `package p;
public class Impl implements Svc {
    public Impl() {}
    public String hi() { return "from-lib"; }
}
`

const moduleLibResource = "lib resource\n"

const moduleAppInfo = `module app.mod {
    requires lib.mod;
    uses p.Svc;
    exports app;
}
`

const moduleAppMain = `package app;
import java.io.*;
import java.util.*;
import java.lang.module.*;
import java.util.ServiceLoader;

public class Main {
    public static void main(String[] args) throws Exception {
        Module m = Main.class.getModule();
        System.out.println("module=" + m.getName() + " named=" + m.isNamed()
            + " layer=" + (m.getLayer() == ModuleLayer.boot())
            + " loader=" + (m.getClassLoader() == ClassLoader.getSystemClassLoader()));
        ModuleDescriptor d = m.getDescriptor();
        List<String> reqs = new ArrayList<>();
        for (ModuleDescriptor.Requires r : d.requires()) reqs.add(r.toString());
        Collections.sort(reqs);
        System.out.println("desc=" + d.name() + " mods=" + d.modifiers() + " req=" + reqs
            + " uses=" + d.uses() + " exp=" + d.exports() + " pkgs=" + d.packages());
        Module lib = ModuleLayer.boot().findModule("lib.mod").get();
        System.out.println("lib=" + lib.getName() + " canRead=" + m.canRead(lib)
            + " readsLogging=" + m.canRead(ModuleLayer.boot().findModule("java.logging").get())
            + " libReadsBase=" + lib.canRead(Object.class.getModule()));
        ModuleDescriptor ld = lib.getDescriptor();
        List<String> lreqs = new ArrayList<>();
        for (ModuleDescriptor.Requires r : ld.requires()) lreqs.add(r.toString());
        Collections.sort(lreqs);
        System.out.println("lib req=" + lreqs + " auto=" + ld.isAutomatic() + " open=" + ld.isOpen()
            + " exports=" + ld.exports() + " opens=" + ld.opens() + " provides=" + ld.provides());
        for (ModuleDescriptor.Provides p : ld.provides()) {
            System.out.println("prov=" + p.service() + " -> " + p.providers());
        }
        System.out.println("libExported=" + lib.isExported("p") + " libOpen=" + lib.isOpen("p")
            + " pkg=" + lib.getPackages());
        Module base = Object.class.getModule();
        System.out.println("base=" + base.getName() + " baseBoot="
            + (base == ModuleLayer.boot().findModule("java.base").get())
            + " baseExported=" + base.isExported("java.lang")
            + " baseOpen=" + base.isOpen("java.lang")
            + " baseReadsUnnamed=" + base.canRead(m));
        System.out.println("enum=" + ModuleDescriptor.Modifier.OPEN + ":" + ModuleDescriptor.Modifier.OPEN.ordinal()
            + "," + ModuleDescriptor.Requires.Modifier.TRANSITIVE);
        int n = 0;
        for (p.Svc s : ServiceLoader.load(p.Svc.class)) {
            System.out.println("svc=" + s.hi());
            n++;
        }
        System.out.println("count=" + n);
        ServiceLoader.load(ModuleLayer.boot(), p.Svc.class).findFirst()
            .ifPresent(s -> System.out.println("first=" + s.hi()));
        try (InputStream in = lib.getResourceAsStream("p/res.txt")) {
            StringBuilder sb = new StringBuilder();
            int c;
            while ((c = in.read()) >= 0) sb.append((char) c);
            System.out.println("res=" + sb.toString().trim());
        }
    }
}
`

func TestModuleSystem(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	libOut := filepath.Join(tmp, "libout")
	appOut := filepath.Join(tmp, "appout")
	writeTestFile(t, filepath.Join(tmp, "lib", "module-info.java"), moduleLibInfo)
	writeTestFile(t, filepath.Join(tmp, "lib", "p", "Svc.java"), moduleLibService)
	writeTestFile(t, filepath.Join(tmp, "lib", "p", "Impl.java"), moduleLibImpl)
	writeTestFile(t, filepath.Join(libOut, "p", "res.txt"), moduleLibResource)
	writeTestFile(t, filepath.Join(tmp, "app", "module-info.java"), moduleAppInfo)
	writeTestFile(t, filepath.Join(tmp, "app", "app", "Main.java"), moduleAppMain)

	if err := os.MkdirAll(libOut, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", libOut,
		filepath.Join(tmp, "lib", "module-info.java"),
		filepath.Join(tmp, "lib", "p", "Svc.java"),
		filepath.Join(tmp, "lib", "p", "Impl.java"))
	javac(t, "--release", "17", "--module-path", libOut, "-d", appOut,
		filepath.Join(tmp, "app", "module-info.java"),
		filepath.Join(tmp, "app", "app", "Main.java"))

	modulePath := libOut + string(os.PathListSeparator) + appOut
	want := run(t, "", "java", "--module-path", modulePath, "-m", "app.mod/app.Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "appbin")
	built := run(t, "", jc, "build", "-module-path", libOut, "-m", "app.mod", "-o", bin, appOut)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s\nstdout:\n%s", got.code, got.err, got.out)
	}
	if got.out != want.out {
		t.Fatalf("stdout mismatch\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			want.out, got.out, got.err)
	}
}

func TestModuleSourceAndAutomaticModule(t *testing.T) {
	need(t, "javac", "java", "jar")
	jc := buildJC(t)
	tmp := t.TempDir()
	mods := filepath.Join(tmp, "mods")
	if err := os.MkdirAll(mods, 0o755); err != nil {
		t.Fatal(err)
	}
	autoSrc := filepath.Join(tmp, "auto")
	autoOut := filepath.Join(tmp, "autoout")
	writeTestFile(t, filepath.Join(autoSrc, "auto", "pkg", "Util.java"),
		`package auto.pkg; public class Util { public static String val() { return "auto-ok"; } }`)
	javac(t, "--release", "17", "-d", autoOut, filepath.Join(autoSrc, "auto", "pkg", "Util.java"))
	jarPath := filepath.Join(mods, "auto-1.0.jar")
	run(t, autoOut, "jar", "cf", jarPath, "auto")

	libSrc := filepath.Join(tmp, "libsrc")
	libOut := filepath.Join(tmp, "libout")
	writeTestFile(t, filepath.Join(libSrc, "module-info.java"),
		`module lib.mod { exports p; provides p.Svc with p.Impl; }`)
	writeTestFile(t, filepath.Join(libSrc, "p", "Svc.java"), moduleLibService)
	writeTestFile(t, filepath.Join(libSrc, "p", "Impl.java"), moduleLibImpl)
	javac(t, "--release", "17", "-d", libOut,
		filepath.Join(libSrc, "module-info.java"),
		filepath.Join(libSrc, "p", "Svc.java"),
		filepath.Join(libSrc, "p", "Impl.java"))

	appSrc := filepath.Join(tmp, "appsrc")
	appOut := filepath.Join(tmp, "appout")
	appInfo := filepath.Join(appSrc, "module-info.java")
	appMain := filepath.Join(appSrc, "app", "Main.java")
	writeTestFile(t, appInfo, `module app.mod { requires auto; requires lib.mod; exports app; }`)
	writeTestFile(t, appMain, `package app;
import auto.pkg.Util;
import java.lang.module.*;
public class Main {
    public static void main(String[] args) {
        System.out.println("val=" + Util.val());
        Module am = Util.class.getModule();
        System.out.println("auto=" + am.getName() + " named=" + am.isNamed()
            + " auto=" + am.getDescriptor().isAutomatic() + " open=" + am.isOpen("auto.pkg")
            + " exported=" + am.isExported("auto.pkg") + " pkgs=" + am.getPackages()
            + " req=" + am.getDescriptor().requires() + " descExp=" + am.getDescriptor().exports());
    }
}`)
	mp := mods + string(os.PathListSeparator) + libOut
	javac(t, "--release", "17", "--module-path", mp, "-d", appOut, appInfo, appMain)
	want := run(t, "", "java", "--module-path", mp+string(os.PathListSeparator)+appOut, "-m", "app.mod/app.Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s", want.err)
	}
	bin := filepath.Join(tmp, "appbin")
	built := run(t, "", jc, "build", "-release", "17", "-module-path", mp, "-m", "app.mod",
		"-o", bin, appInfo, appMain)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("module source build mismatch (exit %d)\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			got.code, want.out, got.out, got.err)
	}
}

func TestModuleCustomLayer(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	libOut := filepath.Join(tmp, "libout")
	extraOut := filepath.Join(tmp, "extraout")
	appOut := filepath.Join(tmp, "appout")
	writeTestFile(t, filepath.Join(tmp, "lib", "module-info.java"),
		`module lib.mod { exports p; }`)
	writeTestFile(t, filepath.Join(tmp, "lib", "p", "Svc.java"), moduleLibService)
	writeTestFile(t, filepath.Join(tmp, "extra", "module-info.java"),
		`module extra.mod { requires lib.mod; provides p.Svc with extra.ExtraImpl; }`)
	writeTestFile(t, filepath.Join(tmp, "extra", "extra", "ExtraImpl.java"),
		`package extra;
import p.Svc;
public class ExtraImpl implements Svc {
    public ExtraImpl() {}
    public String hi() { return "from-extra"; }
}`)
	writeTestFile(t, filepath.Join(tmp, "app", "module-info.java"), moduleAppInfo)
	writeTestFile(t, filepath.Join(tmp, "app", "app", "Main.java"), `package app;
import java.util.*;
import java.nio.file.*;
import java.lang.module.*;
import java.util.ServiceLoader;
public class Main {
    public static void main(String[] args) {
        ModuleLayer boot = ModuleLayer.boot();
        Configuration empty = Configuration.empty();
        System.out.println("empty=" + ModuleLayer.empty().modules().size()
            + " emptyCfg=" + empty.modules().size() + " emptyFind=" + empty.findModule("java.base").isPresent());
        ModuleFinder sys = ModuleFinder.ofSystem();
        System.out.println("sysBase=" + sys.find("java.base").isPresent()
            + " sysApp=" + sys.find("app.mod").isPresent());
        ModuleFinder mods = ModuleFinder.of(Paths.get(args[0]), Paths.get(args[1]));
        Set<String> roots = new HashSet<>();
        roots.add("extra.mod");
        List<Configuration> pcfg = new ArrayList<>();
        pcfg.add(boot.configuration());
        Configuration cf = Configuration.resolve(ModuleFinder.of(), pcfg, mods, roots);
        System.out.println("cfMods=" + cf.modules().size()
            + " hasExtra=" + cf.findModule("extra.mod").isPresent()
            + " hasLibParent=" + cf.findModule("lib.mod").isPresent());
        ResolvedModule rm = cf.findModule("extra.mod").get();
        System.out.println("rm=" + rm.name() + " ref=" + rm.reference().descriptor().name()
            + " reads=" + rm.reads().size()
            + " readsLib=" + rm.reads().stream().anyMatch(r -> r.name().equals("lib.mod")));
        List<ModuleLayer> parents = new ArrayList<>();
        parents.add(boot);
        ModuleLayer.Controller ctrl = ModuleLayer.defineModulesWithOneLoader(cf, parents, ClassLoader.getSystemClassLoader());
        ModuleLayer layer = ctrl.layer();
        Module lm = layer.findModule("extra.mod").get();
        System.out.println("layerMods=" + layer.modules().size()
            + " layer=" + lm.getName() + " own=" + (lm.getLayer() == layer)
            + " loader=" + (lm.getClassLoader() == ClassLoader.getSystemClassLoader())
            + " findLoader=" + (layer.findLoader("extra.mod") == ClassLoader.getSystemClassLoader())
            + " parent=" + (layer.parents().get(0) == boot));
        System.out.println("beforeExport=" + lm.isExported("extra", boot.findModule("java.base").get()));
        ctrl.addExports(lm, "extra", boot.findModule("java.base").get());
        System.out.println("afterExport=" + lm.isExported("extra", boot.findModule("java.base").get()));
        int n = 0;
        for (p.Svc s : ServiceLoader.load(layer, p.Svc.class)) {
            System.out.println("svc=" + s.hi());
            n++;
        }
        System.out.println("count=" + n);
        ServiceLoader.load(layer, p.Svc.class).findFirst()
            .ifPresent(s -> System.out.println("first=" + s.hi()));
    }
}`)
	if err := os.MkdirAll(libOut, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", libOut,
		filepath.Join(tmp, "lib", "module-info.java"),
		filepath.Join(tmp, "lib", "p", "Svc.java"))
	javac(t, "--release", "17", "--module-path", libOut, "-d", extraOut,
		filepath.Join(tmp, "extra", "module-info.java"),
		filepath.Join(tmp, "extra", "extra", "ExtraImpl.java"))
	javac(t, "--release", "17", "--module-path", libOut, "-d", appOut,
		filepath.Join(tmp, "app", "module-info.java"),
		filepath.Join(tmp, "app", "app", "Main.java"))
	mp := libOut + string(os.PathListSeparator) + appOut
	want := run(t, "", "java", "--module-path", mp, "-m", "app.mod/app.Main", libOut, extraOut)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "appbin")
	built := run(t, "", jc, "build", "-module-path", libOut+string(os.PathListSeparator)+extraOut,
		"-m", "app.mod", "-o", bin, appOut)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, libOut, extraOut)
	if got.code != 0 {
		t.Fatalf("binary failed: exit %d: %s\nstdout:\n%s", got.code, got.err, got.out)
	}
	wl := strings.TrimSpace(want.out)
	gl := strings.TrimSpace(got.out)
	if wl != gl {
		t.Fatalf("stdout mismatch\n--- java ---\n%s\n--- jc ---\n%s\n--- stderr ---\n%s", want.out, got.out, got.err)
	}
}

func TestModuleServiceLoaderCallerUses(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	libOut := filepath.Join(tmp, "libout")
	badOut := filepath.Join(tmp, "badout")
	writeTestFile(t, filepath.Join(tmp, "lib", "module-info.java"),
		`module lib.mod { exports p; provides p.Svc with p.Impl; }`)
	writeTestFile(t, filepath.Join(tmp, "lib", "p", "Svc.java"), moduleLibService)
	writeTestFile(t, filepath.Join(tmp, "lib", "p", "Impl.java"), moduleLibImpl)
	writeTestFile(t, filepath.Join(tmp, "bad", "module-info.java"),
		`module bad.mod { requires lib.mod; exports bad; }`)
	writeTestFile(t, filepath.Join(tmp, "bad", "bad", "Main.java"), `package bad;
import java.lang.ModuleLayer;
import java.util.ServiceConfigurationError;
import java.util.ServiceLoader;
import p.Svc;
public class Main {
    static void attempt(String name, int kind) {
        try {
            switch (kind) {
                case 0: ServiceLoader.load(Svc.class); break;
                case 1: ServiceLoader.load(Svc.class, Main.class.getClassLoader()); break;
                case 2: ServiceLoader.load(ModuleLayer.boot(), Svc.class); break;
                default: ServiceLoader.loadInstalled(Svc.class); break;
            }
            System.out.println(name + "=ok");
        } catch (ServiceConfigurationError e) {
            System.out.println(name + "=" + e.getClass().getName() + "|" + e.getMessage());
        }
    }
    public static void main(String[] args) {
        attempt("load", 0);
        attempt("loadLoader", 1);
        attempt("loadLayer", 2);
        attempt("loadInstalled", 3);
    }
}`)
	if err := os.MkdirAll(libOut, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", libOut,
		filepath.Join(tmp, "lib", "module-info.java"),
		filepath.Join(tmp, "lib", "p", "Svc.java"),
		filepath.Join(tmp, "lib", "p", "Impl.java"))
	javac(t, "--release", "17", "--module-path", libOut, "-d", badOut,
		filepath.Join(tmp, "bad", "module-info.java"),
		filepath.Join(tmp, "bad", "bad", "Main.java"))
	mp := libOut + string(os.PathListSeparator) + badOut
	want := run(t, "", "java", "--module-path", mp, "-m", "bad.mod/bad.Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "badbin")
	built := run(t, "", jc, "build", "-module-path", libOut, "-m", "bad.mod", "-o", bin, badOut)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("caller uses error mismatch (exit %d)\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			got.code, want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "ServiceConfigurationError") ||
		!strings.Contains(got.out, "does not declare `uses`") {
		t.Fatalf("expected caller uses errors, got:\n%s", got.out)
	}
}

func TestModuleDescriptorQualifiedTargets(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	libOut := filepath.Join(tmp, "libout")
	appOut := filepath.Join(tmp, "appout")
	writeTestFile(t, filepath.Join(tmp, "lib", "module-info.java"),
		`module lib.mod { exports p to app.mod; opens p to app.mod; }`)
	writeTestFile(t, filepath.Join(tmp, "lib", "p", "Svc.java"), moduleLibService)
	writeTestFile(t, filepath.Join(tmp, "app", "module-info.java"),
		`module app.mod { requires lib.mod; exports app; }`)
	writeTestFile(t, filepath.Join(tmp, "app", "app", "Main.java"), `package app;
import java.lang.module.ModuleDescriptor;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
public class Main {
    public static void main(String[] args) {
        ModuleDescriptor d = ModuleLayer.boot().findModule("lib.mod").get().getDescriptor();
        List<String> ex = new ArrayList<>();
        for (ModuleDescriptor.Exports e : d.exports()) ex.add(e.toString());
        Collections.sort(ex);
        List<String> op = new ArrayList<>();
        for (ModuleDescriptor.Opens o : d.opens()) op.add(o.toString());
        Collections.sort(op);
        System.out.println("exports=" + ex);
        System.out.println("opens=" + op);
    }
}`)
	if err := os.MkdirAll(libOut, 0o755); err != nil {
		t.Fatal(err)
	}
	javac(t, "--release", "17", "-d", libOut,
		filepath.Join(tmp, "lib", "module-info.java"),
		filepath.Join(tmp, "lib", "p", "Svc.java"))
	javac(t, "--release", "17", "--module-path", libOut, "-d", appOut,
		filepath.Join(tmp, "app", "module-info.java"),
		filepath.Join(tmp, "app", "app", "Main.java"))
	mp := libOut + string(os.PathListSeparator) + appOut
	want := run(t, "", "java", "--module-path", mp, "-m", "app.mod/app.Main")
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	bin := filepath.Join(tmp, "appbin")
	built := run(t, "", jc, "build", "-module-path", libOut, "-m", "app.mod", "-o", bin, appOut)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin)
	if got.code != 0 || got.out != want.out {
		t.Fatalf("qualified descriptor mismatch (exit %d)\n--- java ---\n%s--- jc ---\n%s--- stderr ---\n%s",
			got.code, want.out, got.out, got.err)
	}
	if !strings.Contains(got.out, "to [app.mod]") {
		t.Fatalf("expected bracketed targets, got:\n%s", got.out)
	}
}
