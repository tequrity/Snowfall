#include "hyprparse.h"

#include "cachedsource.h"
#include "shelljson.h"

#include <QSet>

#include <algorithm>
#include <cmath>

namespace Snowfall::Linux
{

namespace
{
struct Entry {
    RawWindow window;
    int group = 0; // 0 tiled, 1 floating, 2 fullscreen
    int focusHistory = 0;
};

double pair(const QJsonValue &v, int i)
{
    return v.toArray().at(i).toDouble();
}

// Newer Hyprland: "fullscreen": 0 none, 1 maximized, 2 fullscreen (and "fullscreenClient"); older: a bool.
bool isFullscreen(const QJsonObject &c)
{
    const QJsonValue v = c.value(QLatin1String("fullscreen"));
    if (v.isBool()) {
        return v.toBool() && c.value(QLatin1String("fullscreenMode")).toInt(0) != 1;
    }
    return v.toInt() >= 2;
}
} // namespace

DesktopSnapshot parseHyprland(const QJsonArray &clients, const QJsonArray &monitors, const QJsonObject &activeWindow)
{
    DesktopSnapshot snap;
    QSet<int> shownWorkspaces;
    for (const QJsonValue &v : monitors) {
        const QJsonObject m = v.toObject();
        if (m.value(QLatin1String("disabled")).toBool()) {
            continue;
        }
        shownWorkspaces.insert(m.value(QLatin1String("activeWorkspace")).toObject().value(QLatin1String("id")).toInt());
        const int special = m.value(QLatin1String("specialWorkspace")).toObject().value(QLatin1String("id")).toInt();
        if (special != 0) {
            shownWorkspaces.insert(special);
        }
        const double scale = m.value(QLatin1String("scale")).toDouble(1.0) > 0 ? m.value(QLatin1String("scale")).toDouble(1.0) : 1.0;
        double w = m.value(QLatin1String("width")).toDouble() / scale;
        double h = m.value(QLatin1String("height")).toDouble() / scale;
        if (m.value(QLatin1String("transform")).toInt() % 2 == 1) { // 90° / 270° (also flipped)
            std::swap(w, h);
        }
        RawScreen s;
        s.geometry = {m.value(QLatin1String("x")).toDouble(), m.value(QLatin1String("y")).toDouble(), std::round(w), std::round(h)};
        const QJsonArray r = m.value(QLatin1String("reserved")).toArray(); // left, top, right, bottom
        const double l = r.at(0).toDouble(), t = r.at(1).toDouble(), rr = r.at(2).toDouble(), b = r.at(3).toDouble();
        s.available = {s.geometry.x + l, s.geometry.y + t, s.geometry.w - l - rr, s.geometry.h - t - b};
        if (s.available.w <= 0 || s.available.h <= 0) {
            s.available = s.geometry;
        }
        if (s.geometry.w > 0 && s.geometry.h > 0) {
            snap.screens.push_back(s);
        }
    }
    const QString activeAddress = activeWindow.value(QLatin1String("address")).toString();
    std::vector<Entry> entries;
    for (const QJsonValue &v : clients) {
        const QJsonObject c = v.toObject();
        if (!c.value(QLatin1String("mapped")).toBool(true)) {
            continue;
        }
        Entry e;
        RawWindow &w = e.window;
        const QString address = c.value(QLatin1String("address")).toString();
        bool ok = false;
        w.id = address.toULongLong(&ok, 16);
        if (!ok) {
            w.id = hashId(address);
        }
        const QJsonValue at = c.value(QLatin1String("at")), size = c.value(QLatin1String("size"));
        w.rect = {pair(at, 0), pair(at, 1), pair(size, 0), pair(size, 1)};
        w.appId = c.value(QLatin1String("class")).toString();
        w.caption = c.value(QLatin1String("title")).toString();
        w.normal = true;
        w.minimized = false; // Hyprland has no minimizing; hidden = an inactive member of a window group
        const int ws = c.value(QLatin1String("workspace")).toObject().value(QLatin1String("id")).toInt();
        w.onCurrentDesktop = !c.value(QLatin1String("hidden")).toBool()
            && (shownWorkspaces.contains(ws) || c.value(QLatin1String("pinned")).toBool());
        w.fullscreen = isFullscreen(c);
        e.focusHistory = c.value(QLatin1String("focusHistoryID")).toInt(1 << 20);
        w.active = !activeAddress.isEmpty() ? address == activeAddress : e.focusHistory == 0;
        e.group = w.fullscreen ? 2 : c.value(QLatin1String("floating")).toBool() ? 1 : 0;
        if (isOverlayAppId(w.appId) || w.rect.w <= 0 || w.rect.h <= 0) {
            continue;
        }
        entries.push_back(std::move(e));
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        return a.group != b.group ? a.group < b.group : a.focusHistory > b.focusHistory;
    });
    for (Entry &e : entries) {
        snap.bottomToTop.push_back(std::move(e.window));
    }
    snap.valid = !snap.screens.empty();
    return snap;
}

} // namespace Snowfall::Linux
