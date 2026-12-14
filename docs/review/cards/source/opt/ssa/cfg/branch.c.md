# source/opt/ssa/cfg/branch.c

## `ssa_opt_prune_unreachable_phis`

- hash: 477fca4fe2
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: fact

**Says.**  Returns how many phi operands it removed: in every block the IR can still reach it deletes, from that block's phis, the operands whose `pred_block` is no
longer reachable, and keeps the SSA use lists of the operands in step.

**Needs.**

1. A block that can still execute must not be called unreachable, or the operand carrying its value into a join is dropped.
2. Reachability must come from the IR's present terminators: the CFG's own succs/preds go stale as soon as a JUMPIF folds.
3. Every pred of a join must own exactly one operand per edge in each phi there, so "the operand of a dead pred" is a thing that exists.
4. A phi of a reachable block must keep at least one operand.
5. Every operand of every phi of the block that names one dead pred must go, not only the first.
6. The use record of a dropped operand must leave its vreg's list, and the records of the operands shifted down must be renumbered.
7. That bookkeeping must stay inside the target block: a record of the same vreg in another block must survive.
8. A `pred_block` outside [0, num_blocks) must be left alone (the entry edge of a phi carries -1).
9. Phis of blocks nothing reaches must be left alone.
10. The returned count must be exactly the number of operands removed: callers add it to their own change count and gate further work on it.
11. The reachability array and the per-block marker array must each be released once, on every path.
12. The marker array must hold `num_blocks` bytes and be cleared before each block.

**Checked by.**

1. branch.c:131-175 (`ssa_opt_compute_reachable_blocks`: JUMP, JUMPIF, RETURNVALUE/RETURNVOID/TRAP, IJUMP and SWITCH_TABLE through `bb->succs`, else fall-through). The one edge it does
   not follow is an `asm goto` label (branch.c:172-174 pushes only the fall-through) and NOTHING in this function tests for it; it is the caller that keeps phis out of such a
   function (`source/ir/ssa.c: ssa_has_unsupported_ops` -> `tcc_ir_ssa_construct` returns NULL, and regalloc_entry.c then installs an all-NULL `block_phis`).
2. branch.c:136-142 and 153-174.
3. `source/ir/ssa.c:847` (`pred_block` is `cfg->blocks[df].preds[pi]`); no other code adds or removes phi operands (`ssa.c:38` creates them, `branch.c:96` removes them).
4. NOTHING in this function. It follows from 1 and 3: a reachable block has a reachable pred, and that pred owns an operand. The walker's over-approximation (it pushes the
   fall-through of a noreturn call, branch.c:172-174, which the CFG has no edge for) can only keep more blocks alive, never fewer.
5. branch.c:208-211 marks each dead pred once and 220-223 calls `ssa_drop_phi_edge` once per (pred, block); `branch.c:59-97` drops every operand with that `pred_block`.
6. branch.c:65-78 (removal) and 81-95 (renumbering). It is sound because the records of one vreg in one block are indistinguishable between that block's phis, and per slot the
   demand (removals plus conversions) never exceeds the supply.
7. branch.c:70-72 matches `idx == target_block_idx` as well as `slot`.
8. branch.c:208.
9. branch.c:200.
10. branch.c:216-228 (the before/after sums over the block's phi list).
11. branch.c:231 frees `reachable` and it is the only exit; `seen_pred_owner` is a `small_sequence`, whose cleanup attribute frees it at scope exit.
12. branch.c:197 sizes it to `nb` and branch.c:203 clears `nb` bytes; `ir_opt_reach_push` (block_scan.c:249) marks `seen[idx]` before pushing, so the worklist of
    `num_blocks` entries cannot overflow. The `BranchU8Seq_init`/`BranchIntSeq_init` return values are not tested (branch.c:113, 197): NOTHING, an allocation failure would
    fault on the first `memset`/push.

**Tried.**

- `out/p4_hidden_entries.c` — a merge only an `asm goto` enters and one only a computed goto enters: same, 21 of 33 lines; such a function has no phi, so prune drops nothing.
- `out/p6_switch_phi.c` — two case labels of one block, so a phi holds two operands of one pred: same, 33 of 33 lines.
- `out/p7_big_switch.c` — 200 cases, so the marker array leaves its 128-byte inline buffer: same, 33 of 33.
- `out/p8_loop_const.c` — a loop-computed constant folding a branch and a switch: same, 33 of 33.
- `out/p9_noreturn_after.c` — a noreturn call in front of a join whose other arm dies: same, 33 of 33.
- `out/p10_switch_into_loop.c` — a `goto` into a loop body plus a dead arm: same, 33 of 33.
- `out/p11_latch_dies.c` — the back edge dies and the header phi loses its latch operand: same, 33 of 33.
- `out/p15_zero_operand_phi.c` — every CFG pred of a join dies while the walker keeps the join alive through the noreturn fall-through: same, 33 of 33, no wrong code
  and no compiler error.
- `out/p16_one_vreg_two_blocks.c` — one vreg in the phis of two blocks, one of them with dead preds: same, 33 of 33.
- `out/p17_many_drops.c` — 150 cases and two phis at the join: same, 33 of 33.
- `out/p2_switch_default.c`, `out/p5_phi_const_fold.c`, `out/p12_basic_join.c`, `out/p13_two_phis_one_vreg.c`, `out/p14_zero_operand_phi.c` — valid programs whose folds
  land before the CFG exists, so no dead pred ever reached a phi at SSA time (14 to 21 of 33 lines): they show nothing.
- Two programs of my own were invalid (a `printf` with two conversions and one argument, and a loop that never ends); they were removed.

**Open.**

- The `asm goto` and label-address gap of the walker (branch.c:168-174) is real, and only `ssa.c:156` keeps it from mattering; prune has no check of its own. If that gate is
  ever loosened, prune needs one. Tried only through `p4_hidden_entries.c`.
- A phi of *live* code left with no operand: I could not build a valid program in which it happens, because the walker's extra edge after a noreturn call only ever keeps dead
  code alive.
- I did not review what the later consumers do with a phi that lost operands (`ra_resolve_phis`, `ssa:phi_simplify`, `ssa:dup_diamond`, `ssa:dead_loop`); I only
  established that no code but `branch.c:96` changes `num_operands`.
- The programs were judged at the judge's own levels; I did not check separately that prune is reached in the `-Os` build.

## `ssa_fold_return_const_reuse`

- hash: fe7dbbd491
- status: draft
- report: retreuse-jump-to-nop-before-return.md, retreuse-ignores-label-address-and-asm-goto.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Rewrites `RETURNVALUE #C` into `RETURNVALUE V` when the return is entered only through the `==` edge of the `CMP V,#C` / `TEST_ZERO V` (C == 0) that sits right before the JUMPIF, so the backend reuses V's register (-O2 and -Os only).

**Needs.**
1. The returned operand is a plain integer immediate (no symbol, no lval) and the level is -O2 or higher.
2. Nothing falls through into `ret_idx`: the live instruction before it is JUMP, RETURN, TRAP, IJUMP or SWITCH_TABLE.
3. The JUMPIF `==` is the only way in: no other JUMP, JUMPIF or switch-table entry targets `ret_idx`.
4. No jump enters elsewhere: a jump that targets a NOP slot between the diversion before it and `ret_idx` (the slot falls through into the return).
5. No other entry exists: `goto *p` to an address-taken label, and `asm goto` labels.
6. The JUMPIF is `TOK_EQ`, and the instruction just before it (NOPs skipped) is the TEST_ZERO (C == 0) or the CMP against exactly C that sets its flags.
7. V is a plain register value (PARAM, VAR or TEMP; no lval, no symbol) and nothing changes it between the compare and the return.
8. V has the width of the returned constant (same btype), so the register holds C and not only C in its low bits; a float or double cannot take the path (-0.0 == 0).
9. The use list of V is updated for the new use, when V has one.

**Checked by.**
1. branch.c 1511-1514 (sym / lval / immediate; `optimize < 2`).
2. branch.c 1520-1529.
3. branch.c 1534-1566 (`target == ret_idx` for JUMP, JUMPIF and SWITCH_TABLE entries and default; `npred != 1`, `bad` for JUMP or a non-EQ JUMPIF).
4. NOTHING (the scan compares `target == ret_idx` only; a jump to a NOP slot before it is not counted. Report: retreuse-jump-to-nop-before-return.md).
5. NOTHING (IJUMP and asm goto are not looked at, and `func_has_label_addr` / `func_has_asm_goto` are not tested. Report: retreuse-ignores-label-address-and-asm-goto.md).
6. branch.c 1561 (`TOK_EQ`), 1572-1603 (flag-setter is the previous live instruction; TEST_ZERO needs `cval == 0`; CMP needs the immediate `== cval`, either operand order).
7. branch.c 1589, 1595, 1602-1605 (not sym, not lval, vreg >= 0, type PARAM / VAR / TEMP). That nothing changes V is by the shape: the JUMPIF `==` edge goes straight to `ret_idx` with no instruction between, so only 4 and 5 can break it.
8. branch.c 1607 (`irop_get_btype` equal). Floats: the compares are FCMP or a library CALL, which the matcher at 1580-1601 does not accept.
9. branch.c 1612-1614 (`ssa_opt_vinfo`, `ssa_opt_add_use_instr`).

**Tried.**  Items 4 and 5 have reports; the others have no NOTHING.
- Condition 4 (new bug): `out/b2.c`, `out/b1.c`, `out/a2.c` (judged "hit", O2/Os give 4 for 5). The slot is made by `t = a*3 + c; (void)t;` at the label, which an SSA pass NOPs.
- Condition 5 (new bug): `out/c1.c` (`goto *p`, "hit"), `out/e1.c` (`asm goto`, "hit"). `out/c2.c` with an empty asm body is "same" (nothing jumps).
- Condition 2: `out/a1.c` (`f`: fall-through from a non-diverting instruction): refused at 1528, same.
- Condition 3: `out/f1.c` (switch table with the case label that also takes `goto`; the table scan at 1547-1555 ran), `out/f2.c` (two JUMPIF `==` into one return; one `==` and one `!=`; a mix of jumps from two sides), `out/h1.c` (`<` then `==` on the same V; a loop with `continue`): all "same" via `npred != 1` or no match.
- Condition 8: `out/c4.c`, `out/d1.c`, `out/d2.c`, `out/g1.c` (signed and unsigned char / short, values built by a truncation, loaded through a pointer): the btype test at 1607 refuses, so no rewrite and "same". `out/c3.c` (float and double `x == 0.0` with -0.0): never reaches the rewrite, the flag-setter is FCMP.
- 64-bit, bool, enum, unsigned 0xFFFFFFFF, pointer null: `out/e2.c`, `out/g2.c` rewrote (1611-1613 ran) and gave the right result.
- Nothing was run with the gen switched off: `branch_gens` is a hand-written table with no `gen:` switch, and `ssa:guard_collapse` calls `ssa_opt_branch` too.

**Open.**
- Condition 6: a JUMPIF whose own index is a jump target (the flags then come from another path than the `T` just above it) was not built; the front end puts CMP and JUMPIF together; I did not read the passes that could separate them.
- Condition 8: a narrow V and a narrow rv with equal btype (INT8 / INT16) was never reached; every try was refused at 1607. So whether such a V can hold C only in its low bits is not shown either way.
- The fix of the two reports is the same place: a test for all entries between the diversion and `ret_idx`, and a function-level test for label addresses and asm goto. After it a third look at 3 to 5 is worth it.
- About 20 programs judged; the shapes `x == C` inside inlined code and SELECT-free diamonds (pr106433, pr40570, 920812-1) were not run.

## `eval_cond`

- hash: 04340afd1e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** result (0/1) of one of the ten integer comparison tokens over two known 64-bit values; -1 for any other token.
**Needs.** 1. tok is a relation token of an integer CMP/flag consumer. 2. v1 and v2 are in the compared width, so that the U tokens (uint64 compare) decide by the low 32 bits.
**Checked by.** 1. line 36 (default -1) and both callers, `branch.c: ssa_fold_cmp_jumpif` 1061 and `ssa_fold_test_zero` 1136, drop a -1. 2. `branch.c: ssa_cmp_values_const` 489-492 cuts both to 32 bits unless src1 is INT64; a sign-extended pair orders like a zero-extended one because bit 31 decides.
**Tried.** none.
**Open.** nothing.

## `ssa_block_for_instr`

- hash: a3660ce58a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** block index of instruction `instr_idx` from `cfg->instr_to_block`, or -1 when there is no cfg/map or the index is outside [0, num_instrs).
**Needs.** 1. the map matches the current instruction order. 2. callers take -1 as "unknown" and skip what needs the block.
**Checked by.** 1. NOTHING (indices keep their order; appended ones get -1 at line 44). 2. `branch.c: ssa_rewrite_jumpif` 252, 257; `ssa_no_write_between` 547-548; `ssa_fold_test_zero` 1115.
**Tried.** p18 (JUMPIF folded to JUMP), p7, p5, p8: 4 of 4 lines, correct.
**Open.** nothing.

## `ssa_drop_phi_edge`

- hash: 74a85abfce
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** removes from every phi of `target_block_idx` the operand that comes from `dead_pred_block`, its SSA use entry, and renumbers the slot of each operand shifted down.
**Needs.** 1. the target block index is valid. 2. the edge dead_pred -> target is really dead on every path. 3. the dropped operand's use entry is found and removed. 4. every operand shifted from slot s to s-1 has its use slot decremented. 5. phi operand order stays consistent with what phi resolution expects.
**Checked by.** 1. line 55. 2. NOTHING (left to the callers: `ssa_rewrite_jumpif` 252/257 after the JUMPIF became JUMP/NOP, `ssa_opt_prune_unreachable_phis` for an unreachable pred, switch_fold). 3. lines 69-75 (a missing entry only leaves a stale use). 4. lines 81-94. 5. NOTHING.
**Tried.** for 2: p18 folds a JUMPIF in a function with a phi at a merge; only 4 of 32 lines ran (the dead edge had no phi operand), so lines 58-96 are not exercised at all.
**Open.** 2 and 5: no program reached the operand loop; a hidden entry into the target from the "dead" pred (computed goto, asm goto) is not looked for here.

## `ssa_rewrite_jumpif`

- hash: a99e850314
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.** turns the decided JUMPIF at `j` into an unconditional JUMP (taken) or a NOP (not taken) and prunes the phi operands of the edge that died.
**Needs.** 1. the condition of the JUMPIF is constant on every path that reaches j. 2. `taken` is the truth of that condition. 3. the target index in the dest immediate is a valid instruction. 4. the fall-through is the block of j+1. 5. the dead edge has no other live entry. 6. the JUMP keeps its target operand.
**Checked by.** 1. callers: `branch.c: ssa_fold_cmp_jumpif` 1055-1066, `ssa_fold_redundant_flag_cmps` 1715-1722 (stops at merge points). 2. callers. 3. lines 243-244 with `ssa_block_for_instr` 44: an invalid index gives -1 and no pruning. 4. line 245: j as last instruction gives -1 and no pruning. 5. NOTHING (lines 252, 257 only skip the case target == fall-through). 6. lines 248-250.
**Tried.** for 5: p18 (`if (x != 0) { if (x != 0) return r + 1; return 3; }` with r a merge value) folds the inner JUMPIF to JUMP: 12 of 17 lines, correct.
**Open.** the not-taken path (248-253) did not run under the judge; when the target index or j+1 is outside the map the dead edge keeps its phi operand (cleaned later by `ssa_opt_prune_unreachable_phis`), not shown wrong.

## `ssa_flag_consumer_tok`

- hash: a1913aff88
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** condition token of the JUMPIF/SETIF at j; for a SELECT at j only when it has no barrel and the next non-NOP instruction is not another flag reader; -1 otherwise.
**Needs.** 1. j is the first non-NOP after the flag setter. 2. nothing between the setter and j writes flags. 3. no other reader of the same flags exists after a JUMPIF/SETIF consumer. 4. for a SELECT: the next non-NOP is not a reader, and none follows further on.
**Checked by.** 1. callers (1050, 1131, 1415 via `ir_skip_nops_forward`). 2. by construction: only NOPs are skipped. 3. NOTHING. 4. lines 276-282 for the next instruction; NOTHING for a reader at a distance.
**Tried.** for 3 and 4: p17 (`p = (a == b); q = (a != b);` and `?:` then a second consumer): the frontend emits one CMP per consumer, so no reader is left without a setter; correct except for the bitfield fault.
**Open.** 3 and 4: a CMP with two consumers where the first is a SETIF, or a reader after SELECT and a non-reader, was not produced from C.

## `ssa_rewrite_flag_consumer`

- hash: 6c3b4fa2ff
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.** rewrites the consumer at j to the decided outcome: JUMPIF to JUMP/NOP (`ssa_rewrite_jumpif`), SETIF to `ASSIGN dest, #0/#1`, SELECT to `ASSIGN dest, winning arm` with the losing arm's use dropped.
**Needs.** 1. result is 0/1 and the truth of the token. 2. j is a JUMPIF/SETIF/SELECT whose token was read. 3. SETIF: an imm32 0/1 of the dest's btype is a valid ASSIGN for that dest, src2 cleared. 4. SELECT: arms are `cond ? src1 : src2`, the dropped vreg's use goes, the chosen arm is a valid ASSIGN source. 5. no other reader of the folded flags remains.
**Checked by.** 1. callers (`eval_cond`). 2. `ssa_flag_consumer_tok`. 3. lines 296-299; NOTHING for a register-pair dest. 4. lines 301-309. 5. NOTHING (see `ssa_flag_consumer_tok` 3, 4).
**Tried.** for 3: p10 (`long long s64(int a, int b) { return a == b; }`): not folded by this pass, same output. p17: SETIF -> ASSIGN #1/#0 and SELECT -> ASSIGN both ran (wrong only through the bitfield fault); p11, p13: 10 of 20 lines, correct.
**Open.** 3: a 64-bit SETIF dest is not refused (no `irop_needs_pair` test).

## `ssa_vreg_is_bool01`

- hash: 5cb83662c5
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when vreg `vr` has exactly one instruction def and it is a SETIF, BOOL_AND/BOOL_OR, a 1-bit UBFX, or an `AND #1` (no pair dest, no barrel, immediate non-lval mask).
**Needs.** 1. a TEMP (vinfo exists). 2. exactly one definition in total. 3. def op in the list; for AND/UBFX: imm src2, not lval, no barrel, no pair. 4. mask is 1, or UBFX width is 1.
**Checked by.** 1. lines 319-322 (`ssa_opt_vinfo` is NULL for other vreg types). 2. line 322 counts instruction defs only; NOTHING for a phi def. 3. lines 333-336. 4. line 340.
**Tried.** for 2: p2 (`while (k-- > 0) b = (x == y); return !!b;`) and p1: a parameter stays a PARAM vreg outside vinfo and an initialiser is a second def, so no TEMP with a phi and one def carrying another value was found; p1 9 of 21 lines, p13 15 of 21, correct.
**Open.** 2 (`ssa_opt_def_total` not used).

## `ssa_var_block_def_src`

- hash: 954522d566
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** index of the most recent slot definition of VAR `vr` in block `bb` before `use_idx`, with its source in *src_out; -1 on a volatile VAR, a call, asm/non-local/VLA op, indexed store, a block copy of an address-taken VAR, a possibly aliasing store, or a def of another kind.
**Needs.** 1. vr is a VAR slot. 2. the VAR is not volatile. 3. the scan stays inside one block. 4. every memory write between def and use bails. 5. a def of vr counted only as ASSIGN/STORE to its slot. 6. an address-taken VAR bails on any anonymous slot store.
**Checked by.** 1. callers (470, 733, 871). 2. lines 395-397. 3. line 400 and the callers passing the use's block. 4. lines 404-413 and 431-438. 5. lines 416-428. 6. lines 399, 412-413, 436.
**Tried.** none reached it under the judge (every VAR operand was folded by an earlier pass); p9's dump shows a `STORE_INDEXED`-shaped op with a dest, which line 406 catches.
**Open.** lines 400-441 never ran; not exercised.

## `ssa_operand_const`

- hash: 402ca8224f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** constant value of a CMP operand: a plain immediate, a single-def TEMP defined by `ASSIGN #imm`, or a VAR whose reaching same-block slot def stored an immediate.
**Needs.** 1. an "immediate" is a value, not an lval address. 2. TEMP: VREG-tagged value read, single def, no phi, def ASSIGN with immediate non-lval source. 3. the def's immediate is the TEMP's value at the CMP. 4. both operands are cut to the width of src1 by the caller. 5. VAR: slot def found by `ssa_var_block_def_src`, source a plain immediate. 6. a stored immediate is already truncated to a narrow VAR's width.
**Checked by.** 1. `tccir_operand.c: irop_is_immediate` (is_lval answers no). 2. lines 457-463. 3. line 460. 4. `ssa_cmp_values_const` 489. 5. lines 470-473. 6. NOTHING (the frontend: p8 shows `short s = 0x10004` stored as `V0 <-- #4`).
**Tried.** p8 narrow (`signed char c = 200; c == 200`, `short s = 0x10004; s == 0x10004`, unsigned variants): all 0 like the hosts, folded earlier. p5 (64-bit values, phi TEMP): not folded, same. p13, p11, p15, p16: same.
**Open.** 6; a 64-bit TEMP `ASSIGN #imm` whose dest is a register pair is not refused here (unlike `ssa_tz_const_src` 1092).

## `ssa_cmp_values_const`

- hash: 82356add80
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 with both operands constant (through `ssa_operand_const`) after cutting both to 32 bits when src1 is not INT64.
**Needs.** 1. both operands have the width of src1. 2. a 64-bit immediate gives its full value. 3. an F32/F64 immediate (accepted by `irop_is_immediate`) would be raw bits.
**Checked by.** 1. NOTHING (the frontend builds CMP with equal widths). 2. `tccir_operand.c: irop_get_imm64_ex` (pool lookup for I64). 3. NOTHING: an integer CMP never gets a float immediate.
**Tried.** p5, p8, p13: same as the hosts.
**Open.** nothing concrete.

## `ssa_chase_temp_copies`

- hash: 21a071deb6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** follows up to four `ASSIGN TEMP, TEMP'` copies to the root TEMP vreg.
**Needs.** 1. every hop has one instruction def and no phi. 2. the hop is a register-to-register ASSIGN whose source is a TEMP. 3. the root has one value between the copy and the CMP.
**Checked by.** 1. line 504 (instruction defs only; NOTHING for a phi). 2. lines 507-510. 3. NOTHING: a root with several defs is returned as it is.
**Tried.** for 3: p15 (`unsigned c = x; x = y - x; return x == c;`): the copy is a LOAD of a PARAM and x is a PARAM, so nothing is chased; same output.
**Open.** 1 and 3: a TEMP copy of a TEMP that is redefined in place before the CMP was not produced from C.

## `ssa_cmp_values_reflexive`

- hash: 2ee34c0608
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when both operands are VREG-tagged value reads with the same lval-ness and the same root TEMP vreg after chasing copies.
**Needs.** 1. same vreg, TEMP type, same is_lval. 2. the root TEMP has one value at the CMP.
**Checked by.** 1. lines 518-524. 2. NOTHING (same gap as `ssa_chase_temp_copies` 3; the PARAM/VAR case of the caller at 933-938 is not this function).
**Tried.** p15, p16, p11: 6 to 8 of 8 lines, same as the hosts.
**Open.** 2.

## `ssa_no_write_between`

- hash: ca37d0a9ff
- status: draft
- report: asm-write-between-bitfield-reloads.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when p1 and p2 are in one block and no STORE, STORE_INDEXED, STORE_POSTINC or call lies strictly between them.
**Needs.** 1. both positions in the same known block. 2. the list of ops that may write memory is complete.
**Checked by.** 1. lines 547-548. 2. lines 554-559; NOTHING for inline asm (open report), `BUILTIN_APPLY` (a call).
**Tried.** p6, p16, p17: 3 of 10 lines (same-vref path returns before); the symref path with a load in between was not reached.
**Open.** 2.

## `ssa_cmp_values_bitfield`

- hash: d13610d59b
- status: draft
- report: bf-extract-param-base-redefined.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when both CMP operands extract the same (lsb, width, sign) field of one value: the same base vreg, or two clean reloads of one global with no write between.
**Needs.** 1. both operands decode and lsb, width and sign extension agree. 2. the same base vreg has one value at both extracts. 3. symref base: same symbol, addend, flags and type, non-volatile, no write between the loads.
**Checked by.** 1. lines 680-682. 2. NOTHING at lines 684-685: the base is any VREG-tagged operand's vreg; a PARAM/VAR or an in-place redefined TEMP changes between the two extracts. 3. lines 687-689 (`ssa_cmp_extract_desc` 606, 623 for volatile).
**Tried.** p6 and p17 HIT: `a = (x >> 8) & 15; x = y - x; b = (x >> 8) & 15; a == b` folds to 1 (bf-extract-param-base-redefined.md). p16 with plain `& 15` stays an AND, not folded.
**Open.** the fix; a TEMP base with several defs is the same gap.

## `ssa_resolve_stack_addr`

- hash: 71aed77d76
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** resolves a CMP/TEST_ZERO operand to the (id, offset) of a stack-local address: a direct stack-address operand, a single-def TEMP chased through LEA/ASSIGN/LOAD, or a VAR slot whose reaching def stored one.
**Needs.** 1. a stack-address operand: not "llocal", offset within +-2^29, id = VAR position or the anonymous slot. 2. a VAR read is a slot read (STACKOFF, local, lval) with a reaching def in the use's block. 3. a TEMP: VREG value read, single def, no phi, def LEA/ASSIGN/LOAD, no barrel, dest not 64-bit, at most four hops. 4. the LEA of a VAR slot resolves to that slot's address, not to the VAR's value. 5. `T = LOAD Addr[X]` with X a VAR resolves to X's content (a pointer), with X an anonymous slot to nothing.
**Checked by.** 1. lines 708-719. 2. lines 729-737. 3. lines 739-751; NOTHING for a phi at 743. 4. p11. 5. p9.
**Tried.** p11 (`&v == &w`, `&v == &g`, `&v != &w`, `&v == &v`): 25 of 44 lines, correct. p3 (array address against 0 gives 0). p9 (`T4 <-- StackLoc[-12] [LOAD]` not taken for an address).
**Open.** the phi at 743.

## `ssa_cmp_values_stack_addr`

- hash: 5510ddb89d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** values for a CMP of stack-local addresses: same VAR by the offsets, two distinct VARs in a fixed order, one address against #0 or a symbol address (EQ/NE only via *eqne_only).
**Needs.** 1. no barrel on the CMP and no 64-bit operand. 2. both sides resolved: same id, offsets consistent; two anonymous slots with different offsets only for EQ/NE. 3. two distinct VAR ids are two distinct objects. 4. the other side is a plain immediate 0 or a symbol address, never equal to a stack address. 5. the caller limits *eqne_only to EQ/NE. 6. offsets stay away from the bias so signed and unsigned agree.
**Checked by.** 1. lines 770-771. 2. lines 781-794. 3. NOTHING at lines 786-789. 4. lines 806-812. 5. `ssa_fold_cmp_jumpif` 1058-1059. 6. `ssa_resolve_stack_addr` 713.
**Tried.** for 3: p4 (struct and first member, nested struct, union members, array and element): all one StackLoc, folded to the right answer; p11.
**Open.** 3: no two VARs naming one object were found.

## `ssa_operand_symref_id`

- hash: fb991a189a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** resolves a CMP operand to (symbol, addend, is_deref): a direct non-lval symref, a single-def TEMP assigned a symref, a single-def non-address-taken VAR assigned a symref, a VAR slot's reaching same-block def, or an inline lval symref load.
**Needs.** 1. only a VREG value read or a local STACKOFF slot read is looked through. 2. TEMP: single def, ASSIGN, symref non-lval source. 3. VAR single-def branch: one def in total and not address-taken. 4. otherwise the reaching def of the same block. 5. the symref has a symbol; is_deref is the lval bit of the resolved operand. 6. the caller folds equal identities only when not a deref or the symbol is foldable, and not volatile.
**Checked by.** 1. lines 835-838. 2. lines 843-848 (phi not counted). 3. line 860 (phi not counted). 4. lines 869-873. 5. lines 878-883. 6. `branch.c: ssa_cmp_values_expr_equal` 910-912, 922-925.
**Tried.** p11 (`int *v = &g; &v == &g` folded to 0), p13, p16: same as the hosts.
**Open.** the phi at 843 and 860.

## `ssa_deref_sym_foldable`

- hash: 678e5d34d8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when the symbol is not volatile and not of float, double or long double type.
**Needs.** none beyond the types (a volatile member inside a non-volatile symbol is handled by the caller at 910-912).
**Checked by.** line 892.
**Tried.** none.
**Open.** nothing.

## `ssa_remove_cmp_uses`

- hash: f24967646f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** drops the use entry of the CMP at `cmp_idx` from the vinfo of each CMP operand (first match each; non-TEMP operands have no vinfo).
**Needs.** the CMP is NOPped right after, so that no use is left pointing at it.
**Checked by.** `branch.c: ssa_fold_cmp_jumpif` 1065.
**Tried.** none.
**Open.** nothing.

## `ssa_tz_const_src`

- hash: a3c22a90e0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** constant of a TEST_ZERO source: a plain immediate, or a single-def TEMP (no phi, dest neither lval nor a pair) defined by `ASSIGN #imm`.
**Needs.** 1. an immediate is a value (non-lval); F32/F64/I64 give raw bits or the pool value. 2. TEMP, VREG value read. 3. exactly one def, no phi. 4. def ASSIGN, dest plain, source a plain immediate. 5. the tested width equals the def's width.
**Checked by.** 1. line 1076 (`irop_is_immediate`). 2. line 1081. 3. line 1086. 4. lines 1089-1095. 5. NOTHING.
**Tried.** p13 (`u.i = k ? 0x100 : 1; u.c == 0`): the truncation stays as `T1 <-- T0 AND #255` before the CMP; same output.
**Open.** 5: a narrow test of a wider constant TEMP has no producer found.

## `ssa_call_callee_name`

- hash: 28b571f794
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** helper-table name of the callee of call `q`, NULL unless the callee is a library helper.
**Needs.** q is a call with a symref source.
**Checked by.** callers 1253 (op checked first) and 1394-1397 (NULL gives no fold through `ssa_name_in`).
**Tried.** p1 (fabs): 3 of 3 lines.
**Open.** nothing.

## `ssa_name_in`

- hash: f53f6cd4d0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when `name` equals one of `cnt` table entries; 0 for NULL.
**Needs.** none beyond the types.
**Checked by.** line 1206 for NULL.
**Tried.** p1: 4 of 5 lines (fabs is in the table).
**Open.** nothing.

## `ssa_call_params`

- hash: 34216fc55b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** bitmask of the first `np` parameters of the call at `call_idx` found in the contiguous FUNCPARAMVAL run before it, with their operands in `p`.
**Needs.** 1. the call's src2 immediate encodes its call id. 2. the run backwards is contiguous (NOP and FUNCPARAMVOID skipped) and every param carries that id. 3. only indices below np are stored. 4. a FUNCPARAMVAL's src1 is the value passed.
**Checked by.** 1. lines 1218-1219. 2. lines 1221-1226 (a NOPped param leaves a hole: the caller requires the mask 3 at 1400). 3. line 1228. 4. line 1229.
**Tried.** p1 (fabs with one parameter): 16 of 16 lines.
**Open.** nothing.

## `ssa_call_param0_imm`

- hash: 4dc790944e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 with *out = the immediate of parameter 0, when exactly parameter 0 was found and is an immediate.
**Needs.** none beyond `ssa_call_params`.
**Checked by.** line 1239.
**Tried.** p1.
**Open.** nothing.

## `ssa_call_result_nonneg`

- hash: 591de4ceb9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when instruction `def_idx` is a FUNCCALLVAL of a library helper with a non-negative result (fabs family, abs/labs/llabs, strlen, sizeof, unsigned-to-float conversions, or `__aeabi_f2d` of a non-negative non-NaN float constant); *may_be_nan only for fabs/fabsf.
**Needs.** 1. the instruction is a FUNCCALLVAL. 2. the callee is a library helper, not a function of this unit with the same name. 3. every name of the table is non-negative for all defined inputs. 4. may_be_nan exactly for fabs/fabsf. 5. f2d: parameter 0 is an immediate of float bits, sign 0 and not NaN.
**Checked by.** 1. line 1253. 2. lines 1254-1255 (`purity.c: ir_opt_helper_table_name`). 3. the table 1187-1190 (abs of the most negative value is undefined). 4. lines 1258-1260. 5. lines 1266-1270 (+inf passes, its ordered comparisons hold).
**Tried.** none: on this target float compares are inlined (p1 shows FCMP), so the function did not run.
**Open.** lines 1256-1270 unexercised.

## `ssa_vreg_is_nonneg`

- hash: a49cdccb01
- status: draft
- report: nonneg-fcmp-var-scan-takes-textual-def.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when the value of `vreg` at `use_idx` comes from a non-negative call: a TEMP with a single def that is such a call, or a VAR whose textually nearest slot def is such a call with no aliasing write between.
**Needs.** 1. TEMP: one def, no phi, and it is the call. 2. VAR: the def found by a textual scan over the whole function reaches the use. 3. nothing between def and use writes the slot: calls and inline asm included. 4. volatile is harmless.
**Checked by.** 1. lines 1287-1288 (phi not counted: NOTHING). 2. NOTHING (lines 1293-1304 scan from use_idx down to 0 across blocks). 3. lines 1306-1312 for indexed stores and STORE; NOTHING for calls with another dest and asm. 4. not needed: the value is non-negative whatever the read.
**Tried.** p1 (`while (k-- > 0) d = fabs(x); return d < 0.0`): compare kept as FCMP, 6 of 29 lines, same output.
**Open.** 2 and 3 are the open report (a call through the address, a jump, a back edge); the phi at 1287.

## `ssa_fp_cmp_relation`

- hash: bc58ce7c25
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** base relation (LT/LE/GT/GE) of a comparison token plus whether the predicate is true on unordered operands; with hw_tokens only the U spellings answer (HI/HS false on NaN, LO/LS true), without them GT/GE are true on NaN and every spelling lowers alike.
**Needs.** 1. hw_tokens says which instruction sets the flags for the consumer. 2. inline RCMP: C is clear when unordered, so HI/HS are false and LO/LS true; the plain signed spellings do not answer. 3. libcall: a<b gives 0, a==b 1, otherwise 2, so unordered reads as "greater".
**Checked by.** 1. callers: 1418 passes 0 for the libcall, `ssa_fold_nonneg_fcmp` passes 1 for an inline compare. 2. lines 1352-1353 (ARM semantics). 3. line 1355 and the helper's contract.
**Tried.** none (p1's compare is inlined and was not folded).
**Open.** not exercised by a program.

## `ssa_nonneg_cmp_outcome`

- hash: af753be14e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** outcome of `v REL 0.0` or `0.0 REL v` for a provably non-negative v: GE/LE give 1, LT/GT give 0, the rest -1; -1 too when v may be NaN and the unordered answer differs from the ordered one.
**Needs.** 1. the token splits into a relation. 2. v is the told argument and is non-negative. 3. the other operand is a zero. 4. with a possible NaN the unordered and ordered answers agree.
**Checked by.** 1. lines 1371-1372. 2. `ssa_fold_nonneg_cmp` 1404-1411. 3. same lines (`imm == 0`; -0.0 as bits is not 0, so it is refused). 4. line 1384.
**Tried.** none (libcall path not generated on this target).
**Open.** unexercised.

## `ssa_fold_nonneg_cmp`

- hash: fc13be000a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.** folds `__aeabi_c[d|f]cmple(v, 0.0)` or `(0.0, v)` followed by a JUMPIF/SETIF/SELECT when v is provably non-negative.
**Needs.** 1. the callee is a flag-compare helper. 2. both parameters are found. 3. one side is immediate 0 and the other a non-negative vreg. 4. the consumer is the next non-NOP and its token folds under the libcall convention. 5. no second reader of the flags.
**Checked by.** 1. lines 1394-1397. 2. line 1400. 3. lines 1404-1411. 4. lines 1415-1418. 5. NOTHING (`ssa_flag_consumer_tok` 3, 4).
**Tried.** p1: 12 of 24 lines, the compare is an inline FCMP so the fold stops at 1397; same output.
**Open.** the libcall shape is not generated on this target; not exercised past the name test.

## `ssa_match_zero_test`

- hash: 658cfad02a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.** 1 when instruction `idx` is a TEST_ZERO, or a CMP with a plain-immediate zero operand, and sets *expr to the other operand.
**Needs.** 1. idx in range. 2. the zero operand is a true zero value (non-lval). 3. no barrel on the CMP's src2 when the zero is src1 and *expr = src2. 4. the caller compares the two expressions with purity and lval checks and stops at merge points.
**Checked by.** 1. line 1624. 2. lines 1635-1636 (`irop_is_immediate`, `irop_get_imm64_ex == 0`). 3. NOTHING here and NOTHING in `ssa_fold_redundant_flag_cmps` 1686-1722. 4. the caller.
**Tried.** for 3: p7 (`if ((y >> 2) == 0) { if (y == 0) ... }` and four other spellings): the shift stays a separate SHR before ssa:branch, so a barrel CMP never forms; same output. p18 (`x != 0` twice): inner JUMPIF folded to JUMP, correct.
**Open.** 3: no producer of `CMP #0, x` with a shift barrel was found.

## `ssa_fold_cmp_jumpif`

- hash: 90f5a58617
- status: draft
- report: asm-write-between-bitfield-reloads.md, select-diamond-var-addr-reentry-misfold.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Replaces a CMP whose result is decidable (constant operands, reflexive/equal expressions, same-object or non-null stack addresses) and its following JUMPIF/SETIF/SELECT by a JUMP/NOP, an ASSIGN of 0/1 or the winning arm; also turns `CMP boolean,#0; SETIF NE` into a copy.

**Needs.**
1. Flag consumer j is the only reader of this CMP's flags (nothing else after j reads them; the CMP is NOPed).
2. No jump/switch/&&label entry lands between the CMP and j (the flags are the CMP's on every path).
3. Constant operands hold those values at the CMP on every path (VAR slot def reaches, nothing writes the slot).
4. Constant comparison uses the operand width and the barrel shift of src2; 64-bit is not mixed in.
5. Reflexive/expr-equal/bitfield proofs: both sides are one value at the CMP (no redefinition, no store, call or asm between the two reads; volatile excluded).
6. Stack-address proofs: relational only for distinct/same-object where order is UB or defined; EQ/NE only where aggregates may overlap.
7. ssa_bool_norm: X is {0,1} at the CMP and is not redefined; the SETIF is the only consumer.
8. The use lists stay consistent after the rewrite.

**Checked by.**
1. 1117-1119 for SELECT only (ssa_flag_consumer_tok 276-282); JUMPIF/SETIF: NOTHING
2. NOTHING (ir_skip_nops_forward at 1113 skips NOPs but nobody asks whether a jump targets a skipped slot)
3. ssa_operand_const 457-477 (TEMP single-def ASSIGN; VAR via ssa_var_block_def_src, not shown, same block only)
4. 489-492, 1081-1094
5. 1098-1100 partly: 745 and 751 check redefinition/writes; asm between reloads is a known open report
6. 842-880 and 1120
7. 363 (def_count==1 plus def kind); the single-consumer part: NOTHING
8. 1126, 377-381

**Tried.**
- 1: not tried to build (a jump into a NOP slot or a second flag reader needs IR-level control; C front end gave no such shape in a1/a2 reflexive and compare-chain programs, which only ran 18-19 of 53 lines).
- 3: c2.c (VAR constant over loop back edge, switch/goto entry, store through volatile pointer to the slot): same, fold lines 1109-1129 were reached only for some; no miscompile.
- 5: c1.c (global/array reload with a call or store between, also with +4): same, but the fold lines did not run (earlier pass or proof refused), so this proves little; b2.c bitfield reloads: same, fold not reached.
- 4/6: b1.c, d1.c, c2.c t4 (stack addresses ==/</non-null, constants with shifts/rotate, char/64-bit operands): same, 27-34 of 53 lines ran.

**Open.**  Weak: the fold itself ran in only a few programs (b1, c2, d1). Conditions 1, 2 and the single-consumer part of 7 stay NOTHING and unattacked: C programs did not produce a second flag reader or a jump into a NOP between CMP and consumer. ssa_var_block_def_src, ssa_resolve_stack_addr, ssa_operand_symref_id, ssa_deref_sym_foldable were not read. 6 programs of 40 used; no new bug.

## `ssa_fold_test_zero`

- hash: b215959382
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Folds a TEST_ZERO whose operand is a known constant, or a provable stack-local address (treated as 1), together with its JUMPIF (to JUMP or NOP) or its SETIF/SELECT consumer.

**Needs.**
1. The operand really has the value `val`: the constant is the value the TEST_ZERO tests, at its width and type, and a float -0.0 counts as zero.
2. A stack-address operand is non-null on every path, and the VAR or TEMP chain behind it reaches the TEST_ZERO.
3. The consumer at `j` reads only this TEST_ZERO's flags. No jump target or hidden entry (computed goto, switch, asm goto) lands on it with other flags.
4. When the JUMPIF is dropped (not taken), no later flag reader (second JUMPIF, SELECT, or a SETIF not at the next slot) still needs the NOPed flags.
5. A taken JUMPIF leaves the CFG, its phi operands and the fall-through block consistent.
6. A SELECT consumer is folded only when it is the last flag reader (ssa_flag_consumer_tok).
7. A fall-through SETIF rewritten to ASSIGN is not a jump target, and its flags are the NOPed TEST_ZERO's.

**Checked by.**
1. 1171 (ssa_tz_const_src: 1138, 1143-1158), a float -0.0 immediate is the open report float-truth-test-negative-zero.md.
2. 1178-1179 (ssa_resolve_stack_addr: 775 offset range, 791 slot tag, 805 single def, 811 barrel shift, 813 64-bit); the VAR scan is in ssa_var_block_def_src (aliasing writes at 404-413, 431-438).
3. JUMPIF: NOTHING. Only the SETIF/SELECT branch tests `is_jump_target` (1192).
4. 1200-1204 for the SETIF/SELECT consumer (more_consumers keeps the TEST_ZERO). For the JUMPIF path, only a SETIF at the next slot is handled (1227-1238). A second JUMPIF or a SELECT after the not-taken JUMPIF: NOTHING.
5. 1216-1223 do not call ssa_rewrite_jumpif and do not drop the dead phi edge. Judged harmless in the programs I ran, but nothing in the code guards it.
6. 1194 via ssa_flag_consumer_tok: 273 (barrel), 277-282 (a later reader), 283.
7. 1230 tests is_jump_target. The flags are guaranteed by the NOP at 1224 and the adjacency found by 1227.

**Tried.**
3. a2, b1, c2, d2: constant TEST_ZERO followed by a label then a conditional, loops, switch fall-through, gotos. Only the SETIF/SELECT consumer (1192) ran. The JUMPIF-as-jump-target shape never appeared at source level because the front end emits a fresh CMP/TEST_ZERO before each conditional. c2 and d2 (computed goto) were "missed".
4, 7. c1, d1, b2: `c=(p!=0); if(!p)`, `t=!!p; u=!p`, two SETIFs plus a JUMPIF. Lines 1231-1237 (fall-through SETIF fold) never ran in any program. They are untested.
1. a1 f3/f5: narrow constants (`(unsigned char)256`, `(short)65536`), and a 64-bit constant `1<<32`. All agreed.
2. a1, a3, b2, b3, c1, d1: `&local` passed through copies, reassigned to 0 on a branch, in a loop, through a switch, via volatile, via pointer-to-pointer, an array of pointers and a uintptr_t round trip. All agreed (same).
All ten judged programs: "same" or "missed", no hit. a2, c2 and d2 were weak or missed (c2 and d2 missed).

**Open.**  Weak: the fall-through SETIF fold (1224-1241) and the jump-target JUMPIF case were never reached; I could not make the front end produce them. Need 3 (JUMPIF as jump target) is unguarded in code and untested. Float -0.0 is the open report. I did not read the earlier card.

## `ssa_fold_fp_cmp_chains`

- hash: 7ea0a5a207
- status: draft
- report: add-reassoc-across-computed-goto-join.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  After a branch on a float compare (or `__aeabi_[fd]cmpun`), turns later branches on a compare of the same pair into JUMP or NOP along the straight fall-through run, and NOPs the compare.

**Needs.**
1. The facts come from the first compare's fall-through only: no other edge (jump, switch, `goto *p`, asm goto, setjmp return) enters the run up to the decided branch.
2. The two compares read the same values: operands unchanged between them (also memory-read operands).
3. Instructions in between do not change flags or operands (pure fall-through only).
4. Token to outcome mapping (LT/EQ/GT/UN) matches the helper's flags; swapped operands mirror LT/GT only.
5. Same float width at both compares.
6. The flag consumers after the decided JUMPIF are kept (`more`): compare not removed while SETIF/JUMPIF/SELECT reads it.
7. The decided branch's jump to the dead edge drops phi operands.
8. The cmpun result tested is the call's own result with the jump token EQ/NE only.

**Checked by.**
1. 1887 for jump/switch/asm goto merges (block_scan.c: ir_opt_build_merge_bitmap); an IJUMP label: NOTHING
2. 1903 via ir_opt_pure_expr_equal (asm write between loads is the open report asm-write-between-bitfield-reloads.md)
3. 1895 ir_opt_is_pure_fallthrough_instruction
4. 1905, 1910-1911 (fcmp_tok_outcomes, fcmp_outcomes_mirror)
5. 1903 btype compare
6. 1919-1925
7. 1923 ssa_rewrite_jumpif
8. 1870-1871, 1877-1882
Merge at jump2_idx itself (between compare and its JUMPIF) is not tested at 1887; not reachable from C I tried.

**Tried.**
1. out/f1.c: label address taken inside the run, `goto *p` enters: miscompile (second way of add-reassoc-across-computed-goto-join.md: ir_opt_build_merge_bitmap misses address-taken labels; fixed by disabling ssa:branch+ssa:guard_collapse). out/c2.c hit is add_reassoc (known, add-reassoc-across-computed-goto-join.md; TCC_DISABLE_PASS=add_reassoc fixes it). out/e2.c: unclean (the hosts disagree).
2. out/f2.c: operand reassigned (x = z) between compares, swapped pairs, NaN: same.
3. out/a2.c, out/f2.c: x==y&&x!=y, x<y&&x>y, isunordered||..., NaN inputs: same.
4. out/a2.c, e-series with nested ifs: same.
Switch entry (out/c3.c) and double compares never reached the scan: on ARM only floats lower to cfcmple calls before ssa:branch; doubles stay FCMP (fp_cmp_at is x86-only for FCMP), so the chain is barely reached for doubles.

**Open.**  The cmpun->(cfcmple) path (1866-1882) and the x86_64 FCMP path were run only lightly; setjmp re-entry, asm goto and 64-bit/double chains on ARM not attempted. The token mapping for signed tokens (">=S") with unordered inputs was only checked by floats in f2.c/a2.c.

## `ssa_bool_norm`

- hash: 33a79dba00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Rewrites `CMP X,#0 ; V <- SETIF NE`, with X a TEMP proven to be 0 or 1, into `NOP ; V <- X`; returns 1 if it did.

**Needs.**
1. The second CMP operand is the plain constant 0.
2. X is a value, not a memory read or a symbol address.
3. X's only definition yields 0 or 1: no phi or second def, and the def writes X itself (not `*X`).
4. A defining AND/UBFX gives one bit: no 64-bit pair, no shifted operand, mask 1 or field width 1.
5. The SETIF is the CMP's next reader and tests NE.
6. No other instruction reads this CMP's flags (a later SETIF, JUMPIF or SELECT).
7. No jump lands after the CMP up to and including the SETIF, which would bring different flags.
8. Copying X at the SETIF's place gives the same value and width as the SETIF.
9. Use lists stay right: X loses the CMP use and gains the copy use.

**Checked by.**
1. 354-357
2. 361
3. 322 (instruction defs only). Phi: NOTHING (`def_phi_block` is not tested; it relies on SSA never giving a phi dest an instruction def). Dest is not lval: NOTHING (`use_def.c: ssa_opt_quad_defines_value` counts a non-STORE def with an lval dest as a def of X).
4. 333-340
5. 366-372
6. NOTHING
7. NOTHING (`ir_skip_nops_forward` ignores jump targets)
8. 363 (value 0/1, so extension and signedness do not matter); SSA single def keeps X unchanged
9. 375 (`rewrite.c: ssa_opt_nop_instr`), 379-381

**Tried.**
- 3, lval dest or phi pointer: `*p = x & 1; return p != 0` with p from a ternary, a parameter increment or a loop (c.c): same. The rewrite never fired, and the IR dump showed a separate STORE. The grep of c.ir and d.ir found no ALU/SETIF with a deref dest.
- 6: repeated `a != 0` in assignments, ternary and `if`; `&&`/`||`/`==`/`<` of two such tests (a.c, b.c, d.c, e.c): same.
- 7: `c ? a != 0 : b != 0`, if/else assigning `a != 0`, a computed goto before the test (b.c, d.c): same.
- 8: signed char, short, long long and loop-carried X, X from `x < 1.5f` (a.c, d.c, e.c): same.

**Open.**
- 6 and 7 are attacked, not guarded. I found no pass ahead of ssa:branch that makes two readers share one CMP or jumps to a SETIF, but I did not search every pass. The grep covered comments about redundant or CSE'd CMPs only.
- `gvn.c: gvn_cmp_setif_rewrite` also removes a CMP without looking for further flag readers (read, not tested).
- Lines 368 (no instruction after the CMP) and 373 (SETIF with a condition other than NE) never ran.

## `ssa_fold_converging_jumpif`

- hash: a41222d9f6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  NOPs the JUMPIF at `j` (and drops the phi operands of its target edge) when both edges reach one block through
empty blocks with the same operand in every phi there; returns 1, else 0.

**Needs.**
1. Blocks skipped on either path execute nothing and define nothing (no phis).
2. Both paths arrive at the same block M, and M is not the branch's own block.
3. Every phi of M takes the same value from both arrival predecessors; a missing operand blocks the fold.
4. The block extents and phi `pred_block` ids of the construction-time CFG still describe the instructions: no jump
   retargeted into the middle of a block since the CFG was built.
5. Dropping the target edge's phi operands removes no operand that the surviving path needs.
6. No other flag consumer, and no required side effect (volatile read), is lost with the branch and its compare.
7. After the NOP, phi resolution still places M's copies on the surviving path although the CFG still lists the dead edge.

**Checked by.**
1. branch.c:1883 (phis), 1889-1892 (only NOP and JUMP)
2. branch.c:1935; 1898 (a jump to the exit stays in its own block)
3. branch.c:1937-1940
4. guard_collapse.c: tcc_ir_ssa_opt_guard_collapse_ex retargets only when no JUMPIF is left; for other passes NOTHING here
5. branch.c:257-258 (tb == fb keeps the operand; only phis of tb itself are touched)
6. orphan_cmp_elim.c: tcc_ir_opt_orphan_cmp_elim_ex (keeps volatile compares, stops at a flag consumer)
7. NOTHING in this function (relies on ra_resolve_phis)

**Tried.**
- 4: only guard_collapse's retargeting was read; no program made a mid-block target reach this function.
- 7: loops with swapped phi values, nested and empty diamonds, goto chains, 64-bit and double compares, volatile
  reads (out/a.c, b.c, c.c, d.c, e.c, p.c, q.c, s.c, t.c, u.c): all "same". b.c was first "unclean" (my UB), then fixed.
- 3: the phi comparison ran only in out/u.c (empty arms after a dead local), and passed there; the rejection at line
  1940 never ran.

**Open.**
- Weak on phis: most programs folded joins without phis, so lines 1938-1939 had little testing and 1940 none.
- Lines 1925 and 1931 never ran.
- The loop and scalar passes that rewrite jump targets were not checked for whether ssa:branch can run after them on
  the old CFG.
- ra_resolve_phis was not read.

## `ssa_fold_redundant_flag_cmps`

- hash: f257db5b2d
- status: draft
- report: computed-goto-entry-skips-second-zero-test.md, add-reassoc-across-computed-goto-join.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Where a zero test's EQ/NE branch falls through to a second EQ/NE zero test of an equal value, it NOPs the
second test and turns its JUMPIF into a JUMP or a NOP.

**Needs.**
1. The only way to the second test is the fall-through of the first branch (jumps, switch, asm goto).
2. The same, for hidden entries: computed goto.
3. The first branch reads the flags of the first test: nothing jumps to it or to a NOP between them.
4. The second JUMPIF is reached only from the second test (no entry between them).
5. Nothing but the second JUMPIF reads the second test's flags.
6. Nothing between the tests writes the value (VAR/PARAM redefinition, memory, asm, call).
7. The two operands have equal value at equal width.
8. Volatile reads are not removed.
9. The known fact matches the condition of the first branch.
10. Phi operands of the dead edge are dropped.

**Checked by.**
1. 1703, `block_scan.c: ir_opt_build_merge_bitmap`
2. NOTHING (bug, see report)
3. NOTHING (the scan starts at jump1_idx + 1, line 1702)
4. NOTHING (merge bits are not read for t2+1 .. jump2_idx)
5. NOTHING
6. 1709 (whitelist), 1716 `expr_equal.c: ir_opt_pure_expr_equal`; a write to an address-taken VAR by ASSIGN/AND/OR/XOR
   is not seen as a memory write by `ir_opt_pure_def_memory_stable`
7. 1716, only partly: the equal-def-index return does not compare btypes
8. 1716 `expr_equal.c` (volatile tests)
9. 1695-1699, 1719, 1723
10. 1721/1725 `ssa_rewrite_jumpif`

**Tried.**
- 3, 4: no program built with an entry at either JUMPIF (out/g.c `h` enters at the second test, which is guarded).
- 5: sparse switch and case ranges after `if (x == 0)` (out/i.c): same, the fold lines did not run.
- 6: write through `v = b & 2` with `*p` tests (out/f.c): same, but the second LOAD stopped the scan, so not attacked
  at the fold. Plain `v = b`, `*p = b` (out/b.c, b2.c, e.c): same.
- 7: `(int)x` then `x`, `(signed char)x` then `x`, `*(signed char *)p` then `*p` (out/c.c, c2.c): same.
- 8: two `*(volatile int *)` tests (out/g.c `g`): same.

**Open.**  Weak on 3-7: of the "same" programs only out/g.c ran any of the fold lines 1718-1728. 5 and 6 need an IR
shape (shared flags, or a test with a direct memory operand after an aliasing ALU write) that was not produced.

## `ssa_fold_nonneg_fcmp`

- hash: 256fb2ff71
- status: draft
- report: nonneg-fcmp-var-scan-takes-textual-def.md, inline-asm-x86-x-constraint-rejected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For an FCMP of a provably non-negative value against +0.0 it rewrites the following JUMPIF/SETIF/SELECT to the decided outcome, and NOPs the FCMP when no second consumer follows.

**Needs.**
1. Both operands are values (not lvalues) of one FP width that the target compares with the assumed token convention.
2. The constant operand is a zero.
3. The other operand's value at the compare really is the non-negative result: its definition reaches on every path and nothing writes it in between.
4. The callee that defines it is the library function, with a non-negative result.
5. A possible NaN folds only where the unordered and ordered answers agree.
6. The token is read by the convention of the flag setter, with the operand order respected.
7. The consumer reads this FCMP's flags on every entry.
8. No other reader of the flags loses them when the FCMP is removed.
9. The rewrite keeps phi edges and use lists right.

**Checked by.**
1. 1448-1449 (x86_64).
2. 1461, 1464: raw bits equal 0, so only +0.0; -0.0 is left unfolded.
3. 1292 (def_count) for a TEMP. For a VAR, NOTHING beyond the textual scan at 1293-1314 (open report).
4. 1253-1263 and `ir_opt_helper_table_name` (static, inline and `__` definitions in the unit are excluded).
5. 1258, 1384.
6. 1355, 1375-1383; `x86_64-gen.c: fcmp_cc`; `ir/gen/float.c: tcc_ir_gen_f` swaps GT/GE.
7. 1474 (jump targets only). Switch or label entries between an FCMP and its consumer: NOTHING; the front end emits them as one expression.
8. 1482-1485 and 273-282 look at the next non-NOP only. A reader further away or at the jump target: NOTHING.
9. 1486 (`ssa_rewrite_jumpif`, `ssa_rewrite_flag_consumer`), 1488.

**Tried.**
- 2, 5, 6: fabs/fabsf with NaN, ±0, inf, both operand orders, negated, `< -0.0` (a.c): same, 22/22 lines.
- 3: asm "=m"/"=r" output to the variable (d.c, e.c), punned stores into it (c.c, g.c): same, but only 7/22 lines ran (rejected at the entry test), so they prove nothing about the scan.
- 3: complex part, array element, reassigned local (i.c): same, 11/22 lines; no fold reached.
- 3, 4: unsigned-to-FP conversions, computed goto, loop-carried single def (k.c): same, 12/22 lines; no fold reached.
- 7, 8, 9: loops with phis, `&&`/`||`, `_Bool` reused by a ternary (j.c): same, 22/22 lines.

**Open.**
- The ARM DCP path (1452-1457, `hw_tokens=1`) was not run: this pack is x86_64 only.
- The open report's reproducers were not run on x86_64. In my programs, reads of address-taken variables were rejected before the VAR scan, so whether x86_64 reaches the report's fault is unknown.
- A VAR left unpromoted for "single-def-no-df" (`ir/ssa.c: ssa_var_promotable`) has only one def, so I expect the scan to be right there; this is reasoning, not tested.
- b.c was rejected (`error`: x86_64-tcc does not accept the asm constraint "x"); reported as inline-asm-x86-x-constraint-rejected.md (rejects valid code, unrelated to this function).

## `fcmp_tok_outcomes`

- hash: c064da1322
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps the condition token of a JUMPIF after a flag-setting FP compare to the set of outcomes {LT,EQ,GT,UN} for which the jump is taken (0 for an unknown token).

**Needs.**
1. The token follows the cfcmple (ARM, unsigned tokens: ULT/ULE/UGT/UGE, EQ, NE) or ucomis convention in which unordered behaves like GT for ULE-inverse, i.e. UN is in {GE,GT,NE} and not in {LT,LE,EQ}.
2. A caller passes only a token read from a JUMPIF directly after the compare.

**Checked by.**  1. Table lines 1653-1658; signed LT/LE/GE/GT are given the same sets as the unsigned ones, which is right only if no signed token follows an FP flag compare (frontend emits unsigned ones for floats). Default returns 0 and the callers stop. 2. ssa_fold_fp_cmp_chains: jump1/jump2 are JUMPIF by test at lines 1794 and 1838.

**Tried.**  A signed token after a FP compare (never produced by the frontend as far as read); x86_64 token convention not run (judge is ARM only for this group). p1.c ran NaN/ordered inputs through 16 chain shapes: same.

**Open.**  x86_64 FCMP path unreachable from the judge.

## `fcmp_outcomes_mirror`

- hash: 84a6a5e7a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Swaps the LT and GT bits of an outcome set and keeps EQ and UN, i.e. the set for the compare with operands exchanged.

**Needs.**
1. Exchanging operands exchanges LT/GT only; EQ and UN stay.

**Checked by.**  1. Line 1665 does exactly that.

**Tried.**  none

**Open.**  nothing

## `fp_cmp_at`

- hash: ffd086b7b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether instruction k is an FP flag compare (an __aeabi_cfcmple/cdcmple call, or an x86_64 FCMP of equal float btypes) and returns its two operands.

**Needs.**
1. Only compares whose following JUMPIF reads the flags with the cfcmple/ucomis convention match.
2. The call's params 0 and 1 are the compared operands in order.
3. The call is a library helper, not a unit function of that name.

**Checked by.**  1. Name test line 1753 (ir_opt_is_flag_cmp_helper_name) and ARM inline FCMP is excluded by design; x86 branch tests btype equality 1749. 2. ir_opt_get_call_param_operand, 1755. 3. ssa_call_callee_name goes through ir_opt_helper_table_name (NULL for unit functions).

**Tried.**  p1.c/p3.c: ran 5-7 of 7 lines on ARM, no wrong result. In p1.c and p2.c the call branch matched (1754-1755 ran, fcmp_tok_outcomes ran after it), but no chain was folded (ssa_opt_branch line 1965 never ran in p1.c, p2.c); in p3.c it did not (1754-1755 not run).

**Open.**  The x86_64 FCMP branch is not reachable by the judge for this group; not exercised.

## `fp_cmp_pair`

- hash: a95802ea9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Tells whether two compares test the same operand pair, in the same or the swapped order, setting *swapped.

**Needs.**
1. Operands are equal as values at their own compare sites (no redefinition between, same volatile-free pure expression).
2. Both operands of each compare have the same btype (checked by caller).

**Checked by.**  1. ir_opt_pure_expr_equal at (at,k) lines 1763/1765; the scan only passes pure-fallthrough ops. 2. Caller line 1841.

**Tried.**  p1.c ran 4 of 6 lines: the swapped match (1765-1766) returned true, the same-order return (1764) and the false return (1767) never ran; the chain was not folded (taken = -1). A redefinition between the compares (ASSIGN counts as pure fallthrough at purity.c) was not tried.

**Open.**  Whether an ASSIGN to a VAR slot between the compares is caught by pure_expr_equal alone.

## `ssa_skip_empty_blocks`

- hash: 289d9837ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows a block through phi-free blocks holding only NOPs and an optional JUMP (max 8 hops), returning the first real block and the predecessor it is entered from.

**Needs.**
1. Skipped blocks are entered only along the edge followed (no other predecessors matter, since only the end block's phi operand per pred is compared).
2. A trailing JUMP is the last non-NOP; a block with a JUMPIF/other op stops it.
3. Jump target maps to a block.

**Checked by.**  1. Not needed for soundness: the caller only asks that both paths reach the same block with same phi operands. 2. Line 1891. 3. ssa_block_for_instr returns -1, line 1898.

**Tried.**  p3.c: 22 of 23 lines ran (only 1899 missing), correct output.

**Open.**  Phi operand pred identity when a skipped block is a loop of empty blocks.

## `ssa_phi_operand_from`

- hash: 0431a245d9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the vreg a phi takes along the edge from a given predecessor block, or -2 if none.

**Needs.**
1. pred_block names one edge; duplicate edges from one pred carry equal operands.

**Checked by.**  1. Phi operands are keyed by pred block; first match returned.

**Tried.**  out/p4.c (verifier: `a > 3 ? y : c & 1 ? x : x` and its if/else form): o0, the known -O0 bug docs/bugs/select-equal-slot-arms-drops-second-it-load.md (an ITE with both arms loading x's slot); out/p5.c (verifier: `if (c > 5) continue;` at a loop body's end, an empty `goto next; next:`): same, ssa_skip_empty_blocks ran but this function did not. An earlier p5 with arms equal only after copy propagation (`r = x` / `r = z`, z = x) did not reach it either. Rework 2026-12-10 (claude-opus-5-5): a phi survives in the join only with a third predecessor, and copies `T5 <- T3` feeding such a phi are never folded into it, so the arms must define nothing the phi reads: rw1.c (`r = x; if (a) { r = z; t = 0; } else if (c > 2) t = x*y; else t = y*x + 1;` with t's only use behind a condition the SSA passes fold away, so dce empties both arms and r's phi keeps [z, x, x]) ran 4 of 5 lines (not 1912, the -2 return) at -O1/-O2/-Os, judge "same".

**Open.**  The -2 return (a phi with no operand for the pred, 1912) did not run; duplicate edges from one pred block were not built.

## `ssa_opt_branch`

- hash: 1b985b551a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs the branch generators, the redundant zero-test fold and the FP compare chain fold, then prunes unreachable phi operands when anything folded.

**Needs.**
1. Each fold's facts hold on every path to the folded branch (no merge, no impure op between).
2. After a fold the phi operands of the dead edge are dropped.

**Checked by.**  1. Folds check merges via ir_opt_build_merge_bitmap and pure-fallthrough scans; known gaps are the open reports on the file (computed goto, asm goto entries). 2. ssa_rewrite_jumpif drops edge, line 1964-1965 prunes.

**Tried.**  Chain fold (FP) gets nothing to do on ARM because FCMP is not matched; p1.c/p3.c same.

**Open.**  The x86_64 FCMP fold of ssa_fold_fp_cmp_chains is not judgeable here.

## `ssa_cmp_extract_desc`

- hash: 134456fbf6
- status: draft
- report: asm-write-between-bitfield-reloads.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Decodes one CMP operand (src1 or src2) into (base value, lsb, width, sign) when it is a UBFX, a bare SHR/SAR by an immediate, or an SHL completed by the CMP's own LSR/ASR barrel on src2; returns 0 otherwise.

**Needs.**
1. The operand is a plain (non-lval) TEMP vreg with exactly one definition, and that definition is the instruction found (def_instr).
2. The defining instruction has no barrel shift of its own and a 32-bit dest, so the operation is the bare op the switch reads.
3. The base is a non-volatile symref load or a plain vreg, and its identity (sym, addend, flags, btype / vreg) is recorded exactly.
4. UBFX/SHR/SAR/SHL amounts are immediates in range, and the (lsb, width, sign) computed equals the value the instruction produces: SHR zero-extends, SAR sign-extends, UBFX packs lsb|width<<5.
5. The CMP barrel is read for src2 only, with type 2 = LSR, 3 = ASR (as barrel_shift.c stores it), and only the SHL case may have one; (V<<a)>>b = field (b-a, 32-b) with b >= a.
6. The base vreg of an extract is not redefined between the base's value and the extract (the caller must prove this; here it is only recorded).
7. A base load recorded for symref identity really is the one definition of the base vreg (load_pos is that load).

**Checked by.**
1. 627 (not lval, VREG tag), 630 (TEMP), 641 (def_instr >= 0, def_count <= 1). Weak: def_count counts instruction defs only; ssa_opt_def_total (phi + in-place redef, ssa_opt.h) is not asked for the extract vreg. Not shown to fail: no program reached it.
2. 644 (barrel), 646 (64-bit dest).
3. 653-659 (volatile symref), 660-664 (vreg), 668-678 (volatile, def_count == 1 for the base reload; same def_count weakness).
4. 688-689, 693-696, 699-701, 717; the decode matches the tccir.h UBFX comment. Branches 698-703, 710-714 never ran.
5. 635-637, 710-712, 713-714; the encoding was checked against source/opt/flat/fusion/barrel_shift.c:148-151,237. Never ran, so the SHL path is unobserved.
6. NOTHING here (caller ssa_cmp_values_bitfield: def_total test and ssa_no_base_def_between).
7. 668-676 (def_count == 1); the caller checks writes between load_pos values with ssa_no_write_between, which ignores BLOCK_COPY, inline asm and atomics (open report asm-write-between-bitfield-reloads.md is the known case of this).

**Tried.**
- 1: no program built an extract whose vreg is phi-defined plus redefined in place; the shape did not come out of C.
- 3/7: struct copy, memset, atomic store/exchange, volatile and different-symbol reloads (out/a1-a4.c, b1-b2.c): "same". Verifier correction: the judge shows line 628 never ran in a1-a4 (41 of 77 lines each); the function decoded SHR/SAR extracts of a plain vreg base (660-669, 689-697) and returned 1, but the base was never one symref reload (671-676 did not run), so no symref identity was recorded and the caller's write-between check on load positions was not exercised.
- 4: bitfield compares unsigned and signed, UBFX against SHR forms, loops (out/b1.c, b2.c, c1.c): same; 45-52 of 77 lines ran.
- 5: SHL+barrel shapes (out/c1.c t1-t8): lines 698-703 and 710-714 did not run, since the barrel is fused by the flat pass after the ssa branch pass.

**Open.**  The SHL+LSR/ASR path (698-714) was never executed, so 5 is read, not tested. Condition 1's def_count versus def_total was not attacked. Local variables become VARs, so the extracts only reach this function as TEMPs inside one expression, where the order of evaluation is unspecified; the write-between cases could not be built validly. Weak: the code hardly ran.

## `ssa_cmp_values_expr_equal`

- hash: 37d6e8de44
- status: draft
- report: asm-write-between-bitfield-reloads.md, select-diamond-var-addr-reentry-misfold.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns 1 when the two CMP operands are proven to hold the same value (same symref address, same non-volatile integer global deref, same non-lval vreg, or two ADD/SUB-by-equal-immediate temps over equal bases), so the caller folds the compare as reflexive; 0 otherwise.

**Needs.**
1. Neither operand is a float, and the CMP does not read volatile memory.
2. R1-R3: the (sym, addend, deref) triples are equal AND the two operands read the same width and signedness (same btype/is_unsigned), not only the same symbol.
3. A resolved VAR/TEMP symref value (address) is the value at the CMP on every path: the def reaches the use, and nothing rewrites the slot between.
4. A deref'd global read in both operands sees the same memory: no write of any kind between the two reads (stores, calls, asm, atomics, block copy).
5. Same-vreg case: the vreg holds one value at both uses (not redefined between), same btype and signedness.
6. R4: both ADD/SUB defs have the same op, the same immediate, and the same ADD width/btype (32-bit vs 64-bit, narrow dest).
7. R4: the bases are the same value at both defs (reflexive temps, or the same symref identity at width and signedness equal).
8. R4 deref bases: the memory is unwritten between the two defs on every path (same block, no store, call, asm, atomic or block copy).

**Checked by.**
1. 964-966 (float btype), 972-974 (volatile access of the CMP); the ADD loads of R4 are not checked for volatile: NOTHING for that part (the loads are separate instructions).
2. NOTHING (986 compares sym/addend/deref only; btype and is_unsigned are not compared on this path).
3. 931-936 / ssa_var_block_def_src 400-440 scans the same block back from the use (bails on calls, indexed stores, asm, aliasing stores); the cmp's block start bounds it. The VAR single-def branch at 917-929 calls ssa_opt_vinfo, which returns NULL for non-TEMP vregs (use_def.c:17), so it never fires.
4. 984-987 needs both operands to be inline lval symrefs in the same CMP, so no instruction lies between. Not reached by any program tried.
5. 996-999 checks tag, lval, btype, is_unsigned; single def is not checked (rv1 >= 0 only). NOTHING for redefinition between uses of a multi-def VAR/PARAM.
6. 1013 (op), 1016-1017 (immediate value). NOTHING for width/btype of the ADD.
7. 1022 (reflexive: single-def TEMP chains, is_lval equal), 1033 (symref triple). Width/signedness of the bases: NOTHING.
8. 1038 ssa_no_write_between: same block, no STORE/STORE_INDEXED/STORE_POSTINC/FUNCCALL. Asm, atomics, block copy are not counted (open report asm-write-between-bitfield-reloads.md).

**Tried.**
2. a1.c, a2.c, b1.c, b2.c: `*(signed char*)&g == *(unsigned char*)&g`, `*(short*)&g == g` and ADD forms of them: loads become separate TEMP LOAD instructions, line 985 and the symref path are never reached, so no verdict (a2 missed).
3. e1.c, e2.c, f1.c: VAR pointers to `&a[1]` reassigned in branches, loops, goto *p and switch fall-through: same (the block-start bound keeps them correct); line 985 ran only in e1.c (src1 resolved to a symref, src2 did not), 986-987 never ran.
4. a4.c, b3.c/b4.c (unclean, UB): atomic add / store between two loads: loads are separate TEMPs, the R4 symref-deref branch (1030-1038) never ran.
5. e3.c, f2.c: R4 with reg bases, 64-bit immediates, narrow params: same; 1022 ran, 1033 did not.
6. f2.c: 64-bit ADD immediates: same.
7. 8. Not exercised: all programs went to 1022 or earlier; ADD src1 is never an inline deref in the IR at ssa:branch (dumps of b1.c at -O1/-O2).

**Open.**  Weak: the code hardly ran. Lines 966, 974, 986-987, 997-1000, 1030-1038 never ran (985 only in e1.c) under any of ~14 programs, because the IR at ssa:branch has loads as separate LOAD temps rather than inline lval symref operands, so the deref half (R2/R3) and the deref R4 branch look unreachable by C source alone. Width/signedness mismatch on those paths (needs 2, 6, 7) is a suspected gap by reading only, not confirmed. Whole function reviewed.

## `ssa_opt_compute_reachable_blocks`

- hash: 2220724799
- status: draft
- report: reachable-blocks-ignores-asm-goto-edges.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a malloc'd flag array, 1 = block reachable from the entry block following the IR's current terminators (not the stale CFG succs).

**Needs.**
1. The entry block is the block of instruction 0.
2. The terminator is the last non-NOP instruction of the block.
3. JUMP / JUMPIF targets map to their block; JUMPIF also reaches the fall-through block.
4. Every other entry into a block is followed: asm goto targets, switch-table targets, `&&label` blocks entered by IJUMP.
5. Returns and TRAP have no successors; any other last instruction falls through.
6. The worklist cannot overflow (each block pushed once, capacity nb).
7. The result is a superset of the truly reachable blocks (consumers drop phi edges / skip preds of "unreachable" blocks).

**Checked by.**
1. 121 (falls back to all-reachable when out of range)
2. 137-142
3. 155-164; ir_opt_reach_push bounds-checks (block_scan.c:281)
4. IJUMP/SWITCH_TABLE: 168-171 (via CFG succs, which include label blocks, cfg.c:121; an IJUMP block that is itself unreachable is fine). asm goto: NOTHING (INLINE_ASM falls to line 172)
5. 165-167, 172-173
6. 113-117, ir_opt_reach_push `seen`
7. NOTHING for asm goto (same as 4)

**Tried.**
- 4/7 asm goto: out/ag10.c hit (load_cse forwards a global store over a label block only the asm goto enters); new report reachable-blocks-ignores-asm-goto-edges.md. ag1-ag3, ag6-ag9: same (load not forwarded in ag9). ag4, ag5: judge `o0`, not a bug: their `// expect:` lines are wrong (ag4 f(1,4) = 2+100 = 102, ag5 f(5,4)+20 = 19+20 = 39); tcc -O0 prints the correct values. Disabling ssa:load_cse together with ssa:guard_collapse (which calls load_cse itself) fixes ag10 at -O1/-O2/-Os.
- JUMP/JUMPIF/return paths ran in every program; no break seen.

**Open.**  Lines 123-124 (bad entry mapping), 149-150 (all-NOP block), 170-171 (IJUMP/SWITCH_TABLE successors) never ran in my programs; switch-table and computed-goto paths not tried. Other consumers of the array (branch.c prune_unreachable_phis) are not reached with asm goto since SSA is disabled then.
