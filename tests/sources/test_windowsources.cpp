// Linux window sources without a live desktop: recorded compositor replies, a fake X server, the KWin script and the
// GNOME Shell extension in a JS engine with mocked shells, fake IPC servers for Sway and Hyprland.
#include "detect.h"
#include "gnomesource.h"
#include "hyprparse.h"
#include "hyprsource.h"
#include "kwinsource.h"
#include "nonesource.h"
#include "shelljson.h"
#include "supervisor.h"
#include "swayparse.h"
#include "swaysource.h"
#include "x11model.h"
#include "x11source.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QProcess>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMutex>
#include <QRegularExpression>
#include <QSemaphore>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <map>

using namespace Snowfall;
using namespace Snowfall::Linux;

namespace
{
QByteArray fixture(const char *name)
{
    QFile f(QStringLiteral(SNOWFALL_SOURCES_FIXTURES "/") + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("missing fixture %s", name);
    }
    return f.readAll();
}

const RawWindow *byCaption(const DesktopSnapshot &s, const QString &caption)
{
    for (const RawWindow &w : s.bottomToTop) {
        if (w.caption == caption) {
            return &w;
        }
    }
    return nullptr;
}

int indexOf(const DesktopSnapshot &s, const QString &caption)
{
    for (size_t i = 0; i < s.bottomToTop.size(); ++i) {
        if (s.bottomToTop[i].caption == caption) {
            return int(i);
        }
    }
    return -1;
}

Rect rect(double x, double y, double w, double h)
{
    return {x, y, w, h};
}

// ---- a fake X server -------------------------------------------------------------------------------------------
class FakeX : public X11Server
{
public:
    struct Win {
        std::map<QByteArray, std::vector<std::uint32_t>> cards;
        std::map<QByteArray, std::vector<QByteArray>> atoms;
        std::map<QByteArray, QByteArray> texts;
        Rect client;
        bool alive = true;
    };
    Window root() const override
    {
        return 1;
    }
    std::vector<std::uint32_t> cardinals(Window w, const char *p) override
    {
        auto &m = wins[w].cards;
        auto it = m.find(p);
        return it == m.end() ? std::vector<std::uint32_t>{} : it->second;
    }
    std::vector<QByteArray> atomNames(Window w, const char *p) override
    {
        auto &m = wins[w].atoms;
        auto it = m.find(p);
        return it == m.end() ? std::vector<QByteArray>{} : it->second;
    }
    QByteArray text(Window w, const char *p) override
    {
        auto &m = wins[w].texts;
        auto it = m.find(p);
        return it == m.end() ? QByteArray() : it->second;
    }
    bool hasProperty(Window w, const char *p) override
    {
        const Win &x = wins[w];
        return x.cards.count(p) || x.atoms.count(p) || x.texts.count(p);
    }
    std::optional<Rect> clientRect(Window w) override
    {
        if (!wins.count(w) || !wins[w].alive) {
            return std::nullopt;
        }
        return wins[w].client;
    }
    std::vector<Rect> monitors() override
    {
        return mons;
    }
    Rect rootRect() override
    {
        return rootGeometry;
    }

    // helpers
    Win &client(Window id, const QByteArray &title, Rect r, const QByteArray &cls = "XTerm")
    {
        Win &w = wins[id];
        w.client = r;
        w.texts["_NET_WM_NAME"] = title;
        w.texts["WM_CLASS"] = cls.toLower() + '\0' + cls + '\0';
        w.atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_NORMAL"};
        w.cards["_NET_WM_DESKTOP"] = {0};
        return w;
    }
    void stacking(std::vector<std::uint32_t> ids)
    {
        wins[1].cards["_NET_CLIENT_LIST_STACKING"] = std::move(ids);
    }

    std::map<Window, Win> wins;
    std::vector<Rect> mons;
    Rect rootGeometry{0, 0, 3840, 1080};
};

FakeX twoMonitorDesktop()
{
    FakeX x;
    x.mons = {rect(0, 0, 1920, 1080), rect(1920, 0, 1920, 1080)};
    x.wins[1].cards["_NET_SUPPORTING_WM_CHECK"] = {99};
    x.wins[1].cards["_NET_CURRENT_DESKTOP"] = {0};
    x.wins[1].cards["_NET_ACTIVE_WINDOW"] = {11};
    x.client(10, "editor", rect(105, 129, 800, 600)).cards["_NET_FRAME_EXTENTS"] = {5, 5, 29, 5};
    x.client(11, "browser", rect(1000, 300, 900, 700)).cards["_NET_FRAME_EXTENTS"] = {5, 5, 29, 5};
    return x;
}

// ---- JS helpers for the KWin script and the GNOME extension ----------------------------------------------------
const char *JsSignal = R"(
function Signal() { this.handlers = []; }
Signal.prototype.connect = function (f) { this.handlers.push(f); };
Signal.prototype.emit = function (a, b) { var h = this.handlers.slice(); for (var i = 0; i < h.length; ++i) h[i](a, b); };
var sent = [];
function callDBus(service, path, iface, method, json) { sent.push({ service: service, path: path, iface: iface, method: method, json: json }); }
)";

QString evaluate(QJSEngine &js, const QString &code, const QString &file = QStringLiteral("test.js"))
{
    const QJSValue v = js.evaluate(code, file);
    if (v.isError()) {
        return QStringLiteral("%1 (line %2)").arg(v.toString()).arg(v.property(QStringLiteral("lineNumber")).toInt());
    }
    return {};
}

DesktopSnapshot lastSent(QJSEngine &js, QString *method = nullptr)
{
    const QJSValue sent = js.globalObject().property(QStringLiteral("sent"));
    const int n = sent.property(QStringLiteral("length")).toInt();
    if (n == 0) {
        return {};
    }
    const QJSValue last = sent.property(quint32(n - 1));
    if (method) {
        *method = last.property(QStringLiteral("service")).toString() + QLatin1Char(' ')
            + last.property(QStringLiteral("path")).toString() + QLatin1Char(' ')
            + last.property(QStringLiteral("iface")).toString() + QLatin1Char(' ')
            + last.property(QStringLiteral("method")).toString();
    }
    return parseShellJson(last.property(QStringLiteral("json")).toString().toUtf8());
}

// ---- a fake compositor's sockets, served from their own thread ------------------------------------------------
class ServerThread
{
public:
    explicit ServerThread(std::function<void(QObject *owner)> setup)
    {
        m_thread.reset(QThread::create([this, setup] {
            QObject owner;
            m_context = &owner;
            setup(&owner);
            m_ready.release();
            QEventLoop loop;
            QObject::connect(QThread::currentThread(), &QThread::finished, &loop, &QEventLoop::quit);
            m_loop = &loop;
            m_started.release();
            loop.exec();
            m_context = nullptr;
        }));
        m_thread->start();
        m_ready.acquire();
        m_started.acquire();
    }
    ~ServerThread()
    {
        QMetaObject::invokeMethod(m_loop, &QEventLoop::quit);
        m_thread->wait();
    }
    QObject *context() const
    {
        return m_context;
    }

private:
    std::unique_ptr<QThread> m_thread;
    QSemaphore m_ready, m_started;
    QObject *m_context = nullptr;
    QEventLoop *m_loop = nullptr;
};

// ---- a scripted source for detection tests ---------------------------------------------------------------------
class ScriptedSource : public WindowSource
{
public:
    ScriptedSource(QString name, bool works)
        : m_name(std::move(name))
        , m_works(works)
    {
    }
    QString name() const override
    {
        return m_name;
    }
    bool start(QString *error) override
    {
        if (!m_works) {
            *error = QStringLiteral("not here");
        }
        return m_works;
    }
    DesktopSnapshot snapshot() const override
    {
        return {};
    }
    bool knowsWindows() const override
    {
        return m_name != QLatin1String("none");
    }

private:
    QString m_name;
    bool m_works;
};

QProcessEnvironment env(std::initializer_list<std::pair<const char *, const char *>> vars)
{
    QProcessEnvironment e;
    for (const auto &[k, v] : vars) {
        e.insert(QLatin1String(k), QLatin1String(v));
    }
    return e;
}
// ---- a private D-Bus daemon for the KWin and GNOME fakes (never the desktop's bus) ------------------------------
class PrivateBus
{
public:
    PrivateBus()
    {
        const QString exe = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"));
        if (exe.isEmpty() || !m_dir.isValid()) {
            return;
        }
        // No service directories: nothing can be activated on this bus.
        QFile config(m_dir.filePath(QStringLiteral("bus.conf")));
        if (!config.open(QIODevice::WriteOnly)) {
            return;
        }
        config.write(QStringLiteral("<busconfig><type>session</type><listen>unix:dir=%1</listen>"
                                    "<policy context=\"default\"><allow send_destination=\"*\" eavesdrop=\"true\"/>"
                                    "<allow eavesdrop=\"true\"/><allow own=\"*\"/></policy></busconfig>")
                         .arg(m_dir.path())
                         .toUtf8());
        config.close();
        m_daemon.start(exe, {QStringLiteral("--config-file=") + config.fileName(), QStringLiteral("--nofork"), QStringLiteral("--print-address")});
        if (!m_daemon.waitForStarted(3000)) {
            return;
        }
        while (!m_daemon.canReadLine() && m_daemon.waitForReadyRead(3000)) {
        }
        m_address = QString::fromUtf8(m_daemon.readLine()).trimmed();
        // dbus-daemon refuses clients whose uid has no passwd entry (a bare container): then the tests skip.
        if (!m_address.isEmpty() && !connection(QStringLiteral("probe")).isConnected()) {
            m_address.clear();
        }
    }
    ~PrivateBus()
    {
        for (const QString &name : std::as_const(m_names)) {
            QDBusConnection::disconnectFromBus(name);
        }
        m_daemon.kill();
        m_daemon.waitForFinished(3000);
    }
    bool isValid() const
    {
        return !m_address.isEmpty();
    }
    QString address() const
    {
        return m_address;
    }
    /// A connection of the test itself (the sources' side).
    QDBusConnection connection(const QString &name)
    {
        m_names << name;
        return QDBusConnection::connectToBus(m_address, name);
    }

private:
    QTemporaryDir m_dir;
    QProcess m_daemon;
    QString m_address;
    QStringList m_names;
};

QString shellJson(const QString &caption)
{
    return QStringLiteral("{\"windows\":[{\"id\":\"%1\",\"x\":100,\"y\":200,\"w\":400,\"h\":300,\"appId\":\"test\",\"caption\":\"%1\","
                          "\"normal\":true,\"minimized\":false,\"onCurrentDesktop\":true,\"fullscreen\":false,\"active\":true}],"
                          "\"screens\":[{\"x\":0,\"y\":0,\"w\":1280,\"h\":800,\"available\":{\"x\":0,\"y\":0,\"w\":1280,\"h\":800}}]}")
        .arg(caption);
}

// KWin's org.kde.kwin.Scripting as far as the KWin source uses it. A "loaded and started" script reports the
// windows at once and then every `heartbeatMs`, like kwin-windows.js.
class FakeKWinScripting : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Scripting")
public:
    FakeKWinScripting(QDBusConnection bus, QString caption, int heartbeatMs, QObject *parent)
        : QObject(parent)
        , m_bus(std::move(bus))
        , m_caption(std::move(caption))
        , m_heartbeat(this)
    {
        m_heartbeat.setInterval(heartbeatMs);
        connect(&m_heartbeat, &QTimer::timeout, this, &FakeKWinScripting::report);
    }
    QAtomicInt loads = 0;

public Q_SLOTS:
    bool isScriptLoaded(const QString &plugin)
    {
        return m_loaded.contains(plugin);
    }
    int loadScript(const QString &, const QString &plugin)
    {
        m_loaded.insert(plugin);
        loads.fetchAndAddRelaxed(1);
        return 7;
    }
    bool unloadScript(const QString &plugin)
    {
        const bool was = m_loaded.remove(plugin);
        if (m_loaded.isEmpty()) {
            m_heartbeat.stop();
        }
        return was;
    }
    void start()
    {
        if (!m_loaded.isEmpty()) {
            report();
            m_heartbeat.start();
        }
    }

private:
    void report()
    {
        QDBusMessage m = QDBusMessage::createMethodCall(QLatin1String(KWinSource::ServiceName), QStringLiteral("/Windows"),
                                                        QStringLiteral("org.tequrity.snowfall.Windows"), QStringLiteral("update"));
        m << shellJson(m_caption);
        m_bus.send(m);
    }

    QDBusConnection m_bus;
    QString m_caption;
    QSet<QString> m_loaded;
    QTimer m_heartbeat;
};

// A KWin on the private bus, in its own thread (the source makes blocking calls to it).
class FakeKWin
{
public:
    FakeKWin(const QString &address, const QString &connectionName, const QString &caption, int heartbeatMs = 300)
        : m_thread([=, this](QObject *owner) {
            QDBusConnection bus = QDBusConnection::connectToBus(address, connectionName);
            QObject::connect(owner, &QObject::destroyed, [connectionName] { QDBusConnection::disconnectFromBus(connectionName); });
            scripting = new FakeKWinScripting(bus, caption, heartbeatMs, owner);
            bus.registerObject(QStringLiteral("/Scripting"), scripting, QDBusConnection::ExportAllSlots);
            bus.registerService(QStringLiteral("org.kde.KWin"));
        })
    {
    }
    /// Someone unloads our script (or it dies inside KWin): it stops reporting.
    void unloadAll()
    {
        QMetaObject::invokeMethod(scripting, [this] { scripting->unloadScript(QLatin1String(KWinSource::PluginName)); },
                                  Qt::BlockingQueuedConnection);
    }
    FakeKWinScripting *scripting = nullptr;

private:
    ServerThread m_thread;
};

class FakeGnomeExtension : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.tequrity.snowfall.Gnome")
public:
    using QObject::QObject;
    QString json;

public Q_SLOTS:
    QString GetWindows()
    {
        return json;
    }
Q_SIGNALS:
    void WindowsChanged(const QString &json);
};

// GNOME Shell with the companion extension on the private bus, in its own thread. Disabling the extension releases
// its name and object, enabling exports them again (same connection, like the real shell).
class FakeGnomeShell
{
public:
    FakeGnomeShell(const QString &address, const QString &caption)
        : m_thread([=, this](QObject *owner) {
            m_bus = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(address, QStringLiteral("fake-gnome-shell")));
            QObject::connect(owner, &QObject::destroyed, [] { QDBusConnection::disconnectFromBus(QStringLiteral("fake-gnome-shell")); });
            extension = new FakeGnomeExtension(owner);
            extension->json = shellJson(caption);
            enableNow();
        })
    {
    }
    void setEnabled(bool on, const QString &caption = {})
    {
        QMetaObject::invokeMethod(extension, [=, this] {
            if (on) {
                if (!caption.isEmpty()) {
                    extension->json = shellJson(caption);
                }
                enableNow();
            } else {
                m_bus->unregisterService(QLatin1String(GnomeSource::ServiceName));
                m_bus->unregisterObject(QLatin1String(GnomeSource::ObjectPath));
            }
        }, Qt::BlockingQueuedConnection);
    }
    FakeGnomeExtension *extension = nullptr;

private:
    void enableNow()
    {
        m_bus->registerObject(QLatin1String(GnomeSource::ObjectPath), extension, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
        m_bus->registerService(QLatin1String(GnomeSource::ServiceName));
    }
    std::unique_ptr<QDBusConnection> m_bus;
    ServerThread m_thread;
};

// A fake sway on `path` serving the recorded fixtures, with "float-two" renamed to `floating` (to tell instances apart).
std::unique_ptr<ServerThread> fakeSway(const QString &path, const QString &floating)
{
    return std::make_unique<ServerThread>([path, floating](QObject *owner) {
        QLocalServer::removeServer(path);
        auto *server = new QLocalServer(owner);
        server->listen(path);
        const QByteArray tree = fixture("sway-tree.json").replace("float-two", floating.toUtf8());
        QObject::connect(server, &QLocalServer::newConnection, server, [server, tree] {
            while (QLocalSocket *c = server->nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                QObject::connect(c, &QLocalSocket::readyRead, c, [c, buffer, tree] {
                    *buffer += c->readAll();
                    quint32 type = 0;
                    QByteArray payload;
                    while (I3Ipc::takeMessage(*buffer, &type, &payload)) {
                        c->write(I3Ipc::encode(type, type == I3Ipc::GetTree ? tree
                                                   : type == I3Ipc::GetWorkspaces ? fixture("sway-workspaces.json")
                                                   : type == I3Ipc::GetOutputs    ? fixture("sway-outputs.json")
                                                                                  : QByteArray("{\"success\":true}")));
                    }
                });
            }
        });
    });
}
} // namespace

class TestWindowSources : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    // shared JSON schema (KWin script, GNOME extension)
    void shellJsonReadsWindowsBottomToTopAndScreens();
    void shellJsonSkipsTheOverlayAndEmptyWindows();
    void shellJsonRejectsBrokenInput();
    void snapshotJsonRoundTrips();

    // sway
    void swayRecordedTreeGivesFramesWithTitleBars();
    void swayHidesOtherWorkspacesScratchpadAndHiddenTabs();
    void swayPutsFloatingAboveTilingAndFullscreenOnTop();
    void i3IpcFramesSplitAndJoin();
    void swaySourceReadsAFakeIpcServer();
    void swaySourceFailsWithoutSocket();
    void swaySourceReconnectsWhenTheServerRestarts();

    // hyprland
    void hyprlandOrdersByFloatingAndFocusHistory();
    void hyprlandScalesMonitorsAndSubtractsReserved();
    void hyprlandParsesARecordingOfHyprland057();
    void hyprlandShownWorkspacesIncludeSpecialAndPinned();
    void hyprlandOldBoolFullscreen();
    void hyprlandRelevantEvents();
    void hyprlandSourceReadsFakeSockets();
    void hyprlandSourceKeepsThePictureWhenHyprlandStopsAnswering();
    void hyprlandSourceFailsWithoutSocket();

    // x11
    void x11FrameIsClientPlusExtents();
    void x11GtkClientSideShadowsAreRemoved();
    void x11StackingActiveDesktopsAndStates();
    void x11TypesDecideNormalAndSkip();
    void x11SkipsOverlayWindows();
    void x11StrutsShrinkOnlyTheirMonitor();
    void x11PlainStrutAndWorkareaFallback();
    void x11FallsBackToClientListAndRootMonitor();
    void x11InvalidWithoutEwmh();
    void x11SourceFailsWithoutDisplay();

    // kwin
    void kwinScriptIsBuiltIn();
    void kwinScriptPlasma6();
    void kwinScriptPlasma5();
    void kwinSourceFailsWithoutBus();
    void kwinSourceReloadsItsScriptWhenKWinRestarts();
    void kwinSourceReloadsAnUnloadedScript();

    // gnome
    void gnomeExtensionMetadata();
    void gnomeExtensionWithMockedShell();
    void gnomeFixtureParses();
    void gnomeSourceFailsWithoutBus();
    void gnomeSourceDropsThePictureWhileTheExtensionIsOffAndRecovers();
    void gnomeInstallCopiesAndEnables();
    void gnomeInstallFallsBackToGsettings();
    void gnomeInstallReportsSwitchedOffExtensions();

    // none, detection, threading
    void noneSourceKnowsScreensOnly();
    void detectionOrder_data();
    void detectionOrder();
    void detectFallsThroughAndLogs();
    void detectAlwaysEndsWithNone();
    void supervisorSwitchesToTheSessionSourceOnceItIsUp();
    void supervisorKeepsAWorkingSource();
    void supervisorDoesNotRetryWithoutABetterSource();
    void snapshotIsSafeAcrossThreads();
    void unchangedPictureIsNotRepublished();
    void adaptivePollSpeedsUpWhileThingsMove();
};

// ================================================================================================ shared JSON

void TestWindowSources::shellJsonReadsWindowsBottomToTopAndScreens()
{
    const QByteArray json = R"({"windows":[
        {"id":"{6f1c-uuid}","x":10,"y":20,"w":300,"h":200,"appId":"konsole","caption":"a","normal":true,"minimized":false,
         "onCurrentDesktop":true,"fullscreen":false,"active":false},
        {"id":"42","x":50,"y":60,"w":400,"h":300,"appId":"dolphin","caption":"b","normal":false,"minimized":true,
         "onCurrentDesktop":false,"fullscreen":true,"active":true}],
       "screens":[{"x":0,"y":0,"w":1920,"h":1080,"available":{"x":0,"y":0,"w":1920,"h":1036}}]})";
    const DesktopSnapshot s = parseShellJson(json);
    QVERIFY(s.valid);
    QCOMPARE(s.bottomToTop.size(), 2u);
    const RawWindow &a = s.bottomToTop[0], &b = s.bottomToTop[1];
    QCOMPARE(a.caption, QStringLiteral("a"));
    QCOMPARE(a.rect, rect(10, 20, 300, 200));
    QCOMPARE(a.appId, QStringLiteral("konsole"));
    QVERIFY(a.normal && !a.minimized && a.onCurrentDesktop && !a.fullscreen && !a.active);
    QCOMPARE(a.id, hashId(QStringLiteral("{6f1c-uuid}")));
    QCOMPARE(b.id, 42u);
    QVERIFY(!b.normal && b.minimized && !b.onCurrentDesktop && b.fullscreen && b.active);
    QCOMPARE(s.screens.size(), 1u);
    QCOMPARE(s.screens[0].geometry, rect(0, 0, 1920, 1080));
    QCOMPARE(s.screens[0].available, rect(0, 0, 1920, 1036));
}

void TestWindowSources::shellJsonSkipsTheOverlayAndEmptyWindows()
{
    const QByteArray json = R"({"windows":[
        {"id":"1","x":0,"y":0,"w":1920,"h":1080,"appId":"snowfall-overlay","caption":"overlay"},
        {"id":"2","x":0,"y":0,"w":0,"h":100,"appId":"x","caption":"empty"},
        {"id":"3","x":0,"y":0,"w":100,"h":100,"appId":"x","caption":"kept"}],
       "screens":[{"x":0,"y":0,"w":800,"h":600}]})";
    const DesktopSnapshot s = parseShellJson(json);
    QCOMPARE(s.bottomToTop.size(), 1u);
    QCOMPARE(s.bottomToTop[0].caption, QStringLiteral("kept"));
    QCOMPARE(s.screens[0].available, s.screens[0].geometry); // no "available": the whole screen
}

void TestWindowSources::shellJsonRejectsBrokenInput()
{
    QString error;
    QVERIFY(!parseShellJson("{not json", &error).valid);
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(!parseShellJson(R"({"windows":[]})", &error).valid); // no screens: not a complete picture
    QVERIFY(!error.isEmpty());
}

void TestWindowSources::snapshotJsonRoundTrips()
{
    const DesktopSnapshot s = parseShellJson(fixture("gnome-windows.json"));
    const DesktopSnapshot back = parseShellJson(snapshotToJson(s));
    QCOMPARE(back.bottomToTop.size(), s.bottomToTop.size());
    for (size_t i = 0; i < s.bottomToTop.size(); ++i) {
        QCOMPARE(back.bottomToTop[i].id, s.bottomToTop[i].id);
        QCOMPARE(back.bottomToTop[i].rect, s.bottomToTop[i].rect);
        QCOMPARE(back.bottomToTop[i].active, s.bottomToTop[i].active);
    }
    QCOMPARE(back.screens.size(), s.screens.size());
}

// ================================================================================================ sway

void TestWindowSources::swayRecordedTreeGivesFramesWithTitleBars()
{
    // Recorded from sway 1.10 (headless, tests/sources/sway.sh with RECORD_FIXTURES=1): a tiled foot, a floating
    // foot resized to 400x300 at 700,100, 30 px bottom gap, border normal 2.
    const DesktopSnapshot s = parseSway(QJsonDocument::fromJson(fixture("sway-tree.json")).object(),
                                        QJsonDocument::fromJson(fixture("sway-workspaces.json")).array(),
                                        QJsonDocument::fromJson(fixture("sway-outputs.json")).array());
    QVERIFY(s.valid);
    QCOMPARE(s.screens.size(), 1u);
    QCOMPARE(s.screens[0].geometry, rect(0, 0, 1280, 800));
    QCOMPARE(s.screens[0].available, rect(0, 0, 1280, 770));
    const RawWindow *tiled = byCaption(s, QStringLiteral("tiled-one"));
    const RawWindow *floating = byCaption(s, QStringLiteral("float-two"));
    QVERIFY(tiled && floating);
    QCOMPARE(tiled->rect, rect(0, 0, 1280, 770));
    QCOMPARE(floating->rect, rect(700, 100, 400, 300));
    QCOMPARE(floating->appId, QStringLiteral("float"));
    QVERIFY(indexOf(s, QStringLiteral("tiled-one")) < indexOf(s, QStringLiteral("float-two")));
    QVERIFY(tiled->onCurrentDesktop && floating->onCurrentDesktop);
    QVERIFY(floating->active != tiled->active);
}

namespace
{
QJsonObject leaf(int id, const char *name, Rect r, QJsonObject extra = {})
{
    QJsonObject o{{QStringLiteral("id"), id},
                  {QStringLiteral("type"), QStringLiteral("con")},
                  {QStringLiteral("name"), QLatin1String(name)},
                  {QStringLiteral("app_id"), QLatin1String(name)},
                  {QStringLiteral("pid"), 100 + id},
                  {QStringLiteral("border"), QStringLiteral("none")},
                  {QStringLiteral("rect"), QJsonObject{{QStringLiteral("x"), r.x}, {QStringLiteral("y"), r.y},
                                                       {QStringLiteral("width"), r.w}, {QStringLiteral("height"), r.h}}},
                  {QStringLiteral("nodes"), QJsonArray()},
                  {QStringLiteral("floating_nodes"), QJsonArray()}};
    for (auto it = extra.begin(); it != extra.end(); ++it) {
        o.insert(it.key(), it.value());
    }
    return o;
}

QJsonObject workspace(const char *name, QJsonArray nodes, QJsonArray floating = {})
{
    return {{QStringLiteral("type"), QStringLiteral("workspace")}, {QStringLiteral("name"), QLatin1String(name)},
            {QStringLiteral("nodes"), nodes}, {QStringLiteral("floating_nodes"), floating}};
}

QJsonObject swayRoot(QJsonArray workspaces)
{
    QJsonObject output{{QStringLiteral("type"), QStringLiteral("output")}, {QStringLiteral("name"), QStringLiteral("HEADLESS-1")},
                       {QStringLiteral("nodes"), workspaces}};
    return {{QStringLiteral("type"), QStringLiteral("root")}, {QStringLiteral("nodes"), QJsonArray{output}}};
}

QJsonArray swayOutputs()
{
    return QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("HEADLESS-1")}, {QStringLiteral("active"), true},
                                  {QStringLiteral("rect"), QJsonObject{{QStringLiteral("x"), 0}, {QStringLiteral("y"), 0},
                                                                       {QStringLiteral("width"), 1920}, {QStringLiteral("height"), 1080}}}}};
}

QJsonArray swayWorkspaces(const char *visible)
{
    return QJsonArray{QJsonObject{{QStringLiteral("name"), QLatin1String(visible)}, {QStringLiteral("visible"), true},
                                  {QStringLiteral("output"), QStringLiteral("HEADLESS-1")},
                                  {QStringLiteral("rect"), QJsonObject{{QStringLiteral("x"), 0}, {QStringLiteral("y"), 30},
                                                                       {QStringLiteral("width"), 1920}, {QStringLiteral("height"), 1050}}}}};
}
} // namespace

void TestWindowSources::swayHidesOtherWorkspacesScratchpadAndHiddenTabs()
{
    QJsonObject tabbed{{QStringLiteral("type"), QStringLiteral("con")}, {QStringLiteral("layout"), QStringLiteral("tabbed")},
                       {QStringLiteral("nodes"), QJsonArray{leaf(3, "tab-shown", rect(0, 30, 960, 1050), {{QStringLiteral("visible"), true}}),
                                                            leaf(4, "tab-hidden", rect(0, 30, 960, 1050), {{QStringLiteral("visible"), false}})}},
                       {QStringLiteral("floating_nodes"), QJsonArray()}};
    const QJsonObject tree = swayRoot({workspace("1", {tabbed}),
                                       workspace("2", {leaf(5, "elsewhere", rect(0, 30, 1920, 1050))}),
                                       workspace("__i3_scratch", {}, {leaf(6, "scratch", rect(100, 100, 400, 300))})});
    const DesktopSnapshot s = parseSway(tree, swayWorkspaces("1"), swayOutputs());
    QCOMPARE(s.screens[0].available, rect(0, 30, 1920, 1050));
    QVERIFY(byCaption(s, QStringLiteral("tab-shown"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("tab-hidden"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("elsewhere"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("scratch"))->onCurrentDesktop);
}

void TestWindowSources::swayPutsFloatingAboveTilingAndFullscreenOnTop()
{
    const QJsonObject tree = swayRoot({workspace("1",
                                                 {leaf(1, "full", rect(0, 0, 1920, 1080), {{QStringLiteral("fullscreen_mode"), 1}}),
                                                  leaf(2, "tiled", rect(960, 30, 960, 1050), {{QStringLiteral("focused"), true}})},
                                                 {leaf(3, "float-low", rect(100, 100, 300, 200)),
                                                  leaf(4, "float-high", rect(150, 150, 300, 200), {{QStringLiteral("border"), QStringLiteral("normal")},
                                                                                                  {QStringLiteral("deco_rect"), QJsonObject{{QStringLiteral("x"), 0}, {QStringLiteral("y"), 0}, {QStringLiteral("width"), 300}, {QStringLiteral("height"), 24}}}}),
                                                  leaf(5, "snowfall", rect(0, 0, 1920, 1080), {{QStringLiteral("app_id"), QStringLiteral("snowfall-overlay")}})})});
    const DesktopSnapshot s = parseSway(tree, swayWorkspaces("1"), swayOutputs());
    QStringList order;
    for (const RawWindow &w : s.bottomToTop) {
        order << w.caption;
    }
    QCOMPARE(order, (QStringList{QStringLiteral("tiled"), QStringLiteral("float-low"), QStringLiteral("float-high"), QStringLiteral("full")}));
    QVERIFY(byCaption(s, QStringLiteral("full"))->fullscreen);
    QVERIFY(byCaption(s, QStringLiteral("tiled"))->active);
    QCOMPARE(byCaption(s, QStringLiteral("float-high"))->rect, rect(150, 126, 300, 224)); // title bar above rect
}

void TestWindowSources::i3IpcFramesSplitAndJoin()
{
    QByteArray stream = I3Ipc::encode(4, "{\"a\":1}") + I3Ipc::encode(0x80000003u, "[]");
    QByteArray partial = stream.left(10);
    quint32 type = 0;
    QByteArray payload;
    QVERIFY(!I3Ipc::takeMessage(partial, &type, &payload)); // incomplete header: wait
    QVERIFY(I3Ipc::takeMessage(stream, &type, &payload));
    QCOMPARE(type, 4u);
    QCOMPARE(payload, QByteArray("{\"a\":1}"));
    QVERIFY(I3Ipc::takeMessage(stream, &type, &payload));
    QCOMPARE(type, 0x80000003u);
    QVERIFY(stream.isEmpty());
    QByteArray garbage("not-ipc-at-all!!");
    QVERIFY(!I3Ipc::takeMessage(garbage, &type, &payload));
    QVERIFY(garbage.isEmpty()); // a corrupt stream is dropped, not parsed forever
}

void TestWindowSources::swaySourceReadsAFakeIpcServer()
{
    // The fake sway runs in its own thread: the source talks to it with blocking calls, like to the real one.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("sway.sock"));
    ServerThread sway([path](QObject *owner) {
        auto *server = new QLocalServer(owner);
        server->listen(path);
        QObject::connect(server, &QLocalServer::newConnection, server, [server] {
            while (QLocalSocket *c = server->nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                QObject::connect(c, &QLocalSocket::readyRead, c, [c, buffer] {
                    *buffer += c->readAll();
                    quint32 type = 0;
                    QByteArray payload;
                    while (I3Ipc::takeMessage(*buffer, &type, &payload)) {
                        const char *name = type == I3Ipc::GetTree ? "sway-tree.json"
                            : type == I3Ipc::GetWorkspaces        ? "sway-workspaces.json"
                            : type == I3Ipc::GetOutputs           ? "sway-outputs.json"
                                                                  : nullptr;
                        c->write(I3Ipc::encode(type, name ? fixture(name) : QByteArray("{\"success\":true}")));
                        if (type == I3Ipc::Subscribe) {
                            c->write(I3Ipc::encode(0x80000003u, "{\"change\":\"focus\"}")); // an event right away
                        }
                    }
                });
            }
        });
    });
    SwaySource source(path);
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    QVERIFY(byCaption(source.snapshot(), QStringLiteral("float-two")));
    QCOMPARE(source.snapshot().screens.size(), 1u);
}

void TestWindowSources::swaySourceFailsWithoutSocket()
{
    SwaySource source(QStringLiteral("/nonexistent/sway-ipc.sock"));
    QString error;
    QVERIFY(!source.start(&error));
    QVERIFY(error.contains(QLatin1String("cannot connect")));
}

void TestWindowSources::swaySourceReconnectsWhenTheServerRestarts()
{
    // i3 restarts in place on the same socket (`i3-msg restart`); every client connection is dropped meanwhile.
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("ipc.sock"));
    auto server = fakeSway(path, QStringLiteral("before-restart"));
    SwaySource source(path);
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    QVERIFY(byCaption(source.snapshot(), QStringLiteral("before-restart")));
    server.reset(); // the old instance is gone with all its connections
    QTest::qWait(300);
    QVERIFY2(byCaption(source.snapshot(), QStringLiteral("before-restart")), "the last picture stays while it is away");
    server = fakeSway(path, QStringLiteral("after-restart"));
    QTRY_VERIFY_WITH_TIMEOUT(byCaption(source.snapshot(), QStringLiteral("after-restart")), 5000);
}

// ================================================================================================ hyprland

namespace
{
DesktopSnapshot hyprFixture()
{
    return parseHyprland(QJsonDocument::fromJson(fixture("hyprland-clients.json")).array(),
                         QJsonDocument::fromJson(fixture("hyprland-monitors.json")).array(),
                         QJsonDocument::fromJson(fixture("hyprland-activewindow.json")).object());
}
} // namespace

void TestWindowSources::hyprlandOrdersByFloatingAndFocusHistory()
{
    const DesktopSnapshot s = hyprFixture();
    QVERIFY(s.valid);
    QStringList order;
    for (const RawWindow &w : s.bottomToTop) {
        order << w.caption;
    }
    // tiled (older focus lower): grouped tab (5), workspace 2 (4), browser (2), editor (1);
    // floating: volume (6), calculator (0); fullscreen: video. The overlay is not listed.
    QCOMPARE(order, (QStringList{QStringLiteral("grouped tab behind"), QStringLiteral("files on workspace 2"),
                                 QStringLiteral("browser"), QStringLiteral("editor"),
                                 QStringLiteral("volume on the shown special workspace"), QStringLiteral("calculator"),
                                 QStringLiteral("video")}));
    const RawWindow *calc = byCaption(s, QStringLiteral("calculator"));
    QVERIFY(calc->active);
    QCOMPARE(calc->id, 0x5581a5c01230ULL);
    QCOMPARE(calc->rect, rect(800, 300, 900, 600));
    QCOMPARE(calc->appId, QStringLiteral("org.gnome.Calculator"));
    QVERIFY(byCaption(s, QStringLiteral("video"))->fullscreen);
    QVERIFY(!byCaption(s, QStringLiteral("editor"))->active);
}

void TestWindowSources::hyprlandScalesMonitorsAndSubtractsReserved()
{
    const DesktopSnapshot s = hyprFixture();
    QCOMPARE(s.screens.size(), 2u);
    QCOMPARE(s.screens[0].geometry, rect(0, 0, 2560, 1440));
    QCOMPARE(s.screens[0].available, rect(0, 30, 2560, 1410)); // waybar at the top
    QCOMPARE(s.screens[1].geometry, rect(2560, 0, 2560, 1440)); // 3840x2160 at scale 1.5
    QCOMPARE(s.screens[1].available, s.screens[1].geometry);
}

// Recorded from Hyprland 0.57.2 by RECORD_FIXTURES=1 tests/sources/container.sh hyprland: monitors at 100 %, 125 % and
// 150 % (one at a negative offset), 30 px reserved at the bottom of Virtual-1, no active window (focus on workspace 1
// after a fullscreen toggle).
void TestWindowSources::hyprlandParsesARecordingOfHyprland057()
{
    const DesktopSnapshot s = parseHyprland(QJsonDocument::fromJson(fixture("hyprland-live-clients.json")).array(),
                                            QJsonDocument::fromJson(fixture("hyprland-live-monitors.json")).array(),
                                            QJsonDocument::fromJson(fixture("hyprland-live-activewindow.json")).object());
    QVERIFY(s.valid);
    QCOMPARE(s.screens.size(), 3u);
    QCOMPARE(s.screens[0].geometry, rect(0, 0, 1280, 800));
    QCOMPARE(s.screens[0].available, rect(0, 0, 1280, 770));
    QCOMPARE(s.screens[1].geometry, rect(1280, 160, 1024, 640)); // 1280x800 at 125 %
    QCOMPARE(s.screens[2].geometry, rect(-800, -600, 800, 600)); // 1200x900 at 150 %
    QCOMPARE(s.screens[2].available, s.screens[2].geometry);
    QStringList order;
    for (const RawWindow &w : s.bottomToTop) {
        order << w.caption;
        QVERIFY(w.normal && w.onCurrentDesktop && !w.fullscreen);
    }
    QCOMPARE(order.size(), 3);
    QCOMPARE(order.first(), QStringLiteral("tiled-one")); // floating windows above the tiled one
    QCOMPARE(byCaption(s, QStringLiteral("tiled-one"))->rect, rect(2, 2, 1276, 766));
    QCOMPARE(byCaption(s, QStringLiteral("float-two"))->rect, rect(700, 100, 400, 300));
    QCOMPARE(byCaption(s, QStringLiteral("second-three"))->rect, rect(1380, 260, 300, 200));
    QVERIFY(byCaption(s, QStringLiteral("tiled-one"))->active); // no active window: focusHistoryID 0
    QVERIFY(!byCaption(s, QStringLiteral("float-two"))->active);
}

void TestWindowSources::hyprlandShownWorkspacesIncludeSpecialAndPinned()
{
    const DesktopSnapshot s = hyprFixture();
    QVERIFY(byCaption(s, QStringLiteral("editor"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("video"))->onCurrentDesktop);          // workspace 4 shown on HDMI-A-1
    QVERIFY(byCaption(s, QStringLiteral("volume on the shown special workspace"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("files on workspace 2"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("grouped tab behind"))->onCurrentDesktop); // hidden group member
}

void TestWindowSources::hyprlandOldBoolFullscreen()
{
    const QJsonArray monitors = QJsonDocument::fromJson(fixture("hyprland-monitors.json")).array();
    auto client = [](const char *title, bool fs, int mode) {
        return QJsonObject{{QStringLiteral("address"), QStringLiteral("0x1")}, {QStringLiteral("title"), QLatin1String(title)},
                           {QStringLiteral("at"), QJsonArray{0, 0}}, {QStringLiteral("size"), QJsonArray{100, 100}},
                           {QStringLiteral("workspace"), QJsonObject{{QStringLiteral("id"), 1}}},
                           {QStringLiteral("fullscreen"), fs}, {QStringLiteral("fullscreenMode"), mode}};
    };
    const DesktopSnapshot s = parseHyprland({client("fs", true, 0), client("max", true, 1), client("plain", false, 0)}, monitors, {});
    QVERIFY(byCaption(s, QStringLiteral("fs"))->fullscreen);
    QVERIFY(!byCaption(s, QStringLiteral("max"))->fullscreen); // maximized is not fullscreen
    QVERIFY(!byCaption(s, QStringLiteral("plain"))->fullscreen);
}

void TestWindowSources::hyprlandRelevantEvents()
{
    QVERIFY(HyprlandSource::isRelevantEvent("openwindow>>5581a5b2c8e0,1,kitty,kitty"));
    QVERIFY(HyprlandSource::isRelevantEvent("activewindowv2>>5581a5b2c8e0"));
    QVERIFY(HyprlandSource::isRelevantEvent("workspacev2>>2,2"));
    QVERIFY(HyprlandSource::isRelevantEvent("monitoradded>>HDMI-A-1"));
    QVERIFY(!HyprlandSource::isRelevantEvent("windowtitle>>5581a5b2c8e0"));
    QVERIFY(!HyprlandSource::isRelevantEvent("windowtitlev2>>5581a5b2c8e0,~"));
    QVERIFY(!HyprlandSource::isRelevantEvent("activelayout>>keyboard,English (US)"));
    QVERIFY(!HyprlandSource::isRelevantEvent(""));
}

void TestWindowSources::hyprlandSourceReadsFakeSockets()
{
    QTemporaryDir dir;
    QMutex mutex;
    QByteArray clients = fixture("hyprland-clients.json");
    QList<QLocalSocket *> eventClients; // owned by the server thread
    QAtomicInt connectedEventClients;
    ServerThread hyprland([&](QObject *owner) {
        auto *requests = new QLocalServer(owner);
        auto *events = new QLocalServer(owner);
        requests->listen(dir.filePath(QStringLiteral(".socket.sock")));
        events->listen(dir.filePath(QStringLiteral(".socket2.sock")));
        QObject::connect(requests, &QLocalServer::newConnection, requests, [&, requests] {
            while (QLocalSocket *c = requests->nextPendingConnection()) {
                QObject::connect(c, &QLocalSocket::readyRead, c, [&, c] {
                    const QByteArray cmd = c->readAll();
                    QMutexLocker lock(&mutex);
                    c->write(cmd == "j/clients" ? clients
                                 : cmd == "j/monitors" ? fixture("hyprland-monitors.json")
                                                       : fixture("hyprland-activewindow.json"));
                    c->disconnectFromServer(); // one request per connection, like Hyprland
                });
            }
        });
        QObject::connect(events, &QLocalServer::newConnection, events, [&, events] {
            while (QLocalSocket *c = events->nextPendingConnection()) {
                eventClients << c;
                connectedEventClients.ref();
            }
        });
    });

    HyprlandSource source(dir.path());
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    QCOMPARE(source.snapshot().bottomToTop.size(), 7u);
    QTRY_COMPARE(connectedEventClients.loadRelaxed(), 1);

    // The calculator closes: the next picture (after the event, or the poll at the latest) no longer has it.
    {
        QMutexLocker lock(&mutex);
        QJsonArray list = QJsonDocument::fromJson(clients).array();
        list.removeAt(1);
        clients = QJsonDocument(list).toJson();
    }
    QMetaObject::invokeMethod(hyprland.context(), [&] {
        eventClients[0]->write("closewindow>>5581a5c01230\n");
        eventClients[0]->flush();
    });
    QTRY_VERIFY_WITH_TIMEOUT(!byCaption(source.snapshot(), QStringLiteral("calculator")), 1000);
    QCOMPARE(source.snapshot().bottomToTop.size(), 6u);
}

void TestWindowSources::hyprlandSourceKeepsThePictureWhenHyprlandStopsAnswering()
{
    QTemporaryDir dir;
    QAtomicInt answer = 1;
    ServerThread hyprland([&](QObject *owner) {
        auto *requests = new QLocalServer(owner);
        auto *events = new QLocalServer(owner);
        requests->listen(dir.filePath(QStringLiteral(".socket.sock")));
        events->listen(dir.filePath(QStringLiteral(".socket2.sock")));
        QObject::connect(requests, &QLocalServer::newConnection, requests, [&, requests] {
            while (QLocalSocket *c = requests->nextPendingConnection()) {
                QObject::connect(c, &QLocalSocket::readyRead, c, [&, c] {
                    const QByteArray cmd = c->readAll();
                    if (answer.loadRelaxed()) {
                        c->write(cmd == "j/clients" ? fixture("hyprland-clients.json")
                                     : cmd == "j/monitors" ? fixture("hyprland-monitors.json")
                                                           : fixture("hyprland-activewindow.json"));
                    }
                    c->disconnectFromServer(); // hung up without an answer
                });
            }
        });
    });
    HyprlandSource source(dir.path());
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    const int generation = source.generation();
    answer = 0;
    QTest::qWait(600); // several polls with empty answers
    QVERIFY(source.snapshot().valid);
    QCOMPARE(source.snapshot().bottomToTop.size(), 7u);
    QCOMPARE(source.generation(), generation);
}
void TestWindowSources::hyprlandSourceFailsWithoutSocket()
{
    HyprlandSource source(QStringLiteral("/nonexistent/hypr"));
    QString error;
    QVERIFY(!source.start(&error));
    QVERIFY(error.contains(QLatin1String(".socket2.sock")));
}

// ================================================================================================ x11

void TestWindowSources::x11FrameIsClientPlusExtents()
{
    FakeX x = twoMonitorDesktop();
    x.stacking({10, 11});
    const DesktopSnapshot s = buildX11Snapshot(x);
    QVERIFY(s.valid);
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->rect, rect(100, 100, 810, 634));
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->appId, QStringLiteral("XTerm"));
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->id, 10u);
}

void TestWindowSources::x11GtkClientSideShadowsAreRemoved()
{
    FakeX x = twoMonitorDesktop();
    auto &gtk = x.client(12, "gtk app", rect(200, 200, 1048, 748), "org.gnome.TextEditor");
    gtk.cards["_GTK_FRAME_EXTENTS"] = {24, 24, 20, 28}; // left, right, top, bottom shadows drawn by the app
    x.stacking({10, 11, 12});
    const DesktopSnapshot s = buildX11Snapshot(x);
    QCOMPARE(byCaption(s, QStringLiteral("gtk app"))->rect, rect(224, 220, 1000, 700));
    QCOMPARE(byCaption(s, QStringLiteral("gtk app"))->appId, QStringLiteral("org.gnome.TextEditor"));
}

void TestWindowSources::x11StackingActiveDesktopsAndStates()
{
    FakeX x = twoMonitorDesktop();
    x.client(12, "other desktop", rect(0, 0, 300, 300)).cards["_NET_WM_DESKTOP"] = {1};
    x.client(13, "sticky", rect(0, 0, 300, 300)).cards["_NET_WM_DESKTOP"] = {0xFFFFFFFF};
    x.client(14, "sticky state", rect(0, 0, 300, 300)).atoms["_NET_WM_STATE"] = {"_NET_WM_STATE_STICKY"};
    x.wins[14].cards["_NET_WM_DESKTOP"] = {3};
    x.client(15, "minimized", rect(0, 0, 300, 300)).atoms["_NET_WM_STATE"] = {"_NET_WM_STATE_HIDDEN"};
    x.client(16, "fullscreen", rect(1920, 0, 1920, 1080)).atoms["_NET_WM_STATE"] = {"_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_ABOVE"};
    x.client(17, "gone", rect(0, 0, 300, 300)).alive = false; // destroyed between the list and the query
    x.stacking({11, 12, 13, 14, 15, 16, 17, 10});
    const DesktopSnapshot s = buildX11Snapshot(x);
    QCOMPARE(s.bottomToTop.size(), 7u);
    QCOMPARE(s.bottomToTop.front().caption, QStringLiteral("browser"));
    QCOMPARE(s.bottomToTop.back().caption, QStringLiteral("editor"));
    QVERIFY(byCaption(s, QStringLiteral("browser"))->active);
    QVERIFY(!byCaption(s, QStringLiteral("editor"))->active);
    QVERIFY(!byCaption(s, QStringLiteral("other desktop"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("sticky"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("sticky state"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("minimized"))->minimized);
    QVERIFY(byCaption(s, QStringLiteral("fullscreen"))->fullscreen);
    QVERIFY(!byCaption(s, QStringLiteral("gone")));
}

void TestWindowSources::x11TypesDecideNormalAndSkip()
{
    FakeX x = twoMonitorDesktop();
    x.client(20, "dialog", rect(0, 0, 300, 200)).atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_DIALOG"};
    x.client(21, "utility", rect(0, 0, 300, 200)).atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_UTILITY"};
    x.client(22, "kde override", rect(0, 0, 300, 200)).atoms["_NET_WM_WINDOW_TYPE"] = {"_KDE_NET_WM_WINDOW_TYPE_OVERRIDE", "_NET_WM_WINDOW_TYPE_NORMAL"};
    x.client(23, "untyped", rect(0, 0, 300, 200)).atoms.erase("_NET_WM_WINDOW_TYPE");
    x.client(24, "desktop", rect(0, 0, 3840, 1080)).atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_DESKTOP"};
    x.client(25, "panel", rect(0, 1040, 1920, 40)).atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_DOCK"};
    x.stacking({24, 20, 21, 22, 23, 25});
    const DesktopSnapshot s = buildX11Snapshot(x);
    QVERIFY(byCaption(s, QStringLiteral("dialog"))->normal);
    QVERIFY(!byCaption(s, QStringLiteral("utility"))->normal);
    QVERIFY(byCaption(s, QStringLiteral("kde override"))->normal); // unknown vendor type skipped, NORMAL decides
    QVERIFY(byCaption(s, QStringLiteral("untyped"))->normal);
    QVERIFY(!byCaption(s, QStringLiteral("desktop")));
    QVERIFY(!byCaption(s, QStringLiteral("panel")));
}

void TestWindowSources::x11SkipsOverlayWindows()
{
    FakeX x = twoMonitorDesktop();
    x.client(30, "by class", rect(0, 0, 1920, 1080), "snowfall-overlay");
    x.client(31, "by property", rect(0, 0, 1920, 1080)).cards["_SNOWFALL_OVERLAY"] = {1};
    x.stacking({10, 11, 30, 31});
    const DesktopSnapshot s = buildX11Snapshot(x);
    QCOMPARE(s.bottomToTop.size(), 2u);
}

void TestWindowSources::x11StrutsShrinkOnlyTheirMonitor()
{
    FakeX x = twoMonitorDesktop();
    // A bottom panel on the left monitor only (x 0..1919), 40 px; a left dock on the left monitor, 60 px, y 0..1079.
    x.client(40, "bottom panel", rect(0, 1040, 1920, 40)).atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_DOCK"};
    x.wins[40].cards["_NET_WM_STRUT_PARTIAL"] = {0, 0, 0, 40, 0, 0, 0, 0, 0, 0, 0, 1919};
    x.client(41, "left dock", rect(0, 0, 60, 1040)).atoms["_NET_WM_WINDOW_TYPE"] = {"_NET_WM_WINDOW_TYPE_DOCK"};
    x.wins[41].cards["_NET_WM_STRUT_PARTIAL"] = {60, 0, 0, 0, 0, 1079, 0, 0, 0, 0, 0, 0};
    // A top bar on the right monitor (x 1920..3839), 28 px; and a strut on another desktop that must not count.
    x.client(42, "top bar", rect(1920, 0, 1920, 28)).cards["_NET_WM_STRUT_PARTIAL"] = {0, 0, 28, 0, 0, 0, 0, 0, 1920, 3839, 0, 0};
    x.client(43, "hidden panel", rect(0, 0, 100, 100)).cards["_NET_WM_STRUT_PARTIAL"] = {0, 0, 0, 200, 0, 0, 0, 0, 0, 0, 0, 3839};
    x.wins[43].cards["_NET_WM_DESKTOP"] = {2};
    x.wins[1].cards["_NET_WORKAREA"] = {0, 0, 10, 10}; // ignored when struts are known
    x.stacking({40, 41, 42, 43, 10, 11});
    const DesktopSnapshot s = buildX11Snapshot(x);
    QCOMPARE(s.screens.size(), 2u);
    QCOMPARE(s.screens[0].available, rect(60, 0, 1860, 1040));
    QCOMPARE(s.screens[1].available, rect(1920, 28, 1920, 1052));
}

void TestWindowSources::x11PlainStrutAndWorkareaFallback()
{
    {
        FakeX x = twoMonitorDesktop();
        x.rootGeometry = rect(0, 0, 1920, 1080);
        x.mons = {};
        x.client(40, "old panel", rect(0, 1050, 1920, 30)).cards["_NET_WM_STRUT"] = {0, 0, 0, 30};
        x.stacking({40, 10});
        const DesktopSnapshot s = buildX11Snapshot(x);
        QCOMPARE(s.screens.size(), 1u);
        QCOMPARE(s.screens[0].available, rect(0, 0, 1920, 1050));
    }
    {
        FakeX x = twoMonitorDesktop();
        x.wins[1].cards["_NET_CURRENT_DESKTOP"] = {1};
        // The WM's union work area per desktop (desktop 1: a 32 px top bar across both monitors).
        x.wins[1].cards["_NET_WORKAREA"] = {0, 0, 3840, 1080, 0, 32, 3840, 1048};
        x.stacking({10, 11});
        const DesktopSnapshot s = buildX11Snapshot(x);
        QCOMPARE(s.screens[0].available, rect(0, 32, 1920, 1048));
        QCOMPARE(s.screens[1].available, rect(1920, 32, 1920, 1048));
    }
}

void TestWindowSources::x11FallsBackToClientListAndRootMonitor()
{
    FakeX x = twoMonitorDesktop();
    x.mons = {};
    x.wins[1].cards["_NET_CLIENT_LIST"] = {11, 10};
    const DesktopSnapshot s = buildX11Snapshot(x);
    QVERIFY(s.valid);
    QCOMPARE(s.bottomToTop.size(), 2u);
    QCOMPARE(s.bottomToTop[0].caption, QStringLiteral("browser"));
    QCOMPARE(s.screens.size(), 1u);
    QCOMPARE(s.screens[0].geometry, rect(0, 0, 3840, 1080));
}

void TestWindowSources::x11InvalidWithoutEwmh()
{
    FakeX x;
    x.mons = {rect(0, 0, 800, 600)};
    QVERIFY(!buildX11Snapshot(x).valid);
}

void TestWindowSources::x11SourceFailsWithoutDisplay()
{
    X11Source source(QStringLiteral(":987654"));
    QString error;
    QVERIFY(!source.start(&error));
    QVERIFY(!error.isEmpty());
}

// ================================================================================================ kwin

void TestWindowSources::kwinScriptIsBuiltIn()
{
    const QByteArray script = KWinSource::scriptSource();
    QVERIFY(script.contains("callDBus"));
    QVERIFY(script.contains(KWinSource::ServiceName));
}

void TestWindowSources::kwinScriptPlasma6()
{
    QJSEngine js;
    QVERIFY(evaluate(js, QLatin1String(JsSignal)).isEmpty());
    const QString mock = QStringLiteral(R"(
var KWin = { MaximizeArea: 2, ScreenArea: 7 };
var d1 = { id: "desk-1" }, d2 = { id: "desk-2" };
function W(caption, x, y, w, h, extra) {
    var o = { caption: caption, internalId: "{" + caption + "-uuid}", resourceClass: caption + "-app",
              frameGeometry: { x: x, y: y, width: w, height: h }, normalWindow: true, dialog: false, specialWindow: false,
              minimized: false, fullScreen: false, onAllDesktops: false, desktops: [d1], activities: [],
              frameGeometryChanged: new Signal(), minimizedChanged: new Signal(), desktopsChanged: new Signal() };
    for (var k in extra) o[k] = extra[k];
    return o;
}
var wallpaper = W("wallpaper", 0, 0, 1920, 1080, { desktopWindow: true, normalWindow: false });
var panel = W("panel", 0, 1036, 1920, 44, { dock: true, normalWindow: false });
var editor = W("editor", 100, 100, 800, 600, {});
var dialog = W("dialog", 300, 300, 400, 200, { normalWindow: false, dialog: true });
var elsewhere = W("elsewhere", 0, 0, 500, 500, { desktops: [d2] });
var everywhere = W("everywhere", 0, 0, 500, 500, { onAllDesktops: true, desktops: [] });
var notification = W("notification", 1500, 900, 300, 100, { normalWindow: false, specialWindow: true });
var otherActivity = W("other activity", 0, 0, 500, 500, { activities: ["act-2"] });
var workspace = {
    stackingOrder: [wallpaper, editor, elsewhere, everywhere, otherActivity, dialog, panel, notification],
    windowList: function () { return this.stackingOrder; },
    activeWindow: null, currentDesktop: d1, currentActivity: "act-1",
    screens: [{ name: "DP-1", geometry: { x: 0, y: 0, width: 1920, height: 1080 } }],
    clientArea: function (option, output, desktop) {
        if (option !== 2 || output.name !== "DP-1" || desktop !== d1) throw new Error("bad clientArea call");
        return { x: 0, y: 0, width: 1920, height: 1036 };
    },
    windowAdded: new Signal(), windowRemoved: new Signal(), windowActivated: new Signal(),
    currentDesktopChanged: new Signal(), screensChanged: new Signal()
};
workspace.activeWindow = dialog;
)");
    QCOMPARE(evaluate(js, mock), QString());
    QCOMPARE(evaluate(js, QString::fromUtf8(KWinSource::scriptSource()), QStringLiteral("kwin-windows.js")), QString());

    QString target;
    DesktopSnapshot s = lastSent(js, &target);
    QCOMPARE(target, QStringLiteral("org.tequrity.snowfall.Windows /Windows org.tequrity.snowfall.Windows update"));
    QVERIFY(s.valid);
    QStringList order;
    for (const RawWindow &w : s.bottomToTop) {
        order << w.caption;
    }
    QCOMPARE(order, (QStringList{QStringLiteral("editor"), QStringLiteral("elsewhere"), QStringLiteral("everywhere"),
                                 QStringLiteral("other activity"), QStringLiteral("dialog"), QStringLiteral("notification")}));
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->rect, rect(100, 100, 800, 600));
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->appId, QStringLiteral("editor-app"));
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->id, hashId(QStringLiteral("{editor-uuid}")));
    QVERIFY(byCaption(s, QStringLiteral("dialog"))->normal);
    QVERIFY(byCaption(s, QStringLiteral("dialog"))->active);
    QVERIFY(!byCaption(s, QStringLiteral("notification"))->normal);
    QVERIFY(!byCaption(s, QStringLiteral("elsewhere"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("everywhere"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("other activity"))->onCurrentDesktop);
    QCOMPARE(s.screens.size(), 1u);
    QCOMPARE(s.screens[0].available, rect(0, 0, 1920, 1036));

    // A change on a watched window is pushed again (no QTimer in this engine: immediately).
    QCOMPARE(evaluate(js, QStringLiteral("editor.minimized = true; editor.minimizedChanged.emit(); sent.length")), QString());
    QVERIFY(byCaption(lastSent(js), QStringLiteral("editor"))->minimized);
    // A new window is watched as well.
    QCOMPARE(evaluate(js, QStringLiteral("var late = W('late', 10, 10, 200, 200, {}); workspace.stackingOrder.push(late);"
                                         "workspace.windowAdded.emit(late); late.frameGeometry = {x: 50, y: 60, width: 200, height: 200};"
                                         "late.frameGeometryChanged.emit();")),
             QString());
    QCOMPARE(byCaption(lastSent(js), QStringLiteral("late"))->rect, rect(50, 60, 200, 200));
}

void TestWindowSources::kwinScriptPlasma5()
{
    QJSEngine js;
    QVERIFY(evaluate(js, QLatin1String(JsSignal)).isEmpty());
    const QString mock = QStringLiteral(R"(
var KWin = { MaximizeArea: 2, ScreenArea: 7 };
function C(caption, x, y, desktop, extra) {
    var o = { caption: caption, windowId: 1000 + caption.length, resourceClass: caption, normalWindow: true, dialog: false,
              specialWindow: false, minimized: false, fullScreen: false, desktop: desktop, activities: [],
              frameGeometry: { x: x, y: y, width: 640, height: 480 }, frameGeometryChanged: new Signal(), desktopChanged: new Signal() };
    for (var k in extra) o[k] = extra[k];
    return o;
}
var a = C("first", 0, 0, 1, {}), b = C("second", 1920, 0, 2, {}), c = C("all", 100, 100, -1, { fullScreen: true });
var workspace = {
    clientList: function () { return [a, b, c]; },
    activeClient: a, currentDesktop: 1, numScreens: 2,
    clientArea: function (option, screen, desktop) {
        if (desktop !== 1) throw new Error("bad desktop");
        var x = screen * 1920;
        return option === 7 ? { x: x, y: 0, width: 1920, height: 1080 } : { x: x, y: 0, width: 1920, height: 1040 };
    },
    clientAdded: new Signal(), clientRemoved: new Signal(), clientActivated: new Signal(), clientMinimized: new Signal(),
    currentDesktopChanged: new Signal(), numberScreensChanged: new Signal()
};
)");
    QCOMPARE(evaluate(js, mock), QString());
    QCOMPARE(evaluate(js, QString::fromUtf8(KWinSource::scriptSource()), QStringLiteral("kwin-windows.js")), QString());
    const DesktopSnapshot s = lastSent(js);
    QVERIFY(s.valid);
    QCOMPARE(s.bottomToTop.size(), 3u);
    QVERIFY(byCaption(s, QStringLiteral("first"))->active);
    QVERIFY(byCaption(s, QStringLiteral("first"))->onCurrentDesktop);
    QVERIFY(!byCaption(s, QStringLiteral("second"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("all"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("all"))->fullscreen);
    QCOMPARE(byCaption(s, QStringLiteral("first"))->id, 1005u);
    QCOMPARE(s.screens.size(), 2u);
    QCOMPARE(s.screens[1].geometry, rect(1920, 0, 1920, 1080));
    QCOMPARE(s.screens[1].available, rect(1920, 0, 1920, 1040));
    // Desktop switch → pushed again.
    QCOMPARE(evaluate(js, QStringLiteral("workspace.currentDesktop = 2; workspace.clientArea = function (o, s) {"
                                         "return { x: s * 1920, y: 0, width: 1920, height: 1080 }; };"
                                         "workspace.currentDesktopChanged.emit();")),
             QString());
    QVERIFY(byCaption(lastSent(js), QStringLiteral("second"))->onCurrentDesktop);
    QVERIFY(!byCaption(lastSent(js), QStringLiteral("first"))->onCurrentDesktop);
}

void TestWindowSources::kwinSourceFailsWithoutBus()
{
    // The test runs with DBUS_SESSION_BUS_ADDRESS pointing nowhere: never the desktop's KWin.
    KWinSource source;
    QString error;
    QVERIFY(!source.start(&error));
    QVERIFY(!error.isEmpty());
}

void TestWindowSources::kwinSourceReloadsItsScriptWhenKWinRestarts()
{
    PrivateBus bus;
    if (!bus.isValid()) {
        QSKIP("no usable dbus-daemon");
    }
    auto kwin = std::make_unique<FakeKWin>(bus.address(), QStringLiteral("kwin-1"), QStringLiteral("first-kwin"));
    KWinSource source(bus.connection(QStringLiteral("snowfall")));
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    QVERIFY(byCaption(source.snapshot(), QStringLiteral("first-kwin")));
    // `kwin_x11 --replace`, a crash, or kwin_wayland restarted by its wrapper: a new KWin without our script.
    kwin.reset();
    QTest::qWait(200);
    QVERIFY2(byCaption(source.snapshot(), QStringLiteral("first-kwin")), "the last picture stays while KWin is away");
    kwin = std::make_unique<FakeKWin>(bus.address(), QStringLiteral("kwin-2"), QStringLiteral("second-kwin"));
    QTRY_VERIFY_WITH_TIMEOUT(byCaption(source.snapshot(), QStringLiteral("second-kwin")), 5000);
    QCOMPARE(kwin->scripting->loads.loadRelaxed(), 1);
}

void TestWindowSources::kwinSourceReloadsAnUnloadedScript()
{
    PrivateBus bus;
    if (!bus.isValid()) {
        QSKIP("no usable dbus-daemon");
    }
    FakeKWin kwin(bus.address(), QStringLiteral("kwin"), QStringLiteral("window"));
    KWinSource source(bus.connection(QStringLiteral("snowfall")));
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    QCOMPARE(kwin.scripting->loads.loadRelaxed(), 1);
    kwin.unloadAll(); // the heartbeat stops
    QTRY_COMPARE_WITH_TIMEOUT(kwin.scripting->loads.loadRelaxed(), 2, 6000);
    const int generation = source.generation();
    QTRY_VERIFY_WITH_TIMEOUT(source.generation() > generation, 2000); // reporting again
    QTest::qWait(1500);
    QCOMPARE(kwin.scripting->loads.loadRelaxed(), 2); // a reporting script is left alone
}

// ================================================================================================ gnome

void TestWindowSources::gnomeExtensionMetadata()
{
    QFile f(QStringLiteral(":/snowfall/gnome-extension/snowfall@tequrity.github.io/metadata.json"));
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    QCOMPARE(m.value(QLatin1String("uuid")).toString(), QLatin1String(GnomeExtensionUuid));
    QStringList versions;
    for (const QJsonValue &v : m.value(QLatin1String("shell-version")).toArray()) {
        versions << v.toString();
    }
    QCOMPARE(versions, (QStringList{QStringLiteral("45"), QStringLiteral("46"), QStringLiteral("47"), QStringLiteral("48"),
                                    QStringLiteral("49"), QStringLiteral("50")}));
}

void TestWindowSources::gnomeExtensionWithMockedShell()
{
    QFile f(QStringLiteral(SNOWFALL_GNOME_EXTENSION_JS));
    QVERIFY(f.open(QIODevice::ReadOnly));
    QString source = QString::fromUtf8(f.readAll());
    // The ES module → a script for QJSEngine: imports become the mocks below, the default export a global class.
    source.remove(QRegularExpression(QStringLiteral("^import .*$"), QRegularExpression::MultilineOption));
    source.replace(QStringLiteral("export default class"), QStringLiteral("class"));
    QVERIFY(source.contains(QLatin1String("class SnowfallExtension extends Extension")));

    QJSEngine js;
    const QString mock = QStringLiteral(R"(
var emitted = [], pending = [], owned = [], exported = [];
function Connectable() { this.handlers = {}; this.next = 1; this.live = 0; }
Connectable.prototype.connect = function (name, f) { (this.handlers[name] = this.handlers[name] || []).push(f); this.live++; return this.next++; };
Connectable.prototype.disconnect = function (id) { this.live--; };
Connectable.prototype.fire = function (name, a) { (this.handlers[name] || []).forEach(function (f) { f(this, a); }, this); };
var Gio = {
    DBus: { session: "session-bus" }, BusType: { SESSION: 1 }, BusNameOwnerFlags: { NONE: 0 },
    DBusExportedObject: { wrapJSObject: function (xml, obj) {
        if (xml.indexOf('name="GetWindows"') < 0 || xml.indexOf('name="WindowsChanged"') < 0) throw new Error("bad interface");
        return { export: function (bus, path) { exported.push(path); }, unexport: function () { exported.pop(); },
                 emit_signal: function (name, v) { emitted.push({ name: name, json: v.args[0] }); } };
    } },
    bus_own_name: function (type, name) { owned.push(name); return 7; },
    bus_unown_name: function (id) { owned.pop(); }
};
var GLib = {
    PRIORITY_DEFAULT: 0, SOURCE_REMOVE: false,
    Variant: function (sig, args) { this.sig = sig; this.args = args; },
    timeout_add: function (prio, ms, f) { pending.push(f); return pending.length; },
    source_remove: function (id) {}
};
function flush() { var p = pending; pending = []; p.forEach(function (f) { f(); }); }
var Meta = { WindowType: { NORMAL: 0, DESKTOP: 1, DOCK: 2, DIALOG: 3, MODAL_DIALOG: 4, TOOLBAR: 5, MENU: 6, UTILITY: 7 } };
var ws1 = { index: 1, get_work_area_for_monitor: function (i) { return i === 0 ? { x: 0, y: 32, width: 1920, height: 1048 } : { x: 1920, y: 0, width: 1920, height: 1200 }; } };
var ws2 = { index: 2, get_work_area_for_monitor: function (i) { return { x: 0, y: 0, width: 1, height: 1 }; } };
function MW(title, x, y, type, opts) {
    var w = new Connectable();
    opts = opts || {};
    w.title = title; w.rect = { x: x, y: y, width: 600, height: 400 }; w.type = type;
    w.minimized = !!opts.minimized; w.ws = opts.ws || ws1;
    w.get_frame_rect = function () { return this.rect; };
    w.get_id = function () { return 1000 + title.length; };
    w.get_gtk_application_id = function () { return opts.app === undefined ? "org.example." + title : opts.app; };
    w.get_wm_class = function () { return opts.wmClass || null; };
    w.get_title = function () { return this.title; };
    w.get_window_type = function () { return this.type; };
    w.is_on_all_workspaces = function () { return !!opts.sticky; };
    w.located_on_workspace = function (ws) { return this.ws === ws; };
    w.is_fullscreen = function () { return !!opts.fullscreen; };
    w.has_focus = function () { return false; };
    w.is_override_redirect = function () { return !!opts.or; };
    return w;
}
var editor = MW("editor", 100, 100, Meta.WindowType.NORMAL);
var dialog = MW("dialog", 200, 200, Meta.WindowType.MODAL_DIALOG);
var menu = MW("menu", 0, 0, Meta.WindowType.MENU, { or: true });
var desktop = MW("desktop", 0, 0, Meta.WindowType.DESKTOP);
var utility = MW("palette", 50, 50, Meta.WindowType.UTILITY);
var other = MW("other", 0, 0, Meta.WindowType.NORMAL, { ws: ws2 });
var sticky = MW("sticky", 0, 0, Meta.WindowType.NORMAL, { ws: ws2, sticky: true });
var hidden = MW("hidden", 0, 0, Meta.WindowType.NORMAL, { minimized: true });
var overlay = MW("overlay", 0, 0, Meta.WindowType.NORMAL, { app: null, wmClass: "snowfall-overlay" });
var all = [dialog, editor, menu, desktop, utility, other, sticky, hidden, overlay];
var display = new Connectable();
display.focus_window = dialog;
display.list_all_windows = function () { return all.slice(); };
display.sort_windows_by_stacking = function (list) { var order = [desktop, editor, utility, other, sticky, hidden, overlay, dialog, menu];
    return order.filter(function (w) { return list.indexOf(w) >= 0; }).concat(list.filter(function (w) { return order.indexOf(w) < 0; })); };
var wm = new Connectable();
wm.get_active_workspace = function () { return ws1; };
var global = { display: display, workspace_manager: wm };
var layoutManager = new Connectable();
layoutManager.monitors = [{ index: 0, x: 0, y: 0, width: 1920, height: 1080 }, { index: 1, x: 1920, y: 0, width: 1920, height: 1200 }];
var Main = { layoutManager: layoutManager };
var Extension = class { constructor(meta) { this.metadata = meta; } };
)");
    QCOMPARE(evaluate(js, mock), QString());
    QCOMPARE(evaluate(js, source + QStringLiteral("\nvar ext = new SnowfallExtension({}); ext.enable();"), QStringLiteral("extension.js")), QString());
    QCOMPARE(js.evaluate(QStringLiteral("owned[0]")).toString(), QStringLiteral("org.tequrity.snowfall.Gnome"));
    QCOMPARE(js.evaluate(QStringLiteral("exported[0]")).toString(), QStringLiteral("/org/tequrity/snowfall/Gnome"));

    const DesktopSnapshot s = parseShellJson(js.evaluate(QStringLiteral("ext.GetWindows()")).toString().toUtf8());
    QVERIFY(s.valid);
    QStringList order;
    for (const RawWindow &w : s.bottomToTop) {
        order << w.caption;
    }
    // no override-redirect menu, no desktop, no overlay
    QCOMPARE(order, (QStringList{QStringLiteral("editor"), QStringLiteral("palette"), QStringLiteral("other"),
                                 QStringLiteral("sticky"), QStringLiteral("hidden"), QStringLiteral("dialog")}));
    QVERIFY(byCaption(s, QStringLiteral("dialog"))->normal && byCaption(s, QStringLiteral("dialog"))->active);
    QVERIFY(!byCaption(s, QStringLiteral("palette"))->normal);
    QVERIFY(!byCaption(s, QStringLiteral("other"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("sticky"))->onCurrentDesktop);
    QVERIFY(byCaption(s, QStringLiteral("hidden"))->minimized);
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->appId, QStringLiteral("org.example.editor"));
    QCOMPARE(byCaption(s, QStringLiteral("editor"))->id, 1006u);
    QCOMPARE(s.screens.size(), 2u);
    QCOMPARE(s.screens[0].available, rect(0, 32, 1920, 1048));
    QCOMPARE(s.screens[1].geometry, rect(1920, 0, 1920, 1200));

    // Moving a window: many signals, one throttled WindowsChanged with the new frame.
    QCOMPARE(evaluate(js, QStringLiteral("editor.rect = {x: 500, y: 120, width: 600, height: 400};"
                                         "editor.fire('position-changed'); editor.fire('position-changed'); display.fire('restacked');"
                                         "if (pending.length !== 1) throw new Error('not throttled: ' + pending.length); flush();")),
             QString());
    QCOMPARE(js.evaluate(QStringLiteral("emitted.length")).toInt(), 1);
    QCOMPARE(js.evaluate(QStringLiteral("emitted[0].name")).toString(), QStringLiteral("WindowsChanged"));
    const DesktopSnapshot moved = parseShellJson(js.evaluate(QStringLiteral("emitted[0].json")).toString().toUtf8());
    QCOMPARE(byCaption(moved, QStringLiteral("editor"))->rect, rect(500, 120, 600, 400));

    // A new window gets watched; disable() disconnects everything and releases the name.
    QCOMPARE(evaluate(js, QStringLiteral("var late = MW('late', 0, 0, Meta.WindowType.NORMAL); all.push(late);"
                                         "display.fire('window-created', late); flush(); late.fire('size-changed');"
                                         "if (pending.length !== 1) throw new Error('new window not watched'); flush();"
                                         "ext.disable();")),
             QString());
    QCOMPARE(js.evaluate(QStringLiteral("owned.length + exported.length")).toInt(), 0);
    QCOMPARE(js.evaluate(QStringLiteral("display.live + wm.live + layoutManager.live + editor.live + late.live")).toInt(), 0);
}

void TestWindowSources::gnomeFixtureParses()
{
    const DesktopSnapshot s = parseShellJson(fixture("gnome-windows.json"));
    QVERIFY(s.valid);
    QCOMPARE(s.bottomToTop.size(), 6u);
    QVERIFY(byCaption(s, QStringLiteral("Save changes?"))->active);
    QVERIFY(byCaption(s, QStringLiteral("video"))->fullscreen);
    QVERIFY(byCaption(s, QStringLiteral("Home"))->minimized);
    QCOMPARE(s.screens[0].available, rect(0, 32, 1920, 1048));
}

void TestWindowSources::gnomeSourceFailsWithoutBus()
{
    GnomeSource source;
    QString error;
    QVERIFY(!source.start(&error));
    QVERIFY(!error.isEmpty());
}

void TestWindowSources::gnomeSourceDropsThePictureWhileTheExtensionIsOffAndRecovers()
{
    PrivateBus bus;
    if (!bus.isValid()) {
        QSKIP("no usable dbus-daemon");
    }
    FakeGnomeShell shell(bus.address(), QStringLiteral("before"));
    GnomeSource source(bus.connection(QStringLiteral("snowfall")));
    QString error;
    QVERIFY2(source.start(&error), qPrintable(error));
    QVERIFY(byCaption(source.snapshot(), QStringLiteral("before")));
    // Disabled (or GNOME Shell restarting): windows may move unseen, so no drifts on stale frames.
    shell.setEnabled(false);
    QTRY_VERIFY_WITH_TIMEOUT(!source.snapshot().valid, 3000);
    // Enabled again: the picture is asked for at once, not only on the extension's next change signal.
    shell.setEnabled(true, QStringLiteral("after"));
    QTRY_VERIFY_WITH_TIMEOUT(byCaption(source.snapshot(), QStringLiteral("after")), 3000);
}

namespace
{
struct FakeShell {
    bool gnomeExtensionsWorks = true;
    QString enabled = QStringLiteral("['other@example.com']");
    QString userExtensionsOff = QStringLiteral("false");
    QStringList calls;
    CommandRunner runner()
    {
        return [this](const QString &program, const QStringList &args, QString *output) {
            calls << program + QLatin1Char(' ') + args.join(QLatin1Char(' '));
            if (program == QLatin1String("gnome-extensions")) {
                return gnomeExtensionsWorks ? 0 : 2;
            }
            if (args.value(0) == QLatin1String("get") && args.value(2) == QLatin1String("enabled-extensions")) {
                *output = enabled + QLatin1Char('\n');
                return 0;
            }
            if (args.value(0) == QLatin1String("set")) {
                enabled = args.value(3);
                return 0;
            }
            if (args.value(2) == QLatin1String("disable-user-extensions")) {
                *output = userExtensionsOff + QLatin1Char('\n');
                return 0;
            }
            return 1;
        };
    }
};
} // namespace

void TestWindowSources::gnomeInstallCopiesAndEnables()
{
    QTemporaryDir home;
    FakeShell shell;
    QString error;
    QVERIFY2(installGnomeExtension(home.path(), shell.runner(), &error), qPrintable(error));
    const QString dir = home.filePath(QStringLiteral("gnome-shell/extensions/snowfall@tequrity.github.io"));
    QVERIFY(QFile::exists(dir + QLatin1String("/metadata.json")));
    QVERIFY(QFile::exists(dir + QLatin1String("/extension.js")));
    QFile js(dir + QLatin1String("/extension.js"));
    QVERIFY(js.open(QIODevice::ReadOnly));
    QVERIFY(js.readAll().contains("org.tequrity.snowfall.Gnome"));
    QCOMPARE(shell.calls.first(), QStringLiteral("gnome-extensions enable snowfall@tequrity.github.io"));
    // Installing again (an update) overwrites the files and still succeeds.
    QVERIFY(installGnomeExtension(home.path(), shell.runner(), &error));
}

void TestWindowSources::gnomeInstallFallsBackToGsettings()
{
    QTemporaryDir home;
    FakeShell shell;
    shell.gnomeExtensionsWorks = false; // Wayland: the running shell does not know the new extension yet
    QString error;
    QVERIFY2(installGnomeExtension(home.path(), shell.runner(), &error), qPrintable(error));
    QCOMPARE(shell.enabled, QStringLiteral("['other@example.com', 'snowfall@tequrity.github.io']"));
    shell.calls.clear();
    QVERIFY(installGnomeExtension(home.path(), shell.runner(), &error)); // already listed: not added twice
    QVERIFY(!shell.calls.join(QLatin1Char('\n')).contains(QLatin1String("gsettings set")));
    shell.enabled = QStringLiteral("@as []");
    QVERIFY(installGnomeExtension(home.path(), shell.runner(), &error));
    QCOMPARE(shell.enabled, QStringLiteral("['snowfall@tequrity.github.io']"));
}

void TestWindowSources::gnomeInstallReportsSwitchedOffExtensions()
{
    QTemporaryDir home;
    FakeShell shell;
    shell.userExtensionsOff = QStringLiteral("true");
    QString error;
    QVERIFY(!installGnomeExtension(home.path(), shell.runner(), &error));
    QVERIFY(error.contains(QLatin1String("switched off")));
}

// ================================================================================================ none, detect

void TestWindowSources::noneSourceKnowsScreensOnly()
{
    NoneSource source;
    QString error;
    QVERIFY(source.start(&error));
    QVERIFY(!source.knowsWindows());
    const DesktopSnapshot s = source.snapshot();
    QVERIFY(s.valid);
    QVERIFY(s.bottomToTop.empty());
    QCOMPARE(s.screens.size(), size_t(QGuiApplication::screens().size())); // offscreen platform: one screen
    QVERIFY(!s.screens.empty());
}

void TestWindowSources::detectionOrder_data()
{
    QTest::addColumn<QProcessEnvironment>("environment");
    QTest::addColumn<QStringList>("expected");
    QTest::newRow("hyprland") << env({{"HYPRLAND_INSTANCE_SIGNATURE", "abc"}, {"XDG_CURRENT_DESKTOP", "Hyprland"}, {"WAYLAND_DISPLAY", "wayland-1"}, {"DISPLAY", ":0"}})
                              << QStringList{"hyprland", "none"};
    QTest::newRow("sway") << env({{"SWAYSOCK", "/run/user/1000/sway-ipc.sock"}, {"XDG_CURRENT_DESKTOP", "sway"}, {"WAYLAND_DISPLAY", "wayland-1"}, {"DISPLAY", ":0"}})
                          << QStringList{"sway", "none"};
    QTest::newRow("i3 on X11") << env({{"I3SOCK", "/run/user/1000/i3/ipc"}, {"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}})
                               << QStringList{"sway", "x11", "none"};
    QTest::newRow("plasma wayland") << env({{"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "wayland"}, {"WAYLAND_DISPLAY", "wayland-0"}, {"DISPLAY", ":1"}})
                                    << QStringList{"kwin", "none"};
    QTest::newRow("plasma x11") << env({{"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}})
                                << QStringList{"kwin", "x11", "none"};
    QTest::newRow("ubuntu gnome") << env({{"XDG_CURRENT_DESKTOP", "ubuntu:GNOME"}, {"XDG_SESSION_TYPE", "wayland"}, {"WAYLAND_DISPLAY", "wayland-0"}, {"DISPLAY", ":0"}})
                                  << QStringList{"gnome", "none"};
    QTest::newRow("gnome x11") << env({{"XDG_CURRENT_DESKTOP", "GNOME"}, {"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}})
                               << QStringList{"gnome", "x11", "none"};
    QTest::newRow("xfce") << env({{"XDG_CURRENT_DESKTOP", "XFCE"}, {"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}})
                          << QStringList{"x11", "none"};
    QTest::newRow("x11 without session type") << env({{"DISPLAY", ":0"}}) << QStringList{"x11", "none"};
    QTest::newRow("unknown wayland (Xwayland must not count)") << env({{"XDG_CURRENT_DESKTOP", "COSMIC"}, {"WAYLAND_DISPLAY", "wayland-0"}, {"DISPLAY", ":0"}})
                                                               << QStringList{"none"};
    QTest::newRow("nothing") << QProcessEnvironment() << QStringList{"none"};
    QTest::newRow("forced") << env({{"SNOWFALL_WINDOW_SOURCE", "X11"}, {"XDG_CURRENT_DESKTOP", "KDE"}}) << QStringList{"x11", "none"};
    QTest::newRow("forced none") << env({{"SNOWFALL_WINDOW_SOURCE", "none"}, {"XDG_CURRENT_DESKTOP", "KDE"}}) << QStringList{"none"};
    QTest::newRow("unknown forced name is ignored") << env({{"SNOWFALL_WINDOW_SOURCE", "mir"}, {"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "wayland"}})
                                                    << QStringList{"kwin", "none"};
}

void TestWindowSources::detectionOrder()
{
    QFETCH(QProcessEnvironment, environment);
    QFETCH(QStringList, expected);
    QCOMPARE(windowSourceOrder(environment), expected);
}

void TestWindowSources::detectFallsThroughAndLogs()
{
    QStringList log;
    QStringList tried;
    auto source = detectWindowSource(env({{"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}}),
                                     [&](const QString &name) -> std::unique_ptr<WindowSource> {
                                         tried << name;
                                         return std::make_unique<ScriptedSource>(name, name == QLatin1String("x11"));
                                     },
                                     &log);
    QCOMPARE(source->name(), QStringLiteral("x11"));
    QCOMPARE(tried, (QStringList{"kwin", "x11"}));
    QCOMPARE(log, (QStringList{"window source kwin: not here", "window source x11: started"}));
}

void TestWindowSources::detectAlwaysEndsWithNone()
{
    QStringList log;
    auto source = detectWindowSource(env({{"SWAYSOCK", "/nonexistent"}}),
                                     [](const QString &name) -> std::unique_ptr<WindowSource> {
                                         return std::make_unique<ScriptedSource>(name, false);
                                     },
                                     &log);
    QVERIFY(source);
    QCOMPARE(source->name(), QStringLiteral("none"));
    QVERIFY(!source->knowsWindows());
    QCOMPARE(log.last(), QStringLiteral("window source none: started"));
    QCOMPARE(log.size(), 3); // sway failed, scripted none failed, real none started
}

void TestWindowSources::supervisorSwitchesToTheSessionSourceOnceItIsUp()
{
    // Login autostart on Plasma Wayland: snowfall is up before KWin's D-Bus service.
    std::atomic<bool> kwinUp{false};
    std::atomic<int> kwinTries{0};
    SourceSupervisor supervisor(env({{"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "wayland"}, {"WAYLAND_DISPLAY", "wayland-0"}}),
                                [&](const QString &name) -> std::unique_ptr<WindowSource> {
                                    if (name == QLatin1String("kwin")) {
                                        ++kwinTries;
                                    }
                                    return std::make_unique<ScriptedSource>(name, name == QLatin1String("none") || kwinUp);
                                });
    supervisor.setRetryIntervals(10, 40);
    QSignalSpy changed(&supervisor, &SourceSupervisor::sourceChanged);
    supervisor.start();
    QCOMPARE(supervisor.source()->name(), QStringLiteral("none"));
    QVERIFY(supervisor.retrying());
    QTRY_VERIFY_WITH_TIMEOUT(kwinTries >= 4, 2000);
    kwinUp = true;
    QTRY_COMPARE_WITH_TIMEOUT(supervisor.source()->name(), QStringLiteral("kwin"), 2000);
    QVERIFY(!supervisor.retrying());
    QCOMPARE(changed.count(), 2); // detection, then the switch
    const QStringList log = supervisor.log();
    QCOMPARE(log.count(QStringLiteral("window source kwin: not here")), 1); // the same reason only once
    QVERIFY2(log.last().startsWith(QLatin1String("window source kwin: started (retry ")), qPrintable(log.join(QLatin1Char('\n'))));
    const int tries = kwinTries;
    QTest::qWait(150);
    QCOMPARE(kwinTries.load(), tries); // no more tries once it runs
}

void TestWindowSources::supervisorKeepsAWorkingSource()
{
    // Plasma on X11 before KWin's D-Bus service: the X11 source works (it waits for the EWMH lists itself).
    std::atomic<int> tries{0};
    SourceSupervisor supervisor(env({{"XDG_CURRENT_DESKTOP", "KDE"}, {"XDG_SESSION_TYPE", "x11"}, {"DISPLAY", ":0"}}),
                                [&](const QString &name) -> std::unique_ptr<WindowSource> {
                                    ++tries;
                                    return std::make_unique<ScriptedSource>(name, name != QLatin1String("kwin"));
                                });
    supervisor.setRetryIntervals(10, 10);
    supervisor.start();
    QCOMPARE(supervisor.source()->name(), QStringLiteral("x11"));
    QVERIFY(!supervisor.retrying());
    QTest::qWait(60);
    QCOMPARE(tries.load(), 2);
}

void TestWindowSources::supervisorDoesNotRetryWithoutABetterSource()
{
    SourceSupervisor supervisor(env({{"XDG_CURRENT_DESKTOP", "COSMIC"}, {"WAYLAND_DISPLAY", "wayland-0"}}),
                                [](const QString &name) -> std::unique_ptr<WindowSource> {
                                    return std::make_unique<ScriptedSource>(name, true);
                                });
    supervisor.start();
    QCOMPARE(supervisor.source()->name(), QStringLiteral("none"));
    QVERIFY(!supervisor.retrying());
}

namespace
{
class PublishingSource : public CachedSource
{
public:
    QString name() const override
    {
        return QStringLiteral("test");
    }
    bool start(QString *) override
    {
        return true;
    }
    bool knowsWindows() const override
    {
        return true;
    }
    void push(int n)
    {
        DesktopSnapshot s;
        for (int i = 0; i < n; ++i) {
            RawWindow w;
            w.id = std::uint64_t(n);
            w.rect = {double(n), 0, 10, 10};
            s.bottomToTop.push_back(w);
        }
        s.screens.push_back({});
        s.valid = true;
        publish(std::move(s));
    }
};
} // namespace

void TestWindowSources::snapshotIsSafeAcrossThreads()
{
    PublishingSource source;
    std::atomic<bool> stop{false};
    std::atomic<int> torn{0};
    QThread *reader = QThread::create([&] {
        while (!stop) {
            const DesktopSnapshot s = source.snapshot();
            for (const RawWindow &w : s.bottomToTop) {
                if (w.id != s.bottomToTop.size()) {
                    ++torn; // windows from two different pictures
                }
            }
        }
    });
    reader->start();
    for (int i = 0; i < 3000; ++i) {
        source.push(1 + i % 17);
    }
    stop = true;
    reader->wait();
    delete reader;
    QCOMPARE(torn.load(), 0);
    QCOMPARE(source.generation(), 3000);
}

void TestWindowSources::unchangedPictureIsNotRepublished()
{
    DesktopSnapshot a = parseShellJson(fixture("gnome-windows.json"));
    DesktopSnapshot b = a;
    QVERIFY(samePicture(a, b));
    b.bottomToTop[1].rect.x += 1;
    QVERIFY(!samePicture(a, b));
    b = a;
    std::swap(b.bottomToTop[0], b.bottomToTop[1]); // restacked
    QVERIFY(!samePicture(a, b));
    b = a;
    b.screens[0].available.h -= 10;
    QVERIFY(!samePicture(a, b));
}

void TestWindowSources::adaptivePollSpeedsUpWhileThingsMove()
{
    QObject owner;
    AdaptivePoll poll(&owner);
    QCOMPARE(poll.interval(), AdaptivePoll::SlowMs);
    poll.observed(true);
    QCOMPARE(poll.interval(), AdaptivePoll::FastMs);
    poll.observed(false); // still within a second of the last change
    QCOMPARE(poll.interval(), AdaptivePoll::FastMs);
    QTest::qWait(AdaptivePoll::CalmAfterMs + 50);
    poll.observed(false);
    QCOMPARE(poll.interval(), AdaptivePoll::SlowMs);
}

QTEST_MAIN(TestWindowSources)
#include "test_windowsources.moc"
