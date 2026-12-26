#!/usr/bin/env bash
# Overlay engine on X11: Xvfb + xfwm4 (with its compositor). Runs inside the dev container on a private D-Bus
# (tests/overlay/run.sh starts it under dbus-run-session).
# Usage: tests/overlay/x11.sh <build-dir> <work-dir>
TEST_NAME="x11 (Xvfb + xfwm4)"
source "$(dirname "$0")/common.sh"
export DISPLAY=:${SNOWFALL_TEST_DISPLAY:-99} XDG_CURRENT_DESKTOP=XFCE GDK_BACKEND=x11
unset WAYLAND_DISPLAY

Xvfb "$DISPLAY" -screen 0 1280x800x24 +extension Composite -nolisten tcp >"$WORK/xvfb.log" 2>&1 &
XVFB=$!
trap 'kill $XVFB 2>/dev/null' EXIT
wait_for 10 xdpyinfo || { fail "Xvfb did not start"; finish; }

run() {
  xfwm4 --compositor=on --sm-client-disable >"$WORK/xfwm4.log" 2>&1 &
  wait_for 10 sh -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q window' || fail "xfwm4 did not start"
  python3 "$OVERLAY_HERE/clickwindow.py" target 520 360 "$WORK/clicks.log" >"$WORK/window.log" 2>&1 &
  wait_for 10 xdotool search --name '^target$' || fail "test window did not appear"
  WIN=$(xdotool search --name '^target$' | head -1)
  xdotool windowmove "$WIN" 640 240

  [[ $(status_field engine) == overlay ]] && ok "engine chosen: overlay" || fail "engine is not overlay: $("$SF" status --json)"
  "$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; return; }
  ok "snowfall on started the daemon"
  [[ $(status_field surface) == x11 ]] && ok "surface: x11" || fail "surface is not x11: $("$SF" status --json)"
  SOURCE=$(source_name)
  [[ $SOURCE == x11 ]] && ok "window source: x11" || fail "window source is $SOURCE, not x11: $(field 'd["windowSourceLog"]')"
  if xwininfo -root -tree | grep -q '"snowfall-overlay"'; then ok "overlay window has WM_CLASS snowfall-overlay"; else fail "no snowfall-overlay window"; fi
  OV=$(xwininfo -root -tree | grep '"snowfall-overlay"' | head -1 | awk '{print $1}')
  [[ -n $OV ]] && xprop -id "$OV" _SNOWFALL_OVERLAY | grep -q '= 1' && ok "_SNOWFALL_OVERLAY set" || fail "_SNOWFALL_OVERLAY missing"
  [[ -n $OV ]] && xwininfo -id "$OV" | grep -q 'Override Redirect State: yes' && ok "override-redirect" || fail "not override-redirect"

  sleep 20
  stats > "$WORK/stats-1.json"
  G=$(field 'd["groundVolume"]')
  check "${G:-0} > 0" && ok "ground snow grows (volume $G)" || fail "no ground snow: $(cat "$WORK/stats-1.json")"
  FPS=$(field 'd["fps"]')
  check "${FPS:-0} > 20" && ok "frames: ${FPS} fps" || fail "too few frames: ${FPS} fps"
  import -window root "$WORK/x11-snow.png" 2>/dev/null
  N=$(bright "$WORK/x11-snow.png" 0 0 620 700)
  check "${N:-0} > 40" && ok "flakes visible on screen ($N bright px left of the window)" || fail "no flakes in the screenshot ($N)"

  V=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")')
  check "${V:-0} > 0" && ok "drift on the window (volume $V)" || fail "no drift on the window: $(stats)"
  # A hand shake is irregular: offsets vary, so a source that samples the window at a steady rate cannot miss the
  # motion by seeing it at the same spot every time (a strict two-point alternation aliased with the 33 ms refresh).
  for d in 0 110 30 95 10 120 45 85 0 105 20 115 55 90 5 100 35 120 15 80 0 110 40 95; do xdotool windowmove "$WIN" $((640 + d)) 240; sleep 0.03; done
  sleep 1.5
  V2=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")')
  check "${V2:-0} < ${V:-0} * 0.5" && ok "shaking removed snow ($V -> $V2)" || fail "shake left too much snow ($V -> $V2)"

  # A click on the window goes through the snow overlay above it.
  eval "$(xdotool getwindowgeometry --shell "$WIN")"
  xdotool mousemove $((X + 200)) $((Y + 150)) click 1
  sleep 0.7
  grep -q click "$WORK/clicks.log" 2>/dev/null && ok "clicks pass through the overlay" || fail "the click did not reach the window"

  "$SF" shake && "$SF" clear && ok "shake / clear answered" || fail "shake/clear failed"
  effects_check "import -window root" 0 0 620 700
  "$SF" off 2>/dev/null; sleep 0.8
  "$SF" status >/dev/null; [[ $? == 1 ]] && ok "off: status says off" || fail "status after off"
  xwininfo -root -tree | grep -q '"snowfall-overlay"' && fail "overlay window still there after off" || ok "overlay gone after off"
  "$SF" on 2>/dev/null && "$SF" quit 2>/dev/null; sleep 1
  pgrep -f "$SF daemon" >/dev/null && fail "daemon still running after quit" || ok "quit stops the daemon"

  # Without a compositor an ARGB window would be opaque (a black screen): the overlay must stay unmapped.
  pkill -x xfwm4; sleep 1
  openbox >"$WORK/openbox.log" 2>&1 &
  sleep 2
  "$SF" on 2>/dev/null
  sleep 3
  local mapped=0 w
  pgrep -f "$SF daemon" >/dev/null || fail "daemon not running under openbox"
  for w in $(xwininfo -root -tree | grep '"snowfall-overlay"' | awk '{print $1}'); do
    xwininfo -id "$w" | grep -q 'IsViewable' && mapped=1
  done
  [[ $mapped == 0 ]] && ok "no compositor: the overlay stays hidden" || fail "overlay mapped without a compositor"
  field 'd.get("problem","")' | grep -qi compositor && ok "no compositor: stats explain why" || fail "no problem reported: $(stats)"
  "$SF" quit 2>/dev/null; sleep 0.5

  # Login race: snowfall starts before the window manager publishes its EWMH lists. It must stay on the x11
  # source and pick up the windows once the WM is there, not fall back to "none" for good.
  pkill -x openbox; sleep 1
  "$SF" on 2>/dev/null
  sleep 2
  SOURCE=$(source_name)
  [[ $SOURCE == x11 ]] && ok "late WM: window source x11 before the WM" || fail "late WM: window source is $SOURCE: $(field 'd["windowSourceLog"]')"
  xfwm4 --compositor=on --sm-client-disable >"$WORK/xfwm4-late.log" 2>&1 &
  wait_for 10 sh -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q window' || fail "xfwm4 (late) did not start"
  knows_windows() { [[ $(field 'd["knowsWindows"]') == True ]]; }
  wait_for 10 knows_windows && ok "late WM: windows known once the WM is up" || fail "late WM: still no windows: $(stats)"
  drift_on_target() { check "$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")' || echo 0) > 0"; }
  wait_for 25 drift_on_target && ok "late WM: snow settles on the window" || fail "late WM: no drift on the window: $(stats)"

  # The window manager replaced by another one while snowing (xfwm4 -> openbox -> xfwm4): same daemon, windows
  # still known, snow still settles on the window at its new place.
  wm_is() { xprop -id "$(xprop -root _NET_SUPPORTING_WM_CHECK | awk '{print $NF}')" _NET_WM_NAME 2>/dev/null | grep -qi "$1"; }
  local pid
  pid=$(pgrep -f "$SF daemon")
  replaced() { # replaced <name> <x> <wm command...>
    local name=$1 x=$2; shift 2
    "$@" --replace >"$WORK/replace-$name.log" 2>&1 &
    wait_for 10 wm_is "$name" || { fail "replace: $name did not take over"; return; }
    sleep 1
    xdotool windowmove "$WIN" "$x" 240
    "$SF" clear
    wait_for 10 knows_windows && ok "replaced by $name: windows still known" || fail "replaced by $name: windows unknown: $(stats)"
    wait_for 25 drift_on_target && ok "replaced by $name: snow settles on the moved window" || fail "replaced by $name: no drift: $(stats)"
  }
  replaced openbox 300 openbox
  replaced xfwm4 640 xfwm4 --compositor=on --sm-client-disable
  [[ $(pgrep -f "$SF daemon") == "$pid" ]] && ok "replace: the same daemon kept running" || fail "replace: the daemon was restarted or died"
  "$SF" quit 2>/dev/null; sleep 0.5
  pkill -x xfwm4
}
run
finish
