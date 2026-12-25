# Linux overlay engine (1.5)

Snow on Linux desktops that the Snowfall KWin effect cannot serve: GNOME, Sway, Hyprland, labwc, river, Wayfire,
COSMIC, Xfce/MATE/Cinnamon/i3 on X11, and Plasma when the effect is missing or built for another KWin. Mirrors the
Windows engine: the shared `Simulation`, one transparent click-through window per screen above everything, the
window layout from a `WindowSource` (docs/dev/window-sources.md).

## Which engine

`src/app/enginechoice.*`, asked once per process:

1. `SNOWFALL_ENGINE=overlay|kwin-effect` wins (tests, troubleshooting).
2. `XDG_CURRENT_DESKTOP` contains `KDE` **and** KWin lists the effect **and** it is loaded or
   `org.kde.kwin.Effects.isEffectSupported` says yes → the KWin effect, exactly as before 1.5.
3. Otherwise → overlay: `createBackend()` returns a `ChannelBackend` to `snowfall daemon`, started on demand
   (`snowfall on`, `snowfall` without arguments, `snowfall settings`).

`isEffectSupported` is meaningful because the loader's `isSupported()` (src/effect/loader.cpp) now also dlopens the
newest implementation and checks its KWin effect API version. A Plasma upgrade that breaks the installed effect
therefore falls back to the overlay instead of failing.

`snowfall daemon` exits at once if rule 2 picks the effect (unless forced): an autostart entry left from an overlay
period must never draw a second snow over the effect.

Visible in `snowfall status --json` (`engine`, `surface`, `windowSource`) and in the settings window's footer.

## Process

`snowfall daemon [--background]` = `runTray()` in src/app/trayapp.cpp, the same controller as the Windows tray app:
engine, `QSystemTrayIcon` (only if `isSystemTrayAvailable()` — GNOME without AppIndicator has none), control channel
(`$XDG_RUNTIME_DIR/snowfall-<WAYLAND_DISPLAY or DISPLAY>`, one per graphical session), settings window, daily update
check. Without a tray the process quits when nothing is visible any more (snow off and no settings window): it is
started again by `snowfall on`. Autostart: `~/.config/autostart/org.tequrity.snowfall.desktop` running
`<program> daemon --background` (`$APPIMAGE` when running from the AppImage), toggled in the tray menu and the
settings window ("Start Snowfall at login", shown only with the overlay engine). On/off is remembered as
`Enabled` in snowfallrc.

Before Qt starts, the daemon checks that `WAYLAND_DISPLAY` or `DISPLAY` accepts a connection (Qt would abort with a
core dump otherwise). With `--background` it waits up to 30 s for the compositor (`SNOWFALL_DISPLAY_WAIT=<seconds>`
overrides), then exits with code 2 and the reason on stderr. When the Wayland compositor exits, Qt ends the daemon;
when it restarts behind a kept socket (`kwin_wayland_wrapper`) and `QT_WAYLAND_RECONNECT=1` is set (Plasma does),
the daemon reconnects and rebuilds its surfaces. The window source's own restarts: docs/dev/window-sources.md,
"Startup order and restarts".

## Surfaces (src/linux/surface*.cpp, x11surface.cpp, layershellsurface.cpp)

The Qt platform must be chosen before `QApplication` exists, so `chooseOverlayPlatform()` runs first:
`SNOWFALL_SURFACE=layershell|x11` forces; with `WAYLAND_DISPLAY` the compositor's registry is asked for
`zwlr_layer_shell_v1` (plain libwayland-client) → `-platform wayland`, otherwise XWayland (`-platform xcb`, GNOME).

- **layershell**: `LayerShellQt::Window::get()` on each overlay only (the settings window stays a normal toplevel):
  layer overlay, anchored to all edges, exclusive zone −1 (also over panels), no keyboard, empty input region
  (`Qt::WindowTransparentForInput`), scope `snowfall-overlay`.
- **x11**: override-redirect ARGB window (`Qt::X11BypassWindowManagerHint`), empty input shape
  (`WindowTransparentForInput` → XFixes), WM_CLASS `snowfall-overlay`, `_SNOWFALL_OVERLAY=1`,
  `_NET_WM_BYPASS_COMPOSITOR=2`, re-raised every 500 ms. Without a compositing manager (`_NET_WM_CM_Sn` has no owner)
  an ARGB window would be opaque black, so the surfaces stay unmapped and `stats` carries a `problem` text; checked
  every second, so turning the compositor on later makes the snow appear.

KWin lists layer-shell surfaces in `workspace.stackingOrder` as `resourceClass=snowfall`, `normalWindow=true`,
`layer=9`; `Linux::isOwnOverlay()` drops such screen-sized windows of ours (and anything named `snowfall-overlay`)
so a window source that reports them cannot hide every drift.

## Coordinates and HiDPI

The simulation runs in the window sources' space: logical pixels on Wayland, X11 device pixels on X11.
`SurfacePolicy::simPerLogical()` is 1 on Wayland and the screen's device pixel ratio on X11; settings are scaled by
it (`scaledForDisplay`, as on Windows), so 200 % on X11 looks like 100 %. Each surface draws with its own
`devicePixelRatio()` — mixed-scale Wayland monitors are sharp. `compositorGeometry()` maps a `QScreen` into that space.

## Frames and threads

Everything except the window source lives on the GUI thread. A `PreciseTimer` at the primary screen's refresh rate
(7–33 ms) reads the source's snapshot, builds the world (`desktopmodel`), removes closed windows (`WindowTracker`),
steps the simulation once and calls `requestUpdate()` on each visible surface; Qt delivers the update when the
compositor's frame callback allows (swap interval 0, so a slow output never blocks the others). Screens hidden by a
fullscreen window are unmapped (no overlay above games); with every screen hidden the timer slows to 250 ms.

The window source is detected, started, run and destroyed on a `SourceThread` with its own event loop: KWin's and
GNOME's `start()` can block for seconds, sway/Hyprland refreshes are synchronous socket calls. The thread runs a
`SourceSupervisor`, which may replace `none` by the session's real source once that comes up; the engine reads the
current source every frame and only takes its mutex-protected `snapshot()` copy. While the thread is still detecting (`windowSource: "detecting"`) and for the
`none` source, the screens come from `QGuiApplication` in the engine's own coordinates.

## Renderer (src/linux/glrenderer.cpp)

`QOpenGLFunctions` on each surface's own context; GLSL 1.40 / ES 3.00 use the KWin shader texts as they are
(`Shader::Vertex`, `GlslFragmentHead`, `Body`, `GlslFragmentMain`), GLSL 1.20 / ES 1.00 get a small legacy head
around the same `Body`. Flakes: the Windows pixel shader's radial gradient. Drifts: heights in a 4096×1 RGBA8
texture, one quad per drift, scissored to `Simulation::visibleTopEdge` segments (the overlay is above every window).
Premultiplied alpha, cleared to transparent every frame.

## Performance

Measured in the dev container (Sway, 1920×1080, no GPU: Mesa llvmpipe rasterises on the CPU): about 36 % of one core
with 230 flakes and 38 % with 510 flakes at 57 fps — almost all of it software rasterisation of full-screen frames.
Not yet measured on a real GPU. Known cost: every frame redraws and presents whole screens (no damage regions).

## Tests

- `test_linuxdesktopmodel` (ground, panels, catchers, active-only, fullscreen, own overlay, closed windows, scaling),
  `test_enginechoice` (engine rules, autostart entry), `test_settingswindow_overlay` (the window with the overlay engine).
- `./snowfall.sh test --overlay [x11|sway|kwin|multimon-…]` → tests/overlay/run.sh: builds into `build-ct/` inside
  `snowfall-dev:debian13-a` (packaging/ci/debian13-dev-overlay.Dockerfile) and runs, each on a private D-Bus and
  runtime dir: Xvfb + xfwm4 (x11 surface, x11 source, drift, shake, click-through, no-compositor case with
  openbox, WM started after the daemon, xfwm4 → openbox → xfwm4 replaced while snowing), headless Sway (layer shell,
  sway source, drift, shake, hot-plugged 200 % output, IPC socket appearing late and dropping, compositor exit ends
  the daemon, daemon started before the compositor, no compositor at all), KWin `--virtual` (overlay chosen without
  the effect, kwin source, drift, script unloaded behind our back, KWin crashing under `kwin_wayland_wrapper` with
  the daemon reconnecting; KWin composites with QPainter in the container, so the surface is checked through a KWin
  script instead of a screenshot).
- Mixed monitors (`multimon-sway`, `multimon-kwin`, `multimon-x11`, also in the default run): three screens at 100 %,
  150 % and 125 %, one left of the origin (negative x) and lower, one stacked right below another. Each test asserts
  through `snowfall stats` that every screen has exactly one ground entry at its bottom edge across its whole width
  with snow on it, exactly one overlay surface covering it at the screen's pixel ratio (no gaps, no overlap), that
  the screen below gets as much snow per pixel as the one above, and that a window on the 150 % screen gets a drift;
  sway also checks every output's screenshot (flakes, ground, the drift on the window), KWin its layer surfaces
  through a KWin script. KWin's scales and positions are written into `kwinoutputconfig.json` between two starts
  (`--virtual --output-count 3` makes equal outputs side by side). X11 runs on the rootless Xwayland of a headless
  sway, whose outputs become RandR monitors (Xvfb keeps one monitor and ignores `xrandr --setmonitor`), with
  `QT_SCREEN_SCALE_FACTORS` per monitor to exercise `compositorGeometry()`'s device-pixel mapping.
- Hyprland (`./snowfall.sh test --overlay hyprland`, also in the default run): tests/overlay/hyprland.sh in the QEMU
  guest of tests/vm/ (see docs/dev/window-sources.md, Tests): overlay chosen, layer-shell surface (checked with
  `hyprctl layers`), hyprland source, ground at the output's bottom, flakes in a `grim` screenshot, drift on a
  floating window, shake, then a 125 % monitor at a negative offset and a 150 % one below `Virtual-1` added while
  snowing: a ground at each monitor's bottom edge, a drift on the window moved to the 125 % monitor, flakes on both.
- `snowfall stats` carries, per `ground` entry, the screen rectangle (`x`, `y`, `w`, `h`) and the snow on it
  (`volume`), and a `surfaces` list (rectangle, `dpr`, `visible`), all in simulation coordinates.
- `kwin_wayland` is copied before running in the container: its file capability (cap_sys_nice) cannot be granted
  there.

## Known limits

- Over windows only: "behind windows" is hidden in the settings (`supportsBehindWindows()` is false).
- GNOME: the gnome window source needs the companion Shell extension (offered in the settings window, active after a
  re-login); until then snow lies only on the ground. The overlay is an XWayland window there.
- After an in-app update the running daemon keeps the old code until `snowfall restart` (which starts a fresh process).
- Packaging (.deb / AppImage) still targets Plasma only: dependencies on kwin-wayland and KF6, no LayerShellQt bundled.
