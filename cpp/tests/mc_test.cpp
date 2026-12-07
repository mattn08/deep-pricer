// mc_test.cpp : the harness for Step 3's gate (docs/build-order.md).
//
// One test per gate item, in the gate's order:
//
//   1. Philox       Philox4x32-10 against Random123's known-answer vectors.
//   2. Uniforms     the word-to-uniform map at both extreme words.
//   3. Inverse      AS241 against a 50-digit table of Phi^{-1}(u).
//   4. Prices       120 estimates against the closed form: each within 4 standard
//                   errors, and all their z-scores together by chi-square.
//   5. Determinism  the same seed gives the same bits; a different seed or stream
//                   gives a different price.
//
// A test prefixed DISABLED_ is waiting for its piece of cpp/mc/ to replace the
// stub there. Enable each as its piece lands. GateCasesAreNotRareEvents needs no
// engine and runs now.
//
// A failure is diagnosed, never re-seeded away or passed by loosening a bound.

#include "../analytic/analytic.h"
#include "../mc/european.h"
#include "../mc/inverse_normal.h"
#include "../mc/philox.h"
#include "../mc/uniform.h"
#include "golden.h"
#include "mc_stats.h"
#include "tolerance.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using deep_pricer::mc::McResult;
using deep_pricer::mc::OptionType;
using deep_pricer::mc::PhiloxCounter;
using deep_pricer::mc::PhiloxKey;
using deep_pricer::testing::GoldenRow;
using deep_pricer::testing::IsClose;
using deep_pricer::testing::TableRow;

std::string data_path(const std::string& name) {
  return std::string(DEEP_PRICER_TEST_DATA_DIR) + "/" + name;
}

// Unlike Step 2's tables, these are committed before the code they check, so a
// missing or empty one is a broken checkout: fail, don't skip.
std::vector<TableRow> load_required(const std::string& file) {
  const std::string path = data_path(file);
  std::vector<TableRow> rows = deep_pricer::testing::load_table(path);
  if (rows.empty()) {
    throw std::runtime_error("no rows in " + path);
  }
  return rows;
}

// --- 1. Philox -------------------------------------------------------------

// A 32-bit word written as exactly eight hexadecimal digits, as the known-answer
// file gives them. Anything else throws, so a mistyped word cannot quietly parse
// as a different number.
std::uint32_t hex_word(const TableRow& row, const std::string& column) {
  const std::string& text = row.text(column);
  const bool well_formed =
      text.size() == 8 && std::all_of(text.begin(), text.end(), [](char c) {
        return std::isxdigit(static_cast<unsigned char>(c)) != 0;
      });
  if (!well_formed) {
    throw std::runtime_error("line " + std::to_string(row.line_number()) + ": column '" + column +
                             "' is not eight hexadecimal digits: '" + text + "'");
  }
  return static_cast<std::uint32_t>(std::stoull(text, nullptr, 16));
}

// Prints words the way the source file writes them, so a failure can be read
// against it directly.
std::string as_hex(const PhiloxCounter& words) {
  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (const std::uint32_t word : words) {
    out << ' ' << std::setw(8) << word;
  }
  return out.str();
}

TEST(Philox, DISABLED_KnownAnswerVectors) {
  const std::vector<TableRow> rows = load_required("philox4x32_10_kat.csv");
  EXPECT_EQ(rows.size(), 3U);
  for (const TableRow& row : rows) {
    SCOPED_TRACE(row.text("label") + " (" + row.text("source") + ")");
    const PhiloxCounter counter = {hex_word(row, "ctr0"), hex_word(row, "ctr1"),
                                   hex_word(row, "ctr2"), hex_word(row, "ctr3")};
    const PhiloxKey key = {hex_word(row, "key0"), hex_word(row, "key1")};
    const PhiloxCounter expected = {hex_word(row, "out0"), hex_word(row, "out1"),
                                    hex_word(row, "out2"), hex_word(row, "out3")};

    const PhiloxCounter actual = deep_pricer::mc::philox4x32_10(counter, key);
    EXPECT_EQ(actual, expected) << "\n  expected" << as_hex(expected) << "\n  actual  "
                                << as_hex(actual);
  }
}

// --- 2. Uniforms -----------------------------------------------------------

TEST(UniformMap, DISABLED_ExtremeWordsAreStrictlyInsideTheUnitInterval) {
  const double lowest = deep_pricer::mc::uniform_open01(0U);
  const double highest =
      deep_pricer::mc::uniform_open01(std::numeric_limits<std::uint32_t>::max());
  // Each comparison is false for NaN, so a NaN fails here too.
  EXPECT_GT(lowest, 0.0);
  EXPECT_LT(lowest, 1.0);
  EXPECT_GT(highest, 0.0);
  EXPECT_LT(highest, 1.0);
}

// --- 3. Inverse normal -----------------------------------------------------

TEST(InverseNormal, DISABLED_MatchesReferenceTable) {
  for (const TableRow& row : load_required("inverse_normal.csv")) {
    SCOPED_TRACE(row.text("label"));
    EXPECT_TRUE(IsClose(deep_pricer::mc::inverse_normal_cdf(row.number("u")),
                        row.number("expected"), row.number("rel_tolerance"),
                        row.number("abs_tolerance"), row.text("source")));
  }
}

// --- 4. Prices against the closed form ------------------------------------

// The rows of the Black-Scholes reference grid with these spots, maturities and
// volatilities: 60 rows, each priced as a call and as a put.
constexpr std::array<double, 3> kGateSpots = {90.0, 100.0, 110.0};
constexpr std::array<double, 2> kGateMaturities = {0.25, 1.0};
constexpr std::array<double, 2> kGateVolatilities = {0.2, 0.6};
constexpr std::size_t kGateRows = 60;

constexpr std::size_t kGatePaths = std::size_t{1} << 18;
constexpr double kMaxZ = 4.0;

// Any fixed seed would do; this one is the date the gate was decided. A correct
// engine fails the per-case bound for about 0.76% of seeds and the chi-square
// bounds for 0.2%, so a failure here is diagnosed, not answered with a new seed.
constexpr std::uint64_t kGateSeed = 20261205;

// The central limit theorem behind z needs enough paths to finish in the money.
constexpr double kMinExpectedInTheMoney = 1000.0;

bool contains(const auto& values, double x) {
  return std::find(values.begin(), values.end(), x) != values.end();
}

std::vector<GoldenRow> gate_cases() {
  std::vector<GoldenRow> cases;
  for (const GoldenRow& row : deep_pricer::testing::load_golden(data_path("black_scholes_call.csv"))) {
    if (contains(kGateSpots, row.S) && contains(kGateMaturities, row.T) &&
        contains(kGateVolatilities, row.sigma)) {
      cases.push_back(row);
    }
  }
  return cases;
}

// N(x), for the validity check only. It is not the engine's normal, which is
// under test.
double norm_cdf(double x) { return 0.5 * std::erfc(-x / std::sqrt(2.0)); }

// n N(d2) for a call, n N(-d2) for a put: the expected number of paths that
// finish in the money under the pricing measure.
double expected_in_the_money(const GoldenRow& row, OptionType type) {
  const double vol_sqrt_t = row.sigma * std::sqrt(row.T);
  const double d2 =
      (std::log(row.S / row.K) + (row.b - 0.5 * row.sigma * row.sigma) * row.T) / vol_sqrt_t;
  const double probability = norm_cdf(type == OptionType::Call ? d2 : -d2);
  return static_cast<double>(kGatePaths) * probability;
}

std::string case_name(const GoldenRow& row, OptionType type) {
  return (type == OptionType::Call ? "call " : "put ") + row.label;
}

// Needs no engine. Fails if a change to the grid, the filter or the path count
// adds a rare-event case, where z is not close to normal and the bounds mean
// nothing.
TEST(McEuropean, GateCasesAreNotRareEvents) {
  const std::vector<GoldenRow> cases = gate_cases();
  ASSERT_EQ(cases.size(), kGateRows);
  for (const GoldenRow& row : cases) {
    for (const OptionType type : {OptionType::Call, OptionType::Put}) {
      EXPECT_GE(expected_in_the_money(row, type), kMinExpectedInTheMoney)
          << case_name(row, type);
    }
  }
}

TEST(McEuropean, DISABLED_MatchesClosedFormWithinStandardErrors) {
  const std::vector<GoldenRow> cases = gate_cases();
  ASSERT_EQ(cases.size(), kGateRows);

  deep_pricer::testing::ZScoreLedger ledger;
  std::uint32_t stream = 0;  // one per estimate, so the z-scores are independent
  for (const GoldenRow& row : cases) {
    for (const OptionType type : {OptionType::Call, OptionType::Put}) {
      const double reference =
          type == OptionType::Call
              ? deep_pricer::black_scholes_call(row.S, row.K, row.T, row.r, row.b, row.sigma)
              : deep_pricer::black_scholes_put(row.S, row.K, row.T, row.r, row.b, row.sigma);
      const McResult result = deep_pricer::mc::price_european(
          type, row.S, row.K, row.T, row.r, row.b, row.sigma, kGatePaths, kGateSeed, stream);
      // Seed and stream reproduce the case on its own.
      const std::string name = case_name(row, type) + ", seed " + std::to_string(kGateSeed) +
                               ", stream " + std::to_string(stream);
      EXPECT_TRUE(ledger.Add({result.price, result.standard_error}, reference, kMaxZ, name));
      ++stream;
    }
  }

  ASSERT_EQ(ledger.size(), 2 * kGateRows);
  EXPECT_TRUE(ledger.SumOfSquaresWithin(deep_pricer::testing::kNormalUpper0p1Percent));
}

// --- 5. Determinism --------------------------------------------------------

// Few paths keep these quick; 4096 is still far too many for two different
// streams to agree by chance.
constexpr std::size_t kDeterminismPaths = 4096;

McResult price_at_the_money(std::uint64_t seed, std::uint32_t stream) {
  return deep_pricer::mc::price_european(OptionType::Call, 100.0, 100.0, 1.0, 0.05, 0.05, 0.2,
                                         kDeterminismPaths, seed, stream);
}

// Bit for bit, not merely equal: a reordered sum can change the last bit, and the
// gate claims more than agreement to rounding.
TEST(McDeterminism, DISABLED_SameSeedAndStreamAreBitIdentical) {
  const McResult first = price_at_the_money(kGateSeed, 0);
  const McResult second = price_at_the_money(kGateSeed, 0);
  // Two NaNs can share their bits, so finiteness is checked first.
  ASSERT_TRUE(std::isfinite(first.price) && std::isfinite(first.standard_error));
  EXPECT_EQ(std::bit_cast<std::uint64_t>(first.price), std::bit_cast<std::uint64_t>(second.price));
  EXPECT_EQ(std::bit_cast<std::uint64_t>(first.standard_error),
            std::bit_cast<std::uint64_t>(second.standard_error));
}

TEST(McDeterminism, DISABLED_DifferentSeedGivesDifferentPrice) {
  const McResult first = price_at_the_money(kGateSeed, 0);
  const McResult other = price_at_the_money(kGateSeed + 1, 0);
  // NaN differs from everything, itself included, so finiteness is checked first.
  ASSERT_TRUE(std::isfinite(first.price) && std::isfinite(other.price));
  EXPECT_NE(first.price, other.price);
}

// Not in the gate's text, but the chi-square test assumes it: if the stream were
// ignored, the 120 estimates would share their draws and their z-scores would
// not be independent.
TEST(McDeterminism, DISABLED_DifferentStreamGivesDifferentPrice) {
  const McResult first = price_at_the_money(kGateSeed, 0);
  const McResult other = price_at_the_money(kGateSeed, 1);
  ASSERT_TRUE(std::isfinite(first.price) && std::isfinite(other.price));
  EXPECT_NE(first.price, other.price);
}

}  // namespace
