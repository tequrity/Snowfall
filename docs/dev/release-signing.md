# Release signing

From 1.5.0 every GitHub release carries `SHA256SUMS.sig` next to `SHA256SUMS`. The built-in updater installs a
package only when that signature verifies with a key compiled into the program **and** the package matches its line
in `SHA256SUMS`. Without the signature (or with a bad one) the release is still announced, but **Update** only opens
the download page and says why. This protects people even if someone gains write access to the GitHub releases: they
could replace packages and `SHA256SUMS`, but not produce a valid signature.

## Format

- Algorithm: Ed25519 (RFC 8032, pure, no pre-hash).
- Signed bytes: the exact bytes of `SHA256SUMS` as uploaded.
- `SHA256SUMS.sig`: base64 of the raw 64-byte signature, one line, no newline at the end (a trailing newline is
  tolerated by the app).
- Trusted public keys: base64 of the 32 raw bytes, listed in `src/app/releasesignature.cpp`
  (`Update::trustedReleaseKeys()`). They are never read from the environment or a file.
- Verification: `crypto_ed25519_check()` from the vendored Monocypher (`third_party/monocypher/`).

## The key

- Private key: `secrets/release-signing-ed25519.pem` in the maintainer's checkout (PEM, PKCS#8, made with
  `openssl genpkey -algorithm ed25519`). `secrets/` is in `.gitignore` and must **never** be committed or copied
  into CI, the build VM or `~/.runtime`.
- Keep at least one offline backup (encrypted USB stick or password manager attachment) and know where it is.
- Current public key (key 1, since 1.5.0): `cVSz69z3lRq+v3w490fJaMl9Al1dq/r9Jxmz61w0ZsA=`.

Check which public key a private key belongs to:

```bash
openssl pkey -in secrets/release-signing-ed25519.pem -pubout -outform DER | tail -c 32 | base64 -w0; echo
```

Expected: the line above, `cVSz69z3…ZsA=`.

## Signing a release

`./snowfall.sh release-files` calls `sign_release_sums builds/release-<version>` right after writing `SHA256SUMS`.
It:

1. stops with an error if the key file is missing (no unsigned release by accident);
2. signs: `openssl pkeyutl -sign -rawin -inkey secrets/release-signing-ed25519.pem -in SHA256SUMS | base64 -w0 > SHA256SUMS.sig`;
3. verifies the signature at once with the public key derived from the private key;
4. checks that this public key is one of the keys in `src/app/releasesignature.cpp` (otherwise the app would refuse
   the release).

Expected output: `==> Підписано: builds/release-X.Y.Z/SHA256SUMS.sig`. Upload `SHA256SUMS.sig` together with
`SHA256SUMS` and the packages. `SNOWFALL_SIGNING_KEY=<file>` signs with another key (tests use a throwaway key;
step 4 is then skipped).

`tests/package/sign-roundtrip.sh` (ctest `sign_roundtrip`) runs `sign_release_sums` with a throwaway key and checks
the result with the program's own verifier.

## Rotation

The program trusts a **list** of keys, so a key can be replaced without leaving anyone behind:

1. Release N: generate the new key, add its public key to `trustedReleaseKeys()`, keep signing with the old key.
2. Release N+1 (once N is out and people had time to update): sign with the new key; remove the old public key.

Copies older than release N only know the old key: after step 2 they show the download page instead of installing.

## If the key is lost or leaked

- **Lost**: copies in the field can no longer verify new releases. Make a new key and publish a release whose
  `SHA256SUMS` is unsigned (or signed with the new key); installed copies then only offer the download page, and
  the person installs that release by hand once. From it on, the new key is trusted. Say so in the release notes.
- **Leaked**: treat as lost, and also remove the leaked key from `trustedReleaseKeys()` in that release, so that
  updated copies stop trusting it.

## Check a release by hand

Anyone can check a download without Snowfall. The public key is the one built into the app
(`cVSz69z3lRq+v3w490fJaMl9Al1dq/r9Jxmz61w0ZsA=`); in a folder with the downloaded files, `SHA256SUMS` and
`SHA256SUMS.sig`:

```bash
{ printf '\x30\x2a\x30\x05\x06\x03\x2b\x65\x70\x03\x21\x00'; echo cVSz69z3lRq+v3w490fJaMl9Al1dq/r9Jxmz61w0ZsA= | base64 -d; } > snowfall-release.der
base64 -d SHA256SUMS.sig > SHA256SUMS.sig.bin
openssl pkeyutl -verify -pubin -keyform DER -inkey snowfall-release.der -rawin -in SHA256SUMS -sigfile SHA256SUMS.sig.bin
sha256sum -c --ignore-missing SHA256SUMS
```

Expected: `Signature Verified Successfully`, then `OK` for every file you downloaded.
