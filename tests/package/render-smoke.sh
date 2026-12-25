# shellcheck shell=bash
# Render smoke test of an installed Snowfall inside a clean distro container (sourced by clean-install-inner.sh and
# appimage-clean-run.sh; never run on a real desktop). Starts a headless desktop — Xvfb + xfwm4 with its compositor,
# then a headless Sway (wlroots, layer shell) — runs `snowfall on` and asks the daemon (`snowfall stats`, JSON) whether
# it really draws: frames, flakes, the expected surface and window source. A missing runtime piece that the package
# scanners cannot see (Qt's Wayland platform plugin, the LayerShellQt shell integration, xcb libraries, an OpenGL
# that works) shows up here as a daemon that does not start or draws nothing.
#
# Functions: desktop_tools <family> (install the compositors; after the package checks, so their dependencies do
# not hide a missing one of the package), render_x11 <snowfall>, render_sway <snowfall>.
# Expects ok()/fail() from the caller; fail() exits.

desktop_tools() { # debian | fedora | tumbleweed | arch
  local log=/tmp/desktop-tools.log
  case $1 in
    debian) apt-get install -y -qq --no-install-recommends xvfb xauth xfwm4 sway dbus-daemon libgl1-mesa-dri libegl-mesa0 \
      xkb-data >"$log" 2>&1 ;;
    fedora) dnf -y -q install --setopt=install_weak_deps=False xorg-x11-server-Xvfb xfwm4 sway dbus-daemon mesa-dri-drivers \
      mesa-libEGL >"$log" 2>&1 ;;
    tumbleweed) zypper --non-interactive -q install --no-recommends xorg-x11-server-Xvfb xfwm4 sway dbus-1-daemon Mesa-dri \
      Mesa-libEGL1 >"$log" 2>&1 ;;
    arch) pacman -S --noconfirm --needed xorg-server-xvfb xfwm4 sway dbus mesa >"$log" 2>&1 ;;
    *) fail "desktop_tools: unknown family $1" ;;
  esac || { tail -20 "$log"; fail "could not install the headless desktop (Xvfb, xfwm4, Sway)"; }
}

# One private session: runtime dir, session bus, the settings the person already has (HOME is the caller's).
render_session() {
  export XDG_RUNTIME_DIR=/tmp/sf-rt LIBGL_ALWAYS_SOFTWARE=1 NO_AT_BRIDGE=1 QT_ACCESSIBILITY=0
  export SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none
  unset DISPLAY WAYLAND_DISPLAY SWAYSOCK SNOWFALL_ENGINE SNOWFALL_SURFACE QT_QPA_PLATFORM
  rm -rf "$XDG_RUNTIME_DIR"; mkdir -m 700 "$XDG_RUNTIME_DIR"
  if [[ -z ${DBUS_SESSION_BUS_ADDRESS:-} ]]; then
    DBUS_SESSION_BUS_ADDRESS=$(dbus-daemon --session --fork --print-address 2>/dev/null) || fail "no session D-Bus"
    export DBUS_SESSION_BUS_ADDRESS
  fi
}

# Top-level value of a key in compact JSON (strings unquoted).
json_get() { grep -oE "\"$1\":(\"[^\"]*\"|[-0-9.eE+]+|true|false)" <<<"$2" | head -1 | cut -d: -f2- | tr -d '"'; }
# The overlay daemon process (no procps in minimal images: read /proc).
daemon_running() {
  local f
  for f in /proc/[0-9]*/cmdline; do { tr '\0' ' ' <"$f"; } 2>/dev/null | grep -q 'snowfall daemon' && return 0; done
  return 1
}
gt() { awk -v a="${1:-0}" -v b="$2" 'BEGIN { exit !(a + 0 > b + 0) }'; }

# render_check <label> <snowfall> <surface> <window source>: snow on, the daemon draws, settings read, snow off.
render_check() {
  local label=$1 sf=$2 surface=$3 source=$4 stats="" i fps flakes status
  "$sf" on >/tmp/on.log 2>&1 || { cat /tmp/on.log; fail "$label: snowfall on"; }
  for ((i = 0; i < 60; i++)); do
    sleep 0.5
    stats=$("$sf" stats 2>/dev/null) || continue
    fps=$(json_get fps "$stats"); flakes=$(json_get flakes "$stats")
    [[ $(json_get windowSource "$stats") == "$source" ]] && gt "$fps" 0 && gt "$flakes" 0 && break
  done
  echo "$stats" > "/tmp/stats-$label.json"
  [[ -n $stats ]] || { cat /tmp/on.log; fail "$label: the daemon does not answer snowfall stats"; }
  [[ $(json_get surface "$stats") == "$surface" ]] || fail "$label: surface '$(json_get surface "$stats")', expected $surface: $stats"
  [[ $(json_get windowSource "$stats") == "$source" ]] \
    || fail "$label: window source '$(json_get windowSource "$stats")', expected $source: $stats"
  gt "$fps" 0 || fail "$label: no frames drawn: $stats"
  gt "$flakes" 0 || fail "$label: no flakes: $stats"
  ok "$label: draws (surface $surface, windows from $source, $(json_get renderer "$stats") renderer, fps $fps, flakes $flakes)"
  status=$("$sf" status --json 2>/dev/null) || true
  [[ $(json_get snowing "$status") == true ]] || fail "$label: status --json does not say snowing: $status"
  if [[ -n ${EXPECT_LANGUAGE:-} ]]; then
    [[ $(json_get language "$status") == "$EXPECT_LANGUAGE" ]] \
      || fail "$label: the person's language setting was not read ($status)"
    ok "$label: the person's settings are read (language $EXPECT_LANGUAGE)"
  fi
  "$sf" quit >/dev/null 2>&1 || true
  for ((i = 0; i < 20; i++)); do daemon_running || break; sleep 0.25; done
  daemon_running && fail "$label: the daemon is still running after quit"
  return 0
}

render_x11() { # <snowfall>
  render_session
  export DISPLAY=:77 XDG_CURRENT_DESKTOP=XFCE
  Xvfb :77 -screen 0 1280x800x24 +extension Composite -nolisten tcp >/tmp/xvfb.log 2>&1 &
  local xvfb=$! wm i
  for ((i = 0; i < 50; i++)); do [[ -S /tmp/.X11-unix/X77 ]] && break; sleep 0.2; done
  [[ -S /tmp/.X11-unix/X77 ]] || { cat /tmp/xvfb.log; fail "Xvfb did not start"; }
  xfwm4 --compositor=on --sm-client-disable >/tmp/xfwm4.log 2>&1 &
  wm=$!
  sleep 3
  kill -0 $wm 2>/dev/null || { cat /tmp/xfwm4.log; fail "xfwm4 did not start"; }
  render_check x11 "$1" x11 x11
  kill $wm $xvfb 2>/dev/null; wait $wm $xvfb 2>/dev/null || true
  unset DISPLAY XDG_CURRENT_DESKTOP
}

render_sway() { # <snowfall>
  render_session
  export WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 WLR_RENDERER=pixman XDG_CURRENT_DESKTOP=sway
  printf 'xwayland disable\noutput HEADLESS-1 resolution 1280x800 bg #203040 solid_color\n' > /tmp/sway.conf
  # Fedora gives sway a file capability (cap_sys_nice) a container may not grant: exec fails with EPERM. A plain copy
  # has none. --unsupported-gpu: sway refuses to start when it sees the host's NVIDIA kernel module; it draws with
  # pixman here.
  cp "$(command -v sway)" /tmp/sway-nocaps
  /tmp/sway-nocaps --unsupported-gpu -c /tmp/sway.conf >/tmp/sway.log 2>&1 &
  local pid=$! i
  for ((i = 0; i < 75; i++)); do
    compgen -G "$XDG_RUNTIME_DIR/wayland-*" >/dev/null && compgen -G "$XDG_RUNTIME_DIR/sway-ipc.*" >/dev/null && break
    sleep 0.2
  done
  compgen -G "$XDG_RUNTIME_DIR/sway-ipc.*" >/dev/null || { tail -20 /tmp/sway.log; fail "headless sway did not start"; }
  WAYLAND_DISPLAY=$(basename "$(compgen -G "$XDG_RUNTIME_DIR/wayland-?" | head -1)")
  SWAYSOCK=$(compgen -G "$XDG_RUNTIME_DIR/sway-ipc.*" | head -1)
  export WAYLAND_DISPLAY SWAYSOCK
  render_check sway "$1" layershell sway
  kill $pid 2>/dev/null; wait $pid 2>/dev/null || true
  unset WAYLAND_DISPLAY SWAYSOCK WLR_BACKENDS WLR_LIBINPUT_NO_DEVICES WLR_RENDERER XDG_CURRENT_DESKTOP
}
