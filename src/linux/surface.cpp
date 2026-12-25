#include "surface.h"
#include "i18n.h"
#include "policies.h"

#include <QExposeEvent>
#include <QGuiApplication>
#include <QScreen>

#include <cmath>

namespace Snowfall::Linux
{

namespace
{
bool isX11Platform()
{
    return QGuiApplication::platformName() == QLatin1String("xcb");
}

// X11 keeps a screen's top-left in device pixels and divides only its size by the scale (Qt's mapping anchors at the
// screen origin), so the device-pixel rectangle is the origin plus the scaled size.
Rect toCompositor(const QScreen *screen, const QRect &logical)
{
    if (!isX11Platform()) {
        return Rect{double(logical.x()), double(logical.y()), double(logical.width()), double(logical.height())};
    }
    const double dpr = screen->devicePixelRatio();
    const QPoint origin = screen->geometry().topLeft();
    return Rect{origin.x() + std::round((logical.x() - origin.x()) * dpr), origin.y() + std::round((logical.y() - origin.y()) * dpr),
                std::round(logical.width() * dpr), std::round(logical.height() * dpr)};
}
} // namespace

Rect compositorGeometry(const QScreen *screen)
{
    return toCompositor(screen, screen->geometry());
}

Rect compositorAvailable(const QScreen *screen)
{
    return toCompositor(screen, screen->availableGeometry());
}

QSurfaceFormat overlayFormat()
{
    QSurfaceFormat f;
    f.setAlphaBufferSize(8);
    f.setRedBufferSize(8);
    f.setGreenBufferSize(8);
    f.setBlueBufferSize(8);
    f.setDepthBufferSize(0);
    f.setStencilBufferSize(0);
    f.setSwapInterval(0);
    return f;
}

std::unique_ptr<SurfacePolicy> createSurfacePolicy(QString *error)
{
    const QString forced = qEnvironmentVariable("SNOWFALL_SURFACE");
    const QString platform = QGuiApplication::platformName();
    const bool wantLayerShell = forced == QLatin1String("layershell") || (forced.isEmpty() && platform == QLatin1String("wayland"));
    const bool wantX11 = forced == QLatin1String("x11") || (forced.isEmpty() && platform == QLatin1String("xcb"));
    if (wantLayerShell) {
        if (platform != QLatin1String("wayland")) {
            *error = I18n::tr("The snow window type “%1” needs a Wayland session.").arg(QStringLiteral("layershell"));
            return nullptr;
        }
        if (auto p = makeLayerShellPolicy()) {
            return p;
        }
        *error = I18n::tr("This build of Snowfall cannot draw on Wayland without KWin (LayerShellQt is missing).");
        return nullptr;
    }
    if (wantX11) {
        if (platform != QLatin1String("xcb")) {
            *error = I18n::tr("The snow window type “%1” needs X11 or XWayland.").arg(QStringLiteral("x11"));
            return nullptr;
        }
        return makeX11Policy();
    }
    if (!forced.isEmpty()) {
        *error = I18n::tr("Unknown SNOWFALL_SURFACE value: %1 (use layershell or x11).").arg(forced);
    } else {
        *error = I18n::tr("Snow cannot be drawn on this display (%1).").arg(platform);
    }
    return nullptr;
}

QString overlayDisplayProblem()
{
    const QString wayland = qEnvironmentVariable("WAYLAND_DISPLAY");
    const QString x = qEnvironmentVariable("DISPLAY");
    if (!wayland.isEmpty() && waylandReachable()) {
        return {};
    }
    if (!x.isEmpty() && x11Reachable()) {
        return {};
    }
    if (wayland.isEmpty() && x.isEmpty()) {
        return I18n::tr("No graphical session: neither WAYLAND_DISPLAY nor DISPLAY is set.");
    }
    QStringList tried;
    if (!wayland.isEmpty()) {
        tried << QStringLiteral("WAYLAND_DISPLAY=") + wayland;
    }
    if (!x.isEmpty()) {
        tried << QStringLiteral("DISPLAY=") + x;
    }
    return I18n::tr("Cannot connect to the display (%1): the compositor is not running or still starting.").arg(tried.join(QLatin1String(", ")));
}

QString chooseOverlayPlatform(QStringList *log)
{
    auto note = [log](const QString &line) {
        if (log) {
            log->append(line);
        }
    };
    const QString forced = qEnvironmentVariable("SNOWFALL_SURFACE");
    const bool haveWayland = !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
    const bool haveX = !qEnvironmentVariableIsEmpty("DISPLAY");
    if (forced == QLatin1String("x11")) {
        note(QStringLiteral("surface: x11 (SNOWFALL_SURFACE)"));
        return QStringLiteral("xcb");
    }
    if (forced == QLatin1String("layershell")) {
        note(QStringLiteral("surface: layershell (SNOWFALL_SURFACE)"));
        return QStringLiteral("wayland");
    }
    if (haveWayland) {
        bool known = false;
        const bool layerShell = layerShellBuilt() && waylandHasLayerShell(&known);
        if (layerShell || (layerShellBuilt() && !known && !haveX)) {
            note(QStringLiteral("surface: layershell (the compositor offers zwlr_layer_shell_v1)"));
            return QStringLiteral("wayland");
        }
        note(layerShellBuilt() ? QStringLiteral("surface: the compositor has no zwlr_layer_shell_v1")
                               : QStringLiteral("surface: built without LayerShellQt"));
        if (haveX) {
            note(QStringLiteral("surface: x11 through XWayland"));
            return QStringLiteral("xcb");
        }
        return QString();
    }
    if (haveX) {
        note(QStringLiteral("surface: x11"));
        return QStringLiteral("xcb");
    }
    return QString();
}

// ---- OverlayWindow ------------------------------------------------------------------------------------------

OverlayWindow::OverlayWindow(QScreen *screen, SurfacePolicy &policy, Painter painter)
    : m_screen(screen)
    , m_policy(policy)
    , m_painter(std::move(painter))
{
    setSurfaceType(QSurface::OpenGLSurface);
    setFormat(overlayFormat());
    setTitle(QStringLiteral("Snowfall overlay"));
    setScreen(screen);
    setGeometry(screen->geometry());
}

OverlayWindow::~OverlayWindow()
{
    if (m_context && m_context->makeCurrent(this)) {
        m_renderer.release();
        m_context->doneCurrent();
    }
}

Rect OverlayWindow::simRect() const
{
    return compositorGeometry(m_screen);
}

double OverlayWindow::fbScale() const
{
    return devicePixelRatio() / m_policy.simPerLogical(m_screen);
}

void OverlayWindow::showAndUpdate()
{
    if (!m_prepared) {
        m_policy.prepare(this, m_screen);
        create();
        m_policy.created(this);
        m_prepared = true;
    }
    if (!isVisible()) {
        setGeometry(m_screen->geometry());
        show();
    }
    requestUpdate();
}

void OverlayWindow::keepOnTop()
{
    if (isVisible()) {
        m_policy.keepOnTop(this);
    }
}

bool OverlayWindow::event(QEvent *e)
{
    if (e->type() == QEvent::UpdateRequest) {
        paint();
        return true;
    }
    return QWindow::event(e);
}

void OverlayWindow::exposeEvent(QExposeEvent *)
{
    if (isExposed()) {
        paint();
    }
}

void OverlayWindow::paint()
{
    if (!isExposed()) {
        return;
    }
    if (!m_context) {
        m_context = std::make_unique<QOpenGLContext>();
        m_context->setFormat(format());
        if (!m_context->create()) {
            m_error = I18n::tr("OpenGL is not available");
            return;
        }
    }
    if (!m_context->makeCurrent(this)) {
        m_error = I18n::tr("OpenGL is not available");
        return;
    }
    if (!m_rendererReady) {
        m_rendererReady = m_renderer.init(&m_error);
        if (!m_rendererReady) {
            m_context->doneCurrent();
            return;
        }
    }
    m_painter(*this, m_renderer);
    m_context->swapBuffers(this);
}

} // namespace Snowfall::Linux
