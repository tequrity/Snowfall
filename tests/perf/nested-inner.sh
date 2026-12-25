#!/usr/bin/env bash
# Runs inside the nested KWin session made by tests/nested/run-nested.sh (private runtime dir and D-Bus,
# WAYLAND_DISPLAY = the nested socket, NESTED_KWIN_PID). Finds the nested Xwayland and measures each surface.
# Usage: nested-inner.sh <build-dir> <work-dir> "<X sockets before the start>" <max-cpu> <min-fps> <surface>...
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=$1; WORK=$(realpath -m "$2"); BEFORE=$3; MAX_CPU=$4; MIN_FPS=$5; shift 5

refuse() { echo "FAIL: $* — refusing to measure so as not to touch the host session"; exit 1; }

# The Wayland socket must be the nested compositor's: a plain name inside our private runtime dir.
[[ -n ${XDG_RUNTIME_DIR:-} && $XDG_RUNTIME_DIR == "$(realpath "$WORK/runtime")" ]] || refuse "runtime dir $XDG_RUNTIME_DIR is not the private one"
[[ -n ${WAYLAND_DISPLAY:-} && $WAYLAND_DISPLAY != */* && -S $XDG_RUNTIME_DIR/$WAYLAND_DISPLAY ]] || refuse "WAYLAND_DISPLAY=$WAYLAND_DISPLAY is not the nested socket"
[[ -n ${NESTED_KWIN_PID:-} ]] && kill -0 "$NESTED_KWIN_PID" 2>/dev/null || refuse "the nested KWin is not running"
[[ -z ${DISPLAY:-} ]] || refuse "DISPLAY is set ($DISPLAY) before the nested Xwayland was found"
for _ in $(seq 100); do qdbus6 org.kde.KWin /KWin >/dev/null 2>&1 && break; sleep 0.1; done

descendants() { local c; for c in $(pgrep -P "$1"); do echo "$c"; descendants "$c"; done; }
# Whether the X socket of display <n> (path or abstract) is held by a process the nested KWin started (its Xwayland
# gets the listening sockets; KWin itself has file capabilities, so its fds cannot be read).
held_by_nested() {
  local path=/tmp/.X11-unix/X$1 inodes pid fd link i
  inodes=$(awk -v p="$path" '$8 == p || $8 == "@" p {print $7}' /proc/net/unix)
  [[ -n $inodes ]] || return 1
  for pid in $(descendants "$NESTED_KWIN_PID"); do
    for fd in /proc/"$pid"/fd/*; do
      link=$(readlink "$fd" 2>/dev/null) || continue
      for i in $inodes; do [[ $link == "socket:[$i]" ]] && return 0; done
    done
  done
  return 1
}

# KWin opens its X sockets a moment after its Wayland socket and starts Xwayland on the first X client. Only sockets
# that did not exist before the nested KWin started are candidates (the live session's never are); a read-only
# probe starts Xwayland, then the socket must turn out to be held by the nested KWin's Xwayland.
NESTED_X=
for _ in $(seq 50); do
  for s in $(ls /tmp/.X11-unix 2>/dev/null); do
    [[ " $BEFORE " == *" $s "* ]] && continue
    held_by_nested "${s#X}" || timeout 5 xprop -display ":${s#X}" -root _NET_SUPPORTING_WM_CHECK >/dev/null 2>&1
    held_by_nested "${s#X}" && { NESTED_X=${s#X}; break 2; }
  done
  sleep 0.2
done
needs_x=0
for s in "$@"; do [[ $s == x11 ]] && needs_x=1; done
if [[ $needs_x == 1 && -z $NESTED_X ]]; then
  refuse "no new X socket held by the nested KWin (sockets before: $BEFORE; now: $(ls /tmp/.X11-unix | tr '\n' ' '))"
fi
[[ -n $NESTED_X ]] && echo "nested Xwayland: :$NESTED_X (other sessions: $BEFORE)"

export SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none HOME="$WORK/home" XDG_CURRENT_DESKTOP=KDE
mkdir -p "$HOME"
rc=0
for s in "$@"; do
  if [[ $s == x11 ]]; then
    held_by_nested "$NESTED_X" || refuse "the X socket :$NESTED_X is no longer the nested one"
    DISPLAY=:$NESTED_X "$HERE/measure.sh" "$BUILD" "$WORK" x11 "$MAX_CPU" "$MIN_FPS" gpu || rc=1
  else
    env -u DISPLAY "$HERE/measure.sh" "$BUILD" "$WORK" layershell "$MAX_CPU" "$MIN_FPS" gpu || rc=1
  fi
done
exit $rc
