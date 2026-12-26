#!/usr/bin/env bash
# Overlay engine on native Wayland with wlr-layer-shell: headless Sway (pixman renderer, no GPU, no input devices).
# Runs inside the dev container on a private D-Bus (tests/overlay/run.sh).
# Usage: tests/overlay/sway.sh <build-dir> <work-dir>
TEST_NAME="sway (headless, layer shell)"
source "$(dirname "$0")/common.sh"
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK
export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=${WLR_RENDERER:-pixman} XDG_CURRENT_DESKTOP=sway
cat > "$WORK/sway.conf" <<CFG
xwayland disable
output HEADLESS-1 resolution 1280x800 position 0 0 bg #203040 solid_color
default_border normal
for_window [title="^target$"] floating enable, resize set 560 360, move position 600 220
CFG

sway -c "$WORK/sway.conf" >"$WORK/sway.log" 2>&1 &
SWAY=$!
trap 'kill $SWAY 2>/dev/null' EXIT
wait_for 15 sh -c 'ls "$XDG_RUNTIME_DIR"/wayland-* >/dev/null 2>&1 && ls "$XDG_RUNTIME_DIR"/sway-ipc.* >/dev/null 2>&1' \
  || { fail "sway did not start: $(tail -5 "$WORK/sway.log")"; finish; }
export WAYLAND_DISPLAY=$(basename "$(ls "$XDG_RUNTIME_DIR"/wayland-? | head -1)")
export SWAYSOCK=$(ls "$XDG_RUNTIME_DIR"/sway-ipc.* | head -1)
ok "headless sway is up ($WAYLAND_DISPLAY)"

grim "$WORK/before.png" 2>/dev/null
[[ $(status_field engine) == overlay ]] && ok "engine chosen: overlay" || fail "engine is not overlay: $("$SF" status --json)"
"$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; finish; }
ok "snowfall on started the daemon"
[[ $(status_field surface) == layershell ]] && ok "surface: layershell" || fail "surface is not layershell: $("$SF" status --json)"
SOURCE=$(source_name)
[[ $SOURCE == sway ]] && ok "window source: sway" || fail "window source is $SOURCE, not sway: $(field 'd["windowSourceLog"]')"
foot --title target >/dev/null 2>&1 &
sleep 12
stats > "$WORK/stats-1.json"
G1=$(field 'd["groundVolume"]')
sleep 6
G2=$(field 'd["groundVolume"]')
check "${G1:-0} > 0 and ${G2:-0} > ${G1:-0}" && ok "ground snow grows ($G1 -> $G2)" || fail "no growing ground snow ($G1 -> $G2): $(stats)"
FPS=$(field 'd["fps"]')
check "${FPS:-0} > 10" && ok "frames: ${FPS} fps" || fail "too few frames: ${FPS} fps"
grim "$WORK/sway-snow.png" 2>/dev/null || fail "grim could not take a screenshot"
# Left of the floating window: only the background and the snow.
N=$(bright "$WORK/sway-snow.png" 0 0 580 760)
B=$(bright "$WORK/before.png" 0 0 580 760)
check "${N:-0} > ${B:-0} + 40" && ok "the layer-shell surface shows flakes ($B -> $N bright px)" || fail "no flakes in the screenshot ($B -> $N)"
V=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")')
check "${V:-0} > 0" && ok "drift on the floating window (volume $V)" || fail "no drift on the window: $(stats)"
# A hand shake is irregular: offsets vary, so a source that samples the window at a steady rate cannot miss the
# motion by seeing it at the same spot every time (a strict two-point alternation aliased with the 33 ms refresh).
for d in 0 110 30 95 10 120 45 85 0 105 20 115 55 90 5 100 35 120 15 80 0 110 40 95; do swaymsg "[title=\"^target\$\"] move position $((600 + d)) 220" >/dev/null; sleep 0.03; done
sleep 1.5
V2=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")')
check "${V2:-0} < ${V:-0} * 0.5" && ok "shaking removed snow ($V -> $V2)" || fail "shake left too much snow ($V -> $V2)"
# A second monitor at 200 % appears while snowing: a new surface on it, drawn at its own scale.
swaymsg create_output >/dev/null 2>&1
swaymsg output HEADLESS-2 resolution 1280x800 position 1280 0 scale 2 >/dev/null 2>&1
sleep 8
SCREENS=$(field 'len(d["ground"])')
[[ $SCREENS == 2 ]] && ok "second output picked up (screens: $SCREENS)" || fail "screens after hot-plug: $SCREENS"
G2B=$(field 'd["ground"][1]["groundY"] if len(d["ground"]) > 1 else -1')
check "${G2B:-0} == 400" && ok "the 200 % output is 640x400 logical (ground at y=$G2B)" || fail "ground of the scaled output at $G2B"
if grim -o HEADLESS-2 "$WORK/sway-hidpi.png" 2>/dev/null; then
  SIZE=$(python3 -c "from PIL import Image; print('%dx%d' % Image.open('$WORK/sway-hidpi.png').size)")
  N2=$(bright "$WORK/sway-hidpi.png" 0 0 1280 740)
  check "${N2:-0} > 40" && ok "flakes on the 200 % output ($SIZE px, $N2 bright px)" || fail "no flakes on the scaled output ($N2)"
else
  fail "grim could not capture HEADLESS-2"
fi
effects_check "grim -o HEADLESS-1" 0 0 580 760
"$SF" off 2>/dev/null; sleep 0.8
"$SF" status >/dev/null; [[ $? == 1 ]] && ok "off: status says off" || fail "status after off"

# The IPC socket appears after the daemon started, and drops every connection later (a window manager restarting
# in place on the same socket, like `i3-msg restart`): a proxy in front of sway's socket plays both parts.
PROXY="$RUNTIME/ipc-proxy.sock"
REAL_SWAYSOCK=$SWAYSOCK
start_proxy() { python3 "$OVERLAY_HERE/ipcproxy.py" "$PROXY" "$REAL_SWAYSOCK" >>"$WORK/proxy.log" 2>&1 & PROXY_PID=$!; wait_for 5 test -S "$PROXY"; }
export SWAYSOCK=$PROXY
"$SF" on 2>>"$WORK/on.log" || fail "snowfall on (late IPC): $(cat "$WORK/on.log")"
SOURCE=$(source_name)
[[ $SOURCE == none ]] && ok "late IPC: screens only (none) while the socket is missing" || fail "late IPC: window source $SOURCE before the socket exists"
start_proxy
on_sway() { [[ $(status_field windowSource) == sway && $(field 'd["knowsWindows"]') == True ]]; }
wait_for 20 on_sway && ok "late IPC: switched to the sway source once the socket is there" || fail "late IPC: still $(status_field windowSource): $(field 'd["windowSourceLog"]')"
kill "$PROXY_PID"; wait "$PROXY_PID" 2>/dev/null
sleep 1
start_proxy
foot --title after >/dev/null 2>&1 &
wait_for 10 sh -c 'swaymsg -t get_tree | grep -q "\"after\""'
swaymsg '[title="^after$"] floating enable, resize set 400 300, move position 80 250' >/dev/null
drift_on_after() { check "$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="after")' || echo 0) > 0"; }
wait_for 25 drift_on_after && ok "IPC dropped and back: a window opened afterwards collects snow" || fail "IPC dropped: no drift on the new window: $(stats)"
[[ $(status_field windowSource) == sway ]] && ok "IPC dropped and back: still the sway source" || fail "IPC dropped: window source $(status_field windowSource)"
"$SF" quit 2>/dev/null; sleep 0.5
kill "$PROXY_PID" 2>/dev/null
export SWAYSOCK=$REAL_SWAYSOCK

# The compositor goes away under a running daemon: the daemon ends instead of hanging on (its session is gone).
"$SF" on 2>/dev/null
swaymsg exit >/dev/null 2>&1; wait $SWAY 2>/dev/null
daemon_gone() { ! pgrep -f "$SF daemon" >/dev/null; }
wait_for 10 daemon_gone && ok "compositor exited: the daemon ended too" || { fail "daemon still running without its compositor"; pkill -f "$SF daemon"; }

# Started at login before the compositor (autostart): the daemon waits for the display, then draws.
WAYLAND_NAME=$WAYLAND_DISPLAY
LATE_SOCK="$RUNTIME/sway-late.sock"
SWAYSOCK=$LATE_SOCK "$SF" daemon --background >"$WORK/daemon-early.log" 2>&1 &
EARLY=$!
sleep 2
kill -0 $EARLY 2>/dev/null && ok "before the compositor: the daemon waits for the display" || fail "daemon gave up at once: $(cat "$WORK/daemon-early.log")"
sway -c "$WORK/sway.conf" >"$WORK/sway-2.log" 2>&1 &
SWAY=$!
wait_for 15 sh -c 'ls "$XDG_RUNTIME_DIR"/sway-ipc.* >/dev/null 2>&1' || fail "sway (second start) did not come up"
ln -sf "$(ls "$XDG_RUNTIME_DIR"/sway-ipc.* | head -1)" "$LATE_SOCK"
[[ -S "$XDG_RUNTIME_DIR/$WAYLAND_NAME" ]] || note "sway took another display name: $(ls "$XDG_RUNTIME_DIR" | grep wayland)"
up_on_sway() { [[ $(status_field surface) == layershell && $(status_field windowSource) == sway ]]; }
wait_for 20 up_on_sway && ok "compositor started after the daemon: layer shell and sway source" || fail "late compositor: $("$SF" status --json 2>&1) $(cat "$WORK/daemon-early.log")"
"$SF" quit 2>/dev/null; sleep 0.5
swaymsg -s "$LATE_SOCK" exit >/dev/null 2>&1; wait $SWAY 2>/dev/null

# No compositor at all: a clear message and an error exit code, not a Qt abort with a core dump.
START=$(date +%s)
SNOWFALL_DISPLAY_WAIT=2 "$SF" daemon --background >"$WORK/daemon-none.log" 2>&1
RC=$?
[[ $RC == 2 ]] && ok "no compositor: the daemon exits with code 2 after waiting" || fail "no compositor: exit code $RC: $(cat "$WORK/daemon-none.log")"
grep -q "Cannot connect to the display" "$WORK/daemon-none.log" && ok "no compositor: the reason is printed" || fail "no compositor: no reason: $(cat "$WORK/daemon-none.log")"
check "$(date +%s) - $START < 10" || fail "no compositor: waited too long"
finish
