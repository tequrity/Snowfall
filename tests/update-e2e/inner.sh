#!/usr/bin/env bash
# Inside a snowfall-build:<distro> container (started by tests/update-e2e/run.sh, as root): builds the updater test
# build of the program as the calling user into /work/build, then runs the e2e suite.
# Usage: inner.sh package|appimage    env: HOST_UID, HOST_GID, JOBS
set -euo pipefail
suite=$1
uid=${HOST_UID:?} gid=${HOST_GID:?}
version=$(tr -d '[:space:]' </src/VERSION)
trap 'chown -R "$uid:$gid" /work 2>/dev/null || true' EXIT

# A passwd entry for the host uid (cmake, makepkg and the AppImage suite run as that user).
getent group "$gid" >/dev/null || groupadd -o -g "$gid" builder
getent passwd "$uid" >/dev/null || useradd -o -u "$uid" -g "$gid" -d /tmp -M -s /bin/sh builder
as_user() { setpriv --reuid="$uid" --regid="$gid" --clear-groups env HOME=/tmp "$@"; }

mkdir -p /work/build
chown "$uid:$gid" /work /work/build
echo "==> build (SNOWFALL_UPDATE_E2E=ON)"
as_user cmake -S /src -B /work/build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_INSTALL_PREFIX=/usr \
  -DSNOWFALL_BUILD_EFFECT=OFF -DBUILD_TESTING=OFF -DSNOWFALL_UPDATE_E2E=ON >/work/cmake.log 2>&1 \
  || { tail -40 /work/cmake.log; exit 1; }
as_user cmake --build /work/build -j"${JOBS:-6}" --target snowfall-app snowfall-e2e-sigtool >/work/build.log 2>&1 \
  || { tail -60 /work/build.log; exit 1; }

run=/work/run-$suite
rm -rf "$run"; mkdir -p "$run"
echo "==> $suite suite ($(. /etc/os-release; echo "$ID ${VERSION_ID:-}"))"
if [[ $suite == appimage ]]; then
  chown "$uid:$gid" "$run"
  as_user python3 -I /src/tests/update-e2e/e2e.py --suite appimage --build /work/build --work "$run" --version "$version"
else
  HOST_UID=$uid HOST_GID=$gid python3 -I /src/tests/update-e2e/e2e.py --suite package --build /work/build --work "$run" --version "$version"
fi
