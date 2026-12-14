# source/opt/ssa/dce/var_liveness.c

## `dce_var_liveness`

- hash: acc91d5ec5
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: rewrites

**Says.**  It builds a fresh CFG, computes backward liveness for every local VAR slot that has a definition it may remove, NOPs each such definition whose VAR is not live after it, and returns the number of instructions it NOPed.

**Needs.**
1. Every instruction that reads a candidate VAR's value or its slot is seen as a use of that VAR.
2. No VAR whose address escapes is a candidate, because its slot can then be read or written through a pointer this pass cannot see.
3. No volatile VAR is a candidate.
4. The CFG the liveness runs on has an edge for every way control reaches an instruction, and its blocks cover every instruction.
5. The liveness sets are the least fixed point of the backward equations; a superset is safe, a subset is not.
6. An instruction is removed only if its sole effect is to define that VAR: no memory write elsewhere, no call, no trap.
7. An instruction that is a mandated volatile access is never removed.
8. A store that does not cover the whole VAR slot must not kill the VAR's liveness.
9. Only VARs with a removable definition get a liveness bit, and every bit index used is inside the bitset.
10. A VAR that a nested function reads or writes is never a candidate.
11. Removing the instruction leaves the vreg use lists consistent.
12. A definition is removed only if the VAR is dead on every path out of it, including paths that re-enter its block.

**Checked by.**
1. 69-92 (`vl_mark_uses`: src1, src2, the MLA accumulator, and the dest of an instruction that is not a removable def); the same three positions are scanned for escapes at 166-175. NOTHING for the fourth operand of the other `tcc_ir_op_is_mac` ops (tccir.h:291), and NOTHING for an operand that names the VAR's slot with `vreg_type == 0`, which `vl_var_pos` (21-28) reads as "no vreg".
2. 155-183: any source operand that is a STACKOFF without `is_lval` (the slot's address) and any VAR feeding a LEA.
3. 157-161 (`iv->is_volatile`, and a missing interval).
4. 146 (a fresh `tcc_ir_cfg_build`, whose blocks tile `[0, n)`) and the bail-out list 126-138.
5. 231-252 (monotone from zero, `rounds <= nb + 2`) and the `!unstable` gate at 254.
6. 39-63 (`vl_def_pos`: a non-side-effect op, or a STORE to the VAR's own slot) and 94-112 (`vl_removable`).
7. NOTHING. `vl_removable` (94-112) looks only at `is_volatile` of the src1/src2 *vregs*; it never calls `dce_instr_reads_volatile` / `tcc_ir_instr_access_is_volatile` (dce_common.c:18), which every other DCE pass in this directory does: dead_var_stores.c:176, stackloc_stores.c:200, ret_path_frame_store.c:90, dead_overwrite_stores.c:280, dead_global_stores.c:387, temp_worklist.c:59.
8. 59-61 for a 64-bit VAR only. NOTHING for a narrow store to a 32-bit VAR, and NOTHING for a store at an offset other than the VAR's home -- `ssa.c:253-272` calls that shape `off_mixed` and refuses to promote it, so such a VAR does reach this pass.
9. 194-201, 208-213, 226, 267.
10. 121 (`ir->has_static_chain`).
11. `ssa_opt_nop_instr` (engine/rewrite.c:22-52) plus the caller's full use-list rebuild (dce.c:52-72).
12. 218-228 (the block's defs-so-far kill for upward-exposed uses) and 231-252 (the successor union).

**Tried.**
7. c1.c and e1.c put a volatile local in the function, so line 160 ran and excluded it; b4.c and p10_j.c read a volatile global, but the read always lands in a TEMP and the only candidate definitions are slot STOREs whose source is a value, so no volatile access was ever a removable definition. A volatile read has no effect on stdout, so the judge cannot see this condition at all.
8. p09_narrow.c (a byte store through `signed char *`), p05_complex.c (`_Complex float`/`_Complex double` locals) and p16_nrvo.c: a byte store through a pointer keeps the LEA, so the VAR is excluded at 155-183; `_Complex` locals are raw StackLoc slots with no VAR vreg; no `off_mixed` VAR survived to the pass in any program.
1 (fourth operand). No program could put a UMAAL/FMA/FMS/FNMS/SMLA<x><y> in front of the pass: tccir.h:264-274 and regalloc_entry.c:3428 say those ops are written only by ra: passes (opt/ra/fma_fusion.c, umaal_fusion.c, smulxy_fusion.c), which run after the SSA pipeline.
1 (vreg_type 0 slot operand). p13_lea.c, p14_vol.c, p15_fold.c, c1.c, e1.c: in every case the address-taking LEA either survived to ssa:dce (so the VAR is excluded) or lea_fold/lea_rmw_fold rewrote the access back to a VAR operand (p13: `V0 <-- T1 [STORE]`); no raw StackLoc read of a candidate VAR appeared.

**Open.**
- Lines 270-272, the removal itself, never ran. In every program I built the only candidates are the return slots of inlined callees (the one VAR shape ssa.c:735-739 leaves unpromoted without being address-taken), and each of their definitions is a `return`, so a definition is never overwritten before the continuation reads it. The removal is therefore untested, and every verdict below is "same".
- Lines 126, 139, 148-149 and 203-206 never ran (the bail-outs and the no-candidate early return); line 173 ran only in e1.c, because no other program had an MLA at ssa:dce time.
- The judge broke at 19:12: armv8m-tcc was rebuilt and its bare-metal libtcc1 cache (`libtcc1-bm/cbee140b5149`) cannot be created in the read-only tree. I ran the judge through DIR/j, which sets `MAKEFLAGS=LIBTCC1_BM_DIR=` to the newest existing cache, so the link uses the archive built by the previous compiler build. Same compiler, same sources, same flags; the two verdicts taken before 19:12 (p00_probe.c, p04_t01.c) used the normal path.
- I did not read var_liveness.c lines 1-20 and 113 beyond what code.md shows, and did not check whether `tcc_ir_get_live_interval` can answer for a VAR position at or past `variables_live_intervals_size`.
- No program was judged "hit", so there is no NAME.md; the two conditions marked NOTHING (7 and 8) are stated from the code, not from a miscompile.

## `vl_var_pos`

- hash: 4afa84c709
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the VAR position of an operand's vreg, or -1 if it is not a VAR or its position is >= num_vars (trivial).

**Needs.**
none beyond the types

**Checked by.**
(trivial)

**Tried.**  Nothing; "no" (-1) is the conservative answer for the callers that treat -1 as not-a-candidate. Note a -1 on a use means the use is ignored, so it relies on the position bound being the real VAR count (next_local_variable).

**Open.**  nothing

## `vl_store_is_slot_def`

- hash: 17c4489fb7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a STORE destination writes the VAR's own slot (non-lval VAR, or a plain local lval that is not an llocal), false for symbols and stores through a pointer held in the VAR.

**Needs.**
1. a sym destination is never a slot def
2. an lval destination that is local and not llocal really is the VAR's own home slot, written in full (not at an offset or narrower than the VAR)
3. a non-lval destination is a value def of the VAR

**Checked by.**
1. line 33-34
2. line 35 tests local/llocal only; width and offset are not tested here. Caller: var_liveness.c: dce_var_liveness (lines 162-183) marks excl every VAR whose address reaches a src as LEA/&V, so a partial write needs a VAR with no address source; SSA promotion (ir/ssa.c) leaves only addrtaken VARs, which are all excl
3. line 35

**Tried.**  out/b1.c, b2.c, f1.c (narrow stores through *(uchar*)&x, union members): judged same; the &V source stays in the IR so the VAR is excluded and vl_store_is_slot_def runs only on lines up to 35 with no candidate left.

**Open.**  A narrow or offset write to a non-excluded VAR would be treated as a full kill (vl_def_pos only rejects STRUCT and 64-bit widening, not 8/16-bit stores into a 32-bit VAR). No program reached a non-excluded VAR that survives SSA, so this stays unconfirmed.

## `vl_def_pos`

- hash: de47643340
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the VAR position that instruction q fully defines and may NOP when dead, or -1 when q is not such a def (side-effect op other than slot STORE, symbol or through-pointer dest, struct, or a 64-bit VAR written with a narrower btype).

**Needs.**
1. only ops without side effects (or the slot-STORE form) are returned, so NOP-ing a dead one loses no effect
2. a returned def writes the whole VAR (kills all earlier bits): not a struct, not a 32-bit-or-narrower store into a wider VAR
3. the dest is not a pointer-held write or symbol
4. the VAR is not volatile / address-taken (excl is applied by the callers, not here)

**Checked by.**
1. lines 44-46
2. lines 55-56 (STRUCT) and 59-61 (64-bit intervals); NOTHING for an 8/16-bit btype STORE into a 32-bit VAR
3. lines 45, 48-49
4. callers: dce_var_liveness tests VL_BIT(excl, dp) at lines 199, 226, 267

**Tried.**  Item 2 (narrow store into a 32-bit VAR): out/b1.c, b2.c, f1.c, e1.c. Every such store keeps a LEA/&V so the VAR is in excl, or SSA promoted the VAR; the candidate path (vl_mark_uses, vl_removable) never ran in any of 14 programs, so no wrong NOP was reachable.

**Open.**  A non-excluded, non-promoted VAR does reach the pass: an inlined function's return slot with several non-constant `return`s is a store-only-global VAR that ssa_var_promotable refuses (out/v1.c-v4.c, added in verification, TCC_SSA_PROM_DBG shows it); its defs are full-width STOREs of the return type, so the narrow-store case stays untried. out/d2.c's `irexec` (ssa:iv_strength_reduction at -O2, function f with a `break`) is the known docs/bugs/ivsr-register-limit-early-exit.md (concrete program f(a, 0x40000000, ...) prints 6 instead of 158 at -O2; 158 with the pass off), not this group.

## `vl_mark_uses`

- hash: 978c44b671
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets in `live` the dense bit of every candidate VAR that q reads (src1, src2, MLA accum, and a dest that is not a full def), skipping bits already in `kill`.

**Needs.**
1. every read of a VAR by q is collected: src1, src2, accum, and a dest used as a pointer or partial write
2. a dest that is a def is not counted as a read
3. p[] is large enough (src1, src2, accum, dest = 4)
4. map[p] is a valid index (p < num_vars from vl_var_pos)
5. ops with a read in a slot outside these four (none known) are covered

**Checked by.**
1. lines 73-85
2. line 83 (vl_def_pos < 0)
3. line 72 (p[4], at most four pushes)
4. vl_var_pos line 27
5. NOTHING: has_src1/has_src2 gates mean a VAR in an unused slot is never read; accum only for MLA

**Tried.**  Sonnet's 14 programs never ran it. Added in verification: out/v1.c-v4.c (an inlined function with three non-constant returns, its return slot a store-only-global VAR): judged same, lines 73-84 ran (not 80-81 MLA accum, 85).

**Open.**  A def that is also a read (dest = dest op x written as one VAR with a STORE slot def) relies on src being collected first at line 224 before the def bit is set (var_liveness.c: dce_var_liveness lines 224-227): correct in order.

## `vl_removable`

- hash: 4897eb31af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  True unless src1 or src2 of q reads a volatile vreg's interval.

**Needs.**
1. a dead instruction that reads a volatile VAR must stay
2. all operand slots reading a vreg are looked at (src1, src2)

**Checked by.**
1. lines 104-108
2. NOTHING for the MLA accum operand and for an lval dest read; volatile VARs are also excluded as candidates at var_liveness.c line 159-160 and gens_fusion refuses volatile for MLA, so no path found

**Tried.**  out/v1.c-v4.c (verification) bring a candidate VAR to the pass but none of its defs is dead, so line 269 never calls it. Rework 2026-12-10: out/r4.c f1 (`int *p = &x; *p = c + 5;` then `*p = n` / `*p = n + 1` on both arms of an if, x read after: x stays a store-only-global VAR (ssa.c:735, TCC_SSA_PROM_DBG), the first STORE is dead): same, 11/13 lines (not 101, the src2 operand, nor 108, the volatile refusal). out/r5.c (the dead STORE's value is read from a volatile local): same, 11/13; the volatile read reaches the STORE through a `T <- V [LOAD]` temp, so the STORE's own operand is not volatile, and the -O1 code keeps the volatile load (ldr.w ip, [sp, #4]). out/r1.c, r3.c (address taken and dropped, inlined return slots): no dead candidate def.

**Open.**  Line 101 (a src2 operand) needs a dead non-STORE def of an unpromoted VAR, and an ASSIGN/arith def makes the VAR promotable (nonstore_def, ssa.c:735), so only an address-taken-at-SSA VAR whose escape is gone by this pass would bring one; not reached. Line 108: a dead def whose operand is itself a volatile vreg; the front end loads a volatile into a temp first, so not reached. MLA accum with a volatile VAR was not tried; fusion appears to reject volatile.

