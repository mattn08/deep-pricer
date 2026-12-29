"""Generate high-precision reference tables for the C++ tests.

Two tables: Black-Scholes call prices for the analytic tests (Step 2), and the
inverse normal CDF for the Monte Carlo engine's AS241 (Step 3).

Published tables give a dozen points to four decimals. This gives as many points
as you want, to more digits than a double can hold, from a script that is itself
reviewable — so the reference is reproducible rather than transcribed.

The output is deliberately *not* committed by this script's author. Generate it,
spot-check several rows against Haug or Hull by hand, and commit it yourself. Two
independent wrong implementations agreeing is the failure mode this is meant to
avoid, and it is only avoided if a human checks the seam.

Usage:
    python python/tools/gen_reference.py --out cpp/tests/data
    python python/tools/gen_reference.py --out cpp/tests/data --tables inverse_normal
"""

from __future__ import annotations

import argparse
import csv
import datetime
import math
import sys
from pathlib import Path
from typing import Iterator, NamedTuple

try:
    from mpmath import mp
except ImportError:  # pragma: no cover - dependency hint
    sys.exit("mpmath is required: pip install mpmath")


class Case(NamedTuple):
    """One row of the parameter grid, in the cost-of-carry convention."""

    label: str
    S: float
    K: float
    T: float
    r: float
    b: float
    sigma: float


def norm_cdf(x: mp.mpf) -> mp.mpf:
    """Standard normal CDF, evaluated at the working precision.

    erfc rather than a polynomial approximation: at 50 digits the difference is
    the whole point of generating this table.
    """
    return mp.erfc(-x / mp.sqrt(2)) / 2


def black_scholes_call(S: mp.mpf, K: mp.mpf, T: mp.mpf, r: mp.mpf, b: mp.mpf, sigma: mp.mpf):
    """Generalised Black-Scholes call, cost-of-carry form.

    b = r for a non-dividend stock, b = r - q with a continuous yield, b = 0 for
    a future. Same convention as Haug, which is what the barrier formulas use.
    """
    if T <= 0 or sigma <= 0:
        raise ValueError("degenerate case: handle T <= 0 and sigma <= 0 explicitly")
    vol_sqrt_t = sigma * mp.sqrt(T)
    d1 = (mp.log(S / K) + (b + sigma**2 / 2) * T) / vol_sqrt_t
    d2 = d1 - vol_sqrt_t
    return S * mp.e ** ((b - r) * T) * norm_cdf(d1) - K * mp.e ** (-r * T) * norm_cdf(d2)


def grid() -> Iterator[Case]:
    """A deliberately awkward parameter grid.

    Spans moneyness, maturity and volatility, and includes the corners where a
    double-precision implementation loses accuracy: deep out-of-the-money, very
    short maturity, very low and very high volatility.
    """
    spots = [60.0, 90.0, 100.0, 110.0, 150.0]
    maturities = [0.01, 0.25, 1.0, 5.0]
    vols = [0.05, 0.20, 0.60]
    rates = [0.0, 0.05]
    # Cost of carry per rate: b = r (non-dividend stock), b = r - 0.03 (3%
    # dividend yield) and b = 0 (future). The carry is what separates the
    # forward from the discounting, so rows with b != r are the only ones that
    # can catch an implementation that uses r for both.
    dividend_yield = 0.03
    for S in spots:
        for T in maturities:
            for sigma in vols:
                for r in rates:
                    for b in sorted({r, r - dividend_yield, 0.0}):
                        yield Case(
                            label=f"S={S:g},T={T:g},sigma={sigma:g},r={r:g},b={b:g}",
                            S=S,
                            K=100.0,
                            T=T,
                            r=r,
                            b=b,
                            sigma=sigma,
                        )


def write_table(path: Path, dps: int) -> int:
    generated = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
    source = f"gen_reference.py mpmath dps={dps}"

    rows = []
    for case in grid():
        price = black_scholes_call(
            mp.mpf(case.S),
            mp.mpf(case.K),
            mp.mpf(case.T),
            mp.mpf(case.r),
            mp.mpf(case.b),
            mp.mpf(case.sigma),
        )
        rows.append(
            {
                "source": source,
                "label": case.label,
                "S": repr(case.S),
                "K": repr(case.K),
                "T": repr(case.T),
                "r": repr(case.r),
                "b": repr(case.b),
                "sigma": repr(case.sigma),
                # Rounded to a double on the way out; the extra digits mpmath
                # carried are what make that last digit trustworthy.
                "expected": repr(float(price)),
                # Tight, because this reference is exact to far beyond double
                # precision. Loosen only with a reason, and record the reason.
                "rel_tolerance": "1e-12",
                # Absolute floor for prices near zero, where relative error is
                # dominated by cancellation rather than by the formula.
                "abs_tolerance": "1e-14",
            }
        )

    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as handle:
        handle.write(f"# generated by python/tools/gen_reference.py at {generated}\n")
        handle.write(f"# mpmath working precision: {dps} decimal digits\n")
        handle.write("# spot-check rows against a published table before trusting this file\n")
        # "\n" like the comment lines above; the csv module ends rows with "\r\n".
        writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    return len(rows)


def inverse_normal_lower(q: mp.mpf) -> mp.mpf:
    """Phi^{-1}(q) for 0 < q <= 1/2, by Newton's method on Phi(x) = q.

    Lower tail only, so the caller never forms 1 - q for a tiny q: at u = 1e-300,
    1 - u and 2u - 1 round to 1 and -1 even at 50 digits, and the tail is lost.
    Phi(x) is erfc of a large argument there, which mpmath evaluates to full
    relative precision.
    """
    if not 0 < q <= mp.mpf(1) / 2:
        raise ValueError("lower tail only: 0 < q <= 1/2")
    if q == mp.mpf(1) / 2:
        return mp.mpf(0)
    # Start from the leading tail asymptote; Newton converges from there for q <= 1/2.
    x = -mp.sqrt(-2 * mp.log(q))
    for _ in range(200):
        step = (norm_cdf(x) - q) / mp.npdf(x)
        x -= step
        if abs(step) <= abs(x) * mp.mpf(10) ** (-(mp.dps - 5)):
            return x
    raise RuntimeError(f"Newton did not converge for q = {q}")


def inverse_normal_points() -> Iterator[tuple[str, float]]:
    """Probabilities u at which to tabulate Phi^{-1}(u), each an exact double.

    Covers AS241's three regions and the seams between them: the central rational
    approximation for |u - 1/2| <= 0.425, the intermediate one while
    r = sqrt(-ln min(u, 1 - u)) <= 5, and the far tail beyond. Each seam is sampled
    at the nearest doubles on both sides. The lower tail goes to 1e-300; the upper
    tail stops where doubles do, at 1 - 2^-53.
    """
    points: dict[float, str] = {}

    def add(u: float, region: str) -> None:
        points.setdefault(u, region)

    add(0.5, "centre")
    add(0.5 + 1e-12, "centre")
    add(0.5 - 1e-12, "centre")
    for k in range(1, 20):
        add(k / 20, "central grid")
    add(0.123456789, "central grid")
    for seam in (0.075, 0.925):  # |u - 1/2| = 0.425
        for u in (math.nextafter(seam, 0.0), seam, math.nextafter(seam, 1.0)):
            add(u, "seam |u - 1/2| = 0.425")
    r5 = math.exp(-25.0)  # r = 5
    for seam in (r5, 1.0 - r5):
        for u in (math.nextafter(seam, 0.0), seam, math.nextafter(seam, 1.0)):
            add(u, "seam r = 5")
    for k in [*range(1, 21), 30, 50, 100, 150, 200, 250, 300]:
        add(10.0 ** -k, "lower tail")
    for k in range(1, 16):
        add(1.0 - 10.0 ** -k, "upper tail")
    add(math.nextafter(1.0, 0.0), "upper tail, largest double below 1")

    for u in sorted(points):
        yield points[u], u


def write_inverse_normal_table(path: Path, dps: int) -> int:
    generated = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
    source = f"gen_reference.py mpmath dps={dps}"

    rows = []
    for region, u in inverse_normal_points():
        # mp.mpf(u) is the double exactly, so the reference is Phi^{-1} of the very
        # number the C++ test passes in, not of the decimal printed in the label.
        exact_u = mp.mpf(u)
        if exact_u <= mp.mpf(1) / 2:
            z = inverse_normal_lower(exact_u)
        else:
            z = -inverse_normal_lower(1 - exact_u)  # 1 - u is exact at this precision
        rows.append(
            {
                "source": source,
                "label": f"{region}, u={u!r}",
                "u": repr(u),
                "expected": repr(float(z)),
                # Step 3's gate: AS241 to a relative 1e-14 everywhere.
                "rel_tolerance": "1e-14",
                # Zero: the only zero reference is u = 1/2, where AS241 returns
                # exactly 0, and anything else there is a bug.
                "abs_tolerance": "0",
            }
        )

    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as handle:
        handle.write(f"# generated by python/tools/gen_reference.py at {generated}\n")
        handle.write(f"# mpmath working precision: {dps} decimal digits\n")
        handle.write("# inverse standard normal CDF, Phi^{-1}(u), at the exact double u\n")
        handle.write("# spot-check rows against a published table before trusting this file\n")
        # "\n" like the comment lines above; the csv module ends rows with "\r\n".
        writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    return len(rows)


TABLES = {
    "black_scholes_call": write_table,
    "inverse_normal": write_inverse_normal_table,
}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=Path("cpp/tests/data"))
    parser.add_argument("--dps", type=int, default=50, help="mpmath working precision")
    parser.add_argument(
        "--tables",
        nargs="+",
        choices=sorted(TABLES),
        default=sorted(TABLES),
        help="which tables to (re)generate; default all",
    )
    args = parser.parse_args()

    mp.dps = args.dps

    for name in args.tables:
        path = args.out / f"{name}.csv"
        written = TABLES[name](path, args.dps)
        print(f"wrote {written} rows to {path}")

    # The barrier generator is deliberately absent. Reiner-Rubinstein term
    # assembly - the eta/phi sign conventions - is exactly what Step 2 exists to
    # get right, and a reference written by someone else removes the independence
    # that makes it ground truth. Add up_and_out_call here once you have written
    # and checked your own, so the two are genuinely independent.


if __name__ == "__main__":
    main()
