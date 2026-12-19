package e2e

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

const t2PluginSrc = `package plugin;

public interface Plugin {
  String name();
  int apply(int x);
}
`

const t2PluginInfoSrc = `package plugin;
import java.lang.annotation.*;

@Retention(RetentionPolicy.RUNTIME)
@Target(ElementType.TYPE)
public @interface PluginInfo {
  String value();
  int priority() default 0;
}
`

const t2AlphaPluginSrc = `package plugin;
@PluginInfo(value = "alpha", priority = 1)
public class AlphaPlugin implements Plugin {
  public AlphaPlugin() {}
  public String name() { return "alpha"; }
  public int apply(int x) { return x + 1; }
}
`

const t2BetaPluginSrc = `package plugin;
@PluginInfo("beta")
public class BetaPlugin implements Plugin {
  public BetaPlugin() {}
  public String name() { return "beta"; }
  public int apply(int x) { return x * 2; }
}
`

const t2MainSrc = `import java.lang.annotation.*;
import java.lang.invoke.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.util.*;
import plugin.*;

public class Main {
  public static void main(String[] args) throws Throwable {
    // Plugin discovery through ServiceLoader and META-INF/services.
    List<Plugin> plugins = new ArrayList<Plugin>();
    StringBuilder names = new StringBuilder();
    for (Plugin p : ServiceLoader.load(Plugin.class)) {
      plugins.add(p);
      if (names.length() > 0) names.append(',');
      names.append(p.name());
    }
    System.out.println("plugins=" + plugins.size() + " names=" + names);

    // Runtime annotations on service-provider classes.
    for (Plugin p : plugins) {
      PluginInfo info = p.getClass().getAnnotation(PluginInfo.class);
      System.out.println("meta=" + p.getClass().getName() + ":" + info.value()
          + ":" + info.priority() + ":" + p.apply(5));
    }

    // Class.forName plus reflective construction and invocation.
    Class<?> alpha = Class.forName("plugin.AlphaPlugin");
    Object a = alpha.getDeclaredConstructor().newInstance();
    System.out.println("forName=" + alpha.getName()
        + ":" + alpha.getMethod("apply", int.class).invoke(a, 10)
        + ":" + alpha.getAnnotation(PluginInfo.class).value());

    // Dynamic proxy over the plugin interface.
    final Plugin beta = plugins.get(1);
    InvocationHandler handler = new InvocationHandler() {
      public Object invoke(Object proxy, Method m, Object[] args) throws Throwable {
        if (m.getName().equals("name")) return "proxy(" + beta.name() + ")";
        if (m.getName().equals("apply")) return ((Integer) m.invoke(beta, args)) + 1;
        if (m.getName().equals("toString")) return "PluginProxy";
        if (m.getName().equals("hashCode")) return 7;
        if (m.getName().equals("equals")) return proxy == args[0];
        return null;
      }
    };
    Plugin proxy = (Plugin) Proxy.newProxyInstance(
        Main.class.getClassLoader(), new Class<?>[]{Plugin.class}, handler);
    System.out.println("proxy=" + proxy.name() + ":" + proxy.apply(5)
        + ":" + Proxy.isProxyClass(proxy.getClass())
        + ":" + (Proxy.getInvocationHandler(proxy) == handler));

    // Bytecode generation: define a class from writer-produced class bytes.
    byte[] generated = Files.readAllBytes(Paths.get(args[0]));
    Class<?> gen = MethodHandles.lookup().defineClass(generated);
    Object o = gen.getDeclaredConstructor(int.class).newInstance(5);
    System.out.println("generated=" + gen.getName()
        + ":" + gen.getMethod("add", int.class).invoke(o, 7)
        + ":" + gen.getMethod("pick", int.class).invoke(o, 0)
        + ":" + gen.getMethod("pick", int.class).invoke(o, 3));
  }
}
`

// TestT2DynamicPrograms is the T2 release-gate scenario: plugin discovery via
// ServiceLoader, Class.forName, runtime annotations, dynamic proxies and
// runtime bytecode generation on one program compared with HotSpot.
func TestT2DynamicPrograms(t *testing.T) {
	need(t, "javac", "java")
	jc := buildJC(t)
	tmp := t.TempDir()

	pluginDir := filepath.Join(tmp, "plugin")
	pluginSrcDir := filepath.Join(tmp, "plugin-src")
	writeFileT(t, filepath.Join(pluginSrcDir, "plugin", "Plugin.java"), t2PluginSrc)
	writeFileT(t, filepath.Join(pluginSrcDir, "plugin", "PluginInfo.java"), t2PluginInfoSrc)
	writeFileT(t, filepath.Join(pluginSrcDir, "plugin", "AlphaPlugin.java"), t2AlphaPluginSrc)
	writeFileT(t, filepath.Join(pluginSrcDir, "plugin", "BetaPlugin.java"), t2BetaPluginSrc)
	javac(t, "--release", "17", "-d", pluginDir,
		filepath.Join(pluginSrcDir, "plugin", "Plugin.java"),
		filepath.Join(pluginSrcDir, "plugin", "PluginInfo.java"),
		filepath.Join(pluginSrcDir, "plugin", "AlphaPlugin.java"),
		filepath.Join(pluginSrcDir, "plugin", "BetaPlugin.java"))
	writeFileT(t, filepath.Join(pluginDir, "META-INF", "services", "plugin.Plugin"),
		"plugin.AlphaPlugin\nplugin.BetaPlugin\n")

	mainDir := filepath.Join(tmp, "main")
	writeFileT(t, filepath.Join(tmp, "Main.java"), t2MainSrc)
	javac(t, "--release", "17", "-cp", pluginDir, "-d", mainDir,
		filepath.Join(tmp, "Main.java"))

	classPath := filepath.Join(tmp, "Written.class")
	if err := os.WriteFile(classPath, writerDynamicClass(t), 0o644); err != nil {
		t.Fatal(err)
	}
	cp := mainDir + string(os.PathListSeparator) + pluginDir
	want := run(t, "", "java", "-cp", cp, "Main", classPath)
	if want.code != 0 {
		t.Fatalf("java failed: %s\n%s", want.err, want.out)
	}

	bin := filepath.Join(tmp, "bin")
	built := run(t, "", jc, "build", "-cp", pluginDir, "-main", "Main", "-o", bin, mainDir)
	if built.code != 0 {
		t.Fatalf("jc build failed: %s\n%s", built.err, built.out)
	}
	got := run(t, "", bin, classPath)
	if got.code != want.code || got.out != want.out {
		t.Fatalf("T2 dynamic mismatch\n--- java ---\n%s--- jc (%d) ---\n%s--- stderr ---\n%s",
			want.out, got.code, got.out, got.err)
	}
	for _, line := range []string{
		"plugins=2 names=alpha,beta",
		"meta=plugin.AlphaPlugin:alpha:1:6",
		"meta=plugin.BetaPlugin:beta:0:10",
		"forName=plugin.AlphaPlugin:11:alpha",
		"proxy=proxy(beta):11:true:true",
		"generated=Written:12:-1:10",
	} {
		if !strings.Contains(got.out, line) {
			t.Fatalf("missing %q in T2 output:\n%s", line, got.out)
		}
	}
}
