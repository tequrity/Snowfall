#include <QLabel>
#include "settingswindow.h"
#include "settingsfile.h"
#include "i18n.h"
#include "language.h"

#ifndef Q_OS_WIN
#include <KConfigGroup>
#include <KSharedConfig>
#endif

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QSlider>
#include <QTest>
#include <QTextBrowser>
#include <QToolButton>

#include "look.h"

using namespace Snowfall;

class TestSettingsWindow : public QObject
{
    Q_OBJECT
private:
    static Settings stored()
    {
        Settings s;
        s.load(*openSettingsStore());
        return s;
    }
    static void wipeConfig()
    {
#ifdef Q_OS_WIN
        const QString dir = qEnvironmentVariable("APPDATA");
#else
        const QString dir = qEnvironmentVariable("XDG_CONFIG_HOME");
#endif
        QVERIFY(!dir.isEmpty() && dir.contains(QStringLiteral("test-config")));
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);
#ifndef Q_OS_WIN
        KSharedConfig::openConfig(configFileName(), KConfig::SimpleConfig)->reparseConfiguration();
#endif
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
        applyLanguage(Language::English);
    }
    void cleanupTestCase()
    {
        applyLanguage(Language::English);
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
        auto *mode = w.findChild<QComboBox *>(QStringLiteral("accumulateMode"));
        QVERIFY(mode);
        mode->setCurrentIndex(mode->findData(int(AccumulateMode::InactiveOnly)));
        QTRY_COMPARE_WITH_TIMEOUT(stored().accumulateMode, AccumulateMode::InactiveOnly, 2000);
    }
    void firefliesStyleSetsTheEffects()
    {
        SettingsWindow w;
        auto *style = w.findChild<QComboBox *>(QStringLiteral("style"));
        QVERIFY(style);
        QCOMPARE(style->currentData().toInt(), int(Look::Style::Snow));
        style->setCurrentIndex(style->findData(int(Look::Style::Fireflies)));
        Settings want;
        Look::applyStyle(want, Look::Style::Fireflies);
        QCOMPARE(w.settings().motion, Motion::Hover);
        QCOMPARE(w.settings().flakeColor, want.flakeColor);
        QCOMPARE(w.findChild<QComboBox *>(QStringLiteral("motion"))->currentData().toInt(), int(Motion::Hover));
        QTRY_COMPARE_WITH_TIMEOUT(stored().motion, Motion::Hover, 2000);
        QCOMPARE(stored().glow, want.glow);
    }
    void changingAnEffectMakesTheStyleCustom()
    {
        SettingsWindow w;
        auto *style = w.findChild<QComboBox *>(QStringLiteral("style"));
        style->setCurrentIndex(style->findData(int(Look::Style::Garland)));
        auto *sync = w.findChild<QComboBox *>(QStringLiteral("pulseSync"));
        sync->setCurrentIndex(sync->findData(int(PulseSync::Together)));
        QCOMPARE(style->currentData().toInt(), int(Look::Style::Custom));
        QTRY_COMPARE_WITH_TIMEOUT(stored().pulseSync, PulseSync::Together, 2000);
        QCOMPARE(stored().colorMode, ColorMode::Multicolor); // the rest of the garland stays
    }
    void paletteSwatchSetsTheColour()
    {
        SettingsWindow w;
        w.show();
        auto *pink = w.findChild<QToolButton *>(QStringLiteral("swatch-FF8CC6"));
        QVERIFY(pink);
        pink->click();
        QVERIFY(pink->isChecked());
        QVERIFY(!w.findChild<QToolButton *>(QStringLiteral("swatch-FFFFFF"))->isChecked());
        QTRY_COMPARE_WITH_TIMEOUT(stored().flakeColor, 0xFF8CC6u, 2000);
        w.findChild<QToolButton *>(QStringLiteral("swatch-multicolor"))->click();
        QTRY_COMPARE_WITH_TIMEOUT(stored().colorMode, ColorMode::Multicolor, 2000);
        QVERIFY(!pink->isChecked());
    }
    void colourOutsideThePaletteShowsAsCustom()
    {
        SettingsWindow w;
        Settings s;
        s.flakeColor = 0x123456;
        w.setSettings(s);
        QVERIFY(w.findChild<QToolButton *>(QStringLiteral("swatch-custom"))->isChecked());
        for (QToolButton *b : w.findChildren<QToolButton *>()) {
            if (b->objectName().startsWith(QStringLiteral("swatch-")) && b->objectName() != QStringLiteral("swatch-custom")) {
                QVERIFY2(!b->isChecked(), qPrintable(b->objectName()));
            }
        }
    }
    void twinkleRowsAreOffWithoutTwinkling()
    {
        SettingsWindow w;
        auto *speed = w.findChild<QWidget *>(QStringLiteral("pulseSpeed"));
        auto *sync = w.findChild<QComboBox *>(QStringLiteral("pulseSync"));
        QVERIFY(!speed->isEnabled() && !sync->isEnabled()); // default: no twinkling
        Settings s;
        s.pulseDepth = 0.5;
        w.setSettings(s);
        QVERIFY(speed->isEnabled() && sync->isEnabled());
    }
    void resetRestoresDefaultsButKeepsTheme()
    {
        SettingsWindow w;
        Settings s;
        s.density = 300;
        s.theme = Theme::Dark;
        s.language = Language::English;
        w.setSettings(s);
        QPushButton *reset = nullptr;
        for (QPushButton *b : w.findChildren<QPushButton *>()) {
            if (b->text() == QStringLiteral("Defaults")) {
                reset = b;
            }
        }
        QVERIFY(reset);
        reset->click();
        QCOMPARE(w.settings().density, Settings().density);
        QCOMPARE(w.settings().theme, Theme::Dark);
        QCOMPARE(w.settings().language, Language::English);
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
        QVERIFY(help->toPlainText().contains(QStringLiteral("What this page is")));
        QVERIFY(help->toPlainText().contains(QStringLiteral("If something goes wrong")));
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
#ifdef Q_OS_WIN
    void behindWindowsChoiceIsHiddenOnWindows()
    {
        // An overlay always draws above windows: the "behind windows" choice must not be offered.
        SettingsWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const auto combos = w.findChildren<QComboBox *>();
        const auto layer = std::find_if(combos.begin(), combos.end(), [](QComboBox *c) {
            return c->objectName() == QLatin1String("layer");
        });
        QVERIFY(layer != combos.end());
        QVERIFY(!(*layer)->isVisible());
    }
#else
    void windowWorksWithoutKWin()
    {
        if (qEnvironmentVariable("SNOWFALL_ENGINE") == QLatin1String("overlay")) {
            QSKIP("the overlay engine is chosen: KWin is not used");
        }
        // The test bus has no KWin: toggle must be disabled and say why, not crash.
        SettingsWindow w;
        auto buttons = w.findChildren<QPushButton *>();
        QVERIFY(std::any_of(buttons.begin(), buttons.end(), [](QPushButton *b) {
            return b->isCheckable() && !b->isEnabled();
        }));
    }
    void overlayEngineHidesBehindWindowsAndOffersAutostart()
    {
        if (qEnvironmentVariable("SNOWFALL_ENGINE") != QLatin1String("overlay")) {
            QSKIP("only when the overlay engine is chosen");
        }
        // An overlay is above every window: "behind windows" cannot be honoured; the daemon can start at login.
        SettingsWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const auto combos = w.findChildren<QComboBox *>();
        const auto layer = std::find_if(combos.begin(), combos.end(), [](QComboBox *c) {
            return c->objectName() == QLatin1String("layer");
        });
        QVERIFY(layer != combos.end());
        QVERIFY(!(*layer)->isVisible());
        auto *autostart = w.findChild<QCheckBox *>(QStringLiteral("autostart"));
        QVERIFY(autostart && autostart->isVisible());
        auto *engine = w.findChild<QLabel *>(QStringLiteral("engine"));
        QVERIFY(engine);
        QCOMPARE(engine->text(), I18n::tr("Drawn by Snowfall over the windows"));
        // The toggle works (it would start the daemon): enabled, unlike without KWin in effect mode.
        auto buttons = w.findChildren<QPushButton *>();
        QVERIFY(std::any_of(buttons.begin(), buttons.end(), [](QPushButton *b) {
            return b->isCheckable() && b->isEnabled();
        }));
    }
    void effectEngineShowsNoAutostart()
    {
        if (qEnvironmentVariable("SNOWFALL_ENGINE") != QLatin1String("kwin-effect")) {
            QSKIP("only when the KWin effect is chosen");
        }
        SettingsWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto *autostart = w.findChild<QCheckBox *>(QStringLiteral("autostart"));
        QVERIFY(autostart && !autostart->isVisible());
        QCOMPARE(w.findChild<QLabel *>(QStringLiteral("engine"))->text(), I18n::tr("Drawn by the KWin effect"));
    }
#endif
    void englishIsTheDefaultWhateverTheSystemLanguage()
    {
        QCOMPARE(Settings().language, Language::English);
        QCOMPARE(stored().language, Language::English); // fresh config
        QCOMPARE(applyStoredLanguage(), Language::English);
    }
    void everyTextHasAUkrainianTranslation()
    {
        QCOMPARE(applyLanguage(Language::Ukrainian), Language::Ukrainian);
        QCOMPARE(I18n::tr("Snow is falling"), QStringLiteral("Сніг іде"));
        QCOMPARE(I18n::tr("Defaults"), QStringLiteral("Типові значення"));
        SettingsWindow w;
        QVERIFY(w.windowTitle().startsWith(QStringLiteral("Снігопад")));
        w.setHelpVisible(true);
        auto *help = w.findChild<QTextBrowser *>(QStringLiteral("helpPanel"));
        QVERIFY(help->toPlainText().contains(QStringLiteral("Що це за сторінка")));
        QVERIFY(help->toPlainText().contains(QStringLiteral("Якщо щось пішло не так")));
        // Qt's own texts (standard buttons, context menus) come in Ukrainian too.
        QCOMPARE(QCoreApplication::translate("QPlatformTheme", "Cancel"), QStringLiteral("Скасувати"));
    }
    void englishIsTheSourceLanguage()
    {
        QCOMPARE(applyLanguage(Language::English), Language::English);
        SettingsWindow w;
        QVERIFY(w.windowTitle().startsWith(QStringLiteral("Snowfall")));
        for (QLabel *l : w.findChildren<QLabel *>()) {
            static const QRegularExpression cyrillic(QStringLiteral("[\\x{0400}-\\x{04FF}]"));
            QVERIFY2(!l->text().contains(cyrillic), qPrintable(l->text()));
        }
    }
    void choosingALanguageSavesItAndAsksForANewWindow()
    {
        SettingsWindow w;
        QSignalSpy changed(&w, &SettingsWindow::languageChanged);
        QComboBox *language = nullptr;
        for (QComboBox *c : w.findChildren<QComboBox *>()) {
            if (c->findData(int(Language::Ukrainian)) >= 0 && c->findText(QStringLiteral("Українська")) >= 0) {
                language = c;
            }
        }
        QVERIFY(language);
        language->setCurrentIndex(language->findData(int(Language::Ukrainian)));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(currentLanguage(), Language::Ukrainian);
        QCOMPARE(stored().language, Language::Ukrainian);
        SettingsWindow next; // what the owner opens in its place
        QVERIFY(next.windowTitle().startsWith(QStringLiteral("Снігопад")));
        QCOMPARE(next.settings().language, Language::Ukrainian);
    }
    void screenshots()
    {
        applyLanguage(Language::English); // README and guides are in English
        for (Theme t : {Theme::Light, Theme::Dark}) {
            SettingsWindow w;
            Settings s;
            s.theme = t;
            w.setSettings(s);
            w.resize(640, 960);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            const QString suffix = t == Theme::Light ? QStringLiteral("light") : QStringLiteral("dark");
            shoot(w, QStringLiteral("settings-%1.png").arg(suffix));
            w.setHelpVisible(true);
            w.resize(1010, 960);
            QTest::qWait(50);
            shoot(w, QStringLiteral("settings-help-%1.png").arg(suffix));
        }
        SettingsWindow::applyTheme(Theme::System);
    }
};

QTEST_MAIN(TestSettingsWindow)
#include "test_settingswindow.moc"
