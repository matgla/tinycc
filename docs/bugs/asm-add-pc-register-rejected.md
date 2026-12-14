# Inline asm `add pc, rm` is refused as a malformed `adr`

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-13 (Sonnet review of `thumb_generate_opcode_for_data_processing`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The two-operand form is copied to `ops = {pc, pc, rm}`, then `ops[1].reg == R_PC` selects the `adr` alias, which
demands an immediate. `add pc, rm` (the 16-bit T2 register branch, used in jump tables) never reaches the encoder.

## Reproducer
```c
#include <stdio.h>
// expect: 7
__attribute__((noinline)) static int f(int a)
{
  int r;
  __asm__ volatile("mov r2, #0\n\t" "add pc, r2\n\t" "nop\n\t" "mov %0, %1" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
  return r;
}
int main(void) { printf("%d\n", f(7)); return 0; }
```
Judge verdict `error` at -O0 (`out/addpc.c`): `second operand must be an immediate for adr expected`. GNU as
assembles `add pc, r1` (and `add pc, pc, r1`) to `448f`. The assembler does not depend on the -O level.
The stated output is right: with the instruction written as the halfword GNU as emits (`.short 0x4497`,
`out/v_addpc_word.c`) tcc prints `7` at every level.

## Root cause
Pass: none (inline assembler).
`source/backend/arch/arm/thumb/arm-thumb-asm.c:thumb_data_processing_opcode` (3790-3806): the alias is chosen by
`token == TOK_ASM_add && ops[1].reg == R_PC` alone.

Missing condition: the `adr` alias applies only when the third operand is an immediate (and `ops[1]` is a register).

## Regression lock
none

## Likely fix
Take the alias only when `thumb_operand_is_immediate(ops[2].type)`; otherwise fall through to `th_add_reg`, then
check that its T2 shape accepts Rd = PC (`THOP_SHAPE_T16_ADD_T2`, thop_shapes_def.h:160; not tried). `add r0, pc, r1`,
which GNU as refuses, must stay an error.

**Fix complexity:** S
