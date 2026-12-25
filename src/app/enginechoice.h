// Linux: which engine draws the snow. On KDE Plasma with the Snowfall KWin effect installed and loadable by the
// running KWin, the effect (it draws behind windows with pixel-exact occlusion). Everywhere else the overlay
// engine in `snowfall daemon`. SNOWFALL_ENGINE=overlay|kwin-effect forces one (tests, troubleshooting).
#pragma once

#include <QString>

namespace Snowfall
{

enum class EngineKind {
    KWinEffect,
    Overlay,
};

/// What the choice depends on (gathered by probeEngineFacts, given directly in tests).
struct EngineFacts {
    QString forced;            // SNOWFALL_ENGINE
    bool kdeSession = false;   // XDG_CURRENT_DESKTOP contains KDE
    bool effectKnown = false;  // the running KWin lists the snowfall effect
    bool effectUsable = false; // …and has it loaded or reports it as supported (built for this KWin, GL compositing)
};

EngineKind chooseEngine(const EngineFacts &facts);
/// Reads the environment and, only on a KDE session without a forced choice, asks KWin over D-Bus.
EngineFacts probeEngineFacts();
/// chooseEngine(probeEngineFacts()), asked once per process.
EngineKind selectedEngine();
/// SNOWFALL_ENGINE names a valid engine.
bool engineForced();
QString engineName(EngineKind kind); // "kwin-effect" | "overlay"

} // namespace Snowfall
