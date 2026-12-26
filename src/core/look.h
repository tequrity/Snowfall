// How a flake looks right now: colour, brightness, pulsing and glow. Pure logic shared by every renderer (the KWin
// effect, the Linux overlay and the Windows overlay), so they all draw the same thing and it can be unit-tested.
#pragma once

#include "settings.h"

#include <array>
#include <vector>

namespace Snowfall
{

struct Flake;

namespace Look
{

/// Ready-made colours of the settings window; Multicolor picks from them. 0xRRGGBB.
inline constexpr std::array<unsigned, 8> Palette = {
    0xFFFFFF, // white
    0xBFE4FF, // ice blue
    0xFFC94A, // gold
    0xC6FF3D, // firefly (yellow-green)
    0xFF8CC6, // pink
    0xC4A0FF, // lilac
    0xFF4D4D, // red
    0x4DFF88, // green
};

/// Longest and shortest pulse period, seconds (pulseSpeed 0 and just below 1).
inline constexpr double SlowestPeriod = 8.0;
inline constexpr double FastestPeriod = 0.5;
/// The halo reaches at most this many flake radii (the flake sprite itself spans 2).
inline constexpr double MaxHaloRadii = 6.0;

struct Rgb {
    float r = 1, g = 1, b = 1;
    bool operator==(const Rgb &) const = default;
};

Rgb rgb(unsigned rrggbb);

/// Pulse period in seconds for a pulseSpeed, or 0 for steady light (pulseSpeed 1).
double pulsePeriod(double pulseSpeed);

/// Brightness factor 0..1 from pulsing alone (1 = steady / at the peak).
double pulse(const Settings &s, double phase01, double rateJitter01, double x, double time);

struct FlakeLook {
    Rgb color;              // straight (not premultiplied) colour of the flake
    float alpha = 1;        // opacity of the flake sprite (its layer alpha times the pulse)
    float haloRadius = 0;   // px; 0 = no halo
    float haloAlpha = 0;    // strength of the additive halo
};

FlakeLook lookOf(const Flake &f, double time, const Settings &s);

/// One textured square to draw: a flake sprite or the halo behind it. (x, y) is the centre, px from the simulation
/// origin; `half` is half the side.
struct Sprite {
    float x = 0, y = 0, half = 0;
    Rgb color;
    float alpha = 0;
    bool halo = false;
};

/// The sprites of all flakes for this moment: every halo first (they lie behind), then the flakes. `out` is reused.
void sprites(const std::vector<Flake> &flakes, double time, const Settings &s, std::vector<Sprite> &out);

struct DriftLook {
    Rgb tint;           // multiplies the drift colour
    float emission = 0; // 0..1, the drift's own light when the snow glows
};

DriftLook driftLook(const Settings &s, double time);

/// Ready-made looks of the settings window. Custom = anything else.
enum class Style {
    Snow = 0,
    Fireflies = 1,
    Garland = 2,
    Custom = 3,
};

/// Set the effect fields (colour, brightness, glow, pulsing, motion) of a style; other settings are kept.
void applyStyle(Settings &s, Style style);
/// Which style the effect fields match exactly (Custom if none).
Style styleOf(const Settings &s);

} // namespace Look
} // namespace Snowfall
