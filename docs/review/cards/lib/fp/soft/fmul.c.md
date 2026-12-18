## `__aeabi_fmul`

- hash: 8fde334f98
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes IEEE-754 binary32 `a * b` in round-to-nearest-even with gradual underflow to subnormals.

**Needs.**

1. If either `a` or `b` is NaN, returns a NaN before checking `0 * inf` or multiplying.
2. `inf * 0` and `0 * inf` return NaN; `inf * finite_nonzero` and `inf * inf` return `inf` with sign `a_sign ^ b_sign`; `0 * finite` returns `0` with sign `a_sign ^ b_sign`.
3. Subnormals use effective exponent `1` (not `0`) and no implicit bit; normals get `FLOAT_IMPLICIT_BIT`.
4. `product = (uint64_t)a_mant * b_mant` is nonzero (`clz64` defined), normalized to leading bit 46 (`adj = 46 - lead`) without dropping bits when `adj == -1`, and narrowed to `uint32_t` with `SFP_GRS` (`3`) guard/round/sticky bits before rounding.
5. `sfp_round_pack_float` performs a single round-to-nearest-even after gradual underflow, handles subnormal-to-normal carry, and clamps overflow (`exp >= 0xFF`) to signed infinity.

**Checked by.**

1. `fmul.c:30-39` (`is_nan_f(a_bits)`, `is_nan_f(b_bits)`).
2. `fmul.c:42-68` (`is_inf_f` with `is_zero_f` check returning `0x7FC00000U`, else `make_float(result_sign, 0xFF, 0)`, then `is_zero_f` returning `make_float(result_sign, 0, 0)`).
3. `fmul.c:72-79` (`a_exp != 0 ? a_mant |= FLOAT_IMPLICIT_BIT : a_exp = 1`, likewise for `b`).
4. `fmul.c:82, 90-102` (`clz64(product)` safe since zeroes already returned; `adj in [-1, 46]`; `sfp_shr_sticky64(product, -adj)` for `adj < 0`; `sfp_shr_sticky64(product, 20)` keeps leading bit at 26 and folds bits 20..0 into sticky bit 0).
5. `fmul.c:104` calling `soft_common.h:253-305` (`sfp_round_pack_float`; `1 - exp <= 172` and `sfp_shr_sticky32` guards `shift >= 32`).

**Tried.**

- `out/atk_fmul.c`: tested signed zeroes, `inf * 0`, `inf * nonzero`, `NaN * 0`, `min_sub * FLT_MAX`, subnormal-to-normal carry, `lead == 46` vs `47`, halfway tie-to-even with sticky=0/1 in both normal and subnormal ranges, gradual underflow, and overflow (`same`, `49 of 49 lines of __aeabi_fmul ran`).

**Open.**  Nothing.
