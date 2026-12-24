# source/ir/regalloc.c

## `ra_build_intervals`

- hash: d1fdd99cd1
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03; refreshed 2026-12-18
- kind: fact

**Says.**  Builds one linear live interval [start,end] per used VAR/TEMP/PARAM vreg (plus use weight, call/switch/asm crossing flags, caller-save eligibility, precolor and hint) for the linear-scan allocator.

**Needs.**
1. Every point where a vreg's value is live lies inside [start,end]: use-before-def gives start 0, back edges and forward-out/back-in paths are covered.
2. A STORE-class op counts as a whole def (start = here) only when the old value is really dead: promoted non-addrtaken VAR read elsewhere, or full-width TEMP in-place write.
3. A FUNCPARAMVAL source stays live to the call that consumes it, pairing by call id nearest after (also with nested calls and id wrap).
4. param_extended (value dies at the call, may sit in a caller-saved reg) is set only when the value really is consumed there.
5. crosses_call / crosses_real_call / switch / asm crossing: any call, dispatch or asm strictly inside the live range (end inclusive for switch/asm) is seen, including the xstart adjustment for live-in values and PARAMs at instruction 0.
6. An addrtaken VAR's interval lasts as long as any pointer derived from its address (stack-slot reuse is only correct then).
7. A local captured by a nested function lives the whole function.
8. cs_ok / caller_save: every instruction between def and last use that clobbers r0-r3/r12 outside the call lowering is counted as bad or costed.
9. PARAM precolor: only a param that really arrives in that register and does not cross a call.
10. Counters (use weight, cost) saturate, never wrap.

**Checked by.**
1. 338-454 (scan, use-before-def start 0 at 354/365/377); 974-1001 (back edges incl. IJUMP, asm goto, switch); 1010-1012 widen by liveness (other function, not reviewed here). Phi code 486-535 only matters if ssa->block_phis is non-empty; regalloc_phi.c clears it before this call, so those lines did not run in any test.
2. 407-441 (conditions a-d for VAR; btype list for TEMP); the same rule is mirrored in regalloc_phi.c: ra_co_ops.
3. 600-671 (backward sweep for the nearest CALL of the same cid, then end extended at 639).
4. 653 (ends == cidx at that moment, eligible). The bit stays set when a later PARAM pushes end further; harmless because the range then strictly spans the earlier call (1146).
5. 1144-1158 (prefixes from regalloc.c helpers; noreturn calls subtracted), 1192-1199.
6. NOTHING complete. 760-791 follows only ASSIGN/LEA/ADD/SUB, and one root per vreg (740: a vreg ASSIGNed from &a on one path and &b on another keeps the first root). XOR/MUL/shift/CVT of an address do not propagate. 800-824 covers the escapes through call argument, STORE and RETURNVALUE.
7. 704-719 (only under nb_nested_funcs; never ran: clang rejects nested functions).
8. 1031-1057, 1164-1183. BLOCK_COPY below TCCIR_BLOCK_COPY_MEMCPY_MIN_BYTES is assumed not to clobber r0-r3 (1052): NOTHING but tried (c1.c).
9. 1207-1228 (crosses_call test, incoming_reg0 >= 0, pos < param_regs). pos is the vreg position, not the register index; correct only while incoming_reg0 is -1 for stack params.
10. 356, 367, 379, 449 (guarded by 65535 - w), 1042-1043, 1180.

**Tried.**
6 (multi-root, 740): out/t1.c, two shapes (c ? &a : &b, if/else), then a later addrtaken scalar. same. No effect seen because I could not get two addrtaken scalar VARs to share a slot at all (e3-like tests, -O1/-O2/-Os: distinct slots every time), so slot reuse seems to be inactive or not visible in the generated frame.
6 (non-propagating ops): out/t2.c, `(uintptr_t)&a ^ k`, `* k` with inverse, then a later addrtaken scalar. same (same reason as above).
2: out/g1.c (struct, bitfield, union, byte array in loops with calls); same, but 410-415 and 431-440 never ran, so the STORE-as-def promotion was not exercised.
3, 4: out/f1.c (args in loops, do-while, goto, x = f(x, x), diamonds), out/a1.c (64-bit pairs, nested calls, indirect call). same.
4 (function pointer both target and argument): out/t3.c, a1.c ind(). same.
5, 8: out/c1.c, 16 shapes of 6 live ints across soft double/float, 64-bit div, conversions, struct copies 12..200 bytes, memset, VLA, sqrt, shifts. same. 1052-1053 (large BLOCK_COPY marked bad) never ran.
5 (switch dispatch, asm): out/a2.c, b2.c (dense 13-case switch with back edges: SWITCH_TABLE reached lines 987-993 only partly), h1.c (asm goto back edges). same.
1: out/b1.c (loops, irreducible goto, computed goto), d1.c (setjmp), d2.c (va_arg, narrow, pointer IV). same.

**Open.**  Weak: 6 and 7 have no line and no hit. Lines never run in any test: 410-415, 431-440, 469-470, 490-530 (dead after pre-RA phi resolution), 544-550, 705-719 (nested functions), 762-767 and 783-787 (taint from a STACKOFF source, and its extension), 808, 814, 817-823 (RETURNVALUE/STORE/call-argument escape reached only partly), 1126-1128 (static chain), 1155, 1214-1226 (hard-float and x86 param precolor; this target is soft-float in the judge), 1051-1053. Not reviewed: the x86_64 derefd block (1068-1086), and ra_widen_intervals_by_liveness, which closes many holes of the linear rules. Whether addrtaken slot sharing is live at all (regalloc_scan.c 1716) is open; if it is, the one-root rule at 740 and the non-propagating ops are real holes, if not, pass 1/2 are only defensive.

## `ra_reg_has_other_holder`

- hash: 4c348508cc
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if any active interval other than `skip` holds hardware register `hr`, 0 otherwise.

**Needs.**
1. The `active` array must contain every interval currently assigned to `hr`.

**Checked by.**
1. `source/ir/regalloc_scan.c: ra_linear_scan` maintains and passes the active list.

**Tried.** 14 programs ran 7–8 of 10 lines (the `hr<0` early return at line 39 and the positive-match return at lines 45–46 were not reached); all verdicts "same."

**Open.** The positive-match path and the `hr<0` guard were not exercised by any program; the reviewer notes no program targeted allocator shared-holder state directly.

## `ir_op_is_implicit_call_ra`

- hash: fd10e04016
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the given FP opcode would be lowered to a helper call clobbering caller-saved registers, given the FPU configuration.

**Needs.**
1. `architecture_config.fpu` must be non-null for the function to reach its switch body.
2. The `has_*` bits must accurately reflect what the backend lowers natively versus via helper call for the actual operand width.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.** 16 programs entered the function (5 of 15 lines ran; lines 59–69 never ran because `fpu` was null); all verdicts "same."

**Open.** The switch body was never reached because no program exercised a configuration with an FPU config present; the reviewer identifies the known `irexec` `__emulm` report under plain configure as the concrete trigger but it was not reproduced.

## `ra_build_call_prefix`

- hash: cc079c5735
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a prefix-sum array counting call-like operations (real calls, implicit FP helper calls, BUILTIN_APPLY, large BLOCK_COPY) at each IR position.

**Needs.**
1. `ir->next_instruction_index` must equal the number of valid `compact_instructions` entries.
2. `ir_op_is_implicit_call_ra` must correctly classify FP ops as clobbering or not for the active configuration.
3. `TCCIR_BLOCK_COPY_MEMCPY_MIN_BYTES` must match the backend's threshold for lowering to memcpy.

**Checked by.**
1. `source/ir/regalloc.c: ra_build_intervals` passes the IR state.
2. NOTHING.
3. `source/backend/arch/arm/thumb/arm-thumb-call.c` uses the same threshold constant.

**Tried.** 16 programs ran 13 of 17 lines (the `n<=0` return at line 77 and the BLOCK_COPY path at lines 89–91 were not reached); all verdicts "same."

**Open.** The implicit FP call classification path was never reached because `ir_op_is_implicit_call_ra` always returned 0 (no FPU config). The BLOCK_COPY large-copy path was not exercised.

## `ra_build_real_call_prefix`

- hash: 0943d6b398
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a prefix-sum array counting only real clobbering calls (user calls, BUILTIN_APPLY, large BLOCK_COPY), excluding implicit FP helper calls.

**Needs.**
1. `ir->next_instruction_index` must equal the number of valid `compact_instructions` entries.
2. The excluded FP ops must truly not clobber the register class protected by `crosses_real_call` in the active configuration.

**Checked by.**
1. `source/ir/regalloc.c: ra_build_intervals` passes the IR state.
2. NOTHING.

**Tried.** 16 programs ran 12 of 16 lines (the `n<=0` return at line 107 and the BLOCK_COPY path at lines 116–118 were not reached); all verdicts "same."

**Open.** The correctness of excluding FP ops depends on the backend not clobbering for those ops, which was not tested; the reviewer identifies Path 9 as the target shape but no program produced it.

## `ra_build_noreturn_call_prefix`

- hash: d7efdee6f6
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a prefix-sum array counting calls to provably noreturn callees, or NULL when none exist.

**Needs.**
1. `tcc_ir_cfg_instr_ends_flow` must correctly identify noreturn callees.
2. `tcc_ir_call_clobbers_nothing` must correctly identify non-clobbering calls to exclude them.

**Checked by.**
1. `source/ir/cfg.c: tcc_ir_cfg_instr_ends_flow` implements the check.
2. `source/ir/tccir_operand.c: tcc_ir_call_clobbers_nothing` implements the check.

**Tried.** 16 programs ran 10–14 of 14 lines; all verdicts "same." Program r2_6 ran all 14 lines including the lazy-allocation path.

**Open.** No program demonstrated a case where a noreturn call's exclusion from `ra_has_call_in_range` changed observable output.

## `ra_has_call_in_range`

- hash: b854edb8e8
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the prefix sums indicate a net clobbering call between positions start+1 and end (after subtracting noreturn calls).

**Needs.**
1. `prefix` and `noret_prefix` must be valid arrays of length > end.
2. The caller must pass correct interval bounds.

**Checked by.**
1. `source/ir/regalloc.c: ra_build_intervals` builds the prefixes and passes interval bounds.
2. `source/ir/regalloc.c: ra_build_intervals` passes interval bounds.

**Tried.** 16 programs ran 9–10 of 11 lines (the null-prefix guard at line 152 and the noreturn subtraction at line 159 were not reached); all verdicts "same."

**Open.** The null-prefix guard and the noreturn subtraction path were not exercised.

## `ra_build_switch_prefix`

- hash: d842a57873
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a prefix-sum array counting SWITCH_TABLE/SWITCH_LOAD dispatches, or NULL if none exist.

**Needs.**
1. `ir->next_instruction_index` must equal the number of valid `compact_instructions` entries.

**Checked by.**
1. `source/ir/regalloc.c: ra_build_intervals` passes the IR state.

**Tried.** Programs r2_1, r2_2, r1_5 ran all 15 lines; others ran 8 of 15 (not the allocation and fill loop); all verdicts "same."

**Open.** Nothing.

## `ra_has_switch_in_range`

- hash: 9f57daecdd
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if a switch dispatch exists at any position k with start < k <= end (inclusive end).

**Needs.**
1. `prefix` must be a valid prefix array covering positions up to end+1.
2. The caller must pass correct interval bounds with inclusive-end semantics.

**Checked by.**
1. `source/ir/regalloc.c: ra_build_intervals` builds the prefix and passes interval bounds.
2. `source/ir/regalloc.c: ra_build_intervals` passes interval bounds.

**Tried.** Programs r2_1, r2_2, r1_5, r2_5, r1_7 ran all 7 lines; others ran 3 of 7; all verdicts "same."

**Open.** Nothing.

## `ra_build_asm_prefix`

- hash: d3d4015c3c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a prefix-sum array counting INLINE_ASM statements, or NULL if none exist.

**Needs.**
1. `ir->next_instruction_index` must equal the number of valid `compact_instructions` entries.

**Checked by.**
1. `source/ir/regalloc.c: ra_build_intervals` passes the IR state.

**Tried.** Programs r2_5, r1_7 ran all 12 lines; others ran 7 of 12 (not the allocation and fill loop); all verdicts "same."

**Open.** Nothing.

## `ra_vreg_type_char`

- hash: 27ec0bd12c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns a single-character string identifying the vreg type ("V", "T", "P", or "?").

**Needs.**
(none)

**Checked by.**
(none)

**Tried.** No program ran this function.

**Open.** Not exercised by any program.

## `ra_build_phi_hints`

- hash: 50f522e760
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For each phi whose dest and operand have intervals of the same reg_type, it sets `hint_vreg` of each to the other's vreg when not yet set; it writes nothing else.

**Needs.**
1. The (type, position) -> table index is injective: every position < max_vreg_pos, type in 0..3 (negative vregs are skipped first).
2. Each hint is a vreg whose interval exists with the same reg_type (so the scan's hinted register is of the right class).
3. A hint is only a preference: the consumer must re-check that the partner's register is free and legal for the hinted interval.
4. The hint never overrides an earlier hint (`hint_vreg < 0` test).
5. The table is freed and sized for 4*max_vreg_pos (no overflow, early return leaks nothing).

**Checked by.**
1. regalloc.c:250-252 (max_vreg_pos is the max of locals, temps, params); regalloc.c:1297/1307/1318 bounds tests would only drop a hint, not fix aliasing. No line proves position < max for phi vregs created by SSA.
2. regalloc.c:1310,1321 (interval exists), 1323 (same reg_type).
3. regalloc_scan.c:2441-2475 (hr_free or boundary check, callee-saved check, other-holder check); not this function.
4. regalloc.c:1325,1327.
5. regalloc.c:1288,1333; early return at 1284 is before the malloc.

**Tried.**
- out/phi1.c, out/phi2.c: loop-carried swaps and rotations over int, long long, float at -O0..-O2; judge "same", but the phi loop (1303-1328) never ran in either.

**Open.**  The phi loop never ran: the caller comment (regalloc_entry.c:3561-3563) says block_phis is empty after pre-RA phi resolution, and the line counts agree. Effectively dead code, so nothing here can miscompile today; "weak: the code hardly ran". I did not look for a program that reaches 1303-1328. Condition 1 for SSA-created phi vregs is unverified. Condition 3 lives in regalloc_scan.c, not reviewed. I did not read the earlier card.

## `ra_build_load_param_hints`

- hash: a6d679af3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For each non-lval LOAD of an INT32 PARAM into an INT32 non-PARAM vreg of the same register class, sets `hint_vreg` on both intervals (if still unset) to the other vreg; it rewrites nothing else.

**Needs.**
1. The function only writes `hint_vreg`; a hint must be advisory: the scan has to validate it (partner expired, register free, same class, not clobbering an alive_share borrower, callee-saved if the interval crosses a call).
2. The table index `type*max_vreg_pos+position` is unique per vreg (position < max_vreg_pos for every type), otherwise two vregs share a slot and hints point at the wrong partner.
3. Only full-word copies are hinted (no sub-word narrowing, no INT64 pair, no FP): the btype gates.
4. Source is a plain PARAM, not an lval (not a memory load).
5. A hint on a PARAM whose value is later changed (address-taken, reassigned, loaded twice) does not make the dest share a register while the PARAM value is still read: needs the scan's liveness test (partner->end == cur->start or hr free).
6. hint_vreg is not overwritten when already set by an earlier hint builder (first one wins).
7. table_size and the malloc/free are balanced; early return when max_vreg_pos <= 0 skips both.

**Checked by.**
1. regalloc_scan.c:2448-2490 (hr_free or boundary, ra_reg_has_other_holder, crosses_call check), 2513-2560 (loop-phi variant with ra_safe_*); read, not independently proven.
2. NOTHING (the bounds checks at 1432, 1456, 1457 only stop out-of-range indices; an in-range alias of another type is not excluded here).
3. lines 1450-1453.
4. lines 1441, 1446-1447.
5. regalloc_scan.c:2460-2466 (partner->end == cur->start), not this function.
6. lines 1462, 1464.
7. lines 1420, 1422-1425, 1468.

**Tried.**
- 4 INT32 param to local copies, loops, rotating params (out/a1.c f1, f5; out/b2.c f4): same.
- Address-taken params, written through a pointer or by a call (out/a1.c f2, f3; out/b2.c f1): same.
- Params live across calls, 7 params with stack args, many locals (out/a2.c f1, f3; out/b1.c f3, f5): same.
- Sub-word, float, INT64, struct, varargs params (out/b1.c f1, f2, f4; out/a2.c f4; out/b2.c v): same.
- Param swaps and conditional reassign (out/a1.c f5, out/a2.c f5, out/b2.c f2, f3, out/b1.c f7): same.

**Open.**  Weak: 4 programs only, all "same" with 38 of 38 lines of the function run. Condition 2 (aliasing of vreg table slots when a position reaches max_vreg_pos) was not attacked: needs a function with a very large vreg count of one type. Whether hint_vreg of a PARAM interval is consumed by the scan was not traced.

## `ra_build_bfi_hints`

- hash: 550294ef84
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  For every BFI whose dest and host-word (src1) intervals have the same reg type, sets dest's `hint_vreg` to the word's vreg unless already hinted; writes nothing else.

**Needs.**
1. The vreg -> interval table index is in range and unique: position < max_vreg_pos for every vreg, type < 4.
2. Every interval is found for its vreg (a missing one skips, never crashes); table is freed.
3. Only same-reg-type pairs are hinted (an INT dest never hinted to a float/pair vreg).
4. An existing hint is not overwritten.
5. The hint is only advice: the scan takes the partner's register only if it is free or partner->end == cur->start with no other holder, so a wrong hint never gives two live values one register.
6. Hinting a dest toward a word that is still live after the BFI (the claimed "last use" is false) cannot clobber the word.

**Checked by.**
1. regalloc.c:250-252 (max_vreg_pos is max of local/temp/param counts) plus 1497/1510-1511 range checks
2. regalloc.c:1514 (skip on -1), 1520 (free)
3. regalloc.c:1515
4. regalloc.c:1516
5. regalloc_scan.c: allocation loop, boundary test at ~2457-2466 (partner->end == cur->start, ra_reg_has_other_holder); not in this function
6. NOTHING in this function (the comment's "only other use was NOP'd" is a claim); regalloc_scan.c requires hr free or partner->end == cur->start, which covers it by reading, not by a BFI-specific test

**Tried.**
- out/b1.c: bitfield stores into a struct aliased with a word, in straight line, in a loop, with the word used after the insert: same, 28/28 lines ran
- out/b2.c: struct by value, array of words in a loop, double insert, insert on one arm of an if: same
- out/b3.c: high register pressure, dest source equal to word and value, insert into the value operand, loop-carried insert, 64-bit word, float neighbour: same

**Open.**  Only 3 programs; I did not check whether a BFI whose host word is also its value operand (src2) can get the same register on the emitter side, and did not read the emitter's BFI mov-skip. Duplicate intervals for one vreg (after splits) keep the last one in the table; not tried. The function is a pure hint builder: weak evidence that the code hardly decides anything, risk lies in regalloc_scan.c.

## `ra_pack64_return_hint`

- hash: a27b926eaa
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Sets `pref_reg` on the source halves of a PACK64 immediately followed by RETURNVALUE, preferring r0 for the low half and r1 for the high half.

**Needs.**
1. The PACK64 destination must be immediately followed by RETURNVALUE (after NOPs).
2. Each half source must be a register-resident value (not lval, not 64-bit, not PARAM).
3. Each half source must not be address-taken, volatile, or already pref-colored.

**Checked by.**
1. Lines 1632–1634 skip NOPs and check the next op is RETURNVALUE.
2. Lines 1644–1647 check `src.is_lval`, `src.tag`, `irop_is_64bit`, and PARAM type.
3. NOTHING.

**Tried.** Programs r2_3 (20/27) and r2_2 (22/27) ran partial coverage; all verdicts "same."

**Open.** The full PACK64→RETURNVALUE pattern was not produced by any program; the address-taken half-source condition was not exercised.

## `ra_build_outgoing_param_hints`

- hash: d56e20159b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Sets `pref_reg` (a soft hint) to r<idx> on int TEMP/VAR intervals that feed a FUNCPARAMVAL with idx<4, and to r0/r1 on the two halves of a PACK64 that is directly returned.

**Needs.**
1. The hint is only a preference: the allocator must still check interference before honouring it (not enforced in this function).
2. Only 32-bit sources get a hint (64-bit args take a register pair).
3. An lval source is hinted only when the VAR is a plain register candidate (not addrtaken, not volatile, not lvalue-typed).
4. param_idx is the real AAPCS register slot (after 64-bit args shift it), and < 4.
5. vreg_to_iv indexing stays in range and maps to the right interval (type * max_vreg_pos + position).
6. An interval that has a precolor, crosses a call, or already has a pref is not overwritten.
7. PACK64 hint: the dest of PACK64 is the very value RETURNVALUE returns, nothing sits between, both halves are non-lval 32-bit vregs.
8. A vreg_to_iv entry written by a later interval does not replace the entry for an earlier interval of the same vreg.

**Checked by.**
1. NOTHING here. It is up to ra_linear_scan's pref-reg path (not read).
2. 1690 (btype test), 1644 (irop_is_64bit)
3. 1703-1706
4. 1710-1711 (idx comes from the FUNCPARAMVAL src2; not checked here)
5. 1669-1675, 1713-1716, 1650
6. 1720-1722, 1653
7. 1632-1640, 1644
8. NOTHING: the last interval wins at 1675. Does one vreg have several intervals?

**Tried.**
- 1: a1.c, a2.c, b2.c: f(b+e, a+e, ...), swaps in a loop, args in reverse order, nested calls, a diamond that sets x. All same.
- 3: b1.c: an addr-taken VAR (bump(&x)), a volatile VAR, a VAR in a loop. All same.
- 4: a1.c k(): long long first param shifts the later params. Same.
- 7: c1.c, b1.c: PACK64 shapes (shift+or, swapped halves, repeated half, calls for halves), 8-byte struct return. Same.
- 8: not tried separately.

**Open.**  Weak: the code ran in the judge, but only 7 programs. Line 1682 (PACK64 call) ran in a2.c and c1.c (judge), not in a1/b1/b2; all same, but which shapes reached the PACK64 hint (1624-1657) was not traced. Line 1724 did not run in b2.c. Not read: ra_linear_scan's handling of pref_reg, which is where the risk lies. Only the hint-setting function was reviewed.

## `ra_build_two_address_hints`

- hash: 5e18c1ed19
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  On x86_64 at -O1 and up, gives the destination interval of a two-address op (ADD/AND/OR/XOR/MUL, SUB/shifts/UBFX/SBFX/FADD..FDIV) a soft register hint toward the first operand (or the second for a commutative op) whose interval ends at that instruction and has the same register class.

**Needs.**
1. Every table index (vreg type * max_vreg_pos + position) is inside the 4 * max_vreg_pos table before it is read or written.
2. A hint names a vreg of the same register class as the destination.
3. Immediates, lvalue operands and an lvalue destination give no hint.
4. An existing hint is not overwritten.
5. The hinted operand really dies at this instruction (interval end in the same numbering as the instruction index i).
6. A hint is only a preference: the scan takes the register only if it is free (no correctness depends on it).

**Checked by.**
1. 1543, 1580, 1593.
2. 1596 (reg_type).
3. 1577, 1590.
4. 1583.
5. 1596 (`siv->end == i`): relies on intervals being numbered by compact instruction index (regalloc_entry.c builds them so; not re-read).
6. caller/scan: the hint is consulted by the linear scan (regalloc.c, not read here); the function's comment claims soft.

**Tried.**
- out/t1.c: int (add/sub/mul/shift/xor/or/and), double (fadd/fsub/fmul/fdiv), long long and bit-field extracts in noinline functions, judged on x86_64: same, 38 of 41 lines (not 1578, 1581, 1594).

**Open.**  Weak: one program (written in verification; the Sonnet session never started: spend limit). The scan's use of hint_vreg (6) and the interval numbering (5) were not read. Two-address hint quality (a perf matter) not measured.

## `ra_build_assign_hints`

- hash: b8fb24a644
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Advisory coalescing hint builder: scans `TCCIR_OP_ASSIGN` instructions between same-class, non-lval, equal-width vregs and sets `hint_vreg` on intervals whose hint is unset.

**Needs.**  None beyond the types for soundness (callers in `regalloc_scan.c` verify register availability, boundary/phi safety, `crosses_call`, and `reg_type` before honoring `hint_vreg`), while lines 1377, 1385, and 1393 filter out deref `ASSIGN`s, i32/i64 width-mismatched `ASSIGN`s, and cross-class `ASSIGN`s.

**Checked by.**  `regalloc.c`: 1342-1402; `regalloc_scan.c`: 1800-1836, 2477-2583.

**Tried.**  Ran 34/34 lines in `out/p02_alive_exit_phi.c`, `out/p04_exit_phi_param.c`, `out/p07_ke_ops.c`, and 22 other `same`-judged programs.

**Open.**  Nothing.
