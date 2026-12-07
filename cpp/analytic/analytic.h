// analytic.h : closed-form prices. The oracle every later step is measured against.
//
// Conventions shared by every function here:
//
//   Cost of carry. b is the drift of the forward, S*e^{bT}, and r only discounts:
//   b = r for a non-dividend stock, b = r - q with a continuous dividend yield,
//   b = 0 for a future. This is the convention Haug's formulas use.
//
//   Notation. K is always the strike. Haug writes X for the strike and K for the
//   rebate, so his K appears here as `rebate`.
//
//   Barriers are monitored continuously. A knock-out pays its rebate at the hit; a
//   knock-in pays its rebate at expiry if the barrier was never touched. Spot
//   already at or beyond the barrier means the event has happened: a knock-out is
//   worth the rebate, undiscounted, and a knock-in is the vanilla.
//
//   Domain. Black-Scholes takes sigma >= 0 and T >= 0: at sigma = 0 or T = 0 it
//   returns the discounted payoff on the forward, which at T = 0 is the intrinsic
//   value. The barrier functions need sigma > 0 and T > 0. At T = 0 the up-and-out
//   returns NaN at the money. At sigma = 0 both return NaN, and when b > 0 they do
//   so already below roughly sigma* = sqrt(2 b ln(H/S) / 709): there (H/S)^(2 mu),
//   with mu ~ b / sigma^2, overflows a double while the N(.) it multiplies
//   underflows to 0. sigma* stays under 0.03 for b <= 0.1 and H <= 10 S.
//
// Barrier formulas: Reiner & Rubinstein (1991), as written in Haug, The Complete
// Guide to Option Pricing Formulas, 2nd ed. (2007), section 4.17.1.

#pragma once

namespace deep_pricer {

// Generalised Black-Scholes. With b = r it reduces to the textbook formula.
double black_scholes_call(double S, double K, double T, double r, double b, double sigma);
double black_scholes_put(double S, double K, double T, double r, double b, double sigma);

// Up-and-out call, barrier H above spot. Pays max(S_T - K, 0) if S stays below H
// until T; otherwise the rebate, paid at the hit.
double up_and_out_call(double S, double K, double H, double rebate, double T, double r,
                       double b, double sigma);

// Up-and-in call, barrier H above spot. Pays max(S_T - K, 0) if S reaches H before
// T; otherwise the rebate, paid at T. With zero rebate, in + out == vanilla, the
// strongest single check on the sign conventions.
double up_and_in_call(double S, double K, double H, double rebate, double T, double r,
                      double b, double sigma);

}  // namespace deep_pricer
