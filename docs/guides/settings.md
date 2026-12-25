# Settings window

![Settings](img/settings-light.png)

## What this page is

All snow settings. Changes apply immediately — there is no Save button.
Open it from the menu (*Снігопад*), by middle-clicking the ❄ panel button, or with `snowfall`.

## What you can do here

- turn snow on/off (<kbd>Сніг іде</kbd> / <kbd>Сніг вимкнено</kbd> at the top left);
- change density, flake size and fall speed;
- set wind strength, gustiness (how random it is) and direction;
- choose which windows collect snow and how high drifts grow;
- throw the snow off (<kbd>Струсити все</kbd>) or remove it (<kbd>Прибрати весь сніг</kbd>).

## How to shake snow off a window

1. Grab the window by its title bar.
2. Shake it left–right quickly, or jerk it.
3. The snow flies off and falls. A calm drag does not drop it — the drift travels with the window.
4. Too easy / too hard? Adjust <kbd>Чутливість до струшування</kbd>.

![After shaking](img/shaken.png)

## How to keep the desktop from getting buried

1. Lower <kbd>Найбільша висота замету</kbd> and <kbd>Висота снігу внизу</kbd>.
2. Raise <kbd>Танення</kbd>.
3. Or press <kbd>Прибрати весь сніг</kbd>.

## If something goes wrong

- **The on/off button is greyed out, "Ефект не знайдено"** — the effect is not installed: install the `.deb`, or run the
  AppImage and press <kbd>Встановити для мене…</kbd>, then log out and back in.
- **"KWin не відповідає"** — not a Plasma Wayland session.
- **Snow vanished after a system update** — KWin was updated; install the Snowfall build for the new version.
- **Installed a new version but the snow behaves the old way** — press <kbd>Перезапустити</kbd>; no need to log out.
- **Which version do I have** — in the window title and the line at the bottom; if it says an older effect is running, press <kbd>Перезапустити</kbd>.
- **Back to the defaults** — <kbd>Типові значення</kbd>.

Help inside the app: the <kbd>?</kbd> button or <kbd>F1</kbd>.
