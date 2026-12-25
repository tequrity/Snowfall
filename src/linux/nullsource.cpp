// Stand-in until the real window sources (src/linux/sources) are part of the build: a "none" source that knows only
// the screens. Compiled only when src/linux/sources/CMakeLists.txt does not exist (see src/linux/CMakeLists.txt).
#include "surface.h"
#include "windowsource.h"

#include <QGuiApplication>
#include <QScreen>

namespace Snowfall::Linux
{

namespace
{
class ScreensOnlySource : public WindowSource
{
public:
    QString name() const override
    {
        return QStringLiteral("none");
    }
    bool start(QString *) override
    {
        return true;
    }
    DesktopSnapshot snapshot() const override
    {
        DesktopSnapshot s;
        for (const QScreen *screen : QGuiApplication::screens()) {
            s.screens.push_back(RawScreen{compositorGeometry(screen), compositorAvailable(screen)});
        }
        s.valid = !s.screens.empty();
        return s;
    }
    bool knowsWindows() const override
    {
        return false;
    }
};
} // namespace

std::unique_ptr<WindowSource> detectWindowSource(QStringList *log)
{
    if (log) {
        log->append(QStringLiteral("none: this build has no window sources (screens only)"));
    }
    return std::make_unique<ScreensOnlySource>();
}

} // namespace Snowfall::Linux
