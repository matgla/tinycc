# source/opt/flat/cfg/jump_thread.c

## `tcc_ir_opt_eliminate_fallthrough`

- hash: 2d4434e5a6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: rewrites

**Says.**  NOPs a JUMP/JUMPIF whose target is the next non-NOP instruction, and a JUMPIF followed by a JUMP to the same target (a JUMPIF only if the heuristic at 190-232 allows); returns the count.

**Needs.**
1. Taken and not-taken paths of the removed jump reach the same instruction, with only NOPs (or the identical JUMP) between.
2. The dest operand of JUMP/JUMPIF is an instruction index (end of function = n).
3. Entries into the removed slot or the NOPs after it (labels, `&&l`, asm goto, switch table) still reach the same code.
4. The branch has no effect besides the transfer.
5. A flag setter left without a consumer is removed only if it has no other effect (volatile reads) and no other consumer.
6. Later passes stay sound once the branch (a block boundary) and then its CMP are gone.
7. The caller keeps jump-target marks and other derived data usable after the NOPs.

**Checked by.**
1. 174-187 (find_first_non_nop 18-27; its all-NOP fallback i+1 only matches a target of i+1).
2. NOTHING in this function (IR invariant).
3. 237: the slot becomes NOP in place, so indices are unchanged and entry there falls through. Remapping at compaction was not reviewed.
4. 169: only JUMP and JUMPIF.
5. `orphan_cmp_elim.c: tcc_ir_opt_orphan_cmp_elim_ex` tests volatility of CMP/TEST_ZERO and scans for consumers. For a flag-compare helper CALL, volatile operands of its PARAMs: NOTHING seen (see Open).
6. 190-232, partly: a heuristic against a const-prop misfold that the comment claims. It allows removal before JUMP/RETURN/TRAP regardless of calls, and says nothing about stores through pointers or inline asm.
7. NOTHING (stale is_jump_target marks are only conservative for the scan at 213).

**Tried.**
- 2: all programs below, no difference attributable to the pass.
- 5: `volatile float vf; void q(float x){ if(vf>x){} }` (out/w.c, out/v.c): -O0 reads vf, -O1/-O2 emit no reference to vf. A `volatile double` compare in v.c is still read. Not observable by the judge (the judge now rejects v.c and w.c: the ASan host build fails to link).
- 6: out/a.c, out/f.c, out/d.c (empty ifs after calls writing globals/locals through pointers, then a compare of the same memory): a, f same; d stopped at "o0": its m() is the known -O0 bug select-equal-slot-arms-drops-second-it-load.md (`a>b ? a : a`: `ite le; ldrle r1,[sp,#28]; addgt.w`), not this function.
- 3: out/b.c (computed goto, asm goto, switch): same, but only 31 of 50 lines ran.
- 1: out/c.c (setjmp, float and long long conditions), out/g.c (equal ternary arms): same.
- Over a, c and f every line ran except 160.

**Open.**
- Volatile float read lost (out/w.c): after sl_forward the dump shows the JUMPIF gone, and by the "dse" dump the `__aeabi_cfcmple` call and its volatile PARAM are gone too. Suspected cause: `ir_opt_nop_call_params` (call_params.c:89) NOPs PARAMs without a volatile test, reached from orphan_cmp_elim.c. Not confirmed: the TCC_DISABLE_PASS names tried (dse, orphan_cmp_elim, orphan_cmp, dce, jump_threading) did not bring the read back, and jt:fallthru/jt:orphan did not either. No report written, as there is no "hit".
- out/e.c: tcc -O0 prints 5 for `m1(-3,5)`, hosts and tcc -O1/-O2/-Os print -2 (`int r=(a&&b)?1:1; return r+(a>b?a:a);`). Not this function: the known bug select-equal-slot-arms-drops-second-it-load.md (-O0 disassembly: `ite le; ldrle r1,[sp,#28]; addgt.w r2,r0,r1`, the second load of the ITE dropped, the add made conditional). Verified 2026-12-07.
- The need for the guard at 190-232 was not tested by disabling it.

## `jump_threading_impl`

- hash: 43366f5ba6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Retargets each JUMP/JUMPIF to the end of the NOP / unconditional-JUMP chain at its target (before register allocation a JUMPIF is never moved to a lower index) and returns the number of branches changed.

**Needs.**
1. Only instructions with no effect (NOP, unconditional JUMP) are skipped, so registers, flags and memory are the same on arrival.
2. The walk ends on JUMP cycles and on long chains, and every stopping point is equivalent to the start.
3. A target equal to n (epilogue), or an all-NOP tail, stays a valid destination.
4. The branch's dest operand is an immediate instruction index that can be rewritten through `u.imm32`.
5. Entries not made by JUMP/JUMPIF (computed goto, switch table, asm goto) stay valid.
6. The new target is known as a branch target to every later consumer (`is_jump_target`).
7. Later passes that read loop layout by instruction order accept the new edges.
8. Post-RA, a JUMPIF turned backward keeps register assignment, scratch liveness and flags valid.
9. Codegen can encode a branch that changed direction (CBZ/CBNZ only go forward).

**Checked by.**
1. jump_thread.c:53-69
2. jump_thread.c:44-49 (visited, MAX_ITERATIONS, JT_MAX_MARKS); 121-122 clears the marks
3. jump_thread.c:26, 63, 115
4. jump_thread.c:115 (range only); the immediate tag is assumed from the IR form of JUMP/JUMPIF
5. jump_thread.c:110 (only JUMP/JUMPIF are rewritten, no instruction moves)
6. NOTHING here: lines 130-136 do not set the flag. Later `compact_nops` re-derives it (compact_nops.c:183-204) where it runs, and codegen counts real targets in `branch_target_reset` (codegen.c: ir_codegen_fill_branch_targets), which only some peepholes consult.
7. jump_thread.c:127-128 for JUMPIF only, and only pre-RA; unconditional JUMPs have NOTHING
8. NOTHING in code: only the argument in the comment at lines 83-89. `redundant_cmp` runs after threading (regalloc.c: tcc_ir_backend_regalloc_pipeline).
9. codegen.c: ir_codegen_cbz_form

**Tried.** All judged "same" (out/a.c has no `main`: it is the gdb probe of Open, and the judge rejects it).
- 6: b1.c, b3.c (returns and call arguments merged after a `goto`, with a call on the later path), b4.c `ret`.
- 7: b2.c (state machine, `continue` chains, nested loop with goto), b4.c `inf`.
- 8: b2.c `sm`/`sk`/`spin`, b4.c `far`/`two`.
- 5 (guarded, also attacked): b3.c `cg` (computed goto), `ag` (asm goto).

**Open.**
- gdb (out/flags.py, breakpoint at tcc_ir_codegen_generate) shows branch targets reaching codegen with `is_jump_target == 0` (out/a.c, out/b1.c). In a.c the same targets are unflagged with `jt:thread` disabled (via the NOP before them), so this function is not shown to be the cause. For b1.c the cause was not traced.
- codegen.c ir_codegen_before_ret_peephole (about line 2721) and ir_codegen_pre_patch_funcparam_allocations (about line 2571) test only `is_jump_target`. No program made either one fire across an unflagged target. The uses at about lines 3059 and 5058 were not examined.
- Condition 7: the flat loop passes that run after the pre-RA calls were not read.

## `tcc_ir_opt_unreachable_fold`

- hash: fecb11d220
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Finds instructions from which every path reaches a marked TRAP (`__builtin_unreachable`) through value-only
instructions, then makes a JUMPIF with a doomed target a NOP, or one with a doomed fall-through a JUMP.

**Needs.**
1. Only an unchecked `__builtin_unreachable` TRAP carries the mark (not `__builtin_trap`, not sanitizer or yasc checks).
2. A doomed instruction has every successor doomed.
3. An instruction with other successors (SWITCH_TABLE, IJUMP, asm goto, calls that may longjmp) is never doomed.
4. Nothing passed over can end or divert execution (call, exit, longjmp, hardware trap, asm).
5. Nothing passed over writes memory that another party can see.
6. Nothing passed over is a volatile access.
7. A cycle with no way into a TRAP is not doomed (an endless loop is not unreachable).
8. A partial result (round limit) is still sound.
9. Target and fall-through indices stay inside `doomed[0..n]`.
10. The rewritten JUMPIF is valid as NOP or JUMP, and flags it read are not needed by the removal.
11. Hidden entries into a block do not change what is true of paths leaving it.

**Checked by.**
1. `ubsan.c: gen_unreachable` line 299 (`!checked`); `put.c` line 237 zeroes the slot; no `op = TCCIR_OP_TRAP` rewrite found.
2. 331-339.
3. 297-298 (default: not passed over); 333.
4. 263-298 (no call, divide or asm in the list).
5. 302-306; STORE is not in the list.
6. 294 for LOAD only. NOTHING for a volatile operand of the other listed ops (ASSIGN, ADD, ...) or a volatile VAR
   destination, which line 304 lets through as local.
7. 321-342 (least fixed point from all zero).
8. 322 (the set only grows from true facts).
9. 336, 352; `doomed[n] = 0` at 321; `p + 1 <= n`.
10. 349, 355, 357 (JUMP keeps the dest operand in slot 0; the compare is left in place).
11. Holds by construction: doomed is a fact about forward paths only.

**Tried.**
- 6: g.c `vr`, a volatile read ahead of an exiting branch: same. A path that ends in the TRAP after a volatile access
  cannot be run by a valid host program, so the judge cannot show this either way.

Other programs, all "same" (pass ran, 41 of 43 lines): a.c (unreachable in ?:, ||, &&, switch default, loop exit,
statement expression); b.c (longjmp and exit before unreachable, computed goto label on a TRAP, asm goto, local array
store); c.c (inline assume, break/continue, dead-code label, do-while); d.c (dense, sparse and range switches, long
long and double compares, nested loops); e.c (struct and bitfield copy, VLA, division, indirect noreturn call); g.c
(atomic, overflow builtin, recursion, pointer loop). f.c (-fsanitize=unreachable, `__builtin_trap`) was "missed",
as expected when no TRAP is marked: it runs only the early exit.

**Open.** Lines 353 and 364 never ran (bad target, debug print). Whether a volatile access can reach this pass as an
ASSIGN or ALU memory operand was not checked in the IR. The 64-round limit was not reached by any program on purpose.
The TIR round trip of the mark (`tir.c` line 1990) and `irexec.c` were not reviewed.

## `find_first_non_nop`

- hash: ce30bf7288
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the first non-NOP index at or after start_idx, or start_idx if all remaining are NOP.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (Skipping NOPs never changes control flow; the fallback returns the original index, which is always valid.)

**Open.**  nothing

## `follow_jump_chain`

- hash: c537a3e1e7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows unconditional JUMPs (skipping NOPs) from target_idx, marking visited indices, and returns the final index (possibly n, the epilogue).

**Needs.**  
1. Each hop is a real unconditional JUMP, so reaching it always continues at its target.
2. Cycles terminate (visited, iteration and mark caps) and a cyclic result is still a valid landing point.
3. Indices stay in 0..n (marks array not overflowed).
4. Dest imm read here equals what the caller reads/writes.

**Checked by.**  
1. line 59: op == JUMP only (JUMPIF breaks at 69).
2. lines 46, 44: visited/iterations/JT_MAX_MARKS.
3. line 63 (next_target<0 || >n), caller line 115; marks bounded by comment at 29-33.
4. same dest slot via tcc_ir_op_dest_imm/irop_get_imm64_ex (tccir_operand.c).

**Tried.**  a1.c (nested loops with continue/goto/break, switch with unreachable default) and a2.c: judge 'same', lines 46-69 reached except 47 (cycle break).

**Open.**  Cycle behaviour (line 47) not reached by a program; JUMP with non-immediate dest not examined.

## `tcc_ir_opt_jump_threading`

- hash: 6b0499bbb4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs jump_threading_impl with backward JUMPIF retargeting disabled.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (The real logic is in jump_threading_impl (not in this group).)

**Open.**  nothing

## `tcc_ir_opt_jump_threading_post_ra`

- hash: e90c26bdea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Runs jump_threading_impl with backward JUMPIF retargeting allowed unless ra:jt_backward is disabled.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a (Soundness of backward threading post-RA rests on the helper comment (L: JUMP H emits only a branch); not tested.)

**Open.**  nothing

## `unreach_passes_over`

- hash: a15ae1f196
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 if q is a side-effect-free register/VAR value instruction that a doomed-path analysis may pass over.

**Needs.**  
1. Only ops with no control flow and no observable effect are listed.
2. A volatile load is not passed.
3. A store through a pointer (lval non-local dest) is not passed.
4. Any unlisted op (CALL, STORE, atomics, jumps, TRAP) returns 0.

**Checked by.**  
1. switch lines 265-292 with default return 0 (298).
2. line 294.
3. lines 302-306.
4. line 297-298.

**Tried.**  a2.c: path r += *p then unreachable: judge 'same'; lines 295 and 305 not reached. Note any path into __builtin_unreachable is UB, so extra passing-over cannot miscompile a valid program; the conservatism only affects missed folds.

**Open.**  Whether ASSIGN can carry a volatile lval source (not checked at line 294 for ASSIGN) - harmless given the UB argument above.
