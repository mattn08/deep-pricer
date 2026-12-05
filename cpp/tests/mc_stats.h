// mc_stats.h : checks for Monte Carlo estimates against a known value.
//
// A Monte Carlo price is a random variable, so it is judged in standard errors,
// never against a fixed tolerance. Step 3's gate (docs/build-order.md) uses both
// checks here:
//
//   WithinStandardErrors  one estimate: |z| <= max_z, z = (estimate - reference) / SE.
//   ZScoreLedger          many independent estimates: the sum of their z^2 inside
//                         two-sided chi-square bounds. The upper bound catches a small
//                         bias shared by many cases that none shows alone; the lower
//                         bound catches an overstated standard error, which no
//                         per-case bound can.
//
// The estimates fed to one ledger must be independent (separate streams), or the
// sum of squares is not chi-square distributed.

#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace deep_pricer::testing {

// A Monte Carlo estimate and its standard error.
struct McEstimate {
  double value = 0.0;
  double standard_error = 0.0;
};

// Phi^{-1}(0.999), the standard normal's upper 0.1% point (scipy.stats.norm.isf(1e-3)).
// A constant, so the harness needs no inverse normal of its own: the engine's is
// under test.
inline constexpr double kNormalUpper0p1Percent = 3.090232306167813;

// z = (estimate - reference) / SE, or NaN when the standard error is not positive
// and finite. A zero standard error means the estimator never varied, so z means
// nothing, and NaN fails every check below. Testing first also keeps the division
// away from zero.
inline double z_score(const McEstimate& estimate, double reference) {
  if (!(estimate.standard_error > 0.0) || !std::isfinite(estimate.standard_error)) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  return (estimate.value - reference) / estimate.standard_error;
}

inline ::testing::AssertionResult WithinStandardErrors(const McEstimate& estimate,
                                                       double reference, double max_z,
                                                       const std::string& source = {}) {
  const double z = z_score(estimate, reference);
  // Any comparison with NaN is false, so an invalid SE or estimate never passes.
  if (std::abs(z) <= max_z) {
    return ::testing::AssertionSuccess();
  }
  ::testing::AssertionResult failure = ::testing::AssertionFailure();
  failure << "\n  estimate  = " << estimate.value << "\n  reference = " << reference
          << "\n  std error = " << estimate.standard_error << "\n  z = " << z << " (bound "
          << max_z << ")";
  if (!source.empty()) {
    failure << "\n  case = " << source;
  }
  return failure;
}

// Two-sided bounds of the chi-square distribution with `dof` degrees of freedom,
// each tail of the size whose standard normal quantile is z_tail. Wilson-Hilferty:
// (X / dof)^(1/3) is close to normal, with mean 1 - 2/(9 dof) and variance 2/(9 dof).
// Within 0.1% of the exact quantiles for dof >= 30 at 0.1% tails, far inside the
// statistic's own spread; not meant for fewer degrees of freedom.
struct ChiSquareBounds {
  double lower = 0.0;
  double upper = 0.0;
};

inline ChiSquareBounds chi_square_bounds(std::size_t dof, double z_tail) {
  const double n = static_cast<double>(dof);
  const double v = 2.0 / (9.0 * n);
  const double lo = 1.0 - v - z_tail * std::sqrt(v);
  const double hi = 1.0 - v + z_tail * std::sqrt(v);
  return {n * lo * lo * lo, n * hi * hi * hi};
}

// Records the z-score of each estimate as it is checked, then tests their sum of
// squares. An invalid z (see z_score) is recorded too, so it fails the sum as well.
class ZScoreLedger {
 public:
  ::testing::AssertionResult Add(const McEstimate& estimate, double reference, double max_z,
                                 const std::string& source = {}) {
    z_.push_back(z_score(estimate, reference));
    return WithinStandardErrors(estimate, reference, max_z, source);
  }

  ::testing::AssertionResult SumOfSquaresWithin(double z_tail) const {
    if (z_.empty()) {
      return ::testing::AssertionFailure() << "\n  no estimates recorded";
    }
    double sum = 0.0;
    double largest = 0.0;
    std::size_t invalid = 0;
    for (const double z : z_) {
      if (std::isnan(z)) {
        ++invalid;
        continue;
      }
      sum += z * z;
      largest = std::max(largest, std::abs(z));
    }
    if (invalid > 0) {
      return ::testing::AssertionFailure()
             << "\n  " << invalid << " of " << z_.size()
             << " estimates have no valid z-score (NaN estimate, or a standard error"
                " that is not positive and finite)";
    }
    const ChiSquareBounds bounds = chi_square_bounds(z_.size(), z_tail);
    if (sum >= bounds.lower && sum <= bounds.upper) {
      return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
           << "\n  sum of z^2 = " << sum << " over " << z_.size() << " estimates"
           << "\n  chi-square bounds = [" << bounds.lower << ", " << bounds.upper << "]"
           << "\n  largest |z| = " << largest
           << (sum < bounds.lower ? "\n  too small: the standard errors look overstated"
                                  : "\n  too large: a bias shared across cases, or "
                                    "understated standard errors");
  }

  [[nodiscard]] std::size_t size() const { return z_.size(); }

 private:
  std::vector<double> z_;
};

}  // namespace deep_pricer::testing
