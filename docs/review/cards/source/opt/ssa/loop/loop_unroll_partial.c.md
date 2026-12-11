# source/opt/ssa/loop/loop_unroll_partial.c

## `pu_rewrite`

- hash: ec7a395f36
- status: draft
- report: pu-guard-switch-entry-skips-the-guard.md, pu-bound-written-through-pointer.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  It turns one matched counted loop into a preheader that works out how many trips may be unrolled, k copies of
the body with every induction-variable read offset and every body temporary renamed, the counters stepped by k*step,
and -- unless the trip count is known to be a multiple of k -- the original loop as the remainder; it returns the number
of instructions it added.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The remainder is the original loop, instruction for instruction, only moved by `need`; in the exact form the
   original loop is removed and nothing jumps into it.
2. Every entry into the original loop's first instruction from outside reaches the new preheader S; an entry that
   reaches R instead (the address of a label) finds the original loop.
3. When `guard` is set, every path that reaches the preheader has run the guard's test.
4. When `exact` is set, the trip count computed from the constant initial value is the trip count of every entry
   into the loop.
5. `need` is at least the number of instructions the rewrite emits.
6. The counter and the bound keep, for the whole of the unrolled loop, the values the preheader read: neither is
   written inside the loop.
7. A read of counter b in copy c is `v + c*step`, one more `step` when the read follows b's definition; every counter
   ends a round `k*step` further, and the chain instructions the copies drop are read by nothing else.
8. Each body temporary is defined once per trip, is not read before its definition, is not named outside the loop,
   and is renamed in every copy.
9. The unrolled loop runs at most the trips the original loop would have run from the same state, and hands over to
   the remainder in exactly the state the original would be in.
10. Everything else in the body keeps its order and its count: loads, stores, volatile accesses, writes to variables
    the loop carries.
11. Every immediate the copies fold or synthesise fits the type of the operand it replaces, and `temp_map` is indexed
    inside its 4*PU_MAX_TEMPS entries.
12. The new jump targets are marked as such, and the inserted instructions lie in a frame scope wide enough for them.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

1. 900, 917-931, 998-999; one block for the body, `pu_match` 585-600.
2. 886-892 (`JUMP`/`JUMPIF`) and 906-914 (switch tables); an address-taken label is excluded by the caller
   (`source/opt/ssa/loop/loop_cand.c: lcs_mark_headers`, 109-121).
3. `pu_has_guard` 506-512 counts `JUMP`/`JUMPIF` instructions only, so a switch-table entry is not seen:
   report pu-guard-switch-entry-skips-the-guard.md.
4. `pu_init_const` 653-682 counts `JUMP`/`JUMPIF` instructions and jump targets only, so a switch-table entry is
   not seen: report pu-exact-switch-entry-wrong-trip-count.md.
5. 855-871, with the guard at 739-740; I counted the emissions by hand (at most 9 in the preheader, k*(ncopy+reads)
   in the copies, nbiv, and at most 5 in the tail against the 4 or 8 the estimate adds).
6. The counter: `pu_biv_var_ok` 189-200.  The bound: `pu_invariant` 331-332 counts vreg definitions only, so a
   store through a pointer to the bound's slot is missed: report pu-bound-written-through-pointer.md.
7. 819-844, 991, 314-319; the chain shapes by `pu_match_biv` 236-270 and `pu_chain_skips` 299-307.
8. `pu_scan_body` 385-431 and `pu_temps_local` 437-455.
9. 944-984 and 1006-1007.
10. 788-852 (the copies are emitted in body order), 351-353 (volatile only in the first round's shapes).
11. 836 (the int32 range test of the ADD/SUB fold), 879-881 with k <= 4 from `pu_factor` 704-715; an offset is at
    most 4*2^16.
12. 1026-1034 -- S is marked only when `nent` > 0, so a loop that only a switch table enters leaves the preheader
    unmarked: NOTHING.  The frame scope: 1035.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- g_sw.c: hit -- report pu-guard-switch-entry-skips-the-guard.md.
- m1_exact_switch.c: hit -- report pu-exact-switch-entry-wrong-trip-count.md.
- m2_alias_bound.c: hit -- report pu-bound-written-through-pointer.md.
- c2_exact_switch.c and c5_misc.c: hits, the same two faults (a volatile body; four other functions beside).
- b6_entries.c: same, 97 of 117 lines -- a computed goto to a guarded loop and to a label inside the body, a forward
  goto into the loop, a switch entry into a loop with no guard.
- b10_exact2.c: same, 92 of 117 -- the exact form with a negative step, a top test, two counters, an epilogue exit,
  an odd count, a step that does not divide the distance.
- b5_arm.c: same, 91 of 117 -- steps 1, 2 and 4, `!=`, `<=`, unsigned, counting down, `while (n--)`,
  `do .. while (--n)`, a guard, two counters, a pointer walk, `*--p`, a volatile read.
- b8_misc.c: same, 94 of 117 -- a carried local, a counter that is a parameter, a multiply-accumulate body, the
  e = 1 and e = -1 shapes, a narrow and an unsigned read.
- c4_narrow.c: same, 79 of 117 -- `(signed char)`, `(unsigned short)` and `(unsigned)` reads of the counter, and an
  immediate fold at the edge of its range.
- c6_ptrwrite.c: same, 79 of 117 -- a carried local written through a pointer, read in the body and after the loop.
- c7_bound_var.c: same, 79 of 117 -- a second counter written through a pointer (a local bound written through a
  pointer is refused before the pass: `skip: shape`).
- c8_steps.c: same, 84 of 117 -- steps of 65536 up and down, two counters with different steps, the counter
  multiplied by itself, an address folded into an immediate.
- c5_misc.c also ran five loops whose exit is the epilogue and a switch entry into a loop with no guard: the
  unmarked preheader of condition 12 did not change the output.
- c1_exact_cgoto.c, p1_switch.c, p2_switch.c, p3_exact_sw.c, p4_bodies.c: not judged.  `TCC_UNROLL_TRACE=1` shows
  the pass never reaches these loops: `lcs_mark_headers` drops a loop with an address-taken label, and
  `ssa:sum_idiom` takes a `s += i` loop first.
- b1_shapes.c, b4_ptr.c, b9_trips.c: unclean, the programs themselves overflow or read out of bounds; b2_carried.c,
  b3_wide.c: missed, the pass never ran.

**Open.**  What was not looked at or is not clear; or nothing.

- The type of the step's immediate: 778, 947 and 1022 build `pu_imm(off, irop_get_btype(b->imm))` without checking
  that the step's immediate is as wide as the counter; I could not write C that yields a narrower one.
- Whether a body temporary or a counter with its address taken exists: `pu_biv_var_ok` lets a TEMP counter through;
  I found no C program that produces one, so 199 is untested.
- k = 4 is out of reach on ARM (`PU_BODY_X4` 0) without `TCC_UNROLL_FACTOR`, so the slot estimate of condition 5 was
  exercised with k = 2 only.
- The frame-scope widening at 1035 with a block-scoped local inside the body was not tried; the ARM limit of three
  body instructions makes such a loop hard to write.
- I read the whole of `loop_unroll_partial.c`; nothing in `pu_rewrite` was skipped.

## `pu_biv_read`

- hash: efa55c2abd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns operand O read OFF further on in the BIV's progression: O itself for off 0, else emits `t <- iv + #off` and returns O renamed to t (a value read keeps its signedness, a deref keeps its lval flags).

**Needs.**  1. off is the true distance (c*step, plus step after the def) in the iv's units.
2. The iv register still holds the trip-group's starting value where the ADD is emitted (the iv bump is emitted after all copies).
3. The temp's btype is the iv's, which equals O's for a value read; a deref keeps its own pointee btype.
4. The off fits the int32 immediate and the slot estimate covers the extra ADD.

**Checked by.**  1. pu_emit_copy line 819: off = c*step + (i>def ? step : 0), the caller skips off 0.
2. pu_emit_copy: the iv bump is emitted at 990-991 after all copies; pu_scan_body 404-410 rejects a second def or a write of the BIV.
3. pu_match_biv 267 / pu_scan_body 408 (a BIV operand is a vreg value or an lval vreg); a value read of the iv has the iv's btype.
4. |step| <= PU_MAX_STEP (pu_match 636), k <= 4, so off fits; pu_slot_estimate counts every BIV read, folded or not.

**Tried.**  Programs a1-a3 (indexed int/short/char arrays, narrow ivs, pointer ivs, count-down, `*d++ = *s++`) ran the ADD path (lines 776-782): same. Lines 784-785 (deref read of a BIV by a non-foldable op) never ran; line 775 is dead because the caller already skips off 0.

**Open.**  Whether any shape reaches 784-785 (an lval BIV operand in an op that is neither ASSIGN/LOAD nor imm ADD/SUB); the `irop_set_vreg` keeps the other operand fields (offset, sym) unchanged.

## `pu_slot_estimate`

- hash: 78e22f5715
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the number of NOP slots the rewrite reserves in front of the loop: 9 + k*(ncopy+BIV reads) + nbiv + 4 (+4 non-legacy).

**Needs.**  1. Never smaller than what pu_rewrite emits (else pu_emit ICEs, a crash not a miscompile).
2. Slot reading uses the same operand mask as the copy.

**Checked by.**  1. Over-counts: reads includes skipped chain instructions and folded reads, ncopy excludes skipped; fixed 9 and 4+4 cover the prologue/tail (~9 and ~4-8) -- by inspection only, pu_emit's ICE at 739 is the backstop.
2. Same pu_slots as pu_emit_copy.

**Tried.**  Programs a1-a3 ran all 10 lines, no ICE. The prologue/tail bound was counted by hand against pu_rewrite 944-1025 and pu_test_exit (not in this group).

**Open.**  pu_test_exit's size (non-legacy tail and prologue both use it) was not counted; a pre-test part with many instructions could exceed the +4+4 only if it emits copies of the pre part.

## `pu_try`

- hash: 7619db8c94
- status: draft
- report: pu-guard-switch-entry-skips-the-guard.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether one loop is unrolled and runs pu_rewrite: match shape, scan body, factor, trip count, exact/guard mode.

**Needs.**  1. Loop is a single span matching the shape (pu_match); body scan passes; live-in within budget.
2. k from cost, budget, and temps local to the loop.
3. k is reduced while the const trip count < 2k; exact only when trips % k == 0.
4. guard is used only when the loop's single entry is the guard (pu_has_guard).

**Checked by.**  1. lcs_cand_span, pu_match, pu_scan_body (lines 1042-1051).
2. 1056-1057.
3. 1063-1069 (pu_const_trips).
4. pu_has_guard at 1072: NOTHING for the switch-table entry (open report).

**Tried.**  Not re-tried: the switch-entry case is the open report.

**Open.**  Exact-mode when trips is unknown (-1): trips>0 test fails, so safe; the loop body of pu_const_trips was not attacked here.

## `ssa_opt_loop_unroll_partial`

- hash: a4b0b28340
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Driver: finds innermost loop headers, last loop first, and tries pu_try on each within a per-function budget.

**Needs.**  1. Only non-nested loops are tried.
2. Loops are processed last-first so a rewrite does not shift indices of a pending loop's span.
3. The CFG is not stale between rewrites.

**Checked by.**  1. 1118-1121.
2. insertion sort 1105-1111 by start_idx.
3. NOTHING: cfg is built once and reused after a rewrite inserted instructions; only blocks before the rewritten one are used later (order is descending), and pu_has_guard/pu_rewrite read the flat instruction array.

**Tried.**  a1-a3 had one loop each in several functions; no multi-loop function tried.

**Open.**  A function with two sequential unrollable loops where the second try reads cfg->instr_to_block of indices at/after the first rewrite (pu_match uses instr_to_block for [start,end] of earlier loops only, so likely safe).

## `pu_chain_skips`

- hash: a3d73ec0f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks for each BIV whether its add (`T1 <- v+#imm`) and copy (`T0 <- v`) are dropped from the copies because no instruction but the chain reads T1/T0.

**Needs.**  1. A TEMP read by the exit test counts as no read only when the rewrite rebuilds the test from the IV (alias 1/2 with copy/add before the cmp).
2. Reads of T0/T1 outside the loop are absent (else the dropped def is live).
3. The add's reads are not counted when it is itself dropped, so the copy can go with it.

**Checked by.**  1. pu_ctl_operand (line 529/531: `bv->copy < L->cmp`, `bv->add < L->cmp`) accepts an alias only before the cmp; cmp/jif are not counted by pu_temp_reads (line 286 for top loops; outside [body_lo, body_hi] for bottom loops); no other cmp operand can be a TEMP of the loop (pu_invariant 331).
2. loop_unroll_partial.c: pu_try -> pu_temps_local (line 1057), run before any rewrite.
3. line 290 skips the add only if add_dead, set on line 309 before copy_dead on 310.

**Tried.**  A loop with `s += i++ * 3`, `s += ++i * 3`, a downward IV with a store (b1.c: n=1..19), alias 1 and 2 in the test: same at every level.

**Open.**  Reads in the cmp of a TEMP of a BIV other than the control one: cmp has the control operand and L->n (must be loop-invariant), so none seen.

## `pu_skipped`

- hash: e40cd3c37c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when instruction i is a BIV's def, or its copy or add that pu_chain_skips marked dead: the copies leave it out.

**Needs.**  1. A def always dropped is right because the copies re-add k*step once after the unrolled trips (pu_rewrite ADD biv, step*k).
2. copy/add dead flags are the final ones when called (after pu_chain_skips).

**Checked by.**  1. pu_rewrite emits the ADD of step*k (line ~1138) and reads of v are rewritten with offsets in pu_emit_copy.
2. pu_match calls pu_chain_skips (621) before pu_scan_body / pu_emit_copy use it; the PuLoop copy O keeps the flags.

**Tried.**  a7.c, b1.c exercise it; same.

**Open.**  nothing

## `pu_invariant`

- hash: 87ced2b1ca
- status: draft
- report: pu-bound-written-through-pointer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says an immediate (IMM32/I64) or a plain register value of a vreg that no instruction in the loop defines is a loop-invariant bound.

**Needs.**  1. Immediate has the right width/tag.
2. The vreg is not written in the loop by a direct def.
3. Not volatile, not an lvalue/complex operand.
4. Memory the vreg names is not written in the loop through a pointer (VAR/PARAM whose address is taken).

**Checked by.**  1. line 327.
2. line 331 (pu_defs_in == 0).
3. line 330.
4. NOTHING here (the open report: bound written through pointer).

**Tried.**  Known report, not reproduced again.

**Open.**  Whether a PARAM bound with address taken is excluded elsewhere: only the report covers it.

## `pu_cond_ok`

- hash: f705bafeab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts NE, or the ordered conditions that go with the step's direction.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing (trivial)

**Open.**  nothing

## `pu_temps_local`

- hash: 5ac95f35cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when no instruction outside the loop names a TEMP defined in the loop body.

**Needs.**  1. Every instruction outside [start,end] is scanned, including all four operand slots.
2. Inside the loop only the exit test may read a body TEMP.

**Checked by.**  1. loop 456-468 over all instructions with pu_slots (slot3 included).
2. Inside readers: pu_scan_body (live-in check) and pu_chain_skips; the cmp operand is an alias by pu_ctl_operand.

**Tried.**  a switch-entry loop and plain loops; same.

**Open.**  A TEMP read after the loop through a jump-table entry is still an instruction in the scan; the pool slots of NOPs are skipped (line 461), which is safe.

## `pu_same_operand`

- hash: c6ada0d9aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when two operands are the same immediate value or the same vreg value read.

**Needs.**  1. For immediates, equal value (and same width as used).
2. For vregs, both plain value reads of one vreg.
3. Nothing redefines the vreg between the two instructions.

**Checked by.**  1. line 475 compares imm64 (btype not compared; the caller compares the same CMP width).
2. lines 476-477.
3. caller pu_has_guard: gc, gj adjacent to the loop start (pu_prev_real), so nothing is between.

**Tried.**  a4-a7 reached it (guard-shaped input): same.

**Open.**  Immediates of different btype but equal value are taken as same: the loop and guard CMP both use the same variable, so the width is the same.

## `pu_has_guard`

- hash: d651182c40
- status: draft
- report: pu-guard-switch-entry-skips-the-guard.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the loop is entered only by falling through a guard `CMP a,b; JUMPIF !cond exit` that tests the same pair as the loop's own test.

**Needs.**  1. The guard sits right in front of the loop and jumps to the loop's exit.
2. Operands and inverted condition match the loop's test (after a swap).
3. Nothing but the back edge enters the loop top.
4. Hidden entries (switch table, asm goto, computed goto) are counted.
5. The guard tests the value the loop's first test would read (e == 0).

**Checked by.**  1. lines 483-492.
2. 498-504.
3. 506-512 (JUMP/JUMPIF only).
4. NOTHING (open report for switch tables; asm goto/computed goto target not looked at here).
5. pu_match line 645 (`L->e && !L->top && cond != NE` returns 0) and the caller `legacy` (alias 0, no pre part).

**Tried.**  a4-a7 (guard-less switch entry into an exact loop) reached it without effect; the guard path itself was not attacked beyond the open report.

**Open.**  asm goto / computed goto entry on the loop start is the same missing condition as the switch report; not judged separately.

## `pu_ctl_operand`

- hash: f73bd7166f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the BIV whose value, copy T0 or add T1 the exit test reads, and tells which (alias 0/1/2).

**Needs.**  1. Same btype as the BIV.
2. A TEMP alias only counts when its def is before the test.
3. The vreg is a value read.

**Checked by.**  1. line 525.
2. 529/531.
3. line 520.

**Tried.**  alias 1 and 2 loops (b1.c f1, f2, f3): same.

**Open.**  A copy T0 that is redefined: pu_copy_of requires one def in the loop.

## `pu_init_const`

- hash: 474a59211c
- status: draft
- report: pu-guard-switch-entry-skips-the-guard.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the immediate an ASSIGN within 12 instructions before the loop gives the control IV, when no jump enters between it and the loop top.

**Needs.**  1. The nearest def of the IV before the loop is an ASSIGN of an immediate that defines the vreg.
2. No other path reaches the loop top with another value: no JUMP/JUMPIF into (init, start], no switch-table entry, no asm goto, no computed goto.
3. Nothing else in between redefines the IV (by being nearest).

**Checked by.**  1. lines 661-667.
2. JUMP/JUMPIF: 659 and 674-682. Switch tables, asm goto: NOTHING.
3. the backward scan stops at the first def.

**Tried.**  a7.c, hit: a switch-table entry on the loop's first instruction with i=3, constant init 0, bound 100, exact unroll runs wrong trips (x86_64-tcc -O2, the judge's mode for this file; right with TCC_DISABLE_PASS=ssa:loop_unroll_partial): already filed as the second site of pu-guard-switch-entry-skips-the-guard.md. a2.c/a3.c (bound 8, hit at -O2 and -Os) are iv-init-ignores-switch-and-asm-goto-entry.md (right with ssa:loop_const_sim,ssa:loop_unroll off; a2 needs ssa:loop_unroll_partial off too, the same pu_init_const gap).

**Open.**  asm goto and computed goto entries not judged (same line).

## `pu_const_trips`

- hash: 6789a3f7f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Exact trip count of a loop that starts at a constant and runs to an immediate bound, else -1.

**Needs.**  1. Counter is 32-bit; bound immediate; init is the value on every entry (pu_init_const).
2. The counter does not wrap before the exit test fails (bound near INT_MAX/UINT_MAX with step > 1).
3. Signed/unsigned reading by condition.

**Checked by.**  1. line 692 (init: see pu_init_const, NOTHING for switch entries).
2. LE/GE: b == hi/lo gives -1 (704, 706); LT/GT with a wrapping step: NOTHING, but the counter then wraps and the original loop would not end either (no observable test without a break; exit paths would count as mid-exit, not matched).
3. line 696-699.

**Tried.**  a7 (LT, step 1) same except the init bug; wrapping steps were not judged: loops that never end cannot be run.

**Open.**  LT with a bound near INT_MAX and step 2^k > 1 at -O2 when the loop exits by a break in the body is not matched (body must be one block).

## `pu_factor`

- hash: 40661cb0c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks the unroll factor 4, 2 or 0 from the body size and the environment overrides.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing (trivial)

**Open.**  nothing

## `pu_emit`

- hash: 549f23f130
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Writes one instruction into the next free NOP slot of the preheader area, ICE when the estimate was too small.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing (trivial)

**Open.**  nothing

## `pu_temp`

- hash: fe22b75270
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a fresh TEMP vreg and returns it as an operand of the given type.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing (trivial)

**Open.**  nothing

## `pu_jumpif`

- hash: afe097f0a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits a JUMPIF with target and condition.

**Needs.**  none beyond the types

**Checked by.**  none needed

**Tried.**  nothing (trivial)

**Open.**  nothing

## `pu_test_exit`

- hash: b0295e755e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits `CMP x,n; JUMPIF target if !cond` (or TEST_ZERO / JUMPIF EQ) so control leaves for target unless the loop's own test holds on x.

**Needs.**  1. The condition is inverted correctly for the test the loop uses, including TEST_ZERO.
2. x is the value the loop's test reads (iv + e).

**Checked by.**  1. lines 761-768; L->cond is built in pu_match (642-644) from the jump condition, top/bottom, and operand swap.
2. callers pass E or iv + L->e.

**Tried.**  out/t1.c (opus verification: `do..while (--n)`, `while (i != n)`, `while (n-- > 0)`, x86_64 judge): 7 of 7 lines ran, `same`.

**Open.**  A program with alias 1/2 and an unrolled remainder was not judged: b1.c f1-f3 had bodies too large to unroll.

## `pu_imm`

- hash: 9a98ec8997
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds an int32 immediate operand of type bt from v.

**Needs.**  none beyond the types (only caller: TEST_ZERO, v=0).

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_next_real`

- hash: 9fcb8d8a48
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  First non-NOP index >= i, up to end+1.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_prev_real`

- hash: b32ef7dd30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Last non-NOP index <= i, down to start-1.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_slots`

- hash: eb2e44b788
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies q's dest/src1/src2/slot3 operands into o and returns a presence mask.

**Needs.**  none beyond the types (SLOT3 ops are MLA-like; caller requires dest+src1+src2).

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_body_op_ok`

- hash: 4d56ba1449
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whitelist of ops allowed in an unrolled body.

**Needs.**  none beyond the types; answer no is safe.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_int_btype_ok`

- hash: 2254a7f9ca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for register-width integer btype.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_biv_find`

- hash: 5c3193e2b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of BIV with vreg vr, or -1.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_temp_find`

- hash: be2bfd2d51
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of vr in the loop's TEMP list, or -1.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_defs_in`

- hash: 2b9deacc44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts defining instructions of vr in [lo,hi], sets *last.

**Needs.**
1. every def of vr appears as slot-0 dest of an op with has_dest
2. a dest that only reads (lvalue store through vreg) is not counted

**Checked by.**
1. lines 174-177 (only slot 0 is a dest; ops with a second dest do not exist, UMULL/SMULL carry a 64-bit dest, SLOT3 is an accumulator)
2. irop_dest_defines_vreg line 177

**Tried.**  p1-p3 shapes; counts of 1 and >1 both ran. No difference.

**Open.**  Inline asm outputs not examined.

## `pu_ctl_insn`

- hash: f1d0a54e14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for the loop's exit CMP/JUMPIF when the loop is top-tested.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial)

**Tried.**  nothing needed.

**Open.**  nothing.

## `pu_biv_var_ok`

- hash: c96070e9cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether the dest d is a legal BIV: register-width, non-volatile, VAR/TEMP/PARAM, address not taken.

**Needs.**
1. integer width
2. not volatile
3. no pointer access to v's slot

**Checked by.**
1. line 192 pu_int_btype_ok
2. line 193
3. line 199 (LEA scan only; open report pu-bound-written-through-pointer concerns the bound, not the BIV)

**Tried.**  p3 h1/h2/h3: &i taken, written through pointer in loop; rejected, outputs agree.

**Open.**  Address escaping without a LEA (e.g. nested-function frame) not examined.

## `pu_copy_of`

- hash: 6b2d674ad5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says TEMP t is a single `t <- v` copy before index hi in the body.

**Needs.**
1. t TEMP with exactly one def in the loop
2. def precedes hi and is in the body, not the control insn
3. src is a value of v with equal btype

**Checked by.**
1. 206
2. 207
3. 210-214

**Tried.**  p2 g1/g2/g3 exercised it (all lines ran), no diff.

**Open.**  Whether v is redefined between copy and add: relies on v having one def (pu_match_biv:246).

## `pu_step_add`

- hash: 9139460932
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Matches ADD/SUB d,s,#imm and returns the signed step.

**Needs.**
1. no barrel shift on the add
2. imm is immediate, s a vreg value, same btype
3. step non-zero

**Checked by.**
1. 222
2. 225
3. 229

**Tried.**  p1 f1/f2/f5 and p3 h4 (narrow) ran: no diff.

**Open.**  imm64 truncation by pu_imm/int32 not examined for 32-bit (not reachable on ARM).

## `pu_match_biv`

- hash: da942062ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Recognises a loop BIV with shapes A/B/C and fills PuBiv.

**Needs.**
1. v is a legal BIV var
2. exactly one def of v in the loop
3. shape C: t1 single def, before i, in body
4. add is const step of matching btype
5. alias copy via pu_copy_of

**Checked by.**
1. 242
2. 246
3. 259-262
4. 267
5. 273

**Tried.**  p1-p3: shapes A,B,C (C lines 260-264 never reached by the judge, seen only via other lines), no diff.

**Open.**  Shape C with register STORE (260-264) never ran; open.

## `pu_temp_reads`

- hash: 665ef5c8f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts reads of TEMP t in the body not by the dropped chain insns.

**Needs.**
1. every operand slot read is counted
2. the BIV def and dead add are skipped only when truly dropped

**Checked by.**
1. 294-297 via pu_slots
2. 290

**Tried.**  p2 g1-g4 ran it, no diff.

**Open.**  Line 297 reached only partly; a read in slot3 not tried.

## `pu_scan_body`

- hash: 3646f7853a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Accepts a loop body for partial unrolling only if every op is rewritable and every TEMP is defined once and read after its def; collects the body TEMPs and a live-in count.

**Needs.**
1. Every non-skipped, non-control op is one the rewrite handles (357, 359).
2. No volatile access or volatile variable in a non-legacy body (372, 384).
3. A BIV is only defined by its own def, is never a destination elsewhere, and is only read by value (404-409).
4. No spilled (llocal) operand (399).
5. A body TEMP is defined exactly once in the loop and not twice (424-428).
6. A TEMP read in the body without a body def has no def anywhere in the loop (carried value) (435).
7. A TEMP defined in the body is not used outside the loop (not here: pu_temps_local, caller).
8. Memory written through a pointer is not a BIV/bound the pass reads once (not here; open report).
9. A TEMP defined in operand slot 3 (a second destination) would need renaming too.
10. live_in is only a pressure estimate (445); a wrong count is not wrong code.

**Checked by.**
1. 357, 359-361.
2. 372, 384.
3. 404-409.
4. 399.
5. 424-428.
6. 435-436.
7. loop_unroll_partial.c: pu_temps_local (451), but it tests only L->temps, i.e. temps defined in slot 0.
8. NOTHING (open reports pu-bound-written-through-pointer.md, pu-guard-switch-entry-skips-the-guard.md; they belong to pu_invariant / guard code).
9. NOTHING: slot 3 is treated as a read (the 380 loop defines only for s == 0); no op reachable on x86_64 seen to define a temp there.
10. 445.

**Tried.**
- 8: out/b4.c f, out/e2.c g (local written through pointer in loop): same.
- alias symbols (a1.c, b1.c, d2.c): a1.c is o0 (tentative `int g1;` with alias g2 is a separate object at -O0, the known alias-of-tentative-variable bug); initialised alias b1.c, d2.c: same.
- volatile (a2.c, e1.c), calls in body (e1.c f), struct/double/float bodies (c3.c), carried values (c2.c; b3.c and a3.c are unclean: signed overflow in the program, UBSan, so they prove nothing), stack arrays (d1.c, e2.c): same.
- 9: UMULL-style 64-bit products (b2.c): same; the op never reaches the pass in a form that defines slot 3.

**Open.**  Weak: the code hardly ran. Never reached: 358 (op rejected), 378 (legacy volatile store), 425 (second def of a temp), 436 (carried temp). Lines 390-395 (symref collection) ran only in a few programs. Condition 9 not exercised at all; run only the x86_64 build, so ARM-only ops (UMULL, MLA, SELECT, BFI) were not seen.

## `pu_match`

- hash: f5bf345c15
- status: draft
- report: pu-64bit-immediate-bound-truncated.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Recognises a small innermost counted loop for the partial unroller (bottom-tested JUMPIF to the start, or
top-tested with a back JUMP), fills PuLoop (body range, compare, exit, BIVs, control IV, bound, condition, entry offset
e) and returns 1 when the loop can be unrolled.

**Needs.**
1. The loop is one contiguous span whose header is its first instruction, small (PU_MAX_SPAN), not marked no_unroll.
2. The test is a CMP/TEST_ZERO directly before the exit JUMPIF, in the header block; the exit is outside the span.
3. The body is one block (top-tested: the pre-test part is in the header block).
4. The compare's operands are register-width integers; one is a BIV with a constant step, the other invariant.
5. The bound can be materialised as it is in the rewrite (its width and value).
6. The condition fits the step direction; a bottom test of the value before the step only with `!=` (wrap).
7. A barrel-shifted compare operand is refused.

**Checked by.**
1. 542-546.
2. 549-561, 568-578.
3. 585-602.
4. 611 (pu_int_btype_ok: INT32, INT64 too on PTR_SIZE 8), 613-627, pu_invariant (324-332).
5. NOTHING: pu_invariant 327 accepts an I64 immediate, pu_rewrite 969 truncates it with pu_imm ->
   pu-64bit-immediate-bound-truncated.md (verifier).
6. 628-644 (pu_cond_ok 334-341).
7. 605-606.

**Tried.**  x86_64 mode (opt_unroll_loops is set at -O2 only for x86_64, libtcc.c:5348-5350; on ARM only with -funroll-loops, INT32 counters). 8 programs: unsigned `!=` loops, do-while, step
4/2/-4/8, `i - 4 < n` (a4, the top-test path), 64-bit counters and bounds (a3, b1-b4). b1/a3: -O2 hangs on a 64-bit
constant bound above 2^31 -> pu-64bit-immediate-bound-truncated.md. Others same.

**Open.**  Lines 588, 592-594, 616, 624-625 (operand order swapped, NOPs in the body) not run. The alias forms (t0/t1
copies of the IV, `L->alias` 1/2) only through what the programs produced.
