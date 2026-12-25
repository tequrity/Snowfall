#!/usr/bin/env bash
# Runs the universal AppImage in clean containers of several distributions: only the base libraries every desktop
# has are installed (glibc, OpenGL/EGL loaders, fontconfig, X11/xcb core, D-Bus, OpenSSL: what AppImages never
# bundle). Checks --version, help and the exit code of status --json; the update from the newest published AppImage
# older than this one (tests/package/releases.txt, sha256 pinned) through install-user keeps the settings; the
# AppImage really draws snow on a headless X11 (Xvfb + xfwm4) and Wayland (Sway, layer shell) desktop
# (tests/package/render-smoke.sh); uninstall-user keeps the settings. Details: appimage-inner.sh.
# SNOWFALL_NO_PREVIOUS=1 skips the update, SNOWFALL_NO_RENDER=1 the render test.
# Usage: appimage-clean-run.sh <AppImage>   (./snowfall.sh test packages appimage)
set -euo pipefail
img=$(realpath "$1")
here=$(cd "$(dirname "$0")" && pwd)
source "$here/previous.sh"
version=$(basename "$img" | sed -E 's/^Snowfall-([0-9.]+)-x86_64\.AppImage$/\1/')
mounts=(-v "$img:/opt/Snowfall.AppImage:ro" -v "$here/appimage-inner.sh:/test.sh:ro" -v "$here/render-smoke.sh:/render-smoke.sh:ro")
prev_version="" prev_mount=()
if [[ -z ${SNOWFALL_NO_PREVIOUS:-} ]]; then
  prev=$(release_before 'Snowfall-@V@-x86_64.AppImage' "$version")
  if [[ -n $prev ]]; then
    prev_version=$(basename "$prev" | sed -E 's/^Snowfall-([0-9.]+)-x86_64\.AppImage$/\1/')
    prev_mount=(-v "$prev:/opt/prev.AppImage:ro")
  fi
fi
deb_base='apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends libegl1 libgl1 libopengl0 libfontconfig1 libx11-6 libx11-xcb1 libxcb1 libdbus-1-3 libssl3t64 libglib2.0-0t64 >/dev/null'
declare -A prepare=(
  [ubuntu:24.04]=$deb_base
  [debian:13]=$deb_base
  [fedora:latest]='dnf -y -q install --setopt=install_weak_deps=False libglvnd-egl libglvnd-glx libglvnd-opengl fontconfig libX11 libX11-xcb libxcb dbus-libs openssl-libs glib2 >/dev/null'
  [archlinux:latest]='pacman -Sy --noconfirm --needed libglvnd fontconfig libx11 libxcb dbus openssl glib2 >/dev/null'
)
declare -A family=([ubuntu:24.04]=debian [debian:13]=debian [fedora:latest]=fedora [archlinux:latest]=arch)
# Before 1.5.0 the AppImage used the system Qt/KF6 of Plasma 6 (Debian 13), so the update from it is tested there,
# with the libraries such a desktop has. From 1.5.0 the AppImage carries its own Qt and runs everywhere.
prev_image=debian:13
prev_libs=""
if [[ -n $prev_version ]] && version_lt "$prev_version" 1.5.0; then
  prev_libs="libqt6widgets6 libqt6network6 libqt6dbus6 libkf6configcore6 qt6-wayland"
else
  prev_image=all
fi
failed=0
for image in ubuntu:24.04 fedora:latest archlinux:latest debian:13; do
  echo "== $image"
  pv="" pmount=()
  if [[ -n $prev_version && ($prev_image == all || $prev_image == "$image") ]]; then pv=$prev_version pmount=("${prev_mount[@]}"); fi
  docker run --rm -e VERSION="$version" -e PREV_VERSION="$pv" -e PREV_LIBS="${pv:+$prev_libs}" -e FAMILY="${family[$image]}" \
    -e SNOWFALL_NO_RENDER="${SNOWFALL_NO_RENDER:-}" --shm-size 256m "${mounts[@]}" "${pmount[@]}" "$image" \
    bash -c "${prepare[$image]}"' || { echo "FAIL: base libraries"; exit 1; }; exec bash /test.sh' || failed=1
done
exit $failed
