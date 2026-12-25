# A private, headless KWin (kwin_wayland --virtual) on its own D-Bus: the KWin script is loaded through that bus,
# two foot windows; asserts geometry, stacking, focus, minimizing and that the script is unloaded again.
. tests/sources/lib.sh
if [ -z "${SNOWFALL_IN_DBUS:-}" ]; then
    SNOWFALL_IN_DBUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
export XDG_RUNTIME_DIR=$(mktemp -d) XDG_CONFIG_HOME=$(mktemp -d) QT_QPA_PLATFORM=offscreen
chmod 700 "$XDG_RUNTIME_DIR"
# kwin_wayland carries file capabilities (cap_sys_nice), which a container refuses to exec: a plain copy has none.
cp "$(command -v kwin_wayland)" "$XDG_RUNTIME_DIR/kwin_wayland"
KWIN_COMPOSE=Q "$XDG_RUNTIME_DIR/kwin_wayland" --virtual --no-lockscreen --no-global-shortcuts --width 1280 --height 800 \
    --socket wayland-snow >"$XDG_RUNTIME_DIR/kwin.log" 2>&1 &
kwin=$!
wait_for 20 sh -c 'qdbus6 org.kde.KWin /Scripting >/dev/null 2>&1 || dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.freedesktop.DBus.Peer.Ping' \
    || { fail "kwin_wayland did not start"; tail -20 "$XDG_RUNTIME_DIR/kwin.log"; finish; }
kwin_version=$("$XDG_RUNTIME_DIR/kwin_wayland" --version 2>/dev/null)
ok "started $kwin_version"
WAYLAND_DISPLAY=wayland-snow foot --app-id one --title one sleep 600 >/dev/null 2>&1 &
sleep 1
WAYLAND_DISPLAY=wayland-snow foot --app-id two --title two sleep 600 >/dev/null 2>&1 &
sleep 1.5
out=$XDG_RUNTIME_DIR/out.json
# Minimize "one" from the KWin side with a one-off script (the windows have no keyboard here).
cat > "$XDG_RUNTIME_DIR/minimize.js" <<'JS'
var list = workspace.windowList();
for (var i = 0; i < list.length; ++i) { if (list[i].caption === "one") { list[i].minimized = true; } }
JS
minimize="dbus-send --session --print-reply --dest=org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript string:$XDG_RUNTIME_DIR/minimize.js string:test-minimize >/dev/null && dbus-send --session --print-reply --dest=org.kde.KWin /Scripting org.kde.kwin.Scripting.start >/dev/null"
SNOWFALL_WINDOW_SOURCE=kwin XDG_CURRENT_DESKTOP=KDE "$DUMP" --wait 500 --then "$minimize" --wait-after 700 \
    > "$out" 2>"$XDG_RUNTIME_DIR/dump.log"
cat "$XDG_RUNTIME_DIR/dump.log"
check "kwin source chosen and valid" "d['source'] == 'kwin' and d['valid'] and d['knowsWindows']" "$out"
check "one virtual screen 1280x800, work area = screen (no panel)" \
    "len(d['screens']) == 1 and [d['screens'][0][k] for k in 'wh'] == [1280, 800] and [d['screens'][0]['available'][k] for k in 'wh'] == [1280, 800]" "$out"
check "both foot windows reported as normal windows" "win(d,'one') and win(d,'two') and win(d,'one')['normal'] and win(d,'two')['normal']" "$out"
check "the later window is on top and active" "order(d,'one','two') and win(d,'two')['active'] and not win(d,'one')['active']" "$out"
check "frames have a size and lie on the screen" \
    "all(w['w'] > 100 and w['h'] > 100 and 0 <= w['x'] < 1280 and 0 <= w['y'] < 800 for w in d['windows'] if w['caption'] in ('one','two'))" "$out"
check "on the current desktop, not minimized, not fullscreen" \
    "all(w['onCurrentDesktop'] and not w['minimized'] and not w['fullscreen'] for w in d['windows'] if w['caption'] in ('one','two'))" "$out"
check "minimizing (pushed by the script on change) is reported" "win(e,'one')['minimized'] and not win(e,'two')['minimized']" "$out"
XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland WAYLAND_DISPLAY=wayland-snow "$DUMP" --wait 100 > "$XDG_RUNTIME_DIR/auto.json" 2>/dev/null
check "detected without SNOWFALL_WINDOW_SOURCE (XDG_CURRENT_DESKTOP=KDE)" "d['source'] == 'kwin'" "$XDG_RUNTIME_DIR/auto.json"
loaded=$(dbus-send --session --print-reply --dest=org.kde.KWin /Scripting org.kde.kwin.Scripting.isScriptLoaded string:snowfall-windows | awk '/boolean/{print $2}')
[ "$loaded" = false ] && ok "script unloaded when the source is destroyed" || fail "script still loaded after exit ($loaded)"
grep -i "snowfall\|kwin-windows\|ReferenceError\|TypeError" "$XDG_RUNTIME_DIR/kwin.log" | head -5

# Restarts (`kwin_x11 --replace`, a crash, kwin_wayland restarted by its wrapper): the new KWin has no Snowfall script.
# dump-windows runs offscreen, so it outlives the compositor like a daemon on a reconnecting Wayland or on X11 would.
echo $kwin > "$XDG_RUNTIME_DIR/kwin.pid"
cat > "$XDG_RUNTIME_DIR/start-kwin.sh" <<SH
KWIN_COMPOSE=Q "$XDG_RUNTIME_DIR/kwin_wayland" --virtual --no-lockscreen --no-global-shortcuts --width 1280 --height 800 \\
    --socket wayland-snow >>"$XDG_RUNTIME_DIR/kwin.log" 2>&1 &
echo \$! > "$XDG_RUNTIME_DIR/kwin.pid"
for i in \$(seq 200); do dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.freedesktop.DBus.Peer.Ping >/dev/null 2>&1 && break; sleep 0.1; done
WAYLAND_DISPLAY=wayland-snow foot --app-id "\$1" --title "\$1" sleep 600 >/dev/null 2>&1 &
sleep 1
SH
cat > "$XDG_RUNTIME_DIR/stop-kwin.sh" <<SH
pid=\$(cat "$XDG_RUNTIME_DIR/kwin.pid"); kill \$pid
while kill -0 \$pid 2>/dev/null; do sleep 0.1; done
SH
SNOWFALL_WINDOW_SOURCE=kwin XDG_CURRENT_DESKTOP=KDE "$DUMP" --wait 300 \
    --then "sh $XDG_RUNTIME_DIR/stop-kwin.sh; sh $XDG_RUNTIME_DIR/start-kwin.sh three" --wait-after 5000 \
    > "$XDG_RUNTIME_DIR/restart.json" 2>"$XDG_RUNTIME_DIR/restart.log"
check "before the restart: the first KWin's windows" "d['valid'] and win(d,'one')" "$XDG_RUNTIME_DIR/restart.json"
check "KWin restarted: the script is loaded into the new one, its windows are reported" \
    "e['source'] == 'kwin' and e['valid'] and win(e,'three') and not win(e,'one')" "$XDG_RUNTIME_DIR/restart.json"
# Login race: snowfall is up before KWin's D-Bus service (Plasma Wayland: no other source than "none" meanwhile).
sh "$XDG_RUNTIME_DIR/stop-kwin.sh"
XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland WAYLAND_DISPLAY=wayland-snow "$DUMP" --wait 300 \
    --then "sh $XDG_RUNTIME_DIR/start-kwin.sh four" --wait-after 8000 > "$XDG_RUNTIME_DIR/late.json" 2>"$XDG_RUNTIME_DIR/late.log"
cat "$XDG_RUNTIME_DIR/late.log"
check "KWin not on the bus yet: none meanwhile" "d['source'] == 'none'" "$XDG_RUNTIME_DIR/late.json"
check "KWin comes up later: switches to the kwin source with its windows" \
    "e['source'] == 'kwin' and e['valid'] and win(e,'four')" "$XDG_RUNTIME_DIR/late.json"
sh "$XDG_RUNTIME_DIR/stop-kwin.sh"
kill $kwin 2>/dev/null
wait $kwin 2>/dev/null
# Three virtual outputs with mixed scales and offsets. kwin_wayland --virtual makes equal outputs side by side and
# writes kwinoutputconfig.json; the next start applies the scales and positions edited into it.
multi_kwin() {
    KWIN_COMPOSE=Q "$XDG_RUNTIME_DIR/kwin_wayland" --virtual --no-lockscreen --no-global-shortcuts --width 1280 --height 800 \
        --output-count 3 --socket wayland-multi >"$XDG_RUNTIME_DIR/kwin-multi.log" 2>&1 &
    kwin=$!
    wait_for 20 test -S "$XDG_RUNTIME_DIR/wayland-multi" && wait_for 20 dbus-send --session --print-reply --dest=org.kde.KWin /KWin org.freedesktop.DBus.Peer.Ping
}
multi_kwin && sleep 1
kill $kwin 2>/dev/null; wait $kwin 2>/dev/null
python3 - "$XDG_CONFIG_HOME/kwinoutputconfig.json" <<'PY'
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
json.dump(config, open(path, "w"))
PY
multi_kwin || fail "kwin_wayland with three outputs did not start"
SNOWFALL_WINDOW_SOURCE=kwin XDG_CURRENT_DESKTOP=KDE "$DUMP" --wait 300 > "$XDG_RUNTIME_DIR/multi.json" 2>/dev/null
check "three outputs: 100 % 1280x800, 150 % at (-853, 200) = 853x533 (rounded), 125 % below at (128, 800) = 1024x640" \
    "sorted([s[k] for k in 'xywh'] for s in d['screens']) == [[-853, 200, 853, 533], [0, 0, 1280, 800], [128, 800, 1024, 640]]" "$XDG_RUNTIME_DIR/multi.json"
check "the 150 % output's work area keeps KWin's fractional logical size (853.33 x 533.33)" \
    "any(abs(s['available']['w'] - 1280 / 1.5) < 0.01 and abs(s['available']['h'] - 800 / 1.5) < 0.01 for s in d['screens'])" "$XDG_RUNTIME_DIR/multi.json"
kill $kwin 2>/dev/null
finish
