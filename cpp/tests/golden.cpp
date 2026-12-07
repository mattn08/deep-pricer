#include "golden.h"

#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace deep_pricer::testing {
namespace {

// Minimal RFC 4180 field splitting: fields may be double-quoted, a quoted field
// may contain the delimiter, and "" inside a quoted field is a literal quote.
// Needed because a citation is naturally comma-rich ("Haug, 2007, Table 4-13")
// and so are generated labels.
std::vector<std::string> split(const std::string& line, char delimiter) {
  std::vector<std::string> fields;
  std::string field;
  bool quoted = false;

  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (quoted) {
      if (c == '"') {
        if (i + 1 < line.size() && line[i + 1] == '"') {
          field.push_back('"');
          ++i;
        } else {
          quoted = false;
        }
      } else {
        field.push_back(c);
      }
    } else if (c == '"') {
      quoted = true;
    } else if (c == delimiter) {
      fields.push_back(field);
      field.clear();
    } else {
      field.push_back(c);
    }
  }
  fields.push_back(field);

  if (quoted) {
    throw std::runtime_error("golden file: unterminated quoted field");
  }
  return fields;
}

bool is_skippable(const std::string& line) {
  for (const char c : line) {
    if (std::isspace(static_cast<unsigned char>(c)) != 0) {
      continue;
    }
    return c == '#';
  }
  return true;  // blank
}

double to_double(const std::string& text, const std::string& column, std::size_t line_number) {
  try {
    return std::stod(text);
  } catch (const std::exception&) {
    throw std::runtime_error("golden file line " + std::to_string(line_number) + ": column '" +
                             column + "' is not a number: '" + text + "'");
  }
}

}  // namespace

TableRow::TableRow(std::vector<std::pair<std::string, std::string>> cells,
                   std::size_t line_number)
    : cells_(std::move(cells)), line_number_(line_number) {}

const std::string* TableRow::find(const std::string& column) const {
  for (const auto& [name, cell] : cells_) {
    if (name == column) {
      return &cell;
    }
  }
  return nullptr;
}

bool TableRow::has(const std::string& column) const { return find(column) != nullptr; }

const std::string& TableRow::text(const std::string& column) const {
  const std::string* cell = find(column);
  if (cell == nullptr) {
    throw std::runtime_error("golden file line " + std::to_string(line_number_) +
                             ": missing required column '" + column + "'");
  }
  return *cell;
}

double TableRow::number(const std::string& column) const {
  return to_double(text(column), column, line_number_);
}

std::vector<TableRow> load_table(const std::string& path) {
  if (!std::filesystem::exists(path)) {
    return {};
  }

  std::ifstream file(path);
  if (!file) {
    throw std::runtime_error("cannot open golden file: " + path);
  }

  std::vector<std::string> header;
  std::vector<TableRow> rows;
  std::string line;
  std::size_t line_number = 0;

  while (std::getline(file, line)) {
    ++line_number;
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (is_skippable(line)) {
      continue;
    }

    std::vector<std::string> fields = split(line, ',');
    if (header.empty()) {
      header = std::move(fields);
      continue;
    }

    if (fields.size() != header.size()) {
      throw std::runtime_error("golden file line " + std::to_string(line_number) + ": expected " +
                               std::to_string(header.size()) + " fields, found " +
                               std::to_string(fields.size()));
    }

    std::vector<std::pair<std::string, std::string>> cells;
    cells.reserve(header.size());
    for (std::size_t i = 0; i < header.size(); ++i) {
      cells.emplace_back(header[i], std::move(fields[i]));
    }

    TableRow row(std::move(cells), line_number);
    if (!row.has("source") || row.text("source").empty()) {
      throw std::runtime_error("golden file line " + std::to_string(line_number) +
                               ": every row must name its source");
    }
    rows.push_back(std::move(row));
  }

  return rows;
}

std::vector<GoldenRow> load_golden(const std::string& path) {
  std::vector<GoldenRow> rows;
  for (const TableRow& cells : load_table(path)) {
    GoldenRow row;
    row.source = cells.text("source");
    row.label = cells.has("label") ? cells.text("label") : std::string{};
    row.S = cells.number("S");
    row.K = cells.number("K");
    row.T = cells.number("T");
    row.r = cells.number("r");
    row.b = cells.number("b");
    row.sigma = cells.number("sigma");
    row.expected = cells.number("expected");
    row.rel_tolerance = cells.number("rel_tolerance");
    row.abs_tolerance = cells.number("abs_tolerance");
    // Barrier columns are optional so one loader serves vanilla and barrier tables.
    row.H = cells.has("H") ? cells.number("H") : 0.0;
    row.rebate = cells.has("rebate") ? cells.number("rebate") : 0.0;
    rows.push_back(std::move(row));
  }
  return rows;
}

}  // namespace deep_pricer::testing
