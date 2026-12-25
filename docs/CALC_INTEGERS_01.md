# CALC-INTEGERS-01 — integer functions and large numbers in Calculation

Before this change `binomial(-1,-1)`, `binomial(1000000,999999)` and `2^1000000`
blocked the calculator, `binomial(-1,1)` and `perm(-1,1)` gave 4294967295,
`lcm(1,-2)` gave −2, the factorial of a negative integer gave infinity, `1200!`
gave infinity as its decimal value, and `irem(7.5,2)` gave 0 without a warning.
The remainder of integers was corrected earlier in Giac itself (see
`lib/giac/NUMOS_CHANGES.md`).

## Where

`src/math/giac/GiacIntegers.*` goes over the tree of an expression after Giac has
parsed it and before Giac evaluates it. It computes the arguments of the integer
functions, estimates the size of the result with logarithms, and then either
writes the value in its place, leaves the node to Giac, or stops the whole
expression with a reason. Giac is not patched for this. A reason is an exception
that is not a `std::exception`, so no function around it can turn it into a value.

All the applications use this layer since RESPONSIVE-CORE-01: it is inside
`GiacEngine`, for what is evaluated, solved, derived, integrated, transformed,
expanded or compiled for a plot. Only Calculation, and Sequences through it,
turns a number that is too long into its decimal value; the others say "Result
too large". Grapher checks the expression and samples it as it was written. The
words are in `src/math/EngineMessages.h`.

## Rules

| Input | Result |
|---|---|
| An exact number of more than 2,000 digits (numerator and denominator together) | its decimal value if a `double` can hold it, otherwise "Result too large" or "Result too small" |
| `binomial(n,k)` | computed with the smaller of k and n − k; 0 when k > n |
| `binomial`, `perm` with a negative argument | "Not defined for negative numbers" |
| `perm(n,k)` | 0 when k > n |
| `lcm` | never negative; `lcm(a,0)` = 0 |
| Factorial of a negative integer | undefined |
| `irem` of something that is not an integer | "Integers only" |
| Numbers too large to reach a result, such as `2^1000000*sin(1)` | "Numbers too large" or "Result too large" |

The decimal form of an exact number that does not fit in a `double` is written
with its exponent (`1.14813069527e+602`), never as infinity.

A sum whose terms use one of these functions with the index is written out, up to
2,000 terms, so that every term follows the same rules.

## The limit

Measured on the calculator, from EXE to the complete screen:

| Input | Digits | Evaluated | On screen |
|---|---|---|---|
| `2^3300` | 994 | 0.2 s | 0.5 s |
| `2^6600` | 1,987 | 0.8 s | 1.6 s |
| `1000!` | 2,568 | 1.3 s | 2.5 s |
| `1200!` | 3,176 | 2.2 s | 3.8 s |
| `1400!` | 3,812 | 2.9 s | 5.0 s |
| `2^13000` | 3,914 | 2.9 s | 5.1 s |
| `2^1000000` (message) | — | 0.4 s | 0.5 s |

2,000 digits keep the slowest answer under two seconds. The screen shows only the
beginning of a number of that length.

## Tests

- `scripts/test-integer-functions.py`: every rule against Python, also inside
  other expressions.
- `scripts/test-integer-remainder.py`: the remainder.

## Seen and not changed

- A number of hundreds of digits is shown as plain text under the heading "Giac
  text fallback (rendered_size_limit)" and is cut at the bottom of the screen.
- The decimal form of `e^(-1000)` is 0.0.
