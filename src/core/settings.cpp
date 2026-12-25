#include "settings.h"

#include <KConfigGroup>

#include <algorithm>

namespace Snowfall
{

QString configFileName()
{
    return QStringLiteral("snowfallrc");
}

QString configGroupName()
{
    return QStringLiteral("General");
}

void Settings::sanitize()
{
    density = std::clamp(density, 10.0, 500.0);
    flakeSize = std::clamp(flakeSize, 0.4, 3.0);
    fallSpeed = std::clamp(fallSpeed, 0.2, 4.0);
    windStrength = std::clamp(windStrength, 0.0, 200.0);
    windGustiness = std::clamp(windGustiness, 0.0, 1.0);
    windDirection = std::clamp(windDirection, -1.0, 1.0);
    accumulation = std::clamp(accumulation, 0.0, 5.0);
    maxDriftHeight = std::clamp(maxDriftHeight, 2.0, 120.0);
    maxGroundHeight = std::clamp(maxGroundHeight, 2.0, 120.0);
    meltRate = std::clamp(meltRate, 0.0, 60.0);
    shakeSensitivity = std::clamp(shakeSensitivity, 0.0, 1.0);
    const int mode = static_cast<int>(accumulateMode);
    if (mode < 0 || mode > 3) {
        accumulateMode = AccumulateMode::AllWindows;
    }
    if (layer != SnowLayer::AboveWindows && layer != SnowLayer::BehindWindows) {
        layer = SnowLayer::AboveWindows;
    }
    const int t = static_cast<int>(theme);
    if (t < 0 || t > 2) {
        theme = Theme::System;
    }
}

void Settings::load(const KConfigGroup &g)
{
    const Settings d;
    density = g.readEntry("Density", d.density);
    flakeSize = g.readEntry("FlakeSize", d.flakeSize);
    fallSpeed = g.readEntry("FallSpeed", d.fallSpeed);
    windStrength = g.readEntry("WindStrength", d.windStrength);
    windGustiness = g.readEntry("WindGustiness", d.windGustiness);
    windDirection = g.readEntry("WindDirection", d.windDirection);
    accumulateMode = static_cast<AccumulateMode>(g.readEntry("AccumulateMode", static_cast<int>(d.accumulateMode)));
    accumulation = g.readEntry("Accumulation", d.accumulation);
    maxDriftHeight = g.readEntry("MaxDriftHeight", d.maxDriftHeight);
    groundEnabled = g.readEntry("GroundEnabled", d.groundEnabled);
    maxGroundHeight = g.readEntry("MaxGroundHeight", d.maxGroundHeight);
    meltRate = g.readEntry("MeltRate", d.meltRate);
    shakeSensitivity = g.readEntry("ShakeSensitivity", d.shakeSensitivity);
    layer = static_cast<SnowLayer>(g.readEntry("Layer", static_cast<int>(d.layer)));
    hideOverFullscreen = g.readEntry("HideOverFullscreen", d.hideOverFullscreen);
    theme = static_cast<Theme>(g.readEntry("Theme", static_cast<int>(d.theme)));
    sanitize();
}

void Settings::save(KConfigGroup &g) const
{
    g.writeEntry("ConfigVersion", CurrentConfigVersion);
    g.writeEntry("Density", density);
    g.writeEntry("FlakeSize", flakeSize);
    g.writeEntry("FallSpeed", fallSpeed);
    g.writeEntry("WindStrength", windStrength);
    g.writeEntry("WindGustiness", windGustiness);
    g.writeEntry("WindDirection", windDirection);
    g.writeEntry("AccumulateMode", static_cast<int>(accumulateMode));
    g.writeEntry("Accumulation", accumulation);
    g.writeEntry("MaxDriftHeight", maxDriftHeight);
    g.writeEntry("GroundEnabled", groundEnabled);
    g.writeEntry("MaxGroundHeight", maxGroundHeight);
    g.writeEntry("MeltRate", meltRate);
    g.writeEntry("ShakeSensitivity", shakeSensitivity);
    g.writeEntry("Layer", static_cast<int>(layer));
    g.writeEntry("HideOverFullscreen", hideOverFullscreen);
    g.writeEntry("Theme", static_cast<int>(theme));
}

bool Settings::migrate(KConfigGroup &g)
{
    const int version = g.readEntry("ConfigVersion", 0);
    if (version >= CurrentConfigVersion) {
        return false;
    }
    // Version 0 -> 1: first versioned format. Keys are unchanged; only stamp the version so that
    // future migrations know where to start. User values are never rewritten here.
    g.writeEntry("ConfigVersion", CurrentConfigVersion);
    return true;
}

} // namespace Snowfall
