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

if [ "$public_only" != "1" ] && [ "$jck_configured" = "1" ]; then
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
elif [ "$public_only" != "1" ]; then
  {
    echo "JCK not run: no JCK_MANIFEST, JCK_TESTS or JCK_HOME configured."
    echo "The official JCK requires a license. Accept it, then set"
    echo "JCK_LICENSE_ACCEPTED=1 and provide the extracted test manifest or"
    echo "tests directory. See docs/conformance.md."
  } > "$jck_log"
  if [ "$require_jck" = "1" ]; then
    jck_status="FAIL"
    jck_reason="JCK license/kit not configured"
  fi
fi

if [ "$public_status" = "FAIL" ] || [ "$jck_status" = "FAIL" ]; then
  overall="FAIL"
elif [ "$require_jck" = "1" ] && [ "$jck_status" != "PASS" ]; then
  overall="FAIL"
else
  overall="PASS"
fi

cat > "$out/report.md" <<EOF
# Conformance report

- commit: $(cd "$root" && git rev-parse --short HEAD 2>/dev/null || echo unknown)
- generated: $(date -u '+%Y-%m-%dT%H:%M:%SZ')
- go: $(go version 2>/dev/null || echo unavailable)
- java: $(java -version 2>&1 | head -n 1 || echo unavailable)
- overall: $overall

## Public differential suite

- status: $public_status
- log: public.txt
- full corpus: ${JC_CONFORMANCE_FULL:-0}

## Official JCK adapter

- status: $jck_status
- reason: $jck_reason
- log: jck.txt
EOF

echo "report: $out/report.md"
[ "$overall" = "PASS" ]
