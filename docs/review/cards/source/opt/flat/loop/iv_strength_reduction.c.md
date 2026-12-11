# source/opt/flat/loop/iv_strength_reduction.c

## `try_eliminate_iv_counter`

- hash: 85bf0f7f58
- status: draft
- report: ivsr-register-limit-early-exit.md
- by: Claude Opus 5.5, 2026-12-02
- kind: rewrites

**Says.**  The loop's limit test on the counter may become a test of the derived pointer against `base + limit * size`.

**Needs.**

1. The counter has no other reader.
2. For every trip that is started, counter < limit if and only if pointer < end, as unsigned addresses.
3. 2 needs: `base + limit * size` does not wrap.
4. The zero-trip test stays on the counter's type.

**Checked by.**

1. `other_uses`.
2. `signed_to_unsigned_cond` and 3.
3. register limit: the comment says the body reads base[i] for every i below it; with a second exit that is false, and NOTHING tests for one. Constant limit: `limit_val * element_size` in int: not examined.
4. `guard_cond`.

**Open.**  The constant limit and the lines outside this rule.

## `iv_strength_reduction_core`

- hash: 4672731a95
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For one loop (the SSA wrapper passes exactly one, depth 1, body = contiguous [start,end]) it finds induction variables and derived address computations, rewrites ONE derived IV per call into a walked pointer (init in the preheader, `ptr += stride` after the IV update), lets same-base members read through that pointer at an immediate offset, and then tries to replace the loop's counter compare by a pointer compare. Returns the number of changes.

**Needs.**
1. The loop has a preheader that every entry to the loop passes through, and the pointer init placed at preheader+1 runs once per entry.
2. The base of the derived address is invariant in the loop (vreg not redefined, memory not written, not volatile).
3. The pointer starts at the right element: init_val*elem + origin (+ one stride when the use reads the IV after its update); a duplicate (share_with) must agree on use_after_def with its primary.
4. A member of a group is rewritten only if it runs in the same iteration state as the primary: before the stride bump and with the same use_after_def.
5. Member offset relative to the pointer origin is non-negative and fits the immediate (0..4095), and the member's `iv +/- k` temp has no other reader before it is NOPed.
6. After one transform, every stored index (remaining DIVs, IVs, loop bounds, body_instrs) is shifted by exactly the inserted instructions (init, postnop, stride at its real position).
7. Only one DIV is transformed per call; the next call re-detects with exact indices.
8. IV elimination (try_eliminate_iv_counter) is tried only for a fully transformed DIV (changes==3) with a pointer vreg; element_size = stride/step is exact.
9. The skip-if-inside-a-child-loop guard sees all loops of the function.

**Checked by.**
1. 1249 (preheader_idx >= 0). Entry through switch / asm goto is NOT checked: known bug iv-init-ignores-switch-and-asm-goto-entry.
2. iv_strength_reduction.c: transform_derived_iv (sr_memory_base_invariant, base-def-before scan, redefinition scan in loop); iv_analysis.c: find_derived_ivs (base redefined scan, ~line 1250).
3. 1289 (use_after_def computed from sr_use_follows_iv_update) and 1305 (dedup requires equal use_after_def); transform_derived_iv recomputes it.
4. 1305 for the flag; 1468 (`use_idx >= stride_pos` skip). That is LINEAR order only, not execution order: partly doubtful, see Open.
5. 1471 (rel range); iv_analysis.c ~line 810 (affine temp must be TEMP, single use, an indexed access index).
6. ivsr_apply_shift (1225) plus 1411-1446, and transform_derived_iv reporting sr_stride_pos.
7. 1494 (`goto try_elim` after the first change).
8. 1513 (div_changes == 3, ptr vreg >= 0). The division at 1516 is guarded only by DIV construction (stride is iv step times element size).
9. NOTHING in the SSA path: ssa/loop/iv_strength_reduction.c:45 passes `one` with a single loop, so the loop at 1259-1270 only ever sees the loop itself and never fires (dead guard). The transform inside a child loop of the SAME loop is by design (outer loop case); the inserted init lands at preheader+1, before the child loop, so this looks harmless.

**Tried.**
- 9: nested loops, outer IV used inside the inner loop and inner loop IV with outer-iv base (b3.c, e3.c, a1.c): same.
- 1, 3, 4: do-while / continue / break / goto out / i++ before a[i-1] / pointer-form uses with calls (a2.c, d1.c, d2.c, e2.c, e3.c): same.
- 4, 5: sliding windows a[i-1], a[i], a[i+1], a[i+3], stores to members, descending loops, negative init, step 2/3, struct elements, char/short/long long elements (b1.c, b2.c, c4.c, d4.c, e2.c): same.
- 2: base changed in the loop (pointer advanced, pointer stored through, conditional re-pointing, write through aliasing pointer) (d3.c, c3.c, a4.c): same.
- 3: temp `iv+k` computed before the IV update and read after it: shape cannot occur, since a named local is a V vreg (not TEMP) and a TEMP needs a single use in the next indexed access (f1.c, f3.c: loop not recognised, "missed").

**Open.**
- Weak: most probes ran 90-118 of 140 lines; the group-member rewrite lines 1464-1478 (store members, multiple members) only partly ran, and the elimination block 1519/1523 (non-stack base) never ran.
- Narrow IVs (unsigned char / short wrapping, c1.c), non-rotated while loops with the update in the middle (c2.c, c5.c, f1.c, f2.c) were "missed": no IV found, nothing proven.
- Condition 4: member use linearly before stride_pos but executed after the bump (latch laid out ahead of the body) was not constructed.
- try_eliminate_iv_counter and find_derived_ivs / find_induction_vars_ex were not reviewed beyond what the conditions above touch; lines 688-1222 of iv_strength_reduction.c not reviewed.

## `transform_derived_iv`

- hash: 3bec266b3a
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  For one derived induction variable (an address base + iv*stride read by an ADD/MLA/LOAD_INDEXED/STORE_INDEXED), it inserts `ptr = base [+ init_offset]` after the preheader, rewrites the use to read `ptr` (ASSIGN/LOAD/STORE, or ADD ptr,rel for group members), NOPs the SHL and the `iv +/- k`, and inserts `ptr += stride` after the IV update (or after the last use of the address when the use follows the update). Returns 0 (nothing), 1/2 (partial), 3 (full).

**Needs.**
1. The base has the same value on every iteration (vreg not redefined in the loop, memory base not written, not volatile).
2. The base is defined before the insertion point and the insertion point is on the way into the loop (preheader dominates the header; no other entry).
3. The derived address does not escape as a value (store, call argument, second index), so replacing its computation by a walked pointer stays unobservable.
4. The first ptr value equals the address of the first access: init_val*element_size + origin (+ stride when the use reads the IV after its update in the same iteration).
5. use_after_def decides placement of the stride and the start offset consistently, and reflects real execution order, not linear order.
6. element_size = stride/step is exact (stride a multiple of step) and init_offset does not overflow.
7. Inserting ASSIGN/ADD at preheader+1 does not split a CMP/JUMPIF pair.
8. ptr += stride lands after every read of the address temp (copy-prop/coalescing may merge ptr with the temp), also in blocks reached after a jump or call.
9. Index bookkeeping after the three insertions (init 1-2, post-NOP 1, stride) is right: use_idx, shl_idx, off_idx, iv def_idx; the NOPed `iv +/- k` is not read by anything else.
10. Group members: rel = offset - origin is non-negative and fits the immediate form.
11. Loop body parts outside [start_idx, end_idx] (body_instrs) are also looked at for redefinition of the base and for escapes.

**Checked by.**
1. 270-274 sr_memory_base_invariant (memory bases, scans body_instrs too, line 212-217); 385-399 vreg redefinition for non-PARAM bases; for a PARAM base only the caller, iv_analysis.c:1245-1270 for the INDEXED shape (other DIV shapes at iv_analysis.c 857-1005 and 1387 not read).
2. 355-382 requires a def before insert_pos in linear order only; no dominance check here (caller: iv_analysis loop discovery, not reviewed). Entry-point condition: NOTHING in this function.
3. 276-325 sr_div_value_stays_in_regs.
4. 411-412 and 251 (use_after_def); stride/step relation from the caller's DerivedIV.
5. 232-244 sr_use_follows_iv_update: jump, call or jump target between update and use gives 0.
6. NOTHING (411 divides without checking the remainder; 412 multiplies in int).
7. 339-349.
8. 530-593 for temps: scan stops at the first JUMP/JUMPIF/call, so uses after a branch rely on `T = ptr` staying a real copy; not enforced here. Partly NOTHING.
9. 440-446, 503-504, 519-520, 540; the shl_idx shift ignores the post-NOP (fine only while SHL precedes use). The "no other reader of the `iv+/-k`" is not checked at 525-527 (only the op kind is); caller's eliminability gate (iv_ctr_eliminable_list) is the guard.
10. 453 rel computed; no sign or range test in this function (caller limits byte_offset to +-4095 at iv_analysis.c ~1280). Sign: NOTHING here.
11. Base redefinition scan at 385 and caller 1215 cover start_idx..end_idx only: NOTHING for body_instrs (the memory scan and the escape scan do include them).

**Tried.**  (2 temp-base before the loop) nothing tried beyond the shapes below; the pass never reached the entry-point case.
- 6: loops with step 2/3, char/short/int, negative step and unsigned counters (a2, e1, h2): no difference, none reached a non-exact division.
- 8: `i++; a[i] += ext(i)`, `*p += c; if(..) *p *= 3`, a[i] with a call or branch in between (d1, d2, b2, i1): same, but use_after_def with a branch/call never ran lines 535-592 in those; only a1/c3 shapes (a[i] and a[i-1] after `i++` in a do-while) reached it and were right.
- 1: PARAM and local pointer base modified in the loop (`a+=2`, `a=b`, `q=b` under i==3), global and struct-member bases, address-taken local base written through a pointer or a call, volatile base (f1, f2, b1, g1, g2): same or stopped by guards at 273 / caller.
- 5/9: groups with origin below and above the primary, mixed offsets, nested loop with a[i*m+j], two arrays sharing `j=i+2` (e1, e2, h1, h3): same or refused by the escape scan.
- 3: not rejecting the common load/store address; tried the temp passed to a call in i1: same.

**Open.**  Weak: the T-form with use_after_def (lines 535-592) is only reached for LOAD_INDEXED shapes; no program reached the branch/call-parameter parts (552-588) and 600 and 436 (partial-failure returns) never ran. Not reviewed: how the caller applies the returned shifts (APPLY_SHIFT) and the preheader/dominance guarantees. Many shapes (b2, f1, h1, h4, h5, a4, b3) came back "missed": the pass refused earlier (escape scan or caller), so the interesting later lines are unexercised. Cases 2, 6, 11 above have no guard in this function and no failing program.

## `sr_rewrite_indexed_through`

- hash: e005f18cb5
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Rewrites a LOAD_INDEXED or STORE_INDEXED quad to use a walked pointer as base with a constant byte displacement `rel` and scale 0, producing the emitter's constant-displacement fast path shape (`ldr rd, [ptr, #rel]`).

**Needs.**
1. `q->op` is TCCIR_OP_LOAD_INDEXED or TCCIR_OP_STORE_INDEXED.
2. `rel != 0`.
3. `rel` is within the range the ARM Thumb-2 constant-displacement encoding supports (the group-member path guards `rel < 0 || rel > 4095`; the primary path does not).

**Checked by.**
1. `iv_strength_reduction.c:454` (caller checks op type).
2. `iv_strength_reduction.c:454` (caller checks `rel != 0`).
3. NOTHING.

**Tried.** r2_6 ran 17 of 19 lines (not 174–175, the store path) with small valid displacements (0 and 4 bytes); r2_2 ran 17 of 19 lines similarly. No program produced a `rel` outside the encodable range.

**Open.** The store path (lines 174–175) was never exercised. The `rel` range is unbounded on the primary path; no program tested a displacement that would exceed the encoding limit.

## `sr_memory_base_invariant`

- hash: a1a9978c64
- status: draft
- report: ivsr-param-limit-addrtaken-skipped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when the DIV base operand can be evaluated once in the preheader (a register or non-address-taken own slot, or a memory read in a loop with no write, call, asm or volatile access); 0 otherwise.

**Needs.**
1. A base that is a VAR/PARAM own slot is not changed except by its defs: not address-taken, not volatile.
2. A base that reads memory (lval, llocal) is not volatile.
3. No instruction of the loop (start..end range) writes memory, calls, runs asm or touches a volatile.
4. The same for the detached body_instrs outside the range.
5. The preheader read of the base is safe when the loop runs zero times (no fault).
6. The base vreg's own in-loop defs are absent (delegated).

**Checked by.**
1. 200 (`vi->addrtaken || is_volatile`; a missing interval counts as memory)
2. 204
3. 206-211 (hazard mask incl. CALL, MEM_WRITE, ASM, VOLATILE)
4. 212-217
5. NOTHING here; every shape I tried had the load already hoisted by an earlier pass, so this function never saw it
6. transform_derived_iv:380-395 (not reviewed in depth)

**Tried.**
- 5: `(*pp)[i]` and `while` forms with pp=NULL, n=0 (b1.c): same.
- 1: address-taken local pointer rewritten through `*pp` in the loop (a3.c h, a4.c f): same.
- 3: loops that store through a pointer, call a function that sets the global, or assign the global base in the loop (a2, a3, c1): same, lines 209-211 ran.
- Read-only loops over a global pointer, a global pointer array, a struct member (b2, d1): same, but the base is already a vreg (LICM'd) so the memory path did not run.

**Open.**  Weak: the code hardly ran. In 9 programs the memory-read success path (212-218) never ran, because the base reaches the pass as a hoisted vreg or as an early return. I did not find the shape that gets an lval base through to a clean loop. The scan at 212-217 and the per-operand volatile test at 204 are unexercised. I did not read the prior card.

## `sr_use_follows_iv_update`

- hash: 774f43818e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 if the use at `use_idx` is reached by straight-line execution from the IV update at `def_idx` (no jump, call, or jump target in between), or 0 otherwise.

**Needs.**
1. `def_idx >= 0`, `use_idx > def_idx`, `use_idx < ir->next_instruction_index` (line 234).
2. No JUMP, JUMPIF, FUNCCALLVAL, FUNCCALLVOID, or `is_jump_target` instruction exists between `def_idx+1` and `use_idx` (lines 239–241).

**Checked by.**
1. L234 (the function's own guard).
2. L239–241 (the function's own scan).

**Tried.** r1_2, r1_3, r1_5, r2_2, r2_3, r2_4, r2_6 all ran only 3 of 9 lines (the early return at 234–235). The scan loop (lines 236–243) was never reached by any program. No program produced the straight-line def-to-use IR shape.

**Open.** The scan body (lines 236–243) was never exercised. No program produced the IR shape where a use follows an IV update in straight-line order. Hidden entries (computed goto, asm goto, returns-twice) that are not marked `is_jump_target` would not be detected even if the scan ran.

## `sr_iv_cmp_jumpif`

- hash: 16450f4fc9
- status: draft
- report: ivsr-param-limit-addrtaken-skipped.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns 1 and sets `*jq_idx` if instruction `i` is a CMP of the induction variable followed (past NOPs/ASSIGNs) by a JUMPIF, with the other operand being an immediate or an invariant register limit; returns 0 otherwise.

**Needs.**
1. `cq->op == TCCIR_OP_CMP` (line 626).
2. `tcc_ir_op_src1_vreg(ir, cq) == iv_vr` (line 628).
3. If src2 is not immediate: no barrel-shift annotation AND `iv_limit_reg_invariant` returns true (lines 632–633).
4. A JUMPIF follows after skipping NOPs/ASSIGNs (lines 637–639).

**Checked by.**
1. L626 (the function's own check).
2. L628 (the function's own check).
3. L632–633 (the function's own check, calling `iv_limit_reg_invariant`).
4. L637–639 (the function's own scan).

**Tried.** r2_2 ran 14 of 17 lines (not 629, 634, 640) and exercised the acceptance of a register limit via the `iv_limit_reg_invariant` path at line 633. r1_2 ran 13 of 17 (not 629, 634, 638–640). r1_5 ran 14 of 17 (not 629, 634, 640). r2_3 ran 15 of 17 (not 629, 634). r2_6 ran 14 of 17 (not 629, 634, 640). The barrel-shift rejection (line 634) and the JUMPIF-not-found rejection (line 640) were never exercised.

**Open.** The barrel-shift guard (line 634) was never exercised. The JUMPIF-not-found path (line 640) was never exercised. The function does not check whether the JUMPIF or intervening instructions are jump targets (hidden entries), which is a known gap.

## `sr_swap_cond`

- hash: f065643797
- status: draft
- report: ivsr-param-limit-addrtaken-skipped.md
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Returns the condition token for the same comparison with operands swapped (e.g., LT→GT, ULT→UGT), or -1 if the token is not a plain relational.

**Needs.**
1. `tok` is a valid ARM condition token from the known relational pairs (the switch table covers them; anything else returns -1).

**Checked by.**
1. NOTHING (pure lookup table; no external condition is needed beyond receiving a token value).

**Tried.** r1_4 and r2_6 ran 3 of 13 lines (only the function entry and the default return at line 661). The actual swap cases (lines 651–661) were never exercised. No program triggered a condition swap.

**Open.** The swap table was never exercised. The signedness concern (unsigned tokens preserved when a signed zero-trip guard is needed) was not tested by any program.

## `ivsr_apply_shift`

- hash: a125333c11
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-09
- kind: fact

**Says.** Adjusts an instruction index by the number of instructions inserted by a strength-reduction transform, accounting for post-NOP and stride insertions.

**Needs.**
1. The `IvsrShift` context (`c`) accurately describes the IR mutation that was actually performed (init_pos, shift, has_postnop, use_for_nop, has_stride, stride_pos).

**Checked by.**
1. NOTHING (the function trusts its caller-built context; correctness depends on the caller).

**Tried.** r1_2, r1_5, r2_2, r2_3, r2_4, r2_6 all ran 9 of 9 lines. The function was fully exercised in every program that reached it and never produced a wrong result.

**Open.** The partial-insertion case (where `transform_derived_iv` inserts instructions but fails, leaving `out_idx_shift = 0` in the caller) was not exercised. The function ran correctly for all programs that reached it.

## `sr_div_value_stays_in_regs`

- hash: cd543b1d50
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Taint-tracks the vreg defined by a derived-IV address op through ASSIGN/ADD/SUB/CMP inside [lo,hi]; returns 1 iff the value is only used as the address slot of a plain LOAD/STORE (or fetched as VAR) and never published, else 0.

**Needs.**
1. Every op that reads a tainted vreg and is not a pure address use is rejected (not just the common ones): src1, src2, STORE-family dest, FUNCPARAMVAL dest, MLA accum are all visible.
2. Taint reaches every vreg the value is copied into (fixpoint over the whole range, loop-carried copies included; taint set cannot overflow silently).
3. The scanned range [lo,hi] covers every place the value can be read, including uses after the loop (live-out) and the detached body_instrs.
4. A deref of a tainted vreg is accepted only where the deref IS the memory access (LOAD/LOAD_INDEXED src1, STORE/STORE_INDEXED dest), and the loaded/stored value is not a pointer that was tainted.
5. A tainted value is not written through an lval dest of ASSIGN/ADD/SUB (memory write of the pointer).
6. Ops with a tainted read in a slot the table does not list (STORE_POSTINC src, LOAD_POSTINC, other ops whose dest is also read) are treated as reads.
7. Tainted value does not cross into memory via an address-taken local/param (addr-taken-param class).

**Checked by.**
1. 117-119 (allow-list of ops), 45-61 (slots read: src1, src2, dest for STORE*/FUNCPARAMVAL), 62-66 (MLA accum).
2. 129-143 and the `changed` loop 32-35, overflow 139-140.
3. NOTHING (caller passes loop->start_idx..end_idx plus body_instrs range, iv_strength_reduction.c:300-318; uses after hi are not scanned here).
4. 101-103 (addr slot test); the stored VALUE slot of a STORE is a non-lval read of src1 and falls to 117-119.
5. 123-124.
6. Partly 45-46: dest_is_read lists only STORE, STORE_INDEXED, STORE_POSTINC, FUNCPARAMVAL; a tainted ASSIGN-lval dest is accepted as address use (no check for it, only line 123 when src is tainted).
7. NOTHING (a tainted pointer assigned to an address-taken local would be an lval ASSIGN dest: 123 only if the src read taints, which it does; not run).

**Tried.**
3. a2, c1, c2, c4, d2, d3, e1, e2, e3, e4, f2: derived address (`&arr[i*k]`) kept in a variable and read after the loop (`q-arr`, `*o = q`), including early break; all "same", but coverage shows the function never entered the lval-deref branch (99-104, 109 did not run) nor the ALU propagation (121-134, 137-142): every scan returned 0 at 117-119 (the first tainted read was by an op outside ASSIGN/ADD/SUB/CMP), never the accepting `return 1` at 148. (Corrected by the verifier: the earlier text named the deref branch 98-105, which the coverage contradicts.) The rewrite was never confirmed to fire in these programs.
2/4/5. same programs: only the initial reject path ran, so nothing was exercised.

**Open.**  Weak: the code hardly ran. In all 21 programs judged (14 same, 7 missed), 43 of 68 lines ran and lines 64-65, 99-104, 109, 121-148 never did: the scan always returned 0 at its first tainted read, or the transform was refused earlier (variable stride, live-out V2). I could not build a loop that reaches the accepting path, so the live-out condition (3) and the address-taken case (7) are unproven. Not looked at: how the caller decides lo/hi when loop->start_idx < 0, and whether the post-loop value of the pointer equals the original address after transform_derived_iv (the rewrite itself).
