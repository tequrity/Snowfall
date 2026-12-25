# Architecture

```
src/core/     pure logic, no KWin / OpenGL — unit tested
  settings    snowfallrc ⇄ Settings, ranges, config migrations
  wind        smooth swing + random gusts (strength, gustiness, direction)
  drift       per-edge heightmap in 2 px columns: add, settle (diffusion + angle of repose + end caps), melt, shake
  shake       window position → smoothed velocity/acceleration → fraction of the drift that comes off
  simulation  flakes (3 depth layers + loose snow), screens, windows in stacking order, visibility of top edges,
              landing, ground drifts, spills
src/effect/   loader.cpp → snowfall.so (what KWin loads; opens the newest libsnowfall-effect-<ver>.so on every load)
              impl.cpp + the rest → libsnowfall-effect-<ver>.so (the effect itself, -Bsymbolic, hidden visibility)
  snowfalleffect  feeds Simulation from KWin (outputs, stackingOrder, active window, fullscreen, the bottom
                  panel's visible rect from its blur/contrast region),
                  steps it once per presentation time, paints, exposes D-Bus /Snowfall (org.tequrity.Snowfall)
  renderer        OpenGL: one premultiplied sprite texture for flakes (4 alpha buckets → 4 draw calls),
                  a vertical profile texture for drifts (soft rim + shaded body)
src/app/      `snowfall` binary: CLI + Qt Widgets settings window, EffectControl (KWin D-Bus), UserInstall (AppImage)
plasmoid/     panel button (QML), runs `snowfall toggle|status|shake|clear`
tests/        Qt Test units; tests/nested — nested KWin runner, smoke test, screenshots; tests/package — clean .deb install
```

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

Settings window → writes `~/.config/snowfallrc` (debounced 150 ms) → D-Bus `org.kde.KWin /Effects reconfigureEffect snowfall`
→ effect re-reads the file. On/off is `loadEffect`/`unloadEffect` plus `kwinrc [Plugins] snowfallEnabled` for the next login.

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
