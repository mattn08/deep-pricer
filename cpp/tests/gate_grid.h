// gate_grid.h : the Black-Scholes cases Step 3's gate prices, which Step 4's gate
// prices again with the barrier out of reach (docs/build-order.md, Step 4, item 1).
// One definition, so the two gates cannot drift apart.

#pragma once

#include "golden.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace deep_pricer::testing {

// The rows of the Black-Scholes reference grid with these spots, maturities and
// volatilities: 60 rows.
inline constexpr std::array<double, 3> kGateSpots = {90.0, 100.0, 110.0};
inline constexpr std::array<double, 2> kGateMaturities = {0.25, 1.0};
inline constexpr std::array<double, 2> kGateVolatilities = {0.2, 0.6};
inline constexpr std::size_t kGateRows = 60;

// The gate's rows of the table at `path` (black_scholes_call.csv). The caller checks
// the count against kGateRows, so a changed table fails rather than shrinking the gate.
inline std::vector<GoldenRow> gate_cases(const std::string& path) {
  const auto contains = [](const auto& values, double x) {
    return std::find(values.begin(), values.end(), x) != values.end();
  };
  std::vector<GoldenRow> cases;
  for (const GoldenRow& row : load_golden(path)) {
    if (contains(kGateSpots, row.S) && contains(kGateMaturities, row.T) &&
        contains(kGateVolatilities, row.sigma)) {
      cases.push_back(row);
    }
  }
  return cases;
}

}  // namespace deep_pricer::testing
