# Benchmarks

## W10 benchmark corpus

`benchmarks/Corpus.java` is the performance corpus used by the W10 target and
perf CI. It contains ten deterministic, self-contained workloads covering
integer and floating-point math, arrays, branching, sorting, search and byte
memory. Each workload warms up HotSpot once, then reports the median of three
timed runs; the harness verifies that the printed checksum matches HotSpot
bit-for-bit. `jcbench` runs each workload in multiple independent process pairs
(three by default, five in CI) and keeps the fastest time per runtime so
transient shared-runner contention does not trip the ratio gates.

Published run (`linux/amd64`, OpenJDK 21.0.13.1, `jc build -O 3`, single
process per runtime):

| Benchmark | Category | HotSpot (ms) | jc (ms) | jc/HotSpot |
| --- | --- | ---: | ---: | ---: |
| arith | compute | 75.2 | 88.6 | 1.18x |
| arrays | memory | 40.7 | 61.0 | 1.50x |
| sieve | memory | 39.2 | 38.7 | 0.99x |
| mandelbrot | math | 64.9 | 70.0 | 1.08x |
| nbody | math | 34.0 | 38.9 | 1.14x |
| selection | sorting | 80.2 | 95.6 | 1.19x |
| quicksort | sorting | 67.4 | 105.3 | 1.56x |
| matrix | math | 50.7 | 63.2 | 1.25x |
| bsearch | search | 68.7 | 70.7 | 1.03x |
| cipher | memory | 67.7 | 93.9 | 1.39x |

Geometric mean: **1.22x HotSpot**. All ten workloads are inside the 1.5-2x
target, and every checksum matches HotSpot.

The corpus is supported by two W10 compiler changes:

- Generated code now checks the safepoint stop flag inline at method entry and
  loop backedges, calling `jc_safepoint_poll` only when a stop is actually in
  progress instead of taking a runtime call on every backedge.
- Normal builds run `opt -O<level>` over the generated Java IR before `llc`
  (LTO/PGO already did this on the merged module); without the middle-end pass
  Java locals stayed in stack slots and loops/ineffective accesses were not
  promoted or simplified.

## Perf CI gates

`cmd/jcbench` builds and runs the corpus against HotSpot and enforces:

- every workload checksum equals HotSpot;
- every workload `jc/HotSpot` ratio is at most `2.0x`;
- the geometric mean ratio is at most `1.50x`;
- no workload regresses past `max(baseline * 1.35, baseline + 0.35)` against
  `benchmarks/baseline.json`.

`.github/workflows/perf.yml` runs the gate on pull requests and pushes and
uploads `results.md`/`results.json`. Run it locally with:

```sh
make bench
# or directly:
go run ./cmd/jcbench -jc ./build/jc -baseline benchmarks/baseline.json -out build/bench
```

Refresh the baseline after an intentional performance improvement:

```sh
go run ./cmd/jcbench -jc ./build/jc -baseline benchmarks/baseline.json \
  -update-baseline
```

## JBox2D stress benchmark

`scripts/bench.sh` (`make bench-jbox2d`) remains a separate large-workload
stress benchmark: 801 bodies, 900 steps of the JBox2D physics engine. It is
dominated by runtime call and allocation overhead rather than the generated
loops covered by the target corpus, so it is tracked for regression trends but
is not part of the W10 ratio gate.
