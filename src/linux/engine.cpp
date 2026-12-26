#include "engine.h"
#include "i18n.h"

#include "desktopmodel.h"
#include "glrenderer.h"
#include "simulation.h"
#include "supervisor.h"
#include "surface.h"
#include "windowsource.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QScreen>
#include <QThread>
#include <QTimer>

#include <mutex>

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Snowfall::Linux
{

namespace
{
constexpr qint64 RaiseEveryMs = 500;
constexpr qint64 StatsEveryMs = 500;
constexpr qint64 CompositorCheckEveryMs = 1000;
constexpr int IdleIntervalMs = 250; // every screen hidden (fullscreen video): only watch for that to end

double overlapArea(const Rect &a, const Rect &b)
{
    const double w = std::min(a.right(), b.right()) - std::max(a.x, b.x);
    const double h = std::min(a.bottom(), b.bottom()) - std::max(a.y, b.y);
    return w > 0 && h > 0 ? w * h : 0;
}

// Whether a context like the overlays' can be made and the shaders compile: checked once at start so that
// `snowfall on` can say why the snow cannot fall instead of failing silently later.
bool openGlWorks(QString *error, bool *software)
{
    QOffscreenSurface surface;
    surface.setFormat(overlayFormat());
    surface.create();
    QOpenGLContext ctx;
    ctx.setFormat(overlayFormat());
    if (!ctx.create() || !ctx.makeCurrent(&surface)) {
        *error = I18n::tr("OpenGL is not available");
        return false;
    }
    GlRenderer probe;
    const bool ok = probe.init(error);
    *software = probe.isSoftware();
    probe.release();
    ctx.doneCurrent();
    return ok;
}

// Finds and runs the window source on its own thread: start() may block for seconds (KWin script, GNOME Shell),
// and sway/hyprland refreshes are synchronous socket calls. The sources' snapshot() is thread-safe. The supervisor
// switches to a better source when the session's compositor service comes up after us (login autostart).
class SourceThread : public QThread
{
public:
    ~SourceThread() override
    {
        quit();
        wait();
    }
    std::shared_ptr<WindowSource> source() const
    {
        std::lock_guard lock(m_mutex);
        return m_supervisor ? m_supervisor->source() : nullptr;
    }
    QStringList log() const
    {
        std::lock_guard lock(m_mutex);
        return m_supervisor ? m_supervisor->log() : QStringList();
    }

protected:
    void run() override
    {
        auto supervisor = std::make_unique<SourceSupervisor>();
        supervisor->start();
        {
            std::lock_guard lock(m_mutex);
            m_supervisor = supervisor.get();
        }
        exec();
        {
            std::lock_guard lock(m_mutex);
            m_supervisor = nullptr;
        }
        supervisor.reset(); // the sources are destroyed on the thread that owns their sockets and timers
    }

private:
    mutable std::mutex m_mutex;
    SourceSupervisor *m_supervisor = nullptr;
};

DesktopSnapshot screensOnly()
{
    DesktopSnapshot s;
    for (const QScreen *screen : QGuiApplication::screens()) {
        s.screens.push_back(RawScreen{compositorGeometry(screen), compositorAvailable(screen)});
    }
    s.valid = !s.screens.empty();
    return s;
}
} // namespace

struct Engine::Impl {
    Engine *q;
    bool running = false;
    Settings settings;
    double scale = 1.0; // simulation pixels per logical pixel (X11 at 200 %: 2)
    std::unique_ptr<SurfacePolicy> policy;
    std::unique_ptr<SourceThread> sources;
    std::shared_ptr<WindowSource> source; // null until the source thread has found one
    std::unique_ptr<Simulation> sim;
    WindowTracker tracker;
    std::vector<std::unique_ptr<OverlayWindow>> surfaces;
    DesktopWorld world;
    std::unordered_map<std::uint64_t, QString> captions;
    QTimer tick;
    QElapsedTimer clock;
    qint64 lastStep = 0, lastRaise = 0, lastStats = 0, lastCompositorCheck = -CompositorCheckEveryMs, fpsStart = 0;
    quint64 step = 0, paintedStep = 0;
    int frames = 0;
    double fps = 0;
    int frameIntervalMs = 16;
    bool canShow = true;
    bool software = false;
    bool sourcePicture = false; // the last frame used the window source's picture (not just Qt's screens)
    QString problem;
    QString statsJson;
    QList<QMetaObject::Connection> screenConnections;

    void rebuildSurfaces()
    {
        surfaces.clear();
        for (QScreen *screen : QGuiApplication::screens()) {
            surfaces.push_back(std::make_unique<OverlayWindow>(screen, *policy, [this](OverlayWindow &w, GlRenderer &r) { paint(w, r); }));
        }
        const QScreen *primary = QGuiApplication::primaryScreen();
        const double hz = primary ? primary->refreshRate() : 60.0;
        frameIntervalMs = std::clamp(int(std::lround(1000.0 / std::max(hz, 1.0))), 7, 33);
    }

    void frame()
    {
        const qint64 now = clock.elapsed();
        if (sources) {
            source = sources->source(); // may change once: "none" until the session's real source is ready
        }
        // "none" knows only the screens: take them from Qt in the overlay's own coordinates (X11 device pixels).
        const bool knows = source && source->name() != QLatin1String("none");
        DesktopSnapshot snap = knows ? source->snapshot() : DesktopSnapshot{};
        sourcePicture = snap.valid && !snap.screens.empty();
        if (!sourcePicture) {
            snap = screensOnly(); // no source yet, no first picture yet, or the compositor stopped telling
        } else {
            for (std::uint64_t id : tracker.update(snap)) {
                sim->removeWindow(id); // closed: its snow falls down
                captions.erase(id);
            }
            for (const RawWindow &w : snap.bottomToTop) {
                captions[w.id] = w.caption;
            }
        }
        world = buildWorld(snap, settings.accumulateMode, settings.hideOverFullscreen);
        sim->setScreens(world.screens);
        sim->setWindows(world.windows);
        const double dt = (now - lastStep) / 1000.0;
        lastStep = now;
        sim->step(std::min(dt, 0.05));
        ++step;

        if (now - lastCompositorCheck >= CompositorCheckEveryMs) {
            lastCompositorCheck = now;
            QString why;
            canShow = policy->canShow(&why);
            problem = why;
        }
        const bool raise = now - lastRaise >= RaiseEveryMs;
        bool anyShown = false;
        for (const auto &s : surfaces) {
            const Rect area = s->simRect();
            int best = -1;
            double bestArea = 0;
            for (size_t i = 0; i < world.screens.size(); ++i) {
                const double a = overlapArea(area, world.screens[i].geometry);
                if (a > bestArea) {
                    bestArea = a;
                    best = int(i);
                }
            }
            const bool hidden = !canShow || (best >= 0 && world.screens[size_t(best)].hidden);
            if (hidden) {
                if (s->isVisible()) {
                    s->hide(); // a fullscreen game or video: get out of its way completely
                }
                continue;
            }
            anyShown = true;
            s->showAndUpdate();
            if (raise) {
                s->keepOnTop();
            }
            if (!s->error().isEmpty()) {
                problem = s->error();
            }
        }
        if (raise) {
            lastRaise = now;
        }
        tick.setInterval(anyShown ? frameIntervalMs : IdleIntervalMs);

        if (now - fpsStart >= 1000) {
            fps = frames * 1000.0 / double(now - fpsStart);
            frames = 0;
            fpsStart = now;
        }
        if (now - lastStats >= StatsEveryMs) {
            lastStats = now;
            statsJson = makeStats();
        }
    }

    void paint(OverlayWindow &w, GlRenderer &r)
    {
        if (!sim) {
            return;
        }
        if (paintedStep != step) {
            paintedStep = step;
            ++frames;
        }
        software = r.isSoftware();
        const Rect area = w.simRect();
        const double s = w.fbScale();
        const double dpr = w.devicePixelRatio();
        const int fbW = int(std::lround(w.width() * dpr)), fbH = int(std::lround(w.height() * dpr));
        const double time = clock.elapsed() / 1000.0;
        r.begin(fbW, fbH, area.x, area.y, s);
        for (const WindowInfo &win : world.windows) {
            const Drift *d = sim->drift(win.id);
            if (!d || d->empty()) {
                continue;
            }
            // The overlay is above every window: cut each drift to the parts of its edge nothing covers.
            const std::vector<Segment> visible = sim->visibleTopEdge(win.id);
            r.drawDrift(*d, win.rect.x, win.rect.y, &visible, sim->settings(), time);
        }
        if (settings.groundEnabled) {
            for (size_t i = 0; i < world.screens.size(); ++i) {
                const ScreenInfo &sc = world.screens[i];
                if (const Drift *g = sim->ground(int(i)); g && !sc.hidden) {
                    const double left = sc.groundRight > sc.groundLeft ? sc.groundLeft : sc.geometry.x;
                    r.drawDrift(*g, left, sc.groundY, nullptr, sim->settings(), time);
                }
            }
        }
        r.drawFlakes(sim->flakes(), sim->settings(), time);
        r.end();
    }

    QString makeStats() const
    {
        const Stats s = sim->stats();
        QJsonObject o{
            {QStringLiteral("flakes"), s.flakes},
            {QStringLiteral("loose"), s.loose},
            {QStringLiteral("drifts"), s.drifts},
            {QStringLiteral("driftVolume"), s.driftVolume},
            {QStringLiteral("maxDriftHeight"), s.maxDriftHeight},
            {QStringLiteral("groundVolume"), s.groundVolume},
            {QStringLiteral("wind"), sim->wind()},
            {QStringLiteral("fps"), fps},
            {QStringLiteral("screens"), int(world.screens.size())},
            {QStringLiteral("version"), QStringLiteral(SNOWFALL_VERSION)},
            {QStringLiteral("engine"), QStringLiteral("overlay")},
            {QStringLiteral("renderer"), software ? QStringLiteral("software") : QStringLiteral("gpu")},
            {QStringLiteral("surface"), policy ? policy->name() : QString()},
            {QStringLiteral("windowSource"), source ? source->name() : QString()},
            {QStringLiteral("knowsWindows"), source && source->knowsWindows() && sourcePicture},
            {QStringLiteral("windowSourceLog"), QJsonArray::fromStringList(sources ? sources->log() : QStringList())},
            {QStringLiteral("scale"), scale},
        };
        if (!problem.isEmpty()) {
            o.insert(QStringLiteral("problem"), problem);
        }
        QJsonArray windows;
        for (const WindowInfo &w : world.windows) {
            if (const Drift *d = sim->drift(w.id); d && !d->empty()) {
                const auto c = captions.find(w.id);
                windows.append(QJsonObject{{QStringLiteral("caption"), c != captions.end() ? c->second : QString()},
                                           {QStringLiteral("volume"), d->totalVolume()},
                                           {QStringLiteral("maxHeight"), d->maxHeight()}});
            }
        }
        o.insert(QStringLiteral("windows"), windows);
        // Per screen (simulation coordinates): its rectangle, where the ground lies and how much snow is on it, so
        // multi-monitor tests can check each screen on its own.
        QJsonArray ground;
        for (size_t i = 0; i < world.screens.size(); ++i) {
            const ScreenInfo &sc = world.screens[i];
            const Drift *g = sim->ground(int(i));
            ground.append(QJsonObject{{QStringLiteral("groundY"), sc.groundY},
                                      {QStringLiteral("groundLeft"), sc.groundLeft},
                                      {QStringLiteral("groundRight"), sc.groundRight},
                                      {QStringLiteral("hidden"), sc.hidden},
                                      {QStringLiteral("x"), sc.geometry.x},
                                      {QStringLiteral("y"), sc.geometry.y},
                                      {QStringLiteral("w"), sc.geometry.w},
                                      {QStringLiteral("h"), sc.geometry.h},
                                      {QStringLiteral("volume"), g ? g->totalVolume() : 0.0}});
        }
        o.insert(QStringLiteral("ground"), ground);
        // One overlay surface per Qt screen: the area it covers (simulation coordinates) and its pixel ratio.
        QJsonArray surfaceList;
        for (const auto &s : surfaces) {
            const Rect r = s->simRect();
            surfaceList.append(QJsonObject{{QStringLiteral("x"), r.x},
                                           {QStringLiteral("y"), r.y},
                                           {QStringLiteral("w"), r.w},
                                           {QStringLiteral("h"), r.h},
                                           {QStringLiteral("dpr"), s->devicePixelRatio()},
                                           {QStringLiteral("visible"), s->isVisible()}});
        }
        o.insert(QStringLiteral("surfaces"), surfaceList);
        return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    }
};

Engine::Engine(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Impl>())
{
    d->q = this;
    d->tick.setTimerType(Qt::PreciseTimer);
    connect(&d->tick, &QTimer::timeout, this, [this] {
        d->frame();
    });
}

Engine::~Engine()
{
    stop();
}

bool Engine::start(const Settings &settings, QString *error)
{
    if (d->running) {
        configure(settings);
        return true;
    }
    QString err;
    d->policy = createSurfacePolicy(&err);
    bool software = false;
    if (d->policy && !openGlWorks(&err, &software)) {
        d->policy.reset();
    }
    if (!d->policy) {
        if (error) {
            *error = err;
        }
        return false;
    }
    d->software = software;
    d->source.reset();
    d->sources = std::make_unique<SourceThread>();
    d->sources->start();
    d->tracker = WindowTracker();
    d->captions.clear();
    const QScreen *primary = QGuiApplication::primaryScreen();
    d->scale = primary ? d->policy->simPerLogical(primary) : 1.0;
    d->settings = settings;
    d->sim = std::make_unique<Simulation>();
    d->sim->configure(scaledForDisplay(settings, d->scale));
    d->rebuildSurfaces();
    auto rebuild = [this] {
        if (d->running) {
            d->rebuildSurfaces();
        }
    };
    d->screenConnections = {connect(qGuiApp, &QGuiApplication::screenAdded, this, rebuild),
                            connect(qGuiApp, &QGuiApplication::screenRemoved, this, rebuild),
                            connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, rebuild)};
    d->clock.start();
    d->lastStep = d->lastRaise = d->lastStats = d->fpsStart = 0;
    d->lastCompositorCheck = -CompositorCheckEveryMs;
    d->problem.clear();
    d->running = true;
    d->frame();
    d->statsJson = d->makeStats();
    d->tick.start(d->frameIntervalMs);
    return true;
}

void Engine::stop()
{
    d->tick.stop();
    for (const auto &c : std::as_const(d->screenConnections)) {
        disconnect(c);
    }
    d->screenConnections.clear();
    d->surfaces.clear();
    d->source.reset();
    d->sources.reset(); // stops the thread; the source is destroyed there
    d->policy.reset();
    d->sim.reset();
    d->world = {};
    d->running = false;
}

bool Engine::isRunning() const
{
    return d->running;
}

void Engine::configure(const Settings &settings)
{
    d->settings = settings;
    if (d->sim) {
        d->sim->configure(scaledForDisplay(settings, d->scale));
    }
}

void Engine::shake()
{
    if (d->sim) {
        d->sim->shakeAll();
    }
}

void Engine::clear()
{
    if (d->sim) {
        d->sim->clearAll();
    }
}

QString Engine::stats() const
{
    return d->running ? d->statsJson : QString();
}

QString Engine::surfaceName() const
{
    return d->running && d->policy ? d->policy->name() : QString();
}

QString Engine::windowSourceName() const
{
    if (!d->running || !d->sources) {
        return QString();
    }
    const auto source = d->sources->source();
    return source ? source->name() : QStringLiteral("detecting");
}

} // namespace Snowfall::Linux
