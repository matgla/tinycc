# source/opt/util/volatile_access.c

## `tcc_ir_operand_names_volatile_var`

- hash: 48225e6539
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `op` encodes a valid `VAR` or `PARAM` vreg whose `IRLiveInterval` has `is_volatile` set.

**Needs.**
1. `ir != NULL`.
2. Every volatile-qualified local variable or parameter that has a `VAR`/`PARAM` vreg has `iv->is_volatile == 1` on its `IRLiveInterval`.
3. Callers that also handle volatile globals (`SYMREF`), volatile stack aggregates (`STACKOFF` with `vr == -1`), or volatile pointer dereferences (`VREG` `is_lval`) check `tcc_ir_instr_access_is_volatile` / `irop_access_is_volatile` as well.

**Checked by.**
1. Callers (`expr_equal.c:64,382`, `const_eval.c:118,298`, `gvn.c:1441,1547`, `iv_analysis.c:56`, `licm.c:1619`, `var_store_elim.c:359`, `dse.c:326`, `dce_common.c:22,24`) pass active `ir`.
2. `source/frontend/gen/sym/symtab.c:1410,1453` sets `iv->is_volatile = (type->t & VT_VOLATILE) != 0` for `VT_PARAM` and scalar `VT_LOCAL`/`VT_LLOCAL` `VAR`s (inline expansion dropping `VT_VOLATILE` on parameters is open report `inline-expansion-drops-volatile-parameter.md`).
3. Callers in `dse.c:326`, `licm.c:1619`, `dce_common.c:20`, `var_store_elim.c:358`, `gvn.c:1482` pair it with `tcc_ir_instr_access_is_volatile` / `tcc_ir_access_is_volatile`; `ir_opt_pure_expr_equal_impl` omits the `irop_access_is_volatile` half (see `ir_opt_pure_expr_equal_impl` above).

**Tried.**
- `t01_xor_cancel_deref_store.c`, `t04_insert_before_loop0.c`, `t07_gsym_cse_insert.c`, `t11_expr_eq_coverage.c`, `t12_expr_eq_more.c`, `t14_insert_realloc_and_volatile_idx.c`, `t15_expr_eq_imm_and_struct.c`, `t16_gsym_realloc_switch.c`, `t20_copy_fwd_big.c`: `same` (all 6 of 6 lines ran).

**Open.**  Nothing.

## `tcc_ir_instr_access_is_volatile`

- hash: 975727687a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when `ir->func_has_volatile_access` is set and instruction `q` accesses memory via a volatile-marked operand (base of `LOAD/STORE_{INDEXED,POSTINC}`, or an `is_lval` `dest`/`src1`/`src2` without `IROP_AUX_NONVOLATILE`).

**Needs.**
1. `ir != NULL`, `q != NULL`, and `ir->func_has_volatile_access` is set whenever any volatile access (including volatile struct/complex copies) occurs in the function.
2. `LOAD_INDEXED`, `LOAD_POSTINC`, `STORE_INDEXED`, `STORE_POSTINC` cannot carry an unchecked volatile lvalue in `src1` (stored value of `STORE_*`) or `src2` (index of `LOAD_*/STORE_*`).
3. Instructions with a 4th operand (`TCCIR_OP_MLA`'s `accum`) cannot carry an unchecked volatile lvalue in `accum`.
4. Callers that delete or merge instructions reading volatile `VAR`/`PARAM`s with `is_lval == 0` (e.g., `CMP P0, #0` on a volatile parameter) also check `tcc_ir_operand_names_volatile_var` (or `tcc_ir_instr_access_is_volatile` checks non-lval `VAR`/`PARAM`s).

**Checked by.**
1. `source/ir/tccir_operand.c:762` and `source/frontend/gen/store/vstore.c:681,807` set `func_has_volatile_access = 1`.
2. Lines 39-50 return `irop_access_is_volatile` on the base operand (`src1` for `LOAD_*`, `dest` for `STORE_*`) and never inspect `src1` of `STORE_INDEXED`/`STORE_POSTINC` or `src2` (`index`, which `gens_fusion.c:502` allows to be `is_local && is_lval`: NOTHING).
3. Lines 52-70 check only `has_dest`, `has_src1`, `has_src2`; `TCCIR_OP_MLA` `accum` (`operand_base + 3`) is NEVER checked (NOTHING, though `gens_fusion.c:297` rejects `is_lval` `accum` on 32-bit `MLA`).
4. Lines 55, 61, 67 require `is_lval`; `dce_common.c:22-24` and `dse.c:326` check `tcc_ir_operand_names_volatile_var` separately, whereas `orphan_cmp_elim.c:109` and `redundant_cmp.c:71` do NOT (NOTHING; IR dump of `t05_volatile_ops.c` confirmed `orphan_cmp_elim` deleted `CMP P0,#0` from `(void)(x == 0)` on `volatile int x`).

**Tried.**
- `t05_volatile_ops.c`, `t11_expr_eq_coverage.c`, `t14_insert_realloc_and_volatile_idx.c`, `t15_expr_eq_imm_and_struct.c`: `same` (all 23 of 23 lines ran across `t14` and `t15`).

**Open.**  Effects of deleting a volatile `CMP` (`orphan_cmp_elim`) or `STORE_INDEXED` with volatile `src1`/`src2` (`dse`) are not observable in single-threaded RAM stdout under `judge` without MMIO/ISR.
