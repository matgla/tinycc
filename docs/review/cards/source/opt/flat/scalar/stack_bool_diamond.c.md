# source/opt/flat/scalar/stack_bool_diamond.c

## `tcc_ir_opt_stack_bool_diamond`

- hash: bbaac190f8
- status: draft
- report: stack-bool-diamond-aliased-slot.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Folds `store slot,A; jump M; ... store slot,B; M: test_zero slot; jumpif EQ/NE T` into two direct jumps (A path and B path), NOPing both stores and the test.

**Needs.**
1. Shape: q_c store at merge-1 (or merge-2 + redundant JUMP merge); q_b is the only other jump to merge, directly preceded by store q_a.
2. Both stores and the reload are the same slot, and the stored values are immediates.
3. Reload reads exactly what was stored (same width, no truncation/extension of the immediate by the store size).
4. Nothing else reads or writes that slot's memory, directly or through an alias (address-taken object, pointer deref, call, other-offset overlap), before or after the diamond.
5. No other control entry into merge, merge+1 or the extra jump (jumpif, switch table, indirect jump).
6. JUMPIF q4 is not itself a jump target (post-rotation branch rewritten to an unconditional jump).
7. JUMPIF condition is EQ/NE of the reload against zero.
8. Targets: fall-through of q4 is merge+2 and unconditional jump targets stay valid after NOPs.

**Checked by.**
1. 48-60, 107-117 (shape); 2. 69, 73, 121, 123; 3. NOTHING; 4. 127-186 offset-equality scan only (a3.c breaks it);
5. 82-108 and 167-185 cover JUMP/JUMPIF only, so SWITCH_TABLE/IJUMP targets: NOTHING; 6. 42; 7. 78-80 (cond token); 8. 193.

**Tried.**
- 3: not tried (needs a union/narrow slot; IR from the front end seems to give same-width temps).
- 5: switch-table case landing on the merge not tried; no source shape found that retargets a case to a ternary-temp test.
- a1.c, a2.c (struct fields): missed, the pattern did not form (struct probably in vregs), no verdict.
- a4.c (&&/|| temps): missed.

**Open.**  Condition 4 is violated (see report). Conditions 3 and 5 unattacked. Coverage was weak: only a3.c reached the match; 3 of 4 programs hardly ran the function.
