// See updatee2e.h. Compiled only into updater end-to-end test builds (CMake SNOWFALL_UPDATE_E2E=ON).
#include "updatee2e.h"

#include "settingsfile.h"
#include "settingsstore.h"
#include "settingswindow.h"
#include "updater.h"

#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

#include <cstdio>

namespace Snowfall
{

int runUpdateE2E(const QStringList &args)
{
    const QString action = args.value(0);
    const int timeoutMs = args.value(1, QStringLiteral("120")).toInt() * 1000;
    if (action != QLatin1String("check") && action != QLatin1String("install") && action != QLatin1String("auto")) {
        std::fprintf(stderr, "usage: snowfall update-e2e check|install|auto [timeout seconds]\n");
        return 64;
    }
    std::fprintf(stderr, "snowfall: updater end-to-end TEST BUILD (trusts $SNOWFALL_TEST_RELEASE_KEY), never ship it\n");

    // `auto`: the daily check is due (the window starts it 1.5 s after it opens); otherwise it is not.
    {
        auto store = openSettingsStore();
        const QDateTime when = action == QLatin1String("auto") ? QDateTime::currentDateTimeUtc().addDays(-2) : QDateTime::currentDateTimeUtc();
        store->setValue(QStringLiteral("LastUpdateCheck"), when.toString(Qt::ISODate));
        store->sync();
    }

    SettingsWindow window;
    auto *updater = window.findChild<Updater *>();
    auto *state = window.findChild<QLabel *>(QStringLiteral("updateState"));
    auto *button = window.findChild<QPushButton *>(QStringLiteral("installUpdate"));
    if (!updater || !state || !button) {
        std::fprintf(stderr, "update-e2e: the settings window has no update controls\n");
        return 2;
    }

    QJsonArray events;
    QElapsedTimer sinceEvent;
    sinceEvent.start();
    bool pendingClick = false;
    auto note = [&](QJsonObject e) {
        events.append(e);
        sinceEvent.restart();
    };
    // Connected after the window's own handlers: the window has updated its controls when these run.
    QObject::connect(updater, &Updater::available, &window, [&](const ReleaseInfo &r) {
        note({{QStringLiteral("event"), QStringLiteral("available")},
              {QStringLiteral("version"), r.version},
              {QStringLiteral("package"), r.packageName},
              {QStringLiteral("installable"), r.package.isValid()},
              {QStringLiteral("reason"), r.pageOnlyReason}});
        if (action == QLatin1String("install") && r.package.isValid()) {
            pendingClick = true;
            QTimer::singleShot(0, button, [&] {
                pendingClick = false;
                note({{QStringLiteral("event"), QStringLiteral("click")}, {QStringLiteral("enabled"), button->isEnabled()}});
                button->click();
            });
        }
    });
    QObject::connect(updater, &Updater::upToDate, &window, [&] {
        note({{QStringLiteral("event"), QStringLiteral("upToDate")}});
    });
    QObject::connect(updater, &Updater::failed, &window, [&](const QString &error) {
        note({{QStringLiteral("event"), QStringLiteral("failed")}, {QStringLiteral("error"), error}});
    });
    QObject::connect(updater, &Updater::installStarted, &window, [&] {
        note({{QStringLiteral("event"), QStringLiteral("installStarted")}});
    });
    QObject::connect(updater, &Updater::installed, &window, [&] {
        note({{QStringLiteral("event"), QStringLiteral("installed")}});
    });

    if (action != QLatin1String("auto")) {
        QTimer::singleShot(0, &window, &SettingsWindow::checkForUpdates);
    }
    bool timedOut = false;
    QElapsedTimer total;
    total.start();
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, qApp, [&] {
        // Settled: something happened, the updater is idle and nothing new came for a moment.
        const bool settled = !events.isEmpty() && !updater->isBusy() && !pendingClick && sinceEvent.elapsed() > 700;
        if (settled || total.elapsed() > timeoutMs) {
            timedOut = !settled;
            qApp->quit();
        }
    });
    poll.start(100);
    qApp->exec();

    const QJsonObject result{{QStringLiteral("events"), events},
                             {QStringLiteral("state"), state->text()},
                             {QStringLiteral("button"), button->isHidden() ? QString() : button->text()},
                             {QStringLiteral("buttonEnabled"), button->isEnabled()},
                             {QStringLiteral("timedOut"), timedOut}};
    std::printf("E2E-RESULT %s\n", QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
    std::fflush(stdout);
    return timedOut ? 3 : 0;
}

} // namespace Snowfall
