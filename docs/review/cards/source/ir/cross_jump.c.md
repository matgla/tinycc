# source/ir/cross_jump.c

## `tcc_ir_region_merge`

- hash: a8e538921c
- status: draft
- report: region-merge-param-first-def-conditional.md, region-merge-store-through-param-pointer.md, region-merge-asm-goto-label-inside-copy.md, region-merge-asm-goto-enters-case-copy.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  After register allocation, a single-entry region (a jump or switch-table target up to its JUMP/RETURN) that repeats an
earlier region becomes a `JUMP` to the earlier one and its instructions become NOPs; two case bodies that differ only in a constant
equal to their own case value are merged too, the kept body then reading the switch selector in place of the constant. Returns the
number of merges.

**Needs.**
1. The two regions have the same ops, operands, widths, signedness, shifts and slot-3 data, instruction by instruction.
2. A vreg live into the region is the same vreg in both copies (not merely a vreg of the same kind).
3. A vreg that is paired (A's `t` for B's `u`) is first defined inside its region on every path to its reads: a read of the incoming value would
   read A's vreg where B's was meant. A PARAM has an incoming value; a store through a pointer vreg is a read of it, not a definition.
4. A paired vreg occurs nowhere outside its region (counts equal on both sides).
5. A call's instructions (params, call, result) are all inside the region and the call ids pair one to one.
6. The region does not consume condition flags set before it.
7. Jumps: either the same target outside and past the removed copy, or a target inside its own copy at the same position.
8. The removed copy B has no entry but `b`: inner targets are reached only from inside B (jumps, switch table, `goto *p`, `asm goto`).
9. Running A from `b` overwrites no register or frame slot that holds a value live at `b` and not live at `a`.
10. Case-constant merge: when A is entered, the selector equals the case value of A. So A has no entry but the switch table
    with a single value (no jump, no fall-through, no `asm goto`), and the same for the removed B.
11. Case-constant merge: the selector's location is live over the whole kept body, is callee-saved or on the frame and is written by nothing in it.
12. Case-constant merge: the replaced immediate has the width and signedness of the selector read that replaces it.
13. A region carrying selector reads is never reused as the target of an exact copy (or another parameterisation), nor contains one.
14. The inner targets of the kept body A are reached only from inside A when A is rewritten to read the selector.
15. The flag/early-out conditions (function has no computed goto, no `IJUMP`) hold.

**Checked by.**
1. cross_jump.c: rm_insn_same (956-978), rm_insn_same_case (1288-1317), cj_operand_same (96-131).
2. cross_jump.c: rm_match 1486-1488 (`!paired && va == vb`), 1484-1485.
3. NOTHING (reports: region-merge-param-first-def-conditional.md for a conditional write of a PARAM, region-merge-store-through-param-pointer.md
   for `*p = ..` through a PARAM: `cj_defines` 250-257 answers yes for both).
4. cross_jump.c: rm_match 1493-1511 (`e->cnt != occ`).
5. cross_jump.c: rm_match 1474-1477 and 1496-1500.
6. cross_jump.c: rm_match 1419-1422.
7. cross_jump.c: rm_match 1423-1436, 1440-1441, 1447-1449.
8. rm_match 1451-1467 for `goto` and switch targets; NOTHING for an `asm goto` label (report: region-merge-asm-goto-label-inside-copy.md);
   `goto *p`: cross_jump.c 1536-1540.
9. NOTHING in this function (it relies on the register allocator giving interfering values different registers).
10. cross_jump.c 1646 (`jrefs`, fall-through), 1620/1628 (several table entries, default); NOTHING for an `asm goto` entry (report:
    region-merge-asm-goto-enters-case-copy.md).
11. cross_jump.c: rm_case_accept 1357-1376, rm_sel_clobbered 1185-1233, rm_case_selector 1239-1275.
12. cross_jump.c: rm_insn_same_case 1299-1306 (btype, unsigned, tag), rm_sel_operand_ok 1143-1152.
13. cross_jump.c 1677 (`pown[a]`, start only), rm_case_accept 1326-1340; the interior of an exact-copy target A is not tested (NOTHING for that part).
14. rm_case_accept 1342-1355; the `asm goto` entry as for 8 (same report).
15. cross_jump.c 1536-1540.

**Tried.**
3. out/p2.c (conditional write of a PARAM) and out/p3.c (store through a PARAM pointer): hit, `region_merge` at -O1/-O2/-Os. out/c3.c (a PARAM written
   unconditionally first, then a loop): same, merged correctly.
8. out/b1.c (`asm goto` into the middle of the removed copy): hit. out/b3.c (`goto` instead): same, merge refused.
9. out/r1.c, out/r2.c: a variable defined between the two bodies, live across the second one, a callee-saved temp in both: `region_merge` did not
   fire (the bodies read different phi copies); allocator kept the registers apart in what ran. Weak.
10. out/b2.c (`asm goto` to the kept case body): hit. out/b4.c (`goto` instead): same, merge refused.
12. out/n5.c signed char, n6.c short, n7.c unsigned short selectors with negative/large case values stored to an int: merged, same. n1.c, n3.c, n4.c (64-bit
    destination, or unsigned 0xFFFFFFFx cases): `region_merge` did not fire at all, so nothing shown for a 64-bit destination.
7. out/c1.c (`<` against `>`), out/c2.c (signed against unsigned compare): not merged as wholes, the common tail was merged, same. out/c5.c (same ops, jump
   over a different number of instructions): not merged, same.
13. Not attacked (see Open).

**Open.**
- Condition 9: no program shows it either way; the register allocator's liveness for a value defined between the copies and read only on a path
  the program never takes was not examined.
- Condition 13: an exact copy merged into a kept body that contains, past its start, a region that reads the selector (needs a switch label inside a
  region that continues past a RETURN because of a forward jump); `pown` is tested only at `a` (line 1677). Not built.
- Why regions that end in `RETURNVALUE #imm`, or consist only of stores to a volatile global (t4, t6 in out/), are not merged by this function
  (another pass merges the tails): unexplained, no wrong code seen; the coverage of those shapes is weak.
- Lines never run: 1540 (IJUMP), 1598 and 1631-1632 (`goto out`: unknown call id or switch table), 1674, 1678, 1709-1710 in some files (the
  rewrite itself, 1707-1711, ran in b2.c). 64-bit, VFP and struct operands, and RM_MAX_LEN/RM_BUCKET_TRIES limits were not attacked.
- Fixes for the first two reports are the same line of `cj_defines` (PARAM never defines; an lval dest never defines); the tail merge in
  the same file uses `cj_defines` too and was not tested.

## `tcc_ir_cross_jump_alloc`

- hash: 7227520e10
- status: draft
- report: cross-jump-flag-trim-before-verify-shrink.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  After register allocation, for two exits (JUMP to the same target, RETURNVOID, RETURNVALUE of the same value) whose instruction tails are equal, it turns the later exit's tail into NOPs plus one JUMP into the earlier tail, and marks the kept tail's first instruction as a jump target; returns the number of merges.

**Needs.**
1. Both exits leave to the same place: same JUMP target, both RETURNVOID, or RETURNVALUE of the same operand.
2. The merged instructions are equal: op, immediates, symbols, frame slots, width and signedness, annotations (barrel shift, 64-bit half bits, bfi).
3. Every vreg operand is the same vreg in both tails, or defined inside its tail, used nowhere else and paired one to one, or a value flowing in that sits in the same location in both and is not redefined in the tail.
4. The kept tail, run from the other path, writes no register or slot that holds a value live there (scratch included).
5. Nothing enters the removed tail anywhere but at its first instruction (jump targets, NOPs that are targets, `goto`, `asm goto`).
6. The merged tail does not begin with an instruction that consumes flags set before it (SELECT, SETIF, ADC_USE...), also after the tail was shortened by the verify and call passes, and no code generator fusion across the new jump target skips an instruction of the tail.
7. A call inside the tail is whole inside it: its parameters and the call, with call ids paired one to one.
8. The JUMP goes into an instruction of the removed copy that has an operand slot; the removed exit is not itself a jump target.
9. The kept tail's first instruction is a jump target, so the code generator forgets its caches there.
10. Function level: no label address, no returns-twice call.
11. Counts taken once at the start (`occ`, `callocc`) stay safe after earlier merges; a later merge that removes a tail holding an earlier merge's target keeps it reachable.

**Checked by.**
1. 785-789 (`keys`, `cjl_same_exit`: same JUMP target, `cj_operand_same` of the returned value, no barrel shift).
2. 803 (`cjl_insn_same` -> `cj_insn_same`, `cj_operand_same`, annotation getters).
3. 838 (`cjl_verify`: pairs, `occ` counts 702, same-location with `cjl_defined_in` 656-657, returned value 666-697).
4. NOTHING (the allocator's liveness is the only guard; `cjl_verify` compares vregs and same-location pairs, nothing here reads the registers live on the other path).
5. 800-803 (entry scan between the instructions), 812, 848-849.
6. 815-833 trims once, before 838-841 shorten the tail: NOTHING after the shrink (bug, report); and NOTHING in the code generator (`codegen.c` 5729-5760 SUBS+IT peephole ignores `is_jump_target`).
7. 839 (`cjl_calls_whole`, 562-611), cut at 841.
8. 789 (`qb->is_jump_target`), 855-863 (`jslot`), 862.
9. 873.
10. 734.
11. 748-771 count the original IR: removed copies only over-count (conservative); 849 and 812 for targets inside a tail; no line recounts after a merge.

**Tried.**
- 4: a value defined in the B branch after the kept tail and live over it (t1.c, t2.c, one and four such values, switch with `if (k == 2) return w`): same, phi copies in the tails keep the register of the value; the allocator never gave the kept tail's temporaries a register that the other path holds.
- 6, SETIF consumer with a CMP that fails verification (t3.c): same, and correct: each path sets its own flags.
- 6, SELECT with else-arm in the destination register, predicated-ALU fusion `tcc_ir_ifconv_match_predicated_select` (t4-t13.c): the allocator gave dest != else every time; no merge of that shape reached.
- 3, values brought in by different vregs in the same register: call results (t19.c), 64-bit results (t20.c), a VAR redefined after the tail start (t21.c), returned values (t17.c): same.
- 2, narrow signed/unsigned returns and stores (t18.c), signed/unsigned compare (t22.c): same.
- 5, a `goto` and an `asm goto` into the middle of the removed tail (t27.c, t28.c): same, the entry scan stopped the merge.
- 7, calls in tails, a call whose first parameter differs so the tail is cut (t16.c, t24.c): same.
- RETURNVOID tails with a differing first instruction (t23.c): same.
- 64-bit `!=` constant compare + select (t26.c): missed, nothing merged.

**Open.**  Condition 6 is broken: `out/t14.c` (tails end in a jump) and `out/t25.c` (tails end in `return`) are judged "hit"; with either of `cross_jump`, `cross_jump_alloc` disabled it still hits, with both disabled it does not; report `cross-jump-flag-trim-before-verify-shrink.md`. Not seen: the second code generator fusion (`tcc_ir_ifconv_match_predicated_select`) with a jump-target SELECT; any miscompile of condition 4 (the allocator's liveness sharing, `ra_alive_reg_shareable`, was read, not broken); `cjl_verify` with an 8-byte pair whose halves overlap another pair; stack-passed call arguments in a merged tail; `keys` update lines 876-878 (speed only). Lines never run in "same" verdicts: 823-825 and 828 (flag trim with a producer in the tail), 858-863 and 868 (RETURNVOID with the jump put into a tail instruction) were not reached by any "same" verdict. Weak spots: the pass sees few merges in programs without a `switch` of equal case bodies; most programs ran 85-105 of 125 lines.

## `tcc_ir_branch_tidy`

- hash: 3482d456bf
- status: draft
- report: branch-tidy-stale-jump-count-after-threading.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  After the post-RA merges it retargets every JUMP/JUMPIF that lands on a JUMP to that JUMP's target, turns
`JUMPIF c -> L; [identity moves]; JUMP X; L:` into `JUMPIF !c -> X` (the JUMP becomes a NOP), drops a JUMP to the next
instruction, and NOPs what the entry no longer reaches; up to four rounds, returns the number of changes.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. Nothing enters the body except fall-through, JUMP, JUMPIF and switch-table edges: no label address, IJUMP, asm goto,
   setjmp family, non-local goto.
2. `refs[x]` is exact when phase 2 reads it: every JUMP/JUMPIF/table entry landing on x (NOP runs resolved), including the
   ones phase 1 has just retargeted.
3. Threading a branch past JUMP t gives the same flow: t is a JUMP, is not the branch itself, and its target f is in range
   and not t (a JUMP leaves the flags alone, so a JUMPIF keeps its meaning).
4. A retargeted branch's new target is flagged `is_jump_target` (codegen peepholes and the flag windows read it).
5. In phase 2 nothing but the JUMPIF's own fall-through enters the JUMP j or one of the moves skipped over.
6. A skipped move emits no code, as codegen sees it (the same test as `ir_codegen_is_identity_move`).
7. ... and still emits none after the allocation changes that follow the first call (phase-3 scratch fixup, funcparam
   pre-patch in codegen.c), since inverting moves the move from the X path to the L path.
8. `invert_condition` gives the exact complement for the flags the JUMPIF reads (float compares, whose NaN convention
   is "LT/LE/EQ ordered, the rest their negation", included); a condition it cannot invert is left alone.
9. The JUMPIF's target, NOPs resolved, is the first instruction after the JUMP j.
10. j does not jump into the range it is removed from (itself, the skipped NOPs/moves).
11. A JUMP whose target, NOPs resolved, is the next executed instruction may go.
12. The reachability walk follows every edge (JUMP/JUMPIF targets, fall-through of every op that can fall through, switch
    tables), so what it does not mark is dead; no op that does not return is treated as falling through into live code
    the wrong way round.
13. After the retargeting the post-RA state stays valid: live intervals (also for a new back edge), operand caches,
    `ir_to_code_mapping` inputs; the pass never sees an operand slot shared between two instructions.

**Checked by.**
1. 1904 (`func_has_label_addr`, `tcc_ir_calls_returns_twice`, frame.c:582), 1906-1911 (IJUMP, NL_SETJMP, SETJMP, INLINE_ASM).
   The setjmp test is by direct callee name only (frame.c:586-595).
2. NOTHING. 1920-1944 count at the start of the round; 1967-1970 retarget and do `refs[t]--` without `refs[f]++`, and the
   threading of t itself later does `refs[f]--`. Reported: branch-tidy-stale-jump-count-after-threading.md (hit, out/e4.c).
3. 1954-1957.
4. 1968-1969 for phase 1 (f < n). Phase 2 relies on x already being flagged because j targeted it (no line).
5. 1981-1984 (`!refs[m] && !is_jump_target` for moves, `refs[j]` for the JUMP) -- only as good as 2.
6. 1859-1870 `bt_identity_move`, called at 1982; same register, VREG/non-lval/non-pair, matches codegen.c:3007 and
   `mach_writeback_dest` (arm-thumb-gen.c:767, no code for the same register).
7. NOTHING in this function. codegen.c:1945-1963 (`try_reassign_scratch_conflict` refuses `phi_pinned`, `co_member` and a register shared
   with an overlapping interval) keep a coalesced pair together; `ir_codegen_pre_patch_funcparam_allocations`
   (codegen.c:2543-2572) refuses an `is_jump_target` successor. No `phi_pinned` here, unlike post_ra_forward_diamond
   (if_convert.c:970).
8. 1996-1998 with `invert_condition` (opt/util/cond_util.c:206); the backends' float tokens (arm-thumb-gen.c:3240 mapcc,
   ir/gen/float.c) are complementary pairs.
9. 1988-1995.
10. 1984 (`refs[j]` is non-zero for a self-jump or a jump into the skipped NOPs, since NOP targets resolve to j).
11. 2011-2017.
12. 2024-2057 with `bt_uncond` 1822-1839; switch tables 2037-2050. Over-approximating (calls to noreturn functions fall
    through) is the safe direction.
13. NOTHING in the pass. function.c:1385 builds no operand cache; codegen.c:4802 ("no operand cache built yet") and
    codegen.c:7723-7728 (frees `mop_cache` afterwards). Interval validity: jump_thread.c:73-90 argues the same for post-RA
    threading.

**Tried.**
- 7: out/b3.c (ROMFS `name_len` shape and a goto-found scan), out/d1.c (phi copies between K and the JUMP): same. No program
  forced a phase-3 scratch fixup or a funcparam pre-patch next to a skipped move: weak.
- 13: out/d3.c and out/e4.c thread branches to a loop head (back edges), out/b4.c has loops with continue/break/goto and
  merged tails: same apart from the reported hit.
- 1: out/g1.c (computed goto; hit, but it is the known jumpif-invert-ignores-label-address.md, TCC_DISABLE_PASS=jt:invert
  makes it "same", branch_tidy returns at 1910), out/g2.c (asm goto), out/g3.c (setjmp/longjmp): same.
- 8: out/b1.c (double and float chains with NaN, merged tails), out/h1.c (`__builtin_*_overflow` and sign tests): same;
  line 1998 never ran.
- 3, 5, 9, 11, 12: out/c1.c, c2.c (goto into a removed copy: JUMPIF threaded), out/b2.c (dense switch with duplicate
  bodies: tables counted and walked), out/b4.c (compare against zero), out/g4.c, h1.c: same.

**Open.**  The reported bug needs three JUMPs in a row after post-RA threading; I only got that with `-fno-jump-threading`
(the pragma in the program) and could not make cross_jump or region_merge produce it with the default flags. The same
stale count could also act through a JUMPIF at the head of the chain (phase 1, line 1959-1966) or through a skipped identity
move; not tried. Lines no program of mine ran: 1940 (table entry on a NOP), 1958, 1987 (CBZ candidate with a far X),
1998 (non-invertible condition), 2016 (phase 3, target on a NOP run). The 64-instruction span used for the CBZ test
(`BT_NEAR_SPAN`) counts IR instructions, not bytes; only the code size could suffer, not tried. The 4-round limit and
the codegen.c callers (4802, 7723, after cross_jump_alloc) were read, not run separately.

## `tcc_ir_cross_jump`

- hash: 996c79c398
- status: draft
- report: cross-jump-flag-trim-before-verify-shrink.md, region-merge-param-first-def-conditional.md, region-merge-store-through-param-pointer.md, cross-jump-postinc-ignores-increment-slot.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Merges identical pre-RA tails ending in `JUMP` to the same target by NOPing the later tail and redirecting its `JUMP` into the earlier tail.

**Needs.**
1. Function has no computed-goto label addresses (`!ir->func_has_label_addr`) and no uncounted internal jump targets (`is_jump_target` on `jb`, skipped `NOP`s, or `tail_b[0..k-2]`).
2. Paired instructions must agree on opcode, operands, side-table annotations, and any hidden operand slots (including `LOAD_POSTINC`/`STORE_POSTINC` slot 3 increment).
3. Merged tail must not start with a flag consumer (`cj_reads_flags`) whose producer lies outside the merged tail, even after `cj_verify` shrinks `k`.
4. Every differing vreg in the two tails must be defined in its own tail (never a `PARAM` or `*ptr` deref dest) and used nowhere outside it (`occ[]`).

**Checked by.**
1. Lines 325, 369, 385-386, 397, 427-428.
2. Line 388 (`cj_insn_same` -> `cj_has_slot3`) — fails for `LOAD_POSTINC`/`STORE_POSTINC` slot 3 (`cross-jump-postinc-ignores-increment-slot.md`).
3. Lines 402-421 — flag trim runs *before* `cj_verify`, not re-run after shrink (open `cross-jump-flag-trim-before-verify-shrink.md`).
4. Line 421 (`cj_verify` -> `cj_defines`) — `cj_defines` mishandles `PARAM` and `is_lval` non-`TEMP` dests (open `region-merge-param-first-def-conditional.md`, `region-merge-store-through-param-pointer.md`).

**Tried.**  `out/t06_postinc_cross_jump.c` (`hit` at `-O1`, `-O2`, `-Os` via `cross_jump` and `cross_jump_alloc`, `same` with `TCC_DISABLE_PASS=ra:load_postinc`); `out/t11_store_postinc_cj.c`, `out/t12_switch_table_cfg.c` (`same`, 82 of 95 lines).

**Open.**  Nothing.

## `tcc_ir_drop_jumpif_to_next`

- hash: e81b7889c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  NOPs each JUMPIF whose target equals its fall-through (NOPs skipped), plus the CMP/TEST_ZERO just before it when
nothing else reads those flags and no operand is a memory read; returns the number of instructions removed.
Weak review: the judge never ran the rewrite (lines 1784-1799).

**Needs.**
1. Taken and not-taken paths reach the same instruction (only NOPs differ).
2. The JUMPIF has no effect besides choosing the path.
3. The removed compare's flags have no other reader: straight on, through a branch, or through a join.
4. Every op that reads flags carries IR_HZ_FLAGS_READ, and every IR_HZ_FLAGS_SET op overwrites all the flags that a later reader uses.
5. The removed compare has no other effect (volatile or trapping memory read).
6. Codegen needs the compare for nothing else (no earlier instruction left unemitted because the compare would do its work).
7. A hidden entry (`&&label`, asm goto) at the JUMPIF or compare stays valid after they become NOPs.
8. The callers' CFG, SSA phis and liveness are rebuilt or still valid after the removal.

**Checked by.**
1. 1776-1783.
2. 1774 (only JUMPIF is taken).
3. 1792 -> flags_read_after 1750-1758 (a read, branch, call or end of function keeps the compare; a join falls in the straight scan).
4. source/ir/op_props.c lists JUMPIF, SETIF, SELECT, ADC_USE, SUBC_USE as readers and CMP, TEST_ZERO, FCMP, ADC_GEN, SUBC_GEN as setters. That codegen agrees with the table: NOTHING.
5. 1796 (is_lval, llocal). A volatile object reaching the compare as a non-lval operand: NOTHING here (expected to be a separate LOAD from the front end, not verified).
6. NOTHING (by reasoning only: codegen fusions look for the compare, which is then absent).
7. A NOP stays a position and control falls through it (1784, 1798); no line needed.
8. regalloc_entry.c: tcc_ir_ssa_regalloc rebuilds the CFG and zeroes block_phis (3369-3377; phis are already explicit copies). regalloc.c:1065 relies on a removal needing no fix-up: NOTHING.

**Tried.**
- 4, 5, 6, 8: out/b.c, c.c, e.c-i.c judged "same", and a.c after a fix: volatile/double/64-bit conditions with empty or dead bodies, inline-CAS shapes, SRA'd optionals, dead phi cycles, dead frame stores, computed goto. None reached lines 1784-1799, so none of them tests these conditions.
- Same with TCC_DISABLE_PASS=branch_tidy,jt:thread,jt:dce,ra:branch_thread (a.c, c.c, e.c, f.c) and eliminate_fallthrough,jump_threading,fallthrough,branch_tidy (b.c, c.c, e.c, g.c; some of these names may match no pass): removal still not reached.
- d.c, f.c, h.c with `-minline-atomics` by pragma: "same", removal not reached; the h.c dump still shows calls, so the inline compare-exchange of the header comment was probably never produced.

**Open.**
- The rewrite itself was never executed by a program; all conditions rest on reading.
- No source shape found that leaves a branch-to-next for this function. The comment's cases (Zig C backend output, inline compare-exchange) are the places to start.
- regalloc_entry.c:3369 short-circuits: with branch_changes != 0 the first call is skipped. By reading, only a missed optimisation (regalloc.c:1065 calls it again), not checked.
- tests/unit/arm/armv8m was not searched for a direct unit test of the CMP removal beyond comments that mention the function.

## `cj_mergeable_op`

- hash: 22115fa0b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 0 for ops that must not sit in a merged tail (jumps, calls, params, returns, asm, setjmp, VLA), else 1. Deciding.

**Needs.**  1. Every op whose merge is unsafe is in the 0 list.

**Checked by.**  1. Lines 41-60 list them; the default 1 relies on no other such op existing (not enumerated against the full op list).

**Tried.**  Programs t1.c (tail with stores and ALU ops) only reached it indirectly; no op outside the list found to break it.

**Open.**  Ops outside the list (longjmp variants) were not tried.

## `cj_reads_flags`

- hash: 5a1a74a1e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when op reads flags or carry.

**Needs.**  none beyond the types

**Checked by.**  trivial table lookup (IR_HZ_FLAGS_READ).

**Tried.**  none

**Open.**  nothing; a missing bit would be in op_props.

## `cj_sets_flags`

- hash: 1aaeb2ce1d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when op sets flags, except ADC_GEN/SUBC_GEN.

**Needs.**  none beyond the types

**Checked by.**  trivial; excluding carry producers is conservative (comment at 76-77).

**Tried.**  none

**Open.**  nothing.

## `cj_has_slot3`

- hash: 484fceb77d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when op uses operand slot 3.

**Needs.**  none beyond the types

**Checked by.**  trivial lookup.

**Tried.**  none

**Open.**  nothing.

## `cj_struct_same`

- hash: db696201d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True when two struct operands have equal aux_data and equal types.

**Needs.**  1. aux_data equal. 2. Types equal by t and ref.

**Checked by.**  1. line 90. 2. line 93.

**Tried.**  t2.c (struct copies `gs = *a` in both branches) and two more 16- and 80-byte struct copy tails (verifier): the front end scalarises the copy or calls memcpy, so no STRUCT-btype operand reached a tail; the function ran in no program. Rework 2026-12-10: r2.c (identical tails reading fields of a 48-byte struct passed by value, `s.v[3] + s.v[11]`, and returning a by-value struct P in two branches) ran it, 4 of 5 lines (not 91), same at every level; r1.c (24-byte struct param reads, struct copies, `*dst = s` tails) did not reach it.

**Open.**  Struct types compared by t/ref only, not size of a copy. The aux_data-differs exit (line 91) never ran; a pair with equal aux_data but different struct types was not built.

## `cj_operand_same`

- hash: 3be068d230
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when two operands have identical shape and constants; which vreg is left to cj_verify. Deciding.

**Needs.**  1. Same tag, btype, flags, is_param, aux. 2. Equal constants, 64-bit values, symbol and addend. 3. Vreg type equal (VAR vs TEMP vs PARAM).

**Checked by.**  1. lines 100-104. 2. lines 119-126. 3. lines 105-109.

**Tried.**  none

**Open.**  t2.c (same, correct TEMP pairings) ran 19 of 27 lines; 64-bit constant and symbol branches (118-122, 128-129) not run. Vreg identity is left entirely to cj_verify, whose pairing is wrong for PARAMs (see cj_verify).

## `cj_insn_same`

- hash: c6dd5ed4d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when two instructions have equal op, operands, slot 3 and the side tables (barrel shift, shift64, zero half, bfi). Deciding.

**Needs.**  1. Op mergeable. 2. All operands same. 3. Side-table entries equal.

**Checked by.**  1. line 135. 2. lines 137-143. 3. lines 144-147.

**Tried.**  none

**Open.**  t2.c ran 13 of 14 lines (not 143, slot 3); t1.c's merge needs it too.

## `cj_mix`

- hash: dd9d9f82c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  FNV-style hash step.

**Needs.**  none beyond the types

**Checked by.**  trivial.

**Tried.**  none

**Open.**  nothing.

## `cj_insn_key`

- hash: e41b34c548
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fingerprint of an instruction: equal instructions (by cj_insn_same) get equal keys.

**Needs.**  1. Everything cj_insn_same compares is either hashed or coarser in the key.

**Checked by.**  1. Key hashes op, tag, btype, vreg type, imm and symref; coarser than cj_insn_same, fine.

**Tried.**  none

**Open.**  t2.c ran 24 of 25 lines; unhashed 64-bit constants only make keys coarser.

## `cj_exit_key`

- hash: 6c13a4f1f2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hash of an exit's op, jump target and the instruction before it, used to skip hopeless pairs.

**Needs.**  1. Exits with equal tails get equal keys.

**Checked by.**  1. Same hashing as cj_insn_key; a mismatch only drops a merge.

**Tried.**  none

**Open.**  t2.c ran all 7 lines.

## `cj_vkey`

- hash: 52534a3590
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dense index of a TEMP, VAR or PARAM vreg, or -1.

**Needs.**  none beyond the types

**Checked by.**  trivial; bounds against next_temporary_variable etc.

**Tried.**  none

**Open.**  nothing.

## `cj_slot`

- hash: 6309d6a73c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Operand of slot s of q, or IROP_NONE.

**Needs.**  none beyond the types

**Checked by.**  trivial.

**Tried.**  none

**Open.**  nothing.

## `cj_defines`

- hash: 0355de94e4
- status: draft
- report: region-merge-param-first-def-conditional.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when slot s of q defines the vreg it names. Deciding.

**Needs.**  1. A slot-0 def is a pure def: the same instruction does not also read the vreg. 2. A PARAM is not treated as defined first when its entry value is live.

**Checked by.**  NOTHING for both: line 252-256 checks only slot index, store ops, lval/llocal.

**Tried.**  t1.c: `p = p*3+1; *out = p` in one branch and `q = q*3+1; *out = q` in another: tail merged, wrong output at O1/O2/Os. See cross-jump-param-pair-reads-entry-value.md

**Open.**  The same cj_defines answer starts the pair in cjl_verify (line 649, pass cross_jump_alloc), which repeats the merge when cross_jump is off, and in region_merge (open report region-merge-param-first-def-conditional.md); the fix belongs here.

## `cj_verify`

- hash: cfbe9ec4a8
- status: draft
- report: region-merge-param-first-def-conditional.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns how many tail instructions can be merged: vregs are the same or paired as tail-local defs. Deciding.

**Needs.**  1. A paired vreg is first defined in its copy, and not read by the same instruction. 2. A PARAM never starts a pairing, its entry value is live. 3. Paired vregs occur only in the tail (occ counts). 4. Pairing one to one.

**Checked by.**  1. NOTHING. 2. NOTHING. 3. lines 301-305. 4. lines 279-285.

**Tried.**  1/2: t1.c hit at O1/O2/Os (wrong output for c == 2 reads p's entry value). See cross-jump-param-pair-reads-entry-value.md

**Open.**  VAR first-def with a self-read (x = x + 1 on an uninitialised VAR) is the same shape, not tried.

## `cj_prev`

- hash: 0e300de98f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the previous non-NOP instruction before i, or -1.

**Needs.**  none beyond the types

**Checked by.**  trivial.

**Tried.**  none

**Open.**  nothing.

## `rm_map_home`

- hash: 0e5518b342
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hash of key into a power-of-two table.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `rm_map_find`

- hash: baeb5a737d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the slot of KEY in generation GEN, or NULL.

**Needs.**
1. cap is a power of two (mask) and the table always has an empty (other-generation) slot, or the loop never ends.
2. Stale slots of older generations act as empty.

**Checked by.**
1. rm_map_add: cap = 64 or doubled; load <= 1/2 by line 1038. Termination holds.
2. line 1026 (stamp != gen).

**Tried.**  Not run separately; p3.c (judged same) exercised lines 1025-1029.

**Open.**  gen must be >= 1 (zeroed slots have stamp 0): st->gen++ at 1470 before first use, so true.

## `rm_map_add`

- hash: 186817e6d4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Inserts KEY (known absent) into generation GEN, growing and rehashing the table when more than half full.

**Needs.**
1. KEY is absent in GEN (else a duplicate hides the first).
2. used counts the entries of GEN only; it is reset when GEN changes.
3. Rehash drops other-generation slots and keeps all of GEN.
4. The returned pointer is used before the next add on the same map.
5. gen != 0.

**Checked by.**
1. callers rm_vpair 1091-1101 (find first, add only when neither side exists).
2. line 1036-1037.
3. lines 1044-1051 (stamp == gen only; new array is zeroed so probing stops).
4. rm_vpair 1101-1104 uses ea at once; the second add is on the other map, so ea stays valid.
5. rm_match 1470.

**Tried.**  p3.c reached the add path (1036-1043, 1054-1059) but never the grow path 1045-1050 (needs >32 pairs).

**Open.**  The grow path was not run (RM_MAX_LEN may bound pairs below 32; not checked). Read as correct.

## `rm_vpair`

- hash: 66e11e1f3a
- status: draft
- report: region-merge-param-first-def-conditional.md, region-merge-store-through-param-pointer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pairs vreg key ka of copy A with kb of copy B; returns 0 on conflict.

**Needs.**
1. A key already paired on either side must be paired with the other key (both maps agree).
2. A new pairing starts only when may_start (both operands are defs in their copies).
3. A conflict reports 0 without changing the maps.

**Checked by.**
1. line 1094 (both directions of the map checked).
2. line 1099; caller rm_match 1489 passes cj_defines(qa..)&&cj_defines(qb..). Open reports region-merge-param-first-def-conditional.md and region-merge-store-through-param-pointer.md are about what the caller passes as may_start, not this body.
3. yes, only the cnt++ at 1096 changes state on success.

**Tried.**  nothing run beyond p3.c (same).

**Open.**  The two open region-merge reports sit in the caller's may_start; not re-derived.

## `rm_pair`

- hash: 84cb35be1b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same pairing for call ids on plain arrays, stamped with st->gen.

**Needs.**
1. ka, kb are < ncalls (the array size).
2. Stamps are cleared per generation by the gen counter.
3. Conflict returns 0 with no change.

**Checked by.**
1. rm_match 1475: rm_call_id; line 1566 rejects ids outside [0, ncalls) for every call op in the function.
2. gen++ at 1470; cstamp arrays zeroed at 1555-56.
3. lines 1115-1116.

**Tried.**  Not reached by p1-p4. p5.c (verifier: five cases `gc = K; gb = h(k, 1); r = h(gb, k);`) ran 12 of 14 lines (not 1116, 1121): same at every level.

**Open.**  Open: whether rm_call_id of a CALL and its CALLPARAM agree; not looked at.

## `rm_sel_operand_ok`

- hash: f185be7604
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Is o a plain non-lval, non-llocal vreg operand of 8/16/32-bit integer type, TEMP/VAR/PARAM.

**Needs.**
1. The operand is a value, not an address or a 64-bit/float/struct.
2. When it can stand for the case value, a read of it equals the switch value (width/extension).

**Checked by.**
1. lines 1146-1151.
2. NOTHING for a PARAM of narrow type: whether the register holds the extended value is assumed (AAPCS caller extension); address-taken is checked later in rm_case_accept 1371.

**Tried.**  Programs p2, p4 (signed char selector, negative cases) never reached the replacement lines (1300+), so not run. p3 (int selector) same.

**Open.**  Narrow-PARAM selector extension not tested.

## `rm_loc`

- hash: be3bf1a661
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Where an allocated vreg lives: core register mask or frame offset; 0 if unknown.

**Needs.**
1. The allocation is final (after register allocation).
2. A vreg has one location for its whole life (no interval splitting).
3. Registers it names are only core; a VFP vreg yields an empty mask.

**Checked by.**
1. rm_case_selector/rm_sel_clobbered run in the cross_jump pass after allocation (caller order).
2. NOTHING seen that proves it: allocation.r0/offset are single fields, so one location per interval.
3. line 1168, 1170 skip VFP regs; stack case sets size 4 or 8.

**Tried.**  p3/p4 ran 13 of 20 lines (register case) with agreeing output.

**Open.**  Stack-sharing of spill slots between vregs is relied on only through the overlap test at 1229; not tried.

## `rm_sel_clobbered`

- hash: 79372f17c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Is the selector's location (registers or frame bytes) written by anything in [from,to], or named by another vreg living there.

**Needs.**
1. Every write to the location appears as a named operand (or direct frame STORE).
2. A def of sel itself counts (vr == sel with cj_defines).
3. Instructions with hidden effects (calls clobber r0-r3/r12, asm clobbers) are excluded by the callers.
4. A frame location written through a pointer (addr-taken) is excluded.

**Checked by.**
1. lines 1213-1230 (vreg operands via rm_loc overlap); 1201-1209 frame stores. A non-stack-located vreg for stack sel returns 1 (1223).
2. line 1215.
3. rm_case_accept 1377 (r4-r11 only, live_regs_by_instruction); rm_case_selector 1257-1258 (calls end the scan).
4. rm_case_accept 1371 li->addrtaken (for sel only, which is the one that matters).

**Tried.**  p3/p4 reached 20 of 33 lines for a register selector; the stack branch (1201-1209, 1223-1230) never ran.

**Open.**  Stack-selector path not exercised: no program made the selector spill. Writes by non-STORE ops with a STACKOFF dest (e.g. STORE_INDEXED to a frame address) are not looked at.

## `rm_case_selector`

- hash: a548fae373
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the operand holding the case value at SWITCH_TABLE w, looking through `idx = sel - min_val`, or IROP_NONE.

**Needs.**
1. idx is a plain narrow integer vreg.
2. For min_val != 0 the table index is exactly sel - min_val, with the SUB the nearest def and no other way into the span.
3. sel is not modified between the SUB and the dispatch.
4. min_val fits int32.
5. SUB is a plain 32-bit sub (no barrel shift).

**Checked by.**
1. rm_sel_operand_ok 1244.
2. 1250-1264: scan back to the first def; 1253 stops at another entry; 1257 stops at jumps/calls; 1263 requires SUB with dest def.
3. 1271-1272 rm_sel_clobbered(p..w-1).
4. 1248.
5. 1263, 1267.

**Tried.**  p3 (min_val 10, TEMP index) reached 24 of 33 lines and gave correct output at all levels. Selector PARAM / VAR / signed-char programs p2, p4 judged same.

**Open.**  Out-of-range handling (the range check before the table) is assumed to guard the dispatch; not looked at. NOP-skipping vs is_jump_target at p+1 considers NOPs correctly.

## `rm_imm_is_case`

- hash: 90af5be85d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Is imm equal to case value cv as signed or as unsigned 32 bit.

**Needs.**
1. cv is a real case value.
2. A selector read produces imm's bits.

**Checked by.**
1. line 1281.
2. NOTHING beyond the 32-bit equality: for a 64-bit consumer the sign vs zero extension of the selector is left to the caller, which checks oa.btype equality only.

**Tried.**  p3 ran it (same). A 64-bit ASSIGN/STORE of a case constant (p1, p2, p4) never reached it because the match did not occur.

**Open.**  Open: a 64-bit-btype IMM32 operand replaced by a 32-bit selector; whether the front end ever makes such an IMM32. Not shown.

## `rm_insn_same_case`

- hash: 2bb01d2eea
- status: draft
- report: region-merge-asm-goto-enters-case-copy.md, region-merge-asm-goto-label-inside-copy.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Accepts a pair of LOAD/STORE/ASSIGN that differ only in a src1 immediate which is each copy's own case value, recording the read as a selector parameter.

**Needs.**
1. Same op, same dest, other slots equal.
2. The immediates are the case values of the entries of the same SWITCH_TABLE, whose selector is known.
3. Replacing the immediate by the selector operand keeps the encoding valid (width, extension, no barrel/shift64/bfi special forms).
4. Capacity RM_MAX_PARAMS.

**Checked by.**
1. 1291-1297 (slot 0 via cj_operand_same; ops compared); slots 2,3 are not compared here (LOAD/STORE/ASSIGN have none).
2. 1294, 1305.
3. 1299-1310 for flags; NOTHING for an INT64 or float dest with an IMM32 source (btype of the dest is slot 0, vs sel is 32-bit).
4. 1311.

**Tried.**  p3: int stores, correct at every level. p1, p2, p4 (64-bit, signed char, negative cases) were judged same but did not reach lines 1300+.

**Open.**  Open: 64-bit ASSIGN with a 32-bit immediate, sign vs zero extension of the selector; narrow-PARAM selector; the known asm-goto reports (region-merge-asm-goto-*) concern the caller.

## `rm_no_fallthrough`

- hash: 14f8491cea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Does the instruction before i (NOPs skipped) never fall into i: JUMP, RETURN*, SWITCH_TABLE; start of function counts as yes.

**Needs.**
1. A 'yes' is true: no op in the list can fall through.
2. JUMPIF and calls are not in the list (safe 'no').

**Checked by.**
1. JUMP, returns and SWITCH_TABLE (which has an explicit default) never fall. IJUMP is not listed, and the pass bails if any IJUMP exists (1537).
2. line 1396.

**Tried.**  p1-p4 ran 7 of 7 lines, same.

**Open.**  A noreturn call or trap falls through in the list (safe). Nothing open.

## `rm_hash`

- hash: 64c7dec4be
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Hash of the first up to four ops of a region, stopping after a region end.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `flags_read_after`

- hash: a2519cf428
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Are the flags set at i read before the next flag set, anything that leaves the line counting as read.

**Needs.**
1. A 'no' is true: no reader before a set, with branches/calls/returns/asm/traps counted as readers.
2. End of function counts as read.

**Checked by.**
1. 1750-1756: reads first, leaving ops, then sets. 2. line 1758.

**Tried.**  Not run by p1-p5, nor by p6.c (verifier: inline __atomic_compare_exchange_n whose `expected` is not read again). Its only caller is tcc_ir_drop_jumpif_to_next (cross_jump.c:1792; run from regalloc.c:1065 and regalloc_entry.c:3369), which needs a JUMPIF to the next instruction after a late DSE emptied what it skipped; not the flag trim of cross_jump_alloc. Rework 2026-12-10: out/rw1.c (-minline-atomics CAS with a dead `expected`, a scalarized optional struct, coalescible conditional copies) did not reach it. out/rw2.c (`if (!ir || !ir->cache) return; if (!ENABLED) return; ...`, from tests/ir_tests/713_pure_forward_dropped_call.c) and out/rw3.c (the same shape inlined into a caller with code after it, and a goto form) ran it, 7 of 14 lines, `same` at every level: the compare before the dropped JUMPIF was followed only by NOPs to the end, so only the end-of-function answer (line 1758, read) ran; lines 1750-1756 (a reader, a leaving op, a new setter) did not.

**Open.**  The scan past a non-NOP op (lines 1750-1756: a 'no' answer that lets the compare go) was not reached. The open report cross-jump-flag-trim-before-verify-shrink.md is about cross_jump_alloc trimming before the tail is shortened, not this scan. Whether a conditional-execution op (IT/SELECT) has IR_HZ_FLAGS_READ was not checked.

## `bt_target`

- hash: d6ab2af640
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the jump target stored in the dest imm32.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `bt_uncond`

- hash: 0771772239
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for ops after which control never falls through to the next instruction.

**Needs.**
1. Every op listed really never falls through (an op wrongly listed makes the reach scan NOP live code and lets JUMPIF threading skip a live fall-in).
2. A missing terminator is only conservative (extra reach, no threading), so completeness is not required.

**Checked by.**  1: every listed op is a jump/return/trap/longjmp. BUILTIN_RETURN is treated as a return by 6 other passes (switch_head.c:58, noreturn_collapse.c:76, ...). 2: by construction. Hidden entries (computed goto, setjmp, asm) are excluded by the guard at cross_jump.c:1904-1911 (tcc_ir_branch_tidy), not here.

**Tried.**  p1.c, p2.c (out/): 6 of 6 lines ran, same.

**Open.**  nothing.

## `bt_cbz_candidate`

- hash: b866df8925
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether the compare feeding the JUMPIF at i is against zero, so the branch would become CBZ/CBNZ; used only as a size heuristic.

**Needs.**  none beyond the types. A wrong answer changes only whether a rewrite is skipped (code size), never semantics.

**Checked by.**  n/a (heuristic; both answers are safe at both call sites, cross_jump.c:1964 and 1986).

**Tried.**  p2.c written to reach it; the judge reported it not run (those programs never got the shape to this point). o2.c (verifier: early-exit loops, goto chains, switch breaks) ran 8 of 12 lines, same; the CMP-against-zero answer (1851-1853) did not run. No semantic claim to attack.

**Open.**  nothing semantic.

## `bt_identity_move`

- hash: 547e7448d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the ASSIGN/LOAD at i is a register copy with the same core register at both ends, which codegen emits as nothing.

**Needs.**
1. Codegen really emits nothing for it (same test as codegen.c:3007 ir_codegen_is_identity_move; the caller at 1982 moves the move from the JUMP path to the inverted-branch path, so a non-identity move would run on the wrong path).
2. The register allocation is final when branch_tidy runs, so the answer cannot change later.
3. Register classes agree (r0 equal means the same file).

**Checked by.**  1: lines 1862-1870 mirror codegen's test, narrower (VREG sources only, no pairs, no lval). 2: NOTHING checked here; the function reads machine_op_from_ir, which presumes allocation done; pass order is the caller's guarantee (not verified in this review). 3: NOTHING.

**Tried.**  p1.c (int/float punning via memcpy in branches, loop with both-path assigns): 9 of 11 lines ran, same. 3 not constructed.

**Open.**  Whether a core vreg and a VFP vreg can both give r0 == 0 as MACH_OP_REG (class not compared); whether passes after branch_tidy can change allocation. Not shown by any program.

## `bt_span`

- hash: 30f12d4988
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Counts non-NOP instructions between two indices (either order), stopping once the count exceeds cap.

**Needs.**
1. a and b in 0..n so the loop reads only valid slots.
2. The result is used only as a size heuristic (> cap means "far").

**Checked by.**  1: the loop runs k from min to max-1; bt_target(ir,j) of a JUMP is in 0..n (threading checks f<=n for targets it writes; others come from the front end). A negative target would index before the array: NOTHING tests it here. 2: caller at 1986 only skips a rewrite.

**Tried.**  Not reached by p1/p2, o1.c or o2.c. Rework 2026-12-10 (claude-opus-5-5): out/rw1.c runs it (judge: same, 5 of 5 lines of bt_span): two identical error tails `{ o[0] = K; o[1] = x; goto out; }`, the first after an `if (a == 0)`; cross_jump replaces that tail with a JUMP into the other copy, which leaves `CMP a,#0; JUMPIF -> L; JUMP X; L:` for the 1986 rewrite (1: the JUMP's target is the kept tail, inside 0..n). Correct output at every level.

**Open.**  Negative or > n target of a JUMP at 1986 (not seen in the other loops, which guard it); a span over BT_NEAR_SPAN (a far kept tail: the rewrite skipped) not known to have run.

## `cjl_same_location`

- hash: 59d0a0ccf0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when two TEMP/VAR vregs of equal type kind have identical register/spill-slot allocation and flags, so a read of either in a merged tail reads the same place.

**Needs.**  1. Both are TEMP or both VAR (not PARAM).
2. Neither is address-taken or an lvalue interval.
3. Same width/float/struct class.
4. Same r0/r1, and the same offset when spilled; some location exists.
5. Equal remat kind and constant.
6. The allocation is final and each vreg holds its value in that place at the tail entry (intervals are not split).

**Checked by.**  1. line 485. 2. line 488. 3. lines 490-491. 4. lines 493-501. 5. line 502. 6. NOTHING here; cross_jump.c: tcc_ir_cross_jump_alloc runs after the allocator, and cj_operand_same compares btype/unsigned.

**Tried.**  p1.c (int and double live-ins in disjoint branches sharing a register, merged tails) and p2.c (long long, remat constants) gave `same` with correct output.

**Open.**  Whether an interval can have several allocations (split) so that r0 does not describe the place at the tail entry was not examined.

## `cjl_defined_in`

- hash: 42565dd95a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if some instruction of the tail defines the vreg with dense key `key`.

**Needs.**  1. Every write of the vreg inside the tail is seen (dest slot, no write via other slots).
2. Vregs of the key are compared by dense key, so TEMP/VAR/PARAM do not collide.

**Checked by.**  1. cj_defines (slot 0 only; stores through a TEMP excluded; addr-taken vregs are refused earlier by cjl_same_location line 488). 2. cj_vkey.

**Tried.**  p1.c/p2.c ran 7 of 8 lines; line 517 (a def found) not reached.

**Open.**  A write through a pointer to a VAR is covered only because addrtaken intervals are rejected; a call that writes a non-addrtaken VAR cannot exist.

## `cjl_is_call`

- hash: 57025fd86a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is a call or a call parameter.

**Needs.**  none beyond the types

**Checked by.**  IR op property table.

**Tried.**  none

**Open.**  nothing

## `cjl_call_id`

- hash: 82bad65c7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the call id held in the high half of src2 of a call or parameter.

**Needs.**  none beyond the types

**Checked by.**  tcc_ir_op_src2_imm; callers check the range (cjl_calls_whole line 572).

**Tried.**  none

**Open.**  nothing

## `cjl_insn_same`

- hash: 926b4ecde7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Instruction equality for two tail instructions; for calls and params it ignores the call id (high half of src2) and compares the low half and tag.

**Needs.**  1. Same op, operands and side tables (shift/bfi) for non-calls (cj_insn_same).
2. For a call: slots 0,1,3 equal, slot 2 low 16 bits equal.
3. Call ids are paired elsewhere.

**Checked by.**  1. cj_insn_same lines 135-147. 2. lines 540-555. 3. cjl_calls_whole and cjl_verify (vreg identity of slot 0 is left to cjl_verify).

**Tried.**  p1.c, p2.c: call tails with different ids merged correctly.

**Open.**  Whether the 0xFFFF mask covers every field the low half uses for argument count/index; not looked at.

## `cjl_calls_whole`

- hash: 82b5281d8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Checks that calls in the two tails pair one to one by id and every instruction of a paired call is inside the tail; otherwise sets *cut to shorten the tail.

**Needs.**  1. Ids are in range.
2. The pairing a<->b is a bijection.
3. The count of each paired call inside the tail equals its total occurrences in the function, for both sides.
4. The cut keeps only instructions after the call's first tail instruction.

**Checked by.**  1. line 572. 2. lines 577-590. 3. line 594 against callocc built at lines 842-850 of tcc_ir_cross_jump_alloc. 4. lines 597-607.

**Tried.**  p2.c: 20 of 32 lines (not the cut paths); correct output. The open report cross-jump-flag-trim-before-verify-shrink.md covers the flag-consumer problem after this function shortens a tail.

**Open.**  The cut paths (574-575, 588-589, 597-608) did not run.

## `cjl_is_exit`

- hash: 94235c8f8d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is JUMP, RETURNVOID or RETURNVALUE.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `cjl_same_exit`

- hash: 23606ea9c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when two exits go to the same place: equal jump target, same-shaped returned operand, or both RETURNVOID.

**Needs.**  1. Same op.
2. JUMP: same target index.
3. RETURNVALUE: operands equal in shape (vreg identity is left to cjl_verify), no barrel shift.
4. A jump target on b is excluded by the caller.

**Checked by.**  1. line 719. 2. line 722. 3. lines 725-726 plus cjl_verify lines 662-697. 4. caller line 789 (qb->is_jump_target).

**Tried.**  p1.c ran the RETURNVALUE path; out/r1.c (verification) ran the JUMP path too: 'same'.

**Open.**  RETURNVOID path unexercised.

## `rm_op_ok`

- hash: 5eb5b048f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op may take part in a region merge (jumps, returns, calls, and what cj_mergeable_op accepts, but not NOP).

**Needs.**  none beyond the types

**Checked by.**  switch lines 922-937; 'no' is always safe

**Tried.**  out/r1.c 'same', 6 of 8 lines (not the NOP case).

**Open.**  nothing

## `rm_is_call_op`

- hash: eecbccd003
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is a call or call parameter.

**Needs.**  none beyond the types

**Checked by.**  IR op property table

**Tried.**  none

**Open.**  nothing

## `rm_is_jump`

- hash: 60029a379a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is JUMP or JUMPIF.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `rm_ends_region`

- hash: 3e39cb9e24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: op is JUMP, RETURNVALUE or RETURNVOID.

**Needs.**  none beyond the types

**Checked by.**  trivial; IJUMP and SWITCH_TABLE are excluded by rm_op_ok/cj_mergeable_op

**Tried.**  none

**Open.**  nothing

## `rm_insn_same`

- hash: 42bd753e72
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Instruction equality for region merging: same op, all operands but a jump's target and a call's id, same side tables.

**Needs.**  1. Same mergeable op.
2. All slots equal except jump dest and call-id half.
3. Jump targets and call ids paired by rm_match.
4. Vreg identity is paired by rm_match.

**Checked by.**  1. line 958. 2. lines 960-973. 3. rm_match (lines 1475, 1350). 4. rm_match line 1481 ff.

**Tried.**  out/r1.c (verification: a switch with three equal case bodies that call g/h, two equal if-bodies ending in returns): 'same', 14 of 17 lines (not 959, 968, 972); the open region-merge reports cover vreg pairing problems found in rm_match.

**Open.**  An op mismatch on a non-mergeable op (959), a call-op low-half mismatch (968) and a side-table mismatch (972) did not run.

## `rm_next`

- hash: e12cccb4b0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the first index >= i that is not a NOP, or n.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `rm_call_id`

- hash: 6d0993b942
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the call id in the high half of src2.

**Needs.**  none beyond the types

**Checked by.**  trivial; callers use it only for pairing

**Tried.**  none

**Open.**  nothing

## `rm_case_accept`

- hash: c5138f7d44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Decides whether region A (st->ia[0..k-1]) of a case-constant match may be rewritten to read the switch selector instead of its constants, and on success records A as parameterised (pslot, pown, npar, occ).

**Needs.**
1. A is not already an exact copy target (exact_in) and, if A already reads the selector, the new match uses the same slots/count.
2. No instruction of A is owned by another parameterised region, and no interior instruction of A is an exact-copy target or switch-table target.
3. Every interior jump target of A is reached only by jumps inside A (no goto/other entry into the middle).
4. The selector has a known location (register mask or frame slot) that the allocator reserved over the whole of A (interval covers a..end_a, not address-taken).
5. A register selector is in a callee-saved register held live at every instruction of A (calls in A keep it).
6. Nothing in A writes the selector's location: no def of the vreg, no frame store overlapping the slot, no other vreg allocated to the same register or slot, no struct/param/llocal frame write.
7. The selector read gives the same value as the replaced constant (width/sign) — decided by rm_insn_same_case/rm_case_selector, not here.
8. Entry into A is only via the switch dispatch (no asm goto / label address) — decided by the caller.

**Checked by.**
1. 1326, 1328-1336 (1331-1336 ran once, return 1 path only).
2. 1338-1340.
3. 1342-1355 (a goto into the middle of A hit 1354 and was refused: c2.c).
4. 1357-1365.
5. 1368-1373 (live_regs_by_instruction; 1369/1373 never ran).
6. 1375 -> rm_sel_clobbered (1185-1234).
7. NOTHING here (caller side: rm_insn_same_case 1288, rm_case_selector 1239).
8. NOTHING here (tcc_ir_region_merge refuses func_has_label_addr/IJUMP; asm goto is the open reports region-merge-asm-goto-*.md).

**Tried.**
- 4 identical cases with calls, many live values (spills), selector param written by A (x = ..., x = y), address passed to callee (touch(&x), setp(&x)): same, or refused at 1364 (a2, a3, b2, g3).
- A with inner if/else, loops, goto into A's middle, fallthrough, double groups of cases, shared body variants (c1-c3, h1-h3): same.
- long A with 6+ live values and 64-bit math, divisions via calls, struct locals, selector inside a loop with the selector modified (a4, b3-b7, g1, g2, g4, c1): same.
- narrow selectors (unsigned char, signed char, short) with negative / >127 cases (e4, e8): same.
- unsigned short selector with cases >= 32768 (e6, e7, f3, m1): hit, but caused by the known bug flat-deref-indexed-scaled-load-drops-unsigned.md (main loads the argument with ldrsh); disabling region_merge does not change it, so not this function. Verified 12-11: m1.c and e6.c at -O1 give the host output with -fno-indexed-memory, and not with TCC_DISABLE_PASS=region_merge_case,region_merge,cross_jump.
- asm clobbering r4-r11 inside A (b1): missed (no host builds it; 0 lines ran).

**Open.**  Lines 1327 (exact_in), 1340, 1362, 1365 (selector location unknown), 1369, 1373 (selector in a register not live through A) never ran: the register-selector live_regs checks and the exact_in guard are untested; selector in a stack slot vs register not distinguished by my programs. 64-bit stores (long long G = case value) never reach this function (missed). Weak: acceptance paths ran, but I found no way to make the register selector's location differ from what the allocator reserved; whether live_regs_by_instruction is complete for a pair r0/r1 selector is not looked at.

## `cjl_verify`

- hash: 6477464b80
- status: draft
- report: cross-jump-flag-trim-before-verify-shrink.md, region-merge-param-first-def-conditional.md, cross-jump-postinc-ignores-increment-slot.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns the verified suffix length `k` (or `0`) for two post-RA tails `ta`/`tb` (and optional `RETURNVALUE` terminators `ra`/`rb`), pairing tail-local defs 1-to-1 and permitting live-in vregs that occupy the same allocated register/spill slot (`cjl_same_location`).

**Needs.**
1. Every vreg operand in `ta[0..k-1]`/`tb[0..k-1]` (and `ra`/`rb`) is identical, paired 1-to-1 from an in-tail definition (`!live_in`, occurring nowhere outside `occ[]`), or paired as a `live_in` vreg not defined in the tail and sharing the exact physical location (`cjl_same_location`).
2. `cj_defines` accurately reports every in-place definition (not `PARAM`, not `is_lval` pointer deref, and including `LOAD_POSTINC` `s=1` and `STORE_POSTINC` `s=0` base updates).
3. Caller re-checks leading flag consumers after `cjl_verify` shrinks `k`, and `cjl_insn_same` compared all instruction slots (including `POSTINC` slot 3).

**Checked by.**
1. Lines 621-705 (`pa`/`pb`, `ca`/`cb`, `cjl_same_location`, `!cjl_defined_in`, `occ[]`).
2. Lines 649, 657 (`cj_defines`) — `cj_defines` misses `PARAM`, `is_lval` non-`TEMP` dests, and `LOAD_POSTINC`/`STORE_POSTINC` base updates (`region-merge-param-first-def-conditional.md`, `cross-jump-postinc-ignores-increment-slot.md`).
3. Caller `tcc_ir_cross_jump_alloc` does not re-trim flags (`cross-jump-flag-trim-before-verify-shrink.md`) and `cjl_insn_same` misses `POSTINC` slot 3 (`cross-jump-postinc-ignores-increment-slot.md`).

**Tried.**  `out/t06_postinc_cross_jump.c` (`hit` under `TCC_DISABLE_PASS=region_merge,cross_jump`), `out/t10_cross_jump_rm_cjl.c`, `out/t14_store_postinc_rm.c` (`same`, covering 50 of 61 lines).

**Open.**  Nothing.

## `rm_match`

- hash: 2be3f52c6b
- status: draft
- report: region-merge-asm-goto-label-inside-copy.md, region-merge-asm-goto-enters-case-copy.md, region-merge-store-through-param-pointer.md, region-merge-param-first-def-conditional.md, cross-jump-postinc-ignores-increment-slot.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Matches single-entry region `a` against later region `b` (allowing case-constant parameterization via `rm_insn_same_case`), returning matched length `k >= RM_MIN_LEN` or `0`.

**Needs.**
1. Regions do not overlap, contain no dead instructions, start with no unproduced flag consumer, and agree on every instruction and operand/side-table/hidden slot (`rm_insn_same` or `rm_insn_same_case`).
2. Internal jumps go either to the same shared target past `end_b` (never inside `[b..end_b]`) or to matching relative positions within their own region (`st->ord`), and no internal instruction of `B` (`b+1..end_b`) is entered from outside (including `asm goto` targets).
3. Calls and non-identical vregs pair 1-to-1 with all occurrences inside their region (`callocc`, `occ`), and `cj_defines` accurately identifies first definitions.

**Checked by.**
1. Lines 1412-1422, 1445-1446 (`rm_insn_same`, `rm_insn_same_case`, `cj_reads_flags`) — `rm_insn_same` misses `LOAD_POSTINC`/`STORE_POSTINC` slot 3 (`cross-jump-postinc-ignores-increment-slot.md`); `rm_insn_same_case` misses `asm goto` entries (`region-merge-asm-goto-enters-case-copy.md`).
2. Lines 1423-1467 — line 1456 (`if (!st->jrefs[t]) continue;`) misses `is_jump_target` from `asm goto` (`region-merge-asm-goto-label-inside-copy.md`).
3. Lines 1470-1512 — `cj_defines` at line 1489 mishandles `PARAM` and `is_lval` non-`TEMP` dests (`region-merge-param-first-def-conditional.md`, `region-merge-store-through-param-pointer.md`).

**Tried.**  `out/t06_postinc_cross_jump.c` (`hit` under `TCC_DISABLE_PASS=cross_jump,cross_jump_alloc`), `out/t10_cross_jump_rm_cjl.c` (`same`, covering 69 of 83 lines).

**Open.**  Nothing.
