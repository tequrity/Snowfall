// Interface language: English or Ukrainian, chosen in the settings ("as in the system" by default).
#pragma once

#include "settings.h"

namespace Snowfall
{

/// Load the translations for the chosen language (replacing earlier ones). Returns the language now in use.
Language applyLanguage(Language setting);
/// Apply the language stored in the settings file.
Language applyStoredLanguage();
/// The language in use (English until applyLanguage is called).
Language currentLanguage();

} // namespace Snowfall
