#!/bin/sh
# Hyprland tests, never against the host desktop: builds Snowfall in snowfall-dev:hypr (Arch Linux, current
# Hyprland; packaging/ci/arch-hypr-dev.Dockerfile, built when missing) into build-hypr/, then boots that image as a
# QEMU guest (tests/vm/boot.sh) that runs the suites in a real Hyprland on a virtio GPU.
#   tests/vm/hyprland.sh [sources|overlay ...]   (default: both)
# RECORD_FIXTURES=1 re-records tests/sources/fixtures/hyprland-live-*.json (sources suite).
# Called by tests/sources/container.sh hyprland and tests/overlay/run.sh hyprland. Needs /dev/kvm for speed.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
image=${SNOWFALL_HYPR_IMAGE:-snowfall-dev:hypr}
[ $# -gt 0 ] || set -- sources overlay
if ! docker image inspect "$image" >/dev/null 2>&1; then
    docker build -q -t "$image" -f "$root/packaging/ci/arch-hypr-dev.Dockerfile" "$root/packaging/ci" >/dev/null
fi
kvm=
if [ -e /dev/kvm ]; then
    kvm="--device /dev/kvm --group-add $(stat -c %g /dev/kvm)"
fi
guest=
for t in "$@"; do
    case $t in
        sources) guest="$guest timeout 150 sh tests/sources/hyprland.sh || rc=1;" ;;
        overlay) guest="$guest echo '==> overlay e2e: hyprland'; timeout 200 dbus-run-session -- bash tests/overlay/hyprland.sh build-hypr build-hypr/overlay-e2e/hyprland || rc=1;" ;;
        *) echo "unknown Hyprland suite: $t (sources, overlay)" >&2; exit 2 ;;
    esac
done
# The guest runs as root; its files land in the tree with the uid of the container user (9p passthrough).
# shellcheck disable=SC2086 # $kvm is a list of options
exec docker run --rm --init --user "$(id -u):$(id -g)" $kvm -e HOME=/tmp/home -e NO_COLOR=1 -e RECORD_FIXTURES="${RECORD_FIXTURES:-}" \
    -v "$root:$root" -w "$root" "$image" sh -c '
set -e
mkdir -p /tmp/home
cmake -S . -B build-hypr -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSNOWFALL_BUILD_EFFECT=OFF >/dev/null
ninja -C build-hypr -j6 snowfall dump-windows >/dev/null
exec tests/vm/boot.sh build-hypr/vm sh -c "rc=0; export BUILD=$PWD/build-hypr RECORD_FIXTURES=$RECORD_FIXTURES; '"$guest"' exit \$rc"
'
