#include "x11source.h"

#include "x11model.h"

#include <QHash>
#include <QSet>
#include <QSocketNotifier>

#include <cstring>

#if SNOWFALL_HAVE_XCB
#include <xcb/xcb.h>
#if SNOWFALL_HAVE_XCB_RANDR
#include <xcb/randr.h>
#endif
#include <cstdlib>
#endif

namespace Snowfall::Linux
{

#if SNOWFALL_HAVE_XCB

bool x11SupportBuiltIn()
{
    return true;
}

class XcbServer : public X11Server
{
public:
    explicit XcbServer(xcb_connection_t *c)
        : m_c(c)
    {
        m_root = xcb_setup_roots_iterator(xcb_get_setup(c)).data->root;
#if SNOWFALL_HAVE_XCB_RANDR
        auto *ext = xcb_get_extension_data(c, &xcb_randr_id);
        if (ext && ext->present) {
            auto *v = xcb_randr_query_version_reply(c, xcb_randr_query_version(c, 1, 5), nullptr);
            m_randr15 = v && (v->major_version > 1 || v->minor_version >= 5);
            std::free(v);
            if (m_randr15) {
                xcb_randr_select_input(c, m_root, XCB_RANDR_NOTIFY_MASK_SCREEN_CHANGE | XCB_RANDR_NOTIFY_MASK_CRTC_CHANGE
                                                     | XCB_RANDR_NOTIFY_MASK_OUTPUT_CHANGE);
            }
        }
#endif
        const std::uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
        xcb_change_window_attributes(c, m_root, XCB_CW_EVENT_MASK, &mask);
        xcb_flush(c);
    }
    ~XcbServer() override
    {
        xcb_disconnect(m_c);
    }

    xcb_connection_t *connection() const
    {
        return m_c;
    }
    Window root() const override
    {
        return m_root;
    }

    std::vector<std::uint32_t> cardinals(Window w, const char *property) override
    {
        const Cached &p = fetch(w, property);
        if (p.format != 32) {
            return {};
        }
        std::vector<std::uint32_t> out(p.data.size() / 4);
        std::memcpy(out.data(), p.data.constData(), out.size() * 4);
        return out;
    }
    std::vector<QByteArray> atomNames(Window w, const char *property) override
    {
        std::vector<QByteArray> out;
        for (const auto a : cardinals(w, property)) {
            out.push_back(atomName(a));
        }
        return out;
    }
    QByteArray text(Window w, const char *property) override
    {
        const Cached &p = fetch(w, property);
        return p.format == 8 ? p.data : QByteArray();
    }
    bool hasProperty(Window w, const char *property) override
    {
        return fetch(w, property).exists;
    }
    std::optional<Rect> clientRect(Window w) override
    {
        auto gc = xcb_get_geometry(m_c, w);
        auto tc = xcb_translate_coordinates(m_c, w, m_root, 0, 0);
        auto *g = xcb_get_geometry_reply(m_c, gc, nullptr);
        auto *t = xcb_translate_coordinates_reply(m_c, tc, nullptr);
        std::optional<Rect> r;
        if (g && t) {
            r = Rect{double(t->dst_x), double(t->dst_y), double(g->width), double(g->height)};
        }
        std::free(g);
        std::free(t);
        return r;
    }
    std::vector<Rect> monitors() override
    {
        std::vector<Rect> out;
#if SNOWFALL_HAVE_XCB_RANDR
        if (m_randr15) {
            auto *r = xcb_randr_get_monitors_reply(m_c, xcb_randr_get_monitors(m_c, m_root, 1), nullptr);
            if (r) {
                for (auto it = xcb_randr_get_monitors_monitors_iterator(r); it.rem; xcb_randr_monitor_info_next(&it)) {
                    out.push_back({double(it.data->x), double(it.data->y), double(it.data->width), double(it.data->height)});
                }
                std::free(r);
            }
        }
#endif
        return out;
    }
    Rect rootRect() override
    {
        const auto *s = xcb_setup_roots_iterator(xcb_get_setup(m_c)).data;
        auto *g = xcb_get_geometry_reply(m_c, xcb_get_geometry(m_c, m_root), nullptr);
        Rect r{0, 0, double(s->width_in_pixels), double(s->height_in_pixels)};
        if (g) {
            r = {0, 0, double(g->width), double(g->height)};
            std::free(g);
        }
        return r;
    }

    /// Start listening to a client's property and configure changes (once per window).
    void watch(Window w)
    {
        if (m_watched.contains(w)) {
            return;
        }
        m_watched.insert(w);
        const std::uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE | XCB_EVENT_MASK_STRUCTURE_NOTIFY;
        xcb_change_window_attributes(m_c, w, XCB_CW_EVENT_MASK, &mask);
    }
    void forget(Window w)
    {
        m_watched.remove(w);
        for (auto it = m_cache.begin(); it != m_cache.end();) {
            it = it.key().first == w ? m_cache.erase(it) : std::next(it);
        }
    }
    void invalidate(Window w, xcb_atom_t atom)
    {
        m_cache.remove({w, atom});
    }
    void invalidateAll()
    {
        m_cache.clear();
    }
    /// Drop event masks / cache entries for windows no longer listed.
    void retain(const std::vector<Window> &alive)
    {
        const QSet<Window> keep(alive.begin(), alive.end());
        const QSet<Window> watched = m_watched;
        for (const Window w : watched) {
            if (!keep.contains(w)) {
                forget(w);
            }
        }
    }

private:
    struct Cached {
        bool exists = false;
        int format = 0;
        QByteArray data;
    };

    xcb_atom_t atom(const char *name)
    {
        const QByteArray key(name);
        auto it = m_atoms.constFind(key);
        if (it != m_atoms.constEnd()) {
            return *it;
        }
        auto *r = xcb_intern_atom_reply(m_c, xcb_intern_atom(m_c, 0, key.size(), name), nullptr);
        const xcb_atom_t a = r ? r->atom : XCB_ATOM_NONE;
        std::free(r);
        m_atoms.insert(key, a);
        m_names.insert(a, key);
        return a;
    }
    QByteArray atomName(xcb_atom_t a)
    {
        auto it = m_names.constFind(a);
        if (it != m_names.constEnd()) {
            return *it;
        }
        auto *r = xcb_get_atom_name_reply(m_c, xcb_get_atom_name(m_c, a), nullptr);
        QByteArray name;
        if (r) {
            name = QByteArray(xcb_get_atom_name_name(r), xcb_get_atom_name_name_length(r));
            std::free(r);
        }
        m_names.insert(a, name);
        return name;
    }
    const Cached &fetch(Window w, const char *property)
    {
        const xcb_atom_t a = atom(property);
        auto it = m_cache.find({w, a});
        if (it != m_cache.end()) {
            return *it;
        }
        Cached c;
        auto *r = xcb_get_property_reply(m_c, xcb_get_property(m_c, 0, w, a, XCB_GET_PROPERTY_TYPE_ANY, 0, 1 << 16), nullptr);
        if (r && r->type != XCB_ATOM_NONE) {
            c.exists = true;
            c.format = r->format;
            c.data = QByteArray(static_cast<const char *>(xcb_get_property_value(r)),
                                xcb_get_property_value_length(r) * (r->format / 8));
        }
        std::free(r);
        return *m_cache.insert({w, a}, c);
    }

    xcb_connection_t *m_c;
    Window m_root = 0;
    bool m_randr15 = false;
    QHash<QByteArray, xcb_atom_t> m_atoms;
    QHash<xcb_atom_t, QByteArray> m_names;
    QHash<std::pair<Window, xcb_atom_t>, Cached> m_cache;
    QSet<Window> m_watched;
};

X11Source::X11Source(QString display, QObject *parent)
    : CachedSource(parent)
    , m_display(display.isEmpty() ? qEnvironmentVariable("DISPLAY") : display)
    , m_safety(this)
{
    m_safety.setInterval(1000);
    connect(&m_safety, &QTimer::timeout, this, [this] {
        if (m_server) {
            m_server->invalidateAll();
        }
        scheduleRefresh();
    });
}

X11Source::~X11Source()
{
    m_notifier.reset();
    m_server.reset();
}

bool X11Source::start(QString *error)
{
    if (m_display.isEmpty()) {
        *error = QStringLiteral("DISPLAY is not set");
        return false;
    }
    xcb_connection_t *c = xcb_connect(m_display.toLocal8Bit().constData(), nullptr);
    if (xcb_connection_has_error(c)) {
        xcb_disconnect(c);
        *error = QStringLiteral("cannot open X display %1").arg(m_display);
        return false;
    }
    m_server = std::make_unique<XcbServer>(c);
    // No EWMH lists yet is not a failure: at login (and on slow machines) the window manager often starts after us.
    // Root property changes and the safety timer pick it up as soon as it publishes them; until then the engine
    // works with the screens only, exactly like the "none" source.
    refresh();
    m_notifier = std::make_unique<QSocketNotifier>(xcb_get_file_descriptor(c), QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &X11Source::readEvents);
    m_safety.start();
    readEvents(); // events queued while building the first picture
    return true;
}

void X11Source::readEvents()
{
    xcb_connection_t *c = m_server->connection();
    while (xcb_generic_event_t *e = xcb_poll_for_event(c)) {
        switch (e->response_type & 0x7f) {
        case XCB_PROPERTY_NOTIFY: {
            const auto *p = reinterpret_cast<xcb_property_notify_event_t *>(e);
            m_server->invalidate(p->window, p->atom);
            scheduleRefresh();
            break;
        }
        case XCB_DESTROY_NOTIFY:
            m_server->forget(reinterpret_cast<xcb_destroy_notify_event_t *>(e)->window);
            scheduleRefresh();
            break;
        case XCB_CONFIGURE_NOTIFY:
        case XCB_MAP_NOTIFY:
        case XCB_UNMAP_NOTIFY:
        default: // RandR screen changes and the rest: just look again
            scheduleRefresh();
            break;
        }
        std::free(e);
    }
    if (xcb_connection_has_error(c)) {
        m_notifier->setEnabled(false); // X went away: keep the last picture
        m_safety.stop();
    }
}

void X11Source::refresh()
{
    if (!m_server || xcb_connection_has_error(m_server->connection())) {
        return;
    }
    const auto clients = x11ClientList(*m_server);
    m_server->retain(clients);
    for (const auto w : clients) {
        m_server->watch(w);
    }
    xcb_flush(m_server->connection());
    DesktopSnapshot snap = buildX11Snapshot(*m_server);
    if (snap.valid) { // e.g. the WM is being replaced: keep the last picture
        publish(std::move(snap));
    }
}

#else // no xcb at build time

bool x11SupportBuiltIn()
{
    return false;
}

class XcbServer
{
};

X11Source::X11Source(QString display, QObject *parent)
    : CachedSource(parent)
    , m_display(std::move(display))
{
}

X11Source::~X11Source() = default;

bool X11Source::start(QString *error)
{
    *error = QStringLiteral("built without xcb");
    return false;
}

void X11Source::readEvents()
{
}

void X11Source::refresh()
{
}

#endif

} // namespace Snowfall::Linux
