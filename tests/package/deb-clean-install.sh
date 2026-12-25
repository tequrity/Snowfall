#!/usr/bin/env bash
# Installs the .deb into a clean Debian 13 container: dependencies resolve, files land where KWin looks,
# the CLI runs, upgrade over the same version and removal work. Usage: deb-clean-install.sh <deb>
set -euo pipefail
DEB=$(realpath "$1")
docker run --rm -v "$DEB:/tmp/snowfall.deb:ro" debian:13 bash -euc '
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -qq
  apt-get install -y -qq /tmp/snowfall.deb >/tmp/apt.log 2>&1 || { tail -30 /tmp/apt.log; exit 1; }
  echo "ok: installed with dependencies"
  test -f /usr/lib/x86_64-linux-gnu/qt6/plugins/kwin/effects/plugins/snowfall.so && echo "ok: effect in KWin plugin dir"
  test -f /usr/share/plasma/plasmoids/org.tequrity.snowfall/metadata.json && echo "ok: panel widget installed"
  snowfall --version
  snowfall help | head -1
  rc=0; LANG=C.UTF-8 snowfall status || rc=$?; [ "$rc" = 2 ] && echo "ok: status without KWin exits 2"
  apt-get install -y -qq --reinstall /tmp/snowfall.deb >/dev/null 2>&1 && echo "ok: reinstall/upgrade path"
  apt-get remove -y -qq snowfall >/dev/null 2>&1 && ! test -e /usr/bin/snowfall && echo "ok: removed cleanly"
'
