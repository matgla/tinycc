# source/ir/regalloc_scan.c

## `ra_linear_scan`

- hash: 6a0e0bef70
- status: draft
- report: zero-half64-drops-live-half-in-64bit-merge.md, and64-narrow-wrong-value-in-64bit-mix.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Sorts the intervals by start and assigns each a register (or pair), a frame slot or a spill-pool slot, by linear scan with
coalescing, hints, eviction and sharing; returns the dirty-register masks.

**Needs.**
1. No two live values share a register, except the deliberate shares (coalesced class, alive_share, reg_share in a return tail).
2. A register is only freed when no surviving interval still holds it (co-holders, borrowers, loop-phi partners).
3. A call-crossing value gets a callee-saved register, or a caller-saved one marked `caller_save` (saved around the calls).
4. Pairs: two distinct registers, even-aligned where the target says so; FP doubles on an even pair; pair result of a call/return in r0:r1 only if no call lies between.
5. Allowed set = target map minus R10 (static chain), minus the anchor register, plus R7 only if no frame pointer can be forced.
6. An evicted victim is spilled for its WHOLE range, is not precolored/loop_phi_locked/caller_save, and is the only holder of its register(s).
7. Boundary reuse (partner->end == cur->start) only where the emitter reads all sources before it writes the destination.
8. Return-tail share: partner is not read in [start,end] (or by a class member) and the tail is closed.
9. Spill slots: reused only after the owner's end; no reuse in functions that return twice; sizes match; address-taken/volatile locals always in memory.
10. A precolored interval's register is not held by another active interval when it starts.
11. A float live across a real call is in memory (no callee-saved VFP register).
12. dirty_int/dirty_fp contain every register handed out (also through shares and boundary reuse).
13. Phi/loop coalescing moves the partner's ownership with the end extended and the interval locked against eviction.

**Checked by.**
1. 1640-1673 survivor mask on expiry; 2463, 2580, 2906-2907 `ra_reg_has_other_holder`; 2261/2817 share only through `ra_alive_reg_shareable`; interlock alive_share vs reg_share 2261, 2607 (flags 1437-1439).
2. 1640-1673 (survivor_int / survivor_fp), 1661 (`!reg_shared`), 2856-2866 (co_held scan), 2156, 2312-2313, 2331.
3. 2467-2473, 2530-2535, 2566-2570, 2675-2681, 2686-2733 (caller_save, cost gate 2687-2701, keep 3 free 2713), 1990-1996, 2029-2035, 2237-2245, 2407-2411, 2848-2853 (only for a short victim: see Open).
4. 1828-1830 (even FP pair), 2068-2076, 2096-2173 (callee pair fallback), 1884 (`!crosses_call`), 1895-1925.
5. 1498-1499, 1511-1512, 1525-1526, 1537-1539.
6. 2844, 2855, 2856-2866, 2870, 2899-2913 (victim -> pool slot, r0 = -1); pair victims 2305-2313, 2347-2364.
7. NOTHING in this function: lines 2207-2253 (pair boundary reuse), 2456-2458 (single INT hint boundary), 2578-2584 (pref_reg boundary) rely on the emitters (comment at 2192-2206 claims ADD/SUB/AND/OR/XOR/shift/ASSIGN are alias safe). Only the op list at 2209-2211 is checked here.
8. 2607-2611 (`ra_ret_tail_closed`), 2638-2651 (`ra_instr_touches_vreg` over the range and over class members 2625-2635).
9. 1616 (`no_reuse`), 1695 (`ra_spill_pool_expire`), 1679-1693 and 1717 (addrtaken free list), 1716-1727.
10. NOTHING in this function: 1730-1744 takes `cur->precolored` without testing int_free or evicting a holder. The caller (ra_build_intervals) has to start every precolored interval at 0 with distinct registers.
11. 1762-1822 (`!crosses_real_call` before an FP register is taken; else pool slot 1820). Not run by the judge (soft float).
12. 1738-1739, 1809, 1814, 1836, 2177, 2248 (boundary reuse), 2274 (pair share), 2657, 2806, 2826; the donor/eviction paths (1909-1925, 2054-2060, 2415-2420) free registers only.
13. 2536-2549 (end extended 2540, `loop_phi_locked` 2548), 1799-1804 for FP.

**Tried.**
- 7: select/bitfield/div/mod functions at high pressure (a3.c), 64-bit ADD/SUB/shift chains with 8 live pairs (c1.c, c2.c, b4.c): same.
- 7, 4: return-pair and call-result pairs (b2.c rp, rp2, rp3), 6-8 live 64-bit values with and without calls (a2.c, c1.c, c2.c): same.
- 3: 12 call-crossing values in a hot loop / around one call, to reach caller_save (b1.c, c3.c): same, but caller_save lines 2691-2731 and the callee pair eviction 2120-2173 did not run (a1..c3).
- 6, 1, 2: eviction, swap and pair_victim ran in c1.c, c2.c, b4.c and in generated programs g_*.c (about 20-40 random functions each, 4-10 params, int/64-bit/mixed, loops, early returns, calls): same.
- 8: early-return tails with a still-live parameter in r0 (d1.c r1..r8, d2.c): same; the class-member branch 2627-2635 did not run.
- 10: parameters of mixed widths up to 10 in every program, no failure.
- 1..13 together: 24 random files, two of them hit (see reports); both hits go away with a pass switched off that is not an `ra:*` knob (zero_half64, and64_narrow); with all `ra:*` knobs off they stay, so they are not caused by the knobs in this function. I did not rule out that the allocation this function makes is what those two passes mishandle (zero_half64's post-RA producer rule depends on which registers the pair holds).

**Open.**
- Lines that never ran in the judge (soft-float, no hard-float level): FP coalescing 1762-1805 and FP register path 1808-1843; also 1512, 1560-1561, 1598 (hi_callee_pref peak), 1709-1726 (-O0 direct memory path), 2120-2173, 2207-2252, 2261-2282 (alive_share), 2401-2419 (pair_extract), 2514-2549 (loop phi coalescing: never reached, graph coalescing probably takes the cases first), 2608-2659 (class-member and conflict branches), 2691-2731 (caller_save), 2743-2748 (sym MLA order), 2818-2829.
- 6/3: the outliving-victim branch (2873-2886) has no `callee_saved` test for a victim in a caller-saved register when cur crosses calls; I argued it cannot happen (the victim covers cur's range, so it crosses the same calls and sits in a callee-saved register or is `caller_save`), but a call exactly at cur->start was not tried.
- 10: the precolored path trusts its caller; not checked in ra_build_intervals.
- The two hits are not located to a line (see the report files); h2.c is not reduced.
- The generated-program budget (40) was used up, partly by the reduction of h1.c to m1.c.

## `ra_safe_loop_phi_coalesce`

- hash: 2a74a86e3b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns 1 when a loop-update interval `cur` and its back-edge phi partner can safely share a physical register (no second def of `cur`, no other use of `partner` after the def except the back-edge copy `partner ← cur`), or 0 otherwise.

**Needs.**

1. `cur_start` and `partner_end` are valid instruction indices in `[0, n)` with `partner_end ≥ cur_start`.
2. If `cur->end > partner_end` (cur escapes past partner), the caller passed `allow_escape = 1`.
3. A def of `cur` that reads `partner` as a source operand exists within `[cur_start, partner_end]`.
4. When escaping: no instruction in `[partner->start, def_pos)` touches `cur_vreg`.
5. No second def of `cur` exists between `def_pos+1` and `partner_end`.
6. The back-edge copy is an `TCCIR_OP_ASSIGN` with dest `= partner_vreg` and src1 `= cur_vreg`.
7. No instruction after `def_pos` reads `partner` as a source except the single back-edge copy (or an equivalent `ASSIGN partner ← cur`).
8. Exactly one back-edge copy is found in `[def_pos+1, partner_end]`.
9. No deferred call argument (`FUNCPARAMVAL` chain) reads the old `partner` value at a `CALL` inside `(def_pos, partner_end]`.
10. No inline asm, asm-goto, or implicit clobber destroys the physical register shared by `cur`/`partner` between `def_pos` and `partner_end`.
11. No other live interval already owns the partner's physical register at the time of coalescing.
12. The def of `cur` and the back-edge copy are on the same control-flow path (same loop iteration).
13. `partner->end` accurately bounds all reachable uses of `partner` (no CFG hole extending its live range beyond the recorded end).
14. If `cur` or `partner` is a 64-bit register pair, both words are coalesced together.

**Checked by.**

1. L89.
2. L102–103.
3. L107–131 (loop finds the def or returns 0).
4. L132–136.
5. L153–156.
6. L172–178.
7. L173–194.
8. L176, L191 (`found_back_copy` guard).
9. NOTHING.
10. NOTHING.
11. NOTHING.
12. NOTHING.
13. NOTHING.
14. NOTHING.

**Tried.** No program reached this function: all 24 verdicts show 0 of 72 lines ran (missed), one errored at compile, one was rejected by asan, one was unclean. None of conditions 9–14 were exercised by any program.

**Open.** INCOMPLETE: no program reached the function (all verdicts show 0 lines ran, no hit). Conditions 9–14 remain untested. The deferred-param path (condition 9) is named in the open report `deferred-param-loop-phi-coalesce.md` but no program in this pack produced the required lowered phi hint. The pair-typed hazard (condition 14) is named in `asm-input-int64-register-value-loses-high-word.md` but the shown call sites restrict to single-register integer/float intervals, so the predicate was never invoked for pairs. The CFG-reachability assumption (condition 12) and interval-accuracy assumption (condition 13) are structural dependencies of the linear scan that no program could exercise without first reaching the function.

## `ra_alive_build`

- hash: 03a1126695
- status: draft
- report: alive-share-misses-dead-def-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  For each vreg, the set of instructions at which it is live-in or live-out (or `valid` = 0), which `ra:alive_share` reads as "where its register must not be touched".

**Needs.**
1. Every instruction that writes a vreg's register is marked in its row, even if the value is never read.
2. Every read named by an instruction's operands (including MLA accumulator and STORE address) is counted.
3. A read the backend makes later than its quad (deferred PARAM at the CALL) is counted at the later place.
4. The CFG holds every edge control can take, or the result is invalid.
5. A partial write does not kill the old value.
6. The fixpoint has converged when the rows are written.
7. `max_vreg_pos` exceeds every vreg position, so `AVIDX` does not alias two vregs.
8. A vreg or size the function cannot describe gives "unknown", not "dead".
9. A second return (setjmp/longjmp) does not find its values overwritten.

**Checked by.**
1. NOTHING (lines 623-627 only clear `live`): new bug.
2. `regalloc_phi.c: ra_co_ops` (lines 568, 622).
3. Lines 575, 634 with `ra_param_use_lists`; it finds only a CALL at a higher index than the PARAM (line 456).
4. Lines 485-486 (IJUMP, switches); asm goto and jumps in `cfg.c: tcc_ir_cfg_build`. No setjmp edge (see 9).
5. `ra_co_ops`: a narrow in-place STORE is a use. Other partial writes: not audited.
6. Line 587, bound `nb + 4`; non-convergence is not detected.
7. NOTHING here; assumed from `ra_build_intervals` (not read). Lines 516, 572 test only `< tbl`.
8. Lines 532, 652; `regalloc_scan.c: ra_alive_row` / `ra_alive_busy` return busy for an unknown vreg.
9. NOTHING.

**Tried.**
- 1: `out/d_asm.c`, `out/d_cond.c` hit at O1/O2/Os; `out/d_vol.c` (volatile read) and `out/d_call.c` (call result) same.
- 7: nothing run.
- 9: nothing run; by reasoning only, libc longjmp restores r4-r11 to their setjmp-time values.

**Open.**
- `ra_alive_worth_building` rejects loops by looking at JUMP/JUMPIF only, so a backward asm goto is admitted; not tested (needs target asm).
- `__builtin_setjmp`, 64-bit pair sharing, and the CALL-before-PARAM layout were not attacked.
- The single-register share (`regalloc_scan.c`, near line 2825) does not set `alive_shared`, unlike the pair share, so boundary reuse might pass a borrowed register on; seen while reading, not tested.

## `ra_widen_intervals_by_liveness`

- hash: e3f04f507d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Widens each vreg's linear [start, end] to cover every block boundary where it is live and possibly defined (on a function with a backward edge or IJUMP), and marks `live_in_at_start`; above a size limit it uses `ra_widen_intervals_by_loops` instead.

**Needs.**

1. Returning early (no backward transfer) is safe: every way back to earlier code is detected, including setjmp re-entry.
2. Liveness (backward) sees every successor of every block.
3. Possibly-defined (forward) and the visiting order see the same edges as liveness.
4. Every read of a vreg is a use, including call arguments read at the CALL.
5. A recorded def writes the whole vreg (a partial write must not kill it).
6. Every instruction that writes a vreg is recorded as a def, or "possibly defined" stays false and nothing is widened.
7. A vreg that is only the address written through (lvalue dest of a non-STORE op) is not recorded as a def.
8. Parameters count as defined on entry.
9. A vreg left out of the matrices (end <= start, or never read before a def in its block) needs no widening.
10. Both fixpoints finish within their iteration limit.
11. A value live into the instruction at its start is treated as crossing that instruction.
12. The size fallback widens every range the matrices would have widened.

**Checked by.**

1. Lines 836-866 for jumps, IJUMP, asm goto and switch. setjmp is not an edge here: `regalloc_scan.c` line 1616 turns off spill-slot reuse (`tcc_ir_calls_returns_twice`).
2. `cfg.c: cfg_build_edges`; lines 813-815 (IJUMP), 821-822 (switch default).
3. IJUMP: lines 923-927, 1023-1025, 1060-1062. Switch default (`xsucc`): NOTHING. The RPO and the forward pass use cfg edges only, so they rely on the default block also being reached by another edge.
4. Lines 978, 984-988 (`ra_co_ops`, `ra_param_use_lists`).
5. `regalloc_phi.c: ra_co_ops` for a narrow STORE to a TEMP. Other ops: NOTHING.
6. `ra_co_ops` records a STORE to a VAR, and a narrow STORE to a TEMP, as a use, not a def: NOTHING for a vreg written only that way.
7. NOTHING.
8. Lines 967-969, 1021-1022, 1058-1059.
9. Lines 877, 897 (`ra_widen_keep_exposed`).
10. Lines 998, 1014: limit `nb + 4`, none with IJUMP. No line shows the limit is enough: NOTHING.
11. Line 1087, used at `regalloc.c` line 1143.
12. NOTHING. Line 743 of `ra_widen_intervals_by_loops` widens only ranges strictly inside a loop (`start > lo && end < i`). A value read near the loop top, written later and also read after the loop keeps a start above `lo`. The helper also has no IJUMP case.

**Tried.**  All "same" or "missed": attacked, not guarded.

- 1: `out/b.c` setjmp, no loop, high pressure: "missed" (early return, 16 lines ran).
- 3, 7, 10: no program aimed at them.
- 5, 6: `out/a.c` char/short/int loop-carried across an out-of-line block; `out/c.c` the same with an unexecuted setjmp: values became SSA temps.
- 6: `out/d.c`, `e.c`, `g.c`, `h.c`, `i.c` computed goto (no SSA) with int, signed char, long long, float, struct carried value. In the IR dumped for d, e and i, no VAR is written only by STORE.
- 6: `out/j.c`, `k.c` value written only by an asm output (and asm goto): ASM_OUTPUT is a def.
- 12: `out/big.c`, `big2.c`, `big3.c`, `big4.c` (generators `out/gen*.py`) reach lines 913-917. The last version of `big.c` and `big2.c`-`big4.c` were "same"; its first two versions were rejected (gcc timeout) and "missed". In the code inspected for `big.c`-`big4.c`, the carried value `v` got a stack slot of its own, so the short range did no harm.

**Open.**

- Condition 12 is a gap by reading the code, with no failing program. It needs a function over the size limit (`3 * blocks * words > 1<<19`) where such a value gets a register or a shared slot. A debug build with `TCC_RA_WIDEN_MAX_WORDS=0` would allow trying it on a small function.
- Fallback coverage is thin: about 51 of 185 lines in those runs.
- Not run: lines 849-851 beyond one partial pass, a backward switch default (863), lines 900-903, the CFG failure path (890-891).
- Address-taken values were not examined; `regalloc.c` extends them before this call.

## `sort_by_start`

- hash: 851c9eecfc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Qsort comparator: params first, then by start, precolored first on ties, then by vreg.

**Needs.**  
1. Strict weak order (is_param, start, precolored>=0, vreg); no ties left except identical vreg.
2. Precolored sorts before others on equal start.

**Checked by.**  
1. Lines 38-49 compare total keys; precolored test is a boolean so transitive.
2. 46-47.

**Tried.**  Nothing: comparator, no rewrite.

**Open.**  nothing

## `ra_instr_touches_vreg`

- hash: ffcae24b61
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  1 if q reads or writes vreg via src1, src2, MAC accumulator or dest.

**Needs.**  
1. Operand enumeration matches ra_build_intervals (ra_co_ops).
2. STORE-class dest counts (it is a use) - dest branch tests has_vreg regardless of class.

**Checked by.**  
1. 207-219 mirror ra_co_ops by comment.
2. 217-219 covers any dest.

**Tried.**  Callers: the loop-phi escape check (134), the exit-phi DFS (297) and the return-tail share conflict scan (2647, 2649). Did not run in cg1/cg2 nor in o1.c (verifier: exitphi, a loop with two values carried out of a break). Rework 2026-12-10: out/rt1.c (return feeder computed while the param in r0 is still live for the other return, f1..f4) `same`, 10 of 13 lines through the return-tail scan; out/wl1.c `same`, 4 of 13 (exit-phi/loop-phi entry); out/rt3.c `same`, 4 of 13.

**Open.**  Lines 206 (NULL/NOP guard) and 214-215 (MAC accumulator operand) not run: no MAC op inside a shared return tail was tried. The loop-phi escape caller (134) not confirmed separately.

## `ra_alive_row`

- hash: 53a5ebebcc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the live-bit row of vreg or NULL when unknown.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  o1.c (verifier: pressure/brpress, loop-free) ran 7 of 10 lines, same.

**Open.**  nothing

## `ra_alive_busy`

- hash: bf0c86df49
- status: draft
- report: alive-share-misses-dead-def-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if vreg may be live anywhere in [lo,hi]; unknown gives 1.

**Needs.**  
1. NULL row, empty range -> busy (conservative).
2. hi clamped to n-1; word-skip only when a whole word [k,k+63] is inside the range and row word is 0.
3. Row has bits for every instruction where vreg is live-in or live-out, including a def that is never read (open report).

**Checked by.**  
1. 382-383, 386-387.
2. 384-385, 391 (k&63==0 and k+63<=hi).
3. NOTHING (builder, see alive-share-misses-dead-def-write.md).

**Tried.**  Reading the loop: the skip is correct; bit test 396 correct. o1.c (verifier: pressure/brpress/retpress, loop-free, 14 values over calls) ran 10 of 16 lines, same.

**Open.**  The row content is built elsewhere (ra_widen_*), not judged here.

## `ra_alive_free`

- hash: 06af0c0fee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the dense map and rows and zeroes the struct.

**Needs.**  none beyond the types

**Checked by.**  NOTHING needed

**Tried.**  nothing

**Open.**  nothing

## `ra_alive_worth_building`

- hash: de521a712f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gate: allow the liveness build only at -O1+, with no coalescing and no backward JUMP/JUMPIF.

**Needs.**  
1. No coalesced class.
2. No loop at all: every back edge must be seen.
3. Back edges via IJUMP, SWITCH_TABLE or asm goto are also back edges.

**Checked by.**  
1. 421-423.
2. 430-438 for JUMP/JUMPIF only.
3. NOTHING here: only JUMP and JUMPIF are tested (ra_widen_intervals_by_loops handles the other three, this gate does not).

**Tried.**  Two computed-goto loops (out/cg1.c, cg2.c, IJUMP back edge, register pressure): judge 'same'; ra_alive_reg_shareable never ran, so sharing never fired and nothing was proved. o1.c (verifier: loop-free pressure functions) built the info (14 of 17 lines) and reached ra_alive_reg_shareable: same at every level.

**Open.**  Whether a backward IJUMP / SWITCH_TABLE / asm goto loop with a donor interval can lead to a wrong share is unknown: no program reached the sharing.

## `ra_param_use_lists`

- hash: 8cee872535
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For each CALL, chains the FUNCPARAMVAL quads with a vreg source that are read at that call.

**Needs.**  
1. Pair a param with the first later CALL with the same call id.
2. Immediate/non-vreg params are skipped.
3. Arrays freed by caller.

**Checked by.**  
1. 456-465 (first match, break).
2. 453.
3. callers (544, 896-913).

**Tried.**  Nested calls reuse call ids? ids are unique per call by TCCIR_DECODE_CALL_ID; not probed.

**Open.**  nothing else

## `ra_widen_intervals_by_loops`

- hash: abbee70fa6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Stretches every interval wholly inside a backward-edge loop to cover the loop.

**Needs.**  
1. Every backward edge is found: JUMP, JUMPIF, asm goto, SWITCH_TABLE, IJUMP.
2. Intervals starting at/before lo or ending at/after i are left (they already overlap an end).
3. Fixed point.

**Checked by.**  
1. 713-733 for JUMP/JUMPIF/asm/switch; IJUMP NOTHING (no case, only the caller's is_ijump handling elsewhere).
2. 743 (strict > lo, < i): an interval starting exactly at lo or ending at i is not widened, though it may be live across the back edge from before lo.
3. 706 loop.

**Tried.**  Not run by cg1/cg2/o1.c (fallback only for huge functions: 3 * blocks * ceil(values/64) > 2^19 words; TCC_RA_WIDEN_MAX_WORDS lowers the limit only in CONFIG_TCC_DEBUG builds). Rework 2026-12-10: out/wl1.c (generated: 2048 unsigned values live into a loop of 2600 if/else statements, ~5000+ blocks) `same`, 26 of 37 lines ran; not: 717-719 (asm goto targets), 723-731 (switch-table targets).

**Open.**  Back edges from asm goto and SWITCH_TABLE inside a function this large not tried. Case 2: an interval with start<=lo and end<i is live-in at loop head from before and is not extended to i; may be a real hole only when the value is re-entered. Requires > RA_WIDEN_MAX_WORDS function; not attempted. IJUMP back edge not covered.

## `ra_widen_keep_exposed`

- hash: 0e828600a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears dense rows of vregs never read before defined in a block and renumbers the rest.

**Needs.**  
1. Every vreg read before def in its block is marked exposed.
2. Call-param reads at a CALL count as uses at the call.
3. A vreg whose def is not a full def (partial def, has_def false) does not shadow uses.

**Checked by.**  
1. 777 W_MARK_USE, def_block updated after uses (792).
2. 790-791 (but placed in the block of the call).
3. 792 via ra_co_ops hd.

**Tried.**  Ran on cg1/cg2 without a difference.

**Open.**  nothing

## `ra_widen_live_out`

- hash: 08824907ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  out = union of in[] of successors, all blocks for IJUMP block, plus xsucc.

**Needs.**  
1. All successors covered: succs, extra successor, IJUMP.
2. Hidden entries (asm goto, switch table) appear in succs/xsucc.

**Checked by.**  
1. 813-822.
2. cfg builder / xsucc, not in this function.

**Tried.**  Ran on both programs: same.

**Open.**  Whether xsucc covers asm goto and switch table targets is in the caller.

## `ra_may_need_frame_pointer`

- hash: a7adfafec7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicts whether the function will need R7 as frame pointer.

**Needs.**  
1. Covers every site that sets need_frame_pointer: force flag, variadic, static chain/nested, VLA, soft-float ops, inline asm.
2. Missing a site gives an ICE in arm-thumb-frame.c:342.

**Checked by.**  
1. 1111-1125 mirror codegen.c:4075-4090, 4286-4289 and arm-thumb-frame.c:333 (checked by reading).
2. frame.c tcc_ice.

**Tried.**  Read the forcing sites in codegen.c and frame.c; all appear covered. Did not find a missing site.

**Open.**  Frontend force_frame_pointer sites set later than the prediction were not tested.

## `tcc_ir_callee_saved_capacity`

- hash: 905d84e5cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts callee-saved registers available to the allocator after removing FP, static chain, rodata anchor.

**Needs.**  
1. FP reg added only when no FP is needed.
2. Static chain / rodata anchor removed.

**Checked by.**  
1. 1133. 2. 1135-1139.

**Tried.**  Reading; an estimate for a promotion heuristic (stack_param_promote), not a correctness fact. o1.c (verifier: sp6, stack parameters used in a loop with a call) ran 11 of 13 lines, same.

**Open.**  nothing

## `ra_ret_tail_closed`

- hash: 48829fdf95
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  1 when nothing in [start,end) can leave the range except returns/traps.

**Needs.**  
1. A jump target t outside [start,end] means open (t==end is the return).
2. IJUMP, switch table, asm goto, setjmp/longjmp, may-branch ops open it.
3. Falls through only within the range.

**Checked by.**  
1. 1171-1176.
2. 1178.
3. loop bound.

**Tried.**  Read only; a jump to t==end is fine since end is the return. Did not run: cg1/cg2 and o1.c (verifier: retpress, 12 values live into two returns). Rework 2026-12-10: the call needs a return feeder (pref r0 from setup_returnvalue_hint) whose r0 is held by a still-live interval, not register pressure: out/rt1.c (`int t = b*3+1; if (b > 2) return t ^ b; return a + t;` and three variants) `same`, 7 of 14 lines; out/rt3.c (feeder ranges holding an if, a goto out and a loop) `same`, 7 of 14 lines; out/rt2.c did not reach it.

**Open.**  Lines 1172-1176 (a JUMP/JUMPIF inside the feeder range) and 1179 (branching op) never ran: in rt3.c the feeder's interval did not contain the inner jumps. Ops that branch with flags not in the set (e.g. conditional ops with hidden branches) not enumerated.

## `ra_alive_reg_shareable`

- hash: 7984c7d5bb
- status: draft
- report: alive-share-misses-dead-def-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when every active holder of r is provably dead over cur's whole range.

**Needs.**  
1. cur crossing a call needs a callee-saved r.
2. Every holder excludes precolored, coalesced, loop-phi, shared, addrtaken, float.
3. Holder not live in [cur->start, cur->end] by the row.
4. Rows cover the writes of dead defs.
5. Holders found via active only (a borrower is not in active).

**Checked by.**  
1. 1201-1208.
2. 1218-1221.
3. 1222.
4. NOTHING (alive-share-misses-dead-def-write.md).
5. interlock at caller 1428+ (not here).

**Tried.**  Not reached by cg1/cg2. o1.c (verifier: pressure/brpress, loop-free, 14 values across calls) ran 20 of 26 lines, same at every level; the holder rejections 1219-1221 and the crosses_call refusal 1198-1200 did not run.

**Open.**  Item 4 is the open report. Item 3 for a donor that is a param of address-taken-by-callee kind: a->addrtaken only.

## `ra_spill_pool_expire`

- hash: 2b2371ff7e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Moves every active spill interval with end < pos from the active list to the free-slot list, recording released = end.

**Needs.**  1. intervals arrive in start order, pos = cur->start, so an interval with end < pos is dead for every later one
2. active_min_end is the minimum end of the active list (so the early return is safe)
3. free_slots has room for one more entry per expired slot

**Checked by.**  1. regalloc_scan.c: ra_linear_scan (call at 1695 with cur->start, intervals sorted by start); the strict `<` here and `released < iv->start` in assign agree
2. 1248/1262-1263 recompute it; ra_spill_pool_assign:1302 lowers it on insert
3. ra_spill_pool_assign:1294 (active+free < cap before each add; expiry only moves entries)

**Tried.**  p1, p2, p3 (doubles/llong/float loops, switch, computed goto) at all levels: same; 16 of 16 lines ran in p1. Lines 1261-1263 ran in p1.
A slot freed while a loop back edge still reads it is not this function's condition: it relies on the interval end that ra_build_intervals computes.

**Open.**  Whether ends of spilled values always cover loop back edges (ra_build_intervals, not in this group).

## `ra_spill_pool_assign`

- hash: 79fbcd5bca
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives iv a slot of max(size,4) bytes: a free slot of equal size released before iv->start, else a fresh one below *spill_loc, and records iv in the active list.

**Needs.**  1. a reused slot is dead: released < iv->start and no later reader of the old value
2. only equal-size slots are reused (no overlap of different sizes)
3. active/free arrays have room
4. fresh slot alignment suits the type

**Checked by.**  1. 1278 (strict, matches expire's end < pos)
2. 1278 size ==
3. 1294-1299
4. NOTHING: size 8 slots are carved at spill_loc which may be only 4-aligned after float slots; ARM vldr/ldrd need only word alignment, so harmless here

**Tried.**  p1, p3: same (p3 ran 23 of 24 lines, reuse path 1278-1283 taken; p1 ran the fresh path). Not run: 1275 (size < 4 never reaches it from the O0 caller).

**Open.**  Alignment of 8-byte slots when mixed with 4-byte ones was not checked in the emitted code; the O0 branch (ra_o0_in_memory) is not counted by the judge's line counts.

## `ra_spill_cost`

- hash: f87bcc7abd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Heuristic victim cost: use_count, +1 for a store unless rematerialisable or a hoisted address.

**Needs.**  none beyond the types

**Checked by.**  none: a wrong cost only changes which value spills, never correctness

**Tried.**  none

**Open.**  nothing

## `ra_pressure_ev_cmp`

- hash: 00a8ab5db0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Orders pressure events by position, starts before ends at one position.

**Needs.**  none beyond the types (delta difference cannot overflow for loop weights)

**Checked by.**  none: only feeds the pressure estimate

**Tried.**  none

**Open.**  nothing

## `ra_pair_victim_ok`

- hash: 2205155b03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether a 64-bit register-pair interval may be evicted by one INT interval, which then takes the pair's low register.

**Needs.**  1. a is an unshared LLONG in registers (both r0, r1 valid, not spilled)
2. if cur crosses a call, the low register r0 is callee-saved
3. caller has excluded precolored, caller_save, loop_phi_locked and ends-before-cur victims

**Checked by.**  1. 1339-1340
2. 1344-1347
3. ra_linear_scan 2694-2696

**Tried.**  p3 ran all 10 lines (pair victim candidates with calls in the loop): same at all levels. Only r0 is checked for the callee-saved test, which is right since cur takes only r0.

**Open.**  Whether the eviction code frees r1 as well (outside this group).

## `ra_o0_blocks`

- hash: e4a221efe9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns seg[i] = number of block starts at or before instruction i (jump targets, instruction after a branch, switch/label-table targets, asm-goto labels; everything if a label address is taken).

**Needs.**  1. every instruction that can be entered other than by fall-through is a start
2. every instruction after a control transfer is a start
3. array indices stay in 0..n+1

**Checked by.**  1. 1365 jump targets, 1370 is_jump_target, 1373-1380 switch tables, 1382-1386 labels, 1387 func_has_label_addr (IJUMP)
2. 1366-1368
3. 1364, 1375, 1378, 1384 bounds checks; allocation n+2

**Tried.**  p1, p2 (switch, fallthrough, computed goto, goto loops, doubles/llong/float) at -O0: same. The judge counted no lines for it (O0 only).

**Open.**  Setjmp re-entry is not a start but locals changed after setjmp are indeterminate by the standard.

## `ra_o0_in_memory`

- hash: 3467826ff4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when interval [start,end] holds a block start, so the value must live in memory at -O0.

**Needs.**  1. start/end are clamped to n
2. a range starting at 0 may be live on entry and counts from before instruction 0
3. a value defined at s and used within the same block needs no memory

**Checked by.**  1. 1400-1401
2. 1404 (s == 0 ? 0)
3. seg equality at 1404

**Tried.**  p1, p2 at -O0: same.

**Open.**  A value read before its first write inside a loop without any block start in between would be uninitialised on entry, which is UB, so it was not attempted.

## `ra_fp_bit`

- hash: 376d10e384
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the bit 1<<n for a VFP register encoded 0x40+n, else 0.

**Needs.**  none beyond the types (LS_IS_VFP_REG bounds n to 0..31)

**Checked by.**  none

**Tried.**  Rework 2026-12-10: out/h1.c (`// float-abi: hard`: float loop with if/else temporaries, a float merge): same, 2 of 2 lines (the survivor_fp / fp_free paths at 1644-1645, 1663-1664 ran with VFP intervals; all levels agree with the hosts).

**Open.**  nothing

## `ra_write_results`

- hash: af51f810a3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies each SSA interval's range, registers, stack slot and flags into the LS interval table and the IR live intervals.

**Needs.**  1. every interval is copied, with spilled ones carrying stack_location != 0
2. caller_save only for unspilled values
3. codegen's allocation of a spilled value is PREG_SPILLED (not the stale r0/r1)

**Checked by.**  1. 2967-2977 loop over all count entries
2. 2973
3. stack.c: tcc_ir_stack_reg_assign (offset != 0 branch)

**Tried.**  p1, p2, p3: 22 of 22 lines ran, same at all levels.

**Open.**  reg_shared/alive_shared are not copied; the open alive-share report concerns the scan, not this copy.
