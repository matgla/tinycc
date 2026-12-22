# Flat fusion ADD `#imm` interposers take `*(int *)ADDR` for the offset

**Status:** open · **Severity:** correctness (miscompile, unconfirmed) · **Found:** 2026-12-22 (reading the `IROP_TAG_IMM32` sites in `source/opt/flat/fusion/` while fixing `deref-indexed-takes-dereferenced-constant-for-offset.md`) · **Reported by:** muse-glimmer

## Summary

A read of a constant address is an `IMM32` operand with `is_lval`: the immediate
is the address, not the value stored there.  Three flat fusions take an
`IMM32` operand of an `ADD` as a constant offset without checking `!is_lval`,
so `base + *(int *)ADDR` would be folded as `base + ADDR` (the read dropped,
the address used as the offset), the same defect fixed for `deref_indexed`,
`disp` fusion and the ARM target gens in
`deref-indexed-takes-dereferenced-constant-for-offset.md`.  No reproducer was
made; reachability was not proven for any of the three sites.

## Root cause

- `source/opt/flat/fusion/indexed_chain.c`, the `ADD`/`SUB` branch (lines
  77-80): `irop_get_tag(add_src2) == IROP_TAG_IMM32` /
  `irop_get_tag(add_src1) == IROP_TAG_IMM32` without `!is_lval`.  The
  `new_base.is_lval` check at line 88 guards the base side only.
- `source/opt/flat/fusion/lea_fold.c`, the `lea_vr + #K` interposer (lines
  370-375): the vreg side is checked `!a1.is_lval` / `!a2.is_lval`, but the
  `IMM32` side is not.
- `source/opt/flat/fusion/lea_rmw_fold.c`, the `av + #K` interposer (lines
  169-173): same shape as `lea_fold.c`.

## Regression lock

None.

## Likely fix

Require `!is_lval` on the `IMM32` operand at each of the three sites, as in
the `!is_lval` guards added to `source/opt/ssa/memory/deref_indexed.c`,
`source/opt/flat/fusion/gens_fusion.c`, `source/opt/flat/fusion/disp.c` and
`source/backend/arch/arm/ssa_opt_arm.c` for the same defect.
