#!/bin/sh
# Runs a command in a build container as the calling user: creates a passwd entry for the host uid/gid (dbus, makepkg
# and rpmbuild want one), then drops root. Files written to the mounted folders belong to that user, not root.
# Usage (by snowfall.sh): as-user.sh <uid> <gid> command…
set -eu
uid=$1 gid=$2; shift 2
getent group "$gid" >/dev/null || groupadd -o -g "$gid" builder
getent passwd "$uid" >/dev/null || useradd -o -u "$uid" -g "$gid" -d /tmp -M -s /bin/sh builder
export HOME=/tmp USER=builder LOGNAME=builder
exec setpriv --reuid="$uid" --regid="$gid" --clear-groups "$@"
