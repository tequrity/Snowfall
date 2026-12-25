#!/usr/bin/env bash
# Snowfall — build, test and package script. Run without arguments for a menu, `./snowfall.sh help` for the list.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
BUILD="$ROOT/build"
OUT="$ROOT/builds"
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
[[ -n ${NO_COLOR:-} || ! -t 2 ]] && say() { printf '==> %s\n' "$*" >&2; }

usage() {
  cat <<EOF
Снігопад $VERSION — скрипт збірки

  ./snowfall.sh build [linux|deb|appimage|windows|all]
                                          зібрати в builds/: linux — .deb і AppImage (типово),
                                          windows — інсталятор .exe і портативний .zip (у віртуальній Windows),
                                          all — усе
  ./snowfall.sh dev                       вкладений KWin у вікні з ефектом із build/ + вікно налаштувань
  ./snowfall.sh test [--nested|--overlay|windows]
                                          юніт-тести; --nested — ще й смоук-тест у вкладеному KWin;
                                          --overlay [x11|sway|kwin] — рушій-оверлей у контейнері (Docker);
                                          windows — збірка, тести й перевірка інсталятора у віртуальній Windows
  ./snowfall.sh screenshots               перезняти скріни для README і посібника (docs/guides/img, англійською)
  ./snowfall.sh translations              оновити translations/snowfall_uk.ts з коду й перевірити, що все перекладено
  ./snowfall.sh release <версія>          підняти версію, додати розділ у CHANGELOG.md, зібрати все
  ./snowfall.sh release-files             зібрати для публікації на GitHub: пакети, SHA256SUMS, RELEASE_NOTES.md
  ./snowfall.sh help                      ця довідка

Ваша сесія KDE не зачіпається: dev і тести працюють у вкладеному KWin.
Windows-версія збирається у віртуальній Windows (libvirt, без root); вона вмикається лише на час збірки.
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

win_fetch() { # download the pinned Windows tools into the cache, checking sha256
  local entry file url sum dir="$CACHE/windows"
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
  fi
  winvm_down "$started"
  say "Готово: $OUT/Snowfall-$VERSION-windows-setup.exe, $OUT/Snowfall-$VERSION-windows-portable.zip"
}

cmd_build() {
  local what=${1:-linux}
  if [[ $what == windows ]]; then build_windows; return; fi
  compile
  case $what in
    deb) build_deb ;;
    appimage) build_appimage ;;
    linux) build_deb; build_appimage ;;
    all) build_deb; build_appimage; build_windows ;;
    *) die "невідомий тип збірки: $what (linux|deb|appimage|windows|all)" ;;
  esac
}

cmd_test() {
  if [[ ${1:-} == windows ]]; then build_windows e2e; return; fi
  if [[ ${1:-} == --overlay ]]; then
    shift
    say "Рушій-оверлей: наскрізні тести в контейнері (Xvfb + xfwm4, безголовий Sway, KWin --virtual)"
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

# Everything a GitHub release needs, in builds/release-<version>/: the four packages, SHA256SUMS (the in-app
# updater refuses packages without a matching sum), its signature SHA256SUMS.sig and the release notes taken from CHANGELOG.md.
cmd_release_files() {
  local v=$VERSION out="$ROOT/builds/release-$VERSION" f
  local files=("snowfall_${v}_amd64.deb" "Snowfall-${v}-x86_64.AppImage" "Snowfall-${v}-windows-setup.exe" "Snowfall-${v}-windows-portable.zip")
  for f in "${files[@]}"; do [[ -f "$ROOT/builds/$f" ]] || die "нема builds/$f — спершу ./snowfall.sh build all"; done
  rm -rf "$out"; mkdir -p "$out"
  for f in "${files[@]}"; do cp "$ROOT/builds/$f" "$out/"; done
  (cd "$out" && sha256sum "${files[@]}" > SHA256SUMS)
  sign_release_sums "$out"
  awk -v v="$v" '$0 ~ "^## \\[" v "\\]" {on=1; next} on && /^## / {exit} on' "$ROOT/CHANGELOG.md" > "$out/changes.md"
  [[ -s "$out/changes.md" ]] || die "у CHANGELOG.md немає розділу [$v]"
  { cat "$ROOT/packaging/release-notes-head.md" | sed "s/@VERSION@/$v/g"; echo; echo "## What's new"; cat "$out/changes.md"; } > "$out/RELEASE_NOTES.md"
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
    release-files) cmd_release_files ;;
    release) cmd_release "$@" ;;
    help | -h | --help) usage ;;
    "") menu ;;
    *) usage; exit 64 ;;
  esac
}

# Sourced (tests/package/sign-roundtrip.sh uses sign_release_sums): define the functions only.
[[ ${BASH_SOURCE[0]} != "$0" ]] || main "$@"
