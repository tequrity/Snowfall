// `snowfall <command>` -> running process round trip over the local channel, against a fake snow engine.
#include "controlchannel.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>
#include <QThread>
#include <QUuid>

#include <atomic>

using namespace Snowfall;

namespace
{
class FakeEngine : public SnowBackend
{
public:
    mutable bool loaded = false;
    mutable int shakes = 0, clears = 0, reconfigures = 0, restarts = 0;
    bool failStart = false;
    int startMs = 0; // how long starting the snow takes (three screens on a slow GPU: several seconds)
    bool isAvailable() const override
    {
        return true;
    }
    bool isLoaded() const override
    {
        return loaded;
    }
    bool setEnabled(bool on) const override
    {
        if (on && failStart) {
            return false;
        }
        if (on && startMs) {
            QThread::msleep(startMs);
        }
        loaded = on;
        return true;
    }
    bool restart() const override
    {
        ++restarts;
        if (startMs) {
            QThread::msleep(startMs);
        }
        loaded = !failStart;
        return !failStart;
    }
    QString runningVersion() const override
    {
        return loaded ? QStringLiteral(SNOWFALL_VERSION) : QString();
    }
    void reconfigure() const override
    {
        ++reconfigures;
    }
    void shakeAll() const override
    {
        ++shakes;
    }
    void clearAll() const override
    {
        ++clears;
    }
    QString stats() const override
    {
        return QStringLiteral("{\"flakes\":42}");
    }
    QString lastError() const override
    {
        return failStart ? QStringLiteral("Direct3D 11 недоступний") : QString();
    }
};

} // namespace

class TestControlChannel : public QObject
{
    Q_OBJECT
private:
    QString name() const
    {
        return QStringLiteral("snowfall-test-") + m_id;
    }
    template<typename F>
    auto client(F f)
    {
        using R = decltype(f());
        R result{};
        std::atomic<bool> done{false};
        QThread *t = QThread::create([&] {
            result = f();
            done = true;
        });
        t->start();
        while (!done) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        t->wait();
        delete t;
        return result;
    }
    QString m_id;

private Q_SLOTS:
    void init()
    {
        m_id = QUuid::createUuid().toString(QUuid::Id128).left(12);
    }
    void statusOfAStoppedProcessIsOffNotAnError()
    {
        ChannelBackend b(name(), {});
        QVERIFY(!client([&] { return b.isLoaded(); }));
        QVERIFY(b.lastError().isEmpty());
        QVERIFY(!client([&] { return b.isServing(); }));
    }
    void onOffAndCommandsReachTheRunningProcess()
    {
        FakeEngine engine;
        ControlServer server(engine, {});
        QVERIFY(server.listen(name()));
        ChannelBackend b(name(), {});
        QVERIFY(client([&] { return b.setEnabled(true); }));
        QVERIFY(engine.loaded);
        QVERIFY(client([&] { return b.isLoaded(); }));
        QCOMPARE(client([&] { return b.runningVersion(); }), QStringLiteral(SNOWFALL_VERSION));
        client([&] {
            b.shakeAll();
            b.clearAll();
            b.reconfigure();
            return true;
        });
        QCOMPARE(engine.shakes, 1);
        QCOMPARE(engine.clears, 1);
        QCOMPARE(engine.reconfigures, 1);
        QCOMPARE(client([&] { return b.stats(); }), QStringLiteral("{\"flakes\":42}"));
        QVERIFY(client([&] { return b.setEnabled(false); }));
        QVERIFY(!engine.loaded);
    }
    void aSlowStartIsWaitedFor()
    {
        FakeEngine engine;
        engine.startMs = 5000;
        ControlServer server(engine, {});
        QVERIFY(server.listen(name()));
        ChannelBackend b(name(), {});
        QVERIFY(client([&] { return b.setEnabled(true); }));
        QVERIFY2(b.lastError().isEmpty(), qPrintable(b.lastError()));
        QVERIFY(client([&] { return b.restart(); }));
    }
    void onStartsTheProcessWhenItIsNotRunning()
    {
        FakeEngine engine;
        ControlServer server(engine, {});
        bool remembered = false;
        int launches = 0;
        ChannelBackend::Hooks hooks;
        hooks.remember = [&](bool on) { remembered = on; };
        hooks.launch = [&](QString *) {
            ++launches;
            QMetaObject::invokeMethod(&server, [&] { server.listen(name()); }, Qt::BlockingQueuedConnection);
            return true;
        };
        ChannelBackend b(name(), hooks);
        QVERIFY(client([&] { return b.setEnabled(true); }));
        QCOMPARE(launches, 1);
        QVERIFY(remembered);
        QVERIFY(engine.loaded);
    }
    void offWithoutARunningProcessIsRememberedOnly()
    {
        bool remembered = true;
        int launches = 0;
        ChannelBackend::Hooks hooks;
        hooks.remember = [&](bool on) { remembered = on; };
        hooks.launch = [&](QString *) {
            ++launches;
            return true;
        };
        ChannelBackend b(name(), hooks);
        QVERIFY(client([&] { return b.setEnabled(false); }));
        QVERIFY(!remembered);
        QCOMPARE(launches, 0);
    }
    void failedStartReportsTheReason()
    {
        FakeEngine engine;
        engine.failStart = true;
        ControlServer server(engine, {});
        QVERIFY(server.listen(name()));
        ChannelBackend b(name(), {});
        QVERIFY(!client([&] { return b.setEnabled(true); }));
        QCOMPARE(b.lastError(), QStringLiteral("Direct3D 11 недоступний"));
    }
    void secondInstanceCannotTakeTheChannel()
    {
        FakeEngine engine;
        ControlServer first(engine, {});
        QVERIFY(first.listen(name()));
        ControlServer second(engine, {});
        bool listened = true;
        client([&] {
            listened = second.listen(name());
            return true;
        });
        QVERIFY(!listened);
    }
    void settingsAndQuitHooks()
    {
        FakeEngine engine;
        int settings = 0, quits = 0;
        ControlServer server(engine, {[&] { ++settings; }, [&] { ++quits; }});
        QVERIFY(server.listen(name()));
        ChannelBackend b(name(), {});
        QVERIFY(client([&] { return b.showSettings(); }));
        QVERIFY(client([&] { return b.quit(); }));
        QCOMPARE(settings, 1);
        QCOMPARE(quits, 1);
    }
    void unknownCommandIsAnError()
    {
        FakeEngine engine;
        ControlServer server(engine, {});
        const QJsonObject o = QJsonDocument::fromJson(server.handle("dance")).object();
        QVERIFY(!o.value(QStringLiteral("ok")).toBool());
        QVERIFY(o.value(QStringLiteral("error")).toString().contains(QStringLiteral("dance")));
    }
};

QTEST_GUILESS_MAIN(TestControlChannel)
#include "test_controlchannel.moc"
