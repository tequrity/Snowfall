<div align="center">

<img src="packaging/org.tequrity.snowfall.svg" width="96" alt="Snowfall icon">

# Snowfall

**Real snow on your desktop — it falls, piles up on windows and flies off when you shake them.**
**Any Linux desktop and Windows.**

![Linux](https://img.shields.io/badge/Linux-Plasma_·_GNOME_·_Xfce_·_Sway_·_Hyprland_·_…-1d99f3?logo=linux&logoColor=white)
![Windows](https://img.shields.io/badge/Windows-10_·_11-0078d4)
![Version](https://img.shields.io/badge/version-1.6.0-4c8)
![Packages](https://img.shields.io/badge/packages-.deb_·_.rpm_·_Arch_·_AppImage_·_setup.exe_·_zip-777)
![Languages](https://img.shields.io/badge/languages-English_·_Ukrainian-777)
[![CI](https://github.com/tequrity/Snowfall/actions/workflows/ci.yml/badge.svg)](https://github.com/tequrity/Snowfall/actions/workflows/ci.yml)

</div>

![Drifts on windows](docs/guides/img/drifts.png)

![Fireflies](docs/guides/img/fireflies.png)

## What it does

| | |
|---|---|
| ❄ **Falls like real snow** | three depth layers, swaying flakes, smooth gusty wind, drawn at your monitor's refresh rate |
| ✨ **Colours, glow, fireflies** | any colour or a multicoloured garland; flakes can glow and light up what is below them, twinkle each on its own, in a wave or all together, or turn into fireflies that fly around and never settle |
| 🏔 **Piles up** | drifts grow on window tops (all / only inactive / only the active window) and on the panel or taskbar |
| 🫨 **Shake it off** | jerk or shake a window by its title bar and the snow flies off with the window's momentum; a calm drag carries it along |
| 🌡 **Never buries you** | max drift height, melting, *Shake all* / *Clear all snow* buttons, hidden over fullscreen games and videos |
| 🎛 **One click** | ❄ button on the Plasma panel, ❄ icon in the tray or next to the Windows clock; settings window with live preview |
| 🖥 **Every desktop** | KDE Plasma, GNOME, Xfce, Cinnamon, MATE, LXQt, Budgie, Sway, Hyprland, i3, Openbox — Wayland and X11 |
| 🔏 **Signed updates** | checks GitHub once a day; installs only files whose signature and checksum match |
| 🌐 **Two languages** | English by default; Ukrainian is one click away in the settings |

## Downloads

Get the files from the [latest release](https://github.com/tequrity/Snowfall/releases/latest).

| System | Install | Without installing |
|---|---|---|
| Debian 13 | `snowfall_<version>_amd64.deb` | `Snowfall-<version>-x86_64.AppImage` |
| Ubuntu 26.04 LTS / 26.10 | `snowfall_<version>_ubuntu26.04_amd64.deb` / `…_ubuntu26.10_amd64.deb` | AppImage |
| Fedora 45 / 44 | `snowfall-<version>-1.fc45.x86_64.rpm` / `….fc44.x86_64.rpm` | AppImage |
| openSUSE Tumbleweed | `snowfall-<version>-1.tw.x86_64.rpm` | AppImage |
| Arch Linux | `snowfall-<version>-1-x86_64.pkg.tar.zst` | AppImage |
| Other Linux (Ubuntu 24.04, Linux Mint 22, …) | — | `Snowfall-<version>-x86_64.AppImage` |
| Windows 10 / 11 (64-bit) | `Snowfall-<version>-windows-setup.exe` | `Snowfall-<version>-windows-portable.zip` |

The AppImage needs glibc 2.39 or newer (2024 and later distributions).

## How the snow is drawn on Linux

- **KDE Plasma 6.3 (Debian 13 package):** a KWin effect draws the snow inside the compositor. It can also put
  snow *behind* windows.
- **Everywhere else** (GNOME, Xfce, Sway, Hyprland, other Plasma versions, the AppImage): Snowfall draws the snow
  in its own transparent layer on top of the screen. Clicks pass through it. Snowfall picks this by itself; the
  settings window shows which one is in use at the very bottom.
- **GNOME:** to let snow pile up on windows, install the small companion extension once from the settings window
  and log out and in. See [snow on GNOME, Xfce, Sway and other desktops](docs/guides/other-desktops.md).
- **X11 desktops** need a compositor (Xfce, Cinnamon, MATE and Budgie have one; Openbox and i3 need `picom`).

## Install on Linux

### Package — recommended

| System | Command |
|---|---|
| Debian, Ubuntu | `sudo apt install ./snowfall_1.6.0_amd64.deb` |
| Fedora | `sudo dnf install ./snowfall-1.6.0-1.fc45.x86_64.rpm` |
| openSUSE Tumbleweed | `sudo zypper install --allow-unsigned-rpm ./snowfall-1.6.0-1.tw.x86_64.rpm` |
| Arch Linux | `sudo pacman -U ./snowfall-1.6.0-1-x86_64.pkg.tar.zst` |

Then:

```bash
snowfall on
```

Expected: `Snow is falling ❄`. On KDE Plasma you can add the panel button: right-click the panel →
**Add or Manage Widgets…** → search **Snowfall** → drag it to the panel. Tick **Start Snowfall at login** in the
settings window so the snow comes back after you log in.

### Portable (AppImage) — no root

```bash
chmod +x Snowfall-1.6.0-x86_64.AppImage
./Snowfall-1.6.0-x86_64.AppImage install-user
```

It lists exactly what will be created in your home folder and asks for confirmation. Remove it later with
`snowfall uninstall-user`.

## Install on Windows

### Installer — recommended

1. Run `Snowfall-1.6.0-windows-setup.exe`. It installs for your user only, no administrator password is needed.
2. Windows SmartScreen may say *Windows protected your PC*, because the installer is not signed yet
   (see the [code signing policy](CODE_SIGNING.md)): click **More info** → **Run anyway**.
3. Keep the ticks you want: *Start Snowfall with Windows*, *The snowfall command in the terminal*.
4. Snow starts at the end. The ❄ icon appears next to the clock (if it is hidden, click the **^** arrow).

A new version installs over the old one and keeps your settings. Uninstall from **Settings → Apps**;
you are asked whether to delete the settings too.

### Portable (zip) — nothing is installed

1. Unpack `Snowfall-1.6.0-windows-portable.zip` anywhere, for example onto a USB stick.
2. Run `snowfall.exe` in the `Snowfall-1.6.0` folder.

Settings are kept next to the program in `data\snowfall.ini`. To update, replace the folder's files and keep
`data\`.

![Snow on a Windows desktop](docs/guides/img/windows-desktop.png)

## Use

- **Plasma panel button ❄** — click: snow on/off · middle-click: settings · right-click: settings, shake, restart, clear.
- **Tray icon ❄** (Windows, and Linux desktops with a tray) — click: snow on/off · right-click: shake, clear,
  settings, start at login, quit.
- **Settings** — the *Snowfall* entry in the application menu / Start menu, or `snowfall`. Every change applies
  immediately. Press <kbd>F1</kbd> for help. The interface language is chosen under **Appearance → Language**.

![Settings](docs/guides/img/settings-light.png)

- **Command line** (the same on every system)

```bash
snowfall toggle          # same as the ❄ button
snowfall status          # "snowing" / "off", exit code 0 / 1 (--json for details)
snowfall shake           # throw the snow off every window
snowfall clear           # remove all snow
snowfall restart         # after an update, run the new version without logging out
```

Full reference: [docs/operations.md](docs/operations.md) · How-to guides: [docs/guides/](docs/guides/)

## Updates

Snowfall asks GitHub once a day whether a newer release exists (turn it off under **Updates** in the settings;
nothing but the release query is sent). Every release carries `SHA256SUMS` and its Ed25519 signature
`SHA256SUMS.sig`. Snowfall installs a file only if the signature matches the key built into it **and** the file
matches its checksum; otherwise it only opens the release page. **Update to …** then:

- **Windows installer** — installs the new version over the old one and restarts Snowfall; settings stay;
- **Linux packages** — picks the package for your distribution, asks for your password once (`pkexec` with apt,
  dnf, zypper or pacman) and restarts the snow, no logging out;
- **AppImage** — replaces the AppImage file in place;
- **Windows portable** — opens the download page.

*Install updates automatically when no password is needed* (off by default) installs them without asking where
that is possible (the AppImage and the Windows installer).

To check a download by hand:

```bash
sha256sum -c --ignore-missing SHA256SUMS
```

## Build from source

```bash
./snowfall.sh build linux    # host .deb and AppImage in builds/ (build deps: packaging/ci/debian.Dockerfile)
./snowfall.sh build distros  # every distribution's package, built in containers (Docker)
./snowfall.sh test           # unit tests
./snowfall.sh dev            # try it in a nested KWin window, your session is not touched
```

The Windows packages are built from Linux, inside a Windows virtual machine
(`./snowfall.sh build windows`; see [docs/operations.md](docs/operations.md#windows-build)), and in GitHub Actions.

Architecture: [docs/architecture.md](docs/architecture.md) · Packaging: [docs/dev/packaging.md](docs/dev/packaging.md).

## Known limits

- **Snow behind windows** needs the KWin effect, so it exists only with the Debian 13 package on KDE Plasma 6.3.
- **GNOME:** snow piles up on windows only with the companion extension (installed from the settings window, one
  log out and in). No tray icon without the *AppIndicator* extension.
- **X11 without a compositor:** the snow stays hidden (a transparent layer would black out the screen).
- **After an update** run `snowfall restart` (the update button does it for you).
- **Windows:** snow is always drawn above windows. The packages are not code-signed yet, so SmartScreen warns on
  first start.

## License

[MIT](LICENSE) © 2026 tequrity
