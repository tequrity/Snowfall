# shellcheck shell=bash
# The "previous version" the upgrade tests start from (sourced by clean-install.sh, appimage-clean-run.sh and
# tests/windows/upgrade-release.sh; runs on the build machine, not in a container).
#   release_before <file pattern with @V@> <version>  -> the newest published file of releases.txt older than
#       <version>, downloaded once into the cache and checked against its pinned sha256; prints its path (nothing
#       when releases.txt has none).
#   built_before <distro name> <version>  -> a package of this same tree built with a lowered version (for distros
#       that have no published package yet); cached per distro and version; prints its path.
#   lowered_version <version>  -> 1.4.1 -> 1.4.0, 1.5.0 -> 1.4.99, 2.0.0 -> 1.99.99
PKGTEST_HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
PKGTEST_CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/snowfall-build"

version_lt() { [[ $1 != "$2" && $(printf '%s\n%s\n' "$1" "$2" | sort -V | head -1) == "$1" ]]; }

release_before() {
  local pattern=$1 current=$2 v file sum best="" bestfile="" bestsum="" dir
  while IFS='|' read -r v file sum; do
    [[ -z $v || $v == \#* ]] && continue
    [[ $file == "${pattern//@V@/$v}" ]] || continue
    version_lt "$v" "$current" || continue
    if [[ -z $best ]] || version_lt "$best" "$v"; then best=$v bestfile=$file bestsum=$sum; fi
  done < "$PKGTEST_HERE/releases.txt"
  [[ -n $best ]] || return 0
  dir="$PKGTEST_CACHE/releases"
  mkdir -p "$dir"
  if [[ ! -f $dir/$bestfile ]] || ! sha256sum -c --quiet <<<"$bestsum  $dir/$bestfile" >/dev/null 2>&1; then
    curl -fsSL -o "$dir/$bestfile.part" "https://github.com/tequrity/Snowfall/releases/download/v$best/$bestfile" \
      || { echo "cannot download $bestfile" >&2; return 1; }
    sha256sum -c --quiet <<<"$bestsum  $dir/$bestfile.part" >/dev/null || { echo "$bestfile: sha256 mismatch" >&2; rm -f "$dir/$bestfile.part"; return 1; }
    mv "$dir/$bestfile.part" "$dir/$bestfile"
  fi
  echo "$dir/$bestfile"
}

lowered_version() {
  local a b c
  IFS=. read -r a b c <<<"$1"
  # Three parts: the app and its tests parse the version as semver X.Y.Z.
  if ((c > 0)); then echo "$a.$b.$((c - 1))"
  elif ((b > 0)); then echo "$a.$((b - 1)).99"
  else echo "$((a - 1)).99.99"; fi
}

built_before() {
  local name=$1 current=$2 root prev out src file
  root=$(cd "$PKGTEST_HERE/../.." && pwd)
  prev=$(lowered_version "$current")
  out="$PKGTEST_CACHE/upgrade-from/$name"
  # Which file `build distro` makes for that version: ask the copied script itself (distro_package).
  mkdir -p "$root/build"
  src=$(mktemp -d "$root/build/upgrade-from-src.XXXXXX") # not /tmp: often a small tmpfs
  (cd "$root" && git ls-files -co --exclude-standard | tar -c -f - -T -) | tar -x -f - -C "$src"
  echo "$prev" > "$src/VERSION"
  # The same places `snowfall.sh release` bumps, so the tree is consistent (tests/check-metadata.sh runs in the build).
  sed -i "s/\"Version\": \"[0-9.]*\"/\"Version\": \"$prev\"/" "$src/plasmoid/org.tequrity.snowfall/metadata.json"
  sed -i "s/^pkgver=.*/pkgver=$prev/" "$src/packaging/arch/PKGBUILD"
  file=$(bash -c 'source "$1/snowfall.sh"; distro_package "$2"' _ "$src" "$name")
  if [[ ! -f $out/$file ]]; then
    mkdir -p "$out"
    rm -f "${out:?}"/* # an older lowered build is of no use any more
    echo "building $name $prev (this tree, lowered version) as the version to upgrade from" >&2
    SNOWFALL_OUT_DIR="$out" "$src/snowfall.sh" build distro "$name" >&2 \
      || { mkdir -p "$root/build/distros"; cp "$src/build/distros/$name.log" "$root/build/distros/$name-previous.log" 2>/dev/null
           rm -rf "$src"; echo "could not build $name $prev, log: build/distros/$name-previous.log" >&2; return 1; }
  fi
  rm -rf "$src"
  echo "$out/$file"
}
