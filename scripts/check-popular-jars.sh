#!/bin/sh
# Runs `jc check -json` against a matrix of popular Java jars and applications.
# Raw reports are written to build/check-report/<name>.json (.err/.status too).
#
# Usage:
#   scripts/check-popular-jars.sh                 # check all artifacts
#   scripts/check-popular-jars.sh --native        # also native build/run supported probes
#   scripts/check-popular-jars.sh --native --fast # fast native parity gate set
#   scripts/check-popular-jars.sh GuavaProbe ...  # selected artifacts
#
# Set JC_CHECK_SKIP_ES=1 to skip the large Elasticsearch distribution.
# Set JC_CHECK_TIMEOUT=<seconds> to bound each check probe with `timeout` and
# report the timed-out phase.
# Set JC_NATIVE_TIMEOUT=<seconds> to bound each native build/run with `timeout`.
# Reduced-graph mode is on by default for CI reports; set JC_CHECK_REDUCED=0 for
# the full classpath-wide check (slower on dense optional-JAR graphs).
#
# Optional Android classpath handling:
# OkHttp 4.12.0 links against Android APIs newer than the old pinned
# android-4.1.1.4.jar (NetworkSecurityPolicy, X509TrustManagerExtensions,
# SSLSockets) plus Build/Log/SuppressLint used for platform detection.
# testdata/okhttp-stubs supplies minimal test-only Android stubs; this script
# compiles them into $JARS/android-compat-stubs.jar and puts that jar on the
# OkHttpProbe classpath instead of the large obsolete Android artifact.
# `jc check` reports any other missing optional classes as unsupported
# dependencies, and native `jc build` emits throwing stubs for methods that
# touch unresolved optional Android/mobile/TLS-provider classes instead of
# aborting during class loading. Real JDK/TLS/library gaps still fail the build.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

NATIVE=0
FAST=0
while [ $# -gt 0 ]; do
  case "$1" in
    --native) NATIVE=1 ;;
    --fast) FAST=1; NATIVE=1 ;;
    --no-native) NATIVE=0 ;;
    -h|--help)
      sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'
      exit 0
      ;;
    --*)
      echo "unknown option: $1" >&2
      exit 2
      ;;
    *) break ;;
  esac
  shift
done

ONLY="$*"
if [ "$FAST" = 1 ] && [ -z "$ONLY" ]; then
  ONLY="CommonsLangProbe SQLiteProbe JacksonCoreApp GsonApp GuavaProbe JacksonProbe GsonProbe CommonsCLIProbe CommonsMathProbe BcryptProbe JsonSimpleProbe Slf4jSimpleProbe"
fi

JARS="$root/testdata/jars/report"
if [ "$FAST" = 1 ]; then
  # The fast parity probes use the fixtures from scripts/fetch-test-jars.sh plus
  # Guava's annotation jars fetched below.
  JARS="$root/testdata/jars"
fi
ES_DIR="$root/testdata/jars/es/elasticsearch-8.13.4"
ES_TAR="$root/testdata/jars/es/es.tar.gz"
OUT="${JC_CHECK_OUT:-$root/build/check-report}"
STUBS_JAR="$JARS/android-compat-stubs.jar"
JC="${JC:-$root/build/jc}"
mkdir -p "$JARS" "$OUT"

if [ ! -x "$JC" ]; then
  make build
fi

if ! javac -version >/dev/null 2>&1; then
  for dir in "${JAVA_HOME:-}/bin" /opt/homebrew/opt/openjdk*/bin /usr/local/opt/openjdk*/bin; do
    if [ -x "$dir/javac" ] && "$dir/javac" -version >/dev/null 2>&1; then
      PATH="$dir:$PATH"
      export PATH
      break
    fi
  done
fi
if ! javac -version >/dev/null 2>&1; then
  echo "javac not found; set JAVA_HOME or add a JDK to PATH" >&2
  exit 1
fi

# Rebuild the minimal Android API stubs used by OkHttpProbe.
"$root/scripts/build-okhttp-stubs.sh" "$STUBS_JAR"

mirrors="
https://repo1.maven.org/maven2
https://repo.maven.apache.org/maven2
https://maven-central.storage-download.googleapis.com/maven2
"

fetch_maven() {
  path="$1"
  out="$JARS/$(basename "$path")"
  [ -s "$out" ] && return 0
  tmp="$out.tmp.$$"
  for base in $mirrors; do
    if curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 --max-time 180 \
      "$base/$path" -o "$tmp"; then
      if [ -s "$tmp" ] && [ "$(dd if="$tmp" bs=1 count=2 2>/dev/null)" = "PK" ]; then
        mv "$tmp" "$out"
        return 0
      fi
    fi
    rm -f "$tmp"
  done
  echo "failed to download $path from all mirrors" >&2
  return 1
}

fetch_elasticsearch() {
  [ -d "$ES_DIR" ] && return 0
  case "$(uname -s)-$(uname -m)" in
    Linux-x86_64|Linux-amd64) es_platform=linux-x86_64 ;;
    Linux-aarch64|Linux-arm64) es_platform=linux-aarch64 ;;
    Darwin-x86_64) es_platform=darwin-x86_64 ;;
    Darwin-arm64) es_platform=darwin-aarch64 ;;
    *) echo "unsupported Elasticsearch host: $(uname -s)-$(uname -m)" >&2; return 1 ;;
  esac
  mkdir -p "$(dirname "$ES_TAR")"
  if [ ! -s "$ES_TAR" ]; then
    curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 --max-time 900 \
      "https://artifacts.elastic.co/downloads/elasticsearch/elasticsearch-8.13.4-$es_platform.tar.gz" \
      -o "$ES_TAR"
  fi
  tar xzf "$ES_TAR" -C "$(dirname "$ES_DIR")"
}

run_limited() {
  limit="$1"
  shift
  if [ -n "$limit" ] && command -v timeout >/dev/null 2>&1; then
    timeout "$limit" "$@"
  else
    "$@"
  fi
}

reduced_flag=""
if [ "${JC_CHECK_REDUCED:-1}" = "1" ]; then
  reduced_flag="-reduced"
fi

jc_check() {
  if [ -n "${JC_CHECK_TIMEOUT:-}" ]; then
    run_jc_check "$JC" check -json $reduced_flag -timeout "$JC_CHECK_TIMEOUT" "$@"
  else
    run_jc_check "$JC" check -json $reduced_flag "$@"
  fi
}

run_jc_check() {
  if [ -n "${JC_CHECK_TIMEOUT:-}" ] && command -v timeout >/dev/null 2>&1; then
    # jc enforces -timeout itself and emits a JSON timeout report; keep an
    # external hard limit with a small grace period for stuck processes.
    timeout -k 5 "$((JC_CHECK_TIMEOUT + 15))" "$@"
  else
    "$@"
  fi
}

json_true() {
  grep -Eq "\"$2\"[[:space:]]*:[[:space:]]*true" "$1" 2>/dev/null
}

# Core dependency jars.
if [ "$FAST" != 1 ]; then
for path in \
  com/google/guava/guava/33.0.0-jre/guava-33.0.0-jre.jar \
  com/fasterxml/jackson/core/jackson-databind/2.17.1/jackson-databind-2.17.1.jar \
  com/fasterxml/jackson/core/jackson-core/2.17.1/jackson-core-2.17.1.jar \
  com/fasterxml/jackson/core/jackson-annotations/2.17.1/jackson-annotations-2.17.1.jar \
  com/google/code/gson/gson/2.10.1/gson-2.10.1.jar \
  io/netty/netty-common/4.1.108.Final/netty-common-4.1.108.Final.jar \
  io/netty/netty-buffer/4.1.108.Final/netty-buffer-4.1.108.Final.jar \
  io/netty/netty-transport/4.1.108.Final/netty-transport-4.1.108.Final.jar \
  io/netty/netty-resolver/4.1.108.Final/netty-resolver-4.1.108.Final.jar \
  io/netty/netty-codec/4.1.108.Final/netty-codec-4.1.108.Final.jar \
  io/netty/netty-handler/4.1.108.Final/netty-handler-4.1.108.Final.jar \
  io/netty/netty-codec-http/4.1.108.Final/netty-codec-http-4.1.108.Final.jar \
  io/netty/netty-transport-native-unix-common/4.1.108.Final/netty-transport-native-unix-common-4.1.108.Final.jar \
  org/springframework/spring-core/6.1.8/spring-core-6.1.8.jar \
  org/springframework/spring-jcl/6.1.8/spring-jcl-6.1.8.jar \
  org/springframework/spring-beans/6.1.8/spring-beans-6.1.8.jar \
  org/springframework/spring-context/6.1.8/spring-context-6.1.8.jar \
  org/springframework/spring-aop/6.1.8/spring-aop-6.1.8.jar \
  org/springframework/spring-expression/6.1.8/spring-expression-6.1.8.jar \
  com/squareup/okhttp3/okhttp/4.12.0/okhttp-4.12.0.jar \
  com/squareup/okio/okio-jvm/3.6.0/okio-jvm-3.6.0.jar \
  org/apache/logging/log4j/log4j-core/2.23.1/log4j-core-2.23.1.jar \
  org/apache/logging/log4j/log4j-api/2.23.1/log4j-api-2.23.1.jar \
  org/slf4j/slf4j-api/2.0.13/slf4j-api-2.0.13.jar \
  org/junit/jupiter/junit-jupiter-api/5.10.2/junit-jupiter-api-5.10.2.jar \
  org/junit/jupiter/junit-jupiter-engine/5.10.2/junit-jupiter-engine-5.10.2.jar \
  org/junit/platform/junit-platform-commons/1.10.2/junit-platform-commons-1.10.2.jar \
  org/junit/platform/junit-platform-engine/1.10.2/junit-platform-engine-1.10.2.jar \
  org/junit/platform/junit-platform-launcher/1.10.2/junit-platform-launcher-1.10.2.jar \
  org/opentest4j/opentest4j/1.3.0/opentest4j-1.3.0.jar \
  org/apiguardian/apiguardian-api/1.1.2/apiguardian-api-1.1.2.jar \
  org/xerial/sqlite-jdbc/3.45.3.0/sqlite-jdbc-3.45.3.0.jar \
  org/apache/lucene/lucene-core/9.9.2/lucene-core-9.9.2.jar \
  org/apache/lucene/lucene-analysis-common/9.9.2/lucene-analysis-common-9.9.2.jar \
  com/h2database/h2/2.2.224/h2-2.2.224.jar \
  org/jetbrains/kotlin/kotlin-stdlib/2.0.0/kotlin-stdlib-2.0.0.jar \
  org/jetbrains/kotlin/kotlin-reflect/2.0.0/kotlin-reflect-2.0.0.jar \
  org/jetbrains/kotlin/kotlin-compiler-embeddable/2.0.0/kotlin-compiler-embeddable-2.0.0.jar \
  org/apache/groovy/groovy/4.0.21/groovy-4.0.21.jar \
  org/jetbrains/annotations/24.1.0/annotations-24.1.0.jar \
  com/lmax/disruptor/3.4.4/disruptor-3.4.4.jar \
  org/osgi/org.osgi.core/6.0.0/org.osgi.core-6.0.0.jar \
  org/fusesource/jansi/jansi/2.4.0/jansi-2.4.0.jar \
  org/crac/crac/1.5.0/crac-1.5.0.jar \
  io/projectreactor/tools/blockhound/1.0.11.RELEASE/blockhound-1.0.11.RELEASE.jar \
  org/reactivestreams/reactive-streams/1.0.4/reactive-streams-1.0.4.jar \
  jakarta/ejb/jakarta.ejb-api/4.0.1/jakarta.ejb-api-4.0.1.jar \
  jakarta/annotation/jakarta.annotation-api/2.1.1/jakarta.annotation-api-2.1.1.jar \
  org/locationtech/jts/jts-core/1.19.0/jts-core-1.19.0.jar \
  com/thoughtworks/xstream/xstream/1.4.20/xstream-1.4.20.jar \
  xmlpull/xmlpull/1.1.3.1/xmlpull-1.1.3.1.jar \
  xpp3/xpp3_min/1.1.4c/xpp3_min-1.1.4c.jar \
  xml-apis/xml-apis/1.4.01/xml-apis-1.4.01.jar \
  com/google/errorprone/error_prone_annotations/2.23.0/error_prone_annotations-2.23.0.jar \
  com/google/j2objc/j2objc-annotations/2.8/j2objc-annotations-2.8.jar \
  org/checkerframework/checker-qual/3.42.0/checker-qual-3.42.0.jar \
  com/google/code/findbugs/jsr305/3.0.2/jsr305-3.0.2.jar \
  log4j/log4j/1.2.17/log4j-1.2.17.jar \
  org/jetbrains/kotlinx/kotlinx-coroutines-core-jvm/1.8.1/kotlinx-coroutines-core-jvm-1.8.1.jar \
  org/jetbrains/kotlinx/kotlinx-coroutines-reactor/1.8.1/kotlinx-coroutines-reactor-1.8.1.jar \
  io/projectreactor/reactor-core/3.6.6/reactor-core-3.6.6.jar \
  commons-io/commons-io/2.16.1/commons-io-2.16.1.jar \
  org/apache/commons/commons-text/1.12.0/commons-text-1.12.0.jar \
  commons-cli/commons-cli/1.6.0/commons-cli-1.6.0.jar \
  joda-time/joda-time/2.12.7/joda-time-2.12.7.jar \
  org/yaml/snakeyaml/2.2/snakeyaml-2.2.jar \
  org/jsoup/jsoup/1.17.2/jsoup-1.17.2.jar \
  org/jspecify/jspecify/1.0.0/jspecify-1.0.0.jar \
  org/apache/commons/commons-csv/1.11.0/commons-csv-1.11.0.jar \
  org/apache/commons/commons-math3/3.6.1/commons-math3-3.6.1.jar \
  commons-codec/commons-codec/1.16.0/commons-codec-1.16.0.jar \
  org/apache/commons/commons-collections4/4.4/commons-collections4-4.4.jar \
  org/mindrot/jbcrypt/0.4/jbcrypt-0.4.jar \
  org/ow2/asm/asm/9.7/asm-9.7.jar \
  com/googlecode/json-simple/json-simple/1.1.1/json-simple-1.1.1.jar \
  com/github/spullara/mustache/java/compiler/0.9.14/compiler-0.9.14.jar \
  org/slf4j/slf4j-simple/2.0.13/slf4j-simple-2.0.13.jar \
  ch/qos/logback/logback-classic/1.5.6/logback-classic-1.5.6.jar \
  ch/qos/logback/logback-core/1.5.6/logback-core-1.5.6.jar \
  info/picocli/picocli/4.7.6/picocli-4.7.6.jar \
  com/google/protobuf/protobuf-java/3.25.3/protobuf-java-3.25.3.jar \
  net/minidev/json-smart/2.5.0/json-smart-2.5.0.jar \
  net/minidev/accessors-smart/2.5.0/accessors-smart-2.5.0.jar \
  com/jayway/jsonpath/json-path/2.9.0/json-path-2.9.0.jar; do
  fetch_maven "$path"
done
fi

# The existing commons-lang3 fixture is fetched by scripts/fetch-test-jars.sh.
if [ ! -s "$root/testdata/jars/commons-lang3-3.12.0.jar" ] || \
  { [ "$FAST" = 1 ] && { [ ! -s "$root/testdata/jars/jackson-core-2.17.1.jar" ] ||
    [ ! -s "$root/testdata/jars/jackson-databind-2.17.1.jar" ] ||
    [ ! -s "$root/testdata/jars/jackson-annotations-2.17.1.jar" ] ||
    [ ! -s "$root/testdata/jars/xml-apis-1.4.01.jar" ] ||
    [ ! -s "$root/testdata/jars/guava-33.0.0-jre.jar" ] ||
    [ ! -s "$root/testdata/jars/gson-2.10.1.jar" ] ||
    [ ! -s "$root/testdata/jars/sqlite-jdbc-3.45.3.0.jar" ] ||
    [ ! -s "$root/testdata/jars/slf4j-api-2.0.13.jar" ]; }; }; then
  "$root/scripts/fetch-test-jars.sh"
fi

if [ "$FAST" = 1 ]; then
  for path in \
    com/google/errorprone/error_prone_annotations/2.23.0/error_prone_annotations-2.23.0.jar \
    com/google/j2objc/j2objc-annotations/2.8/j2objc-annotations-2.8.jar \
    org/checkerframework/checker-qual/3.42.0/checker-qual-3.42.0.jar \
    com/google/code/findbugs/jsr305/3.0.2/jsr305-3.0.2.jar; do
    fetch_maven "$path"
  done
fi

want() {
  [ -z "${ONLY:-}" ] && return 0
  case " ${ONLY} " in *" $1 "*) return 0 ;; esac
  return 1
}

NATIVE_FAILURES=0
if [ "$NATIVE" = 1 ]; then
  printf 'probe\tcheck_supported\tcheck_buildable\tnative_build\tnative_run\tnative_status\tnote\n' \
    > "$OUT/native-summary.tsv"
fi

run_native_phase() {
  n_name="$1"; n_rel="$2"; n_cp="$3"; n_src="$4"; n_main="$5"
  n_dir="$OUT/native/$n_name"
  rm -rf "$n_dir"
  mkdir -p "$n_dir/classes"
  NATIVE_BUILD=FAIL; NATIVE_RUN=SKIP; NATIVE_STATUS=FAIL; NATIVE_NOTE=""
  set +e
  javac --release "$n_rel" -cp "$n_cp" -d "$n_dir/classes" "$n_src" \
    > "$n_dir/javac.out" 2> "$n_dir/javac.err"
  n_javac=$?
  set -e
  if [ "$n_javac" -ne 0 ]; then
    NATIVE_BUILD=SKIP
    NATIVE_NOTE="javac failed (exit $n_javac)"
    return 0
  fi
  set +e
  run_limited "${JC_NATIVE_TIMEOUT:-}" java -cp "$n_dir/classes:$n_cp" "$n_main" \
    > "$n_dir/java.out" 2> "$n_dir/java.err"
  n_java=$?
  set -e
  if [ "$n_java" -eq 124 ]; then
    NATIVE_BUILD=SKIP
    NATIVE_NOTE="HotSpot run timeout"
    return 0
  fi
  if [ "$n_java" -ne 0 ]; then
    NATIVE_BUILD=SKIP
    NATIVE_NOTE="HotSpot run exit $n_java"
    return 0
  fi
  set +e
  run_limited "${JC_NATIVE_TIMEOUT:-}" "$JC" build -release "$n_rel" -cp "$n_cp" \
    -o "$n_dir/app" "$n_src" > "$n_dir/build.out" 2> "$n_dir/build.err"
  n_build=$?
  set -e
  if [ "$n_build" -eq 124 ]; then
    NATIVE_BUILD=TIMEOUT
    NATIVE_NOTE="jc build timeout"
    return 0
  fi
  if [ "$n_build" -ne 0 ]; then
    NATIVE_NOTE="jc build exit $n_build"
    return 0
  fi
  NATIVE_BUILD=PASS
  set +e
  run_limited "${JC_NATIVE_TIMEOUT:-}" "$n_dir/app" \
    > "$n_dir/native.out" 2> "$n_dir/native.err"
  n_run=$?
  set -e
  if [ "$n_run" -eq 124 ]; then
    NATIVE_RUN=TIMEOUT
    NATIVE_NOTE="native run timeout"
    return 0
  fi
  if [ "$n_run" -ne "$n_java" ]; then
    NATIVE_RUN=FAIL
    NATIVE_NOTE="exit mismatch java=$n_java native=$n_run"
    return 0
  fi
  if cmp -s "$n_dir/java.out" "$n_dir/native.out"; then
    NATIVE_RUN=PASS
    NATIVE_STATUS=PASS
  else
    NATIVE_RUN=FAIL
    NATIVE_NOTE="stdout mismatch vs HotSpot"
  fi
}

run_probe() {
  name="$1"; rel="$2"; cp="$3"
  src="${4:-$root/scripts/check-drivers/$name.java}"
  main="${5:-$name}"
  want "$name" || return 0
  echo "== $name"
  set +e
  jc_check -release "$rel" -cp "$cp" "$src" \
    > "$OUT/$name.json" 2> "$OUT/$name.err"
  code=$?
  set -e
  echo "$code" > "$OUT/$name.status"
  echo "   exit $code ($(basename "$name"))"
  [ "$NATIVE" = 1 ] || return 0
  supported=false; buildable=false
  if json_true "$OUT/$name.json" supported; then supported=true; fi
  if json_true "$OUT/$name.json" buildable; then buildable=true; fi
  native_build=SKIP; native_run=SKIP; native_status=SKIP; note=""
  if [ "$code" = 124 ]; then
    native_status=TIMEOUT
    note="check timeout"
  elif [ "$supported" != true ] || [ "$buildable" != true ]; then
    note="check supported=$supported buildable=$buildable"
  else
    run_native_phase "$name" "$rel" "$cp" "$src" "$main"
    native_build="$NATIVE_BUILD"; native_run="$NATIVE_RUN"
    native_status="$NATIVE_STATUS"; note="$NATIVE_NOTE"
    if [ "$native_status" != PASS ]; then
      NATIVE_FAILURES=$((NATIVE_FAILURES + 1))
    fi
  fi
  echo "$native_build" > "$OUT/$name.native.build"
  echo "$native_run" > "$OUT/$name.native.run"
  echo "$native_status" > "$OUT/$name.native.status"
  echo "$note" > "$OUT/$name.native.note"
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
    "$name" "$supported" "$buildable" "$native_build" "$native_run" "$native_status" "$note" \
    >> "$OUT/native-summary.tsv"
  echo "   native build=$native_build run=$native_run status=$native_status $note"
}

run_es() {
  want "Elasticsearch" || return 0
  [ "${JC_CHECK_SKIP_ES:-0}" = "1" ] && return 0
  fetch_elasticsearch
  echo "== Elasticsearch"
  cp="$JARS/xml-apis-1.4.01.jar:$JARS/disruptor-3.4.4.jar:$JARS/org.osgi.core-6.0.0.jar:$JARS/jansi-2.4.0.jar"
  set +e
  jc_check --module-path "$ES_DIR/lib" -cp "$cp" \
    -main org.elasticsearch.bootstrap.Elasticsearch \
    "$ES_DIR/lib/elasticsearch-8.13.4.jar" > "$OUT/Elasticsearch.json" 2> "$OUT/Elasticsearch.err"
  code=$?
  set -e
  echo "$code" > "$OUT/Elasticsearch.status"
  echo "   exit $code"
  if [ "$NATIVE" = 1 ]; then
    supported=false; buildable=false; note=""
    if json_true "$OUT/Elasticsearch.json" supported; then supported=true; fi
    if json_true "$OUT/Elasticsearch.json" buildable; then buildable=true; fi
    if [ "$code" = 124 ]; then
      note="check timeout"
    elif [ "$supported" != true ] || [ "$buildable" != true ]; then
      note="check supported=$supported buildable=$buildable"
    else
      note="Elasticsearch distribution is outside the native probe set"
    fi
    echo SKIP > "$OUT/Elasticsearch.native.build"
    echo SKIP > "$OUT/Elasticsearch.native.run"
    echo SKIP > "$OUT/Elasticsearch.native.status"
    echo "$note" > "$OUT/Elasticsearch.native.note"
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
      "Elasticsearch" "$supported" "$buildable" SKIP SKIP SKIP "$note" \
      >> "$OUT/native-summary.tsv"
  fi
}

run_probe CommonsLangProbe 8 "$root/testdata/jars/commons-lang3-3.12.0.jar"
run_probe GuavaProbe 8 "$JARS/guava-33.0.0-jre.jar:$JARS/error_prone_annotations-2.23.0.jar:$JARS/j2objc-annotations-2.8.jar:$JARS/checker-qual-3.42.0.jar:$JARS/jsr305-3.0.2.jar"
run_probe JacksonProbe 8 "$JARS/jackson-databind-2.17.1.jar:$JARS/jackson-core-2.17.1.jar:$JARS/jackson-annotations-2.17.1.jar:$JARS/xml-apis-1.4.01.jar"
run_probe JacksonCoreApp 8 "$JARS/jackson-core-2.17.1.jar" "$root/examples/jackson/JacksonCoreApp.java" JacksonCoreApp
run_probe GsonProbe 8 "$JARS/gson-2.10.1.jar"
run_probe GsonApp 8 "$JARS/gson-2.10.1.jar" "$root/examples/gson/GsonApp.java" GsonApp
run_probe NettyProbe 8 "$JARS/netty-common-4.1.108.Final.jar:$JARS/netty-buffer-4.1.108.Final.jar:$JARS/netty-transport-4.1.108.Final.jar:$JARS/netty-resolver-4.1.108.Final.jar:$JARS/netty-codec-4.1.108.Final.jar:$JARS/netty-handler-4.1.108.Final.jar:$JARS/netty-codec-http-4.1.108.Final.jar:$JARS/netty-transport-native-unix-common-4.1.108.Final.jar:$JARS/annotations-24.1.0.jar:$JARS/log4j-api-2.23.1.jar:$JARS/log4j-core-2.23.1.jar:$JARS/slf4j-api-2.0.13.jar:$JARS/log4j-1.2.17.jar:$JARS/org.osgi.core-6.0.0.jar:$JARS/blockhound-1.0.11.RELEASE.jar:$JARS/disruptor-3.4.4.jar:$JARS/jansi-2.4.0.jar"
# log4j-core references optional Jackson databind/core/annotations classes.
run_probe Log4jProbe 8 "$JARS/log4j-core-2.23.1.jar:$JARS/log4j-api-2.23.1.jar:$JARS/slf4j-api-2.0.13.jar:$JARS/disruptor-3.4.4.jar:$JARS/org.osgi.core-6.0.0.jar:$JARS/jansi-2.4.0.jar:$JARS/jackson-databind-2.17.1.jar:$JARS/jackson-core-2.17.1.jar:$JARS/jackson-annotations-2.17.1.jar"
run_probe Log4jApiProbe 8 "$JARS/log4j-api-2.23.1.jar:$JARS/org.osgi.core-6.0.0.jar"
run_probe JUnitProbe 8 "$JARS/junit-jupiter-api-5.10.2.jar:$JARS/junit-jupiter-engine-5.10.2.jar:$JARS/junit-platform-commons-1.10.2.jar:$JARS/junit-platform-engine-1.10.2.jar:$JARS/junit-platform-launcher-1.10.2.jar:$JARS/opentest4j-1.3.0.jar:$JARS/apiguardian-api-1.1.2.jar:$JARS/kotlin-stdlib-2.0.0.jar:$JARS/annotations-24.1.0.jar"
run_probe JUnitApiProbe 8 "$JARS/junit-jupiter-api-5.10.2.jar:$JARS/junit-platform-commons-1.10.2.jar:$JARS/opentest4j-1.3.0.jar:$JARS/apiguardian-api-1.1.2.jar:$JARS/kotlin-stdlib-2.0.0.jar:$JARS/annotations-24.1.0.jar"
run_probe SQLiteProbe 8 "$JARS/sqlite-jdbc-3.45.3.0.jar:$JARS/slf4j-api-2.0.13.jar"
run_probe LuceneProbe 11 "$JARS/lucene-core-9.9.2.jar:$JARS/lucene-analysis-common-9.9.2.jar:$JARS/xml-apis-1.4.01.jar"
run_probe H2Probe 8 "$JARS/h2-2.2.224.jar:$JARS/xml-apis-1.4.01.jar:$JARS/jts-core-1.19.0.jar:$JARS/org.osgi.core-6.0.0.jar"
run_probe GroovyProbe 8 "$JARS/groovy-4.0.21.jar:$JARS/xml-apis-1.4.01.jar:$JARS/xstream-1.4.20.jar:$JARS/xmlpull-1.1.3.1.jar:$JARS/xpp3_min-1.1.4c.jar"
run_probe KotlinProbe 8 "$JARS/kotlin-stdlib-2.0.0.jar:$JARS/annotations-24.1.0.jar"
run_probe OkHttpProbe 8 "$JARS/okhttp-4.12.0.jar:$JARS/okio-jvm-3.6.0.jar:$JARS/kotlin-stdlib-2.0.0.jar:$JARS/annotations-24.1.0.jar:$STUBS_JAR"
run_probe SpringProbe 17 "$JARS/spring-core-6.1.8.jar:$JARS/spring-jcl-6.1.8.jar:$JARS/spring-beans-6.1.8.jar:$JARS/spring-context-6.1.8.jar:$JARS/spring-aop-6.1.8.jar:$JARS/spring-expression-6.1.8.jar:$JARS/xml-apis-1.4.01.jar:$JARS/kotlin-stdlib-2.0.0.jar:$JARS/crac-1.5.0.jar:$JARS/kotlin-reflect-2.0.0.jar:$JARS/reactive-streams-1.0.4.jar:$JARS/jakarta.ejb-api-4.0.1.jar:$JARS/jakarta.annotation-api-2.1.1.jar:$JARS/log4j-api-2.23.1.jar:$JARS/slf4j-api-2.0.13.jar:$JARS/groovy-4.0.21.jar:$JARS/kotlinx-coroutines-core-jvm-1.8.1.jar:$JARS/kotlinx-coroutines-reactor-1.8.1.jar:$JARS/reactor-core-3.6.6.jar"
run_probe CommonsIOProbe 8 "$JARS/commons-io-2.16.1.jar"
run_probe CommonsTextProbe 8 "$JARS/commons-text-1.12.0.jar:$root/testdata/jars/commons-lang3-3.12.0.jar"
run_probe CommonsCLIProbe 8 "$JARS/commons-cli-1.6.0.jar"
run_probe CommonsCSVProbe 8 "$JARS/commons-csv-1.11.0.jar:$JARS/commons-codec-1.16.0.jar:$root/testdata/jars/commons-lang3-3.12.0.jar:$JARS/commons-text-1.12.0.jar:$JARS/commons-collections4-4.4.jar:$JARS/commons-io-2.16.1.jar"
run_probe CommonsMathProbe 8 "$JARS/commons-math3-3.6.1.jar"
run_probe JodaTimeProbe 8 "$JARS/joda-time-2.12.7.jar"
run_probe SnakeYAMLProbe 8 "$JARS/snakeyaml-2.2.jar"
run_probe JsoupProbe 8 "$JARS/jsoup-1.17.2.jar:$JARS/jspecify-1.0.0.jar"
run_probe BcryptProbe 8 "$JARS/jbcrypt-0.4.jar"
run_probe ASMProbe 8 "$JARS/asm-9.7.jar"
run_probe JsonSimpleProbe 8 "$JARS/json-simple-1.1.1.jar"
run_probe MustacheProbe 8 "$JARS/compiler-0.9.14.jar"
run_probe Slf4jSimpleProbe 8 "$JARS/slf4j-api-2.0.13.jar:$JARS/slf4j-simple-2.0.13.jar"
run_probe LogbackProbe 8 "$JARS/logback-classic-1.5.6.jar:$JARS/logback-core-1.5.6.jar:$JARS/slf4j-api-2.0.13.jar"
run_probe PicocliProbe 8 "$JARS/picocli-4.7.6.jar"
run_probe ProtobufProbe 8 "$JARS/protobuf-java-3.25.3.jar"
run_probe JsonPathProbe 8 "$JARS/json-path-2.9.0.jar:$JARS/json-smart-2.5.0.jar:$JARS/accessors-smart-2.5.0.jar:$JARS/asm-9.7.jar:$JARS/slf4j-api-2.0.13.jar:$JARS/jackson-databind-2.17.1.jar:$JARS/jackson-core-2.17.1.jar:$JARS/jackson-annotations-2.17.1.jar:$JARS/gson-2.10.1.jar"
run_es

if [ "$NATIVE" = 1 ]; then
  echo "native summary ($OUT/native-summary.tsv):"
  cat "$OUT/native-summary.tsv"
  if [ "$NATIVE_FAILURES" -gt 0 ]; then
    echo "$NATIVE_FAILURES check-supported probe(s) failed native build/run parity" >&2
    exit 1
  fi
fi

echo "reports written to $OUT"
