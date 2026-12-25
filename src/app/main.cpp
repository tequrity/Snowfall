// snowfall — settings window and command line control for the Snowfall KWin effect.
#include "effectcontrol.h"
#include "settingswindow.h"
#include "userinstall.h"

#include <QApplication>
#include <QCoreApplication>
#include <QIcon>
#include <QTextStream>

#include <cstdio>
#include <memory>

using namespace Snowfall;

namespace
{
// Exit codes (documented in docs/operations.md)
enum Exit {
    Ok = 0,
    Off = 1,        // `status`: snow is off
    Error = 2,      // KWin not reachable or the action failed
    NotInstalled = 3,
    Usage = 64,
};

QTextStream &out()
{
    static QTextStream s(stdout);
    return s;
}
QTextStream &err()
{
    static QTextStream s(stderr);
    return s;
}

const char *Help = R"(Снігопад %1 — сніг на робочому столі KDE Plasma (ефект KWin)

Використання:
  snowfall                 відкрити вікно налаштувань
  snowfall on              увімкнути сніг (і запам'ятати після перезапуску)
  snowfall off             вимкнути сніг
  snowfall toggle          перемкнути: увімкнути, якщо вимкнено, і навпаки
  snowfall restart         перезапустити ефект (підхопити щойно встановлену версію без виходу з сесії)
  snowfall status [--json] показати, чи йде сніг (код виходу 0 — йде, 1 — ні)
  snowfall shake           струсити сніг з усіх вікон
  snowfall clear           прибрати весь сніг
  snowfall stats           діагностика ефекту у форматі JSON
  snowfall install-user [--yes]   (AppImage) встановити ефект у домашню теку без sudo
  snowfall uninstall-user  прибрати те, що встановив install-user
  snowfall help            ця довідка
  snowfall --version       версія

Приклади:
  snowfall toggle          # те саме, що кнопка ❄ на панелі
  snowfall status && echo "сніг іде"

Коди виходу: 0 — успіх, 1 — сніг вимкнено (status), 2 — помилка або KWin не відповідає,
3 — ефект не встановлено, 64 — невідома команда.
Налаштування зберігаються в ~/.config/snowfallrc.
)";

int requireEffect(const EffectControl &control)
{
    if (control.isAvailable()) {
        return Ok;
    }
    if (!control.lastError().isEmpty()) {
        err() << control.lastError() << Qt::endl;
        return Error;
    }
    err() << "Ефект Снігопад не встановлено або KWin ще його не бачить (після install-user потрібно перезайти в сесію)."
          << Qt::endl;
    return NotInstalled;
}

int runCli(const QStringList &args)
{
    const QString cmd = args.value(0);
    EffectControl control;

    if (cmd == QLatin1String("help") || cmd == QLatin1String("--help") || cmd == QLatin1String("-h")) {
        out() << QString::fromUtf8(Help).arg(QStringLiteral(SNOWFALL_VERSION));
        return Ok;
    }
    if (cmd == QLatin1String("--version")) {
        out() << "snowfall " << SNOWFALL_VERSION << Qt::endl;
        return Ok;
    }
    if (cmd == QLatin1String("status")) {
        const bool loaded = control.isLoaded();
        if (!control.lastError().isEmpty()) {
            err() << control.lastError() << Qt::endl;
            return Error;
        }
        if (args.contains(QStringLiteral("--json"))) {
            out() << "{\"snowing\":" << (loaded ? "true" : "false") << ",\"version\":\"" << SNOWFALL_VERSION << "\"}" << Qt::endl;
        } else {
            out() << (loaded ? "йде" : "вимкнено") << Qt::endl;
        }
        return loaded ? Ok : Off;
    }
    if (cmd == QLatin1String("on") || cmd == QLatin1String("off") || cmd == QLatin1String("toggle")) {
        if (const int rc = requireEffect(control); rc != Ok) {
            return rc;
        }
        const bool want = cmd == QLatin1String("on") || (cmd == QLatin1String("toggle") && !control.isLoaded());
        if (!control.setEnabled(want)) {
            err() << control.lastError() << Qt::endl;
            return Error;
        }
        err() << (want ? "Сніг пішов ❄" : "Сніг зупинено") << Qt::endl;
        return Ok;
    }
    if (cmd == QLatin1String("restart")) {
        if (const int rc = requireEffect(control); rc != Ok) {
            return rc;
        }
        if (!control.restart()) {
            err() << control.lastError() << Qt::endl;
            return Error;
        }
        const QString running = control.runningVersion();
        err() << "Ефект перезапущено" << (running.isEmpty() ? QString() : QStringLiteral(", версія ") + running) << Qt::endl;
        if (!running.isEmpty() && running != QStringLiteral(SNOWFALL_VERSION)) {
            err() << "Працює версія " << running << ", а встановлено " << SNOWFALL_VERSION
                  << ". Ця стара версія ефекту не вміє оновлюватися на ходу — вийдіть із сесії та увійдіть знову (лише один раз)."
                  << Qt::endl;
            return Error;
        }
        return Ok;
    }
    if (cmd == QLatin1String("shake") || cmd == QLatin1String("clear") || cmd == QLatin1String("stats")) {
        if (!control.isLoaded()) {
            err() << "Сніг зараз вимкнено (snowfall on)." << Qt::endl;
            return control.lastError().isEmpty() ? Off : Error;
        }
        if (cmd == QLatin1String("shake")) {
            control.shakeAll();
        } else if (cmd == QLatin1String("clear")) {
            control.clearAll();
        } else {
            out() << control.stats() << Qt::endl;
        }
        return Ok;
    }
    if (cmd == QLatin1String("install-user")) {
        if (!UserInstall::isPortable()) {
            err() << "install-user працює лише з AppImage. Пакет .deb встановлює все сам." << Qt::endl;
            return Error;
        }
        UserInstall install;
        err() << "Буде створено (лише у вашій домашній теці):" << Qt::endl;
        for (const QString &line : install.plan()) {
            err() << "  • " << line << Qt::endl;
        }
        if (!args.contains(QStringLiteral("--yes"))) {
            err() << "Продовжити? [т/N] " << Qt::flush;
            QTextStream in(stdin);
            const QString answer = in.readLine().trimmed().toLower();
            if (answer != QLatin1String("т") && answer != QLatin1String("так") && answer != QLatin1String("y") && answer != QLatin1String("yes")) {
                err() << "Скасовано." << Qt::endl;
                return Error;
            }
        }
        QString error;
        if (!install.install(&error)) {
            err() << error << Qt::endl;
            return Error;
        }
        control.setEnabled(true);
        err() << "Готово. Вийдіть із сесії та увійдіть знову — після цього KWin побачить ефект." << Qt::endl;
        return Ok;
    }
    if (cmd == QLatin1String("uninstall-user")) {
        UserInstall install;
        QString error;
        control.setEnabled(false);
        if (!install.uninstall(&error)) {
            err() << error << Qt::endl;
            return Error;
        }
        err() << "Прибрано. Ваші налаштування (~/.config/snowfallrc) збережено." << Qt::endl;
        return Ok;
    }
    err() << "Невідома команда: " << cmd << ". Довідка: snowfall help" << Qt::endl;
    return Usage;
}
} // namespace

int main(int argc, char **argv)
{
    QStringList args;
    for (int i = 1; i < argc; ++i) {
        args << QString::fromLocal8Bit(argv[i]);
    }
    if (!args.isEmpty()) {
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("snowfall"));
        return runCli(args);
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("snowfall"));
    app.setApplicationDisplayName(QStringLiteral("Снігопад"));
    app.setApplicationVersion(QStringLiteral(SNOWFALL_VERSION));
    app.setDesktopFileName(QStringLiteral("org.tequrity.snowfall"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("org.tequrity.snowfall"), QIcon::fromTheme(QStringLiteral("weather-snow"))));
    SettingsWindow window;
    window.show();
    return app.exec();
}
