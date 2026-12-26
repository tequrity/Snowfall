// The "Snowfall" settings window: every change is applied to the running effect immediately.
#pragma once

#include "snowbackend.h"
#include "settings.h"
#include "updater.h"

#include <QWidget>

#include <functional>
#include <memory>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QTextBrowser;
class QTimer;
class QToolButton;
class QFrame;

namespace Snowfall
{

class SettingsWindow : public QWidget
{
    Q_OBJECT
public:
    explicit SettingsWindow(QWidget *parent = nullptr);

    const Settings &settings() const
    {
        return m_settings;
    }
    /// Replace values in the form (used by "Reset" and tests); triggers saving.
    void setSettings(const Settings &s);
    bool isHelpVisible() const;
    /// Check for a newer version now (also done when the window opens, if enabled).
    void checkForUpdates();
    void setHelpVisible(bool visible);
    /// Apply light/dark/system palette to the whole application.
    static void applyTheme(Theme theme);

Q_SIGNALS:
    /// The interface language was changed and is already applied: the owner replaces this window with a new one.
    void languageChanged();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct SliderSpec {
        QString label;
        QString hint;
        double min, max, step;
        std::function<QString(double)> format;
        double Settings::*field;
    };
    QWidget *slider(const SliderSpec &spec);
    void scheduleSave();
    void save();
    void refreshState();
    void syncFormFromSettings();
    /// Style, colour swatches and the twinkle rows follow the effect values (after any change).
    void refreshEffects();
    void toggleEffect();
    void offerUserInstall();
    void installGnomeExtension();

    Settings m_settings;
    std::unique_ptr<SnowBackend> m_backend = createBackend();
    SnowBackend &m_control = *m_backend;
    QTimer *m_saveTimer = nullptr;
    QTimer *m_stateTimer = nullptr;
    QPushButton *m_toggle = nullptr;
    QLabel *m_state = nullptr;
    QLabel *m_version = nullptr;
    QLabel *m_engine = nullptr;
    QFrame *m_gnomeBanner = nullptr;  // Linux overlay on GNOME: the Shell extension that tells where windows are
    QLabel *m_gnomeText = nullptr;
    QPushButton *m_gnomeButton = nullptr;      // Linux: which engine draws the snow
    QCheckBox *m_autostart = nullptr; // Linux overlay engine: start the background process at login
    QFrame *m_banner = nullptr;
    QLabel *m_bannerText = nullptr;
    QPushButton *m_bannerButton = nullptr;
    QTextBrowser *m_help = nullptr;
    QComboBox *m_mode = nullptr;
    QComboBox *m_style = nullptr;
    std::vector<QToolButton *> m_swatches;
    QToolButton *m_multicolor = nullptr;
    QToolButton *m_customColor = nullptr;
    QWidget *m_pulseSpeed = nullptr;
    QComboBox *m_pulseSync = nullptr;
    QComboBox *m_motion = nullptr;
    QComboBox *m_layer = nullptr;
    QComboBox *m_theme = nullptr;
    QComboBox *m_language = nullptr;
    QCheckBox *m_autoUpdate = nullptr;
    QCheckBox *m_autoInstall = nullptr;
    bool m_automaticCheck = false; // the running check is the daily one (may install by itself)
    bool m_autoInstalling = false;
    QPushButton *m_checkUpdate = nullptr;
    QPushButton *m_installUpdate = nullptr;
    QLabel *m_updateState = nullptr;
    Updater *m_updater = nullptr;
    ReleaseInfo m_release;
    QCheckBox *m_ground = nullptr;
    QCheckBox *m_fullscreen = nullptr;
    std::vector<std::function<void()>> m_syncers; // push m_settings values into widgets
    bool m_syncing = false;
};

} // namespace Snowfall
