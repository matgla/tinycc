# A reduced `_BitInt(33..63)` value turns into `unsigned long long`, so the next operation is not wrapped

**Status:** open · **Severity:** correctness (wrong value at every level, -O0 included) · **Found:** 2026-12-05
(review of bench batch q8, bitint64, random-expression comparison with gcc) · **Reported by:** claude-opus-5-5

## Summary

`gen_bitint_reduce()` (`source/frontend/gen/type/cast.c`) reduces a value to N bits with `&`, then for a signed type
`^` and `-`, each on a constant pushed as the container's type. For a 64-bit container (`_BitInt(33)` ..
`_BitInt(63)`) the 64-bit path of `gen_opic` leaves the result with the container's type, `unsigned long long`, not
the bit-precise one. The value is right, but it is no longer a `_BitInt`: the next operation on it is not reduced, and
`_Generic` sees `unsigned long long`. 32-bit containers are not affected.

```c
#include <stdio.h>
static volatile unsigned _BitInt(33) a = 0x1ffffffffuwb;
static volatile _BitInt(40) s = 0x7fffffffffwb;
static volatile long long ll = 0x123456789abcLL;
int main(void) {
    unsigned long long r1 = (a + a) << 1;
    long long r2 = (s + 1) * 2;
    unsigned long long r3 = ((unsigned _BitInt(33))ll) << 3;
    printf("%llx %llx %llx %d\n", r1, (unsigned long long)r2, r3,
           (int)_Generic(a + a, unsigned _BitInt(33): 1, default: 0));
    return 0;
}
```

    gcc -std=c23:  1fffffffc 0 b3c4d5e0 1
    tinycc (all levels): 3fffffffc ffffff0000000000 2b3c4d5e0 0

## Likely fix

Keep the type across the reduce: save `vtop->type` on entry of `gen_bitint_reduce()` and put it back after the last
`gen_opic`. Tried on the q8 bitint64 refix tree: the program above then prints the gcc line, and 8 of the 15 programs
of a random comparison (widths 1..64, mixed with int / long long) that still diverged from gcc were fixed by it.

## Regression lock

None yet: a runtime test with these shapes (plus `_Generic` of `+`, `-`, `*`, `<<` results for widths 33, 48, 63,
signed and unsigned), `.expect` from host gcc `-std=c23`.

**Fix complexity:** S (estimate by claude-opus-5-5)
