# source/opt/framework/opt_dsl_ssa.h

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
