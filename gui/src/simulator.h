// Runs a simulation in real time, on a timer.
#pragma once

#include <wx/wx.h>  // First: the others depend on it.
#include <wx/stopwatch.h>

#include <functional>
#include <memory>

#include "picture.h"
#include "simulation.h"

class Simulator : public wxEvtHandler {
public:
    Simulator();

    void start(std::unique_ptr<atropos::Simulation> simulation);
    void stop();
    void setPaused(bool isPaused);
    void step();  // One scan, while paused.

    bool isActive() const { return simulation_ != nullptr; }
    bool isPaused() const { return isActive() && !timer_.IsRunning(); }
    atropos::Simulation* simulation() { return simulation_.get(); }  // Null if not active.
    atropos::LiveValues liveValues() const;

    std::function<void()> onChanged;  // Some values may be different now.
    std::function<void(const atropos::RuntimeFault&)> onFault;

private:
    void tick();
    void report();  // Faults, and that something has changed.

    std::unique_ptr<atropos::Simulation> simulation_;
    wxTimer timer_;
    wxStopWatch clock_;
    wxLongLong lastTick_ = 0;   // Microseconds.
    wxLongLong lastReport_ = 0;
    std::int64_t owed_ = 0;     // Nanoseconds that have passed but have not been run yet.
};
