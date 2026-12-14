# source/opt/flat/scalar/var_tmp_fwd.c

## `vtf_end`

- hash: eeef55cfca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the two bitmaps and the VtfState that vtf_begin allocated; no-op when pass_state is NULL.

**Needs.**  1. pass_state is NULL or the VtfState from vtf_begin (zero-initialised).
2. is_target / var_has_lea are NULL or owned malloc blocks, freed once.

**Checked by.**  1. var_tmp_fwd.c:112 (NULL guard); vtf_begin returns tcc_mallocz'd state; run_gens.c: tcc_ir_opt_run_stateful_gens calls end once and then clears pass_state.
2. begin sets them only by tcc_mallocz (is_target stays NULL when n<2); tcc_free(NULL) is safe.

**Tried.**  One program (out/vtf1.c, computed-goto label entered with a different V than the fall-through) to see whether vtf_begin's jump-target bitmap, which ignores address-taken labels, lets vtf_gen forward across the label: judged `same`. Other guards or the label shape stopped it; not a proof. That concern is in vtf_begin/vtf_gen, not in this function.

**Open.**  Whether address-taken-label / asm goto entries are really absent from is_target on some shape (only one program tried).

## `tcc_ir_opt_var_tmp_fwd_ex`

- hash: c4ca914451
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the VAR<-TEMP forwarding generators over the IR with vtf_ops state and returns the change count.

**Needs.**  1. ctx initialised (tcc_ir_opt_ctx_init).

**Checked by.**  1. caller tcc_ir_opt_var_tmp_fwd (var_tmp_fwd.c:287).

**Tried.**  nothing (no NOTHING).

**Open.**  nothing.

## `tcc_ir_opt_var_tmp_fwd`

- hash: 7c7585f704
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Null-safe wrapper: builds an IROptCtx, runs the _ex pass, frees the ctx, returns the change count.

**Needs.**  1. ir non-NULL or handled.
2. ctx freed after use (feature cache reset).

**Checked by.**  1. line 284.
2. line 289 tcc_ir_opt_ctx_free.

**Tried.**  nothing (no NOTHING).

**Open.**  nothing.

## `vtf_begin`

- hash: bb2588e8e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Builds the per-pass VtfState: a bitmap of instruction indices that are targets of JUMP/JUMPIF or switch-table entries/defaults, a flag for SET_CHAIN/INIT_CHAIN_SLOT in the function, and a bitmap of VAR positions whose address is taken by a LEA.

**Needs.**
1. is_target contains every index control can enter other than by fall-through, including hidden entries (label whose address is taken and reached by IJUMP, asm goto target, setjmp re-entry).
2. JUMP/JUMPIF target decoding yields an instruction index in the same numbering as the scan in the consumer (NOP-skipping, dest_u_imm32 meaning).
3. Switch table targets and default_target are all marked, for every table.
4. has_nested_or_chain is set if any chain op exists in the function.
5. var_has_lea has a bit for every VAR that is the src1 of a LEA; the bitmap is big enough for max_var_for_lea (alloc is (max+8)/8 bytes).
6. A LEA of a VAR through a non-src1 operand, or an address taken without LEA (stale/real addrtaken flag), is covered by the consumer's other guards.

**Checked by.**
1. NOTHING. Only JUMP/JUMPIF (lines 44-53) and switch tables (54-65) are marked; IJUMP targets, asm goto targets and setjmp return points are not read here. The consumer stops at IJUMP/SWITCH_TABLE/JUMP/JUMPIF but a hidden label reached from elsewhere inside the scan window is not stopped by anything seen in this function.
2. var_tmp_fwd.c:49 uses tcc_ir_op_dest_u_imm32; bounds checked at 50.
3. Lines 54-65, bounds checked at 60 and 63.
4. Lines 72-76.
5. Lines 79-84 and 90-101; size (max+8)/8 covers pos<=max.
6. NOTHING from this function (consumer lines 149-156 only act when interval->addrtaken is set).

**Tried.**
1. Computed goto with a label table and a store in the window (out/a1.c): same, but vtf_begin lines 56-64 and 79-84 did not run there, so little is proved. asm goto to a label after a store (out/a2.c, a4.c): same. setjmp (out/a3.c): unclean, the hosts disagree.
6. Address-taken VAR through a switch (out/b1.c): same; the LEA lines 79-84 never ran, so a VAR LEA was never seen.

**Open.**
Whether a hidden entry actually lies inside a scan window with a forwardable store is not shown: the programs may not have formed the pattern (the IR was not dumped). The has_nested_or_chain and var_has_lea paths (74-75, 79-84, 90-101) never ran. Nested functions are not host-valid C, so that path was not tried.
