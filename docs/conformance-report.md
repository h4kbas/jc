# Native conformance report (interim)

Status: **public native differential suite PASS; official JCK BLOCKED / NOT RUN**.
This is an interim report, not an official JCK certification or pass.

## Summary

| Gate | Status | Notes |
| --- | --- | --- |
| Public differential suite (`TestPublicConformance`) | PASS | 51/51 manifest cases match HotSpot stdout and exit code |
| Bytecode conformance (`TestBytecodeConformance`) | PASS | 5 generated valid class-file cases |
| Bytecode rejection (`TestBytecodeConformanceRejects`) | PASS | 20 malformed class-file cases rejected by both HotSpot and jc |
| Runner/JCK adapter contract (`TestConformanceTierScripts`) | PASS | 6 adapter contract subtests |
| Differential fuzz (`TestDifferentialFuzz`) | PASS | 40/40 seeded programs, seed base 1 |
| Official JCK | BLOCKED / NOT RUN | No licensed JCK kit or accepted license in runner; not a JCK pass |

No `jc bundle` run is used or counted as native conformance.

## Run metadata

- date: `2026-12-30T19:26:56Z`
- commit: `d2ecdf4` (base before this report commit)
- host: `Linux 6.18.69-1-cachyos-lts x86_64`
- host target: `x86_64-unknown-linux-gnu`
- go: `go1.27.5-X:nodwarf5 linux/amd64`
- java: `openjdk 21.0.13.1 2026-11-17 LTS` (Temurin)
- llc/LLVM: `23.1.7`
- clang: `23.1.7`
- manifest: `testdata/conformance/public-suite.tsv`
- wall time: `114.353s` (public conformance Go test)
- overall: `PASS`

The run uses JDK 21 to match CI and `.mise.toml`: the preview cases pass
`--release 21 --enable-preview`, and the unsupported class-file major-version
fixture is derived at runtime to be newer than both HotSpot and jc's parser
(70 on this run). `scripts/run-conformance.sh` now rejects non-JDK-21 hosts
before running tests with an explicit JDK 21 requirement. Running the suite
under JDK 27 otherwise produces harness mismatches (preview release check,
accepted class-file versions, and vendor-version output changes) rather than
native conformance failures.

Other supported host targets (for example macOS arm64/x86_64 and Linux
aarch64) were not executed for this interim report because the runner is
Linux x86_64. The public suite and report command can be rerun on each host.

## Official JCK status

**NOT RUN — blocked on licensed JCK access.**

The official JCK is distributed by Oracle under its license and its JavaTest
harness targets a JVM. No `JCK_HOME`, `JCK_MANIFEST`, `JCK_TESTS` export or
accepted `JCK_LICENSE_ACCEPTED=1` kit is available in this runner. We did not
self-accept the license, fabricate a JCK result, or substitute `jc bundle` for
a native run. The license-gated adapter in `scripts/run-jck.sh` is ready for an
exported standalone JCK manifest/tree; once a licensed kit is provided, run the
JCK commands below and replace this blocked status with the actual native
result.

## Reproducible commands

Public native differential report on the current host:

```sh
make build
scripts/run-conformance.sh --public-only --out build/conformance
cat build/conformance/report.md
```

This writes `build/conformance/report.md` and `build/conformance/public.txt`.
The script records host target, toolchain versions, public status and an
explicit `official JCK pass: no` unless a licensed JCK adapter actually passes.

Licensed official JCK run (after accepting Oracle's license and providing a kit):

```sh
export JCK_LICENSE_ACCEPTED=1
export JCK_HOME=/path/to/licensed-jck
# or: export JCK_MANIFEST=/path/to/jck-tests.tsv
# or: export JCK_TESTS=/path/to/extracted-jck-tests
scripts/run-jck.sh --out build/conformance/jck
# Or run public + JCK together and require JCK to pass:
scripts/run-conformance.sh --require-jck --out build/conformance
```

The full corpus can be included with `JC_CONFORMANCE_FULL=1`. The adapter
compares each exported JCK standalone test against HotSpot on stdout and exit
code, mirroring the public suite; a missing license/kit exits 2 as skipped.
