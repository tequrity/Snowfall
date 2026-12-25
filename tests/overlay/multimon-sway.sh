#!/usr/bin/env bash
# Overlay engine on three headless Sway outputs with mixed scales and offsets:
#   HEADLESS-1 1280x800  at 100 %, (0, 0)           -> logical 1280x800
#   HEADLESS-2 1920x1080 at 150 %, (-1280, 200)     -> logical 1280x720, left of the origin (negative x), lower
#   HEADLESS-3 1280x800  at 125 %, (128, 800)       -> logical 1024x640, stacked below HEADLESS-1
# Checks per screen: the ground lies on its bottom edge and gets snow, one layer-shell surface covers it exactly,
# a window on the 150 % output gets a drift, flakes and ground are drawn on every output (grim -o, device pixels).
# Runs inside the dev container on a private D-Bus (tests/overlay/run.sh).
# Usage: tests/overlay/multimon-sway.sh <build-dir> <work-dir>
TEST_NAME="sway, three outputs at 100/150/125 %"
source "$(dirname "$0")/common.sh"
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK
export WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=3 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=${WLR_RENDERER:-pixman}
export XDG_CURRENT_DESKTOP=sway
cat > "$WORK/sway.conf" <<CFG
xwayland disable
output HEADLESS-1 resolution 1280x800 position 0 0 scale 1 bg #203040 solid_color
output HEADLESS-2 resolution 1920x1080 position -1280 200 scale 1.5 bg #203040 solid_color
output HEADLESS-3 resolution 1280x800 position 128 800 scale 1.25 bg #203040 solid_color
default_border normal
for_window [title="^left$"] floating enable, resize set 500 300, move position 300 200
CFG
EXPECTED='[[0, 0, 1280, 800], [-1280, 200, 1280, 720], [128, 800, 1024, 640]]'

sway -c "$WORK/sway.conf" >"$WORK/sway.log" 2>&1 &
SWAY=$!
trap 'kill $SWAY 2>/dev/null' EXIT
wait_for 15 sh -c 'ls "$XDG_RUNTIME_DIR"/wayland-* >/dev/null 2>&1 && ls "$XDG_RUNTIME_DIR"/sway-ipc.* >/dev/null 2>&1' \
  || { fail "sway did not start: $(tail -5 "$WORK/sway.log")"; finish; }
export WAYLAND_DISPLAY=$(basename "$(ls "$XDG_RUNTIME_DIR"/wayland-? | head -1)")
export SWAYSOCK=$(ls "$XDG_RUNTIME_DIR"/sway-ipc.* | head -1)
swaymsg -t get_outputs -r > "$WORK/outputs.json"
LAYOUT=$(python3 -c "import json; print(sorted([o['rect'][k] for k in ('x','y','width','height')] for o in json.load(open('$WORK/outputs.json'))))")
[[ $LAYOUT == "$(python3 -c "print(sorted($EXPECTED))")" ]] && ok "sway laid out the outputs as configured: $LAYOUT" \
  || fail "sway's layout is $LAYOUT, expected $EXPECTED (fix the test, not the app)"

"$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; finish; }
[[ $(status_field surface) == layershell ]] && ok "surface: layershell" || fail "surface is not layershell: $("$SF" status --json)"
SOURCE=$(source_name)
[[ $SOURCE == sway ]] && ok "window source: sway" || fail "window source is $SOURCE, not sway: $(field 'd["windowSourceLog"]')"
# The window opens on the focused output; the rule floats it at (300, 200) inside HEADLESS-2's workspace.
swaymsg focus output HEADLESS-2 >/dev/null
foot --title left >/dev/null 2>&1 &
wait_for 10 sh -c 'swaymsg -t get_tree | grep -q "\"name\": \"left\""' || fail "test window did not appear"
sleep 0.5
WIN=$(swaymsg -t get_tree -r | python3 -c "import json,sys
def walk(n):
    yield n
    for c in n.get('nodes', []) + n.get('floating_nodes', []): yield from walk(c)
w = next(n for n in walk(json.load(sys.stdin)) if n.get('name') == 'left')
print(w['rect']['x'], w['rect']['y'] - w['deco_rect']['height'])")
[[ $WIN == "-980 400" ]] && ok "window 'left' is on the 150 % output at $WIN" || fail "window 'left' at $WIN, expected -980 400"
sleep 16
stats > "$WORK/stats.json"
screens "$EXPECTED" "three mixed-scale outputs"
# HEADLESS-3 lies right below HEADLESS-1: its flakes start over HEADLESS-1's ground and must still reach its own.
PER_PX=$(field '" ".join("%.1f" % (g["volume"] / g["w"]) for y in (0, 800) for g in d["ground"] if g["y"] == y)')
read -r UPPER LOWER <<<"$PER_PX"
check "${LOWER:-0} > ${UPPER:-1} * 0.5" && ok "the stacked output below gets its own snow (ground per px: upper $UPPER, lower $LOWER)" \
  || fail "the output below HEADLESS-1 is starved (ground per px: upper $UPPER, lower $LOWER)"
V=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="left")')
check "${V:-0} > 0" && ok "drift on the window on the 150 % output (volume $V)" || fail "no drift on the window on HEADLESS-2: $(stats)"
DPR=$(field 'sorted(float(s["dpr"]) for s in d["surfaces"])')
[[ $DPR == "[1.0, 1.25, 1.5]" ]] && ok "each surface draws at its output's scale ($DPR)" || fail "surface pixel ratios $DPR, expected [1.0, 1.25, 1.5]"

# Screenshots per output (device pixels): flakes in the upper part, the ground drift along the bottom edge, and
# on HEADLESS-2 the drift right above the window's top edge (logical (300, 200) -> 450, 300 px at 150 %).
for spec in "HEADLESS-1 1280 800" "HEADLESS-2 1920 1080" "HEADLESS-3 1280 800"; do
  read -r name pw ph <<<"$spec"
  if ! grim -o "$name" "$WORK/$name.png" 2>/dev/null; then fail "grim could not capture $name"; continue; fi
  SIZE=$(python3 -c "from PIL import Image; print('%dx%d' % Image.open('$WORK/$name.png').size)")
  [[ $SIZE == "${pw}x${ph}" ]] || fail "$name screenshot is $SIZE, expected ${pw}x${ph}"
  # HEADLESS-2: only left of the window (it starts at x = 450 px there).
  TOP=$(bright "$WORK/$name.png" 0 0 $([[ $name == HEADLESS-2 ]] && echo 440 || echo "$pw") $((ph / 2)))
  BOTTOM=$(bright "$WORK/$name.png" 0 $((ph - ph / 40)) "$pw" "$ph")
  check "${TOP:-0} > 40" && ok "$name: flakes drawn ($TOP bright px in the upper half)" || fail "$name: no flakes ($TOP)"
  check "${BOTTOM:-0} > $pw / 4" && ok "$name: ground snow along the bottom edge ($BOTTOM bright px in the last $((ph / 40)) rows)" \
    || fail "$name: no ground snow at the bottom edge ($BOTTOM bright px)"
done
ABOVE=$(bright "$WORK/HEADLESS-2.png" 450 270 1200 300)
check "${ABOVE:-0} > 150" && ok "HEADLESS-2: drift drawn on the window's top edge ($ABOVE bright px)" || fail "HEADLESS-2: no drift above the window ($ABOVE)"

# Unplug the 150 % output while snowing: two screens remain, nothing is left on the removed one.
swaymsg output HEADLESS-2 disable >/dev/null 2>&1
sleep 3
screens '[[0, 0, 1280, 800], [128, 800, 1024, 640]]' "after disabling HEADLESS-2"
"$SF" off 2>/dev/null
finish
