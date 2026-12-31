# Popular JAR Compatibility Report

Date: 2026-12-16

`jc check` was run against a matrix of widely used Java libraries and large
applications to produce an implementation priority list. Raw JSON reports are
written to `build/check-report/` (ignored by git) by
`scripts/check-popular-jars.sh`; the driver sources live in
`scripts/check-drivers/`.

## Execution plan

1. Pin a representative corpus of popular JARs/applications and optional
   transitive dependencies, with one Java driver per library and the real main
   class for executable applications (Elasticsearch).
2. Build `jc`, compile each driver with `javac`, and run
   `jc check -json -release <n> -cp <jars> <driver.java>` (or `-main` for a JAR).
3. Save JSON, stderr and exit status per artifact, then deduplicate unsupported
   methods, fields and classes across artifacts.
4. Rank gaps by artifact coverage and reference count, grouping by package and
   separating check/compiler blockers from missing runtime surface.
5. Record reproducible commands and limitations in this report.

Status: all steps executed. `jc check` produced reports for 12 of 17 targeted
artifacts; 3 artifacts crashed the compiler with a nil pointer in
`EmitLambdaBody` and 2 aborted during class loading on optional Android/Kotlin
dependencies. None of the 12 successful reports was fully supported or buildable.

P0 follow-up: the five blockers below have been fixed. Re-running the affected
probes (`Log4jProbe`, `Log4jApiProbe`, `JUnitProbe`, `OkHttpProbe`,
`SpringProbe`, `LuceneProbe`, `GuavaProbe`, `GsonProbe`, `SQLiteProbe`,
`NettyProbe`, `H2Probe`) now completes `jc check` with exit 1 (unsupported
dependencies) instead of compiler panics or class-loading aborts. Lambda call
sites no longer collide across methods, JDK platform namespaces and missing
optional third-party classes are reported as unsupported dependencies, the
listed JDK interface hierarchies are understood by the verifier, and JDK XML
helpers are no longer lowered as user bytecode. The tables below preserve the
original baseline run for comparison.

Reproduce with:

```sh
scripts/check-popular-jars.sh
# or select artifacts / skip the 412 MB Elasticsearch download:
scripts/check-popular-jars.sh GuavaProbe JUnitApiProbe
JC_CHECK_SKIP_ES=1 scripts/check-popular-jars.sh
```

## Corpus and results

Successful `jc check` runs (exit 1 means unsupported dependencies found):

| Artifact | Probe / entry | App classes | JDK classes | Missing methods (unique) | Missing fields (unique) | Missing classes (unique) | Issues |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| commons-lang3 3.12.0 | `CommonsLangProbe` | 101 | 213 | 81 | 8 | 17 | 159 |
| Guava 33.0.0-jre | `GuavaProbe` | 804 | 214 | 148 | 2 | 45 | 0 |
| Jackson 2.17.1 | `JacksonProbe` | 998 | 411 | 94 | 0 | 51 | 226 |
| Gson 2.10.1 | `GsonProbe` | 214 | 242 | 43 | 0 | 28 | 0 |
| Netty 4.1.108.Final | `NettyProbe` | 3982 | 641 | 567 | 33 | 207 | 0 |
| JUnit Jupiter API 5.10.2 | `JUnitApiProbe` | 70 | 222 | 8 | 0 | 2 | 9 |
| sqlite-jdbc 3.45.3.0 | `SQLiteProbe` | 157 | 354 | 89 | 4 | 36 | 0 |
| Lucene core 9.9.2 | `LuceneProbe` | 2272 | 418 | 326 | 13 | 68 | 0 |
| H2 2.2.224 | `H2Probe` | 1398 | 553 | 446 | 20 | 134 | 0 |
| Groovy 4.0.21 | `GroovyProbe` | 2346 | 538 | 498 | 23 | 127 | 0 |
| Kotlin stdlib 2.0.0 | `KotlinProbe` | 628 | 240 | 146 | 3 | 18 | 434 |
| Elasticsearch 8.13.4 | `org.elasticsearch.bootstrap.Elasticsearch` | 12750 | 783 | 1198 | 78 | 304 | 0 |

Blocked or crashed runs:

| Artifact | Probe / entry | Exit | Result |
| --- | --- | ---: | --- |
| Log4j core+API 2.23.1 | `Log4jProbe` | 2 | panic in `World.EmitLambdaBody` (`internal/compile/lambda.go:139`) |
| Log4j API 2.23.1 | `Log4jApiProbe` | 2 | same `EmitLambdaBody` panic |
| JUnit 5.10.2 engine/launcher | `JUnitProbe` | 2 | same `EmitLambdaBody` panic |
| OkHttp 4.12.0 | `OkHttpProbe` | 2 | `class not found: android/security/NetworkSecurityPolicy` |
| Spring Framework 6.1.8 context | `SpringProbe` | 2 | `class not found: kotlinx/coroutines/reactive/ReactiveFlowKt` after loading optional Kotlin/Reactor/Groovy CRAC EJB logging jars |

Notes on classpaths: probes include the library jars plus the optional jars
needed by the library's referenced classes (for example Netty's optional
Log4j/OSGi/Jansi/BlockHound/Disruptor jars and Spring's optional Kotlin/Groovy/
Reactor/Jakarta/Log4j/SLF4J jars). `xml-apis-1.4.01.jar` is on the classpath
for Jackson/Lucene/H2/Groovy/Elasticsearch because `jc` currently treats
`org/w3c/dom/*` and `org/xml/sax/*` as non-JDK classes and fails loading
without them. Elasticsearch is checked from its real main class with
`lib/*.jar` (38 jars) plus XML APIs, Disruptor, OSGi and Jansi.

## Check/compiler blockers (P0)

These stop `jc check` itself or cause verifier failures before the missing
runtime surface can be measured. Fix these first; otherwise large JARs cannot
produce trustworthy reports or build.

| Priority | Blocker | Evidence |
| --- | --- | --- |
| P0.1 | `EmitLambdaBody` nil-pointer panic during `check` lowering | Log4j core, Log4j API and JUnit engine probes all crash at `internal/compile/lambda.go:139` through `World.Compile` -> `Check` |
| P0.2 | Standard JDK platform packages `org/w3c/dom/*` and `org/xml/sax/*` are not recognized as JDK classes | Jackson, Spring, Lucene, H2, Groovy and Elasticsearch abort with `class not found` unless `xml-apis` is added |
| P0.3 | Missing classes abort the whole check instead of being reported as dependencies | OkHttp aborts on `android/security/NetworkSecurityPolicy`; Spring aborts on optional Kotlin coroutine classes; same for optional Log4j/Netty/Jansi/Reactor classes before they are added |
| P0.4 | Core JDK interfaces are opaque stubs without interface/herarchy metadata, causing return-type verifier failures | Guava: `ImmutableSortedMap` not assignable to `java/util/SortedMap`; Gson: `ParameterizedTypeImpl` not assignable to `java/lang/reflect/Type`; Netty: `ScheduledFutureTask` not assignable to `java/lang/Runnable`; SQLite/H2: `JdbcClob`/`SqliteClob` not assignable to `java/sql/Clob` |
| P0.5 | Legacy `jsr`/`ret` in JDK XML internals reaches lowering | Lucene error: `javax/xml/parsers/FactoryFinder.findJarServiceProvider ... jsr/ret legacy subroutines are not supported` |

## Missing JDK surface (P1)

Highest-leverage methods sorted by number of artifacts needing them and total
references across the 12 successful reports:

| Artifacts | Refs | Missing method |
| ---: | ---: | --- |
| 11 | 981 | `java/lang/Enum.valueOf(Ljava/lang/Class;Ljava/lang/String;)Ljava/lang/Enum;` |
| 10 | 77 | `java/lang/StringBuilder.append(Ljava/lang/CharSequence;II)Ljava/lang/StringBuilder;` |
| 10 | 109 | `java/util/Arrays.equals([Ljava/lang/Object;[Ljava/lang/Object;)Z` |
| 9 | 78 | `java/lang/Class.cast(Ljava/lang/Object;)Ljava/lang/Object;` |
| 9 | 55 | `java/lang/String.getChars(II[CI)V` |
| 9 | 67 | `java/lang/System.identityHashCode(Ljava/lang/Object;)I` |
| 9 | 66 | `java/util/Collections.addAll(Ljava/util/Collection;[Ljava/lang/Object;)Z` |
| 9 | 32 | `java/util/AbstractSet.<init>()V` |
| 9 | 99 | `java/util/Arrays.hashCode([Ljava/lang/Object;)I` |
| 8 | 41 | `java/lang/Character.isHighSurrogate(C)Z` |
| 8 | 18 | `java/lang/Character.isLowSurrogate(C)Z` |
| 8 | 61 | `java/lang/StringBuffer.append(C)Ljava/lang/StringBuffer;` |
| 8 | 239 | `java/lang/StringBuffer.append(Ljava/lang/String;)Ljava/lang/StringBuffer;` |
| 8 | 48 | `java/text/ParseException.<init>(Ljava/lang/String;I)V` |
| 8 | 46 | `java/lang/Integer.numberOfLeadingZeros(I)I` |
| 8 | 47 | `java/util/AbstractList.<init>()V` |
| 8 | 119 | `java/util/Collections.singleton(Ljava/lang/Object;)Ljava/util/Set;` |
| 8 | 56 | `java/util/Collections.singletonMap(Ljava/lang/Object;Ljava/lang/Object;)Ljava/util/Map;` |
| 8 | 63 | `java/lang/ClassLoader.loadClass(Ljava/lang/String;)Ljava/lang/Class;` |
| 8 | 166 | `java/security/AccessController.doPrivileged(Ljava/security/PrivilegedAction;)Ljava/lang/Object;` |
| 7 | 11 | `java/lang/Byte.parseByte(Ljava/lang/String;)B` |
| 7 | 27 | `java/lang/StringBuffer.<init>(I)V` |
| 7 | 24 | `java/lang/StringBuffer.append(I)Ljava/lang/StringBuffer;` |
| 7 | 18 | `java/util/Arrays.fill([IIII)V` |
| 7 | 32 | `java/util/AbstractCollection.<init>()V` |
| 6 | 31 | `java/lang/Class.getCanonicalName()Ljava/lang/String;` |
| 6 | 7 | `java/lang/Short.parseShort(Ljava/lang/String;)S` |
| 6 | 13 | `java/lang/String.codePointCount(II)I` |
| 6 | 17 | `java/lang/String.lastIndexOf(II)I` |
| 6 | 8 | `java/lang/String.lastIndexOf(Ljava/lang/String;I)I` |
| 6 | 14 | `java/lang/String.regionMatches(ZILjava/lang/String;II)Z` |
| 6 | 57 | `java/lang/StringBuffer.append(Ljava/lang/Object;)Ljava/lang/StringBuffer;` |
| 6 | 22 | `java/lang/StringBuffer.length()I` |
| 6 | 23 | `java/lang/reflect/InvocationTargetException.getCause()Ljava/lang/Throwable;` |
| 6 | 34 | `java/util/Objects.hashCode(Ljava/lang/Object;)I` |

Additional high-volume gaps per package (unique missing methods per artifact,
summed):

| Unique missing methods | Package |
| ---: | --- |
| 869 | `java/lang` |
| 737 | `java/util` |
| 169 | `java/util/concurrent` |
| 147 | `java/lang/invoke` |
| 133 | `java/security` |
| 132 | `java/util/concurrent/atomic` |
| 111 | `java/nio` |
| 110 | `java/sql` |
| 79 | `java/text` |
| 76 | `java/time` |
| 67 | `java/util/stream` |
| 66 | `java/lang/reflect` |
| 64 | `java/lang/management` |
| 51 | `java/io` |
| 50 | `java/nio/file` |
| 48 | `java/util/logging` |
| 45 | `javax/net/ssl` |
| 41 | `java/time/format` |
| 41 | `java/time/temporal` |
| 29 | `java/net` |
| 29 | `java/lang/module` |
| 28 | `java/nio/channels` |
| 22 | `org/apache/lucene/codecs` |
| 21 | `java/beans` |

## Prioritized implementation backlog

### P0: make checks and verification trustworthy

1. Fix the `EmitLambdaBody` panic on lambdas whose generated body is missing a
   target (Log4j/API, JUnit engine).
2. Add `org/w3c/dom`, `org/xml/sax`, `org/ietf/jgss` (and other standard JDK
   exported namespaces) to JDK class recognition; report unsupported
   `java.xml` APIs instead of aborting. Consider continuing past optional
   third-party classes and reporting them as missing dependencies.
3. Add interface/type metadata for core JDK abstractions used in signatures and
   checked casts (`java/util/SortedMap`, `NavigableMap`, `NavigableSet`,
   `ListIterator`, `RandomAccess`, `java/lang/reflect/Type`, `ParameterizedType`,
   `Member`, `java/io/DataInput`, `DataOutput`, `Closeable`, `Flushable`,
   `java/util/concurrent/ConcurrentMap`, `java/lang/Appendable`, `Readable`).
   This unblocks Guava/Gson/Netty type verification and turns class-level noise
   into real method gaps.
4. Avoid `jsr`/`ret` failure for JDK XML helper classes or treat them as
   provider plumbing; current Lucene failure is in `javax/xml/parsers`.

### P1: core language and collections breadth (all artifacts)

1. `Enum.valueOf(Class,String)` and `Class.getEnumConstants()` (highest
   cross-artifact reference count; used by every enum switch/deserializer).
2. Complete `StringBuffer` and remaining `StringBuilder` overloads
   (`append(char/CharSequence,int,int/Object)`, constructors, `length`,
   `getChars`), plus `String.getChars`, `codePointCount`, `regionMatches`,
   `lastIndexOf` overloads, `compareToIgnoreCase`, `CASE_INSENSITIVE_ORDER`.
3. Complete `Arrays` (`equals`, `hashCode`, `fill`, `copyOf`/ranges, `sort`
   per primitive/reference type, `binarySearch`, `deepToString`, `toString`
   variants) and `Collections` (`addAll`, `singleton`, `singletonMap`,
   `emptyIterator`, `emptyList/Set/Map`, `unmodifiable/synchronized` wrappers).
4. Add missing abstract collection bases and list/set helpers
   (`AbstractCollection`, `AbstractList`, `AbstractSet` constructors,
   `ArrayList.toArray`, `LinkedHashSet(int)`, `StringJoiner`, `UUID`,
   `StringTokenizer`, `Stack`, `BitSet`/queue remainder).
5. Complete character/boxed helpers: surrogate checks, `Character` case/digit/
   code point helpers, `Integer`/`Long` unsigned and bit operations,
   `Byte.parseByte`, `Short.parseShort`, `Integer.decode`, `signum`,
   `rotateLeft`, `bitCount`, `highestOneBit`, `Long.toString(long,int)`.
6. Add `System.identityHashCode`, `System.lineSeparator`,
   `System.getSecurityManager`, `Class.cast`, `getCanonicalName`,
   `ClassLoader.loadClass`, `Class.forName` completeness, `Objects.hashCode/
   checkIndex`, `Optional.map/filter`, `Function.identity`, `Objects.requireNonNull`
   overloads, and `java/io/UncheckedIOException`/`CharConversionException`.
7. Fill `java.text` basics (`ParseException`, `ParsePosition`, `DateFormat`
   setters/parse, `SimpleDateFormat.toPattern`), `java.util.logging`
   (`Logger`/`Level`/`Handler` surface), and `java.time` enum constants and
   temporal fields (`ChronoField`, `Instant/LocalDate.MIN/MAX`, `ZoneId.SHORT_IDS`).

### P2: runtime/platform packages required by real libraries

1. `java.sql` (JDBC core, exceptions, `Clob`/`ResultSet`/`Statement`/`Connection`):
   required by sqlite-jdbc and H2; also resolves their verifier errors.
2. `java/util/concurrent` and atomics: `ConcurrentHashMap(int,float,int)`,
   `ConcurrentMap`, `CopyOnWriteArrayList`, `AtomicReferenceArray`,
   `AtomicLongArray`, `AtomicReferenceFieldUpdater`, `ThreadLocalRandom`,
   `LongAdder`, cancellation/timeouts.
3. `java/util/stream` remainder: `Stream.concat`, `StreamSupport`,
   `Collectors.toMap`, primitive `LongStream`/`DoubleStream`, laziness and
   terminal operations.
4. `java/nio` and `java/nio/file`: `ByteBuffer.duplicate/hasArray`, `IntBuffer`,
   `Channels`, `FileSystemProvider`/`FileSystemNotFoundException` hooks.
5. Reflection/class loading and `java/lang/invoke`: `InvocationTargetException`
   target/cause accessors, `AccessibleObject.setAccessible`, `Member`,
   `MethodHandle`/`MethodType`/`VarHandle`/`MethodHandles.Lookup`, `ServiceLoader`
   error types.
6. Security/logging: `AccessController.doPrivileged`, `PrivilegedAction`,
   `PrivilegedActionException`, `SecurityManager`, `MessageDigest`/`NoSuchAlgorithmException`,
   `javax.net.ssl` trust/SSL context surface (Netty/Elasticsearch).
7. Management/module/beans/service APIs referenced by large apps:
   `java/lang/management`, `java/lang/module`, `java/beans`,
   `ServiceConfigurationError`, `Package` metadata.
8. `java.xml` parser/SAX/DOM implementation (not just opaque stubs), including
   `javax/xml/parsers` factory lookup path.

### P3: large-application and native ecosystem

1. Elasticsearch-specific high-frequency gaps beyond core breadth:
   `java/util/Map.of`/`List.of`/`copyOf`, `Optional.map`, `Arrays.equals/hashCode`,
   `UncheckedIOException`, `java/lang/invoke`, `java/util/concurrent`,
   `java/util/logging`, `ChronoField` constants, `org/elasticsearch` internal
   compilation/reflection helpers, and JNA/native hooks.
2. Netty/Groovy/H2/Lucene ecosystem gaps: JNA (`com/sun/jna`), OSGi, logging
   bridges, class loader/resource loading, Lucene codec/internal APIs,
   Groovy meta-class/runtime APIs, H2 JDBC/JTS integration.
3. Optional dependency policy: make `jc check` report missing external classes
   as unsupported dependencies instead of exiting 2, so frameworks with optional
   Android/OSGi/Reactor/Log4j integrations remain checkable.
4. Native/JNI/JNA, TLS/JSSE and full XML parser support after the core packages
   above; `jc bundle` remains the escape hatch until then.

## Noise and limitations

`jc check` is reachability-based from a driver's main class, so each row covers
the APIs exercised by that probe and the classes reachable from them, not every
method in the JAR. This is why a few rows have small missing-method counts
(notably JUnit API) despite large JARs.

Class-level entries in the JSON are noisier than method/field entries. The
checker marks opaque JDK runtime stubs as unsupported even when every called
method is intrinsic-backed; for example, `testdata/corpus/CollectionsText.java`
is reported `not fully supported` only because it references
`java/util/Comparator` as an interface (`buildable: true`), while
`ComparatorChain.java` is fully supported. `java/util/Arrays`, `Collections`,
`Objects`, `Comparator` and several collection interfaces therefore dominate
the raw class-level counts. Deduplicate and prioritize method/field gaps first;
class-level entries become reliable once P0.3/P0.4 add interface metadata and
the checker recognizes intrinsic-backed stubs.

`Buildable` is also conservative for probes that fail verification before
lowering (for example Guava/Gson/SQLite/H2 return-type errors). Fixing the
verifier/interface metadata P0 items is a prerequisite for re-running the
matrix and expecting builds to reach `jc build` runtime stubs.

## Raw report locations

- `scripts/check-popular-jars.sh` - pinned download and check runner.
- `scripts/check-drivers/*.java` - probe programs for each library.
- `build/check-report/<Probe>.json` - full `CheckResult` JSON.
- `build/check-report/<Probe>.err` - stderr (includes panics and load errors).
- `build/check-report/<Probe>.status` - exit code (`0` supported, `1`
  unsupported dependencies, `2` input/compiler crash).

## Follow-up implementation status

The P0 trust issues were addressed: synthetic lambda classes now include the
enclosing method in their name (fixing same-PC collisions such as the Log4j and
JUnit engine panic), missing optional classes are reported under `jc check`
instead of aborting loading, JDK XML namespaces and core interface hierarchies
are recognized, legacy `jsr`/`ret` subroutines are verified and lowered, and
key JDK interfaces expose method/type metadata. The P1 core surface was extended
(Enum reflection, String/StringBuilder/StringBuffer, boxed helpers, Arrays/
Collections, Optional/Objects, ParseException/ParsePosition/DateFormat,
java.util.logging, java.time temporal constants, Class/System/AccessController
and atomic arrays). `jc bundle` remains the escape hatch for P2/P3 platform and
native gaps.

## Second-wave re-run (card #210)

Re-ran the fast probe set after the `CONSTANT_MethodHandle` validation fix
(Java 8+ interface static/special method handles), expanded probes with the
optional annotation/Kotlin jars they reference, and added the second
compatibility wave (range array compare/equals/mismatch, buffer views,
collection default-method metadata, boxed/math/time helpers, reflection and
exception helpers, XML datatype and channel bridges).

| Artifact | Probe | Exit | Supported | Buildable | Missing methods | Missing fields | Missing classes | Issues |
| --- | --- | ---: | --- | --- | ---: | ---: | ---: | ---: |
| commons-lang3 3.12.0 | `CommonsLangProbe` | 0 | yes | yes | 0 | 0 | 0 | 0 |
| Gson 2.10.1 | `GsonProbe` | 0 | yes | yes | 0 | 0 | 0 | 0 |
| Guava 33.0.0-jre | `GuavaProbe` | 0 | yes | yes | 0 | 0 | 0 | 0 |
| Jackson 2.17.1 | `JacksonProbe` | 0 | yes | yes | 0 | 0 | 0 | 0 |
| sqlite-jdbc 3.45.3.0 | `SQLiteProbe` | 0 | yes | yes | 0 | 0 | 0 | 0 |
| Log4j API 2.23.1 | `Log4jApiProbe` | 1 | no | no | 2 | 0 | 16 | 2 |
| junit-jupiter-api 5.10.2 | `JUnitApiProbe` | 1 | no | no | 36 | 8 | 42 | 40 |
| junit-jupiter 5.10.2 | `JUnitProbe` | 1 | no | no | 47 | 11 | 42 | 53 |
| Lucene core 9.9.2 | `LuceneProbe` | 1 | no | no | 33 | 18 | 15 | 45 |
| H2 2.2.224 | `H2Probe` | 1 | no | no | 192 | 40 | 147 | 124 |
| Kotlin stdlib 2.0.0 | `KotlinProbe` | 1 | no | no | 35 | 8 | 29 | 38 |
| OkHttp 4.12.0 | `OkHttpProbe` | 1 | no | no | 93 | 8 | 98 | 82 |
| Log4j core+API 2.23.1 | `Log4jProbe` | 1 | no | no | 246 | 27 | 238 | 151 |

`Elasticsearch` (large distribution download), `NettyProbe`, `GroovyProbe`
and `SpringProbe` were not completed in the final fast pass; Netty/Groovy are
large graphs in this environment and the earlier Spring run remained
unsupported (12,597 app classes, hundreds/1,000+ gaps) after the classfile
fix. `jc bundle` remains the escape hatch for those remaining native/platform
and optional ecosystem surfaces.

New corpus coverage: `testdata/corpus/CompatSurface2.java` exercises the
second-wave surface and passes `jc check -release 21` as fully supported and
buildable.

## Third-wave full re-run and native app follow-up (2026-12-30)

Re-ran the pinned popular-JAR matrix on Linux x86_64 at base commit `d2ecdf4`
with Go 1.27.5 and Temurin JDK 21.0.13.1, using
`JC_CHECK_TIMEOUT=600` (or `300` where noted) so large graphs are reported as
timeouts instead of hanging the runner. The Elasticsearch download now picks
the host archive instead of hard-coding `darwin-aarch64`, and `run_es` passes
`--module-path` so modular distributions resolve; `jc` also reads
`META-INF/versions/9/module-info.class` from multi-release jars (added with a
unit test in `internal/compile/module_jar_test.go`).

Completed `jc check` reports:

| Artifact | Probe / entry | Exit | Supported | Buildable | App / JDK classes | Missing methods | Missing fields | Missing classes | Issues |
| --- | --- | ---: | --- | --- | --- | ---: | ---: | ---: | ---: |
| commons-lang3 3.12.0 | `CommonsLangProbe` | 0 | yes | yes | 101 / 301 | 0 | 0 | 0 | 0 |
| Guava 33.0.0-jre | `GuavaProbe` | 0 | yes | yes | 821 / 356 | 0 | 0 | 0 | 0 |
| Jackson 2.17.1 | `JacksonProbe` | 0 | yes | yes | 1070 / 1021 | 0 | 0 | 0 | 0 |
| Gson 2.10.1 | `GsonProbe` | 0 | yes | yes | 214 / 359 | 0 | 0 | 0 | 0 |
| sqlite-jdbc 3.45.3.0 | `SQLiteProbe` | 0 | yes | yes | 175 / 678 | 0 | 0 | 0 | 0 |
| Log4j API 2.23.1 | `Log4jApiProbe` | 1 | no | no | 363 / 675 | 2 | 0 | 16 | 2 |
| Log4j core+API 2.23.1 | `Log4jProbe` | 1 | no | no | 1751 / 1307 | 238 | 27 | 231 | 143 |
| junit-jupiter-api 5.10.2 | `JUnitApiProbe` | 1 | no | no | 1275 / 638 | 36 | 8 | 42 | 40 |
| junit-jupiter 5.10.2 | `JUnitProbe` | 1 | no | no | 1654 / 732 | 47 | 11 | 42 | 53 |
| Lucene core 9.9.2 | `LuceneProbe` | 1 | no | no | 2987 / 1046 | 31 | 18 | 14 | 43 |
| H2 2.2.224 | `H2Probe` | 1 | no | no | 1871 / 1783 | 192 | 40 | 147 | 124 |
| Kotlin stdlib 2.0.0 | `KotlinProbe` | 1 | no | no | 1043 / 544 | 35 | 8 | 29 | 38 |
| OkHttp 4.12.0 | `OkHttpProbe` | 1 | no | no | 3105 / 777 | 92 | 8 | 98 | 81 |

Timed out (empty JSON; exit 124):

| Artifact | Probe / entry | Timeout | Note |
| --- | --- | ---: | --- |
| Netty 4.1.108.Final | `NettyProbe` | 600s | Dense optional-jar graph; did not complete even after the classfile fixes |
| Groovy 4.0.21 | `GroovyProbe` | 300s | Large dynamic/runtime graph |
| Spring Framework 6.1.8 context | `SpringProbe` | 300s | Large optional-integration graph |
| Elasticsearch 8.13.4 | `org.elasticsearch.bootstrap.Elasticsearch` | 300s | Module graph now resolves; check did not finish in the timeout |

The fresh results confirm the second-wave supported set (Commons Lang, Guava,
Jackson, Gson, sqlite-jdbc) and the remaining unsupported sets. `jc check`
passing is not sufficient for native execution: the follow-up below runs the
probe apps through `jc build`/native binaries and records runtime failures.

### Native build/run follow-up

Each probe was compiled with `jc build` and, on success, run against its
HotSpot output. Passing apps were promoted into the example/test suite.

| Probe | Build | Run | Evidence / follow-up |
| --- | --- | --- | --- |
| `CommonsLangProbe` | PASS | PASS | Output `Hello worlda,b,c3true24286400000`; promoted to `examples/commonslang` + `TestCommonsLangJar` |
| `SQLiteProbe` | PASS | PASS | `true:jc`; existing `TestJDBCSQLiteJar` covers prepared queries and cleanup |
| `JacksonProbe` (databind) | PASS | PASS | Output `1jc12`; promoted to `examples/jackson` + `TestJacksonDatabindJar` (LRUMap/PrivateMaxEntriesMap entrySet iteration, tree parsing, POJO round-trip) |
| `Jackson core` streaming app | PASS | PASS | `JsonParser`/`JsonGenerator` output matches HotSpot; promoted to `examples/jackson` + `TestJacksonCoreJar` |
| `GsonProbe` (toJson/fromJson) | PASS | PASS | Output matches HotSpot; promoted to `examples/gson/GsonRoundTripApp.java` + `TestGsonRoundTripJar` |
| `GuavaProbe` | PASS | PASS | Output matches HotSpot; promoted to `examples/guava` + `TestGuavaJar` |
| `NettyProbe` | FAIL | - | Rerun after #230: no nil `ClassInfo` panic; fails cleanly with verifier mismatch `AnnotationValue$ForAnnotationDescription.filter`: return type `java/lang/Object` is not assignable to `AnnotationValue`; real Netty core echo app still passes `TestNettyJarEcho` |
| `Log4jApiProbe` | PASS | FAIL | Build succeeds; runtime aborts on `PropertySource$Util.joinAsCamelCase` at `no interface implementation of java/lang/CharSequence.subSequence(II)Ljava/lang/CharSequence; on java/lang/String` |
| `Log4jProbe` | FAIL | - | Passes `ServiceLoaderUtil.callServiceLoader` and the former `JsonDeserializer` verifier mismatch; now fails at `Executors.newFixedThreadPool(ILjava/util/concurrent/ThreadFactory;)Ljava/util/concurrent/ExecutorService;` (see Log4j core follow-up below) |
| `JUnitApiProbe` | FAIL | - | Build now advances past `ArrayDeque.modCount`; next gap: `kotlin/io/path/IllegalFileNameException.<init>` -> missing `java/nio/file/FileSystemException.<init>(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V` |
| `JUnitProbe` | FAIL | - | Build now advances past `count`; next gap: `StreamInterceptor$RewindableByteArrayOutputStream.rewind` -> missing field `...buf:[B` |
| `OkHttpProbe` | FAIL | - | Missing class `android/security/NetworkSecurityPolicy` |
| `H2Probe` | FAIL | - | Rerun after #230: no nil `ClassInfo` panic; fails cleanly with verifier mismatch `FullTextLucene.getIndexAccess`: `ByteBuffersDirectory` is not assignable to `Directory` |
| `KotlinProbe` | FAIL | - | Build now advances past `modCount`; next gap: `kotlin/io/path/IllegalFileNameException.<init>` -> missing `java/nio/file/FileSystemException.<init>(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V` |
| `LuceneProbe` | FAIL | - | `AtomicInteger.getOpaque` resolved; next gap: no virtual slot for `java/util/concurrent/ConcurrentHashMap.keySet()Ljava/util/concurrent/ConcurrentHashMap$KeySetView;` at `ByteBuffersDirectory.listAll` (see #238 note below) |
| `GroovyProbe` | FAIL | - | Rerun after #230: no nil `ClassInfo` panic; fails cleanly with verifier mismatch in `CommandSpec.addSubcommand`: argument expects `ArgSpec`, got `java/lang/Object` |
| Netty echo / Tomcat servlet jar apps | PASS | PASS | Existing `TestNettyJarEcho` and `TestTomcatServletJar` pass under `make tier4` |

### Builtin inherited-field follow-up

The missing `modCount` and `count` build errors in `JUnitApiProbe`,
`JUnitProbe` and `KotlinProbe` came from inherited fields on builtin JDK
superclasses rather than missing third-party metadata. Builtin layouts now
declare `java/util/AbstractList.modCount:I` at offset 8 (class size 16) and
`java/io/ByteArrayOutputStream.count:I` at offset 16 (class size 24); the
`ByteArrayOutputStream` runtime uses that Java `count` slot as its backing
length so compiled subclasses observe and update it consistently. Auditing the
other builtin abstract collection bases (`AbstractCollection`, `AbstractSet`,
`AbstractQueue`, `AbstractSequentialList`) found no other protected instance
fields; `AbstractMap`'s `keySet`/`values` caches are package-private and
handled by runtime methods. Unit and differential e2e coverage was added in
`internal/compile/inherited_fields_test.go` and
`internal/e2e/inherited_builtin_fields_test.go`. Re-running the three probes
confirmed they now build past the missing `modCount` and `count` fields:
`KotlinProbe` and `JUnitApiProbe` stop at
`kotlin/io/path/IllegalFileNameException.<init>` (missing
`java/nio/file/FileSystemException.<init>(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V`),
and `JUnitProbe` stops at
`StreamInterceptor$RewindableByteArrayOutputStream.rewind` (missing field
`...buf:[B`).

Top follow-ups from this wave:

1. Make `jc check` match runtime/build behavior for the supported set:
   `ConcurrentMap` interface dispatch in Gson (the Guava abstract/covariant
   `ImmutableSet.iterator` build failure is fixed).
2. ~~Replace the nil-interface panic in `World.Load`/`buildVtables` with a
   diagnostic or proper missing-interface handling; it blocks H2, Groovy and
   Netty native builds.~~ Fixed in #230: `World.finish` now propagates
   unresolved superclass/interface load errors with names, and `allIfaceMethods`
   guards nil entries.
3. Speed up reachability checks for dense jars (Netty/Groovy/Spring/
   Elasticsearch currently exceed 5-10 minutes) or provide a reduced-graph
   mode for CI reports.
4. Direct `invokestatic LambdaMetafactory.metafactory` call sites are lowered to
   synthetic closure classes and runtime `CallSite`/`MethodHandle` materialization
   (adding `internal/e2e/lambda_metafactory_test.go`). Log4j API now builds past
   `ServiceLoaderUtil.callServiceLoader`; remaining work is the
   `CharSequence.subSequence` string bridge and the missing field/metadata
   surfaces needed by JUnit, Kotlin and Lucene.

### Direct LambdaMetafactory follow-up

After adding explicit `invokestatic LambdaMetafactory.metafactory` lowering,
re-running `Log4jApiProbe` on JDK 21 gives `jc check` exit 1 with 17
unsupported dependencies (1 method, 15 classes, 1 compile issue) and 1 issue;
`LambdaMetafactory.metafactory` is no longer reported. `jc build` for
`Log4jApiProbe` now succeeds (previously failed at
`ServiceLoaderUtil.callServiceLoader` pc 57), and `Log4jProbe` advances past
that method (later advancing past the former `JsonDeserializer` verifier
mismatch after #175). The native
Log4j API binary now reaches `PropertySource$Util.joinAsCamelCase` before
aborting on the missing `CharSequence.subSequence` bridge.

### Card #238: AtomicInteger/AtomicLong ordering methods and Lucene follow-up

Added the full `AtomicInteger`/`AtomicLong` memory-order surface
(`getPlain`/`getOpaque`/`getAcquire`, `setPlain`/`setOpaque`/`setRelease`/
`lazySet`, `weakCompareAndSet*`, `compareAndExchange*`, `getAndUpdate`/
`updateAndGet`/`getAndAccumulate`/`accumulateAndGet`, decrement, float/double/
string value methods) with relaxed/acquire/release atomics for plain/opaque/
acquire/release loads and stores, and normalized 32-bit `AtomicInteger` storage.

Re-ran `LuceneProbe` against Lucene core/analysis-common 9.9.2 with JDK 21:

- `jc check -json -release 11 ...LuceneProbe.java` exits 1, 40 issues,
  2987 app / 1046 JDK classes, 28 method / 18 field / 14 class unsupported
  dependency entries (17 compile blockers). `AtomicInteger.getOpaque()I` is no
  longer reported.
- `jc build -release 11 ... LuceneProbe.java` now gets past
  `AtomicInteger.getOpaque` and fails at the next real gap:
  `org/apache/lucene/store/ByteBuffersDirectory.listAll at pc 8
  (invokevirtual): no virtual slot for
  java/util/concurrent/ConcurrentHashMap.keySet()Ljava/util/concurrent/ConcurrentHashMap$KeySetView;`.
- `TestAtomicOrdering` (differential vs HotSpot) covers the new
  `AtomicInteger`/`AtomicLong` ordering and functional-update methods.

## Check performance, timeout reporting and reduced mode (card #239)

Dense JAR probes (Netty, Groovy, Spring, Elasticsearch) were dominated by
whole-world scans and repeated hierarchy walks rather than by the driver
reachable methods. The check path now:

- indexes JAR class entries once in `Loader` instead of scanning every ZIP
  directory entry per class lookup;
- indexes methods by signature per `World` and filters virtual overrides to
  subtypes instead of rescanning every loaded class per reached method;
- memoizes interface method lists, `ifaceExtends`, subtype checks, virtual and
  default method resolution, and method display strings per `World`;
- indexes proxy declarations by short signature so proxy construction is
  linear instead of quadratic, and fixes `commonSuperName` to converge when
  opaque builtin metadata reports both directions assignable.

`jc check` JSON now includes machine-readable phase timings under `timings`
(`classLoadMs`, `layoutMs`, `buildVtablesMs`, `collectIndyMs`,
`markMonomorphicMs`, `reachabilityMs`, `scanMs`, `compileMs`, `totalMs`) for
both normal and timed-out reports. Use `-timeout <seconds>` (or
`JC_CHECK_TIMEOUT=<seconds>` with `scripts/check-popular-jars.sh`) to bound a
check; on timeout `jc` exits 124 and emits JSON with `timedOut: true`,
`timeoutPhase` naming the phase that was running, partial `timings`, and an
error message (for example `"timedOut": true, "timeoutPhase": "compile",
"error": "timed out after 600s during compile"`).
`scripts/check-popular-jars.sh` keeps an external hard-timeout grace period as
a fallback and records the timeout JSON in `build/check-report/<name>.json`, so
the timed-out phase is visible in the report for any probe that still exceeds
the CI budget.

For CI reports, `jc check -reduced` (the default in
`scripts/check-popular-jars.sh`; set `JC_CHECK_REDUCED=0` for the full check)
short-circuits optional-jar class graphs that cannot be reached from the
driver: it skips eager classpath loading, classpath-wide service/provider
sweeps, runtime callback roots and reflection all-method expansion, and reports
the driver-reachable graph. Small fully supported runs without `-reduced` keep
their existing behavior. `TestCheckTimingDenseJarProbe` in
`internal/e2e/check_test.go` runs a reduced Netty check with a 60 second budget
and asserts the JSON contains valid timings and no timeout; the third-wave
results above were recorded before these fixes.

On the test host, reduced `GroovyProbe` (Groovy + XStream jars) completes in
about 9s and reduced `NettyProbe` in about 3s, with valid reports for both.

Reproduce the fresh run with JDK 21 (matching CI):

```sh
JAVA_HOME=/path/to/jdk-21 PATH=$JAVA_HOME/bin:$PATH \
  JC_CHECK_TIMEOUT=600 scripts/check-popular-jars.sh
```

## H2 2.2.224 native compatibility follow-up (card #242)

After fixing the nil-interface crash in `allIfaceMethods` and adding H2's
missing JDK surface (java.time offsets/zone rules/week fields/formatter
builder, NIO file/channel hooks, collection helpers, AWT geometry stubs,
inherited FilterInputStream/AWT fields, and optional Lucene/Servlet/OSGi
fallback stubs used only by non-tolerant builds), the H2 probe builds
natively and runs against the same SQL as HotSpot.

Updated `jc check` result for `H2Probe` (same classpath as
`scripts/check-popular-jars.sh`, release 8):

| Artifact | Exit | Supported | Buildable | App / JDK classes | Missing methods | Missing fields | Missing classes | Issues |
| --- | ---: | --- | --- | --- | ---: | ---: | ---: | ---: |
| H2 2.2.224 | 1 | no | no | 1871 / 1783 | 0 | 5 | 60 | 1 |

The remaining check gaps are optional Lucene/Servlet/OSGi classes and fields
(notably `org/apache/lucene/search/TopDocs.totalHits`) referenced by H2's
full-text and web-console integrations; `jc check` continues to report them.

Native follow-up:

| Probe | Build | Run | Evidence |
| --- | --- | --- | --- |
| `H2Probe` / `examples/h2/H2SqlApp.java` | PASS | PASS | Native stdout `true:jc` matches HotSpot; e2e coverage in `TestJDBCSQLH2Jar` |

## Log4j core native follow-up (card #235)

`Log4jProbe` now pins the optional Jackson jars that `log4j-core` references
directly: `jackson-databind-2.17.1.jar`, `jackson-core-2.17.1.jar` and
`jackson-annotations-2.17.1.jar` (in addition to `log4j-core`/`log4j-api`
2.23.1, `slf4j-api-2.0.13`, `disruptor-3.4.4`, `org.osgi.core-6.0.0` and
`jansi-2.4.0`). The full classpath is in `scripts/check-popular-jars.sh`.

The verifier no longer rejects a valid subtype relation when an optional base
class or interface is unresolved (for example Jackson XML/YAML bases that are
not pinned). It treats missing/unresolved source or target hierarchies as
incomplete instead of assuming they are unrelated.

Re-running `Log4jProbe` with the pinned Jackson classpath still exits 1 (the
remaining optional Jackson XML/YAML classes are reported as missing), but the
report shrinks without any verifier subtype mismatch:

| Artifact | Probe | Exit | Buildable | App / JDK classes | Missing methods | Missing fields | Missing classes | Issues |
| --- | --- | ---: | --- | --- | ---: | ---: | ---: | ---: |
| Log4j core+API 2.23.1 | `Log4jProbe` | 1 | no | 2818 / 1339 | 148 | 16 | 133 | 93 |

Native `jc build` also gets past the former
`Log4jStackTraceElementDeserializer` -> `JsonDeserializer` mismatch. It now
fails on a clearly identified runtime gap:

```text
jc: org/apache/logging/log4j/core/jmx/Server.createExecutor at pc 32 (invokestatic):
no method java/util/concurrent/Executors.newFixedThreadPool(ILjava/util/concurrent/ThreadFactory;)Ljava/util/concurrent/ExecutorService;
```

Because the Log4j core probe still does not build natively, no Log4j core
example/e2e is promoted yet; the remaining gap above is recorded for the next
follow-up.
## Fourth-wave OkHttp native follow-up (2026-12-30)

OkHttp 4.12.0's `Platform` detection links against Android APIs newer than the
old `android-4.1.1.4.jar` fixture: `android/security/NetworkSecurityPolicy`,
`android/net/http/X509TrustManagerExtensions` and
`android/net/ssl/SSLSockets`, plus `android/os/Build`, `android/util/Log` and
`android/annotation/SuppressLint`. The old artifact is no longer used by the
matrix; `testdata/okhttp-stubs/` supplies minimal test-only Android stubs and
`scripts/build-okhttp-stubs.sh` compiles them to
`$JARS/android-compat-stubs.jar` for the `OkHttpProbe` classpath. This keeps
Android optional APIs explicit, small and deterministic instead of pulling in
thousands of unrelated Android classes.

Optional Android/mobile handling is now consistent across check and build:

- `jc check` still reports unresolved optional classes as unsupported
  dependencies instead of aborting.
- Native `jc build` loads unresolved optional classes from the mobile/TLS
  provider prefixes (`android/`, `androidx/`, `com/android/`, `dalvik/`,
  `org/bouncycastle/`, `org/conscrypt/`, `org/openjsse/`) as opaque missing
  dependencies. Reachable methods that need them are emitted as throwing stubs,
  so unreachable platform branches do not fail the build; methods with real
  JDK/TLS/library gaps still fail with a normal compiler diagnostic.
- Generic signature owners that only look nested because of synthetic
  `$method$1` suffixes are no longer loaded as bogus missing classes.

Re-ran `OkHttpProbe` with the stub jar plus `annotations-24.1.0.jar`:

| Probe / entry | Exit | Supported | Buildable | App / JDK classes | Missing methods | Missing fields | Missing classes | Issues |
| --- | ---: | --- | --- | --- | ---: | ---: | ---: | ---: |
| `OkHttpProbe` (`jc check`) | 1 | no | no | 1473 / 754 | 81 | 8 | 48 | 74 |

Compared with the third-wave baseline this removes all Android class/method
gaps (98 -> 48 missing class entries, 92 -> 81 missing method entries, 81 -> 74
issues) and also removes false missing Kotlin/Okio owner classes.

Native `jc build` for `OkHttpProbe` now gets past Android class loading and
fails on a real remaining JDK gap instead of `NetworkSecurityPolicy`:

```text
jc: okhttp3/OkHttpClient$Builder.<init> at pc 108 (invokestatic): no method javax/net/SocketFactory.getDefault()Ljavax/net/SocketFactory;
```

Remaining OkHttp gaps, prioritized:

1. **P0 - HTTP client bootstrap / TLS platform**: `javax/net/SocketFactory`
   `getDefault`/`createSocket`, `Socket(Proxy)`, `UnknownServiceException`,
   `SSLParameters.setApplicationProtocols`, `SSLSocket.getApplicationProtocol`,
   `TrustAnchor.getTrustedCert`/`CertificateParsingException`, `Proxy$Type.values`.
2. **P1 - runtime utility surfaces reached through OkHttp/Okio**: NIO
   `Files`/`FileSystemException`/`SimpleFileVisitor`, `java.util.regex.Matcher`
   bounds/usePattern, `ReentrantReadWriteLock` lock accessors,
   `ThreadPoolExecutor` 6-arg constructor, `Cipher.doFinal([BI)`.
3. **P2 - Kotlin stdlib/Okio metadata**: missing `modCount`/`buf` fields in
   Kotlin collection/stream bytecode (`ArrayDeque`, `ListBuilder`,
   `ExposingBufferByteArrayOutputStream`). These affect Kotlin iteration/helpers
   and should be investigated separately from the JDK surface.
4. **P3 - optional provider implementations**: BouncyCastle, Conscrypt and
   OpenJSSE classes are now tolerated as optional missing dependencies with
   throwing method stubs, not implemented. Real TLS uses the built-in JSSE
   surface once the P0 gaps above are filled.

No native OkHttp example/e2e was promoted yet because the P0 socket factory and
TLS gaps still fail `jc build` before a runnable binary is produced.

## Native parity harness (card #241)

`scripts/check-popular-jars.sh` now has a native phase which builds and runs
every selected probe whose `jc check` result is `supported: true` and
`buildable: true`, compares its stdout and exit status with HotSpot, and records
the check and native results independently:

```sh
# Fast CI gate: CommonsLangProbe, SQLiteProbe, JacksonCoreApp, GsonApp,
# GuavaProbe, JacksonProbe and GsonProbe
scripts/check-popular-jars.sh --native --fast

# Full popular-JAR matrix, including known native-failing full probes
JC_CHECK_SKIP_ES=1 scripts/check-popular-jars.sh --native

# Optional timeout and output controls
JC_CHECK_TIMEOUT=600 JC_NATIVE_TIMEOUT=300 scripts/check-popular-jars.sh --native
```

The harness writes check status to `build/check-report/<Probe>.json`,
`.err` and `.status`, native status to `<Probe>.native.build`,
`<Probe>.native.run`, `<Probe>.native.status`, `<Probe>.native.note`, and
per-step stdout/stderr to `build/check-report/native/<Probe>/`. A combined
table is written to `build/check-report/native-summary.tsv`. Check-unsupported
probes are recorded as `native=SKIP`; check timeouts (exit 124) and
`JC_NATIVE_TIMEOUT` expiry are recorded as `TIMEOUT` rather than crashes. The
command exits nonzero when any check-supported/buildable probe fails native
build, native run, timeout or HotSpot output parity. CI runs the `--fast` set so
a `check=yes/build=no` or run-mismatch regression fails before merge.

Native results from the harness (the Guava, Jackson databind and Gson runtime
gaps from the third-wave follow-up were fixed in #176, #181 and #171):

| Probe | Check | Buildable | Native build | Native run | Native status | Note |
| --- | --- | --- | --- | --- | --- | --- |
| `CommonsLangProbe` | yes | yes | PASS | PASS | PASS | stdout/exit match HotSpot |
| `SQLiteProbe` | yes | yes | PASS | PASS | PASS | stdout/exit match HotSpot |
| `JacksonCoreApp` | yes | yes | PASS | PASS | PASS | streaming app; stdout/exit match HotSpot |
| `GsonApp` | yes | yes | PASS | PASS | PASS | non-serialization JsonParser/JsonObject app |
| `GuavaProbe` | yes | yes | PASS | PASS | PASS | fixed in #176; promoted to `examples/guava` + `TestGuavaJar` |
| `JacksonProbe` | yes | yes | PASS | PASS | PASS | fixed in #181; promoted to `examples/jackson` + `TestJacksonDatabindJar` |
| `GsonProbe` | yes | yes | PASS | PASS | PASS | fixed in #171; promoted to `examples/gson/GsonRoundTripApp.java` + `TestGsonRoundTripJar` |

All check-supported probes are now in the blocking `--fast` CI gate; remaining
full-matrix probes are either check-unsupported or explicitly recorded as
`SKIP`/`TIMEOUT`.

The official Minecraft `1.21.11` server is tracked as a separate flagship target
in [docs/minecraft-report.md](minecraft-report.md) with its own pinned
`scripts/check-minecraft.sh` harness.

## Extended popular-app probes and fresh regression run (2026-12-31)

Pulled current `origin/master` at `38d311b` and re-ran the popular-app checks
on Linux x86_64 with Go 1.27.5, Temurin JDK 21.0.13.1 and LLVM 23.1.7. Added 17
drivers for smaller widely used libraries to `scripts/check-drivers/` and
pinned their jars in `scripts/check-popular-jars.sh`; the check-supported apps
were also promoted to the native example/e2e suite.

Fresh `jc check` results for the extended probe set
(`JC_CHECK_TIMEOUT=120 scripts/check-popular-jars.sh --native ...`):

| Artifact | Probe | Exit | Supported | Buildable | App / JDK classes | Missing methods | Missing fields | Missing classes | Issues | Native |
| --- | --- | ---: | --- | --- | --- | ---: | ---: | ---: | ---: | --- |
| commons-io 2.16.1 | `CommonsIOProbe` | 1 | no | no | 347 / 675 | 36 | 9 | 8 | 71 | SKIP |
| commons-text 1.12.0 | `CommonsTextProbe` | 1 | no | no | 191 / 679 | 2 | 0 | 0 | 2 | SKIP |
| commons-cli 1.6.0 | `CommonsCLIProbe` | 0 | yes | yes | 25 / 130 | 0 | 0 | 0 | 0 | PASS |
| commons-csv 1.11.0 | `CommonsCSVProbe` | 1 | no | no | 1503 / 983 | 48 | 11 | 10 | 92 | SKIP |
| commons-math3 3.6.1 | `CommonsMathProbe` | 0 | yes | yes | 151 / 149 | 0 | 0 | 0 | 0 | PASS |
| joda-time 2.12.7 | `JodaTimeProbe` | 124 | timeout | - | - | - | - | - | - | TIMEOUT |
| snakeyaml 2.2 | `SnakeYAMLProbe` | 1 | no | no | 221 / 423 | 2 | 1 | 0 | 5 | SKIP |
| jsoup 1.17.2 | `JsoupProbe` | 1 | no | no | 265 / 633 | 5 | 0 | 0 | 5 | SKIP |
| jbcrypt 0.4 | `BcryptProbe` | 0 | yes | yes | 2 / 198 | 0 | 0 | 0 | 0 | PASS |
| asm 9.7 | `ASMProbe` | 1 | no | no | 39 / 153 | 1 | 0 | 1 | 1 | SKIP |
| json-simple 1.1.1 | `JsonSimpleProbe` | 0 | yes | yes | 12 / 97 | 0 | 0 | 0 | 0 | PASS |
| mustache 0.9.14 | `MustacheProbe` | 1 | no | yes | 94 / 421 | 0 | 0 | 1 | 0 | SKIP |
| slf4j-simple 2.0.13 | `Slf4jSimpleProbe` | 0 | yes | yes | 61 / 269 | 0 | 0 | 0 | 0 | PASS |
| logback-classic 1.5.6 | `LogbackProbe` | 1 | no | no | 697 / 982 | 40 | 2 | 39 | 31 | SKIP |
| picocli 4.7.6 | `PicocliProbe` | 1 | no | no | 229 / 415 | 6 | 15 | 1 | 9 | SKIP |
| protobuf-java 3.25.3 | `ProtobufProbe` | 1 | no | no | 216 / 388 | 3 | 0 | 2 | 7 | SKIP |
| json-path 2.9.0 | `JsonPathProbe` | 1 | no | no | 1686 / 769 | 74 | 23 | 33 | 76 | SKIP |

`JodaTimeProbe` reached the 120 s check timeout. `MustacheProbe` is reported
`buildable: true` but `supported: false` because reachability includes the
missing `java/nio/file/InvalidPathException` class; a manual native build
succeeds, then the binary aborts in `ReflectionObjectHandler.<clinit>` with
`NoSuchMethodException: get`.

Native passes promoted to examples and byte-identical stdout e2e tests:

| Probe / app | Test | Evidence |
| --- | --- | --- |
| `CommonsCLIProbe` -> `examples/cli` | `TestCommonsCLIJar` | option parsing, arguments and help output match HotSpot |
| `CommonsMathProbe` -> `examples/math` | `TestCommonsMathJar` | descriptive statistics, percentiles, `Fraction` and `FastMath` match HotSpot |
| `BcryptProbe` -> `examples/bcrypt` | `TestBcryptJar` | hash/verify booleans and hash shape match HotSpot |
| `JsonSimpleProbe` -> `examples/jsonsimple` | `TestJsonSimpleJar` | parser/object/array output matches HotSpot |
| `Slf4jSimpleProbe` -> `examples/slf4j` | `TestSlf4jSimpleJar` | `SimpleLoggerFactory` binding and level checks match HotSpot |

The JSON.simple run exposed a runtime aliasing bug in `jc_sb_to_string`:
`StringBuilder.toString()`/`StringBuffer.toString()` returned the live mutable
buffer instead of an immutable snapshot, so reusing a builder corrupted
previously returned strings and JSON object keys. The runtime now copies the
buffer into a new `jc_string`; regression coverage in
`testdata/corpus/StringBuilderSnapshot.java` verifies snapshot immutability
across `setLength`, `delete`, and subsequent appends.

Near-term gaps from the extended table are small and high-leverage:
`java/util/Calendar.getWeekYear` plus `Range.of` for Commons Text;
`Collections.EMPTY_MAP`, `Integer/Long.valueOf(String,int)` and
`TreeSet.descendingIterator` for SnakeYAML; `Integer.valueOf(String,int)`,
`Buffer.mark`, `ArrayList.removeRange`, `InflaterInputStream(InputStream,Inflater)`
and `Transformer.setOutputProperties` for jsoup; and
`TypeNotPresentException(String,Throwable)` for ASM.

Fresh fast-gate rerun (`scripts/check-popular-jars.sh --native --fast`) passed
all twelve probes (`CommonsLangProbe`, `GuavaProbe`, `JacksonProbe`,
`JacksonCoreApp`, `GsonProbe`, `GsonApp`, `SQLiteProbe`, `CommonsCLIProbe`,
`CommonsMathProbe`, `BcryptProbe`, `JsonSimpleProbe`, `Slf4jSimpleProbe`) with
native build and run parity. The five new supported probes were added to the
fast CI parity set.

Full regression evidence for the same tree:

- `go test ./... -count=1 -timeout 30m` PASS (`internal/e2e` 936.388s),
  including the five new example-jar tests and
  `TestCorpus/StringBuilderSnapshot`.
- `scripts/run-conformance.sh --public-only --out build/conformance` PASS
  (public differential suite 51/51, bytecode conformance, rejection cases,
  differential fuzz 40/40; 123.086s). Metadata in
  [docs/conformance-report.md](conformance-report.md) was refreshed.
- Existing non-fast probes re-run with a 120 s cap matched the recorded
  statuses: `NettyProbe`, `GroovyProbe`, `SpringProbe` and `Elasticsearch`
  timed out with exit 124; `Log4jProbe`, `Log4jApiProbe`, `JUnitProbe`,
  `JUnitApiProbe`, `LuceneProbe`, `H2Probe`, `KotlinProbe` and `OkHttpProbe`
  exited 1 with no compiler panic; `JodaTimeProbe` also hit the 120 s cap.
- The full suite initially exposed an environment-dependent smart-card
  mismatch: the host has `libpcsclite` but no `pcscd`, so HotSpot fell back to
  the `None` provider while the runtime advertised `PC/SC` after only loading
  the library symbols. `runtime/jc_smartcardio.c` now establishes a PC/SC
  context before advertising `PC/SC`; `TestModuleParity/java.smartcardio`
  passes and the full suite is green.
- `go vet ./...` PASS.
