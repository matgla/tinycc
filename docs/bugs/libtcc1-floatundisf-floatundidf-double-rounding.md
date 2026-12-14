# libtcc1 `__floatundisf` / `__floatundidf` round twice for an argument >= 2^63 (wrong last bit)

**Status:** open · **Severity:** correctness (runtime library returns a wrong value) · **Found:** 2026-12-09 (Sonnet review of `__floatundisf`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For an unsigned 64-bit argument with the top bit set, `__floatundisf`, `__floatundidf` (and `__floatundixf`, where
`long double` is the 64-bit double, as on ARM) in lib/libtcc1.c convert the value as a negative `long long` to
`XFtype`, add 2^64 and narrow. On ARM `XFtype` is a 53-bit double, so the signed conversion already rounds, the
add (double) or the narrowing (float) rounds again, and a value just above a halfway point is turned into an exact tie
that then rounds to even: the result is one ulp low. The library is linked into every program (libtcc1.a); tcc
itself calls the EABI helpers `__aeabi_ul2f` / `__aeabi_ul2d` for `(float)u` / `(double)u` on ARM (tcctok.h:608-609),
which are right, so the wrong value appears when code calls the libgcc-named helpers directly.

## Reproducer
```c
#include <stdio.h>
#ifdef __TINYC__
extern float __floatundisf(unsigned long long a);
extern double __floatundidf(unsigned long long a);
#else
static float __floatundisf(unsigned long long a){ return (float)a;}
static double __floatundidf(unsigned long long a){ return (double)a;}
#endif
__attribute__((noinline)) float f(unsigned long long a){ return __floatundisf(a);}
__attribute__((noinline)) double d(unsigned long long a){ return __floatundidf(a);}
__attribute__((noinline)) float g(unsigned long long a){ return (float)a;}
__attribute__((noinline)) double h(unsigned long long a){ return (double)a;}
int main(void){
  unsigned long long x=0x8000008000000001ULL, y=0x8000000000000401ULL;
  printf("%a %a\n",(double)f(x),(double)g(x));
  printf("%a %a\n",d(y),h(y));
  return 0;}
```

| build | output |
|---|---|
| hosts | `0x1.000002p+63 0x1.000002p+63` / `0x1.0000000000001p+63 0x1.0000000000001p+63` |
| tcc -O0, -O1 (and every level: the library is prebuilt) | `0x1p+63 0x1.000002p+63` / `0x1p+63 0x1.0000000000001p+63` |

x = 2^63 + 2^39 + 1: as `long long` it is -(2^63 - 2^39 - 1), which rounds to -(2^63 - 2^39) (ulp 2^10); + 2^64 gives
2^63 + 2^39 exactly, a tie for float (ulp 2^40) that rounds to even, 2^63. The correct result is 2^63 + 2^40.
y = 2^63 + 1025: -(2^63 - 1025) rounds to -(2^63 - 1024); + 2^64 = 2^63 + 1024 is a tie for double (ulp 2^11) and
rounds to 2^63; the correct result is 2^63 + 2048.

## Root cause
Pass: none (runtime library source, wrong at every level).
lib/libtcc1.c:493-495 (`__floatundisf`), 508-510 (`__floatundidf`), 523-525 (`__floatundixf`): `r = (XFtype)uu.ll;
r += 18446744073709551616.0;` with `XFtype` = `long double` = 64-bit double on ARM.
Missing condition: the conversion must round once (the bits below the result's precision must stay sticky); the
intermediate has no more precision than the result.

## Regression lock
none

## Likely fix
For the top-bit-set case halve with a sticky bit, convert the halved value (a non-negative `long long`) straight to
the result type with one rounding, and double it: `long long h = (a >> 1) | (a & 1); float r = (float)h; return r + r;`
(the same with double; the doubling is exact). Or forward to `__aeabi_ul2f` / `__aeabi_ul2d` on ARM.

**Fix complexity:** S
