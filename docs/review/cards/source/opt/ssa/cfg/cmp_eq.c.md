# source/opt/ssa/cfg/cmp_eq.c

## `try_fold_cmp`

- hash: 617a1f4cdd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by qwen4-35b-a3b, 2026-12-07
- kind: rewrites

**Says.**  When a dominating equality fact decides a `CMP; JUMPIF ==/!=`, it NOPs the CMP, turns the JUMPIF into JUMP or NOP, drops the dead edge's phi operands and the CMP's TEMP uses.

**Needs.**
1. cmp_idx is the CMP whose flags jmp_idx reads, with no entry between them.
2. No other instruction (on either edge) reads that CMP's flags.
3. The condition is EQ or NE.
4. The fact holds on every way into this block, including hidden entries.
5. The operands have the same value here as where the fact was made (SSA TEMP, or a PARAM nothing writes).
6. The fact and the query compare the same width.
7. Distinct constants imply inequality only at full width.
8. In the taken case, the removed fall-through edge is not also the jump edge.
9. In the not-taken case, the removed jump edge is not also the fall-through edge.
10. The phi edge dropped is the edge that really dies (right pred and successor blocks, also with NOPed blocks between).
11. Use lists lose exactly the CMP's uses.

**Checked by.**
1. cmp_eq.c:253 for the opcodes; `cmp_eq.c: cmp_eq_visit` (same block, only NOPs between).
2. NOTHING. `ra:redundant_cmp`, which shares flags, runs later (regalloc.c:1429); I did not audit every earlier producer.
3. cmp_eq.c:261.
4. `cmp_eq.c: cmp_eq_enter` (one CFG pred that is the idom, not the entry block). This relies on the CFG listing hidden entries.
5. cmp_eq.c:143-149 and `ce_params_scan` (writes, addrtaken, asm).
6. cmp_eq.c:75 (btype) and 84/88/172 for constants. NOTHING for vreg-vreg facts: they record and compare no btype.
7. cmp_eq.c:81.
8. cmp_eq.c:287.
9. NOTHING. Line 303 has no `target_block != ft_block` test like line 287. It relies on earlier passes having removed any jump to the next instruction before the CFG was built.
10. cmp_eq.c:285-288, 302-303. Line 286 uses the first non-NOP block, which may not be the immediate successor; leaving that operand looks harmless, since the skipped block is dead after the JUMP.
11. cmp_eq.c:308-313.

**Tried.**  All judged "same" unless noted.
- 2: c.c (if/else-if chains on one operand pair, switch after `x!=3`, 64-bit `==` then `<`).
- 6: d.c (signed/unsigned char and int compares) was "missed"; k.c (64-bit, narrow, float) was "same", but I did not check that a narrow vreg-vreg CMP ever reached the function.
- 9: a.c, b.c (empty `if`, goto to the next label) never reached the rewrite; the IR of a.c shows the jump gone before SSA.
- 9: e1-e8.c (bodies that vanish), IR dumps only: no jump to the next instruction at ssa:switch_fold; either a body remained or the branch was gone.
- 9: g1-g4.c (self-assign, dead temp, `v+=n-n` bodies before a loop phi) ran the not-taken path, no difference.
- 4 (hidden-entry): i.c (computed goto into a folded `if`, case label inside an `if`, loop-carried parameter).
- 10, 11: j.c (TEMP operands, phis on both edges).

**Open.**
- Line 280 (NOPs between the JUMPIF and its fall-through) never ran in any judged program.
- 9 is unguarded; I found no C program that leaves a jump-to-next for SSA. A one-line test as at line 287 would close it. I did not try disabling flat passes to force the shape.
- Not tried: `asm goto` entries, setjmp, a nested function writing a PARAM (condition 5).

## `fact_push`

- hash: e1845b23a0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Appends a dominating equality/inequality fact `(o->a_vr, o->b_vr, o->imm, o->btype, eq)` onto `st->stack`, growing the array as needed.

**Needs.**
1. `st` and `o` are non-NULL; `st->stack` is freed after the dominator walk.

**Checked by.**
1. L54–58 (`tcc_realloc`); `ssa_opt_cmp_eq_prop` frees `st.stack` at L377.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `fact_lookup`

- hash: 30c99ec032
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Searches `st->stack` from most recent to oldest for a dominating fact proving `o` true (1), false (0), or unknown (-1).

**Needs.**
1. For constant comparisons (`o->b_vr == CMP_EQ_IMM`), `f->btype == o->btype` must match, and a distinct-constant refutation (`x == c1` implies `x != c2`) only fires when `f->btype == IROP_BTYPE_INT32`.
2. For two-vreg comparisons, symmetry `(a, b)` or `(b, a)` holds and both compares have compatible type/width.
3. All facts on `st->stack` genuinely dominate the current block.

**Checked by.**
1. L74–83 (`f->btype == o->btype`, `f->btype == IROP_BTYPE_INT32` for distinct-constant `0`).
2. L85–87 (`(a, b)` or `(b, a)` — width not explicitly checked on two-vreg compare; relies on SSA vreg types).
3. `cmp_eq_enter` + `opt_ssa_domwalk` mark/reset scoping.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  Two-vreg comparison assumes both `CMP` instructions use matching widths for the same SSA vregs.

## `ce_params_scan`

- hash: bc453e537b
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans `ir` and marks each `PARAM` `p` in `ce_param_stable[p]` as immutable (1) only if there are no asm operands, no non-memory-deref definitions of `p`, and `li && !li->addrtaken`.

**Needs.**
1. Any inline asm operand marks all parameters unstable (`memset(..., 0)`).
2. Any direct register/slot definition of `PARAM p` (excluding `STORE_INDEXED`/`STORE_POSTINC`/deref `STORE`) clears `ce_param_stable[p]`.
3. Any `PARAM` missing a live interval or marked `addrtaken` is cleared.

**Checked by.**
1. L111–115 (`ssa_op_is_asm_operand`).
2. L116–125.
3. L127–132 (`!li || li->addrtaken`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  Allocated `ce_param_stable` is freed by `ssa_opt_cmp_eq_prop` at L378–379.

## `ce_stable_param`

- hash: 8beece88e4
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns non-zero if `vr` is a `PARAM` whose index is within `ce_nparams` and marked stable in `ce_param_stable`.

**Needs.**
1. `vr` is a `PARAM` vreg (`pos >= 0`).

**Checked by.**
1. Caller `extract_eq_operand` L149 checks `TCCIR_DECODE_VREG_TYPE(vr) == TCCIR_VREG_TYPE_PARAM`; L138 checks `pos < ce_nparams`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `extract_eq_operand`

- hash: 22d28d3df9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Accepts a non-lval, non-local, non-llocal, non-sym `IROP_TAG_VREG` operand that is either a `TEMP` or a stable `PARAM`, storing its vreg into `*out_vr`.

**Needs.**
1. `TEMP` vregs are SSA single-definition and immutable across dominated blocks; `PARAM`s are stable via `ce_stable_param`.
2. Memory/lval/symbol operands are rejected.

**Checked by.**
1. L147–150 (`TEMP` or `PARAM && ce_stable_param`).
2. L143–146 (`is_lval`, `local`, `llocal`, `sym`, `tag != VREG`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `extract_eq_imm`

- hash: e97ba0908c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Extracts `op.u.imm32` into `*out` if `op` is a plain 32-bit immediate (`!sym`, `!lval`, `!local`, `!llocal`), returning 1 or 0.

**Needs.**
1. `op` is a plain 32-bit immediate constant.

**Checked by.**
1. L157–160.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `extract_eq_operands`

- hash: 19e3427fe8
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Parses `cq`'s two source operands into `CmpEqOperands` (either two trackable vregs, or one non-64-bit trackable vreg and one plain 32-bit immediate).

**Needs.**
1. 64-bit vreg vs 32-bit immediate comparisons are rejected.
2. `o->btype` records the vreg's `btype` when comparing against an immediate.

**Checked by.**
1. L172, L176 (`irop_is_64bit`).
2. L174, L178, L182 (`o->b_vr = CMP_EQ_IMM`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `last_real_in_range`

- hash: c903dd1f16
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the largest instruction index in `[start, end)` whose opcode is not `TCCIR_OP_NOP`, or `-1`.

**Needs.**
1. `0 <= start` and `end <= ir->next_instruction_index`.

**Checked by.**
1. Callers (`try_push_edge_fact`) pass `pred->start_idx`, `pred->end_idx`, `term`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `try_push_edge_fact`

- hash: 2dea869311
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  If `pred_block` ends with `CMP` followed by `JUMPIF ==/!=` branching strictly between `target_block` and `ft_block`, pushes the implied equality/inequality fact for `block` onto `st`.

**Needs.**
1. `pred_block` has a `CMP` immediately before its terminating `JUMPIF` (`==` or `!=`), and `target_block != ft_block`.
2. `block` is entered solely from `pred_block` along that single edge (checked by `cmp_eq_enter`: `num_preds == 1 && preds[0] == idom`).
3. No hidden entry (`&&label`, `asm goto`) can reach `block` without passing `pred_block`.

**Checked by.**
1. L202–240 (`last_real_in_range`, `TOK_EQ`/`TOK_NE`, `is_target && is_ft` bailout).
2. `cmp_eq_enter` L332.
3. Relies on `opt_ssa_domwalk` / CFG (nothing inside `try_push_edge_fact` checks `func_has_label_addr`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  Whether `opt_ssa_domwalk` skips functions with hidden `&&label` / `asm goto` entries into single-pred blocks.

## `cmp_eq_mark`

- hash: d81b88319f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the current fact-stack watermark `((CmpEqState *)state)->count`.

**Needs.**
1. `state` points to a valid `CmpEqState`.

**Checked by.**
1. Passed to `opt_ssa_domwalk` in `ssa_opt_cmp_eq_prop` L368–369.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `cmp_eq_reset`

- hash: 8c7ee2c283
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Restores `((CmpEqState *)state)->count` to `watermark` when leaving a dominator-tree subtree.

**Needs.**
1. `0 <= watermark <= count`.

**Checked by.**
1. `opt_ssa_domwalk` calls `reset` with the value returned by `mark`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `cmp_eq_enter`

- hash: 3077cecd43
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  On entering `block`, pushes an edge equality fact from `bb->preds[0]` when `block` has exactly one predecessor, which is also its immediate dominator (and not self).

**Needs.**
1. `bb->num_preds == 1 && bb->preds[0] == bb->idom && bb->idom != block` guarantees `preds[0] -> block` is the sole entry.

**Checked by.**
1. L332.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `cmp_eq_visit`

- hash: c245effe17
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans `block` for `CMP` followed (skipping `NOP`s) by `JUMPIF` and folds any branch whose outcome is known from `state` via `try_fold_cmp`.

**Needs.**
1. Nothing between `CMP` at `i` and `JUMPIF` at `j` modifies flags (`while ... op == NOP`).
2. `try_fold_cmp` drops dead phi edges and updates use counts cleanly.

**Checked by.**
1. L345–353 (`NOP`-only skip).
2. `try_fold_cmp` L309–352.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `ssa_opt_cmp_eq_prop`

- hash: 7b8fac34f7
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Runs dominator-scoped equality/inequality propagation (`opt_ssa_domwalk`) across `ctx->cfg`, folding redundant `==`/`!=` branches and freeing temporary state.

**Needs.**
1. `ctx->cfg` is valid and non-empty.
2. `st.stack` and `ce_param_stable` are freed before returning.

**Checked by.**
1. L363–364.
2. L377–379.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing
