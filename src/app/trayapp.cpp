#include "trayapp.h"
#include "i18n.h"

#include "autostart.h"
#include "controlchannel.h"
#include "settingsfile.h"
#include "settingswindow.h"
#include "settingsstore.h"
#include "updater.h"
#ifndef Q_OS_WIN
#include "effectcontrol.h"
#include "enginechoice.h"
#endif

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QIcon>
#include <QMenu>
#include <QProcess>
#include <QSystemTrayIcon>
#include <QThread>
#include <QTimer>

namespace Snowfall
{

namespace
{
TrayController *g_instance = nullptr;

QIcon appIcon()
{
    QIcon icon;
    for (int s : {16, 24, 32, 48, 64, 256}) {
        icon.addFile(QStringLiteral(":/icons/snowfall-%1.png").arg(s), QSize(s, s));
    }
#ifndef Q_OS_WIN
    return QIcon::fromTheme(QStringLiteral("org.tequrity.snowfall"), icon); // the installed icon if the theme has it
#else
    return icon;
#endif
}

#ifndef Q_OS_WIN
// The program to start as the daemon: the AppImage itself when running from one.
QString selfProgram()
{
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
}
#endif

// SnowBackend for the settings window and the command channel inside the tray process: direct calls.
class LocalBackend : public SnowBackend
{
public:
    explicit LocalBackend(TrayController &c)
        : m_c(c)
    {
    }
    bool isAvailable() const override
    {
        return true;
    }
    bool isLoaded() const override
    {
        return m_c.isSnowing();
    }
    bool setEnabled(bool on) const override
    {
        return m_c.setSnowing(on);
    }
    bool restart() const override
    {
        return m_c.restart();
    }
    QString runningVersion() const override
    {
        return m_c.isSnowing() ? QStringLiteral(SNOWFALL_VERSION) : QString();
    }
    void reconfigure() const override
    {
        m_c.reloadSettings();
    }
    void shakeAll() const override
    {
        m_c.shake();
    }
    void clearAll() const override
    {
        m_c.clear();
    }
    QString stats() const override
    {
        return m_c.stats();
    }
    QString lastError() const override
    {
        return m_c.lastError();
    }
    bool supportsBehindWindows() const override
    {
        return false;
    }
    QString unavailableText() const override
    {
        return I18n::tr("The snow could not be started.");
    }
    EngineInfo engineInfo() const override
    {
        return m_c.engineInfo();
    }

private:
    TrayController &m_c;
};
} // namespace

std::unique_ptr<SnowBackend> makeLocalBackend(TrayController &c)
{
    return std::make_unique<LocalBackend>(c);
}

void rememberEnabled(bool on)
{
    auto store = openSettingsStore();
    store->setValue(QStringLiteral("Enabled"), on);
    store->sync();
}

bool rememberedEnabled()
{
    return openSettingsStore()->value(QStringLiteral("Enabled"), true).toBool();
}

TrayController::TrayController(QObject *parent)
    : QObject(parent)
    , m_backend(std::make_unique<LocalBackend>(*this))
{
    g_instance = this;
}

TrayController::~TrayController()
{
    m_engine.stop();
    if (g_instance == this) {
        g_instance = nullptr;
    }
}

TrayController *TrayController::instance()
{
    return g_instance;
}

bool TrayController::claimChannel()
{
    ControlServer::Hooks hooks;
    hooks.showSettings = [this] { showSettings(); };
    hooks.quit = [this] { quit(); };
    m_server = std::make_unique<ControlServer>(*m_backend, hooks);
    return m_server->listen(controlChannelName());
}

Settings TrayController::loadSettings() const
{
    auto store = openSettingsStore();
    if (Settings::migrate(*store)) {
        store->sync();
    }
    Settings s;
    s.load(*store);
    return s;
}

void TrayController::start(bool background)
{
#ifdef Q_OS_WIN
    const bool haveTray = true;
    const QString welcome = I18n::tr("Snow is falling. The ❄ icon next to the clock: a click turns the snow on and off, a right click opens the menu and settings.");
#else
    const bool haveTray = QSystemTrayIcon::isSystemTrayAvailable(); // GNOME without AppIndicator has none: no icon then
    const QString welcome = I18n::tr("Snow is falling. The ❄ icon in the panel: a click turns the snow on and off, a right click opens the menu and settings.");
#endif
    if (haveTray) {
        m_tray = new QSystemTrayIcon(appIcon(), this);
        buildMenu();
        connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
            if (r == QSystemTrayIcon::Trigger) {
                setSnowing(!isSnowing()); // one click on ❄ = on/off, like the panel button on Linux
            }
        });
        m_tray->show();
    }

    if (rememberedEnabled()) {
        setSnowing(true);
    }
    updateTray();

    auto store = openSettingsStore();
    const bool welcomed = store->value(QStringLiteral("Welcomed"), false).toBool();
    if (!background) {
        showSettings();
    } else if (!welcomed && m_tray) {
        m_tray->showMessage(I18n::tr("Snowfall"), welcome, appIcon(), 8000);
    }
    if (!welcomed) {
        store->setValue(QStringLiteral("Welcomed"), true);
        store->sync();
    }

    // New versions: a quiet check a minute after start and then every few hours (at most once a day really asks).
    m_updater = new Updater(this);
    if (const QString updated = store->value(QStringLiteral("UpdatedNotice"), QString()).toString(); !updated.isEmpty()) {
        store->setValue(QStringLiteral("UpdatedNotice"), QString()); // set before an automatic install
        store->sync();
        if (updated == QStringLiteral(SNOWFALL_VERSION)) {
            m_tray->showMessage(I18n::tr("Snowfall"), I18n::tr("Snowfall updated to %1").arg(updated), appIcon(), 8000);
        }
    }
    connect(m_updater, &Updater::failed, this, [this](const QString &error) {
        if (m_autoInstalling) {
            m_autoInstalling = false;
            m_tray->showMessage(I18n::tr("Snowfall"), error, QSystemTrayIcon::Warning, 10000);
        }
    });
    connect(m_updater, &Updater::available, this, [this](const ReleaseInfo &release) {
        if (Update::shouldInstallAutomatically(loadSettings(), m_updater->installKind(), release)) {
            m_autoInstalling = true; // the installer closes this program and starts the new one
            m_updater->install(release, InstallMode::Automatic);
            return;
        }
        auto store = openSettingsStore();
        if (!m_tray || store->value(QStringLiteral("NotifiedVersion"), QString()).toString() == release.version) {
            return; // told once per version (without a tray the settings window shows it)
        }
        store->setValue(QStringLiteral("NotifiedVersion"), release.version);
        store->sync();
        m_tray->showMessage(I18n::tr("Snowfall %1 is available").arg(release.version),
                            I18n::tr("Click here, then “Update to %1” in the settings.").arg(release.version), appIcon(), 15000);
    });
    if (m_tray) {
        connect(m_tray, &QSystemTrayIcon::messageClicked, this, [this] {
            showSettings();
            if (m_settings) {
                m_settings->checkForUpdates();
            }
        });
    }
    auto *timer = new QTimer(this);
    timer->setInterval(6 * 3600 * 1000);
    connect(timer, &QTimer::timeout, this, &TrayController::checkForUpdatesInBackground);
    timer->start();
    QTimer::singleShot(60 * 1000, this, &TrayController::checkForUpdatesInBackground);
    quitIfIdle();
}

void TrayController::quitIfIdle()
{
#ifndef Q_OS_WIN
    // Deferred: let the answer to the command that turned the snow off reach the CLI first.
    QTimer::singleShot(500, this, [this] {
        if (!m_tray && !isSnowing() && !m_settings) {
            quit();
        }
    });
#endif
}

void TrayController::checkForUpdatesInBackground()
{
    if (loadSettings().checkUpdates && Update::dueForDailyCheck()) {
        m_updater->check();
    }
}

// The menu is built again when the interface language changes.
void TrayController::buildMenu()
{
    if (!m_tray) {
        return;
    }
    QMenu *old = m_tray->contextMenu();
    auto *menu = new QMenu;
    m_snowAction = menu->addAction(I18n::tr("Snow is falling"));
    m_snowAction->setCheckable(true);
    connect(m_snowAction, &QAction::triggered, this, [this](bool on) { setSnowing(on); });
    menu->addAction(I18n::tr("Shake the snow off"), this, &TrayController::shake);
    menu->addAction(I18n::tr("Clear all snow"), this, &TrayController::clear);
    menu->addSeparator();
    menu->addAction(I18n::tr("Settings…"), this, &TrayController::showSettings);
#ifdef Q_OS_WIN
    m_autostartAction = menu->addAction(I18n::tr("Start with Windows"));
#else
    m_autostartAction = menu->addAction(I18n::tr("Start at login"));
#endif
    m_autostartAction->setCheckable(true);
    m_autostartAction->setChecked(autostartEnabled());
    connect(m_autostartAction, &QAction::triggered, this, [](bool on) { setAutostart(on); });
    menu->addSeparator();
    menu->addAction(I18n::tr("Quit"), this, &TrayController::quit);
    connect(menu, &QMenu::aboutToShow, this, [this] { m_autostartAction->setChecked(autostartEnabled()); });
    m_tray->setContextMenu(menu);
    delete old;
}

bool TrayController::isSnowing() const
{
    return m_engine.isRunning();
}

bool TrayController::setSnowing(bool on)
{
    m_error.clear();
    bool ok = true;
    if (on) {
        ok = m_engine.start(loadSettings(), &m_error);
        if (!ok && m_tray) {
            m_tray->showMessage(I18n::tr("Snowfall"), m_error, QSystemTrayIcon::Warning, 10000);
        }
    } else {
        m_engine.stop();
    }
    if (ok) {
        rememberEnabled(on);
    }
    updateTray();
    if (!on) {
        quitIfIdle();
    }
    return ok;
}

bool TrayController::restart()
{
    m_engine.stop();
    return setSnowing(true);
}

void TrayController::reloadSettings()
{
    m_engine.configure(loadSettings());
}

void TrayController::shake()
{
    m_engine.shake();
}

void TrayController::clear()
{
    m_engine.clear();
}

QString TrayController::stats() const
{
    return m_engine.stats();
}

SnowBackend::EngineInfo TrayController::engineInfo() const
{
#ifdef Q_OS_WIN
    return {}; // one engine only: nothing to tell
#else
    return {QStringLiteral("overlay"), m_engine.surfaceName(), m_engine.windowSourceName()};
#endif
}

void TrayController::showSettings()
{
    if (!m_settings) {
        openSettingsWindow(QRect());
    }
    m_settings->show();
    m_settings->setWindowState((m_settings->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    m_settings->raise();
    m_settings->activateWindow();
}

void TrayController::openSettingsWindow(const QRect &geometry)
{
    m_settings = new SettingsWindow;
    m_settings->setAttribute(Qt::WA_DeleteOnClose);
    connect(m_settings, &QObject::destroyed, this, &TrayController::quitIfIdle);
    m_settings->setWindowIcon(appIcon());
    if (geometry.isValid()) {
        m_settings->setGeometry(geometry);
    }
    connect(m_settings, &SettingsWindow::languageChanged, this, [this] {
        // New language: a fresh menu and a fresh window in the same place (the old one goes after the new one is up).
        buildMenu();
        updateTray();
        QPointer<SettingsWindow> old = m_settings;
        const bool help = old->isHelpVisible();
        openSettingsWindow(old->geometry());
        m_settings->setHelpVisible(help);
        showSettings();
        old->deleteLater();
    });
}

void TrayController::quit()
{
    m_engine.stop();
    if (m_tray) {
        m_tray->hide();
    }
    QCoreApplication::quit();
}

void TrayController::updateTray()
{
    if (!m_tray) {
        return;
    }
    const bool on = isSnowing();
    m_snowAction->setChecked(on);
    m_tray->setToolTip(on ? I18n::tr("Snowfall %1 — snow is falling").arg(QStringLiteral(SNOWFALL_VERSION))
                          : I18n::tr("Snowfall %1 — snow is off").arg(QStringLiteral(SNOWFALL_VERSION)));
    // Off: the same flake, greyed out.
    m_tray->setIcon(on ? appIcon() : QIcon(appIcon().pixmap(32, QIcon::Disabled)));
}

bool TrayController::autostartEnabled()
{
    return Autostart::isEnabled();
}

void TrayController::setAutostart(bool on)
{
    Autostart::setEnabled(on);
}

int runTray(QApplication &app, bool background)
{
    app.setQuitOnLastWindowClosed(false); // closing the settings window keeps the snow going
    app.setWindowIcon(appIcon());
    TrayController controller;
    if (!controller.claimChannel()) {
        // Already running: a second launch (Start menu, double click) just opens its settings.
        ChannelBackend other(controlChannelName(), {});
        if (!background) {
            other.showSettings();
        }
        return 0;
    }
    controller.start(background);
    return app.exec();
}

std::unique_ptr<SnowBackend> makeChannelBackend()
{
    // `snowfall <command>`: talk to the tray process, start it when needed.
    ChannelBackend::Hooks hooks;
    hooks.remember = [](bool on) { rememberEnabled(on); };
    hooks.launch = [](QString *error) {
#ifdef Q_OS_WIN
        const QString exe = QCoreApplication::applicationDirPath() + QStringLiteral("/snowfall.exe");
        const QStringList args{QStringLiteral("--background")};
#else
        const QString exe = selfProgram();
        const QStringList args{QStringLiteral("daemon"), QStringLiteral("--background")};
#endif
        if (!QProcess::startDetached(exe, args)) {
            *error = I18n::tr("Could not start %1").arg(QDir::toNativeSeparators(exe));
            return false;
        }
        ChannelBackend probe(controlChannelName(), {});
        for (int i = 0; i < 100; ++i) { // up to 10 s: the first start on a slow machine
            if (probe.isServing()) {
                return true;
            }
            QThread::msleep(100);
        }
        *error = I18n::tr("Snowfall started but does not respond.");
        return false;
    };
    return std::make_unique<ChannelBackend>(controlChannelName(), hooks);
}

#ifdef Q_OS_WIN
std::unique_ptr<SnowBackend> createBackend()
{
    if (TrayController *c = TrayController::instance()) {
        return makeLocalBackend(*c); // inside the tray process: the settings window talks to the engine directly
    }
    return makeChannelBackend();
}
#else
std::unique_ptr<SnowBackend> createBackend()
{
    if (TrayController *c = TrayController::instance()) {
        return makeLocalBackend(*c); // inside the daemon: the settings window talks to the engine directly
    }
    if (selectedEngine() == EngineKind::KWinEffect) {
        return std::make_unique<EffectControl>();
    }
    return makeChannelBackend();
}
#endif

} // namespace Snowfall
