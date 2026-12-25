#!/bin/sh
# Runs the window-source integration tests in the dev container, never against the host desktop.
#   tests/sources/container.sh [x11|sway|kwin|gnome|all]   (default: all)
# Image: snowfall-dev:debian13-b (built from tests/sources/dev-image.Dockerfile on top of snowfall-dev:debian13 when
# missing). Build directory: build-ct in the source tree.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
image=${SNOWFALL_DEV_IMAGE:-snowfall-dev:debian13-b}
which=${1:-all}
if ! docker image inspect "$image" >/dev/null 2>&1; then
    docker build -t "$image" -f "$root/tests/sources/dev-image.Dockerfile" "$root/tests/sources" >/dev/null
fi
# The container has no account for the host uid; dbus-daemon and gnome-shell need one.
mkdir -p "$root/build-ct"
printf 'root:x:0:0:root:/root:/bin/sh\nsnowfall:x:%s:%s:snowfall:/tmp/home:/bin/sh\n' "$(id -u)" "$(id -g)" > "$root/build-ct/passwd"
printf 'root:x:0:\nsnowfall:x:%s:\n' "$(id -g)" > "$root/build-ct/group"
run() {
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp/home -e USER=snowfall \
        -v "$root/build-ct/passwd:/etc/passwd:ro" -v "$root/build-ct/group:/etc/group:ro" -e BUILD=/src/build-ct -e RECORD_FIXTURES="${RECORD_FIXTURES:-}" \
        -v "$root:/src" -w /src "$image" sh -c "mkdir -p /tmp/home && $1"
}
run "cmake -S . -B build-ct -G Ninja -DSNOWFALL_BUILD_EFFECT=OFF >/dev/null && ninja -C build-ct dump-windows test_windowsources >/dev/null"
status=0
for t in x11 sway kwin gnome; do
    if [ "$which" = all ] || [ "$which" = "$t" ]; then
        echo "== $t"
        run "timeout 120 sh tests/sources/$t.sh" || status=1
    fi
done
exit $status
