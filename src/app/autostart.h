// Starting the background Snowfall process at login. Windows: HKCU Run value "Snowfall" (the installer writes the
// same one). Linux: ~/.config/autostart/org.tequrity.snowfall.desktop running `snowfall daemon --background`
// (used when the overlay engine draws the snow; the KWin effect starts with KWin by itself).
#pragma once

#include <QString>

namespace Snowfall::Autostart
{

bool isEnabled();
void setEnabled(bool on);
/// The command line written into the autostart entry.
QString command();

} // namespace Snowfall::Autostart
