// The Linux overlay snow engine (desktops without the Snowfall KWin effect): one transparent, click-through overlay
// per screen (layer shell or X11), the window layout from a WindowSource, the shared Simulation, OpenGL drawing.
//
// Threading: the simulation and the surfaces live on the thread that calls start() (the GUI thread of
// `snowfall daemon`). The window source is found, started, run and destroyed on its own thread with an event loop
// (its start() may block for seconds); the engine only reads its thread-safe snapshot() once per frame. Frames are
// paced by a timer at the screen's refresh rate and by Qt's frame callbacks (requestUpdate); nothing busy-waits.
#pragma once

#include "settings.h"

#include <QObject>
#include <QString>

#include <memory>

namespace Snowfall::Linux
{

class Engine : public QObject
{
    Q_OBJECT
public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

    /// Start the snow. False (and a human readable reason) if drawing is impossible here.
    bool start(const Settings &settings, QString *error);
    void stop();
    bool isRunning() const;

    void configure(const Settings &settings);
    void shake();
    void clear();
    /// JSON statistics, the same keys as the KWin effect's (plus "renderer", "surface", "windowSource").
    QString stats() const;
    /// "layershell" / "x11" while running, else empty.
    QString surfaceName() const;
    /// The window source in use ("kwin", "sway", …, "none") while running, else empty.
    QString windowSourceName() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace Snowfall::Linux
