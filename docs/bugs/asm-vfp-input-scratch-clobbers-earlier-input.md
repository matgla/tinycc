# Hard float: an inline-asm "r" input that lives in an S register is moved through a scratch GPR that is an earlier input's register

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `vmov_gp_sp_emit`, program by the verifier) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
With `-mfloat-abi=hard`, two `float` values passed to an inline asm statement as `"r"` inputs
are both read from VFP registers. Each is moved to its GPR through a scratch register, and the
scratch chosen for the second input is the register the first input was just loaded into, so
the first input is overwritten: both asm operands get the second value. Every level.

## Reproducer
out/r3.c (judge verdict `o0`; out/r2.c, a larger program with the same pattern in `lt()`, is
`o0` too):

```c
// float-abi: hard
#include <stdio.h>
// expect: 7f800000
__attribute__((noinline)) unsigned x(float a, float b)
{
  unsigned d;
  __asm__("eor %0, %1, %2" : "=r"(d) : "r"(a), "r"(b));
  return d;
}
int main(void) { printf("%x\n", x(1.0f, 2.0f)); return 0; }
```

| build | output |
|---|---|
| stated (0x3f800000 ^ 0x40000000) | `7f800000` |
| tcc -O0 / -O1 / -O2 / -Os (hard float, fpv5-sp-d16) | `0` |

-O0 and -O1 code of `x` (identical):
```
vmov.f32 s2, s0
vmov.f32 s0, s1
vmov     r1, s2      @ a -> scratch r1
mov      r0, r1      @ %1 = r0 = a
vmov     r0, s0      @ b -> scratch r0: a is lost
mov      r1, r0      @ %2 = r1 = b
eor.w    r0, r0, r1  @ b ^ b = 0
```
Integer inputs, or floats under `-mfloat-abi=soft` (already in GPRs), are not affected.

## Root cause
Pass: none (backend, inline-asm operand loading). arm-thumb-asm.c:580 loads each input with
`tcc_gen_mach_load_to_reg(dest, &mop)`. tcc_gen_mach_load_to_reg (arm-thumb-gen.c:877) has
no `MACH_OP_VFP_REG` case; the `default:` fallback (arm-thumb-gen.c:966-975) calls
`mach_ensure_in_reg(&ctx, op, 1u << dest_reg)`, whose VFP_REG case (arm-thumb-gen.c:565-570)
takes `mach_alloc_scratch(ctx, excl)` with only `dest_reg` excluded, `vmov`s the S register
into that scratch, and the caller then `mov`s it to dest. The scratch may be the register of
an input loaded before (r0 above, seen in the disassembly). Missing condition: an asm input
load must not write any register but its destination (the comment above
tcc_gen_mach_load_to_reg promises exactly that); a VFP_REG source should be `vmov`ed straight
into dest_reg.

## Regression lock
none

## Likely fix
Add `case MACH_OP_VFP_REG:` to tcc_gen_mach_load_to_reg emitting
`th_vmov_gp_sp(dest_reg, op->u.reg.r0, 1)` (and the DP / pair form for a double in a D
register on a DP FPU), so no scratch is used. Check the other fallback kinds for the same
scratch hazard.

**Fix complexity:** S
