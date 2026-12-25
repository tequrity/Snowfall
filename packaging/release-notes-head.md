Real snow on your desktop: it falls, piles up on windows and the taskbar or panel, and flies off when you shake a
window. English and Ukrainian.

## Downloads

| System | Install | Without installing |
|---|---|---|
| **Debian 13** | `snowfall_@VERSION@_amd64.deb` | `Snowfall-@VERSION@-x86_64.AppImage` (any Linux) |
| **Ubuntu 26.04 LTS** | `snowfall_@VERSION@_ubuntu26.04_amd64.deb` | |
| **Ubuntu 26.10** | `snowfall_@VERSION@_ubuntu26.10_amd64.deb` | |
| **Fedora 45 / 44** | `snowfall-@VERSION@-1.fc45.x86_64.rpm` / `snowfall-@VERSION@-1.fc44.x86_64.rpm` | |
| **openSUSE Tumbleweed** | `snowfall-@VERSION@-1.tw.x86_64.rpm` | |
| **Arch Linux** | `snowfall-@VERSION@-1-x86_64.pkg.tar.zst` | |
| **Other Linux** (Ubuntu 24.04, Linux Mint, …) | | `Snowfall-@VERSION@-x86_64.AppImage` |
| **Windows 10 / 11** (64-bit) | `Snowfall-@VERSION@-windows-setup.exe` | `Snowfall-@VERSION@-windows-portable.zip` |

`SHA256SUMS` lists the checksums of all files (`sha256sum -c --ignore-missing SHA256SUMS`); `SHA256SUMS.sig` is its
Ed25519 signature, which Snowfall checks before it installs an update
([how to check it by hand](https://github.com/tequrity/Snowfall/blob/main/docs/dev/release-signing.md)).

### Before you download

- **KDE Plasma:** the KWin effect, which draws the snow inside KWin, is built only for KWin 6.3 (Debian 13). The
  other packages and the AppImage draw it with Snowfall's own overlay, on every desktop.
- **The Windows files are not code-signed yet**, so SmartScreen may say *Windows protected your PC*:
  click **More info → Run anyway**. [Code signing policy](https://github.com/tequrity/Snowfall/blob/main/CODE_SIGNING.md).
- **GNOME:** for drifts on windows, install the companion extension from the note at the top of the settings window
  and log out and in once.
- **After updating from 1.4.x:** run `snowfall restart` once.

### Install

- **Debian / Ubuntu:** `sudo apt install ./snowfall_….deb`, then `snowfall on`.
- **Fedora:** `sudo dnf install ./snowfall-….rpm` · **openSUSE:** `sudo zypper install --allow-unsigned-rpm ./snowfall-….rpm`
  · **Arch:** `sudo pacman -U ./snowfall-….pkg.tar.zst`
- **AppImage:** `chmod +x Snowfall-@VERSION@-x86_64.AppImage && ./Snowfall-@VERSION@-x86_64.AppImage install-user`.
- **KDE Plasma:** add the ❄ button: right-click the panel → *Add or Manage Widgets…* → **Snowfall**.
- **Windows:** run the installer (no administrator rights needed), or unpack the zip and run `snowfall.exe`.

Snowfall checks for updates once a day (it can be turned off in the settings) and installs them with one click where
the package allows it.
