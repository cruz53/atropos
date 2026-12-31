// A pretend UNO Q, for testing the code that is made for the real one. It has only what
// that code uses, with the names and types of Arduino's own core.
#pragma once

#include <cstdint>
#include <string>

namespace pretend {

inline bool level[64] = {};        // Of each pin.
inline int mode[64] = {};          // 0 if it was never set.
inline int analog[64] = {};        // What analogRead gives.
inline int converter[2] = {};      // What analogWrite was given.
inline int readBits = 10;
inline int writeBits = 8;
// It starts close to the end of the counter, so that every test goes past it.
inline std::uint64_t cycles = 0xFF000000u;
inline std::uint64_t cyclesPerRead = 160;  // Each look at the clock takes 1 microsecond.
inline std::string printed;
struct Finished {};                // Thrown to get out of a loop that never ends.
inline int linesLeft = 2;

}  // namespace pretend

enum { LOW, HIGH };
enum { INPUT = 1, OUTPUT, INPUT_PULLUP, INPUT_PULLDOWN };
enum { D0, D1, D2, D3, D4, D5, D6, D7, D8, D9, D10, D11, D12, D13, A0, A1, A2, A3, A4, A5 };
enum { LED3_R = 47, LED3_G, LED3_B, LED4_R, LED4_G, LED4_B };
enum dacPins { DAC0, DAC1, NUM_OF_DACS };

inline void pinMode(int pin, int mode) {
    pretend::mode[pin] = mode;
    if (mode == OUTPUT) pretend::level[pin] = false;
}
inline void digitalWrite(int pin, int value) { pretend::level[pin] = value != LOW; }
inline int digitalRead(int pin) { return pretend::level[pin] ? HIGH : LOW; }
inline int analogRead(int pin) { return pretend::analog[pin]; }
inline void analogWrite(dacPins pin, int value) { pretend::converter[pin] = value; }
inline void analogReadResolution(int bits) { pretend::readBits = bits; }
inline void analogWriteResolution(int bits) { pretend::writeBits = bits; }

inline std::uint32_t k_cycle_get_32() {
    pretend::cycles += pretend::cyclesPerRead;
    return static_cast<std::uint32_t>(pretend::cycles);
}
inline int sys_clock_hw_cycles_per_sec() { return 160000000; }
inline void delay(unsigned long milliseconds) { pretend::cycles += milliseconds * 160000u; }
inline void yield() {}

struct PretendSerial {
    void begin(unsigned long) {}
    void print(const char* text) { pretend::printed += text; }
    void print(int number) { pretend::printed += std::to_string(number); }
    void println(const char* text) {
        print(text);
        print("\n");
        if (--pretend::linesLeft == 0) throw pretend::Finished{};
    }
};
inline PretendSerial Serial;
