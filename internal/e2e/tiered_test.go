package e2e

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

const tieredMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class TierMain {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    Object o = c.getDeclaredConstructor(int.class).newInstance(0);
    Method add = c.getMethod("add", int.class);
    Integer sum = 0;
    for (int i = 0; i < 300; i++) sum = (Integer) add.invoke(o, i);
    Method pick = c.getMethod("pick", int.class);
    System.out.println("sum=" + sum + " pick0=" + pick.invoke(o, 0)
        + " pick3=" + pick.invoke(o, 3));
  }
}`

func runWithEnv(t *testing.T, env []string, name string, args ...string) result {
	t.Helper()
	cmd := exec.Command(name, args...)
	cmd.Env = append(os.Environ(), env...)
	var out, errb strings.Builder
	cmd.Stdout = &out
	cmd.Stderr = &errb
	err := cmd.Run()
	code := 0
	if ee, ok := err.(*exec.ExitError); ok {
		code = ee.ExitCode()
	} else if err != nil {
		t.Fatalf("%s: %v", name, err)
	}
	return result{out: out.String(), err: errb.String(), code: code}
}

// TestDynamicTieredRecompilation checks that hot runtime-generated methods
// are recompiled from decoded instructions and that optional stats/profile
// output are produced without changing results. It also checks the off switch.
func TestDynamicTieredRecompilation(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	classPath := filepath.Join(tmp, "Written.class")
	if err := os.WriteFile(classPath, writerDynamicClass(t), 0o644); err != nil {
		t.Fatal(err)
	}
	classes := filepath.Join(tmp, "classes")
	writeFileT(t, filepath.Join(tmp, "TierMain.java"), tieredMainSrc)
	javac(t, "--release", "21", "-d", classes, filepath.Join(tmp, "TierMain.java"))
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "TierMain", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	want := run(t, "", "java", "-cp", classes, "TierMain", classPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}
	prof := filepath.Join(tmp, "tier.profile")
	got := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=8", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE=" + prof,
	}, bin, classPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("tiered mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	if !strings.Contains(got.err, "jc-tier:") || !strings.Contains(got.err, "recompiled=") ||
		strings.Contains(got.err, "recompiled=0") {
		t.Fatalf("tiered stats did not report recompilation: %s", got.err)
	}
	if !strings.Contains(got.err, "interpreted=") || strings.Contains(got.err, "interpreted=0") {
		t.Fatalf("tiered stats did not report interpreted executions: %s", got.err)
	}
	data, err := os.ReadFile(prof)
	if err != nil {
		t.Fatalf("profile not written: %v", err)
	}
	if !strings.Contains(string(data), "# jc-tier profile v1") {
		t.Fatalf("unexpected profile:\n%s", data)
	}
	off := runWithEnv(t, []string{
		"JC_TIERED=off", "JC_TIER_STATS=1",
	}, bin, classPath)
	if off.code != want.code || off.out != want.out {
		t.Fatalf("tier-off mismatch: %+v", off)
	}
	if !strings.Contains(off.err, "recompiled=0") {
		t.Fatalf("tier off still recompiled: %s", off.err)
	}
	if !strings.Contains(off.err, "interpreted=") || strings.Contains(off.err, "interpreted=0") {
		t.Fatalf("tier off did not report interpreted executions: %s", off.err)
	}
}

const tieredSpecMainSrc = `import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class TierSpecMain {
  public static void main(String[] a) throws Throwable {
    byte[] b = Files.readAllBytes(Paths.get(a[0]));
    Class<?> c = MethodHandles.lookup().defineClass(b);
    TierIface x = new TierA();
    TierIface y = new TierB();
    Object o = c.getDeclaredConstructor().newInstance();
    Method call = c.getMethod("call", TierIface.class);
    String mode = a[1];
    int sum = 0;
    if (mode.equals("mono")) {
      for (int i = 0; i < 40; i++) sum += (Integer) call.invoke(o, x);
    } else if (mode.equals("poly")) {
      for (int i = 0; i < 20; i++) sum += (Integer) call.invoke(o, x);
      for (int i = 0; i < 20; i++) sum += (Integer) call.invoke(o, y);
      sum += (Integer) call.invoke(o, x);
      sum += (Integer) call.invoke(o, y);
    } else {
      for (int i = 0; i < 5; i++) sum += (Integer) call.invoke(o, y);
    }
    System.out.println("mode=" + mode + " sum=" + sum);
  }
}`

// TestDynamicTieredSpecialization exercises a virtual/interface call site inside
// a hot runtime-defined method: monomorphic profile-guided specialization,
// polymorphic guard fallback, and loading a saved receiver profile.
func TestDynamicTieredSpecialization(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	writeFileT(t, filepath.Join(tmp, "TierIface.java"),
		"public interface TierIface { int value(); }")
	writeFileT(t, filepath.Join(tmp, "TierA.java"),
		"public class TierA implements TierIface { public int value() { return 1; } }")
	writeFileT(t, filepath.Join(tmp, "TierB.java"),
		"public class TierB implements TierIface { public int value() { return 2; } }")
	writeFileT(t, filepath.Join(tmp, "TierSpecMain.java"), tieredSpecMainSrc)
	classes := filepath.Join(tmp, "classes")
	javac(t, "--release", "21", "-d", classes,
		filepath.Join(tmp, "TierIface.java"), filepath.Join(tmp, "TierA.java"),
		filepath.Join(tmp, "TierB.java"), filepath.Join(tmp, "TierSpecMain.java"))
	callerDir := filepath.Join(tmp, "caller")
	writeFileT(t, filepath.Join(tmp, "TierCaller.java"),
		"public class TierCaller { public int call(TierIface x) { return x.value(); } }")
	javac(t, "--release", "21", "-cp", classes, "-d", callerDir,
		filepath.Join(tmp, "TierCaller.java"))
	classPath := filepath.Join(callerDir, "TierCaller.class")
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-main", "TierSpecMain", "-o", bin, classes)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	want := func(mode string) result {
		t.Helper()
		r := run(t, "", "java", "-cp", classes, "TierSpecMain", classPath, mode)
		if r.code != 0 {
			t.Fatalf("java %s failed: %s\n%s", mode, r.err, r.out)
		}
		return r
	}
	match := func(label string, mode string, got result, want result) {
		t.Helper()
		if got.code != want.code || got.out != want.out {
			t.Fatalf("%s mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
				label, want.out, got.code, got.out, got.err)
		}
	}

	monoWant := want("mono")
	prof := filepath.Join(tmp, "tier.profile")
	mono := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=4", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE=" + prof,
	}, bin, classPath, "mono")
	match("monomorphic specialization", "mono", mono, monoWant)
	if strings.Contains(mono.err, "recompiled=0") ||
		strings.Contains(mono.err, "specialized=0") ||
		strings.Contains(mono.err, "interpreted=0") {
		t.Fatalf("monomorphic specialization stats missing: %s", mono.err)
	}
	profileData, err := os.ReadFile(prof)
	if err != nil {
		t.Fatalf("profile not written: %v", err)
	}
	profileText := string(profileData)
	if !strings.Contains(profileText, "TierCaller call (LTierIface;)I") ||
		!strings.Contains(profileText, "TierA") {
		t.Fatalf("profile missing monomorphic receiver:\n%s", profileText)
	}
	reloadProf := filepath.Join(tmp, "reload.profile")
	if err := os.WriteFile(reloadProf, profileData, 0o644); err != nil {
		t.Fatal(err)
	}
	fallbackProf := filepath.Join(tmp, "fallback.profile")
	if err := os.WriteFile(fallbackProf, profileData, 0o644); err != nil {
		t.Fatal(err)
	}

	reload := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=1", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE=" + reloadProf,
	}, bin, classPath, "mono")
	match("profile reload", "mono", reload, monoWant)
	if strings.Contains(reload.err, "recompiled=0") ||
		strings.Contains(reload.err, "specialized=0") {
		t.Fatalf("saved profile did not guide specialization: %s", reload.err)
	}

	polyWant := want("poly")
	poly := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=4", "JC_TIER_STATS=1",
	}, bin, classPath, "poly")
	match("polymorphic fallback", "poly", poly, polyWant)
	if strings.Contains(poly.err, "recompiled=0") ||
		strings.Contains(poly.err, "specialized=0") {
		t.Fatalf("polymorphic run did not specialize then fall back: %s", poly.err)
	}

	bonlyWant := want("bonly")
	bonly := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=1", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE=" + fallbackProf,
	}, bin, classPath, "bonly")
	match("guard miss fallback", "bonly", bonly, bonlyWant)
	if strings.Contains(bonly.err, "recompiled=0") ||
		!strings.Contains(bonly.err, "specialized=0") {
		t.Fatalf("guard miss stats unexpected: %s", bonly.err)
	}
}

const tierLoaderIfaceSrc = `public interface TierLdIface { int value(); }`

const tierLoaderFallbackRecvSrc = `public class TierLdRecv implements TierLdIface {
  public int value() { return 1; }
}`

const tierLoaderCustomRecvSrc = `public class TierLdRecv implements TierLdIface {
  public int value() { return 111; }
}`

const tierLoaderCallerSrc = `public class TierLdCaller {
  public int call(TierLdIface x) { return x.value(); }
}`

const tierLoaderMainSrc = `import java.io.*;
import java.lang.management.*;
import java.lang.ref.*;
import java.lang.reflect.*;
import java.nio.file.*;

public class Main {
  static class PathLoader extends ClassLoader {
    final String dir;
    PathLoader(String d) { super(null); dir = d; }
    protected Class<?> findClass(String name) throws ClassNotFoundException {
      try {
        byte[] b = Files.readAllBytes(Paths.get(dir, name + ".class"));
        return defineClass(name, b, 0, b.length);
      } catch (IOException e) { throw new ClassNotFoundException(name); }
    }
  }
  static Object kept;
  static WeakReference[] refs;
  static String workerOut = "";
  static class Worker extends Thread {
    final String dir;
    Worker(String d) { dir = d; }
    public void run() {
      try {
        PathLoader l = new PathLoader(dir);
        workerOut = "sum=" + runHot(l, true);
      } catch (Throwable t) {
        t.printStackTrace();
      }
    }
  }
  static int runHot(PathLoader l, boolean saveRefs) throws Exception {
    Class<?> iface = l.loadClass("TierLdIface");
    Class<?> recv = l.loadClass("TierLdRecv");
    Class<?> caller = l.loadClass("TierLdCaller");
    Object r = recv.getDeclaredConstructor().newInstance();
    Object c = caller.getDeclaredConstructor().newInstance();
    Method call = caller.getMethod("call", iface);
    int sum = 0;
    for (int i = 0; i < 40; i++) sum += (Integer) call.invoke(c, r);
    if (saveRefs) {
      refs = new WeakReference[] {
        new WeakReference<ClassLoader>(l),
        new WeakReference<Class<?>>(caller),
        new WeakReference<Class<?>>(recv),
        new WeakReference<Object>(r),
        new WeakReference<Object>(c),
        new WeakReference<Method>(call)
      };
    }
    return sum;
  }
  static boolean anyLive(WeakReference[] rr) {
    for (int i = 0; i < rr.length; i++) if (rr[i].get() != null) return true;
    return false;
  }
  public static void main(String[] args) throws Exception {
    String mode = args[0], dir = args[1];
    TierLdIface fb = new TierLdRecv();
    System.out.println("fallback=" + fb.value());
    if (mode.equals("track")) {
      PathLoader l = new PathLoader(dir);
      kept = l;
      System.out.println("track=" + runHot(l, false));
    } else if (mode.equals("reload")) {
      PathLoader l = new PathLoader(dir);
      kept = l;
      System.out.println("reload=" + runHot(l, false));
    } else {
      ClassLoadingMXBean cl = ManagementFactory.getClassLoadingMXBean();
      long before = cl.getUnloadedClassCount();
      Worker w = new Worker(dir);
      w.start();
      w.join();
      WeakReference[] rr = refs;
      refs = null;
      for (int i = 0; i < 60 && (anyLive(rr) || cl.getUnloadedClassCount() == before); i++) {
        byte[] junk = new byte[4096];
        junk[i & 255] = (byte) i;
        System.gc();
        System.runFinalization();
      }
      System.out.println("worker=" + workerOut);
      System.out.println("released=" + !anyLive(rr));
      System.out.println("counts=" + (cl.getUnloadedClassCount() > before));
    }
  }
}`

// TestDynamicTieredClassLoaderProfile verifies that per-loader dynamic classes
// are persisted to the tier profile, that saved receivers resolve through the
// hot method's defining loader before compiled-image fallback, and that
// unloading the defining loader drops its profile entries.
func TestDynamicTieredClassLoaderProfile(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()
	fallbackDir := filepath.Join(tmp, "fallback")
	customDir := filepath.Join(tmp, "custom")
	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "fallback-src", "TierLdIface.java"), tierLoaderIfaceSrc)
	writeFileT(t, filepath.Join(tmp, "fallback-src", "TierLdRecv.java"), tierLoaderFallbackRecvSrc)
	writeFileT(t, filepath.Join(tmp, "custom-src", "TierLdIface.java"), tierLoaderIfaceSrc)
	writeFileT(t, filepath.Join(tmp, "custom-src", "TierLdRecv.java"), tierLoaderCustomRecvSrc)
	writeFileT(t, filepath.Join(tmp, "custom-src", "TierLdCaller.java"), tierLoaderCallerSrc)
	writeFileT(t, filepath.Join(tmp, "main-src", "Main.java"), tierLoaderMainSrc)
	javac(t, "--release", "8", "-d", fallbackDir,
		filepath.Join(tmp, "fallback-src", "TierLdIface.java"),
		filepath.Join(tmp, "fallback-src", "TierLdRecv.java"))
	javac(t, "--release", "8", "-d", customDir,
		filepath.Join(tmp, "custom-src", "TierLdIface.java"),
		filepath.Join(tmp, "custom-src", "TierLdRecv.java"),
		filepath.Join(tmp, "custom-src", "TierLdCaller.java"))
	javac(t, "--release", "8", "-cp", fallbackDir, "-d", mainDir,
		filepath.Join(tmp, "main-src", "Main.java"))
	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", fallbackDir, "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}

	prof := filepath.Join(tmp, "loader.profile")
	track := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=4", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE_OUT=" + prof,
	}, bin, "track", customDir)
	if track.code != 0 || !strings.Contains(track.out, "fallback=1\n") ||
		!strings.Contains(track.out, "track=4440\n") {
		t.Fatalf("track run failed: %+v", track)
	}
	if strings.Contains(track.err, "recompiled=0") ||
		strings.Contains(track.err, "specialized=0") ||
		strings.Contains(track.err, "interpreted=0") {
		t.Fatalf("track stats missing: %s", track.err)
	}
	profileData, err := os.ReadFile(prof)
	if err != nil {
		t.Fatalf("profile not written: %v", err)
	}
	profileText := string(profileData)
	if !strings.Contains(profileText, "TierLdCaller call (LTierLdIface;)I") ||
		!strings.Contains(profileText, "TierLdRecv") {
		t.Fatalf("profile missing custom-loader class/receiver:\n%s", profileText)
	}

	reloadProf := filepath.Join(tmp, "reload.profile")
	if err := os.WriteFile(reloadProf, profileData, 0o644); err != nil {
		t.Fatal(err)
	}
	reload := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=1", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE=" + reloadProf,
		"JC_TIER_PROFILE_OUT=" + filepath.Join(tmp, "reload.out"),
	}, bin, "reload", customDir)
	if reload.code != 0 || !strings.Contains(reload.out, "fallback=1\n") ||
		!strings.Contains(reload.out, "reload=4440\n") {
		t.Fatalf("reload run failed: %+v", reload)
	}
	if strings.Contains(reload.err, "recompiled=0") ||
		strings.Contains(reload.err, "specialized=0") {
		t.Fatalf("saved receiver did not resolve through loader: %s", reload.err)
	}

	unloadProf := filepath.Join(tmp, "unload.profile")
	unload := runWithEnv(t, []string{
		"JC_TIERED=1", "JC_TIER_THRESHOLD=4", "JC_TIER_STATS=1",
		"JC_TIER_PROFILE_OUT=" + unloadProf,
	}, bin, "unload", customDir)
	if unload.code != 0 || !strings.Contains(unload.out, "fallback=1\n") ||
		!strings.Contains(unload.out, "worker=sum=4440\n") ||
		!strings.Contains(unload.out, "released=true\n") ||
		!strings.Contains(unload.out, "counts=true\n") {
		t.Fatalf("unload run failed: %+v", unload)
	}
	unloadData, err := os.ReadFile(unloadProf)
	if err != nil {
		t.Fatalf("unload profile not written: %v", err)
	}
	if !strings.Contains(string(unloadData), "# jc-tier profile v1") {
		t.Fatalf("unexpected unload profile:\n%s", unloadData)
	}
	if strings.Contains(string(unloadData), "TierLdCaller") ||
		strings.Contains(string(unloadData), "TierLdRecv") {
		t.Fatalf("unloaded loader entries remain in profile:\n%s", unloadData)
	}
}
