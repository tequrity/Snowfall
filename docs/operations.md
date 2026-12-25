# Operations

## Install, update, remove

| Task | `.deb` | AppImage |
|---|---|---|
| Install | `sudo apt install ./snowfall_X.Y.Z_amd64.deb` → `snowfall on` | `./Snowfall-X.Y.Z-x86_64.AppImage install-user` → log out / in |
| Update | `sudo apt install ./snowfall_<new>_amd64.deb` → `snowfall restart` (from 1.0.x to 1.1.0: one re-login) | run the new AppImage's `install-user` (replaces the old files) → log out / in |
| Remove | `snowfall off` → `sudo apt remove snowfall` | `snowfall uninstall-user` |
| Settings kept | `~/.config/snowfallrc` is never touched by install, update or removal | same |

Expected output of `snowfall on`: `Сніг пішов ❄` (stderr), exit code 0.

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
| `status [--json]` | prints `йде` / `вимкнено` (or JSON) | 0 = snowing, 1 = off, 2 = KWin unreachable |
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
| `snowfall on` → «KWin не зміг завантажити ефект» | AppImage install without re-login → log out / in. `.deb`: KWin was updated → install a Snowfall build for the new KWin |
| Snow stopped after a system update | same as above; `apt` refuses to upgrade KWin past the supported version while the `.deb` is installed, unless forced |
| Games/videos stutter | enable *Ховати сніг над повноекранними вікнами та іграми* |
| Everything is buried | lower max drift / ground height, raise melting, or `snowfall clear` |
| Check what the effect is doing | `snowfall stats` |

## Build

`./snowfall.sh build [deb|appimage|all]` → `builds/`. The `.deb` depends on `kwin-wayland` of the same
upstream patch version as the headers it was built with (`/usr/include/kwin/config-kwin.h`).
The AppImage runtime is downloaded once from a pinned release and checked by SHA-256.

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
snowfall on      # expected: «Сніг пішов ❄»; snowfall stats → the installed version
```

After the next login the home folder is no longer in KWin's plugin path (the env script was moved to the backup),
so the normal `snowfall` id is used again; the `snowfall_live` files can then be deleted.
