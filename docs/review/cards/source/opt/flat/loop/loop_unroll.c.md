# source/opt/flat/loop/loop_unroll.c

## `try_unroll_loop_ivs`

- hash: 35cbe44f2b
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces a loop with a constant trip count (known init, step, compare against an immediate on one INT32 IV) by `trip_count` straight-line copies of its body with the IV as a constant, materialises the IV's final value if read after the loop, and may grow the region with NOPs.

**Needs.**
1. The IV is an INT32 VAR (or late copy-through TEMP), stepped once per iteration by a constant, with a constant init that reaches the loop on every path.
2. The loop is single-entry (only through the header) and contiguous; nothing jumps into [start..end] from outside.
3. The only exit is the one CMP+JUMPIF found; there is no other branch out, call, or unconditional JUMP leaving the loop (dropped JUMPs).
4. `trip_count` is the number of times the whole body runs: no body instruction runs before the exit test (top-tested), the test is last (bottom-tested), and the IV update is on the side the formula assumes.
5. The trip count is exact: signed/unsigned compare, no wrap of the counter, EQ/NE refused.
6. The IV is not written in the body, not dereferenced, not address-taken (store through a pointer, call, nested function).
7. Every read of the IV in a copy gets the value of its place in the iteration (before/after the increment), including under a fused barrel shift on src2 and as op4.
8. The IV's final value is given to every reader after the loop (src1, src2, MLA accumulator, op4, a read before exit_target reached by an outer loop back-edge).
9. Body TEMPs are renamed per copy only if defined in the body and not used outside; no loop-carried TEMP.
10. Memory ops, flag-setting CMPs and SETIFs of the body stay in order; ops with hidden state (POSTINC, BLOCK_COPY, SELECT, calls, asm) are refused.
11. Region growth: shifting of jump targets and sibling loop records is right; exit jump is emitted when the physical successor is not exit_target.
12. The deleted pre-loop guard CMP+JUMPIF (lines 424-444) is really the dead guard of this loop, and the init ASSIGN is deleted only if nothing between reads the IV.
13. A `T <- GlobalSym` const-qualified table address with one def can replace T in every copy (unroll_const_symbol_temp).

**Checked by.**
1. iv_analysis.c: find_induction_vars_ex (INT32 test, def_count, init window, init_bypassed); loop_unroll.c 420 for the init read.
2. loop_cand.c: lcs_cand_span (members dominated by header, contiguous); loop_unroll.c 403-413 for backward jumps only.
3. loop_exit_analysis.c: collect_body_instructions rejects JUMPIF, calls, asm; lines 264-282 do not look at forward JUMPs, but lcs_cand_span (non-member blocks inside the span) keeps them out.
4. NOTHING. (Only `cmp_idx`/`def_idx` are used for skipping; no ordering test. New bug.)
5. loop_exit_analysis.c: compute_trip_count (EQ/NE refused; UGE/UGT unsigned). Wrap of an unsigned counter that steps over its limit: known, loop-trip-count-ignores-unsigned-wrap.md.
6. loop_unroll.c 318-340 (writes and TEMP lval reads); address-taken VAR: NOTHING here, known loop-unroll-ignores-address-of-counter.md.
7. loop_unroll.c 533-561 (after_inc, shifted src2, op4). Barrel shift on src1 is not considered (src2 only by construction).
8. loop_unroll.c 618-641 scans src1/src2 only from exit_target to the end. MLA accumulator, op4 and uses reached by an outer back-edge: NOTHING. The outer-loop read is known: loop-unroll-drops-final-counter-value.md. MLA/op4: tried, see below.
9. loop_unroll.c 446-512 (outside references block renaming). Loop-carried TEMP: NOTHING (IR shape unlikely at this stage).
10. loop_exit_analysis.c 267-337 (op rejections), loop_unroll.c 599-610.
11. loop_unroll.c 359-401 (single-loop gate; sibling shift). write_pos check 599-603.
12. loop_unroll.c 424-444 tests only `CMP iv` + JUMPIF after init: it does not prove the pair is the loop's guard. 420 covers reads of the IV by other ops only.
13. loop_unroll.c 133-159: single def, VT_CONSTANT, same btype.

**Tried.**
- 4 (new bug): out/loop-unroll-test-after-body-start.c, out/d1.c, out/d2.c: hit at -O2, -Os.
- 2: out/a2.c goto into the loop body (missed: loop is not unrolled, loop members not dominated); not proof.
- 3: out/a1.c unconditional `goto out` in the body: missed (loop gone before the pass).
- 5/narrow IV: out/a3.c unsigned char / signed char counters: missed (find_induction_vars_ex refuses sub-word IVs); out/b2.c 64-bit counters: missed (same).
- 8: out/b1.c, out/e2.c: `y*3+i`, `z*y+i`, `a[i]` and `a[i-1]*3+i*y` after the loop: same (the final ASSIGN ran).
- 7: out/b4.c shifted IV (`i << 2`, `i >> 1`), step 3, count-down: same. out/c2.c, out/a4.c post-increment compare, a[i++] style, read after increment: same.
- 4 (shapes with the increment on top): out/c1.c: missed (init_bypassed refuses the entry into the middle).
- 12: out/e1.c tests of the IV between init and loop (`a[0] > 5 && i < 3`, nested `if (i<3)`, `i == 0 ? ...`): same, SCCP folds them before the pass.
- 9/10: out/c2.c h, out/e3.c, out/e4.c temps and memory read-modify-write per copy, nested loop with `s += i` after the inner loop: same.

**Open.**
- Lines 387-397 (region growth with NOPs), 408-411, 556-559, 628-638 and 664-672 never ran in my programs (about 20 percent of the function): shapes needing growth with sibling loops, an exit JUMP, and a barrel-shifted IV were not reached.
- The late (late_unroll_candidate) path and flat try_unroll_loop_ex callers beyond ssa:loop_unroll were not exercised separately.
- Sub-word and 64-bit IVs cannot reach the function; the card does not rely on that beyond find_induction_vars_ex.
- Condition 12 (guard NOP) is weak: attacked, not guarded.
- 2026-12-04 (Claude Opus 5.5): body changed (a9bdda1ec0 -> 25b901300b) by 9f0d45dcd1: every collected body instruction must sit on the same side of the exit test as the IV update (loop-unroll-test-after-body-start, closed).
- 2026-12-04 (Claude Opus 5.5): `loop-unroll-test-after-body-start.md` closed: fixed by 9f0d45dcd1; its test 992_ptr_iv_exit_midloop_step.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `unroll_has_op4`

- hash: d08da86312
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns whether the IR opcode has a fourth pool operand at `operand_base + 3`.

**Needs.** None beyond the types; this is a direct query of `IROP_A_SLOT3`.

**Checked by.** `loop_unroll.c:26`.

**Tried.** No program; trivial table query, and a false answer only declines to copy an optional operand.

**Open.** Nothing.

## `unroll_src2_shift`

- hash: 308b176cc5
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the barrel-shift encoding recorded for an instruction's original index, or zero when no in-bounds annotation exists.

**Needs.** None beyond the types; the null and bounds guards make zero a safe answer.

**Checked by.** `loop_unroll.c:110-112`.

**Tried.** No program; trivial bounds-checked getter.

**Open.** Nothing.

## `unroll_apply_shift`

- hash: 39f3b46a13
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Applies a 32-bit encoded LSL, LSR, ASR, or ROR to a value, returning zero for an unknown encoding.

**Needs.** 1. The amount must be restricted to 0..31 and unknown kinds rejected.
2. Left/logical-right shifts and rotates must use unsigned 32-bit arithmetic, with rotate-by-zero avoiding a 32-bit left shift.
3. Arithmetic-right shift by zero must be the identity.

**Checked by.** 1. `loop_unroll.c:119,121-128`.
2. `loop_unroll.c:120,123-124,126`.
3. `loop_unroll.c:125`.

**Tried.** `out/shifts.c` and `out/shift_left_rotate.c` judged `same`; together they exercised all four known kinds while unrolling IV uses.

**Open.** Nothing; no source-level case produced an unknown encoding, which line 128 rejects.

## `unroll_const_symbol_temp`

- hash: a7e529635c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Recognizes a plain TEMP value whose sole definition copies a const-qualified global symbol, and returns that symbol operand.

**Needs.** 1. The candidate must be a non-lval, non-llocal TEMP vreg.
2. Exactly one instruction in the IR must define that vreg, and it must be an ASSIGN from a non-lval symbol reference.
3. The symbol and its type must be valid, const-qualified, and have the operand's basic type.

**Checked by.** 1. `loop_unroll.c:135-138`.
2. `loop_unroll.c:139-153`, including the early stop at two definitions and `irop_dest_defines_vreg`.
3. `loop_unroll.c:154-156`.

**Tried.** `out/const_table.c` and `out/const_table_ptr.c` judged `same`; both exercised rejection paths without changing the result.

**Open.** Neither program reached the acceptance at lines 154-158: earlier optimizations supplied a direct symbol in the first and a VAR rather than a TEMP in the second. The acceptance reasoning above is from the code, not positive dynamic coverage.

## `unroll_init_read_before_loop`

- hash: 167fbf8212
- status: draft
- report: loop-unroll-deletes-user-preloop-guard.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Reports whether the IV is read between its initialization and the loop, nominally excluding the pre-loop guard that unrolling removes.

**Needs.** 1. Every ordinary IV use in `(init_idx, start)` must be examined, including source operands, an MLA accumulator, and an lvalue destination address.
2. A `CMP iv` followed by `JUMPIF` may be excluded only if it is the actual dead zero-trip guard, not a user branch with another limit, condition, or target.
3. The caller must preserve the initialization whenever this scan reports a read.

**Checked by.** 1. `loop_unroll.c:166-170,174-179`.
2. NOTHING: lines 171-173 test only opcode, adjacency, and the first operand.
3. `loop_unroll.c:446-447`.

**Tried.** For condition 2, `out/preloop_user_guard.c` judged `hit`: a memory-writing body prevents the earlier eliminator from handling the loop, and full unrolling deletes the user's branch and init.

**Open.** `loop-unroll-deletes-user-preloop-guard.md`; the paired deletion is at `loop_unroll.c:450-466`.

## `try_unroll_loop_ex`

- hash: 20769827f7
- status: draft
- report: loop-unroll-deletes-user-preloop-guard.md, loop-unroll-drops-final-counter-value.md, loop-unroll-ignores-address-of-counter.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Discovers induction variables and delegates the complete unroll, unless the back edge is marked `no_unroll` or no IV exists.

**Needs.** 1. A rerolled back edge must not be unrolled.
2. IV discovery must supply at least one sound candidate.
3. The delegated unroller must validate and perform the rewrite while maintaining any supplied loop records.

**Checked by.** 1. `loop_unroll.c:189-194`.
2. `loop_unroll.c:196-202`, via `find_induction_vars_ex`.
3. `loop_unroll.c:204`, via `try_unroll_loop_ivs`.

**Tried.** The judged shift and table programs exercised the successful delegation; `out/preloop_user_guard.c` judged `hit` in the delegated rewrite. Listed open-report reproducers were not rerun.

**Open.** The new pre-loop-guard bug is in the delegated path. The listed final-counter and pointer-write reports also remain open in the callee/IV analysis rather than in this wrapper itself.

## `unroll_residual_insns`

- hash: 5e1b67581b
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial cost-model heuristic: estimates how many body instructions remain non-constant once `iv_vr` becomes immediate and sets `*table_loads` to hint post-unroll propagation; overestimating or declining unrolling is always safe.

**Needs.**  None beyond the types (gates only the `UNROLL_MAX_TOTAL_MEM_INSNS` profitability cap and the optional `ssa:unroll_cascade` rerun).

**Checked by.**  `loop_unroll.c`: lines 34-105 (`UNROLL_MAX_FOLD` bounds `fold_vr`/`fold_tab`; `try_unroll_loop_ivs` enforces `UNROLL_MAX_RAW_MEM_INSNS` independently at line 285).

**Tried.**  Not required for trivial heuristic; exercised by `p12_unroll_table_loads.c` and `p28_unroll_table_const.c` (45/48 lines ran, `same`).

**Open.**  Nothing.
