# `cbz_emit` computes the i bit of CBZ/CBNZ as `val >> 5` instead of `val >> 6`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-21 (reading `thop_branch.c` while fixing `asm-cbz-forward-label-addend-dropped`) · **Reported by:** muse-glimmer

## Summary
`cbz_emit` in `source/backend/arch/arm/thumb/thop_branch.c` encodes the
CBZ/CBNZ offset with `i = (val >> 5) & 1`, where `val` is a byte offset.
The offset field is `i:imm5` scaled by 2, so `i` is bit 5 of `val >> 1`,
i.e. `(val >> 6) & 1`.  Every offset of 32 bytes or more is encoded wrong:
32 bytes becomes 96, 66 bytes becomes 2.  Offsets below 32 encode correctly,
which is why no in-tree caller shows it (all pass 0 or a small skip).

## Reproducer
Unit level, `tests/unit/arm/armv8m/test_thop_branch.c`:
`th_cbz(0, 32, 0)` should be `0xb120` (imm6 = 16) but returns `0xb380`
(imm6 = 48, offset 96); `th_cbz(0, 0x42, 0)` should be `0xb308`
(imm6 = 33) but returns `0xb108` (offset 2).  The existing unit tests
`test_cbz_basic` / `test_cbz_various_offsets` pin the wrong values.

## Root cause
`source/backend/arch/arm/thumb/thop_branch.c:cbz_emit`: `i = (val >> 5) & 1;`
should be `i = (val >> 6) & 1;` (or compute `imm6 = val >> 1` first, as
`th_patch_call` in `arm-thumb-emit.c` does).  `imm5 = (val >> 1) & 0x1f` is
already correct.

## Regression lock
`tests/unit/arm/armv8m/test_thop_branch.c` (`test_cbz_basic`,
`test_cbz_various_offsets`) -- they pin the wrong encodings and must be
corrected with the fix.

## Likely fix
Change the shift in `cbz_emit` to `>> 6`, correct the two unit tests, and
add a case with an offset in 32..126.  This is the compiler-generated
`th_cbz` path; it is distinct from the inline-asm `label+N` addend drop
(`asm-cbz-forward-label-addend-dropped.md`), whose assembler fix
deliberately encodes the addend from a `th_cbz(..., 0)` skeleton instead
of relying on `cbz_emit`'s `imm`.
