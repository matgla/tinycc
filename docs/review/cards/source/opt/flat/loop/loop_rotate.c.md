# source/opt/flat/loop/loop_rotate.c

## `try_rotate_loop`

- hash: 0e0f39fd9e
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns a top-tested loop (header CMP, JUMPIF exit, JUMP body; latch; back-edge JUMP; body after the back-edge) into a bottom-tested one: body and latch are copied over the header/latch slots, followed by a copy of the header CMP and an inverted JUMPIF to the body; the original header stays as the entry guard. Returns 1 when it rewrote, else 0.

**Needs.**
1. The header is exactly CMP, JUMPIF, JUMP and nothing else computes the condition (the tail CMP is a clone of the operands).
2. The JUMP found by the scan is the real back-edge and the exit leaves the loop.
3. The body ends at body_end_jmp; nothing else belongs to the body past it (no jump into the code after body_end_jmp, which is not moved).
4. No jump from outside enters the header-latch-body range except the guard (ext entry, goto, computed goto, asm goto).
5. All branch targets and switch-table targets that point into the moved ranges are remapped; ones that point into the overwritten region but into no moved range reject.
6. The latch holds no branch and no op with a 4th operand; it fits (needed <= avail).
7. The exit fall-through of the tail test is the exit (need_exit_jump) and the condition (also of a break_invert JUMPIF) is invertible.
8. Moved ops keep their annotation keys (orig_index, line), and the pool-based save/restore keeps 4-operand ops intact.
9. Not nested in an already rotated outer loop; no more than one non-IV carried VAR (performance only).
10. Call bodies only when the entry guard folds or the callee is noreturn / the call is in a terminating cold tail.
11. The tail CMP reads the same operands after the latch as the header read them after the latch (value of operands unchanged between).

**Checked by.**
1. 186-191 (op pattern at hi, hi+1, hi+2); condition operands are only the CMP's own, no instruction between.
2. 203-221 (first JUMP to hi), 225 (exit_target not in [hi, backedge]), 232 (body after back-edge). The first JUMP to hi is the real back-edge only because the latch sits before the body; a latch branch is rejected at 672.
3. 647-651 (a body branch into the gap (body_end_jmp, exit_target) rejects); 544-552 / 556-571 for implicit shapes. Gap code reached only by a switch table is NOT checked (see Open).
4. 575-599 (jumps outside [start_idx, end_idx] and the body range into header/latch/body). Computed goto and asm goto labels: NOTHING (the scan sees JUMP and JUMPIF only).
5. 700-716 (switch table targets), 871-921 (JUMP/JUMPIF and table remap). Jumps to latch_start..eff_latch_start-1 (leading NOP before the target of the first JUMP) are not remapped, 885-888: NOTHING.
6. 669-685, 729-734.
7. 719-726, 736-757.
8. 818, 840, 864, 944, 948-952; 4th operand 821-831, 861.
9. 239-251, 479-483.
10. 500-533 and 361-377.
11. NOTHING by a line; it holds because the tail CMP follows the latch and the latch is moved unchanged.

**Tried.**
- Condition 4 (computed goto / goto into loop): out/i1.c, goto into the loop, `goto *t[..]` inside the loop, `&&label` entry: same (these loops were not rotated, 589-591 never ran; so "attacked, not guarded").
- Condition 11 and address-taken IV: out/i1.c f5/f6 (iv or limit written through a pointer in the body): same.
- Condition 3 with switch: out/c1-c4.c, out/d1.c (dense switch as last statement, break, continue, return arms, `default: __builtin_unreachable()` so the range check disappears): same. c1-c4 are rejected by the ext-entry scan (the other arms' JUMPs to the latch lie outside [start,end]); d1 f1 (arms that return) rotates and is right.
- Condition 5/8 with indexed bodies, narrow arrays, struct arrays: out/h1.c: same, extras path (831, 862) ran.
- Condition 7 with 64-bit, float, unsigned, int8_t, uint8_t IVs and unsigned conditions: out/g1.c: same.
- Condition 10 with calls: out/g2.c, out/b1.c, out/e2.c (noreturn callee, early return, abort): same.
- Nested loops, continue/break/goto out of an inner loop, loops with 2 carried values: out/a1-a3.c, b2.c, e1.c, f1.c: same.

**Open.**
- Weak: lines 297-352, 356-411 (no JUMP-to-latch found in the body: has_inner_loop implicit shape, cond_body, break_invert) never ran in any of ~20 programs at any level; the pre-passes seem to always leave a JUMP to the latch. Their conditions (cold tail terminates, decide JUMPIF inversion) were read, not tested. Also never ran: 417, 453, 558-566 (implicit trailing JUMPIF), 733, 747-752.
- Gap code after body_end_jmp that is reached only through a SWITCH_TABLE and jumps into the latch is stopped only by the ext-entry scan, which depends on loop->end_idx not covering the gap; if a caller gave an end_idx covering the body, 579 would skip those jumps. Not reachable from the ssa caller in the programs tried.
- Computed goto / asm goto landing inside the body or latch: no line; not reached.
- Not reviewed in depth: rot_guard_provably_folds / tcc_ir_loop_seq_entry_const (other function), the effect of 646 on `jt == exit_target`.

## `rot_var_direct`

- hash: 5fe8889915
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: operand is a VAR vreg accessed as a local (direct variable access, not a dereference).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `rot_vr_listed`

- hash: 0dffb1b566
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear membership test of vr in list[0..n).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `rot_carry_var`

- hash: 43a3aec3bf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the operand's vreg if it is a non-IV VAR vreg, else -1.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `rot_note_read`

- hash: 5fdccba341
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a non-IV VAR vreg as read (deduplicated, capped by array size).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  Cap overflow silently drops reads; caller says the carried-var count is a performance gate only.

## `rot_note_def`

- hash: 9638c9e36b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a non-IV VAR vreg as a carried def if already read earlier in the scan (deduplicated, capped).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  Cap overflow drops defs; performance gate per caller comment, not examined further.

## `rot_lval_is_indirect`

- hash: 5c65f7b58c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when the operand is an lval that dereferences its vreg (not a direct local VAR).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  A false answer would only let a pointer-walking body rotate (comment: measured loss, not correctness).

## `rot_refresh_jump_target`

- hash: 60bb570195
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears is_jump_target on `target` when no JUMP/JUMPIF, switch-table entry, IJUMP or asm goto can reach it.

**Needs.**
1. target in range.
2. no computed jump or asm goto in the function (hidden entry).
3. no JUMP/JUMPIF has target as destination.
4. no switch-table default/entry names target.

**Checked by.**
1. line 88.
2. line 88 (func_has_asm_goto) and line 93 (IJUMP scan).
3. lines 95-96.
4. lines 98-106.

**Tried.**  Rotated loops at all levels (out/a2.c, b2.c, a3.c): lines 88-93 and 107 ran, the early returns 94-106 did not. No program found where a reachable target lost its mark.

**Open.**  `&&label` whose address is stored but with no IJUMP in the function; other ops carrying a target in the dest slot.

## `rot_guard_provably_folds`

- hash: b442761cb8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when the header CMP's exit is provably untaken on entry: IV enters from a literal ASSIGN on the straight-line path, or from a preceding counted loop's exit value.

**Needs.**
1. CMP src1 has a vreg and src2 is an immediate.
2. the nearest def of the IV before the header is the one that reaches it (no join, jump, or other def between).
3. that def is an ASSIGN of an immediate (else 0).
4. the compare honours the CMP's barrel-shift annotation.
5. every entry into the header passes through that def (no side entry into the header).
6. the carried value from tcc_ir_loop_seq_entry_const is valid at hi.

**Checked by.**
1. line 128.
2. lines 136-143, 150-152.
3. lines 155-156.
4. lines 158, 166 (evaluate_compare_condition_cmp_annotated).
5. NOTHING: the scan starts at hi-1 and ignores jumps that target hi itself (hi is always a target through the back-edge).
6. seq_guard_elim.c: tcc_ir_loop_seq_entry_const (not reviewed here).

**Tried.**  Condition 5: goto into the header with another entry value, call body (out/a1.c, b1.c): missed, the loop is not rotated (earlier gates reject it). Plain for loop with call body (a2.c), switch-selected entry (b2.c): same. The result only gates whether a call-body loop rotates, so a wrong 1 looks like a size cost, not a miscompile.

**Open.**  Whether a wrong 1 can matter for correctness (comment calls the guard mandatory); condition 6; the external-entry check near line 575 excludes jumps to (start_idx, end_idx] but not to start_idx.

## `loop_size_cmp`

- hash: 4eb3018c4a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  qsort comparator ordering IRLoop by end_idx-start_idx.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  No program can run it: nothing in source/ calls loop_size_cmp (declared in opt_loop_utils.h; ssa/loop_rotate.c sorts with loop_nest_cmp and only mentions it in a comment), so it is dead code (verification). ssa/loop_rotate.c notes end_idx is the latch end so nesting is not ordered.
