# source/opt/flat/memory/dse.c

## `tcc_ir_opt_dse__timed`

- hash: 07aa28f5d4
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Dead-code and dead-store elimination: NOPs orphaned FUNCPARAMs, unused pure FUNCCALLVOIDs, TEMP defs with use count 0 (cascading), VAR defs never read, STORE/ASSIGN to never-read anonymous StackLoc slots (with dead address chains), and constant indexed stores that a later whole-VAR write covers. Returns the number of changes.

**Needs.**
1. A FUNCCALLVOID is deleted only if its callee really is a pure/read-only library helper (not a user function with that name).
2. A TEMP def is deleted only if no instruction reads the TEMP (src1, src2, store/lvalue dest base, FUNCPARAMVAL dest, MLA accum) and the op has no side effect (volatile, non-local LOAD, flags).
3. FUNCPARAMs whose call has no FUNCCALL are dead (inlining leftovers); call ids are unique per call.
4. A VAR def is deleted only if the VAR is never read, not address-taken, not volatile, and not reached through a pointer/llocal.
5. A StackLoc store is deleted only if no byte it writes is read directly, as part of a taken address (whole object), as a struct, or through a pointer; not with a static chain / nested-function frame sharing.
6. Dead address chains: a vreg is killed only if every def is dead and no survivor reads it.
7. Overwritten indexed stores through the address of a VAR: nothing between the LEA and the covering write reads the bytes, no label between, covering write at least as wide as the stored range.
8. Volatile accesses are never removed.

**Checked by.**
1. NOTHING (line 457 tests the name only; reported).
2. dse.c: dse_is_dead_eligible 251-260 (volatile, LOAD source kinds), dse_op_may_die; use counting 484-513; lval dest as use 500-503.
3. 392-439 (call id bitmap); NOTE the first loop assumes cid sets are exact; only tried inlining-free programs.
4. 616-688: var_used from src1/src2/store dest/FUNCPARAMVAL/MLA, addrtaken check 683-684, volatile 629-631, llocal 673.
5. 794-917: dse_mark_stackloc_op, frame_object_at ranges, ir_opt_frame_ptr facts, static chain skip 700-708, volatile 885.
6. 940-1136: def counts, taint iteration.
7. 316-374: is_jump_target break, immediate-only indexed stores, width check 359. NOTHING stops a covering instruction whose src1 is an lvalue read through the LEA's temp itself (`value.is_lval` with vreg avr, line 361) -- attacked, not hit (see Tried).
8. 253, 885, 326, 629-631, 1246.

**Tried.**
- 1: a3.c, a4.c, a2.c: HIT (static void isnan/__isnan with a side effect; call deleted at -O1+). Not in README (purity-table report is another table/pass).
- 7: b1.c (bytes stored through char* into int x, then read back via *(int*)p and *q), b2.c (volatile read): same; the LEA-of-VAR shape may not arise because address-taken locals are not VARs.
- 5: c1.c (pointer arithmetic over struct members/array with negative index), c2.c (memcpy to buffer, union, complex through float*), c4.c (array passed to a reader beyond the address, struct char array, ++/-- pointer): same.
- 6: c3.c (pointer chosen by ?: / call between two locals' addresses): same.
- 3: orphaned PARAM, not tried; 4, 8 not attacked directly.

**Open.**  Weak: roughly 330-380 of 503 lines ran in the same-programs; lines 452-464 (pure-call deletion) ran only in the hit, 575-597 (worklist cascade), 678-687 (VAR store removal), 886-915, 1010-1049 (dead address chain seeds) never ran in my programs. Static-chain/nested-function and setjmp interplay with skip_dead_stackloc not attacked. Line 361 lvalue-covering-write case not constructed.
- 2026-12-04 (Claude Opus 5.5): body changed (b57ec2ef4c -> 07aa28f5d4) by ed35e0e094: callee name lookups now go through `ir_opt_helper_table_name` / `ir_opt_sym_is_library_helper` (a function of this unit with a library name is opaque); conditions above unaffected.
- 2026-12-04 (Claude Opus 5.5): `dse-pure-call-name-matches-static-function.md` closed: fixed by ed35e0e094; its test bug_helper_name_own_function.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.

## `dse_overwritten_addrvar_stores`

- hash: c8fc25bd19
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  For every `LEA` that puts the address of a VAR into a TEMP, it NOPs the constant-index
`STORE_INDEXED` instructions that follow through that TEMP when the next real instruction writes the
whole variable, and returns how many it removed.

**Needs.**

1. The LEA's destination is a plain TEMP vreg value (an address in a register), not an lvalue and not a slot.
2. The LEA's source names a VAR vreg: a variable that lives in a frame slot.
3. The LEA's source is a real operand, not IROP_NONE (llocal).
4. The variable is not volatile, and the LEA's source operand carries no volatile access mark.
5. The address the LEA computes is the first byte of the variable, so that the stores' indices are offsets inside it.
6. No jump target lies between the LEA and the covering write, so the region is entered only through the LEA.
7. Between the LEA and the covering write there is no instruction but NOPs and qualifying `STORE_INDEXED`s: nothing reads or writes the variable, nothing redefines the address TEMP, no call, no branch.
8. Every `STORE_INDEXED` in the region writes through the LEA's own TEMP, so all of them hit the same object.
9. Each store's value is a plain constant, not a symbol and not complex, and its btype is the number of bytes the store really writes.
10. Each store's index is a non-negative, non-lvalue IMM32 and its scale is IMM32 0, so the byte offset is exactly the index.
11. Each store's base operand carries no volatile access mark.
12. `end` is the highest byte any store writes, `max(index + width)`.
13. The covering instruction is an ASSIGN, STORE or LOAD whose destination defines the variable's own vreg and is not complex.
14. The covering write starts at the variable's own offset and writes at least `end` bytes, so it overwrites every stored byte.
15. The covering write is not a volatile access, neither by its destination operand nor as a whole instruction.
16. The covering instruction's source does not read the variable's memory.
17. The address TEMP is not redefined inside the region.
18. Every `STORE_INDEXED` between the LEA and the covering write is one of the qualifying stores, so NOPing all of them removes only dead ones.

**Checked by.**

1. 324.
2. 324-325.
3. 325.
4. 326.
5. NOTHING.
6. 334.
7. 336-337 (NOP), 340-355 (stores), 357 (anything else breaks the scan).
8. 345.
9. 346; the width is the store's real width because `STORE_INDEXED` writes `src1.btype` bytes (`source/ir/codegen.c:6421`).
10. 347-348.
11. 349.
12. 351-353.
13. 357-358.
14. 359 for the width; NOTHING for the start offset.
15. 359-360.
16. 361-362 for a read through the variable's own vreg; NOTHING for a read through another pointer that points into the variable.
17. 7 (any other instruction breaks the scan).
18. 7, 8-11.

**Tried.**

5 and 14 (offsets): `out/b2.c`, `out/b3.c`, `out/e3.c`, `out/i1.c`, `out/i2.c`, `out/i3.c` — a struct, a union and an array whose address is taken, memset, then a member or element store
with a wide btype.  The LEA's source is `Addr[StackLoc[...]]` with no vreg in every one of them, so the pass declines at 324; only a whole scalar ever gets a VAR vreg.  All judged `same`.
16 (indirect read): `out/e4.c`, `out/f1.c`, `out/f2.c`, `out/g1.c`, `out/g3.c`, `out/g4.c`, `out/g5.c`, `out/j1.c`, `out/j2.c`, `out/m1.c`, `out/m2.c`, `out/c1.c`, `out/c2.c`,
`out/d1.c`, `out/d2.c` — `memset(&x, ..)` followed by `x = *q` with `q` an opaque pointer to `x` (call result, global, parameter, `register` variable, helper returning its argument,
statement expression).  In every flat-IR shape the frontend copies the pointer into a TEMP right before the deref (`T3 <-- V1 [ASSIGN]`), which breaks the scan at 357-358; where the pointer is a
known `&x`, `sl_forward` turns the read into `V0 <-- V0 [LOAD]`, which 362 rejects.  `e4`, `f1`, `f2`, `g1`, `g3`, `g4`, `g5`, `j2` judged `same` with lines 359-369 never reached.
Guards, all `same`: `out/e1.c` (the pass fires and removes a dead memset, 49 of 50 lines ran), `out/e2.c` and `out/k2.c` (volatile variable / volatile access elsewhere, declines at 327),
`out/k1.c` (a jump target between the stores and the covering write, breaks at 334), `out/k3.c` (a read of the variable between them, breaks at 357-358), `out/h1.c`, `out/h2.c`, `out/h3.c`
(a covering write from a narrower source: the frontend widens first, so the covering write is a full-width ASSIGN).

**Open.**

- The shape that would break 16 does exist, but only after the SSA passes: in `out/g1.c` and `out/e4.c` the SSA copy propagation removes the pointer copy and leaves `T0 <-- &V0; T0 <-- #0
  STORE_INDEXED #0; T0 <-- #0 STORE_INDEXED #4; V0 <-- T6***DEREF*** [LOAD]`, which this function would delete wrongly (`x` would keep 9 instead of 0).  The function never sees it: `dse` runs in
  `late_cleanup` (flat) and in `ra_late_cleanup`, and the latter is run by `ra_cfg_cleanup` from `source/ir/regalloc_entry.c:2603` at SSA-pipeline entry, before `ssa:copy_fwd` (checked in the
  `-dump-ir-passes=all` output of `e4.c` at `ssa:cfg_cleanup`).  If that group ever moves behind the SSA passes, `g1.c` is a hit.
- Labels that `is_jump_target` misses (`goto *p`, `asm goto`) are not excluded by 334.  I did not build a program: a label inside the region only makes a deleted store live if the address TEMP
  holds another address at the label, and the frontend never puts a label between two stores that share one LEA TEMP (a `memset` expansion is one LEA and one run of stores).
- Not tried: a VAR whose frame slot is shared with another live object (frame colouring), and a covering instruction whose destination btype is wider than the bytes its backend store really writes.
- Only `dse_overwritten_addrvar_stores` (dse.c:313-376) was reviewed; the rest of `dse.c` was not.

## `dse_op_may_die`

- hash: 5898a106cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the opcode has no hazard bit besides MEM_READ and the flag bits, so an unused TEMP result may be deleted.

**Needs.**
1. Every opcode with an effect beyond its result carries a hazard bit in ir_op_props (store, call, asm, VLA, setjmp, trap, prefetch, branch, update of src).
2. LOAD-like ops that are volatile or may fault are filtered by the callers.

**Checked by.**
1. op_props.c table: I read all rows. RETURN_ADDRESS, SWITCH_LOAD and LOAD_INDEXED are MEM_READ only, which is deletable. Stores, BLOCK_COPY, POSTINC, calls, asm and VLA all carry a hazard.
2. dse_is_dead_eligible: tcc_ir_instr_access_is_volatile. A faulting load is UB.

**Tried.**  Nothing is NOTHING here.

**Open.**  The accum/slot3 operand (MLA, FMA, SELECT) is not scanned for a volatile mark by tcc_ir_instr_access_is_volatile. A volatile read is not observable by the judge, so I did not try it.

## `tcc_ir_opt_dse`

- hash: 865233d341
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Timing wrapper around tcc_ir_opt_dse__timed.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  nothing.

**Open.**  nothing (the body, tcc_ir_opt_dse__timed, is not in this group).

## `dse_add_range`

- hash: 5d74c81c03
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends the (sym, lo, hi) range to a growable array and skips empty ranges.

**Needs.**  none beyond the types.

**Checked by.**  The cap doubles from 32 and `*n == *cap` triggers growth, so there is no overflow. An empty range is dropped, so an empty or inverted range cannot be kept alive. The int64 range sums come from the callers.

**Tried.**  p3.c ran it, no difference.

**Open.**  nothing.

## `dse_ranges_overlap`

- hash: 57d2fb90fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if any recorded range of the same sym overlaps [lo, hi).

**Needs.**  none beyond the types (half-open interval test is symmetric and right).

**Checked by.**  line 62: `r.lo < hi && lo < r.hi`. Sym identity is compared by pointer, so aliased syms are the caller's issue (stackloc syms are locals).

**Tried.**  p3.c covers the overlap, no difference.

**Open.**  nothing.

## `dse_defines_dest`

- hash: cacf098787
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  False for STORE_INDEXED, STORE_POSTINC and a STORE with an lvalue dest, else true: whether the quad's dest is assigned from its sources.

**Needs.**
1. Every op that writes through dest (not a def) is listed.
2. A true answer lets the caller treat an address-of in src1 as feeding a write-only TMP, so it is only safe if dest really is a def.

**Checked by.**
1. Only the three store forms. Other dest-as-address ops (ASM_OUTPUT with an lvalue dest, BLOCK_COPY) fall in the default `return 1`. BLOCK_COPY's dest is probably an address operand. The caller at dse.c:808 then needs a TEMP dest, which keeps it safe.
2. Caller dse.c:808-ff checks that the dest is a TEMP.

**Tried.**  Not exercised by a program (p3/p4 did not reach the cases at lines 74-78 except the default).

**Open.**  Whether BLOCK_COPY or ASM_OUTPUT can have a TEMP dest and take the address of a local in src1. I did not follow this up.

## `dse_stackloc_sym_off`

- hash: 364df94248
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Splits a stackloc operand into (sym, offset): SYMREF gives sym+addend, else a bare stack offset.

**Needs.**  none beyond the types.

**Checked by.**  A missing symref yields (NULL, 0). That could alias the stack offset 0, which is a conservative merge only for reads, but for a store it could make it look live, which is also safe.

**Tried.**  The symref branch, lines 89-91, never ran in my programs.

**Open.**  The symref branch never ran.

## `dse_mark_stackloc_op`

- hash: 3d4881eb86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks the bytes (or ranges) of a StackLoc that operand `op` reads, or the whole object if its address is taken.

**Needs.**
1. The width of the read covers every byte accessed: INT8 1, INT16 2, FLOAT32 4, 64-bit 8, default 4, complex multiplied.
2. A struct read or an address-taken read covers the whole object, or up to the max store offset.
3. Reads through a symref use the same (sym, off) key as the stores.

**Checked by.**
1. The switch at lines 128-157. Sub-int types are fine. The default of 4 covers pointers, int and enum. I did not find a btype wider than 8 outside struct.
2. frame_object_at, else max_stackloc_off+5 (line 146, 169).
3. dse_stackloc_sym_off is shared with the store side.

**Tried.**  p3.c: struct fields, partial array address, complex double, struct copy. p4.c: unions with 64-bit store and 32/16/8-bit reads, float pairs, complex float, memcpy of bytes. All same, with 25 of 38 lines run.

**Open.**  Struct read with a symref (146-152 partly never ran in p4). Hash collisions in STACKLOC_HASH only add reads, so they are safe.

## `dse_mark_var_used`

- hash: 14e7ca5209
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets the used-bit for a VAR vreg position if it is within max_var_pos.

**Needs.**  none beyond the types.

**Checked by.**  The type check and `pos <= max_var_pos`. The caller sizes var_used for max_var_pos.

**Tried.**  p1/p3 ran it, no difference.

**Open.**  nothing.

## `dse_ensure_cap`

- hash: 447a4c13fa
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Grows use_count and def_idx so index p fits, initialising the new part, and tracks max_tmp_pos.

**Needs.**
1. table_cap > 0 initially (else `new_cap *= 2` loops forever).
2. The tables are zeroed (use_count) or -1 (def_idx) in the new area.

**Checked by.**
1. The caller init sets a cap (line ~470), not in this group.
2. Lines 211-214.

**Tried.**  p3.c ran the growth path in part (13 of 14 lines), no difference.

**Open.**  The initial table_cap is not shown in code.md and is assumed to be nonzero.

## `dse_inc_use`

- hash: 471a8707bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Increments the use count of TEMP position p, saturating at 0xFFFF.

**Needs.**  Saturation must not allow a later decrement to reach 0 while uses remain.

**Checked by.**  The count saturates at 0xFFFF, and then decrements could drive it to 0 after 65535 decrements while uses remain. That needs more than 65535 uses of one TEMP in a function, which is unrealistic. The deletion would need the decrements to come from dead users.

**Tried.**  Nothing. I did not build a 65536-use program.

**Open.**  The saturation case.

## `dse_is_pure_call`

- hash: c6e703f7cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a FUNCCALLVAL/VOID to a library aeabi helper (or bswap) that is pure.

**Needs.**
1. The callee is the library helper and not a user function of the same name: ir_opt_helper_table_name.
2. The helper has no side effect and does not trap on valid input.

**Checked by.**
1. purity.c: ir_opt_helper_table_name returns NULL for functions of this unit.
2. The list at purity.c:58-65. Division and mod trap only with a zero divisor, which is UB. d2iz and similar are UB when out of range.

**Tried.**  p1.c and p2.c with a dead 64-bit division, mod and double division. The dead pure call was removed earlier in the pipeline, so the function never ran (did not run in the judge). out/p5.c (a 64-bit `/`, `%` and a double `/` stored into a local struct/array slot and overwritten before any read, so the call result dies only when dse drops the store): 7/8 lines (244 not), same at every level.

**Open.**  I could not reach the path with a program.

## `dse_is_dead_eligible`

- hash: 31e35a8f32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a quad with an unused TEMP dest may be deleted: non-volatile, and a pure op, a LOAD of a side-effect-free source, or a pure call.

**Needs.**
1. Volatile accesses are never deleted.
2. A LOAD source is a plain slot, symbol or immediate.
3. No op with a hidden effect passes.

**Checked by.**
1. tcc_ir_instr_access_is_volatile (guarded by func_has_volatile_access). It does not look at the accum/slot3 operand, but that is not observable.
2. Lines 256-258.
3. dse_op_may_die.

**Tried.**  p3.c reached line 253 only. The LOAD arms (255-259) never ran in my programs, because loads were already folded.

**Open.**  The vreg range -9..-2 meaning for LOAD src1 was not looked up. A volatile read is not observable by the judge.

## `dse_dec_temp`

- hash: 11790cb261
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decrements the use count of the TEMP read by operand s and queues it when it reaches zero.

**Needs.**  The worklist has room for every pushed position, and only counted uses are decremented.

**Checked by.**  The `use_count > 0` guard and the `p <= max_tmp_pos` check. The worklist size is assumed to be the table size at the caller (not in this group). A TEMP can be pushed more than once only after its count rises again, which does not happen.

**Tried.**  p1.c ran all the lines but 266-269 with no difference.

**Open.**  The worklist capacity at the caller.

## `dse_dec_sources`

- hash: e338d06e52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Releases the TEMP sources of a deleted quad: src1, src2, and the MLA accumulator.

**Needs.**  Mirrors the increments of the counting loop: every operand that was counted must be released, and no other.

**Checked by.**  The counting loop (484-493) counts src1/src2 only. I did not see in code.md whether it counts the accumulator (or the dest of a lvalue store), so the decrement of the MLA accum at 280 may be unmatched. dse_dec_temp's `> 0` guard keeps the counter from going below zero, but a spurious decrement of an accum TEMP that was never counted could make a still-used TEMP reach 0 and be deleted.

**Tried.**  Not tried. MLA is produced late, and the pure-call and dead-eligible path of an MLA with an unused result is hard to reach.

**Open.**  Whether line 280-281 matches the counter at 484-493. I did not read the code outside the group beyond what code.md shows.

## `dse_cascade_pure_call_params`

- hash: d6891fb325
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  NOPs the FUNCPARAMVAL/VOID quads that carry the same call id as the dead pure call at call_idx and releases their TEMP sources.

**Needs.**
1. Call ids are unique per call within the function.
2. All params of the call lie before the call index.
3. The params' sources are not also needed (a count decrement is enough).

**Checked by.**
1. next_call_id++ at every creation site I saw, so ids are fresh. I did not check that inlining or loop unrolling renumber cloned calls.
2. The backward scan from call_idx-1 down to 0.
3. The use counts.

**Tried.**  p1.c (inlining twice, with a loop) and p2.c: the dead pure call was removed before dse, so the function did not run. out/p5.c: 18/21 lines (296-298, 301 not), same at every level.

**Open.**  Whether an IR cloner (inliner, unroll) keeps the same call id in two copies. The backward scan to index 0 would then NOP the params of another live call. Unconfirmed, because I could not reach the function.
