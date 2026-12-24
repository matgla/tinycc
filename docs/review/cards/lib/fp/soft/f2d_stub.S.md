## `__aeabi_f2d`

- hash: 8f7444aabb
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Tail-branches to `__aeabi_f2d_bits` to convert the soft-float binary32 argument in `r0` to a binary64 result in `r0:r1`.

**Needs.**

1. None beyond the soft-float AAPCS types (`float` passed in `r0` as raw IEEE-754 binary32 bits matching `uint32_t bits`, `double` returned in `r0:r1`, matching `dconv.c:__aeabi_f2d_bits`).

**Checked by.**

1. `f2d_stub.S:14` (`b.w __aeabi_f2d_bits`, preserving `r0` and `lr`) and `dconv.c:165` (`double __aeabi_f2d_bits(uint32_t bits)`).

**Tried.**

- `out/atk_f2d.c`: tested `(double)f` and explicit `__aeabi_f2d(f)` on `±0.0f`, all 23 subnormal bit positions, `±max_subnormal`, `FLT_MIN`, `±1.0f`, `±FLT_MAX`, `±inf`, `±qNaN` (`same`, `1 of 1 lines of __aeabi_f2d ran`).

**Open.**  Nothing.
