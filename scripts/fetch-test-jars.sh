#!/bin/sh
# Downloads jars used by the optional e2e tests into testdata/jars.
set -eu
dir="$(dirname "$0")/../testdata/jars"
mkdir -p "$dir"
mirrors="
https://repo1.maven.org/maven2
https://repo.maven.apache.org/maven2
https://maven-central.storage-download.googleapis.com/maven2
"

max_attempts=4
retry_delay=2

log_failure() {
  echo "fetch-test-jars: attempt $attempt/$max_attempts failed for $url: $reason (curl exit $rc, HTTP $http_code)" >&2
  if [ -s "$tmp" ]; then
    echo "fetch-test-jars: response body (first 512 bytes):" >&2
    dd if="$tmp" bs=1 count=512 >&2 2>/dev/null || true
    echo >&2
  fi
}

fetch() {
  path="$1"
  out="$dir/$(basename "$path")"
  tmp="$out.tmp.$$"
  last_url=""
  last_rc=0
  last_http_code=000
  for base in $mirrors; do
    attempt=1
    delay=$retry_delay
    while [ "$attempt" -le "$max_attempts" ]; do
      url="$base/$path"
      tmp="$out.tmp.$$"
      rm -f "$tmp"
      rc=0
      http_code=$(curl -sS -L --connect-timeout 20 --max-time 120 -w '%{http_code}' \
        "$url" -o "$tmp") || rc=$?
      last_url="$url"
      last_rc=$rc
      last_http_code=$http_code

      reason=""
      if [ "$rc" -ne 0 ]; then
        reason="curl error"
      else
        case "$http_code" in
          2[0-9][0-9]) ;;
          *) reason="HTTP error" ;;
        esac
      fi
      if [ -z "$reason" ]; then
        # Reject truncated or HTML/proxy error bodies that still came back 2xx.
        if [ -s "$tmp" ] && [ "$(dd if="$tmp" bs=1 count=2 2>/dev/null)" = "PK" ]; then
          mv "$tmp" "$out"
          return 0
        fi
        reason="invalid JAR response (missing PK header)"
      fi

      log_failure
      rm -f "$tmp"
      if [ "$attempt" -lt "$max_attempts" ]; then
        echo "fetch-test-jars: retrying in ${delay}s" >&2
        sleep "$delay"
        delay=$((delay * 2))
      fi
      attempt=$((attempt + 1))
    done
  done
  echo "failed to download $path from all mirrors (last URL: $last_url, curl exit: $last_rc, HTTP: $last_http_code)" >&2
  return 1
}

fetch net/sf/geographiclib/GeographicLib-Java/2.0/GeographicLib-Java-2.0.jar
fetch org/apache/commons/commons-lang3/3.12.0/commons-lang3-3.12.0.jar
fetch com/fasterxml/jackson/core/jackson-core/2.17.1/jackson-core-2.17.1.jar
fetch com/fasterxml/jackson/core/jackson-databind/2.17.1/jackson-databind-2.17.1.jar
fetch com/fasterxml/jackson/core/jackson-annotations/2.17.1/jackson-annotations-2.17.1.jar
fetch org/jbox2d/jbox2d-library/2.2.1.1/jbox2d-library-2.2.1.1.jar
fetch org/json/json/20231013/json-20231013.jar
fetch net/java/dev/jna/jna/5.14.0/jna-5.14.0.jar
fetch com/google/code/gson/gson/2.10.1/gson-2.10.1.jar
fetch com/google/guava/guava/33.0.0-jre/guava-33.0.0-jre.jar
fetch commons-codec/commons-codec/1.16.0/commons-codec-1.16.0.jar
fetch org/apache/commons/commons-collections4/4.4/commons-collections4-4.4.jar
fetch org/xerial/sqlite-jdbc/3.45.3.0/sqlite-jdbc-3.45.3.0.jar
fetch com/h2database/h2/2.2.224/h2-2.2.224.jar
fetch org/locationtech/jts/jts-core/1.19.0/jts-core-1.19.0.jar
fetch org/osgi/org.osgi.core/6.0.0/org.osgi.core-6.0.0.jar
fetch xml-apis/xml-apis/1.4.01/xml-apis-1.4.01.jar
fetch org/slf4j/slf4j-api/2.0.13/slf4j-api-2.0.13.jar
fetch commons-cli/commons-cli/1.6.0/commons-cli-1.6.0.jar
fetch org/apache/commons/commons-math3/3.6.1/commons-math3-3.6.1.jar
fetch org/mindrot/jbcrypt/0.4/jbcrypt-0.4.jar
fetch org/slf4j/slf4j-simple/2.0.13/slf4j-simple-2.0.13.jar
fetch com/googlecode/json-simple/json-simple/1.1.1/json-simple-1.1.1.jar

# Real Netty echo server and Tomcat servlet API e2e fixtures.
fetch io/netty/netty-common/4.1.108.Final/netty-common-4.1.108.Final.jar
fetch io/netty/netty-buffer/4.1.108.Final/netty-buffer-4.1.108.Final.jar
fetch io/netty/netty-transport/4.1.108.Final/netty-transport-4.1.108.Final.jar
fetch io/netty/netty-resolver/4.1.108.Final/netty-resolver-4.1.108.Final.jar
fetch org/jetbrains/annotations/24.1.0/annotations-24.1.0.jar
fetch org/apache/tomcat/tomcat-servlet-api/9.0.98/tomcat-servlet-api-9.0.98.jar

# Real OpenJFX API jars for the JavaFX compatibility e2e test. Only the
# platform jar's classes are used; jc does not load its native libraries.
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64|Linux-amd64) jfx_platform=linux ;;
  Linux-aarch64|Linux-arm64) jfx_platform=linux-aarch64 ;;
  Darwin-arm64) jfx_platform=mac-aarch64 ;;
  Darwin-x86_64) jfx_platform=mac ;;
  *) jfx_platform=linux ;;
esac
for mod in base graphics controls; do
  fetch "org/openjfx/javafx-$mod/21.0.5/javafx-$mod-21.0.5-$jfx_platform.jar"
done
echo "jars in $dir"
