# source/opt/ssa/string/const_string_fold.c

## `ensure_index_built`

- hash: 708e06a041
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Fills g_by_id from the handler registry once. Trivial.

**Needs.**  none beyond the types (ids in range checked at line 46; ids unique, verified by reading the registry).

**Checked by.**  line 46

**Tried.**  Nothing: no program (compile-time table, single-threaded compiler).

**Open.**  nothing

## `const_string_fold_core`

- hash: bce327921b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Walks the calls, resolves a library string builtin by name, and runs the matching handler's can_fold/fold, marking the vreg index stale after each fold. Deciding (dispatch only; the facts live in the handlers).

**Needs.**  1. The callee is the library function, not a same-named user function.
2. The id is in range and has a handler.
3. The vreg index is not stale when a handler queries it after a fold.
4. Loop bound and instruction pointer stay valid when a fold edits the IR.
5. ctx may be NULL; handlers must cope.

**Checked by.**  1. ir_opt_helper_table_name returns NULL for unit-local functions, then id 0/NULL name.
2. id bounds and g_by_id lookup check.
3. dirty after each fold.
4. NOTHING here: relies on handlers' fold not reallocating or reordering instructions in ways that break compact_instructions (q is re-read each iteration; next_instruction_index re-read in loop guard).
5. comment before const_string_fold_core; each handler's duty (strcpy_prepare checks c->ssa).

**Tried.**  p1.c (strlen/strcmp of constant strings and a local buffer, mixed): judged same, 25 of 30 lines ran. Not run: a user-defined strlen, fortify, a fold.

**Open.**  Handler correctness (can_fold/fold) partially audited below; 4 is not tested against a fold that inserts instructions.

## `tcc_ir_ssa_opt_const_string_fold`

- hash: c23a4623c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the core with the SSA context and rebuilds use chains if anything changed. Trivial.

**Needs.**  none beyond the types (rebuild after any change).

**Checked by.**  `if (changes) tcc_ir_ssa_opt_rebuild(ctx);`

**Tried.**  Nothing beyond p1.c; the rebuild line not reached (no fold happened).

**Open.**  nothing

## `strfold_finish_imm32`

- hash: 293dc3ff9b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09 (merged into const_string_fold.c 2026-12-17)
- kind: rewrites

**Says.**  Turns the valued string/mem builtin call into `ASSIGN dest = imm32 val` and NOPs its parameter instructions.

**Needs.**  1. call_idx is a FUNCCALLVAL with a dest.
2. params of this call only are removed.
3. src2 cleared, imm is int.

**Checked by.**  1. Only invoked by integer handlers (`DEFINE_STRFOLD_INT`) after `eval` verified `is_valued`.
2. `call_params.c: ir_opt_nop_call_params` matches call id.
3. `tcc_ir_set_src1_imm32` and `tcc_ir_set_src2(..., IROP_NONE)`.

**Tried.**  strlen / strcmp / strspn folded cases in corpus and unit tests: same at all levels.

**Open.**  nothing

## `strfold_finish_sym_or_null`

- hash: c4f67cb414
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09 (merged into const_string_fold.c 2026-12-17)
- kind: rewrites

**Says.**  Replaces a pointer-returning string/mem search call by `ASSIGN` of NULL (`imm 0`) when `off < 0`, or of symref `&sym + addend + off` after NOPping call params.

**Needs.**  1. Evaluation succeeded with matching symref base and byte offset.
2. Not found gives null pointer: imm32 0 (vreg=-1, val=0).
3. Found gives symref with `sr->addend + off`, preserving sym/flags/non-lval address.
4. `sr` fields are read before `tcc_ir_pool_add_symref` may realloc.

**Checked by.**  1. Guarded by `DEFINE_STRFOLD_SYM` calling `eval`.
2. `irop_make_imm32(-1, 0, IROP_BTYPE_INT32)`.
3. `!sr` guard + `irop_make_symref`.
4. Arguments evaluated before `tcc_ir_pool_add_symref` call.

**Tried.**  memchr / strchr / strrchr / strstr / strpbrk folded cases: same at all levels.

**Open.**  nothing

## `strlen_eval`

- hash: d573e13485
- status: draft
- report: strlen-fold-stack-buf-written-via-strchr-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether the strlen call at c->call_idx has a compile-time length: from a constant string argument or from a frame buffer's byte map, and returns it in *out_len.

**Needs.**  1. The call's result is used (is_valued) and param 0 is found.
2. A constant-string argument is not written between its definition and the call (`ir_opt_eval_const_string`).
3. For a frame buffer: the bytes up to the first NUL are all known at the call, and nothing can write them between the map and the call, on any path (loops included).
4. *out_len is the true strlen on every execution reaching the call.

**Checked by.**  1. `if (!c->is_valued)` and `ir_opt_get_call_param_operand`.
2. `const_eval.c: ir_opt_eval_const_string`.
3. `const_string_eval.c: ir_opt_eval_stack_strlen`; the address-escape check there has the open hole of the report (strchr result).
4. NOTHING in this function; rests on 2 and 3.

**Tried.**  Frame-buffer programs (out/a-h.c): identical to hosts or not folded.

**Open.**  `ir_opt_eval_const_string` and `ir_opt_callee_arg_model`; only the strchr report is known.

## `strcmp_family_eval`

- hash: cbbdc5e9f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether a strcmp/strncmp/memcmp call has constant arguments and returns its result (strncmp/memcmp with n == 0 give 0 whatever the pointers are).

**Needs.**  1. The call's value is used (is_valued) and params 0, 1 (and 2) are found.
2. Both pointers are known read-only NUL-terminated bytes at the call.
3. For n > 0 the n bytes read lie inside the known string, including its NUL.
4. n is an exact constant.
5. The folded int is acceptable to the caller (sign only is guaranteed by C).

**Checked by.**  1. `is_valued` and `ir_opt_get_call_param_operand` checks.
2. `ir_opt_eval_const_string`.
3. `n > (uint64_t)strlen(s1) + 1 || n > (uint64_t)strlen(s2) + 1`.
4. `ir_opt_eval_const_u64`.
5. Exact byte difference returned via `ir_opt_fold_*_result`.

**Tried.**  out/p1.c, out/p2.c: judge said "same", no miscompile.

**Open.**  Internals of `ir_opt_eval_const_string` / `ir_opt_eval_const_u64` on 64-bit host pointers.

## `memchr_eval`

- hash: 7efa2589e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a valued memchr call with constant n, constant needle and a constant string at a SYMREF, returns the match index (or -1 = NULL) and the symref operand.

**Needs.**  1. Call is valued.
2. arg0 resolves to unmodified const string `s` at `sym+addend`.
3. n is constant and `n <= strlen(s)+1`.
4. needle compared as unsigned char.
5. `sym` is a plain address SYMREF.

**Checked by.**  1. `if (!c->is_valued)`.
2. `ir_opt_eval_const_string` + `ir_opt_eval_const_string_operand` + tag `SYMREF`.
3. `n > (uint64_t)strlen(s) + 1` check.
4. `(unsigned char)needle` in `ir_opt_fold_memchr_offset`.
5. Tag check only; relies on `const_string_eval` for `is_lval`.

**Tried.**  out/c.c, out/d.c (judge "same").

**Open.**  Alias modification before call (evaluator contract).

## `search_eval`

- hash: cfc283cb1f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the string-literal symref plus the index of the first/last match of `(unsigned char)c` in the constant string arg0 (-1 if absent; NUL counts), or 0 when nothing is known.

**Needs.**  1. Valued call and both params fetched.
2. c is constant (low byte used).
3. arg0 is a non-lval address of a constant NUL-terminated read-only string whose SYMREF addend matches `s`.

**Checked by.**  1. `is_valued` and `ir_opt_get_call_param_operand`.
2. `ir_opt_eval_const_u64` and `(unsigned char)chv`.
3. `ir_opt_eval_const_string` + `ir_opt_eval_const_string_operand` + `IROP_TAG_SYMREF`.

**Tried.**  out/a1.c, a3.c: matched host at -O1/-O2 (unfolded runtime `__tcc_strchr` covered by `strchr-char-conversion.md`).

**Open.**  Weak or aliased const objects.

## `strstr_off`

- hash: 41c3518652
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte offset of the first match of t in s; 0 for empty t; -1 if none.

**Needs.**  1. s, t are NUL-terminated.
2. empty needle gives 0 like C.

**Checked by.**  1. `search2_eval` gets strings from rodata symref.
2. `if (t[0] == '\0') return 0;`.

**Tried.**  a1, a2, a3: same.

**Open.**  nothing

## `strpbrk_off`

- hash: 24463b8aa2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte offset of the first char of s in set t, -1 if none (also for empty t).

**Needs.**  1. NUL-terminated s, t.

**Checked by.**  1. caller guarantee as above.

**Tried.**  a1, a3: same.

**Open.**  nothing

## `search2_eval`

- hash: f805b0e4d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Succeeds when the call is valued and both args are constant strings and arg0 resolves to a SYMREF; yields that symref and the offset.

**Needs.**  1. Valued call.
2. s and t are immutable NUL-terminated strings.
3. sym is a SYMREF denoting the same address as s.

**Checked by.**  1. `is_valued`.
2. `ir_opt_eval_const_string`.
3. `ir_opt_eval_const_string_operand` + `IROP_TAG_SYMREF`.

**Tried.**  a1/a2/a3: same.

**Open.**  weak/ifunc link-time overrides; out-of-bounds ADD addends.

## `strcpy_prepare`

- hash: 6e14fbcb47
- status: draft
- report: strcpy-block-copy-unaligned-source-symbol.md, eval-stack-const-string-ignores-byte-overwrite.md
- by: Antigravity, 2026-12-16 (merged into const_string_fold.c 2026-12-17)
- kind: fact

**Says.**  Decides whether a `strcpy(dst, src)` call can fold into `TCCIR_OP_BLOCK_COPY(out_dst, out_src, out_size)` and computes the destination stack slot, source `.rodata` symbol reference, and byte count `len + 1`.

**Needs.**
1. `c->ir` and `c->call_idx` name a `FUNCCALLVAL`/`FUNCCALLVOID` of library `strcpy`/`__tcc_strcpy`, and arguments 0 (`dst`) and 1 (`src`) exist.
2. `dst` is a direct local stack-slot address (`IROP_TAG_STACKOFF`, `!dst.is_lval`, `!irop_is_llocal(dst)`), not vreg spill-slot metadata (`irop_get_vreg(dst) == -1`), and not a stack-passed parameter (`!dst.is_param`).
3. The runtime address of `dst` is 4-byte aligned (so `STM`/`STRD` in `tcc_gen_machine_block_copy_mop` does not fault).
4. `src` evaluates to a NUL-terminated constant string in read-only memory (`src_sym`) of length `len >= 0` whose bytes `0..len` equal the runtime contents of `src` at the call (and `src_sym` has no unrelocated bytes).
5. The runtime address of `src_sym` (`symbol address + sr->addend`) is 4-byte aligned (so `LDM` in `tcc_gen_machine_block_copy_mop` does not fault).
6. If `c->is_valued`, the call's return value (if any) has no uses, because `BLOCK_COPY` defines no result vreg.
7. `dst` and `src_sym` do not overlap, and `len + 1` is positive and fits in `int`.

**Checked by.**
1. `const_string_fold_core` resolves library callee and dispatches here; `ir_opt_get_call_param_operand` fetches args 0 and 1.
2. Checks `irop_get_tag(dst) != IROP_TAG_STACKOFF || dst.is_lval`.
3. Checks `(irop_get_stack_offset(dst) & 3) != 0`.
4. Calls `ir_opt_eval_const_string` + `ir_opt_eval_const_string_operand` or `ir_opt_eval_stack_const_string`, checking `len < 0`.
5. Checks `sr != NULL` and `(sr->addend & 3) == 0`; symbol alignment is NOTHING (`strcpy-block-copy-unaligned-source-symbol.md`).
6. Checks `rv = tcc_ir_op_dest_vreg(...)`; if `rv != -1`, requires `c->ssa != NULL`, `vi = ssa_opt_vinfo(c->ssa, rv)`, and `vi->use_count == 0`.
7. `ir_opt_get_constant_string_from_symref` requires non-`SHF_WRITE`, `len >= 0`.

**Tried.**
`p1`..`p10`: same, except `p9_stack_src_modified.c` (`eval-stack-const-string-ignores-byte-overwrite.md`).

**Open.**
Whether `FUNCCALLVAL` can ever reach `strcpy_prepare` with `dest` having `vreg == -1` and `is_lval == 1`.

## `strcpy_can_fold`

- hash: c856bd7127
- status: draft
- report: none
- by: Antigravity, 2026-12-16 (merged into const_string_fold.c 2026-12-17)
- kind: fact

**Says.**  Forwards `c` to `strcpy_prepare` with temporary outputs to report whether the `strcpy` call at `c->call_idx` can fold to `TCCIR_OP_BLOCK_COPY`.

**Needs.**
1. `c` is a valid `StrFoldCtx *`, and `strcpy_prepare` returns 1 only when all folding preconditions hold.

**Checked by.**
1. Calls `strcpy_prepare(c, &dst, &src, &size)` directly.

**Tried.**
Covered by `p1_param_struct.c`..`p10_pca_dst_is_param.c`.

**Open.**
Nothing beyond `strcpy_prepare`.

## `strcpy_fold`

- hash: 4ed12e825b
- status: draft
- report: none
- by: Antigravity, 2026-12-16 (merged into const_string_fold.c 2026-12-17)
- kind: rewrites

**Says.**  Rewrites a foldable `strcpy` call at `c->call_idx` into `TCCIR_OP_BLOCK_COPY(dst, src, size)` and NOPs its `FUNCPARAM*` instructions.

**Needs.**
1. `c->ir` and `c->call_idx` denote a `FUNCCALL*` for which `BLOCK_COPY(dst, src, size)` is sound and the return value has no uses.
2. All `FUNCPARAMVAL`/`FUNCPARAMVOID` instructions for this call precede `c->call_idx`, are NOPed, and belong to no other call.
3. The 3-operand pool block (`dst`, `src`, `size` as `IMM32` with `IROP_BTYPE_INT32`) is valid for `TCCIR_OP_BLOCK_COPY`, and surviving instruction flags remain valid.
4. Returns `1` when folded and `0` when declined, and the caller invalidates/rebuilds vreg index and SSA state.

**Checked by.**
1. Calls `strcpy_prepare(c, &dst, &src, &size)`.
2. Calls `ir_opt_nop_call_params(c->ir, c->call_idx)`.
3. Appends `dst`, `src`, `irop_make_imm32(-1, size, VT_INT)` to the pool and overwrites `q->op` and `q->operand_base`.
4. `const_string_fold_core` dirties vreg index and `tcc_ir_ssa_opt_const_string_fold` calls `tcc_ir_ssa_opt_rebuild`.

**Tried.**
`p3`, `p4`, `p7`, `p8`, `p10`.

**Open.**
Nothing.
