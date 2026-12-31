// The scan on the microcontroller of an Arduino UNO Q: when to start it, how long it may
// take, and the lights that show how it is doing.
//
//   LED4 green, blinking   the program runs
//   LED4 red               a fault stopped it; the outputs are off or at their ELSE value
//
// Licensed under Apache 2.0, unlike most of the repository. See runtime/LICENSE.
#pragma once

#include "../atropos/program.h"  // First, before the macros of the board.

#include <Arduino.h>

namespace atropos::runtime {

class UnoQ {
public:
    // Both in nanoseconds. A watchdog of 0 means that there is none.
    UnoQ(Time period, Time watchdog) : period_(period), watchdog_(watchdog) {}

    void begin() {
        light(LED4_R, false);
        light(LED4_G, false);
        clock_.start(k_cycle_get_32());
        nextScan_ = now();
        lastScan_ = nextScan_ - period_;
    }

    // Waits until a scan is due. Returns the time since the one before.
    Time waitForScan() {
        // Sleeping lets the rest of the system work, but it can take a little too long. The
        // last part is a busy wait.
        while (nextScan_ - now() > 3000000) delay(1);
        while (nextScan_ > now()) yield();
        const Time start = now();
        const Time elapsed = start - lastScan_;
        lastScan_ = start;
        nextScan_ += period_;
        if (nextScan_ < start) nextScan_ = start;  // Too late to catch up. Go on from here.
        return elapsed;
    }

    // While a scan runs. Without a watchdog, a loop still has to end within a second.
    bool isOverdue() { return now() - lastScan_ > (watchdog_ > 0 ? watchdog_ : 1000000000); }

    // After a scan.
    bool isTooSlow() { return watchdog_ > 0 && now() - lastScan_ > watchdog_; }

    void showRunning() {
        light(LED4_G, now() / 500000000 % 2 == 0);
    }

    // Call this again and again after a fault. The program no longer runs, so it does not
    // matter how long the message takes.
    void showFault(const FaultRecord& fault) {
        light(LED4_G, false);
        light(LED4_R, true);
        // Serial waits for Linux, and must not be started before Linux is up.
        if (!isSerialOpen_) {
            while (now() < 60000000000) delay(100);
            Serial.begin(115200);
            isSerialOpen_ = true;
        }
        Serial.print("Atropos stopped. ");
        if (fault.line > 0) {
            Serial.print(fault.program);
            Serial.print(", line ");
            Serial.print(fault.line);
            Serial.print(": ");
        }
        Serial.println(describe(fault.problem));
        for (int i = 0; i < 50; ++i) {
            now();
            delay(100);
        }
    }

    // These lights are on when the pin is low.
    static void light(int pin, bool isOn) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, isOn ? LOW : HIGH);
    }

private:
    Time now() { return clock_.read(k_cycle_get_32()); }

    Time period_;
    Time watchdog_;
    CounterClock clock_{static_cast<std::uint32_t>(sys_clock_hw_cycles_per_sec())};
    Time nextScan_ = 0;
    Time lastScan_ = 0;
    bool isSerialOpen_ = false;
};

}  // namespace atropos::runtime
