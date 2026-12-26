#include "snowfalleffect.h"

#include "kconfigstore.h"

#include <core/output.h>
#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <wayland/blur.h>
#include <wayland/contrast.h>
#include <wayland/surface.h>
#include <window.h>

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDBusConnection>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

using namespace KWin;
using namespace std::chrono_literals;

namespace Snowfall
{

namespace
{
std::uint64_t idOf(const EffectWindow *w)
{
    return reinterpret_cast<std::uintptr_t>(w);
}

Rect toRect(const QRectF &r)
{
    return {r.x(), r.y(), r.width(), r.height()};
}

bool isSnowCatcher(const EffectWindow *w)
{
    return (w->isNormalWindow() || w->isDialog()) && !w->isFullScreen() && !w->isSpecialWindow();
}

bool isShown(const EffectWindow *w)
{
    return w && !w->isDeleted() && w->isVisible() && w->isOnCurrentDesktop() && w->isOnCurrentActivity() && !w->isMinimized()
        && !w->isHiddenByShowDesktop();
}
} // namespace

// The visible part of a window as the client describes it to the compositor: Plasma panels set a blur (and contrast)
// region exactly where their background is drawn — it follows floating / unfloating and rounded/narrow panels.
static QRectF visibleRect(const EffectWindow *w)
{
    Window *window = w->window();
    SurfaceInterface *surface = window ? window->surface() : nullptr;
    if (!surface) {
        return {};
    }
    QRegion region;
    if (BlurInterface *blur = surface->blur()) {
        region = blur->region();
    }
    if (region.isEmpty()) {
        if (ContrastInterface *contrast = surface->contrast()) {
            region = contrast->region();
        }
    }
    if (region.isEmpty()) {
        region = surface->opaque();
    }
    if (region.isEmpty()) {
        return {};
    }
    const QRectF buffer = w->bufferGeometry();
    const QRectF local = QRectF(region.boundingRect()).intersected(QRectF(QPointF(0, 0), buffer.size()));
    return local.isEmpty() ? QRectF() : local.translated(buffer.topLeft());
}

// Where snow lies at the bottom of a screen: on top of the *visible* bottom panel.
static void placeGround(ScreenInfo &s, const QRectF &workArea, const QRectF &screen, const QList<EffectWindow *> &stack)
{
    const double workBottom = workArea.isValid() ? workArea.bottom() : screen.bottom();
    s.groundY = workBottom;
    s.groundLeft = s.groundRight = 0; // whole screen
    const double thickness = screen.bottom() - workBottom; // bottom strut reserved by the panel
    if (thickness <= 0) {
        return;
    }
    const EffectWindow *dock = nullptr;
    for (const EffectWindow *w : stack) {
        if (!isShown(w) || !w->isDock()) {
            continue;
        }
        const QRectF g = w->frameGeometry();
        if (g.bottom() >= screen.bottom() - 1 && g.intersects(screen) && g.height() >= thickness - 1) {
            dock = w;
            break;
        }
    }
    if (!dock) {
        return;
    }
    const QRectF visible = visibleRect(dock);
    if (visible.isValid() && visible.height() >= 4) {
        s.groundY = visible.top();
        s.groundLeft = visible.left();
        s.groundRight = visible.right();
        return;
    }
    // No region published: assume the panel is centred in its window (floating margins on both sides).
    const QRectF g = dock->frameGeometry();
    const double pad = std::max(0.0, (g.height() - thickness) / 2.0);
    s.groundY = g.top() + pad;
    s.groundLeft = g.left() + pad;
    s.groundRight = g.right() - pad;
}

bool SnowfallEffect::supported()
{
    return effects->isOpenGLCompositing();
}

SnowfallEffect::SnowfallEffect()
{
    reconfigure(ReconfigureAll);

    connect(effects, &EffectsHandler::windowClosed, this, [this](EffectWindow *w) {
        m_sim.removeWindow(idOf(w));
    });
    connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *w) {
        m_sim.removeWindow(idOf(w));
    });

    QDBusConnection::sessionBus().registerObject(QStringLiteral("/Snowfall"), this, QDBusConnection::ExportScriptableSlots);
    effects->addRepaintFull();
}

SnowfallEffect::~SnowfallEffect()
{
    QDBusConnection::sessionBus().unregisterObject(QStringLiteral("/Snowfall"));
    effects->addRepaintFull(); // wipe the last frame of snow
}

void SnowfallEffect::reconfigure(ReconfigureFlags)
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig);
    config->reparseConfiguration();
    const KConfigStore store(config->group(configGroupName()));
    m_settings.load(store);
    m_sim.configure(m_settings);
    m_renderer.setLook(m_sim.settings());
    effects->addRepaintFull();
}

int SnowfallEffect::requestedEffectChainPosition() const
{
    return 95; // late: draw after most other effects so snow stays on top
}

bool SnowfallEffect::isActive() const
{
    return true;
}

bool SnowfallEffect::blocksDirectScanout() const
{
    // With "hide over fullscreen" the fullscreen screen gets no snow, so direct scanout may stay on.
    return !m_settings.hideOverFullscreen;
}

int SnowfallEffect::screenIndex(Output *output) const
{
    return m_outputs.indexOf(output);
}

void SnowfallEffect::updateWorld()
{
    m_outputs = effects->screens();
    const QList<EffectWindow *> stack = effects->stackingOrder();
    EffectWindow *active = effects->activeWindow();

    std::vector<ScreenInfo> screens;
    screens.reserve(m_outputs.size());
    for (Output *o : m_outputs) {
        ScreenInfo s;
        s.geometry = toRect(o->geometryF());
        const QRectF area = effects->clientArea(MaximizeArea, o, effects->currentDesktop());
        placeGround(s, area, o->geometryF(), stack);
        if (m_settings.hideOverFullscreen) {
            // The topmost normal window on this screen decides: if it is fullscreen, the screen is "busy".
            for (auto it = stack.crbegin(); it != stack.crend(); ++it) {
                const EffectWindow *w = *it;
                if (!isShown(w) || !w->isNormalWindow() || !w->frameGeometry().intersects(o->geometryF())) {
                    continue;
                }
                s.hidden = w->isFullScreen() && w->frameGeometry().contains(o->geometryF().center());
                break;
            }
        }
        screens.push_back(s);
    }
    m_sim.setScreens(screens);

    std::vector<WindowInfo> windows;
    windows.reserve(stack.size());
    for (const EffectWindow *w : stack) {
        if (!isShown(w) || w->isDesktop()) {
            continue;
        }
        WindowInfo info;
        info.id = idOf(w);
        info.rect = toRect(w->frameGeometry());
        info.collects = isSnowCatcher(w) && collectsSnow(m_settings.accumulateMode, w == active);
        info.occludes = !w->isTooltip() && !w->isNotification() && !w->isCriticalNotification() && !w->isOnScreenDisplay();
        windows.push_back(info);
    }
    m_sim.setWindows(windows);
}

void SnowfallEffect::prePaintScreen(ScreenPrePaintData &data, std::chrono::milliseconds presentTime)
{
    // Several outputs call this per frame; advance the world once per new presentation time.
    if (!m_lastPresent || presentTime > *m_lastPresent) {
        const double dt = m_lastPresent ? std::chrono::duration<double>(presentTime - *m_lastPresent).count() : 0.0;
        m_lastPresent = presentTime;
        updateWorld();
        m_sim.step(std::min(dt, 0.05));

        ++m_framesInWindow;
        if (presentTime - m_fpsWindowStart >= 1000ms) {
            m_fps = m_framesInWindow * 1000.0 / std::max<qint64>(1, (presentTime - m_fpsWindowStart).count());
            m_framesInWindow = 0;
            m_fpsWindowStart = presentTime;
        }
    }
    if (data.screen) {
        const int idx = screenIndex(data.screen);
        if (idx < 0 || !m_sim.screens()[idx].hidden) {
            data.paint += data.screen->geometry();
        }
    }
    effects->prePaintScreen(data, presentTime);
}

void SnowfallEffect::paintScreen(const RenderTarget &renderTarget, const RenderViewport &viewport, int mask, const QRegion &region,
                                 Output *screen)
{
    effects->paintScreen(renderTarget, viewport, mask, region, screen);

    const int idx = screenIndex(screen);
    if (idx < 0 || idx >= static_cast<int>(m_sim.screens().size()) || m_sim.screens()[idx].hidden) {
        return;
    }
    const ScreenInfo &s = m_sim.screens()[idx];
    if (m_settings.groundEnabled) {
        if (const Drift *g = m_sim.ground(idx)) {
            const double left = s.groundRight > s.groundLeft ? s.groundLeft : s.geometry.x;
            m_renderer.drawDrift(renderTarget, viewport, *g, left, s.groundY);
        }
    }
    if (m_settings.layer == SnowLayer::AboveWindows) {
        m_renderer.drawFlakes(renderTarget, viewport, m_sim.flakes(), QRectF(s.geometry.x, s.geometry.y, s.geometry.w, s.geometry.h));
    }
}

void SnowfallEffect::paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *w, int mask,
                                 QRegion region, WindowPaintData &data)
{
    effects->paintWindow(renderTarget, viewport, w, mask, region, data);

    if (!isShown(w)) {
        return;
    }
    const QRectF geo = w->frameGeometry().translated(data.xTranslation(), data.yTranslation());
    if (w->isDesktop()) {
        if (m_settings.layer == SnowLayer::BehindWindows) {
            m_renderer.drawFlakes(renderTarget, viewport, m_sim.flakes(), geo);
        }
        return;
    }
    if (data.xScale() != 1.0 || data.yScale() != 1.0) {
        return; // window is being animated (minimise, overview...): its drift would float in the air
    }
    if (const Drift *d = m_sim.drift(idOf(w)); d && !d->empty()) {
        m_renderer.drawDrift(renderTarget, viewport, *d, geo.x(), geo.y(), data.opacity());
    }
}

void SnowfallEffect::postPaintScreen()
{
    for (int i = 0; i < m_outputs.size() && i < static_cast<int>(m_sim.screens().size()); ++i) {
        if (!m_sim.screens()[i].hidden) {
            effects->addRepaint(m_outputs[i]->geometry());
        }
    }
    effects->postPaintScreen();
}

void SnowfallEffect::shakeAll()
{
    m_sim.shakeAll();
}

void SnowfallEffect::clearAll()
{
    m_sim.clearAll();
    effects->addRepaintFull();
}

QString SnowfallEffect::stats() const
{
    const Stats s = m_sim.stats();
    QJsonObject o{
        {QStringLiteral("flakes"), s.flakes},
        {QStringLiteral("loose"), s.loose},
        {QStringLiteral("drifts"), s.drifts},
        {QStringLiteral("driftVolume"), s.driftVolume},
        {QStringLiteral("maxDriftHeight"), s.maxDriftHeight},
        {QStringLiteral("groundVolume"), s.groundVolume},
        {QStringLiteral("wind"), m_sim.wind()},
        {QStringLiteral("fps"), m_fps},
        {QStringLiteral("screens"), static_cast<int>(m_sim.screens().size())},
        {QStringLiteral("version"), QStringLiteral(SNOWFALL_VERSION)},
    };
    QJsonArray windows;
    for (const EffectWindow *w : effects->stackingOrder()) {
        if (const Drift *d = m_sim.drift(idOf(w))) {
            windows.append(QJsonObject{{QStringLiteral("caption"), w->caption()},
                                       {QStringLiteral("volume"), d->totalVolume()},
                                       {QStringLiteral("maxHeight"), d->maxHeight()}});
        }
    }
    o.insert(QStringLiteral("windows"), windows);
    QJsonArray screens;
    for (const ScreenInfo &sc : m_sim.screens()) {
        screens.append(QJsonObject{{QStringLiteral("groundY"), sc.groundY},
                                   {QStringLiteral("groundLeft"), sc.groundLeft},
                                   {QStringLiteral("groundRight"), sc.groundRight},
                                   {QStringLiteral("hidden"), sc.hidden}});
    }
    o.insert(QStringLiteral("ground"), screens);
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

} // namespace Snowfall
