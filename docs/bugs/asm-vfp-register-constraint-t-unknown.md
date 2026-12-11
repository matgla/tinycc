# ARM inline asm rejects the VFP register constraint "t": "unknown constraint 't'"

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-10 (Sonnet review of `th_vneg_f`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
GCC's ARM constraint `t` puts a `float` operand in a single-precision VFP register (s0-s31). tcc's inline assembler
has no VFP register class for operands: `constraint_priority` stops with `unknown constraint 't'`, and
`asm_compute_constraints` has no case for it either. Every program that passes a float to inline asm in an
S register fails to compile, even with a hard-float target where such registers exist.

## Reproducer
```c
// float-abi: hard
// expect: -2.50
#include <stdio.h>
__attribute__((noinline)) float neg(float a)
{
  float r;
  __asm__ volatile("vneg.f32 %0, %1" : "=t"(r) : "t"(a));
  return r;
}
int main(void)
{
  printf("%.2f\n", (double)neg(2.5f));
  return 0;
}
```
(out/tcon.c)

| | result |
|---|---|
| arm-none-eabi-gcc -O1 -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 | builds: `vneg.f32 s0, s0` |
| tcc -O0, -O2 (any level) | `tcon.c:7: error: unknown constraint 't'` |

The error comes from the asm statement check in the front end, so every level fails the same way.

## Root cause
Pass: none (inline asm front end).
source/backend/arch/arm/thumb/arm-thumb-asm.c:703-728, `constraint_priority`: no case for `t` (nor `w`, the
double-register class), falls to `default: tcc_error("unknown constraint '%c'")` at line 727;
`asm_compute_constraints` (lines 963-1052) only allocates core registers, immediates and memory.
Missing condition: the VFP register constraints `t` (and `w`) are not supported at all. Not the same cause as
asm-constraint-k-l-unknown.md (K/L are allocated by asm_compute_constraints but missing from constraint_priority only);
fixing that one does not fix this.

## Regression lock
none

## Likely fix
Add a VFP register class to the inline asm operand allocator for hard float (allocate from s0-s15 not clobbered,
load the input with vmov/vldr, store the output back), and `t`/`w` cases in `constraint_priority` and
`asm_compute_constraints`; with soft float, reject with a clear "needs a VFP target" message.

**Fix complexity:** M
