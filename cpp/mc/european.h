// european.h : Monte Carlo prices of European calls and puts under Black-Scholes.
//
// One exact draw of the terminal price per path,
//   S_T = S exp((b - sigma^2 / 2) T + sigma sqrt(T) Z),
// so there is no discretisation bias. b and r follow analytic.h: b is the drift
// of the forward and r only discounts.
//
// A path's draws depend only on (seed, stream, path index). How those become
// Philox's key and counter is the engine's choice.
//
// Gate (docs/build-order.md, Step 3, items 4 and 5): 120 estimates on separate
// streams, each within 4 standard errors of black_scholes_call or
// black_scholes_put, with the sum of their squared z-scores inside the
// chi-square bounds; and the same (seed, stream) gives bit-identical results on
// repeated runs.

#pragma once

#include <cstddef>
#include <cstdint>

namespace deep_pricer::mc {

enum class OptionType : std::uint8_t { Call, Put };

struct McResult {
  double price = 0.0;
  // Sample standard deviation of the discounted payoffs (n - 1 denominator)
  // over sqrt(n).
  double standard_error = 0.0;
};

McResult price_european(OptionType type, double S, double K, double T, double r, double b,
                        double sigma, std::size_t paths, std::uint64_t seed,
                        std::uint32_t stream);

}  // namespace deep_pricer::mc
