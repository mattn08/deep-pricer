#include "inverse_normal.h"
#include <cmath>



namespace deep_pricer::mc {

	// Region boundaries and shifts (the paper's SPLIT1, SPLIT2, CONST1, CONST2).
	constexpr double kSplit1 = 0.425;    // middle region : 0.075 <= u <= 0.925
	constexpr double kSplit2 = 5.0;
	constexpr double kConst1 = 0.180625; // kSplit1 squared
	constexpr double kConst2 = 1.6;

	// Middle region, |q| <= 0.425: numerator A, denominator B (leading term 1).
	constexpr double kA0 = 3.3871328727963666080e0;
	constexpr double kA1 = 1.3314166789178437745e+2;
	constexpr double kA2 = 1.9715909503065514427e+3;
	constexpr double kA3 = 1.3731693765509461125e+4;
	constexpr double kA4 = 4.5921953931549871457e+4;
	constexpr double kA5 = 6.7265770927008700853e+4;
	constexpr double kA6 = 3.3430575583588128105e+4;
	constexpr double kA7 = 2.5090809287301226727e+3;
	constexpr double kB1 = 4.2313330701600911252e+1;
	constexpr double kB2 = 6.8718700749205790830e+2;
	constexpr double kB3 = 5.3941960214247511077e+3;
	constexpr double kB4 = 2.1213794301586595867e+4;
	constexpr double kB5 = 3.9307895800092710610e+4;
	constexpr double kB6 = 2.8729085735721942674e+4;
	constexpr double kB7 = 5.2264952788528545610e+3;
	// Hash sum AB: 55.8831928806149014439

	// Tails, r <= 5: numerator C, denominator D (leading term 1).
	constexpr double kC0 = 1.42343711074968357734e0;
	constexpr double kC1 = 4.63033784615654529590e0;
	constexpr double kC2 = 5.76949722146069140550e0;
	constexpr double kC3 = 3.64784832476320460504e0;
	constexpr double kC4 = 1.27045825245236838258e0;
	constexpr double kC5 = 2.41780725177450611770e-1;
	constexpr double kC6 = 2.27238449892691845833e-2;
	constexpr double kC7 = 7.74545014278341407640e-4;
	constexpr double kD1 = 2.05319162663775882187e0;
	constexpr double kD2 = 1.67638483018380384940e0;
	constexpr double kD3 = 6.89767334985100004550e-1;
	constexpr double kD4 = 1.48103976427480074590e-1;
	constexpr double kD5 = 1.51986665636164571966e-2;
	constexpr double kD6 = 5.47593808499534494600e-4;
	constexpr double kD7 = 1.05075007164441684324e-9;
	// Hash sum CD: 49.33206503301610289036

	// Far tails, r > 5: numerator E, denominator F (leading term 1).
	constexpr double kE0 = 6.65790464350110377720e0;
	constexpr double kE1 = 5.46378491116411436990e0;
	constexpr double kE2 = 1.78482653991729133580e0;
	constexpr double kE3 = 2.96560571828504891230e-1;
	constexpr double kE4 = 2.65321895265761230930e-2;
	constexpr double kE5 = 1.24266094738807843860e-3;
	constexpr double kE6 = 2.71155556874348757815e-5;
	constexpr double kE7 = 2.01033439929228813265e-7;
	constexpr double kF1 = 5.99832206555887937690e-1;
	constexpr double kF2 = 1.36929880922735805310e-1;
	constexpr double kF3 = 1.48753612908506148525e-2;
	constexpr double kF4 = 7.86869131145613259100e-4;
	constexpr double kF5 = 1.84631831751005468180e-5;
	constexpr double kF6 = 1.42151175831644588870e-7;
	constexpr double kF7 = 2.04426310338993978564e-15;
	// Hash sum EF: 47.52583317549289671629

	namespace {

	constexpr double A(double r) {
		return ((((((kA7 * r + kA6) * r + kA5) * r + kA4) * r + kA3) * r + kA2) * r + kA1) * r + kA0;
	}

	constexpr double B(double r) {
		return ((((((kB7 * r + kB6) * r + kB5) * r + kB4) * r + kB3) * r + kB2) * r + kB1) * r + 1.0;
	}

	constexpr double C(double r) {
		return ((((((kC7 * r + kC6) * r + kC5) * r + kC4) * r + kC3) * r + kC2) * r + kC1) * r + kC0;
	}

	constexpr double D(double r) {
		return ((((((kD7 * r + kD6) * r + kD5) * r + kD4) * r + kD3) * r + kD2) * r + kD1) * r + 1.0;
	}

	constexpr double E(double r) {
		return ((((((kE7 * r + kE6) * r + kE5) * r + kE4) * r + kE3) * r + kE2) * r + kE1) * r + kE0;
	}

	constexpr double F(double r) {
		return ((((((kF7 * r + kF6) * r + kF5) * r + kF4) * r + kF3) * r + kF2) * r + kF1) * r + 1.0;
	}

	}  // namespace

	// Outside the contract 0 < u < 1 the result is NaN, never a finite value: at u = 0 or 1,
	// r is infinite and E(r) / F(r) is inf / inf; beyond them the log of a negative gives NaN.
	// uniform_open01 never produces any of these.
	double inverse_normal_cdf(double u) {
		const double q = u - 0.5;

		if (std::abs(q) <= kSplit1) {
			const double r = kConst1 - q * q;
			return q * A(r) / B(r);
		}

		const bool below_median = q < 0.0;
		const double r = std::sqrt(-std::log(below_median ? u : 1.0 - u));
		double z = 0.0;
		if (r <= kSplit2) {
			const double r2 = r - kConst2;
			z = C(r2) / D(r2);
		}
		else {
			const double r2 = r - kSplit2;
			z = E(r2) / F(r2);
		}
		return below_median ? -z : z;
	}

}  // namespace deep_pricer::mc
