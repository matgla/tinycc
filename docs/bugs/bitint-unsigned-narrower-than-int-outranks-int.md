# `unsigned _BitInt(N)` with N < 32 wins over `int` in the usual arithmetic conversions

**Status:** open · **Severity:** correctness (wrong type, so wrong value; every level) · **Found:** 2026-12-05 (review
of bench batch q8, bitint64) · **Reported by:** claude-opus-5-5

## Summary

C23 6.3.1.1: a bit-precise type's rank is below that of any standard integer type of greater width, so
`unsigned _BitInt(31)` ranks below `int`. In `u31 | 1` the common type is `int` (int holds every u31 value). tinycc
gives `unsigned`, so a negative operand next to it is converted to a huge unsigned value.

```c
#include <stdio.h>
static volatile _BitInt(9) v0 = -124wb;
static volatile unsigned _BitInt(31) v2 = 1657281963uwb;
int main(void) {
    int r = v0 / (v2 | 1);
    printf("%d %d\n", r, (int)_Generic(v2 | 1, int: 1, unsigned: 2, default: 0));
    return 0;
}
```

    gcc / clang -std=c23: 0 1
    tinycc (all levels): 2 2

## Likely fix

In the rank comparison of the usual arithmetic conversions (combine_types / the C23 6.3.1.8 rules added with
`_BitInt`, `source/frontend/gen/type/compare.c`): compare widths first; a bit-precise type of smaller width than a
standard type has the lower rank whatever its signedness, and then the standard rule (signed type of higher rank that
holds all values of the unsigned one) picks `int`. Check `unsigned _BitInt(N)` against `int`, `unsigned`, `long long`
for N = 1, 8, 16, 31, 32, 33, 63, 64.

## Regression lock

None yet: a runtime test printing `_Generic` names and values, `.expect` from host gcc `-std=c23`.

**Fix complexity:** S (estimate by claude-opus-5-5)
