#include "engine.h"
#include "i18n.h"

#include "d3drenderer.h"
#include "desktopwatcher.h"
#include "simulation.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <chrono>
#include <future>
#include <unordered_set>

namespace Snowfall::Win
{

struct Engine::Shared {
    std::mutex mutex;
    Settings settings;
    bool settingsChanged = false;
    bool shake = false;
    bool clear = false;
    std::atomic<bool> quit{false};
    std::atomic<bool> running{false};
    QString stats;
};

namespace
{
using Clock = std::chrono::steady_clock;

LRESULT CALLBACK overlayProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_NCHITTEST:
        return HTTRANSPARENT; // clicks go to whatever is below the snow
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

void registerOverlayClass()
{
    static bool done = false;
    if (done) {
        return;
    }
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = overlayProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = OverlayClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);
    done = true;
}

// A transparent, click-through, always-on-top window covering one monitor; its content is a premultiplied-alpha
// swap chain shown through DirectComposition (no redirection bitmap, so the desktop below stays live).
class Overlay
{
public:
    Rect geometry;

    bool create(D3DRenderer &r, const Rect &g, QString *error)
    {
        geometry = g;
        registerOverlayClass();
        m_hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW
                                     | WS_EX_NOACTIVATE,
                                 OverlayClass, L"Snowfall", WS_POPUP, int(g.x), int(g.y), int(g.w), int(g.h), nullptr, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
        if (!m_hwnd) {
            *error = I18n::tr("Could not create the snow window (%1)").arg(GetLastError());
            return false;
        }
        SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = UINT(g.w);
        desc.Height = UINT(g.h);
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        HRESULT h = r.factory()->CreateSwapChainForComposition(r.device(), &desc, nullptr, &m_swap);
        if (SUCCEEDED(h)) {
            h = r.composition()->CreateTargetForHwnd(m_hwnd, TRUE, &m_target);
        }
        if (SUCCEEDED(h)) {
            h = r.composition()->CreateVisual(&m_visual);
        }
        if (SUCCEEDED(h)) {
            m_visual->SetContent(m_swap.Get());
            m_target->SetRoot(m_visual.Get());
            h = r.composition()->Commit();
        }
        ComPtr<ID3D11Texture2D> back;
        if (SUCCEEDED(h)) {
            h = m_swap->GetBuffer(0, IID_PPV_ARGS(&back));
        }
        if (SUCCEEDED(h)) {
            h = r.device()->CreateRenderTargetView(back.Get(), nullptr, &m_rtv);
        }
        if (FAILED(h)) {
            *error = I18n::tr("Could not prepare the snow display (DirectComposition, 0x%1)").arg(quint32(h), 8, 16, QLatin1Char('0'));
            return false;
        }
        return true;
    }
    ~Overlay()
    {
        m_rtv.Reset();
        m_visual.Reset();
        m_target.Reset();
        m_swap.Reset();
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
        }
    }
    void setShown(bool shown)
    {
        if (shown != m_shown) {
            ShowWindow(m_hwnd, shown ? SW_SHOWNOACTIVATE : SW_HIDE);
            m_shown = shown;
        }
    }
    bool shown() const
    {
        return m_shown;
    }
    // Other always-on-top windows (the taskbar) come up when clicked: go back above them.
    void keepOnTop()
    {
        if (m_shown) {
            SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
    }
    ID3D11RenderTargetView *target() const
    {
        return m_rtv.Get();
    }
    void present()
    {
        m_swap->Present(0, 0);
    }

private:
    HWND m_hwnd = nullptr;
    bool m_shown = false;
    ComPtr<IDXGISwapChain1> m_swap;
    ComPtr<IDCompositionTarget> m_target;
    ComPtr<IDCompositionVisual> m_visual;
    ComPtr<ID3D11RenderTargetView> m_rtv;
};

bool sameMonitors(const std::vector<RawMonitor> &a, const std::vector<RawMonitor> &b)
{
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (!(a[i].monitor == b[i].monitor)) {
            return false;
        }
    }
    return true;
}
} // namespace

Engine::Engine() = default;

Engine::~Engine()
{
    stop();
}

bool Engine::start(const Settings &settings, QString *error)
{
    if (isRunning()) {
        configure(settings);
        return true;
    }
    if (m_thread.joinable()) {
        m_thread.join(); // a previous run that stopped on its own
    }
    m_shared = std::make_shared<Shared>();
    m_shared->settings = settings;
    auto started = std::make_shared<std::promise<QString>>();
    std::future<QString> result = started->get_future();
    auto shared = m_shared;
    m_thread = std::thread([this, shared, started] {
        shared->running = true;
        run(shared, [started](const QString &err) { started->set_value(err); });
        shared->running = false;
    });
    const QString err = result.get();
    if (!err.isEmpty()) {
        m_thread.join();
        if (error) {
            *error = err;
        }
        return false;
    }
    return true;
}

void Engine::stop()
{
    if (m_shared) {
        m_shared->quit = true;
    }
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

bool Engine::isRunning() const
{
    return m_shared && m_shared->running && !m_shared->quit;
}

void Engine::configure(const Settings &settings)
{
    if (!m_shared) {
        return;
    }
    std::lock_guard lock(m_shared->mutex);
    m_shared->settings = settings;
    m_shared->settingsChanged = true;
}

void Engine::shake()
{
    if (m_shared) {
        std::lock_guard lock(m_shared->mutex);
        m_shared->shake = true;
    }
}

void Engine::clear()
{
    if (m_shared) {
        std::lock_guard lock(m_shared->mutex);
        m_shared->clear = true;
    }
}

QString Engine::stats() const
{
    if (!isRunning()) {
        return QString();
    }
    std::lock_guard lock(m_shared->mutex);
    return m_shared->stats;
}

void Engine::run(std::shared_ptr<Shared> shared, const std::function<void(const QString &)> &ready)
{
    QString error;
    D3DRenderer renderer;
    if (!renderer.init(&error)) {
        ready(error);
        return;
    }
    ready(QString());
    Settings settings;
    {
        std::lock_guard lock(shared->mutex);
        settings = shared->settings;
    }
    // Settings are in logical pixels (as in KDE); the overlay draws in physical ones.
    const double scale = GetDpiForSystem() / 96.0;
    Simulation sim;
    sim.configure(scaledForDisplay(settings, scale));

    std::vector<std::unique_ptr<Overlay>> overlays;
    std::vector<RawMonitor> monitors;
    std::unordered_set<std::uint64_t> known;
    const Clock::time_point t0 = Clock::now();
    Clock::time_point last = t0, lastTop = t0, lastStats = t0, fpsStart = t0;
    int frames = 0;
    double fps = 0;

    while (!shared->quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        {
            std::lock_guard lock(shared->mutex);
            if (shared->settingsChanged) {
                settings = shared->settings;
                sim.configure(scaledForDisplay(settings, scale));
                shared->settingsChanged = false;
            }
            if (shared->shake) {
                sim.shakeAll();
                shared->shake = false;
            }
            if (shared->clear) {
                sim.clearAll();
                shared->clear = false;
            }
        }

        // --- the world -----------------------------------------------------------------------------------------
        const DesktopSnapshot snap = captureDesktop();
        if (!sameMonitors(snap.monitors, monitors)) {
            overlays.clear();
            monitors = snap.monitors;
            for (const RawMonitor &m : monitors) {
                auto o = std::make_unique<Overlay>();
                if (!o->create(renderer, m.monitor, &error)) {
                    o.reset();
                }
                overlays.push_back(std::move(o));
            }
        }
        const DesktopWorld world = buildWorld(snap, settings.accumulateMode, settings.hideOverFullscreen);
        sim.setScreens(world.screens);
        sim.setWindows(world.windows);
        // A window that is gone for good (not just minimised or on another desktop): its snow falls down.
        std::unordered_set<std::uint64_t> present;
        for (const WindowInfo &w : world.windows) {
            present.insert(w.id);
            known.insert(w.id);
        }
        for (auto it = known.begin(); it != known.end();) {
            if (!present.count(*it) && !windowExists(*it)) {
                sim.removeWindow(*it);
                it = known.erase(it);
            } else {
                ++it;
            }
        }

        const Clock::time_point now = Clock::now();
        const double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        sim.step(std::min(dt, 0.05));
        const double time = std::chrono::duration<double>(now - t0).count();

        // --- drawing -------------------------------------------------------------------------------------------
        const bool raise = now - lastTop > std::chrono::milliseconds(500);
        for (size_t i = 0; i < overlays.size(); ++i) {
            Overlay *o = overlays[i].get();
            if (!o) {
                continue;
            }
            const bool hidden = i < world.screens.size() && world.screens[i].hidden;
            o->setShown(!hidden);
            if (hidden) {
                continue; // a fullscreen game or video: get out of its way completely
            }
            if (raise) {
                o->keepOnTop();
            }
            renderer.begin(o->target(), int(o->geometry.w), int(o->geometry.h), o->geometry.x, o->geometry.y);
            for (const WindowInfo &w : world.windows) {
                const Drift *d = sim.drift(w.id);
                if (!d || d->empty()) {
                    continue;
                }
                const std::vector<Segment> visible = sim.visibleTopEdge(w.id);
                renderer.drawDrift(*d, w.rect.x, w.rect.y, &visible, sim.settings(), time);
            }
            if (settings.groundEnabled) {
                for (size_t s = 0; s < world.screens.size(); ++s) {
                    if (const Drift *g = sim.ground(int(s)); g && !world.screens[s].hidden) {
                        const ScreenInfo &sc = world.screens[s];
                        const double left = sc.groundRight > sc.groundLeft ? sc.groundLeft : sc.geometry.x;
                        renderer.drawDrift(*g, left, sc.groundY, nullptr, sim.settings(), time);
                    }
                }
            }
            renderer.drawFlakes(sim.flakes(), sim.settings(), time);
            o->present();
        }
        if (raise) {
            lastTop = now;
        }

        ++frames;
        if (now - fpsStart >= std::chrono::seconds(1)) {
            fps = frames / std::chrono::duration<double>(now - fpsStart).count();
            frames = 0;
            fpsStart = now;
        }
        if (now - lastStats >= std::chrono::milliseconds(500)) {
            lastStats = now;
            const Stats s = sim.stats();
            QJsonObject o{
                {QStringLiteral("flakes"), s.flakes},
                {QStringLiteral("loose"), s.loose},
                {QStringLiteral("drifts"), s.drifts},
                {QStringLiteral("driftVolume"), s.driftVolume},
                {QStringLiteral("maxDriftHeight"), s.maxDriftHeight},
                {QStringLiteral("groundVolume"), s.groundVolume},
                {QStringLiteral("wind"), sim.wind()},
                {QStringLiteral("fps"), fps},
                {QStringLiteral("screens"), int(world.screens.size())},
                {QStringLiteral("version"), QStringLiteral(SNOWFALL_VERSION)},
                {QStringLiteral("renderer"), renderer.isSoftware() ? QStringLiteral("software") : QStringLiteral("gpu")},
            };
            QJsonArray windows;
            for (const WindowInfo &w : world.windows) {
                if (const Drift *d = sim.drift(w.id); d && !d->empty()) {
                    windows.append(QJsonObject{{QStringLiteral("caption"), windowTitle(w.id)},
                                               {QStringLiteral("volume"), d->totalVolume()},
                                               {QStringLiteral("maxHeight"), d->maxHeight()}});
                }
            }
            o.insert(QStringLiteral("windows"), windows);
            QJsonArray screens;
            for (const ScreenInfo &sc : world.screens) {
                screens.append(QJsonObject{{QStringLiteral("groundY"), sc.groundY},
                                           {QStringLiteral("groundLeft"), sc.groundLeft},
                                           {QStringLiteral("groundRight"), sc.groundRight},
                                           {QStringLiteral("hidden"), sc.hidden}});
            }
            o.insert(QStringLiteral("ground"), screens);
            const QString json = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
            std::lock_guard lock(shared->mutex);
            shared->stats = json;
        }

        // Wait for the next composition frame; if the compositor does not block (rare), cap at ~60 frames/s.
        const Clock::time_point before = Clock::now();
        DwmFlush();
        const auto frame = Clock::now() - now;
        if (Clock::now() - before < std::chrono::milliseconds(2) && frame < std::chrono::milliseconds(16)) {
            Sleep(DWORD(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::milliseconds(16) - frame).count()));
        }
    }
    overlays.clear();
}

} // namespace Snowfall::Win
