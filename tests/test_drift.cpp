#include <random>
#include "drift.h"

#include <QTest>

using namespace Snowfall;

class TestDrift : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void addedSnowRaisesTheColumnUnderTheFlake()
    {
        Drift d(100);
        d.add(50, 20);
        QVERIFY(d.heightAt(50) > 0);
        QCOMPARE(d.heightAt(10), 0.0);
        QCOMPARE(d.totalVolume(), 20.0);
    }
    void snowOutsideTheEdgeIsIgnored()
    {
        Drift d(100);
        d.add(-5, 20);
        d.add(150, 20);
        QVERIFY(d.empty());
    }
    void pileNeverExceedsMaxHeight()
    {
        Drift d(100);
        for (int i = 0; i < 500; ++i) {
            d.add(50, 40);
            d.settle(0.016, 10);
        }
        QVERIFY(d.maxHeight() <= 10.0 + 1e-6);
    }
    void excessAboveMaxHeightLeavesAsSpills()
    {
        Drift d(100);
        d.add(50, 400);
        const auto spills = d.settle(0.016, 5);
        double spilled = 0;
        for (const Spill &s : spills) {
            spilled += s.height * Drift::ColumnWidth;
        }
        QVERIFY(spilled > 0);
        QVERIFY(qAbs(d.totalVolume() + spilled - 400) < 1e-3); // snow is conserved
    }
    void steepPileFlowsSideways()
    {
        Drift d(100);
        d.add(50, 60);
        const double before = d.heightAt(50);
        for (int i = 0; i < 200; ++i) {
            d.settle(0.016, 100);
        }
        QVERIFY(d.heightAt(50) < before);
        QVERIFY(d.heightAt(44) > 0);
    }
    void snowAtTheEndSlidesOffTheEdge()
    {
        Drift d(20);
        d.add(1, 60);
        bool leftSpill = false;
        for (int i = 0; i < 100; ++i) {
            for (const Spill &s : d.settle(0.016, 100)) {
                leftSpill = leftSpill || s.x < 0;
            }
        }
        QVERIFY(leftSpill);
    }
    void pileEndsAreRoundedLikeWetSnow()
    {
        Drift d(200);
        std::mt19937 rng(1);
        std::uniform_real_distribution<double> x(0, 200);
        for (int i = 0; i < 3000; ++i) { // even snowfall over the whole edge
            d.add(x(rng), 3);
            d.settle(0.016, 20);
        }
        const auto &h = d.columns();
        const float mid = h[h.size() / 2];
        QVERIFY(mid > 10.0f);
        // Each end is lower than the middle, but not a thin dry slope: a rounded edge that rises steadily.
        for (int side = 0; side < 2; ++side) {
            auto at = [&](int k) {
                return side == 0 ? h[k] : h[h.size() - 1 - k];
            };
            QVERIFY(at(0) < mid * 0.6f);
            QVERIFY(at(0) > mid * 0.2f);
            for (int k = 0; k < 4; ++k) {
                QVERIFY(at(k + 1) >= at(k) - 0.01f);
            }
        }
    }
    void meltRemovesSnowEvenly()
    {
        Drift d(100);
        d.add(50, 20);
        d.melt(1000, 1.0);
        QVERIFY(d.empty());
    }
    void shakeRemovesTheGivenFraction()
    {
        Drift d(100);
        d.add(50, 40);
        const double before = d.totalVolume();
        d.shake(0.5);
        QVERIFY(qAbs(d.totalVolume() - before * 0.5) < 0.5);
        d.shake(1.0);
        QVERIFY(d.empty());
    }
    void narrowingDropsSnowBeyondTheNewWidth()
    {
        Drift d(100);
        d.add(90, 40);
        const auto spills = d.resize(50);
        QVERIFY(!spills.empty());
        QCOMPARE(d.width(), 50.0);
        QVERIFY(d.empty());
    }
    void wideningKeepsExistingSnow()
    {
        Drift d(100);
        d.add(30, 40);
        const double v = d.totalVolume();
        d.resize(300);
        QCOMPARE(d.totalVolume(), v);
    }
    // Every way snow leaves a drift is a spill: settling, shaking and narrowing keep lying + spilled = before.
    void spillsAccountForAllSnowThatLeaves()
    {
        std::mt19937 rng(11);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        auto volumeOf = [](const std::vector<Spill> &spills) {
            double v = 0;
            for (const Spill &s : spills) {
                v += s.height * Drift::ColumnWidth;
            }
            return v;
        };
        for (int round = 0; round < 200; ++round) {
            Drift d(50 + 900 * u(rng));
            for (int i = 0; i < 400; ++i) {
                d.add(u(rng) * d.width(), 30 * u(rng) * u(rng));
            }
            double before = d.totalVolume();
            const auto settled = d.settle(1.0 / (30 + 200 * u(rng)), 2 + 40 * u(rng));
            QVERIFY(std::abs(d.totalVolume() + volumeOf(settled) - before) < 1e-3 * before + 1e-3);
            before = d.totalVolume();
            const auto shaken = d.shake(u(rng));
            QVERIFY(std::abs(d.totalVolume() + volumeOf(shaken) - before) < 1e-3 * before + 1e-3);
            before = d.totalVolume();
            const auto cut = d.resize(d.width() * u(rng));
            QVERIFY(std::abs(d.totalVolume() + volumeOf(cut) - before) < 1e-3 * before + 1e-3);
        }
    }
    void shakingOffEverythingLeavesNoCrumbs()
    {
        Drift d(100);
        d.add(50, 3); // a dusting: columns of a few hundredths of a pixel
        const double before = d.totalVolume();
        const auto spills = d.shake(0.99);
        double off = 0;
        for (const Spill &s : spills) {
            off += s.height * Drift::ColumnWidth;
        }
        QVERIFY(d.empty());
        QVERIFY(std::abs(off - before) < 1e-4);
    }
    // The columns cover the width however small the steps it changes in (fractional scaling, smooth resize).
    void resizingInSubPixelStepsKeepsColumnsAndWidthTogether()
    {
        Drift d(600);
        for (int i = 0; i < 1000; ++i) {
            d.resize(d.width() - 0.3);
            QCOMPARE(int(d.columns().size()), int(std::ceil(d.width() / Drift::ColumnWidth)));
        }
        for (int i = 0; i < 1000; ++i) {
            d.resize(d.width() + 0.3);
            QCOMPARE(int(d.columns().size()), int(std::ceil(d.width() / Drift::ColumnWidth)));
        }
        QVERIFY(std::abs(d.width() - 600) < 1e-6);
    }
};

QTEST_GUILESS_MAIN(TestDrift)
#include "test_drift.moc"
