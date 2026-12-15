#!/bin/sh
# Downloads jars used by the optional e2e tests into testdata/jars.
set -e
dir="$(dirname "$0")/../testdata/jars"
mkdir -p "$dir"
base=https://repo1.maven.org/maven2
curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 "$base/net/sf/geographiclib/GeographicLib-Java/2.0/GeographicLib-Java-2.0.jar" -o "$dir/GeographicLib-Java-2.0.jar"
curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 "$base/org/apache/commons/commons-lang3/3.12.0/commons-lang3-3.12.0.jar" -o "$dir/commons-lang3-3.12.0.jar"
curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 "$base/org/jbox2d/jbox2d-library/2.2.1.1/jbox2d-library-2.2.1.1.jar" -o "$dir/jbox2d-library-2.2.1.1.jar"
curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 "$base/org/json/json/20231013/json-20231013.jar" -o "$dir/json-20231013.jar"
echo "jars in $dir"
