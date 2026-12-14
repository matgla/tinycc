# `tcc_float_to_half_bits` (compile-time constant conversion to _Float16) returns infinity when rounding carries out of the mantissa

**Status:** open · **Severity:** correctness (miscompile: wrong constant at every level, -O0 too) · **Found:** 2026-12-09 (Sonnet review of `tcc_float_to_half_bits`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In the normal-binary16 branch, when rounding bumps `kept` to 0x400 the function returns `sign | 0x7c00` (infinity) for every exponent. A mantissa carry must increment the exponent; infinity is right only for e == 30. Any constant just below a power of two that rounds up folds to +-inf. This is the compile-time sibling of the open report half-round-carry-to-inf.md (which covers the runtime helper `__gnu_f2h_ieee`); the program below uses constants only, so it never calls the runtime.

## Reproducer
out/h1.c:
```c
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) unsigned bits(_Float16 h){ unsigned short u; memcpy(&u,&h,2); return u;}
int main(void){
  printf("%04x\n", bits((_Float16)1.99999f));
  printf("%04x\n", bits((_Float16)0.99999));
  printf("%04x\n", bits((_Float16)-3.99999));
  printf("%04x\n", bits(1.99999f16));
  printf("%04x\n", bits((_Float16)65519.0f));
  return 0;
}
```
| build | output |
|---|---|
| hosts | `4000 3c00 c400 4000 7bff` |
| tcc -O0 (judge `o0`), -O1 | `7c00 7c00 fc00 7c00 7bff` |

The object code at -O0 and -O1 loads the folded constant (`mov.w r0, #0x7c00` before each `bl bits`); no runtime
helper is called, so this is the compile-time conversion, not docs/bugs/half-round-carry-to-inf.md (lib/fp/soft/fp16.c).
out/h2.c (the same values through a non-constant float) is that runtime bug.

(`1.99999f16` literal goes through tccpp.c:6047/6194, same function.)

## Root cause
Pass: none (front end: constant conversion in cast.c:942 and the f16 literal in tccpp.c:6047/6194).
source/include/tcc.h:3286-3287 (`tcc_float_to_half_bits`): `if (kept == 0x400u) return sign | 0x7c00u;` with no test of `e`.

Missing condition: the carry to infinity applies only when e == 30; otherwise the result is `sign | ((e + 1) << 10)`.

## Regression lock
none

## Likely fix
Replace the return by: `if (kept == 0x400u) { e++; kept = 0; if (e >= 31) return sign | 0x7c00u; }` (or compute `sign | ((e << 10) + kept)` as tcc_double_to_bf16_bits does, which carries into the exponent and yields 0x7c00 at e == 30).

**Fix complexity:** S
