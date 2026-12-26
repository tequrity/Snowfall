# Architecture

Two systems, one program: the physics, the settings window, the CLI and the drift shader are shared. On KDE Plasma
KWin draws the snow (an effect); on Windows and on every other Linux desktop Snowfall draws it itself in click-through
overlay windows (the overlay engine, see docs/dev/overlay-engine.md).

```
src/core/     pure logic, no KWin / OpenGL / Win32 — unit tested
  settings    Settings ⇄ a SettingsStore (KConfigStore: ~/.config/snowfallrc; QSettingsStore: snowfall.ini), ranges, migrations
  i18n.h      I18n::tr — every user-visible text, one translation context "snowfall"
  wind        smooth swing + random gusts (strength, gustiness, direction)
  drift       per-edge heightmap in 2 px columns: add, settle (diffusion + angle of repose + end caps), melt, shake;
              snow above the max height slides off the nearer end (never through the window)
  shake       window position → smoothed velocity/acceleration → fraction of the drift that comes off
  simulation  flakes (3 depth layers + loose snow), screens, windows in stacking order, visibility of top edges,
              landing, ground drifts, spills (loose snow lands with its real volume; the Accumulation
              multiplier applies to fresh flakes only); SnowBudget books every source and sink of snow so the
              physics tests can prove it is conserved (docs/dev/testing.md); Motion::Hover (fireflies) flies
              regular flakes along smooth loops in the air of their screen and never lands them
  look        colour, brightness, glow and twinkling of every flake at a moment → sprites (halos first, then
              flakes) and the drift tint; styles (Snow, Fireflies, Garland). Shared by all three renderers, own
              random stream so the look never changes where snow falls
src/effect/   loader.cpp → snowfall.so (what KWin loads; opens the newest libsnowfall-effect-<ver>.so on every load)
              impl.cpp + the rest → libsnowfall-effect-<ver>.so (the effect itself, -Bsymbolic, hidden visibility)
  snowfalleffect  feeds Simulation from KWin (outputs, stackingOrder, active window, fullscreen, the bottom
                  panel's visible rect from its blur/contrast region),
                  steps it once per presentation time, paints, exposes D-Bus /Snowfall (org.tequrity.Snowfall)
  renderer        OpenGL: flakes and halos from Look::sprites with Shader::FlakeBody in one draw call (KWin's
                  two vertex attributes carry (x, y, u, v) and (r, g, b, ±alpha)); without that shader the old
                  white sprite texture in 4 alpha buckets; drifts with the shared shader body
src/app/      `snowfall` binary: CLI + Qt Widgets settings window, shared by both systems
  snowbackend     SnowBackend: what the window and CLI need (on/off, restart, reconfigure, shake, clear, stats)
  effectcontrol   Linux SnowBackend: KWin over D-Bus
  enginechoice    Linux: KWin effect (Plasma, effect installed and loadable) or overlay engine; SNOWFALL_ENGINE forces
  controlchannel  ControlServer in the tray process / `snowfall daemon`, ChannelBackend for the CLI (QLocalSocket, one
                  JSON line per request; channel `snowfall-<user>` on Windows, $XDG_RUNTIME_DIR/snowfall-<display> on Linux)
  trayapp         the process that draws the snow itself (Windows tray app, Linux `snowfall daemon`): engine, ❄ tray
                  icon when the desktop has a tray, settings window, control channel, update check
  autostart       HKCU Run (Windows) / ~/.config/autostart/org.tequrity.snowfall.desktop (Linux overlay)
  settingsfile    which settings file: snowfallrc / %APPDATA%\Snowfall\snowfall.ini / data\snowfall.ini (portable)
  language        English / Ukrainian: loads translations/snowfall_uk.qm and Qt's qtbase_uk.qm (both built in)
  userinstall     AppImage install into the home folder (Linux)
src/linux/    the Linux overlay engine (static library snowfalllinux), see docs/dev/overlay-engine.md
  desktopmodel    DesktopSnapshot (from a window source) → DesktopWorld: catchers, ground on the bottom panel, fullscreen
  surface         one click-through overlay per screen: layer shell "overlay" layer (Wayland) or ARGB override-redirect
                  window (X11/XWayland); chooseOverlayPlatform() picks the Qt platform before Qt starts
  glrenderer      OpenGL / GLES (QOpenGLFunctions): flakes, drifts with the shared shader body (snowshader.h)
  engine          GUI thread: frame timer + requestUpdate, window source on its own thread, stats
src/linux/sources/  where the windows are on Linux desktops without the KWin effect (static library snowfallsources,
              see docs/dev/window-sources.md): kwin (KWin script over D-Bus), sway/i3 IPC, Hyprland IPC, gnome (the
              companion Shell extension in gnome-extension/), x11 (EWMH via xcb), none (screens only);
              detectWindowSource() picks one from the session environment
src/windows/  the Windows engine (static library snowfallwin) and the tray app
  desktopmodel    DesktopSnapshot (windows top→bottom, monitors) → DesktopWorld for the Simulation: which windows collect
                  snow, ground = top of the taskbar (rcWork), fullscreen detection, DPI scaling of the settings
  desktopwatcher  Win32: EnumWindows, DWM frame bounds and cloaking, EnumDisplayMonitors
  d3drenderer     Direct3D 11 (hardware, WARP fallback): flakes as instanced sprites, drifts with the shared shader body
                  compiled as HLSL (D3DCompile)
  engine          render thread: one topmost, click-through, layered overlay per monitor (DXGI composition swapchain +
                  DirectComposition, premultiplied alpha), paced by DwmFlush; window drifts are clipped to the visible
                  parts of each top edge, because an overlay is above every window
translations/ snowfall_uk.ts (Qt Linguist); `./snowfall.sh translations` refreshes it
plasmoid/     Linux panel button (QML), runs `snowfall toggle|status --json|shake|clear`; language from `status --json`
packaging/windows/  Inno Setup script, icons, version resource, build.ps1 / provision.ps1 (run in the Windows VM)
scripts/winvm.sh    host side of the Windows VM: start/stop, ssh, copy files, run a job as a scheduled task, screenshots
tests/        Qt Test units; tests/physics — invariants over seeded random desktops and the soak run; tests/perf — the
              overlay performance gate; tests/nested — nested KWin runner, smoke test, screenshots; tests/package —
              clean .deb install; tests/windows — installer, desktop and CLI checks in the Windows VM
              (all described in docs/dev/testing.md)
```

## Windows: what differs from KWin

- **No compositor plugin.** Each monitor gets a `WS_EX_LAYERED | TRANSPARENT | TOPMOST | NOACTIVATE` window that
  passes every click through (`WM_NCHITTEST → HTTRANSPARENT`) and is re-raised to the top every 500 ms.
- **Knowing the windows.** Every frame `captureDesktop()` lists visible, non-cloaked, non-minimised top-level windows
  in z-order with their DWM frame bounds; `buildWorld()` turns that into the Simulation's windows and screens.
  Windows that close are dropped with their drift.
- **Occlusion.** KWin paints a drift right after its window, so windows above cover it. An overlay is above
  everything, so each window drift is scissor-clipped to `Simulation::visibleTopEdge` segments instead.
- **"Behind windows"** is not offered on Windows (the overlay cannot be put between the wallpaper and the windows
  without undocumented tricks).
- **DPI.** The process is per-monitor DPI aware; sizes and speeds are scaled by the primary monitor's scale so
  125 % / 150 % look like 100 %.
- **Two executables.** `snowfall.exe` (GUI subsystem: tray, settings) and `snowfall.com` (console subsystem, the same
  code) so `snowfall status` in a terminal prints and returns an exit code.

## Languages

Source texts are English. `Language` in the settings (1 English — the default, 2 Ukrainian; the system language is not followed) is applied at start by
`applyStoredLanguage()` in every entry point (window, tray, CLI). Changing it in the window saves it, applies it and
emits `languageChanged()`; the owner (Linux `main`, Windows `TrayController`) opens a new window at the same place
and deletes the old one, and the tray rebuilds its menu. The Linux panel button is QML without access to the
settings file, so it reads `"language"` from `snowfall status --json`. The Windows installer is bilingual too
(Inno Setup `[CustomMessages]`) and passes its language to the program on the first install.

## Frame flow inside KWin

1. `prePaintScreen` (per output): if this presentation time is new → `updateWorld()` (screens, windows bottom→top,
   who collects snow) → `Simulation::step(dt)`. The output's whole area is added to the paint region unless it is
   hidden by a fullscreen window.
2. `paintWindow`: KWin paints the window, then its drift is drawn on top of its frame's top edge. Because windows are
   painted bottom→top, a window above naturally covers the drift of a window below.
   With "behind windows" the falling flakes are drawn right after the desktop window.
3. `paintScreen`: after everything, ground snow and (default) falling flakes are drawn over all windows.
4. `postPaintScreen`: schedule a repaint of every non-hidden output → continuous animation at the output's refresh rate.

## Settings flow

Linux: settings window → writes `~/.config/snowfallrc` (debounced 150 ms) → D-Bus `org.kde.KWin /Effects reconfigureEffect snowfall`
→ effect re-reads the file. On/off is `loadEffect`/`unloadEffect` plus `kwinrc [Plugins] snowfallEnabled` for the next login.

Windows: the settings window lives in the tray process; it writes `snowfall.ini` and calls the in-process backend,
which hands the new Settings to the render thread. On/off is remembered as `Enabled` in the same file.

## Updates

`Updater` (`src/app/updater.*`) is shared by the settings window and the Windows tray. Trust comes from one place:
`SHA256SUMS` signed with an offline Ed25519 key whose public half is compiled in (`src/app/releasesignature.*`,
vendored Monocypher in `third_party/monocypher/`); a package is installed only if that signature verifies and the
package hash matches. The asset is chosen per install kind: Windows installer/portable, Linux package owned by dpkg,
rpm (dnf on Fedora, zypper on openSUSE) or pacman, picked by `/etc/os-release` with exact matches only (the effect is
bound to the distribution's KWin ABI), or the AppImage, which is replaced in place. Anything without an exact,
signed asset gets the download page with the reason. Side effects (pkexec, the new AppImage's `install-user`, the
Windows installer) go through an injectable `ProcessRunner`, so tests run the whole flow against a local server
without touching the system. `AutoInstallUpdates` installs silently only where no password is needed (Windows
installer, AppImage). Details: `docs/dev/updates.md`, `docs/dev/release-signing.md`.

## Why nested KWin for development

A crash inside an effect crashes `kwin_wayland`, i.e. the whole session. `tests/nested/run-nested.sh` starts a private
KWin (in a window or headless `--virtual`) on its own D-Bus and config dir, with `QT_PLUGIN_PATH` pointing at `build/plugins`.

## Drift look (1.2.0, shader since 1.3.0)

`Drift::settle` rounds both ends into a quarter ellipse (radius ~0.8 × the local layer height, ≤ 16 px); the
sideways angle-of-repose flow is skipped in that end zone so the rounded edge survives. `Renderer::drawDrift`
draws per 2 px column: the body (texture u = lighting from the surface slope, v = depth below the surface),
a soft rim above it, an overhanging fringe below the edge line (≈0.2 × height, ≤ 4.5 px, value noise), a contact
shadow (separate texture, drawn first) and twinkling glints (flake texture, time from a QElapsedTimer).
All noise is seeded by the drift's position, so nothing shimmers between frames.

Since 1.3.0 `Renderer::drawDrift` uploads the column heights into a 4096×1 RGBA8 texture (h·2 = R·255 + G, exact
under linear filtering) and draws one quad per drift with `src/effect/snowshader.h`: lumpy surface (fbm),
bump-mapped clumps, wrap lighting, subsurface tint, overhang, contact shadow and glints, all in local px. GLSL
header: `#version 300 es` on GLES, `#version 140` otherwise. On a shader failure it falls back to the 1.2.0 geometry
path (`drawDriftFallback`).

Since 1.4.0 the shader body (`snowshader.h` → `Body`) is written in the common subset of GLSL and HLSL; a small
GLSL or HLSL head (type aliases, `mix`→`lerp`, the heights sampler) is put in front of it, so both systems draw the
same snow. The GLSL result was checked to be pixel-identical to 1.3.x.

Since 1.6.0 the flakes have a shared body too (`FlakeBody`): the soft round sprite multiplied by the flake's colour,
or, for a halo, a soft disc that writes light with little alpha. Blended (ONE, ONE_MINUS_SRC_ALPHA) a halo mostly
adds to what lies below, so a glowing flake lights up the window under it in KWin and in every compositor that
blends the overlay as premultiplied. The drift body multiplies its colour by `tint` and adds `emission`.
