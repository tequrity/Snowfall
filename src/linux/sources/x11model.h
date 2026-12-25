// EWMH rules on top of an abstract X server (X11Server): which windows, in which order, with which frame, and the
// work area of every monitor. The real server is XcbServer (x11source.cpp); tests use a fake with set properties.
#pragma once

#include "windowsource.h"

#include <QByteArray>
#include <QList>

#include <optional>

namespace Snowfall::Linux
{

class X11Server
{
public:
    using Window = std::uint32_t;
    virtual ~X11Server() = default;
    virtual Window root() const = 0;
    /// 32-bit values of a CARDINAL / WINDOW property; empty if the property is not set.
    virtual std::vector<std::uint32_t> cardinals(Window w, const char *property) = 0;
    /// An ATOM list property as atom names.
    virtual std::vector<QByteArray> atomNames(Window w, const char *property) = 0;
    /// A STRING / UTF8_STRING property (raw bytes, NULs kept).
    virtual QByteArray text(Window w, const char *property) = 0;
    virtual bool hasProperty(Window w, const char *property) = 0;
    /// The client window in root coordinates (without the WM's frame); nullopt if it is gone.
    virtual std::optional<Rect> clientRect(Window w) = 0;
    /// RandR monitors; empty if unknown (then the root window is one monitor).
    virtual std::vector<Rect> monitors() = 0;
    virtual Rect rootRect() = 0;
};

/// The windows the snapshot is built from: _NET_CLIENT_LIST_STACKING (bottom→top), else _NET_CLIENT_LIST.
std::vector<X11Server::Window> x11ClientList(X11Server &x);

/// The whole picture. Not valid if the window manager does not speak EWMH (no client list, no _NET_SUPPORTING_WM_CHECK).
DesktopSnapshot buildX11Snapshot(X11Server &x);

} // namespace Snowfall::Linux
