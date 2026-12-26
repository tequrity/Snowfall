#!/usr/bin/env bash
# Snowfall — build, test and package script. Run without arguments for a menu, `./snowfall.sh help` for the list.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# Overridable so the same script builds inside the package containers (packaging/ci/, `build distros`).
BUILD="${SNOWFALL_BUILD_DIR:-$ROOT/build}"
OUT="${SNOWFALL_OUT_DIR:-$ROOT/builds}"
VERSION=$(tr -d '[:space:]' < "$ROOT/VERSION")
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/snowfall-build"
# Pinned AppImage runtime (https://github.com/AppImage/type2-runtime/releases/tag/20251108)
RUNTIME_URL="https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
RUNTIME_SHA256="2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"
# Windows build tools, pinned (file|url|sha256): Qt from the official repository (the sha256 Qt publishes next to the
# archive), Inno Setup from its GitHub release. Installed into the Windows VM by packaging/windows/provision.ps1.
WIN_QT=6.10.3
WIN_INNO=7.1.1
WIN_DOWNLOADS=(
  "qtbase-$WIN_QT-msvc2022_64.7z|https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6103/qt6_6103/qt.qt6.6103.win64_msvc2022_64/6.10.3-0-202603310407qtbase-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z|4db84dee7fe3c558f242bef0a88852613af76580dc6d2b24596479f47004dad7"
  "qttools-$WIN_QT-msvc2022_64.7z|https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6103/qt6_6103/qt.qt6.6103.win64_msvc2022_64/6.10.3-0-202603310407qttools-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z|4d51cd446ff438845c706600aef6bf7349490c358bf7bb27abd32cb5ea3afcb8"
  "qttranslations-$WIN_QT-msvc2022_64.7z|https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6103/qt6_6103/qt.qt6.6103.win64_msvc2022_64/6.10.3-0-202603310407qttranslations-Windows-Windows_11_24H2-MSVC2022-Windows-Windows_11_24H2-X86_64.7z|5002080668c89bc8749a790f0136f12c15a8f6a407649ef0820c7dc555da0bb2"
  "innosetup-$WIN_INNO-x64.exe|https://github.com/jrsoftware/issrc/releases/download/is-7_1_1/innosetup-7.1.1-x64.exe|8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0"
)

say() { printf '\033[1;34m==>\033[0m %s\n' "$*" >&2; }
die() { printf '\033[1;31mПомилка:\033[0m %s\n' "$*" >&2; exit 1; }
if [[ -n ${NO_COLOR:-} || ! -t 2 ]]; then
  say() { printf '==> %s\n' "$*" >&2; }
  die() { printf 'Помилка: %s\n' "$*" >&2; exit 1; }
fi

usage() {
  cat <<EOF
Снігопад $VERSION — скрипт збірки

  ./snowfall.sh build [linux|deb|appimage|windows|distros|all]
                                          зібрати в builds/: linux — .deb і AppImage цієї машини (типово),
                                          distros — пакети для всіх дистрибутивів і універсальний AppImage
                                          (у Docker), distro <назва> — один із них,
                                          windows — інсталятор .exe і портативний .zip (у віртуальній Windows),
                                          all — усе
  ./snowfall.sh dev                       вкладений KWin у вікні з ефектом із build/ + вікно налаштувань
  ./snowfall.sh test [--nested|--overlay|soak|perf|windows|packages [назва…]|updates [назва…]|release]
                                          юніт-тести; --nested — ще й смоук-тест у вкладеному KWin;
                                          --overlay [x11|sway|kwin|multimon-x11|multimon-sway|multimon-kwin|hyprland]
                                            — рушій-оверлей у контейнері (Docker); hyprland — у віртуальній
                                            машині QEMU в контейнері (потрібен /dev/kvm, інакше повільно);
                                          soak — довгі тести фізики (400 сцен, 30 хв імітованого часу);
                                          perf [gpu|cpu] — швидкодія оверлею: gpu — вкладений KWin на відеокарті,
                                          cpu — контейнер без відеокарти (llvmpipe);
                                          windows — збірка, тести й перевірка інсталятора у віртуальній Windows;
                                          packages — встановлення пакетів із builds/ у чистих контейнерах;
                                          updates — самооновлення з фальшивого GitHub у контейнерах
                                          (appimage debian13 ubuntu26.04 fedora44 tumbleweed arch);
                                          release — усе перед релізом, кожен e2e 5 разів без повторів
  ./snowfall.sh screenshots               перезняти скріни для README і посібника (docs/guides/img, англійською)
  ./snowfall.sh translations              оновити translations/snowfall_uk.ts з коду й перевірити, що все перекладено
  ./snowfall.sh release <версія>          підняти версію, додати розділ у CHANGELOG.md, зібрати все
  ./snowfall.sh release-files [ci [запуск]]
                                          зібрати для публікації на GitHub: пакети, SHA256SUMS, RELEASE_NOTES.md;
                                          ci — пакети з GitHub Actions (release.yml для тегу v$VERSION)
  ./snowfall.sh help                      ця довідка

Ваша сесія KDE не зачіпається: dev і тести працюють у вкладеному KWin.
Windows-версія збирається у віртуальній Windows (libvirt, без root); вона вмикається лише на час збірки.
Дистрибутиви: $(distro_names | tr '\n' ' ')
EOF
}

compile() { # $1 = build type; SNOWFALL_EFFECT=OFF builds without the KWin effect (overlay engine only)
  local type=${1:-RelWithDebInfo}
  cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE="$type" -DCMAKE_INSTALL_PREFIX=/usr \
    -DSNOWFALL_BUILD_EFFECT="${SNOWFALL_EFFECT:-ON}" >/dev/null
  cmake --build "$BUILD" -j"$(nproc)"
}

stage() { # $1 = destdir
  rm -rf "$1"
  DESTDIR="$1" cmake --install "$BUILD" --strip >/dev/null
}

# The upstream KWin version the effect in a staged tree was built against (it loads only into exactly this KWin);
# empty when the build has no effect.
kwin_built_for() {
  [[ -n $(find "$1" -name 'libsnowfall-effect-*.so' -print -quit) ]] || return 0
  grep -oP 'KWIN_PLUGIN_VERSION_STRING "\K[^"]+' /usr/include/kwin/config-kwin.h
}


build_deb() {
  say "Пакет .deb"
  local st="$BUILD/deb-root" arch upstream suffix deb relation=""
  stage "$st"
  arch=$(dpkg --print-architecture)
  # Debian keeps the plain name the 1.4.x updater looks for; Ubuntu packages carry the release.
  suffix=$(. /etc/os-release; [[ $ID == ubuntu ]] && echo "_ubuntu$VERSION_ID" || true)
  deb="$OUT/snowfall_${VERSION}${suffix}_${arch}.deb"
  upstream=$(kwin_built_for "$st")
  # The effect loads only into the exact KWin it was built for. No Depends/Breaks on KWin: the package must install
  # on any desktop and never hold back a KWin update; when KWin is absent or does not match, the app uses its overlay
  # engine. Enhances only tells apt (and people) what the effect is for.
  [[ -z $upstream ]] || relation="Enhances: kwin-wayland"
  mkdir -p "$st/DEBIAN" "$st/usr/share/doc/snowfall"
  cp "$ROOT/CHANGELOG.md" "$st/usr/share/doc/snowfall/"
  # Debian wants /usr/share/doc/<package>/copyright (machine-readable format 1.0).
  {
    printf 'Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/\nUpstream-Name: Snowfall\n'
    printf 'Source: https://github.com/tequrity/Snowfall\n\nFiles: *\nCopyright: 2026 tequrity\nLicense: MIT\n\n'
    printf 'Files: third_party/monocypher/*\nCopyright: 2017-2023 Loup Vaillant, Michael Savage, Fabio Scotoni\n'
    printf 'License: BSD-2-Clause or CC0-1.0\n Full text: /usr/share/doc/snowfall/LICENSE-Monocypher.md\n\n'
    printf 'License: MIT\n'
    tail -n +3 "$ROOT/LICENSE" | sed -e 's/^$/./' -e 's/^/ /'
  } > "$st/usr/share/doc/snowfall/copyright"
  # Library dependencies of everything except the effect: KWin brings the libraries the effect needs when it loads
  # it, and requiring them would install KWin on every desktop.
  local shlibs elfs=() f
  while IFS= read -r f; do file -b "$f" | grep -q '^ELF' && elfs+=("$f"); done \
    < <(find "$st/usr" -type f \( -path '*/bin/*' -o -name '*.so*' \) -not -path '*/plugins/kwin/*')
  shlibs=$(cd "$BUILD" && mkdir -p shlibs/debian && printf 'Source: snowfall\n\nPackage: snowfall\nArchitecture: any\n' > shlibs/debian/control \
    && cd shlibs && dpkg-shlibdeps -O "${elfs[@]}" 2>/dev/null | sed 's/^shlibs:Depends=//')
  {
    printf '%s\n' "Package: snowfall" "Version: $VERSION" "Architecture: $arch" \
      "Maintainer: tequrity <185070398+tequrity@users.noreply.github.com>" "Depends: $shlibs" \
      "Recommends: qt6-wayland" \
      "Suggests: plasma-workspace, qml6-module-org-kde-kirigami, qml6-module-org-kde-plasma-plasma5support"
    [[ -z $relation ]] || echo "$relation"
    cat <<'CONTROL'
Section: x11
Priority: optional
Homepage: https://github.com/tequrity/Snowfall
Description: Snow on the desktop that piles up on windows
 Snowflakes fall over the desktop, settle into drifts on window tops and on
 the panel, and are shaken off when a window is moved briskly. On KDE Plasma
 a KWin effect draws the snow; on other desktops a transparent overlay does.
 Includes a settings app (English and Ukrainian) and a Plasma panel button.
CONTROL
  } > "$st/DEBIAN/control"
  cat > "$st/DEBIAN/postinst" <<'POSTINST'
#!/bin/sh
set -e
if [ "$1" = configure ] && [ -n "$2" ]; then
  echo "Снігопад оновлено. Щоб нова версія ефекту запрацювала зараз: snowfall restart (або «Перезапустити» в меню кнопки ❄)."
fi
exit 0
POSTINST
  chmod 755 "$st/DEBIAN/postinst"
  mkdir -p "$OUT"
  dpkg-deb --root-owner-group --build "$st" "$deb" >/dev/null
  say "Готово: $deb${upstream:+ (ефект для KWin $upstream)}"
}

fetch_runtime() {
  mkdir -p "$CACHE"
  local rt="$CACHE/runtime-x86_64-20251108"
  if [[ ! -f $rt ]] || ! echo "$RUNTIME_SHA256  $rt" | sha256sum -c --quiet - 2>/dev/null; then
    say "Завантажую рантайм AppImage (одноразово)"
    curl -fsSL -o "$rt.part" "$RUNTIME_URL"
    echo "$RUNTIME_SHA256  $rt.part" | sha256sum -c --quiet - || die "контрольна сума рантайму не збігається"
    mv "$rt.part" "$rt"
  fi
  echo "$rt"
}

build_appimage() {
  say "AppImage"
  command -v appimagetool >/dev/null || die "потрібен appimagetool (https://github.com/AppImage/appimagetool)"
  local st="$BUILD/appdir-stage" app="$BUILD/AppDir" rt
  stage "$st"
  rm -rf "$app"; mkdir -p "$app/usr/bin" "$app/usr/lib/qt6/plugins/kwin" "$app/usr/share"
  cp "$st/usr/bin/snowfall" "$app/usr/bin/"
  cp -r "$(dirname "$(dirname "$(find "$st" -name snowfall.so)")")" "$app/usr/lib/qt6/plugins/kwin/"
  cp -r "$st/usr/share/plasma" "$app/usr/share/"
  cp -r "$st/usr/share/icons" "$app/usr/share/"
  cp "$ROOT/src/app/org.tequrity.snowfall.desktop" "$app/"
  cp "$ROOT/packaging/org.tequrity.snowfall.svg" "$app/"
  ln -sf org.tequrity.snowfall.svg "$app/.DirIcon"
  cat > "$app/AppRun" <<'EOF'
#!/bin/sh
# Uses the system Qt/KF6 of KDE Plasma 6 (the effect must match the system KWin anyway).
HERE=$(dirname "$(readlink -f "$0")")
export APPDIR="${APPDIR:-$HERE}"
export XDG_DATA_DIRS="$HERE/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
exec "$HERE/usr/bin/snowfall" "$@"
EOF
  chmod 755 "$app/AppRun"
  rt=$(fetch_runtime)
  mkdir -p "$OUT"
  local img="$OUT/Snowfall-${VERSION}-x86_64.AppImage"
  ARCH=x86_64 appimagetool --runtime-file "$rt" "$app" "$img" >/dev/null 2>"$BUILD/appimagetool.log" \
    || { cat "$BUILD/appimagetool.log" >&2; die "appimagetool завершився з помилкою"; }
  chmod 755 "$img"
  say "Готово: $img"
}

# --- Packages for other distributions, built in containers (packaging/ci/) -------------------------------------
# name|builder (packaging/ci/<builder>.Dockerfile)|base image|package kind|KWin effect (ON/OFF)
# No package pins KWin (the app falls back to its overlay engine when KWin is absent or does not match the effect).
# OFF: the effect does not compile against that KWin (as of 2026-12 it builds only against KWin 6.3, Debian 13;
# KWin 6.6+ changed the effect API), the package carries the overlay engine only. Flip to ON once it compiles.
DISTROS=(
  "debian13|debian|debian:13|deb|ON"
  "ubuntu26.04|debian|ubuntu:26.04|deb|OFF"
  "ubuntu26.10|debian|ubuntu:26.10|deb|OFF"
  "fedora45|fedora|fedora:45|rpm|OFF"
  "fedora44|fedora|fedora:44|rpm|OFF"
  "tumbleweed|tumbleweed|opensuse/tumbleweed:latest|rpm|OFF"
  "arch|arch|archlinux:base-devel|arch|OFF"
  "appimage|appimage|ubuntu:24.04|appimage|OFF"
)

distro_field() { # $1 = name, $2 = field number (1-based)
  local e
  for e in "${DISTROS[@]}"; do [[ ${e%%|*} == "$1" ]] && { cut -d'|' -f"$2" <<<"$e"; return; }; done
  die "невідомий дистрибутив: $1 ($(distro_names | tr '\n' ' '))"
}
distro_names() { local e; for e in "${DISTROS[@]}"; do echo "${e%%|*}"; done; }

# The package file a distro build produces (the names the updater and the release notes use).
distro_package() { # $1 = name
  local v=$VERSION
  case $1 in
    debian13) echo "snowfall_${v}_amd64.deb" ;;
    ubuntu*) echo "snowfall_${v}_${1}_amd64.deb" ;;
    fedora*) echo "snowfall-${v}-1.fc${1#fedora}.x86_64.rpm" ;;
    tumbleweed) echo "snowfall-${v}-1.tw.x86_64.rpm" ;;
    arch) echo "snowfall-${v}-1-x86_64.pkg.tar.zst" ;;
    appimage) echo "Snowfall-${v}-x86_64.AppImage" ;;
  esac
}

# The builder image snowfall-build:<name> (packaging/ci/<builder>.Dockerfile). Log: build/distros/<name>.log.
build_image() { # $1 = name
  local name=$1 builder base log="$ROOT/build/distros/$1.log"
  builder=$(distro_field "$name" 2); base=$(distro_field "$name" 3)
  mkdir -p "$ROOT/build/distros"
  say "$name: образ snowfall-build:$name"
  nice docker build --progress=plain --pull=false -t "snowfall-build:$name" --build-arg BASE="$base" \
    -f "$ROOT/packaging/ci/$builder.Dockerfile" "$ROOT/packaging/ci" >"$log" 2>&1 \
    || { tail -40 "$log" >&2; die "$name: образ не зібрався, журнал: $log"; }
}

# Builds one distro package in its container. The sources are mounted read-only, the build runs as the calling
# user (packaging/ci/as-user.sh: no root-owned files in builds/), the package lands in builds/. Log: build/distros/<name>.log.
build_distro() { # $1 = name
  local name=$1 builder base kind effect log
  builder=$(distro_field "$name" 2); base=$(distro_field "$name" 3); kind=$(distro_field "$name" 4); effect=$(distro_field "$name" 5)
  command -v docker >/dev/null || die "потрібен Docker"
  log="$ROOT/build/distros/$name.log"
  mkdir -p "$OUT"
  build_image "$name"
  say "$name: збірка $(distro_package "$name")"
  nice docker run --rm -e NO_COLOR=1 -e SNOWFALL_BUILD_DIR=/tmp/build -e SNOWFALL_OUT_DIR=/out -e SNOWFALL_EFFECT="$effect" \
    -v "$ROOT:/src:ro" -v "$OUT:/out" "snowfall-build:$name" \
    /src/packaging/ci/as-user.sh "$(id -u)" "$(id -g)" /src/snowfall.sh package "$kind" >>"$log" 2>&1 \
    || { tail -60 "$log" >&2; die "$name: збірка не вдалась, журнал: $log"; }
  [[ -f "$OUT/$(distro_package "$name")" ]] || die "$name: немає $(distro_package "$name"), журнал: $log"
  say "Готово: $OUT/$(distro_package "$name")"
}

# All distro packages, at most two containers at a time (the AppImage last: it takes the effect from the Debian
# 13 package).
build_distros() {
  local name failed=0
  local -a names=()
  mapfile -t names < <(distro_names | grep -v '^appimage$')
  for name in "${names[@]}"; do
    while (($(jobs -rp | wc -l) >= ${SNOWFALL_JOBS:-2})); do wait -n || failed=1; done
    build_distro "$name" &
  done
  while (($(jobs -rp | wc -l) > 0)); do wait -n || failed=1; done
  ((failed == 0)) || die "не всі пакети зібрались (журнали: build/distros/)"
  build_distro appimage
}

# Sources as GitHub's tag archive lays them out (Snowfall-<version>/), for rpmbuild and makepkg.
source_tarball() { # $1 = output file
  tar -C "$ROOT" --exclude-vcs --exclude-vcs-ignores --exclude=./build --exclude=./builds --exclude=./secrets \
    --exclude=./.claude --exclude=./AGENTS.md --exclude=./CLAUDE.md --exclude=./HANDOFF.md --exclude=./concept.md \
    --exclude=./docs/decisions.md --transform "s|^\.|Snowfall-$VERSION|" -czf "$1" .
}

unit_tests() { say "Юніт-тести"; (cd "$BUILD" && ctest --output-on-failure); }

build_rpm() {
  say "Пакет .rpm"
  local top="$BUILD/rpm" dist kwin="" rpm args=()
  rm -rf "$top"; mkdir -p "$top/SOURCES" "$OUT"
  source_tarball "$top/SOURCES/snowfall-$VERSION.tar.gz"
  dist=$(. /etc/os-release; case $ID in fedora) echo ".fc$VERSION_ID" ;; opensuse-tumbleweed) echo .tw ;; *) echo ".$ID${VERSION_ID//./}" ;; esac)
  if [[ ${SNOWFALL_EFFECT:-ON} == ON ]]; then
    kwin=$(grep -oP 'KWIN_PLUGIN_VERSION_STRING "\K[^"]+' /usr/include/kwin/config-kwin.h)
  else
    args+=(--without effect)
  fi
  rpmbuild -bb --define "_topdir $top" --define "snowfall_version $VERSION" --define "snowfall_dist $dist" \
    "${args[@]}" "$ROOT/packaging/rpm/snowfall.spec"
  rpm="snowfall-$VERSION-1$dist.x86_64.rpm"
  cp "$top/RPMS/x86_64/$rpm" "$OUT/"
  say "Готово: $OUT/$rpm${kwin:+ (ефект для KWin $kwin)}"
}

build_arch() {
  say "Пакет Arch"
  local dir="$BUILD/arch" pkg="snowfall-$VERSION-1-x86_64.pkg.tar.zst"
  rm -rf "$dir"; mkdir -p "$dir" "$OUT"
  source_tarball "$dir/snowfall-$VERSION.tar.gz"
  # The repository PKGBUILD downloads the tag from GitHub; here it builds these sources.
  sed -e "s/^pkgver=.*/pkgver=$VERSION/" -e "s|^source=.*|source=(\"snowfall-$VERSION.tar.gz\")|" \
    "$ROOT/packaging/arch/PKGBUILD" > "$dir/PKGBUILD"
  (cd "$dir" && PKGDEST="$dir/out" BUILDDIR="$dir/work" SRCDEST="$dir" makepkg --force --noconfirm --noprogressbar)
  cp "$dir/out/$pkg" "$OUT/"
  say "Готово: $OUT/$pkg"
}

# Universal AppImage (inside packaging/ci/appimage.Dockerfile): the app built against the bundled Qt 6.10, with Qt,
# KConfig, LayerShellQt and the Wayland/X11 platform plugins inside, so it runs without Plasma or KF6 on the
# system. The KWin effect comes from the Debian 13 package next to it in builds/; it loads only into the KWin it
# was built for (install-user checks), everywhere else the overlay engine draws the snow.
build_appimage_universal() {
  say "Універсальний AppImage"
  local st="$BUILD/appdir-stage" app="$BUILD/AppDir" img="$OUT/Snowfall-${VERSION}-x86_64.AppImage"
  local deb="$OUT/snowfall_${VERSION}_amd64.deb" tools=/opt/appimage
  [[ -f $deb ]] || die "немає $deb (ефект KWin для AppImage): спершу ./snowfall.sh build distro debian13"
  SNOWFALL_EFFECT=OFF compile Release
  [[ -n ${SNOWFALL_SKIP_TESTS:-} ]] || unit_tests
  stage "$st"
  rm -rf "$app"; mkdir -p "$app"
  cp -a "$st/usr" "$app/"
  cat > "$BUILD/AppRun" <<'APPRUN'
#!/bin/sh
# Snowfall AppImage: everything it needs is inside (Qt, KConfig, LayerShellQt); the KWin effect inside is used only
# when it matches the system KWin.
HERE=$(dirname "$(readlink -f "$0")")
export APPDIR="${APPDIR:-$HERE}"
# No apprun-hooks: linuxdeploy-plugin-qt's only hook sets QT_QPA_PLATFORMTHEME=gtk2 (not bundled), which would also
# leak into every program Snowfall starts.
export XDG_DATA_DIRS="$HERE/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
exec "$HERE/usr/bin/snowfall" "$@"
APPRUN
  chmod 755 "$BUILD/AppRun"
  # KConfig and LayerShellQt live in /opt/qt/lib/x86_64-linux-gnu (KDE's multiarch libdir).
  export LD_LIBRARY_PATH=/opt/qt/lib/x86_64-linux-gnu:/opt/qt/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
  # Wayland plugins linuxdeploy-plugin-qt does not pick by itself: LayerShellQt's shell integration (the overlay's
  # layer-shell surfaces), EGL on Wayland (the overlay draws with OpenGL), window decorations (the settings window
  # on GNOME). linuxdeploy-plugin-qt does not look into plugins it did not deploy itself: --deploy-deps-only makes
  # linuxdeploy bundle their libraries (wayland-egl needs libQt6OpenGL and libwayland-egl; without them the overlay
  # gets no OpenGL on Wayland and draws nothing — found by tests/package/render-smoke.sh).
  local kind f deps=()
  for kind in wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client; do
    [[ -d /opt/qt/plugins/$kind ]] || continue
    mkdir -p "$app/usr/plugins/$kind"
    deps+=(--deploy-deps-only "$app/usr/plugins/$kind")
    for f in /opt/qt/plugins/$kind/*.so; do
      case $kind/$(basename "$f") in */*-server.so) continue ;; esac # compositor-side buffer integrations
      cp "$f" "$app/usr/plugins/$kind/"
    done
  done
  # Qt plugins: platforms (xcb, wayland, offscreen), Wayland shell integrations, image formats (svg icons), TLS
  # (update checks).
  EXTRA_PLATFORM_PLUGINS="libqwayland.so;libqoffscreen.so" EXTRA_QT_MODULES="waylandclient;svg" \
  NO_STRIP=1 "$tools/linuxdeploy-x86_64.AppImage" --appdir "$app" --executable "$app/usr/bin/snowfall" \
    --desktop-file "$app/usr/share/applications/org.tequrity.snowfall.desktop" \
    --icon-file "$app/usr/share/icons/hicolor/scalable/apps/org.tequrity.snowfall.svg" \
    --custom-apprun "$BUILD/AppRun" --plugin qt "${deps[@]}" \
    --library /usr/lib/x86_64-linux-gnu/libcom_err.so.2 --library /usr/lib/x86_64-linux-gnu/libgpg-error.so.0
  # (on linuxdeploy's exclude list, but the bundled Kerberos and libgcrypt need them and minimal systems lack them)
  # The effect, untouched by linuxdeploy (it links the system KWin and Qt when KWin loads it).
  rm -rf "$BUILD/deb-x"; dpkg-deb -x "$deb" "$BUILD/deb-x"
  mkdir -p "$app/usr/lib/qt6/plugins/kwin"
  cp -a "$BUILD/deb-x/usr/lib/x86_64-linux-gnu/qt6/plugins/kwin/effects" "$app/usr/lib/qt6/plugins/kwin/"
  mkdir -p "$OUT"
  ARCH=x86_64 "$tools/appimagetool-x86_64.AppImage" --no-appstream --runtime-file "$tools/runtime-x86_64" "$app" "$img"
  chmod 755 "$img"
  say "Готово: $img ($(du -h "$img" | cut -f1))"
}

# Inside a package container: `snowfall.sh package deb|rpm|arch|appimage` (called by build_distro).
cmd_package() {
  case ${1:-} in
    deb) compile; [[ -n ${SNOWFALL_SKIP_TESTS:-} ]] || unit_tests; build_deb ;;
    rpm) build_rpm ;; # tests run in the spec's %check
    arch) build_arch ;; # and in the PKGBUILD's check()
    appimage) build_appimage_universal ;;
    *) die "package deb|rpm|arch|appimage" ;;
  esac
}

# Updater end-to-end tests (tests/update-e2e/): the program updates itself from a fake GitHub in the builder
# container of each distribution (the AppImage case in the Debian 13 one).
cmd_test_updates() { # [appimage|debian13|ubuntu26.04|fedora44|tumbleweed|arch…]
  command -v docker >/dev/null || die "потрібен Docker"
  local name image
  local -a names=("$@")
  ((${#names[@]})) || names=(appimage debian13 ubuntu26.04 fedora44 tumbleweed arch)
  for name in "${names[@]}"; do
    image=$name; [[ $name == appimage ]] && image=debian13
    docker image inspect "snowfall-build:$image" >/dev/null 2>&1 || build_image "$image"
  done
  say "Оновлення: наскрізні тести з фальшивим GitHub (${names[*]})"
  "$ROOT/tests/update-e2e/run.sh" "${names[@]}" || die "наскрізні тести оновлення не пройшли"
}

# Clean-container install tests of the packages in builds/ (tests/package/).
cmd_test_packages() { # [name…]
  local name file failed=()
  local -a names=("$@")
  ((${#names[@]})) || mapfile -t names < <(distro_names)
  for name in "${names[@]}"; do
    file="$OUT/$(distro_package "$name")"
    [[ -f $file ]] || { say "$name: немає $(basename "$file") — пропущено (./snowfall.sh build distro $name)"; failed+=("$name"); continue; }
    say "$name: перевірка $(basename "$file") у чистому контейнері"
    if [[ $name == appimage ]]; then
      nice "$ROOT/tests/package/appimage-clean-run.sh" "$file" || failed+=("$name")
    else
      nice "$ROOT/tests/package/clean-install.sh" "$name" "$(distro_field "$name" 3 | sed 's/:base-devel$/:latest/')" "$file" "$VERSION" || failed+=("$name")
    fi
  done
  ((${#failed[@]} == 0)) || die "не пройшли: ${failed[*]}"
  say "Усі перевірки пакетів пройшли"
}

win_fetch() { # [dir] download the pinned Windows tools (into the cache by default), checking sha256; also used by CI
  local entry file url sum dir="${1:-$CACHE/windows}"
  mkdir -p "$dir"
  for entry in "${WIN_DOWNLOADS[@]}"; do
    IFS='|' read -r file url sum <<<"$entry"
    if [[ ! -f "$dir/$file" ]] || ! sha256sum -c --quiet <<<"$sum  $dir/$file" 2>/dev/null; then
      say "Завантаження $file"
      curl -fsSL -o "$dir/$file.part" "$url" || die "не вдалося завантажити $url"
      sha256sum -c --quiet <<<"$sum  $dir/$file.part" || die "$file: контрольна сума не збігається"
      mv "$dir/$file.part" "$dir/$file"
    fi
  done
}

# Windows: build, unit tests and packages in the Windows VM; with "e2e" also the installer/desktop checks.
build_windows() {
  local e2e=${1:-} started
  # shellcheck source=scripts/winvm.sh
  source "$ROOT/scripts/winvm.sh"
  winvm_check
  win_fetch
  say "Віртуальна Windows ($WINVM)"
  started=$(winvm_up)
  local files=() entry
  for entry in "${WIN_DOWNLOADS[@]}"; do files+=("${entry%%|*}"); done
  winvm_put 'C:\snowfall-tools\dl' "$CACHE/windows" "${files[@]}"
  winvm_ps_file "$ROOT/packaging/windows/provision.ps1" "-QtVersion $WIN_QT -InnoVersion $WIN_INNO" | grep -v -e '^#< CLIXML' -e '^<Objs' >&2
  say "Вихідний код у ВМ"
  winvm_ps "if (Test-Path C:\snowfall\src) { Remove-Item -Recurse -Force C:\snowfall\src }; New-Item -ItemType Directory -Force C:\snowfall\src | Out-Null"
  (cd "$ROOT" && git ls-files -co --exclude-standard | tar -c -f - -T -) | winvm_ssh 'tar -x -f - -C C:\snowfall\src'
  local log="$BUILD/windows-build.log" rc=0
  mkdir -p "$BUILD"
  winvm_task 'C:\snowfall\src\packaging\windows\build.ps1' "-QtVersion $WIN_QT" >"$log" 2>&1 || rc=$?
  grep -v -e '^#< CLIXML' -e '^<Objs' "$log" | grep -E '^(==>|.*MB$|.*tests passed|.*FAIL|.*error|.*failed)' >&2 || true
  if ((rc != 0)) || ! grep -q '^BUILD OK' "$log"; then
    winvm_down "$started"
    die "збірка у Windows не вдалась, журнал: $log"
  fi
  mkdir -p "$OUT"
  winvm_run "tar -c -f - -C C:\\snowfall\\out Snowfall-$VERSION-windows-setup.exe Snowfall-$VERSION-windows-portable.zip" | tar -x -f - -C "$OUT"
  if [[ $e2e == e2e ]]; then
    say "Перевірка у Windows: встановлення, сніг на вікні, струшування, команди, видалення, портативна"
    "$ROOT/tests/windows/e2e.sh" "$BUILD/windows-e2e" || { winvm_down "$started"; die "перевірка у Windows не пройшла"; }
    say "Оновлення з опублікованого випуску у Windows: налаштування, автозапуск, відмова старішій версії, портативна"
    "$ROOT/tests/windows/upgrade-release.sh" || { winvm_down "$started"; die "оновлення з опублікованого випуску у Windows не пройшло"; }
  fi
  winvm_down "$started"
  say "Готово: $OUT/Snowfall-$VERSION-windows-setup.exe, $OUT/Snowfall-$VERSION-windows-portable.zip"
}

cmd_build() {
  local what=${1:-linux}
  case $what in
    windows) build_windows; return ;;
    distros) build_distros; return ;;
    distro) [[ -n ${2:-} ]] || die "вкажіть дистрибутив: $(distro_names | tr '\n' ' ')"; build_distro "$2"; return ;;
  esac
  compile
  case $what in
    deb) build_deb ;;
    appimage) build_appimage ;;
    linux) build_deb; build_appimage ;;
    # The universal AppImage from `distros` replaces the host one (same file name).
    all) build_deb; build_appimage; build_distros; build_windows ;;
    *) die "невідомий тип збірки: $what (linux|deb|appimage|distros|distro <назва>|windows|all)" ;;
  esac
}

# The release gate: everything that must be green before a tag. Unlike CI it never retries — every end-to-end suite
# runs SNOWFALL_RELEASE_RUNS times (default 5) and one failure fails the gate, so timing bugs can't hide behind
# "flaky". Long: about an hour and a half; needs Docker, /dev/kvm, the Windows VM and the host GPU (nested KWin only).
# SNOWFALL_RELEASE_SKIP="windows perf-gpu …" leaves steps out (they are listed as skipped at the end).
cmd_test_release() {
  local runs=${SNOWFALL_RELEASE_RUNS:-5} failed=() skipped=() i t
  step() { # step <name> <command…>
    local name=$1; shift
    if [[ " ${SNOWFALL_RELEASE_SKIP:-} " == *" $name "* ]]; then skipped+=("$name"); return; fi
    say "[release] $name"
    # Not `if ("$@")`: inside a condition bash ignores `set -e`, so only the step's last command would count (a
    # failed test in the middle of a step went unnoticed). The subshell runs with errexit on, outside a condition.
    local rc=0
    set +e
    (set -e; "$@")
    rc=$?
    set -e
    if ((rc == 0)); then say "[release] $name: OK"; else failed+=("$name"); printf '\033[1;31m[release] %s: FAILED\033[0m\n' "$name" >&2; fi
  }
  hygiene() {
    local bad
    bad=$(git -C "$ROOT" ls-files | grep -E '^(secrets/|\.claude/|AGENTS\.md$|CLAUDE\.md$|HANDOFF\.md$|concept\.md$|docs/decisions\.md$|builds/)|\.(pem|key|p12|jks|keystore)$' || true)
    [[ -z $bad ]] || { echo "tracked files that must stay local: $bad" >&2; return 1; }
    # Words that must not appear in public files (other projects' names, personal data): one per line in a local file
    # outside the repository, so the list itself is never published.
    local words=${SNOWFALL_FORBIDDEN_WORDS:-$HOME/.runtime/snowfall/forbidden-words}
    if [[ -s $words ]]; then
      bad=$(git -C "$ROOT" grep -il -F -f "$words" HEAD -- . || true)
      [[ -z $bad ]] || { echo "forbidden words in: $bad" >&2; return 1; }
    else
      echo "note: no $words, the forbidden-words check is skipped" >&2
    fi
    git -C "$ROOT" diff --quiet HEAD || { echo "uncommitted changes: the gate checks what will be tagged" >&2; return 1; }
    grep -q "^## \[$VERSION\]" "$ROOT/CHANGELOG.md" || { echo "CHANGELOG.md has no $VERSION section" >&2; return 1; }
    ! grep -q 'TODO' <(sed -n "/^## \[$VERSION\]/,/^## \[/p" "$ROOT/CHANGELOG.md") || { echo "CHANGELOG $VERSION has a TODO" >&2; return 1; }
  }
  translations() { cmd_translations; }
  repeat() { for ((i = 1; i <= runs; i++)); do say "  run $i/$runs: $*"; "$@" || return 1; done; }
  overlay_all() { local t; for t in x11 sway kwin multimon-x11 multimon-sway multimon-kwin hyprland; do repeat "$ROOT/tests/overlay/run.sh" "$t" || return 1; done; }
  sources_all() { repeat "$ROOT/tests/sources/container.sh" all; }
  # Test-only code must never reach a package: the updater e2e build trusts a key from the environment.
  no_test_build() {
    local f hit=0
    for f in "$ROOT"/builds/*"$VERSION"*; do
      [[ -f $f ]] || continue
      case $f in
        *.deb) dpkg-deb --fsys-tarfile "$f" | tar -xO ./usr/bin/snowfall 2>/dev/null ;;
        *.AppImage) cat "$f" ;;
        *.rpm) rpm2cpio "$f" 2>/dev/null | cpio -i --to-stdout ./usr/bin/snowfall 2>/dev/null ;;
        *.pkg.tar.zst) tar --zstd -xOf "$f" usr/bin/snowfall 2>/dev/null ;;
        *.zip) unzip -p "$f" '*/snowfall.exe' 2>/dev/null ;;
        *.exe) cat "$f" ;;
        *) continue ;;
      esac | grep -aq 'SNOWFALL_TEST_RELEASE_KEY' && { echo "test build inside $f" >&2; hit=1; }
    done
    return $hit
  }
  step hygiene hygiene
  step translations translations
  step unit cmd_test
  step nested cmd_test --nested
  step soak cmd_test soak
  step overlay overlay_all
  step sources sources_all
  step updates cmd_test updates
  step perf-cpu cmd_test perf cpu
  step perf-gpu cmd_test perf gpu
  step perf-gpu-fireflies env SNOWFALL_PERF_LOOK=fireflies "$ROOT/tests/perf/overlay-gpu.sh" gpu
  step build cmd_build all
  step no-test-build no_test_build
  step packages cmd_test packages
  step windows cmd_test windows
  ((${#skipped[@]})) && say "[release] skipped: ${skipped[*]}"
  if ((${#failed[@]})); then die "release gate FAILED: ${failed[*]}"; fi
  say "[release] all green for $VERSION"
}

cmd_test() {
  if [[ ${1:-} == windows ]]; then build_windows e2e; return; fi
  if [[ ${1:-} == release ]]; then cmd_test_release; return; fi
  if [[ ${1:-} == packages ]]; then shift; cmd_test_packages "$@"; return; fi
  if [[ ${1:-} == updates ]]; then shift; cmd_test_updates "$@"; return; fi
  if [[ ${1:-} == soak ]]; then
    compile
    say "Довгі тести фізики (ctest -C soak -L soak)"
    (cd "$BUILD" && ctest -C soak -L soak --output-on-failure)
    return
  fi
  if [[ ${1:-} == perf ]]; then
    shift
    [[ ${1:-} == cpu ]] || compile
    say "Швидкодія рушія-оверлею (${1:-gpu})"
    SNOWFALL_BUILD_DIR="$BUILD" "$ROOT/tests/perf/overlay-gpu.sh" "$@" || die "швидкодія рушія-оверлею поза межами"
    return
  fi
  if [[ ${1:-} == --overlay ]]; then
    shift
    say "Рушій-оверлей: наскрізні тести в контейнері (Xvfb + xfwm4, безголовий Sway, KWin --virtual, кілька моніторів, Hyprland у QEMU)"
    "$ROOT/tests/overlay/run.sh" "$@" || die "тести рушія-оверлею не пройшли"
    return
  fi
  compile
  say "Юніт-тести"
  (cd "$BUILD" && ctest --output-on-failure)
  if [[ ${1:-} == --nested ]]; then
    say "Смоук-тест у вкладеному KWin"
    "$ROOT/tests/nested/smoke.sh" "$BUILD" "$BUILD/smoke"
    say "Оновлення ефекту без перелогіну (вкладений KWin)"
    "$ROOT/tests/nested/hot-reload.sh" "$BUILD" "$BUILD/hot-reload"
    say "Колір, світіння і світлячки в ефекті (вкладений KWin)"
    "$ROOT/tests/nested/effects.sh" "$BUILD" "$BUILD/effects"
  fi
}

cmd_dev() {
  compile
  say "Вкладений KWin (закрийте його вікно, щоб завершити)"
  local work="$BUILD/dev-session"
  "$ROOT/tests/nested/run-nested.sh" "$BUILD" "$work" -- bash -c "
    python3 '$ROOT/tests/nested/testwindow.py' 'Вікно 1' 640 360 & sleep 1
    python3 '$ROOT/tests/nested/testwindow.py' 'Вікно 2' 480 300 &
    XDG_CONFIG_HOME='$work/config' '$BUILD/bin/snowfall' &
    wait \$NESTED_KWIN_PID"
}

cmd_screenshots() {
  compile
  say "Скріни вікна налаштувань (у вкладеному KWin, щоб ефект був увімкнений)"
  local work="$BUILD/shots"
  rm -rf "$work"
  "$ROOT/tests/nested/run-nested.sh" "$BUILD" "$work" --virtual -- bash -c "
    for i in \$(seq 150); do [[ \$(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall 2>/dev/null) == true ]] && break; sleep 0.2; done
    [[ \$(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall) == true ]] || qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect snowfall >/dev/null
    XDG_CONFIG_HOME='$BUILD/test-config' SNOWFALL_UPDATE_URL=http://127.0.0.1:9/none QT_QPA_PLATFORM=offscreen SNOWFALL_SCREENSHOT_DIR='$ROOT/docs/guides/img' '$BUILD/tests/test_settingswindow' screenshots >/dev/null"
  say "Скріни снігу на вікнах (вкладений KWin у вікні)"
  "$ROOT/tests/nested/smoke.sh" "$BUILD" "$BUILD/smoke"
  cp "$BUILD/smoke/accumulated.png" "$ROOT/docs/guides/img/drifts.png"
  cp "$BUILD/smoke/shaken.png" "$ROOT/docs/guides/img/shaken.png"
  say "Скрін світлячків (вкладений KWin у вікні)"
  "$ROOT/tests/nested/effects.sh" "$BUILD" "$BUILD/effects"
  cp "$BUILD/effects/fireflies.png" "$ROOT/docs/guides/img/fireflies.png"
  say "Готово: docs/guides/img/"
}

cmd_release() {
  local v=${1:-}
  [[ $v =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "вкажіть версію у форматі X.Y.Z"
  echo "$v" > "$ROOT/VERSION"
  sed -i "s/\"Version\": \"[0-9.]*\"/\"Version\": \"$v\"/" "$ROOT/plasmoid/org.tequrity.snowfall/metadata.json"
  sed -i -e "s/^pkgver=.*/pkgver=$v/" -e "s/^pkgrel=.*/pkgrel=1/" "$ROOT/packaging/arch/PKGBUILD"
  if ! grep -q "^## \[$v\]" "$ROOT/CHANGELOG.md"; then
    sed -i "0,/^## /s//## [$v] — $(date +%F)\n\n- TODO: describe the changes\n\n## /" "$ROOT/CHANGELOG.md"
  fi
  VERSION=$v
  cmd_test
  cmd_build all
  say "Версія $v. Заповніть розділ у CHANGELOG.md."
}

# Signs <dir>/SHA256SUMS with the offline release key: <dir>/SHA256SUMS.sig = base64 (one line) of the raw Ed25519
# signature (RFC 8032) over the exact bytes of SHA256SUMS. The app installs a package only if this verifies with a key
# built into it (src/app/releasesignature.cpp). Key handling: docs/dev/release-signing.md.
# SNOWFALL_SIGNING_KEY points to another key (tests: a throwaway key; it is then not checked against the app's list).
sign_release_sums() {
  local dir=${1:?каталог із SHA256SUMS} key=${SNOWFALL_SIGNING_KEY:-$ROOT/secrets/release-signing-ed25519.pem} pub raw
  [[ -f "$dir/SHA256SUMS" ]] || die "нема $dir/SHA256SUMS"
  [[ -f $key ]] || die "нема ключа підпису $key — відновіть його з офлайн-копії (docs/dev/release-signing.md); без підпису застосунок не встановить оновлення"
  command -v openssl >/dev/null || die "потрібен openssl"
  openssl pkeyutl -sign -rawin -inkey "$key" -in "$dir/SHA256SUMS" | base64 -w0 > "$dir/SHA256SUMS.sig" \
    || die "не вдалося підписати SHA256SUMS"
  [[ $(base64 -d "$dir/SHA256SUMS.sig" | wc -c) -eq 64 ]] || die "підпис має бути 64 байти"
  pub=$(mktemp); raw=$(mktemp)
  openssl pkey -in "$key" -pubout -out "$pub" 2>/dev/null || { rm -f "$pub" "$raw"; die "не вдалося отримати відкритий ключ із $key"; }
  base64 -d "$dir/SHA256SUMS.sig" > "$raw"
  if ! openssl pkeyutl -verify -rawin -pubin -inkey "$pub" -in "$dir/SHA256SUMS" -sigfile "$raw" >/dev/null 2>&1; then
    rm -f "$pub" "$raw" "$dir/SHA256SUMS.sig"; die "підпис SHA256SUMS не перевіряється"
  fi
  if [[ -z ${SNOWFALL_SIGNING_KEY:-} ]]; then
    local b64
    b64=$(openssl pkey -in "$pub" -pubin -outform DER 2>/dev/null | tail -c 32 | base64 -w0)
    grep -qF "\"$b64\"" "$ROOT/src/app/releasesignature.cpp" \
      || { rm -f "$pub" "$raw" "$dir/SHA256SUMS.sig"; die "ключ $b64 не входить до довірених у src/app/releasesignature.cpp"; }
  fi
  rm -f "$pub" "$raw"
  say "Підписано: $dir/SHA256SUMS.sig"
}

# Everything a GitHub release needs, in builds/release-<version>/: every package, SHA256SUMS (the in-app updater
# refuses packages without a matching sum), its signature SHA256SUMS.sig (sign_release_sums, offline key), and the release notes
# taken from CHANGELOG.md. `release-files ci [run id]` takes the packages from the release workflow run of the tag
# v<version> on GitHub (`gh` logged in) instead of builds/.
release_packages() {
  local name
  for name in $(distro_names); do distro_package "$name"; done
  echo "Snowfall-${VERSION}-windows-setup.exe" "Snowfall-${VERSION}-windows-portable.zip" | tr ' ' '\n'
}

fetch_ci_artifacts() { # $1 = destination, $2 = run id (default: the newest successful release run of the tag)
  local dest=$1 run=${2:-} repo=${SNOWFALL_REPO:-tequrity/Snowfall} tag="v$VERSION" sha tmp f
  command -v gh >/dev/null || die "потрібен GitHub CLI (gh), увійдіть: gh auth login"
  if [[ -z $run ]]; then
    run=$(gh run list -R "$repo" --workflow release.yml --branch "$tag" --status success --limit 1 \
      --json databaseId --jq '.[0].databaseId // empty')
    [[ -n $run ]] || die "немає успішного запуску release.yml для $tag у $repo (вкажіть номер: release-files ci <run id>)"
  fi
  sha=$(gh run view "$run" -R "$repo" --json headSha --jq .headSha)
  if git -C "$ROOT" rev-parse -q --verify "$tag^{commit}" >/dev/null; then
    if [[ $sha != "$(git -C "$ROOT" rev-parse "$tag^{commit}")" ]]; then
      # A run picked by number (e.g. a test run from a branch) is allowed, with a warning; the automatic pick is not.
      [[ -n ${2:-} ]] || die "запуск $run зібрано з $sha, а $tag — інший коміт"
      say "Увага: запуск $run зібрано з ${sha:0:12}, а не з $tag"
    fi
  else
    say "Тегу $tag тут немає — не перевірено, що запуск $run зібрано з нього (коміт $sha)"
  fi
  say "Артефакти запуску $run ($repo, коміт ${sha:0:12})"
  tmp=$(mktemp -d)
  gh run download "$run" -R "$repo" -D "$tmp" >/dev/null || { rm -rf "$tmp"; die "не вдалося завантажити артефакти запуску $run"; }
  for f in $(release_packages); do
    local found
    found=$(find "$tmp" -type f -name "$f" -print -quit)
    [[ -n $found ]] || { rm -rf "$tmp"; die "у запуску $run немає $f"; }
    cp "$found" "$dest/"
  done
  rm -rf "$tmp"
}

cmd_release_files() {
  local v=$VERSION out="$ROOT/builds/release-$VERSION" f
  local -a files
  mapfile -t files < <(release_packages)
  rm -rf "$out"; mkdir -p "$out"
  if [[ ${1:-} == ci ]]; then
    fetch_ci_artifacts "$out" "${2:-}"
  else
    for f in "${files[@]}"; do [[ -f "$ROOT/builds/$f" ]] || die "нема builds/$f — спершу ./snowfall.sh build all (або release-files ci)"; done
    for f in "${files[@]}"; do cp "$ROOT/builds/$f" "$out/"; done
  fi
  (cd "$out" && sha256sum "${files[@]}" > SHA256SUMS)
  sign_release_sums "$out"
  awk -v v="$v" '$0 ~ "^## \\[" v "\\]" {on=1; next} on && /^## / {exit} on' "$ROOT/CHANGELOG.md" > "$out/changes.md"
  [[ -s "$out/changes.md" ]] || die "у CHANGELOG.md немає розділу [$v]"
  { sed "s/@VERSION@/$v/g" "$ROOT/packaging/release-notes-head.md"; echo; echo "## What's new"; cat "$out/changes.md"; } > "$out/RELEASE_NOTES.md"
  rm "$out/changes.md"
  say "Готово: $out"
  ls -1 "$out" >&2
}

# Interface texts are written in English in the code; translations/snowfall_uk.ts holds the Ukrainian ones.
cmd_translations() {
  local bin=/usr/lib/qt6/bin ts="$ROOT/translations/snowfall_uk.ts" left
  [[ -x $bin/lupdate ]] || die "немає lupdate: sudo apt install qt6-l10n-tools"
  "$bin/lupdate" -locations none -no-obsolete -source-language en -target-language uk \
    "$ROOT/src/app" "$ROOT/src/windows" "$ROOT/src/core" "$ROOT/src/linux" -ts "$ts"
  left=$(grep -c 'type="unfinished"' "$ts" || true)
  ((left == 0)) || die "неперекладених рядків: $left — перекладіть їх у $ts (Qt Linguist або вручну)"
  say "Усі рядки перекладено"
}

menu() {
  usage
  read -rp "Команда: " c a
  main "$c" ${a:+"$a"}
}

main() {
  local cmd=${1:-}
  shift || true
  case $cmd in
    build) cmd_build "$@" ;;
    dev) cmd_dev ;;
    test) cmd_test "$@" ;;
    screenshots) cmd_screenshots ;;
    translations) cmd_translations ;;
    release-files) cmd_release_files "$@" ;;
    release) cmd_release "$@" ;;
    package) cmd_package "$@" ;;
    fetch-windows-tools) win_fetch "$@" ;;
    help | -h | --help) usage ;;
    "") menu ;;
    *) usage; exit 64 ;;
  esac
}

# Sourced (tests/package/sign-roundtrip.sh uses sign_release_sums): define the functions only.
[[ ${BASH_SOURCE[0]} != "$0" ]] || main "$@"
