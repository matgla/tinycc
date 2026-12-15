# `thumb_single_memory_transfer_literal_opcode` accepts `strd` PC-relative literal, skips `ldrd` `op1` register check, and emits `[pc, #0]` for numeric expressions

**Status:** open · **Severity:** accepts-invalid + wrong code · **Found:** 2026-12-15 (local review of `arm_thumb_asm__asm_sym_here_11`) · **Reported by:** Antigravity

## Summary

`thumb_single_memory_transfer_literal_opcode` accepts `strd r0, r1, label` (which has no PC-relative literal encoding in ARM Thumb-2, emitting UNPREDICTABLE `e9cf` with an `R_ARM_THM_PC12` relocation whose 12-bit writeback overflows `strd`'s 8-bit immediate into `rt2`), does not verify that `ldrd`'s second destination operand `op1` is a core register (`ldrd r0, #5, 1b` emits `ldrd r0, r5, [pc, #-4]`), and emits `[pc, #0]` when the target has `e.sym == NULL` (`ldr r0, 16`).

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c`, `arm-none-eabi-objdump -dr`, and `arm-none-eabi-as -march=armv8-m.main -mthumb`:

```c
void f_strd_lit(void)
{
    __asm__ volatile("strd r0, r1, 1f\n\t.balign 4\n\t1:\n\t.word 1, 2");
}

void f_ldrd_ldr(void)
{
    __asm__ volatile("1: ldrd r0, #5, 1b\n\tldr r0, 16");
}
```

- `armv8m-tcc -c`: exits `0`, emitting `e9cf 0100 strd r0, r1, [pc]` (`R_ARM_THM_PC12 L..1`), `e95f 0501 ldrd r0, r5, [pc, #-4]`, and `f8df 0000 ldr.w r0, [pc]`.
- `arm-none-eabi-as`: rejects all three (`cannot use register index with PC-relative addressing`, `ARM register expected`, `cannot represent T32_OFFSET_IMM relocation`).

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:2753-2812` (`thumb_single_memory_transfer_literal_opcode`) and `2925-2930` (`thumb_single_memory_transfer_opcode`):

- `thumb_single_memory_transfer_opcode` dispatches `TOK_ASM_strd` into `thumb_single_memory_transfer_literal_opcode`, which checks `op0` and handles `TOK_ASM_strd` at line 2806 without rejecting PC-relative `strd`.
- For `TOK_ASM_ldrd`, `op1` is never checked with `thumb_operand_is_register(op1.type)` (reading garbage `op1.reg` for immediates or VFP register numbers for `s1`).
- When `e.sym == NULL`, lines 2770-2785 leave `imm = 0` and emit `[pc, #0]` without a diagnostic.

## Regression lock

none.

## Likely fix

Reject `TOK_ASM_strd` in `thumb_single_memory_transfer_literal_opcode`, validate `thumb_operand_is_register(op1.type)` (and `op0.reg != op1.reg`, `!= R_PC`/`R_SP`) for `ldrd`, and reject or properly handle `e.sym == NULL` expressions.

**Fix complexity:** S
