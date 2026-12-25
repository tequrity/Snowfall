// Prints what a window source sees, for the integration scripts in this directory (and for debugging a desktop):
//   dump-windows [--wait MS] [--then "shell command" [--wait-after MS]]...
// The source is chosen and supervised like the engine does it (SourceSupervisor: detection, then retries while it is
// "none"; SNOWFALL_WINDOW_SOURCE forces one). --then may be repeated, each with its own --wait-after (the last one
// given is reused); a picture is printed after the first wait and after every step.
// stdout: one JSON line per picture {"source", "knowsWindows", "valid", "windows", "screens"}; stderr: the log.
#include "shelljson.h"
#include "supervisor.h"
#include "windowsource.h"

#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTextStream>
#include <QThread>

#include <cstdio>

using namespace Snowfall::Linux;

namespace
{
void waitFor(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
}

void print(const WindowSource &source)
{
    QJsonObject o = QJsonDocument::fromJson(snapshotToJson(source.snapshot())).object();
    o.insert(QStringLiteral("source"), source.name());
    o.insert(QStringLiteral("knowsWindows"), source.knowsWindows());
    std::fputs(QJsonDocument(o).toJson(QJsonDocument::Compact).constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}
} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.addHelpOption();
    p.addOption({QStringLiteral("wait"), QStringLiteral("Milliseconds to wait before the first picture."), QStringLiteral("ms"), QStringLiteral("300")});
    p.addOption({QStringLiteral("then"), QStringLiteral("Shell command to run after the first picture."), QStringLiteral("command")});
    p.addOption({QStringLiteral("wait-after"), QStringLiteral("Milliseconds to wait after --then."), QStringLiteral("ms"), QStringLiteral("500")});
    p.process(app);

    SourceSupervisor supervisor;
    supervisor.start();
    qsizetype logged = 0;
    auto show = [&] {
        const QStringList log = supervisor.log();
        for (; logged < log.size(); ++logged) {
            std::fprintf(stderr, "%s\n", qPrintable(log[logged]));
        }
        print(*supervisor.source());
    };
    waitFor(p.value(QStringLiteral("wait")).toInt());
    show();
    const QStringList steps = p.values(QStringLiteral("then"));
    const QStringList waits = p.values(QStringLiteral("wait-after"));
    for (qsizetype i = 0; i < steps.size(); ++i) {
        QProcess::execute(QStringLiteral("sh"), {QStringLiteral("-c"), steps[i]});
        waitFor((waits.isEmpty() ? QStringLiteral("500") : waits.value(i, waits.last())).toInt());
        show();
    }
    return 0;
}
