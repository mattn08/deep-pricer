#include <cmath>
#include "european.h"
#include "inverse_normal.h"
#include "philox.h"
#include "uniform.h"


namespace deep_pricer::mc {

	McResult price_european(OptionType type, double S, double K, double T, double r, double b,
		double sigma, std::size_t paths, std::uint64_t seed,
		std::uint32_t stream) {

		int count = 0;
		double mean = 0.0;
		double m2 = 0.0;    // running sum of squared deviations

		const PhiloxKey key = { static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32) };

		const double centre = (b - 0.5 * sigma * sigma) * T;
		const double scale = sigma * std::sqrt(T);

		for (std::size_t path = 0; path < paths; ++path) {
			const PhiloxCounter counter = { static_cast<std::uint32_t>(path), 0, stream, 0 };
			const auto words = philox4x32_10(counter, key);
			auto rand_uniform = uniform_open01(words[0]);
			auto draw = inverse_normal_cdf(rand_uniform);
			auto s_t = S * std::exp(centre + scale * draw);
			auto payoff = type == OptionType::Call ? std::max(s_t - K, 0.0) : std::max(K - s_t, 0.0);
			count++;
			const double delta = payoff - mean;
			mean += delta / count;
			m2 += delta * (payoff - mean);
		}

		const double discounting = std::exp(-r * T);
		const double variance = count > 1 ? m2 / (count - 1) : 0.0;
		const double price = discounting * mean;
		const double standard_error = discounting * std::sqrt(variance / count);

		return { price, standard_error };
	}

}  // namespace deep_pricer::mc
