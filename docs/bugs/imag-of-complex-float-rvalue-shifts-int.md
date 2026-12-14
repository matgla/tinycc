# `__imag__ (c ? p : r)` on `_Complex float` gives 0 at -O0

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `gen_complex_negate_parts`; NOT that function) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__imag__` of an 8-byte complex value that is not an lvalue types the 64-bit value as `int` and shifts it right by 32.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void u(_Complex float p, _Complex float r, int k)
{
  float i = __imag__ (k ? p : r);
  printf("%g\n", (double)i);
}
int main(void) { u(5 + 6i, 1 + 2i, 1); u(5 + 6i, 1 + 2i, 0); return 0; }
```
Program: out/m.c.

| | output |
|---|---|
| gcc, clang | `6` / `2` |
| tcc -O0 | `0` / `0` |
| tcc -O1 | `0` / `0` |

The judge reports "o0"; -O1 run through `tcc_run`. Not the conditional itself: `_Complex float a = k ? p : r;` then
`__imag__ a` prints `6` / `2` at -O0, and `__imag__` of a call returning `_Complex float` is right. out/g.c and the
`PF(k ? -p : ~p)` line of out/b.c show the same imaginary part 0.

## Root cause
Pass: none (front end, every level).
source/frontend/gen/expr/primary.c, `case TOK_IMAG`, last branch (lines 500-506, the shift at 504):
`vtop->type.t = (...) | VT_INT; vpushi(elem_size * 8); gen_op(TOK_SHR);`. For `elem_size == 4` the packed value is
64 bits wide. IR: `V0 <-- T0 SHR #32`.

Missing condition: the shift that extracts the imaginary part must be done in a type as wide as the packed value.

## Regression lock
none

## Likely fix
Use `VT_LLONG` when `elem_size * 2 > 4`, then reinterpret the low word as the element type. out/n.c also shows wrong
`__imag__` of `_Complex double` / `int` conditionals, which is probably complex-ternary-treated-as-element-scalar.md.

**Fix complexity:** S
