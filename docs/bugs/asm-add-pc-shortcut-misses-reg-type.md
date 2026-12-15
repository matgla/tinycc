# `thumb_data_processing_opcode` `add Rd, pc, #imm` shortcut forgets `ops[1].type == OP_REG32`

**Status:** open · **Severity:** accepts-invalid + wrong code · **Found:** 2026-12-15 (local review of `arm_thumb_asm__asm_sym_here_11`) · **Reported by:** Antigravity

## Summary

The `add Rd, pc, #imm` shortcut in `thumb_data_processing_opcode` checks `ops[1].reg == R_PC` without verifying `ops[1].type == OP_REG32` (nor `ops[0].type == OP_REG32`). As a result, invalid instructions whose second operand has register number `15` or uninitialized `reg == 15` — such as `add r0, s15, #4`, `add r0, p15, #4`, `add r0, c15, #4`, or `add r0, #15, #4` — silently assemble as `adr r0, #4` (`a001`).

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c`, `arm-none-eabi-objdump -d`, and `arm-none-eabi-as -march=armv8-m.main -mfpu=fpv5-sp-d16 -mthumb`:

```c
void f_add_s15(void)
{
    __asm__ volatile("add r0, s15, #4");
}
```

- `armv8m-tcc -c`: exits `0`, emitting `a001 add r0, pc, #4`.
- `arm-none-eabi-as`: rejects with `Error: constant expression expected -- 'add r0,s15,#4'`.

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:4178-4186` (`thumb_data_processing_opcode`):

```c
if ((token == TOK_ASM_add || token == TOK_ASM_addw || token == TOK_ASM_sub || token == TOK_ASM_subw) &&
    operand_count == 3 && ops[1].reg == R_PC && ops[2].type == OP_IMMEDIATE)
```

`ops[1].type` is never checked to be `OP_REG32` (nor `ops[0].type == OP_REG32`), so any operand kind with `reg == 15` (`s15`, `c15`, `p15`) takes the PC-relative `add`/`sub` path before `thumb_generate_opcode_for_data_processing` runs.

## Regression lock

none.

## Likely fix

Require `ops[0].type == OP_REG32 && ops[1].type == OP_REG32` (and disallow `R_PC`/`R_SP` as `ops[0]` where invalid) on the `R_PC` shortcut at `arm-thumb-asm.c:4178-4186`.

**Fix complexity:** S
