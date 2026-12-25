#!/usr/bin/env bash
# End-to-end tests of the overlay engine (desktops without the KWin effect), all inside the dev container: headless
# X11 + xfwm4, headless Sway, KWin --virtual, and each of them with three monitors of mixed scales and offsets
# (multimon-*); Hyprland in a QEMU guest of its own image (hyprland → tests/vm/hyprland.sh overlay). Never touches the
# host's display or session.
# Usage: tests/overlay/run.sh [x11|sway|kwin|multimon-x11|multimon-sway|multimon-kwin|hyprland ...]   (default: all)
# Builds into build-ct/ with the container's toolchain first (SNOWFALL_JOBS=N limits the parallel jobs). Output: ok:/FAIL: lines, PASS:/FAILED: per test.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BASE=snowfall-dev:debian13
IMAGE=${SNOWFALL_DEV_IMAGE:-snowfall-dev:debian13-a}
TESTS=("$@")
[[ ${#TESTS[@]} == 0 ]] && TESTS=(x11 sway kwin multimon-x11 multimon-sway multimon-kwin hyprland)
BUILD="$ROOT/build-ct"
RC=0
if [[ " ${TESTS[*]} " == *" hyprland "* ]]; then
  "$ROOT/tests/vm/hyprland.sh" overlay || RC=1
  REST=()
  for t in "${TESTS[@]}"; do [[ $t == hyprland ]] || REST+=("$t"); done
  TESTS=("${REST[@]}")
  [[ ${#TESTS[@]} == 0 ]] && exit $RC
fi

if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
  docker image inspect "$BASE" >/dev/null 2>&1 || { echo "FAIL: dev image $BASE missing (docker build -t $BASE -f packaging/ci/debian13-dev.Dockerfile packaging/ci)"; exit 1; }
  docker build -q -t "$IMAGE" -f "$ROOT/packaging/ci/debian13-dev-overlay.Dockerfile" "$ROOT/packaging/ci" >/dev/null
fi

# The container user must exist for D-Bus: the image's passwd plus this user.
mkdir -p "$BUILD/overlay-e2e"
docker run --rm "$IMAGE" cat /etc/passwd > "$BUILD/overlay-e2e/passwd"
docker run --rm "$IMAGE" cat /etc/group > "$BUILD/overlay-e2e/group"
echo "snowfall:x:$(id -u):$(id -g)::/tmp/home:/bin/bash" >> "$BUILD/overlay-e2e/passwd"
echo "snowfall:x:$(id -g):" >> "$BUILD/overlay-e2e/group"

INNER='
set -e
cmake -S . -B build-ct -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo >/dev/null
ninja -C build-ct '"${SNOWFALL_JOBS:+-j$SNOWFALL_JOBS}"' >/dev/null
set +e
rc=0
for t in '"${TESTS[*]}"'; do
  echo "==> overlay e2e: $t"
  timeout 150 dbus-run-session -- tests/overlay/$t.sh build-ct build-ct/overlay-e2e/$t || rc=1
  pkill -u "$(id -u)" -f "[b]uild-ct/bin/snowfall daemon" 2>/dev/null || true
done
exit $rc
'
docker run --rm --init --user "$(id -u):$(id -g)" -e HOME=/tmp/home -e NO_COLOR=1 \
  -v "$ROOT:$ROOT" -v "$BUILD/overlay-e2e/passwd:/etc/passwd:ro" -v "$BUILD/overlay-e2e/group:/etc/group:ro" \
  --shm-size 512m -w "$ROOT" "$IMAGE" bash -c "$INNER" || RC=1
exit $RC
