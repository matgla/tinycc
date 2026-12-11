# __divsc3 turns finite or recoverable quotients into inf/NaN (scaling overflow, reassociated-branch overflow, unscaled overflow)

**Status:** open · **Severity:** correctness (wrong result) · **Found:** 2026-12-11 (Sonnet review of `__divsc3`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`float _Complex` division on the soft-float runtime (`lib/fp/soft/divc3.c`, `__divsc3`) returns an inf or NaN
component where the exact quotient is finite, or a NaN where it is infinite. clang and gcc agree with the correctly
rounded quotient; tcc gives the same wrong bits at every level (judge verdict `o0`). It is the library algorithm, not
code generation: the same `divc3.c` built with host gcc returns the same wrong bits.

## Reproducer
`out/b1.c` (judge: o0):
```c
#include <stdio.h>
#include <string.h>
#include <float.h>
__attribute__((noinline)) float _Complex dv(float a,float b,float c,float d){ float _Complex x=__builtin_complex(a,b), y=__builtin_complex(c,d); return x/y; }
static unsigned bits(float f){unsigned u; memcpy(&u,&f,4); if((u&0x7fffffffu)>0x7f800000u) u=0x7fc00000u; return u;}
static void t(float a,float b,float c,float d){ float _Complex r=dv(a,b,c,d); printf("%08x %08x\n",bits(__real__ r),bits(__imag__ r)); }
int main(void){
  t(FLT_MAX,FLT_MAX,1,1);            /* exact quotient FLT_MAX + 0i */
  t(FLT_MAX,FLT_MAX,FLT_MIN,FLT_MIN);/* +inf + 0i */
  t(0,1,0x1p-140f,0);                /* 0 + inf i */
  t(0,FLT_MAX,0,0x1p-140f);          /* inf + 0i */
  return 0;}
```

| division | hosts (gcc, clang) | tcc -O0 / -O1 / -O2 / -Os | cause |
|---|---|---|---|
| (FLT_MAX+FLT_MAX i)/(1+1i) | `7f7fffff 00000000` | `7f800000 00000000` | 3 |
| (FLT_MAX+FLT_MAX i)/(FLT_MIN+FLT_MIN i) | `7f800000 00000000` | `7f800000 7fc00000` | 1 |
| (0+1i)/(0x1p-140+0i) | `00000000 7f800000` | `7fc00000 7f800000` | 2 |
| (0+FLT_MAX i)/(0+0x1p-140 i) | `7f800000 00000000` | `7f800000 7fc00000` | 1, 2 |

`out/t1.c`..`out/t4.c` (judge: o0) show more of the same three causes (~110 inf/NaN lines in all), e.g.
(0x1p-149 + 0x1p126 i)/(0x1p-149 + 0x1p-23 i): hosts `7f800000 4b000000`, tcc `7f800000 7f800000` (cause 2).

## Root cause
Pass: none (runtime library). `lib/fp/soft/divc3.c`, `__divsc3` (line 117):
1. Scale-up without a range test: lines 140-146 / 177-183 (`|d|` or `|c|` < FLT_EPSILON) multiply a and b by
   RMINSCAL_F = 2^23 even when |a| or |b| > FLT_MAX/2^23, so they become inf; then `(b*ratio) - a` (line 160) or
   `b - (a*ratio)` (line 197) is inf - inf = NaN, or `c*(b/d)` (line 165) is 0*inf = NaN.
2. Reassociated branch (|ratio| <= FLT_MIN), lines 164-165 / 201-202: `b/d`, `a/d` (`b/c`, `a/c`) overflow to inf;
   multiplied by d (c) == 0 that is NaN, by a tiny nonzero factor it stays inf, though the exact term is small.
3. No scaling at all for large finite a, b: with c == d == 1 (else branch, no RMIN/RBIG test fires),
   `(b*ratio) + a` (line 196, likewise 159) overflows before the division by denom = 2.
4. The NaN recovery at line 206 needs both x and y to be NaN, so (inf, NaN) and (NaN, inf) from 1 and 2 are returned
   as they are.

Missing condition: the scale and the evaluation order must keep every intermediate finite whenever the quotient is
(the scale chosen from max(|a|,|b|,|c|,|d|), not from the denominator alone).

Not covered by this report: the 1-ulp differences (134 lines of t4.c) and zero-sign differences of underflowed parts
(t3.c, t4.c) against the hosts' correctly rounded results; they come from Smith's algorithm itself (the same source
built with gcc gives the same bits), and C Annex G does not require correct rounding.

## Regression lock
none

## Likely fix
Scale by logb of max(|a|,|b|) and max(|c|,|d|) as compiler-rt's `__divsc3` does (scalbnf both ways), or compute the
float version in double (wide enough for the whole float range); in the
reassociated branch skip the term when d (resp. c) is 0; extend the recovery at line 206 to one NaN part.

**Fix complexity:** M
