// golden.h : loads reference-value tables for the tests.
//
// A golden file is CSV with a header row. Blank lines and lines beginning with
// '#' are ignored, so a file can carry provenance notes at the top. Every row
// must name its source, because a value nobody can trace is not ground truth.
//
// Two readers share those rules. load_table returns rows whose columns the caller
// names, for any table. load_golden reads the option-price tables into GoldenRow.

#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace deep_pricer::testing {

// One row of a table, read by column name. Errors name the file's line number,
// so a bad cell can be found without counting rows.
class TableRow {
 public:
  // (column, cell) pairs in the file's column order.
  TableRow(std::vector<std::pair<std::string, std::string>> cells, std::size_t line_number);

  [[nodiscard]] bool has(const std::string& column) const;

  // The cell as written, quotes removed. Throws std::runtime_error if the table
  // has no such column.
  [[nodiscard]] const std::string& text(const std::string& column) const;

  // The cell as a double. Throws std::runtime_error if the column is missing or
  // the cell is not a number.
  [[nodiscard]] double number(const std::string& column) const;

  [[nodiscard]] std::size_t line_number() const { return line_number_; }

 private:
  // The cell, or nullptr if there is no such column.
  [[nodiscard]] const std::string* find(const std::string& column) const;

  // A vector rather than a map: a table has a dozen columns, so a linear search
  // costs nothing, and a vector's move cannot throw (MSVC's std::map move
  // allocates), which keeps TableRow's own move noexcept.
  std::vector<std::pair<std::string, std::string>> cells_;
  std::size_t line_number_;
};

// Returns an empty vector if the file does not exist. Throws std::runtime_error
// on a malformed file: a row with the wrong number of fields, an unterminated
// quote, or a row with no source.
std::vector<TableRow> load_table(const std::string& path);

struct GoldenRow {
  // Where this number came from: book, edition, table and row, or the script and
  // revision that generated it. Printed on failure.
  std::string source;
  // Short human-readable case name, used to name the test.
  std::string label;

  double S = 0.0;
  double K = 0.0;
  double H = 0.0;
  double rebate = 0.0;
  double T = 0.0;
  double r = 0.0;
  double b = 0.0;
  double sigma = 0.0;

  // The reference price, and the tolerance appropriate to *this source*. A value
  // transcribed from a table printed to 4 decimals does not deserve the same
  // tolerance as one generated at 50 digits, and the file should say so per row
  // rather than the test assuming one global epsilon.
  double expected = 0.0;
  double rel_tolerance = 0.0;
  double abs_tolerance = 0.0;
};

// Returns an empty vector if the file does not exist, so a fixture can skip
// loudly rather than fail while the table is still to be generated.
// Throws std::runtime_error on a malformed file — a silently half-read table of
// reference values would be worse than no table.
std::vector<GoldenRow> load_golden(const std::string& path);

}  // namespace deep_pricer::testing
