# source/opt/flat/loop/loop_exit_analysis.c

## `find_loop_exit_condition`

- hash: 31cac0cbec
- status: draft
- report: loop-elim-removes-endless-goto-loop.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Finds a `CMP iv,#limit` + JUMPIF in the first four instructions of the header or the last four of the loop and returns its indices, the limit, the condition under which the loop exits (inverted for the bottom-tested shape) and the exit target.

**Needs.**
1. The CMP reads the IV vreg itself and an immediate; the limit fits the IV's width as an int.
2. The JUMPIF reads the flags of that CMP (only NOPs between them).
3. Top-tested: a JUMPIF whose target is beyond the loop is an exit, and it runs on every iteration.
4. Bottom-tested: the JUMPIF is the back edge and its fall-through leaves the loop.
5. The returned condition is the exit condition: the inversion of every comparison token is right.
6. The CMP and JUMPIF lie inside [start_idx, end_idx].
7. The test found is the loop's only exit, or every caller checks the other exits itself.
8. Entries into the loop other than the header (computed goto, switch, asm goto) are excluded by the caller.

**Checked by.**
1. Line 88 (vreg and immediate); width: NOTHING (line 96 truncates the 64-bit immediate to int; a 64-bit IV is the callers' business, find_induction_vars_ex).
2. Lines 99-105.
3. Line 118 for the target; that the test runs on every iteration: NOTHING (a test in the header window under an inner `if` would be taken).
4. NOTHING (line 131 checks only that the target is in the loop; known report loop-elim-removes-endless-goto-loop.md, also reached through ssa:ptr_iv_exit_subst, see ptr_iv_exit_subst__piv_try_candidate pack).
5. Lines 135-170.
6. Lines 67-70, 100-103.
7. NOTHING here; ptr_iv_exit_subst.c: ptr_iv_exit_subst_loop 286-296 checks; the other callers (loop_eliminate.c, loop_unroll.c, const_sim.c) not read.
8. NOTHING here; callers (ptr_iv_exit_subst.c: piv_try_candidate single-entry test) not read for the flat callers.

**Tried.**
- 3, 7: break in the middle of the body, test after the step, do-while with post-increment (a.c f, g, h): same.
- 1, 5: unsigned limits near the wrap, a signed IV compared unsigned, `!=` with step 3 and an inner break (b.c): same.
- 3, 7: pointer and counter with a mid-loop exit, an exit nested under `if` (c.c): same.
- 8: computed goto, switch (Duff) and asm goto into the middle of the loop (d.c f, g, h): g and h same; f is `o0` (also e.c, reduced): a codegen bug at -O0, docs/bugs/codegen-drops-reload-at-address-taken-label.md (the reload of `j` after the address-taken label `mid` is missing; seen in the -O0 disassembly), not this function.

**Open.**
- Lines never run (a.c, b.c, c.c; d.c and e.c stop at -O0): 68-70, 101-103, 108, 137-151, 158-163, 167-169 (most inversions), 174.
- 3: a test inside the header window that only runs on some iterations was not attacked.
- 1: 64-bit IV with a limit beyond 32 bits not tried.
- 7, 8: the flat callers' own checks (loop_eliminate.c, loop_unroll.c, const_sim.c) were not read.

## `compute_trip_count`

- hash: 5a03250788
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Computes the exact non-negative trip count for a positive-step loop exiting when `iv <cond_token> limit`, or `-1` when uncomputable or wrapping.

**Needs.**
1. `step > 0`.
2. `init_val` and `limit` are widened to `int64_t` with signedness matching `cond_token` (`uint32_t` for `TOK_UGE`/`TOK_UGT`, `int32_t` for `TOK_GE`/`TOK_GT`).
3. `TOK_GT`/`TOK_UGT` refuses `limit == MAX` (would wrap without exiting) and `TOK_UGE`/`TOK_UGT` refuses if `lo + trips * step > UINT32_MAX` (counter wraps past limit); signed wrap is UB in C.
4. Callers reject `trip_count <= 0` when assuming `>= 1` trips (e.g. bottom-tested loops) and check `trip_count <= 0` so `trips > INT32_MAX` (which wraps `(int)trips` negative) is rejected.
5. Loop has no other exits and `cond_token` is the true exit condition (`TOK_EQ`/`TOK_NE`/inverted conditions return `-1`).

**Checked by.**
1. Line 196 (`if (step <= 0) return -1;`).
2. Lines 201-204 (`is_uns`, `lo`, `hi`, `range = hi - lo`).
3. Lines 221-222, 228-229, 234-235.
4. Line 223, 236 return `(int)trips` (max `trips` is `0xffffffff`, always `< 0` when `> INT32_MAX`); all callers (`loop_eliminate.c:291`, `loop_unroll.c:229`, `const_sim.c:1682`, `ptr_iv_exit_subst.c:280`) check `<= 0` (and `seq_guard_elim.c:435,465` checks `entry >= 0 && limit >= 0` and `trip < 1` for rotated loops).
5. Lines 239-246 return `-1` for `TOK_NE`, `TOK_EQ`, and `default`.

**Tried.**  `out/p16_trip_count_edge.c` (`hit` in `ssa:loop_unroll` due to `try_eliminate_loop_symbolic` open bug `loop-elim-symbolic-drops-skip-path.md`, while `test_trips` exercising signed/unsigned/wrap/`!=`/`==` cases matched hosts and `-O0`), `out/p02_lcs_softcall_all.c` (`same`), `out/p20_relayout_end_label.c` with `TCC_DISABLE_PASS=loop_relayout` (`same`).

**Open.**  None.

## `collect_body_instructions`

- hash: 8f041dfcba
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Collects all non-NOP body instruction indices in `[loop->start_idx, loop->end_idx]` (excluding `cmp_idx`, `jmpif_idx`, `iv_def_idx`, and `JUMP`s) into `body_indices[0..max_body-1]`, or returns `-1` if the loop contains disallowed instructions or exceeds `max_body`.

**Needs.**
1. Every instruction in `[loop->start_idx, loop->end_idx]` that alters control flow or cannot be safely cloned `trip_count` times (`JUMPIF`, `JUMP` other than back-edge/trampoline, `IJUMP`, `SWITCH_TABLE`, `RETURN*`, `FUNCCALL*`/`FUNCPARAM*`, `INLINE_ASM`, `*_POSTINC`, `BLOCK_COPY`, `SELECT`, `SETJMP`/`LONGJMP`, `VLA_ALLOC`, `STORE` binding a memory load to a `VAR`) causes `-1` (or caller rejection).
2. `out_has_memory` is set whenever any collected instruction reads or writes memory.
3. Collected count does not exceed `max_body` (`body_indices` never overflows and body is never truncated).

**Checked by.**
1. Lines 282-342 reject `JUMPIF`, `FUNCCALL*`, `FUNCPARAM*`, `INLINE_ASM`, `LOAD_POSTINC`, `STORE_POSTINC`, `BLOCK_COPY`, `STORE` to `VAR` reading memory, and `SELECT`; line 270 skips ALL `TCCIR_OP_JUMP` (NOTHING checks `JUMP` leaving the loop forward or jumping over body instructions, and `loop_unroll.c:436` only rejects backward `JUMP < start_idx`); NOTHING rejects `IJUMP`/`SWITCH_TABLE`/`RETURN*`/`SETJMP`/`VLA_ALLOC`.
2. Lines 312-318.
3. Lines 345-349 (`if (count >= max_body) return -1;`).

**Tried.**  `out/p14_collect_body_goto_out.c` (`same`: frontend eliminated dead code after `goto` before `loop_unroll`), `out/p15_collect_body_special_ops.c` (`same`, 40/42 lines ran), `out/p23_purity_and_unroll_cov.c` (`same`).

**Open.**  Line 271 (internal/exit forward `TCCIR_OP_JUMP` in an unrolled loop) and line 310 (`*_POSTINC`/`BLOCK_COPY` in a loop reaching `collect_body_instructions`) were not reached because rotated/dead-code-cleaned loops removed `JUMP` before `loop_unroll`, and `p23` was declined upstream or used `STORE`.

## `find_loop_exit_condition_op`

- hash: 84bf722cb4
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Scans the header `[header_idx, header_idx+3]` and tail `[end_idx-3, end_idx]` of `loop` for a `CMP iv_vreg, limit_op` immediately followed by `JUMPIF` either exiting past `loop->end_idx` or branching back inside `[start_idx, end_idx]`, returning the limit operand, exit condition token, and exit target.

**Needs.**
1. `CMP` compares `iv_vreg` against either an immediate or a non-lval, non-sym, non-complex `vreg` (and NOT a stack address `is_local && !is_lval`), with no intervening instruction clobbering flags before `JUMPIF`.
2. When `JUMPIF` branches into `[start_idx, end_idx]`, it is the loop's back-edge (not an internal forward branch) whose fall-through `i + 2` is the exit, and `cond` is invertible (`TOK_GE`/`GT`/`LT`/`LE`/`EQ`/`NE`, plus unsigned tokens if supported).
3. Caller verifies `CMP` has no barrel shift and `limit_op` is loop-invariant / not modified in the loop.

**Checked by.**
1. Lines 379-393 (`i + 1` adjacency guarantees no intervening instruction); NOTHING excludes `irop_is_local(cmp_src2) && !cmp_src2.is_lval` (`&local` has `vreg >= 0`) on line 387-388.
2. Lines 398-429 (`jmp_target > loop->end_idx` vs `jmp_target >= loop->start_idx && jmp_target <= loop->end_idx`); unsigned `TOK_UGE`/`TOK_UGT`/`TOK_ULT`/`TOK_ULE` are omitted from the bottom-tested switch (411-420), conservatively returning 0; caller `try_eliminate_loop_symbolic` (`loop_eliminate.c:66-96`) rejects loops with any internal `JUMPIF`.
3. `loop_eliminate.c:46` checks `tcc_ir_barrel_shift_at`; NOTHING in `try_eliminate_loop_symbolic` checks that `limit_op` is not another IV in `ivs[]` (`n -= 1` in body), though `const_prop` folded our literal-init test `p16`.

**Tried.**  `out/p16_trip_count_edge.c` (`hit` in `try_eliminate_loop_symbolic` on `test_sym_param(4, 0)` due to open report `loop-elim-symbolic-drops-skip-path.md`, `find_loop_exit_condition_op` returned the right condition/target), `out/p15_collect_body_special_ops.c` (`same`, 46/57 lines), `out/p22_insert_realloc_and_switch.c` (`same`).

**Open.**  None.
