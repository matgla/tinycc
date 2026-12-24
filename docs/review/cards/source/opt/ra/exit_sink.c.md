# source/opt/ra/exit_sink.c

## `ra_exit_sink_try`

- hash: d95decb4aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  Moves at most one pure 32-bit ALU instruction from a loop block E to the head of a single-predecessor exit block B that holds all reads of its result, and returns 1 if it did.

**Needs.**

1. B is entered only over the edge from E, counting switch, asm goto and computed goto entries.
2. I has run on every arrival at B.
3. The moved op has no effect but its result: no memory access, volatile, or flags input.
4. D has no other definition, including write-back and non-dest definitions.
5. Every read of D is in B.
6. No read of D in B comes before the insertion point.
7. No source of I changes between I and the edge: direct defs, write-back, asm, calls and stores to address-taken sources.
8. D is not a source of I.
9. The sunk op does not destroy flags that B, or code after B, still reads.
10. All index-based references (jumps, switch tables, labels, scopes) follow the insertion; the entering branch lands on the sunk op.
11. Side data attached to I (barrel shift and the like) moves with it.

**Checked by.**

1. 164; cfg.c: cfg_build_edges lists switch, asm goto and IJUMP edges.
2. 148, 184 (I is in E before its terminator), 159.
3. 186, 189, 195, 197.
4. 210-214 via ra_exit_sink_ref 84-91 for dest definitions. Write-back (LOAD_POSTINC/STORE_POSTINC base) is NOTHING in ref; it holds only because regalloc_post.c creates these after this pass.
5. 215-221; accumulator operand at 103-107.
6. 244 (inserted at B's first instruction).
7. 225-237 for dest definitions and asm; address-taken sources rejected by 74-75; write-back as in 4.
8. 205.
9. 173-182 checks only B's first non-NOP instruction. A later reader, or one in a successor of B, is NOTHING.
10. 246-252; loop_detect.c: tcc_ir_insert_instructions_before (jumps, switch tables); frame.c: tcc_ir_frame_scope_insert (labels, scopes).
11. 241 copies the quad, including orig_index and operand_base.

**Tried.**  All "same" (a.c to e.c in out/), so attacked, not guarded.

- 9: exit block repeating E's comparison after the sunk value (b.c f, g; d.c h): no miscompile. Lines 178 and 182 never ran, so no program had a flags reader at the head of B.
- 7: pointer post-increment after `q + 3`, rotated or updated sources, address-taken source changed by a call, 64-bit source updated (a.c, c.c z, e.c): same. Lines 234-236 (a source found redefined) never ran.
- 1/10: switch in the loop, asm goto, computed goto, nested loops with goto out, taken-edge exits (b.c, c.c, d.c): same. The taken path 249-252 ran from d.c and e.c.
- 4/5: parameter as D, multiple exits, shift-fused source, inline asm in E (c.c f, e.c): same.

**Open.**  Weak on condition 9 and on the source-redefined path: neither guard was seen to fire for flags (178) or a plain redefinition (234-236). I did not establish whether any pass before this one can leave flags live across a block edge, or whether write-back ops can exist this early other than by the grep of their creation site. `ra:exit_sink` was not switched off for a comparison run.

## `ra_exit_sink_op`

- hash: f4f33dab14
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: 1 for the nine plain integer ALU ops, else 0.

**Needs.**  none beyond the types

**Checked by.**  none (a "no" is always safe).

**Tried.**  nothing needed.

**Open.**  nothing.

## `ra_exit_sink_plain`

- hash: 5bb939b218
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: 1 for an immediate or a bare non-lval, non-local, non-symbol vreg operand.

**Needs.**  none beyond the types

**Checked by.**  irop_is_immediate answers "no" for lvalue-immediate addresses (tccir_operand.h comment), so no memory operand passes.

**Tried.**  a1/a3 sink loops ran all 5 lines.

**Open.**  nothing.

## `ra_exit_sink_ref`

- hash: 0486ef5e99
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies instruction idx against vreg: 0 none, 1 defines it, 2 reads it (a STORE through the vreg is a read).

**Needs.**  1. every def of the vreg is reported as 1 (or 2 only if harmlessly conservative)
2. every read is reported as 2: dest-slot reads, src1, src2, accumulator
3. NOP skipped

**Checked by.**  1. line 84-92 dest; implicit updaters (LOAD/STORE_POSTINC, asm outputs) are not reported as 1 here: asm is covered by the IR_HZ_ASM test in the caller (exit_sink.c:229), POSTINC does not exist before ra:exit_sink (only created at codegen, no POSTINC seen in the IR dumps of b1/b2).
2. lines 93-107; SLOT3 of SELECT/STORE_INDEXED is a cc/scale immediate, not a vreg; STORE_INDEXED/STORE_POSTINC dest reads are reported as defs (conservative: other_def, skip).
3. line 82

**Tried.**  a1,a3,b1,b2 (judged same); b1/b2 IR showed the source pointer bump is an explicit ADD def, correctly seen as a kill, so no sink happened there.

**Open.**  The mac accumulator lines (104-106) did run, in b2.c (judge: 22 of 23 lines, only 101 not run; corrected in verification 2026-12-09), with no difference; UMAAL accumulator is also written, not modelled as def.

## `ra_exit_sink_members`

- hash: cf2977f2e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the natural loop of back edge latch->header: header plus everything reaching the latch without passing the header.

**Needs.**  1. member[] has num_blocks bytes and stack has num_blocks ints
2. header dominates latch (caller)
3. each block pushed once

**Checked by.**  1. exit_sink.c:136-137 sizes, :114 memset
2. exit_sink.c:143 tcc_ir_cfg_dominates
3. line 124 member test before push

**Tried.**  a1,a3 ran it (all but the latch==header line 117).

**Open.**  a loop with two latches is handled per latch, not as a union; sinking stays sound because it does not depend on loop membership, only on single-pred exit block.

## `ra_exit_sink`

- hash: df761f80d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Entry: if the function has a back edge, rebuild the CFG and apply up to 16 single sinks; returns the number of passes that changed the IR.

**Needs.**  1. caller rebuilds CFG/SSA after a change (regalloc_entry.c:3455-3461)
2. fresh CFG and dominators each pass (IR changed)
3. null cfg is freed safely

**Checked by.**  1. regalloc_entry.c:3457-3461
2. lines 273-278
3. tcc_ir_cfg_free(NULL) returns at 382

**Tried.**  a1,a3 (sinks fired, judged same); a2 (setjmp, unclean: hosts disagree).

**Open.**  whether the pass cap of 16 leaves partial but sound state: yes, each pass is complete.
