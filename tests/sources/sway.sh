# Headless sway, two foot windows (one floating), a bar-like gap; asserts geometry, stacking, focus, workspaces.
. tests/sources/lib.sh
export XDG_RUNTIME_DIR=$(mktemp -d) WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman
cfg=$XDG_RUNTIME_DIR/sway.conf
cat > "$cfg" <<'CFG'
output HEADLESS-1 resolution 1280x800 position 0 0
default_border normal 2
gaps outer 0
for_window [app_id="float"] floating enable, resize set 400 300, move position 700 100
# a 30 px "bar": reserves space at the bottom like swaybar would
workspace_layout default
CFG
sway -c "$cfg" -d >"$XDG_RUNTIME_DIR/sway.log" 2>&1 &
wait_for 10 sh -c 'ls $XDG_RUNTIME_DIR/sway-ipc.*.sock' || { fail "sway did not start"; tail -20 "$XDG_RUNTIME_DIR/sway.log"; finish; }
export SWAYSOCK=$(ls $XDG_RUNTIME_DIR/sway-ipc.*.sock)
export WAYLAND_DISPLAY=$(ls $XDG_RUNTIME_DIR | grep '^wayland-[0-9]*$' | head -1)
swaymsg 'gaps bottom all set 30' >/dev/null 2>&1 || true
foot --app-id tiled --title tiled-one sleep 600 &
wait_for 10 sh -c 'swaymsg -t get_tree | grep -q tiled-one'
foot --app-id float --title float-two sleep 600 &
wait_for 10 sh -c 'swaymsg -t get_tree | grep -q float-two'
sleep 0.5
out=$XDG_RUNTIME_DIR/out.json
SNOWFALL_WINDOW_SOURCE=sway "$DUMP" --wait 300 --then 'swaymsg "[app_id=tiled] focus" >/dev/null; swaymsg workspace 2 >/dev/null' > "$out" 2>"$XDG_RUNTIME_DIR/dump.log"
cat "$XDG_RUNTIME_DIR/dump.log"
check "sway source chosen and valid" "d['source'] == 'sway' and d['valid'] and d['knowsWindows']" "$out"
check "one screen 1280x800" "len(d['screens']) == 1 and d['screens'][0]['w'] == 1280 and d['screens'][0]['h'] == 800" "$out"
check "both windows reported" "win(d, 'tiled-one') and win(d, 'float-two')" "$out"
check "floating window above the tiled one" "order(d, 'tiled-one', 'float-two')" "$out"
check "floating frame = 700,100 400x300 including the 25 px title bar" \
    "[win(d,'float-two')[k] for k in 'xywh'] == [700, 100, 400, 300]" "$out"
check "tiled frame fills the workspace minus the 30 px bottom gap, title bar included" \
    "[win(d,'tiled-one')[k] for k in 'xywh'] == [0, 0, 1280, 770]" "$out"
check "available area = the workspace rect (bottom 30 px reserved)" \
    "[d['screens'][0]['available'][k] for k in 'xywh'] == [0, 0, 1280, 770]" "$out"
check "newest window has focus" "win(d,'float-two')['active'] and not win(d,'tiled-one')['active']" "$out"
check "both on the shown workspace" "win(d,'tiled-one')['onCurrentDesktop'] and win(d,'float-two')['onCurrentDesktop']" "$out"
check "after switching to workspace 2 (event-driven update): nothing on the shown workspace" \
    "not win(e,'tiled-one')['onCurrentDesktop'] and not win(e,'float-two')['onCurrentDesktop']" "$out"
auto=$XDG_RUNTIME_DIR/auto.json
XDG_CURRENT_DESKTOP=sway "$DUMP" --wait 100 > "$auto" 2>/dev/null
check "detected without SNOWFALL_WINDOW_SOURCE (SWAYSOCK set)" "d['source'] == 'sway'" "$auto"
# Record fixtures for the parser tests (only when asked; they are checked in).
if [ -n "${RECORD_FIXTURES:-}" ]; then
    swaymsg workspace 1 >/dev/null
    swaymsg -t get_tree -r > tests/sources/fixtures/sway-tree.json
    swaymsg -t get_workspaces -r > tests/sources/fixtures/sway-workspaces.json
    swaymsg -t get_outputs -r > tests/sources/fixtures/sway-outputs.json
    ok "fixtures recorded"
fi
# Mixed scales and offsets: a 150 % output left of the origin and lower, a 125 % one stacked below HEADLESS-1.
swaymsg workspace 1 >/dev/null
swaymsg create_output >/dev/null
wait_for 5 sh -c 'swaymsg -t get_outputs | grep -q HEADLESS-2'
swaymsg -- output HEADLESS-2 resolution 1920x1080 position -1280 200 scale 1.5 >/dev/null
swaymsg create_output >/dev/null
wait_for 5 sh -c 'swaymsg -t get_outputs | grep -q HEADLESS-3'
swaymsg output HEADLESS-3 resolution 1280x800 position 128 800 scale 1.25 >/dev/null
sleep 0.3
multi=$XDG_RUNTIME_DIR/multi.json
SNOWFALL_WINDOW_SOURCE=sway "$DUMP" --wait 300 > "$multi" 2>/dev/null
check "three outputs in logical pixels: 1280x800, 150 % 1920x1080 at (-1280, 200) = 1280x720, 125 % 1280x800 below = 1024x640" \
    "sorted([s[k] for k in 'xywh'] for s in d['screens']) == [[-1280, 200, 1280, 720], [0, 0, 1280, 800], [128, 800, 1024, 640]]" "$multi"
check "each output's available area is its own rectangle (only HEADLESS-1 has the 30 px bottom gap)" \
    "sorted([s['available'][k] for k in 'xywh'] for s in d['screens']) == [[-1280, 200, 1280, 720], [0, 0, 1280, 770], [128, 800, 1024, 640]]" "$multi"
# Restarts. SWAYSOCK goes through a fixed path here, like i3's socket, which survives `i3-msg restart`: the source
# must find the IPC when it appears after the start, and reconnect when the compositor behind it restarts.
link=$XDG_RUNTIME_DIR/ipc-fixed.sock
SWAYSOCK=$link XDG_CURRENT_DESKTOP=sway "$DUMP" --wait 300 --then "ln -sf '$SWAYSOCK' '$link'" --wait-after 3000 \
    > "$XDG_RUNTIME_DIR/late.json" 2>"$XDG_RUNTIME_DIR/late.log"
check "IPC socket missing at the start: screens only (none) meanwhile" "d['source'] == 'none'" "$XDG_RUNTIME_DIR/late.json"
check "IPC socket appears later: switches to sway with its windows" \
    "e['source'] == 'sway' and e['valid'] and win(e, 'tiled-one')" "$XDG_RUNTIME_DIR/late.json"
cat > "$XDG_RUNTIME_DIR/restart.sh" <<SH
SWAYSOCK=$link swaymsg exit >/dev/null 2>&1
while ls "$SWAYSOCK" >/dev/null 2>&1; do sleep 0.1; done
sway -c "$cfg" >"$XDG_RUNTIME_DIR/sway2.log" 2>&1 &
for i in \$(seq 200); do ls $XDG_RUNTIME_DIR/sway-ipc.*.sock >/dev/null 2>&1 && break; sleep 0.1; done
sock=\$(ls $XDG_RUNTIME_DIR/sway-ipc.*.sock 2>/dev/null | head -1)
[ -n "\$sock" ] && ln -sf "\$sock" "$link"
WAYLAND_DISPLAY=\$(ls $XDG_RUNTIME_DIR | grep '^wayland-[0-9]*\$' | head -1) foot --app-id after --title after-restart sleep 600 >/dev/null 2>&1 &
sleep 1
SH
SWAYSOCK=$link SNOWFALL_WINDOW_SOURCE=sway "$DUMP" --wait 300 --then "sh $XDG_RUNTIME_DIR/restart.sh" --wait-after 4000 \
    > "$XDG_RUNTIME_DIR/restart.json" 2>"$XDG_RUNTIME_DIR/restart.log"
check "before the restart: the first instance's windows" "d['valid'] and win(d, 'tiled-one')" "$XDG_RUNTIME_DIR/restart.json"
check "sway restarted on the same socket path: reconnected, the new instance's windows" \
    "e['source'] == 'sway' and e['valid'] and win(e, 'after-restart') and not win(e, 'tiled-one')" "$XDG_RUNTIME_DIR/restart.json"
SWAYSOCK=$link swaymsg exit >/dev/null 2>&1
finish
