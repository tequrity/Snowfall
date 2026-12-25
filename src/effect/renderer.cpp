#include "renderer.h"

#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/gltexture.h>
#include <opengl/glutils.h>
#include <opengl/glvertexbuffer.h>

#include <QImage>
#include <QPainter>
#include <QRadialGradient>
#include <QVector2D>
#include <QVector4D>
#include <cmath>

using namespace KWin;

namespace Snowfall
{

namespace
{
QImage flakeImage()
{
    const int size = 64;
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QRadialGradient g(size / 2.0, size / 2.0, size / 2.0);
    g.setColorAt(0.0, QColor(255, 255, 255, 255));
    g.setColorAt(0.35, QColor(255, 255, 255, 215));
    g.setColorAt(0.7, QColor(240, 245, 255, 70));
    g.setColorAt(1.0, QColor(235, 242, 255, 0));
    p.fillRect(img.rect(), g);
    return img;
}

// Vertical profile of a drift: soft top rim (rows 0..7), bright snow fading to bluish shade below.
QImage snowImage()
{
    const int h = 64;
    QImage img(4, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        QColor c;
        if (y < 8) {
            const double a = (y + 0.5) / 8.0;
            c = QColor::fromRgbF(1.0, 1.0, 1.0, a * a);
        } else {
            const double t = (y - 8) / double(h - 8);
            c = QColor::fromRgbF(1.0 - 0.12 * t, 1.0 - 0.08 * t, 1.0 - 0.02 * t, 0.97);
        }
        for (int x = 0; x < 4; ++x) {
            img.setPixelColor(x, y, c);
        }
    }
    return img;
}

struct Vertex {
    QVector2D pos;
    QVector2D tex;
};

constexpr float RimV = 8.0f / 64.0f;
constexpr double RimPx = 1.6; // soft rim thickness above the surface

void pushQuad(std::vector<GLVertex2D> &v, double x0, double y0, double x1, double y1, float u0, float v0, float u1, float v1,
              double scale)
{
    const QVector2D a(x0 * scale, y0 * scale), b(x1 * scale, y0 * scale), c(x1 * scale, y1 * scale), d(x0 * scale, y1 * scale);
    v.push_back({a, {u0, v0}});
    v.push_back({b, {u1, v0}});
    v.push_back({c, {u1, v1}});
    v.push_back({a, {u0, v0}});
    v.push_back({c, {u1, v1}});
    v.push_back({d, {u0, v1}});
}

void render(const RenderTarget &target, const RenderViewport &viewport, GLTexture *texture, const std::vector<GLVertex2D> &verts,
            float alpha)
{
    if (verts.empty() || !texture) {
        return;
    }
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setVertices(verts);

    ShaderBinder binder(ShaderTrait::MapTexture | ShaderTrait::Modulate | ShaderTrait::TransformColorspace);
    GLShader *shader = binder.shader();
    shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
    shader->setUniform(GLShader::Vec4Uniform::ModulationConstant, QVector4D(alpha, alpha, alpha, alpha));
    shader->setColorspaceUniforms(ColorDescription::sRGB, target.colorDescription(), RenderingIntent::Perceptual);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // premultiplied alpha
    texture->bind();
    vbo->render(GL_TRIANGLES);
    texture->unbind();
    glDisable(GL_BLEND);
}
} // namespace

Renderer::Renderer() = default;
Renderer::~Renderer() = default;

void Renderer::ensureTextures()
{
    if (!m_flake) {
        m_flake = GLTexture::upload(flakeImage());
        if (m_flake) {
            m_flake->setFilter(GL_LINEAR_MIPMAP_LINEAR);
            m_flake->generateMipmaps();
            m_flake->setWrapMode(GL_CLAMP_TO_EDGE);
        }
    }
    if (!m_snow) {
        m_snow = GLTexture::upload(snowImage());
        if (m_snow) {
            m_snow->setFilter(GL_LINEAR);
            m_snow->setWrapMode(GL_CLAMP_TO_EDGE);
        }
    }
}

void Renderer::drawFlakes(const RenderTarget &target, const RenderViewport &viewport, const std::vector<Flake> &flakes,
                          const QRectF &clip, double opacity)
{
    ensureTextures();
    const double scale = viewport.scale();
    // Group by brightness so each group is one draw call with a single modulation constant.
    static constexpr int Buckets = 4;
    std::vector<GLVertex2D> verts[Buckets];
    for (const Flake &f : flakes) {
        const double s = f.r * 2.0; // texture has a soft halo: draw it twice the radius
        if (f.x + s < clip.left() || f.x - s > clip.right() || f.y + s < clip.top() || f.y - s > clip.bottom()) {
            continue;
        }
        const int b = std::clamp(static_cast<int>(f.alpha * Buckets), 0, Buckets - 1);
        pushQuad(verts[b], f.x - s, f.y - s, f.x + s, f.y + s, 0, 0, 1, 1, scale);
    }
    for (int b = 0; b < Buckets; ++b) {
        const float alpha = static_cast<float>((b + 0.5) / Buckets * opacity);
        render(target, viewport, m_flake.get(), verts[b], alpha);
    }
}

void Renderer::drawDrift(const RenderTarget &target, const RenderViewport &viewport, const Drift &drift, double x, double y,
                         double opacity)
{
    ensureTextures();
    const auto &h = drift.columns();
    if (h.empty()) {
        return;
    }
    const double scale = viewport.scale();
    std::vector<GLVertex2D> verts;
    verts.reserve(h.size() * 12);
    const double w = Drift::ColumnWidth;
    const int n = static_cast<int>(h.size());
    for (int i = 0; i < n; ++i) {
        // Interpolate the surface between column centres so the top is smooth.
        const double hl = i > 0 ? (h[i - 1] + h[i]) * 0.5 : h[i] * 0.5;
        const double hr = i + 1 < n ? (h[i] + h[i + 1]) * 0.5 : h[i] * 0.5;
        if (hl < 0.15 && hr < 0.15) {
            continue;
        }
        const double x0 = x + i * w;
        const double x1 = std::min(x + (i + 1) * w, x + drift.width());
        if (x1 <= x0) {
            continue;
        }
        const double depth = std::max(hl, hr);
        const float vBottom = static_cast<float>(std::min(1.0, RimV + depth / 40.0));
        // Body: a trapezoid from the edge line up to the surface (two triangles with sloped top).
        const QVector2D bl(x0 * scale, y * scale), br(x1 * scale, y * scale);
        const QVector2D tl(x0 * scale, (y - hl) * scale), tr(x1 * scale, (y - hr) * scale);
        verts.push_back({tl, {0, RimV}});
        verts.push_back({tr, {1, RimV}});
        verts.push_back({br, {1, vBottom}});
        verts.push_back({tl, {0, RimV}});
        verts.push_back({br, {1, vBottom}});
        verts.push_back({bl, {0, vBottom}});
        // Rim: soft anti-aliased edge just above the surface.
        const QVector2D rl(x0 * scale, (y - hl - RimPx) * scale), rr(x1 * scale, (y - hr - RimPx) * scale);
        verts.push_back({rl, {0, 0}});
        verts.push_back({rr, {1, 0}});
        verts.push_back({tr, {1, RimV}});
        verts.push_back({rl, {0, 0}});
        verts.push_back({tr, {1, RimV}});
        verts.push_back({tl, {0, RimV}});
    }
    render(target, viewport, m_snow.get(), verts, static_cast<float>(opacity));
}

} // namespace Snowfall
