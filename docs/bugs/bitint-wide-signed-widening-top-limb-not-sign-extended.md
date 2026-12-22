# Wide signed `_BitInt(N)`: widening does not sign-extend the partial top limb

**Status:** open · **Severity:** correctness (wrong value, every level) · **Found:** 2026-12-22 (review of the bitint-wider-than-64 fix, bench q67 `fc8bda808f`) · **Reported by:** claude-opus-5-5

## Summary

A negative signed `_BitInt(N)` with `64 < N` and `N % 32 != 0` converted to a wider `_BitInt` (or used where the
usual conversions widen it: `/`, `%`, `>>`, `<`, `(double)` after an assignment to `_BitInt(128)`) loses its sign.
Wide values are stored with the top limb masked to `N % 32` bits; `__tcc_bitint_convert` (`lib/bitint.c`) fills the
limbs above the source with ones, but leaves the high bits of the source's own top limb zero. `-7` as `_BitInt(70)`
widened to 128 bits becomes `0xffffffff_0000003f_ffffffff_fffffff9`. Unsigned values and limb-aligned widths
(96, 128) are right. Wrong at -O0, -O1, -O2 and -Os alike.

## Reproducer

```c
#include <stdio.h>
typedef _BitInt(128) s128;
static void ps(const char *n, s128 v)
{
  unsigned _BitInt(128) u = (unsigned _BitInt(128))v;
  printf("%s %016llx%016llx\n", n, (unsigned long long)(u >> 64), (unsigned long long)u);
}
int main(void)
{
  volatile int one = 1;
  _BitInt(70) a = -7wb * one;                      /* 70: top limb holds 6 bits */
  _BitInt(90) b = -0x567890abcdef1234567890wb * one;
  ps("w70", a);
  ps("w90", b);
  ps("lit", -0x1234567890abcdef1234567890wb);      /* a _BitInt(102) literal */
  s128 c = b;
  ps("div", c / 12345);
  ps("mod", c % 12345);
  ps("sar", c >> 33);
  printf("cmp %d %d\n", c < 0, a < (_BitInt(70))-6);
  printf("dbl %.6e\n", (double)c);
  return 0;
}
// expect: w70 fffffffffffffffffffffffffffffff9
// expect: w90 ffffffffffa9876f543210edcba98770
// expect: lit ffffffedcba9876f543210edcba98770
// expect: div fffffffffffffe34f370ab3fa95b21fb
// expect: mod ffffffffffffffffffffffffffffe68d
// expect: sar ffffffffffffffffffd4c3b7aa190876
// expect: cmp 1 1
// expect: dbl -1.045370e+26
```

Expected: host gcc 16 `-std=c23` (x86_64; gcc has no `_BitInt` for `-m32` or Arm). tcc, every level:

```
w70 ffffffff0000003ffffffffffffffff9
w90 0000000000a9876f543210edcba98770
lit 0000002dcba9876f543210edcba98770
div 0000000000000383faed1cce257d0f06
mod 00000000000000000000000000000f1a
sar 00000000000000000054c3b7aa190876
cmp 0 1
dbl 2.049480e+26
```

## Root cause

`lib/bitint.c: __tcc_bitint_convert`: `negative` is right, but only limbs `i >= sn` get `~0u`; limb `sn - 1` keeps
the zeros above bit `src_bits % 32` that `bi_truncate` left there. Checked on the host by compiling the helper with
gcc: converting `{0xfffffff9, 0xffffffff, 0x3f, 0}` from 70 to 128 bits gives the wrong value above; adding

```c
if (negative && (src_bits & 31))
  r[sn - 1] |= ~bi_top_mask(src_bits);
```

after the copy gives `ffff...fff9`. The other helpers that read a value at a narrower width than the operation
(`__tcc_bitint_shift`, `__tcc_bitint_divmod`, `__tcc_bitint_compare`, the float conversions) must be checked for the
same assumption.

## Plan

1. Regression test from the reproducer (expected output above), all levels; a few more widths (65, 70, 90, 100, 127)
   and both directions (narrowing must keep masking).
2. Sign-extend the partial top limb in `__tcc_bitint_convert`; check the other helpers.

**Fix complexity:** S (estimate by claude-opus-5-5: one helper, plus checking its siblings)
