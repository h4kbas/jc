#!/bin/sh
# Runs `jc check -json -reduced` against the official Minecraft: Java Edition
# server 1.21.11. The Mojang server jar is downloaded and unpacked into build/;
# nothing from it is committed. Raw reports go to build/minecraft-report/.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

MC_VERSION=1.21.11
SERVER_SHA1=64bb6d763bed0a9f1d632ec347938594144943ed
SERVER_URL="https://piston-data.mojang.com/v1/objects/$SERVER_SHA1/server.jar"
WORK="${MC_WORK_DIR:-$root/build/minecraft-$MC_VERSION}"
OUT="${MC_OUT:-$root/build/minecraft-report}"
JC="${JC:-$root/build/jc}"
TIMEOUT="${MC_CHECK_TIMEOUT:-300}"
mkdir -p "$WORK/libs" "$OUT"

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

if [ ! -s "$WORK/server.jar" ] || [ ! -d "$WORK/libs" ] || [ -z "$(find "$WORK/libs" -name '*.jar' -print -quit)" ]; then
  jar_file="$WORK/server-$MC_VERSION.jar"
  if [ ! -s "$jar_file" ]; then
    echo "== downloading Minecraft server $MC_VERSION"
    curl -sfL --retry 5 --retry-all-errors --retry-delay 2 --connect-timeout 20 --max-time 600 \
      "$SERVER_URL" -o "$jar_file"
  fi
  actual_sha1="$(sha1sum "$jar_file" 2>/dev/null | awk '{print $1}' || shasum -a 1 "$jar_file" | awk '{print $1}')"
  if [ "$actual_sha1" != "$SERVER_SHA1" ]; then
    echo "Minecraft server sha1 mismatch: got $actual_sha1, want $SERVER_SHA1" >&2
    exit 1
  fi
  echo "== unpacking Minecraft server $MC_VERSION"
  rm -rf "$WORK/extract" "$WORK/libs"
  mkdir -p "$WORK/extract" "$WORK/libs"
  unzip -q "$jar_file" 'META-INF/versions/*/server-*.jar' 'META-INF/libraries/*' -d "$WORK/extract"
  inner="$(find "$WORK/extract/META-INF/versions" -name 'server-*.jar' -print -quit)"
  if [ -z "$inner" ]; then
    echo "Minecraft server bundle does not contain an inner server jar" >&2
    exit 1
  fi
  cp "$inner" "$WORK/server.jar"
  find "$WORK/extract/META-INF/libraries" -name '*.jar' -exec cp {} "$WORK/libs/" \;
fi

if [ "${MC_PREPARE_ONLY:-0}" = "1" ]; then
  echo "   prepared: $WORK"
  exit 0
fi

lib_cp="$(find "$WORK/libs" -name '*.jar' -print | sort | tr '\n' ':')"
cp="$WORK/server.jar:$lib_cp"
echo "== Minecraft $MC_VERSION check (reduced graph, timeout ${TIMEOUT}s)"
set +e
"$JC" check -json -reduced -timeout "$TIMEOUT" -release 21 -cp "$cp" \
  -main net.minecraft.server.Main "$WORK/server.jar" > "$OUT/check.json" 2> "$OUT/check.err"
code=$?
set -e
echo "$code" > "$OUT/check.status"
echo "   exit $code"
echo "   report: $OUT/check.json"
echo "   stderr: $OUT/check.err"
exit 0
