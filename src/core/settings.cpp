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

// "#RRGGBB" (also without '#'); anything else gives the fallback.
unsigned parseColor(const QString &text, unsigned fallback)
{
    QString t = text.trimmed();
    if (t.startsWith(QLatin1Char('#'))) {
        t.remove(0, 1);
    }
    if (t.size() != 6) {
        return fallback;
    }
    bool ok = false;
    const unsigned v = t.toUInt(&ok, 16);
    return ok ? v : fallback;
}
} // namespace

QString colorName(unsigned rgb)
{
    return QStringLiteral("#%1").arg(rgb & 0xFFFFFF, 6, 16, QLatin1Char('0')).toUpper();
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
    flakeColor &= 0xFFFFFF;
    brightness = std::clamp(brightness, 0.3, 2.0);
    glow = std::clamp(glow, 0.0, 1.0);
    pulseDepth = std::clamp(pulseDepth, 0.0, 1.0);
    pulseSpeed = std::clamp(pulseSpeed, 0.0, 1.0);
    if (colorMode != ColorMode::Single && colorMode != ColorMode::Multicolor) {
        colorMode = ColorMode::Single;
    }
    const int sync = static_cast<int>(pulseSync);
    if (sync < 0 || sync > 2) {
        pulseSync = PulseSync::Random;
    }
    if (motion != Motion::Fall && motion != Motion::Hover) {
        motion = Motion::Fall;
    }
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
    colorMode = static_cast<ColorMode>(g.value(QStringLiteral("ColorMode"), static_cast<int>(d.colorMode)).toInt());
    flakeColor = parseColor(g.value(QStringLiteral("FlakeColor"), colorName(d.flakeColor)).toString(), d.flakeColor);
    brightness = g.value(QStringLiteral("Brightness"), d.brightness).toDouble();
    glow = g.value(QStringLiteral("Glow"), d.glow).toDouble();
    pulseDepth = g.value(QStringLiteral("PulseDepth"), d.pulseDepth).toDouble();
    pulseSpeed = g.value(QStringLiteral("PulseSpeed"), d.pulseSpeed).toDouble();
    pulseSync = static_cast<PulseSync>(g.value(QStringLiteral("PulseSync"), static_cast<int>(d.pulseSync)).toInt());
    motion = static_cast<Motion>(g.value(QStringLiteral("Motion"), static_cast<int>(d.motion)).toInt());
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
    g.setValue(QStringLiteral("ColorMode"), static_cast<int>(colorMode));
    g.setValue(QStringLiteral("FlakeColor"), colorName(flakeColor));
    g.setValue(QStringLiteral("Brightness"), brightness);
    g.setValue(QStringLiteral("Glow"), glow);
    g.setValue(QStringLiteral("PulseDepth"), pulseDepth);
    g.setValue(QStringLiteral("PulseSpeed"), pulseSpeed);
    g.setValue(QStringLiteral("PulseSync"), static_cast<int>(pulseSync));
    g.setValue(QStringLiteral("Motion"), static_cast<int>(motion));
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
