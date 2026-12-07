// uniform.h : the map from a 32-bit random word to a uniform on (0, 1).
//
// Gate (docs/build-order.md, Step 3, item 2): strictly inside (0, 1) at both
// extreme words, 0 and 2^32 - 1, so the inverse normal CDF never sees 0 or 1.

#pragma once

#include <cstdint>

namespace deep_pricer::mc {

double uniform_open01(std::uint32_t x);

}  // namespace deep_pricer::mc
