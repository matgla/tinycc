# Inline asm `vmrs APSR_nzcv, fpscr` is refused: "first operand must be a general-purpose register"

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-10 (Sonnet review of `th_vmrs`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
`vmrs APSR_nzcv, fpscr` is the usual way to hand a VFP compare (`vcmp.f32`) to the core flags; GNU as and gcc
take it (encoding `eef1 fa10`, Rt = 15). tcc's inline assembler only accepts a register operand there, so every
program with the idiom fails to compile. The encoder `th_vmrs` (thop_vfp.c:428) can already emit it: Rt = 15 is the
APSR_nzcv form, and tcc does emit `eef1 fa10` for the (non-GNU) spelling `vmrs pc, fpscr`.

## Reproducer
```c
// float-abi: hard
// expect: 1 0
#include <stdio.h>
__attribute__((noinline)) int lt(float a, float b)
{
  int r;
  __asm__ volatile("vmov s0, %1\n\t"
                   "vmov s1, %2\n\t"
                   "vcmp.f32 s0, s1\n\t"
                   "vmrs APSR_nzcv, fpscr\n\t"
                   "ite mi\n\t"
                   "movmi %0, #1\n\t"
                   "movpl %0, #0"
                   : "=r"(r) : "r"(a), "r"(b) : "cc", "s0", "s1");
  return r;
}
int main(void)
{
  printf("%d %d\n", lt(-1.0f, 2.0f), lt(3.0f, 2.0f));
  return 0;
}
```

| | result |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m33 -mfloat-abi=hard -mfpu=fpv5-sp-d16 | builds; `vmrs APSR_nzcv, fpscr` = `eef1 fa10` |
| tcc -O0, -O1, -O2, -Os | `vmrs_nzcv.c:16: error: vmrs: first operand must be a general-purpose register` |

Judge verdict: `error` (tcc -O0). The same program with `vmrs %0, fpscr` + `lsr %0, %0, #31` (out/h3.c) builds and
runs right at every level.

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c:3139-3143, `thumb_vmrs_opcode`: the first operand is parsed with
`parse_operand` and must satisfy `thumb_operand_is_register`; the name `APSR_nzcv` is never looked for.
Missing condition: a first operand spelled `APSR_nzcv` (any case) must be taken as Rt = 15.
Side observation: `vmrs pc, fpscr` and `vmrs sp, fpscr` are accepted and encoded with
Rt = 15 / 13 (`eef1 da10`); GNU as rejects `vmrs sp, fpscr` ("r13 not allowed here"), Rt = 13 is UNPREDICTABLE.

## Regression lock
none

## Likely fix
In `thumb_vmrs_opcode`, before `parse_operand`, test the token for `APSR_nzcv` (case-insensitive), skip it and use
rt = 15; reject sp (and pc, which GNU writes as APSR_nzcv) as a plain register.

**Fix complexity:** S
