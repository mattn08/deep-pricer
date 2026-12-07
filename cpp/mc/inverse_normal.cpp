// inverse_normal.cpp : STUB, for Matt to replace with the implementation.
//
// Returns NaN, which fails every check. It exists so the build links and the gate
// tests compile while they wait, disabled.

#include "inverse_normal.h"

#include <limits>

namespace deep_pricer::mc {

double inverse_normal_cdf(double /*u*/) { return std::numeric_limits<double>::quiet_NaN(); }

}  // namespace deep_pricer::mc
