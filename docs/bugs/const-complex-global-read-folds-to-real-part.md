# A read of a `const` _Complex global folds to its real part: the imaginary part reads as 0

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `cplx_const_get`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, cause)

## Summary
The front end folds a read of a const-qualified scalar global with a known initializer to a constant
(source/frontend/gen/expr/primary.c, "Fold reads from const-qualified scalar globals"). Its type test does not
exclude `_Complex` (VT_COMPLEX is a flag on the element base type), so a `const double _Complex` (or float, long
double, int complex) is folded to the first element only, and the result's type is masked to
`VT_BTYPE | VT_UNSIGNED | VT_LONG`, which drops VT_COMPLEX: the value becomes the real scalar, and `__imag__` of it,
or the imaginary part of the value passed on, is 0. Static and external `const` objects are both affected;
non-const objects and a read through `*(volatile double _Complex *)&g` are correct.

## Reproducer
out/c5.c:
```c
#include <stdio.h>
static const double _Complex g3 = 1.5 + 2.0i;
__attribute__((noinline)) double get(void){ return __imag__ g3; }
int main(void){ printf("%f\n", get()); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), clang -O2, gcc -O2 | `2.000000` |
| tcc -O0, -O1, -O2, -Os | `0.000000` |

At -O0 `get` is `movs r0, #0; movs r1, #0; bx lr`: the front end already made it the constant 0.0.
Other shapes (out/c2.c, c3.c, c4.c, all judge verdict `o0`): `float _Complex`, `long double _Complex`, folded
initializers (`(1.5f + 2.0fi) * (2.0f - 1.0fi)`, `-(...)`, `+`), and passing the variable by value
(`s(g1)` gets `1500` instead of `1502`). Also checked by hand: `static const int _Complex gi = 3 + 4i;` prints
`3 0`, and a non-static `const double _Complex gd = 1.5 + 2.0i;` prints `1.500000 0.000000` (gcc: `3 4`,
`1.500000 2.000000`); `__imag__ *(volatile double _Complex *)&g3` is right (`2.000000`).

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c:2194-2197 (`unary`, identifier read): the fold's guard rejects arrays, VLAs,
functions, structs, pointers and slices but not VT_COMPLEX; the branches at 2209-2262 then read one element
(`memcpy(&val, ptr, sizeof(double))` / `sizeof(float)` / `sz` bytes into an int64 for the integer case) and set
`vtop->type.t` with the mask `(VT_BTYPE | VT_UNSIGNED | VT_LONG)` (2223, 2259) or `VT_FLOAT` (2231), losing VT_COMPLEX.
The line is read from the code; it matches the -O0 disassembly (the read is a constant) and the volatile read
being right (it skips this fold). Not in cplx_const_get / cplx_const_set (out/c1.c, c6.c, same).
Missing condition: a `_Complex` object (`s->type.t & VT_COMPLEX`) is not a scalar this fold can represent.

## Regression lock
none

## Likely fix
Add `!(s->type.t & VT_COMPLEX)` to the guard at primary.c:2194, or fold floating complex objects into a complex
CValue with `cplx_const_set` and keep VT_COMPLEX in the type.

**Fix complexity:** S
