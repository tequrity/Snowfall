#include "nonesource.h"

#include <QGuiApplication>
#include <QScreen>

namespace Snowfall::Linux
{

NoneSource::NoneSource(QObject *parent)
    : CachedSource(parent)
{
}

bool NoneSource::start(QString *)
{
    if (auto *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        auto watch = [this](QScreen *s) {
            connect(s, &QScreen::geometryChanged, this, &NoneSource::scheduleRefresh);
            connect(s, &QScreen::availableGeometryChanged, this, &NoneSource::scheduleRefresh);
        };
        for (QScreen *s : QGuiApplication::screens()) {
            watch(s);
        }
        connect(app, &QGuiApplication::screenAdded, this, [this, watch](QScreen *s) {
            watch(s);
            scheduleRefresh();
        });
        connect(app, &QGuiApplication::screenRemoved, this, &NoneSource::scheduleRefresh);
    }
    refresh();
    return true; // never fails: without a QGuiApplication the picture is just empty
}

void NoneSource::refresh()
{
    DesktopSnapshot snap;
    if (qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        for (QScreen *s : QGuiApplication::screens()) {
            const QRect g = s->geometry(), a = s->availableGeometry();
            snap.screens.push_back({{double(g.x()), double(g.y()), double(g.width()), double(g.height())},
                                    {double(a.x()), double(a.y()), double(a.width()), double(a.height())}});
        }
    }
    snap.valid = true;
    publish(std::move(snap));
}

} // namespace Snowfall::Linux
