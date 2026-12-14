# Unary `-` / `+` on `_Complex char` gives `_Complex int`

**Status:** open · **Severity:** correctness (miscompile: wrong type and value) · **Found:** 2026-12-14 (Sonnet review of `unary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
gcc and clang keep the operand's complex type for unary `-` and `+`. tcc computes `0 - z` / `0 + z` with an `int`
zero, so the result is `_Complex int`: `sizeof` is 8 instead of 2, and `-(-128)` does not wrap. `~z` is right.

## Reproducer
`out/cplxunary.c`:

```c
#include <stdio.h>
__attribute__((noinline)) void f(_Complex signed char c)
{
  printf("%d %d %d\n", (int)sizeof(c), (int)sizeof(-c), (int)sizeof(+c));
  printf("%d %d\n", (int)__real__(-c), (int)__imag__(-c));
}
int main(void)
{
  _Complex signed char c = -128 + 2i;
  f(c);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `2 2 2` / `-128 -2` |
| tcc -O0, -O1, -O2, -Os | `2 8 8` / `128 -2` |

Judge verdict `o0`; every level re-run on QEMU. `_Complex unsigned char` 1+2i gives `-1 -2` for `-u`
(hosts `255 254`: the parts wrap in the operand's type). `_Complex short` was not run. (`out/cplxplus.c` and
`out/cplx.c` also show this; their other wrong lines come from complex-narrow-int-argument-size-differs-caller-callee.md:
a `_Complex char` argument shifts the next one.)

## Root cause
Pass: none (front end). `source/frontend/gen/expr/unary.c`, `unary()`: the `'-'` case (lines 1394-1408) sends only a
floating complex to `gen_complex_negate`; a complex integer falls to `vpushi_of(vtop->type.t, 0); ...; gen_op('-')`.
The `'+'` case (lines 1433-1437) does the same with `gen_op('+')`. The binary operator converts to `_Complex int`.

Missing condition: a complex operand of unary `-` / `+` is not converted with an `int`; the result has its type.

## Regression lock
none

## Likely fix
In `'-'` test `vtop->type.t & VT_COMPLEX` alone and call `gen_complex_negate` (as `'~'` calls
`gen_complex_conjugate`, which is right for this type). In `'+'` skip the `0 +` for a complex operand, but still
turn an lvalue into a value.

**Fix complexity:** S
