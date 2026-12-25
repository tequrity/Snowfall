# Shared by the Hyprland tests (sourced, POSIX sh; runs in the test guest of tests/vm/boot.sh only).
# The guest's GPU output is Virtual-1 (1280x800); extra monitors are headless outputs created at run time.

# hypr_config <file> [lua lines...]: a quiet, deterministic base config plus the given lines (monitor rules,
# window rules). Without a rule for Virtual-1 Hyprland picks its preferred mode.
hypr_config() {
    f=$1
    shift
    cat > "$f" <<'LUA'
hl.config({
    general = { gaps_in = 0, gaps_out = 0, border_size = 2 },
    decoration = { rounding = 0, shadow = { enabled = false }, blur = { enabled = false } },
    animations = { enabled = false },
    misc = { disable_hyprland_logo = true, disable_splash_rendering = true, background_color = 0x203040 },
    xwayland = { enabled = false },
    ecosystem = { no_update_news = true, no_donation_nag = true },
})
LUA
    for line in "$@"; do printf '%s\n' "$line" >> "$f"; done
}

# start_hyprland <config> <log>: starts Hyprland, waits for its IPC, exports HYPRLAND_INSTANCE_SIGNATURE and
# WAYLAND_DISPLAY. Sets HYPR_PID. Fails (returns 1) when it does not come up within 20 s.
start_hyprland() {
    Hyprland --i-am-really-stupid --config "$1" >"$2" 2>&1 &
    HYPR_PID=$!
    n=200
    while [ $n -gt 0 ]; do
        sock=$(ls "$XDG_RUNTIME_DIR"/hypr/*/.socket.sock 2>/dev/null | head -1)
        [ -n "$sock" ] && break
        kill -0 "$HYPR_PID" 2>/dev/null || return 1
        sleep 0.1
        n=$((n - 1))
    done
    [ -n "$sock" ] || return 1
    HYPRLAND_INSTANCE_SIGNATURE=$(basename "$(dirname "$sock")")
    export HYPRLAND_INSTANCE_SIGNATURE
    n=100
    while [ $n -gt 0 ] && ! hyprctl -j monitors 2>/dev/null | grep -q '"name"'; do sleep 0.1; n=$((n - 1)); done
    WAYLAND_DISPLAY=$(ls "$XDG_RUNTIME_DIR" | grep '^wayland-[0-9]*$' | head -1)
    export WAYLAND_DISPLAY
    [ -n "$WAYLAND_DISPLAY" ]
}

stop_hyprland() {
    hyprctl dispatch 'hl.dsp.exit()' >/dev/null 2>&1
    sleep 0.5
    kill "$HYPR_PID" 2>/dev/null
    wait "$HYPR_PID" 2>/dev/null
    rm -rf "$XDG_RUNTIME_DIR"/hypr "$XDG_RUNTIME_DIR"/wayland-*
}

# hypr <lua dispatcher>: run one dispatcher, e.g. hypr 'hl.dsp.focus({ workspace = "2" })'
hypr() { hyprctl dispatch "$1" >/dev/null; }

# hypr_monitor <lua monitor spec>: add or change a monitor rule at run time
hypr_monitor() { hyprctl eval "hl.monitor($1)" >/dev/null; }
