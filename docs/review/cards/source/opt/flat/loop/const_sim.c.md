# source/opt/flat/loop/const_sim.c

## `lcs_exec`

- hash: e48e398ef2
- status: draft
- report: lcs-int-compare-after-float-compare-read-as-float.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Executes one IR instruction of a loop region on the simulator state (LcsState) and returns whether to go on, jump to a
loop target, leave through the exit edge, or give up (action 0 makes the whole fold fail).

**Needs.**
1. Every op it cannot model exactly returns action 0 (default case, unknown operands, symbols, PARAM/untracked pointers).
2. A value read is the value the machine holds: width, sign extension, barrel shift of src2.
3. A 32-bit result is wrapped and held sign-extended; 64-bit is not truncated.
4. Division, modulo and shifts that trap or are undefined (/0, INT_MIN/-1, count out of range) are not folded.
5. The pending compare (cmp_v1/cmp_v2/cmp_known/cmp_is_fp) is the one the next JUMPIF consumes: an integer CMP/TEST_ZERO replaces a float compare completely.
6. A JUMPIF/JUMP leaves the region only to the exit target (NOP-normalised), and an internal branch goes to the right pc.
7. Stack memory: a store of a width invalidates overlapping slots; a load of a width reads a value of that width (narrowing, sign), and a slot written with a narrow store does not stand for the whole word.
8. A write through an unknown address (PARAM/untracked pointer) is not folded away.
9. Soft-float helper results are the bit patterns the helper would return; a helper with unknown params is not evaluated.
10. Address arithmetic (ADD/SUB of a stack address) stays inside the stack model; other combinations bail.

**Checked by.**
1. 565-974 default arms: 971-973, 721, 725, 728-729, 737, 570, 580; the op set is also fenced by lcs_op_supported and lcs_scan_body (callers).
2. 229-298 lcs_read_operand; 511 lcs_read_src2 + 486 lcs_apply_barrel_shift (src2 only; src1 of an annotated op is never shifted).
3. 343-348 lcs_truncate: 64-bit not truncated, else int32 wrap. Narrow btype is NOT truncated to 8/16 bits here (IR carries explicit UBFX, which lcs_op_supported rejects).
4. 912, 917, 923, 935-940, 944, 949-953, 957, 369 (kind 33 excepted: multiply).
5. NOTHING. CMP (754-767) and TEST_ZERO (769-781) never reset cmp_is_fp; only the loop back edge does (1838). Reported.
6. 786-799, 825-845; also fenced by the branch checks in lcs_fold_region (callers).
7. 646-651 clobber of overlapping slots on STORE; the width of LOAD is NOT used (573-582) and a narrow store replaces the word slot (639-645). Unreachable through the only caller: ssa/loop/loop_const_sim.c:lcs_span_has_memory rejects every region with a non-VAR local lval, so the stack-memory model (570-576, 585-653 beyond VAR slots) never runs.
8. 616-632 bail unless the pointer vreg is a tracked address; again fenced by lcs_span_has_memory.
9. 735-745, 365-381, 383-391; params must be known (737).
10. 865-893.

**Tried.**
- 2 (narrow wrap of char/short accumulators in registers, a2 a4): the IR has UBFX before the store, lcs_op_supported rejects it, the sim never ran (missed).
- 7 (union byte/word, int/short overlap, a3 b1-b4): "missed", 0 lines of lcs_exec ran: lcs_span_has_memory keeps the region out.
- 3 (unsigned 32 to 64 widening in registers, g1): widening is not an op the sim supports, missed.
- 4 (signed/unsigned div, mod, SAR, SHR, shifts by variable, ROR-like rotate in g2; 64-bit shifts and compares, double arithmetic in g3): same, 100-120 lines ran.
- unsigned compare of values above 2^31 against an immediate (a1, g2): same where it ran; sign-extended values keep the unsigned order.
- float compare followed by integer compare at the top of the trip (c1, c2, c3, d1): same; the loop back edge resets cmp_is_fp and the exit test comes first.

**Open.**  Nothing about lines 565-974 was skipped. Not reviewed: lcs_fold_region's residual placement and lcs_init_var_state seeding (other functions). The stack-memory arms of lcs_exec look dead while lcs_span_has_memory is the only gate: if a flat caller with allow_extension=1 returns, conditions 7 and 8 (load width/sign, narrow store replacing a word slot) fail by inspection (lines 573-582, 639-645) but no program reaches them. No compiler crash found.
- 2026-12-04 (Claude Opus 5.5): body changed (026dbb8ceb -> e48e398ef2) by cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.

## `lcs_fold_region`

- hash: b07713af3f
- status: draft
- report: lcs-entry-state-ignores-cycle-around-loop.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Simulates a register-only loop region on constants and, when it ends, replaces the region by NOPs plus `V <-- #final` assigns (and an exit JUMP when needed).

**Needs.**
1. The loop is entered only from the straight-line code before it (the pre-loop values are the values on every entry).
2. Every VAR/TEMP read in the loop has a known value at entry on that path (flow-demoted defs are unknown).
3. The region has one exit edge; every branch stays inside or lands on `exit_target`.
4. The simulation takes the same branches as the program and runs to the exit within the step bound.
5. Every VAR written in the loop and live after the exit gets a residual; TEMPs written in the loop are not live after it.
6. Residual value, width and signedness are those of the variable.
7. No memory, volatile, address-taken or complex VAR in the region.
8. Enough NOP slots for the residuals and the exit jump; fall-through lands on `exit_target` or a JUMP is added.
9. The IV init and its zero-trip guard that are NOPed are not needed on any other path.
10. "Used after" (`lcs_var_used_after`) sees every read of the VAR on the paths from the exit.

**Checked by.**
1. NOTHING (`lcs_init_var_state` 1113-1125 ignores edges from after the loop; caller `lcs_run_outermost` skips only loops inside a header)
2. 1132-1140 (demotion at pre-loop jump targets), 1362-1367
3. 1721-1728, `lcs_find_single_exit_target` 1710
4. 1817-1844 (bound), `lcs_exec`
5. 1927-1945 for VARs; TEMPs: NOTHING (no check that a TEMP of the region is dead after the exit)
6. 1937-1944
7. 1755-1762 `lcs_scan_body`; caller `lcs_span_has_memory`
8. 1867-1893
9. 1973-1993 NOPs the guard CMP+JUMPIF on the IV only when between init and loop; entry by other edges: NOTHING (known family: iv-init-ignores-switch-and-asm-goto-entry.md)
10. 1425-1455; a use as the pointer of a store (`*p = v`, dest is_lval) and the accumulator of MLA are not looked at (not shown to matter)

**Tried.**
- 5 TEMP live-out: no program found that leaves a TEMP of a counted loop live (not run, not constructed)
- 6 narrow types (`unsigned char`, `signed char` loops, 64-bit, rotate): "missed", `lcs_scan_body` or the simulation declined
- 2 nested conditional pre-loop defs, `if/else` IV init: "same", but the fold was not reached (lines 1850+ did not run)
- 3/4 early `break` on data-dependent condition: "same" (c3, d4), partly ran

**Open.**  Weak: most of my programs stop in the simulation (`goto out` at 1844, `lcs_exec` declines), so lines 1850-1992 ran only in the three hit programs. Not reviewed: `lcs_exec`, `lcs_mem_*`, the memory paths (unreachable from the only caller, which refuses any memory span, so the `st.mem` code and 1160-1272 of `lcs_init_var_state` were not looked at). `allow_extension` 1 path (1688-1704): no caller passes it.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; bda66591d3, cece2109f6): the residual ASSIGN of a live-after address VAR is now `Addr[StackLoc[val]]` (is_addr slots), not the bare offset; the callee name for the helper tables now comes from `ir_opt_helper_table_name` (a static function of the unit is not the library's). Both correct; the IV residual cannot be an address, as the comment says.

## `lcs_generic_loop_is_stack_local`

- hash: 780f2b91f3
- status: draft
- report: lcs-entry-state-ignores-switch-and-asm-goto-edges.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns 1 if a loop region with no counted trip uses only VARs, TEMPs, immediates and local stack
addresses (no params, symbols, llocals, indexed or post-increment access), so bounded simulation may be tried.

**Needs.**
1. Every memory read or write in the region is of this frame (no global, caller pointer, or unknown deref).
2. A deref through a vreg marked "stack address" holds a stack address at that point, not only at some definition.
3. Each memory op form is covered (indexed, post-increment, block copy).
4. Calls in the region have no effect the simulator does not model.
5. No volatile access is simulated away.
6. No VAR in the region can be changed behind the IR (address taken, static chain, asm).
7. VAR and TEMP positions fit the address maps.
8. The values on entry to the region hold on every edge into it (needed by the fold this gate allows).

**Checked by.**
1. 1548, 1555, 1568, 1577; also `loop_const_sim.c: lcs_try_candidate` (`lcs_span_has_memory` rejects all real memory).
2. NOTHING here: 1563-1579 reads a flow-insensitive flag. Today `lcs_span_has_memory` keeps derefs and address-of
   operands out of the region, so no flag is ever set on this path.
3. 1534 (indexed, post-increment); BLOCK_COPY by `lcs_span_has_memory` and `lcs_op_supported`.
4. Not here (1542 skips calls); `lcs_exec` accepts only soft-float helpers.
5. `lcs_try_candidate`: `lcs_span_has_memory`.
6. `lcs_scan_body` (addrtaken, is_complex) for VARs the region names; asm in the region by `lcs_op_supported`.
7. 1518-1521.
8. NOTHING: `lcs_init_var_state` sees JUMP and JUMPIF edges only (report above, hit).

**Tried.**
- 2: not reachable through the only caller, by reading `lcs_span_has_memory`; a.c (pointer store in the loop) never
  reached the function.
- 6: asm output defining x before the loop (j.c): same.
- 8: switch and asm goto into the loop's first instruction: hit (sw.c, asmgoto.c). Switch fall-through into the code
  before the loop (h.c, k.c): same. `goto *p` (e.c): the function never ran; i.c `f` was right, i.c's hit is its `g` (asm goto, the report's second program).

**Open.**
- The address tracking (1560-1580, 1583-1633) and `saw_stack_mem` are dead on the current path. They would matter,
  with condition 2, if `lcs_span_has_memory` were relaxed. By reading only, `lcs_exec` STORE through a VAR pointer
  (const_sim.c 598-612) also overwrites the pointer's own slot.
- Static chain (a nested function changing a VAR before the loop) was not tested: the judge's hosts reject it.
- Coverage is weak: at most 75 of 94 lines ran; the memory and address lines never did.

## `lcs_init_var_state`

- hash: a18e5a6780
- status: draft
- report: lcs-preloop-ignores-switch-and-asm-goto-entry.md, lcs-preloop-store-to-var-keeps-old-constant.md, lcs-entry-state-ignores-cycle-around-loop.md, lcs-entry-state-ignores-switch-and-asm-goto-edges.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Fills the simulator's VAR, TEMP and stack-memory slots with the constants taken to hold when the loop is first entered.

**Needs.**
1. Every edge that skips a pre-loop def demotes it: JUMP and JUMPIF.
2. The same for switch table entries, `asm goto` targets and `goto *p`.
3. No edge from after the loop, or from a cycle around it, brings other values.
4. Every write of a VAR or TEMP updates or forgets its slot, including STORE to a local VAR.
5. A store through a pointer (`*t = k`) is not taken as a def of the pointer `t`.
6. Writes with no dest (calls, asm, stores through unknown pointers) to an address-taken VAR forget it.
7. Memory slots: overlap, width, calls and unknown stores (only matters if the loop reads memory).

**Checked by.**
1. 1119-1123, 1132-1139.
2. NOTHING for switch and `asm goto` (bug). `goto *p`: not guarded here.
3. NOTHING (open report).
4. 1292-1360 for most ops; NOTHING on the 1160-1224 path (bug).
5. NOTHING: 1226-1272 handles only a pointer with a known stack address; otherwise 1293-1304 sets the pointer's slot to `k`.
6. NOTHING.
7. 1150-1155, 1173, 1249 in part; calls NOTHING. `ssa/loop/loop_const_sim.c: lcs_span_has_memory` keeps loops with memory out.

**Tried.**
- 2: `goto *p` into the header (`out/ij.c`): never reached the function.
- 5: `*p = k` then the loop reads `p` (`out/pv4.c`, `a1.c`, `a4.c`): same; the store went through a TEMP copy in `pv4.c`.
  `a1.c`/`a4.c` IR not inspected.
- 6: `set(&x)` before the loop (`out/addr.c`): never reached the function. Asm output (`out/asm.c`): same.
- 1: if/else with defs in both arms (`out/br.c`): same.

**Open.**  Weak on 7: with memory-free loop bodies the memory seeding was not seen to affect any result, and lines 1188-1212 and
1228-1269 never ran. 5 and 6 are attacked, not guarded.

## `lcs_read_operand`

- hash: 2789896454
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 and the 64-bit value of an IR operand (immediate, known VAR/TEMP slot, or known stack-memory slot) in the simulated loop state; 0 when the value is unknown or the operand is an address, symbol or llocal.

**Needs.**
1. An immediate yields the value in the same extension (sign/zero) the slots use for the same type.
2. Symbols and llocals are never read (their value is not in the state).
3. An address operand (local, non-lval) is not read as an integer.
4. A slot read is only used when the slot is known and its position is inside the tracked range.
5. An lval read of a pointer slot reads memory at the pointer, not the pointer; a non-address slot with lval (a deref of an unknown integer) must not return its own value.
6. A stack-memory read matches the stored entry in offset AND width/type (a wider or different-width read of a narrower store is not the stored value).
7. An address-valued slot read as a plain integer is refused.
8. The operand's btype/signedness agrees with the slot's (no reinterpretation without truncation/extension).
9. Only reads of state that is valid at this point of the trip (not stale from an earlier write by an unmodelled instruction).

**Checked by.**
1. NOTHING (irop_get_imm64_ex trusted; only 32-bit unsigned/signed constants tried)
2. const_sim.c:235
3. const_sim.c:238
4. const_sim.c:264, 270
5. const_sim.c:279-280 only for is_addr slots; a non-addr slot with is_lval falls to 296 and returns the pointer value. Guarded in practice by opt/ssa/loop/loop_const_sim.c: lcs_span_has_memory (lcs_operand_is_memory rejects any lval that is not local VAR)
6. NOTHING in this function (line 285/250 match offset only; no width compare). In practice unreachable from ssa:loop_const_sim: lcs_span_has_memory refuses any span with a stack-slot operand
7. const_sim.c:294
8. NOTHING (value returned as stored; callers truncate on write: const_sim.c ASSIGN/LOAD lcs_truncate)
9. NOTHING here; callers (flags, lcs_init_var_state; see open reports)

**Tried.**
1. d1.c, e2.c: unsigned/signed 32-bit constants >= 0x80000000 in add/compare/shift loops: same
4/8. d1.c, e2.c, c4.c: 32-bit VAR arithmetic with int/unsigned, float compare: same (d4.c: "unclean", the program's own signed overflow 7 * 1103515245, proves nothing; verifier correction)
5/6. a1-a4.c, b1-b4.c: unions/arrays overlaying int with char/short/long long stores read back wide, in constant-trip loops: all "missed" (0 of 41 lines): the span has memory so the pass refuses; the memory read paths (243-258, 279-292) were not reached
8. c1, c2, c3, d2, d3, e1, e3: 64-bit, char and short loop variables: "missed" (c2, c3, d2, d3, e1) or "unclean" (c1, e3: signed overflow in the program), so narrow/64-bit reads were not exercised
FP: e4.c, c4.c: float and double constants: same

**Open.**  Lines 243-258 and 279-292 (stack-memory reads) did not run in any program; the only caller (ssa:loop_const_sim) filters memory operands before simulation, so the width-mismatch hazard (6) is latent unless another caller of lcs_fold_region admits memory. 64-bit and sub-word loop variables did not reach the simulator in my programs (probably register pairs / promoted earlier): the condition 1/8 for them is not checked. Weak: only 21 of 41 lines ever ran.
