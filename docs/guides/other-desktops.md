# Snow on GNOME, Xfce, Sway and other desktops

## What it is

On KDE Plasma the snow is drawn by a KWin effect. On every other desktop — GNOME, Xfce, Cinnamon, MATE, LXQt,
Budgie, Sway, Hyprland, and Plasma versions the packaged effect does not fit — a small background process of
Snowfall draws the snow in a transparent layer on top of the screen. Clicks pass through it: you work as usual.

The settings window shows which one is drawing, at the very bottom under the version: <kbd>Drawn by the KWin effect</kbd> or
<kbd>Drawn by Snowfall over the windows</kbd>.

## What you can do

- Everything in the settings window works the same way (see [settings](settings.md)), except *Snow behind
  windows*: a layer on top cannot reach behind windows, so that option is hidden.
- Turn the snow on and off from the ❄ icon in the panel's tray (if your desktop has a tray), from the settings
  window, or with `snowfall toggle` in a terminal.
- <kbd>Start Snowfall at login</kbd> in the settings window: the snow comes back by itself after you log in.

## How to make snow pile up on windows in GNOME

GNOME does not tell other programs where windows are, so at first snow lies only at the bottom of the screen.
A small GNOME Shell extension that comes with Snowfall fixes that.

1. Open the Snowfall settings.
2. In the note at the top, click <kbd>Install the extension</kbd>.
3. Log out and log back in once.

From then on snow piles up on windows too. The extension only tells Snowfall where windows are; it draws nothing.

## If something goes wrong

- **"The desktop has no compositor"** (some Xfce, MATE or Openbox setups) — a transparent layer needs
  compositing. Xfce: *Window Manager Tweaks* → *Compositor* → *Enable display compositing*. Openbox and other
  plain window managers: start a compositor such as `picom`.
- **No ❄ icon** — your desktop has no tray (GNOME without the *AppIndicator* extension). Use the settings window
  (*Snowfall* in the application menu) or `snowfall toggle`.
- **Snow only on the ground in GNOME** after installing the extension — you have not logged out and in yet, or
  user extensions are switched off in the *Extensions* app.
- **Snow only on the ground for a few seconds after you log in**, or after the desktop restarted — normal: Snowfall
  waits for the desktop to tell it where the windows are and picks them up by itself, no need to restart it. In
  GNOME, while the Snowfall extension is switched off in the *Extensions* app, snow lies only on the ground; it
  settles on windows again as soon as you switch the extension back on.
- **Snow stopped after an update** — run `snowfall restart`.
