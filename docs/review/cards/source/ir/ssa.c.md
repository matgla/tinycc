# source/ir/ssa.c

## `ssa_alloc_phi`

- hash: 060cc6e6d8
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  Allocates one `IRPhiNode` with `num_preds` operand slots, every slot `vreg = -1` and `pred_block = -1`, and the caller's `orig_vreg`, `dest_vreg` and `btype`; it links nothing and frees nothing.

**Needs.**

1. `num_preds` is the number of edges that enter the block the phi is placed in, so every incoming edge has a slot.
2. `num_preds >= 0` and `num_preds * sizeof(IRPhiOperand)` is a size the allocator can serve, so the loop initialises exactly the slots that were allocated.
3. Every allocated slot starts at `vreg == -1` and `pred_block == -1`, so "no value on this edge" is told apart from a value: the renamer writes only the slots it reaches (`ssa.c:1166`).
4. Slot `i`'s `pred_block` is the `i`-th predecessor of the block, so a consumer that looks an edge up by pred block finds the slot the renamer filled.
5. `dest_vreg` is a TEMP position that no instruction and no other phi defines, below `ssa->next_ssa_vreg`.
6. `orig_vreg` is the VAR vreg of a variable that is promotable and live-in at the block, so the renamer fills the slots and the vreg compaction remaps them.
7. `btype` is the width/signedness class of the value the phi carries: the class of every def and every read of the variable.
8. `next` is NULL until the node is linked, and the node is linked into exactly one block's list, so it is freed once.
9. `cap_operands >= num_operands` for whoever appends an operand later.
10. Slots keep their index while the SSA use-def metadata (`block`, `slot`) is alive.

**Checked by.**

1. `source/ir/ssa.c:840` (the caller takes `cfg->blocks[df].num_preds`, the CFG's own list) — not tested inside the function; see Open for the two ways that list is not the set of edges.
2. NOTHING. The caller passes a count the CFG built (cfg.c: `cfg_add_edge`), and no line in the function or the caller tests it.
3. `source/ir/ssa.c:42-45`.
4. `source/ir/ssa.c:846-847` (the caller, for every slot).
5. `source/ir/ssa.c:841-843` and `992`; construct and rename are adjacent calls (`regalloc_entry.c:2942` and `2951`), so nothing allocates a temp between them.
6. `source/ir/ssa.c:823`, `977-986` (promotable and global vars only) and the renamer's own test `1162-1165`.
7. `source/ir/ssa.c:241-242` and `984`; a def reaches 241 only when it covers every read (`112-119`, `207-214`), so a narrower def never sets it.
8. `source/ir/ssa.c:35` (`mallocz`) and `848-849`; nothing else links a phi — `dup_diamond.c:465-470` and `opt_dsl_phi.h:106-108` only unlink.
9. `source/ir/ssa.c:39` — but NOTHING reads `cap_operands` (the only two mentions in the tree are `ssa.h:20` and `ssa.c:39`), and no pass appends: every write of `phi->operands[i]` is bounded by `num_operands` (`ssa.c:43`, `44`, `847`, `1166-1167`; `opt/ssa/engine/rewrite.c:111`; `opt/ssa/cfg/branch.c:81-96` shifts only).
10. `source/ir/ssa.c:42-45` at creation; the one pass that moves a slot, `opt/ssa/cfg/branch.c:80-96`, moves the metadata slot with it.

**Tried.**

1. 11 programs whose phis sit in blocks with duplicate predecessors — a jump table with several entries to one label plus a `goto` into that label, so the phi gets three or four slots that stay at -1 (`out/b5_dup_phi.c`, `b6_dup_phi_loop.c`, `b8_dup_default.c`, `b13_const_switch_goto.c`, `b14_switch_loop_goto.c`, `b23_dup_backedge.c`, `b24_dup_backedge_exit.c`, `b29_dup_call.c`, `b30_dup_two_vars.c`, `b31_dup_wide.c`, `b32_dup_narrow.c`; the dumps of b5 and b6 show `PHI [B1: T8, B7: T6, B7: undef, B7: undef, B7: undef]`): all "same", 12 of 12 lines ran. The -1 slots duplicate a filled slot, and sccp (`sccp.c:1339`), vrp (`vrp.c:1775`), `phi.c:109` and `regalloc_phi.c:291` all treat -1 as "no value".
2. Irreducible and mid-loop entries, all "same": Duff's device over a jump table (`b9_duff.c`), a `goto` into a loop body (`b10_goto_into_loop.c`), a two-header loop (`b11_irreducible.c`), a jump table into the middle of a loop (`b12_switch_into_loop.c`), a header with a duplicated back edge (`b23`, `b24`), a default block that is a loop header (`b16_default_header.c`), 21 distinct predecessors (`b20_many_preds.c`), plain diamonds and loops (`b1_diamond.c`, `b2_switch_dup.c`, `b3_switch_default.c`).
3. For 2: a phi in a block without predecessors can only be the entry block; `b33_entry_header.c` makes block 0 a loop header and hits the known bug `cfg-entry-loop-header-misses-phi` (want 7 9, got 2 574619650 at -O1, -O2 and -Os, `irexec: ssa_rename`), and its control `b34_header_not_entry.c` — the same loop with one instruction before the label, so the header is block 1 — is "same" and does get `T2 <-- PHI [B0: T4, B5: T9]`.
4. For 7: 64-bit (`b17_wide.c`, `b31_dup_wide.c`), `signed char`, `unsigned char` and `short` (`b4_narrow.c`, `b18_narrow_consts.c`, `b32_dup_narrow.c`), `_Bool` (`b19_bool.c`), a union written as `int` and read as a byte (`b27_union_btype.c`, `b28_union_unsigned.c`): all "same". The mixed-width shape does not arise — b27's byte write became a read-modify-write, so its phi stayed 32-bit.
5. `b7_noreturn.c` (a static `exit` defined after the call) is "o0": the known bug `noreturn-name-match-static-defined-later`.
6. `b25_dup_phi_copies.c` (`if (y == 1) x = p; else x = p;`) is "o0": the known bug `select-equal-slot-arms-drops-second-it-load`; its -O0 code is `ite eq / ldreq r0,[sp,#12] / strne r0,[sp,#8]`, the second load is gone. `b26_unequal_arms.c`, the same program with unequal arms, is "same".
7. Unreachable code that jumps into a join (`b15_dead_pred.c`, `b21_dead_pred2.c`) never reaches the renamer: "missed", 0 of 12 lines; `b22_dead_pred_loop.c` is "same".

**Open.**

- Condition 1 rests on the CFG's pred list, and that list is not the set of edges twice over. Block 0 does not hold the edge from the caller (the known bug above), and a jump table records one pred slot per table entry (`cfg.c:117`), which is where the -1 slots come from. A phi in block 0, once the known bug is fixed, will have no slot for the entry edge; every consumer has to read that as "no value".
- I found no valid C program in which a real, executable edge has no slot: the frontend drops unreachable code and folds constant conditions before SSA, so an unreachable block with an edge into a phi block never reaches the renamer.
- `cap_operands` is dead; a pass that appends an operand has to grow the array itself.
- Not looked at: the passes that read a phi after they have changed the CFG under it (`dup_diamond`, `guard_collapse`, `loop_header_dup`, `cross_jump`, `branch_thread`); `ssa_alloc_phi` has one caller, `ssa.c:845`.

## `ssa_place_phis_for_var`

- hash: 8171956481
- status: draft
- report: none
- by: MiniMax-M4 (high), 2026-12-04
- kind: rewrites

**Says.**  For one variable it returns the running phi counter after adding to `ssa->block_phis` one phi for
each block of the iterated dominance frontier of the variable's definition blocks at which the variable is
live-in; each phi gets a fresh TEMP destination, `var_btype`, and one operand slot per predecessor edge of
its block.

**Needs.**
1. Every block holding a write that the renamer turns into a fresh SSA name is a seed (`def_bits` complete),
   and a block that only updates the current name in place is not.
2. The worklist is closed under the dominance frontier: every block of the iterated frontier of the seeds is
   reached, and a block that receives a phi is expanded in turn (the phi is a definition for further placement).
3. A block enters the worklist at most once, the per-variable state starts empty for every variable, and the
   worklist cannot overflow.
4. `live_in` over-approximates the variable's true live-in set, so that line 836 prunes no needed phi and
   loses no needed frontier expansion.
5. The dominance frontier and the predecessor lists it reads describe every edge into the phi block,
   including the edge from the function entry when block 0 is itself a loop header.
6. Each phi has exactly one operand slot per predecessor edge, in the order of `cfg->blocks[df].preds`, so
   that `ssa_fill_successor_phis` fills the slot that belongs to that edge.
7. The phi destinations collide with no other TEMP: they are numbered from
   `ir->next_temporary_variable + phi_counter` and renaming starts above the last one.
8. `var_btype` is the width the phi-resolution copies must move (narrow, 64-bit, float and struct variables
   included).
9. The variable is one the renamer renames (`is_promotable`) and one whose value can cross a block boundary
   (`global`), so that a placed phi is read.

**Checked by.**
1. 816-821 only read the caller's bitmap; its content is `source/ir/ssa.c: ssa_scan_var_defs` (169) with the
   shared predicate `ssa_store_slot_def_pos` (96), which the renamer (1106) consults too.
2. 825-856, with 851-854 adding a phi block once.  The frontier itself is `source/ir/cfg.c: cfg_df_walk`.
3. 813-814 clear both bitsets, 816-821 and 851-854 test before pushing, the sizes are the caller's (956-958).
4. 836 tests it; the value is `source/ir/ssa.c: ssa_compute_live_in` (579), which this function does not check.
5. NOTHING.  `cfg_df_walk` skips a block with fewer than two predecessors and stops its climb at
   `idom(0) == 0`; `cfg_build_edges` has no edge for the function entry.  Known bug
   `cfg-entry-loop-header-misses-phi`.
6. 840 and 846-847 copy `num_preds` and `preds[]`.
7. 841-843, and the caller at 992, which sets `next_ssa_vreg` above the last phi.
8. 845 passes it through; it is filled by `source/ir/ssa.c: ssa_scan_var_defs` (the last definition whose
   dest btype is not INT32).  Nothing here checks it.
9. The caller, 977 and 981.

**Tried.**
- out/t01_entry_hdr.c: hit, 25 wanted, 8 at -O1/-O2/-Os, irexec ssa_rename - the known bug (need 5), the
  entry block is a loop header with one predecessor.
- out/t30_entry_two_preds.c: same; its dump shows a phi at block 0 with operands for the two back edges only
  and none for the function entry (need 5, second shape).
- out/t03_loop_phi.c, t04_prune.c, t05_two_defs_common_df.c, t06_pruned_join.c, t07_phi_seeds_phi.c,
  t08_irreducible.c, t09_multi_latch.c, t10_switch_join.c, t11_widths.c, t13_nested_loops.c,
  t14_narrow_mixed.c, t15_switch_fallthrough.c, t16_zero_trip_exit.c, t17_struct_byval_return.c,
  t18_struct_byval_call.c, t19_ll_mixed.c, t20_float_phi.c, t21_irred_inner.c, t22_recursion_loop.c,
  t24_switch_default_live.c, t25_cascade3.c, t26_loop_cascade.c, t27_kitchen_sink.c,
  t28_narrow_const_3way.c, t29_triple_nested.c: same, 29 to 32 of 32 lines ran (only 831 or 837 missing).
- Duplicate predecessors (need 6): out/p04_dupred.c, p21_dupphi.c, p19_dupcase.c, p06b_switch_dup.c: same;
  the second slot of a duplicated pred stays undef and the phi still holds.
- Sizes (need 3): out/p27_blocks360.c (362 blocks, 240 phis, heap bitsets), p24_manyvars20.c (20 live vars,
  three-byte liveness rows), p23_stress.c, p28_torture.c, p10_manyblocks.c: same.
- A dominance check over the `ssa_phi` dump of all 67 programs in out/ (a read whose definition does not
  dominate it) found no violation; it flags out/t01_entry_hdr.c only as a read of an undefined temp.
- out/t02_diamond.c and out/t12_struct_copy.c: missed, 0 of 32 lines - no promoted global variable is left.
- out/t23_nested_fn.c: rejected by the hosts (clang has no nested functions).

**Open.**
- Need 5 is unguarded and is the known bug; out/t01_entry_hdr.c reproduces it.
- The phi at block 0 in out/t30_entry_two_preds.c has no slot for the entry edge.  I found no program without
  undefined behaviour that observes it: a read of such a variable on the first trip is undefined in C.
- Needs 1, 4 and 8 rest on the caller's def scan, liveness and `var_btype`; every program built for them was
  "same", which is attacked, not guarded.  The liveness operand set matches the renamer for every opcode that
  exists at this point (no accumulator but MLA, and SELECT's fourth operand is an immediate).
- A variable read by a nested function through the static chain was not tested (out/t23_nested_fn.c).
- `ssa_scan_var_defs`, `ssa_scan_var_global`, `ssa_compute_live_in` and `cfg.c` were read only as far as
  these conditions needed.

## `raw_bitset_test`

- hash: a297090dae
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns nonzero iff bit `pos` of the byte array `bits` is set.

**Needs.**  none beyond the types (`bits` holds at least `pos / 8 + 1` bytes, `pos >= 0`; every caller passes a position that a `< num_vars` / `< n` test let through, and positions are unsigned bit-fields).

**Checked by.**  the callers (`ssa.c: ssa_scan_var_defs`, `ssa.c: ssa_live_mark_use`, `ssa.c: ssa_var_promotable`).

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `raw_bitset_set`

- hash: ea49b5b8b4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Sets bit `pos` of the byte array `bits`.

**Needs.**  none beyond the types (as for `raw_bitset_test`; `ssa_build_promotable` line 797 allocates `(num_vars + 7) / 8` bytes before the only writer of `is_promotable`).

**Checked by.**  the callers (`ssa.c: ssa_scan_var_defs` 234, `ssa.c: ssa_live_mark_use` 571, `ssa.c: ssa_build_promotable` 800).

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `ssa_narrow_store_imm`

- hash: 2c02043cb9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the constant a narrow (INT8/INT16) slot STORE of `c` leaves in a variable of the dest's type: truncated and sign- or zero-extended by `d.is_unsigned`; any other type returns `c`.

**Needs.**
1. `d` is the STORE's dest operand of a narrow covering store (lines 112-113 of the caller guarantee INT8/INT16 and an immediate src).
2. `d.is_unsigned` is the signedness every later read of the variable uses (a read that sign-extends a value stored through an unsigned operand would be wrong).
3. The variable is never read wider than this store (line 118 of the caller, `store_def_ok[pos] > bytes`).
4. The assignment the caller makes of it (`s.u.imm32 = ...`, 1109-1111) keeps the same width as the STORE had.

**Checked by.**  1: `ssa.c: ssa_rename_block_instrs` 1108-1111; 2: NOTHING; 3: line 118 of `ssa_store_slot_def_pos`; 4: NOTHING (the ASSIGN carries `d.btype`).

**Tried.**  p_narrow.c, p_narrow3.c, p_narrow4.c: `signed char`/`unsigned char`/`short`/`unsigned short` variables and struct fields with constant stores on both arms of a branch and in loops (phi of constants, negative and >127 values). All agree with the hosts, but **none reached lines 80-84 or caller lines 113-116**: before SSA a scalar variable's constant write is `V <- #imm [ASSIGN]`, and SRA (which would make narrow field STOREs) runs after SSA in the schedule the judge used.

**Open.**  Condition 2 and the whole function are unexercised: no C shape was found that gives a narrow immediate STORE to a VAR slot before renaming. Not a finding, only a gap.

## `ssa_store_slot_def_pos`

- hash: d1397764d7
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from GLM-5.4)
- kind: fact

**Says.**  Returns the VAR position of a STORE that fully redefines a local variable either with a plain value (turned into `ASSIGN` with a fresh SSA name) or with a memory read (`deref`/`StackLoc`/`SYMREF` with `is_lval || irop_is_local`, turned into `LOAD` with a fresh SSA name), else `-1` and the STORE stays a memory write. Handles 32/64-bit integer and scalar `FLOAT32`/`FLOAT64` slots (`!d.is_complex`), plus narrow `INT8`/`INT16` slots with immediate or matching-width/signedness load sources.

**Needs.**
1. The dest is a local var slot (is_local) of a VAR below `num_vars`.
2. The store's width covers every read of the variable: `store_def_ok[pos] <= bytes`, where `store_def_ok` is `max_read` of `ssa_scan_var_global` (widest read, 0xFF sticky for a non-scalar access).
3. A narrow (`INT8`/`INT16`) store counts only with a plain `IMM32` source (truncated by `ssa_narrow_store_imm`) or a memory load of matching `btype` and `is_unsigned`.
4. Memory-load sources match `load_mop` width/scalarness (`s.btype == d.btype` for `FLOAT32`/`FLOAT64`/`INT64`; `INT8`/`16`/`32` for `INT32`); plain value sources exclude `is_lval` memory operands.
5. The def scans (`ssa_scan_var_defs`, `ssa_scan_dominating_defs`, `ssa_compute_live_in`) and the renamer (`ssa_rename_block_instrs`) get the same answer for the same instruction, so that every fresh name the renamer creates has a kill in `def_blocks` and a phi where names join.

**Checked by.**  1: `ssa.c:107-130`; 2: `ssa.c:132-133`; 3: `ssa.c:125-128`; 4: `ssa.c:134-157`; 5: shared helper between scans and `ssa_rename_block_instrs` (`ssa.c:1133-1149`).

**Tried.**  `test_ir_ssa.c` (`test_ssa_rename_slot_store_deref_to_load_and_float_to_assign`), `20080529-1`, `pr39228`, `384_fuzz_load_cse_barrel_shift_imm`, `bug_ssa_inline_narrow_load_sign`.

**Open.**  See pre-existing note on `STORE x <- [y]` where `y` is a promoted VAR renamed earlier by `ssa_rename_block_instrs`.

## `ssa_mark_addrtaken`

- hash: 4cd4f0adfd
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For a LEA, ASM_INPUT or ASM_OUTPUT, marks the VAR it names as address-taken (when its position is below `num_vars`) and returns 1; for any other op returns 0.

**Needs.**
1. These three ops are the only way a VAR's address escapes to memory or to inline asm.
2. The caller skips ASM_INPUT/ASM_OUTPUT after the mark but not LEA (line 190-192), so a LEA's dest is still recorded as a fresh def.
3. `pos < num_vars` before the set (line 147).
4. Volatile variables are added by the caller's later loop (lines 258-268), not here.

**Checked by.**  1: NOTHING; 2: `ssa.c: ssa_scan_var_defs` 190-192; 3: line 147; 4: `ssa.c: ssa_scan_var_defs` 258-268.

**Tried.**  p_deref.c (`q = &u; q->b = 5; return q->a`, a pointer to a struct kept in memory while the pointer variable itself is promoted), p_single.c (`*q++` on a local pointer, `setjmp` buffer), p_narrow.c `fptr` (pointer parameter). All agree with the hosts.

**Open.**  1 is unchecked for ops other than these three (a nested function's static chain, `__builtin_va_start`, bounds tables); lines 139-141 and 145-148 that mark ASM operands were not reached (an ARM-only `asm` cannot run on the judge's hosts).

## `ssa_has_unsupported_ops`

- hash: 4ee4daf6f4
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when SSA construction must be refused for the function (a branch inside inline asm, or an IJUMP, SETJMP or NL_SETJMP anywhere), else 0.

**Needs.**
1. These are the only ops whose control flow phi placement cannot represent, or that restore registers across a rename.
2. `ir->func_has_asm_goto` is set for every asm that branches (line 159).
3. Every instruction is below `next_instruction_index` (lines 161-165).

**Checked by.**  1: NOTHING; 2: NOTHING (set elsewhere); 3: line 161.

**Tried.**  p_single.c: a function calling `setjmp`/`longjmp` with a volatile accumulator and a counter: tcc agrees with the hosts. p_bsetjmp.c: `__builtin_setjmp`/`__builtin_longjmp`: line 164 runs, SSA is refused for that function, result agrees.

**Open.**  Plain `setjmp()` is a CALL in this IR (only `__builtin_setjmp` is `TCCIR_OP_SETJMP`, frontend `primary.c` 854-881), so a function using `setjmp()` *is* SSA-renamed; that its locals survive the `longjmp` is left to the returns-twice property of the call, outside this group. Line 160 (asm goto) was not reached.

## `ssa_btype_read_bytes`

- hash: 27a0d081f0
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the access width in bytes of a scalar btype (1, 2, 4, 8), 0 for STRUCT/FUNC and anything else.

**Needs.**  none beyond the types (the table matches the target: `long long`/`double` 8, float/int/pointer 4).

**Checked by.**  table (lines 405-411).

**Tried.**  p_promo.c `l9`/`l10` (short and unsigned char reads), p_single.c `qs` (`long long` field). Nothing broke.

**Open.**  Lines 406 and 410 ran in no program; a 0 return is the conservative direction everywhere it is used.

## `ssa_global_var_pos`

- hash: 95dacfb7c1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the position of `vr` when it is a VAR below `num_vars`, else -1.

**Needs.**  none beyond the types.

**Checked by.**  lines 423-426.

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `ssa_global_read_width`

- hash: 0f69b9286f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For a var operand, records the widest read of that variable in `gs->max_read` (which becomes `store_def_ok`), or marks the variable global with a sticky 0xFF for a non-scalar access.

**Needs.**
1. `gs->max_read` has `num_vars` entries and `pos < num_vars` (line 432).
2. It is called for every operand that reads a variable's value or slot: the caller does src1, src2, MLA accum and the deref/post-increment store dest (`ssa_scan_var_global` 470-479). A variable in a fourth operand slot (SELECT condition, MAC fourth operand, indexed base) is not passed: NOTHING.
3. The 0xFF sentinel beats every width (line 437: 1, 2, 4, 8).

**Checked by.**  1: line 432; 2: `ssa.c: ssa_scan_var_global` 470-479; 3: line 437.

**Tried.**  p_promo.c (mixed narrow and wide reads), p_narrow*.c, p_single.c `post` (a pointer variable read as the base of a post-increment load). All "same".

**Open.**  Condition 2: the fourth operand. In practice a VAR sits there only through the deref-through-value shape, which no program produced.

## `ssa_global_mark_read`

- hash: f20b6aee94
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks a variable global when it is read before any full definition of it in the same block (or outside any block); a read after a kill in its block leaves it alone.

**Needs.**
1. `gs->killed[pos] == blk + 1` is set only by a covering slot store or a fresh def earlier in the block, in linear order (`ssa_scan_var_global` 507-535).
2. An in-place (non-covering) store neither kills nor reads, so a read after it is upward-exposed and makes the variable global (caller).
3. `blk < 0` is the conservative direction (line 447).

**Checked by.**  1: `ssa.c: ssa_scan_var_global` 512-535; 2: same, 519-525; 3: line 447.

**Tried.**  p_promo.c (`l1`: read at the loop top of a variable defined later in the body; `l4`, `s1`, `s2`: switch/join reads), p_single.c `irr` (irreducible loop). All agree.

**Open.**  nothing.

## `ssa_live_mark_use`

- hash: 0f312fd06c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Seeds the live-in of a block with a use of a variable, unless the block kills the variable first or the variable is not one phi placement asks about.

**Needs.**
1. `ue_b`/`kill_b` are sized by the compact index (`live_idx[pos] >= 0`): line 569 and the caller (`tcc_ir_ssa_build` 966-969: `var_bytes = (nlive + 7) / 8`, live-in NULL and unpruned placement when `nlive == 0`).
2. The kill bit is set only for the writes that take a fresh name, the same set as `def_blocks` (`ssa_compute_live_in` 615-635 mirrors `ssa_scan_var_defs` 194-222).
3. Uses are visited in block order, so a use *before* the killing instruction is still marked (caller loop 598-634).
4. Under-approximating USE or over-approximating KILL only removes a phi that is needed when a value truly crosses the edge: erring the other way places extra phis (comment 563-564).

**Checked by.**  1: line 569, `ssa.c: tcc_ir_ssa_build` 966-969; 2: `ssa.c: ssa_compute_live_in` 615-635; 3: caller loop; 4: by construction.

**Tried.**  p_promo.c (`s1`: variable defined in several switch arms of a loop and read at the top; `s2` swap; `s3` Fibonacci), p_single.c `d1`/`d3`/`irr`, p_compact.c `sw`. All "same".

**Open.**  nothing.

## `ssa_var_promotable`

- hash: ab2447628b
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Decides whether variable `v` is renamed to SSA names (with phis placed at the joins of its definitions).

**Needs.**
1. An address-taken or volatile variable is never promoted (line 703; volatile is added to the same bitset by `ssa_scan_var_defs` 258-268).
2. `dom_def`: exactly one clean definition that dominates every read (line 706; built by `ssa_scan_dominating_defs`).
3. `value_def` (SRA's field variables): line 711.
4. A block-local (non-global) variable needs no phi (line 716). This relies on the global scan seeing every read (`ssa_global_read_width` condition 2).
5. Single-block CFG: anything goes (line 718).
6. A variable whose only defs are slot STOREs is promoted only when every def stores a constant, or when it is an SRA field variable (lines 735-739). (It would be correct either way; this is a size heuristic.)
7. With several def blocks, or one def block with a non-empty dominance frontier, phis are placed for every join where the variable is live-in (lines 740, 752-756) -- correct only if `def_blocks` holds *every* fresh name the renamer creates (`ssa_store_slot_def_pos` condition 5) and the live-in is not under-approximated (`ssa_live_mark_use`).
8. Entry-only defs need an entry block without predecessors (line 747).
9. `off_mixed` (a variable named at an offset other than its home, which `ssa_rename_use` line 1047 would clear) bars promotion: checked at 706, 736, 738, 748 -- **not** at 711, 716 and 741.

**Checked by.**  1: line 703; 2: line 706; 3: line 711; 4: line 716; 5: line 718; 6: lines 735-739; 7: lines 740-756, otherwise NOTHING; 8: line 747; 9: lines 706, 736, 738, 748; at 711/716/741: NOTHING.

**Tried.**  p_promo.c (`l1`-`l10`, `s1`-`s3`: loop-carried, arm-defined, swap, block-scoped init, narrow in-place updates), p_single.c (`d1`-`d3`, `irr`, `post`), p_bsetjmp.c (`d4`-`d6`), p_narrow*.c, p_slotcopy.c, p_compact.c, p_complex.c. 21 of 26 lines ran; all "same". Not reached: line 757 (single def block with an empty frontier: `d4` did not take that path after CFG cleanup).

**Open.**  Condition 9: the `value_def`, non-global and multi-block-def returns do not look at `off_mixed`. A `_Complex double` read at +0 and +8 that reaches one of them would have the +8 read's offset cleared. The complex programs keep such variables as StackLoc (not VAR) slots, so the shape was not reached.

## `ssa_refuse_reason`

- hash: 58274ad2b9
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns a debug label for why `ssa_var_promotable` refused a variable (TCC_SSA_PROM_DBG only).

**Needs.**  none beyond the types (it only prints; "single-def-no-df" also covers refusals at 711-749).

**Checked by.**  lines 766-770.

**Tried.**  nothing (debug output; ran in no program because the env flag was off).

**Open.**  nothing.

## `ssa_build_promotable`

- hash: 229b0ac42c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns a bitset of the promotable variables and their count, NULL when there is none.

**Needs.**
1. `ssa_var_promotable` is pure in `info`/`cfg`, so the counting loop and the marking loop agree (lines 780, 799).
2. The bitset has `(num_vars + 7) / 8` bytes for positions `< num_vars` (line 797).
3. A NULL result makes the caller fall back (`tcc_ir_ssa_build` 940-943).

**Checked by.**  1: lines 780/799 (same arguments); 2: line 797; 3: `ssa.c: tcc_ir_ssa_build` 940-943.

**Tried.**  every program above (it runs for each function that reaches SSA). Nothing broke.

**Open.**  nothing.

## `vstack_push`

- hash: 60d91adac6
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Pushes name `v` on variable `pos`'s stack and logs `pos` so the dominator walk can pop to a mark.

**Needs.**  none beyond the types (the log and the stacks are popped together by `tcc_ir_ssa_rename` 1393, 1399-1410).

**Checked by.**  callers 1133, 1060.

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `vstack_top`

- hash: 6d2e1c47a1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the current SSA name of a variable, or -1 when nothing defines it on this path.

**Needs.**  none beyond the types (-1 means "no reaching definition"; callers then leave the access in memory or drop the phi operand).

**Checked by.**  line 1018.

**Tried.**  p_promo.c `l1` (a variable read on the first iteration before its first def), `d3`. Agree.

**Open.**  nothing.

## `ssa_rename_use`

- hash: 399a34b3ee
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Rewrites a VAR operand to the variable's current SSA name: a slot access becomes a plain value (is_lval cleared), a dereference through the variable's value keeps the dereference; returns 0 (not renamed), 1 or 2.

**Needs.**
1. Only promotable variables below `num_vars` (line 1028).
2. A use with no reaching name stays a memory access (line 1031); correct because before the first fresh name every access to the slot is a memory access and no slot store was dropped.
3. A slot access is exactly `is_lval && is_local` (line 1041); the caller turns a renamed slot LOAD into ASSIGN only for the slot case (lines 1081-1083).
4. `u.imm32 = 0` (line 1047) drops an offset. For a slot access the offset is the home offset unless `off_mixed` is set (bars promotion on most paths, see `ssa_var_promotable` 9). For a deref-through-value, `imm32` must never hold a displacement: NOTHING.
5. btype and signedness of the operand are kept (only vreg, tag, is_lval, imm32 are touched).

**Checked by.**  1: line 1028; 2: line 1031; 3: line 1041, caller 1081-1083; 4: NOTHING; 5: lines 1042-1047.

**Tried.**  p_deref.c: a pointer variable whose value is dereferenced with displacements 0, 4 and 8 (`vv->m1 = 7; p[1] = 4; q->b = 5`), written and read back through the same pointer in straight-line code and under a branch. Agrees with the hosts (so either the displacement does not live in `imm32`, or those accesses were not renamed). p_promo.c, p_single.c: slot accesses. Line 1032 (a use before any def) not reached in a renamed function.

**Open.**  Condition 4.

## `ssa_rename_phi_defs`

- hash: ee5372ee18
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  At the start of block `b`, pushes each phi's destination name on the stack of its (promotable) variable.

**Needs.**
1. Only phis whose `orig_vreg` is a promotable VAR (lines 1056-1059), the same test `ssa_fill_successor_phis` makes for the operands.
2. Each phi's `dest_vreg` is a fresh temp, distinct for each phi (phi construction, `ssa_place_phis_for_var`).

**Checked by.**  1: lines 1056-1059; 2: NOTHING (outside the group).

**Tried.**  p_promo.c `s1`-`s3`, `l3` (phis at loop headers and joins with constant operands). Line 1057 (a phi for a non-VAR) not reached. Agrees.

**Open.**  nothing.

## `ssa_vreg_pos`

- hash: 3a2b9a7dda
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns the position of `v` when it is a TYPE vreg below `n`, else -1.

**Needs.**  none beyond the types.

**Checked by.**  lines 1176-1178.

**Tried.**  nothing (trivial).

**Open.**  nothing.

## `ssa_vreg_holders_mark`

- hash: e63731cd4c
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Marks every TYPE position below `n` that something still names: the whole operand pool, the phis, the SValues saved with inline asm, the switch value tables.

**Needs.**
1. This list is complete: no other structure holds a temp or var position across compaction. (The intervals move with the map; SRA's range is fixed by `ssa_compact_vars`; a local Sym's vreg is excluded by the nested-function/debug guard; the frame-pointer cache is freed and the vreg index marked dirty.)
2. `ssa_vreg_holders_remap` visits exactly the same holders.
3. `irop_get_vreg` returns -1 for an operand whose vreg-type field is 0 (no vreg), so immediates are not mistaken for positions.

**Checked by.**  1: NOTHING; 2: by reading 1188-1216 against 1229-1254 (same five groups); 3: `tccir_operand.c: irop_get_vreg_w` 1913-1919.

**Tried.**  p_compact.c (inlined helper with unused locals, a statement-expression `switch`, a sparse `switch`, SRA'd struct fields across a loop), p_single.c (inlined `long long` parameter, array, post-increment). Compaction ran with gaps in both numberings (lines 1281-1293, 1319-1337) and the results agree with the hosts. Not reached: 1204-1206, 1210-1215 (inline asm, switch value tables).

**Open.**  Condition 1 for tables outside `TCCIRState`'s own lists (per-var caches of later passes keyed by position that outlive the rename).

## `ssa_vreg_holders_remap`

- hash: 48ff1c55fb
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Renumbers every TYPE vreg below `n` through `map` in all the holders `ssa_vreg_holders_mark` looked at.

**Needs.**
1. Same holder list as `ssa_vreg_holders_mark` (otherwise a position nothing remapped keeps a stale number).
2. Every holder was marked live, so `map[p] >= 0` for every remapped position (`map[p] == -1` would encode an invalid vreg).
3. `SSA_REMAP` is not evaluated twice on its argument (it is not).

**Checked by.**  1: by reading 1229-1254 against 1188-1216; 2: by the callers (`map[i] = live[i] ? m++ : -1`, 1279/1317, with `live` from the same mark); 3: macro 1223-1227.

**Tried.**  same programs as `ssa_vreg_holders_mark`. Nothing broke. Not reached: 1242-1243, 1248-1253.

**Open.**  nothing.

## `ssa_compact_temps`

- hash: 07af2fd6ef
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Closes the gaps in the temp numbering below `n` and returns the new count (also before SSA, with `ssa == NULL`).

**Needs.**
1. `n` is the number of temps any holder can name (`ir->next_temporary_variable` / `next_temp_pos` after the phis were numbered): callers 1347, 1412.
2. A temp nothing names is dead in every later pass (not only in the IR): `ssa_vreg_holders_mark` condition 1.
3. The map is monotone, as `tcc_ir_vreg_compact_temps` requires (line 1279).
4. After the move, per-temp side data is rebuilt: vreg index dirty (1291), frame-pointer cache freed (1292), `next_ssa_vreg` (1290).
5. `ir->next_temporary_variable` is updated by the callers (1348, 1415).

**Checked by.**  1: callers; 2: NOTHING; 3: line 1279; 4: lines 1290-1292; 5: callers.

**Tried.**  p_compact.c, p_single.c, p_promo.c (functions whose frontend temps the flat passes removed). Agrees. Line 1274 (`n <= 0`) not reached.

**Open.**  Condition 2.

## `ssa_compact_vars`

- hash: 91db09e6a1
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Closes the gaps in the var numbering after renaming (not before SSA), keeping the live order and adjusting SRA's range.

**Needs.**
1. Skipped when debug info or nested functions are in play (lines 1310-1312), the only readers of a local Sym's vreg.
2. The holders list is complete (`ssa_vreg_holders_mark` condition 1) and every holder was marked.
3. `ir->sra_var_lo >= 0` means a valid range; the new bounds count the live vars below the old ones (lines 1326-1333), and vars in the range stay contiguous (they do: order is kept).
4. `tcc_ir_vreg_compact_vars` moves the intervals and sets `next_local_variable`.
5. `ssa->is_promotable` and `ssa->var_store_def_ok` keep the *old* numbering after this (they are freed in `tcc_ir_ssa_free`); nothing may index them by a new position in between: NOTHING.

**Checked by.**  1: lines 1310-1312; 2: lines 1314-1317; 3: lines 1326-1333; 4: `vreg.c: tcc_ir_vreg_compact_vars`; 5: NOTHING.

**Tried.**  p_compact.c (`mixed`: SRA'd struct fields assigned in both arms of a loop branch; `big`: many dead locals), p_sracopy.c, p_narrow4.c (struct fields). Agrees; lines 1328-1332 ran in p_compact.c and p_sracopy.c.

**Open.**  Condition 5.

## `tcc_ir_compact_temps`

- hash: 3f3458627a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Before SSA: compacts the temps of the function, stores the new count and fits the interval arrays to it.

**Needs.**
1. Runs before any structure sized by temp positions is built that compaction does not move (`ssa_compact_temps` conditions 2 and 4).
2. The vars are not touched (a variable nothing names still counts as promotable).

**Checked by.**  1: NOTHING; 2: line 1347 (temps only).

**Tried.**  every judged program (it runs for each function at -O>0, 5 of 5 lines). Nothing broke.

**Open.**  Condition 1.

## `tcc_ir_ssa_free`

- hash: 213d24a62d
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Frees the phi lists of every block, the two arrays the SSA state borrowed and the state itself; a NULL state is ignored.

**Needs.**  none beyond the types (`block_phis` and `cfg` are either both set or both unset; a phi list already freed by `regalloc_phi.c` 968-980 has had its heads cleared).

**Checked by.**  lines 1423-1424, 1425.

**Tried.**  nothing (every program runs it 10 of 15 lines; lines 1424, 1429-1432 are the early return and the loop body over a non-empty list, reached only under ASan of the compiler, which the judge does not do).

**Open.**  The leak path (a phi list freed elsewhere with the heads left dangling) is the subject of the comment at `regalloc_phi.c` 968-972; not checked here.

## `ssa_fill_successor_phis`

- hash: f6590ccb04
- status: draft
- report: cfg-entry-loop-header-misses-phi.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For each successor of block `b`, writes the current SSA name of each promoted VAR into the successor phi's
operand slot of the first predecessor entry equal to `b`.

**Needs.**
1. The successor's predecessor list holds every edge on which the value can arrive, the function's entry included.
2. Phi operand slot `i` still corresponds to `preds[i]`.
3. Every slot that stands for an edge from `b` is filled, also when `b` is listed several times (shared switch cases,
   JUMPIF to the next instruction).
4. The stack top after the whole of `b` is the value on every outgoing edge (no edge leaves from the middle of `b`).
5. The stack of a promoted VAR holds names from dominators only and is never empty.
6. Blocks never visited by the dominator walk cannot reach a phi at run time.

**Checked by.**
1. NOTHING for the entry edge (known: the report above). Computed goto, asm goto, setjmp: ssa.c:159-164 (no SSA).
2. ssa.c:846-847 (`ssa_place_phis_for_var` fills `pred_block` in `preds` order); ssa.c:1166 bounds it.
3. NOTHING: ssa.c:1156 stops at the first match; the other slots keep -1. Later users tolerate it: sccp.c:1338 goes to
   BOTTOM, regalloc_phi.c:376 skips it, branch.c:60 drops all slots of a pred, branch.c:252/257 keep the edge when
   both ways of a JUMPIF reach one block.
4. cfg.c: tcc_ir_cfg_build (branches end blocks); ssa.c:159-164.
5. ssa.c:1367-1370 (initial name, below every frame); the log unwind in `tcc_ir_ssa_rename`.
6. ssa.c: `tcc_ir_ssa_rename` walks the dominator tree from block 0 (read, not tested).

**Tried.**
- 1: out/c.c hit at O1/O2/Os (x of the previous trip lost, loop header is block 0). Same fault as the open report, not new.
- 1: out/e.c (block 0 with two back edges): judged "same", no difference.
- 3: out/a.c, out/g.c (switches with shared targets in a loop), out/b.c (empty if arms): same. Attacked, not guarded.
- 4/5: out/h.c (partial writes of _Complex), out/i.c (64-bit swaps, continue, case fall-through): same.
- out/d.c: rejected (reads an uninitialized variable).

**Open.**  The -1 duplicate slots are safe only while every later pass reads them as above. Not all phi users were
read (known_ext.c, reassoc.c, dead_phi_cycles.c, dead_loop.c, regalloc.c), and no pass that moves a single edge of a
duplicated pair was searched for exhaustively. Lines 1152, 1159, 1163 never ran.

## `ssa_rename_block_instrs`

- hash: 77fd2ab2bc
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from Sonnet 5.5)
- kind: rewrites

**Says.**  Rewrites one block so that every operand naming a promoted VAR names its current SSA TEMP, and every covering or non-STORE definition of such a VAR pushes a fresh TEMP.

**Needs.**
1. A promoted VAR cannot change behind the IR (address taken, asm, volatile, setjmp).
2. Every operand slot that can hold a VAR before SSA is renamed, including the fourth slot.
3. Uses are renamed before the same instruction's definition is pushed.
4. A deref of the VAR's value stays a deref (use operands and STORE-family dests).
5. A non-STORE dest that writes through the VAR's value (is_lval, not local) is not turned into a fresh definition.
6. The renamer takes a fresh name for a STORE exactly when phi placement and liveness count it as a definition.
7. A write that gets no fresh name (partial or non-value STORE, post-increment write-back) is seen as a definition of that TEMP by every later pass.
8. Clearing an operand's offset (u.imm32) loses nothing: no promoted VAR is accessed away from its home offset.
9. LOAD turned into ASSIGN, and a value updated in place, keep the width and extension each read expects.
10. A narrow constant STORE leaves the constant truncated and extended as the VAR's type.

**Checked by.**
1. ssa.c: ssa_mark_addrtaken, ssa_scan_var_defs (interval addrtaken / is_volatile), ssa_has_unsupported_ops.
2. Lines 1073-1095, 1117-1122. Only MLA's fourth slot; UMAAL, FMA and SMLAxy are made after SSA (regalloc_entry.c, around 3421-3434).
3. Lines 1073-1095 come before 1125-1138.
4. Line 1041 (ssa_rename_use), line 1080.
5. NOTHING (line 1136 clears is_lval for any VAR dest).
6. NOTHING for a src1 that was a VAR slot: line 1106 asks ssa_store_slot_def_pos after line 1077 has rewritten src1 to a plain VREG, while ssa_scan_var_defs and ssa_compute_live_in asked it about the original STACKOFF / is_lval operand (rejected at ssa.c:125-129). Line 107 of the predicate's comment block assumes they agree.
7. NOTHING in this function.
8. NOTHING for the value_def, non-global, single-block and multi_block_def rules of ssa_var_promotable; off_mixed is tested only by the dom_def, store-only (const/SRA) and prom_single rules.
9. NOTHING.
10. `ssa.c:1137-1146` rewrites memory-read sources (`s.is_lval || irop_is_local(s)`) to `TCCIR_OP_LOAD` and plain values to `TCCIR_OP_ASSIGN` (with `ssa_narrow_store_imm` for `INT8`/`INT16` immediates).

**Tried.**
- 5: out/o.c IR dump (-O2): the front end copies the pointer to a TEMP before each deref write; no VAR-deref dest on a non-STORE op seen in the dumps. o.c was only dumped.
- 6: out/b.c dump shows `V1 <-- V0 [STORE]` from inline parameter binding; out/d.c (inline binding, multi-return, `v = same(w)` on one arm), out/c.c: same. No program was shown to give a lost phi. The binding dominates all reads of the parameter, which would hide the disagreement.
- 7: out/j.c (global / deref / float redefinition after a constant), out/e.c (short, float, global in loops), out/q.c (float return slot and parameter updated in place; line 1121 ran): same.
- 8: out/i.c (_Complex double/int, union with short halves): same.
- 9: out/e.c, out/l.c, out/m.c (narrow vars read signed and unsigned, 64-bit): same.
- all: out/n.c (narrow constants, ran 1108-1112): same.

**Open.**
- Weak on 5, 6, 8: attacked, not guarded. For 6 the conversion of a VAR-source STORE to ASSIGN was inferred from the code, not confirmed in a dump. A producer of `STORE Va <- Vb` on one arm of a branch, where Va is promoted and no counted definition's frontier covers the join, would lose the value.
- Lines 1092-1094 (MLA accumulator is a promoted VAR) never ran in any judged program.
- out/a.c judged at verification: same. out/o.c is rejected by the judge (no main; dump only).

## `tcc_ir_ssa_construct`

- hash: 3556a0f4a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns which VARs are to be promoted to SSA temps and the pruned phis they need (or NULL when none, or when the
function has IJUMP, SETJMP, NL_SETJMP or asm goto).

**Needs.**
1. Every control-flow entry into a block is a CFG edge.
2. A function re-entered by a returns_twice library call (`setjmp`, no SETJMP op) loses nothing C says it keeps.
3. A VAR whose address is taken, is named by inline asm, or is volatile is not promoted.
4. A write counts as a fresh definition only if it replaces every byte any read of the VAR sees.
5. A write that is not a fresh definition (in-place STORE, post-increment write-back) stays visible to every later read,
   and no later pass takes the temp it writes for single-definition.
6. Every value operand that names a promoted VAR is seen by the read/liveness scans and by the renamer.
7. A VAR named at an offset other than its home is not promoted (renaming drops the offset).
8. A phi is placed at every join where two definitions meet and the VAR is live.
9. A phi in the entry block has a value for the function's entry.
10. The phi's btype is that of the VAR.
11. The temp numbers of the phis collide with no other temp.

**Checked by.**
1. ssa.c:159, ssa.c:163; for the rest, `cfg.c: tcc_ir_cfg_build` (not read here).
2. NOTHING
3. ssa.c:267, ssa.c:281-284 (the interval flags are set by the front end).
4. ssa.c:470-486 with `ssa_store_slot_def_pos` (`store_def_ok[pos] > bytes`).
5. ssa.c:284-291 only withholds the def and the phi. `tcc_ir_ssa_rename` gives each promoted VAR an initial temp, so an
   in-place write always has a name to write. Nothing here refuses such a VAR; for later passes: NOTHING.
6. ssa.c:474, 504, 612 take the 4th operand for MLA only. The other mac ops (UMAAL, FMA*, SMLA*) are made after SSA
   (`regalloc_entry.c`, ra:umaal and later). SELECT's and the indexed ops' 4th operand is an immediate.
7. Partly: off_mixed is tested for dom_def, the store-only rule and the entry-def rule (`ssa_var_promotable`). The
   value_def, non-global, single-block and multi_block_def returns do not all test it: NOTHING.
8. ssa.c:984, `ssa_compute_live_in`, `cfg.c: tcc_ir_cfg_compute_dom_frontiers` (not read here).
9. NOTHING in this function. A VAR is uninitialized at entry (parameters are PARAM vregs), so the entry value is
   indeterminate anyway; the renamer's initial temp stands for it.
10. ssa.c:318-319 (`var_btype`, the last non-INT32 def wins).
11. ssa.c:948, 992-993.

**Tried.**
- 2: r.c (value kept across `setjmp`/`longjmp` with register pressure on the first path): same.
- 5: d.c, i.c (short/char/float locals, defs on branches and in loops): same.
- 5: j.c, k.c, m.c, n.c (inlined float/double/short/int64 params bound by STORE, then reassigned, old value kept,
  loops, inlined multi-return): same. In j.c the dump shows the in-place STORE writing the initial temp, which the phi
  takes on the other edge. It was not checked that any of these has two writes to one temp.
- 5: b.c, e.c, g.c, h.c (struct fields, meant to reach the SRA exemption): same, but SRA promoted nothing where the dump
  was read (e.c, h.c: refused; b.c, g.c: no field VARs seen), so the SRA rule was not attacked.
- 7: p.c, q.c (`_Complex` double/float/int/short, half writes, whole copies, loops): same. o.c: missed. It was not
  checked that any of them produced a VAR with off_mixed set.
- a.c, c.c: missed (nothing to promote).

**Open.**
- Weak: no program was shown to reach the SRA exemption, off_mixed, or a fresh def followed by an in-place write to the
  same temp. "same" here proves none of 2, 5, 7.
- LOAD_POSTINC / STORE_POSTINC write-back of a promoted pointer VAR places no def and no phi; whether such an op can
  exist before SSA construction was not checked.
- Switch value tables and inline asm SValues are not renamed here; asm VARs are addrtaken, tables were assumed constant.
- Nested-function captures, volatile params of inlined functions and the CFG builder were not examined.
- `tcc_mallocz` / `vector_resize` failure paths (lines 899, 959-960) not reviewed.

## `ssa_compute_live_in`

- hash: adfbe33c34
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns a block-major bitmap of live-in bits for the promotable "global" vars (indexed by live_idx), computed by backward dataflow over the CFG, or NULL when no CFG map or no vars.

**Needs.**
1. USE set equals every operand the renamer resolves through the name stack (src1, src2, MLA accum, dest of a non-covering STORE / STORE_INDEXED / STORE_POSTINC), and use is recorded only if not already killed earlier in the same block.
2. KILL equals exactly the writes that take a fresh name (def_blocks): every dest except the skipped ops and non-covering stores; use of an instruction is marked before its own kill.
3. A var whose op has another read operand the renamer rewrites (slot 3 of SELECT/LOAD_INDEXED/STORE_INDEXED, FMA, SMLAxx) would need to be in USE.
4. The dataflow is a true fixpoint over all successor edges (live_in(b) |= live_in(s) & ~kill(b)); visit order only affects speed, also with unreachable blocks.
5. Skipping s == b is harmless; out-of-range successors / blocks are ignored safely.
6. The covering-store test (ssa_store_slot_def_pos) gives the same answer here as in the renamer and the def scan (same predicate, same store_def_ok).
7. live_idx / var_bytes / bit indices agree (bit < nlive, buffer sz = nb*var_bytes).

**Checked by.**
1. 609-613, 628 (MLA at 613: never ran); 569 kill test before set.
2. 631-633, 620-622, 624-627; use marked at 609-628 before kill at 633.
3. NOTHING (the renamer only renames the accum of MLA, ssa.c:1092, so the two agree there; slot 3 of other ops is not renamed either).
4. 643-666 loop until no change; the order fallback at 641 only reorders.
5. 654 (self-loop adds nothing), 603, 647.
6. ssa.c: ssa_store_slot_def_pos shared predicate at 627 and ssa.c:1086 (same arguments, info->store_def_ok).
7. ssa.c:967-970 (live_idx numbering, var_bytes), 632, 569.

**Tried.**
3. out/*.c: nothing run with SELECT/FMA/SMLA in a var operand before SSA; no such op found in front-end output.
1. out/a1.c, a2.c, c1.c: loops with branches, switch, goto, struct fields, narrow stores of non-constant values (627-629 ran in c1.c): same.
2. out/a1.c, a2.c, b1.c: kills in loops, block-scoped redefinitions, unreachable code (u1, u2): same.
4. out/a2.c, b1.c: irreducible-ish gotos, unreachable loops: same.
- out/b2.c: judge o0 (hosts 17, tcc -O0 42) only in s1, whose `__asm__ volatile("" : "=r"(y) : "r"(x))` has an empty template, so y gets whatever its output register held: the program's own indeterminate value (gcc happens to give the input register), not a bug. s2/s3 agree (Opus verification).

**Open.**  Never ran: 586 (no CFG map), 604 (block out of range), 613 (MLA accum, MLA is formed after SSA), 622 (ASM_INPUT/OUTPUT, FUNCPARAMVAL skip: my asm program was invalid), 648, 655 (impossible indices). The rpo_count != nb fallback was not forced.

## `ssa_scan_var_global`

- hash: 94687f8a8e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Sets, per VAR, the "global" bit (read before any definition in some block, so a value may cross a block edge and needs phis) and the widest read width (max_read, 0xFF for non-scalar), which later decides whether a slot STORE counts as a covering definition.

**Needs.**
1. Every read of a var that is not preceded, in its own block, by a definition covering it sets `global` (src1, src2, MLA accum, deref/postinc store base).
2. max_read is at least the width of every read, anywhere in the function, because pass 2 uses it for kills.
3. A STORE-slot kill only when the store covers every read in bytes and offset (a store at +0 must not hide a read of another part of the var).
4. A non-store dest kills only if it really writes the whole var unconditionally (no read-modify-write, no lvalue/deref dest, no dest that is not written).
5. Instructions of a block are contiguous in index order and instr_to_block is right; killed[] is keyed by block.
6. The deref/postinc store base reads var's value even when the var was killed earlier in the same block only when it really was (line 514).
7. Ops that read a var through an operand slot the scan does not visit (dest of non-store ops, operands beyond src2/accum) add no reads.
8. Narrow-store (INT8/16 with immediate) kill is consistent with ssa_store_slot_def_pos (caller's later use of max_read).

**Checked by.**
1. 500-503, 504-505, 507-516 (reads at 442-449 mark unless killed in the same block).
2. 464-488 pass 1 over src1/src2/accum/store dest (429-440); btype 0 sticky 0xFF.
3. 520-522 compares only widths; offsets are not looked at. Offset-mixed vars are meant to be caught later by off_mixed (ssa.c 250-271, 706, 736), but a non-global var is promoted at 716 before that check: NOTHING for the offset part, no program reached it (complex and arrays stay in StackLoc, not VAR).
4. 526-533 (dest op other than FUNCPARAMVAL/VOID); irop_config for BFI/MLA read dest-as-src via src1/accum.
5. Comment at 490 and cfg->instr_to_block (ssa.c caller); not re-verified.
6. 512-516.
7. NOTHING for ops whose dest is also read in place (asm "+r" via ASM_OUTPUT only): ASM_OUTPUT is a dest kill, ASM_INPUT is src1; I did not check that "+r" always emits an ASM_INPUT.
8. 77-130 shares the same widths as 520; narrow store of non-constant not a def there and a kill here only if max_read <= bytes, which is the same test (store_def_ok > bytes).

**Tried.**
- 3 (offset): complex double, long long arrays, unions of 8/16/32/64-bit fields in loops with partial stores (out/a2,a3,c1-c4,e1-e4): all "same"; complex/array vars stay StackLoc, so the var-offset path did not run.
- 2/3 (width): SRA'd unions/structs with mixed widths and an inlined helper with narrow/64-bit params modified in loops (out/a3,c2,c3,d1-d4): same; kill lines 521-522 ran.
- 4: loops with narrow vars (out/b1,d4): same.

**Open.**  Weak: lines 475, 481-484 (STRUCT-width slot store, force-global), 505 (MLA accum), 514-516 (deref/postinc base after a kill) never ran in 17 programs (467 and 495 ran only in out/a3; out/a1 ran none of the function); no STORE_POSTINC or MLA var case was built. Offsets on var operands (condition 3) are unexplored since I found no program that makes a var, not a StackLoc, carry a second offset. No new bug found.

## `tcc_ir_ssa_rename`

- hash: 32cb958ff6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Renames every promotable VAR vreg to fresh SSA TEMP names by a dominator-tree walk (phi dests, instruction uses/defs, successor phi operands), turns var-slot LOADs and covering STOREs into ASSIGNs, then compacts temp and var numbering and refits the intervals.

**Needs.**
1. Every use of a promotable var sees the name of its dominating def (or the phi dest at a join); the name stack is restored on leaving each dom-tree node.
2. Phi operands are filled from the stack top at the end of each predecessor, for the correct pred index.
3. A STORE becomes a fresh-def ASSIGN only if it covers every read of the var, and phi placement (ssa_compute_*) agrees with that predicate exactly.
4. Narrow constant stores leave in the var the truncated/extended value of the var's type.
5. A deref through a var's value (is_lval, not local) stays a LOAD/STORE through the new name; only slot accesses become register values.
6. All operand slots that name a var (src1, src2, MLA accum, STORE dest as use) are renamed; non-STORE dests get a fresh name.
7. A var read before any def gets a defined bottom name (init_name) rather than a stack underflow.
8. Unreachable blocks / blocks not in the dom tree do not keep stale var names.
9. Compaction maps every holder of a vreg (pool, phis, inline asm, switch tables, SRA range) consistently; nested functions and debug are excluded for vars.
10. Allocation failure paths leave state consistent.

**Checked by.**
1. 1389-1409 (push log with log_mark pops), ssa_rename_use 1030.
2. 1155-1167 (pred_idx search, bounded by num_operands).
3. NOTHING in this function; ssa.c: ssa_store_slot_def_pos 96-130 is shared with phi placement (comment-only claim of agreement; ran fine in tests).
4. 1110-1113 plus ssa.c: ssa_narrow_store_imm 78.
5. 1041-1048, 1080.
6. 1073-1123, 1091-1095, 1125-1141.
7. 1369-1370 (init_name pushed below every frame); vstack_top 1018 returns -1 on empty.
8. NOTHING (blocks absent from dom tree are never visited at 1386-1409; relies on the CFG pass having removed them).
9. 1185-1255 (mark and remap walk the same holder set); 1310-1311 exclusions.
10. 1363-1364, 1377-1381 only; vector_push_back results are unchecked (1370, 1012-1013).

**Tried.**
- 3: out/a1.c, a2.c, c1.c: narrow (char/short/bool/bitfield) constant stores on diverging branches, loops, switch fallthrough, struct fields (SRA), 64-bit values: same at all levels.
- 5: out/b1.c `(vv = mk(k))->m0 = c`, union byte/half punning, same.
- 8: out/b1.c goto into loop middle and re-entry (irreducible-ish): same.
- 7: out/b1.c h5 (conditionally initialised var), out/b2.c setjmp/longjmp with volatile, inline asm "+r"/"0": same.
- 6: out/b2.c MLA-shaped `a*b+c`, same.

**Open.**  Weak: the code ran (42 of 47 lines in each program; not run: 1355, 1364, 1378-1380, the error paths), but no program differed, so only "attacked, not found". Not tried: unreachable-block shapes with dead code after return, VLAs, nested functions with var compaction, -g, allocation-failure paths, huge functions (compact_temps map sizes), x86_64 mode. 9 programs of 40 used (7 files).

## `ssa_scan_var_defs`

- hash: 51768f5c99
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans instructions and variable live intervals to populate `SSAVarInfo` bitsets (`addrtaken`, `def_blocks`, `multi_block_def`, `def_outside_entry`, `nonstore_def`, `nonconst_def`, `value_def`, `off_mixed`, `var_btype`) for SSA promotion and phi placement.

**Needs.**
1. `num_vars > 0` and `has_def` allocation succeeds.
2. Every `LEA` (source), `ASM_INPUT` (source), and `ASM_OUTPUT` (dest) on a `VAR` marks `addrtaken`; `LEA`'s `dest` still records a covering definition, while `ASM_*` skip def recording.
3. Ops with `has_dest` that do not define a fresh SSA name (`STORE_INDEXED`, `STORE_POSTINC`, `FUNCPARAMVAL`, `FUNCPARAMVOID`, and `STORE` failing `ssa_store_slot_def_pos`) are excluded from `def_blocks` (agreeing with `ssa_compute_live_in` and `ssa_rename_block_instrs`) and mark `nonconst_def`.
4. `LOAD_POSTINC` (if ever present before SSA) writing back `src1` is not a `VAR`.
5. `var_btype` (which omits `is_complex`) matches all covering defs of the promoted `VAR`.
6. Uninitialized `VAR`s (`!has_def`) mark `nonconst_def`; any `STACKOFF` operand with `imm32 != original_offset` (in slots `0..2`) marks `off_mixed`; `intervals[v].addrtaken` and `is_volatile` mark `addrtaken`.

**Checked by.**
1. `ssa.c:tcc_ir_ssa_construct`: 869; `ssa_scan_var_defs`: 176-177.
2. `ssa.c:ssa_mark_addrtaken`: 135-151; `ssa_scan_var_defs`: 190-192.
3. `ssa.c`: 196-214 (mirrors `ssa_compute_live_in`: 620-630 and `ssa_rename_block_instrs`: 1105-1127).
4. NOTHING in `ssa_scan_var_defs` (`LOAD_POSTINC` is only created post-SSA).
5. NOTHING for multi-btype defs or `is_complex` in `ssa_scan_var_defs`: 241-242.
6. `ssa.c`: 246-285; NOTHING for slot 3 (`IROP_A_SLOT3`) in lines 257-271.

**Tried.**  `out/p12_ssa_var_defs_dom.c`, `out/p17_ssa_edges.c`, `out/p21_ssa_asm_narrow.c`, `out/p24_ssa_var_more.c`, `out/p32_ke_unused_branches.c`, `out/p38_ssa_dom_only.c` all judged `same` (70/83 lines ran).

**Open.**  Lines 198-202 (`FUNCPARAMVAL`/`STORE_INDEXED`/`STORE_POSTINC` on a `VAR`), 211-212, 268-270 (`off_mixed`), and 284 were not reached in `DIR/judge` coverage.

## `ssa_scan_dominating_defs`

- hash: 410c3dae2a
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets `info->dom_def` for local `VAR`s written by exactly one clean definition (`def_at[v] >= 0`) that dominates every read of that `VAR`.

**Needs.**
1. Any non-clean or multiple write (`LOAD_POSTINC` `src1` write-back, `STORE_POSTINC`, `STORE` failing `ssa_store_slot_def_pos`, or >1 def) sets `def_at[v] = -2`, while `STORE_INDEXED` and `!irop_is_local(d)` `STORE`s are treated as reads, not definitions.
2. Every read of a `VAR` (`src1`, `src2`, slot 3 for MAC/`LOAD_INDEXED`/`STORE_INDEXED`/`SELECT`, and any non-defining `dest`) is checked for dominance by `def_at[v]` (`db == ub ? d < i : tcc_ir_cfg_dominates(cfg, db, ub)`).
3. Unreachable read blocks (`ub < 0` or `dom_tin[ub] < 0`) must fail dominance (`ok == 0`).
4. `VAR`s marked `addrtaken` (`LEA`, `ASM_*`, `is_volatile`) or `off_mixed` are rejected by caller `ssa_var_promotable`.

**Checked by.**
1. `ssa.c`: 315-337.
2. `ssa.c`: 338-363.
3. `cfg.c:tcc_ir_cfg_dominates`: 627-644 (`dom_tin[ub] < 0` returns 0).
4. `ssa.c:ssa_var_promotable`: 703, 706.

**Tried.**  `out/p07_ke_ops.c`, `out/p11_ke_switch_narrow.c`, `out/p17_ssa_edges.c`, `out/p38_ssa_dom_only.c` all judged `same` (48/52 lines ran).

**Open.**  Lines 316 (`LOAD_POSTINC`), 323 (`STORE` through `!irop_is_local` `VAR`), 332 (`NOP`), and 362 (`!ok` dominance rejection) were not reached in `DIR/judge` coverage.

## `tcc_ir_ssa_promote_multidef`

- hash: 7c3ac8b480
- status: draft
- report: none
- by: Antigravity, 2026-12-18
- kind: rewrites

**Says.**  Builds a fresh CFG and promotes any temporary (`TEMP`) defined in multiple places to a local variable (`VAR`) via `ssa_promote_multidef_temps_to_vars`.

**Needs.**
1. CFG accurately captures all blocks and control-flow edges of `ir`.

**Checked by.**
1. `ssa.c:1603-1607`: calls `tcc_ir_cfg_build(ir)` and frees `cfg` after promotion.

**Tried.**  Exercised via `tcc_ir_ssa_deconstruct` in `run_early_ssa_stage` across the IR suite and fuzz seeds `0-2000`.

**Open.**  Nothing.
