// X11 overlay: an ARGB override-redirect window per screen. Override-redirect keeps it out of the window manager's
// hands (no frame, no taskbar entry, no alt-tab, never focused); Qt::WindowTransparentForInput gives it an empty
// input shape (XFixes), so every click reaches the window below. The window source for X11 skips it by
// WM_CLASS "snowfall-overlay" / the _SNOWFALL_OVERLAY property.
#include "i18n.h"
#include "policies.h"

#include <QGuiApplication>
#include <QScreen>

#ifdef SNOWFALL_HAVE_XCB
#include <xcb/xcb.h>

#include <cstdlib>
#include <cstring>
#endif

namespace Snowfall::Linux
{

namespace
{
#ifdef SNOWFALL_HAVE_XCB
xcb_connection_t *connection()
{
    auto *x11 = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    return x11 ? x11->connection() : nullptr;
}

xcb_atom_t atom(xcb_connection_t *c, const char *name)
{
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, uint16_t(std::strlen(name)), name), nullptr);
    const xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
    std::free(r);
    return a;
}

int defaultScreenNumber()
{
    // DISPLAY=":0.1" -> 1. The compositor selection is per X screen.
    const QByteArray display = qgetenv("DISPLAY");
    const int dot = display.lastIndexOf('.');
    const int colon = display.lastIndexOf(':');
    return dot > colon ? display.mid(dot + 1).toInt() : 0;
}
#endif

class X11Policy : public SurfacePolicy
{
public:
    QString name() const override
    {
        return QStringLiteral("x11");
    }

    bool canShow(QString *why) const override
    {
#ifdef SNOWFALL_HAVE_XCB
        // Without a compositing manager an ARGB window is drawn opaque: the whole screen would turn black.
        xcb_connection_t *c = connection();
        if (!c) {
            return true;
        }
        const QByteArray selection = "_NET_WM_CM_S" + QByteArray::number(defaultScreenNumber());
        const xcb_atom_t cm = atom(c, selection.constData());
        xcb_get_selection_owner_reply_t *r = xcb_get_selection_owner_reply(c, xcb_get_selection_owner(c, cm), nullptr);
        const bool composited = r && r->owner != XCB_NONE;
        std::free(r);
        if (!composited && why) {
            *why = I18n::tr("The desktop has no compositor, so a transparent snow window is impossible. Turn on compositing in the window manager's settings (or start one, e.g. picom).");
        }
        return composited;
#else
        Q_UNUSED(why)
        return true;
#endif
    }

    void prepare(QWindow *w, QScreen *screen) override
    {
        w->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::X11BypassWindowManagerHint
                    | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint);
        w->setScreen(screen);
        w->setGeometry(screen->geometry());
    }

    void created(QWindow *w) override
    {
#ifdef SNOWFALL_HAVE_XCB
        xcb_connection_t *c = connection();
        if (!c) {
            return;
        }
        const xcb_window_t id = xcb_window_t(w->winId());
        // WM_CLASS = instance\0class\0
        static const char wmClass[] = "snowfall-overlay\0snowfall-overlay";
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, sizeof wmClass, wmClass);
        const uint32_t one = 1;
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, id, atom(c, "_SNOWFALL_OVERLAY"), XCB_ATOM_CARDINAL, 32, 1, &one);
        // For window managers and pagers that look at override-redirect windows anyway.
        const xcb_atom_t states[] = {atom(c, "_NET_WM_STATE_SKIP_TASKBAR"), atom(c, "_NET_WM_STATE_SKIP_PAGER"), atom(c, "_NET_WM_STATE_ABOVE")};
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, id, atom(c, "_NET_WM_STATE"), XCB_ATOM_ATOM, 32, 3, states);
        const xcb_atom_t type = atom(c, "_NET_WM_WINDOW_TYPE_NOTIFICATION");
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, id, atom(c, "_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM, 32, 1, &type);
        // Ask compositors never to unredirect windows because of us (2 = never bypass).
        const uint32_t never = 2;
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, id, atom(c, "_NET_WM_BYPASS_COMPOSITOR"), XCB_ATOM_CARDINAL, 32, 1, &never);
        xcb_flush(c);
#else
        Q_UNUSED(w)
#endif
    }

    void keepOnTop(QWindow *w) override
    {
        w->raise(); // other override-redirect windows (menus, OSDs) and raised windows come up above us
    }

    double simPerLogical(const QScreen *screen) const override
    {
        return screen->devicePixelRatio(); // X11 reports windows in device pixels
    }
};
} // namespace

std::unique_ptr<SurfacePolicy> makeX11Policy()
{
    return std::make_unique<X11Policy>();
}

bool x11Reachable()
{
#ifdef SNOWFALL_HAVE_XCB
    xcb_connection_t *c = xcb_connect(nullptr, nullptr);
    const bool ok = !xcb_connection_has_error(c);
    xcb_disconnect(c);
    return ok;
#else
    return true; // without xcb Qt has to find out
#endif
}

} // namespace Snowfall::Linux
