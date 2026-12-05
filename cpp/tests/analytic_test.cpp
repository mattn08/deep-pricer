// analytic_test.cpp : the harness for Step 2.
//
// Two kinds of test live here.
//
// 1. Golden-file tests, which compare against reference values from a named
//    source. Adding a case is a line of CSV, not a line of C++. They skip while
//    a table is absent, so the harness can be merged before the numbers exist.
//
// 2. Invariant tests, which need no reference values at all — put-call parity,
//    in-out parity, the barrier limit, arbitrage bounds. These catch the sign
//    and assembly errors that transcribed values often miss.
//
// A test still prefixed DISABLED_ is waiting on what its comment names.
//
// The barrier invariants take their parameters from the Black-Scholes reference
// grid and add the barrier and rebate levels below; the rows' own tolerances are
// used, as in PutCallParity. Rebates follow the convention in analytic.cpp: a
// knock-out pays at the hit, a knock-in at expiry if the barrier is never touched.

#include "../analytic/analytic.h"
#include "golden.h"
#include "tolerance.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace {

using deep_pricer::testing::GoldenRow;
using deep_pricer::testing::IsClose;

std::string data_path(const std::string& name) {
  return std::string(DEEP_PRICER_TEST_DATA_DIR) + "/" + name;
}

// Up-barrier levels as multiples of spot: near, moderate and far. With the grid's
// strike fixed at 100 and spot from 60 to 150, they put the barrier both above and
// below the strike, so both branches of each barrier formula are exercised.
constexpr std::array<double, 3> kBarrierOverSpot = {1.1, 1.5, 3.0};

// Barrier at or below spot, for the knocked-out and knocked-in on arrival cases.
constexpr std::array<double, 3> kBarrierAtOrBelowSpot = {1.0, 1.0 / 1.1, 1.0 / 1.5};

// Zero, and a rebate large enough that a missing or misplaced rebate term shows.
constexpr std::array<double, 2> kRebates = {0.0, 3.0};

// lower <= x <= upper, allowing the row's tolerance on each bound for rounding.
void ExpectWithin(double lower, double x, double upper, const GoldenRow& row) {
  EXPECT_LE(lower - (row.abs_tolerance + row.rel_tolerance * std::abs(lower)), x);
  EXPECT_LE(x, upper + (row.abs_tolerance + row.rel_tolerance * std::abs(upper)));
}

// Calls check(row) for every row of a table, with the row's label attached to any
// failure. Skips loudly when the table is not there yet rather than passing
// silently, which would be indistinguishable from a table of zero rows that all
// agree.
//
// Shared by both kinds of test: golden tests compare against row.expected,
// invariant tests read only the parameter columns.
template <typename Check>
void for_each_row(const std::string& file, Check check) {
  const std::string path = data_path(file);
  const std::vector<GoldenRow> rows = deep_pricer::testing::load_golden(path);
  if (rows.empty()) {
    GTEST_SKIP() << "no reference table at " << path
                 << " — generate it with python/tools/gen_reference.py and commit it";
  }
  for (const GoldenRow& row : rows) {
    SCOPED_TRACE(row.label.empty() ? row.source : row.label);
    check(row);
  }
}

// Runs a golden table through a pricing function.
template <typename Price>
void check_table(const std::string& file, Price price) {
  for_each_row(file, [&price](const GoldenRow& row) {
    EXPECT_TRUE(IsClose(price(row), row.expected, row.rel_tolerance, row.abs_tolerance, row.source));
  });
}

TEST(AnalyticGolden, BlackScholesCall) {
  check_table("black_scholes_call.csv", [](const GoldenRow& row) {
    return deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
  });
}

// The barrier tables are Haug's published values with a non-zero rebate, so they
// pin down the rebate legs, which the invariants below only bound or skip: F for
// the knock-out, E for the knock-in.
TEST(AnalyticGolden, UpAndOutCall) {
  check_table("up_and_out_call.csv", [](const GoldenRow& row) {
    return deep_pricer::up_and_out_call(row.S, row.K, row.H, row.rebate, row.T, row.r, row.b,
                                        row.sigma);
  });
}

TEST(AnalyticGolden, UpAndInCall) {
  check_table("up_and_in_call.csv", [](const GoldenRow& row) {
    return deep_pricer::up_and_in_call(row.S, row.K, row.H, row.rebate, row.T, row.r, row.b,
                                       row.sigma);
  });
}

// --- Invariants. Remove DISABLED_ as each becomes implementable. ------------

// C - P == S*e^{(b-r)T} - K*e^{-rT}. Catches discounting and carry errors that a
// single transcribed price will not.
//
// Inputs come from the Black-Scholes golden grid. Parity needs parameters, not
// reference prices, so row.expected and the row's tolerances go unused: they
// describe the call reference, not this identity. The grid's b != r rows
// (dividend yield, futures) matter most here, because everywhere else
// e^{(b-r)T} is 1 and a carry mistake cannot show.
TEST(AnalyticInvariant, PutCallParity) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double call =
        deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
    const double put =
        deep_pricer::black_scholes_put(row.S, row.K, row.T, row.r, row.b, row.sigma);

    auto const left = call - put;
	auto const right = row.S * std::exp((row.b - row.r) * row.T) - row.K * std::exp(-row.r * row.T);

    EXPECT_TRUE(IsClose(left, right, row.rel_tolerance, row.abs_tolerance, row.source));
  });
}

// Vol to zero leaves one deterministic path, S*e^{bt}, so each option is worth its
// payoff on the forward, discounted: C = max(0, S*e^{(b-r)T} - K*e^{-rT}) and
// P = max(0, K*e^{-rT} - S*e^{(b-r)T}). One of the degenerate cases CLAUDE.md asks
// to be treated as first-class.
//
// Waiting on a sigma = 0 branch. Today d_j divides by zero, and the infinities it
// returns happen to give the right price, except exactly at the forward (the
// grid's S = K, b = 0 rows), where it is 0/0 and the price is NaN.
TEST(AnalyticInvariant, DISABLED_ZeroVolatilityIsDeterministic) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double forward_value = row.S * std::exp((row.b - row.r) * row.T);
    const double strike_value = row.K * std::exp(-row.r * row.T);
    const double call = deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, 0.0);
    const double put = deep_pricer::black_scholes_put(row.S, row.K, row.T, row.r, row.b, 0.0);
    EXPECT_TRUE(IsClose(call, std::max(0.0, forward_value - strike_value), row.rel_tolerance,
                        row.abs_tolerance, row.source));
    EXPECT_TRUE(IsClose(put, std::max(0.0, strike_value - forward_value), row.rel_tolerance,
                        row.abs_tolerance, row.source));
  });
}

// At expiry an option is worth its intrinsic value, whatever the vol, carry or
// rate. Waiting on the same branch: today S = K is 0/0 in d_j and returns NaN.
TEST(AnalyticInvariant, DISABLED_ZeroExpiryIsIntrinsic) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double call = deep_pricer::black_scholes_call(row.S, row.K, 0.0, row.r, row.b, row.sigma);
    const double put = deep_pricer::black_scholes_put(row.S, row.K, 0.0, row.r, row.b, row.sigma);
    EXPECT_TRUE(IsClose(call, std::max(0.0, row.S - row.K), row.rel_tolerance, row.abs_tolerance,
                        row.source));
    EXPECT_TRUE(IsClose(put, std::max(0.0, row.K - row.S), row.rel_tolerance, row.abs_tolerance,
                        row.source));
  });
}

// Barrier far above spot cannot knock out, so the price must collapse onto the
// vanilla. Far means far in the distribution of ln S_T, not a fixed multiple of
// spot: 15 standard deviations plus the drift, where the hit probability is far
// below double precision. This checks A and the vanilla limit only: C and D vanish
// as H grows, so an error in them passes here and is caught by the bounds and
// in-out parity instead.
TEST(AnalyticInvariant, DistantBarrierRecoversVanilla) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double H =
        row.S * std::exp(std::abs(row.b) * row.T + 15.0 * row.sigma * std::sqrt(row.T));
    const double out =
        deep_pricer::up_and_out_call(row.S, row.K, H, 0.0, row.T, row.r, row.b, row.sigma);
    const double vanilla =
        deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
    EXPECT_TRUE(IsClose(out, vanilla, row.rel_tolerance, row.abs_tolerance, row.source));
  });
}

// The up-and-in mirror of the case above. Spot already at or above the barrier
// means the option knocked in on arrival, so it is the vanilla call exactly. The
// rebate is paid only if the barrier is never touched, so here it is never paid:
// check with a non-zero rebate, which catches a formula that adds the rebate term.
TEST(AnalyticInvariant, UpAndInSpotAtBarrierIsVanilla) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double vanilla =
        deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
    for (const double h : kBarrierAtOrBelowSpot) {
      for (const double rebate : kRebates) {
        SCOPED_TRACE("H/S = " + std::to_string(h) + ", rebate = " + std::to_string(rebate));
        const double in = deep_pricer::up_and_in_call(row.S, row.K, h * row.S, rebate, row.T,
                                                      row.r, row.b, row.sigma);
        EXPECT_TRUE(IsClose(in, vanilla, row.rel_tolerance, row.abs_tolerance, row.source));
      }
    }
  });
}

// in + out == vanilla, with zero rebate. The best available check on the eta/phi
// sign conventions. Zero rebate only: with the knock-out rebate paid at the hit
// and the knock-in rebate at expiry, in + out == vanilla + E + F, and E + F has no
// closed form simpler than the terms themselves.
TEST(AnalyticInvariant, InOutParity) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double vanilla =
        deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
    for (const double h : kBarrierOverSpot) {
      SCOPED_TRACE("H/S = " + std::to_string(h));
      const double H = h * row.S;
      const double in =
          deep_pricer::up_and_in_call(row.S, row.K, H, 0.0, row.T, row.r, row.b, row.sigma);
      const double out =
          deep_pricer::up_and_out_call(row.S, row.K, H, 0.0, row.T, row.r, row.b, row.sigma);
      EXPECT_TRUE(IsClose(in + out, vanilla, row.rel_tolerance, row.abs_tolerance, row.source));
    }
  });
}

// Spot already at or above the barrier means the option is dead on arrival and
// worth exactly the rebate: it is paid at the hit, which is now, so undiscounted.
TEST(AnalyticInvariant, SpotAtBarrierIsRebate) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    for (const double h : kBarrierAtOrBelowSpot) {
      for (const double rebate : kRebates) {
        SCOPED_TRACE("H/S = " + std::to_string(h) + ", rebate = " + std::to_string(rebate));
        const double out = deep_pricer::up_and_out_call(row.S, row.K, h * row.S, rebate, row.T,
                                                        row.r, row.b, row.sigma);
        EXPECT_TRUE(IsClose(out, rebate, row.rel_tolerance, row.abs_tolerance, row.source));
      }
    }
  });
}

// An up-and-out call whose barrier sits at or below the strike can only pay out
// where it has already knocked out, so with zero rebate it is worthless. A small
// positive number here is the classic Reiner-Rubinstein assembly bug. With a
// rebate it is worth only the rebate leg, which lies between 0 and the rebate.
TEST(AnalyticInvariant, BarrierBelowStrikeIsWorthless) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    for (const double h_over_k : {1.0, 1.0 / 1.1}) {
      SCOPED_TRACE("H/K = " + std::to_string(h_over_k));
      const double H = h_over_k * row.K;
      const double worthless =
          deep_pricer::up_and_out_call(row.S, row.K, H, 0.0, row.T, row.r, row.b, row.sigma);
      EXPECT_TRUE(IsClose(worthless, 0.0, row.rel_tolerance, row.abs_tolerance, row.source));
      const double rebate_only = deep_pricer::up_and_out_call(row.S, row.K, H, kRebates.back(),
                                                              row.T, row.r, row.b, row.sigma);
      ExpectWithin(0.0, rebate_only, kRebates.back(), row);
    }
  });
}

// max(0, S*e^{(b-r)T} - K*e^{-rT}) <= C <= S*e^{(b-r)T}, and with zero rebate the
// knock-out is worth between nothing and the vanilla.
TEST(AnalyticInvariant, ArbitrageBounds) {
  for_each_row("black_scholes_call.csv", [](const GoldenRow& row) {
    const double forward_value = row.S * std::exp((row.b - row.r) * row.T);
    const double strike_value = row.K * std::exp(-row.r * row.T);
    const double vanilla =
        deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
    ExpectWithin(std::max(0.0, forward_value - strike_value), vanilla, forward_value, row);
    for (const double h : kBarrierOverSpot) {
      SCOPED_TRACE("H/S = " + std::to_string(h));
      const double out = deep_pricer::up_and_out_call(row.S, row.K, h * row.S, 0.0, row.T, row.r,
                                                      row.b, row.sigma);
      ExpectWithin(0.0, out, vanilla, row);
    }
  });
}

}  // namespace
