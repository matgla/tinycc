# ARM inline asm refuses `vldr`, `vstr`, `vabs`, `vsqrt`: "known instruction expected"

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-10 (Sonnet review of `vfp_ldst_emit`, program by the verifier) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
tcc's Thumb inline assembler has no `vldr` / `vstr` (and no `vabs` / `vsqrt`) mnemonic: an asm
statement using them stops the compile with `asm_opcode: unknown token vldr` / `error: known
instruction expected`. GNU as (`arm-none-eabi-as -mcpu=cortex-m33`, `.fpu fpv5-sp-d16`)
assembles all four (`ed90 7a01` vldr s14,[r0,#4]; `ed80 7a00` vstr s14,[r0];
`eeb0 7ae7` vabs.f32; `eeb1 7ae7` vsqrt.f32). The encoders exist (th_vldr / th_vstr through
vfp_ldst_emit, used by the code generator for HFA arguments), only the asm parser lacks them.

## Reproducer
out/r5.c (judge verdict `error`):

```c
// float-abi: hard
#include <stdio.h>
// expect: 3.500
// expect: 2.000
__attribute__((noinline)) float load2(const float *p)
{
  float r;
  __asm__("vldr s14, [%1, #4]\n\tvmov %0, s14" : "=r"(r) : "r"(p) : "s14", "memory");
  return r;
}
__attribute__((noinline)) void store0(float *p, float v)
{
  __asm__("vmov s14, %1\n\tvstr s14, [%0]" : : "r"(p), "r"(v) : "s14", "memory");
}
int main(void)
{
  float a[2] = {1.0f, 3.5f};
  printf("%.3f\n", (double)load2(a));
  store0(a, 2.0f);
  printf("%.3f\n", (double)a[0]);
  return 0;
}
```

| build | result |
|---|---|
| stated (GNU as assembles the asm) | `3.500`, `2.000` |
| tcc, every level | `asm_opcode: unknown token vldr` / `r5.c:10: error: known instruction expected` |

`vldr.32` / `vldr.f32`, `vldr s14, [r0]`, `vstr s14, [r0]`, `vabs.f32 s14, s15`,
`vsqrt.f32 s14, s15` in a one-line asm statement fail the same way (checked with
`armv8m-tcc -mfloat-abi=hard -mfpu=fpv5-sp-d16 -c`).

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c, asm_opcode
(~4179-4210) dispatches the VFP mnemonics by name: vmov, vadd/vsub/vmul/vdiv/vneg, vcmp,
vmrs, vmsr, vcvt (plus vpush/vpop and vldm/vstm by token); anything else falls to the
`default:` at ~4413-4420, which prints `unknown token` and calls `expect("known
instruction")`. Missing condition: the parser must accept the VFP load/store and the other
VFPv5 data-processing mnemonics that the target's encoders (thop_vfp.c TH_VLDR_SP / TH_VSTR_SP)
already have.

## Regression lock
none

## Likely fix
Add `vldr` / `vstr` (Sd/Dd, `[Rn{, #±imm}]`, imm a multiple of 4 up to 1020, and the
`=label`/PC forms if wanted) calling th_vldr / th_vstr, and table entries plus parser cases for
`vabs`, `vsqrt` (and the fused `vfma`/`vfms`, `vmla`/`vmls`, `vmax/vminnm`, `vrint*` of
FPv5 as a follow-up).

**Fix complexity:** M
