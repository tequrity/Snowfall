// Snowfall window reporter for KWin (loaded over D-Bus by the Snowfall overlay engine when its KWin effect cannot be
// used). It sends the windows (bottom to top) and the screens with their work areas to the Snowfall process via
// callDBus, at most ~30 times a second while something changes, plus a 1 s heartbeat.
// One script for Plasma 5.27 (clientList, clientAdded, desktop numbers) and Plasma 6 (windowList, windowAdded,
// stackingOrder, VirtualDesktop objects). The JSON schema is the one in src/linux/sources/shelljson.h.
var SERVICE = "org.tequrity.snowfall.Windows";
var PATH = "/Windows";
var IFACE = "org.tequrity.snowfall.Windows";
var MAXIMIZE_AREA = (typeof KWin !== "undefined" && KWin.MaximizeArea !== undefined) ? KWin.MaximizeArea : 2;
var SCREEN_AREA = (typeof KWin !== "undefined" && KWin.ScreenArea !== undefined) ? KWin.ScreenArea : 7;

function listOf(v) {
    var out = [];
    if (!v) {
        return out;
    }
    for (var i = 0; i < v.length; ++i) {
        out.push(v[i]);
    }
    return out;
}

function windows() {
    var order = listOf(workspace.stackingOrder); // bottom -> top
    if (order.length > 0) {
        return order;
    }
    return listOf(typeof workspace.windowList === "function" ? workspace.windowList() : workspace.clientList());
}

function activeWindow() {
    return workspace.activeWindow !== undefined ? workspace.activeWindow : workspace.activeClient;
}

function onCurrentDesktop(w) {
    if (w.onAllDesktops) {
        return true;
    }
    var current = workspace.currentDesktop;
    if (current !== null && typeof current === "object") { // Plasma 6: VirtualDesktop objects
        var desktops = listOf(w.desktops);
        if (desktops.length === 0) {
            return true;
        }
        for (var i = 0; i < desktops.length; ++i) {
            if (desktops[i] && desktops[i].id === current.id) {
                return true;
            }
        }
        return false;
    }
    return w.desktop === -1 || w.desktop === current; // Plasma 5: numbers
}

function onCurrentActivity(w) {
    var activities = listOf(w.activities);
    if (activities.length === 0 || !workspace.currentActivity) {
        return true;
    }
    return activities.indexOf(workspace.currentActivity) >= 0;
}

function rect(r) {
    return { x: r.x, y: r.y, w: r.width, h: r.height };
}

function describe(w, active) {
    var g = w.frameGeometry || w.geometry;
    var appId = String(w.resourceClass || w.desktopFileName || "");
    var d = rect(g);
    d.id = String(w.internalId !== undefined ? w.internalId : w.windowId);
    d.appId = appId;
    d.caption = String(w.caption || "");
    // Snowfall's own overlay is a layer-shell surface (or an X11 override-redirect window): never a window here.
    // The settings window shares the app id "snowfall" and does catch snow; the overlay takes no input.
    var ours = appId === "snowfall-overlay" || (appId === "snowfall" && w.wantsInput === false);
    d.normal = (w.normalWindow || w.dialog) === true && !w.specialWindow && !ours;
    d.minimized = w.minimized === true || w.hidden === true;
    d.onCurrentDesktop = onCurrentDesktop(w) && onCurrentActivity(w);
    d.fullscreen = w.fullScreen === true;
    d.active = w === active;
    return d;
}

function screens() {
    var out = [];
    var desktop = workspace.currentDesktop;
    if (workspace.screens !== undefined) { // Plasma 6: Output objects
        var outputs = listOf(workspace.screens);
        for (var i = 0; i < outputs.length; ++i) {
            var s = rect(outputs[i].geometry);
            s.available = rect(workspace.clientArea(MAXIMIZE_AREA, outputs[i], desktop));
            out.push(s);
        }
        return out;
    }
    for (var n = 0; n < workspace.numScreens; ++n) { // Plasma 5: screen numbers
        var t = rect(workspace.clientArea(SCREEN_AREA, n, desktop));
        t.available = rect(workspace.clientArea(MAXIMIZE_AREA, n, desktop));
        out.push(t);
    }
    return out;
}

function send() {
    var active = activeWindow();
    var list = [];
    var all = windows();
    for (var i = 0; i < all.length; ++i) {
        var w = all[i];
        if (!w || w.deleted || w.desktopWindow || w.dock || w.popupWindow || w.outline) {
            continue; // the wallpaper, panels (they shape the work area instead), menus and tooltips
        }
        list.push(describe(w, active));
    }
    callDBus(SERVICE, PATH, IFACE, "update", JSON.stringify({ windows: list, screens: screens() }));
}

var timer = null;
try {
    timer = new QTimer();
    timer.singleShot = true;
    timer.interval = 33;
    timer.timeout.connect(send);
} catch (e) {
    timer = null;
}

function schedule() {
    if (timer === null) {
        send();
    } else if (!timer.active) {
        timer.start();
    }
}

function on(object, signalName) {
    if (object && object[signalName] && typeof object[signalName].connect === "function") {
        object[signalName].connect(schedule);
    }
}

var windowSignals = ["frameGeometryChanged", "geometryChanged", "minimizedChanged", "fullScreenChanged",
                     "desktopsChanged", "desktopChanged", "activitiesChanged", "stackingOrderChanged",
                     "hiddenChanged", "keepAboveChanged", "keepBelowChanged"];

function watch(w) {
    if (!w) {
        return;
    }
    for (var i = 0; i < windowSignals.length; ++i) {
        on(w, windowSignals[i]);
    }
}

function added(w) {
    watch(w);
    schedule();
}

var workspaceSignals = ["windowRemoved", "clientRemoved", "windowActivated", "clientActivated", "currentDesktopChanged",
                        "currentActivityChanged", "screensChanged", "numberScreensChanged", "screenResized",
                        "virtualScreenGeometryChanged", "stackingOrderChanged", "clientMinimized",
                        "clientUnminimized", "showingDesktopChanged"];
for (var s = 0; s < workspaceSignals.length; ++s) {
    on(workspace, workspaceSignals[s]);
}
if (workspace.windowAdded) {
    workspace.windowAdded.connect(added);
} else if (workspace.clientAdded) {
    workspace.clientAdded.connect(added);
}

var existing = windows();
for (var k = 0; k < existing.length; ++k) {
    watch(existing[k]);
}

try {
    var heartbeat = new QTimer();
    heartbeat.interval = 1000;
    heartbeat.timeout.connect(send);
    heartbeat.start();
} catch (e) {
    // no QTimer in this KWin: updates only on change
}

send();
