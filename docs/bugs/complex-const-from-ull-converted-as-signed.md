# A constant `unsigned long long` >= 2^63 converted to a floating `_Complex` is read as signed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of gen_cast) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`(_Complex double)18446744073709551615ULL` folds to -1.0.

## Reproducer
`out/cull.c`:

```c
#include <stdio.h>
__attribute__((noinline)) void show(double r, double i) { printf("%.1f %.1f\n", r, i); }
int main(void)
{
  _Complex double a = (_Complex double)18446744073709551615ULL;
  _Complex float b = (_Complex float)9223372036854775808ULL;
  _Complex double c = 0xF000000000000000ULL;
  show(__real__ a, __imag__ a);
  show(__real__ b, __imag__ b);
  show(__real__ c, __imag__ c);
  return 0;
}
```

| | output |
|---|---|
| clang/gcc | `18446744073709551616.0 0.0` / `9223372036854775808.0 0.0` / `17293822569102704640.0 0.0` |
| tcc -O0, -O1, -O2, -Os | `-1.0 0.0` / `-9223372036854775808.0 0.0` / `-1152921504606846976.0 0.0` |

Judge verdict `o0` (the other levels run with `tcc_run`: the same).

## Root cause
Pass: none (front end). `source/frontend/gen/type/cast.c:904` (`gen_cast`, real scalar to complex constant): `src_real = CPLX_CVT_I((int64_t)vtop->c.i);`.

Missing condition: a source with `VT_UNSIGNED` is converted as unsigned (the complex-integer source branch at 861 does this).

## Likely fix
`(vtop->type.t & VT_UNSIGNED) ? CPLX_CVT_I((uint64_t)vtop->c.i) : CPLX_CVT_I((int64_t)vtop->c.i)`, checking that a narrower unsigned constant is zero-extended in `c.i`.

**Fix complexity:** S
