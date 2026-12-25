// Linux desktop rules (which windows catch snow, ground, fullscreen, closed windows) on fake window-source snapshots.
#include "desktopmodel.h"

#include <QTest>

using namespace Snowfall;
using namespace Snowfall::Linux;

namespace
{
RawWindow app(std::uint64_t id, Rect r)
{
    RawWindow w;
    w.id = id;
    w.rect = r;
    w.appId = QStringLiteral("org.example.App");
    return w;
}
RawWindow panel(std::uint64_t id, Rect r)
{
    RawWindow w = app(id, r);
    w.normal = false;
    return w;
}
RawScreen screen(Rect g, double bottomPanel = 0)
{
    return RawScreen{g, Rect{g.x, g.y, g.w, g.h - bottomPanel}};
}
const WindowInfo *find(const DesktopWorld &w, std::uint64_t id)
{
    for (const WindowInfo &i : w.windows) {
        if (i.id == id) {
            return &i;
        }
    }
    return nullptr;
}
DesktopSnapshot desktop(std::vector<RawWindow> windows, std::vector<RawScreen> screens = {screen({0, 0, 1920, 1080}, 44)})
{
    DesktopSnapshot s;
    s.bottomToTop = std::move(windows);
    s.screens = std::move(screens);
    s.valid = true;
    return s;
}
} // namespace

class TestLinuxDesktopModel : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void groundIsTheBottomOfTheWorkAreaWithoutAPanelWindow()
    {
        const DesktopWorld w = buildWorld(desktop({}, {screen({0, 0, 1920, 1080}, 44), screen({1920, 0, 1280, 1024})}),
                                          AccumulateMode::AllWindows, true);
        QCOMPARE(w.screens.size(), size_t(2));
        QCOMPARE(w.screens[0].groundY, 1036.0);
        QCOMPARE(w.screens[0].groundLeft, w.screens[0].groundRight); // equal = the whole screen width
        QCOMPARE(w.screens[1].groundY, 1024.0);
        QCOMPARE(w.screens[1].geometry, (Rect{1920, 0, 1280, 1024}));
    }
    void groundLiesOnTheBottomPanel()
    {
        const DesktopWorld w = buildWorld(desktop({panel(9, {0, 1036, 1920, 44})}), AccumulateMode::AllWindows, true);
        QCOMPARE(w.screens[0].groundY, 1036.0);
        QCOMPARE(w.screens[0].groundLeft, 0.0);
        QCOMPARE(w.screens[0].groundRight, 1920.0);
    }
    void floatingPanelIsCentredInItsWindow()
    {
        // Plasma's floating panel: the window is taller than the reserved strip, the panel floats in its middle.
        const DesktopWorld w = buildWorld(desktop({panel(9, {400, 1016, 1120, 64})}), AccumulateMode::AllWindows, true);
        QCOMPARE(w.screens[0].groundY, 1026.0);
        QCOMPARE(w.screens[0].groundLeft, 410.0);
        QCOMPARE(w.screens[0].groundRight, 1510.0);
    }
    void topPanelLeavesTheGroundAtTheBottom()
    {
        RawScreen s{{0, 0, 1920, 1080}, {0, 32, 1920, 1048}};
        const DesktopWorld w = buildWorld(desktop({panel(9, {0, 0, 1920, 32})}, {s}), AccumulateMode::AllWindows, true);
        QCOMPARE(w.screens[0].groundY, 1080.0);
    }
    void missingWorkAreaMeansTheScreenBottom()
    {
        RawScreen s{{0, 0, 1920, 1080}, {}};
        const DesktopWorld w = buildWorld(desktop({}, {s}), AccumulateMode::AllWindows, true);
        QCOMPARE(w.screens[0].groundY, 1080.0);
    }
    void windowsStayBottomToTop()
    {
        const DesktopWorld w = buildWorld(desktop({app(1, {90, 90, 500, 400}), app(2, {50, 50, 500, 400}), app(3, {10, 10, 500, 400})}),
                                          AccumulateMode::AllWindows, true);
        QCOMPARE(w.windows.size(), size_t(3));
        QCOMPARE(w.windows.front().id, std::uint64_t(1));
        QCOMPARE(w.windows.back().id, std::uint64_t(3));
        QVERIFY(w.windows.front().collects && w.windows.front().occludes);
    }
    void minimisedAndOtherDesktopWindowsAreIgnored()
    {
        RawWindow min = app(1, {0, 0, 500, 400});
        min.minimized = true;
        RawWindow away = app(2, {0, 0, 500, 400});
        away.onCurrentDesktop = false;
        RawWindow empty = app(3, {0, 0, 0, 0});
        const DesktopWorld w = buildWorld(desktop({min, away, empty, app(4, {0, 0, 500, 400})}), AccumulateMode::AllWindows, true);
        QCOMPARE(w.windows.size(), size_t(1));
        QCOMPARE(w.windows.front().id, std::uint64_t(4));
    }
    void panelsAndMenusHideSnowButCatchNone()
    {
        const DesktopWorld w = buildWorld(desktop({app(1, {100, 100, 800, 600}), panel(2, {120, 80, 200, 300})}), AccumulateMode::AllWindows, true);
        const WindowInfo *menu = find(w, 2);
        QVERIFY(menu);
        QVERIFY(!menu->collects);
        QVERIFY(menu->occludes);
    }
    void desktopWindowCoveringTheScreenIsIgnored()
    {
        // Xfce / Nautilus draw the icons in a non-application window as big as the screen: not an obstacle.
        const DesktopWorld w = buildWorld(desktop({panel(1, {0, 0, 1920, 1080}), app(2, {100, 100, 800, 600})}), AccumulateMode::AllWindows, true);
        QVERIFY(!find(w, 1));
        QVERIFY(find(w, 2)->collects);
    }
    void ownOverlayIsNeverAWindow()
    {
        RawWindow x11 = app(1, {0, 0, 1920, 1080});
        x11.appId = QStringLiteral("snowfall-overlay");
        RawWindow layer = app(2, {0, 0, 1920, 1080}); // KWin's view of the layer-shell surface
        layer.appId = QStringLiteral("snowfall");
        RawWindow settings = app(3, {200, 100, 900, 700});
        settings.appId = QStringLiteral("org.tequrity.snowfall");
        const DesktopWorld w = buildWorld(desktop({app(4, {100, 100, 800, 600}), settings, x11, layer}), AccumulateMode::AllWindows, true);
        QVERIFY(!find(w, 1));
        QVERIFY(!find(w, 2));
        QVERIFY(find(w, 3) && find(w, 3)->collects); // the settings window is an ordinary window
        QVERIFY(find(w, 4)->collects);
    }
    void smallWindowsCatchNoSnow()
    {
        const DesktopWorld w = buildWorld(desktop({app(1, {100, 100, 100, 400}), app(2, {300, 100, 400, 40})}), AccumulateMode::AllWindows, true);
        QVERIFY(!find(w, 1)->collects);
        QVERIFY(!find(w, 2)->collects);
        QVERIFY(find(w, 1)->occludes);
    }
    void activeOnlyModeUsesTheFocusedWindow()
    {
        RawWindow active = app(2, {300, 300, 600, 400});
        active.active = true;
        const DesktopSnapshot s = desktop({app(1, {100, 100, 600, 400}), active});
        DesktopWorld w = buildWorld(s, AccumulateMode::ActiveOnly, true);
        QVERIFY(!find(w, 1)->collects);
        QVERIFY(find(w, 2)->collects);
        w = buildWorld(s, AccumulateMode::InactiveOnly, true);
        QVERIFY(find(w, 1)->collects);
        QVERIFY(!find(w, 2)->collects);
        w = buildWorld(s, AccumulateMode::Off, true);
        QVERIFY(!find(w, 1)->collects && !find(w, 2)->collects);
    }
    void topmostFullscreenWindowHidesTheScreen()
    {
        RawWindow video = app(2, {0, 0, 1920, 1080});
        video.fullscreen = true;
        const DesktopSnapshot two = desktop({app(1, {100, 100, 600, 400}), video},
                                            {screen({0, 0, 1920, 1080}, 44), screen({1920, 0, 1920, 1080}, 44)});
        DesktopWorld w = buildWorld(two, AccumulateMode::AllWindows, true);
        QVERIFY(w.screens[0].hidden);
        QVERIFY(!w.screens[1].hidden);
        QVERIFY(!find(w, 2)->collects); // a fullscreen window never catches snow
        w = buildWorld(two, AccumulateMode::AllWindows, false);
        QVERIFY(!w.screens[0].hidden);
    }
    void fullscreenWindowBelowANormalOneDoesNotHide()
    {
        RawWindow video = app(1, {0, 0, 1920, 1080});
        video.fullscreen = true;
        const DesktopWorld w = buildWorld(desktop({video, app(2, {100, 100, 600, 400})}), AccumulateMode::AllWindows, true);
        QVERIFY(!w.screens[0].hidden);
    }
    void maximisedWindowIsNotFullscreen()
    {
        const DesktopWorld w = buildWorld(desktop({app(1, {0, 0, 1920, 1036})}), AccumulateMode::AllWindows, true);
        QVERIFY(!w.screens[0].hidden);
        QVERIFY(find(w, 1)->collects);
    }
    void trackerReportsOnlyClosedWindows()
    {
        WindowTracker t;
        QVERIFY(t.update(desktop({app(1, {0, 0, 500, 400}), app(2, {0, 0, 500, 400})})).empty());
        RawWindow min = app(2, {0, 0, 500, 400});
        min.minimized = true;
        QVERIFY(t.update(desktop({app(1, {0, 0, 500, 400}), min})).empty()); // minimised: keeps its snow
        const std::vector<std::uint64_t> gone = t.update(desktop({min}));
        QCOMPARE(gone.size(), size_t(1));
        QCOMPARE(gone.front(), std::uint64_t(1));
        QVERIFY(t.update(desktop({min})).empty());
    }
    void scalingKeepsTheLookAtHighDpi()
    {
        Settings s;
        const Settings x2 = scaledForDisplay(s, 2.0);
        QCOMPARE(x2.flakeSize, s.flakeSize * 2);
        QCOMPARE(x2.maxDriftHeight, s.maxDriftHeight * 2);
        QCOMPARE(x2.density, s.density / 4);
        QCOMPARE(scaledForDisplay(s, 1.0), s);
    }
};

QTEST_GUILESS_MAIN(TestLinuxDesktopModel)
#include "test_linuxdesktopmodel.moc"
