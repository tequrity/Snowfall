#!/usr/bin/env bash
# A newly installed effect version must start on `restart` (unload + load) without a re-login.
# Copies the build's plugins, fakes a newer implementation (version string patched to 9.9.9),
# hides the old one and restarts the effect in a headless nested KWin. Usage: hot-reload.sh <build-dir> <work-dir>
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=$(realpath "$1"); WORK=$2
mkdir -p "$WORK"
STAGE=$(mktemp -d "$WORK/stage.XXXX")
cp -r "$BUILD/plugins" "$STAGE/"
IMPL=$(ls "$STAGE"/plugins/kwin/effects/snowfall/libsnowfall-effect-*.so | sort -V | tail -1)  # newest = what the loader picks
VER=$(basename "$IMPL" .so); VER=${VER#libsnowfall-effect-}
python3 - "$IMPL" "$VER" "$STAGE/new.so" <<'PY'
import sys
src, ver, out = sys.argv[1:]
d = open(src, 'rb').read()
fake = '9.9.9'.ljust(len(ver), '9')[:len(ver)] if len(ver) != 5 else '9.9.9'
a, b = ver.encode('utf-16-le'), fake.encode('utf-16-le')
assert d.count(a) >= 1, 'version string not found'
open(out, 'wb').write(d.replace(a, b))
print(fake)
PY
"$HERE/run-nested.sh" "$STAGE" "$(mktemp -d "$WORK/session.XXXX")" --virtual -- bash -c '
set -u
ver(){ qdbus6 org.kde.KWin /Snowfall org.tequrity.Snowfall.stats | python3 -c "import json,sys; print(json.load(sys.stdin)[\"version\"])"; }
for i in $(seq 50); do [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall 2>/dev/null) == true ]] && break; sleep 0.2; done
V1=$(ver); echo "running before: $V1"
D='"$STAGE"'/plugins/kwin/effects/snowfall
cp '"$STAGE"'/new.so $D/libsnowfall-effect-9.9.9.so
mv '"$IMPL"' $D/previous.disabled
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect snowfall
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect snowfall >/dev/null
sleep 1
V2=$(ver); echo "running after restart: $V2"
[[ $V2 == 9.9.9 && $V1 != 9.9.9 ]] && echo "ok: new version picked up without re-login" || { echo "FAIL: still $V2"; exit 1; }
'
