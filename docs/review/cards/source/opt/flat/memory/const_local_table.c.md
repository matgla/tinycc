# source/opt/flat/memory/const_local_table.c

## `tcc_ir_opt_const_local_table`

- hash: 822772d8b1
- status: draft
- report: known-bits-call-ignores-indexed-stack-address.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  A frame array or struct that is only filled by constant stores (after an optional zero `memset`) and then read has its
address TEMPs rewritten to a `.rodata` image of the final bytes; if every direct load also finds its constant store, the stores
(and the memset) are deleted.

**Needs.**
1. The function has no inline asm, setjmp, nested-function frame sharing or relaid frame (386).
2. Nothing writes the object but the constant stores of the one run: no direct store of a non-constant, no store through a TEMP
   holding its address, no STORE_INDEXED / STORE_POSTINC with that TEMP as base, no call or asm that gets the address.
3. The address never escapes: not stored, passed, compared, converted, or moved into a VAR/PARAM; every derived TEMP is tracked.
4. A TEMP holds addresses of one object only; a pointer one past the end counts for the object that ends there.
5. The object's extent is right: start 4-aligned, size the largest recorded at that start, and the stores stay inside it.
6. The run (zero fill + stores) is contiguous and every byte of the object is written; the image is the last value written per byte.
7. A word with a relocation is written once and whole; narrower or overlapping stores over it decline.
8. The zero fill is one `memset` of the whole object, once, before all stores, with its PARAMs inside the run and no other call's PARAM.
9. Every reader of the image reads after the stores (no read before the run is defined; scopes sharing a slot do not interleave).
10. Folding a direct load takes the value of the last store of the same slot, width and type that reaches it in one block, with no
    overlapping later store; a narrow load takes only values both extensions agree on.
11. The load's dest is a TEMP; a volatile access is never folded.

**Checked by.**
1. 386 (frame_relaid, inline_asm_count, returns_twice, shared with nested); setjmp via SETJMP op also by 386.
2. direct non-const store: 596-599 (k==0 -> bad); store through lval TEMP: 612-613; call/other use of the address: 626; volatile: 216,
   593-595; STORE_INDEXED / STORE_POSTINC base: NOTHING (a non-lval TEMP at operand 0 is skipped, 608-615) -> const-local-table-ignores-store-indexed-base.md.
3. 622-626 (only ASSIGN/ADD/SUB into a tracked TEMP continue; a VAR dest is never tracked), fixpoint 509-558, `changed` bail 551-558.
4. 537-546, 77-90.
5. 405-415 (extent from frame_objs, `lo & 3`), 223 (store inside hi).
6. 683-733 (contiguity check, `written[]`).
7. 224-234, 709-712.
8. 473-499, 681, 688-701, 479-482.
9. NOTHING (a read before the run is only UB-free if a loop re-executes the run; the image holds the same constants then, which holds
   because every store is constant and the run has no branch). Attacked, not guarded (e1.c, e2.c).
10. 296-338 (found_j scan, overlap scan, same block and no join), 307-313.
11. 357 (apply path), 296 volatile via 216; the non-apply call at 655 does not check the dest (rewrite happens in the probe, 361-380).

**Tried.**
- 2: `__atomic_fetch_add(&t[i&3])` (d1.c): wrong at -O1+, but not this pass (changes nothing); the cause is known_bits, see 
  known-bits-call-ignores-indexed-stack-address.md (plain noinline `bump(&t[i&3], x)` in d2.c shows it too).
- 2: write through `char *`, `short *` cast, `int *p = t + k`, memcpy into the table, struct copy then store, `volatile` table, loops
  with `p++` (c2.c, c3.c, f1.c, f2.c): same (the address goes into a VAR or a call PARAM and the object is marked bad).
- 5/6: `{k,2,3,4}` in a loop, two scopes with equal slot and different size, `goto` into the middle of the run, read before the run in a
  second loop iteration (e1.c, f1.c): same.
- 7/10: long long, unsigned long long with 0xFFFFFFFF, double, float, union float/int, function-pointer and symbol-address tables, signed
  char/short/unsigned char values at the 0x80 edge (a1.c-a4.c, e3.c): same.
- 8: memset + stores, memset at an offset, memset twice (e2.c, e4.c, e5.c): same except the STORE_INDEXED case below.

**Open.**  Both new bugs in the report line: the first is this function (STORE_INDEXED base, reached after `mem_inline` turned memset
into indexed stores and the pass ran again; also e6.c, f3.c); the second is in known_bits.c. The non-apply `clt_fold_reads(..., 0)` (line 361-380) rewrites the loads it can fold
even when a later load fails (the first loop is guarded by `apply`, the second is not); every single rewrite is correct on its own, so I found no
wrong code, but the probe is not side-effect free. STORE_POSTINC and other late-created memory ops are not reachable at this pass
(it runs before the ARM fusions) except via mem_inline's STORE_INDEXED. Not reviewed: the lines 1-382 helpers `clt_*` were read only where they decide a condition (lines 1-64, 92-125, 280 comments skipped); the image dedup in `bci_image_sym` (block_copy_init.c) was read, not attacked.
- 2026-12-04 (Claude Opus 5.5): body changed (f0a41ae99d -> 822772d8b1) by cedb0614be: operand 0 of STORE_INDEXED / STORE_POSTINC counts as a write through the object's address (Needs 2; const-local-table-ignores-store-indexed-base, closed); cece2109f6: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque).
- 2026-12-04 (Claude Opus 5.5): `const-local-table-ignores-store-indexed-base.md` closed: fixed by cedb0614be; its test 991_clt_store_indexed_base.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `clt_find`

- hash: 3919283969
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the first object whose [lo,hi) contains `off`, else -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_find_addr`

- hash: 42a01fa26f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Object an ADDRESS at `off` points into: the containing one, else the one ending exactly at `off`; if both exist, returns the containing one and marks every other object ending at `off` bad.

**Needs.**
1. Objects that are adjacent in the frame are all in `objs`, or none is mistaken for the end of another.
2. When the containing object wins, the object ending at `off` is marked bad (a pointer may be indexed back into it).
3. Every object whose hi == off other than the winner is marked bad (not only the first).

**Checked by.**
1. NOTHING in this function; the frame layout leaves a guard gap between objects (dump of p4.c: int t[4] at -70024..-70008, next object at -70004), and candidates are built from every address operand. A gap of 0 would break it.
2. line 82-87.
3. line 82-87 loops over every j.

**Tried.**  1. p4.c (a 70000-byte char array, not a candidate, declared before the table, address taken): lines 84-87 never ran, layout has a 4-byte gap, so no collision. p5.c nested scopes with different-size tables sharing a slot: same.

**Open.**  Whether any frame layout (-fstack-protector, packed chars, VLA) places two frame objects with hi == lo of the next; not found.

## `clt_is_temp`

- hash: 93a8fe477a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when `vr` is a non-negative TEMP vreg.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_temp_obj`

- hash: 5e0f4348f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Object tracked for the TEMP `vr`, or -1 (not a TEMP, or position beyond the table).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_temp_add`

- hash: daa09e8190
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records TEMP `vr` as holding an address in `obj`: 1 new, 0 same, -1 other object / not a TEMP / out of table (the caller marks both objects bad).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_store_width`

- hash: 1ab2fbc68d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte width of a store/load operand (8 if 64-bit, 1/2/4 for INT8/INT16/INT32/FLOAT32), 0 for anything else (struct, func).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_direct_frame`

- hash: cd43373926
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when `op` is a STACKOFF local operand with no vreg and not LLOCAL (the slot itself or its address).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_operand`

- hash: 707d99dbd4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fetches operand k (dest, src1, src2, MAC accum) of q if the op has it.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_addr_operand`

- hash: 0431022341
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 or 2 when q (LEA/ASSIGN/ADD/SUB) puts a frame address (a direct, non-lval frame operand in src1, or in src2 of an ADD) into a non-lval TEMP, else 0.

**Needs.**
1. Dest is a plain TEMP (a VAR/PARAM dest is not tracked, so the address must not be recognised as tracked).
2. For SUB only src1 counts: `x - &slot` and `&a - &b` do not look like a derivation of src2.
3. The operand returned is the one holding the address.

**Checked by.**
1. line 187.
2. line 195 restricts src2 to ADD.
3. lines 190-202.

**Tried.**  `&a - &b` and an address into a VAR: reasoned through the classify loop (an address operand not recognised here marks the object bad, line 'objs[ob].bad = 1'). No program.

**Open.**  nothing

## `clt_const_store`

- hash: a2b57642c0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the object a q writes with a constant (IMM32/I64/F32/F64, or a word-aligned SYMREF) through a direct, non-volatile frame slot, entirely inside the object; else -1.

**Needs.**
1. q is a STORE to a direct frame lval, not volatile.
2. The offset is in a tracked object and off+width stays below hi.
3. The width is known (1,2,4,8); struct/other gives 0.
4. The source carries no vreg, is not lval or local (a real constant).
5. A SYMREF only as a whole aligned word with a symbol.
6. Overlapping objects: the first containing object owns the store.

**Checked by.**
1. lines 213-216.
2. lines 218-224.
3. line 223.
4. line 226.
5. line 231.
6. clt_find returns the first match; consistent for stores and loads (both use clt_find), and a store attributed to another object never is seen by this one's scan.

**Tried.**  6. p5.c / p6.c nested scopes with tables of different size reusing a slot: same (the overlap checks in clt_store_for_load see every store attributed to the object; reads and writes of a shared offset go to the same object).

**Open.**  A table in a shared slot where object A (first in objs) is folded while an overlapping B's direct load relies on B's stores: reasoned out as consistent, not proved.

## `clt_load_operand`

- hash: 7f7c6c1841
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when q is a LOAD whose src1 is a direct frame lval (a read of the slot's own bytes), with the slot.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  -

**Open.**  nothing

## `clt_load_width`

- hash: a159352784
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Width of a direct load: 4 (8 if 64-bit) for a FUNC type, else clt_store_width.

**Needs.**
1. Width equals that of the store that carries the same slot bytes (FUNC pointers are stored as INT32).
2. Unknown/struct gives 0 so no fold.

**Checked by.**
1. clt_copy_value_type lets INT32 and FUNC pair.
2. clt_store_for_load line 292.

**Tried.**  p7.c function-pointer table read directly (fp[1](k)): same.

**Open.**  nothing

## `clt_copy_value_type`

- hash: 955869cf0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  1 when a value taken from a store's source may be used as the result of the load: same btype and width, or both non-64-bit machine words (INT32/FUNC).

**Needs.**
1. float and int views of the same bytes never pair (FLOAT32 vs INT32, FLOAT64 vs INT64 via 64-bit branch).
2. 64-bit only with identical btype.
3. Narrow types only with the same btype (signedness is covered by the caller's value range test).

**Checked by.**
1. line 276-278 (FLOAT32 is not a word).
2. line 274.
3. line 272 plus clt_store_for_load lines 307-312.

**Tried.**  p7.c union int/float, double/long long, long long halves: same, never folded across types.

**Open.**  nothing

## `clt_store_for_load`

- hash: 766fbd4b94
- status: draft
- report: sl-forward-computed-goto-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Finds the one constant store whose value a direct load can take: the last same-offset/width/copyable-type store, no later overlapping store, in the same basic block before the load with no join between or at it; returns 1 and the value.

**Needs.**
1. Load width known.
2. The chosen store is the LAST write to the loaded bytes, of any width or type.
3. A narrow load gets a value both extensions agree on.
4. The store executes before the load on every path: store before load, one block, no JOIN between or at the load.
5. No other entry into the range (computed goto, asm goto, switch table).
6. No store of non-const value to the slot (the object would be bad).
7. Nothing else writes the object between (calls, pointer stores).

**Checked by.**
1. line 292.
2. lines 296-316 skip candidates with `continue` but the overlap scan 319-328 covers every later const store; an earlier compatible store is accepted only if no later overlapping one.
3. lines 307-312.
4. line 333-334.
5. NOTHING: a label reached only by `goto *p` is dropped by dce before this pass runs, so no JOIN remains (p2.c). The fault is already present with const_local_table disabled, in flat store-load forwarding; known report sl-forward-computed-goto-label.md.
6. classify loop lines 583-603 in the caller.
7. caller: any address escape marks bad.

**Tried.**  5. p2.c: struct table `{&&L1,&&L2}` on the frame, store s.x=1, goto *tgt[sel], L1: s.x=5, L2: load -> hit (52 vs 12) but with TCC_DISABLE_PASS=const_local_table the IR still forwards 5 (dump: compact_nops_pre_slfwd/escape_copy_call), so the miscompile is the open sl-forward report, not this pass. p6.c, p7.c (unions, narrow/unsigned/signed, floats, 64-bit, fn ptr tables), p8.c loops: same.

**Open.**  A hidden entry that this pass sees but the flat passes before it do not has not been shown.

## `clt_fold_reads`

- hash: 33943d9bd8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Checks that every direct load of object `ob` has a single matching constant store (returns -1 otherwise) and, with `apply`, rewrites each load to take that store's value; returns the number folded.

**Needs.**
1. Every load of the object's bytes is a plain load into a TEMP (not an lval dest).
2. Every one of them has a store from clt_store_for_load.
3. The check pass (apply=0) and the apply pass see the same loads (the apply pass does not re-check after earlier rewrites).
4. The rewrite keeps the dest and the operand layout (src2 slot preserved).

**Checked by.**
1. lines 355-358 (apply) and ... the second loop checks only store_for_load (line 369), the TEMP/lval test only in the first loop.
2. lines 357, 369.
3. NOTHING besides the fact that the rewrite only replaces operand_base for loads already checked; if apply=1 is called without a prior apply=0 pass the lval/TEMP dest test is skipped. The caller always does both (lines 657, 686).
4. lines 371-377.

**Tried.**  3. p6.c, p7.c: loads folded, same output. No program reaches a non-TEMP load dest.

**Open.**  A direct load into a VAR/lval dest with !has_addr: first loop returns -1 so the object is kept; not run (fold false).

## `tcc_ir_opt_const_local_table_ex`

- hash: e0d208597d
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial pass wrapper that returns 0 when `clt_disabled()` is set and otherwise runs `tcc_ir_opt_const_local_table(ctx->ir)`.

**Needs.**  None beyond the types (`ctx != NULL`).

**Checked by.**  `const_local_table.c:798-800`.

**Tried.**  Trivial (3/4 lines executed across all judged tests).

**Open.**  Nothing.
