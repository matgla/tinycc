# source/ir/regalloc_scan.c

## `ra_linear_scan`

- hash: 514f7fcaf3
- status: draft
- report: ret-share-owner-evicted.md, hardfloat-prolog-double-param-clobbered.md, deferred-param-loop-phi-coalesce.md, loop-phi-coalesce-exit-block-reads-old-value.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13; updated by Antigravity, 2026-12-18
- kind: fact

**Says.**  Gives each interval a register (or pair) or a spill slot so that two values live at once never share a
location, and returns the masks of registers it used.

**Needs.**
1. A register or pair is freed or handed on only when no other interval still lives in it.
2. A victim of eviction is the only holder of its register, including holders not listed in `active`.
3. A return-block share is used only where control cannot leave [cur->start, cur->end] except by returning.
4. A return-block share never reads a partner value (any vreg the register stands for) after cur's definition.
5. A boundary hand-over (end == cur->start) happens only where cur is defined by that instruction and the emitter
   reads the sources before it writes the destination.
6. A loop-phi coalesce is taken only if no path reads the partner after cur's definition has written the register.
7. A value live across a real call is in a callee-saved register, saved around the call, or in memory.
8. A pair's two registers are distinct, and consumers that rely on r0 < r1 get r0 < r1.
9. A precolored register is not already taken when it is assigned.
10. A reused spill or address-taken slot has no live previous owner, on every entry (setjmp, computed goto).
11. A memory-forced value gets a slot as wide as its accesses.
12. A register used at entry is not one that still holds another parameter's incoming value.

**Checked by.**
1. 1668-1696 (expiry), 1935-1937, 2015-2017, 2492, 2609: `survivor_*`, `ra_reg_has_other_holder`.
2. 2185, 2341-2342, 2360, 2886-2894 look only at `active`; a `reg_shared` owner of the register: NOTHING
   (ret-share-owner-evicted.md). 1668-1696 has the same blind spot if the partner expired before cur.
3. 2638: `ra_ret_tail_closed`.
4. 2654-2680 (partner and coalesce members); the vreg absorbed by a loop-phi coalesce into `a`: NOTHING.
5. `2423-2424` (`pair_extract`), `1913-1921` (`wants_return_pair`), `1964-1971` (pair inheritance), `2243-2248` (pair boundary), `2496` (phi boundary), `2615` (`pref_reg` boundary): all require `!cur->is_param` and defining-dest match so entry parameters never inherit or retire an instruction-0 donor (`bug_shl32_or_and_all_ones.c`).
   cur is defined at cur->start.
6. `ra_safe_loop_phi_coalesce`, `ra_safe_exit_phi_coalesce` (textual; open reports); an inner back-edge that
   re-executes cur's def, and partner writes after a second parallel copy: NOTHING.
7. 1840, 1970, 2019, 2099, 2186-2190, 2495, 2519, 2594, 2704, 2716; hard DOUBLE path 1854-1873: NOTHING, but nothing in
   the tree assigns LS_REG_TYPE_DOUBLE, so it does not run.
8. 2037-2045, 2069 keep order; pair_victim with two singles (2381) can cross them: NOTHING.
9. `sort_by_start` lines 46-47 (precolored first at equal start).
10. 1645 `spool.no_reuse`, 1746; computed goto: NOTHING here (ends from `ra_build_intervals`).
11. 1740-1744 by type at -O0; an INT, addrtaken or volatile one takes one GPR slot (1749) and nothing here checks the width.
12. NOTHING (hardfloat-prolog-double-param-clobbered.md: the fault is in the prologue's order).

**Tried.**
- 2: out/retshare.c, out/b4.c: hit, ret-share-owner-evicted.md.
- 12: out/hfprolog.c, out/h1.c, out/h2.c (float-abi hard): hit, hardfloat-prolog-double-param-clobbered.md.
- 1, 5, 6 for VFP registers: out/h5.c (h1.c without its double parameter, added at verification): same; FP coalescing
  1791-1809, 1822-1826 and the FP register path 1840-1850 ran, the loop-phi take-over 1829-1834 did not.
- 2 (other eviction paths): only the single spill victim was reached; pair_victim and call-pair eviction of a
  shared owner not built.
- 4: not built (the return hint is lost on SSA-renamed vregs, so the share is hard to reach).
- 5: entry, return-pair and 64-bit op shapes (e1.c, d1.c): same.
- 6: inner-loop shapes a1.c-a5.c: same; the coalesce was rarely even attempted, the second-parallel-copy case not
  built.
- 8: d2.c, d3.c (two-single pair_victim ran in d3.c): same; whether the registers crossed was not checked.
- 10, 11: g1.c volatile 64-bit and address-taken locals: same; computed goto not tried.

**Open.**  The function is over 800 lines; d3.c ran the most, 513 of 836.
- No counted program ran (lines from the judge): 1760-1772 (precolored), 1829-1834 (FP loop-phi coalescing), 1854-1873
  (hard DOUBLE, dead), 2149-2201 (call-crossing pair eviction), 2262-2273 (pair boundary reuse under a call), 2299-2311 (alive_share of a pair), 2407-2412
  (complex double), 2430-2448 (pair_extract), 2493-2512 (hint under a call, boundary), 2560-2578 and 2835-2836 (INT loop-phi coalescing), 2641-2688 (the return share; retshare.c and b4.c
  ran it, a hit gives no count), 2698-2701, 2717-2760 (caller_save), 2772-2777 (symbol MLA order). The x86_64 paths were not run.
- 8: pair_victim with two singles (2381-2382) does not order r0 < r1, although the comment at 2037-2045 says code downstream relies on it.
  d3.c ran the path; whether the registers crossed was not looked at.
- 2: the outliving-victim branch (2873-2895) does not test that a victim's register is callee-saved when cur crosses calls; argued
  impossible (the victim crosses the same calls), a call exactly at cur->start was not tried.
- 9: the precolored path does not test int_free; it trusts the sort and ra_build_intervals, which was not checked.
- 10: computed goto not tried. Nested-function static chain and the rodata anchor not tried.

## `ra_safe_loop_phi_coalesce`

- hash: 2a74a86e3b
- status: draft
- report: loop-phi-coalesce-exit-block-reads-old-value.md, deferred-param-loop-phi-coalesce.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07; completed 2026-12-15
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

**Tried.** On 2026-12-15, `review_pipeline.py eval` on `ra_d1.c` ran **51 of 72 lines** of `ra_safe_loop_phi_coalesce` with verdict `same`. Running `sonnet55/regalloc_scan__ra_safe_loop_phi_coalesce/out/d1.c` reproduced `loop-phi-coalesce-exit-block-reads-old-value.md` (`hit` at `-O1`/`-O2`/`-Os`, `irexec: regalloc`). Condition 9 is broken and filed in `deferred-param-loop-phi-coalesce.md`; condition 12 is broken and filed in `loop-phi-coalesce-exit-block-reads-old-value.md`.

**Open.** Unreached lines in `ra_d1.c` (L90, 103, 121, 124–125, 133–135, 155, 165, 168–170, 174–178, 185–186, 197) include `allow_escape == 1` float MAC paths (L124–125, 133–135), second-def rejection (L155), and the inline-asm / multi-holder / pair-interval hazards (conditions 10, 11, 13, 14).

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
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if `vreg` may be live or defined anywhere in instruction range `[lo, hi]`, conservatively returning 1 when `info` has no row for `vreg` or `lo > hi`.

**Needs.**
1. `info` is valid and `vreg` has a dense row in `info->rows`, else return 1.
2. `hi` is clamped to `info->n - 1` and `lo <= hi`, else return 1.
3. The 64-bit word-skip (`(k & 63) == 0 && row[w] == 0 && k + 63 <= hi`) only skips aligned 64-instruction blocks completely inside `[lo, hi]` whose bits in word `k >> 6` are all zero.
4. `info->rows` conservatively marks every instruction where `vreg` is live-in, live-out, or defined (including `INLINE_ASM` writes and deferred `FUNCPARAMVAL` uses at `CALL`).

**Checked by.**
1. `regalloc_scan.c:ra_alive_row` (358-369), lines 381-383.
2. `regalloc_scan.c`: 384-387.
3. `regalloc_scan.c`: 388-399.
4. `regalloc_scan.c:ra_alive_build`: 472-689.

**Tried.**  `out/p05_setjmp_lib_alive.c`, `out/p10_alive_exit_phi_2.c`, `out/p20_alive_long_hole.c`, `out/p23_alive_long_hole_vfp.c`, `out/p31_alive_word_skip.c`, `out/p34_alive_word_skip_exact.c`, `out/p37_asm_goto_backedge_alive.c` all judged `same` (13/16 lines ran including the 64-instruction word skip in `p34`).

**Open.**  Nothing.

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
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when physical register `r` is held by at least one active interval and every active holder of `r` is provably dead across all of `[cur->start, cur->end]`.

**Needs.**
1. `alive` is valid (`ra_alive_build` succeeded) and `0 <= r < tcc_state->registers_for_allocator`.
2. If `cur->crosses_call`, `r` must be a callee-saved integer register.
3. Every active holder `a` of `r` (`a != cur`, `a->stack_location == 0`, `a->r0 == r || a->r1 == r`) is not `precolored`, `caller_save`, `co_member`, `loop_phi_locked`, `reg_shared`, `addrtaken`, `FLOAT`, or `DOUBLE`.
4. Every active holder `a` of `r` is dead across `[cur->start, cur->end]` (`!ra_alive_busy(...)`), and `holders > 0`.
5. `RaAliveInfo` reflects all control-flow paths (no unmodelled back-edges, indirect jumps, or `returns_twice` re-entries).

**Checked by.**
1. `regalloc_scan.c`: 1226-1229.
2. `regalloc_scan.c`: 1230-1237.
3. `regalloc_scan.c`: 1239-1250.
4. `regalloc_scan.c`: 1251-1254.
5. `regalloc_scan.c:ra_alive_worth_building`: 415-440 (rejects `co_member` and backward `JUMP`/`JUMPIF`), `ra_alive_build`: 482-487 (rejects `IJUMP`/`SWITCH_TABLE`/`SWITCH_LOAD`); `cfg.c`: 87-88 (`asm goto` edges included in CFG); NOTHING in `ra_alive_worth_building` checking backward `asm goto` (`INLINE_ASM`) or `SETJMP`/`NL_SETJMP` (though `regalloc.c:1049` spills across `SETJMP`).

**Tried.**  `out/p05_setjmp_lib_alive.c`, `out/p10_alive_exit_phi_2.c`, `out/p20_alive_long_hole.c`, `out/p23_alive_long_hole_vfp.c`, `out/p31_alive_word_skip.c`, `out/p34_alive_word_skip_exact.c`, `out/p37_asm_goto_backedge_alive.c` (backward `asm goto` loop) all judged `same` (21/26 lines ran).

**Open.**  See `ra_safe_exit_phi_coalesce` item 7: INT `alive_share` (`regalloc_scan.c:2856`) does not set `cur->alive_shared = 1`, and `regalloc_scan.c:2556` does not check `ra_reg_has_other_holder` before coalescing onto a partner.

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

## `ra_safe_exit_phi_coalesce`

- hash: ca50bc1d31
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 when an exit-phi / merge copy `cur <- partner` can safely share `partner`'s register and remove `partner` from `active`.

**Needs.**
1. `cur->start` is valid (`[0, n)`) and `cur->end >= partner->end` so transferring `partner`'s register to `cur` does not free it early.
2. `cur`'s first definition (`def_pos >= cur->start`) is a pure `ASSIGN cur <- partner`.
3. Every path reachable in control flow from `def_pos + 1` (without `IJUMP` / `SWITCH_TABLE` / `SWITCH_LOAD`) neither reads nor writes `partner` (checked via `ra_instr_touches_vreg`).
4. No `FUNCPARAMVAL` reading `partner` before `def_pos` is deferred to a `FUNCCALL` reachable after `cur` is modified in `(b)`.
5. Every `INLINE_ASM` (`asm goto`) target and `RETURNS_TWICE` (`SETJMP`) re-entry is accounted for in reachability.
6. Every other definition of `cur` (`j != def_pos`) is reachable from `def_pos + 1` (`visited[j]`) or is another parallel copy `cur <- partner` (with no intervening read/write of `partner` before the merge).
7. `partner` is the sole active holder of `hr` (e.g., not an `alive_share` borrower whose original owner is still in `active` past `partner->end`).

**Checked by.**
1. `regalloc_scan.c`: 252-253, 261-262.
2. `regalloc_scan.c`: 265-277.
3. `regalloc_scan.c`: 279-317 (DFS stopping on `RETURN*`/`TRAP`, rejecting `IJUMP`/`SWITCH_*`, checking `ra_instr_touches_vreg`).
4. NOTHING (same deferred-`FUNCPARAMVAL` class as `docs/bugs/deferred-param-loop-phi-coalesce.md`, which was filed on `ra_safe_loop_phi_coalesce`).
5. NOTHING in lines 299-316 (`INLINE_ASM` falls through to `i + 1` only; `ssa_has_unsupported_ops` disables SSA for `asm goto`/`SETJMP`, though `ra_build_assign_hints` + linear scan still run).
6. `regalloc_scan.c`: 332-349, EXCEPT NOTHING at lines 337-338 where `TCCIR_OP_STORE` is skipped unconditionally even when `dest` is a promoted `TEMP` (`!dest.is_lval`, `ssa.c:1120`), and NOTHING checking sibling path instructions after a `(c)` parallel copy `j`.
7. NOTHING at the INT call site `regalloc_scan.c:2556-2566` (unlike FLOAT at 1820 and boundary reuse at 2492, `regalloc_scan.c:2556` does not call `ra_reg_has_other_holder(active, active_count, partner, hr)`).

**Tried.**  `out/p07_ke_ops.c`, `out/p12_ssa_var_defs_dom.c`, `out/p14_exit_phi_store.c`, `out/p18_exit_phi_high_pressure.c`, `out/p21_ssa_asm_narrow.c`, `out/p22_exit_phi_reach.c`, `out/p26_exit_phi_hp_deep.c`, `out/p27_float_exit_phi.c`, `out/p30_exit_phi_while1.c`, `out/p33_exit_phi_gap.c`, `out/p36_exit_phi_reachable_gap.c` all judged `same`.

**Open.**  Lines 273-353 of `ra_safe_exit_phi_coalesce` were not reached (`p07`/`p12`/`p21` exited at lines 262 or 272; `ra_coalesce_graph` coalesced the `p22`/`p26`/`p30`/`p33`/`p36` candidates into `co_member` first), so conditions 4-7 remain unverified at runtime. Related open reports on sibling `ra_safe_loop_phi_coalesce`: `loop-phi-coalesce-exit-block-reads-old-value.md`, `deferred-param-loop-phi-coalesce.md`.
