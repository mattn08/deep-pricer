// inverse_normal.h : the inverse standard normal CDF, Phi^{-1}(u).
//
// Wichura, "Algorithm AS 241: The percentage points of the normal distribution",
// Applied Statistics 37 (1988), PPND16.
//
// Gate (docs/build-order.md, Step 3, item 3): matches
// cpp/tests/data/inverse_normal.csv, a 50-digit mpmath table from the centre out
// to u = 1e-300 in both tails, to a relative 1e-14, and is exactly 0 at u = 1/2.

#pragma once

namespace deep_pricer::mc {

// 0 < u < 1.
double inverse_normal_cdf(double u);

}  // namespace deep_pricer::mc
