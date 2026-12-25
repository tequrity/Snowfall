#!/usr/bin/env bash
# Installs a Snowfall package in a clean container of its distribution with the distribution's own package manager:
# dependencies resolve, the files land where the system looks for them, the CLI runs, installing the same package
# again (the upgrade path) works, removal leaves nothing behind. On Debian 13 it also upgrades from the latest
# published release when that is an older version.
# Usage: clean-install.sh <distro name> <clean image> <package file> <version>   (./snowfall.sh test packages)
set -euo pipefail
name=$1 image=$2 pkg=$(realpath "$3") version=$4
here=$(cd "$(dirname "$0")" && pwd)
file=$(basename "$pkg")
mounts=(-v "$pkg:/pkg/$file:ro" -v "$here/clean-install-inner.sh:/test.sh:ro")
prev=""
if [[ $name == debian13 && -z ${SNOWFALL_NO_PREVIOUS:-} ]]; then
  # The update path real users take: the newest published .deb, then this one over it.
  cache="${XDG_CACHE_HOME:-$HOME/.cache}/snowfall-build/previous"
  mkdir -p "$cache"
  url=$(curl -fsSL https://api.github.com/repos/tequrity/Snowfall/releases/latest 2>/dev/null \
    | grep -oE '"browser_download_url": *"[^"]*/snowfall_[0-9.]+_amd64\.deb"' | grep -oE 'https://[^"]+' || true)
  if [[ -n $url && $(basename "$url") != "$file" ]]; then
    prev=$(basename "$url")
    [[ -f $cache/$prev ]] || curl -fsSL -o "$cache/$prev" "$url"
    mounts+=(-v "$cache/$prev:/pkg/prev/$prev:ro")
  fi
fi
docker run --rm -e NAME="$name" -e VERSION="$version" -e PKG="/pkg/$file" -e PREV="${prev:+/pkg/prev/$prev}" \
  "${mounts[@]}" "$image" bash /test.sh
