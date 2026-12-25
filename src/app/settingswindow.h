// The "Snowfall" settings window: every change is applied to the running effect immediately.
#pragma once

#include "effectcontrol.h"
#include "settings.h"

#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QTextBrowser;
class QTimer;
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
    void setHelpVisible(bool visible);
    /// Apply light/dark/system palette to the whole application.
    static void applyTheme(Theme theme);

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
    void toggleEffect();
    void offerUserInstall();

    Settings m_settings;
    EffectControl m_control;
    QTimer *m_saveTimer = nullptr;
    QTimer *m_stateTimer = nullptr;
    QPushButton *m_toggle = nullptr;
    QLabel *m_state = nullptr;
    QLabel *m_version = nullptr;
    QFrame *m_banner = nullptr;
    QLabel *m_bannerText = nullptr;
    QPushButton *m_bannerButton = nullptr;
    QTextBrowser *m_help = nullptr;
    QComboBox *m_mode = nullptr;
    QComboBox *m_layer = nullptr;
    QComboBox *m_theme = nullptr;
    QCheckBox *m_ground = nullptr;
    QCheckBox *m_fullscreen = nullptr;
    std::vector<std::function<void()>> m_syncers; // push m_settings values into widgets
    bool m_syncing = false;
};

} // namespace Snowfall
