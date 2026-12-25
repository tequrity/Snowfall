#include "swayparse.h"

#include "shelljson.h"

#include <QSet>

namespace Snowfall::Linux
{

namespace
{
Rect rectOf(const QJsonValue &v)
{
    const QJsonObject o = v.toObject();
    return {o.value(QLatin1String("x")).toDouble(), o.value(QLatin1String("y")).toDouble(),
            o.value(QLatin1String("width")).toDouble(), o.value(QLatin1String("height")).toDouble()};
}

bool isLeaf(const QJsonObject &n)
{
    const QString type = n.value(QLatin1String("type")).toString();
    return (type == QLatin1String("con") || type == QLatin1String("floating_con"))
        && n.value(QLatin1String("nodes")).toArray().isEmpty()
        && n.value(QLatin1String("floating_nodes")).toArray().isEmpty()
        && (n.contains(QLatin1String("pid")) || n.contains(QLatin1String("window")) || n.contains(QLatin1String("app_id")));
}

struct Collected {
    std::vector<RawWindow> tiling, floating, fullscreen;
};

RawWindow windowOf(const QJsonObject &n, bool workspaceShown)
{
    RawWindow w;
    w.id = std::uint64_t(n.value(QLatin1String("id")).toDouble());
    w.rect = rectOf(n.value(QLatin1String("rect")));
    // The title bar: deco_rect is relative to the parent, but its height is what the frame grows by upwards
    // (tabbed/stacked parents draw the tabs above all children; those hidden children are not shown anyway).
    const Rect deco = rectOf(n.value(QLatin1String("deco_rect")));
    if (deco.h > 0 && n.value(QLatin1String("border")).toString() == QLatin1String("normal")) {
        w.rect.y -= deco.h;
        w.rect.h += deco.h;
    }
    QString appId = n.value(QLatin1String("app_id")).toString();
    if (appId.isEmpty()) { // Xwayland / i3: WM_CLASS
        appId = n.value(QLatin1String("window_properties")).toObject().value(QLatin1String("class")).toString();
    }
    w.appId = appId;
    w.caption = n.value(QLatin1String("name")).toString();
    w.normal = true; // sway manages only application windows as containers (panels are layer-shell surfaces)
    w.minimized = false;
    w.onCurrentDesktop = workspaceShown && n.value(QLatin1String("visible")).toBool(true);
    w.fullscreen = n.value(QLatin1String("fullscreen_mode")).toInt() != 0;
    w.active = n.value(QLatin1String("focused")).toBool();
    return w;
}

void collect(const QJsonObject &n, bool workspaceShown, bool floating, Collected &out)
{
    if (isLeaf(n)) {
        RawWindow w = windowOf(n, workspaceShown);
        if (isOverlayAppId(w.appId) || w.rect.w <= 0 || w.rect.h <= 0) {
            return;
        }
        (w.fullscreen ? out.fullscreen : floating ? out.floating : out.tiling).push_back(std::move(w));
        return;
    }
    for (const QJsonValue &c : n.value(QLatin1String("nodes")).toArray()) {
        collect(c.toObject(), workspaceShown, floating, out);
    }
    for (const QJsonValue &c : n.value(QLatin1String("floating_nodes")).toArray()) {
        collect(c.toObject(), workspaceShown, true, out);
    }
}

void walk(const QJsonObject &n, const QSet<QString> &visibleWorkspaces, std::vector<RawWindow> &out)
{
    if (n.value(QLatin1String("type")).toString() == QLatin1String("workspace")) {
        const QString name = n.value(QLatin1String("name")).toString();
        Collected c;
        collect(n, visibleWorkspaces.contains(name) && name != QLatin1String("__i3_scratch"), false, c);
        for (auto *group : {&c.tiling, &c.floating, &c.fullscreen}) {
            std::move(group->begin(), group->end(), std::back_inserter(out));
        }
        return;
    }
    for (const QJsonValue &c : n.value(QLatin1String("nodes")).toArray()) {
        walk(c.toObject(), visibleWorkspaces, out);
    }
}
} // namespace

DesktopSnapshot parseSway(const QJsonObject &tree, const QJsonArray &workspaces, const QJsonArray &outputs)
{
    DesktopSnapshot snap;
    QSet<QString> visible;
    QHash<QString, Rect> usable; // output name → rect of its visible workspace (the output minus bars)
    for (const QJsonValue &v : workspaces) {
        const QJsonObject ws = v.toObject();
        if (ws.value(QLatin1String("visible")).toBool()) {
            visible.insert(ws.value(QLatin1String("name")).toString());
            usable.insert(ws.value(QLatin1String("output")).toString(), rectOf(ws.value(QLatin1String("rect"))));
        }
    }
    for (const QJsonValue &v : outputs) {
        const QJsonObject o = v.toObject();
        if (!o.value(QLatin1String("active")).toBool(true)) {
            continue;
        }
        RawScreen s;
        s.geometry = rectOf(o.value(QLatin1String("rect")));
        s.available = usable.value(o.value(QLatin1String("name")).toString(), s.geometry);
        if (s.available.w <= 0 || s.available.h <= 0) {
            s.available = s.geometry;
        }
        if (s.geometry.w > 0 && s.geometry.h > 0) {
            snap.screens.push_back(s);
        }
    }
    walk(tree, visible, snap.bottomToTop);
    snap.valid = !snap.screens.empty();
    return snap;
}

} // namespace Snowfall::Linux
