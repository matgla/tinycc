# source/opt/util/call_params.c

## `ir_opt_get_call_param_operand`

- hash: ee4ffe71b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns src1 of the nearest earlier PARAM of this call with index param_idx, 0 if none.

**Needs.**  1. call_idx is a CALL op.
2. PARAM ops of this call carry its call id and no other call reuses the id.
3. The caller treats failure as unknown.

**Checked by.**  1. lines 22-27.
2. Scan back from a call for PARAM ops with the call's id; call ids are unique per call (function.c: next_call_id++; unrolling refuses calls, loop_unroll.c:483).
3. tu_func_summary.c: memcpy summary falls back to unknown size; const_string_calls.c: continue.

**Tried.**  p1.c, p2.c (memcmp/strncmp/strlen at -O1+): same.

**Open.**  Whether any pass clones calls keeping the id was not fully traced (loop_rotate, jump_thread).

## `ir_opt_get_call_param_index`

- hash: f0376b3c25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same scan, returns the IR index of the PARAM, -1 if none.

**Needs.**  1. as operand getter: CALL op, unique call id.
2. -1 handled by callers.

**Checked by.**  1. lines 59-67, Scan back from a call for PARAM ops with the call's id; call ids are unique per call (function.c: next_call_id++; unrolling refuses calls, loop_unroll.c:483).
2. licm.c, mem_inline.c: skip or return 0 on <0.

**Tried.**  Not reached by my programs. out/p3.c (Opus; memcmp with n a local 1 and through an inline wrapper, memcpy(x, x, 4), a dead memset local, a struct passed by value to a static function, at -O1+): same, the function ran.

**Open.**  Callers (licm, mem_inline, narrow) not reviewed.

## `ir_opt_nop_call_params`

- hash: 9dd3d3c434
- status: draft
- report: orphan-cmp-elim-drops-volatile-flag-compare-argument.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  NOPs every PARAM op before the call that carries the call's id.

**Needs.**  1. Call op.
2. Call ids unique (else params of an earlier twin call are removed).
3. The caller has dealt with side effects of param operands.

**Checked by.**  1. lines 94-99.
2. Scan back from a call for PARAM ops with the call's id; call ids are unique per call (function.c: next_call_id++; unrolling refuses calls, loop_unroll.c:483).
3. NOTHING here: orphan_cmp_elim.c passes volatile args (known).

**Tried.**  No program ran it; orphan-cmp volatile case is an open report. out/p3.c (Opus; memcmp with n a local 1 and through an inline wrapper, memcpy(x, x, 4), a dead memset local, a struct passed by value to a static function, at -O1+): same, the function ran.

**Open.**  Other caller block_copy_init.c not reviewed.

## `ir_opt_nop_call_param`

- hash: 3bb42afdbb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  NOPs the PARAM with index param_idx of the call.

**Needs.**  1. Call op.
2. Unique call id.
3. The caller then removes the arg from the call (argc, callee) consistently.

**Checked by.**  1. lines 125-130.
2. Scan back from a call for PARAM ops with the call's id; call ids are unique per call (function.c: next_call_id++; unrolling refuses calls, loop_unroll.c:483).
3. const_string_calls.c: argc reduced at line 96, but only if change_callee_sym succeeded (line 94-95).

**Tried.**  p1.c did not reach it (memcmp(...,1) was folded earlier). out/p3.c (Opus; memcmp with n a local 1 and through an inline wrapper, memcpy(x, x, 4), a dead memset local, a struct passed by value to a static function, at -O1+): same, the function ran.

**Open.**  If change_callee_sym fails (out of symbols, line 181/187) param 2 is already NOPed while argc stays 3 and the callee unchanged: needs symbol exhaustion, not tried.

## `ir_opt_change_call_argc`

- hash: fb72fd146b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites the call's src2 immediate to encode (call_id, argc).

**Needs.**  1. Call op.
2. argc matches PARAM ops actually left.

**Checked by.**  1. lines 157-162.
2. callers: const_string_calls.c, struct_arg_split.c.

**Tried.**  Not reached. out/p3.c (Opus; memcmp with n a local 1 and through an inline wrapper, memcpy(x, x, 4), a dead memset local, a struct passed by value to a static function, at -O1+): same, the function ran.

**Open.**  struct_arg_split.c argc arithmetic not reviewed.

## `change_callee_sym`

- hash: 7bfc22ca96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Points the call's src1 symref at a new external function with a fresh FUNC_OLD type returning ret_btype; 1 if changed.

**Needs.**  1. instr_idx is a call whose src1 is a symref.
2. New callee has the same ABI as the old and ret_btype equals the old return type.
3. The pool entry is not shared with another instruction.

**Checked by.**  1. line 174 (symref NULL -> 0).
2. caller const_string_calls.c passes VT_INT for memcmp/strncmp.
3. NOTHING.

**Tried.**  p1.c strncmp path ran: same. Sharing of symref pool entries not tested.

**Open.**  Whether a symref pool entry can be shared by two calls (rewrite would retarget both).

## `change_callee_sym_keep_type`

- hash: 8a620e8383
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Retargets the call to another external symbol with the old symbol's type; 1 if changed.

**Needs.**  1. src1 is a symref with a symbol.
2. New name has the same signature.
3. Pool entry not shared.

**Checked by.**  1. line 201.
2. const_string_calls.c / sret_nrvo.c choose the name.
3. NOTHING.

**Tried.**  p2.c strlen/strcmp path ran: same.

**Open.**  Shared pool entries not tested.
