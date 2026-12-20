# JDK module parity tracker

Checklist and CI coverage for every JDK 21 module (`java.base` through
`jdk.zipfs`). The machine-readable source is
`testdata/module-parity.json`; each entry has a representative app in
`testdata/modules/<module>/Main.java` and is exercised by CI through
`TestModuleParity` (`internal/e2e/module_parity_test.go`).

Status legend:

- **native** — representative app builds and runs natively in CI and is
  diffed against HotSpot; the module still has the gaps documented in
  [compatibility.md](compatibility.md).
- **partial** — meaningful native surface exists, but the module is not
  complete; CI compiles the app and runs `jc check` (no crash/drift gate).
- **missing** — no native implementation yet; CI compiles the app and runs
  `jc check` to track the expected unsupported dependencies.
- **meta** — aggregator, tooling, agent or internal module with no public
  executable API; CI runs the module-presence app through `jc check`.

Coverage: 69 modules — 32 native, 24 partial, 0 missing, 13 meta.

| Module | Status | App | Tests | Notes |
| --- | --- | --- | --- | --- |
| `java.base` | [x] native | `testdata/modules/java.base/Main.java` | TestModuleParity, TestCorpus, TestModuleSystem, TestCompatSurface | Core language, I/O, collections, concurrency, networking, crypto, XML dispatch; broad native subset. |
| `java.compiler` | [x] native | `testdata/modules/java.compiler/Main.java` | TestModuleParity, TestCorpus, TestInProcessCompilerTools | In-process compiler fallback and native Processor execution with javax.tools file manager/diagnostics; host javac fallback. |
| `java.datatransfer` | [ ] partial | `testdata/modules/java.datatransfer/Main.java` | TestModuleParity, TestClipboardDragAndDrop | DataFlavor/Transferable/StringSelection, clipboard flavor listeners, FlavorMap and portable AWT drag-and-drop. |
| `java.desktop` | [ ] partial | `testdata/modules/java.desktop/Main.java` | TestModuleParity, TestCorpus, TestAWTPeersAndEventLoop, TestSwingComponentsAndScreenshots, TestJavaFXSceneGraphControlsAndProperties, TestImageIOAndImageCodecs, TestJava2DRenderingAndFonts, TestClipboardDragAndDrop, TestPrintRuntime, TestNativeGUISwingPeers, TestNativeGUIJavaFXPeers | Beans, accessibility, AWT/Swing with portable and native OS display peers, ImageIO, Java2D, `java.awt.Robot`, and JavaFX with native Glass-compatible peers; OpenJFX native libraries and XAWT classes are not loaded. |
| `java.instrument` | [ ] partial | `testdata/modules/java.instrument/Main.java` | TestModuleParity, TestInstrumentationAgentTransform | Instrumentation API, `-javaagent` startup agents and runtime dynamic-class transformers; AOT classes support schema-checked redefinition and retransformation. |
| `java.logging` | [x] native | `testdata/modules/java.logging/Main.java` | TestModuleParity, TestCorpus | Logger hierarchy, handlers, formatters and LogManager. |
| `java.management` | [ ] partial | `testdata/modules/java.management/Main.java` | TestModuleParity, TestManagementRemote, TestManagementHooks | Platform MXBeans, MBeanServer and notifications. |
| `java.management.rmi` | [ ] partial | `testdata/modules/java.management.rmi/Main.java` | TestModuleParity, TestManagementRemote, TestManagementRmiMBean, TestManagementRmiProviders | JMX remote connector over the native RMI transport, registry/direct service URLs and protocol provider factories; remote MBean queries/notifications. |
| `java.naming` | [x] native | `testdata/modules/java.naming/Main.java` | TestModuleParity, TestJndiNamesReferencesAndProviders, TestJndiRmiProviderAndTransport | Native JNDI contexts, environments, name trees, references/object factories, attributes/search controls and built-in DNS, LDAP (BER) and RMI providers over runtime/jc_naming.c. |
| `java.net.http` | [x] native | `testdata/modules/java.net.http/Main.java` | TestModuleParity, TestCorpus | Native HttpClient sync/async, HttpRequest/HttpResponse, headers, body handlers/publishers, redirects/cookies/proxies/timeouts, HTTP/2 (TLS ALPN and cleartext h2c upgrade) and WebSocket over runtime/jc_httpclient.c. |
| `java.prefs` | [x] native | `testdata/modules/java.prefs/Main.java` | TestModuleParity, TestCorpus | Preferences tree with XML backing, listeners and export/import. |
| `java.rmi` | [ ] partial | `testdata/modules/java.rmi/Main.java` | TestModuleParity, TestJndiRmiProviderAndTransport | Native Naming, LocateRegistry/Registry, UnicastRemoteObject, remote proxies, MarshalledObject, DGC leases and RMI class loading over a jc-native TCP framing protocol; not HotSpot JRMP wire-compatible. |
| `java.scripting` | [x] native | `testdata/modules/java.scripting/Main.java` | TestModuleParity | ScriptEngineManager/ScriptEngine provider discovery, script engine surface, contexts, bindings and ScriptException. |
| `java.se` | [ ] meta | `testdata/modules/java.se/Main.java` | TestModuleParity | Aggregator module with no packages of its own. |
| `java.security.jgss` | [x] native | `testdata/modules/java.security.jgss/Main.java` | TestModuleParity, TestCorpus, TestGSSKerberosProviderSurface | GSS/Kerberos names, OIDs, credentials, token exchange, context import/export and message wrapping. |
| `java.security.sasl` | [ ] partial | `testdata/modules/java.security.sasl/Main.java` | TestModuleParity, TestCorpus | PLAIN/CRAM-MD5/ANONYMOUS/EXTERNAL SASL mechanisms. |
| `java.smartcardio` | [x] native | `testdata/modules/java.smartcardio/Main.java` | TestModuleParity | Host PC/SC terminal/card/APDU support with the JDK None provider fallback. |
| `java.sql` | [x] native | `testdata/modules/java.sql/Main.java` | TestModuleParity, TestJDBC, TestJDBCSQLite | DriverManager/JDBC core plus JNI-backed SQLite verification. |
| `java.sql.rowset` | [x] native | `testdata/modules/java.sql.rowset/Main.java` | TestModuleParity, TestRowSetXA | RowSetProvider/RowSetFactory with CachedRowSet, WebRowSet XML, JdbcRowSet and RowSetMetaDataImpl providers. |
| `java.transaction.xa` | [x] native | `testdata/modules/java.transaction.xa/Main.java` | TestModuleParity, TestRowSetXA | XAException error codes plus XAResource/Xid transaction-manager and resource semantics used by JDBC XA apps. |
| `java.xml` | [x] native | `testdata/modules/java.xml/Main.java` | TestModuleParity, TestCorpus | DOM/SAX/StAX/XPath/XSLT/schema subset over runtime/jc_xml.c. |
| `java.xml.crypto` | [x] native | `testdata/modules/java.xml.crypto/Main.java` | TestModuleParity, TestCorpus | DOM XMLSignature HMAC/SHA subset. |
| `jdk.accessibility` | [ ] partial | `testdata/modules/jdk.accessibility/Main.java` | TestModuleParity, TestCorpus | Accessibility utility classes are optional; javafx/AWT bridges absent. |
| `jdk.attach` | [ ] partial | `testdata/modules/jdk.attach/Main.java` | TestModuleParity, TestAttachDiagnostics | Native Attach API client/provider, local attach listener, Java/native agent loading and diagnostics. |
| `jdk.charsets` | [x] native | `testdata/modules/jdk.charsets/Main.java` | TestModuleParity, TestCorpus | Extended JDK charsets (GBK, Big5, Shift_JIS, windows-*, ISO-8859-*). |
| `jdk.compiler` | [x] native | `testdata/modules/jdk.compiler/Main.java` | TestModuleParity, TestCorpus, TestInProcessCompilerTools | In-process JavacTask parse/analyze model, in-process native Processors and host javac fallback for full-language compilation. |
| `jdk.crypto.cryptoki` | [ ] partial | `testdata/modules/jdk.crypto.cryptoki/Main.java` | TestModuleParity, TestPkcs11Provider | Host-backed `SunPKCS11` provider: configuration parses `java.security`-style config files and loads a host PKCS#11 module (`runtime/jc_pkcs11.c`), exposing token/session/object/key/cipher/digest/signature calls via `sun.security.pkcs11.wrapper.PKCS11`. JCA operations selected through the provider execute on JC's embedded BearSSL engine. |
| `jdk.crypto.ec` | [ ] partial | `testdata/modules/jdk.crypto.ec/Main.java` | TestModuleParity, TestCorpus | SunEC-provider EC keys/signatures through the native crypto runtime. |
| `jdk.dynalink` | [x] native | `testdata/modules/jdk.dynalink/Main.java` | TestModuleParity | Operation/CallSiteDescriptor, DynamicLinkerFactory/DynamicLinker, GuardedInvocation and relinkable call sites. |
| `jdk.editpad` | [ ] meta | `testdata/modules/jdk.editpad/Main.java` | TestModuleParity | JDK tooling module with no public API packages. |
| `jdk.hotspot.agent` | [ ] partial | `testdata/modules/jdk.hotspot.agent/Main.java` | TestModuleParity, TestToolingModules | HotSpotAgent attach/detach/startServer lifecycle, Tool lifecycle, PMap/JStack/HeapDumper diagnostics and VM metadata over the native diagnostics runtime. |
| `jdk.httpserver` | [x] native | `testdata/modules/jdk.httpserver/Main.java` | TestModuleParity, TestCorpus, TestHttpServerTimerGCThreads | Native com.sun.net.httpserver HttpServer/HttpsServer with contexts, filters, authenticators, executor dispatch, streaming exchanges and TLS via HttpsConfigurator/HttpsParameters over runtime/jc_httpserver.c. |
| `jdk.incubator.vector` | [x] native | `testdata/modules/jdk.incubator.vector/Main.java` | TestModuleParity, TestVectorDifferential | Vector API species, typed vectors, masks, operators and reductions over the six JDK lane types via runtime/jc_vector.c. |
| `jdk.internal.ed` | [ ] meta | `testdata/modules/jdk.internal.ed/Main.java` | TestModuleParity | Internal editor module with no public API packages. |
| `jdk.internal.jvmstat` | [ ] partial | `testdata/modules/jdk.internal.jvmstat/Main.java` | TestModuleParity, TestToolingModules | Local MonitoredHost/MonitoredVm discovery and runtime performance counters (uptime, heap, class loading and system properties), Monitor/Units/Variability, VmIdentifier/HostIdentifier, events and MonitoredVmUtil. |
| `jdk.internal.le` | [ ] partial | `testdata/modules/jdk.internal.le/Main.java` | TestModuleParity, TestToolingModules | Dumb TerminalBuilder/Terminal streams and capabilities, Size, Attributes flags/control chars, NonBlockingReader, LineReader/History/Buffer/ParsedLine and internal JLine exceptions. |
| `jdk.internal.opt` | [ ] meta | `testdata/modules/jdk.internal.opt/Main.java` | TestModuleParity | Internal option parser module with no public API packages. |
| `jdk.internal.vm.ci` | [ ] partial | `testdata/modules/jdk.internal.vm.ci/Main.java` | TestModuleParity, TestToolingModules | JVMCI meta/code/runtime/service surface: JavaKind/JavaConstant/PrimitiveConstant conversions, Assumptions, Architecture/TargetDescription/Register/InstalledCode models and disabled-runtime error matching HotSpot when no compiler backend is present. |
| `jdk.internal.vm.compiler` | [ ] meta | `testdata/modules/jdk.internal.vm.compiler/Main.java` | TestModuleParity | Internal compiler module with no public API packages. |
| `jdk.internal.vm.compiler.management` | [ ] meta | `testdata/modules/jdk.internal.vm.compiler.management/Main.java` | TestModuleParity | Internal compiler management module with no public API packages. |
| `jdk.jartool` | [x] native | `testdata/modules/jdk.jartool/Main.java` | TestModuleParity, TestJDKTooling | `JarSigner` builder/signing via host jarsigner, `KeyStore.PrivateKeyEntry`, and `jc jar` CLI replacement. |
| `jdk.javadoc` | [x] native | `testdata/modules/jdk.javadoc/Main.java` | TestModuleParity, TestCorpus, TestJavaDocTools | In-process DocumentationTool/Doclet execution with DocTrees, doc comments, model elements and standard HTML output. |
| `jdk.jcmd` | [ ] meta | `testdata/modules/jdk.jcmd/Main.java` | TestModuleParity | JDK diagnostic tools are not part of the native runtime. |
| `jdk.jconsole` | [ ] partial | `testdata/modules/jdk.jconsole/Main.java` | TestModuleParity, TestToolingModules | JConsoleContext/ConnectionState and JConsolePlugin context/listener/dispose plugin API. |
| `jdk.jdeps` | [ ] meta | `testdata/modules/jdk.jdeps/Main.java` | TestModuleParity, TestJDKTooling | Tool-only module; `jc javap` and `jc jdeps` replacements cover application/build-tool invocation. |
| `jdk.jdi` | [x] native | `testdata/modules/jdk.jdi/Main.java` | TestModuleParity | JDI client over JDWP (connectors, events, breakpoints, stack frames and values). |
| `jdk.jdwp.agent` | [ ] meta | `testdata/modules/jdk.jdwp.agent/Main.java` | TestModuleParity | JDWP agent module with no public API packages; native `dt_socket` JDWP server via `-agentlib:jdwp`. |
| `jdk.jfr` | [x] native | `testdata/modules/jdk.jfr/Main.java` | TestModuleParity, TestJDKTooling | Recording lifecycle, event settings/enablement, `ThreadSleep`/custom events, `RecordingFile` consumption, configurations and listeners. |
| `jdk.jlink` | [ ] meta | `testdata/modules/jdk.jlink/Main.java` | TestModuleParity | jlink/jmod tools are not part of the native runtime. |
| `jdk.jpackage` | [ ] meta | `testdata/modules/jdk.jpackage/Main.java` | TestModuleParity | jpackage tool is not part of the native runtime. |
| `jdk.jshell` | [x] native | `testdata/modules/jdk.jshell/Main.java` | TestModuleParity, TestJDKTooling | JShell builder/eval, persistent variables/methods/types/imports, snippet status/events/values and SourceCodeAnalysis over host-javac execution. |
| `jdk.jsobject` | [x] native | `testdata/modules/jdk.jsobject/Main.java` | TestModuleParity | JSObject bridge dispatch and JSException surface. |
| `jdk.jstatd` | [ ] meta | `testdata/modules/jdk.jstatd/Main.java` | TestModuleParity | jstatd tool module has no public API packages. |
| `jdk.localedata` | [x] native | `testdata/modules/jdk.localedata/Main.java` | TestModuleParity, TestCorpus | Bundled CLDR locale data used by collation, text and time. |
| `jdk.management` | [ ] partial | `testdata/modules/jdk.management/Main.java` | TestModuleParity, TestManagementHooks | com.sun.management MXBean extensions. |
| `jdk.management.agent` | [ ] partial | `testdata/modules/jdk.management.agent/Main.java` | TestModuleParity, TestManagementAgent | Management agent entry points verified by TestManagementAgent. |
| `jdk.management.jfr` | [ ] partial | `testdata/modules/jdk.management.jfr/Main.java` | TestModuleParity, TestJDKTooling | FlightRecorderMXBean platform bean, recording control/streams, settings and info objects; configuration metadata is minimal. |
| `jdk.naming.dns` | [ ] partial | `testdata/modules/jdk.naming.dns/Main.java` | TestModuleParity, TestJndiNamesReferencesAndProviders | Native built-in DNS JNDI provider (com.sun.jndi.dns and dns URL context) with DNS wire queries over runtime/jc_naming.c; internal provider module with no public API packages. |
| `jdk.naming.rmi` | [ ] partial | `testdata/modules/jdk.naming.rmi/Main.java` | TestModuleParity, TestJndiNamesReferencesAndProviders, TestJndiRmiProviderAndTransport | Native built-in RMI JNDI provider/URL context (com.sun.jndi.rmi.registry) over runtime/jc_naming.c and runtime/jc_rmi.c; internal provider module with no public API packages. |
| `jdk.net` | [ ] partial | `testdata/modules/jdk.net/Main.java` | TestModuleParity | Extended socket options are only partly mapped. |
| `jdk.nio.mapmode` | [ ] partial | `testdata/modules/jdk.nio.mapmode/Main.java` | TestModuleParity, TestCorpus | ExtendedMapMode enum surface; native mmap uses standard MapMode. |
| `jdk.random` | [x] native | `testdata/modules/jdk.random/Main.java` | TestModuleParity, TestJdkRandom | All ten jdk.random LXM/Xoroshiro/Xoshiro providers, RandomGenerator/RandomGeneratorFactory discovery and metadata. |
| `jdk.sctp` | [x] native | `testdata/modules/jdk.sctp/Main.java` | TestModuleParity | Host SCTP channel/server/multi-channel surface, MessageInfo, notifications and options. |
| `jdk.security.auth` | [ ] partial | `testdata/modules/jdk.security.auth/Main.java` | TestModuleParity, TestCorpus | JAAS login modules and principals subset. |
| `jdk.security.jgss` | [x] native | `testdata/modules/jdk.security.jgss/Main.java` | TestModuleParity, TestCorpus, TestGSSKerberosProviderSurface | GSSUtil JAAS bridge, Extended GSS interfaces, inquire types and authorization data entries. |
| `jdk.unsupported` | [x] native | `testdata/modules/jdk.unsupported/Main.java` | TestModuleParity, TestInternalUnsafe, TestCorpus | sun.misc.Unsafe, sun.reflect and com.sun.nio.file hooks. |
| `jdk.unsupported.desktop` | [ ] meta | `testdata/modules/jdk.unsupported.desktop/Main.java` | TestModuleParity | Swing interop provider is not implemented natively. |
| `jdk.xml.dom` | [x] native | `testdata/modules/jdk.xml.dom/Main.java` | TestModuleParity | HTML/CSS/stylesheets/XPath DOM extension interfaces, constants and XPathException over the XML DOM stack. |
| `jdk.zipfs` | [x] native | `testdata/modules/jdk.zipfs/Main.java` | TestModuleParity, TestCorpus | jdk.zipfs jar: filesystem provider. |

## CI coverage

`TestModuleParity` compares the manifest against `java --list-modules`,
verifies every module has an app and test, compiles each app with
`javac`, and either diffs the native binary against HotSpot (`native`) or
runs `jc check` and rejects compiler crashes (`partial`, `missing`,
`meta`). The `module-parity` CI job runs it on every pull request.

Update the manifest, app, and this table together when a module moves
between statuses or gains a proof test.
