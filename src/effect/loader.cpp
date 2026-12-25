// The plugin KWin actually loads (snowfall.so). It never changes behaviour between versions: every time KWin
// creates the effect, it opens the newest libsnowfall-effect-<version>.so next to it and asks it for the effect.
// KWin keeps a loaded plugin library for the whole session, so without this indirection a new version would
// only start after a re-login. With it, `snowfall restart` (unload + load) is enough.
#include <effect/effect.h>
#include <effect/effecthandler.h>

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QVersionNumber>

#include <dlfcn.h>

namespace Snowfall
{

static QString implementationDir()
{
    Dl_info info{};
    if (dladdr(reinterpret_cast<void *>(&implementationDir), &info) == 0 || !info.dli_fname) {
        return {};
    }
    // <plugins>/kwin/effects/plugins/snowfall.so -> <plugins>/kwin/effects/snowfall/
    return QFileInfo(QString::fromLocal8Bit(info.dli_fname)).absoluteDir().absoluteFilePath(QStringLiteral("../snowfall"));
}

static QString newestImplementation()
{
    const QDir dir(implementationDir());
    QString best;
    QVersionNumber bestVersion;
    const QString prefix = QStringLiteral("libsnowfall-effect-");
    for (const QString &name : dir.entryList({prefix + QStringLiteral("*.so")}, QDir::Files)) {
        const QVersionNumber v = QVersionNumber::fromString(name.mid(prefix.size()).chopped(3));
        if (best.isEmpty() || v > bestVersion) {
            best = dir.absoluteFilePath(name);
            bestVersion = v;
        }
    }
    return best;
}

// Whether the newest implementation can be loaded into this KWin (built for its effect API). Asked through
// isSupported(), so `isEffectSupported` over D-Bus tells the `snowfall` program whether to rely on the effect or to
// draw the snow itself. The library stays loaded (createEffect would load it anyway).
static bool implementationLoads(const QString &path)
{
    void *handle = dlopen(QFile::encodeName(path).constData(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        qWarning() << "snowfall: cannot load" << path << dlerror();
        return false;
    }
    using ApiFn = int (*)();
    auto api = reinterpret_cast<ApiFn>(dlsym(handle, "snowfall_effect_api_version"));
    return api && dlsym(handle, "snowfall_create_effect") && api() == KWIN_EFFECT_API_VERSION;
}

class SnowfallLoaderFactory : public KWin::EffectPluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID EffectPluginFactory_iid FILE "metadata.json")
    Q_INTERFACES(KPluginFactory)

public:
    bool isSupported() const override
    {
        const QString path = newestImplementation();
        return KWin::effects->isOpenGLCompositing() && !path.isEmpty() && implementationLoads(path);
    }

    KWin::Effect *createEffect() const override
    {
        const QString path = newestImplementation();
        if (path.isEmpty()) {
            qWarning() << "snowfall: no effect implementation found in" << implementationDir();
            return nullptr;
        }
        // A new file name means a fresh load, i.e. the new code. The library is never closed: the effect object
        // (and its vtable) lives in it, and old versions stay mapped until the session ends (a few hundred KB).
        void *handle = dlopen(QFile::encodeName(path).constData(), RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            qWarning() << "snowfall: cannot load" << path << dlerror();
            return nullptr;
        }
        using ApiFn = int (*)();
        using CreateFn = KWin::Effect *(*)();
        auto api = reinterpret_cast<ApiFn>(dlsym(handle, "snowfall_effect_api_version"));
        auto create = reinterpret_cast<CreateFn>(dlsym(handle, "snowfall_create_effect"));
        if (!api || !create) {
            qWarning() << "snowfall: broken implementation" << path;
            return nullptr;
        }
        if (api() != KWIN_EFFECT_API_VERSION) {
            qWarning() << "snowfall:" << path << "was built for another KWin version";
            return nullptr;
        }
        return create();
    }
};

} // namespace Snowfall

#include "loader.moc"
