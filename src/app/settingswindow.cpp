#include "settingswindow.h"
#include "userinstall.h"

#include <KConfigGroup>
#include <KSharedConfig>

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
        return QStringLiteral("в обидва боки");
    }
    return QStringLiteral("%1 %2 %").arg(v < 0 ? QStringLiteral("вліво") : QStringLiteral("вправо")).arg(std::lround(std::abs(v) * 100));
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
    QFile f(QStringLiteral(":/help/settings_uk.html"));
    f.open(QIODevice::ReadOnly);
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
    setWindowTitle(QStringLiteral("Снігопад %1 — налаштування").arg(QStringLiteral(SNOWFALL_VERSION)));
    setWindowIcon(QIcon::fromTheme(QStringLiteral("org.tequrity.snowfall"), QIcon::fromTheme(QStringLiteral("weather-snow"))));

    KSharedConfig::Ptr config = KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig);
    KConfigGroup group = config->group(configGroupName());
    if (Settings::migrate(group)) {
        config->sync();
    }
    m_settings.load(group);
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
    help->setToolTip(QStringLiteral("Довідка (F1)"));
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
    m_bannerButton = new QPushButton(QStringLiteral("Встановити для мене…"));
    connect(m_bannerButton, &QPushButton::clicked, this, &SettingsWindow::offerUserInstall);
    bl->addWidget(m_bannerText, 1);
    bl->addWidget(m_bannerButton);
    m_banner->hide();
    col->addWidget(m_banner);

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

    QFormLayout *snow = group_(QStringLiteral("Снігопад"));
    snow->addRow(QStringLiteral("Густота"), slider({QString(), QStringLiteral("Скільки сніжинок у повітрі"), 10, 500, 5,
                                                    [](double v) { return QStringLiteral("%1 / Мпікс").arg(std::lround(v)); },
                                                    &Settings::density}));
    snow->addRow(QStringLiteral("Розмір сніжинок"), slider({QString(), QString(), 0.4, 3.0, 0.1, times, &Settings::flakeSize}));
    snow->addRow(QStringLiteral("Швидкість падіння"), slider({QString(), QString(), 0.2, 4.0, 0.1, times, &Settings::fallSpeed}));

    QFormLayout *wind = group_(QStringLiteral("Вітер"));
    wind->addRow(QStringLiteral("Сила"), slider({QString(), QStringLiteral("0 — безвітря"), 0, 200, 1,
                                                 [](double v) { return QStringLiteral("%1 px/с").arg(std::lround(v)); },
                                                 &Settings::windStrength}));
    wind->addRow(QStringLiteral("Поривчастість"), slider({QString(), QStringLiteral("Наскільки вітер рандомний: рівний чи з різкими поривами"), 0,
                                                          1, 0.05, percent, &Settings::windGustiness}));
    wind->addRow(QStringLiteral("Напрямок"), slider({QString(), QString(), -1, 1, 0.05, direction, &Settings::windDirection}));

    QFormLayout *drift = group_(QStringLiteral("Замети"));
    m_mode = new QComboBox;
    m_mode->addItem(QStringLiteral("На всіх вікнах"), int(AccumulateMode::AllWindows));
    m_mode->addItem(QStringLiteral("Лише на неактивних"), int(AccumulateMode::InactiveOnly));
    m_mode->addItem(QStringLiteral("Лише на активному"), int(AccumulateMode::ActiveOnly));
    m_mode->addItem(QStringLiteral("Не налипає"), int(AccumulateMode::Off));
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.accumulateMode = static_cast<AccumulateMode>(m_mode->currentData().toInt());
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_mode->setCurrentIndex(m_mode->findData(int(m_settings.accumulateMode)));
    });
    drift->addRow(QStringLiteral("Налипання на вікна"), m_mode);
    drift->addRow(QStringLiteral("Швидкість накопичення"), slider({QString(), QString(), 0, 5, 0.1, times, &Settings::accumulation}));
    drift->addRow(QStringLiteral("Найбільша висота замету"), slider({QString(), QString(), 2, 120, 1, px, &Settings::maxDriftHeight}));
    m_ground = new QCheckBox(QStringLiteral("Сніг лягає на панель і низ екрана"));
    connect(m_ground, &QCheckBox::toggled, this, [this](bool on) {
        m_settings.groundEnabled = on;
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_ground->setChecked(m_settings.groundEnabled);
    });
    drift->addRow(QString(), m_ground);
    drift->addRow(QStringLiteral("Висота снігу внизу"), slider({QString(), QString(), 2, 120, 1, px, &Settings::maxGroundHeight}));
    drift->addRow(QStringLiteral("Танення"), slider({QString(), QStringLiteral("На скільки пікселів за хвилину осідає сніг"), 0, 60, 0.5,
                                                    [](double v) { return QStringLiteral("%1 px/хв").arg(v, 0, 'f', 1); },
                                                    &Settings::meltRate}));
    drift->addRow(QStringLiteral("Чутливість до струшування"),
                  slider({QString(), QStringLiteral("Більше — сніг злітає навіть від швидкого перетягування"), 0, 1, 0.05, percent,
                          &Settings::shakeSensitivity}));

    QFormLayout *look = group_(QStringLiteral("Вигляд"));
    m_layer = new QComboBox;
    m_layer->addItem(QStringLiteral("Поверх вікон"), int(SnowLayer::AboveWindows));
    m_layer->addItem(QStringLiteral("Лише на стільниці, за вікнами"), int(SnowLayer::BehindWindows));
    connect(m_layer, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.layer = static_cast<SnowLayer>(m_layer->currentData().toInt());
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_layer->setCurrentIndex(m_layer->findData(int(m_settings.layer)));
    });
    look->addRow(QStringLiteral("Де падає сніг"), m_layer);
    m_fullscreen = new QCheckBox(QStringLiteral("Ховати сніг над повноекранними вікнами та іграми"));
    connect(m_fullscreen, &QCheckBox::toggled, this, [this](bool on) {
        m_settings.hideOverFullscreen = on;
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_fullscreen->setChecked(m_settings.hideOverFullscreen);
    });
    look->addRow(QString(), m_fullscreen);
    m_theme = new QComboBox;
    m_theme->addItem(QStringLiteral("Як у системі"), int(Theme::System));
    m_theme->addItem(QStringLiteral("Світла"), int(Theme::Light));
    m_theme->addItem(QStringLiteral("Темна"), int(Theme::Dark));
    connect(m_theme, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.theme = static_cast<Theme>(m_theme->currentData().toInt());
        applyTheme(m_settings.theme);
        scheduleSave();
    });
    m_syncers.push_back([this] {
        m_theme->setCurrentIndex(m_theme->findData(int(m_settings.theme)));
    });
    look->addRow(QStringLiteral("Тема цього вікна"), m_theme);
    fl->addStretch(1);

    // Footer actions
    auto *footer = new QHBoxLayout;
    auto *shake = new QPushButton(QIcon::fromTheme(QStringLiteral("transform-move")), QStringLiteral("Струсити все"));
    shake->setToolTip(QStringLiteral("Скинути сніг з усіх вікон"));
    connect(shake, &QPushButton::clicked, this, [this] {
        m_control.shakeAll();
    });
    auto *clear = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-clear-all")), QStringLiteral("Прибрати весь сніг"));
    connect(clear, &QPushButton::clicked, this, [this] {
        m_control.clearAll();
    });
    auto *restart = new QPushButton(QIcon::fromTheme(QStringLiteral("view-refresh")), QStringLiteral("Перезапустити"));
    restart->setToolTip(QStringLiteral("Перезапустити ефект: підхопити щойно встановлену нову версію без виходу з сесії"));
    connect(restart, &QPushButton::clicked, this, [this] {
        if (!m_control.restart()) {
            QMessageBox::warning(this, windowTitle(), m_control.lastError());
        } else if (const QString v = m_control.runningVersion(); !v.isEmpty() && v != QStringLiteral(SNOWFALL_VERSION)) {
            QMessageBox::information(this, windowTitle(),
                                     QStringLiteral("Працює версія ефекту %1, встановлено %2. Ця стара версія не вміє оновлюватися на ходу — "
                                                    "вийдіть із сесії та увійдіть знову (лише один раз).")
                                         .arg(v, QStringLiteral(SNOWFALL_VERSION)));
        }
        refreshState();
    });
    auto *reset = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-undo")), QStringLiteral("Типові значення"));
    connect(reset, &QPushButton::clicked, this, [this] {
        Settings d;
        d.theme = m_settings.theme; // keep the chosen window theme
        setSettings(d);
    });
    auto *close = new QPushButton(QStringLiteral("Закрити"));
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
    KSharedConfig::Ptr config = KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig);
    KConfigGroup group = config->group(configGroupName());
    m_settings.save(group);
    config->sync();
    m_control.reconfigure();
}

void SettingsWindow::refreshState()
{
    const bool loaded = m_control.isLoaded();
    const QString error = m_control.lastError();
    const bool available = error.isEmpty() && (loaded || m_control.isAvailable());
    m_toggle->setChecked(loaded);
    m_toggle->setText(loaded ? QStringLiteral("Сніг іде") : QStringLiteral("Сніг вимкнено"));
    m_toggle->setEnabled(available);
    if (!error.isEmpty()) {
        m_state->setText(error);
    } else if (!available) {
        m_state->setText(QStringLiteral("Ефект не знайдено в KWin."));
    } else {
        m_state->setText(loaded ? QStringLiteral("Зміни застосовуються одразу.") : QStringLiteral("Натисніть, щоб увімкнути сніг."));
    }

    const QString running = loaded ? m_control.runningVersion() : QString();
    QString version = QStringLiteral("Версія %1").arg(QStringLiteral(SNOWFALL_VERSION));
    if (!running.isEmpty() && running != QStringLiteral(SNOWFALL_VERSION)) {
        version += QStringLiteral(" · зараз працює ефект %1 — натисніть «Перезапустити»").arg(running);
        m_version->setEnabled(true);
    } else {
        m_version->setEnabled(false);
    }
    m_version->setText(version);

    UserInstall install;
    if (!available && UserInstall::isPortable() && !install.isInstalled()) {
        m_bannerText->setText(QStringLiteral("Портативний режим: щоб KWin міг малювати сніг, ефект треба один раз скопіювати "
                                             "у вашу домашню теку (без пароля адміністратора)."));
        m_bannerButton->show();
        m_banner->show();
    } else if (!available && install.isInstalled()) {
        m_bannerText->setText(QStringLiteral("Ефект встановлено в домашню теку. Вийдіть із сесії та увійдіть знову — "
                                             "після цього KWin його побачить."));
        m_bannerButton->hide();
        m_banner->show();
    } else if (!available) {
        m_bannerText->setText(QStringLiteral("Ефект не встановлено. Встановіть пакет snowfall (.deb) або запустіть AppImage."));
        m_bannerButton->hide();
        m_banner->show();
    } else {
        m_banner->hide();
    }
}

void SettingsWindow::toggleEffect()
{
    const bool want = m_toggle->isChecked();
    if (!m_control.setEnabled(want)) {
        QMessageBox::warning(this, windowTitle(), m_control.lastError());
    }
    refreshState();
}

void SettingsWindow::offerUserInstall()
{
    UserInstall install;
    const QString text = QStringLiteral("Буде створено (лише у вашій домашній теці):\n\n• ") + install.plan().join(QStringLiteral("\n• "))
        + QStringLiteral("\n\nВидалити все це можна командою «snowfall uninstall-user».\nПісля встановлення вийдіть із сесії та увійдіть знову.");
    if (QMessageBox::question(this, QStringLiteral("Встановити Снігопад для мене"), text, QMessageBox::Yes | QMessageBox::Cancel)
        != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!install.install(&error)) {
        QMessageBox::warning(this, windowTitle(), error);
    } else {
        m_control.setEnabled(true); // remembered in kwinrc, takes effect after re-login
        QMessageBox::information(this, windowTitle(),
                                 QStringLiteral("Готово. Вийдіть із сесії та увійдіть знову — сніг почне падати сам."));
    }
    refreshState();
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
