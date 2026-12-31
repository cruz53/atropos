#include "simulation.h"

#include <cmath>
#include <cstdio>
#include <utility>

#include "lexer.h"
#include "lower.h"
#include "text.h"

namespace atropos {

namespace {

std::string keyOf(const std::string& program, const std::string& name) {
    return toUpper(program) + "|" + toUpper(name);
}

runtime::Overflow overflowOf(IntegerOverflow setting) {
    switch (setting) {
        case IntegerOverflow::Hold: return runtime::Overflow::Hold;
        case IntegerOverflow::Fault: return runtime::Overflow::Fault;
        case IntegerOverflow::Wrap: break;
    }
    return runtime::Overflow::Wrap;
}

double toReal(const ir::Cell& cell, ElementaryType type) {
    if (isReal(type)) return cell.real;
    if (type == ElementaryType::Ulint) {
        return static_cast<double>(static_cast<std::uint64_t>(cell.whole));
    }
    return static_cast<double>(cell.whole);
}

template <typename T>
std::int64_t roundTo(double value, runtime::Context& context) {
    return static_cast<std::int64_t>(runtime::convert<T>(value, context));
}

ir::Cell fromReal(double value, ElementaryType type, runtime::Context& context) {
    ir::Cell cell;
    switch (type) {
        case ElementaryType::Real:
            cell.real = static_cast<double>(static_cast<float>(value));
            break;
        case ElementaryType::Lreal: cell.real = value; break;
        case ElementaryType::Sint: cell.whole = roundTo<std::int8_t>(value, context); break;
        case ElementaryType::Int: cell.whole = roundTo<std::int16_t>(value, context); break;
        case ElementaryType::Dint: cell.whole = roundTo<std::int32_t>(value, context); break;
        case ElementaryType::Usint: cell.whole = roundTo<std::uint8_t>(value, context); break;
        case ElementaryType::Uint: cell.whole = roundTo<std::uint16_t>(value, context); break;
        case ElementaryType::Udint: cell.whole = roundTo<std::uint32_t>(value, context); break;
        case ElementaryType::Ulint: cell.whole = roundTo<std::uint64_t>(value, context); break;
        default: cell.whole = roundTo<std::int64_t>(value, context); break;
    }
    return cell;
}

std::string timeText(std::int64_t nanoseconds) {
    if (nanoseconds < 0) return "-" + timeText(-(nanoseconds + 1));
    const std::int64_t milliseconds = nanoseconds / 1'000'000;
    if (milliseconds < 1000) {
        const std::int64_t micros = nanoseconds / 1000 % 1000;
        char text[40];
        if (micros == 0) return "T#" + std::to_string(milliseconds) + "ms";
        std::snprintf(text, sizeof text, "T#%d.%03dms", static_cast<int>(milliseconds),
                      static_cast<int>(micros));
        return text;
    }
    const std::int64_t minutes = milliseconds / 60'000;
    std::string text = "T#";
    if (minutes >= 60) text += std::to_string(minutes / 60) + "h";
    if (minutes > 0) text += std::to_string(minutes % 60) + "m";
    char seconds[24];
    std::snprintf(seconds, sizeof seconds, "%d.%02ds", static_cast<int>(milliseconds / 1000 % 60),
                  static_cast<int>(milliseconds % 1000 / 10));
    return text + seconds;
}

}  // namespace

std::string textOf(const ir::Cell& cell, ElementaryType type) {
    if (type == ElementaryType::Bool) return cell.whole != 0 ? "TRUE" : "FALSE";
    if (type == ElementaryType::Time) return timeText(cell.whole);
    if (type == ElementaryType::Ulint) {
        return std::to_string(static_cast<std::uint64_t>(cell.whole));
    }
    if (!isReal(type)) return std::to_string(cell.whole);
    if (!std::isfinite(cell.real)) {
        return std::isnan(cell.real) ? "NaN" : cell.real > 0 ? "infinity" : "-infinity";
    }
    char text[40];
    std::snprintf(text, sizeof text, type == ElementaryType::Real ? "%.6g" : "%.12g", cell.real);
    std::string result = text;
    for (char& c : result) {
        if (c == ',') c = '.';  // Some systems follow the PC's region here.
    }
    return isWholeNumber(result) ? result + ".0" : result;
}

// ---------------------------------------------------------------------------

Simulation::Simulation(const std::vector<const SourceFile*>& files, const HardwareFile* hardware,
                       const ProjectSettings& settings)
    : overflow_(overflowOf(settings.integerOverflow)) {
    ir::Module module = makeModule();
    for (const SourceFile* file : files) {
        for (const Program& program : file->programs) lowerProgram(program, module);
    }
    machine_ = std::make_unique<Machine>(std::move(module), overflow_);

    const ir::Module& lowered = machine_->module();
    for (const ir::Program& program : lowered.programs) {
        probes_.emplace_back();
        for (const ir::Probe& probe : program.probes) {
            probes_.back()[{probe.pos.line, probe.pos.column, probe.pin}] = probe.slot;
        }
    }
    if (hardware == nullptr) {
        for (std::size_t i = 0; i < lowered.programs.size(); ++i) {
            order_.push_back(static_cast<int>(i));
        }
    } else {
        addLinks(*hardware);
    }
    addVariables();
}

void Simulation::addVariables() {
    const ir::Module& module = machine_->module();
    for (std::size_t i = 0; i < module.variables.size(); ++i) {
        const ir::Variable& variable = module.variables[i];
        Item item{};
        switch (variable.role) {
            case ir::Variable::Role::Declared: item.kind = Item::Kind::Variable; break;
            case ir::Variable::Role::Pin: item.kind = Item::Kind::Block; break;
            case ir::Variable::Role::Step: item.kind = Item::Kind::Step; break;
            case ir::Variable::Role::Hidden: continue;
        }
        item.program = module.programs[static_cast<std::size_t>(variable.program)].name;
        item.name = variable.name;
        item.type = variable.type;
        item.isWritten = variable.isWritten || item.kind != Item::Kind::Variable;
        item.slot = static_cast<ir::Slot>(i);
        index_[keyOf(item.program, item.name)] = static_cast<int>(items_.size());
        items_.push_back(std::move(item));
    }
}

int Simulation::addChannel(const std::string& name, ElementaryType type, Item::Kind kind) {
    const auto [existing, isNew] = index_.emplace(keyOf("", name), static_cast<int>(items_.size()));
    if (isNew) items_.push_back({kind, "", name, type, kind == Item::Kind::Output, -1, {}});
    return existing->second;
}

void Simulation::addLinks(const HardwareFile& hardware) {
    const ir::Module& module = machine_->module();
    const auto programIndex = [&module](const std::string& name) {
        for (std::size_t i = 0; i < module.programs.size(); ++i) {
            if (sameName(module.programs[i].name, name)) return static_cast<int>(i);
        }
        return -1;
    };
    for (const HardwareSection& section : hardware.sections) {
        if (section.keyword != "TASK") continue;
        for (const Reference& program : section.programs) {
            const int index = programIndex(program.name);
            if (index >= 0) order_.push_back(index);
        }
        for (const HardwareSetting& setting : section.settings) {
            const auto* value = std::get_if<Value>(&setting.value);
            const auto* time = value ? std::get_if<TimeLiteral>(value) : nullptr;
            if (setting.name == "EVERY" && time != nullptr) period_ = time->nanoseconds;
        }
    }

    // First what can fail, so that it is at the top of the list.
    for (const ResolvedLink& link : hardware.links) {
        const std::string owner = link.channel.substr(0, link.channel.find('.'));
        if (sameName(owner, "Local")) continue;
        const int ok = addChannel(owner + ".OK", ElementaryType::Bool, Item::Kind::Status);
        items_[static_cast<std::size_t>(ok)].value.whole = 1;
    }
    for (const ResolvedLink& resolved : hardware.links) {
        const int program = programIndex(resolved.program);
        ir::Slot slot = -1;
        for (std::size_t i = 0; i < module.variables.size(); ++i) {
            const ir::Variable& variable = module.variables[i];
            if (variable.program == program && variable.role == ir::Variable::Role::Declared &&
                sameName(variable.name, resolved.variable)) {
                slot = static_cast<ir::Slot>(i);
            }
        }
        if (slot < 0) continue;
        Link link;
        link.slot = slot;
        link.variableType = module.variables[static_cast<std::size_t>(slot)].type;
        link.source = resolved.source;
        const std::size_t dot = resolved.channel.find('.');
        const std::string owner = resolved.channel.substr(0, dot);
        const std::string point = toUpper(resolved.channel.substr(dot + 1));
        const bool isLocal = sameName(owner, "Local");
        const bool isStatus = !isLocal && (point == "OK" || point == "FAULT" ||
                                           point == "NO_REPLY" || point == "REJECTED");
        link.channel = addChannel(resolved.channel, resolved.channelType,
                                  isStatus                 ? Item::Kind::Status
                                  : resolved.source.isOutput ? Item::Kind::Output
                                                             : Item::Kind::Input);
        // The status bits themselves still arrive when a device fails.
        if (!isLocal && !isStatus) link.status = find("", owner + ".OK");
        if (resolved.source.fallback) {
            link.fallback = cellOf(*resolved.source.fallback, link.source.isOutput
                                                                  ? resolved.channelType
                                                                  : link.variableType);
        }
        links_.push_back(std::move(link));
    }
}

const std::string& Simulation::programName(int index) const {
    return machine_->module().programs[static_cast<std::size_t>(index)].name;
}

bool Simulation::hasProgram(const std::string& name) const {
    for (int index : order_) {
        if (sameName(programName(index), name)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Running

void Simulation::reset() {
    machine_->reset();
    time_ = 0;
    hasStopped_ = false;
    for (Item& item : items_) {
        if (item.kind == Item::Kind::Output) item.value = {};
    }
}

void Simulation::scan() {
    if (hasStopped_) return;
    updateStatus();
    readInputs();
    hasStopped_ = !machine_->scan(order_, period_);
    time_ += period_;
    writeOutputs();
}

// NO_REPLY and FAULT are the opposite of OK.
void Simulation::updateStatus() {
    for (Item& item : items_) {
        if (item.kind != Item::Kind::Status) continue;
        const std::size_t dot = item.name.find('.');
        const std::string bit = toUpper(item.name.substr(dot + 1));
        if (bit != "NO_REPLY" && bit != "FAULT") continue;
        const int ok = find("", item.name.substr(0, dot) + ".OK");
        item.value.whole = items_[static_cast<std::size_t>(ok)].value.whole == 0 ? 1 : 0;
    }
}

void Simulation::readInputs() {
    for (const Link& link : links_) {
        if (link.source.isOutput || machine_->isForced(link.slot)) continue;
        const bool hasFailed =
            link.status >= 0 && items_[static_cast<std::size_t>(link.status)].value.whole == 0;
        if (!hasFailed) {
            machine_->set(link.slot,
                          carry(link, items_[static_cast<std::size_t>(link.channel)].value));
        } else if (link.source.fallback) {
            machine_->set(link.slot, link.fallback);
        }
        // Otherwise it keeps its last value.
    }
}

void Simulation::writeOutputs() {
    for (const Link& link : links_) {
        if (!link.source.isOutput) continue;
        ir::Cell& output = items_[static_cast<std::size_t>(link.channel)].value;
        output = hasStopped_ ? link.fallback : carry(link, machine_->value(link.slot));
    }
}

ir::Cell Simulation::carry(const Link& link, ir::Cell value) {
    const ElementaryType channelType = items_[static_cast<std::size_t>(link.channel)].type;
    const ElementaryType from = link.source.isOutput ? link.variableType : channelType;
    const ElementaryType to = link.source.isOutput ? channelType : link.variableType;
    if (link.source.isInverted) value.whole = value.whole == 0 ? 1 : 0;
    if (!link.source.scale && !isReal(from) && !isReal(to)) return value;

    double amount = toReal(value, from);
    if (link.source.scale) {
        const HardwareScale& scale = *link.source.scale;
        const auto number = [](const NumberLiteral& literal) {
            return cellOf(literal, ElementaryType::Lreal).real;
        };
        const double low = number(scale.fromLow);
        const double part = (amount - low) / (number(scale.fromHigh) - low);
        amount = number(scale.toLow) + part * (number(scale.toHigh) - number(scale.toLow));
    }
    runtime::Context context;
    context.overflow = runtime::Overflow::Hold;  // A signal cannot wrap around.
    return fromReal(amount, to, context);
}

// ---------------------------------------------------------------------------
// Watching

int Simulation::find(const std::string& program, const std::string& name) const {
    const auto found = index_.find(keyOf(program, name));
    return found == index_.end() ? -1 : found->second;
}

ir::Cell Simulation::value(int item) const {
    const Item& source = items_[static_cast<std::size_t>(item)];
    return source.slot < 0 ? source.value : machine_->value(source.slot);
}

std::string Simulation::text(int item) const {
    return textOf(value(item), items_[static_cast<std::size_t>(item)].type);
}

void Simulation::set(int item, const ir::Cell& cell) {
    Item& target = items_[static_cast<std::size_t>(item)];
    if (target.slot < 0) target.value = cell;
    else machine_->set(target.slot, cell);
    updateStatus();
}

std::string Simulation::setText(int item, const std::string& text) {
    const ElementaryType type = items_[static_cast<std::size_t>(item)].type;
    const std::string what = std::string(nameOf(type)) + (type == ElementaryType::Bool
                                                              ? ", so write TRUE or FALSE"
                                                          : type == ElementaryType::Time
                                                              ? ", so write a time like T#3s"
                                                              : ", so write a number");
    Diagnostics diagnostics;
    Lexer lexer(text, diagnostics);
    const Token token = lexer.next();
    if (diagnostics.hasErrors() || lexer.next().kind != TokenKind::EndOfFile) {
        return "This is a " + what + ".";
    }
    Value value;
    if (token.kind == TokenKind::Number) {
        value = NumberLiteral{token.text, {}};
        if (type == ElementaryType::Bool && (token.text == "0" || token.text == "1")) {
            value = BoolLiteral{token.text == "1", {}};
        }
    } else if (token.kind == TokenKind::Time) {
        value = TimeLiteral{token.text, token.nanoseconds, {}};
    } else if (sameName(token.text, "TRUE") || sameName(token.text, "FALSE")) {
        value = BoolLiteral{sameName(token.text, "TRUE"), {}};
    } else {
        return "This is a " + what + ".";
    }
    const LiteralProblem problem = checkLiteral(value, type);
    if (!problem.id.empty()) return problem.message + ".";
    set(item, cellOf(value, type));
    return "";
}

void Simulation::force(int item, bool isForced) {
    const ir::Slot slot = items_[static_cast<std::size_t>(item)].slot;
    if (slot >= 0) machine_->force(slot, isForced);
}

bool Simulation::isForced(int item) const {
    const ir::Slot slot = items_[static_cast<std::size_t>(item)].slot;
    return slot >= 0 && machine_->isForced(slot);
}

int Simulation::inputOf(int item) const {
    const ir::Slot slot = items_[static_cast<std::size_t>(item)].slot;
    for (const Link& link : links_) {
        if (slot >= 0 && link.slot == slot && !link.source.isOutput) return link.channel;
    }
    return -1;
}

ir::Slot Simulation::slotAt(const std::string& program, const std::string& name, SourcePos pos,
                            int pin) const {
    if (!name.empty()) {
        const int item = find(program, name);
        return item < 0 ? -1 : items_[static_cast<std::size_t>(item)].slot;
    }
    const ir::Module& module = machine_->module();
    for (std::size_t i = 0; i < module.programs.size(); ++i) {
        if (!sameName(module.programs[i].name, program)) continue;
        const auto found = probes_[i].find({pos.line, pos.column, pin});
        if (found != probes_[i].end()) return found->second;
    }
    return -1;
}

bool Simulation::isOn(const std::string& program, const std::string& name, SourcePos pos,
                      int pin) const {
    const ir::Slot slot = slotAt(program, name, pos, pin);
    if (slot < 0) return false;
    const ir::Variable& variable = machine_->module().variables[static_cast<std::size_t>(slot)];
    return variable.type == ElementaryType::Bool && machine_->value(slot).whole != 0;
}

std::string Simulation::textAt(const std::string& program, const std::string& name, SourcePos pos,
                               int pin) const {
    const ir::Slot slot = slotAt(program, name, pos, pin);
    if (slot < 0) return "";
    const ElementaryType type =
        machine_->module().variables[static_cast<std::size_t>(slot)].type;
    return type == ElementaryType::Bool ? "" : textOf(machine_->value(slot), type);
}

}  // namespace atropos
