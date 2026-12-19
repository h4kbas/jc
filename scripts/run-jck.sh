#!/bin/sh
# License-gated adapter for running official JCK test programs with jc and
# comparing them against HotSpot.
#
# The JCK is distributed under the Oracle Technology Network license and its
# JavaTest harness launches tests on a JVM. jc is a native compiler, so this
# adapter consumes an exported manifest of standalone JCK test programs:
#
#   JCK_LICENSE_ACCEPTED=1 JCK_MANIFEST=/path/to/jck-tests.tsv scripts/run-jck.sh
#
# or a directory tree of standalone .java test programs:
#
#   JCK_LICENSE_ACCEPTED=1 JCK_TESTS=/path/to/extracted-jck-src scripts/run-jck.sh
#
# Manifest format (tab-separated, relative paths resolve from repo root):
#   <category>\t<source path>\t<main class>
#
# Set JCK_HOME to the licensed JCK installation; it is recorded in the log.
# With no license acceptance or no tests, the script exits 2 (skipped) so the
# public suite can still run via scripts/run-conformance.sh.
set -eu

root="$(cd "$(dirname "$0")/.." && pwd)"
out="${JCK_CONFORMANCE_OUT:-$root/build/conformance/jck}"
manifest="${JCK_MANIFEST:-}"
tests="${JCK_TESTS:-}"

while [ $# -gt 0 ]; do
  case "$1" in
    --out)
      [ $# -ge 2 ] || { echo "--out requires a directory" >&2; exit 2; }
      out="$2"; shift 2 ;;
    --manifest)
      [ $# -ge 2 ] || { echo "--manifest requires a path" >&2; exit 2; }
      manifest="$2"; shift 2 ;;
    --tests)
      [ $# -ge 2 ] || { echo "--tests requires a directory" >&2; exit 2; }
      tests="$2"; shift 2 ;;
    -h|--help)
      sed -n '2,25p' "$0" | sed 's/^# \{0,1\}//'
      exit 0 ;;
    *)
      echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

case "${JCK_LICENSE_ACCEPTED:-}" in
  1|true|yes|YES) ;;
  *)
    echo "JCK not run: set JCK_LICENSE_ACCEPTED=1 only after accepting the JCK license."
    exit 2 ;;
esac

if [ -n "${JCK_HOME:-}" ] && [ ! -d "${JCK_HOME}" ]; then
  echo "JCK_HOME is not a directory: ${JCK_HOME}" >&2
  exit 2
fi

mkdir -p "$out"
generated=""
if [ -z "$manifest" ] && [ -n "$tests" ]; then
  [ -d "$tests" ] || { echo "JCK_TESTS is not a directory: $tests" >&2; exit 2; }
  generated="$out/jck-tests.tsv"
  : > "$generated"
  find "$tests" -type f -name '*.java' -print | sort | while IFS= read -r src; do
    base="$(basename "$src" .java)"
    pkg="$(sed -n 's/^[[:space:]]*package[[:space:]]\{1,\}\([A-Za-z0-9_.]*\)[[:space:]]*;.*/\1/p' "$src" | head -n 1)"
    main="$base"
    if [ -n "$pkg" ]; then
      main="$pkg.$base"
    fi
    printf 'jck\t%s\t%s\n' "$(cd "$(dirname "$src")" && pwd)/$(basename "$src")" "$main" >> "$generated"
  done
  if [ ! -s "$generated" ]; then
    echo "JCK_TESTS contains no .java test programs: $tests" >&2
    exit 2
  fi
  manifest="$generated"
fi

if [ -z "$manifest" ] && [ -n "${JCK_HOME:-}" ]; then
  for candidate in \
    "$JCK_HOME/jc-conformance.tsv" \
    "$JCK_HOME/conformance/jc-conformance.tsv"; do
    if [ -f "$candidate" ]; then
      manifest="$candidate"
      break
    fi
  done
fi

if [ -z "$manifest" ]; then
  echo "JCK not run: set JCK_MANIFEST, JCK_TESTS or a JCK_HOME containing jc-conformance.tsv."
  exit 2
fi
[ -f "$manifest" ] || { echo "JCK manifest not found: $manifest" >&2; exit 2; }

{
  echo "JCK adapter run"
  echo "  license: accepted by JCK_LICENSE_ACCEPTED"
  echo "  JCK_HOME: ${JCK_HOME:-not set}"
  echo "  manifest: $manifest"
} > "$out/jck-meta.txt"
cat "$out/jck-meta.txt"

if (cd "$root" && \
    JC_PUBLIC_CONFORMANCE=1 \
    JC_CONFORMANCE_MANIFEST="$manifest" \
    go test ./internal/e2e -run '^TestPublicConformance$' -count=1 -v -timeout 60m) \
    > "$out/jck-tests.txt" 2>&1; then
  status=0
else
  status=$?
fi
cat "$out/jck-tests.txt"
exit "$status"
