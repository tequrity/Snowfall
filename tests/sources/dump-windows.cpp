// Prints what a window source sees, for the integration scripts in this directory (and for debugging a desktop):
//   dump-windows [--wait MS] [--then "shell command" [--wait-after MS]]
// The source is chosen like the engine does (detectWindowSource; SNOWFALL_WINDOW_SOURCE forces one).
// stdout: one JSON line per picture {"source", "knowsWindows", "valid", "windows", "screens"}; stderr: detection log.
#include "shelljson.h"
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

    QStringList log;
    auto source = detectWindowSource(&log);
    for (const QString &line : log) {
        std::fprintf(stderr, "%s\n", qPrintable(line));
    }
    waitFor(p.value(QStringLiteral("wait")).toInt());
    print(*source);
    if (p.isSet(QStringLiteral("then"))) {
        QProcess::execute(QStringLiteral("sh"), {QStringLiteral("-c"), p.value(QStringLiteral("then"))});
        waitFor(p.value(QStringLiteral("wait-after")).toInt());
        print(*source);
    }
    return 0;
}
