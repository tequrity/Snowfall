#!/bin/bash
# Builds the toolchain of the universal AppImage inside packaging/ci/appimage.Dockerfile: downloads every pinned file
# from appimage-deps.txt (refusing any checksum mismatch), unpacks Qt into /opt/qt, builds ECM, KConfig and
# LayerShellQt against that Qt (same prefix) and puts the AppImage tools into /opt/appimage.
set -euo pipefail
list=$1 dl=/tmp/dl
mkdir -p "$dl" /opt/qt /opt/appimage
while IFS='|' read -r name url sum; do
  [[ -z $name || $name == \#* ]] && continue
  curl -fsSL --retry 3 -o "$dl/$name" "$url"
  echo "$sum  $dl/$name" | sha256sum -c --quiet - || { echo "checksum mismatch: $name ($url)" >&2; exit 1; }
done < "$list"

for a in qtbase qtwayland qttools qttranslations qtsvg qtdeclarative; do 7z x -y -bd -o/opt/qt "$dl/$a.7z" >/dev/null; done
7z x -y -bd -o/opt/qt/lib "$dl/icu.7z" >/dev/null # Qt's ICU build: the libraries only, no folders
# The archives are built for another prefix; Qt 6 finds its own files relative to the libraries, the
# tools need to be told.
printf '[Paths]\nPrefix=..\n' > /opt/qt/bin/qt.conf
/opt/qt/bin/qtpaths6 --query QT_INSTALL_PREFIX

build_kde() { # $1 = tarball, rest = cmake options
  local src=/tmp/src/$1; mkdir -p "$src"
  tar -C "$src" --strip-components=1 -xf "$dl/$1.tar.xz"
  shift
  cmake -S "$src" -B "$src/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/qt \
    -DCMAKE_PREFIX_PATH=/opt/qt -DBUILD_TESTING=OFF -DBUILD_QCH=OFF -DBUILD_PYTHON_BINDINGS=OFF "$@" >/dev/null
  cmake --build "$src/build" >/dev/null
  cmake --install "$src/build" >/dev/null
}
build_kde extra-cmake-modules -DBUILD_DOC=OFF
build_kde kconfig -DKCONFIG_USE_QML=OFF -DKCONFIG_USE_GUI=OFF
build_kde layer-shell-qt

for t in linuxdeploy linuxdeploy-plugin-qt appimagetool; do
  install -m755 "$dl/$t" "/opt/appimage/$t-x86_64.AppImage"
done
install -m644 "$dl/runtime-x86_64" /opt/appimage/runtime-x86_64
rm -rf "$dl" /tmp/src
