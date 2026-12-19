package compile

import (
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

func TestJDKModuleMap(t *testing.T) {
	// Every package maps to a module in the tracked JDK 21 module set.
	known := map[string]bool{}
	for _, name := range jdkModuleNames {
		known[name] = true
	}
	if len(known) != 69 {
		t.Fatalf("jdkModuleNames has %d unique entries, want 69", len(known))
	}
	for pkg, mod := range jdkPackageModules {
		if !known[mod] {
			t.Errorf("package %s maps to unknown module %s", pkg, mod)
		}
	}

	cases := map[string]string{
		"java/lang/String":                                          "java.base",
		"java/util/prefs/Preferences":                               "java.prefs",
		"java/lang/instrument/Agent":                                "java.instrument",
		"javax/security/sasl/Sasl":                                  "java.security.sasl",
		"javax/security/auth/kerberos/KerberosPrincipal":            "java.security.jgss",
		"javax/smartcardio/TerminalFactory":                         "java.smartcardio",
		"java/net/http/HttpClient":                                  "java.net.http",
		"java/sql/DriverManager":                                    "java.sql",
		"javax/sql/DataSource":                                      "java.sql",
		"javax/sql/rowset/CachedRowSet":                             "java.sql.rowset",
		"javax/transaction/xa/XAException":                          "java.transaction.xa",
		"javax/xml/parsers/DocumentBuilder":                         "java.xml",
		"javax/xml/crypto/dsig/XMLSignatureFactory":                 "java.xml.crypto",
		"com/sun/net/httpserver/HttpServer":                         "jdk.httpserver",
		"jdk/nio/zipfs/ZipFileSystem":                               "jdk.zipfs",
		"jdk/incubator/vector/IntVector":                            "jdk.incubator.vector",
		"jdk/jfr/Recording":                                         "jdk.jfr",
		"jdk/jshell/JShell":                                         "jdk.jshell",
		"jdk/security/jarsigner/JarSigner":                          "jdk.jartool",
		"jdk/javadoc/doclet/Doclet":                                 "jdk.javadoc",
		"com/sun/jdi/Bootstrap":                                     "jdk.jdi",
		"com/sun/tools/attach/VirtualMachine":                       "jdk.attach",
		"sun/net/www/protocol/http/spnego":                          "java.security.jgss",
		"sun/net/www/protocol/http/spnego/NegotiatorImpl":           "java.security.jgss",
		"com/sun/security/auth/NTUserPrincipal":                     "jdk.security.auth",
		"com/sun/security/jgss/GSSUtil":                             "jdk.security.jgss",
		"jdk/net/ExtendedSocketOptions":                             "jdk.net",
		"jdk/nio/mapmode/ExtendedMapMode":                           "jdk.nio.mapmode",
		"sun/misc/Unsafe":                                           "jdk.unsupported",
		"org/w3c/dom/html/HTMLDocument":                             "jdk.xml.dom",
		"sun/jvmstat/monitor/MonitoredHost":                         "jdk.internal.jvmstat",
		"jdk/vm/ci/meta/ResolvedJavaMethod":                         "jdk.internal.vm.ci",
		"com/sun/java/accessibility/util/AccessibilityListenerList": "jdk.accessibility",
		"java/awt/Robot":                                            "java.desktop",
		"java/beans/PropertyChangeSupport":                          "java.desktop",
		"java/awt/datatransfer/StringSelection":                     "java.datatransfer",
		"java/util/logging/Logger":                                  "java.logging",
		"javax/naming/CompositeName":                                "java.naming",
		"java/rmi/server/UID":                                       "java.rmi",
		"javax/script/ScriptEngineManager":                          "java.scripting",
		"javax/management/MBeanServer":                              "java.management",
		"javax/management/remote/rmi/RMIConnector":                  "java.management.rmi",
		"jdk/dynalink/DynamicLinker":                                "jdk.dynalink",
		"apple/laf/AquaLookAndFeel":                                 "java.desktop",
		"apple/security/AppleProvider":                              "java.base",
		"sun/java2d/metal/MTLSurfaceData":                           "java.desktop",
		"sun/lwawt/macosx/CPlatformWindow":                          "java.desktop",
		"jdk/internal/org/jline/terminal/impl/jna/osx/OSXTerminal":  "jdk.internal.le",
	}
	for in, want := range cases {
		if got := jdkModuleForPackage(in); got != want {
			t.Errorf("jdkModuleForPackage(%q) = %q, want %q", in, got, want)
		}
	}
}

// TestJDKModuleMapMatchesJmods verifies the generated package table against
// the packages that actually have classes in the installed JDK 21 jmods.
func TestJDKModuleMapMatchesJmods(t *testing.T) {
	jmod, err := exec.LookPath("jmod")
	if err != nil {
		t.Skip("jmod not installed")
	}
	if out, err := exec.Command("javac", "-version").CombinedOutput(); err == nil {
		if !strings.HasPrefix(strings.TrimSpace(string(out)), "javac 21.") {
			t.Skipf("not JDK 21: %s", strings.TrimSpace(string(out)))
		}
	}
	home := os.Getenv("JAVA_HOME")
	if home == "" {
		resolved, err := filepath.EvalSymlinks(jmod)
		if err != nil {
			resolved = jmod
		}
		home = filepath.Dir(filepath.Dir(resolved))
	}
	jmodsDir := filepath.Join(home, "jmods")
	entries, err := os.ReadDir(jmodsDir)
	if err != nil {
		t.Skipf("jmods directory unavailable: %v", err)
	}
	for _, entry := range entries {
		name := entry.Name()
		if !strings.HasSuffix(name, ".jmod") {
			continue
		}
		mod := strings.TrimSuffix(name, ".jmod")
		out, err := exec.Command(jmod, "list", filepath.Join(jmodsDir, name)).Output()
		if err != nil {
			t.Fatalf("jmod list %s: %v", name, err)
		}
		for _, line := range strings.Split(string(out), "\n") {
			line = strings.TrimSpace(line)
			if !strings.HasPrefix(line, "classes/") || !strings.HasSuffix(line, ".class") {
				continue
			}
			line = strings.TrimPrefix(line, "classes/")
			if line == "module-info.class" || strings.HasPrefix(line, "META-INF/") ||
				strings.HasSuffix(line, "/package-info.class") {
				continue
			}
			slash := strings.LastIndexByte(line, '/')
			if slash <= 0 {
				continue
			}
			pkg := line[:slash]
			if got, ok := jdkPackageModules[pkg]; !ok || got != mod {
				t.Errorf("package %s: map has %q (ok=%v), jmods says %s", pkg, got, ok, mod)
			}
		}
	}
}
