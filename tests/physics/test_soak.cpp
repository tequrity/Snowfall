// Soak: one desktop running for a long simulated time (no real waiting) with windows opening, closing, being dragged
// and shaken. Every frame keeps the physics invariants (world.h); over the whole run the particle and drift
// structures and the memory stay bounded, and a frame does not get slower.
// Length: SNOWFALL_SOAK_MINUTES simulated minutes (3 in every run; the "soak" label runs 30: ctest -L soak).

#include "world.h"

#include <QFile>
#include <QTest>

#include <chrono>

using namespace Snowfall;
using namespace SnowfallTest;

namespace
{
/// Resident memory of this process in MiB (Linux; 0 elsewhere, which skips the memory check).
double residentMiB()
{
    QFile f(QStringLiteral("/proc/self/statm"));
    if (!f.open(QIODevice::ReadOnly)) {
        return 0;
    }
    const QList<QByteArray> fields = f.readAll().split(' ');
    return fields.size() > 1 ? fields[1].toDouble() * 4096.0 / (1024.0 * 1024.0) : 0;
}

/// Time per frame of the long-running world divided by that of a new world with the same settings, screens and
/// windows. The windows stay still meanwhile; both first run a few seconds so the loose snow from the last events has
/// fallen and the new world has snow on its windows too.
double slowdownAgainstFreshTwin(World &w)
{
    Simulation twin(7);
    twin.configure(w.sim.settings());
    twin.setScreens(w.screens);
    twin.setWindows(w.windowList());
    const double dt = 1.0 / 60.0;
    for (int i = 0; i < 600; ++i) {
        w.sim.step(dt);
        twin.step(dt);
    }
    double old = 0, fresh = 0;
    for (int i = 0; i < 1200; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        w.sim.step(dt);
        auto t1 = std::chrono::steady_clock::now();
        twin.step(dt);
        auto t2 = std::chrono::steady_clock::now();
        old += std::chrono::duration<double>(t1 - t0).count();
        fresh += std::chrono::duration<double>(t2 - t1).count();
    }
    qInfo("twin check: %d/%d flakes (%d/%d loose), %d/%d drifts", w.sim.stats().flakes, twin.stats().flakes, w.sim.stats().loose,
          twin.stats().loose, w.sim.stats().drifts, twin.stats().drifts);
    return old / fresh;
}
} // namespace

class TestSoak : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void longRunStaysBounded()
    {
        const int minutes = qEnvironmentVariableIsSet("SNOWFALL_SOAK_MINUTES") ? qEnvironmentVariableIntValue("SNOWFALL_SOAK_MINUTES") : 3;
        QVERIFY(minutes >= 3);
        World w(2026);
        // A realistic desktop: the settings and monitors stay (they change the amount of work per frame, which would
        // hide a slowdown); the windows come and go all the time.
        w.allowClearAll = false;
        w.allowScreenChanges = false;
        w.allowSettingsChanges = false;
        w.settings.density = 200;
        w.settings.accumulation = 3;
        w.settings.meltRate = 2;
        w.settings.maxDriftHeight = 40;
        w.sim.configure(w.settings);
        ScreenInfo a, b;
        a.geometry = {0, 0, 2560, 1440};
        a.groundY = 1400;
        b.geometry = {2560, 200, 1920, 1080};
        b.groundY = 1240;
        w.screens = {a, b};
        w.sim.setScreens(w.screens);
        for (int i = 0; i < 6; ++i) {
            w.openWindow();
        }
        w.push();
        w.initialSnow = w.totalSnow();

        const double dt = 1.0 / 60.0;
        const int framesPerMinute = 60 * 60;
        std::vector<double> stepMicros; // mean step time per simulated minute
        int maxLoose = 0, maxTracked = 0;
        size_t maxFlakeCapacity = 0;
        double memoryAfterWarmUp = 0;
        std::set<std::uint64_t> closed;
        for (int minute = 0; minute < minutes; ++minute) {
            double spent = 0;
            for (int frame = 0; frame < framesPerMinute; ++frame) {
                const size_t before = w.windows.size();
                std::vector<std::uint64_t> ids;
                for (const FakeWindow &fw : w.windows) {
                    ids.push_back(fw.id);
                }
                w.animate(dt);
                if (w.chance(0.4 * dt)) {
                    w.randomEvent();
                }
                if (w.windows.size() < before) { // a window was closed: remember it, it must be forgotten
                    for (const std::uint64_t id : ids) {
                        if (std::none_of(w.windows.begin(), w.windows.end(), [id](const FakeWindow &fw) {
                                return fw.id == id;
                            })) {
                            closed.insert(id);
                            w.everSeen.erase(id);
                        }
                    }
                }
                const auto t0 = std::chrono::steady_clock::now();
                w.sim.step(dt);
                spent += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
                w.time += dt;
                w.check();
                QVERIFY2(w.failure.isEmpty(), qPrintable(w.failure));
                maxLoose = std::max(maxLoose, w.sim.stats().loose);
                maxFlakeCapacity = std::max(maxFlakeCapacity, w.sim.flakes().capacity());
            }
            stepMicros.push_back(spent / framesPerMinute);
            int tracked = 0;
            for (const std::uint64_t id : w.everSeen) {
                tracked += w.sim.drift(id) != nullptr;
            }
            maxTracked = std::max(maxTracked, tracked);
            for (const std::uint64_t id : closed) {
                QVERIFY2(w.sim.drift(id) == nullptr, qPrintable(QStringLiteral("closed window %1 still tracked").arg(id)));
            }
            if (minute == 0) {
                memoryAfterWarmUp = residentMiB();
            }
            qInfo("minute %d: step %.1f us, %d loose, %d drifts, %zu windows open, snow %.0f px^2", minute + 1, stepMicros.back(),
                  w.sim.stats().loose, w.sim.stats().drifts, w.windows.size(), w.totalSnow());
        }
        const QString rounding = w.checkRounding();
        QVERIFY2(rounding.isEmpty(), qPrintable(rounding));

        // Bounded structures: the loose pool never passes its cap and its storage does not keep growing; only the
        // windows that exist (or wait on another desktop) are tracked.
        QVERIFY(maxLoose <= Simulation::MaxLoose);
        QVERIFY2(maxFlakeCapacity <= size_t(w.expectedPool() + Simulation::MaxLoose) * 2,
                 qPrintable(QStringLiteral("flake storage grew to %1").arg(maxFlakeCapacity)));
        QVERIFY2(maxTracked <= 13, qPrintable(QStringLiteral("%1 windows tracked").arg(maxTracked)));
        // Memory: no growth beyond noise after the first minute.
        const double memoryGrowth = residentMiB() - memoryAfterWarmUp;
        QVERIFY2(memoryAfterWarmUp == 0 || memoryGrowth < 16, qPrintable(QStringLiteral("memory grew by %1 MiB").arg(memoryGrowth)));
        // Frame time: after all this the world steps as fast as a fresh one with the same desktop (the two run
        // interleaved, so a busy machine slows both alike). Per-minute times above vary with the windows and snow.
        const double ratio = slowdownAgainstFreshTwin(w);
        qInfo("worst minute %.1f us per frame; after %d minutes a frame takes %.2fx the time of a fresh world's", *std::max_element(stepMicros.begin(), stepMicros.end()),
              minutes, ratio);
        QVERIFY2(ratio < 2.0, qPrintable(QStringLiteral("frame got slower: %1x a fresh world").arg(ratio)));
        // And in absolute terms a frame stays far below its 16.7 ms budget at 60 Hz.
        QVERIFY2(*std::max_element(stepMicros.begin(), stepMicros.end()) < 4000, "a frame of the simulation takes over 4 ms");
    }
};

QTEST_GUILESS_MAIN(TestSoak)
#include "test_soak.moc"
