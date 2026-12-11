# source/frontend/gen/op/float.c

## `gen_opif`

- hash: cae825f152
- status: draft
- report: nan-div-zero-folds-to-inf.md, const-real-times-complex-folds-to-nan.md, complex-mul-no-infinity-recovery.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Folds a floating operation or comparison on the top one or two stack values into a constant when it can, and otherwise emits it to the IR.

**Needs.**
1. An operand taken as a constant has no register, lvalue or symbol.
2. Both operands have the type `bt` (and complexness) that is used to read and write them.
3. The value is read from the CValue member that matches the target type.
4. A fold rounds as the target does (float in float, double and long double in double).
5. A comparison decided by one NaN or infinity constant is false/true for every value of the other operand.
6. An operand dropped by such a fold has no effect left to perform (volatile read).
7. A constant division by zero gives NaN for a zero or NaN dividend, else a signed infinity.
8. Outside constant contexts, operations that raise FP exceptions are left to run time.
9. A complex fold gives what the same operation gives at run time, including mixed real/complex.
10. Complex special values follow Annex G.
11. Swapping operands is done only for commutative operations.
12. TOK_NEG flips the sign only.

**Checked by.**
1. float.c:80-81
2. op.c: gen_op (gen_cast_s, lines 1336-1338)
3. float.c:151-156, 192-206 (long double is VT_DOUBLE|VT_LONG on ARM)
4. float.c:227-228, 232-233, 237-238, 264-265
5. float.c:158, 167-179
6. NOTHING
7. float.c:256 tests only zero: NaN dividend fails (report)
8. float.c:251 for `/0`; line 210 sends only (non-finite f1, finite f2) to run time, so `1.0 - inf` or `inf - inf` fold: NOTHING for exceptions
9. NOTHING (report)
10. NOTHING (report)
11. float.c:330
12. float.c:269, 318 (gen_negf)

**Tried.**
- 6: `volatile double v; v < NAN` and `v > INFINITY` at -O1 compile to `return 0` with no load (out/vol.c, objdump). The judge cannot observe it, so no report.
- 8: not run; FP exception flags were not tested.
- 2, 4, 5: out/nancmp.c same (56 of 158 lines); out/ldfold2.c differs from hosts only because host long double is wider (not a bug).
- 7: out/nan0.c o0; signed `x / 0.0` forms in out/cplxdiv2.c same.
- 9: out/cplxloc.c o0; out/cplxdiv2.c (float complex `/`, `-`, `==`, `!=`) same.
- 10: out/cplxinf.c o0.

**Open.**
- Static initializer with `_Complex double` division is rejected ("initializer element is not constant", out/cplxdiv0.c): gen_op spills the constants to the frame before gen_opif. Valid code, outside this function; judge verdict "error", so no report.
- Related bug outside this function: real-minus-complex-loses-negative-zero.md.
- Complex division by zero or with infinities in the fold (lines 116-118) has no Annex G handling; only reachable with float elements, not run.
- Lines 204-205 and 310 appear unreachable on ARM.
