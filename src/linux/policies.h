// Internal: the concrete surface policies and the Wayland probe (see surface.h). Which ones exist depends on what
// the build found (LayerShellQt, xcb, wayland-client).
#pragma once

#include "surface.h"

namespace Snowfall::Linux
{

std::unique_ptr<SurfacePolicy> makeX11Policy();
/// Null if this build has no LayerShellQt.
std::unique_ptr<SurfacePolicy> makeLayerShellPolicy();
/// Whether the Wayland compositor at $WAYLAND_DISPLAY offers zwlr_layer_shell_v1. `known` = false if it could not
/// be asked (no wayland-client in this build, or no connection).
bool waylandHasLayerShell(bool *known);
/// Whether this build can make layer-shell surfaces at all.
bool layerShellBuilt();
/// Whether a client can connect to $WAYLAND_DISPLAY / $DISPLAY right now (true if the build cannot check).
bool waylandReachable();
bool x11Reachable();

} // namespace Snowfall::Linux
