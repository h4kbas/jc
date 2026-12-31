# Compatibility

`jc` is an experimental Java-to-native compiler. It implements the JVM
semantics needed by the applications below, not the entire JVM. "Anything
compiled for the JVM" is not supported; see [Not supported](#not-supported).
Per-module JDK coverage and the CI checklist live in
[module-parity.md](module-parity.md).

## Verified artifacts

| Artifact | Size | Bytecode | Check | Notes |
| --- | --- | --- | --- | --- |
| `examples/hello` | 1 class | Java 8 | exact stdout | |
| `examples/tour` | 6 classes | Java 8 | exact stdout | inheritance, interfaces, arrays, try/catch/finally/rethrow |
| `examples/features` | 6 classes | Java 8 | exact stdout | fields, statics, equals/hashCode, casts, NPE/AIOOBE/CCE |
| `examples/numeric` | 1 class | Java 8 | exact stdout | long/double/float, compound array assignment, multi-dim arrays |
| `net.sf.geographiclib:GeographicLib-Java:2.0` | 37 KB, 28 classes | Java 7 | 1e-12 relative | geodesic math; libm vs StrictMath differs in last digit |
| `org.jbox2d:jbox2d-library:2.2.1.1` | 286 KB, 167 classes | Java 6 | exact stdout | 13-body 600-step simulation matches the JVM byte for byte |
| `org.json:json:20231013` | 75 KB, 47 classes | Java 8 | semantic | parse, typed access, mutation, serialization; map order differs |
| `org.apache.commons:commons-collections4:4.4` | 752 KB | Java 8 | exact stdout | list union/intersection/subtract, counted `HashBag` |
| `commons-codec:commons-codec:1.16.0` | 361 KB | Java 8 | exact stdout | Base64, hex and MD5/SHA-256 digests |
| `org.apache.commons:commons-lang3:3.12.0` | 574 KB, 345 classes | Java 8 | exact stdout | `StringUtils` capitalize/join/split/isBlank (regex-backed), `ArrayUtils.add`, `NumberUtils.toInt`, `DateUtils.addDays` |
| `com.fasterxml.jackson.core:jackson-core:2.17.1` | 569 KB, 218 classes | Java 8 | exact stdout | streaming `JsonParser` tokens and `JsonGenerator` object output (no databind) |
| `commons-cli:commons-cli:1.6.0` | 59 KB | Java 8 | exact stdout | option parsing, required options, arguments and help rendering |
| `org.apache.commons:commons-math3:3.6.1` | 2.2 MB | Java 8 | exact stdout | descriptive statistics, percentiles, `Fraction` arithmetic and `FastMath` |
| `org.mindrot:jbcrypt:0.4` | 18 KB | Java 8 | exact stdout | `BCrypt.hashpw`/`gensalt`/`checkpw` |
| `org.slf4j:slf4j-simple:2.0.13` + `slf4j-api:2.0.13` | 84 KB | Java 8 | exact stdout | `LoggerFactory` binding to `SimpleLoggerFactory`, parameterized logging and level checks |
| `com.googlecode.json-simple:json-simple:1.1.1` | 24 KB | Java 8 | exact stdout | `JSONParser` object/array parsing, `JSONObject`/`JSONArray` access and serialization |
| `com.google.code.gson:gson:2.10.1` | 283 KB | Java 8 | exact stdout | `JsonParser` access, arrays, `JsonObject` building (no serialization) |
| `net.java.dev.jna:jna:5.14.0` | 1.9 MB | Java 8 | exact stdout | `Native.load("c")` interface mapping to `abs`, `atoi`, `getpagesize` |
| `testdata/corpus/Core.java` | 1 class | Java 8 | exact stdout | generics, collections, exceptions, inner classes |
| `testdata/corpus/IoBasics.java` | 1 class | Java 8 | exact stdout | `File`, text/byte streams, `PrintWriter`, `System.in`, `String.format` |
| `testdata/corpus/ThreadsBasics.java` | 3 classes | Java 8 | exact stdout | threads, monitors, `wait`/`notify`, synchronized methods |
| `testdata/corpus/ThreadSemantics.java` | 15 classes | Java 8 | exact stdout | daemon/priority, ids, groups, context loader, interrupt waking sleep/wait/join, uncaught handlers |
| `testdata/corpus/VirtualThreads.java` | 3 classes | Java 21 | exact stdout | `Thread.ofVirtual`/`ofPlatform` builders and factories, `startVirtualThread`, `isVirtual`, thread-local/inheritable/childValue semantics, virtual-thread-per-task executors |
| `testdata/corpus/StructuredConcurrency.java` | 3 classes | Java 21 preview | exact stdout | `StructuredTaskScope` preview API, `ShutdownOnFailure`/`ShutdownOnSuccess`, subtask state/get/exception/task, `joinUntil`, custom scopes/factories, nesting |
| `testdata/corpus/ScopedValues.java` | 5 classes | Java 21 preview | exact stdout | `ScopedValue` binding/isBound/get/orElse/orElseThrow, `where`/`callWhere`/`getWhere`/`runWhere`, carrier chaining/reuse, exception-safe close/restore, structured-subtask inheritance |
| `testdata/corpus/JmmLitmus.java` | 7 classes | Java 8 | exact stdout | volatile/final JMM litmus tests: message passing, store buffering, volatile long, final-field freeze |
| `testdata/corpus/ShutdownHooks.java` | 1 class | Java 8 | exact stdout | `Runtime.add/removeShutdownHook`, duplicate/null rejection, default uncaught handler get/set, normal-exit hooks |
| `testdata/corpus/ExitOrdering.java` | 1 class | Java 8 | exact stdout | `System.exit` status code, hooks before termination, no return |
| `testdata/corpus/UncaughtHandler.java` | 1 class | Java 8 | exact stdout | default uncaught exception handler on worker and main threads, hooks after uncaught main |
| `testdata/corpus/HookFailure.java` | 1 class | Java 8 | exact stdout | throwing shutdown hook does not stop remaining hooks or change exit status |
| `testdata/corpus/LambdaBasics.java` | 8 classes | Java 8 | exact stdout | lambdas, capturing lambdas, static/bound/unbound/constructor method references, boxing bridges |
| `testdata/corpus/InterfaceMethods.java` | 18 classes | Java 8 | exact stdout | default/static interface methods, `Interface.super`/class `super` calls, inherited and overridden defaults, interface/class bridges, default-method initialization |
| `testdata/corpus/ClassInit.java` | 25 classes | Java 8 | exact stdout | recursive/concurrent class init, `ExceptionInInitializerError` wrapping, erroneous state/`NoClassDefFoundError`, interface init rules, superinterface ordering |
| `testdata/corpus/CollectionsText.java` | 5 classes | Java 8 | exact stdout | collection utilities and views, `TreeMap`/`TreeSet`/`LinkedList`/`ArrayDeque`, `Optional`, text/regex APIs, formatted output, parser/templating pass |
| `testdata/corpus/RegexFull.java` | 1 class | Java 8 | exact stdout | `java.util.regex` groups/backrefs/lookaround, quantifier modes, named groups, embedded flags, split limits, quoting/replacements, Unicode classes |
| `testdata/corpus/BigNumbers.java` | 1 class | Java 8 | exact stdout | `BigInteger`/`BigDecimal` arithmetic, rounding modes, overflow detection |
| `testdata/corpus/MathEdgeCases.java` | 1 class | Java 17 | exact stdout | `BigInteger` radix/byte/bit/modular operations, `BigDecimal` `MathContext`/`precision`/`ulp`/`pow`/`sqrt`/`divideAndRemainder` |
| `testdata/corpus/StreamsBasics.java` | 9 classes | Java 8 | exact stdout | `Stream`/`IntStream`, `Collectors`, `PriorityQueue`, interface-typed collection dispatch |
| `testdata/corpus/DateText.java` | 1 class | Java 8 | exact stdout | `Date`, `SimpleDateFormat` (format/parse, UTC/local), `DecimalFormat`, `NumberFormat`, Formatter `%t` |
| `testdata/corpus/JavaTime.java` | 1 class | Java 8 | exact stdout | `LocalDate`/`LocalTime`/`LocalDateTime`/`Instant`/`Duration`, `Month`/`DayOfWeek`, `DateTimeFormatter` |
| `testdata/corpus/LoggingFull.java` | 9 classes | Java 17 | exact stdout | `java.util.logging`: `LogManager` properties, logger hierarchy, levels, custom handlers/formatters/filters, console/file/socket/memory handlers, `SimpleFormatter`/`XMLFormatter`, `LoggingMXBean` |
| `testdata/corpus/PrefsBasics.java` | 2 classes | Java 8 | exact stdout | `java.util.prefs`: user/system roots, nodes, typed preferences, listeners/events, flush/sync, export/import |
| `testdata/corpus/BeansAccessibility.java` | 14 classes | Java 8 | exact stdout | `java.beans` Introspector/FeatureDescriptor/PropertyDescriptor/IndexedPropertyDescriptor/BeanDescriptor/EventSetDescriptor/BeanInfo, `PropertyChangeSupport`/`VetoableChangeSupport` and listener proxies, `EventHandler`, `PropertyEditorSupport`/`PropertyEditorManager`, `Statement`/`Expression`, `XMLEncoder`/`XMLDecoder`, `javax.accessibility` roles/states/relations/context/hyperlink |
| `testdata/corpus/JavaCompilerTools.java` | 12 classes | Java 17 | exact stdout | `javax.tools` compiler/file manager/file objects/diagnostics, `SourceVersion`, `Processor`/`AbstractProcessor` metadata, host-javac compilation and annotation processing, `javac Main.compile` |
| `testdata/corpus/ReflectionBasics.java` | 2 classes | Java 8 | exact stdout | `Class.forName`, method/field/constructor lookup and invocation, field get/set, `Modifier`, static init |
| `testdata/corpus/Resources.java` | 1 class + `app.properties` | Java 8 | exact stdout | `getResourceAsStream`, `Properties.load`, escapes/continuations, `stringPropertyNames` |
| `testdata/corpus/Services.java` | 3 classes + service file | Java 8 | exact stdout | `ServiceLoader` discovery and instantiation from `META-INF/services` |
| `testdata/corpus/ConcurrentBasics.java` | 6 classes | Java 8 | exact stdout | `Executors` pools, `Callable`/`Future`, `execute`, `CountDownLatch` |
| `testdata/corpus/NetworkBasics.java` | 5 classes | Java 8 | exact stdout | TCP `ServerSocket`/`Socket`, accept thread, line I/O over socket streams |
| `testdata/corpus/ConcurrentBreadth.java` | 10 classes | Java 8 | exact stdout | atomics, `ReentrantLock`, `ThreadLocal`, `TimeUnit`, `ConcurrentHashMap`, timed future/latch |
| `testdata/corpus/HttpBasics.java` | 6 classes | Java 8 | exact stdout | `URL`, `HttpURLConnection` (status, headers, body, chunkless GET), `URL.openStream`, `InetAddress` |
| `testdata/corpus/NioBasics.java` | 1 class | Java 8 | exact stdout | `Paths`/`Files` read-write-lines, UTF-8/Latin-1 charsets, `ByteBuffer` primitives/byte order, `Base64` |
| `testdata/corpus/ConcurrentFutures.java` | 7 classes | Java 8 | exact stdout | `CompletableFuture` chains, `ReentrantReadWriteLock`, `ConcurrentLinkedQueue` |
| `testdata/corpus/CompletableFutureStages.java` | 1 class | Java 9 | exact stdout | `CompletableFuture` `allOf`/`anyOf`/either/both combinators, timeouts, delayed/custom executors, cancellation, `CompletionStage`, `completeAsync`/`getNow`/`copy` |
| `testdata/corpus/SyncBasics.java` | 10 classes | Java 8 | exact stdout | `Semaphore`, `CyclicBarrier` with barrier action, `Condition` await/signal |
| `testdata/corpus/BlockingQueues.java` | 5 classes | Java 8 | exact stdout | `ArrayBlockingQueue`/`LinkedBlockingQueue` producers and consumers, offer/poll/peek/contains/remove/clear |
| `testdata/corpus/DequeBasics.java` | 4 classes | Java 8 | exact stdout | `LinkedBlockingDeque` both ends, bounded capacity, producer/consumer |
| `testdata/corpus/PriorityQueues.java` | 8 classes | Java 8 | exact stdout | `PriorityBlockingQueue` natural/Comparator order, remove/clear, `SynchronousQueue` put/take/offer/poll |
| `testdata/corpus/UdpBasics.java` | 2 classes | Java 8 | exact stdout | `DatagramSocket`/`DatagramPacket` loopback send/receive, sliced payload, accessors |
| `testdata/corpus/SocketOptionsIpv6.java` | 1 class | Java 16 | exact stdout | socket options/getOption/supportedOptions, IPv4/IPv6 addresses, IPv6 TCP/UDP loopback, `NetworkInterface` |
| `testdata/corpus/MulticastBasics.java` | 1 class | Java 8 | exact stdout | `MulticastSocket` TTL/interface/loopback/join/leave, loopback multicast send/receive |
| `testdata/corpus/UnixDomainSockets.java` | 1 class | Java 16 | exact stdout | `StandardProtocolFamily.UNIX`, `UnixDomainSocketAddress`, Unix `ServerSocketChannel`/`SocketChannel` ByteBuffer I/O |
| `testdata/corpus/NioSelectors.java` | 1 class | Java 8 | exact stdout | `Selector`/`SelectionKey`, nonblocking `ServerSocketChannel`/`SocketChannel` connect/accept/read/write, `FileChannel.open` and `MappedByteBuffer` |
| `testdata/corpus/HttpPost.java` | 3 classes | Java 8 | exact stdout | `HttpURLConnection` POST/PUT with request bodies, custom headers, response body against a loopback server |
| `testdata/corpus/HttpRedirects.java` | 4 classes | Java 8 | exact stdout | 301/302/307 redirects, instance follow flag, 404 error stream, URL resolution/equality, complete URLConnection/HttpURLConnection surface |
| `testdata/corpus/HttpChunked.java` | 2 classes | Java 8 | exact stdout | chunked/fixed-length streaming uploads, chunked response decoding, HEAD responses |
| `testdata/corpus/HttpProxy.java` | 4 classes | Java 8 | exact stdout | `http.proxyHost`/`http.proxyPort`/`http.nonProxyHosts`, `Proxy`/`Proxy.Type`/`Proxy.NO_PROXY`, `InetSocketAddress`, `System.setProperty`/`clearProperty` |
| `testdata/corpus/HttpClientBasics.java` | 4 classes | Java 11 | exact stdout | `java.net.http.HttpClient` sync/async, request/response, headers, body handlers/publishers, redirects, cookies, proxy selector and versions |
| `testdata/corpus/WebSocketBasics.java` | 4 classes | Java 11 | exact stdout | `java.net.http.WebSocket` handshake, subprotocols, listener callbacks, text echo, fragmented sends and close |
| `testdata/corpus/HttpClientHttp2.java` | 4 classes | Java 11 | exact stdout | `java.net.http.HttpClient` cleartext h2c upgrade, HTTP/2 framing, HPACK response decoding and version reporting |
| `testdata/corpus/ComparatorChain.java` | 10 classes | Java 8 | exact stdout | `Comparator.comparing`/`comparingInt`/`thenComparing`/`reversed` with sort, `PriorityQueue`, `TreeMap`, `Arrays.sort` |
| `testdata/corpus/ComparatorTail.java` | 2 classes | Java 8 | exact stdout | `thenComparing(Comparator)`, downstream key-comparator forms, `nullsFirst`/`nullsLast`, chained reversed/nulled comparators |
| `testdata/corpus/StackTraces.java` | 2 classes | Java 8 | exact stdout | `getStackTrace` frames (class/method/file/line), repeated calls, recursion depth |
| `testdata/corpus/SuppressedExceptions.java` | 5 classes | Java 8 | exact stdout | construction/fillInStackTrace capture, overrides, cause, suppressed exceptions, try-with-resources close order |
| `testdata/corpus/ExceptionConformance.java` | 9 classes | Java 8 | exact stdout | StackOverflowError recovery, OutOfMemoryError VM limit, helpful NPE texts, implicit exception messages, multi-catch, finally semantics |
| `testdata/corpus/NioFiles.java` | 9 classes | Java 8 | exact stdout | `Files.lines/list/walk`, `newInputStream`/`newOutputStream`, `File.toPath`, `Path.relativize`, `Stream.reduce`, try-with-resources |
| `testdata/corpus/ReflectionTypes.java` | 5 classes | Java 8 | exact stdout | method/constructor/field types, primitive classes, `Array.newInstance/get/set`, `getComponentType` |
| `testdata/corpus/UnsafeBasics.java` | 5 classes | Java 21 | exact stdout | `sun.misc.Unsafe` memory/array/field access, CAS, allocateInstance, static fields, class init, park/unpark, fences |
| `testdata/corpus/Nestmates.java` | 15 classes | Java 17 | exact stdout | nestmate private access and reflection access checks, `getNestHost`/`getNestMembers`/`isNestmateOf`, inner/enclosing metadata, synthetic/bridge/abstract/default flags, public constructor filtering, array modifiers |
| `testdata/corpus/MapScale.java` | 2 classes | Java 8 | exact stdout | 5000-entry `HashMap` inserts/lookups/removals, `HashSet` de-duplication, `ConcurrentHashMap`, `Properties`, insertion order |
| `testdata/corpus/TreeRanges.java` | 2 classes | Java 8 | exact stdout | `TreeMap.subMap`/`headMap`/`tailMap` with inclusive flags, `descendingMap`, natural and `String` keys |
| `testdata/corpus/TreeViewMutation.java` | 2 classes | Java 8 | exact stdout | live `TreeMap` view writes, range checks, removals, clears, nested and descending views |
| `testdata/corpus/RandomAccessFileChannel.java` | 2 classes | Java 8 | exact stdout | `RandomAccessFile` read/write/seek/length/readFully, `FileChannel` ByteBuffer read/write, positional IO, truncate |
| `testdata/corpus/WalkFileTree.java` | 4 classes | Java 8 | exact stdout | `Files.walkFileTree` with SimpleFileVisitor callbacks, attributes, SKIP_SIBLINGS/TERMINATE, delete tree |
| `testdata/corpus/ParallelStreams.java` | 9 classes | Java 8 | exact stdout | `parallelStream`/`parallel`/`sequential`/`isParallel`, map/filter/sorted/collect, `IntStream` sum/max |
| `testdata/corpus/StreamSurface.java` | 4 classes | Java 17 | exact stdout | lazy `Stream`/`IntStream`/`LongStream`/`DoubleStream`, iterate/generate/takeWhile/dropWhile, limit/skip edges, summary statistics, full `Collectors`, `Spliterator`/`Spliterators`/`StreamSupport`, true parallel splitting |
| `testdata/corpus/PeriodMath.java` | 2 classes | Java 8 | exact stdout | `Period` arithmetic + `between` clamping, `LocalDate.plus/minus(Period)` |
| `testdata/corpus/YearMonthMonthDay.java` | 2 classes | Java 8 | exact stdout | `YearMonth`/`MonthDay` construction, lengths, leap years, arithmetic, `atDay`/`atYear`, comparisons |
| `testdata/corpus/ZonedDateTimeBasics.java` | 2 classes | Java 8 | exact stdout | `ZoneId`/`ZoneOffset` fixed offsets, `ZonedDateTime` construction/conversions, `withZoneSameInstant`, plus methods |
| `testdata/corpus/ZonedDateTimeZones.java` | 2 classes | Java 8 | exact stdout | named IANA zones, tzdb/DST offsets, local-time gaps/overlaps, zone conversions and DST-aware arithmetic |
| `testdata/corpus/StringApis.java` | 4 classes | Java 11 | exact stdout | `strip*`, `isBlank`, `repeat`, `lines`, `chars`/`codePoints` streams |
| `testdata/corpus/UnicodeApis.java` | 1 class | Java 21 | exact stdout | `Character` Unicode properties/code point APIs, `String` Unicode/locale case and code point APIs, `java.text.Normalizer` NFC/NFD/NFKC/NFKD, regex Unicode categories and supplementary code points |
| `testdata/corpus/StringBuilderEdits.java` | 2 classes | Java 8 | exact stdout | `StringBuilder` insert(int/long/char/String), append variants, indexOf, delete/replace/substring, capacity |
| `testdata/corpus/StringBuilderSnapshot.java` | 1 class | Java 8 | exact stdout | `StringBuilder`/`StringBuffer.toString()` immutable snapshots after `setLength`/`delete`/append |
| `testdata/corpus/ZipChecksums.java` | 2 classes | Java 8 | exact stdout | `CRC32`/`Adler32` byte and array updates, ranges, reset |
| `testdata/corpus/ZipStreams.java` | 2 classes | Java 8 | exact stdout | `Deflater`/`Inflater` round trip, zlib fixture decode, `InflaterInputStream`, `GZIPInputStream` |
| `testdata/corpus/ZipArchives.java` | 4 classes | Java 8 | exact stdout | `ZipInputStream` over a JDK-written archive (stored/deflated/dir), `ZipOutputStream` write + read back |
| `testdata/corpus/ZipFileBasics.java` | 3 classes | Java 8 | exact stdout | `ZipFile` random access: `entries()` enumeration, `getEntry`, `getInputStream` (deflated + stored), `size` |
| `testdata/corpus/ZipAdvanced.java` | 3 classes | Java 8 | exact stdout | Deflater levels/strategies/dictionaries, GZIPOutputStream, Checked streams, deflated/stored ZipOutputStream, Jar streams/manifests, encrypted ZIP rejection |
| `testdata/corpus/Zip64Streams.java` | 2 classes | Java 8 | exact stdout | ZIP64 archive with >65535 entries written and read back |
| `testdata/corpus/ZipRegression.java` | 1 class | Java 8 | exact stdout | Deflater/Inflater streaming and SYNC_FLUSH, DeflaterOutputStream constructors, GZIP sync flush/write-after-finish, live Manifest entries, Attributes.Name hash, ZipEntry time |
| `testdata/corpus/MapCompute.java` | 2 classes | Java 8 | exact stdout | `Map` compute family, `putIfAbsent`/`merge`/`replace`/conditional remove, `forEach`/`replaceAll`, CHM `search`, `TreeMap.getOrDefault` |
| `testdata/corpus/RemainingCollections.java` | 4 classes | Java 8 | exact stdout | `BitSet`, `EnumMap`/`EnumSet`, `WeakHashMap` basic operations (GC-cleared keys in host e2e), identity keys, `LinkedHashMap` access-order/LRU, `ArrayDeque` edge cases, unmodifiable/synchronized wrappers |
| `testdata/corpus/FilesFind.java` | 3 classes | Java 8 | exact stdout | `Files.find` with attribute predicates and depth limits, `Files.walk(start,depth)`, `isRegularFile` |
| `testdata/corpus/FilesystemSemantics.java` | 1 class | Java 8 | exact stdout | path normalize/relativize/absolute, case sensitivity, `PathMatcher`, POSIX permissions/attributes, `FileTime`, symlinks with `NOFOLLOW_LINKS`, copy/move options, attribute views, `WatchService` create/delete events |
| `testdata/corpus/FileSystemProviderZipFs.java` | 2 classes | Java 17 | exact stdout | `FileSystemProvider` installed/default/file providers, default provider operations, `jdk.zipfs` `jar:` filesystems (create/open/close/update), ZipFS paths, `Files` operations and attributes, `Files.find`/`walkFileTree`, `SeekableByteChannel`, glob syntax and errors |
| `testdata/corpus/ChmCompute.java` | 9 classes | Java 8 | exact stdout | `ConcurrentHashMap` compute/computeIfAbsent/computeIfPresent/merge/replace/remove(k,v) |
| `testdata/corpus/ForkJoinBulk.java` | 5 classes | Java 8 | exact stdout | `ForkJoinPool.commonPool`/custom pool, `RecursiveTask`/`RecursiveAction`, `ForkJoinTask.fork`/join/submit/invoke/invokeAll, CHM forEach/search/reduce/reduceTo* bulk operations |
| `testdata/corpus/ExceptionalFutures.java` | 9 classes | Java 8 | exact stdout | failed `CompletableFuture` stages: exceptionally/handle/whenComplete, completeExceptionally, join |
| `testdata/corpus/ParseErrors.java` | 2 classes | Java 8 | exact stdout | `Integer`/`Long` parse failures, radix checks and overflow messages |
| `testdata/corpus/DataStreams.java` | 1 class | Java 8 | exact stdout | byte-array + data streams (primitives, `writeUTF`), file data stream round-trip |
| `testdata/corpus/IoStreams.java` | 5 classes | Java 8 | exact stdout | filter/pushback/sequence/piped streams, `LineNumberReader`, `StreamTokenizer`, `FileDescriptor`, complete `PrintStream`/`PrintWriter`/`Reader`/`Writer` APIs |
| `testdata/corpus/RandomBasics.java` | 1 class | Java 8 | exact stdout | seeded `Random` sequences (bit-identical to HotSpot), bounded ints, buckets |
| `testdata/corpus/ScannerBasics.java` | 1 class | Java 8 | exact stdout | `Scanner` over strings/files, custom delimiter, typed tokens |
| `testdata/corpus/ProxyBasics.java` | 5 classes | Java 8 | exact stdout | `Proxy.newProxyInstance`, `InvocationHandler`, argument boxing, `isProxyClass`, `getInvocationHandler` |
| `testdata/corpus/ProxyCompleteness.java` | 9 classes | Java 17 | exact stdout | duplicate interface method precedence and annotation forwarding, `InvocationHandler.invokeDefault`, `equals`/`hashCode`/`toString` forwarding, `getProxyClass` caching/order, proxy class metadata and reflection |
| `testdata/corpus/SecurityCrypto.java` | 1 class + fixture cert/keystores | Java 8 | exact stdout | JCA digests, MAC, AES/RSA/EC ciphers and signatures, JKS/PKCS#12 keystores, X.509 certificates and providers |
| `testdata/corpus/SecurityRuntime.java` | 10 classes | Java 8 | exact stdout | permissions/collections, ProtectionDomain/CodeSource, Policy/AccessController/doPrivileged, Subject/callbacks, LoginContext, SASL, Kerberos and GSS surface |
| `testdata/corpus/SecurityData.java` | 1 class | Java 8 | exact stdout | bundled `java.security` properties, `Security.getProperty`/`setProperty`, default `cacerts` `TrustManagerFactory` trust anchors |
| `testdata/corpus/AnnotationBasics.java` | 6 classes | Java 8 | exact stdout | `@Retention(RUNTIME)` annotations on class/method/field, defaults, `annotationType()` |
| `testdata/corpus/AnnotationAdvanced.java` | 14 classes | Java 8 | exact stdout | repeatable containers, retention metadata, arrays/nested values, `TYPE_USE`, `AnnotatedType`/generic type reflection |
| `testdata/corpus/SealedPatterns.java` | 7 classes | Java 17 | exact stdout | sealed interfaces/classes, `PermittedSubclasses`, `Class.isSealed`/`getPermittedSubclasses`, `instanceof` patterns |
| `testdata/corpus/ReflectionRecords.java` | 12 classes | Java 17 | exact stdout | records (`isRecord`, `getRecordComponents`, accessors/generic types), record-component annotations/annotated types, parameter names/flags/toString, `TypeVariable` declaration and annotated bounds, `AccessibleObject.setAccessible` array overload |
| `testdata/corpus/SwitchPatterns.java` | 9 classes | Java 21 | exact stdout | switch patterns with guards, `null`, records/deconstruction, enum and boxed switch, `SwitchBootstraps` |
| `internal/e2e/TestModernRelease` | 3 classes | Java 17 | exact stdout | text blocks, switch expressions, records (generated `toString`/`equals`/`hashCode`) |
| `internal/e2e/TestConstantBootstraps` | 3 classes | Java 21 | exact stdout | `ConstantBootstraps` dynamic constants (`getStaticFinal`, `enumConstant`, `primitiveClass`, `nullConstant`, `explicitCast`, `invoke`) |
| `internal/e2e/TestBytecodeConformance` | generated classes | Java 1.1–11 | exact stdout / rejection | legacy `jsr`/`ret`, wide locals, reserved opcodes, unusual constant-pool entries, old class versions, malformed bytecode and constant pools; valid cases diffed against HotSpot and invalid cases rejected by both |
| `internal/e2e/TestPublicConformance` | `testdata/conformance/public-suite.tsv` (51 cases) | Java 8–21 | exact stdout / exit | curated T5 differential suite against HotSpot plus bytecode/fuzz/rejection suites and license-gated JCK adapter; `make conformance` |

Run all of it:

```sh
scripts/fetch-test-jars.sh
make build
go test ./... -count=1
```

## Benchmarks

The W10 target corpus and perf CI gates are documented in
[benchmarks.md](benchmarks.md): ten deterministic workloads reach a **1.22x**
geometric mean versus HotSpot (all within 1.56x) with matching checksums.

`scripts/bench.sh` remains a separate JBox2D stress benchmark (800 bodies, 900
steps, Apple M2, single run):

| Runtime | Wall time | Result |
| --- | --- | --- |
| HotSpot 27 | 2.7 s | checksum 4617.079106178251 |
| jc native (`-O 3`) | 13.3 s | checksum 4617.079106178251 |

The gap is allocation and runtime-call overhead and there is no JIT.
Closed-world devirtualization (final methods/classes, classes without
subclasses, monomorphic interfaces), class-hierarchy specialization for
inherited implementations and per-call-site interface inline caches trim a few
percent, and inlining the null/bounds checks with typed array loads and stores
(instead of calling the runtime helpers) plus eliminating provably redundant
bounds checks trims further overhead on the same benchmark. Local escape
analysis moves non-escaping allocations (including loop locals and factory
results whose call result does not escape) to stack storage; the JBox2D hot
object graph escapes into the World/Contact structures and stays on the GC heap.

## Supported JDK surface

Language: bytecode verification (StackMapTable frames, type merging, locals and
operand-stack limits, exception-handler frames, unreachable-code checks, with
legacy type inference and `jsr`/`ret` subroutines for class files up to version
50, wide instructions and reserved-opcode rejection), classes, interfaces,
inheritance, fields, statics, constructors,
arrays (all primitive types and reference arrays, multi-dimensional), varargs,
boxing/unboxing, `switch` (tables/lookups), string switches, enums, enhanced
`for` over arrays, try/catch/finally, multi-catch, rethrow, `assert`,
lambdas, method and constructor references (`invokedynamic` through
`LambdaMetafactory`), default and static interface methods (including
`Interface.super` calls and maximally-specific default resolution),
generic/interface bridge methods, `String` concatenation through `StringConcatFactory`
(`--release 9` and newer), text blocks, switch expressions, records including the
compiler-generated `toString`/`equals`/`hashCode` (`ObjectMethods`
bootstrap), sealed classes/interfaces (`PermittedSubclasses` metadata and
`Class.isSealed`/`getPermittedSubclasses`), `instanceof` type patterns,
switch patterns (`SwitchBootstraps.typeSwitch`/`enumSwitch` including guards,
`null`, enum and boxed-constant labels, and record deconstruction), and
dynamic constants through `ConstantBootstraps` (`nullConstant`,
`primitiveClass`, `enumConstant`, `getStaticFinal`, `explicitCast`, `invoke`).
Class files with major versions 45–69 are accepted,
including preview class files using minor version `0xFFFF` (`jc build
-enable-preview` passes `--enable-preview` to `javac`). Extra javac options for
`.java` inputs can be forwarded with repeatable `-javac-arg <arg>`;
`-parameters` is shorthand for `-javac-arg -parameters`.

Runtime classes:

- `java.lang.Object`, `String`, `StringBuilder`/`StringBuffer`, `Enum`, `Class`
- boxed primitives (`Integer`, `Long`, `Short`, `Byte`, `Float`, `Double`,
  `Boolean`, `Character`) including `valueOf`, `xxxValue`, `toString`,
  `equals`, `hashCode`, `compare`
- `java.lang.Math` and `StrictMath` (trig, log/exp, pow, hypot, rounding,
  `ulp`, `toRadians`, `IEEEremainder`)
- `java.lang.System` (`out`, `err`, `in`, `arraycopy`, `getProperty`,
  `getenv`, `currentTimeMillis`, `nanoTime`, `exit`, `gc`); `exit` runs
  registered shutdown hooks before terminating
- `java.lang.Runtime`: `getRuntime`, `exec` (String/String[] with optional
  envp and working directory), `addShutdownHook`/`removeShutdownHook`
  (duplicate, null and shutdown-in-progress checks), `halt`,
  `freeMemory`/`totalMemory`/`maxMemory`, `gc`, `runFinalization` and
  `availableProcessors`; hooks also run on
  normal main return, `System.exit`, and SIGINT/SIGTERM/SIGHUP termination
  (exit status 128+signal), and a throwing hook does not stop the remaining
  hooks. `File.createTempFile`/`deleteOnExit` and `Files.createTempFile` work
  with exit-time cleanup.
- `java.lang.ProcessBuilder`/`Process`/`ProcessHandle`: command/env/cwd,
  `Redirect` PIPE/INHERIT/from/to/appendTo/DISCARD and `INHERIT`/`PIPE`
  streams, `redirectErrorStream`, `start`/`startPipeline`, stdin/stdout/stderr
  `InputStream`/`OutputStream` and readers/writers, `waitFor` (incl. timed),
  `exitValue`, `destroy`/`destroyForcibly`, `isAlive`, `pid`, `onExit`,
  `ProcessHandle` `current`/`of`/`allProcesses`/`info` (`command`,
  `commandLine`, `arguments`, `startInstant`, `totalCpuDuration`, `user`),
  `parent`/`children`/`descendants`, `destroy`/`destroyForcibly` and signals
  (SIGTERM/SIGKILL, exit status 128+signal)
- `java.lang.Thread`: `start`, `run`, `join` (incl. timed and nanos),
  `sleep` (incl. nanos), `yield`, `currentThread`, `getName`/`setName`/
  `toString`, `isAlive`, `interrupt`, `isInterrupted`/`interrupted`,
  `getId`/`threadId`, priorities, daemon flags, `getThreadGroup`,
  `get/setContextClassLoader`, `get/setUncaughtExceptionHandler`,
  `get/setDefaultUncaughtExceptionHandler`, `holdsLock`; `interrupt` wakes
  `sleep`/`join`, `Object.wait`, and blocking socket/stream reads and
  `ServerSocket.accept`, clearing the status and throwing
  `InterruptedException`; daemon threads do not keep the process alive;
  worker uncaught exceptions invoke the handler or print and terminate only
  that thread; `synchronized` blocks, synchronized methods,
  `Object.wait/notify/notifyAll` with real kernel-thread monitors.
  Project Loom surface: `Thread.ofVirtual`/`ofPlatform` builders (`name`,
  `name(prefix,start)`, `inheritInheritableThreadLocals`,
  `uncaughtExceptionHandler`, `unstarted`, `start`, `factory`, platform
  `daemon`/`group`/`priority`/`stackSize`), `Thread.startVirtualThread`,
  `Thread.isVirtual`, virtual threads in the `VirtualThreads` thread group
  (daemon, empty default name, `setDaemon(false)` rejection), and
  `InheritableThreadLocal` inheritance including overridden `childValue`.
  Virtual threads preserve per-thread locals and object identity while
  multiplexed onto a bounded carrier-thread pool with continuation stacks on
  POSIX targets (pthread fallback elsewhere); `java.lang.ScopedValue`
  supports `newInstance`, `get`, `isBound`, `orElse`, `orElseThrow`,
  `where`, `callWhere`/`getWhere`/`runWhere`, chained `Carrier` bindings,
  structured-subtask inheritance and exception-safe binding restoration
- `java.util.concurrent.ThreadFactory` and `InheritableThreadLocal`
- `java.lang.ThreadGroup`: constructors, `getName`, `getParent`,
  `activeCount`, `enumerate`, `isDaemon`/`setDaemon`, `destroy`,
  `parentOf`, `get/setMaxPriority`, `interrupt`, `uncaughtException`
- `java.lang.ref`: `WeakReference`, `SoftReference` and `PhantomReference`
  (`get`, `clear`, `isEnqueued`, `enqueue`; phantom `get` is always null),
  `ReferenceQueue` (`poll`, blocking `remove`, timed `remove`), and
  `Cleaner`/`Cleaner.Cleanable` (`create`, `register`, `clean`); referents are
  tracked with Boehm disappearing links (long links for phantoms and cleaners)
  and enqueued when cleared. Soft references are retained while strongly
  reachable and cleared only when softly reachable under heap pressure. `Cleaner.create`
  honors a supplied `ThreadFactory`. `Object.finalize()`
  overrides run once on unreachable objects during collection and may
  resurrect the object (`System.gc`/`System.runFinalization`);
  `super.finalize()` is a no-op. Cleaner actions run once on the daemon cleaner
  thread or inline through `System.gc`/`runFinalization`/`Cleanable.clean`.
- `java.lang.String.format` and the `PrintStream`/`PrintWriter` `print`/
  `println`/`printf`/`format` family, backed by the complete
  `java.util.Formatter` engine: general (`b/B h/H s/S c/C n %`), integral
  (`d/i o x/X` with per-type negative two's complement and BigInteger),
  floating (`f/e/E/g/G/a/A` with HALF_UP rounding, BigDecimal, NaN/Infinity and
  hex floats), `%t`/`%T` date/time suffixes over `Date`/`Calendar`/long and
  `java.time` values, explicit/relative argument indexes, flags, width and
  precision, `Formatter` constructors/destinations/`out`/`locale`/`flush`/
  `close`/`ioException`, `Formattable`/`FormattableFlags`, locale-aware
  digits/decimal/grouping/date names, and the `IllegalFormatException` family
- Binary streams: `ByteArrayOutputStream` (write/toByteArray/size/reset/
  toString/writeTo), `ByteArrayInputStream`, `DataOutputStream`/
  `DataInputStream` (all primitives, `writeUTF`/`readUTF`, `readFully`,
  `skipBytes`), `BufferedInputStream`/`BufferedOutputStream`
- `java.io`: `File` (metadata, `mkdir(s)`, `delete`, `createNewFile`,
  `list`/`listFiles`, absolute/canonical paths), `FileInputStream`/
  `FileOutputStream` (including `FileDescriptor` and `getFD`), `FileReader`/
  `FileWriter`, `BufferedReader`/`BufferedWriter` (incl. `lines`/`newLine`),
  `PrintWriter`, `Reader`/`StringReader`/`InputStreamReader`/
  `OutputStreamWriter`, `Writer`/`StringWriter` (`getBuffer`), complete
  `PrintStream`/`PrintWriter` overloads (`char[]`, `write`, `append`,
  `printf`/`format` with `Locale`, `checkError`), filter streams
  (`FilterInputStream`/`FilterOutputStream`/`FilterReader`/`FilterWriter`),
  `PushbackInputStream`/`PushbackReader`, `SequenceInputStream`,
  `LineNumberReader`, `StreamTokenizer`, `PipedInputStream`/
  `PipedOutputStream`/`PipedReader`/`PipedWriter`, `FileDescriptor`,
  `Console`/`System.console()`, `IOException`/`FileNotFoundException`/
  `EOFException`/`SyncFailedException`, `ObjectOutputStream`/
  `ObjectInputStream` (standard Java serialization wire protocol 0xACED/5:
  class descriptors with serialVersionUID, handles/cycles, strings/arrays/
  enums/classes, block-data framed custom `writeObject`/`readObject`,
  `Externalizable`, `writeReplace`/`readResolve`, replace/resolve hooks,
  `PutField`/`writeFields` and `GetField`/`readFields`, `readUnshared`,
  `annotateClass`/`resolveClass` descriptor hooks and `readObjectNoData`;
  built-in wire forms for `UUID`, `Properties`, `TreeMap`/`TreeSet`,
  `EnumSet` serialization proxy and `Collections` unmodifiable/singleton/
  empty/copies wrappers; interoperates with HotSpot in both directions),
  `java.io.ObjectInputFilter` (`setObjectInputFilter`, `Config` global filter
  and pattern filter with depth/reference/array/byte limits),
  `ObjectStreamClass`/`ObjectStreamField`, `String.getBytes`,
  `new String(byte[])`
- `java.util`: `ArrayList` (full list surface), `HashMap`,
  `IdentityHashMap` (reference keys/values), `LinkedHashMap` (insertion or
  access order with `removeEldestEntry` LRU hooks), `WeakHashMap` (weak keys
  cleared by GC), `EnumMap`, `EnumSet` (`allOf`/`noneOf`/`of`/`copyOf`/
  `complementOf`/`range`), `BitSet` (ranges, bit operations, next/previous
  bits, array round trips, stream), `TreeMap` (natural or comparator
  order, `firstKey`/`lastKey`, live `subMap`/`headMap`/`tailMap`/
  `descendingMap` views), `TreeSet` (`first`/`last`), `LinkedList`
  and `ArrayDeque` (list/queue/deque operations, null rejection, descending
  iterator, occurrence removal), `PriorityQueue`
  (`add`/`offer`/`peek`/`poll`/`remove`, comparator constructor), `Iterator`, `Set`,
  `Map.Entry` views, `values()`, `putAll`, `getOrDefault`, `containsValue`,
  `Collections.sort/reverse/swap/frequency/min/max/empty*/singletonList/
  unmodifiableCollection/List/Set/Map/SortedSet/NavigableSet/SortedMap/
  NavigableMap, synchronizedCollection/List/Set/Map/SortedSet/NavigableSet/
  SortedMap/NavigableMap, newSetFromMap`, `Optional`
  (`empty/of/ofNullable/isPresent/isEmpty/get/orElse/orElseGet/ifPresent`),
  `Objects.requireNonNull/hash/equals`
- `java.util.prefs`: `Preferences`/`AbstractPreferences` trees rooted at
  system and user nodes (`java.util.prefs.userRoot`/`systemRoot` system
  property overrides), package-derived nodes, per-node XML file backing
  (`prefs.xml`), typed string/boolean/int/long/float/double/byte-array
  getters and setters, key limits, `node`/`nodeExists`/`parent`/`name`/
  `absolutePath`/`childrenNames`/`keys`/`remove`/`clear`/`removeNode`,
  `flush`/`sync`, preference and node change listeners with
  `PreferenceChangeEvent`/`NodeChangeEvent`, XML `exportNode`/`exportSubtree`
  and `importPreferences`, `isUserNode`, and the exception types.
- `java.util.logging`: `Level` (standard constants, custom levels, `parse`,
  names/values/hash), `LogRecord` (all accessors, parameters, thrown, millis /
  `Instant`, sequence and thread ids), `Logger` hierarchy with parent
  reparenting, global/anonymous loggers, levels, filters, handlers and
  resource bundles, `log`/`logp`/`logrb`/`entering`/`exiting`/`throwing` and
  convenience/supplier overloads, `LogManager` (`getLogger`, `addLogger`,
  `getLoggerNames`, `getProperty`, `readConfiguration`, `reset`,
  `updateConfiguration`, `LoggingMXBean`, configuration listeners),
  `Handler`/`StreamHandler`/`ConsoleHandler`/`FileHandler`/
  `SocketHandler`/`MemoryHandler` (levels, filters, encodings, formatters,
  error managers, file patterns/append/limits/rotation/memory push),
  `Formatter`/`SimpleFormatter`/`XMLFormatter` (message formatting,
  resource bundles, thrown stack traces, custom format pattern, XML escaping
  and head/tail), `ErrorManager`, `Filter`, `LoggingPermission`, and
  configuration properties for handlers/formatters/loggers. Custom compiled
  `Handler`/`Formatter`/`Filter` subclasses are dispatched through the
  reflection table.
- `java.beans`: `Introspector` (standard and compiled `*BeanInfo` discovery,
  `decapitalize`, search path, cache flushing) together with `BeanInfo`,
  `SimpleBeanInfo`, `FeatureDescriptor`, `BeanDescriptor`,
  `PropertyDescriptor`, `IndexedPropertyDescriptor`, `MethodDescriptor`,
  `ParameterDescriptor` and `EventSetDescriptor` (constructors from methods or
  names, attributes, bound/constrained/expert/preferred flags, indexed
  properties and event listener methods); the event model with
  `PropertyChangeEvent`/`IndexedPropertyChangeEvent`,
  `PropertyChangeSupport`/`VetoableChangeSupport`, listener proxies,
  `PropertyVetoException`, `EventHandler` dynamic listener proxies,
  `EventListenerProxy`, `PropertyEditorSupport`/`PropertyEditorManager` and
  `Beans.instantiate`/`isInstanceOf`/`getInstanceOf`; persistence with
  `Statement`/`Expression`, `Encoder`, `XMLEncoder`/`XMLDecoder`,
  `PersistenceDelegate`/`DefaultPersistenceDelegate` and XML `id`/`idref`
  handling for beans, collections, maps, arrays, primitives and classes.
- `javax.accessibility`: `Accessible`, `AccessibleContext` (names,
  descriptions, parent, property-change events and overridable abstract
  methods), `AccessibleBundle`/`AccessibleRole`/`AccessibleState`,
  `AccessibleStateSet`, `AccessibleRelation`/`AccessibleRelationSet`,
  `AccessibleHyperlink`, the accessibility action/component/text/editable
  text/extended text/table/selection/value/icon/key-binding/streamable
  interfaces and `AccessibleTextSequence`/`AccessibleAttributeSequence`.
- `java.awt` (W8 start): headless portable peers for `Component`/
  `Container`/`Panel`/`Canvas`/`Window`/`Frame`/`Dialog`, controls
  (`Button`, `Label`, `TextField`, `TextArea`, `Checkbox`, `Choice`, `List`,
  `Scrollbar`, `ScrollPane`), menus and `LayoutManager` implementations;
  `EventQueue` with a daemon event-dispatch thread, `invokeLater`,
  `invokeAndWait`, `isDispatchThread`, the `AWTEvent` hierarchy and listener
  dispatch/posting; `Toolkit`, `GraphicsEnvironment`/`GraphicsDevice`,
  `Color`, `Point`/`Dimension`/`Rectangle`/`Insets`/`Polygon`, `Shape` and
  `AffineTransform`; `Graphics`/`Graphics2D` raster primitives over
  `BufferedImage`; `Font`, `FontMetrics`, `FontRenderContext` and
  `RenderingHints`; Java2D pipeline with `Path2D`/`Ellipse2D`/
  `RoundRectangle2D`/`Arc2D`/`Area` shapes, full affine `Graphics2D`
  transforms, antialiasing, `BasicStroke` widths, `GradientPaint`/
  `LinearGradientPaint`/`RadialGradientPaint`/`TexturePaint`,
  `AlphaComposite` Porter-Duff rules, transformed/interpolated image
  drawing, and embedded 8x13 bitmap font rasterization (bold/italic,
  antialiased, transformed) with `Font.getStringBounds` and glyph counts;
  `java.awt.datatransfer` `DataFlavor`/`Transferable`/
  `Clipboard` (portable local and system clipboard, flavor listeners,
  `ClipboardOwner`) / `StringSelection` / `FlavorEvent` / `FlavorMap` /
  `SystemFlavorMap`; `java.awt.dnd` portable in-process drag-and-drop
  (`DragSource`, `DragGestureRecognizer`, `DragSourceContext`, drop targets,
  drag/drop events and listeners); and `java.awt.print` `PrinterJob`,
  `PageFormat`, `Paper`, `Book`, `Printable` and `Pageable` (virtual printing).
  Heavyweight constructors and `Toolkit.getSystemClipboard()` honour the
  `java.awt.headless` system property like HotSpot. Native OS peers are also
  available: real platform windows on Linux/BSD (X11/XWayland), macOS (AppKit)
  and Windows (Win32) with native screen dimensions/DPI, platform fonts through
  fontconfig+FreeType (Unix), CoreText (macOS) or DirectWrite (Windows), native
  mouse/keyboard/window events routed into the AWT EDT, software-rasterized
  Swing/Java2D presentation, and `java.awt.Robot` screen capture and input
  injection. When no display server is reachable (or `JC_GUI=portable` is set)
  the portable headless peers are used; `JC_GUI=native` requests the native
  backend explicitly.
- JavaFX (portable headless runtime): `javafx.application.Application`/
  `Platform`, `Stage`/`Scene`/`Screen`, the scene graph (`Node`, `Parent`,
  `Group`), layout panes (`Pane`, `VBox`, `HBox`, `FlowPane`, `GridPane`,
  `BorderPane`, `StackPane`, `AnchorPane`, `TilePane`), controls (`Label`,
  `Button`, `CheckBox`, `RadioButton`, `TextField`, `TextArea`, `ChoiceBox`,
  `ComboBox`, `ListView`, `ScrollPane`, `TabPane`, `MenuBar`/`Menu`/`MenuItem`,
  `Slider`, `ProgressBar`/`ProgressIndicator`, `TitledPane`, `Accordion`,
  `Tooltip`, `ToggleGroup`, selection models), `javafx.beans.property`
  properties/listeners/bindings (`Simple*Property`, `ReadOnly*Wrapper`,
  `StringBinding`, `Bindings.concat`), events (`Event`, `ActionEvent`,
  `EventHandler`, `fireEvent`), geometry (`Insets`, `Point2D`, `Rectangle2D`,
  `BoundingBox`, `Pos` and enums), paint (`Color`, gradients), `Font`, shapes
  (`Rectangle`, `Circle`, `Ellipse`, `Line`, `Polygon`, `Polyline`, `Path`,
  `Text`), `Canvas`/`GraphicsContext`, `Image`/`WritableImage`/`PixelReader`/
  `PixelWriter`/`ImageView`, `FXCollections` observable lists/maps/sets,
  animation (`Timeline`/`KeyFrame`/`Duration` stubs), and tiny scene snapshots
  rendered to ARGB image buffers. JavaFX classes are runtime-defined builtins
  in `internal/compile/javafx.go` / `runtime/jc_javafx.c` just like SWT. On a
  native display the runtime's Glass-compatible peer creates real OS windows,
  presents scene-graph snapshots into them, queries native screen/DPI values
  and routes native mouse/key/close events to scene/node handlers; it still
  does not load OpenJFX's own native Glass libraries. Without a display the
  portable headless path is used. Verification compiles an app with javac
  against the real OpenJFX 21 `javafx-base`/`javafx-graphics`/`javafx-controls`
  jars and runs the resulting bytecode on jc
  (`TestJavaFXSceneGraphControlsAndProperties`, plus the opt-in native peer test
  `TestNativeGUIJavaFXPeers`).
- `javax.imageio`: `ImageIO` read/write over `File`/`InputStream`/`URL`/
  `ImageInputStream` and `File`/`OutputStream`/`ImageOutputStream` for PNG,
  JPEG, GIF, BMP and WBMP using self-contained native codecs; reader/writer
  streams (`MemoryCache*`, `File*`, `ImageInputStream`/`ImageOutputStream`),
  `ImageReader`/`ImageWriter` APIs, `ImageReadParam`/`ImageWriteParam`,
  `IIOImage`, `ImageTypeSpecifier`, basic `IIOMetadata`, and `IIORegistry` /
  `ServiceRegistry` reader/writer SPI registration and lookup. Image transforms
  include `AffineTransformOp`, `RescaleOp`, `LookupOp` (`ByteLookupTable`/
  `ShortLookupTable`), `ColorConvertOp` and `ConvolveOp` (`Kernel`), with
  `Raster`/`DataBuffer`/`ColorModel`/`ColorSpace` support.
- `javax.swing` (W8 on top of AWT/Java2D): `JComponent`/`JPanel`/`JFrame`/
  `JDialog`/`JWindow`/`Box` layout and painting, `JLabel`/`JButton`/
  `JToggleButton`/`JCheckBox`/`JRadioButton`/`ButtonGroup`, text components
  (`JTextField`/`JPasswordField`/`JTextArea`), `JComboBox`/`JList` models,
  `JScrollPane`/`JViewport`/`JScrollBar`, `JSlider`/`JProgressBar`, `JTable`
  with `DefaultTableModel`, `JTabbedPane`, `JSplitPane`, `JToolBar`, menus
  (`JMenuBar`/`JMenu`/`JMenuItem`/`JPopupMenu`), Swing borders
  (`EmptyBorder`/`LineBorder`/`BevelBorder`/`EtchedBorder`/`MatteBorder`/
  `CompoundBorder`/`TitledBorder`), `ImageIcon`, `AbstractAction`, Swing
  listener events (`ChangeEvent`, `ListSelectionEvent`), `UIManager` defaults,
  `SwingUtilities` EDT helpers and `KeyStroke`; components render
  deterministically to `BufferedImage` for screenshot-diff tests.
- `java.util.stream`: lazy `Stream`/`IntStream`/`LongStream`/`DoubleStream`
  with `map`/`filter`/`peek`/`flatMap`/`mapMulti`/`distinct`/`sorted`/
  `limit`/`skip`/`takeWhile`/`dropWhile`, `iterate`/`generate`/`concat`/
  `ofNullable`, builders, terminal `forEach`/`forEachOrdered`/`count`/
  `reduce`/`collect`/`toArray`/`toList`/`min`/`max`/`anyMatch`/`allMatch`/
  `noneMatch`/`findFirst`/`findAny`, primitive `sum`/`average`/`min`/`max`/
  `boxed`/`asLongStream`/`asDoubleStream`/`summaryStatistics`; full
  `Collectors` set (`toCollection`/`toMap`/`toConcurrentMap`/`groupingBy`/
  `partitioningBy`/`mapping`/`filtering`/`flatMapping`/`collectingAndThen`/
  `reducing`/`summing*`/`averaging*`/`summarizing*`/`minBy`/`maxBy`/
  `teeing`/joining/unmodifiable variants) and `Collector.of`; `Spliterator`
  (including primitive spliterators and `trySplit`), `Spliterators`,
  `StreamSupport` and custom spliterators; parallel pipelines split across
  worker threads (ordered results preserved). `Comparator.naturalOrder`/
  `reverseOrder`, key-extractor chains implemented by a generated comparator
  class.
- Text: `String.split` (with limit), `matches`, `replaceAll`,
  `replaceFirst`, `contains`, `lastIndexOf`, `join`, `repeat` (`--release 11`),
  `String.valueOf(char[],int,int)`, `Integer/Long/Character.compare`,
  `Boolean.parseBoolean`/`valueOf`; full Unicode `Character` properties and
  code point APIs, `String` code point/case/locale APIs (`equalsIgnoreCase`,
  `compareToIgnoreCase`, `regionMatches`, `getChars`, `contentEquals`,
  `toUpperCase`/`toLowerCase`, `CASE_INSENSITIVE_ORDER`), `java.text.Normalizer`
  (`NFC`/`NFD`/`NFKC`/`NFKD`, `isNormalized`); `StringBuilder`/`StringBuffer`
  editing (`insert`, `delete`, `deleteCharAt`, `replace`, `setCharAt`,
  `charAt`, `indexOf`, `substring`, `setLength`, `append(char[])`)
- `java.util.Arrays`: `fill`, `sort`, `asList`, `toString` for every array
  type, `copyOf`/`copyOfRange`; `Collections.min/max` (natural or comparator);
  `Math.floorMod`/`floorDiv`/`addExact`/`multiplyExact`/`toIntExact`,
  `Integer/Long.sum`
- `java.util.regex`: `Pattern`/`Matcher` capture groups (`group(i)`,
  `groupCount`, `start/end` by index/name), numeric/named backreferences,
  lookahead/lookbehind, greedy/reluctant/possessive quantifiers, named groups,
  embedded flags (`i m s x u U d`), `Pattern.split` limits, `Pattern.quote`,
  `Matcher.quoteReplacement`, replacement `$n`/`${name}` expansion, Unicode
  categories/properties/scripts/blocks, supplementary code points and case
  folding, character-class intersection
- `java.math`: `BigInteger` (parse in any radix, `toString(radix)`,
  `toByteArray`/byte-array constructors, add/subtract/multiply/divide/
  remainder/mod/`divideAndRemainder`, `pow`, `gcd`, `modPow`, `modInverse`,
  abs/negate/signum, shifts, and/or/xor/not/andNot, `testBit`/set/clear/flip,
  `bitLength`/`bitCount`/`getLowestSetBit`, `compareTo`/`equals`/`hashCode`,
  primitive and exact conversions), `BigDecimal` (String/int/long/double/
  `BigInteger` constructors, add/subtract/multiply/divide/`divideToIntegralValue`/
  `remainder`/`divideAndRemainder` with scale, `RoundingMode`, or `MathContext`,
  `setScale`, `scale`/`precision`/`ulp`/`unscaledValue`, `signum`,
  `negate`/`abs`/`plus`/`round`, `pow`/`sqrt`, `stripTrailingZeros`,
  `movePointLeft`/`movePointRight`/`scaleByPowerOfTen`, `toBigInteger`/
  `toBigIntegerExact`, primitive and exact conversions, `valueOf`, `equals`,
  `hashCode`, `toPlainString`/`toEngineeringString`), `MathContext`
  (constructors, `DECIMAL32`/`64`/`128`/`UNLIMITED`, getters, equals/hashCode/
  toString), and the eight `RoundingMode` constants with `valueOf`/`values`/
  `name`/`ordinal`
- `java.lang.reflect.Array` (`getLength`, `get`, `set`), `Modifier` bit tests,
  `Class.isInstance/isAssignableFrom/isArray/getSuperclass/getComponentType`
- Platform APIs: `java.util.Timer`/`TimerTask` (one-shot, fixed-delay and
  fixed-rate schedules, cancel/purge), `sun.misc.Signal`/`SignalHandler`
  (`handle`, `raise`, `SIG_DFL`/`SIG_IGN`), `FileChannel.map`
  (`MappedByteBuffer` with READ_ONLY/READ_WRITE/PRIVATE, `load`, `force`,
  `isLoaded`, `isReadOnly` and ByteBuffer absolute accessors) and
  `FileChannel.lock`/`tryLock`/`FileLock.release` with cross-process OS byte
  range locking
- `java.time`: `LocalDate` (of/parse/epoch day, getters, plus/minus/with,
  compare/equals, `atTime`, `atStartOfDay`, `format`), `LocalTime` (of/parse/
  nano-of-day, getters, plus/minus, compare), `LocalDateTime` (of/parse,
  getters, plus/minus days/hours/minutes/seconds, compare, format),
  `Instant` (now/ofEpochMilli/ofEpochSecond/parse, getters, plus/minus,
  compare, ISO toString), `Duration` (of*/get*/to*, plus/minus, compare,
  ISO toString, `Duration.ZERO`), `Month`/`DayOfWeek` constants and
  `getValue`/`name`, `DateTimeFormatter` (`ofPattern` with `y M d H h m s S E
  a` and quoted literals, `ISO_LOCAL_DATE`/`TIME`/`DATE_TIME`/`ISO_INSTANT`
  constants)
- `java.util.Date` (epoch millis, comparisons), `java.util.TimeZone` (tzdb
  transitions for IANA zones, POSIX future rules, DST offsets/savings,
  `getDefault`/`setDefault`, custom GMT offsets, available IDs, display names),
  `java.util.Calendar`/`GregorianCalendar` (construction, time/fields,
  add/roll, lenient checks, week fields, leap years, actual maxima, time zone,
  display names), `java.util.Locale` (constructors, BCP 47 tags, Builder,
  language/country/variant/script, ISO codes, display names, default and
  display/format categories, available locales), `java.util.Currency`
  (ISO metadata, symbols/display names, available currencies),
  `java.util.ResourceBundle` (`getBundle` class/property lookup with parent
  fallback and caching, `ListResourceBundle`, `PropertyResourceBundle`
  InputStream/Reader, `ResourceBundle.Control` formats/candidates/fallback,
  custom `handleGetObject`), `java.text.Collator`/`RuleBasedCollator`/
  `CollationKey` (strengths, Latin decomposition, common locale rules, simple
  rule strings), `BreakIterator` (word/line/sentence/character boundaries),
  `DateFormatSymbols`/`DecimalFormatSymbols`, and bundled CLDR locale data
  for all 1069 Java 21 locale tags (`scripts/gen-i18n-data.sh`); complete
  `java.text` formatting: `SimpleDateFormat`/`DateFormat`
  (localized names, full pattern letters `G y Y M L d D E F w W a H k K h m s S
  u Z X z` with quoting, factories/styles, lenient parsing, FieldPosition and
  AttributedCharacterIterator), `DecimalFormat`/`NumberFormat` (positive and
  negative subpatterns, prefixes/suffixes, grouping, percent/per-mille,
  currency, scientific `E` patterns, all `RoundingMode`s, parseIntegerOnly and
  BigDecimal parsing, localized patterns, custom `DecimalFormatSymbols`,
  FieldPosition and AttributedCharacterIterator), `ChoiceFormat`,
  `MessageFormat` (number/date/time/choice formats, templates, parse and
  AttributedCharacterIterator), `ParsePosition`, `FieldPosition`,
  `ParseException`, `AttributedString`/`AttributedCharacterIterator`/
  `CharacterIterator`, `Format.Field` and the field constant classes, plus
  complete `Formatter` `%t`/`%T` date/time conversions (`H I k l M S L N p z Z
  s Q B b h A a C Y y j m d e R T r D F c`) with localized digits and names
- Reflection types: `Method`/`Constructor.getParameterTypes`/`getParameterCount`,
  `getReturnType`, `Field.getType`, primitive `Class` objects (`int.class`,
  `Integer.TYPE`, `isPrimitive`), `Class.getComponentType` and
  `java.lang.reflect.Array` (`newInstance`/`get`/`set`/`getLength`)
- Reflection: `Class.forName`, `getMethod`/`getDeclaredMethod`/
  `getMethod(s)`, `getField`/`getDeclaredField(s)`,
  `getConstructor`/`getDeclaredConstructor`, `Method.invoke`,
  `Constructor.newInstance`, `Field.get/set` (and primitive variants),
  `Proxy.newProxyInstance`/`getProxyClass`/`getInvocationHandler`/`isProxyClass`
  and `InvocationHandler.invokeDefault`: per-loader per-interface-list proxy
  classes implementing exactly the requested interfaces, Object
  `equals`/`hashCode`/`toString` dispatch to the handler with `java.lang.Object`
  methods, interface default method dispatch, duplicate-method precedence in
  proxy-interface order, annotation-forwarded `Method` objects and boxed
  argument arrays, runtime annotations (`getAnnotation`,
  `isAnnotationPresent`, `getAnnotations`/`getDeclaredAnnotations` on `Class`,
  `Method`, `Constructor` and `Field`; `RetentionPolicy.RUNTIME` values of
  string, primitive, `Class`, enum, array and nested annotation types; declared
  values fall back to `AnnotationDefault`; repeatable container unwrapping via
  `getAnnotationsByType`; CLASS/SOURCE retained annotations stay out of runtime
  metadata; `TYPE_USE` annotations and `AnnotatedType`/`AnnotatedArrayType`/
  `AnnotatedParameterizedType`/`AnnotatedTypeVariable`/`AnnotatedWildcardType`
  reflection including generic signatures and `ParameterizedType`/`TypeVariable`),
  records (`Class.isRecord`/`getRecordComponents` and `RecordComponent`
  name/type/generic type/signature/accessor/declaring record/annotations/annotated
  type), `Parameter` reflection (names from `MethodParameters`, `isNamePresent`,
  modifiers/implicit/synthetic/varargs flags, generic/annotated types, declaring
  executable, annotations and `Executable.getParameterAnnotations`),
  `TypeVariable.getGenericDeclaration`/`getAnnotatedBounds`,
  `AnnotatedType.getAnnotatedOwnerType` and the static
  `AccessibleObject.setAccessible(AccessibleObject[], boolean)` overload,
  `Class.newInstance`, `getSimpleName`, `Modifier` bit tests; reflective
  member access triggers class initialisation like the JVM does. Nestmate and
  member metadata APIs (`getNestHost`, `getNestMembers`, `isNestmateOf`,
  `getDeclaredClasses`/`getClasses`, `getEnclosingClass`,
  `getEnclosingMethod`/`getEnclosingConstructor`, `isMemberClass`,
  `getEnumConstants`/`isEnum` (including enum constant-specific bodies and
  built-in enums), `getSigners`, `getDeclaredAnnotation`, array class generic
  superclass/interface metadata and full `java.lang.reflect.Array`
  primitive/multi-dimensional accessors,
  `isLocalClass`, `isAnonymousClass`, class `getModifiers`/`isSynthetic`),
  synthetic/bridge/varargs/default/enum flags on members, nest-aware
  `setAccessible`/`isAccessible`/access checks, and array/primitive simple
  names are available. Declaring a program that uses reflection makes every
  compiled method a reachability root (unsupported bodies become
  runtime-throwing stubs).
- `java.nio` filesystem, charsets and files: `Paths`/`Path` (`of`/`get`,
  `toString`, `getFileSystem`, `isAbsolute`, `getRoot`, `getFileName`,
  `getParent`, `getNameCount`/`getName`/`subpath`, `normalize`,
  `resolve`/`resolveSibling`, `relativize`, `startsWith`/`endsWith`,
  `equals`/`hashCode`/`compareTo` (case-insensitive on Windows, case-sensitive
  on POSIX), `iterator`, `toAbsolutePath`, `toRealPath`, `toUri`, `toFile`),
  `FileSystems`/`FileSystem` (`getSeparator`, `getPath`, `getPathMatcher`
  glob/regex with platform case rules, `newWatchService`,
  `supportedFileAttributeViews`, `provider`, `getFileStores`,
  `getRootDirectories`), `FileSystemProvider` (`installedProviders`,
  `getScheme`, `getFileSystem`, `getPath`, URI/Path `newFileSystem`,
  `newInputStream`, `newOutputStream`, `newByteChannel`, `newDirectoryStream`,
  `createDirectory`/`delete`/`copy`/`move`/`checkAccess`/
  `readAttributes`/`setAttribute`/`getFileAttributeView`), the default file
  provider and the `jdk.zipfs` `jar:` provider (`newFileSystem` from
  `jar:file:` URIs or archive paths, in-memory ZipPath trees, `Files`
  read/write/create/delete/copy/move/list/walk/find/walkFileTree/attribute
  support, persisted archives on close, glob matchers, `SeekableByteChannel`),
  glob syntax validation with `PatternSyntaxException`, `Files`
  `newDirectoryStream` and `newByteChannel`, `readAllBytes`/`write`/`readAllLines`/
  `newBufferedReader`/`newBufferedWriter`/`exists`/`notExists`/`isDirectory`/
  `isRegularFile`/`isSymbolicLink`/`isHidden`/`isReadable`/`isWritable`/
  `isExecutable`/`isSameFile`/`size`/`getLastModifiedTime`/
  `setLastModifiedTime`/`createDirectories`/`createDirectory`/`createFile`/
  `createSymbolicLink`/`createLink`/`readSymbolicLink`/`delete`/
  `deleteIfExists`/`copy`/`move` with `LinkOption.NOFOLLOW_LINKS` and
  `StandardCopyOption` (`REPLACE_EXISTING`/`COPY_ATTRIBUTES`/`ATOMIC_MOVE`),
  `readAttributes` (`BasicFileAttributes`/`PosixFileAttributes`/
  `DosFileAttributes`, `FileTime`, `fileKey`, `isSymbolicLink`/`isOther`),
  POSIX permission get/set and `PosixFilePermissions`, DOS attribute view
  emulation on Linux and native attributes on Windows (unsupported on macOS
  like the HotSpot provider), attribute views and
  `getAttribute`/`setAttribute`, plus default polling `WatchService`/`WatchKey`/
  `WatchEvent` create/delete/modify events. `Charset` names/aliases/
  `availableCharsets`/`defaultCharset`/`forName`/`isSupported`/`contains`/
  `canEncode`/`encode`/`decode` and `StandardCharsets` constants,
  `CharsetEncoder`/`CharsetDecoder` (REPORT/REPLACE/IGNORE actions,
  replacement bytes/strings, convenience and loop methods), `CharBuffer`
  (`allocate`/`wrap`, position/limit/flip/clear/get/put/toString/subSequence),
  `CoderResult` and `CodingErrorAction`, `CharsetProvider` discovery via
  `META-INF/services` and the `java.nio.charset.spi.CharsetProvider` API,
  `String.getBytes(String/Charset)` and `new String(byte[],String/Charset)`,
  `InputStreamReader`/`OutputStreamWriter`/`FileReader`/`FileWriter` charset
  constructors, `Files.readAllLines`/`lines`/`newBufferedReader`/
  `newBufferedWriter` charset overloads, standard charsets UTF-8, UTF-16/BE/LE,
  US-ASCII, ISO-8859-1..9/13/15/16, windows-1250..1258, GBK, Big5 and
  Shift_JIS, `ByteBuffer` (`allocate`/`wrap`/`array`/`position`/`limit`/`flip`/
  `clear`/`rewind`/`order`, byte/short/int/long/float/double get-put, bulk byte
  array copies), `ByteOrder` constants, `java.util.Base64` encoders/decoders
  (basic and URL)
- `RandomAccessFile` (read/write/seek/length/setLength/readFully/getChannel)
  and `FileChannel` (`open` with READ/WRITE/APPEND/CREATE/CREATE_NEW/
  TRUNCATE_EXISTING, ByteBuffer read/write including positional, size,
  position, truncate, force, map, lock/tryLock, isOpen, close)
- NIO selectors and nonblocking socket channels: `Selector.open`/`isOpen`/
  `close`/`select`/`selectNow`/`select(long)`/`wakeup`/`keys`/`selectedKeys`,
  `SelectionKey` interest/ready ops, `isValid`/`cancel`/`attach`/`attachment`
  and `channel`/`selector`, `SelectableChannel.register`/`keyFor`/
  `isRegistered`/`configureBlocking`/`validOps`, and nonblocking
  `SocketChannel`/`ServerSocketChannel` connect/finishConnect, accept and
  ByteBuffer read/write readiness
- HTTP: `URL` (all string/component/context constructors, parse getters
  `getProtocol`/`getHost`/`getPort`/`getDefaultPort`/`getFile`/`getPath`/
  `getQuery`/`getRef`/`getAuthority`, `sameFile`/`equals`/`hashCode`,
  `openConnection()`/`openConnection(Proxy)`, `openStream`, `getContent`),
  `HttpURLConnection` (GET/POST/PUT/HEAD/etc, follow 3xx `Location`
  redirects for 300–307 with POST→GET conversion except 307,
  `setInstanceFollowRedirects`, static `setFollowRedirects`, response code/
  message, ordered headers `getHeaderField`/`getHeaderFieldKey`/
  `getHeaderFieldInt`/`getHeaderFieldLong`/`getHeaderFieldDate`/
  `getHeaderFields`, `getContentType`/`getContentEncoding`/
  `getContentLength`/`getContentLengthLong`, `getErrorStream`, 4xx
  `getInputStream` throws `IOException`/`FileNotFoundException`,
  `getRequestMethod`/`getRequestProperty`/`getRequestProperties`,
  `getDoInput`/`getDoOutput`/`getUseCaches`/`getAllowUserInteraction`/
  `getIfModifiedSince`/`setIfModifiedSince`, timeout getters/setters,
  `disconnect`, `getURL`), request bodies for POST/PUT with
  `setRequestProperty`/`addRequestProperty`, `setDoOutput`, memory-buffered
  `Content-Length` bodies plus `setChunkedStreamingMode` (real chunked wire
  framing) and `setFixedLengthStreamingMode(int/long)`, chunked responses
  (including chunk extensions/trailers) are de-chunked,
  `Proxy`/`Proxy.Type`/`Proxy.NO_PROXY`/`InetSocketAddress`, proxy selection
  from `http.proxyHost`/`http.proxyPort`/`http.nonProxyHosts` (and
  `https.*` properties), `usingProxy`,
  `InetAddress.getByName`/`getLocalHost`/`getHostAddress`/
  `isLoopbackAddress`, `Socket(InetAddress,int)`
- Server-side HTTP via `com.sun.net.httpserver`: `HttpServer`/`HttpsServer`
  (`create` with optional context path/handler/filters, `bind`, `start`, `stop`,
  `getAddress`, `setExecutor`/`getExecutor` with real executor dispatch,
  contexts with handlers and filters), `HttpContext`
  (`getPath`, `getHandler`/`setHandler`, `getAttributes`, `getServer`,
  `getFilters`, `setAuthenticator`/`getAuthenticator`), `HttpExchange`
  (request/response `Headers`, method, URI, request/response body streams,
  `sendResponseHeaders`, `getResponseCode`, attributes, remote/local addresses,
  `close`), `Headers` as a case-insensitive `Map`, `Filter`/`Filter.Chain`,
  `Authenticator` results and `BasicAuthenticator` plus `HttpPrincipal`;
  `HttpsServer` performs real TLS through `SSLContext` and honors
  `HttpsConfigurator`/`HttpsParameters` (`setSSLParameters`, protocols, cipher
  suites, client-auth flags); fixed-length and chunked responses, request bodies,
  Basic auth over loopback, plus Netty-style NIO echo and servlet-style samples
  (`NettyEcho`, `ServletStyle`); the real Netty 4.1.108 core transport jars
  run an end-to-end TCP echo server (`TestNettyJarEcho`), and a real
  `javax.servlet` app built against Tomcat's servlet API jar runs on the native
  HTTP server stack (`TestTomcatServletJar`).
- Full `java.net` surface: `java.net.URI` (all constructors, component
  getters/raw and decoded forms, `normalize`, `resolve`, `relativize`,
  `parseServerAuthority`, `toURL`, `toASCIIString`, `equals`/`hashCode`/
  `compareTo`, `URISyntaxException` accessors); URL handlers for `file:`
  (`FileURLConnection`), `jar:` (`JarURLConnection` with `getJarFileURL`/
  `getEntryName`/`getJarFile`/`getJarEntry`) and `jrt:`
  (`JavaRuntimeURLConnection` reading JDK modules), plus `URL.toURI`/
  `toExternalForm`/`getUserInfo` and `File.toURI`/`toURL`/`Path.toUri`;
  `Authenticator`/`PasswordAuthentication` with Basic HTTP auth, request
  context getters and credential caching; `CookieHandler`/`CookieManager`/
  `HttpCookie`/`CookieStore`/`CookiePolicy` with HTTP cookie request/response
  integration; `ProxySelector` (`getDefault`/`setDefault`/`of`/`select`/
  `connectFailed`) used by the HTTP client alongside system properties;
  `IDN.toASCII`/`toUnicode` punycode; IPv4/IPv6 `InetAddress`/`Inet4Address`/
  `Inet6Address` (`getByAddress`, `getAllByName`, `getAddress`, local/any/
  link/site/multicast predicates), IPv6 URL/InetSocketAddress/Socket/
  ServerSocket/DatagramSocket; `NetworkInterface` and `InterfaceAddress`
  enumeration/accessors
- `java.net.http`: `HttpClient` (`newHttpClient`/`newBuilder`, sync
  `send`, async `sendAsync`, `Redirect` NEVER/ALWAYS/NORMAL policies,
  connect/request timeouts with `HttpTimeoutException`/
  `HttpConnectTimeoutException`, `SSLContext`/`SSLParameters`, cookie handler
  and `Authenticator` integration, `ProxySelector` including
  `HttpClient.Builder.NO_PROXY`, HTTP/2 over TLS ALPN or cleartext h2c
  upgrade with framing, HPACK and HTTP/1.1 fallback), `HttpRequest` and builder (URI, GET/POST/PUT/DELETE/HEAD/OPTIONS
  and custom methods, headers, timeout, expectContinue, version,
  bodyPublisher), `HttpResponse` (`statusCode`, `body`, `headers`, `uri`,
  `request`, `version`, `sslSession`, `previousResponse`), `HttpHeaders`
  (`firstValue`, `firstValueAsLong`, `allValues`, `map`, `of`),
  `BodyHandlers`/`BodySubscribers` (`ofString`, `ofByteArray`, `ofFile`,
  `ofInputStream`, `ofLines`, `ofPublisher`, `discarding`, `replacing`,
  `buffering`, `ofByteArrayConsumer`, mapping/fromSubscriber),
  `BodyPublishers` (`noBody`, `ofString`, `ofByteArray`, `ofFile`,
  `ofInputStream`, `ofByteArrays`, `fromPublisher`, `concat`), and
  `WebSocket` (`newWebSocketBuilder`, handshake with subprotocols/custom
  headers, text/binary/ping/pong/close frames, `request`/`abort`, listener
  callbacks and handshake failure)
- TLS/JSSE and HTTPS over the vendored BearSSL library: `SSLContext`
  (`getInstance`/`getDefault`/`init`), default and custom
  `TrustManager`/`KeyManager`, `TrustManagerFactory`/`KeyManagerFactory` over
  `KeyStore` (`JKS`/`PKCS#12`, including certificate chains), `SSLParameters`,
  `SSLSocket`/`SSLServerSocket` and factories (TLS 1.0–1.2, peer
  verification, hostname/SAN matching, mutual TLS, session metadata and peer
  certificates), `SSLEngine` with `wrap`/`unwrap` over `ByteBuffer` and
  `SSLEngineResult`, `HttpsURLConnection` (default/per-connection socket
  factories, hostname verifiers, cipher suite and server certificates), plus
  SNI host names
- Networking: `Socket(String,int)`/`Socket(InetAddress,int)`/unconnected
  `connect`/`bind`, `ServerSocket(int[,backlog][,InetAddress])`/`bind`,
  `accept`, `getInputStream`/`getOutputStream` (share `java.io`
  readers/writers), `getPort`/`getLocalPort`/local and remote addresses,
  TCP_NODELAY/SO_REUSEADDR/keepalive/send+receive buffers/SO_LINGER/traffic
  class/OOB inline, `setSoTimeout`, shutdown input/output, `close`, `isClosed`;
  `DatagramSocket` options (broadcast, reuse, buffers, traffic class, connect)
  and `MulticastSocket` TTL/interface/network interface/loopback/join/leave;
  `StandardSocketOptions`/`SocketOption` and `setOption`/`getOption`/
  `supportedOptions` on sockets and channels; `Inet4Address`/`Inet6Address`,
  `getAllByName`/`getByAddress`/`getLoopbackAddress`, IPv6 and multicast
  address predicates, `NetworkInterface`/`InterfaceAddress`; Unix domain
  `SocketChannel`/`ServerSocketChannel` via `StandardProtocolFamily.UNIX` and
  `UnixDomainSocketAddress` (JDK 16+)
- `Map` default methods (`putIfAbsent`, `compute*`, `merge`, `replace`,
  conditional `remove`, `forEach`, `replaceAll`) work on the hashed maps
  (`HashMap`/`LinkedHashMap`/`IdentityHashMap`) and `TreeMap`/its views
  (`getOrDefault`/`clear` included)
- `ConcurrentHashMap` compute family: `computeIfAbsent`, `computeIfPresent`,
  `compute`, `merge`, `replace`, conditional `remove`, `getOrDefault`
  (mutations under one global mutex; user callbacks run outside it)
- `ConcurrentHashMap` bulk operations: `forEach`/`forEachKey`/`forEachValue`/
  `forEachEntry` (plain and transformer forms), `search`/`searchKeys`/
  `searchValues`/`searchEntries`, `reduce`/`reduceKeys`/`reduceValues`/
  `reduceEntries` (transformer and direct forms) and `reduceToInt`/
  `reduceKeysToInt`/`reduceValuesToInt`/`reduceEntriesToInt` (plus `Long` and
  `Double` variants); traversal snapshots entries under the CHM mutex and runs
  callbacks outside it
- `ForkJoinPool` (`commonPool`, custom parallelism, invoke/submit/execute,
  shutdown/quiescence queries), `ForkJoinTask` (`fork`/join/invoke/get,
  `invokeAll`, completion/cancellation queries) and `RecursiveTask`/
  `RecursiveAction`; worker threads execute forked tasks in parallel and
  `join` helps drain queued work
- `PriorityBlockingQueue`: binary heap with natural order (via the runtime's
  boxed/natural comparison) or a supplied `Comparator`, `add`/`offer`/`put`,
  blocking `take`, `poll`/`peek`, `remove`/`clear`/`contains`
- `SynchronousQueue`: `put`/`take` handshake (a put waits for a take), `offer`
  succeeds only when a taker is waiting, `poll` only when a put is pending
- `LinkedBlockingDeque`: both ends, bounded or unbounded, one mutex with
  `notEmpty`/`notFull`
- Blocking queues: `ArrayBlockingQueue` and `LinkedBlockingQueue`
  (`put`/`take`/`offer`/`poll` with timeouts, `peek`, `size`,
  `remainingCapacity`, `contains`, `remove`, `clear`; bounded via a mutex and
  two condition variables, `LinkedBlockingQueue` grows on demand)
- Failed futures: an exception thrown by a stage is captured and completes the
  stage exceptionally; dependent stages (`thenApply`, `thenAccept`, `thenRun`,
  `thenCompose`) skip their callback and propagate it; `exceptionally`,
  `handle` and `whenComplete` receive a `CompletionException` whose message is
  the cause's `toString`; `join` throws that `CompletionException`
- `Integer.parseInt`/`Long.parseLong` (and radix variants) follow Java:
  empty strings, whitespace, trailing junk, out-of-range values and bad radices
  throw `NumberFormatException`/`IllegalArgumentException` with the JDK messages
- These queue classes are only dispatched through their own class (calls on a
  `BlockingQueue`/`Queue` variable are wired to `ArrayBlockingQueue`'s layout),
  except `LinkedBlockingDeque` which is also wired through `BlockingDeque`
- Sync utilities: `Semaphore` (`acquire`/`tryAcquire`/`release`/
  `availablePermits`/`drainPermits`), `CyclicBarrier` (`await`, barrier
  action, `getParties`/`getNumberWaiting`/`reset`), `Condition` from
  `ReentrantLock.newCondition` (`await`, `signal`, `signalAll`; implemented on
  the monitor's condition variable)
- Concurrency breadth: `CompletableFuture` and `CompletionStage`
  (`supplyAsync`/`runAsync`, `completedFuture`/`completedStage`,
  `failedFuture`/`failedStage`, `allOf`/`anyOf`, `thenApply`/`thenAccept`/
  `thenRun`/`thenCompose`/`thenCombine`/`thenAcceptBoth`/`runAfterBoth`/
  `applyToEither`/`acceptEither`/`runAfterEither` and their async/executor
  overloads, `exceptionally`/`handle`/`whenComplete`, `complete`/
  `completeExceptionally`/`completeAsync`, `cancel`/`isCancelled`,
  `completeOnTimeout`/`orTimeout`, `delayedExecutor`, `join`/`get`/`getNow`,
  `copy`, `obtrudeValue`/`obtrudeException`), `ReentrantReadWriteLock`
  (`readLock`/`writeLock` plus `Lock.lock/unlock/tryLock`),
  `ConcurrentLinkedQueue` (`add`/`offer`/`poll`/`peek`/`size`/`isEmpty`/
  `contains`/`remove`/`clear`/`iterator`), `AtomicInteger`/`AtomicLong`/`AtomicBoolean`/
  `AtomicReference` (`get/set/getAndSet/compareAndSet/addAndGet/getAndAdd/
  incrementAndGet/...`; `AtomicInteger`/`AtomicLong` also cover
  `getPlain`/`getOpaque`/`getAcquire`, `setPlain`/`setOpaque`/`setRelease`/
  `lazySet`, `weakCompareAndSet*`, `compareAndExchange*` and
  update/accumulate), `AtomicIntegerArray`/`AtomicLongArray`/
  `AtomicReferenceArray` (copying constructors, get/set, CAS/exchange, add,
  update/accumulate, toString), `LongAdder`/`DoubleAdder`/`LongAccumulator`/
  `DoubleAccumulator`, `AtomicMarkableReference`/`AtomicStampedReference`,
  `AtomicIntegerFieldUpdater`/`AtomicLongFieldUpdater`/
  `AtomicReferenceFieldUpdater` (volatile field validation, get/set, CAS,
  add, update/accumulate), `java.lang.invoke.VarHandle` via
  `MethodHandles.lookup().findVarHandle`/`findStaticVarHandle`,
  `MethodHandles.arrayElementVarHandle`, and the `ConstantBootstraps`
  `fieldVarHandle`/`staticFieldVarHandle`/`arrayVarHandle` factories (plain
  and volatile/opaque/acquire/release get/set, CAS/exchange, add and bitwise
  modes, with boxing/unboxing for Object-erased call shapes), plus
  `byteArrayViewVarHandle`/`byteBufferViewVarHandle` endian-aware view handles
  (alignment and bounds checks, plain/volatile/atomic modes),
  `java.lang.invoke.MethodHandles`/`MethodHandles.Lookup` modes
  (`lookup`/`publicLookup`/`privateLookupIn`/`in`/`dropLookupMode` and
  `lookupModes`), `findStatic`/`findVirtual`/`findSpecial`/`findConstructor`/
  `findGetter`/`findSetter`/`findStaticGetter`/`findStaticSetter`/`bind`,
  `unreflect`/`unreflectConstructor`/`unreflectGetter`/`unreflectSetter`/
  `unreflectSpecial`/`unreflectVarHandle`, `revealDirect`/`MethodHandleInfo`,
  VarHandle adapters (`filterValue`, `filterCoordinates`, `insertCoordinates`,
  `permuteCoordinates`, `collectCoordinates`, `dropCoordinates`),
  `MethodHandle` invocation and adapters (`insertArguments`, `filterArguments`,
  `filterReturnValue`, `guardWithTest`, `foldArguments`, `collectArguments`,
  `dropArguments`/`dropArgumentsToMatch`, `permuteArguments`, `catchException`,
  `throwException`, `tableSwitch`, `dropReturn`, `whileLoop`/`doWhileLoop`/
  `countedLoop`/`iteratedLoop`/`loop`, `tryFinally`, `asSpreader`,
  `asCollector`, `asVarargsCollector`, `asFixedArity`, `asType`, `bindTo`,
  `invokeWithArguments`, `explicitCastArguments`,
  `spreadInvoker`/`exactInvoker`/`invoker`, `varHandleInvoker`/
  `varHandleExactInvoker`), array element/length/constructor handles,
  `constant`/`identity`/`zero`/`empty`, `MethodType` metadata and
  transformations (`genericMethodType`, `erase`, `wrap`/`unwrap`), and
  `ConstantCallSite`/`MutableCallSite`/`VolatileCallSite`, `ThreadLocal`
  (incl. `withInitial`), `ReentrantLock` (`lock/unlock/tryLock/
  isHeldByCurrentThread`), `TimeUnit` constants and `toMillis`,
  `ConcurrentHashMap` (`put/get/putIfAbsent/remove/containsKey/
  size/clear/views`)
- Concurrency: `Executors.newFixedThreadPool/newSingleThreadExecutor/
  newCachedThreadPool`, `ExecutorService.execute/submit/shutdown/shutdownNow/
  isShutdown/close/awaitTermination`, `Future.get/isDone/cancel`,
  `CountDownLatch` (`countDown/await/getCount`), plus `Thread` and monitors
  from W2. Virtual threads: `Executors.newVirtualThreadPerTaskExecutor`,
  `Executors.newThreadPerTaskExecutor(ThreadFactory)` with custom Java
  `ThreadFactory` dispatch
- Structured concurrency (Java 21 preview): `StructuredTaskScope` and
  `ShutdownOnFailure`/`ShutdownOnSuccess` constructors (name + optional
  `ThreadFactory`), `fork`, `join`, `joinUntil(Instant)` with
  `TimeoutException`, `shutdown`/`isShutdown`/`close`, `ensureOwnerAndJoined`,
  custom `handleComplete` overrides, `Subtask` (`task`, `state`, `get`,
  `exception`, `Subtask.State` enum), `throwIfFailed` (plain and mapping),
  `result` (plain and mapping), `exception()` `Optional`; built-in policies
  cancel sibling tasks on first failure/success
- Java memory model: `volatile` instance and static fields (including
  reflective and JNI field access) use sequentially consistent 64-bit atomic
  loads/stores. Instance `final` fields use release stores and acquire reads,
  and constructors that declare final fields end with a seq_cst freeze fence so
  writes performed during construction, including writes to objects referenced
  by a final field, are visible after publication. Monitors, `Thread.start/join`,
  class initialization and library `java.util.concurrent` primitives provide
  happens-before; ordinary non-volatile fields remain relaxed loads/stores.
- Concurrency utilities: `Phaser` (registration, arrival, phase waiting and
  termination), `Exchanger` (timed and untimed swaps), `LinkedTransferQueue`
  (queue and transfer operations), `DelayQueue` (delayed elements, timed
  take/poll), `ConcurrentSkipListMap`/`Set` (sorted concurrent operations and
  views), `CopyOnWriteArrayList`/`Set` (snapshot iterators), and
  `ScheduledExecutorService`/`ExecutorCompletionService` with
  `Executors.newScheduledThreadPool`/`newSingleThreadScheduledExecutor`,
  one-shot/fixed-rate/fixed-delay scheduling, cancellation, termination and
  completion-order draining; range views of concurrent sorted maps are
  snapshots
- `java.compiler` / `javax.tools` / `jdk.compiler`: `ToolProvider` system
  `JavaCompiler`/`DocumentationTool`, `JavaCompiler.run`/`getTask` and
  `Main.compile`, `StandardJavaFileManager` locations,
  `getJavaFileObjects*`/`setLocation`/`getLocation` and open/list operations,
  custom `JavaFileObject`/`SimpleJavaFileObject`/`Forwarding*` wrappers and
  `JavaFileManager` output capture, `Diagnostic`/`DiagnosticCollector`/
  `DiagnosticListener` diagnostics, `JavaFileObject.Kind`/
  `StandardLocation`/`Diagnostic.Kind`, and `SourceVersion`. `JavacTask`
  `parse`/`analyze` return parsed compilation units and root model elements.
  Actual compilation and annotation processing use the host `javac` when it is
  installed (including processors supplied through `-processor`/
  `-processorpath`), with an in-process source-compiler fallback that emits
  class files and diagnostics when no host `javac` is available. Native
  `Processor` instances passed to `CompilationTask.setProcessors` execute
  in-process with parsed source elements, `ProcessingEnvironment`/
  `RoundEnvironment`/`Messager`/`Filer` and generated source/class output.
  `AbstractProcessor` annotations and `SupportedAnnotationTypes`/
  `SupportedOptions`/`SupportedSourceVersion` metadata are supported in native
  code too.
- `jdk.javadoc`: in-process `DocumentationTool.run`/`getTask` and custom
  `Doclet` execution (`init`, option processing, `getSupportedSourceVersion`,
  `run`), `Reporter`, `DocletEnvironment`, `DocTrees`/`DocTreePath`/
  `DocTreeScanner`, parsed `DocCommentTree` bodies/block tags, and the
  `Elements`/`TypeElement`/`ExecutableElement`/`VariableElement` model for
  doclet queries; the default doclet emits standard HTML summary/type pages.
- Classpath resources: `Class.getResourceAsStream`/`getResource` (absolute or
  package-relative), `ClassLoader.getSystemClassLoader()` +
  `getResourceAsStream`/`getResource`/`getResources`, custom loader resource
  lookup, embedded at compile time; `java.util.Properties`
  (`load` from a stream, `getProperty`, `setProperty`, `stringPropertyNames`,
  `size`, `isEmpty`, `containsKey`, `get`, `put`, `clear`, contructor with
  defaults); `java.util.ServiceLoader.load` with `META-INF/services` discovery
- JPMS modules: `module-info.class` parsing (module name/flags/version,
  `requires` with transitive/static flags, qualified and unqualified `exports`
  and `opens`, `uses`, `provides`, `ModulePackages` and `ModuleMainClass`);
  `--module-path`, `-m`/`--module`, `--add-modules` (including
  `ALL-MODULE-PATH`), `--add-exports` and `--add-opens`; named and automatic
  modules, module graph resolution and readability, root module discovery from
  modular jars/directories or `module-info.java` sources, and `Class.getModule`.
  `Module`, `ModuleLayer` (boot/empty and custom layers with one/many loaders
  via `Configuration`), `ModuleDescriptor` (requires/exports/opens/uses/provides,
  version, modifiers, packages, `toString`), `ModuleDescriptor.Requires`,
  `Exports`, `Opens`, `Provides`, `Version`, nested modifier enums,
  `Configuration`, `ResolvedModule`, `ModuleReference`, `ModuleFinder`
  (`ofSystem`/`of`/`compose`) and `ModuleLayer.Controller`. `ServiceLoader`
  discovers providers declared with `provides` in resolved modules, supports
  `load(ModuleLayer, Class)`, `load(ModuleLayer, Class, ClassLoader)`,
  `findFirst` and `reload`, filters providers by layer, and enforces the
  calling module's `uses` declarations with `ServiceConfigurationError`.
- Class loading: `ClassLoader` hierarchy (`getSystemClassLoader`,
  `getPlatformClassLoader`, `getParent`, custom subclasses, parent delegation,
  overridable `loadClass`/`loadClass(String,boolean)`/`findClass`/
  `findLoadedClass`/`findResource`/`findResources`/`getResource`/
  `getResourceAsStream`/`getResources`, `defineClass` with class-file validation
  and per-loader duplicate detection), `URLClassLoader` (directory and jar URLs,
  `newInstance`, `getURLs`, `close`) and resource URLs backed by embedded
  classpath files, runtime directories and jars. Compiled classes loaded at
  runtime still resolve against the native image; arbitrary runtime-generated
  bytecode passed to `defineClass` is parsed and executed by the dynamic
  bytecode interpreter.
  Per-loader class semantics: different loaders defining the same compiled class
  get distinct `Class` objects with their own superclass/interface resolution
  and loader-scoped static fields; cross-loader casts fail with
  `ClassCastException`; symbolic method/field references check loader
  constraints and throw `LinkageError` when signature types resolve
  inconsistently. `ClassLoader.registerAsParallelCapable`/
  `isRegisteredAsParallelCapable` are supported and parallel-capable loaders
  use per-name loading gates. `java.lang.Package` supports
  `ClassLoader.definePackage`/`getDefinedPackage`/`getDefinedPackages`,
  `Class.getPackage`/`getPackageName`, sealing metadata and JAR manifest
  `Sealed` enforcement. Signed JARs verify manifest/SF digests and the
  PKCS#7 RSA/ECDSA signer signatures, expose signer X.509 certificate metadata
  through `Class.getSigners`, `CodeSource` and `ProtectionDomain`, and reject
  tampered entries, signature files or signature blocks with
  `SecurityException`. Basic JPMS support covers `Module`,
  `ModuleLayer.boot`/`empty`, `ModuleFinder.of` over exploded directories
  and jars, `Configuration.resolve`, `defineModulesWithOneLoader`/
  `defineModulesWithManyLoaders`, `ModuleDescriptor.name`/`packages`,
  `ModuleReference`/`ResolvedModule`, `Class.getModule` and
  `ClassLoader.getUnnamedModule`.
- `java.util.Random` (`<init>(long)`, `setSeed`, `nextInt`/`nextInt(bound)`/
  `nextLong`/`nextBoolean`/`nextDouble`/`nextFloat`, bit-identical to the JVM
  LCG), `Math.random`; `java.util.Scanner` (`<init>(String/InputStream/File)`,
  `hasNext`/`hasNextLine`, `next`/`nextLine`, typed `nextX`, `useDelimiter`
  with literal delimiters, `close`)
- `sun.misc.Unsafe` and `jdk.internal.misc.Unsafe`: object and raw-address
  primitive/reference get/put (including volatile, acquire/release, opaque and
  ordered forms), compare-and-swap/exchange, atomic get-and-set/add and
  bitwise updates, object/static field offsets and bases, array base offsets
  and index scales, `allocateInstance`, `allocateUninitializedArray`,
  `ensureClassInitialized`/`shouldBeInitialized`, raw `allocateMemory`/
  `reallocateMemory`/`freeMemory`, `setMemory`/`copyMemory`/`copySwapMemory`,
  `throwException`, `park`/`unpark` with a real per-thread permit, load/store/
  full fences, `pageSize`, `addressSize`, `getLoadAverage`,
  `dataCacheLineFlushSize`/`isWritebackEnabled` and the
  `ARRAY_*`/`ADDRESS_SIZE` constants. `copySwapMemory` validates its
  length/element size before touching pointers and handles overlapping regions
  like HotSpot. `defineClass`/`defineClass0` validate the class-file structure
  and requested name; bytes matching a compiled class use the compiled class,
  while other valid class files are defined as runtime classes and interpreted.
  Malformed bytes throw `ClassFormatError` and a mismatched name throws
  `NoClassDefFoundError`.
- JNI: `System.load`/`loadLibrary`/`mapLibraryName` (searching the library
  path and falling back to embedded classpath/jar native library resources
  extracted to temporary files cleaned up at exit), native method dispatch
  through the portable C ABI trampoline (with `JNI_OnLoad`,
  `RegisterNatives`/`UnregisterNatives`, short and long symbol names), the
  standard `JNIEnv` vtable (classes including `DefineClass` with a supplied or
  null loader for compiled-image classes, methods, constructors, fields,
  strings, primitive and object arrays, critical array/string sections,
  local/global/weak references with frame management, reflection ID bridges,
  direct `ByteBuffer`s and monitors), native-to-Java upcalls with virtual dispatch
  and constructor allocation, pending exceptions (`Throw`/`ThrowNew`,
  `ExceptionCheck`, `ExceptionOccurred`, `ExceptionClear`) across native call
  boundaries, and exported invocation API entry points
  (`JNI_CreateJavaVM`/`JNI_GetCreatedJavaVMs`/`JNI_GetDefaultJavaVMInitArgs`).
- Foreign Function & Memory API (`java.lang.foreign`, JDK 21 preview/JDK 22+):
  `Linker`, `SymbolLookup`, `Arena`, `MemorySegment`, `MemorySegment.Scope`,
  `SegmentAllocator`, `FunctionDescriptor`, `Linker.Option`, `MemoryLayout`,
  `ValueLayout`/`AddressLayout` value constants (including unaligned
  variants), `SequenceLayout`/`GroupLayout`/`StructLayout`/`UnionLayout`/
  `PaddingLayout`, and `MemoryLayout.PathElement` factories/path selection.
  Segments support native (`Arena`, `ofAddress`, `reinterpret`), heap
  (`ofArray`, `ofBuffer`) and sentinel (`NULL`) forms with bounds/read-only/
  closed-scope checks, typed `get`/`set` and indexed access, `asSlice`,
  `fill`, `copy`/`copyFrom`, `mismatch`, `toArray`, UTF-8 string helpers and
  `ByteBuffer` bridging. Downcalls go through `jc_abi_call` with scalar,
  address and aggregate arguments/returns and `firstVariadicArg`; upcalls use
  executable trampolines on x86_64 SysV hosts to invoke Java `MethodHandle`s.
  JNI-loaded libraries participate in FFM symbol lookup, heap segment backing
  arrays are GC roots, and closeable arena allocations/upcall closures are
  freed on `close`. Upcall stubs on non-x86_64/SysV targets throw
  `UnsupportedOperationException`; `captureCallState` and layout `varHandle`
  are not implemented.
- JNA (`com.sun.jna` subset): `NativeLibrary.getInstance`/`getProcess`/
  `getFunction`/`getGlobalVariableAddress`, `Function` typed invoke methods,
  `Native.load`/`loadLibrary` interface proxies, `Pointer`/`Memory` native
  memory access, primitive-array read/write, `ByReference`/`NativeLong`
  wrappers, and `Native.POINTER_SIZE`/`LONG_SIZE`/`SIZE_T_SIZE` constants.
  Library loading searches the process, given paths, `java.library.path` and
  loader paths; missing libraries/symbols raise `UnsatisfiedLinkError`,
  `Native.load` proxies answer `Object` methods without symbol lookup, and
  `Memory` validates positive sizes and access bounds. Calls use the portable
  C ABI bridge. JNA callbacks and `Structure` field mapping are not
  implemented.
- JDBC (`java.sql`/`javax.sql`): driver discovery via `ServiceLoader` and
  `jdbc.drivers`, `DriverManager`, SQL exceptions/warnings/chains, JDBC value
  types and enums, `DataSource` and transaction/savepoint contracts. A JNI
  driver can run real queries against SQLite (`TestJDBCSQLite` binds
  `libsqlite3` from a JNI shared library), and the external `sqlite-jdbc` jar
  loads its bundled native library, extracts it to a temporary file, runs
  `DriverManager` prepared queries and removes the temporary files on exit
  (`TestJDBCSQLiteJar`).
- SWT and OpenGL: `org.eclipse.swt.widgets` `Display`/`Shell`/`Label`/`Button`/
  `Text`/`List`/`Canvas`, the common `events` listener/adapter contracts,
  `graphics` `Point`/`Rectangle`/`RGB`/`Color`/`Font`/`Image`/`GC`, layouts,
  event dispatch (`asyncExec`/`syncExec`/`timerExec`, selection/paint/dispose/
  shell callbacks) and `org.eclipse.swt.opengl.GLCanvas`/`GLData` are modeled
  headlessly in `runtime/jc_swt.c`. The LWJGL-style `org.lwjgl.opengl`
  `GL11`/`GL15`/`GL20`/`GL30` surface (fixed-function transforms, textures,
  shader/program objects, buffers and vertex arrays) is modeled in
  `runtime/jc_gl.c`. When a display server is available (and `JC_GUI`/
  `JC_TOOLKIT` is not `portable`/`headless`), `runtime/jc_toolkit.c` additionally
  probes and loads installed SWT/LWJGL shared libraries (or explicit
  `JC_SWT_LIBRARY`/`JC_LWJGL_LIBRARY` paths), creates real OS windows for SWT
  shells and a real X11/GLX window and OpenGL context for `GLCanvas`/LWJGL
  `Display`, and forwards the LWJGL GL surface to platform libGL so real
  shader/state/query calls run beyond the model. Full SWT native widget
  behavior (native GTK widgets, real SWT JNI callbacks) is still modeled; the
  headless fallback remains deterministic (`TestSWTAndOpenGL`; opt-in
  `TestNativeSWTAndLWJGLToolkits`).
- JMX and management: `javax.management` `ObjectName` (canonical/quoted keys,
  wildcard patterns, `compareTo`), `ObjectInstance`, `Attribute`/`AttributeList`,
  `MBeanInfo` and metadata/descriptor classes, `StandardMBean`, `DynamicMBean`,
  `MBeanServer`/`MBeanServerConnection` (register/create/instantiate, attribute
  get/set, invoke, query names/MBeans with `QueryExp`, notification listeners and
  filters, `MBeanRegistration` callbacks), `MBeanServerFactory`, and the
  `Notification`/`NotificationBroadcasterSupport`/`NotificationFilterSupport`
  types. Platform MXBeans via `ManagementFactory`: `RuntimeMXBean`,
  `MemoryMXBean` (`MemoryUsage`, `MemoryType`), `MemoryPoolMXBean`,
  `MemoryManagerMXBean`, `ThreadMXBean`/`ThreadInfo` (thread ids, states, current
  stack trace, CPU-time/contention flags, bounded stack depth, `LockInfo`/
  `MonitorInfo` metadata), `ClassLoadingMXBean`,
  `GarbageCollectorMXBean`, `OperatingSystemMXBean` and `CompilationMXBean`,
  registered in the platform MBeanServer. Heap `MemoryUsage` reports the
  configured initial/maximum limits and live collector totals;
  `HotSpotDiagnosticMXBean` exposes `MaxHeapSize`, `InitialHeapSize`,
  `UseCompressedOops` and `UseCompressedClassPointers` as read-only
  `VMOption`s; the compressed-oops options reflect the selected
  `JC_REF_STRATEGY` reference representation. `MemoryMXBean` and
  `GarbageCollectorMXBean` also act as notification emitters, using
  `MemoryNotificationInfo` threshold/collection notifications and
  `com.sun.management.GcInfo` collection notifications. Open MBean composite
  data (`CompositeData`/`CompositeDataSupport`, `CompositeType`/`OpenType`/
  `SimpleType`) backs `MemoryUsage.from` and `MemoryNotificationInfo.from`.
  Remote API:
  `javax.management.remote` `JMXServiceURL`, `JMXConnectorServerFactory`,
  `JMXConnectorFactory`, `JMXConnectorServer` (`start`/`stop`/`isActive`/
  `toJMXConnector`), protocol provider packages and `RMIConnector`/
  `RMIConnectorServer` over the native RMI transport (registry `/jndi/rmi://`
  service URLs, direct encoded stub URLs, remote MBean queries/attributes/
  operations and notifications). The
  `jdk.management.agent` surface (`Agent`, `AgentConfigurationError`,
  `ConnectorAddressLink` and `sun.management.jmxremote.ConnectorBootstrap`) is
  available for local/remote agent startup and address export.
- `java.lang.Throwable` hierarchy, `AssertionError`

## Not supported

- Parts of `java.util.concurrent`: `get` on failed futures (throws
  `ExecutionException` with the cause's message)
- Parallel streams split stateless pipelines across worker threads;
  stateful stages such as `sorted`, `distinct`, `limit` and `skip` currently
  execute sequentially for deterministic ordering
- `java.nio` selectors, memory mapping, socket channels, `DatagramChannel`,
  `Pipe` and custom/non-zip filesystem providers; native OS watch APIs (the
  default watch service is polling-based and `FileChannel` is over a
  `RandomAccessFile`); ZipFS channel `truncate` is unsupported like HotSpot's
  `ByteArrayChannel`, and ZipFS archives are written with stored entries;
  HTTP servers, SOCKS proxies, HTTPS proxy tunnelling and proxy
  authentication
- Stack traces contain only frames compiled into the program (no JVM runtime
  frames)
- `String` text blocks and `indent`/`transform` are absent (strip/isBlank/repeat/
  lines/chars/codePoints are supported)
- `java.util.zip`: encrypted entries and encrypted ZIP headers are rejected
  with `ZipException` (there is no password API in the standard library);
  `Deflater` supports stored/fixed/dynamic-Huffman output with levels,
  strategies and preset dictionaries, and zip64 counts/offsets are handled
- `java.compiler`: `javax.lang.model` element/type mirrors remain lightweight
  outside native processing/doclet runs; the in-process compiler fallback
  covers a focused Java subset and falls back to host `javac` (when installed)
  for full-language features and external `-processorpath` processors.
  `DocumentationTool` executes Doclets in-process with a parsed declaration/
  comment model and standard HTML output rather than invoking host `javadoc`.
- Virtual threads use continuation-based carrier multiplexing on glibc
  Linux/macOS with per-thread continuation stacks; other platforms retain the
  native-thread fallback. Observable virtual-thread `Thread`/`ThreadLocal`/
  executor semantics and default thread-group behavior follow Java 21
- `java.util.logging`: named resource bundles on `Logger` are loaded lazily
  through `ResourceBundle`; custom handler/formatter/filter classes named only
  in configuration must be on the compiled classpath; `FileHandler` rotation
  triggers at the configured limit after a record is written rather than
  mid-record
- `invokedynamic` bootstraps other than `LambdaMetafactory`,
  `StringConcatFactory`, `ObjectMethods`, `ConstantBootstraps`,
  `SwitchBootstraps` and static bootstrap methods in compiled classes;
  static bootstrap methods returning `CallSite` are linked through the
  MethodHandles runtime, including mutable/volatile call sites, argument
  binding and typed varargs bootstrap arguments. Runtime-generated bytecode
  resolves and executes arbitrary custom static bootstrap methods at runtime
  for both `CONSTANT_Dynamic` entries and `invokedynamic` call sites, using
  the defining class and loader as the lookup context, plus the standard JVM
  bytecode instructions (native methods are not implemented; dynamic method
  handles resolve compiled classes, runtime classes/interfaces and common JDK
  builtins).
  `MethodHandles.Lookup.defineHiddenClass`,
  `defineHiddenClassWithClassData`, `MethodHandles.classData`/`classDataAt`
  and `CONSTANT_Dynamic` (including custom static bootstrap methods) are
  supported
- Reflection beyond the compiled classes: per-loader copies of compiled classes
  still share compiled method bodies; per-loader class copies, static slots,
  reflection metadata, package/module bindings, constant-pool descriptors and
  reflection lookup caches are released when the defining loader is collected,
  `ClassLoadingMXBean` reports unloaded classes, and the Metaspace memory pool
  reports the method area's live bytes. `MethodHandles.Lookup.defineClass`
  defines runtime classes in the lookup class's package;
  `Unsafe.defineClass`/`defineClass0`, `ClassLoader.defineClass` and JNI
  `DefineClass` can define classes from runtime bytes or resolve a class already
  present in the compiled image. Runtime-defined classes are interpreted (not
  JIT-compiled) and use a fixed dynamic method table. Hidden classes support
  `NESTMATE`/`STRONG` options, class data, hidden names and `Class.isHidden`.
  `java.lang.instrument` supports `-javaagent:jar[=options]` startup agents
  with `premain(String)` or `premain(String, Instrumentation)`,
  `ClassFileTransformer` hooks on runtime-defined classes (including hidden
  classes and `ClassLoader.defineClass`/`Unsafe.defineClass`), transformer
  add/remove, `redefineClasses` and `retransformClasses` for dynamic and
  AOT-compiled classes (with class metadata/schema validation that preserves
  fields, methods, modifiers and hierarchy while replacing method bodies and
  debug metadata), loaded-class queries, object-size estimates, and appending
  jar search paths. Hidden classes cannot be redefined; native method prefixes
  and module graph redefinition are no-ops or unsupported.
  Native JVMTI agents load via `-agentpath:path[=opts]` (or build flag
  `-agentpath`) and `-agentlib:name[=opts]` (including `-agentlib:jdwp=...`).
  The JVMTI 1.2 table is ABI-compatible with the JDK header and supports
  capabilities/callbacks, class-file load hooks on runtime-defined and
  AOT-compiled classes, class load/prepare events, breakpoints, method
  entry/exit events, local variables, line tables, loaded-class queries, raw
  monitors and schema-checked redefinition/retransformation of dynamic and AOT
  classes. AOT methods carry bytecode/line/local metadata and call breakpoint
  and method entry/exit hooks when the binary is built with `-agentpath` or
  `-agentlib` (`-agentlib jdwp=...` for a JDWP server); debug builds also scan
  runtime `-agentpath`/`-agentlib` arguments. Normal binaries without native
  agents or JDI leave the debug runtime and metadata unlinked so release layout
  and performance are unchanged. The
  runtime includes a `dt_socket` JDWP server (server/attach, suspend, class
  prepare, breakpoint, method entry/exit, frame locals, object fields and array
  values) and a native `com.sun.jdi` client (`Bootstrap.virtualMachineManager`,
  socket attach/launch/listen connectors, event requests/events, breakpoints,
  stack frames and values). JDI operations whose capability is false
  (`stop`, `popFrames`, `forceEarlyReturn`, `ownedMonitors`,
  `ownedMonitorsAndFrames`, `currentContendedMonitor`, `instances`,
  `constantPool`) throw `UnsupportedOperationException`.
  Signed-JAR verification checks manifest/SF digests and PKCS#7
  RSA/ECDSA signer signatures and extracts signer certificates, but does not
  evaluate certificate trust chains, timestamps or revocation. Automatic
  modules and full modular boot-layer package graphs are not implemented.
  Runtime proxy classes are cached per class loader and ordered interface list
  (no class unloading; the JDK's dynamic proxy module object is not modelled).
  Lookups ignore parameter types for ordinary compiled classes (the first
  same-name method with the right arity wins; proxy-class reflective lookup
  matches parameter types), only loaded classes are visible to `Class.forName`,
  and any method that is only reachable through reflection and needs
  unsupported JDK APIs becomes a stub that throws
  `UnsupportedOperationException` at call time.
- Runtime `ModuleFinder.of(Path...)` uses the module metadata compiled into
  the image rather than parsing module descriptors from arbitrary files at
  runtime, so modules intended for custom layers must be present on the
  `jc build` module path. `ModuleDescriptor.Builder`/`ModuleDescriptor.read`
  are not implemented. Modules are shared with the compiled class image (as
  with class loaders, one class identity per class name); runtime module
  access checks are advisory and reflection access enforcement across modules
  is not yet applied to compiled bytecode.
- Resources are embedded at compile time from the classpath entries given to
  `jc build` for the system loader, and large resources grow the binary.
  `URLClassLoader` can additionally read resources and class bytes from runtime
  directory and jar URLs when the class was compiled into the image.
  `ServiceLoader` providers must be part of the compiled closure (they are
  loaded from the service files automatically).
- Dynamic languages and runtime bytecode generation outside the supported
  class-file/JVM bytecode subset (for example full condy, hidden-class metadata
  and JIT compilation of generated code)
- Full native SWT/LWJGL toolkit widget implementations (only the SWT/OpenGL
  subsets above plus native shared-library probing, native windows and GLX
  forwarding are provided), applets, beancontext integration and GUI BeanInfo
  icons; AWT/Swing/JavaFX have native display peers on X11/XWayland, AppKit and
  Win32, but OpenJFX's own native Glass libraries and AWT's XAWT internals are
  not loaded;
  JNI `ToReflectedMethod`/`ToReflectedField` and direct-buffer entry points;
  native library unloading hooks. `XMLEncoder` writes all settable bean properties
  rather than omitting values equal to constructor defaults, and bean
  introspection sees only compiled application classes (not JDK classes
  without runtime method tables).
- `java.time.ZoneId`/`ZonedDateTime` support fixed offsets and named IANA
  zones with tzdb/DST transitions and gap/overlap resolution, backed by the
  same tzdb data as `TimeZone`/`GregorianCalendar`/`SimpleDateFormat`;
  `ZoneRules`/transition-list APIs are not implemented. `Year` and full
  locale-sensitive number/date formatting outside the listed classes are not
  implemented

## Detecting native compatibility

`jc check [flags] <input>` performs the same input preparation, class loading
and reachability closure as `jc build`, then dry-runs lowering and scans the
reachable bytecode for unsupported dependencies. It reports application/JDK
dependency counts and every unsupported class, method, field or bootstrap with
the method that uses it; `-json` emits the same report as machine-readable JSON.
It exits 0 when fully supported, 1 when unsupported dependencies remain (including
reflection-only methods `jc build` would stub), and 2 for input or javac errors.
`jc check` does not need `llc` or the C runtime.

## Running arbitrary JVM applications

`jc bundle` packages a jar with a trimmed JVM runtime (`jlink`) and a launcher.
That path runs any JVM application, including threads, Swing/SWT, file and
network I/O, reflection and JNI, because the bundled HotSpot executes it. It is
a JVM distribution, not a native binary. `TestBundle` builds and runs one.

A native full JVM-equivalent runtime is out of scope: it would require
reimplementing the JVM, the JDK class library, JNI and the platform GUI/network
stacks.

## JNDI and RMI

`javax.naming`/`javax.naming.directory`/`javax.naming.spi` and
`javax.naming.ldap` are backed by `runtime/jc_naming.c`: contexts,
environments, name trees (`CompositeName`/`CompoundName`/`LdapName`/`Rdn`),
references and object factories, attributes, search controls and the built-in
DNS, LDAP (BER wire client, bind/search/add/delete/modify) and RMI providers.

`java.rmi`/`java.rmi.registry`/`java.rmi.server`/`java.rmi.dgc` are backed by
`runtime/jc_rmi.c`: `Naming`, `LocateRegistry`/`Registry`, exported
`UnicastRemoteObject` objects, TCP registry and remote invocation with
`MarshalledObject`/Java serialization arguments, remote dynamic proxies,
`ObjID`/`UID`/`VMID`/`Lease`/DGC leases, `RMIClassLoader` and RMI socket
factories. The native transport is a jc-native framing protocol rather than
HotSpot JRMP wire interoperability. `TestJndiNamesReferencesAndProviders`
covers JNDI names, references and URL providers, and
`TestJndiRmiProviderAndTransport` covers the RMI registry, remote proxies and
the JNDI RMI provider against HotSpot; the `jdk.naming.dns` and
`jdk.naming.rmi` provider modules are tracked as partial native parity.

## JCA/JCE crypto

`java.security` and `javax.crypto` are backed by the vendored BearSSL C
library (`runtime/bearssl`, MIT) and `runtime/jc_crypto.c`, `jc_keys.c`,
`jc_x509.c`, `jc_keystore.c` and `jc_provider.c`:

- `MessageDigest`: MD5, SHA-1, SHA-224/256/384/512, streaming updates,
  `digest(input)`, output-range `digest`, `clone`, `isEqual`.
- `Mac`: HmacSHA1/224/256/384/512 with update/doFinal/reset.
- `Cipher`: AES ECB/CBC/CTR/GCM (PKCS5Padding/NoPadding, GCM AAD/tag),
  RSA PKCS#1 v1.5 and OAEP, `init` with key/spec/parameters/certificate,
  streaming update/doFinal and output buffers.
- `Signature`: RSA PKCS#1 v1.5 (`MD5/SHA*withRSA`), RSA-PSS
  (`RSASSA-PSS`, `*withRSA/PSS`, `PSSParameterSpec`/MGF1), ECDSA
  (`SHA*withECDSA`) against `KeyFactory`/`KeyPairGenerator` keys.
- `KeyPairGenerator`/`KeyFactory`: RSA and EC (secp256r1/384r1/521r1),
  X.509 SPKI and PKCS#8/SEC1 encodings, RSA public key specs.
- `SecureRandom`, `KeyGenerator` (AES/HMAC), `SecretKeySpec`, IV/GCM/PSS/EC
  parameter specs.
- `KeyStore`: `JKS` (JDK key protector SHA-1 stream cipher and integrity hash)
  and `PKCS#12` (PBES2/PBKDF2/AES-CBC, PKCS#12 MAC, shrouded key bags, cert
  bags with friendlyName/localKeyId/trustedKeyUsage), loading and storing
  JDK-compatible files.
- `CertificateFactory` X.509 PEM/DER and certificate chains;
  `X509Certificate` field/extension getters, validity and RSA/ECDSA signature
  verification; `X500Principal` DN parsing/formatting and canonical equality.
- `Security`/`Provider`: provider list and ordering loaded from the embedded
  JDK 21 `conf/security/java.security` configuration, lookup/filtering,
  services, algorithm sets, and `getProperty`/`setProperty` security
  properties. The default `lib/security/cacerts` PKCS#12 truststore (JDK 21,
  117 trusted roots) is embedded and used by `javax.net.ssl.TrustManagerFactory`
  (`init((KeyStore) null)`, `getTrustManagers`, `X509TrustManager`
  `getAcceptedIssuers`/`checkServerTrusted`/`checkClientTrusted`), including
  chain signature and validity checks against the configured trust anchors.
- The embedded data bundle also includes `conf/security/java.policy`,
  `lib/security/default.policy`, the limited/unlimited crypto policy files,
  `conf/security/java.security`, and the locale/currency/tzdb headers
  (`scripts/gen-data-bundle.sh`). Built-in data files are available through
  `ClassLoader.getSystemResourceAsStream`/`getResourceAsStream` (and `jrt:`
  URLs) at their JDK-style paths, e.g. `lib/security/cacerts` and
  `conf/security/java.security`.

See `testdata/corpus/SecurityCrypto.java` and
`testdata/corpus/SecurityData.java`.

## Legacy security, JAAS and SASL/Kerberos

`runtime/jc_security.c`, `jc_sasl.c` and `jc_sign.c` provide:

- `java.lang.SecurityManager`, `System.get/setSecurityManager`,
  `AccessController` (`doPrivileged` for actions and exception actions,
  privileged exception wrapping, `getContext`/`checkPermission`, access
  contexts), `Policy` (`get/setPolicy`, custom provider dispatch,
  `implies`/`getPermissions`), `Permission`/`BasicPermission`/
  `AllPermission`/`RuntimePermission`/`SecurityPermission`/property/file/socket
  permissions, `PermissionCollection`/`Permissions`, and
  `ProtectionDomain`/`CodeSource`/`CodeSigner`.
- Signed JAR verification: manifest and `.SF` digests (SHA-1/256/384/512),
  PKCS#7 `SignedData` signer info parsing, signed-attribute `messageDigest`
  checks and RSA/ECDSA signature verification against signer certificates,
  with `CodeSource`/`ProtectionDomain` metadata attached to loaded classes.
- JAAS: `Subject` (`doAs`/`doAsPrivileged`/`callAs`/`runAs`, current subject,
  principals and public/private credentials, read-only sets), `LoginContext`,
  `Configuration`, `AppConfigurationEntry`/control flags, `LoginModule`
  dispatch, `LoginException` hierarchy, and the standard `Callback`/
  `CallbackHandler` classes (name, password, text, choice, confirmation, realm,
  authorize and locale/language callbacks).
- SASL: `Sasl.createSaslClient`/`createSaslServer`, factories and mechanism
  listing, PLAIN/CRAM-MD5/ANONYMOUS/EXTERNAL clients and CRAM-MD5 server
  (`AuthorizeCallback`, Name/Password callbacks, CRAM-MD5 challenge/HMAC
  verification), plus `SaslException` and negotiated-property/wrap/unwrap
  handling for the no-security-layer mechanisms.
- Kerberos/GSS: `KerberosPrincipal`, `KerberosKey`, `KerberosTicket`, `KeyTab`
  metadata, `Oid` DER encoding/decoding, `GSSManager`, `GSSName` (Kerberos
  exported names), `GSSContext`/`GSSCredential`/`MessageProp`/
  `ChannelBinding`, the `com.sun.security.jgss` bridge (`GSSUtil`,
  `ExtendedGSSContext`, `ExtendedGSSCredential`, `InquireType`,
  `AuthorizationDataEntry`, `InquireSecContextPermission`). The built-in
  Kerberos provider supports credential creation/inspection, initiator and
  acceptor context establishment with multi-step mutual-auth token exchange,
  channel binding checks, requested context flags, context export/import,
  wrap/unwrap with integrity or AES confidentiality, MIC generation and
  verification, replay/sequence detection, and stream adapters. SASL GSSAPI
  still reports `SaslException` until a SASL GSSAPI handshake is configured.

See `testdata/corpus/SecurityRuntime.java`, `TestLegacySecurityManager` and
`TestSignedJarTamperedSignature`.

## Security model and sandbox assumptions

JC native binaries are ordinary host processes: there is no OS-level sandbox,
seccomp filter, capability dropping or container boundary. A program compiled
with `jc` can open files, spawn processes, open sockets and load libraries with
the privileges of the invoking user unless an in-process security policy is
installed.

The JDK's legacy `SecurityManager`/`AccessController`/`Policy` APIs are
supported as a cooperative compatibility layer, not as an isolation boundary:

- JC permits `System.setSecurityManager` without the JDK's
  `-Djava.security.manager=allow` flag. The default `Policy` grants
  `AllPermission`; install a custom `Policy` before relying on permission
  denials. The bundled policy files are available as data resources, but are
  not parsed into a restricting default policy.
- Runtime checks are wired for system property reads/writes/list-all, core
  `java.io` file stream open/write, `File` delete/mkdir/createNewFile, process
  execution (`Runtime.exec`/`ProcessBuilder`), socket connect/listen/accept,
  `System.exit`/`Runtime.exit`, `System.load`/`loadLibrary`, and class-loader
  creation. Custom `SecurityManager` overrides and `checkPermission` dispatch
  are honored. APIs not listed here (for example some `java.nio.file` paths or
  internal runtime helpers) may bypass these checks; do not use JC's
  `SecurityManager` as the only control for untrusted code.
- Signed JAR verification applies when classes are loaded through
  `URLClassLoader`. Every `.SF`/signature-block pair in the JAR is verified,
  manifest/META-INF digests are checked with exact SHA-1/SHA-256/SHA-384/
  SHA-512 algorithm names, signed attributes/PKCS#7 RSA/ECDSA signatures are
  checked against embedded signer certificates, and all manifest digests for
  the loaded entry must match. Signer certificates are attached to
  `Class.getSigners()` and `CodeSource`. Verification checks integrity only;
  it does not validate a CA chain/truststore, certificate expiry, timestamps or
  revocation, and compile-time classpath JARs are compiled into the binary
  without runtime JAR verification. `JarEntry.getCertificates()`/
  `getCodeSigners()` are not populated.
- `jdk.crypto.cryptoki` provides a host-backed `SunPKCS11` provider
  (`runtime/jc_pkcs11.c`). `SunPKCS11.configure(path)` parses a
  `java.security`-style PKCS#11 config (`name`, `library`, `slot`,
  `slotListIndex`, `tokenLabel`), loads the host PKCS#11 module with
  `dlopen`/`LoadLibrary`, initializes it, selects a token slot, and registers
  the digest/cipher/signature/key/secure-random services advertised by the
  token's mechanism list. The `sun.security.pkcs11.wrapper` surface
  (`PKCS11`, `PKCS11Constants`, `CK_ATTRIBUTE`, `CK_MECHANISM`, token/slot/
  session/mechanism info and `PKCS11Exception`) exposes host-backed token,
  session, object/key lookup and generation, cipher, digest, signature and
  verify calls. JCA operations selected through a `SunPKCS11` provider execute
  on JC's embedded BearSSL engine rather than token-resident key handles; the
  wrapper calls are the direct host-token path.
- Provider configuration is loaded from the embedded JDK 21
  `conf/security/java.security` provider list. `Security.getProviders`,
  `getProvider`, filtered `getProviders`, `getAlgorithms`, `get/setProperty`,
  `addProvider`, `insertProviderAt` and `removeProvider` manage an ordered
  provider registry; `Provider` constructors/properties/services can be used
  for custom provider metadata. Cryptographic operations execute JC's built-in
  implementations rather than loading third-party provider classes, and
  `getInstance(alg, provider)` validates provider names and registered
  services with JDK-style exceptions.

## XML stack

`java.xml` has a native implementation (`runtime/jc_xml.c`) covering:

- DOM: namespace-aware and plain parsing, document/element/attribute/text/
  comment/CDATA/PI nodes, tree mutation and serialization via Transformer.
- SAX: `SAXParserFactory`/`SAXParser`/`XMLReader` with ContentHandler,
  ErrorHandler, EntityResolver, DTDHandler and LexicalHandler callbacks.
- StAX: `XMLStreamReader` event traversal and `XMLStreamWriter` output.
- XPath 1.0 expressions over DOM nodes (paths, predicates, standard functions,
  namespace contexts and variable resolvers).
- XSLT subset: templates, apply-templates, value-of, for-each, if/choose,
  attribute/copy/copy-of and output properties.
- Schema validation for common XSD element/attribute/sequence/simple-type
  declarations including patterns, enumerations and numeric ranges.
- `javax.xml.crypto` DOM XMLSignatures with SHA-1/SHA-256 digests,
  HMAC-SHA1/HMAC-SHA256 signature methods, enveloped transform and KeyInfo.

See `testdata/corpus/XmlStack.java` and `testdata/corpus/XmlCrypto.java`.

## Production status

The runtime is also installed as a static archive (see README), so generated
objects can be linked with a prebuilt `libjc.a`.

The class-file parser is fuzzed (`make fuzz`); malformed input is reported as
an error rather than a panic. Random Java programs are generated and diffed
against HotSpot (`make diff-fuzz`), and repeated builds from different source
and output paths must produce byte-identical IR and binaries.

Popular library/application coverage and the remaining native gaps are tracked
in [docs/check-report.md](check-report.md).

The public differential conformance suite lives in
`testdata/conformance/public-suite.tsv` and runs with `make conformance`;
`scripts/run-jck.sh` is the license-gated adapter for exported official JCK
tests. The interim native report is [docs/conformance-report.md](conformance-report.md)
(public suite PASS on x86_64 Linux; official JCK blocked/not run, not a JCK
pass). See [docs/conformance.md](conformance.md).

The repository ships tests, CI and reproducible proofs. The T2 dynamic programs
release gate (`Class.forName`, `ServiceLoader`, runtime annotations, proxies,
bytecode generation, plugins) is `make tier2`; see
[docs/proofs.md](proofs.md#t2-dynamic-programs-tier). The T3 native ecosystem
release gate (JNI, JNA, JDBC drivers, headless SWT/OpenGL) is `make tier3`; see
[docs/proofs.md](proofs.md#t3-native-ecosystem-tier). The T4 GUI and servers
release gate (headless AWT/Swing/JavaFX, Java2D/ImageIO/clipboard/print,
`com.sun.net.httpserver` HTTP/HTTPS, Netty-style NIO and servlet-style samples,
plus real Netty echo and Tomcat Servlet API jar apps) is `make tier4`; see
[docs/proofs.md](proofs.md#t4-gui-and-servers-tier). Use `jc build` for
programs inside the documented surface; use `jc bundle` when a full JVM is
required, for example plugin jars that must be discovered at runtime outside
the compiled closure. [docs/plan.md](plan.md) describes the work needed to
shrink the remaining gap (tiers T0–T5, workstreams W1–W11).

## Attach API and diagnostics

`jdk.attach` provides a native `com.sun.tools.attach` client and provider
(`VirtualMachine.attach/list/providers`, descriptor/provider metadata,
`loadAgent`/`loadAgentLibrary`/`loadAgentPath`, properties and management
agent entry points). Every native jc process runs a local attach listener on
a per-process UNIX socket (under `$JC_ATTACH_DIR` or the platform temp dir).
The same protocol backs `jc jcmd`, `jc jmap` (`-histo`, `-heap`), `jc jstack`,
`jc jstat` (`-gc`, `-gcutil`, `-class`, `-compiler`) and `jc jps`, including
`Thread.print` text dumps, `GC.class_histogram` heap histograms,
`GC.heap_info` summaries and `GC.heap_dump` HPROF (1.0.2) heap dumps. `jc jmap
-dump[:live][,format=b],file=<file>` and `HotSpotDiagnosticMXBean.dumpHeap` use
the same writer; HPROF files carry UTF8/LOAD_CLASS records, class dumps,
instances, object and primitive arrays, roots and strings. Java agents are loaded from their JAR manifest
`Agent-Class` via the runtime class loader; attach-time retransformation and
redefinition support both runtime-defined and schema-compatible AOT classes.

Native binaries also accept HotSpot-style runtime diagnostics flags on the
command line before program arguments and through `JC_OPTS` /
`JAVA_TOOL_OPTIONS`; `jc build` and `jc run` bake flags in as defaults.
`-Xmx`/`-Xms`, `-XX:MaxHeapSize`, `-XX:InitialHeapSize` and
`-XX:+/-UseCompressedOops` configure the heap and reference strategy and are
reported by `Runtime`/MXBeans and `RuntimeMXBean.getInputArguments()`.
`-XX:+PrintGC`, `-XX:+PrintGCDetails`, `-XX:+PrintGCTimeStamps` and
`-Xlog:gc[:file=<path>]` hook Boehm collection events and log collections to
stderr and an optional file. `-XX:+HeapDumpOnOutOfMemoryError` with
`-XX:HeapDumpPath` writes an HPROF dump on the first OOM,
`-XX:OnOutOfMemoryError=<command>` runs a command, and
`-XX:+CrashOnOutOfMemoryError` aborts with a crash report. Fatal signals
(`SIGSEGV`, `SIGBUS`, `SIGILL`, `SIGFPE`, `SIGABRT`) write a HotSpot-style
report to stderr and `-XX:ErrorFile` (default `hs_err_pid<pid>.log`) with the
crashing Java frames and a symbolized native backtrace; the process then
terminates by the original signal. Default
uncaught exceptions print the full frame stack, causes and suppressed
exceptions to stderr.
