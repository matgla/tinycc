# source/backend/arch/arm/thumb/arm-thumb-alu.c

## `thumb_emit_shift64_mop`

- hash: b3b2766916
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  Emits Thumb-2 code for a 64-bit SHL/SHR/SAR by a constant (non-immediate counts are forwarded to thumb_emit_shift64_reg_mop), writing a register pair or a scratch pair stored back to the destination, honouring skip_lo/skip_hi and a proved-zero source high word.

**Needs.**
1. The constant count is below 64 (sh >= 64 arms are only a safety net).
2. src_hi is a loaded register whenever a path reads it (SAR >= 64, sh < 32 and 32 <= sh < 64 right shifts, sh 1 ADDS/ADC), including when hi_needed gates the load.
3. When s1_hi_zero, the zero_half64 claim holds, and the arms here match zero_half64's zh_use_ignores_half rules.
4. Destination halves aliasing source halves are written in an order that still reads each source before it is clobbered (fast sh<32 arms, fallback with tmp, sh==32, 32<sh<64 SAR).
5. The ADDS/ADC fast path (sh==1 left) runs only when no earlier flags are live and dst_lo != src_hi.
6. Scratch pair for a non-register destination does not clash with source registers in a way the alias ordering cannot handle (allocated before src1 is excluded).
7. skip_lo/skip_hi only suppress writes of a genuinely dead half; arms that ignore the flag write a register that is dead anyway.
8. SAR of a non-64-bit src1 uses the sign of src_lo (src1 really signed 32-bit).
9. Deref'd source (pointer, PARAM_STACK, CHAIN_REL) is resolved to halves correctly before splitting.

**Checked by.**
1. NOTHING in this function; C semantics make sh >= 64 undefined and the IR does not combine shifts (checked: (x>>40)>>30 stays two SARs).
2. 1081-1090 (hi_needed table, SAR >= 64 exception), 1098-1118.
3. NOTHING here: delegated to zero_half64.c (comment 1007-1010, 235-239).
4. 1146 (lo_first), 1203/1214 (fast-path guards), 1232/1259 (fallback order), 1317, 1171 (dst_lo != src_hi).
5. 1172 (codegen_flags_live) and 1171.
6. NOTHING (dst pair chosen at 1048-1051 before src1 regs are excluded at 1059).
7. 1133-1168, 1209, 1235, 1246, 1287, 1312, 1321, 1331, 1346, 1362: some arms ignore the skip flags (e.g. 1205-1221, 1285, 1293, 1324-1330, 1355-1358) -- safe only if skipped halves are really dead.
8. NOTHING (the is_64bit=false arms 1109-1117 never ran).
9. 1068 mach_resolve_deref_64 / mach_op_64_names_memory.

**Tried.**
- 6: spilled-destination programs (p5.c: pointer stores, stack-param and loop shapes, high pressure) -- same at all levels.
- 8: int32/uint32 widened sources shifted right and left (p2.c, p4.c) -- same, but lines 1109-1117 did not run.
- 5: compares, selects, conditional 64-bit shifts by 1/3/32/40 (p3.c, p6.c) -- same.
- 4: random chains of shifts with live aliasing (p7.c), in-place loops (p5.c) -- same; the right-shift fallback (1257-1275) and the sh==32 arms never ran under the judge.
- 2/3/9: p1.c (all counts, 7 values), p5.c deref/stack params -- same.

**Open.**  Weak: the aliasing fallbacks 1224-1278, left-fallback default order, the zero-high arms for sh==0 / SHR>=32 (1133-1137, 1165-1168), the non-64-bit source arms (1109-1117), the sh>=64 arms and the SAR sh==32 case rarely or never ran; dst_lo==src_hi && dst_hi==src_lo pair swap was not constructed. Lines 1002-1003 (register count) belong to thumb_emit_shift64_reg_mop, not reviewed. No miscompile found.

## `tcc_gen_machine_mul_const_add_fused_mop`

- hash: 50a7442f62
- status: draft
- report: mul-const-add-fuse-both-addends-mul-result.md
- by: Claude Sonnet 5.5 (medium), 2026-12-04
- kind: fact

**Says.**  Emits `dest = base + var*C` as one to three shifted-add instructions when C is 2^n, (2^a+1)*2^b or (2^a-1)*2^b, and returns 1; otherwise emits nothing and returns 0.

**Needs.**
1. The caller gives it a MUL and the next ADD whose operand is the MUL result, and nothing else reads the MUL result (the helper leaves only the partial product in mul_dest).
2. The ADD's other operand (add_base) is a different value from the MUL result.
3. C is a positive constant that fits 32-bit arithmetic (shift counts 1..31, no wrap issue); the product is taken mod 2^32.
4. dest, base, var and tmp registers do not clobber one another before they are read (dest written last; tmp differs from var, base, dest).
5. Neither operand is 64-bit, and none needs a dereference.
6. The ADD has no barrel-shift annotation and is not a jump target; no real instruction lies between MUL and ADD.
7. The ADD's flags are not wanted (flags_safe used, th_add_reg encoded with fl).
8. Spilled/non-register operands are loaded and the result written back (mach_ensure_in_reg, mach_writeback_dest).

**Checked by.**
1. codegen.c: MUL case, `ir_codegen_vreg_used_elsewhere` (line ~5297) — but it only counts references outside the MUL and the ADD, so it is wrong for 2 (see below).
2. NOTHING (bug found: mul-const-add-fuse-both-addends-mul-result.md; `t=x*12; t+t` gives 15x instead of 24x).
3. arm-thumb-alu.c: 2420 (`mul_const <= 0`), 2433-2489 (ranges of n, a, b); product in 32 bits is correct modulo 2^32.
4. arm-thumb-alu.c: 2500-2505 (excl masks), 2518-2520 and 2532-2534 (tmp excludes var).
5. codegen.c: `!a.src1.is_64bit && !a.dest.is_64bit`, `!b.src1.is_64bit && !b.src2.is_64bit`, `!needs_deref`, kind == MACH_OP_REG.
6. codegen.c: `ir_codegen_next_nonnop_no_label`, `!is_jump_target`, `!tcc_ir_barrel_shift_at`.
7. arm-thumb-alu.c: 2495 (flags_safe).
8. arm-thumb-alu.c: 2502, 2505 (mach_ensure_in_reg), 2550 (mach_writeback_dest).

**Tried.**
- Condition 2: hit, reported (out/b1.c, out/a1.c).
- Conditions 3, 4, 8 (same, not NOTHING): out/d1-d4, e1-e3 with TCC_DISABLE_PASS=ssa:target_gens (otherwise MLA takes every ordinary case and the function does not run): constants 12, 28, 24, 56, 6, 7, 14, 40, 0x7FFFFFF8, 0xFFFFFFF8, 0x80000000; loops, branches, calls (register pressure), operands that are x, y or aliases of the destination: all agree.

**Open.**
- Without disabling ssa:target_gens (the normal build) the function runs only when the MUL result is used twice or not in SSA form, so most of the code is reached only with that pass off.
- FUSE_POW2 (lines 2509-2513) never ran: power-of-two multiplications become shifts before codegen; not exercised.
- Constants above 2^31 as int64 immediates (a negative 32-bit unsigned constant such as 0xFFFFFFF8u) ran only via unsigned programs; signed int immediates are sign-extended and rejected by line 2420.
- Register pressure beyond e1 (spilled add_dest, scratch exhaustion) is only lightly attacked.

## `thumb_try_mul_by_const_mop`

- hash: dc62ce18b0
- status: draft
- report: mul-const-takes-deref-constant-address-for-multiplier.md, mul-const-int64-max-hangs-compiler.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Emits a 32-bit MUL by a positive constant of a handled shape as shifts/add/sub and returns 1, else returns 0.

**Needs.**
1. The immediate operand is a value, not a read of a constant address.
2. The operation is 32-bit.
3. Each accepted shape, with its shift counts, equals c modulo 2^32, and the counts are encodable (1..31).
4. Forming c+1 does not overflow.
5. The first LSL of the 2^n-1 shapes does not destroy the variable before the SUB.
6. Loading the variable, or taking a scratch for dest, does not clobber the other, or the pointer register of a `needs_deref` dest or variable.
7. Flags that a later instruction reads survive.
8. A narrow or memory variable is loaded with its own width and signedness.
9. A narrow or memory dest is written with its own width.

**Checked by.**
1. NOTHING (2180-2193 test the kind only): bug.
2. 2561 (caller).
3. 2232, 2251, 2271, 2289/2300, 2320/2331.
4. NOTHING (2262): open report.
5. 2372, 2390.
6. Partly: 2346-2347 keep the variable's load off dest_reg. NOTHING for the pointer registers: 2345 passes excl 0, and no `mach_reg_excl(dest)` or of var_op.
7. 2348.
8. `arm-thumb-gen.c: mach_ensure_in_reg` (its memory cases pass `op->btype` and `is_unsigned` to the load, or call `mach_load_slot`); no line of this function tests it.
9. NOTHING for symbol and pointer dests: `mach_writeback_dest` (called at 2402) uses `store_word_to_base` there; only its spill and frame cases go by width. Not shown that a MUL ever has such a narrow dest.

**Tried.**
- 1: out/inlhit.c, out/inlvol.c: `hit` (-O1/-O2/-Os print 0, expected 1).
- 1: out/abs.c and out/absv.c, judge `o0` (prints 0, expected 1; re-run at -O0 and -O1: both 0); disassembly at -O0/1/2/s shows `lsls #29` and no load, also volatile. Same bug as the -O1 hits, reached at -O0 because the cast is in the expression: docs/bugs/thumb-mul-by-const-mop-multiplies-by-deref-address.md (its Reproducer already names abs.c).
- 1: pointer variable, inline function, struct member, indexed, `*=` forms (abs2, inl, off, idx, cmpd): optimised code loads first, correct in disassembly.
- 3: out/consts.c, boundary constants up to 0xffffffff: same.
- 6: out/press.c, many live values, stores of products through pointers and to globals: same (attacked, not guarded; not confirmed that any MUL had a `needs_deref` dest).
- 7: out/narrow.c, compare in a loop: same (not confirmed that flags were live across a MUL).
- 8: out/narrow.c, char/short/bitfield sources: same.
- 9: out/narrow.c, out/ndest.c, narrow stores to globals, through pointers and to parameters: same.

**Open.**
- Lines not run by the judged batches: 2185-2188 (constant in src1), 2225-2235 and 2353-2355 (power of 2).
- 6 on a `needs_deref` dest under full register pressure is unproven either way.
- The fused MUL+ADD path was not checked for condition 1.

## `tcc_gen_machine_assign_mop_ex`

- hash: 5b0da8bb43
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Emits Thumb code for `dest = src` (ASSIGN/ZEXT): 64-bit copies, zero-widening, truncation, VFP moves and 32-bit loads/stores, skipping dest halves marked dead in `zh`.

**Needs.**

1. A 64-bit PARAM_STACK / CHAIN_REL operand with needs_deref names the value, not a pointer to it.
2. In a 64-bit load through a pointer, neither load destroys the address before the other has used it.
3. The address scratch is not one of the destination registers.
4. In a per-half pair copy, writing dest.lo (first) does not destroy src.hi.
5. A 64-bit src of kind SYMBOL / FRAME_ADDR without needs_deref never arrives (adding 4 would change an address value, not select a high word).
6. A 32-bit source widened into a 64-bit dest is meant to be zero-extended.
7. A half skipped because of `zh` is read by nobody (and is not part of a volatile or memory-resident object).
8. Truncation reads the low word (little endian) and writes at the dest's width.
9. Skipping a same-slot copy leaves memory as it was and drops no volatile access.
10. A 32-bit dest written through a pointer or symbol is a word: mach_writeback_dest stores 4 bytes there whatever the btype.
11. A narrow source is extended according to its own btype and signedness.
12. The emitted instructions do not clobber flags that a later reader needs.

**Checked by.**

1. 3318 (and 199-201)
2. 3357-3367
3. 3345
4. NOTHING here. `regalloc_scan.c` gives pairs with r0 < r1 and, at a boundary, reuses only the exact pair (comment at about 2183-2204); I did not prove this for every pair path or for the post-passes.
5. NOTHING
6. NOTHING here (sign extension is assumed explicit in the IR)
7. `zero_half64.c: tcc_ir_opt_zero_half64` (is_lval dest, volatile / addrtaken locals excluded)
8. 3418-3420
9. 3454-3456; `codegen.c` 5034 turns the skip off in functions with a volatile access
10. NOTHING
11. 3493, 3501, 3509, 3543, 3560; `mach_load_slot`
12. 3570 `flags_safe()` for the fallback MOV; the other emitters were not checked

**Tried.**

- 4: 64-bit rotations, swaps and phi cycles in loops, 8 live u64 values, stack and odd-position parameters (a.c, d.c, h.c): same.
- 5: `(u64)(uintptr_t)&global` and `&local` (b.c): same.
- 6: signed int / char / short to long long through ternaries, inline functions and branches (g.c, widen in b.c): same.
- 10: narrow stores to globals and struct members via inlined pointer helpers (i.c, j.c, k.c-p.c): the only differences are the known `symref-cse-drops-unsigned` (ssa:cprop), not this function.
- 12: only incidental coverage from selects and loops; no targeted program.

**Open.**

- Never ran: 3359-3360 (address already in the low dest register), 3428-3446 (VFP; the judge builds soft-float), 3490-3493 (register deref), 3501 (absolute-address deref), 3509 (llocal double indirection), 3564-3572 (fallback, including CHAIN_REL source).
- Nested functions (CHAIN_REL) cannot be judged because the clang host rejects them. 3319 was never confirmed for CHAIN_REL.
- Condition 4 is the main residual risk: it rests entirely on a register allocator invariant.

## `thumb_emit_data_processing_mop32`

- hash: bc2f0cf4f8
- status: draft
- report: flat-deref-indexed-scaled-load-drops-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Emits Thumb-2 code for one 32-bit ADD/SUB/CMP/shift/logic/ADC op (with an optional shifted src2), using RSB, MOV, UXTB/UXTH/UBFX/BIC and ADDS-for-CMP shortcuts, and writes a non-register result back.

**Needs.**
1. A shift annotation on an immediate src2 is applied to the constant, not dropped (also for a 64-bit immediate).
2. The annotation is 1..4 / 0..31 with no right shift or rotate by 0, and src2 is a 32-bit value.
3. RSB path: gives the same result and flags as SUB, and the constant is encodable.
4. A right shift or rotate by 0 is not encoded as shift by 32 or RRX.
5. Mask shortcuts give `x & mask` and are not used when the flags of the AND are read.
6. A flag-preserving context (flags live) is not clobbered by the chosen encodings or by operand loads.
7. Loading one operand does not overwrite the register of another operand, or the pointer of a store-through destination.
8. CMP->ADDS: same NZCV for every reader; the target register is dead; not inside an IT block.
9. Alternate immediate forms (SUB for ADD, CMN for CMP, BIC for AND) keep the flags that are read.
10. A destination that is not a register is written back, at its own width.
11. A deref immediate is read through, never used as the value.
12. An op whose 32-bit result depends on a 64-bit src1's high word (SHR/SAR by 1..31) does not arrive here.

**Checked by.**
1. 1419-1436 for 32-bit; 64-bit immediate: NOTHING (barrel_shift.c checks the use operand and shift dest, not the shift source's btype).
2. barrel_shift.c: tcc_ir_barrel_shift_fusion (amount and zero tests, INT64 tests on shift dest, use and consumer); shift source btype: NOTHING.
3. 1443-1447; flags equal because RSB computes the same `imm - Rm`.
4. 1469-1472; barrel_shift.c refuses to fuse amount 0 for LSR/ASR/ROR.
5. 1493-1501 and 50-76 (flags SET excluded).
6. flags_safe() passed by the caller for the encodings; operand loads (tcc_machine_load_constant) not read: NOTHING seen here.
7. Sources: 1535-1541. Destination scratch against a deref destination's pointer or a source register: NOTHING (1449, 1474, 1503, 1526 pass excl=0 to mach_get_dest_reg).
8. 1550-1560; tcc_ls_find_free_scratch_reg for liveness.
9. arm-thumb-gen.c: thumb_call_imm_handler_alt (lines 345-363).
10. 1453-1459, 1479-1485, 1507-1513, 1596-1602; width: NOTHING for MACH_OP_REG deref and MACH_OP_SYMBOL (mach_writeback_dest stores a word).
11. 1419, 1444, 1471, 1494, 1550; arm-thumb-gen.c: mach_ensure_imm_or_reg line 716.
12. NOTHING seen here (data_processing_mop_impl handles only SHR by exactly 32).

**Tried.**
- 1, 2, 12: `(uint32_t)(x64 >> k)` as src2 of ADD/XOR/SUB/CMP (a.c): same.
- 1: constant shift sources in loops and under register pressure (g-j.c), regression 394 with `unsigned char` and a variant (l.c, m.c): same, but lines 1421-1436 never ran.
- 6: no program aimed at it.
- 7: stores through four pointers with many live values (d.c), 18 variables with calls (g-i.c): same; not shown that a deref destination reached the function with a saved scratch.
- 10: char/short stores through pointers, globals and struct fields (b.c): the only difference is the known unsigned-load report in main.
- CMP against -1..-8 on edge values, mask and shifted-operand forms (c.c): same.
- e.c, f.c (`unsigned short` array element read by index, in main and through a call): `hit` at -O1/-O2/-Os, the known flat-deref-indexed-scaled-load-drops-unsigned.md (`ldrsh.w` from the scaled-index LOAD_INDEXED; right with `-fno-indexed-memory`, verified); not in this function. b.c's hit is the same bug.

**Open.**  Weak on the fold (1421-1436) and shift-by-0 (1471-1487) paths: no program of mine ran them. Lines 1456 and 1482 (deref destination) were not shown to run. The flag behaviour of operand loads was not read. k.c (unchanged regression 394) judges `o0` only because it uses plain `char`; it is not a compiler bug.

## `thumb_emit_data_processing_mop64`

- hash: cb04de1c47
- status: draft
- report: gbs-store-into-dropped-static.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Emits a 64-bit ADD, SUB, CMP, AND, OR or XOR as two word operations on register pairs, skipping or
simplifying the halves that `zh` or a literal make constant or dead, and stores the result if `dest` is not a pair.

**Needs.**
1. No scratch register overlaps the destination pair or an unread source.
2. Writing `rd_lo` (and later `rd_hi`) does not destroy a source register still to be read.
3. A source with `needs_deref` that is not 64-bit is not read as 8 bytes.
4. A non-64-bit source is zero-extended: its signedness has already been applied.
5. A source that is a 64-bit literal keeps its high word (`is_64bit` set, or `src2` taken from `imm.val`).
6. Nothing between the low and high operation of ADD/SUB/CMP changes C.
7. An ADD/SUB sets flags only where no earlier flags are still to be read.
8. A scratch taken for an unencodable immediate is not `rd_lo`, `rn_hi` or another live value.
9. A skipped or copied half agrees with what `zero_half64` told the producers: no half is read that nobody wrote.
10. `ZH64_CMP_HI` is set only if every reader of the flags is LT, GE, ULT or UGE and the constant's low word is 0.
11. `ZH64_D_LO`/`ZH64_D_HI` are set only for halves no consumer reads.
12. A destination in memory can be split with `mach_make_hi_half` (not a pointer held in a register or a slot).

**Checked by.**
1. Lines 434-467 and 568/586/660 build `excl`; `mach_resolve_deref_64` extends it.
2. NOTHING (here; it relies on the register allocator not giving partly overlapping pairs).
3. NOTHING (`mach_resolve_deref_64` line 220 loads 8 bytes whatever `is_64bit` says).
4. NOTHING here; zero_half64.c's comment says the front end sign-extends through an ASSIGN (a claim).
5. NOTHING for `src1` (line 488 treats any non-64 `src1` as zero-high).
6. Line 589 (low sets flags); register operands are loaded before the low operation (561-676). In the immediate arm,
   the high constant is loaded between the two: NOTHING here.
7. NOTHING.
8. Lines 160-165 exclude only `rd` and `rn`; the rest depends on `get_scratch_reg_with_save` (not reviewed).
9. `zero_half64.c: zh_use_ignores_half` mirrors lines 494-535 (read both; no mismatch seen).
10. `cmp_hi_only.c: tcc_ir_opt_cmp_hi_only`.
11. `zero_half64.c: tcc_ir_opt_zero_half64` (pass 3).
12. NOTHING (line 301 would raise an error for a register pointer).

**Tried.**
2: chained 64-bit adds, loops with six live accumulators (out/b.c, out/e.c): same.
3: `a + *p`, `a | *p`, `a ^ (u64)p[1]`, global u32, `a < *p` (out/a.c): same; lines 582-583 and 674-675 never ran.
4, 5: `-1LL - a`, `5 - a`, `0xffffffffu - a`, `C - a` (out/a.c, out/e.c): same.
6, 8: unencodable 64-bit literals under pressure (out/b.c, out/e.c): same.
7: compare-and-select mixes with 64-bit adds (out/e.c h2-h4): same.
12: `q[i] = a + b`, `arr[i] += a`, packed `p->v += a`, global destinations (out/b.c, out/c.c, out/s4.c): same output; out/c.c,
out/c2.c and out/s3.c (function `s3`, two static globals) exit with status 1 at -O1/-O2/-Os: gbs-store-into-dropped-static.md
(the store to `Y` goes through `&X + 8`, past the section), not this function. out/gbs.c is that report's reproducer.

**Open.**
Lines 582-583 and 674-675 (non-64 register source) ran in no program, so 3 and 4 are untested, not safe.
Captured variables (CHAIN_REL), VFP sources and `needs_deref` spill (llocal) operands were not exercised; the nested
function in the first out/c.c was rejected by the host compiler.
`get_scratch_reg_with_save` and `mach_store_slot` were not read.
A hit found on the way is outside this function: gbs-store-into-dropped-static.md.

## `thumb_emit_shift64_reg_mop`

- hash: 1652756ab3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Emits an inline 64-bit SHL/SHR/SAR by a non-immediate count, writing the halves of dest that are not skipped.

**Needs.**
1. SHL/SHR/SAR formulas are right for counts 0..63, including 0, 32 and over 32.
2. Only the low byte of the count matters, and a 64-bit, narrow, memory or global count is read from its low word.
3. No source half or count is overwritten before its last read when dest shares registers with them.
4. A dest scratch (allocated before the sources are excluded) that coincides with a source register does no harm.
5. Temporaries (acc, t0, t1) differ from every live input and from dest.
6. Live flags survive the sequence.
7. A deref src1 is a pointer to 8 bytes (or names memory), never a 32-bit value.
8. A 32-bit src1 is zero-extended for SHL/SHR and sign-extended for SAR.
9. When s1_hi_zero or an immediate high word is zero, the high word really is zero and SAR equals SHR.
10. skip_lo/skip_hi are set only for halves nobody reads.
11. A dest without a register pair is written half by half to memory, so it is not a store-through-pointer REG or a 32-bit REG with the high half wanted.
12. Scratch push/pop and writeback do not disturb spilled operands or the other pending result half.
13. Not emitted so that part of it falls under an IT condition.

**Checked by.**
1. Lines 883-903, 927-968.
2. Lines 843-844 (low half); the width of the load rests on mach_ensure_in_reg.
3. Lines 859, 905-911, 959-971.
4. Order of writes only (lines 859, 906, 960, 969); no line excludes the sources at 785-787.
5. Lines 781, 795-804, 813, 831, 846, 863-875.
6. flags_safe() on each emitted instruction; operand loads rest on mach_ensure_in_reg.
7. NOTHING (line 807 loads 8 bytes whatever src1->is_64bit says).
8. NOTHING (lines 820 and 837 assume the signedness from op).
9. arm-thumb-alu.c: caller at 1729 (ZH64_S1_HI); line 821 for immediates.
10. arm-thumb-alu.c: caller at 1727-1728.
11. NOTHING (lines 777-789; mach_make_hi_half only errors on r1<0).
12. mach_alloc_scratch / mach_release_all (LIFO); not traced further.
13. NOTHING.

**Tried.**
- 7, 8: casts of int, unsigned, signed char, short and *p to 64 bits, then shifted: same; lines 835-837 never ran.
- 11: `*d = x << n`, `d[i] = s[i] >> n`, global dest, `(unsigned)(x >> n)`: same; no internal error.
- 13: no program targets it; a select between two shifts (`f ? x<<n : x>>n`) was same.
- 1-5: counts 0,1,31,32,33,63; parameter layouts making dest overlap count or source; 14 live u64 with spills: same (attacked).
- 6: compares around shifts: same, but it was not confirmed that flags were live at a shift (weak).

**Open.**  Nested-function (CHAIN_REL) operands not run (hosts reject them). Line 804 (64-bit count in a register pair) and
835-837 (32-bit src1 with SAR) never ran. Absolute-address operands not tried. TCC_DISABLE_PASS variations not tried.

## `tcc_gen_machine_mla_mop`

- hash: 570f903494
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits dest = src1*src2 + accum as one MLA, or a shift-add form (via mla_imm_as_shift_add) when src2 is a 2^k, 2^k+1 or 2^k-1 immediate.

**Needs.**  1. Every REG operand's register (also a deref pointer register) and the dest register stay out of scratch choices.
2. The shift-add path: rd must not alias a register accumulator; an immediate accumulator must encode as add/sub imm; src2 must not be a read; no 64-bit operand.
3. mach_ensure_in_reg results are excluded for later operands.

**Checked by.**  1. live_regs built at 2849-2857, excl grown 2863-2873.
2. mla_imm_as_shift_add 2790, 2800-2801, 2805 (accum deref pointer register is also covered by the r0 compare).
3. 2864-2873, dest chosen last with excl (2875).

**Tried.**  a1.c (shift-add constants incl. 2^30+1, 2^30-1, 2^31+1, imm accum 7/-16/large, register pressure, deref operands), a3.c (8 live values, mla chains): same, 28/28 lines ran. thumb-mul-by-const-mop-multiplies-by-deref-address is a different function (MUL).

**Open.**  The x*C path with C = 2^31 or a negative C is simply not taken (k<31): safe. Spilled dest plus spilled accumulator at the highest pressure not forced.

## `tcc_gen_machine_umull_mop`

- hash: b58d5fd048
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits UMULL {dest_hi:dest_lo} = (u32)src1*(u32)src2, clearing is_64bit on the sources.

**Needs.**  1. rn/rm must not land on the pre-allocated dest pair or on each other's scratch.
2. rdlo != rdhi.
3. dest must be a 64-bit operand with a valid hi half.

**Checked by.**  1. dest_excl 2906-2913, excl 2916-2920.
2. excl grows after rd_lo 2929-2930.
3. mach_make_hi_half errors for an invalid r1 (arm-thumb-gen/alu 301-304).

**Tried.**  a2.c, a3.c, a5.c: (uint64_t)a*b with spilled, deref and constant operands; all hosts agree, 30/30 lines.

**Open.**  The source operands' own register is not pre-excluded as for MLA; sources are consumed before dest is chosen, so only the dest side matters. Nothing found.

## `tcc_gen_machine_smull_mop`

- hash: 82e2fb7f54
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same as umull_mop but with SMULL (signed 32x32 -> 64).

**Needs.**  As umull_mop.

**Checked by.**  As umull_mop (2954-2978).

**Tried.**  a2.c, a3.c: signed products with INT_MIN and negative values, accumulating loops; same, 30/30 lines.

**Open.**  Nothing.

## `tcc_gen_machine_mlal_accum_mop`

- hash: 20803f939c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits SMLAL/UMLAL in place when dest and accum are the same register pair; returns 0 otherwise so the caller falls back.

**Needs.**  1. dest and accum are plain 64-bit register pairs, identical, valid hw regs, rdlo != rdhi.
2. The multiplicand registers must not be rdlo/rdhi, nor a clobbered scratch.
3. Caller really wants dest = accum + a*b with the same signedness.

**Checked by.**  1. 2998-3016.
2. excl at 3024-3038: rd_lo/rd_hi in excl so ensure_in_reg cannot give a source the pair. A source that is a REG operand already in rd_lo/rd_hi (src == accum pair) is not rejected at 3028-3031 (it is only OR-ed into excl).
3. Caller: arm-thumb-gen/codegen peephole (not read in depth).

**Tried.**  2: a2.c (sma/uma/uma2 in-place accumulation, loops with 64-bit sums, spilled/deref multiplicand) same, 36/40 lines ran. 3: the signedness comes from the caller; not attacked.

**Open.**  Whether regalloc can ever give a multiplicand the accumulator pair's register while the destination reuses it (only possible if the multiplicand is dead after the instruction). Not constructed.

## `mach_plain_reg`

- hash: 943286bd53
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the hw register of a plain non-deref 32-bit REG operand, else -1.

**Needs.**  none beyond the types

**Checked by.**  none: a getter

**Tried.**  none

**Open.**  nothing

## `mach_move_into`

- hash: 20bb4fc59f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Puts a 32-bit operand value into register target by move, slot load, or constant load.

**Needs.**  1. target must not hold something live (caller's duty).
2. For other kinds the helper register must not be target.
3. A spilled narrow operand is loaded at its width.

**Checked by.**  1. caller tcc_gen_machine_umaal_mop (excl passed).
2. 3082: excl | target.
3. mach_load_slot.

**Tried.**  a5.c: umaal shapes (a*b + c + d, immediates, deref addends), 10/13 lines ran; same.

**Open.**  3073-3074 (spill) and 3082 (deref source) not reached: the spill path needs an addend spilled.

## `tcc_machine_has_smulxy`

- hash: dea2b8bcbd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the target is Thumb-2 with DSP.

**Needs.**  none beyond the types

**Checked by.**  none: predicate; an answer 'no' is safe; 'yes' relies on arm_target_dependent.feat set from -mcpu.

**Tried.**  a2.c ran it (same).

**Open.**  nothing

## `tcc_gen_machine_smulxy_mop`

- hash: 5ca120dad2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits SMUL<x><y> or SMLA<x><y> (halves bits) with dest = half(src1)*half(src2) [+ accum].

**Needs.**  1. Registers of the operands and dest stay distinct from scratch picks (as mla_mop).
2. halves index selects the right half pair (bit 1 src1 top, bit 0 src2 top).
3. accum is kind NONE exactly when there is no accumulate.

**Checked by.**  1. 3103-3111, 3115-3129.
2. smul_ops/smla_ops tables order BB,BT,TB,TT matched with the bit meaning in the comment; tcc_ir_smulxy_halves in the caller.
3. 3102.

**Tried.**  a2.c: hh/ht/tt/bt with and without accumulate, 33/33 lines ran, same.

**Open.**  Whether the front end proves the operand's half is sign-extended correctly (caller side, ir/).

## `tcc_machine_has_umaal`

- hash: b68cb91044
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the target is Thumb-2 with DSP.

**Needs.**  none beyond the types

**Checked by.**  none: predicate

**Tried.**  a2.c ran it.

**Open.**  nothing

## `tcc_gen_machine_pack64_mop`

- hash: 0e3cecbae4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Lowers PACK64 into two 32-bit assigns into the halves of a 64-bit dest, ordering them against register aliasing.

**Needs.**  1. dest is 64-bit.
2. No assign clobbers a source another assign still reads: the swap case (dst_lo==src_hi && dst_hi==src_lo) and the dst_lo==src_hi case.
3. A source in a deref/spill form whose address register equals a dest register is not mistaken for plain.
4. dst_hi == src_lo with dst_lo != src_hi.

**Checked by.**  1. 3227-3231.
2. 3240-3247 swap, 3263-3270 order.
3. only REG non-deref aliases are checked (3241-3246, 3263-3265); a deref source's pointer register equal to dst_lo is not.
4. the else branch writes lo first, then hi: dst_lo is written, then dst_hi; src_hi register == dst_lo covered, src_lo == dst_hi is fine in this order.

**Tried.**  a4.c (pk2..pk6, loops that swap halves; 30/31 lines ran, swap branch ran) and a3.c, a2.c: all hosts agree.  3 (deref pointer register equal to dst_lo) not constructed: pack64 sources are u32 values, normally not derefs.

**Open.**  Spill/param dests with a source that sits in a register named by the dest half: assign_mop handles it.

## `tcc_gen_machine_assign_mop`

- hash: 46effc3079
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to tcc_gen_machine_assign_mop_ex with flag 0.

**Needs.**  none beyond the types

**Checked by.**  none: forwarder

**Tried.**  a2-a5 ran it.

**Open.**  nothing

## `tcc_gen_machine_ands_is_direct`

- hash: 4337985271
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Says whether an AND's second operand can go straight into ANDS (32-bit, register or encodable non-deref immediate).

**Needs.**  1. src2 not 64-bit.
2. an immediate src2 is a value, not a read (needs_deref 0).
3. its value packs as a Thumb modified immediate.

**Checked by.**  1. line 1622. 2. line 1626. 3. line 1626 (th_pack_const).

**Tried.**  none: all three are checked.

**Open.**  Whether th_pack_const accepts a value ANDS cannot take (e.g. plain imm12 forms); ran bits.c (f7) only.

## `tcc_gen_machine_ubfx_mop`

- hash: edc8746742
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits UBFX/UXTB/UXTH of a field of src1 (low or high word) into dest.

**Needs.**  1. param packs lsb/width with width 0 meaning 8.
2. src1 high-half select only for 64-bit non-deref operands.
3. rn not clobbered by dest (excl).

**Checked by.**  1. callers build param. 2. line 1750. 3. line 1746.

**Tried.**  bits.c: 20 of 27 lines, outputs matched.

**Open.**  Width 32 (5 bits cannot hold it) and the hi-half deref case not tried.

## `tcc_machine_has_bit_ops`

- hash: 71ecf35d83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: true when the core has T32 and clz/rbit.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  bits.c: 2 of 2 lines ran (trivial).

**Open.**  nothing

## `tcc_machine_has_unaligned_words`

- hash: 5717138b5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Trivial: true when the core has T32.

**Needs.**  none beyond the types

**Checked by.**  none

**Tried.**  ops.c (packed struct copy, small_unaligned_copy_plan): 2 of 2 lines, same (verifier, 2026-12-09).

**Open.**  nothing

## `tcc_gen_machine_bitop1_mop`

- hash: e86feff62e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits CLZ/RBIT/REV/REV16 of src1 into dest, or REV64 via thumb_emit_rev64.

**Needs.**  1. src1 32-bit for non-REV64.
2. rm not equal to rd needed? no, all four allow rd==rm.
3. REV64 pair ordering.

**Checked by.**  1. front end builtins (fp2.c). 3. lines 1837-1856.

**Tried.**  bits.c: bswap64, clz, bswap32 matched.

**Open.**  REV64 with spilled or deref source not tried.

## `tcc_gen_machine_sbfx_mop`

- hash: 0b5e8928f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits SBFX/SXTB/SXTH of a field of src1 into dest.

**Needs.**  1. param packs lsb/width, width 0 means 8.
2. src1 is 32-bit.

**Checked by.**  1. callers. 2. NOTHING in the function (no is_64bit test; unlike ubfx it does not take the hi half).

**Tried.**  Not reached by a program that makes a 64-bit src1; bits.c f3 matched.

**Open.**  64-bit source SBFX not tried.

## `tcc_gen_machine_bfi_mop`

- hash: 92d365f4a0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits BFI of src2's low bits into a copy of src1 in dest.

**Needs.**  1. rd, rn, rword distinct or handled.
2. lsb+width <= 32.
3. src1/src2 32-bit.

**Checked by.**  1. lines 1952-1960. 2. line 1967 clamps. 3. NOTHING.

**Tried.**  bits.c f4 matched.

**Open.**  Callers' params not audited; src2 imm not tried.

## `mach_regonly_binop_mop`

- hash: 0627b46825
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits rd = op(src1, src2) with both operands in registers.

**Needs.**  1. src2's register survives src1's load.
2. src1's survives src2's load.
3. dest written back.

**Checked by.**  1. line 2006. 2. line 2012. 3. line 2021.

**Tried.**  bits.c did not reach it. ops.c (MUL/SDIV/UDIV with operands read through pointers, ten live values): 12 of 12 lines, same (verifier, 2026-12-09).

**Open.**  High-register-pressure cases not tried.

## `mach_mod_mop`

- hash: 2884530743
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits dest = src1 - (src1/src2)*src2.

**Needs.**  1. src2's register survives src1's load.
2. quotient scratch distinct from rd, src1, src2.
3. rd may equal src1/src2: the final SUB reads both after the MUL, and rd is written last.

**Checked by.**  1. line 2039. 2. line 2053 (excl). 3. line 2062 only writes rd last.

**Tried.**  bits.c f6: 17 of 17 lines ran, same.

**Open.**  Dest equal to src2 register not tried.

## `tcc_gen_machine_subs_eq_select_01`

- hash: 8131d1d80e
- status: draft
- report: subs-eq-select-compares-against-deref-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits SUBS dst,src1,#K; IT NE; MOVNE dst,#1 for CMP #K + SELECT(1,0).

**Needs.**  1. src2 is a value, not a read (needs_deref 0).
2. src1 and src2 32-bit.
3. src1 REG non-deref.
4. dst is not read later as src1.

**Checked by.**  1. NOTHING. 2. NOTHING (caller tests src1 only). 3. lines 2727, caller. 4. allocator.

**Tried.**  subsdref.c: hit at -O1/-O2/-Os, see report (-fno-peephole fixes it). sel.c: 16 of 21 lines, same.

**Open.**  64-bit immediate src2 not tried.

## `mla_imm_mul_as_shift`

- hash: f8ae4068f3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns one shift-add opcode for rd = rn*m when m is 2^k, 2^k+1 or 2^k-1, else empty.

**Needs.**  1. m shape matches the opcode (RSB gives (rn<<k)-rn).
2. empty opcode means no fit.

**Checked by.**  1. lines 2771-2776. 2. line 2778.

**Tried.**  mlaimm.c: all 11 lines ran, results matched.

**Open.**  2^31 and 2^31-1 are not handled (loop to 30): safe, falls back.

## `mla_imm_as_shift_add`

- hash: e6ac2d313e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits x*m+a as shift-add plus add when m has the shape and the accumulator is a register or encodable immediate; 0 otherwise.

**Needs.**  1. all operands 32-bit, src2 imm non-deref.
2. accumulator immediate encodes as add/sub.
3. rd is not the accumulator's register.
4. accumulator deref/spill loaded before rd is written.

**Checked by.**  1. line 2790. 2. 2800. 3. 2805. 4. excl at 2810-2816.

**Tried.**  mlaimm.c: 27 of 31 lines; outputs matched.

**Open.**  accum REG with needs_deref and dest in same register is covered by the register compare; src1 deref not tried.

## `thumb_and_imm_form`

- hash: 31c68537a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies an AND mask as UXTB, UXTH, UBFX #0,#W, BIC (complement encodable) or NONE (already encodable / no cheaper form).

**Needs.**  1. UXTB/UXTH only for exactly 0xFF/0xFFFF.
2. UBFX only for a non-degenerate low run of ones (not 0, not 0xFFFFFFFF, width 1..31).
3. BIC only when ~mask is a modified immediate and nonzero.
4. Result agrees with thumb_emit_and_imm_special (UBFX width loop, BIC ~mask).

**Checked by.**  1: lines 54-57. 2: line 67 (mask&(mask+1)==0 with the two degenerate values excluded; 0x7FFFFFFF gives width 31). 3: line 72 (th_pack_const returns 0 for 0 and for unencodable). 4: the emitter recomputes from the same mask.

**Tried.**  All conditions have a line. Ran 16 32-bit masks and 12 64-bit half masks (a1, a2, a5, a6) at every level: same.

**Open.**  Flag semantics are left to the callers (32-bit guard flags != SET at line 1495; 64-bit guard can_simplify at line 642).

## `thumb_emit_and_imm_special`

- hash: 7033a9c0df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Emits UXTB, UXTH, a hand-encoded UBFX Rd,Rn,#0,#W, or BIC Rd,Rn,#~mask for a mask classified by thumb_and_imm_form; errors on NONE.

**Needs.**  1. form came from thumb_and_imm_form(mask) for this same mask.
2. flags is not FLAGS_BEHAVIOUR_SET: UXTB/UXTH/UBFX never set flags and are silently emitted whatever flags says.
3. rd and rn are core registers encodable in the instruction (UBFX takes no SP/PC).
4. UBFX width loop terminates (mask is not 0xFFFFFFFF).

**Checked by.**  1: both callers (alu.c:1498 and 642-644). 2: 32-bit caller line 1495; 64-bit caller only calls under can_simplify (fb == flags_safe(), which is never SET). 3: register allocator / scratch allocator. 4: form UBFX needs mask != 0xFFFFFFFF, line 67.

**Tried.**  Ran UXTB, UXTH, UBFX, BIC through 32-bit and 64-bit halves, with spilled/pointer destinations and flags-live selects (a1, a2, a5, a6): same. The default arm (104-106) is unreachable for the callers.

**Open.**  UBFX bytes are hand-assembled (line 97) and not checked against th_ubfx. Not tested with rd/rn in r8-r12 specifically.

## `thumb_try_orrs_zero64`

- hash: 19bd82dbc1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits ORRS Rt,Rlo,Rhi into a register the live-interval state calls free, so Z means the 64-bit value is zero; returns 0 if no such register.

**Needs.**  1. Only Z is consumed afterwards (equality / test-zero).
2. Rt is free at this instruction: not live, not a reserved register.
3. The caller does not need rn_lo/rn_hi preserved if Rt aliases one (they are dead or scratch).
4. Not inside an IT block (a 16-bit ORRS there would not set flags).
5. Rt is not a callee-saved register that the prolog has not saved.

**Checked by.**  1: callers tcc_gen_machine_cmp_eq64_mop / TEST_ZERO and the cmp-to-literal-zero path at line 2669 (the latter is in the equality-only function). 2: tcc_ls_find_free_scratch_reg (r0-r3, r12, spare scratch, LR when non-leaf; never 13/15; line 141 requires hw reg). 3: free-scratch liveness union of bitmap and interval scan. 4: NOTHING in this function (cmp_adds tests pool_flush_it_pending, this does not). 5: tccls.c only returns r0-r3, r12, spare_scratch_regs, LR.

**Tried.**  4: ran 64-bit ==0 / !=0 under pressure, in loops, from pointers, from stack params, mixed with signed compares (a3, a5, a6): same. I did not find a way to put a 64-bit equality compare inside an IT block.

**Open.**  Condition 4 (IT block). LR as Rt in a non-leaf function: relies on the prolog having pushed LR, not checked. spare_scratch_regs meaning not read.

## `thumb_emit_op_imm_fallback`

- hash: 7ccd8d6eb9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits OP rd,rn,#imm through the handler immediate form, else its complementary form (SUB for ADD, ...), else materialises imm in a scratch and uses the register form.

**Needs.**  1. The scratch differs from rd and rn.
2. alt form keeps the flags the caller asked for.
3. The register form gets the same flags as the immediate.
4. rd == rn aliasing is fine for a loaded constant.

**Checked by.**  1: line 160-165 excludes rd and rn. 2: thumb_call_imm_handler_alt (tcc_gen.c:341-363) returns none for ORN/BIC when flags are SET and handles imm 0 / INT_MIN. 3: same flags variable used at lines 155, 157, 167. 4: scratch is distinct.

**Tried.**  Constants needing the pool or the complement forms in 64-bit ADD/SUB/OR/AND halves (a2, a5): same. Lines 157, 160-169 (alt form, scratch fallback) ran only in a2 (16 of 16 lines); a3-a5 reached only the direct form.

**Open.**  Alt-form flag semantics with the carry chain (ADC/SBC) read only in the callee comment.

## `thumb_mul_regonly`

- hash: e882e7aac1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes MUL rd,rn,rm with flags_safe().

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `thumb_sdiv_regonly`

- hash: b66ac209a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes SDIV rd,rn,rm.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `thumb_udiv_regonly`

- hash: e053920595
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Encodes UDIV rd,rn,rm.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `mach_op_64_names_memory`

- hash: 105bcca0a4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for PARAM_STACK and CHAIN_REL operands, whose needs_deref names memory rather than a pointer.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `mach_resolve_deref_64`

- hash: 568b150781
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a 64-bit operand with needs_deref, loads both halves through the pointer into two fresh scratches and returns a plain register pair; returns *op unchanged without needs_deref or when it names memory.

**Needs.**  1. needs_deref is a pointer, except for PARAM_STACK and CHAIN_REL.
2. base register survives until both loads; the two scratches differ from it and from each other.
3. LDRD only when the address is proven 4-byte aligned.
4. *excl gets all three registers and the caller releases ctx.
5. A non-hw base_reg (PREG_NONE) does not reach the loads.

**Checked by.**  1: mach_op_64_names_memory line 227. 2: excl updates lines 240-247. 3: op->align4 line 252. 4: lines 241, 245, 247; callers call mach_release_all. 5: NOTHING (line 240 only skips the exclusion).

**Tried.**  Deref through pointer params, struct members, packed members, locals (a2, a4, a5): same. 5 not reachable in the programs: mach_ensure_in_reg always yields a register.

**Open.**  Operand kinds SYMBOL, FRAME_ADDR and IMM with needs_deref were not exercised.

## `mach_make_lo_half`

- hash: 4fd748d9ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Copies the operand, clears is_64bit, and sets r1=-1 for a REG.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `mach_make_hi_half`

- hash: 126e5b7d63
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Returns the high 32-bit half of a 64-bit operand: r1 for a register pair, +4 on the offset of SPILL/PARAM/CHAIN/SYMBOL/FRAME_ADDR, the upper IMM word; other kinds unchanged.

**Needs.**  1. needs_deref is false, or names memory, when the offset is adjusted.
2. REG has a valid r1.
3. Unlisted kinds (e.g. a deref REG, a 32-bit REG) are not passed.
4. Offset +4 does not leave the encodable range of the later load.

**Checked by.**  1: callers resolve first via mach_resolve_deref_64. 2: line 301 (tcc_error). 3: NOTHING (the default arm returns an unchanged copy). 4: load helpers re-encode. Known report: none of the open reports names this function.

**Tried.**  Hi half of spills, params, imm, symbols, frame addresses under 64-bit ops (a2-a6): same.

**Open.**  The default arm silently returns the low half for a kind it does not know: unreachable in what I ran.

## `mach_ensure_pair_in_regs`

- hash: fb0776da56
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads both halves of a 64-bit operand into registers, with one LDRD for an aligned spill slot, and records the registers in *excl.

**Needs.**  1. op64 has needs_deref false (callers resolve first).
2. The two scratches differ and do not clash with *excl.
3. LDRD only for a 4-aligned slot; otherwise two loads into the same scratches.
4. LDRD reached by try_ldrd_spill leaves the same state as two loads.
5. A scratch push by get_scratch_reg_with_save does not move the spill offset.

**Checked by.**  1: callers (fp.c:577, alu.c:2640 area) call mach_resolve_deref_64 first. 2: lines 355-357. 3: line 353. 4: line 361-365 falls back. 5: NOTHING here; relies on tcc_machine_load_spill_slot.

**Tried.**  Register-pressure loops with spilled 64-bit values (a5): the LDRD spill arm ran partly in a5 only (22 of 31 lines: 361-362, 365-370 ran; 363-364, 371-377 did not); the other programs ran 14 of 31 (355-357, 361-377 unrun), all same.

**Open.**  Lines 363-364 and 371-377 are unrun; 5 not looked at in the load helper.

## `cmp_adds_enabled`

- hash: 42339a411e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns false when TCC_NO_CMP_ADDS is set.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `tcc_gen_machine_data_processing_mop`

- hash: 35b7202902
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to data_processing_mop_impl with flags_safe().

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `tcc_gen_machine_data_processing_mop_flags`

- hash: 86a067f79b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to data_processing_mop_impl with FLAGS_BEHAVIOUR_SET.

**Needs.**  none beyond the types

**Checked by.**  n/a (trivial)

**Tried.**  -

**Open.**  nothing

## `tcc_gen_machine_setif_mop`

- hash: bbfaf5531d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits ITE cond; MOV dest,#1; MOV dest,#0 (32-bit dest), or the same on the low word plus an unconditional MOV hi,#0 (64-bit dest).

**Needs.**  1. The compare's flags are live and src.u.imm.val is the condition code.
2. The whole ITE+movs block stays in one literal-pool span.
3. The movs outside the IT block (64-bit hi word) must not clobber flags a later reader still needs.
4. Registers of dest / hi do not overlap.

**Checked by.**  1. codegen.c: TCCIR_OP_SETIF case (cmp precedes; mapcc translates the code).
2. line 3632 / 3650 reserve 14 / 10 bytes.
3. NOTHING (hi MOV uses NOT_IMPORTANT, so it may be a flag-setting movs outside the IT block).
4. line 3623-3624 exclude lo_reg for hi.

**Tried.**  3: a 64-bit SETIF dest was never reached: a1.c, c1.c (long long = a<b, returns, shifts) all zero-extend a 32-bit SETIF, so the 64-bit branch (3617-3640) did not run; the 64-bit path looks unreachable from C.

**Open.**  Whether any IR pass produces a 64-bit SETIF dest followed by a second flag reader (would make the movs hi,#0 clobber N/Z).

## `tcc_gen_machine_can_or_flag`

- hash: 62378fb497
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when `x OR setif` can be emitted as copy + IT ORR #1 with plain registers or an un-dereferenced spill slot for x.

**Needs.**  1. dest is a plain hw register (pair), same width as x.
2. x is a reg (pair) or a spill; no deref.
3. For 64-bit, the register pair of x and dest are not a full swap.
4. x spill loads leave flags alone (any offset).

**Checked by.**  1. line 3667-3668.
2. lines 3671-3674.
3. line 3675-3676.
4. tcc_machine_load_spill_slot (th_offset_to_reg_ex for large offsets); not verified.

**Tried.**  d1.c (frame with 12000-byte volatile array, 4 sets of 64-bit and 32-bit sticky OR under pressure) gave same; b3.c, e1.c same.

**Open.**  Large spill offsets: not shown that the offset-materialising instructions are flag-preserving; d1.c did not reach the spill case with an out-of-range offset (3674-3677 not run).

## `thumb_or_flag_copy`

- hash: 8e69e58c6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits MOV d,x unless d == x, using flags_safe().

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `tcc_gen_machine_or_flag_mop`

- hash: c11d694bb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Loads or copies x into dest (ordering the 64-bit halves) then emits IT cond; ORR dlo,dlo,#1.

**Needs.**  1. Flags remain live from the CMP through the copies (flags_safe -> BLOCK while codegen_flags_live).
2. The copy order reads each source half before it is overwritten.
3. The literal pool cannot be flushed between IT and ORR.
4. x spill loads/copies do not set flags.
5. cond_code is the SETIF condition.

**Checked by.**  1. codegen_flags_live set after CMP (codegen.c 7291); flags_safe at 3684, 3720.
2. 3705-3714 plus can_or_flag line 3676.
3. line 3718 reserves 6 bytes.
4. see can_or_flag.
5. codegen.c: setif case.

**Tried.**  b2/b3/d1/e1: 32-bit, 64-bit, spilled, large frame; all agree with hosts. 3712-3713 (dlo == xhi) was never reached; allocator did not give that overlap.

**Open.**  The dlo==xhi branch and large-offset spill loads under live flags.

## `it_mov_flags`

- hash: cfe2a538e3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns NOT_IMPORTANT for a low register and flags_safe() otherwise, for the MOV #1 inside an IT block.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  f1.c (`a || b`, `a && b`, `!!(a | b)`, `(a != 0) & (b != 0)`, judged same) did not reach it: no front-end path or IR pass creates TCCIR_OP_BOOL_OR / TCCIR_OP_BOOL_AND (grep finds only consumers: codegen.c:7116 -> tcc_gen_machine_bool_mop, its only caller), so it is unreachable from C; only a hand-written IR file could run it.

**Open.**  unreachable: its only callers are arm-thumb-alu.c:3804/3815/3838/3849, all in tcc_gen_machine_bool_mop, whose only caller is codegen.c:7116 (case TCCIR_OP_BOOL_OR/BOOL_AND); no code in source/ creates either op (grep 2026-12-10: only consumers in opt/, ir/op_props.c, ir/gen/config.c, dump/irexec tables), so only a hand-written tcc_ir body, which the judge refuses, could run it.

## `data_processing_mop_impl`

- hash: 3f0929e353
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Picks the ALU handlers for an IR op and emits it: SHR of a 64-bit value by 32 into a 32-bit dest becomes a copy of the high half; 64-bit dests go to the mop64/shift64 emitters; everything else goes to the 32-bit emitter.

**Needs.**
1. The SHR-by-32 shortcut needs src1's high half to be readable by mach_make_hi_half, so src1 must not be an lvalue (needs_deref) REG/IMM, and src2 must be a plain immediate 32.
2. The op must be one the switch knows; CMP must always set flags.
3. For ADD/SUB/CMP/ADC, a 64-bit operand must go to the pair path (dest 64-bit, or CMP with 64-bit src1).
4. 32-bit path: a barrel shift on an immediate src2 must be folded into the constant.
5. 32-bit path: RSB (imm - reg) must keep the flags the caller asked for and use a register src2 not clobbered by dest.
6. 32-bit path: shift-by-0 with SHR/SAR/ROR must be a MOV (imm field 0 means 32 / RRX).
7. 32-bit path: the AND special forms (UXTB/UXTH/UBFX/BIC) must not be used when flags are wanted.
8. 32-bit path: CMP Rn,#-k as ADDS Rt,Rn,#k must clobber only a register that is really free (and saved by the prolog if callee-saved), and never inside an IT block.
9. 32-bit path: the alternate-immediate forms (ADD/SUB, CMP/CMN, ADC/SBC) must give the same N,Z,C,V as the original (not for 0 and INT_MIN).
10. src1 and src2 scratch registers must not alias each other, dest or a live register operand.
11. The result must be written back for SPILL / PARAM_STACK / deref / no-reg dests.

**Checked by.**
1. NOTHING for a deref REG/IMM src1 (line 1632-1635 tests only is_64bit, kind of src2 and barrel_shift; no needs_deref test on src1). Not shown to fail: callers probably never pass it.
2. 1644 (CMP forced to SET), 1712-1714 (default ICE).
3. 1719.
4. 1419-1436.
5. 1443-1447, 1449-1451 (excl of dest), 1452.
6. 1469-1478.
7. 1495 (flags != SET).
8. 1551 (IT pending, low register), 1557-1560 (liveness-based free register); prolog-saved set is NOT consulted (comment says by design); arm-thumb-gen.c: tcc_ls_find_free_scratch_reg.
9. arm-thumb-gen.c: thumb_call_imm_handler_alt (excludes imm 0 and 0x80000000).
10. 1528-1541 (excl of dest, src2 reg, src1 reg), arm-thumb-gen.c: mach_ensure_in_reg.
11. 1596-1602, 1453-1459, 1479-1485, 1507-1513.

**Tried.**
- 1: 64-bit >>32 truncated to u32 from pointer, value, global, volatile, array element, stack param, computed, constant (out/a1.c): same.
- 8, 9: CMP against -1..-7, INT_MIN, INT_MAX, unsigned variants, several compares with high register pressure (out/a2.c, a5.c): same. The prolog-saved case was not specifically attacked.
- 4, 5, 6, 7: RSB (const - x), fused barrel shifts (LSL/LSR/ASR/ROR) with ADD/SUB/XOR/OR/AND, shift by 0, AND masks 0xFF/0xFFFF/low run/BIC forms, with extreme inputs (out/a3.c): same.
- 3: 64-bit add/sub/compare/shift/logic with constant and variable operands (out/a4.c): same (these mostly test the mop64 helpers, not this function).

**Open.**  Lines never run in any program: 1684-1688 (TCCIR_OP_ROR: the ROR in a3 is a fused barrel shift, not this op) and 1704-1713 (ADC_GEN/ADC_USE, the default ICE). SUB 1655-1661 ran in a3/a4 only, 1674-1698 not in a2/a5, the SHR-by-32 shortcut 1633-1637 only in a1 (verifier's correction from the judge verdicts). Condition 1 with a lvalue src1 whose kind is REG needs_deref or IMM needs_deref was not constructed (needs a fixed address, which the judge's hosts cannot run). The mop64 and shift64 emitters were not reviewed. Weak: 5 programs, all "same"; no bug found.

## `tcc_gen_machine_muldiv_mop`

- hash: fa57952b9b
- status: draft
- report: thumb-mul-by-const-mop-multiplies-by-deref-address.md, mul-const-int64-max-hangs-compiler.md, float-truth-test-negative-zero.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Emits Thumb-2 code for MUL (shift/add decomposition for constants, MUL, or UMULL+MLA for 64-bit), DIV/UDIV, IMOD/UMOD (sdiv/udiv, mul, sub) and TEST_ZERO (flags only, 32- or 64-bit), then releases the scratch registers.

**Needs.**
1. Every operand is read as the value it names: a deref operand (including an immediate with needs_deref) is loaded, not used as an address.
2. Loading src1 or src2 into a register must not clobber the other source's register.
3. dest_reg may equal var_reg (or a source register); no temporary write may destroy a source before its last read (MUL 2^n-1 and (2^a-1)*2^b patterns; mod).
4. The constant decomposition is exact mod 2^32: the pattern detection must not overflow (c+1, shifts of 32 or more) and an immediate that is not a positive 32-bit value falls back to MUL.
5. 64-bit MUL: the UMULL destination pair must not overlap a_hi/b_lo/b_hi before the MLAs read them; the pair lo != hi.
6. The flag-free encodings are used when flags are live (flags_safe), and TEST_ZERO leaves Z correct for 32- and 64-bit values (lo==0 && hi==0).
7. The ORRS shortcut in TEST_ZERO writes only a register that is really free (no live interval, not a scratch of this instruction).
8. A float or double truth test through TEST_ZERO ignores the sign bit (-0.0 is false) and NaN stays true.
9. Signed DIV/IMOD with INT_MIN / -1: no trap (M-profile SDIV does not trap).
10. The result is written back (spill, pointer store) with the right width.

**Checked by.**
1. NOTHING for the immediate operand with needs_deref in thumb_try_mul_by_const_mop (2180-2193 read u.imm.val without checking); the non-imm operands go through mach_ensure_in_reg. Known report.
2. 2006-2007 (binop), 2039-2040 (mod): src2's register is excluded; src1 is then excluded for src2 at 2011-2012 / 2044-2045.
3. 2372, 2390 (scratch when dest_reg == var_reg); mod: 2053 excludes dest, src1 and src2 for the quotient; PLUS_1 patterns read var before writing dest.
4. 2194 (c <= 0), n <= 31 at 2232/2251/2271 etc. NOTHING for `c + 1` at 2262 when c == INT64_MAX (known report). 32-bit zero-extended constants such as 0xffffffff give n = 32 and fall back to MUL.
5. 2130-2139 passes the source mask to mach_get_dest_reg. I could not run this: in every program 64-bit MUL is split in the front end into UMULL + 32-bit MUL, so line 2562 never ran. NOTHING.
6. 2348 flags_safe() for the decomposition; 2596-2599 for the CMP/IT/CMP form (Z only, which is all an equality consumer reads).
7. thumb_try_orrs_zero64 uses tcc_ls_find_free_scratch_reg at ir->codegen_instruction_idx (131-148). Not tested with a register held by a scratch of the same instruction.
8. NOTHING (known report float-truth-test-negative-zero.md).
9. NOTHING by a line; UB in C, SDIV does not trap on M-profile.
10. mach_writeback_dest is called on every path (2021, 2066, 2402, 2150-2151, 2160).

**Tried.**
1. Constant multiply of every pattern incl. 0x80000001, 0x7fffffff, 0xffffffff, 0xc0000000, x*=c chains, narrow types, loads from pointers: m1.c same (13 of 45 lines).
2. Modulo with immediate dividend, pointer operands, self-assignment, narrow types, six live values: m4.c, p1.c same.
3. Pressure program with 8 live multiplies/mods: p1.c same (37 of 45 lines).
4. TEST_ZERO of 64-bit values (if, &&, ||, !, ?:, loop over array, high pressure) and of double: m3.c, p1.c same.
5. 64-bit multiply (many shapes, mixed widths, constants, derefs): m2.c same, but line 2562 never ran.

**Open.**  weak on 64-bit MUL: thumb_emit_mul64_mop (2085-2162) did not run in any program (the front end splits 64-bit MUL into UMULL and MUL), so its overlap conditions (5) are unexamined; it may be unreachable from C. The deref-immediate case and the 7 ORRS free-register condition were not attacked with new programs. No new bug found.

## `thumb_emit_rev64`

- hash: 0b78be27f2
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Lowers `TCCIR_OP_REV64` into two `REV` instructions (with a third scratch register when source and destination register pairs coincide) and writes back both 32-bit halves when `dest` is not a plain register pair.

**Needs.**
1. `src1` is a 64-bit operand (or dereferenceable pointer to 64-bit); if `src1` is a plain `MACH_OP_REG`, both `r0` and `r1` are valid hardware registers.
2. Scratch registers allocated for `rd_lo`, `rd_hi`, `rs_lo`, `rs_hi`, and `t` do not clobber live source registers or a `dest` pointer register when `dest->needs_deref`.
3. The two `th_rev` instructions execute in an order (or via `t`) that never overwrites `rs_lo` or `rs_hi` before the other `th_rev` reads it.
4. When `store == true`, `dest` supports `mach_make_lo_half` / `mach_make_hi_half` and `mach_writeback_dest` stores both 32-bit words.
5. Live condition flags are preserved (`th_mov_reg` uses `flags_safe()`, `th_rev` preserves flags).

**Checked by.**
1. `arm-thumb-alu.c:1822-1835`; `mach_resolve_deref_64` (`arm-thumb-alu.c:220`); `mach_make_hi_half` (`arm-thumb-alu.c:301` errors if `r1` invalid).
2. `arm-thumb-alu.c:1812, 1822-1828, 1832, 1835` — NOTHING excludes `dest->u.reg.r0` or `src1` before `rd_lo`/`rd_hi` scratch allocation at lines 1816-1818 if `dest` had `needs_deref` (safe while `TCCIR_OP_REV64` dest is never an lvalue).
3. `arm-thumb-alu.c:1837-1856` (`lo_first_clobbers = rd_lo == rs_lo`, `hi_first_clobbers = rd_hi == rs_hi`).
4. `arm-thumb-alu.c:1857-1865` — NOTHING handles `dest->kind == MACH_OP_REG && dest->needs_deref` (`mach_make_hi_half` would fail on `r1 = -1`; relies on `REV64` dest never having `is_lval`).
5. `arm-thumb-alu.c:1844` (`flags_safe()`).

**Tried.**  `out/rev64_attacks.c` (in-place `r0:r1`, deref `*p`, spilled dest, swapped args; 45/47 lines ran) and `out/rev64_cdiv_double.c` (`same`, `same`).

**Open.**  Lines 1849-1850 (`rd_lo == rs_lo && rd_hi != rs_hi`) were not hit by regalloc in the tests; `dest->needs_deref` path is unreachable unless a pass fuses `REV64` + `STORE` through pointer.

## `tcc_gen_machine_cmp_eq64_mop`

- hash: 8514845d0a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits a 64-bit equality comparison (`ORRS Rt, Rlo, Rhi` against `#0` when a free scratch exists, else `CMP hi; IT EQ; CMPEQ lo`) that sets the `Z` flag for `EQ`/`NE` consumers.

**Needs.**
1. Only `Z`-reading conditions (`TOK_EQ` / `TOK_NE`) consume the flags (`N`/`C`/`V` are undefined).
2. `src1` and `src2` registers (including pointer registers when `needs_deref`) are excluded from scratch allocations until both pairs are materialized.
3. For a 64-bit immediate `r_src2`, `imm_lo` and `imm_hi` are checked via `th_cmp_imm` before deciding whether each half needs a scratch register.
4. `thumb_try_orrs_zero64` allocates only a genuinely free hardware register `rt` (not live in `ir->ls` or `scratch_global_exclude`) whose `th_orr_reg` encodes validly.
5. No literal pool flush occurs between `th_it(EQ)` and the second `CMP`.
6. Scratch restoration in `mach_release_all` preserves APSR `Z`.

**Checked by.**
1. Caller `source/ir/codegen.c:5795-5812` restricts dispatch to `SETIF`/`JUMPIF`/`SELECT` with `TOK_EQ`/`TOK_NE`.
2. `arm-thumb-alu.c:2625-2644, 2681, 2689-2697`.
3. `arm-thumb-alu.c:2648-2666, 2701-2712`.
4. `thumb_try_orrs_zero64` (`arm-thumb-alu.c:131-150`, calls `tcc_ls_find_free_scratch_reg`).
5. `arm-thumb-alu.c:2706` (`th_literal_pool_reserve_upcoming_bytes(6)`).
6. `restore_scratch_reg` (`POP`/`LDR` do not modify APSR flags).

**Tried.**  `out/cmp_eq64_umaal.c` (zero compare, both-imm, deref, spill; 49/52 lines) and `out/umaal_cmp64_edge.c` (high non-imm / low imm, zero compare under register pressure; 48/52 lines, covering all 52 lines across both; `same`).

**Open.**  Nothing.

## `tcc_gen_machine_umaal_mop`

- hash: e7bb63ab1c
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Lowers `TCCIR_OP_UMAAL` (`dest = src1 * src2 + acc_lo + acc_hi`) into `th_umaal`, resolving operand/destination register overlaps and 32-bit vs 64-bit accumulators.

**Needs.**
1. Plain register homes of `s1`, `s2`, `accum`, `dest` and the loaded `rn`, `rm` registers are excluded from scratch allocation.
2. `rd_lo` and `rd_hi` are distinct from each other and from `rn`, `rm`, and are valid GPRs.
3. A 32-bit `accum` (`!accum.is_64bit`) zero-extends `acc_hi` to `#0`.
4. Loading `acc_lo`/`acc_hi` into `rd_lo`/`rd_hi` does not clobber an overlapping accumulator half (`al == rd_hi || ah == rd_lo`).
5. Neither `accum` nor `dest` is register-indirect (`needs_deref`), and `mach_load_slot` inside `mach_move_into` does not clobber `rn`/`rm`.
6. `mach_writeback_dest` stores `rd_lo` and `rd_hi` to `dst_lo` and `dst_hi` without mutual clobber.

**Checked by.**
1. `arm-thumb-alu.c:3168-3183`.
2. `arm-thumb-alu.c:3185-3195`.
3. `arm-thumb-alu.c:3159-3160`.
4. `arm-thumb-alu.c:3198-3207`.
5. Caller `source/opt/ra/umaal_fusion.c:109, 119, 134` guarantees `!is_lval` on `dest`, `s1`, `s2`, `accum`; NOTHING passes `excl` to `mach_load_slot` inside `mach_move_into` (safe because `get_scratch_reg_with_save` pushes/pops if a spill offset > 4095 needs a temp).
6. `arm-thumb-alu.c:3173-3174, 3186, 3191, 3211-3212`.

**Tried.**  `out/cmp_eq64_umaal.c` (`same`, 45/47 lines), `out/umaal_cmp64_edge.c` (`same`, 45/47 lines), `out/umaal_swap_test.c` (`same`, 45/47 lines).

**Open.**  Lines 3200-3201 (`al == rd_hi || ah == rd_lo`) were not reached by the test allocations; `umaal_fusion.c` has an unrelated open bug (`umaal-value-stable-ignores-address-taken-param.md`).
