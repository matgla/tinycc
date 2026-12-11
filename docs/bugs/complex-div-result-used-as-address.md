# A `_Complex double` division result is used as an address by the next complex operation

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of gen_op_impl) · **Reported by:** claude-sonnet-5-5

## Summary

`a / 2 + a` on `_Complex double` gives the wrong imaginary part; `a + 3 / a`, `a / b + a`, `b / a + a` (b int) die at run time (exit 1 under the judge). Wrong at -O0; other levels not run separately.
(`3 / a` or `a / 2` alone are right.)

## Reproducer

```c
#include <stdio.h>
#include <complex.h>
__attribute__((noinline)) double _Complex m(double _Complex a, int b) { return a / 2 + a; }
int main(void) { double _Complex r = m(1 + 2*I, 3); printf("%g %g\n", creal(r), cimag(r)); return 0; }
```

Hosts `1.5 3`, tcc -O0 `1.5 2`. Programs: `out/e1.c` (wrong), `out/e2.c`, `out/e4.c`, `out/e5.c`, `out/e7.c`, `out/e8.c`, `out/c10.c` (crash).

## Root cause

The IR after gen_op_impl is `T2 <-- StackLoc[-24] FDIV StackLoc[-48]`, then `T3 <-- T2 ADD #8` and `?131070 <-- T3***DEREF*** FADD ...`: the division's vreg result
(a complex double does not fit a vreg) is taken for the address of the imaginary half. source/frontend/gen/op/op.c:gen_op_impl lines 1331-1334 leave the result of a complex `/`
as a value, while the decomposition of the next `+`/`-`/`*` (gen_complex_float_arith) treats a complex operand as memory. (README: the multiplication analogue is complex-mul-result-overwrites-operand, a different fault.)

Missing condition: the result of a complex `/` must be stored to a frame slot and pushed as a local lvalue.

## Likely fix

After gen_opif for a complex division, store into a get_temp_local_var slot and vpush it as VT_LOCAL|VT_LVAL.

**Fix complexity:** M
