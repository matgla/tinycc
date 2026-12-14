# source/opt/flat/loop/backedge_phi_hoist.c

## `tcc_ir_opt_backedge_phi_hoist`

- hash: 95f81b95ff
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Post-RA, turns `CMP; JUMPIF c -> exit; ASSIGN*; JUMP body; exit:` into `CMP; ASSIGN*; JUMPIF !c -> body; exit:` (copies run on both paths, JUMP is NOPed).

**Needs.**
1. exit_target is the fall-through of the NOPed JUMP (only NOPs between).
2. Flags of the CMP (or the SUBS of a CMP/SUB pair) survive the copies: copies are mov/ldr/str, none spilled, none writes a CMP operand.
3. No copy dest holds a value the exit path still needs: no vreg use of the dest after exit_target before a redefinition, including uses reached via a backward jump or after a conditional redefinition.
4. No other vreg sharing the dest's physical register is live across the branch.
5. Jumps/switch entries into the copy run: retargeted to body_target only when every copy is a physical no-op; switch entries bail.
6. invert_condition(cond) is valid; body_target marked as jump target; jump-target flag of the old JUMPIF moves to first copy.
7. The ASSIGN copies' lowering never clobbers flags (no flag-setting movs, no multi-instruction sequences using CMP).

**Checked by.**
1. line 64-76.
2. 102-131 (spill), 133-141 (CMP operands), 82-98 (SUB latch); lowering of ASSIGN itself: NOTHING in this function (comment claim at 84-86).
3. 143-173 for the linear forward scan only; 186-211 covers shared registers; a use reachable only by a backward jump from the exit region, or a use hidden behind a conditional redefinition (scan breaks at the first def, 169-170): NOTHING in the scan, partly covered by the interval check 175-211 (dest's own interval is skipped).
4. 186-211 (tcc_ls_reg_held_by_other at i).
5. 224-272.
6. 274-276, 288, 326-327.
7. NOTHING.

**Tried.**
- 3 (backward use / conditional redefinition): a1, a2, a3, b1-b4 (outer loop reading the inner loop's carried var, goto re-entry, conditional redefinition after the loop): the pass either did not fire or SSA exit copies made the use explicit after exit_target (b1: T6<-T5 after exit), all same.
- 2/7 (types): c1 long long, c2 double, c4 char/short, c3 nine copies, h1 ten-register rotation (spills): same, pass bails or hoists physical no-op copies only.
- 5: e1, g3 (continue edges, goto out), g2 (switch in loop), e2 (two loops in a switch): same; lines 232-243, 246-263, 315-321 never ran.
- SUB latch (87-97): g1 (v-=3 latch) did not reach the path.
- Non-no-op copies (206-210): d3, d4, e2 reach 206 but bail at 214 or shape; no firing rewrite with a real mov seen.

**Open.**  Weak: the rewrite fired only with copies that are physical no-ops (lines 206-210 mostly not executed, 232-270 and 315-321 never). Not reached: the CMP/SUB latch branch (82-98), fall-through NOP scan (69-71), side-entry and switch-entry paths. Flag preservation by the ASSIGN lowering (cond 7) lives in the backend, not reviewed. No known bug from docs/bugs met.
