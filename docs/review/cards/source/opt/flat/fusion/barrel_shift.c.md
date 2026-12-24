# source/opt/flat/fusion/barrel_shift.c

## `tcc_ir_barrel_shift_fusion`

- hash: bf769c38f1
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04; refreshed 2026-12-18
- kind: rewrites

**Says.**  It returns nothing: for every ADD/SUB/AND/OR/XOR/CMP it replaces an operand that is the single-use
result of an immediate 32-bit SHL/SHR/SAR/ROR by that shift's own source, records `(type<<5)|amount` in
`ir->barrel_shifts[consumer->orig_index]` and NOPs the shift.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The consumer's shifted operand is a vreg whose value is read: not memory at that address, not a stack slot.
2. The shift result vreg has exactly one definition, and it is the shift, located before the consumer.
3. The shift result vreg has exactly one use, this consumer's operand.
4. The shift's destination, the consumer's destination and the consumer's shifted operand are not INT64.
5. The shift amount is an immediate in 0..31.
6. A zero amount is fused only for SHL: ARM encodes LSR/ASR #0 as 32 and ROR #0 as RRX.
7. The two operands are exchanged only for ADD/AND/OR/XOR, where the exchange keeps the value.
8. The shift's source operand is a plain vreg value, not an immediate, a symbol or a dereference.
9. The shift's source vreg is not redefined between the shift and the consumer.
10. No jump and no jump target lies between the shift and the consumer, and the consumer is not a jump target.
11. The shift's source cannot change between the two through an aliasing write: it is neither volatile nor address-taken.
12. The consumer's other operand has a vreg, so rewriting the two slots drops nothing.
13. `ir->barrel_shifts` has an element for the consumer's orig_index.
14. Every later reader of the IR applies the shift recorded for the instruction it reads.
15. For an ADD fed by a SHL, a single-use result that reaches a memory address is left to the addressing selector (quality only: fusing it would still be right).
16. The shift is NOPed only together with recording the annotation, and the same shift is never fused twice.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or NOTHING.

1. 129, 136-137.
2. 140-142, 155.
3. 155.
4. 158-166 for the three operands it tests; NOTHING for the shift's src1 and for the consumer's other operand.
5. 168-173.
6. 181-182.
7. 113-123, 127, 234-235.
8. 194-196.
9. 222-225.
10. 211, 216-219; the map at 24-52 does not count a label that only `goto *p` or `asm goto` reaches: NOTHING for those.
11. 199-203.
12. 207-209.
13. 61-62 size the table; NOTHING bounds the write at 237.
14. `tccir_operand.c: tcc_ir_barrel_shift_at` (1287, bounds-checked on read) and its callers in codegen.c, known_ext.c, cross_jump.c, dead_def.c, self_store.c, irexec.c and the ssa/flat passes.
15. 74-107, 185-192.
16. 237-239.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 37 programs in `out/`, all judged "same" or invalid; the best coverage is 101 of 121 lines (`out/u4_swap_lval.c`), the worst 54 (`out/y2_wide.c`).
- Need 4, the two unchecked operands: `out/y2_wide.c`, `out/v1_guards.c`, `out/s3_narrow.c`, `out/t2_narrow.c`, `out/y3_narrow_ssa.c`. Every 64-bit candidate was refused at 160/163/165; no C shape gave a 32-bit shift a 64-bit source or a 32-bit consumer a 64-bit other operand, because the widening is a separate instruction.
- Need 10, the `goto *p` and `asm goto` labels: `out/m3_computed_goto.c`, `out/n3_computed_goto.c`, `out/q4_stmt_expr_goto.c` (rejected: clang will not jump into a statement expression). The fusion never fired in any of them, because the shift result has to be a single-definition temporary, which no label between the shift and its consumer can be given in C.
- Need 13, the unbounded write: read every `orig_index =` in the tree (put.c, frame_dfe.c, loop_ir_mutate.c, sret_nrvo.c, sra.c, sum_idiom.c, vectorize.c, sl_forward.c, load_combine.c, struct_arg_split.c, branch_thread.c, regalloc_entry.c, vrp.c). Each uses `tcc_ir_fresh_orig_index` or copies an existing index, so none can exceed `max_orig_index`.
- Needs 9 and 10, the jump half: `out/t1_call_between.c`, `out/u4_swap_lval.c`, `out/v2_branch_between.c`, `out/w1_branch_between.c`, `out/x1_branch_between.c`, `out/r4_cprop.c`, `out/t4_switch_goto.c`, `out/y4_loop_exit.c` put a call, a branch, a volatile store, a ternary or a switch in the other operand. The compiler always emitted the shift next to its consumer or if-converted the branch, so 217-221 and 225 were never reached; 214-216 and 222-224 ran and held.
- Need 11: `out/n1_addrtaken_local.c`, `out/n2_addrtaken_param.c`, `out/m1_addrtaken_local.c`, `out/m2_addrtaken_param.c`, `out/v1_guards.c` (a volatile local reaches 203), `out/y1_setjmp.c`. A call or store that changes the shift's source in the other operand of the consumer is unsequenced UB, so the guard was only attacked where the source is read once.
- Need 14: loops the later passes rewrite (`out/r1_loop.c`, `out/s4_loop2.c`, `out/u1_constsim.c`, `out/u2_unroll.c`, `out/u3_vec.c`, `out/y4_loop_exit.c`), compares feeding SETIF/JUMPIF (`out/r3_cmp_setif.c`, `out/q3_cmp.c`, `out/t4_switch_goto.c`), address arithmetic (`out/s1_addr.c`, `out/r2_addr.c`), narrow destinations (`out/m4_narrow_shift_dest.c`, `out/y3_narrow_ssa.c`).
- Known bugs met: none; no program hit one of the reports in docs/bugs/README.md.

**Open.**  What was not looked at or is not clear; or nothing.

- ROR (stype 4, line 151) is not reachable from C; no program produced one.
- Lines 149-151 are reported as not run in every batch although `asr` and `lsr` fusions are visible in the generated code (`out/q1_baseline.o`); the judge's line map and code.md seem to disagree there. Not resolved.
- Lines 217-221 and 225 (a jump, a jump target or a redefinition of the shift's source between the two instructions) were never reached, so needs 9 and 10 are attacked only in their non-jump half; see Tried.
- The whole function (55-246) and its helper (24-52) were read; no line range was left out. The x86_64 backend's use of the annotation was not read.

## `barrel_build_target_map`

- hash: b0234134fb
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Builds and returns a byte map `map[0..n-1]` marking every instruction index that is already flagged `is_jump_target` or targeted by a `JUMP`, `JUMPIF`, or `SWITCH_TABLE`.

**Needs.**
1. `n == ir->next_instruction_index`, and every `JUMP`/`JUMPIF` target `t` in `[0, n)` is marked.
2. Every `SWITCH_TABLE` entry `table->targets[j]` and `table->default_target` in `[0, n)` is marked.
3. Every other branch target (`asm goto` via `INLINE_ASM`, computed goto `&&label` via `IJUMP`, `SWITCH_LOAD`) already has `q->is_jump_target == 1` when `barrel_build_target_map` runs.

**Checked by.**
1. `barrel_shift.c:24,32-37` (`barrel_shift.c:66` passes `n = ir->next_instruction_index`).
2. `barrel_shift.c:38-50`.
3. `barrel_shift.c:30-31` relies on `q->is_jump_target`. **NOTHING** in `barrel_build_target_map` scans `tcc_ir_asm_goto_target` (`INLINE_ASM` is handled earlier by `tcc_ir_mark_hidden_targets`), `SWITCH_LOAD`, or `&&label` (`compact_nops.c:182-209` clears `is_jump_target` on all instructions without restoring `&&label` targets).

**Tried.**  `out/barrel_cgoto_switch.c` (`same`, 21/21 lines ran), `out/barrel_asmgoto.c` (`same`, 13/21), `out/barrel_cgoto_lost_jt.c` (`same`), `out/barrel_ijump_backedge.c`, `out/barrel_ijump_or.c`, `out/barrel_ijump_var.c`, `out/barrel_ijump_temp.c` (`same`): verified `compact_nops` does clear `is_jump_target` on `&&L0` in `barrel_ijump_*` (line 31 did not run), while `tcc_ir_barrel_shift_fusion` still skipped fusion because `has_ijump` kept `s`/`x` as `VAR`/`PARAM` slots rather than `TEMP`s.

**Open.**  If a `TEMP` ever holds a shift feeding a `&&label` block with no `JUMP`/`JUMPIF` after `compact_nops`, clearing `is_jump_target` on `&&label` plus missing `IJUMP` check in `barrel_shift.c:218` could let fusion cross the entry; not triggered in C tests because `IJUMP` functions keep variables off `TEMP`s.
