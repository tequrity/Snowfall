#!/usr/bin/env bash
# Measures the overlay engine's cost in a session that the caller has already made private (nested KWin on the host,
# or a headless compositor in the dev container): starts `snowfall daemon` with the given surface, lets the snow
# settle, then samples the daemon's CPU time and the frame rate it reports.
# Usage: measure.sh <build-dir> <work-dir> <surface: x11|layershell> <max-cpu-%> <min-fps> [renderer: gpu|software|any]
# Environment: SNOWFALL_PERF_WARMUP (s, default 15), SNOWFALL_PERF_SAMPLE (s, default 20).
# Prints "perf: ..." with the numbers and "PASS:"/"FAIL:"; exit 0 = within the thresholds.
# Only stops the daemon it started itself (by its PID and through its own private control channel).
set -uo pipefail
BUILD=$(realpath "$1"); WORK=$(realpath -m "$2"); SURFACE=$3; MAX_CPU=$4; MIN_FPS=$5; RENDERER=${6:-any}
HERE=$(cd "$(dirname "$0")" && pwd)
SF="$BUILD/bin/snowfall"
WARMUP=${SNOWFALL_PERF_WARMUP:-15}
SAMPLE=${SNOWFALL_PERF_SAMPLE:-20}
[[ -x $SF ]] || { echo "FAIL: $SF not built"; exit 1; }
# The caller gives this run its own runtime dir (control channel, Wayland sockets); refuse the user's real one.
[[ -n ${XDG_RUNTIME_DIR:-} && $XDG_RUNTIME_DIR != /run/user/* ]] || { echo "FAIL: XDG_RUNTIME_DIR is not private ($XDG_RUNTIME_DIR)"; exit 1; }
mkdir -p "$WORK"
# Every snowfall call (daemon, on, stats, quit) goes to the overlay engine of this run.
export SNOWFALL_ENGINE=overlay SNOWFALL_SURFACE=$SURFACE
LOG="$WORK/daemon-$SURFACE.log"
# The daemon's control channel (src/app/controlchannel.cpp): a socket in the runtime dir named after the session.
# Too long a path would make it fall back to a name shared by every session of this user: refuse that.
SESSION=${WAYLAND_DISPLAY:-${DISPLAY:-default}}
CHANNEL="$XDG_RUNTIME_DIR/snowfall-${SESSION//[^A-Za-z0-9_.-]/_}"
(( ${#CHANNEL} < 100 )) || { echo "FAIL: runtime dir path too long for a private control channel ($CHANNEL)"; exit 1; }
[[ ! -e $CHANNEL ]] || { echo "FAIL: a snowfall daemon already serves this session ($CHANNEL)"; exit 1; }

stats_field() { "$SF" stats 2>/dev/null | python3 -c "import json,sys
try: d=json.load(sys.stdin)
except Exception: sys.exit()
print($1)" 2>/dev/null; }
cpu_ticks() { awk '{print $14 + $15}' "/proc/$1/stat" 2>/dev/null; } # utime + stime of all threads

# Two ordinary windows, so drifts and the window source take part as on a real desktop.
WINDOWS=()
for spec in "perf-a 640 360" "perf-b 480 300"; do
  # shellcheck disable=SC2086 # title and size are separate arguments
  python3 "$HERE/../nested/testwindow.py" $spec >"$WORK/window-${spec%% *}.log" 2>&1 &
  WINDOWS+=($!)
  sleep 0.5
done

"$SF" daemon --background >"$LOG" 2>&1 &
DAEMON=$!
cleanup() {
  "$SF" quit >/dev/null 2>&1
  for _ in $(seq 30); do kill -0 "$DAEMON" 2>/dev/null || break; sleep 0.1; done
  kill "$DAEMON" 2>/dev/null
  kill "${WINDOWS[@]}" 2>/dev/null
  wait 2>/dev/null
}
trap cleanup EXIT

# Wait for its control channel, then turn the snow on through it (never through a second, detached daemon).
for _ in $(seq 100); do [[ -S $CHANNEL ]] && break; kill -0 "$DAEMON" 2>/dev/null || break; sleep 0.2; done
[[ -S $CHANNEL ]] || { echo "FAIL: the daemon opened no control channel at $CHANNEL: $(tail -5 "$LOG")"; exit 1; }
"$SF" on >>"$LOG" 2>&1 # a fresh config starts with the snow off
for _ in $(seq 100); do [[ -n $(stats_field 'd["fps"]') ]] && break; kill -0 "$DAEMON" 2>/dev/null || break; sleep 0.2; done
if grep -q "LayerShellQt is missing" "$LOG"; then
  echo "SKIP: overlay $SURFACE: this build has no LayerShellQt (build in the dev container for it)"
  exit 0
fi
if ! kill -0 "$DAEMON" 2>/dev/null || [[ -z $(stats_field 'd["fps"]') ]]; then
  echo "FAIL: the daemon does not draw: $(tail -5 "$LOG")"
  exit 1
fi
sleep "$WARMUP"
t0=$(cpu_ticks "$DAEMON"); s0=$(date +%s.%N)
sleep "$SAMPLE"
t1=$(cpu_ticks "$DAEMON"); s1=$(date +%s.%N)
[[ -n $t0 && -n $t1 ]] || { echo "FAIL: the daemon exited while measured: $(tail -5 "$LOG")"; exit 1; }
"$SF" stats > "$WORK/stats-$SURFACE.json" 2>/dev/null
read -r CPU FPS GOT_RENDERER GOT_SURFACE FLAKES < <(python3 - "$t0" "$t1" "$s0" "$s1" "$(getconf CLK_TCK)" "$WORK/stats-$SURFACE.json" <<'PY'
import json, sys
t0, t1, s0, s1, hz = (float(v) for v in sys.argv[1:6])
try:
    d = json.load(open(sys.argv[6]))
except Exception:
    d = {}
cpu = (t1 - t0) / hz / (s1 - s0) * 100
print(f"{cpu:.2f} {float(d.get('fps', 0)):.1f} {d.get('renderer', '?')} {d.get('surface', '?')} {d.get('flakes', 0)}")
PY
)
echo "perf: surface=$GOT_SURFACE renderer=$GOT_RENDERER cpu=${CPU}% fps=$FPS flakes=$FLAKES (limits: cpu <= ${MAX_CPU}%, fps >= $MIN_FPS)"
printf '{"surface":"%s","renderer":"%s","cpu":%s,"fps":%s,"flakes":%s,"maxCpu":%s,"minFps":%s}\n' \
  "$GOT_SURFACE" "$GOT_RENDERER" "$CPU" "$FPS" "$FLAKES" "$MAX_CPU" "$MIN_FPS" > "$WORK/perf-$SURFACE.json"

rc=0
[[ $GOT_SURFACE == "$SURFACE" ]] || { echo "FAIL: surface is $GOT_SURFACE, not $SURFACE"; rc=1; }
[[ $RENDERER == any || $GOT_RENDERER == "$RENDERER" ]] || { echo "FAIL: renderer is $GOT_RENDERER, not $RENDERER"; rc=1; }
python3 -c "import sys; sys.exit(0 if $CPU <= $MAX_CPU else 1)" || { echo "FAIL: daemon CPU ${CPU}% over ${MAX_CPU}%"; rc=1; }
python3 -c "import sys; sys.exit(0 if $FPS >= $MIN_FPS else 1)" || { echo "FAIL: ${FPS} fps under $MIN_FPS"; rc=1; }
[[ $rc == 0 ]] && echo "PASS: overlay $SURFACE: ${CPU}% CPU, ${FPS} fps" || echo "FAILED: overlay $SURFACE (logs in $WORK)"
exit $rc
