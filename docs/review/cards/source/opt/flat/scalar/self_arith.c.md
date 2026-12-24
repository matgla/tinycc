# source/opt/flat/scalar/self_arith.c

## `self_arith`

- hash: cfb0b48fe7
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Rewrites an integer DIV/UDIV/IMOD/UMOD whose two operands are the same value (same register, or two lval reads of the same global sym+addend) into an ASSIGN of the constant 1 (div) or 0 (mod).

**Needs.**
1. The function is reachable from the compiler pipeline (otherwise nothing below can matter).
2. Register case: both operands are one vreg read at this quad, so the same value; and operand widths/signedness match.
3. Register case: operands are plain registers (no lval deref, symref, immediate), so no volatile or memory read is dropped.
4. Sym case: both are lval reads of the same object, with the same access width, offset and type, not volatile.
5. Sym case: the read is not of a float type (irrelevant for integer ops).
6. The divisor is non-zero (x/x with x==0 is UB, so 1/0 is a valid result).
7. The result constant has the dest's width (btype of dest).
8. src2 is cleared before the op changes, so the quad stays well-formed.

**Checked by.**
1. NOTHING in the pipeline: tcc_ir_opt_self_arith_fold(_ex) has no caller in source/ (grep); pipeline_table.c only includes the header; the IR dump at -O1 shows no self_arith pass; docs/plans/opt_pass_merge_and_loop_reduction.md says it was removed in A4. Only tests/unit (test_opt_constprop.c, test_metamorphic.c) call it. ssa:fold does the x/x fold in the real pipeline.
2. line 34 (vreg equality only; no width/sign check, but the vreg carries one type).
3. lines 35-36.
4. line 45 compares sym and addend only; NOTHING for access width/offset/btype of the operands. line 50 checks volatile on the sym's type, not on the access.
5. lines 50-51.
6. NOTHING needed: UB for zero.
7. lines 38, 55 (irop_get_btype(dest)).
8. lines 37, 54.

**Tried.**
- a1.c, a2.c (global int/short/unsigned/struct/array/static long long x/x, x%x, mixed-width reads through char*/short* casts of the same global, register params with casts): judge says "missed", 0 of 22 lines ran at every level, matching the dead-code finding.
- a3.c (sequenced-modification variants of g/g): rejected by UBSan/clang as unsequenced, not retried; the pass never runs anyway.
- out/b1.c: dump at -O1 shows g/g folded by ssa:fold after load CSE, never by self_arith.
- Condition 4 (width mismatch) was NOT judged as a hit: no program can reach the code.

**Open.**
- Dead in the compiler: if it is ever re-added to the pipeline, condition 4 (width/offset of the two reads, volatile on the access rather than the sym) needs a test, and a PARAM/vreg of different type sharing a number should be checked. Whole function reviewed (lines 21-56).
