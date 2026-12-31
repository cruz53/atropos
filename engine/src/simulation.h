// A project that is being simulated: its programs, and the inputs and outputs that its
// hardware file links to them. This is what the application and the tests use.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "ast.h"
#include "hardware.h"
#include "machine.h"
#include "settings.h"

namespace atropos {

class Simulation {
public:
    // Something with a value that can be watched.
    struct Item {
        enum class Kind {
            Input,     // A channel that the user plays the part of.
            Output,    // A channel that a program drives.
            Status,    // Remote.OK. Turn it off to see what happens when a device fails.
            Variable,  // In VAR.
            Block,     // A pin of a function block.
            Step,      // Name.X or Name.T of a chart.
        };
        Kind kind;
        std::string program;  // Empty for a channel.
        std::string name;
        ElementaryType type;
        bool isWritten;       // By a program, so a value set by hand may not last.
        ir::Slot slot = -1;   // Not for a channel.
        ir::Cell value;       // Only for a channel.
    };

    // The files must have no errors. 'hardware' may be null: then every program runs in
    // the order it is written, every 10 ms, and nothing is linked.
    Simulation(const std::vector<const SourceFile*>& files, const HardwareFile* hardware,
               const ProjectSettings& settings);

    // Runs one scan. Does nothing after a fault has stopped the programs.
    void scan();
    void reset();  // Back to the initial values. Inputs keep what they are set to.

    std::int64_t period() const { return period_; }  // Between scans, in nanoseconds.
    std::int64_t time() const { return time_; }      // Since the start.
    bool hasStopped() const { return hasStopped_; }
    std::vector<RuntimeFault> takeFaults() { return machine_->takeFaults(); }
    const std::string& programName(int index) const;
    bool hasProgram(const std::string& name) const;

    const std::vector<Item>& items() const { return items_; }
    // The number of an item, or -1. A channel has no program.
    int find(const std::string& program, const std::string& name) const;
    ir::Cell value(int item) const;
    std::string text(int item) const;  // As it would be written: TRUE, 12.5, T#1.2s
    void set(int item, const ir::Cell& cell);
    // Returns why it is not possible, or nothing if it worked.
    std::string setText(int item, const std::string& text);
    void force(int item, bool isForced);
    bool isForced(int item) const;
    int inputOf(int item) const;  // The channel that a variable is linked to, or -1.

    // For a live drawing: a variable, or if the name is empty, a place in the source. That
    // is a ladder element, an output of an FBD statement, or a chart transition.
    bool isOn(const std::string& program, const std::string& name, SourcePos pos, int pin) const;
    std::string textAt(const std::string& program, const std::string& name, SourcePos pos,
                       int pin) const;  // Empty for a BOOL.

private:
    struct Link {
        ir::Slot slot;
        int channel;      // Numbers of items.
        int status = -1;  // The OK bit of its device. -1 for a terminal of the controller.
        ElementaryType variableType;
        HardwareLink source;
        ir::Cell fallback;  // If the source has one.
    };

    ir::Slot slotAt(const std::string& program, const std::string& name, SourcePos pos,
                    int pin) const;  // -1 if there is nothing.
    void addVariables();
    void addLinks(const HardwareFile& hardware);
    int addChannel(const std::string& name, ElementaryType type, Item::Kind kind);
    void readInputs();
    void writeOutputs();
    ir::Cell carry(const Link& link, ir::Cell value);  // Inverts, scales, and converts.
    void updateStatus();

    std::unique_ptr<Machine> machine_;
    std::vector<Item> items_;
    std::map<std::string, int> index_;  // "PROGRAM|NAME" to item.
    std::vector<Link> links_;
    std::vector<int> order_;            // The programs to run.
    // For each program: line, column, and pin to slot.
    std::vector<std::map<std::vector<int>, ir::Slot>> probes_;
    runtime::Overflow overflow_;
    std::int64_t period_ = 10'000'000;
    std::int64_t time_ = 0;
    bool hasStopped_ = false;
};

std::string textOf(const ir::Cell& cell, ElementaryType type);

}  // namespace atropos
