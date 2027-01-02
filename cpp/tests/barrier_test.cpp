// barrier_test.cpp : the harness for Step 4's gate (docs/build-order.md).
//
// One group per gate item, in the gate's order:
//
//   1. Paths        with the barrier at +infinity, the up-and-out call on Step 3's 60
//                   call cases against black_scholes_call: each within 4 standard
//                   errors, and all their z-scores together by chi-square. Beside
//                   it, two checks outside the gate's text that price the same
//                   draws two ways: one step against price_european, and the two
//                   monitorings against each other.
//   2. Bridge       the bridge-corrected up-and-out and up-and-in calls on Haug's
//                   Table 4-13 rows at 1, 4, 16 and 64 steps against the continuous
//                   closed forms, the same way: 48 estimates.
//   3. Bias         discrete monitoring, rebate 0, prices above the closed form, by
//                   less as the steps grow. The full table is a report, not a test:
//                   cpp/reports/monitoring_bias.cpp.
//   4. Degenerate   spot at or past the barrier; in-out parity path by path. Beside
//                   them, one check outside the gate's text: a knock-in that can
//                   never knock in is its rebate, discounted from expiry.
//   5. Determinism  the same seed and stream give the same bits at every step count;
//                   a different seed or stream gives a different price.
//
// The engine is a stub (cpp/mc/barrier.cpp), so every test that calls it is
// DISABLED_, to be enabled as the engine arrives. The tests that need no engine run
// now.
//
// A failure is diagnosed, never re-seeded away or passed by loosening a bound.

#include "../analytic/analytic.h"
#include "../mc/barrier.h"
#include "../mc/european.h"
#include "gate_grid.h"
#include "golden.h"
#include "mc_stats.h"
#include "tolerance.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using deep_pricer::mc::BarrierType;
using deep_pricer::mc::McResult;
using deep_pricer::mc::Monitoring;
using deep_pricer::mc::OptionType;
using deep_pricer::mc::price_up_barrier_call;
using deep_pricer::testing::GoldenRow;
using deep_pricer::testing::IsClose;
using deep_pricer::testing::kNormalUpper0p1Percent;
using deep_pricer::testing::McEstimate;
using deep_pricer::testing::WithinStandardErrors;
using deep_pricer::testing::ZScoreLedger;

std::string data_path(const std::string& name) {
  return std::string(DEEP_PRICER_TEST_DATA_DIR) + "/" + name;
}

// Haug's tables are committed, so a missing or empty one is a broken checkout: fail,
// don't skip.
std::vector<GoldenRow> load_required(const std::string& file) {
  const std::string path = data_path(file);
  std::vector<GoldenRow> rows = deep_pricer::testing::load_golden(path);
  if (rows.empty()) {
    throw std::runtime_error("no rows in " + path);
  }
  return rows;
}

constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr double kMaxZ = 4.0;

// Any fixed seed would do; this one is the date Step 4's gate was decided. A correct
// engine fails item 1's per-case bound for about 0.38% of seeds, item 2's for about
// 0.30%, and each chi-square test for 0.2%, so a failure here is diagnosed, not
// answered with a new seed.
constexpr std::uint64_t kGateSeed = 20270101;

constexpr std::array<Monitoring, 2> kMonitorings = {Monitoring::Discrete,
                                                    Monitoring::BrownianBridge};
constexpr std::array<BarrierType, 2> kBarrierTypes = {BarrierType::UpAndOut,
                                                      BarrierType::UpAndIn};

std::string name_of(BarrierType type) {
  return type == BarrierType::UpAndOut ? "up-and-out" : "up-and-in";
}

std::string name_of(Monitoring monitoring) {
  return monitoring == Monitoring::Discrete ? "discrete" : "bridge";
}

McEstimate estimate(const McResult& result) { return {result.price, result.standard_error}; }

bool is_finite(const McResult& result) {
  return std::isfinite(result.price) && std::isfinite(result.standard_error);
}

// Haug (2007), Table 4-13: the parameters every row shares, and the K = 100,
// sigma = 0.25 row, for the tests that need one case rather than the table.
constexpr double kHaugS = 100.0;
constexpr double kHaugK = 100.0;
constexpr double kHaugH = 105.0;
constexpr double kHaugRebate = 3.0;
constexpr double kHaugT = 0.5;
constexpr double kHaugR = 0.08;
constexpr double kHaugB = 0.04;
constexpr double kHaugSigma = 0.25;

// --- 1. Paths, with the barrier out of reach -------------------------------

// Step 3's grid at Step 3's path count, so its GateCasesAreNotRareEvents covers these
// calls too. Four steps, so the path is built from more than one draw.
constexpr std::size_t kPathsGatePaths = std::size_t{1} << 18;
constexpr std::size_t kPathsGateSteps = 4;

// A rebate the barrier can never pay: if any of it reached the price, the gate would
// see it.
constexpr double kUnpayableRebate = 3.0;

TEST(BarrierPaths, UnreachableBarrierMatchesBlackScholesWithinStandardErrors) {
  const std::vector<GoldenRow> cases =
      deep_pricer::testing::gate_cases(data_path("black_scholes_call.csv"));
  ASSERT_EQ(cases.size(), deep_pricer::testing::kGateRows);

  ZScoreLedger ledger;
  std::uint32_t stream = 0;  // one per estimate, so the z-scores are independent
  for (const GoldenRow& row : cases) {
    const double reference =
        deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma);
    const McResult result = price_up_barrier_call(
        BarrierType::UpAndOut, Monitoring::Discrete, row.S, row.K, kInfinity, kUnpayableRebate,
        row.T, row.r, row.b, row.sigma, kPathsGateSteps, kPathsGatePaths, kGateSeed, stream);
    // Seed and stream reproduce the case on its own.
    const std::string name = "call " + row.label + ", H = +inf, " +
                             std::to_string(kPathsGateSteps) + " steps, seed " +
                             std::to_string(kGateSeed) + ", stream " + std::to_string(stream);
    EXPECT_TRUE(ledger.Add(estimate(result), reference, kMaxZ, name));
    ++stream;
  }

  ASSERT_EQ(ledger.size(), deep_pricer::testing::kGateRows);
  EXPECT_TRUE(ledger.SumOfSquaresWithin(kNormalUpper0p1Percent));
}

// The two checks below are not in the gate's text. Each compares two prices of the
// same draws, so they must agree to rounding, not merely within standard errors.
constexpr double kSameDrawsRelTolerance = 1e-12;
constexpr std::size_t kSameDrawsPaths = 4096;

// With the step index counted from 0, one step uses exactly the key and counter that
// price_european does, {path low, path high, stream, 0}, and the same exact draw of
// S_T. So with the barrier out of reach the two engines price the same draws, and
// differ only in rounding: e^(ln S + a) against S e^a, and discounting each path
// rather than the mean. A disagreement points at the key, the counter or the log step
// before any statistics are involved. The second seed has bits above 32, so the key's
// high word is compared too.
TEST(BarrierPaths, OneStepPricesTheSameDrawsAsTheEuropeanEngine) {
  const std::vector<GoldenRow> cases =
      deep_pricer::testing::gate_cases(data_path("black_scholes_call.csv"));
  ASSERT_EQ(cases.size(), deep_pricer::testing::kGateRows);

  for (const std::uint64_t seed : {kGateSeed, kGateSeed | (std::uint64_t{1} << 40)}) {
    std::uint32_t stream = 0;
    for (const GoldenRow& row : cases) {
      const McResult barrier = price_up_barrier_call(
          BarrierType::UpAndOut, Monitoring::Discrete, row.S, row.K, kInfinity,
          kUnpayableRebate, row.T, row.r, row.b, row.sigma, 1, kSameDrawsPaths, seed, stream);
      const McResult european =
          deep_pricer::mc::price_european(OptionType::Call, row.S, row.K, row.T, row.r, row.b,
                                          row.sigma, kSameDrawsPaths, seed, stream);
      const std::string name = "call " + row.label + ", seed " + std::to_string(seed) +
                               ", stream " + std::to_string(stream);
      ASSERT_TRUE(is_finite(barrier) && is_finite(european)) << name;
      EXPECT_TRUE(IsClose(barrier.price, european.price, kSameDrawsRelTolerance, 0.0, name));
      EXPECT_TRUE(IsClose(barrier.standard_error, european.standard_error,
                          kSameDrawsRelTolerance, 0.0, name + ", standard error"));
      ++stream;
    }
  }
}

// At H = +infinity the bridge weights every path by one and pays no rebate, so on the
// same draws it must give the discrete price. With this, item 1's check of the
// discrete prices covers the bridge's paths too.
TEST(BarrierPaths, UnreachableBarrierGivesTheSamePriceUnderEitherMonitoring) {
  for (const std::size_t steps : {std::size_t{1}, std::size_t{4}, std::size_t{16}}) {
    const McResult discrete = price_up_barrier_call(
        BarrierType::UpAndOut, Monitoring::Discrete, kHaugS, kHaugK, kInfinity, kHaugRebate,
        kHaugT, kHaugR, kHaugB, kHaugSigma, steps, kSameDrawsPaths, kGateSeed, 0);
    const McResult bridge = price_up_barrier_call(
        BarrierType::UpAndOut, Monitoring::BrownianBridge, kHaugS, kHaugK, kInfinity,
        kHaugRebate, kHaugT, kHaugR, kHaugB, kHaugSigma, steps, kSameDrawsPaths, kGateSeed, 0);
    const std::string name = std::to_string(steps) + " steps";
    ASSERT_TRUE(is_finite(discrete) && is_finite(bridge)) << name;
    EXPECT_TRUE(IsClose(bridge.price, discrete.price, kSameDrawsRelTolerance, 0.0, name));
    EXPECT_TRUE(IsClose(bridge.standard_error, discrete.standard_error, kSameDrawsRelTolerance,
                        0.0, name + ", standard error"));
  }
}

// --- 2. Bridge-corrected prices against the continuous closed form ---------

constexpr std::array<std::size_t, 4> kBridgeGateSteps = {1, 4, 16, 64};
constexpr std::size_t kBridgeGatePaths = std::size_t{1} << 18;
constexpr std::size_t kHaugRowsPerTable = 6;
constexpr std::size_t kBridgeGateEstimates =
    kBarrierTypes.size() * kHaugRowsPerTable * kBridgeGateSteps.size();

std::string table_for(BarrierType type) {
  return type == BarrierType::UpAndOut ? "up_and_out_call.csv" : "up_and_in_call.csv";
}

// The continuous contract's price at the row's own parameters.
double closed_form(BarrierType type, const GoldenRow& row) {
  return type == BarrierType::UpAndOut
             ? deep_pricer::up_and_out_call(row.S, row.K, row.H, row.rebate, row.T, row.r, row.b,
                                            row.sigma)
             : deep_pricer::up_and_in_call(row.S, row.K, row.H, row.rebate, row.T, row.r, row.b,
                                           row.sigma);
}

// The bridge is exact under Black-Scholes, so the bounds are the same at every step
// count, one step included: a failure at few steps is a bug, not discretisation.
TEST(BarrierBridge, DISABLED_MatchesContinuousClosedFormWithinStandardErrors) {
  ZScoreLedger ledger;
  std::uint32_t stream = 0;  // one per estimate, so the z-scores are independent
  for (const BarrierType type : kBarrierTypes) {
    const std::vector<GoldenRow> rows = load_required(table_for(type));
    ASSERT_EQ(rows.size(), kHaugRowsPerTable) << table_for(type);
    for (const GoldenRow& row : rows) {
      const double reference = closed_form(type, row);
      for (const std::size_t steps : kBridgeGateSteps) {
        const McResult result = price_up_barrier_call(
            type, Monitoring::BrownianBridge, row.S, row.K, row.H, row.rebate, row.T, row.r,
            row.b, row.sigma, steps, kBridgeGatePaths, kGateSeed, stream);
        const std::string name = name_of(type) + " " + row.label + ", " +
                                 std::to_string(steps) + " steps, seed " +
                                 std::to_string(kGateSeed) + ", stream " + std::to_string(stream);
        EXPECT_TRUE(ledger.Add(estimate(result), reference, kMaxZ, name));
        ++stream;
      }
    }
  }

  ASSERT_EQ(ledger.size(), kBridgeGateEstimates);
  EXPECT_TRUE(ledger.SumOfSquaresWithin(kNormalUpper0p1Percent));
}

// --- 3. Monitoring bias, measured ------------------------------------------

constexpr std::array<std::size_t, 3> kBiasGateSteps = {4, 16, 64};
constexpr std::size_t kBiasGatePaths = std::size_t{1} << 16;
constexpr double kBiasMinZ = 4.0;
constexpr std::size_t kBiasGateRows = 4;

// Haug's up-and-out rows with the strike below the barrier, rebate set to 0. With no
// rebate a crossing missed between dates can only add value, so the sign is certain.
std::vector<GoldenRow> bias_gate_rows() {
  std::vector<GoldenRow> rows;
  for (GoldenRow row : load_required("up_and_out_call.csv")) {
    if (row.K < row.H) {
      row.rebate = 0.0;
      rows.push_back(row);
    }
  }
  return rows;
}

// `difference` exceeds min_z standard errors. Fails on a standard error that is not
// positive and finite, which would make any difference look significant.
::testing::AssertionResult ExceedsStandardErrors(double difference, double standard_error,
                                                 double min_z, const std::string& what) {
  if (!(standard_error > 0.0) || !std::isfinite(standard_error)) {
    return ::testing::AssertionFailure() << "\n  " << what << ": standard error "
                                         << standard_error << " is not positive and finite";
  }
  if (difference > min_z * standard_error) {
    return ::testing::AssertionSuccess();
  }
  return ::testing::AssertionFailure()
         << "\n  " << what << " = " << difference << "\n  std error = " << standard_error
         << "\n  z = " << difference / standard_error << " (needs more than " << min_z << ")";
}

// Needs no engine. The gate leaves out the strikes at or above the barrier because a
// path that survives ends below H <= K and pays nothing: with no rebate the row is
// worth exactly 0 under either monitoring, so there is no bias to see. This checks
// that claim against the closed form, and that the filter keeps the other four.
TEST(BarrierBias, GateLeavesOutOnlyRowsWorthNothingWithoutRebate) {
  EXPECT_EQ(bias_gate_rows().size(), kBiasGateRows);
  for (const GoldenRow& row : load_required("up_and_out_call.csv")) {
    if (row.K >= row.H) {
      EXPECT_EQ(deep_pricer::up_and_out_call(row.S, row.K, row.H, 0.0, row.T, row.r, row.b,
                                             row.sigma),
                0.0)
          << row.label;
    }
  }
}

TEST(BarrierBias, DiscreteMonitoringOverpricesByLessAsStepsGrow) {
  const std::vector<GoldenRow> rows = bias_gate_rows();
  ASSERT_EQ(rows.size(), kBiasGateRows);

  std::uint32_t stream = 0;  // one per estimate, so the differences' errors add
  for (const GoldenRow& row : rows) {
    const double reference = closed_form(BarrierType::UpAndOut, row);
    std::array<McResult, kBiasGateSteps.size()> results{};
    std::array<std::string, kBiasGateSteps.size()> names{};
    for (std::size_t i = 0; i < kBiasGateSteps.size(); ++i) {
      names[i] = "up-and-out " + row.label + " rebate 0, " + std::to_string(kBiasGateSteps[i]) +
                 " steps, seed " + std::to_string(kGateSeed) + ", stream " +
                 std::to_string(stream);
      results[i] = price_up_barrier_call(BarrierType::UpAndOut, Monitoring::Discrete, row.S,
                                         row.K, row.H, row.rebate, row.T, row.r, row.b,
                                         row.sigma, kBiasGateSteps[i], kBiasGatePaths,
                                         kGateSeed, stream);
      ++stream;
    }

    for (std::size_t i = 0; i < results.size(); ++i) {
      EXPECT_TRUE(ExceedsStandardErrors(results[i].price - reference,
                                        results[i].standard_error, kBiasMinZ,
                                        names[i] + ": price above the closed form"));
    }
    for (std::size_t i = 1; i < results.size(); ++i) {
      // Independent streams, so the difference's variance is the sum of the two.
      EXPECT_TRUE(ExceedsStandardErrors(
          results[i - 1].price - results[i].price,
          std::hypot(results[i - 1].standard_error, results[i].standard_error), kBiasMinZ,
          names[i] + ": fall in price from " + std::to_string(kBiasGateSteps[i - 1]) +
              " steps"));
    }
  }
}

// --- 4. Degenerate cases ---------------------------------------------------

constexpr std::array<double, 2> kSpotsAtOrPastBarrier = {kHaugH, kHaugH + 5.0};
constexpr std::size_t kDegeneratePaths = std::size_t{1} << 16;
constexpr std::size_t kDegenerateSteps = 4;

// The event has happened before the first step, as analytic.h states for the closed
// form: the rebate, undiscounted, and no randomness left.
TEST(BarrierDegenerate, KnockOutAtOrPastTheBarrierIsExactlyTheRebate) {
  for (const Monitoring monitoring : kMonitorings) {
    for (const double spot : kSpotsAtOrPastBarrier) {
      for (const std::size_t steps : {std::size_t{1}, kDegenerateSteps}) {
        const McResult result = price_up_barrier_call(
            BarrierType::UpAndOut, monitoring, spot, kHaugK, kHaugH, kHaugRebate, kHaugT, kHaugR,
            kHaugB, kHaugSigma, steps, kDegeneratePaths, kGateSeed, 0);
        const std::string name = name_of(monitoring) + ", spot " + std::to_string(spot) + ", " +
                                 std::to_string(steps) + " steps";
        EXPECT_EQ(result.price, kHaugRebate) << name;
        EXPECT_EQ(result.standard_error, 0.0) << name;
      }
    }
  }
}

TEST(BarrierDegenerate, KnockInAtOrPastTheBarrierIsTheVanilla) {
  std::uint32_t stream = 0;
  for (const Monitoring monitoring : kMonitorings) {
    for (const double spot : kSpotsAtOrPastBarrier) {
      const double reference =
          deep_pricer::black_scholes_call(spot, kHaugK, kHaugT, kHaugR, kHaugB, kHaugSigma);
      const McResult result = price_up_barrier_call(
          BarrierType::UpAndIn, monitoring, spot, kHaugK, kHaugH, kHaugRebate, kHaugT, kHaugR,
          kHaugB, kHaugSigma, kDegenerateSteps, kDegeneratePaths, kGateSeed, stream);
      const std::string name = name_of(monitoring) + ", spot " + std::to_string(spot) +
                               ", seed " + std::to_string(kGateSeed) + ", stream " +
                               std::to_string(stream);
      EXPECT_TRUE(WithinStandardErrors(estimate(result), reference, kMaxZ, name));
      ++stream;
    }
  }
}

// The other end of the knock-in: at H = +infinity nothing knocks in, so every path
// pays the rebate at expiry, the same amount whatever its draws. No randomness
// reaches the price, so the standard error is exactly 0. The price is checked to
// rounding, not bit for bit, because the engine may form e^{-rT} in another order.
// The bridge gate cannot stand in for this: at 2^18 paths it passes an undiscounted
// rebate (about 0.9 standard errors on each up-and-in estimate).
constexpr double kDiscountedRebateRelTolerance = 1e-12;

TEST(BarrierDegenerate, KnockInThatCannotKnockInIsTheRebateDiscountedFromExpiry) {
  const double reference = kHaugRebate * std::exp(-kHaugR * kHaugT);
  for (const Monitoring monitoring : kMonitorings) {
    for (const std::size_t steps : {std::size_t{1}, kDegenerateSteps}) {
      const McResult result = price_up_barrier_call(
          BarrierType::UpAndIn, monitoring, kHaugS, kHaugK, kInfinity, kHaugRebate, kHaugT,
          kHaugR, kHaugB, kHaugSigma, steps, kDegeneratePaths, kGateSeed, 0);
      const std::string name = name_of(monitoring) + ", " + std::to_string(steps) + " steps";
      EXPECT_TRUE(IsClose(result.price, reference, kDiscountedRebateRelTolerance, 0.0, name));
      EXPECT_EQ(result.standard_error, 0.0) << name;
    }
  }
}

// Rebate 0, so each path's payoff goes to exactly one of the pair, or is split between
// them by the bridge's weight: on the same draws, out + in is the price with no
// barrier, to rounding.
constexpr double kParityRelTolerance = 1e-12;
constexpr std::size_t kParityPaths = 4096;

TEST(BarrierDegenerate, InOutParityHoldsPathByPath) {
  for (const GoldenRow& row : load_required("up_and_out_call.csv")) {
    for (const Monitoring monitoring : kMonitorings) {
      for (const std::size_t steps : {std::size_t{1}, std::size_t{4}, std::size_t{16}}) {
        const auto price = [&](BarrierType type, double barrier) {
          return price_up_barrier_call(type, monitoring, row.S, row.K, barrier, 0.0, row.T,
                                       row.r, row.b, row.sigma, steps, kParityPaths, kGateSeed,
                                       0);
        };
        const McResult out = price(BarrierType::UpAndOut, row.H);
        const McResult in = price(BarrierType::UpAndIn, row.H);
        const McResult none = price(BarrierType::UpAndOut, kInfinity);
        const std::string name =
            row.label + ", " + name_of(monitoring) + ", " + std::to_string(steps) + " steps";
        ASSERT_TRUE(is_finite(out) && is_finite(in) && is_finite(none)) << name;
        EXPECT_TRUE(IsClose(out.price + in.price, none.price, kParityRelTolerance, 0.0, name));
      }
    }
  }
}

// --- 5. Determinism --------------------------------------------------------

// Few paths keep these quick; 4096 is still far too many for two different streams
// to agree by chance. Steps as in item 2.
constexpr std::size_t kDeterminismPaths = 4096;

McResult price_haug_row(BarrierType type, Monitoring monitoring, std::size_t steps,
                        std::uint64_t seed, std::uint32_t stream) {
  return price_up_barrier_call(type, monitoring, kHaugS, kHaugK, kHaugH, kHaugRebate, kHaugT,
                               kHaugR, kHaugB, kHaugSigma, steps, kDeterminismPaths, seed,
                               stream);
}

std::string case_name(BarrierType type, Monitoring monitoring, std::size_t steps) {
  return name_of(type) + ", " + name_of(monitoring) + ", " + std::to_string(steps) + " steps";
}

// Bit for bit, not merely equal: a reordered sum can change the last bit, and the gate
// claims more than agreement to rounding.
TEST(BarrierDeterminism, SameSeedAndStreamAreBitIdenticalAtEveryStepCount) {
  for (const BarrierType type : kBarrierTypes) {
    for (const Monitoring monitoring : kMonitorings) {
      for (const std::size_t steps : kBridgeGateSteps) {
        const McResult first = price_haug_row(type, monitoring, steps, kGateSeed, 0);
        const McResult second = price_haug_row(type, monitoring, steps, kGateSeed, 0);
        const std::string name = case_name(type, monitoring, steps);
        // Two NaNs can share their bits, so finiteness is checked first.
        ASSERT_TRUE(is_finite(first)) << name;
        EXPECT_EQ(std::bit_cast<std::uint64_t>(first.price),
                  std::bit_cast<std::uint64_t>(second.price))
            << name;
        EXPECT_EQ(std::bit_cast<std::uint64_t>(first.standard_error),
                  std::bit_cast<std::uint64_t>(second.standard_error))
            << name;
      }
    }
  }
}

TEST(BarrierDeterminism, DifferentSeedGivesDifferentPrice) {
  for (const BarrierType type : kBarrierTypes) {
    for (const Monitoring monitoring : kMonitorings) {
      for (const std::size_t steps : kBridgeGateSteps) {
        const McResult first = price_haug_row(type, monitoring, steps, kGateSeed, 0);
        const McResult other = price_haug_row(type, monitoring, steps, kGateSeed + 1, 0);
        const std::string name = case_name(type, monitoring, steps);
        // NaN differs from everything, itself included, so finiteness is checked first.
        ASSERT_TRUE(std::isfinite(first.price) && std::isfinite(other.price)) << name;
        EXPECT_NE(first.price, other.price) << name;
      }
    }
  }
}

// As in Step 3: the chi-square tests assume it, since estimates sharing their draws
// would not have independent z-scores.
TEST(BarrierDeterminism, DifferentStreamGivesDifferentPrice) {
  for (const BarrierType type : kBarrierTypes) {
    for (const Monitoring monitoring : kMonitorings) {
      for (const std::size_t steps : kBridgeGateSteps) {
        const McResult first = price_haug_row(type, monitoring, steps, kGateSeed, 0);
        const McResult other = price_haug_row(type, monitoring, steps, kGateSeed, 1);
        const std::string name = case_name(type, monitoring, steps);
        ASSERT_TRUE(std::isfinite(first.price) && std::isfinite(other.price)) << name;
        EXPECT_NE(first.price, other.price) << name;
      }
    }
  }
}

}  // namespace
