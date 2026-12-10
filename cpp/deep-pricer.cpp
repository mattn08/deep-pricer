// deep-pricer.cpp : the entry point. Everything else is in cli/, where it is tested.

#include "cli.h"

#include <cstdio>
#include <exception>
#include <iostream>
#include <string_view>
#include <vector>

int main(int argc, char* argv[]) {
  // run() handles a bad command line itself. Anything that still escapes is a bug
  // or a failed allocation; report it without the iostreams that may have failed,
  // and exit 1 rather than let the runtime abort.
  try {
    // argc can be 0 when a program is started with an empty argv; then there is
    // not even a program name to skip.
    const std::vector<std::string_view> args(argc > 0 ? argv + 1 : argv, argv + argc);
    return deep_pricer::cli::run(args, std::cout, std::cerr);
  } catch (const std::exception& e) {
    std::fputs("deep-pricer: ", stderr);
    std::fputs(e.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("deep-pricer: unknown error\n", stderr);
  }
  return deep_pricer::cli::kExitFailure;
}
