// The Windows tray process: owns the snow engine, the ❄ icon next to the clock, the settings window and the
// command channel that `snowfall <command>` talks to.
#pragma once

#include "engine.h"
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

namespace Win
{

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
    /// Show the ❄ icon and start the snow if it was on last time.
    void start(bool background);

    bool isSnowing() const;
    bool setSnowing(bool on);
    bool restart();
    void reloadSettings();
    void shake();
    void clear();
    QString stats() const;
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
    Settings loadSettings() const;

    Engine m_engine;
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

/// Entry point of `snowfall.exe` without a command.
int runTray(QApplication &app, bool background);

/// SnowBackend with direct calls into the tray process.
std::unique_ptr<SnowBackend> makeLocalBackend(TrayController &c);

/// Remember on/off in the settings file (the running tray reads it at start).
void rememberEnabled(bool on);
bool rememberedEnabled();

} // namespace Win
} // namespace Snowfall
