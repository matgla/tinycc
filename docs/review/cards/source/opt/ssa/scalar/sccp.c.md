# source/opt/ssa/scalar/sccp.c

## `sccp_apply`

- hash: 90ebbbfbe9
- status: draft
- report: known-bits-asm-address-escape.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Replaces every instruction whose single def the SCCP lattice proved constant by `ASSIGN #const`, deletes constant phis and folds their uses to immediates, and turns CMP/TEST_ZERO operands that read a stack slot or VAR with a known stored constant into immediates.

**Needs.**
1. A cell CONST means the vreg has that value on every execution of its def: lattice sound (not decided here).
2. Phase 1 rewrites only an instruction that is the one def (def_count 1), is not a NOP, has no side effect (volatile access, call, flags writer read later).
3. The immediate has the dest's width/signedness: the 32-bit lattice value fits the dest btype; 64-bit values go to the pool.
4. The removed operand uses are dropped from the use lists (src1 and src2), so later DCE is right.
5. A constant phi is deleted only when every use is an instruction whose src1/src2 holds it and nothing else (no dest, no accumulator, no barrel-shift, no phi use).
6. A use rewritten from a phi adopts the use site's btype/signedness (store width).
7. Phase 1.5 operand fold: the slot or VAR was last written by the constant stored and no write reaches the CMP in between (calls with an escaped address, pointer stores, block copies, asm, other loops, aliases through sibling blocks).
8. The VAR scan (case C) stays inside the block, stops at calls, indexed/post-inc/pointer stores, block copy, asm, and a volatile VAR is skipped.
9. A constant needing a pool load is not substituted when the VAR is still read elsewhere.
10. The value of a narrow slot is re-extended by the load's signedness.
11. The address of the slot has not escaped by any channel the walkers do not see (asm, goto *p loops, loop cap, static chain).

**Checked by.**
1. sccp lattice (not this function; sccp.c: sccp_run).
2. 1882 ssa_opt_has_side_effects; 1876 def_count.
3. 1896-1901 (imm32 or pool, dest.btype); 2059-2062 same for operands. Width of dest: line 1896 uses dest.btype only, narrow temps rely on the lattice holding the already-extended value (sccp.c 1446-1460).
4. 1903-1909, 2064-2069.
5. 1789-1818 (use kind, barrel shift, MLA accum, src position). Only MLA is checked for a third slot; SMLABB/UMAAL/FMA do not exist at that stage (created in opt/ra).
6. 1724-1746 sccp_set_instr_operands_imm.
7. 1956 / 1975 sccp_resolve_stack_load (loop clobbers 978, dominator walk with alias checks 1009-1022, call and escape checks 593, 733). Escape set: sccp_esc_flood (not this function).
8. 1996-2025.
9. 2029-2051.
10. 1051-1054.
11. 973 (asm goto back edge), 416 (opaque asm writes). The known open ones are in docs/bugs: sccp-computed-goto-back-edge.md, sccp-loop-cap-hides-slot-write.md, sccp-constant-address-loses-dereference.md (phi constant used as address, condition 5/known).

**Tried.**
- a1/j1/n1: slot with the address escaped by pointer, by integer, through a struct, via element pointer, via memcpy: same (escape walk held).
- c1/c2/e1: VAR/struct stores through narrower and misaligned casts, volatile cast, pointer-to-element stores between def and CMP: same.
- d1/e1/a2: narrow dest (char/short) with out-of-range constant, 64-bit constant: same.
- f1/h1/h2/h3 (phi constants through side-effecting arms): used as index, shift, divide, signed/unsigned compare, call arg, store value of char/short/int/long long, switch: same.
- k1/l1/m1: non-escaped arrays with stores in branches and loops: same, but earlier passes (SRA, const_local_table) already fold them, so case A and case B (1951-1959, 1975-1979) never produced a constant: weak.
- n1/o1/kb_asm_escape.c: address through asm output before the stores: hit, but the faulty pass is known_bits, not sccp (sccp alone is right); see report.

**Open.**
- Case A/B (TEMP-deref and StackLoc CMP operand fold, lines 1949-1981) were never exercised to a successful fold: earlier passes remove what reaches them. Condition 7 is "attacked, not guarded" for the success path.
- Case C pool check (2029-2051) ran only with small constants; the needs_pool path with a large constant and another reader of the VAR was not tried.
- Condition 5: only the MLA third slot was reasoned; no other SLOT3 op exists at SSA time (not run).
- Debug blocks 1856-1864, 1916-1927 are env-gated, not reviewed.

## `sccp_var_store_value`

- hash: 207c14191c
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** For a STORE that the caller's backward scan has accepted as the write defining a read of a VAR, it returns SCCP_CONST and the value that read sees — the stored source, cut to the read's width and extended by the read's own signedness — or it gives up (SCCP_BOTTOM, or the source's own state).

**Needs.**
1. The STORE is the write that defines the read's bytes: nothing else writes them between the store and the read.
2. The STORE writes the whole read: its access width is the read's width.
3. The stored source is a constant — an immediate, or a TEMP whose lattice cell is CONST.
4. The value returned is the read's value, not the store's: an 8/16-bit read keeps only the low byte/half and extends it by the *read's* signedness, whatever the store's.
5. With via_addr set, the pointer the STORE writes through is `&VAR` with no offset and still holds that address at the store.
6. The read is not of a volatile VAR (a mandated memory access).
7. A load answered from a TEMP source must be re-evaluated when that TEMP's cell changes.

**Checked by.**
1. The caller: `sccp.c: sccp_resolve_var` walks back from the read and stops at the first store, call or opaque-memory op (lines 1097-1213); it never walks past one.
2. Line 1067.
3. `sccp_get_store_src_value` / `_ex` (lines 173-227) and line 1072.
4. Lines 1074-1077.
5. The caller: the chase at lines 1151-1195 accepts only a LEA/ASSIGN/STORE whose source names the VAR itself; an ADD/SUB offset breaks the chain, and an lval-dest STORE (a pointer held in a VAR) is not a def.
6. The caller, lines 1092-1095.
7. Lines 1057 and 1070-1071 hand `*dep_src_pos` back; `ssa_opt_sccp` re-visits the recorded loads when the source position changes.

**Tried.** `out/q2.c` (13 of 15 lines): a signed char, an unsigned char, a short and an unsigned short, each written through a pointer with a constant the width cannot hold, then read and compared — all "same". `out/q12.c` (10 of 15 lines, so 1068 and 1073 ran): a byte store into a short, a byte store and a short store into an int, a store at offset 1, and a store of a non-constant — every one refused or answered correctly, "same". `out/q8.c`, `out/q10.c`, `out/q11.c`: the same shapes with the pointer held in a VAR; nothing folds there and the output is right.

**Open.** Lines 1074-1078 and 1068/1073 were each reached by one program only, never both in one. The via_addr chase resolves only a TEMP-held pointer: `V1 <-- &V0; T0 <-- V1` is not chased, because `V1 <-- &V0` is a STORE with an lval dest and line 1169 refuses it — a missed fold, not a wrong value. I found no program in which the width test at 1067 passes for a store that covers only part of the read.

## `sccp_get_operand_value_ex`

- hash: c61a5e3166
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** It answers "what does this operand hold at this instruction": an immediate as it stands, a TEMP from its lattice cell, a VAR from the in-block backward scan, and an lvalue read of a frame slot from the stack-slot resolver — never the address of a memory read for its value.

**Needs.**
1. An immediate operand is a value, not an address to read through.
2. `*T` (an lval VREG naming a TEMP) reads memory through T's value, never T's own value.
3. The slot a TEMP points to must be an anonymous frame slot, not a VAR's spill placeholder, which unrelated objects share.
4. An lval VAR operand is a memory read this function does not resolve.
5. An lval STACKOFF operand that names a VAR must not be resolved by its offset (that offset is not the var's slot); it goes to the VAR scan by vreg position.
6. An lval STACKOFF with no VAR vreg is a slot read at its own offset, width and signedness.
7. A vreg that is neither TEMP nor VAR (a PARAM, a SYMREF) has no cell.
8. The width and signedness of a slot read are the operand's own.
9. A TEMP cell may answer SCCP_TOP; the caller must treat that as unknown, not as a value.

**Checked by.**
1. `irop_is_immediate` answers "no" for any lval operand (source/ir/tccir_operand.c), which line 1222 relies on.
2. Lines 1228-1240: BOTTOM unless the slot resolves to a constant.
3. `sccp_lea_slot`, lines 159-163, reached through 1231-1232.
4. Lines 1241-1242.
5. Line 1247 skips the offset path; 1258 and 1271-1273 send it to `sccp_resolve_var`.
6. Lines 1245-1255.
7. Lines 1258-1260 and `sccp_cell` (65-73).
8. Lines 1234-1235 and 1249-1251.
9. The caller: `sccp.c: sccp_visit_instr` lines 1487-1490 and 1609.

**Tried.** `out/q14.c` (22 of 38 lines): a CMP on `*p` with p a parameter and with p = &VAR — both take the lval-TEMP branch and `sccp_lea_slot` answers INT_MIN, so line 1239 answers BOTTOM; "same". `out/q8.c`: a CMP whose operand is a VAR reaches line 1273. `out/p08.c` and `out/p09.c`: immediates and TEMP cells at 8, 16, 32 and 64 bits. `out/q13.c` and `out/q15.c`: a struct field, an array element and a pointer to an array element in the compare.

**Open.** Lines 1233-1237 (a TEMP pointer to an anonymous frame slot) and 1246-1254 (an lval STACKOFF) never ran. In every program I wrote, sl_forward, ssa:load_cse or ssa:var_forward had already forwarded the slot before ssa:sccp, or the frontend had loaded it into a TEMP (`out/q13.c`: `CMP T0***DEREF***,#6` reached sccp only as a SELECT's condition, which sccp does not fold). The three open reports on this file all sit behind those two branches, so I did not spend programs there.

## `sccp_eval_binary`

- hash: 8eaef88500
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.** It folds an integer binary op with two constant operands — the shared table plus the SSA-only PACK64 — writing the result and returning 1, and returns 0 when the instruction must stay.

**Needs.**
1. `is_64` is the width the instruction computes at.
2. A 32-bit operand arrives sign-extended, so a 32-bit result must be cut back to 32 bits.
3. A shift count outside [0, width) must not be folded: the ARM shift and a masked x86 shift disagree.
4. A division by zero, and INT_MIN / -1, must not be folded.
5. The four ops the flat tier's const_prop_tmp owns (UMULL, SMULL, UBFX, PDIV) must not be folded here.
6. PACK64 packs two 32-bit halves into a 64-bit dest; with a 32-bit dest there is nothing to fold.
7. An op the shared table does not know must return 0.

**Checked by.**
1. The caller: `sccp.c: sccp_visit_instr`, `is_64 = (dest.btype == IROP_BTYPE_INT64)` (line 1456).
2. Lines 1296-1297.
3. `ir_opt_const_binop` (source/opt/util/const_eval.c:44-46), reached through line 1294.
4. const_eval.c:66-70.
5. Lines 1292-1293.
6. Lines 1286-1290.
7. const_eval.c, `default: return 0`.

**Tried.** `out/p04.c` (12 of 13 lines): 64-bit shifts by 40 and 63, a 64-bit arithmetic shift of a negative value, signed and unsigned 64-bit division and modulo, 32-bit division and modulo at INT_MIN, unsigned 32-bit division and modulo at 0xFFFFFFFF, a 64-bit multiply, a 32-bit rotate and a 64-bit rotate left as shifts, and PACK64 of two 32-bit constants — every value right, "same". `out/p03.c`, `out/p10.c`, `out/q13.c` for the remaining lines.

**Open.** Line 1288 (PACK64 with a 32-bit dest) never ran. No program produced a binop whose dest is INT8 or INT16, so the 32-bit cut at 1296 is untested at a narrow width; the frontend narrows with `SHL #24`/`SAR #24` pairs instead (`out/p01_narrow.c`), which fold as ordinary 32-bit ops. Nothing says is_64 is wrong for a dest narrower than 32 bits.

## `ssa_opt_eval_binary`

- hash: f0cec7148b
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** It forwards to `sccp_eval_binary`.

**Needs.** none beyond the types.

**Checked by.** NOTHING in this function; its only caller, source/opt/ssa/scalar/tmp_block_const.c:196, passes `is_64 = 0` and only for a dest of btype INT32 (line 185), so the width is the caller's to get right.

**Tried.** It did not run in any program judged here: tmp_block_const resolves operands in its own block-local fact table, and every constant in my programs came from a phi or an immediate.

**Open.** Nothing.

## `sccp_visit_phi`

- hash: 80b66475b8
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** For one phi it meets the lattice values of the operands that arrive on executable edges into the destination's cell — BOTTOM when an operand has no cell or is BOTTOM — and queues the destination when the cell changed.

**Needs.**
1. Only operands on executable edges count.
2. An operand with no cell (not a TEMP, or past the cell array) means the phi is not a constant.
3. A BOTTOM operand makes the destination BOTTOM.
4. A TOP operand on an executable edge must not leave a constant destination; that is left to `sccp_force_stuck_phis_bottom`.
5. A changed destination must be queued, or its uses keep a stale value.
6. Every way into the block is an edge in `edge_exec`: a label whose address is taken, an asm goto target and a switch table entry must appear as an edge, or the phi must not be a constant.

**Checked by.**
1. Line 1334.
2. Lines 1338-1342.
3. Lines 1345-1348.
4. Lines 1343-1344 hand it to `sccp_force_stuck_phis_bottom`, which widens such a destination.
5. Lines 1354-1357.
6. NOTHING in sccp.c. source/ir/cfg.c does it: `tcc_ir_cfg_build` makes every label block, asm goto target and switch target a leader, and `cfg_build_edges` gives an IJUMP an edge to each label block.

**Tried.** `out/p06.c`: a computed goto into a join block whose phi is otherwise constant, an irreducible loop with two entries, a four-way switch, a loop with a phi, a diamond — "same". `out/p10.c` (23 of 27 lines): a loop whose back edge never runs, one whose back edge runs, an irreducible loop, a switch join, a three-operand phi, a loop with an early exit, nested loops and a do-while — "same". `out/p04.c` and `out/p11.c` for the rest.

**Open.** Lines 1333 (a pred outside the block range), 1340-1341 (an operand with no cell), 1344 (a TOP operand) and 1345-1347 (a BOTTOM operand) never ran: no program produced a phi with such an operand. Need 6 rests on the CFG, not on this file; the CFG does split a block at every address-taken label, which is what made the computed-goto programs come out right.

## `sccp_force_stuck_phis_bottom`

- hash: b562830133
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** After a sweep it widens to BOTTOM every phi destination that is a constant although an operand arriving on an executable edge is still TOP, queues it, and returns how many it forced.

**Needs.**
1. It must see every phi whose destination is CONST.
2. The TOP operand must be on an executable edge.
3. It must run after every sweep, and a widened cell must be queued so its uses are re-evaluated.
4. An unreachable block's phi cannot be CONST, so skipping it is safe.

**Checked by.**
1. Lines 1367-1373.
2. Lines 1376-1379.
3. Lines 1382-1385, and `ssa_opt_sccp` lines 2210-2213.
4. Lines 1368-1369; `sccp_visit_phi` is only called for a block that is being marked reachable or for one of its operands, so an unreachable block's cells never leave TOP.

**Tried.** Every program judged here. Lines 1374-1386 — the whole payload — never ran in any of them (17-18 of 25 lines at best), so no program produced a phi with a TOP operand on an executable edge.

**Open.** The payload is a safety net for a state I could not build: a cell stays TOP only when its defining instruction was never evaluated — a def that has become a NOP, an instruction appended after the CFG was built (line 1412 returns early), or a FUNCPARAMVAL/FUNCPARAMVOID dest (line 1420 skips them). Whether a real pipeline leaves such a def behind was not looked at.

## `sccp_process_cfg_edge`

- hash: 62916f1829
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** It marks a successor block reachable, meets its phis on every arrival, and on the block's first visit evaluates its instructions and queues an edge to each successor when the block's last real instruction is not a terminator.

**Needs.**
1. Every way out of a block is an edge someone queues: a JUMP, a resolved or unresolved JUMPIF, an IJUMP's label blocks, a SWITCH_TABLE's targets, a fall-through.
2. A block whose last real instruction is one of the six terminators has no fall-through; its edges come from that terminator alone.
3. A block whose last real instruction is not one of them falls through to all its successors.
4. Instructions are evaluated once; later arrivals only re-meet the phis, which is sound because cells only move down.

**Checked by.**
1. `sccp_visit_instr`, lines 1560-1660.
2. Lines 1699-1713.
3. Lines 1710-1713.
4. Lines 1685 and 1693.

**Tried.** `out/p03.c`-`out/p10.c` (25 of 25 lines in most of them): a computed goto, a four-way switch, an irreducible loop, loops with and without a back edge, a block that falls through, a single-block function. `out/q6.c`, `out/q8.c`, `out/q14.c` (21-23 of 25: the phi loop and the fall-through add are not reached in a one-block shape). All "same".

**Open.** The six-op list at lines 1706-1708 is not the same set as `tcc_ir_cfg_instr_ends_flow` in source/ir/cfg.c. An op that ends the flow and is not listed makes sccp queue every successor, which is safe; I found no op that transfers control and is neither listed nor handled in `sccp_visit_instr`. The hidden-entry programs `out/q3.c` and `out/p06.c` came out right because the CFG splits a block at every label that can be entered. `out/q4.c` and `out/q5.c` are hits at -O2/-Os, but in ssa:branch, not here: the known retreuse-ignores-label-address-and-asm-goto.md (reviewer's check).

## `sccp_drop_phi_operand_uses`

- hash: 1075a70b64
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: fact

**Says.** When a phi is deleted it removes, from each operand's use list, the one SSA_USE_PHI entry that names this block and this operand's slot.

**Needs.**
1. The (block, slot) pair identifies this phi: no other phi in the same block has the same operand vreg at the same slot.
2. Exactly one such entry exists per operand.
3. The destination's own uses are already popped, so a phi that names its own destination as an operand cannot be disturbed.
4. Removing an entry must not disturb a walk over the same list.

**Checked by.**
1. NOTHING.
2. NOTHING in this function; the SSA construction (source/ir/ssa.c) records them.
3. The caller: `sccp_materialize_const_phis` lines 1830-1835 pop the destination's uses before calling.
4. The caller: the same lines, and the use list is not being walked at that point.

**Tried.** `out/p11.c`: two phis and three phis in one block taking the same value from the same predecessors, one of them constant and one not, at a join and at a loop header — "same". `out/p04.c`, `out/p10.c` (10 of 11 lines).

**Open.** Line 1754 (`if (!vi) continue`, an operand that is not a TEMP) never ran. Need 1 is unsatisfied on paper: two phis in one block can share an operand vreg at the same slot when one predecessor assigns the same value to both variables, and the loop then removes whichever entry comes first. In `out/p11.c` the surviving entry still names the same vreg, block and slot, so nothing observed depends on which phi it belonged to; whether a later pass uses the slot to find the phi was not looked at.

## `sccp_cell`

- hash: a778e39462
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the lattice cell of a TEMP vreg, NULL for anything else or a position beyond `cells_cap`.

**Needs.**  none beyond the types (an out-of-range TEMP reads as BOTTOM, which is the safe answer).

**Checked by.**  NOTHING.

**Tried.**  p10_narrow, p12_indexed, p17_walkers: same.

**Open.**  nothing.

## `sccp_meet`

- hash: 592ed6cac5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Lowers `cell` to the meet of its state and `value`, returning 1 when the state changed.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  9 of 9 lines ran in p10_narrow, p12_indexed, p17_walkers: same.

**Open.**  nothing.

## `sccp_set_bottom`

- hash: 68a9ac1f9b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Makes `cell` BOTTOM, returning 1 unless it already was.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  p10_narrow, p12_indexed, p17_walkers: same.

**Open.**  nothing.

## `sccp_add_cfg_edge`

- hash: 47e5b53c84
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks CFG edge pred->succ executable once and queues its index on the CFG work list.

**Needs.**
1. `edge_exec` has `num_blocks * num_blocks` entries, so `pred * num_blocks + succ` is in range.
2. The growth doubles `cfg_wl_cap` before the store at line 109.

**Checked by.**
1. The caller that allocates `edge_exec` (sccp.c: `sccp_run`); NOT checked here.
2. line 104-108.

**Tried.**  Lines 99, 105-107 (bounds reject, growth) never ran: p5_asmgoto, p8_blockcopy (many blocks) same. Growth not reached.

**Open.**  Whether an edge to a block outside the CFG is ever dropped wrongly (line 98-99): callers pass `instr_to_block` results, -1 for none.

## `sccp_add_ssa`

- hash: c0f90e2a41
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Appends a TEMP position to the SSA work list, growing it first.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  Lines 115-117 (growth) not reached in any program; p10_narrow, p12_indexed same.

**Open.**  Growth path unexercised (needs more than 64 requeues in one function).

## `sccp_add_mem_dep`

- hash: cf892122b5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Records (src_pos, load_idx) once in `mem_deps`.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program (no store-to-load was forwarded to a point that adds a dependency): p10, p12, p15, p16, p17.

**Open.**  Not exercised.

## `sccp_get_operand_value`

- hash: 4259deadf1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Lattice state and value of an operand: immediate -> CONST, TEMP -> its cell, anything else -> BOTTOM.

**Needs.**
1. An immediate operand is never an lval (address to read through).
2. `*out` is left untouched when the state is not CONST, and callers do not read it then.

**Checked by.**
1. `tccir_operand.c: irop_is_immediate` (returns 0 for `is_lval`).
2. callers at sccp.c:1455, 1482 test `st == SCCP_CONST` first.

**Tried.**  11 of 11 lines ran; p10_narrow (signed/unsigned 8/16/32/64-bit constants), p12: same.

**Open.**  nothing.

## `sccp_lea_slot`

- hash: 858dca7fb6
- status: draft
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Frame slot a TEMP address names, or INT_MIN when it is `&VAR` or unresolvable.

**Needs.**  none beyond the types (`stack_resolve.c: ssa_opt_resolve_lea_stackloc_ex` decides; INT_MIN is the safe answer).

**Checked by.**  NOTHING.

**Tried.**  p15_blockcopy, p16_postinc (`p = s.v + 1`, `*p++`): same.

**Open.**  nothing.

## `sccp_indirect_slot`

- hash: a6dea33a29
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Stack offset a LOAD/STORE/LOAD_INDEXED/STORE_INDEXED reaches through its TEMP base, or INT_MIN.

**Needs.**  none beyond the types (INT_MIN whenever the index or scale is not an immediate or the base is `&VAR`).

**Checked by.**  NOTHING.

**Tried.**  p10_narrow, p12_indexed, p16_postinc: same.

**Open.**  nothing.

## `sccp_get_store_src_value`

- hash: 87fa4fcb75
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Constant a matching STORE writes (immediate or CONST source cell), with the source TEMP's position; else BOTTOM.

**Needs.**
1. The source is not an lval (a stored load is not a constant).
2. The forwarded value is re-narrowed by the load's own width and signedness.

**Checked by.**
1. sccp.c: `sccp_scan_block_for_stack_store` matches only `store_btype == load_btype` (line 618); an lval immediate is refused by `irop_is_immediate`; an lval VREG source has no CONST cell only if it is a load - NOT tested here.
2. `sccp_resolve_stack_load` lines 1050-1053 (only on the `sccp_get_store_src_value_ex` / resolve path; the direct call at line 619 in the scan does not re-narrow, it relies on `store_btype == load_btype`).

**Tried.**  p10_narrow n1-n9 (unions of signed/unsigned char, short, int, long long; store through one member, read the other, in a loop): same.

**Open.**  A same-width store and load of different signedness is forwarded raw by the scan (line 619); p10 shows the backend extends correctly, the fold itself does not normalise. Not a miscompile seen.

## `sccp_get_store_src_value_ex`

- hash: d544d636bb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Like `sccp_get_store_src_value`, and also resolves a STORE whose source is a stack slot or a slot address (value of the earlier store to that slot).

**Needs.**
1. `instr_idx` is the index of the load the walker starts from.
2. A STACKOFF source is a plain frame slot (local, not llocal, not a VAR's placeholder).
3. The resolved value is narrowed by the source's own btype and signedness.

**Checked by.**
1. caller sccp.c: `sccp_resolve_var` (passes `idx`).
2. line 205, 207.
3. line 219 (`irop_get_btype(src)`, `src.is_unsigned`).

**Tried.**  Did not run in any program (p10, p12, p15, p16, p17).

**Open.**  Not exercised.

## `sccp_btype_bytes`

- hash: 26c5361662
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Access width per btype; 8 for anything unknown.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  p10_narrow (INT8/16/32/64), p12_indexed (byte into int, short into int): same.

**Open.**  IROP_BTYPE_FUNC reported as 4: not looked at (host pointers are 8 bytes; no program may depend on it).

## `sccp_store_target_off`

- hash: 38c2aa5323
- status: draft
- report: sccp-indexed-store-width-taken-from-base-register.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Stack offset a STORE or STORE_INDEXED writes, with its btype; INT_MIN when unresolvable or the dest is a VAR's placeholder.

**Needs.**
1. A VAR-destined STACKOFF store is not a frame slot (line 259-261).
2. `store_btype` is only written when an offset is returned.
3. STORE_INDEXED width is the width of the stored value (open report: it is taken from the base operand).

**Checked by.**
1. line 259-260.
2. lines 265-267, 271-273.
3. NOTHING (open report).

**Tried.**  17-18 of 20 lines ran (p12_indexed x1-x8, p16_postinc g1-g3): same; line 261 not reached.

**Open.**  STORE_POSTINC returns INT_MIN here by falling to line 276; its callers handle it through `sccp_*_base_off`.

## `sccp_store_may_escape`

- hash: 2e3fb07ff8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  0 when the STORE's destination is provably not an unknown frame slot (STACKOFF local, resolved TEMP base, or a register write); 1 otherwise.

**Needs.**
1. A STACKOFF lval local whose vreg is a VAR writes no tracked slot (line 285 answers 0 for it, while `sccp_store_target_off` answered INT_MIN for the same operand).
2. A non-lval local dest is a register write, not memory.

**Checked by.**
1. NOTHING.
2. NOTHING (comment at line 292 only).

**Tried.**  Did not run in any program. p4_vardef (`int *q = &V; *q = 9; V = 10; return *p`): same, but the walkers did not run.

**Open.**  Condition 1 is the doubtful one: the comment in `sccp_store_target_off` says load sites refuse a VAR operand by offset; this function silently drops the same store. Not reached by any program of this group.

## `sccp_esc_add`

- hash: aaedb3f3bb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Appends an escaped extent [lo, hi) to the escape list, growing it first.

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  Did not run (p13_escape, p17_walkers: the escape path was folded before sccp at -O2).

**Open.**  Not exercised.

## `sccp_esc_classify`

- hash: 56c62d6189
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  How an op uses a stack address: ESCAPE (leaves the function), SAFE (read or compared), FLOOD (flows into the dest, follow its uses).

**Needs.**
1. ESC_SAFE for LOAD_POSTINC / LOAD_INDEXED base (role 0) holds only if the incremented pointer has a visible def that the flood follows.
2. ESC_SAFE for STORE dest-as-base (role 2) holds only if the caller then proves the store disjoint by offset.
3. CMP and TEST_ZERO of an address never write through it.

**Checked by.**
1. NOTHING.
2. sccp.c: `sccp_slot_addr_escapes` / the store walkers call `sccp_store_target_off`, and an unresolvable store is `sccp_store_may_escape` = 1.
3. NOTHING.

**Tried.**  Did not run in any program. p16_postinc g1-g3 (`*p++` then `wp(p)`): same; p13_escape (address through global, through uintptr_t, through phi, one past the end, through a struct by value): same.

**Open.**  Conditions 1 and 3 untested at this function (programs did not reach it).

## `sccp_op_writes_opaque_memory`

- hash: 52d9db4a5e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 for inline asm, non-local control and VLA ops.

**Needs.**  Every op that writes memory invisibly carries IR_HZ_ASM, IR_HZ_NONLOCAL or IR_HZ_VLA.

**Checked by.**  NOTHING (op property tables elsewhere).

**Tried.**  2 of 2 lines ran (p12, p15, p16, p17): same. Inline asm and alloca in p13 e7/e8: same (walkers not reached).

**Open.**  nothing.

## `sccp_frame_extent`

- hash: fe3f31d8b4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Byte range of the frame object holding (or ending at) offset `off`; the whole frame when the layout cannot say.

**Needs.**
1. Extents are [start, start + size) with the same offset convention as stack operands.
2. The object ending at `off` (a one-past pointer indexed back) is merged in.
3. An unrecorded object gives the whole frame.

**Checked by.**
1. `frame.c: tcc_ir_frame_object_at` builds `start, start + size`; the block copy walker uses the same convention.
2. lines 426-427, 433-435.
3. lines 428-432.

**Tried.**  11 of 16 lines ran in p15_blockcopy: same. Lines 429-431 (no object) not reached.

**Open.**  A pointer more than one byte past an object's end (two past, negative index into a previous object) is outside both extents: undefined behaviour, not tried.

## `sccp_extent_overlaps`

- hash: 6b845d5a50
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether memory reached through a frame address at `off` may overlap [lo, hi).

**Needs.**  none beyond the types.

**Checked by.**  NOTHING.

**Tried.**  3 of 3 lines (p15): same.

**Open.**  nothing.

## `sccp_block_copy_may_hit`

- hash: 7ded551ed4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Whether a BLOCK_COPY's destination [offset, offset + size) may overlap [lo, hi); 1 unless dest is a plain STACKOFF and the size an immediate.

**Needs.**
1. The copy writes exactly `size` bytes starting at the dest's stack offset (same convention as frame extents).
2. A dest with a vreg or a non-immediate size answers 1.

**Checked by.**
1. NOTHING (reads `tcc_ir.h`: "src2 = IMM32 size in bytes", "dest = STACKOFF destination").
2. lines 460-462.

**Tried.**  Did not run in any program (p8_blockcopy, p15_blockcopy b1-b9 with memset, struct copy from const, compound literal, memcpy: same; the copies were folded or the walkers not reached).

**Open.**  Not exercised at this function.

## `sccp_var_def_clobbers_slot`

- hash: 6877e6be72
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when `q` defines an address-taken VAR (a write to the var's real slot), 0 for store-family ops and other dests.

**Needs.**
1. Every def op of a VAR has `has_dest` set in `irop_config`.
2. The store-family ops are examined by the store walkers instead.
3. A VAR that is not `addrtaken` has no reader through a slot.

**Checked by.**
1. NOTHING.
2. the callers (scan line 608, no_aliasing 674, resolved_write 742, loop walkers) all test the store ops after this.
3. line 565-566.

**Tried.**  10-11 of 14 lines (p12, p15 b8, p16, p17): same; line 572 (clobber) not reached.

**Open.**  Line 572 never reached: a def of an address-taken VAR between a matched store and a load was not produced in a form that survives to sccp (p15 b8: `*p = 9; V = V + 1; r += *p`).

## `sccp_scan_block_for_stack_store`

- hash: 73cefe96dc
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Scans one block backwards from `start_idx` for the store that last writes [soff, soff + width): CONST with its value, BOTTOM on any aliasing or unknown write, TOP at the block start.

**Needs.**
1. `start_idx` is inside `bb` (`instr_idx - 1` of the load, or `end_idx - 1` of a dominator).
2. A store of the same slot and btype is forwarded with the load's width and signedness.
3. A call clobbers only slots whose address escaped.
4. An unresolved STORE that `sccp_store_may_escape` calls safe is skipped.
5. NOPs are skipped; everything else that writes memory is either a store op, BLOCK_COPY, POSTINC or opaque.
6. Partial overlap by bytes (`store_hi > load_lo && load_hi > store_lo`).

**Checked by.**
1. callers in `sccp_resolve_stack_load_raw` (lines 981, 992).
2. line 618 requires `store_btype == load_btype`; signedness: NOTHING here (line 619 calls the non-narrowing `sccp_get_store_src_value`).
3. lines 591-595.
4. lines 611-616.
5. lines 587, 597-607.
6. lines 625-629.

**Tried.**  30-31 of 44 lines (p10, p12, p16, p17): same. Not reached: 590 (var def clobber), 593-595 (call in the same block), 598-606 (POSTINC, opaque, BLOCK_COPY in the block), 612-615, 623, 629. p11_loops (store and load in one loop body, continue, switch, goto out, nested loops): same, walkers not reached at -O2. p6_loops: unclean, my program read an uninitialised element.

**Open.**  Lines 593-606 and 629 never ran: a call, memset, `*p++ = v`, alloca or a partial-overlap store in the same block as the load, after a matching store, was not reached by any program. Condition 2's signedness half is NOT ensured on this path.

## `sccp_store_indexed_base_off`

- hash: 584b795e17
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Array-base slot of an indexed or post-increment store whose base is a TEMP address; INT_MIN otherwise.

**Needs.**  none beyond the types (INT_MIN is safe).

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program.

**Open.**  Not exercised.

## `sccp_no_aliasing_between`

- hash: c2c4e3585e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when no instruction between a matched store and the load (linear IR range) may write the loaded slot.

**Needs.**
1. Every path from the store to the load lies in the linear range or in a loop the loop scans cover (comment line 651).
2. An unresolved indexed store is judged by its base object's extent.
3. Any other unresolved write answers 0.

**Checked by.**
1. NOTHING here; `sccp_resolve_stack_load_raw` line 978 (`sccp_loop_clobbers_slot`) and 1009 (`sccp_loop_writes_slot_between`) cover loops, `sccp_has_asm_goto_back_edge` asm-goto loops; computed goto: open report sccp-computed-goto-back-edge.md.
2. lines 687-692.
3. lines 694-695.

**Tried.**  Did not run in any program (all matched stores were in the entry block, which uses `sccp_resolved_stack_write_between`).

**Open.**  Not exercised; condition 1 is the one the open computed-goto report breaks.

## `sccp_indexed_store_base_off`

- hash: 55b704d67b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Like `sccp_store_indexed_base_off`, also accepting a direct STACKOFF base.

**Needs.**  none beyond the types (INT_MIN is safe).

**Checked by.**  NOTHING.

**Tried.**  Did not run in any program.

**Open.**  Not exercised.

## `sccp_resolved_stack_write_between`

- hash: ede0ea765e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when something between an entry-block store and the load may write the slot: a var def, an escaped call, an opaque op, a block copy, an overlapping store, an indexed store into the same object, or an unresolved pointer store that may escape.

**Needs.**
1. `store_idx` is in the entry block and the range is a superset of every path (caller's choice at sccp.c:1019-1020).
2. An unresolved STORE_INDEXED / POSTINC whose base cannot be resolved answers 1 (line 751-752).
3. An unresolved pointer STORE is skipped only when `sccp_store_may_escape` says 0.
4. NOP is harmless here (not tested, falls through all tests).

**Checked by.**
1. sccp.c: `sccp_resolve_stack_load_raw` lines 1015-1022.
2. lines 750-752.
3. lines 756-759.
4. the tests at 730-742 are op-specific, so a NOP reaches `continue` at 744.

**Tried.**  22-25 of 38 lines (p10, p12, p15, p16, p17): same. Not reached: 731-739 (var def, escaped call, opaque op, block copy), 749-754 (unresolved indexed), 757-760 (pointer store).

**Open.**  The clobber half of the function (lines 731-739, 749-760) never ran: p13_escape and p17_walkers put calls, memset, `*q++`, alloca and var defs between the store and the load, but at -O2 those loads were promoted before sccp.

## `sccp_operand_is_volatile_frame`

- hash: 17e0521940
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  1 when a volatile operand is a frame slot or a TEMP address of one.

**Needs.**
1. Every volatile access to a frame object reaches an operand that is lval or a base (`is_base`).
2. A volatile access through an unresolvable TEMP is missed (answers 0).

**Checked by.**
1. sccp.c: `sccp_volatile_frame_access` passes `store_base` / `load_base` for the indexed and post-increment ops.
2. NOTHING.

**Tried.**  4 of 8 lines in p9_vol (volatile local struct member, volatile int array): same.

**Open.**  Condition 2 not tried (a volatile object read through a pointer that is a phi of two addresses).

## `sccp_volatile_frame_access`

- hash: 6b935e621a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Once per function: does any operand access a volatile frame object? Then no slot load is resolved.

**Needs.**
1. `func_has_volatile_access` is set for every function with a volatile operand.
2. Dest, src1 and src2 cover every operand slot (accum is not looked at).

**Checked by.**
1. NOTHING (frontend flag).
2. lines 940-945.

**Tried.**  7 of 20 lines (p9, p10, p12): same. p14_volatile (volatile local, volatile global, cast pointer store): same, walkers not reached.

**Open.**  The scan loop (934-948) never ran: no program with a volatile access reached a slot load at sccp.

## `sccp_has_asm_goto_back_edge`

- hash: 74f8fa81b8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Once per function: does an asm goto jump to a label at or above it? Then no slot load is resolved.

**Needs.**
1. `tcc_ir_asm_goto_target` returns instruction indices comparable with `i` (the loop index).
2. `func_has_asm_goto` is set whenever an INLINE_ASM carries labels.
3. Forward asm-goto edges (not a back edge) are in the CFG so the dominator walk is right.

**Checked by.**
1. `asm.c: tcc_ir_asm_goto_target` returns `tcc_ir_label_insn(...)`, an instruction index.
2. NOTHING.
3. `cfg.c: cfg_build_edges` adds every label of an INLINE_ASM as a successor.

**Tried.**  7 of 12 lines (p9, p10, p12, p16, p17): same. Not tried: the scan itself; the host clang here rejects `asm goto` (`expected ')'`), so no program with one can be judged.

**Open.**  Scan loop (962-966) unexercised; cannot be judged on this host.

## `sccp_resolve_stack_load`

- hash: 4ca12672c7
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Resolves a load of slot `soff` at `instr_idx` to the last store's constant, then narrows it to the load's width and extends by the load's signedness.

**Needs.**
1. An 8/16-bit slot is re-extended by `load_unsigned`; a 32-bit unsigned load is left sign-extended and its consumers must treat it so.
2. `*out` is unchanged when the result is not CONST.

**Checked by.**
1. lines 1050-1053; for INT32 unsigned NOTHING here.
2. lines 1048-1049.

**Tried.**  7-8 of 9 lines (p10 n1-n9: unions signed/unsigned char, short, int, long long; n5 `u > 5u`, `u / 3u` on 0xFFFFFFFF): same. Line 1053 (16-bit) not reached.

**Open.**  32-bit unsigned values leave as negative int64; the consumers that compare unsigned (`sccp_eval_cond`) were right on n5, not looked at further.

## `sccp_loop_clobbers_slot`

- hash: d9d67bad57
- status: draft
- report: sccp-loop-cap-hides-slot-write.md, sccp-computed-goto-back-edge.md, sccp-indexed-store-width-taken-from-base-register.md, complex-narrow-int-argument-size-differs-caller-callee.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Returns 1 when the linear loop ranges around a load, merged while they overlap, hold something that may write the
loaded bytes; 0 when the load is in no range or nothing there may write them.

**Needs.**
1. Every cycle through the load has a back edge that `tcc_ir_detect_loops` reports.
2. The merged span holds every instruction of every cycle through the load.
3. The cached ranges still cover the cycles when `sccp_apply` asks again after rewriting.
4. Every instruction in the span that can write the frame is looked at.
5. A store's resolved offset is in the same frame space as `soff`, and an unresolved one counts as a write.
6. The store width is at least the number of bytes written.
7. The load width is at least the number of bytes read.
8. No volatile frame object is resolved.

**Checked by.**
1. asm goto: sccp.c:973. Cap and computed goto: open reports. SWITCH_TABLE backward target and nonlocal goto: NOTHING.
2. sccp.c:791-810. By argument: every cut between the lowest and highest point of a cycle is crossed by a backward jump, whose
   range overlaps its neighbours. This holds only if 1 holds.
3. NOTHING (I assume `sccp_apply` only removes edges; not read).
4. sccp.c:816-822. A VAR def: 572. Calls, BLOCK_COPY, asm, VLA, nonlocal ops: 818-819. CALLARG_STACK, INIT_CHAIN_SLOT and a
   non-STORE op with a frame lvalue dest that is not a VAR: NOTHING.
5. sccp.c:825, 831; VAR placeholder: 260; indirect through a VAR base: 170.
6. sccp.c:826 with `sccp_btype_bytes`. STORE_INDEXED: open report. A STORE of a struct over 8 bytes or of a complex value
   (btype gives one element): NOTHING.
7. sccp.c:779 (struct or unknown gives 8). A load wider than 8: NOTHING.
8. sccp.c:973 (`sccp_resolve_stack_load_raw`).

**Tried.**
- 1: c12 (switch with `goto top` in each case) same. c3 (nonlocal goto from a nested function): clang rejects it, so it was not
  judged; the -O1 IR after ssa:sccp keeps the read of the slot, nothing folded.
- 2: c7 (loop body laid out before and after the header) same.
- 3: nothing run for it alone.
- 4: c9 (`_Complex int` arithmetic through a pointer) same.
- 6: c1, c2, c5 (`_Complex float`/`double` assigned in a loop) same; c4 (16-byte struct assigned in a loop) same, but the span
  scan did not run. c10 (`_Complex short`) hit, from the call ABI and not from this function: the assignment is a memmove
  call. c13 (`_Complex short` argument, no loop) o0.
  c10 and c13 are the known bug docs/bugs/complex-narrow-int-argument-size-differs-caller-callee.md
  (complex-narrow-int-arg-takes-two-words.md duplicates it). No program showed a wide STORE reaching line 826.
- 5: c6 (phi of pointers) same; c11 (by-value struct parameter written in the loop) same; c8 (address-taken parameter) missed.
- 7: nothing run.

**Open.**  Conditions 3 and 7 were not attacked. 4 and 6 are weak: I found no IR form that would break them, and did not
search the front end for one. The nonlocal goto case needs a gcc-only comparison on target. The "same" results prove nothing.

## `sccp_materialize_const_phis`

- hash: 3b024a2632
- status: draft
- report: sccp-const-phi-deleted-while-store-base-reads-it.md, sccp-constant-address-loses-dereference.md, sccp-indexed-store-width-taken-from-base-register.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Replaces every instruction read of a phi that SCCP proved constant with an immediate, deletes the phi, and returns the number deleted.

**Needs.**
1. The cell is CONST only if every operand on an executable edge has that value.
2. The use list holds every reader of the phi dest.
3. No reader is another phi.
4. Every slot of every reader that names the dest is rewritten (src1/src2 only).
5. No reader has a barrel shift that applies to the replaced operand.
6. A reader uses the value, not the memory it points to.
7. The immediate means the same value at the use's width and signedness (narrow, 64-bit).
8. A store keeps its access width.
9. The backend accepts an immediate in that slot of that op.
10. The deleted phi leaves no stale use or def records.

**Checked by.**
1. sccp.c: sccp_visit_phi, sccp_force_stuck_phis_bottom
2. use_def.c: ssa_opt_build_chains (initial build only; later passes must maintain it)
3. 1793
4. 1808-1809 for the MLA accumulator only; NOTHING for a store destination/base (new report)
5. 1795
6. NOTHING (sccp-constant-address-loses-dereference.md)
7. 1732-1733, 1826-1829
8. 1732; tccir_operand.c: tcc_ir_set_src1 (see sccp-indexed-store-width-taken-from-base-register.md)
9. NOTHING
10. 1831-1837

**Tried.**
- 4: broke it: out/i1.c (hit), out/s2.c (wrong code, fixed address).
- 7: u32 all-ones widened to u64, add, mul, to double; narrow signed/unsigned phis; 64-bit constant (out/w.c, out/l.c): same.
- 9: switch, shifts, divide, subtract from constant, array index (out/o2.c): same; it was not checked that each op still read the phi when this function ran.
- 2: nothing aimed at it.

**Open.**  Line 1809 (MLA bail) and 1820-1821 never ran in any judged program. Completeness of use lists after other passes was not audited.

## `sccp_resolve_var`

- hash: 6120c852d1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns SCCP_CONST with the value a VAR read sees when the nearest write in the same block (an immediate ASSIGN, a STORE to V, or a STORE through a pointer chased to &V) is constant; otherwise SCCP_BOTTOM.

**Needs.**
1. V is not volatile.
2. `use` reads V's own slot: it is not `*V` and not `&V`.
3. The defining write is on every path to the read.
4. No call, asm, setjmp or VLA op between the write and the read changes V.
5. No other memory write between them may hit V (anonymous slot, pointer, indexed, post-increment, block copy), including a write through a deref destination on a non-STORE op.
6. A post-increment op that advances V (V as base pointer) counts as a def of V.
7. The write has the width and offset of the read, extended with the read's signedness.
8. The pointer chase proves the store address is &V at the time of the store: no pointer on the chain changed between its def and the store.
9. A constant taken from a TEMP cell is re-evaluated when that cell is lowered.

**Checked by.**
1. 1093-1095.
2. `*V`: sccp.c:1241 (`sccp_get_operand_value_ex`, VREG-tag operands only); the LOAD path that calls this function directly (sccp_visit_instr) has NOTHING. `&V`: sccp.c:1449/1474 reject local operands for ASSIGN/STORE/binary; for CMP, TEST_ZERO and LOAD, NOTHING.
3. 1097 (walk stays in the block), 1215.
4. 1102-1104.
5. STORE: 1135-1148, 1151-1198; indexed/postinc/block copy: 1207-1211. Non-STORE op with a deref destination: NOTHING (1106-1119 only compares the destination vreg with V).
6. Address-taken V: 1207-1211 (STORE_POSTINC only). A non-address-taken V, and LOAD_POSTINC: NOTHING.
7. STORE paths: sccp_var_store_value 1067 and 1074-1077 (width, not offset). Immediate ASSIGN (1111-1115): NOTHING.
8. 1167-1171 and 1185-1187 (direct redefinitions), 1179 (an lval source ends the chase). A call or pointer store that rewrites an address-taken pointer which is itself the store's base (`V***DEREF`): NOTHING.
9. The monotone re-sweep at sccp.c:2144 in the pass driver. This function's operand-path caller drops dep_src_pos (1272-1273), so the sweep is the only guard there.

**Tried.**
- 2: `&x` compared, masked and subtracted (e.c): the function did not run.
- 5: `*p += 1`, `*&x = c` (l.c): same.
- 6: nothing built that targets it.
- 7: char/short/unsigned reads of an int, int reads of a long long, float/double/_Bool targets (i.c, j.c): same. `_Complex int` parts (c.c, t.c): the complex object did not reach the function.
- 8: a callee or `*pp = &y` redirects p before `*p = 5` (a.c, b.c): same, p is first copied to a TEMP from an lval source, so the chase stops. h.c (redirect by `*pp` and memcpy) and s.c (same in a setjmp function): the function did not run. d.c: barely ran. m.c (p chosen in a loop): did not run.
- 9: loop-carried TEMP stored to x and then branched on (p.c, q.c, r.c): same. n.c, o.c (used in arithmetic): did not run.
- Also k.c (pointer store that may miss, asm memory clobber, memset, byte-indexed store): same.

**Open.**
- Weak: only about 20 programs, several never reached the function. Binary and ASSIGN operands that are lval are rejected before the call, so few source shapes get here.
- Conditions 2 (`*V` in the LOAD path) and 8 (`V***DEREF` with an address-taken V) depend on IR shapes I never produced. I did not establish that no pass produces them.
- A `*V` read folded to V's constant would only show with a fixed absolute address, which the host judge cannot run.
- The nested-function (static chain) variant was rejected by clang and not run; the call stop at 1102 covers it by reading.

## `sccp_set_instr_operands_imm`

- hash: 482319cb1b
- status: draft
- report: sccp-const-phi-deleted-while-store-base-reads-it.md, sccp-constant-address-loses-dereference.md, sccp-64bit-op-sign-extends-word-operand.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces each src1/src2 operand of instruction `idx` that names `old_vr` by `imm`, keeping the use's btype and signedness.

**Needs.**
1. Every slot that names `old_vr` is src1 or src2 (not a store base/dest, not the fourth slot).
2. The operand reads the value of `old_vr`, not the memory it points to (`is_lval` clear).
3. `src2` has no barrel-shift annotation.
4. The constant, read at the use's btype and signedness, is the value the use read from the register (narrow truncation and extension).
5. A 64-bit or double use gets both halves right (imm32 is sign-extended; a 32-bit value in a 64-bit operation is extended as the operation reads it).
6. A STORE_INDEXED / STORE_POSTINC value keeps its access width.
7. The op's backend accepts an immediate in that slot.
8. No other flag of the old operand (`is_complex`) matters to the use.
9. `old_vr` cannot match an operand without a vreg, or the immediate just installed.

**Checked by.**
1. sccp.c: sccp_materialize_const_phis, 1808 (MLA accumulator) and 1810-1817. Incomplete for a store dest: open report. UMAAL, SMLAxx and FMA* also have a fourth slot, but they are made only in opt/ra, after this pass (grep, not run).
2. NOTHING (open report).
3. sccp.c: sccp_materialize_const_phis, 1795.
4. 1732-1733 keep the use's type. Truncation of the value itself: NOTHING.
5. NOTHING (open report for the evaluator side).
6. 1732; tccir_operand.c: tcc_ir_set_src1, 1679-1683.
7. NOTHING.
8. NOTHING.
9. `old_vr` is a TEMP: sccp.c: sccp_materialize_const_phis, 1779-1784.

**Tried.**  All judged "same", so attacked, not guarded.
- 4: int phi 0x1ff, 0x12345 and 0xffffff80 read as signed/unsigned char and short, in shift, divide, compare, float conversion, call argument, bitfield store (out/a.c, b.c, c.c).
- 5: phi of -1 and 0x123456789a as 64-bit, truncated and shifted; -0.0, 0.0, denormal double and float (out/b.c, d.c).
- 6: byte and half stores at an indexed address (out/c.c).
- 7: array index, shift count, switch value, multiply, widening multiply, clz/ctz/popcount/bswap, divide (out/c.c, d.c).
- 8: `_Complex float` set in both arms (out/b.c); it is not known that this made a const phi.

**Open.**  Inline asm operands, indirect call or computed goto on a constant, and a constant base of LOAD_INDEXED / LOAD_POSTINC were not tried. Line coverage does not show which use ops reached the function, and no IR was dumped to confirm that each attack made a const phi.

## `sccp_visit_instr`

- hash: b58d618db2
- status: draft
- report: sccp-load-through-var-pointer-gives-pointer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Updates the lattice cell of the TEMP an instruction defines and marks the CFG edges its jump can take.

**Needs.**
1. A LOAD from a VAR reads V's own slot, not `*V`.
2. The value forwarded from V has the width and signedness of the read.
3. ASSIGN/STORE: the source is a value, not a memory read or a local address.
4. ASSIGN/STORE: the constant is truncated or extended to the dest width (8, 16, 32, 64).
5. Binary op: both operands are values, extended as the operation reads them.
6. A fused barrel shift is never ignored.
7. CMP operands read as values: `&V` is not V's content, `*T` is not T.
8. The CMP/TEST_ZERO found before a JUMPIF is the one that sets its flags on every entry.
9. Every successor of a reachable block that can run gets an edge (switch, computed goto, asm goto).
10. Memory forwarded to a load has no write between, on any path (calls, asm, pointers, loops).

**Checked by.**
1. NOTHING (line 1507); broken, see report.
2. Store path: sccp.c:1067, 1074-1077. ASSIGN path (lines 1111-1114 of sccp_resolve_var): NOTHING.
3. Line 1449.
4. Lines 1459-1460 for 32 bits. 8/16-bit dest and 32-to-64 extension: NOTHING.
5. Lines 1474-1475; extension: open report sccp-64bit-op-sign-extends-word-operand.md.
6. Lines 1439, 1621-1648.
7. `*T`, `*V`: sccp.c:1228-1242. `&V` (lines 1607-1608, 1654): NOTHING.
8. Lines 1581-1583 take the previous non-NOP instruction; that the JUMPIF is not a jump target: NOTHING.
9. Line 1673 for switch and IJUMP; asm goto: NOTHING in this function (the caller was not read).
10. Helpers (sccp_resolve_var, sccp_resolve_stack_load); open reports cover several gaps.

**Tried.**
- 1: `p = (int *)8; x = *p;` with `p` address-taken: hit (out/b.c, out/e.c), report sccp-load-through-var-pointer-gives-pointer.md.
- 2: signed/unsigned char and short through address-taken variables, union reads of a word: same (out/c.c, out/d.c).
- 4: narrow casts and `_Bool` in a loop, u32 to u64 and int to s64: same (out/f.c, out/c.c).
- 7: `&v == (int *)5`, `(unsigned)&v != 3u`: same (out/a.c, out/f.c); the constant CMP path with `&V` was not shown to run.
- 8: not attacked.
- 9: computed goto joining two labels: same (out/g.c); asm goto not attacked.
- extra: `_Complex int` arithmetic: same (out/g.c).

**Open.**
- `sccp_get_store_src_value` (line 187) returns a TEMP's constant even when the source is `*T`. It looks like the same
  missing condition as 1 on the store path; out/h.c did not break it, and it was not shown that the shape occurs.
- Barrel-shift CMP (lines 1621-1637), TEST_ZERO branch folding (1656-1663) and the stack-slot LOAD paths (1523-1553)
  mostly did not run in these programs: weak there.

## `sccp_loop_writes_slot_between`

- hash: 36207f82c0
- status: draft
- report: sccp-store-forward-misses-write-placed-above-store.md, sccp-loop-cap-hides-slot-write.md, sccp-computed-goto-back-edge.md, sccp-indexed-store-width-taken-from-base-register.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns 1 if a detected loop lying wholly between instruction `from_idx` and `to_idx` may write the load's bytes.

**Needs.**
1. Every cycle that can run between the store and the load is covered by a loop that is examined.
2. The loop list is complete (no cap, every kind of back edge).
3. A write in an examined loop by STORE / STORE_INDEXED / STORE_POSTINC is seen, with its true width.
4. A write by a call (by-ref argument, escaped address, static chain) is seen.
5. A write by asm, setjmp or VLA ops, or by BLOCK_COPY, is seen.
6. A def of an address-taken VAR is seen.
7. An unresolved indexed store is judged against its array.

**Checked by.**
1. NOTHING: line 852 drops a range that starts at or above the store, and the caller's linear scans do not see it either (new report).
2. NOTHING here (reports: loop cap, computed goto).
3. Lines 888-902; width from `sccp_store_target_off` (report: indexed-store width).
4. Lines 860-872 for direct address arguments; the rest by the caller's `sccp_resolved_stack_write_between` / `sccp_no_aliasing_between` (`sccp_slot_addr_escapes`), only for calls inside the index range (see 1).
5. Lines 876-882.
6. Line 886.
7. NOTHING here (line 903); the caller's linear scans do it.

**Tried.**
- 1: `out/a2.c`, `c2.c`, `d2.c` hit. The first versions (`a.c`-`d.c`, load as a MUL or ADD operand) never reached the function.
- 4, 7: `out/e.c` (call with `&a[1]-1` in a loop, variable-index store in a loop): same, 36 of 53 lines ran.

**Open.**  Weak on lines 865, 877-881, 885-887, 893-896 and 902: not run by `e.c`. Static chain not probed (the one nested-function program was rejected by the host compiler). `tcc_ir_detect_loops`' 50-instruction range extension was not attacked.

## `sccp_resolve_stack_load_raw`

- hash: 0d496c3694
- status: draft
- report: sccp-computed-goto-back-edge.md, sccp-loop-cap-hides-slot-write.md, sccp-indexed-store-width-taken-from-base-register.md, sccp-store-forward-misses-write-placed-above-store.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08; re-reviewed 2026-12-15 (dropped closed sccp-write-laid-out-before-dominating-store.md, sccp-switch-table-back-edge.md)
- kind: fact

**Says.**  Returns SCCP_CONST with the stored value when the nearest store to frame slot `soff` (same btype), in the load's block or a dominator, still holds at the load; otherwise SCCP_BOTTOM.

**Needs.**
1. The slot is not volatile.
2. No path from the store to the load writes the slot, including paths that leave the linear range `(store, load)`.
3. Every cycle that can run between the store and the load is seen, whatever closes it (JUMP, switch table, IJUMP, asm goto).
4. Writes by calls, pointer stores, block copies, asm, setjmp and VLA ops between them count.
5. A def of an address-taken VAR counts, including a STORE-op def of that VAR.
6. The nearest store has the load's exact width and offset, and any other overlapping write gives BOTTOM.
7. The re-scan picks the same store the first scan took the value from.
8. The stored source is a constant.

**Checked by.**
1. 973
2. L978 (`sccp_loop_clobbers_slot`), L1010 (`sccp_loop_writes_slot_between`), L1020 (`sccp_resolved_stack_write_between` for entry block), L1022 (`sccp_no_aliasing_between` for non-entry blocks); closed `sccp-write-laid-out-before-dominating-store.md` fixed at L1009–1023.
3. L973 (`sccp_has_asm_goto_back_edge`), L978 and L1010 (`sccp_loop_clobbers_slot` / `sccp_loop_writes_slot_between` now cover switch-table backedges too; closed `sccp-switch-table-back-edge.md`). IJUMP and loop cap: open reports.
4. 981, 992, 1020, 1022 through the helpers, inside the linear range only
5. NOTHING seen for the STORE form: `sccp_var_def_clobbers_slot` skips STORE ops, and `sccp_store_may_escape` returns 0 for a local lval dest
6. 981, 992 (helper lines 618-629); indexed width: open report
7. 997-1006 (same test as the helper; STORE_POSTINC makes the first scan return BOTTOM)
8. helper line 621

**Tried.**
- 2: backward-goto layout with a conditional write, struct and array: hit (2 programs).
- 3: switch state machine with `goto L` and with `continue`: hit (2 programs).
- 5: `*p = 3; v = 9; return *p` through `p = &v`: missed, the function did not run.
- 4: variable-index store between a constant store and the load: same (37 of 51 lines).

**Open.**  Condition 5 was run once and never reached the function. Calls with a non-escaping slot, setjmp, asm, block copy and 64-bit or float slots were not attacked. The escape analysis (`sccp_slot_addr_escapes`, `sccp_store_may_escape`) was not reviewed. Line 1016 indexes `matched_idx` before the `>= 0` test of line 1018; it looks unreachable by condition 7.

## `sccp_slot_addr_escapes`

- hash: e7e402b26b
- status: draft
- report: known-bits-var-address-lost-over-call.md, known-bits-call-ignores-indexed-stack-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 if a call may write the frame bytes [load_lo, load_hi): the function has nested functions, asm, setjmp, a VLA or a LEA, an address operand it cannot place, or some frame address (or a temp derived from it) reached a call argument, a return, or a store to memory whose frontend object overlaps the range. Otherwise 0.

**Needs.**
1. Every way a frame address can reach a callee is seen: direct operand, temp chain, store to memory, phi, VAR copy, asm, nested function, struct copy.
2. An escaped address covers the whole object it points into, one past the end included.
3. Flow through temps follows every use of a derived temp, with a fresh visited set per seed.
4. Anything untrackable (VAR/PARAM vreg, odd operand encoding, depth over 128, non-instruction use) makes the answer "everything".
5. Per-op roles are right: base of a store/load is safe, a stored value or an index escapes.
6. The object table is valid (frame not relaid out, objects recorded), else whole frame.
7. The scan sees the IR as it is when the call is judged (the result is cached once, `esc_done`).

**Checked by.**
1. 483-486 (asm, setjmp, VLA, LEA), 509-515, 519-529, 531-535; sccp.c: sccp_esc_classify for the rest. Stores of an address to a local slot go through ESC_ESCAPE (line 322).
2. 427, 517: sccp_frame_extent unions the objects at off and off-1.
3. 358-360, 526 (visited reset), 403.
4. 348-357, 344-347, 362-364, 511-514, 476.
5. 314-336 (not tried for every op).
6. 428-431: whole frame when the layout cannot say.
7. NOTHING: `esc_done` caches the first scan. If SCCP rewrites operands (for example a folded address) before a later call is judged, the cache is stale. No program found where this matters.

**Tried.**
- a1/c3/c4: array/struct objects, one-past pointer indexed back (`a+4` then `-4+n`), struct by-value return into a local, memcpy/memset, loop with moving `q-i`, function pointer call, `(char*)&a + 0`: same.
- d2: struct inner array, address round trip through `long`, asm "r"(&a), VLA, pointer array r[2], pointer to array: same.
- a3: union char write, address through `long`, `*pp`: hit on the t3 line only (481 want, 431 at -O1/-O2/-Os), the b1.c shape below.
- b1.c: `p=&s.b[0]; setp(p+2, v)` gives 431, want 481. It is not sccp: TCC_DISABLE_PASS=sccp does not fix it, known_bits does (verified at -O1 and -O2). IR: `V0 <-- T8 ADD #4; T9 <-- V0 ADD #8; PARAM0 T9`, and known_bits folds the return to #431: known-bits-var-address-lost-over-call.md (a VAR holding a frame address derived by ADD is dropped).
- c1.c: hit (want `5 4921 9 6 7`, -O1 up `5 4321 3 6 7`; verifier correction, it was listed as same). t2 `setp(&a[v&3], 9)` (`T2 <-- Addr[StackLoc] ADD T1`): known-bits-call-ignores-indexed-stack-address.md; t3 `p=a; p+=3; setp(p-(v&1), 9)` (`V0 <-- V0 ADD #12; T2 <-- V0 SUB T1`): known-bits-var-address-lost-over-call.md. known_bits off fixes -O1/-O2, sccp off does not.
- d1: `(char*)a + i*j` (MLA path), `a+i*j`, `&a[i]` plus `p+1`: hit (want `19 931 651 10`, -O1 up `1 731 651 10`); known_bits off fixes it, sccp off does not. t1 (`T1 <-- Addr[StackLoc] ADD T0`): known-bits-call-ignores-indexed-stack-address.md; t2 (`V0 <-- Addr[StackLoc] ADD T1`, passed as V0): known-bits-var-address-lost-over-call.md. (t1 stores an int into a char array, an aliasing liberty; t2 alone shows the bug.)

**Open.**  Lines 504-505 (MLA accum role), 513-514 (odd local encoding), 533-535 (STORE_INDEXED with a non-STACKOFF local base), and 523/526-527 (FLOOD of an op with no dest) never ran in any program, so Need 5 and 4 are only read, not run. c2, a2, a4 (pointer-to-pointer, va_list, ternary-selected addresses) were "missed": sccp never reached a call there, so those shapes are untested for this function. Need 7 is unchecked. Every hit is a known known_bits bug (above); none is in this function.

## `ssa_opt_sccp`

- hash: f33ab667af
- status: draft
- report: sccp-cmp-takes-store-through-var-pointer-as-var-write.md, ptr-local-fwd-takes-deref-as-slot-template.md, sccp-const-phi-deleted-while-store-base-reads-it.md, sccp-constant-address-loses-dereference.md, sccp-computed-goto-back-edge.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-14
- kind: fact

**Says.**  Runs SCCP over the TEMPs to a fixpoint, then rewrites constant phi uses, constant defs and constant CMP/TEST_ZERO operands; returns the number of rewrites.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. A TEMP with no def site starts BOTTOM, not TOP.
2. A reachable def never leaves a used TEMP at TOP in a way that drops an operand of a constant phi.
3. Every way into a block that can run gets an executable edge (fall-through, empty block, goto *p, asm goto, switch, longjmp, nonlocal goto).
4. A phi in the entry block also accounts for the value on function entry.
5. The loop stops only at a fixpoint: every cell and edge that depends on a changed one is re-evaluated.
6. An instruction index or vreg position used here is inside the CFG map and the cell array.
7. A deleted constant phi has every use rewritten to the immediate.
8. A substituted immediate is read with the same width and signedness as the value it replaces.
9. A def rewritten to `ASSIGN #k` is the TEMP's only def and has no effect besides the value.
10. Phase 1.5: the definition accepted for a VAR operand writes V's own slot (not memory V points to).
11. Phase 1.5: that definition covers the same bytes the CMP reads (offset and width).
12. Phase 1.5: nothing between the definition and the CMP writes V.
13. Phase 1.5: a volatile VAR is never replaced.
14. Phase 1.5 cases A/B: the stack load resolves to the value on every path.

**Checked by.**

1. sccp.c:2115-2119.
2. sccp.c: sccp_visit_instr (falls to BOTTOM for unhandled defs); sccp_force_stuck_phis_bottom, 2130/2210.
3. sccp.c:2129-2142, 1698-1713; cfg.c: cfg_build_edges. An all-NOP entry block adds no edge at 2133, which only makes the rest unvisited.
4. NOTHING in this function (rests on SSA construction).
5. sccp.c:2145-2213 (final re-sweep).
6. sccp.c:2164, 2188, 1937, 1403 (index), 70 (cell position).
7. sccp.c:1791-1818 (open: STORE base, constant address).
8. sccp.c:1732-1734.
9. sccp.c:1876, 1882.
10. NOTHING: broken, sccp-cmp-takes-store-through-var-pointer-as-var-write.md.
11. NOTHING.
12. sccp.c:1999-2003, 2020-2025 (calls, indexed/postinc/block/opaque writes, non-stack STORE). Doubtful: 2022 continues past any stack-slot STORE; a non-STORE op with a deref dest does not stop the scan.
13. sccp.c:1991-1994.
14. sccp.c: sccp_resolve_stack_load_raw (not reviewed here; open reports on its forwarding).

**Tried.**

- 2/3: nlg.c (nonlocal goto), j.c (setjmp/longjmp, computed goto loop): same.
- 4: entry.c (label at function start, do-while over a parameter): same.
- 8: i.c (u64 all-ones phi, unsigned 0x80000000 phi widened, switch on a constant phi): same.
- 10: a.c, b.c, e.c: hit (ssa:sccp off gives the right output).
- c.c, d.c: hit, but by ptr_local_fwd (ptr-local-fwd-takes-deref-as-slot-template.md); g.c, h.c, its controls: same.
- 11: part.c (partial writes through casts of &x), un.c (union, half of a long long): same; the writes went through TEMP pointers, which stop the scan.
- 12: k.c (memset, memcpy, *(&x) on an address-taken int), vp1.c-vp6.c (stores through pointer variables): same.

**Open.**  out/sh/s1.c-s6.c are unclean (obj read and written in one argument list): they prove nothing. No program ran the mem-dep re-evaluation loop (2186-2192), the entry block with trailing NOPs (2132) or the edge-matrix exit (2095). Condition 11 was not reached by a direct VAR store of another width. sccp_visit_instr, sccp_resolve_var and the stack-load walkers were read only where the driver depends on them. Not checked: whether a post-increment's in-place update of a TEMP can exist when this pass runs; the 100000 edge-matrix limit (only skips). While probing, a separate bug in ptr_local_fwd was found (out/d.c, ptr-local-fwd-takes-deref-as-slot-template.md).

## `sccp_esc_flood`

- hash: f7659f3fa9
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Propagates the frame-object escape extent `[lo, hi)` from a `TEMP` vreg `vr` along all value uses (`SSA_USE_INSTR` and `SSA_USE_PHI`), adding `[lo, hi)` to `s->esc` or setting `s->esc_all = 1` when tracking stops or cannot prove safety.

**Needs.**
1. Depth overflow (`depth > 128`), non-`TEMP` vreg (`VAR`/`PARAM`/invalid), or missing `vinfo` sets `s->esc_all = 1`.
2. Cycles in the SSA def-use graph terminate via `visited[pos]` (in-bounds for `vinfo_cap` when `vi != NULL`).
3. Phi uses (`SSA_USE_PHI`) conservatively mark `[lo, hi)` as escaped via `sccp_esc_add`.
4. Every instruction operand slot where `vr` can appear as a value (`src1`, `src2`, `MLA` `accum`, `FMA`/`FMS`/`FNMS` `accum`, `STORE*` `dest`) is classified via `sccp_esc_classify`: calls/returns/memory stores/indexed stores/unknown destless ops escape `[lo, hi)`, `ESC_FLOOD` ops with `has_dest` recurse on `dest`, and deref-only reads/compares/store-bases are `ESC_SAFE`.
5. Any `ESC_FLOOD` op where `vr` escapes directly (e.g., `FUNCCALLVAL` calling `vr` as a function pointer, `BUILTIN_APPLY` passing `vr` as args block, or `dest.is_lval` on a non-`STORE` op) must mark `[lo, hi)` escaped rather than flooding `dest`.

**Checked by.**
1. `depth > 128` at `sccp.c:344`; `vr < 0 || TYPE != TEMP` at `348`; `!vi` at `354`.
2. `visited[pos]` at `358-359` (`sccp_slot_addr_escapes:477` allocates `vinfo_cap` bytes; `ssa_opt_vinfo` bounds `pos < vinfo_cap`).
3. `vi->uses[u].kind != SSA_USE_INSTR` -> `sccp_esc_add` at `362-364`.
4. `src1`/`src2`/`MLA`/`STORE*` slots scanned at `374-393`; `sccp_esc_classify` at `395`; `ESC_ESCAPE` / `!has_dest` / `ESC_FLOOD` at `396-404`. `FMA`/`FMS`/`FNMS` `accum`: NOTHING.
5. `FUNCCALLVAL` (`src1` = `vr`) and `BUILTIN_APPLY` (`src2` = `vr`) hit `default: ESC_FLOOD` on `dest` rather than `ESC_ESCAPE`: NOTHING.

**Tried.**  `out/t14_sccp_esc_cov2.c`, `out/t18_sccp_esc_cov3.c` (`same`, reaching 38/52 lines in `t18`: dynamic `a + idx`, diamond `PHI`, loop cycle `p = p + 1`, `STORE` and `clobber_ptr` escape checking `a[0]` after call).

**Open.**  Lines `345-346, 349-350, 355-356, 359, 369, 382, 385-387, 400-401` (recursion depth cap, non-TEMP flood, `MLA` accum, destless `ESC_FLOOD`); whether `TCCIR_OP_BUILTIN_APPLY` with a local array can fail to mark the array escaped in `sccp`.
