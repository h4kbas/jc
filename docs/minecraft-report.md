# Minecraft server compatibility report

Target: official Minecraft: Java Edition server `1.21.11` (Java 21).
Status: current master reduced check reports 237 compile issues / 641
unsupported dependency entries (195 missing methods, 29 fields, 115 classes,
107 compile blockers; #243/#244/#245 merged). The deterministic headless
boot/status-ping probe is implemented in
`scripts/minecraft-headless-probe.sh` and
`internal/e2e/minecraft_server_test.go`: the HotSpot reference boot and raw
TCP status ping pass, but the native server build still fails at
`com/google/j2objc/annotations/ReflectionSupport`, so native boot/status-ping
is not passing and the slice is not promoted to `make tier4` yet.

Minecraft is the flagship headless application target: no client rendering,
but real server bootstrap, registries, networking, world loading and gameplay
depend on Netty, Guava, Gson, Log4j, DataFixerUpper, Brigadier, Authlib,
fastutil, Oshi, JNA and a large JDK surface. Latest `26.4.1` requires Java 25;
`1.21.11` is the newest release matching the Java 21 CI toolchain.

## Reproduce

```sh
make build
scripts/check-minecraft.sh
scripts/minecraft-headless-probe.sh
JC_MINECRAFT_JVM_ONLY=1 scripts/minecraft-headless-probe.sh
```

`scripts/check-minecraft.sh` downloads the pinned Mojang server jar into
`build/` (sha1 checked, not committed), unpacks the inner server jar and its
39 bundled libraries, and runs `jc check -json -reduced -release 21` with
`-main net.minecraft.server.Main`. Raw output is written to
`build/minecraft-report/check.json`, `.err` and `.status`.
`scripts/minecraft-headless-probe.sh` prepares the same pinned artifacts and
runs `TestMinecraftServerHeadless`; `JC_MINECRAFT_JVM_ONLY=1` runs only the
HotSpot reference half.

## Run metadata (2026-12-31)

- Minecraft server: `1.21.11` (`server.jar` 56 MB bundler, inner server jar
  19 MB, 7,163 classes, 39 libraries)
- Base commit: `05c4bad` (master, including #244) plus the check/compile
  optimization in this tree
- Host: Linux x86_64, Go 1.22.12, Temurin JDK 21.0.13.1
- Command: `MC_CHECK_TIMEOUT=300 scripts/check-minecraft.sh`
- Wall time: `31.9s` (`31.258s` reported phases), peak RSS `5,143 MB`
- Report: `556` compile issues, `1,063` unsupported dependency entries
  (`15,857` application / `1,777` JDK dependency classes)
- Exit: `1` (`supported: false`, `buildable: false`)

Phase timings from the JSON report:

| Phase | ms |
| --- | ---: |
| class load | 2,709 |
| layout | 16 |
| build vtables | 2,670 |
| collect indy | 333 |
| mark monomorphic | 37 |
| reachability | 14,505 |
| scan | 356 |
| compile/check | 10,632 |
| total | 31,258 |

On the same host the unoptimized base tree (`05c4bad`) timed out during
`compile/check` after `279.7s` of the 300 s budget at `8,314 MB` peak RSS. The
earlier pre-#244 A/B run on the 3,844-issue report kept report semantics
identical (issues, unsupported dependencies and gap counts); the current head
reports the 556 issues / 1,063 unsupported entries recorded in the gap summary.

## Gap summary

| Metric | Before | After | Delta |
| --- | ---: | ---: | ---: |
| Application dependency classes | 15,857 | 15,857 | 0 |
| JDK dependency classes | 1,777 | 1,777 | 0 |
| Unique missing methods | 368 | 235 | -133 |
| Unique missing fields | 1,146 | 30 | -1,116 |
| Unique missing classes | 147 | 121 | -26 |
| Unique compile blockers | 202 | 167 | -35 |
| Compile issues | 3,844 | 556 | -3,288 |
| Unsupported dependency entries | 4,778 | 1,063 | -3,715 |

Features landed in this delta:

- **Log4j 1.2 bridge**: `org/apache/log4j/Logger`, `Level`, `Priority`,
  level constants and no-op log/enabled methods satisfy Netty's optional
  Log4j 1.2 backend without a Log4j 1.2 jar.
- **Optional Netty native/JNA paths**: tcnative classes/constants/callbacks are
  tolerant stubs whose `Library.initialize` throws, so Netty reports OpenSSL
  unavailable and keeps the JDK SSL path. zstd/brotli APIs stub with failing
  native loaders for the same fallback behavior; JNA wide/native string helpers
  (`getWideString`/`setWideString`/`Native.toString`) are implemented. Netty's
  LZ4 path benefits from `Checksum`/`ByteBuffer` updates and the
  `FilterOutputStream.out` field.
- **Minecraft lowering fixes**: `java/nio/file/Files.writeString` (both
  overloads) is implemented. Record `ObjectMethods` lowering now separates the
  display label from the field-handle name, fixing all obfuscated record
  component cases (including `ano`, `anr$a`, `anr$b`) instead of only matching
  javac's equal field/label names.

Remaining largest categories:

- **fastutil type/interface metadata**: `Function.andThen`/`compose` and many
  generic return-type verifier failures such as `FloatIterator`/`ShortIterator`
  not assignable to `java.util.Iterator` (fastutil 8.5.18).
- **Java 21 collection/function surface**: `java/util/Objects.requireNonNullElse`
  and `requireNonNullElseGet`, `Optional.stream`, `Comparator.comparingDouble`,
  `Consumer.andThen`, `Predicate.and`/`or`, `UnaryOperator.identity`,
  `SequencedMap`/`SequencedSet`, `HexFormat`, `StackWalker`,
  `StampedLock`, `FileStore.getUsableSpace`, `CRC32C`.
- **Optional library paths left as gaps**: `com/lmax/disruptor` (Log4j2 async),
  `org/osgi/framework` (Log4j2 OSGi), `com/jcraft/jzlib`, Conscrypt/BouncyCastle
  and JNA platform/Swing paths. These stay reported rather than pretending a
  native/runtime implementation exists.
- **Time/atomic JDK helpers**: `Duration.toNanos`, `Duration.between`,
  `ZonedDateTime.now`, `AtomicReference.getPlain`/`setPlain`,
  `StackWalker.getCallerClass`, `UTC`/`UUID` helpers.
- **Minecraft verifier/lowering blockers**: fastutil hierarchy checks,
  `URISyntaxException` intrinsic arity and assorted JDK SSL/Base64/Collections
  methods.

## Latest bridge/lowering run

The rerun above is after the Log4j 1.2, optional Netty/JNA/compression, Files
and record lowering fixes. The report still fails the reduced check, but the
scope items from this card no longer appear: zero `org/apache/log4j`,
`io/netty/internal/tcnative`, zstd, brotli, `Files.writeString` or record
`ObjectMethods` field gaps remain. Optional native loaders deliberately throw
so Netty does not select OpenSSL/Zstd/Brotli stubs over its JDK fallbacks.

## Check memory/phase fix

Before the first fix, full `jc check` on the Minecraft graph reached ~14 GB RSS
in 60 s without finishing; `-reduced` reached ~11 GB in 33 s. Heap profiling
showed `buildVtables` duplicating every class's method list into every
implemented interface map (~1.5 GB live in that map build alone for Minecraft):
interface maps now only copy class methods for runtime-defined interfaces with
no class file, while normal interfaces use their declared hierarchy. Call-site
virtual dispatch also filters candidates to types assignable to the call-site
owner. Verifier interface hierarchy traversal now follows builtin interface
`Sup` metadata too (fixing fastutil primitive iterator return-type checks):
unique compile blockers dropped from 296 to 202 and issues from 3,938 to 3,844.
That brought reduced check to 117.8 s at ~8 GB peak RSS.

The follow-up compile-phase optimization:
- Check mode lowers against a dry LLVM module that validates every instruction
  without formatting or retaining IR text, and stops before metadata/table
  emission.
- Escape-summary propagation now uses a callee dependency worklist instead of
  rescanning every method on each fixed-point hop. Check mode validates methods
  and releases each analysis during lowering instead of keeping all ~117k
  method analyses live; stack-allocation escape planning and specialized
  factory clones are skipped because they do not affect check findings.
- Whole-world `DebugBuild`/`AotRedefineEnabled` decisions are frozen once per
  compile instead of scanning every loaded class for every lowered method.
  This was ~40% of CPU samples on the Minecraft graph.

Result on base `05c4bad`: `compile/check` is `10.6 s`, total wall time is
`31.9 s`, and peak RSS is `5,143 MB`, versus the unoptimized base tree timing
out at 300 s / `8,314 MB`. Report semantics stay unchanged (the earlier
pre-#244 A/B run had identical issues, unsupported dependencies and gap
counts). CI now has a cached, timeout-bounded Minecraft check smoke job.

## Port slices

1. **Check baseline** (done): pinned harness and reduced gap report.
2. **Fastutil/Java 21 surface**: fix fastutil interface metadata and the small
   JDK helpers listed above; rerun `scripts/check-minecraft.sh`.
3. **Logging/bootstrap** (bridge/lowering done): Log4j 1.2 surface, optional
   Netty/JNA/compression triage, `Files.writeString` and record
   `ObjectMethods` fields are fixed. Remaining bootstrap work is the small JDK
   helpers (`Duration`, `Optional.stream`, `Objects.requireNonNullElse`,
   `StackWalker`, `HexFormat`) and DataFixerUpper/Brigadier/Authlib gaps that
   block `Main` initialization.
4. **Headless boot/status ping** (probe added, native proof pending): the
   focused probe runs `--nogui`, offline mode, fixed loopback port `25575`,
   fixed seed `123456789`, compares the normalized JVM vs native
   dedicated-server startup marker and the raw TCP status JSON, and cleans up
   each temp server dir. HotSpot reference passes; native `jc build` still
   fails on missing class `com/google/j2objc/annotations/ReflectionSupport`,
   so it is not promoted to `make tier4` until the remaining gaps and native
   build/run pass.
5. **World/console/gameplay**: only after status ping passes.

`jc bundle` remains the escape hatch for running the unmodified server on a
bundled JVM; it is not counted as native Minecraft support.

## Update: Java 21 / fastutil helper surface (card #243)

Implemented and covered in the check surface:

- Java functional defaults/inheritance: `Function.andThen`/`compose`,
  `Consumer.andThen`, `Predicate.and`/`or`/`negate`/`not`/`isEqual`,
  `UnaryOperator.identity`; interface owners such as fastutil `Function`
  now resolve inherited runtime intrinsics.
- `Objects.requireNonNullElse`/`requireNonNullElseGet`, `Optional.stream`,
  `Comparator.comparingDouble`/`comparingLong` and `thenComparing*`.
- `Duration.toNanos`/`between`, `ZonedDateTime.now` overloads.
- `AtomicReference`/`AtomicBoolean` plain, opaque, acquire and release
  accessors plus weak CAS / compare-and-exchange variants.
- `java.util.HexFormat`, `SequencedMap`/`SequencedSet`/`SequencedCollection`
  hierarchy metadata, `StackWalker` options/frames, `StampedLock` and
  `java.util.zip.Checksum` interface metadata.

Verification on this host: targeted `jc check` probes for the new helpers and
for fastutil `Function.andThen`/`compose` plus `FloatIterator`/`ShortIterator`
assignability pass; differential e2e probe in
`internal/e2e/java21_helpers_test.go` covers the helpers, `StackWalker`
frames/caller/lock views, and matches HotSpot.

Full reduced Minecraft rerun on the rebased head with `MC_CHECK_TIMEOUT=1800
scripts/check-minecraft.sh` (exit 1, total 315.3 s, compile 291.7 s).
Baseline is the post-#244 master gap summary above:

| Metric | Baseline | After #243 | Delta |
| --- | ---: | ---: | ---: |
| Application dependency classes | 15,857 | 15,857 | 0 |
| JDK dependency classes | 1,777 | 1,778 | +1 |
| Unique missing methods | 235 | 195 | -40 |
| Unique missing fields | 30 | 29 | -1 |
| Unique missing classes | 121 | 115 | -6 |
| Unique compile blockers | 167 | 107 | -60 |
| Compile issues | 556 | 237 | -319 |
| Unsupported dependency entries | 1,063 | 641 | -422 |

The reported missing surface no longer contains the fastutil `Function`
default-method or primitive iterator assignability gaps, nor the `StackWalker`,
`StampedLock`, `HexFormat`, `Sequenced*`, `Objects.requireNonNull*`,
`Optional.stream`, `Comparator.comparingDouble`, `Duration.toNanos`,
`ZonedDateTime.now` or `AtomicReference` helper gaps from this card.


## Update: headless boot/status-ping probe (card #246)

Deterministic probe landed on current master (`32c59d9`, including merged
#243, #244 and #245):

- `scripts/minecraft-headless-probe.sh` prepares the pinned 1.21.11 server
  artifacts and runs `TestMinecraftServerHeadless`.
- `TestMinecraftServerHeadless` runs the dedicated server with `--nogui`,
  `online-mode=false`, loopback `127.0.0.1:25575`, seed `123456789`, reduced
  view/simulation distances and deterministic `server.properties`/`eula.txt`
  inside a fresh `t.TempDir()`. It stops each server with the console `stop`
  command, before `t.TempDir()` cleanup, and compares the normalized startup
  marker `Done (<time>s)! For help, type "help"` plus the raw TCP server-list
  status ping JSON. No client or world rendering is attempted.
- `JC_MINECRAFT_JVM_ONLY=1 scripts/minecraft-headless-probe.sh` passes the
  HotSpot reference half in 5.3 s with marker `Done (Xs)! For help, type
  "help"` and status JSON
  `{"description":"jc-minecraft-probe","players":{"max":4,"online":0},"version":{"name":"1.21.11","protocol":774}}`.
- Full `scripts/minecraft-headless-probe.sh` on this host fails before native
  boot: `jc build -release 21 ... -main net.minecraft.server.Main` exits 1
  with `jc: class not found: com/google/j2objc/annotations/ReflectionSupport
  (not on classpath)`. Therefore native startup marker and status-ping
  comparison have no passing proof yet and no `make tier4` entry is added.

Fresh current-master rerun with `MC_CHECK_TIMEOUT=600
scripts/check-minecraft.sh` on Linux x86_64 (Go 1.22.12, Temurin JDK
21.0.13.1):

- Exit `1` (`supported: false`, `buildable: false`); total `31.631 s`
  (`class load` 2.736 s, `layout` 0.012 s, `build vtables` 2.711 s, `collect
  indy` 0.321 s, `mark monomorphic` 0.034 s, `reachability` 14.755 s, `scan`
  0.396 s, `compile/check` 10.666 s).
- Counts match the #243 table: `15,857` application / `1,778` JDK dependency
  classes, `237` compile issues, `641` unsupported dependency entries, `195`
  missing methods, `29` missing fields, `115` missing classes, `107` unique
  compile blockers.

Remaining prerequisite gaps for native boot/status ping:

- Native build fails first on optional annotation class
  `com/google/j2objc/annotations/ReflectionSupport` (not in the 39 bundled
  libraries); the reduced check also lists 133 `class not found on classpath`
  entries (for example `aQute/bnd/*` annotations), plus optional
  `com/lmax/disruptor` logging paths.
- Current compile issues include missing JDK/runtime surface such as
  `LockSupport.parkNanos`, `Math.clamp`, `Map$Entry.comparingByKey`,
  `FileStore.getUsableSpace`, `Properties.store`, `URLEncoder.encode(String,
  Charset)`, `Executors.newFixedThreadPool(int, ThreadFactory)`,
  `Gson JsonArray.forEach`, `URISyntaxException.<init>` intrinsic arity,
  Netty/SSL constructors, and assorted Swing/Base64/Locale helpers.
- Completed prerequisites #243 (fastutil/Java 21 helper surface), #244
  (Log4j 1.2 bridge, optional Netty/JNA and record `ObjectMethods`) and #245
  (compile phase/memory) are done and removed as blockers of #246. No other
  open Minecraft prerequisite card exists on the board yet; native acceptance
  remains blocked on the gaps above.

`jc bundle` remains the escape hatch for running the unmodified server on a
bundled JVM; it is not counted as native Minecraft support.
