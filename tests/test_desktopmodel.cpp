// Windows desktop rules (which windows catch snow, ground, fullscreen) on fake Win32 snapshots.
#include "desktopmodel.h"

#include <QTest>

using namespace Snowfall;
using namespace Snowfall::Win;

namespace
{
RawWindow app(std::uint64_t id, Rect r)
{
    RawWindow w;
    w.id = id;
    w.rect = r;
    w.className = L"Notepad";
    w.hasFrame = true;
    return w;
}
RawMonitor monitor(Rect m, double taskbar = 48)
{
    return RawMonitor{m, Rect{m.x, m.y, m.w, m.h - taskbar}};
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
} // namespace

class TestDesktopModel : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void groundIsTheTopOfTheTaskbar()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080}), monitor({1920, -200, 2560, 1440}, 0)};
        const DesktopWorld w = buildWorld(s, AccumulateMode::AllWindows, true);
        QCOMPARE(w.screens.size(), size_t(2));
        QCOMPARE(w.screens[0].groundY, 1032.0);
        QCOMPARE(w.screens[0].groundLeft, 0.0);
        QCOMPARE(w.screens[0].groundRight, 1920.0);
        QCOMPARE(w.screens[1].groundY, 1240.0); // auto-hidden taskbar: the bottom of the screen
        QCOMPARE(w.screens[1].geometry, (Rect{1920, -200, 2560, 1440}));
    }
    void windowsComeBottomToTop()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        s.topToBottom = {app(3, {10, 10, 500, 400}), app(2, {50, 50, 500, 400}), app(1, {90, 90, 500, 400})};
        const DesktopWorld w = buildWorld(s, AccumulateMode::AllWindows, true);
        QCOMPARE(w.windows.size(), size_t(3));
        QCOMPARE(w.windows.front().id, std::uint64_t(1));
        QCOMPARE(w.windows.back().id, std::uint64_t(3));
    }
    void hiddenShellAndOwnWindowsAreIgnored()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        RawWindow minimized = app(1, {0, 0, 800, 600});
        minimized.minimized = true;
        RawWindow cloaked = app(2, {0, 0, 800, 600});
        cloaked.cloaked = true;
        RawWindow taskbar = app(3, {0, 1032, 1920, 48});
        taskbar.className = L"Shell_TrayWnd";
        RawWindow desktop = app(4, {0, 0, 1920, 1080});
        desktop.className = L"Progman";
        RawWindow overlay = app(5, {0, 0, 1920, 1080});
        overlay.ours = true;
        RawWindow invisible = app(6, {0, 0, 800, 600});
        invisible.visible = false;
        s.topToBottom = {overlay, minimized, cloaked, taskbar, desktop, invisible};
        QVERIFY(buildWorld(s, AccumulateMode::AllWindows, true).windows.empty());
    }
    void menusAndToolWindowsHideSnowButCatchNone()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        RawWindow menu = app(1, {100, 100, 200, 300});
        menu.className = L"#32768";
        menu.hasFrame = false;
        RawWindow palette = app(2, {400, 100, 300, 300});
        palette.toolWindow = true;
        RawWindow tooltip = app(3, {800, 100, 150, 20});
        tooltip.className = L"tooltips_class32";
        tooltip.hasFrame = false;
        s.topToBottom = {menu, palette, tooltip};
        const DesktopWorld w = buildWorld(s, AccumulateMode::AllWindows, true);
        QCOMPARE(w.windows.size(), size_t(3));
        for (const WindowInfo &i : w.windows) {
            QVERIFY(!i.collects);
        }
        QVERIFY(find(w, 1)->occludes);
        QVERIFY(!find(w, 3)->occludes); // a tooltip is transient, like in KWin
    }
    void tinyWindowsCatchNoSnow()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        s.topToBottom = {app(1, {0, 0, 100, 300}), app(2, {0, 400, 400, 40}), app(3, {0, 500, 400, 300})};
        const DesktopWorld w = buildWorld(s, AccumulateMode::AllWindows, true);
        QVERIFY(!find(w, 1)->collects);
        QVERIFY(!find(w, 2)->collects);
        QVERIFY(find(w, 3)->collects);
    }
    void framelessAppWindowOnTheTaskbarCatchesSnow()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        RawWindow electron = app(1, {100, 100, 1000, 700});
        electron.hasFrame = false;
        electron.appWindow = true;
        s.topToBottom = {electron};
        QVERIFY(buildWorld(s, AccumulateMode::AllWindows, true).windows.front().collects);
    }
    void accumulateModeFollowsTheForegroundWindow()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        s.topToBottom = {app(1, {0, 100, 800, 600}), app(2, {900, 100, 800, 600})};
        s.foreground = 1;
        DesktopWorld w = buildWorld(s, AccumulateMode::InactiveOnly, true);
        QVERIFY(!find(w, 1)->collects);
        QVERIFY(find(w, 2)->collects);
        w = buildWorld(s, AccumulateMode::ActiveOnly, true);
        QVERIFY(find(w, 1)->collects);
        QVERIFY(!find(w, 2)->collects);
        w = buildWorld(s, AccumulateMode::Off, true);
        QVERIFY(!find(w, 1)->collects && !find(w, 2)->collects);
    }
    void fullscreenWindowHidesOnlyItsMonitor()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080}), monitor({1920, 0, 1920, 1080})};
        RawWindow video = app(1, {0, 0, 1920, 1080});
        video.hasFrame = false; // fullscreen players have no frame
        s.topToBottom = {video, app(2, {1950, 100, 800, 600})};
        DesktopWorld w = buildWorld(s, AccumulateMode::AllWindows, true);
        QVERIFY(w.screens[0].hidden);
        QVERIFY(!w.screens[1].hidden);
        w = buildWorld(s, AccumulateMode::AllWindows, false);
        QVERIFY(!w.screens[0].hidden);
    }
    void maximizedWindowIsNotFullscreen()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        s.topToBottom = {app(1, {0, 0, 1920, 1032})};
        QVERIFY(!buildWorld(s, AccumulateMode::AllWindows, true).screens[0].hidden);
    }
    void fullscreenBelowANormalWindowDoesNotHide()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        RawWindow video = app(2, {0, 0, 1920, 1080});
        s.topToBottom = {app(1, {100, 100, 600, 400}), video};
        QVERIFY(!buildWorld(s, AccumulateMode::AllWindows, true).screens[0].hidden);
    }
    void menuOverFullscreenKeepsItHidden()
    {
        DesktopSnapshot s;
        s.monitors = {monitor({0, 0, 1920, 1080})};
        RawWindow menu = app(1, {100, 100, 200, 300});
        menu.toolWindow = true;
        s.topToBottom = {menu, app(2, {0, 0, 1920, 1080})};
        QVERIFY(buildWorld(s, AccumulateMode::AllWindows, true).screens[0].hidden);
    }
    void displayScalingKeepsTheLookOf100Percent()
    {
        Settings s;
        QCOMPARE(scaledForDisplay(s, 1.0), s);
        const Settings big = scaledForDisplay(s, 1.5);
        QCOMPARE(big.flakeSize, s.flakeSize * 1.5);
        QCOMPARE(big.maxDriftHeight, s.maxDriftHeight * 1.5);
        QCOMPARE(big.fallSpeed, s.fallSpeed * 1.5);
        QCOMPARE(big.density, s.density / 2.25);
        QCOMPARE(big.accumulateMode, s.accumulateMode);
    }
};

QTEST_GUILESS_MAIN(TestDesktopModel)
#include "test_desktopmodel.moc"
