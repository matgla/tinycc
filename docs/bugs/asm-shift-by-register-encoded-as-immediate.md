# Inline asm: a shift by a register (`pkhbt r0, r1, r2, lsl r3`, `add r0, r1, r2, lsl r3`) is accepted and encoded as a shift by the register's number

**Status:** open · **Severity:** correctness (wrong code from inline asm that gas rejects; missing error) · **Found:** 2026-12-10 (Sonnet review of `pkhbt_emit`) · **Reported by:** Sonnet 5.5 (Claude Code) (finding, read off `armv8m-tcc -c`), claude-opus-5-5 (verification, program)

## Summary
Thumb-2 has no register-shifted register operand except in `mov`/`lsl`/... (MOV with a register shift) itself.
GNU as rejects `pkhbt r0, r1, r2, lsl r3` and `add r0, r1, r2, lsl r3` ("expression too complex"). tcc accepts both
and encodes `lsl #3`: the shift amount is the register's NUMBER. No diagnostic, every -O level (the assembler is
level-independent).

## Reproducer
`out/asm-shift-by-register-encoded-as-immediate.c` (diagnostics mode, judge `o0`):

```c
// diag: -Wall
void f(void)
{
  __asm__ volatile("pkhbt r0, r1, r2, lsl r3"); // expect-error: shift
  __asm__ volatile("add r0, r1, r2, lsl r3"); // expect-error: shift
}
```

| | result |
|---|---|
| arm-none-eabi-as -march=armv8-m.main+dsp | `Error: expression too complex -- 'pkhbt r0,r1,r2,lsl r3'` |
| tcc -O0, -O1, -O2, -Os | no diagnostic; objdump: `eac1 00c2 pkhbt r0, r1, r2, lsl #3`, `eb01 00c2 add.w r0, r1, r2, lsl #3` (`and` gives `ea01 00c2 and.w ... lsl #3` the same way) |

(The out-of-range immediates `pkhbt ... lsl #32` -> LSL #0 and `pkhtb ... asr #33` -> ASR #1 that the card lists are
NOT part of this report: gas encodes them the same way.)

## Root cause
Pass: none (inline assembler). arm-thumb-asm.c `asm_parse_optional_shift`, lines 1863-1867: a register after the
shift kind gives `shift.mode = THUMB_SHIFT_REGISTER, shift.value = op.reg`. Only `th_mov_reg` (thop_mov.c:57) and
the extend path (arm-thumb-asm.c:4116) look at `shift.mode`; every other consumer takes `shift.value` as the
immediate amount: `pkhbt_emit` (thop_dsp.c:40-43) and, by the objdump above, the data-processing register forms
(`add`, `and`: which encoder drops the mode is inferred from the output, not traced).

Missing condition: a shift with `mode == THUMB_SHIFT_REGISTER` is valid only for the MOV-shift forms; every other
instruction must reject it.

## Regression lock
none.

## Likely fix
In the asm operand dispatch, reject `shift.mode == THUMB_SHIFT_REGISTER` (tcc_error "shift by a register is not
allowed for '%s'") for every instruction other than `mov`/`movs` (and the shift mnemonics, which take the register as
an operand, not a shift); or make `asm_parse_optional_shift` take a flag saying whether a register shift is allowed.

**Fix complexity:** S
