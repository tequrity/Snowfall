#include <QLabel>
#include "settingswindow.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QSignalSpy>
#include <QSlider>
#include <QTest>
#include <QTextBrowser>

using namespace Snowfall;

class TestSettingsWindow : public QObject
{
    Q_OBJECT
private:
    static Settings stored()
    {
        KSharedConfig::Ptr cfg = KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig);
        cfg->reparseConfiguration();
        Settings s;
        s.load(cfg->group(configGroupName()));
        return s;
    }
    static void wipeConfig()
    {
        const QString dir = qEnvironmentVariable("XDG_CONFIG_HOME");
        QVERIFY(!dir.isEmpty() && dir.contains(QStringLiteral("test-config")));
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);
        KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig)->reparseConfiguration();
    }
    static void shoot(QWidget &w, const QString &name)
    {
        const QString dir = qEnvironmentVariable("SNOWFALL_SCREENSHOT_DIR");
        if (!dir.isEmpty()) {
            QDir().mkpath(dir);
            QVERIFY(w.grab().save(dir + QLatin1Char('/') + name));
        }
    }

private Q_SLOTS:
    void init()
    {
        wipeConfig();
    }
    void opensWithDefaultsOnAFreshConfig()
    {
        SettingsWindow w;
        QCOMPARE(w.settings(), Settings());
    }
    void movingASliderSavesTheValue()
    {
        SettingsWindow w;
        w.show();
        auto sliders = w.findChildren<QSlider *>();
        QVERIFY(!sliders.isEmpty());
        QSlider *density = sliders.first(); // first slider = density
        density->setValue(density->maximum());
        QTRY_COMPARE_WITH_TIMEOUT(stored().density, 500.0, 2000);
    }
    void changingTheModeIsSaved()
    {
        SettingsWindow w;
        auto combos = w.findChildren<QComboBox *>();
        QComboBox *mode = combos.first();
        mode->setCurrentIndex(mode->findData(int(AccumulateMode::InactiveOnly)));
        QTRY_COMPARE_WITH_TIMEOUT(stored().accumulateMode, AccumulateMode::InactiveOnly, 2000);
    }
    void resetRestoresDefaultsButKeepsTheme()
    {
        SettingsWindow w;
        Settings s;
        s.density = 300;
        s.theme = Theme::Dark;
        w.setSettings(s);
        QPushButton *reset = nullptr;
        for (QPushButton *b : w.findChildren<QPushButton *>()) {
            if (b->text() == QStringLiteral("Типові значення")) {
                reset = b;
            }
        }
        QVERIFY(reset);
        reset->click();
        QCOMPARE(w.settings().density, Settings().density);
        QCOMPARE(w.settings().theme, Theme::Dark);
        QTRY_COMPARE_WITH_TIMEOUT(stored().density, Settings().density, 2000);
    }
    void f1TogglesTheHelpPanel()
    {
        SettingsWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(!w.isHelpVisible());
        QTest::keyClick(&w, Qt::Key_F1);
        QVERIFY(w.isHelpVisible());
        auto *help = w.findChild<QTextBrowser *>(QStringLiteral("helpPanel"));
        QVERIFY(help->toPlainText().contains(QStringLiteral("Що це за сторінка")));
        QVERIFY(help->toPlainText().contains(QStringLiteral("Якщо щось пішло не так")));
        QTest::keyClick(&w, Qt::Key_F1);
        QVERIFY(!w.isHelpVisible());
    }
    void pageKeysDoNothingWhileHelpIsOpen()
    {
        SettingsWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSlider *s = w.findChildren<QSlider *>().first();
        s->setFocus();
        const int before = s->value();
        w.setHelpVisible(true);
        QTest::keyClick(s, Qt::Key_Right);
        QCOMPARE(s->value(), before);
        w.setHelpVisible(false);
        s->setFocus();
        QTest::keyClick(s, Qt::Key_Right);
        QVERIFY(s->value() != before);
    }
    void versionIsShownInTitleAndWindow()
    {
        SettingsWindow w;
        QVERIFY(w.windowTitle().contains(QStringLiteral(SNOWFALL_VERSION)));
        auto *label = w.findChild<QLabel *>(QStringLiteral("version"));
        QVERIFY(label);
        QVERIFY(label->text().contains(QStringLiteral(SNOWFALL_VERSION)));
    }
    void windowWorksWithoutKWin()
    {
        // The test bus has no KWin: toggle must be disabled and say why, not crash.
        SettingsWindow w;
        auto buttons = w.findChildren<QPushButton *>();
        QVERIFY(std::any_of(buttons.begin(), buttons.end(), [](QPushButton *b) {
            return b->isCheckable() && !b->isEnabled();
        }));
    }
    void screenshots()
    {
        for (Theme t : {Theme::Light, Theme::Dark}) {
            SettingsWindow w;
            Settings s;
            s.theme = t;
            w.setSettings(s);
            w.resize(640, 820);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            const QString suffix = t == Theme::Light ? QStringLiteral("light") : QStringLiteral("dark");
            shoot(w, QStringLiteral("settings-%1.png").arg(suffix));
            w.setHelpVisible(true);
            w.resize(1010, 820);
            QTest::qWait(50);
            shoot(w, QStringLiteral("settings-help-%1.png").arg(suffix));
        }
        SettingsWindow::applyTheme(Theme::System);
    }
};

QTEST_MAIN(TestSettingsWindow)
#include "test_settingswindow.moc"
