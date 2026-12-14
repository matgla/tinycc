# `__builtin_islessgreater(x, n)` with an integer operand passes the raw int to the FP compare helpers

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The soft-float `islessgreater` lowering calls `__aeabi_[fd]cmpun` and `__aeabi_[fd]cmpeq` on the two operands. It
converts only a `float` operand to double, and only when the other side is double; an integer operand is never
converted to the common real type (C 7.12.14: the usual arithmetic conversions apply). The helper then reads the
int's bit pattern as a float (or one half of a double), so `islessgreater(1.0f, 1)` is true.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int a(float x, int n) { return __builtin_islessgreater(x, n); }
__attribute__((noinline)) int b(double x, int n) { return __builtin_islessgreater(x, n); }
int main(void) { printf("%d %d\n", a(1.0f, 1), b(1.0, 1)); return 0; }
```

| | output |
|---|---|
| gcc | `0 0` |
| tcc -O0, -O1, -O2, -Os | `1 1` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/lg.c` (judge verdict `o0`) also has `islessgreater(2, 2.0)`.

## Root cause
Pass: none (front end).
- source/frontend/gen/builtin/fp.c:876-895: `is_double` looks only for VT_DOUBLE/VT_LDOUBLE, and only a VT_FLOAT
  operand is cast; an integer operand stays an int.
- fp.c:899-908: both saved operands go to `gen_builtin_libcall`, which passes them as they are.
Missing condition: both operands must first be converted to their common real type (an integer with a float gives
float, with a double gives double; two integers are a constraint violation or double per GCC).

## Regression lock
none

## Likely fix
Before fp.c:876, cast an integer operand to the other operand's FP type (double if both are integers), then pick
the f/d helpers from the converted types.

**Fix complexity:** S
