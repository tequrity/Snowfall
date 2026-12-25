# A real Hyprland (0.57, Lua config) in the test guest of tests/vm/boot.sh: three monitors at 100 %, 125 % and 150 %,
# one of them at a negative offset, a reserved strip, a tiled, a floating and a window on the second monitor;
# asserts screens, frames, stacking, focus, per-monitor workspaces and detection.
# Run through tests/sources/container.sh hyprland (which boots the guest); it refuses to run anywhere else.
. tests/sources/lib.sh
. tests/vm/hyprland-session.sh
[ -n "${SNOWFALL_VM_WORK:-}" ] || { fail "run this in the test guest: tests/sources/container.sh hyprland"; finish; }
export XDG_RUNTIME_DIR=$(mktemp -d)
chmod 700 "$XDG_RUNTIME_DIR"
cfg=$XDG_RUNTIME_DIR/hyprland.lua
hypr_config "$cfg" \
    'hl.monitor({ output = "Virtual-1", mode = "1280x800", position = "0x0", scale = 1, reserved_area = { bottom = 30 } })' \
    'hl.monitor({ output = "HEADLESS-2", mode = "1280x800", position = "1280x160", scale = 1.25 })' \
    'hl.monitor({ output = "HEADLESS-3", mode = "1200x900", position = "-800x-600", scale = 1.5 })' \
    'hl.window_rule({ match = { title = "^float-two$" }, monitor = "Virtual-1", float = true, size = { 400, 300 }, move = { 700, 100 } })' \
    'hl.window_rule({ match = { title = "^second-three$" }, monitor = "HEADLESS-2", float = true, size = { 300, 200 }, move = { 100, 100 } })'
start_hyprland "$cfg" "$XDG_RUNTIME_DIR/hyprland.log" || { fail "Hyprland did not start"; tail -30 "$XDG_RUNTIME_DIR/hyprland.log"; finish; }
ok "started $(Hyprland --version | head -1 | cut -d' ' -f1-2)"
hyprctl output create headless HEADLESS-2 >/dev/null
hyprctl output create headless HEADLESS-3 >/dev/null
wait_for 10 sh -c 'hyprctl -j monitors | grep -q HEADLESS-3'
hypr 'hl.dsp.focus({ monitor = "Virtual-1" })'
has_client() { hyprctl -j clients | grep -q "\"title\": \"$1\""; }
foot --app-id tiled --title tiled-one sleep 600 >/dev/null 2>&1 &
wait_for 10 has_client tiled-one || fail "foot (tiled-one) did not map"
foot --app-id second --title second-three sleep 600 >/dev/null 2>&1 &
wait_for 10 has_client second-three || fail "foot (second-three) did not map"
foot --app-id float --title float-two sleep 600 >/dev/null 2>&1 &
wait_for 10 has_client float-two || fail "foot (float-two) did not map"
sleep 0.5
hyprctl -j monitors > "$XDG_RUNTIME_DIR/monitors.json"
hyprctl -j clients > "$XDG_RUNTIME_DIR/clients.json"
# What Hyprland itself says, as [x, y, w, h], to compare the source against.
geom() { python3 -c "import json,sys; c=[c for c in json.load(open('$XDG_RUNTIME_DIR/clients.json')) if c['title']=='$1'][0]; print(c['at']+c['size'])"; }
tiled=$(geom tiled-one) float=$(geom float-two) second=$(geom second-three)
out=$XDG_RUNTIME_DIR/out.json
SNOWFALL_WINDOW_SOURCE=hyprland "$DUMP" --wait 400 \
    --then 'hyprctl dispatch "hl.dsp.focus({ window = \"title:^tiled-one\$\" })" >/dev/null; hyprctl dispatch "hl.dsp.focus({ workspace = \"9\" })" >/dev/null' \
    --wait-after 800 > "$out" 2>"$XDG_RUNTIME_DIR/dump.log"
cat "$XDG_RUNTIME_DIR/dump.log"
check "hyprland source chosen and valid" "d['source'] == 'hyprland' and d['valid'] and d['knowsWindows']" "$out"
screen() { echo "next([s[k] for k in 'xywh'] for s in d['screens'] if s['x'] == $1 and s['y'] == $2)"; }
check "three screens" "len(d['screens']) == 3" "$out"
check "Virtual-1 at 100 %: 1280x800 at 0,0" "$(screen 0 0) == [0, 0, 1280, 800]" "$out"
check "HEADLESS-2 at 125 %: 1024x640 logical at 1280,160" "$(screen 1280 160) == [1280, 160, 1024, 640]" "$out"
check "HEADLESS-3 at 150 %, negative offset: 800x600 logical at -800,-600" "$(screen -800 -600) == [-800, -600, 800, 600]" "$out"
check "available area of Virtual-1 = the screen minus the 30 px reserved at the bottom" \
    "next([s['available'][k] for k in 'xywh'] for s in d['screens'] if s['x'] == 0) == [0, 0, 1280, 770]" "$out"
check "available area of the scaled monitors = the whole monitor" \
    "all(s['available'] == {k: s[k] for k in 'xywh'} for s in d['screens'] if s['x'] != 0)" "$out"
check "all three windows reported as normal windows" \
    "all(win(d, t) and win(d, t)['normal'] for t in ('tiled-one', 'float-two', 'second-three'))" "$out"
check "frames = Hyprland's at + size (tiled $tiled, floating $float, second monitor $second)" \
    "[[win(d, t)[k] for k in 'xywh'] for t in ('tiled-one', 'float-two', 'second-three')] == [$tiled, $float, $second]" "$out"
check "floating frame from the window rule: 700,100 400x300" "[win(d,'float-two')[k] for k in 'xywh'] == [700, 100, 400, 300]" "$out"
check "window on the 125 % monitor in global logical coordinates: 1380,260 300x200" \
    "[win(d,'second-three')[k] for k in 'xywh'] == [1380, 260, 300, 200]" "$out"
check "tiled window inside the available area of Virtual-1" \
    "(lambda w: w['x'] >= 0 and w['y'] >= 0 and w['x'] + w['w'] <= 1280 and w['y'] + w['h'] <= 770)(win(d,'tiled-one'))" "$out"
check "floating windows above the tiled one" "order(d, 'tiled-one', 'float-two') and order(d, 'tiled-one', 'second-three')" "$out"
check "newest window has focus" "win(d,'float-two')['active'] and not win(d,'tiled-one')['active']" "$out"
check "all on shown workspaces" "all(w['onCurrentDesktop'] for w in d['windows'])" "$out"
check "after focusing tiled-one and switching Virtual-1 to workspace 9 (events): Virtual-1's windows hidden, the second monitor's still shown" \
    "not win(e,'tiled-one')['onCurrentDesktop'] and not win(e,'float-two')['onCurrentDesktop'] and win(e,'second-three')['onCurrentDesktop']" "$out"
check "focus moved to tiled-one before the switch" "win(e,'tiled-one')['active'] or not any(w['active'] for w in e['windows'])" "$out"
hypr 'hl.dsp.focus({ workspace = "1" })'
hypr 'hl.dsp.window.fullscreen({ window = "title:^float-two$", action = "set", mode = "fullscreen" })'
sleep 0.3
SNOWFALL_WINDOW_SOURCE=hyprland "$DUMP" --wait 300 > "$out" 2>/dev/null
check "fullscreen window reported as fullscreen and on top" \
    "win(d,'float-two')['fullscreen'] and d['windows'][-1]['caption'] == 'float-two' and not win(d,'tiled-one')['fullscreen']" "$out"
auto=$XDG_RUNTIME_DIR/auto.json
XDG_CURRENT_DESKTOP=Hyprland "$DUMP" --wait 100 > "$auto" 2>/dev/null
check "detected without SNOWFALL_WINDOW_SOURCE (HYPRLAND_INSTANCE_SIGNATURE set)" "d['source'] == 'hyprland'" "$auto"
if [ -n "${RECORD_FIXTURES:-}" ]; then
    hypr 'hl.dsp.window.fullscreen({ window = "title:^float-two$", action = "unset" })'
    sleep 0.3
    hyprctl -j clients > tests/sources/fixtures/hyprland-live-clients.json
    hyprctl -j monitors > tests/sources/fixtures/hyprland-live-monitors.json
    hyprctl -j activewindow > tests/sources/fixtures/hyprland-live-activewindow.json
    ok "fixtures recorded"
fi
pkill -f 'foot --app-id' 2>/dev/null
stop_hyprland
finish
