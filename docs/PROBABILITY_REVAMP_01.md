# PROBABILITY-REVAMP-01

Branch `probability-revamp-01`, 2026-12-24, local and not pushed. Phases 1 to 4 and 5A to 5D are done.
No golden was changed. The calculator is flashed at the end of each phase and starts
normally, but the app was not timed or measured on it, so the numbers below come from the emulator, the PC or the firmware image.

## Base

The branch starts at `ffecc6b`, the build filmed for the demo. It contains Statistics,
Regression, Matrices, the ∫ and Σ keys and the single-app partition.

| Commit | Phase |
|---|---|
| `67ed19d` | 1. Distribution engine shared with Statistics; the old one removed |
| `24c982e` | 2. The new app |
| `9521b47` | 3. Missing parameter, normal approximation, store the result |
| `993c703` | Fix: two names clashed with Arduino and FreeRTOS macros, so the firmware only builds from here |
| `a9f9bda` | Interface in the style of Statistics and Regression, after the owner's review. The list with drawings came back afterwards, at the owner's request |
| `3372e43` | 4. Events, tree and Bayes |
| `d5e09a8` | 5A. More approximations, two outer tails, both steps of a discrete inverse, more missing parameters |
| `bc48f5a` | 5B. Counting, nCr, nPr and ! in every field and in Calculation, aX + bY |
| `7a39870` | 5C. Second page of the list, four more distributions, multinomial |
| the commit `feat(probability): compare a list…` | 5D. A Statistics list beside the distribution, random samples |

## What was wrong

- `ProbEngine::erf_approx` was Abramowitz and Stegun 7.1.26, with an absolute error up to
  1.5e-7. P(X < 120) for N(100, 15) was 0.9087887152 instead of 0.9087887803, and P(X ≥ 6)
  for N(0, 1) had no correct digit. Its only caller was the Probability app. The file is gone.
- The same formula was copied in `NeoScientific.h` as Neo's `erf`; it now has full precision.
  Regression had its own incomplete beta, and Neo's `NeoStats.cpp` its own normal. All of them
  now use the shared code.
- The app only knew the normal distribution, one bound and one tail.

## Engine

`src/math/stats/StatsDistributions.*` holds the special functions and
`src/math/stats/StatsProbability.*` the 15 distributions. Statistics and Probability use the
same functions; there is one implementation of each in the firmware.

- **Tails.** The upper tail is computed directly, never as 1 − CDF. An interval is the
  difference on the side where nothing cancels, a direct sum, or Gauss-Legendre quadrature
  when it is narrow.
- **Discrete masses.** Loader's saddle-point form, so n = 1,000,000 neither overflows nor
  loses digits.
- **Inverses.** Cornish-Fisher start and bracketed Newton steps. A discrete inverse is the
  smallest k with P(X ≤ k) ≥ p, and the app shows the probability really reached.
- **Conventions, also on screen.** Geometric and negative binomial count the trial of the
  success (k ≥ 1, k ≥ r). λ of the exponential is the rate. σ is the standard deviation.
- **Undefined moments** are reported as undefined with the condition they need (ν > 1, ν > 2,
  d₂ > 2, d₂ > 4).
- **No heap** is used by any calculation; the host test counts allocations.

### Limits

They keep every answer immediate, and the message names them.

| Parameter | Accepted |
|---|---|
| n (binomial), N (hypergeometric) | whole, up to 1,000,000 |
| r (negative binomial) | whole, 1 to 100,000 |
| p (geometric, negative binomial) | 1e-9 to 1 |
| λ (Poisson) | above 0, up to 1,000,000 |
| ν, d₁, d₂ | 1 to 100,000 |
| any value | up to 1e100 in size; the spread may not be negligible next to the position |

## Accuracy

`python scripts/validate-probability.py` compares 7,372 values with mpmath at high precision,
and with scipy where scipy is accurate enough. **7,372 pass, 0 fail, and no target was
loosened.** Targets: 1e-10 for typical cases and 1e-8 for tails down to 1e-15.

Worst relative error by distribution and class ("deep" is beyond the requested 1e-15):

| Distribution | typical | boundary | large | narrow | tail | deep |
|---|---|---|---|---|---|---|
| Binomial | 3.2e-15 | 7.8e-16 | 2.5e-14 | 2.2e-15 | 6.4e-14 | 4.4e-13 |
| Geometric | 2.1e-16 | 0 | 6.5e-16 | 1.8e-16 | 5.0e-15 | 1.0e-13 |
| Hypergeometric | 2.2e-15 | 1.1e-15 | 7.4e-15 | 7.7e-15 | 9.6e-15 | 1.5e-13 |
| Poisson | 2.3e-15 | 1.7e-15 | 1.3e-14 | 6.2e-15 | 9.1e-14 | 5.8e-13 |
| Negative binomial | 7.3e-15 | 2.5e-16 | 6.3e-14 | 6.8e-13 | 1.6e-13 | 7.8e-13 |
| Uniform | 4.3e-16 | 0 | 1.3e-16 | 0 | 7.9e-17 | 5.6e-17 |
| Exponential | 1.8e-16 | 0 | 3.3e-16 | 8.4e-17 | 1.7e-15 | 4.6e-14 |
| Normal | 1.0e-15 | n/a | 1.0e-15 | 1.3e-15 | 7.8e-15 | 2.5e-13 |
| Student t | 2.3e-15 | 2.5e-17 | 3.8e-15 | 3.5e-16 | 9.6e-15 | 8.0e-11 |
| Chi-squared | 1.4e-14 | 0 | 3.6e-15 | 2.9e-16 | 1.2e-14 | 7.2e-12 |
| Fisher F | 3.8e-15 | 0 | 6.4e-12 | 1.1e-16 | 3.7e-13 | 3.3e-10 |

Anchors. Where the difference is larger than 1e-14 it comes from the number of digits given
in the reference.

| Case | Value | Reference | Relative error | Result |
|---|---|---|---|---|
| N(100,15) P(X≤120) | 0.908788780274132 | 0.9087887802741 | 3.53e-14 | PASS |
| N(100,15) P(90≤X≤110) | 0.495014924906154 | 0.4950149249062 | 9.27e-14 | PASS |
| N(100,15) 95 % | 124.672804404272 | 124.6728044043 | 2.24e-13 | PASS |
| N(0,1) P(X≥6) | 9.86587645037702e-10 | 9.865876450377e-10 | 1.68e-15 | PASS |
| B(20,0.5) P(X=6) | 0.0369644165039063 | 0.03696441650391 | 1.50e-15 | PASS |
| B(20,0.5) P(X≤6) | 0.0576591491699219 | 0.05765914916992 | 3.61e-16 | PASS |
| B(20,0.5) P(X≥12) | 0.25172233581543 | 0.2517223358154 | 1.18e-13 | PASS |
| B(20,0.5) inverse 0.95 | 14 | 14 | 0.00e+00 | PASS |
| B(20,0.5) reached | 0.979305267333984 | 0.9793052673 | 3.47e-11 | PASS |
| Poisson(4) P(X≤2) | 0.238103305553544 | 0.2381033055536 | 2.34e-13 | PASS |
| Geometric(0.2) P(X=3) | 0.128 | 0.128 | 0.00e+00 | PASS |
| Geometric(0.2) P(X≤3) | 0.488 | 0.488 | 0.00e+00 | PASS |
| H(50,5,10) P(X=2) | 0.209839717570654 | 0.2098397175707 | 2.17e-13 | PASS |
| t(9) 97.5 % | 2.26215716279821 | 2.262157162798 | 9.07e-14 | PASS |
| χ²(4) 95 % | 9.48772903678116 | 9.487729036781 | 1.65e-14 | PASS |
| F(5,5) P(X≤2) | 0.767488680869622 | 0.7674886808696 | 2.81e-14 | PASS |
| Exp(0.5) P(X≤3) | 0.77686983985157 | 0.7768698398516 | 3.83e-14 | PASS |
| σ from μ=100, P(X≤120)=0.9 | 15.6060829214476 | 15.6060829214 | 3.05e-12 | PASS |
| B(100,0.5) P(X≤55) exact | 0.864373487963083 | 0.864373488 | 4.27e-11 | PASS |
| B(100,0.5) P(X≤55) approx. | 0.864333939053617 | 0.8643339391 | 5.37e-11 | PASS |

The whole table, one row per case, is written to `out/probability-revamp/validate/table.csv`
(not in git; the command above recreates it).

## The app

It follows Statistics and Regression: the app name in the status bar, equal tabs without
numbers, a head line with the distribution in a pill, accent section headings, label on the
left and value on the right, and a table like the data sheet. ↑ from the first line reaches
the tabs, ←→ changes tab and ↓ or EXE goes back in. SHIFT + 1 to 4 is a shortcut.

| Screen | What it does | Keys |
|---|---|---|
| List | All 11 at once in two columns, each with its name, notation and a small drawing of its shape; no tabs here; remembers the last one and its parameters | arrows, EXE |
| Parameters | One row each with its meaning; accepts 1/6; the error is beside its field | digits, ↑↓, EXE |
| Calculate | Question, graph and result | On the question: ←→ changes it. ↓ or EXE goes to the bound: ←→ moves it, digits replace it |
| Inverse | Left tail, right tail, central interval, two outer tails | The same: ←→ changes the tail, ↓ goes to the probability |
| Table | k, P(X = k), P(X ≤ k), or x, density, P(X ≤ x); starts at the mean; the last line shows the selected row in full | ↑↓ row, ←→ page, digits: go to |
| Details | Moments, support, z of the bounds; then the formula with the values | ↑↓ |
| TOOLS | Find a parameter, approximation, store, parameters, list | ↑↓, EXE |

Decisions that are not obvious:

- The result is drawn first. The graph is computed 20 ms later by a timer, so holding an
  arrow never waits for it.
- From the middle of a long table, BACK returns to Calculate and SHIFT + 1 to 4 goes straight
  to a tab, so there is no need to climb to the first row.
- ←→ always acts on the selected thing: the tabs, the question or the bound. Typing a digit
  goes to the bound from any of them.
- ←→ moves a discrete bound by 1 and a continuous one by a round step of about σ/10. The
  keys `<` and `=` (and SHIFT + `<` for ≤) choose the question directly.
- P(X = x) of a continuous variable is 0, and the density is given apart, labelled "density,
  not a probability".
- A strict question also shows the equivalent with ≤ or ≥.
- A result that would round to 1 is written as 1 − 9.87×10⁻¹⁰, not as 1.
- With more than 100 visible values the bars become a curve. A bound far outside the axis is
  marked with an arrow at the edge.
- BACK goes back one step. While typing it keeps what is valid and restores the previous
  value if the expression is unfinished.
- **Missing parameter.** From P(X ≤ x) or P(X ≥ x): μ or σ of a normal, p of a binomial,
  geometric or negative binomial, λ of a Poisson or an exponential. For the binomial also the
  smallest n that gives P(X ≥ k) at least the target, showing n − 1 and n. If there is no
  solution the reason is given. TOOLS puts the solution into the parameters.
- **Approximations.** The exact value beside the simpler one, both drawn, with the condition
  that justifies it. Binomial: normal with the ±0.5 correction, normal without it (np and
  n(1 − p) at least 5) and Poisson (n at least 20 and p at most 0.05). Hypergeometric: binomial
  (the sample is at most 5 % of the population). ↑ from the question reaches the method and ←→
  changes it. Without the correction the bounds are used as asked, so a single value gives 0
  and the screen says why. Other textbooks use other limits; the numbers are always shown.
- **Two outer tails.** α is split in half. Symmetric about 0 (t, N(0, σ)): P(|X| ≥ x) = α with
  one answer; otherwise P(X ≤ a) + P(X ≥ b) = α. For a discrete law it is the critical region
  of a two-sided test: the largest a and the smallest b with at most α/2 each, or — when no
  value is that rare. α has its own field, so 0.95 for an interval and 0.05 here do not mix.
- **Discrete inverse.** The value found and the one before it with what each gives, and which
  one is closer to what was asked: books differ in which they want.
- **Store.** STO, or TOOLS, sends the result to Ans or A to F through the existing variable
  API. For a central interval ←→ chooses a or b.

### Events, tree and Bayes

Events is the sixth entry of the left column. The numbers come from
`src/math/stats/StatsEvents.*`; the screens are in `src/apps/ProbabilityEvents.cpp`.

| Screen | What it does | Keys |
|---|---|---|
| Events | P(A), P(B) and a third fact: P(A∩B), P(A∪B), P(A\|B), P(B\|A), independent or exclusive. 12 questions, the diagram with that part filled in, and whether A and B are independent | On the question or the third fact: ←→ changes it. ↑↓ and EXE move |
| Tree | 2 or 3 branches; the values are typed on the drawing, the last branch is what the others leave; P(B) with its sum | digits, arrows, EXE next, TOOLS 2 or 3 branches |
| Bayes | P(Aᵢ\|B) and P(Aᵢ\|not B) from the tree, each branch before and after, with the operation written out | ←→ question |
| TOOLS in Events | All 12 probabilities together and P(A)·P(B) | BACK |

- Changing the third fact keeps the same events: its value follows from the one that was
  typed, and that one comes back exactly as it was.
- An impossible value says which values are possible with those P(A) and P(B).
- A condition of probability 0 gives "not defined", never a number.
- Independence is P(A∩B) = P(A)·P(B) to 1e-11, so typed decimals compare as expected and a
  value rounded by hand (0.333 for 1/3) does not.
- `/probability.dat` is now version 3: the events follow the distributions, and each
  distribution ends with the α of the outer tails. Files of the previous versions are read and
  keep their data.
- Not included: three events at once, more than 3 branches, names for the events.

Code outside the app: BACK
routing in `SystemApp.cpp`, and emulator-only hooks in `NativeHal.cpp`
(`assert_probability`). Statistics (Fisher's exact test), Regression (t p-values) and Neo
(normal and erf) changed only to call the shared distribution code.

### Counting and aX + bY (5B)

- **Counting** is the fourth tab of Events. From n and k it gives combinations, permutations,
  both with repetition, and n!, all at once; ↑↓ choose one, which is written large with its
  formula and what it means, and STO stores it. `StatsCounting.*` keeps every digit up to
  1.8e19 (a 64-bit whole number). Beyond that it gives a mantissa and an exponent, so 1000! is
  4.023872601·10^2567. n and k go up to 1,000,000. A result made of more than 2,000 factors
  comes from log-gamma and shows 8 digits.
- **In every number field** SHIFT 8 (nCr), SHIFT 7 (nPr) and SHIFT × (!) work: `10C3/2^10`.
  They come after powers and before ×.
- **In Calculation** SHIFT 8 and SHIFT 7 did nothing: the keypad sent them without a key code.
  They now insert `binomial(n, k)` and `perm(n, k)`. The embedded Giac leaves `perm` without
  evaluating, so it is computed as binomial(n, k) · k!.
- **aX + bY**, in TOOLS of the normal, binomial and Poisson: X is the current distribution and Y
  another of the same family, independent of it. The mean, the variance and σ always appear.
  The distribution appears when it is known: always for two normals, and for X + Y of two
  Poisson or two binomials with the same p. Otherwise the screen says why. TOOLS uses the
  result as the current distribution.
- The saved file is version 4 (n and k added at the end). Older files are still read.

### More distributions and the multinomial (5C)

- The list has a **second page**: ↓ past the last row, or ↑ to come back; `1/2 ▾` marks it.
  The first page did not change. The second one also says what the chosen distribution is for.
- **Gamma(α, λ)** with λ as the rate, as in the exponential (the mean is α/λ); **Beta(α, β)**;
  **Weibull(β, η)** with β the shape and η the scale; **Log-normal(μ, σ)** with the μ and σ of
  ln X. They have the same screens as the rest: questions, inverses, table, details, formula.
  Their graphs and first bounds come from quantiles, because a long tail makes the mean and
  the deviation useless for that.
- Limits: α and β of the gamma and the beta from 0.1 to 100,000; the Weibull shape from 0.1 to
  1,000; the log-normal μ from −100 to 100 and σ from 0.001 to 10.
- One implementation each: the gamma is the chi-squared of Statistics with another scale, and
  the beta uses the incomplete beta behind t and F. Weibull and log-normal have closed forms.
- **Multinomial**: two to six outcomes, with the probability of each and how many times it
  comes. The last probability is what the others leave. It gives the probability, the number
  of orders with the probability of one, and the mean count n·p of every outcome. TOOLS adds or
  removes an outcome. Up to 1,000,000 trials.
- Fixed on the way: a bound outside the values X can take (P(X ≤ −3) of an exponential) no
  longer shows a formula that does not hold there, only the result; and the graph of a
  very narrow distribution (density above 1e30) is no longer flat.
- The saved file is version 5 (the multinomial added at the end). Older files are still read.

### Data and random samples (5D)

- TOOLS → **Data and random samples**, for all 15 distributions (not the multinomial). It puts
  a list of Statistics beside the distribution: bars for the list, a curve (or a level per value
  when X is discrete) for the distribution, and n, the mean and s of the list over the mean and
  σ of the distribution. ←→ changes the list; excluded and blank rows do not count.
- Both are drawn in the same units (share of the list ÷ width of the bar, against the density),
  so the heights compare directly. There are about √n bars, from 5 to 20 before rounding the
  width; Statistics uses Sturges' rule, which gives fewer.
- The axis holds the distribution and the list. Values more than three interquartile ranges
  away from both would flatten the rest: they are left out and counted ("76 outside the graph").
  The numbers below always use the whole list.
- TOOLS there offers **Use N(x̄, s)**: the parameters that give the distribution the mean of the
  list (normal, exponential, geometric, Poisson, and p of a binomial with the n on screen).
- **Random sample**: how many values (1 to 1,000), the list and a seed. The same seed gives the
  same values, and it goes up by one after each sample. The first empty list is offered; if the
  chosen one has numbers, the button turns amber and says what will be replaced. The list is the
  same one in Statistics and Regression.
- `StatsSample.*` uses the generator of Statistics (xoshiro128**), Marsaglia and Tsang for the
  gamma (and χ², t, F and beta from it), Hörmann's PTRS for a Poisson of mean 10 or more, and a
  table with binary search for the binomial and the hypergeometric. Normal, uniform and t values
  are rounded to about a thousandth of the spread, and the positive ones to five digits.
- It is a comparison by eye. The tests of fit are in the Tests tab of Statistics.
- Fixed on the way: the axis of a discrete distribution no longer shows 2.5 or 7.5.
- The saved file is version 6 (how many and the seed added at the end). Older files are read.

## Tests

| Check | Result |
|---|---|
| `scripts/validate-probability.py` (mpmath, scipy) | 10,322 comparisons, 0 fail |
| `scripts/test-probability-engine.py` (questions, limits, typed expressions, allocations; each parameter found gives back its probability to 1e-11) | 2,056 + 81 + 2,704 checks, 0 fail |
| `tests/host/probability_sample_checks.cpp` (38 laws with 20,000 values each against their distribution function, Kolmogorov-Smirnov at 0.1 %; 15 extreme laws; run by the previous script) | 137 checks, 0 fail |
| `tests/host/probability_events_checks.cpp` (events, tree and Bayes against counting whole groups; run by the previous script) | 227,330 checks, 0 fail, worst relative error 2.2e-15 |
| `scripts/test-probability-revamp.py` (55 emulator flows; layout and glyph audit at every screenshot; also in CI) | 2,237 checks, 0 fail |
| `scripts/test-stats-core.py` / `validate-stats-core.py` (Statistics) | 1,696 / 3,891, 0 fail |
| `scripts/test-regression-engine.py` / `test-regression-revamp.py` | 104, 0 fail / all pass |
| `scripts/test-filming-regressions.py` | all pass |
| The 240 existing emulator scripts against the base | 237 pixel-identical |

The three that differ are `probability_smoke` and `probability_edit_smoke`, which show the new
app, and `settings_smoke`, where only the build number changes. Five scripts end with an
error code on the base too, and in the same way. Every screenshot of the new app was opened
and looked at, in English and Spanish.

The production firmware builds: flash 6,936,501 B at 5C (+177,932), static RAM 121,800 B (+1,560).
That is 52.9 % of the 12.5 MB application partition.

## Memory

LVGL pool, measured in the emulator with the firmware's fixed 64 KB pool. Its 64-bit objects
take more than on the ESP32-S3, so the device will use less.

| Moment | Old app | New app |
|---|---:|---:|
| Launcher | 38,288 B | 38,288 B |
| Probability open (every screen of the new app: 44,120 to 44,168 B) | 48,016 B | 44,168 B |
| Highest use in the whole session | 50,896 B | 45,872 B |
| Launcher after closing it 1 time | 38,288 B | 38,312 B |
| Launcher after closing it 10 times | 38,288 B | 38,312 B |
| LVGL objects in the app | 26 | 17 |

There is no leak: the use is the same after 1 and after 10 cycles, and so are the timers and
objects. The new app uses less because it draws its panel itself.

Other memory, read from the firmware's symbols: the app object takes 2,272 B of internal heap,
created at boot like every app; the state of the distributions and of the other screens takes
about 4 KB of PSRAM; the static buffers of the graphs are 1,800 B. A sample of 1,000 values uses
8 KB of PSRAM in the list, and up to about 80 KB for a moment while a binomial is drawn. Tables are computed for the visible rows only, so they
need no buffer. The free internal heap and PSRAM of the running device were **not measured**:
the firmware prints them in its `[MEM]` lines.

## Speed

Measured on the development PC (`tests/host/probability_checks.cpp`), worst parameters of
each distribution, in microseconds:

| Distribution | Question | Inverse | Graph |
|---|---:|---:|---:|
| Binomial | 14.4 | 16.7 | 7.2 |
| Geometric | 0.1 | 0.7 | 1.9 |
| Hypergeometric | 23.4 | 29.6 | 17.3 |
| Poisson | 39.1 | 40.3 | 3.8 |
| Negative binomial | 8.5 | 17.7 | 7.4 |
| Uniform | 0.1 | 0.0 | 0.9 |
| Exponential | 0.1 | 0.1 | 1.6 |
| Normal | 0.2 | 0.1 | 2.7 |
| Student t | 4.2 | 135.8 | 23.1 |
| Chi-squared | 9.1 | 219.6 | 5.6 |
| Fisher F | 6.2 | 191.7 | 12.6 |
| Gamma | 12.7 | 405.2 | 3.8 |
| Beta | 0.1 | 132.0 | 1.3 |
| Weibull | 0.9 | 0.1 | 2.3 |
| Log-normal | 0.7 | 0.1 | 1.5 |

**Not measured on the calculator.** It has no double-precision unit, so it will be some
hundreds of times slower. As an estimate only: a question stays under about 25 ms, and the
slowest inverse (χ² or F with 100,000 degrees of freedom) could take about 0.1 s. A sample of
1,000 values took 5 ms at most on the PC, so the slowest laws could take a second or two.

## Not done, and known limits

- Device timing, device memory and the look on the real LCD are pending: they need the owner.
- `probability_smoke.ppm` and `probability_edit_smoke.ppm` show the old app. They were left
  untouched. New candidates need the owner's review.
- A value stored in a variable has full precision until the calculator is switched off. The
  variables file keeps a fraction, so a very small value (below about 1e-9) comes back with
  fewer digits, and below about 1e-19 as 0. That is how the shared file works; it was not
  changed.
- Some older specs in `docs/specs` still mention `ProbEngine`. They are historical.

## Checklist on the calculator (15 minutes at most)

English, 10 digits (the default precision). The same keys run in the emulator as the flow
`device-checklist`. "Back to the list" means BACK until the list with drawings appears.

| # | Keys | Expected |
|---|---|---|
| 1 | Open Probability, choose Normal. EXE, 100 EXE, 15 EXE, 120 EXE | Title N(100, 15); P(X ≤ 120) = **0.9087887803** |
| 2 | ↓ → ← ←, then hold → for a second, then hold ← ; ↑ | The bound moves and the shading follows at once; ↑ returns to the question |
| 3 | → → , 90 EXE, 110 EXE | P(90 ≤ X ≤ 110) = **0.4950149249** |
| 4 | → | P(X = …) = 0, with the density labelled "not a probability" |
| 5 | SHIFT 2, 0.95 EXE; then → → | **124.6728044**; then 70.60054023 and 129.3994598 |
| 6 | ↑ (the tab gets a box), →, →; ↓ ↓ | Table with 100 selected; mean 100, variance 225; formula |
| 7 | TOOLS EXE, 100 EXE, 120 EXE, 0.9 EXE | σ = **15.60608292** |
| 8 | TOOLS EXE | Title N(100, 15.606); result 0.9 |
| 9 | Back to the list, Binomial, EXE, 20 EXE, 0.5 EXE, 6 EXE | P(X ≤ 6) = **0.05765914917** |
| 10 | → →; then → → 12 EXE | P(X = 6) = **0.0369644165**; P(X ≥ 12) = **0.2517223358** |
| 11 | SHIFT 2, 0.95 EXE | k = **14**, reaching 0.9793052673 |
| 12 | BACK BACK ↑, 100 EXE, 0.5 EXE, → → → 55 EXE, TOOLS ↓ EXE | Exact **0.864373488**, normal **0.8643339391** |
| 13 | Back to the list, Geometric, EXE, 0.2 EXE, 3 EXE; → → | **0.488**; P(X = 3) = **0.128** |
| 14 | Back, Hypergeometric, 50 EXE, 5 EXE, 10 EXE, → → 2 EXE | P(X = 2) = **0.2098397176** |
| 15 | Back, Poisson, 4 EXE, 2 EXE | **0.2381033056** |
| 16 | Back, Exponential, 0.5 EXE, 3 EXE | **0.7768698399** |
| 17 | Back, Student t, 9 EXE, SHIFT 2, 0.975 EXE | **2.262157163** |
| 18 | Back, Chi-squared, 4 EXE, SHIFT 2, 0.95 EXE | **9.487729037** |
| 19 | Back, Fisher F, 5 EXE, 5 EXE, 2 EXE | **0.7674886809** |
| 20 | Back, Normal, 0 EXE, 1 EXE, → 6 EXE | P(X ≥ 6) = **9.86587645×10⁻¹⁰** |
| 21 | STO ↓ EXE | Footer: Stored → A |
| 22 | BACK ↓ 0 EXE; then 1 EXE | "It must be greater than 0" beside σ; then it calculates |
| 23 | HOME, open Probability again | Normal is still chosen, with 0 and 1 |
| 24 | Settings, Español, open Probability | Everything in Spanish, no boxes, nothing cut |
| 25 | In the list, left column, ↓ to Events, EXE; then → → | P(A∪B) = **0.6**; P(A\|B) = **0.75**, 0.3 / 0.4 |
| 26 | ↓ ↓ ↓ → → → → | Independent: P(A\|B) = **0.5** |
| 27 | SHIFT 2 | Tree of 3 branches, P(B) = **0.021** |
| 28 | SHIFT 3; → → | P(A₁\|B) = **0.2380952381**; P(A₃\|B) = **0.4761904762** |
| 29 | TOOLS EXE, SHIFT 2, 0.01 EXE 0.95 EXE 0.05 EXE, SHIFT 3 | P(B) = **0.059**; P(A₁\|B) = **0.1610169492** |
| 30 | Back to the list, Normal, 0 EXE, 1 EXE, SHIFT 2, ← | P(\|X\| ≥ x) = 0.05: x = **1.959963985** |
| 31 | Back to the list, Binomial, 20 EXE, 0.5 EXE, SHIFT 2 | k = **14**; P(X ≤ 13) = 0.9423408508 is closer to 0.95 |
| 32 | BACK BACK ↑, 100 EXE, 0.02 EXE, 3 EXE, TOOLS ↓ EXE, ↑ → → | Exact **0.8589615634**, Poisson **0.8571234605**, reliable |
| 33 | ← | Normal without ±0.5: **0.762474738**, not reliable |
| 34 | Back to the list, Exponential, 1 EXE, TOOLS EXE, 2 EXE, 0.9 EXE | λ = **1.151292546** |
| 35 | Back to the list, Events, SHIFT 4, 49 EXE 6 EXE | Combinations = **13983816** |
| 36 | ↓ | Permutations = **10068347520** |
| 37 | Back to the list, Binomial, ↓, 10 SHIFT 8 3 ÷ 2 ^ 10 | p = 10C3/2^10 = **0.1171875** |
| 38 | Back to the list, Normal, 100 EXE, 15 EXE, TOOLS ↓ EXE, 3 EXE, −2 EXE, 65 EXE, 20 EXE | 3X − 2Y: **N(170, 60.20797289)** |
| 39 | TOOLS EXE, 200 EXE | P(X ≤ 200) = **0.6908541396** |
| 40 | Calculation: SHIFT 8, 10 → 3 EXE; then AC, SHIFT 7, 10 → 3 EXE | **120**; **720** |
| 41 | Back to the list, right column, ↓ past Fisher F to Gamma, EXE, 3 EXE, 0.5 EXE, → 10 EXE | P(X ≥ 10) = **0.1246520195** |
| 42 | Back to the list, Weibull, 1.5 EXE, 1000 EXE, SHIFT 2, 0.1 EXE | x = **223.0755256** |
| 43 | Back to the list, Beta, 2 EXE, 3 EXE, 0.5 EXE | **0.6875** |
| 44 | Back to the list, Log-normal, 3 EXE, 0.5 EXE, → 30 EXE | P(X ≥ 30) = **0.2111623207** |
| 45 | Back to the list, ← Multinomial, EXE | **0.135**; 60 orders of 0.00225 |
| 46 | TOOLS EXE three times, then 1/6 EXE 2 EXE five times, 2 EXE | Two of each number with 12 dice: **0.003438285894** |
| 47 | Back to the list, Normal, 100 EXE, 15 EXE, TOOLS ↓ ↓ EXE | The curve of N(100, 15), with the first list that has numbers, or "The lists are empty" |
| 48 | EXE, 200 EXE, ↓ (leave the list offered if it says "empty"), 1 EXE, EXE | The 200 values as bars under the curve: mean **98.9552**, s **15.4859** |
| 49 | TOOLS EXE | The curve moves to that mean and s |
| 50 | EXE ↓ ↓ ↓ | Amber button "Replace …"; BACK leaves the list as it is. Open Statistics: the 200 values are there |

Speed check: with F(100000, 100000), SHIFT 2, ↓ and → is the slowest case. Note whether you see
a delay.
