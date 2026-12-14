# `long long` to `__bf16` rounds twice (through `double`), constant and runtime

**Status:** open · **Severity:** correctness (rounding; C leaves the direction implementation-defined outside Annex F, gcc rounds once) · **Found:** 2026-12-13 (review of gen_cast) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An integer is converted to bf16 through double. That is exact for 32-bit integers only. A 64-bit value just above a bf16 half-way point loses its low bit in the double, becomes a tie and rounds down.

## Reproducer
`out/bfll2.c` (the hosts here do not build it: clang -m32 crashes, so the output is stated; the expected value is the nearest bf16, 2^62 + 2^55, computed by hand; x86-64 gcc -O0 and -O2 print it twice, x86-64 clang -O0 folds to it but its run-time conversion gives tcc's value):

```c
// expect: 4647714815446351872.0
// expect: 4647714815446351872.0
#include <stdio.h>
__attribute__((noinline)) float rt(long long v) { return (float)(__bf16)v; }
int main(void)
{
  float k = (float)(__bf16)((1LL << 62) + (1LL << 54) + 1);
  float r = rt((1LL << 62) + (1LL << 54) + 1);
  printf("%.1f\n", (double)k);
  printf("%.1f\n", (double)r);
  return 0;
}
```

tcc -O0, -O1, -O2, -Os: `4611686018427387904.0` twice (judge verdict `o0`).

## Root cause
Pass: none (front end). `source/frontend/gen/type/cast.c:464` (`bf16_const_bits`) and `:487-488` (`gen_cvt_bf16_runtime`): 64-bit integers go through `double`. The comments give the int32 argument and apply it to all integers.

Missing condition: the step through double is valid only when the integer is exact in a double.

## Likely fix
For 64-bit sources call a direct helper (`__floatdibf` / `__floatundibf`, to be added to the runtime), and fold with the same single rounding.

**Fix complexity:** M
