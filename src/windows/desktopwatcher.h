// Reads the live Windows desktop (windows in z-order, monitors, foreground window) into a DesktopSnapshot.
#pragma once

#include "desktopmodel.h"

#include <QString>

namespace Snowfall::Win
{

/// Window class of Snowfall's own overlays (skipped when reading the desktop).
inline constexpr const wchar_t *OverlayClass = L"SnowfallOverlay";

DesktopSnapshot captureDesktop();
/// The window still exists (a window missing from the snapshot may just be minimised or on another desktop).
bool windowExists(std::uint64_t id);
/// Title for diagnostics; never blocks on a hung application.
QString windowTitle(std::uint64_t id);

} // namespace Snowfall::Win
