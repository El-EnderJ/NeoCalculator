# MATRICES-APP-REBUILD-01

Implementation candidate, 2026-12-13, branch `matrices-ui-01` (local, not pushed).
**No push, no golden promotion.** Every emulator screenshot listed here was opened and
inspected. At the owner's request, the baseline and candidate firmware were each flashed to
the owner's NeoCalculator and driven over the USB serial bridge to measure memory. The
visual acceptance on the LCD is the checklist at the end.

## Baseline and preservation

Immediate source: `main` at `36973b3`. The user's checkout (`main`, only the untracked
`Claude outputs/` folder) was not touched: no stash, reset, branch switch or history
rewrite. Work happened in the worktree `C:/numos-wt/matrices-ui-01`. A second detached
worktree `C:/numos-wt/mx-baseline` built the unchanged firmware and the baseline emulator
probes.

The unchanged Matrices app was not compiled into `emulator_pc` at all: it did not open in
the emulator. Commit `6e74731` adds it to the emulator source filter and wires it in
`NativeHal.cpp` (launcher id 9, teardown, script name `matrices`), plus two opt-in,
read-only probes: a UI bounds walk (`NUMOS_UI_BOUNDS=1`, one `UI_BOUNDS|...` line per LVGL
object at each screenshot, including missing glyphs through the font's fallback chain) and
`pool_probe TAG`. The baseline was captured with exactly this wiring and the old app.

Evidence lives under `out/matrices-rebuild/` (git-ignored): `baseline/` (12 scenarios,
PPM/PNG, logs, `bounds-report.json`, `contact.png`), `candidate/` (33 screenshots, logs,
`summary.json`, contact sheets), `engine-baseline.txt`, `launcher/`, `perf/`.

## Reproduced defects versus source concerns

Baseline bounds walk per scenario (overlaps between text objects / objects outside
320×240 / glyphs missing from the label's font):

| Baseline scenario | Overlaps | Off screen | Missing glyphs |
|---|---:|---:|---:|
| manager | 6 | 1 | 11 |
| editor 2×2 / editing a cell | 1 | 1 | 14 |
| editor 3×3 | 2 | 1 | 14 |
| editor 5×5, long values | 3 | 2 | 14 |
| result A+B / A⁻¹ | 1 | 0 | 0 |
| result det | 0 | 0 | 2 |
| each error (singular, A×B size, det non-square) | 7 | 1 | 6 |

| Evidence | Finding |
|---|---|
| Every baseline screenshot + walk | Prose drawn in `stix_math_18`, which has no space glyph: a box at every space ("Edit MatA", footers, "det = 5", "Singular Matrix"). |
| Manager walk | `LV_SYMBOL_LEFT/RIGHT/UP/DOWN` (U+F053/F054/F077/F078) drawn with STIX: four tofu boxes in the hint. |
| Manager, editor, picking captures | Footers ran off the right edge (to x=385, 528 and 367). "MatA" overlapped "2×2" inside its button; section titles overlapped buttons. |
| Error captures | The error label overlapped the stale "Select second matrix (A/B/C) then EXE" hint. Error texts were generic ("Dimension Error", "Not Square"). |
| Editing a cell | The typed text wrapped inside its table cell (">12" / ".5_"). |
| 5×5 with long values | Cells wrapped ("123." / "5", "9.877e+06"); the table extended to y=429, under the footer and off screen. |
| Result captures | Title "Result" did not name the operation; negative numbers used a hyphen; values formatted with `%.4g`. |
| BACK from the editor | Left the whole app to the launcher. |
| Engine host test, baseline (`--baseline`) | 37 pass / 4 fail: a decimal singular 3×3 gave det ≠ 0; a ×10⁶-scaled singular matrix was "invertible"; a tiny but regular matrix (10⁻¹³·I) was refused; overflow was returned as a valid result. |
| Source only (not separately captured) | Adding a row/column zeroed it even if it had held values earlier in the session; singularity used two different absolute thresholds (det and pivot) that could disagree. |

## Design decisions and why

**Fonts.** Prose uses the shared Montserrat UI fonts (`lv_font_montserrat_12/14` → Spanish
`montserrat_es_*`), the same as Equations/Calculus. Montserrat has no "×", so the app makes
struct copies of those fonts whose last fallback is `stix_math_12` (already linked by the
renderer). The accepted glyphs are untouched and no font file changes. All mathematics
(matrices, `A × B =`, `det(A) =`, `A⁻¹ =`, `Bᵀ =`, scientific notation) goes through
`MathCanvas`, so brackets, minus signs and superscripts are real typeset glyphs. No
`LV_SYMBOL_*` is used.

**Four views on one screen.** The header, title, body and footer objects are created once per
app session. Each view rebuilds only the body.

- *Home*: cards A, B and C, each with its name, size and a small typeset preview (script size,
  or scriptscript when that does not fit), or "not set". Below them are six operations: Add,
  Subtract, Multiply, Determinant, Inverse and Transpose. Transpose was trivial, because
  the engine already had the data. Arrows move on a 3×3 grid.
- *Pick* (guided flow): "Add: first matrix?" and then "Add: second matrix?". The formula
  `□ + □` fills in as you choose. The focus starts on the operand used last time.
- *Editor*: the title reads "Matrix A  3×3". The grid is typeset with real brackets. The
  current cell has a purple box. Digits replace the value; EXE confirms and moves on row by
  row (it stays on the last cell); DEL erases one character (on a confirmed value it starts
  editing that value); AC clears; (-) or − toggles the sign; BACK cancels the entry.
- *Result*: the typeset title sits in the title band and the result is centred below it.
  It scrolls when too large; `scrollBounded` keeps it from ever leaving the screen. STO opens
  "Store in A / B / C" and the footer confirms "Stored in C.".

**Size change.** TOOLS opens a "Rows / Columns" picker on the editor. TOOLS is a labelled key
that the footer names; F1–F4 can only be reached via SHIFT+digit and nothing shows them.
UP/DOWN or the digits 1–5 set the focused field, LEFT/RIGHT switch fields, EXE keeps the new
size and BACK restores the old one. The grid resizes live behind the panel.
`MatrixEngine::Matrix` always stores 5×5, so values outside the current size are kept: shrink
and grow again in the same session and they come back unchanged (tested).

**BACK is always exactly one step.** Typing → value restored. Size picker → size restored.
Store chooser → result. Result → the last operand choice. Pick step 2 → step 1. Pick step 1
→ Home (operation still focused). Editor → Home (that card focused). Home → launcher.
`SystemApp` and the emulator route BACK to `MatricesApp::navigateBack()`, as Calculation and
Equations already do. HOME (MODE) still leaves directly. Data is never discarded: matrices
persist across views and across leaving and re-entering the app.

**Numbers.** One rule, the Calculation app's notation:
- Integers below 10¹⁰ are shown in full, never "-0".
- Results show 6 significant digits; editor entries show 10, so anything a 13-character
  entry can hold reads back exactly as typed.
- Exponents use `numos::powerOfTenFormat` (`1.23457 × 10⁶`); negatives use a typeset minus.
- In results, rounding noise below 10⁻¹² of the largest entry becomes 0. An inverse never
  shows `1.4 × 10⁻¹⁷` where the exact value is 0.

Long values never wrap. A matrix wider or taller than the body scrolls: in the editor the view
follows the focused cell; in results the arrows scroll and the footer then shows
"Arrows Scroll". Scrolling is bounded.

**Errors** are short sentences that name the sizes. They are built from the engine's new
status codes, not by matching text:
- "A is 2×3, B is 2×2. Columns of A must equal rows of B."
- "A is 2×3, B is 2×2. Both must be the same size to add."
- "A is 2×3. Only a square matrix has a determinant." (or "… can have an inverse.")
- "C is singular (det = 0). No inverse."
- "A is empty. Open A and enter its values first."
- "The result is too large to show."

**Engine fixes** (`d672f67`). The engine now has one relative singularity test: |det| ≤ 10⁻¹²
× the Hadamard bound (the product of the row norms) means det is exactly +0. The inverse
refuses exactly those matrices, so det = 0 ⇔ "no inverse". Non-finite results are refused.
Every operation validates sizes. New `Status` codes and `transpose()` were added. The old
error strings are kept.

**Renderer (opt-in, `14d3d2a`).** `MathCanvas::setHighlightBox` draws the focus box (and the
typing caret) behind a node and keeps it in view the way the caret is kept in view.
`NodeMatrix::setCellSpacingMu` widens the cell gaps, so "1 2 3" never reads as "123". Both
default to off. 41 of the 42 existing emulator candidate screens are byte-identical between
`main` and this branch. The 42nd, `settings_smoke`, differs only in the build-identity text
(`36973b3` vs `d672f67-dirty`). The same two scripts fail on both binaries.

**Visual language.** It follows Equations/Calculus: the shared status bar; the title at y=29 in
Montserrat 14; content at (6,54) 308×166; one footer line at y=224 in `tutorFont10`, using the
"KEY Action   KEY Action" style. The accent is the launcher's Matrices purple (#7B1FA2).
Focus is shown by a 2 px purple border on a light-purple fill; the focused cell has a #E1BEE7
box. There is no decoration.

## Memory and performance

**LVGL pool on the device (ESP32-S3, production firmware, 64 KB builtin pool).**
Measured with the firmware's existing MT-01 probe (`[MEM] … lvgl=<used%>/<high-water%>`,
printed at app enter/exit and every 5 s). Both firmwares were flashed and driven with the
same kind of key sequences over the serial bridge (`out/matrices-rebuild/device/`,
`seq-*.txt` → `*-device.log`). The launcher stays alive under every app.

| View (device) | Baseline | Candidate |
|---|---:|---:|
| Launcher only | 34% | 34% |
| Matrices Home | 51% | 48% |
| Editor (3×3 / 5×5) | 51–52% | 39% |
| Result (A+B, 5×5 inverse, 5×5 A×A) | 52% | 40% |
| **High-water** for the whole session | **53%** (≈34.7 KB) | **50%** (≈32.8 KB) |
| After exit (×5 baseline, ×10 candidate) | 34%, internal heap stable | 34%, internal heap 143,176 B and PSRAM 8,224,007 B identical every cycle |

The candidate leaves ≈32 KB of the pool free at its peak. No crash, assert, watchdog reset
or stall happened in either run; the heartbeat kept its 5 s cadence throughout, including the
5×5 inverse and 5×5 A×A.

**Fixed-pool host builds** (64-bit host: objects are about twice their ESP32 size, so this
is the stricter test). `-DLV_MEM_SIZE` with the builtin allocator; everything else is
unchanged:

| Host, fixed pool | Baseline | Candidate |
|---|---|---|
| 64 KB | **aborts** with LVGL OOM on opening Matrices (`lv_array.c:177`) | all four flows pass; high-water 53,120 of 57,480 usable B; Home 51,672 B (≈4.2 KB free), editor 43,304 B, result ≈43,720 B |
| 96 KB | high-water 56,048 B; 44 live objects in every view | identical to 64 KB (high-water 53,120 B) |

Live objects per view (candidate): Home 38, Pick 27, editor 15, result 16, panels +7/+8.
The baseline kept 44 objects for its whole session. The candidate rebuilds only the body
per view; a digit key does not allocate (the typed number is updated in place). EXE
allocates one cell node.

**Static memory** (production `numos-esp32-s3-wroom-1u-n16r8`):

| | Baseline `36973b3` | Candidate | Delta |
|---|---:|---:|---:|
| Flash used | 6,321,101 B (96.5%) | 6,329,165 B (96.6%) | +8,064 B |
| Static RAM | 119,720 B | 119,968 B | +248 B |

The +248 B of RAM are the four small font copies with the STIX fallback. Flash headroom
remains ≈224 KB.

**Time per key.** The emulator command `time_key` (emulator only) presses one key and then
forces a full LVGL refresh:

| Host, per key | Baseline | Candidate |
|---|---:|---:|
| Digit / DEL / sign in the editor | 0.01–0.04 ms + 0.25–0.34 ms redraw | ≈0.1 ms + ≈0.5 ms redraw |
| Arrow on Home / editor | ≈0.1 ms + ≈0.3–0.5 ms | ≈0.1 ms + ≈0.55–1.1 ms |
| Open editor / size picker | 0.1 ms + 0.3 ms | 0.2–0.34 ms + 0.6–0.7 ms |
| 5×5 inverse or A×B (compute + view + redraw) | — | ≤1.9 ms + ≤2.3 ms |

Device estimate: the ESP32-S3 (240 MHz, software rendering) is roughly 10–20× slower
than this host core, which gives ≈5–25 ms of CPU per key, or ≈45 ms in the worst case
(5×5). The SPI flush is on top of that: a full 320×240 frame at 40 MHz is ≈31 ms, and most
keys redraw only part of the screen. That is well under the ≈100 ms at which a delay
becomes noticeable. The time per key was not measured directly on the device: the serial
bridge cannot observe when a redraw completes.

## Test evidence

**Host engine** (`python scripts/test-matrix-engine.py`): 54/54 pass. The baseline engine
(`--baseline`) gives 37 pass / 4 fail (listed above). The tests cover add/sub at 2×2, 3×3,
2×3 and 5×5; mul including 2×3·3×2 = [[58,64],[139,154]]; det at 1×1 through 5×5 (=5, 49,
30, 720, Hilbert-5 = 1/266716800000); inverses with known answers and residual checks
(3×3, 4×4, Hilbert-5); singular detection, including decimal and ×10⁶-scaled matrices;
tiny-but-regular and badly scaled diagonal matrices; a size mismatch for each operation;
overflow; "never −0"; and the det = 0 ⇔ refused-inverse consistency.

**Emulator flows** (`python scripts/test-matrices-rebuild.py --bin <program.exe> --png`): four
flows, 448 assertions, all passing. Every step asserts the app state
(view, focus, cells, result values, error kind and exact message). Every screenshot is walked:
**0 text overlaps, 0 objects off screen and 0 missing glyphs on all 33 screens.**

- *main*: edit A and B (3×3); A+B, A−B, A×B, det(A)=1, A⁻¹ = [[−24,18,5],[20,−15,−4],[−5,4,1]]
  stored into C; det(B)=49; Bᵀ.
- *errors*: empty operand; inverse of singular C; det(C)=0; A×B with 2×3·2×2; A+B size
  mismatch; det of a 2×3; B×A (2×2·2×3) is valid.
- *long*: a 5×5 with long negative decimals (−123.456789, −98765.4321, −0.000123456,
  1234567.891, −88.8888888); editor follow-scroll; det; 5×5 inverse scrolled to its bounds;
  A×A.
- *back*: BACK from every step listed above; typing cancel; DEL editing; size revert;
  shrink/grow retention; AC; the physical (-) key; leaving to the launcher and re-entering with
  data kept.

Screenshots (`out/matrices-rebuild/candidate/`, each opened and inspected): 01 home empty ·
02 new 2×2 editor · 03 size picker · 04 typing a cell · 05/06 A and B 3×3 · 07 home with
previews · 08/09 pick first/second · 10–12 A+B, A−B, A×B · 13 det(A) · 14 pick (unary) ·
15 A⁻¹ · 16 store chooser · 17 "Stored in C." · 18 Bᵀ · 19 home with C stored · 20–24 the
five errors · 25 5×5 editor · 25b home with 5×5 preview · 26 5×5 editor scrolled to the last
column · 27 det 5×5 · 28–30 5×5 inverse (start, scrolled, scroll end) · 31 A×A 5×5 ·
32 DEL editing.

**Launcher**: in the emulator, Matrices opens from its launcher card (DOWN ×3, EXE), and BACK
on its Home returns to the launcher (`out/matrices-rebuild/launcher/`).

**Regression**: `scripts/generate-emulator-candidates.py` was run on `main` and on this branch.
The result is 41/42 byte-identical, and `settings_smoke` differs only in the build-identity
text. `calc_structured_infinity` (exit 4) and `math_results_undefined_unevaluated` (exit 3)
fail identically on `main`, so they are pre-existing. No golden was modified, promoted or
re-blessed.

**Firmware**: production `numos-esp32-s3-wroom-1u-n16r8` builds (sizes above). The
candidate was flashed to the owner's device over USB (COM9) and is running on it. The final
serial session left the device on Matrices Home with A (5×5), B (3×3) and C (A⁻¹ 3×3)
set. Device memory logs: `out/matrices-rebuild/device/`.

**Published emulator**: `scripts/publish-emulator-windows.ps1` installed this build at
`C:\.piobuild\numOS\emulator_pc\program.exe` (the previous one is kept as
`previous-program.exe`). The usual `scripts/run-emulator-windows.ps1` launches it, and a
replay through that launcher opens Matrices from its card and returns with BACK.

## What was not done, and why

- Exact/fraction arithmetic and any new operation beyond the six listed: out of scope.
- No new fonts. Matrix text is STIX 18, the largest size the renderer links. Bigger
  digits would need the font pipeline, which this task must not touch.
- A 5×5 with long values does not fit 308 px at full size. It scrolls (bounded), with the
  focused cell kept in view; nothing is truncated.
- Matrices persist for the power-on session only (as before); they are not saved to flash.
- On the device, memory and stability were measured over serial, but nobody has looked at
  the LCD. Readability at 50 cm, the response to physical keys and the exact on-screen
  values are for the checklist below. The time per key on the device is an estimate.
- The new emulator flows are not added to CI here. The runner writes candidates only; a human
  decides whether to adopt any of them as goldens.

## On-device acceptance checklist (about 10 minutes)

Use a fresh boot. "→" means "expect". Every screen must show no boxes or tofu, no
overlapping text, and a footer fully visible on one line.

1. **Open.** From the launcher, select the purple **Matrices** card and press EXE →
   "Edit a matrix or choose an operation"; cards A, B and C each show "2×2" and "not set"; six
   operations; footer "Arrows Move   EXE Open   HOME Exit". A is focused (purple border).
2. **Enter A = [[2,1],[1,3]].** EXE → "Matrix A   2×2", zeros, top-left cell highlighted.
   Type `2` EXE `1` EXE `1` EXE `3` EXE → the grid shows 2 1 / 1 3. BACK → Home; card A shows
   a small bracketed preview.
3. **det(A).** DOWN DOWN (Determinant) → EXE → "Determinant: which matrix?" with A focused →
   EXE → title `det(A) =`, value **5**.
4. **Inverse.** EXE (back to Home) → RIGHT (Inverse) → EXE → EXE → `A⁻¹ =`
   **[[0.6, −0.2], [−0.2, 0.4]]** with real brackets and minus signs.
5. **Store.** STO → panel "Store in  A 2×2 | B 2×2 | C empty", C pre-selected → EXE →
   footer starts "Stored in C." → EXE → Home: card C shows a 2×2 preview.
6. **Enter B = [[1,2,3],[0,1,4],[5,6,0]].** UP UP (card B) → EXE → TOOLS → panel
   "Rows 2 | Columns 2" → `3` → RIGHT → `3` → EXE → "Matrix B   3×3". Type
   `1` EXE `2` EXE `3` EXE `0` EXE `1` EXE `4` EXE `5` EXE `6` EXE `0` EXE → BACK.
7. **det(B).** DOWN DOWN LEFT (Determinant) → EXE → RIGHT (B) → EXE → **1**.
8. **B⁻¹.** EXE → RIGHT (Inverse) → EXE → EXE (B is pre-selected) →
   **[[−24, 18, 5], [20, −15, −4], [−5, 4, 1]]**.
9. **Incompatible A×B.** EXE → UP RIGHT (Multiply) → EXE → LEFT (A) → EXE → EXE (B) →
   pink box "A is 2×2, B is 3×3. Columns of A must equal rows of B." Then BACK →
   "Multiply: second matrix?", BACK → "first matrix?", BACK → Home.
10. **Singular.** UP LEFT LEFT (card A) → EXE → type `1` EXE `2` EXE `2` EXE `4` EXE →
    BACK → DOWN DOWN RIGHT (Inverse) → EXE → EXE → "A is singular (det = 0). No inverse."
    → EXE → LEFT (Determinant) → EXE → EXE → **0** (not −0).
11. **Typing keys.** EXE (Home) → UP UP RIGHT (card B) → EXE → in the first cell type `1` `2` `.` `5` → the cell shows
    12.5 in a white box with a caret → DEL → 12. → (-) → −12. → BACK → the cell is 1 again.
    AC → the cell becomes 0; type `1` EXE to put it back.
12. **Size keeps values.** Still in B: TOOLS `2` RIGHT `2` EXE → 2×2; TOOLS `3` RIGHT `3`
    EXE → 3×3 with 5 6 0 back in the last row. TOOLS → UP → BACK → size unchanged.
13. **Long values.** BACK → RIGHT (card C) → EXE → TOOLS `5` RIGHT `5` EXE → type `-` `1` `2` `3` `.` `4` `5`
    `6` `7` `8` `9` EXE, then fill a few more cells → the view follows the focus; nothing
    wraps or overlaps the footer.
14. **Leave and return.** BACK until the launcher. Re-open Matrices → A, B and C still hold
    their values. Hold an arrow key on a large result → it scrolls and stops at the edge.
15. **Video check.** From 50 cm: the focused card or cell is obvious, footers are readable,
    and keys respond with no perceptible delay.

## Branch state

Commits on `matrices-ui-01` (local, author `El-EnderJ`, no attribution lines):
`6e74731` emulator wiring and probes · `d672f67` engine fixes and host tests ·
`14d3d2a` opt-in renderer focus box and matrix spacing · `fec82c1` Matrices UI rebuild ·
`d32a239` BACK routing and emulator hooks · `d753973` scripted emulator flows.

Left uncommitted, pending the owner's confirmation: this report, the emulator-only
`time_key` timing command (`src/hal/NativeHal.cpp`), and the runner's `--perf` flow and
`(-)` key check (`scripts/test-matrices-rebuild.py`).

Reproduce:

```sh
python scripts/test-matrix-engine.py
python scripts/test-matrices-rebuild.py --bin <emulator program.exe> --png [--perf]
```
