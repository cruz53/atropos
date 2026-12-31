// The standard functions (spec/structured-text.md section 6), and what an I/O link does to
// a value. The simulator and generated programs both use them.
//
// Licensed under Apache 2.0, unlike most of the repository. See runtime/LICENSE.
#pragma once

#include <cmath>

#include "arithmetic.h"

namespace atropos::runtime {

// All inputs of these are worked out, also the one that is not used.
template <typename T>
T minimum(T a, T b) { return b < a ? b : a; }
template <typename T>
T maximum(T a, T b) { return a < b ? b : a; }
template <typename T>
T select(bool isSecond, T a, T b) { return isSecond ? b : a; }

template <typename T>
T squareRoot(T x, Context& c) { return checkedReal<T>(std::sqrt(x), std::isfinite(x), c); }
template <typename T>
T naturalLog(T x, Context& c) { return checkedReal<T>(std::log(x), std::isfinite(x), c); }
template <typename T>
T decimalLog(T x, Context& c) { return checkedReal<T>(std::log10(x), std::isfinite(x), c); }
template <typename T>
T exponential(T x, Context& c) { return checkedReal<T>(std::exp(x), std::isfinite(x), c); }
template <typename T>
T power(T x, T y, Context& c) {
    return checkedReal<T>(std::pow(x, y), std::isfinite(x) && std::isfinite(y), c);
}
template <typename T>
T sine(T x, Context& c) { return checkedReal<T>(std::sin(x), std::isfinite(x), c); }
template <typename T>
T cosine(T x, Context& c) { return checkedReal<T>(std::cos(x), std::isfinite(x), c); }
template <typename T>
T tangent(T x, Context& c) { return checkedReal<T>(std::tan(x), std::isfinite(x), c); }
template <typename T>
T arcSine(T x, Context& c) { return checkedReal<T>(std::asin(x), std::isfinite(x), c); }
template <typename T>
T arcCosine(T x, Context& c) { return checkedReal<T>(std::acos(x), std::isfinite(x), c); }
template <typename T>
T arcTangent(T x, Context& c) { return checkedReal<T>(std::atan(x), std::isfinite(x), c); }

// SCALE a..b TO c..d
inline double scaled(double value, double fromLow, double fromHigh, double toLow, double toHigh) {
    return toLow + (value - fromLow) / (fromHigh - fromLow) * (toHigh - toLow);
}

// A signal on its way to a variable or a channel. It stops at the ends of the type,
// whatever the project does about overflow, because a signal cannot wrap around.
template <typename To>
To signal(double value) {
    Context context;
    context.overflow = Overflow::Hold;
    return convert<To>(value, context);
}

}  // namespace atropos::runtime
