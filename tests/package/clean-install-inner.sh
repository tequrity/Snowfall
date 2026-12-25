#!/usr/bin/env bash
# Runs inside the clean container (see clean-install.sh). Env: NAME, VERSION, PKG, PREV (optional older package).
set -euo pipefail
ok() { echo "ok: $*"; }
fail() { echo "FAIL: $*"; exit 1; }
export LANG=C.UTF-8 QT_QPA_PLATFORM=offscreen
case $NAME in
  debian* | ubuntu*)
    export DEBIAN_FRONTEND=noninteractive
    plugins=/usr/lib/x86_64-linux-gnu/qt6/plugins
    refresh() { apt-get update -qq; }
    install() { apt-get install -y -qq "$1"; }
    reinstall() { apt-get install -y -qq --reinstall "$1"; }
    remove() { apt-get remove -y -qq snowfall; }
    files() { dpkg -L snowfall; } ;;
  fedora*)
    plugins=/usr/lib64/qt6/plugins
    refresh() { :; }
    install() { dnf -y -q install "$1"; }
    reinstall() { dnf -y -q reinstall "$1"; }
    remove() { dnf -y -q remove snowfall; }
    files() { rpm -ql snowfall; } ;;
  tumbleweed)
    plugins=/usr/lib64/qt6/plugins
    refresh() { zypper --non-interactive -q refresh; }
    install() { zypper --non-interactive -q install --allow-unsigned-rpm "$1"; }
    reinstall() { zypper --non-interactive -q install --force --allow-unsigned-rpm "$1"; }
    remove() { zypper --non-interactive -q remove snowfall; }
    files() { rpm -ql snowfall; } ;;
  arch)
    plugins=/usr/lib/qt6/plugins
    refresh() { pacman -Sy --noconfirm >/dev/null; }
    install() { pacman -U --noconfirm "$1"; }
    reinstall() { pacman -U --noconfirm "$1"; }
    remove() { pacman -R --noconfirm snowfall; }
    files() { pacman -Qlq snowfall; } ;;
  *) fail "unknown distro $NAME" ;;
esac

refresh >/tmp/pm.log 2>&1 || { tail -20 /tmp/pm.log; fail "package index"; }
if [[ -n ${PREV:-} ]]; then
  install "$PREV" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "install of the previous release $(basename "$PREV")"; }
  old=$(snowfall --version)
  install "$PKG" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "upgrade from $old"; }
  ok "upgraded from $old"
else
  install "$PKG" >/tmp/pm.log 2>&1 || { tail -30 /tmp/pm.log; fail "install"; }
  ok "installed with dependencies"
fi

mapfile -t list < <(files | sed 's|/$||')
have() { printf '%s\n' "${list[@]}" | grep -qx "$1"; }
have /usr/bin/snowfall || fail "/usr/bin/snowfall not in the package"
have /usr/share/applications/org.tequrity.snowfall.desktop && ok "desktop file"
have /usr/share/plasma/plasmoids/org.tequrity.snowfall/metadata.json && ok "panel widget"
have /usr/share/snowfall/kwin-windows.js || fail "KWin window script missing (share/snowfall/kwin-windows.js)"
ok "KWin window script"
have /usr/share/gnome-shell/extensions/snowfall@tequrity.github.io/metadata.json || fail "GNOME Shell extension missing"
ok "GNOME Shell extension"
if printf '%s\n' "${list[@]}" | grep -q '^/etc/xdg/autostart/'; then fail "system-wide autostart entry (must be per user)"; fi
ok "no system-wide autostart"
if printf '%s\n' "${list[@]}" | grep -q '/kwin/effects/plugins/snowfall\.so$'; then
  have "$plugins/kwin/effects/plugins/snowfall.so" || fail "effect outside the system Qt plugin dir $plugins"
  ok "KWin effect in $plugins"
else
  echo "note: no KWin effect in this package (overlay engine only)"
fi

v=$(snowfall --version) || fail "snowfall --version"
[[ $v == *"$VERSION"* ]] || fail "snowfall --version says '$v', expected $VERSION"
ok "snowfall --version: $v"
snowfall help >/dev/null || fail "snowfall help"
ok "snowfall help"
rc=0; snowfall status --json >/tmp/status.json 2>&1 || rc=$?
[[ $rc == 1 || $rc == 2 ]] || { cat /tmp/status.json; fail "status --json exit code $rc (expected 1 or 2 without a desktop)"; }
ok "status --json without a desktop exits $rc"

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
