// OpenGL drawing of flakes and drifts inside KWin's compositor.
#pragma once

#include "simulation.h"

#include <QRectF>
#include <memory>
#include <vector>

namespace KWin
{
class GLTexture;
class RenderTarget;
class RenderViewport;
}

namespace Snowfall
{

class Renderer
{
public:
    Renderer();
    ~Renderer();

    /// Draw falling flakes that intersect `clip` (logical, global coordinates).
    void drawFlakes(const KWin::RenderTarget &target, const KWin::RenderViewport &viewport, const std::vector<Flake> &flakes,
                    const QRectF &clip, double opacity = 1.0);
    /// Draw a drift lying on a horizontal edge whose left end is at (x, y) in global coordinates.
    void drawDrift(const KWin::RenderTarget &target, const KWin::RenderViewport &viewport, const Drift &drift, double x, double y,
                   double opacity = 1.0);

private:
    void ensureTextures();
    std::unique_ptr<KWin::GLTexture> m_flake;
    std::unique_ptr<KWin::GLTexture> m_snow;
};

} // namespace Snowfall
