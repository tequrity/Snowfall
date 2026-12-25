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
    void pileEndsAreSlopedNotVertical()
    {
        Drift d(200);
        for (int i = 0; i < 400; ++i) {
            d.add(100, 30);
            d.settle(0.016, 20);
        }
        // The outermost columns stay low on both ends, the middle is full.
        QVERIFY(d.columns().front() < 2.0f);
        QVERIFY(d.columns().back() < 2.0f);
        QVERIFY(d.heightAt(100) > 10.0);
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
};

QTEST_GUILESS_MAIN(TestDrift)
#include "test_drift.moc"
