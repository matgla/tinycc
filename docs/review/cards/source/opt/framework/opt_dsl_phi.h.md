# source/opt/framework/opt_dsl_phi.h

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
