# Headless GNOME Shell (Mutter, Wayland) on a private D-Bus with the Snowfall extension installed for the container
# user and enabled through gsettings before the start; two foot windows; GetWindows() must return them.
. tests/sources/lib.sh
if [ -z "${SNOWFALL_IN_DBUS:-}" ]; then
    # Set before the bus starts: D-Bus activated services (dconf) must see the same config directory.
    export XDG_RUNTIME_DIR=$(mktemp -d) XDG_DATA_HOME=$(mktemp -d) XDG_CONFIG_HOME=$(mktemp -d)
    chmod 700 "$XDG_RUNTIME_DIR"
    SNOWFALL_IN_DBUS=1 exec dbus-run-session -- sh "$0" "$@"
fi
uuid=snowfall@tequrity.github.io
mkdir -p "$XDG_DATA_HOME/gnome-shell/extensions"
cp -r "gnome-extension/$uuid" "$XDG_DATA_HOME/gnome-shell/extensions/"
gsettings set org.gnome.shell disable-user-extensions false
gsettings set org.gnome.shell enabled-extensions "['$uuid']"
gsettings set org.gnome.shell welcome-dialog-last-shown-version '999'
# GNOME Shell talks to logind on the system bus (the image has /run/systemd/seats): give it an empty private one.
dbus-daemon --session --address="unix:path=$XDG_RUNTIME_DIR/system_bus" --fork --print-pid > "$XDG_RUNTIME_DIR/system_bus.pid"
export DBUS_SYSTEM_BUS_ADDRESS="unix:path=$XDG_RUNTIME_DIR/system_bus"
gnome_version=$(gnome-shell --version)
gnome-shell --headless --no-x11 --virtual-monitor 1280x800 --wayland-display wayland-snow >"$XDG_RUNTIME_DIR/shell.log" 2>&1 &
shell=$!
if ! wait_for 40 dbus-send --session --print-reply --dest=org.tequrity.snowfall.Gnome /org/tequrity/snowfall/Gnome \
        org.tequrity.snowfall.Gnome.GetWindows; then
    fail "$gnome_version: the extension did not appear on the bus"
    grep -v "^\s*$" "$XDG_RUNTIME_DIR/shell.log" | head -60
    kill $shell 2>/dev/null; finish
fi
ok "$gnome_version headless, extension exported"
# Each window is opened only once the shell lists the previous one: fixed pauses let a slow first window map after
# the second one on a busy machine, which swapped the stacking order the checks below expect.
listed() { dbus-send --session --print-reply --dest=org.tequrity.snowfall.Gnome /org/tequrity/snowfall/Gnome \
        org.tequrity.snowfall.Gnome.GetWindows 2>/dev/null | grep -q "\"caption\": *\"$1\""; }
WAYLAND_DISPLAY=wayland-snow foot --app-id one --title one sleep 600 >/dev/null 2>&1 &
wait_for 20 listed one || fail "window one did not appear"
WAYLAND_DISPLAY=wayland-snow foot --app-id two --title two sleep 600 >/dev/null 2>&1 &
wait_for 20 listed two || fail "window two did not appear"
sleep 1 # let the shell settle the focus on the new window
out=$XDG_RUNTIME_DIR/out.json
# A third window after the first picture: it must arrive through the WindowsChanged signal.
third="WAYLAND_DISPLAY=wayland-snow foot --app-id three --title three sleep 600 >/dev/null 2>&1 &"
SNOWFALL_WINDOW_SOURCE=gnome XDG_CURRENT_DESKTOP=GNOME "$DUMP" --wait 500 --then "$third" --wait-after 2000 \
    > "$out" 2>"$XDG_RUNTIME_DIR/dump.log"
cat "$XDG_RUNTIME_DIR/dump.log"
check "gnome source chosen and valid" "d['source'] == 'gnome' and d['valid'] and d['knowsWindows']" "$out"
check "one virtual monitor 1280x800, work area below the 32 px top bar" \
    "len(d['screens']) == 1 and [d['screens'][0][k] for k in 'wh'] == [1280, 800] and [d['screens'][0]['available'][k] for k in 'xywh'] == [0, 32, 1280, 768]" "$out"
check "both foot windows reported as normal" "win(d,'one') and win(d,'two') and win(d,'one')['normal'] and win(d,'two')['normal']" "$out"
check "stacking bottom to top: one, two; exactly one has focus (Mutter does not hand focus to an unasked new window)" \
    "order(d,'one','two') and sum(w['active'] for w in d['windows']) == 1" "$out"
check "frames have a size" "all(w['w'] > 100 and w['h'] > 100 for w in d['windows'] if w['caption'] in ('one','two'))" "$out"
check "a new window arrives through the WindowsChanged signal, on top" "win(e,'three') and order(e,'one','two','three')" "$out"
XDG_CURRENT_DESKTOP=ubuntu:GNOME XDG_SESSION_TYPE=wayland "$DUMP" --wait 100 > "$XDG_RUNTIME_DIR/auto.json" 2>/dev/null
check "detected without SNOWFALL_WINDOW_SOURCE (XDG_CURRENT_DESKTOP=ubuntu:GNOME)" "d['source'] == 'gnome'" "$XDG_RUNTIME_DIR/auto.json"
# The extension switched off and on, and GNOME Shell restarting, while the source runs; and the extension coming up
# after the source started (login race). dump-windows runs offscreen, so it outlives the shell.
cat > "$XDG_RUNTIME_DIR/ext.sh" <<SH
if [ "\$1" = on ]; then
    gnome-extensions enable "$uuid" 2>/dev/null || gsettings set org.gnome.shell enabled-extensions "['$uuid']"
    for i in \$(seq 100); do dbus-send --session --print-reply --dest=org.tequrity.snowfall.Gnome /org/tequrity/snowfall/Gnome org.tequrity.snowfall.Gnome.GetWindows >/dev/null 2>&1 && break; sleep 0.1; done
else
    gnome-extensions disable "$uuid" 2>/dev/null || gsettings set org.gnome.shell enabled-extensions "[]"
    sleep 1
fi
SH
SNOWFALL_WINDOW_SOURCE=gnome "$DUMP" --wait 300 --then "sh $XDG_RUNTIME_DIR/ext.sh off" --wait-after 1000 \
    > "$XDG_RUNTIME_DIR/off.json" 2>/dev/null
check "extension switched off while running: the picture is dropped (no drifts on stale frames)" \
    "d['valid'] and win(d,'one') and not e['valid']" "$XDG_RUNTIME_DIR/off.json"
XDG_CURRENT_DESKTOP=GNOME XDG_SESSION_TYPE=wayland "$DUMP" --wait 300 --then "sh $XDG_RUNTIME_DIR/ext.sh on" --wait-after 4000 \
    > "$XDG_RUNTIME_DIR/late.json" 2>"$XDG_RUNTIME_DIR/late.log"
check "extension switched on after the start: none first, then the gnome source with the windows" \
    "d['source'] == 'none' and e['source'] == 'gnome' and e['valid'] and win(e,'one')" "$XDG_RUNTIME_DIR/late.json"
cat > "$XDG_RUNTIME_DIR/restart.sh" <<SH
kill $shell; while kill -0 $shell 2>/dev/null; do sleep 0.1; done
gnome-shell --headless --no-x11 --virtual-monitor 1280x800 --wayland-display wayland-snow >"$XDG_RUNTIME_DIR/shell2.log" 2>&1 &
echo \$! > "$XDG_RUNTIME_DIR/shell.pid"
for i in \$(seq 400); do dbus-send --session --print-reply --dest=org.tequrity.snowfall.Gnome /org/tequrity/snowfall/Gnome org.tequrity.snowfall.Gnome.GetWindows >/dev/null 2>&1 && break; sleep 0.1; done
WAYLAND_DISPLAY=wayland-snow foot --app-id five --title five sleep 600 >/dev/null 2>&1 &
sleep 2
SH
SNOWFALL_WINDOW_SOURCE=gnome "$DUMP" --wait 300 --then "sh $XDG_RUNTIME_DIR/restart.sh" --wait-after 1500 \
    > "$XDG_RUNTIME_DIR/restart.json" 2>/dev/null
shell=$(cat "$XDG_RUNTIME_DIR/shell.pid" 2>/dev/null || echo "$shell")
check "GNOME Shell restarted: the new shell's windows arrive" \
    "d['valid'] and win(d,'one') and e['valid'] and win(e,'five') and not win(e,'one')" "$XDG_RUNTIME_DIR/restart.json"
gnome-extensions disable "$uuid" 2>/dev/null || gsettings set org.gnome.shell enabled-extensions "[]"
gone() { ! dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.tequrity.snowfall.Gnome | grep -q true; }
wait_for 10 gone && ok "disabling the extension releases its bus name" || fail "bus name still owned after disable"
if grep -E "Extension $uuid|JS ERROR" "$XDG_RUNTIME_DIR"/shell*.log | grep -q .; then
    fail "GNOME Shell logged errors from the extension:"; grep -A3 -E "Extension $uuid|JS ERROR" "$XDG_RUNTIME_DIR"/shell*.log | head -10
else
    ok "no extension errors in the GNOME Shell log"
fi
# Without the extension the gnome source is unavailable and detection falls back to "none" (Wayland, no X11).
XDG_CURRENT_DESKTOP=GNOME XDG_SESSION_TYPE=wayland "$DUMP" --wait 100 > "$XDG_RUNTIME_DIR/fallback.json" 2>"$XDG_RUNTIME_DIR/fallback.log"
check "extension off: falls back to none (screens only)" "d['source'] == 'none' and not d['knowsWindows']" "$XDG_RUNTIME_DIR/fallback.json"
grep -q "window source gnome: the Snowfall GNOME Shell extension is not running" "$XDG_RUNTIME_DIR/fallback.log" \
    && ok "the log says why" || { fail "no reason in the detection log"; cat "$XDG_RUNTIME_DIR/fallback.log"; }
kill $shell "$(cat "$XDG_RUNTIME_DIR/system_bus.pid")" 2>/dev/null
finish
