#include "settingswindow.h"
#include "i18n.h"
#include "language.h"
#include "updater.h"

#include "settingsfile.h"
#ifndef Q_OS_WIN
#include "autostart.h"
#include "gnomesource.h"
#include "userinstall.h"
#include <QStandardPaths>
#endif

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QStyle>
#include <QStyleFactory>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace Snowfall
{

namespace
{
QString percent(double v)
{
    return QStringLiteral("%1 %").arg(std::lround(v * 100));
}
QString times(double v)
{
    return QStringLiteral("×%1").arg(v, 0, 'f', 1);
}
QString px(double v)
{
    return QStringLiteral("%1 px").arg(std::lround(v));
}
QString direction(double v)
{
    if (std::abs(v) < 0.05) {
        return I18n::tr("both ways");
    }
    return QStringLiteral("%1 %2 %").arg(v < 0 ? I18n::tr("to the left") : I18n::tr("to the right")).arg(std::lround(std::abs(v) * 100));
}

QPalette darkPalette()
{
    QPalette p;
    const QColor window(0x23, 0x26, 0x2e), base(0x1b, 0x1e, 0x24), text(0xe6, 0xe9, 0xef), accent(0x5e, 0x9e, 0xd6);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, window);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0x2d, 0x31, 0x3a));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::ToolTipBase, base);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, QColor(0x8a, 0x90, 0x9c));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6c, 0x71, 0x7a));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6c, 0x71, 0x7a));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6c, 0x71, 0x7a));
    return p;
}

QPalette lightPalette()
{
    QPalette p;
    const QColor window(0xf4, 0xf5, 0xf7), text(0x1f, 0x23, 0x2b), accent(0x2f, 0x7d, 0xc4);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, Qt::white);
    p.setColor(QPalette::AlternateBase, window);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0xe8, 0xea, 0xee));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::ToolTipBase, Qt::white);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, QColor(0x80, 0x85, 0x90));
    return p;
}

QString helpHtml()
{
    const QString lang = currentLanguage() == Language::Ukrainian ? QStringLiteral("uk") : QStringLiteral("en");
#ifdef Q_OS_WIN
    QFile f(QStringLiteral(":/help/settings_%1_windows.html").arg(lang));
#else
    QFile f(QStringLiteral(":/help/settings_%1.html").arg(lang));
#endif
    if (!f.open(QIODevice::ReadOnly)) {
        return QString();
    }
    return QString::fromUtf8(f.readAll());
}
} // namespace

void SettingsWindow::applyTheme(Theme theme)
{
    static const QString systemStyle = QApplication::style()->name();
    static const QPalette systemPalette = QApplication::palette();
    switch (theme) {
    case Theme::System:
        QApplication::setStyle(QStyleFactory::create(systemStyle));
        QApplication::setPalette(systemPalette);
        break;
    case Theme::Light:
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        QApplication::setPalette(lightPalette());
        break;
    case Theme::Dark:
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        QApplication::setPalette(darkPalette());
        break;
    }
}

SettingsWindow::SettingsWindow(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle(I18n::tr("Snowfall %1 — settings").arg(QStringLiteral(SNOWFALL_VERSION)));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("org.tequrity.snowfall"), QIcon::fromTheme(QStringLiteral("weather-snow"))));

    {
        auto store = openSettingsStore();
        if (Settings::migrate(*store)) {
            store->sync();
        }
        m_settings.load(*store);
    }
    applyTheme(m_settings.theme);

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(150);
    connect(m_saveTimer, &QTimer::timeout, this, &SettingsWindow::save);

    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *main = new QWidget;
    auto *col = new QVBoxLayout(main);
    col->setContentsMargins(16, 12, 16, 12);
    col->setSpacing(10);
    outer->addWidget(main, 1);

    // Header: on/off + state + help
    auto *header = new QHBoxLayout;
    m_toggle = new QPushButton;
    m_toggle->setCheckable(true);
    m_toggle->setMinimumWidth(170);
    m_toggle->setIcon(QIcon::fromTheme(QStringLiteral("weather-snow")));
    connect(m_toggle, &QPushButton::clicked, this, &SettingsWindow::toggleEffect);
    m_state = new QLabel;
    m_state->setWordWrap(true);
    auto *help = new QToolButton;
    help->setText(QStringLiteral("?"));
    help->setToolTip(I18n::tr("Help (F1)"));
    help->setObjectName(QStringLiteral("helpButton"));
    help->setFixedSize(30, 30);
    connect(help, &QToolButton::clicked, this, [this] {
        setHelpVisible(!isHelpVisible());
    });
    header->addWidget(m_toggle);
    header->addWidget(m_state, 1);
    header->addWidget(help);
    col->addLayout(header);

    // Banner for the portable mode / missing effect
    m_banner = new QFrame;
    m_banner->setFrameShape(QFrame::StyledPanel);
    auto *bl = new QHBoxLayout(m_banner);
    m_bannerText = new QLabel;
    m_bannerText->setWordWrap(true);
    m_bannerButton = new QPushButton(I18n::tr("Install for me…"));
    connect(m_bannerButton, &QPushButton::clicked, this, &SettingsWindow::offerUserInstall);
    bl->addWidget(m_bannerText, 1);
    bl->addWidget(m_bannerButton);
    m_banner->hide();
    col->addWidget(m_banner);
#ifndef Q_OS_WIN
    m_gnomeBanner = new QFrame;
    m_gnomeBanner->setObjectName(QStringLiteral("gnomeBanner"));
    m_gnomeBanner->setFrameShape(QFrame::StyledPanel);
    auto *gl = new QHBoxLayout(m_gnomeBanner);
    m_gnomeText = new QLabel;
    m_gnomeText->setWordWrap(true);
    m_gnomeButton = new QPushButton(I18n::tr("Install the extension"));
    connect(m_gnomeButton, &QPushButton::clicked, this, &SettingsWindow::installGnomeExtension);
    gl->addWidget(m_gnomeText, 1);
    gl->addWidget(m_gnomeButton);
    m_gnomeBanner->hide();
    col->addWidget(m_gnomeBanner);
#endif

    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *form = new QWidget;
    auto *fl = new QVBoxLayout(form);
    fl->setContentsMargins(0, 0, 8, 0);
    scroll->setWidget(form);
    col->addWidget(scroll, 1);

    auto group_ = [fl](const QString &title) {
        auto *box = new QGroupBox(title);
        auto *l = new QFormLayout(box);
        l->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        fl->addWidget(box);
        return l;
    };

    QFormLayout *snow = group_(I18n::tr("Snowfall"));
    snow->addRow(I18n::tr("Density"), slider({QString(), I18n::tr("How many flakes are in the air"), 10, 500, 5,
                                                    [](double v) { return I18n::tr("%1 / Mpx").arg(std::lround(v)); },
                                                    &Settings::density}));
    snow->addRow(I18n::tr("Flake size"), slider({QString(), QString(), 0.4, 3.0, 0.1, times, &Settings::flakeSize}));
    snow->addRow(I18n::tr("Fall speed"), slider({QString(), QString(), 0.2, 4.0, 0.1, times, &Settings::fallSpeed}));

    QFormLayout *wind = group_(I18n::tr("Wind"));
    wind->addRow(I18n::tr("Strength"), slider({QString(), I18n::tr("0 — no wind"), 0, 200, 1,
                                                 [](double v) { return I18n::tr("%1 px/s").arg(std::lround(v)); },
                                                 &Settings::windStrength}));
    wind->addRow(I18n::tr("Gustiness"), slider({QString(), I18n::tr("How random the wind is: steady or with sharp gusts"), 0,
                                                          1, 0.05, percent, &Settings::windGustiness}));
    wind->addRow(I18n::tr("Direction"), slider({QString(), QString(), -1, 1, 0.05, direction, &Settings::windDirection}));

    QFormLayout *drift = group_(I18n::tr("Drifts"));
    m_mode = new QComboBox;
    m_mode->addItem(I18n::tr("On all windows"), int(AccumulateMode::AllWindows));
    m_mode->addItem(I18n::tr("Only on inactive windows"), int(AccumulateMode::InactiveOnly));
    m_mode->addItem(I18n::tr("Only on the active window"), int(AccumulateMode::ActiveOnly));
    m_mode->addItem(I18n::tr("Nowhere"), int(AccumulateMode::Off));
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.accumulateMode = static_cast<AccumulateMode>(m_mode->currentData().toInt());
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_mode->setCurrentIndex(m_mode->findData(int(m_settings.accumulateMode)));
    });
    drift->addRow(I18n::tr("Snow sticks to"), m_mode);
    drift->addRow(I18n::tr("Accumulation speed"), slider({QString(), QString(), 0, 5, 0.1, times, &Settings::accumulation}));
    drift->addRow(I18n::tr("Maximum drift height"), slider({QString(), QString(), 2, 120, 1, px, &Settings::maxDriftHeight}));
    m_ground = new QCheckBox(I18n::tr("Snow settles on the panel and the bottom of the screen"));
    connect(m_ground, &QCheckBox::toggled, this, [this](bool on) {
        m_settings.groundEnabled = on;
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_ground->setChecked(m_settings.groundEnabled);
    });
    drift->addRow(QString(), m_ground);
    drift->addRow(I18n::tr("Snow height at the bottom"), slider({QString(), QString(), 2, 120, 1, px, &Settings::maxGroundHeight}));
    drift->addRow(I18n::tr("Melting"), slider({QString(), I18n::tr("How many pixels per minute the snow sinks"), 0, 60, 0.5,
                                                    [](double v) { return I18n::tr("%1 px/min").arg(v, 0, 'f', 1); },
                                                    &Settings::meltRate}));
    drift->addRow(I18n::tr("Shake sensitivity"),
                  slider({QString(), I18n::tr("Higher: snow falls off even when a window is just dragged quickly"), 0, 1, 0.05, percent,
                          &Settings::shakeSensitivity}));

    QFormLayout *look = group_(I18n::tr("Appearance"));
    m_layer = new QComboBox;
    m_layer->addItem(I18n::tr("Above windows"), int(SnowLayer::AboveWindows));
    m_layer->addItem(I18n::tr("Only on the desktop, behind windows"), int(SnowLayer::BehindWindows));
    connect(m_layer, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.layer = static_cast<SnowLayer>(m_layer->currentData().toInt());
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_layer->setCurrentIndex(m_layer->findData(int(m_settings.layer)));
    });
    look->addRow(I18n::tr("Where snow falls"), m_layer);
    look->setRowVisible(m_layer, m_control.supportsBehindWindows()); // Windows: snow is always drawn above windows
    m_fullscreen = new QCheckBox(I18n::tr("Hide snow over fullscreen windows and games"));
    connect(m_fullscreen, &QCheckBox::toggled, this, [this](bool on) {
        m_settings.hideOverFullscreen = on;
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_fullscreen->setChecked(m_settings.hideOverFullscreen);
    });
    look->addRow(QString(), m_fullscreen);
    m_theme = new QComboBox;
    m_theme->addItem(I18n::tr("As in the system"), int(Theme::System));
    m_theme->addItem(I18n::tr("Light"), int(Theme::Light));
    m_theme->addItem(I18n::tr("Dark"), int(Theme::Dark));
    connect(m_theme, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.theme = static_cast<Theme>(m_theme->currentData().toInt());
        applyTheme(m_settings.theme);
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_theme->setCurrentIndex(m_theme->findData(int(m_settings.theme)));
    });
    look->addRow(I18n::tr("Theme of this window"), m_theme);
    m_language = new QComboBox;
    m_language->addItem(QStringLiteral("English"), int(Language::English)); // each language under its own name
    m_language->addItem(QStringLiteral("Українська"), int(Language::Ukrainian));
    connect(m_language, &QComboBox::currentIndexChanged, this, [this] {
        const auto lang = static_cast<Language>(m_language->currentData().toInt());
        if (m_syncing || lang == m_settings.language) {
            return;
        }
        m_settings.language = lang;
        save();
        const Language before = currentLanguage();
        if (applyLanguage(lang) != before) {
            Q_EMIT languageChanged();
        }
    });
    m_syncers.push_back([this] {
        m_language->setCurrentIndex(m_language->findData(int(m_settings.language)));
    });
    look->addRow(I18n::tr("Language"), m_language);
#ifndef Q_OS_WIN
    // The overlay engine is a background process: offer to start it at login (the KWin effect starts with KWin).
    m_autostart = new QCheckBox(I18n::tr("Start Snowfall at login"));
    m_autostart->setObjectName(QStringLiteral("autostart"));
    m_autostart->setChecked(Autostart::isEnabled());
    connect(m_autostart, &QCheckBox::toggled, this, [](bool on) {
        Autostart::setEnabled(on);
    });
    look->addRow(QString(), m_autostart);
    look->setRowVisible(m_autostart, m_control.engineInfo().engine == QLatin1String("overlay"));
#endif

    QFormLayout *updates = group_(I18n::tr("Updates"));
    m_updater = new Updater(this);
    const InstallKind installKind = m_updater->installKind();
    m_autoUpdate = new QCheckBox(I18n::tr("Check for new versions once a day (asks GitHub)"));
    m_autoInstall = new QCheckBox(I18n::tr("Install updates automatically when no password is needed"));
    m_autoInstall->setObjectName(QStringLiteral("autoInstall"));
    if (installKind == InstallKind::WindowsPortable) {
        m_autoInstall->setToolTip(I18n::tr("The portable version cannot replace its own folder while it runs: new versions are only announced."));
    } else if (!Update::installsWithoutPassword(installKind)) {
        m_autoInstall->setToolTip(I18n::tr("Installing a system package always asks for your password, so new versions are only announced."));
    }
    auto syncAutoInstall = [this, installKind] {
        m_autoInstall->setEnabled(m_settings.checkUpdates && Update::installsWithoutPassword(installKind));
    };
    connect(m_autoUpdate, &QCheckBox::toggled, this, [this, syncAutoInstall](bool on) {
        m_settings.checkUpdates = on;
        syncAutoInstall();
        scheduleSave();
    });
    connect(m_autoInstall, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_syncing) {
            m_settings.autoInstallUpdates = on;
            scheduleSave();
        }
    });
    m_syncers.push_back([this, syncAutoInstall] {
        m_autoUpdate->setChecked(m_settings.checkUpdates);
        m_autoInstall->setChecked(m_settings.autoInstallUpdates);
        syncAutoInstall();
    });
    updates->addRow(QString(), m_autoUpdate);
    updates->addRow(QString(), m_autoInstall);
    auto *updateRow = new QHBoxLayout;
    m_checkUpdate = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), I18n::tr("Check for updates"));
    m_installUpdate = new QPushButton(QIcon::fromTheme(QStringLiteral("system-software-update")), QString());
    m_installUpdate->setObjectName(QStringLiteral("installUpdate"));
    m_installUpdate->hide();
    m_updateState = new QLabel;
    m_updateState->setObjectName(QStringLiteral("updateState"));
    m_updateState->setWordWrap(true);
    updateRow->addWidget(m_checkUpdate);
    updateRow->addWidget(m_installUpdate);
    updateRow->addWidget(m_updateState, 1);
    updates->addRow(updateRow);
    connect(m_checkUpdate, &QPushButton::clicked, this, &SettingsWindow::checkForUpdates);
    connect(m_updater, &Updater::upToDate, this, [this] {
        m_updateState->setText(I18n::tr("You have the latest version."));
    });
    connect(m_updater, &Updater::failed, this, [this](const QString &error) {
        m_autoInstalling = false;
        m_updateState->setText(error);
        m_installUpdate->setEnabled(true);
    });
    connect(m_updater, &Updater::available, this, [this](const ReleaseInfo &release) {
        m_release = release;
        QString text = I18n::tr("Version %1 is available.").arg(release.version);
        if (!release.pageOnlyReason.isEmpty()) {
            text += QLatin1Char(' ') + release.pageOnlyReason;
        }
        m_updateState->setText(text);
        m_installUpdate->setText(release.package.isValid() ? I18n::tr("Update to %1").arg(release.version) : I18n::tr("Download %1…").arg(release.version));
        m_installUpdate->show();
        if (m_automaticCheck && Update::shouldInstallAutomatically(m_settings, m_updater->installKind(), release)) {
            m_autoInstalling = true;
            m_installUpdate->setEnabled(false);
            m_updateState->setText(I18n::tr("Downloading…"));
            m_updater->install(release, InstallMode::Automatic);
        }
        m_automaticCheck = false;
    });
    connect(m_updater, &Updater::progress, this, [this](int percent) {
        m_updateState->setText(I18n::tr("Downloading… %1 %").arg(percent));
    });
    connect(m_installUpdate, &QPushButton::clicked, this, [this] {
        if (m_release.package.isValid()) {
            m_installUpdate->setEnabled(false);
            m_updateState->setText(I18n::tr("Downloading…"));
        }
        m_updater->install(m_release);
    });
    connect(m_updater, &Updater::installStarted, this, [this] {
        m_updateState->setText(I18n::tr("Installing version %1…").arg(m_release.version));
    });
    connect(m_updater, &Updater::installed, this, [this] {
        m_control.restart(); // run the new effect now, no logging out
        m_installUpdate->hide();
        m_updateState->setText(m_autoInstalling ? I18n::tr("Snowfall updated to %1").arg(m_release.version)
                                                : I18n::tr("Updated to %1. Reopen this window to see the new version.").arg(m_release.version));
        m_autoInstalling = false;
    });
    fl->addStretch(1);

    // Footer actions
    auto *footer = new QHBoxLayout;
    auto *shake = new QPushButton(QIcon::fromTheme(QStringLiteral("transform-move")), I18n::tr("Shake all"));
    shake->setToolTip(I18n::tr("Shake the snow off all windows"));
    connect(shake, &QPushButton::clicked, this, [this] {
        m_control.shakeAll();
    });
    auto *clear = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-clear-all")), I18n::tr("Clear all snow"));
    connect(clear, &QPushButton::clicked, this, [this] {
        m_control.clearAll();
    });
    auto *restart = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), I18n::tr("Restart"));
#ifdef Q_OS_WIN
    restart->setToolTip(I18n::tr("Restart the snow"));
#else
    restart->setToolTip(I18n::tr("Restart the effect: pick up a newly installed version without logging out"));
#endif
    connect(restart, &QPushButton::clicked, this, [this] {
        if (!m_control.restart()) {
            QMessageBox::warning(this, windowTitle(), m_control.lastError());
        } else if (const QString v = m_control.runningVersion(); !v.isEmpty() && v != QStringLiteral(SNOWFALL_VERSION)) {
            QMessageBox::information(this, windowTitle(),
                                     I18n::tr("Effect version %1 is running, %2 is installed. This old version cannot update on the fly — log out and back in (only once).")
                                         .arg(v, QStringLiteral(SNOWFALL_VERSION)));
        }
        refreshState();
    });
    auto *reset = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-undo")), I18n::tr("Defaults"));
    connect(reset, &QPushButton::clicked, this, [this] {
        Settings d;
        d.theme = m_settings.theme; // keep the chosen window theme and language
        d.language = m_settings.language;
        setSettings(d);
    });
    auto *close = new QPushButton(I18n::tr("Close"));
    connect(close, &QPushButton::clicked, this, &QWidget::close);
    footer->addWidget(shake);
    footer->addWidget(clear);
    footer->addWidget(restart);
    footer->addStretch(1);
    footer->addWidget(reset);
    footer->addWidget(close);
    col->addLayout(footer);

    // Version line: the installed app and the effect KWin is actually running (they differ until a restart).
    m_version = new QLabel;
    m_version->setObjectName(QStringLiteral("version"));
    m_version->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_version->setEnabled(false); // muted text
    col->addWidget(m_version);
#ifndef Q_OS_WIN
    m_engine = new QLabel;
    m_engine->setObjectName(QStringLiteral("engine"));
    m_engine->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_engine->setWordWrap(true);
    m_engine->setEnabled(false); // muted text
    col->addWidget(m_engine);
#endif

    // Help side panel
    m_help = new QTextBrowser;
    m_help->setObjectName(QStringLiteral("helpPanel"));
    m_help->setHtml(helpHtml());
    m_help->setOpenExternalLinks(false);
    m_help->setMinimumWidth(340);
    m_help->setMaximumWidth(420);
    m_help->hide();
    outer->addWidget(m_help);

    syncFormFromSettings();
    QTimer::singleShot(1500, this, [this] {
        if (m_settings.checkUpdates && !m_updater->isBusy() && Update::dueForDailyCheck()) {
            m_updateState->setText(I18n::tr("Checking…"));
            m_automaticCheck = true;
            m_updater->check();
        }
    });

    m_stateTimer = new QTimer(this);
    m_stateTimer->setInterval(2000);
    connect(m_stateTimer, &QTimer::timeout, this, &SettingsWindow::refreshState);
    m_stateTimer->start();
    refreshState();

    qApp->installEventFilter(this);
    resize(640, 760);
}

QWidget *SettingsWindow::slider(const SliderSpec &spec)
{
    auto *w = new QWidget;
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    auto *s = new QSlider(Qt::Horizontal);
    const int steps = static_cast<int>(std::lround((spec.max - spec.min) / spec.step));
    s->setRange(0, steps);
    s->setPageStep(std::max(1, steps / 10));
    auto *value = new QLabel;
    value->setMinimumWidth(110);
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (!spec.hint.isEmpty()) {
        s->setToolTip(spec.hint);
        w->setToolTip(spec.hint);
    }
    l->addWidget(s, 1);
    l->addWidget(value);
    auto field = spec.field;
    auto format = spec.format;
    const double min = spec.min, step = spec.step;
    connect(s, &QSlider::valueChanged, this, [this, s, value, field, format, min, step](int pos) {
        const double v = min + pos * step;
        value->setText(format(v));
        if (!m_syncing) {
            m_settings.*field = v;
            scheduleSave();
        }
        Q_UNUSED(s);
    });
    m_syncers.push_back([this, s, value, field, format, min, step] {
        const int pos = static_cast<int>(std::lround((m_settings.*field - min) / step));
        s->setValue(pos);
        value->setText(format(m_settings.*field));
    });
    return w;
}

void SettingsWindow::syncFormFromSettings()
{
    m_syncing = true;
    for (const auto &sync : m_syncers) {
        sync();
    }
    m_syncing = false;
}

void SettingsWindow::setSettings(const Settings &s)
{
    m_settings = s;
    m_settings.sanitize();
    syncFormFromSettings();
    applyTheme(m_settings.theme);
    scheduleSave();
}

void SettingsWindow::scheduleSave()
{
    if (!m_syncing) {
        m_saveTimer->start();
    }
}

void SettingsWindow::save()
{
    auto store = openSettingsStore();
    m_settings.save(*store);
    store->sync();
    m_control.reconfigure();
}

void SettingsWindow::refreshState()
{
    const bool loaded = m_control.isLoaded();
    const QString error = m_control.lastError();
    const bool available = error.isEmpty() && (loaded || m_control.isAvailable());
    m_toggle->setChecked(loaded);
    m_toggle->setText(loaded ? I18n::tr("Snow is falling") : I18n::tr("Snow is off"));
    m_toggle->setEnabled(available);
    if (!error.isEmpty()) {
        m_state->setText(error);
    } else if (!available) {
        m_state->setText(m_control.unavailableText());
    } else {
        m_state->setText(loaded ? I18n::tr("Changes apply immediately.") : I18n::tr("Click to turn the snow on."));
    }

    const QString running = loaded ? m_control.runningVersion() : QString();
    QString version = I18n::tr("Version %1").arg(QStringLiteral(SNOWFALL_VERSION));
    if (!running.isEmpty() && running != QStringLiteral(SNOWFALL_VERSION)) {
        version += I18n::tr(" · effect %1 is running now — click “Restart”").arg(running);
        m_version->setEnabled(true);
    } else {
        m_version->setEnabled(false);
    }
    m_version->setText(version);
#ifndef Q_OS_WIN
    const SnowBackend::EngineInfo engine = m_control.engineInfo();
    if (engine.engine == QLatin1String("kwin-effect")) {
        m_engine->setText(I18n::tr("Drawn by the KWin effect"));
    } else if (!engine.surface.isEmpty()) {
        m_engine->setText(I18n::tr("Drawn by Snowfall over the windows (%1, windows: %2)").arg(engine.surface, engine.windowSource));
    } else {
        m_engine->setText(I18n::tr("Drawn by Snowfall over the windows"));
    }
    // GNOME tells no program where the windows are; Snowfall's small Shell extension does. Offered until it works.
    const bool gnome = qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("GNOME"), Qt::CaseInsensitive);
    const bool sourceKnown = !engine.windowSource.isEmpty() && engine.windowSource != QLatin1String("detecting");
    if (engine.engine == QLatin1String("overlay") && gnome && sourceKnown && engine.windowSource != QLatin1String("gnome")) {
        const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        const bool installed = QFile::exists(dataHome + QStringLiteral("/gnome-shell/extensions/%1/metadata.json")
                                                 .arg(QString::fromLatin1(Linux::GnomeExtensionUuid)));
        m_gnomeText->setText(installed ? I18n::tr("The GNOME Shell extension is installed. Log out and back in once — then snow piles up on windows too.")
                                       : I18n::tr("Snow lies only on the ground: GNOME does not tell other programs where windows are. A small GNOME Shell extension from Snowfall does."));
        m_gnomeButton->setVisible(!installed);
        m_gnomeBanner->show();
    } else {
        m_gnomeBanner->hide();
    }
#endif

#ifdef Q_OS_WIN
    m_banner->hide(); // the snow engine is part of the program: nothing to install separately
#else
    UserInstall install;
    if (!available && UserInstall::isPortable() && !install.isInstalled()) {
        m_bannerText->setText(I18n::tr("Portable mode: for KWin to draw the snow, the effect has to be copied into your home folder once (no administrator password needed)."));
        m_bannerButton->show();
        m_banner->show();
    } else if (!available && install.isInstalled()) {
        m_bannerText->setText(I18n::tr("The effect is installed in your home folder. Log out and back in — then KWin will see it."));
        m_bannerButton->hide();
        m_banner->show();
    } else if (!available) {
        m_bannerText->setText(I18n::tr("The effect is not installed. Install the snowfall package (.deb) or run the AppImage."));
        m_bannerButton->hide();
        m_banner->show();
    } else {
        m_banner->hide();
    }
#endif
}

void SettingsWindow::toggleEffect()
{
    const bool want = m_toggle->isChecked();
    if (!m_control.setEnabled(want)) {
        QMessageBox::warning(this, windowTitle(), m_control.lastError());
    }
    refreshState();
}

void SettingsWindow::installGnomeExtension()
{
#ifndef Q_OS_WIN
    QString error;
    if (!Linux::installGnomeExtensionForUser(&error)) {
        QMessageBox::warning(this, windowTitle(), error);
    } else {
        QMessageBox::information(this, windowTitle(), I18n::tr("Done. Log out and back in once — then snow piles up on windows too."));
    }
#endif
    refreshState();
}

void SettingsWindow::offerUserInstall()
{
#ifndef Q_OS_WIN
    UserInstall install;
    const QString text = I18n::tr("This will be created (only in your home folder):\n\n• %1\n\nAll of it can be removed with "
                                  "“snowfall uninstall-user”.\nAfter installing, log out and back in.")
                             .arg(install.plan().join(QStringLiteral("\n• ")));
    if (QMessageBox::question(this, I18n::tr("Install Snowfall for me"), text, QMessageBox::Yes | QMessageBox::Cancel)
        != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!install.install(&error)) {
        QMessageBox::warning(this, windowTitle(), error);
    } else {
        m_control.setEnabled(true); // remembered in kwinrc, takes effect after re-login
        QMessageBox::information(this, windowTitle(),
                                 I18n::tr("Done. Log out and back in — the snow will start by itself."));
    }
#endif
    refreshState();
}

void SettingsWindow::checkForUpdates()
{
    m_automaticCheck = false;
    m_updateState->setText(I18n::tr("Checking…"));
    m_updater->check();
}

bool SettingsWindow::isHelpVisible() const
{
    return m_help->isVisible();
}

void SettingsWindow::setHelpVisible(bool visible)
{
    m_help->setVisible(visible);
    if (visible) {
        resize(std::max(width(), 640 + m_help->minimumWidth()), height());
        m_help->setFocus();
    }
}

void SettingsWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F1) {
        setHelpVisible(!isHelpVisible());
        return;
    }
    if (event->key() == Qt::Key_Escape && isHelpVisible()) {
        setHelpVisible(false);
        return;
    }
    QWidget::keyPressEvent(event);
}

bool SettingsWindow::eventFilter(QObject *watched, QEvent *event)
{
    // While the help is open, page shortcuts (sliders' arrow keys etc.) must not fire outside the help panel.
    if (event->type() == QEvent::KeyPress && isHelpVisible()) {
        auto *ke = static_cast<QKeyEvent *>(event);
        if (ke->key() == Qt::Key_F1 || ke->key() == Qt::Key_Escape) {
            keyPressEvent(ke);
            return true;
        }
        auto *w = qobject_cast<QWidget *>(watched);
        if (w && w != m_help && !m_help->isAncestorOf(w) && isAncestorOf(w)) {
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace Snowfall
