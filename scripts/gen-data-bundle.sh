#!/bin/sh
# Regenerates all bundled JDK data: locale/currency, tzdb, security and cacerts.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
"$root/scripts/gen-i18n-data.sh"
"$root/scripts/gen-security-data.sh"
