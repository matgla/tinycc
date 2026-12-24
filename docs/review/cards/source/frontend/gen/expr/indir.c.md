# source/frontend/gen/expr/indir.c

## `indir`

- hash: 944f3f1e41
- status: draft
- report: paren-address-of-const-element-loses-offset.md, const-fold-of-big-endian-array-element-not-swapped.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Turns the pointer (or function) on vtop into the object it points to, loading the pointer first if it is an
lvalue; under nocode_wanted it replaces a read of a const static scalar with its initializer bytes.

**Needs.**
1. vtop is a pointer, or a function (left alone).
2. A pointer held in an lvalue is loaded once, with its volatile and byte order honoured.
3. The result is an lvalue unless it is an array or function, and no longer marked VT_PARAM.
4. Fold: no caller needs the lvalue (`&`, also through parentheses; dead code that needs an object).
5. Fold: the object never changes (const, not volatile).
6. Fold: the initializer is this definition's final one (not weak or otherwise replaceable).
7. Fold: no relocation or pending value overlaps the bytes.
8. Fold: the bytes are in native order.
9. Fold: the width and signedness of the access are applied; the read is inside the section.

**Checked by.**
1. 39-44
2. 54-55, 61-74
3. 78-96
4. 107 (indir_keep_lvalue) covers only a direct `&` operand: broken, see report. Dead code: NOTHING
5. 108 (sym_is_const_object)
6. 109, 116 exclude tentative, undefined and common; weak: NOTHING
7. 109, 124-136; label differences: open report label-diff-static-const-read-folds-to-zero.md
8. NOTHING (see report)
9. 121, 136-150

**Tried.**
- 4, dead code: not run.
- 6, weak: not run; an override needs a second translation unit, which the judge does not take.
- 5, 7, 9: out/char.c, out/weak.c (pointer tables), out/vol.c (long long, struct, 2-D, _Generic under &): same.
- 8, scalar big-endian member passed to an inline function: out/ssoarg.c: same.

**Open.**
- Weak const objects (6) look foldable by reading the code; unconfirmed.
- Line 129 assumes 4-byte relocations; 8-byte ones on x86_64 were not tested.
- Lines 41-43, 47-48 (yasc unchecked), 59, 94 (bounds check) and 77 (ubsan) did not run.

## `sym_is_const_object`

- hash: 528119624f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  1 if the symbol's type is const, or is an array whose element type is const.

**Needs.**  1. A yes means the object can never change (const-qualified, so no legal writer).
2. A "no" is always safe.

**Checked by.**  1. indir.c:32-34 test VT_CONSTANT. The caller adds volatile, tentative and possibly_written, and requires a defined, non-relocated ELF slot (indir.c:107-130).
2. Predicate only: a false answer just skips the fold.

**Tried.**  none needed: trivial predicate. t2.c and t6.c fold `*&k`, an extern const defined later, and a tentative const. They agree at every level.

**Open.**  Nested arrays (`const int m[2][2]`) may report no (safe). Line 34 ran in t1 (a non-const symbol, answered no); its yes for an array of const never leads to a fold because the caller rejects VT_ARRAY at indir.c:109 (verifier correction: the draft said line 34 never ran).

## `expr_type`

- hash: 7e5afdee69
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses an expression with code and evaluation suppressed, stores its type in *type and pops it.

**Needs.**  1. nocode_wanted and unevaluated_operand are balanced.
2. Nothing is emitted or has an effect (no call, no store, no VLA evaluation).
3. vtop holds exactly one value when expr_fn returns.

**Checked by.**  1. Straight-line ++/-- on lines 272-278 (error exits abort compilation).
2. nocode_wanted at line 272. Whether a VLA type is evaluated is up to the callee.
3. expr_fn is always expr_eq or gexpr, which push one value.

**Tried.**  t3.c: typeof(x++), typeof(f()), typeof(a&&b), typeof(a?f():b), typeof(x=9), typeof(arr[x++]), __builtin_classify_type(x++) and types_compatible_p(typeof(a&&f()),int). Side-effect counts agree at every level.

**Open.**  Error longjmp paths do not restore unevaluated_operand, but compilation aborts there.

## `parse_expr_type`

- hash: 7d2621b0f9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses `(type)` or `(expr)` and returns the type; an expression goes through expr_type.

**Needs.**  none beyond the types

**Checked by.**  parse_btype and type_decl in the callers.

**Tried.**  none needed: trivial wrapper.

**Open.**  nothing

## `parse_type`

- hash: 3b7e4ddfd3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Parses a type name, rejects `auto`, and returns it with abstract declarator applied.

**Needs.**  none beyond the types

**Checked by.**  parse_btype and type_decl in the callers.

**Tried.**  none needed: trivial wrapper.

**Open.**  nothing

## `parse_builtin_params`

- hash: 690794ea84
- status: draft
- report: alloca-pending-compare-not-materialized.md, builtin-expect-arguments-not-converted-to-long.md, copysignl-integer-operand-passed-unconverted.md, creal-cimag-conj-builtin-argument-not-converted.md, float16-operand-to-fp-classify-builtins-not-converted.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Deciding: parses parenthesized builtin argument lists under optional `nocode_wanted` suppression, converting each `'e'` argument with array/function decay or each typed spec with `gen_assign_cast`.

**Needs.**
1. `'e'` must decay array and function arguments to pointers while preserving the runtime address (for fixed arrays, struct array members, and VLAs).
2. `nc != 0` must restore `nocode_wanted` after `skip(')')`.
3. Typed specs (`V`, `v`, `S`, `s`, `i`, `l`) must construct the exact parameter `CType` and run `gen_assign_cast`.
4. Pending comparisons (`VT_CMP`/`VT_JMP`) and parameter conversions must be handled by the builtin callers or typed specs.

**Checked by.**
1. Line 340 (`convert_parameter_type(&vtop->type)`): fixed arrays (`VT_LOCAL` without `VT_LVAL`) and VLAs (`VT_LOCAL | VT_LVAL` slot holding pointer) remain valid addresses after stripping `VT_ARRAY`/`VT_VLA`.
2. Lines 318-319, 366-367.
3. Lines 334-363 (`V`/`v`/`S`/`s`/`i` have no callers; `l` is used by `__builtin_alloca`).
4. NOTHING for `'e'` callers that assume a materialized value or converted argument (covered by open reports in `primary.c`, `fp.c`, `fp2.c`).

**Tried.**  `out/pbp_vla2.c`, `out/pbp_cov2.c` both `same` (28 of 46 lines ran; lines 342-356, 360-361 are uncalled specs `V`/`v`/`S`/`s`/`i`; line 322 `*args == 0` is `huge_val`/`nan` path).

**Open.**  none beyond the open reports listed above.

## `gfunc_param_typed`

- hash: 8d23037ca3
- status: draft
- report: chk-builtin-fixed-args-not-converted-to-parameter-types.md, chk-builtin-variadic-args-no-default-promotion.md, reverse-funcargs-complex-const-arg.md
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Deciding: validates `-Wnonnull`, poisons `&g` passed to non-const pointer parameters, applies default argument promotions and VLA-struct pointer decay for unprototyped/variadic arguments, and converts fixed arguments (including `transparent_union`).

**Needs.**
1. `-Wnonnull` warns iff `arg->a.nonnull` and the argument is a null pointer constant at 1-based `argn`.
2. Any `&g` passed where the callee can write `g` (non-const pointer param, alias symbol, or variadic/unprototyped call) must mark `g->a.possibly_written = 1`.
3. Unprototyped/variadic calls must pass VLA structs by pointer, promote `float` (non-complex) to `double`, promote bitfields to `int`/`unsigned` (or `long long`), and resolve delayed `char`/`short` casts.
4. Prototyped calls must strip top-level `VT_CONSTANT` on `type`, handle `transparent_union` without corrupting other declarations of the union tag or ABI class, and reset `yasc_argument*`/`fe_arg_*` around `gen_assign_cast`.

**Checked by.**
1. Lines 171-177 (`argn`, `arg->a.nonnull`, `is_null_pointer(vtop)`).
2. Lines 181-187 check non-const pointer `arg`; NOTHING for variadic/unprototyped `arg == NULL` (only affects `const` objects with UB writes) or `alias-symbol` (known class).
3. Lines 190-232 (`struct_has_vla_member`, `VT_FLOAT && !VT_COMPLEX`, `VT_BITFIELD`, `force_charshort_cast`).
4. Lines 241-265; NOTHING at line 242 (`type.ref->a.transparent_union = 1` mutates the shared union tag `Sym` when `transparent_union` is on a parameter, and line 250 leaves `vtop->type` as `member_type` rather than the union's ABI type).

**Tried.**  `out/gfp_cov.c`, `out/gfp_va_more.c`, `out/gfp_vla_va.c`, `out/gfp_diag.c` all `same` (line 236 `too many arguments` is a compile error; line 186 `possibly_written` requires a non-const ptr to a `static const` object).

**Open.**  `transparent_union` with a `float` member under `-mfloat-abi=hard` (`out/gfp_tu_hard.c` was `unclean` because x86_64 host clang and gcc disagree on `transparent_union` containing `float`).
