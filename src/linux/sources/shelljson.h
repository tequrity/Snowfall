// The JSON picture the compositor-side helpers send: the KWin script (kwin-windows.js) and the GNOME Shell
// extension both produce it, so one parser serves both.
//
// {"windows": [ {"id": "…", "x": 0, "y": 0, "w": 0, "h": 0, "appId": "…", "caption": "…", "normal": true,
//                "minimized": false, "onCurrentDesktop": true, "fullscreen": false, "active": false}, … ],  // bottom→top
//  "screens": [ {"x": 0, "y": 0, "w": 0, "h": 0, "available": {"x": 0, "y": 0, "w": 0, "h": 0}}, … ]}
#pragma once

#include "windowsource.h"

#include <QByteArray>

namespace Snowfall::Linux
{

/// The overlay engine's own windows (never snow catchers, never reported).
bool isOverlayAppId(const QString &appId);

/// Parses the shared schema. Invalid JSON → snapshot with valid == false (and `error` set).
DesktopSnapshot parseShellJson(const QByteArray &json, QString *error = nullptr);

/// The inverse, used by `dump-windows` and the tests: a snapshot as the same schema (ids as numbers).
QByteArray snapshotToJson(const DesktopSnapshot &snapshot);

} // namespace Snowfall::Linux
