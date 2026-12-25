// The settings file of this platform: Linux ~/.config/snowfallrc (KConfig, also read by the KWin effect);
// Windows %APPDATA%\Snowfall\snowfall.ini, or data\snowfall.ini next to the program in the portable version.
#pragma once

#include "settingsstore.h"

#include <memory>

namespace Snowfall
{

/// Opens the settings file freshly (re-reads it from disk).
std::unique_ptr<SettingsStore> openSettingsStore();
/// Human readable location of the settings file (for messages and help).
QString settingsLocation();
/// Windows portable mode: a file named "portable" next to the program.
bool isPortableInstall();

} // namespace Snowfall
