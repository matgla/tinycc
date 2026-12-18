# source/opt/ssa/scalar/gvn.c

## `gvn_visit`

- hash: c73db0fb38
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Value-numbers one block: turns a pure ALU/LEA/SETIF/narrow-widen ASSIGN/pure-call instruction into an ASSIGN of an equal earlier result (dominator-scoped table for SSA-stable sources, per-block cache otherwise).

**Needs.**
1. The earlier result dominates the use and sits at a smaller linear position (rotated loops).
2. The destination is single-def; the earlier result is single-def.
3. Every source has the same value at both points: stable SSA values in the table; for the local cache, no redefinition, store, call or alias write in between.
4. The key identifies the operation completely: op, operand tags, lval flags, widths, signedness, barrel annotation.
5. Volatile operands are never numbered.
6. Widths (is64) agree; fusion shapes (barrel / MLA) are not un-fused.
7. Use lists are updated after the rewrite.
8. A store through a pointer kills local entries that read the stored location, including an address-taken PARAM read as a plain vreg.

**Checked by.**
1. gvn.c 1133 (table), 1072 / local path via gvn_local_invalidate (cache is block-local); gvn_try_* have own def_idx tests.
2. 1006, 1001, gvn_src_class (c==0 only for the table).
3. gvn_src_class 270 + gvn_local_invalidate 313 (dest kill, call flush); NOT for 8.
4. 1011 (ZEXT widths), 1061-1067, 995; operand btype/signedness of lval operands: NOTHING (see Tried).
5. 1048-1052, 856-860.
6. 1072, 1133.
7. 1082-1091, 1180-1191.
8. NOTHING: gvn_local_invalidate 335 only kills entries with an lval operand. Reported.

**Tried.**
4. union views `x.s + 1` / `x.u + 1`, `p->s * k` / `p->u * k`: the frontend loads into temps first, the local path never ran (out/a1.c, a2.c, same).
Wide ZEXT/UMULL/MLA/SETIF keys with differing signedness and widths: out/d1.c, same (local path not reached).
Address-taken VAR `v` with `*gp = 100` between: out/c1.c g, same.

**Open.**  The local cache path ran only for address-taken PARAM sources (m1.c, d2.c); with lval ALU operands no program reached it at -O2. gvn_try_pure_call argument stability and gvn_subst_64bit were not reviewed.

**Fix reviewed** (Claude Opus 5.5, 2026-12-04; 61d2b09fc9): `gvn_local_invalidate` also kills an entry keyed on a plain read of a PARAM whose addrtaken flag is set, on any store-like or aliasing write. Uses the precise addrtaken flag rather than param_mutated (which also counts pointee writes; left open as gvn-param-mutated-counts-pointee-writes). Correct.

## `gvn_try_pure_call`

- hash: cf41637ce4
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03; refreshed 2026-12-18
- kind: rewrites

**Says.**  For a call to a "pure" runtime helper it looks for an earlier call of the same helper with the same
arguments in the dominator-scoped table; when there is one it replaces every use of this call's result with the
earlier result and NOPs this call and its parameter pushes, otherwise it numbers this call and returns 0.

**Needs.**
1. The callee returns a value that depends only on its arguments: it reads no memory, writes nothing, has no other effect, so two calls with equal arguments are interchangeable.
2. Both calls name the same function.
3. The call takes one or two arguments and no third.
4. The result is a fresh TEMP vreg with a single definition, so all its uses can be redirected.
5. The earlier call's result vreg is a TEMP defined once, in a block that dominates this call.
6. Each argument of this call names the same value as the argument of the earlier call in the same position.
7. Between the two calls nothing changes a value that an argument reads from memory or from a non-SSA vreg, and no control enters the stretch from outside.
8. No argument read is a mandated (volatile) access, so no access is elided.
9. No argument is a local lvalue (a frame slot) whose value the pass cannot track.
10. Every use of this call's result is dominated by its definition.
11. Each argument names the same kind of thing (a value, not an address) and is read at the same width and signedness.

**Checked by.**
1. NOTHING — 545 calls `gvn_pure_callee` (gvn.c: 475-489), which tests only the callee's *name* against the two tables in purity.c: 51-77; nothing tests the symbol.
2. 608-611 and 634 — the callee `Sym` is part of the key.
3. 558-567.
4. 548-554.
5. 612-613 and 618; the scope is the dominator subtree (`gvn_scope_push`, gvn.c: 180-192, and `opt_ssa_domwalk`, gvn.c: 1655-1695).
6. 600-605 and 608-611 through `gvn_operand_key` (gvn.c: 133-153): tag, vreg, immediate or pool index, sym, addend.
7. 581-593 sorts the arguments and 614-616 calls `gvn_pure_call_args_unchanged` (gvn.c: 498-536), which refuses a jump target, the store/call/asm/VLA/setjmp ops and any instruction whose dest vreg is an argument's vreg; op_props.c: 107-143 also marks `CALLARG_STACK`, `INIT_CHAIN_SLOT`, `VLA_SP_SAVE`, `VLA_SP_RESTORE` as writing memory and `BUILTIN_APPLY*` as non-local, and the list at gvn.c: 511-524 does not name them: NOTHING for those five.
8. 583-589.
9. 583 (`irop_is_llocal`).
10. 618-620 (`ssa_opt_can_replace_all_uses`, `ssa_opt_replace_all_uses`).
11. NOTHING — `gvn_operand_key` records neither `is_lval` nor the btype.

**Tried.**
1. a1.c (a `static isnan` that writes a global) and d1.c (a `static __isnan` that reads one, with the global written between the calls): both hit at -O1, -O2 and -Os; the report is gvn-pure-call-name-matches-user-function.md.
7. a2.c (`__aeabi_d2iz` of an address-taken parameter written through `&x` between the calls) and c1.c (the same with `__aeabi_ldivmod`, two arguments): same, the store is caught at gvn.c: 515; b2.c (a real `goto` between the calls): same, the jump target is caught at gvn.c: 506; b1.c (a label only `goto *p` reaches): same, but that block is not in the CFG, so GVN never visits the second call; no program for the five ops the list misses — `CALLARG_STACK` and `INIT_CHAIN_SLOT` write the outgoing argument area and the static-chain slot, `VLA_SP_SAVE`/`VLA_SP_RESTORE` the SP save slot, none of which an argument of these helpers can name, and clang refuses `__builtin_apply`.
11. No program: every name in the two tables takes a register scalar and carries its width and signedness in the name (`__aeabi_i2d` against `__aeabi_ui2d`, `__aeabi_f2d` against `__aeabi_d2f`), and none takes a pointer, so no clean C program gives two calls of one helper arguments with the same tag, vreg, immediate and sym but a different `is_lval` or btype; c2.c, c3.c, c4.c and d4.c ran the key path with 0, 1, 2 and 3 arguments.
8. d2.c (a volatile global) and d3.c (a volatile deref): same, both return at 583-589; a volatile read returns the same value twice in a single-threaded program, so the output cannot show the elision.
9. d4.c (a local `double`): same; the local is promoted to a TEMP, so the argument is stable.
10. c2.c and d4.c: same, with the merge done at 620-624; no program where a use of the result is not dominated by the call.
Known bug, not this function: b3.c (`a << b` twice with `*p = 99` between, `p = &a`) prints 24 instead of 408 at -O1 and -O2; the dump shows `T6 <-- P0 SHL P1` NOPed by `ssa:gvn`, which is gvn-local-cache-keeps-address-taken-param-over-store.md. a3.c, a4.c and b4.c also ended "same".

**Open.**
- Only `__aeabi_d2iz`, `__aeabi_i2d` and `__aeabi_ldivmod` reach this function at -O1..-Os; `__aeabi_dadd` and the other arithmetic helpers are `FADD`/`FMUL` IR ops at that point and become calls only after GVN, so their entries were not exercised.
- Lines 563-564 (`nargs == 0`) never returned in any program: c4.c, a call with no arguments, got past them.
- Whether the fix belongs in `gvn_pure_callee` alone or in one shared test in purity.c: dse-pure-call-name-matches-static-function.md and purity-table-overrides-the-body-and-lists-modf.md need the same check.
- `gvn_pure_call_args_unchanged` scans instruction indices linearly; I found no program where the earlier call's block dominates the use, the stretch holds no jump target, and a write to an argument's memory still runs between them.
- Not read: nothing in gvn_try_pure_call (539-639, all of it); outside it I read only `gvn_alloc_entry`/`gvn_scope_push` callers, to confirm `pool_count == undo_count`.
- 2026-12-04 (Claude Opus 5.5): `gvn-pure-call-name-matches-user-function.md` closed: fixed by d8d18e8f5f + ed35e0e094; its test 991_gvn_pure_call_user_helper_names.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `gvn_try_cmp_setif`

- hash: aeaf5f6d83
- status: draft
- report: gvn-cmp-setif-reuses-addrtaken-result.md, gvn-cmp-setif-dest-is-own-operand.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For a SETIF that directly follows a CMP in its block, it looks up an earlier CMP+SETIF with the same operands, operand widths and
condition (dominator-scoped table when both operands are stable, block-local cache otherwise) and, if found, NOPs the CMP and turns the
SETIF into `dest = earlier result`; otherwise it records the pair. Returns 1 when it rewrote.

**Needs.**
1. The SETIF reads the flags of the immediately preceding non-NOP CMP of the same block, with no other flag writer in between.
2. Nothing else reads the flags of the CMP that is NOPed (no JUMPIF/SELECT/second SETIF after the SETIF uses them).
3. The two compares are the same compare: same operand tags, vregs, immediates, symbols plus addends, lval flags, both operand btypes, same condition.
4. The operand fields the key leaves out (`is_unsigned`, `is_param`, `aux`, `is_complex`, `ldbl`) cannot make two equal keys mean two different compares.
5. The operands hold the same values at both CMPs: a class-0 operand (single-def TEMP, never-written PARAM, constant, frame address) by dominance; a class-1 operand (lval, VAR, multi-def TEMP, written PARAM) by the block-local kill rules.
6. A PARAM taken for stable is not written through its address, a callee, or the static chain.
7. A volatile read (symbol, VAR, or dereference) is never numbered.
8. The SETIF's dest is a plain (non-lval) vreg.
9. The result vreg still holds the earlier SETIF's value at the later one: written once, not overwritten through its address, and not one of the CMP's own operands (the entry's key must not describe a value the SETIF destroys).
10. The earlier SETIF dominates the later one (and, in a rotated loop, is not at a later position); a block entered by `goto *p` / `asm goto` / switch is not taken for dominated.
11. The rewrite keeps the use lists right (CMP operands lose the use, the result vreg gains one).

**Checked by.**
1. 859-864 (walk back over NOPs, `op != CMP` returns 0; blocks start at every label, `bb->start_idx` bound).
2. NOTHING.
3. 873 (btypes), 884-885 + gvn_operand_key 133-154 (tag, vreg, imm, sym+addend), 891/923/925 (lval, local path only: the table path has no lval operand by gvn_src_class 303-304), 872/927/895 (cond).
4. NOTHING (key has none of the fields; `redundant_cmp.c: rcmp_operand_same` compares `is_unsigned`, `is_param`, `aux`).
5. 875-879 with gvn_src_class 291-318 and, for class 1, gvn_local_invalidate 334-376 (dest redefinition, stores for lval/addr-taken PARAM sources, flush on calls/asm/BLOCK_COPY, per-block cache); class 0 by SSA single definition and the domwalk.
6. gvn_param_scan 1289-1299 (LEA of the PARAM, dest write), 1272-1284 (SET_CHAIN / INIT_CHAIN_SLOT marks all), consumed at 314; local cache kill for addr-taken PARAM at 362-366.
7. 886-890.
8. 866-868.
9. NOTHING for a dest that is not a TEMP: 902-904 and 931-933 test `dvi && dvi->def_count > 1`, and `ssa_opt_vinfo` is NULL for a VAR or PARAM, so the guard never fires; no TEMP test (the ALU path of `gvn_visit` has one). Two bugs.
10. domwalk scope (`gvn_mark`/`gvn_reset`) for dominance; 897-898 for the rotated-loop position; same-block order for the local cache. Labels reached only by `goto *p` / `asm goto`: g1.c, g2.c (no rewrite across them).
11. 837-841 (`ssa_opt_nop_instr`, `ssa_opt_add_use_instr`).

**Tried.**
- 2: `out/t2.c`, `t3.c`, `j1.c`, `x1.c`, `x2.c`: a SETIF whose value is also tested or selected on (`if (t = a<b)`, `(a<b) ? x : y`, a second `a<b` in an `if`). Each flag consumer had its own CMP at ssa:gvn, so the NOPed CMP fed only the SETIF; no program with a CMP shared by a SETIF and a JUMPIF/SELECT could be built.
- 3, 4: `out/s1.c`, `s2.c`, `s3.c`, `c1.c`, `c2.c`, `x3.c` (the same memory or param read as signed and unsigned char/short), `k1.c`, `k2.c`, `k3.c` (64-bit and 32-bit constants that differ in sign or width). The frontend puts a LOAD, SBFX or UBFX between the read and the CMP, and 64-bit constants come as pool entries or imm32 that differ in the key, so no pair of equal keys differs in signedness: same.
- 5: `out/d1.c` (address-taken array slot read as an lval CMP operand, overwritten by STORE, `+=`, `++`), `out/l1.c`, `l2.c`, `l3.c`: killed or not numbered: same.
- 6: `out/pa1.c`, `pa2.c`, `pa3.c`, `pa4.c` (`&p` then a write through a pointer, in a branch, in a loop, `memcpy(&p, ...)`): LEA marks the PARAM, class 1, the store kills the entry: same. A nested function that writes the PARAM (`g3.c`) was rejected by clang: not run.
- 7: not attacked (a volatile operand changes only through a side effect the judge cannot see); read at 886-890 only.
- 9: found. `out/v1.c`, `out/h1.c`, `out/h2.c`, `out/h3.c` (result address-taken and overwritten by a call or a store, table and local path): hit. `out/p3.c`, `out/p5.c` (`x = x < w`, x address-taken): hit. `out/p1.c`, `p2.c`, `p4.c` (same with a non-address-taken variable or PARAM): same.
- 10: `out/g1.c` (`goto *tgt[...]` into the middle), `g2.c` (`asm goto`), `g4.c` (loop with the compare in the body, before and after it): same; g4 rewrote through the table path.

**Open.**
- The whole function (846-947) was read; the helpers `gvn_src_class`, `gvn_operand_key`, `gvn_find`, `gvn_cmp_setif_rewrite`, `gvn_local_invalidate` only where this function relies on them.
- Weak: no `same` program ran 861-863, 868, 878, 890, 907 or 934-935 (the early returns), and no `same` program ran the local-cache match at 920-928 (the local rewrite ran only in the `h3.c` hit, which reports no line list). The two found bugs both sit on the dest side, so the operand side (conditions 3 to 6) has few real attempts, mostly "same".
- Condition 2 has no line and no program that breaks it; it rests on the frontend giving every flag consumer its own CMP and on no pass before ssa:gvn merging them. ra:redundant_cmp (after gvn) does merge them, but runs later.
- Condition 4: no program built; the fields are not in the key, and an operand that differs only in them would be merged.
- Condition 7 and the volatile-pointer cases (`gvn_operand_is_volatile_deref`) are untested.
- A nested function writing a PARAM (static chain) and `IR_HZ_DEST_LVAL` / `DEST_STACKOFF` ALU or ASSIGN instructions that write a slot without being a STORE (`gvn_local_invalidate` treats only STORE, STORE_INDEXED and STORE_POSTINC as stores): not reached by any program; whether such a dest occurs before ssa:gvn is not known.
- The rewrite's dest width (836: the earlier dest's btype is used for the source) was not attacked; the value is 0 or 1.
- Budget: 39 of 40 programs used. Known bugs from README met: none (gvn-param-mutated-counts-pointee-writes is a missed optimisation, not met).

## `gvn_is_pure_alu`

- hash: 5aa0954778
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Returns whether an opcode is side-effect-free integer/boolean ALU and therefore eligible for value numbering.

**Needs.**  1. Every accepted op must be pure. 2. Its actual operand count and any third operand must be handled by the caller.
**Checked by.**  1: the exhaustive accept list at `gvn.c:65-83`. 2: `gvn_visit`, `gvn.c:1012-1014,1054-1065`; `gvn_consumer_would_cse`, `gvn.c:396-399`.
**Tried.**  All valid judged programs exercised this predicate and were `same`.
**Open.**  Nothing.

## `gvn_is_commutative`

- hash: ec8fa90731
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Looks up the opcode table's commutativity bit; a false answer only misses an optimization.
**Needs.**  None beyond the types and the `IROP_A_COMMUTATIVE` contract.
**Checked by.**  `gvn.c:89` and `op_props.c:23-60`.
**Tried.**  No program needed.
**Open.**  Nothing.

## `gvn_hash`

- hash: 100bd4cd47
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Hashes the complete lookup key into one of 256 buckets; collisions are harmless because `gvn_find` compares the key.
**Needs.**  None beyond the types; unsigned arithmetic defines overflow and the mask defines the bucket range.
**Checked by.**  `gvn.c:96-106`, with full equality at `gvn.c:164-167`.
**Tried.**  No program needed.
**Open.**  Nothing.

## `gvn_operand_is_volatile_var`

- hash: 628d1713f7
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Identifies volatile local VAR operands whose reads must not be coalesced.
**Needs.**  1. Only valid VAR intervals may be queried. 2. Non-VAR volatility must be handled elsewhere.
**Checked by.**  1: `gvn.c:114-119`. 2: SYMREF and dereference checks in `gvn_visit`, `gvn.c:1077-1083`, and `gvn_try_pure_call`, `gvn.c:613-619`.
**Tried.**  `out/gvn_local_and_volatile.c` was `same`; the dereference half ran, while the live-interval volatile branch was not reached.
**Open.**  No dynamic coverage of a volatile VAR interval.

## `gvn_operand_is_volatile_deref`

- hash: 2547d1f5fe
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Returns whether an lvalue operand denotes a volatile memory access.
**Needs.**  The operand's access metadata must carry pointee/member volatility.
**Checked by.**  The `is_lval` guard and `tcc_ir_access_is_volatile` call at `gvn.c:128`.
**Tried.**  `out/gvn_local_and_volatile.c` was `same` and ran both lines.
**Open.**  Nothing.

## `gvn_operand_key`

- hash: e23010e31b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Normalizes an operand to tag, vreg, immediate/pool identity, and resolved symbol for exact GVN keys.
**Needs.**  1. Distinct values must not compare equal. 2. SYMREF pool entries must be resolved by symbol and addend. 3. Width/signedness not represented here must be checked by users.
**Checked by.**  1: `gvn.c:136-153`, including raw F32 bits and pool indices for I64/F64. 2: `gvn.c:143-149`. 3: ZEXT's synthetic second key at `gvn.c:1040-1044`, width keys in assign handling, and `is64` checks at `gvn.c:1102-1105,1162-1164`.
**Tried.**  `out/gvn_mixed_width.c` and `out/gvn_duplicate_widen.c` were `same`.
**Open.**  SYMREF addends and I64/F64 pool-index cases were inspected but not dynamically covered.

## `gvn_find`

- hash: bd62da62f0
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Finds a hash-chain entry exactly equal to the requested expression key.
**Needs.**  1. Every key component must be compared. 2. Properties outside this key must be checked by the caller.
**Checked by.**  1: `gvn.c:164-167`. 2: definition position and `is64` at `gvn.c:1162-1164`, local width at `gvn.c:1102-1105`, and local lvalue flags in `gvn_local_eq`.
**Tried.**  `out/gvn_mixed_width.c`, `out/gvn_duplicate_widen.c`, and `out/gvn_postinc_global_cache.c` reached full equality and were `same`.
**Open.**  Nothing.

## `gvn_scope_push`

- hash: c142db7104
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Pushes a new entry at its bucket head and records enough state to restore that bucket later.
**Needs.**  1. The undo array must have room. 2. The saved slot and previous head must match the inserted entry's bucket.
**Checked by.**  1: `gvn.c:185-189`. 2: `gvn.c:182-184,190-192`.
**Tried.**  Exercised by every valid judged program; all were `same`.
**Open.**  Nothing.

## `gvn_scope_pop_to`

- hash: 0b6910b6be
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Restores bucket heads in reverse push order down to a saved undo count.
**Needs.**  The watermark must belong to the current walk and be no greater than `undo_count`.
**Checked by.**  `gvn_mark` returns the current count (`gvn.c:956-960`), the domwalk supplies that watermark, and `gvn.c:197-200` performs the reverse restore.
**Tried.**  Exercised by every valid judged program; all were `same`.
**Open.**  Nothing.

## `gvn_alloc_entry`

- hash: 4ac98e20a8
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Allocates and zeroes an entry from rewindable fixed chunks, or refuses allocation past the per-function budget.
**Needs.**  1. Chunk indexing must remain in bounds. 2. Rewound entries must be unreachable before reuse. 3. Budget exhaustion must fail safely.
**Checked by.**  1: `gvn.c:221-229`. 2: the allocation/push invariant at `gvn.c:203-211` and rewind at `gvn.c:965-966`. 3: `gvn.c:221-222` and all callers' NULL checks.
**Tried.**  Exercised by every valid judged program; all were `same`.
**Open.**  Budget exhaustion was not reached dynamically.

## `gvn_pool_free`

- hash: 8fa1a40bac
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Frees every entry chunk and the chunk vector, then leaves empty pool state.
**Needs.**  Each chunk must be owned and freed exactly once.
**Checked by.**  Allocation ownership at `gvn.c:224-227` and the loop/reset at `gvn.c:234-240`; called once per pass at `gvn.c:1348`.
**Tried.**  Exercised by every valid judged program; all were `same`.
**Open.**  Nothing.

## `gvn_param_is_stable`

- hash: a4f6e9be67
- status: draft
- report: gvn-param-mutated-counts-pointee-writes.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Returns whether a PARAM is in range and unmarked in the mutation bitmap.
**Needs.**  1. Invalid/non-PARAM positions must fail closed. 2. The bitmap must precisely include parameters whose own cell can change.
**Checked by.**  1: `gvn.c:251-258`. 2: built by `gvn_param_scan`; the known pointee-write overmarking remains open.
**Tried.**  Exercised by the arithmetic tests; all were `same`. No new program targeted the known performance report.
**Open.**  The reported pointee-write demotion remains.

## `gvn_src_addrtaken_param`

- hash: 83d695ae63
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Recognizes VREG/STACKOFF keys that read an address-taken PARAM's own cell.
**Needs.**  Both spill and plain-register encodings must count, without confusing a pointee write with a cell write.
**Checked by.**  Tag/type gates at `gvn.c:274-277` and the interval's `addrtaken` flag at `gvn.c:278`; used for all three key slots at `gvn.c:362-365`.
**Tried.**  `out/pcse_repeated_pure.c` exercised the negative path and was `same`.
**Open.**  The positive address-taken-PARAM invalidation path was not reached.

## `gvn_src_class`

- hash: c2e322590e
- status: draft
- report: gvn-param-mutated-counts-pointee-writes.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Classifies sources as unnumberable, dominator-stable SSA values, or block-local values.
**Needs.**  1. Reused local slots must be unnumberable. 2. Every class-0 TEMP/PARAM must have one total value definition and remain unchanged. 3. Memory and multi-definition values must use the invalidated local cache.
**Checked by.**  1: `gvn.c:293-302`. 2: PARAMs use the mutation bitmap at `gvn.c:313-314`; TEMPs at `gvn.c:309-311` use `def_count <= 1`, not `ssa_opt_def_total`, so a phi plus one in-place definition is **NOTHING**. 3: `gvn.c:303-315` plus `gvn_local_invalidate`.
**Tried.**  `out/gvn_phi_plus_redef.c`, `out/gvn_phi_redef_promoted.c`, `out/gvn_phi_redef_runtime.c`, `out/gvn_phi_inplace_redef.c`, `out/gvn_loop_phi_redef.c`, and `out/gvn_postinc_global_cache.c` were all `same`. Dumps showed fresh temporaries or lowering before GVN rather than the suspect phi-plus-in-place key.
**Open.**  No judged reproducer for the `def_count`/`def_total` gap; an in-place multi-definition TEMP reaching class 0 remains unverified. The known PARAM pointee overmarking is separate.

## `gvn_local_flushes`

- hash: 9f1aa4bb0b
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Decides whether an instruction must empty the block-local cache instead of using targeted store invalidation.
**Needs.**  Every call, asm, nonlocal operation, VLA/chain effect, source update, and block copy must flush; plain stores may use targeted invalidation.
**Checked by.**  `gvn.c:324-331` leaves `IR_HZ_MEM_WRITE` to the targeted path but retains the other opcode hazards; `op_props.c:91-141` supplies those hazard bits.
**Tried.**  `out/pcse_repeated_pure.c` ran the normal path and was `same`.
**Open.**  Exotic flush opcodes were line-checked rather than individually executed.

## `gvn_local_invalidate`

- hash: e1169d9e86
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Compacts the local cache by dropping entries invalidated by the current instruction.
**Needs.**  1. Global flushes must empty it. 2. Stores/address-taken writes must kill memory and address-taken-PARAM dependencies. 3. Any direct definition must kill matching sources and results.
**Checked by.**  1: `gvn.c:336-337`. 2: `gvn.c:338-366`. 3: `gvn.c:342-349,367-370`; survivors are copied without duplication at `gvn.c:372-374`.
**Tried.**  `out/pcse_repeated_pure.c` was `same` and reached the general scan. `out/gvn_local_and_volatile.c` was also `same`, but its source-level store case folded before this helper.
**Open.**  The targeted store-kill branches were not all dynamically reached.

## `gvn_local_eq`

- hash: 33c7b46fd4
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Compares all three local-cache operand keys, including each lvalue flag.
**Needs.**  No expression-changing key component may be omitted.
**Checked by.**  `gvn.c:383-385`; opcode and result width are checked separately at `gvn.c:1089,1102-1105`.
**Tried.**  No program reached this helper; equality was checked directly against the stored key fields.
**Open.**  No dynamic coverage.

## `gvn_consumer_would_cse`

- hash: 169740699e
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Predicts whether replacing one vreg would make a two-source ALU consumer match an existing dominating expression.
**Needs.**  1. The use must be a supported two-source temporary-defining ALU. 2. Substitution and lookup must use the same normalized keys, including commutativity.
**Checked by.**  1: `gvn.c:393-405`. 2: `gvn.c:410-420`, sharing `gvn_operand_key`, `gvn_find`, and `gvn_is_commutative` with the actual rewrite.
**Tried.**  No program reached this heuristic; a wrong prediction only suppresses or permits an optimization whose own guards still apply.
**Open.**  No dynamic coverage.

## `gvn_pure_callee`

- hash: 92d9a530e0
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Accepts only direct, zero-addend calls to recognized pure runtime helpers and returns their symbol.
**Needs.**  Indirect/user functions, addends, unknown names, and impure helpers must be rejected.
**Checked by.**  `gvn.c:507-518`; library-helper identity comes from `ir_opt_helper_table_name`, and both purity tables are consulted.
**Tried.**  Negative paths ran in the valid programs; all were `same`.
**Open.**  No successful pure-helper CSE was dynamically covered.

## `gvn_pure_call_args_unchanged`

- hash: 14159947e0
- status: draft
- report: pure-call-cse-ignores-direct-write-to-addrtaken-local.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Checks the exclusive interval between two pure calls for control entry or anything that changes a non-SSA argument.
**Needs.**  1. Joins, including NOP joins, must reject. 2. Every memory-writing/nonlocal operation must reject. 3. Direct definitions of every argument encoding must reject.
**Checked by.**  1: `gvn.c:536-539`. 2: stores, calls, asm, VLA and setjmp at `gvn.c:541-555`, but `TCCIR_OP_BUILTIN_APPLY_ARGS`/`TCCIR_OP_BUILTIN_APPLY` are absent: **NOTHING**. 3: `gvn.c:559-564` compares vregs only; a direct write to a non-vreg frame-slot argument is **NOTHING**, the same missing condition as the cited pure-call report.
**Tried.**  `out/gvn_apply_between_calls.c` was `rejected` because host clang does not support `__builtin_apply`; it provides no verdict. No program was spent reproducing the known frame-slot report.
**Open.**  The builtin-apply path is statically unguarded but could not be judged with the required host oracle; non-vreg direct writes remain covered by the cited open report.

## `gvn_subst_64bit`

- hash: 51a681cd54
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: rewrites

**Says.**  Replaces uses of a duplicate 64-bit definition with the earlier result and NOPs the duplicate.
**Needs.**  1. Results must differ and have equal width. 2. The survivor must be single-valued and available. 3. Phi uses must not be rewritten. 4. Use replacement must succeed before deletion.
**Checked by.**  1: `gvn.c:774-779`. 2: availability is guaranteed by the dominating/local entry callers, but `gvn.c:782` checks `rvi->def_count > 1` rather than total definitions: phi plus in-place redefinition is **NOTHING**. 3: `gvn.c:784-787`. 4: `gvn.c:788-790`.
**Tried.**  `out/gvn_duplicate_widen.c` was `same` and exercised successful substitution. The phi-plus-redefinition programs were `same` but did not reach this helper.
**Open.**  No judged reproducer for a phi-plus-in-place survivor; that unusual IR state remains unverified.

## `gvn_cmp_setif_rewrite`

- hash: 66c879e8f2
- status: draft
- report: gvn-cmp-setif-dest-is-own-operand.md, gvn-cmp-setif-reuses-addrtaken-result.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: rewrites

**Says.**  NOPs a redundant CMP and changes its SETIF into an ASSIGN from the earlier comparison result.
**Needs.**  1. The recorded result must still hold the same comparison at the rewrite. 2. It must be a stable single-definition TEMP, not an address-taken object or the CMP's own overwritten operand. 3. Use-def information must track the new source.
**Checked by.**  1: caller lookup/scope in `gvn_try_cmp_setif`; known failures are reported. 2: **NOTHING** in this rewrite; the caller lacks the required total-single-definition TEMP guard, as both reports describe. 3: `gvn.c:835-842`.
**Tried.**  No new program; the two known reproducers were not rerun.
**Open.**  Both cited correctness reports remain open.

## `gvn_mark`

- hash: 6397c54e2a
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Getter for the current undo-stack watermark.
**Needs.**  None beyond the types.
**Checked by.**  `gvn.c:959`.
**Tried.**  No program needed.
**Open.**  Nothing.

## `gvn_reset`

- hash: 07b120eb6c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Restores hash buckets and rewinds entry allocation to a dominator-walk watermark.
**Needs.**  `pool_count` and `undo_count` must denote the same live-entry stack.
**Checked by.**  The one-allocation/one-push invariant at `gvn.c:203-211`, with both resets at `gvn.c:965-966`.
**Tried.**  Exercised by every valid judged program; all were `same`.
**Open.**  Nothing.

## `gvn_param_scan`

- hash: d823526dbf
- status: draft
- report: gvn-param-mutated-counts-pointee-writes.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Builds the PARAM mutation bitmap, conservatively marking all parameters when a static chain is present.
**Needs.**  1. Address-taken parameters and direct cell writes must be marked. 2. Nested-function capture must be conservative. 3. Pointee writes should not be confused with cell writes.
**Checked by.**  1: `gvn.c:1293-1310`. 2: `gvn.c:1272-1283`. 3: the unfiltered destination loop at `gvn.c:1301-1310` has the cited known performance bug.
**Tried.**  Normal scans ran in all valid programs; no program targeted the known report.
**Open.**  The cited pointee-write overmarking remains.

## `ssa_opt_gvn`

- hash: 285f48fcb5
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Initializes per-function GVN state, runs the scoped dominator walk, releases state, and returns its change count.
**Needs.**  1. A nonempty CFG is required. 2. All static state must start clean and the table must be scoped by the domwalk. 3. Every allocation must be released on the normal return.
**Checked by.**  1: `gvn.c:1316-1318`. 2: `gvn.c:1322-1344`. 3: `gvn.c:1346-1351`.
**Tried.**  Every valid judged program ran the driver; all were `same`.
**Open.**  Nothing.

## `pcse_instr_clean`

- hash: f9c4c6d849
- status: draft
- report: pure-call-cse-ignores-direct-write-to-addrtaken-local.md
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Returns whether an instruction may occur in the scanned interval without invalidating pure-call CSE.
**Needs.**  1. Only genuinely pure callees may be treated as clean calls. 2. Allowed STOREs must be register-value definitions only, never writes to aliased frame objects. 3. Every other hazard must reject unless intentionally masked.
**Checked by.**  1: `gvn.c:1367-1370`. 2: `gvn.c:1372-1375` checks non-lval VREG form but not an address-taken VAR's frame slot: **NOTHING**, as the cited report demonstrates. 3: hazard mask and final zero test at `gvn.c:1364-1366,1377`.
**Tried.**  `out/pcse_repeated_pure.c` and `out/gvn_mixed_width.c` were `same` and exercised normal scans; the known bad case was not rerun.
**Open.**  The cited direct-write-to-address-taken-local bug remains.

## `pcse_canon`

- hash: aad32c6f83
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Canonicalizes an argument through up to eight earlier single-definition copy/load chains.
**Needs.**  1. Followed definitions must be unique, earlier, and copy-like. 2. Width and load extension signedness must match. 3. Volatile/local accesses must not be treated as stable values.
**Checked by.**  1: `gvn.c:1389-1394`. 2: `gvn.c:1395-1400`. 3: llocal/dst checks at `gvn.c:1386-1388,1397-1400`; volatile access rejection is completed by `pcse_same_value`, `gvn.c:1441-1449`.
**Tried.**  `out/pcse_repeated_pure.c` and `out/gvn_mixed_width.c` were `same`; deep canonicalization chains were not reached.
**Open.**  No dynamic coverage of the eight-step chain limit.

## `pcse_single_temp`

- hash: 641575377c
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Predicate for a TEMP with exactly one total definition; false only misses an optimization.
**Needs.**  None beyond the types and `ssa_opt_def_total` contract.
**Checked by.**  `gvn.c:1411-1414`.
**Tried.**  No program needed.
**Open.**  Nothing.

## `pcse_vreg_unchanged`

- hash: edbbb3fe50
- status: draft
- report: none
- by: Kimi K3.1 Pro, 2026-12-05
- kind: fact

**Says.**  Checks that a vreg has neither phi nor instruction definitions strictly between two positions.
**Needs.**  1. Both endpoint orderings must work. 2. Phi definitions in every entered block and instruction definitions in the interval must count. 3. Memory changes are handled separately.
**Checked by.**  1: `gvn.c:1420-1421`. 2: `gvn.c:1422-1431`. 3: `pcse_match`/`pcse_try` call `pcse_instr_clean` over the relevant interval (`gvn.c:1599-1605,1663-1665`).
**Tried.**  `out/pcse_repeated_pure.c` was `same` and exercised the instruction scan; its redefinition and phi-rejection branches were not reached.
**Open.**  Forward-region hidden-entry behavior was not separately exercised.

## `gvn_try_assign_narrow`

- hash: 339625f519
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  When a TEMP narrowing copy of a stable INT64 vreg repeats a dominating one with the same destination btype and signedness, it replaces the source with the earlier result and returns 1; otherwise it records the copy and returns 0.

**Needs.**
1. The ASSIGN takes the plain low word of src (no barrel shift or other side-table modifier changes it).
2. The dest is a single-definition integer scalar TEMP, 32 bits or narrower, and not a memory write.
3. The source operand is the value itself: no load, double indirection, symbol or complex.
4. The source is an integer pair.
5. The source holds the same value at both copies: a single-definition TEMP, or a PARAM that nothing writes (directly, through its address, from a nested function or from asm).
6. The source is not volatile.
7. Both copies convert the same way (same dest width and signedness).
8. The earlier copy dominates this one.
9. The earlier result still holds its value here (single definition) and has the dest's type.
10. The key cannot match an entry of another rule (widening ASSIGN, SETIF, LEA, ALU).
11. Use lists stay consistent after the rewrite.

**Checked by.**
1. 691 for barrel shift. `tcc_ir_zero_half64_at`, which the widening rule tests (799), is not tested here: NOTHING for it and the other side tables (no case found where one applies to a narrowing ASSIGN).
2. 696-697, 703, 706, 710. A missing vinfo (709) passes.
3. 714.
4. 718.
5. 721-722, 728; `gvn.c: gvn_src_class` and `gvn_param_scan` (LEA source, PARAM dest, any static chain). A write by asm, or an address taken without an LEA, relies on the front end emitting one of those: NOTHING in this file says so.
6. 725.
7. 731.
8. Scoped table (765; `gvn.c: gvn_reset`), 735.
9. 710 at the time the entry was recorded; type by the key (731), new operand built from dest (741).
10. 731 gives values below 0x100; `gvn_try_assign_widen` sets 0x100; the other rules use other ops.
11. 746-751.

**Tried.**
- 1: 64-bit multiply, shift and or results narrowed twice (a.c, b.c, d.c, f.c): same.
- 5, asm: `"=r"(x) : "0"(y)` on a long long param between two `(int)x` (b.c): same.
- 5, address: `&x` passed to a call, kept in a global, kept in a struct, stack-passed param (e.c): same, rewrite lines 739-753 did not run.
- 5, direct writes: `x += c`, `*p = ...`, `*(int*)&x = v`, loop-carried and phi values (a.c, b.c, f.c): same.
- 5, nested function: not run (the clang host rejects nested functions).
- 7: all signed and unsigned char/short/int narrowings of one source, `_Bool` (a.c, d.c): same.
- 8: copies in sibling branches, switch arms and after a join (d.c, f.c): same.
- 6: `volatile long long` param (e.c): same; the volatile guard (725-726) ran and refused the copy.

**Open.**  Lines 692, 698, 704, 711, 723, 736, 740 and 758 never ran (726 ran in e.c, 715 in d.c-f.c). `vi == NULL` for a TEMP created after the use-def table was built was not examined. The x86_64 target was not judged.

## `gvn_try_assign_widen`

- hash: 30e4863edb
- status: draft
- report: fold-pack64-param-written-by-nested-function.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  A 64-bit TEMP copy of a 32-bit value that a dominating copy of the same value and signedness already made has its uses renamed to the first result and is removed; otherwise it is recorded.

**Needs.**
1. The ASSIGN is a pure widening: no fused shift or zeroed half.
2. The dest is a plain 64-bit integer TEMP with exactly one definition.
3. The source is a plain 32-bit register value, not memory, a symbol or an address.
4. The source TEMP holds one value: exactly one definition, a phi counted.
5. A source PARAM is never written: directly, through its address, by a nested function or by inline asm.
6. A volatile source is not merged.
7. Both copies extend the same way (the key separates signedness).
8. The key cannot match an entry of another kind.
9. The earlier copy dominates this one.
10. Renaming does not create a lost copy through a phi and does not break a use that needs its exact vreg.

**Checked by.**
1. 799
2. 803-804, 810
3. 806-807
4. NOTHING for phi + in-place redefinition: gvn_src_class (311) tests def_count, not ssa_opt_def_total.
5. gvn.c: gvn_param_is_stable (249-259, called at 314; bitmap built before 1315: direct dest, LEA, any static chain). Inline asm: NOTHING seen in the bitmap loop.
6. NOTHING (807 and gvn_src_class do not look at is_volatile; gvn_try_assign_narrow does).
7. 812
8. 812-813 (0x100; the narrowing key is a btype shifted by one)
9. gvn.c: gvn_reset (scoped table); 814
10. gvn.c: gvn_subst_64bit (785-788)

**Tried.**
- 4: x1.c (reassignments between widenings, in loops): same, lines 815 and 811 not run there. y1.c h/k: returned before 809.
- 5 nested function: n1.c, c.c, a.c, x3.c: hit, not this function (stays with ssa:gvn off): ssa:fold, report fold-pack64-param-written-by-nested-function.md. n2.c (direct write): same. w2.c: unclean (the program's own signed overflow).
- 5 asm: y1.c f: returned before 809, so the asm case was not exercised.
- 6: not run; the difference would not show in program output.
- 10: x2.c (copies in both arms of a branch, loop-carried copy, shifted uses): same, lines 815 ran.
- 7: x2.c u: same.

**Open.**  Weak: the function body past line 808 ran only on `(long long)v` of a clamped value in a loop (w7.c, x1.c, x2.c). Conditions 4, 5 (asm) and 6 are attacked, not guarded, or not attacked. Lines 811 and 818 never ran. x3.c (nested write to a clamped parameter) is a "hit" that stays with ssa:gvn off; verification: it is fixed by `TCC_DISABLE_PASS=ssa:fold,ssa:guard_collapse`, the report's bug (fold_param_unwritten). a.c (eighth line) and c.c are the n1.c case.

## `gvn_try_lea`

- hash: c42b52e2f4
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from Sonnet 5.5)
- kind: rewrites

**Says.**  Turns a `T = LEA temp-local-slot` into `T = ASSIGN T0` when a dominating `T0 = LEA` of the same slot (vreg and offset) exists; otherwise records it.

**Needs.**
1. The destination is a plain TEMP, written once, so the recorded T0 still holds the address at every later use.
2. The source is an address, not a load: not an lvalue and not a double indirection (llocal).
3. Equal key (tag, slot vreg, offset) means equal address, with no part of the address (is_param, llocal) outside the key.
4. The frame address is the same at both points, even if the front end reuses the slot in between.
5. The recorded LEA dominates the rewritten one.
6. The new ASSIGN source has the width and flags of a pointer value.
7. The use of T0 is registered, so a later removal does not take its definition.
8. Later passes that track slot addresses (store forwarding, DSE, slot liveness) treat a copy of the address like the LEA.

**Checked by.**
1. gvn.c:436, 439. When `vi` is NULL (temp numbered past vinfo_cap) the count is not tested.
2. `gvn.c:443-445` checks `is_lval`, `vreg < -1`, and excludes `VR_IS_TEMP_LOCAL(irop_get_vreg(src))`; llocal: NOTHING.
3. gvn.c:443 (vreg < -1), 451-453; is_param and llocal: NOTHING (relies on temp-local slots never carrying them).
4. gvn.c:451 keys the offset; a frame offset does not move within a function.
5. gvn.c: gvn_visit / gvn_reset (dominator scope); 455 also rejects a later index.
6. NOTHING: 458-463 copies the dest's btype and flags; a STRUCT dest would lose ctype_idx at 463. A LEA dest is a pointer by construction (not verified for every producer).
7. gvn.c:464-465; skipped when `rvi` is NULL.
8. NOTHING in this function.

**Tried.**
- 2, 3, 6: no program can ask for these shapes directly; only attacked through the rows below.
- 8, vector arithmetic in a loop with branches (out/a.c): same, rewrite ran.
- 8, vectors by value through calls, shufflevector, a store through a pointer (out/e.c): same, rewrite ran.
- 8, convertvector between float and int vectors (out/g.c): same, rewrite ran.
- 8, _Complex float and int arithmetic (out/j.c): rewrite ran; judge says `irexec` (see Open).
- 4, 8, setjmp/longjmp with a frame over 32K (out/l.c): same, rewrite ran.
- Struct returns and ternaries (out/d.c), inlined vector adds (out/k.c), goto-ordered blocks (out/m.c): only the early return ran.
- Overflow builtins (out/c.c): function not reached.

**Open.**
- Lines 437, 440, 456 and 474 never ran; the `def_idx > i` rejection is untested.
- out/j.c: `irexec` reports that sl_forward changes f's result at -O1. It does so with TCC_DISABLE_PASS=ssa:gvn too, so it is not this function. Not a hit; not investigated whether it is a real fault or an interpreter artefact.
- out/b.c, out/b3.c and out/n.c are `o0`, front end, all known (checked by splitting the expressions, -O0 on QEMU):
  `a * (b + 1)` alone gives `-3 -3` for `-3 9` (complex-mul-result-overwrites-operand.md: the product's slot is its
  operand's temp slot); `a * b + a * b1` stores both products to the same StackLoc
  (complex-mul-result-temp-not-held-across-widening.md, "Second way"). With `r1 = a * b; b1 = b + 1; r2 = a * b1`
  b3.c is right; b.c is right once its `c > i ? r * a : r + b` is also an if/else (cond-complex-double-loses-imaginary-part.md).
- Who else can create a STACKOFF with vreg < -1 (inliner, yasc views) was not traced.

## `pcse_match`

- hash: 9a19ef9aa0
- status: draft
- report: pure-call-cse-ignores-barrel-shift-in-add-sub.md, pure-call-cse-vreg-unchanged-misses-back-edge-write.md, pure-call-cse-ignores-direct-write-to-addrtaken-local.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08; refreshed 2026-12-18
- kind: rewrites

**Says.**  If call `i` repeats the pure call `k` with equal arguments and unchanged memory, it deletes call `i` and its parameters and replaces its result with `k`'s.

**Needs.**
1. Both calls have the same callee, and it is pure or const.
2. Same argument count.
3. The result of `k` is a single-definition TEMP of the same type, distinct from `i`'s.
4. `k` is executed before `i` on every path to `i`.
5. Each pair of arguments has the same value, including every modifier of the instructions that computed them.
6. A variable read by both argument computations is not written on any path between the reads.
7. Memory the callee or an lvalue argument reads is not written between the reads (including direct writes to frame variables).
8. Volatile accesses are never merged.
9. All uses of `i`'s result can take `k`'s.
10. Nopping the parameters by call id removes only those of call `i`.

**Checked by.**
1. gvn.c: pcse_try (1627, 1661)
2. 1559
3. 1565-1570 (signedness relies on the same callee)
4. 1589-1593 with pcse_forward_region; same block: 1599-1605 and the caller's scan
5. 1582, but pcse_same_value 1479-1493 does not compare the barrel shift: wrong (report 1)
6. pcse_vreg_unchanged 1417-1433, linear index range plus phis only: wrong (report 2)
7. 1599-1605, 1592-1597, pcse_instr_clean; direct frame writes are the known report 3
8. 1441, 1448, 1482, 1494
9. 1610
10. NOTHING (ir_opt_nop_call_params nops every earlier PARAM with that id)

**Tried.**
- 10: repeated pure calls in a counted loop (a2.c `v`, a4.c `u`): no failure seen; whether any copy of a call keeps its id was not established.

**Open.**
- Asm output between the two argument computations (a1.c): same, but the rewrite lines did not run, so it proves little.
- Lines 1560, 1566, 1571 and 1611 ran in none of the programs with reported coverage (hits report no coverage).
- returns-twice was argued from the impure setjmp call being unclean, not run.

## `pcse_forward_region`

- hash: 1fc122cd38
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if every path from the call at `from` to the call at `to` stays inside the block range [first,last], first dominates last, and no instruction between is a store, impure call, asm, or escaping jump.

**Needs.**  1. first dominates last (the `from` call executes on every path to `to`).
2. No entry into blocks first+1..last from outside the range (incl. hidden entries).
3. No path leaves and re-enters; no back edge inside the range.
4. Every instruction between is free of memory writes, impure calls, asm, returns-twice, VLA/chain ops.
5. Jumps between target strictly forward and not beyond `to`.

**Checked by.**  1. line 1515 (tcc_ir_cfg_dominates).
2. lines 1520-1523 (preds in [first,b)); hidden entries rely on the CFG listing computed-goto/asm-goto/switch edges as preds (cfg.c), not checked here. Functions with computed goto did not reach this pass in p1.
3. lines 1520-1527 (preds >= b rejected, succs <= b rejected).
4. line 1539 pcse_instr_clean(.., forward=1) (hazard mask).
5. lines 1534-1536.

**Tried.**  p2 (diamond, no write: CSE done, correct), p3 (loop body, same), p4 (store through pointer in arm: correctly refused). All same. Computed-goto entry (p1): the pass never ran, so hidden entry untested.

**Open.**  Hidden entry via asm goto / switch table into the middle of the range not tried; relies on CFG edges. Memory-read hazards of the pure callee are covered only by MEM_WRITE exclusion in pcse_instr_clean. Back-edge/direct-write reports concern the arguments, not this scan.

## `pcse_stable_arg`

- hash: 1da214cc2f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if an argument operand is a non-lval, non-volatile single-def TEMP, an immediate, or a local symbol address, i.e. has the same value anywhere in a forward region.

**Needs.**  1. The operand is not a memory read (no lval/llocal) and not volatile.
2. A vreg operand is defined once, so it cannot change between the calls.

**Checked by.**  1. line 1547. 2. line 1550 (pcse_single_temp uses ssa_opt_def_total, which counts phi defs).

**Tried.**  p2/p3 reached the vreg path; VAR/PARAM args are refused (non-TEMP), conservative.

**Open.**  Local sym address stability (line 1551) assumed (address constant); a local sym with lval is rejected earlier.

## `pcse_prev`

- hash: 91f0215d07
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the nearest non-NOP instruction before i, or -1.

**Needs.**  Trivial: none beyond the types.

**Checked by.**  Trivial.

**Tried.**  Trivial, no program.

**Open.**  nothing (note: unlike ir_bb_prev it crosses jump targets and block ends; its caller must cover that via pcse_match/pcse_forward_region).

## `pcse_try`

- hash: f05257362d
- status: draft
- report: pure-call-cse-ignores-barrel-shift-in-add-sub.md, pure-call-cse-ignores-direct-write-to-addrtaken-local.md, pure-call-cse-vreg-unchanged-misses-back-edge-write.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  For one pure call, scans up to 2*PCSE_MAX_SCAN preceding instructions for an earlier call to the same callee with equal arguments and, via pcse_match, replaces this call's result by the earlier one.

**Needs.**  1. The callee is at least pure, and a VAL call's dest is a single-def TEMP, non-lval.
2. Arguments compared are canonicalised and at most PCSE_MAX_ARGS.
3. Everything scanned between the calls is harmless to a pure call (writes, impure calls, asm).
4. The earlier call really executes before this one on all paths (forward mode, via pcse_match region check).
5. Argument values are equal at both call sites (pcse_match).

**Checked by.**  1. lines 1634-1638. 2. lines 1641, 1650. 3. lines 1663-1665 (jumps tolerated in forward mode; region re-checked in pcse_match: gvn.c 1592). 4. pcse_match line 1592 via pcse_forward_region. 5. pcse_match/pcse_same_value: the open reports cover failures (direct write to addrtaken local, back-edge write, barrel shift).

**Tried.**  p2, p3 (cross-block CSE hit and ran correctly), p4 (refused). No new miscompile.

**Open.**  Scan limit uses steps counting NOPs skipped? no, pcse_prev skips NOPs so steps count real instructions. Conditions on args left to pcse_match are the source of the known reports.

## `ssa_opt_pure_call_cse`

- hash: 4e62b4724b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pass driver: tries pcse_try on every FUNCCALLVAL/FUNCCALLVOID and returns the count of removed calls.

**Needs.**  Trivial: none beyond the types (each rewrite is decided in pcse_try; instructions NOP'd mid-loop are skipped because their op is NOP).

**Checked by.**  Trivial.

**Tried.**  p2-p4 ran the loop.

**Open.**  nothing

## `opt_ssa_domwalk`

- hash: fe460c4860
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Iterative pre-order walk of the dominator tree calling mark/enter/visit, with a reset on leaving each subtree.

**Needs.**  1. The stack is large enough for pushes. 2. Reset values are the marks taken on entry. 3. Children visited in the requested order.

**Checked by.**  1. lines 1715-1719 (grows to cover sp+1+children). 2. lines 1708,1720-1721. 3. line 1725. Allocation failure handled by tcc_malloc (aborts).

**Tried.**  Ran in every program (32 of 36 lines); uncovered lines are the cfg-empty return and realloc growth.

**Open.**  Realloc growth path (1716-1718) not reached (needs >16 stack entries, wide dominator tree). The reverse order pushes children reversed so they pop in order; looks right.

## `pcse_same_value`

- hash: d8642b7b13
- status: draft
- report: pure-call-cse-ignores-barrel-shift-in-add-sub.md, pure-call-cse-vreg-unchanged-misses-back-edge-write.md, pure-call-cse-ignores-direct-write-to-addrtaken-local.md, pure-call-cse-add-param-written-before-first-call.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if operands `a` (at `apos`) and `b` (at `bpos`) compute the same non-volatile value (recursing up to depth 2 through single-def `TEMP` `ADD`/`SUB`/`LOAD` defs) and lowers `*lo` to include lvalue reads.

**Needs.**
1. Depth bounded, neither operand is `llocal` or names a volatile variable/access, tags match, and `a.is_lval == b.is_lval` and `irop_is_local(a) == irop_is_local(b)`.
2. For lvalues (`a.is_lval`): access `btype` and `is_unsigned` match; `VREG`s have `vr >= 0`, equal vreg ID, and are unchanged between `apos` and `bpos` on all CFG paths; non-vregs match via `ir_opt_nonvreg_expr_equal` (and `STACKOFF` `is_unsigned` agrees) and are unwritten between `apos` and `bpos`; `*lo` is lowered to `min(*lo, apos, bpos)`.
3. For non-lvalue `VREG` with `va == vb`: `irop_is_local` and `btype`/`is_unsigned` match, `va` is unchanged on all CFG paths (including back-edges and indirect writes/calls to address-taken `PARAM`/`VAR`), and `*lo` is lowered to `min(*lo, apos, bpos)` when `va` is not a single-def `TEMP`.
4. For distinct single-def `TEMP`s (`va != vb`): `qa`/`qb` are both non-volatile `ADD`/`SUB` with identical dest `btype` and identical `tcc_ir_barrel_shift_at`, or both non-volatile `LOAD` with identical dest `btype`/`is_unsigned`, and their canonized sources recursively satisfy `pcse_same_value`.
5. Immediates match on `btype` and `irop_get_imm64_ex`; other non-vregs match via `ir_opt_nonvreg_expr_equal`.

**Checked by.**
1. `depth > 2`, `llocal`, `a.is_lval != b.is_lval` at `gvn.c:1439`, volatile var at `1441`, `tag` at `1444`; `irop_is_local(a) == irop_is_local(b)` for `VREG`: NOTHING.
2. `access_is_volatile`, `btype`, `is_unsigned` at `1448-1450`; `pcse_vreg_unchanged` at `1454` (linear scan misses back-edges: open bug `pure-call-cse-vreg-unchanged-misses-back-edge-write.md`); `ir_opt_nonvreg_expr_equal` at `1457` (misses slot writes between calls: open bug `pure-call-cse-ignores-direct-write-to-addrtaken-local.md`); `*lo` updated at `1459-1462`.
3. `va == vb` calls `pcse_vreg_unchanged` at `1470-1471`; back-edge writes, `*lo` update for non-single-temp, `tcc_ir_vreg_flag_addrtaken_get`, `irop_is_local`, `btype`/`is_unsigned`: NOTHING (new bug `pure-call-cse-add-param-written-before-first-call.md`).
4. `ADD`/`SUB` dest `btype` at `1480-1482`, `LOAD` at `1494-1500`; `tcc_ir_barrel_shift_at` equality on `ADD`/`SUB`: NOTHING (open bug `pure-call-cse-ignores-barrel-shift-in-add-sub.md`).
5. Immediates at `1502-1504`; non-vregs at `1505`.

**Tried.**  `out/t06_pcse_addrtaken.c` (`hit` at `-O1`, `-O2`, `-Os`, `irexec: ssa:pure_call_cse`, filed as `pure-call-cse-add-param-written-before-first-call.md`); `out/t22_pcse_cov.c` and `out/t25_pcse_cov2.c` (`same`, covering 44/61 lines in `t25`: `ADD`/`SUB` recursion, `LOAD` lval, `IMM32`, `F32`, `SYMREF`, volatile skip, cross-block).

**Open.**  Lines `1495-1500` (`LOAD` recursion — `pcse_canon` normally unwraps `LOAD` first); whether `VREG` with `is_local && !is_lval` (`&p`) can share `va == vb` with value `p` in `FUNCPARAMVAL`.
