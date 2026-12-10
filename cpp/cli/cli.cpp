#include "cli.h"

#include "analytic.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <string>
#include <system_error>

namespace deep_pricer::cli {
namespace {

struct ProductName {
  std::string_view name;
  Product product;
};

constexpr std::array<ProductName, 4> kProducts = {{
    {"call", Product::Call},
    {"put", Product::Put},
    {"up-and-out-call", Product::UpAndOutCall},
    {"up-and-in-call", Product::UpAndInCall},
}};

bool is_barrier(Product product) {
  return product == Product::UpAndOutCall || product == Product::UpAndInCall;
}

// Every option takes a number and fills one field of the request.
struct OptionSpec {
  std::string_view name;
  double PriceRequest::*field;
};

constexpr std::array<OptionSpec, 8> kOptions = {{
    {"spot", &PriceRequest::spot},
    {"strike", &PriceRequest::strike},
    {"barrier", &PriceRequest::barrier},
    {"rebate", &PriceRequest::rebate},
    {"expiry", &PriceRequest::expiry},
    {"rate", &PriceRequest::rate},
    {"carry", &PriceRequest::carry},
    {"vol", &PriceRequest::vol},
}};

std::size_t option_index(std::string_view name) {
  for (std::size_t i = 0; i < kOptions.size(); ++i) {
    if (kOptions[i].name == name) {
      return i;
    }
  }
  throw UsageError("unknown option '--" + std::string(name) + "'");
}

// The whole text must be a finite number: "100abc", "inf" and "nan" are refused
// rather than read as 100, infinity or NaN.
double parse_number(std::string_view option, std::string_view text) {
  double value = 0.0;
  const char* const first = text.data();
  const char* const last = first + text.size();
  const std::from_chars_result result = std::from_chars(first, last, value);
  if (text.empty() || result.ec != std::errc{} || result.ptr != last || !std::isfinite(value)) {
    throw UsageError("--" + std::string(option) + " needs a finite number, not '" +
                     std::string(text) + "'");
  }
  return value;
}

void require(bool condition, const std::string& message) {
  if (!condition) {
    throw UsageError(message);
  }
}

// The domain analytic.h documents: Black-Scholes takes sigma >= 0 and T >= 0, the
// barrier formulas need both strictly positive.
void check_domain(const PriceRequest& r) {
  require(r.spot > 0.0, "--spot must be > 0");
  require(r.strike > 0.0, "--strike must be > 0");
  if (is_barrier(r.product)) {
    require(r.barrier > 0.0, "--barrier must be > 0");
    require(r.rebate >= 0.0, "--rebate must be >= 0");
    require(r.expiry > 0.0, "--expiry must be > 0 for a barrier product");
    require(r.vol > 0.0, "--vol must be > 0 for a barrier product");
  } else {
    require(r.expiry >= 0.0, "--expiry must be >= 0");
    require(r.vol >= 0.0, "--vol must be >= 0");
  }
}

Command parse_price(std::span<const std::string_view> args) {
  if (args.empty()) {
    throw UsageError("price needs a product: call, put, up-and-out-call or up-and-in-call");
  }

  Command command;
  command.kind = Command::Kind::Price;
  PriceRequest& request = command.request;

  bool known_product = false;
  for (const ProductName& p : kProducts) {
    if (p.name == args[0]) {
      request.product = p.product;
      known_product = true;
    }
  }
  require(known_product, "unknown product '" + std::string(args[0]) +
                             "'; expected call, put, up-and-out-call or up-and-in-call");

  std::array<bool, kOptions.size()> seen{};
  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    require(arg.starts_with("--"), "unexpected argument '" + std::string(arg) + "'");

    // Both --name value and --name=value.
    std::string_view name = arg.substr(2);
    std::string_view value;
    if (const std::size_t equals = name.find('='); equals != std::string_view::npos) {
      value = name.substr(equals + 1);
      name = name.substr(0, equals);
    } else {
      require(i + 1 < args.size(), "--" + std::string(name) + " needs a value");
      value = args[++i];
    }

    const std::size_t index = option_index(name);
    require(!seen[index], "--" + std::string(name) + " given twice");
    seen[index] = true;
    request.*kOptions[index].field = parse_number(name, value);
  }

  const bool barrier = is_barrier(request.product);
  for (std::size_t i = 0; i < kOptions.size(); ++i) {
    const std::string_view name = kOptions[i].name;
    const bool barrier_only = name == "barrier" || name == "rebate";
    if (barrier_only && !barrier) {
      require(!seen[i], "--" + std::string(name) + " applies only to barrier products");
    } else if (name != "rebate") {  // the rebate defaults to 0
      require(seen[i], "missing --" + std::string(name));
    }
  }

  check_domain(request);
  return command;
}

}  // namespace

Command parse(std::span<const std::string_view> args) {
  for (const std::string_view arg : args) {
    if (arg == "--help" || arg == "-h") {
      return Command{};
    }
  }
  if (args.empty()) {
    throw UsageError("missing command");
  }
  if (args[0] != "price") {
    throw UsageError("unknown command '" + std::string(args[0]) + "'");
  }
  return parse_price(args.subspan(1));
}

double price(const PriceRequest& r) {
  switch (r.product) {
    case Product::Call:
      return black_scholes_call(r.spot, r.strike, r.expiry, r.rate, r.carry, r.vol);
    case Product::Put:
      return black_scholes_put(r.spot, r.strike, r.expiry, r.rate, r.carry, r.vol);
    case Product::UpAndOutCall:
      return up_and_out_call(r.spot, r.strike, r.barrier, r.rebate, r.expiry, r.rate, r.carry,
                             r.vol);
    case Product::UpAndInCall:
      return up_and_in_call(r.spot, r.strike, r.barrier, r.rebate, r.expiry, r.rate, r.carry,
                            r.vol);
  }
  throw std::logic_error("unhandled product");
}

std::string format_price(double value) {
  // 32 characters hold the shortest form of any double, sign and exponent included.
  std::array<char, 32> buffer{};
  const std::to_chars_result result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  if (result.ec != std::errc{}) {
    throw std::logic_error("to_chars: buffer too small");
  }
  return {buffer.data(), result.ptr};
}

std::string_view usage() {
  return R"(Usage: deep-pricer price <product> [options]
       deep-pricer --help

Prices one option by its closed form (cpp/analytic/analytic.h) and prints the
price alone, as the shortest decimal that reads back as the same double.

Products:
  call, put                        generalised Black-Scholes
  up-and-out-call, up-and-in-call  Reiner-Rubinstein, barrier above spot,
                                   monitored continuously

Options (each takes a number, as --name value or --name=value):
  --spot S       spot price, > 0
  --strike K     strike, > 0
  --expiry T     years to expiry, >= 0 (> 0 for barrier products)
  --rate r       continuously compounded rate, used only to discount
  --carry b      cost of carry: r for a stock, r - q with a dividend yield q,
                 0 for a future
  --vol sigma    volatility, >= 0 (> 0 for barrier products)
  --barrier H    barrier level, > 0; barrier products only
  --rebate R     rebate, >= 0, default 0; barrier products only. A knock-out
                 pays it at the hit, a knock-in at expiry if never knocked in.

Exit status: 0 the price was printed, 1 it could not be computed, 2 the command
line was not valid.
)";
}

int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err) {
  Command command;
  try {
    command = parse(args);
  } catch (const UsageError& e) {
    err << "deep-pricer: " << e.what() << "\nRun 'deep-pricer --help' for usage.\n";
    return kExitUsage;
  }

  if (command.kind == Command::Kind::Help) {
    out << usage();
    out.flush();
    return out ? kExitSuccess : kExitFailure;
  }

  const double value = price(command.request);
  if (!std::isfinite(value)) {
    // Not the value itself: MSVC writes NaN as "-nan(ind)", glibc as "-nan".
    err << "deep-pricer: the closed form has no finite value for these inputs; the domain"
           " note in analytic.h says where it stops working\n";
    return kExitFailure;
  }

  out << format_price(value) << '\n';
  out.flush();
  if (!out) {
    err << "deep-pricer: could not write the price\n";
    return kExitFailure;
  }
  return kExitSuccess;
}

}  // namespace deep_pricer::cli
