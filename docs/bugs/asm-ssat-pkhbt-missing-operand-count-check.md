# `thumb_ssat_opcode` and `thumb_pkhbt_opcode` ignore operand count and read uninitialized `ops[]`

**Status:** open · **Severity:** wrong code / silent UNDEFINED encoding · **Found:** 2026-12-15 (local review of `arm-thumb-asm.c`) · **Reported by:** Antigravity

## Summary

Neither `thumb_ssat_opcode` nor `thumb_pkhbt_opcode` checks the return value of `process_operands(s1, 3, ops)` against `3`. Omitting the third register operand (e.g. `ssat r0, #8`, `usat r0, #8`, `pkhbt r0, r1`) leaves `ops[2]` uninitialized on the stack and emits an encoding using stack garbage (e.g. `ssat r0, #8, r2` or UNDEFINED `0xeac10052`), instead of reporting an error as GNU `as` does.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c` and `arm-none-eabi-objdump -d`:

```c
void f(void) {
  __asm__ volatile("ssat r0, #8");
  __asm__ volatile("pkhbt r0, r1");
}
```

- `armv8m-tcc -c`: exits `0`, emitting `f302 0007 ssat r0, #8, r2` and `eac1 0052` (`@ <UNDEFINED> instruction: 0xeac10052`) using uninitialized `ops[2].reg`.
- `arm-none-eabi-as -march=armv8-m.main -mthumb`: rejects both (`Error: bad arguments to instruction -- ssat r0,#8` and `selected processor does not support pkhbt r0,r1`).

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:3746-3766` (`thumb_ssat_opcode`) and `arm-thumb-asm.c:3831-3867` (`thumb_pkhbt_opcode`):

Both declare `Operand ops[3];` without zero-initialization and drop the return count of `process_operands(s1, sizeof(ops) / sizeof(ops[0]), ops);` before indexing `ops[0]`, `ops[1]`, and `ops[2]` (contrast `thumb_tt` at line 3777 and `thumb_bitmanipulation_opcode` at line 3805).

## Regression lock

none.

## Likely fix

Capture `nb_ops = process_operands(...)`, reject `nb_ops < 3` with `expect("three operands")`, and validate operand kinds before calling `th_ssat` / `th_usat` / `th_pkhbt`.

**Fix complexity:** S
