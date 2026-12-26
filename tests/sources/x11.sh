# Xvfb + an EWMH window manager (xfwm4, then openbox): two xterms, a GTK dock with a bottom strut; asserts frames
# (client + _NET_FRAME_EXTENTS), stacking, focus, desktops, minimizing, the work area and event-driven updates.
. tests/sources/lib.sh
export XDG_RUNTIME_DIR=$(mktemp -d)
run_wm() { # run_wm NAME DISPLAY wm-command...
    name=$1 disp=$2; shift 2
    Xvfb "$disp" -screen 0 1600x900x24 -nolisten tcp >"$XDG_RUNTIME_DIR/xvfb$disp.log" 2>&1 &
    xvfb=$!
    export DISPLAY=$disp
    wait_for 10 xdpyinfo || { fail "$name: Xvfb did not start"; return; }
    "$@" >"$XDG_RUNTIME_DIR/$name.log" 2>&1 &
    wm=$!
    # The window manager is test scaffolding, not what is tested: if it quits while starting (seen once in many
    # runs, xfwm4 racing the fresh X server), start it once more, keeping its first log for the record.
    if ! wait_for 15 sh -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q "window id"' && ! kill -0 $wm 2>/dev/null; then
        echo "note: $name quit while starting, starting it again:"; sed 's/^/    | /' "$XDG_RUNTIME_DIR/$name.log" | tail -20
        "$@" >"$XDG_RUNTIME_DIR/$name.log" 2>&1 &
        wm=$!
    fi
    wait_for 30 sh -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q "window id"' || {
        fail "$name: no EWMH WM ($(kill -0 $wm 2>/dev/null && echo 'still starting' || echo 'exited'))"
        sed 's/^/    | /' "$XDG_RUNTIME_DIR/$name.log" | tail -20
        kill $xvfb; return; }
    xterm -T one -geometry 80x20+100+100 -e sleep 600 &
    wait_for 10 xdotool search --name '^one$'
    xterm -T two -geometry 60x15+400+300 -e sleep 600 &
    wait_for 10 xdotool search --name '^two$'
    python3 - <<'PY' &
import gi, subprocess
gi.require_version('Gtk', '3.0'); gi.require_version('Gdk', '3.0')
from gi.repository import Gtk, Gdk, GLib
w = Gtk.Window(title='dock')
w.set_type_hint(Gdk.WindowTypeHint.DOCK)
w.set_default_size(1600, 40)
w.move(0, 860)
def strut():
    xid = w.get_window().get_xid()
    subprocess.run(['xprop', '-id', str(xid), '-f', '_NET_WM_STRUT_PARTIAL', '32c', '-set', '_NET_WM_STRUT_PARTIAL',
                    '0,0,0,40,0,0,0,0,0,0,0,1599'])
    subprocess.run(['xprop', '-id', str(xid), '-f', '_NET_WM_STRUT', '32c', '-set', '_NET_WM_STRUT', '0,0,0,40'])
    return False
w.connect('map-event', lambda *a: GLib.timeout_add(100, strut))
w.show_all()
GLib.timeout_add(600000, Gtk.main_quit)
Gtk.main()
PY
    wait_for 10 sh -c 'xprop -id $(xdotool search --name "^dock$" | head -1) _NET_WM_STRUT_PARTIAL | grep -q 40'
    sleep 0.5
    one=$(xdotool search --name '^one$' | head -1)
    two=$(xdotool search --name '^two$' | head -1)
    xdotool windowactivate --sync "$one" >/dev/null 2>&1; sleep 0.3
    # The frame the WM drew, from X itself: client position + _NET_FRAME_EXTENTS.
    eval "$(xwininfo -id "$one" | awk '/Absolute upper-left X/{print "cx="$4} /Absolute upper-left Y/{print "cy="$4} /Width/{print "cw="$2} /Height/{print "ch="$2}')"
    ext=$(xprop -id "$one" _NET_FRAME_EXTENTS | sed 's/.*= //; s/ //g')
    expected=$(python3 -c "l,r,t,b=map(int,'$ext'.split(',')); print([$cx-l,$cy-t,$cw+l+r,$ch+t+b])")
    out=$XDG_RUNTIME_DIR/$name.json
    SNOWFALL_WINDOW_SOURCE=x11 "$DUMP" --wait 300 \
        --then "xdotool windowactivate --sync $two; xdotool windowmove --sync $two 500 350; xdotool set_desktop_for_window $one 1; sleep 0.2" \
        --wait-after 600 > "$out" 2>"$XDG_RUNTIME_DIR/$name.dump.log"
    cat "$XDG_RUNTIME_DIR/$name.dump.log"
    check "$name: x11 source chosen and valid" "d['source'] == 'x11' and d['valid'] and d['knowsWindows']" "$out"
    check "$name: one, two reported, the dock is not" "win(d,'one') and win(d,'two') and not win(d,'dock')" "$out"
    check "$name: frame = client + _NET_FRAME_EXTENTS $expected (extents $ext)" "[win(d,'one')[k] for k in 'xywh'] == $expected" "$out"
    check "$name: activated 'one' is on top and active" "order(d,'two','one') and win(d,'one')['active'] and not win(d,'two')['active']" "$out"
    check "$name: work area = screen minus the 40 px dock strut" \
        "[d['screens'][0]['available'][k] for k in 'xywh'] == [0, 0, 1600, 860] and d['screens'][0]['h'] == 900" "$out"
    check "$name: after activate + move + desktop change (events): two active and moved, one on another desktop (openbox keeps it listed above)" \
        "(order(e,'one','two') or not win(e,'one')['onCurrentDesktop']) and win(e,'two')['active'] and win(e,'two')['x'] != win(d,'two')['x'] and not win(e,'one')['onCurrentDesktop'] and win(e,'two')['onCurrentDesktop']" "$out"
    XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=XFCE "$DUMP" --wait 100 > "$out.auto" 2>/dev/null
    check "$name: detected without SNOWFALL_WINDOW_SOURCE (X11 session)" "d['source'] == 'x11'" "$out.auto"
    xdotool windowminimize --sync "$two" >/dev/null 2>&1; sleep 0.3
    SNOWFALL_WINDOW_SOURCE=x11 "$DUMP" --wait 200 > "$out" 2>/dev/null
    check "$name: minimized window reported as minimized" "win(d,'two')['minimized']" "$out"
    kill $wm $xvfb 2>/dev/null
    pkill -f 'xterm -T' 2>/dev/null; pkill -f 'Gtk.main' 2>/dev/null
    wait $xvfb 2>/dev/null
}
dbus-run-session -- sh -c 'true' >/dev/null 2>&1 # warm-up check that dbus works
eval "$(dbus-launch --sh-syntax)"
run_wm xfwm4 :91 xfwm4 --compositor=off
run_wm openbox :92 openbox
# RandR 1.5 monitors of different sizes, one at a negative offset, one stacked below another. Xvfb keeps a single
# monitor (it ignores `xrandr --setmonitor`), so the X server here is the rootless Xwayland of a headless sway,
# whose outputs become RandR monitors; sway's X window manager publishes the EWMH lists.
xmon=$XDG_RUNTIME_DIR/xmon
mkdir -p "$xmon"
cat > "$xmon/sway.conf" <<CFG
xwayland enable
output HEADLESS-1 resolution 1280x800 position 0 0
output HEADLESS-2 resolution 1280x720 position -1280 200
output HEADLESS-3 resolution 1024x640 position 128 800
exec sh -c 'echo \$DISPLAY > $xmon/display'
CFG
WLR_BACKENDS=headless WLR_HEADLESS_OUTPUTS=3 WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman sway -c "$xmon/sway.conf" >"$xmon/sway.log" 2>&1 &
sway=$!
if wait_for 15 test -s "$xmon/display"; then
    export DISPLAY=$(cat "$xmon/display")
    wait_for 15 sh -c 'xrandr --listmonitors | grep -q "Monitors: 3"'
    xterm -T mon -geometry 60x10 -e sleep 600 &
    wait_for 10 xdotool search --name '^mon$'
    SNOWFALL_WINDOW_SOURCE=x11 "$DUMP" --wait 300 > "$xmon/out.json" 2>"$xmon/dump.log"
    check "xwayland: three RandR monitors 1280x800, 1280x720 at (-1280, 200), 1024x640 below at (128, 800)" \
        "sorted([s[k] for k in 'xywh'] for s in d['screens']) == [[-1280, 200, 1280, 720], [0, 0, 1280, 800], [128, 800, 1024, 640]]" "$xmon/out.json"
    check "xwayland: no struts, each monitor's available area is the monitor" \
        "all([s['available'][k] for k in 'xywh'] == [s[k] for k in 'xywh'] for s in d['screens'])" "$xmon/out.json"
    check "xwayland: the X window is reported" "win(d, 'mon') is not None" "$xmon/out.json"
    pkill -f 'xterm -T mon' 2>/dev/null
else
    fail "xwayland: sway did not start ($(tail -3 "$xmon/sway.log"))"
fi
kill $sway 2>/dev/null
# One window manager replaced by another while the source runs (xfwm4 -> openbox -> xfwm4): the frames are rebuilt
# by each new WM, and the source must follow them without a restart.
replace_wm() {
    Xvfb :93 -screen 0 1600x900x24 -nolisten tcp >"$XDG_RUNTIME_DIR/xvfb93.log" 2>&1 &
    xvfb=$!
    export DISPLAY=:93
    wait_for 10 xdpyinfo || { fail "replace: Xvfb did not start"; return; }
    xfwm4 --compositor=off >"$XDG_RUNTIME_DIR/replace-xfwm4.log" 2>&1 &
    wait_for 10 sh -c 'xprop -root _NET_SUPPORTING_WM_CHECK | grep -q "window id"' || { fail "replace: xfwm4 did not start"; kill $xvfb; return; }
    xterm -T one -geometry 80x20+100+100 -e sleep 600 &
    wait_for 10 xdotool search --name '^one$'
    sleep 0.5
    one=$(xdotool search --name '^one$' | head -1)
    wm_is() { xprop -id "$(xprop -root _NET_SUPPORTING_WM_CHECK | awk '{print $NF}')" _NET_WM_NAME | grep -qi "$1"; }
    out=$XDG_RUNTIME_DIR/replace.json
    SNOWFALL_WINDOW_SOURCE=x11 "$DUMP" --wait 300 \
        --then "openbox --replace >$XDG_RUNTIME_DIR/replace-openbox.log 2>&1 & sleep 2; xdotool windowmove --sync $one 600 300; sleep 0.3" \
        --wait-after 1500 > "$out" 2>/dev/null
    check "replace: under xfwm4 'one' is reported" "d['valid'] and win(d,'one')" "$out"
    wm_is openbox && ok "replace: openbox took over" || fail "replace: openbox did not take over"
    check "replace: after openbox --replace the window is still reported and its move followed" \
        "e['valid'] and win(e,'one') and abs(win(e,'one')['x'] - 600) < 30 and abs(win(e,'one')['y'] - 300) < 60" "$out"
    SNOWFALL_WINDOW_SOURCE=x11 "$DUMP" --wait 300 \
        --then "xfwm4 --replace --compositor=off >$XDG_RUNTIME_DIR/replace-xfwm4-2.log 2>&1 & sleep 2; xdotool windowmove --sync $one 200 150; sleep 0.3" \
        --wait-after 1500 > "$out.back" 2>/dev/null
    wm_is xfwm4 && ok "replace: xfwm4 took over again" || fail "replace: xfwm4 did not take over again"
    check "replace: after xfwm4 --replace the window is still reported and its move followed" \
        "e['valid'] and win(e,'one') and abs(win(e,'one')['x'] - 200) < 30 and abs(win(e,'one')['y'] - 150) < 60" "$out.back"
    pkill -x xfwm4; pkill -x openbox; pkill -f 'xterm -T' 2>/dev/null
    kill $xvfb 2>/dev/null; wait $xvfb 2>/dev/null
}
replace_wm
kill "$DBUS_SESSION_BUS_PID" 2>/dev/null
finish
