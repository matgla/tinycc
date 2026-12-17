# source/opt/ssa/dce/dead_global_stores.c

## `dce_dead_global_stores`

- hash: dce9cac7e5
- status: draft
- report: none
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Within one basic block, turns a STORE / STORE_INDEXED to a global into a NOP when a later store in the same block writes exactly the same bytes and nothing in between can read them; returns the number of stores removed.

**Needs.**  Line numbers are those of `source/opt/ssa/dce/dead_global_stores.c` as in code.md.
1. Only stores to global bytes are tracked; a store or read whose target is a stack slot or a vreg is not mistaken for a global one (and a global one is not taken for a stack one).
2. A store is tracked only with a known address and a known non-zero width. Anything else (unknown pointer, STRUCT, FUNC, unresolvable base) drops all pending stores. The width must be the width the code generator really stores.
3. The earlier store is removed only if the later one writes exactly the same bytes: same address, same width.
4. Every read between the two that can touch one of the pending bytes drops that store from the pending list: every operand position that reads memory (src1, src2, the MLA accumulator), LOAD_INDEXED / LOAD_POSTINC through a base, and a read at a run-time index covers the whole object (or section).
5. No memory-reading operand sits in a position the pass does not look at (the fourth operand of UMAAL, SMLAxx, FMA, FMS, FNMS, SELECT).
6. Any instruction with side effects or a branch between the two (call, asm, setjmp, block copy, memory write by a post-increment op, return, jump) drops all pending stores; a store through an unknown pointer too.
7. Two references to one object compare equal. With a linker address they are compared as addresses; without, by `Sym *`. This needs one `Sym` per object while it has no ELF address (undefined extern, weak) and one `Sym` per object when two names (asm label, alias) share it.
8. A weak or interposable symbol is never assumed distinct from an addressed one, and an addressed reference is never assumed disjoint from an unaddressed one.
9. A vreg that resolves to "global + offset" really always holds that address: single definition, TEMP, only LEA / ASSIGN / ADD,SUB with an immediate on the way, offsets accumulated without wrapping.
10. The offset of an indexed access with an immediate index is the byte offset the generated code uses (sign, shift by the scale).
11. A volatile store is neither removed nor allowed to remove another store; a removed store must not have been the only read of a volatile.
12. The earlier and the later store are on one linear path: no entry into, and no exit out of, the middle of the range scanned (basic-block ranges may be stale, indirect-goto labels, asm goto).
13. A full pending table (32) only loses opportunities, never correctness.
14. After a store is NOPed the use lists are brought up to date.

**Checked by.**
1. 235-236 and 252-253, 257-258 (store), 144-145, 160-161, 165-166 (read), 189-190, 195-196 (indexed); caller 371-372.
2. 243-245, 262-264, 209-210 (width 0 gives -1), 231 (STORE_INDEXED width from the value, as the generator does; flat/memory/global_base_share.c: gbs_get_store_symref refuses a dest/value btype mismatch), 373-375 and 316-317, 337-338 (-1 clears pending).
3. 382-385 (same width, overlap, same offset, same kind of address, same section or same `Sym`); 392-394 drop any other overlapping store without removing it.
4. 304-331 (src1, src2, accum, k == 2 exact overlap through gs_overlaps 78-89, k == 1 through gs_may_be_same_object 68-75); 332-352 (indexed loads); 316-317 (-1 reads flush).
5. ir/regalloc_entry.c: UMAAL, SMLAxx and FMA are made after `tcc_ir_ssa_opt_run` (comment at line 3421 / 3428); SELECT's fourth operand is the condition immediate (ir/tccir.h: tcc_ir_op_get_cond). MLA is read at 310-311.
6. 361-364 (every op with side effects, branches and returns included, drops pending: rewrite.c: ssa_opt_has_side_effects), 373-375, 316-317, 229-230.
7. NOTHING for the case "two `Sym`s, no address": see Tried (known bug dead-global-stores-split-undefined-extern.md). With an address (defined in the unit): 46-63 and 78-89 compare addresses, so asm label and alias of a defined variable are right.
8. 55-59 (no address for undefined, COMMON, ABS, weak), 72-73 and 85-86 (address against no address: may alias).
9. 98-102 (TEMP, def_instr, def_count), 104-121 (LEA / ASSIGN / non-lval STORE of a symbol), 122-134 (ADD / SUB with an immediate), 135-137 (anything else, hop limit); stack bases 195-196, 257-258.
10. 211-218 (imm64 is sign-extended, shifted as uint64); the ARM fusions always make scale 0 for an immediate offset (arm/ssa_opt_arm.c: fuse_*_through_add_imm).
11. 229-230, 237-238 (-1: neither removed nor killing), 387 (dce_instr_reads_volatile). Weak: for a STORE_INDEXED the value operand is tested only through a vreg (dce_common.c:22-25); not reachable, see Open.
12. 361-364 flushes at every branch/return/asm goto/setjmp, so the result does not depend on the leaders of the CFG; also 292 (pending is per block) and ir/cfg.c 235-290 (jump, switch and indirect-goto labels start blocks).
13. 398 (only the append is skipped); the kill and drop loop 377-397 runs first.
14. 388 calls ssa_opt_nop_instr (rewrite.c:22-52); ssa/dce/dce.c:51-70 rebuilds all use lists after any change.

**Tried.**
- 7 (known bug): `out/k1.c` (variadic f, two block-scope `extern int g`, g defined after f) is judged hit: -O0 5, -O1/-O2/-Os 3; same as docs/bugs/dead-global-stores-split-undefined-extern.md. `out/k2.c` (not variadic, file-scope extern before f): same, g already has an ELF symbol.
- 7 (asm label): `out/a1.c`, `b1.c`, `b2.c` (`extern int a __asm__("g")`, g defined after f, or in a top-level asm): the store is kept (both names have the same address); unclean, gcc -O2 prints 7 for them. `out/l4.c`, `l5.c` (the same, f variadic, so g has no address when the pass runs; l5 reads through a volatile): IR shows this function removes the store (checked with TCC_DISABLE_PASS=ssa:dce:global_store); verdict unclean (clang agrees with tcc -O0 = 5, gcc -O2 = 7), so no report. Same class as global-store-dse-ignores-alias-symbol.md.
- 7/8 (weak): `out/a2.c` (weak g, weak alias a): this function removes the store; unclean (gcc prints 3). A weak alias may bind to another definition at link time, so not a defect.
- 3: widths and overlap: `a3.c`, `c2.c`, `d1.c`, `d2.c`, `l3.c`, `n1.c` (byte, half, word, 64-bit, union views, packed struct, bit-fields, _Bool, float/double): same. A generator (`gen.py`, seeds 1-4: `q1.c`-`q4.c`; 14 functions each of random 1/2/4/8-byte stores and reads in two unions plus scalars, run-time-index reads and stores): same, 67 of 84 lines ran, kills and partial overlaps both ran.
- 4: reads through pointers: `c1.c`, `e1.c`, `e2.c`, `i1.c`, `m1.c` (negative offsets, run-time index reads with shared base, p[i], byte reads of a word, far-apart globals > 4 KiB and > 64 KiB, two sections): same. `n2.c` (uintptr_t arithmetic, p -= 8, struct member addresses): same. `g1.c` (MLA with a global as accumulator, store through a pointer parameter that is `&g`), `g2.c` (memcpy, memmove, memset, struct copy): same.
- 6: `c4.c` (asm volatile with "m"(g), "memory" clobber, pointer passed through asm), `h3.c` (setjmp/longjmp, computed goto into the middle of straight code, switch fall-through), `h1.c` (loops, unrolled at -O2, stores and reads of the same global in the body): same.
- 11: `c3.c` (g = v where v is volatile, volatile read through a cast), `a4.c`: same (in a4 the stores never became pending: a function with a volatile access makes every base-shared STORE_INDEXED look volatile, so it only shows the guard is conservative). IR of `v1.c` / `v2.c` (volatile globals, arrays, struct members, extern, casts; dumped but not judged: output cannot show a dropped volatile store) keeps every volatile store.
- 1: `h2.c` (address-taken locals, local arrays, VLA, static locals, `*p` into a local): same; `ran` line 372 (stack store) here.
- 12: `h3.c` as above; no program made a label sit in the middle of a range, because the CFG makes every label a leader.
- 9: `n2.c`, `m1.c`, `i1.c` as above: same.
- 13: `l2.c` (40 stores to one array before and after a read, up and down): same.
- 2: `j1.c` (_Complex float/double globals: copied by memcpy calls, so the call flushes): same.
- Lines never run by any program: 284 (no CFG), 317-323 (a direct read that is "whole object": cannot happen, `gs_classify_read_op` returns 0, -1 or 2), 344-350 (LOAD_INDEXED with an immediate index and an overlap), 372-375 in most files, 393 in some.

**Open.**
- LOAD_INDEXED / LOAD_POSTINC reads with a TEMP base and an immediate index (lines 344-350) never ran with a pending overlap: global_base_share rewrites only stores and symref_prop folds the other offsets into `sym+addend`, so the read side of the indexed path is attacked, not guarded. LOAD_POSTINC is made after SSA, so lines 333-352 are dead for it.
- Condition 11 for a STORE_INDEXED whose value operand is itself a volatile deref (not a vreg): `dce_instr_reads_volatile` does not see it (dce_common.c:18-27). Not reached: the front end always loads a volatile into a temp first and a function with a volatile access refuses every unmarked STORE_INDEXED (lines 229-230). Not shown to fail; not tried with a path that sets the non-volatile mark on a base while the value is a volatile lvalue.
- Alias by asm label: with an undefined target this function drops a store that a read through the other name needs (l4.c, l5.c); gcc -O2 does the same, so no judged hit and no report. The fix belongs with the known one: one `Sym` for one ELF symbol (canonical_global_sym merges only by token).
- Custom-section variables with initialisers (`section(".mydata")`, l1.c first version) read zeros under tcc -O0 while the hosts read the initial values: a verdict "o0", probably a loader or linker-script matter of the test machine (renaming the section to `.data.mine` removed it); not looked at further, not about this function.
- Stale CFG: ranges come from a CFG that the SSA driver never rebuilds after a branch fold; argued safe through 361-364, not shown by a program.
- All 84 lines reviewed; weak coverage only for the lines named above.

## `gs_ref_locate`

- hash: 9cdefac577
- status: draft
- report: dead-global-stores-split-undefined-extern.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills r->shndx/off/has_addr from the ELF symbol when it is defined, non-weak and in a real section.

**Needs.**  1. r->sym, r->off set by the caller.
2. has_addr=1 only if the symbol has a final section and value.
3. Two refs with has_addr=1 in one section are the same bytes iff offsets overlap.
4. Refs without has_addr are compared by Sym, so one object must have one Sym.

**Checked by.**  1. every caller sets sym/off first.
2. lines 50-59 (null, UNDEF/COMMON/ABS, section range, weak).
3. line 61 adds st_value; value is final once the symbol is defined.
4. NOTHING (open report).

**Tried.**  out/sa3.c: two strong aliases of one object (extern alias after x). tcc differs from gcc -O2, but the hosts disagree, so the judge says unclean. Unjudged. out/ov2.c: same.

**Open.**  Alias pairs where only one side is defined are conservative (mixed has_addr returns overlap). Two undefined distinct Syms for one object is the open report.

## `gs_may_be_same_object`

- hash: 4ed0dc80ba
- status: draft
- report: dead-global-stores-split-undefined-extern.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Whether a whole-object (unknown-index) ref may touch the same object as another.

**Needs.**  1. Mixed has_addr answers yes.
2. Both with addresses: same section means possible (over-approximation).
3. Neither: same Sym.

**Checked by.**  1. line 72.
2. line 71.
3. line 74, the same gap as the open report (distinct Syms, one object).

**Tried.**  ix1.c (`arr[i]`) and ix2.c (`int *p = arr + 1; p[i]`) did not reach it: at ssa:dce the variable-index LOAD_INDEXED has the symbol itself as base. Rework (2026-12-10): a base copy that survives to the last ssa:dce, `T5 <-- GlobalSym [ASSIGN]` then `T6 <-- T5 LOAD_INDEXED P0` (the address returned by a static inline function, `get()[i]`), reaches it: out/g2.c (a store to arr[k], then get()[i] on the same array): same, line 71 ran (both with addresses, same section: the store is kept); out/g4.c (weak `wa[8]` / `wb` against a strong array: a weak symbol has no address, gs_ref_locate line 61): same, lines 72-74 ran (mixed has_addr, and neither with the same Sym), so all 6 lines ran over g2 + g4; out/g3.c (externs defined after the functions): same, line 71 only (deferred bodies are compiled after the definitions, so they have addresses).

**Open.**  Weak-alias pairs: both have_addr 0 and distinct Syms give no, hosts disagree on such programs so none was judged.

## `gs_overlaps`

- hash: ee36a484ff
- status: draft
- report: dead-global-stores-split-undefined-extern.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether the byte ranges of two exact refs overlap; yes whenever the address knowledge differs.

**Needs.**  1. Mixed has_addr answers yes.
2. Different sections or different Syms answer no.
3. Range test uses off and width of the same base.

**Checked by.**  1. line 85-86.
2. lines 82-83, 87-88; the Sym test shares the open report's gap.
3. line 89; no overflow, widths are 1..8 and offsets int64 from 32-bit values.

**Tried.**  out/ov2.c: partial overwrites via ptr+const and struct members; same. Lines 83-88 did not run.

**Open.**  Both-address branch with different sections never run.

## `gs_resolve_global_base`

- hash: d06c605dcf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows single-def TEMP copies and add/sub of constants back to a non-lval symbol address, summing the offset.

**Needs.**  1. Every vreg on the chain has exactly one def, so its value is fixed.
2. LEA/ASSIGN/non-lval STORE copy the address unchanged.
3. ADD/SUB with an immediate only moves the address by that constant.
4. The chain is bounded.

**Checked by.**  1. lines 100-102.
2. lines 104-120 (src not an lval).
3. lines 122-132 (src1 not lval, src2 imm). SUB of INT_MIN would overflow int d (line 128), not reachable from C offsets.
4. line 97.

**Tried.**  out/ov2.c: p = arr+3, q = p-1 chains; same.

**Open.**  Does not check that the ADD's src1 is a pointer (not an integer); an integer-plus-sym-address can only be a pointer anyway.

## `gs_classify_read_op`

- hash: 0262bbb960
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a read operand: 2 exact ref, 0 not global, -1 may alias any global (flush).

**Needs.**  1. Non-lval operands read no memory.
2. Unknown width or symbol gives -1.
3. STACKOFF and LEA-of-stack are not globals.
4. Anything unresolved gives -1.

**Checked by.**  1. line 144.
2. lines 149-153, 171-172.
3. lines 160-166.
4. lines 180-182.

**Tried.**  out/ov2.c same; lines 150, 153, 172, 180-182 did not run (all conservative returns). out/ov1.c (f1: `p = buf + 8; *(unsigned *)(p - 4) = v; p[-3] = 0x11;` then byte reads of buf[4..7]) is `irexec` at -O1 (ssa:cprop): the known bug docs/bugs/symref-cse-drops-unsigned.md (buf[4]/buf[5] become `T0***DEREF***` loads that lose is_unsigned, ldrsb in the code), not this file.

**Open.**  Reads with sym operand but struct btype return -1: fine.

## `gs_classify_indexed`

- hash: e0550db2c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies an indexed load/store as stack (0), whole-object ref (1), exact ref (2), or unknown (-1).

**Needs.**  1. Stack bases give 0 only if proven stack.
2. Base resolves to a global sym+offset.
3. A non-immediate index gives a whole-object ref, width 0.
4. Exact offset = go + (idx << scale) with known width.

**Checked by.**  1. lines 189, 195.
2. line 199.
3. lines 202-207.
4. lines 209-217 (scale read only if immediate; a non-immediate scale is treated as 0, line 213: NOTHING).

**Tried.**  ix1.c (verifier: `arr[2]`, `hs[1]` around `arr[i]`): same, the immediate-index path 209-217 ran; the non-immediate branch 203-207 ran in no program. Only line 213-214 is suspicious.

**Open.**  A non-immediate scale operand with an immediate index yields sc=0. Not tried: needs IR from a pass; not found to occur.

## `gs_classify_store`

- hash: 6b2d0ee4b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Classifies a store: 0 stack, 2 exact global ref, -1 unknown (volatile, unresolved pointer).

**Needs.**  1. Volatile stores are never killed or killing.
2. Unknown destination gives -1.
3. Stack gives 0.
4. Width known.

**Checked by.**  1. lines 229, 237.
2. lines 241-242, 272-274.
3. lines 252-258.
4. lines 244, 263.

**Tried.**  out/ov2.c same; lines 230, 236-238 did not run.

**Open.**  Volatile path not exercised.
