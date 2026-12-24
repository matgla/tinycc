# source/opt/ssa/memory/ptr_store_dse.c

## `tcc_ir_ssa_opt_ptr_store_dse`

- hash: a08247c935
- status: draft
- report: ptr-store-dse-misses-read-of-addrtaken-param.md, dce-overwrite-stores-misses-read-of-addrtaken-param.md, ptr-store-dse-ignores-store-through-root-address.md, ptr-store-dse-indexed-store-with-lvalue-index.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** NOPs a pointer store whose bytes a later store (same root, index and scale) fully overwrites in straight-line code, and returns the count.

**Needs.**
1. No instruction between the two stores reads the bytes, including a read of an address-taken variable by its vreg.
2. A store in between does not read memory (source, index, destination pointer).
3. Both stores are in one straight-line stretch: no other entry, no exit between.
4. The earlier store is not volatile.
5. A PARAM root holds the same value at both stores.
6. A TEMP root or index names one value at both stores.
7. The followed ASSIGN/ADD chain gives exactly root + offset (no shift, truncation, memory or symbol operand).
8. Offset compare agrees with 32-bit addresses.
9. The width of the earlier store is not underestimated, that of the later one not overestimated.
10. The op hazard table marks every op that reads memory or transfers control.

**Checked by.**
1. 236, 240-242 for ops and `is_lval` operands; NOTHING for an address-taken PARAM read as a plain operand (reported).
2. 202 for the source; NOTHING for an indexed store's index (reported). Destination pointer in memory: 98-102 only declines to place it, does not empty the list: NOTHING.
3. 162-167, 168-171, 191-192, 236.
4. 202.
5. 178-186, 57 for plain writes; NOTHING for writes through `&p` or the static chain (reported).
6. 64, 125-126.
7. 67-76; truncating ASSIGN: NOTHING explicit.
8. 83, 120, 212-213.
9. 135-137; `is_complex` is not looked at: NOTHING.
10. source/ir/op_props.h (table not audited).

**Tried.**
- 2 (destination): `*v = 5` with `v` address-taken between two stores to `v` (addrread.c, rd): same.
- 7: `(unsigned char)d` added to a base against the full `d` (trunc.c): same.
- 9: _Complex float/double/int/short store then a store to the real part (cplx.c, cplx2.c): same; no kill is shown for the complex store itself.
- 9: int/char/short/long long overlaps, indexed and not (width.c, trunc.c): same.
- 6: pointer and index advanced in a loop and in straight line (trunc.c t2, t3): same.
- 1: the same read of an address-taken local (not a parameter) (addrread.c rv, varread.c ra): same. The parameter
  functions of the same files (addrread.c rp, ra; varread.c rc) and paramread.c are `hit`: the reported bug.
- 1, 3, 4: global read, volatile access, asm memory clobber and early return between two stores (lv.c): same.

**Open.** Lines 151 and 221 (eviction at PSD_CAP) were not shown to run; of the bail at 162-167 only what lv.c asm reaches. The dce report names its function from the code, not from isolating it. Static-chain reads of a PARAM by a nested function go through a call (236), not attacked. x86_64 was not judged. The op hazard table was not audited.

## `tcc_ir_ssa_opt_ptr_silent_store`

- hash: d6184cfd39
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  NOPs a non-volatile STORE / STORE_INDEXED whose value is a single-definition TEMP loaded earlier in the same straight-line run from the same address with the same width (`x = *p; ...; *p = x`).

**Needs.**
1. The store writes the address the load read: same base vreg, same index and scale, same access width and value type.
2. The base, index and value vregs hold the same values at the store as at the load (no redefinition between).
3. Memory at that address is unchanged between load and store (no store, block copy, call, asm, setjmp/longjmp, VLA op in between).
4. Control reaches the store only through the load (no jump target between, none at the store, no branch/return out).
5. Neither access is volatile.
6. The value stored is exactly the bits loaded (no narrowing/widening, no half of a 64-bit vreg, no barrel shift, 64-bit dead/zero half).
7. The vreg-to-def information (def_total, def_instr, uses) is current.

**Checked by.**
1. 333-334 (pss_same_operand on base, btype, value btype, index, scale); 287-289 pss_addr (vreg base, not local/sym, value not lval)
2. 342-350 (pss_defines on base, index, value; dest non-lval); 326 (def_total == 1 for vr)
3. 338-339 ir_range_safe with IR_HZ_ALL minus MEM_READ, SRC_LVAL, FLAGS_SET/READ, HINT (deny by default: writes, DEST_LVAL, STACKOFF dest, calls, asm, nonlocal, VLA, chain, POSTINC all block)
4. 338-340 (IR_HZ_BRANCH/RETURN/JOIN in mask; JOIN_END covers hi; `st->is_jump_target`); 326 (def_instr < i)
5. 316, 331 tcc_ir_instr_access_is_volatile on both; ir_range_safe VOLATILE in range; checked on d1.c (inlined volatile helper keeps the pair)
6. 333 (btype of lv vs sv, la vs sa), 288-289 (barrel shift, shift64 dead half, zero half64)
7. NOTHING in this function: relies on the engine keeping vinfo current between passes (driver.c ssa_run_one; ssa_opt_nop_instr updates uses)

**Tried.**
7: a1, b1, c1, e1 (chained silent stores, store NOPs then reuse, loops, conditional, indexed with imm and vreg index, i64/f32/f64/i8/i16/struct, casts that narrow or widen between load and store): all same, hosts agree.
Also tried without a report: aliasing store in between via q==p (hazard), base p++ between, index i++ between, intervening volatile access, inlined volatile helper, truncating/widening casts, bitfield self-assign.

**Open.**  Whether a volatile access that the inliner pulls in is always reflected in func_has_volatile_access (d1.c shows the IR keeps the pair, so it is). Removal of a store to memory with write side effects without volatile, or to read-only memory, is not observable on the hosts. Stale vinfo after other passes was not attacked directly.

## `psd_resolve`

- hash: f267d54805
- status: draft
- report: ptr-store-dse-ignores-store-through-root-address.md, ptr-store-dse-misses-read-of-addrtaken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Walks up to PSD_HOPS single-definition ASSIGN / ADD-immediate hops from pointer vreg `vr` and returns 1 with a root vreg and a 64-bit constant offset, or 0.

**Needs.**
1. The root holds one value for the whole straight-line region: a single-definition TEMP, or a PARAM that no instruction writes.
2. Each hop is a plain copy or `+ imm` of a non-lvalue, non-local, non-sym vreg with no barrel shift and no volatile access, so root + acc is the same address as `vr`.
3. The offset is the exact sum of the immediates (64-bit, no 32-bit wrap).
4. Nothing writes a PARAM root's slot through its address (open reports).
5. A hop source TEMP is not redefined between the hop and the store.

**Checked by.**
1. Lines 55-58 (PARAM: param_redef, pos bound); line 64 (`ssa_opt_def_total != 1`, phi counted); the caller clears `pend` at every jump target (ptr_store_dse.c: tcc_ir_ssa_opt_ptr_store_dse).
2. Lines 67-76.
3. Line 83, `int64_t acc`.
4. NOTHING: known open report.
5. Single definition (line 64) and no join inside the region; a TEMP defined once cannot change within a run cleared at targets.

**Tried.**  4: not tried, open reports.  Programs a2.c, b1.c (hops of p+k, q+1, p-4 with byte, short and int stores, register-indexed stores) judged "same"; lines 76-84 ran.

**Open.**  An ASSIGN hop whose dest is narrower than its source (a truncating cast) is treated as a copy; I could not build a valid program with it on ARM (the truncated value is no address). x86_64 not tried.

## `psd_store_range`

- hash: 6274ef1cf6
- status: draft
- report: ptr-store-dse-indexed-store-with-lvalue-index.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For a non-volatile-checked store q returns 1 with the root, offset, byte width and (index vreg, scale) of the bytes it writes, or 0 when it cannot place the store.

**Needs.**
1. Dest is a plain vreg address (not local / sym / llocal); a STORE has an lvalue dest.
2. An indexed store has a scale in 0..3, a non-lvalue, non-sym index that is an immediate or a single-definition TEMP.
3. The width is that of the bytes written (STORE: the deref btype; indexed: the value's btype).
4. The immediate-index offset is `imm << shift` wrapped to 32 bits.
5. Same (root, idx_vr, scale) means the same element.
6. The index operand is not an lvalue (memory read) - open report.

**Checked by.**
1. Lines 98-107.
2. Lines 112-130.
3. Lines 108, 131, 135; the width of a constant source is its btype (a constant value operand carries the store's width in these runs: a1.c, b1.c same).
4. Line 120.
5. Line 128-129 plus the caller's comparison of idx_vr and scale; index defined once (line 126).
6. Line 113 checks src2 lval only for the immediate branch; the register branch (line 125) does not test `ix.is_lval`: known report.

**Tried.**  Byte / short stores of constants through `p[i]` and `(p+1)[i]` with a TEMP index (b1.c) - no miscompile; narrow imm-index stores (a1.c, a2.c) - same.

**Open.**  Index operand views with a narrower btype than its vreg are not compared by the caller.

## `pss_addr`

- hash: 7228f85da1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes the address operands (base, index, scale, access btype) and value operand of a load or store; returns 1 only when the base is a plain vreg pointer and the value is not an lvalue.

**Needs.**
1. Plain LOAD/STORE: the deref operand is an lvalue.
2. Indexed: base is not an lvalue, scale is IMM32, index is a non-lvalue, non-sym vreg or IMM32.
3. No barrel shift / dead-half / zero-half quirk on the instruction (operands do not mean what they say).

**Checked by.**
1. Line 277.
2. Lines 287-289.
3. Lines 295-296.

**Tried.**  a3.c / a5.c (silent-store candidates with narrow, indexed and aliased accesses, loops): the function ran, only lines 278 and 289 did not. a5.c same. a3.c (and its reduction a4.c) is a hit at -O1/-O2/-Os (`0 2 3 4` for `1 2 3 4`, irexec ZZ_dead_init_via_call), not in this pass: g(b, 0, b) reads p[i] by LOAD_INDEXED, which the write summary of g does not count as a read, so main's init b[0] = 1 is deleted (known: docs/bugs/func-write-summary-misses-reads-and-rewrites.md, point 2; replacing p[i] by *p gives the right output; verifier's note).

**Open.**  Nothing.

## `pss_same_operand`

- hash: fa4515ba77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Equal when tag, vreg and lvalue flag match, and for IMM32 the immediate too.

**Needs.**
1. Two operands naming the same vreg or immediate denote the same value at both points (single-definition checked by the caller, redefinition scan).
2. Only used for VREG / IMM32 operands (pss_addr filters).

**Checked by.**
1. ptr_store_dse.c: tcc_ir_ssa_opt_ptr_silent_store lines 351-355 (pss_defines scan of base, index, value) and ir_range_safe.
2. pss_addr lines 287-289, 294.

**Tried.**  a5.c reached it with same base/index forms: same.

**Open.**  Ignores btype/aux/is_unsigned of the operands; the caller compares access btypes separately.

## `pss_defines`

- hash: 02663eb9b2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when q has a destination that is a non-lvalue operand naming vreg `vr`.

**Needs.**
1. Every instruction in the range that writes `vr` is seen. A secondary destination (second output of a 64-bit or multiply op) is not seen.
2. "Yes" is conservative: a STORE_INDEXED's dest (base, non-lvalue) reads as a define.

**Checked by.**
1. NOTHING in this function; the caller's ir_range_safe with IR_HZ_ALL minus reads rejects ops with hazards, which covers calls and multi-output ops as far as the hazard table is right.
2. Line 312.

**Tried.**  a5.c ran it (line 310 not): same. No program for a second-destination op between the load and the store.

**Open.**  Whether every op with a second destination is a hazard in the table.
