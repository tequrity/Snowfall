#!/bin/sh
# Runs the window-source integration tests in the dev container, never against the host desktop.
#   tests/sources/container.sh [x11|sway|kwin|gnome|hyprland|all]   (default: all)
# Image: snowfall-dev:debian13-b (built from tests/sources/dev-image.Dockerfile on top of snowfall-dev:debian13 when
# missing). Build directory: build-sources-ct in the source tree. Hyprland needs its own image and a QEMU guest:
# tests/vm/hyprland.sh sources (build directory build-hypr).
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
image=${SNOWFALL_DEV_IMAGE:-snowfall-dev:debian13-b}
which=${1:-all}
if [ "$which" = hyprland ]; then
    echo "== hyprland"
    exec "$root/tests/vm/hyprland.sh" sources
fi
if ! docker image inspect "$image" >/dev/null 2>&1; then
    docker build -t "$image" -f "$root/tests/sources/dev-image.Dockerfile" "$root/tests/sources" >/dev/null
fi
# The container has no account for the host uid; dbus-daemon and gnome-shell need one.
mkdir -p "$root/build-sources-ct"
printf 'root:x:0:0:root:/root:/bin/sh\nsnowfall:x:%s:%s:snowfall:/tmp/home:/bin/sh\n' "$(id -u)" "$(id -g)" > "$root/build-sources-ct/passwd"
printf 'root:x:0:\nsnowfall:x:%s:\n' "$(id -g)" > "$root/build-sources-ct/group"
run() {
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp/home -e USER=snowfall \
        -v "$root/build-sources-ct/passwd:/etc/passwd:ro" -v "$root/build-sources-ct/group:/etc/group:ro" -e BUILD=/src/build-sources-ct -e RECORD_FIXTURES="${RECORD_FIXTURES:-}" \
        -v "$root:/src" -w /src "$image" sh -c "mkdir -p /tmp/home && $1"
}
run "cmake -S . -B build-sources-ct -G Ninja -DSNOWFALL_BUILD_EFFECT=OFF >/dev/null && ninja -C build-sources-ct dump-windows test_windowsources >/dev/null"
status=0
for t in x11 sway kwin gnome; do
    if [ "$which" = all ] || [ "$which" = "$t" ]; then
        echo "== $t"
        run "timeout 120 sh tests/sources/$t.sh" || status=1
    fi
done
if [ "$which" = all ]; then
    echo "== hyprland"
    "$root/tests/vm/hyprland.sh" sources || status=1
fi
exit $status
