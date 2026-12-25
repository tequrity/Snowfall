#!/usr/bin/env bash
# KWin without the Snowfall effect (kwin_wayland --virtual): the overlay engine is chosen by itself and draws with a
# layer-shell surface. Then with the effect from the build tree: the effect is chosen and the daemon steps aside.
# Runs inside the dev container on a private D-Bus (tests/overlay/run.sh).
# Usage: tests/overlay/kwin.sh <build-dir> <work-dir>
TEST_NAME="kwin --virtual without the effect"
source "$(dirname "$0")/common.sh"
unset DISPLAY WAYLAND_DISPLAY
export XDG_CURRENT_DESKTOP=KDE KDE_FULL_SESSION=true KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
printf '[Compositing]\nBackend=OpenGL\n' > "$XDG_CONFIG_HOME/kwinrc"
export QT_LOGGING_RULES="kwin_scripting.debug=true;js.debug=true;qml.debug=true"
SOCKET=snowfall-kwin-$$
# The packaged kwin_wayland carries file capabilities (cap_sys_nice) that an unprivileged container may not grant:
# a plain copy runs without them (only real-time scheduling is lost).
KWIN_BIN="$RUNTIME/kwin_wayland"
cp "$(command -v kwin_wayland)" "$KWIN_BIN"

start_kwin() { # start_kwin <log>
  "$KWIN_BIN" --virtual --socket "$SOCKET" --width 1280 --height 800 --no-lockscreen --no-global-shortcuts >"$1" 2>&1 &
  KWIN=$!
  wait_for 20 test -S "$XDG_RUNTIME_DIR/$SOCKET" || return 1
  export WAYLAND_DISPLAY=$SOCKET
  wait_for 20 qdbus6 org.kde.KWin /KWin
}
stop_kwin() { kill "$KWIN" 2>/dev/null; wait "$KWIN" 2>/dev/null; unset WAYLAND_DISPLAY; }
trap 'kill $KWIN 2>/dev/null' EXIT

start_kwin "$WORK/kwin.log" || { fail "kwin_wayland did not start: $(tail -5 "$WORK/kwin.log")"; finish; }
ok "kwin_wayland --virtual is up"
[[ $(status_field engine) == overlay ]] && ok "no effect installed: engine overlay chosen by itself" || fail "engine: $("$SF" status --json)"
python3 "$OVERLAY_HERE/../nested/screenshot.py" "$WORK/before.png" >/dev/null 2>&1
SNOWFALL_ENGINE=overlay "$SF" on 2>"$WORK/on.log" || { fail "snowfall on: $(cat "$WORK/on.log")"; finish; }
ok "snowfall on started the daemon"
[[ $(status_field surface) == layershell ]] && ok "surface: layershell" || fail "surface: $("$SF" status --json)"
SOURCE=$(source_name)
[[ $SOURCE == kwin ]] && ok "window source: kwin" || fail "window source is $SOURCE, not kwin: $(field 'd["windowSourceLog"]')"
python3 "$OVERLAY_HERE/../nested/testwindow.py" target 560 360 >"$WORK/window.log" 2>&1 &
sleep 14
stats > "$WORK/stats.json"
G=$(field 'd["groundVolume"]')
check "${G:-0} > 0" && ok "ground snow grows (volume $G)" || fail "no ground snow: $(stats)"
V=$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="target")')
check "${V:-0} > 0" && ok "drift on the window (volume $V)" || fail "no drift on the window: $(stats)"
# The surface as KWin sees it: a window of our app covering the whole output.
id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$OVERLAY_HERE/kwin-windows.js" "sfwin$RANDOM")
qdbus6 org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script.run >/dev/null 2>&1
sleep 1
grep SFWIN "$WORK/kwin.log" > "$WORK/kwin-windows.txt"
grep -q 'x=0 y=0 w=1280 h=800 .*input=false' "$WORK/kwin-windows.txt" \
  && ok "KWin shows the overlay layer surface over the whole output, without input" || fail "no overlay surface in KWin: $(cat "$WORK/kwin-windows.txt")"
COMPOSITING=$(qdbus6 org.kde.KWin /Compositor org.kde.kwin.Compositing.compositingType 2>/dev/null)
if [[ $COMPOSITING == gl* ]] && python3 "$OVERLAY_HERE/../nested/screenshot.py" "$WORK/kwin-snow.png" >/dev/null 2>&1; then
  N=$(bright "$WORK/kwin-snow.png" 0 0 1280 760)
  B=$(bright "$WORK/before.png" 0 0 1280 760)
  check "${N:-0} > ${B:-0} + 40" && ok "the layer-shell surface draws flakes ($B -> $N bright px)" || fail "no flakes in the screenshot ($B -> $N)"
else
  note "KWin composites with '${COMPOSITING:-?}' here (no GPU in the container): no screenshot, the drawing itself is checked by sway.sh"
fi
# Our KWin script unloaded behind the daemon's back (it dies the same way inside a restarting KWin): loaded again.
qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript snowfall-windows >/dev/null 2>&1
script_loaded() { [[ $(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.isScriptLoaded snowfall-windows 2>/dev/null) == true ]]; }
wait_for 10 script_loaded && ok "script unloaded behind our back: loaded again" || fail "the KWin script stays unloaded"
"$SF" clear
drift_on() { check "$(field 'sum(w["volume"] for w in d["windows"] if w["caption"]=="'"$1"'")' || echo 0) > 0"; }
wait_for 25 drift_on target && ok "script reloaded: snow settles on the window again" || fail "no drift after the reload: $(stats)"
"$SF" quit 2>/dev/null; sleep 1
stop_kwin

# Plasma with the effect: the KWin effect stays the engine, and the daemon refuses to draw a second snow.
export QT_PLUGIN_PATH="$BUILD/plugins:${QT_PLUGIN_PATH:-/usr/lib/x86_64-linux-gnu/qt6/plugins}"
printf '[Plugins]\nsnowfallEnabled=true\n[Compositing]\nBackend=OpenGL\n' > "$XDG_CONFIG_HOME/kwinrc"
start_kwin "$WORK/kwin-effect.log" || { fail "kwin_wayland (with the effect) did not start"; finish; }
for _ in $(seq 50); do [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall 2>/dev/null) == true ]] && break; sleep 0.2; done
if [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectSupported snowfall 2>/dev/null) == true ]]; then
  [[ $(status_field engine) == kwin-effect ]] && ok "effect installed: engine kwin-effect" || fail "engine with the effect: $("$SF" status --json)"
  "$SF" daemon --background >"$WORK/daemon.log" 2>&1
  grep -q "KWin effect" "$WORK/daemon.log" && ok "the daemon steps aside when the effect draws" || fail "daemon did not step aside: $(cat "$WORK/daemon.log")"
else
  note "KWin cannot load the effect here (no OpenGL compositing in --virtual?): $(grep -i snowfall "$WORK/kwin-effect.log" | tail -2)"
  [[ $(status_field engine) == overlay ]] && ok "effect not loadable: engine overlay" || fail "engine with an unloadable effect: $("$SF" status --json)"
fi
stop_kwin

# Plasma's own restart path: kwin_wayland_wrapper keeps the Wayland socket and starts a new KWin when it dies, and
# Qt clients reconnect (Plasma sets QT_WAYLAND_RECONNECT=1). The daemon survives; its window source must load the
# script into the new KWin and the overlay must come back on its outputs.
unset QT_PLUGIN_PATH
printf '[Compositing]\nBackend=OpenGL\n' > "$XDG_CONFIG_HOME/kwinrc"
mkdir -p "$RUNTIME/bin" && cp "$KWIN_BIN" "$RUNTIME/bin/kwin_wayland" # the wrapper runs kwin_wayland from PATH
PATH="$RUNTIME/bin:$PATH" kwin_wayland_wrapper --virtual --width 1280 --height 800 --no-lockscreen --no-global-shortcuts \
  >"$WORK/kwin-wrapper.log" 2>&1 &
WRAPPER=$!
trap 'kill $WRAPPER 2>/dev/null' EXIT
wait_for 20 test -S "$XDG_RUNTIME_DIR/wayland-0" && wait_for 20 qdbus6 org.kde.KWin /KWin || { fail "kwin_wayland_wrapper did not start"; finish; }
export WAYLAND_DISPLAY=wayland-0 QT_WAYLAND_RECONNECT=1
SNOWFALL_ENGINE=overlay "$SF" on 2>>"$WORK/on.log" || { fail "snowfall on (wrapper): $(cat "$WORK/on.log")"; finish; }
[[ $(source_name) == kwin ]] && ok "wrapper: window source kwin" || fail "wrapper: window source $(status_field windowSource)"
PID=$(pgrep -f "$SF daemon")
pkill -9 -x kwin_wayland
kwin_back() { qdbus6 org.kde.KWin /KWin >/dev/null 2>&1 && pgrep -x kwin_wayland >/dev/null; }
sleep 1
wait_for 20 kwin_back && ok "wrapper: KWin restarted after a crash" || { fail "wrapper did not restart KWin: $(tail -5 "$WORK/kwin-wrapper.log")"; finish; }
sleep 2
[[ $(pgrep -f "$SF daemon") == "$PID" ]] && ok "KWin restarted: the daemon reconnected and kept running" || fail "the daemon did not survive the KWin restart: $(tail -5 "$WORK/kwin-wrapper.log")"
python3 "$OVERLAY_HERE/../nested/testwindow.py" after 560 360 >"$WORK/window-after.log" 2>&1 &
wait_for 30 drift_on after && ok "KWin restarted: a new window collects snow (script loaded into the new KWin)" || fail "KWin restarted: no drift on the new window: $(stats)"
[[ $(field 'd["knowsWindows"]') == True ]] && ok "KWin restarted: windows known" || fail "KWin restarted: windows unknown: $(stats)"
id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$OVERLAY_HERE/kwin-windows.js" "sfwin$RANDOM")
qdbus6 org.kde.KWin "/Scripting/Script$id" org.kde.kwin.Script.run >/dev/null 2>&1
sleep 1
grep SFWIN "$WORK/kwin-wrapper.log" | grep -q 'x=0 y=0 w=1280 h=800 .*input=false' \
  && ok "KWin restarted: the overlay surface is back on the output" || fail "no overlay surface in the new KWin: $(grep SFWIN "$WORK/kwin-wrapper.log")"
"$SF" quit 2>/dev/null; sleep 0.5
kill $WRAPPER 2>/dev/null; wait $WRAPPER 2>/dev/null
finish
