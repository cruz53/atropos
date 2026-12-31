// Runs programs in the common form, one scan at a time.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "atropos/arithmetic.h"
#include "atropos/blocks.h"
#include "atropos/functions.h"
#include "ir.h"

namespace atropos {

// Something that went wrong while a program ran.
struct RuntimeFault {
    int program = 0;
    SourcePos pos;
    std::string message;
    bool isStopping = false;
};

class Machine {
public:
    Machine(ir::Module module, runtime::Overflow overflow);

    // Every variable gets its initial value, and every block starts over.
    void reset();

    // Runs these programs once, in order. 'elapsed' is the time since the last scan, in
    // nanoseconds. Returns false if a fault stopped it part of the way through.
    bool scan(const std::vector<int>& programs, std::int64_t elapsed);

    const ir::Module& module() const { return module_; }
    const ir::Cell& value(ir::Slot slot) const { return cells_[index(slot)]; }

    // From outside the program. It lasts until the program writes the variable.
    void set(ir::Slot slot, const ir::Cell& cell) { cells_[index(slot)] = cell; }

    // A forced variable keeps its value, whatever the program writes.
    void force(ir::Slot slot, bool isForced) { isForced_[index(slot)] = isForced; }
    bool isForced(ir::Slot slot) const { return isForced_[index(slot)]; }

    // Faults since the last call. Each place in a program is reported once.
    std::vector<RuntimeFault> takeFaults();

private:
    enum class Flow { Next, Exit, Continue };
    struct Stop {};  // Thrown when a fault ends the scan.

    static std::size_t index(int slot) { return static_cast<std::size_t>(slot); }

    Flow run(const std::vector<ir::Statement>& statements);
    Flow runLoopBody(const ir::Statement& statement, bool& isLeaving);
    void runFor(const ir::Statement& statement);
    void runBlock(int block);
    void countWork();  // Stops a loop that never ends.
    void write(ir::Slot slot, const ir::Cell& cell);
    ir::Cell evaluate(const ir::Node& expression);
    ir::Cell apply(const ir::Node& expression, const ir::Cell& first);
    void checkFaults();
    void report(const std::string& message, bool isStopping);

    using Block = std::variant<runtime::TON, runtime::TOF, runtime::TP, runtime::R_TRIG,
                               runtime::F_TRIG, runtime::CTU, runtime::CTD, runtime::CTUD,
                               runtime::SR, runtime::RS>;

    ir::Module module_;
    runtime::Context context_;
    std::vector<ir::Cell> cells_;
    std::vector<bool> isForced_;
    std::vector<Block> blocks_;
    runtime::Scan scan_;
    int program_ = 0;    // The one that is running, and the statement it is at.
    SourcePos pos_;
    std::int64_t work_ = 0;
    std::vector<const ir::Node*> waiting_;  // Used by evaluate().
    std::vector<RuntimeFault> faults_;
    std::vector<RuntimeFault> reported_;  // To report each place once.
};

}  // namespace atropos
