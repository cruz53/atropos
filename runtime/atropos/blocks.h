// The standard function blocks (spec/type-system.md section 5). The simulator and
// generated programs both use them.
//
// Licensed under Apache 2.0, unlike most of the repository. See runtime/LICENSE.
#pragma once

#include <cstdint>

// The Windows headers define IN as a macro, which would break the pins with that name.
#pragma push_macro("IN")
#undef IN

namespace atropos::runtime {

using Time = std::int64_t;  // Nanoseconds.

// The scan that a block is called in.
struct Scan {
    std::uint32_t number = 0;
    Time elapsed = 0;  // Since the scan before.
};

// Adds up the time of the scans in which it is asked to. If a timer is not called, its
// time stands still, and if it is called twice in one scan, the time counts once.
struct ScanClock {
    std::uint32_t lastScan = 0;
    void add(Time& total, const Scan& scan) {
        if (scan.number != lastScan) total += scan.elapsed;
        lastScan = scan.number;
    }
    void start(const Scan& scan) { lastScan = scan.number; }
};

struct TON {
    bool IN = false;
    Time PT = 0;
    bool Q = false;
    Time ET = 0;

    void run(const Scan& scan) {
        if (!IN) {
            ET = 0;
        } else if (!wasOn) {
            clock.start(scan);
        } else {
            clock.add(ET, scan);
        }
        wasOn = IN;
        Q = IN && ET >= PT;
        if (Q) ET = PT > 0 ? PT : 0;
    }

    bool wasOn = false;
    ScanClock clock;
};

struct TOF {
    bool IN = false;
    Time PT = 0;
    bool Q = false;
    Time ET = 0;

    void run(const Scan& scan) {
        if (IN) {
            Q = true;
            ET = 0;
        } else if (wasOn) {
            clock.start(scan);
        } else if (Q) {
            clock.add(ET, scan);
        }
        wasOn = IN;
        if (!IN && Q && ET >= PT) {
            Q = false;
            ET = PT > 0 ? PT : 0;
        }
    }

    bool wasOn = false;
    ScanClock clock;
};

struct TP {
    bool IN = false;
    Time PT = 0;
    bool Q = false;
    Time ET = 0;

    void run(const Scan& scan) {
        if (Q) {
            clock.add(ET, scan);
        } else if (IN && !wasOn) {
            Q = true;
            ET = 0;
            clock.start(scan);
        }
        wasOn = IN;
        if (Q && ET >= PT) {
            Q = false;
            ET = PT > 0 ? PT : 0;
        }
        if (!Q && !IN) ET = 0;
    }

    bool wasOn = false;
    ScanClock clock;
};

struct R_TRIG {
    bool CLK = false;
    bool Q = false;

    void run(const Scan&) {
        Q = CLK && !wasOn;
        wasOn = CLK;
    }

    bool wasOn = false;
};

// Unlike some systems, it gives no pulse in the first scan if CLK starts out FALSE.
struct F_TRIG {
    bool CLK = false;
    bool Q = false;

    void run(const Scan&) {
        Q = !CLK && wasOn;
        wasOn = CLK;
    }

    bool wasOn = false;
};

// Counters stop at the ends of INT instead of wrapping.
struct CTU {
    bool CU = false;
    bool R = false;
    std::int16_t PV = 0;
    bool Q = false;
    std::int16_t CV = 0;

    void run(const Scan&) {
        if (R) CV = 0;
        else if (CU && !wasOn && CV < INT16_MAX) ++CV;
        wasOn = CU;
        Q = CV >= PV;
    }

    bool wasOn = false;
};

struct CTD {
    bool CD = false;
    bool LD = false;
    std::int16_t PV = 0;
    bool Q = false;
    std::int16_t CV = 0;

    void run(const Scan&) {
        if (LD) CV = PV;
        else if (CD && !wasOn && CV > INT16_MIN) --CV;
        wasOn = CD;
        Q = CV <= 0;
    }

    bool wasOn = false;
};

struct CTUD {
    bool CU = false;
    bool CD = false;
    bool R = false;
    bool LD = false;
    std::int16_t PV = 0;
    bool QU = false;
    bool QD = false;
    std::int16_t CV = 0;

    void run(const Scan&) {
        const bool up = CU && !wasUp;
        const bool down = CD && !wasDown;
        if (R) CV = 0;
        else if (LD) CV = PV;
        else if (up && !down && CV < INT16_MAX) ++CV;
        else if (down && !up && CV > INT16_MIN) --CV;
        wasUp = CU;
        wasDown = CD;
        QU = CV >= PV;
        QD = CV <= 0;
    }

    bool wasUp = false;
    bool wasDown = false;
};

struct SR {
    bool S1 = false;
    bool R = false;
    bool Q1 = false;

    void run(const Scan&) { Q1 = S1 || (!R && Q1); }
};

struct RS {
    bool S = false;
    bool R1 = false;
    bool Q1 = false;

    void run(const Scan&) { Q1 = !R1 && (S || Q1); }
};

}  // namespace atropos::runtime

#pragma pop_macro("IN")
