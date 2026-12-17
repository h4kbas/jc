#!/bin/sh
# Regenerates runtime/jc_localedata.h and runtime/jc_tzdata.h from the JDK.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
exec java --add-opens java.base/sun.util.calendar=ALL-UNNAMED \
  "$root/scripts/GenI18nData.java" "$root/runtime"
