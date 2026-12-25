// snowfall — settings window and command line control for Snowfall.
// Linux: the KWin effect over D-Bus. Windows: snowfall.exe is the tray app that draws the snow; snowfall.com (the
// console twin, found first by cmd and PowerShell) sends it commands.
#include "i18n.h"
#include "language.h"
#include "snowbackend.h"
#include "settingswindow.h"
#ifdef Q_OS_WIN
#include "controlchannel.h"
#include "settingsfile.h"
#include "trayapp.h"
#include <QDir>
#include <QProcess>
#include <windows.h>
#else
#include "userinstall.h"
#endif

#include <QApplication>
#include <QCoreApplication>
#include <functional>
#include <QTimer>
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

#ifdef Q_OS_WIN
QString help()
{
    return I18n::tr(
    "Snowfall %1 — snow on the Windows desktop\n"
    "\n"
    "Usage:\n"
    "  snowfall                 start Snowfall (the ❄ icon next to the clock) and open the settings\n"
    "  snowfall on              turn the snow on (and remember it)\n"
    "  snowfall off             turn the snow off\n"
    "  snowfall toggle          on if it is off, off if it is on\n"
    "  snowfall restart         restart the snow\n"
    "  snowfall status [--json] show whether it is snowing (exit code 0 — snowing, 1 — not)\n"
    "  snowfall shake           shake the snow off all windows\n"
    "  snowfall clear           clear all snow\n"
    "  snowfall stats           diagnostics as JSON\n"
    "  snowfall settings        open the settings window\n"
    "  snowfall quit            close Snowfall (the ❄ icon disappears)\n"
    "  snowfall help            this help\n"
    "  snowfall --version       version\n"
    "\n"
    "Examples:\n"
    "  snowfall toggle          # the same as clicking ❄\n"
    "  snowfall status; if ($LASTEXITCODE -eq 0) { \"it is snowing\" }\n"
    "\n"
    "Exit codes: 0 — success, 1 — snow is off (status), 2 — error, 64 — unknown command.\n"
    "Settings are stored in %2.\n");
}
#else
QString help()
{
    return I18n::tr(
    "Snowfall %1 — snow on the KDE Plasma desktop (a KWin effect)\n"
    "\n"
    "Usage:\n"
    "  snowfall                 open the settings window\n"
    "  snowfall on              turn the snow on (and remember it after a restart)\n"
    "  snowfall off             turn the snow off\n"
    "  snowfall toggle          on if it is off, off if it is on\n"
    "  snowfall restart         restart the effect (pick up a newly installed version without logging out)\n"
    "  snowfall status [--json] show whether it is snowing (exit code 0 — snowing, 1 — not)\n"
    "  snowfall shake           shake the snow off all windows\n"
    "  snowfall clear           clear all snow\n"
    "  snowfall stats           effect diagnostics as JSON\n"
    "  snowfall install-user [--yes]   (AppImage) install the effect into your home folder without sudo\n"
    "  snowfall uninstall-user  remove what install-user installed\n"
    "  snowfall help            this help\n"
    "  snowfall --version       version\n"
    "\n"
    "Examples:\n"
    "  snowfall toggle          # the same as the ❄ button on the panel\n"
    "  snowfall status && echo \"it is snowing\"\n"
    "\n"
    "Exit codes: 0 — success, 1 — snow is off (status), 2 — error or KWin does not respond,\n"
    "3 — the effect is not installed, 64 — unknown command.\n"
    "Settings are stored in ~/.config/snowfallrc.\n");
}
#endif

int requireEffect(const SnowBackend &control)
{
    if (control.isAvailable()) {
        return Ok;
    }
    if (!control.lastError().isEmpty()) {
        err() << control.lastError() << Qt::endl;
        return Error;
    }
    err() << I18n::tr("The Snowfall effect is not installed or KWin does not see it yet (after install-user, log out and back in).")
          << Qt::endl;
    return NotInstalled;
}

int runCli(const QStringList &args)
{
    const QString cmd = args.value(0);
    const std::unique_ptr<SnowBackend> backend = createBackend();
    const SnowBackend &control = *backend;

    if (cmd == QLatin1String("help") || cmd == QLatin1String("--help") || cmd == QLatin1String("-h")) {
#ifdef Q_OS_WIN
        out() << help().arg(QStringLiteral(SNOWFALL_VERSION), settingsLocation());
#else
        out() << help().arg(QStringLiteral(SNOWFALL_VERSION));
#endif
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
            out() << "{\"snowing\":" << (loaded ? "true" : "false") << ",\"version\":\"" << SNOWFALL_VERSION << "\",\"language\":\""
                  << (currentLanguage() == Language::Ukrainian ? "uk" : "en") << "\"}" << Qt::endl;
        } else {
            out() << (loaded ? I18n::tr("snowing") : I18n::tr("off")) << Qt::endl;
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
        err() << (want ? I18n::tr("Snow is falling ❄") : I18n::tr("Snow stopped")) << Qt::endl;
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
#ifdef Q_OS_WIN
        err() << (running.isEmpty() ? I18n::tr("Snow restarted") : I18n::tr("Snow restarted, version %1").arg(running)) << Qt::endl;
        return Ok;
#else
        err() << (running.isEmpty() ? I18n::tr("Effect restarted") : I18n::tr("Effect restarted, version %1").arg(running)) << Qt::endl;
#endif
        if (!running.isEmpty() && running != QStringLiteral(SNOWFALL_VERSION)) {
            err() << I18n::tr("Effect version %1 is running, %2 is installed. This old version cannot update on the fly — log out and back in (only once).")
                         .arg(running, QStringLiteral(SNOWFALL_VERSION))
                  << Qt::endl;
            return Error;
        }
        return Ok;
    }
    if (cmd == QLatin1String("shake") || cmd == QLatin1String("clear") || cmd == QLatin1String("stats")) {
        if (!control.isLoaded()) {
            err() << I18n::tr("The snow is off now (snowfall on).") << Qt::endl;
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
#ifdef Q_OS_WIN
    if (cmd == QLatin1String("settings") || cmd == QLatin1String("quit")) {
        ChannelBackend running(controlChannelName(), {});
        if (cmd == QLatin1String("quit")) {
            if (running.quit()) {
                err() << I18n::tr("Snowfall closed") << Qt::endl;
            }
            return Ok; // not running = nothing to close
        }
        if (running.showSettings()) {
            return Ok;
        }
        return QProcess::startDetached(QCoreApplication::applicationDirPath() + QStringLiteral("/snowfall.exe")) ? Ok : Error;
    }
#else
    if (cmd == QLatin1String("install-user")) {
        if (!UserInstall::isPortable()) {
            err() << I18n::tr("install-user works only from the AppImage. The .deb package installs everything by itself.") << Qt::endl;
            return Error;
        }
        UserInstall install;
        err() << I18n::tr("This will be created (only in your home folder):") << Qt::endl;
        for (const QString &line : install.plan()) {
            err() << "  • " << line << Qt::endl;
        }
        if (!args.contains(QStringLiteral("--yes"))) {
            err() << I18n::tr("Continue? [y/N] ") << Qt::flush;
            QTextStream in(stdin);
            const QString answer = in.readLine().trimmed().toLower();
            if (answer != QStringLiteral("т") && answer != QStringLiteral("так") && answer != QLatin1String("y") && answer != QLatin1String("yes")) {
                err() << I18n::tr("Cancelled.") << Qt::endl;
                return Error;
            }
        }
        QString error;
        if (!install.install(&error)) {
            err() << error << Qt::endl;
            return Error;
        }
        control.setEnabled(true);
        err() << I18n::tr("Done. Log out and back in — then KWin will see the effect.") << Qt::endl;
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
        err() << I18n::tr("Removed. Your settings (~/.config/snowfallrc) are kept.") << Qt::endl;
        return Ok;
    }
#endif
    err() << I18n::tr("Unknown command: %1. Help: snowfall help").arg(cmd) << Qt::endl;
    return Usage;
}
} // namespace

#ifdef Q_OS_WIN
// Command output of the GUI exe (`snowfall.exe status` in a script): write to the console it was started from.
void attachConsole()
{
#ifndef SNOWFALL_CONSOLE
    if (GetStdHandle(STD_OUTPUT_HANDLE) == nullptr && AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE *f = nullptr;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
#endif
    SetConsoleOutputCP(CP_UTF8); // Ukrainian text, not the OEM code page
}
#endif

int main(int argc, char **argv)
{
    QStringList args;
    for (int i = 1; i < argc; ++i) {
        args << QString::fromLocal8Bit(argv[i]);
    }
#ifdef Q_OS_WIN
    const bool background = args.value(0) == QLatin1String("--background");
#ifdef SNOWFALL_CONSOLE
    if (args.isEmpty()) {
        // `snowfall` typed in a terminal: start the tray app (or bring up its settings) and return the prompt.
        QCoreApplication app(argc, argv);
        attachConsole();
        return QProcess::startDetached(QCoreApplication::applicationDirPath() + QStringLiteral("/snowfall.exe")) ? Ok : Error;
    }
#endif
    if (!args.isEmpty() && !background) {
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("snowfall"));
        attachConsole();
        applyStoredLanguage();
        return runCli(args);
    }
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("snowfall"));
    applyStoredLanguage();
    app.setApplicationVersion(QStringLiteral(SNOWFALL_VERSION));
    return Win::runTray(app, background);
#else
    if (!args.isEmpty()) {
        QCoreApplication app(argc, argv);
        app.setApplicationName(QStringLiteral("snowfall"));
        applyStoredLanguage();
        return runCli(args);
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("snowfall"));
    applyStoredLanguage();
    app.setApplicationVersion(QStringLiteral(SNOWFALL_VERSION));
    app.setDesktopFileName(QStringLiteral("org.tequrity.snowfall"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("org.tequrity.snowfall"), QIcon::fromTheme(QStringLiteral("weather-snow"))));
    // A new interface language: a fresh window in the same place, then the old one goes.
    std::unique_ptr<SettingsWindow> window;
    std::function<void(const QRect &, bool)> open = [&](const QRect &geometry, bool help) {
        auto next = std::make_unique<SettingsWindow>();
        if (geometry.isValid()) {
            next->setGeometry(geometry);
        }
        next->setHelpVisible(help);
        QObject::connect(next.get(), &SettingsWindow::languageChanged, &app, [&] {
            QTimer::singleShot(0, &app, [&] {
                            open(window->geometry(), window->isHelpVisible());
            });
        });
        next->show();
        window = std::move(next);
    };
    open(QRect(), false);
    return app.exec();
#endif
}
