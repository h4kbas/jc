package compile

import "testing"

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
	}
	for in, want := range cases {
		if got := jdkModuleForPackage(in); got != want {
			t.Errorf("jdkModuleForPackage(%q) = %q, want %q", in, got, want)
		}
	}
}
