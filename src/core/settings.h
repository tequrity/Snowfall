// Snowfall settings: one source of truth shared by the KWin effect and the settings app.
#pragma once

#include <QString>

namespace Snowfall
{

class SettingsStore;

enum class AccumulateMode {
    AllWindows = 0,
    InactiveOnly = 1,
    ActiveOnly = 2,
    Off = 3,
};

enum class SnowLayer {
    AboveWindows = 0,
    BehindWindows = 1,
};

enum class Theme {
    System = 0,
    Light = 1,
    Dark = 2,
};

enum class ColorMode {
    Single = 0,     // every flake has flakeColor
    Multicolor = 1, // each flake picks a random colour from Look::Palette (a garland)
};

enum class PulseSync {
    Random = 0,   // every flake pulses on its own, in random order
    Wave = 1,     // a slow wave runs across the screen
    Together = 2, // all flakes pulse at once
};

enum class Motion {
    Fall = 0,  // snow: falls, lands, builds drifts
    Hover = 1, // fireflies: wander in the air and never land
};

// English unless the person chooses Ukrainian (the system language is deliberately not followed).
enum class Language {
    English = 1,
    Ukrainian = 2,
};

struct Settings {
    static constexpr int CurrentConfigVersion = 1;

    // Snowfall
    double density = 110.0;      // flakes per megapixel
    double flakeSize = 1.0;      // size multiplier
    double fallSpeed = 1.0;      // speed multiplier
    // Wind
    double windStrength = 25.0;  // px/s, base magnitude
    double windGustiness = 0.5;  // 0..1, how random / gusty the wind is
    double windDirection = 0.0;  // -1 (to the left) .. 1 (to the right), 0 = swings both ways
    // Drifts
    AccumulateMode accumulateMode = AccumulateMode::AllWindows;
    double accumulation = 1.0;   // drift growth multiplier
    double maxDriftHeight = 24.0; // px
    bool groundEnabled = true;
    double maxGroundHeight = 18.0; // px
    double meltRate = 2.0;       // px per minute
    double shakeSensitivity = 0.5; // 0..1, higher = snow falls off easier
    // Effects (the defaults are plain white snow, exactly as before 1.6)
    ColorMode colorMode = ColorMode::Single;
    unsigned flakeColor = 0xFFFFFF; // 0xRRGGBB
    double brightness = 1.0;  // 0.3..2
    double glow = 0.0;        // 0..1: size and strength of the halo around each flake
    double pulseDepth = 0.0;  // 0..1: how far the brightness swings (0 = steady)
    double pulseSpeed = 0.3;  // 0..1: slow .. fast; 1 = steady light
    PulseSync pulseSync = PulseSync::Random;
    Motion motion = Motion::Fall;
    // Look
    SnowLayer layer = SnowLayer::AboveWindows;
    bool hideOverFullscreen = true;
    Theme theme = Theme::System; // settings app only
    Language language = Language::English; // settings app, tray and CLI
    // Updates
    bool checkUpdates = true; // ask GitHub once a day whether a newer release exists
    bool autoInstallUpdates = false; // install a found release by itself where that needs no password

    /// Clamp every value into its valid range (protects against hand-edited configs).
    void sanitize();

    void load(const SettingsStore &store);
    void save(SettingsStore &store) const;

    /// Bring an older config to CurrentConfigVersion without touching user values.
    /// Returns true if the store was changed.
    static bool migrate(SettingsStore &store);

    bool operator==(const Settings &) const = default;
};

/// Whether a window collects snow under the given mode.
inline bool collectsSnow(AccumulateMode mode, bool isActiveWindow)
{
    switch (mode) {
    case AccumulateMode::AllWindows:
        return true;
    case AccumulateMode::InactiveOnly:
        return !isActiveWindow;
    case AccumulateMode::ActiveOnly:
        return isActiveWindow;
    case AccumulateMode::Off:
        return false;
    }
    return false;
}

/// "#RRGGBB" for a 0xRRGGBB colour (how it is stored in the config file).
QString colorName(unsigned rgb);

/// Name of the config file in ~/.config.
QString configFileName();
/// Name of the group inside the config file.
QString configGroupName();

} // namespace Snowfall
