# source/opt/flat/fusion/cmp_hi_only.c

## `chi_cond_ok`

- hash: 33234bec3a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `tok` is one of the four strict inequalities (`TOK_ULT`, `TOK_UGE`, `TOK_LT`, `TOK_GE`) that are invariant under dropping the low-word compare against a constant with zero low half.

**Needs.**  none beyond the types (`tok` is a `TOK_*` condition code; returning 0 skips the optimization).

**Checked by.**  `cmp_hi_only.c:71-74` (trivial token predicate).

**Tried.**  none (trivial); exercised by `out/cmp_hi_only_test.c`, `out/cmp_hi_only_phi.c`, `out/volatile_cmp_test.c` (`2/2` lines ran).

**Open.**  none

## `tcc_ir_opt_cmp_hi_only`

- hash: 05232ffa5a
- status: draft
- report: orig-index-still-shared-at-codegen.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets `ZH64_CMP_HI` in `ir->zero_half64[q->orig_index]` for a 64-bit `CMP` against an immediate whose low 32 bits are zero when every flag consumer after it up to the first non-`NOP`/`ASSIGN`/flag-reader instruction checks a `chi_cond_ok` condition.

**Needs.**
1. `q->op == TCCIR_OP_CMP`, `src1` is `IROP_BTYPE_INT64`, `src2` is an `IROP_BTYPE_INT64` immediate whose low 32 bits are 0.
2. Every instruction reading the flags set by `q` (skipping `NOP` and `ASSIGN` which must preserve APSR flags) is `SETIF`, `JUMPIF`, or `SELECT` with an immediate condition satisfying `chi_cond_ok`, and at least one reader exists.
3. No flag reader on a taken edge of `JUMPIF` reads `q`'s flags after the scan stops.
4. `src1` is not a `volatile` 64-bit memory read whose low-word load `arm-thumb-alu.c:545-569` (`lo_plan = HALF_DEAD`) would skip.
5. `q->orig_index` is valid (`>= 0`, `< zero_half64_len`) and not shared with another `CMP` whose condition is not `chi_cond_ok`.

**Checked by.**
1. `cmp_hi_only.c:87,92-98`.
2. `cmp_hi_only.c:106-128` (`readers > 0`, `chi_cond_ok`).
3. `redundant_cmp.c:79` refuses to delete 64-bit `CMP`s (`irop_is_64bit(k1) || irop_is_64bit(k2)`), so no taken-edge reader lacks its own `CMP`.
4. **NOTHING** checks `tcc_ir_access_is_volatile(ir, tcc_ir_op_get_src1(ir, q))`; `vol_cmp_hi` disassembly confirmed frontend/passes keep volatile `ldrd` in a separate `LOAD` into a `TEMP` before `CMP`.
5. `cmp_hi_only.c:89,138`; **NOTHING** prevents `orig_index` aliasing (open report `orig-index-still-shared-at-codegen.md`).

**Tried.**  `out/cmp_hi_only_test.c`, `out/cmp_hi_only_phi.c`, `out/volatile_cmp_test.c` (`same`, up to 34/42 lines ran, including `ASSIGN` phi copies, `SELECT`, `JUMPIF`, `SETIF`, signed/unsigned, and `volatile` disassembly check showing `ldrd` preserved).

**Open.**  none
