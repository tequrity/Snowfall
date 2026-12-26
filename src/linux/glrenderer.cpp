#include "glrenderer.h"
#include "i18n.h"

#include "snowshader.h"

#include <QOpenGLContext>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Snowfall::Linux
{

namespace
{
enum Attribute : GLuint { Position = 0, Texcoord = 1, Alpha = 2 };

// GLSL dialect of the current context: "modern" (GLSL 1.40 / ES 3.00, in/out) or "legacy" (GLSL 1.20 / ES 1.00,
// attribute/varying). The drift shader body is the same text in both.
struct Dialect {
    QByteArray header;
    bool modern = true;
};

Dialect dialect(QOpenGLContext *ctx)
{
    const QSurfaceFormat f = ctx->format();
    const auto v = std::make_pair(f.majorVersion(), f.minorVersion());
    if (ctx->isOpenGLES()) {
        if (v >= std::make_pair(3, 0)) {
            return {QByteArrayLiteral("#version 300 es\nprecision highp float;\n"), true};
        }
        return {QByteArrayLiteral("#version 100\nprecision highp float;\n"), false};
    }
    if (v >= std::make_pair(3, 1)) {
        return {QByteArrayLiteral("#version 140\n"), true};
    }
    return {QByteArrayLiteral("#version 120\n"), false};
}

// Vertex/fragment heads that let one shader text compile in both dialects.
const char *VsModern = "#define attribute in\n#define varying out\n";
const char *FsModern = "#define varying in\nout vec4 fragColor;\n#define FRAG_OUT fragColor\n";
const char *VsLegacy = "";
const char *FsLegacy = "#define FRAG_OUT gl_FragColor\n";

// Flake sprites: the shared Shader::FlakeBody (same look as the KWin and Windows renderers), premultiplied.
// position = (x, y, u, v), texcoord = (r, g, b, alpha); alpha < 0 marks a halo (as in the KWin renderer).
const char *FlakeVs = R"(
uniform mat4 modelViewProjectionMatrix;
attribute vec4 position;
attribute vec4 texcoord;
varying vec2 uv;
varying vec4 tintAlpha;
void main()
{
    uv = position.zw;
    tintAlpha = texcoord;
    gl_Position = modelViewProjectionMatrix * vec4(position.xy, 0.0, 1.0);
}
)";
const char *FlakeFsHead = R"(
varying vec2 uv;
varying vec4 tintAlpha;
)";
const char *FlakeFsMain = R"(
void main()
{
    float halo = tintAlpha.a < 0.0 ? 1.0 : 0.0;
    FRAG_OUT = flakeColor(uv, tintAlpha.rgb, abs(tintAlpha.a), halo);
}
)";

// Legacy-dialect counterparts of Shader::GlslFragmentHead / GlslFragmentMain (the modern ones are used as they are).
const char *DriftFsHeadLegacy = R"(
uniform sampler2D heights;
uniform float texWidth;
uniform float width;
uniform float seed;
uniform float time;
uniform float opacity;
uniform vec3 tint;
uniform float emission;
varying vec2 p;
#define SAMPLE_HEIGHTS(uv) texture2D(heights, uv)
)";
const char *DriftFsMainLegacy = R"(
void main()
{
    gl_FragColor = snowColor(p);
}
)";
const char *DriftVsLegacy = R"(
uniform mat4 modelViewProjectionMatrix;
attribute vec4 position;
attribute vec4 texcoord;
varying vec2 p;
void main()
{
    p = texcoord.st;
    gl_Position = modelViewProjectionMatrix * position;
}
)";
} // namespace

GlRenderer::~GlRenderer() = default; // GL objects need a current context: the owner calls release()

bool GlRenderer::build(Program &p, const QByteArray &vsSrc, const QByteArray &fsSrc, QString *error)
{
    auto compile = [this, error](GLenum type, const QByteArray &src) -> GLuint {
        const GLuint s = glCreateShader(type);
        const char *text = src.constData();
        glShaderSource(s, 1, &text, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[2048] = {};
            glGetShaderInfoLog(s, sizeof log - 1, nullptr, log);
            *error = I18n::tr("Shader %1 did not compile: %2").arg(type == GL_VERTEX_SHADER ? QStringLiteral("vertex") : QStringLiteral("fragment"),
                                                                   QString::fromLocal8Bit(log).trimmed());
            glDeleteShader(s);
            return 0;
        }
        return s;
    };
    const GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
    if (!vs) {
        return false;
    }
    const GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    if (!fs) {
        glDeleteShader(vs);
        return false;
    }
    p.id = glCreateProgram();
    glAttachShader(p.id, vs);
    glAttachShader(p.id, fs);
    glBindAttribLocation(p.id, Position, "position");
    glBindAttribLocation(p.id, Texcoord, "texcoord");
    glBindAttribLocation(p.id, Alpha, "alpha");
    glLinkProgram(p.id);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {};
        glGetProgramInfoLog(p.id, sizeof log - 1, nullptr, log);
        *error = I18n::tr("Shader %1 did not compile: %2").arg(QStringLiteral("link"), QString::fromLocal8Bit(log).trimmed());
        glDeleteProgram(p.id);
        p.id = 0;
        return false;
    }
    p.mvp = glGetUniformLocation(p.id, "modelViewProjectionMatrix");
    return true;
}

bool GlRenderer::init(QString *error)
{
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!ctx) {
        *error = I18n::tr("OpenGL is not available");
        return false;
    }
    initializeOpenGLFunctions();
    const QByteArray renderer = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    m_software = renderer.contains("llvmpipe") || renderer.contains("softpipe") || renderer.contains("swrast");

    const Dialect d = dialect(ctx);
    const QByteArray vsHead = d.header + (d.modern ? VsModern : VsLegacy);
    const QByteArray fsHead = d.header + (d.modern ? FsModern : FsLegacy);
    if (!build(m_flake, vsHead + FlakeVs, fsHead + FlakeFsHead + Shader::FlakeBody + FlakeFsMain, error)) {
        return false;
    }
    const QByteArray driftVs = d.modern ? d.header + Shader::Vertex : d.header + DriftVsLegacy;
    const QByteArray driftFs = d.modern ? d.header + Shader::GlslFragmentHead + Shader::Body + Shader::GlslFragmentMain
                                        : d.header + DriftFsHeadLegacy + Shader::Body + DriftFsMainLegacy;
    if (!build(m_drift, driftVs, driftFs, error)) {
        return false;
    }
    m_driftHeights = glGetUniformLocation(m_drift.id, "heights");
    m_driftTexWidth = glGetUniformLocation(m_drift.id, "texWidth");
    m_driftWidth = glGetUniformLocation(m_drift.id, "width");
    m_driftSeed = glGetUniformLocation(m_drift.id, "seed");
    m_driftTime = glGetUniformLocation(m_drift.id, "time");
    m_driftOpacity = glGetUniformLocation(m_drift.id, "opacity");
    m_driftTint = glGetUniformLocation(m_drift.id, "tint");
    m_driftEmission = glGetUniformLocation(m_drift.id, "emission");

    glGenTextures(1, &m_heights);
    glBindTexture(GL_TEXTURE_2D, m_heights);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    m_row.assign(size_t(HeightTexels) * 4, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, HeightTexels, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, m_row.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    glGenBuffers(1, &m_vbo);
    m_ready = glGetError() == GL_NO_ERROR;
    if (!m_ready) {
        *error = I18n::tr("OpenGL is not available");
    }
    return m_ready;
}

void GlRenderer::release()
{
    if (!QOpenGLContext::currentContext()) {
        return;
    }
    if (m_flake.id) {
        glDeleteProgram(m_flake.id);
    }
    if (m_drift.id) {
        glDeleteProgram(m_drift.id);
    }
    if (m_heights) {
        glDeleteTextures(1, &m_heights);
    }
    if (m_vbo) {
        glDeleteBuffers(1, &m_vbo);
    }
    m_flake = {};
    m_drift = {};
    m_heights = m_vbo = 0;
    m_ready = false;
}

void GlRenderer::begin(int fbWidth, int fbHeight, double originX, double originY, double scale)
{
    m_fbW = fbWidth;
    m_fbH = fbHeight;
    m_originX = originX;
    m_originY = originY;
    m_scale = scale;
    glViewport(0, 0, fbWidth, fbHeight);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // premultiplied alpha
    glEnable(GL_SCISSOR_TEST);
    setScissor(originX, originX + fbWidth / scale);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
}

void GlRenderer::end()
{
    glDisable(GL_SCISSOR_TEST);
    glDisableVertexAttribArray(Position);
    glDisableVertexAttribArray(Texcoord);
    glDisableVertexAttribArray(Alpha);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void GlRenderer::setScissor(double left, double right)
{
    const double l = std::clamp(std::floor((left - m_originX) * m_scale), 0.0, double(m_fbW));
    const double r = std::clamp(std::ceil((right - m_originX) * m_scale), 0.0, double(m_fbW));
    glScissor(GLint(l), 0, GLsizei(std::max(0.0, r - l)), m_fbH);
}

void GlRenderer::setMatrix(GLint location)
{
    // Framebuffer pixels (origin top-left) -> clip space.
    const GLfloat m[16] = {2.0f / float(m_fbW), 0, 0, 0, 0, -2.0f / float(m_fbH), 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};
    glUniformMatrix4fv(location, 1, GL_FALSE, m);
}

void GlRenderer::drawFlakes(const std::vector<Flake> &flakes, const Settings &look, double time)
{
    if (!m_ready) {
        return;
    }
    Look::sprites(flakes, time, look, m_sprites);
    m_scratch.clear();
    const double viewW = m_fbW / m_scale, viewH = m_fbH / m_scale;
    for (const Look::Sprite &sp : m_sprites) {
        const double lx0 = sp.x - sp.half - m_originX, lx1 = sp.x + sp.half - m_originX;
        const double ly0 = sp.y - sp.half - m_originY, ly1 = sp.y + sp.half - m_originY;
        if (lx1 < 0 || ly1 < 0 || lx0 > viewW || ly0 > viewH) {
            continue;
        }
        const float x0 = float(lx0 * m_scale), x1 = float(lx1 * m_scale), y0 = float(ly0 * m_scale), y1 = float(ly1 * m_scale);
        const float r = sp.color.r, g = sp.color.g, b = sp.color.b, a = sp.halo ? -sp.alpha : sp.alpha;
        m_scratch.insert(m_scratch.end(), {x0, y0, 0, 0, r, g, b, a, x1, y0, 1, 0, r, g, b, a, x1, y1, 1, 1, r, g, b, a,
                                           x0, y0, 0, 0, r, g, b, a, x1, y1, 1, 1, r, g, b, a, x0, y1, 0, 1, r, g, b, a});
    }
    if (m_scratch.empty()) {
        return;
    }
    glUseProgram(m_flake.id);
    setMatrix(m_flake.mvp);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m_scratch.size() * sizeof(float)), m_scratch.data(), GL_STREAM_DRAW);
    const GLsizei stride = 8 * sizeof(float);
    glEnableVertexAttribArray(Position);
    glEnableVertexAttribArray(Texcoord);
    glDisableVertexAttribArray(Alpha);
    glVertexAttribPointer(Position, 4, GL_FLOAT, GL_FALSE, stride, nullptr);
    glVertexAttribPointer(Texcoord, 4, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(4 * sizeof(float)));
    setScissor(m_originX, m_originX + m_fbW / m_scale);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(m_scratch.size() / 8));
}

void GlRenderer::drawDrift(const Drift &drift, double x, double y, const std::vector<Segment> *visible, const Settings &look,
                           double time)
{
    const auto &h = drift.columns();
    const int n = static_cast<int>(h.size());
    if (!m_ready || n == 0 || drift.empty() || n > HeightTexels) {
        return;
    }
    const double x1 = x + drift.width();
    const double viewW = m_fbW / m_scale, viewH = m_fbH / m_scale;
    if (x1 < m_originX || x > m_originX + viewW || y < m_originY - 64 || y > m_originY + viewH + 64) {
        return; // not on this screen
    }
    // Column heights as (R*255 + G)/2 px: exact under linear filtering, the same encoding as the other renderers.
    const int texels = std::min(n + 1, HeightTexels); // one zero texel after the end keeps the filtering clean
    double maxH = 0;
    for (int i = 0; i < texels; ++i) {
        unsigned char *px = m_row.data() + size_t(i) * 4;
        if (i >= n) {
            std::memset(px, 0, 4);
            continue;
        }
        const double v = std::clamp(h[i] * 2.0, 0.0, 255.99);
        px[0] = static_cast<unsigned char>(std::floor(v));
        px[1] = static_cast<unsigned char>((v - std::floor(v)) * 255.0);
        px[2] = 0;
        px[3] = 255;
        maxH = std::max(maxH, double(h[i]));
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_heights);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, texels, 1, GL_RGBA, GL_UNSIGNED_BYTE, m_row.data());

    // Quad covering the lumpy crest above and the overhang + contact shadow below the edge (as in the KWin renderer).
    const double above = maxH + 5.0, below = std::min(9.0, 0.32 * maxH) + 2.0 + 0.4 * maxH + 3.0;
    const float ax = float((x - m_originX) * m_scale), bx = float((x1 - m_originX) * m_scale);
    const float top = float((y - above - m_originY) * m_scale), bottom = float((y + below - m_originY) * m_scale);
    const float w = float(x1 - x), up = float(above), down = float(-below);
    const GLfloat verts[] = {ax, top, 0, up, bx, top, w, up, bx, bottom, w, down,
                             ax, top, 0, up, bx, bottom, w, down, ax, bottom, 0, down};
    glUseProgram(m_drift.id);
    setMatrix(m_drift.mvp);
    glUniform1i(m_driftHeights, 0);
    glUniform1f(m_driftTexWidth, float(HeightTexels));
    glUniform1f(m_driftWidth, float(drift.width()));
    glUniform1f(m_driftSeed, float(std::fmod(x * 0.0137 + y * 0.0071, 97.0)));
    glUniform1f(m_driftTime, float(std::fmod(time, 3600.0)));
    glUniform1f(m_driftOpacity, 1.0f);
    const Look::DriftLook dl = Look::driftLook(look, time);
    glUniform3f(m_driftTint, dl.tint.r, dl.tint.g, dl.tint.b);
    glUniform1f(m_driftEmission, dl.emission);
    glBufferData(GL_ARRAY_BUFFER, sizeof verts, verts, GL_STREAM_DRAW);
    const GLsizei stride = 4 * sizeof(float);
    glEnableVertexAttribArray(Position);
    glEnableVertexAttribArray(Texcoord);
    glDisableVertexAttribArray(Alpha);
    glVertexAttribPointer(Position, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
    glVertexAttribPointer(Texcoord, 2, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void *>(2 * sizeof(float)));
    if (!visible) {
        setScissor(x - 8, x1 + 8);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    } else {
        // A window on top hides parts of this edge: in KWin it simply paints over them, an overlay has to cut them out.
        for (const Segment &s : *visible) {
            setScissor(s.left, s.right);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace Snowfall::Linux
