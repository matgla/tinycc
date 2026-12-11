# floor(-0.0) and floorf(-0.0f) in lib/builtin.c return -1 instead of -0

**Status:** open · **Severity:** correctness (wrong result, runtime library) · **Found:** 2026-12-09 (Sonnet review of `floor`, `floorf`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The weak runtime `floor`/`floorf` of lib/builtin.c treat every operand with exponent below the bias as "0 < |x| < 1"
and return -1.0 when the sign bit is set. A negative zero has that exponent and sign, so floor(-0.0) returns -1.0;
C requires -0.0 (floor of a zero is the zero itself). Negative denormals correctly give -1, positive zero gives +0.

## Reproducer
`out/floorz.c`:
```c
#include <stdio.h>
#include <math.h>
__attribute__((noinline)) double fl(double x) { return floor(x); }
__attribute__((noinline)) float flf(float x) { return floorf(x); }
int main(void)
{
  volatile double z = 0.0; double nz = -z;
  volatile float zf = 0.0f; float nzf = -zf;
  printf("%g\n", fl(nz));
  printf("%g\n", (double)flf(nzf));
  printf("%g\n", fl(-0.5));
  printf("%g\n", fl(-2.0));
  return 0;
}
```

| build | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `-0` / `-0` / `-1` / `-2` |
| tcc -O0, -O1, -O2 | `-1` / `-1` / `-1` / `-2` |

Judge verdict `o0`; -O1 and -O2 were run on QEMU (`tcc_run`) with the same wrong output.

## Root cause
Pass: none (runtime library, not code generation).
`lib/builtin.c: floor`, lines 499-504 (`if (exp < 0) { if (sign) return -1.0; return 0.0; }`); `floorf`, lines 535-540.
Missing condition: the operand is nonzero before the negative "|x| < 1" case returns -1; a zero must be returned as x.

## Regression lock
none

## Likely fix
Before the `exp < 0` branch add `if ((v.u << 1) == 0) return x;` (the shift drops the sign bit); the same on the
32-bit pattern in `floorf`.

**Fix complexity:** S
