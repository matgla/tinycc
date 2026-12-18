# source/opt/ssa/cfg/guard_collapse.c

## `tcc_ir_ssa_opt_guard_collapse_ex`

- hash: 8470fd9470
- status: draft
- report: guard-collapse-cleanup-under-switch-table.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Iterates load_cse/cprop/fold/branch until branch folding stops, then, in functions with no JUMPIF and no
backward JUMP, retargets jumps over NOPs, removes fall-through jumps and runs global store DSE and DCE; returns the change count.

**Needs.**
1. Cleanup runs only if no live phi depends on block layout: no branch other than forward JUMPs (switch table too).
2. The same for computed goto (IJUMP).
3. The same for asm goto.
4. Retargeting a jump from a NOP slot to the next non-NOP skips nothing that will later execute (phi copies).
5. Removing a fall-through JUMP does not make the arm run another block's later-inserted phi copies.
6. New jump targets carry is_jump_target (or every later reader recomputes it).
7. Switch table and asm goto targets left on NOP slots still reach the same code.
8. DCE after the rewrite is right with the construction-time ctx->cfg.
9. known_clean is true only if the four passes would change nothing.
10. Stopping the loop when only branch returns 0 is a loss of optimization at most.

**Checked by.**
1. NOTHING (lines 78-87 test only JUMPIF and backward JUMP) - bug
2. NOTHING
3. NOTHING
4. NOTHING (line 109 tests only for NOP) - bug, same report
5. NOTHING - bug, same report
6. NOTHING (line 112 sets only the operand; regalloc_phi.c: ra_resolve_phis rebuilds flags only when it has copies)
7. NOP falls through to the same instruction while no copies are inserted; with phis see 1
8. NOTHING
9. driver.c: tcc_ir_ssa_opt_run (lines 325-328, clean_at generations)
10. line 38; no rewrite depends on it

**Tried.**
1/4/5. out/min.c, out/i1.c, out/i4.c: hit.
2. out/ij.c, out/f.c: same; the dump shows v kept as a variable (no phi), and judge shows lines 84-93 not run: weak.
3. out/ag.c: IR dump only, v kept as a variable; not judged. out/g.c: same, lines 84-93 not run.
6. nothing aimed at it.
8. nothing aimed at it.

**Open.**  Line 40 (a second round of the fold loop) was not reported as run by any "same" program: the loop is barely exercised.
Whether IJUMP / asm goto functions can ever hold phis was not established from the code.  Conditions 6 and 8 unattacked.

## `tcc_ir_ssa_opt_guard_collapse`

- hash: 41a9051aba
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial wrapper forwarding directly to `tcc_ir_ssa_opt_guard_collapse_ex(ctx, 0, 0)`.

**Needs.**  None beyond the types.

**Checked by.**  `guard_collapse.c:24` (`return tcc_ir_ssa_opt_guard_collapse_ex(ctx, 0, 0);`).

**Tried.**  Ran in all 19 judged programs (2/2 lines).

**Open.**  Nothing in this wrapper (`guard-collapse-cleanup-under-switch-table.md` applies to `tcc_ir_ssa_opt_guard_collapse_ex`).
