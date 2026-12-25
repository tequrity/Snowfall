// The overlay surfaces: one transparent, click-through window per screen above everything, drawn with OpenGL.
// How such a window is made depends on the display server, so that part is a SurfacePolicy:
//   layershell — native Wayland, wlr-layer-shell "overlay" layer (KWin, Sway, Hyprland, labwc, river, Wayfire, COSMIC)
//   x11        — an ARGB override-redirect window (X11 sessions, and XWayland on GNOME where Mutter has no layer shell)
#pragma once

#include "glrenderer.h"
#include "simulation.h"

#include <QOpenGLContext>
#include <QString>
#include <QStringList>
#include <QWindow>

#include <functional>
#include <memory>

class QScreen;

namespace Snowfall::Linux
{

class SurfacePolicy
{
public:
    virtual ~SurfacePolicy() = default;
    /// "layershell" or "x11" (shown by `snowfall status --json`).
    virtual QString name() const = 0;
    /// Whether the surfaces can be shown right now (X11: transparent windows need a running compositor).
    virtual bool canShow(QString *why) const = 0;
    /// Called before the native window exists: flags, layer, screen.
    virtual void prepare(QWindow *window, QScreen *screen) = 0;
    /// Called once the native window exists, before it is shown (X11 properties).
    virtual void created(QWindow *)
    {
    }
    /// Called every 500 ms while shown: get back above windows that raised themselves.
    virtual void keepOnTop(QWindow *)
    {
    }
    /// Simulation pixels per Qt logical pixel. The simulation uses the compositor's global coordinates — the
    /// space the window sources report in: logical pixels on Wayland, X11 pixels on X11.
    virtual double simPerLogical(const QScreen *screen) const = 0;
};

/// The policy for this process (Qt platform + SNOWFALL_SURFACE=layershell|x11), or null and why not.
std::unique_ptr<SurfacePolicy> createSurfacePolicy(QString *error);

/// A screen's rectangle in the compositor's global coordinates (see SurfacePolicy::simPerLogical).
Rect compositorGeometry(const QScreen *screen);
/// The screen minus reserved panels, same coordinates (Wayland does not tell clients: then the whole screen).
Rect compositorAvailable(const QScreen *screen);

/// Must run before QGuiApplication exists: empty if a Wayland or X11 display can be reached, else why not (Qt would
/// abort without one).
QString overlayDisplayProblem();

/// Must run before QGuiApplication exists: the Qt platform plugin for the overlay process. Returns the
/// "-platform" value to pass to Qt (empty = leave Qt's own choice) and logs why.
QString chooseOverlayPlatform(QStringList *log);

class OverlayWindow : public QWindow
{
public:
    /// Paints one frame: the renderer is initialised and its context current.
    using Painter = std::function<void(OverlayWindow &, GlRenderer &)>;
    OverlayWindow(QScreen *screen, SurfacePolicy &policy, Painter painter);
    ~OverlayWindow() override;

    QScreen *targetScreen() const
    {
        return m_screen;
    }
    /// The area of the simulation this surface shows.
    Rect simRect() const;
    /// Device pixels per simulation pixel.
    double fbScale() const;
    /// Show (if hidden) and schedule a frame.
    void showAndUpdate();
    void keepOnTop();
    /// Last OpenGL problem, empty if drawing works.
    QString error() const
    {
        return m_error;
    }
    bool isSoftware() const
    {
        return m_renderer.isSoftware();
    }

protected:
    bool event(QEvent *e) override;
    void exposeEvent(QExposeEvent *e) override;

private:
    void paint();
    QScreen *m_screen;
    SurfacePolicy &m_policy;
    Painter m_painter;
    std::unique_ptr<QOpenGLContext> m_context;
    GlRenderer m_renderer;
    bool m_rendererReady = false;
    bool m_prepared = false;
    QString m_error;
};

/// The surface format every overlay uses (8-bit alpha, no depth, no vsync blocking: frames are paced by the engine
/// and Qt's frame callbacks).
QSurfaceFormat overlayFormat();

} // namespace Snowfall::Linux
