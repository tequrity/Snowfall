#!/usr/bin/env bash
# Overlay engine on Hyprland (native Wayland, wlr-layer-shell): a real Hyprland in the test guest of tests/vm/boot.sh
# (run by tests/overlay/run.sh hyprland → tests/vm/hyprland.sh overlay), on a private D-Bus.
# Usage: tests/overlay/hyprland.sh <build-dir> <work-dir>
TEST_NAME="hyprland (virtio GPU guest, layer shell)"
source "$(dirname "$0")/common.sh"
source "$OVERLAY_HERE/../vm/hyprland-session.sh"
[[ -n ${SNOWFALL_VM_WORK:-} ]] || { fail "run this in the test guest: tests/overlay/run.sh hyprland"; finish; }
unset DISPLAY WAYLAND_DISPLAY HYPRLAND_INSTANCE_SIGNATURE SWAYSOCK
export XDG_CURRENT_DESKTOP=Hyprland XDG_SESSION_TYPE=wayland
hypr_config "$WORK/hyprland.lua" \
  'hl.monitor({ output = "Virtual-1", mode = "1280x800", position = "0x0", scale = 1 })' \
  'hl.window_rule({ match = { title = "^target$" }, float = true, size = { 560, 360 }, move = { 600, 220 } })'
start_hyprland "$WORK/hyprland.lua" "$WORK/hyprland.log" || { fail "Hyprland did not start: $(tail -5 "$WORK/hyprland.log")"; finish; }
trap 'kill $HYPR_PID 2>/dev/null' EXIT
ok "Hyprland is up ($WAYLAND_DISPLAY, $(Hyprland --version | head -1 | cut -d' ' -f2))"

target() { field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")'; }
grim "$WORK/before.png" 2>/dev/null
[[ $(status_field engine) == overlay ]] && ok "engine chosen: overlay" || fail "engine is not overlay: $("$SF" status --json)"
"$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; finish; }
ok "snowfall on started the daemon"
[[ $(status_field surface) == layershell ]] && ok "surface: layershell" || fail "surface is not layershell: $("$SF" status --json)"
SOURCE=$(source_name)
[[ $SOURCE == hyprland ]] && ok "window source: hyprland" || fail "window source is $SOURCE, not hyprland: $(field 'd["windowSourceLog"]')"
hyprctl -j layers > "$WORK/layers.json"
python3 - "$WORK/layers.json" <<'PY' && ok "Hyprland shows the overlay as a full-output layer surface (overlay layer, namespace snowfall-overlay)" || fail "no snowfall-overlay layer surface: $(cat "$WORK/layers.json")"
import json, sys
mons = json.load(open(sys.argv[1]))
ls = [l for m in mons.values() for l in m["levels"].get("3", []) if l["namespace"] == "snowfall-overlay"]
sys.exit(0 if any((l["w"], l["h"]) == (1280, 800) for l in ls) else 1)
PY
foot --title target sleep 600 >/dev/null 2>&1 &
sleep 12
stats > "$WORK/stats-1.json"
G1=$(field 'd["groundVolume"]')
sleep 6
G2=$(field 'd["groundVolume"]')
check "${G1:-0} > 0 and ${G2:-0} > ${G1:-0}" && ok "ground snow grows ($G1 -> $G2)" || fail "no growing ground snow ($G1 -> $G2): $(stats)"
FPS=$(field 'd["fps"]')
check "${FPS:-0} > 10" && ok "frames: ${FPS} fps" || fail "too few frames: ${FPS} fps"
GY=$(field 'd["ground"][0]["groundY"]')
check "${GY:-0} == 800" && ok "ground at the bottom of the output (y=$GY)" || fail "ground at y=$GY, expected 800"
grim "$WORK/hyprland-snow.png" 2>/dev/null || fail "grim could not take a screenshot"
# Left of the floating window: only the background and the snow.
N=$(bright "$WORK/hyprland-snow.png" 0 0 580 760)
B=$(bright "$WORK/before.png" 0 0 580 760)
check "${N:-0} > ${B:-0} + 40" && ok "the layer-shell surface shows flakes ($B -> $N bright px)" || fail "no flakes in the screenshot ($B -> $N)"
V=$(target)
check "${V:-0} > 0" && ok "drift on the floating window (volume $V)" || fail "no drift on the window: $(stats)"
# A hand shake is irregular: offsets vary, so a source that samples the window at a steady rate cannot miss the
# motion by seeing it at the same spot every time (a strict two-point alternation aliased with the 33 ms refresh).
for d in 0 110 30 95 10 120 45 85 0 105 20 115 55 90 5 100 35 120 15 80 0 110 40 95; do hypr "hl.dsp.window.move({ window = \"title:^target\$\", x = $((600 + d)), y = 220 })"; sleep 0.03; done
sleep 1.5
V2=$(target)
check "${V2:-0} < ${V:-0} * 0.5" && ok "shaking removed snow ($V -> $V2)" || fail "shake left too much snow ($V -> $V2)"

# Mixed monitors: a 125 % monitor left of Virtual-1 at a negative offset and a 150 % one below it, added while
# snowing. Every monitor gets its own ground at its own bottom edge, and a window moved to the 125 % one collects a
# drift there.
hypr_monitor '{ output = "HEADLESS-2", mode = "1280x800", position = "-1024x-200", scale = 1.25 }'
hypr_monitor '{ output = "HEADLESS-3", mode = "1200x900", position = "0x800", scale = 1.5 }'
hyprctl output create headless HEADLESS-2 >/dev/null
hyprctl output create headless HEADLESS-3 >/dev/null
hypr 'hl.dsp.window.move({ window = "title:^target$", monitor = "HEADLESS-2" })'
hypr 'hl.dsp.window.move({ window = "title:^target$", x = -900, y = 0 })'
hypr 'hl.dsp.window.resize({ window = "title:^target$", x = 500, y = 300 })'
sleep 10
stats > "$WORK/stats-mixed.json"
hyprctl -j monitors > "$WORK/monitors-mixed.json"
hyprctl -j clients > "$WORK/clients-mixed.json"
python3 - "$WORK/stats-mixed.json" <<'PY' && ok "three outputs: ground at y=800 / 440 / 1400 (bottom edges of Virtual-1, the 125 % and the 150 % monitor)" || fail "ground per monitor wrong: $(field 'd["ground"]')"
import json, sys
g = json.load(open(sys.argv[1]))["ground"]
ys = sorted(round(s["groundY"]) for s in g)
sys.exit(0 if ys == [440, 800, 1400] else 1)
PY
W=$(python3 -c "import json; c=[c for c in json.load(open('$WORK/clients-mixed.json')) if c['title']=='target'][0]; print(c['at']+c['size'])")
note "target window on HEADLESS-2: $W"
sleep 6
V3=$(target)
check "${V3:-0} > 0" && ok "drift on the window on the 125 % monitor (volume $V3, frame $W)" || fail "no drift on the window on the 125 % monitor: $(stats)"
# Regions without the window (physical pixels): left of it on HEADLESS-2, everything on HEADLESS-3.
for out in "HEADLESS-2 0 0 140 760" "HEADLESS-3 0 0 1200 860"; do
  set -- $out
  out=$1
  if grim -o "$out" "$WORK/hyprland-$out.png" 2>/dev/null; then
    SIZE=$(python3 -c "from PIL import Image; print('%dx%d' % Image.open('$WORK/hyprland-$out.png').size)")
    N2=$(bright "$WORK/hyprland-$out.png" "$2" "$3" "$4" "$5")
    check "${N2:-0} > 20" && ok "flakes on $out ($SIZE px, $N2 bright px)" || fail "no flakes on $out ($N2)"
  else
    fail "grim could not capture $out"
  fi
done
effects_check "grim -o HEADLESS-3" 0 0 1200 860 light
"$SF" off 2>/dev/null; sleep 0.8
"$SF" status >/dev/null; [[ $? == 1 ]] && ok "off: status says off" || fail "status after off"
hyprctl -j layers | grep -q snowfall-overlay && fail "overlay layer surface still there after off" || ok "overlay gone after off"
"$SF" quit >/dev/null 2>&1
pkill -x foot 2>/dev/null
stop_hyprland
trap - EXIT
finish
