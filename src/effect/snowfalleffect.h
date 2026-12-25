// KWin effect: snow falling over the desktop, piling up on windows, shaken off when windows move.
#pragma once

#include "renderer.h"
#include "simulation.h"

#include <effect/effect.h>

#include <chrono>
#include <optional>

namespace KWin
{
class EffectWindow;
class Output;
}

namespace Snowfall
{

class SnowfallEffect : public KWin::Effect
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.tequrity.Snowfall")

public:
    SnowfallEffect();
    ~SnowfallEffect() override;

    void reconfigure(ReconfigureFlags flags) override;
    void prePaintScreen(KWin::ScreenPrePaintData &data, std::chrono::milliseconds presentTime) override;
    void paintScreen(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, int mask, const QRegion &region,
                     KWin::Output *screen) override;
    void postPaintScreen() override;
    void paintWindow(const KWin::RenderTarget &renderTarget, const KWin::RenderViewport &viewport, KWin::EffectWindow *w, int mask,
                     QRegion region, KWin::WindowPaintData &data) override;
    bool isActive() const override;
    int requestedEffectChainPosition() const override;
    bool blocksDirectScanout() const override;

    static bool supported();

public Q_SLOTS:
    /// Throw the snow off every window.
    Q_SCRIPTABLE void shakeAll();
    /// Remove all snow (drifts, ground, flakes in the air keep falling).
    Q_SCRIPTABLE void clearAll();
    /// Diagnostic numbers as JSON (used by tests and the settings app).
    Q_SCRIPTABLE QString stats() const;

private:
    void updateWorld();
    int screenIndex(KWin::Output *output) const;

    Settings m_settings;
    Simulation m_sim;
    Renderer m_renderer;
    QList<KWin::Output *> m_outputs;
    std::optional<std::chrono::milliseconds> m_lastPresent;
    // fps measurement for stats()
    std::chrono::milliseconds m_fpsWindowStart{0};
    int m_framesInWindow = 0;
    double m_fps = 0;
};

} // namespace Snowfall
