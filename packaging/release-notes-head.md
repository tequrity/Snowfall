Real snow on your desktop: it falls, piles up on windows and the taskbar or panel, and flies off when you shake a
window. English and Ukrainian.

## Downloads

| System | Install | Without installing |
|---|---|---|
| **Linux — KDE Plasma 6.3 on Wayland** (Debian 13) | `snowfall_@VERSION@_amd64.deb` | `Snowfall-@VERSION@-x86_64.AppImage` |
| **Windows 10 / 11** (64-bit) | `Snowfall-@VERSION@-windows-setup.exe` | `Snowfall-@VERSION@-windows-portable.zip` |

`SHA256SUMS` lists the checksums of all four files (`sha256sum -c SHA256SUMS`).

### Before you download

- **Linux packages work only with KDE Plasma 6.3 (KWin 6.3.6), as shipped by Debian 13.** Snowfall is a KWin effect,
  and KWin accepts effects built for its exact version. Other distributions and Plasma versions are planned for
  the next release; until then, build from source (see the README).
- **Windows support is new (beta).** Tested on Windows 11 in a virtual machine; reports from real hardware,
  several monitors and display scaling are very welcome.
- **The Windows files are not code-signed yet**, so SmartScreen may say *Windows protected your PC*:
  click **More info → Run anyway**.

### Install

- **Debian 13 / KDE:** `sudo apt install ./snowfall_@VERSION@_amd64.deb`, then `snowfall on`.
  Add the ❄ button: right-click the panel → *Add or Manage Widgets…* → **Snowfall**.
- **AppImage:** `chmod +x Snowfall-@VERSION@-x86_64.AppImage && ./Snowfall-@VERSION@-x86_64.AppImage install-user`,
  then log out and back in once.
- **Windows:** run the installer (no administrator rights needed), or unpack the zip and run `snowfall.exe`.

From this version on, Snowfall checks for updates once a day and installs them with one click
(Windows installer and Linux `.deb`).
