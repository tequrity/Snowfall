<div align="center">

<img src="packaging/org.tequrity.snowfall.svg" width="96" alt="Snowfall icon">

# Snowfall

**Real snow on your desktop — it falls, piles up on windows and flies off when you shake them.**
**KDE Plasma (Linux) and Windows.**

![Plasma 6.3](https://img.shields.io/badge/KDE_Plasma-6.3_Wayland-1d99f3?logo=kde&logoColor=white)
![Windows](https://img.shields.io/badge/Windows-10_·_11-0078d4)
![Version](https://img.shields.io/badge/version-1.4.1-4c8)
![Packages](https://img.shields.io/badge/packages-.deb_·_AppImage_·_setup.exe_·_zip-777)
![Languages](https://img.shields.io/badge/languages-English_·_Ukrainian-777)

</div>

![Drifts on windows](docs/guides/img/drifts.png)

## What it does

| | |
|---|---|
| ❄ **Falls like real snow** | three depth layers, swaying flakes, smooth gusty wind, drawn at your monitor's refresh rate |
| 🏔 **Piles up** | drifts grow on window tops (all / only inactive / only the active window) and on the panel or taskbar |
| 🫨 **Shake it off** | jerk or shake a window by its title bar and the snow flies off with the window's momentum; a calm drag carries it along |
| 🌡 **Never buries you** | max drift height, melting, *Shake all* / *Clear all snow* buttons, hidden over fullscreen games and videos |
| 🎛 **One click** | ❄ button on the Plasma panel or ❄ icon next to the Windows clock; settings window with live preview |
| 🌐 **Two languages** | English by default; Ukrainian is one click away in the settings |

## Downloads

| System | Install | Without installing |
|---|---|---|
| KDE Plasma 6.3, Wayland (Debian 13 or similar) | `snowfall_<version>_amd64.deb` | `Snowfall-<version>-x86_64.AppImage` |
| Windows 10 / 11 (64-bit) | `Snowfall-<version>-windows-setup.exe` | `Snowfall-<version>-windows-portable.zip` |

## Install on Linux

Snowfall is a KWin effect, so it needs **KDE Plasma 6.3 on Wayland**.

### Package (.deb) — recommended

```bash
sudo apt install ./snowfall_1.4.1_amd64.deb
snowfall on
```

Expected: `Snow is falling ❄`. Then add the panel button: right-click the panel → **Add or Manage Widgets…** →
search **Snowfall** → drag it to the panel.

### Portable (AppImage) — no root

```bash
chmod +x Snowfall-1.4.1-x86_64.AppImage
./Snowfall-1.4.1-x86_64.AppImage install-user
```

It lists exactly what will be created in your home folder and asks for confirmation. **Log out and back in once**:
KWin only discovers effects in the home folder at login. Remove it later with `snowfall uninstall-user`.

## Install on Windows

### Installer — recommended

1. Run `Snowfall-1.4.1-windows-setup.exe`. It installs for your user only, no administrator password is needed.
2. Windows SmartScreen may say *Windows protected your PC*, because the installer is not signed:
   click **More info** → **Run anyway**.
3. Keep the ticks you want: *Start Snowfall with Windows*, *The snowfall command in the terminal*.
4. Snow starts at the end. The ❄ icon appears next to the clock (if it is hidden, click the **^** arrow).

A new version installs over the old one and keeps your settings. Uninstall from **Settings → Apps**;
you are asked whether to delete the settings too.

### Portable (zip) — nothing is installed

1. Unpack `Snowfall-1.4.1-windows-portable.zip` anywhere, for example onto a USB stick.
2. Run `snowfall.exe` in the `Snowfall-1.4.1` folder.

Settings are kept next to the program in `data\snowfall.ini`. To update, replace the folder's files and keep
`data\`.

![Snow on a Windows desktop](docs/guides/img/windows-desktop.png)

## Use

- **Linux panel button ❄** — click: snow on/off · middle-click: settings · right-click: settings, shake, restart, clear.
- **Windows icon ❄ next to the clock** — click: snow on/off · right-click: shake, clear, settings,
  *Start with Windows*, quit.
- **Settings** — the *Snowfall* entry in the application menu / Start menu, or `snowfall`. Every change applies
  immediately. Press <kbd>F1</kbd> for help. The interface language is chosen under **Appearance → Language**.

![Settings](docs/guides/img/settings-light.png)

- **Command line** (the same on both systems)

```bash
snowfall toggle          # same as the ❄ button
snowfall status          # "snowing" / "off", exit code 0 / 1
snowfall shake           # throw the snow off every window
snowfall clear           # remove all snow
snowfall restart         # Linux: after an update, run the new version without logging out
```

Full reference: [docs/operations.md](docs/operations.md) · How-to guides: [docs/guides/](docs/guides/)

## Updates

Snowfall asks GitHub once a day whether a newer release exists (turn it off under **Updates** in the settings;
nothing but the release query is sent). **Update to …** then:

- **Windows installer** — downloads the new installer, checks its SHA-256 against the release's `SHA256SUMS`,
  updates and restarts Snowfall; settings stay;
- **Linux .deb** — downloads the package, checks it the same way, asks for your password once (`pkexec apt-get
  install`) and restarts the effect, no logging out;
- **AppImage, Windows portable** — opens the download page.

## Build from source

Linux packages are built on Debian 13 with KDE Plasma 6.3:

```bash
sudo apt install build-essential cmake ninja-build extra-cmake-modules kwin-dev qt6-base-dev \
     qt6-declarative-dev qt6-l10n-tools libkf6config-dev libkf6coreaddons-dev libkf6windowsystem-dev
./snowfall.sh test       # unit tests
./snowfall.sh dev        # try it in a nested KWin window, your session is not touched
./snowfall.sh build      # builds/snowfall_<ver>_amd64.deb and builds/Snowfall-<ver>-x86_64.AppImage
```

The Windows packages are built from Linux, inside a Windows virtual machine
(`./snowfall.sh build windows`; see [docs/operations.md](docs/operations.md#windows-build)).

Architecture: [docs/architecture.md](docs/architecture.md).

## Known limits

- Linux: Plasma **Wayland** session only; X11 and other desktops are not supported. The effect is tied to the
  KWin version it was built for: after a KWin update, update Snowfall too (the `.deb` declares this, so apt tells you).
- Windows: snow is always drawn above windows (*Only on the desktop, behind windows* is Linux-only). The packages
  are not code-signed, so SmartScreen warns on first start.

## License

[MIT](LICENSE) © 2026 tequrity
