#!/usr/bin/env bash
# Runs the universal AppImage in clean containers of several distributions: only the base libraries every desktop
# has are installed (glibc, OpenGL/EGL loaders, fontconfig, X11/xcb core, D-Bus, OpenSSL: what AppImages never
# bundle). Checks --version, help and the exit code of status --json. No FUSE in containers: the AppImage extracts
# itself (APPIMAGE_EXTRACT_AND_RUN). Usage: appimage-clean-run.sh <AppImage>   (./snowfall.sh test packages appimage)
set -euo pipefail
img=$(realpath "$1")
version=$(basename "$img" | sed -E 's/^Snowfall-([0-9.]+)-x86_64\.AppImage$/\1/')
declare -A prepare=(
  [ubuntu:24.04]='apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libegl1 libgl1 libopengl0 libfontconfig1 libx11-6 libx11-xcb1 libxcb1 libdbus-1-3 libssl3t64 libglib2.0-0t64 >/dev/null'
  [debian:13]='apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libegl1 libgl1 libopengl0 libfontconfig1 libx11-6 libx11-xcb1 libxcb1 libdbus-1-3 libssl3t64 libglib2.0-0t64 >/dev/null'
  [fedora:latest]='dnf -y -q install --setopt=install_weak_deps=False libglvnd-egl libglvnd-glx libglvnd-opengl fontconfig libX11 libX11-xcb libxcb dbus-libs openssl-libs glib2 >/dev/null'
  [archlinux:latest]='pacman -Sy --noconfirm --needed libglvnd fontconfig libx11 libxcb dbus openssl glib2 >/dev/null'
)
failed=0
for image in ubuntu:24.04 fedora:latest archlinux:latest debian:13; do
  echo "== $image"
  docker run --rm -e APPIMAGE_EXTRACT_AND_RUN=1 -e QT_QPA_PLATFORM=offscreen -e LANG=C.UTF-8 -e VERSION="$version" \
    -v "$img:/opt/Snowfall.AppImage:ro" "$image" bash -c "${prepare[$image]}"' || { echo "FAIL: base libraries"; exit 1; }
    set -u; cd /tmp
    v=$(/opt/Snowfall.AppImage --version 2>/tmp/err) || { cat /tmp/err; echo "FAIL: --version"; exit 1; }
    [[ $v == *"$VERSION"* ]] || { echo "FAIL: --version says $v"; exit 1; }
    echo "ok: --version: $v"
    /opt/Snowfall.AppImage help >/dev/null 2>/tmp/err || { cat /tmp/err; echo "FAIL: help"; exit 1; }
    echo "ok: help"
    rc=0; /opt/Snowfall.AppImage status --json >/tmp/out 2>&1 || rc=$?
    [[ $rc == 1 || $rc == 2 ]] || { cat /tmp/out; echo "FAIL: status --json exit code $rc"; exit 1; }
    echo "ok: status --json exits $rc"' || failed=1
done
exit $failed
