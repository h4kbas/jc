# Plan: translating all Java applications

This is the engineering plan for growing `jc` from "runs real applications
inside a documented subset" to "translates arbitrary Java applications to
native code". It is deliberately explicit about the boundary: a purely static,
closed-world translator cannot reach every JVM application, because Java
programs are allowed to load code, call native libraries and reflect at
runtime. Reaching *all* of them requires either (a) implementing a complete
JVM-equivalent runtime including JNI and platform toolkits, or (b) embedding an
interpreter/JIT for the dynamic remainder. The plan covers (a), with (b) as the
fallback that makes 100% coverage achievable.

## Current state

| Area | Status |
| --- | --- |
| Class file parser (CP, attributes, Code) | done (`internal/classfile`) |
| Bytecode verifier | done (`internal/compile/verify.go`: StackMapTable validation, full verification types, type merging, locals/stack/max limits, handler frames, unreachable-code checks; legacy inference for class versions <50) |
| Lowering, i64 slots, `mem2reg` | done (`internal/compile/lower.go`) |
| Reachability (only reachable methods) | done (`internal/compile/reach.go`) |
| Layout, vtables, itables, lazy clinit | done (`internal/compile/world.go`) |
| Class initialization edge cases | done (W2: per-class runtime state machine with recursive/concurrent init, erroneous state, `ExceptionInInitializerError`/`NoClassDefFoundError`, interface/superinterface rules, reflection init) |
| Exceptions (`setjmp` frames, pc dispatch) | done |
| Runtime primitives | `runtime/jc_runtime.c` |
| Regex, big numbers | `runtime/jc_regex.c`, `runtime/jc_big.c` |
| Static runtime archive, cross targets | done (`libjc.a`, `llc` + `zig cc`) |
| Bundled-JVM escape hatch | done (`jc bundle`) |
| Lambdas / method refs / `String` concat | done (W1: `LambdaMetafactory`, `StringConcatFactory`) |
| Differential corpus gate | done (`TestCorpus` over `testdata/corpus`) |
| Threads, monitors, `wait`/`notify` | done (W2: pthreads + monitor table, thread-aware GC) |
| Virtual threads and structured concurrency | done (W2 + #216: `Thread.ofVirtual`/`ofPlatform` builders, `startVirtualThread`, virtual-thread executors, inheritable thread-locals, Java 21 preview `StructuredTaskScope`, continuation-based carrier multiplexing and `ScopedValue` bindings with structured-subtask inheritance) |
| Shutdown hooks and uncaught handlers | done (W2: `Runtime.add/removeShutdownHook`, hooks on `System.exit` and normal exit, default/per-thread uncaught exception handlers) |
| References and finalization | done (W2: `WeakReference`/`SoftReference`/`PhantomReference`, `ReferenceQueue` on Boehm links, `finalize()` override dispatch, `System.gc`/`runFinalization`) |
| File/stdio I/O, `System.in`, `PrintWriter` | done (W3: `java.io.File`, streams, text/byte I/O, `FileDescriptor`, `Console`) |
| Process API | done (W3: `ProcessBuilder` redirects/env/cwd, `Process` streams/wait/destroy signals, `ProcessHandle` info/parent/children/descendants/onExit, pipelines, `Runtime.exec`) |
| Stream/reader breadth | done (W3: piped streams/readers/writers, pushback, `SequenceInputStream`, `LineNumberReader`, `StreamTokenizer`, filter streams, buffered/string/data complete APIs, `PrintStream`/`PrintWriter`/`Reader`/`Writer` complete surfaces) |
| Object serialization | done (W3 + wire compatibility: `ObjectOutputStream`/`ObjectInputStream`, standard HotSpot wire protocol 0xACED/5, class descriptors and `ObjectStreamClass`/`ObjectStreamField`, explicit and computed default `serialVersionUID`, cycles/shared handles, arrays, enums, classes, collections including serializable subclasses of built-ins, block-data framed custom `writeObject`/`readObject`, `PutField`/`writeFields`, `GetField`/`readFields`, `Externalizable`, `writeReplace`/`readResolve`, `replaceObject`/`resolveObject`, non-serializable superclass constructors, `readUnshared`, `annotateClass`/`resolveClass` and `readObjectNoData`, built-in wire forms for `UUID`, `Properties`/`Hashtable`, `TreeMap`/`TreeSet`, `EnumSet` proxies and `Collections` wrappers, `ObjectInputFilter` per-stream/global/pattern filters; interoperates with HotSpot wire streams) |
| `Formatter` / `String.format` / `printf` | done (W4: complete conversions, indexes, flags/width/precision, `%t` date/time, BigInteger/BigDecimal, `Formattable`, locale-aware formatting, `Formatter` destinations) |
| Collections breadth, `Optional`, text APIs | done (W4: list/map/set/deque views, `Collections` utilities, `TreeMap`/`TreeSet`/`LinkedList`/`ArrayDeque`, `String.split/matches/replaceAll/join`, `StringBuilder` editing, `Arrays.asList/toString/copyOf`, boxed compares) |
| Remaining collections | done (W4: `BitSet`, `EnumMap`/`EnumSet`, `WeakHashMap` with GC-cleared weak keys, `IdentityHashMap` identity keys, `LinkedHashMap` access order + `removeEldestEntry`, `ArrayDeque` edge cases, unmodifiable/synchronized wrappers incl. sorted/navigable views) |
| Regex engine | done (W4: capture groups, backrefs, lookaround, quantifier modes, named groups, embedded flags, split limits, quoting/replacements, Unicode classes) |
| Unicode text APIs | done (W4: full `Character` Unicode properties, numeric/type/directionality/code point/surrogate APIs; `String` Unicode case/locale conversion, caseless comparison/region matching and code point APIs; `java.text.Normalizer` NFC/NFD/NFKC/NFKD with canonical ordering/composition; regex Unicode categories across supplementary code points) |
| Big-number arithmetic | done (W4: `BigInteger` parse/format/radix/bytes, arithmetic, `modPow`/`modInverse`/`gcd`, bit operations; `BigDecimal` `MathContext`/`precision`/`ulp`/`pow`/`sqrt`/`divideAndRemainder` and rounding edge cases) |
| Streams and priority queue | done (W4: lazy `Stream`/`IntStream`/`LongStream`/`DoubleStream`, iterate/generate/takeWhile/dropWhile, summary statistics, full `Collectors`, `Spliterator`/`Spliterators`/`StreamSupport`, true parallel splitting, `PriorityQueue`) |
| Date and number text | done (W4: `java.util.Date`, `TimeZone` with tzdb, complete `SimpleDateFormat`/`DateFormat`, `DecimalFormat`/`NumberFormat` full patterns, `ChoiceFormat`, `MessageFormat`, `ParsePosition`, `FieldPosition`, `AttributedString`/`AttributedCharacterIterator`, Formatter `%t`) |
| Locale, bundles, calendar and collation | done (W4: `Locale`, `Currency`, `ResourceBundle`/`PropertyResourceBundle`/`ListResourceBundle`/`Control`, `GregorianCalendar`, `Collator`/`CollationKey`, `BreakIterator`, `DateFormatSymbols`/`DecimalFormatSymbols`, CLDR/localedata bundle) |
| `java.time` core | done (W4: `LocalDate`, `LocalTime`, `LocalDateTime`, `Instant`, `Duration`, `Month`/`DayOfWeek`, `DateTimeFormatter` patterns + ISO constants) |
| `java.util.logging` | done (W4: `LogManager` configuration properties, logger hierarchy/levels, `LogRecord`, console/stream/file/socket/memory handlers, `SimpleFormatter`/`XMLFormatter`, filters, custom handler/formatter/filter subclasses, `ErrorManager`, `LoggingMXBean`) |
| `java.util.prefs` | done (#135: `Preferences`/`AbstractPreferences` tree, system/user roots, `userNodeForPackage`/`systemNodeForPackage`, XML file backing per node, typed get/put/remove/clear, flush/sync, node and preference change listeners/events, export/import, `PreferencesFactory`, `BackingStoreException`/`InvalidPreferencesFormatException`) |
| `java.beans` and accessibility | done (Introspector/custom `BeanInfo`/property/indexed/event/method descriptors, property/vetoable change support and proxies, `EventHandler`, property editors, `Statement`/`Expression`, `XMLEncoder`/`XMLDecoder`, `javax.accessibility` roles/states/relations/context/hyperlinks and interfaces) |
| AWT peers and event loop (W8 start) | done (portable headless AWT peers plus native OS display peers on X11/XWayland, macOS AppKit and Win32: real windows, native screen/DPI, fontconfig/FreeType/CoreText/DirectWrite fonts, native mouse/key/window event loop into the EDT, software-presented Java2D/Swing frames, `java.awt.Robot` capture/input; EDT `EventQueue` with `invokeLater`/`invokeAndWait`, controls/menus/layouts, raster `Graphics2D`, `BufferedImage`, clipboard, and virtual printing) |
| ImageIO and image codecs (W8) | done (#155: javax.imageio `ImageIO` read/write over native PNG, JPEG, GIF, BMP and WBMP codecs; `ImageReader`/`ImageWriter` streams and parameters, `IIORegistry` reader/writer SPI plugins, image metadata/type specifiers, `BufferedImage` raster/color-model helpers, and `AffineTransformOp`/`RescaleOp`/`LookupOp`/`ColorConvertOp`/`ConvolveOp` image transforms) |
| JavaFX (W8) | done (#86: portable headless JavaFX scene graph/controls/layouts, properties/bindings/listeners, events, geometry/paint/fonts/shapes, `Canvas` 2D, `WritableImage` pixel I/O and scene snapshots, `Application.launch` lifecycle and `Platform` dispatch; runtime-defined builtins with native Glass-compatible display peers on X11/XWayland/AppKit/Win32 and without loading OpenJFX native Glass libraries, verified against real OpenJFX 21 jars) |
| Reflection (first slice) | done (W5: `Class.forName`, declared method/field/constructor lookup, `Method.invoke`, `Constructor.newInstance`, `Field` get/set, `Modifier`, runtime annotations, class-init on active reflection use) |
| Dynamic proxies | done (W5: per-loader/per-interface-list proxy classes, `getProxyClass`/`isProxyClass`/`getInvocationHandler`, default method dispatch through `InvocationHandler.invokeDefault`, Object `equals`/`hashCode`/`toString` handling, duplicate-method ordering and annotation forwarding, proxy class reflection) |
| Resources and `ServiceLoader` | done (W5/W3: classpath resources embedded at compile time, `getResourceAsStream`, `java.util.Properties`, `ServiceLoader` from `META-INF/services`) |
| ClassLoader hierarchy and URL/jar loaders | done (W5: custom `ClassLoader` subclasses with parent delegation and overridable `loadClass`/`findClass`/resource methods, `defineClass` validation and duplicate detection, `URLClassLoader` over directories and jars, `Class.getResource`, cross-loader `getResource*`/`getResources`) |
| Class loading semantics | done (W5: per-loader class identity and loader-scoped statics, parallel-capable loaders, package sealing, signed JAR digest/signer metadata, loader constraints, module layer loading) |
| Class-file writer and dynamic code | done (W5: `internal/classfile` constant-pool/Code/StackMapTable writer; `MethodHandles.Lookup.defineClass`; runtime class-file parser and bytecode interpreter for ASM/ByteBuddy-generated classes, fields, branches, exceptions, reflection/method handles and lambdas) |
| `java.lang.instrument` | done (W5: `Instrumentation`, `ClassFileTransformer`, `ClassDefinition` and exception types; `-javaagent` manifest `Premain-Class` startup with one- or two-argument `premain`, add/remove transformer hooks, dynamic-class `redefineClasses`/`retransformClasses`, loaded-class queries, system bootstrap/system jar search append) |
| JVMTI/JDWP/JDI | done (`-agentpath`/`-agentlib` native JVMTI 1.2 agents with ClassFileLoadHook, class prepare/load, method entry/exit and breakpoint events, redefinition/retransformation; `dt_socket` JDWP server; `com.sun.jdi` client with sockets/launch connectors, event sets/requests, breakpoints, stack frames and values) |
| Concurrency primitives | done (W2 follow-up: `Executors` pools, `ExecutorService`/`Future`/`CountDownLatch`, complete `CompletableFuture`/`CompletionStage` combinators, timeouts, cancellation, delayed/custom executors, atomics, `ReentrantLock`/`ReadWriteLock`, `ThreadLocal`, `TimeUnit`, `ConcurrentHashMap`, `ConcurrentLinkedQueue`) |
| Concurrency utilities | done (W2: `Phaser`, `Exchanger`, `LinkedTransferQueue`, `DelayQueue`, `ConcurrentSkipListMap`/`Set`, `CopyOnWriteArrayList`/`Set`, `ScheduledExecutorService`, `ExecutorCompletionService`) |
| Networking (first slice) | done (W6: `Socket`/`ServerSocket` TCP, socket streams, timeouts, `InetAddress`, `URL`/`HttpURLConnection` HTTP/1.1 client with redirects, proxies, error streams and chunked/fixed streaming uploads) |
| TLS/JSSE and HTTPS | done (W6: `SSLContext`, trust/key manager factories over `KeyStore`, `SSLSocket`/`SSLServerSocket`, `SSLEngine`, `HttpsURLConnection`, mutual TLS and SNI over BearSSL) |
| Full `java.net` surface | done (W6: `URI` parsing/normalization/resolve/relativize, `IDN`, file/jar/jrt URL handlers and `URLConnection` subclasses, `Authenticator` Basic auth, `CookieHandler`/`CookieManager`/`HttpCookie`/`CookieStore`/`CookiePolicy`, `ProxySelector`, IPv4/IPv6 `InetAddress` and sockets, `NetworkInterface`/`InterfaceAddress`) |
| `java.net.http` | done (W6: `HttpClient` sync/async, `HttpRequest`/`HttpResponse`, `HttpHeaders`, `BodyHandlers`/`BodySubscribers`/`BodyPublishers`, redirects, cookies, proxies, timeouts, HTTP/2 over TLS ALPN or cleartext h2c upgrade with HTTP/1.1 fallback (HPACK, framing, flow control), `WebSocket` handshake/text/binary/control frames, fragmented sends and listener callbacks) |
| `java.nio` basics | done (W3/W4: `Path`/`Paths`/`Files` read-write, path normalization/relativize/case rules, `PathMatcher`, symlinks, POSIX/DOS attributes and permissions, `FileTime`, polling `WatchService`, full standard charset catalogue (`UTF-16*`, `ISO-8859-1..16`, `windows-1250..1258`, `US-ASCII`, `GBK`, `Big5`, `Shift_JIS`), `CharsetEncoder`/`CharsetDecoder`/`CharBuffer`, `CharsetProvider` discovery, `ByteBuffer` primitives + byte order, `Base64`) |
| Binary streams | done (W3: `ByteArrayInputStream`/`OutputStream`, `DataInputStream`/`OutputStream` primitives + `writeUTF`, buffered streams) |
| `Random`, `Scanner` | done (W4: JVM-compatible `java.util.Random` LCG and `Math.random`; `java.util.Scanner` over strings/files with delimiters) |
| JCA/JCE crypto | done (#145: `MessageDigest`, `Signature` RSA/ECDSA, `Cipher` AES/RSA, `Mac`, `SecureRandom`, `KeyPairGenerator`/`KeyFactory`, `KeyStore` JKS/PKCS#12, `CertificateFactory`/X.509, `Security`/`Provider` API over vendored BearSSL) |
| Legacy security / JAAS / SASL | done (#153: `SecurityManager`, `AccessController`/`doPrivileged`, `Policy`, permissions/collections, `ProtectionDomain`/`CodeSource`, signed JAR SF/PKCS#7 verification, `Subject`/`LoginContext`/callbacks, SASL PLAIN/CRAM-MD5 clients and CRAM-MD5 server, Kerberos principal/key/ticket and GSS OID/name/context surface) |
| JNDI and RMI | done (native `javax.naming`/`directory`/`spi`/`ldap` contexts, environments, name trees, references/object factories, attributes/search controls and built-in DNS, LDAP (BER) and RMI providers over `runtime/jc_naming.c`; native `java.rmi` `Naming`, `LocateRegistry`/`Registry`, `UnicastRemoteObject`, remote proxies, `MarshalledObject`, DGC leases and RMI class loading over `runtime/jc_rmi.c`, using a jc-native TCP framing protocol rather than HotSpot JRMP) |
| Swing components (W8) | done (`javax.swing` components, models, layouts, menus, borders, scrolling and deterministic offscreen rendering layered on the portable headless and native OS AWT/Java2D peers; `TestSwingComponentsAndScreenshots`) |
| Devirtualization (W10 start) | done: final methods/classes and classes without subclasses bind directly, monomorphic interfaces bind directly (lambda/proxy interfaces stay dynamic) |
| CHA and interface inline caches (W10 follow-up) | done: virtual sites bind directly when every concrete subtype resolves to the same implementation; remaining interface sites use a per-call-site receiver-class inline cache with atomic publish and dynamic fallback |
| Inline checks (W10) | done: null checks on field access and array bounds checks plus typed array loads/stores are emitted inline with cold throw blocks; `arraylength` reads the header directly |
| Escape analysis (W10) | done: local escape analysis with interprocedural parameter summaries and field/return escape tracking; non-escaping `new` sites use stack storage (loop reuse gated by local liveness), and factory methods returning a single fresh allocation get a specialized clone that writes into a caller stack slot when the result does not escape |
| Allocation strategy (W10) | done: per-thread small-object allocation cache backed by Boehm `GC_malloc_many` batches (objects, arrays, strings, builders), retaining per-object weak/finalizer semantics; tuned free-space divisor, full-collection frequency, minimum allocation interval and initial heap |
| LTO and PGO (W10) | done: runtime C compiled to LLVM bitcode and merged with generated Java IR for `opt`/`llc`; `-lto`; `-pgo generate` instruments the merged module and bakes a default `.profraw` path; `-pgo <profile>` applies `.profdata`/`.profraw` profiles with `pgo-instr-use` before optimization |
| Bounds-check elimination (W10 follow-up) | done: must-analysis tracks non-negative locals and `idx < array.length` facts through branches and length aliases; provably redundant lower/upper checks are dropped from array loads and stores and facts are killed on stores, increments and exceptional edges |
| Tiered runtime optimization and hot-method recompilation (W10) | done: dynamic bytecode methods execute in tier 0 with call/backedge profiling and recompile once hot into a decoded instruction form with cached class/field resolution and atomic inline-cache guards; virtual/interface call sites specialize on the profiled receiver class and fall back on misses, optional stats/profile persistence via `JC_TIERED`, `JC_TIER_THRESHOLD`, `JC_TIER_STATS`, `JC_TIER_PROFILE`/`JC_TIER_PROFILE_OUT` guide cross-run specialization |
| Performance target and perf CI (W10) | done: ten-workload benchmark corpus (`benchmarks/Corpus.java`) with published tables in `docs/benchmarks.md` (1.22x geometric mean vs HotSpot, all within 1.56x), inline safepoint poll fast path, default `opt` IR optimization, and `cmd/jcbench` + `.github/workflows/perf.yml` checksum, target and baseline regression gates |
| Large heaps and reference representation (W10) | done: heap limits up to and beyond 4 GiB via `JC_MAX_HEAP`/`JC_INITIAL_HEAP` with K/M/G/T suffixes, compressed 32-bit reference handle strategy (`JC_REF_STRATEGY=auto`/`compressed`, with explicit uncompressed fallback), Runtime heap/GC/processor methods, management heap limits and catchable `OutOfMemoryError` on allocation failure or configured heap exhaustion |
| Sync utilities | done: `Semaphore`, `CyclicBarrier` (with barrier action), `Lock.newCondition` await/signal |
| Blocking queues | done: `ArrayBlockingQueue`, `LinkedBlockingQueue` (put/take/offer/poll with timeouts, bounded and unbounded) |
| Blocking deque | done: `LinkedBlockingDeque` (`putFirst`/`putLast`/`takeFirst`/`takeLast`, offer/poll/peek both ends, bounded or unbounded) |
| Priority/Synchronous queues | done: `PriorityBlockingQueue` (natural order and Comparator) and `SynchronousQueue` handshakes |
| UDP | done: `DatagramSocket`/`DatagramPacket` send, receive, sliced payloads, SO_TIMEOUT, packet accessors |
| Socket options, IPv6, multicast, Unix sockets | done: full `Socket`/`ServerSocket`/`DatagramSocket` options + `StandardSocketOptions`/`SocketOption`, `Inet4Address`/`Inet6Address` IPv6 TCP/UDP, `MulticastSocket`/`NetworkInterface`, JDK 16 Unix `SocketChannel`/`ServerSocketChannel` + `UnixDomainSocketAddress` |
| HTTP request bodies | done: `setRequestMethod`/`setRequestProperty`/`setDoOutput`/`getOutputStream` for POST/PUT with Content-Length |
| HTTP redirects, proxies, chunked uploads | done: follow 3xx `Location` (POST->GET for 301/302/303, preserve for 307), `setInstanceFollowRedirects`, `http.proxyHost`/`http.proxyPort`/`http.nonProxyHosts` + `Proxy`/`Proxy.NO_PROXY`, `setChunkedStreamingMode` and `setFixedLengthStreamingMode`; complete `URLConnection`/`HttpURLConnection` header, error-stream, timeout and streaming surface |
| Comparator chains | done: `Comparator.comparing`/`comparingInt`/`thenComparing`/`thenComparingInt`/`reversed`, `thenComparing(Comparator)`, downstream key-comparator overloads and `nullsFirst`/`nullsLast` via a generated comparator class, plus `Arrays.sort(T[], Comparator)` |
| CHM compute family | done: `computeIfAbsent`/`computeIfPresent`/`compute`/`merge`/`replace`/conditional `remove` on `ConcurrentHashMap` |
| ForkJoinPool and CHM bulk | done: `ForkJoinPool`/`commonPool`/`ForkJoinTask`/`RecursiveTask`/`RecursiveAction` with parallel worker threads and queued-work helping; CHM `forEach*`/`search*`/`reduce*`/`reduceTo*` bulk operations |
| Exceptional futures | done: `exceptionally`/`handle`/`whenComplete`/`completeExceptionally`; failures propagate through chains and `join` throws `CompletionException` |
| Handler pc fix | done: intrinsics now record the call-site pc, so exceptions raised inside runtime helpers are caught by the right handler range |
| Target matrix (W9) | 16 triples: macOS arm64/x86_64, Linux gnu/musl x86_64/aarch64, Windows gnu x86_64/aarch64, FreeBSD x86_64, riscv64 and powerpc64le Linux (RISC-V needs `-target-abi=lp64d`), Android x86_64/aarch64 and iOS arm64/simulators; CI builds `TestCorpus` on the 11 desktop triples, runs host/musl targets and publishes cross artifacts; `-static`, per-target `-sysroot`/env sysroots, deterministic archives/Apple signatures and Android/iOS restriction guards are implemented |
| Platform syscalls (W9) | done: portable `jc_sys` layer for dynamic loading (`dlopen`/`LoadLibrary`), signals, timers, file-backed `mmap`, and byte-range file locks on POSIX and Win32; `java.util.Timer`/`TimerTask`, `sun.misc.Signal`/`SignalHandler`, `FileChannel.map`/`MappedByteBuffer` and `FileChannel.lock`/`FileLock`; Windows runtime objects use SEH `.pdata`/`.xdata` unwind metadata and native `.tls` |
| Platform ABI (W9) | portable C ABI classifier for all 11 targets plus call trampolines for SysV/Win x64, AAPCS64/Apple ARM64 and RISC-V LP64D (float/double and small/mixed/HFA struct returns, memory sret, by-value and stack aggregates, varargs promotion and register duplication, 16-byte stack alignment); `uwtable`/SEH on generated functions and runtime unwind tables; platform TLS macro with initial-exec on ELF; SIGUSR2-style stop-the-world safepoints with method/backedge polls and SIGPIPE handling |
| Windows platform specifics (W9) | done: UTF-8/UTF-16 conversion and wide `_wfopen` path handling, normalized Java `File` paths with drive/UNC roots, Windows `line.separator`/`file.separator`/`path.separator` and CRLF `println`, UTF-16 command-line argument recovery and console UTF-8/ANSI/VT setup (`WriteConsoleW` fallback), safe DLL search (`LoadLibraryExW`/`AddDllDirectory`/`JC_LIBRARY_PATH`), full-width Winsock `SOCKET` handles with duplicate handles, checked thread-safe `WSAStartup`, callback-backed socket streams and timeout/error mapping, and JNI `__stdcall`/dllexport + MSVC x86 decorated symbol fallback with Windows x64/ARM64 ABI trampolines |
| Fuzzing and deterministic builds (W11) | done: class-file parser fuzz target (`make fuzz`), seeded random Java programs diffed against HotSpot (`make diff-fuzz`), and byte-identical repeated builds of IR and binaries |
| Crash diagnostics, symbolization and diagnostic flags (W11) | done: uncaught exceptions print full stack traces with causes/suppressed; fatal signals write HotSpot-style crash reports with crashing Java frames, symbolized native backtraces and `-XX:ErrorFile`; Boehm GC event logging via `-XX:+PrintGC`/`PrintGCDetails`/`-Xlog:gc[:file=]`; `-Xmx`/`-Xms`/`-XX:MaxHeapSize`/`InitialHeapSize`/`UseCompressedOops`, `HeapDumpOnOutOfMemoryError`/`HeapDumpPath`, `OnOutOfMemoryError`, `CrashOnOutOfMemoryError`; options exposed through `RuntimeMXBean.getInputArguments`, `VM.flags` and `HotSpotDiagnosticMXBean` |
| Conformance harness (W11) | done: curated public differential suite (`testdata/conformance/public-suite.tsv`, `make conformance`) with report output, plus license-gated JCK adapter (`scripts/run-jck.sh`) for exported standalone JCK tests; interim native report published at `docs/conformance-report.md` (public PASS on x86_64 Linux; official JCK blocked/not run pending a licensed kit) |
| Stack traces | done: `Throwable.getStackTrace()` returns `StackTraceElement[]` with class, method, file and line (captured at construction/`fillInStackTrace`); `printStackTrace` prints the same frames, causes and suppressed exceptions |
| NIO files | done: `Files.lines`/`list`/`walk`, `newInputStream`/`newOutputStream`, `File.toPath`, `Path.relativize`, `Stream.reduce` |
| Suppressed exceptions | done: real `Throwable.addSuppressed`/`getSuppressed`, `getCause`/`initCause`, and try-with-resources close order |
| Reflection types | done: `getParameterTypes`/`getParameterCount`/`getReturnType`/`getType`, primitive `Class` objects (`int.class`, `Integer.TYPE`), `isPrimitive`, `getComponentType`, `java.lang.reflect.Array` |
| Hashed maps | done: map lookups use an open-addressing hash index while iteration stays insertion-ordered; `HashSet`/`LinkedHashSet` added |
| TreeMap views | done: `subMap`/`headMap`/`tailMap` (inclusive flags) and `descendingMap` are live views: writes, removals, clears and nested views update the backing map with JDK range checks |
| RandomAccessFile / FileChannel | done: RAF read/write/seek/length/setLength/readFully plus `FileChannel.open`, ByteBuffer read/write (positional too), size/position/truncate/force, map/locks |
| HTTP server stack | done (W6): `com.sun.net.httpserver` `HttpServer`/`HttpsServer` (TLS via `HttpsConfigurator`/`HttpsParameters` and executor dispatch), contexts, filters, `HttpExchange` streaming, case-insensitive `Headers`, `BasicAuthenticator`, `HttpPrincipal`, plus Netty-style NIO echo and servlet-style samples |
| NIO selectors and nonblocking channels | done (W6): `Selector`/`SelectionKey` select/selectNow/select(timeout)/wakeup/cancel/attachments and selected-key sets; nonblocking `ServerSocketChannel`/`SocketChannel` accept/connect/finishConnect/read/write readiness with `validOps`/`keyFor`/registration checks |
| walkFileTree | done: `Files.walkFileTree` with `SimpleFileVisitor`/`FileVisitor`, `BasicFileAttributes`, `SKIP_SUBTREE`/`SKIP_SIBLINGS`/`TERMINATE`; builtin classes can declare interfaces for subclass itab dispatch |
| Parallel streams | done: `parallelStream`/`parallel`/`sequential`/`isParallel` (evaluation stays eager), `OptionalInt` terminals, extra `IntStream` ops |
| Period | done: `Period.of/ofYears/ofMonths/ofWeeks/ofDays/between` (month-end clamping), `normalized`, plus/minus/negated/multipliedBy, `isZero`/`isNegative`, `toString`, `LocalDate.plus/minus(Period)` |
| YearMonth / MonthDay | done: construction (int and `Month` overloads), length/leap, plus/minus, `atDay`/`atYear`, comparisons, `toString` |
| ZoneId / ZonedDateTime | done: fixed-offset and named IANA `ZoneId`/`ZoneOffset` backed by tzdb, `ZoneId.of`/`systemDefault`, `ZonedDateTime` from date/time, `LocalDateTime`, `Instant`; offset resolution with DST gaps/overlaps (including earlier/later overlap offsets), conversions, `toInstant`/`toEpochSecond`, `withZoneSameInstant`, plus methods |
| String helpers (Java 11) | done: `strip`/`stripLeading`/`stripTrailing`, `isBlank`, `repeat`, `lines`, `chars`/`codePoints` streams; corpus harness honours a `// release: N` header |
| StringBuilder tail | done: `insert(int,int/long)`, `append(CharSequence)`/`append(char[],off,len)`, `indexOf`/`lastIndexOf`, `capacity`/`ensureCapacity`, `codePointAt`, `trimToSize` |
| Zip checksums | done: `java.util.zip.CRC32` and `Adler32` (reset, byte/array/range updates, getValue) |
| Deflate stream support | done: `Deflater` (stored/fixed/dynamic Huffman with levels, strategies and preset dictionaries), `Inflater` (full inflate including dictionaries/raw mode), `InflaterInputStream`, `GZIPInputStream`, `GZIPOutputStream`, `CheckedInputStream`/`CheckedOutputStream` |
| Zip archives | done: `ZipEntry`, `ZipOutputStream` (deflated/stored entries, zip64 counts/offsets), `ZipInputStream` (stored/deflated/zip64 real archives, encrypted entries rejected), `ZipFile`/`JarFile` random access (`entries`, `getEntry`, `getInputStream`, `size`), `JarInputStream`/`JarOutputStream`/`Manifest`/`Attributes` |
| Map default methods | done: `putIfAbsent`/`compute*`/`merge`/`replace`/conditional `remove`/`forEach`/`replaceAll` on `Map`/`HashMap`/`LinkedHashMap`/`IdentityHashMap`, `ConcurrentHashMap.search`; fixed `TreeMap.getOrDefault`/`clear` |
| Files.find / walk depth | done: `Files.find(start,maxDepth,BiPredicate)` (includes the start path, attributes predicates) and `Files.walk(start,maxDepth)`; `BasicFileAttributes.isRegularFile` |
| Records' generated members | done (W4: `ObjectMethods` lowered to `toString`/`equals`/`hashCode`) |
| Sealed types and pattern matching | done (W1: `PermittedSubclasses`, `Class.isSealed`/`getPermittedSubclasses`, `instanceof` patterns, switch patterns via `SwitchBootstraps.typeSwitch`/`enumSwitch` with guards, `null`, enum/boxed labels and record deconstruction) |
| Default/static interface methods | done (W1: default and static interface methods, `invokespecial` class/interface super calls, maximally-specific default resolution, interface/class bridges, default-method interface initialization) |
| JNI bridge (W7) | done: `System.load`/`loadLibrary`, host C ABI native trampolines with short/long symbol resolution, `JNI_OnLoad`/`RegisterNatives`/`UnregisterNatives`, `JNIEnv` table including `DefineClass`, reflection bridges and direct buffers, native-to-Java upcalls, pending exceptions, local/global/weak refs, critical sections, monitors and invocation API entry points (`TestJNI`, `TestJNIAdvanced`, `TestJNIDefineClass`, `TestJNIInvocationAPI`) |
| JNA and JDBC SQLite (W7) | done: `com.sun.jna` `NativeLibrary`/`Function`, `Native.load` proxies, `Pointer`/`Memory`, `ByReference`/`NativeLong` and ABI-bridge calls (`TestJNA`); JNI-backed JDBC helper driver runs real SQLite queries through `DriverManager`/prepared statements (`TestJDBCSQLite`), and the external `sqlite-jdbc` jar extracts/loads its bundled native library and runs prepared queries with temp cleanup (`TestJDBCSQLiteJar`) |
| SWT and OpenGL (W7) | done: headless-safe `org.eclipse.swt` widget/event/layout surface and `GLCanvas`, plus LWJGL-style `GL11`/`GL15`/`GL20`/`GL30` fixed-function, shader, buffer and VAO state (`TestSWTAndOpenGL`); native display runs probe/load real SWT/LWJGL shared libraries, open real SWT/GLX windows and route LWJGL calls to platform libGL (`TestNativeSWTAndLWJGLToolkits`) |
| Dynamic programs tier (T2) | done: `Class.forName`, `ServiceLoader`, runtime annotations, proxies, class-file writer/`defineClass` bytecode generation, custom/URL/jar class loaders and plugin loading; gate `make tier2` (`TestT2DynamicPrograms` plus dynamic-code, proxy, reflection, class-loader and T2 corpus suites) |
| GUI and servers tier (T4) | done: portable headless AWT/Swing peers plus native X11/AppKit/Win32 display peers and font backends, JavaFX scene graph/controls/properties with native Glass-compatible peers verified against OpenJFX 21 jars, Java2D/ImageIO/clipboard/print, and `com.sun.net.httpserver` HTTP/HTTPS with Netty-style NIO and Tomcat-style servlet samples; gate `make tier4` (`TestAWTPeersAndEventLoop`, `TestSwingComponentsAndScreenshots`, `TestJavaFXSceneGraphControlsAndProperties`, `TestJava2DRenderingAndFonts`, `TestImageIOAndImageCodecs`, `TestClipboardDragAndDrop`, `TestPrintAndSoundDifferential`, `TestPrintRuntime`, `TestHttpServerTimerGCThreads` and `HttpServerApi`/`HttpsServerApi`/`NettyEcho`/`ServletStyle` corpus suites), with opt-in `TestNativeGUI*` on a real display |

## Definition of done

Literal "all Java applications" is only meaningful with a reference corpus.
Proposed tiers, each a release gate:

- **T0 — language**: every Java SE language feature compiles (lambdas, method
  references, default/static interface methods, records, sealed types, pattern
  matching, text blocks, try-with-resources, annotations).
- **T1 — closed-world programs**: no reflection/JNI/class loading, uses the
  standard library. Verified by a curated corpus (DaCapo, Renaissance, CLI
  tools, JSON/parsers, games).
- **T2 — dynamic programs** (gate met for the documented dynamic subset):
  `Class.forName`, `ServiceLoader`, runtime annotations, proxies, bytecode
  generation, plugins. `make tier2` runs the release gate:
  `TestT2DynamicPrograms` plus the dynamic-code, proxy, reflection,
  class-loader and T2 corpus suites. `ServiceLoader` providers and resources
  must be part of the compiled closure; generated bytecode executes in the
  interpreter with tiered hot-method recompilation.
- **T3 — native ecosystem** (gate met for the documented native subset): JNI
  libraries, JDBC drivers, SWT, OpenGL. `make tier3` runs the release gate:
  `TestJNI*`, `TestJNA`, `TestJDBC*` (pure-Java, JNI, helper SQLite and
  external `sqlite-jdbc` drivers) and `TestSWTAndOpenGL`. Native SWT/LWJGL
  shared-library probing, native windows and real GLX/libGL forwarding are
  exercised by the opt-in `TestNativeSWTAndLWJGLToolkits` on a display.
- **T4 — GUI and servers** (gate met for the documented portable subset):
  Swing/AWT/JavaFX apps, servlet/Netty/Tomcat-style stacks. `make tier4`
  runs the release gate: `TestAWTPeersAndEventLoop`,
  `TestSwingComponentsAndScreenshots`,
  `TestJavaFXSceneGraphControlsAndProperties` (against real OpenJFX 21 jars),
  `TestJava2DRenderingAndFonts`, `TestImageIOAndImageCodecs`,
  `TestClipboardDragAndDrop`, `TestPrintAndSoundDifferential`,
  `TestPrintRuntime`, `TestHttpServerTimerGCThreads` and the `HttpServerApi`,
  `HttpsServerApi`, `NettyEcho` and `ServletStyle` corpus suites, plus
  `TestNettyJarEcho` (real Netty 4.1.108 echo server) and
  `TestTomcatServletJar` (real Tomcat Servlet API app). The GUI
  runtime keeps portable headless fallback models and adds native display
  peers (X11/XWayland, AppKit, Win32) with a Glass-compatible JavaFX peer and
  platform fonts; the server tests cover `com.sun.net.httpserver` HTTP/HTTPS,
  Netty-style NIO echo, real Netty core transport echo and Tomcat Servlet API
  dispatch rather than the full embedded Tomcat container.
- **T5 — conformance**: passes the official JCK plus a differential test suite
  against HotSpot on the same inputs.

T0–T1 is a compiler project. T2–T5 is a JVM-and-platform project.

## Workstreams

Effort is rough engineer-months for one experienced compiler/runtime engineer.

### W1. Language and frontend completeness (8–12)

- `invokedynamic`: `LambdaMetafactory`, `StringConcatFactory`, `ConstantBootstraps`; requires a class-file writer and call-site linkage.
- Default/static interface methods; `invokespecial` rules for super calls.
- Records, sealed types, pattern matching, text blocks, switch expressions.
- Annotations (retention, repeatable) stored in metadata.
- Generic bridges/signatures; remaining `MethodHandles` lookup features (`defineClass`, hidden classes).
- Complete verifier: `StackMapTable`, type merging, unreachable code.
- Class-file versions 45–69, preview flags.

Exit: compile and run lambdas, streams (once W4 lands), records, sealed classes; `String` concatenation without `--release 8`.

### W2. Threads, memory model, GC (12–20)

- `Thread`, `Runnable`, `ThreadLocal`, `Thread.sleep/join/interrupt`, stacks.
- Monitors: real `monitorenter/exit` on object headers; `wait/notify/notifyAll`.
- `volatile`, `final` field semantics, atomics.
- GC: Boehm is thread-aware but needs registration per thread; weak/soft/phantom references, finalization, `ReferenceQueue`.
- Suppressed exceptions and `try-with-resources` close order.
- `java.util.concurrent` foundation: `Executor`, `Future`, locks, concurrent collections.

Exit: producer/consumer benchmark with N threads; JMM litmus tests; thread-aware GC stress.

### W3. I/O, NIO, files, resources (10–16)

- `java.io`: File, streams, readers/writers, buffered/data/object streams, `PrintWriter`, serialization.
- `java.nio`: buffers, channels, selectors, memory mapping, file system provider, paths.
- Charsets (all standard JDK charsets, `CharsetEncoder`/`CharsetDecoder`, `CharsetProvider`), `java.util.zip`, jars/resources, `ClassLoader.getResource*`.
- `System.in/out/err` as real streams; console.

Exit: `cat`, `grep`, zip/unzip, a copy of a real CLI tool; file-handle and encoding tests.

### W4. Standard library breadth (12–18)

- `java.util`: TreeMap/TreeSet, LinkedList, ArrayDeque, PriorityQueue, full collection views, iterators, spliterators, streams, `Optional`, comparators.
- `java.time`, `java.text`, `String.format/printf`, `Formatter`, locale/collation.
- `java.math` full arithmetic (currently parse/compare only).
- `java.security` basics, `java.util.logging`, `java.util.prefs`.

Exit: run the standard-library-heavy samples of the corpus (parsers, templating, reports).

### W5. Reflection, class loading, dynamic code (16–24)

- `Class.forName`, `ClassLoader` hierarchy, URL/jar loaders, resources, `ServiceLoader`.
- `Method`/`Field`/`Constructor` access, annotations, `Proxy`, `InvocationHandler`.
- `VarHandles` full semantics; `MethodHandles` hidden classes and `unreflect*`.
- Class-file writer and runtime interpreter for ASM/ByteBuddy-generated code are done; extend the dynamic bytecode subset as needed for remaining libraries.
- `java.lang.instrument`.

Exit: Spring-style dependency injection sample, JUnit 5 runner, dynamic proxy demo.

### W6. Networking, TLS, servers (10–14)

- `java.net` sockets, DNS, HTTP client/server; `java.nio` selectors.
- TLS/JSSE on top of a TLS library (OpenSSL/BoringSSL/mbedTLS) or a portable implementation.
- Thread pools + blocking I/O integration.

Exit: Netty echo server and a Tomcat-style servlet sample under load tests.

### W7. JNI and native libraries (14–20)

- libffi-based JNI bridge; `System.loadLibrary`, symbol resolution.
- Upcalls (native → Java), reference/lock management, `JNIEnv` table.
- JNA and JDBC drivers (SQLite), SWT, OpenGL.

Exit: a JDBC query against SQLite; an SWT "hello" window; a JNA call.

### W8. GUI: AWT/Swing/JavaFX (20–30)

- AWT peers per platform, event loop integration, fonts, images, clipboard, printing.
- Swing on top of AWT.
- JavaFX (OpenJFX) native glass ports, or embed the existing native stack.

Exit: Swing/JavaFX demos on macOS and Linux; screenshot-diff tests.

### W9. Platform ABI and target matrix (10–16)

- Windows x64/arm64 (SEH unwinding, TLS, DLLs, console), Linux glibc/musl,
  macOS, Android, iOS restrictions.
- Static linking option; sysroots per target; reproducible cross builds.
- Signals, timers, mmap, file locking, dynamic loading (`dlopen`) per platform.

Exit: CI matrix builds and runs the corpus on every target; cross artifacts.

### W10. Performance (10–20, ongoing)

- Inline caches and devirtualization; escape analysis; bounds-check elimination.
- Allocation strategy, TLAB-like bump allocator, GC tuning.
- LTO between generated IR and the runtime; PGO.
- Target: within 1.5–2x HotSpot on the benchmark corpus; no pathological regressions.

Exit: published benchmark tables, perf CI with regression gates.

### W11. Production hardening (8–12)

- Deterministic builds, symbolization, stack traces with line numbers, crash dumps.
- Diagnostics (`-XX`-style flags, GC logs, heap dumps), monitoring hooks.
- Fuzzing (bytecode, class files), differential testing against HotSpot.
- Conformance: JCK (license required) and a public compatibility suite.
- Security: sandbox assumptions, signed jars, provider configuration.

Exit: release checklist, reproducible artifacts, conformance report.

## Dependency order

```
W1 ─┬─> W2 ─> W6
    ├─> W3 ─> W4 ─> W5
    └─> W8 (needs W2, W7)
W7 needs W2, W5
W10 after W2/W3/W4
W9 in parallel from W2 onward
W11 after T1, iterate through T2..T4
```

## Milestone ladder (measurable)

| # | Milestone | Proof |
| --- | --- | --- |
| M0 | current subset | JBox2D, org.json, GeographicLib, examples |
| M1 | Java 8 language complete | lambdas, streams demo, `String` concat, default methods |
| M2 | threads + monitors | producer/consumer, JMM litmus, thread-aware GC stress |
| M3 | file/stdio I/O | run a real CLI tool (zip, grep) |
| M4 | collections + text/time | parser/templating corpus |
| M5 | reflection + class loading | JUnit 5, Spring-style DI, proxies |
| M6 | networking + TLS | Netty echo, servlet sample |
| M7 | JNI | SQLite JDBC query, SWT window |
| M8 | GUI | Swing/AWT/JavaFX demos |
| M9 | conformance + perf | JCK subset, 1.5–2x JIT, CI matrix |

Each milestone adds a test to `internal/e2e`, a proof to `docs/proofs.md`, and
a row to `docs/compatibility.md`.

## Risks and decisions

| Risk | Impact | Mitigation |
| --- | --- | --- |
| JNI + native ecosystem | full native SWT/LWJGL toolkits and external JDBC jars remain outside the subset | portable C ABI trampoline; headless-safe SWT/OpenGL models plus native toolkit probing/windows/GLX; JNI-backed SQLite driver; `jc bundle` fallback |
| AWT/Swing peers | T4 enormous | portable headless fallback plus native X11/AppKit/Win32 display peers, platform font backends, Robot capture/input and a Glass-compatible JavaFX peer |
| Dynamic code generation | T2 hard | class-file writer + `Lookup.defineClass`; interpreter fallback |
| JCK license | conformance gate | negotiate access; build differential suite meanwhile |
| GC + threads | correctness | precise/thread-aware GC early; stress tests |
| Platform ABI | cross matrix | per-target CI, zig sysroots, SEH support |
| Libraries using proprietary APIs | endless tail | compatibility tiers, corpus-driven, `jc bundle` fallback |

Architecture decision needed before W5: keep the static translator only, or add
an AST/bytecode interpreter for features that cannot be statically resolved.
The plan assumes the hybrid: native code for reachable methods, interpreter for
`defineClass`, reflection-invoked bodies and JNI callbacks. Without that
hybrid, "all Java applications" is not achievable by construction.

## Effort summary

| Workstream | Engineer-months |
| --- | --- |
| W1 language/frontend | 8–12 |
| W2 threads/GC | 12–20 |
| W3 I/O | 10–16 |
| W4 stdlib | 12–18 |
| W5 reflection/class loading | 16–24 |
| W6 networking/TLS | 10–14 |
| W7 JNI | 14–20 |
| W8 GUI | 20–30 |
| W9 platform ABI | 10–16 |
| W10 performance | 10–20 |
| W11 hardening | 8–12 |
| **Total** | **130–202 engineer-months** |

That is the honest scale: a small team for 3–5 years, without counting the JDK
class library itself (OpenJDK is millions of lines) or JCK certification.
`jc bundle` ships a JVM for applications that need to run now; the milestones
above are for replacing that JVM with native code, one tier at a time.

T2 is gated by `make tier2`, T3 by `make tier3` and T4 by `make tier4`;
their tests and output are recorded in
[docs/proofs.md](proofs.md#t2-dynamic-programs-tier),
[docs/proofs.md](proofs.md#t3-native-ecosystem-tier) and
[docs/proofs.md](proofs.md#t4-gui-and-servers-tier).

## Immediate next steps

Done (M1–M3 of the ladder):

1. W1 `invokedynamic` for `LambdaMetafactory` and `StringConcatFactory`
   (lambdas, method references, constructor references, boxing bridges,
   `String` concatenation at every release level).
2. W2 threads, monitors, `wait`/`notify`, synchronized methods and
   thread-aware collector registration.
3. W3 `java.io.File`, file/byte/character streams, `System.in`,
   `PrintWriter`, `InputStreamReader`.
4. Differential harness: `TestCorpus` compiles every program in
   `testdata/corpus`, runs it on the JVM and natively, and requires identical
   stdout and exit codes.

Next, in dependency order:

1. W1 remainder: generic signature/bridge and verifier edge cases.
2. W2 remainder: continuation-based virtual threads and `ScopedValue`,
   plus remaining concurrent collections/`StampedLock`.
3. W4 remainder: named IANA `java.time` zones/DST, `Year` and full
   locale-sensitive formatting.
4. W5 remainder: complete `VarHandle`/`MethodHandles` adapters and
   reflection metadata.
5. W6 remainder: SOCKS proxies, HTTPS proxy tunnelling/authentication,
   `DatagramChannel` and native OS watch APIs.
6. W8 remainder: full native SWT/LWJGL widget implementations and OpenJFX's
   own native Glass libraries (native X11/AppKit/Win32 display peers and
   display-server SWT/LWJGL toolkit integration already landed).

## Full JVM replacement scope (gaps to compile any JVM application)

The done slices cover T0 and most T1 closed-world programs. Full replacement of
the JVM additionally requires every item below (tracked as cards on the JC
board; todo/backlog columns):

- **Frontend and language**: class-file versions 45-69 + preview flags;
  legacy jsr/ret subroutines, StackMapTable/type merging, unreachable code and
  wide instructions are done; generic signatures and bridges;
  repeatable/type-use annotations; records, sealed types, pattern matching,
  switch expressions, text blocks, hidden classes, ConstantDynamic; JPMS
  module-info, module path/layers, module ServiceLoader.
- **Dynamic code**: Custom ClassLoader hierarchies, URL/jar loaders,
  defineClass/defineHiddenClass, class-file writer and runtime class tables;
  full VarHandle semantics; reflection type mirrors and complete metadata
  (getRecordComponents, getPermittedSubclasses, AnnotatedType, Parameter names,
  setAccessible); Proxy completeness; sun.misc.Unsafe and
  jdk.internal.misc.Unsafe; java.lang.instrument/Attach; JVMTI/JDWP/JDI;
  interpreter/JIT fallback for arbitrary runtime bytecode.
- **VM semantics**: complete Thread API and interrupt semantics, daemon
  threads, thread groups/context loader, shutdown hooks, uncaught handlers;
  construction-time stack traces and real
  suppressed exceptions; JMM/volatile/final semantics; Cleaner, class
  unloading, per-loader metadata lifetime; large heaps and GC observability.
- **Core library**: full collections (BitSet, EnumMap/EnumSet, WeakHashMap,
  atomics/adders, StampedLock, remaining concurrent collections),
  full streams incl. primitive streams and true parallelism, full
  CompletableFuture; full
  java.math/Formatter; Locale/ResourceBundle/CLDR/tzdb/collation; complete
  java.text; all charsets + CharsetProvider; remaining java.io classes and
  full serialization protocol; deflate compression + GZIP/Jar streams +
  zip64/encryption; custom filesystem providers; native OS watch APIs.
- **Networking and security**: remaining URL/URI/URLConnection edge cases,
  `DatagramChannel`, SOCKS proxies and HTTPS proxy tunnelling/authentication;
  NIO selectors, memory mapping, nonblocking socket channels, `java.net.http`
  (`HttpClient`/`WebSocket`, HTTP/2 over TLS ALPN and h2c), TLS/JSSE + HTTPS,
  and the documented JCA/JCE, JAAS/SASL and SecurityManager/AccessController/
  Policy subsets are implemented.
- **JNI and native**: runtime-defined bytecode (`DefineClass` beyond the
  compiled image)/unloading and full
  native library extraction; JNA and Foreign Function & Memory API are
  implemented (FFM upcall stubs use host x86_64 SysV trampolines), per-platform
  C ABI/unwind/varargs/SEH, Windows/macOS/Linux/FreeBSD/Android/iOS specifics,
  signals/timers/mmap/locks/dlopen.
- **Platform libraries**: remaining java.sql/javax.sql/JDBC driver ecosystem
  and full RMI/JMX remote interoperability (native RMI uses a jc-native framing
  protocol rather than HotSpot JRMP), full javac parity, JFR/JShell/tooling,
  full native SWT/LWJGL widget implementations and OpenJFX's own native Glass
  libraries; the documented JMX/management, XML, java.compiler,
  Java2D/fonts/ImageIO, portable headless and native OS display
  AWT/Swing/JavaFX peers, java.beans/accessibility, print, sound and
  clipboard/drag-drop subsets are implemented.
- **Hardening and performance**: dynamic JIT/interpreter fallback, tiered
  optimization, escape analysis, TLAB, LTO/PGO, inline caches/bounds-check
  elimination, perf CI against HotSpot; deterministic builds, symbolization,
  crash dumps, thread/heap dumps, differential fuzzing, JCK + public
  compatibility suite, full module parity tracker ([module-parity.md](module-parity.md)).
