#include "x11model.h"

#include "shelljson.h"

#include <algorithm>

namespace Snowfall::Linux
{

namespace
{
constexpr std::uint32_t AllDesktops = 0xFFFFFFFF;

bool intersects(const Rect &a, const Rect &b)
{
    return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

bool contains(const std::vector<QByteArray> &list, const char *name)
{
    return std::find(list.begin(), list.end(), QByteArray(name)) != list.end();
}

enum class Kind { Normal, Other, Skip };

// The first type the program names that we know decides (EWMH: the list is in order of preference).
Kind kindOf(const std::vector<QByteArray> &types)
{
    for (const QByteArray &t : types) {
        if (t == "_NET_WM_WINDOW_TYPE_NORMAL" || t == "_NET_WM_WINDOW_TYPE_DIALOG") {
            return Kind::Normal;
        }
        if (t == "_NET_WM_WINDOW_TYPE_DESKTOP" || t == "_NET_WM_WINDOW_TYPE_DOCK") {
            return Kind::Skip; // the wallpaper; panels shape the work area instead
        }
        if (t.startsWith("_NET_WM_WINDOW_TYPE_")) {
            return Kind::Other; // toolbar, menu, utility, splash, notification, …
        }
    }
    return Kind::Normal; // no type: normal (transient ones are dialogs, also normal)
}

bool isOverlay(X11Server &x, X11Server::Window w)
{
    if (x.hasProperty(w, "_SNOWFALL_OVERLAY")) {
        return true;
    }
    for (const QByteArray &part : x.text(w, "WM_CLASS").split('\0')) { // "instance\0class\0"
        if (isOverlayAppId(QString::fromUtf8(part))) {
            return true;
        }
    }
    return false;
}

QString classOf(X11Server &x, X11Server::Window w)
{
    const QList<QByteArray> parts = x.text(w, "WM_CLASS").split('\0');
    return QString::fromUtf8(parts.size() > 1 && !parts.at(1).isEmpty() ? parts.at(1) : parts.value(0));
}

QString captionOf(X11Server &x, X11Server::Window w)
{
    QByteArray t = x.text(w, "_NET_WM_NAME");
    if (t.isEmpty()) {
        return QString::fromLatin1(x.text(w, "WM_NAME"));
    }
    return QString::fromUtf8(t);
}

// The frame: the client plus the WM's decoration, minus the shadows a client-side decorated (GTK) window draws.
Rect frameOf(X11Server &x, X11Server::Window w, Rect r)
{
    const auto extents = x.cardinals(w, "_NET_FRAME_EXTENTS"); // left, right, top, bottom
    if (extents.size() >= 4) {
        r = {r.x - extents[0], r.y - extents[2], r.w + extents[0] + extents[1], r.h + extents[2] + extents[3]};
    }
    const auto gtk = x.cardinals(w, "_GTK_FRAME_EXTENTS");
    if (gtk.size() >= 4) {
        r = {r.x + gtk[0], r.y + gtk[2], r.w - gtk[0] - gtk[1], r.h - gtk[2] - gtk[3]};
    }
    return r;
}

struct Strut {
    Rect area;
    enum Side { Left, Right, Top, Bottom } side;
};

// _NET_WM_STRUT_PARTIAL: left, right, top, bottom, left_start_y, left_end_y, right_start_y, right_end_y,
// top_start_x, top_end_x, bottom_start_x, bottom_end_x — all relative to the root window's edges.
std::vector<Strut> strutsOf(X11Server &x, X11Server::Window w, const Rect &root)
{
    auto v = x.cardinals(w, "_NET_WM_STRUT_PARTIAL");
    if (v.size() < 12) {
        const auto plain = x.cardinals(w, "_NET_WM_STRUT");
        if (plain.size() < 4) {
            return {};
        }
        const auto H = std::uint32_t(root.h) - 1, W = std::uint32_t(root.w) - 1;
        v = {plain[0], plain[1], plain[2], plain[3], 0, H, 0, H, 0, W, 0, W};
    }
    std::vector<Strut> out;
    auto span = [](std::uint32_t a, std::uint32_t b) { return double(b) - double(a) + 1; };
    if (v[0] > 0) {
        out.push_back({{root.x, root.y + v[4], double(v[0]), span(v[4], v[5])}, Strut::Left});
    }
    if (v[1] > 0) {
        out.push_back({{root.right() - v[1], root.y + v[6], double(v[1]), span(v[6], v[7])}, Strut::Right});
    }
    if (v[2] > 0) {
        out.push_back({{root.x + v[8], root.y, span(v[8], v[9]), double(v[2])}, Strut::Top});
    }
    if (v[3] > 0) {
        out.push_back({{root.x + v[10], root.bottom() - v[3], span(v[10], v[11]), double(v[3])}, Strut::Bottom});
    }
    return out;
}

Rect shrink(Rect a, const Strut &s)
{
    switch (s.side) {
    case Strut::Left: {
        const double l = std::max(a.x, s.area.right());
        a.w -= l - a.x;
        a.x = l;
        break;
    }
    case Strut::Right:
        a.w = std::min(a.right(), s.area.x) - a.x;
        break;
    case Strut::Top: {
        const double t = std::max(a.y, s.area.bottom());
        a.h -= t - a.y;
        a.y = t;
        break;
    }
    case Strut::Bottom:
        a.h = std::min(a.bottom(), s.area.y) - a.y;
        break;
    }
    return a;
}

Rect intersection(const Rect &a, const Rect &b)
{
    const double l = std::max(a.x, b.x), t = std::max(a.y, b.y);
    const double r = std::min(a.right(), b.right()), btm = std::min(a.bottom(), b.bottom());
    return {l, t, std::max(0.0, r - l), std::max(0.0, btm - t)};
}
} // namespace

std::vector<X11Server::Window> x11ClientList(X11Server &x)
{
    auto list = x.cardinals(x.root(), "_NET_CLIENT_LIST_STACKING");
    if (list.empty()) {
        list = x.cardinals(x.root(), "_NET_CLIENT_LIST");
    }
    return list;
}

DesktopSnapshot buildX11Snapshot(X11Server &x)
{
    DesktopSnapshot snap;
    const auto root = x.root();
    const Rect rootRect = x.rootRect();
    const auto current = x.cardinals(root, "_NET_CURRENT_DESKTOP");
    const std::uint32_t desktop = current.empty() ? 0 : current[0];
    const auto activeList = x.cardinals(root, "_NET_ACTIVE_WINDOW");
    const X11Server::Window active = activeList.empty() ? 0 : activeList[0];

    std::vector<Strut> struts;
    for (const auto w : x11ClientList(x)) {
        const auto rect = x.clientRect(w);
        if (!rect || isOverlay(x, w)) {
            continue;
        }
        const auto desktops = x.cardinals(w, "_NET_WM_DESKTOP");
        const auto state = x.atomNames(w, "_NET_WM_STATE");
        const bool onCurrent = desktops.empty() || desktops[0] == AllDesktops || desktops[0] == desktop
            || contains(state, "_NET_WM_STATE_STICKY");
        const auto shownStruts = strutsOf(x, w, rootRect);
        if (onCurrent && !contains(state, "_NET_WM_STATE_HIDDEN")) {
            struts.insert(struts.end(), shownStruts.begin(), shownStruts.end());
        }
        const Kind kind = kindOf(x.atomNames(w, "_NET_WM_WINDOW_TYPE"));
        if (kind == Kind::Skip) {
            continue;
        }
        RawWindow rw;
        rw.id = w;
        rw.rect = frameOf(x, w, *rect);
        rw.appId = classOf(x, w);
        rw.caption = captionOf(x, w);
        rw.normal = kind == Kind::Normal;
        rw.minimized = contains(state, "_NET_WM_STATE_HIDDEN");
        rw.onCurrentDesktop = onCurrent;
        rw.fullscreen = contains(state, "_NET_WM_STATE_FULLSCREEN");
        rw.active = w == active;
        if (rw.rect.w > 0 && rw.rect.h > 0) {
            snap.bottomToTop.push_back(std::move(rw));
        }
    }

    std::vector<Rect> monitors = x.monitors();
    if (monitors.empty()) {
        monitors.push_back(rootRect);
    }
    const auto workareas = x.cardinals(root, "_NET_WORKAREA"); // x, y, w, h per desktop
    for (const Rect &m : monitors) {
        RawScreen s{m, m};
        if (!struts.empty()) {
            for (const Strut &strut : struts) {
                if (intersects(strut.area, m)) {
                    s.available = shrink(s.available, strut);
                }
            }
        } else if (workareas.size() >= 4 * (desktop + 1)) {
            // No dock announces a strut: the WM's union work area, clipped to this monitor.
            const auto *wa = workareas.data() + 4 * desktop;
            s.available = intersection(m, {double(wa[0]), double(wa[1]), double(wa[2]), double(wa[3])});
        }
        if (s.available.w <= 0 || s.available.h <= 0) {
            s.available = m;
        }
        snap.screens.push_back(s);
    }
    snap.valid = !snap.screens.empty()
        && (x.hasProperty(root, "_NET_CLIENT_LIST_STACKING") || x.hasProperty(root, "_NET_CLIENT_LIST")
            || x.hasProperty(root, "_NET_SUPPORTING_WM_CHECK"));
    return snap;
}

} // namespace Snowfall::Linux
