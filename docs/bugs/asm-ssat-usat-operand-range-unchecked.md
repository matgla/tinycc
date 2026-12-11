# Inline asm `ssat`/`usat`: out-of-range saturation and shift operands are silently encoded as another instruction (`asr #0` becomes `ssat16`)

**Status:** open · **Severity:** correctness (valid asm miscompiled; invalid asm accepted) · **Found:** 2026-12-11 (Sonnet review of `th_ssat`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`thumb_ssat_opcode` passes the saturation immediate and the shift straight to `th_ssat`/`th_usat`, and the encoder
masks each value into its field with no range check. `ssat Rd, #imm, Rn, asr #0`, which GNU as accepts and assembles
as plain `ssat Rd, #imm, Rn`, becomes `ssat16` (sh=1 with a zero shift field is the SSAT16/USAT16 encoding): valid
source, wrong result, no diagnostic. Operands GNU as rejects (`#0`/`#33` for ssat, `#32` for usat, `lsl #32`,
`asr #32`, Rn = SP/PC) are accepted and wrapped into a different valid instruction.

## Reproducer

`out/e_asr0.c` (valid asm):
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  int r;
  __asm__ volatile("ssat %0, #8, %1, asr #0" : "=r"(r) : "r"(x));
  return r;
}
int main(void) { printf("%d\n", f(0x50003)); return 0; }
```

| | output |
|---|---|
| GNU as (`ssat r0, #8, r1` = `f301 0007`) expected | 127 |
| tcc -O0 (judge `o0`) | 327683 |
| tcc -O1 | 327683 |

Encodings, `void f(void){ __asm__("<insn>"); }`, `armv8m-tcc -ccompat -w -O0 -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`
+ `arm-none-eabi-objdump -d`; GNU: `arm-none-eabi-as -march=armv8-m.main+dsp`:

| insn | GNU as | tcc emits |
|---|---|---|
| `ssat r0, #8, r1, asr #0` | `f301 0007` ssat r0, #8, r1 | `f321 0007` **ssat16** r0, #8, r1 |
| `ssat r0, #8, r1, asr #32` | Error: shift expression is too large | `f321 0007` ssat16 |
| `ssat r0, #0, r1` | Error: immediate value out of range | `f301 001f` ssat r0, #32, r1 |
| `ssat r0, #33, r1` | Error: immediate value out of range | `f301 0000` ssat r0, #1, r1 |
| `ssat r0, #-1, r1` | Error: immediate value out of range | `f301 001e` ssat r0, #31, r1 |
| `usat r0, #32, r1` | Error: immediate value out of range | `f381 0000` usat r0, #0, r1 |
| `ssat r0, #8, r1, lsl #32` | Error: shift expression is too large | `f301 0007` (lsl #0) |
| `usat r0, #4, r1, lsl #40` | Error: shift expression is too large | `f381 2004` usat r0, #4, r1, lsl #8 |
| `ssat r0, #8, sp` | Error: r13 not allowed here | `f30d 0007` |
| `ssat r0, #8, pc` | Error: r15 not allowed here | `f30f 0007` |

`out/b_imm0.c` (`ssat %0, #0, %1`, x=1000) is judged `o0` (expected 0 per the program's comment; tcc prints 1000 because
it ran `ssat #32`); there the bug is the missing diagnostic.

## Root cause

Pass: none (inline assembler). `source/backend/arch/arm/thumb/arm-thumb-asm.c:3355-3375` (`thumb_ssat_opcode`) does
no range check on `ops[1].e.v` or `shift`; `source/backend/arch/arm/thumb/thop_bitfield.c:74-82` (`th_ssat` stores
`imm - 1`, `th_usat` stores `imm`) and the shapes `THOP_SHAPE_T32_SSAT_LSL/ASR`, `USAT_LSL/ASR`
(`thop_shapes_def.h:196-247`) mask the values into their fields and set no Rn constraint.

Missing condition: ssat imm in 1..32, usat imm in 0..31, LSL amount 0..31, ASR amount 1..31 (ASR #0 must be encoded
as LSL #0, as GNU as does, or rejected), Rd and Rn not SP/PC.

## Regression lock

none.

## Likely fix

In `thumb_ssat_opcode`: `tcc_error` on an out-of-range immediate or shift amount, turn `asr #0` into `lsl #0`, reject
SP/PC operands (or add `rn_con` register constraints to the four shapes).

**Fix complexity:** S
