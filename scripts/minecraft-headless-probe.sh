#!/bin/sh
# Deterministic headless Minecraft 1.21.11 dedicated-server probe.
# Prepares the pinned server jar in build/ (same download as check-minecraft.sh),
# then runs TestMinecraftServerHeadless: HotSpot vs native --nogui, offline mode,
# fixed loopback port and seed, including a raw TCP server-list status ping.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

MC_PREPARE_ONLY=1 scripts/check-minecraft.sh
out="${MC_OUT:-$root/build/minecraft-report}"
mkdir -p "$out"
log="$out/headless.log"
echo "== Minecraft 1.21.11 headless boot/status-ping probe"
probe_timeout="${MC_PROBE_TIMEOUT:-1800}"
case "$probe_timeout" in
  *[!0-9]*) ;;
  *) probe_timeout="${probe_timeout}s" ;;
esac
set +e
go test ./internal/e2e -run '^TestMinecraftServerHeadless$' -count=1 -v \
  -timeout "$probe_timeout" "$@" > "$log" 2>&1
code=$?
set -e
cat "$log"
echo "$code" > "$out/headless.status"
echo "   exit $code"
echo "   log:    $log"
exit "$code"
