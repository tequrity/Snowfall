#!/usr/bin/env bash
# Windows end-to-end test in the VM (called by `./snowfall.sh test windows` after `build windows`):
# install over an older version, snow on a real window, shake, CLI, downgrade refusal, uninstall, portable.
# Screenshots of the VM screen go to $1 (default build/windows-e2e).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SHOTS=${1:-$ROOT/build/windows-e2e}
VERSION=$(tr -d '[:space:]' < "$ROOT/VERSION")
die() { printf 'Помилка: %s\n' "$*" >&2; exit 1; }
# shellcheck source=../../scripts/winvm.sh
source "$ROOT/scripts/winvm.sh"
mkdir -p "$SHOTS"

fails=0
phase() {
  echo "--- $1"
  local out
  out=$(winvm_run "powershell -NoProfile -ExecutionPolicy Bypass -File C:\\snowfall\\src\\tests\\windows\\e2e.ps1 -Phase $1 -Version $VERSION" 2>&1 | grep -v -e '^#< CLIXML' -e '^<Objs') || true
  echo "$out"
  grep -q '^FAIL' <<<"$out" && fails=$((fails + 1))
  return 0
}
guest_file() { winvm_run "if exist C:\\snowfall\\e2e\\$1 (echo yes)" | grep -q yes; }
wait_file() {
  local i
  for ((i = 0; i < ${2:-120}; i++)); do guest_file "$1" && return 0; sleep 2; done
  return 1
}

# An "older version" to upgrade from: the same program packaged as 1.0.0.
winvm_run "C:\\snowfall-tools\\inno\\ISCC.exe /Q /DAppVersion=1.0.0 /DSourceDir=C:\\snowfall\\stage\\Snowfall /OC:\\snowfall\\out C:\\snowfall\\src\\packaging\\windows\\snowfall.iss"

phase clean
phase install-old
phase upgrade
phase desktop
if wait_file ready-for-shot 120; then
  winvm_screenshot "$SHOTS/snow-on-window.png"
  winvm_run "type nul > C:\\snowfall\\e2e\\shot-done"
  if wait_file shaken 60; then
    winvm_screenshot "$SHOTS/after-shake.png"
  fi
  winvm_run "type nul > C:\\snowfall\\e2e\\shot2-done"
  phase desktop-result
else
  echo "FAIL: тестове вікно на робочому столі не дочекалось снігу"; fails=$((fails + 1))
fi
phase cli
phase fireflies
winvm_screenshot "$SHOTS/fireflies.png"
if [[ -f $SHOTS/fireflies.png ]]; then
  n=$(python3 "$ROOT/tests/nested/colour.py" "$SHOTS/fireflies.png" firefly)
  if ((n > 20)); then echo "ok: на знімку жовто-зелені світлячки ($n px)"; else echo "FAIL: на знімку немає світлячків ($n px)"; fails=$((fails + 1)); fi
else
  echo "FAIL: немає знімка світлячків"; fails=$((fails + 1))
fi
phase fireflies-result
phase downgrade
phase uninstall
phase portable

echo "Знімки екрана ВМ: $SHOTS"
((fails == 0)) || die "Windows e2e: $fails фаз(и) з помилками"
echo "Windows e2e: усе гаразд"
