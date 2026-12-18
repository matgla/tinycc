# source/opt/ssa/loop/loop_bottom_test.c

## `lhd_try_backedge`

- hash: 5409ae1f2b
- status: draft
- report: lhd-asm-goto-label-on-backedge.md
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03; refreshed 2026-12-18
- kind: rewrites

**Says.**  For a loop `H: prefix; CMP; JUMPIF exit; body; JUMP H`, copies prefix+CMP before the back-edge JUMP and turns the JUMP into the inverted JUMPIF to the body (bottom test); returns 1 if it rewrote.

**Needs.**
1. be is an unconditional JUMP back to a header hi < be. (That it is the last one to hi is profit only: other jumps to hi still find the old header.)
2. The instructions hi..jif run in a straight line when control comes from the back-edge. (An entry into the middle of the header from elsewhere is harmless: the old header stays.)
3. Every way into the old JUMP (branches, switch arms, asm goto labels, label addresses) must now enter the copy, not the JUMPIF.
4. The header prefix may be copied: the copy runs in place of the header, so the number of reads and writes does not change; what matters is that the copy is the same operation: barrel shift, volatile, alignment and bit-field annotations, the 4th operand slot.
5. Header TEMPs: read only inside the header, none read before it is defined; the copy renames them.
6. Control reaches the old exit when the copied test fails.
7. Positions taken before the insertions are corrected after them.
8. The inverted condition is exact for a CMP.
9. Array bounds (16 prefix, 8 onto) are respected.
10. The flags of the copied CMP are what the body or the exit would read if they read flags at all.

**Checked by.**
1. 790, 820.
2. 838, 858-860 (marked labels), 847 (no jump among the allowed ops).
3. 797-818 for JUMP/JUMPIF and switch, behind the gate `is_jump_target`; caller 2826-2834 refuses label addresses and IJUMP; asm goto label: **NOTHING** (known report).
   The gate itself trusts that every pass before keeps the flag: **NOTHING** here.
4. 847-849, 910-913, 922-932, lhd_src_ok/lhd_dest_ok; 1013, 1063 (4th slot), 1065 (annotations).
5. 933-935, 941-961, 969-984, 1050-1059.
6. 869, 986, 1026-1033, 1076-1082.
7. 1026, 1033 (exit_target), 1038 (onto), insert_instr_at (jumps and tables); hi, jif and body_start lie before be.
8. 864-867; only CMP is accepted (842), so no unordered outcome.
9. 813, 847.
10. The copy ends in the same CMP.

**Tried.**
- 3 (asm goto): a1.c, a2.c: hit, the known report.
- 3, 7 plain C, `while (n-- > 0)` with continue, with a switch whose arms continue or are empty, with 8 and more continues: out/s2_a.c, out/s2_e.c: same; the onto lines (1038-1039, 1070) and the switch refusal (801-806) ran.
- 6, exit elsewhere than behind the loop, void function, nested loops, loops in switch arms: out/s2_d.c: same; 1078-1082 ran.
- 8, 4: 64-bit, unsigned, narrow, wrapped `n--`, read through pointers: out/s2_b.c: same. Address-taken variable and parameter, goto into the body: out/s2_c.c: same.
- 4, packed 64-bit, signed narrow, bit-fields: out/s2_f.c, out/s2_e.c: same.
- 3, sweep: 4058 corpus files at -O1 and -O2; a jump that lands on a JUMPIF after ssa:loop_header_dup occurs only in 3 programs (batch1/ssa_opt_expose_sym_loads/out/r21.c and r9.c, batch2/tcc_ir_codegen_cmp_jmp_set/out/a3.c), and each has the same jump in the same function already after ssa:loop_bottom_test, so this function created none

**Open.**  The first reading's claim that no plain C reaches the rewrite was wrong: the six programs run 155 to 167 of the 199 lines, the rewrite included.
Not run by any: 982 (a TEMP read outside the header), 911-932 (refusals), 1025, 1032 (pool full).

## `lbt_skip_nops`

- hash: b7071bc361
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The index of the first non-NOP instruction at or after `i`, or `n` (`next_instruction_index`) when there is none.

**Needs.**
1. `i` must not be past `n`, and a result equal to `n` must be read as "no instruction", not as an index.
2. A caller that uses the result as "where control can enter" must not skip a NOP that is a jump target.

**Checked by.**
1. line 97 (`i < n`); the callers pass `hi + 1` (line 490, `hi < be`), `jif + 1` (line 510, `jif < be`) and `be + 1`
   (line 542, compared against `exit_target`, and `exit_target > n` is refused at line 507).
2. NOTHING in this function; `lbt_try_backedge` tests `jif_q->is_jump_target` (line 498) but not the NOPs between the
   header CMP and the header JUMPIF, while `lhd_try_backedge` does test them (`loop_bottom_test.c:858-860`).

**Tried.**  No program for 2: a jump target on a NOP between a header CMP and its JUMPIF cannot be written in C — the
frontend emits the two together and no pass puts a label between them.

**Open.**  Whether any pass can leave a NOP carrying a jump target between a header CMP and its JUMPIF; if one can,
`lbt_try_backedge` lets control reach the JUMPIF without the CMP.

## `lbt_operand_reusable`

- hash: 405918a58c
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the CMP operand may be evaluated a second time by the tail test — an immediate, a register value, or a
direct local VAR that is not volatile — and 0 otherwise.

**Needs.**
1. An immediate operand that names memory (an lvalue immediate, `*(T *)0x4000`) must be refused.
2. An operand with no vreg must be refused.
3. A direct local VAR read must be refused when the access is volatile.
4. A direct local VAR read must be refused when the *variable* is volatile although the access carries no mark.

**Checked by.**
1. `irop_is_immediate` answers no for an lvalue immediate (`source/ir/tccir_operand.c:1821`), so it falls through to 2.
2. lines 110-111.
3. line 124 (`tcc_ir_access_is_volatile`).
4. NOTHING — line 124 tests the access mark only; `lhd_src_ok` (line 736) also calls
   `tcc_ir_operand_names_volatile_var`, and `lhd_try_backedge` adds `tcc_ir_instr_access_is_volatile` on the whole CMP
   (line 912) where `lbt_try_backedge` has nothing.

**Tried.**  `out/q1_volatile_bound.c` (`volatile int *vend` as the loop bound, judged same): the pass **fires** — the dump
shows the tail `CMP P0,V0` at index 8 re-reading the volatile local, so 4 is not covered: the duplicated read is a visible
extra access, not an output difference, because the tail test reads exactly the value the header's next execution would
read. Nothing can change `vend` between the two reads, so no program can turn it into a judgeable difference.

**Open.**  Whether `tcc_ir_access_is_volatile` is ever set on a CMP's direct-local-VAR operand; if it is not, condition 3
is dead as well and the whole volatile half of this predicate is missing.

## `lbt_defines_vreg`

- hash: 0f4de031d4
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when instruction `q` writes vreg `v`: an ordinary dest, a direct local VAR dest, or the base of a
post-indexed access.

**Needs.**
1. `v` must be a real vreg.
2. Every write of `v` must be seen: a dest, the base of LOAD_POSTINC/STORE_POSTINC, and an inline-asm output.
3. A dest that dereferences a pointer (`*p = x`) must not count as a definition of `p`.
4. A write to a vreg the quad does not name (an inline asm's outputs) must count.

**Checked by.**
1. lines 134-135.
2. lines 136-141 (post-indexed) and 142-146 (dest).
3. lines 147-149: an lval dest counts only for a VAR with a local (STACKOFF) operand.
4. The frontend emits an asm output as its own `ASM_OUTPUT` quad whose dest is the vreg (`out/p2_asm_body.c` dump:
   `0008: P0 <-- `), which line 144 sees; a clobbered register or a `"memory"` clobber names no vreg.

**Tried.**  `out/p2_asm_body.c` — an inline asm with `"+r"(q)` in the body: the loop is refused, because the `ASM_OUTPUT`
quad is a second definition of the walk vreg (judged same).

**Open.**  Nothing.

## `lbt_is_memory_op`

- hash: 373f49fb70
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the op touches memory: LOAD, STORE, the indexed and post-indexed forms, BLOCK_COPY.

**Needs.**  None beyond the types — a "no" only makes `lbt_body_profitable` refuse the loop.

**Checked by.**  Lines 154-156. `SWITCH_LOAD` is not listed and does not branch (it loads a value from a data table,
`source/ir/tccir.h:506`), so leaving it out costs a loop, never correctness.

**Tried.**  None — trivial.

**Open.**  Nothing.

## `lbt_body_is_straight_line`

- hash: c2ef4c1e35
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when no instruction in `[from, to]` can leave the block other than by running off `to`.

**Needs.**
1. Every op that branches, returns, traps or calls must be listed.
2. An op that may branch without being one of those must be refused: INLINE_ASM carries `IROP_A_MAY_BRANCH`
   (`source/ir/op_props.c:131`) and an `asm goto` in the body leaves it.
3. A hidden entry into the middle of the range needs no test: from any point of the body the tail test decides what the
   header test would have decided.

**Checked by.**
1. Lines 168-177 (JUMP, JUMPIF, IJUMP, SWITCH_TABLE, RETURNVOID, RETURNVALUE, TRAP, FUNCCALLVAL, FUNCCALLVOID).
2. NOTHING — INLINE_ASM is not in the list, and `out/q2_asmgoto_in_body.c` shows the pass bottom-testing a body that
   contains an `asm goto`.
3. No test here; `lbt_try_backedge` tests `is_jump_target` only on the back-edge (480) and on the header JUMPIF (498).

**Tried.**  `out/k1_goto_mid.c` — a `goto` into the middle of the body, judged same (condition 3). `out/q2_asmgoto_in_body.c`
— an unconditional `asm goto` in the body that leaves the loop, judged same: the pass fires and the tail test it inserts is
never reached. `out/j3_asmgoto_eq.c` — an `asm goto` label on the back-edge, refused at line 480, judged same.

**Open.**  An `asm goto` in the body whose label is inside the body: not run; by the argument of condition 3 it should be
harmless, but the tail test is then reached from a point the header test never saw.

## `lbt_body_profitable`

- hash: 946d15e870
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the body holds a memory access and exactly one `X <- X ± #imm` on a value the header test compares, and
that bump is the value's only definition in the body; it also returns the walk vreg and the bump's index.

**Needs.**
1. The bump must be a constant-stride self-update of a compared value, with register operands.
2. No other instruction of the body may write the walk vreg — the copy forwarding reasons from "P is written once, at
   `bump_idx`".
3. Exactly one such bump.

**Checked by.**
1. Lines 199-215 (ADD/SUB, immediate src2, `dv == vreg(s1)`, `dv == vr1 || dv == vr2`); line 203 refuses an lval dest or
   src1.
2. Lines 223-225, through `lbt_defines_vreg`.
3. Line 217.

**Tried.**  The shape decides: `out/h1_param.c`, `out/i1_walkparam.c`, `out/c4_idxstore.c` and `out/j1b_cgoto_eq.c` (the walk
in a parameter or in an iv_strength_reduction TEMP) are rewritten; `out/h4_two.c` and `out/i2_endparam.c` (the walk in a
local VAR, whose bump dest is an lval operand) are refused at line 203 — a missed walk, not wrong code.

**Open.**  Nothing.

## `lbt_feeds_address`

- hash: 78e246d43f
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the SHL/MUL at `i` produces a value that is added into an address the body dereferences or uses as an
indexed base or index.

**Needs.**  Profitability only — a "no" lets a scaled-index loop be bottom-tested at level < 3, which costs cycles, never
correctness. What the "yes" must mean:
1. the scaled value must reach an address slot through an ADD of the body;
2. an ADD whose dest is memory or has no vreg counts as feeding an address;
3. an address slot is a deref, LOAD_INDEXED's src1/src2 or STORE_INDEXED's dest/src2 — never the loaded or stored value.

**Checked by.**  1: lines 238-247. 2: lines 236-237 and 247-248. 3: lines 266-268.

**Tried.**  None — a wrong answer here only moves the level gate at line 534.

**Open.**  A scaled index reached through a SUB (`a <- base SUB t`) is not seen (line 241 tests ADD only): a performance gap.

## `lbt_body_has_scaled_index`

- hash: c974b3622a
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the body has a register-scaled access: an indexed op with a register index, or a SHL/MUL that feeds an
address.

**Needs.**  Profitability only.
1. An indexed op with an immediate index is `[rn,#imm]` and is not scaled.
2. The open `t <- i SHL #k; a <- base ADD t; *a` form must be recognised as well as the fused one.

**Checked by.**  1: lines 289-291. 2: line 293, through `lbt_feeds_address`.

**Tried.**  None — profitability only.

**Open.**  Nothing.

## `lbt_walk_is_postinc_shaped`

- hash: 7808e27e2c
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the body dereferences the walked vreg itself, or a register copy of it made before the bump.

**Needs.**  Profitability only (the level < 2 gate at line 536).
1. Only accesses before the bump qualify: the fused form is `*P; P <- P + k`.
2. A copy counts only when it is a plain register-to-register ASSIGN of the walk vreg.
3. The dereferenced operand must be a pointer deref of a vreg, not a frame slot or a symbol.
4. The alias list must not overflow.

**Checked by.**  1: line 309 (`i < bump_idx`). 2: lines 313-319. 3: line 324. 4: line 317 (8 entries).

**Tried.**  `out/j1b_cgoto_eq.c` and `out/h1_param.c`: the body's access reads a TEMP copy of the walk (`T0 <- P0`), the alias
is recorded at 316-318 and the pass fires — the same copy `lbt_forward_body_copies` then folds away.

**Open.**  Nothing.

## `lbt_operand_slot`

- hash: 1909e7ce3c
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  The address of operand slot `which` of `q`, or NULL when the op has no such slot.

**Needs.**
1. Slots 0/1/2 must follow the pool layout dest, src1, src2.
2. Every vreg-carrying fourth slot must be reachable.

**Checked by.**
1. Lines 346-352 — the layout `write_instr_at_nop` writes (`source/opt/flat/loop/loop_ir_mutate.c:110-115`).
2. NOTHING — line 354 returns the fourth slot for MLA only, while UMAAL, SMLABB/SMLABT/SMLATB/SMLATT and FMA/FMS/FNMS
   also carry a vreg there (`source/ir/op_props.c:30-41, 84-86`).

**Tried.**  No program: the only caller is `lbt_forward_body_copies`, whose copy is a TEMP copy of an integer walk, which
cannot be the accumulator of a multiply-accumulate, and those ops are produced by the ARM generator after this pass (the
file says so at line 130 for the post-indexed forms).

**Open.**  Whether any op with a vreg in slot 3 exists at this point of the pipeline; if one does, the `confined` and
`redefined` scans of `lbt_forward_body_copies` (lines 421-429, 439-448) miss it.

## `ssa_opt_loop_bottom_test`

- hash: d871ed8f17
- status: draft
- report: lbt-cgoto-label-on-backedge.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  Bottom-tests every back-edge of the function whose body has the walk shape, and returns how many it rewrote.

**Needs.**
1. A function that takes a label address must not be rewritten: `insert_instr_at` does not renumber a computed-goto
   target, and a label anchored on the back-edge JUMP loses its anchor when `write_instr_at_nop` reuses that slot.
2. A function with `asm goto` labels must not be rewritten, or the label must be re-anchored.
3. After a rewrite the scan must resume behind the new tail test and must not skip a real back-edge.
4. The number of rewrites must be bounded.

**Checked by.**
1. NOTHING — `ssa_opt_loop_header_dup` bails at `loop_bottom_test.c:1204`; this entry (591-621) has no such test, and
   `lbt_try_backedge` asks only `jmp_q->is_jump_target` (line 480), which a `&&label` label does not set.
2. The back-edge case is caught by line 480, because `tcc_ir_asm_mark_targets` marks an `asm goto` target.
3. Line 612 (`scan = i + 2`): with an exit jump the instruction at `i + 2` is a forward JUMP and is refused at line 484;
   without one, `i + 2` is the old successor.
4. Line 603.

**Tried.**  `out/j1b_cgoto_eq.c` — a `&&label` on the back-edge JUMP: **hit** at -O1, -O2 and -Os (see
`lbt-cgoto-label-on-backedge.md`); the pass is the culprit, with `TCC_DISABLE_PASS=ssa:loop_bottom_test` the IR is left
untouched. `out/j2_cgoto_nz.c` and `out/p3_extra_trip.c` take the same label with flags that make the stale branch
harmless, `out/n1_switch_be.c` (a switch arm on the back-edge), `out/p1_label_copy.c` (a label on the forwarded copy),
`out/p4_label_bump.c` (a label on the bump) and `out/j3_asmgoto_eq.c` (an `asm goto` label on the back-edge) are all
judged same.

**Open.**  Nothing.

## `lhd_op_allowed`

- hash: 4d325b3a9b
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the op may stand in a header that `loop_header_dup` copies in front of the back-edge.

**Needs.**
1. No op that branches, calls, returns or traps.
2. No op the copy cannot recompute in place of the header's next execution.
3. A store through a pointer must be refused by the caller.

**Checked by.**
1. The list at 692-707 holds none of JUMP/JUMPIF/IJUMP/SWITCH_TABLE/RETURN*/TRAP/FUNCCALL*/INLINE_ASM; SELECT and LEA are
   out, so no flags consumer and no address-taken object enters the copy.
2. The same list: every entry is a value computation or a store.
3. `lhd_try_backedge` applies `lhd_dest_ok` to every prefix dest (line 925), and `lhd_drop_repeated_guards` refuses an
   lval dest of the code it walks back over (line 1173).

**Tried.**  None — the list is closed and a "no" is always safe.

**Open.**  Nothing. The pass these gate (`lhd_try_backedge`) has an open report in this file,
`lhd-asm-goto-label-on-backedge.md`, which is not about this predicate.

## `lhd_is_copy`

- hash: c4ef1e1b18
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the instruction is a plain copy of a constant, a register or a direct local VAR — the form SSA and
constant folding remove from the copy as they remove it from the header.

**Needs.**  Cost only: a wrong answer changes how many header instructions are copied, never what they compute. What the
"yes" must mean:
1. the source is a value, not a symbol address and not a deref through a pointer;
2. source and dest have the same type, and neither is 64-bit or complex;
3. the dest is a register or a direct local VAR.

**Checked by.**  1: lines 722-727. 2: line 720. 3: the caller — `lhd_try_backedge` line 925, through `lhd_dest_ok` (this
function does not look at the dest at all).

**Tried.**  None — cost only.

**Open.**  Nothing.

## `lhd_src_ok`

- hash: 7e96c15729
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the operand may be read again by the tail copy — which is what the header would have read at that point.

**Needs.**
1. An immediate is always fine.
2. An lval operand must not be a volatile access.
3. An lval operand must not name a volatile variable.

**Checked by.**  1: line 734. 2: line 736 (`tcc_ir_access_is_volatile`). 3: line 736
(`tcc_ir_operand_names_volatile_var`). An lvalue immediate is not `irop_is_immediate`
(`source/ir/tccir_operand.c:1821`), so it takes the volatile tests; the caller adds
`tcc_ir_instr_access_is_volatile` on the whole instruction (lines 912, 931).

**Tried.**  None — the three tests are all present, unlike `lbt_operand_reusable`.

**Open.**  Nothing.

## `lhd_dest_ok`

- hash: b0860d3feb
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.**  1 when the destination is a register value or a direct non-volatile local VAR; a store through a pointer is
refused.

**Needs.**
1. A dest with no vreg must be refused.
2. A dest that dereferences a pointer, names a global or is a parameter's home must be refused.
3. A direct local VAR dest must not be volatile, by either test.

**Checked by.**  1: lines 743-745. 2: lines 748-749 (type VAR and a local operand). 3: line 750, both volatile helpers.

**Tried.**  None — `lhd_try_backedge` applies it to every prefix dest (line 925).

**Open.**  Nothing.

## `lhd_drop_repeated_guards`

- hash: c4ce664d6e
- status: draft
- report: lhd-guard-drop-asm-goto-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  NOPs a `CMP a,b; JUMPIF c->X` that straight-line code reaches after an identical pair which did not branch, and returns the number dropped.

**Needs.**
1. Control reaches the second CMP only through the first JUMPIF falling through: no jump or switch entry in between.
2. No hidden entry (asm goto, computed goto) in between.
3. The first JUMPIF reads the flags of the matched CMP.
4. Same target and same condition.
5. a and b denote the same value: same kind, vreg or immediate.
6. a and b are read with the same width and offset.
7. Nothing in between redefines a or b, or writes their memory.
8. Neither compare has a barrel shift.
9. Removing a CMP removes no volatile read.
10. No later instruction needs the flags of the removed CMP, or the earlier flags survive up to it.

**Checked by.**
1. 1120-1138, 1144, 1148-1150, 1164, 1179 (switch lines 1132-1137 never ran in my programs).
2. Computed goto: 1204-1209 (`ssa_opt_loop_header_dup`). asm goto: NOTHING (bug, see report). setjmp re-entry: a call is not in `lhd_op_allowed` (688).
3. 1182-1188.
4. 1179-1180.
5. 1189, `lhd_same_operand` 1094.
6. NOTHING (`lhd_same_operand` compares neither btype nor offset).
7. 1164 (`lhd_op_allowed`), 1173 (any lval dest or same vreg).
8. 1150, 1188.
9. 1150 for the removed CMP; 1105 for lval VAR operands.
10. NOTHING.

**Tried.**
- 6: `(int)v` then `v` on long long; `(signed char)v` and `(short)v` after `v` (wd.c): same.
- 6: union members at other offsets and widths, `*(short *)&v` before `v` (un.c): same.
- 2: `out/ag.c` (asm goto entering between two equal guards): hit, -O1/-O2/-Os `106 106 6`, right with TCC_DISABLE_PASS=ssa:loop_header_dup: lhd-guard-drop-asm-goto-entry.md.
- 10: repeated `==` and `<` guards with a ternary and arithmetic between and after (fl.c): same. No program with a second flag reader after the removed JUMPIF was confirmed in IR.

**Open.**
- 6 and 10 were attacked, not guarded. I did not check in the IR that wd.c or un.c produced two compares with equal vreg and different width or offset.
- The volatile cases and switch-table entries were not run.

## `lbt_forward_body_copies`

- hash: 9897314da9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For each `T <- P` (P = walk vreg, T a TEMP) before the bump in a straight-line loop body, renames the later body uses of T to P and turns the copy into a NOP.

**Needs.**
1. The ASSIGN is a plain register copy of P: no dereference on either side.
2. T holds all of P: same width and signedness, and the source operand is not a narrower view of P.
3. P is not written between the copy and any use of T (bump, other instruction, asm output, store to an address-taken P).
4. No use of T reads P after the bump.
5. T is not redefined after the copy inside the body.
6. T is not read outside the body.
7. T is not read in the body before the copy (a value carried from the previous iteration).
8. No path enters the body between the copy and a use of T that gets T from another definition.
9. Every operand that can name T is rewritten (all vreg slots, asm operands included).
10. Per-access facts (dereference, type, volatile) stay on the rewritten operand.
11. A NOP-ed copy that is a jump target or the loop head stays a valid target.

**Checked by.**
1. 387
2. 396 compares T with the source operand, not with P's own width: NOTHING for a narrow view of a wider P. At the default level the walk has to be dereferenced (536), so it is a pointer.
3. 403, 407-410, and `lbt_body_profitable` (one self-bump, no other def). Calls: `lbt_body_is_straight_line`. Address-taken P: NOTHING here; it relies on such a P not appearing as a non-lval register (387 and the bump match).
4. 447-451
5. 442-445 (also refuses STORE_INDEXED with T as base: conservative)
6. 416-431
7. NOTHING (416 skips the body, 434 starts at c+1)
8. NOTHING
9. 421-423, `lbt_operand_slot`; asm operands appear in the IR as ordinary src/dest slots (seen in dumps)
10. 461 changes only the vreg of the operand
11. 464 leaves the slot in place; 577 and 584 of the caller (`lbt_try_backedge` pointer-walk path) mark body_start a jump target and put align_target on the first real instruction (`lbt_skip_nops`)

**Tried.**  The judge's results were "same" except b.c and c.c, which are "missed" (0 of 63 lines ran: the pass never reached this function for them); each condition below is attacked, not guarded.
- 2: narrow counters and casts of an int counter (b.c): the dump shows no change by this pass, so it proves nothing about 2.
- 3: asm "+r"(p) in the body (c.c): P gets a second def and the loop is refused. An address-taken P was in d.c only in a function that was invalid (clang timeout) and was removed, so it was not tested.
- 4: copy made after the bump (g.c `first`): left alone. A valid program with a use of T after the bump was not found (the one written was unsequenced, rejected).
- 7: none of the dumps showed a TEMP read before its def; no program could be written for it.
- 8: `goto` into the middle of the body (h.c `into`): same.
- 9/10: asm input and asm goto in the body (e.c, h.c), volatile pointer walk (e.c), 64-bit, short, struct-pointer walks (d.c, e.c, i.c), p[1]/p[0] with LOAD_INDEXED (h.c): same.

**Open.**  Lines 393-397, 409-411, 426-427, 432, 444-445, 448 and 452 never ran in any judged program, so the refusal paths are untested. Levels above the default (integer-counter walks, scaled index) were not tried; condition 2 matters most there.

## `lbt_try_backedge`

- hash: cc91290d99
- status: draft
- report: lbt-cgoto-label-on-backedge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For a `CMP; JUMPIF exit; straight-line body; JUMP header` walk loop, it replaces the back-edge with a copy of the CMP and
a JUMPIF on the inverted condition to the body (plus `JUMP exit` when the exit does not follow), returning 1; else 0.

**Needs.**
1. `be` is a JUMP backwards to a CMP followed (past NOPs) by a forward-exiting JUMPIF.
2. No branch, switch entry or asm goto enters at the back-edge JUMP.
3. No `&&label` enters at the back-edge JUMP.
4. Nothing reaches the header JUMPIF without its CMP.
5. The condition has an exact inverse for the flags this CMP sets.
6. The body is non-empty and every path that reached the back-edge reaches the tail test. Entries into mid-body are harmless.
7. Re-evaluating the CMP operands has no extra effect (no volatile, no deref) and gives what the header would read.
8. The copied CMP means the same as the original: no annotation keyed on `orig_index` is lost.
9. Every reader of the header CMP's flags (in the body or at the exit) gets equal flags from the tail CMP.
10. All instruction-index references past the inserted slots are renumbered, and a fall-out of the tail test reaches the old exit.
11. A failed insert leaves a valid program.
12. Forwarding: the walk vreg has no write between copy `T <- P` and each replaced use (including inline asm).
13. Forwarding: T has no use that the NOPed copy fed other than those replaced: none outside the body, and none in the
    body before the copy (a loop-carried T).
14. Forwarding: the copy does not change width or signedness.

**Checked by.**
1. 476, 484, 488, 494, 507
2. 480 (flag re-derived for jumps, switch tables and asm goto by `compact_nops.c: tcc_ir_opt_compact_nops`)
3. NOTHING (open report)
4. 497
5. 502; that CMP is never a floating compare here is assumed, not checked
6. 511, 525. INLINE_ASM is not in the list at 168-177; an `asm goto` leaving the body still behaves the same
7. 516 (`lbt_operand_reusable`, lines 108-124)
8. 522 for barrel shifts; the other tables in `tccir.h` (shift64, zero_half64, bfi, fp_contract) are not for CMP
9. NOTHING explicit; holds because the copy has the same operands and the JUMPs between do not set flags
10. 507, 550/557 (`insert_instr_at`: jumps, switch tables, frame scopes), 542; label anchors see 3
11. 550-558 (only NOPs inserted and copies already forwarded, which is valid by itself)
12. `lbt_forward_body_copies` 403-411, 451; for inline asm writing P: NOTHING (`lbt_defines_vreg` looks at dests only)
13. 416-432 for outside the body; use before the copy: NOTHING (the scans at 434 and 454 start at c+1)
14. 396

**Tried.**  Programs in out/, all judged "same". The IR dumps show which functions were rewritten.
- 9: a.c `setcc` (comparisons in the body repeating the header's), rewritten.
- 6: b.c `into` (goto into mid-body), d.c `ag` (asm goto leaving the body), both rewritten.
- 10: d.c `two` (exits not adjacent, two loops), rewritten; d.c `far`, `sw` not rewritten, so switch entries next to the
  inserted slots are untested.
- 12: a.c `asmw` (`"+r"(p)` in the body): NOT rewritten, proves nothing.
- 13: a.c `lag` (`prev = p`) not rewritten, b.c `lagi` not rewritten; b.c `idx` and c.c `carry` rewritten at -O2, but with
  no use of a copy temp ahead of its copy. The condition was never really attacked.
- 2: a.c `duff` (case label on the back-edge): not rewritten, as expected.
- 7, 14: c.c `volb` (volatile bound), `wide` (64-bit stores), e.c `fill` (byte stores).

**Open.**  Weak on forwarding: no program produced the shapes for 12 or 13. I know of no C source that makes a TEMP copy of the
walk pointer live across iterations. Lines 489-503, 523, 526, 551 and 558 (refusals and failed inserts) mostly never ran.
The -Os profitability paths were not looked at. Helpers were read only as far as correctness of this function needs.

## `lhd_is_temp`

- hash: 59e40df4f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a non-negative vreg of type TEMP.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `lhd_vreg_listed`

- hash: b917640511
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear membership test of vr in list[0..n).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `lhd_rename_src`

- hash: b9d8d094ba
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites a TEMP source operand to the newest renamed copy in r (searched last to first); other operands untouched.

**Needs.**
1. Only TEMP vregs are renamed (VAR/PARAM carry state across iterations).
2. Later entry in r wins, so a re-defined temp maps to its latest copy.
3. Operand flags (lval, type) survive irop_set_vreg.

**Checked by.**
1. line 776 lhd_is_temp.
2. line 778 reverse scan.
3. irop_set_vreg only changes position and vreg_type (tccir_operand.c:1967); flags kept.

**Tried.**  p1.c made the pass copy a header (ssa_opt_loop_header_dup 1220-1223 ran) and ran 4 of 8 lines here, but no source was a renamed TEMP: lines 778-782 did not run in any program.

**Open.**  Whether an is_lval TEMP source (deref of a pointer temp) is renamed correctly depends on the caller's temp ordering; not examined.

## `lhd_same_operand`

- hash: 235e364f9a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when two CMP operands provably hold the same value: same register or direct local VAR, or same plain immediate.

**Needs.**
1. Same tag, lval, local and llocal bits; no symbol.
2. Immediates are equal and not lval.
3. Register operands: same non-negative vreg.
4. An lval operand is a direct non-volatile local VAR (memory read of a TEMP could differ).
5. The value is unchanged between the two CMPs (caller).

**Checked by.**
1. line 1096-1097.
2. line 1100.
3. lines 1101-1103.
4. lines 1104-1105.
5. ssa lhd_drop_repeated_guards: walk-back lines 1164-1174 (dest vreg != a/b vreg, no lval dest, so no STORE, only allowed ops).

**Tried.**  out/p5.c (verifier: `a < b || a < b` and `p[i] > a || p[i] > a` in a loop, a repeated `if (a >= b) goto out;`): same, 7 of 11 lines (judge: 1098-1100, 1103-1105 not run). Before it: p1-p4 (repeated `if (a<b)` in and around loops, address-taken var, volatile local) never ran this function: the compiler did not leave a repeated guard in the shape the pass needs (the licm_field_ptr copy), so 1094-1106 have no coverage.

**Open.**  Operand type/width (btype) is not compared, only vreg; I believe the same vreg implies the same width. Lines 1098-1100 and 1103-1105 (the immediate compare, the lval-VAR return) were not run by any program.

## `ssa_opt_loop_header_dup`

- hash: 675b8394cd
- status: draft
- report: lhd-asm-goto-label-on-backedge.md, lhd-guard-drop-asm-goto-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass driver: refuses functions with label addresses, IJUMP or no back-edge, then rewrites up to LHD_MAX_REWRITES back-edges via lhd_try_backedge and drops repeated guards; returns the count.

**Needs.**
1. No computed goto / label address in the function.
2. A back-edge exists.
3. Rewrite count is bounded.
4. `asm goto` labels do not name a moved JUMP or enter a dropped guard.

**Checked by.**
1. lines 1204-1208.
2. line 1209.
3. line 1213.
4. NOTHING (known: the two open reports).

**Tried.**  p1.c ran 20 of 23 lines, the rewrite path 1220-1223 included (a header was copied), output same; p2-p4 ran 16 of 23 (no rewrite).

**Open.**  Rewrite correctness lives in lhd_try_backedge (outside this group); scan = i+1 after a hit skips re-trying i, which looks intended.
