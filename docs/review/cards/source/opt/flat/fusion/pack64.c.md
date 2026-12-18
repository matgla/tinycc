# source/opt/flat/fusion/pack64.c

## `tcc_ir_opt_pack64_from_stack_stores`

- hash: c18fa40d61
- status: draft
- report: pack64-stores-ignore-computed-goto-label.md
- by: claude-sonnet-5-5 and claude-opus-5-5 (second reading), 2026-12-03
- kind: rewrites

**Says.**  Rewrites an INT64 LOAD of a direct stack slot [A] into PACK64(lo, hi) when two INT32 STOREs to [A] and [A+4] precede it in the same straight-line region.

**Needs.**
1. The LOAD source is a real frame slot (no vreg spill-home alias, not an Addr/deref).
2. No other path enters between the stores and the LOAD, the LOAD included: jumps, switch table, `asm goto`, `goto *p`.
3. Nothing between a matched store and the LOAD writes any byte of [A, A+8): other stores (any width, any offset that overlaps), calls, asm, block copies.
4. The latest store to each half is the one matched.
5. Each stored value still has, at the LOAD, the value it had at its own STORE: not redefined directly, and not written through its address.
6. Stored values are 32-bit, and not read from memory at the store (non-lvalue); constants are allowed.
7. The new operand slots do not overlap other quads' slots.

**Checked by.**
1. lines 127-138 (tag, local, lval, no vreg).
2. lines 143, 156, 160-162 for jumps and `asm goto` (marked in `ir/gen/asm.c:81`). Switch case labels: the flag comes from the parser or from sl_forward's recount (`sl_forward.c:1112`). Label reached by `goto *p`: **NOTHING** (bug).
3. lines 164-169 and 199 for calls, asm, indirect, indexed, narrower and wider stores. Direct INT32 store at A-3..A-1, A+1..A+3, A+5..A+7: **NOTHING** (line 196 looks past it; bug).
4. lines 181, 188 (the scan goes backward, first hit wins).
5. lines 220-243, only after the **later** store: between the earlier and the later one **NOTHING** (bug). `V <-- x [STORE]` there ends the scan at line 199, an ALU result written to V does not. A write through the variable's address is a STORE through a pointer or a call: lines 164-199 end the scan. LOAD_POSTINC changing its base: NOTHING; not produced before this pass as far as seen.
6. lines 207-210.
7. lines 253-264.

**Tried.**
- 5, variable changed by MUL or `++` between the stores: out/s2_init_redef.c, out/s2_init_redef2.c, out/s2_first_wins.c (f): hit.
- 5, changed after both stores, in a loop, parameter, low word of a 64-bit variable: out/s2_first_wins.c (g, h, k), out/s2_store_after_vreg.c: right.
- 5, changed through its address or volatile: out/s2_vol.c: same.
- 3, packed member at A+2: out/s2_packed_overlap.c: hit. Through a later assignment (STORE_INDEXED): out/s2_overlap.c: same, the scan stops.
- 3, `+=`, `++`, byte, short, float, `__builtin_add_overflow` into a half: out/s2_slot_rmw.c: same.
- 2, `goto *p`: out/s2_goto.c, out/s2_goto1.c: hit. `asm goto` and switch table, also with a nested function (sl_forward off): out/s2_asmgoto.c, out/s2_switch.c, out/s2_switch_nested.c: judged "missed" with the right output; the LOAD is marked, so the function leaves at line 143.
- 6, constants, narrow parameters, address operands, dest equal to a half's source: out/s2_misc.c, out/s2_vol.c: same.

**Open.**  Nothing from the first reading. The shape that reaches the rewrite: a brace-initialised union local `{ .s = { x, y } }` and then the read of its 64-bit member; a member assignment other than at offset 0 becomes STORE_INDEXED and stops the scan.
- 2026-12-04 (Claude Opus 5.5): body changed (4d57d58e76 -> c18fa40d61) by 27207f9271 (each half checked from its own store: Needs 5) and 211ee8332a (break on a direct word store overlapping part of the 8 bytes: Needs 3); the computed-goto gap (Needs 2) is still open.
- 2026-12-04 (Claude Opus 5.5): `pack64-stores-value-redefined-between-stores.md` closed: fixed by 27207f9271; its test 991_pack64_half_redefined.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.
- 2026-12-04 (Claude Opus 5.5): `pack64-stores-overlapping-word-store-skipped.md` closed: fixed by 211ee8332a; its test 993_pack64_overlapping_word_store.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `tcc_ir_opt_pack64_implicit`

- hash: afd07ea284
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  For every 64-bit `OR` whose one operand is a single-def, single-use TEMP defined by `SHL #32` (64-bit dest, non-64-bit input) and whose other operand is not 64-bit, it rewrites the OR into `PACK64(other operand, SHL input)`, NOPs the SHL and returns the number of rewrites; it runs at every level, -O0 included (function_pipeline.c:280).

**Needs.**

1. The instruction is an `OR` and its result is a 64-bit value.
2. The SHL-side operand is a plain TEMP value: not an lvalue, not a symbol.
3. That TEMP has exactly one definition and exactly one use, and that use is this OR, so NOPing the SHL loses no reader.
4. The definition is `SHL` by the immediate 32 with a 64-bit destination.
5. The SHL's input has nothing above bit 31 that must survive, because PACK64 keeps only its low half.
6. The other OR operand has nothing above bit 31 that must survive, because PACK64 puts it in the low half: the OR must zero-extend it.
7. The SHL's input holds the same value when PACK64 reads it at the OR as when the SHL read it: nothing between the two writes it (a store to the variable, a store through its address, a call that writes it), and no read of it is moved past a volatile access or a call.
8. The SHL runs before the OR on every path that reaches the OR: its def precedes the use and no jump target between them is entered from elsewhere.
9. The OR's destination can be written as two 32-bit halves, lo first: in particular it is not a memory destination that one of the two sources reads.
10. The OR's SHL-side operand is read at the width the SHL wrote, i.e. its btype is the SHL destination's btype; a narrower btype on the use would make the OR read only the low half while PACK64 reads the pair.
11. Neither the OR nor the SHL carries a side-table annotation that changes an operand's meaning (`barrel_shifts`, `zero_half64`, `shift64_dead_half`, `bfi_params`), or PACK64's lowering ignores it.
12. The def-use table built once at 382 stays true while the loop rewrites instructions.
13. Quality only, not correctness: when both halves are compile-time constants the fold forfeits const_prop's literal.

**Checked by.**

1. 387-390.
2. 400-404.
3. 405-409.
4. 411-417.
5. 421-423; stricter than needed, since a 64-bit `SHL` drops the input's bits above 63 anyway.
6. 427-428 for the btype, and the zero-extension itself is done by the 64-bit ALU lowering (`arm-thumb-alu.c: thumb_emit_data_processing_mop64`, `s1_hi_zero = !src1->is_64bit`, `s2_hi_zero = ... !src2->is_64bit`), which is why a signed 32-bit low half is safe.
7. NOTHING.  The pass reads nothing between `shl_def` and `i`; the same author's `rot_source_stable` (`gens_fusion.c:19-38`) does scan that range for the analogous rewrite.
8. NOTHING in the pass.  Guaranteed by the frontend (`source/ir/vreg.c: tcc_ir_vreg_alloc_temp` allocates temps monotonically and the frontend emits each def before its uses) and by the passes before it: `switch_head` moves only the dispatch jump, and the flat `tcc_ir_opt_licm` has no caller.
9. NOTHING.  The sister pass tests `tcc_ir_op_dest_is_lval` (pack64.c:38); this one does not.
10. NOTHING.  Only the def's destination btype is tested (416), never the use's operand btype.
11. The pipeline order (`function_pipeline.c:256-286` runs before `regalloc.c:571 tcc_ir_barrel_shift_fusion` and `regalloc.c:1456 tcc_ir_opt_zero_half64`; `bf_insert_extract` writes `bfi_params` only when it rewrites the OR into a BFI).
12. NOTHING, argued: the fold takes one use away from the SHL's input and gives it back through the PACK64, and takes the OR's use away from a TEMP that 3 proved nothing else reads.
13. 432-437.

**Tried.**  32 programs through `judge`: 26 `same`, 6 `missed`, no `hit`, no `o0`, no internal error.  The fold itself is reached in every one of them: `-dump-ir-passes=all` shows `PACK64` after `ZZ2_shl32` at -O0 for the narrow shapes and at -O1/-O2/-Os for the 32-bit ones.

7. (nothing between the SHL and the OR may change the SHL's input) `h4_call_lo`, `l4_mem_call`, `n1_stmtexpr`, `p5_vol_order`: a call, a statement expression or a volatile read sits between the SHL and the OR and the fold still agrees.  `h3_loop`, `h6_ptr_loop`, `m3_union`, `p3_sink`, `q3_var_input`, `q4_mix`: the input is a global, a pointer target or a local that the same loop body rewrites.  `n2_volatile`: the input is `volatile` and is read once before and once after.  `n3_comma`: a comma operand between the two.  I found no valid C that puts a write there: the SHL and the OR are always two operands of one expression, so a write to the input in between is unsequenced, and every shape whose OR reads a stored result keeps the input in a TEMP read before the store (`b1_local`, `b2_global`, `b3_lval`, `b4_param` never fold at all, because their OR reads a VAR).
8. (def before use) every program above; none of the 40-odd dumps shows a TEMP used before its def, and no pass before the fold moves a def.
9. (memory destination) `d1_lval_dest`, `d2_clobber`: the frontend always computes into a TEMP and stores, and `store_inplace_arith` refuses an lvalue destination, so no OR with a memory destination reaches the pass; `i3_var_dest`, `m2_params`: VAR and PARAM destinations fold and agree.
10. (use btype) no program produced a narrower btype on the OR's operand than on the SHL's dest; `q2_two_shl`, `l2_two_shl` show the opposite case (both operands 64-bit) correctly refused at 428.
13. (constant guard) `q1_constguard`: const_prop has already folded the whole expression to a literal before the pass, so 435-436 never fired in any program.

**Open.**

- The judge's coverage counter disagrees with the compiler for this function: the same shape reports 11 of 50 lines (`missed`) or 37 to 40 of 50 (`same`); `-dump-ir-passes=all` with the coverage compiler shows the fold firing in both.  The six `missed` programs (`h3_loop`, `h4_call_lo`, `h5_narrow_mix`, `i2_repack32`, `i3_var_dest`, `i4_multi`) are the same shapes as the `j`/`l`/`m`/`p` programs, which judged `same`.
- 7, 8, 9 and 10 are unguarded in the code and I could not falsify them from C; a pass that later creates an OR reading a SHL temp across a store, or a memory destination, would break them.
- Not reviewed: `pack64_tautology.c` lines 250-300 (its forward substitution after it rewrites a PACK64 into an ASSIGN, which our folds feed at -O1 and up), and `tcc_ir_opt_pack64_from_stack_stores` (pack64.c:100-270) beyond its header.
- `a1_unsigned`, `a3_signed_hi`, `b1`-`b4`, `d1`-`d3`, `e1`, `e2`, `h1`, `h2`, `k1`-`k4`, `p2_bf_rmw` are in `out/` and were dumped for shape only, not judged.

## `tcc_ir_opt_pack64`

- hash: 38a9f2dcdd
- status: draft
- report: pack64-zext-source-read-at-or.md
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  Returns the number of folds; rewrites a 64-bit `T <- (ZEXT a) SHL #32 OR (ZEXT b)` into
`T <- PACK64 b a` and NOPs the two ZEXTs and the SHL.  The new instruction takes its operands from the
ZEXTs' sources, so the reads of `a` and `b` move from the ZEXTs to the OR.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The candidate is an OR whose result is a 64-bit integer written to a vreg, not to memory.
2. One operand of the OR is the result of `SHL #32` and the other the result of a ZEXT, and both are TEMP vregs.
3. Each of the three temps the rewrite deletes (shift result, high ZEXT result, low ZEXT result) is read exactly
   once, by the instruction that survives.
4. Each of those three temps is defined exactly once, so the definition the pass finds is the one reaching the use.
5. The definition of the shift is `SHL` with the immediate 32, and the definitions of the other two are `ZEXT`.
6. The shift is a 64-bit shift: with a 32-bit destination `x << 32` is 0 and there is no high half to pack.
7. Each ZEXT widens a value of at most 32 bits into a 64-bit destination, so PACK64's two 32-bit halves lose nothing.
8. The operand each ZEXT read still holds, at the OR, the value it held when that ZEXT ran: no redefinition of it
   and no write through its address on any path from the ZEXT to the OR.
9. The three definitions lie before the OR and dominate it.
10. The OR's second operand carries no fused barrel shift: the rewrite replaces both operands and would drop it.
11. The def-use count is complete, so "one use" means one: a temp read from the fourth operand slot (SELECT
    condition, indexed scale) is not counted as a use.
12. The three deleted instructions have no effect but their value (no flags set, no memory touched), so NOPing
    them is safe.
13. PACK64 and OR use the same three operand slots, so writing src1 and src2 in place cannot overflow the pool.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it, or NOTHING.

1. 31, 33, 35.
2. 46-51, 62, 64, 77.
3. 52, 69.
4. 54, 69.
5. 62, 64, 77.
6. NOTHING.
7. NOTHING.
8. NOTHING — report `pack64-zext-source-read-at-or.md`.
9. NOTHING.  56, 57 and 71 pass `n` as `before_idx`, so a definition that comes later in the function is accepted.
10. NOTHING.
11. NOTHING (`opt/analysis/du_chains.c:87-124`, another function).
12. `ir/op_props.c:50, 57` — SHL and ZEXT are `IROP_A_KNOWN` only: no flags set or read, no memory hazard.
13. `ir/gen/config.c:35, 79` — OR and PACK64 are both `{1, 1, 1}`.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

6. `out/p04_probe.c` (`f5`, `(uint32_t)((uint64_t)hi << 32)`): the 32-bit `SHL #32` is folded to `#0` before this
   pass, so no fold; a 32-bit shift by 32 is undefined behaviour in C, so I found no valid program that reaches
   the pass with one.  The destination width is checked by nothing here — the hole is real, the trigger is not found.
7. `out/p05_srcshape.c` (ten shapes: struct field, array element, bitfield, `?:`, sum, `__builtin_bswap64` of a
   short, `|` with zero, volatile local, plain local) — judged "same", 48 of 62 lines ran; every ZEXT there has a
   64-bit destination and a fresh 32-bit source.  `out/p02_narrow.c` and `out/p03_shapes.c`: "same", same coverage.
   The only ZEXT writer on ARM is `lbuild` (`frontend/gen/value/longlong.c:289`), which always builds a 64-bit
   destination from a 32-bit half; `detect_ll_ext_provenance` (`longlong.c:364-370`) rejects a 64-bit ZEXT source
   and this pass does not, but I could not produce one.
9. Nothing run: in every probe the three definitions precede the OR.  I found no C shape in which the OR reads a
   temp whose only definition is textually later — the front end keeps loop-carried values in VAR slots.
10. `out/p01_basic.c`, `out/p02_narrow.c`, `out/p03_shapes.c`: "same".  `ir->barrel_shifts[]` is written only by
    `tcc_ir_barrel_shift_fusion` (`backend/generators/regalloc.c:571`) and by the SSA loop const sim, both after
    this pass, so no OR carries a shift when it runs.
11. `out/p01_basic.c`, `out/p02_narrow.c`, `out/p03_shapes.c`: "same".  Every SELECT written before this pass
    carries an immediate condition (`opt/flat/cfg/if_convert.c:117, 455, 553, 634, 783`,
    `opt/flat/loop/loop_ir_mutate.c:170`) and every indexed scale is written with `irop_make_imm32`
    (`backend/arch/arm/ssa_opt_arm.c:691, 928, 1088, 1248`).
12. and 13. No program needed: both are properties of the opcode tables.

**Open.**

- Condition 8 is fixed only in the straight-line case I could build.  Whether the moved read can also be wrong
  across a join (a write to the source on a path from the ZEXT to the OR that is not straight-line) is not
  settled: every probe that splits the ZEXT from the OR with control flow also puts the OR's operand in a VAR
  slot, and the pass then refuses the fold.
- Conditions 6 and 7: no valid program found.  A flat pass that narrows a destination before `ZZ2_shl32` would
  open both; I did not find one.
- Condition 11 is a defect of `du_chains.c`, not of this function, and is latent: it becomes a miscompile the
  day a SELECT with a vreg condition or a vreg scale exists before this pass.
- Nothing in `tcc_ir_opt_pack64` was left unread; the function is 82 lines.

## `pack64_find_var_const_value`

- hash: df13b79fb6
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 and `*out_imm` iff at least one `ASSIGN`/`STORE` to `var_vr` exists in `[0, before_idx)` and all such instructions write the same immediate; used solely as a conservative skip guard inside `pack64_operand_resolves_const`.

**Needs.**  none beyond the types (only feeds `pack64_operand_resolves_const` to skip `pack64_implicit`, so a false positive only misses a pack fold and never miscompiles).

**Checked by.**  `pack64.c:282-306` (guarded skip-only helper; caller `pack64.c:443-444` passes `&dummy`).

**Tried.**  none (trivial skip-only guard; `out/sib_and_pack64_cov.c` and `out/pack64_u64x_cov.c` tested constant-half packing with `same`).

**Open.**  none

## `pack64_operand_resolves_const`

- hash: 51ca45fef4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Walks an operand's single-def `ASSIGN`/`LOAD`/`SHL`/`SAR`/`SHR` chain up to `budget` / 16 hops and returns 1 iff it resolves to a constant; used solely by `tcc_ir_opt_pack64_implicit` to skip packing when both halves are constant.

**Needs.**  none beyond the types (bounded by `hop < 16 && budget > 0`, shifts masked by `amt & mask`; only called at `pack64.c:443-444` to skip `pack64_implicit`, so over-approximation never miscompiles).

**Checked by.**  `pack64.c:316-377`.

**Tried.**  none (trivial skip-only guard; `out/sib_and_pack64_cov.c` and `out/pack64_u64x_cov.c` tested constant-half packing with `same`).

**Open.**  none
