# Built-in updater (notes for developers)

Code: `src/app/updater.{h,cpp}`, `src/app/releasesignature.{h,cpp}`; tests: `tests/test_updater.cpp`
(local HTTP server, throwaway keys, recording process runner), `tests/package/sign-roundtrip.sh`.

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

## Testing hooks

`Updater(Options)` takes the target (kind, os-release, AppImage path), the trusted keys, the current version, the
"install-user done" probe and the process runner. Only tests use it; `Options::forThisProgram()` is the program's
only source, so a production build cannot be made to trust a key from outside.
