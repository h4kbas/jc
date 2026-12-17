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

fetch() {
  path="$1"
  out="$dir/$(basename "$path")"
  tmp="$out.tmp.$$"
  for base in $mirrors; do
    if curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 --max-time 120 \
      "$base/$path" -o "$tmp"; then
      # Reject truncated or HTML/proxy error bodies that still came back 2xx.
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

fetch net/sf/geographiclib/GeographicLib-Java/2.0/GeographicLib-Java-2.0.jar
fetch org/apache/commons/commons-lang3/3.12.0/commons-lang3-3.12.0.jar
fetch org/jbox2d/jbox2d-library/2.2.1.1/jbox2d-library-2.2.1.1.jar
fetch org/json/json/20231013/json-20231013.jar
fetch net/java/dev/jna/jna/5.14.0/jna-5.14.0.jar
echo "jars in $dir"
