# Operations

Linux first, then [Windows](#windows). The interface (settings window, ❄ menus, `snowfall` messages) is in English
or Ukrainian: *Appearance → Language* in the settings window, stored as `Language` (1 = English, the
default; 2 = Ukrainian). The messages quoted below are the English ones.

## Install, update, remove

| Task | `.deb` | AppImage |
|---|---|---|
| Install | `sudo apt install ./snowfall_X.Y.Z_amd64.deb` → `snowfall on` | `./Snowfall-X.Y.Z-x86_64.AppImage install-user` → log out / in |
| Update | `sudo apt install ./snowfall_<new>_amd64.deb` → `snowfall restart` (from 1.0.x to 1.1.0: one re-login) | run the new AppImage's `install-user` (replaces the old files) → log out / in |
| Remove | `snowfall off` → `sudo apt remove snowfall` | `snowfall uninstall-user` |
| Settings kept | `~/.config/snowfallrc` is never touched by install, update or removal | same |

Expected output of `snowfall on`: `Snow is falling ❄` (stderr), exit code 0.

Why `restart` and not just `off`/`on`: KWin keeps a loaded plugin library for the whole session. Since 1.1.0 that
library is only a loader; on every load it opens the newest `libsnowfall-effect-<version>.so`, so unload + load
(`snowfall restart`) runs the new code. Versions before 1.1.0 had no loader, hence one re-login to get onto it.

## `snowfall` command reference

| Command | What it does | Exit codes |
|---|---|---|
| *(none)* | opens the settings window | — |
| `restart` | unload + load the effect: picks up a newly installed version without logging out | 0, 2, 3 |
| `on` / `off` | load / unload the effect now and remember it in `~/.config/kwinrc` (`[Plugins] snowfallEnabled`) | 0, 2, 3 |
| `toggle` | on if off, off if on (the panel button uses this) | 0, 2, 3 |
| `status [--json]` | prints `snowing` / `off`; JSON: `{"snowing":…,"version":…,"language":"en"\|"uk"}` (the panel button takes its language from it) | 0 = snowing, 1 = off, 2 = KWin unreachable |
| `shake` | throws the snow off every window | 0, 1 (snow is off) |
| `clear` | removes every drift and the snow on the panel | 0, 1 |
| `stats` | diagnostic JSON from the running effect (flakes, drifts, fps, per-window volume) | 0, 1 |
| `install-user [--yes]` | AppImage only: copies the effect, panel widget, menu entry and `snowfall` link into the home folder; prints the plan and asks first | 0, 2 |
| `uninstall-user` | removes exactly the files listed in `~/.local/share/snowfall/install-manifest` | 0, 2 |
| `help`, `--version` | help / version | 0 |

Exit codes: `0` success · `1` snow is off · `2` error or KWin not reachable · `3` effect not installed · `64` unknown command.

## What the portable install changes

All inside the home folder, all listed in the manifest:

- `~/.local/lib/qt6/plugins/kwin/effects/plugins/snowfall.so`
- `~/.local/share/plasma/plasmoids/org.tequrity.snowfall/`
- `~/.local/share/applications/org.tequrity.snowfall.desktop`
- `~/.local/bin/snowfall` → symlink to the AppImage (only if that name is free or already a symlink)
- `~/.config/plasma-workspace/env/snowfall.sh` — a marked block adding the plugin folder to `QT_PLUGIN_PATH`
  for the Plasma session (that is why a re-login is needed)

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `snowfall on` → "KWin could not load the effect" | AppImage install without re-login → log out / in. `.deb`: KWin was updated → install a Snowfall build for the new KWin |
| Snow stopped after a system update | same as above; `apt` refuses to upgrade KWin past the supported version while the `.deb` is installed, unless forced |
| Games/videos stutter | enable *Hide snow over fullscreen windows and games* |
| Everything is buried | lower max drift / ground height, raise melting, or `snowfall clear` |
| Check what the effect is doing | `snowfall stats` |

## Build

`./snowfall.sh build [linux|deb|appimage|windows|distros|all]` → `builds/`:

| Command | What you get | Needs |
|---|---|---|
| `build` / `build linux` | `.deb` + AppImage for **this** machine (Debian 13, host Qt/KF6/KWin) | the build packages from HANDOFF |
| `build distros` | every distribution package + the universal AppImage (table in [dev/packaging.md](dev/packaging.md)) | Docker, ~15 GB free for the builder images |
| `build distro <name>` | one of them: `debian13 ubuntu26.04 ubuntu26.10 fedora45 fedora44 tumbleweed arch appimage` | Docker (`appimage` needs `builds/snowfall_<v>_amd64.deb` from `debian13` first) |
| `build windows` | `Snowfall-<v>-windows-setup.exe`, `-windows-portable.zip` | the Windows VM ([Windows build](#windows-build)) |
| `build all` | `linux` + `distros` (its AppImage replaces the host one) + `windows` | all of the above |

The KWin effect is in the Debian 13 `.deb` (and the AppImage) only; the other packages use the overlay engine (the
effect does not compile against KWin 6.6+ yet). No package depends on KWin or pins its version: where KWin is
missing or does not match the effect, the app uses its overlay engine. The AppImage runtime and every tool of the universal AppImage are downloaded from
pinned releases and checked by SHA-256.

```bash
./snowfall.sh build distros          # about 30–60 min the first time (images), then a few minutes per package
./snowfall.sh test packages          # each package in a clean container: upgrade, render smoke, downgrade, remove
./snowfall.sh test updates           # the built-in updater against a fake GitHub, per distribution (~2 min each)
```

Expected: `==> Готово: builds/<file>` for each package, then `==> Усі перевірки пакетів пройшли`. A failing
package: its log is `build/distros/<name>.log`.

`test packages` per package, in a clean container of its distribution (details: [dev/packaging.md →
Tests](dev/packaging.md#tests)): the previous version with custom settings and *Start at login* → this package over
it keeps both → dependencies and files → snow really drawn on a headless X11 (xfwm4) and Wayland (Sway) desktop
(`snowfall stats`: frames, flakes, surface, window source) → the older package is refused or announced, never
silent → removal leaves only the person's settings. The previous version is the published release where one exists
(Debian 13, AppImage; sha256 pinned in `tests/package/releases.txt`), otherwise the first run builds this tree with
a lowered version (a few extra minutes per distribution, cached in `~/.cache/snowfall-build/upgrade-from/`).
Expected per package: `ok: …` lines, no `FAIL:`. Downloaded distribution packages are cached in Docker volumes;
to free the disk: `docker volume rm $(docker volume ls -q -f name=snowfall-pkgcache)`. Builder images are `snowfall-build:<name>`; to free the disk:
`docker image rm $(docker images -q 'snowfall-build')`.

Long physics runs and the performance gate of the overlay engine (details, thresholds and the safety rules of the
GPU run next to the live session: [dev/testing.md](dev/testing.md)):

```bash
./snowfall.sh test soak        # 400 random desktops + 30 simulated minutes; about a minute
./snowfall.sh test perf        # real GPU: a nested KWin window with its own Xwayland; about a minute
./snowfall.sh test perf cpu    # no GPU: dev container, software rendering (what CI runs)
```

Expected: `100% tests passed` for `soak`; for `perf` one `perf: surface=… cpu=…% fps=…` line and `PASS: overlay …`
per surface (`SKIP:` for `layershell` when the host build has no LayerShellQt).

**GitHub Actions** does the same on every push (`ci.yml`: Debian 13 + Windows) and for a tag `v*`
(`release.yml`: everything). Results: <https://github.com/tequrity/Snowfall/actions>.

## Stuck on an old version (even after a re-login)

Symptom: `snowfall stats` shows an old `version`. Cause: an old home-folder copy
(`~/.local/lib/qt6/plugins/kwin/effects/plugins/snowfall.so`, from `install-user`) shadows the .deb.

Fix without logging out (KWin can't reload an id it has already loaded, so the new code runs under `snowfall_live`):

```sh
snowfall off
B=~/.local/share/snowfall/portable-backup; mkdir -p "$B"
while read -r f; do [[ $f == \#* || ! -e $f ]] || { mkdir -p "$B$(dirname "$f")"; mv "$f" "$B$f"; }; done < ~/.local/share/snowfall/install-manifest
mv ~/.local/share/snowfall/install-manifest "$B/"
P=~/.local/lib/qt6/plugins/kwin/effects
cp /usr/lib/x86_64-linux-gnu/qt6/plugins/kwin/effects/plugins/snowfall.so "$P/plugins/snowfall_live.so"
ln -sfn /usr/lib/x86_64-linux-gnu/qt6/plugins/kwin/effects/snowfall "$P/snowfall"
snowfall on      # expected: "Snow is falling ❄"; snowfall stats → the installed version
```

After the next login the home folder is no longer in KWin's plugin path (the env script was moved to the backup),
so the normal `snowfall` id is used again; the `snowfall_live` files can then be deleted.

## Updates

`src/app/updater.*` (design notes: `docs/dev/updates.md`). Once a day (setting `CheckUpdates`, time of the last check
in `LastUpdateCheck`) the settings window — and on Windows the tray, every 6 h, with a one-time message per version
(`NotifiedVersion`) — asks `https://api.github.com/repos/tequrity/Snowfall/releases/latest` (drafts and
pre-releases are never offered). **Update to …** is offered only when the release has the package for this system,
`SHA256SUMS` and a valid `SHA256SUMS.sig` (Ed25519, `docs/dev/release-signing.md`); it downloads them again and
refuses on a checksum **or** signature mismatch, then:

| Install kind | How it is detected | Update |
|---|---|---|
| Windows installer | no `portable` file next to the exe | runs `Snowfall-X.Y.Z-windows-setup.exe /SILENT` (it stops, replaces and restarts Snowfall) |
| Debian 13 / Ubuntu `.deb` | program in `/usr/`, owned by dpkg | `pkexec apt-get install -y <deb>`, then `snowfall restart` |
| Fedora `.rpm` | owned by rpm, `ID=fedora` | `pkexec dnf install -y <rpm>`, then restart |
| openSUSE Tumbleweed `.rpm` | owned by rpm, `ID=opensuse-tumbleweed` | `pkexec zypper --non-interactive install --allow-unsigned-rpm <rpm>`, then restart |
| Arch `.pkg.tar.zst` | owned by pacman, `ID`/`ID_LIKE` `arch` (not Manjaro) | `pkexec pacman -U --noconfirm <pkg>`, then restart |
| AppImage | `$APPIMAGE`, file and folder writable | replaces the file (new name if the old one carried the version), re-runs `install-user --yes` if it had been done, restarts the effect |
| Windows portable, other distributions, read-only AppImage, dev build | `portable` file / no exact package / anything else | opens the release page; the status line says why |

**Install updates automatically when no password is needed** (`AutoInstallUpdates`, off by default): after the daily
check the Windows installer version and the AppImage update by themselves and say "Snowfall updated to X.Y.Z";
system packages are only announced, because pkexec always asks for the password.

So every release must carry `SHA256SUMS` and `SHA256SUMS.sig` next to the packages (see *Release*);
`SNOWFALL_UPDATE_URL` points the check elsewhere and `SNOWFALL_OS_RELEASE` replaces `/etc/os-release` (tests).

## Translations

Texts are written in English in the code (`I18n::tr("…")`, `src/core/i18n.h`); the Ukrainian ones live in
`translations/snowfall_uk.ts` and are built into the program together with Qt's own Ukrainian strings. The help
pages are `src/app/help/settings_<en|uk>[_windows].html`. After changing a text:

```bash
./snowfall.sh translations   # refresh the .ts from the code; fails while any text is untranslated
```

Expected: exit code 0 and a last line saying every text is translated. Otherwise fill in the new entries in the `.ts`
(Qt Linguist or by hand) and run it again.

## Windows

### Install, update, remove

| Task | Installer (`Snowfall-X.Y.Z-windows-setup.exe`) | Portable (`Snowfall-X.Y.Z-windows-portable.zip`) |
|---|---|---|
| Install | run it (no administrator rights; goes to `%LOCALAPPDATA%\Programs\Snowfall`) | unpack, run `snowfall.exe` |
| Update | run the new installer: it stops Snowfall, replaces the program, starts it again | replace the files, keep `data\` |
| Remove | Settings → Apps → Snowfall (asks whether to delete the settings; a silent uninstall keeps them) | delete the folder |
| Settings | `%APPDATA%\Snowfall\snowfall.ini` | `data\snowfall.ini` next to `snowfall.exe` (a `portable` file marks the folder) |

- An older installer refuses to install over a newer version (exit code 1 when silent).
- Silent install for scripts: `Snowfall-X.Y.Z-windows-setup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART`
  (add `/LANG=uk` for Ukrainian; English otherwise).
- The installer starts with a language choice (English preselected); the language picked there becomes the
  program's language unless one was already chosen in the settings.
- Tasks in the installer: *Start Snowfall with Windows* (`HKCU\…\Run`, value `Snowfall`), *The snowfall command in
  the terminal* (adds the folder to the user's `Path`), *Desktop icon*.

### `snowfall` on Windows

`snowfall.exe` is the program with the ❄ icon; `snowfall.com` is its console twin, which `cmd` and PowerShell pick
when you type `snowfall`. Commands go to the running Snowfall over a local channel (`snowfall-<user name>`);
if it is not running, `on` / `toggle` start it.

| Command | What it does | Exit codes |
|---|---|---|
| *(none)* | starts Snowfall (❄ next to the clock) and opens the settings | 0 |
| `on` / `off` / `toggle` | snow on / off, remembered for the next start | 0, 2 |
| `restart` | restart the snow | 0, 2 |
| `status [--json]` | `snowing` / `off` | 0 = snowing, 1 = off |
| `shake`, `clear`, `stats` | as on Linux (`stats` adds `"renderer":"gpu"\|"software"`) | 0, 1 |
| `settings` | open the settings window | 0, 2 |
| `quit` | close Snowfall (the ❄ icon disappears) | 0 |
| `help`, `--version` | help (shows where the settings are) / version | 0 |

Exit codes: `0` success · `1` snow is off · `2` error · `64` unknown command.

### Troubleshooting

| Symptom | Cause / fix |
|---|---|
| No ❄ next to the clock | hidden by Windows: click **^** and drag ❄ onto the taskbar; or Snowfall is not running: start it from the Start menu |
| "Direct3D 11 is not available" | update the graphics driver. Without a usable GPU (VM, Remote Desktop) Snowfall draws with WARP on the CPU: `snowfall stats` → `"renderer":"software"` |
| SmartScreen "Windows protected your PC" | the packages are not code-signed: **More info → Run anyway** |
| Check what it is doing | `snowfall stats` |

### Windows build

The Windows packages are built from Linux in a Windows virtual machine (libvirt, user session, no root):

```bash
./snowfall.sh build windows   # builds/Snowfall-<ver>-windows-setup.exe and builds/Snowfall-<ver>-windows-portable.zip
./snowfall.sh test windows    # the same + unit tests and the installer / desktop checks in the VM
```

What it does: starts the VM if it is off (and shuts it down afterwards) → downloads the pinned tools on the host
(Qt 6.10.3 qtbase, qttools and qttranslations for MSVC 2022; Inno Setup 7.1.1; each checked by SHA-256, cached in
`~/.cache/snowfall-build/windows/`) → unpacks them into `C:\snowfall-tools` in the VM → copies the sources to
`C:\snowfall\src` → `packaging/windows/build.ps1` (MSVC + CMake + Ninja, `ctest`, `windeployqt`, Inno Setup, zip)
runs as a scheduled task inside Windows, so a dropped SSH connection does not stop it → the packages are copied to
`builds/`. The build log is `build/windows-build.log`.

Which VM: `SNOWFALL_WINVM` (libvirt domain, default `snowfall-win`) and `SNOWFALL_WINVM_DIR` (folder with
`<domain>.port`, `ssh/id_ed25519` and `ssh/known_hosts`, default `~/.runtime/snowfall/winvm`). Set them in the
environment or once in `~/.runtime/snowfall/winvm.env`:

```bash
mkdir -p ~/.runtime/snowfall && chmod 700 ~/.runtime/snowfall
cat > ~/.runtime/snowfall/winvm.env <<'CONF'
SNOWFALL_WINVM=my-windows-vm
SNOWFALL_WINVM_DIR=$HOME/.runtime/my-windows-vm
CONF
```

The VM needs Visual Studio Build Tools 2022 (MSVC 14.4x), CMake and Ninja, OpenSSH and an automatically logged-in
user (GUI tests run on its desktop).

`test windows` checks (`tests/windows/e2e.ps1`): clean system → install an older build with custom settings →
update keeps the settings, files, autostart, PATH, Start menu shortcut, the language → snow, a drift on a test
window, shaking it off, snow on the taskbar (VM screenshots in `build/windows-e2e/`) → the CLI in English and
Ukrainian → an older version is refused → uninstall keeps the settings → the portable version writes only to
`data\`. Then `tests/windows/upgrade-release.sh` repeats the update from the **published** release before this
version (`tests/package/releases.txt`): settings, language and *Start with Windows* kept, *Start with Windows*
switched off stays off after an update, the published setup is refused over the new one, uninstall keeps the
settings, the portable zip updated by replacing its files keeps `data\`. It runs alone too
(`tests/windows/upgrade-release.sh`, after `build windows`); expected last line: `Windows upgrade from <v>: OK`.

## Release

```bash
./snowfall.sh release X.Y.Z      # bump the version (also PKGBUILD), add a CHANGELOG section, test, build everything
# fill in the CHANGELOG section, commit, push main, then the tag:
git tag vX.Y.Z && git push origin main vX.Y.Z
```

The tag starts **Release packages** (`release.yml`) on GitHub: every package is built and tested in a clean system;
it takes about 30 min. Watch it: `gh run watch -R tequrity/Snowfall $(gh run list -R tequrity/Snowfall --workflow
release.yml --limit 1 --json databaseId --jq '.[0].databaseId')`. Then:

```bash
./snowfall.sh release-files ci   # builds/release-X.Y.Z/: the packages from that run, SHA256SUMS, SHA256SUMS.sig, RELEASE_NOTES.md
```

Expected: `==> Готово: …/builds/release-X.Y.Z` and the file list. It refuses when the run was built from another
commit than the tag. (`./snowfall.sh release-files` without `ci` takes the same files from `builds/`, after
`build all`.) It needs the signing key in `secrets/release-signing-ed25519.pem` and stops without it
(`docs/dev/release-signing.md`).

Then publish with the GitHub CLI:

```bash
cd builds/release-X.Y.Z
gh release create vX.Y.Z --verify-tag --title "Snowfall X.Y.Z" --notes-file RELEASE_NOTES.md \
  $(ls | grep -v RELEASE_NOTES.md)
```

or on GitHub: **Releases → Draft a new release** → tag `vX.Y.Z` → title `Snowfall X.Y.Z` → paste
`RELEASE_NOTES.md` → attach every file from `builds/release-X.Y.Z/` except `RELEASE_NOTES.md` → **Publish release**.

The in-app updater only sees published, non-pre-release releases, and installs a package only when
`SHA256SUMS.sig` is valid and `SHA256SUMS` has the package's sum. AUR: see [dev/packaging.md](dev/packaging.md#release). Windows code signing (when set
up): [dev/code-signing.md](dev/code-signing.md).
