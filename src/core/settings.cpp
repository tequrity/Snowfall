#include "settings.h"

#include "settingsstore.h"

#include <QVariant>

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

namespace
{
// Only a clear yes/no counts: a hand-edited "maybe" must not switch on something like automatic installs. Read as
// text (the stores convert to the type of the default, and any non-empty text would become `true`).
bool strictBool(const QVariant &v, bool fallback)
{
    if (v.typeId() == QMetaType::Bool) {
        return v.toBool();
    }
    const QString s = v.toString().trimmed().toLower();
    if (s == QLatin1String("true") || s == QLatin1String("1")) {
        return true;
    }
    if (s == QLatin1String("false") || s == QLatin1String("0")) {
        return false;
    }
    return fallback;
}
} // namespace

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
    if (language != Language::English && language != Language::Ukrainian) {
        language = Language::English; // also the former "as in the system" (0)
    }
}

void Settings::load(const SettingsStore &g)
{
    const Settings d;
    density = g.value(QStringLiteral("Density"), d.density).toDouble();
    flakeSize = g.value(QStringLiteral("FlakeSize"), d.flakeSize).toDouble();
    fallSpeed = g.value(QStringLiteral("FallSpeed"), d.fallSpeed).toDouble();
    windStrength = g.value(QStringLiteral("WindStrength"), d.windStrength).toDouble();
    windGustiness = g.value(QStringLiteral("WindGustiness"), d.windGustiness).toDouble();
    windDirection = g.value(QStringLiteral("WindDirection"), d.windDirection).toDouble();
    accumulateMode = static_cast<AccumulateMode>(g.value(QStringLiteral("AccumulateMode"), static_cast<int>(d.accumulateMode)).toInt());
    accumulation = g.value(QStringLiteral("Accumulation"), d.accumulation).toDouble();
    maxDriftHeight = g.value(QStringLiteral("MaxDriftHeight"), d.maxDriftHeight).toDouble();
    groundEnabled = g.value(QStringLiteral("GroundEnabled"), d.groundEnabled).toBool();
    maxGroundHeight = g.value(QStringLiteral("MaxGroundHeight"), d.maxGroundHeight).toDouble();
    meltRate = g.value(QStringLiteral("MeltRate"), d.meltRate).toDouble();
    shakeSensitivity = g.value(QStringLiteral("ShakeSensitivity"), d.shakeSensitivity).toDouble();
    layer = static_cast<SnowLayer>(g.value(QStringLiteral("Layer"), static_cast<int>(d.layer)).toInt());
    hideOverFullscreen = g.value(QStringLiteral("HideOverFullscreen"), d.hideOverFullscreen).toBool();
    checkUpdates = g.value(QStringLiteral("CheckUpdates"), d.checkUpdates).toBool();
    autoInstallUpdates = strictBool(g.value(QStringLiteral("AutoInstallUpdates"), QString()), d.autoInstallUpdates);
    theme = static_cast<Theme>(g.value(QStringLiteral("Theme"), static_cast<int>(d.theme)).toInt());
    language = static_cast<Language>(g.value(QStringLiteral("Language"), static_cast<int>(d.language)).toInt());
    sanitize();
}

void Settings::save(SettingsStore &g) const
{
    g.setValue(QStringLiteral("ConfigVersion"), CurrentConfigVersion);
    g.setValue(QStringLiteral("Density"), density);
    g.setValue(QStringLiteral("FlakeSize"), flakeSize);
    g.setValue(QStringLiteral("FallSpeed"), fallSpeed);
    g.setValue(QStringLiteral("WindStrength"), windStrength);
    g.setValue(QStringLiteral("WindGustiness"), windGustiness);
    g.setValue(QStringLiteral("WindDirection"), windDirection);
    g.setValue(QStringLiteral("AccumulateMode"), static_cast<int>(accumulateMode));
    g.setValue(QStringLiteral("Accumulation"), accumulation);
    g.setValue(QStringLiteral("MaxDriftHeight"), maxDriftHeight);
    g.setValue(QStringLiteral("GroundEnabled"), groundEnabled);
    g.setValue(QStringLiteral("MaxGroundHeight"), maxGroundHeight);
    g.setValue(QStringLiteral("MeltRate"), meltRate);
    g.setValue(QStringLiteral("ShakeSensitivity"), shakeSensitivity);
    g.setValue(QStringLiteral("Layer"), static_cast<int>(layer));
    g.setValue(QStringLiteral("HideOverFullscreen"), hideOverFullscreen);
    g.setValue(QStringLiteral("CheckUpdates"), checkUpdates);
    g.setValue(QStringLiteral("AutoInstallUpdates"), autoInstallUpdates);
    g.setValue(QStringLiteral("Theme"), static_cast<int>(theme));
    g.setValue(QStringLiteral("Language"), static_cast<int>(language));
}

bool Settings::migrate(SettingsStore &g)
{
    const int version = g.value(QStringLiteral("ConfigVersion"), 0).toInt();
    if (version >= CurrentConfigVersion) {
        return false;
    }
    // Version 0 -> 1: first versioned format. Keys are unchanged; only stamp the version so that
    // future migrations know where to start. User values are never rewritten here.
    g.setValue(QStringLiteral("ConfigVersion"), CurrentConfigVersion);
    return true;
}

} // namespace Snowfall
