#include "detect.h"

#include "gnomesource.h"
#include "hyprsource.h"
#include "kwinsource.h"
#include "nonesource.h"
#include "swaysource.h"
#include "x11source.h"

namespace Snowfall::Linux
{

QStringList windowSourceOrder(const QProcessEnvironment &env)
{
    static const QStringList known{QStringLiteral("hyprland"), QStringLiteral("sway"), QStringLiteral("kwin"),
                                   QStringLiteral("gnome"), QStringLiteral("x11"), QStringLiteral("none")};
    QStringList order;
    const QString forced = env.value(QStringLiteral("SNOWFALL_WINDOW_SOURCE")).trimmed().toLower();
    if (known.contains(forced)) {
        order << forced;
        if (forced != QLatin1String("none")) {
            order << QStringLiteral("none");
        }
        return order;
    }
    const QStringList desktops = env.value(QStringLiteral("XDG_CURRENT_DESKTOP")).toUpper().split(QLatin1Char(':'), Qt::SkipEmptyParts);
    if (!env.value(QStringLiteral("HYPRLAND_INSTANCE_SIGNATURE")).isEmpty()) {
        order << QStringLiteral("hyprland");
    }
    if (!env.value(QStringLiteral("SWAYSOCK")).isEmpty() || !env.value(QStringLiteral("I3SOCK")).isEmpty()) {
        order << QStringLiteral("sway");
    }
    if (desktops.contains(QLatin1String("KDE"))) {
        order << QStringLiteral("kwin");
    }
    if (desktops.contains(QLatin1String("GNOME"))) { // also "ubuntu:GNOME", "GNOME-Classic:GNOME"
        order << QStringLiteral("gnome");
    }
    const QString session = env.value(QStringLiteral("XDG_SESSION_TYPE")).toLower();
    const bool x11Session = session == QLatin1String("x11")
        || (session != QLatin1String("wayland") && env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty());
    if (!env.value(QStringLiteral("DISPLAY")).isEmpty() && x11Session) {
        order << QStringLiteral("x11");
    }
    order << QStringLiteral("none");
    return order;
}

std::unique_ptr<WindowSource> makeWindowSource(const QString &name)
{
    if (name == QLatin1String("hyprland")) {
        return std::make_unique<HyprlandSource>();
    }
    if (name == QLatin1String("sway")) {
        return std::make_unique<SwaySource>();
    }
    if (name == QLatin1String("kwin")) {
        return std::make_unique<KWinSource>();
    }
    if (name == QLatin1String("gnome")) {
        return std::make_unique<GnomeSource>();
    }
    if (name == QLatin1String("x11")) {
        return std::make_unique<X11Source>();
    }
    if (name == QLatin1String("none")) {
        return std::make_unique<NoneSource>();
    }
    return nullptr;
}

std::unique_ptr<WindowSource> detectWindowSource(const QProcessEnvironment &env,
                                                 const std::function<std::unique_ptr<WindowSource>(const QString &)> &make,
                                                 QStringList *log)
{
    for (const QString &name : windowSourceOrder(env)) {
        std::unique_ptr<WindowSource> source = make(name);
        if (!source) {
            continue;
        }
        QString error;
        if (source->start(&error)) {
            if (log) {
                *log << QStringLiteral("window source %1: started").arg(name);
            }
            return source;
        }
        if (log) {
            *log << QStringLiteral("window source %1: %2").arg(name, error.isEmpty() ? QStringLiteral("failed") : error);
        }
    }
    auto none = std::make_unique<NoneSource>(); // even if a custom factory has no "none"
    QString ignored;
    none->start(&ignored);
    if (log) {
        *log << QStringLiteral("window source none: started");
    }
    return none;
}

std::unique_ptr<WindowSource> detectWindowSource(QStringList *log)
{
    return detectWindowSource(QProcessEnvironment::systemEnvironment(), makeWindowSource, log);
}

} // namespace Snowfall::Linux
