#!/usr/bin/env bash
# Performance gate of the overlay engine (`snowfall daemon`): CPU share of the daemon and the frame rate it reaches,
# with the default snow settings and two ordinary windows, against thresholds.
#
#   tests/perf/overlay-gpu.sh [gpu] [x11] [layershell]   real GPU: a nested KWin (a window in the current Plasma
#                                                        session) with its own Xwayland; default both surfaces
#   tests/perf/overlay-gpu.sh cpu [x11] [layershell]     no GPU: the dev container, llvmpipe software rendering
#                                                        (Xvfb + xfwm4, KWin --virtual); what CI runs
#
# Thresholds (environment): SNOWFALL_PERF_MAX_CPU (% of one core; gpu 8, cpu 60), SNOWFALL_PERF_MIN_FPS (gpu 50,
# cpu 20); SNOWFALL_PERF_LOOK=fireflies measures the heaviest look (full glow) instead of default snow; SNOWFALL_PERF_WARMUP / SNOWFALL_PERF_SAMPLE (seconds) set how long it settles and how long it is sampled.
# Results: "perf:" lines, perf-<surface>.json in the work dir (build/perf-gpu, build-ct/perf-cpu). Exit 0 = all within.
#
# Safety (gpu mode runs next to the live desktop session): the daemon only ever talks to the nested compositor's own
# Wayland socket and to an X socket that appeared after the nested KWin started and is held by that KWin or its
# Xwayland; otherwise the run refuses. The host DISPLAY / WAYLAND_DISPLAY are never used by the measured processes,
# and only processes this script started are stopped.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
MODE=gpu
if [[ ${1:-} == gpu || ${1:-} == cpu ]]; then MODE=$1; shift; fi
SURFACES=("$@")
[[ ${#SURFACES[@]} == 0 ]] && SURFACES=(x11 layershell)
for s in "${SURFACES[@]}"; do
  [[ $s == x11 || $s == layershell ]] || { echo "unknown surface: $s (x11, layershell)"; exit 64; }
done
[[ $(id -u) != 0 ]] || { echo "FAIL: do not run as root"; exit 1; }

if [[ $MODE == cpu ]]; then
  MAX_CPU=${SNOWFALL_PERF_MAX_CPU:-60}
  MIN_FPS=${SNOWFALL_PERF_MIN_FPS:-20}
  IMAGE=${SNOWFALL_DEV_IMAGE:-snowfall-dev:debian13-a}
  BUILD_CT="$ROOT/build-ct"
  if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
    docker image inspect snowfall-dev:debian13 >/dev/null 2>&1 \
      || { echo "FAIL: dev image snowfall-dev:debian13 missing (docker build -t snowfall-dev:debian13 -f packaging/ci/debian13-dev.Dockerfile packaging/ci)"; exit 1; }
    docker build -q -t "$IMAGE" -f "$ROOT/packaging/ci/debian13-dev-overlay.Dockerfile" "$ROOT/packaging/ci" >/dev/null
  fi
  # The container user must exist for D-Bus: the image's passwd plus this user (as tests/overlay/run.sh).
  mkdir -p "$BUILD_CT/perf-cpu-users"
  docker run --rm "$IMAGE" cat /etc/passwd > "$BUILD_CT/perf-cpu-users/passwd"
  docker run --rm "$IMAGE" cat /etc/group > "$BUILD_CT/perf-cpu-users/group"
  echo "snowfall:x:$(id -u):$(id -g)::/tmp/home:/bin/bash" >> "$BUILD_CT/perf-cpu-users/passwd"
  echo "snowfall:x:$(id -g):" >> "$BUILD_CT/perf-cpu-users/group"
  exec docker run --rm --init --user "$(id -u):$(id -g)" -e HOME=/tmp/home -e NO_COLOR=1 \
    -e SNOWFALL_PERF_WARMUP -e SNOWFALL_PERF_SAMPLE -e SNOWFALL_PERF_LOOK \
    -v "$ROOT:$ROOT" -v "$BUILD_CT/perf-cpu-users/passwd:/etc/passwd:ro" -v "$BUILD_CT/perf-cpu-users/group:/etc/group:ro" \
    --shm-size 512m -w "$ROOT" "$IMAGE" bash -c '
      set -e
      cmake -S . -B build-ct -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo >/dev/null
      ninja -C build-ct >/dev/null
      exec timeout 600 dbus-run-session -- tests/perf/container-inner.sh build-ct build-ct/perf-cpu '"$MAX_CPU $MIN_FPS ${SURFACES[*]}"
fi

# ---- gpu: nested KWin on the host -------------------------------------------------------------------------------
MAX_CPU=${SNOWFALL_PERF_MAX_CPU:-8}
MIN_FPS=${SNOWFALL_PERF_MIN_FPS:-50}
BUILD=$(realpath "${SNOWFALL_BUILD_DIR:-$ROOT/build}")
[[ -x $BUILD/bin/snowfall ]] || { echo "FAIL: $BUILD/bin/snowfall not built (./snowfall.sh build)"; exit 1; }
command -v kwin_wayland >/dev/null || { echo "FAIL: kwin_wayland not installed"; exit 1; }
[[ -n ${WAYLAND_DISPLAY:-} ]] || { echo "FAIL: needs a Wayland session to open the nested KWin window in"; exit 1; }
WORK="$BUILD/perf-gpu"
rm -rf "$WORK"
mkdir -p "$WORK/config"
# Short runtime dir (Unix socket paths are limited to ~107 bytes); run-nested.sh uses it through the link.
RUNTIME=$(mktemp -d /tmp/sf-perf.XXXXXX)
chmod 700 "$RUNTIME"
ln -sfn "$RUNTIME" "$WORK/runtime"
# The KWin effect stays off in the nested KWin (only the overlay engine draws); default snow, no update checks.
printf '[Plugins]\nsnowfallEnabled=false\n[Compositing]\nBackend=OpenGL\n' > "$WORK/config/kwinrc"
printf '[General]\nCheckUpdates=false\n' > "$WORK/config/snowfallrc"
# SNOWFALL_PERF_LOOK=fireflies: the heaviest look instead (full glow: a halo pass over every flake, flying, twinkling).
[[ ${SNOWFALL_PERF_LOOK:-} == fireflies ]] && printf 'Glow=1\nBrightness=1.3\nFlakeColor=#C6FF3D\nPulseDepth=0.9\nPulseSpeed=0.25\nMotion=1\n' >> "$WORK/config/snowfallrc"
# X sockets that exist now belong to other sessions (the live one among them): never to be used.
BEFORE=$(ls /tmp/.X11-unix 2>/dev/null | tr '\n' ' ')
export SNOWFALL_NESTED_XWAYLAND=1
rc=0
"$ROOT/tests/nested/run-nested.sh" "$BUILD" "$WORK" -- \
  "$HERE/nested-inner.sh" "$BUILD" "$WORK" "$BEFORE" "$MAX_CPU" "$MIN_FPS" "${SURFACES[@]}" || rc=$?
rm -rf "$RUNTIME"
exit $rc
