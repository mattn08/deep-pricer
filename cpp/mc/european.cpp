// european.cpp : STUB, for Matt to replace with the implementation.
//
// Returns NaN for the price and the standard error, which fails every check. It
// exists so the build links and the gate tests compile while they wait, disabled.

#include "european.h"

#include <limits>

namespace deep_pricer::mc {

McResult price_european(OptionType /*type*/, double /*S*/, double /*K*/, double /*T*/,
                        double /*r*/, double /*b*/, double /*sigma*/, std::size_t /*paths*/,
                        std::uint64_t /*seed*/, std::uint32_t /*stream*/) {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  return {nan, nan};
}

}  // namespace deep_pricer::mc
