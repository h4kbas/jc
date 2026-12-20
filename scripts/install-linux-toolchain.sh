#!/usr/bin/env bash
set -euo pipefail

# Hosted Ubuntu runners may include unrelated third-party apt repositories
# (for example packages.microsoft.com) that fail apt-get update with 403.
# Use an isolated Ubuntu-only source list so those repositories are never
# contacted, and retry transient archive failures.
. /etc/os-release
codename="${UBUNTU_CODENAME:-${VERSION_CODENAME:-}}"
if [ -z "$codename" ]; then
  echo "Unable to determine Ubuntu release codename from /etc/os-release" >&2
  exit 1
fi

case "$(dpkg --print-architecture)" in
  amd64|i386)
    archive="http://archive.ubuntu.com/ubuntu/"
    security="http://security.ubuntu.com/ubuntu/"
    ;;
  *)
    archive="http://ports.ubuntu.com/ubuntu-ports/"
    security="$archive"
    ;;
esac

sources="$(mktemp)"
trap 'rm -f "$sources"' EXIT
cat > "$sources" <<EOF
deb $archive $codename main restricted universe multiverse
deb $archive $codename-updates main restricted universe multiverse
deb $archive $codename-backports main restricted universe multiverse
deb $security $codename-security main restricted universe multiverse
EOF

apt_opts=(
  -o "Dir::Etc::sourcelist=$sources"
  -o "Dir::Etc::sourceparts=-"
)

retry() {
  local attempt
  for attempt in 1 2 3; do
    if "$@"; then
      return 0
    fi
    if [ "$attempt" -eq 3 ]; then
      return 1
    fi
    echo "Command failed (attempt $attempt/3), retrying in $((attempt * 5))s..." >&2
    sleep $((attempt * 5))
  done
}

retry sudo apt-get "${apt_opts[@]}" update
retry sudo apt-get "${apt_opts[@]}" install -y llvm clang libgc-dev
echo "$(llvm-config --bindir)" >> "$GITHUB_PATH"
