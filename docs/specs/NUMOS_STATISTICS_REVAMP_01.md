# STATISTICS-REVAMP-01: Statistics app rebuild and shared lists

Status: in progress (branch `statistics-revamp-01`, based on `combined-2026-12-15`).
Owner decisions (2026-12-15):

- Only the Statistics app is rebuilt now. Probability stays as it is.
- Statistics, Regression (and later Probability and Sequences) share their data:
  switching apps never asks the user to type the data again.
- Regression keeps the regression models. Statistics adds scatter, correlation
  and covariance and hands the same lists to Regression.
- UI in English by default, fully translated to Spanish when Settings > Language
  is Spanish (Spain or Latin America).
- No keypad remaps (layout frozen until January 2027).

## 1. Shared lists (`src/data/ListStore`)

One store owns every data column the data apps use, like the numbered lists of
other graphing calculators.

| Item | Rule |
|---|---|
| Lists | `L1`…`L20`; each can be renamed (up to 8 characters). |
| Rows | Up to 1000 per list. Storage grows on demand in PSRAM. |
| Kinds | Numeric (double) or categorical (label per cell, up to 15 labels per list, 12 characters each). |
| Blank cells | Stored as "no value". Every analysis skips a row with a blank in any list it uses; the screen says how many rows were skipped. Never a dimension error. |
| Muted rows | Per list and row. A muted row stays visible (struck through) and is excluded from every analysis that uses that list, in every app, until it is unmuted. |
| Change tracking | A revision number per list and one for the store. Apps cache results by revision, so a change made in one app is seen by the others. |
| Persistence | `/lists.dat` in LittleFS, versioned, written atomically (temp file + rename) when an app closes and after edits settle. A missing or corrupt file starts empty, never crashes. |

Apps bind roles to lists instead of owning data:

- Statistics: a dataset is `values` + optional `frequencies` + optional `groups` (categorical).
- Regression: `x` (or `x1..x3`) + `y`. Its current private arrays move to the store (phase 1B), keeping today's behaviour and tests.

## 2. Statistics app structure

Four tabs, opened with SHIFT+1..4 as in Regression:

1. **Data**: the list editor and the dataset definition (which lists, which input mode).
2. **Graph**: the plot chosen for the dataset.
3. **Stats**: every summary number, shape, normality and spread checks.
4. **Tests**: confidence intervals and hypothesis tests, with a shaded distribution curve.

Input modes for a dataset: raw values; value + frequency; grouped classes
(lower bound, upper bound, frequency); summary only (x̄, s, n) for textbook
problems.

### Tables are drawn, not built from widgets

A table with one LVGL object per cell exhausts the LVGL pool. The data table is
drawn in the panel's draw event, and only the rows and columns on screen are
drawn (plus nothing else): scrolling changes which rows are drawn, never
creates or deletes objects. Rules that keep it from looking broken:

- fixed row height and column widths from the font metrics, never from text length;
- every cell text is fitted (fewer digits, then exponent, then ellipsis) inside its cell with padding; nothing overflows into a neighbour;
- grid lines, header and row numbers are pixel-aligned and drawn last;
- horizontal scrolling moves by whole columns; the header and row numbers stay fixed;
- the focused cell is always fully visible.

## 3. Language

Each app keeps a string table (`enum` + English and Spanish text) and reads the
current locale when it draws, so changing the language in Settings takes effect
when the app is opened next. Numbers keep `.` as the decimal separator in both
languages (the calculator's math notation).

## 4. Numerical engine (`src/math/stats/`)

Pure C++ with no LVGL or Arduino dependency, so it compiles on the PC and is
checked there against numpy, scipy and statsmodels, as the regression engine
was. Conventions are fixed and documented in the code:

| Topic | Convention |
|---|---|
| Quartiles | Median of the lower and upper halves, excluding the median when n is odd (the rule most graphing calculators and textbooks use). |
| Frequencies | Whole numbers ≥ 0. |
| Skewness, kurtosis | Sample-adjusted G1 and excess G2 (as `scipy.stats.skew/kurtosis` with `bias=False`). |
| Trimmed mean | Cuts ⌊n·p⌋ values from each end (as `scipy.stats.trim_mean`); default p = 10 %. |
| Distributions | Normal, t, χ², F: pdf, cdf, upper tail and inverse, accurate in the tails. |

## 5. Phases

| Phase | Content | Check |
|---|---|---|
| 0 | ListStore, descriptive engine, continuous distributions, design doc | host tests + scipy |
| 1A | Data tab: drawn list editor, datasets, input modes, blanks, mute, categorical lists, column formulas | emulator flows, pool probe, screenshots |
| 1B | Regression reads and writes the shared lists | Regression flows unchanged |
| 2 | Graphs: histogram / frequency polygon, box plots (standard, modified), dot, stem-and-leaf, ogive, normal Q-Q, bar and pie, scatter, up to 4 groups overlaid | screenshots |
| 3 | Stats tab: all summaries, shape, Shapiro-Wilk, Lilliefors (KS), Levene, Bartlett, correlation (Pearson, Spearman), covariance | scipy / statsmodels |
| 4 | Tests: z and t (1, 2 samples, pooled, Welch, paired), proportions (1, 2), variance (χ², F), χ² goodness of fit, independence, homogeneity, Fisher exact, one- and two-way ANOVA, Tukey HSD, Bonferroni, shaded curves | scipy / statsmodels |
| 5 | Sign, Wilcoxon signed-rank, Mann-Whitney U, Kruskal-Wallis; power and sample size | scipy / statsmodels |

Every phase: Spanish strings, emulator flows with asserts, the LVGL pool probe,
a device run, and no golden re-blessed without the owner's review.

## 6. Phase 0 results

Code: `src/data/ListStore.*` (store, file format v1), `src/data/ListStoreFile.*`
(LittleFS glue), `src/math/stats/StatsDescriptive.*`, `src/math/stats/StatsDistributions.*`.

| Check | Command | Result |
|---|---|---|
| Host checks (ListStore behaviour and file format, summaries, textbook distribution values) | `python scripts/test-stats-core.py` | 77 / 77 |
| Deep validation (needs numpy, scipy, mpmath) | `python scripts/validate-stats-core.py --out DIR` | 3891 / 3891 comparisons |

References in the deep validation:

- Distributions: mpmath at 40 digits. Quantiles are mpmath roots found by
  bisection in ln|x| on the smaller tail. scipy was the first reference, but it is
  wrong deep in some tails (F isf at q = 1e-12 is off by 2e-5, and it returns
  inf below that), so it is no longer trusted there.
- Summaries: exact rational arithmetic on the stored doubles; mpmath only for
  the final square roots.

Tolerances (relative):

| Quantity | Tolerance | Why |
|---|---|---|
| pdf, cdf, upper tail | 1e-12 | double-precision special functions |
| t cdf and upper tail, df ≥ 1e4 | 1e-11 | the continued fraction for I_x(df/2, ½) sits at the edge of its convergence region; measured worst 7e-12 at df = 1e5, below 10 displayed digits |
| quantiles | 1e-11 | root to about 4 ulp |
| summaries | 1e-12 (skewness, kurtosis 1e-10) | compensated sums |

Engine changes the validation forced:

- Quantiles are solved by Newton's method in u = ln x, inside a bracket. Before,
  bisection in x stalled near 2e-91 for tiny lower-tail probabilities.
- Densities and tail prefactors use Stirling's error term, Loader's `bd0`, and
  the TOMS 708 `brcomp` form for x^a y^b / B(a, b). Before, differences of
  `lgamma` values of size 1e5 cost up to 4e-11 at df = 1e5.
- The ln x of an argument near 1 is taken as `log1p` of its complement.
- The t distribution never forms t². Before, t² overflowed at |t| ≈ 1.3e154
  and capped the quantiles; df = 1, p = 1e-300 now gives −3.2e299 as it should.
- Moments are centred on a data value before the mean is subtracted. Before,
  with 1e9 + N(0, 1) data, the skewness was off by 6e-7.
