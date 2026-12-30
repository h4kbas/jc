#!/bin/sh
# Compiles the minimal Android API stubs used by OkHttp compatibility checks
# and native tests into a jar. Usage: scripts/build-okhttp-stubs.sh <out.jar>
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:?usage: scripts/build-okhttp-stubs.sh <out.jar>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/classes" "$(dirname "$out")"
sources="$(find "$root/testdata/okhttp-stubs" -name '*.java' | sort)"
# shellcheck disable=SC2086
javac --release 8 -Xlint:-options -d "$tmp/classes" $sources
jar cf "$tmp/stubs.jar" -C "$tmp/classes" .
mv "$tmp/stubs.jar" "$out"
