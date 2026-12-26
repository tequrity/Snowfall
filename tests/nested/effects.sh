#!/usr/bin/env bash
# End-to-end check of the snow effects in a nested KWin window (never the live session): a chosen colour reaches the
# flakes and the drifts, and the fireflies style glows, flies and never settles on windows.
# Usage: tests/nested/effects.sh <build-dir> [work-dir]   (fireflies.png is left in the work dir for the guide)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=$(realpath "${1:-build}")
WORK=$(realpath -m "${2:-$(mktemp -d)}") # absolute: a relative XDG_CONFIG_HOME is ignored
rm -rf "$WORK"; mkdir -p "$WORK/config"
printf '[General]\nDensity=260\nFlakeSize=1.6\nAccumulation=5\nMeltRate=0\nFlakeColor=#FF8CC6\nGlow=0.6\n' > "$WORK/config/snowfallrc"

"$HERE/run-nested.sh" "$BUILD" "$WORK" -- bash -c '
set -u
H='"$HERE"'; W='"$WORK"'
stats(){ qdbus6 org.kde.KWin /Snowfall org.tequrity.Snowfall.stats; }
vol(){ stats | python3 -c "import json,sys; d=json.load(sys.stdin); print(sum(w[\"volume\"] for w in d[\"windows\"] if w[\"caption\"]==\"$1\"))"; }
mv(){ sed "s/__TITLE__/$1/; s/__X__/$2/; s/__Y__/$3/" "$H/kwin-move.js" > "$W/mv.js"
      id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$W/mv.js" "mv$RANDOM$RANDOM")
      qdbus6 org.kde.KWin /Scripting/Script$id org.kde.kwin.Script.run >/dev/null; }
fail(){ echo "FAIL: $*"; exit 1; }
count(){ python3 "$H/colour.py" "$@"; }
# Open a test window and wait until the effect knows it (GTK starts slowly on a busy machine).
open_window(){ python3 "$H/testwindow.py" "$1" "$2" "$3" >/dev/null 2>&1 &
  for i in $(seq 100); do stats | grep -q "\"$1\"" && return 0; sleep 0.2; done; fail "window $1 did not appear"; }

for i in $(seq 150); do
  [[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall 2>/dev/null) == true ]] && break; sleep 0.2
done
[[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall) == true ]] \
  || qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.loadEffect snowfall >/dev/null
[[ $(qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.isEffectLoaded snowfall) == true ]] || fail "effect not loaded"
echo "ok: effect loaded"

open_window Documents 700 400
mv Documents 290 300; sleep 0.5; mv Documents 290 300
sleep 25
python3 "$H/screenshot.py" "$W/pink.png" >/dev/null || fail "no screenshot"
P=$(vol Documents)
python3 -c "import sys; sys.exit(0 if $P > 0 else 1)" || fail "no drift on the window"
# The drift lies on the window top edge (y=300 minus the title bar): look just above and below the frame top.
EDGE=$(count "$W/pink.png" pink 300 250 980 330)
ALL=$(count "$W/pink.png" pink)
(( ALL > 300 )) || fail "too few pink pixels: $ALL"
(( EDGE > 150 )) || fail "the drift is not pink: $EDGE pink pixels at the edge"
echo "ok: pink snow ($ALL px) and a pink drift ($EDGE px at the edge)"

# Fireflies: they fly and glow and never land; drifts that lie already only melt.
cat > "$W/config/snowfallrc" <<CFG
[General]
Density=120
FlakeSize=1.4
MeltRate=0
FlakeColor=#C6FF3D
Brightness=1.3
Glow=0.7
PulseDepth=0.9
PulseSpeed=0.25
Motion=1
CFG
qdbus6 org.kde.KWin /Effects org.kde.kwin.Effects.reconfigureEffect snowfall >/dev/null
open_window Notes 500 300
mv Notes 60 420
sleep 2
# A new window may take over the snow of an edge it covers when it opens; from then on fireflies must not land on
# it (a few grains of real snow thrown off a drift still may: 120 landing fireflies would bring thousands of px^2).
F1=$(vol Notes)
sleep 10
python3 "$H/screenshot.py" "$W/fireflies.png" >/dev/null
F2=$(vol Notes)
stats > "$W/ffstats.json"; python3 -c "import sys; sys.exit(0 if $F2 <= $F1 + 150 else 1)" || fail "fireflies landed on a window ($F1 -> $F2)"
# In the dark sky above the windows (the drifts are yellow-green too).
FF=$(count "$W/fireflies.png" firefly 0 0 1280 240); GL=$(count "$W/fireflies.png" glow 0 0 1280 240)
(( FF > 40 )) || fail "too few firefly pixels: $FF"
(( GL > FF * 2 )) || fail "no glow around the fireflies (core $FF px, glow $GL px)"
echo "ok: fireflies glow ($FF px bright, $GL px of light) and never land"
LOW=$(stats | python3 -c "import json,sys; d=json.load(sys.stdin); print(d.get(\"flakes\", 0))")
echo "ok: $LOW fireflies in the air"
'
