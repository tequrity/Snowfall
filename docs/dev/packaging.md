# Packaging and CI

How every Snowfall package is built, tested and released. Commands for the maintainer are in
[operations.md → Build / Release](../operations.md#build); this page is the "how and why" for whoever changes it.

## Package matrix

| Name (`build distro <name>`) | File | Built in | KWin effect |
|---|---|---|---|
| `debian13` | `snowfall_<v>_amd64.deb` | `debian:13` | ✓ KWin 6.3.6 (`Enhances: kwin-wayland`) |
| `ubuntu26.04` | `snowfall_<v>_ubuntu26.04_amd64.deb` | `ubuntu:26.04` | — (KWin 6.6.7) |
| `ubuntu26.10` | `snowfall_<v>_ubuntu26.10_amd64.deb` | `ubuntu:26.10` | — (KWin 6.7.5) |
| `fedora45` | `snowfall-<v>-1.fc45.x86_64.rpm` | `fedora:45` | — (KWin 6.8.4) |
| `fedora44` | `snowfall-<v>-1.fc44.x86_64.rpm` | `fedora:44` | — |
| `tumbleweed` | `snowfall-<v>-1.tw.x86_64.rpm` | `opensuse/tumbleweed` | — (KWin 6.8.4) |
| `arch` | `snowfall-<v>-1-x86_64.pkg.tar.zst` | `archlinux:base-devel` | — (KWin 6.8.4) |
| `appimage` | `Snowfall-<v>-x86_64.AppImage` (33 MB) | `ubuntu:24.04` + Qt 6.10.3 | the Debian 13 build |
| Windows | `Snowfall-<v>-windows-setup.exe`, `-windows-portable.zip` | `windows-latest` / the VM | — |

KWin versions as of 2026-12-25. The table in `snowfall.sh` (`DISTROS`) is the source of truth.

**Why the effect is off on most distros.** The effect (`src/effect/`) uses the KWin 6.3 effect API
(`paintScreen(…, Output*)`, `opengl/openglcontext.h`, `wayland/blur.h`); KWin 6.6+ changed those, so it does not
compile there. Those packages carry the app with its overlay engine only. When the effect is ported, flip the last
field of the distro's `DISTROS` line to `ON`. Note: the Ubuntu builder lacks `libdrm-dev` and the Fedora one needed
`libepoxy-devel`/`libdrm-devel` (KWin's CMake config wants them) — add them to the Dockerfile then.

**No KWin dependency, no pin.** The effect loads only into the exact KWin it was built against (its plugin IID
carries `KWIN_PLUGIN_VERSION_STRING`). A dependency would pull KWin (and half of Plasma) onto GNOME or Xfce, and a
version pin (`Breaks`/`Conflicts`) would hold back KWin updates on Plasma. Neither is needed: when KWin is absent or
does not match, the app uses its overlay engine. So the packages only say `Enhances: kwin-wayland` (deb) /
`Enhances: kwin-libs` (rpm) / optdepends (Arch). The effect's own libraries are left out of the dependency scan
(`dpkg-shlibdeps` gets every ELF except `plugins/kwin/*`; the spec sets `__requires_exclude_from`). Plasma-only
pieces (panel widget: plasma-workspace, Kirigami, plasma5support) are `Suggests`. Qt's Wayland plugins (platform
plugin, `wayland-egl` buffer integration for OpenGL) are loaded at run time, so the scanners do not see them: the
`.deb` `Recommends: qt6-wayland` (apt installs it by default), the rpm `Requires` it (openSUSE images and many
installs skip weak dependencies, and without it the overlay draws nothing on Wayland), Arch `depends` on it. LayerShellQt, xcb, xcb-randr and wayland-client
are linked where the builder has them, so they come in as normal library dependencies. Autostart is per user
(`~/.config/autostart`, written by the app); the packages install nothing system-wide for it (the test checks).

## How a distro package is built

`./snowfall.sh build distro <name>`:

1. `docker build` of `packaging/ci/<builder>.Dockerfile` with `--build-arg BASE=<image>` → `snowfall-build:<name>`
   (build dependencies only; cached by Docker).
2. `docker run` with the repository mounted read-only at `/src` and `builds/` at `/out`;
   `packaging/ci/as-user.sh` creates a passwd entry for the host uid and drops root, so nothing in `builds/` is
   owned by root.
3. Inside, `snowfall.sh package <deb|rpm|arch|appimage>` (with `SNOWFALL_BUILD_DIR=/tmp/build`,
   `SNOWFALL_OUT_DIR=/out`, `SNOWFALL_EFFECT=ON|OFF`):
   - `deb`: CMake build → `ctest` → `build_deb` (the same function `build linux` uses on the host).
   - `rpm`: a source tarball laid out like GitHub's tag archive (`Snowfall-<v>/`) → `rpmbuild -bb
     packaging/rpm/snowfall.spec` (tests in `%check`). The file list is generated from what CMake installs, so new
     files (GNOME extension, KWin script) need no spec change.
   - `arch`: the same tarball + `packaging/arch/PKGBUILD` with `source=` pointed at it → `makepkg` (tests in
     `check()`).
   - `appimage`: see below.
4. Log: `build/distros/<name>.log`.

`./snowfall.sh build distros` runs all of them, two containers at a time (`SNOWFALL_JOBS`), the AppImage last.

## Universal AppImage

Built in `packaging/ci/appimage.Dockerfile` (Ubuntu 24.04: glibc 2.39, so it runs on Ubuntu 24.04+, Debian 13,
Fedora, Arch, Mint 22; not on Debian 12 / Ubuntu 22.04). All inputs are pinned with sha256 in
`packaging/ci/appimage-deps.txt`:

- Qt 6.10.3 official binaries (qtbase incl. Wayland client, qtwayland decorations, qtsvg, qttools for lrelease,
  qttranslations, qtdeclarative for building LayerShellQt, ICU);
- ECM + KConfig 6.24.0 and LayerShellQt 6.6.5, built against that Qt into the same prefix (`/opt/qt`);
- linuxdeploy `1-alpha-20251107-1` + linuxdeploy-plugin-qt `1-alpha-20250213-1`, appimagetool 1.9.1, AppImage
  type2 runtime 20251108.

`build_appimage_universal` builds the app with `SNOWFALL_BUILD_EFFECT=OFF`, runs the unit tests, lets linuxdeploy
bundle Qt (xcb, wayland, offscreen platforms; Wayland shell integrations incl. layer-shell, wayland-egl, decorations,
copied in by hand, with their libraries via `--deploy-deps-only`: `libQt6OpenGL`, `libwayland-egl`; svg; TLS; `libcom_err` and `libgpg-error` for the bundled Kerberos and libgcrypt, missing on minimal systems), then copies
the KWin effect **untouched** from the Debian 13 `.deb` (it must link the system KWin and Qt when KWin loads it;
`install-user` installs it, and it only loads where KWin is 6.3.6). Elsewhere the overlay engine draws the snow.
Kept outside the image (as on every AppImage): glibc, libGL/EGL, fontconfig/freetype, X11/xcb core, libdbus.

Ubuntu 24.04 itself has Qt 6.4 and no KF6, so it gets no native package — the AppImage is the way there.

## Tests

`./snowfall.sh test packages [name…]` (`tests/package/`). Everything runs in clean containers; nothing is installed on
the build machine and nothing touches its display.

- `clean-install.sh` (+ `clean-install-inner.sh`): in a clean `<distro>` container, with apt/dnf/zypper/pacman:
  1. **Upgrade.** Install the previous version, give it a person's data — `~/.config/snowfallrc` with non-default
     values (density, flake size, theme, Ukrainian) and *Start at login* on (the entry `Autostart::setEnabled`
     writes) — then install this package over it: `snowfall --version` is the new one, both files are untouched
     byte for byte, the autostart entry still starts an existing program.
  2. Files in place (effect in the system Qt plugin dir when present, `share/snowfall/kwin-windows.js`, the GNOME
     Shell extension, no `/etc/xdg/autostart` entry); the Qt pieces the overlay loads by name (xcb and Wayland
     platform plugins, LayerShellQt's `liblayer-shell.so`, `wayland-egl`) came with the dependencies, and `ldd`
     finds every library; `snowfall --version`, `help`, `status --json` (exit 1 or 2 without a desktop).
  3. **Render smoke** (`render-smoke.sh`), only after those checks so the test desktop's own dependencies cannot
     hide a missing one: Xvfb + xfwm4 (compositor on), then a headless Sway (wlroots, pixman, layer shell);
     `snowfall on`, then `snowfall stats` must report frames (`fps` > 0), flakes, `surface` `x11` / `layershell`
     and `windowSource` `x11` / `sway`; `status --json` says snowing and in Ukrainian (the new version read the
     person's settings); `snowfall quit` stops the daemon. Mesa's llvmpipe draws (`LIBGL_ALWAYS_SOFTWARE`).
  4. **Downgrade.** The previous package over this one: refused (apt: "downgraded and -y was used without
     --allow-downgrades", exit 100; zypper: keeps the newer one) or at least announced (dnf lists it under
     "Downgrading:", pacman warns "downgrading package"), never silent; the new version is put back afterwards.
     A package cannot forbid dnf or pacman to downgrade it; they do it only for a file named on the command line.
  5. Install over itself → remove → no file of the package and nothing named `*snowfall*` left in `/usr`, and the
     person's settings and autostart entry are still in the home folder.

  **The previous version** (`previous.sh`): the newest published release older than `VERSION` from
  `releases.txt` (sha256 pinned, downloaded once into `~/.cache/snowfall-build/releases/`) where one exists for the
  distro — only Debian 13 has published `.deb`s. Everywhere else: this same tree built with a lowered version
  (`1.4.1` → `1.4.0`, `1.5.0` → `1.4.99`; three parts, the app parses X.Y.Z) by `./snowfall.sh build distro <name>` from a copy of the tree, cached
  in `~/.cache/snowfall-build/upgrade-from/<name>/` (delete it to rebuild; it never goes into `builds/`). Add each
  new release's files to `releases.txt` once it is published.

  Downloads of the package managers are kept in Docker volumes `snowfall-pkgcache-<name>` (the published 1.4.0 `.deb` still
  depended on KWin: a clean Debian 13 fetches about 1 GB for it); free them with `docker volume rm $(docker volume ls -q -f
  name=snowfall-pkgcache)`. `SNOWFALL_NO_PREVIOUS=1` skips the upgrade, `SNOWFALL_NO_RENDER=1` the render smoke,
  `SNOWFALL_NO_PKGCACHE=1` the cache.
- `appimage-clean-run.sh` (+ `appimage-inner.sh`): the AppImage (extracted, no FUSE in containers) in clean
  `ubuntu:24.04`, `fedora:latest`, `archlinux`, `debian:13` with only the base libraries any desktop has:
  `--version`, `help`, `status --json` exit code → the published AppImage older than this one (`releases.txt`)
  in `~/Applications` with `install-user` done, settings and autostart as above → the new file replaces it (new
  name, old file deleted, as the in-app updater does) and `install-user` runs again: `~/.local/bin/snowfall`, the
  menu entry and the install manifest are of the new version, the settings are kept → the same render smoke with
  the AppImage → `uninstall-user` removes the command and the menu entry, keeps the settings.
  Known (not a packaging bug, reported as `KNOWN BUG` without failing): the autostart entry keeps the path of the
  AppImage it was switched on from, so after an update that deleted that file it starts nothing until *Start at
  login* is switched off and on again.
- Windows (`./snowfall.sh test windows`, the VM): `tests/windows/e2e.sh` (an older build of this tree, desktop
  checks) and `tests/windows/upgrade-release.sh` (+ `.ps1`): the published setup older than `VERSION`
  (`releases.txt`) with non-default `%APPDATA%\Snowfall\snowfall.ini` → this setup over it keeps the settings, the
  language and *Start with Windows*, `snowfall --version` is new, snow falls → an update with *Start with Windows*
  switched off leaves it off → the published setup is refused over the newer one → uninstall keeps the settings →
  the published portable zip with settings in `data\`, its files replaced by the new zip's: new version, `data\`
  kept, `%APPDATA%` untouched. In the guest it uses `C:\snowfall\upgrade` only (plus Snowfall's own install and
  settings folders); it starts and stops the VM by itself when run alone.

## GitHub Actions

All actions pinned by commit SHA (tag in a comment). No secrets are used.

- `ci.yml` (push, pull request): Debian 13 build + unit tests + clean-install test of the `.deb`; the overlay
  engine (`./snowfall.sh test --overlay`) and window-source (`tests/sources/container.sh all`) suites in the dev
  container (headless Xvfb/xfwm4, Sway, KWin, GNOME Shell; one retry per overlay suite); Windows (`windows.yml`).
- `windows.yml` (reusable): `./snowfall.sh fetch-windows-tools` (the same pinned Qt/Inno Setup list as the VM
  build, sha256-checked) → `provision.ps1 -Tools -Downloads` → `build.ps1 -Src -Root -Tools` (MSVC from the runner's
  Visual Studio, CMake, Ninja, ctest, windeployqt, Inno Setup, zip). A commented-out SignPath step is in place
  ([code-signing.md](code-signing.md)).
- `release.yml` (tag `v*`, or by hand): every distro (matrix, each with its clean-install test), the AppImage
  (needs the Debian 13 artifact), Windows. Artifacts `package-<name>`; no GitHub release is created.
  `workflow_dispatch` works only once the file is on the default branch.

## Release

`./snowfall.sh release-files ci [run id]` downloads the artifacts of the newest successful `release.yml` run of the
tag `v<VERSION>` (checks the run's commit against the local tag), writes `SHA256SUMS`, calls `sign_release_sums
<dir>` if a function of that name is defined (the offline signing key never leaves the maintainer's machine), and
writes `RELEASE_NOTES.md`. Without `ci` it takes the same files from `builds/`.

AUR: after publishing, in a clone of `ssh://aur@aur.archlinux.org/snowfall.git`: copy `packaging/arch/PKGBUILD`,
`updpkgsums`, `makepkg --printsrcinfo > .SRCINFO`, test with `makepkg -si`, commit, push.
