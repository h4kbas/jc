# Minecraft server compatibility report

Target: official Minecraft: Java Edition server `1.21.11` (Java 21).
Status: initial `jc check` gap report complete; native server boot/status-ping
not ported yet.

Minecraft is the flagship headless application target: no client rendering,
but real server bootstrap, registries, networking, world loading and gameplay
depend on Netty, Guava, Gson, Log4j, DataFixerUpper, Brigadier, Authlib,
fastutil, Oshi, JNA and a large JDK surface. Latest `26.4.1` requires Java 25;
`1.21.11` is the newest release matching the Java 21 CI toolchain.

## Reproduce

```sh
make build
scripts/check-minecraft.sh
```

`scripts/check-minecraft.sh` downloads the pinned Mojang server jar into
`build/` (sha1 checked, not committed), unpacks the inner server jar and its
39 bundled libraries, and runs `jc check -json -reduced -release 21` with
`-main net.minecraft.server.Main`. Raw output is written to
`build/minecraft-report/check.json`, `.err` and `.status`.

## Run metadata (2026-12-31)

- Minecraft server: `1.21.11` (`server.jar` 56 MB bundler, inner server jar
  19 MB, 7,163 classes, 39 libraries)
- Base commit: `5bbafa3` plus the check/reachability optimization in this tree
- Host: Linux x86_64, Go 1.27.5, Temurin JDK 21.0.13.1, LLVM 23.1.7
- Command: `JC_CHECK_TIMEOUT=120 jc check -json -reduced -release 21 ...`
- Wall time: `117.800s`
- Exit: `1` (`supported: false`, `buildable: false`)

Phase timings from the JSON report:

| Phase | ms |
| --- | ---: |
| class load | 2,281 |
| layout | 11 |
| build vtables | 2,423 |
| collect indy | 300 |
| mark monomorphic | 34 |
| reachability | 15,517 |
| scan | 364 |
| compile/check | 96,870 |
| total | 117,800 |

## Gap summary

| Metric | Count |
| --- | ---: |
| Application dependency classes | 15,857 |
| JDK dependency classes | 1,777 |
| Unique missing methods | 368 |
| Unique missing fields | 1,146 |
| Unique missing classes | 147 |
| Unique compile blockers | 202 |
| Compile issues | 3,844 |
| Unsupported dependency entries | 4,778 |

Largest categories:

- **fastutil type/interface metadata**: `Function.andThen`/`compose` and many
  generic return-type verifier failures such as `FloatIterator`/`ShortIterator`
  not assignable to `java.util.Iterator` (fastutil 8.5.18).
- **Java 21 collection/function surface**: `java/util/Objects.requireNonNullElse`
  and `requireNonNullElseGet`, `Optional.stream`, `Comparator.comparingDouble`,
  `Consumer.andThen`, `Predicate.and`/`or`, `UnaryOperator.identity`,
  `SequencedMap`/`SequencedSet`, `HexFormat`, `StackWalker`,
  `StampedLock`, `java/util/zip/Checksum`.
- **Logging bridges**: optional `org/apache/log4j` 1.2 classes referenced by
  Minecraft's logging bridges (`Logger`, `Level`, `Priority`, `isEnabledFor`).
- **Netty native/optional paths**: `io/netty/internal/tcnative/SSL`,
  `SSLContext`, `CertificateCallback`, `com/lmax/disruptor` DSL, JNA
  `getWideString`/`toString`, lz4/zstd/brotli optional classes.
- **Time/atomic helpers**: `Duration.toNanos`, `Duration.between`,
  `ZonedDateTime.now`, `AtomicReference.getPlain`,
  `io/netty/internal/tcnative` constants.
- **Minecraft verifier/lowering blockers**: `java/nio/file/Files.writeString`,
  record `ObjectMethods` lowering reporting missing record component fields
  (`ano.sessionService`, `anr$a.resources`, `anr$b.cookie`), and
  `SequencedSet`/fastutil hierarchy checks.

## Check memory/phase fix

Before the fix, full `jc check` on the Minecraft graph reached ~14 GB RSS in
60 s without finishing; `-reduced` reached ~11 GB in 33 s. Heap profiling showed
`buildVtables` duplicating every class's method list into every implemented
interface map (~1.5 GB live in that map build alone for Minecraft): interface
maps now only copy class methods for runtime-defined interfaces with no class
file, while normal interfaces use their declared hierarchy. Call-site virtual
dispatch also filters candidates to types assignable to the call-site owner.
Verifier interface hierarchy traversal now follows builtin interface `Sup`
metadata too (fixing fastutil primitive iterator return-type checks): unique
compile blockers dropped from 296 to 202 and issues from 3,938 to 3,844.
Result: `buildVtables` dropped from ~6.3 s to ~2.4 s and the reduced check
completed in 117.8 s at ~8 GB peak RSS. Compile/check lowering remains the
largest phase (~97 s); reducing that is the next optimization target.

## Port slices

1. **Check baseline** (done): pinned harness and reduced gap report.
2. **Fastutil/Java 21 surface**: fix fastutil interface metadata and the small
   JDK helpers listed above; rerun `scripts/check-minecraft.sh`.
3. **Logging/bootstrap**: pin/implement the Log4j 1.2 bridge surface and
   DataFixerUpper/Brigadier/Authlib gaps that block `Main` initialization.
4. **Headless boot/status ping**: add a focused Minecraft server launch probe
   (`--nogui`, offline mode, fixed port), compare JVM vs native startup log
   marker and a TCP status-ping response, then promote to e2e.
5. **World/console/gameplay**: only after status ping passes.

`jc bundle` remains the escape hatch for running the unmodified server on a
bundled JVM; it is not counted as native Minecraft support.
