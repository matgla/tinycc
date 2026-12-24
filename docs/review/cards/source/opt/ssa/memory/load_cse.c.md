# source/opt/ssa/memory/load_cse.c

## `sstore_remove_offset`

- hash: 345378b482
- status: draft
- report: load-cse-partial-store-keeps-slot-value.md
- by: Claude Opus 5.5, 2026-12-02
- kind: fact

**Says.**  The slot written at `offset` no longer holds a tracked value.

**Needs.**

1. Every entry that shares a byte with the write is dropped.

**Checked by.**

1. only the entry that starts at `offset`; the caller has no way to pass the width. NOTHING.

**Open.**  The callers; the report names them.

## `lcse_join_filter_globals`

- hash: a2947b856d
- status: draft
- report: load-cse-join-skips-own-body-in-irreducible-loop.md, load-cse-ignores-alias-symbol.md, load-cse-confines-address-difference-to-symbol.md
- by: Strata (Qwen3.8-Flash-Next IQ3_XXS), 2026-12-03
- kind: fact

**Says.**  The value a named global holds at the end of `b`'s immediate dominator is still what control sees when it
enters `b`, on every way in.

**Needs.**

1. `b` has a dominator, and there is a global fact to keep; with neither there is nothing to prove.
2. `b` is not in a cycle: no predecessor of `b` is reached from `b` itself. Otherwise `b`'s own body runs again before
   the join, and it is the one block this function never looks at.
3. Every block of every path from the dominator into `b` — except the two endpoints — is in `region`, or the answer is
   "give up".
4. A region block that no path from the dominator reaches is not silently treated as harmless.
5. `st` is the state at the *end* of the dominator block.
6. The facts in `st` hold at the end of the dominator on every path through it (the claim is inductive over the
   dominator tree).
7. Every instruction of a region block that can change a tracked global is either killed as "unknown" or attributed to
   the one object it writes: calls, `setjmp`/`longjmp`, the postinc pointer update, inline asm and its markers, the
   nested-function chain, and an aggregate copy all kill everything; a frame-slot write touches no global; a `STORE`
   without `is_lval` is a value copy, not a write; everything else that writes is unknown unless 8 names its symbol.
8. A store attributed to one symbol writes that object and no other: the address is a named, non-weak, non-volatile
   global plus a *variable* displacement, so in any defined execution the written byte lies in that object; and the
   vreg the address sits in has exactly one definition, which is what the `ASSIGN`/`ADD`/`SUB` chain reads.
9. Two symbols never name one object: dropping the entries of one `Sym *` drops all facts about the bytes written.
10. The operands added to the symbol in the address chain are displacements, not addresses.
11. A `STORE` whose destination is a symbol always has `is_lval`; without it the store would count as a value copy.
12. The region and the address chain are within the limits (`LCSE_JOIN_MAX_BLOCKS` 48, depth 4); past them the answer is
   "give up".

**Checked by.**

1. 1378 (`idom < 0`, `count == 0 && gscount == 0`) — returning 0 only makes the caller drop what there is none of.
2. 1380-1382 `tcc_ir_cfg_dominates(cfg, b, preds[pi])`; `dominates(a, a)` is 1 (cfg.c:629), so a self-loop is caught.
   Natural loops only. A cycle through `b` with a second entry: NOTHING, `b` does not dominate the predecessor. See the first report.
3. seeded from all of `b`'s predecessors at 1384-1396, closed under "predecessor of a region block" at 1397-1413, and
   only `idom` and `b` are skipped: 1403. Skipping `b` is safe only if 2 holds, and 1381 does not ensure 2: it tests
   "dominates", not "reaches".
4. 1399-1400.
5. `load_cse.c: gload_process_block` walks the dominator tree and hands each child the current block's END state
   (2445-2465); a block's dominator-tree parent is its `idom` (`cfg.c: tcc_ir_cfg_compute_dom_frontiers` fills
   `dom_children` from `idom`, 706-724).
6. NOTHING — induction: the same caller applies this filter (1509-1528) at every join it walks into, and skips only
   predecessors marked unreachable (1510-1511), which no execution takes.
7. 1421-1426 (hazards), 1427-1428 (no destination), 1430-1438 (`IR_HZ_MEM_WRITE` or an `is_lval` destination; else a
   value copy), 1439-1440 (frame), 1441-1449 (`STORE` without `is_lval`), 1472-1474 (everything else: all). The opcode
   table backs the hazard list: `op_props.c:103-110,116-122,130-141`. `ir_op_has` (op_props.h:80) reads the opcode
   table only, so a call proven pure still kills here, as it does in the walk.
8. 1450-1459 and 1460-1471 remove only entries naming that symbol; `lcse_indexed_store_sym` (1336-1349) and
   `lcse_addr_confined` (1298-1328): 1301-1307 (SYMREF, not local, not weak, not volatile), 1302 (`saw_var` — a
   constant displacement, `G+4`, is *not* placed), 1309-1316 (a TEMP with `def_count == 1`), 1319-1327 (`ASSIGN`,
   `ADD`, `SUB`). The "neighbour" half of the argument is the claim in the comment at 1293-1297 and 1330-1335:
   `global_base_share.c:204-223` re-bases a store only with a constant index (`irop_make_imm32(…, delta)`).
   "In any defined execution" is not shown: 9 and 10.
9. NOTHING: `entries[k].sym == sym` at 1453, 1456, 1464, 1467. See the second report. 1305 refuses `weak`, not `alias`.
10. NOTHING, for the index of a frame slot too (1439-1440, which need 7 calls harmless): 1327 follows `src1` whatever `src2` is, and `STORE_INDEXED`'s index is not looked at either (1341-1342). See the third
    report.
11. NOTHING: 1441-1448 with `dvr < 0` drops no fact. The walk is stricter (1943-1962: only a VAR or TEMP counts as a copy).
12. 1393-1394, 1410-1411, 1309, 1342 and 1346 (`depth 4`) — all return 0.

**Tried.**  With `TCC_DISABLE_PASS=ssa:load_cse_join` as the A/B, at -O2 on `armv8m-tcc` (the join load is folded away
with the filter, and comes back without it): a store to another global on one arm of a diamond; a direct store to the
global's own symbol; `arr[k]` with a variable index; a store through `&arr[0] + k` and through `&arr[0] - k` (the
`ADD`/`SUB` chain). Facts are kept where they must go and dropped where they must: a call on one arm, a store through
an unconstrained pointer parameter. A join whose extra predecessor is a critical-edge split block (one arm jumps past the
join's first instruction) gives up even when the region is clean — a lost fold, not a wrong program. A loop-header join
gives up (2), and the join at a loop's exit keeps the fact across the whole loop body. -O0/-O1/-O2/-Os agreed with each
other in every case.

**Open.**

- 8 reads `def_count == 1` but not `def_phi_block < 0`, where `branch.c:1086` asks for both and `load_cse.c:2159` uses
  `ssa_opt_def_total` for an index vreg. The trap written in `ssa_opt.h:40-48` is a VAR (phi def plus an in-place
  `STORE`), and 1312 refuses a VAR; a phi's destination is a fresh TEMP (`ssa.c:841`) with no instruction def
  (`phi.c:34`). So I could not build the shape; whether no pass ever gives a TEMP both, I did not prove.
- The limits: `LCSE_JOIN_MAX_BLOCKS` and the depth-4 chain were read, not reached.
- 11: no pass was found that builds a `STORE` to a symbol without `is_lval`, and none was searched for systematically.
- Out of bounds is what makes "writes that object and no other" true, and the function holds no object sizes: for an
  out-of-range index the kept facts can be wrong for a program that is already undefined. `arr[8]` with `g` laid before
  `arr` did not alias at any level; I did not get the layout where a neighbour follows the array to alias.
- The filter's rules for "who else writes" are stricter than the walk's own (it ignores `iload_keep_apart`/`dc.yf` and
  the tvstore tracking), so it gives up more often than the comment at 1356-1358 ("the same rules the walk applies")
  suggests. Safe, but the comment overstates it.
- Cost was not measured: the scan is bounded by 48 region blocks but runs at every join.

- verified: Claude Opus 5.5, 2026-12-03: the check named for need 2 does not ensure it: a bug in plain C. Needs 9, 10 and 11
  were missing; 9 and 10 are bugs, and both are in the walk (`gload_process_block`) too. The old 9 is now 12. Tried without a fault: computed `goto`, `asm goto`, a `switch` and a loop in the
  region, a dominator inside a loop, byte, bitfield, struct and 64-bit writes, a pointer in a frame slot as the store's base, a cluster
  that `global_base_share` re-based (constant indices, the facts went). `sstore_remove_offset`: the card is right.
- verified: claude-sonnet-5-5 and claude-opus-5-5, 2026-12-03, blind (sources only): Sonnet found the first report, Opus after it the second and the
  third, and the frame slot case of need 10.

## `ssa_opt_expose_sym_loads`

- hash: 55093414b8
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites the plain global int32 reads inside shift/ALU/CMP/store/param/indexed ops, when the same global+addend is read at least twice in the function, into a LOAD of a fresh temp inserted just before the instruction; returns the count.

**Needs.**
1. The operand really is a non-volatile, non-atomic, non-local 4-byte symbol read (lval SYMREF, INT32), so a plain LOAD of the same operand reads the same bytes.
2. The new LOAD sits directly before the reading instruction, so the value read is the same (no store/call moves across it).
3. Jump targets and labels that pointed at the instruction land on the new LOAD (it must run on every path).
4. Signedness of the operand is carried to the temp.
5. The rewrite uses the right operand slot (src1/src2 per op, STORE_INDEXED/LOAD_INDEXED/STORE/FUNCPARAMVAL only the value/index, never base address or dest).
6. Insertion shifts indices: the loop and the pointers (q, ref) are refreshed after each insert; insert failure is handled; the 32-entry counter table overflow is safe.
7. Skipping the RMW form (G = G op x) is only a speed choice.
8. Instruction order between a CMP and its flag consumer is not broken by the inserted LOAD.

**Checked by.**
1. 152-157 (lval, not local/llocal/complex, SYMREF, INT32, VT_VOLATILE, tcc_ir_access_is_volatile).
2. 260 (insert_instr_at at i, instruction moves to i+1; rewrite at 265-269).
3. 262 (tcc_ir_keep_label_ahead).
4. 259.
5. 166-181 (lcse_sym_expose_sides), 199.
6. 225, 265 (q refreshed), 260 (<0 continue), 208 (ncnt==32 skips; second pass k==ncnt skips, 238).
7. correctness-neutral.
8. NOTHING (only the flags are not touched by LDR; the ops that sit between CMP and consumer are not exposable by construction in the tests tried).

**Tried.**
- 8: loops/ternaries/boolean values after CMP in generated programs (60 seeds, a1-c1): all "same".
- Also attacked, not guarded by a line: FUNCPARAMVAL with nested calls and 6 args (stack args), switch jump tables, computed goto, goto loops with the read at the label (c1.c), 64-bit mixing, packed struct, TLS, _Atomic, arrays with addends, 40 distinct globals (m1.c). All "same". Note: after cmp_loads and load_cse most multi-reads are already exposed, so this pass rarely changes much (line 261 never ran).

**Open.**  r31.c (seed 31 of out/gen.py) is "o0": the backend, see select-equal-slot-arms-drops-second-it-load.md. Line 261 (insert failure) never exercised. The counting keys by sym pointer, so alias symbols (known bug load-cse-ignores-alias-symbol) only affect the count, not correctness.

## `ssa_opt_expose_cmp_loads`

- hash: 7c4220774c
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  In CMP/ADD/SUB/MUL/AND/OR/XOR, a non-volatile int32 `*p` operand whose root pointer is read at least twice in the function is split into an explicit LOAD inserted just before the instruction, so load_cse can merge it with other loads; returns the number of splits.

**Needs.**
1. The new LOAD executes exactly where the operand was read: same position, every edge into the instruction (fall-through, jump, switch, label) passes through it.
2. The load has the operand's type: int32, sign flag kept, nothing narrower or wider split, volatile never split.
3. Instruction indices stay consistent after insertion: jump targets, switch tables, labels, frame scopes, side tables; the du indices used later in the same pass are not stale.
4. The other operand and the destination still see the same values (the two loads are in src1, src2 order, nothing between load and use).
5. Flags: the LOAD must not sit between a flag producer and its consumer.
6. Pool/array growth and vreg allocation do not invalidate the pointers/copies in use (q, src).
7. `reads[]` and `du` arrays are indexed in range (only profitability otherwise).

**Checked by.**
1. load_cse.c:120 insert_instr_at at i, 123 tcc_ir_keep_label_ahead (frame.c:358: is_jump_target, JUMP/JUMPIF, switch tables, labels).
2. load_cse.c:24-25 (INT32, volatile, sym, local), 118-119 value type INT32 with is_unsigned copied; src operand copied whole into the LOAD.
3. loop_ir_mutate.c: insert_instr_at (jumps, switch tables, frame_scope_insert, fresh orig_index); load_cse.c:107 reverse order, queries use before=i so only defs < i are read (ir_opt_du_def, du_chains.c:187).
4. load_cse.c:112-113 q and src re-fetched per side after each insertion; loads placed before the instruction in src1,src2 order.
5. NOTHING in this function; only inserted before CMP/ADD/..., never between a CMP and its consumer, and ADC/SBC (ADC_USE/GEN, SUBC_*) are not exposable (load_cse.c:50). Carry/flag chains start at the exposable op.
6. load_cse.c:112,126 q recomputed after insert; src is a value copy; 120 return value checked.
7. load_cse.c:91 du.total sized; ir_opt_du_idx returns -1 beyond total (du_chains.c:34); new temps have idx >= total -> -1.

**Tried.**
- (5) 64-bit compare/add/mul with 32-bit derefs, mixed signedness widening MUL/ADD: out/c1.c (IR), e1.c, b1.c: same.
- (1) switch cases, computed goto, loops with continue/do-while, setjmp/longjmp: out/f1.c, a2.c: same.
- (2) volatile struct member, volatile pointer, _Atomic, packed unaligned, short/uchar/pointer derefs: out/d1.c, a2.c: same (volatile access counts are not observable by the judge; split alone never changes access counts).
- (4) store through alias between uses, call modifying the pointee, asm memory clobber, pointer advanced in loop: out/a1.c, a2.c, d1.c, g2.c: same.
- (3) a loop and switch whose targets are the split CMP: out/a1.c, f1.c: same.

**Open.**  asm goto (ARM syntax; host rejects it) with a split instruction at the label; frame-scope boundaries exactly at the split instruction (tcc_ir_exec_scope_insert shifts an end at pos, a start at pos stays: conservative); per-instruction flags of the moved-from instruction (no_unroll) are not copied to the LOAD (performance at most); cannot observe volatile access counts.

## `gload_process_block`

- hash: 4110329a63
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from claude-sonnet-5-5)
- kind: rewrites

**Says.**  Walks the dominator tree with a per-path table of known memory contents (global loads/stores, frame-slot stores, stores through TEMP
pointers, loads keyed by (base, offset, index)) and rewrites a LOAD / ALU deref operand / LOAD_INDEXED / ASSIGN-deref into a copy or an
immediate of an earlier value; returns the number of rewrites.

**Needs.**
1. A forwarded entry is dropped by every instruction that may write its memory: calls, asm, block copy, postinc, stores through any pointer,
   frame stores, sym stores, indexed stores, ALU ops with an lvalue dest.
2. State at a block is the state at the end of its idom only when every (reachable) predecessor is the idom; otherwise it is cleared, or filtered
   by the region between idom and join (lcse_join_filter_globals), which must cover every path and every kind of write.
3. A vreg named by an entry (result_vr, stored_vr, base_vr, idx_vr, ptr_vr) still holds the same value at the use: SSA single definition for
   TEMP; a VAR/PARAM base only when it has at most one / no textual definitions AND its slot cannot be written through its address.
4. Width, extension and type of the access equal those of the entry (btype and sx in every key; narrow stored TEMP/imm not forwarded as is).
5. Volatile accesses are neither forwarded into nor recorded.
6. Memory reached through a byte range: overlap tests use access sizes, and `G[i]` confinement to one symbol is sound (no alias symbols).
7. An immediate put into src2 must not meet a fused barrel shift; an operand rewrite keeps the use lists (add/remove use) right.
8. Work stack: each sibling subtree gets its own snapshot; the live state continues only into child 0.

**Checked by.**
1. 1537-1546 (calls, NONLOCAL, UPDATES_SRC, BLOCK_COPY, INLINE_ASM); 1721-1770 and 1913-1931, 1938-2046 (stores); 2054-2064 (TEMP-pointer lval dest of
   a non-STORE op; a VAR/PARAM-pointer lval dest of a non-STORE op is not handled, but no pass before load_cse makes one: none seen in -O2 dumps);
   IR_HZ_CHAIN / INIT_CHAIN_SLOT writes are not in the list at 1537 (the join filter has IR_HZ_CHAIN, 1421): NOTHING for a chain-slot write, harmless
   because no tracker names the chain slot.
2. 1509-1528 and lcse_join_filter_globals 1371-1478 (back edge test 1380, region walk 1384-1414, dominance test 1399). Known gap: irreducible loop,
   load-cse-join-skips-own-body-in-irreducible-loop.md.
3. TEMP: lcse_base_stable 887 returns 1 for every TEMP; VAR 890; PARAM 892 -- address-taken PARAM/VAR is NOT excluded: known
   load-cse-keeps-load-through-address-taken-param.md. Defs: 2086-2098, 1947-1959 (gload_remove_vr and the other six removers; remove only the first
   match for gload/sstore/gstore, 395-397 / 530-532 / 674-676, one entry per vreg by construction).
4. btype in tvstore_find 681, gstore_find 580, sstore_find + `btype ==` 1613/1670/2359, sx in gload_find 369 and iload keys; narrow: 1890-1894,
   1977-1981, sstore_value_forwardable 446, narrow_store_*_forwardable 440-458. Known: load-cse-partial-store-keeps-slot-value.md,
   load-cse-narrow-constant-ignores-load-sign.md.
5. 1562, 1567-1568, 2117, 2259, 2402. The ALU-operand global path 1565-1603 tests volatile twice; the stack path 1605 tests it at 1562 only (the operand
   check covers it).
6. slot_btype_bytes 418; iload_kill_for_* 927-1149; lcse_addr_confined 1298 (sound only for symbols that are not aliased: known
   load-cse-ignores-alias-symbol.md, load-cse-confines-address-difference-to-symbol.md).
7. 1628-1630, 1701-1703 (stack and vreg paths). The global-deref path 1565-1603 has NOTHING: it forwards an immediate into src1/src2 with no barrel
   shift test. Tried below.
8. 1446-1465 (snapshot before child[0] continues; copies happen before `b` changes), 2468 (free once per work item).

**Tried.**
- 7 (global-deref path with an immediate in a shifted src2): c1.c (x OP g for every ALU op, g stored from a constant): the global-deref path
  1574-1583 never ran, the stores were folded earlier and global accesses are re-based to STORE_INDEXED/LOAD_INDEXED before this pass; attacked, not guarded.
- 3, PARAM stored into a global then written through its address (a1.c, m1.c): the store source is a TEMP copy at this pass (gstore PARAM form 1988-1993
  only appears after copy_fwd, which refuses address-taken parameters); same.
- 1/6, indexed and computed pointer stores against tvstores, iloads, gstores, widths 8/16/32/64/float, struct fields, nested pointers, memcpy/memset,
  struct copies: b1 b2 b3 d1 g1 g2 n1 (all same except n7).
- 2, diamonds, switches, loops, do-while, goto into a loop, computed goto, one global per function so that join filtering runs (j1, f1): same.
- 4, narrow globals (signed/unsigned char/short) used as ALU operands and loads after a store (h1, k1): same.
- 3, forwarding stored immediates (float, double, 64-bit, narrow) through a global, a slot and a TEMP pointer (k1): same.

**Open.**
- New bug found by n7.c (const-local-table-ignores-store-indexed-base.md); the fault is in const_local_table, load_cse is not involved.
- Lines never run by any program: 1511, 1574-1583 (stored value into a global-deref ALU operand), 1606-1623, 1642-1662 (stack/TEMP deref ALU forwarding
  incl. 1665-1674 resolved-slot imm), 1689-1693 (ALU operand iload forwarding), 1745-1751, 1776-1800 (store of a loaded stack value), 1814-1817,
  1992-2006 (stored vreg defined by ASSIGN #imm), 2055-2064, 2170-2194, 2215-2227 (LOAD_INDEXED forwarding/CSE with a stack base or runtime index),
  2269-2286 (tvstore forwarding into a LOAD) -- weak for the rewrites that need a flat IR shape the earlier passes do not leave.
- -fyasc-facts (dc->yf: iload_keep_apart, alias_apart) not exercised.
- The regalloc-time run (vslots, 2095-2097, vslot_var_forwardable) not exercised separately.
- lcse_join_filter_globals: only constructed diamonds/switches tried; the LCSE_JOIN_MAX_BLOCKS give-up path (1393, 1410) not reached.
- 2026-12-04 (Claude Opus 5.5): body changed (93b9c5b67b -> 1da9b32c68) by 2bb900ba01: a STORE_INDEXED is tracked with the stored value's width, and an opaque stored value drops the overlapping entries (load-cse-wide-load-after-byte-store, closed); line 1847 still uses dest's width (see that note).
- 2026-12-04 (Claude Opus 5.5): `const-local-table-ignores-store-indexed-base.md` closed: fixed by cedb0614be; its test 991_clt_store_indexed_base.c fails on the 12-03 base compiler (wt-base-20261203) at -O1/-O2/-Os and passes now at every level; the change covers the report's missing condition.
- 2026-12-18 (Antigravity): scalar `gload_process_block` now skips `op.is_complex` operands and restricts `TCCIR_OP_FUNCPARAMVAL` forwarding to `IROP_BTYPE_INT32` (`load_cse.c:1651-1660`).

## `tvstore_track_imm`

- hash: 5d3fad8003
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records `*T <- imm [STORE]` through an unresolved TEMP pointer `T` in the tvstore table under the key (T, btype): it replaces an older entry of that key, or drops it when the immediate is one a narrow slot would truncate.

**Needs.**
1. The key `T` names one address from the store to its reload: a TEMP has one value per instruction and a def of it removes its entries.
2. `btype` is the width the store writes, so a reload of the same key reads the bytes the immediate went into.
3. `imm` is an immediate (it is stored in `stored_imm` and handed back as the operand).
4. A narrow (8/16 bit) immediate is tracked only when sign and zero extension read the same value from it.
5. A replaced or dropped entry leaves no older fact for the key.
6. `tvcount` stays inside `TVSTORE_MAX`.
7. Nothing between store and reload changes the bytes: every other store, call, asm, post-increment, a def of `T`, and every non-dominated join drops the table; a volatile reload is not answered from it.

**Checked by.**
1. `load_cse.c: gload_process_block` (2099, 1962: `tvstore_remove_vr` at every def); line 706 stores the key.
2. `load_cse.c: gload_process_block` (1901: a STORE's dest btype is the stored object's type); line 707.
3. `load_cse.c: gload_process_block` (1912); line 693 (`irop_is_immediate`).
4. Line 693 (`narrow_store_imm_forwardable`: 0..0x7f, 0..0x7fff).
5. Lines 698-701.
6. Line 703.
7. `load_cse.c: gload_process_block` (1923-1926, 1978, 1946-1949 stores; 1537-1546 call/asm/POSTINC; 1520-1526 joins; 1556 and 2270 volatile reads).

**Tried.**
b1 (`*p = 5; *p = v; *c = 3; *c = 200; *w = 7` through `b + k`): same.
b4, b9: same. The 10 lines that ran are the replace and append paths; 694-696 (drop on a narrow immediate) and 704 (table full) did not run.

**Open.**  nothing

## `tvstore_track_vr`

- hash: efe736fdf6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records `*T <- X [STORE]` through an unresolved TEMP pointer `T` under the key (T, btype), or drops the key's entry: a store narrower than a word is never tracked (the reload would truncate and extend).

**Needs.**
1. `T` names one address (as for the immediate form).
2. `btype` is the store's width, and it is 32 or 64 bits, float or function, so the reload has nothing to truncate or extend.
3. `X` is a plain TEMP value, not a load, a parameter or a named variable.
4. A replaced entry's `stored_imm` is never read while `stored_vr >= 0`.
5. `tvcount` stays inside `TVSTORE_MAX`.
6. Nothing changes the bytes or `X` before the reload (stores, calls, asm, a def of `T` or of `X`, joins).

**Checked by.**
1. `load_cse.c: gload_process_block` (2099, 1962); line 727.
2. `load_cse.c: gload_process_block` (1898-1900, 1901); line 715 (`narrow_store_vr_forwardable`).
3. `load_cse.c: gload_process_block` (1915-1917); line 721.
4. `load_cse.c: gload_process_block` (1654, 2281: `stored_vr >= 0` chooses); line 729 leaves `stored_imm` as it was.
5. Line 724.
6. `load_cse.c: gload_process_block` (1923-1926, 1978, 1946-1949; 1537-1546; 1520-1526; `tvstore_remove_vr` matches `stored_vr` too, line 735).

**Tried.**
b1 (`*p = v` then `*p`, `*p = v + 1`), b4, b9, b10 (`*qi = 5`, `*qi = c`): same. 716-718 (a narrow store drops the key) and 721-722 (replace) did not run.

**Open.**  nothing

## `tvstore_remove_vr`

- hash: 9e2e116198
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Drops every tvstore entry whose pointer or stored value is `vr`; the swap-with-last removal is safe for a forward scan.

**Needs.**
Needs none beyond the types (the count is decremented once per removal, the moved entry is re-examined).

**Checked by.**
Line 736-737.

**Tried.**
b1, b2, b3, b4, b9, b10, b12, b13: same. 736-737 ran in no program: no tracked pointer or value was redefined.

**Open.**  nothing

## `iload_idx_is_reg`

- hash: 24c8f9abc6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Says whether an entry's index is a runtime register (then its byte offset is unknown).

**Needs.**
Needs none beyond the types: `idx_vr < 0` is the constant form by `iload_track_ex` (785) and the two callers.

**Checked by.**
Line 744.

**Tried.**
none

**Open.**  nothing

## `iload_find_ex`

- hash: 60f683fa6a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the tracked read with the same base (vreg, or frame offset for a stack base), the same index (immediate, or the same single-value TEMP), scale, width and extension, else -1.

**Needs.**
1. The key holds every part of the address: the base's value, the index, the scale.
2. The key holds every part of the read: width (`btype`) and extension (`sx`).
3. A stack base (base_vr -1) never equals a vreg base.
4. A runtime index TEMP has one value, so two loads naming it read the same element.
5. A VAR or PARAM base compared by vreg has the same value at both loads (versioned by defs, or no def).
6. Both callers build the key the same way (scale 0 with the constant offset in `idx_imm`).

**Checked by.**
1. Lines 756, 760, 762.
2. Lines 756 (`e->sx != (uint8_t)sx`).
3. Lines 758-761: `base_is_stack` compared first, then offset instead of vreg.
4. `load_cse.c: gload_process_block` (2163-2171: `ssa_opt_def_total == 1`) and `load_cse.c: iload_track_stored` (988-992).
5. `load_cse.c: gload_process_block` (2146-2148: PARAM base needs `lcse_base_stable`; 2099, 1963: `iload_remove_vr` at each def).
6. `load_cse.c: gload_process_block` (2316, 2334: canon (base, offset), scale 0; 2210, 2234).

**Tried.**
b4, b9, b13 (loads and stores around local arrays through frame-resolving and runtime pointers): same.
b1 (two `T LOAD_INDEXED #16` through one base): same.

**Open.**  nothing

## `iload_find`

- hash: bbd66203b5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Looks up a read with a vreg base and a constant offset (scale 0).

**Needs.**
Needs none beyond the types: it is `iload_find_ex` with `base_is_stack` 0, `base_off` 0.

**Checked by.**
Line 772.

**Tried.**
b4, b13: same.

**Open.**  nothing

## `iload_track_ex`

- hash: d630988aab
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Appends a read to the iload table, or does nothing when the table is full.

**Needs.**
1. `ilcount` stays inside `ILOAD_MAX`.
2. Every field is written (a moved-in entry is fully overwritten).

**Checked by.**
1. Line 779.
2. Lines 782-791.

**Tried.**
b1, b4, b9, b13: same. Line 780 (table full) did not run.

**Open.**  nothing

## `iload_track`

- hash: 5f07ac9163
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Appends a read with a vreg base (not a stack base).

**Needs.**
Needs none beyond the types: it is `iload_track_ex` with `base_is_stack` 0.

**Checked by.**
Line 797.

**Tried.**
b1, b4, b9, b13: same.

**Open.**  nothing

## `iload_spared`

- hash: dbf46d4fbb
- status: draft
- report: struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 if a tracked indirect pointer load `e` may survive a non-pointer scalar store (`store_nonptr && e->ptr_obj`) under strict aliasing (C11 6.5p7).

**Needs.**
1. `store_nonptr` (`IROP_AUX_ALIAS_PTR` on store `dest`) is set only on true non-pointer scalar writes (never on struct-copy chunks, pointers, `char`, or union/anon-union members).
2. `e->ptr_obj` (`IROP_AUX_ALIAS_PTR` on load `src1`/`base`) is set only on pointer-typed non-union object reads.

**Checked by.**
1. `source/ir/gen/put.c:117-125, 138-139` (`ir_put_lvalue_writes_nonpointer`): sets `IROP_AUX_ALIAS_PTR` on struct-copy integer chunks (`struct-copy-int-chunks-marked-nonpointer-writes.md`) and misses designated initializers of anonymous union members (`anon-union-designator-store-not-marked-union.md`, latent).
2. `source/ir/gen/put.c:111-115, 130-131` (`ir_put_lvalue_reads_pointer`) and `load_cse.c:2236, 2330` (both CSE'd reads must carry `ptr_obj`).

**Tried.**  `out/iload_cover.c` (`same`, 2/2 lines, pointer load across non-aliasing `int` store and across `union` write); `out/iload_cover2.c` (`same`, `LOAD_INDEXED`). Did not re-test open report `struct-copy-int-chunks-marked-nonpointer-writes.md`.

**Open.**  `struct-copy-int-chunks-marked-nonpointer-writes.md` (and latent `anon-union-designator-store-not-marked-union.md`).

## `iload_kill_unplaced`

- hash: a36ee6479e
- status: draft
- report: struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Drops every tracked entry in `st->iloads` that `iload_spared(e, store_nonptr)` does not spare when a store or pointer write has no placed target range.

**Needs.**
1. `store_nonptr` is `1` only when the store cannot overlap any non-union pointer load tracked in `st->iloads` (notably excluding untyped aggregate copy chunks and union stores).
2. Any entry spared by `iload_spared(e, store_nonptr)` (`store_nonptr && e->is_ptr_read && !e->is_union_member`) truly aliases nothing the store writes.
3. Removing an entry by swap-and-pop (`st->iloads[k] = st->iloads[--st->ilcount]; k--;`) re-examines the swapped-in tail entry and preserves lookup semantics for all callers.
4. Every caller that writes outside placed stack/symbol ranges invokes `iload_kill_unplaced` (or a stronger kill) before keeping surviving `iloads` entries.

**Checked by.**
1. `NOTHING` for aggregate copy chunks: callers (`source/opt/ssa/memory/load_cse.c:1759,2054,2073`) read `irop_access_alias_ptr(dest)` from `source/ir/gen/put.c`, which marks int-chunk struct copy stores as non-pointer writes (`struct-copy-int-chunks-marked-nonpointer-writes.md`). Direct and anonymous-union member `union_member` propagation in `source/frontend/gen/expr/unary.c:909,924-925,996-997` and `source/frontend/gen/decl/struct.c:32-72` holds (closed `anon-union-member-not-marked-union.md` verified fixed and dropped).
2. `load_cse.c:813` delegates to `iload_spared(&st->iloads[k], store_nonptr)`, relying on condition 1 (`NOTHING` when `store_nonptr` is mis-set on aggregate copy chunks).
3. `load_cse.c:812,815-816`: `k--` decrements `k` before the loop's `k++`, re-checking the element moved from `--st->ilcount`; `iloads` lookups match by entry key rather than array index.
4. Callers `load_cse.c:1768`, `2054`, `2073` call `iload_kill_unplaced` on unplaced stores and non-`STORE` writes through `*T` (`has_dest`).

**Tried.**
- `out/p1.c` (`same`, 6/7 executable lines of `iload_kill_unplaced`, missing line `814`) and `out/p11.c` (`same`, `struct S { int *p; int x; }; *q = n` sparing `s->p`, 5/7 lines covering `814` and missing `815-816`) together cover all `7/7` executable lines (`812-816`). Matched open `struct-copy-int-chunks-marked-nonpointer-writes.md` for `NOTHING` #1/#2; did not build a separate trigger for that already-reported bug.

**Open.**
- Latent hardening report `anon-union-designator-store-not-marked-union.md` remains open in `docs/bugs/`.

## `iload_remove_vr`

- hash: 54a245775b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Drops every tracked read whose base, index or result is `vr`.

**Needs.**
Needs none beyond the types (a base, index or result that is redefined has no valid fact left; the moved entry is re-examined).

**Checked by.**
Line 823-826.

**Tried.**
b1, b2, b3, b4, b9, b12, b13: same. 825-826 ran in no program.

**Open.**  nothing

## `lcse_count_def`

- hash: 800ff1fa44
- status: draft
- report: load-cse-keeps-load-through-address-taken-param.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Adds one to the def count of a VAR or PARAM vreg, saturating at 255.

**Needs.**
1. Only VAR and PARAM vregs have counts; anything else is ignored.
2. The position is inside the array the driver allocated.
3. The count never wraps.

**Checked by.**
1. Lines 846-850.
2. Lines 848, 850 (`pos < dc->nvar`, `pos < dc->nparam`); `load_cse.c: ssa_opt_load_cse` (2493-2496).
3. Lines 848, 850 (`< 255`).

**Tried.**
b1-b4, b9, b12, b13: same. 849-851 (a PARAM def, 8/9 lines) ran in b12 only: a 64-bit local in named form.

**Open.**  nothing

## `lcse_count_defs`

- hash: 29ea25ad16
- status: draft
- report: load-cse-keeps-load-through-address-taken-param.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Counts, per VAR and PARAM vreg, the instructions that write it, so `lcse_base_stable` can tell a base that keeps one value.

**Needs.**
1. Every instruction that defines a VAR or PARAM is counted: a plain vreg dest, a named local's slot form, a POSTINC pointer operand.
2. An instruction that only reads through a pointer in its dest slot is not a def (STORE_INDEXED's base).
3. A write that is not an instruction with that dest (through `&V`, by a call) is handled elsewhere.

**Checked by.**
1. Lines 876-879, 861-863. Phi nodes are outside the instruction array: NOT CHECKED; none was met (every reassignment seen was a STORE or LOAD with the variable as dest).
2. Line 872; `load_cse.c: gload_process_block` (876: `d.is_lval` stores are skipped).
3. `load_cse.c: ptr_state_kill_for_addrtaken_def` for a direct def; for a write through `&V` with V a PARAM: NOTHING (open report).

**Tried.**
b4 (`p = B` is `P0 <-- GlobalSym [STORE]`): same. b12 (`V0 <-- P1 [LOAD]` named form): same.

**Open.**  phi nodes and parameters written by a callee through their address were not looked at (the report covers the second).

## `lcse_base_stable`

- hash: 94c5e155f9
- status: draft
- report: load-cse-keeps-load-through-address-taken-param.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Answers whether vreg `vr` keeps one value over the whole function body: always for a TEMP, for a VAR with at most one def, for a PARAM with no def.

**Needs.**
1. A TEMP has one value per def and every def of it invalidates what depended on it.
2. A VAR with one def has that value at every use after the def.
3. A PARAM with no instruction writing it keeps the caller's value.
4. The callers do not skip the test for a form that needs it.

**Checked by.**
1. Lines 887-888; `load_cse.c: gload_process_block` (2099, 1963).
2. Line 890; 1966-1968 and 2099-2103 remove the facts at the def.
3. Line 892: FALSE for a PARAM or VAR whose address is taken and is written through that address: open report.
4. `load_cse.c: gload_process_block` (2303-2307: `canon_base == ptr_vr ||` skips it for the zero-hop form; 2146-2148: a PARAM base is tested): the zero-hop skip is the report's second site.

**Tried.**
b3, b4, b13 (parameters, one-def and two-def pointer variables as bases): same.

**Open.**  nothing beyond the report.

## `ptr_state_kill_for_addrtaken_def`

- hash: 691ae10273
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  On a direct def of a VAR or PARAM whose live interval says its address is taken, empties the iload and tvstore tables (the slot is reachable through a `&V` pointer).

**Needs.**
1. Only VAR and PARAM vregs have a slot that a pointer could name.
2. The `addrtaken` flag is set whenever some pointer to the slot can exist, and an absent live interval is treated as taken.
3. Only the two vreg-keyed tables `iloads` and `tvstores` can hold a fact about that slot under another key.

**Checked by.**
1. Lines 899-901.
2. Line 903 (`vi && !vi->addrtaken` returns, so a NULL interval kills); the flag itself: NOTHING here, it comes from `ir/vreg.c: tcc_ir_vreg_live_interval`.
3. `load_cse.c: gload_process_block` (1959-1968, 2097-2103: the other tables are cleaned by name there).

**Tried.**
b12 (`long long v; w = (long long *)((char *)&v + k); a = *w; v = nv; *w`): the def `V0 <-- P1` empties the table through lines 905-906; same.

**Open.**  nothing

## `iload_keep_apart`

- hash: 6a3897c23f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  On a store through a pointer that is a parameter or a variable, when no range can be checked, keeps the tracked reads that the `-fyasc-facts` alias facts hold apart from the store's base and drops the rest.

**Needs.**
1. The loop visits the entry moved into the freed slot.
2. `tcc_ir_yf_alias_apart` answers yes only for memory that the store cannot reach.
3. The store's base is a vreg (the caller tests `store_base_vr >= 0`).

**Checked by.**
1. Lines 922-923.
2. `ir/lifetime.c: tcc_ir_yf_alias_apart` (NOTHING here).
3. `load_cse.c: gload_process_block` (1764-1765).

**Tried.**
Not run by any program: the judge builds without `-fyasc-facts`, so `dc->yf` is NULL.

**Open.**  the alias facts themselves were not looked at.

## `iload_kill_for_store`

- hash: 44dfccfaf7
- status: draft
- report: load-cse-store-indexed-width-from-base.md, struct-copy-int-chunks-marked-nonpointer-writes.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Drops every entry `e` in `st->iloads` not spared by `iload_spared` or `-fyasc-facts` (`tcc_ir_yf_alias_apart`) when `e` has a different base, a register index, or a constant byte range `[eo, eh)` overlapping `[store_lo, store_hi)`.

**Needs.**
1. Caller-supplied `[store_lo, store_hi)` covers the full byte range modified by the store (in particular using the stored value's width for `STORE_INDEXED`, not the 4-byte base pointer width).
2. `store_nonptr` is `1` only when the store cannot alias any `is_ptr_read && !is_union_member` load spared by `iload_spared`.
3. When `e->base_vr != store_base_vr && dc && dc->yf`, `tcc_ir_yf_alias_apart(dc->yf, e->base_vr, store_base_vr)` returns non-zero only if the two base pointers cannot alias.
4. When `e->base_vr == store_base_vr` and `!iload_idx_is_reg(e)`, `eo = (int)e->idx_imm * (1 << e->scale)`, `eh = eo + slot_btype_bytes(e->btype)`, and `eo < store_hi && eh > store_lo` holds for every byte overlap without signed `int` overflow; otherwise `kill = 1`.
5. Swap-and-pop (`load_cse.c:950-951`) does not skip inspecting any moved tail element.

**Checked by.**
1. `NOTHING` in caller `load_cse.c:1735-1752`: `int store_btype = irop_get_btype(dest);` takes the `INT32` base pointer's 4-byte width even for 8-byte `INT64`/`FLOAT64` `STORE_INDEXED`, setting `store_hi = io + 4` instead of `io + 8` (`load-cse-store-indexed-width-from-base.md`).
2. `NOTHING` for aggregate copy chunks via `load_cse.c:1759` -> `iload_spared` at line `935` (`struct-copy-int-chunks-marked-nonpointer-writes.md`). Closed `anon-union-member-not-marked-union.md` verified fixed in `unary.c` and `struct.c` and dropped.
3. `load_cse.c:937-940` delegates to `tcc_ir_yf_alias_apart(dc->yf, e->base_vr, store_base_vr)` (`source/ir/lifetime.c`) when `e->base_vr != store_base_vr && dc && dc->yf`.
4. `load_cse.c:941-948` forces `kill = 1` on `e->base_vr != store_base_vr || iload_idx_is_reg(e)`, and otherwise computes `[eo, eh)` and tests `eo < store_hi && eh > store_lo`. Signed `int` overflow on extreme `idx_imm` or `store_lo` is `NOTHING`.
5. `load_cse.c:950-951` decrements `k--` after moving `st->iloads[--st->ilcount]` into `st->iloads[k]`.

**Tried.**
- `out/p22.c` triggers `NOTHING` #1: `DIR/judge` confirmed `hit` (`want: "1007
"`, `got: {"O1": "1001
", "O2": "1001
", "Os": "1001
"}`); filed `load-cse-store-indexed-width-from-base.md` (disabling `ssa:guard_collapse` still hits in `ssa:load_cse`; disabling `ssa:load_cse` alone still folds in `ssa:guard_collapse`; disabling both preserves the reload).
- `out/p8.c` (`same`) covers `16/19` executable lines of `iload_kill_for_store` (all except `-fyasc-facts` lines `936-939`).
- `out/p13.c` (`same`, `12/19` lines under `judge` because `judge` injects `-ccompat`); compiled directly with `TCC_YF_STATS=1 ./armv8m-tcc -fno-pic -mno-sb-relative-got -w -O2 -fyasc-facts -c p13.c -o p13.o` printed `yasc-facts: load_cse: 2 loads kept over a store through another pointer in 'case_restrict_reload'`, confirming lines `937-939` execute without `-ccompat`.

**Open.**
- `NOTHING` #4 (extreme offset/index signed `int` overflow) was not probed; `judge` does not exercise `-fyasc-facts` lines `937-939` because it forces `-ccompat`; `tcc_ir_yf_alias_apart` (`source/ir/lifetime.c`) was not audited in full.

## `iload_track_stored`

- hash: 5c2a1cea06
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  After a `STORE_INDEXED` through base B with index I of a TEMP value V, records V as the result of a later read of (B, I) at B's width.

**Needs.**
1. B keeps one value: a PARAM with no def, a TEMP, or a VAR (a def of B drops the entry).
2. B is a plain non-local, non-volatile pointer operand.
3. B's width and the value's width are the same word type (INT32 or FLOAT32), so the reload has nothing to truncate or extend.
4. V is a plain TEMP of that width, alive at the reload (its uses are extended).
5. I is an immediate or a TEMP with one value, not loaded from a named slot.
6. The entry is added only after every other tracked read was dropped or legitimately spared.
7. The stored key (sx 0) meets a reload whose own key is also sx 0: both sides are word types, where `lcse_sx` is 0.

**Checked by.**
1. Lines 971-977 (PARAM through `lcse_base_stable`, with the open report's gap); `load_cse.c: gload_process_block` (2099, 1963).
2. Line 971-972.
3. Lines 978-981.
4. Lines 980-981; `load_cse.c: gload_process_block` (2213-2216: `ssa_opt_add_use_instr`).
5. Lines 983-992.
6. `load_cse.c: gload_process_block` (2053-2058).
7. Line 994; `load_cse.c: lcse_sx` (358-362).

**Tried.**
b4, b9, b13 (`p[i] = v; p[i]`): same. 977-994 did not run in them: the index was a parameter read, not a TEMP.

**Open.**  a runtime-index store that is tracked (lines 985-994) was not met in a program.

## `iload_base_may_be_frame`

- hash: 1ef878e780
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Answers whether a TEMP base can point into the current frame: yes unless every operand of its address computation is a parameter, a global symbol or a constant.

**Needs.**
1. An unknown, multiply defined or opaque base is taken as frame.
2. A frame operand (stack slot, named local) anywhere in the computation is frame.
3. A value loaded from memory is frame.
4. A PARAM operand is not frame: a caller's pointer cannot be in this frame.
5. Following ASSIGN, LEA and the ALU ops only, each source operand is classified again.

**Checked by.**
1. Lines 1012-1013, 1021-1022, 1036-1037.
2. Line 1044.
3. Line 1046.
4. Line 1015-1016: true for the memory the parameter points to; it does not look at `addrtaken`, which does not matter here because the entry's base is a TEMP computed before any such store and a later evaluation is another TEMP.
5. Lines 1026-1053.

**Tried.**
b9, b13 (`&a[i]`, `a + i`, `&a[5] + 0` around direct stores into the array): same.

**Open.**  nothing

## `iload_kill_for_stack_store`

- hash: 8f03ca1aca
- status: draft
- report: load-cse-keeps-load-through-address-taken-param.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  On a store through a TEMP pointer that resolves to a frame slot, drops the reads of that base that overlap it, every read of another frame base, of a VAR base, and of a TEMP base that may be in the frame; reads with a PARAM base stay.

**Needs.**
1. Same base: the store's range is exact and an entry with a runtime index is dropped.
2. Another TEMP base is dropped whenever it resolves to the frame or may be in it.
3. A VAR base may hold `&local`: dropped.
4. A PARAM base is not this frame: kept. FALSE when the parameter's own slot is the store's target (it is written through `&p`): open report.

**Checked by.**
1. Lines 1065-1073.
2. Lines 1081-1083.
3. Lines 1084-1086.
4. Line 1088: NOTHING.

**Tried.**
b13 (`p = a + 2`, `pp = &a[5]`, `r = (char*)a + 8`, stores through them, loads before and after): same. 1067, 1075 (a runtime-index entry, a frame-keyed entry) and 1084-1086 (VAR base) did not run.

**Open.**  nothing beyond the report.

## `iload_kill_for_direct_stack_store`

- hash: 9a67d119f5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  On a store straight into a frame slot, drops the frame-keyed reads that overlap it (all of them when the store's offset is a placeholder or the entry has a runtime index), and the reads whose TEMP base resolves to the frame or may be in it, and those with a VAR base.

**Needs.**
1. A frame-keyed entry is compared by exact offsets only when the store's offset is exact.
2. A TEMP base that resolves to a frame offset is compared by offsets, or dropped.
3. A TEMP base that does not resolve is dropped when it may be in the frame.
4. A VAR base is dropped.
5. A PARAM base is kept: a store into this frame cannot be the caller's memory.

**Checked by.**
1. Lines 1107-1113.
2. Lines 1123-1134.
3. Line 1135.
4. Lines 1140-1142.
5. Line 1121-1122 (no branch for PARAM): a parameter's own slot is only written by an instruction that has the parameter as dest, and a def of a PARAM empties every table (`gload_process_block`: a STORE to a PARAM is neither a value copy nor a symbol store and falls to the kill-all branch).

**Tried.**
b9, b12, b13: same. 1107-1119 (frame-keyed entries) did not run: no read with a direct `Addr[StackLoc]` base was tracked in these programs.

**Open.**  nothing

## `gload_state_copy`

- hash: ef0834f7ab
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Copies the live prefix of each table of a load-CSE state together with its count.

**Needs.**
Needs none beyond the types: every count is copied with its own table, and nothing reads past a count.

**Checked by.**
Lines 1157-1168.

**Tried.**
b1-b4, b9, b12, b13: same (14 of 14 lines).

**Open.**  nothing

## `sstore_narrow_reload`

- hash: 7bc6e7e9aa
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  Rewrites an 8- or 16-bit reload `T <- V [LOAD]` of a named local into `T <- X UBFX|SBFX #0,#w`, where X is the TEMP the last store to V held.

**Needs.**
1. The load is a plain 8/16-bit access (no fused shift, no complex operand) and its dest is a 32-bit register.
2. X held exactly the low `w` bits of what is in the slot: the store put X whole into a slot at least as wide as the read, and X is a 32-bit TEMP.
3. X is not redefined between the store and the load.
4. The slot is not written between them by any instruction, and V's address is never taken (no pointer, call or asm can reach it).
5. The store always precedes the load on every path: no live jump target between them, straight line only, no call, asm, nonlocal jump or source-updating instruction between.
6. The width comes from the read, the extension from the read's signedness.
7. X gains the load as a use, V's read loses it.

**Checked by.**
1. Line 1177, 1180; `load_cse.c: lcse_linear_narrow_reloads` (1236-1245: volatile, kind of slot).
2. `load_cse.c: lcse_linear_narrow_reloads` (1263-1265: the last write to V is a STORE at the same offset, as wide as the read; 1273-1275: X is a 32-bit TEMP); line 1182 gives X INT32.
3. `load_cse.c: lcse_linear_narrow_reloads` (1277-1284).
4. `load_cse.c: lcse_linear_narrow_reloads` (1243: `vslot_var_forwardable`); 1258-1264: the last instruction with V as dest is that store.
5. `load_cse.c: lcse_linear_narrow_reloads` (1248: jump targets; 1254: `stop` flags; 1214-1219: computed goto and asm goto switch it off).
6. Lines 1183, 1188.
7. Lines 1189-1194.

**Tried.**
No program reached it: in every shape tried (b2, b5, b6, b7 at -O1 and -Os, b8 with asm and a backward goto, p6 with arrays and struct members) the named locals were moved into registers before `ssa:load_cse`, so the judge reports `did not run`. Not judged by a program.

**Open.**  the rewrite is unread by execution here: no program was found that keeps a narrow named local in its slot up to this pass.

## `lcse_addr_confined`

- hash: 2b650b960a
- status: draft
- report: load-cse-confines-address-difference-to-symbol.md, load-cse-ignores-alias-symbol.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the one global object a store's address lies in, following ASSIGN, ADD and SUB over single-def TEMPs, when the address is that symbol plus at least one variable displacement; else NULL.

**Needs.**
1. The chain is only ASSIGN, ADD and SUB over TEMPs with one def.
2. The symbol term is a global (not a named local), not loaded through, not weak, not volatile.
3. The store is inside that object: a variable displacement on its address is a legal index into it.
4. In an ADD or SUB the operand that is not the symbol is a displacement, not another address.
5. The symbol is the only name of its object.

**Checked by.**
1. Lines 1309-1322.
2. Lines 1301-1305.
3. Lines 1302-1303 (`saw_var`).
4. Lines 1324-1327: NOTHING for an operand that is an address difference (open report).
5. Line 1307: NOTHING (open report).

**Tried.**
b3 (`G[i].b = v`, a store to `&G[1].c`, a store to `(char *)K + i` with other globals tracked): same.

**Open.**  nothing beyond the two reports.

## `lcse_indexed_store_sym`

- hash: d60a959d58
- status: draft
- report: load-cse-confines-address-difference-to-symbol.md, load-cse-ignores-alias-symbol.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the symbol a STORE_INDEXED with a variable index is confined to, or that of a plain store through a pointer VREG (constant displacement only); else NULL.

**Needs.**
1. An indexed store passes "variable index seen" only when the index is not an immediate.
2. A non-indexed store through a VREG passes "no variable seen", so only a constant chain confines.
3. A named local, a symbol lvalue or any other op gives NULL.

**Checked by.**
1. Line 1342.
2. Lines 1344-1346; a variable displacement on such a pointer is an ADD in the chain, whose other operand then fails `lcse_addr_confined` 4 (report).
3. Lines 1344, 1348.

**Tried.**
b1, b3, b4: same (the 1344-1348 branch did not run in b3).

**Open.**  nothing beyond the reports.

## `lcse_join_on`

- hash: a7ffb49e7e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Says whether the join filter is switched on (cached; off when `ssa:load_cse_join` is disabled).

**Needs.**
Needs none beyond the types: a no answer keeps the old behaviour (drop everything at a join).

**Checked by.**
Line 1368.

**Tried.**
b1-b4, b9, b12, b13: same (4 of 4 lines).

**Open.**  nothing

## `ssa_opt_load_cse`

- hash: e4c2558859
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Driver: allocates the def counts, counts, builds the alias facts, runs the block walk from an empty state and the linear narrow reloads, frees.

**Needs.**
1. The count arrays are as large as the vreg positions counted.
2. An empty function returns 0 without allocating.
3. Everything allocated is freed on the one path.

**Checked by.**
1. Lines 2493-2496 (`next_local_variable`, `next_parameter`, at least one byte).
2. Lines 2489-2490.
3. Lines 2511, 2517, 2519-2520.

**Tried.**
Every judged program: same (24 of 29 lines). 2490 (empty CFG) and 2514-2517 (statistics) did not run.

**Open.**  nothing

## `lcse_cmp_read_root`

- hash: f9da01d2e8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a profitability key (DU index of the root vreg, following up to 8 single-def ASSIGN hops) for a non-volatile INT32 vreg-deref operand, or -1.

**Needs.**
1. only a count key: a wrong key can only expose or skip a read; availability and aliasing are proven later by the load_cse walk

**Checked by.**
1. lines 29-41 are heuristics; correctness is the load_cse walk's job, not this function's

**Tried.**  t2.c a(): repeated *p reads with an RMW store between: same, 15 of 17 lines ran.

**Open.**  Hop-loop breaks at 34/37 not reached.

## `lcse_exposable_op`

- hash: fd806d7f27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: ops whose memory operands may be exposed as LOADs (CMP, ADD, SUB, MUL, AND, OR, XOR).

**Needs.**  none beyond the types

**Checked by.**  nothing to check.

**Tried.**  nothing.

**Open.**  nothing.

## `lcse_rmw`

- hash: e950f1d780
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when one of the next 4 instructions stores the result of instruction i back through the operand src reads (RMW), so the exposure is skipped.

**Needs.**
1. only a profitability decision: both answers leave a valid program

**Checked by.**
1. NOTHING needed; exposing is a plain LOAD into a TEMP before the consumer

**Tried.**  t2.c a(): `*p = *p & m` runs it: same.

**Open.**  Line 69 (match) not reached.

## `lcse_sym_read_key`

- hash: 089b727dc5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decides whether an operand is an exposable plain global scalar read (INT32 symref lval, non-volatile) and returns its symref.

**Needs.**
1. operand is an lvalue read of a global, not local/llocal/complex
2. width is INT32 (the inserted LOAD has the same width)
3. not volatile by Sym or operand mark

**Checked by.**
1. line 152
2. line 154
3. line 157 (Sym type and tcc_ir_access_is_volatile)

**Tried.**  t2.c b(): repeated G reads in shifts, ALU ops, stores: same.

**Open.**  Volatile branch 158 not reached. Alias symbols concern the later tracking (open report), not this key.

## `lcse_sym_expose_sides`

- hash: 1c12dc4e12
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns a bitmask of operand sides (bit0 src1, bit1 src2) of q that may carry an exposable global read.

**Needs.**
1. a side is returned only if it is a value read, never an address (LOAD_INDEXED base, STORE dest)
2. a LOAD placed just before the consumer reads the same value

**Checked by.**
1. LOAD_INDEXED returns 2 (index only); STORE/FUNCPARAMVAL 1 (value); shifts and STORE_INDEXED 3
2. insertion is immediately before the consumer, so no memory write is crossed

**Tried.**  t2.c b(): shifts, ALU ops, store of G: same.

**Open.**  LOAD_INDEXED branch (171-172) not exercised; STORE_INDEXED operand layout (src1=index, src2=value) taken from the comment.

## `lcse_sx`

- hash: 91913828ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for a sign-extending narrow (INT8/INT16, not unsigned) access operand.

**Needs.**  none beyond the types

**Checked by.**  nothing to check.

**Tried.**  nothing.

**Open.**  nothing.

## `lcse_btype_wide`

- hash: 49b4747bcf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Predicate: btype is 64-bit or struct.

**Needs.**  none beyond the types

**Checked by.**  nothing to check.

**Tried.**  No program reached it (Opus verification, 2026-12-08): its only caller, load_cse.c:2265, calls it only for a LOAD whose access btype differs from its dest btype. t3.c (64-bit and double globals truncated to int, struct reads), t4.c (union punning, long long bitfields, struct copies through pointers, memcpy punning) and t5.c (`g64 & 0xff`, `*(unsigned long long *)dp`): judge "same", lcse_btype_wide not run. Rework 2026-12-10 (claude-opus-5-5): a gdb breakpoint on lcse_btype_wide in the coverage compiler over tests2 (-O1, -O2) and gcc.c-torture/execute (-O2) stopped only in 930702-1.c (a double+int function called directly and through a function pointer) at -O2; its valid form rw1.c ran 2 of 2 lines, judge "same" at every level.

**Open.**  Which LOAD in rw1.c has access btype != dest btype was not identified (the dump does not print btypes); only that one shape was found to reach it.

## `gload_find`

- hash: 664a026d95
- status: draft
- report: load-cse-ignores-alias-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear search of the tracked global loads for an entry with the same sym, addend, access btype and sx; returns index or -1.

**Needs.**
1. the key includes everything that distinguishes the value read: symbol, offset, width, extension
2. two symbols naming one object are the same key

**Checked by.**
1. lines 372-373 compare all four
2. NOTHING: aliases are not merged (open report)

**Tried.**  t2.c c(): signed/unsigned narrow globals: same.

**Open.**  Alias case is the open report.

## `gload_track`

- hash: 5b10dc2509
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Appends a tracked global load entry unless the table is full.

**Needs.**
1. dropping when full is safe (loses a CSE only)

**Checked by.**
1. line 382 returns without tracking; conservative

**Tried.**  Full-table path (383) not reached; safe by construction.

**Open.**  GLOAD_MAX not stressed.

## `gload_remove_vr`

- hash: c330a504b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes the first entry whose result_vr is vr (swap with last).

**Needs.**
1. every entry with that result_vr goes when the vr is redefined

**Checked by.**
1. entries are created once per dest vreg (callers at 2432/2452), so at most one per vr

**Tried.**  t1.c, t2.c: removal path reached partly, same.

**Open.**  Duplicate result_vr entries not constructed.

## `sstore_find`

- hash: fff4b54c88
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear search for a tracked stack-slot store at an exact offset.

**Needs.**
1. width and base are checked by callers

**Checked by.**
1. callers test btype and base_var (load_cse.c 1613-1614, 2187)

**Tried.**  t1.c ran it: same.

**Open.**  nothing

## `slot_btype_bytes`

- hash: 3967161405
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Byte size of a slot access by btype; 8 for anything not listed.

**Needs.**
1. sizes right for overlap invalidation
2. STRUCT or unknown btype is not under-sized

**Checked by.**
1. lines 421-427
2. NOTHING: default 8 for STRUCT

**Tried.**  t1.c: struct assignment (call return, *p copy) over a slot holding a tracked int at +12: same.

**Open.**  Whether a STACKOFF STORE of STRUCT btype wider than 8 reaches sstore_invalidate_overlap is not shown.

## `narrow_store_vr_forwardable`

- hash: fa0b3b80d0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: a stored TEMP is forwarded unchanged only if the store is not 8/16 bits.

**Needs.**  none beyond the types

**Checked by.**  nothing to check.

**Tried.**  nothing.

**Open.**  nothing.

## `sstore_value_forwardable`

- hash: a8cd2ba8df
- status: draft
- report: load-cse-narrow-constant-ignores-load-sign.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a tracked slot entry may replace a read as it stands: immediates always, vregs only when the store is not narrow.

**Needs.**
1. a narrow vreg store is never forwarded raw
2. an immediate's narrow behaviour was checked at track time

**Checked by.**
1. line 448
2. narrow_store_imm_forwardable at sstore_track_imm (505)

**Tried.**  t2.c c(): narrow slot stores reloaded: same.

**Open.**  The constant-extension case is the open report.

## `narrow_store_imm_forwardable`

- hash: 9b2b85cd93
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether an immediate stored through a narrow slot is the same under zero and sign extension (0..0x7f / 0..0x7fff); non-narrow always 1.

**Needs.**
1. a narrow store of a non-immediate or out-of-range value is not tracked
2. irop_get_imm32 gives the stored value

**Checked by.**
1. lines 455-458
2. btype is narrow, so no pooled 64-bit immediate

**Tried.**  t2.c c(): u[0]=0x80, K=-3, H=200 stored: same.

**Open.**  455-458 not reached by the judge counts.

## `sstore_invalidate_overlap`

- hash: b2bab16db6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops every frame-slot entry whose byte range overlaps [offset, offset+size), except the exact same offset+size entry.

**Needs.**  1. an entry sharing offset and size but differing btype is left for the tracker to overwrite
2. swap-remove revisits index k

**Checked by.**  1. sstore_track_vr/imm: sstore_find keys on offset, then overwrite btype/vr (lines 487-489, 510-514); 2. line 476 k--.

**Tried.**  p2.c (long long/u32/u16/float union store sequence): same, 14 of 15 lines ran, output agreed.

**Open.**  Entries from non-STACKOFF-based or LLOCAL stores are the callers' concern; not examined.

## `sstore_track_vr`

- hash: 0ea2ff69c3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Kills overlapping slot entries then records or overwrites the (offset -> TEMP) fact.

**Needs.**  1. caller passes a TEMP, non-lval source (line 1831-1832)
2. a narrow store may be tracked: reload applies UBFX/SBFX

**Checked by.**  1. load_cse.c:1831-1833; 2. sstore_narrow_reload (not in group).

**Tried.**  p2.c ran it: same.

**Open.**  Narrow reload path not read.

## `sstore_track_imm`

- hash: d92006a6b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Kills overlapping slot entries then records the immediate if narrow-safe, else drops the offset entry.

**Needs.**  1. imm fits both extensions for 8/16-bit (narrow_store_imm_forwardable line 458)

**Checked by.**  1. line 505-508.

**Tried.**  p2.c did not reach it. out/v_g1.c (verifier: immediates stored to an address-taken local array, then a byte store into it): same, 17 of 20 lines ran.

**Open.**  Not run; known report load-cse-narrow-constant-ignores-load-sign.md covers the neighbour.

## `sstore_remove_vr`

- hash: 2d0183e4f5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes the first slot entry whose stored_vr == vr, then returns.

**Needs.**  1. at most one entry holds a given stored_vr
2. a TEMP is not redefined while entries exist, or all are removed

**Checked by.**  NOTHING for 1: the loop returns after the first match (lines 531-532); two slots storing the same TEMP leave the second entry stale after the TEMP is redefined.

**Tried.**  p1.c (one TEMP stored to two address-taken locals, then the TEMP redefined): judged same, 2 of 5 lines ran (not 530-532): the slots were not tracked, nothing proven. TEMPs are mostly single-def, so the second entry rarely matters.

**Open.**  A program that tracks two slots with one TEMP and redefines it in the same block was not found.

## `sstore_remove_base_var`

- hash: a174944eeb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Removes every slot entry keyed on VAR var_vr.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  none ran it: p1, p2, v_g1.c, v_g2.c, and in the 2026-12-10 rework rw1.c (address-taken short/int/signed char locals reassigned after `&v`, judged `same`, did not run) plus IR dumps at -O1 of address-taken int/short/char/struct locals assigned from params, derefs, globals and symbol addresses. Third pass: out/rw3a.c (a computed goto, so ssa_has_unsupported_ops (ir/ssa.c:156) stops SSA construction and the fallback schedule runs ssa:load_cse on unrenamed VARs; an SRA'd struct local whose field VARs are written by `V0 <-- #1 [STORE]` up to load_cse): same, sstore_track_imm 17 of 20 lines, this function did not run, because those STOREs have a STACKOFF dest and load_cse.c:1947 skips local dests.

**Open.**  unreachable: line 1967 needs a plain STORE whose dest is a VAR with tag VREG, not an lval and not local (load_cse.c:1947, 1954-1966). Every VAR operand is built as a STACKOFF (the front end's VT_LOCAL lvalues; SRA's field VARs, sra.c:1140 irop_make_stackoff; yf_promote keeps the tag, sl_forward.c:965), so its STORE is skipped at line 1947. The VREG-tag VARs are made by ra_promote_multidef_temps_to_vars (regalloc_entry.c:97, called at 2935), which runs only when SSA will rename them back to TEMPs (it bails on IJUMP/SETJMP, regalloc_entry.c:117-121), and by infinite_self_recursion.c:654 (an ASSIGN accumulator). The one gap, asm goto (ssa.c:159 bails, the promotion does not), still needs a pre-SSA plain STORE into a non-lval TEMP, and only ssa_rename writes that form (cprop.c:763-768). So a non-lval VAR STORE never reaches ssa:load_cse: before SSA there is none, and after SSA the renamer has turned the VAR into a TEMP (sstore_remove_vr handles that case, line 1960).

## `vslot_remove_var`

- hash: 89f6aafdb0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes every vslot entry for VAR var_vr.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  p1.c ran 3 of 6 lines (not 551-553): same.

**Open.**  nothing

## `vslot_remove_stored_vr`

- hash: efd3aa5cb4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes every vslot entry whose stored_vr == vr.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  p1.c, p2.c, v_g1.c ran 3 of 6 lines (not 562-564): same.

**Open.**  nothing

## `vslot_var_forwardable`

- hash: 8756b31416
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Answers yes only for a non-address-taken VAR.

**Needs.**  1. addrtaken is final when the pass runs

**Checked by.**  1. vi->addrtaken from tcc_ir_vreg_live_interval; a missing interval answers no (safe).

**Tried.**  rework 2026-12-10: rw1.c (address-taken `short v` / `signed char c` read after `*p += 3`, `use(&v)`; `T <-- V0 [LOAD]` at ssa:load_cse) judged `same`, 5 of 7 lines; lines 573 (not a VAR) and 577 (the yes answer) did not run: every VAR was address-taken, answer no (safe); the yes path needs a non-address-taken VAR left in memory at load_cse.

**Open.**  Whether addrtaken is set before a later pass could take the address; not checked.

## `gstore_find`

- hash: 05ad5de881
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the global-store entry with equal sym, addend and btype, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (alias-symbol identity is the open report).

**Tried.**  out/v_g1.c, v_g2.c (verifier: global scalar/array/struct stores then loads): same, 4 of 6 lines ran.

**Open.**  nothing

## `gstore_invalidate_overlap`

- hash: 8001f32654
- status: draft
- report: load-cse-ignores-alias-symbol.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops same-sym entries overlapping [addend, addend+size) except the exact sym+addend+btype match.

**Needs.**  1. only entries of the same Sym are compared; a different Sym naming the same object is not dropped

**Checked by.**  1. NOTHING: line 601 compares symbols only; this is the open report load-cse-ignores-alias-symbol.md.

**Tried.**  none for the alias case (known report). out/v_g1.c (verifier: `ga[0] = 3; ga[1] = 9;` and a byte store into a tracked long long): same, 9 of 17 lines ran (not 603-610).

**Open.**  Overlap arithmetic on int64 has no overflow for realistic addends.

## `gstore_track_vr`

- hash: b684e571e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Kills overlapping entries, then records a stable PARAM value for the global or drops the entry for a narrow store.

**Needs.**  1. stored vreg is a PARAM never redefined (lcse_base_stable at the caller)
2. narrow stores are not tracked

**Checked by.**  1. load_cse.c:2000; 2. line 619-623.

**Tried.**  out/v_g1.c (verifier: `ga[1] = x` with a parameter): same, 11 of 17 lines ran.

**Open.**  nothing

## `gstore_track_imm`

- hash: 4fce8e19cb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Kills overlapping entries, then records the immediate or drops the entry if a narrow imm does not fit both extensions.

**Needs.**  1. narrow imm fits 0..0x7f/0x7fff

**Checked by.**  1. line 641-645.

**Tried.**  out/v_g1.c, v_g2.c (verifier: `g = 5`, `gs = 7`, `ga[0] = 3`): same, 12 of 19 lines ran.

**Open.**  Narrow-constant sign report concerns the load side, not here.

## `gstore_remove_sym`

- hash: b67583895d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes every global-store entry of sym.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (alias symbols: open report).

**Tried.**  out/v_g2.c (verifier: `ga[i] = x`, `gp[i].b = x` after constant stores to ga[0], gp[0].b): same, 6 of 6 lines ran.

**Open.**  nothing

## `gstore_remove_vr`

- hash: c7adb99b82
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Removes the first global-store entry with stored_vr == vr, then returns.

**Needs.**  1. at most one entry holds a given stored_vr

**Checked by.**  1. stored vr is always a never-redefined PARAM (gstore_track_vr caller), so a redefinition cannot occur: caller guarantees (load_cse.c:2000).

**Tried.**  p1.c, p2.c, v_g1.c ran 2-3 of 5 lines (not 675-676): same.

**Open.**  Two entries with the same PARAM are possible and harmless since the PARAM is never redefined.

## `tvstore_find`

- hash: eb858f68ef
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the entry with equal ptr_vr and btype, or -1.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  out/v_g1.c (verifier: `*p = x; a = *p;` through a parameter pointer): same, 3 of 5 lines ran.

**Open.**  nothing

## `lcse_linear_narrow_reloads`

- hash: 2c50d533a1
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Scans straight-line instructions backwards (up to 64 non-NOP steps) from a sub-word `INT8`/`INT16` local `STACKOFF` load into a plain `VAR` to match a same-slot `STORE` of an unredefined non-64-bit `TEMP` `xv`, and rewrites the reload via `sstore_narrow_reload`.

**Needs.**
1. Runs only when `!ctx->no_stack_fwd && n >= 2` and `"ssa:load_cse:linear_reload"` is enabled, and aborts if the function contains `IJUMP` or `INLINE_ASM`.
2. Any control-flow entry (`JUMP`, `JUMPIF`, `SWITCH_TABLE` entries or default) between the matched store `j` and the load `i` stops the backward search (`tgt[j + 1]`).
3. Any intervening instruction between `j` and `i` that may overwrite the slot or `V` (block-ending ops, calls, returns, asm, nonlocal/chain/trap/VLA/src-update hazards, or any dest touching `V`) stops the search, and `V` cannot be address-taken or volatile so indirect stores cannot alias it.
4. Load `i` (`!tcc_ir_barrel_shift_at`) and store `j` access the exact same local non-`llocal`, non-complex `STACKOFF` offset with `is_lval == 1`, load `btype` `INT8`/`INT16` into `VAR` `v`, and store `btype` equal to `bt`, `INT32`, or `INT16` (for `INT8` load).
5. Store source `x` is a plain non-64-bit `TEMP` (`xv`) whose register is not written between `store + 1` and `i - 1`, and `sstore_narrow_reload` preserves load width and signedness.

**Checked by.**
1. `load_cse.c:1208-1215`: checks `ctx->no_stack_fwd || n < 2 || tcc_ir_opt_pass_disabled("ssa:load_cse:linear_reload")` and returns `0` on `TCCIR_OP_IJUMP` or `TCCIR_OP_INLINE_ASM`.
2. `load_cse.c:1211-1229,1248-1249`: marks `JUMP`/`JUMPIF`/`SWITCH_TABLE` targets and `default_target` in `tgt`, breaking whenever `tgt[j + 1]` is set (stopping both if `i` itself is a target and before any join in `(j, i]`).
3. `load_cse.c:1231-1232,1243-1244,1254-1267`: rejects volatile (`tcc_ir_access_is_volatile`) and non-forwardable/address-taken `VAR` (`vslot_var_forwardable`), breaks on `stop` hazards (`IROP_ENDS_BLOCK | IR_HZ_RETURN | IR_HZ_CALL | IR_HZ_ASM | IR_HZ_NONLOCAL | IR_HZ_CHAIN | IR_HZ_TRAP | IR_HZ_VLA | IR_HZ_UPDATES_SRC`), and breaks on any dest with `irop_get_vreg(d) == v` (`store` stays `-1` unless it is the matching `STORE`).
4. `load_cse.c:1236-1245,1262-1266`: verifies `!tcc_ir_barrel_shift_at`, `STACKOFF`, `is_lval`, `is_local`, `!is_llocal`, `!is_complex`, `bt`/`dbt` compatibility, `VAR` `v`, and matching `irop_get_stack_offset`.
5. `load_cse.c:1271-1283`: checks `x` (`VREG`, `!is_lval`, `!is_local`, `!is_llocal`, `!is_64bit`, `TEMP`), scans `store + 1 .. i - 1` for `redef`, and calls `sstore_narrow_reload(ctx, i, q, xv, src1)`.

**Tried.**
- `out/p14.c` (`same`, static inline `signed char` / `unsigned short` helpers with folded branch) covered `54/70` lines of `lcse_linear_narrow_reloads` (observed `SBFX`/`UBFX` rewrite in `p14.dump`; lines not hit in `p14.c`: `1209`, `1215`, `1223-1228`, `1245`, `1252`, `1255-1257`, `1260`, `1275`, `1279-1280`). `out/p1.c` covered `22/70` lines (`same`).

**Open.**
- Switch-table target stops (`1223-1228`), `IJUMP`/`INLINE_ASM` bailouts (`1215`), `stop` hazard stops (`1255-1257`), `xv` `redef` stops (`1279-1280`), and 64-step limit (`1247`) were verified by code inspection rather than dedicated `DIR/judge` triggers; `sstore_narrow_reload` and `vslot_var_forwardable` bodies are outside this 3-function group and not fully audited.
