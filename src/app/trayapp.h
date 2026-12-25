// The background Snowfall process that draws the snow itself: snowfall.exe on Windows, `snowfall daemon` on Linux
// desktops without the KWin effect. Owns the snow engine, the ❄ tray icon (when the desktop has a tray), the
// settings window and the command channel that `snowfall <command>` talks to.
#pragma once

#include "engine.h" // src/windows (Win::Engine) or src/linux (Linux::Engine): the same interface
#include "snowbackend.h"
#include "updater.h"

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>

#include <memory>

class QAction;
class QApplication;
class QSystemTrayIcon;

namespace Snowfall
{
class ControlServer;
class SettingsWindow;

#ifdef Q_OS_WIN
using PlatformEngine = Win::Engine;
#else
using PlatformEngine = Linux::Engine;
#endif

class TrayController : public QObject
{
    Q_OBJECT
public:
    explicit TrayController(QObject *parent = nullptr);
    ~TrayController() override;
    /// The controller of this process, if it is the tray process.
    static TrayController *instance();

    /// Take the command channel. False if another Snowfall already runs for this user.
    bool claimChannel();
    /// Show the ❄ icon (if there is a tray) and start the snow if it was on last time.
    void start(bool background);

    bool isSnowing() const;
    bool setSnowing(bool on);
    bool restart();
    void reloadSettings();
    void shake();
    void clear();
    QString stats() const;
    SnowBackend::EngineInfo engineInfo() const;
    QString lastError() const
    {
        return m_error;
    }
    void showSettings();
    void quit();

    static bool autostartEnabled();
    static void setAutostart(bool on);

private:
    void buildMenu();
    void checkForUpdatesInBackground();
    void openSettingsWindow(const QRect &geometry);
    void updateTray();
    /// Linux without a tray: nothing visible is left (snow off, no window) — the process goes away.
    void quitIfIdle();
    Settings loadSettings() const;

    PlatformEngine m_engine;
    std::unique_ptr<SnowBackend> m_backend; // in-process backend served over the channel
    std::unique_ptr<ControlServer> m_server;
    QSystemTrayIcon *m_tray = nullptr;
    QAction *m_snowAction = nullptr;
    QAction *m_autostartAction = nullptr;
    QPointer<SettingsWindow> m_settings;
    Updater *m_updater = nullptr;
    bool m_autoInstalling = false;
    QString m_error;
};

/// Entry point of the tray process (`snowfall.exe` without a command, `snowfall daemon` on Linux).
int runTray(QApplication &app, bool background);

/// SnowBackend with direct calls into the tray process.
std::unique_ptr<SnowBackend> makeLocalBackend(TrayController &c);

/// Remember on/off in the settings file (the running tray reads it at start).
void rememberEnabled(bool on);
bool rememberedEnabled();

/// SnowBackend for `snowfall <command>`: talks to the tray process over the channel and starts it when needed.
std::unique_ptr<SnowBackend> makeChannelBackend();

} // namespace Snowfall
