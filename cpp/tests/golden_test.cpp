// golden_test.cpp : tests for the loader itself.
//
// The loader stands between a reference table and every numerical assertion made
// against it. A parser that silently mis-reads a row would turn ground truth into
// a plausible-looking lie, so it gets tested like anything else.

#include "golden.h"
#include "tolerance.h"

#include <gtest/gtest.h>

#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using deep_pricer::testing::GoldenRow;
using deep_pricer::testing::IsClose;
using deep_pricer::testing::load_golden;
using deep_pricer::testing::load_table;
using deep_pricer::testing::TableRow;

std::string data_path(const std::string& name) {
  return std::string(DEEP_PRICER_TEST_DATA_DIR) + "/" + name;
}

TEST(GoldenLoader, ReadsRowsSkippingCommentsAndBlanks) {
  const std::vector<GoldenRow> rows = load_golden(data_path("loader_fixture.csv"));
  ASSERT_EQ(rows.size(), 2U);

  EXPECT_EQ(rows[0].label, "plain");
  EXPECT_DOUBLE_EQ(rows[0].S, 1.0);
  EXPECT_DOUBLE_EQ(rows[0].K, 2.0);
  EXPECT_DOUBLE_EQ(rows[0].H, 3.0);
  EXPECT_DOUBLE_EQ(rows[0].rebate, 4.0);
  EXPECT_DOUBLE_EQ(rows[0].T, 5.0);
  EXPECT_DOUBLE_EQ(rows[0].r, 6.0);
  EXPECT_DOUBLE_EQ(rows[0].b, 7.0);
  EXPECT_DOUBLE_EQ(rows[0].sigma, 8.0);
  EXPECT_DOUBLE_EQ(rows[0].expected, 9.0);
  EXPECT_DOUBLE_EQ(rows[0].rel_tolerance, 1e-12);
  EXPECT_DOUBLE_EQ(rows[0].abs_tolerance, 1e-14);
}

// The case that motivated quoted-field support: a citation contains commas, and
// naive splitting would shift every subsequent column by three places.
TEST(GoldenLoader, QuotedFieldKeepsItsCommas) {
  const std::vector<GoldenRow> rows = load_golden(data_path("loader_fixture.csv"));
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[0].source, "Haug, 2007, Table 4-13");
}

TEST(GoldenLoader, EscapedQuoteBecomesLiteralQuote) {
  const std::vector<GoldenRow> rows = load_golden(data_path("loader_fixture.csv"));
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[1].source, "a \"quoted\" source");
  EXPECT_DOUBLE_EQ(rows[1].S, 10.0);
}

// A missing table is not an error: the fixture skips, so the harness can be
// merged before any reference values exist.
TEST(GoldenLoader, MissingFileYieldsNoRows) {
  EXPECT_TRUE(load_golden(data_path("no_such_table.csv")).empty());
}

TEST(GoldenLoader, MalformedFileThrows) {
  EXPECT_THROW(static_cast<void>(load_golden(data_path("loader_malformed.csv"))),
               std::runtime_error);
}

TEST(GoldenLoader, RowWithoutSourceThrows) {
  EXPECT_THROW(static_cast<void>(load_golden(data_path("loader_no_source.csv"))),
               std::runtime_error);
}

// --- the table reader ------------------------------------------------------

TEST(TableLoader, ReadsColumnsByName) {
  const std::vector<TableRow> rows = load_table(data_path("loader_fixture.csv"));
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[0].text("source"), "Haug, 2007, Table 4-13");
  EXPECT_EQ(rows[0].text("label"), "plain");
  EXPECT_EQ(rows[1].text("source"), "a \"quoted\" source");
  EXPECT_DOUBLE_EQ(rows[1].number("K"), 20.0);
  EXPECT_TRUE(rows[0].has("rebate"));
  EXPECT_FALSE(rows[0].has("no_such_column"));
}

// Error messages cite line numbers, so they must be the file's own, comments and
// blank lines included, not the row's index.
TEST(TableLoader, LineNumbersAreTheFiles) {
  const std::vector<TableRow> rows = load_table(data_path("loader_fixture.csv"));
  ASSERT_EQ(rows.size(), 2U);
  EXPECT_EQ(rows[0].line_number(), 8U);
  EXPECT_EQ(rows[1].line_number(), 10U);
}

TEST(TableLoader, MissingColumnThrows) {
  const std::vector<TableRow> rows = load_table(data_path("loader_fixture.csv"));
  ASSERT_FALSE(rows.empty());
  EXPECT_THROW(static_cast<void>(rows[0].text("no_such_column")), std::runtime_error);
  EXPECT_THROW(static_cast<void>(rows[0].number("no_such_column")), std::runtime_error);
}

TEST(TableLoader, NonNumericCellThrows) {
  const std::vector<TableRow> rows = load_table(data_path("loader_fixture.csv"));
  ASSERT_FALSE(rows.empty());
  EXPECT_THROW(static_cast<void>(rows[0].number("label")), std::runtime_error);
}

TEST(TableLoader, MissingFileYieldsNoRows) {
  EXPECT_TRUE(load_table(data_path("no_such_table.csv")).empty());
}

TEST(TableLoader, MalformedFileThrows) {
  EXPECT_THROW(static_cast<void>(load_table(data_path("loader_malformed.csv"))),
               std::runtime_error);
}

TEST(TableLoader, RowWithoutSourceThrows) {
  EXPECT_THROW(static_cast<void>(load_table(data_path("loader_no_source.csv"))),
               std::runtime_error);
}

// --- the tolerance helper --------------------------------------------------

TEST(Tolerance, RelativeToleranceScalesWithMagnitude) {
  // 1e-9 relative error: passes at 1e-8 relative, fails at 1e-10, on a large value
  // where a fixed absolute tolerance would be the wrong instrument.
  EXPECT_TRUE(IsClose(1.000000001e6, 1.0e6, 1e-8, 0.0));
  EXPECT_FALSE(IsClose(1.000000001e6, 1.0e6, 1e-10, 0.0));
}

TEST(Tolerance, AbsoluteFloorCarriesNearZero) {
  // Relative error is 100% here, but both numbers are inside the floor, which is
  // the deep out-of-the-money case.
  EXPECT_TRUE(IsClose(2e-16, 1e-16, 1e-12, 1e-14));
  EXPECT_FALSE(IsClose(2e-16, 1e-16, 1e-12, 1e-17));
}

TEST(Tolerance, ZeroExpectedIsJudgedOnTheFloorAlone) {
  // A zero reference has no magnitude for a relative tolerance to scale with, so
  // only the absolute floor, or an exact match, can pass it. Zero references are
  // real: deep out-of-the-money golden rows, and parity rows where the forward
  // equals the strike exactly.
  EXPECT_TRUE(IsClose(0.0, 0.0, 1e-12, 0.0));
  EXPECT_TRUE(IsClose(1e-15, 0.0, 1e-12, 1e-14));
  EXPECT_FALSE(IsClose(1e-13, 0.0, 1e-12, 1e-14));
  EXPECT_FALSE(IsClose(5.0, 0.0, 1e-12, 1e-14));
}

TEST(Tolerance, NaNNeverPasses) {
  // A degenerate input (T = 0 at the money, say) can make a closed form return
  // NaN. That must fail whatever the reference, zero included.
  const double nan = std::numeric_limits<double>::quiet_NaN();
  EXPECT_FALSE(IsClose(nan, 0.0, 1e-12, 1e-14));
  EXPECT_FALSE(IsClose(nan, 1.0, 1e-12, 1e-14));
}

TEST(Tolerance, FailureMessageNamesTheSource) {
  const ::testing::AssertionResult result = IsClose(1.0, 2.0, 1e-12, 1e-14, "Haug Table 4-13");
  EXPECT_FALSE(static_cast<bool>(result));
  EXPECT_NE(std::string(result.message()).find("Haug Table 4-13"), std::string::npos);
}

}  // namespace
