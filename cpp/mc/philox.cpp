#include "philox.h"

namespace deep_pricer::mc {

	constexpr std::uint32_t kMul0 = 0xD2511F53u;   // multiplies word 0
	constexpr std::uint32_t kMul1 = 0xCD9E8D57u;   // multiplies word 2
	constexpr std::uint32_t kWeyl0 = 0x9E3779B9u;  // golden ratio
	constexpr std::uint32_t kWeyl1 = 0xBB67AE85u;  // sqrt(3) - 1
	constexpr int kRounds = 10;

PhiloxCounter philox4x32_10(PhiloxCounter counter, PhiloxKey key) {
	for (int round = 0; round < kRounds; ++round) {
		if (round > 0) {
			key[0] += kWeyl0;
			key[1] += kWeyl1;
		}
		const std::uint64_t p0 = kMul0 * static_cast<std::uint64_t>(counter[0]);
		const std::uint64_t p1 = kMul1 * static_cast<std::uint64_t>(counter[2]);

		const std::uint32_t hi0 = p0 >> 32;
		const std::uint32_t lo0 = static_cast<std::uint32_t>(p0);
		const std::uint32_t hi1 = p1 >> 32;
		const std::uint32_t lo1 = static_cast<std::uint32_t>(p1);

		counter[0] = hi1 xor counter[1] xor key[0];
		counter[1] = lo1;
		counter[2] = hi0 xor counter[3] xor key[1];
		counter[3] = lo0;
	}
	return counter;
}

}  // namespace deep_pricer::mc
