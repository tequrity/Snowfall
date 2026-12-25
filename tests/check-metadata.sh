#!/bin/sh
# Plugin metadata shown by Plasma (widget "About", Desktop Effects) must match the project: the licence in LICENSE
# and the version in VERSION. 1.5.0 shipped "License: Proprietary" there after the move to MIT.
# Usage: tests/check-metadata.sh <source dir>
root=${1:?source dir}
fail=0
version=$(cat "$root/VERSION")
head -1 "$root/LICENSE" | grep -q '^MIT License$' || { echo "FAIL: LICENSE is not MIT"; fail=1; }
for f in "$root/plasmoid/org.tequrity.snowfall/metadata.json" "$root/src/effect/metadata.json.in"; do
  grep -q '"License": "MIT"' "$f" || { echo "FAIL: $f: License is not MIT"; fail=1; }
done
grep -q "\"Version\": \"$version\"" "$root/plasmoid/org.tequrity.snowfall/metadata.json" \
  || { echo "FAIL: widget metadata Version is not $version"; fail=1; }
grep -q '"Version": "@' "$root/src/effect/metadata.json.in" || grep -q "\"Version\": \"$version\"" "$root/src/effect/metadata.json.in" \
  || { echo "FAIL: effect metadata Version is neither generated nor $version"; fail=1; }
grep -q "^pkgver=$version$" "$root/packaging/arch/PKGBUILD" || { echo "FAIL: PKGBUILD pkgver is not $version"; fail=1; }
[ $fail = 0 ] && echo "ok: metadata licence MIT, version $version everywhere"
exit $fail
