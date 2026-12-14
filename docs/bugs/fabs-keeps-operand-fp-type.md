# __builtin_fabs / fabsf do not convert a floating operand to the parameter type before folding

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp2`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__builtin_fabs(float)` yields a `float` and `__builtin_fabsf(double)` yields an unrounded `double` whenever the
operand is a constant. That happens for a literal (all levels) and for a parameter of an inlined function bound to a
constant (-O1 and up, so the levels disagree).

## Reproducer
`out/h.c` (fabsf of double):
```c
#include <stdio.h>
static inline __attribute__((always_inline)) double fa(double d) { return __builtin_fabsf(d); }
static inline __attribute__((always_inline)) int sz(double d) { return sizeof(__builtin_fabsf(d)) + __builtin_isfinite(d); }
int main(void) {
  printf("%.17g\n", fa(-0.1));
  printf("%d\n", sz(0.1));
  return 0;
}
```
| | output |
|---|---|
| hosts (gcc, clang), tcc -O0 | `0.10000000149011612`, `5` |
| tcc -O1, -O2, -Os | `0.10000000000000001`, `9` |

(re-run on QEMU 2026-12-07, every level.)

`out/c.c` (fabs of float): `static inline int f4(float x) { return sizeof(__builtin_fabs(x)); }`, `f4(0.1f)`.
Hosts and -O0: `8`. -O1, -O2, -Os: `4`.

With literals (`out/g.c`) -O0 is wrong too: `sizeof(__builtin_fabs(1.0f))` is 4 and
`__builtin_fabsf(-0.1)` prints `0.10000000000000001`.

## Root cause
Pass: none (front end). `source/frontend/gen/builtin/fp2.c: unary_builtin_fp2`, line 330: the conversion to the parameter type is done only
for non-floating operands. The constant branch (lines 341-367) then keeps the operand's type. The conversions at lines
375-389 are on the runtime branch only. `inline_subst_const_arg` (line 314) makes the constant branch reachable at -O1+ (inference from reading the code: the -O0/-O1 split of the inlined programs fits it; not shown by a disabling run).

Missing condition: the operand of fabs/fabsl is a double and that of fabsf a float before it is folded.

## Regression lock
None.

## Likely fix
At line 330 cast whenever the operand's basic type differs from the parameter type (float for fabsf; double for fabs;
keep long double for fabsl). The runtime-branch casts then become unnecessary. `__builtin_isfinitef(double)` (line 473)
has the same shape: it tests the unconverted double (from reading the code; not run, the host compilers lack `__builtin_isfinitef`).

**Fix complexity:** S
