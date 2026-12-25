# RESPONSIVE-CORE-01 — never lose a key, never freeze, answer first

## What was wrong

- `loop()` read the keypad, and calculations run in `loop()` too. A short press
  (80 ms) during a calculation was not received.
- Nothing could stop Giac, except a private time limit in Sequences. A long
  calculation was a frozen calculator.
- The rules for integers and the size limits (`docs/CALC_INTEGERS_01.md`) were
  only in Calculation. `2^1000000` froze Equations, Calculus and NeoLanguage, and
  `binomial(-1,-1)` froze Equations and Calculus.
- Equations explained the solution before showing it. The steps cost 5 to 25
  times more than the answer.
- With real numbers, `1/0`, `tan(90°)` and `ln(0)` gave an infinity.

## Keys

`Keyboard` has its own FreeRTOS task: core 0, priority 3, 3 KB of internal stack.
It scans the 5 × 10 matrix every 5 ms, removes the bounces and puts the events in
a queue of 256. `loop()`, on core 1, takes them out. Every operation on the
scanner is inside a critical section, because both cores use it.

| Subject | Decision |
|---|---|
| Pins shared with the display | None on the production board: rows, columns and the display bus are different GPIOs, so the two cores never write the same one. `digitalWrite` uses the set and clear registers, which are atomic |
| Bounces | The same integrator as before: 4 equal samples, about 20 ms |
| Repetition | Not while there are events in the queue, nor during a calculation, so a held arrow does not run on after a slow screen |
| Long press | The time is taken when the contact closes, not when the application reads it |
| SHIFT and ALPHA | Resolved in order when the application takes the event, never by the task. The SHIFT of a "SHIFT AC" that cancels is dropped with it |
| Full queue | A release never remains alone without its press, and the other way round. The number of lost events is counted (`overflowCount`) |

HOME is not lost either: what was pressed after it stays in the queue.

## Stopping a calculation

`src/math/LongTask.h` is the only mechanism, for all the applications.
Sequences uses it too: `GiacTimeLimit` no longer exists.

    if (!ui::busynotice::calculate([&] { result = engine.solve(...); })) return;

During the work:

- **AC or BACK** stops it, and the screen says "Stopped". In work that nobody
  waits for, such as a redraw of Grapher, the key also does its normal work.
- **EXE again** is ignored. Any other key waits in its order. An EXE with other
  keys before it is a normal key: it belongs to what was typed.
- **After 0.3 s** a strip at the bottom says "Calculating…  AC cancels". It goes
  straight to the panel and LVGL draws nothing, because the objects of the
  application may be half changed.

`operator new` is where it stops: it looks at the state and throws. Giac's flag
`ctrl_c` is not used, because its matrix code reads the error value as a number
(`docs/SEQUENCES_REVAMP_01.md`). An exception needs an owner for every block of
memory, and Giac had many temporary ones in plain pointers. 18 of its files were
changed for this, without changing any operation (`lib/giac/NUMOS_CHANGES.md`).
After a stop, the engine starts again with a new context and the variables are
assigned again.

### What cannot be stopped at once

| Where | How long |
|---|---|
| One product or division of two very large integers (libtommath uses no C++ memory) | The size limits keep the numbers of a direct expression under 2,000 digits, where one product takes milliseconds. Intermediate values of an algorithm can be larger |
| Reading the text of an expression, and starting the engine again after a stop | Milliseconds |
| Drawing one page of the steps of Equations | A few short calls to Giac for each page |
| Matrices, Probability, Statistics, Regression | They do not use Giac. No key is lost, but AC does not stop them; none of their calculations takes long |
| Web version | It has one thread: the browser delivers no key during a calculation. The size limits do apply |

A variable that was created through the serial port and not from the calculator
does not survive a stop.

## Integers and limits

The layer of `GiacIntegers` is now inside `GiacEngine`, before every evaluation,
solution, derivative, integral, transformation, series and compilation for a
plot. The words are in one place, `src/math/EngineMessages.h`. Grapher says
"numbers too large" in its list of expressions. The left side of an assignment is
not checked, because it is a name and not a value.

## Equations

The answer is shown first. The steps are calculated when TOOLBOX opens them, once
for each solution, and can be cancelled: the answer stays.

On the PC (64-bit, real numbers), in milliseconds:

| Case | Solve | Explain |
|---|---|---|
| x² − 5x + 6 = 0 | 0.25 | 2.95 |
| 2 × 2 system | 0.21 | 4.0 |
| 3 × 3 system | 0.38 | 9.3 |

The times on the calculator are still to be measured.

## Results without a real value

In Calculation, `1/0`, `-1/0`, `tan(90°)`, `ln(0)`, and any expression that
contains one of them, show "Not defined" and the reason. Ans keeps its value. It
does not apply inside a limit, an integral, a sum, a product or a derivative, nor
when the user writes ∞ or i, so `lim`, improper integrals and `1/∞` give the same
as before. A finite number that is too large for a decimal, such as `10.0^400`,
says "Result too large".

Checks that expected an infinity:

| Check | Before | Now | Reason |
|---|---|---|---|
| `calc_error_div_by_zero` | `1/0`: ∞, without an error | not defined, division by zero | The new rule |
| `calc_semantic_giac_infinity_undef` | `1/0`: ∞. `0/0`: "undef" | both not defined, division by zero | The new rule, and the reason |
| Giac host harness, `b01-eval-one-over-zero` and `b01-eval-zero-over-zero` | ∞ and "undefined" drawn as results | not defined, division by zero | The new rule |
| `math-tex-parity-product-native.py` | left out "no error" for the two scripts above | only for `calc_semantic_giac_free_symbol` | They no longer ask for "no error" |
| Candidate `calc_structured_infinity` | picture of `1/0` as ∞ | `calc_division_by_zero` | It had no accepted picture |

The infinities of limits and integrals are checked in
`tests/host/real_value_checks.cpp`.

## Tests

- `scripts/test-long-task.py`: stops 19 kinds of calculation at many points of
  each, and checks that no memory is lost and that the next result is right.
- `scripts/test-responsive-core.py`: the keys, the notice, the cancellation and
  the limits in each application, in the emulator.
- `scripts/test-real-values.py`: the results without a real value.
- `tests/host/run_production_keypad_tests.py`: the scanner and its queue.

The first three are in the CI.

## Not done

- A stop for Matrices, Probability, Statistics and Regression.
- A stop in the web version. It needs the engine in another thread.
- Faster steps in Equations: they cost the same as before, but only when somebody
  opens them.

## Seen and not changed

- Three small defects of Giac, listed in `lib/giac/NUMOS_CHANGES.md`: a value
  that `simplify` reads after it may have been freed, and two leaks.
