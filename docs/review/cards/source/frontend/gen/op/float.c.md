# source/frontend/gen/op/float.c

## `gen_opif`

- hash: cae825f152
- status: draft
- report: complex-const-mul-folds-with-double-rounding.md, complex-const-div-by-zero-or-inf-folds-to-nan.md, nan-inf-compare-fold-drops-volatile-read.md, const-real-times-complex-folds-to-nan.md, nan-div-zero-folds-to-inf.md, complex-double-division-static-initializer-not-constant.md
- by: Sonnet 5.5 (Claude Code), verified by claude-sonnet-5-5, 2026-12-16
- kind: fact

**Says.**  Folds a float or complex operation on constants (and NaN/infinity comparisons with one constant), otherwise emits the IR float op.

**Needs.**
1. An operand counts as constant only if it is a plain VT_CONST (no symbol, no lvalue).
2. Both operands have the type `bt` says.
3. A complex fold rounds each operation to the element type.
4. A complex product with a real source operand multiplies part by part.
5. A complex division fold matches `__divsc3` for zero and infinite operands.
6. A dropped non-constant operand has no side effect still to be emitted.
7. NaN comparisons: only `!=` is true.
8. The infinity fold applies only to the strict relation that no value satisfies, on the right side.
9. A scalar fold rounds in the operand's precision.
10. Outside constant contexts, arithmetic that the fold must not do is left to run time.
11. A constant `x / 0` gives NaN for x zero or NaN, else a signed infinity.
12. TOK_NEG flips only the sign bit, NaN included.
13. Swapping the operands of `+` and `*` does not change the value.

**Checked by.**
1. float.c:80-81
2. op.c:gen_op (combine_types, gen_cast_s before the call), for scalars and complex `*` `/`
3. NOTHING (complex-const-mul-folds-with-double-rounding.md)
4. NOTHING (const-real-times-complex-folds-to-nan.md)
5. NOTHING (complex-const-div-by-zero-or-inf-folds-to-nan.md)
6. NOTHING (nan-inf-compare-fold-drops-volatile-read.md)
7. float.c:158-160
8. float.c:172, 177
9. float.c:227-265 (scalar only)
10. float.c:251 for `/0`; line 210 sends only a non-finite f1 with a finite f2 to run time, so `1.0 - inf`, `inf - inf`, `0 * inf` fold: NOTHING for FP exceptions
11. float.c:256-260, except a NaN dividend (nan-div-zero-folds-to-inf.md)
12. float.c:268-269 and 318; for a constant signaling NaN: NOTHING (it passes through `long double`)
13. float.c:330; NaN payload order: NOTHING

**Tried.**
- 12: `-__builtin_nansf("")`, `-__builtin_nans("")`: tcc does not link these builtins (undefined symbol), so no constant signaling NaN was made; not filed, not a gen_opif fault.
- 3: `out/cmulround.c` o0, `out/lv_cmul.c`, `out/cmulrt.c`: complex-const-mul-folds-with-double-rounding.md.
- 4: not rerun (const-real-times-complex-folds-to-nan.md is filed).
- 5: `out/cdivzero.c`, `out/cdivinf.c` o0, `out/lv_dz.c`, `out/lv_di.c`; `out/ctl2.c` (run time) matches the hosts: complex-const-div-by-zero-or-inf-folds-to-nan.md. `out/ctl.c`, `out/ctl3.c` unclean (the hosts differ on `*`), no verdict.
- 6, 7, 8: `out/volcmp.c` o0, `out/lv_vol.c`, `out/vol.c`: nan-inf-compare-fold-drops-volatile-read.md.
- 11: not rerun (nan-div-zero-folds-to-inf.md is filed).
- 13: not run.

**Open.**
- Non-finite scalar folds (`inf - inf`, `0 * inf`) are computed on x86, whose default NaN has the sign bit set; NaN sign is unspecified, not filed.
- Complex `*` with infinities has no Annex G recovery, in the fold or in the run-time decomposition; not tested.
- `_Complex double` division is not folded on ARM (op.c moves the constant to a frame slot; complex-double-division-static-initializer-not-constant.md); x86_64 folding of it was not run.
- No program ran (counted runs): the unary-minus operand pick (76), the real-operand reads (93, 98), complex `+` `-` `==` `!=` (102-109, 121-132), the whole scalar constant fold (192-306, including arithmetic, comparisons and TOK_NEG), `gen_negf` (318) and the commutative swap (331).
- Lines 204-205 and 310 (long double other than double) appear unreachable on ARM.

## `gen_negf`

- hash: edbafd3981
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Emits `TCCIR_OP_FNEG` via `tcc_ir_gen_f(tcc_state->ir, 'n')` to flip the IEEE 754 sign bit of a scalar floating operand.

**Needs.**
1. `vtop` is a non-constant scalar floating value (`float`, `double`, or `long double`).

**Checked by.**
1. `float.c`:1116-1119 (`gen_opif`) dispatches `TOK_NEG` only when not folded (`!(c1 && c2)`), and `unary.c`:1402 / `complex.c`:915,953 pass real scalar floating types.

**Tried.**  `out/cplx_parts_cov.c` (soft-float, `same`, 3 of 3 lines ran) and `out/gen_negf_hard.c` (`// float-abi: hard`, `same`, 3 of 3 lines ran): `+0.0`, `-0.0`, `NaN`, and `long double` negations match hosts.

**Open.**  Nothing.
