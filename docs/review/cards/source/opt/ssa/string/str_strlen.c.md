# source/opt/ssa/string/str_strlen.c

## `strlen_eval`

- hash: d573e13485
- status: draft
- report: strlen-fold-stack-buf-written-via-strchr-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether the strlen call at c->call_idx has a compile-time length: from a constant string argument or from a frame buffer's byte map, and returns it in *out_len.

**Needs.**
1. The call's result is used (is_valued) and param 0 is found.
2. A constant-string argument is not written between its definition and the call (ir_opt_eval_const_string).
3. For a frame buffer: the bytes up to the first NUL are all known at the call, and nothing can write them between the map and the call, on any path (loops included).
4. *out_len is the true strlen on every execution reaching the call.

**Checked by.**
1. lines 23-25.
2. const_eval.c: ir_opt_eval_const_string (not read; callee).
3. const_string_eval.c: ir_opt_eval_stack_strlen (sb_scan_forward, sb_range_undisturbed, sb_scan_block_backward); the address-escape check there has the open hole of the report (strchr result).
4. NOTHING in this function; rests on 2 and 3.

**Tried.**  Frame-buffer programs (out/a-h.c): later write in loop by constant and variable index, write via derived pointer, memset/memcpy partial fills, float/double/short/long long stores via union, strcat/memmove/snprintf/strncpy, conditional write after an earlier fold. Either not folded (conservative) or folded correctly; no difference found.

**Open.**  ir_opt_eval_const_string and the call-arg models (ir_opt_callee_arg_model) were not examined in depth; only the strchr report is known.

## `strlen_can_fold`

- hash: 9bc867a44f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wraps strlen_eval and discards the length.
**Needs.**  none beyond the types (same answer as strlen_fold's test: both call strlen_eval on the same context).
**Checked by.**  strlen_eval; pure, so agreeing with strlen_fold.
**Tried.**  nothing needed.
**Open.**  nothing.

## `strlen_fold`

- hash: 9d898ad555
- status: draft
- report: strlen-fold-stack-buf-written-via-strchr-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces the strlen call by `ASSIGN dest = imm32 len`, nopping its parameters.

**Needs.**
1. strlen_eval is true (length exact).
2. The dest operand stays, src1 becomes the int immediate, src2 cleared.
3. The call is the one whose params are nopped (ir_opt_nop_call_params) and nothing else uses those param instructions.
4. Result type: len fits int, call result is int/size_t (32-bit on ARM).

**Checked by.**
1. line 51.
2. lines 55-57 (ASSIGN has no src2; tcc_ir_set_src2 is a no-op then, IROP_NONE harmless).
3. call_params.c: ir_opt_nop_call_params (callee, not read in detail).
4. NOTHING; sizes are 32-bit on the target and the length is bounded by SB_TRACK_MAX or a string literal.

**Tried.**  out/c.c, g.c, h.c folded cases (judge ran 8 of 9 lines): output identical to hosts at all levels.

**Open.**  Side effects of the dropped call (none for strlen); call-site qualifying attributes were not examined.
