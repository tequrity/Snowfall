#!/usr/bin/env bash
# Release signing round trip: sign_release_sums from snowfall.sh (the same openssl command the release uses) signs a
# sample SHA256SUMS with a throwaway key; the program's verifier (tests/sigverify) accepts it and rejects a
# SHA256SUMS with one changed byte. No real key is involved. Usage: sign-roundtrip.sh <sigverify> <work dir>
set -euo pipefail
SIGVERIFY=${1:?sigverify}
WORK=${2:?work dir}
HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$WORK"; mkdir -p "$WORK/release"
openssl genpkey -algorithm ed25519 -out "$WORK/test-only-key.pem" 2>/dev/null
pub=$(openssl pkey -in "$WORK/test-only-key.pem" -pubout -outform DER | tail -c 32 | base64 -w0)
printf '%s  snowfall_9.9.9_amd64.deb\n%s  Snowfall-9.9.9-x86_64.AppImage\n' \
  "$(printf 'a%.0s' {1..64})" "$(printf 'b%.0s' {1..64})" > "$WORK/release/SHA256SUMS"

# shellcheck source=../../snowfall.sh
source "$HERE/../../snowfall.sh"
SNOWFALL_SIGNING_KEY="$WORK/test-only-key.pem" sign_release_sums "$WORK/release"

[[ $(wc -l < "$WORK/release/SHA256SUMS.sig") -eq 0 ]] || { echo "FAIL: the signature must be one line without a newline"; exit 1; }
"$SIGVERIFY" "$WORK/release/SHA256SUMS" "$WORK/release/SHA256SUMS.sig" "$pub" || { echo "FAIL: a good signature was rejected"; exit 1; }

cp "$WORK/release/SHA256SUMS" "$WORK/tampered"
printf 'c' | dd of="$WORK/tampered" bs=1 seek=10 conv=notrunc status=none
if "$SIGVERIFY" "$WORK/tampered" "$WORK/release/SHA256SUMS.sig" "$pub"; then
  echo "FAIL: a changed SHA256SUMS was accepted"; exit 1
fi
# A missing key must stop the release loudly.
if (SNOWFALL_SIGNING_KEY="$WORK/missing.pem" sign_release_sums "$WORK/release") 2>/dev/null; then
  echo "FAIL: signing without a key succeeded"; exit 1
fi
echo "sign-roundtrip: OK"
