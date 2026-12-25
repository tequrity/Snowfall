#include "enginechoice.h"

#include "effectcontrol.h"

#include <QStringList>

namespace Snowfall
{

namespace
{
const QString OverlayName = QStringLiteral("overlay");
const QString EffectName = QStringLiteral("kwin-effect");
} // namespace

QString engineName(EngineKind kind)
{
    return kind == EngineKind::KWinEffect ? EffectName : OverlayName;
}

EngineKind chooseEngine(const EngineFacts &f)
{
    if (f.forced == OverlayName) {
        return EngineKind::Overlay;
    }
    if (f.forced == EffectName) {
        return EngineKind::KWinEffect;
    }
    return f.kdeSession && f.effectKnown && f.effectUsable ? EngineKind::KWinEffect : EngineKind::Overlay;
}

bool engineForced()
{
    const QString forced = qEnvironmentVariable("SNOWFALL_ENGINE");
    return forced == OverlayName || forced == EffectName;
}

EngineFacts probeEngineFacts()
{
    EngineFacts f;
    f.forced = qEnvironmentVariable("SNOWFALL_ENGINE");
    if (engineForced()) {
        return f;
    }
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    f.kdeSession = desktops.contains(QStringLiteral("KDE"), Qt::CaseInsensitive);
    if (!f.kdeSession) {
        return f;
    }
    const EffectControl effect;
    f.effectKnown = effect.isAvailable();
    f.effectUsable = f.effectKnown && (effect.isLoaded() || effect.isSupported());
    return f;
}

EngineKind selectedEngine()
{
    static const EngineKind kind = chooseEngine(probeEngineFacts());
    return kind;
}

} // namespace Snowfall
