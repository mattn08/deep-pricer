// philox.h : the Philox4x32-10 counter-based random number generator.
//
// Salmon, Moraes, Dror and Shaw, "Parallel random numbers: as easy as 1, 2, 3"
// (SC11). A pure function of (counter, key): the same pair always gives the same
// four words, so a path's draws can depend on nothing but the seed, the stream
// and the path index.
//
// Gate (docs/build-order.md, Step 3, item 1): reproduces Random123's
// known-answer vectors bit for bit (cpp/tests/data/philox4x32_10_kat.csv).

#pragma once

#include <array>
#include <cstdint>

namespace deep_pricer::mc {

// Counter words: 0 and 1 the path index (low, high), 2 the stream, 3 the time step.
// Never the thread: results must not depend on how paths are split across threads.
using PhiloxCounter = std::array<std::uint32_t, 4>;
using PhiloxKey = std::array<std::uint32_t, 2>;

// Ten rounds of Philox4x32 applied to `counter` under `key`.
PhiloxCounter philox4x32_10(PhiloxCounter counter, PhiloxKey key);

}  // namespace deep_pricer::mc
