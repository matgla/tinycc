# Inline asm refuses the half-precision and fixed-point `vcvt` forms

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-14 (Sonnet review of `asm_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`vcvtb.f32.f16` / `vcvtt.f16.f32` stop with `vcvt: unsupported conversion`; the fixed-point
`vcvt.f32.s32 s0, s0, #2` stops with `end of line expected`. GNU as (cortex-m33,
fpv5-sp-d16) assembles them (`eeb2 0a40`, `eeb3 0ac0`, `eeba 0acf`).

## Reproducer
out/vcvtb.c and out/vcvtfix.c (judge verdict `error`):

```c
// float-abi: hard
// expect: 40200000
#include <stdio.h>
__attribute__((noinline)) static unsigned f(unsigned half)
{
  unsigned r;
  __asm__ volatile("vmov s0, %1\n\tvcvtb.f32.f16 s0, s0\n\tvmov %0, s0" : "=r"(r) : "r"(half) : "s0");
  return r;
}
int main(void)
{
  printf("%x\n", f(0x4100u));
  return 0;
}
```

```c
// float-abi: hard
// expect: 40200000
#include <stdio.h>
__attribute__((noinline)) static unsigned f(int v)
{
  unsigned r;
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.s32 s0, s0, #2\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
  return r;
}
int main(void)
{
  printf("%x\n", f(10));
  return 0;
}
```

| build | result |
|---|---|
| stated | `40200000` |
| tcc -O0, -O1, -O2, -Os | `error: vcvt: unsupported conversion from f16 to f32` / `error: end of line expected` |

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c `asm_opcode` line 4370 sends all `vcvt*` to
`thumb_vcvt_opcode`, which parses exactly two operands (lines 3447-3453) and knows no `f16` type
(`th_vcvt_convert`, thop_vfp.c).

Missing condition: every VCVT form of FPv5-SP must be parsed and encoded.

## Regression lock
none

## Likely fix
Add the `b`/`t` half-precision encodings and the three-operand fixed-point encoding.

**Fix complexity:** M
