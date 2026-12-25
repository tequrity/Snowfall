#!/usr/bin/env bash
# Installs a Snowfall package in a clean container of its distribution with the distribution's own package manager:
# the upgrade from the previous version keeps the person's settings and autostart entry, dependencies resolve, the
# files land where the system looks for them, the CLI runs, the installed program really draws snow on a headless
# X11 (xfwm4) and Wayland (Sway, layer shell) desktop, the older package does not silently replace the newer one,
# installing the same package again works, removal leaves nothing behind but the person's settings.
# The previous version: the newest published release older than this one (tests/package/releases.txt, sha256
# pinned) where one exists for the distro (Debian 13), otherwise this tree built with a lowered version
# (tests/package/previous.sh). SNOWFALL_NO_PREVIOUS=1 skips the upgrade, SNOWFALL_NO_RENDER=1 the render test.
# Usage: clean-install.sh <distro name> <clean image> <package file> <version>   (./snowfall.sh test packages)
set -euo pipefail
name=$1 image=$2 pkg=$(realpath "$3") version=$4
here=$(cd "$(dirname "$0")" && pwd)
source "$here/previous.sh"
file=$(basename "$pkg")
mounts=(-v "$pkg:/pkg/$file:ro" -v "$here/clean-install-inner.sh:/test.sh:ro" -v "$here/render-smoke.sh:/render-smoke.sh:ro")
prev="" prev_version=""
if [[ -z ${SNOWFALL_NO_PREVIOUS:-} ]]; then
  if [[ $name == debian13 ]]; then
    prev=$(release_before 'snowfall_@V@_amd64.deb' "$version")
  fi
  [[ -n $prev ]] || prev=$(built_before "$name" "$version")
  prev_version=$(basename "$prev" | grep -oE '[0-9]+(\.[0-9]+){2}' | head -1)
  echo "upgrade from: $(basename "$prev")"
  mounts+=(-v "$prev:/pkg/prev/$(basename "$prev"):ro")
fi
# Downloaded distro packages are kept in a Docker volume per distro (docker volume rm snowfall-pkgcache-<name>), so
# repeated runs do not fetch Qt and KF6 again. SNOWFALL_NO_PKGCACHE=1 starts from an empty cache.
if [[ -z ${SNOWFALL_NO_PKGCACHE:-} ]]; then
  case $name in
    debian* | ubuntu*) cachedir=/var/cache/apt/archives ;;
    fedora*) cachedir=/var/cache/libdnf5 ;;
    tumbleweed) cachedir=/var/cache/zypp/packages ;;
    arch) cachedir=/var/cache/pacman/pkg ;;
  esac
  mounts+=(--mount "type=volume,src=snowfall-pkgcache-$name,dst=$cachedir")
fi
docker run --rm -e NAME="$name" -e VERSION="$version" -e PKG="/pkg/$file" \
  -e PREV="${prev:+/pkg/prev/$(basename "$prev")}" -e PREV_VERSION="$prev_version" -e SNOWFALL_NO_RENDER="${SNOWFALL_NO_RENDER:-}" \
  --shm-size 256m "${mounts[@]}" "$image" bash /test.sh
