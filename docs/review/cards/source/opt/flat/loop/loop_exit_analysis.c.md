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

## `signed_to_unsigned_cond`

- hash: fab8ab7160
- status: draft
- report: ivsr-register-limit-early-exit.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Maps a signed relational token (LT, GE, LE, GT) to its unsigned twin (ULT, UGE, ULE, UGT), passes EQ, NE and the unsigned tokens through, and returns -1 for anything else.

**Needs.**

1. Each literal equals the token value in tcc.h (0x92 ULT, 0x93 UGE, 0x94 EQ, 0x95 NE, 0x96 ULE, 0x97 UGT, 0x9c LT, 0x9d GE, 0x9e LE, 0x9f GT).
2. The pairs are the right twins: LT→ULT, GE→UGE, LE→ULE, GT→UGT (not LE→ULT, and so on).
3. Any other token (for example TOK_ULT-adjacent 0x98..0x9b, 0, a non-condition) gives -1 and not a valid token.
4. The caller may use the unsigned form only where signed and unsigned order agree (IV and limit non-negative); the function itself cannot check that.

**Checked by.**

1. Lines 28-48 against source/include/tcc.h:3567-3578: all ten literals match.
2. Lines 28-35: the four pairs are correct.
3. Line 49-50: `default: return -1`. The callers (iv_strength_reduction.c: lines 915-916, 1056-1057) test `< 0`.
4. NOTHING in this function. The caller tests `iv->init_val < 0` (line 912), but the limit register's sign is not tested there. That is the open report ivsr-register-limit-early-exit.md, whose fault is in the caller.

**Tried.**  Conditions 1-3 checked by reading against tcc.h. Condition 4 has no line here (caller's, open report ivsr-register-limit-early-exit.md). Verifier: out/le1.c (array-sum loops with constant, register, `<=`, `!=`, nonzero-start and negative limits, a short store loop): judge `same`, 12 of 24 lines ran (the LT/GE/LE/GT cases, 24-35); not 36-37 (EQ), 41-50 (the unsigned pass-through and default).

**Open.**  Weak: one program; the EQ, unsigned and default cases never ran. The sign of the limit at the call sites (iv_strength_reduction.c ~912-1130) is the real risk and I did not review it beyond what code.md shows. 0x98 and 0x99 are Nset and Nclear in tcc.h, so -1 is right for them.
