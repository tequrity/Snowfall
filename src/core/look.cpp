#include "look.h"

#include "simulation.h"

#include <algorithm>
#include <cmath>

namespace Snowfall::Look
{

namespace
{
constexpr double TwoPi = 6.283185307179586;
constexpr double WaveLength = 700.0; // px a Wave pulse travels per period
} // namespace

Rgb rgb(unsigned c)
{
    return {((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f};
}

double pulsePeriod(double speed)
{
    if (speed >= 0.999) {
        return 0.0;
    }
    speed = std::clamp(speed, 0.0, 1.0);
    return SlowestPeriod * std::pow(FastestPeriod / SlowestPeriod, speed);
}

double pulse(const Settings &s, double phase01, double rateJitter01, double x, double time)
{
    const double period = pulsePeriod(s.pulseSpeed);
    if (period <= 0 || s.pulseDepth <= 0) {
        return 1.0;
    }
    double phase = 0, p = period;
    switch (s.pulseSync) {
    case PulseSync::Random:
        phase = phase01 * TwoPi;
        p = period * (0.75 + 0.5 * rateJitter01); // each flake keeps its own tempo too
        break;
    case PulseSync::Wave:
        phase = -x / WaveLength * TwoPi;
        break;
    case PulseSync::Together:
        break;
    }
    const double wave = 0.5 + 0.5 * std::sin(TwoPi * time / p + phase); // 0..1
    return 1.0 - s.pulseDepth * (1.0 - wave);
}

FlakeLook lookOf(const Flake &f, double time, const Settings &s)
{
    FlakeLook l;
    l.color = s.colorMode == ColorMode::Multicolor ? rgb(Palette[f.tint % Palette.size()]) : rgb(s.flakeColor);
    const double level = pulse(s, f.pulsePhase, f.pulseRate, f.x, time) * s.brightness;
    l.alpha = static_cast<float>(f.alpha * std::min(1.0, level));
    // Light above full brightness and the glow both go into the additive halo.
    const double halo = s.glow * 0.6 + std::max(0.0, level - 1.0) * 0.35;
    if (halo > 0.001 && level > 0.001) {
        l.haloRadius = static_cast<float>(f.r * (2.5 + (MaxHaloRadii - 2.5) * s.glow));
        l.haloAlpha = static_cast<float>(std::min(1.0, halo * level) * f.alpha);
    }
    return l;
}

void sprites(const std::vector<Flake> &flakes, double time, const Settings &s, std::vector<Sprite> &out)
{
    out.clear();
    out.reserve(flakes.size() * (s.glow > 0 || s.brightness > 1 ? 2 : 1));
    for (const Flake &f : flakes) {
        const FlakeLook l = lookOf(f, time, s);
        if (l.haloAlpha > 0.002f) {
            out.push_back({float(f.x), float(f.y), l.haloRadius, l.color, l.haloAlpha, true});
        }
    }
    for (const Flake &f : flakes) {
        const FlakeLook l = lookOf(f, time, s);
        if (l.alpha > 0.002f) {
            // The sprite has a soft edge: it spans twice the radius.
            out.push_back({float(f.x), float(f.y), float(f.r * 2.0), l.color, l.alpha, false});
        }
    }
}

DriftLook driftLook(const Settings &s, double time)
{
    DriftLook d;
    d.tint = s.colorMode == ColorMode::Multicolor ? Rgb{} : rgb(s.flakeColor);
    // Drifts glow faintly; they only pulse with the flakes when all flakes pulse together.
    const double level = s.pulseSync == PulseSync::Together ? pulse(s, 0, 0, 0, time) : 1.0;
    d.emission = static_cast<float>(std::clamp(s.glow * 0.3 * level * s.brightness, 0.0, 0.6));
    return d;
}

namespace
{
struct Effects {
    ColorMode colorMode;
    unsigned flakeColor;
    double brightness, glow, pulseDepth, pulseSpeed;
    PulseSync pulseSync;
    Motion motion;
    bool operator==(const Effects &) const = default;
};

Effects effectsOf(const Settings &s)
{
    return {s.colorMode, s.flakeColor, s.brightness, s.glow, s.pulseDepth, s.pulseSpeed, s.pulseSync, s.motion};
}

Effects effectsOf(Style style)
{
    switch (style) {
    case Style::Fireflies:
        return {ColorMode::Single, Palette[3], 1.3, 0.7, 0.9, 0.25, PulseSync::Random, Motion::Hover};
    case Style::Garland:
        return {ColorMode::Multicolor, Palette[0], 1.2, 0.5, 0.6, 0.35, PulseSync::Wave, Motion::Fall};
    case Style::Snow:
    case Style::Custom:
        break;
    }
    return effectsOf(Settings());
}

bool near(double a, double b)
{
    return std::abs(a - b) < 1e-6;
}
} // namespace

void applyStyle(Settings &s, Style style)
{
    if (style == Style::Custom) {
        return;
    }
    const Effects e = effectsOf(style);
    s.colorMode = e.colorMode;
    s.flakeColor = e.flakeColor;
    s.brightness = e.brightness;
    s.glow = e.glow;
    s.pulseDepth = e.pulseDepth;
    s.pulseSpeed = e.pulseSpeed;
    s.pulseSync = e.pulseSync;
    s.motion = e.motion;
}

Style styleOf(const Settings &s)
{
    const Effects have = effectsOf(s);
    for (Style style : {Style::Snow, Style::Fireflies, Style::Garland}) {
        const Effects want = effectsOf(style);
        // Multicolor ignores the single colour; sliders store values with rounding.
        if (have.colorMode == want.colorMode && (want.colorMode == ColorMode::Multicolor || have.flakeColor == want.flakeColor)
            && near(have.brightness, want.brightness) && near(have.glow, want.glow) && near(have.pulseDepth, want.pulseDepth)
            && near(have.pulseSpeed, want.pulseSpeed) && have.pulseSync == want.pulseSync && have.motion == want.motion) {
            return style;
        }
    }
    return Style::Custom;
}

} // namespace Snowfall::Look
