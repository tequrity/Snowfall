# Built-in updater (notes for developers)

Code: `src/app/updater.{h,cpp}`, `src/app/releasesignature.{h,cpp}`; tests: `tests/test_updater.cpp`
(local HTTP server, throwaway keys, recording process runner), `tests/package/sign-roundtrip.sh`, and the
end-to-end suite `tests/update-e2e/` ([below](#end-to-end-tests)).

## Flow

1. **Check** (`Updater::check`): `GET releases/latest` (`SNOWFALL_UPDATE_URL` overrides it). `parseLatest` picks the
   asset for this install (below). An asset is only offered together with `SHA256SUMS` and `SHA256SUMS.sig`.
2. **Pre-verify**: for an installable release the check also downloads `SHA256SUMS` + `.sig` (tiny) and verifies the
   signature with the built-in keys. Bad, missing or unreachable → `ReleaseInfo::package` is cleared and
   `pageOnlyReason` says why; the settings window shows it next to **Download …**.
3. **Install** (`Updater::install`): downloads `SHA256SUMS`, `.sig` and the package again, then refuses unless the
   package hash matches **and** the signature verifies (both, every time — the check result is not trusted).
4. **Apply** per install kind, through an injectable `ProcessRunner` (`systemProcessRunner()` in the program).

## Install kind and asset

`Update::installKind()` (detected once): Windows — `portable` file next to the exe or not. Linux — `$APPIMAGE` set →
AppImage; program under `/usr/` → ask `dpkg-query -S`, `rpm -qf`, `pacman -Qo` (only those that exist) who owns it;
nobody → `Other` (hand-installed: page only). `/etc/os-release` (`SNOWFALL_OS_RELEASE` for tests) decides the file:

| System (os-release) | Owner | Kind | Asset | Command |
|---|---|---|---|---|
| `ID=debian`, `VERSION_ID=13` | dpkg | LinuxDeb | `snowfall_<v>_amd64.deb` | `pkexec apt-get install -y <file>` |
| `ID=ubuntu`, `VERSION_ID=NN.NN` | dpkg | LinuxDeb | `snowfall_<v>_ubuntu<NN.NN>_amd64.deb` | same |
| `ID=fedora`, `VERSION_ID=N` | rpm | LinuxRpmDnf | `snowfall-<v>-1.fc<N>.x86_64.rpm` | `pkexec dnf install -y <file>` |
| `ID=opensuse-tumbleweed` | rpm | LinuxRpmZypper | `snowfall-<v>-1.tw.x86_64.rpm` | `pkexec zypper --non-interactive install --allow-unsigned-rpm <file>` |
| `ID=arch` or `ID_LIKE` has `arch` (not Manjaro) | pacman | LinuxPacman | `snowfall-<v>-1-x86_64.pkg.tar.zst` | `pkexec pacman -U --noconfirm <file>` |
| AppImage, file and folder writable | — | LinuxAppImage | `Snowfall-<v>-x86_64.AppImage` | in-place replacement |
| Windows installer | — | WindowsInstaller | `Snowfall-<v>-windows-setup.exe` | `setup.exe /SILENT` (`/VERYSILENT` when automatic) |

Everything else (Debian testing, derivatives such as KDE neon or Mint, Leap, Manjaro, Windows portable, dev
builds) gets the page only. Why exact matches only: the effect is built against one exact KWin plugin ABI, so a
package for a "similar" distribution would either be refused by the package manager or break the effect. pkexec
exit codes 126/127 mean the password prompt was cancelled. `--allow-unsigned-rpm`: the rpm has no GPG signature;
its integrity comes from the signed `SHA256SUMS`.

## AppImage in place

Download to `.<asset>.part` in the AppImage's folder (same file system → atomic rename), verify, `chmod 755`, then:

- the old file name contains the running version (`Snowfall-1.4.1-x86_64.AppImage`) → rename to the new asset name
  in the same folder; the old file is removed only after everything (including `install-user`) succeeded;
- otherwise (`Snowfall.AppImage`) → atomic rename over `$APPIMAGE`.

If `install-user` had been done (`UserInstall::isInstalled()`), `<new file> install-user --yes` runs next, with
`APPIMAGE=<new file>` and without the old image's `APPDIR`/`ARGV0`/`OWD`, so the menu entry, the `~/.local/bin`
link and the effect in the home folder come from the new file. Then `installed()` → the settings window restarts
the effect. The running program keeps working from its mounted old image until it is closed. A failing
`install-user` keeps the old file (the existing links still point at it) and reports the command to run by hand.

## Automatic updates

Setting `AutoInstallUpdates` (default off; only `true`/`1` turn it on). `Update::shouldInstallAutomatically`: check
for updates on, auto on, the kind installs without a password (`WindowsInstaller`, `LinuxAppImage`) and the release
is installable (signed). Applied only after the daily background check (settings window; on Windows also the tray),
never after a manual **Check for updates**. Packages that need pkexec are only announced. Windows: before the
installer runs the updater stores `UpdatedNotice=<version>`; the new version's tray shows "Snowfall updated to …"
once and clears it. Linux: the settings window's status line says "Snowfall updated to …".

Check failures say what happened, not Qt's error text: GitHub's rate limit (403 with `X-RateLimit-Remaining: 0`,
or 429; with the time from `X-RateLimit-Reset` / `Retry-After`), another HTTP error code, no answer within the
transfer timeout (60 s). Network-level errors ("Connection refused", "Host … not found") keep Qt's wording.

## Testing hooks

`Updater(Options)` takes the target (kind, os-release, AppImage path), the trusted keys, the current version, the
"install-user done" probe and the process runner. Only unit tests use it; `Options::forThisProgram()` is the
program's only source, so a production build cannot be made to trust a key from outside
(`test_updater` `aKeyFromTheEnvironmentIsIgnored` checks that).

The end-to-end tests need the real program to trust a throwaway key. That exists only in a **test build**: CMake
`-DSNOWFALL_UPDATE_E2E=ON` (default OFF; no package or release script sets it, and CMake warns when it is on). Such
a build

- trusts only the key in `$SNOWFALL_TEST_RELEASE_KEY` (when set) instead of the built-in ones;
- honours `$SNOWFALL_TEST_UPDATE_TIMEOUT_MS` (the "server never answers" case);
- has the hidden command `snowfall update-e2e check|install|auto [seconds]` (`src/app/updatee2e.cpp`): it opens
  the real settings window off screen and presses **Check for updates** (`check`), then **Update to …** when it
  offers an install (`install`), or lets the daily background check run with the stored settings (`auto`). It
  prints one line `E2E-RESULT {json}`: the updater's signals, the status line and the button text.

`$SNOWFALL_UPDATE_URL` works in every build: it only moves the check, the signature is still required.

## End-to-end tests

```bash
./snowfall.sh test updates                     # all: appimage debian13 ubuntu26.04 fedora44 tumbleweed arch
./snowfall.sh test updates appimage debian13   # what CI runs (ci.yml, job "Linux")
```

Each name runs one container of `snowfall-build:<name>` (built first when missing; the AppImage suite uses the
Debian 13 one), `tests/update-e2e/run.sh` → `inner.sh` → `e2e.py`:

1. builds the test build as the calling user into `build/update-e2e/<image>/build` (incremental on later runs);
2. makes two throwaway Ed25519 keys (`snowfall-e2e-sigtool`, Monocypher: no openssl needed) and a fake release
   `99.0.0` with every asset name a real release has, `SHA256SUMS` and its signature;
3. serves it from a fake GitHub in the same process on `127.0.0.1` (API JSON, the 302 redirect to the file host
   like github.com, the files), with one URL prefix per scenario (tampered file, other key, signature swapped
   after the check, no `.sig`, 404, broken-off download, rate limit, 500, garbage, no answer);
4. runs `snowfall update-e2e` per case with its own home folder, settings file and temp folder.

- **package** suite (root; debian13, ubuntu26.04, fedora44, tumbleweed, arch): a minimal old Snowfall package
  whose `/usr/bin/snowfall` is the test build is installed with the distribution's own tools, so the program
  detects its install kind exactly like a real copy. `pkexec` is a stub in `PATH` that records its command line
  and runs it. Checked: the asset picked from the real `/etc/os-release`; the exact `pkexec <manager> …` command;
  that the package manager really installed `99.0.0` and the new `/usr/bin/snowfall` runs; settings kept;
  AutoInstallUpdates only announces; tampered / re-signed / badly signed releases never reach `pkexec`; a
  cancelled prompt (126) and a failing manager are reported and change nothing.
- **appimage** suite (an ordinary user: root could write anywhere): replacement under the new name and in place,
  the new file runs, settings kept, `install-user --yes` re-run from the new file with `APPIMAGE` set and
  `APPDIR`/`ARGV0`/`OWD` removed, a failing `install-user` keeps the old file, AutoInstallUpdates on (installs
  without a click) and off, a read-only folder; plus all cases that do not depend on the install kind: bad and
  missing signatures, tampered and broken downloads (old file intact, no `.part` left), same/older version, rate
  limit, server error, garbage, no server, a server that never answers.

Output: `ok - <case>` / `not ok - <case>` with the reason, then `# N/M passed`. Per-case program output:
`build/update-e2e/<image>/run-<suite>/cases/<case>/output.log`. dnf and zypper refresh their repository metadata
before installing the local file, so those two suites need the network.

Not covered here: the Windows installer (`tests/windows/`), a real AppImage file (the new "AppImage" is a shell
script; `tests/package/appimage-clean-run.sh` covers real images), HTTPS, and the real `pkexec` password dialog.
