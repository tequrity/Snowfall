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

The engine does not call `detectWindowSource()` directly but runs a `SourceSupervisor` (`supervisor.cpp`): detection
once, and if that had to settle for `none` although the order names a better source, those sources are tried again
after 1, 2, 4, 8 and then every 10 s until one starts (see below). `tests/sources/dump-windows` uses the same
supervisor.

## Startup order and restarts

At login the session starts autostart entries while the desktop is still coming up, and desktops restart parts of
themselves while snowfall runs. What snowfall does in each case, and why:

| Situation | Behaviour | Why |
|---|---|---|
| Snowfall is up before the compositor's service: KWin's D-Bus name, the GNOME extension, the Sway / i3 / Hyprland IPC socket | detection ends on `none` (snow on the ground only); the supervisor retries the better sources with a growing interval and switches to the first that starts. Each new failure reason is logged once | the race lasts seconds; polling a missing D-Bus name or socket is cheap; no restart of snowfall needed |
| Same, on X11 (Xfce, Plasma X11, …): the window manager starts after snowfall | `x11` starts as soon as the display opens and reads the EWMH lists once the WM publishes them; no supervisor retry, `x11` counts as working | root property changes announce the WM |
| X11 window manager replaced by another (`openbox --replace`, back to `xfwm4 --replace`) | `x11` follows: the new WM's lists and frames arrive through root property changes; while no WM publishes lists the last picture stays | the windows are the same X windows |
| KWin restarts (`kwin_x11 --replace`, a crash, `kwin_wayland_wrapper` starting a new `kwin_wayland`) or the script is unloaded behind our back | the `kwin` source watches the owner of `org.kde.KWin` and loads its script into the new KWin; a watchdog also reloads it when the 1 s heartbeat has been silent for 3 s and KWin says it is not loaded. The last picture stays meanwhile | the script lives inside KWin and dies with it |
| GNOME extension disabled, or GNOME Shell restarts (X11) / crashes | the `gnome` source drops its picture at once (screens only, no drifts on frames that may move unseen) and asks `GetWindows()` as soon as the name has a new owner | the extension only signals changes, so a new owner would otherwise stay silent until something moves |
| The extension is enabled while snowfall runs (it was known to the shell already) | picked up by the supervisor retry (from `none`) or the owner watcher (from `gnome`) | a newly *installed* extension still needs the next login on Wayland: the shell has to find it first |
| Sway / i3 IPC connections drop (`i3-msg restart` re-execs on the same socket) | the `sway` source reconnects to the same path (250 ms, doubling to 4 s), re-subscribes and re-reads; the last picture stays meanwhile | i3 keeps the socket path; sway's path contains its pid, so a new sway is a new session anyway |
| Hyprland restarts | requests open a new connection every poll, so the 4/s poll resumes by itself; the event socket is not reconnected | a Hyprland restart ends the Wayland session; not in Debian 13, only unit-tested |
| The Wayland compositor exits | Qt ends the daemon ("The Wayland connection broke"); the next login's autostart starts it again | the session is gone |
| The Wayland compositor restarts and keeps its socket (`kwin_wayland_wrapper`, with `QT_WAYLAND_RECONNECT=1` that Plasma sets) | the daemon reconnects, rebuilds its surfaces on the new outputs, and the `kwin` source loads its script into the new KWin | Plasma 6 recovers from KWin crashes this way |
| No display can be reached when `snowfall daemon` starts | with `--background` (autostart) it waits up to 30 s (`SNOWFALL_DISPLAY_WAIT=<s>` overrides) for `WAYLAND_DISPLAY` / `DISPLAY` to accept a connection, without it gives up at once: then it prints why and exits with code 2 | Qt would abort with a core dump and a misleading "reinstall" hint; an endless wait would hide a broken session, and the session's autostart or a service manager can start it again |

`snowfall stats` shows the result: `windowSource` is the source in use (it can change once, from `none`),
`knowsWindows` is true only while the engine draws with that source's picture (false before the X11 WM is up, while
the GNOME extension is off, or on `none`), and `windowSourceLog` lists every attempt.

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
  safety, and the restart cases: a fake sway that goes away and comes back on the same socket, a fake KWin and a
  fake GNOME extension on a private `dbus-daemon` (KWin replaced by a new instance, the script unloaded, the
  extension disabled and enabled), the supervisor switching from `none` once the session's source starts. It runs
  with `DBUS_SESSION_BUS_ADDRESS` pointing nowhere, so it can never reach a desktop's KWin or Shell (the D-Bus cases
  skip when no `dbus-daemon` is usable).
- Live compositors, never the host desktop: `tests/sources/container.sh [x11|sway|kwin|gnome|hyprland|all]` runs each script
  in `snowfall-dev:debian13-b` (built from `tests/sources/dev-image.Dockerfile` when missing) with the worktree
  mounted, private `XDG_RUNTIME_DIR`, private D-Bus, and no inherited `DISPLAY` / `WAYLAND_DISPLAY`. Each script
  prints `ok:` / `FAIL:` and takes a few seconds. `tests/sources/dump-windows` prints what a source sees as JSON
  (after the first wait and after every `--then` step). Each script also covers the startup order and restarts of
  its desktop: x11 — xfwm4 → openbox → xfwm4 replaced under a running source; sway — IPC socket appearing late, sway
  restarted behind a fixed socket path; kwin — KWin killed and started again, KWin coming up after the source;
  gnome — extension off (picture dropped), on after the start, GNOME Shell restarted.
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
