# `__gnu_f2h_ieee` / `__truncdfhf2` return infinity when rounding carries out of the mantissa, instead of bumping the exponent

**Status:** open · **Severity:** correctness (wrong result at every level, -O0 too; runtime library) · **Found:** 2026-12-09 (Sonnet review of `__gnu_f2h_ieee`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In the normal-binary16 path, when rounding to nearest increments `kept` to 0x400, the code returns `sign | HALF_INF`. A mantissa carry means the exponent goes up by one; infinity is right only when exp was 30. Every value just below a power of two (e.g. 0.99999f, 1.99999f, 3.99999) that rounds up converts to +-inf instead of 1.0, 2.0, 4.0.

## Reproducer
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) unsigned f2h(float f){ _Float16 h=(_Float16)f; unsigned short u; memcpy(&u,&h,2); return u;}
__attribute__((noinline)) unsigned d2h(double f){ _Float16 h=(_Float16)f; unsigned short u; memcpy(&u,&h,2); return u;}
int main(void){
  printf("%04x\n", f2h(0.99999f));
  printf("%04x\n", d2h(0.99999));
  printf("%04x\n", f2h(1.99999f));
  printf("%04x\n", d2h(-3.99999));
  printf("%04x\n", f2h(65519.0f));
  return 0;
}
```
| build | output |
|---|---|
| hosts (gcc, clang) | `3c00 3c00 4000 c400 7bff` |
| tcc -O0, -O1, -O2 (judge `o0`; -O1/-O2 rerun) | `7c00 7c00 7c00 fc00 7bff` |

Program: out/g.c. The pack's sweeps out/a.c, out/d.c, out/e.c, out/f.c (also `o0`) are all this bug: the file's code
compiled on the host with the carry fixed gives the hosts' output for a, e, f, g; d.c differs then only in a NaN
payload (`7fd8` vs `7e00`, implementation-defined), and the unfixed code reproduces tcc's -O0 output of all five exactly.

## Root cause
Pass: none (runtime library). lib/fp/soft/fp16.c: `__gnu_f2h_ieee` lines 93-94 and `__truncdfhf2` lines 155-156: `if (kept == 0x400) return sign | HALF_INF;`. Missing condition: the carry yields infinity only when `exp == 30` (`e == 30`); otherwise the result is `sign | ((exp + 1) << 10)`.

## Regression lock
none

## Likely fix
Drop the early return: compute `sign | ((exp << 10) + kept)` (adding, not OR-ing, so 0x400 carries into the exponent); when exp == 30 that gives 0x7c00 = inf automatically. Same for `e` in `__truncdfhf2`.

**Fix complexity:** S
