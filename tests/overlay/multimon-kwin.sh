#!/usr/bin/env bash
# Overlay engine on KWin --virtual with three outputs of mixed scale and offsets (no Snowfall effect installed):
#   Virtual-0 1280x800 at 100 %, (0, 0)        -> logical 1280x800
#   Virtual-1 1280x800 at 150 %, (-853, 200)   -> logical 853.33x533.33, left of the origin (negative x), lower
#   Virtual-2 1280x800 at 125 %, (128, 800)    -> logical 1024x640, stacked below Virtual-0
# kwin_wayland --virtual makes equal outputs side by side; scales and positions come from kwinoutputconfig.json,
# which KWin writes on the first start and reads on the next one. KWin composites with QPainter in the container,
# so the surfaces are checked through a KWin script instead of screenshots.
# Runs inside the dev container on a private D-Bus (tests/overlay/run.sh).
# Usage: tests/overlay/multimon-kwin.sh <build-dir> <work-dir>
TEST_NAME="kwin --virtual, three outputs at 100/150/125 %"
source "$(dirname "$0")/common.sh"
unset DISPLAY WAYLAND_DISPLAY
export XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true
export QT_LOGGING_RULES="kwin_scripting.debug=true;js.debug=true;qml.debug=true"
SOCKET=snowfall-kwin-$$
KWIN_BIN="$RUNTIME/kwin_wayland" # a plain copy: the packaged binary's file capability cannot be granted here
cp "$(command -v kwin_wayland)" "$KWIN_BIN"
start_kwin() { # start_kwin <log>
  "$KWIN_BIN" --virtual --socket "$SOCKET" --width 1280 --height 800 --output-count 3 --no-lockscreen --no-global-shortcuts >"$1" 2>&1 &
  KWIN=$!
  wait_for 20 test -S "$XDG_RUNTIME_DIR/$SOCKET" || return 1
  wait_for 20 qdbus6 org.kde.KWin /KWin
}
stop_kwin() { kill "$KWIN" 2>/dev/null; wait "$KWIN" 2>/dev/null; }
kwin_script() { # kwin_script <file>: load and run a one-off script
  local id
  id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$1" "sf$RANDOM")
  qdbus6 org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script.run >/dev/null 2>&1
}
trap 'kill $KWIN 2>/dev/null' EXIT

start_kwin "$WORK/kwin-first.log" || { fail "kwin_wayland did not start: $(tail -5 "$WORK/kwin-first.log")"; finish; }
stop_kwin
python3 - "$XDG_CONFIG_HOME/kwinoutputconfig.json" <<'PY' || { fail "kwinoutputconfig.json not written as expected"; finish; }
import json, sys
path = sys.argv[1]
config = json.load(open(path))
outputs = next(s for s in config if s["name"] == "outputs")["data"]
setup = next(u for u in next(s for s in config if s["name"] == "setups")["data"] if len(u["outputs"]) == 3)["outputs"]
scale = {"Virtual-0": 1, "Virtual-1": 1.5, "Virtual-2": 1.25}
position = {"Virtual-0": (0, 0), "Virtual-1": (-853, 200), "Virtual-2": (128, 800)}
for o in outputs:
    o["scale"] = scale[o["connectorName"]]
for s in setup:
    x, y = position[outputs[s["outputIndex"]]["connectorName"]]
    s["position"] = {"x": x, "y": y}
json.dump(config, open(path, "w"), indent=1)
PY
start_kwin "$WORK/kwin.log" || { fail "kwin_wayland (configured) did not start: $(tail -5 "$WORK/kwin.log")"; finish; }
export WAYLAND_DISPLAY=$SOCKET
ok "kwin_wayland --virtual is up with three configured outputs"
# KWin rounds the 150 % output's logical size (853.33x533.33) down to whole pixels for its screen geometry.
EXPECTED='[[0, 0, 1280, 800], [-853, 200, 853, 533], [128, 800, 1024, 640]]'

[[ $(status_field engine) == overlay ]] && ok "no effect installed: engine overlay" || fail "engine: $("$SF" status --json)"
SNOWFALL_ENGINE=overlay "$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; finish; }
[[ $(status_field surface) == layershell ]] && ok "surface: layershell" || fail "surface: $("$SF" status --json)"
SOURCE=$(source_name)
[[ $SOURCE == kwin ]] && ok "window source: kwin" || fail "window source is $SOURCE, not kwin: $(field 'd["windowSourceLog"]')"
python3 "$OVERLAY_HERE/../nested/testwindow.py" kleft 400 260 >"$WORK/window.log" 2>&1 &
sleep 3
sed 's/__TITLE__/kleft/; s/__X__/-653/; s/__Y__/400/' "$OVERLAY_HERE/../nested/kwin-move.js" > "$WORK/move.js"
kwin_script "$WORK/move.js"
sleep 16
stats > "$WORK/stats.json"
screens "$EXPECTED" "three mixed-scale KWin outputs"
DPR=$(field 'sorted(float(s["dpr"]) for s in d["surfaces"])')
[[ $DPR == "[1.0, 1.25, 1.5]" ]] && ok "each surface draws at its output's scale ($DPR)" || fail "surface pixel ratios $DPR, expected [1.0, 1.25, 1.5]"
PER_PX=$(field '" ".join("%.1f" % (g["volume"] / g["w"]) for y in (0, 800) for g in d["ground"] if g["y"] == y)')
read -r UPPER LOWER <<<"$PER_PX"
check "${LOWER:-0} > ${UPPER:-1} * 0.5" && ok "the stacked output below gets its own snow (ground per px: upper $UPPER, lower $LOWER)" \
  || fail "the output below Virtual-0 is starved (ground per px: upper $UPPER, lower $LOWER)"
V=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="kleft")')
check "${V:-0} > 0" && ok "drift on the window on the 150 % output (volume $V)" || fail "no drift on the window on Virtual-1: $(stats)"
# KWin's view of the overlay: one input-less layer surface per output, covering it.
kwin_script "$OVERLAY_HERE/kwin-windows.js"
sleep 1
grep SFWIN "$WORK/kwin.log" > "$WORK/kwin-windows.txt"
SURF=$(python3 - "$WORK/kwin-windows.txt" <<'PY'
import re, sys
rows = []
for line in open(sys.argv[1]):
    f = dict(re.findall(r"(\w+)=(\S+)", line))
    if f.get("class") == "snowfall" and f.get("input") == "false":
        rows.append([round(float(f[k])) for k in ("x", "y", "w", "h")])
print(sorted(rows))
PY
)
[[ $SURF == "$(python3 -c "print(sorted($EXPECTED))")" ]] && ok "KWin shows one input-less overlay surface per output: $SURF" \
  || fail "overlay surfaces in KWin: $SURF, expected $EXPECTED ($(cat "$WORK/kwin-windows.txt"))"
grep -q 'class=testwindow.py x=-653 y=400 ' "$WORK/kwin-windows.txt" && ok "the test window sits on the 150 % output (-653, 400)" \
  || fail "the test window is not where the drift was expected: $(grep testwindow "$WORK/kwin-windows.txt")"
"$SF" quit 2>/dev/null; sleep 1
stop_kwin
finish
