# source/opt/ssa/cfg/switch_fold.c

## `ssa_opt_switch_fold`

- hash: 3fa8c297d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Rewrites each SWITCH_TABLE with an immediate index into a JUMP to that table slot, drops phi operands on the
dead edges and from blocks that became unreachable, and returns the number of changes.

**Needs.**
1. The selector is a constant value, not a load through it.
2. The immediate is the normalized index (value - min), read with the right sign and width.
3. The table belongs to this instruction and its targets are current instruction numbers.
4. The chosen target is what the backend dispatch would reach, holes (default) included.
5. The new JUMP edge is an edge the CFG and the phis already have.
6. Every phi operand from this block into a block no longer reached is removed; those into the kept block stay.
7. Several table slots on the kept block (repeated phi operands for one predecessor) are harmless after the rewrite.
8. Reachability for phi pruning counts every entry (computed goto, asm goto, setjmp).
9. The table left behind, now with no dispatch, misleads no later reader of ir->switch_tables.
10. The stale cfg successor lists are only an over-approximation for later passes of the same round.

**Checked by.**
1. switch_fold.c:67
2. switch_fold.c:90-93; frontend/gen/stmt/block.c (full-width switch value, bitfield extracted first)
3. switch_fold.c:71-79, 94; ir/regalloc_phi.c remaps all tables on insertion (other renumbering passes not audited)
4. switch_fold.c:91-93; frontend/gen/stmt/block.c fills holes with def_target
5. In range: ir/cfg.c (every table entry is a successor). Out of range (line 93): NOTHING; cfg.c gives the switch block
   no edge to default_target, so it rests on the range check making this path dead
6. switch_fold.c:40-48, 114
7. NOTHING in this function (rests on phi resolution accepting identical repeated operands)
8. ir/ssa.c: ssa_has_unsupported_ops (asm goto, IJUMP, SETJMP, NL_SETJMP get no SSA)
9. NOTHING
10. NOTHING (same practice as ssa:branch)

**Tried.**
- 5: pick() inlined with constants below, above and in a hole of the range (b.c): same. Not confirmed that line 93 was
  reached with the range check still unfolded.
- 7: Duff's device and `goto` back into a shared case label with swapped values (a.c duff, sw2; c.c g): same.
- 9: several folded switches with surviving case blocks and later passes (a.c, b.c, c.c): same.
- 10: chained switches, where a fold makes the next selector constant, in loops (c.c f; b.c h): same.
- 2: long long, signed char and unsigned selectors with constants (b.c g): same; not checked that these became tables.

**Open.** Lines 72, 75, 79, 95 and 100 never ran. Readers of ir->switch_tables in other passes were not audited for 9.
Only the file's own lines were counted by the judge; whether each attacked shape was folded was not checked per function.

## `sf_drop_dead_edges`

- hash: e6069642e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a SWITCH_TABLE being folded to a JUMP, removes from the phis of every table-target block (cases and default) except the kept one the operands that came from the switch's block.

**Needs.**
1. Every target index is mapped to its block only when in range (instr_to_block sized num_instrs).
2. The kept block's phi operands from from_block are not dropped (also when it is reached by several cases).
3. Every other target block loses all operands from from_block, once per slot (several cases, duplicates).
4. Phi operand shifting keeps the vreg use slots in step (done by ssa_drop_phi_edge).
5. A target equal to from_block (loop) is handled.
6. Only phi operands change: cfg succs/preds stay stale and the caller rewrites the op to JUMP.

**Checked by.**
1. switch_fold.c:42-45 (range and sb<0 tests).
2. switch_fold.c:45 (sb == keep_block skipped, compared by block, so duplicates of keep are covered).
3. switch_fold.c:40-48 loop covers all entries and default; branch.c ssa_drop_phi_edge while-loop removes every matching operand (idempotent).
4. branch.c:51-90 ssa_drop_phi_edge (use slot fixup), read only.
5. NOTHING (not built as a program: backward switch targets to the switch's own block).
6. switch_fold.c:104-110 caller; stale cfg is documented in branch.c, ssa_opt_prune_unreachable_phis follows.

**Tried.**
5. Loop with a constant-after-propagation switch in a loop body (a2.c h, a3.c q): same, but the target was never the switch's own block.
Programs a1.c (missed: the front end folds a literal selector, the function did not run), a2.c, a3.c (selector made constant through if/else phi; 10 of 11 lines ran; same): phis at shared case bodies, fall-through, negative min_val, two switches in sequence, switch in loop.

**Open.**  Weak: only 2 programs ran the function and none reached a self-targeting switch block. ssa_drop_phi_edge itself and ssa_opt_prune_unreachable_phis were not reviewed beyond a read. Line 43 (target out of range) never ran.
