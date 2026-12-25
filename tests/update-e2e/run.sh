#!/usr/bin/env bash
# Updater end-to-end tests (docs/dev/updates.md): the real program, built with SNOWFALL_UPDATE_E2E=ON, updates
# itself from a fake GitHub inside a container of each distribution. Needs the snowfall-build:<name> images
# (./snowfall.sh build distro <name> makes them); the work trees land in build/update-e2e/<image>/.
# Usage: run.sh [debian13|ubuntu26.04|fedora44|tumbleweed|arch|appimage …]   (default: all)
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
names=("$@")
((${#names[@]})) || names=(appimage debian13 ubuntu26.04 fedora44 tumbleweed arch)
failed=()
for name in "${names[@]}"; do
  case $name in
    appimage) image=debian13 suite=appimage ;;
    debian13 | ubuntu* | fedora* | tumbleweed | arch) image=$name suite=package ;;
    *) echo "unknown: $name" >&2; exit 64 ;;
  esac
  docker image inspect "snowfall-build:$image" >/dev/null 2>&1 \
    || { echo "no image snowfall-build:$image: ./snowfall.sh build distro $image" >&2; failed+=("$name"); continue; }
  mkdir -p "$root/build/update-e2e/$image"
  echo "=== $name (snowfall-build:$image)"
  # The container's own fake GitHub listens on 127.0.0.1; the network stays for the package managers (dnf and
  # zypper refresh their metadata before installing a local file).
  nice docker run --rm -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -e JOBS="${SNOWFALL_JOBS:-6}" \
    -v "$root:/src:ro" -v "$root/build/update-e2e/$image:/work" "snowfall-build:$image" \
    bash /src/tests/update-e2e/inner.sh "$suite" || failed+=("$name")
done
((${#failed[@]} == 0)) || { echo "update e2e failed: ${failed[*]}" >&2; exit 1; }
echo "update e2e: all passed (${names[*]})"
