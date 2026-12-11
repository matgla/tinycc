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
