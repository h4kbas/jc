#!/bin/sh
# Benchmarks the JBox2D demo against the JVM. Requires scripts/fetch-test-jars.sh.
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
jar="$root/testdata/jars/jbox2d-library-2.2.1.1.jar"
src="$root/examples/physics/Bench.java"
[ -f "$jar" ] || { echo "missing $jar; run scripts/fetch-test-jars.sh" >&2; exit 1; }
tmp="${TMPDIR:-/tmp}/jc-bench"
rm -rf "$tmp" && mkdir -p "$tmp/classes"
javac --release 8 -Xlint:-options -cp "$jar" -d "$tmp/classes" "$src"
echo "java:"
/usr/bin/time -p java -cp "$tmp/classes:$jar" Bench
"$root/build/jc" build -O 3 -cp "$jar" -o "$tmp/bench" "$src" >/dev/null
echo "jc:"
/usr/bin/time -p "$tmp/bench"
