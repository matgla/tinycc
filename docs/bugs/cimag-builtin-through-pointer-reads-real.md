# `__builtin_cimag(*p)` returns the real part

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For an lvalue addressed through a register the builtin adds the element size to `c.i`, which such an lvalue ignores. `__imag__ *p` is right.

## Reproducer
`out/b1.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
__attribute__((noinline)) void cm(_Complex double *p, _Complex float *q){ printf("%g %g\n", __builtin_creal(*p), __builtin_cimag(*p)); printf("%g %g\n", (double)__builtin_crealf(*q), (double)__builtin_cimagf(*q)); }
int main(void){ _Complex double d = __builtin_complex(1.0, 2.0); _Complex float f = __builtin_complex(3.0f, 4.0f); cm(&d, &f); return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `1 2 / 3 4` |
| tcc -O0, -O1, -O2, -Os | `1 1 / 3 3` |

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 1144-1148. The `__imag__` arm (lines 447-457) handles this case; the builtin's copy does not.
Missing condition: the imaginary offset is applied to the address, whatever form the lvalue has.

## Regression lock
none

## Likely fix
Share one helper between `__imag__` and `__builtin_cimag*`.

**Fix complexity:** S
