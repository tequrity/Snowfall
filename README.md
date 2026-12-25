<div align="center">

<img src="packaging/org.tequrity.snowfall.svg" width="96" alt="Snowfall icon">

# Snowfall · Снігопад

**Real snow on your KDE Plasma desktop — it falls, piles up on windows and flies off when you shake them.**

![Plasma 6.3](https://img.shields.io/badge/KDE_Plasma-6.3-1d99f3?logo=kde&logoColor=white)
![Wayland](https://img.shields.io/badge/session-Wayland-555)
![Version](https://img.shields.io/badge/version-1.3.2-4c8)
![Packages](https://img.shields.io/badge/packages-.deb_·_AppImage-777)

</div>

![Drifts on windows](docs/guides/img/drifts.png)

## What it does

| | |
|---|---|
| ❄ **Falls like real snow** | three depth layers, swaying flakes, smooth gusty wind — drawn by KWin itself at your monitor's refresh rate |
| 🏔 **Piles up** | drifts grow on window tops (all / only inactive / only the active window) and on the panel |
| 🫨 **Shake it off** | jerk or shake a window by its title bar — the snow flies off with the window's momentum; a calm drag carries it along |
| 🌡 **Never buries you** | max drift height, melting, *Shake all* / *Clear* buttons, hidden over fullscreen games and videos |
| 🎛 **One click** | ❄ button on the panel; settings window with live preview |

## Install

Snowfall is a KWin effect, so it needs **KDE Plasma 6.3 on Wayland** (Debian 13 or similar).

### Package (.deb) — recommended

```bash
sudo apt install ./snowfall_1.3.2_amd64.deb
snowfall on
```

Expected: `Сніг пішов ❄`. Then add the panel button: right-click the panel → **Add or Manage Widgets…** →
search **Снігопад** → drag it to the panel.

### Portable (AppImage) — no root

```bash
chmod +x Snowfall-1.3.2-x86_64.AppImage
./Snowfall-1.3.2-x86_64.AppImage install-user
```

It lists exactly what will be created in your home folder and asks for confirmation. **Log out and back in once** —
KWin only discovers effects from the home folder at login. Remove later with `snowfall uninstall-user`.

## Use

- **Panel button ❄** — click: snow on/off · middle-click: settings · right-click: settings, shake, clear.
- **Settings** — menu → *Снігопад*, or `snowfall`. Every change applies immediately. Press <kbd>F1</kbd> for help.

![Settings](docs/guides/img/settings-light.png)

- **Command line**

```bash
snowfall toggle          # same as the panel button
snowfall status          # "йде" / "вимкнено", exit code 0 / 1
snowfall shake           # throw the snow off every window
snowfall clear           # remove all snow
snowfall restart         # after an update: run the new version without logging out
```

Full reference: [docs/operations.md](docs/operations.md) · How-to guides: [docs/guides/](docs/guides/)

## Build from source

```bash
sudo apt install build-essential cmake ninja-build extra-cmake-modules kwin-dev qt6-base-dev \
     qt6-declarative-dev libkf6config-dev libkf6coreaddons-dev libkf6windowsystem-dev
./snowfall.sh test       # unit tests
./snowfall.sh dev        # try it in a nested KWin window, your session is not touched
./snowfall.sh build      # builds/snowfall_<ver>_amd64.deb and builds/Snowfall-<ver>-x86_64.AppImage
```

Architecture: [docs/architecture.md](docs/architecture.md).

## Known limits

- Plasma **Wayland** session only; X11 and other desktops are not supported.
- The effect is tied to the KWin version it was built for. After a KWin update, rebuild/update Snowfall
  (the `.deb` declares this, so apt will tell you).
