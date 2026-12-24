# source/frontend/gen/op/fold_math.c

## `find_local_scalar_sym_by_offset`

- hash: f84e4ce110
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the innermost live non-struct, non-array local Sym whose frame offset equals `offset`, else NULL.

**Needs.**
1. The offset names that scalar's whole slot (the SValue is the scalar itself, not a member or element inside another object).
2. No two live scalar syms share an offset (the first in local_stack is taken).

**Checked by.**
1. NOTHING in this function: it skips struct/array syms, so a `VT_LOCAL` sv with c = base+field of a struct finds nothing unless a scalar happens to own that slot; slots of live locals are disjoint (gen: local allocation).
2. source/frontend/gen: local slot allocator (slots of live locals do not overlap; dead-scope slots are not in local_stack).

**Tried.**  p1.c (out/): scalar locals in an inner scope next to buffers; 7 of 11 lines ran, no difference at any level. A wrong match could only change an objsize fact, whose consumers merely skip/keep a fortify check, so no valid program shows it.

**Open.**  Inline-expanded callee frames (offsets from another function's frame) were not examined.

## `find_local_scalar_sym_for_svalue`

- hash: d88d0d9733
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Maps a VT_LOCAL SValue to its local Sym: the SValue's own sym if it is a local, else the by-offset lookup.

**Needs.**
1. `sv->sym`, when set, is the object the SValue designates.
2. Otherwise the offset lookup is right (see above).

**Checked by.**
1. NOTHING: a sym attached to an SValue that was offset (`&s + 4`, member) keeps `sym` of the whole object.
2. find_local_scalar_sym_by_offset.

**Tried.**  p1.c: 5 of 6 lines ran; no difference. Same observability limit as above.

**Open.**  Member/pointer-arithmetic SValues with a leftover sym (a struct sym is returned here without the scalar filter) not constructed.

## `objsize_sym_fact_usable`

- hash: c02a8fe24c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether the per-Sym max/strlen fact may be used at this point: const objects, or non-address-taken outside any loop.

**Needs.**
1. No assignment parsed later can execute before the use.
2. The sym is not written through an alias.

**Checked by.**
1. `loop_scope` covers for/while/do. NOTHING for a backward `goto` loop (label before use, assignment after): `loop_scope` is NULL there.
2. `sym->a.addrtaken` (line 66). Const exemption (line 64) assumes no write after initialisation.

**Tried.**  p1.c `f`: backward goto with `n=4` before the label and `n=k` after; judged "same" (valid program, 3 of 4 lines ran). The wrong fact (max 4) only skips a `__memcpy_chk` whose omission matters on an overflow, which is UB; no valid program shows a difference.

**Open.**  Backward-goto gap is real in the code (fact stale on the 2nd trip) but observable only as a missing fortify abort on an overflowing (invalid) program. Const objects with a later write via cast not tried.

## `objsize_vreg_fact_find`

- hash: 414dee1fee
- status: draft
- report: objsize-vreg-facts-survive-ir-free.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Linear lookup of the fact for a vreg in the current IR's table, NULL if none.

**Needs.**
1. Table belongs to `ir` (switch_ir at line 94).

**Checked by.**
1. switch_ir; stale-address hole is the open report.

**Tried.**  none.

**Open.**  nothing.

## `objsize_vreg_fact_record`

- hash: 253a37ff91
- status: draft
- report: objsize-vreg-facts-survive-ir-free.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores (or overwrites) the max/strlen fact of a vreg for the current IR.

**Needs.**
1. The vreg holds exactly that value on every path to later uses (a vreg written once: the `?:` result).
2. Table growth is sound (doubling, from 32).

**Checked by.**
1. cond.c caller records right after the `?:` merge; vregs are single-assignment there. A vreg reused by regalloc/other code is not an issue at parse time.
2. Line 116-120 (tcc_realloc; size is int*sizeof, no overflow in practice).

**Tried.**  p1.c ran 13 of 14 lines (not: the `!ir` return); no difference.

**Open.**  Reuse of a vreg number after `vtop->vr` is later assigned (e.g. `x = c ? 1 : 100; x = ...`) not constructed.

## `objsize_vreg_fact_get_max`

- hash: c2203c3dc8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the recorded max for a vreg if valid.

**Needs.**  The table is current (see switch_ir).

**Checked by.**  find via switch_ir; staleness is the open report.

**Tried.**  p1.c, 5 of 8 lines.

**Open.**  nothing.

## `objsize_vreg_fact_get_strlen`

- hash: 4654d3279e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the recorded string-bytes bound for a vreg if valid.

**Needs.**  The table is current.

**Checked by.**  find via switch_ir.

**Tried.**  p1.c, 5 of 8 lines.

**Open.**  nothing.

## `svalue_get_conservative_max_u64`

- hash: 0f3ec6c96c
- status: draft
- report: objsize-vreg-facts-survive-ir-free.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives an upper bound for an integer SValue: the constant itself, a local's recorded max, or a vreg's `?:` max.

**Needs.**
1. A negative signed constant has no unsigned bound (returns 0).
2. The local's fact holds here (usable check).
3. The vreg fact is for the current IR.
4. The SValue is an rvalue read of the full value: an lvalue constant, or a value narrower/wider than the fact's type, is not mis-bounded.

**Checked by.**
1. Line 169 (signed, non-pointer, negative).
2. objsize_sym_fact_usable (gap: backward goto, see there).
3. NOTHING (open report).
4. Line 163 mask includes VT_LVAL/VT_SYM so only plain constants take the first branch. For the local branch, the fact is keyed on the sym and a `VT_LVAL` sv not tested; a store of a 64-bit value truncated to a narrower sym is bounded by the source's max, which is still an upper bound.

**Tried.**  p1.c: 12 of 16 lines ran, no difference.

**Open.**  A `VT_LOCAL` sv without VT_LVAL (the address `&x`) takes the local branch and returns x's bound as the bound of a pointer; only matters for int_bound's integer-type guard (is_integer_btype in objsize.c:473), not constructed.

## `svalue_get_conservative_string_bytes_u64`

- hash: 6f3482b0e2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives an upper bound of bytes (strlen+1) of a string-valued SValue: constant string, local pointer's fact, or vreg fact.

**Needs.**
1. For a pointer local, every parsed assignment gave a constant string (else fact cleared by update).
2. The pointee is not modified in place after the string was taken (strcpy into a char array local is not a pointer sym).
3. Usable at this point (loop/addrtaken).

**Checked by.**
1. update_local_scalar_max_bound lines 279-289 (clears on unknown source).
2. NOTHING for a `char *p = literal` whose literal is a writable object: literals are const.
3. objsize_sym_fact_usable.

**Tried.**  p1.c: 7 of 12 lines ran.

**Open.**  Bound is a max over assignments, so flow-insensitive: a later-parsed assignment that shortens is fine; a longer one before use in a backward goto is the usable-gap.

## `update_local_scalar_max_bound`

- hash: f011dd6498
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  After a store of src into local dst, widens the dst Sym's recorded max / strlen bound by src's bound, or clears it when src's is unknown.

**Needs.**
1. Every store that can change the local calls this (assign, op-assign, ++/--, initializers, struct-copy, bitfield, inline-asm outputs, address-taken writes).
2. A store with an unknown source invalidates; a known one only widens.
3. The dst SValue designates the whole scalar.
4. An unreached branch/loop trip still counts (max over all parsed stores).

**Checked by.**
1. vstore.c: two call sites (lines ~1743, 1824) only the plain-store paths; compound ops (`x += n`, `x++`) go through gen_op then a vstore, ok. NOTHING for writes through `addrtaken` (excluded by usable) and for asm outputs / `scanf`-style callee writes without `&` (impossible without address-taking).
2. Lines 267-271 clear max; lines 285-289 clear strlen.
3. find_local_scalar_sym_for_svalue.
4. Max accumulates by design (274-276).

**Tried.**  p1.c: 18 of 23 lines ran; no difference. Fortify consumers skip or keep runtime checks, so a missed invalidation is visible only on an overflowing program (UB), which the judge rejects.

**Open.**  Compound assignment `n += 100` where the SValue src of the final vstore is a non-constant vreg: handled by !have_max clearing; not run. Bitfield dst not tried.

## `fold_math_fn`

- hash: 5740442cdb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Table lookup: the library function pointer for index i of the foldable math table (generated from the X-macro).

**Needs.**  none beyond the types.

**Checked by.**  X-macro keeps enum and table in step.

**Tried.**  none; did not run in p1.c. Verifier (claude-opus-5-5): out/v1.c (sqrt, pow, floor, sqrtf, fabs, copysign of constants) ran all 5 lines: same at every level.

**Open.**  nothing.

## `inline_subst_const_arg`

- hash: a575ee803e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Inside an inline expansion, replaces a load of a parameter slot by the recorded constant argument.

**Needs.**
1. The slot is not written between the call-site store and this load (the parameter was not modified in the callee body).
2. vreg and stack_offset match the slot.

**Checked by.**
1. NOTHING in this function; no check that the callee has not assigned to the parameter before the use.
2. Line 446-447.

**Tried.**  Not run: p1.c has no inlining of constants into FP builtins. No program written within budget; marked open. Verifier (claude-opus-5-5): out/v2.c (always_inline float helpers: ab(x,y){x = y; fabsf(x)} called with a constant x and a volatile y, copysignf/isinf/isnan on constant args, cs2 reassigning m = m + s) ran 9 of 10 lines: same, so the reassigned-parameter case keeps the new value.

**Open.**  nothing

## `is_const_for_folding`

- hash: 32d445e630
- status: draft
- report: get-const-double-ignores-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True for a plain numeric constant (no symbol, no lvalue) of float or integer type, after parameter substitution.

**Needs.**
1. The constant is the whole current value (see inline_subst_const_arg).
2. Integer constants of type unsigned are readable by get_const_double.

**Checked by.**
1. NOTHING beyond inline_subst_const_arg.
2. NOTHING: unsigned int / long long pass (known report).

**Tried.**  Known report only. Verifier (claude-opus-5-5): v1.c, v2.c ran 7 of 8 lines: same.

**Open.**  See inline_subst_const_arg.

## `get_const_double`

- hash: b90273c8fd
- status: draft
- report: get-const-double-ignores-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Reads a constant SValue as a double by its basic type.

**Needs.**
1. Unsigned integers are converted unsigned.
2. `char` case: `(char)` is unsigned on ARM; a VT_BYTE with VT_UNSIGNED/signed is read per target `char`.

**Checked by.**
1. NOTHING (open report).
2. NOTHING: VT_BYTE ignores VT_UNSIGNED, so a `signed char` constant -1 is read as `(char)` (255 on ARM) and an `unsigned char`/`signed char` distinction is lost. Same missing condition as the report, not judged.

**Tried.**  Not run (open report covers the type-signedness condition). Verifier (claude-opus-5-5): v1.c ran the double case (copysign/modf folds): same; the integer cases did not run (open report get-const-double-ignores-unsigned covers the unsigned reading).

**Open.**  VT_SHORT likewise (unsigned short 65535 read as -1): same report's missing condition on a path it does not mention; no program judged.

## `get_const_float`

- hash: 71506a20a6
- status: draft
- report: get-const-double-ignores-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the constant in an SValue as a float, converting by its basic type; 0.0f for any type not listed.

**Needs.**
1. An unsigned integer operand (VT_UNSIGNED) is converted as unsigned, at every width.
2. VT_BOOL is converted as the integer 0/1, not 0.0f.
3. VT_BYTE is converted by the operand's own signedness, not the host's `char`.
4. VT_FLOAT/DOUBLE/LDOUBLE narrowing matches the target's rounding.
5. Pointer/enum/other types never reach it with a meaningful value.

**Checked by.**
1. NOTHING (lines 511-518 ignore VT_UNSIGNED)
2. NOTHING (line 519 default)
3. NOTHING (line 516 plain `(char)`)
4. 506-510 plain C casts (host rounding)
5. NOTHING

**Tried.**
1. out/a1.c, a3.c: copysignf/modff with 4000000000u, (unsigned char)200, (unsigned short)60000, 18e18ull: all wrong at -O0 (o0). Verifier: the same defect as get-const-double-ignores-unsigned.md, whose second way already names get_const_float and copysignf with an unsigned constant; get-const-float-ignores-unsigned.md is a duplicate (adds the modff caller fp.c:952).
2. out/a1.c copysignf(1.5f,(_Bool)1): right (likely converted before folding); not proven wrong.
3. covered by the unsigned char 200 -> -56 result in a1.c.
5. not tried.

**Open.**  a2.c (fminf/fmaxf/fabsf/sqrtf with unsigned args) never reached the integer cases (5 of 19 lines): those calls convert args to float first, so the float-math fold path is not shown to be affected. VT_BOOL, VT_LDOUBLE and the float-to-double path not probed.

## `try_fold_complex_call`

- hash: 90015a6aff
- status: draft
- report: complex-real-operand-add-loses-negative-zero-imag.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Folds conj/creal/cimag (f, plain, l, and __builtin_ forms) of a constant argument into a constant on the vstack.

**Needs.**
1. nb_args == 1 and the name selects the right element type.
2. The argument is a plain constant (no lvalue, no symbol).
3. The constant has the complex layout of the selected type (float: two floats in c.i; double: two doubles at 0 and 8), i.e. the caller already converted it to the prototype's parameter type.
4. Result type: conj keeps the complex type, creal/cimag give the real type; the long double spelling is normalised.
5. Signs of zero/NaN survive (negation, long double -> double narrowing).

**Checked by.**
1. 633, 645-691.
2. 695.
3. NOTHING in this function; relies on gfunc_param_typed (call.c ~2203) converting the saved vtop before it is saved.
4. 717, 727, 739, 748, 755-756.
5. 715 and 738 negate the value (not 0-x).

**Tried.**
- 3: creal/cimag/conj with int, float, double, long double and complex args of other element types (out/a1.c, a2.c, a3.c): same as hosts.
- 5: conj of +0 imag, NaN real (a3.c): same.

**Open.**
Weak: only 46-51 of 59 lines ran; the float conj branch (715-717, 738-739 ldouble conj) and the *l variants of conj/creal were light. Found one o0 difference nearby but outside this function (a3 line 1, a4): real-minus-complex-imag-sign-lost.md, a duplicate of docs/bugs/complex-real-operand-add-loses-negative-zero-imag.md. Folding without prototypes (no <complex.h>, implicit declaration) not tried; __builtin_ forms not tried.

## `try_fold_math_call`

- hash: 9c1eddff7c
- status: draft
- report: math-fold-ignores-callee-signature.md, get-const-double-ignores-unsigned.md, fnptr-named-like-libc-rewritten.md, folded-call-drops-argument-side-effects.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Constant-folds a call whose name matches `foldable_math_funcs` when `nb_args` matches and all arguments are non-symbolic constants yielding a finite result.

**Needs.**
1. The callee is a direct call to the library math function (not a function pointer, user-defined TU function, or incompatible signature).
2. Argument count matches `fmf->num_args`.
3. Every argument is a non-symbolic `VT_CONST` and converts to `double`/`float` respecting `VT_UNSIGNED`.
4. Rolling back IR after folding preserves side effects inside argument expressions.
5. Result is finite (`ieee_finite`) and pushed with `FOLD_TYPE_DOUBLE`/`FLOAT`.

**Checked by.**
1. NOTHING (`call.c`:1864-1885 only checks `!VT_STATIC` and `!NO_BUILTIN_ALL`; `fold_math.c`:533-549 checks only `func_name`).
2. `fold_math.c`:553 checks `nb_args != fmf->num_args`.
3. `fold_math.c`:557-561 (`is_const_for_folding`), but `get_const_double`/`get_const_float` (475-522) ignore `VT_UNSIGNED`.
4. NOTHING (`call.c`:2519 truncates `next_instruction_index = ir_idx_before_args`).
5. `fold_math.c`:620-622 checks `ieee_finite(res_d)`.

**Tried.**  `out/fold_math_cov.c` (`same`, 43 of 49 lines ran; remaining lines 554, 576-577, 587-588, 617 are arg-count mismatch and unreachable `else` branches). `out/fold_bad_sig.c` (`o0`, new bug `math-fold-ignores-callee-signature.md`: `int sin(int)` folded to `double sin(double)`). `out/fold_fp_ptr.c` (`o0`, `fnptr-named-like-libc-rewritten.md`) and `out/fold_side_eff.c` (`o0`, `folded-call-drops-argument-side-effects.md`).

**Open.**  Nothing.
