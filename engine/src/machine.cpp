#include "machine.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace atropos {

using ir::Cell;
using ir::Node;
using ir::Op;
using ir::Statement;

namespace {

// Statements and loop passes in one scan. A real scan does a tiny part of this, and
// this many still take well under a second.
constexpr std::int64_t kMaxWork = 3'000'000;

template <typename T>
T get(const Cell& cell) {
    if constexpr (std::is_floating_point_v<T>) return static_cast<T>(cell.real);
    else return static_cast<T>(cell.whole);
}

template <typename T>
Cell make(T value) {
    Cell cell;
    if constexpr (std::is_floating_point_v<T>) cell.real = static_cast<double>(value);
    else cell.whole = static_cast<std::int64_t>(value);
    return cell;
}

// Calls a function template with the C++ type that holds a type of the language.
template <typename Function>
Cell withType(ElementaryType type, Function&& function) {
    switch (type) {
        case ElementaryType::Sint: return function(std::int8_t{});
        case ElementaryType::Int: return function(std::int16_t{});
        case ElementaryType::Dint: return function(std::int32_t{});
        case ElementaryType::Usint: return function(std::uint8_t{});
        case ElementaryType::Uint: return function(std::uint16_t{});
        case ElementaryType::Udint: return function(std::uint32_t{});
        case ElementaryType::Ulint: return function(std::uint64_t{});
        case ElementaryType::Real: return function(float{});
        case ElementaryType::Lreal: return function(double{});
        case ElementaryType::Bool:
        case ElementaryType::Lint:
        case ElementaryType::Time: break;
    }
    return function(std::int64_t{});
}

// The pins of each block, in the order of the catalog: the power input, the other
// inputs, and then the outputs.
template <typename Pins>
void eachInput(runtime::TON& b, Pins&& pin) { pin(b.IN); pin(b.PT); }
template <typename Pins>
void eachInput(runtime::TOF& b, Pins&& pin) { pin(b.IN); pin(b.PT); }
template <typename Pins>
void eachInput(runtime::TP& b, Pins&& pin) { pin(b.IN); pin(b.PT); }
template <typename Pins>
void eachInput(runtime::R_TRIG& b, Pins&& pin) { pin(b.CLK); }
template <typename Pins>
void eachInput(runtime::F_TRIG& b, Pins&& pin) { pin(b.CLK); }
template <typename Pins>
void eachInput(runtime::CTU& b, Pins&& pin) { pin(b.CU); pin(b.R); pin(b.PV); }
template <typename Pins>
void eachInput(runtime::CTD& b, Pins&& pin) { pin(b.CD); pin(b.LD); pin(b.PV); }
template <typename Pins>
void eachInput(runtime::CTUD& b, Pins&& pin) { pin(b.CU); pin(b.CD); pin(b.R); pin(b.LD); pin(b.PV); }
template <typename Pins>
void eachInput(runtime::SR& b, Pins&& pin) { pin(b.S1); pin(b.R); }
template <typename Pins>
void eachInput(runtime::RS& b, Pins&& pin) { pin(b.S); pin(b.R1); }

template <typename Timer, typename Pins>
auto eachOutput(Timer& b, Pins&& pin) -> decltype(b.ET, void()) { pin(b.Q); pin(b.ET); }
template <typename Pins>
void eachOutput(runtime::R_TRIG& b, Pins&& pin) { pin(b.Q); }
template <typename Pins>
void eachOutput(runtime::F_TRIG& b, Pins&& pin) { pin(b.Q); }
template <typename Pins>
void eachOutput(runtime::CTU& b, Pins&& pin) { pin(b.Q); pin(b.CV); }
template <typename Pins>
void eachOutput(runtime::CTD& b, Pins&& pin) { pin(b.Q); pin(b.CV); }
template <typename Pins>
void eachOutput(runtime::CTUD& b, Pins&& pin) { pin(b.QU); pin(b.QD); pin(b.CV); }
template <typename Pins>
void eachOutput(runtime::SR& b, Pins&& pin) { pin(b.Q1); }
template <typename Pins>
void eachOutput(runtime::RS& b, Pins&& pin) { pin(b.Q1); }

const char* messageFor(runtime::Fault fault) {
    switch (fault) {
        case runtime::Fault::IntegerOverflow: return "a whole number went past the end of its type";
        case runtime::Fault::DivisionByZero: return "division by zero";
        case runtime::Fault::RealOverflow: return "the result of a calculation is not a number";
        case runtime::Fault::None: break;
    }
    return "";
}

}  // namespace

Machine::Machine(ir::Module module, runtime::Overflow overflow) : module_(std::move(module)) {
    context_.overflow = overflow;
    reset();
}

void Machine::reset() {
    cells_.clear();
    for (const ir::Variable& variable : module_.variables) cells_.push_back(variable.initial);
    isForced_.assign(cells_.size(), false);
    blocks_.clear();
    for (const ir::Block& block : module_.blocks) {
        const std::string& type = block.type;
        if (type == "TON") blocks_.emplace_back(runtime::TON{});
        else if (type == "TOF") blocks_.emplace_back(runtime::TOF{});
        else if (type == "TP") blocks_.emplace_back(runtime::TP{});
        else if (type == "R_TRIG") blocks_.emplace_back(runtime::R_TRIG{});
        else if (type == "F_TRIG") blocks_.emplace_back(runtime::F_TRIG{});
        else if (type == "CTU") blocks_.emplace_back(runtime::CTU{});
        else if (type == "CTD") blocks_.emplace_back(runtime::CTD{});
        else if (type == "CTUD") blocks_.emplace_back(runtime::CTUD{});
        else if (type == "SR") blocks_.emplace_back(runtime::SR{});
        else blocks_.emplace_back(runtime::RS{});
    }
    scan_ = {};
    faults_.clear();
    reported_.clear();
}

bool Machine::scan(const std::vector<int>& programs, std::int64_t elapsed) {
    ++scan_.number;
    scan_.elapsed = elapsed;
    cells_[index(module_.elapsed)].whole = elapsed;
    work_ = 0;
    waiting_.clear();  // A fault can leave some behind.
    context_.recorded = context_.stopping = runtime::Fault::None;
    try {
        for (int program : programs) {
            program_ = program;
            run(module_.programs[index(program)].statements);
        }
    } catch (const Stop&) {
        return false;
    }
    return true;
}

std::vector<RuntimeFault> Machine::takeFaults() { return std::exchange(faults_, {}); }

// ---------------------------------------------------------------------------
// Statements

void Machine::countWork() {
    if (++work_ <= kMaxWork) return;
    report("this scan never ends; is there a loop that nothing stops?", true);
    throw Stop{};
}

void Machine::write(ir::Slot slot, const Cell& cell) {
    if (!isForced_[index(slot)]) cells_[index(slot)] = cell;
}

Machine::Flow Machine::run(const std::vector<Statement>& statements) {
    for (const Statement& statement : statements) {
        countWork();
        pos_ = statement.pos;
        switch (statement.kind) {
            case Statement::Kind::Store: {
                const Cell cell = evaluate(*statement.value);
                write(statement.slot, cell);
                break;
            }
            case Statement::Kind::If: {
                const bool isTrue = evaluate(*statement.value).whole != 0;
                const Flow flow = run(isTrue ? statement.body : statement.otherwise);
                if (flow != Flow::Next) return flow;
                break;
            }
            case Statement::Kind::Choose:
                for (const Statement& choice : statement.body) {
                    pos_ = choice.pos;
                    if (evaluate(*choice.value).whole == 0) continue;
                    const Flow flow = run(choice.body);
                    if (flow != Flow::Next) return flow;
                    break;
                }
                break;
            case Statement::Kind::While:
                for (bool isLeaving = false; !isLeaving;) {
                    countWork();
                    pos_ = statement.pos;
                    if (evaluate(*statement.value).whole == 0) break;
                    runLoopBody(statement, isLeaving);
                }
                break;
            case Statement::Kind::Repeat:
                for (bool isLeaving = false; !isLeaving;) {
                    countWork();
                    runLoopBody(statement, isLeaving);
                    pos_ = statement.pos;
                    if (!isLeaving && evaluate(*statement.value).whole != 0) break;
                }
                break;
            case Statement::Kind::For: runFor(statement); break;
            case Statement::Kind::Exit: return Flow::Exit;
            case Statement::Kind::Continue: return Flow::Continue;
            case Statement::Kind::Block: runBlock(statement.index); break;
            case Statement::Kind::Routine: run(module_.routines[index(statement.index)]); break;
        }
    }
    return Flow::Next;
}

Machine::Flow Machine::runLoopBody(const Statement& statement, bool& isLeaving) {
    const Flow flow = run(statement.body);
    isLeaving = flow == Flow::Exit;
    return flow;
}

// The number of passes is worked out first, so that a loop up to the largest value of a
// type ends like any other.
void Machine::runFor(const Statement& statement) {
    const std::int64_t from = evaluate(*statement.value).whole;
    const std::int64_t limit = evaluate(*statement.limit).whole;
    const bool isUnsigned = statement.value->type == ElementaryType::Ulint;
    const auto isPast = [&](std::int64_t a, std::int64_t b) {
        return isUnsigned ? static_cast<std::uint64_t>(a) > static_cast<std::uint64_t>(b) : a > b;
    };
    const bool isUp = statement.step > 0;
    if (isUp ? isPast(from, limit) : isPast(limit, from)) return;
    const std::uint64_t distance = isUp
                                       ? static_cast<std::uint64_t>(limit) - static_cast<std::uint64_t>(from)
                                       : static_cast<std::uint64_t>(from) - static_cast<std::uint64_t>(limit);
    const std::uint64_t size = isUp ? static_cast<std::uint64_t>(statement.step)
                                    : 0 - static_cast<std::uint64_t>(statement.step);
    const std::uint64_t last = distance / size;
    for (std::uint64_t pass = 0;; ++pass) {
        countWork();
        Cell cell;
        cell.whole = static_cast<std::int64_t>(
            static_cast<std::uint64_t>(from) +
            pass * static_cast<std::uint64_t>(statement.step));
        write(statement.slot, cell);
        bool isLeaving = false;
        runLoopBody(statement, isLeaving);
        if (isLeaving || pass == last) return;
    }
}

void Machine::runBlock(int number) {
    ir::Slot slot = module_.blocks[index(number)].firstPin;
    std::visit(
        [&](auto& block) {
            eachInput(block, [&](auto& pin) {
                using T = std::decay_t<decltype(pin)>;
                const std::int64_t whole = cells_[index(slot++)].whole;
                if constexpr (std::is_same_v<T, bool>) pin = whole != 0;
                else pin = static_cast<T>(whole);
            });
            block.run(scan_);
            eachOutput(block, [&](const auto& pin) {
                Cell cell;
                cell.whole = static_cast<std::int64_t>(pin);
                write(slot++, cell);
            });
        },
        blocks_[index(number)]);
}

// ---------------------------------------------------------------------------
// Expressions

// Goes down the first inputs to the start of the line, and calculates on the way back.
Cell Machine::evaluate(const Node& expression) {
    const std::size_t base = waiting_.size();
    const Node* node = &expression;
    while (node->kind == Node::Kind::Operation) {
        waiting_.push_back(node);
        node = node->inputs[0].get();
    }
    Cell result = node->kind == Node::Kind::Constant ? node->constant : cells_[index(node->slot)];
    while (waiting_.size() > base) {
        const Node& next = *waiting_.back();
        waiting_.pop_back();
        if (next.op == Op::And || next.op == Op::Or) {
            const bool isDecided = (result.whole != 0) == (next.op == Op::Or);
            if (!isDecided) result = evaluate(*next.inputs[1]);
            continue;
        }
        result = apply(next, result);
        if (context_.recorded != runtime::Fault::None ||
            context_.stopping != runtime::Fault::None) {
            checkFaults();
        }
    }
    return result;
}

Cell Machine::apply(const Node& expression, const Cell& a) {
    const Cell b = expression.inputs.size() > 1 ? evaluate(*expression.inputs[1]) : Cell{};
    const ElementaryType inputType = expression.inputs[0]->type;
    const auto compare = [&](auto test) {
        return withType(inputType, [&](auto zero) {
            using T = decltype(zero);
            return make<std::int64_t>(test(get<T>(a), get<T>(b)) ? 1 : 0);
        });
    };
    const auto calculate = [&](auto function) {
        return withType(expression.type, [&](auto zero) {
            using T = decltype(zero);
            return make<T>(function(get<T>(a), get<T>(b)));
        });
    };
    // A function of real numbers. The checks allow no others.
    const auto ofReal = [&](auto function) {
        return withType(expression.type, [&](auto zero) -> Cell {
            using T = decltype(zero);
            if constexpr (std::is_floating_point_v<T>) return make<T>(function(get<T>(a)));
            else return {};
        });
    };

    switch (expression.op) {
        case Op::And:
        case Op::Or: break;  // Done by the caller.
        case Op::Xor: return make<std::int64_t>((a.whole != 0) != (b.whole != 0) ? 1 : 0);
        case Op::Not: return make<std::int64_t>(a.whole == 0 ? 1 : 0);
        case Op::Less: return compare([](auto x, auto y) { return x < y; });
        case Op::LessEqual: return compare([](auto x, auto y) { return x <= y; });
        case Op::Greater: return compare([](auto x, auto y) { return x > y; });
        case Op::GreaterEqual: return compare([](auto x, auto y) { return x >= y; });
        case Op::Equal: return compare([](auto x, auto y) { return x == y; });
        case Op::NotEqual: return compare([](auto x, auto y) { return x != y; });
        case Op::Add: return calculate([&](auto x, auto y) { return runtime::add(x, y, context_); });
        case Op::Subtract:
            return calculate([&](auto x, auto y) { return runtime::subtract(x, y, context_); });
        case Op::Multiply:
            return calculate([&](auto x, auto y) { return runtime::multiply(x, y, context_); });
        case Op::Divide:
            return calculate([&](auto x, auto y) { return runtime::divide(x, y, context_); });
        case Op::Modulo:
            return calculate([&](auto x, auto y) {
                if constexpr (std::is_integral_v<decltype(x)>) {
                    return runtime::modulo(x, y, context_);
                } else {
                    return x;  // The checks allow only whole numbers.
                }
            });
        case Op::Negate: return calculate([&](auto x, auto) { return runtime::negate(x, context_); });
        case Op::Absolute:
            return calculate([&](auto x, auto) { return runtime::absolute(x, context_); });
        case Op::Minimum: return calculate([](auto x, auto y) { return runtime::minimum(x, y); });
        case Op::Maximum: return calculate([](auto x, auto y) { return runtime::maximum(x, y); });
        case Op::Select: {
            const Cell c = evaluate(*expression.inputs[2]);
            return a.whole != 0 ? c : b;
        }
        case Op::Convert:
            return withType(inputType, [&](auto from) {
                return withType(expression.type, [&](auto to) {
                    using To = decltype(to);
                    return make<To>(runtime::convert<To>(get<decltype(from)>(a), context_));
                });
            });
        case Op::Truncate:
            return make<std::int32_t>(runtime::truncate(get<double>(a), context_));
        case Op::SquareRoot:
            return ofReal([&](auto x) { return runtime::squareRoot(x, context_); });
        case Op::Ln: return ofReal([&](auto x) { return runtime::naturalLog(x, context_); });
        case Op::Log: return ofReal([&](auto x) { return runtime::decimalLog(x, context_); });
        case Op::Exp: return ofReal([&](auto x) { return runtime::exponential(x, context_); });
        case Op::Power:
            return calculate([&](auto x, auto y) {
                if constexpr (std::is_floating_point_v<decltype(x)>) {
                    return runtime::power(x, y, context_);
                } else {
                    return x;
                }
            });
        case Op::Sin: return ofReal([&](auto x) { return runtime::sine(x, context_); });
        case Op::Cos: return ofReal([&](auto x) { return runtime::cosine(x, context_); });
        case Op::Tan: return ofReal([&](auto x) { return runtime::tangent(x, context_); });
        case Op::Asin: return ofReal([&](auto x) { return runtime::arcSine(x, context_); });
        case Op::Acos: return ofReal([&](auto x) { return runtime::arcCosine(x, context_); });
        case Op::Atan: return ofReal([&](auto x) { return runtime::arcTangent(x, context_); });
    }
    return {};
}

// ---------------------------------------------------------------------------
// Faults

void Machine::checkFaults() {
    const runtime::Fault recorded = std::exchange(context_.recorded, runtime::Fault::None);
    const runtime::Fault stopping = std::exchange(context_.stopping, runtime::Fault::None);
    if (recorded != runtime::Fault::None) report(messageFor(recorded), false);
    if (stopping == runtime::Fault::None) return;
    report(messageFor(stopping), true);
    throw Stop{};
}

void Machine::report(const std::string& message, bool isStopping) {
    const RuntimeFault fault{program_, pos_, message, isStopping};
    const bool isKnown = std::any_of(
        reported_.begin(), reported_.end(), [&](const RuntimeFault& other) {
            return other.program == program_ && other.pos.line == pos_.line &&
                   other.pos.column == pos_.column && other.message == message;
        });
    if (isKnown && !isStopping) return;
    reported_.push_back(fault);
    faults_.push_back(fault);
}

}  // namespace atropos
