#!/bin/sh
# Runs the public differential conformance suite against HotSpot and, when a
# licensed JCK manifest/tests directory is configured, the JCK adapter.
#
# Public suite:
#   TestPublicConformance (testdata/conformance/public-suite.tsv)
#   TestBytecodeConformance (generated class files, valid diffed vs HotSpot)
#   TestBytecodeConformanceRejects (malformed class files rejected by both)
#   TestConformanceTierScripts (runner/JCK adapter contract self-test)
#   TestDifferentialFuzz (seeded random Java programs diffed vs HotSpot)
#
# Requires JDK 21 (matching CI and mise.toml); the runner fails before running
# tests when the active Java is a different major version.
#
# Set JC_CONFORMANCE_FULL=1 to also run the full testdata/corpus gate
# (TestCorpus). Reports and logs are written to build/conformance by default
# (override with JC_CONFORMANCE_OUT or --out).
#
# JCK is skipped unless JCK_LICENSE_ACCEPTED=1 plus JCK_MANIFEST, JCK_TESTS or
# JCK_HOME is configured. Pass --require-jck to make a missing JCK fail.
set -eu

root="$(cd "$(dirname "$0")/.." && pwd)"
out="${JC_CONFORMANCE_OUT:-$root/build/conformance}"
require_jck=0
public_only=0
jck_only=0

while [ $# -gt 0 ]; do
  case "$1" in
    --out)
      [ $# -ge 2 ] || { echo "--out requires a directory" >&2; exit 2; }
      out="$2"; shift 2 ;;
    --require-jck)
      require_jck=1; shift ;;
    --public-only)
      public_only=1; shift ;;
    --jck-only)
      jck_only=1; shift ;;
    -h|--help)
      sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
      exit 0 ;;
    *)
      echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done

if ! command -v java >/dev/null 2>&1; then
  echo "conformance requires JDK 21 (matching CI and mise.toml), but java was not found in PATH." >&2
  echo "Install JDK 21 (for example: mise install java), then rerun this script." >&2
  exit 1
fi
java_version="$(java -version 2>&1 | sed -n '1s/.*version "\([^"]*\)".*/\1/p')"
java_major=""
case "$java_version" in
  1.*)
    java_major="${java_version#1.}"
    java_major="${java_major%%.*}" ;;
  '')
    ;;
  *)
    java_major="${java_version%%.*}" ;;
esac
case "$java_major" in
  ''|*[!0-9]*)
    echo "unable to determine the active Java major version from: $(java -version 2>&1 | head -n 1)" >&2
    echo "conformance requires JDK 21 (matching CI and mise.toml)." >&2
    exit 1 ;;
esac
if [ "$java_major" != "21" ]; then
  echo "conformance requires JDK 21 (matching CI and mise.toml); active Java is ${java_version} (major ${java_major})." >&2
  echo "Switch to JDK 21 (for example: mise install java) before running the conformance suite." >&2
  exit 1
fi

mkdir -p "$out"
public_status="SKIPPED"
public_log="$out/public.txt"
jck_status="SKIPPED"
jck_reason="JCK license/kit not configured"
jck_log="$out/jck.txt"

if [ "$jck_only" != "1" ]; then
  run_pattern='^(TestPublicConformance|TestBytecodeConformance|TestBytecodeConformanceRejects|TestConformanceTierScripts|TestDifferentialFuzz)$'
  if [ "${JC_CONFORMANCE_FULL:-0}" = "1" ]; then
    run_pattern='^(TestPublicConformance|TestBytecodeConformance|TestBytecodeConformanceRejects|TestConformanceTierScripts|TestDifferentialFuzz|TestCorpus)$'
  fi
  echo "== public differential suite"
  if (cd "$root" && \
      JC_PUBLIC_CONFORMANCE=1 \
      JC_DIFF_FUZZ="${JC_DIFF_FUZZ:-40}" \
      JC_DIFF_FUZZ_SEED="${JC_DIFF_FUZZ_SEED:-1}" \
      go test ./internal/e2e -run "$run_pattern" -count=1 -v -timeout 60m) \
      > "$public_log" 2>&1; then
    public_status="PASS"
  else
    public_status="FAIL"
  fi
  tail -n 25 "$public_log" || true
  echo "   public suite: $public_status ($public_log)"
fi

jck_configured=0
if [ -n "${JCK_MANIFEST:-}" ] || [ -n "${JCK_TESTS:-}" ] || [ -n "${JCK_HOME:-}" ]; then
  jck_configured=1
fi

if [ "$public_only" = "1" ]; then
  jck_status="SKIPPED"
  jck_reason="not run: --public-only requested"
  {
    echo "Official JCK not run: --public-only requested."
    echo "No native JCK pass is claimed. See docs/conformance.md and docs/conformance-report.md."
  } > "$jck_log"
elif [ "$jck_configured" = "1" ]; then
  echo "== official JCK adapter"
  if (cd "$root" && "$root/scripts/run-jck.sh" --out "$out/jck") > "$jck_log" 2>&1; then
    jck_status="PASS"
  else
    code=$?
    if [ "$code" = "2" ]; then
      jck_status="SKIPPED"
      jck_reason="$(head -n 1 "$jck_log")"
    else
      jck_status="FAIL"
      jck_reason="see $jck_log"
    fi
  fi
  tail -n 20 "$jck_log" || true
  echo "   JCK: $jck_status ($jck_log)"
else
  jck_reason="blocked: no licensed JCK kit/license configured"
  {
    echo "Official JCK not run: $jck_reason."
    echo "The official JCK requires a license. Accept it, then set"
    echo "JCK_LICENSE_ACCEPTED=1 and provide the extracted test manifest or"
    echo "tests directory. See docs/conformance.md."
    echo "No native JCK pass is claimed; the public differential suite is not the JCK."
  } > "$jck_log"
  if [ "$require_jck" = "1" ]; then
    jck_status="FAIL"
  fi
fi

if [ "$public_status" = "FAIL" ] || [ "$jck_status" = "FAIL" ]; then
  overall="FAIL"
elif [ "$require_jck" = "1" ] && [ "$jck_status" != "PASS" ]; then
  overall="FAIL"
else
  overall="PASS"
fi

jck_pass="no"
if [ "$jck_status" = "PASS" ]; then
  jck_pass="yes (licensed JCK adapter)"
fi
cat > "$out/report.md" <<EOF
# Conformance report

- commit: $(cd "$root" && git rev-parse --short HEAD 2>/dev/null || echo unknown)
- generated: $(date -u '+%Y-%m-%dT%H:%M:%SZ')
- host: $(uname -srm 2>/dev/null || echo unknown)
- host go target: $(go env GOOS 2>/dev/null || echo unknown)/$(go env GOARCH 2>/dev/null || echo unknown)
- go: $(go version 2>/dev/null || echo unavailable)
- java: $(java -version 2>&1 | head -n 1 || echo unavailable)
- llc: $(llc --version 2>/dev/null | grep -m1 'version' || echo unavailable)
- clang: $(clang --version 2>/dev/null | head -n 1 || echo unavailable)
- overall: $overall

## Public differential suite

- status: $public_status
- log: public.txt
- full corpus: ${JC_CONFORMANCE_FULL:-0}

## Official JCK

- status: $jck_status
- official JCK pass: $jck_pass
- reason: $jck_reason
- log: jck.txt
- note: Public differential results are not an official JCK pass; no jc bundle result is counted.
EOF

echo "report: $out/report.md"
[ "$overall" = "PASS" ]
