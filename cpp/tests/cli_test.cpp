// cli_test.cpp : tests for the command line in cpp/cli/.
//
// The prices themselves are tested in analytic_test.cpp. These check that the
// command line reaches the right formula with the right arguments, refuses what it
// cannot run, and returns the exit codes it documents.

#include "../analytic/analytic.h"
#include "../cli/cli.h"
#include "tolerance.h"

#include <gtest/gtest.h>

#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

namespace cli = deep_pricer::cli;
using Args = std::vector<std::string_view>;

// Haug (2007), Table 4-13, the first c_uo row: 2.6789 to the table's precision.
Args haug_row() {
  return {"price",   "up-and-out-call", "--spot",  "100",  "--strike", "90",
          "--barrier", "105",          "--rebate", "3",   "--expiry", "0.5",
          "--rate",  "0.08",           "--carry", "0.04", "--vol",    "0.25"};
}

Args vanilla_call() {
  return {"price",   "call", "--spot",  "100",  "--strike", "95",  "--expiry", "1",
          "--rate", "0.05", "--carry", "0.02", "--vol",    "0.3"};
}

// `args` with `option`'s value replaced, or the option appended if absent.
Args with(Args args, std::string_view option, std::string_view value) {
  for (std::size_t i = 0; i + 1 < args.size(); ++i) {
    if (args[i] == option) {
      args[i + 1] = value;
      return args;
    }
  }
  args.push_back(option);
  args.push_back(value);
  return args;
}

// `args` without `option` and its value.
Args without(Args args, std::string_view option) {
  for (std::size_t i = 0; i + 1 < args.size(); ++i) {
    if (args[i] == option) {
      args.erase(args.begin() + static_cast<std::ptrdiff_t>(i),
                 args.begin() + static_cast<std::ptrdiff_t>(i) + 2);
      break;
    }
  }
  return args;
}

struct RunResult {
  int exit_code = -1;
  std::string out;
  std::string err;
};

RunResult run(const Args& args) {
  std::ostringstream out;
  std::ostringstream err;
  const int exit_code = cli::run(args, out, err);
  return {exit_code, out.str(), err.str()};
}

double read_double(std::string_view text) {
  double value = 0.0;
  const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), value);
  EXPECT_EQ(result.ec, std::errc{}) << text;
  EXPECT_EQ(result.ptr, text.data() + text.size()) << text;
  return value;
}

bool contains(const std::string& text, std::string_view fragment) {
  return text.find(fragment) != std::string::npos;
}

// --- parsing ----------------------------------------------------------------

TEST(Cli, ParsesEveryOption) {
  const cli::Command command = cli::parse(haug_row());
  ASSERT_EQ(command.kind, cli::Command::Kind::Price);
  const cli::PriceRequest& r = command.request;
  EXPECT_EQ(r.product, cli::Product::UpAndOutCall);
  EXPECT_EQ(r.spot, 100.0);
  EXPECT_EQ(r.strike, 90.0);
  EXPECT_EQ(r.barrier, 105.0);
  EXPECT_EQ(r.rebate, 3.0);
  EXPECT_EQ(r.expiry, 0.5);
  EXPECT_EQ(r.rate, 0.08);
  EXPECT_EQ(r.carry, 0.04);
  EXPECT_EQ(r.vol, 0.25);
}

TEST(Cli, ProductNamesMapToProducts) {
  const auto product = [](std::string_view name) {
    Args args = with(haug_row(), "--rebate", "0");
    args[1] = name;
    if (name == "call" || name == "put") {
      args = without(without(args, "--barrier"), "--rebate");
    }
    return cli::parse(args).request.product;
  };
  EXPECT_EQ(product("call"), cli::Product::Call);
  EXPECT_EQ(product("put"), cli::Product::Put);
  EXPECT_EQ(product("up-and-out-call"), cli::Product::UpAndOutCall);
  EXPECT_EQ(product("up-and-in-call"), cli::Product::UpAndInCall);
}

TEST(Cli, AcceptsNameEqualsValue) {
  const cli::Command command = cli::parse(Args{"price", "put", "--spot=100", "--strike=95",
                                               "--expiry=1", "--rate=0.05", "--carry=0.02",
                                               "--vol=0.3"});
  EXPECT_EQ(command.request.product, cli::Product::Put);
  EXPECT_EQ(command.request.spot, 100.0);
  EXPECT_EQ(command.request.vol, 0.3);
}

// A value is whatever follows its option, so a negative rate is not mistaken for
// an option.
TEST(Cli, NegativeValueIsAValue) {
  EXPECT_EQ(cli::parse(with(vanilla_call(), "--rate", "-0.01")).request.rate, -0.01);
}

TEST(Cli, RebateDefaultsToZero) {
  EXPECT_EQ(cli::parse(without(haug_row(), "--rebate")).request.rebate, 0.0);
}

// Black-Scholes takes sigma = 0 and T = 0 (analytic.h), so the command line does too.
TEST(Cli, VanillaAcceptsZeroVolAndZeroExpiry) {
  EXPECT_EQ(run(with(vanilla_call(), "--vol", "0")).exit_code, cli::kExitSuccess);
  EXPECT_EQ(run(with(vanilla_call(), "--expiry", "0")).exit_code, cli::kExitSuccess);
}

TEST(Cli, HelpWinsWhereverItAppears) {
  EXPECT_EQ(cli::parse(Args{"--help"}).kind, cli::Command::Kind::Help);
  EXPECT_EQ(cli::parse(Args{"-h"}).kind, cli::Command::Kind::Help);
  EXPECT_EQ(cli::parse(Args{"price", "swaption", "--help"}).kind, cli::Command::Kind::Help);
}

// --- refusals ---------------------------------------------------------------

struct Refusal {
  std::string_view what;
  Args args;
  std::string_view message;  // a fragment of what the user is told
};

TEST(Cli, RefusesWhatItCannotRun) {
  const Args call = vanilla_call();
  const Args barrier = haug_row();
  const std::vector<Refusal> refusals = {
      {"no command", {}, "missing command"},
      {"unknown command", {"quote"}, "unknown command 'quote'"},
      {"no product", {"price"}, "needs a product"},
      {"unknown product", {"price", "swaption"}, "unknown product 'swaption'"},
      {"unknown option", with(call, "--volatility", "0.3"), "unknown option '--volatility'"},
      {"stray argument", Args{"price", "call", "100"}, "unexpected argument '100'"},
      {"value missing at the end", Args{"price", "call", "--spot"}, "--spot needs a value"},
      {"empty value", Args{"price", "call", "--spot="}, "not ''"},
      {"trailing junk", with(call, "--spot", "100abc"), "not '100abc'"},
      {"infinity", with(call, "--spot", "inf"), "needs a finite number"},
      {"NaN", with(call, "--vol", "nan"), "needs a finite number"},
      {"missing strike", without(call, "--strike"), "missing --strike"},
      {"missing vol", without(call, "--vol"), "missing --vol"},
      {"missing carry", without(call, "--carry"), "missing --carry"},
      {"barrier on a vanilla", with(call, "--barrier", "120"),
       "--barrier applies only to barrier products"},
      {"rebate on a vanilla", with(call, "--rebate", "1"),
       "--rebate applies only to barrier products"},
      {"barrier product without a barrier", without(barrier, "--barrier"), "missing --barrier"},
      {"zero spot", with(call, "--spot", "0"), "--spot must be > 0"},
      {"negative strike", with(call, "--strike", "-1"), "--strike must be > 0"},
      {"negative vol", with(call, "--vol", "-0.1"), "--vol must be >= 0"},
      {"negative expiry", with(call, "--expiry", "-1"), "--expiry must be >= 0"},
      {"barrier at zero vol", with(barrier, "--vol", "0"), "--vol must be > 0 for a barrier"},
      {"barrier at zero expiry", with(barrier, "--expiry", "0"),
       "--expiry must be > 0 for a barrier"},
      {"negative rebate", with(barrier, "--rebate", "-1"), "--rebate must be >= 0"},
      {"zero barrier", with(barrier, "--barrier", "0"), "--barrier must be > 0"},
  };

  for (const Refusal& refusal : refusals) {
    SCOPED_TRACE(refusal.what);
    EXPECT_THROW(static_cast<void>(cli::parse(refusal.args)), cli::UsageError);
    const RunResult result = run(refusal.args);
    EXPECT_EQ(result.exit_code, cli::kExitUsage);
    EXPECT_TRUE(result.out.empty()) << result.out;
    EXPECT_TRUE(contains(result.err, refusal.message)) << result.err;
    EXPECT_TRUE(contains(result.err, "deep-pricer --help")) << result.err;
  }
}

TEST(Cli, OptionGivenTwiceIsRefused) {
  const Args twice = [] {
    Args args = vanilla_call();
    args.push_back("--spot");
    args.push_back("101");
    return args;
  }();
  const RunResult result = run(twice);
  EXPECT_EQ(result.exit_code, cli::kExitUsage);
  EXPECT_TRUE(contains(result.err, "--spot given twice")) << result.err;
}

// --- pricing ----------------------------------------------------------------

// Each product must reach its own formula with the arguments in the right order.
// Compared bit for bit with a direct call; the formulas are validated elsewhere.
TEST(Cli, EachProductReachesItsFormula) {
  cli::PriceRequest r;
  r.spot = 100.0;
  r.strike = 95.0;
  r.barrier = 120.0;
  r.rebate = 2.0;
  r.expiry = 0.75;
  r.rate = 0.05;
  r.carry = 0.02;
  r.vol = 0.3;

  r.product = cli::Product::Call;
  EXPECT_EQ(cli::price(r), deep_pricer::black_scholes_call(100.0, 95.0, 0.75, 0.05, 0.02, 0.3));
  r.product = cli::Product::Put;
  EXPECT_EQ(cli::price(r), deep_pricer::black_scholes_put(100.0, 95.0, 0.75, 0.05, 0.02, 0.3));
  r.product = cli::Product::UpAndOutCall;
  EXPECT_EQ(cli::price(r),
            deep_pricer::up_and_out_call(100.0, 95.0, 120.0, 2.0, 0.75, 0.05, 0.02, 0.3));
  r.product = cli::Product::UpAndInCall;
  EXPECT_EQ(cli::price(r),
            deep_pricer::up_and_in_call(100.0, 95.0, 120.0, 2.0, 0.75, 0.05, 0.02, 0.3));
}

// End to end against a published value: the command line, the formula and the
// printed digits together.
TEST(Cli, PrintsHaugTable4_13ToItsPrecision) {
  const RunResult result = run(haug_row());
  ASSERT_EQ(result.exit_code, cli::kExitSuccess) << result.err;
  EXPECT_TRUE(result.err.empty()) << result.err;
  ASSERT_TRUE(result.out.ends_with('\n')) << result.out;
  const double printed = read_double(std::string_view(result.out).substr(0, result.out.size() - 1));
  EXPECT_TRUE(deep_pricer::testing::IsClose(printed, 2.6789, 0.0, 1e-4, "Haug, 2007, Table 4-13"));
}

// Below roughly sigma* (analytic.h's domain note) the barrier formula overflows to
// NaN. That is reported and exits 1; "nan" is never printed as a price.
TEST(Cli, UncomputablePriceExitsOneWithoutPrinting) {
  const Args args = {"price",  "up-and-out-call", "--spot",  "100", "--strike", "100",
                     "--barrier", "1000",         "--expiry", "1",  "--rate",   "0.1",
                     "--carry", "0.1",            "--vol",   "0.01"};
  const cli::Command command = cli::parse(args);
  ASSERT_TRUE(std::isnan(cli::price(command.request)))
      << "these inputs no longer overflow; pick ones below sigma* again";

  const RunResult result = run(args);
  EXPECT_EQ(result.exit_code, cli::kExitFailure);
  EXPECT_TRUE(result.out.empty()) << result.out;
  EXPECT_TRUE(contains(result.err, "domain note")) << result.err;
}

TEST(Cli, HelpGoesToStdoutAndExitsZero) {
  const RunResult result = run(Args{"--help"});
  EXPECT_EQ(result.exit_code, cli::kExitSuccess);
  EXPECT_TRUE(result.out.starts_with("Usage: deep-pricer")) << result.out;
  EXPECT_TRUE(result.err.empty()) << result.err;
}

// --- output -----------------------------------------------------------------

TEST(Cli, PrintedPriceReadsBackAsTheSameDouble) {
  for (const double value : {0.0, 0.1, 2.678912345678901, 1e-300, 123456.789,
                             std::nextafter(1.0, 2.0)}) {
    const std::string text = cli::format_price(value);
    SCOPED_TRACE(text);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(read_double(text)), std::bit_cast<std::uint64_t>(value));
  }
}

}  // namespace
