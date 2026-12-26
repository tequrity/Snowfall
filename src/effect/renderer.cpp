#include "renderer.h"

#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/gltexture.h>
#include <opengl/glutils.h>
#include <opengl/glvertexbuffer.h>
#include <opengl/openglcontext.h>

#include "snowshader.h"

#include <QImage>
#include <QPainter>
#include <QRadialGradient>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <cstddef>
#include <span>
#include <cmath>
#include <cstdint>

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

// Drift material. v (rows): 0..7 soft rim above the surface, 8..63 depth below the surface (subsurface blue grows
// with depth). u (columns): lighting, 0 = facing the light (top-left), 1 = turned away / in shadow.
constexpr int SnowW = 32;
constexpr int SnowH = 64;
QImage snowImage()
{
    QImage img(SnowW, SnowH, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < SnowH; ++y) {
        for (int x = 0; x < SnowW; ++x) {
            const double u = x / double(SnowW - 1);
            double r, g, b, a;
            const double depth = y < 8 ? 0.0 : (y - 8) / double(SnowH - 8);
            // lit snow is warm white, shade is cold blue (sky light), deep snow glows faintly blue.
            r = 1.0 - 0.20 * u - 0.10 * depth;
            g = 1.0 - 0.13 * u - 0.06 * depth;
            b = 1.0 - 0.03 * u - 0.01 * depth;
            if (y < 8) {
                const double t = (y + 0.5) / 8.0;
                a = t * t;
            } else {
                a = 0.98;
            }
            img.setPixelColor(x, y, QColor::fromRgbF(r, g, b, a));
        }
    }
    return img;
}

// Soft contact shadow cast by the snow on the surface right below the edge.
QImage shadowImage()
{
    QImage img(2, 16, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < 16; ++y) {
        const double t = 1.0 - (y + 0.5) / 16.0;
        for (int x = 0; x < 2; ++x) {
            img.setPixelColor(x, y, QColor::fromRgbF(0.02, 0.03, 0.06, 0.32 * t * t));
        }
    }
    return img;
}

// Smooth deterministic noise in 0..1 (value noise over integer lattice), so the surface and the overhanging
// fringe stay put from frame to frame instead of shimmering.
double hash01(int i)
{
    uint32_t x = static_cast<uint32_t>(i) * 0x9E3779B1u;
    x ^= x >> 15;
    x *= 0x85EBCA77u;
    x ^= x >> 13;
    return (x & 0xFFFFFF) / double(0xFFFFFF);
}
double noise1(double x)
{
    const int i = static_cast<int>(std::floor(x));
    const double f = x - i;
    const double t = f * f * (3 - 2 * f);
    return hash01(i) * (1 - t) + hash01(i + 1) * t;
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
    if (!m_clock.isValid()) {
        m_clock.start();
    }
    if (!m_shadow) {
        m_shadow = GLTexture::upload(shadowImage());
        if (m_shadow) {
            m_shadow->setFilter(GL_LINEAR);
            m_shadow->setWrapMode(GL_CLAMP_TO_EDGE);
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

double Renderer::seconds()
{
    if (!m_clock.isValid()) {
        m_clock.start();
    }
    return std::fmod(m_clock.elapsed() / 1000.0, 3600.0);
}

// Flake sprites carry everything in KWin's two vertex attributes (KWin's vertex buffers know only these two):
// position = (x, y, u, v), texcoord = (r, g, b, alpha), alpha < 0 marks a halo.
namespace
{
const char *FlakeShaderVs = R"(
uniform mat4 modelViewProjectionMatrix;
in vec4 position;
in vec4 texcoord;
out vec2 uv;
out vec4 tintAlpha;
void main()
{
    uv = position.zw;
    tintAlpha = texcoord;
    gl_Position = modelViewProjectionMatrix * vec4(position.xy, 0.0, 1.0);
}
)";
const char *FlakeShaderFsHead = R"(
uniform float opacity;
in vec2 uv;
in vec4 tintAlpha;
out vec4 fragColor;
)";
const char *FlakeShaderFsMain = R"(
void main()
{
    float halo = tintAlpha.a < 0.0 ? 1.0 : 0.0;
    fragColor = flakeColor(uv, tintAlpha.rgb, abs(tintAlpha.a), halo) * opacity;
}
)";
struct FlakeVertex {
    float x, y, u, v;
    float r, g, b, a;
};
} // namespace

bool Renderer::ensureFlakeShader()
{
    if (m_flakeShaderTried) {
        return m_flakeShader && m_flakeShader->isValid();
    }
    m_flakeShaderTried = true;
    const OpenGlContext *ctx = OpenGlContext::currentContext();
    const QByteArray header = ctx && ctx->isOpenGLES() ? QByteArrayLiteral("#version 300 es\nprecision highp float;\n")
                                                       : QByteArrayLiteral("#version 140\n");
    m_flakeShader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, header + FlakeShaderVs,
                                                                    header + FlakeShaderFsHead + Shader::FlakeBody + FlakeShaderFsMain);
    if (!m_flakeShader || !m_flakeShader->isValid()) {
        qWarning("snowfall: flake shader failed, drawing plain white flakes");
        m_flakeShader.reset();
        return false;
    }
    return true;
}

void Renderer::drawFlakes(const RenderTarget &target, const RenderViewport &viewport, const std::vector<Flake> &flakes,
                          const QRectF &clip, double opacity)
{
    ensureTextures();
    const double scale = viewport.scale();
    if (ensureFlakeShader()) {
        Look::sprites(flakes, seconds(), m_look, m_sprites);
        std::vector<FlakeVertex> verts;
        verts.reserve(m_sprites.size() * 6);
        for (const Look::Sprite &sp : m_sprites) {
            if (sp.x + sp.half < clip.left() || sp.x - sp.half > clip.right() || sp.y + sp.half < clip.top()
                || sp.y - sp.half > clip.bottom()) {
                continue;
            }
            const float x0 = float((sp.x - sp.half) * scale), x1 = float((sp.x + sp.half) * scale);
            const float y0 = float((sp.y - sp.half) * scale), y1 = float((sp.y + sp.half) * scale);
            const float a = sp.halo ? -sp.alpha : sp.alpha;
            const FlakeVertex q[4] = {{x0, y0, 0, 0, sp.color.r, sp.color.g, sp.color.b, a},
                                      {x1, y0, 1, 0, sp.color.r, sp.color.g, sp.color.b, a},
                                      {x1, y1, 1, 1, sp.color.r, sp.color.g, sp.color.b, a},
                                      {x0, y1, 0, 1, sp.color.r, sp.color.g, sp.color.b, a}};
            verts.insert(verts.end(), {q[0], q[1], q[2], q[0], q[2], q[3]});
        }
        if (verts.empty()) {
            return;
        }
        static constexpr GLVertexAttrib layout[] = {
            {VA_Position, 4, GL_FLOAT, offsetof(FlakeVertex, x)},
            {VA_TexCoord, 4, GL_FLOAT, offsetof(FlakeVertex, r)},
        };
        GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
        vbo->reset();
        vbo->setAttribLayout(std::span(layout), sizeof(FlakeVertex));
        vbo->setData(verts.data(), verts.size() * sizeof(FlakeVertex));
        vbo->setVertexCount(int(verts.size()));
        ShaderManager::instance()->pushShader(m_flakeShader.get());
        m_flakeShader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
        m_flakeShader->setUniform("opacity", float(opacity));
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // premultiplied alpha; halos are mostly light (little alpha)
        vbo->render(GL_TRIANGLES);
        glDisable(GL_BLEND);
        ShaderManager::instance()->popShader();
        return;
    }
    // Fallback without the shader: plain white flakes grouped by brightness (one modulation constant per group).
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

void Renderer::drawDriftFallback(const RenderTarget &target, const RenderViewport &viewport, const Drift &drift, double x, double y,
                         double opacity)
{
    ensureTextures();
    const auto &h = drift.columns();
    if (h.empty()) {
        return;
    }
    const double scale = viewport.scale();
    const double w = Drift::ColumnWidth;
    const int n = static_cast<int>(h.size());
    const double right = x + drift.width();
    // Seed the noise by the drift's position so neighbouring windows don't look identical.
    const double seed = std::fmod(x * 0.137 + y * 0.071, 1000.0);

    // Surface height at column boundary j (0..n), with a gentle, height-scaled wobble: real snow is never flat.
    std::vector<double> top(n + 1);
    for (int j = 0; j <= n; ++j) {
        const double a = j > 0 ? h[j - 1] : 0.0;
        const double b = j < n ? h[j] : 0.0;
        double v = (j == 0 || j == n) ? std::max(a, b) * 0.5 : (a + b) * 0.5;
        if (v > 0.15) {
            v += (noise1(seed + j * 0.09) - 0.5) * std::min(1.6, v * 0.18) + (noise1(seed * 1.7 + j * 0.45) - 0.5) * std::min(0.5, v * 0.06);
            v = std::max(0.0, v);
        }
        top[j] = v;
    }

    auto vtx = [scale](double px, double py, float u, float v) {
        return GLVertex2D{QVector2D(px * scale, py * scale), QVector2D(u, v)};
    };
    auto quad = [&](std::vector<GLVertex2D> &out, const GLVertex2D &tl, const GLVertex2D &tr, const GLVertex2D &br, const GLVertex2D &bl) {
        out.push_back(tl);
        out.push_back(tr);
        out.push_back(br);
        out.push_back(tl);
        out.push_back(br);
        out.push_back(bl);
    };
    const float uHalf = 0.5f / SnowW;
    auto light = [&](double slope) { // slope = rise to the right (px/px); light comes from the upper left
        return static_cast<float>(std::clamp(0.28 - 0.55 * slope, 0.0, 1.0) * (1.0 - 2 * uHalf) + uHalf);
    };

    std::vector<GLVertex2D> body, shadow;
    body.reserve(n * 24);
    shadow.reserve(n * 6);
    for (int i = 0; i < n; ++i) {
        const double hl = top[i], hr = top[i + 1];
        const double hc = h[i];
        if (hl < 0.15 && hr < 0.15) {
            continue;
        }
        const double x0 = x + i * w;
        const double x1 = std::min(x + (i + 1) * w, right);
        if (x1 <= x0) {
            continue;
        }
        const float uTop = light((hr - hl) / w);
        const float uBase = std::max(uTop, 0.62f); // the bottom of the layer is in its own shade
        const double depth = std::max(hl, hr);
        const float vBottom = static_cast<float>(std::min(1.0, RimV + depth / 48.0));
        // Body: from the surface down to the edge line.
        quad(body, vtx(x0, y - hl, uTop, RimV), vtx(x1, y - hr, uTop, RimV), vtx(x1, y, uBase, vBottom), vtx(x0, y, uBase, vBottom));
        // Soft anti-aliased rim just above the surface.
        quad(body, vtx(x0, y - hl - RimPx, uTop, 0), vtx(x1, y - hr - RimPx, uTop, 0), vtx(x1, y - hr, uTop, RimV), vtx(x0, y - hl, uTop, RimV));

        // Overhang: thicker snow sags a little over the front edge as an uneven, rounded fringe.
        const double lipL = std::min(4.5, 0.2 * std::min(hl, hc)) * (0.45 + 0.55 * noise1(seed * 3.1 + (i) * 0.33));
        const double lipR = std::min(4.5, 0.2 * std::min(hr, hc)) * (0.45 + 0.55 * noise1(seed * 3.1 + (i + 1) * 0.33));
        if (lipL > 0.3 || lipR > 0.3) {
            const float uLip = 0.8f; // underside, facing away from the light
            const float vLip = static_cast<float>(RimV + 0.15);
            quad(body, vtx(x0, y, uBase, vBottom), vtx(x1, y, uBase, vBottom), vtx(x1, y + lipR, uLip, vLip), vtx(x0, y + lipL, uLip, vLip));
            quad(body, vtx(x0, y + lipL, uLip, RimV), vtx(x1, y + lipR, uLip, RimV), vtx(x1, y + lipR + RimPx, uLip, 0),
                 vtx(x0, y + lipL + RimPx, uLip, 0));
        }
        // Contact shadow on the surface below.
        const double sh = std::min(6.0, 1.0 + 0.35 * hc);
        quad(shadow, vtx(x0, y + lipL * 0.6, 0, 0), vtx(x1, y + lipR * 0.6, 1, 0), vtx(x1, y + lipR * 0.6 + sh, 1, 1),
             vtx(x0, y + lipL * 0.6 + sh, 0, 1));
    }
    render(target, viewport, m_shadow.get(), shadow, static_cast<float>(opacity));
    render(target, viewport, m_snow.get(), body, static_cast<float>(opacity));

    // Glints: a few crystals on the surface catch the light and twinkle slowly.
    const double t = m_clock.isValid() ? m_clock.elapsed() / 1000.0 : 0.0;
    std::vector<GLVertex2D> glints;
    for (int i = 2; i + 2 < n; i += 3) {
        const double hv = h[i];
        if (hv < 2.0 || hash01(i * 7 + static_cast<int>(seed)) > 0.22) {
            continue;
        }
        const double phase = hash01(i * 13 + 5) * 6.2832;
        const double speed = 0.6 + hash01(i * 31 + 1) * 1.2;
        const double b = std::pow(std::max(0.0, std::sin(t * speed + phase)), 12.0);
        if (b < 0.05) {
            continue;
        }
        const double gx = x + (i + 0.5) * w;
        const double gy = y - top[i] + 0.6 + hash01(i * 3) * std::min(3.0, hv * 0.4);
        const double r = 1.1 + 0.9 * b;
        quad(glints, vtx(gx - r, gy - r, 0, 0), vtx(gx + r, gy - r, 1, 0), vtx(gx + r, gy + r, 1, 1), vtx(gx - r, gy + r, 0, 1));
    }
    render(target, viewport, m_flake.get(), glints, static_cast<float>(opacity));
}

bool Renderer::ensureDriftShader()
{
    if (m_shaderTried) {
        return m_driftShader && m_driftShader->isValid();
    }
    m_shaderTried = true;
    const OpenGlContext *ctx = OpenGlContext::currentContext();
    const QByteArray header = ctx && ctx->isOpenGLES() ? QByteArrayLiteral("#version 300 es\nprecision highp float;\n")
                                                       : QByteArrayLiteral("#version 140\n");
    m_driftShader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, header + Shader::Vertex, header + Shader::GlslFragmentHead + Shader::Body + Shader::GlslFragmentMain);
    if (!m_driftShader || !m_driftShader->isValid()) {
        qWarning("snowfall: drift shader failed, using the simple look");
        m_driftShader.reset();
        return false;
    }
    m_heights = GLTexture::allocate(GL_RGBA8, QSize(HeightTexels, 1));
    if (!m_heights) {
        m_driftShader.reset();
        return false;
    }
    m_heights->setFilter(GL_LINEAR);
    m_heights->setWrapMode(GL_CLAMP_TO_EDGE);
    return true;
}

void Renderer::drawDrift(const RenderTarget &target, const RenderViewport &viewport, const Drift &drift, double x, double y,
                         double opacity)
{
    ensureTextures();
    const auto &h = drift.columns();
    if (h.empty() || drift.empty()) {
        return;
    }
    if (!ensureDriftShader() || static_cast<int>(h.size()) > HeightTexels) {
        drawDriftFallback(target, viewport, drift, x, y, opacity);
        return;
    }
    const int n = static_cast<int>(h.size());
    QImage row(n, 1, QImage::Format_RGBA8888);
    uchar *px = row.bits();
    double maxH = 0;
    for (int i = 0; i < n; ++i) {
        const double v = std::clamp(h[i] * 2.0, 0.0, 255.99);
        px[i * 4 + 0] = static_cast<uchar>(std::floor(v));
        px[i * 4 + 1] = static_cast<uchar>((v - std::floor(v)) * 255.0);
        px[i * 4 + 2] = 0;
        px[i * 4 + 3] = 255;
        maxH = std::max(maxH, double(h[i]));
    }
    m_heights->update(row, QRegion(0, 0, n, 1));

    // Quad covering the lumpy crest above and the overhang + contact shadow below the edge.
    const double above = maxH + 5.0, below = std::min(9.0, 0.32 * maxH) + 2.0 + 0.4 * maxH + 3.0;
    const double x0 = x, x1 = x + drift.width();
    const double scale = viewport.scale();
    auto vtx = [scale](double gx, double gy, double lx, double ly) {
        return GLVertex2D{QVector2D(gx * scale, gy * scale), QVector2D(lx, ly)};
    };
    const std::vector<GLVertex2D> verts{
        vtx(x0, y - above, 0, above), vtx(x1, y - above, x1 - x0, above), vtx(x1, y + below, x1 - x0, -below),
        vtx(x0, y - above, 0, above), vtx(x1, y + below, x1 - x0, -below), vtx(x0, y + below, 0, -below),
    };
    GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
    vbo->reset();
    vbo->setVertices(verts);

    ShaderManager::instance()->pushShader(m_driftShader.get());
    m_driftShader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
    m_driftShader->setUniform("heights", 0);
    m_driftShader->setUniform("texWidth", float(HeightTexels));
    m_driftShader->setUniform("width", float(drift.width()));
    m_driftShader->setUniform("seed", float(std::fmod(x * 0.0137 + y * 0.0071, 97.0)));
    m_driftShader->setUniform("time", float(seconds()));
    m_driftShader->setUniform("opacity", float(opacity));
    const Look::DriftLook look = Look::driftLook(m_look, seconds());
    m_driftShader->setUniform("tint", QVector3D(look.tint.r, look.tint.g, look.tint.b));
    m_driftShader->setUniform("emission", look.emission);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    m_heights->bind();
    vbo->render(GL_TRIANGLES);
    m_heights->unbind();
    glDisable(GL_BLEND);
    ShaderManager::instance()->popShader();
}

} // namespace Snowfall
