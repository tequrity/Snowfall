#!/usr/bin/env bash
# Windows upgrade from the published release, in the VM: the newest release older than VERSION
# (tests/package/releases.txt, sha256 pinned) is installed with a person's settings, this build's setup goes over it
# (settings, Start with Windows and the language kept; an update does not switch Start with Windows back on after the
# person turned it off), the release's setup is refused over the newer one, uninstall keeps the settings, and the
# portable zip updated by replacing its files keeps data\. Needs builds/Snowfall-<v>-windows-{setup.exe,portable.zip}
# (./snowfall.sh build windows). Called by `./snowfall.sh test windows`; runs alone too (starts and stops the VM).
# Touches only C:\snowfall\upgrade and Snowfall's own install/settings folders in the guest.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VERSION=$(tr -d '[:space:]' < "$ROOT/VERSION")
OUT="${SNOWFALL_OUT_DIR:-$ROOT/builds}"
die() { printf 'Помилка: %s\n' "$*" >&2; exit 1; }
# shellcheck source=../../scripts/winvm.sh
source "$ROOT/scripts/winvm.sh"
# shellcheck source=../package/previous.sh
source "$ROOT/tests/package/previous.sh"

setup=$(release_before 'Snowfall-@V@-windows-setup.exe' "$VERSION")
zip=$(release_before 'Snowfall-@V@-windows-portable.zip' "$VERSION")
[[ -n $setup && -n $zip ]] || { echo "note: no published Windows release older than $VERSION in releases.txt — nothing to upgrade from"; exit 0; }
prev=$(basename "$setup" | sed -E 's/^Snowfall-(.+)-windows-setup\.exe$/\1/')
for f in "Snowfall-$VERSION-windows-setup.exe" "Snowfall-$VERSION-windows-portable.zip"; do
  [[ -f $OUT/$f ]] || die "немає $OUT/$f — спершу ./snowfall.sh build windows"
done

winvm_check
started=$(winvm_up)
trap 'winvm_down "$started"' EXIT
stage=$(mktemp -d)
cp "$setup" "$zip" "$OUT/Snowfall-$VERSION-windows-setup.exe" "$OUT/Snowfall-$VERSION-windows-portable.zip" \
  "$ROOT/tests/windows/upgrade-release.ps1" "$stage/"
winvm_ps "if (Test-Path C:\snowfall\upgrade) { Remove-Item -Recurse -Force C:\snowfall\upgrade }" >/dev/null
mapfile -t files < <(ls "$stage")
winvm_put 'C:\snowfall\upgrade' "$stage" "${files[@]}"
rm -rf "$stage"

fails=0
phase() {
  echo "--- $1"
  local out
  out=$(winvm_run "powershell -NoProfile -ExecutionPolicy Bypass -File C:\\snowfall\\upgrade\\upgrade-release.ps1 -Phase $1 -Version $VERSION -Previous $prev" 2>&1 \
    | grep -v -e '^#< CLIXML' -e '^<Objs' | tr -d '\r') || true
  echo "$out"
  grep -q '^FAIL' <<<"$out" && fails=$((fails + 1))
  return 0
}
echo "Windows: upgrade $prev (published) -> $VERSION"
phase clean
phase install-release
phase upgrade
phase autostart-off
phase downgrade
phase uninstall
phase portable
winvm_ps "Remove-Item -Recurse -Force C:\snowfall\upgrade" >/dev/null || true
((fails == 0)) || die "Windows upgrade from $prev: $fails phase(s) failed"
echo "Windows upgrade from $prev: OK"
