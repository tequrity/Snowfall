#!/usr/bin/env bash
# Runs inside the clean container (see clean-install.sh). Env: NAME, VERSION, PKG; PREV + PREV_VERSION (an older
# package to upgrade from; optional); SNOWFALL_NO_RENDER=1 skips the render smoke test.
set -euo pipefail
ok() { echo "ok: $*"; }
fail() { echo "FAIL: $*"; exit 1; }
export LANG=C.UTF-8 HOME=/root
source /render-smoke.sh
case $NAME in
  debian* | ubuntu*)
    export DEBIAN_FRONTEND=noninteractive
    family=debian
    plugins=/usr/lib/x86_64-linux-gnu/qt6/plugins
    rm -f /etc/apt/apt.conf.d/docker-clean # keep downloads in the cache volume (clean-install.sh)
    refresh() { apt-get update -qq; }
    install() { apt-get install -y -qq "$1"; }
    reinstall() { apt-get install -y -qq --reinstall "$1"; }
    remove() { apt-get remove -y -qq snowfall; }
    files() { dpkg -L snowfall; } ;;
  fedora*)
    family=fedora
    plugins=/usr/lib64/qt6/plugins
    refresh() { :; }
    echo keepcache=True >> /etc/dnf/dnf.conf
    install() { dnf -y -q install "$1"; }
    reinstall() { dnf -y -q reinstall "$1"; }
    remove() { dnf -y -q remove snowfall; }
    files() { rpm -ql snowfall; } ;;
  tumbleweed)
    family=tumbleweed
    plugins=/usr/lib64/qt6/plugins
    refresh() { zypper --non-interactive -q modifyrepo --all --keep-packages && zypper --non-interactive -q refresh; }
    install() { zypper --non-interactive -q install --allow-unsigned-rpm "$1"; }
    reinstall() { zypper --non-interactive -q install --force --allow-unsigned-rpm "$1"; }
    remove() { zypper --non-interactive -q remove snowfall; }
    files() { rpm -ql snowfall; } ;;
  arch)
    family=arch
    plugins=/usr/lib/qt6/plugins
    refresh() { pacman -Sy --noconfirm >/dev/null; }
    install() { pacman -U --noconfirm "$1"; }
    reinstall() { pacman -U --noconfirm "$1"; }
    remove() { pacman -R --noconfirm snowfall; }
    files() { pacman -Qlq snowfall; } ;;
  *) fail "unknown distro $NAME" ;;
esac
installed_version() { snowfall --version | awk '{print $2}'; }

# What a person who used the older version has in the home folder: settings changed from the defaults (as the
# settings window writes them) and "Start at login" switched on (the entry Autostart::setEnabled writes).
rc=$HOME/.config/snowfallrc autostart=$HOME/.config/autostart/org.tequrity.snowfall.desktop
seed_user_data() {
  mkdir -p "$(dirname "$autostart")"
  printf '[General]\nConfigVersion=1\nDensity=300\nFlakeSize=1.6\nFallSpeed=2\nAccumulation=4\nMeltRate=0\nTheme=2\nLanguage=2\nCheckUpdates=false\nAutoInstallUpdates=false\n' > "$rc"
  printf '[Desktop Entry]\nType=Application\nName=Snowfall\nComment=Snow on the desktop\nExec=/usr/bin/snowfall daemon --background\nIcon=org.tequrity.snowfall\nTerminal=false\nNoDisplay=true\nX-GNOME-Autostart-enabled=true\nX-KDE-autostart-phase=2\n' > "$autostart"
  sha256sum "$rc" "$autostart" > /tmp/user-data.sha256
}
user_data_unchanged() { # <when>
  sha256sum -c --quiet /tmp/user-data.sha256 >/dev/null 2>&1 || fail "$1: the person's settings or autostart entry changed or vanished"
  ok "$1: settings (~/.config/snowfallrc) and the autostart entry untouched"
}
# After the program itself ran: it may add keys (Enabled=…), but the person's values stay.
user_values_kept() { # <when>
  local kv
  for kv in Density=300 FlakeSize=1.6 Language=2 Theme=2 CheckUpdates=false; do
    grep -qx "$kv" "$rc" || fail "$1: $kv lost from snowfallrc: $(tr '\n' ' ' < "$rc")"
  done
  [[ -f $autostart ]] && grep -q '^Exec=/usr/bin/snowfall daemon --background$' "$autostart" || fail "$1: autostart entry lost"
  ok "$1: the person's settings and autostart entry kept"
}

refresh >/tmp/pm.log 2>&1 || { tail -20 /tmp/pm.log; fail "package index"; }
if [[ -n ${PREV:-} ]]; then
  install "$PREV" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "install of the previous version $(basename "$PREV")"; }
  [[ $(installed_version) == "$PREV_VERSION" ]] || fail "previous package says $(installed_version), expected $PREV_VERSION"
  seed_user_data
  install "$PKG" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "upgrade from $PREV_VERSION"; }
  [[ $(installed_version) == "$VERSION" ]] || fail "after the upgrade snowfall --version says $(installed_version), expected $VERSION"
  ok "upgraded $PREV_VERSION -> $VERSION"
  user_data_unchanged "upgrade"
  grep -q '^Exec=/usr/bin/snowfall ' "$autostart" && [[ -x /usr/bin/snowfall ]] || fail "the autostart entry points to a missing program"
  ok "upgrade: the autostart entry still starts the installed program"
else
  install "$PKG" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "install"; }
  ok "installed with dependencies"
  seed_user_data
fi

mapfile -t list < <(files | sed 's|/$||')
listed=$(printf '%s\n' "${list[@]}")
have() { grep -qx "$1" <<<"$listed"; }
have /usr/bin/snowfall || fail "/usr/bin/snowfall not in the package"
have /usr/share/applications/org.tequrity.snowfall.desktop && ok "desktop file"
have /usr/share/plasma/plasmoids/org.tequrity.snowfall/metadata.json && ok "panel widget"
grep -q '"License": "MIT"' /usr/share/plasma/plasmoids/org.tequrity.snowfall/metadata.json || fail "widget metadata licence is not MIT"
have /usr/share/doc/snowfall/LICENSE && have /usr/share/doc/snowfall/LICENSE-Monocypher.md && ok "licence texts (MIT, Monocypher)"
if [[ $family == debian ]]; then
  grep -q '^License: MIT' /usr/share/doc/snowfall/copyright && ok "Debian copyright file" || fail "no /usr/share/doc/snowfall/copyright"
fi
have /usr/share/snowfall/kwin-windows.js || fail "KWin window script missing (share/snowfall/kwin-windows.js)"
ok "KWin window script"
have /usr/share/gnome-shell/extensions/snowfall@tequrity.github.io/metadata.json || fail "GNOME Shell extension missing"
ok "GNOME Shell extension"
if grep -q '^/etc/xdg/autostart/' <<<"$listed"; then fail "system-wide autostart entry (must be per user)"; fi
ok "no system-wide autostart"
if grep -q '/kwin/effects/plugins/snowfall\.so$' <<<"$listed"; then
  have "$plugins/kwin/effects/plugins/snowfall.so" || fail "effect outside the system Qt plugin dir $plugins"
  ok "KWin effect in $plugins"
else
  echo "note: no KWin effect in this package (overlay engine only)"
fi

# Run-time pieces the overlay loads by name, so no dependency scanner sees them: they must come with the package's
# dependencies (Depends/Recommends/weak deps as the package manager installs them by default).
for f in platforms/libqxcb.so platforms/libqwayland.so wayland-shell-integration/liblayer-shell.so \
         wayland-graphics-integration-client/libqt-plugin-wayland-egl.so; do
  if [[ ! -e $plugins/$f ]]; then
    [[ $f == platforms/libqwayland.so && -e $plugins/platforms/libqwayland-generic.so ]] && continue # Qt < 6.7
    fail "Qt plugin $plugins/$f missing after installing the package"
  fi
done
missing=$(for f in /usr/bin/snowfall "$plugins"/platforms/libq{xcb,wayland,wayland-generic}.so \
          "$plugins"/wayland-shell-integration/liblayer-shell.so; do [[ -e $f ]] && ldd "$f"; done | grep 'not found' | sort -u || true)
[[ -z $missing ]] || fail "libraries missing: $missing"
ok "Qt xcb/wayland platform plugins, layer-shell and wayland-egl integration present, no library missing"

v=$(snowfall --version) || fail "snowfall --version"
[[ $v == *"$VERSION"* ]] || fail "snowfall --version says '$v', expected $VERSION"
ok "snowfall --version: $v"
QT_QPA_PLATFORM=offscreen snowfall help >/dev/null || fail "snowfall help"
ok "snowfall help"
rc_status=0; QT_QPA_PLATFORM=offscreen snowfall status --json >/tmp/status.json 2>&1 || rc_status=$?
[[ $rc_status == 1 || $rc_status == 2 ]] || { cat /tmp/status.json; fail "status --json exit code $rc_status (expected 1 or 2 without a desktop)"; }
ok "status --json without a desktop exits $rc_status"

if [[ -z ${SNOWFALL_NO_RENDER:-} ]]; then
  desktop_tools "$family"
  EXPECT_LANGUAGE=uk render_x11 /usr/bin/snowfall
  EXPECT_LANGUAGE=uk render_sway /usr/bin/snowfall
  user_values_kept "after running the new version"
fi

if [[ -n ${PREV:-} ]]; then
  # The older package over the newer one: must not happen silently.
  drc=0; install "$PREV" >/tmp/pm.log 2>&1 || drc=$?
  now=$(installed_version)
  if [[ $now == "$VERSION" ]]; then
    ok "downgrade to $PREV_VERSION refused (exit $drc), $VERSION stays"
  elif grep -qi 'downgrad' /tmp/pm.log; then
    ok "downgrade to $PREV_VERSION is possible but announced: $(grep -i -m1 'downgrad' /tmp/pm.log)"
    install "$PKG" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "upgrade back to $VERSION"; }
  else
    cat /tmp/pm.log; fail "$PREV_VERSION silently replaced $VERSION"
  fi
fi

reinstall "$PKG" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "install over itself"; }
[[ $(snowfall --version) == "$v" ]] || fail "version changed after reinstall"
ok "install over itself"

remove >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "remove"; }
for f in "${list[@]}"; do
  [[ -d $f && ! -L $f ]] && continue
  [[ -e $f || -L $f ]] && fail "left behind after removal: $f"
done
left=$(find /usr -path '*snowfall*' 2>/dev/null || true)
[[ -z $left ]] || fail "left behind after removal: $left"
ok "removed cleanly"
if [[ -z ${SNOWFALL_NO_RENDER:-} ]]; then user_values_kept "removal"; else user_data_unchanged "removal"; fi
