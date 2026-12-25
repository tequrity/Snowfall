# Monocypher (vendored)

Version **4.0.3** (2026-06-15) from <https://monocypher.org/download/monocypher-4.0.3.tar.gz>,
SHA-512 `40904ada5c7ee4f7741733e38b69a30a4b0561cbffba5ffe7c2dce16136d540251ec0d9056ff606510d3b5b708fb8a40db7e0870d4a0b2dc17ba2bfb880f8965`
(matches the `.sha512` file published next to the archive).

Files, unmodified: `src/monocypher.{c,h}` and `src/optional/monocypher-ed25519.{c,h}`. Licence: dual
BSD-2-Clause / CC0-1.0, see `LICENCE.md`.

Snowfall uses only `crypto_ed25519_check()` (RFC 8032 Ed25519, SHA-512) to verify `SHA256SUMS.sig` of a release
(`src/app/releasesignature.cpp`); tests also use `crypto_ed25519_key_pair()` / `crypto_ed25519_sign()` with throwaway
keys. To update: replace the four files with those of a newer release, update the version and hash here, run the
tests (`tests/test_updater.cpp`, `tests/package/sign-roundtrip.sh`).
