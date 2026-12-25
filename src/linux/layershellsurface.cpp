// Wayland overlay: a wlr-layer-shell surface in the "overlay" layer per output, anchored to all four edges, no
// exclusive zone (-1: it also covers panels), no keyboard focus, empty input region (Qt::WindowTransparentForInput).
// LayerShellQt makes only the windows it is asked for into layer surfaces; the settings window stays a normal one.
#include "policies.h"

#ifdef SNOWFALL_HAVE_LAYERSHELL
#include <LayerShellQt/Window>
#endif
#ifdef SNOWFALL_HAVE_WAYLAND_CLIENT
#include <wayland-client.h>

#include <cstring>
#endif

#include <QScreen>

namespace Snowfall::Linux
{

#ifdef SNOWFALL_HAVE_LAYERSHELL
namespace
{
class LayerShellPolicy : public SurfacePolicy
{
public:
    QString name() const override
    {
        return QStringLiteral("layershell");
    }
    bool canShow(QString *) const override
    {
        return true;
    }
    void prepare(QWindow *w, QScreen *screen) override
    {
        w->setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        w->setScreen(screen);
        auto *ls = LayerShellQt::Window::get(w);
        ls->setLayer(LayerShellQt::Window::LayerOverlay);
        ls->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom
                                                     | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight));
        ls->setExclusiveZone(-1);
        ls->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        ls->setScope(QStringLiteral("snowfall-overlay")); // KWin reports it as the resource class; window sources skip it by this name
        ls->setScreenConfiguration(LayerShellQt::Window::ScreenFromQWindow);
        ls->setCloseOnDismissed(false); // an output going away is handled by the engine (screenRemoved)
    }
    double simPerLogical(const QScreen *) const override
    {
        return 1.0; // Wayland clients see logical pixels; the frame buffer has devicePixelRatio() pixels per one
    }
};
} // namespace

std::unique_ptr<SurfacePolicy> makeLayerShellPolicy()
{
    return std::make_unique<LayerShellPolicy>();
}
bool layerShellBuilt()
{
    return true;
}
#else
std::unique_ptr<SurfacePolicy> makeLayerShellPolicy()
{
    return nullptr;
}
bool layerShellBuilt()
{
    return false;
}
#endif

bool waylandHasLayerShell(bool *known)
{
    *known = false;
#ifdef SNOWFALL_HAVE_WAYLAND_CLIENT
    wl_display *display = wl_display_connect(nullptr);
    if (!display) {
        return false;
    }
    bool found = false;
    static const wl_registry_listener listener = {
        [](void *data, wl_registry *, uint32_t, const char *interface, uint32_t) {
            if (std::strcmp(interface, "zwlr_layer_shell_v1") == 0) {
                *static_cast<bool *>(data) = true;
            }
        },
        [](void *, wl_registry *, uint32_t) {},
    };
    wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &listener, &found);
    *known = wl_display_roundtrip(display) >= 0;
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return found;
#else
    return false;
#endif
}

bool waylandReachable()
{
#ifdef SNOWFALL_HAVE_WAYLAND_CLIENT
    wl_display *display = wl_display_connect(nullptr);
    if (!display) {
        return false;
    }
    wl_display_disconnect(display);
#endif
    return true; // without wayland-client Qt has to find out
}

} // namespace Snowfall::Linux
