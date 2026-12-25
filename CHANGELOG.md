# Changelog

All notable changes to Snowfall. Versions follow [semver](https://semver.org/).

## [1.1.1] — 2026-12-25

- Fixed: a home-folder copy installed from the AppImage (`install-user`) came first in KWin's plugin path and
  shadowed the .deb, so every update — even after a re-login — kept running that old copy. `install-user` now
  refuses when the .deb is installed.
- KWin remembers a plugin under its id for the whole session. To move a running session off an old version
  without logging out, the same loader can be placed under the id `snowfall_live` in the home plugin folder;
  `snowfall` (CLI, settings, panel button) controls `snowfall_live` when KWin knows it. Recovery steps:
  docs/operations.md → *Stuck on an old version*.

## [1.1.0] — 2026-12-25

- **Restart without logging out.** New `snowfall restart`, the <kbd>Перезапустити</kbd> button in the settings
  window and *Перезапустити (підхопити нову версію)* in the ❄ panel menu. After installing a new version, restart
  the effect and the new code runs right away.
- How: KWin now loads a tiny loader (`snowfall.so`) that opens the newest versioned effect library
  (`kwin/effects/snowfall/libsnowfall-effect-<version>.so`) every time the effect starts.
- What to do differently: **one last re-login** is needed to move from 1.0.x (which has no loader) to 1.1.0.
  From then on, `snowfall restart` is enough after every update.

## [1.0.3] — 2026-12-25

- Fixed: 1.0.2 assumed a floating panel sticks to the screen edge whenever a window touches it; on this
  setup it keeps floating, so the snow would still have been 8 px inside the panel next to a maximized window.
  The panel's real visible rectangle is now taken from the region Plasma gives KWin for the panel background
  (blur / contrast), so the snow lies exactly on the panel's top edge in every state and on every monitor.
- `snowfall stats` now also shows where the ground snow lies on each screen (`ground`).
- The new effect code starts working after the next login.

## [1.0.2] — 2026-12-25

- Fixed: snow on the bottom panel lay a few pixels *inside* a floating panel instead of on top of it.
  The snow now sits on the visible top edge of the panel, only across the panel's width, and follows the panel
  when Plasma presses it to the screen edge (a window touches it) and when it floats again.
  The effect code is updated at the next login (KWin keeps an already loaded effect library in memory).

## [1.0.1] — 2026-12-25

- Fixed: `snowfall on`/`toggle` and the panel button failed on a real Plasma session with
  «KWin не відповідає: No such method 'listOfEffects'» — KWin exposes the effect list as a D-Bus property.
  Nothing to do differently: install the new package, the panel button starts working.

## [1.0.0] — 2026-12-25

First release as a proper application (replaces the `~/.local/bin/snowfall` Python prototype).

- **Snow is drawn by KWin itself** (an effect plugin), not by a window on top: smooth at the monitor's refresh rate
  (120 Hz here), no XWayland, no extra window, games in fullscreen are not slowed down.
- **Drifts on windows**: snow piles up on the top edge of windows — on all windows, only inactive ones, or only the
  active one. Parts of an edge covered by another window get no snow.
- **Shake it off**: shake a window or jerk it by its title bar and the snow flies off with the window's momentum;
  a calm drag carries the drift along.
- **Snow on the panel / screen bottom**, with a height limit and melting, so the desktop never gets buried.
- **Settings window** (Ukrainian): density, flake size, fall speed, wind strength, gustiness and direction,
  drift growth, max height, melting, shake sensitivity, snow above or behind windows, hide over fullscreen,
  light/dark theme, built-in help (`?` / F1).
- **Panel button** ❄: click toggles snow; right-click → settings, shake, clear.
- **Command line**: `snowfall on|off|toggle|status|shake|clear|stats`.
- **Packages**: `.deb` (system-wide) and a portable `AppImage` (`snowfall install-user` puts the effect into the
  home folder without root; needs one re-login).

What to do differently: the old prototype (`~/.local/bin/snowfall` script and the `org.local.snowfall` panel widget)
is no longer needed — remove it and add the new ❄ widget "Снігопад" to the panel.
