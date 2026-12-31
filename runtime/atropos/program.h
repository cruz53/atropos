// What generated programs are written with. Only they use this file; the simulator has its
// own way to run a program.
//
// Licensed under Apache 2.0, unlike most of the repository. See runtime/LICENSE.
#pragma once

#include <cstdint>
#include <type_traits>

#include "arithmetic.h"
#include "blocks.h"
#include "functions.h"

namespace atropos::runtime {

using BOOL = bool;
using SINT = std::int8_t;
using INT = std::int16_t;
using DINT = std::int32_t;
using LINT = std::int64_t;
using USINT = std::uint8_t;
using UINT = std::uint16_t;
using UDINT = std::uint32_t;
using ULINT = std::uint64_t;
using REAL = float;
using LREAL = double;
using TIME = Time;

// Name.X and Name.T of a chart step.
struct Step {
    BOOL X = false;
    TIME T = 0;
};

enum class Problem { None, IntegerOverflow, DivisionByZero, RealOverflow, TooSlow };

struct FaultRecord {
    Problem problem = Problem::None;
    const char* program = "";
    int line = 0;
};

inline const char* describe(Problem problem) {
    switch (problem) {
        case Problem::IntegerOverflow: return "a whole number went past the end of its type";
        case Problem::DivisionByZero: return "division by zero";
        case Problem::RealOverflow: return "the result of a calculation is not a number";
        case Problem::TooSlow: return "the scan took too long";
        case Problem::None: break;
    }
    return "no fault";
}

// Keeps track of the scan and of what goes wrong in it. There are no exceptions on small
// controllers, so every statement that can fail is followed by a check.
class Runner {
public:
    explicit Runner(Overflow overflow) { context.overflow = overflow; }

    Context context;
    Scan scan;

    // Whether the scan has used up its time. Set by the controller.
    bool (*isOverdue)(std::uint32_t passes) = nullptr;

    void startScan(Time elapsed) {
        ++scan.number;
        scan.elapsed = elapsed;
        passes_ = 0;
    }

    void enter(const char* program) { program_ = program; }

    // After a statement: whether the program has to stop here.
    bool failed(int line) {
        if (context.recorded != Fault::None) {
            if (recorded.problem == Problem::None) note(recorded, context.recorded, line);
            ++recordedCount;
            context.recorded = Fault::None;
        }
        if (context.stopping != Fault::None && !hasStopped()) note(stop, context.stopping, line);
        return hasStopped();
    }

    // A condition, if nothing went wrong in it, and FALSE otherwise.
    bool test(bool value, int line) { return !failed(line) && value; }

    // At the start of each pass of a loop: whether it has to stop.
    bool isStuck(int line) {
        ++passes_;
        if ((passes_ & 0x3F) == 0 && isOverdue != nullptr && isOverdue(passes_)) {
            stopBecauseTooSlow(line);
        }
        return hasStopped();
    }

    void stopBecauseTooSlow(int line) {
        if (!hasStopped()) stop = {Problem::TooSlow, program_, line};
    }

    bool hasStopped() const { return stop.problem != Problem::None; }

    FaultRecord stop;      // Why everything stopped.
    FaultRecord recorded;  // The first one that did not stop anything.
    std::uint32_t recordedCount = 0;

private:
    void note(FaultRecord& record, Fault fault, int line) const {
        const Problem problem = fault == Fault::IntegerOverflow  ? Problem::IntegerOverflow
                                : fault == Fault::DivisionByZero ? Problem::DivisionByZero
                                                                 : Problem::RealOverflow;
        record = {problem, program_, line};
    }

    const char* program_ = "";
    std::uint32_t passes_ = 0;
};

// FOR. The number of passes is worked out first, so that a loop up to the largest value of
// a type ends like any other.
template <typename T>
class Loop {
public:
    Loop(T from, T limit, std::int64_t step)
        : value_(static_cast<std::uint64_t>(from)), step_(static_cast<std::uint64_t>(step)) {
        const bool isUp = step > 0;
        if (isUp ? from > limit : from < limit) return;
        const std::uint64_t distance = isUp ? static_cast<std::uint64_t>(limit) - value_
                                            : value_ - static_cast<std::uint64_t>(limit);
        last_ = distance / (isUp ? step_ : 0 - step_);
        isDone_ = false;
    }

    // Puts the value of the next pass in the variable. Returns false if there is none.
    bool next(T& variable) {
        if (isDone_) return false;
        variable = static_cast<T>(value_);
        value_ += step_;
        isDone_ = pass_ == last_;
        ++pass_;
        return true;
    }

private:
    std::uint64_t value_;
    std::uint64_t step_;
    std::uint64_t last_ = 0;
    std::uint64_t pass_ = 0;
    bool isDone_ = true;
};

// Time from a counter that starts over after 32 bits. It has to be read at least once in
// every turn of the counter. Nothing is lost in rounding: the rest is kept for next time.
class CounterClock {
public:
    explicit CounterClock(std::uint32_t ticksPerSecond) : rate_(ticksPerSecond) {}

    void start(std::uint32_t counter) { last_ = counter; }

    Time read(std::uint32_t counter) {
        const std::uint64_t ticks = static_cast<std::uint32_t>(counter - last_);
        last_ = counter;
        const std::uint64_t scaledTicks = ticks * 1000000000u + rest_;
        time_ += static_cast<Time>(scaledTicks / rate_);
        rest_ = scaledTicks % rate_;
        return time_;
    }

private:
    std::uint64_t rate_;
    std::uint64_t rest_ = 0;
    std::uint32_t last_ = 0;
    Time time_ = 0;
};

}  // namespace atropos::runtime
