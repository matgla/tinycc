# Hex floating constants are rounded twice (to double, then to float / to the subnormal precision)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_number`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C requires a hexadecimal floating constant to be correctly rounded (C11 6.4.4.2p3, FLT_RADIX 2). `parse_number`
collects up to 64 mantissa bits plus a sticky bit, converts them to `double` (first rounding, 53 bits) and then
`ldexp`s into the subnormal range or converts to `float` (second rounding). A value just above a halfway point
lands exactly on it after the first rounding and the second one goes to even, i.e. down.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
static void pf(float f) { unsigned u; memcpy(&u, &f, 4); printf("%08x\n", u); }
static void pd(double d) { unsigned long long u; memcpy(&u, &d, 8); printf("%016llx\n", u); }
int main(void)
{
  pf(0x1.000001000000001p0f);
  pd(0x1.0000000000000001p-1075);
  return 0;
}
```
(the 1st and 6th lines of `out/hexround.c`; its other four lines are right)

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `3f800001` / `0000000000000001` |
| tcc -O0, -O1, -O2, -Os | `3f800000` / `0000000000000000` |

## Root cause
Pass: none (lexer).
source/frontend/tccpp.c:6026-6032 (`parse_number`, hex float): `if (sticky) bn[0] |= 1; d = (double)bn[1] * 2^32 +
(double)bn[0]; d = ldexp(d, ...)`. The comment ("a sticky low bit is enough") holds only for a normal `double`
result: the 64-bit integer is rounded to 53 bits there, losing the sticky bit, and the `f` suffix (float conversion
after this) or a subnormal exponent (`ldexp`) rounds a second time.
Missing condition: the mantissa is rounded once, to the precision of the target type at the final exponent.

## Regression lock
none

## Likely fix
Round `bn` to the target's precision (24 / 53 bits, fewer for a subnormal result) with guard and sticky bits in
integer arithmetic, then build the value exactly (`ldexp` of an exactly representable integer).

**Fix complexity:** M
