# source/opt/ssa/scalar/fold.c



## `fold_read_imm32`

- hash: 33d6893b05
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 and the low 32 bits of a non-lval IMM32 operand, or of a pooled I64 operand whose value fits in either int32 or uint32; 0 otherwise.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_single_dom_def`

- hash: 4523a7728d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns the only definition of a bare TEMP vreg if it is unique and its block dominates the block of instruction `use_idx`; NULL otherwise.

**Needs.**
1. `op` is a bare (non-lval, non-local, non-sym) VREG of type TEMP — line 46, 48, 51.
2. The vreg has exactly one tracked definition — line 54.
3. That definition dominates the use: same block, or reached by walking idom links — lines 59-71.
4. (same block) the definition comes before the use — NOTHING: line 61 skips the walk when `def_blk == use_blk`.
5. The def reaches the use on every entry (no hidden entry into a block between def and use) — NOTHING.

**Checked by.**  1: lines 46-51. 2: line 54. 3: lines 61-71. 4, 5: NOTHING.

**Tried.**  4, 5: TEMPs are real SSA (use lists, phis with `def_phi_block`), so a use is dominated by its def unless the value is uninitialised on that path; `dn_var.c`, `xc.c`, `bfi2.c`, `mcopy.c` (loops, diamonds, param redefinition) did not break it. Not attacked with a program that reads a TEMP through a jump into the middle of a block.

**Open.**  Line 63 bounds the idom walk by `num_blocks`; an `idom` chain that is not yet final (entry `idom == b`, line 65) makes it return NULL, which is safe.

## `try_resolve_const_vreg`

- hash: 5cf37823d0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05; updated by Antigravity, 2026-12-18
- kind: fact

**Says.**  Returns 1 with `*out_val` when `op`'s single dominating def is `ASSIGN` or non-lval `LOAD` of an immediate constant; 0 otherwise.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_clear_barrel`

- hash: 82ee96ae26
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Clears the barrel-shift annotation of instruction `q`, if the table exists and `q` has an original index in it.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_materialize_consts`

- hash: 3c75f2e6ef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

/**Says.**  Replaces each src operand of instruction `idx` that is a vreg whose single dominating def is `ASSIGN #k` by the immediate `#k` with the operand's own btype.

**Needs.**
1. The def is unique and dominates the use — `try_resolve_const_vreg` / `fold_single_dom_def`.
2. The def carries no barrel-shift annotation (an `ASSIGN` with a fused shift would stand for `k SHIFT #n`) — NOTHING.
3. The constant has the width of the use: 32-bit value for a 32-bit use, 64-bit use only when the def's constant is an exact 32-bit sign-extended one — line 100/104 keep the use's btype, `fold_read_imm32` line 32 refuses a pooled 64-bit constant.
4. The replaced def is dead afterwards (DCE removes it) — caller (`fold_bfi`) returns 0 when the operands do not both fold; the def then stays alive and unused, which is harmless.

**Checked by.**  1: lines 78-81 of `try_resolve_const_vreg`. 2: NOTHING. 3: lines 100, 104 and `fold_read_imm32` line 32-35. 4: NOTHING.

**Tried.**  2: fusion (`barrel_shift.c`) annotates binary consumers of a SHL/SHR/SAR/ROR, not an `ASSIGN`; `bfi.c`, `bfi2.c`, `bf.c` with shifted operands of inserts did not break it. 4: `bf.c`, `bfi2.c`.

**Open.**  Called only from `fold_bfi`; `fold_bfx_value` does the same by hand (line 1317-1319).

## `fold_apply_barrel`

- hash: a7a579189e
- status: draft
- report: none
- by: Antigravity, 2026-12-17
- kind: fact

**Says.**  Returns the mask of possibly-set bits `m` after the barrel shift encoded in `bs` by delegating to `fold_apply_barrel_kb`.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_mask_is_copy`

- hash: 6b9cb00d33
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns 1 with `*out` = `src` when `X AND M` / `UBFX X,#0,#w` cannot drop a bit of `src`, so the op is a copy of `src`; 0 otherwise.

**Needs.**
1. `src` is a bare VREG and neither operand is 64-bit — line 211.
2. Every bit `src` may have lies inside `mask` — line 214 (`fold_maybe_set_bits`, sound: anything unmodelled gives all ones).
3. If the btypes differ: `src` is a TEMP and the dest is INT32, so reading the narrow TEMP as a word gives the same value — lines 219-222.

**Checked by.**  1: line 211. 2: line 214. 3: lines 219-222; the claim that a TEMP register always holds the whole extended word is made by the emitter, not tested here.

**Tried.**  `mcopy.c` (`unsigned char`/`short`/`signed char` loads and UBFX #0 masks, `(uint8_t)x`, `(int8_t)x`), `bf.c`, `bfi2.c`, `xc.c`: no difference. Lines 219-223 (btype-changing copy) did not run in any program.

**Open.**  Whether a narrow-typed TEMP can be defined by an instruction that leaves garbage above its width (a spilled narrow STORE) is decided in `fold_maybe_set_bits`' STORE case, not here.

## `fold_select_equal`

- hash: da364438a4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites `dest = #k SELECT #k [cond]` into `dest = #k`.

**Needs.**
1. Both arms are immediates (not vreg, not symbol) — line 338-340.
2. Same btype and same 64-bit value — lines 341-342.
3. The condition operand is an immediate, so dropping its "use" changes nothing — line 344.

**Checked by.**  1: lines 338-340. 2: lines 341-342. 3: `tcc_ir_op_get_cond` returns pool[+3], an IMM32 cond per tccir.h; `opt_dsl_drop_use` is a no-op for non-vregs.

**Tried.**  `sel.c`, `sel_o0b.c`, `sel_o0d.c`, `bfi2.c` (int and long long arms, same and different btypes): no difference at -O1+.

**Open.**  `sel.c` is "o0": `c ? y : y` and `c ? 5 : 5` at -O0, the known report select-equal-slot-arms-drops-second-it-load.md; not this fold.

## `fold_select_equal_vreg`

- hash: 106875a1ea
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites `dest = X SELECT X [cond]` (same bare vreg, same btype) into `dest = X`.

**Needs.**
1. Both arms are the same bare (non-lval) VREG with the same btype — lines 359-362.
2. The vreg has the same value at both arms: trivially true, both are read by the one instruction.
3. The condition's use is dropped — lines 364-365 (no-op for an immediate).

**Checked by.**  1: lines 359-362. 2: NOTHING (structural). 3: line 365.

**Tried.**  `bits.c`, `flags2.c`, `sel_o0c.c` (`c ? y : y` with a parameter, a boolean, a narrow-typed arm): no difference at -O1+.

**Open.**  At -O0 the same source is the known report select-equal-slot-arms-drops-second-it-load.md (met with `sel_o0e.c`, `sel_o0f.c`, verdict o0).

## `fold_bitcomp_inner_matches`

- hash: 3add50020e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns 1 when exactly one XOR arm is `#-1` and the other is the bare vreg `a`.

**Needs.**
1. One arm is `#-1` as an inline IMM32 — lines 563-566 (a pooled -1 is not matched, safe).
2. The other arm is a non-lval VREG with the vreg number of `a` — lines 568-569.
3. Both read the same width/signedness of that vreg: `a ^ -1 ^ a` is -1 only if both reads extend alike — NOTHING here.

**Checked by.**  1: lines 563-566. 2: lines 568-569. 3: NOTHING; the caller (`fold_bitcomp_src2`, lines 588-590) checks block, barrel and def_count, not btype.

**Tried.**  `xc.c` (`z | (z ^ -1)`, `z & (z ^ -1)`, `(char)`/`(short)`-typed arms): no difference.

**Open.**  Whether a bare vreg can be read at two btypes in one function (`a` as `char`, `a ^ -1` as `int`) was not produced.

## `fold_single_def_temp`

- hash: f2c7bbad3f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when `op` is a bare TEMP vreg with exactly one tracked definition.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_same_value`

- hash: 51af54ae7c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when `a` and `b` are the same single-def TEMP vreg, or two inline IMM32 operands with equal `imm32` fields.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_xor_cancel_arm`

- hash: 268c5e2432
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Symmetric helper for `fold_xor_cancel`: rewrites `(p ^ q) ^ r` into `ASSIGN kept` when one arm `p`/`q` equals `other_src` (`src2` or `src1`), keeping the other arm.

**Needs.**
1. The inner XOR is the single def of the paired arm — `opt_dsl_pair_find` with `def_count == 1`.
2. Neither XOR carries a barrel shift — outer `q` is checked by shared `fold_binary_by_op`/rule guard, inner `pq` by `tcc_ir_barrel_shift_at(ir, pq)`.
3. The cancelling operands have the same value: same single-def TEMP or equal inline immediates (`fold_same_value`).
4. The kept operand is value-stable at `i`: imm or single-def TEMP.
5. Widths equal end to end.
6. The kept operand's def dominates `i`.

**Checked by.**  1: `opt_dsl_pair_find` + `pvi->def_count != 1`. 2: `tcc_ir_barrel_shift_at(ir, pq)`. 3: `fold_same_value`. 4: `is_imm32(kept) || fold_single_def_temp(ctx, kept)`. 5: `irop_get_btype` checks on `pdest`, `dest`, `kept`. 6: follows from 1 and 4.

**Tried.**  `xc.c` (all arm orders, `~z ^ -1`, narrow-typed and 64-bit cancelling values), `xc_var.c`, `bits.c`: no difference.

**Open.**  Barrel annotation on the outer XOR relies on caller context.

## `fold_gap_is_nops`

- hash: 3ec332f3f9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when every instruction strictly between `a` and `b` is a NOP (`a < b` is left to the caller).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_double_neg`

- hash: 0996417d94
- status: draft
- report: fold-double-neg-param-redefined.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites `#0 SUB (#0 SUB z)` into `ASSIGN z`.

**Needs.**
1. src1 of the outer SUB is the constant 0 — line 887.
2. The inner SUB is the single def of src2 — PAIR, line 888.
3. Neither SUB carries a barrel shift — lines 889-890.
4. Inner: `#0 SUB z` with `z` a bare VREG — lines 891-892.
5. `z` has the same value at the inner SUB and at the outer SUB — NOTHING.
6. Widths: dest btype equals `z`'s btype — line 893.

**Checked by.**  1: line 887. 2: PAIR. 3: lines 889-890. 4: lines 891-892. 5: NOTHING. 6: line 893.

**Tried.**  5: `dn_var.c` — HIT. `z` = parameter `b`, `b = q` between the two negations: the rewrite reads the new `b` (`-1` becomes `9`). A local variable is read as an lval and refused (function `f` in the same file). `fold_xor_cancel_*` have the missing guard.

**Open.**  New bug: fold-double-neg-param-redefined.md. `fold_bitcomp_src2` (not in this group) has the same shape.


## `fbt_flag_cond`

- hash: c030215aad
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the condition token that a JUMPIF/SETIF (src1) or SELECT (fourth operand) tests, -1 for any other flag reader (ADC_USE, SUBC_USE).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fbt_target_flag_free`

- hash: 75adfeef23
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns 1 when the first non-NOP instruction at the target block of jump `jq` does not read flags (and 0 when the jump has no target operand).

**Needs.**
1. The jump's dest operand is the target index — lines 1042-1046.
2. The first real instruction stands for every entry into that block: the block has no other predecessor carrying different flags — NOTHING.

**Checked by.**  1: lines 1042-1046. 2: NOTHING.

**Tried.**  `bits.c` (many `if`/`while`/`for` over the bit test): no difference. Not produced: a target whose first instruction is flag-free and whose second one reads flags.

**Open.**  Only the first instruction is looked at; a reader further down the target block depends on flags set between, which is the next instruction's own setter — safe unless a label whose address is taken enters there.

## `ssa_opt_flags_test_zero_only`

- hash: e27b5386fb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns 1 when every reader of the flags set at `c`, up to the next flag write, return, block end, call or asm within 64 instructions, tests only zero (EQ/NE, plus UGT/ULE when `unsigned_ok`), and there was at least one such reader.

**Needs.**
1. Every flag-reading instruction in the linear window is a JUMPIF/SETIF/SELECT with an allowed condition — lines 1063-1066 (`fbt_flag_cond` gives -1 for ADC_USE/SUBC_USE, rejected).
2. A taken JUMPIF lands on an instruction that does not read flags — lines 1067-1068.
3. A taken unconditional JUMPIF path cannot reach a flag reader that is not in the window — NOTHING: the scan continues with the fall-through only.
4. The window ends at the first flag setter, return, block end, call or asm — lines 1072-1076.
5. No reader beyond 64 instructions — line 1059 (returns 0, safe).

**Checked by.**  1: lines 1063-1066. 2: lines 1067-1068. 3: NOTHING. 4: lines 1072-1076. 5: line 1059 and line 1079.

**Tried.**  3: `flags2.c` (`!(x ^ 1)` with `||`, `?:`, switch, `goto` into a block whose first instruction is a store, loops, unsigned compares), `bits.c` (`(bits & (1<<k))` with `> 0u`, `<= 0u`): no difference.

**Open.**  A jump target whose second instruction reads flags of the branch CMP (tail-duplicated compare before a shared label) was not produced from C.

## `ssa_opt_flags_invert_zero_test`

- hash: 347151dbef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

/**Says.**  In the window after `c`, swaps EQ and NE in every JUMPIF/SETIF/SELECT that reads the flags, stopping at the next flag write/read, block end or return.

**Needs.**
1. The caller has just established that every reader in the window tests only zero — `bool_norm.c: bn_not_test` (calls `ssa_opt_flags_test_zero_only(ir, i, 0)` first).
2. The window here is the same as the one the predicate scanned — lines 1085, 1097-1099 mirror lines 1059, 1072-1076, but this one also stops at FLAGS_READ-or-SET ops other than the three rewritten (ADC_USE) and does not stop at calls/asm — NOTHING.
3. An unconditional JUMPIF target's readers are also inverted — NOT done (line 1097 stops at IROP_ENDS_BLOCK); safe only because the predicate made sure the target's first instruction reads no flags, and later readers meet their own setter.

**Checked by.**  1: `bool_norm.c: bn_not_test`. 2: lines 1085-1099. 3: NOTHING (relies on `fbt_target_flag_free`).

**Tried.**  `flags2.c` (`!(x ^ 1)` as `if`, `?:`, `!`, switch, `goto`, `while`): no difference.

**Open.**  The predicate allows UGT/ULE readers when `unsigned_ok` (for `fold_single_bit_test`), this function is only used with `unsigned_ok == 0`.

## `fbt_def_dominates`

- hash: b0d42285df
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when instruction `def` dominates instruction `at` (same block and earlier, or `at`'s block walks up idom links to `def`'s block); 0 without a CFG or on a negative index.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fbt_value_available`

- hash: 86f3da5fce
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns 1 when `x` (a bare vreg) holds the same value at instruction `at` as at its later use: a single-def, non-phi TEMP whose def dominates `at`, or a PARAM that no instruction defines and whose address is never taken.

**Needs.**
1. `x` is a bare, non-local, non-sym VREG — line 1128-1132.
2. TEMP: one def, not a phi, def dominates `at` — line 1136.
3. PARAM: no instruction has it as a defining dest — lines 1140-1148.
4. PARAM: its address is nowhere taken — line 1149 (`LEA` with it as src1).
5. The value is not changed by other means (inline asm writing the register, setjmp) — NOTHING.

**Checked by.**  1: lines 1128-1132. 2: line 1136. 3: lines 1140-1148. 4: line 1149. 5: NOTHING.

**Tried.**  `bits.c` (`bits & (1<<k)` with `bits` a parameter, redefined in the same function in `g`), `misc.c`: no difference.

**Open.**  `ir_opt_vreg_address_taken_between` only recognises `LEA`; a PARAM whose address escapes in another form was not produced.

## `fbt_load_movable`

- hash: b9a923b9a9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Returns 1 when the word read `x` (an lval vreg operand used at `use`) may move up to instruction `at`: its address vreg is available there, the access is not volatile and nothing between `at` and `use` writes memory, calls or joins.

**Needs.**
1. `x` is an lval VREG that is not a local/stack slot/symbol (so its address is a vreg) — line 1158.
2. The access is not volatile — line 1160.
3. The address is available at `at` — line 1164 (`fbt_value_available`).
4. Nothing between writes memory or ends a block — line 1165 (`ir_range_safe` with MEM_READ and SRC_LVAL excluded).
5. The read is a whole word (the rewrite shifts the value, so a narrow load is wrong) — caller (`fold_single_bit_test`: `x` btype INT32).

**Checked by.**  1: line 1158. 2: line 1160. 3: line 1164. 4: line 1165. 5: `fold.c: fold_single_bit_test`.

**Tried.**  Did not run in any program (`bits.c` g, `misc.c` s never had the load below the mask's shift).

**Open.**  Not exercised.

## `fold_or_zero_arm`

- hash: 399ebd576f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites `d = s1 OR s2` into `ASSIGN keep` when one arm is provably all-zero after its barrel shift.

**Needs.**
1. dest is a value dest and nothing is 64-bit — lines 1253-1254.
2. `src2 SHIFT #n` has no bit that can be set (barrel-aware) — line 1257, 1259.
3. Or, without a barrel shift, `src1` has no bit that can be set — lines 1261-1265.
4. The kept operand is not a load (so the copy reads where the OR read) — line 1271.
5. The dropped use is removed and the annotation cleared — lines 1273-1274.
6. Widths: the kept operand's btype is the width the OR produced — NOTHING explicit (the OR's extension rule is the ASSIGN's).

**Checked by.**  1: lines 1253-1254. 2: line 1257. 3: lines 1261-1265. 4: line 1271. 5: lines 1273-1274. 6: NOTHING.

**Tried.**  `bfi2.c` (b, c2: zero arms made by `&`, `>>`, `^`, narrow loads, shifts by 8/24), `bfi.c`, `bf.c`: no difference. The rewrite lines 1269-1275 did not run (the zero arms were constant-folded before this rule).

**Open.**  Line 1260 (keep src1 when `m2 == 0`) did not run either.

## `fold_bfi`

- hash: 48e2784c44
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites a BFI whose operands are both constants into `ASSIGN #(val1 & ~field | (val2 & mask) << lsb)`.

**Needs.**
1. dest is a TEMP and nothing is 64-bit — lines 1284-1285.
2. lsb/width come from the side table and `0 < width`, `lsb + width <= 32` — lines 1286-1290 (no side table entry gives params 0, rejected).
3. src1/src2 made constant by `fold_materialize_consts` (single dominating def) — line 1291.
4. The BFI carries no barrel shift on src2 — NOTHING.

**Checked by.**  1: lines 1284-1285. 2: lines 1286-1290. 3: line 1291 and `fold_read_imm32` at 1293-1294. 4: NOTHING.

**Tried.**  `bfi.c`, `bf.c`, `bfi2.c` (bit-field stores merged into BFI, constants through diamonds): no difference; lines 1294-1298 (the constant fold itself) did not run.

**Open.**  The constant fold was not reached by any program.

## `fold_bfx_value`

- hash: 9cd79249ed
- status: draft
- report: none
- by: Antigravity, 2026-12-17
- kind: fact

/**Says.**  Returns 1 with `*out` = the constant result of a non-barrel, low-word UBFX/SBFX when `src1` is constant or every bit in the extracted `[lsb..lsb+width-1]` field is known via `fold_known_bits`.

**Needs.**
1. dest is a TEMP — line 1311.
2. dest and src1 are not 64-bit, src2 is an inline IMM32 — line 1313.
3. The source constant is the value the instruction would read: same low word — `fold_read_imm32`.
4. When src1 is a vreg: unique dominating def, no barrel shift on the UBFX — line 1317 and NOTHING for the annotation.
5. The encoding `lsb | width<<5` decodes like the generator — lines 1321-1324.

**Checked by.**  1: line 1311. 2: line 1313. 3: lines 1316-1318. 4: line 1317; annotation NOTHING. 5: lines 1321-1324.

**Tried.**  `bf.c`, `bfi2.c`, `mcopy.c`, `sel_o0b.c` (fields of negative constants, widths 7/8/15/16, signed and unsigned): no difference.

**Open.**  `lsb + width > 32` is computed as if defined; hardware is UNPREDICTABLE there, so no valid program can show it.

## `fold_ubfx`

- hash: 7d5f5f5eea
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites `UBFX X,#0,#w` into a copy of `X` when `X` has no bit above the field, else into `ASSIGN #result` when `X` is constant.

**Needs.**
1. Not a high-half extract (`UBFX_HI_HALF`), which names the other word — line 1341.
2. Copy case: lsb 0, 0 < width < 32, no barrel shift, `fold_mask_is_copy` — lines 1347-1348.
3. Constant case: `fold_bfx_value` — line 1351.

**Checked by.**  1: line 1341. 2: lines 1347-1348. 3: line 1351.

**Tried.**  `mcopy.c` (`unsigned char`/`short` loads, `(uint8_t)x`, `(int8_t)x` masked to 0x7f/0x80/0xff), `bf.c`, `bfi2.c`: no difference.

**Open.**  Line 1349 (copy rewrite) ran only with equal btypes.

## `fold_sbfx`

- hash: 2a48749fa6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Rewrites an SBFX with a constant source into `ASSIGN #result` (through `fold_bfx_value`); no high-half or copy handling, which SBFX does not need.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_rev64`

- hash: 3f7104c7cf
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

/**Says.**  Rewrites `REV64` of a constant (pooled I64 or inline IMM32) into `ASSIGN #bswap64(constant)`.

**Needs.**
1. src1 is a non-lval I64 or IMM32 operand — line 1405.
2. An IMM32 operand is the low word zero-extended — line 1406 (`(uint32_t)imm32`), whereas `irop_get_imm64_ex` sign-extends an IMM32.

**Checked by.**  1: line 1405. 2: NOTHING.

**Tried.**  `rv64c.c`, `bf.c` (`__builtin_bswap64` of constants that arrive through diamonds and of a 32-bit value widened to 64): no difference.

**Open.**  If a 64-bit REV64 ever gets an IMM32 operand with a negative value, the fold gives the wrong high word; no program produced an IMM32 operand here (the fold ran, but with which tag was not seen).

## `fold_def_if`

- hash: bb954f3ea1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the single dominating def of `op` at `at` when it is `op_want` and carries no barrel shift; NULL otherwise.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  

**Open.**  nothing.

## `fold_pack64_of_halves`

- hash: 19a1725e2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites a 64-bit `PACK64 a b` to `ASSIGN x` when a and b are the low and high words of x, or to `ASSIGN #v` when both are constants.

**Needs.**
1. The dest is a non-memory 64-bit value; a and b are values, not memory reads.
2. Constant path: v = (uint32)b << 32 | (uint32)a, and neither operand is a symbol, a float or memory.
3. Constant path: every later reader extends the INT64 IMM32 by sign, even when `is_unsigned` is set (v in [INT32_MIN, -1] with an unsigned dest).
4. a and b are each the only, dominating, unshifted ASSIGN to a 32-bit temp.
5. The source x of a is a 64-bit value, not memory, so a is its low word.
6. The source y of b is the only, dominating, unshifted `SHR #32` (64-bit, logical), so b is the high word of the shifted value.
7. The shift reads the same vreg as x, as a value.
8. x holds one value at the shift, at a's ASSIGN and at the PACK64.
9. The rewrite keeps the use lists right and leaves no operand that ASSIGN reads wrongly.

**Checked by.**
1. 1534.
2. 1537 with fold_read_imm32 (26-39); 1539.
3. NOTHING. 1542 only copies `is_unsigned`. `irop_get_imm64_ex` sign-extends IMM32, but `vectorize.c:493` zero-extends an unsigned one.
4. 1548-1552 with fold_def_if / fold_single_dom_def (44-73, 1426).
5. 1550, 1554.
6. 1556-1557 with fold_is_hi_shift (1467-1472).
7. 1560.
8. 1554 (x is a single-def temp); the dominance tests of 4 and 6 put both reads after x's latest definition.
9. 1562-1564; ASSIGN has no src2, so b is no longer read. The constant path has only immediates, so no use edges (1537).

**Tried.**
- 3: 8 program files with unions and shift/or over constant or partly constant words (c1, c3, e2, f1, f2, g1, h1, i1): all same, but lines 1539-1546 never ran. The condition is untested.
- Not a NOTHING, for the halves path (e1, c2): x redefined in loops and ?:, halves of two different values, `SAR`/`>>31` look-alikes: all same; 1562-1565 ran in e1.

**Open.**  The constant path (1539-1546) was never executed, so nothing about it is shown. Dumps of g1.c show constant `PACK64 #-1 PACK64 #0` left after ssa:fold, made by fold_shr_pack64, but no later ssa:fold visit reached them. Whether any reader of an unsigned INT64 IMM32 other than `vectorize.c:493` zero-extends it was not searched exhaustively; the ARM backend was only grepped. 1535 (the refusal) never ran.

## `fold_known_bits64`

- hash: c6b71d439a
- status: draft
- report: fold-rev64-imm32-zero-extended.md, imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Rewrites a 64-bit AND/OR/XOR/SHL/SHR/SAR whose 64 result bits are all known into `ASSIGN #constant`.

**Needs.**
1. The instruction writes a 64-bit integer value, not memory.
2. No barrel-shift annotation on the instruction itself.
3. Neither operand is a memory read (a volatile access would be lost).
4. Every def walked through is the only def of its temp, dominates the use, and has no barrel annotation (64-bit walk).
5. A word operand's high half is claimed zero only if the emitter and every other pass would extend it with zeros.
6. A word's possibly-set bits are an upper bound, including narrow signed values that get sign-extended.
7. Shift counts are constants in 0..63.
8. The new immediate is read back as the same 64 bits by every consumer, for either `is_unsigned`.
9. Use lists stay right after the rewrite.

**Checked by.**
1. 1706; fold.c: fold_binary (`is_value_dest`).
2. fold.c: fold_binary (returns early while the annotation remains).
3. 1717.
4. 1691-1692, fold_single_dom_def.
5. 1608 (bit 31 clear or `is_unsigned`), 1600 for immediates. Relies on `is_unsigned` being truthful: NOTHING.
6. NOTHING for a narrow signed `dd` in fold_maybe_set_bits (only 64-bit and lval defs are refused, line 140).
7. 1659.
8. NOTHING in this function (1724-1726). Known to fail in `fold_rev64` (the report above).
9. 1727-1728; the new source is an immediate.

**Tried.**
- 5: out/b.c, d.c, e.c: int/uint reinterpretation, inlined widening, params and loads: same (e.c rewrote nothing).
- 6: out/b.c, f.c, j.c: signed char/short casts and arithmetic, narrow signed loads, bitfields (c.c): same.
- 8: out/a.c, g.c, i.c, q.c, r.c: negative unsigned constants into compare, udiv/umod, float conversion, store,
  call argument, multiply, shifts: same apart from the faults below. out/n.c (`bswap64`): hit, the known report.

**Open.**
- Conditions 5, 6 and 8 are attacked, not guarded.
- The lval refusal (1718) ran (as far as the line counts show) only in out/j.c; no volatile 64-bit operand changed behaviour.
- The i.c/s.c/y.c hits and the constleak.c/constleak32.c `o0` verdicts are a backend fault, not this fold: imm-cache-survives-function-end-after-tail-call.md.

## `fold_single_bit_test`

- hash: 8f9c44ddcb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `s = 1 SHL n; d = X AND s`, where d feeds only zero tests, into `s = X SHR n; d = s AND 1`.

**Needs.**
1. q is an AND with a 32-bit TEMP dest that has one def, and neither q nor the SHL carries a barrel shift.
2. s is a 32-bit TEMP with one def, `1 SHL n`, and q is its only reader.
3. `(X & (1<<n)) != 0` equals `((X >> n) & 1) != 0` for every n the hardware can get.
4. Every reader of d only asks whether d is zero.
5. Every reader of the flags set by those tests uses only Z (or UGT/ULE after `CMP d,#0`), across blocks too.
6. The use list of d is complete.
7. A value X is the same at the SHL as at the AND, on every path.
8. A memory X: the address is available at the SHL, no write, call or asm lies between, and no other path enters.
9. A memory X is not read on a path that did not read it before (no hoist over a branch).
10. A volatile X is neither moved nor reordered.
11. X and s are 32 bits wide, and the readers read d at that width.
12. Use-def edges stay right after the rewrite.

**Checked by.**
1. fold.c:1815 (table, AND only), 1179-1186, 1202
2. 1191-1208
3. 1202-1207; LSL and LSR by register both use the low byte of n
4. 1213-1229
5. 1225, 1227 -> 1055-1079; at a jump target only the first real instruction is examined (1039-1052)
6. NOTHING here (trusts the SSA use-def maintenance of earlier passes)
7. 1125-1149 (TEMP: single def that dominates; PARAM: no dest def and no LEA)
8. 1158-1165; range.c rejects hi < lo, and IR_HZ_ALL includes JOIN_END
9. 1165 (IR_HZ_BRANCH)
10. 1160 for the moved access, 1165 (IR_HZ_VOLATILE) for the range. A `volatile` register PARAM as a plain X: NOTHING
11. 1179, 1191-1192 for X, s and d. The btype of the reader's operand c1 (1221): NOTHING
12. 1236-1239

**Tried.**
- 6: phi, select, switch and multi-reader uses of d (c.c, d.c): same.
- 7, extra: parameter written by `asm("" : "=r"(a) : "0"(b))`, by assignment, or through `&a`: same; the asm, assignment and `&a` cases keep LSL in the object code.
- 8: global store or memset between mask and read (b.c): same, not rewritten. Loops storing to `*p` (c.c): same.
- 11: `(unsigned char)`, `(short)` and `(int) > 0` of d (a.c): same, not rewritten. signed char, short and truncated 64-bit X (d.c): same.
- 3: bits 0..31 of register and memory X (a.c): same; f, g, h, k are rewritten.

**Open.**
- Attacked, not guarded: 6 and the c1 width in 11.
- Not run: a volatile register parameter as X (no portable way to observe moving its read).
- Not run: shift counts of 32 and up (undefined in C), so 3 rests on the ARM definition there.
- Not constructed: a flags reader behind a jump target whose first instruction does not read flags (5).
- Lines 1180, 1183, 1186, 1208 and 1222 (rejections) never ran.

## `fold_def_index`

- hash: 5d7f4eaf55
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of a quad in compact_instructions (trivial).

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `fold_param_unwritten`

- hash: 801b63035d
- status: draft
- report: fold-pack64-param-written-by-nested-function.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when no instruction defines the PARAM and no LEA takes its address, so it holds its entry value everywhere.

**Needs.**  1. no instruction anywhere writes the param (dest, STORE to it)
2. its address is never taken (LEA, nested-function capture, asm operand)
3. w is a plain PARAM vreg, not lval

**Checked by.**  1. the loop at 1445-1453 over all instructions (dest defining vreg); 2. only the LEA scan at 1454 (ir_opt_vreg_address_taken_between: LEA with src1 vreg == vr); capture by a nested function or an asm output is NOTHING (known report); 3. line 1441.

**Tried.**  p3.c, p4.c (param written in loop, address passed to a call, redefined in loop): same at all levels. Nested-function capture not reproduced (open report).

**Open.**  asm outputs ('+r'(param)) not tested: no host compiler for ARM asm.

## `fold_word_stable`

- hash: ed78ec4622
- status: draft
- report: fold-pack64-param-written-by-nested-function.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when a PACK64 word operand is a 32-bit non-lval IMM32, single-def TEMP or unwritten PARAM, i.e. means the same where the PACK64 is visible.

**Needs.**  1. same value at the PACK64 and at the later reader
2. a 32-bit non-lval value (not 64-bit, not sym/local)

**Checked by.**  1. IMM32 trivially; single-def TEMP: a def that dominates the PACK64 cannot re-execute between pack and use because the use is dominated by the pack (reasoned); PARAM: fold_param_unwritten (known gap). 2. line 1461.

**Tried.**  p1.c (narrow signed char/short params in PACK64 words), p3.c, p4.c: same.

**Open.**  A single-def TEMP is not checked for dominance of the use itself; relied on the dominance chain def->pack->use.

## `fold_is_hi_shift`

- hash: 43132296ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 for a SHR whose dest is INT64 and src2 is a non-lval IMM32 equal to 32.

**Needs.**  1. op is SHR (logical)
2. count is exactly 32 immediate
3. dest 64-bit

**Checked by.**  1-3: lines 1469, 1472.

**Tried.**  -

**Open.**  Does not check the barrel annotation of q; callers (fold_binary) exclude barrel ops; the second caller (pack64 halves) uses sq from fold_def_if which checks it.

## `fold_retarget_src1`

- hash: 4aae659379
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Replaces src1 of quad i by w, dropping the old use edge and adding the new.

**Needs.**  1. old is the current src1
2. use lists stay consistent for TEMPs
3. src1 slot exists

**Checked by.**  1. callers pass the src they read; 2. opt_dsl_drop_use/add_use (no-op for non-TEMP); 3. tcc_ir_set_src1 ignores ops without src1.

**Tried.**  Exercised by p1, p3, p4 (5 of 5 lines): same.

**Open.**  Constant w: add_use ignores non-VREG tags, fine. If old and w are the same vreg, drop then add keeps it.

## `fold_assign_lo_word`

- hash: a66dd410e2
- status: draft
- report: fold-pack64-param-written-by-nested-function.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Rewrites `d(int32) <- (PACK64 a b)` into `d <- a`.

**Needs.**  1. dest is a 32-bit value dest, src a non-lval INT64
2. src's single dominating def is a PACK64 without barrel shift
3. a means the same at i as at the PACK64
4. a read as a 32-bit word equals the low word of the pack

**Checked by.**  1. 1490-1492; 2. fold_def_if 1493; 3. fold_word_stable 1497 (PARAM gap known); 4. nothing tests a's btype (narrow lo word).

**Tried.**  p1.c: narrow signed char lo packed via (uint32_t) cast, truncated back: same; p4.c: loops, params whose address is passed on: same.

**Open.**  A narrow-typed lo (btype INT8/INT16 PARAM) forwarded into an INT32 ASSIGN was not shown wrong; the peephole probably inserts ZEXT first.

## `fold_shr_pack64`

- hash: 33d5eac66b
- status: draft
- report: fold-pack64-param-written-by-nested-function.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Rewrites `(PACK64 a b) SHR #32` into `PACK64 b #0`.

**Needs.**  1. SHR by 32, 64-bit dest, non-lval src
2. src is a single dominating PACK64 without barrel
3. b stable between PACK64 and here
4. PACK64 b #0 zero-extends b, equal to the logical shift

**Checked by.**  1. fold_is_hi_shift 1508, 1511; 2. 1513; 3. fold_word_stable 1517 (PARAM gap known); 4. PACK64 semantic (zero high word).

**Tried.**  p1.c hi_of/hi_full with signed narrow hi, p3.c shifts, p4.c loop: same.

**Open.**  Does not check the SHR's own is_unsigned/SAR; only SHR, which is logical.

## `fold_kb64_word`

- hash: 878660b06a
- status: draft
- report: fold-rev64-imm32-zero-extended.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Known zero/one bits of a 32-bit word operand read as 64-bit; upper half known zero when zext, a clear bit 31 or an unsigned register.

**Needs.**  1. immediates keep bits under width_mask; high half known only when widening would zero-fill/sign agree
2. a register word is zero-extended by the emitter
3. maybe_set_bits is an upper bound
4. op.is_unsigned reflects the widening type

**Checked by.**  1. 1598-1601; 2/4. the emitter claim in the comment, not tested here (NOTHING for the flag meaning, related to the open rev64 report); 3. fold_maybe_set_bits.

**Tried.**  p2.c, p3.c (negative and 0x80000000 immediates, unsigned/signed words, 8/16-bit zext) : same.

**Open.**  is_unsigned on a forwarded operand that was signed in the source expression.

## `fold_kb64_result`

- hash: d63710bd3d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Known bits of a 64-bit result of ASSIGN/ZEXT/PACK64/AND/OR/XOR/SHL/SHR/SAR from operand bits; NONE otherwise.

**Needs.**  1. operands read at `at`
2. shift counts in 0..63
3. SAR fill known only if sign known
4. ZEXT widths by btype
5. barrel annotation of q

**Checked by.**  1. callers pass def index; 2. 1659; 3. 1667 (arithmetic shift of kz/ko); 4. 1633 (unknown btype yields the wider mask, conservative); 5. checked in fold_kb64 (1692) before descending; for the top quad by fold_known_bits64 (not in group).

**Tried.**  p2.c, p3.c, p4.c: SHL/SHR/SAR/AND/OR/XOR/PACK64 chains: same.

**Open.**  Check equality of the AND/OR/XOR masks when an operand is 32-bit with zext=0 — consistent.

## `fold_kb64`

- hash: 4104e4b75c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Known bits of an operand read as 64-bit: immediates exact, words via fold_kb64_word, 64-bit TEMPs via their single dominating def.

**Needs.**  1. non-lval, non-sym
2. 64-bit imm via irop_get_imm64_ex
3. def dominates and dest is a 64-bit non-lval
4. depth/budget bound

**Checked by.**  1. 1678; 2. 1682-1687; 3. fold_single_dom_def 1691, 1695; 4. 1689.

**Tried.**  p2.c/p3.c: same.

**Open.**  fold_single_dom_def does not order def and use in the same block; fine for single-def TEMPs.

## `fold_binary`

- hash: cfd88f30de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the constant-fold rule chain on a binary quad; for barrel-annotated ones only the barrel-folding rule first.

**Needs.**  1. dest is a value dest
2. barrel shifts never ignored
3. materialize_consts only replaces constants

**Checked by.**  1. 1762; 2. 1764-1770; 3. fold_materialize_consts (not in group).

**Tried.**  p2.c-p4.c: same.

**Open.**  Lines 1763, 1767-1770 (barrel path) never reached by my programs.

## `ssa_opt_fold`

- hash: 0b33d5e460
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09; updated by Antigravity, 2026-12-18
- kind: fact

**Says.**  Runs the switch-dispatched fold rules (`OPT_SSA_SWITCH_WALK`) over all instructions, including `SELECT`, `AND`, and `OR` chains directly inside the switch arms.

**Needs.**  none beyond the types

**Checked by.**  -

**Tried.**  -

**Open.**  nothing

## `fold_maybe_set_bits`

- hash: 06025b615d
- status: draft
- report: none
- by: Antigravity, 2026-12-17
- kind: fact

**Says.**  Returns `~fold_known_bits(...).kz`, a conservative 32-bit bitmask of bits that may be 1 in `op` at `at_idx`.

**Needs.**
1. Any unmodeled op, 64-bit operand/dest, lval dest, exhausted `depth`/`*budget`, or non-dominating/multi-def source returns `0xFFFFFFFFu`.
2. `fold_single_dom_def` returns a `dq` only when `op` is a `TEMP` with `ssa_opt_def_total(vi) == 1` (`def_count == 1 && def_phi_block < 0`) and `dq` executes strictly before `at_idx` on all paths (`def_blk != use_blk` via idom, or `def_instr < use_idx` in the same block).
3. Barrel shifts on `AND`/`OR`/`XOR` `src2` are applied accurately via `fold_apply_barrel`, and shifts with barrel annotations or invalid/non-const shift counts fall back to `0xFFFFFFFFu`.
4. `ASSIGN` and `STORE` copies preserve all possibly-set bits without silent sign-extension (neither `dd` nor `s1` sign-extends a narrow value into 32 bits).
5. `SETIF`, unsigned narrow `LOAD` (`INT8`/`INT16`), and non-high-half `UBFX` bound the result bits to `1u`, `0xFFu`/`0xFFFFu`, and `(1u << width) - 1u`.

**Checked by.**
1. `depth <= 0 || --*budget <= 0 || irop_is_64bit(op)` at `fold.c:133`, `irop_is_64bit(dd) || dd.is_lval` at `140`, `default:` at `200`.
2. `fold_single_dom_def` (`fold.c:44-73`) checks `def_count == 1` and block dominance (`54, 61-71`). `vi->def_phi_block < 0` and same-block `vi->def_instr < use_idx`: NOTHING.
3. `tcc_ir_barrel_shift_at` at `142` (`AND`/`OR`/`XOR` call `fold_apply_barrel`, shifts bail on `bs` at `156` and `sh < 0 || sh >= 32` at `159`; `barrel_shift.c:181` prevents `amount == 0` for LSR/ASR/ROR).
4. `ASSIGN` checks `irop_get_btype(dd) == IROP_BTYPE_INT32 && !s1.is_lval` at `170`, `STORE` checks `TEMP && !is_local && !s1.is_lval && !irop_is_64bit(s1)` at `195-196`. Sign-extending `ASSIGN` (`dd.i32 <- s1.i8/i16`), `!irop_is_llocal(dd)`, and narrow `STORE` (`dd.i8/i16`) sign-extension: NOTHING.
5. `SETIF` at `173-175`, unsigned narrow `LOAD` at `178-184`, `UBFX` at `185-191`.

**Tried.**  `out/t03_fold_bits_phi.c`, `out/t12_fold_bits_cov.c`, `out/t24_fold_bits_cov2.c` (`same` across `AND`/`OR`/`XOR`/`SHL`/`SHR`/`SAR`, `SETIF`, `u8`/`u16` `LOAD`, `s8` cast, `UBFX`, deep budget exhaustion; 40/59 lines in `t12`).

**Open.**  Lines `157, 171, 195-198` (`STORE` into `TEMP`, barrel-shifted `SHL`/`SHR`/`SAR`); whether any pass leaves `def_phi_block >= 0 && def_count == 1` with `use_idx < def_instr` in the same block or emits sign-extending `ASSIGN`/`STORE` without `SBFX`.

## `fold_load_nonlval_imm`

- hash: 2317d55bd7
- status: draft
- report: none
- by: Antigravity, 2026-12-18
- kind: rewrites

**Says.**  Rewrites a non-lval `LOAD` of an immediate constant (`!s1.is_lval && !d.is_lval && !irop_is_float(d) && !tcc_ir_access_is_volatile`) to `ASSIGN #imm`.

**Needs.**
1. Non-lval `LOAD #imm` is semantics-equivalent to `ASSIGN #imm` (direct materialization of the constant).
2. Excludes volatile loads, floats, and actual dereference/lval loads (`s1.is_lval`).

**Checked by.**
1. `arm-thumb-mem.c:tcc_gen_machine_load_mop` emits constant materialization identical to `ASSIGN`.
2. Guards `!s1.is_lval && !d.is_lval`, `!irop_is_float(d)`, and `!tcc_ir_access_is_volatile` in `fold_load_nonlval_imm`.

**Tried.**  `test_fold_nonlval_load_imm_folds_and_resolves` in `test_ssa_opt_fold.c`, `test-golden-ir`, and `test_qemu.py`.

**Open.**  Nothing.
