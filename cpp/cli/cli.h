// cli.h : the deep-pricer command line.
//
//   deep-pricer price <product> --spot S --strike K --expiry T --rate r --carry b
//                     --vol sigma [--barrier H] [--rebate R]
//   deep-pricer --help
//
// Prices one option by its closed form (analytic.h) and prints the price alone,
// as the shortest decimal that reads back as the same double.
//
// Kept apart from main so the parsing and the exit codes have unit tests of their
// own; main only hands over argv and the standard streams.

#pragma once

#include <cstdint>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

namespace deep_pricer::cli {

inline constexpr int kExitSuccess = 0;
inline constexpr int kExitFailure = 1;  // the command was valid; the price could not be produced
inline constexpr int kExitUsage = 2;    // the command line could not be run

enum class Product : std::uint8_t { Call, Put, UpAndOutCall, UpAndInCall };

// Inputs in analytic.h's conventions: carry is the cost of carry b, rate only
// discounts. barrier and rebate are read for barrier products only.
struct PriceRequest {
  Product product = Product::Call;
  double spot = 0.0;
  double strike = 0.0;
  double barrier = 0.0;
  double rebate = 0.0;
  double expiry = 0.0;
  double rate = 0.0;
  double carry = 0.0;
  double vol = 0.0;
};

struct Command {
  enum class Kind : std::uint8_t { Help, Price };
  Kind kind = Kind::Help;
  PriceRequest request;
};

// A command line that cannot be run: an unknown command, product or option, a
// missing or malformed value, or an input outside the closed form's domain.
class UsageError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// args excludes the program name. Throws UsageError.
Command parse(std::span<const std::string_view> args);

// The closed-form price. May be NaN where analytic.h's domain note says the
// formulas stop working; run() reports that rather than printing it.
double price(const PriceRequest& request);

// The shortest decimal that reads back as exactly `value`.
std::string format_price(double value);

std::string_view usage();

// Parses, prices and writes the result to `out`, or a message to `err`. Returns
// the process exit code.
int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err);

}  // namespace deep_pricer::cli
