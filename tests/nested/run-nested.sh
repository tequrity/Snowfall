#!/usr/bin/env bash
# Starts a nested KWin (a window inside the current session, or headless with --virtual)
# with the Snowfall effect from the build tree. Never touches the live compositor.
# Usage: run-nested.sh <build-dir> <work-dir> [--virtual] -- <command to run inside the nested session>
set -euo pipefail
BUILD=$(realpath "$1"); WORK=$2; shift 2
MODE=nested
if [[ ${1:-} == --virtual ]]; then MODE=virtual; shift; fi
[[ ${1:-} == -- ]] && shift
mkdir -p "$WORK/config"
# The runtime dir holds the Wayland socket, whose path must stay under 108 bytes: a deep work dir would make KWin
# fail to start ("socket path exceeds 108 bytes"). So it lives in a short temp dir, linked from the work dir.
RT=$(mktemp -d "${TMPDIR:-/tmp}/sf-nest.XXXXXX")
chmod 700 "$RT"
ln -sfn "$RT" "$WORK/runtime"
[[ -f "$WORK/config/kwinrc" ]] || cat > "$WORK/config/kwinrc" <<CFG
[Plugins]
snowfallEnabled=true
[Compositing]
Backend=OpenGL
CFG
[[ -f "$WORK/config/snowfallrc" ]] || printf '[General]\nDensity=160\nAccumulation=4\nMeltRate=0\n' > "$WORK/config/snowfallrc"

# Isolation from the live session: own runtime dir (sockets of at-spi, portals... must not land in the
# user's /run/user/<uid>), no access to the user's X display. The host Wayland socket is passed by absolute
# path so the nested KWin can still open its window.
HOST_RUNTIME=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
HOST_WAYLAND=${WAYLAND_DISPLAY:-wayland-0}
[[ $HOST_WAYLAND == /* ]] || HOST_WAYLAND="$HOST_RUNTIME/$HOST_WAYLAND"
export XDG_RUNTIME_DIR="$RT"
export WAYLAND_DISPLAY="$HOST_WAYLAND"
unset DISPLAY XAUTHORITY SESSION_MANAGER
export NO_AT_BRIDGE=1 QT_LINUX_ACCESSIBILITY_ALWAYS_ON=0 QT_ACCESSIBILITY=0
export XDG_CONFIG_HOME="$WORK/config"
export QT_PLUGIN_PATH="$BUILD/plugins:${QT_PLUGIN_PATH:-/usr/lib/x86_64-linux-gnu/qt6/plugins}"
export KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
SOCKET=snowfall-test-$$
ARGS=(--socket "$SOCKET" ${SNOWFALL_NESTED_XWAYLAND:+--xwayland} --width 1280 --height 800 --no-lockscreen --no-global-shortcuts)
if [[ $MODE == virtual ]]; then ARGS+=(--virtual); fi

exec dbus-run-session -- bash -c '
  kwin_wayland "$@" >"'"$WORK"'/kwin.log" 2>&1 &
  KWIN=$!
  for i in $(seq 50); do [[ -S "$XDG_RUNTIME_DIR/'"$SOCKET"'" ]] && break; sleep 0.1; done
  export WAYLAND_DISPLAY='"$SOCKET"'
  export NESTED_KWIN_PID=$KWIN
  '"$(printf '%q ' "$@")"'
  rc=$?
  kill $KWIN 2>/dev/null
  for i in $(seq 30); do kill -0 $KWIN 2>/dev/null || break; sleep 0.1; done
  kill -9 $KWIN 2>/dev/null; wait $KWIN 2>/dev/null
  # Services auto-started on the private bus (portals...) would outlive it and keep pipes open.
  for p in $(pgrep -u "$(id -u)"); do
    [[ $p == $$ || $p == $PPID ]] && continue
    { tr "\\0" "\\n" < /proc/$p/environ; } 2>/dev/null | grep -qx "XDG_CONFIG_HOME='"$WORK"'/config" && kill $p 2>/dev/null
  done
  # Remove the short-lived runtime dir (only ever the mktemp one made above).
  case $XDG_RUNTIME_DIR in */sf-nest.??????) rm -rf -- "$XDG_RUNTIME_DIR" ;; esac
  exit $rc
' bash "${ARGS[@]}"
