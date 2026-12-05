// mc_stats_test.cpp : tests for the Monte Carlo checks in mc_stats.h.
//
// The checks are what Step 3's gate stands on, so they are tested before any
// engine exists: a check that cannot fail proves nothing about the engine.

#include "mc_stats.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>

namespace {

using deep_pricer::testing::chi_square_bounds;
using deep_pricer::testing::ChiSquareBounds;
using deep_pricer::testing::kNormalUpper0p1Percent;
using deep_pricer::testing::McEstimate;
using deep_pricer::testing::WithinStandardErrors;
using deep_pricer::testing::z_score;
using deep_pricer::testing::ZScoreLedger;

constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

// An estimate exactly z standard errors from a reference of zero, with a standard
// error of one, so the z-score is exactly z.
McEstimate at_z(double z) { return {z, 1.0}; }

TEST(McStats, ZScoreIsDistanceInStandardErrors) {
  // Binary-exact values, so z is exactly 4 and the bound can be tested at the edge.
  EXPECT_EQ(z_score({10.5, 0.125}, 10.0), 4.0);
  EXPECT_EQ(z_score({9.5, 0.125}, 10.0), -4.0);
}

TEST(McStats, BoundIsInclusive) {
  EXPECT_TRUE(WithinStandardErrors({10.5, 0.125}, 10.0, 4.0));
  EXPECT_TRUE(WithinStandardErrors({9.5, 0.125}, 10.0, 4.0));
  EXPECT_FALSE(WithinStandardErrors({10.5, 0.12}, 10.0, 4.0));
  EXPECT_FALSE(WithinStandardErrors({9.5, 0.12}, 10.0, 4.0));
}

TEST(McStats, InvalidStandardErrorNeverPasses) {
  // A zero standard error means the estimator never varied. It must fail even when
  // the estimate equals the reference, which is where a naive 0/0 would hide.
  EXPECT_FALSE(WithinStandardErrors({10.0, 0.0}, 10.0, 4.0));
  EXPECT_FALSE(WithinStandardErrors({10.0, -0.1}, 10.0, 4.0));
  EXPECT_FALSE(WithinStandardErrors({10.0, kNaN}, 10.0, 4.0));
  EXPECT_FALSE(WithinStandardErrors({10.0, kInf}, 10.0, 4.0));
  EXPECT_TRUE(std::isnan(z_score({10.0, 0.0}, 10.0)));
}

TEST(McStats, NaNEstimateNeverPasses) {
  EXPECT_FALSE(WithinStandardErrors({kNaN, 0.1}, 10.0, 4.0));
}

TEST(McStats, FailureMessageNamesTheCase) {
  const ::testing::AssertionResult result =
      WithinStandardErrors({11.0, 0.1}, 10.0, 4.0, "call S=90 T=1 sigma=0.2");
  EXPECT_FALSE(static_cast<bool>(result));
  EXPECT_NE(std::string(result.message()).find("call S=90 T=1 sigma=0.2"), std::string::npos);
}

// Wilson-Hilferty against the exact quantiles, from scipy.stats.chi2.ppf(1e-3, dof)
// and chi2.isf(1e-3, dof). 0.1% relative is the accuracy the header claims for
// dof >= 30; the actual error at these points is about 0.05%.
TEST(McStats, ChiSquareBoundsMatchExactQuantiles) {
  struct Row {
    std::size_t dof;
    double lower;
    double upper;
  };
  for (const Row row : {Row{100, 61.9179, 149.4493}, Row{120, 77.7551, 173.6174}}) {
    SCOPED_TRACE("dof = " + std::to_string(row.dof));
    const ChiSquareBounds b = chi_square_bounds(row.dof, kNormalUpper0p1Percent);
    EXPECT_NEAR(b.lower, row.lower, 1e-3 * row.lower);
    EXPECT_NEAR(b.upper, row.upper, 1e-3 * row.upper);
  }
}

TEST(McStats, LedgerAcceptsUnitZScores) {
  // Sum of z^2 equal to the degrees of freedom, the chi-square mean.
  ZScoreLedger ledger;
  for (int i = 0; i < 120; ++i) {
    EXPECT_TRUE(ledger.Add(at_z(i % 2 == 0 ? 1.0 : -1.0), 0.0, 4.0));
  }
  EXPECT_EQ(ledger.size(), 120U);
  EXPECT_TRUE(ledger.SumOfSquaresWithin(kNormalUpper0p1Percent));
}

TEST(McStats, LedgerCatchesOverstatedStandardErrors) {
  // Every estimate well inside its bound, because every standard error is ten times
  // too large: each per-case check passes and only the lower chi-square bound fails.
  ZScoreLedger ledger;
  for (int i = 0; i < 120; ++i) {
    EXPECT_TRUE(ledger.Add(at_z(i % 2 == 0 ? 0.1 : -0.1), 0.0, 4.0));
  }
  const ::testing::AssertionResult result = ledger.SumOfSquaresWithin(kNormalUpper0p1Percent);
  EXPECT_FALSE(static_cast<bool>(result));
  EXPECT_NE(std::string(result.message()).find("overstated"), std::string::npos);
}

TEST(McStats, LedgerCatchesASharedBias) {
  // Every estimate 2 standard errors high: no single case breaks |z| <= 4, but
  // 120 of them together are far outside chance (sum 480 against an upper bound
  // near 174).
  ZScoreLedger ledger;
  for (int i = 0; i < 120; ++i) {
    EXPECT_TRUE(ledger.Add(at_z(2.0), 0.0, 4.0));
  }
  const ::testing::AssertionResult result = ledger.SumOfSquaresWithin(kNormalUpper0p1Percent);
  EXPECT_FALSE(static_cast<bool>(result));
  EXPECT_NE(std::string(result.message()).find("too large"), std::string::npos);
}

TEST(McStats, LedgerFailsOnAnInvalidEstimate) {
  ZScoreLedger ledger;
  for (int i = 0; i < 119; ++i) {
    EXPECT_TRUE(ledger.Add(at_z(i % 2 == 0 ? 1.0 : -1.0), 0.0, 4.0));
  }
  EXPECT_FALSE(ledger.Add({0.0, 0.0}, 0.0, 4.0));
  EXPECT_FALSE(ledger.SumOfSquaresWithin(kNormalUpper0p1Percent));
}

TEST(McStats, EmptyLedgerFails) {
  // Passing with nothing recorded would be indistinguishable from a test whose
  // loop never ran.
  EXPECT_FALSE(ZScoreLedger{}.SumOfSquaresWithin(kNormalUpper0p1Percent));
}

}  // namespace
