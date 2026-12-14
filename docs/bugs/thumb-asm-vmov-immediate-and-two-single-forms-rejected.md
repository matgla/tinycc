# ARM inline asm refuses `vmov.f32 sN, #imm` and the two-single `vmov` forms

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-11 (Sonnet review of `thumb_vmov_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
tcc's Thumb inline assembler knows only five `vmov` shapes (S<-S, D<-D, Rt<->Sn, D<-Rt,Rt2, Rt,Rt2<-D).
Three valid FPv5-SP forms stop the compile:

| asm | tcc error | GNU as (`-mcpu=cortex-m33`, `.fpu fpv5-sp-d16`) |
|-----|-----------|------------------------------------------------|
| `vmov.f32 s2, #1.0` | `invalid number syntax` | `eeb7 1a00` vmov.f32 s2, #1.0 |
| `vmov s0, s1, r0, r1` | `unsupported three-operand combination for vmov` | `ec41 0a10` |
| `vmov r0, r1, s0, s1` | `unsupported three-operand combination for vmov` | `ec51 0a10` |

(The four-operand forms are reported as "three-operand" because `process_operands` is called with a
maximum of 3 and stops before the fourth.)

## Reproducer
Pack programs out/x1.c, out/x2.c, out/x4.c (judge verdict `error` at tcc -O0, every level). x1.c:

```c
#include <stdio.h>
// float-abi: hard
// expect: 1065353216
__attribute__((noinline)) unsigned f(void){
  unsigned o;
  __asm__ volatile("vmov.f32 s2, #1.0\n vmov %0, s2" : "=r"(o) : : "s2");
  return o;
}
int main(void){ printf("%u\n", f()); return 0; }
```

x2.c: `"vmov s0, s1, %1, %2\n vmov %0, s1"` (expect 7); x4.c: `"vmov s0, %2\n vmov s1, %3\n vmov %0, %1, s0, s1"`
with two `=&r` outputs (expect 12).

| build | x1 | x2 | x4 |
|-------|----|----|----|
| GNU as | assembles | assembles | assembles |
| tcc -O0/-O1/-O2/-Os (`-mfloat-abi=hard -mfpu=fpv5-sp-d16`) | `x1.c:8: error: invalid number syntax` | `error: unsupported three-operand combination for vmov` | same as x2 |

## Root cause
Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c`, `thumb_vmov_opcode` (3039-3095):
- 3048-3049: `Operand ops[3]` / `process_operands(s1, 3, ops)`: a fourth operand is never parsed, so the
  `Rt, Rt2, Sm, Sm1` and `Sm, Sm1, Rt, Rt2` forms reach the three-operand branch and fail at 3069.
- No branch takes an immediate; the `#1.0` floating constant is not even parsed: the asm operand parser goes
  through the integer expression reader, which reports `invalid number syntax` (source/frontend/tccasm.c:239).
- thop_vfp.h declares only `th_vmov_register`, `th_vmov_gp_sp`, `th_vmov_2gp_dp`: there is no encoder for
  VMOV (immediate) or VMOV (two GP registers to two single registers).

Missing condition: **every VMOV form of the FPv5-SP instruction set is accepted** (immediate, and
two GP registers <-> two consecutive single registers).

## Regression lock
None.

## Likely fix
Parse up to four operands; add `th_vmov_2gp_2sp` (T1 `ec4x/ec5x 0a1x`, Sm and Sm+1 consecutive, refuse
otherwise) and `th_vmov_imm` (VFPExpandImm: accept a float constant whose value is ±(16..31)/16 × 2^(-3..4),
refuse others). The `#float` operand needs a float-literal path in the asm operand parser.

**Fix complexity:** M
