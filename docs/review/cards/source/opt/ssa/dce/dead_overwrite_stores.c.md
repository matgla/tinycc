# source/opt/ssa/dce/dead_overwrite_stores.c

## `dce_dead_overwrite_stores`

- hash: 5a3bbac4cc
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-04
- kind: rewrites

**Says.**  Per basic block, remembers stores whose target frame slot is exactly known and NOPs an older one when a younger store in the same block overwrites the same (base, offset, width) and nothing in between may have read it; returns the number of stores NOPped.

**Needs.**
1. A store is recorded only if its address is an exact frame slot (plain local slot, or a single-definition TEMP pointer chain ending in `&local`): helper `sl_resolve_store_offset`.
2. Two records with equal (base, off, width) name the same bytes, and every read of those bytes in between has the same offset coordinate (loads compare offsets only, so this may over-clear, never under-clear).
3. The recorded width is the real store width (for STORE_INDEXED it is taken from the stored value, not the pointee).
4. Every instruction between the two stores that can read memory clears the list: calls, terminators, and every op with a hazard other than MEM_READ/MEM_WRITE/FLAGS.
5. Every load form clears the list when it overlaps or is unknown: lval sources, LOAD_INDEXED, LOAD_POSTINC, address sources of BLOCK_COPY, STORE_POSTINC.
6. The removed store is not a volatile access and does not read a volatile variable.
7. The older store is always executed right before the younger one on every path: both in one block, no terminator between; a label entered by `goto *p`/`asm goto` in between only skips the older store, which stays harmless.
8. Address arithmetic on a frame address evicts the records it may reach (window of 256 bytes from the resolved offset).
9. Offset sums (`eff + width`, `po + pw`, `base_off + imm`) do not overflow int.

**Checked by.**
1. dead_overwrite_stores.c:266-270 (`sl_resolve_store_offset` 19-89, `ssa_opt_resolve_lea_stackloc_ex` stack_resolve.c:29-96: `def_count > 1` bails at :33; a global is `SYMREF`, not `STACKOFF`, so it bails at :39).
2. dead_overwrite_stores.c:273 (`base` must match), :278 (`po == so && pw == sw`); loads :230 and :247 compare offsets only.
3. dead_overwrite_stores.c:56 and :73 (dest btype); for STORE_INDEXED :39 takes the src1 btype: NOTHING (no program of mine left a STORE_INDEXED for this pass; `dce` coverage never ran :30-48 of the helper).
4. dead_overwrite_stores.c:181-187 and :193-198.
5. dead_overwrite_stores.c:202-239 (lval sources), :242-256 (LOAD_INDEXED/POSTINC; `sl_resolve_load_offset` 92-155), :321-323 and :334-337 (BLOCK_COPY and other MEM_READ ops), :303-305 (STORE_POSTINC). LOAD_POSTINC reaching `sl_resolve_load_offset` returns "neither" (:116-118): only RA makes that op, NOTHING exercised.
6. dead_overwrite_stores.c:280 -> `dce_instr_reads_volatile` dce_common.c:18-27.
7. dead_overwrite_stores.c:170-175 (list is per block), :181-187 (terminators clear).
8. dead_overwrite_stores.c:338-345: a heuristic; NOTHING for offsets below `eff` or at `eff + 256` and beyond (a read through the new address is its own instruction, covered by 5).
9. NOTHING (:230, :247, :285, :341, stack_resolve.c:228).

**Tried.**
- 3. Two STORE_INDEXED with the same pointer base and different pointee widths (`int *` then `short *`/`unsigned char *` into one union): out/b8/x1.c, out/b8/x2.c: by the time this pass ran, other DCE passes had removed the stores (coverage :263-299 not run); "same". Not a real attack on 3.
- 5 (LOAD_POSTINC): out/b1/p9_postinc.c (`r = *p++` between two `a[0]` stores): "same", the read was a plain LOAD with an lval TEMP.
- 8. Pointer arithmetic `a + x`, `p[-x]`, `p = a + 1 ... p + 300`-style chains: out/b4/s12.c, out/b3/r3.c: "same", r3 ran :339-344.
- 9. No program: offsets are small frame offsets; no wrap reached. NOT attacked.
- Volatile destination and volatile source: out/b1/p2_voldst.c (kept, :281-282 not run), out/b1/p3_volsrc.c: "same".
- Reads between through a second pointer, a `unsigned char *` overlay, `*(a + i*2)` (LOAD_INDEXED path ran), direct store/load, union member of other width, high half of a 64-bit slot: out/b9/y2.c, y3.c, y5.c, out/b1/p5_charread.c, p6_ptrread.c, p7_widemid.c, out/b2/q1-q11.c, out/b3/r2-r13.c: all "same"; y3 and y5 removed the older store (coverage 108 and 97 of 130 lines) and printed the value read in between.
- Calls, inline asm, setjmp between: not tried (they clear the list at :181-198, a `continue` that is hard to get wrong).
- Base mismatch: store through `&var` (base = VAR vreg) and plain slot store (base -1) never match: out/b2/q5.c, out/b1/p6_ptrread.c "same".
- Programs that reached the removal (:278-:284): out/b4/s1.c, out/b9/y3.c, out/b9/y5.c, out/b1/p9_postinc.c (record only), out/b8/x3.c. All "same".
- One "unclean" from my own overflow (out/b8/x3.c first version, `h[0] * 10`), fixed and re-judged "same".

**Open.**
- Weak: in 34 judged programs the pass removed a store in 3; most of the time earlier DSE passes (`dse`, `ssa:ptr_store_dse`, `dce_dead_var_stores`) had already removed the overwritten store, so :263-300 and the STORE_INDEXED helper ran little.
- STORE_INDEXED width taken from the stored value (:39) is unchecked by any program; if the IR ever keeps a wider value operand with a narrower pointee, a 4-byte record for a 2-byte store would let it NOP a real 4-byte store.
- The 256-byte window (:341) and the int sums (:230, :247, :285) were not attacked.

## `sl_resolve_load_offset`

- hash: e8652bff69
- status: draft
- report: dce-overwrite-stores-misses-read-of-addrtaken-param.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a LOAD_INDEXED (the only live case) it returns the constant stack offset and byte width of the read, so the caller can drop pending stores it overlaps. Unresolvable reads set out_unknown, which makes the caller flush all pending stores.

**Needs.**
1. A LOAD_INDEXED whose address is not a constant stack slot (variable index, scale != 0, unknown base) reports unknown, so pending stores are flushed.
2. The width of the read is right: dest btype gives the bytes actually read, and 0 (unknown type) reports unknown.
3. The offset is relative to the same frame base as pending[].off (the caller compares offsets without a base).
4. LOAD_POSTINC, which the caller also passes in, is either resolved or reported unknown. It must not return "no read".
5. The LOAD/ASSIGN-lval branches (lines 116-151) are right if they are ever reached.
6. Any VAR/PARAM slot read (a STACKOFF lval of VAR type) is handled by the caller's sweep, not here.

**Checked by.**
1. 102-105 (INT_MIN gives unknown); stack_resolve.c: ssa_opt_indirect_stack_offset_ex requires an immediate index and scale 0.
2. 106-110.
3. NOTHING (both sides use ssa_opt_resolve_lea_stackloc / StackLoc offsets; not tested).
4. NOTHING. Lines 116-118 return 0 with unknown=0 for LOAD_POSTINC, so the caller keeps its pending stores. It looks wrong, but the only creator of LOAD_POSTINC is regalloc_post.c:1853, after the SSA passes, so SSA DCE never sees one.
5. NOTHING (unreachable: the only caller passes LOAD_INDEXED or LOAD_POSTINC; dead_overwrite_stores.c:242).
6. dead_overwrite_stores.c:202-235 (caller's source sweep).

**Tried.**
- out/p1.c, p2.c: `*p++` over a local array, then a second store. Judge says missed (0 and 10 of 46 lines). No LOAD_POSTINC appears in the SSA-stage IR.
- out/p3.c: variable-index loads from int, short, char and long long arrays, then overwrite. Missed (10 of 46: only the INT_MIN exit ran).
- out/p4.c: o0 verdict is my own program's fault (it reads uninitialised a[0]). Ignore it.
- out/p5.c, p6.c: loads through `int *p=a+1`, `p[i]` with constant and loop indices, char/short/int/long long/double. Missed (0 and 10 of 46). In the IR the LOAD_INDEXED base was a StackLoc address (tag STACKOFF), not a TEMP, so it exits at INT_MIN before line 106.

**Open.**  Weak: the code hardly ran. Lines 106-113 (a resolved LOAD_INDEXED: base a TEMP LEA, immediate index, scale 0) were never reached by any of 6 programs, so conditions 2 and 3 are unexercised. The postinc gap (4) is latent only if a later change runs SSA DCE after regalloc_post, or a TIR file feeds LOAD_POSTINC in. Not tried.

## `sl_resolve_store_offset`

- hash: ac63d87d9a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Resolves a `TCCIR_OP_STORE` or `TCCIR_OP_STORE_INDEXED` instruction's destination to a canonical `(out_base, out_off, out_width)` stack location, returning `1` when resolved and `0` (setting `*out_unknown = 1` for unknown store targets) otherwise.

**Needs.**
1. Only `TCCIR_OP_STORE` and `TCCIR_OP_STORE_INDEXED` are resolved (`1`), and for `STORE` the destination must be a memory write (`dest.is_lval`) and not an `llocal` spill slot.
2. Distinct underlying stack objects (`StackLoc` vs `&VAR` vs `&PARAM` vs another `PARAM`) must never be assigned the same `(out_base, out_off)` pair.
3. `*out_width` must equal the exact number of bytes written by the instruction (`sl_store_byte_width` must account for `is_complex` and `STRUCT`, and take width from `src1` for `STORE_INDEXED` and `dest` for `STORE`), and must match `sl_resolve_load_offset` / `dce_dead_overwrite_stores`'s read-overlap checks.
4. For `STORE_INDEXED` and `*T` (`IROP_TAG_VREG` `TEMP`), `ssa_opt_indirect_stack_offset_ex` / `ssa_opt_resolve_lea_stackloc_ex` must resolve a single-def constant-offset frame address and return the same `(bv, eff)` convention.

**Checked by.**
1. Lines 30 (`STORE_INDEXED`), 50 (`q->op != TCCIR_OP_STORE`), 53 (`dest.is_lval && ... && !irop_is_llocal`), 67 (`dest.is_lval`).
2. Lines 44, 78 set `*out_base = bv` from `ssa_opt_*_ex`; `VAR` in `STACKOFF` is excluded at line 55 (`!= TCCIR_VREG_TYPE_VAR`). NOTHING excludes `TCCIR_VREG_TYPE_PARAM` at line 55 or sets `*out_base = dv` when `dest` is `IROP_TAG_STACKOFF` for a `PARAM` (leaves `*out_base = -1` with `irop_get_stack_offset(dest)`), nor stops `ssa_opt_resolve_lea_stackloc_ex` (`stack_resolve.c:39`) from reading `u.s.aux_data` when `LEA` takes an `IROP_BTYPE_STRUCT` `VREG`.
3. Line 39 uses `src1` `btype` for `STORE_INDEXED`, lines 56 and 73 use `dest` `btype` for `STORE`, and `w == 0` sets `*out_unknown = 1` and returns `0`. NOTHING checks `is_complex` in `sl_resolve_store_offset` or `sl_store_byte_width` (`dce_common.c:44-55`), which would report half the byte width for a `_Complex` store if one reached `ssa:dce`.
4. `stack_resolve.c:22-98,173-229` checks `vi->def_instr >= 0 && vi->def_count <= 1`, `scale == 0`, immediate index.

**Tried.**
`t01`, `t05`, `t09` (`_Complex float/int/double` overwrites; note `t05` hit `o0` on `f_cshort` due to known open bug `complex-narrow-int-argument-size-differs-caller-callee.md`), `t02`, `t06`, `t10`, `t24_fixed` (register/stack/struct `PARAM` writes), `t12`, `t18`, `t21` (`STORE_INDEXED` with `StackLoc`, `&VAR`, and runtime index), `t30` (`struct` width 0): 32/51 lines covered (`t21`) plus 88-89 (`t12`), all `same` except the known `f_cshort` ABI bug. Frontend/SRA scalarized `_Complex` stores before `ssa:dce` and promoted/typed `PARAM` stores as `IROP_TAG_VREG` rather than `IROP_TAG_STACKOFF`.

**Open.**  Latent `is_complex` half-width and `PARAM`-`STACKOFF` base-`-1` collision paths could not be triggered in `ssa:dce` from C; lines 34-35 (`STORE_INDEXED` unknown `eff` from `ssa_opt_indirect_stack_offset_ex` when `T` is not `STACKOFF`, actually covered in `t18` via `idx_runtime`), 41-42 (`STORE_INDEXED` `w == 0`), 51 (caller only passes `STORE`/`STORE_INDEXED`), and 58-59 (`STACKOFF` `w == 0`) were not hit together in one run.
