#include "shake.h"

#include <QTest>
#include <cmath>

using namespace Snowfall;

class TestShake : public QObject
{
    Q_OBJECT
private:
    // Total fraction of snow removed (1 - product of what stays) over a motion.
    template<typename F>
    static double removed(F pos, double seconds, double sensitivity)
    {
        ShakeDetector d;
        const double dt = 1.0 / 120.0;
        double keep = 1.0;
        for (double t = 0; t < seconds; t += dt) {
            const auto [x, y] = pos(t);
            d.update(x, y, dt);
            keep *= 1.0 - d.shakeFraction(sensitivity, dt);
        }
        return 1.0 - keep;
    }

private Q_SLOTS:
    void windowAtRestKeepsSnow()
    {
        QCOMPARE(removed([](double) { return std::pair{100.0, 100.0}; }, 2.0, 1.0), 0.0);
    }
    void slowSteadyDragKeepsSnow()
    {
        // 300 px/s, constant speed, after a gentle 0.5 s ramp-up
        auto pos = [](double t) {
            const double x = t < 0.5 ? 300.0 * t * t : 75.0 + 300.0 * (t - 0.5);
            return std::pair{x, 100.0};
        };
        QVERIFY(removed(pos, 3.0, 0.5) < 0.05);
    }
    void vigorousShakeRemovesMostSnow()
    {
        // +-60 px at 5 Hz
        auto pos = [](double t) {
            return std::pair{500.0 + 60.0 * std::sin(2 * M_PI * 5 * t), 300.0};
        };
        QVERIFY(removed(pos, 1.0, 0.5) > 0.8);
    }
    void higherSensitivityRemovesMore()
    {
        auto pos = [](double t) {
            return std::pair{500.0 + 25.0 * std::sin(2 * M_PI * 3 * t), 300.0};
        };
        QVERIFY(removed(pos, 1.0, 1.0) > removed(pos, 1.0, 0.0));
    }
    void zeroSensitivityNeedsAViolentShake()
    {
        auto gentle = [](double t) {
            return std::pair{500.0 + 20.0 * std::sin(2 * M_PI * 2 * t), 300.0};
        };
        QCOMPARE(removed(gentle, 1.0, 0.0), 0.0);
    }
};

QTEST_GUILESS_MAIN(TestShake)
#include "test_shake.moc"
