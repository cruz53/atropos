// Arithmetic with the overflow rules of Atropos (spec/project-settings.md section 3 and
// spec/structured-text.md section 6). The simulator and generated programs both use it.
//
// Licensed under Apache 2.0, unlike most of the repository. See runtime/LICENSE.
#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace atropos::runtime {

enum class Overflow { Wrap, Hold, Fault };

enum class Fault {
    None,
    IntegerOverflow,
    DivisionByZero,
    RealOverflow,  // The result is infinite or not a number.
};

// Collects what goes wrong. A recorded fault has a defined result, and the program keeps
// running. A stopping fault does not, and whoever runs the program has to stop it.
struct Context {
    Overflow overflow = Overflow::Wrap;
    Fault recorded = Fault::None;
    Fault stopping = Fault::None;
};

// What an integer operation gives when the exact result does not fit.
template <typename T>
T overflowed(T wrapped, bool isAboveRange, Context& context) {
    if (context.overflow == Overflow::Fault) {
        context.stopping = Fault::IntegerOverflow;
        return wrapped;
    }
    context.recorded = Fault::IntegerOverflow;
    if (context.overflow == Overflow::Wrap) return wrapped;
    return isAboveRange ? std::numeric_limits<T>::max() : std::numeric_limits<T>::min();
}

// The result of an operation on real numbers that had ordinary inputs.
template <typename T>
T checkedReal(T result, bool hadOrdinaryInputs, Context& context) {
    if (hadOrdinaryInputs && !std::isfinite(result)) context.recorded = Fault::RealOverflow;
    return result;
}

template <typename T>
T add(T a, T b, Context& context) {
    if constexpr (std::is_floating_point_v<T>) {
        return checkedReal<T>(a + b, std::isfinite(a) && std::isfinite(b), context);
    } else {
        T result;
        if (!__builtin_add_overflow(a, b, &result)) return result;
        return overflowed(result, b > 0, context);
    }
}

template <typename T>
T subtract(T a, T b, Context& context) {
    if constexpr (std::is_floating_point_v<T>) {
        return checkedReal<T>(a - b, std::isfinite(a) && std::isfinite(b), context);
    } else {
        T result;
        if (!__builtin_sub_overflow(a, b, &result)) return result;
        return overflowed(result, b < 0, context);
    }
}

template <typename T>
T multiply(T a, T b, Context& context) {
    if constexpr (std::is_floating_point_v<T>) {
        return checkedReal<T>(a * b, std::isfinite(a) && std::isfinite(b), context);
    } else {
        T result;
        if (!__builtin_mul_overflow(a, b, &result)) return result;
        return overflowed(result, (a < 0) == (b < 0), context);
    }
}

template <typename T>
T divide(T a, T b, Context& context) {
    if constexpr (std::is_floating_point_v<T>) {
        return checkedReal<T>(a / b, std::isfinite(a) && std::isfinite(b), context);
    } else {
        if (b == 0) {
            context.stopping = Fault::DivisionByZero;
            return 0;
        }
        // The one quotient that does not fit: the smallest number divided by -1.
        if constexpr (std::is_signed_v<T>) {
            if (b == -1) return subtract<T>(0, a, context);
        }
        return static_cast<T>(a / b);
    }
}

// Takes the sign of the left side.
template <typename T>
T modulo(T a, T b, Context& context) {
    if (b == 0) {
        context.stopping = Fault::DivisionByZero;
        return 0;
    }
    if constexpr (std::is_signed_v<T>) {
        if (b == -1) return 0;
    }
    return static_cast<T>(a % b);
}

template <typename T>
T negate(T value, Context& context) {
    if constexpr (std::is_floating_point_v<T>) return -value;
    else return subtract<T>(0, value, context);
}

template <typename T>
T absolute(T value, Context& context) {
    return value < 0 ? negate(value, context) : value;
}

// Real to integer. 'value' is already a whole number, infinite, or not a number.
template <typename To>
To fromWholeReal(double value, Context& context) {
    if (std::isnan(value)) {
        if (context.overflow == Overflow::Fault) context.stopping = Fault::IntegerOverflow;
        else context.recorded = Fault::IntegerOverflow;
        return 0;
    }
    // Both ends are exact as a double: the largest is one less than a power of two.
    const double end = std::ldexp(1.0, std::numeric_limits<To>::digits);
    const double low = std::is_signed_v<To> ? -end : 0.0;
    if (value >= low && value < end) return static_cast<To>(value);
    To wrapped = 0;
    if (std::isfinite(value)) {
        const double range = std::ldexp(1.0, 64);
        double rest = std::fmod(value, range);
        if (rest < 0) rest += range;
        if (rest < range) wrapped = static_cast<To>(static_cast<std::uint64_t>(rest));
    }
    return overflowed(wrapped, value > 0, context);
}

// REAL_TO_INT and all the others. Reals round to the nearest whole number, and halves to
// the even one.
template <typename To, typename From>
To convert(From value, Context& context) {
    if constexpr (std::is_floating_point_v<To>) {
        const To result = static_cast<To>(value);
        if constexpr (std::is_floating_point_v<From>) {
            return checkedReal<To>(result, std::isfinite(value), context);
        } else {
            return result;
        }
    } else if constexpr (std::is_floating_point_v<From>) {
        return fromWholeReal<To>(std::nearbyint(static_cast<double>(value)), context);
    } else {
        To result;
        if (!__builtin_add_overflow(value, From{0}, &result)) return result;
        return overflowed(result, value > 0, context);
    }
}

template <typename From>
std::int32_t truncate(From value, Context& context) {
    return fromWholeReal<std::int32_t>(std::trunc(static_cast<double>(value)), context);
}

}  // namespace atropos::runtime
