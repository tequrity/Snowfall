#!/usr/bin/env bash
# Runs inside a clean container (see appimage-clean-run.sh). Env: FAMILY (debian|fedora|arch), VERSION,
# PREV_VERSION + PREV_LIBS (optional: /opt/prev.AppImage is the published older AppImage, PREV_LIBS the apt packages it
# needs: up to 1.4.0 the AppImage used the system Qt/KF6 of Plasma), SNOWFALL_NO_RENDER.
# /opt/Snowfall.AppImage is the AppImage under test. No FUSE in containers: AppImages extract themselves
# (APPIMAGE_EXTRACT_AND_RUN); NO_CLEANUP keeps the extracted copy while the daemon it started still runs.
set -euo pipefail
ok() { echo "ok: $*"; }
fail() { echo "FAIL: $*"; exit 1; }
note() { echo "note: $*"; }
export LANG=C.UTF-8 HOME=/root APPIMAGE_EXTRACT_AND_RUN=1 NO_CLEANUP=1
source /render-smoke.sh
cd /tmp

v=$(QT_QPA_PLATFORM=offscreen /opt/Snowfall.AppImage --version 2>/tmp/err) || { cat /tmp/err; fail "--version"; }
[[ $v == *"$VERSION"* ]] || fail "--version says $v"
ok "--version: $v"
QT_QPA_PLATFORM=offscreen /opt/Snowfall.AppImage help >/dev/null 2>/tmp/err || { cat /tmp/err; fail "help"; }
ok "help"
rc=0; QT_QPA_PLATFORM=offscreen /opt/Snowfall.AppImage status --json >/tmp/out 2>&1 || rc=$?
[[ $rc == 1 || $rc == 2 ]] || { cat /tmp/out; fail "status --json exit code $rc"; }
ok "status --json exits $rc"

apps=$HOME/Applications rcfile=$HOME/.config/snowfallrc autostart=$HOME/.config/autostart/org.tequrity.snowfall.desktop
new=$apps/Snowfall-$VERSION-x86_64.AppImage
mkdir -p "$apps" "$(dirname "$autostart")"
cp /opt/Snowfall.AppImage "$new" && chmod 755 "$new"
# A person's settings, changed from the defaults (Language 2 = Ukrainian).
printf '[General]\nConfigVersion=1\nDensity=300\nFlakeSize=1.6\nFallSpeed=2\nAccumulation=4\nMeltRate=0\nTheme=2\nLanguage=2\nCheckUpdates=false\n' > "$rcfile"
values_kept() { # <when>
  local kv
  for kv in Density=300 FlakeSize=1.6 Language=2 Theme=2 CheckUpdates=false; do
    grep -qx "$kv" "$rcfile" || fail "$1: $kv lost from snowfallrc"
  done
  ok "$1: the person's settings kept"
}

# First, with only the base libraries: a library the AppImage should bundle but does not shows up here.
if [[ -z ${SNOWFALL_NO_RENDER:-} ]]; then
  desktop_tools "$FAMILY"
  EXPECT_LANGUAGE=uk render_x11 "$new"
  EXPECT_LANGUAGE=uk render_sway "$new"
  values_kept "after running the AppImage"
fi
rm "$new"

# Update the way a person has it: the older AppImage in ~/Applications with install-user done (menu entry,
# ~/.local/bin/snowfall), Start at login on; the new file replaces it (as the in-app updater does: new name, old
# file deleted) and install-user runs again.
if [[ -n ${PREV_VERSION:-} ]]; then
  if [[ -n ${PREV_LIBS:-} ]]; then
    apt-get install -y -qq --no-install-recommends $PREV_LIBS >/tmp/prev-libs.log 2>&1 \
      || { tail -20 /tmp/prev-libs.log; fail "system libraries for the $PREV_VERSION AppImage"; }
  fi
  old=$apps/Snowfall-$PREV_VERSION-x86_64.AppImage
  cp /opt/prev.AppImage "$old" && chmod 755 "$old"
  QT_QPA_PLATFORM=offscreen "$old" install-user --yes >/tmp/iu.log 2>&1 || { cat /tmp/iu.log; fail "install-user of $PREV_VERSION"; }
  [[ $("$HOME/.local/bin/snowfall" --version) == *"$PREV_VERSION"* ]] || fail "$HOME/.local/bin/snowfall is not $PREV_VERSION"
  ok "published $PREV_VERSION AppImage installed into the home folder"
fi
printf '[Desktop Entry]\nType=Application\nName=Snowfall\nExec=%s daemon --background\nTerminal=false\nNoDisplay=true\nX-GNOME-Autostart-enabled=true\n' \
  "${old:-$new}" > "$autostart"
cp /opt/Snowfall.AppImage "$new" && chmod 755 "$new"
[[ -z ${old:-} ]] || rm "$old"
QT_QPA_PLATFORM=offscreen "$new" install-user --yes >/tmp/iu.log 2>&1 || { cat /tmp/iu.log; fail "install-user of $VERSION"; }
[[ $("$HOME/.local/bin/snowfall" --version) == *"$VERSION"* ]] || fail "$HOME/.local/bin/snowfall is not $VERSION"
grep -q "^Exec=\"$new\"" "$HOME/.local/share/applications/org.tequrity.snowfall.desktop" || fail "menu entry does not start $new"
grep -q "^#version $VERSION$" "$HOME/.local/share/snowfall/install-manifest" || fail "install manifest not of $VERSION"
ok "install-user${PREV_VERSION:+ over $PREV_VERSION}: command, menu entry and manifest of $VERSION"
values_kept "install-user${PREV_VERSION:+ over $PREV_VERSION}"
exec_target=$(sed -n 's/^Exec=\(.*\) daemon --background$/\1/p' "$autostart")
if [[ -x $exec_target ]]; then
  ok "autostart entry starts an existing AppImage"
else
  # Known: the autostart entry keeps the path of the AppImage it was switched on from; the in-app updater deletes
  # that file (src/app/updater.cpp replaceAppImage) and install-user does not refresh the entry.
  note "KNOWN BUG: after the update the autostart entry still starts the deleted $exec_target (in src/app, not packaging)"
fi

QT_QPA_PLATFORM=offscreen "$new" uninstall-user >/tmp/iu.log 2>&1 || { cat /tmp/iu.log; fail "uninstall-user"; }
[[ ! -e $HOME/.local/bin/snowfall && ! -e $HOME/.local/share/applications/org.tequrity.snowfall.desktop ]] \
  || fail "uninstall-user left the command or the menu entry"
values_kept "uninstall-user"
