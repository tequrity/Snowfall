// Snowfall companion for GNOME Shell 45+: exports the window list on the session bus so the Snowfall overlay can
// let snow settle on windows. No rendering, no settings.
//
// Bus name org.tequrity.snowfall.Gnome, object /org/tequrity/snowfall/Gnome:
//   GetWindows() -> s            the JSON picture (schema in src/linux/sources/shelljson.h), windows bottom to top
//   signal WindowsChanged(s)     the same JSON, at most ~30 times a second while something changes
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import Meta from 'gi://Meta';

import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';

const BUS_NAME = 'org.tequrity.snowfall.Gnome';
const OBJECT_PATH = '/org/tequrity/snowfall/Gnome';
const INTERFACE = `
<node>
  <interface name="org.tequrity.snowfall.Gnome">
    <method name="GetWindows">
      <arg type="s" direction="out" name="json"/>
    </method>
    <signal name="WindowsChanged">
      <arg type="s" name="json"/>
    </signal>
  </interface>
</node>`;
const THROTTLE_MS = 33;
const WINDOW_SIGNALS = ['position-changed', 'size-changed', 'notify::minimized', 'notify::fullscreen',
    'workspace-changed', 'notify::above', 'unmanaged'];

function rect(r) {
    return {x: r.x, y: r.y, w: r.width, h: r.height};
}

function isOverlay(window) {
    return (window.get_wm_class() ?? '').toLowerCase() === 'snowfall-overlay';
}

export default class SnowfallExtension extends Extension {
    enable() {
        this._windowHandlers = new Map();
        this._handlers = [];
        this._pending = 0;
        this._dbus = Gio.DBusExportedObject.wrapJSObject(INTERFACE, this);
        this._dbus.export(Gio.DBus.session, OBJECT_PATH);
        this._nameId = Gio.bus_own_name(Gio.BusType.SESSION, BUS_NAME, Gio.BusNameOwnerFlags.NONE, null, null, null);

        const display = global.display;
        this._connect(display, 'window-created', (_d, window) => {
            this._watch(window);
            this._schedule();
        });
        this._connect(display, 'restacked', () => this._schedule());
        this._connect(display, 'notify::focus-window', () => this._schedule());
        this._connect(global.workspace_manager, 'active-workspace-changed', () => this._schedule());
        this._connect(global.workspace_manager, 'workareas-changed', () => this._schedule());
        this._connect(Main.layoutManager, 'monitors-changed', () => this._schedule());
        for (const window of display.list_all_windows())
            this._watch(window);
    }

    disable() {
        if (this._pending) {
            GLib.source_remove(this._pending);
            this._pending = 0;
        }
        for (const [window, ids] of this._windowHandlers) {
            for (const id of ids)
                window.disconnect(id);
        }
        this._windowHandlers = null;
        for (const [object, id] of this._handlers)
            object.disconnect(id);
        this._handlers = null;
        if (this._nameId) {
            Gio.bus_unown_name(this._nameId);
            this._nameId = 0;
        }
        this._dbus?.unexport();
        this._dbus = null;
    }

    GetWindows() {
        return JSON.stringify(this._picture());
    }

    _connect(object, signal, handler) {
        this._handlers.push([object, object.connect(signal, handler)]);
    }

    _watch(window) {
        if (this._windowHandlers.has(window))
            return;
        const ids = WINDOW_SIGNALS.map(signal => window.connect(signal, () => {
            if (signal === 'unmanaged')
                this._windowHandlers?.delete(window);
            this._schedule();
        }));
        this._windowHandlers.set(window, ids);
    }

    _schedule() {
        if (this._pending)
            return;
        this._pending = GLib.timeout_add(GLib.PRIORITY_DEFAULT, THROTTLE_MS, () => {
            this._pending = 0;
            this._dbus?.emit_signal('WindowsChanged', new GLib.Variant('(s)', [JSON.stringify(this._picture())]));
            return GLib.SOURCE_REMOVE;
        });
    }

    _picture() {
        const display = global.display;
        const workspace = global.workspace_manager.get_active_workspace();
        const focus = display.focus_window;
        const windows = [];
        for (const window of display.sort_windows_by_stacking(display.list_all_windows())) {
            if (window.is_override_redirect() || isOverlay(window))
                continue;
            const type = window.get_window_type();
            if (type === Meta.WindowType.DESKTOP || type === Meta.WindowType.DOCK)
                continue;
            const d = rect(window.get_frame_rect());
            d.id = String(window.get_id());
            d.appId = window.get_gtk_application_id() ?? window.get_wm_class() ?? '';
            d.caption = window.get_title() ?? '';
            d.normal = (type === Meta.WindowType.NORMAL || type === Meta.WindowType.DIALOG ||
                type === Meta.WindowType.MODAL_DIALOG);
            d.minimized = window.minimized;
            d.onCurrentDesktop = window.is_on_all_workspaces() || window.located_on_workspace(workspace);
            d.fullscreen = window.is_fullscreen();
            d.active = window === focus || window.has_focus();
            windows.push(d);
        }
        const screens = Main.layoutManager.monitors.map(monitor => {
            const s = rect(monitor);
            s.available = rect(workspace.get_work_area_for_monitor(monitor.index));
            return s;
        });
        return {windows, screens};
    }
}
