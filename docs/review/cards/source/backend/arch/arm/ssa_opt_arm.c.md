# source/backend/arch/arm/ssa_opt_arm.c

## `ssa_gen_arm_fuse_shl_add_to_store_indexed`

- hash: 1749b832bc
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites `t1 = SHL(idx,#s); t2 = ADD(base,t1); STORE(t2,v)` (or a zero-offset STORE_INDEXED) into `STORE_INDEXED(base,v,idx,#s)` at the store and NOPs the SHL and ADD.

**Needs.**
1. SHL shift is an immediate 0..3 (the scaled form is encodable).
2. The SHL result is used only by the ADD, the ADD result only by the store, and the store's dest is that ADD result.
3. base is not an lvalue (a deref), and shl src1 (idx) is not one either, or its memory is unchanged to the store.
4. idx and base have the same value at the store as at the SHL / ADD: no definition on any path in between.
5. idx and base are not changed by a store or call through a pointer between SHL/ADD and the store (address-taken variables).
6. The ADD is a 32-bit pointer add and the SHL is a plain 32-bit shift (no narrow type wrap of t1).
7. The store's access marks (volatile, alignment) are carried to the new instruction.
8. The pool has room for the 4 operands; use lists are updated.

**Checked by.**
1. 371-375.
2. 383-386, 416-419, 435-437.
3. base: 407; idx: NOTHING (shl_src1 is never tested for is_lval).
4. 440 `arm_indexed_operands_hold`: single definition by name, or same block with no def in between.
5. NOTHING (single-def by name ignores stores through a pointer to an address-taken parameter).
6. NOTHING.
7. 463 `irop_carry_access_marks` (base only; not examined further).
8. 456-459.

**Tried.**
- 5: a1.c (index parameter written through pointer) and a2.c (base parameter) are hits, reported.
- 4 (loop, off computed before the loop, index changed in the loop): a3.c missed (13 of 87 lines), the fusion did not reach the interesting lines.
- 4 (index conditionally incremented, SHL and store in one block): a4.c same.

**Open.**
- 3 for idx with is_lval (memory index changed between SHL and store) not attacked; 6 (narrow SHL result) not attacked.
- a3 shape (single-def temps across a loop back edge) not covered by a proper run; by SSA dominance argument it is safe if the vreg is truly single-def.
- Condition 7 not examined.
- 2026-12-04 (Claude Opus 5.5): `store-indexed-address-taken-parameter.md` closed: fixed by b7360ddfee; its test 991_store_indexed_addr_taken_param.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `ssa_gen_arm_mla_zero_product`

- hash: f82610f117
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites a 32-bit MLA `dest = m1*m2 + accum` in which a multiplicand is the plain constant 0 into `ASSIGN dest <- accum`, at a fresh 3-slot pool entry, and drops the instruction's uses of the multiplicands.

**Needs.**
1. The instruction is an MLA with layout [dest, m1, m2, accum].
2. The arithmetic is 32-bit integer: dest and accum are neither 64-bit nor float64 (a pair or float would not be a plain ASSIGN of the low word).
3. The zero is a constant value 0, not an address or a memory read (an lval immediate is an MMIO address, not 0).
4. The other multiplicand is not read from memory: that read (volatile) must still happen.
5. No barrel shift is recorded for the instruction (the shift would be dropped).
6. Use lists stay right: the multiplicand uses are removed once per operand occurrence, the accum use stays for the ASSIGN (also when a multiplicand and accum are the same vreg).
7. The new operand slots exist and the old layout is not overwritten (a neighbour's base+2/base+3 must survive).
8. ASSIGN reproduces what MLA did with accum: its load width/sign if accum is an lval, and the truncation to dest's narrow type.

**Checked by.**
1. 1311, 1313-1317.
2. 1318-1320 (dest, accum 64-bit, accum float64; m1/m2 are not tested, but an int MLA has int multiplicands).
3. 1321-1322 (irop_is_immediate answers 0 for lval immediates, tccir_operand.c: irop_is_immediate_w; `!is_lval` repeated). Tag I64 with a nonzero low word is simply not matched (conservative).
4. 1325-1326.
5. 1327-1329 (uses the MLA's orig_index, which is the ADD's slot from the fusion, ssa_opt_arm.c line 119).
6. 1330-1334; use_def.c: ssa_opt_scan_instr_uses records one use per operand occurrence, so remove-one-entry is right.
7. 1337-1345 (fresh slots; pool.c: tcc_ir_pool_add grows the pool, so the capacity test at 1341 is dead).
8. NOTHING (relies on the ASSIGN lowering treating lval source and narrow dest like MLA's own operand loads).

**Tried.**
- 8: n1-n3 (d1.c) accum read as `*p` of uint32_t, uint8_t, int16_t with zero multiplicand; n10-n13 narrow dest/inputs (uint8_t, int8_t returns): same as hosts at all levels.
- 6: n5, n6 (d1.c): multiplicand and accum the same vreg; same.
- 4: p1, p2, p5 (e1.c): volatile multiplicand, volatile accum; line 1326 ran, same. Side-effect call results as multiplicand p3, p4: same.
- 2: q1-q5 (f1.c) 64-bit and double/float consumers of the MLA result; same (line 1320 not reached: such MLAs do not carry the zero).
- loops/chains: n15, p7-p9, q6-q8: same.
- 5: not reached by any program; the fusion itself refuses an ADD with a barrel shift (ssa_opt_arm.c 71-77), accum defined by a shift (n7-n9), so the guard looks unreachable in practice.
- a1.c, a2.c, b1.c: the zero was folded before the fusion, no MLA; "same"/"missed", prove nothing. A zero that survives to the MLA is made by `(uint32_t)((uint64_t)a >> 32)` (c1.c onward).

**Open.**  Lines 1333 (vi == NULL) and 1329 (barrel shift) never ran. Whether other passes keep per-instruction caches (value ranges, GVN tables, mem_ssa accum-read) of the MLA that the in-place op change does not invalidate was not reviewed. Weak on 8: no program with a narrow-typed lval accum and a narrow dest beyond n2/n3.

## `ssa_gen_arm_fuse_store_src_through_add_imm`

- hash: 51c57672ee
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04; re-reviewed 2026-12-15 (dropped closed always-inline-complex-param-loses-imaginary-part.md)
- kind: rewrites

**Says.**  When a STORE's value operand is a dereference of a TEMP that a single `ADD(base, #imm)` defines and
that only this STORE reads, it rewrites that ADD in place into `LOAD_INDEXED(base, #imm, scale=0)` and clears
`is_lval` on the STORE's source, so the load moves up from the STORE to the ADD and the pair becomes one
`LDR`; returns 1 when it rewrote, 0 otherwise.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The instruction is a STORE, and its value operand (src1) is a dereference of a TEMP vreg -- not a frame
   slot, not a symbol, not an operand without a dereference.
2. The dereference reads 8 or 16 or 32 bits of a scalar: not `INT64`, not `FLOAT64`, and not a value whose
   width or aggregate nature lives anywhere but `btype` (`is_complex`).
3. The TEMP has exactly one definition, that definition is this ADD, and the TEMP is read nowhere else -- its
   value stops being an address and becomes the loaded value.
4. The definition is an `ADD` of one plain (non-dereference) vreg base and one 32-bit immediate.
5. `|imm| <= 4095`, so that the fused access still encodes.
6. The ADD lies before the STORE, and between the two nothing can write the memory the load reads and nothing
   can enter or leave the range: no store, no call, no inline asm, no VLA, no setjmp/longjmp, no branch, and no
   join target.
7. The loaded value's width and signedness travel to the new destination, so that `LDRB`/`LDRSB` and
   `LDRH`/`LDRSH` are still chosen from the dereference.
8. The dereference's access marks (volatile, alignment, alias class) travel to the new base operand, which is
   where a LOAD_INDEXED carries them.
9. The ADD carries no barrel shift on its base operand, which the rewrite would drop.
10. The use-def chains stay true: the base is still read at the ADD's index, the TEMP is still read at the
    STORE's index.
11. The operand pool has room for the four new operands.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`),
or NOTHING.

1. 1240-1241, 1244-1247
2. 1250-1251 (`btype` only); NOTHING for `is_complex`
3. 1254-1261 (`def_count`, not `ssa_opt_def_total`: a phi definition is not excluded, but 6 keeps the ADD on
   every path that reaches the STORE)
4. 1264-1278
5. 1282-1283
6. 1298-1299 (order), 1308-1309 (join target), 1310-1327 (opcode list)
7. 1338-1340
8. 1342-1344
9. NOTHING in the function; `source/backend/generators/regalloc.c: run_post_ra_optimizations` runs
   `tcc_ir_barrel_shift_fusion` after `tcc_ir_ssa_regalloc`, which is where the SSA engine runs the target
   generators, so no ADD seen here carries one
10. by construction: the ADD already read the base at this index and the STORE still reads the TEMP, so no line
    is needed
11. 1346-1352

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- `out/b2_inline.c` (an inlined parameter bound to `q->b`, the only shape that reaches the function): word at
  +4, int at -1200, signed char at -300 -- same, 55 of 75 lines ran.
- `out/c1_offsets.c`: offsets +300, +4095, +4094, +4092, -4092, -4095, -2047 for signed/unsigned char,
  signed/unsigned short and int -- same, 55 of 75 lines ran; the negative offsets past -255 encode.
- `out/e1_more.c`: int at +4096 (bails at 1283), and a loop whose invariant LEA is hoisted while an aliasing
  store stays in the loop -- same, 27 of 75 lines ran.
- `out/c2_types.c`, `out/c3_complex.c`: float, double, long long, `_Complex` fields -- hit, but the imaginary
  part is already lost in the first IR, before any pass; with `TCC_DISABLE_PASS=gen:arm_store_add_imm` the
  final IR of the failing function is identical.  Reported as a frontend defect, not as this function's.
- `out/a1_cgoto.c`, `out/a2_cgoto_ai.c`: a `goto *p` target inside the range -- missed (7 of 75 lines): the
  label lands on the ADD itself, so the load is re-executed and nothing is wrong.
- `out/probe_rmw.c`, `out/probe_gvn.c`, `out/d1_guard.c`: looked for an op with an lvalue destination between
  the two, and for a GVN-shared address with a store, a call or a branch in between -- in every one of these
  shapes an earlier pass (`ssa:deref_indexed`, `ssa:load_cse`, `ssa:cprop`) turns the dereference source into
  a plain LOAD or ASSIGN before the generators run, so lines 1308-1311 and 1327-1329 never ran.
- `out/ref899.c` (the tree's own regression for the loop back-edge) was dumped, not judged.

**Open.**  What was not looked at or is not clear; or nothing.

- Condition 6 is attacked, not guarded: no judged program has an instruction between the ADD and the STORE
  that writes the loaded memory or enters the range, so 1308-1311 and 1327-1329 never ran.  I could not build
  such a program: the only producer of a dereference-source STORE I found (the inliner's parameter binding)
  puts the ADD and the STORE next to each other, and every attempt to separate them was undone by an earlier
  pass.
- `is_jump_target` is not set on a `goto *p` target (`source/opt/flat/memory/sl_forward.c:4172` says so), so a
  label of that kind strictly between the ADD and the STORE would let control in behind the hoisted load.  Not
  demonstrated: the auto-inliner refuses to expand into a function that takes a label's address, and with
  `always_inline` the label still lands on the ADD.
- Condition 2's `is_complex` half could not be attacked: the one producer of a complex dereference source is
  already wrong before this function runs (see the report), so no program shows this function losing a
  component that was there.
- 1251 (a 64-bit dereference source) never ran: the inliner binds a `long long` parameter with a plain LOAD.
- 1241, 1247, 1255, 1259-1261, 1265, 1271-1278, 1299 and 1352 never ran; they are read, not run.
- Not looked at: how the Thumb emitter handles a LOAD_INDEXED whose offset is below -255 (the sibling
  `arm_indexed_disp_ok` allows only -255); the judged offsets -300, -1200, -2047, -4092 and -4095 were right,
  so it copes, but the mechanism was not read.

## `ssa_gen_arm_fuse_mla_accum_through_add_imm`

- hash: 7fd26914a6
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Rewrites `t_lea = ADD(base, #imm); MLA dest, s1, s2 + *t_lea` into
`t_lea = LOAD_INDEXED(base, #imm, scale=0); MLA dest, s1, s2 + t_lea`: the load of the
accumulator moves up into the address-computing ADD's slot, and the MLA's accum stops being
a deref.  Returns 1 when it rewrote, 0 otherwise.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The instruction is an MLA whose 4th operand is the accumulator, and that accumulator is the
   memory read being fused.
2. The accumulator is a dereference of a TEMP vreg (not a frame slot, not a symbol).
3. Neither the accumulator read nor the MLA's result is 64-bit (LDRD needs 4-byte alignment,
   MLA has no 64-bit form).
4. The address temp has exactly one definition in the whole function, counting phi
   definitions, and that definition is the ADD.
5. The address temp is read exactly once, by this MLA.
6. That definition is an ADD of one register base and one 32-bit immediate.
7. The base operand is a plain register value, not a dereference and not a symbol address.
8. The immediate operand is a value, not an lvalue immediate (a read of a constant address).
9. The ADD carries no barrel-shift annotation on its register operand, and nothing else that
   the rewritten instruction would inherit through `orig_index`.
10. The ADD comes before the MLA in instruction order.
11. Nothing between the two writes memory, calls, branches, or is a join target, so the load
    may be read at the ADD's position.
12. The hoisted load reads at the dereference's width and signedness: the LOAD_INDEXED dest
    must carry the accum's btype and `is_unsigned`.
13. The dereference is one a single register load can express (not struct, not complex, not
    long double).
14. The index immediate is one the backend lowers correctly (or is rejected).
15. The access marks of the dereference (volatility, alignment proof, alias class) move onto
    the new base operand.
16. The load is not moved above another volatile access, nor above an instruction that can
    fault.
17. The ADD's destination is a plain vreg, not an lvalue, because it becomes the LOAD_INDEXED
    destination.
18. The use-def chains stay right: base's use at the ADD's index, the temp's def at the ADD and
    its single use at the MLA.
19. The operand pool has room for the four new operands.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it
(`file.c: function`), or NOTHING.

1. 1083 (`op == TCCIR_OP_MLA`), 1087 (`operand_base + 3`); the 4-operand layout is
   `source/ir/gen/config.c: irop_config[TCCIR_OP_MLA]`.
2. 1088-1094.
3. 1099-1104.
4. 1109 tests `def_count == 1` only; `def_phi_block` is never looked at, so a phi definition
   of the same temp is not counted (the general pass uses `ssa_opt_def_total`:
   `source/opt/ssa/memory/deref_indexed.c: di_single_def_single_use`).  Half ensured.
5. 1109-1112.
6. 1114-1127.
7. 1128 (`is_lval` and VREG tag).  `irop_is_local`/`irop_is_sym` on a VREG operand are not
   excluded, which is harmless: the base is read at the same instruction as before.
8. NOTHING.  1121-1124 look at the tags only, never at `imm_op.is_lval`.
9. NOTHING.  The siblings test it: 885-887 (`arm_addreg_base`), 1434-1436
   (`ssa_gen_arm_mla_zero_product`), `source/opt/ssa/memory/deref_indexed.c:235`.
10. 1151.
11. 1153-1177.
12. NOTHING.  1180-1198 keep the ADD's pointer-typed dest as the LOAD_INDEXED dest; the sibling
    retypes it at 1338-1340 and `irop_indexed_load_dest` exists for it
    (`source/ir/tccir_operand.h:299`).  The backend takes width and sign from the dest:
    `source/backend/arch/arm/thumb/arm-thumb-mem.c:801`,
    `source/backend/arch/arm/thumb/arm-thumb-emit.c: load_from_base`.
13. NOTHING for struct, `is_complex` and `is_ldouble`; 1102-1104 refuse only INT64/FLOAT64.
    `source/opt/flat/fusion/add_deref_fold.c:196-198` and
    `source/opt/ssa/memory/deref_indexed.c:132` refuse them.
14. 1131-1134 bound it to +-4095; correctness inside that range is the backend's:
    `arm-thumb-mem.c:791-802` calls `load_from_base`, which falls back to a register
    offset at `arm-thumb-emit.c:2643-2664`.  Only the benefit is lost below -255 and for a
    word offset that is not a multiple of 4.
15. 1183.
16. NOTHING.  1153-1177 allow intervening volatile reads and any instruction that may fault.
17. NOTHING.  `source/opt/ssa/engine/use_def.c: ssa_opt_quad_defines_value` (108-118) counts an
    lvalue dest as a definition, so `def_count == 1` does not imply it.
18. 1203-1211: nothing has to change, and nothing does; the comment there is right.
19. 1191.

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- Every program was judged; all eight came back `missed  0 of 73 lines of
  ssa_gen_arm_fuse_mla_accum_through_add_imm ran`: v1.c, b1_neg300.c, b2_volatile.c,
  b3_float.c, d2.c, e1_negword.c, e2_packed_word.c, e3_packed_short.c.  None differed between
  the hosts and any tcc level.  The function is never called: `ssa_opt_run_gens`
  (`source/opt/ssa/engine/driver.c:43-61`) calls only `gens[first[op]].fn`, and for
  `TCCIR_OP_MLA` the first table entry is `arm_mla_zero_product` (1582), not this one (1583).
- The shape this generator matches does form in real IR at the moment the target generators
  run: `out/d2.dump` has `T4 <-- P0 ADD #-1200` and, after `ssa:target_gens`,
  `T3 <-- P1 MLA P2 + T4***DEREF***` (also `out/d1.dump`).  So a runner fix would activate
  it; the offset -1200 is the window the earlier folds leave alone
  (`add_deref_fold` wants imm >= 0, `deref_indexed` wants k >= -255).
- 12 (`out/b4_schar_neg.c`, `out/v3.c`, `out/v4.c`, all three dumped at -O2; `out/m2_signed_char.c`
  and `out/m3_uchar.c` were written but never run): no program produced a narrow or
  differently-signed deref accumulator.  The
  frontend materialises a narrow read into a temp before the ADD
  (`out/b4_schar_neg.dump`: `T2 <-- T1***DEREF*** [LOAD]`), so the width/sign transfer that
  is missing at 1180-1198 could not be attacked.  Not guarded, not shown reachable.
- 13 (`out/b3_float.c`): a float accumulator becomes `FADD`, never an MLA, so no FLOAT32 or
  complex accumulator was found either.  Not guarded, not shown reachable.
- 14: `out/e1_negword.c` (word load at -1200 through the running LOAD-side fusion),
  `out/e2_packed_word.c` (word at offset 1), `out/e3_packed_short.c` (halfword at offset 1,
  signed and unsigned) all agree with the hosts at every level, which is the evidence for the
  backend claim in Checked by.
- 4, 8, 9, 16, 17: nothing could be run, because the function does not execute.

**Open.**  What was not looked at or is not clear; or nothing.

- The whole function is dead code in the compiler, as far as this review could reach: known
  bug `docs/bugs/ssa-run-gens-second-generator-per-opcode-never-runs.md`.  No program can
  produce a hit, so Needs 4, 8, 9, 12, 13, 16 and 17 are "attacked, not guarded" only in the
  sense that they were read, not run.  This card is weak for that reason: it is a review of
  the source, not of behaviour.
- Whether fixing the runner would make 12 matter is open: I found no way to get a narrow,
  unsigned, struct or complex dereference into an MLA accumulator.
- Whether the barrel-shift record of 9 can sit on an ADD that also has an immediate operand
  was not established; `load_combine.c:181-183` treats such a record on a LOAD_INDEXED as
  meaning "the index register is shifted", so a stale one would be read as a shift.
- Lines 1-1078 and 1215-1592 of `ssa_opt_arm.c` were read only where they guard the same
  conditions (the lines cited above).

## `ssa_gen_arm_fuse_shl_add_to_load_indexed`

- hash: 65f89365a2
- status: draft
- report: shl-add-load-indexed-moves-index-read.md
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  Returns 1 after rewriting `t1 = SHL(idx, #0..3); t2 = ADD(base, t1); t3 = LOAD(t2)` (or `t3 = LOAD_INDEXED [t2, #0]`)
into `t3 = LOAD_INDEXED(base, idx, #scale)` and NOPing the SHL and the ADD; returns 0 and changes nothing otherwise.

**Needs.**

1. The SHL's src2 is a plain 32-bit immediate in 0..3, the range of `LDR Rt,[Rn,Rm,LSL #imm2]`.
2. The SHL's dest is a TEMP vreg whose only use is one instruction, not a phi.
3. That instruction is an ADD and one of its two sources is the SHL's dest.
4. The ADD's other source (the base) is a plain address: it names no memory.
5. The ADD's dest is a TEMP vreg whose only use is one instruction, not a phi.
6. That instruction is a LOAD with the ADD's dest as its lvalue src1, or a LOAD_INDEXED with the ADD's dest as its base and #0 as its offset.
7. The base and the index hold at the LOAD what they held at the ADD / the SHL: no redefinition, and no store or call in between that writes the storage they name.
8. The index names no memory that a store or call between the SHL and the LOAD can write, and no volatile read of it is moved.
9. The ADD's dest is not read on a path on which the ADD did not run.
10. The access width and signedness survive the rewrite.
11. The access marks (volatility, alignment, alias class) of the replaced access end up on the new base.
12. The four new operand slots exist and overwrite no other instruction's operands.
13. The use lists stay right after the rewrite.
14. No side-table annotation of the SHL or the ADD (a barrel shift on the ADD's src2, shift64_dead_half, zero_half64) is dropped by the new instruction.
15. `base + (index << scale)` in 32 bits is the low half of the address the ADD computed.

**Checked by.**

1. 327-332.
2. 334-343.
3. 345-360.
4. 365 (`base.is_lval`).
5. 368-377.
6. 383-398; `out/x1_indexed_nonzero_off.c` (offset 4) was refused.
7. 401, through `arm_indexed_operands_hold` (`ssa_opt_arm.c`:286-309) with `arm_operand_single_def` (256-269), `arm_operand_addrtaken` (248-252), `arm_instr_defines_vreg` (273-280) and `ir_xform_range_preserves_memory` (`source/opt/util/xform.c`:32): right for a vreg that is redefined (`out/q4_baseparam.c`, refused) or address-taken (`out/s4_addrtaken_param.c`, refused), wrong for an operand that reads memory (see 8).
8. NOTHING.
9. 376: a phi use of the ADD's dest has kind `SSA_USE_PHI` and is refused; `out/s1_phidef.c` did not fuse.
10. 407-409 (`irop_indexed_load_dest`, `source/ir/tccir_operand.h`:299) and 386-389 for the #0 form.
11. 430-431 (`irop_carry_access_marks`, `source/ir/tccir_operand.h`:277).
12. 416-425; `tcc_ir_pool_add` always grows the capacity (`source/ir/pool.c`:129-143), so the test at 421 never fires.
13. 439-447, and `ssa_opt_nop_instr` (`source/opt/ssa/engine/rewrite.c`:22-56) drops the uses the NOP'd SHL and ADD had.
14. NOTHING.
15. No line; it holds by arithmetic (the low 32 bits of `(i << s)` are `(low 32 of i) << s`).

**Tried.**

8. Reported: `shl-add-load-indexed-moves-index-read.md` (`out/x4_minimal.c`, `out/r1_gsym_base_gsym_idx.c`, `out/r4_gsym_idx_nobranch.c`, `out/w3_gsym_idx_call.c`, `out/w4_ptr_temp_idx.c`, all judged hit); the store twin in `shl-add-store-indexed-moves-index-read.md` (`out/w2_store_twin.c`, hit).
14. No program: the flat barrel-shift fusion (`source/opt/flat/fusion/barrel_shift.c`:180-190) declines a SHL #1..3 on the src2 of an ADD whose result has one use, and the builder keeps the shifted operand in src2, so the ADD of this pattern could carry an annotation only if its base were a shift result — an integer address made by a pointer-to-integer cast, which cannot be written without depending on the size of a pointer.
15. No program: a 64-bit index that differs from its low half cannot be judged without depending on the size of a pointer.
Attacked and held, all `same`: 10 and 11 in `out/t1_narrow.c` (short and signed char, scale 1, fused), `out/x2_scale3_byte.c`, `out/u4_ll64.c` (64-bit dest), `out/v2_float_load.c`, `out/v3_memcpy_idx0.c` (the `LOAD_INDEXED #0` input), `out/t3_volatile_gsym.c` (volatile element).
Attacked, no rewrite reached: `out/s1_phidef.c` (9), `out/q4_baseparam.c` and `out/s4_addrtaken_param.c` (7), `out/x1_indexed_nonzero_off.c` (6), `out/u2_struct.c`, `out/v1_deref_idx_temp.c`, `out/v4_volatile_local_idx.c`, `out/w1_var_idx_call.c`, `out/x3_loop_backedge.c`.

**Open.**

- All of 321-460 was read, with the helpers 246-309, the dispatcher 1381-1387 and the generator table 1578-1588.
- 431 takes the access marks of a `LOAD_INDEXED #0` input from its dest, while `tcc_ir_instr_access_is_volatile` (`source/opt/util/volatile_access.c`:41-44) reads them from src1. `out/v3_memcpy_idx0.c` went through that path and was right, and a missing NONVOLATILE only makes a pass conservative, but a dest that carried ALIGN4_OK would not be.
- An lvalue IMM32 scale (`x << *(int *)2`) passes the tag test at 328 with the address as the scale; not writable portably, not judged.
- `out/x3_loop_backedge.c` (the index global changed on a back edge) never reached the rewrite, so that shape of 8 is untested.
- `TCC_DISABLE_PASS=gen:arm_shl_indexed` does not switch the generator off (`ssa_opt_run_gens`, `source/opt/ssa/engine/driver.c`:43-61, has no gate). The attribution to this function rests on the IR shape (SHL and ADD NOP'd, index = the SHL's src1, base = the ADD's other source) and on the judge's `irexec` verdict `ssa:target_gens`; the flat `ir_gen_indexed_memory_fusion` left every one of these programs unfused before that pass.

## `ssa_gen_arm_fuse_mul_add_to_mla`

- hash: d6648c8bbe
- status: draft
- report: mla-fuse-ssa-mul-result-two-defs.md, mla-fuse-ssa-drops-deref-of-product.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For `t = MUL(a, b)` whose one use is `d = ADD(t, c)`, turns the ADD into `d = MLA(a, b, c)` at the ADD's position and NOPs the MUL (32-bit only, ARM Thumb-2).

**Needs.**
1. `t` has exactly one definition, the MUL (a second definition, e.g. the other arm of a `?:` in a function that has no phi for it, would give the ADD a value the MLA does not compute).
2. `t` is read once, by this ADD, and nowhere else (no second ADD/asm/phi/table use, not `t + t`).
3. The ADD operand that names `t` is a plain value: not a fused load through `t` (`is_lval` / llocal).
4. The MUL is 32-bit and the ADD/accumulator are 32-bit too (the MLA lowers to SMLAL/UMLAL when its dest is 64-bit).
5. `a` and `b` have, at the ADD, the value they had at the MUL: a register source is not redefined on any path MUL -> ADD (a temp with one def; a PARAM/VAR checked through the CFG, incl. loops, joins, MUL after ADD in layout).
6. A memory source of the MUL (`*p`, global, stack slot) is not written, and no join/call/volatile access lies between MUL and ADD; an address-taken PARAM/VAR likewise.
7. The accumulator is read where the ADD read it (nothing to prove: the MLA stays at the ADD), and a shift that the backend folds into the ADD's operand (barrel shift recorded for the ADD, or the accumulator's def is a SHL/SHR/SAR) is not lost.
8. The 4 operand slots of the MLA are fresh pool slots (the ADD's three are not enough, the next instruction's would be overwritten).
9. The use lists stay right: the MUL's source vregs get a use at the ADD, `t`'s use is removed, its `def_instr` cleared.
10. The backend MLA lowering accepts every operand shape this builds (immediate factor or accumulator, symbol-address accumulator, spilled/dereferenced operands, dest equal to a source) — not decided here.

**Checked by.**
1. NOTHING (line 113-114 test only `use_count`; `ssa_opt_def_total(vi)` is not asked). -> mla-fuse-ssa-mul-result-two-defs.md
2. ssa_opt_arm.c lines 113-123 (`use_count != 1`, `kind != SSA_USE_INSTR`, `op != ADD`); `t + t` counts two uses.
3. NOTHING (lines 134-139 compare `irop_get_vreg` only). -> mla-fuse-ssa-drops-deref-of-product.md (the flat `ir_gen_mla_fusion` has it too: mla-fusion-flat-drops-deref-of-product.md)
4. line 126 (MUL dest INT64) for the MUL only; the ADD's dest width and the accumulator's width: NOTHING, but no program reaches it (see Tried).
5. lines 186-187 with `mla_source_holds` (lines 40-100: def_total <= 1 at 47; CFG walk back from the ADD stopping at the MUL, ADD's own block rescanned for loops, 59-62 for MUL after ADD in one block; defs seen by `mla_instr_defines` 27-34).
6. lines 180-182 (`ir_xform_operand_reads_memory` + `ir_xform_range_preserves_memory`, which refuses a join, a call, a volatile access, an inverted range) and lines 56-58 for an address-taken PARAM/VAR.
7. lines 147-156 (accumulator defined by SHL/SAR/SHR) and 163-166 (`ir->barrel_shifts[orig_index]` of the ADD).
8. lines 192-198.
9. lines 214-225.
10. NOTHING in this function (arm-thumb-alu.c: tcc_gen_machine_mla_mop is the one that decides).

**Tried.**
- 4: `(long long)(a*b) + c`, `(long long)(unsigned)(a*b) + c`, 64-bit `a*b+c` (a1_basic): same; the IR keeps `T1 <-- T0 [ASSIGN]` (widening copy) or SAR/PACK64 between the MUL and the 64-bit ADD, so the MUL's use is not an ADD. Line 127 never ran.
- 10: constant factors 2^k, 2^k+1, 2^k-1, 0, 1, -1, 2^30, 2^31 x accumulators 0, 5, -5, 4095, 4096, 0x00ff00ff, -4096, 0x12345678, register, dest==accum in loops (j1_imm_shapes, 220 functions), ten live values (h1_backend), symbol address and stack-address accumulators (d3_pointers), narrow memory operands signed/unsigned char/short (d1_narrow_mem, d5_narrow_loops), flags live between CMP and use (l1_flags), volatile (l2_volatile): all same.
- 5, 6 (guards held, attacked): PARAM redefined between MUL and ADD in a straight line, loop, `goto` loop with the ADD before the MUL in layout (a3_loop_param, d4_loops), address-taken PARAM/local written by `*pa = ..`, by a call, in a branch, in a loop (d2_addrtaken, g1_memvars), global/array element changed by a call (g1_memvars), asm output redefining a source (e2_asm_def): all same; the guards at 181-182 and 187 ran.
- 7: `a*b + (c << 3)`, `(c >> 2) + a*b`, rotate accumulator, bitfield arithmetic (f1_barrel, m1_bitfields): same; lines 154 and 166 ran.
- 2: t read also by an `asm` operand (e1_asm_use): same, not fused.
- Programs with `asm goto` jumping to the ADD's label (k1_asmgoto) are "missed": the MUL result there is a VAR, the generator returns at line 114/116.

**Open.**
- Single-use but multi-def temps exist only where `ra_promote_multidef_temps_to_vars` did not run (function with `&&label` / `goto *`); a plain-C route (setjmp, c3_setjmp_ternary: "missed") was not found. The two-defs report needs a GNU label address.
- ADD dest / accumulator wider than the MUL (condition 4) not reached; the small-IR build (`TCC_IR_SMALL_QUAD`: `operand_base` and pool index are 16 bit, line 201 stores `nb` into it) was not built or tried; the staleness of `ctx->cfg` and of `vinfo` between generators inside one run of `ssa_opt_run_gens` was not reviewed; `asm goto` / computed-goto paths into the ADD's block with a promoted MUL result were not reached (functions with them keep VARs).
- `mla_instr_defines` sees only the first (dest) operand of an instruction; ops that write a second register (UMULL hi half is part of a 64-bit dest, so fine) were not found to write a PARAM/VAR elsewhere.
- Lines of ssa_gen_arm_fuse_mul_add_to_mla never run in any program: 110 (no dest vreg), 118 (phi use), 127 (64-bit MUL), 198 (pool full).

## `ssa_gen_arm_indexed_chain`

- hash: 9d000adfa6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  For `t = nb +/- k1` whose every use is a constant-index, scale-0 LOAD_INDEXED/STORE_INDEXED base, rewrites each access to base nb with displacement k1+disp and NOPs the ADD.

**Needs.**
1. t is a TEMP with one definition in total (phi included), that definition is a plain ADD/SUB of a vreg and a 32-bit constant, no barrel shift, 32-bit non-lval dest.
2. nb is a plain 32-bit value (not lval, local, llocal, int64) and k1 fits +-4096.
3. Every use of t is an instruction access with t as its base only (not the stored value), constant index, scale 0.
4. The merged displacement k1+disp encodes for that access width.
5. nb read at the access equals nb read at the ADD (no redefinition or aliasing store/call between; single-def or same block).
6. Access marks (alignment, volatile, alias class) and width stay with the access.
7. Use lists stay right: no use of t is left behind, no use counted twice.
8. t's definition is the ADD that is found (def_instr not stale).

**Checked by.**
1. 1514 (def_total, def_instr, use_count), 1518, 1520, 1525.
2. 1529-1542.
3. 1547, arm_chain_use_disp 1482-1501 (via 1550); 1496 excludes t as value.
4. 1550 arm_indexed_disp_ok by the width of the value operand (stores: not the base operand's width; see Open).
5. 1552 arm_indexed_operands_hold.
6. 1564-1565 (btype from old base, irop_carry_access_marks).
7. 1557-1570 loop with remove/add use; duplicates of one instr in vi->uses would apply k1 twice, nothing prevents it.
8. NOTHING (no check that ddest names t; dq->op check only).

**Tried.**
- 8: not provoked; needs a stale def_instr and no program in 20 files produced one.
- Boundary widths (byte 4095/4096/-255/-256, ll and double +-1020/1024, float) in g1.c: same, the rewrite ran and rejected on both sides.
- nb redefined between ADD and use (local, loop, addrtaken via store or call): d1, d2, h1 f4: same; hold refused (1553 ran in d1).
- Packed struct fields, memcpy-made indexed ops, two-level chains, phi-used t: h2, h3, i1: same.
- h3.c f3 is a hit but the miscompile is ssa:licm_field_ptr (V4 redefined in the loop after the hoisted LOAD_INDEXED #12): the known report licm-field-ptr-hoists-over-pointer-change.md (ADD variant); not this function.
- licm_v4.c (`r = (k & c) ? p : o; s += r[3]` in a loop) is a hit at O1/O2/Os, irexec ssa:licm_field_ptr: the same known
  report (the loop changes the load's pointer); not this function (verifier, 2026-12-07 re-judge). Rework 2026-12-10: still wrong at -O1 (1610616294 against 1672); TCC_DISABLE_PASS=ssa:licm_field_ptr prints 1672, so the fault is licm_field_ptr's.

**Open.**  Lines never run: 1521 (barrel-shifted ADD), 1526 (lval or int64 dest), 1532-1536 (commuted imm + vreg, the frontend always puts the constant second), 1540-1542 (nb lval/local), 1548 (non-instruction use). Constant stores do not become STORE_INDEXED in this pipeline stage, so a wide store with a narrow-typed imm value (disp_ok by value btype) was not reachable. PARAM bases are never single-def here (vinfo NULL), so they only pass in one block.

## `ssa_gen_arm_fuse_load_through_add_imm`

- hash: c6975e618e
- status: draft
- report: arm-extract-add-imm-base-ignores-barrel-shift.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Rewrites `t_lea = ADD/SUB(base, #imm); t_val = LOAD(*t_lea)` into `t_val = LOAD_INDEXED(base, #imm, 0)` and updates SSA use lists.

**Needs.**
1. Instruction is `TCCIR_OP_LOAD` whose `load_src` is a non-local, non-llocal `IROP_TAG_VREG` with `is_lval == 1`.
2. Not a 64-bit (`INT64`/`FLOAT64`) or complex (`_Complex float`/`short`/`char`) load whose lowering emits `LDRD` (faults if unaligned) or mis-sizes the pair.
3. `arm_extract_add_imm_base` succeeds (`base` holds at `instr_idx`, `dq` has no barrel shift, offset is in range).
4. `LOAD_INDEXED` destination width/signedness matches `load_src` deref width (`irop_indexed_load_dest` succeeds).
5. Access marks (`IROP_AUX_UNDERALIGN`, `ALIGN4_OK`, `NONVOLATILE`, `ALIAS_PTR`) move from `load_src` onto `base_clean`, pool space holds 4 operands, and `lea_vr`/`base_vr` use-def chains stay consistent.

**Checked by.**
1. `ssa_opt_arm.c:797,810-815`.
2. `ssa_opt_arm.c:805-807` checks `INT64`/`FLOAT64` on `load_dest_chk`; **NOTHING** checks `is_complex` (though `_Complex` loads split or use `memcpy` before SSA in tested shapes).
3. `ssa_opt_arm.c:821` (`arm_extract_add_imm_base`; fails for `ADD` with barrel shift, `out/p10b_add_imm_barrel_shift4.c`, filed in `arm-extract-add-imm-base-ignores-barrel-shift.md`).
4. `ssa_opt_arm.c:826` (`irop_indexed_load_dest`).
5. `ssa_opt_arm.c:830-863` (`tcc_ir_pool_add`, `irop_carry_access_marks`, `ssa_opt_remove_use_instr`, `ssa_opt_add_use_instr`).

**Tried.**  `out/p7_complex_float_packed.c` tested unaligned `_Complex float`/`short`/`signed char` in a packed struct (`same`; 42/48 lines ran, complex ops lowered/split before reaching `LOAD` with `is_complex`). `out/p8_imm_limits_and_sub.c`, `out/p12_param_and_load_paths.c`, `out/p15_coverage_fill.c`, and `out/p17_more_lines.c` covered 44/48 lines (`same`).

**Open.**  Lines `798`, `811-815`, `827`, `836` (defensive type/OOM checks; `827` requires a narrow `INT8`/`INT16` dest loading a 32-bit deref) did not run.

## `ssa_gen_arm_fuse_load_through_add_reg`

- hash: 7d47d80d9d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08; refreshed 2026-12-18
- kind: rewrites

**Says.** Rewrites `dest = *t` (LOAD), where `t = a + b` of two registers, into `dest = LOAD_INDEXED a, b, #0` (when `arm_addreg_value_ok(src)`, `!src.is_complex`, non-struct deref, and `irop_indexed_load_dest(&dest, src)` agrees on width/signedness).

**Needs.**
1. The access is not 64-bit or floating point.
2. LOAD_INDEXED takes width and extension from `dest`, so these must equal the deref's (`src`).
3. `src` is a plain dereference of the temp itself, not a local or llocal slot.
4. The access is not volatile, or the mark survives.
5. `t` has one definition, which is an ADD without a barrel-shifted operand.
6. `a` and `b` are plain 32-bit register values (no deref, symbol or frame address).
7. `a` and `b` hold at the LOAD the values they had at the ADD (redefinition, asm output, write through a pointer, loop back edge).
8. Alignment and alias marks move to the new base.
9. Use lists of `t`, `a`, `b` stay right.
10. The four new operands fit the pool.

**Checked by.**
1. 924 (`arm_addreg_value_ok`, on `dest` only).
2. NOTHING. `irop_indexed_load_dest` (tccir_operand.h:299) is called at 408 and 785 and by the flat and SSA deref fusions, not here.
3. 924.
4. 925, 939.
5. 856-860, 883, 885-887.
6. 890-894.
7. 895 (`arm_indexed_operands_hold`, 286-309).
8. 939.
9. 946; 861-881.
10. 932-935 (`tcc_ir_pool_add` grows the pool; the test at 936 cannot fire).

**Tried.** (all "same"; "opts" = -fno-indexed-memory -fno-disp-fusion, so earlier fusions leave the loads to the SSA passes)
2. w.c, w2.c (opts): int/unsigned/_Bool/volatile/address-taken destinations of 8- and 16-bit derefs. w.c did not reach the rewrite.
2. n.c, v.c: two loads through one pointer, no options; the emitted widths in the disassembly were right.
2. x.c, x2.c (opts): inlined readers, phi with a u32 constant, loop accumulator, masks, casts, u64 widening.
2. nw.c (opts): char/short/_Bool destination of an int deref, bitfields, packed members.
2/1. s2.c (opts): 1-4 byte structs, _Complex char/short/int.
7. r.c: operand redefined, address-taken operand, loop-carried operands, pointer used after the loop.
7. a.c, a2.c: asm output rewrites an operand between ADD and LOAD; the rewrite was declined.
4/7. vol.c: volatile access, address-taken index, read-modify-write through the same pointer.

**Open.**
- Condition 2 is attacked, not guarded. In the dumps and disassembly looked at, a narrow deref arrived with a destination that loads at the right width. No program was found with a u32 destination over a 16-bit deref (the case the helper's comment names). Calling `irop_indexed_load_dest` at 924 would close it (size S).
- Disassembly was checked for w2, n, v and x2 (before the f7 edit) only.
- A STORE_INDEXED base counts as a definition of that vreg in `arm_instr_defines_vreg` (272-280), since its `is_lval` is 0. This only declines fusions (seen in n.c/v.c: the second load stays unfused).
- While searching for the helper, a grep printed two lines of docs/review/cards for ssa_opt_arm.c (about other functions). The file was not opened.

## `ssa_gen_arm_fuse_store_through_add_imm`

- hash: 314e7ea25a
- status: draft
- report: arm-extract-add-imm-base-ignores-barrel-shift.md
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Rewrites `t_lea = ADD/SUB(base, #imm); STORE(*t_lea, val)` into `STORE_INDEXED(base, val, #imm, 0)` and updates SSA use lists.

**Needs.**
1. Instruction is `TCCIR_OP_STORE` whose `store_dest` is a non-local, non-llocal `IROP_TAG_VREG` with `is_lval == 1`.
2. Neither `store_src` nor `store_dest` is 64-bit (`INT64`/`FLOAT64`) or complex (`_Complex`), avoiding `STRD` on packed/unaligned addresses or mis-sized complex stores.
3. `arm_extract_add_imm_base` succeeds (`base` holds at `instr_idx`, `dq` has no barrel shift, offset is in range).
4. `STORE_INDEXED` takes store width from `store_src.btype` (unlike `STORE`, which takes it from `store_dest.btype`), so narrow `INT8`/`INT16` stores must preserve narrow `btype` on `store_src`.
5. Access marks move from `store_dest` onto `base_clean`, pool space holds 4 operands, and `lea_vr`/`base_vr` use-def chains stay consistent.

**Checked by.**
1. `ssa_opt_arm.c:1045,1055-1058` checks `!local`, `!llocal`, `TAG_VREG`; **NOTHING** checks `store_dest.is_lval` explicitly (relies on `use_def.c:90` not adding `!d.is_lval` to `vi->uses` so `arm_extract_add_imm_base` rejects `use_count` mismatch).
2. `ssa_opt_arm.c:1050-1052` checks `INT64`/`FLOAT64` on `store_src`; **NOTHING** checks `is_complex` or `store_dest.btype`.
3. `ssa_opt_arm.c:1064` (`arm_extract_add_imm_base`; fails for `ADD` with barrel shift, `out/p14_store_add_imm_barrel_shift4.c`, filed in `arm-extract-add-imm-base-ignores-barrel-shift.md`).
4. NOTHING in `ssa_gen_arm_fuse_store_through_add_imm` copies `store_dest.btype` onto `store_src` (relies on frontend / `cprop` / `sccp` keeping `store_src.btype` narrow on `STORE`).
5. `ssa_opt_arm.c:1067-1095`.

**Tried.**  `out/p2_store_narrow_src32.c`, `out/p6_store_narrow_cprop.c`, `out/p9_store_narrow_wide_src.c` tested storing 32-bit `int` variables and constants into `uint8_t`/`uint16_t` pointers (`same`; frontend/`cprop` kept `store_src.btype` narrow on the `STORE`, emitting `strb`/`strh`). `out/p7_complex_float_packed.c` and `out/p8_imm_limits_and_sub.c` covered 39/43 lines (`same`).

**Open.**  Whether any pass (`load_cse` / `gvn` / `cprop`) can substitute a `INT32` `store_src` onto a `INT8`/`INT16` `STORE` without preserving `store_src.btype` (condition 4). Defensive lines `1046`, `1052`, `1056-1058`, `1073`, `1095` did not all trigger in one run.

## `ssa_gen_arm_fuse_store_through_add_reg`

- hash: ebf41f1e89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `*t = val [STORE]`, with `t = a ADD b`, into `STORE_INDEXED(a, val, b, #0)` and returns 1.

**Needs.**
1. The STORE writes memory through t (dest is a dereference of t, not a register assignment or a local slot).
2. The access width is unchanged: STORE_INDEXED takes it from val's btype (arm-thumb-mem.c: tcc_gen_machine_store_indexed_mop), STORE from dest's.
3. val fits one register store (not 64-bit, float, struct or two-part complex).
4. The access is not volatile, or the mark survives.
5. t is exactly `a + b`: one definition (phi included), an ADD, no barrel shift.
6. a and b are plain 32-bit register values (no deref, local address, symbol or constant).
7. a and b hold at the STORE the values they had at the ADD, including writes with no dest operand (asm) or through pointers.
8. Alignment and alias marks of the dereference carry to the new base.
9. The new pool operands do not clobber or invalidate anything, and use lists match the rewrite.

**Checked by.**
1. 958-959 exclude local and llocal; `dest.is_lval` itself: NOTHING (884/859 only make a register assignment to t unlikely, as a second def).
2. NOTHING.
3. 958 via 846 excludes INT64 and floats; STRUCT and complex integer: NOTHING.
4. 959, 973.
5. 859, 883, 885-886; a phi def of t (859 uses def_count, not ssa_opt_def_total): NOTHING.
6. 890-894.
7. 895 (289, 292, 295-307); asm outputs and post-increment base updates at 303-306: NOTHING.
8. 973.
9. 965-979 (970 can never be true), 980.

**Tried.**
- 1, 5: no program written to target these.
- 2: int into char/short, narrow value into int, constants, loads, ternary, bitfield, _Bool, union, long long truncation through inline put8/16/32 (w2, w4, v1, v2): same.
- 3: 2/3/4/8-byte structs and _Complex int/short/char stores (s1): same, but the rewrite never ran there.
- 7: parameter or local changed between ADD and STORE, through a pointer, in a loop, by inline asm "+r" (r1, r2): same. It was not confirmed that the asm case reached line 895 with the asm inside the range.

**Open.**  Direct `*(p+i) = x` is turned into STORE_INDEXED by an earlier pass (w1: 0 lines ran), so this generator only
sees addresses computed apart from the store. Width (2) rests on every producer keeping val's btype equal to dest's;
that invariant was not audited in the passes that replace a STORE's source. Post-increment forms and phi-defined t were
not attacked.

## `mla_instr_defines`

- hash: 5d216ddf5b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same as arm_instr_defines_vreg: 1 if instruction idx writes vreg vr (non-lval dest).

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  v1.c (verification, claude-opus-5-5: m1-m3, MUL whose PARAM sources are redefined on a branch or in a loop before the ADD, so mla_source_holds walks the CFG) ran 6 of 6 lines: same.

**Open.**  nothing

## `arm_operand_addrtaken`

- hash: 685218747f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if op has a vreg flagged address-taken.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `arm_operand_single_def`

- hash: 1631f6c103
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if op has no vreg, or is not address-taken and has at most one definition (PARAM counts its entry value).

**Needs.**
1. op has no hidden writer: address-taken is excluded (L261); defs counted by ssa_opt_def_total, all defs incl. other blocks.
2. vinfo missing => answer no (L264).

**Checked by.**
1. L261, L266-269
2. L264

**Tried.**  Programs p1/p3 (address-taken local, multi-def locals/params) ran the no-branch; no miscompile.

**Open.**  Loop with a single-def non-SSA var read before its def (UB-only for initialised vars); not constructed.

## `arm_instr_defines_vreg`

- hash: ea1995e986
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Duplicate of mla_instr_defines: 1 if idx writes vr by a non-lval dest.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `arm_indexed_operands_hold`

- hash: b1bf10b68d
- status: draft
- report: arm-param-never-written-ignores-lval.md, shl-add-load-indexed-moves-index-read.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when both `idx` and `base` keep the values they had at `shl_idx` through `mem_idx`.

**Needs.**
1. Neither `idx` nor `base` reads memory (`!is_lval`), or else no store/call/asm can overwrite the addressed location in between.
2. If not checked in-block, each operand is either a single-def non-addrtaken `TEMP` (`arm_operand_single_def`), a non-vreg constant/symbol, or a never-written non-addrtaken `PARAM` (`arm_param_never_written`).
3. If `idx` or `base` can be redefined (or is a `VAR` or addrtaken), they hold within the same basic block (`arm_indexed_operands_hold_in_block`).

**Checked by.**
1. NOTHING (`arm_operand_single_def` returns 1 for `vr < 0` and ignores `is_lval` on `TEMP`s; `arm_param_never_written` ignores `is_lval` on `PARAM`s; covered by `shl-add-load-indexed-moves-index-read.md` and `arm-param-never-written-ignores-lval.md`).
2. `ssa_opt_arm.c:339,343-344` (`arm_operand_single_def`, `arm_param_never_written`).
3. `ssa_opt_arm.c:341` (`arm_indexed_operands_hold_in_block`).

**Tried.**  `out/p8_imm_limits_and_sub.c` ran all 7 lines (`338-344`); `out/p4_param_tests.c`, `out/p5_nested_param.c`, `out/p12_param_and_load_paths.c`, and `out/p17_more_lines.c` tested single-def temps, never-written params, addrtaken params, and local `VAR` bases (`same`).

**Open.**  Nothing.

## `ssa_gen_arm_reduce_mul_to_shift`

- hash: d49547b674
- status: draft
- report: ssa-run-gens-second-generator-per-opcode-never-runs.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Rewrites dest = MUL(x, 2^k) into SHL(x, k).

**Needs.**
1. constant is a positive power of two (L628)
2. imm operand is IMM32 and fits (L617-620, 627)
3. type/width: 64-bit MUL or IMM with btype not carried (not checked)

**Checked by.**
1. L628
2. L617-627
3. NOTHING

**Tried.**  Never runs: it is the second MUL generator, which ssa_opt_run_gens skips (open report). Judge shows 'did not run' on p2 with MUL by 4 and 8.

**Open.**  unreachable: dead code while ssa-run-gens-second-generator-per-opcode-never-runs.md is open. Its only reference is the second TCCIR_OP_MUL entry of ssa_gen_arm (ssa_opt_arm.c:1578; ssa_opt_arm.h:32 declares it, nothing else calls it); ssa_opt_run_gens (source/opt/ssa/engine/driver.c:50-57) calls only `first[op]`, the arm_mla_fusion entry at line 1577, and TCC_DISABLE_PASS=gen:NAME does not apply to the SSA target table (only the OPT_GEN DSL macro, opt_dsl_entry.h:18, reads it), so no program or option reaches it. If the report is fixed: 64-bit MUL by 2^k, and 2^31 (imm32 sign).

## `arm_addreg_value_ok`

- hash: edce38b91c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 if v is not 64-bit int or float, so a 32-bit LDR/STR indexed form may be used.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `arm_addreg_base`

- hash: 3d6f8323d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether t=ADD(a,b) of two registers feeds only LOAD/STORE addresses and a,b still hold at mem_idx; returns a,b.

**Needs.**
1. t is a single-def TEMP, ADD (L856-883)
2. every use is a load/store address, never a stored value (L864-880)
3. a,b are plain 32-bit vreg values, no barrel shift (L885-893)
4. a,b unchanged between ADD and mem_idx (L895)
5. mem_idx is dominated by the ADD / ADD executes before it: (single-def path L289 only)

**Checked by.**
1. L856-859
2. L864-880
3. L885-893
4. L895 via arm_indexed_operands_hold
5. NOTHING (relies on SSA single-def temp dominance)

**Tried.**  p1,p2,p3: loops, branches between ADD and use with redefined a/b: correct results.

**Open.**  Use at mem_idx in a block the ADD does not dominate: single-def temps are not constructed by the front end that way.

## `arm_addreg_retarget_uses`

- hash: 44a5b9c766
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Moves the use-list entry for mem_idx from t to a and b.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ssa_gen_arm_fuse_load_combined`

- hash: e42b4e3694
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dispatcher: try load-through-add-imm, else load-through-add-reg.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ssa_gen_arm_fuse_shl_indexed`

- hash: 8106845585
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dispatcher: try SHL+ADD+LOAD fusion, else SHL+ADD+STORE fusion.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `ssa_gen_arm_fuse_store_add_imm_combined`

- hash: ffea7813ab
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: dispatches `TCCIR_OP_STORE` instructions in `ssa:target_gens` to `ssa_gen_arm_fuse_store_through_add_imm`, then `ssa_gen_arm_fuse_store_src_through_add_imm`, then `ssa_gen_arm_fuse_store_through_add_reg`.

**Needs.**  None beyond the types (pure 3-way dispatcher returning the first positive rewrite result).

**Checked by.**  `ssa_opt_arm.c:1433-1442` and `ssa_opt_arm.c:1622`.

**Tried.**  Nothing; 7 of 8 lines ran (`out/p2_store_narrow_src32.c` and others; `1440` triggers when `fuse_store_src_through_add_imm` succeeds).

**Open.**  Nothing.

## `arm_indexed_disp_ok`

- hash: 1cda9f91aa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  1 if displacement off is encodable for an access of width btype.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  Rework (claude-opus-5-5, 2026-12-10): out/rw_chain.c and out/rw_chain2.c put b -/+ #k1 behind a pointer-cast copy (`char *mm = m; T *h = (T *)(mm - 12)`, the Zig header shape of the generator's comment), so the ADD/SUB survives to ssa:target_gens and every use is a constant-displacement access: int loads and stores at -8/-4 (taken), a 64-bit field at -2 + 8 = 6 (not a multiple of 4), int at 4000 + 400 = 4400 (> 4095), int at -300 + 4 = -296 (< -255), float fields at -16 + 0/4 (loads and stores), a double at -16 + 8 and at 1016 + 8 = 1024 (> 1020), and a struct copy through the chain. Judge: same at every level for both; 5 of 6 lines ran (1476, the STRUCT/FUNC `return 0`, did not: the struct copy is not a constant-index LOAD_INDEXED of t). Earlier: v2.c/v3.c stopped in ssa_gen_arm_indexed_chain before line 1550 (their t had another use or the flat fold had already merged the offset).

**Open.**  The STRUCT/FUNC branch (line 1476) did not run; no wrong encoding at the -255/4095 and +-1020 edges was seen.

## `arm_chain_use_disp`

- hash: 906ad42ae0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If idx is LOAD/STORE_INDEXED with t as plain base, constant index and scale 0, returns its displacement and btype.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_ssa_opt_arm_register`

- hash: 1a8e2b6c22
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Registers the ARM generator table.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  n/a

**Open.**  nothing

## `mla_source_holds`

- hash: f8ebfa5160
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when the MUL's source register `src` may be read at the ADD instead (single def, or no def on any CFG path from MUL to ADD, and no memory write between if address-taken).

**Needs.**
1. A temp with total defs <= 1 is never redefined between MUL and ADD (phi counted).
2. Every path MUL -> ADD is walked, including the loop path when the MUL sits after the ADD in a block.
3. Every way into a block on such a path is in `preds` (computed-goto labels, asm goto targets, setjmp re-entry).
4. A def means any instruction writing `vr` by name (non-lval dest, op with dest).
5. An address-taken PARAM/VAR is not written by memory stores/calls between MUL and ADD.
6. `src` that is an lval/deref of vr: the pointed-to memory is unchanged (caller's job).

**Checked by.**
1. ssa_opt_arm.c:47 (ssa_opt_def_total includes def_phi_block, use_data.h:49)
2. ssa_opt_arm.c:61, 75-77, 90-94 (ADD block left unmarked, line 88)
3. NOTHING (preds only; no hidden-entry handling in this function)
4. ssa_opt_arm.c:27-34
5. ssa_opt_arm.c:56-57 (single-block straight-line only; ir_range_safe treats joins as unsafe)
6. ssa_opt_arm.c:186 caller: ir_xform_operand_reads_memory check, not this function

**Tried.**
3. a1.c, b1.c: computed goto into the ADD's block after a def of a param: missed (0 lines ran; the product became a VAR, not a temp, so the fusion never started). b2.c: computed goto, ran 20/28, same, but the walk (93-94) never ran.
2. a3.c g, b3.c f/g: loop with a def of the param after the MUL: same (22/28 lines).
1. a3.c f (setjmp): same.
a2.c (asm goto): re-judged 2026-12-11: missed (0 lines of mla_source_holds ran).

**Open.**  Lines 45, 49, 53, 58-59, 63 never ran (no PARAM-without-vinfo with no CFG, no addrtaken case, no MUL-after-ADD-in-block). Hidden-entry condition 3 is unproven either way: I did not get a program where a computed-goto/asm-goto edge reaches the ADD block with the MUL result as a temp. Weak: the code hardly ran on the interesting paths.

## `arm_param_never_written`

- hash: 99dfb1472d
- status: draft
- report: arm-param-never-written-ignores-lval.md, shl-add-load-indexed-moves-index-read.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when `op` is a `PARAM` vreg whose value is guaranteed to equal its function-entry value at every read in the function.

**Needs.**
1. `op` is a `TCCIR_VREG_TYPE_PARAM` vreg (`vr >= 0`).
2. `op` is a plain value read (`!op.is_lval`), not a memory dereference through the parameter pointer.
3. No pointer can alias `vr` (neither `&param` nor nested-function capture).
4. No instruction in the function writes `vr` directly, via inline asm outputs, or via post-increment base update (`STORE_POSTINC`/`LOAD_POSTINC`).

**Checked by.**
1. `ssa_opt_arm.c:290` (`vr < 0 || TCCIR_DECODE_VREG_TYPE(vr) != TCCIR_VREG_TYPE_PARAM`).
2. NOTHING (`op.is_lval` is never checked; `out/p16_param_lval_shl.c` miscompiles at `-O1`/`-O2`/`-Os`, filed as `arm-param-never-written-ignores-lval.md`).
3. `ssa_opt_arm.c:290` (`arm_operand_addrtaken(ir, op)`).
4. `ssa_opt_arm.c:295-301` (`ssa_op_is_asm_operand` returns 0; `arm_instr_defines_vreg` checks `!d.is_lval && irop_get_vreg(d) == vr`). Note line 297 skips `STORE_POSTINC` (which updates its base `dest`), though `POSTINC` ops are only created post-RA in `regalloc_post.c`.

**Tried.**  `out/p4_param_tests.c`, `out/p5_nested_param.c`, `out/p12_param_and_load_paths.c`, and `out/p17_more_lines.c` tested `&param`, nested-function capture, inline asm `+r`, same-block/cross-block/loop reassignments, and 5th stack parameter (`same`).

**Open.**  Line 296 (`ssa_op_is_asm_operand` early return 0) was not hit by `p12` because `p12` already bailed at line 290 or 301 first.

## `arm_indexed_operands_hold_in_block`

- hash: cd75a47b6f
- status: draft
- report: shl-add-load-indexed-moves-index-read.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 only when `idx` and `base` have the same values at `mem_idx` as they had at `shl_idx` within a single basic block.

**Needs.**
1. `shl_idx < mem_idx`, `ctx->cfg` is valid/current, and both instructions lie in the same basic block (no branches or jump targets—including `goto *p`, `asm goto`, or switch entries—between them).
2. Neither `idx` nor `base` is an lvalue memory read (`!is_lval`) whose target memory can be modified in `(shl_idx, mem_idx)`.
3. If `idx` or `base` is address-taken (or captured), no memory write, call, asm, nonlocal transfer (`setjmp`), volatile access, or join (`IR_HZ_JOIN_END`) occurs in `[shl_idx, mem_idx]`.
4. No instruction in `(shl_idx, mem_idx)` redefines `idx`'s or `base`'s vreg directly.

**Checked by.**
1. `ssa_opt_arm.c:312` (`!ctx->cfg || shl_idx >= mem_idx || ctx->cfg->instr_to_block[shl_idx] != ctx->cfg->instr_to_block[mem_idx]`).
2. NOTHING (`op.is_lval` is not checked here; when callers pass `shl_src1` with `is_lval == 1`, `arm_operand_addrtaken` is 0 and line 325 ignores memory stores, reproducing `shl-add-load-indexed-moves-index-read.md`).
3. `ssa_opt_arm.c:315,320` (`ir_xform_range_preserves_memory(ir, shl_idx, mem_idx)`).
4. `ssa_opt_arm.c:323-327` (`arm_instr_defines_vreg`).

**Tried.**  `out/p4_param_tests.c`, `out/p8_imm_limits_and_sub.c`, `out/p12_param_and_load_paths.c`, and `out/p17_more_lines.c` covered all 12 lines (`312-328`), testing same-block/cross-block `addrtaken` call clobbers and same-block `VAR`/`PARAM` redefinitions (`same`).

**Open.**  Nothing (non-lval `setjmp` in same block with a modified non-volatile variable is UB in C).

## `arm_extract_add_imm_base`

- hash: 7a86796d34
- status: draft
- report: arm-extract-add-imm-base-ignores-barrel-shift.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Extracts `(base, imm, def_instr)` when `lea_vr` is a single-def `TEMP` used solely as the address of `LOAD`/`STORE` ops and defined as `base + imm` (with `|imm| <= 4095`) or `base - imm` (with `0 <= imm <= 255`) whose `base` holds at `mem_idx`.

**Needs.**
1. `lea_vr` is a `TCCIR_VREG_TYPE_TEMP` with exactly one total definition (`vi->def_instr >= 0` and no phi def `vi->def_phi_block < 0`).
2. Every use of `lea_vr` is an instruction address deref in `LOAD` (`s.is_lval && vreg == lea_vr`) or `STORE` (`d.is_lval && vreg == lea_vr` and `sv` is not `lea_vr`), so rewriting all uses leaves `dq` dead.
3. `dq` is `TCCIR_OP_ADD` or `TCCIR_OP_SUB` with no barrel-shift side-table entry (`tcc_ir_barrel_shift_at(ir, dq) == 0`).
4. One operand is `IROP_TAG_IMM32` and the other (`base_op`) is a plain register `IROP_TAG_VREG` with `!base_op.is_lval` (for `SUB`, `imm` is `src2` and `0 <= imm <= 255`; for `ADD`, `|imm| <= 4095` without `INT32_MIN` negation overflow).
5. `base_op` holds its value from `vi->def_instr` to `mem_idx`.

**Checked by.**
1. `ssa_opt_arm.c:702-709` checks `TEMP`, `vi->def_count == 1`, `vi->def_instr >= 0`, but does **NOT** check `vi->def_phi_block < 0` (`ssa_opt_def_total(vi) == 1`).
2. `ssa_opt_arm.c:722-743` checks `SSA_USE_INSTR`, `LOAD` `s.is_lval`, and `STORE` `irop_get_vreg(d) == lea_vr && irop_get_vreg(sv) != lea_vr` (missing `!d.is_lval`, though `use_def.c:90` does not record `!d.is_lval` as a use).
3. `ssa_opt_arm.c:746-748,764`: `is_sub` checks `tcc_ir_barrel_shift_at(ir, dq)`, **NOTHING** checks it for `ADD` (`out/p10b_add_imm_barrel_shift4.c` and `out/p14_store_add_imm_barrel_shift4.c` HardFault at `-O1`/`-O2`/`-Os`, filed as `arm-extract-add-imm-base-ignores-barrel-shift.md`).
4. `ssa_opt_arm.c:755-780`: checks `IMM32` + `VREG`, `!base_op.is_lval`, `0 <= imm <= 255` for `SUB`, `abs_imm <= 4095` for `ADD`; **NOTHING** guards `-imm` overflow for `imm == INT32_MIN` (`-2147483648`).
5. `ssa_opt_arm.c:784` (`arm_indexed_operands_hold(ctx, vi->def_instr, mem_idx, IROP_NONE, base_op)`).

**Tried.**  `out/p13_phi_def_add_imm.c` tried creating a local pointer phi with an `ADD` def (`same`; `ssa.c` places `ADD` in a separate temp before `ASSIGN` to the phi variable). `out/p8_imm_limits_and_sub.c`, `out/p11_extract_paths.c`, `out/p15_coverage_fill.c`, and `out/p17_more_lines.c` exercised `+/-` boundary offsets (`4095`, `4096`, `-255`, `-256`, `-1000`, `4 + base`), `SYMREF` base, 64-bit skip, redef base, and value uses (`same`).

**Open.**  Whether a combination of passes can produce `def_phi_block >= 0 && def_count == 1` with `def_instr` an `ADD` (condition 1), and whether 32-bit `uintptr_t` arithmetic can construct `ADD(base, #INT32_MIN)` on valid ARM32 pointers (condition 4; cannot be tested portably under 64-bit host `judge`). Also `703` (`lea_vr < 0`), `709` (`!vi`), `770` (`base_op.is_lval`) are defensive guards not hit individually.
