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
