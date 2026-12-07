// uniform.cpp : STUB, for Matt to replace with the implementation.
//
// Returns NaN, which fails every check. It exists so the build links and the gate
// tests compile while they wait, disabled.

#include "uniform.h"

#include <limits>

namespace deep_pricer::mc {

double uniform_open01(std::uint32_t /*x*/) { return std::numeric_limits<double>::quiet_NaN(); }

}  // namespace deep_pricer::mc
