# Linux window sources

The overlay engine (1.5) draws snow above every desktop, so it has to be told where the windows are. Every desktop
tells it differently; each way is a `WindowSource` (`src/linux/windowsource.h`, the contract) in the static library
`snowfallsources` (`src/linux/sources/`). The engine only ever sees a `DesktopSnapshot`: windows bottom→top, screens
with their available area, `valid` once the first complete picture arrived.

| Source | Desktops | How | Live-tested in the container | Only unit-tested |
|---|---|---|---|---|
| `kwin` | Plasma 5.27 / 6.x, Wayland and X11, when the Snowfall KWin effect cannot be used | KWin script `kwin-windows.js` loaded over D-Bus, pushes JSON to `org.tequrity.snowfall.Windows /Windows update(s)` | KWin 6.3.6 (`kwin_wayland --virtual`; also three outputs at 100/150/125 % with a negative offset) | Plasma 5 API (script run in `QJSEngine` against a mocked `workspace`) |
| `sway` | Sway, i3 | IPC socket `$SWAYSOCK` / `$I3SOCK`: `get_tree`, `get_workspaces`, `get_outputs`, subscribe to window/workspace/output | sway 1.10 headless (also three outputs at 100/150/125 %, negative offset, stacked) | i3 (same protocol; untested live) |
| `hyprland` | Hyprland | `.socket.sock` (`j/clients`, `j/monitors`, `j/activewindow`), events on `.socket2.sock` | Hyprland 0.57.2 in a QEMU guest (Arch image, below), three monitors at 100/125/150 % | Hyprland before 0.40 (`/tmp/hypr`), old bool `fullscreen`, special workspaces, groups (hand-written JSON + fake sockets) |
| `gnome` | GNOME Shell 45–50, Wayland and X11 | companion extension `gnome-extension/snowfall@tequrity.github.io` on the session bus | GNOME Shell 48.7 headless | GNOME 45–47, 49, 50 (extension run in `QJSEngine` against a mocked shell) |
| `x11` | EWMH window managers: Xfce, Cinnamon, MATE, LXQt, Budgie, Plasma X11, i3, Openbox, … | own xcb connection: `_NET_CLIENT_LIST_STACKING`, `_NET_FRAME_EXTENTS`, `_GTK_FRAME_EXTENTS`, struts, RandR 1.5 monitors | xfwm4 and openbox on Xvfb; three RandR monitors of different sizes on sway's Xwayland | struts per monitor, CSD shadows, workarea fallback (fake X server) |
| `none` | anything else | `QGuiApplication::screens()` only, `knowsWindows() == false` | used as fallback in the GNOME test | — |

## Detection

`detectWindowSource()` (`detect.cpp`) builds an order from the environment and starts the first source that works
(`x11` starts as soon as the display opens, even before the window manager publishes EWMH lists: at login the WM
often comes up after snowfall, and the source picks it up from root property changes);
every attempt is one line in `log` (shown by `snowfall stats` / the daemon journal):

1. `SNOWFALL_WINDOW_SOURCE=<name>` — that source, then `none` (unknown names are ignored).
2. `HYPRLAND_INSTANCE_SIGNATURE` → `hyprland`; `SWAYSOCK` or `I3SOCK` → `sway`.
3. `XDG_CURRENT_DESKTOP` contains `KDE` → `kwin`; contains `GNOME` (also `ubuntu:GNOME`) → `gnome`.
4. `DISPLAY` set and an X11 session (`XDG_SESSION_TYPE=x11`, or no session type and no `WAYLAND_DISPLAY`) → `x11`.
   Under an unknown Wayland compositor `DISPLAY` points at Xwayland, which knows only X11 clients: not used.
5. `none` — always last, never fails.

Detection does not decide between the KWin *effect* and the overlay: the app does that before it starts the engine.

## Threading contract for the engine

- Create the source and call `start()` in a thread that runs a Qt event loop (the GUI thread is simplest). All
  internal QObjects are children of the source, so `moveToThread()` before `start()` works for a worker thread.
  Destroy it in the same thread (the KWin source unloads its script with a blocking D-Bus call).
- `start()` blocks: KWin up to 3 s (waits for the script's first report), Sway/Hyprland/GNOME up to ~0.5–1 s per
  request when the compositor hangs. After `start()` refreshes run in that thread; Sway and Hyprland requests are
  synchronous on local sockets (≤ 500 ms timeouts), so put those on a worker thread if the GUI thread must never stall.
- `snapshot()` is thread-safe (mutex + copy) and cheap enough for every frame.
- Every source derives from `CachedSource` (a `QObject`), which emits `changed()` in the source's thread after each new
  picture and counts `generation()`. Not part of `WindowSource`: reach it with `dynamic_cast<QObject *>(source)` if the
  engine wants to react instead of polling.
- `NoneSource` reads `QScreen`, so it needs a `QGuiApplication` and the GUI thread.
- Coordinates: logical pixels in one global space — except `x11`, which reports X device pixels (equal at scale 1;
  the engine divides by its scale factor there).

## Update rates

| Source | Trigger | Rate |
|---|---|---|
| kwin | the script listens to geometry/minimized/fullscreen/desktop/activity/stacking signals | ≤ 30/s (`QTimer` 33 ms), heartbeat 1/s |
| gnome | `position-changed`, `size-changed`, `restacked`, focus, workspace, monitors, work areas | ≤ 30/s (`GLib.timeout_add` 33 ms) |
| x11 | PropertyNotify / ConfigureNotify on the root and every client (properties cached until X reports a change) | coalesced to ≤ 30/s, cache dropped and rebuilt every 1 s |
| sway, hyprland | IPC events + an adaptive poll, because neither announces a window being dragged | 30/s while the picture changes, 4/s after 1 s of stillness |

Sources publish only complete, valid pictures; a garbled or missing answer keeps the last one.

## What counts as a window

Matches the KWin effect (`isSnowCatcher`): `normal` = normal application window or dialog. Panels, docks and the
desktop window are not reported (they shape `RawScreen::available` instead); menus, tooltips, notifications and
utility windows are reported with `normal = false` where the compositor lists them. The overlay's own windows are
never reported: app id / `WM_CLASS` `snowfall-overlay`, or the X property `_SNOWFALL_OVERLAY`.

Frames include the title bar and exclude client-side shadows: X11 adds `_NET_FRAME_EXTENTS` and subtracts
`_GTK_FRAME_EXTENTS`; sway's `rect` excludes the title bar, so `deco_rect.height` is added for `border normal`;
KWin `frameGeometry` and Mutter `get_frame_rect()` are already the visible frame.

## The JSON from KWin and GNOME

Both helpers send the same schema (`shelljson.h`), parsed by one function:

```json
{"windows": [{"id": "…", "x": 0, "y": 0, "w": 0, "h": 0, "appId": "…", "caption": "…", "normal": true,
              "minimized": false, "onCurrentDesktop": true, "fullscreen": false, "active": false}],
 "screens": [{"x": 0, "y": 0, "w": 0, "h": 0, "available": {"x": 0, "y": 0, "w": 0, "h": 0}}]}
```

The KWin script is written in ES5 (no `let`, arrow functions or template strings) because Plasma 5's QtScript engine
runs it too. It is built into the library as a resource and written to `$XDG_RUNTIME_DIR` before `loadScript`, so it
always matches the binary (an AppImage next to an older package); the installed copy in
`share/snowfall/kwin-windows.js` is for packagers and manual debugging.

## GNOME extension

`gnome-extension/snowfall@tequrity.github.io/` (ESM, `shell-version` 45–50, no prefs, draws nothing). CMake installs
it to `share/gnome-shell/extensions/<uuid>/`; it is also built in, and `installGnomeExtensionForUser()` copies it into
`$XDG_DATA_HOME/gnome-shell/extensions/` and enables it (`gnome-extensions enable`, falling back to adding it to
`org.gnome.shell enabled-extensions` with `gsettings`). It returns false — with a reason — when GNOME has user
extensions switched off (`disable-user-extensions`); it never switches that on by itself.

On Wayland GNOME Shell finds a newly installed extension only after the next login. Until then the `gnome` source
is unavailable and detection falls back (to `none` on Wayland: snow and ground, no windows).

## Tests

- Unit: `test_windowsources` (ctest) — parsers on recorded sway JSON (`tests/sources/fixtures/sway-*.json`, recorded
  by `RECORD_FIXTURES=1 tests/sources/container.sh sway`), recorded Hyprland 0.57.2 JSON
  (`hyprland-live-*.json`, `RECORD_FIXTURES=1 tests/sources/container.sh hyprland`), hand-written Hyprland/GNOME JSON
  in the real formats (older versions, special workspaces, groups), a fake
  X server, the KWin script (Plasma 5 and 6 mocks) and the GNOME extension (mocked `global`, `Meta`, `Gio`, `GLib`) in
  `QJSEngine`, fake Sway/Hyprland sockets, the GNOME installer with a fake command runner, detection rules, thread
  safety. It runs with `DBUS_SESSION_BUS_ADDRESS` pointing nowhere, so it can never reach a desktop's KWin or Shell.
- Live compositors, never the host desktop: `tests/sources/container.sh [x11|sway|kwin|gnome|hyprland|all]` runs each script
  in `snowfall-dev:debian13-b` (built from `tests/sources/dev-image.Dockerfile` when missing) with the worktree
  mounted, private `XDG_RUNTIME_DIR`, private D-Bus, and no inherited `DISPLAY` / `WAYLAND_DISPLAY`. Each script
  prints `ok:` / `FAIL:` and takes a few seconds. `tests/sources/dump-windows` prints what a source sees as JSON.
- Container quirks the scripts handle: no passwd entry for the host uid (a generated `/etc/passwd` is mounted —
  dbus-daemon and GNOME Shell need it); `kwin_wayland` has file capabilities that a container refuses to exec (a
  plain copy is run); GNOME Shell needs a system bus (an empty private one) and cannot start Xwayland (`--no-x11`);
  dconf is D-Bus activated, so `XDG_CONFIG_HOME` is set before the private bus starts.
- Hyprland cannot run in a plain container: Aquamarine always needs a GBM allocator from a DRM device, and its
  headless backend has none (`Cannot open backend: no allocator available`, also with `HYPRLAND_HEADLESS_ONLY`).
  `tests/vm/hyprland.sh` therefore builds in `snowfall-dev:hypr` (`packaging/ci/arch-hypr-dev.Dockerfile`: Arch at a
  fixed Arch Linux Archive date, Hyprland 0.57.2, its own kernel and a 9p initramfs) into `build-hypr/` and
  `tests/vm/boot.sh` boots that image's root file system read-only as a QEMU guest (KVM when `/dev/kvm` is usable)
  with a virtio GPU: KMS for Hyprland's DRM backend, Mesa's llvmpipe renders, seatd hands out the device. The source
  tree is shared read-write at the same path, the guest has no network, boots in a few seconds and powers off after the
  script. `tests/sources/hyprland.sh` adds headless outputs next to the GPU's `Virtual-1` with `hyprctl output create
  headless` (monitor rules in the Lua config give them scale and position). Hyprland 0.57 configs are Lua
  (`hl.monitor`, `hl.window_rule`) and `hyprctl dispatch` takes Lua (`hl.dsp.…`); the JSON of `j/clients` /
  `j/monitors` is unchanged. Frames are Hyprland's `at`/`size`, which exclude the border (2 px here).
