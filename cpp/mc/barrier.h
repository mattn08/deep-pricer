// barrier.h : Monte Carlo prices of up-and-out and up-and-in calls under Black-Scholes.
//
// The contract is the closed forms' (analytic.h): barrier H above spot; a knock-out
// pays its rebate at the hit, a knock-in pays its rebate at expiry if the barrier
// was never touched. b and r follow analytic.h: b is the drift of the forward and r
// only discounts.
//
// Paths: `steps` equally spaced monitoring dates t_i = i T / steps, and an exact step
// in log space between them,
//   ln S(t_i) = ln S(t_{i-1}) + (b - sigma^2 / 2) dt + sigma sqrt(dt) Z_i,  dt = T / steps,
// so the only bias is the monitoring's. A path's draws depend only on (seed, stream,
// path index, step); counter word 3 carries the step (philox.h).
//
// Two ways to watch the barrier:
//
//   Discrete        knocks out only when a monitoring date is at or past H, and pays
//                   a knock-out's rebate on that date. This misses crossings between
//                   dates, so it is biased against the continuous contract; Step 4
//                   measures by how much.
//   BrownianBridge  weights each path by the bridge's probability of staying below H
//                   between dates, and draws a knock-out's hit time from the bridge's
//                   first-passage distribution within the step. Unbiased against the
//                   continuous contract at any number of steps.
//
// Spot already at or past H means the event has happened, under either monitoring,
// as in analytic.h: a knock-out returns {rebate, 0}, the rebate undiscounted and
// exact, and a knock-in is the vanilla. H = +infinity is allowed and is never
// reached, so the up-and-out is the vanilla.
//
// The standard error is the sample standard deviation of the discounted per-path
// values (n - 1 denominator) over sqrt(n), as in european.h.
//
// Gate (docs/build-order.md, Step 4): with H = +infinity the up-and-out reproduces
// black_scholes_call; the bridge-corrected prices of Haug's Table 4-13 rows match
// up_and_out_call and up_and_in_call within standard errors at 1, 4, 16 and 64 steps;
// the discrete bias, rebate 0, is positive and shrinks as steps grow; spot at the
// barrier, in-out parity, and determinism.

#pragma once

#include "european.h"

#include <cstddef>
#include <cstdint>

namespace deep_pricer::mc {

enum class BarrierType : std::uint8_t { UpAndOut, UpAndIn };

enum class Monitoring : std::uint8_t { Discrete, BrownianBridge };

McResult price_up_barrier_call(BarrierType type, Monitoring monitoring, double S, double K,
                               double H, double rebate, double T, double r, double b,
                               double sigma, std::size_t steps, std::size_t paths,
                               std::uint64_t seed, std::uint32_t stream);

}  // namespace deep_pricer::mc
