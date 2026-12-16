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
| 6 | Seeded random lists and sampling, bootstrap interval, permutation test, discrete random variable; closing pass and CI | Python port of the generator + scipy |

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

## 7. Phase 1A results

### 1A-1: Data and Stats tabs

The Data tab draws a 4 × 7 window of the lists (16 LVGL objects on screen,
whatever the amount of data); the Stats tab lists every one-variable summary.
Lists are saved to `/lists.dat` two seconds after the last edit and when the
app closes. The store object itself is built in PSRAM: as a static it took
4.8 KB of internal RAM.

### 1A-2: list names, list menu, formulas, text lists

| Feature | Behaviour |
|---|---|
| List name | UP from row 1 focuses the name. EXE opens the list menu; UP again reaches the tabs. |
| List menu | Rename, fill with a formula, sort ascending / descending, make it a text / number list (only while empty), clear the list, clear all lists. Items that do not apply are grey and skipped. |
| Cell menu (TOOLS) | Exclude / include, insert a blank row, delete the row, and the list menu. |
| Rename | ALPHA letters and digits, up to 8, starting with a letter; a name in use is refused. |
| Text lists | Typing a letter into an empty list makes it a text list; labels (up to 12 characters, 15 per list) are left-aligned. Letters are refused in a list that holds numbers. The Stats tab shows the count and share of each label. |
| Formulas | `src/math/stats/ListFormula.*`: numbers, list names, + − × ÷ ^ ², unary minus, √ ln log exp abs sin cos tan (angle mode), π, e, implicit × (2L1), closing parentheses optional. Row by row: a blank input gives a blank; a result that is not defined there (ln 0, √−1, 1/0) gives a blank and the note says how many; an excluded input value makes the result excluded. Computed once, as a fill, not a live link. |
| Sort | Stable; the exclusion mark moves with its value; blanks go last. A text list sorts by label. |

### Dataset modes and groups (Stats tab, EXE)

| Mode | Fields | What the Stats tab shows |
|---|---|---|
| Values | values list, frequencies (none or a number list), split by (none or a text list) | every summary; with a split, ←→ walk through all groups and each label |
| Classes | From (≥), To (<), frequencies: three different number lists | mean, s, σ, sums, skewness and kurtosis on the class marks; median, quartiles and mode interpolated in their class (`P = L + (p·n − F)/f · w`; `Mo = L + Δ1/(Δ1+Δ2) · w` with densities f/w, so unequal widths work); the modal class; overlapping classes and From ≥ To are named by row |
| Mean, s and n | typed in the panel | σ = s·√((n−1)/n), s², σ², SE = s/√n, Σx = n·x̄, Σx² = (n−1)s² + n·x̄² |

The formula editor works on tokens (a function key adds a function, letters
add a list name), so a list named `LOG` can never be read as the function.

Checks: `python scripts/test-stats-core.py` (132 / 132, including sort, the
formula parser — precedence, unary minus, right-associative powers, implicit ×,
blanks, undefined results, errors — and grouped classes against exact
fractions and scipy on the class marks); emulator flows `statistics_data_flow`,
`statistics_lists_flow` (with LVGL pool probes: 16 objects before and after
filling five lists) and `statistics_modes_flow`.

## 8. Phase 1B results: Regression on the shared lists

Regression no longer keeps its own table. Each of its columns reads one
shared list: by default x (x₁) is L1, y is L2, x₂ is L3 and x₃ is L4. A row is
the same row of every shown list, so numbers typed in Statistics appear in
Regression and the other way round, with nothing to copy.

| What | How |
|---|---|
| Pick a list | UP from row 1 focuses the column head (list name on its left); ←→ pick the column, EXE opens the list picker (rows, "in use", "also x"); text lists are shown but not offered. Focus stays on the head, DOWN returns to the table, UP goes on to the tabs. |
| Remembered | the four lists and the number of x columns are saved in `/regression.dat` (record v2, 12 bytes; v1 still read) |
| Exclude a point | FORMAT on a row marks every shown value of it (struck through); the fit, Model note and Stats note leave it out; Statistics sees the same marks. FORMAT again puts it back. |
| Edit | typing, (−), DEL and AC act on the lists; a row left empty in every shown list is removed from each of them, as before |
| Sort / Clear | TOOLS sorts the shown lists together by x₁ (whole lists, marks kept); Clear empties the shown lists and says which ("Empties L1 and L2 in every app") |
| Longer lists | the fit uses the first 50 rows (engine limit); the Data footer at the last row and a Stats note say so |
| Saving | `/lists.dat` is written 2 s after the last edit and when the app closes |
| Text in a shown list | its cells are faint labels, the fit ignores them, the footer says which list holds text |

Checks: `scripts/test-regression-revamp.py` — the 11 existing flows unchanged
except one more UP to reach the tabs (the column head is on the way), plus the
50 + 1 row case and a new `lists` flow (52 asserts: Regression → Statistics →
Regression both ways, exclusion seen in both apps, the picker, clearing):
382 asserts, 0 failures. Every Model, Graph and Stats screenshot of the
existing flows is pixel-identical to the build before this phase (76 of 76);
the Data screens differ only by the list names and the footer, and the clear
confirmation by its new line.

## 9. Phase 2A results: the Graph tab

A third tab (SHIFT+3) draws the current dataset (the same values, frequencies,
classes and groups as the Stats tab). The chip at the top names the graph;
EXE opens the list of graphs (only those that apply are offered), TOOLS the
options of the shown graph, ←→ trace it item by item (BACK stops).

| Graph | Applies to | Details |
|---|---|---|
| Histogram | numeric lists, classes | Automatic bins: Sturges (⌈log₂ n⌉ + 1), a 1/2/2.5/5 × 10ᵏ width (whole widths for whole data), a start on a multiple of the width. Width and start can be typed (AC returns to Auto); heights as counts or percent; optional frequency polygon. Classes: one bar per class, heights = frequency / width when the widths differ. At most 100 bins. |
| Box plot | numeric lists, classes | Quartiles as on the Stats tab. Outliers by the 1.5 × IQR rule (hollow circles, whiskers to the last value inside the fences) or whiskers to min and max. Classes: quartiles interpolated in the classes. Split by a text list: one box per group (up to 4) on a shared axis. |
| Dot plot | numeric lists | One dot per value, equal values stacked; columns closer than the dot pitch are merged (the trace shows the range); a dot stands for several values when a column would not fit. |
| Bar chart | text lists | One bar per label, in order of appearance; counts or percent. |

Engine: `src/math/stats/StatsPlots` (nice axes and steps, `autoBins`,
`histogram` with a 1e-9 edge tolerance, `boxPlot`, `boxPlotFromClasses`,
`stacks`), with 29 hand-worked checks in `tests/host/stats_core_checks.cpp`
(161 checks in all). Drawn by hand like the tables, from cached items in
PSRAM, recomputed only when the data, dataset or options change.

Checks: new emulator flow `statistics_graph_flow` (78 asserts: automatic and
typed bins, trace text, percent and polygon, box plot with and without an
outlier, both whisker rules, dot plot, two groups, bar chart, Spanish), and a
classes section in `statistics_modes_flow` (density histogram and
interpolated box). Every earlier Statistics and Regression flow still passes
(Regression 382 asserts).

## 10. Phase 2B results: more graphs, groups on one scale

The graph list (EXE on the Graph tab) now shows only the graphs that apply:
six for a numeric list, three for classes, two for a text list.

| Graph | Applies to | Details |
|---|---|---|
| Stem-and-leaf | numeric lists | Values are cut (not rounded) to whole leaf units; stem = units / 10, leaf = last digit. Automatic leaf unit: the smallest power of ten, not finer than the data's own last digit, that needs at most max(5, ⌈2√n⌉) (≤ 20) lines. Stems split in two lines (leaves 0–4, 5–9) when that still fits. Negative values get their own lines (−0, −1, …). TOOLS: leaf unit ×10 / ÷10 with ←→, AC back to Auto. At most 40 lines and 500 leaves; the trace lists the values a line stands for. |
| Ogive | numeric lists, classes | Cumulative frequency (or percent) at each upper edge of the histogram's bins (same width and start options), from 0 at the first edge; with classes, at the class bounds. |
| Normal Q-Q | numeric lists | Every value (every copy, with frequencies) against z = Φ⁻¹((i − 0.375)/(n + 0.25)) (Blom), with the line x = x̄ + s·z and the correlation r of the points (near 1: the data look normal). At most 1000 points. |
| Pie chart | text lists | Slices clockwise from the top in list order, the traced one pulled out; a legend with each share, scrolled to the traced label. |

Groups on one scale: with the dataset split by a text list and "all groups"
shown, the histogram and the dot plot now draw one row per group (up to 4)
like the box plot: the same bins or the same axis for every group, the
histogram's bars on one scale (percent within each group).

Engine: `stemPlot`, `autoLeafUnit` and `normalQQ` in `src/math/stats/StatsPlots`,
with 23 more host checks (184 in all; Q-Q scores and r against
scipy.stats.norm.ppf).

Checks: new emulator flow `statistics_graph2_flow` (67 asserts: automatic and
typed leaf units, the 40-line limit, ogive, Q-Q, groups on one scale, pie
chart), and an ogive of classes in `statistics_modes_flow` (68 asserts). Every
phase 2A graph screenshot is pixel-identical after the drawing code was
reorganised; every earlier Statistics and Regression flow still passes.

## 11. Phase 3A/3B results: normality and equal spread

The descriptive summary already had every value of the feature list (n, mean,
10 % trimmed mean, median, modes, s, σ, s², σ², SE, min, Q1, Q3, max, IQR,
range, Σx, Σx², skewness, kurtosis). Phase 3 adds tests on the Stats tab,
engine in `src/math/stats/StatsTests`:

| Section | Shown when | Contents |
|---|---|---|
| Normality | a numeric list (not classes, not the summary mode) | Shapiro–Wilk W and p (Royston 1995, AS R94, as scipy.stats.shapiro; 3 ≤ n ≤ 5000, values not all equal). Lilliefors D (Kolmogorov–Smirnov against the normal with the sample's mean and s, n ≥ 5) and p by the Dallal–Wilkinson approximation, which only holds up to 0.10: above it the tab says "> 0.10". A note reads the Shapiro–Wilk p at 5 %. |
| Spread across groups | the dataset split by a text list, every group shown | Levene's test centred on the medians (Brown–Forsythe, scipy's default) W and p (F with k − 1, N − k df), Bartlett's T and p (χ² with k − 1 df; needs every group's variance above 0). Groups with fewer than 2 values take no part. A note reads Levene's p at 5 %. |

Frequencies count as copies; above 5000 values the tests are not run.
p-values below 10⁻¹⁰ are shown as "< 1e-10".

Checks: 41 more host checks against scipy (225 in all: six datasets for W,
p, D and p including n = 3, 5, 11, 12, 30, frequencies, equal values, the
5000 cap; Levene and Bartlett for 2 and 3 groups, a one-value group, a
constant group). Emulator flow `statistics_tests_flow` (30 asserts, with a
new `stats-note` assertion for the Stats tab's notes).

## 12. Phase 3C results: two variables

The dataset overlay gets a fifth row in the values mode, "Paired with": any
numeric list of the same store (L1…L20), none by default. A pair is a row
where both lists hold a value and neither is excluded; its weight is the
frequency when a frequency list is set.

| Where | Contents |
|---|---|
| Stats tab, "Two variables" | pairs, Pearson r, r², p (t with n − 2 df; 0 when abs(r) = 1, none below 3 pairs), Spearman ρ (average ranks) and its p by the same t, covariances s_xy (n − 1) and σ_xy (n). A note points to Regression, which fits models to the same lists. With fewer than 2 pairs, or a list that does not vary, r and ρ are not shown and a note says why. |
| Graph tab, "Scatter plot" | listed only when a list is paired; the pairs sorted by x then y, nice axes on both, trace with ←→ through every pair ("L1 = x · L2 = y", with "×w" for frequencies), info line "n = … · r = …", header "x L1 · y L2". |

Engine: `correlate()` in `src/math/stats/StatsTests` (weighted Pearson in
two passes, Spearman on average ranks with weights), 32 more host checks
against scipy.stats pearsonr/spearmanr and numpy cov (257 in all, including
constant lists and two pairs).

Checks: emulator flow `statistics_corr_flow` (36 asserts: overlay, every
value, scatter items and trace, then the same lists in Regression giving 9
points and the same r²; a constant paired list in Spanish and English, whose
note must fit one line). Every earlier Statistics and Regression flow still
passes and the 24 phase 2A–3B screenshots are pixel-identical.

## 13. Phase 4A results: the Tests tab

A fourth tab (SHIFT+4, "Tests" / "Pruebas") holds confidence intervals and
hypothesis tests. Code: `src/apps/StatisticsTestsTab.cpp` (the tab's members of
StatisticsApp), engine `src/math/stats/StatsInference`; the draw helpers both
files use moved verbatim to `src/apps/StatisticsUi.h/.cpp` (every earlier
screenshot is pixel-identical outside the tab strip, which gained the tab).

| Group | Tests | Inputs |
|---|---|---|
| Means | 1-sample z, 1-sample t, 2-sample z, 2-sample t (Welch or pooled), paired t | lists (with optional frequencies) or typed x̄, s, n; σ for z; H₀ μ (paired: μd, d = L1 − L2 on rows with both values) |
| Proportions | 1-proportion z, 2-proportion z | x and n typed; H₀ p₀ (one sample) |
| Variances | χ² variance, 2-sample F | lists or typed s, n; H₀ σ (χ²) |

Every test also takes H₁ (≠, <, >; also ←→ on the result) and α (default
0.05). Conventions:

- The interval matches the alternative (two-sided for ≠, a lower bound for >,
  an upper bound for <), as scipy's `confidence_interval()` for the same
  alternative, so it always agrees with the test.
- One proportion: the test's standard error uses p₀, the interval the sample
  proportion (Wald). Two proportions: the test pools, the interval does not.
- χ² and F two-sided p: twice the smaller tail. The χ² interval is for σ² and
  also shown for σ; the F interval is for σ₁²/σ₂².

Screens: EXE opens the test list (grouped, scrollable), choosing a test opens
its inputs (TOOLS reopens them). The result has the test and p in its head,
then the statistic's distribution under H₀ with the p-value shaded, the
critical values at α dashed and the statistic as a solid line (an arrow at the
edge when it is off the axis), then H₀/H₁, statistic, df, p, the decision at α,
the interval (estimate, SE, margin, bounds) and the sample(s) used, with the
rows left out. A missing or impossible input gives one line saying why.

Checks: 190 more host checks against scipy (447 in all: every test, every
alternative, intervals, critical values, invalid inputs). Emulator flow
`statistics_tests4a_flow` (133 asserts: all nine tests from lists and typed
numbers, the three alternatives, α, every error, Spanish).

Phase 4B (section 14) added the count tests;
(4C) one- and two-way ANOVA with Tukey and Bonferroni.

## 14. Phase 4B results: count tests

A fourth group in the test list, "Counts" / "Recuentos":

| Test | Table from | Result |
|---|---|---|
| χ² goodness of fit | observed: a numeric list (one count per row) or a text list (its labels are counted); expected: equal, or a numeric list scaled to the total (for a text list, row k for label k); optional names from a text list | χ², df = k − 1, p, decision |
| χ² independence, χ² homogeneity | two text lists (one observation per row, optional frequencies), count lists (one list per column, the lists from First to Last column), or a typed 2 × 2 | χ², df = (r − 1)(c − 1), p, decision |
| Fisher exact | the same three sources; the table must be 2 × 2 | odds ratio, p, decision |

Conventions:

- χ² tests are right-tailed (no H₁ row; ←→ do nothing). No continuity
  correction (scipy `chi2_contingency(correction=False)`). Independence and
  homogeneity compute the same statistic; they differ in H₀ and in how the
  exam names them.
- Fisher's two-sided p sums the tables no more likely than the observed one
  (relative tolerance 1e-7, as scipy); < and > are the hypergeometric tails.
  The odds ratio is ad/bc (∞ when bc = 0 < ad, undefined for 0/0). No curve.
- From text lists, labels that no row uses are left out of the table. From
  count lists, a row that is blank in every list is skipped, one blank cell is
  an error; a row with an excluded cell is left out. At most 400 cells.
- Counts must be whole numbers, 0 or more; expected values above 0.

Result: after the decision, a warning when expected counts are below 5 (and,
for a 2 × 2 table, a pointer to Fisher), then the table: total n and one line
per cell (the first 30) with observed O, expected E and (O − E)²/E in three
right-aligned columns ("A · T", "Row 3 · L6", "Row 1 · column 2").

Checks: 132 more host checks against scipy (579 in all: `chisquare` with
equal and scaled expected counts, `chi2_contingency` on four tables, every
expected count, `fisher_exact` on six tables with the three alternatives,
invalid inputs). Emulator flow `statistics_tests4b_flow` (140 asserts: the
three goodness-of-fit sources, a 3 × 2 table from text lists and from count
lists, homogeneity, Fisher typed with its three alternatives, every new error,
Spanish). `statistics_tests4a_flow` walks past the new tests in the list.

Phase 4C (section 15) added ANOVA.

## 15. Phase 4C results: ANOVA

A fifth group in the test list, "ANOVA". Engine: `src/math/stats/StatsAnova`.

| Test | Data | Result |
|---|---|---|
| One-way ANOVA | values + a text list of group labels, or one list per group (First list … Last list, up to 20) | F, df₁, df₂, p, decision; the ANOVA table (SS, df, MS, F, p); n, mean and s per group; comparisons |
| Two-way ANOVA | values + two text lists (factor A, factor B), a balanced design | the ANOVA table with A, B, A × B (when every cell holds 2 values or more), error and total; a decision per term; n, mean and s per cell |

Conventions:

- Comparisons after a one-way ANOVA (field "Comparisons"): Tukey's HSD
  (Tukey–Kramer for unequal n, as scipy's `tukey_hsd`) or Bonferroni (t with
  the pooled error, p × m capped at 1, intervals at α/(2m)); up to 10 groups.
  Each pair shows the difference, the simultaneous interval and the adjusted
  p; p below α is drawn in the accent colour. A group of one value is allowed.
- The studentized range distribution is computed from its definition:
  W(t) = P(range of k normals ≤ t) as a 96-term Chebyshev series on [0, 13]
  (built once per k), integrated against the density of S = √(χ²_df/df) with
  16-point Gauss–Legendre between quantiles of S and the points where q·S
  crosses 1 … 12; the mass where W = 1 is added exactly. Against scipy's
  `studentized_range`: CDF within 1e-12, quantiles within 1e-13.
- Two-way ANOVA needs the same number of values in every pair of levels
  (balanced: the sequential and partial sums of squares agree). With one value
  per cell there is no interaction term; the error is the residual. Labels no
  row uses are left out.
- F is right-tailed (no H₁ row; ←→ do nothing). Two-way has no curve and no p
  in the head (one p per term).

Result tables are drawn as CELLS lines with 3 (groups, cells, count tables),
4 (comparisons) or 5 (ANOVA) right-aligned columns; numbers keep a few pixels
apart, and a number that does not fit even at 3 digits is shown as 1.86e−4.

Checks: 228 more host checks (807 in all: one-way ANOVA on four datasets
against `f_oneway`, Tukey against `tukey_hsd` / `studentized_range`,
Bonferroni by the formula, the studentized range CDF / SF / quantile, two
balanced two-way designs cross-checked by least squares, invalid inputs).
Emulator flow `statistics_tests4c_flow` (120 asserts: one-way from labels and
from lists, Tukey, Bonferroni, none, two-way with interaction, every new
error, Spanish). The 4A and 4B flows walk past the new tests in the list.

Next (5): non-parametric tests (sign, Wilcoxon signed-rank, Mann–Whitney,
Kruskal–Wallis) and power / sample size.

## 16. Phase 5A results: non-parametric tests

A fifth group in the test list, **Non-parametric**, with four tests. The
engine is `src/math/stats/StatsNonParam.h/.cpp` (pure C++, host-checked).

- **Sign test** and **Wilcoxon signed-rank**: one list against an H₀ median
  (frequencies optional), or two paired lists (d = L1 − L2 on each row with
  both values, against an H₀ median of d, default 0). Values equal to the H₀
  median are left out and counted. Results: S+ and S− (sign), W+ and W−
  (Wilcoxon), p, the decision, how p was found, n, the left-out count and the
  sample median.
- **Mann–Whitney U**: two independent lists (frequencies optional). U₁, U₂,
  p, both samples' n and median.
- **Kruskal–Wallis H**: the same group sources as one-way ANOVA (values with
  a text list of groups, or one list per group). H, df, p, a note when a group
  has fewer than 5 values, and a table of n, median and mean rank per group.
  Right-tailed: no H₁ row.
- p follows scipy's default ("auto") choice, so the numbers match scipy:
  - sign: binomial, p = ½ (exact);
  - Wilcoxon: exact when nothing is tied or 0 and n ≤ 50; with ties or zeros
    and n ≤ 13, all 2ⁿ sign patterns are counted (scipy's permutation test,
    deterministic at that size); otherwise the normal approximation with the
    tie correction and no continuity correction;
  - Mann–Whitney: exact when a sample has at most 8 values and nothing is
    tied; otherwise normal with the tie and continuity corrections. One
    difference: the exact table is only built while n₁·n₂ ≤ 2000 (on the
    device it costs about (n₁n₂)²/2 additions), so 8 values against more than
    250 use the normal approximation where scipy counts exactly;
  - Kruskal–Wallis: χ² with k − 1 df, tie-corrected.
- The curve is drawn only when p comes from an approximation (normal z for
  Wilcoxon and Mann–Whitney, χ² for Kruskal–Wallis); an exact p has no curve.
  The z shown is oriented like W+ / U₁, so its shaded tail is the p-value.
- At most 5000 values (frequencies counted).
- `collectGroups()` now gathers the one-way groups for both ANOVA and
  Kruskal–Wallis.

Checks: 225 more host checks (1032 in all) against scipy 1.17 (`binomtest`,
`wilcoxon`, `mannwhitneyu`, `kruskal`) on every method and tail, plus invalid
inputs. Emulator flow `statistics_tests5a_flow` (228 asserts: every test,
method and tail, paired and one-list data, both Kruskal–Wallis sources, a
single group, Spanish). The 4A–4C flows walk past the new tests.

Next (5B): power and sample size.

## 17. Phase 5B results: power and sample size

A sixth group in the test list, **Power and sample size**, for the 1-sample
(or paired) t, the 2-sample pooled t, and the 1- and 2-proportion z tests
(the two-sample ones with n in each group). The engine is
`src/math/stats/StatsPower.h/.cpp`.

- **Solve for** power, sample size or the effect; the other inputs are typed
  (t: difference δ and SD σ; proportions: p₀ and the true p, or p₁ and p₂),
  with H₁ and α. The solved field is not shown among the inputs, and its value
  sits in the head.
- t uses the noncentral t: λ = (δ/σ)·√n (df n − 1) or (δ/σ)·√(n/2)
  (df 2n − 2); two-sided power counts both rejection tails. The noncentral t
  CDF integrates Φ(t·s − λ) against the density of S = √(χ²/df), on the same
  Gauss–Legendre / quantile breakpoints as the studentized range (now shared
  in `StatsQuadrature.h`). Against scipy's `nct`: within 1e-11 absolute.
- Proportions use the normal approximation without continuity correction
  (H₀ SE √(p₀q₀/n), true SE √(pq/n); two samples: √(2p̄q̄/n) and
  √((p₁q₁ + p₂q₂)/n)).
- Sample size is the smallest whole n with power ≥ the target (a normal-theory
  guess, then gallop and bisect), up to 10 000 000. The effect is solved by
  Illinois regula falsi: δ (negative for H₁ <), the true p (above p₀, or below
  for H₁ <), or p₂ (below p₁ for H₁ >, above for H₁ <; two-sided: away from ½).
  The textbook checks hold: d = 0.5, α = 0.05 two-sided, power 0.8 → n = 34
  (1 sample) and 64 per group (2 samples).
- The curve is power against n (from the smallest n to about 2.2 × this n),
  with a dashed line at the power reached and a solid line at n.
- Errors: n not whole (t: 2 or more), 1 − β outside (α, 1), a proportion
  outside (0, 1), no difference to detect, an effect pointing away from H₁
  (sample size), more than 10 000 000 needed, no effect reaching the power.

Checks: 500 more host checks (1532 in all): the noncentral t on a grid against
`nct`, power on 13 designs × 3 tails × 2 α, sample size against a brute-force
search, the effect against `brentq`, invalid inputs. Emulator flow
`statistics_power5b_flow` (128 asserts: all four designs, the three solve
modes, tails, every error, Spanish). The 4A–5A flows walk past the new
entries.

## 18. Phase 6 results: simulation, resampling, random variables, closing pass

- **Random lists** (list menu → "Fill with random values", item 3 of 8):
  whole numbers from a to b, uniform between a and b, normal (μ, σ), binomial
  (n ≤ 1000, p), or a sample of another list with or without replacement.
  Up to 1000 values; uniform and normal round to 0–6 decimals. Every fill takes
  a seed (0 … 4294967295) and raises it by 1 afterwards, so the same seed
  gives the same list on every calculator and in the emulator.
- **Generator** (`StatsRandom`): xoshiro128** seeded through splitmix32;
  uniform from 53 random bits; whole numbers by rejection (no modulo bias);
  normal by the Marsaglia polar method, one value per call; binomial as a sum
  of Bernoulli trials; sampling by a partial Fisher–Yates on 16-bit indices.
  Buffers are PSRAM vectors.
- **Random variable** (4th dataset mode): outcomes X and probabilities P(X) in
  two lists. Stats gives the count, ΣP, E(X), median (smallest x with
  F ≥ ½), the most likely x, Var(X), σ, E(X²), min and max. ΣP within 0.01 of
  1 is accepted and normalized, with a note when it is not exactly 1; further
  off, a negative p or a p above 1 stops with a message. Graph draws the
  distribution as bars at each outcome; the trace reads P(X = x) and
  P(X ≤ x).
- **Resampling** (Tests, new group): a bootstrap percentile interval for the
  mean, median or SD (B from 10 to 10 000, NumPy's linear percentile, SE with
  ddof 1, bias = mean of the resamples − estimate), and a permutation test for
  two means (p = (hits + 1)/(B + 1), two-sided counts |d| ≥ |observed|). Both
  draw the histogram of the resampled statistic with the interval or the
  extreme bars shaded. B × n is capped at 2 000 000 so that the device stays
  responsive.

Closing pass: the method note is one line; the statistic label on the
resampling and test curves keeps clear of the scrollbar. CI runs the engine
host checks before the emulator build and every `statistics_*` /
`regression_*` flow after it (assert-only, no goldens, with
`NUMOS_UI_BOUNDS`).

Checks: 164 more host checks (1696 in all) against an independent Python port
of the generator and scipy (bootstrap and permutation statistics on the same
draws, the random-variable moments, every invalid input). Emulator flow
`statistics_sim6_flow` (212 asserts: the five fill kinds and their errors,
the random variable and its bad-ΣP path, bootstrap for the three statistics,
permutation with two tails, Spanish). The list-menu and test-list flows walk
past the new entries.
