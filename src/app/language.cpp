#include "language.h"

#include "settingsfile.h"

#include <QCoreApplication>
#include <QTranslator>

namespace Snowfall
{

namespace
{
Language g_current = Language::English;
QTranslator *g_app = nullptr;
QTranslator *g_qt = nullptr;
} // namespace

Language applyLanguage(Language setting)
{
    const Language lang = setting == Language::Ukrainian ? Language::Ukrainian : Language::English;
    for (QTranslator **t : {&g_app, &g_qt}) {
        if (*t) {
            QCoreApplication::removeTranslator(*t);
            delete *t;
            *t = nullptr;
        }
    }
    if (lang == Language::Ukrainian) {
        // Both are built into the program (translations/, Qt's own for standard buttons and dialogs).
        g_app = new QTranslator;
        if (g_app->load(QStringLiteral(":/i18n/snowfall_uk.qm"))) {
            QCoreApplication::installTranslator(g_app);
        }
        g_qt = new QTranslator;
        if (g_qt->load(QStringLiteral(":/i18n/qtbase_uk.qm"))) {
            QCoreApplication::installTranslator(g_qt);
        }
    }
    g_current = lang;
    return lang;
}

Language applyStoredLanguage()
{
    Settings s;
    s.load(*openSettingsStore());
    return applyLanguage(s.language);
}

Language currentLanguage()
{
    return g_current;
}

} // namespace Snowfall
