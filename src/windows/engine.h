// The Windows snow engine: a thread that keeps one transparent, click-through overlay per monitor on top of the
// desktop, reads where the windows are every frame, steps the shared Simulation and draws it with Direct3D.
#pragma once

#include "settings.h"

#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace Snowfall::Win
{

class Engine
{
public:
    Engine();
    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;

    /// Start the snow. Returns false (and a human readable reason) if drawing is impossible on this machine.
    bool start(const Settings &settings, QString *error);
    void stop();
    bool isRunning() const;

    void configure(const Settings &settings);
    void shake();
    void clear();
    /// JSON statistics, the same keys as the KWin effect's (plus "renderer").
    QString stats() const;

private:
    struct Shared;
    /// `ready` is called once: with an empty string when drawing works, else with the reason it does not.
    void run(std::shared_ptr<Shared> shared, const std::function<void(const QString &)> &ready);
    std::shared_ptr<Shared> m_shared;
    std::thread m_thread;
};

} // namespace Snowfall::Win
