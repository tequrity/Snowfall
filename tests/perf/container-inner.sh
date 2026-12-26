#!/usr/bin/env bash
# CPU-only variant of the overlay performance gate, inside the dev container on a private D-Bus
# (tests/perf/overlay-gpu.sh cpu): software rendering (llvmpipe), x11 on Xvfb + xfwm4, layershell on KWin --virtual.
# Usage: container-inner.sh <build-dir> <work-dir> <max-cpu> <min-fps> <surface>...
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=$(realpath "$1"); WORK=$(realpath -m "$2"); MAX_CPU=$3; MIN_FPS=$4; shift 4
[[ -f /.dockerenv ]] || { echo "FAIL: the cpu variant runs only inside the dev container (tests/perf/overlay-gpu.sh cpu)"; exit 1; }
rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/config"
RUNTIME=$(mktemp -d /tmp/sf-perf.XXXXXX) # short: Unix socket paths are limited to ~107 bytes
chmod 700 "$RUNTIME"
export HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/config" XDG_RUNTIME_DIR="$RUNTIME"
export NO_AT_BRIDGE=1 QT_ACCESSIBILITY=0 LIBGL_ALWAYS_SOFTWARE=1 SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none
printf '[General]\nCheckUpdates=false\n' > "$XDG_CONFIG_HOME/snowfallrc" # default snow
# SNOWFALL_PERF_LOOK=fireflies: the heaviest look instead (full glow: a halo pass over every flake, flying, twinkling).
[[ ${SNOWFALL_PERF_LOOK:-} == fireflies ]] && printf 'Glow=1\nBrightness=1.3\nFlakeColor=#C6FF3D\nPulseDepth=0.9\nPulseSpeed=0.25\nMotion=1\n' >> "$XDG_CONFIG_HOME/snowfallrc"
unset DISPLAY WAYLAND_DISPLAY

wait_for() { local t=$1; shift; for _ in $(seq $((t * 5))); do "$@" >/dev/null 2>&1 && return 0; sleep 0.2; done; return 1; }
PIDS=()
trap 'kill "${PIDS[@]}" 2>/dev/null; wait 2>/dev/null; rm -rf "$RUNTIME"' EXIT

rc=0
for s in "$@"; do
  if [[ $s == x11 ]]; then
    Xvfb :98 -screen 0 1280x800x24 +extension Composite -nolisten tcp >"$WORK/xvfb.log" 2>&1 &
    PIDS+=($!)
    wait_for 10 env DISPLAY=:98 xdpyinfo || { echo "FAIL: Xvfb did not start"; rc=1; continue; }
    DISPLAY=:98 xfwm4 --compositor=on --sm-client-disable >"$WORK/xfwm4.log" 2>&1 &
    PIDS+=($!)
    wait_for 10 env DISPLAY=:98 sh -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q window' || { echo "FAIL: xfwm4 did not start"; rc=1; continue; }
    DISPLAY=:98 GDK_BACKEND=x11 XDG_CURRENT_DESKTOP=XFCE "$HERE/measure.sh" "$BUILD" "$WORK" x11 "$MAX_CPU" "$MIN_FPS" any || rc=1
    kill "${PIDS[@]}" 2>/dev/null; wait 2>/dev/null; PIDS=() # the next surface is measured on an idle machine
  else
    # The packaged kwin_wayland has file capabilities an unprivileged container may not grant: run a plain copy.
    cp "$(command -v kwin_wayland)" "$RUNTIME/kwin_wayland"
    printf '[Compositing]\nBackend=OpenGL\n' > "$XDG_CONFIG_HOME/kwinrc"
    "$RUNTIME/kwin_wayland" --virtual --socket perf-kwin --width 1280 --height 800 --no-lockscreen --no-global-shortcuts \
      >"$WORK/kwin.log" 2>&1 &
    PIDS+=($!)
    wait_for 20 test -S "$RUNTIME/perf-kwin" || { echo "FAIL: kwin_wayland did not start"; rc=1; continue; }
    WAYLAND_DISPLAY=perf-kwin XDG_CURRENT_DESKTOP=KDE "$HERE/measure.sh" "$BUILD" "$WORK" layershell "$MAX_CPU" "$MIN_FPS" any || rc=1
    kill "${PIDS[@]}" 2>/dev/null; wait 2>/dev/null; PIDS=()
  fi
done
exit $rc
