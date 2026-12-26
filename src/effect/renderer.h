// OpenGL drawing of flakes and drifts inside KWin's compositor.
#pragma once

#include "look.h"
#include "simulation.h"

#include <QElapsedTimer>
#include <QRectF>
#include <memory>
#include <vector>

namespace KWin
{
class GLTexture;
class GLShader;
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

    /// Colour, glow and pulsing to draw with (look.h); the defaults are plain white snow.
    void setLook(const Settings &settings)
    {
        m_look = settings;
    }
    /// Draw falling flakes that intersect `clip` (logical, global coordinates).
    void drawFlakes(const KWin::RenderTarget &target, const KWin::RenderViewport &viewport, const std::vector<Flake> &flakes,
                    const QRectF &clip, double opacity = 1.0);
    /// Draw a drift lying on a horizontal edge whose left end is at (x, y) in global coordinates.
    void drawDrift(const KWin::RenderTarget &target, const KWin::RenderViewport &viewport, const Drift &drift, double x, double y,
                   double opacity = 1.0);

private:
    static constexpr int HeightTexels = 4096; // columns of the widest drift drawn with the shader (8192 px)
    void ensureTextures();
    bool ensureDriftShader();
    bool ensureFlakeShader();
    double seconds();
    void drawDriftFallback(const KWin::RenderTarget &target, const KWin::RenderViewport &viewport, const Drift &drift, double x,
                           double y, double opacity);
    std::unique_ptr<KWin::GLTexture> m_flake;
    std::unique_ptr<KWin::GLTexture> m_snow;
    std::unique_ptr<KWin::GLTexture> m_shadow;
    std::unique_ptr<KWin::GLShader> m_driftShader;
    std::unique_ptr<KWin::GLShader> m_flakeShader;
    bool m_flakeShaderTried = false;
    Settings m_look;
    std::vector<Look::Sprite> m_sprites;
    std::unique_ptr<KWin::GLTexture> m_heights;
    bool m_shaderTried = false;
    QElapsedTimer m_clock; // drives the glints' twinkle
};

} // namespace Snowfall
