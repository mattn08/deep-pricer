#include <cmath>
#include "barrier.h"
#include "philox.h"
#include <inverse_normal.h>
#include <uniform.h>
#include <limits>

namespace deep_pricer::mc {

	namespace {
		double crossing_probability(Monitoring monitoring, double x_prev, double x, double h, double c) {

			if (monitoring == Monitoring::Discrete) {
				return (x >= h) ? 1.0 : 0.0;
			}
			else { // BrownianBridge
				if (x_prev < h && x < h) {
					return std::exp(-c * (h - x_prev) * (h - x));
				}
				else {
					return 1.0; // If either x_prev or x is above the barrier, crossing has occurred
				}
			}
		}
	}


	McResult price_up_barrier_call(BarrierType type, Monitoring monitoring, double S, double K,
		double H, double rebate, double T, double r, double b,
		double sigma, std::size_t steps, std::size_t paths,
		std::uint64_t seed, std::uint32_t stream) {

		bool already_hit = false;

		if (S >= H) {
			if (type == BarrierType::UpAndOut) {
				return { rebate, 0.0 };
			}
			else { // UpAndIn
				already_hit = true;
			}
		}

		const PhiloxKey key = { static_cast<std::uint32_t>(seed), static_cast<std::uint32_t>(seed >> 32) };
		const double dt = T / static_cast<double>(steps);
		const double drift = (b - 0.5 * sigma * sigma) * dt;
		const double volatility = sigma * std::sqrt(dt);
		const double x0 = std::log(S);
		const double log_H = std::log(H);
		const double c = 2 / (volatility * volatility);

		// Welford algorithm for online mean and variance computation
		std::size_t count = 0;
		double mean = 0.0;
		double m2 = 0.0;    // running sum of squared deviations

		for (std::size_t path = 0; path < paths; ++path) {
			const std::uint64_t index = path;
			double x = x0;
			double survival = already_hit ? 0.0 : 1.0;
			double payoff = 0.0;
			double rebate_value = 0.0;

			for (std::size_t step = 0; step < steps; ++step) {
				const PhiloxCounter counter = { static_cast<std::uint32_t>(index), static_cast<std::uint32_t>(index >> 32),
					stream, static_cast<std::uint32_t>(step) };

				const double x_prev = x;
				auto z = inverse_normal_cdf(uniform_open01(philox4x32_10(counter, key)[0]));
				x += drift + volatility * z;
				auto p = crossing_probability(monitoring, x_prev, x, log_H, c);

				if (type == BarrierType::UpAndOut) {
					rebate_value += survival * p * rebate * std::exp(-r * dt * (static_cast<double>(step) + 1)); // placeholder time, piece 4
				}
				survival *= 1.0 - p;

				if (type == BarrierType::UpAndOut && survival == 0.0) {
					break;  // No need to continue the path, it's knocked out
				}
			}

			const double discounting = std::exp(-r * T);
			const double vanilla = discounting * std::max(std::exp(x) - K, 0.0);

			if (type == BarrierType::UpAndOut) {
				payoff = rebate_value + survival * vanilla;
			}
			else if (type == BarrierType::UpAndIn) {
				payoff = (1 - survival) * vanilla + survival * discounting * rebate; // If it never hit, it pays the rebate at expiry
			}

			count++;
			const double delta = payoff - mean;
			mean += delta / static_cast<double>(count);
			m2 += delta * (payoff - mean);
		}

		// The sample variance needs two paths. With fewer, NaN, not a zero that would
		// claim the price is exact.
		if (count < 2) {
			return { mean, std::numeric_limits<double>::quiet_NaN() };
		}

		const double standard_error = std::sqrt((m2 / static_cast<double>(count - 1)) / static_cast<double>(count));
		return { mean, standard_error };
	}

}  // namespace deep_pricer::mc
