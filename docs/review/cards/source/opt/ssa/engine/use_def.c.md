# source/opt/ssa/engine/use_def.c

## `ssa_opt_vinfo`

- hash: 12aaa22d2a
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Returns the per-TEMP information entry when `vreg` is an in-capacity TEMP, and `NULL` otherwise.

**Needs.** None beyond the types.

**Checked by.** `use_def.c:17-22`.

**Tried.** None; trivial bounds-checked getter.

**Open.** Nothing.

## `ssa_opt_use_room`

- hash: 1a145cb96f
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Ensures room for one more use, allocating two entries initially and doubling at a power-of-two count.

**Needs.** 1. A non-NULL `uses` buffer has the power-of-two capacity inferred from `use_count`.
2. `use_count` is the number of initialized entries and is nonnegative.

**Checked by.** 1. `use_def.c:28,36-39`; additions grow before appending at `45` and `51`, removal at `58` preserves the buffer, and rebuild frees and NULLs it at `203-206`.
2. `use_def.c:45,51,58,130,206` are the count mutations; the two add functions increment only after `ssa_opt_use_room`.

**Tried.** `p1_mla_uses.c`, `p2_phi_growth.c`, `p3_stores_rebuild.c`, `p5_direct_mla.c`, and `p6_inplace_store_defs.c`: all judged `same`; the first two exercised lists beyond their initial capacity.

**Open.** Nothing.

## `ssa_opt_add_use_instr`

- hash: 15ec34d014
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Appends an instruction-use record `(instr_idx, SSA_USE_INSTR)` to a TEMP's use list.

**Needs.** 1. The list has room for the append.
2. `instr_idx` denotes an instruction that actually reads this TEMP.

**Checked by.** 1. `use_def.c:44-45`.
2. The scanner supplies the current instruction at `use_def.c:76,79,83,93`; ARM rewriters add records only after installing the corresponding operand (`ssa_opt_arm.c: ssa_gen_arm_fuse_mul_add_to_mla`, the indexed-access rewriters).

**Tried.** All six probes judged `same`; direct MLA fusion in `p5_direct_mla.c` also exercised manual chain maintenance.

**Open.** Nothing.

## `ssa_opt_add_use_phi`

- hash: 391b02854f
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Appends a phi-use record `(block, slot, SSA_USE_PHI)` to a TEMP's use list.

**Needs.** 1. The list has room for the append.
2. `block` and `slot` identify the phi operand that reads this TEMP; duplicate records for equal operands are meaningful.

**Checked by.** 1. `use_def.c:50-51`.
2. The nested loops at `use_def.c:157-163` and `dce.c: ssa_opt_dce` enumerate exactly the existing block/operand coordinates; `rewrite.c: ssa_opt_rewrite_phi_operand` consumes those coordinates.

**Tried.** `p2_phi_growth.c`, `p4_loop_grow.c`, `p5_direct_mla.c`, and `p6_inplace_store_defs.c` reached phi recording and judged `same`.

**Open.** Nothing.

## `ssa_opt_remove_use_instr`

- hash: b7d62cc0fb
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Removes one matching instruction-use record by replacing it with the last record and decrementing the count.

**Needs.** 1. Only one operand occurrence is removed per call; same-instruction duplicate records are interchangeable.
2. Removal must not shrink or free the allocation, because capacity is inferred from later counts.

**Checked by.** 1. `use_def.c:56-60` removes exactly one; `rewrite.c: ssa_opt_nop_instr` makes one call per source/MLA-accumulator/store-address occurrence, matching the scanner.
2. `use_def.c:58` changes only the entry and count, preserving the allocation required by `use_def.c:30-39`.

**Tried.** `p1_mla_uses.c`, `p2_phi_growth.c`, `p3_stores_rebuild.c`, `p5_direct_mla.c`, and `p6_inplace_store_defs.c` reached removal and judged `same`.

**Open.** Nothing.

## `ssa_opt_record_use`

- hash: 146d92ce48
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Records an instruction use only when the operand names an in-capacity TEMP.

**Needs.** 1. Non-TEMP operands and TEMPs outside the table must be ignored rather than dereferenced.
2. A successful lookup must be followed by exactly one append.

**Checked by.** 1. `use_def.c:66` and `ssa_opt_vinfo` at `17-21`.
2. `use_def.c:67-68`.

**Tried.** All six probes judged `same`; they included immediates, PARAMs, VARs, TEMPs, phi operands, and memory operands.

**Open.** Nothing.

## `ssa_opt_scan_instr_uses`

- hash: d4bba8c751
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Records every TEMP value read by an instruction: src1/src2, the MLA accumulator, and store-address destinations, excluding a value-defining STORE destination.

**Needs.** 1. `irop_config.has_src1/has_src2` describes the ordinary source slots.
2. Every additional SSA-visible TEMP read is covered, while non-value fourth operands and value definitions are not misrecorded.
3. For STORE, `dest.is_lval` distinguishes an address use from the non-lval value-definition encoding.
4. The inverse NOP/rewrite walks must remove or rewrite the same classes of uses.

**Checked by.** 1. `use_def.c:75-80`; slot layout in `ir/gen/config.c: irop_config` and accessors in `tccir_operand.c`.
2. `use_def.c:81-93`; the other value-bearing MACs are documented as RA-only at `tccir.h:259-275` and made by `opt/ra/{fma_fusion,smulxy_fusion,umaal_fusion}.c`, after this context is freed. Indexed fourth slots are scales and SELECT's is a condition token (`ir/gen/config.c:59-62,132`). BLOCK_COPY destinations are direct stack operands (`str_strcpy.c:36-39,85`; `block_copy_init.c:289-300`).
3. `use_def.c:88-93`; SSA's special STORE handling is at `ssa.c:1097-1122`.
4. `rewrite.c: ssa_opt_nop_instr` and `ssa_opt_rewrite_operand`, at `29-49` and `60-88`; the extra NOP-side removal for a non-lval STORE can find no second record unless that same instruction's source already supplied one.

**Tried.** `p3_stores_rebuild.c` exercised STORE/STORE_INDEXED destination uses, and `p5_direct_mla.c` exercised the MLA accumulator; all judged `same`. The other four probes exercised the ordinary source paths without divergence.

**Open.** Nothing for the current pipeline; moving RA-created MAC opcodes into SSA would require generalizing the MLA-only tests here and in `rewrite.c`.

## `ssa_opt_is_def_op`

- hash: 868e67e51e
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Filters opcodes whose destination slot can represent a value definition, leaving STORE's operand-level distinction to its caller.

**Needs.** 1. Opcodes without destinations and store-address/function-parameter pseudo-destinations must be rejected.
2. Any remaining non-value destination, such as a label or direct stack destination, must yield no TEMP when the caller looks it up.
3. STORE must receive the additional lvalue test promised by the comment.

**Checked by.** 1. `use_def.c:99-103`.
2. `use_def.c:147-148` calls `tcc_ir_op_dest_vreg` and then `ssa_opt_vinfo`; labels and direct stack operands do not name TEMPs. BLOCK_COPY's direct-stack destination is enforced by the producers cited in `ssa_opt_scan_instr_uses`.
3. `use_def.c:104` and `ssa_opt_quad_defines_value` at `112-115`.

**Tried.** `p3_stores_rebuild.c` covered all definition-filter branches and judged `same`; the other five probes covered ordinary ALU/call definitions without divergence.

**Open.** Nothing.

## `ssa_opt_quad_defines_value`

- hash: 856540ce21
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Decides whether a non-NOP instruction defines the value in its destination, with STORE defined only by a non-lval destination.

**Needs.** 1. The opcode-level exclusions must agree with the use scanner.
2. An lval STORE writes through its destination and is not a value definition; a non-lval STORE is the value-definition encoding.
3. The eventual chain update must ignore non-TEMP destinations.

**Checked by.** 1. `use_def.c:110` delegates to `ssa_opt_is_def_op`; store destinations are uses at `85-93` exactly when they are not definitions here.
2. `use_def.c:112-116`.
3. `use_def.c:147-148` and `ssa_opt_vinfo:17-21`.

**Tried.** `p3_stores_rebuild.c` exercised the STORE operand test and judged `same`; `p6_inplace_store_defs.c` added narrow and wide reassignment cases and judged `same`.

**Open.** Nothing.

## `ssa_opt_build_chains`

- hash: a5a0c4a78b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Rebuilds all TEMP definition locations/counts and instruction/phi use lists from the current IR, CFG, and SSA phi lists.

**Needs.** 1. Every entry starts with no definition and zero uses while retaining a valid allocation state.
2. Each phi destination has at most one phi; instruction definitions and a possible phi definition must be counted separately.
3. NOPs contribute neither definitions nor uses.
4. Every live TEMP position is below `vinfo_cap`, and CFG block numbers match `ssa->block_phis`.
5. Phi operands are appended only after all instruction uses, with stable block/slot coordinates.

**Checked by.** 1. `use_def.c`: clears definition fields then calls `ssa_opt_rebuild_uses(ctx)`.
2. `ssa_opt.h: ssa_opt_def_total` adds the instruction count and one phi. SSA creates one phi per promoted variable at a join, and `irverify.c: vf_single` checks duplicate phi destinations.
3. Skipped during `ssa_opt_rebuild_uses` and def scan.
4. Capacity is established at `tcc_ir_ssa_opt_init` / `ssa_opt_vinfo_grow`; `ssa.c` compacts/remaps every holder and sets `next_temporary_variable`.
5. `ssa_opt_rebuild_uses`: scans instruction uses first, then phi uses.

**Tried.** All six probes judged `same`; `p2_phi_growth.c` exercised phi definitions and uses, and `p3_stores_rebuild.c` exercised rebuilding after rewrites.

**Open.** Nothing.

## `ssa_opt_rebuild_uses`

- hash: 95dd43c0e3
- status: draft
- report: none
- by: Antigravity (extracted from ssa_opt_build_chains / dce.c / driver.c), 2026-12-17
- kind: fact

**Says.** Clears per-TEMP `use_count` across `vinfo_cap` and repopulates instruction and phi use lists without disturbing definition locations.

**Needs.** 1. `vinfo_cap` covers all live TEMPs and `ssa->block_phis` matches `cfg->num_blocks`.
2. NOP instructions contribute no uses.
3. Existing `uses` buffers stay intact with zeroed counts so `ssa_opt_use_room` can reuse capacities.

**Checked by.** 1. Shared invariant across callers (`ssa_opt_build_chains`, `ssa_opt_dce`, `memmove_global_fwd`).
2. `if (q->op == TCCIR_OP_NOP) continue;`.
3. Loop zeroes `use_count = 0` before calling `ssa_opt_scan_instr_uses` and `ssa_opt_add_use_phi`.

**Tried.** `run-ssaopt` (580 tests), `test_qemu.py` (6829 passed), `diff_olevels.py` 0-2000 (0 divergences).

**Open.** Nothing.

## `tcc_ir_ssa_opt_init`

- hash: 21f073f185
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Initializes an SSA optimization context, allocates zeroed per-TEMP information with at least one entry, and builds its chains.

**Needs.** 1. `ir`, `ssa`, and `cfg` describe the same function and remain alive for the context.
2. `next_temporary_variable` covers every TEMP/phi position.
3. New entries must not claim instruction or phi definition zero.

**Checked by.** 1. `use_def.c:171-179`; the caller constructs the context from the active SSA/CFG at `regalloc_entry.c:2996-3004` and frees it at `3077`.
2. `use_def.c:175-178`; `ssa.c:1412-1415` remaps all holders and updates the count.
3. The allocation is zeroed at `use_def.c:178`, then `ssa_opt_build_chains` sets both definition fields to `-1` at `126-129`.

**Tried.** All six judged programs passed through initialization and normal cleanup with `same` verdicts.

**Open.** Nothing.

## `ssa_opt_vinfo_grow`

- hash: e3fd272385
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Grows the information table to at least `new_cap`, preserving old entries and initializing new entries as definitionless with empty use lists.

**Needs.** 1. Shrinking or a no-op request must leave the table unchanged.
2. Reallocation must preserve old entries, and every new entry must have NULL uses, zero counts, and both definition locations set to `-1` before the capacity is published.
3. Callers must request enough entries for their newly allocated TEMPs.

**Checked by.** 1. `use_def.c:189-190`.
2. `use_def.c:191-198`; zeroing supplies NULL/zero and the loop fixes both definition sentinels before `vinfo_cap` changes.
3. `dead_loop.c:783-796` allocates the TEMPs, computes their maximum position, and requests `max_pos + 16`; rebuild uses `next_temporary_variable` at `use_def.c:209`.

**Tried.** `p3_stores_rebuild.c` reached growth and judged `same`; its rebuild and subsequent optimization exercised the initialized new entries.

**Open.** Nothing.

## `tcc_ir_ssa_opt_rebuild`

- hash: 6bc2590887
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Frees all old use buffers, grows the table for newly allocated TEMPs, and reconstructs definitions and uses from scratch.

**Needs.** 1. Old buffers must be freed and NULLed before counts are reset, avoiding leaks and stale inferred capacities.
2. New TEMP positions must be reflected in `ir->next_temporary_variable`.
3. Each rewriting caller must leave the IR, CFG, and phi lists mutually consistent before rebuilding.

**Checked by.** 1. `use_def.c:203-207`.
2. `use_def.c:209` grows to the IR's current count; TEMP allocation updates that count (`vreg.c: tcc_ir_vreg_alloc_temp`).
3. Rebuild is invoked only after the corresponding rewrite returns changes, e.g. `dup_diamond.c:550-553`, `diamond_store_fwd.c:492-495`, and `cprop.c: ssa_opt_cprop`; the actual rescan is `use_def.c:211`.

**Tried.** `p3_stores_rebuild.c` reached every rebuild line and judged `same`; the other probes provided before/after optimization comparisons without divergence.

**Open.** Nothing.

## `tcc_ir_ssa_opt_free`

- hash: f2877a702c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.** Frees every per-TEMP use list and the information array, then NULLs the array; a NULL array is already freed.

**Needs.** 1. The context owns each `uses` allocation and no list is freed twice.
2. `vinfo_cap` is the number of allocated entries.
3. Normal cleanup must invalidate the top-level pointer.

**Checked by.** 1. Allocation/reallocation occurs in `use_def.c:39,178,191`; rebuild frees and NULLs each list at `203-206`, and free handles each remaining list once at `218-220`.
2. Capacity is set only at `use_def.c:175-177,198` and is never shrunk.
3. `use_def.c:216-221`; normal caller cleanup is `regalloc_entry.c:3077`.

**Tried.** All six judged programs completed normal context destruction with `same` verdicts and sanitizer checks.

**Open.** Nothing.

## `opt_dsl_run_phi_rules`

- hash: 1cf07720f1
- status: draft
- report: phi-copies-param-written-by-nested-function.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Until nothing changes, for each phi that a rule matches: renames every use of its dest to the rule's replacement, removes the phi, and returns the number removed.

**Needs.**
1. The dest has one definition, the phi (no in-place STORE redefinition).
2. The replacement holds the same value at every use of the dest (single def, or a PARAM never written).
3. The replacement's definition dominates every use, including when an incoming path leaves the variable uninitialised.
4. The replacement has the dest's width and signedness.
5. A PARAM replacement never becomes a phi operand.
6. The use list of the dest names every instruction and phi operand that reads it.
7. Every recorded use is really rewritten.
8. The phi is not removed while a use of the dest remains.
9. The operands' use lists lose this phi's entries and stay consistent.
10. The walk survives removal and the fixpoint terminates.

**Checked by.**
1. phi.c: phi_dest_is_sole_def (line 46), called by both rules.
2. TEMP: phi.c: phi_replacement_value_stable (line 54). PARAM: phi.c: phi_param_is_stable, which is incomplete (see report).
3. ir/ssa.c:1369: every promoted VAR starts with its own placeholder temp, so an uninitialised path is a distinct operand and the phi is not trivial. Matchers skip `vreg < 0` (opt_dsl_phi.h:122, phi.c: phi_copies); from reading ssa.c this arises only for predecessors the renamer never visits. No test in this function.
4. phi_copies: copy chain (phi.c: phi_copy_root) and `btype != phi->btype`. phi_trivial: NOTHING (relies on SSA names of one variable).
5. phi.c: phi_copies, the SSA_USE_PHI scan of the dest's uses.
6. NOTHING here: relies on ssa_opt_scan_instr_uses and on earlier passes keeping the lists. Line 164 checks the operands' lists only, not the dest's.
7. rewrite.c: ssa_opt_rewrite_operand covers the same operand slots (src1, src2, MLA accum, STORE dest) as use_def.c: ssa_opt_scan_instr_uses.
8. Lines 170-174 (a barrel-shift refusal leaves use_count > 0). A NULL vinfo for the dest is excluded by condition 1.
9. Lines 164, 176 (opt_dsl_phi_metadata_valid, opt_dsl_phi_remove). A self operand is first renamed to the replacement together with its use entry.
10. Lines 147-182: `pp` advances on every skip and stays after a removal; progress counts only removals.

**Tried.**
- 3: previous-iteration value of an uninitialised local read before its redefinition (a.c, b.c, c.c): same; a.c and c.c rewrote nothing.
- 4: signed/unsigned and narrow copies on two arms (d3.c, j.c): same; d3.c rewrote nothing.
- 2, 5: copies of parameters, then pointer stores and address-taken parameter (i3.c): same, but rewrote nothing, so no evidence.
- 2, 3: rotating loop values, nested loops, goto cycles, switch arms (e3.c, f.c, j.c): same.
- 6: no program aimed at it.

**Open.**
- Lines 165-166 and 177-178 never ran. Lines 172-173 ran (j.c).
- phi_param_is_stable looks for writes by dest and LEA only; LOAD_POSTINC advancing a PARAM base was not checked (I assume it is formed after this pass).
- No program confirmed that the PARAM-root rewrite of phi_copies ran.
- phi_scc_eliminate_once and phi_congruent_eliminate_once were not reviewed.
- Seen at -O0, outside this function: open report select-equal-slot-arms-drops-second-it-load.md (d, d2, e, e2, g, i .c in out/); `if/else` with equal arms triggers it as well as `?:`.

## `opt_dsl_phi_count`

- hash: e27386bc27
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Counts all phi nodes across all blocks in `ctx` and, if `operand_count` is non-NULL, stores the total number of phi operands.

**Needs.**
1. `ctx`, `ctx->cfg`, `ctx->ssa`, and `ctx->ssa->block_phis` are initialized.
2. `operand_count` is either NULL or a valid writable pointer.

**Checked by.**
1. Callers in `phi.c` (`phi_scc_eliminate_once`, `opt_dsl_run_phi_pass`) pass initialized `IRSSAOptCtx *`.
2. L43–44 (`if (operand_count) *operand_count = operands;`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `opt_dsl_phi_has_use`

- hash: 4b638de7c1
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if `vi` is NULL (non-TEMP / untracked) or records an `SSA_USE_PHI` entry matching `(block, slot)`, and 0 otherwise.

**Needs.**
1. When `vi` is non-NULL, `vi->uses[0..vi->use_count-1]` accurately lists its `SSA_USE_PHI` entries.
2. Returning 1 for NULL `vi` is sound (used by `opt_dsl_phi_metadata_valid` because non-TEMP operands do not carry `IRSSAVregInfo` use entries).

**Checked by.**
1. L53–57 (`SSA_USE_PHI`, `use.idx == block`, `use.slot == slot`).
2. L50–51 (`if (!vi) return 1;`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `opt_dsl_phi_remove_use`

- hash: 9cc39705dd
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Swap-removes the first `SSA_USE_PHI` entry matching `(block, slot)` from `vi->uses` if `vi` is non-NULL.

**Needs.**
1. `vi` is either NULL or has at most one `SSA_USE_PHI` entry for `(block, slot)`.
2. Callers tolerate reordering of `vi->uses` (swap with last element).

**Checked by.**
1. L64–73 (`if (!vi) return;`, removes first match and returns).
2. `use_def.c` / `phi.c` treat `vi->uses` as an unordered array.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `opt_dsl_phi_metadata_valid`

- hash: 0cbbbcf7fa
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Returns 1 if every operand of `phi` at `block` either has no `IRSSAVregInfo` or has a matching `SSA_USE_PHI` entry for `(block, i)`.

**Needs.**
1. `phi` and `ctx` are valid and `phi->num_operands` matches `phi->operands`.

**Checked by.**
1. L79–83 (loops `0..phi->num_operands - 1` checking `opt_dsl_phi_has_use`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `opt_dsl_phi_remove`

- hash: c1947da72f
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Unlinks and frees `*link` after checking `opt_dsl_phi_metadata_valid`, removing each operand's phi-use entry and clearing `dvi->def_phi_block` if it equals `block`; returns 1 on success or 0 if null/invalid.

**Needs.**
1. `link` is either NULL or points to the list-pointer holding `phi`.
2. Every operand's `SSA_USE_PHI` metadata is valid before mutation so partial unlinking does not occur.
3. No caller dereferences `phi` after `opt_dsl_phi_remove` returns 1 (`phi` and `phi->operands` are freed).

**Checked by.**
1. L90–92 (`link ? *link : NULL`).
2. L94–95 (`opt_dsl_phi_metadata_valid` gate before removal loop).
3. L106–108 (`*link = phi->next; tcc_free(phi->operands); tcc_free(phi);`); callers (`phi.c`, `dup_diamond.c`) advance via `link` without reading `phi`.

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `opt_dsl_phi_match`

- hash: 0491841173
- status: draft
- report: none
- by: Antigravity, 2026-12-15
- kind: fact

**Says.**  Checks whether `phi` matches `IR_PHI_PATTERN_TRIVIAL` (all non-negative non-self operands are the same vreg `unique`) and writes `unique` to `*replacement`.

**Needs.**
1. `spec.kind == IR_PHI_PATTERN_TRIVIAL`.
2. `phi` has at least one non-negative operand distinct from `phi->dest_vreg`, and all such operands equal `unique`.
3. `replacement` is non-NULL when returning 1.

**Checked by.**
1. L117–118.
2. L120–131.
3. Callers pass `&replacement` (`phi.c`).

**Tried.**  `probe.c` (`review_pipeline.py eval` same across -O0/-O1/-O2/-Os; eval did not measure line counts for this file).

**Open.**  nothing

## `opt_dsl_pair_find`

- hash: 4862a4cee1
- status: draft
- report: narrow-and-pair-source-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the vreg info of the single-def TEMP that is read (plain, not lval) as spec.link's operand of instruction i, optionally single-use and of a given op, else NULL.

**Needs.**
1. linked operand is a plain TEMP vreg value. 2. its producer is unique (def_count<=1, def_instr>=0). 3. single_use: the only use edge. 4. opcode matches. 5. (callers rely on:) the producer's own source operands still hold the same values at i.

**Checked by.**
1. lines 41-43. 2. line 46. 3. line 48 (phi uses are counted too, conservative). 4. line 50. 5. NOTHING here; only some callers check it (fold_shift_chain: fold_single_def_temp; fold_absorb: fold_same_value).

**Tried.**  5: out/a2.c, out/a3.c (narrow_and): PARAM x reassigned between producer and consumer -> -O1/-O2/-Os wrong (see report). out/a1.c g (lval *p stored between) was right (path guarded elsewhere). out/a4.c: the same shapes with x not reassigned: same (16 of 19 lines).

**Open.**  Other PAIR users (reassoc.c, fold.c rules without stability guards) not each probed.

## `opt_dsl_pair_match`

- hash: 7e912075ad
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  pair_find plus copy of the producer's index, op, vi and operands into *out.

**Needs.**
1. pair_find's conditions. 2. pool offsets valid.

**Checked by.**
1. opt_dsl_pair_find. 2. tcc_ir_op_get_* (bounds-checked, IROP_NONE).

**Tried.**  No caller anywhere in source/ (grep; the macros use opt_dsl_pair_find via PAIR): dead code, no program can run it (a4.c, a5.c: did not run).

**Open.**  nothing (unreachable).

## `opt_dsl_pair_release`

- hash: ab2a67a8f0
- status: draft
- report: narrow-and-pair-source-redefined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  After i is rewritten to read new_linked instead of the producer: either NOPs the producer and zeroes its use count, or drops i's use edge; adds i's edge to new_linked's vreg.

**Needs.**
1. delete_second only when the producer's result has no other use (and is the sole use i). 2. new_linked value at i equals what the producer's operand had at the producer. 3. use edges of the NOPed producer's own sources need not be removed (stale edges only conservative).

**Checked by.**
1. callers via PAIR single_use or pvi->use_count==1 (narrow.c:109,140,243,316, fold.c:815, reassoc.c:193 - spot-checked narrow.c, fold.c). 2. NOTHING (caller duty; violated by narrow_and). 3. conservative.

**Tried.**  2: out/a2.c, a3.c wrong code. 1: not broken in checked callers.

**Open.**  reassoc.c:193 and narrow.c:316 single-use guarantee not read.

## `opt_dsl_pair_retire`

- hash: 9c4d9279ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper forwarding an OptDslPair to opt_dsl_pair_release.

**Needs.**  none beyond the types.

**Checked by.**  n/a.

**Tried.**  No caller anywhere in source/ (grep; RETIRE_PAIR calls opt_dsl_pair_release directly): dead code, no program can run it.

**Open.**  nothing (unreachable).

## `opt_dsl_drop_use`

- hash: ebf39bfe94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes one use edge of instruction i from *op's TEMP vreg (no-op for non-TEMP).

**Needs.**
1. i really has that edge (else harmless no-op). 2. call placed before the operand is overwritten.

**Checked by.**
1. ssa_opt_remove_use_instr scans, no-op if absent. 2. callers in fold.c (read at lines 101,105,267,990,1021).

**Tried.**  out/a5.c (fold rules that move an operand: `(x|0x300)&0xFF`, `x*k` with a constant k, `(a+b)-b`) ran all 5 lines: same.

**Open.**  A removed edge for a vreg still read via the other operand (same vreg in src1 and src2) would under-count; callers not all checked.

## `opt_dsl_add_use`

- hash: 7b464c1341
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds i's use edge to the TEMP vreg of a plain non-sym VREG-tagged operand.

**Needs.**
1. only call after i really reads *op. 2. lval vreg operands count as uses too.

**Checked by.**
1. callers fold.c:991,1022,1236. 2. line 106 only excludes non-VREG tags and sym; lval is still added (right: it is a use).

**Tried.**  out/a5.c ran 5 of 6 lines (not 107): same.

**Open.**  nothing.

## `opt_dsl_chain`

- hash: 6adb7904bd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the rules in order on instruction i and returns the first nonzero result, else 0.

**Needs.**  none beyond the types.

**Checked by.**  n/a.

**Tried.**  out/a4.c, a5.c ran it (all 6 lines in a5.c): same.

**Open.**  nothing.
