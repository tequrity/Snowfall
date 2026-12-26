# Shared helpers of the overlay end-to-end tests (sourced; runs inside the dev container only).
# Every test gets a private HOME, config and runtime dir under its work dir.
set -uo pipefail
OVERLAY_HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
BUILD=$(realpath "$1")
WORK=$(realpath -m "$2")
SF="$BUILD/bin/snowfall"
rm -rf "$WORK"
mkdir -p "$WORK/home" "$WORK/config"
# Short runtime dir: Unix socket paths (Wayland, sway IPC, the control channel) are limited to ~107 bytes.
RUNTIME=$(mktemp -d /tmp/sf-rt.XXXXXX)
chmod 700 "$RUNTIME"
ln -sfn "$RUNTIME" "$WORK/runtime"
export HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/config" XDG_RUNTIME_DIR="$RUNTIME"
export NO_AT_BRIDGE=1 QT_ACCESSIBILITY=0 LIBGL_ALWAYS_SOFTWARE=1 SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none
unset SESSION_MANAGER SNOWFALL_ENGINE SNOWFALL_SURFACE
# Lots of snow fast, nothing melts: the checks need visible volumes within seconds.
printf '[General]\nDensity=220\nAccumulation=6\nMeltRate=0\nShakeSensitivity=0.7\nCheckUpdates=false\n' > "$XDG_CONFIG_HOME/snowfallrc"

FAILED=0
ok() { echo "ok: $*"; }
fail() { echo "FAIL: $*"; FAILED=1; }
note() { echo "note: $*"; }

stats() { "$SF" stats 2>/dev/null; }
# jq-like field access on the stats JSON: field <python expression on d>
field() { stats | python3 -c "import json,sys
try: d=json.load(sys.stdin)
except Exception: print(''); sys.exit()
print($1)" 2>/dev/null; }
status_field() { "$SF" status --json 2>/dev/null | python3 -c "import json,sys; print(json.load(sys.stdin).get('$1',''))" 2>/dev/null; }
# number comparison: check "<python bool expression>"
check() { python3 -c "import sys; sys.exit(0 if ($1) else 1)"; }

wait_for() { # wait_for <seconds> <command...>
  local t=$1; shift
  for _ in $(seq $((t * 5))); do "$@" >/dev/null 2>&1 && return 0; sleep 0.2; done
  return 1
}

# Bright, snow-like pixels in a region of a screenshot: bright <png> <x0> <y0> <x1> <y1>
bright() { python3 - "$@" <<'PY'
import sys
from PIL import Image
img = Image.open(sys.argv[1]).convert("RGB")
x0, y0, x1, y1 = (int(v) for v in sys.argv[2:6])
n = 0
px = img.load()
for y in range(max(0, y0), min(img.height, y1)):
    for x in range(max(0, x0), min(img.width, x1)):
        r, g, b = px[x, y]
        if r > 110 and g > 110 and b > 120:
            n += 1
print(n)
PY
}

# The window source is found on its own thread right after the start: wait for its name.
source_name() {
  local s
  for _ in $(seq 50); do
    s=$(status_field windowSource)
    [[ -n $s && $s != detecting ]] && { echo "$s"; return; }
    sleep 0.2
  done
  echo "${s:-?}"
}

finish() {
  "$SF" quit >/dev/null 2>&1
  sleep 0.5
  if [[ $FAILED == 0 ]]; then echo "PASS: $TEST_NAME"; else echo "FAILED: $TEST_NAME (logs in $WORK)"; fi
  exit $FAILED
}

# Multi-monitor layout check on the stats JSON: screens <expected JSON list of [x, y, w, h]> [label]
# Every expected screen has exactly one ground entry with the ground at its bottom edge across its whole width and
# snow on it, and exactly one overlay surface covering it; surfaces neither overlap nor leave gaps on a screen.
screens() {
  local out py
  py=$(cat <<'PY'
import json, sys
try:
    d = json.load(sys.stdin)
except Exception:
    print("FAIL: %s: no stats" % sys.argv[2]); sys.exit(1)
want = sorted(tuple(r) for r in json.loads(sys.argv[1]))
label = sys.argv[2]
rect = lambda e: (e["x"], e["y"], e["w"], e["h"])
bad = []
ground = d.get("ground", [])
got = sorted(rect(g) for g in ground)
if got != want:
    bad.append("screens %s, expected %s" % (got, want))
for g in ground:
    if abs(g["groundY"] - (g["y"] + g["h"])) > 0.5:
        bad.append("ground of %s at y=%s, not at its bottom %s" % (rect(g), g["groundY"], g["y"] + g["h"]))
    if g["groundRight"] > g["groundLeft"]:
        bad.append("ground of %s spans only %s..%s" % (rect(g), g["groundLeft"], g["groundRight"]))
    if not g["volume"] > 0:
        bad.append("no snow on the ground of %s" % (rect(g),))
surf = sorted(rect(s) for s in d.get("surfaces", []))
if surf != want:
    bad.append("surfaces %s, expected one per screen %s" % (surf, want))
for i, a in enumerate(surf):
    for b in surf[i + 1:]:
        if min(a[0] + a[2], b[0] + b[2]) > max(a[0], b[0]) and min(a[1] + a[3], b[1] + b[3]) > max(a[1], b[1]):
            bad.append("surfaces %s and %s overlap" % (a, b))
if bad:
    print("FAIL: %s: %s" % (label, "; ".join(bad)))
    sys.exit(1)
print("ok: %s: %d screens %s, ground at each bottom edge with snow (volumes %s), one surface each (dpr %s)" % (
    label, len(want), want, [round(g["volume"]) for g in ground], [s["dpr"] for s in d.get("surfaces", [])]))
PY
  )
  out=$(stats | python3 -c "$py" "$1" "${2:-screens}") || FAILED=1
  echo "$out"
}

# The fireflies style on the overlay: yellow-green lights with a glow, flying, settling nowhere. Restarts the daemon
# with that style. effects_check "<screenshot command; the png path is appended>" <x0> <y0> <x1> <y1>
# (a region without windows, in screenshot pixels) [light]. On a dark region the glow is measured too; "light" = the
# background there is white, where added light cannot show, so only the colour is checked. The snow settings are put back afterwards (the daemon keeps
# the fireflies until it is restarted: callers turn it off next).
effects_check() {
  local shot=$1 x0=$2 y0=$3 x1=$4 y1=$5
  cp "$XDG_CONFIG_HOME/snowfallrc" "$WORK/snowfallrc.before-fireflies"
  _effects_check "$shot" "$x0" "$y0" "$x1" "$y1" "${6:-dark}"
  cp "$WORK/snowfallrc.before-fireflies" "$XDG_CONFIG_HOME/snowfallrc"
}
_effects_check() {
  local shot=$1 x0=$2 y0=$3 x1=$4 y1=$5 bg=$6 png="$WORK/fireflies.png" ff gl g
  printf '[General]\nDensity=150\nFlakeSize=1.6\nMeltRate=0\nCheckUpdates=false\nFlakeColor=#C6FF3D\nBrightness=1.3\nGlow=0.7\nPulseDepth=0.4\nPulseSpeed=0.25\nMotion=1\n' \
    > "$XDG_CONFIG_HOME/snowfallrc"
  # restart: a fresh daemon (it waits for the old one to quit), so the fireflies start with no snow lying anywhere.
  "$SF" restart 2>"$WORK/on-fireflies.log" || { fail "snowfall restart with fireflies: $(cat "$WORK/on-fireflies.log")"; return; }
  sleep 6
  eval "$shot \"\$png\"" >/dev/null 2>&1 || { fail "no screenshot of the fireflies"; return; }
  ff=$(python3 "$OVERLAY_HERE/../nested/colour.py" "$png" firefly "$x0" "$y0" "$x1" "$y1")
  gl=$(python3 "$OVERLAY_HERE/../nested/colour.py" "$png" glow "$x0" "$y0" "$x1" "$y1")
  if [[ $bg == light ]]; then
    check "${ff:-0} > 20" && ok "fireflies are yellow-green ($ff px; white background: the glow cannot show)" \
      || fail "no yellow-green fireflies ($ff px)"
  else
    check "${ff:-0} > 20 and ${gl:-0} > ${ff:-0} * 2" && ok "fireflies glow yellow-green ($ff px bright, $gl px of light)" \
    || fail "no glowing fireflies ($ff px bright, $gl px of light)"
  fi
  g=$(field 'd["groundVolume"] + d["driftVolume"]')
  check "${g:-1} == 0" && ok "fireflies settle nowhere" || fail "fireflies landed: $(stats)"
}
