// analytic.cpp : deliberately unimplemented.
//
// Every definition here throws. The mathematics is yours to write; this file
// exists only so the library links and the harness around it can be proven to
// work. Parameter names are omitted so the unused-parameter warning does not
// fire while the bodies are stubs — restore them as you implement each one.

#include "analytic.h"

#include <cmath>
#include <stdexcept>
#include <string>

namespace deep_pricer {
namespace {

[[noreturn]] void not_implemented(const char* what) {
  throw std::logic_error(std::string("not implemented: ") + what);
}

inline constexpr double kInvSqrt2 = 0.707106781186547524400844362104849039;

}  // namespace


// Standard normal cumulative distribution function (CDF)
double norm_cdf(const double& x) {
	return 0.5 * std::erfc(-x * kInvSqrt2);
}

// This calculates d_j, for j in {1 ,2}. This term appears in the closed
// form solution for the European call or put price. The drift is the cost of
// carry b, not the rate r: the forward is S*e^{bT}, and r only discounts.
double d_j(const int& j, const double& S, const double& K, const double& b,
	const double& v, const double& T) {
	return (log(S / K) + (b + (pow(-1.0, j - 1)) * 0.5 * v * v) * T) / (v * (pow(T, 0.5)));

}


// Generalised Black-Scholes. e^{(b-r)T} is 1 when b = r (no dividends), so this
// reduces to the textbook formula; b = r - q gives Merton, b = 0 gives Black-76.
double black_scholes_call(double S, double K, double T, double r, double b, double sigma) {
	return S * exp((b - r) * T) * norm_cdf(d_j(1, S, K, b, sigma, T)) - K * exp(-r * T) *
		norm_cdf(d_j(2, S, K, b, sigma, T));
}

double black_scholes_put(double S, double K, double T, double r, double b, double sigma) {
	return -S * exp((b - r) * T) * norm_cdf(-d_j(1, S, K, b, sigma, T)) + K * exp(-r * T) *
		norm_cdf(-d_j(2, S, K, b, sigma, T));
}

double up_and_out_call(double S, double K, double H, double rebate, double T, double r,
	double b, double sigma) { 

	// Up-and-out call, S < H (Haug, standard barrier options).
	//   Payoff: max(S - K, 0) if S stays below H until T, else the rebate, paid at the hit.
	//   K > H:  c_uo = F                    eta = -1, phi = 1
	//   K < H:  c_uo = A - B + C - D + F    eta = -1, phi = 1
	// Haug writes X for the strike and K for the rebate; here K is the strike.

	if (S >= H) {
		return rebate;
	}

	const auto eta = -1;
	const auto phi = 1;
	const auto sigma2 = sigma * sigma;
	const auto mu = (b - sigma2 / 2) / sigma2;
	const auto lambda = std::sqrt(mu * mu + 2 * r / sigma2);
	
	const auto x1 = std::log(S / K) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto x2 = std::log(S / H) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto y1 = std::log(H * H / (S * K)) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto y2 = std::log(H / S) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto z = std::log(H / S) / (sigma * std::sqrt(T)) + lambda * sigma * std::sqrt(T);

	
	auto A = phi * S * std::exp((b - r) * T) * norm_cdf(phi * x1) - phi * K  * std::exp(-r * T) * norm_cdf(phi * x1 - phi * sigma * std::sqrt(T));
	auto B = phi * S * std::exp((b - r) * T) * norm_cdf(phi * x2) - phi * K * std::exp(-r * T) * norm_cdf(phi * x2 - phi * sigma * std::sqrt(T));
	auto C = phi * S * std::exp((b - r) * T) * std::pow(H / S, 2 * (mu + 1)) * norm_cdf(eta * y1) - phi * K * std::exp(-r * T) * std::pow(H / S, 2 * mu) * norm_cdf(eta * y1 - eta * sigma * std::sqrt(T));
	auto D = phi * S * std::exp((b - r) * T) * std::pow(H / S, 2 * (mu + 1)) * norm_cdf(eta * y2) - phi * K * std::exp(-r * T) * std::pow(H / S, 2 * mu) * norm_cdf(eta * y2 - eta * sigma * std::sqrt(T));

	auto F = rebate * (std::pow(H / S, mu + lambda) * norm_cdf(eta * z) + std::pow(H / S, mu - lambda) * norm_cdf(eta * z - 2 * eta * lambda * sigma * std::sqrt(T)));

	if (K > H) {
		return F;
	}
	else {
		return A - B + C - D + F;
	}
}

double up_and_in_call(double S, double K, double H, double rebate, double T, double r,
	double b, double sigma) {

	// Up-and-in call, S < H (Haug, standard barrier options).
	//   Payoff: max(S - K, 0) if S reaches H before T, else the rebate, paid at T.
	//   K > H:  c_ui = A + E                eta = -1, phi = 1
	//   K < H:  c_ui = B - C + D + E        eta = -1, phi = 1
	// Haug writes X for the strike and K for the rebate; here K is the strike.

	if (S >= H) {
		return black_scholes_call(S, K, T, r, b, sigma);
	}

	const auto eta = -1;
	const auto phi = 1;
	const auto sigma2 = sigma * sigma;
	const auto mu = (b - sigma2 / 2) / sigma2;
	const auto lambda = std::sqrt(mu * mu + 2 * r / sigma2);

	const auto x1 = std::log(S / K) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto x2 = std::log(S / H) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto y1 = std::log(H * H / (S * K)) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto y2 = std::log(H / S) / (sigma * std::sqrt(T)) + (1 + mu) * sigma * std::sqrt(T);
	const auto z = std::log(H / S) / (sigma * std::sqrt(T)) + lambda * sigma * std::sqrt(T);


	auto A = phi * S * std::exp((b - r) * T) * norm_cdf(phi * x1) - phi * K * std::exp(-r * T) * norm_cdf(phi * x1 - phi * sigma * std::sqrt(T));
	auto B = phi * S * std::exp((b - r) * T) * norm_cdf(phi * x2) - phi * K * std::exp(-r * T) * norm_cdf(phi * x2 - phi * sigma * std::sqrt(T));
	auto C = phi * S * std::exp((b - r) * T) * std::pow(H / S, 2 * (mu + 1)) * norm_cdf(eta * y1) - phi * K * std::exp(-r * T) * std::pow(H / S, 2 * mu) * norm_cdf(eta * y1 - eta * sigma * std::sqrt(T));
	auto D = phi * S * std::exp((b - r) * T) * std::pow(H / S, 2 * (mu + 1)) * norm_cdf(eta * y2) - phi * K * std::exp(-r * T) * std::pow(H / S, 2 * mu) * norm_cdf(eta * y2 - eta * sigma * std::sqrt(T));
	auto E = rebate * std::exp(-r * T) * (norm_cdf(eta * x2 - eta * sigma * std::sqrt(T)) - std::pow(H / S, 2 * mu) * norm_cdf(eta * y2 - eta * sigma * std::sqrt(T)));

	if (K > H) {
		return A + E;
	}
	else {
		return B - C + D + E;
	}
}



}  // namespace deep_pricer
