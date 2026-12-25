#include "shelljson.h"

#include "cachedsource.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace Snowfall::Linux
{

namespace
{
Rect rectOf(const QJsonObject &o)
{
    return {o.value(QLatin1String("x")).toDouble(), o.value(QLatin1String("y")).toDouble(),
            o.value(QLatin1String("w")).toDouble(), o.value(QLatin1String("h")).toDouble()};
}

QJsonObject rectJson(const Rect &r)
{
    return {{QStringLiteral("x"), r.x}, {QStringLiteral("y"), r.y}, {QStringLiteral("w"), r.w}, {QStringLiteral("h"), r.h}};
}

std::uint64_t idOf(const QJsonValue &v)
{
    if (v.isDouble()) {
        return std::uint64_t(v.toDouble());
    }
    const QString s = v.toString();
    bool ok = false;
    const std::uint64_t n = s.toULongLong(&ok, 0); // "123" or "0x1a2b" stay what they are
    return ok ? n : hashId(s);
}
} // namespace

bool isOverlayAppId(const QString &appId)
{
    return appId.compare(QLatin1String("snowfall-overlay"), Qt::CaseInsensitive) == 0;
}

DesktopSnapshot parseShellJson(const QByteArray &json, QString *error)
{
    DesktopSnapshot snap;
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("bad window list JSON: %1").arg(pe.errorString());
        }
        return snap;
    }
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QLatin1String("windows")).toArray()) {
        const QJsonObject o = v.toObject();
        RawWindow w;
        w.id = idOf(o.value(QLatin1String("id")));
        w.rect = rectOf(o);
        w.appId = o.value(QLatin1String("appId")).toString();
        w.caption = o.value(QLatin1String("caption")).toString();
        w.normal = o.value(QLatin1String("normal")).toBool(true);
        w.minimized = o.value(QLatin1String("minimized")).toBool(false);
        w.onCurrentDesktop = o.value(QLatin1String("onCurrentDesktop")).toBool(true);
        w.fullscreen = o.value(QLatin1String("fullscreen")).toBool(false);
        w.active = o.value(QLatin1String("active")).toBool(false);
        if (isOverlayAppId(w.appId) || w.rect.w <= 0 || w.rect.h <= 0) {
            continue;
        }
        snap.bottomToTop.push_back(std::move(w));
    }
    for (const QJsonValue &v : root.value(QLatin1String("screens")).toArray()) {
        const QJsonObject o = v.toObject();
        RawScreen s;
        s.geometry = rectOf(o);
        const QJsonValue a = o.value(QLatin1String("available"));
        s.available = a.isObject() ? rectOf(a.toObject()) : s.geometry;
        if (s.geometry.w > 0 && s.geometry.h > 0) {
            snap.screens.push_back(s);
        }
    }
    snap.valid = !snap.screens.empty();
    if (!snap.valid && error) {
        *error = QStringLiteral("window list without screens");
    }
    return snap;
}

QByteArray snapshotToJson(const DesktopSnapshot &snapshot)
{
    QJsonArray windows;
    for (const RawWindow &w : snapshot.bottomToTop) {
        QJsonObject o = rectJson(w.rect);
        o.insert(QStringLiteral("id"), QString::number(w.id));
        o.insert(QStringLiteral("appId"), w.appId);
        o.insert(QStringLiteral("caption"), w.caption);
        o.insert(QStringLiteral("normal"), w.normal);
        o.insert(QStringLiteral("minimized"), w.minimized);
        o.insert(QStringLiteral("onCurrentDesktop"), w.onCurrentDesktop);
        o.insert(QStringLiteral("fullscreen"), w.fullscreen);
        o.insert(QStringLiteral("active"), w.active);
        windows.append(o);
    }
    QJsonArray screens;
    for (const RawScreen &s : snapshot.screens) {
        QJsonObject o = rectJson(s.geometry);
        o.insert(QStringLiteral("available"), rectJson(s.available));
        screens.append(o);
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("valid"), snapshot.valid},
                                     {QStringLiteral("windows"), windows},
                                     {QStringLiteral("screens"), screens}})
        .toJson(QJsonDocument::Compact);
}

} // namespace Snowfall::Linux
