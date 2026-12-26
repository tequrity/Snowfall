# Settings window

![Settings](img/settings-light.png)

## What this page is

All snow settings. Changes apply immediately — there is no Save button.
Open it from the application menu or Start menu (*Snowfall*), by middle-clicking the ❄ panel button (Linux),
from the ❄ icon menu next to the clock (Windows, <kbd>Settings…</kbd>), or with `snowfall`.

## What you can do here

- turn snow on/off (<kbd>Snow is falling</kbd> / <kbd>Snow is off</kbd> at the top left);
- change density, flake size and fall speed;
- colour the snow, make it glow and twinkle, or turn it into fireflies (**Effects**);
- set wind strength, gustiness (how random it is) and direction;
- choose which windows collect snow and how high drifts grow;
- shake the snow off (<kbd>Shake all</kbd>) or remove it (<kbd>Clear all snow</kbd>);
- choose the interface language (<kbd>Language</kbd>);
- check for and install updates (<kbd>Check for updates</kbd>, <kbd>Update to …</kbd>).

## How to turn the snow into fireflies or a garland

1. Under **Effects**, open <kbd>Style</kbd>.
2. <kbd>Fireflies</kbd>: yellow-green lights that fly around slowly, glow, and fade in and out each on its own.
   They never settle on windows; snow already lying there melts.
3. <kbd>Garland</kbd>: flakes of several colours that glow and twinkle in a wave across the screen.
4. <kbd>Snow</kbd>: plain white snow, as before.
5. Fine-tune below: <kbd>Colour</kbd> (a swatch, the rainbow one for several colours, or <kbd>…</kbd> for your own),
   <kbd>Brightness</kbd>, <kbd>Glow</kbd>, <kbd>Twinkle strength</kbd> (how far flakes fade),
   <kbd>Twinkle speed</kbd> (all the way right = steady light), <kbd>How they twinkle</kbd>
   (each on its own, in a wave, all together) and <kbd>Motion</kbd> (falls / flies). <kbd>Style</kbd> then shows <kbd>Custom</kbd>.
6. Drifts take the snow's colour and glow faintly when the snow glows.

![Fireflies](img/fireflies.png)

## How to shake snow off a window

1. Grab the window by its title bar.
2. Shake it left–right quickly, or jerk it.
3. The snow flies off and falls. A calm drag does not drop it — the drift travels with the window.
4. Too easy / too hard? Adjust <kbd>Shake sensitivity</kbd>.

![After shaking](img/shaken.png)

## How to keep the desktop from getting buried

1. Lower <kbd>Maximum drift height</kbd> and <kbd>Snow height at the bottom</kbd>.
2. Raise <kbd>Melting</kbd>.
3. Or press <kbd>Clear all snow</kbd>.

## How to change the language

1. Under **Appearance**, open <kbd>Language</kbd>.
2. Choose <kbd>English</kbd> (the default) or <kbd>Українська</kbd> (Ukrainian, listed under its own name).
3. The window reopens in the new language at the same place. The ❄ menu and the `snowfall` command switch too.

## How to update

1. Snowfall checks for a new version once a day (<kbd>Check for new versions once a day</kbd> under **Updates**),
   or click <kbd>Check for updates</kbd>.
2. When there is one, click <kbd>Update to …</kbd>. The download is checked against the release's checksums before
   anything is installed.
3. Linux (.deb): enter your password once; the snow restarts in the new version. Windows: the installer updates and
   restarts Snowfall. AppImage and the Windows portable version open the download page instead.

## If something goes wrong

- **The on/off button is greyed out, "The effect was not found in KWin"** (Linux) — the effect is not installed:
  install the `.deb`, or run the AppImage and press <kbd>Install for me…</kbd>, then log out and back in.
- **"KWin does not respond"** (Linux) — not a Plasma Wayland session.
- **Snow vanished after a system update** (Linux) — KWin was updated; install the Snowfall build for the new version.
- **The snow does not start, a message mentions Direct3D** (Windows) — update the graphics driver. In a virtual
  machine or over Remote Desktop the processor draws the snow: it works, just slower.
- **Installed a new version but the snow behaves the old way** — press <kbd>Restart</kbd>; no need to log out.
- **Which version do I have** — in the window title and the line at the bottom; if it says an older effect is
  running, press <kbd>Restart</kbd>.
- **Back to the defaults** — <kbd>Defaults</kbd> (the theme and language stay as chosen).

Help inside the app: the <kbd>?</kbd> button or <kbd>F1</kbd>.
