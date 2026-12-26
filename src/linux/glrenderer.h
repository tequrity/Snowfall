// OpenGL (GL 2.1+/3.x or GLES 2/3) drawing of flakes and drifts into an overlay surface. Same look as the KWin
// renderer and the Windows one: flakes are soft round sprites, drifts use the shared drift shader body
// (src/effect/snowshader.h). No KWin headers: plain QOpenGLFunctions on the surface's own context.
#pragma once

#include "look.h"
#include "simulation.h"

#include <QOpenGLFunctions>
#include <QString>

#include <vector>

namespace Snowfall::Linux
{

class GlRenderer : protected QOpenGLFunctions
{
public:
    GlRenderer() = default;
    ~GlRenderer();
    GlRenderer(const GlRenderer &) = delete;
    GlRenderer &operator=(const GlRenderer &) = delete;

    /// Compiles the shaders in the current context. False (and why) if this context cannot draw the snow.
    bool init(QString *error);
    /// Frees the GL objects; the context must be current.
    void release();
    bool isSoftware() const
    {
        return m_software;
    }

    /// Start a frame: framebuffer `fbWidth`×`fbHeight` device pixels showing the simulation area whose top-left is
    /// (originX, originY); `scale` = device pixels per simulation pixel. Clears to transparent.
    void begin(int fbWidth, int fbHeight, double originX, double originY, double scale);
    /// Flakes with the colour, glow and pulsing of `look` at `time` seconds (look.h).
    void drawFlakes(const std::vector<Flake> &flakes, const Settings &look, double time);
    /// A drift lying on a horizontal edge whose left end is at (x, y), simulation coordinates. `visible` limits it
    /// to the uncovered parts of the edge (nullptr = draw it whole).
    void drawDrift(const Drift &drift, double x, double y, const std::vector<Segment> *visible, const Settings &look, double time);
    void end();

private:
    static constexpr int HeightTexels = 4096;
    struct Program {
        GLuint id = 0;
        GLint mvp = -1;
    };
    bool build(Program &p, const QByteArray &vs, const QByteArray &fs, QString *error);
    void setScissor(double left, double right);
    void setMatrix(GLint location);

    Program m_flake, m_drift;
    GLint m_driftHeights = -1, m_driftTexWidth = -1, m_driftWidth = -1, m_driftSeed = -1, m_driftTime = -1, m_driftOpacity = -1;
    GLint m_driftTint = -1, m_driftEmission = -1;
    GLuint m_heights = 0, m_vbo = 0;
    bool m_ready = false;
    bool m_software = false;
    int m_fbW = 0, m_fbH = 0;
    double m_originX = 0, m_originY = 0, m_scale = 1;
    std::vector<float> m_scratch;
    std::vector<Look::Sprite> m_sprites;
    std::vector<unsigned char> m_row;
};

} // namespace Snowfall::Linux
