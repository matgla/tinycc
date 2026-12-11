# Inline asm DSP ops accept pc/sp operands: `uxtab16 r0, pc, r2` / `smlabb r0, r1, r2, pc` silently become another instruction

**Status:** open · **Severity:** correctness (invalid asm accepted, a different instruction emitted) · **Found:** 2026-12-10 (Sonnet review of `thumb_dsp_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (finding), claude-opus-5-5 (verification)

## Summary

`thumb_dsp_opcode` checks only that each operand is a register, never which one. GNU as rejects r15 (and r13) in
every DSP register operand ("r15 not allowed here"). tcc accepts them; where the 0b1111 field selects a different
encoding (Rn of the SXTAB16/UXTAB16 forms, Ra of the SMLAxy/SMLAD/... forms), it silently assembles the other
instruction, so the accumulate is dropped with no diagnostic.

## Reproducer

`void f(void){ __asm__("<insn>"); }`, `armv8m-tcc -ccompat -w -O0 -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`, then
`arm-none-eabi-objdump -d`; GNU: `arm-none-eabi-as -march=armv8-m.main+dsp`:

| insn | GNU as | tcc emits |
|---|---|---|
| `uxtab16 r0, pc, r2` | Error: r15 not allowed here | `fa3f f082` = `uxtb16 r0, r2` (no add) |
| `sxtab16 r0, pc, r2` | Error: r15 not allowed here | `fa2f f082` = `sxtb16 r0, r2` |
| `smlabb r0, r1, r2, pc` | Error: r15 not allowed here | `fb11 f002` = `smulbb r0, r1, r2` (no accumulate) |
| `smlad r0, r1, r2, pc` | Error: r15 not allowed here | `fb21 f002` = `smuad r0, r1, r2` |
| `qadd pc, r1, r2` | Error: r15 not allowed here | `fa82 ff81` (UNPREDICTABLE) |
| `qadd r0, sp, r2` | Error: r13 not allowed here | `fa82 f08d` |
| `sadd16 r0, r1, pc` / `sadd16 r0, r1, sp` | Error | accepted |
| `smlabb r0, r1, r2, sp`, `uxtab16 r0, sp, r2` | Error | accepted |

Already rejected ("invalid operands", by the encoder's field checks): pc in the LONG forms (`smlalbb`), in EXTEND16
(`sxtb16 r0, pc`), SAT16 (`ssat16 r0, #8, pc`), and pc as Rd/Rn/Rm of SMLAxy or Rd/Rm of UXTAB16.

`out/dsp_pc_alias.c` (`smlabb %0, %1, %2, pc` in a function) is judged `same` (prints 0 because `smulbb` 3*3 = 9);
no host builds ARM asm, so the evidence is the encoding above. `smlalbb r0, r0, r2, r3` (RdLo == RdHi) is accepted by
GNU as too: not part of this bug.

## Root cause

Pass: none (inline assembler). `source/backend/arch/arm/thumb/arm-thumb-asm.c:4082-4091` (`thumb_dsp_opcode`):
the operand loop tests only `thumb_operand_is_register`. The shapes used by `th_dsp_reg3` / `th_dsp_reg4` /
`th_dsp_extend16` (`thop_dsp.c`) do not restrict Rd/Rn/Rm of REG3/QARITH, Ra of REG4, nor Rn of EXTADD16, because
0b1111 there is a legal encoding of the alias instruction.

Missing condition: a register operand of a DSP instruction must not be PC or SP.

## Regression lock

none.

## Likely fix

In the loop at 4082, `expect("register other than sp or pc")` (or tcc_error) when a register operand is `R_SP`/`R_PC`
(number 13/15).

**Fix complexity:** S
