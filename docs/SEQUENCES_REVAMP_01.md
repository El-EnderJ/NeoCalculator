# SEQUENCES-REVAMP-01

Branch `sequences-revamp-01`, 2026-12-25. Phases 1 (engine) and 2 (Define, Table, Graph) are done.
Phase 3 (Study) has not been started. Speed and memory were measured on the calculator.

## Base

The branch starts at `5923ef3`, the tip of `probability-revamp-01`. It contains Statistics
(`3e7db64`), Regression (`305dd02`), Matrices (`8f7b97f`), the ∫ key (`a2e7e5c`), the Σ key
(`6657a0b`), the single-app partition (`0c3690a`) and Probability.

| Commit | What |
|---|---|
| `9574293` | Engine, host checks and validation |
| `ba0cbb9` | Shared: the words of a definition by cases can be set by the app that shows it |
| `7a97704` | The new app |
| `b1ed13e` | Smoke scripts, engine checks and flows in CI |
| `bf7c6b3`, `c1a58ea`, `2a76222` | Cobweb drawing fixes, the device checklist as a flow |
| `bff9e29` | Giac: the integer remainder never divides by zero (IREM-01) |
| `8cc03d9` | Terms that Calculation cannot compute at once are not compared with it |
| `ffb3f04` | The X key writes x, not n, in the variable of an integral |
| `4f339f2`, `3541389`, `55d3af7` | A call to Calculation stops after 2 s, safely, and there is only one between two keys |
| `9c0056c` | The rules of `CALC_INTEGERS_01.md` for binomial, lcm and large numbers |
| `f12228f` | "computing…" in the footer, and the keypad is read during a slow term |

## What was wrong

`SequencesApp::recompute()` searched the text for patterns with `strstr` and `sscanf`. Reproduced
before writing anything:

| Typed | Shown | Right |
|---|---|---|
| 2^n | 2, 2, 2, 2 | 1, 2, 4, 8 |
| 3n − 2 | 0, 3, 6, 9 | −2, 1, 4, 7 |
| n^3 | 0, 0, 0, 0 | 0, 1, 8, 27 |

There were no recursions, sums or graph. The file was replaced completely.

## Engine

`src/math/seq/`, no LVGL.

- **Expressions.** They are typed in the same editor as Calculation. `SeqProgram` reads the tree
  through `inputrow::visit`, the contract Calculation uses for precedence, signs and implicit
  products, so there is no second parser. What has a native operation runs natively; what does not
  (an integral, a derivative, …) is sent to Calculation for each term. When the app is idle it
  compares up to three terms with Calculation. If one differed, that sequence would use
  Calculation from then on and the log would say so. The keys wait for a call to Calculation, so
  only terms that are cheap and have small numbers are compared (`Engine::quick`).
- **Time limit.** `LongTask` (it was `GiacTimeLimit`; since RESPONSIVE-CORE-01 all the applications
  share it, see `docs/RESPONSIVE_CORE_01.md`) stops a call after 2 s: `operator new` looks at the clock and
  throws. The term is then "it takes too much work", and after three such calls the definition is
  not tried again until it is edited. Giac is rebuilt after a stopped call, because it does not
  restore its modes. What does not allocate through C++ (one product of very
  large numbers) still runs to its end. Giac's own `ctrl_c` flag was tried first and is not safe: part
  of Giac answers it with an error value that its matrix code reads as a number, and it crashed
  once in 17 runs of the test.
- **While a slow term is computed** the footer says "computing…    the keys answer after each term".
  The keypad needs several scans to accept a press, and it was not scanned during a call to
  Calculation, so a short press was lost. Now it has a task of its own (RESPONSIVE-CORE-01), and the
  key is obeyed as soon as the term ends. AC and BACK stop the term.
- **Exact numbers** use the big integers already in the firmware (libtommath). Decimals typed by
  the user are exact fractions: 1.5 is 3/2.
- **Recursions** read index n of every sequence, so a coupled system uses the old values by
  construction.
- **Links.** Any index is allowed: uₙ₊₁ − uₙ, u(2n), S_u(n). Circular definitions are found
  before computing, and the message names the sequences involved.
- **Cases.** Up to four, each with a comparison (also a chain, 5 ≤ n < 10), "is even", "is odd" or
  "otherwise". Even and odd test the term in a recursion and n in an explicit rule.
- **Undefined** is a value with a reason: divides by 0, not a real number, no case applies, it uses
  a term without value… Terms and sums that depend on it are undefined too.
- **Work in slices.** A request is queued and a timer advances it a few milliseconds at a time.
  Any key goes first. Terms are kept, so moving through the table never starts again.

### NodePiecewise

It can be drawn, but not typed or evaluated. Making it editable would have needed large changes in
the shared editor. Instead, each case has its own two fields in the editor of the app, and
the card draws the result with `NodePiecewise`. The only shared change is `vpam::g_caseWords`: the
words "if" and "otherwise" can be set, so they can be translated. Their defaults are the old ones.

### Limits

| What | Limit | Past it |
|---|---|---|
| Exact numerator and denominator | 1,000 bits (about 301 digits) | decimals; the table says from which n |
| Size of a decimal | about 1.8e308 | "too large" |
| First index | 0 to 1,000,000 | not accepted |
| Index of an explicit term | 1,000,000,000 | undefined, "beyond the last index computed" |
| Recursions and sums | 100,000 steps from the first index | the same |
| Work for one term | 400,000 units | undefined, "it takes too much work" |
| One call to Calculation | 2 s, three times per definition | the same |
| Memory for all the terms | 3 MB of PSRAM, 384 KB of it for long fractions | old terms are dropped and computed again when needed |

Sequences are real. Where Calculation would give a complex number the term is "not a real number",
also with complex results on.

## Validation

`scripts/validate-sequences.py` compares the engine with an independent implementation (Python's
Fraction, and mpmath with 50 digits). Exact results must be identical; decimals must agree to 1e-12.

| Group | Cases | Checks | PASS | FAIL |
|---|---:|---:|---:|---:|
| Explicit | 54 | 236 | 236 | 0 |
| Recursive | 17 | 68 | 68 | 0 |
| Linked | 12 | 45 | 45 | 0 |
| Coupled | 5 | 36 | 36 | 0 |
| By cases | 14 | 183 | 183 | 0 |
| Sums | 7 | 30 | 30 | 0 |
| Undefined terms | 13 | 41 | 41 | 0 |
| Large n | 8 | 18 | 18 | 0 |
| Messages | 15 | 15 | 15 | 0 |
| Random expressions | 60 | 360 | 360 | 0 |
| Native against Calculation | 144 | 1,008 | 1,008 | 0 |
| **Total** | **349** | **2,040** | **2,040** | **0** |

It includes every anchor value of the request: u(10) = −173051/1024, F(100) =
354224848179261915075, 2047/1024, 355, the coupled system (r(2) = 212.1388, x(2) = 20.42624) and
Collatz from 27 (111 steps, maximum 9232).

## The app

Same visual language as Statistics and Probability. ↑ from the first line reaches the tabs, ←→
changes tab, ↓ or EXE goes back in. SHIFT + 1 to 3 is a shortcut outside a formula. The fourth tab,
Study, will appear with Phase 3; an empty tab would only be a dead end.

| Screen | What it does | Keys |
|---|---|---|
| Define | One card for each of u, v, w: formula, first index, initial terms and first values | EXE edit, FORMAT hide or show, TOOLS more |
| Editor | Type, number of cases, formula and condition of each case, first n, initial terms | ←→ type and cases, ↑↓ field, BACK or EXE done |
| Table | n and each shown sequence | digits: go to n; FORMAT fraction or decimal; EXE full value; STO store; TOOLS columns |
| Sum | Sum from a to b | ←→ sequence, STO |
| Send | A column to a list of Statistics and Regression | ←→ change, EXE |
| Graph | Terms against n, cobweb or phase plot | ←→ n, ↑↓ sequence, + − zoom, AC fit, digits: go to n |

In a formula: X inserts n, SHIFT + 1, 2, 3 insert what the footer shows (for example uₙ, vₙ, Sᵤ(n)),
ALPHA + 7, 8, 9 are U, V, W, and VAR opens all the terms, other indices included.

Decisions that are not obvious:

- Rule, cases and initial terms are kept side by side. Changing the type only changes which are
  used, so nothing typed is lost.
- "otherwise" stays the last case when cases are added or removed.
- A rule that cannot be computed yet can be left; its card says what is missing.
- Ready-made sequences, clearing, storing over a variable and sending to a list with numbers ask
  first.
- If one sequence looks flat next to another, or next to its own sums, the graph says so and AC
  fits the chosen one.
- The cobweb needs a first order rule without n or other sequences; otherwise the screen says
  which condition fails. A rule with "is even" or "is odd" has values only at whole numbers, so
  y = f(x) is drawn as dots.
- While an initial term is changed with the arrows the window does not move, so the change can be
  seen. EXE keeps the value and BACK restores the old one.
- A to F and Ans are read when the app opens and when a text changes.
- After SHIFT + ↑ or ↓ (page) SHIFT stays on, as in the rest of the calculator.
- Everything is saved in `/sequences.dat` with a checksum. A damaged file is ignored.

Code outside the app: BACK routing in `SystemApp.cpp`, the case words in `MathAST` and
`MathRenderer`, and emulator-only hooks in `NativeHal.cpp` (`assert_sequences`).

## Tests

| Check | Result |
|---|---|
| `scripts/validate-sequences.py` | 2,040 checks, 0 fail |
| `tests/host/sequences_checks.cpp` (engine without Calculation: limits, cancelling, memory) | 200 checks, 0 fail |
| `tests/host/sequences_model_checks.cpp` (saved file, 20,000 damaged files) | 1,631 checks, 0 fail |
| `tests/host/sequences_limit_checks.cpp` (1,621 calls stopped at different allocations; later results do not change) | 116 checks, 0 fail |
| `scripts/test-sequences-revamp.py` (27 emulator flows; layout and glyph audit at every screenshot) | 613 checks, 0 fail |
| The 241 emulator scripts against the base | 237 pixel-identical |

`scripts/test-sequences-engine.py` runs all but the last two. All of it is in the CI file, which has not
run on GitHub yet because the branch has not been pushed; its steps pass on Windows. Every screenshot was opened and looked at, in
English and Spanish.

The four scripts that differ are the two of Sequences (the new app) and two of Settings, where only
the build number changes. Five scripts end with an error code on the base too, in the same way.

The suites of the apps that use the shared drawing code were run on the new build and on the base.
Pass: calculation-input, calculation-brackets, calculation-breaking, calculation-results-breaking,
grapher-template-previews, math-notation, math-notation-glyphs, math-readability-guard,
math-spacing, math-spacing-apps, math-engine-phase, stix-math-kern, plus-minus,
periodic-results-ui, system-locales, tutor-ui, tutor-composition-ui,
tutor-composition-host, filming-regressions, matrices-rebuild, regression-revamp,
probability-revamp, stats-core, regression-engine and probability-engine.

Also pass, run as they expect: calculus-rebuild with its default 50 cycles, and
calculation-format, calculation-format-presentation and calculation-viewport with the binary that
`scripts/build-calculation-observer.py` makes (with a normal emulator they fail at the start).

Three suites failed in the same way on the base and on `main` (`36973b3`), and pass now:
`test-toolbox` and `test-stretchy-parens` were outdated tests (`960a9f0`), and
`test-equations-rebuild` found a real defect, the answer to G = 0 with unknown x (`a68d72a`).

## Firmware, memory and speed

| | Base | Now | Difference |
|---|---:|---:|---:|
| Flash | 6,955,389 B | 7,144,353 B (54.5 %) | +188,964 B |
| Static RAM | 122,400 B | 122,496 B | +96 B |

### Memory on the calculator

| Moment | LVGL used | LVGL peak | Free internal heap | Free PSRAM |
|---|---:|---:|---:|---:|
| Launcher | 20,540 B | 22,608 B | 140,736 B | 8,204,615 B |
| Define, no sequences | 25,368 B | 26,896 B | 140,536 B | 8,197,239 B |
| Define, three sequences | 25,448 B | 26,896 B | 140,224 B | 8,178,603 B |
| Table | 25,420 B | 27,004 B | 140,224 B | 8,177,979 B |
| Table with 16 columns, full value | 25,420 B | 27,004 B | 138,944 B | 8,039,647 B |
| Graph of terms, cobweb | 25,420 B | 27,004 B | 138,944 B | 8,039,035 B |
| Phase plot | 25,420 B | 27,004 B | 138,944 B | 8,069,903 B |
| Launcher, closed once | 20,540 B | 27,004 B | 140,224 B | 8,192,379 B |
| Launcher, closed 10 times | 20,540 B | 27,004 B | 140,224 B | 8,192,403 B |

There is no leak. The pool has 61,196 usable bytes. The internal heap never went below 128,924 B,
its largest block was always 98,292 B, and the stack kept at least 49,212 B free.

Old app against new, in the emulator with the firmware's fixed 64 KB pool (its objects are larger
than on the ESP32-S3): with Sequences open 47,904 to 47,920 B before and 46,216 to 46,568 B now;
highest use 49,592 B before and 48,016 B now.

### Speed on the calculator

From the key to the last pixel, in ms, median and worst of 10. The first drawing is complete unless
the third column says otherwise.

| Action | First drawing | Complete |
|---|---:|---:|
| Open the app with three sequences | 122 / 125 | 900 / 903 |
| Define to Table, first rows | 69 / 69 | |
| Table, one row down | 69 / 75 | |
| Table, one page down | 95 / 162 | |
| Table, go to n = 100 to 1,000 | 110 / 147 | 376 / 774 |
| Table with 16 columns, one row | 75 / 85 | |
| Open the graph of terms | 91 / 97 | |
| Open the cobweb | 92 / 92 | |
| One cobweb step | 90 / 91 | |
| Open the phase plot | 116 / 116 | |
| Next point: terms, phase | 90 / 90, 111 / 113 | |
| Change the initial term: graph of terms | 116 / 116 | |
| Change the initial term: cobweb | 99 / 99 | 607 / 609 |

Slow formulas, with 10 keys pressed while the terms were computed:

| Formula | All the terms | A key waits (median / worst) |
|---|---:|---:|
| Sum of k!, k = 1 to 10^n | 58 s | 375 / 379 ms |
| 9^(9^n) | 0.1 s | 92 / 95 ms |
| Integral of x^2, 0 to n | 0.2 s | 95 / 219 ms |
| Integral of sin(x^2), 0 to n | about 0.9 s per term | 0.5 / 1.2 s |
| Sum of 99 integrals | about 2 s per term | 2.0 / 2.2 s |
| Integral of sin(x^4), 0 to 100 | no value: stopped after 8.2 s | up to 2.5 s |

BACK pressed for only 80 ms in the middle of a term is obeyed when that term ends: after 1.75 s
(three times) with the sum of 99 integrals, and after 0.8 and 2.3 s with the integral of sin(x^2).
With nothing to compute it takes 25 ms.

Without the time limit the last one held the keys for 85 s per term, 508 s in total. Calculation has
no such limit: the same integral is not stopped there.

## Giac problems found

- `irem(a, 0)`, for example `irem(7, 0)`, divided by zero and stopped the processor, and large
  remainders were wrong. Patched in its own commit (`bff9e29`, IREM-01 in `NUMOS_CHANGES.md`).
- `binomial(n, k)` with a negative n gave 2^32 − 1 or never ended (`binomial(−1, −1)`), and it took
  minutes when k is close to a large n (`binomial(1000000, 999999)`). Calculation now handles these
  before Giac (`CALC_INTEGERS_01.md`) and Sequences follows the same rules: a negative argument has
  no value. Not patched in Giac.
- `sum(k, k)` gives a result with a division by 0 (already known). Sums here do not use Giac's `sum`.

## Not done, and known limits

- Phase 3: threshold, band, rounding check, behaviour, closed formula, steps, find the rule, series
  tests, and the capability flag for them.
- The two goldens of Sequences (`sequences_smoke`, `sequences_edit_smoke`) show the old app and
  were not re-blessed: they need the owner's review.
- At most four cases, and three sequences.
- A key is obeyed when the term in progress ends: about 2 s with the slowest formulas that have a
  value, and up to 2.5 s with those that are stopped.
- A derivative with respect to n has no value, because n is a number in each term: diff(n^2, n) is
  undefined.

## Checklist for the calculator

Language English, starting with no sequences (TOOLS, ↑, EXE, EXE on each card clears it). X is the
key that writes n, − is the subtraction key. Steps 1 to 15 follow each other. The flow `checklist`
types the same keys in the emulator, except the power-off of step 15.

### The 15 most important steps

| # | Keys | Expected |
|---:|---|---|
| 1 | Open Sequences. EXE ↓ ↓ 2 ^ X EXE | Card u: uₙ = 2ⁿ and 1, 2, 4, 8, … |
| 2 | ↓ EXE ↓ ↓ 3 X − 2 ↓ 1 EXE | Card v: 3n − 2, from n = 1, and 1, 4, 7, … |
| 3 | ↓ EXE ↓ ↓ X ^ 3 EXE | Card w: 0, 1, 8, 27, … |
| 4 | SHIFT 2, then 1 0 EXE | Table on n = 10: 1024, 28, 1000 |
| 5 | BACK ↑ ↑ TOOLS ↓ EXE ↓ ↓ EXE, then EXE | It asks before replacing u. Then uₙ₊₁ = 1.5uₙ − 2, u₀ = 1, and 1, −1/2, … |
| 6 | SHIFT 2 EXE, then BACK | u₁₀ = −173051/1024 as a large fraction, ≈ −168.995117188 |
| 7 | BACK ↓ TOOLS ↓ EXE ↓ ↓ ↓ EXE EXE. SHIFT 2, 1 0 0 EXE → EXE | v₁₀₀ = 354224848179261915075, 21 digits |
| 8 | BACK BACK ↓ TOOLS ↓ EXE ↓ ↓ ↓ ↓ EXE EXE | Card w by cases, with "is even" and "is odd": 6, 3, 10, 5, 16, 8, 4, 2, 1, … |
| 9 | EXE ↑ ↑ → ← BACK | The type changes and comes back; formula, cases and w₀ are still there |
| 10 | ↑ ↑ FORMAT ↓ FORMAT, SHIFT 3 | u and v hidden; the graph shows only w, on n = 100 |
| 11 | BACK ↑ ↑ FORMAT EXE AC 2 . 5 SHIFT 1 ( 1 − SHIFT 1 ) ↓ ↓ AC 0 . 2 EXE | Card u: 1/5, 2/5, 3/5, 3/5, … |
| 12 | SHIFT 3 TOOLS ↓ EXE, 0 EXE → → | Cobweb of u: one step for each →; it ends where the curve crosses y = x |
| 13 | TOOLS ↑ ↑ EXE → → →, then BACK | u₀ goes to 0.23 and the drawing follows; BACK restores 0.2 |
| 14 | BACK ↓ EXE ↑ ↑ ← ← ↓ ↓ AC 1 ÷ X ↓ 0 EXE | v starts with "—" (1 ÷ 0 has no value, never 0), then 1, 1/2, 1/3, … |
| 15 | EXE AC 9 ^ 9 ^ X EXE. Then switch off, on, and open Sequences | It answers at once: 9, 387420489, ≈1.97×10⁷⁷, —. After switching on, the three cards are the same |

### Optional

| # | Keys | Expected |
|---:|---|---|
| 16 | Table, TOOLS EXE ↓ EXE ↓ EXE ↓ EXE BACK | Columns S(n), Δ, Δ² and ratio for each sequence; → moves through them |
| 17 | Table, TOOLS ↑ ↑ ↑ ↑ EXE 1 0 EXE | Rows every 10 |
| 18 | Table, FORMAT | Fractions become decimals and back |
| 19 | u explicit (1 ÷ 2) ^ X. Table, TOOLS ↑ ↑ ↑ EXE, ↓ ↓ 1 0 | Sum from 0 to 10 = 2047/1024 |
| 20 | Table, TOOLS ↑ ↑ EXE, choose column, rows and list, EXE. Open Statistics | The values are in that list. Doing it again asks before replacing |
| 21 | Table, STO, choose Ans or a letter, EXE | The value is there in Calculation; a letter with a value asks first |
| 22 | u and v of first order: u = SHIFT 1 ( 1.05 − 0.001 SHIFT 2 ), u₀ = 200; v = SHIFT 1 ( 0.97 + 0.0002 SHIFT 2 ), v₀ = 20 | u₁ = 206, v₁ = 20.2; u₂ = 212.1388, v₂ = 20.42624 |
| 23 | With 22: SHIFT 3 TOOLS ↓ ↓ EXE, → several times; ↓ | Phase plot of v against u; ↓ swaps the axes |
| 24 | Graph of 2ⁿ and sin(n) together | It says that one looks flat; AC fits only the chosen one |
| 25 | Write u with v, and v with u, both explicit | A message in plain words: no way to start |
| 26 | Ready-made "by cases", SHIFT 3 TOOLS ↓ EXE → → → → | Cobweb with dots at whole numbers |
| 27 | Settings, language Spanish, all the screens | Everything translated, nothing cut |
| 28 | BACK from every screen | One step back each time, nothing lost |
