# jc

[Public project board](https://aglio.xyz/b/Aao46_UP71LT6RweFCh_cFhZZhiDvji7)

Java to native compiler: `javac` produces bytecode, `jc` lowers it to LLVM IR,
`llc` emits an object file, and a small C runtime plus the platform linker build
a standalone binary. Same idea as Rust: one frontend, many target triples.

Two modes:

- **Native** (`jc build`): compiles bytecode through LLVM to a standalone
  binary. Runs real applications inside a documented JDK subset (JBox2D,
  org.json, GeographicLib, Commons Lang, Commons CLI, Commons Math, Jackson
  Core, jBCrypt, JSON.simple, SLF4J, Netty echo, Tomcat servlet) with
  reproducible proofs.
- **Bundled JVM** (`jc bundle`): packages a jar with a trimmed HotSpot runtime.
  Runs any JVM application, but it is a JVM distribution, not a native binary.

A full JVM-equivalent *native* runtime is not implemented; that is a
reimplementation of OpenJDK. See
[docs/compatibility.md](docs/compatibility.md) for the supported surface, the
bundling escape hatch, [docs/proofs.md](docs/proofs.md) for test evidence, and
[docs/plan.md](docs/plan.md) for the roadmap to translating arbitrary Java
applications.

```
Foo.java --javac--> Foo.class --jc--> Foo.ll --llc--> Foo.o --clang/zig--> Foo
```

## Quick start

```sh
# macOS
brew install llvm openjdk bdw-gc zig
# Debian/Ubuntu
sudo apt-get install llvm clang libgc-dev openjdk-21-jdk zig

make build

./build/jc run examples/hello/Hello.java
./build/jc build -o hello examples/hello/Hello.java
./build/jc build --target x86_64-unknown-linux-gnu -o hello-linux examples/hello/Hello.java
./build/jc targets
```

Input can be a `.java` file (compiled with `javac --release 8` by default, or
`-release <n>`), a `.class` file, a `.jar` (Main-Class from the manifest) or a
directory of classes. Extra javac options for `.java` inputs can be passed with
repeatable `-javac-arg <arg>`; `-parameters` is shorthand for
`-javac-arg -parameters` to retain reflection parameter names.

### Check native compatibility

`jc check` dry-runs native lowering without invoking LLVM and reports whether
the reachable dependency closure is fully supported, or which JDK classes,
methods, fields and bootstraps are missing:

```sh
./build/jc check examples/hello/Hello.java
./build/jc check -release 21 -json myapp.jar
```

Exit status is 0 when fully supported, 1 when unsupported dependencies are
found (including reflection-only methods that would become runtime-throwing
stubs), and 2 for input or javac errors. The report includes application/JDK
dependency counts, unsupported dependency names and the calling method, and
recommends `jc bundle` when full JVM compatibility is required.

## How it works

| Stage | Code | Notes |
| --- | --- | --- |
| class file parser | `internal/classfile` | constant pool, attributes, `Code`, exception table, bootstraps |
| class model | `internal/compile/world.go` | class loading, field layout, vtables, interface tables |
| stack analysis | `internal/compile/analyze.go` | JVMS verifier-style operand stack kinds per bytecode offset |
| lowering | `internal/compile/lower.go` | bytecode to typed LLVM IR |
| IR emitter | `internal/llvm` | small text IR builder |
| runtime | `runtime/jc_runtime.c` | objects, arrays, strings, exceptions, printing, GC hooks |
| runtime modules | `runtime/jc_io.c`, `runtime/jc_thread.c`, `runtime/jc_ref.c`, `runtime/jc_regex.c`, `runtime/jc_big.c` | files/streams/formatting, threads/monitors, references/finalization, regex, big numbers |
| driver | `cmd/jc` | javac invocation, main discovery, llc, linking, cross targets |

### Running all JVM apps: `jc bundle`

Native compilation stops at the documented subset. For applications that need
GUI toolkits, network I/O, `java.util.concurrent`, class loading or general
reflection, `jc bundle` produces a self-contained directory containing the
application jar and a trimmed JVM runtime created with `jlink`:

```sh
./build/jc bundle -o dist myapp.jar          # Main-Class from the manifest
./build/jc bundle -o dist -main com.acme.Main myapp.jar
dist/run                                     # dist/run.bat on Windows
```

This runs any JVM application (the JVM does the work), uses roughly 60 MB, and
is not a native binary. It exists because a full JVM-equivalent runtime in this
compiler would mean reimplementing OpenJDK plus JNI and the platform toolkits.

### Static runtime library

The runtime compiles to a static archive, `build/lib/<triple>/libjc.a`, and
`jc build` links against it instead of recompiling the C sources on every run:

```sh
make runtime                     # or: ./build/jc runtime
./build/jc runtime x86_64-unknown-linux-gnu
./build/jc build -runtime-lib /path/to/libjc.a -o app Foo.java
make install PREFIX=/usr/local   # jc, libjc.a and runtime headers
```

The archive is rebuilt automatically when any runtime `.c`/`.h` changes. Host
archives link against Boehm GC; cross-target archives are built with
`-DJC_NO_GC` (see [Cross compilation](#cross-compilation)).

### Link-time and profile-guided optimization

`-lto` compiles the C runtime to LLVM bitcode, links it with the generated Java
IR into one module, optimizes that module with `opt`, and emits the result. LLVM
can then inline and specialize runtime helpers at their Java call sites.
`-pgo` uses the same merged-bitcode path with profile instrumentation:

```sh
# LTO across generated IR and the C runtime
./build/jc build -lto -o hello examples/hello/Hello.java

# Instrumented build; writes hello-gen.profraw by default
./build/jc build -pgo generate -o hello-gen examples/hello/Hello.java
./hello-gen
# For a custom path: -pgo-out /tmp/hello.profraw, or set LLVM_PROFILE_FILE.

# Optimize using the profile (.profdata, .profraw, or a directory of .profraw)
./build/jc build -pgo hello-gen.profraw -o hello-pgo examples/hello/Hello.java
```

`-pgo <path>` accepts `.profdata` files directly and merges `.profraw` input
with `llvm-profdata` automatically. `-pgo auto` uses `default.pgo` if present.
`-pgo-generate`, `-pgo-use <path>` and `-pgo-out <path>` are aliases for the
corresponding forms. Profile generation requires the host target; `-lto` also
supports cross targets through zig-compiled runtime bitcode. `-runtime-lib`
cannot be combined with `-lto` or PGO.

### Runtime diagnostics options

Native binaries accept HotSpot-style diagnostics flags before program
arguments, or through `JC_OPTS` / `JAVA_TOOL_OPTIONS`; `jc build` and `jc run`
bake flags into the generated executable as defaults:

```sh
./build/jc build -Xmx64m -XX:+PrintGC -o app App.java
./app -XX:+PrintGCDetails -Xlog:gc:file=gc.log
./app -XX:+HeapDumpOnOutOfMemoryError -XX:HeapDumpPath=/tmp/app.hprof
JC_OPTS="-XX:ErrorFile=/tmp/app-err.log" ./app
```

Supported forms include `-Xmx`/`-Xms` and `-XX:MaxHeapSize`/`InitialHeapSize`
(heap limits are also visible through `Runtime`/management beans and
`RuntimeMXBean.getInputArguments()`), `-XX:+UseCompressedOops`/`-UseCompressedOops`
(reference strategy), `-XX:+PrintGC`, `-XX:+PrintGCDetails`,
`-XX:+PrintGCTimeStamps` and `-Xlog:gc[:file=<path>]` GC event logs,
`-XX:+HeapDumpOnOutOfMemoryError` with `-XX:HeapDumpPath` (HPROF written on
first OOM), `-XX:OnOutOfMemoryError=<command>`, `-XX:+CrashOnOutOfMemoryError`,
and `-XX:ErrorFile=<path>` for fatal-signal crash reports. Fatal signals
(`SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`, `SIGABRT`) write a HotSpot-style
crash report to stderr and `hs_err_pid<pid>.log`, with the crashing Java
frames and a symbolized native backtrace. Uncaught exceptions print their
full stack trace, causes and suppressed exceptions to stderr.

### Runtime tiering for dynamic code

Runtime-defined bytecode (for example classes from `Lookup.defineClass`) is
interpreted by default. Hot dynamic methods are recompiled into a decoded
instruction form with cached field/class lookups and inline-cache guards for
profile-guided receiver specialization; fallback dispatch keeps polymorphic
sites correct.

```sh
# Disable tiering (interpreter only)
JC_TIERED=off ./app

# Tune the hot threshold, print stats, and persist/consume a receiver profile
JC_TIER_THRESHOLD=128 JC_TIER_STATS=1 JC_TIER_PROFILE=app.tier ./app
```

The profile is read when present and rewritten on exit. `JC_TIER_PROFILE_OUT`
sets a separate output path.

### Value representation

Every JVM local and operand stack slot is an `i64` LLVM alloca. Primitives use
their JVM width semantics (`i32` truncation for `int`, bit patterns for
`float`/`double`), references are `ptrtoint` values. Because the whole operand
stack lives in memory, branch merges need no PHI nodes, and LLVM's `mem2reg`
promotes the slots back to SSA at `-O2`. Conservative Boehm GC scanning handles
the roots, so no stack maps are required.

### Exceptions

A method with an exception table pushes a `setjmp` frame on entry. Every
potentially throwing bytecode records its pc with `jc_set_pc`. `athrow` (and
implicit checks such as NPE, AIOOBE, divide by zero, class cast) call into the
runtime, which pops the current frame and `longjmp`s to it. The generated
handler dispatch compares the saved pc against the method's exception table,
checks `instanceof` for typed handlers, re-arms `setjmp` for the handler body,
and rethrows when nothing matches. `finally` works because javac emits it as a
catch-all entry. No C++ unwinder or libunwind dependency.

### Objects and dispatch

Instances start with a `jc_class*` pointer followed by 8-byte fields. Class
metadata is a `jc_class` struct emitted as an LLVM global, with a vtable of
method pointers. `invokevirtual` loads the vtable slot of the static receiver
type; `invokeinterface` goes through `jc_itab_lookup`, which walks the
implemented interface maps emitted for each class.

## Supported JDK surface

Implemented as runtime intrinsics today:

- `java.lang.Object`: `<init>`, `hashCode`, `equals`, `toString`, `getClass`
- `java.lang.String`: `length`, `charAt`, code point APIs (`codePointAt`/
  `codePointBefore`/`codePointCount`/`offsetByCodePoints`, `chars`/
  `codePoints` streams, `int[]` code point constructor), `equals`, `hashCode`,
  `isEmpty`, `toString`, `concat`, `substring`, `toCharArray`, `getChars`,
  `contentEquals`, `regionMatches` (with Unicode case folding),
  `equalsIgnoreCase`/`compareToIgnoreCase`, full Unicode `toUpperCase`/
  `toLowerCase` with locale-sensitive rules (Turkish/Azeri/Lithuanian/Greek
  final sigma), `strip`/`stripLeading`/`stripTrailing`, `isBlank`, `repeat`,
  `lines`, `<init>` from `char[]`/`String`/`StringBuilder`/`StringBuffer`,
  `valueOf`/`copyValueOf` for `int`/`long`/`boolean`/`char`/`float`/`double`/
  `Object`/`char[]`, `CASE_INSENSITIVE_ORDER`
- `java.lang.StringBuilder`: `<init>` variants, `append` (all common types,
  `CharSequence`, `char[]` ranges), `insert`, `delete`/`deleteCharAt`,
  `replace`, `setCharAt`, `substring`, `indexOf`/`lastIndexOf`, `reverse`,
  `capacity`/`ensureCapacity`, `toString`, `length`
- `java.io.PrintStream`/`PrintWriter`: `print`, `println` (all common types),
  `printf`/`format`, `flush`, `close`; targets stdout, stderr, a file or an
  `OutputStream`
- `java.io.File`: metadata, `mkdir(s)`, `delete`, `createNewFile`,
  `createTempFile`, `deleteOnExit` (cleaned up at exit), `list`/`listFiles`,
  absolute and canonical paths
- `java.io` binary streams: `ByteArrayInputStream`/`OutputStream`,
  `DataInputStream`/`DataOutputStream` (primitives, UTF), buffered streams
- `java.io` streams: `FileInputStream`/`FileOutputStream`, `FileReader`/
  `FileWriter`, `BufferedReader`/`BufferedWriter`, `InputStreamReader`,
  `StringReader`/`StringWriter`; `System.in`
- `String.format`/`printf` and complete `java.util.Formatter` surface: all
  conversion categories (`b h s c d i o x X f e g a t/T % n`), explicit and
  relative argument indexes, width/precision/flags, `Formattable` callbacks,
  `%t` date/time suffixes over `Date`/`Calendar`/long and `java.time` values,
  `BigInteger`/`BigDecimal` formatting, localized digits/separators/names,
  file/appendable destinations and the format exception hierarchy;
  `String.getBytes`, `new String(byte[])`
- `java.lang.Thread`: `start`, `run`, `join`, `sleep`, `yield`,
  `currentThread`, names, `isAlive`, `interrupt`, ids, priorities, daemon
  flags (daemon threads do not keep the process alive), thread groups,
  context class loaders, per-thread/default uncaught exception handlers;
  `interrupt` clears the flag and throws `InterruptedException` from
  `sleep`/`join`, `Object.wait` and blocking socket/stream I/O; `synchronized`
  blocks and methods, `Object.wait`/`notify`/`notifyAll`
- `java.lang.ref`: `WeakReference`/`SoftReference`/`PhantomReference`,
  `ReferenceQueue` (`poll`/blocking `remove`/timed `remove`),
  `Object.finalize()` overrides and `System.gc`/`System.runFinalization`
- `java.lang.ProcessBuilder`/`Process`/`ProcessHandle`: command/env/cwd,
  pipe/inherit/file/append/discard redirects, merged stderr, stdin/stdout/stderr
  streams and charset-aware readers/writers, `waitFor`/timed wait/exit values,
  background child reaping, `destroy`/`destroyForcibly`, pipelines,
  `Runtime.exec`/`halt`, shutdown hooks on normal exit and termination
  signals, and handle info/parent/children/descendants/onExit
- `java.lang.System.getProperty`/`getenv`, `java.util.Objects.requireNonNull`
- `java.util.Date`, `TimeZone` (IANA tzdb transitions and POSIX future rules),
  `GregorianCalendar`, `java.util.Locale`, `Currency`, `ResourceBundle`
  (`PropertyResourceBundle`/`ListResourceBundle`/`Control`),
  `java.text.Collator`/`RuleBasedCollator`/`CollationKey`,
  `BreakIterator` (word/line/sentence/character), `DateFormatSymbols`,
  `DecimalFormatSymbols`, bundled CLDR locale data for all Java 21 locales,
  `java.text.SimpleDateFormat`
  (localized names, numeric pattern subset, format and parse),
  `java.text.DecimalFormat`/`NumberFormat`, `Formatter` `%t` date/time conversions
- `java.time`: `LocalDate`/`LocalTime`/`LocalDateTime`/`Instant`/`Duration`
  (of/parse/getters/plus/minus/compare/ISO toString), `Month`/`DayOfWeek`
  constants, `DateTimeFormatter.ofPattern` and the ISO formatter constants
- `java.util.prefs`: `Preferences`/`AbstractPreferences` trees with system and
  user roots, XML file backing, typed values, flush/sync, node and preference
  listeners, and XML export/import
- TCP/UDP sockets: `Socket`, `ServerSocket`, socket `InputStream`/`OutputStream`
  (usable with the `java.io` readers/writers), accept threads, timeouts,
  connect/bind, full socket options (`setTcpNoDelay`, `setReuseAddress`,
  `setKeepAlive`, buffers, linger, traffic class, OOB inline,
  `StandardSocketOptions`/`setOption`/`getOption`/`supportedOptions`),
  IPv4/IPv6 and multicast (`DatagramSocket`, `DatagramPacket`,
  `MulticastSocket`, `NetworkInterface`), Unix domain `SocketChannel`/
  `ServerSocketChannel` with `StandardProtocolFamily.UNIX` and
  `UnixDomainSocketAddress`; `InetAddress`/`Inet4Address`/`Inet6Address`;
  `URL`/`HttpURLConnection` HTTP/1.1 client (status, headers,
  body, timeouts, error streams, 3xx redirects, HTTP proxies via system
  properties or `Proxy`/`Proxy.NO_PROXY`, chunked/de-chunked bodies, request
  bodies with streaming fixed-length and chunked uploads),
  `java.net.http` `HttpClient` sync/async with `HttpRequest`/`HttpResponse`,
  `HttpHeaders`, body handlers/publishers, redirects, cookies, proxies,
  timeouts, HTTP/2 (h2c upgrade, TLS ALPN, HPACK framing) and `WebSocket` with fragmented sends
- `java.nio` basics: `Paths`/`Files` (read/write/copy/move/delete,
  `list`/`walk`/`find`/`lines`/`walkFileTree`, stream access, path
  normalization/resolve/relativize, `PathMatcher` glob/regex, symbolic links,
  `BasicFileAttributes`/`PosixFileAttributes`/`DosFileAttributes`, POSIX
  permissions, `FileTime`, attribute views, and the default polling
  `WatchService`), `FileSystem`/`FileSystems`, `FileSystemProvider` and the
  default file provider, `jdk.zipfs` `jar:` filesystems (create/open/close,
  ZipPath, `Files` operations, glob matchers, persisted archives),
  `DirectoryStream`/`SeekableByteChannel`, charsets, `ByteBuffer` primitives
  and byte order, `java.util.Base64`
- `java.util.zip` `CRC32`/`Adler32` checksums, `Deflater`/`Inflater`
  (levels/strategies/dictionaries, stored/fixed/dynamic Huffman),
  `InflaterInputStream`/`GZIPInputStream`, `GZIPOutputStream`,
  `CheckedInputStream`/`CheckedOutputStream`, `ZipInputStream`/
  `ZipOutputStream`/`ZipEntry` (deflated or stored entries, zip64),
  `ZipFile`/`JarFile` random access, and `JarInputStream`/`JarOutputStream`/
  `JarEntry`/`Manifest`/`Attributes`; encrypted ZIP entries are rejected with
  `ZipException` like the JDK
- `java.util.Random` (JVM-compatible LCG), `Math.random`, `java.util.Scanner`
  (strings/files, delimiters, typed tokens)
- JCA/JCE crypto over the vendored BearSSL library: `MessageDigest`
  (MD5/SHA-1/SHA-224/SHA-256/SHA-384/SHA-512), `Signature`
  (RSA PKCS#1 v1.5/PSS, ECDSA), `Cipher` (AES ECB/CBC/CTR/GCM, RSA
  PKCS#1/OAEP), `Mac` (HMAC), `SecureRandom`, `KeyPairGenerator`
  (RSA/EC), `KeyFactory` and key encoders/decoders (X.509/PKCS#8),
  `KeyGenerator`, `KeyStore` (JKS and PKCS#12), `CertificateFactory` and
  `X509Certificate`/`X500Principal`, the `java.security.Security`/`Provider`
  API with embedded `java.security` properties and provider ordering,
  host-backed `jdk.crypto.cryptoki` `SunPKCS11` provider configuration and
  `sun.security.pkcs11.wrapper` token/session/cipher/digest/signature surface,
  embedded policy files, and the default `cacerts` truststore exposed through
  `javax.net.ssl.TrustManagerFactory`/`X509TrustManager`
- Security hardening: runtime `SecurityManager` permission checks for
  properties, core `java.io` file operations, process execution, sockets,
  exit, native library loading and class-loader creation; strict multi-signer
  signed-JAR verification; mutable provider registry
  (`addProvider`/`insertProviderAt`/`removeProvider`, filtered providers,
  provider validation). Native binaries remain ordinary host processes and
  JC's security model is cooperative, not an OS sandbox -- see
  `docs/compatibility.md` ("Security model and sandbox assumptions").
- Legacy security and JAAS: `SecurityManager` and `AccessController`
  (`doPrivileged`, privileged exception wrapping, access contexts and stack
  permission checks), `Policy` (custom providers and `implies`), permissions
  and custom `PermissionCollection`s (`BasicPermission`, `RuntimePermission`,
  `SecurityPermission`, `AllPermission`, `Permissions`, property/file/socket
  permissions), `ProtectionDomain`/`CodeSource`/`CodeSigner`, signed JAR
  verification (SF/manifest digests and PKCS#7 RSA/ECDSA signer signatures),
  `Subject` (`doAs`, `callAs`, `runAs`, credentials/principals), JAAS
  `LoginContext`/`Configuration`/`LoginModule` and standard callbacks;
  `javax.security.sasl` PLAIN/CRAM-MD5/ANONYMOUS/EXTERNAL clients and CRAM-MD5
  server plus Kerberos `KerberosPrincipal`/`KerberosKey`/`KerberosTicket`;
  built-in JGSS Kerberos provider with `Oid`/`GSSName`/`GSSManager`,
  credentials, mutual-auth context token exchange, context export/import,
  wrap/unwrap integrity and privacy, MIC verification, and the
  `com.sun.security.jgss` `GSSUtil`/extended context and credential bridge.
- JNDI (`javax.naming`, `javax.naming.directory`, `javax.naming.spi`,
  `javax.naming.ldap`): `InitialContext`/`InitialDirContext`/
  `InitialLdapContext`, `Context`/`DirContext` environments, in-memory custom
  `InitialContextFactory` and `Context` providers, `NamingManager`/
  `DirectoryManager` object/state factories and URL contexts, `CompositeName`/
  `CompoundName`/`LdapName`/`Rdn`, `Reference`/`RefAddr`/`LinkRef`,
  `Attributes`/`Attribute`/`SearchControls`, and built-in DNS, LDAP and RMI
  URL providers
- RMI (`java.rmi`, `java.rmi.registry`, `java.rmi.server`, `java.rmi.dgc`):
  `Naming`, `Registry`/`LocateRegistry`, `UnicastRemoteObject`,
  `RemoteObject`/`RemoteServer`/`RemoteStub`, remote dynamic proxies and
  exported-object invocation over JRMP-style TCP transport, `ObjID`/`UID`,
  `VMID`/`Lease`/`DGC`, `MarshalledObject`, `RMIClassLoader` and socket
  factories
- `java.util.concurrent` subset: atomics, `ReentrantLock`/`ReadWriteLock`,
  `Semaphore`, `CyclicBarrier`, `Condition`, `ArrayBlockingQueue`/
  `LinkedBlockingQueue`, `LinkedBlockingDeque`, `PriorityBlockingQueue`,
  `SynchronousQueue`, `ConcurrentHashMap` compute family and bulk
  forEach/search/reduce operations, failed
  `CompletableFuture` stages (`exceptionally`, `handle`, `whenComplete`),
  `ThreadLocal`, `TimeUnit`, `ConcurrentHashMap`, `ConcurrentLinkedQueue`,
  `Executors` pools, `ExecutorService`, `Future`, `Callable`,
  `CountDownLatch`, `CompletableFuture`/`CompletionStage` combinators,
  timeouts, cancellation, delayed/custom executors, `Phaser`, `Exchanger`,
  `LinkedTransferQueue`, `DelayQueue`, `ConcurrentSkipListMap`/`Set`,
  `CopyOnWriteArrayList`/`Set`, `ScheduledExecutorService`,
  `ExecutorCompletionService`, and `ForkJoinPool`/`ForkJoinTask`/
  `RecursiveTask`/`RecursiveAction` (including `commonPool()`)
- Classpath resources (embedded at compile time from the classpath entries)
  plus built-in JDK data resources (`lib/security/cacerts`,
  `conf/security/java.security`, policy files), `Class.getResourceAsStream`,
  `ClassLoader.getResourceAsStream`, `java.util.Properties`, and
  `java.util.ServiceLoader` from `META-INF/services`
- `java.compiler` / `javax.tools` / `jdk.compiler`: `ToolProvider.getSystemJavaCompiler`/
  `getSystemDocumentationTool`, `JavaCompiler.run`/`getTask` and
  `com.sun.tools.javac.Main.compile`, `StandardJavaFileManager` locations and
  file objects, custom `JavaFileObject`/`JavaFileManager` input/output,
  `Diagnostic`/`DiagnosticCollector` diagnostics, `SourceVersion`,
  `JavacTask.parse`/`analyze`/`generate` with parsed compilation units and
  elements, and annotation-processing `Processor`/`AbstractProcessor` metadata.
  Native `Processor` instances passed through `CompilationTask.setProcessors`
  execute in-process with `ProcessingEnvironment`/`Filer`/`Messager`/
  `RoundEnvironment` and generated source/class output; an in-process source
  compiler fallback handles simple compilation when no host `javac` is on
  `PATH`. The host JDK javac remains the full-language fallback when installed
  (including `-processor`/`-processorpath` processors)
- `jdk.javadoc` / Doclet API: `DocumentationTool.run`/`getTask`,
  `jdk.javadoc.doclet.Doclet`/`Doclet.Option`/`Reporter`/`DocletEnvironment`,
  custom Doclet execution with option processing and `Reporter` diagnostics,
  `com.sun.source.util.DocTrees`/`DocTreePath`/`DocTreeScanner`, parsed
  `DocCommentTree` and doc trees (`TextTree`, block tags, `@param`/`@return`/
  `@see`/`@throws`/inline tags), `Elements`/`TypeElement`/`ExecutableElement`/
  `VariableElement`/`PackageElement` model queries, and standard HTML summary
  and type output
- Reflection over the compiled world: `Class.forName`, declared
  method/field/constructor lookup, `Method.invoke`, `Constructor.newInstance`,
  `Field` get/set, `Modifier`, `Proxy`/`InvocationHandler` and runtime
  annotations on classes/methods/fields. Dynamic proxies are cached per class
  loader and ordered interface list, implement exactly the requested
  interfaces, forward `equals`/`hashCode`/`toString` and interface methods with
  annotation-forwarded `Method` objects, support `getProxyClass`/`isProxyClass`/
  `getInvocationHandler`, and dispatch default methods through
  `InvocationHandler.invokeDefault` (parameter types are not matched for
  ordinary classes; classes not in the compiled closure are invisible;
  reflection-only bodies that need unsupported JDK APIs become throwing stubs)
- JNI bridge: `System.load`/`loadLibrary`/`mapLibraryName` (including
  extracting embedded native library resources to temporary files removed at
  exit), native method
  trampolines with short/long symbol resolution, `JNI_OnLoad` and
  `RegisterNatives`/`UnregisterNatives`, the standard `JNIEnv`
  table (classes, methods/constructors, fields, objects, strings, primitive
  and object arrays, critical array/string sections, monitors, reflection
  IDs and direct `ByteBuffer`s), handle-based local/global/weak references,
  native-to-Java upcalls including constructors and virtual dispatch, pending
  exceptions (`Throw`/`ThrowNew`, `ExceptionCheck`, `ExceptionOccurred`,
  `ExceptionClear`), and the exported invocation API entry points
  (`JNI_CreateJavaVM`, `JNI_GetCreatedJavaVMs`,
  `JNI_GetDefaultJavaVMInitArgs`). Calls use the portable C ABI trampoline
  from W9 rather than an external libffi dependency.
- Lambdas, method references and constructor references through
  `LambdaMetafactory`; `String` concatenation through `StringConcatFactory`
  on `--release 9` and newer
- Foreign Function & Memory API (`java.lang.foreign`): `Linker.nativeLinker`/
  `defaultLookup`, `SymbolLookup.libraryLookup`/`loaderLookup`/`find`/`or`,
  `Arena` (`ofAuto`/`ofGlobal`/`ofConfined`/`ofShared`, scopes, close
  invalidation), `MemorySegment` native/heap/address segments, slices,
  reinterpret, byte layouts, UTF-8 strings, fills, copies, mismatch, arrays and
  `ByteBuffer` bridging, `SegmentAllocator` slicing/prefix allocators,
  `ValueLayout`/`AddressLayout`/`SequenceLayout`/`StructLayout`/`UnionLayout`/
  `PaddingLayout` and path selection, `FunctionDescriptor` and `toMethodType`,
  `Linker.Option.firstVariadicArg`/`isTrivial`, native downcalls through the
  portable C ABI bridge (scalars, pointers, structs by value, void), and upcall
  stubs on x86_64 SysV hosts that call Java `MethodHandle`s from native code.
  Arena allocations and upcall closures are tied to arena lifetime; heap
  segments keep their backing arrays alive for the GC; `System.load`/
  `loadLibrary` JNI symbols are visible to FFM lookups.
- JNA (`com.sun.jna` subset): `NativeLibrary.getInstance`/`getProcess`/
  `getFunction`/`getGlobalVariableAddress`, `Function` typed invoke methods,
  `Native.load`/`loadLibrary` interface mapping through dynamic proxies,
  `Pointer`/`Memory` native memory access, primitive-array read/write, and the
  `ByReference`/`NativeLong` wrappers; symbols are resolved with `dlsym` and
  called through the portable C ABI bridge
- JDBC SQLite via JNI: `java.sql`/`javax.sql` driver discovery and the
  `DriverManager`/`Connection`/`Statement`/`PreparedStatement`/`ResultSet`
  contracts work with JNI-backed drivers (verified against SQLite in
  `TestJDBCSQLite` and against the external `sqlite-jdbc` jar, including
  bundled native-library extraction and cleanup, in `TestJDBCSQLiteJar`)
- `java.datatransfer` and `java.awt.dnd`: `DataFlavor`, `Transferable`,
  `StringSelection`, local/system `Clipboard` with `ClipboardOwner`/flavor
  listeners, `FlavorMap`/`SystemFlavorMap`; portable in-process drag-and-drop
  with `DragSource`, gesture recognizers, drop targets, events and listeners
- SWT and OpenGL: `org.eclipse.swt` widgets (`Display`, `Shell`, `Label`,
  `Button`, `Text`, `List`, `Canvas`, layouts, graphics values), event
  listeners, `asyncExec`/`syncExec`/`timerExec` dispatch and `GLCanvas` work
  in a headless-safe native model; the LWJGL-style `GL11`/`GL15`/`GL20`/`GL30`
  surface covers fixed-function state, matrices, shaders, buffers, textures and
  vertex arrays. On a native display the runtime probes installed SWT/LWJGL
  shared libraries, opens real native windows and a GLX context for
  `GLCanvas`/LWJGL `Display`, and forwards LWJGL calls to platform libGL;
  `JC_GUI=portable` keeps the deterministic headless model (verified by
  `TestSWTAndOpenGL` and the opt-in `TestNativeSWTAndLWJGLToolkits`)
- `java.lang.System`: `out`, `err`, `currentTimeMillis`, `nanoTime`, `exit`, `gc`
- Boxed primitives (`Integer`, `Long`, `Short`, `Byte`, `Float`, `Double`,
  `Boolean`, `Character`): `valueOf`, `xxxValue`, `toString`, `hashCode`,
  `equals`; `Integer.parseInt`/`Long.parseLong`, `toString`, `MAX_VALUE`,
  `MIN_VALUE`, `Double`/`Float` `isNaN`/`isInfinite`/`isFinite`
- `java.lang.Math` and `StrictMath`: `abs`, `min`, `max`, `sqrt`, `sin`, `cos`,
  `tan`, `asin`, `acos`, `atan`, `atan2`, `pow`, `exp`, `log`, `log10`,
  `log1p`, `expm1`, `cbrt`, `hypot`, `floor`, `ceil`, `rint`, `round`,
  `toRadians`, `toDegrees`, `ulp`, `signum`, `copySign`, `IEEEremainder`
- `java.lang.Character`: full Unicode classification (`isDigit`, `isLetter`,
  `isLetterOrDigit`, `isWhitespace`, `isSpaceChar`, `isUpperCase`,
  `isLowerCase`, `isTitleCase`, `isAlphabetic`, `isIdeographic`, `isDefined`,
  `isISOControl`, `isMirrored`, `isIdentifierIgnorable`, Java/Unicode
  identifier start/part, emoji properties), `getType`, `getDirectionality`,
  `digit`/`getNumericValue`/`forDigit`, case conversion (`toUpperCase`/
  `toLowerCase`/`toTitleCase`), code point and surrogate APIs, `toString`,
  `compare`, `hashCode`, `reverseBytes` and type/codepoint constants
- `java.text.Normalizer`: `NFC`, `NFD`, `NFKC`, `NFKD`, `isNormalized` and
  the `Normalizer.Form` enum
- `java.util.Arrays.fill` and `Arrays.sort` for primitive and reference arrays
  (single threaded; reference sorts call `Comparable.compareTo`)
- Native containers: `ArrayList` (full list surface), `HashMap`,
  `LinkedHashMap` (insertion or access order, `removeEldestEntry`),
  `IdentityHashMap` (reference keys), `WeakHashMap` (GC-cleared weak keys),
  `EnumMap`, `EnumSet`, `BitSet` (ranges, bit operations, array/stream
  round trips), `TreeMap` (natural/comparator order), `TreeSet`,
  `LinkedList`, `ArrayDeque` (null rejection, descending iterator,
  occurrence removal), `PriorityQueue`, `Set`/`Map.Entry`/`values()` views;
  Java 8 `Map` default methods incl. `compute*`/`merge`/`forEach`
- `java.util.Collections`: `sort` (natural and comparator), `reverse`, `swap`,
  `frequency`, `emptyList/emptyMap/emptySet`, `singletonList`,
  `unmodifiableCollection/List/Set/Map/SortedSet/NavigableSet/SortedMap/
  NavigableMap`, `synchronizedCollection/List/Set/Map/SortedSet/NavigableSet/
  SortedMap/NavigableMap`; `Optional`; `Objects.requireNonNull/hash/equals`
- Text: `String.split`/`matches`/`replaceAll`/`replaceFirst`/`contains`/
  `lastIndexOf`/`join`/`repeat`, `StringBuilder` editing (`insert`, `delete`,
  `replace`, `setCharAt`, `substring`, `setLength`), `Integer/Long/Character
  .compare`, `Boolean.parseBoolean`
- `java.util.Arrays.asList/toString/copyOf/copyOfRange`, `Collections.min/max`,
  `Math.floorMod`/`floorDiv`/`addExact`/`multiplyExact`/`toIntExact`
- `java.util.stream` subset: `Collection.stream`/`Stream.of`, `map`/`filter`/
  `forEach`/`count`/`sorted`/`distinct`/`limit`/`skip`, `collect` with
  `Collectors.toList`/`toSet`/`joining`/`counting`, match/find/first/toArray,
  `mapToInt`, `IntStream.range`/`of`/`map`/`filter`/`sum`/`boxed`/`toArray`,
  `Comparator.naturalOrder`/`reverseOrder` and key-extractor comparator
  chains (`comparing`, `comparingInt`, `thenComparing`, `thenComparingInt`,
  `reversed`, downstream key-comparator overloads, `nullsFirst`/`nullsLast`;
  eager evaluation)
- `java.lang.Enum` (`<init>`, `name`, `ordinal`, `toString`, `compareTo`)
- `java.util.regex` `Pattern`/`Matcher` (capture and named groups, backrefs,
  lookaround, greedy/reluctant/possessive quantifiers, embedded flags, split
  limits, quoting/replacements, Unicode classes)
- `java.io` readers and in-memory writers (`StringReader`, `BufferedReader`,
  `StringWriter`), `PrintStream`
- `java.math.BigInteger`/`BigDecimal`/`MathContext`/`RoundingMode`:
  arbitrary-precision parse/format/radix/byte conversion, arithmetic,
  `modPow`/`modInverse`/`gcd`, shifts and bit operations,
  `divideAndRemainder`, `pow`/`sqrt`, `precision`/`ulp`, `MathContext`
  rounding, `setScale`, and every `RoundingMode`
- `java.util.Iterator`, `Set`, `Map.Entry` views over the native collections
- `java.lang.System.arraycopy`
- `java.lang.Object.clone` (arrays and shallow object copies)
- `java.lang.Class.isInstance`, `isAssignableFrom`, `desiredAssertionStatus`
- `Float`/`Double` bit conversions and comparisons
- `java.lang.reflect.Array.getLength`
- `java.lang.Throwable`: `<init>`, `getMessage`/`getCause`/`initCause`, `toString`, `fillInStackTrace`, `getStackTrace`/`printStackTrace`, `addSuppressed`/`getSuppressed`; class initialization wraps failures in `ExceptionInInitializerError` and marks erroneous classes with `NoClassDefFoundError`
- `java.lang.Class`: `getName`

Everything else from the JDK is not available; calls fail at compile time with
the offending method. Only methods reachable from `main` are lowered, so
unused library code that needs an unsupported API does not block the build.
Static initializers of touched classes still run, and they must stay inside the
surface too.

## Real jars

`examples/geodesic` builds against
[GeographicLib-Java](https://mvnrepository.com/artifact/net.sf.geographiclib/GeographicLib-Java)
2.0 (a Java 7 jar with no dependencies) and computes geodesic distances:

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/GeographicLib-Java-2.0.jar \
  -o geo examples/geodesic/GeoMain.java
./geo
```

The output matches the JVM up to last-digit floating point differences
(~1e-16 relative, libm versus Java's StrictMath). Apache Commons Lang
`StringUtils`, `ArrayUtils`, `NumberUtils` and `DateUtils` now compile and run
natively too; see [Apache Commons Lang](#apache-commons-lang). Commons CLI,
Commons Math, jBCrypt, JSON.simple, SLF4J Simple and the Gson/Jackson/Guava/H2
examples below also run natively with HotSpot-identical stdout.

### org.json

`examples/json` parses a document with [org.json](https://mvnrepository.com/artifact/org/json/json/20231013),
reads typed values, mutates the object and serializes it back.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/json-20231013.jar \
  -o jsonapp examples/json/JsonApp.java
./jsonapp
```

`TestJSONApp` compares behaviour exactly and the serialized document as JSON
(map iteration order is unspecified; see [docs/proofs.md](docs/proofs.md)).

### JBox2D

`examples/physics` runs the [JBox2D](https://mvnrepository.com/artifact/org.jbox2d/jbox2d-library)
physics engine: 167 classes, Java 6 bytecode, no invokedynamic, 13 bodies with
circles and boxes falling onto a ground plane for 600 steps.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/jbox2d-library-2.2.1.1.jar \
  -o physics examples/physics/Physics.java
./physics
```

Native output is byte-identical to `java` (same float results, same body order,
same contact count). A 801-body, 900-step run also matches exactly and takes
~13 s native versus ~2.7 s on HotSpot; the remaining gap is allocation and
runtime-call overhead, not algorithms.

### Apache Commons Collections

`examples/collections` uses [Commons Collections 4](https://mvnrepository.com/artifact/org.apache.commons/commons-collections4)
list utilities and a counted bag.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/commons-collections4-4.4.jar \
  -o collections examples/collections/CollectionsApp.java
./collections
```

### Apache Commons Codec

`examples/codec` exercises [Commons Codec](https://mvnrepository.com/artifact/commons-codec/commons-codec)
Base64, hex and digest helpers.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/commons-codec-1.16.0.jar \
  -o codec examples/codec/CodecApp.java
./codec
```

### Apache Commons Lang

`examples/commonslang` uses [Commons Lang 3](https://mvnrepository.com/artifact/org.apache.commons/commons-lang3)
string, array, number and date helpers, including `StringUtils` regex-backed
splitting.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/commons-lang3-3.12.0.jar \
  -o commonslang examples/commonslang/CommonsLangApp.java
./commonslang
```

### Jackson Core

`examples/jackson` uses the [Jackson](https://mvnrepository.com/artifact/com.fasterxml.jackson.core/jackson-core)
streaming parser and generator without databind.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/jackson-core-2.17.1.jar \
  -o jackson examples/jackson/JacksonCoreApp.java
./jackson
```

### Apache Commons CLI

`examples/cli` parses options and renders help with [Commons CLI](https://mvnrepository.com/artifact/commons-cli/commons-cli).

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/commons-cli-1.6.0.jar \
  -o cli examples/cli/CliApp.java
./cli
```

### Apache Commons Math

`examples/math` uses [Commons Math](https://mvnrepository.com/artifact/org.apache.commons/commons-math3)
descriptive statistics, fractions and `FastMath`.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/commons-math3-3.6.1.jar \
  -o math examples/math/MathApp.java
./math
```

### Gson

`examples/gson` parses JSON with [Gson](https://mvnrepository.com/artifact/com.google.code.gson/gson),
builds `JsonObject` values with strings, booleans and arrays, and demonstrates
`GsonBuilder`, `toJson` and `fromJson` in `GsonRoundTripApp.java`.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/gson-2.10.1.jar \
  -o gsonapp examples/gson/GsonApp.java
./gsonapp
```

### jBCrypt

`examples/bcrypt` hashes and verifies passwords with [jBCrypt](https://mvnrepository.com/artifact/org.mindrot/jbcrypt).

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/jbcrypt-0.4.jar \
  -o bcrypt examples/bcrypt/BcryptApp.java
./bcrypt
```

### SLF4J Simple

`examples/slf4j` logs through [SLF4J](https://mvnrepository.com/artifact/org.slf4j/slf4j-api)
with the simple provider.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/slf4j-api-2.0.13.jar:testdata/jars/slf4j-simple-2.0.13.jar \
  -o slf4j examples/slf4j/Slf4jApp.java
./slf4j
```

### JSON.simple

`examples/jsonsimple` parses and builds JSON with [JSON.simple](https://mvnrepository.com/artifact/com.googlecode.json-simple/json-simple).

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/json-simple-1.1.1.jar \
  -o jsonsimple examples/jsonsimple/JsonSimpleApp.java
./jsonsimple
```

### JNA

`examples/native` calls libc through [JNA](https://mvnrepository.com/artifact/net.java.dev.jna/jna)
without writing a Java native bridge.

```sh
scripts/fetch-test-jars.sh
./build/jc build -cp testdata/jars/jna-5.14.0.jar \
  -o nativeapp examples/native/JnaApp.java
./nativeapp
```

## Cross compilation

`llc` produces the target object; `zig cc` provides the link step and sysroot.
Boehm GC is not cross-built, so non-host targets compile the runtime with
`-DJC_NO_GC` and use `calloc` without collection. `-static` requests a fully
static executable and builds the host runtime without GC as well; Apple
targets reject `-static` because their dyld does not support static
executables. Add a target libgc and drop that define when you need a collected
cross build.

Targets live in `cmd/jc/main.go` and are listed by `jc targets`: macOS
arm64/x86_64, Linux gnu and musl on x86_64/aarch64, Windows gnu on
x86_64/aarch64, FreeBSD x86_64, riscv64/powerpc64le Linux, Android
x86_64/aarch64, and iOS arm64 plus arm64/x86_64 simulators.

Android and iOS targets require an external SDK sysroot. Pass `-sysroot <dir>`
or set `JC_SYSROOT_<TRIPLE>` / the target-specific variable
`JC_ANDROID_SYSROOT` or `JC_IOS_SYSROOT` (the driver also recognizes
`ANDROID_NDK_ROOT`/`ANDROID_NDK_HOME` and `IOS_SDKROOT`/`SDKROOT`). The
sysroot is forwarded to runtime compilation and linking and recorded in the
runtime archive cache stamp, so changing sysroots rebuilds `libjc.a` instead of
reusing incompatible objects. Mobile restrictions are listed by `jc targets`:
Android apps run under the process sandbox, may only load packaged native
libraries, and see limited `/proc` process information; iOS forbids process
spawning and runtime dynamic loading, and has no `/proc` filesystem.

The C ABI layer (`runtime/jc_abi.h`) classifies scalar, aggregate and varargs
calls for all target ABIs and provides register/stack call trampolines on x86_64
(System V and Windows), ARM64 (AAPCS64/Apple) and RISC-V. Generated functions
emit unwind tables (`uwtable`, SEH on Windows) and 16-byte stack alignment;
the runtime uses per-platform TLS and signal-based safepoints with
method/backedge polls (Boehm GC keeps its own stop-the-world pass). Runtime
archives are created with deterministic `ar` metadata, and Apple links use a
stable temporary output leaf so ad-hoc code signatures do not embed the final
output filename; repeated cross builds from different paths produce identical
binaries.

The corpus gate is target-aware: `JC_TARGET=<triple> go test ./internal/e2e
-run TestCorpus` cross-builds every corpus program for that triple and checks
the executable header. Targets runnable on the host (including static musl on
Linux) are executed and diffed against the JVM; set `JC_TARGET_RUNNER`, for
example `qemu-aarch64`, to execute another target through an emulator. Set
`JC_CORPUS_ARTIFACT_DIR` to keep the built binaries under `<dir>/<triple>/`.
CI runs this for all 11 host/desktop triples and uploads `libjc.a` plus the
corpus binaries as per-target workflow artifacts; the mobile triples and
`TestMobileTargetsAndRestrictions` validate target metadata and restrictions
without requiring SDKs.

## Limitations

- Runtime-generated classes defined through `Lookup.defineClass`,
  `ClassLoader.defineClass`, `Unsafe.defineClass` and JNI `DefineClass`
  execute in the bytecode interpreter with tiered hot-method recompilation.
  `Class.forName` and `ServiceLoader` only see classes in the compiled closure
  or already loaded at runtime; resources are embedded at compile time from
  the build classpath.
- `LambdaMetafactory`, `StringConcatFactory`, `ObjectMethods`,
  `ConstantBootstraps` and `SwitchBootstraps` bootstraps are lowered directly;
  other `invokedynamic` call sites link through a static bootstrap method
  returning `CallSite` (including mutable/volatile call sites, argument
  binding and typed varargs bootstrap arguments). Compiled-world call sites
  require the bootstrap method in the compiled closure; runtime-defined
  classes resolve and execute custom static bootstraps for both condy and
  invokedynamic at runtime with their defining class loader context.
- Monitors live in a runtime side table keyed by object address; `synchronized`
  blocks and methods, `wait`/`notify` and cross-thread locking work. Executors,
  futures, `CompletableFuture` chains and `CountDownLatch` exist, as do
  atomics, `ReentrantLock`/`ReadWriteLock`, `ThreadLocal`, `ConcurrentHashMap`,
  `ConcurrentLinkedQueue`, `ForkJoinPool`/`ForkJoinTask` and the blocking
  queues/deques. Parallel streams are accepted but evaluated eagerly on one
  thread (results match the JVM).
- The native containers are approximations: `TreeMap` range views are snapshot
  copies (writes through a view do not update the backing map),
  `LinkedList`/`ArrayDeque` share the array list storage (correct semantics,
  no linked-node performance), and `PriorityQueue` is a heap rather than the
  JDK's array layout.
- `Comparator.comparing`/`comparingInt`/`thenComparing`/`thenComparingInt`/
  `reversed` are supported through a generated comparator class, including
  `thenComparing(Comparator)`, downstream-comparator key overloads and
  `nullsFirst`/`nullsLast`.
- `HashMap` iteration order is insertion order; the JVM's order is unspecified.
- Reflection covers compiled and runtime-defined classes: lookup, invocation,
  parameter/return/field types, primitive `Class` objects (`int.class`,
  `Integer.TYPE`), runtime annotations and proxies. Custom class loaders,
  parent delegation and directory/jar `URLClassLoader` loading are supported;
  runtime-generated classes execute in the interpreter rather than being
  JIT-compiled.
- JNI libraries resolve symbols from the shared objects loaded by
  `System.load`/`loadLibrary`; `DefineClass` honors the supplied loader for
  classes present in the compiled image, and native direct `ByteBuffer`s use
  host memory supplied by the library. Native calls require a host with a
  compiled jc ABI trampoline (x86_64, ARM64, RISC-V); classes and fields
  visible through `JNIEnv` are those in the compiled world.
- Stack traces include class, method, file and line for program frames
  (`getStackTrace`/`printStackTrace`); frames inside the JVM runtime are absent.
- `RandomAccessFile` and `FileChannel` (over a `RandomAccessFile`) cover
  ByteBuffer read/write and positional IO; selectors, memory mapping, socket
  channels, TLS and `com.sun.net.httpserver` HTTP/HTTPS servers are supported.
  Named `java.time` zones/DST (fixed offsets and UTC work; the system default is
  UTC) and `Year` remain unsupported; `Period`/`YearMonth`/`MonthDay` are
  supported. TCP sockets, UDP datagrams and an HTTP/1.1 client with
  redirects, proxies and chunked uploads are available. AWT/Swing and JavaFX
  have native OS display peers on Linux/BSD (X11/XWayland), macOS (AppKit) and
  Windows (Win32): real windows, native screen size/DPI, platform fonts via
  fontconfig/FreeType, CoreText or DirectWrite, native mouse/keyboard/close
  events, software-rendered Java2D/Swing/JavaFX presentation and `java.awt.Robot`
  screen capture/input injection. The portable headless models remain the
  default fallback when no display is available or `JC_GUI=portable` is set;
  OpenJFX's own native Glass libraries are not loaded.
  Signatures of common reflection entry points compile, but the runtime path
  throws `UnsupportedOperationException`.
- Floating point results can differ from the JVM in the last digit because the
  runtime uses the platform libm instead of a strict port of fdlibm.

## Testing and publishing

```sh
scripts/fetch-test-jars.sh
make verify        # gofmt check, go vet, full test suite
make tier2         # T2 dynamic programs gate (Class.forName, ServiceLoader, annotations, proxies, bytecode generation, plugins)
make tier3         # T3 native ecosystem gate (JNI, JNA, JDBC, SWT/OpenGL)
make tier4         # T4 GUI and servers gate (AWT/Swing/JavaFX, HTTP server, real Netty/Tomcat servlet jar apps)
make fuzz          # 30s class-file parser fuzzing
make diff-fuzz     # seeded random Java programs diffed against HotSpot (N=40 SEED=1)
make conformance   # public differential suite + optional license-gated JCK adapter
make bench         # W10 benchmark corpus (JVM vs native, target + regression gates)
make bench-jbox2d  # JBox2D stress benchmark (JVM vs native)
scripts/check-popular-jars.sh  # popular JAR compatibility matrix (see docs/check-report.md)
scripts/check-minecraft.sh     # official Minecraft 1.21.11 server gap report (see docs/minecraft-report.md)
```

`go test ./...` builds every example and every program in `testdata/corpus`
with `javac`, runs them on the JVM and on the native binary, and compares
results. Popular JAR compatibility probes and their gaps are reported in
[docs/check-report.md](docs/check-report.md). `TestDifferentialFuzz` generates
seeded random Java programs and diffs their stdout and exit code against
HotSpot (`JC_DIFF_FUZZ` and `JC_DIFF_FUZZ_SEED` override the count and base
seed). `make conformance` runs
the curated public differential suite in `testdata/conformance/public-suite.tsv`
plus bytecode conformance and differential fuzzing, and drives the license-gated
JCK adapter when a licensed manifest is configured; see
[docs/conformance.md](docs/conformance.md). The interim native conformance
report, including the explicit blocked JCK status, is in
[docs/conformance-report.md](docs/conformance-report.md). `TestDeterministicBuild`
rebuilds the same program from different source and output paths and requires
byte-identical LLVM IR and binaries. The bundle test packages a jar and
runs the bundled runtime. Tests skip when `javac`, `java`, `jlink` or `llc` are
missing. `.github/workflows/ci.yml` runs the same on Linux and macOS and a
separate matrix runs `TestCorpus` for all 11 target triples, publishing the
cross-built runtime archive and corpus binaries as artifacts.
Benchmark results, methodology and perf CI gates are documented in
[docs/benchmarks.md](docs/benchmarks.md). JDK module coverage is tracked in
[docs/module-parity.md](docs/module-parity.md)
and `testdata/module-parity.json`; `TestModuleParity` runs the per-module apps
and the `module-parity` CI job enforces the checklist.

The repository is MIT licensed. `make install` installs `jc`, `libjc.a` and the
runtime headers under `PREFIX` (default `/usr/local`).
