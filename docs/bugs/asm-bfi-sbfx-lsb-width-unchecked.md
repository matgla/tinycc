# `thumb_bitmanipulation_opcode` passes unchecked `lsb` and `width` for `bfi` / `sbfx`, encoding UNPREDICTABLE or wrapped widths

**Status:** open · **Severity:** wrong code / accepts invalid assembly · **Found:** 2026-12-15 (local review of `arm-thumb-asm.c`) · **Reported by:** Antigravity

## Summary

`thumb_bitmanipulation_opcode` passes `ops[2].e.v` (`lsb`) and `ops[3].e.v` (`width`) directly to `th_bfi` / `th_sbfx` without verifying `0 <= lsb <= 31`, `1 <= width`, or `lsb + width <= 32`. Out-of-range bit-field bounds such as `bfi r0, r1, #30, #8` and `sbfx r0, r1, #0, #33` assemble without error into UNPREDICTABLE (`msb < lsb`) or silently wrapped width (`width & 31` -> `#1`) machine code.

## Reproducer

Tested with `./libs/tinycc/armv8m-tcc -c` and `arm-none-eabi-objdump -d`:

```c
void f(void) {
  __asm__ volatile("bfi r0, r1, #30, #8");
  __asm__ volatile("sbfx r0, r1, #0, #33");
}
```

- `armv8m-tcc -c`: exits `0`, emitting `f361 7085 bfi r0, r1, #30, #4294967272` (`msb < lsb`, UNPREDICTABLE) and `f341 0000 sbfx r0, r1, #0, #1` (width `33` masked in the 5-bit `widthm1` field to `1`).
- `arm-none-eabi-as -march=armv8-m.main -mthumb`: rejects both (`Error: bit-field extends past end of register` and `Error: immediate value out of range`).

## Root cause

`source/backend/arch/arm/thumb/arm-thumb-asm.c:3799-3829` (`thumb_bitmanipulation_opcode`):

After checking operand count and immediate token kind (`L3805-3819`), lines 3824 and 3826 pass `ops[2].e.v` and `ops[3].e.v` directly to `th_bfi` and `th_sbfx` with no range validation on `lsb`, `width`, or `lsb + width`.

## Regression lock

none.

## Likely fix

Check `lsb < 0 || lsb > 31 || width < 1 || lsb + width > 32` in `thumb_bitmanipulation_opcode` (using `int64_t` / signed bounds before casting to `uint32_t`) and call `tcc_error` when out of range.

**Fix complexity:** S
