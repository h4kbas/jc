#!/bin/sh
# Regenerates runtime/jc_securitydata.h from the JDK's security/truststore data.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
exec java "$root/scripts/GenSecurityData.java" "$root/runtime"
