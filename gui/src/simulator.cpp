#include "simulator.h"

#include <algorithm>
#include <utility>

namespace {

constexpr int kTick = 20;                       // Milliseconds.
constexpr int kReportEvery = 80'000;            // Microseconds. Faster is hard to read.
constexpr int kLongestWork = 15'000;            // Per tick, so that the window stays quick.
constexpr std::int64_t kMostOwed = 250'000'000;  // More than this, and time is skipped.

}  // namespace

Simulator::Simulator() {
    timer_.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { tick(); });
}

void Simulator::start(std::unique_ptr<atropos::Simulation> simulation) {
    simulation_ = std::move(simulation);
    simulation_->scan();  // So that there is something to see right away.
    setPaused(false);
    report();
}

void Simulator::stop() {
    timer_.Stop();
    simulation_.reset();
}

void Simulator::setPaused(bool isPaused) {
    if (isPaused) {
        timer_.Stop();
        return;
    }
    owed_ = 0;
    clock_.Start();
    lastTick_ = lastReport_ = 0;
    timer_.Start(kTick);
}

void Simulator::step() {
    simulation_->scan();
    report();
}

void Simulator::tick() {
    const wxLongLong now = clock_.TimeInMicro();
    owed_ += (now - lastTick_).GetValue() * 1000;
    lastTick_ = now;
    const std::int64_t period = simulation_->period();
    owed_ = std::min(owed_, std::max(kMostOwed, period));
    while (owed_ >= period && !simulation_->hasStopped()) {
        simulation_->scan();
        owed_ -= period;
        if (clock_.TimeInMicro() - now > kLongestWork) break;
    }
    if (now - lastReport_ < kReportEvery && !simulation_->hasStopped()) return;
    lastReport_ = now;
    report();
}

void Simulator::report() {
    if (simulation_->hasStopped()) timer_.Stop();
    for (const atropos::RuntimeFault& fault : simulation_->takeFaults()) onFault(fault);
    onChanged();
}

atropos::LiveValues Simulator::liveValues() const {
    const atropos::Simulation* simulation = simulation_.get();
    return {[simulation](const std::string& program, const atropos::LivePoint& point) {
                return simulation->isOn(program, point.variable, point.pos, point.pin);
            },
            [simulation](const std::string& program, const atropos::LivePoint& point) {
                return simulation->textAt(program, point.variable, point.pos, point.pin);
            }};
}
