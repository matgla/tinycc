# source/opt/flat/loop/const_sim.c

## `lcs_exec`

- hash: 84e0e80de0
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

- hash: 2212fb35f2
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

- hash: 12eba59841
- status: draft
- report: lcs-preloop-store-through-pointer-sets-pointer-slot.md, lcs-preloop-store-to-var-keeps-old-constant.md, lcs-entry-state-ignores-switch-and-asm-goto-edges.md, lcs-entry-state-ignores-cycle-around-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: fact

**Says.**  Scans the pre-loop IR linearly and seeds the simulator's VAR/TEMP/memory slots with last-def-wins constants and stack addresses, demoting defs that a pre-loop branch target can bypass.

**Needs.**
1. A write that is not a def of the vreg named in its dest (a store through a pointer vreg) does not set that vreg's slot.
2. A store through an unknown pointer, a call with an escaped local, or a bulk write clobbers every memory slot it may reach.
3. Every def of a VAR/TEMP updates or forgets its slot, including the STACKOFF STORE path.
4. Every entry into the pre-loop region after a def (jump, switch, asm goto, cycle) demotes that def.
5. A sub-word store clobbers overlapping slots of other widths.
6. The value stored in a slot has the width and signedness of the store.

**Checked by.**
1. NOTHING (1273-1303 take `*p = c` as a def of p: new bug lcs-preloop-store-through-pointer-sets-pointer-slot.md)
2. 1150-1155 (indexed, postinc, block copy), 1238 only for known addresses; calls and unknown-pointer STOREs: NOTHING
3. NOTHING on the STACKOFF store path (1160-1224 `continue` before the VAR slot; open report lcs-preloop-store-to-var-keeps-old-constant.md)
4. 1132-1140 for jumps before the loop; 1144-1148 skip IJUMP/SWITCH_TABLE without demoting (open report lcs-entry-state-ignores-switch-and-asm-goto-edges.md); jumps from after the loop or a cycle around it: NOTHING (open report lcs-entry-state-ignores-cycle-around-loop.md); `goto *p`: not guarded here
5. 1173, 1249 (lcs_mem_clobber_overlaps)
6. NOTHING (1181 stores the raw imm64 with the store's btype; the readers decide)

**Tried.**
- out/l.c: `*(p = get(k)) = 0` then loop on p: hit at -O2/-Os, lcs-preloop-store-through-pointer-sets-pointer-slot.md.
- out/m1.c: `*p = n` with `p = &a`: hit, known report (store-to-var-keeps-old-constant).
- out/m2.c: conditional def and goto over a def before the loop: same (join demotion works).
- out/d.c: asm output redefining a VAR: same.
- out/h3.c: conditional store through a pointer: same (the slot paths mostly did not run).
- out/a.c, b.c, c.c, e.c, h.c, h2.c, i.c, j.c, k.c, m3.c: missed (0 lines of the function ran: loop not simulated).
- out/a1.c, a2.c: rejected (host link failure); out/m4.c: unclean (ASan rc 1). No verdict.

**Open.**  Weak: never ran in any judged `same` program: 1161-1223 (STACKOFF store), 1239-1260 (store through a known stack address), 1328-1346, 1309-1313, 1139, 1153-1154, 1367 (l.c and m1.c reached some of them but only as hits). Pre-loop calls or asm with no dest that write an address-taken VAR are not handled (carried over from the first card; m4 unclean), a goto into the middle of the loop, 64-bit and sub-word immediate stores, and the mem_overflow path were not tried.

## `lcs_read_operand`

- hash: 0fdce798a9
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

## `lcs_mem_get`

- hash: 79c76a751e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns the existing `LcsMemSlot` in `st->mem` matching exact stack `offset`, or initializes a new unknown/unwritten slot if `st->n_mem < LCS_MAX_MEM_SLOTS` (otherwise setting `st->mem_overflow = 1` and returning `NULL`).

**Needs.**
1. `st` and `st->mem` are non-null with `0 <= st->n_mem <= LCS_MAX_MEM_SLOTS`, and `st->mem` has capacity `LCS_MAX_MEM_SLOTS`.
2. Every caller checks for a `NULL` return before dereferencing, and `lcs_fold_region` aborts folding if `st->mem_overflow` is set during simulation.
3. Exact-offset matching does not alias overlapping sub-word/wide slots without calling `lcs_mem_clobber_overlaps`.

**Checked by.**
1. `lcs_fold_region` zero-initializes `st` and allocates `LCS_MAX_MEM_SLOTS` entries (`const_sim.c:1767,1773`).
2. `lcs_exec` checks `if (!ms)` (`const_sim.c:640`); `lcs_init_var_state` checks `if (!ms) continue;` (`const_sim.c:1166`) and `if (ms)` (`const_sim.c:1242`); `lcs_fold_region` resets `st.mem_overflow = 0` after pre-loop seeding (`const_sim.c:1782`) and bails on `st.mem_overflow` (`const_sim.c:1844`).
3. `lcs_exec` calls `lcs_mem_clobber_overlaps` (`const_sim.c:650`), and `lcs_init_var_state` calls `lcs_mem_clobber_overlaps` (`const_sim.c:1173,1249`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  If a `STORE` inside a loop targets a register-promotable `VAR` (`dest` has `is_local && is_lval && STACKOFF`), `lcs_exec` (`const_sim.c:612,639`) still calls `lcs_mem_get(st, off)` and `lcs_fold_region` (`const_sim.c:1959-1972`) emits a residual `STORE` to `off` without a vreg.

## `lcs_mem_clobber_overlaps`

- hash: e425fa3004
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Clears `known` and `initial_known` on every `LcsMemSlot` in `st->mem` (other than `keep`) whose byte range `[m->offset, m->offset + mw)` overlaps `[offset, offset + width)`.

**Needs.**
1. `st` and `st->mem` are valid with `0 <= st->n_mem <= LCS_MAX_MEM_SLOTS`.
2. `width > 0`, `offset + width` does not overflow `int32_t`, and `mw` reflects the true byte width of slot `m` (`ir_opt_store_btype_size_bytes(m->btype)` defaulting to `4` when `<= 0`).
3. When a `written` slot inside a simulated loop has its `known` flag cleared by an overlapping narrower store (`keep`), residual emission does not silently drop the non-overwritten bytes of that `written` slot.

**Checked by.**
1. `lcs_fold_region` initializes `st` (`const_sim.c:1767,1773`).
2. Callers clamp `sw <= 0` to `4` (`const_sim.c:647-649,1170-1172,1246-1248`) and `lcs_mem_clobber_overlaps` clamps `mw <= 0` to `4` (`const_sim.c:114-116`); `offset + width` non-overflow: NOTHING (relies on small frame offsets).
3. NOTHING (`const_sim.c:1887` and `const_sim.c:1963` skip `!ms->known`, so an un-reread wide `written` slot clobbered by a narrower store would lose its non-overwritten bytes if a caller ever simulated stack-memory loops; currently `ssa_opt_loop_const_sim` rejects stack-slot memory in `loop_const_sim.c:79`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  See `/tmp/pack_reviews/grp_const_sim__lcs_mem_get_18.findings.md` regarding `lcs_fold_region` skipping `written && !known` slots if stack-memory simulation is ever re-enabled.

## `lcs_resolve_stack_addr`

- hash: 2ebb36443c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Resolves `op` to a stack offset `*out_off` and returns `1` if `op` is a non-lvalue `IROP_TAG_STACKOFF` local or a `VAR`/`TEMP` slot with `known && is_addr`, otherwise returning `0`.

**Needs.**
1. `st` and `out_off` are non-null, with `st->n_vars` and `st->n_tmps` within `st->vars` and `st->tmps` allocations.
2. `op` is not a `sym`, `llocal`, or `PARAM`, and `slot->value` fits in `int32_t`.
3. `irop_get_stack_offset(op)` returns the true stack offset for both scalar and `IROP_BTYPE_STRUCT` `STACKOFF` operands.

**Checked by.**
1. `lcs_fold_region` sizes `st.vars` and `st.tmps` (`const_sim.c:1768-1771`); `lcs_exec` and `lcs_init_var_state` pass `&st` and stack variables `&addr_off`/`&base_off` (`const_sim.c:572,660,672,1326,1338`).
2. `lcs_resolve_stack_addr` checks `irop_is_local(op) && !op.is_lval && irop_get_tag(op) == IROP_TAG_STACKOFF` (`const_sim.c:128`) and checks `type == VAR/TEMP` and bounds (`const_sim.c:139-143`); `lcs_write_addr_operand` stores `int32_t stack_offset` (`const_sim.c:337-339`) and `lcs_init_var_state` computes `base_off +/- imm` (`const_sim.c:1332,1343`).
3. `irop_get_stack_offset` (`tccir_operand.c:2105-2110`) handles `IROP_BTYPE_STRUCT` (`aux_data`) and scalars (`imm32`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 14 of 18 lines of lcs_resolve_stack_addr ran; not: 130-131, 145-146.

**Open.**  None.

## `lcs_op_supported`

- hash: 20e7939d71
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` if opcode `op` is in the whitelist of IR operations modeled by `lcs_exec`, and `0` otherwise.

**Needs.**
1. Every opcode for which `lcs_op_supported` returns `1` is handled accurately by `lcs_exec`, `lcs_scan_body`, and control-flow/memory-safety checks.
2. Any side-effecting, indirect-jump, inline-asm, VLA, setjmp/longjmp, or unmodeled opcode returns `0`.

**Checked by.**
1. `lcs_exec` (`const_sim.c:563-974`) implements every opcode listed in `lcs_op_supported` (`const_sim.c:155-181`) and returns `r.action = 0` in `default:` (`const_sim.c:971-973`).
2. `lcs_op_supported` (`const_sim.c:153-185`) returns `0` in `default:`, and `lcs_scan_body` rejects any instruction where `!lcs_op_supported(q->op)` (`const_sim.c:988-990`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 6 of 6 lines of lcs_op_supported ran.

**Open.**  None.

## `lcs_classify_softcall`

- hash: 906bf1d5d9
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Matches an `__aeabi_*` helper name against `lcs_softcalls`, setting `*out_is_double` and `*out_nargs` and returning its operation kind (`1..4`, `5..14`, `20..23`, `30..33`), or `0` if unrecognized.

**Needs.**
1. `out_is_double` and `out_nargs` are non-null pointers.
2. Every entry in `lcs_softcalls` (`const_sim.c:196-203`) is deterministic, side-effect-free, and matches `lcs_eval_softcall`'s argument count (`1` for kinds `5..14`, `2` otherwise) and `is_double` width.

**Checked by.**
1. `lcs_exec` passes `&is_double, &nargs` (`const_sim.c:724`).
2. `lcs_classify_softcall` sets `*out_nargs = 1` for `kind >= 5 && kind <= 14` (`const_sim.c:218-219`) and `2` otherwise (`const_sim.c:209`); `lcs_eval_softcall` (`const_sim.c:357-473`) handles each kind (`1..4`, `5..14`, `20..23`, `30..33`) and checks div-by-zero (`const_sim.c:403,416`) and shift count `< 64` (`const_sim.c:369`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 12 of 14 lines of lcs_classify_softcall ran; not: 211, 222.

**Open.**  None.

## `lcs_dest_slot`

- hash: 76e0766e6f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns a pointer to the `VAR` or `TEMP` `LcsSlot` in `st` for destination operand `op`, or `NULL` for symbols, local-locals, non-lvalue locals, invalid vregs, or out-of-range/non-VAR/TEMP vregs.

**Needs.**
1. `st` is valid and `st->n_vars`, `st->n_tmps` match the allocated sizes of `st->vars` and `st->tmps`.
2. Callers only invoke `lcs_dest_slot` for value-defining instructions (not `STORE` through a pointer, where `op.is_lval` on a non-local `TEMP`/`VAR` would address memory rather than define the pointer slot).

**Checked by.**
1. `lcs_fold_region` allocates `st.vars` and `st.tmps` of sizes `st.n_vars` and `st.n_tmps` (`const_sim.c:1768-1771`).
2. Only `lcs_set_slot` calls `lcs_dest_slot` (`const_sim.c:320`), and `lcs_set_slot` is only called for `LOAD`, `LEA`, `ASSIGN`, `FUNCCALLVAL`, and ALU ops (`const_sim.c:575,581,665,675,690,749,963`), never `STORE`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 11 of 15 lines of lcs_dest_slot ran; not: 303-305, 308, 315.

**Open.**  None.

## `lcs_set_slot`

- hash: 7f94f76782
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes `value`, `btype`, `is_unsigned`, and `is_addr` with `known = 1` into `op`'s `LcsSlot` via `lcs_dest_slot`, returning `1` on success or `0` if `op` has no writable slot.

**Needs.**
1. `lcs_dest_slot(st, op)` returns `NULL` for any unmodeled destination (`sym`, `llocal`, `PARAM`, pure stack slot).
2. Callers check the `0` return and abort simulation (`r.action = 0`) so unmodeled writes are never silently ignored.
3. `value` is already normalized for `btype` (or raw FP bits / `int32_t` stack offset for `is_addr = 1`).

**Checked by.**
1. `lcs_dest_slot` (`const_sim.c:300-316`) returns `NULL` for all non-VAR/TEMP destinations.
2. Every call site (`const_sim.c:575,581,665,675,690,749,963`) checks `!lcs_write_*` and sets `r.action = 0; return r;`.
3. `lcs_exec` truncates ALU results (`const_sim.c:963`) and non-FP `ASSIGN` (`const_sim.c:689`); `lcs_eval_softcall` returns raw FP bits or `INT64`/`INT32`; `LOAD` (`const_sim.c:581`) passes `v` as read from `lcs_read_operand`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 9 of 10 lines of lcs_set_slot ran; not: 322.

**Open.**  None.

## `lcs_write_operand`

- hash: 1e1ac77bac
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Writes a scalar non-address `value` and `btype` (preserving `op.is_unsigned`) into `op`'s `LcsSlot` via `lcs_set_slot`, returning `1` on success or `0` otherwise.

**Needs.**
1. `op.is_unsigned` accurately records the variable's signedness for residual `ASSIGN` emission (`const_sim.c:1941`).
2. `value` is already truncated/encoded appropriately for `btype`.

**Checked by.**
1. `lcs_write_operand` passes `op.is_unsigned` (`const_sim.c:333`) and `lcs_fold_region` propagates `st.vars[p].is_unsigned` (`const_sim.c:1941`).
2. Callers in `lcs_exec` (`const_sim.c:581,690,749,963`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 2 of 2 lines of lcs_write_operand ran.

**Open.**  None.

## `lcs_write_addr_operand`

- hash: 4e6f7a8f87
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Records `stack_offset` into `op`'s `LcsSlot` with `btype = IROP_BTYPE_INT32`, `is_unsigned = 0`, and `is_addr = 1` via `lcs_set_slot`, returning `1` on success or `0` otherwise.

**Needs.**
1. `op` is a writable `VAR` or `TEMP` slot and `stack_offset` is a valid frame offset.
2. Downstream readers and residual emission check `slot->is_addr` so a stack offset is never treated as a plain integer.

**Checked by.**
1. `lcs_dest_slot` (`const_sim.c:300-316`) restricts to `VAR`/`TEMP` slots; callers pass offsets from `lcs_resolve_stack_addr` or `irop_get_stack_offset` (`const_sim.c:575,665,675`).
2. `lcs_read_operand` rejects `slot->is_addr` for value reads (`const_sim.c:294-295`), `lcs_resolve_stack_addr` resolves it (`const_sim.c:143-147`), and `lcs_fold_region` emits `irop_make_stackoff` for `is_addr` `VAR`s (`const_sim.c:1944-1951`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  None.

## `lcs_truncate`

- hash: 4d9adbcee3
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `v` unchanged when `btype == IROP_BTYPE_INT64`, and otherwise truncates/sign-extends `v` to 32 bits as `(int64_t)(int32_t)(uint32_t)v`.

**Needs.**
1. Callers do not pass `IROP_BTYPE_FLOAT64` values through `lcs_truncate` (which would truncate a 64-bit double bit pattern to 32 bits).
2. Sub-word (`INT8`/`INT16`) wrapping/sign-extension is performed explicitly in the IR (not assumed to happen implicitly at 8/16-bit ALU or `ASSIGN` destinations).

**Checked by.**
1. `lcs_exec` skips `lcs_truncate` when `is_fp` is true for `STORE` (`const_sim.c:591-593`) and `ASSIGN` (`const_sim.c:687-689`), and ALU ops (`const_sim.c:847-969`) operate on integer `btype`s only (`FLOAT32`/`FLOAT64` go through softcalls).
2. `lcs_truncate` (`const_sim.c:343-348`) only distinguishes `INT64` vs 32-bit; C arithmetic promotes sub-word operands to `int` and emits explicit casts/masks in the IR (`const_sim.c:1937-1942` preserves `is_unsigned` on residual `ASSIGN`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 3 of 4 lines of lcs_truncate ran; not: 346.

**Open.**  None.

## `lcs_apply_barrel_shift`

- hash: 94f6fd7b13
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Applies any 32-bit barrel shift recorded in `ir->barrel_shifts[q->orig_index]` (`LSL`, `LSR`, `ASR`, `ROR`) to `*v` sign-extended to `int64_t`, returning `1` if absent or applied and `0` on an unmodeled shift kind.

**Needs.**
1. `ir`, `q`, and `v` are non-null, and `*v` is the `src2` value of `q`.
2. Any barrel shift on `q` is 32-bit only (not `INT64`) with `amount` in `0..31`, and `amount != 0` for `LSR`/`ASR`/`ROR` (since `0` in ARM encoding means 32/RRX, whereas `x >> 0` here would shift by 0).
3. `lcs_scan_body` rejects barrel shifts on any opcode other than `ADD`/`SUB`/`AND`/`OR`/`XOR`/`CMP`, and `lcs_exec` calls `lcs_apply_barrel_shift` for every `src2` of those opcodes.

**Checked by.**
1. `lcs_read_src2` (`const_sim.c:511`) passes `ir`, `q`, and `src2` output pointer `out`.
2. `tcc_ir_barrel_shift_fusion` declines `INT64` and zero amount for non-`LSL` (`const_sim.c:482-483`); `enc & 31u` bounds `amount` to `0..31` (`const_sim.c:492`).
3. `lcs_scan_body` rejects barrel shifts outside `ADD/SUB/AND/OR/XOR/CMP` or encoding `1..4` (`const_sim.c:994-1007`), and `lcs_exec` calls `lcs_read_src2` in `CMP` (`const_sim.c:758`) and binary ALU ops (`const_sim.c:896`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 11 of 14 lines of lcs_apply_barrel_shift ran; not: 498-501.

**Open.**  None.

## `lcs_read_src2`

- hash: 8905a0a5a0
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Reads `q`'s `src2` operand `op` via `lcs_read_operand` and applies any fused barrel shift on `q` via `lcs_apply_barrel_shift`, returning `1` on success and `0` otherwise.

**Needs.**
1. `op` is the `src2` operand of `q`, and every instruction in `lcs_exec` that can hold a barrel shift on `src2` reads `src2` through `lcs_read_src2`.

**Checked by.**
1. `lcs_exec` calls `lcs_read_src2` with `src2` in `CMP` (`const_sim.c:758`) and ALU binary ops (`const_sim.c:896`), and `lcs_scan_body` rejects barrel shifts on all other opcodes (`const_sim.c:994-1007`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 2 of 2 lines of lcs_read_src2 ran.

**Open.**  None.

## `lcs_skip_nops`

- hash: defaa845b5
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Advances `idx` forward across any `TCCIR_OP_NOP` instructions within `[0, ir->next_instruction_index)` and returns the first non-NOP index (or `idx` / `n` if out of range).

**Needs.**
1. `ir` is non-null with valid `compact_instructions` and `next_instruction_index`.
2. Callers verify the returned index is `< ir->next_instruction_index` (and `>= 0`) before indexing `ir->compact_instructions[result]`.

**Checked by.**
1. Callers pass valid `ir` (`const_sim.c:792,827,1464,1718,1726,1860`).
2. `while (idx >= 0 && idx < n && ...)` prevents out-of-bounds reads (`const_sim.c:519`), and `lcs_fold_region` checks `exit_target < 0 || exit_target >= ir->next_instruction_index` before setting `is_jump_target` (`const_sim.c:1861-1862,1980`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 5 of 5 lines of lcs_skip_nops ran.

**Open.**  None.

## `lcs_evaluate_fp_compare`

- hash: a3069be3e2
- status: draft
- report: lcs-int-compare-after-float-compare-read-as-float.md
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Evaluates an IEEE-754 single- (`is_double == 0`) or double-precision (`is_double != 0`) comparison of bit patterns `b1` and `b2` for condition token `tok`, returning `1` (taken), `0` (not taken), or `-1` (unsupported token).

**Needs.**
1. `st->cmp_is_fp` and `st->cmp_is_double` accurately reflect the most recent flag-setting instruction before `JUMPIF` (an integer `CMP`/`TEST_ZERO` must clear `st->cmp_is_fp`).
2. Host `float`/`double` match target IEEE-754 binary32/binary64 layout and NaN comparison rules (only `TOK_NE` is true when unordered).
3. `tok` is one of `TOK_EQ/NE/LT/GE/LE/GT` (`0x94, 0x95, 0x9c..0x9f`), or `-1` causes the caller to bail.

**Checked by.**
1. NOTHING: `lcs_exec` (`const_sim.c:754-781`) fails to clear `st->cmp_is_fp = 0` in `TCCIR_OP_CMP` and `TCCIR_OP_TEST_ZERO`, so an integer compare after a soft-float compare in the same trip is mis-evaluated by `lcs_evaluate_fp_compare` (`lcs-int-compare-after-float-compare-read-as-float.md`).
2. Target and host both use little-endian IEEE-754 float/double; `unordered = (a != a) || (b != b)` (`const_sim.c:540`).
3. `lcs_evaluate_fp_compare` returns `-1` in `default:` (`const_sim.c:549`), and `lcs_exec` bails when `taken < 0` (`const_sim.c:818-822`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 9 of 15 lines of lcs_evaluate_fp_compare ran; not: 543-549.

**Open.**  `lcs_exec` (`const_sim.c:754-781`) missing `st->cmp_is_fp = 0;` is tracked in `libs/tinycc/docs/bugs/lcs-int-compare-after-float-compare-read-as-float.md`.

## `lcs_any_mem_used_after`

- hash: 40baa0d367
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns `1` if `st->mem` contains any modified slot (`written && known` and differing from `initial_value`) and any instruction at or after `from_idx` is indexed/postinc memory or directly references a `written` slot's stack offset, and `0` otherwise.

**Needs.**
1. `from_idx` is the loop's single exit target, and no control flow at or after `from_idx` jumps backward to instructions `< from_idx`.
2. No instruction at `>= from_idx` accesses a modified stack slot indirectly through a pre-existing pointer `VAR`/`TEMP`, `INLINE_ASM`, or function call (`&slot` taken before `from_idx`).
3. Every `written` slot in `st->mem` whose value changed is still `known` (not clobbered to `known = 0` by an overlapping store).

**Checked by.**
1. `lcs_fold_region` passes `exit_target` (`const_sim.c:1850`); backward jumps from `>= from_idx` to `< from_idx`: NOTHING (though `ssa_opt_loop_const_sim` rejects stack-slot memory in `loop_const_sim.c:79`).
2. `LOAD_INDEXED`/`STORE_INDEXED`/`LOAD_POSTINC`/`STORE_POSTINC` return `1` (`const_sim.c:1401-1403`); direct `STACKOFF` operands match by offset (`const_sim.c:1411-1418`). Indirect dereferences through a pre-loop pointer `VAR`/`TEMP` (`!irop_is_local`): NOTHING.
3. NOTHING (a `written && !known` slot is skipped at `const_sim.c:1386`; `ssa_opt_loop_const_sim` currently rejects stack-slot memory in `loop_const_sim.c:79`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  See `/tmp/pack_reviews/grp_const_sim__lcs_mem_get_18.findings.md`.

## `lcs_var_used_after`

- hash: 9ce1a3604e
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Linearly scans instructions from `from_idx` to `ir->next_instruction_index` and returns `1` if `VAR(var_pos)` is read in `src1` or `src2` before any unconditional non-lvalue redefinition (`!saw_branch`), or `0` otherwise.

**Needs.**
1. `from_idx` is the loop's exit target, and no jump at `>= from_idx` transfers control to an instruction `< from_idx` that reads `VAR(var_pos)`.
2. `VAR(var_pos)` is not read in `dest` (as `STORE` with `dest.is_lval`, `STORE_INDEXED`, or `STORE_POSTINC`), nor in slot 3 (`MLA`/`UMAAL` accumulator), nor through an alias/static chain.
3. No `VAR(var_pos)` redefinition occurs after a conditional/indirect branch (`JUMP`, `JUMPIF`, `IJUMP`, `SWITCH_TABLE`) unless `saw_branch` suppresses killing.

**Checked by.**
1. `lcs_fold_region` passes `exit_target` (`const_sim.c:1872,1880,1919,1933`) and `ssa_opt_loop_const_sim` runs on outermost natural loops (`loop_const_sim.c:87`); backward jumps from `>= from_idx`: NOTHING.
2. NOTHING for `dest` reads (`STORE` lval, `STORE_INDEXED`/`STORE_POSTINC` base, where line `1448` would treat `!dest.is_lval` `STORE_INDEXED` as a killing def) or slot 3 (`MLA` is formed later in `regalloc_entry.c:3425`).
3. `saw_branch` is set on `JUMP`/`JUMPIF`/`IJUMP`/`SWITCH_TABLE` (`const_sim.c:1450-1452`) and gates the kill at `const_sim.c:1446`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 19 of 19 lines of lcs_var_used_after ran.

**Open.**  `lcs_var_used_after` does not inspect `dest` on `STORE`/`STORE_INDEXED`/`STORE_POSTINC` or slot-3 `accum` on `MLA`; see `/tmp/pack_reviews/grp_const_sim__lcs_mem_get_18.findings.md`.

## `lcs_find_single_exit_target`

- hash: de2f63c01a
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Scans `[start_idx, end_idx]` for `JUMP` and `JUMPIF` instructions and returns `1` with their unique NOP-normalized outside exit target in `*out_exit_target`, or `0` if zero or multiple distinct outside targets exist.

**Needs.**
1. `ir` and `out_exit_target` are non-null with `0 <= start_idx <= end_idx < ir->next_instruction_index`.
2. Every exit from `[start_idx, end_idx]` goes through `JUMP` or `JUMPIF` (no `IJUMP`, `SWITCH_TABLE`, `RETURN*`, `TRAP`, `LONGJMP`, `asm goto`), and instruction `end_idx` does not fall through to `end_idx + 1` unless `end_idx` is a `JUMPIF` with `target_in_loop` (whose fall-through is recorded).

**Checked by.**
1. `lcs_fold_region` (`const_sim.c:1710`) passes valid `eff_start, eff_end` and `&exit_target`.
2. `lcs_scan_body` (`const_sim.c:988`) rejects all opcodes outside `lcs_op_supported`; `lcs_cand_span` (`loop_cand.c`) provides natural loop spans ending in the latch branch (for a non-loop-targeting `JUMPIF` or non-branch at `end_idx`, fall-through is not checked by `lcs_find_single_exit_target` itself).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): did not run under default probe flags.

**Open.**  None.

## `lcs_residual_src`

- hash: 2692d0674c
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Constructs and returns an immediate `IROperand` (`F64`, `F32`, `IMM32`, or `I64` in `ir`'s constant pools) encoding `val` for operand type `btype`.

**Needs.**
1. `ir` is non-null with initialized `pool_f64` and `pool_i64` constant pools.
2. For `IROP_BTYPE_FLOAT64` and `IROP_BTYPE_FLOAT32`, `val` holds the raw IEEE-754 bit pattern (low 32 bits for `FLOAT32`).
3. For integer `btype`s (`INT8`, `INT16`, `INT32`, `INT64`), `val` fits `btype` and residual destinations preserve `is_unsigned` for narrow types.

**Checked by.**
1. `lcs_fold_region` passes active `ir` (`const_sim.c:1954,1970`); `tcc_ir_pool_add_f64`/`tcc_ir_pool_add_i64` grow pools as needed (`tccir_operand.c:125-161`).
2. `lcs_eval_softcall` and `lcs_read_operand` store raw IEEE-754 bit patterns for `FLOAT32`/`FLOAT64`.
3. `lcs_fold_region` copies `st.vars[p].is_unsigned` and `ms->is_unsigned` onto the residual destination operand (`const_sim.c:1941,1968`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same): 7 of 8 lines of lcs_residual_src ran; not: 1648.

**Open.**  None.

## `lcs_eval_softcall`

- hash: 3ba18e0490
- status: draft
- report: lcs-eval-softcall-f2uiz-zero-extends.md, lcs-int-compare-after-float-compare-read-as-float.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Evaluates a soft-float or 64-bit AEABI helper (`kind`, `is_double`, `params[0..nparams-1]`) into `*out`/`*out_btype` or updates `st`'s pending FP comparison state, returning 1 on success and 0 to decline.

**Needs.**
1. `nparams` covers the operands read by `kind` (1 for conversions 5-14, 2 for arithmetic 1-4, compares 20-23, and i64 ops 30-33).
2. 64-bit shift count `a1` is `< 64` (unsigned) so host shift is defined and not baked in past C semantics; `a0 >> a1` on negative `int64_t` matches ARM `__aeabi_lasr`.
3. `fdiv`/`ddiv` divisor is not zero (or IEEE semantics match), and `f2iz`/`f2uiz`/`d2iz`/`d2uiz` inputs are within target integer range (UB otherwise).
4. Returned 32-bit `IROP_BTYPE_INT32` results use the same 64-bit sign-extension convention as `lcs_truncate` (`(int64_t)(int32_t)(uint32_t)v`) because `evaluate_compare_condition` compares full `int64_t` values.
5. Setting `st->cmp_is_fp = 1` for kinds 20-23 is cleared by any subsequent integer `CMP`/`TEST_ZERO` before the next `JUMPIF`.
6. Soft-float rounding/comparison semantics (including NaN and `-0.0`) match `__aeabi_*` and `lcs_evaluate_fp_compare`.

**Checked by.**
1. `const_sim.c: lcs_exec` (724, 735-739 via `lcs_classify_softcall`).
2. Line 369 (`if (kind != 33 && ((uint64_t)a1 >= 64)) return 0;`); arithmetic right shift on host is NOTHING in standard C (implementation-defined, matches ARM on GCC/Clang).
3. Lines 403, 416 (`if (b.u == 0) return 0;`); out-of-range float-to-int is UB in C, no guard needed for UB-free input.
4. NOTHING: lines 432 (`f2uiz`) and 458 (`d2uiz`) zero-extend `(int64_t)(uint32_t)v` instead of sign-extending, breaking `==`/`!=`/`<u`/`>=u` in `evaluate_compare_condition` (hit in `out/p01_lcs_f2uiz_cmp.c`, report `lcs-eval-softcall-f2uiz-zero-extends.md`).
5. NOTHING in `lcs_exec`: `CMP` (754-767) and `TEST_ZERO` (769-781) leave `st->cmp_is_fp = 1` (known open report `lcs-int-compare-after-float-compare-read-as-float.md`).
6. Lines 397-467 use IEEE-754 `float`/`double` and `lcs_evaluate_fp_compare` checks `unordered` (`a != a || b != b`).

**Tried.**  `out/p02_lcs_softcall_all.c` (`same`, 60/80 lines), `out/p17_lcs_64bit_and_barrel.c` (`same`, `d2iz`/`d2uiz`/`i2d`/`ui2d` lines 460-467), `out/p01_lcs_f2uiz_cmp.c` (`hit` at `-O2`/`-Os`, `5215` vs `4771`, fixed by `TCC_DISABLE_PASS=ssa:loop_const_sim`).

**Open.**  Lines 369-380 (`__aeabi_llsl`/`llsr`/`lasr`/`lmul`) were not executed by `const_sim` in our tests because 64-bit shifts/muls in the tested loops were not present as softcalls in `lcs_fold_region`.

## `lcs_scan_body`

- hash: abe90a35d0
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans `[start_idx, end_idx]` to reject unsupported opcodes, unmodelled barrel shifts, global/llocal/address-taken-VAR accesses, and non-VAR/TEMP destinations, while computing `max_var`, `max_tmp`, and `written_var_bitmap`.

**Needs.**
1. Every non-NOP opcode in `[start_idx, end_idx]` is handled by `lcs_exec`, and every barrel-shifted op is one `lcs_apply_barrel_shift` models (`ADD`/`SUB`/`AND`/`OR`/`XOR`/`CMP`, shift type 1..4).
2. No operand accesses a `SYMREF` or `LLOCAL`, and any `is_local && !is_lval` source is only on `ASSIGN`/`LOAD`/`LEA`/`ADD`/`SUB` (never on dest).
3. Every `VAR` accessed (directly or via `STORE *(VAR_p)`) is not address-taken (`addrtaken`) and not `_Complex`, so its value cannot be aliased or modified outside `LcsState`.
4. Any non-VAR/non-TEMP dest (e.g. `PARAM` pointer store) is rejected or fails cleanly in `lcs_exec`.
5. Every written `VAR` has its bit recorded in `written_var_bitmap` (`pos < written_var_bitmap_bytes * 8`), and `max_var`/`max_tmp` bound all accessed VAR/TEMP positions.

**Checked by.**
1. Lines 988-990 (`lcs_op_supported`) and 994-1007 (`tcc_ir_barrel_shift_at`).
2. Lines 1017-1020 (dest) and 1063-1072 (src1/src2).
3. Lines 1035, 1082 (`li && (li->addrtaken || li->is_complex)`), EXCEPT line 1032 skips this check when `store_through_vreg` is 1 (`STORE` via non-local vreg dest): NOTHING stops `STORE *(VAR_p)` on an address-taken pointer `p` whose `src` wasn't loaded via a separate `ASSIGN` (when `p` is loaded via `ASSIGN T <- Vp`, line 1082 catches `Vp` on the `ASSIGN`).
4. NOTHING on line 1045: `else if (!store_through_vreg) return 0;` leaves `STORE *(PARAM_p)` accepted by `lcs_scan_body` (against its comment on line 1047), though `lcs_exec:625` bails when `slot == NULL`.
5. Lines 1031, 1037-1038, 1043, 1080, 1090; `const_sim.c: lcs_fold_region` (1733-1755) sizes `written_bitmap` from `outer_max_var`.

**Tried.**  `out/p02_lcs_softcall_all.c` (`same`), `out/p03_lcs_scan_store_addrtaken_ptr.c` (`same`: frontend emitted `T3 <-- V2 [ASSIGN]` before `STORE`, caught by line 1082), `out/p04_lcs_scan_coverage.c` (`same`), `out/p17_lcs_64bit_and_barrel.c` (`same`, 59/74 lines including barrel shifts), `out/p20_relayout_end_label.c` with `TCC_DISABLE_PASS=loop_relayout` (`same`).

**Open.**  Pre-loop entry state soundness (`lcs_init_var_state`) has open reports `lcs-entry-state-ignores-switch-and-asm-goto-edges.md`, `lcs-preloop-store-to-var-keeps-old-constant.md`, `lcs-preloop-store-through-pointer-sets-pointer-slot.md`, and `lcs-entry-state-ignores-cycle-around-loop.md`.
