# source/opt/ssa/cfg/phi.c

## `phi_scc_remove_component`

- hash: 61ad6022c6
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For one strongly connected component of phis (two or more), whose operands from outside the component are all
one vreg R, it rewrites every use of every member's dest to R, deletes the member phis and returns their number (0 = nothing
done).

**Needs.**
1. All members have the same `btype`.
2. Every operand from outside the component (operand >= 0 and not a member) is the same vreg R; at least two members.
3. R has that `btype` (width; signedness is not part of `btype`).
4. R is a TEMP with at most one definition in total (phi or instruction), so no in-place redefinition of R can change its
   value between the phi's edge and a use.
5. No member's dest has another definition (an in-place `T <-- x [STORE]` gives the uses a different value than the phi).
6. At each use of a member's dest R holds the value the phi had: R's definition dominates the member's block and R is not
   executed again between that point and the use (strict SSA).
7. Every use of a member dest is in the use list and can be rewritten (no barrel-shift src2; operand kinds that
   `ssa_opt_rewrite_operand` handles: src1, src2, MLA accum, STORE dest, phi operand).
8. The phi use records are consistent, so that the deletion of the phis is accepted (`opt_dsl_phi_metadata_valid`).
9. Deleting the member phis cannot fail after the uses were rewritten, or the return value (0 = "no change") would be wrong.
10. An operand < 0 (a predecessor the renamer never reached) may be ignored as "any value".

**Checked by.**
1. phi.c:240-243.
2. phi.c:245-256 (outside operand), 259 (`member_count < 2`, `replacement < 0`).
3. phi.c:260 -> `phi_scc_replacement_type_valid` 211-226 (btype only). Not tested: signedness; and an R without a defining
   instruction that is not a phi (line 220-221 returns 1 with no type test): NOTHING for those two parts.
4. phi.c:265 -> `phi_replacement_value_stable` 37-43 (`ssa_opt_def_total <= 1`, TEMP only).
5. phi.c:272 -> `phi_dest_is_sole_def` 31-35 (`def_phi_block >= 0 && def_count == 0`).
6. NOTHING in this function. Relies on ir/ssa.c: `tcc_ir_ssa_rename` building strict SSA, and on 4 and 5 for the vregs that
   are not single-def.
7. phi.c:274 -> rewrite.c: `ssa_opt_can_replace_all_uses` 118-129 (only the barrel-shift src2 case). Completeness of the use
   lists: NOTHING here (relies on use_def.c: `ssa_opt_scan_instr_uses`, which scans the same four operand slots as the
   rewrite).
8. phi.c:273 before, and `opt_dsl_phi_remove` (opt_dsl_phi.h:94) again at 291.
9. NOTHING: phi.c:291-292 `return 0` comes after the uses of all members were rewritten (278-282) and the earlier members
   were deleted, so a failure leaves the IR changed and reports 0.
10. phi.c:247; ir/ssa.c:1018 (`vstack_top` gives -1 only for an empty stack) and 1366-1371 (every promotable var gets an
   initial name, so a reachable edge never carries -1).

**Tried.**  All through DIR/judge, 31 programs of the 40 (all "same", none "hit"). The component code ran fully (45 of 51
lines, replacement and deletion reached) only for a special shape: R is a call result copied into the variable in both arms of
a diamond before the loop and again in both arms of a nested diamond inside the loop (e2.c). The inner join phis then fold to
R in `phi_copies`, and the loop-header phi and the latch phi form a component with the outside operand R twice.
- 6 (and 4, 5): e2.c, g1 (pointer R, use as address and store base), g2 (long long), g3 (double), h1 (R redefined every
  outer iteration, R a phi of the outer loop), h2 (second entry into the loop by `goto` into the middle: irreducible), n2
  (u64 multiply, shifts, ternary): results equal at every level.
- 7: n1.c uses the member in a fused shift/MLA/index position: line 275 returned 0 (guard fired), no rewrite, results equal.
- 3: f1-f3 (signed/unsigned char and short, R of the other signedness, `(signed char)r`): the component never fired, because
  the casts are explicit SBFX/UBFX instructions, so the copies differ and `phi_copies` does not fold. The signedness part of 3
  is therefore attacked but not reached.
- 5: k1, k2 (union with a narrow in-place store), m1 (parameter variable), m2 (address taken): the variable is not promoted,
  no component formed. 5 is never exercised against a real in-place store.
- Other shapes without a result (same names needed; copies feeding phis keep distinct names): a1, a2 (uninitialised first
  iteration), b1, b2, c1-c3, d1-d4 (swap rotations of 2-3 variables, switch, nested loops), e1 (inner join merged into the
  outer join), h3, g4 (unclean: signed overflow in my program, no verdict).
- 3, R without a definition (`u1.c`, `u2.c`: variable uninitialised, read only in a branch that never runs): rejected by the
  judge (-Wuninitialized), so not run.
- Not found: a known bug from docs/bugs met; none of these programs touched one.

**Open.**
- A component fires only when every outside operand is the *same name*, and cprop deliberately keeps copies feeding phis
  (cprop.c:60), so the function almost never has work: only e2/g/h/n shapes reached the rewrite. Lines never executed in
  any program: 243 (btype mismatch inside a component), 248 (operand < 0), 261 (type invalid), 266 (R not stable), 292
  (late failure). So the "return 0" paths for 1, 3, 4, 9 and 10 are untested; they are reasoned from the source only.
- The state after a late failure at 291-292 (uses rewritten, some phis gone, return 0) was not forced; I did not check what
  the driver does with a 0 after such a change (stale analyses).
- Condition 6 (dominance, strict SSA) is only argued: the usual proof for removing a redundant phi SCC applies. I did not find
  a way to break strictness. The one hole I saw is an R with no definition (entry-undef placeholder, def_total 0): its type is
  not tested (line 221), but a valid program cannot read it, so no program was possible.
- Recursion depth of `phi_scc_visit` is the length of the longest phi dependency chain (up to the block count, 0x7FFF at
  most): not tried, judged small enough for an 8 MB stack.
- The rest of phi.c (`phi_copies`, `phi_param_is_stable`, `phi_congruent_*`) was not reviewed.

## `phi_dest_is_sole_def`

- hash: a00f7663d2
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Returns true exactly when a tracked phi destination has a phi definition and no additional instruction definition.

**Needs.**
1. The destination must be a valid tracked TEMP with metadata for the live phi.
2. “Sole” must count the phi and every in-place instruction definition, not merely `def_count`.

**Checked by.**
1. `phi.c:33` obtains the TEMP metadata; `use_def.c:134-138` records each live phi's block; valid SSA destinations come from `ssa.c: ssa_place_phis_for_var`.
2. `phi.c:34` requires both `def_phi_block >= 0` and `def_count == 0`; `ssa_opt.h:49-54` defines the corresponding total.

**Tried.** No NOTHING. `probe_copies_param.c`, `probe_copy_self_loop.c`, and the negative parameter probes all judged `same` and reached this predicate.

**Open.** Nothing.

## `phi_replacement_value_stable`

- hash: 806ac4fbc9
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Accepts a TEMP replacement with zero definitions (the entry-undefined placeholder) or one total definition, and rejects other vregs.

**Needs.**
1. Negative and non-TEMP vregs must not be accepted.
2. A replacement with an instruction redefinition in addition to its original definition must be rejected.
3. An accepted zero-definition TEMP must be the valid-SSA undefined placeholder, not an out-of-context vreg.

**Checked by.**
1. `phi.c:39-40`.
2. `phi.c:42` uses `ssa_opt_def_total`, which includes a phi definition as well as `def_count`.
3. Callers take replacements from valid phi operands; `ssa.c: ssa_fill_successor_phis` supplies renamed values or undefined operands, and `use_def.c` sizes metadata for the SSA context.

**Tried.** No NOTHING. `probe_copy_self_loop.c` and `probe_scc_nested.c` reached successful replacements and judged `same`.

**Open.** Nothing under the valid-SSA contract.

## `phi_trivial`

- hash: 246a215da4
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Replaces a phi whose non-undefined, non-self operands all name one stable TEMP with that TEMP.

**Needs.**
1. Every meaningful incoming value must be the same replacement.
2. The destination and replacement must each be single-definition values.
3. The replacement must have the phi's type and be available on every incoming edge.
4. Use metadata must be current, and protected barrel-shift uses must remain atomic and unrewritten on failure.

**Checked by.**
1. `opt_dsl_phi.h:120-133` (`opt_dsl_phi_match`) ignores only undefined/self operands and rejects differing values.
2. `phi.c:48-50` calls both sole-definition predicates.
3. SSA construction and renaming preserve the variable's basic type and edge availability (`ssa.c: ssa_place_phis_for_var`, `ssa_fill_successor_phis`); one value dominating every incoming edge is available at the join.
4. `opt_dsl_phi.h:164-179` validates metadata; `rewrite.c:118-142` prechecks all uses before changing any.

**Tried.** No NOTHING. `probe_copy_self_loop.c` and `probe_scc_nested.c` reached the rewrite and judged `same`; `probe_trivial_loop.c` exercised a nonmatching loop phi and judged `same`.

**Open.** Nothing.

## `phi_copy_root`

- hash: d2d09e6efb
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Follows up to 16 single-definition, same-width, same-signedness plain ASSIGN copies and returns the furthest value found, conservatively stopping at anything else.

**Needs.**
1. Every followed destination must have exactly one total definition.
2. Only a real, unshifted ASSIGN of a plain vreg value may be followed.
3. Width and signedness must agree at every hop.
4. Only PARAM and TEMP roots may be returned through a copy chain.
5. The hop cap must stop conservatively rather than skip a differing definition.

**Checked by.**
1. `phi.c:59-61`, including `def_instr >= 0` and `ssa_opt_def_total == 1`.
2. `phi.c:62-69` checks the opcode, barrel-shift marker, source tag, and lvalue/local/symbol exclusions.
3. `phi.c:67-69` compares both basic type and `is_unsigned`.
4. `phi.c:70-77`.
5. `phi.c:58,78-79` returns the current value without another hop.

**Tried.** No NOTHING. `probe_copies_param.c` followed PARAM-rooted copies; `probe_copy_self_loop.c` followed a TEMP-rooted loop copy; both judged `same`.

**Open.** Nothing.

## `phi_param_is_stable`

- hash: 13767d5a48
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Returns true when the scanned function contains neither a write to the parameter vreg nor an LEA taking its address.

**Needs.**
1. Every non-NOP instruction must be scanned, including writes after the phi use.
2. Any instruction definition of the parameter must reject it.
3. Taking the parameter's address must reject it even without a direct write under its name.

**Checked by.**
1. `phi.c:87-90` scans the whole instruction array and skips only NOPs.
2. `phi.c:93-94` tests every opcode with a destination.
3. `phi.c:91-92` rejects an LEA whose source is the parameter.

**Tried.** No NOTHING. `probe_param_redefined.c` reached the destination-write rejection and judged `same`; `probe_param_address.c` reached the LEA rejection and judged `same`; `probe_copies_param.c` exercised the accepted case and judged `same`.

**Open.** Nothing.

## `phi_copies`

- hash: c449e26b5f
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Replaces a phi when every meaningful incoming operand is a copy chain to the same root and at least one actual copy was followed.

**Needs.**
1. Undefined and self inputs may be ignored, but all other roots must be identical.
2. A copy chain's type must equal the phi type; the chain itself must preserve signedness.
3. The destination must be sole-definition and a TEMP root must be stable.
4. A PARAM root must be stable and must not be substituted into another phi operand.
5. The root must be available on every incoming edge.
6. Removal must be metadata-safe and protected uses must not be partially rewritten.

**Checked by.**
1. `phi.c:107-121` ignores only undefined/self/self-rooted inputs and rejects differing roots; `phi.c:123` requires a root and a real copy.
2. `phi.c:115-116`; `phi_copy_root` checks signedness at `phi.c:67-69`.
3. `phi.c:123-127`.
4. `phi.c:129-134` rejects SSA_USE_PHI destinations and calls `phi_param_is_stable`.
5. Valid SSA copy placement gives the root's dominance on each edge (`ssa.c: ssa_fill_successor_phis`); the shared root is therefore available at the join.
6. `opt_dsl_phi.h:164-179` and `rewrite.c:118-142`.

**Tried.** No NOTHING. `probe_copies_param.c` and `probe_copy_self_loop.c` judged `same` after rewrites. `probe_param_redefined.c` and `probe_param_address.c` judged `same` at the PARAM guards. `probe_copies_narrow.c` and `probe_phi_shift_use.c` also judged `same`.

**Open.** Nothing.

## `phi_scc_find_node`

- hash: 7634ef5d02
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Maps a TEMP vreg position to its SCC node, returning -1 for non-TEMP or out-of-capacity vregs.

**Needs.**
1. Non-TEMP and out-of-range positions must not index the map.
2. The map must be initialized and contain at most one live node for each phi destination.

**Checked by.**
1. `phi.c:166-171`.
2. `phi.c:307-321` initializes every slot to -1 and fills slots from the live phi list; valid SSA gives each phi destination a unique TEMP.

**Tried.** No NOTHING. `probe_congruent_join.c`, `probe_scc_swap.c`, and `probe_scc_ready.c` reached lookups and judged `same`.

**Open.** Nothing.

## `phi_scc_visit`

- hash: e92dbb40f1
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Performs Tarjan DFS over phi dependencies, assigning each completed strongly connected component a component number.

**Needs.**
1. Each unvisited node must receive a unique index and one stack entry.
2. Recursive and on-stack edges must update the lowlink by the appropriate rule.
3. Only a lowlink equal to its own index may pop a component through that root.
4. Nodes and stack entries must remain within the counts allocated by the caller.

**Checked by.**
1. `phi.c:176-180`; `phi.c:326-329` visits only nodes with `index < 0`.
2. `phi.c:187-194` uses the dependency lowlink after recursion and its index only when already on stack.
3. `phi.c:197-208`.
4. `phi.c:304-310` allocates from the exact phi count; each node is pushed once and popped once.

**Tried.** No NOTHING. `probe_congruent_join.c`, `probe_scc_swap.c`, and `probe_scc_ready.c` judged `same` and reached DFS setup.

**Open.** Those C probes did not reach the recursive/backedge or component-pop lines; those paths were checked against the Tarjan algorithm and the direct-IR unit cases, not by a judged runtime rewrite.

## `phi_scc_replacement_type_valid`

- hash: 3566d7661e
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Checks an SCC replacement's basic type against another phi node or against its defining instruction, accepting a value with no definition as undefined.

**Needs.**
1. A replacement that is another phi node must use that phi's basic type.
2. An instruction-defined external replacement must be the actual destination and have the requested basic type.
3. Accepting a missing definition is valid only for the valid-SSA undefined case.
4. Type agreement alone must not bypass definition-stability checks.

**Checked by.**
1. `phi.c:215-217`.
2. `phi.c:219-225` checks both destination identity and basic type.
3. `phi.c:219-221`; callers obtain the operand from valid SSA, where no reaching definition denotes undefined input.
4. `phi.c:265-266` separately requires `phi_replacement_value_stable`.

**Tried.** No NOTHING. No judged C program reached this helper; `probe_scc_swap.c` and `probe_scc_ready.c` remained `same` without forming a removable direct SCC.

**Open.** Runtime coverage of this helper is open; the incompatible-type and stable-definition exits were source/unit-test inspected only.

## `phi_scc_eliminate_once`

- hash: 94c5dee1dc
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Builds the current phi dependency graph, runs SCC analysis, and removes at most one component that has one stable, type-compatible external replacement.

**Needs.**
1. Node and map storage must describe exactly the current live phi list.
2. Every node must be visited before components are considered.
3. Component removal must enforce one external value, type/definition stability, and safe replacement of every member.
4. A positive return must correspond to actual removals, and temporary storage must be released.

**Checked by.**
1. `phi.c:300,304-324` counts then walks the same CFG phi lists and initializes all state.
2. `phi.c:326-329`.
3. `phi.c:331-336` delegates to `phi_scc_remove_component`; its `phi.c:235-275` checks the external value, member types, replacement type/stability, destination definitions, metadata, and protected uses before rewriting.
4. `phi.c:278-295` rewrites and removes members before returning their count; `phi.c:338-341` frees and returns.

**Tried.** No NOTHING. `probe_scc_swap.c` and `probe_scc_ready.c` judged `same` and reached graph construction and component scanning.

**Open.** Neither C probe produced a successful multi-node SCC removal (`phi.c:335` remained uncovered); direct-IR SCC unit cases were inspected for that path.

## `phi_congruent`

- hash: 074fa77129
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Returns true when two phis have the same basic type and the same predecessor-to-value mapping, independent of operand order.

**Needs.**
1. Basic type and operand count must agree.
2. Every shared predecessor must carry the same value and every predecessor must be present.
3. The two operand lists must represent the same predecessor multiset; otherwise the one-directional lookup would not prove bijection.

**Checked by.**
1. `phi.c:346-347`.
2. `phi.c:349-364` rejects a missing predecessor or a differing value at the matching predecessor.
3. Both inputs come from the same block in `phi_congruent_eliminate_once`; `ssa.c: ssa_place_phis_for_var` initially copies the block's predecessor list for every phi, and `branch.c: ssa_drop_phi_edge` applies edge removals uniformly to every phi in that block.

**Tried.** No NOTHING. `probe_congruent_join.c` and `probe_scc_ready.c` reached comparisons and judged `same`.

**Open.** These programs did not reach a successful congruent merge; the exact, swapped, mismatched, and protected-use direct-IR unit cases were inspected.

## `ssa_opt_phi_simplify`

- hash: 0f5d86f59b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-04
- kind: fact

**Says.** Runs copy/trivial rules, SCC elimination, and congruent elimination to a common fixpoint and returns their total number of removed phis.

**Needs.**
1. Every subrewrite must satisfy its own value, type, definition, metadata, and protected-use conditions.
2. Each positive subpass result must represent progress so the outer loop terminates.
3. A change made by one subpass must be visible to the next and trigger another iteration when needed.
4. Logging and counters must not affect the rewrite.

**Checked by.**
1. `phi.c:410-413` selects the checked rules and eliminators reviewed above.
2. `opt_dsl_phi.h:169-182` counts actual phi removals, `phi.c:278-295` returns removed SCC members, and `phi.c:385-391` counts actual congruent removals; every positive result therefore reduces the finite phi count.
3. `phi.c:409-419` repeats all three after every positive total and stops only at a common zero.
4. `phi.c:403-404,422-427` gates measurements/logging; `phi.c:414-420` only accumulates their counts.

**Tried.** No NOTHING. All judged ordinary-SSA probes reached the driver and judged `same`; successful trivial/copy rewrites were observed. The computed-goto probes did not reach phi rewriting because `ssa.c: ssa_has_unsupported_ops` disables SSA for them.

**Open.** Successful SCC and congruent removals were not exercised by the judged C programs. No new in-group bug was found; `probe_copies_hidden.c` instead met the known `codegen-drops-reload-at-address-taken-label.md` failure at -O0 before this pass could matter.

## `phi_congruent_eliminate_once`

- hash: 52d9620b5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Where two phis of one block have the same btype and the same input name for every predecessor, it rewrites all
uses of the later phi's dest to the earlier one's and removes the later phi; returns the number removed.

**Needs.**
1. Both phis are in one block, so they merge on the same edges and the survivor dominates every use of the other.
2. They have the same width/class.
3. For every incoming edge both read the same value (same name, read at the same point).
4. An undefined input (vreg < 0) may equal only another undefined input, and any value is acceptable there.
5. The removed dest has no other definition (in-place STORE, post-increment writeback, asm output).
6. The surviving dest has no other definition.
7. The use list of the removed dest holds every read of it, and each one can be renamed.
8. No renamed use depends on the identity of the old name (fused barrel shift on src2).
9. The removed phi's operand use records leave with it, also when it reads itself or its twin.
10. Extending the survivor's live range does not break out-of-SSA copy placement (lost copy, swap).
11. A failure after the rewrite leaves valid IR.

**Checked by.**
1. 372-375.
2. 346.
3. 349-363 (matched by pred_block). With a repeated predecessor only the first entry of `b` is compared, which can only
   refuse (`ssa.c: ssa_fill_successor_phis` fills the first slot only).
4. 356 (-1 matches -1 only); that any value is acceptable rests on the phi resolver dropping undef operands (comment in
   `ssa.c`, not checked here).
5. 377 (`def_count == 0`, line 34). Asm outputs: `ssa.c` leaves such a VAR unpromoted. Post-increment writeback is not
   in def_count; by grep I found no producer of *_POSTINC in source/opt/ssa.
6. 378.
7. `use_def.c: ssa_opt_scan_instr_uses` and `rewrite.c: ssa_opt_rewrite_operand`: src1, src2, MLA accumulator, store
   address, phi operands. The other accumulator ops (UMAAL, FMA, SMLA*) are made only by ra passes (tccir.h:251-286).
8. 380.
9. 379, 386; the use records are (block, slot) pairs, so which twin's record is removed does not matter.
10. NOTHING.
11. 386-388: the dup would stay with no uses. Not reachable as far as I can see (379 already tested the same thing).

**Tried.**
- 10: pure-call CSE inputs in loops with the old value kept (g1 g, g2 f), rotating pairs (g1 k), do-while and goto
  loops (g1 h, i2 cg), nested loops (i2 g), narrow and 64-bit values (g2): same.
- 5/7, extra: pointer bases, indexed access, MLA, switch, float, inlined in-place reassignment (i1, i2): same. No dump
  was read to confirm that the particular phi pair in each function was merged.

**Open.**
- Lines 387-388 never ran.
- The merge is rare from C: cprop and gvn_subst_64bit refuse to rename a phi input, so equal inputs came only in
  programs with duplicate `const` calls (probably via gvn.c:650, which has no such test). Programs using plain copies,
  repeated arithmetic or parameter copies never reached lines 377-390.
- Undefined inputs (condition 4) with a merge: not reached (j1 never ran the merge lines).
- Post-increment writeback (5) rests on a grep, not on a program.
