#!/usr/bin/env bash
# Snowfall — build, test and package script. Run without arguments for a menu, `./snowfall.sh help` for the list.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")" && pwd)
BUILD="$ROOT/build"
OUT="$ROOT/builds"
VERSION=$(tr -d '[:space:]' < "$ROOT/VERSION")
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/snowfall-build"
# Pinned AppImage runtime (https://github.com/AppImage/type2-runtime/releases/tag/20251108)
RUNTIME_URL="https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
RUNTIME_SHA256="2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"

say() { printf '\033[1;34m==>\033[0m %s\n' "$*" >&2; }
die() { printf '\033[1;31mПомилка:\033[0m %s\n' "$*" >&2; exit 1; }
[[ -n ${NO_COLOR:-} || ! -t 2 ]] && say() { printf '==> %s\n' "$*" >&2; }

usage() {
  cat <<EOF
Снігопад $VERSION — скрипт збірки

  ./snowfall.sh build [deb|appimage|all]  зібрати пакет .deb і/або AppImage у builds/ (типово all)
  ./snowfall.sh dev                       вкладений KWin у вікні з ефектом із build/ + вікно налаштувань
  ./snowfall.sh test [--nested]           юніт-тести; --nested — ще й смоук-тест у вкладеному KWin
  ./snowfall.sh screenshots               перезняти скріни для README і посібника (docs/guides/img)
  ./snowfall.sh release <версія>          підняти версію, додати розділ у CHANGELOG.md, зібрати все
  ./snowfall.sh help                      ця довідка

Ваша сесія KDE не зачіпається: dev і тести працюють у вкладеному KWin.
EOF
}

compile() {
  local type=${1:-RelWithDebInfo}
  cmake -S "$ROOT" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE="$type" -DCMAKE_INSTALL_PREFIX=/usr >/dev/null
  cmake --build "$BUILD" -j"$(nproc)"
}

kwin_version() { dpkg-query -W -f='${Version}' kwin-wayland 2>/dev/null || die "kwin-wayland не встановлено"; }

stage() { # $1 = destdir
  rm -rf "$1"
  DESTDIR="$1" cmake --install "$BUILD" --strip >/dev/null
}

build_deb() {
  say "Пакет .deb"
  local st="$BUILD/deb-root" arch upstream next
  stage "$st"
  arch=$(dpkg --print-architecture)
  # The effect is bound to the exact KWin plugin ABI it was built against.
  upstream=$(grep -oP 'KWIN_PLUGIN_VERSION_STRING "\K[^"]+' /usr/include/kwin/config-kwin.h)
  next=$(awk -F. '{printf "%d.%d.%d", $1, $2, $3+1}' <<<"$upstream")
  mkdir -p "$st/DEBIAN" "$st/usr/share/doc/snowfall"
  cp "$ROOT/CHANGELOG.md" "$st/usr/share/doc/snowfall/"
  local shlibs
  shlibs=$(cd "$BUILD" && mkdir -p shlibs/debian && printf 'Source: snowfall\n\nPackage: snowfall\nArchitecture: any\n' > shlibs/debian/control \
    && cd shlibs && dpkg-shlibdeps -O "$st/usr/bin/snowfall" "$(find "$st" -name snowfall.so)" "$(find "$st" -name 'libsnowfall-effect-*.so')" 2>/dev/null | sed 's/^shlibs:Depends=//')
  cat > "$st/DEBIAN/control" <<EOF
Package: snowfall
Version: $VERSION
Architecture: $arch
Maintainer: tequrity <185070398+tequrity@users.noreply.github.com>
Depends: ${shlibs}, kwin-wayland (>= 4:${upstream}), kwin-wayland (<< 4:${next}~), qml6-module-org-kde-kirigami, qml6-module-org-kde-plasma-plasma5support, plasma-workspace
Section: x11
Priority: optional
Description: Snow on the KDE Plasma desktop that piles up on windows
 A KWin effect: snowflakes fall over the desktop, settle into drifts on
 window tops and on the panel, and are shaken off when a window is moved
 briskly. Includes a settings app (Ukrainian UI) and a panel button.
EOF
  cat > "$st/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if [ "$1" = configure ] && [ -n "$2" ]; then
  echo "Снігопад оновлено. Щоб нова версія ефекту запрацювала зараз: snowfall restart (або «Перезапустити» в меню кнопки ❄)."
fi
exit 0
EOF
  chmod 755 "$st/DEBIAN/postinst"
  mkdir -p "$OUT"
  local deb="$OUT/snowfall_${VERSION}_${arch}.deb"
  dpkg-deb --root-owner-group --build "$st" "$deb" >/dev/null
  say "Готово: $deb"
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

cmd_build() {
  local what=${1:-all}
  compile
  case $what in
    deb) build_deb ;;
    appimage) build_appimage ;;
    all) build_deb; build_appimage ;;
    *) die "невідомий тип збірки: $what (deb|appimage|all)" ;;
  esac
}

cmd_test() {
  compile
  say "Юніт-тести"
  (cd "$BUILD" && ctest --output-on-failure)
  if [[ ${1:-} == --nested ]]; then
    say "Смоук-тест у вкладеному KWin"
    "$ROOT/tests/nested/smoke.sh" "$BUILD" "$BUILD/smoke"
    say "Оновлення ефекту без перелогіну (вкладений KWin)"
    "$ROOT/tests/nested/hot-reload.sh" "$BUILD" "$BUILD/hot-reload"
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
    for i in \$(seq 50); do [[ \$(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall 2>/dev/null) == true ]] && break; sleep 0.2; done
    XDG_CONFIG_HOME='$BUILD/test-config' QT_QPA_PLATFORM=offscreen SNOWFALL_SCREENSHOT_DIR='$ROOT/docs/guides/img' '$BUILD/tests/test_settingswindow' screenshots >/dev/null"
  say "Скріни снігу на вікнах (вкладений KWin у вікні)"
  "$ROOT/tests/nested/smoke.sh" "$BUILD" "$BUILD/smoke"
  cp "$BUILD/smoke/accumulated.png" "$ROOT/docs/guides/img/drifts.png"
  cp "$BUILD/smoke/shaken.png" "$ROOT/docs/guides/img/shaken.png"
  say "Готово: docs/guides/img/"
}

cmd_release() {
  local v=${1:-}
  [[ $v =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "вкажіть версію у форматі X.Y.Z"
  echo "$v" > "$ROOT/VERSION"
  sed -i "s/\"Version\": \"[0-9.]*\"/\"Version\": \"$v\"/" "$ROOT/plasmoid/org.tequrity.snowfall/metadata.json"
  if ! grep -q "^## \[$v\]" "$ROOT/CHANGELOG.md"; then
    sed -i "0,/^## /s//## [$v] — $(date +%F)\n\n- TODO: describe the changes\n\n## /" "$ROOT/CHANGELOG.md"
  fi
  VERSION=$v
  cmd_test
  cmd_build all
  say "Версія $v. Заповніть розділ у CHANGELOG.md."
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
    release) cmd_release "$@" ;;
    help | -h | --help) usage ;;
    "") menu ;;
    *) usage; exit 64 ;;
  esac
}

main "$@"
