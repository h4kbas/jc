# Conformance

Conformance is tier T5 of [docs/plan.md](plan.md): the official JCK plus a
public differential suite run against HotSpot on the same inputs. The public
suite needs no license; the JCK requires a licensed kit.

## Public differential suite

`testdata/conformance/public-suite.tsv` is the curated public compatibility
suite. Every case is compiled with `javac`, executed on HotSpot, then compiled
with `jc` and executed natively. stdout and the exit code must match exactly.
The manifest covers JLS language semantics, JVM behavior, core library, I/O,
concurrency, security, XML, management, logging, preferences, beans, resources
and compiler-tools probes from the corpus.

Run it with:

```sh
make conformance
# or
scripts/run-conformance.sh
```

The runner requires JDK 21, matching CI and `.mise.toml`. If the active `java`
is a different major version (for example host OpenJDK 27), it fails before
running tests with an explicit JDK 21 requirement instead of reporting false
native conformance failures from version-dependent preview, class-file or
vendor output. Switch to JDK 21 (for example `mise install java`) and rerun.

The runner executes `TestPublicConformance` (the manifest above),
`TestBytecodeConformance` and `TestBytecodeConformanceRejects` (generated
class files valid on HotSpot and malformed files rejected by both),
`TestConformanceTierScripts` (fast runner/JCK adapter contract self-test), and
`TestDifferentialFuzz` (seeded random Java programs diffed against HotSpot).
Set `JC_CONFORMANCE_FULL=1` to include the full `testdata/corpus` gate
(`TestCorpus`).

Environment controls:

- `JC_CONFORMANCE_OUT` or `--out <dir>`: report directory (default
  `build/conformance`).
- `JC_CONFORMANCE_MANIFEST`: alternate manifest (relative paths resolve from
  the repository root; absolute paths are accepted).
- `JC_DIFF_FUZZ`, `JC_DIFF_FUZZ_SEED`: fuzz count and base seed.
- `JC_CONFORMANCE_FULL=1`: include `TestCorpus` in the same run.
- `--public-only`: skip the JCK stage even if configured.
- `--require-jck`: fail if a licensed JCK run is not configured or fails.

The manifest format is tab-separated:

```text
# category	source path	main class
language	testdata/corpus/LambdaBasics.java	LambdaBasics
```

A source may have a leading `// release: N` or `// preview: true` header and a
sibling `<name>.resources` directory, following the corpus conventions. The
main-class column is passed explicitly to both HotSpot and `jc build -main`, so
sources with multiple entry classes work (see
`testdata/conformance/MultiMainProbe.java`). Add new public probes either to
the corpus and this manifest, or to standalone files listed in a custom
manifest.

The runner writes `report.md`, `public.txt`, and the JCK log/directory under the
output directory. `build/` is ignored by git.

## Official JCK

The official JCK is distributed under license from Oracle and its JavaTest
harness launches tests on a JVM. `jc` produces native binaries, so the
repository ships a license-gated adapter rather than bundling the JCK or
pretending a bundled HotSpot run is a native pass.

1. Obtain the JCK and accept its license directly with Oracle.
2. Export or select standalone JCK test programs (each with a `main` method)
   and provide either:
   - `JCK_MANIFEST=/path/to/jck-tests.tsv`, in the same tab-separated format
     as the public suite, or
   - `JCK_TESTS=/path/to/tests`, a directory of `.java` standalone test
     programs (the adapter derives package/main class names), or
   - `$JCK_HOME/jc-conformance.tsv` inside a licensed kit.
3. Set `JCK_LICENSE_ACCEPTED=1` to confirm the license has been accepted. The
   adapter does not store or infer license acceptance.
4. Optionally set `JCK_HOME` to the kit installation; it is recorded in the
   run metadata for auditability.
5. Run:

```sh
make conformance-jck
# or
scripts/run-jck.sh --out build/conformance/jck
```

The adapter runs the same differential harness as the public suite with the
manifest set to the JCK subset. A `JCK_TESTS` tree may contain same-named files
in different packages; the generated manifest keys cases by package main class
and source path. If license acceptance or a manifest/tests source is missing,
it exits 2 with a skip message. `scripts/run-conformance.sh` records the JCK
stage as `SKIPPED` in that case, and as `PASS` or `FAIL` once configured. Exit
status `0` means every executed test matched HotSpot.

The JCK JavaTest report format is not consumed directly; keep the exported
standalone test list in the manifest so each run is reproducible and audited in
the generated `report.md`.

## Current scope

The public suite is the ongoing conformance baseline. The interim native report
is committed at [docs/conformance-report.md](conformance-report.md): it records
a `PASS` for the public differential suite on `x86_64-unknown-linux-gnu` and
explicitly records the official JCK as **BLOCKED / NOT RUN** because no
licensed JCK kit is available. This is not an official JCK pass and no
`jc bundle` run counts as a native result.

The official JCK remains gated on licensed access and on exporting/mapping its
tests to standalone programs for a native compiler; until a licensed kit is
provided, the public differential suite is the runnable gate. Once the kit is
available, run `scripts/run-jck.sh` or `scripts/run-conformance.sh --require-jck`
with the commands in the report and update the committed report with the
actual native JCK result.
