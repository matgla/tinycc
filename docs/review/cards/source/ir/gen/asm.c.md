# source/ir/gen/asm.c

## `tcc_ir_inline_asms_ensure_capacity`

- hash: 81e08a0f1e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows ir->inline_asms to at least `needed` entries (doubling from 8) and zeroes the new tail.

**Needs.**  1. new_cap >= needed
2. the new tail is zeroed and capacity updated
3. needed does not overflow int

**Checked by.**  1. lines 23-25 (loop).
2. lines 27-28.
3. NOTHING; needed is count+1, bounded by asm statements per function.

**Tried.**  3: not reachable in practice (billions of asm statements).

**Open.**  nothing

## `tcc_ir_asm_add`

- hash: 8e323b25e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Copies an inline asm block (string, operands, labels, clobbers) into ir->inline_asms, marks already-resolved goto targets as jump targets, clears leaffunc, returns the id.

**Needs.**  1. counts valid and string present (checked 37-44)
2. capacity for the new entry (46)
3. operands non-NULL when nb_operands+nb_labels>0 (65-66; line 71 reads operands[i] only when nb_operands>0)
4. every label target is marked is_jump_target: resolved ones here (79-81), forward ones by block.c label definition (next_insn_is_jump_target) and later by tcc_ir_mark_hidden_targets
5. func_has_asm_goto set when labels exist (58)

**Checked by.**  1. 37-44. 2. 46. 3. 65 and callers (tccasm.c). 4. 79-81, block.c:1546, mark_targets. 5. 57-58.

**Tried.**  none reached: asm goto with two labels, forward targets, one resolving only by asm jump (out/t1.c): ran correct at -O0 (the first judge 'o0' was a wrong `// expect: 7`: f(4,0) jumps to A, 4+2 = 6; the expect line was corrected to 6 and the judge gives `same`).

**Open.**  Backward-label path (label_jind captured at parse time) only read, not run at all levels.

## `tcc_ir_asm_put`

- hash: 3178891533
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Emits TCCIR_OP_INLINE_ASM carrying the id as src1 immediate and clears leaffunc.

**Needs.**  1. id refers to an entry added by tcc_ir_asm_add
2. tcc_ir_put result unused is fine (no failure path)

**Checked by.**  1. caller tccasm.c:2185-2225 passes the id from add. 2. tcc_ir_put errors via tcc_error.

**Tried.**  none

**Open.**  nothing

## `tcc_ir_add_inline_asm`

- hash: 66ae5a9025
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Records an inline-asm block in `ir->inline_asms` via `tcc_ir_asm_add` and stores `out_join` only when the statement has both label and output operands.

**Needs.**
1. An invalid `ir`, `asm_str`, or operand/output/label count must not write `ir->inline_asms[id]`.
2. `out_join` is stored as non-zero only when both `nb_labels` and `nb_outputs` are non-zero, matching `tcc_asm_emit_inline`.

**Checked by.**
1. `asm.c:109` (`id >= 0 && id < ir->inline_asm_count`, after `tcc_ir_asm_add` returns `-1` for `!ir` or errors on invalid counts).
2. `asm.c:110` (`(nb_labels && nb_outputs) ? out_join : 0`); `source/frontend/tccasm.c:2919` (`out_join && nb_labels > 0 && nb_outputs > 0`).

**Tried.**  `out/asm_goto_out.c` (`same`, 5 of 5 lines ran).

**Open.**  none

## `tcc_ir_put_inline_asm`

- hash: 2b3cfa46fc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Legacy wrapper calling tcc_ir_asm_put.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `tcc_ir_asm_goto_target`

- hash: 0da08474f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the instruction index of label `label` of an INLINE_ASM quad, or -1 if q is not asm, id/label out of range, or the label was never noted.

**Needs.**  1. q->op is INLINE_ASM and id in range (118-120)
2. label in range (122)
3. -1 means only 'no more labels' to callers that loop to the first -1 (mark_targets:152, dls:272, sl_forward:1068); an unresolved label in the middle would end the scan early
4. label_jind current (updated by tcc_ir_asm_label_note)

**Checked by.**  1. 118,120. 2. 122. 3. NOTHING: labels are all defined before opt, else the front end errors. 4. tcc_ir_asm_label_note.

**Tried.**  3: asm goto with two labels at -O1 (out/t1.c): both honoured; could not make a label unresolved in a valid program.

**Open.**  Whether a label defined in a discarded (dead) region can resolve to -1.

## `tcc_ir_asm_label_note`

- hash: 716fa4b2d5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the final jind of the asm-label with id `sym` in every asm goto operand naming it.

**Needs.**  1. sym is a check-label id (ASM_LABEL_ID_VALID, 135)
2. all asm blocks seen so far are updated (loop over a and k)
3. asm blocks added later get the jind from the parser (add:79)

**Checked by.**  1. 135. 2. 135-139. 3. tccasm.c operands, not in this file.

**Tried.**  none

**Open.**  Forward-reference of a label used in a later asm after definition: not run.

## `tcc_ir_mark_hidden_targets`

- hash: 5e9c8a920d
- status: draft
- report: frame-rpo-ignores-asm-goto-edges.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Re-sets is_jump_target on every instruction that an asm goto label resolves to (after passes moved or removed instructions).

**Needs.**  1. run after every pass that renumbers instructions (callers: compact_nops:209, regalloc_phi:956; other renumbering passes not checked)
2. func_has_asm_goto set (148)
3. loop ends at first label returning -1 (see goto_target 3)
4. target index < next_instruction_index (153)

**Checked by.**  1. compact_nops, regalloc_phi only (the open reports list passes that ignore asm goto entry). 2. asm_add:58. 3. NOTHING (see goto_target). 4. 153.

**Tried.**  1/3: no program beyond out/t1.c; known open reports cover passes that do not consult this.

**Open.**  Other renumbering passes (insertion/deletion outside compact_nops) not audited. The loop (lines 150-154) never ran: under out/t1.c only the early return at 148 ran (its callers compact_nops / regalloc_phi did not reach a function with asm goto).
