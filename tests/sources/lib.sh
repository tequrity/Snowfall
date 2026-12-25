# Shared helpers for the integration scripts (sourced inside the dev container).
# Never inherit a desktop: these run only against the compositor the script starts itself.
unset WAYLAND_DISPLAY DISPLAY SWAYSOCK I3SOCK HYPRLAND_INSTANCE_SIGNATURE XDG_CURRENT_DESKTOP
# The bus is kept only inside the private dbus-run-session a script starts for itself.
[ -n "${SNOWFALL_IN_DBUS:-}" ] || unset DBUS_SESSION_BUS_ADDRESS
BUILD=${BUILD:-$(pwd)/build-ct}
DUMP="$BUILD/tests/dump-windows"
export QT_QPA_PLATFORM=offscreen
failures=0
ok() { echo "ok: $*"; }
fail() { echo "FAIL: $*"; failures=$((failures + 1)); }
# check "description" 'python expression over d (first picture), e (second picture, if any), pics (all)' file
check() {
    if python3 - "$3" "$2" <<'PY'
import json, sys
lines = [json.loads(l) for l in open(sys.argv[1]) if l.strip().startswith('{')]
d = lines[0] if lines else {}
e = lines[1] if len(lines) > 1 else {}
pics = lines
def win(pic, title):
    return next((w for w in pic.get('windows', []) if title in w['caption']), None)
def order(pic, *titles):
    idx = [next((i for i, w in enumerate(pic['windows']) if t in w['caption']), -1) for t in titles]
    return all(i >= 0 for i in idx) and idx == sorted(idx)
ok = eval(sys.argv[2])
if not ok:
    print(json.dumps(lines)[:6000], file=sys.stderr)
sys.exit(0 if ok else 1)
PY
    then ok "$1"; else fail "$1"; fi
}
wait_for() { # wait_for SECONDS command...
    n=$(($1 * 10)); shift
    while [ $n -gt 0 ]; do "$@" >/dev/null 2>&1 && return 0; sleep 0.1; n=$((n - 1)); done
    return 1
}
finish() {
    if [ "$failures" -eq 0 ]; then echo "ok: all checks passed"; else echo "FAIL: $failures check(s) failed"; fi
    exit "$failures"
}
