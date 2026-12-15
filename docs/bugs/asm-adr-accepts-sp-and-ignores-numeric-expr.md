# `thumb_adr_opcode` accepts `adr sp, label` (UNPREDICTABLE `r13`) and emits `#0` for constant numeric offsets

**Status:** open · **Severity:** accepts-invalid + wrong code · **Found:** 2026-12-15 (local review of `arm_thumb_asm__asm_sym_here_11`) · **Reported by:** Antigravity

## Summary

`thumb_adr_opcode` does not reject `sp` (`R_SP`, `r13`) as the destination register of `adr`, silently emitting an UNPREDICTABLE `subw sp, pc, #imm` instruction. In addition, when the target operand is a constant numeric expression (`e.sym == NULL`, e.g. `adr r0, 16`), `thumb_adr_opcode` skips offset calculation and emits `add r0, pc, #0`.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c`, `arm-none-eabi-objdump -d`, and `arm-none-eabi-as -march=armv8-m.main -mthumb`:

```c
void f_adr_sp(void)
{
    __asm__ volatile("1:\n\tnop\n\tadr sp, 1b");
}

void f_adr_num(void)
{
    __asm__ volatile("adr r0, 16");
}
```

- `armv8m-tcc -c` on `f_adr_sp`: exits `0`, emitting `f2af 0d04 subw sp, pc, #4` (ARMv8-M UNPREDICTABLE for `Rd == 13`); `arm-none-eabi-as` rejects `Error: r13 not allowed here`.
- `armv8m-tcc -c` on `f_adr_num`: exits `0`, emitting `a000 add r0, pc, #0`; `arm-none-eabi-as` emits `f20f 000c addw r0, pc, #12`.

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:2335-2371` (`thumb_adr_opcode`):

- Neither `thumb_adr_opcode` nor `th_adr_imm` rejects `op.reg == R_SP` (nor `R_PC` consistently across wide/narrow forms).
- Lines 2351-2358 only compute `jump_addr` inside `if (e.sym)`; when `e.sym == NULL`, `jump_addr` remains `0` and is encoded directly as `#0`.

## Regression lock

none.

## Likely fix

Reject `op.reg == R_SP || op.reg == R_PC` in `thumb_adr_opcode` with `tcc_error`, and compute `jump_addr = (int)(e.v - (ind & -4) - 4)` when `e.sym == NULL` (or reject unsupported non-symbolic targets if intended).

**Fix complexity:** S
