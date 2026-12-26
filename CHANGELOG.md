# Changelog

All notable changes to Snowfall. Versions follow [semver](https://semver.org/).

## [1.6.0] — 2026-12-26

- **Snow effects.** A new *Effects* group in the settings window:
  - **Colour:** white as before, a colour from the palette, a colour of your own, or several colours like a garland.
    Drifts on windows and the panel take the colour of the snow.
  - **Brightness** and **Glow:** flakes can shine and cast a soft light that lights up the windows below them.
  - **Twinkling:** *Twinkle strength* sets how far the flakes fade, *Twinkle speed* how fast (all the way to the right
    is steady light), and *How they twinkle* — each flake on its own, in a wave across the screen, or all together.
  - **Motion:** *Flies around like fireflies* — the lights wander through the air and never settle on windows; snow
    that already lies there melts as usual.
  - **Style:** ready-made *Snow*, *Fireflies* and *Garland*; changing anything makes it *Custom*.
- Nothing changes unless you choose an effect: the defaults are the same white snow as before, on every desktop and
  on Windows.
- Fixed: on a computer with several screens and a slow graphics card, `snowfall on` could report *Snowfall does not
  respond* although the snow was just starting. It now waits for the start to finish.

## [1.5.1] — 2026-12-26

- Fixed: the panel widget's **About** page and the effect's entry in **Desktop Effects** said *License: Proprietary*;
  Snowfall is MIT-licensed.
- Every package now carries the licence texts (Snowfall's MIT licence and the one of the bundled Monocypher
  library); the Debian package has the `copyright` file Debian expects.
- Note: Plasma reads the panel widget's details once per session, so **About** may show an older version until the
  next login.

## [1.5.0] — 2026-12-25

- **Snow on every Linux desktop.** Besides the KWin effect, Snowfall now has its own drawing layer on top of the
  screen, used on GNOME, Xfce, Cinnamon, MATE, LXQt, Budgie, Sway, Hyprland, i3, Openbox and on Plasma versions the
  packaged effect does not fit. Clicks pass through it, drifts still form on windows and the panel, and shaking
  works as before. Snowfall chooses by itself; the settings window shows which one draws the snow.
  - GNOME: a small companion extension tells Snowfall where the windows are. Install it from the note at the top of
    the settings window and log out and in once; until then snow lies only on the ground.
  - X11 desktops need a compositor; without one the snow stays hidden instead of blacking out the screen.
- **Packages for more distributions:** Ubuntu 26.04 LTS and 26.10, Fedora 45 and 44, openSUSE Tumbleweed and Arch
  Linux, next to Debian 13. The AppImage now carries its own Qt and runs on any 2024-or-newer distribution.
- **Signed releases.** Every release has an Ed25519 signature of its `SHA256SUMS`. Snowfall installs an update only
  if the signature matches the key built into the app and the file matches its checksum.
- **Updates for every package:** Snowfall picks the package for your distribution (apt, dnf, zypper or pacman, one
  password prompt), updates the AppImage in place, and with *Install updates automatically when no password is
  needed* installs updates by itself where that needs no password.
- **Start Snowfall at login** in the settings window (Linux and Windows).
- Fixed: if the desktop was not ready yet when Snowfall started at login (the X11 window manager, KWin, Sway or the
  GNOME extension), snow never settled on windows. Snowfall now keeps looking and switches over as soon as the
  desktop is up; it also follows KWin and Sway restarts and the GNOME extension being switched off and on.
- Fixed: started with no display at all, the background process crashed; it now waits up to 30 seconds and then
  exits with a clear message.
- Fixed: with monitors stacked one above the other, the lower screen got only about a third of the snow (the
  flakes landed on the ground of the screen above).
- `snowfall stats` also shows each screen's area and snow, and the overlay's surfaces.
- Fixed: when an update check failed, **Updates** showed Qt's technical text with the full GitHub address
  ("Error transferring https://api.github.com/… - server replied: Forbidden", "Operation canceled"). It now says
  what happened: GitHub's limit of checks from one network (and from what time to try again), an error answer
  from GitHub, or no answer in time.
- Fixed: a falling flake that a growing drift closed over, or that drifted sideways into a pile, fell through the
  window onto the windows below instead of landing; a window under a wider snowy one slowly got snow it should
  never see.
- Fixed: closing, shaking off or narrowing a window with a tall drift (or any drift at a small *Flake size*) made
  most of its snow vanish instead of falling down; thin crumbs were wiped without falling anywhere.
- Fixed: a window resized in small steps (fractional scaling, smooth resizing) kept its drift as wide as before, so
  snow hung past the window's edge (or the new part stayed bare).
- Tests: snow conservation and the other physics rules are checked on hundreds of random desktops and over 30
  simulated minutes; a performance gate measures the overlay engine's CPU share and frame rate
  (`./snowfall.sh test soak`, `./snowfall.sh test perf`, see `docs/dev/testing.md`).
- Fixed: *Shake all* left about two thirds of the snow on the windows: the snow thrown up fell back onto the same
  window. Shaken snow now falls down in front of the window it came off.
- Fixed: updating the Windows installer (also from inside the app) switched *Start with Windows* back on after you
  had turned it off.
- Fixed: after the AppImage updated itself, *Start Snowfall at login* still pointed at the old, deleted file.
- What to do differently: after updating from 1.4.x run `snowfall restart` once (the update button does it for
  you). On GNOME, install the extension from the settings window to get drifts on windows.

## [1.4.1] — 2026-12-25

- Fixed: a window that had reached the maximum drift height let the extra snow fall straight through itself onto
  the windows below, so a window under a big snowy one filled up again within seconds after being shaken clean.
  The extra snow now slides off the ends of the full window.
- Fixed: snow that came off a drift (shaken off, slid off) was multiplied by *Accumulation speed* again when it
  landed, so it grew several times over on the next window.
- Update: Snowfall 1.4.0 offers this version under **Updates** (Windows installer, Linux `.deb`).

## [1.4.0] — 2026-12-25

- **Snowfall for Windows 10 and 11**, with the same snow, drifts and shaking as on Linux:
  - `Snowfall-1.4.0-windows-setup.exe` installs for your user only, no administrator password. It updates an
    installed version and keeps its settings, refuses to put an older version over a newer one, and can start
    Snowfall with Windows and add the `snowfall` command to the terminal;
  - `Snowfall-1.4.0-windows-portable.zip` runs from any folder and keeps its settings in `data\` next to it;
  - the ❄ icon next to the clock turns the snow on and off; its right-click menu has shake, clear, settings,
    *Start with Windows* and quit;
  - snow settles on windows and on the taskbar; window drifts hide behind the windows above them.
  - Windows-only limit: snow is always drawn above windows. The packages are not code-signed, so SmartScreen
    asks once: **More info → Run anyway**.
- **English and Ukrainian.** The settings window, the help, the ❄ menus, the panel button, the `snowfall` command
  and the Windows installer speak both. English is the default; choose Ukrainian under
  **Appearance → Language** (or in the first step of the Windows installer). The window reopens in the new
  language at once.
- **Updates from GitHub.** Snowfall checks for a new release once a day (can be turned off under **Updates**)
  and offers **Update to …**: the Windows installer and the Linux `.deb` are downloaded, checked against the
  release's SHA-256 sums and installed (on Linux after one password prompt, and the snow restarts by itself);
  the AppImage and the portable Windows version open the download page.
- Licensed under MIT.
- What to do differently: Snowfall now starts in English. To keep Ukrainian, choose it once under
  **Appearance → Language**.

## [1.3.3] — 2026-12-25

- Shaking looks more natural: fewer, heavier pieces — about a third are small clumps that drop fast and break
  apart, the rest is light powder that falls a bit slower than snow. 1.3.2 produced so many slow grains that they
  hung over the window like a curtain.

## [1.3.2] — 2026-12-25

- Fixed: snow shaken off a window looked like flakes suddenly growing — it was spawned as big, bright flakes.
  It now comes off as fine powder (smaller and fainter than the snow falling around), with an occasional small
  clump that breaks apart in the air a moment later; the light powder is braked by the air and drifts down
  slower than falling snow.

## [1.3.1] — 2026-12-25

- Fixed: a maximized (or top-tiled) window collected snow above the screen edge, where it can't be seen — only the
  overhang and its shadow showed, like a dirty strip on the title bar. Windows whose top is closer than 8 px to the
  top of their screen now collect no snow, and maximizing a snowy window clears its drift.

## [1.3.0] — 2026-12-25

- **Snow that looks like snow.** Drifts are now drawn per pixel by a shader: a lumpy, grainy surface made of soft
  clumps lit from the upper left, cool blue shade on the sides and underneath, light scattering in thick snow,
  an uneven overhang with drips and a soft contact shadow, and glinting crystals. If the shader can't be built on
  a system, the simpler 1.2.0 look is used.
- The settings window shows the version — in the title and at the bottom. If KWin still runs an older effect,
  the bottom line says so and suggests <kbd>Restart</kbd>.

## [1.2.0] — 2026-12-25

- **Realistic snow on windows and panels** instead of a flat white strip:
  - wet, cohesive snow ends in rounded "pillow" edges instead of thin dry slopes;
  - volume lighting: the side facing the light (upper left) is warm white, the side and the underside turned
    away are cool blue, deeper snow glows faintly blue;
  - thicker snow sags over the front edge as an uneven fringe, with a soft contact shadow below it;
  - the surface is gently uneven (stable from frame to frame), and a few crystals twinkle in the light.
- Update without logging out: install the package, then `snowfall restart`.

## [1.1.1] — 2026-12-25

- Fixed: a home-folder copy installed from the AppImage (`install-user`) came first in KWin's plugin path and
  shadowed the .deb, so every update — even after a re-login — kept running that old copy. `install-user` now
  refuses when the .deb is installed.
- KWin remembers a plugin under its id for the whole session. To move a running session off an old version
  without logging out, the same loader can be placed under the id `snowfall_live` in the home plugin folder;
  `snowfall` (CLI, settings, panel button) controls `snowfall_live` when KWin knows it. Recovery steps:
  docs/operations.md → *Stuck on an old version*.

## [1.1.0] — 2026-12-25

- **Restart without logging out.** New `snowfall restart`, the <kbd>Restart</kbd> button in the settings
  window and *Restart (pick up a new version)* in the ❄ panel menu. After installing a new version, restart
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
  "KWin does not respond: No such method 'listOfEffects'" — KWin exposes the effect list as a D-Bus property.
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
is no longer needed — remove it and add the new ❄ widget "Snowfall" to the panel.
