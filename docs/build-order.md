# Build order

The steps of the project in order, and the gate each must pass before the next begins.
A gate is a check against something already trusted: a closed form, a published table,
a high-precision reference or a converged estimate with its standard error. A step is
done when its gate passes in CI, under every configuration CI runs.

A step's gate is written here before work on the step starts. Steps 5 onwards do not
have theirs yet.

## Black–Scholes, end to end

### 1. Repo skeleton and CI — done

- CMake builds with MSVC (Windows presets) and gcc and clang (Linux presets), warnings
  as errors.
- CI runs debug and release builds with gcc, a debug build with clang under
  AddressSanitizer and UndefinedBehaviorSanitizer, and clang-tidy over every tracked
  source. Each build runs the full test suite and an end-to-end smoke test.
- The test harness, the golden-file loader and the tolerance comparison have tests of
  their own.

### 2. Closed-form Black–Scholes and barrier pricers — done

- `black_scholes_call` matches a 50-digit mpmath table
  (`cpp/tests/data/black_scholes_call.csv`) to a relative 1e-12, with an absolute floor of 1e-14.
- `up_and_out_call` and `up_and_in_call` match the c_uo and c_ui rows of Haug (2007),
  Table 4-13, to 1e-4, the table's own precision. The CSV headers explain that number.
- Invariants hold across the reference grid: put-call parity, in-out parity, a distant
  barrier recovering the vanilla, spot at the barrier, a barrier at or below the
  strike, and the arbitrage bounds.
- At σ = 0 and at T = 0, `black_scholes_call` and `black_scholes_put` return the
  discounted payoff on the forward, which at T = 0 is the intrinsic value
  (`ZeroVolatilityIsDeterministic`, `ZeroExpiryIsIntrinsic`). The barrier functions
  do not handle either limit; `analytic.h` documents where they stop working.

### 3. Monte Carlo engine, validated against closed form — done

Decided on 2026-12-05:

- **Random numbers: Philox4x32-10, hand-written.** It is counter-based, so the draws
  for a path depend only on the seed, the stream and the path index. That makes Step 5's
  thread-count determinism a property of the design rather than something a scheduler
  has to be coaxed into.
- **Normals: inverse CDF, Wichura's AS241 (PPND16).** One uniform per normal, the same
  bits from every compiler (`std::normal_distribution` is implementation-defined, so
  MSVC and libstdc++ disagree), and the transform Sobol points need in Step 12.
- **Scope: European call and put under Black–Scholes,** one exact draw of the terminal
  price per path, S_T = S·exp((b − σ²/2)T + σ√T·Z). There are no time steps, so no
  discretisation bias. Barriers and their monitoring bias are Step 4.
- **Acceptance: each case within 4 standard errors, and a chi-square test on all the
  z-scores together.**

Gate:

1. **Philox.** Philox4x32-10 reproduces, bit for bit, the known-answer vectors published
   with Random123 (Salmon, Moraes, Dror and Shaw, *Parallel random numbers: as easy as
   1, 2, 3*, SC11). The vectors are transcribed from that source, not computed here.
2. **Uniforms.** The map from 32-bit integers to uniforms lands strictly inside (0, 1)
   at both extreme integers, so the inverse CDF never sees 0 or 1.
3. **Inverse normal.** AS241 matches a 50-digit mpmath table of Φ⁻¹(u), from the centre
   out to u = 1e-300 in both tails, to a relative error of 1e-14.
4. **Prices against the closed form.**
   - Cases: the rows of the Black–Scholes reference grid with S ∈ {90, 100, 110},
     T ∈ {0.25, 1} and σ ∈ {0.2, 0.6}, 60 rows, each priced as a call and as a put:
     120 estimates. The reference is `black_scholes_call` or `black_scholes_put` from
     Step 2.
   - Each estimate has its own Philox stream, so the 120 z-scores are independent.
     2^18 paths per estimate; the standard error is the sample standard deviation
     (n − 1 denominator) over √n.
   - Each estimate: |z| ≤ 4, where z = (MC − closed form) / SE.
   - All together: Σz² lies inside the two-sided 0.1% bounds of χ² with 120 degrees of
     freedom (Wilson–Hilferty, about 77.7 and 173.7). The upper bound catches a small
     bias that many cases share but none shows alone; the lower bound catches an
     overstated standard error, which a per-case bound can never catch.
   - Validity: every case expects at least 1000 paths to finish in the money, n·N(±d₂)
     from the closed form, so the central limit theorem behind z holds. The test
     asserts this, so a change to the grid cannot quietly add a rare-event case.
   - A correct engine fails the per-case bound for about 0.76% of seeds and the
     chi-square bounds for 0.2%. A failure is diagnosed, never re-seeded away.
5. **Determinism.** The same seed gives bit-identical prices on repeated runs on the
   same platform; a different seed gives a different price. Thread count arrives in
   Step 5. Bit-identical across platforms is not claimed, because `std::exp` and
   `std::log` may differ in the last place between MSVC and glibc.

### 4. Path generation, discrete barrier monitoring, Brownian-bridge correction

Decided on 2027-01-01:

- **Paths: exact steps in log space.** m equally spaced monitoring dates, t_i = iT/m,
  and ln S(t_i) = ln S(t_{i−1}) + (b − σ²/2)Δt + σ√Δt·Z_i with Δt = T/m. The step is
  exact at every date under Black–Scholes, so the only bias left is the monitoring's.
  Euler's own bias belongs to Step 11, where Heston has no exact step.
- **Draws: one Philox call per path per step,** with counter word 3 carrying the step
  index (`philox.h`). Word 0 gives Z_i; a spare word gives the hit-time uniform below.
- **Brownian bridge: survival probabilities as weights.** Between two dates with both
  log prices below h = ln H, the path stays below with probability
  1 − exp(−2(h − x_{i−1})(h − x_i) / (σ²Δt)). Under Black–Scholes this is exact, so the
  corrected estimator prices the continuously monitored contract without bias at any m.
  The payoff is weighted by these probabilities, a conditional expectation, rather than
  knocked out by a coin flip: that keeps it smooth for Step 7's pathwise Greeks and
  lowers the variance.
- **Knock-out rebate: paid at the hit, with the hit time drawn from the bridge.** Step 2
  fixed the contract as Haug's. The bridge says how likely a crossing is within a step
  but not when, so the engine draws the hit time from the bridge's first-passage
  distribution within the step. Paying at the end of the step was set aside: it is
  biased low by up to rebate·(1 − e^{−rΔt}), 0.12 at one step on Haug's rows. Step 7
  differentiates through the drawn hit time. A knock-in's rebate is paid at expiry if
  the barrier was never touched, so it needs only the survival probability.
- **Uncorrected monitoring: measured and reported, not gated against an approximation.**
  Knocking out only when a monitoring date is at or past H, and paying the rebate on
  that date, misses crossings between dates. That bias is what this step exists to
  show, so it is quantified rather than hidden. The Broadie–Glasserman–Kou shifted
  barrier, H·e^{0.5826σ√Δt}, is shown beside it but not gated on: it is asymptotic, with
  no error bound at few steps.
- **Acceptance: as Step 3, each case within 4 standard errors and a chi-square test on
  all the z-scores together.**

Decided on 2027-01-02:

- **Hit time: drawn by inverse transform, from one uniform.** With α = h − x_{i−1} and
  β = h − x_i, given the step's ends and a crossing, u = τ/(Δt − τ) is inverse Gaussian
  with mean α/|β| and shape α²/(σ²Δt); its CDF in τ is a sum of two normal CDFs divided
  by the step's crossing probability. τ solves CDF(τ) = U for the uniform from counter
  word 1, by Newton kept inside a bracket, bisecting whenever a step leaves it, until a
  step moves τ by no more than a few ulps of Δt: no tunable tolerance. At a fixed U, τ
  moves smoothly with the inputs, which Step 7 needs to differentiate through it.
  Michael–Schucany–Haas samples the same law in closed form, with no root-finding, but
  after its normal draw a uniform picks one of two roots: τ jumps as the inputs move,
  and a pathwise derivative through it would be biased.

Gate:

1. **Paths, with the barrier out of reach.** With H = +∞ the up-and-out call is the
   vanilla. On the 60 call cases of Step 3's grid at m = 4, each with its own stream and
   2^18 paths, it matches `black_scholes_call`: each |z| ≤ 4, and Σz² inside the 0.1%
   bounds of χ² with 60 degrees of freedom (about 31.7 and 99.7). This checks the log
   steps and the per-step counter on their own, and is the barrier → ∞ degenerate case.
2. **Bridge-corrected prices against the continuous closed form.**
   - Cases: the 6 c_uo and 6 c_ui rows of Haug (2007), Table 4-13 (S = 100, H = 105,
     rebate 3, T = 0.5, r = 0.08, b = 0.04, K ∈ {90, 100, 110}, σ ∈ {0.25, 0.30}), each
     at m ∈ {1, 4, 16, 64}: 48 estimates. The reference is `up_and_out_call` or
     `up_and_in_call` from Step 2, which match the table to its four decimals.
   - Each estimate has its own Philox stream and 2^18 paths.
   - Each estimate: |z| ≤ 4. All together: Σz² inside the 0.1% bounds of χ² with 48
     degrees of freedom (about 23.2 and 84.1).
   - The bridge is exact here, so the bounds hold at every m, m = 1 included, with no
     allowance for the step count. A failure at few steps is a bug, not discretisation.
3. **Monitoring bias, measured.**
   - Asserted on the c_uo rows with K < H (K ∈ {90, 100}, both σ) and the rebate set
     to 0, at m ∈ {4, 16, 64} with 2^16 paths: the uncorrected price exceeds the
     continuous closed form by more than 4 standard errors, and the excess shrinks from
     each m to the next by more than 4 standard errors of the difference. With no
     rebate a missed crossing can only add value, so the sign is certain. At K = 110 a
     surviving path ends below H < K and pays nothing, so that row is worth exactly 0
     either way and carries no assertion.
   - With Haug's rebate the sign is not certain: estimated from the shifted barrier,
     the bias is positive on K = 90 and negative on K = 100 and 110, and on K = 90 at
     σ = 0.30 it changes sign between 4 and 16 steps. Those rows are reported, not
     asserted.
   - Reported in `reports/step-4-monitoring-bias.md`, regenerated by one command: the
     bias and its standard error for all 12 of Haug's rows at m ∈ {4, 16, 64, 256},
     next to the Broadie–Glasserman–Kou estimate.
4. **Degenerate cases.**
   - Spot at or past H: the up-and-out returns exactly the rebate, undiscounted, and
     the up-and-in is within 4 standard errors of `black_scholes_call`, as `analytic.h`
     states for the closed forms.
   - In-out parity, path by path: with the rebate 0, the same seed, stream and m, the
     up-and-out plus the up-and-in equals the H = +∞ price to a relative 1e-12.
5. **Determinism.** As Step 3: the same seed and stream give bit-identical prices at
   every m, and a different seed or stream gives a different price. Thread count
   arrives in Step 5.

### 5. Multithreading, thread-count determinism, engine benchmarks

### 6. pybind11 bindings and independent NumPy reference

### 7. Pathwise adjoint Greeks

### 8. Differential training dataset

### 9. Surrogate training and ablation

### 10. ONNX export, FastAPI service, out-of-domain guard

## Heston, then completion

### 11. Heston dynamics, with the gates of Steps 3–10 re-run under it

### 12. Sobol QMC

### 13. Agent harnesses, documentation, reproducibility pass

## Phase 2

### Worst-of autocallable payoff plugin
