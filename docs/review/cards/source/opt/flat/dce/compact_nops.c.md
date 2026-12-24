# source/opt/flat/dce/compact_nops.c

## `tcc_ir_opt_compact_nops`

- hash: b6774f76cd
- status: draft
- report: byte-store-merge-ignores-label-address.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Removes every NOP from the instruction array, renumbers the survivors, and returns how many it removed (0 when there is
nothing to remove).

**Needs.**
1. Only NOPs go; every other instruction keeps its order, its operands and its flags (unreachable, no_unroll, align_target, is_jump_target).
2. Every JUMP/JUMPIF destination is remapped.
3. Every switch-table entry and default target is remapped.
4. Every label position (label_pos: `&&L`, `asm goto`) follows its instruction.
5. Every frame object's scope end and scope start follows its instruction.
6. A target that was a NOP lands on the next surviving instruction (a NOP does nothing, so the next one is the same code).
7. A target at or past the old end (the epilogue) stays at or past the new end.
8. Afterwards every instruction that can be entered from somewhere other than the instruction before it has is_jump_target set: jump
   targets, switch-table targets, asm-goto labels, and labels whose address is taken.
9. A jump's new target is written into that quad's own operand slot only: two quads sharing an operand_base must not be remapped twice.
10. Index-keyed state this pass does not own (switch_heads triples, self_exp head/end, the lt_* lifetime records) is not left stale.
11. Nothing is allocated or left allocated when there is nothing to remove.

**Checked by.**
1. 53-63 (only a NOP gets -1, every survivor is copied whole).
2. 76-96.
3. 120-158.
4. 45 (tcc_ir_label_sync) and 208 (tcc_ir_frame_scope_remap re-anchors label_pos).
5. 208 (tcc_ir_frame_scope_remap, frame.c:417-461).
6. 94-108 (jumps), 114-126 (table entries), 140-146 and 154-173 (default).
7. 86-89, 128-130, 134-136.
8. 182-205 for jumps and switch tables, 209 for asm-goto labels; NOTHING for labels whose address is taken -- reported.
9. NOTHING.
10. NOTHING here; the consumers: switch_head.c:84-121 (sh_shape_ok) refuses a stale triple, infinite_self_recursion.c:800 only bounds-checks.
11. 28-29, 34-44, 66-71, 211 (69-70 is dead code: has_nops already proves removed > 0).

**Tried.**
- b7_bsm1.c, b7_bsm3.c, b7_bsm4.c: hit. Four constant byte stores of one word, an address-taken label at the second/third, or at a NOP in
  front of them: byte_store_merge folds them into one store before the label and the `goto *p` path writes nothing. New report.
- b1_postinc.c: hit, the known bug postinc-fuse-ignores-label-address.md (same lost flag, another consumer).
- b7_ag.c, b5_ag1.c, b5_ag2.c: same. The asm-goto twins of the two hits and of a NOP-anchored label are right at every level: line 209
  re-marks them.
- b2_sw1.c, b2_sw2.c, b2_sw3.c, b4_nopend.c: same. Switch-table entries and default, fallthrough into a NOP'd case, a jump to a NOP that
  is the last instruction (108), a jump to the epilogue (89); 84-85 of 95 lines ran.
- b1_bsm.c, b3_bsm.c, b3_mul.c, b3_ls.c, b3_cp.c: same. Other shapes of byte_store_merge, load/sink, mul+add and struct-field copies
  across an address-taken label.
- b4_xj.c, b4_xj2.c, b4_xj3.c: same. Two identical tails with an address-taken label inside the removed copy; cross_jump refuses the whole
  function (cross_jump.c:325).
- b6_smul1.c .. b6_smul4.c: same. An SBFX/SAR extension in front of the label and a MUL behind it, which smulxy_fusion would retarget.
- b1_tr.c, b5_tr1.c, b5_tr2.c: same. A self-call for tail_recursion with dead code in front of it (needs 10).
- b2_sw4.c: unclean, my own unspecified argument order in one printf; not used.
- TCC_DISABLE_PASS=byte_store_merge makes b7_bsm1.c right; TCC_DISABLE_PASS=sl_forward leaves the hit.

**Open.**
- Not run in any program: 29 (an empty function), 83 (a jump with a negative target), 127, 130, 137-142, 145-146, 157, 164-169, 172-173
  (the switch-table NOP-target and epilogue fallbacks); 197-204 did run.
- Need 10: self_exp head/end is never remapped by anyone and tail_recursion only bounds-checks it; I could not make tail_recursion fire
  (no self-call was inlined). switch_heads is not remapped either, but sh_shape_ok rejects a stale triple, so only a missed
  optimisation is likely. The lt_* records hold instruction indices too; not looked at.
- Need 9: no pass found that copies a JUMP/JUMPIF quad with a shared operand_base (the only quad copy is ra/umaal_fusion.c:277, an SHR),
  so there was nothing to attack; not proven impossible.
- regalloc_phi.c:938-956 rebuilds is_jump_target the same way, so fixing this function alone does not fix the late ra passes.
