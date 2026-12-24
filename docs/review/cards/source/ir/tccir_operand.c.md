# source/ir/tccir_operand.c

## `svalue_to_iroperand`

- hash: 20420005df
- status: draft
- report: struct-operand-pool-index-16bit.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: reports

**Says.**  Converts a frontend SValue (register, vreg, symbol, stack slot, constant) into a packed IROperand, adding symref / I64 / F64 / CType pool entries, and records alignment, volatility and complex/struct flags.

**Needs.**
1. A VT_LLOCAL or byte-reversed (sso) lvalue never reaches it.
2. The vreg, lval flag and physical register are carried over (register params lose lval).
3. A symbol reference keeps symbol, addend, lval and local flags.
4. Constants keep their value exactly: 32-bit inline only if it fits with the right signedness, otherwise I64 pool; floats and doubles bit-exact.
5. Signedness (and _Bool unsigned) and btype of the SValue type are encoded.
6. A struct operand's stack offset, symref index, I64 index, imm and CType index fit the 16-bit split fields.
7. Alignment mark (ALIGN4_OK) only for proven word-aligned access; packed/underaligned accesses marked.
8. Volatility mark only on non-volatile lvalues; any volatile access sets func_has_volatile_access.
9. Complex constants keep both halves.

**Checked by.**
1. 384-388.
2. 400-433.
3. 436-447 (symbol from irop_sym_as_address, flags).
4. 574-645 (fits_32bit 631, VT_LLONG 615).
5. irop_copy_svalue_info (314-324), irop_bt 392.
6. stack offset: 679-680 only. Symref index, I64 index, imm, ctype index: NOTHING.
7. 721-735.
8. 743-750.
9. 509-570 (x86_64 path 517-532 not reviewed).

**Tried.**
- 6: out/w1.c (33000 `sink(gs)` calls then struct by value of a global): wrong at tcc -O0 (verdict "o0"), reported.
- 4: out/c1.c, many 32/64-bit, narrow, unsigned, float, double, long double constants: same.
- 9, 2, 3, 7, 8: out/c2.c (complex, structs by value/return), out/c3.c (volatile, packed, arrays, 64-bit): same.
- ctype_idx wrap (65536 struct operands, locals): out/q2.c failed to run at -O0 (rc 1, no output; not analysed), not separated from a stack/code-size limit.

**Open.**  Lines 470-507 and 511-533 (x86_64 only) not reviewed. IMM32/I64 struct cases (697-709) not reached by any program (line 697-709 never ran). Judge cannot say whether -O1/-O2 differ on w1.c (verdict o0); q2.c failure at -O0 unexplained. Lines 377, 385, 388, 424-432, 442 never ran (1b physical reg without vreg, error paths).

## `iroperand_to_svalue`

- hash: f101e1c53c
- status: draft
- report: asm-input-marker-symref-not-rebuilt.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: fact

**Says.**  Rebuilds an SValue (r, c, sym, vr, type, underaligned/volatile marks) from an IROperand; its one live caller is `tcc_ir_asm_inputs_from_ir` (codegen.c:1260), which swaps the saved SValue of an inline-asm "r" input for what the optimizer left in its ASM_INPUT marker.

**Needs.**
1. `out->vr` is the operand's own vreg, tag and flags stripped, so `tcc_ir_fill_registers` allocates the right vreg.
2. `out->r` has the right kind: VT_CONST for constants, 0 for a register value, VT_LOCAL for a stack slot, VT_CONST|VT_SYM for a symbol; VT_LVAL only when the operand is an lvalue.
3. The constant is right: IMM32 sign- or zero-extended by `is_unsigned`, I64 and F64 read whole from the pool, a float read back through `c.f` as the same bits.
4. Every pool index (`pool_i64`, `pool_f64`, `pool_symref`, `pool_ctype`) is in range.
5. The type is right where it is not overridden: btype, complex, x87 long double; a caller that needs the exact C type restores it itself.
6. An lvalue comes back marked underaligned and volatile unless proven otherwise (it must not unlock LDRD or CSE).
7. A pinned register (vreg -1, tag VREG) and a STRUCT operand (ctype from the pool) are restored.
8. Parts of the operand the SValue cannot hold are not lost silently: the imaginary half of a complex double constant (pool idx+1), the VT_LOCAL half of a symref (pool flag IRPOOL_SYMREF_LOCAL), VT_PARAM of a vreg.
9. The caller calls it for every marker that is not the operand the asm was parsed with: a constant, another vreg, a symbol address, a stack address.

**Checked by.**
1. tccir_operand.c:765.
2. IMM32 815-817, VREG 806-811, STACKOFF 839-847, SYMREF 910-921, I64 876-878, F64 893-895; all but IMM32, I64 and VREG(non-lval) were never run (see Open).
3. tccir_operand.c:829-832 (IMM32), 879 (I64), 863-867 (F32). A float constant reaches the function as IMM32 with btype FLOAT32 (bits in imm32), and `c.f` overlays the low bytes of `c.i`, so it holds only on little-endian: nothing tests that.
4. NOTHING for pool_i64[idx] (879), pool_f64[idx] (892), pool_symref[idx] (905); only `tcc_ir_pool_get_ctype_ptr` (945) is range-checked and a NULL there is skipped silently.
5. tccir_operand.c:771-777 and codegen.c:1259-1261 (`vals[i].type = type`); VT_LDOUBLE comes back as VT_DOUBLE (irop_btype_to_vt_btype), which the caller hides.
6. tccir_operand.c:783-794.
7. tccir_operand.c:806-809 and 943-952; never run.
8. NOTHING (c.d at 896 takes the real half only; 910 ignores the pool flag; 846-847 restores VT_PARAM only for STACKOFF, VREG relies on `tcc_ir_fill_registers`). No asm operand of these kinds was reached.
9. NOTHING: codegen.c:1257 `if (!is_imm && (vr < 0 || vr == vals[i].vr)) continue;` skips a symbol-address marker (not `irop_is_immediate`, vreg -1). Report: asm-input-marker-symref-not-rebuilt.md (`const_var_prop` makes `unsigned *p = &g;` a symbol marker, the asm then reads the dead vreg of p).

**Tried.**
- b1.c: unsigned/signed 32-bit constants (0xF0000001, 0x80000000, 0xFFFFFFFF, INT_MIN) in asm "r" inputs, in a branch and in a loop: same, IMM32 path.
- b2.c: float constant and float parameter into "r": same (the constant arrives as IMM32 with btype FLOAT32; the F32 tag is not produced).
- n1.c: narrow constants after wrap-around (`unsigned char` 250+10, `signed char` -5, `unsigned short` 65535+2, `short` -31000) read with movzb/movsb/movzw/movsw on the host and `mov` on ARM: same.
- i1.c, i2.c: 64-bit constants and a double constant, only the low word used (`movl %k1`): same, I64 path (`c.i` with high bits set loads the right low word).
- b4.c, s1.c: marker moved to another vreg by store forwarding (struct copy, stack parameters through a buffer): same or missed, VREG path.
- g1.c, g2.c: a 64-bit input and 64-bit output (`unsigned long long`, `double`): judged "hit" (O1 high word garbage, O0 right by the accident that input and output share r0:r1), NOT reported: the ARM asm `mov %0, %1` moves one register, tcc has no %Q/%R, and `is_llong` is cleared in arm-thumb-asm.c:906, so the program has no meaning on ARM; only the host's `movq` gives it one.
- r1.c ("+r" with a constant or a copy), t3.c, h1.c (`*p` with p spilled, `q[2]`), c1.c, c2.c, j1.c, d1.c, t1-t4.c, x1.c, y2.c's other functions: the marker keeps its vreg or the operand is the saved one, so the function is not called (0 lines ran) or it is right.
- asm_sym_marker.c, asm_sym_marker2.c, y2.c (function y4, a string literal): hit, the bug above.
- asm_stack_marker.c, y2.c (y2, y3): a stack address in a variable or `&x`: the marker keeps its vreg, nothing reached.

**Open.**  Weak: at most 33 of the 105 lines ran, only the IMM32, I64 and non-lvalue VREG cases, because the one caller gives it only a marker that is an immediate or another vreg and an "r" marker is never an lvalue (an lvalue marker means "m" and is skipped). Never run: NONE 798-800, STACKOFF 836-853, F32 856-870 (the tag does not seem to be produced), F64 884-898, SYMREF 901-923 (the bug above keeps the caller from reaching it; run by hand it looks right), every `is_lval` line (783-794, 810-811, 816-817, 865-866, 877-878, 894-895, 917-918), STRUCT 819-825, 849-850, 875, 904, 943-952, complex and ldouble flags 774-777. Not looked at: whether a pass can make a marker a stack address (`Addr[StackLoc]`, STACKOFF with vreg -1: the caller would skip it the same way; no program got there), whether any other pass besides `const_var_prop` folds a symbol address into a marker, and the unit tests in tests/unit/arm/armv8m/test_ir_operand.c.

## `tcc_ir_op_set_src1_none`

- hash: 83f72dd978
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Puts IROP_NONE into the src1 slot of quad `q` (through `tcc_ir_op_set_src1`).

**Needs.**
1. `q->op` names a real op (index into `irop_config`).
2. When the op has a src1 slot, `q->operand_base + has_dest` is inside `iroperand_pool` for that op.
3. Callers that just changed `q->op` to JUMP accept that a JUMP without a src1 slot leaves the old operand in place (stale but unread).

**Checked by.**
1. `switch_collapse.c` / `returnvalue_merge.c`: `q->op` is set to a TCCIR_OP_* constant two lines before — guaranteed by the callers.
2. NOTHING in this function; `tcc_ir_op_set_src1` (line 1664-1665) trusts `operand_base`. The op is unchanged for `switch_collapse`'s SWITCH_TABLE -> JUMP (three slots before, fewer after) and for returnvalue_merge's RETURNVALUE -> JUMP.
3. `tcc_ir_op_set_src1`: `irop_config[q->op].has_src1` guard (line 1662).

**Tried.**  p05_switch.c (switch whose cases all end at one place, so the dispatch becomes JUMP/NOP), p06_retmerge.c (several `return <same const>` merged to a JUMP): same, 3 of 3 lines.

**Open.**  nothing.

## `tcc_ir_op_set_src2_none`

- hash: b46952422c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Puts IROP_NONE into the src2 slot of quad `q` (through `tcc_ir_op_set_src2`).

**Needs.**
1. `q->op` names a real op.
2. When the op has a src2 slot, `operand_base + has_dest + has_src1` is inside the pool for that op.
3. The quad is not left with a stale src2 that a later pass reads as live.

**Checked by.**
1. Callers (`switch_collapse.c`, `returnvalue_merge.c`): `q->op = TCCIR_OP_JUMP` just above.
2. NOTHING here; `tcc_ir_op_set_src2` (lines 1690, 1700) trusts `operand_base`.
3. `tcc_ir_op_set_src2`: `has_src2` guard (line 1699). JUMP has no src2, so the write is a no-op there and the old operand stays; the dump of p05/p06 showed no pass reading it.

**Tried.**  p05_switch.c, p06_retmerge.c: same, 3 of 3 lines.

**Open.**  nothing.

## `tcc_ir_set_dest_imm32`

- hash: 8341ce4607
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Stores `irop_make_imm32(-1, val, btype)` into the dest slot of instruction `index`.

**Needs.**
1. `index` is inside `compact_instructions`.
2. The op at `index` has a dest slot (otherwise silently nothing).
3. The op's dest is a branch target index when used as one (JUMP dest = instruction index), and `val` is an index in range *after* whatever renumbering the caller is doing.

**Checked by.**
1. Callers: `switch_head.c` loops `i` over `b..e` of a block being moved and rewrites targets `t` through `sh_map`; `body_essential.c`. NOTHING in the function.
2. `tcc_ir_set_dest`: `irop_config[q->op].has_dest` (line 1655).
3. `switch_head.c: sh_map` (target remap of a block that moves). NOTHING in the function itself.

**Tried.**  p05_switch.c, p07_swhead.c (Duff-style fall-through into a switch inside a loop, so the switch head moves): same, 3 of 3 lines.

**Open.**  The remap correctness belongs to `switch_head.c`; not looked at beyond the programs.

## `tcc_ir_set_src1_imm32`

- hash: 703cd99186
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Stores `irop_make_imm32(-1, val, btype)` into the src1 slot of instruction `index`.

**Needs.**
1. `index` is a valid instruction with a src1 slot.
2. For STORE_INDEXED / STORE_POSTINC the new btype may not widen a byte/half store: the callee narrows INT32 back to the old INT8/INT16 (lines 1679-1684).
3. The old src1 must not have been INT8/INT16 *as an address* while the instruction is turned from a load into a word store (the narrowing would then cut a word store to a byte).

**Checked by.**
1. Callers (`sra.c:1183`, `const_call_fold.c:181`); NOTHING in the function.
2. `tcc_ir_set_src1`: lines 1679-1684.
3. `sra.c:1182-1183`: `tcc_ir_set_dest(ir, i, lo)` first, the instruction was a STORE whose src1 is the 64-bit *value* (btype INT64), so the narrow branch does not fire.

**Tried.**  p12_constcall.c (strlen/abs of constants replaced by `#imm`, including a `signed char` result): same, 3 of 3 lines. p08/p09 (64-bit struct stores through SRA) did not reach this function (the value was not an immediate at that point).

**Open.**  Whether SRA ever turns a *load* into a store through this path (it does not in the programs); nothing else.

## `tcc_ir_set_src2_imm32`

- hash: ad6315504f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Stores `irop_make_imm32(-1, val, btype)` into the src2 slot of instruction `index`.

**Needs.**
1. `index` valid with a src2 slot.
2. The instruction is not a barrel-shift-annotated src2 whose real RHS is `src2 SHIFT #n` (a plain immediate would fold the un-shifted value). Debug build only: `tcc_ir_set_src2` aborts (line 1709).
3. `val` is the operand the op expects in src2 (UBFX: `lsb | width << 5 | hi-half`).

**Checked by.**
1. Callers (`shift_pair_ubfx.c:134`, `shift64_extract_ubfx.c:173`); NOTHING in the function.
2. NOTHING in release builds (the tripwire is `CONFIG_TCC_DEBUG` only). The callers set the op to SBFX/UBFX first, a new op with no annotation.
3. The callers compute `param`/`lsb|width<<5` themselves.

**Tried.**  p10_ubfx.c ((x<<a)>>b for unsigned, short, unsigned char, 64-bit, variable shifts): same, 3 of 3 lines.

**Open.**  The release build has no guard for 2; the UBFX callers are the only ones and clear the op first.

## `tcc_ir_op_set_dest_imm32`

- hash: e433007dff
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Stores `irop_make_imm32(-1, val, btype)` into the dest slot of quad `q`.

**Needs.**
1. `q->op` has a dest slot.
2. The dest is a branch-target index in range after the caller's renumbering.

**Checked by.**
1. `tcc_ir_op_set_dest`: `has_dest` guard (line 1647).
2. `returnvalue_merge.c` (`canonical` = index of an earlier RETURNVALUE), `switch_collapse.c` (`table->default_target`), `reroll.c` (`base`): guaranteed by callers. NOTHING here.

**Tried.**  p05_switch.c, p06_retmerge.c: same, 3 of 3 lines.

**Open.**  nothing.

## `irop_is_neg_vreg`

- hash: a88f013af9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True when `op` carries a negative vreg (type NEG + sentinel) and is not IROP_NONE.

**Needs.**  none beyond the types.

**Checked by.**  line 1777 (`IROP_W_IS_NONE`), line 1779.

**Open.**  No caller anywhere in the tree (grep over source/*.c, *.h): dead code. Never ran under the judge.

## `irop_has_no_vreg`

- hash: ffcaa8c0d6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True when `irop_get_vreg(op) == -1` (no vreg, or the constant slot `-1`).

**Needs.**  none beyond the types.

**Checked by.**  line 1784.

**Open.**  No caller in the tree (grep): dead code. Never ran under the judge.

## `irop_btype_select_lowerable`

- hash: bfa6a8d109
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True for INT32, INT8, INT16: the types a SELECT may be lowered on.

**Needs.**
1. Every type the SELECT lowering handles is listed, and no type it mishandles is.
2. INT8/INT16 operands must still be sign/zero-correct after lowering: `is_unsigned` lives on the operand, not in the btype.

**Checked by.**
1. Lines 1799-1800; 64-bit and float are excluded (a SELECT of a pair is not lowered).
2. NOTHING here: the predicate answers "yes" for a narrow *signed* value even when the two arms were built by `irop_make_imm32(-1, v, dest_btype)` with `is_unsigned = 0` (if_convert.c:115-116). Whether that matters is left to the lowering.

**Tried.**  p01_neg_narrow.c (`-(a>b)` on signed char / short / unsigned short / unsigned char), p02_ret_narrow.c (return diamonds of signed/unsigned char/short and mixed-width constants), p03_call_narrow.c (same call with narrow constants in both arms), p04_assign_narrow.c (assign diamonds on signed char, short, unsigned short, globals, `*p`): all same, 2 of 2 lines. Sign of every narrow result matched the hosts.

**Open.**  nothing.

## `irop_is_64bit_w`

- hash: 294e241954
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True when the btype of word `w` is INT64 or FLOAT64.

**Needs.**  none beyond the types.

**Checked by.**  lines 1806-1807.

**Open.**  A `_Complex`/x87 long double is FLOAT64 + `is_complex` and answers yes here, no in `irop_needs_pair_w`'s ARM sense; x86-only, not reachable on this target.

## `irop_needs_pair_w`

- hash: 8b30e160b5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True when word `w` needs two registers: `is_complex`, or btype INT64 / FLOAT64.

**Needs.**  none beyond the types.

**Checked by.**  lines 1818, 1820-1821.

**Tried.**  p08_sra64.c, p09_sra64.c, p13_float.c, p10_ubfx.c (64-bit values and float/double locals): same, 6 of 6 lines.

**Open.**  nothing.

## `irop_is_immediate_w`

- hash: 8ea17b2ba3
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True for a constant *value*: tag IMM32/F32/I64/F64 and not `is_lval`.

**Needs.**
1. An lvalue immediate is an address to read through, never the loaded value.
2. A SYMREF (symbol address) is not an immediate value.
3. A STACKOFF is not an immediate.

**Checked by.**
1. line 1839.
2, 3. line 1841 (tag list).

**Tried.**  Every program (p01-p15) ran it: same, 6 of 6 lines. The MMIO form `*(volatile unsigned *)0x40000000` cannot run on the hosts, so that path is covered by reading only.

**Open.**  nothing.

## `irop_is_lval_imm_addr`

- hash: d1234c6eae
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True for an absolute-address operand: `is_lval`, not a SYMREF, tag IMM32 or I64.

**Needs.**
1. Its only caller (`null_store_dom_return.c:178`) then asks `irop_get_imm64_ex == 0`, so a zero IMM32 lvalue must be a real NULL store, not a folded `base + 0` address.

**Checked by.**  NOTHING here; the caller checks `dest.is_lval && !irop_is_local(dest)` first (line 175), which keeps stack slots out.

**Tried.**  p03_call_narrow.c ran 4 of 4 lines, same. A store through NULL is undefined, so the interesting case cannot be judged.

**Open.**  Whether a TAG_I64 lvalue exists on this 32-bit target (a 64-bit constant as an address): none found.

## `irop_is_plain_imm`

- hash: dcb60fda38
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True for a constant that is neither a symbol address nor an lvalue address.

**Needs.**  none beyond the types.

**Checked by.**  line 1858 (`irop_is_immediate`, `!irop_is_sym`, `!is_lval`).

**Tried.**  p12_constcall.c, p13_float.c: same, 2 of 2 lines.

**Open.**  nothing.

## `irop_get_imm64_ex`

- hash: 9892fd120f
- status: draft
- report: struct-operand-pool-index-16bit.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the 64-bit value of an operand: sign-extended IMM32, STACKOFF offset, pooled I64/F64, F32 raw bits; 0 otherwise.

**Needs.**
1. An IMM32 whose btype is INT64 holds a sign-extended 32-bit value (else the upper half is lost).
2. A STACKOFF of a STRUCT keeps its offset in `u.s.aux_data` (16 bits) and nothing else.
3. I64/F64: `pool_idx` is inside the pool; otherwise 0 is returned, indistinguishable from a real 0.
4. F32: the value is the raw bit pattern, not the number.
5. `ir` non-NULL for pooled tags.

**Checked by.**
1. NOTHING: every caller that builds a 64-bit constant goes through `irop_make_i64` (const_sim.c:1646-1648, diamond_store_fwd.c:385-386 test `val == (int32_t)val` first). No check in the getter.
2. lines 1871-1872.
3. `tcc_ir_pool_get_*_ptr` (bounds check, lines 192, 199) — the function turns an out-of-range index into 0, silently.
4. line 1885.
5. lines 1876, 1888.

**Tried.**  p08/p09 (64-bit struct fields through `int64_t *`), p11 (struct copy with a 40 KB frame, so a struct STACKOFF offset past 32767 — lines 1869-1873 did not run, the offset is not read through this getter on that path), p13 (float/double constants, 1e300, 1e-300): same; 15 of 25 lines, never 1882-1896 (`ir == NULL`).

**Open.**  The 16-bit `aux_data` symref index is the open report. Not tried: a struct STACKOFF whose offset does go through line 1872 with a value past 32767 (needs a frame layout the programs did not produce).

## `irop_get_sym_ex`

- hash: cf3456cf40
- status: draft
- report: struct-operand-pool-index-16bit.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the `Sym *` of a SYMREF operand (pool index in `u.pool_idx`, or in 16-bit `u.s.aux_data` for a STRUCT), NULL otherwise.

**Needs.**
1. `op` is a SYMREF, `ir` non-NULL.
2. A STRUCT operand's symref index fits 16 bits.
3. The index is inside the pool.

**Checked by.**
1. lines 1902, 1904.
2. NOTHING: `(uint16_t)op.u.s.aux_data` (line 1907) silently wraps — that is the open report.
3. `tcc_ir_pool_get_symref_ptr` (line 206).

**Tried.**  p14_symref.c (struct copy from a static, nested struct, array of structs), p15_bitfield.c, p11: same, 7 of 8 lines (1905, `ir == NULL`, never ran).

**Open.**  the open report only.

## `irop_get_symref_ex`

- hash: 2aa532bbf0
- status: draft
- report: struct-operand-pool-index-16bit.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the `IRPoolSymref *` of a SYMREF operand, same index rule as `irop_get_sym_ex`, NULL otherwise.

**Needs.**  as `irop_get_sym_ex`: SYMREF, `ir` non-NULL, 16-bit struct index in range.

**Checked by.**  lines 1914, 1916 for 1; NOTHING for 2 (line 1919 truncates); `tcc_ir_pool_get_symref_ptr` for 3. The two getters share one index rule and agree line for line (1907 and 1919).

**Tried.**  p14, p15, p11: same, 5 of 7 lines (1915-1917 never ran: `ir == NULL`).

**Open.**  the open report only.

## `irop_get_vreg_w`

- hash: e741ff32c1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Decodes the vreg of a raw word: -1 for type 0 or IROP_NONE, `-(idx+1)` for the negative sentinel, else `type << 29 | position`.

**Needs.**
1. It must be the inverse of `irop_set_vreg` for every word `irop_set_vreg` writes: vreg >= 0 and vreg in -1..-16.
2. IROP_NONE answers -1, not a number with the type bits set.
3. A type-NEG word without the sentinel bits (only IROP_NONE) must not be mistaken for a vreg.

**Checked by.**
1. Lines 1938-1939 return `~(position & 0xF)` = `-(idx+1)` for the sentinel `irop_set_vreg` writes at line 1976; positive vregs round-trip through lines 1981-1982 <-> 1941. Read and checked; the judge cannot reach it on the host cross (inlined in tccir_operand.h:444, same body) — `irop_make_vreg`/`irop_make_stackoff` (which call `irop_set_vreg`) ran in every program and every vreg read back correctly.
2. line 1936 (`IROP_W_IS_NONE`), also 1932 for the 9-byte layout where the word is -1.
3. line 1932 catches type 0; type NEG without sentinel falls to line 1941, which yields a negative int32 anyway, so no pass mistakes it for a vreg >= 0.

**Tried.**  Nothing can reach the out-of-line copy in the judge's builds (did not run in all 15 programs); the inlined twin ran everywhere with no wrong vreg observed.

**Open.**  Only the self-hosted ARM build (`__TINYC__` && `__arm__`) executes this copy; not exercised here.

## `int32_t`

- hash: 0571df534c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  `irop_get_vreg(op)`: the vreg of an operand, through `irop_get_vreg_w(op.vr)`.

**Needs.**  none beyond the types.

**Checked by.**  line 1946.

**Open.**  Inlined on the host cross (tccir_operand.h:460); the out-of-line copy did not run under the judge.

## `irop_init_phys_regs`

- hash: 2a0c521792
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Clears the flag bits the constructors leave: `is_unsigned`, `is_param`, `aux`, and `ldbl` on the 9-byte layout.

**Needs.**
1. Every bit of IROperand outside `vr` and `u` is cleared, so two equal operands compare equal byte for byte.
2. Callers that need a flag set it *after* the call.

**Checked by.**
1. lines 1952-1954, 1963 — these are all the remaining fields of the struct (tccir_operand.h:148-157: `is_unsigned`, `is_param`, `ldbl`, `aux`). The 8-byte layout keeps those flags inside the word, which every constructor zeroes first.
2. `irop_make_stackoff`: line 2031; `lea_fold.c:559`, `sra.c:1141`: set after.

**Tried.**  Ran in all 15 programs (6 of 6 lines), same. p12/p04/p15 depend on `is_unsigned`/`aux` of fresh operands.

**Open.**  nothing.

## `irop_set_vreg`

- hash: a1dbd44d40
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Writes the vreg fields: negatives as type NEG + sentinel + `(-vreg-1) & 0xF`, others as type/position bitfields.

**Needs.**
1. No caller passes a vreg below -16: all of -17, -18, ... are clamped to -16 (line 1974) and collide.
2. The caller has `vr = 0` first for non-negative vregs? No: both branches write position and vreg_type fully, so not needed.
3. -1 must decode back to -1 ("no vreg") and -2..-16 to themselves.

**Checked by.**
1. NOTHING in the function (line 1974 clamps silently). By reading: the only negative value any caller passes is -1 (`irop_make_*(-1, ...)` throughout source/opt and source/backend); vreg allocators only return >= 0. Line 1974 never ran in 15 programs.
3. `irop_get_vreg_w` lines 1938-1939.

**Tried.**  Line 1974 (the clamp) is unreachable from a program: no pass creates a vreg < -1.

**Open.**  nothing reachable.

## `irop_make_none`

- hash: 9f956bbd3e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the IROP_NONE operand: `IROP_NONE_WORD`, `u = 0`, flags clear.

**Needs.**  none beyond the types.

**Checked by.**  lines 1989-1991.

**Open.**  nothing.

## `irop_make_vreg`

- hash: 41f7c38203
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns a fresh VREG operand of btype `btype` with no flags.

**Needs.**
1. `vreg` decodes back exactly (see `irop_set_vreg`).
2. The caller copies `is_unsigned` / `aux` from the operand it replaces when the new one stands for the same value.

**Checked by.**
1. `irop_set_vreg` lines 1981-1982.
2. NOTHING in the constructor: it clears the flags (line 2004) and leaves them to the caller — `switch_to_data.c:487` and `lea_fold.c:486` do copy `is_unsigned`, `if_convert.c:453/474` build a plain INT32 temp.

**Tried.**  p04 (assign diamonds with unsigned short, which go through `if_convert.c:474`), p13, p15: same, 9 of 9 lines; no sign error seen on a SELECT result.

**Open.**  nothing.

## `irop_make_imm32`

- hash: 639db50b17
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns an IMM32 operand: vreg, value, btype, `is_lval = 0`, flags clear.

**Needs.**
1. `val` is already in the width of `btype` (an INT8/INT16 immediate must be sign- or zero-extended to 32 bits as the `is_unsigned` the caller sets later demands).
2. `vreg` is -1 or decodes back.

**Checked by.**
1. NOTHING in the constructor. Callers: `if_convert.c:115-116` pass literals `-1`/`0`; `const_call_fold.c:181` passes the cached value; `sra.c:1183` passes an explicit `(int32_t)(uint32_t)c`.
2. `irop_set_vreg` lines 1981-1982.

**Tried.**  p01-p04 (narrow SELECT arms with -100, -30000, 40000, 65535), p12: same, 9 of 9 lines.

**Open.**  nothing.

## `irop_make_stackoff`

- hash: d232c35b27
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns a STACKOFF operand at `offset` (in `u.imm32`) with the lvalue and parameter flags.

**Needs.**
1. `btype` is not STRUCT: `u.imm32 = offset` overwrites `u.s.ctype_idx` and `u.s.aux_data`, which a struct operand needs.
2. `is_param` is set after `irop_init_phys_regs` (which clears it).

**Checked by.**
1. NOTHING in the constructor. Callers pass the loaded/stored width (`lea_fold.c:481-485` tests `width_op.btype != IROP_BTYPE_STRUCT` first and has a separate path at 531-535 for struct; `sra.c:1140` passes a scalarised field's type; `small_memset_to_store.c:133`, `memmove_to_indexed_stores.c:957` pass a chunk/store width).
2. line 2031.

**Tried.**  p11 (struct copies in a 40 KB frame), p14 (struct from static), p15 (bitfields): same, 10 of 10 lines. A struct-btype STACKOFF through this constructor would read back as a 16-bit offset; no caller does it.

**Open.**  nothing.

## `irop_make_f32`

- hash: dc03ddd827
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns an F32 operand holding the raw bit pattern `bits`, btype FLOAT32.

**Needs.**  none beyond the types.

**Checked by.**  lines 2040-2044.

**Open.**  Did not run in any program (the float constants of p13 were folded before a pass built an F32 operand: lines 2035-2046 not reached). By reading only.

## `irop_make_i64`

- hash: bbd8bf8b4b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns an I64 operand naming pool entry `pool_idx`, btype `btype`.

**Needs.**  `pool_idx` is an entry `tcc_ir_pool_add_i64` returned for that same value.

**Checked by.**  NOTHING in the constructor; callers do `tcc_ir_pool_add_i64(ir, val)` in the argument (const_sim.c:1648, diamond_store_fwd.c:386, vectorize.c:537).

**Tried.**  p08, p09, p13: same, 9 of 9 lines.

**Open.**  nothing.

## `irop_make_f64`

- hash: 84e4775220
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns an F64 operand naming pool entry `pool_idx`, btype FLOAT64.

**Needs.**  `pool_idx` is an entry `tcc_ir_pool_add_f64` returned for those bits.

**Checked by.**  NOTHING in the constructor; callers pass `tcc_ir_pool_add_f64(ir, bits)` directly (const_sim.c:1643, sl_forward.c:2224-2226).

**Tried.**  p13 (double constants 1.5, -2.25, 1e300, 1e-300 in diamonds and loops): same, 9 of 9 lines.

**Open.**  nothing.

## `irop_make_symref`

- hash: bd3b5a9346
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns a SYMREF operand naming pool entry `pool_idx`, with the lvalue flag and btype.

**Needs.**
1. `pool_idx` is an entry `tcc_ir_pool_add_symref` returned.
2. A struct-btype symref must not be built this way (index would land in `u.pool_idx`, read back from 16-bit `u.s.aux_data`).

**Checked by.**
1. NOTHING in the constructor; callers pass `tcc_ir_pool_add_symref(...)` inline (sum_idiom.c:496, vectorize.c:2518, bitfield_unit_narrow.c:328-329).
2. NOTHING: all callers pass a scalar btype (FUNC, INT8/INT16 at bitfield_unit_narrow.c:329).

**Tried.**  p14, p15: same, 9 of 9 lines.

**Open.**  nothing.

## `irop_has_vreg_w`

- hash: c595fdfd72
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  True when word `w` has a vreg: `vreg >= 0` or `< -1` (a negative temp local); -1 and IROP_NONE answer no.

**Needs.**
1. It must agree with `irop_get_vreg_w`: exactly the words that decode to -1 answer no.
2. A constant built with `irop_make_*(-1, ...)` has no vreg.

**Checked by.**
1. line 2096-2097, on the decoder's answer; the two are used together in tccir.h:594/611.
2. `irop_set_vreg` line 1976 (`-1 -> idx 0`) and the decoder line 1939 (`~0 == -1`).

**Tried.**  Ran in all 15 programs, same, 4 of 4 lines.

**Open.**  nothing.

## `tcc_ir_op_get_scale`

- hash: 075f93e333
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the 4th operand (scale of an indexed load/store) of q.

**Needs.**  1. q's opcode really has a 4th operand slot (MLA, SELECT, LOAD/STORE_INDEXED); otherwise the slot is the next instruction's dest.
2. Pool index is inside the pool.

**Checked by.**  1. NOTHING in the function (no irop_config / op test); callers guard by opcode: lea_fold.c matches indexed ops, reroll.c line 195 filters to the four ops, regalloc.c uses tcc_ir_op_is_mac / INDEXED tests, cmp_imm_swap.c tests SELECT.
2. line 1606 (index < iroperand_pool_count; also >= 0).

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  Whether the last instruction's 4th slot can fall inside the pool but belong to a later-allocated instruction (pool count is only an upper bound). Not examined.

## `tcc_ir_op_get_accum`

- hash: 13c8a36afb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the 4th operand (MLA accumulator, also the indexed-op scale slot) of q.

**Needs.**  1. q's opcode really has a 4th operand slot (MLA, SELECT, LOAD/STORE_INDEXED); otherwise the slot is the next instruction's dest.
2. Pool index is inside the pool.

**Checked by.**  1. NOTHING in the function (no irop_config / op test); callers guard by opcode: lea_fold.c matches indexed ops, reroll.c line 195 filters to the four ops, regalloc.c uses tcc_ir_op_is_mac / INDEXED tests, cmp_imm_swap.c tests SELECT.
2. line 1615 (index < iroperand_pool_count; also >= 0).

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  Whether the last instruction's 4th slot can fall inside the pool but belong to a later-allocated instruction (pool count is only an upper bound). Not examined.

## `tcc_ir_op_accum_vreg`

- hash: c175ab6c44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Vreg of the accumulator slot of q.

**Needs.**  1. as tcc_ir_op_get_accum: q has a 4th operand.
2. an IROP_NONE result maps to vreg -1 in irop_get_vreg.

**Checked by.**  1. callers (du_chains.c:121, zero_half64.c:368) guard with tcc_ir_op_is_mac.
2. irop_get_vreg (other file, not read).

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  nothing

## `tcc_ir_op_set_accum`

- hash: 2810c4e688
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Overwrites the 4th operand slot of q with op.

**Needs.**  1. q has a 4th operand slot (MLA, SELECT, INDEXED).
2. pool index in range.

**Checked by.**  1. NOTHING in the function: unlike set_dest/src1/src2 it consults no irop_config; callers guard by opcode or position: cmp_imm_swap.c:166 (SELECT only), ssa.c:1094 (MLA only), regalloc_entry.c:235 (tcc_ir_op_is_mac); the others (sret_nrvo.c:383, global_addr_hoist.c:456/784, rewrite.c:78, cprop.c:183/1111, regalloc_entry.c:339/548/866) were not traced by the verifier.
2. line 1628 checks against pool count only, so for a 3-operand op the write would silently clobber the next instruction's dest.

**Tried.**  op1.c/op2.c (verifier) did not run it: no MLA/SELECT 4th operand was rewritten in their IR. op3.c (inlined `3 < x` select, inlined mac with constant accum, dot-product MLA loops): `same`, still not run (the inliner already put the constant second; the MLA is fused with no later accum rewrite). (rework, Opus 2026-12-10) op4.c (selects on a compare whose first operand sccp folds to a constant: `n = 0; n < iters ? a : b`, and MLA loops/expressions with a call across the accumulator's live range): `same`, 5 of 5 lines ran; which of the callers wrote the slot was not traced.

**Open.**  sret_nrvo.c k==3 case: is k only 3 for ops that have a 4th operand?

## `tcc_ir_op_get_cond`

- hash: bb169eb7b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the 4th operand (SELECT condition) of q.

**Needs.**  1. q's opcode really has a 4th operand slot (MLA, SELECT, LOAD/STORE_INDEXED); otherwise the slot is the next instruction's dest.
2. Pool index is inside the pool.

**Checked by.**  1. NOTHING in the function (no irop_config / op test); callers guard by opcode: lea_fold.c matches indexed ops, reroll.c line 195 filters to the four ops, regalloc.c uses tcc_ir_op_is_mac / INDEXED tests, cmp_imm_swap.c tests SELECT.
2. line 1635 (index < iroperand_pool_count; also >= 0).

**Tried.**  op1.c (verifier, ternary) ran 4 of 5 lines; same at all levels.

**Open.**  Whether the last instruction's 4th slot can fall inside the pool but belong to a later-allocated instruction (pool count is only an upper bound). Not examined.

## `tcc_ir_op_cond_imm`

- hash: 7f25b3b156
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Immediate value of the SELECT condition operand as int64.

**Needs.**  1. q is a SELECT.
2. the condition operand is an immediate (otherwise irop_get_imm64_ex returns 0, which reads as a valid condition token).

**Checked by.**  1. if_convert.c:217 and branch.c:967 take q from SELECT matching; I did not verify each.
2. NOTHING: irop_get_imm64_ex default case returns 0 and the function does not check irop_is_immediate; callers are expected to.

**Tried.**  op1.c (verifier, ternary) ran 2 of 2 lines; same at all levels. Whether the callers check for an immediate condition was not traced.

**Open.**  Whether if_convert.c and branch.c check the condition is immediate before calling.

## `tcc_ir_op_set_dest`

- hash: 89005dedcc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Stores irop into the dest slot of the quad, doing nothing if the opcode has no such slot.

**Needs.**  1. the opcode has this operand (irop_config).
2. the offset counts the earlier present slots.
3. the index/q is valid.

**Checked by.**  1. line 1647 (irop_config has_dest).
2. dest is always slot 0: operand_base with no offset (line 1649).
3. NOTHING (no bound check on index or pool) - callers pass live instruction indices.

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  nothing

## `tcc_ir_set_dest`

- hash: f597c846de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Stores irop into the dest slot of the quad, doing nothing if the opcode has no such slot.

**Needs.**  1. the opcode has this operand (irop_config).
2. the offset counts the earlier present slots.
3. the index/q is valid.

**Checked by.**  1. line 1655 (irop_config has_dest).
2. dest is always slot 0: operand_base with no offset (line 1657).
3. NOTHING (no bound check on index or pool) - callers pass live instruction indices.

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  nothing

## `tcc_ir_op_set_src1`

- hash: 5ae02d1238
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Stores irop into the src1 slot of the quad, doing nothing if the opcode has no such slot.

**Needs.**  1. the opcode has this operand (irop_config).
2. the offset counts the earlier present slots.
3. the index/q is valid.

**Checked by.**  1. line 1662 (irop_config has_src1).
2. offset computed from has_dest/has_src1 on the following line.
3. NOTHING (no bound check on index or pool) - callers pass live instruction indices.

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  nothing

## `tcc_ir_set_src1`

- hash: 1f6e3d32b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  As tcc_ir_op_set_src1 by index; a STORE_INDEXED/POSTINC value rewrite from a 32-bit operand keeps an old int8/int16 width.

**Needs.**  1. opcode has src1.
2. offset right.
3. a rewrite on a narrow store value must not widen the store.
4. a narrowed width stays right when the new operand is really 32 bit (value only low bits used).

**Checked by.**  1. line 1671.
2. line 1673.
3. lines 1679-1684.
4. Reasoned: a byte/half store only writes the low bits, so keeping the narrow btype is right; only the INT32 case is rewritten, not INT64 or float.

**Tried.**  op1.c/op2.c (verifier) ran 6-7 of 11 lines; the narrow STORE_INDEXED/POSTINC value rewrite (1680-1683) was not reached. Same at all levels.

**Open.**  Does tcc_ir_op_set_src1 (no such narrowing) get used for the same ops by a pass that forwards a wider temp? Inconsistent pair: set_src1 lacks the guard.

## `tcc_ir_op_set_src2`

- hash: 29b1766b3f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Stores irop into the src2 slot of the quad, doing nothing if the opcode has no such slot.

**Needs.**  1. the opcode has this operand (irop_config).
2. the offset counts the earlier present slots.
3. the index/q is valid.

**Checked by.**  1. line 1690 (irop_config has_src2).
2. offset computed from has_dest/has_src1 on the following line.
3. NOTHING (no bound check on index or pool) - callers pass live instruction indices.

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  nothing

## `tcc_ir_set_src2`

- hash: d490a6055b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  As tcc_ir_op_set_src2 by index; in debug builds aborts if an immediate replaces a barrel-shift-annotated register src2.

**Needs.**  1. opcode has src2.
2. offset right.
3. no immediate into a barrel-shifted src2 (the folded value would drop the shift).

**Checked by.**  1. line 1699.
2. line 1701.
3. only under CONFIG_TCC_DEBUG (1702-1716), and tcc_ir_op_set_src2 has no such check; release builds NOTHING.

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  Release builds: any pass substituting an immediate into a barrel-shifted src2 silently drops the shift. Not probed; needs a pass doing it, none found by reading.

## `tcc_ir_set_dest_none`

- hash: b5085fcb6c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: rewrites

**Says.**  Clears the dest slot via tcc_ir_set_dest.

**Needs.**  as tcc_ir_set_dest.

**Checked by.**  delegated to tcc_ir_set_dest.

**Tried.**  op1.c/op2.c (verifier) did not run it (callers body_essential.c:581, const_return_uninit_elide.c:320 fold a whole body to one return). (rework, Opus 2026-12-10) op3.c const_ret/const_ret2 (a loop or local-array body with no effect and every return the same constant, body_essential's rv_ok collapse): `same`, 3 of 3 lines ran, output right at every level.

**Open.**  nothing

## `tcc_ir_set_src1_none`

- hash: 52f6a946e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Clears the src1 slot via tcc_ir_set_src1.

**Needs.**  as tcc_ir_set_src1.

**Checked by.**  delegated to tcc_ir_set_src1.

**Tried.**  op2.c (verifier, constant switch folded to a jump, const_prop_tmp.c:221) ran 3 of 3 lines; same.

**Open.**  nothing

## `tcc_ir_set_src2_none`

- hash: f7e7a86767
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Clears the src2 slot via tcc_ir_set_src2.

**Needs.**  as tcc_ir_set_src2.

**Checked by.**  delegated to tcc_ir_set_src2.

**Tried.**  op1.c/op2.c (verifier: MLA-shaped, indexed load/store, ternary, narrow stores, constant switch) ran it; same at all levels.

**Open.**  nothing

## `tcc_ir_get_dest`

- hash: 110cd4283f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the dest operand of instruction `index`, or IROP_NONE if the op has no dest or the slot is past the pool.
**Needs.**  none beyond the types (index valid: caller).
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  p3.c (opus verification; lexpand of a 64-bit value that is neither constant nor a local/global lvalue, longlong.c:142): 5 of 7 lines ran (not the IROP_NONE returns 1293-1295), same.
**Open.**  nothing.

## `tcc_ir_barrel_shift_at`

- hash: 89d7ecd72f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the barrel-shift byte kept for q's orig_index, 0 if absent or out of range.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing (trivial).
**Open.**  nothing.

## `tcc_ir_fp_contract_at`

- hash: d4651cdc81
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the FP-contract bit for q's orig_index, 0 if absent or past the table.
**Needs.**  1. bit set only for FADD/FSUB written in one expression with the product (writer's job). 2. orig_index unique per instruction.
**Checked by.**  1. gen/float.c caller of tcc_ir_set_fp_contract. 2. NOTHING here (known: insert-orig-index-zero-alias.md).
**Tried.**  p2.c (hard float, `t=a*b; t+c` vs `a*b+c`): same at all levels.
**Open.**  clones/rewrites that change a non-marked op into a marked orig_index not examined.

## `tcc_ir_set_fp_contract`

- hash: b38638ed39
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets the bit for orig_index, growing the zeroed table by doubling.
**Needs.**  1. orig_index >= 0. 2. new length covers byte orig_index>>3. 3. new tail zeroed. 4. realloc success (tcc_realloc aborts).
**Checked by.**  1. line 1316. 2. while loop 1322. 3. memset 1325. 4. tcc_realloc.
**Tried.**  p2.c reached it (10/12 lines); no difference.
**Open.**  int overflow of len<<=1 only for absurd indexes.

## `tcc_ir_zero_half64_at`

- hash: 9d97486ce2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the zero-half byte for q's orig_index, 0 if absent/out of range.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing (trivial).
**Open.**  nothing.

## `tcc_ir_shift64_dead_half_at`

- hash: b41e4c76a7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the dead-half byte for q's orig_index, 0 if absent/out of range.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing (trivial).
**Open.**  nothing.

## `tcc_ir_bfi_params_at`

- hash: b42303c39b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the BFI params for q's orig_index, 0 if absent/out of range.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing (trivial).
**Open.**  nothing.

## `tcc_ir_op_src1_ref`

- hash: bc4c3614a8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Pointer to src1 slot, or &ir_op_none.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1358), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_get_src1`

- hash: be056096f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns src1 operand (offset by has_dest) or IROP_NONE if absent or past pool.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing (trivial).
**Open.**  nothing.

## `tcc_ir_op_src2_ref`

- hash: 68eb6e8b48
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Pointer to src2 slot, or &ir_op_none.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1372-1377), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_op_dest_vreg`

- hash: ba54dd8095
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Vreg of dest slot, -1 if no dest or no vreg type bits.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1379-1537), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_op_src1_vreg`

- hash: b63c2f7889
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Vreg of src1 slot, -1 if none.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1379-1537), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_op_src2_vreg`

- hash: 299c31d1b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Vreg of src2 slot, -1 if none.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1379-1537), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_op_dest_has_vreg`

- hash: e210b329ff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Whether dest operand names a vreg.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1379-1537), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_op_src1_has_vreg`

- hash: fe97294d25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Whether src1 operand names a vreg.
**Needs.**  none beyond the types.
**Checked by.**  n/a (trivial). Orig_index-keyed ones are only as good as the writer: see insert-orig-index-zero-alias.md.
**Tried.**  nothing ran it: the out-of-line copy is under `#ifndef TCC_IROP_INLINE_ACCESSORS`, and the host cross (the judged, instrumented build) defines it and uses the inline copy in tccir.h; only the native tcc has this one.
**Open.**  unreachable: compiled out of every judged compiler: this out-of-line copy sits in `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1379-1537), and tccir_operand.h:374-376 defines that macro unless tcc itself is compiled by an ARM tcc (`!defined(__TINYC__) || !defined(__arm__)`); the judged armv8m-tcc (soft/hard) and x86_64-tcc are gcc-built, so they use the static inline copy in tccir.h/tccir_operand.h instead (the judge counts the .c lines). Only the native device tcc (built by armv8m-tcc for the romfs) compiles it.

## `tcc_ir_op_src1_is_local`

- hash: f7406f18b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns irop_is_local of the src1 operand (the none operand when the op has no src1).

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021).

## `tcc_ir_op_dest_u_imm32`

- hash: f0b4e9579f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the raw imm32 union field of the dest operand, whatever its tag.

**Needs.**
1. dest slot exists (op has a dest)
2. dest is IMM32-tagged (a branch target)

**Checked by.**
1. ir_op_dest_ptr gives ir_op_none when no dest (imm32 0); IROP_SLOT supplies the pool slot.
2. NOTHING in the function: callers (bool_diamond_branch.c) test op == JUMP/JUMPIF first.

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021). Callers other than bool_diamond_branch not read.

## `tcc_ir_op_src1_is_imm`

- hash: e155fb0df8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns irop_is_immediate of src1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021).

## `tcc_ir_op_src2_is_imm`

- hash: c0b55e2def
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns irop_is_immediate of src2.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021).

## `tcc_ir_op_get_src1_or_2`

- hash: d4e4949b35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Picks src2 if pick_src2 else src1.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021).

## `tcc_ir_op_get_dest_or_src1`

- hash: e968666a47
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Picks src1 if pick_src1 else dest.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021).

## `tcc_ir_op_get_slot`

- hash: 7c4b910f4a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Slot 0 dest, 1 src1, anything else src2.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  No program can run this copy: it is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537), compiled only when armv8m-tcc builds the device tcc (tccir_operand.h:375); the gcc-built cross the judge runs uses the static inline twin in tccir.h. out/p1.c: did not run.

**Open.**  unreachable: this out-of-line copy is inside `#ifndef TCC_IROP_INLINE_ACCESSORS` (tccir_operand.c:1353-1537); tccir_operand.h:374-376 defines the macro unless `__TINYC__ && __arm__`, so it is compiled only into the device tcc that armv8m-tcc builds, never into the gcc-built armv8m-tcc (soft/hard) or x86_64-tcc the judge runs; those call the static inline twin in tccir.h (1902-2021).

## `ir_op_imm`

- hash: 6e58b95820
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the 64-bit immediate of operand slot `slot` of q, 0 when absent or out of the pool.

**Needs.**
1. present means the op has that operand
2. slot index below iroperand_pool_count
3. operand is an immediate: otherwise the value is a stack offset, float bits or 0

**Checked by.**
1. callers pass irop_config has_* flags.
2. line 1543 bounds check.
3. NOTHING here: callers test tcc_ir_op_*_is_imm / op kind (alias.c, memref.c do).

**Tried.**  p1.c in out/ ran 5 of 7 lines, no difference.

**Open.**  STACKOFF and F32 operands return a number too; a caller that skips the is_imm test would misread. Not hunted.

## `tcc_ir_op_dest_imm`

- hash: 056cfa1ab0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Immediate of the dest operand via ir_op_imm.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial

**Open.**  nothing

## `tcc_ir_op_src1_imm`

- hash: 02f9c46313
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Immediate of the src1 operand via ir_op_imm.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial

**Open.**  nothing

## `tcc_ir_op_src2_imm`

- hash: ba67fad2ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Immediate of the src2 operand via ir_op_imm.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial

**Open.**  nothing

## `tcc_ir_op_src1_sym`

- hash: 7823d41939
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the Sym of a SYMREF src1, NULL otherwise.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  trivial

**Open.**  nothing

## `tcc_ir_call_clobbers_nothing`

- hash: 665658dd7a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a call to a symbol named __tcc_dmb or an inline machine call (__tcc_ax_*, __tcc_mc_*).

**Needs.**
1. op is a call with a SYMREF src1
2. name taken from the symbol's real name
3. a user symbol named like an inline helper is not meant to be one

**Checked by.**
1. line 1575-1576.
2. NOTHING: get_tok_str(s->v) ignores asm_label, while tcc_ir_callee_is_noreturn uses it; the two disagree on the name.
3. NOTHING: any function named __tcc_ax_/__tcc_mc_ is taken as no-clobber.

**Tried.**  p1.c ran it (7 of 9 lines); a differing-asm-label program was not built.

**Open.**  Whether a user function with an asm label or such a name can reach it.

## `tcc_ir_call_saves_lr_itself`

- hash: b9f51696de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for a call to a known noreturn callee at -O1+ not -Os, so the callee keeps LR unsaved in the prologue.

**Needs.**
1. op is a call
2. callee never returns (attribute or abort/exit library name not defined here)
3. the function has no other use of LR (other calls, tail needs)

**Checked by.**
1. line 1587.
2. dce.c: tcc_ir_callee_is_noreturn (attribute, undefined library helper by name).
3. regalloc.c:387 and codegen.c:4127/4291 decide leaf-ness from the other calls.

**Tried.**  p1.c: noreturn call after local array with other calls, same results at all levels.

**Open.**  Own-defined abort() or indirect/alias cases not tried.

## `tcc_ir_get_src2`

- hash: 9b04d6361e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the src2 operand of compact instruction at index, IROP_NONE when absent or outside the pool.

**Needs.**
1. index is a valid compact instruction
2. the op has src2
3. operand_base is correct for the op

**Checked by.**
1. NOTHING: no range check of index; callers pass loop indices.
2. line 1594.
3. line 1597.

**Tried.**  out/p1.c ran 7 of 8 lines (not 1598), same.

**Open.**  Does not check q->op range.

## `tcc_ir_pools_init`

- hash: 1b2677dedd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Gives a fresh TCCIRState five zeroed pools (i64, f64, symref, ctype, IROperand) of 64 entries each, with count 0.

**Needs.**
1. Every capacity is nonzero (the growers in tccir_operand.c do `capacity *= 2`; 0 would never grow and overflow).
2. Every count is 0 and every pool is zero-filled.
3. Each capacity matches the size actually allocated.
4. A failed allocation is detected (tcc_mallocz / tcc_hot_mallocz may return NULL).
5. The pools are not live when called (no leak, no overwrite of a pool still in use).

**Checked by.**
1. tccir_operand.c:51,56,61,66,71 (IRPOOL_INIT_SIZE = 64).
2. tccir_operand.c:52,57,62,67,72 for counts; zeroing: libtcc.c tcc_mallocz memset, tcc_hot_mallocz_at memset (read, not run).
3. tccir_operand.c:53,58,63,68,73 use the same capacity field in the size.
4. NOTHING for NULL from tcc_mallocz (it goes through tcc_malloc, which presumably aborts, so the check at line 75 is dead code); the line 75 check covers only tcc_hot_mallocz, which falls back to tcc_mallocz.
5. gen/state.c:125, the only caller, runs after the state is built for a new function; tcc_ir_pools_free (state.c:234) frees the old one. Not traced in detail.

**Tried.**
- 4: nothing run (cannot force OOM).
- 5: nothing run beyond pools1.c.
- pools1.c: 150 globals, 64-bit constants and double conversions in one function, so the i64/f64/symref/IROperand pools grow past 64. Verdict same; 18 of 20 lines ran, the unrun lines are the OOM exit (77-78).

**Open.**  Weak: the function is a straight-line initializer and ran in every compile. The growth paths, the pools_free/reinit lifecycle, and the OOM path were not examined in depth. The ctype pool growth was not specifically targeted.

## `tcc_ir_pools_free`

- hash: 61d2f189b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Frees the five IR operand pools (i64, f64, symref, ctype, iroperand), sets each pointer to NULL and each count and capacity to 0.

**Needs.**
1. Every pool the IR state owns is freed (no leak): i64, f64, symref, ctype, iroperand.
2. Each pointer is released with the deallocator matching its allocator (the iroperand pool via the hot arena, the others via tcc_free).
3. No double free and no dangling pointer: pointers are NULLed and counts and capacities reset, so a later free or add sees an empty pool.
4. The pool pointer held in the state is the live block: nothing else keeps an older copy that gets freed or reused (tcc_hot_settle in pool.c replaces the block).
5. Nothing in a pool owns further heap memory (IRPoolSymref and CType hold only pointers, not owned blocks).
6. It is called once per IR state, after the last use of the pools.

**Checked by.**
1. tccir_operand.c:84-122, one block per pool; tccir.h:947-968 lists exactly these five.
2. tccir_operand.c:86,93,102,110 use tcc_free, matching tcc_mallocz/tcc_realloc at 53,58,63,68,136,152,175,216; line 118 tcc_hot_free matches tcc_hot_mallocz at 73 and tcc_hot_realloc/tcc_hot_settle in pool.c:36,104,135. tcc_hot_free falls back to tcc_free when the pointer is outside the arena (libtcc.c:758).
3. tccir_operand.c:87,95,103,111,119 NULL the pointers; lines 89-90, 97-98, 105-106, 113-114, 121-122 reset the counts and capacities.
4. pool.c:99-104 sets the pointer to NULL, then stores the settled block into ir->iroperand_pool, so one live pointer remains.
5. NOTHING beyond reading the struct definitions (I did not read IRPoolSymref's fields).
6. source/ir/gen/state.c:234 is the only caller, in the state's teardown.

**Tried.**
- Item 5: one program with 64-bit constants, doubles, calls and recursion (out/p1.c) ran 27 of 27 lines of the function and agreed at every level. This shows the path runs, not that the condition holds.

**Open.**  The code hardly ran beyond a trivial teardown: the function has no branches that depend on program content, and only one program was judged. A leak would not change the program's output, and the judge cannot see one. I did not run a sanitizer on tcc itself. I did not review the callers' ordering beyond state.c:234. I did not read the earlier local-model card.

## `tcc_ir_pool_add_i64`

- hash: 1c2f4508ee
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the pool index of a 64-bit integer constant, interning duplicates by scanning existing slots.

**Needs.**
1. The pool array is allocated and either count < capacity, or realloc succeeds.
2. Pooled slots are never mutated after interning (so index equality implies value equality for CSE).

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. r1_5, r1_7, r2_4, r2_5, r2_6 exercised the add path (7 of 12 lines) but never reached capacity 64; the realloc/OOM branch (135-140) was not taken. r1_6, r2_6 also exercised interning (line 132 was not reached in some runs, meaning no duplicate was found; in r2_6 interning was exercised with duplicate lookup).
2. No program caused a pass to mutate a pooled i64 slot after interning.

**Open.** The interning scan (line 130-132) and the growth path (133-142) were never fully exercised together. Whether any optimizer pass mutates pool slots in practice is unknown.

## `tcc_ir_pool_add_f64`

- hash: e8f92885ca
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Appends a 64-bit float bit pattern to the F64 pool and returns its index (no interning).

**Needs.**
1. The pool array is allocated and either count < capacity, or realloc succeeds.

**Checked by.**
1. NOTHING.

**Tried.**
1. r1_5, r2_4, r2_5 exercised the append path (4 of 9 lines) but never reached capacity 64; the realloc/OOM branch (151-156) was not taken.

**Open.** The growth path was never exercised.

## `tcc_ir_pool_add_symref`

- hash: a046b0be86
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Appends a symbol reference (symbol, addend, flags) to the symref pool and returns its index, optionally canonicalizing the symbol through a hook.

**Needs.**
1. The pool array is allocated and either count < capacity, or realloc succeeds.
2. If tcc_ir_sym_canonicalizer is non-NULL, it returns a valid canonical symbol for the given sym.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. r1_1, r1_3, r1_4, r1_5, r1_6, r1_7, r2_2, r2_3, r2_4, r2_5, r2_6 exercised the append path (9 of 14 lines) but never reached capacity 64; the realloc/OOM branch (174-179) was not taken.
2. No program exercised the canonicalizer hook path (line 170-171 was not reached in any run, meaning the hook was NULL).

**Open.** The canonicalizer hook was never non-NULL in any test. Whether it handles alias, weak, or block-scope-extern identity is unknown.

## `tcc_ir_pool_get_i64_ptr`

- hash: bbb9c1d743
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the i64 pool entry at the given index, or NULL if out of bounds.

**Needs.**
1. The pool was initialized by tcc_ir_pools_init (pool_i64 is non-NULL and pool_i64_count is valid).

**Checked by.**
1. `source/ir/gen/state.c: tcc_ir_state_init` (calls tcc_ir_pools_init before any pool use).

**Tried.**
1. r1_5, r1_6, r1_7, r2_4, r2_5, r2_6 exercised the in-bounds path (3 of 4 lines); the NULL return (line 193) was never reached because no out-of-bounds index was supplied.

**Open.** The out-of-bounds guard was never exercised.

## `tcc_ir_pool_get_f64_ptr`

- hash: f1040c8ee6
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the f64 pool entry at the given index, or NULL if out of bounds.

**Needs.**
1. The pool was initialized by tcc_ir_pools_init.

**Checked by.**
1. `source/ir/gen/state.c: tcc_ir_state_init`.

**Tried.**
1. r1_5, r2_4, r2_5 exercised the in-bounds path (3 of 4 lines); the NULL return (line 200) was never reached.

**Open.** The out-of-bounds guard was never exercised.

## `tcc_ir_pool_get_symref_ptr`

- hash: 5970527327
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the symref pool entry at the given index, or NULL if out of bounds.

**Needs.**
1. The pool was initialized by tcc_ir_pools_init.

**Checked by.**
1. `source/ir/gen/state.c: tcc_ir_state_init`.

**Tried.**
1. r1_1, r1_3, r1_4, r1_5, r1_6, r1_7, r2_2, r2_3, r2_4, r2_5, r2_6 exercised the in-bounds path (3 of 4 lines); the NULL return (line 207) was never reached.

**Open.** The out-of-bounds guard was never exercised.

## `tcc_ir_pool_add_ctype`

- hash: 2df322577e
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Copies a CType struct into the ctype pool and returns its index.

**Needs.**
1. The pool array is allocated and either count < capacity, or realloc succeeds.

**Checked by.**
1. NOTHING.

**Tried.**
1. r1_1, r1_3, r1_5, r1_6, r1_7, r2_3, r2_4, r2_5 exercised the append path (4 of 9 lines) but never reached capacity 64; the realloc/OOM branch (215-220) was not taken.

**Open.** The growth path was never exercised.

## `tcc_ir_pool_get_ctype_ptr`

- hash: 404da717bb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the ctype pool entry at the given index, or NULL if out of bounds.

**Needs.**
1. The pool was initialized by tcc_ir_pools_init.

**Checked by.**
1. `source/ir/gen/state.c: tcc_ir_state_init`.

**Tried.**
1. r1_5, r1_6, r2_3, r2_4, r2_5 exercised the in-bounds path (3 of 4 lines); the NULL return (line 230) was never reached.

**Open.** The out-of-bounds guard was never exercised.

## `irop_get_sym`

- hash: 0007d1ad8b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the symbol from a symref-tagged IROperand using the global tcc_state->ir.

**Needs.**
1. tcc_state->ir is non-NULL and the operand has tag IROP_TAG_SYMREF with a valid pool index.

**Checked by.**
1. NOTHING.

**Tried.**
1. No program reached irop_get_sym. All programs that exercised symbol references used the internal irop_get_sym_ex path or irop_sym_as_address directly.

**Open.** The public wrapper was never exercised. Whether it is called from backend codegen paths (trampoline initialization) is unknown.

## `irop_get_ctype`

- hash: 4dbea30956
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the CType for a struct-typed IROperand from the pool, or NULL for non-struct operands.

**Needs.**
1. tcc_state->ir is initialized and op.u.s.ctype_idx names a valid pool entry.

**Checked by.**
1. NOTHING.

**Tried.**
1. r1_5, r2_3, r2_4, r2_5 exercised the struct path (3 of 4 lines, line 244 not reached meaning all calls had struct btype). The pool lookup ran and returned a valid CType in each case (programs produced same output).

**Open.** The non-struct early return (line 244) was never exercised. Whether a truncated 16-bit ctype_idx could name a wrong pool entry is untested.

## `vt_btype_to_irop_btype`

- hash: 0445dba17d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Maps the 4-bit VT_BTYPE of a stack value to the 3-bit IROP_BTYPE stored in the operand (storage width/class only; signedness is not encoded).

**Needs.**
1. Every VT_BTYPE a front end can hand over maps to a class of the right width: bool/byte 8, short/half/bf16 16, int/ptr 32, llong 64, float 32, double/ldouble 64 (ARM), struct, func.
2. Signedness is not lost: BOOL/BYTE/SHORT/HALF/BF16 share a class with the signed and unsigned variants, so the caller must set is_unsigned separately (half/bf16 must zero-extend).
3. VT_PTR is 32-bit on ARM (default) and 64-bit under PTR_SIZE==8.
4. VT_QLONG / VT_QFLOAT (13, 14) never reach it on ARM; elsewhere they would fall to INT32 and lose width.
5. VT_LDOUBLE collapsed to FLOAT64 is only right where long double is 8 bytes (the 16-byte image is carried by op.ldbl).
6. The result fits the 3-bit field.

**Checked by.**
1. tccir_operand.c lines 260-283 (explicit cases).
2. irop_copy_svalue_info (caller, line ~404 and following); not examined in depth.
3. lines 284-287.
4. NOTHING (default at 288-290 sends them to INT32; on ARM they are never produced).
5. NOTHING here; ldbl flag set by the caller (the earlier card's struct-ldouble-size-wrong-at-o0 (closed 2026-12-10 as not a bug: long double is 8 bytes on ARM, arm-none-eabi-gcc also gives 16 16; the x86_64 hosts' 32 32 was no control)).
6. All returned constants are 0..7 (tccir_operand.h:88-95).

**Tried.**
- 4: no program; unreachable on ARM, x86_64 mode not tried.
- 5: out/a1.c (long double store/load, same), only the ARM 8-byte case.
- Also run, all "same": out/a1.c bool/char/short loads mixed signs, out/a2.c uint64/int64/double/float/uint8/int16 arithmetic, out/a3.c _Float16/__bf16 round trips, out/a4.c struct with mixed members and function pointer call. a1 14/22 lines, a2 16/22, a3 16/22, a4 18/22.

**Open.**  Lines 265 (VT_HALF label), 280-281 variously unreached by some programs but every case but 285-287 ran across the batch. The PTR_SIZE==8 path and x86_64-tcc were not run. The signedness handling in irop_copy_svalue_info was not reviewed. Weak: a 22-line table, no new bug found.

## `irop_btype_to_vt_btype`

- hash: 208616e6d2
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Maps a compressed IROP_BTYPE code back to the corresponding VT_BTYPE integer.

**Needs.**
1. The input is a valid IROP_BTYPE code produced by vt_btype_to_irop_btype.

**Checked by.**
1. `source/ir/tccir_operand.c: iroperand_to_svalue` (L780 extracts btype from a valid IROperand).

**Tried.**
1. No program reached irop_btype_to_vt_btype. It is called from iroperand_to_svalue and from longlong.c, but no program exercised those paths.

**Open.** Never exercised. The round-trip correctness of the type mapping is unverified.

## `irop_copy_svalue_info`

- hash: 47ccc5ac70
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Copies the unsigned flag and long-double encoding from an SValue's type into an IROperand.

**Needs.**
1. The SValue's type.t is a valid CType type field.
2. The IROperand's is_const, is_sym, and is_param must not be overwritten (they are set separately by irop_make_* functions).

**Checked by.**
1. `source/ir/tccir_operand.c: svalue_to_iroperand` (passes a frontend SValue).
2. L324-331 (the function only writes is_unsigned and ldbl; it does not touch is_const/is_sym/is_param).

**Tried.**
1. The VT_BOOL path (line 327) and the VT_HALF/VT_BF16 path (line 331) were never exercised by any program. The VT_UNSIGNED path and the LDOUBLE path (line 333) were exercised in some programs.

**Open.** The _Bool and half/bf16 forced-unsigned paths were never tested. Whether the LDOUBLE encoding is correct on the ARM Thumb-2 target (where LDOUBLE_SIZE may differ) is not verified.

## `ctype_has_volatile_member`

- hash: 4c57f7c2dc
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns 1 if the type contains a volatile member at any nesting depth up to 8, 0 otherwise.

**Needs.**
1. No volatile member exists at nesting depth > 8 (otherwise the function returns 0, incorrectly reporting non-volatile).
2. Array element types have a valid ref pointer (otherwise the function returns 0, potentially missing a volatile element type).

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. r1_3, r1_5, r1_6, r1_7, r2_3, r2_4, r2_5, r2_6 exercised partial recursion (9-10 of 13 lines). The depth > 8 give-up (line 353) was never reached. The array path (line 357) was never reached. The recursive member call (line 362) was not reached in some runs.
2. No program exercised an array type with a NULL ref in the volatile check.

**Open.** The depth-8 limit is a known correctness gap: a struct with a volatile member at depth 9 would be reported non-volatile. The array-with-NULL-ref path was never exercised.

## `svalue_access_is_aggregate_volatile`

- hash: fe484b125a
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns 1 if the SValue names a struct or array symbol containing a volatile member, 0 otherwise.

**Needs.**
1. ctype_has_volatile_member correctly reports volatile members for the given type (see above).

**Checked by.**
1. NOTHING.

**Tried.**
1. r1_1, r1_3, r1_4, r1_5, r1_6, r1_7, r2_2, r2_3, r2_4, r2_5, r2_6 exercised the function. In some runs the non-aggregate early return (line 371) was exercised; in others the recursive call to ctype_has_volatile_member (line 372) was exercised. The combination of a deeply-nested volatile member reached through an aggregate SValue was never produced because the frontend lowered large struct copies to memcpy calls.

**Open.** The aggregate-volatile detection was never exercised for a small aggregate whose lowering preserves the aggregate symbol. The interaction with global_init_prop or load CSE is unverified.

## `irop_sym_as_address`

- hash: 82e61fcb02
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the symbol an operand names as an address, substituting the AAPCS adapter for internal functions that return in a register pair, except for the direct call being placed.

**Needs.**
1. tcc_state->regpair_direct_call correctly identifies the direct call being placed (so the exception at L381 fires only for that call).
2. gfunc_regpair_address_sym returns the correct adapter symbol for indirect references.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. All 5 lines ran in every program that reached this function (r1_1, r1_3, r1_4, r1_5, r1_6, r1_7, r2_2, r2_3, r2_4, r2_5, r2_6). The direct-call exception (L381) and the adapter path (L383) were both exercised. No program produced an observable wrong address.

**Open.** Whether the regpair_direct_call state is correctly maintained across all call-lowering paths is not verified. The interaction with function pointers and vtables is untested.

## `irop_compare_svalue`

- hash: 0669d18167
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Reconstructs an SValue from an IROperand and compares critical fields, reporting mismatches to stderr.

**Needs.**
1. iroperand_to_svalue produces a faithful reconstruction (see its own conditions).

**Checked by.**
1. NOTHING.

**Tried.**
1. No program reached irop_compare_svalue.

**Open.** Never exercised. This is a debug/diagnostic function; its correctness depends on iroperand_to_svalue which was also never exercised.

## `irop_type_size`

- hash: 9cacb99ebf
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the byte size of the type encoded in an IROperand.

**Needs.**
1. For struct operands, the ctype pool entry at op.u.s.ctype_idx is valid and type_size returns the correct size.
2. For long double operands, irop_is_ldouble and irop_is_true_complex correctly identify the encoding.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. No program reached irop_type_size.

**Open.** Never exercised. The earlier struct-ldouble-size-wrong-at-o0 (closed 2026-12-10 as not a bug: long double is 8 bytes on ARM, arm-none-eabi-gcc also gives 16 16; the x86_64 hosts' 32 32 was no control).

## `irop_type_size_align`

- hash: 2c67cdbe6d
- status: draft
- report: byval-stack-struct-ldrd-packed-source.md, hfa-packed-member-arg-vldr-unaligned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the byte size of an operand's type and writes its alignment to *align_out: fixed for scalar btypes, 16/32 for x87 long double, type_size of the pooled CType for structs, 0 (align 4) otherwise.

**Needs.**
1. For a scalar btype the size/alignment equals that of the C type (INT32 covers void/int/ptr; FLOAT64 also covers long double on ARM; INT64 pointer case).
2. The ldbl flag is set only for a really 16-byte long double image.
3. For a struct, ctype_idx names the right CType in the pool (index fits the field, pool not reallocated).
4. The alignment returned is what the caller needs: callers use it as alignment of the source address of the access.
5. A complex operand (is_complex, btype FLOAT32/FLOAT64) gets the size of the whole value, not of one half.
6. Btypes FUNC and the unknown return 0 and callers cope with size 0.

**Checked by.**
1. 1077-1098 (switch; lines never ran in my programs, only the struct path ran)
2. NOTHING (line 1068 trusts op.ldbl; struct-ldouble-size-wrong-at-o0 (closed 2026-12-10 as not a bug: long double is 8 bytes on ARM, arm-none-eabi-gcc also gives 16 16; the x86_64 hosts' 32 32 was no control))
3. 1102 range check only (line 227-230 tcc_ir_pool_get_ctype_ptr); NOTHING for the 16-bit field (report struct-operand-pool-index-16bit.md)
4. NOTHING: line 1105 gives the type's alignment, not the access's; callers that pick LDRD/VLDR from it fault on a packed member: place_stack_arg_struct (open report byval-stack-struct-ldrd-packed-source.md) and emit_vfp_composite_arg arm-thumb-call.c:1668-1676 (hfa-packed-member-arg-vldr-unaligned.md)
5. NOTHING: line 1086-1092 returns 4/8 for is_complex operands (callers seen only pass STRUCT, arm-thumb-callsite.c:236 guards by btype; not exercised)
6. 1117 returns 0; callers: struct_arg_split.c:197 rejects other sizes

**Tried.**
- out/a1,a2,a3,c1,d2,d3: struct argument from a member of a packed struct, in registers/stack: tcc -O0 faults (o0), hosts fine. The fault is the LDRD of the stack part (disassembly of run: `ldrd lr, r2, [r4]`; the register part uses LDR): known bug byval-stack-struct-ldrd-packed-source.md
- out/e1.c (verifier, hard float): float HFA argument from a packed member: VLDR from an odd address faults at every level (o0): hfa-packed-member-arg-vldr-unaligned.md
- out/b1,b2,b3,c2,c3,d1: same shapes with aligned source or packed S itself: same
- not tried: aligned(16) struct arg beyond a3 (a3 fails on the packed part so it says nothing), ldouble, complex

**Open.**  Only the struct path ran (11 of 40 lines). Scalar and long-double branches, the complex operand case, the pool-index and ldouble reports were not run by me. The old card's struct-ldouble-size-wrong-at-o0 (closed 2026-12-10 as not a bug: long double is 8 bytes on ARM, arm-none-eabi-gcc also gives 16 16; the x86_64 hosts' 32 32 was no control).

## `is_plausible_sym_ptr`

- hash: d81b46f467
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns 1 if a pointer looks like a plausible Sym address (non-NULL, aligned, in user-space range), 0 otherwise.

**Needs.**
1. The pointer alignment check (L1134) correctly rejects misaligned garbage.
2. The high-address check (L1140, `>= 1ULL << 47`) correctly rejects garbage without rejecting valid user-space pointers on the target.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. r1_5, r2_3, r2_4, r2_5, r2_6 exercised 7 of 9 lines. The alignment rejection (line 1135) and the high-address rejection (line 1141) were never reached; all pointers tested were plausible.

**Open.** The rejection paths were never exercised. Whether `1ULL << 47` is the correct threshold for the ARM Thumb-2 target (which may have a different address space) is unknown.

## `ctype_aapcs_alignment`

- hash: 84e4aacddb
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the AAPCS member alignment for a CType by delegating to compute_aapcs_member_alignment.

**Needs.**
1. compute_aapcs_member_alignment returns the correct alignment (see its own conditions).

**Checked by.**
1. NOTHING.

**Tried.**
1. Both lines (2 of 2) ran in r1_5, r2_3, r2_4, r2_5, r2_6. The delegation always succeeded and produced results consistent with program output.

**Open.** Nothing.

## `compute_aapcs_member_alignment`

- hash: f513566f87
- status: draft
- report: aapcs-member-alignment-ignores-nested-type-align-and-bitfield.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the AAPCS parameter-passing alignment of a type: scalar alignment, or for a struct/union the max over its members (recursively, packed -> 1, member `aligned` counted), ignoring `aligned` on the struct itself.

**Needs.**
1. A member whose type carries `aligned(N)` (typedef or nested struct type) counts N, as gcc's field alignment does.
2. A bitfield of type `long long` counts the alignment of its declared type (8).
3. Packed struct/member reduces the alignment to 1; a member `aligned` raises it again.
4. Arrays of structs/scalars use the element alignment.
5. Nested structs contribute their own recursive natural alignment.
6. A spilled/garbage member list does not crash (sym_first, plausible-pointer test).
7. Same result as compute_aapcs_natural_alignment (va_arg side) so caller and callee agree.

**Checked by.**
1. NOTHING
2. NOTHING
3. tccir_operand.c 1195-1200
4. tccir_operand.c 1191 (type_size on array)
5. tccir_operand.c 1177-1180
6. tccir_operand.c 1165, 1168, 1173, 1176
7. NOTHING (two copies; they share the same defects, so they agree)

**Tried.**
1. out/aapcs_typedef_aligned_member.c: o0 (wrong registers, confirmed against gcc objdump). out/aapcs_nested_aligned.c: o0, but its `// expect: 77` is wrong (sizeof 16: gcc passes s in r2, r3, [sp], [sp+4] and b at [sp+8]); out/aapcs_nested_aligned_sp8.c (verifier, callee reads [sp, #8]): o0, wrong at every level.
2. out/aapcs_bitfield_ll.c: o0.
4. t/b.c f4 (array of aligned typedef): tcc matches gcc.

**Open.**  Only the argument-register shape was checked with a stack-reading asm callee; packed+aligned combinations, unions, empty/zero-length members, return-value paths, and the callers (callsite.c, params.c, sra.c, struct_arg_split.c) were not examined. I did not read the earlier card.

## `irop_aapcs_alignment`

- hash: 2331fccd6c
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the AAPCS parameter-passing alignment for an IROperand (struct: walk members; scalar: use type alignment).

**Needs.**
1. For struct operands, compute_aapcs_member_alignment returns the correct alignment.
2. For scalar operands, irop_type_size_align returns the correct natural alignment.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. r1_5, r2_3, r2_4, r2_5 exercised 4 of 6 lines (the struct path). The scalar path (lines 1220-1221) was never reached.

**Open.** The scalar path was never exercised. Whether the struct path produces correct AAPCS alignment for all struct shapes on ARM Thumb-2 is not verified.

## `ir_op_slot_count`

- hash: 4a51004b5f
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns the number of operand slots used by an IR operation by summing its config bits.

**Needs.**
1. The irop_config table entry for the given op is correctly initialized.

**Checked by.**
1. NOTHING.

**Tried.**
1. Both lines (2 of 2) ran in every program that reached this function. Results were consistent with program output.

**Open.** Nothing.

## `ir_op_dest_ptr`

- hash: b1f88b2122
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the destination operand of a compact IR quad, or a static "none" operand if the op has no destination.

**Needs.**
1. The IROP_CFG bits for q->op correctly indicate whether the op has a destination.
2. q->operand_base is a valid index into the iroperand pool.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. No program reached ir_op_dest_ptr.

**Open.** Never exercised.

## `ir_op_src1_ptr`

- hash: 3a4222985b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the first source operand of a compact IR quad, or a static "none" operand if the op has no src1.

**Needs.**
1. The IROP_CFG bits correctly indicate whether the op has a src1.
2. q->operand_base + (cfg & 1) is a valid pool index.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. No program reached ir_op_src1_ptr.

**Open.** Never exercised.

## `ir_op_src2_ptr`

- hash: 9a47624846
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the second source operand of a compact IR quad, or a static "none" operand if the op has no src2.

**Needs.**
1. The IROP_CFG bits correctly indicate whether the op has a src2.
2. q->operand_base + (cfg & 1) + ((cfg >> 1) & 1) is a valid pool index.

**Checked by.**
1. NOTHING.
2. NOTHING.

**Tried.**
1. No program reached ir_op_src2_ptr.

**Open.** Never exercised.

## `tcc_ir_op_dest_ref`

- hash: ea1e161ed9
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-10
- kind: fact

**Says.** Returns a pointer to the destination operand of a compact IR quad (public wrapper for ir_op_dest_ptr).

**Needs.**
1. ir_op_dest_ptr returns a valid pointer (see its conditions).

**Checked by.**
1. NOTHING.

**Tried.**
1. No program reached tcc_ir_op_dest_ref.

**Open.** Never exercised.

## `irop_get_stack_offset`

- hash: 8c35d24db5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the STACKOFF slot offset: aux_data (signed 16-bit) for STRUCT operands, u.imm32 otherwise.

**Needs.**
1. The operand is STACKOFF (the function does not check the tag).
2. A STRUCT operand's offset was stored in aux_data and fits int16.

**Checked by.**
1. NOTHING in the function; callers (arm-thumb-call.c) test the tag first.
2. tccir_operand.c:691-692 (tcc_error when out of range at encode); frame.c:3286 rewrites with (int16_t) cast.

**Tried.**  Getter; judge programs u1.c, m2.c ran all 4 lines, same.

**Open.**  frame.c:3286 narrows off+delta to int16; frame.c:3283-3285 checks only the lower bound (-32768), the upper bound is not checked (not exercised).

## `irop_retype_scalar`

- hash: 835e71d28d
- status: draft
- report: struct-operand-pool-index-16bit.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: deciding

**Says.**  Changes an operand's btype to a scalar one, moving the payload from the STRUCT split encoding (u.s.aux_data) into the full-width u field.

**Needs.**
1. For STACKOFF/IMM32 the payload is the signed aux_data, sign-extended.
2. For SYMREF/I64 the payload is an unsigned index, zero-extended.
3. For other tags (VREG) the payload is 0.
4. Non-STRUCT source or STRUCT target: only btype changes.
5. The 16-bit aux_data held the true payload when the struct operand was built.

**Checked by.**
1. line 2122 (int32_t of int16_t).
2. line 2124 (uint16_t cast).
3. line 2126.
4. line 2115-2118.
5. NOTHING here; the encoder (tccir_operand.c:711-721) casts IMM32 and I64 index to int16 without a range check (the I64/SYMREF index case is the open report struct-operand-pool-index-16bit.md).

**Tried.**  Program m2.c (memcpy narrowing of struct stack slots, mem_inline): lines 2120-2122 ran, same. u1.c (union casts of constants 1234567, -70000): did not reach it, same.

**Open.**  A struct-typed IMM32 operand with value outside int16 (encoder line 714) is truncated silently; I could not build a program that makes such an operand (union cast of a constant folded away before it). Other tags (F32, F64 etc.) fall to the 'pure vreg' branch and lose their payload; not reachable from mem_inline callers as seen.

## `irop_get_imm32`

- hash: ad50696c2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns u.imm32 (on LP64 hosts an I64 operand is read from the pool, truncated to 32 bits).

**Needs.**
1. Operand is not STRUCT-encoded (comment in header).
2. On LP64 the pool index is valid (checked by tcc_ir_pool_get_i64_ptr).

**Checked by.**
1. NOTHING in the function; callers use it on IMM32 operands (arm-thumb-call.c:2504 checks the tag).
2. tccir_operand.c:192.

**Tried.**  Getter; the PTR_SIZE==8 branch is host-only, not run on ARM. u1.c, m2.c: same.

**Open.**  Nothing.

## `irop_op_is_lval_w`

- hash: 6a3b713476
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the lvalue bit of a raw first word, 0 when the tag is NONE.

**Needs.**
1. w is the raw first word of an operand (bitfield layout identical in the 9th-byte variant).

**Checked by.**
1. Caller irop_op_is_lval passes op.vr.

**Tried.**  Predicate over bit layout; ran 4/5 lines, same.

**Open.**  Nothing.
