#include "wind.h"

#include <QTest>
#include <cmath>

using namespace Snowfall;

class TestWind : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void staysWithinBound_data()
    {
        QTest::addColumn<double>("strength");
        QTest::addColumn<double>("gust");
        QTest::addColumn<double>("dir");
        QTest::newRow("calm") << 0.0 << 0.0 << 0.0;
        QTest::newRow("default") << 25.0 << 0.5 << 0.0;
        QTest::newRow("storm right") << 200.0 << 1.0 << 1.0;
        QTest::newRow("steady left") << 50.0 << 0.0 << -1.0;
    }
    void staysWithinBound()
    {
        QFETCH(double, strength);
        QFETCH(double, gust);
        QFETCH(double, dir);
        Wind w(42);
        w.configure(strength, gust, dir);
        for (int i = 0; i < 20000; ++i) {
            w.step(0.016);
            QVERIFY(std::abs(w.value()) <= w.bound());
        }
    }
    void calmMeansNoWind()
    {
        Wind w(1);
        w.configure(0, 1, 0);
        for (int i = 0; i < 1000; ++i) {
            w.step(0.016);
        }
        QCOMPARE(w.value(), 0.0);
    }
    void preferredDirectionDominates()
    {
        Wind w(7);
        w.configure(40, 0.3, 1.0);
        double sum = 0;
        for (int i = 0; i < 20000; ++i) {
            w.step(0.016);
            sum += w.value();
        }
        QVERIFY(sum > 0);
    }
    void gustinessMakesWindVary()
    {
        auto spread = [](double gust) {
            Wind w(3);
            w.configure(30, gust, 0.5);
            double lo = 1e9, hi = -1e9;
            for (int i = 0; i < 30000; ++i) {
                w.step(0.016);
                lo = std::min(lo, w.value());
                hi = std::max(hi, w.value());
            }
            return hi - lo;
        };
        QVERIFY(spread(1.0) > spread(0.0));
    }
};

QTEST_GUILESS_MAIN(TestWind)
#include "test_wind.moc"
