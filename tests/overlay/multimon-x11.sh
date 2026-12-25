#!/usr/bin/env bash
# Overlay engine on X11 with three RandR 1.5 monitors of different sizes, one at a negative offset, one stacked
# below another, and different Qt scale factors per monitor (100 / 150 / 125 %): the x11 surface, the x11 window
# source, X device pixels in the simulation.
# The X server is the rootless Xwayland of a headless Sway (its outputs become RandR monitors): Xvfb keeps a single
# monitor and ignores `xrandr --setmonitor`. Snowfall sees a plain X11 session (no WAYLAND_DISPLAY,
# XDG_SESSION_TYPE=x11); sway's X window manager publishes the EWMH lists and owns _NET_WM_CM_S0.
# Runs inside the dev container on a private D-Bus (tests/overlay/run.sh).
# Usage: tests/overlay/multimon-x11.sh <build-dir> <work-dir>
TEST_NAME="x11, three RandR monitors of different sizes and scales"
source "$(dirname "$0")/common.sh"
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK
export WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=3 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=${WLR_RENDERER:-pixman}
cat > "$WORK/sway.conf" <<CFG
xwayland enable
output HEADLESS-1 resolution 1280x800 position 0 0 bg #203040 solid_color
output HEADLESS-2 resolution 1280x720 position -1280 200 bg #203040 solid_color
output HEADLESS-3 resolution 1024x640 position 128 800 bg #203040 solid_color
default_border none
for_window [title="^xleft$"] floating enable, resize set 500 300, move position 300 200
exec sh -c 'echo \$DISPLAY > $WORK/display'
CFG
# X device pixels: the monitors' X rectangles. The overlay and the simulation work in these.
EXPECTED='[[0, 0, 1280, 800], [-1280, 200, 1280, 720], [128, 800, 1024, 640]]'

sway -c "$WORK/sway.conf" >"$WORK/sway.log" 2>&1 &
SWAY=$!
trap 'kill $SWAY 2>/dev/null' EXIT
wait_for 15 test -s "$WORK/display" || { fail "sway did not start: $(tail -5 "$WORK/sway.log")"; finish; }
WAYLAND_SOCKET_NAME=$(basename "$(ls "$XDG_RUNTIME_DIR"/wayland-? | head -1)")
SWAYSOCK=$(ls "$XDG_RUNTIME_DIR"/sway-ipc.* | head -1)
export DISPLAY=$(cat "$WORK/display") XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=XFCE GDK_BACKEND=x11
wait_for 15 sh -c 'xrandr --listmonitors | grep -q "Monitors: 3"' || fail "Xwayland did not come up with 3 monitors: $(xrandr --listmonitors 2>&1)"
MONITORS=$(xrandr --listmonitors | python3 -c "import re,sys
print(sorted([int(a), int(b), int(c), int(d)] for c, d, a, b in re.findall(r'(\d+)/\d+x(\d+)/\d+\+(-?\d+)\+(-?\d+)', sys.stdin.read())))")
[[ $MONITORS == "$(python3 -c "print(sorted($EXPECTED))")" ]] && ok "RandR monitors as laid out: $MONITORS" \
  || fail "RandR monitors are $MONITORS, expected $EXPECTED (fix the test, not the app)"
swaym() { WAYLAND_DISPLAY=$WAYLAND_SOCKET_NAME SWAYSOCK=$SWAYSOCK swaymsg "$@"; }

# Per-monitor Qt scale factors: the overlay maps each QScreen back to X device pixels (compositorGeometry).
export QT_SCREEN_SCALE_FACTORS="HEADLESS-1=1;HEADLESS-2=1.5;HEADLESS-3=1.25"
[[ $(status_field engine) == overlay ]] && ok "engine chosen: overlay" || fail "engine is not overlay: $("$SF" status --json)"
"$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; finish; }
[[ $(status_field surface) == x11 ]] && ok "surface: x11" || fail "surface is not x11: $("$SF" status --json)"
SOURCE=$(source_name)
[[ $SOURCE == x11 ]] && ok "window source: x11" || fail "window source is $SOURCE, not x11: $(field 'd["windowSourceLog"]')"
swaym focus output HEADLESS-2 >/dev/null
xterm -T xleft -e sleep 600 &
wait_for 10 xdotool search --name '^xleft$' || fail "X test window did not appear"
sleep 0.5
eval "$(xdotool getwindowgeometry --shell "$(xdotool search --name '^xleft$' | head -1)")"
[[ "$X $Y" == "-980 400" ]] && ok "X window 'xleft' is on the left monitor at $X,$Y" || fail "X window 'xleft' at $X,$Y, expected -980,400"
sleep 16
stats > "$WORK/stats.json"
P=$(field 'd.get("problem", "")')
[[ -z $P ]] && ok "no problem reported (compositing manager found)" || fail "problem: $P"
screens "$EXPECTED" "three RandR monitors"
DPR=$(field 'sorted(float(s["dpr"]) for s in d["surfaces"])')
[[ $DPR == "[1.0, 1.25, 1.5]" ]] && ok "per-monitor scale factors reach the surfaces ($DPR)" || fail "surface pixel ratios $DPR, expected [1.0, 1.25, 1.5]"
PER_PX=$(field '" ".join("%.1f" % (g["volume"] / g["w"]) for y in (0, 800) for g in d["ground"] if g["y"] == y)')
read -r UPPER LOWER <<<"$PER_PX"
check "${LOWER:-0} > ${UPPER:-1} * 0.5" && ok "the monitor below gets its own snow (ground per px: upper $UPPER, lower $LOWER)" \
  || fail "the monitor below HEADLESS-1 is starved (ground per px: upper $UPPER, lower $LOWER)"
V=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="xleft")')
check "${V:-0} > 0" && ok "drift on the X window on the left monitor (volume $V)" || fail "no drift on the X window: $(stats)"
# The overlay windows themselves: one override-redirect window per monitor, at the monitor's X rectangle.
OVERLAYS=$(for w in $(xwininfo -root -tree | grep '"snowfall-overlay"' | awk '{print $1}'); do
  xwininfo -id "$w" | awk '/Absolute upper-left X/{x=$4} /Absolute upper-left Y/{y=$4} /Width/{w=$2} /Height/{h=$2} /IsViewable/{v=1} END{if (v) print x, y, w, h}'
done | python3 -c "import sys; print(sorted([int(v) for v in l.split()] for l in sys.stdin if l.strip()))")
[[ $OVERLAYS == "$(python3 -c "print(sorted($EXPECTED))")" ]] && ok "mapped overlay windows match the monitors: $OVERLAYS" \
  || fail "mapped overlay windows $OVERLAYS, expected $EXPECTED"
for spec in "HEADLESS-1 1280 800" "HEADLESS-2 1280 720" "HEADLESS-3 1024 640"; do
  read -r name pw ph <<<"$spec"
  if ! WAYLAND_DISPLAY=$WAYLAND_SOCKET_NAME grim -o "$name" "$WORK/$name.png" 2>/dev/null; then fail "grim could not capture $name"; continue; fi
  TOP=$(bright "$WORK/$name.png" 0 0 $([[ $name == HEADLESS-2 ]] && echo 290 || echo "$pw") $((ph / 2)))
  BOTTOM=$(bright "$WORK/$name.png" 0 $((ph - ph / 40)) "$pw" "$ph")
  check "${TOP:-0} > 40" && ok "$name: flakes drawn ($TOP bright px in the upper half)" || fail "$name: no flakes ($TOP)"
  check "${BOTTOM:-0} > $pw / 4" && ok "$name: ground snow along the bottom edge ($BOTTOM bright px)" || fail "$name: no ground snow at the bottom edge ($BOTTOM)"
done
"$SF" off 2>/dev/null
pkill -f 'xterm -T xleft' 2>/dev/null
finish
