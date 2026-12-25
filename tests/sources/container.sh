#!/bin/sh
# Runs the window-source integration tests in the dev container, never against the host desktop.
#   tests/sources/container.sh [x11|sway|kwin|gnome|all]   (default: all)
# Image: snowfall-dev:debian13-b (packaging/ci/debian13-dev.Dockerfile + libxcb-randr0-dev xterm gjs, see
# docs/dev/window-sources.md). Build directory: build-ct in the source tree.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
image=${SNOWFALL_DEV_IMAGE:-snowfall-dev:debian13-b}
which=${1:-all}
run() {
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp/home -e BUILD=/src/build-ct -e RECORD_FIXTURES="${RECORD_FIXTURES:-}" \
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
