# source/frontend/gen/builtin/fp.c

## `unary_builtin_fp`

- hash: af3505255d
- status: draft
- report: copysign-fold-unsigned-read-as-signed.md, isinff-fold-double-not-narrowed.md, islessgreater-integer-operand-not-converted.md, get-const-double-ignores-unsigned.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Parses an FP classification, sign, constant or comparison builtin and pushes its folded constant or the code computing it.

**Needs.**
1. A folded operand is first converted to the builtin's parameter type (`f` variants).
2. An integer operand of a folded copysign is converted with its signedness.
3. Operands of islessgreater reach the AEABI helpers converted to the common FP type, integers included.
4. A value substituted for an inlined parameter is still the parameter's value (not reassigned or aliased).
5. Constants are read from the CValue member that matches their type (long double).
6. signbit tests the sign bit for -0.0 and NaN, on constant and runtime paths.
7. islessgreater may use each operand twice without repeating side effects.
8. A volatile operand of islessgreater is read once.
9. The signbit temporary is not reused while its value is still needed.
10. A runtime libcall gets arguments of the helper's parameter type.

**Checked by.**
1. NOTHING for isinff (358-389): see report. signbitf and isnanf are unaffected, as narrowing keeps sign and NaN.
2. NOTHING (463-478; fold_math.c: get_const_double, get_const_float): see report.
3. NOTHING (876-895 converts only VT_FLOAT, and only when the other side is double). WRONG: islessgreater-integer-operand-not-converted.md.
4. NOTHING seen in this function; relies on the inliner (fold_math.c: inline_subst_const_arg).
5. On ARM long double has bt VT_DOUBLE (lines 260, 701 never ran). 561 checks; 769-770 read c.d for VT_LDOUBLE.
6. 245, 255, 336-343.
7. 899-908 reuse the evaluated SValues.
8. NOTHING (899-908 load the saved lvalue twice).
9. 316, with gen_op at 343 consuming the lvalue at once.
10. 435-448, 494-519, 581-587, 801-817. islessgreater: NOTHING (item 3).

**Tried.**
- 3: `out/lg.c`: `islessgreater(1.0f, 1)`, `(1.0, 1)`, `(2, 2.0)` with parameters give 1, want 0, at -O0 as well (judge: o0). Report islessgreater-integer-operand-not-converted.md.
- 4: `out/mod.c`: parameter negated, written through a pointer, incremented, reassigned in always_inline functions: same.
- 8: `out/q.c`: volatile operand, output only: same. The number of reads is not observable there, and the code was not inspected.
- signbit, islessgreater with volatile, const, `*p++` and expression operands (`out/q.c`): same.
- constant long double NaN and -0.0 (`out/ld2.c`): same.
- `out/ai.c` / `out/k.c`: copysign of an unsigned constant, hit / o0: copysign-fold-unsigned-read-as-signed.md. `out/ai2.c` / `out/k2.c`: isinff of a double constant, hit / o0: isinff-fold-double-not-narrowed.md.

**Open.**
- islessgreater with an integer operand is wrong at every level: islessgreater-integer-operand-not-converted.md (written at verification).
- The folded signbit gives 1 and the runtime one 0x80000000; folded isinf(-inf) gives -1 and the libcall 1. Only "nonzero" is portable, so not pursued.
- x87 long double branches (280-286, 429-430, 590) were not run.

## `unary_builtin_alloca`

- hash: fa072af908
- status: draft
- report: alloca-size-not-converted.md, vla-scope-exit-frees-alloca.md, builtin-return-only-int-register.md, builtin-apply-drops-stack-args.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites+reports

**Says.**  Parses `alloca`/`__builtin_alloca`, `__builtin_apply_args`, `__builtin_apply`, `__builtin_return`, emits their IR and pushes the result.

**Needs.**
1. The alloca size is converted to size_t.
2. A size in a delayed form (compare, `&&`, narrowing cast, bit-field) is materialised before `VLA_ALLOC` reads it.
3. The block lives until return, or until an older VLA's scope ends; a nested VLA's exit keeps it.
4. The block is 8-byte aligned and survives later calls, including one that takes it as a stack argument.
5. A body with alloca is not expanded into a caller.
6. The frame has a frame pointer.
7. `__builtin_apply` forwards all arguments, stack ones included.
8. The whole result (r0, r1) is saved and returned by the function's return type.
9. `__builtin_return` leaves the function correctly (cleanups, inline expansion).
10. `__builtin_apply_args` saves the incoming registers before they are clobbered.

**Checked by.**
1. NOTHING (fp.c:51) — report.
2. NOTHING visible in this function (only the -b path calls `gv`, fp.c:64).
3. NOTHING — report.
4. fp.c:56-79 (alignment 8 passed at fp.c:73); stack-argument case not guarded here.
5. NOTHING on most inline paths — known report inline-alloca-body-in-caller-frame.md.
6. fp.c:54, fp.c:104.
7. NOTHING (fp.c:142) — report.
8. NOTHING (fp.c:148, 198) — report.
9. NOTHING for cleanups and inline expansion.
10. fp.c:103 sets the flag; the backend was not read.

**Tried.**
- 2: a1.c (bit-field, `(unsigned char)x`, `a>b`, `a&&b` sizes): same.
- 4: a4.c (alloca as a call argument beside stack args, VLA loop): same; alignment not tested directly.
- 5: a4.c (static inline alloca in a loop): same; not new, see report.
- 9: not run.

**Open.**  `-b` path (fp.c:61-69, 84), `-Walloca`, stack protector, `apply_args` in variadic or struct-returning functions, `__builtin_return` with cleanups, struct and float results through apply, `goto` out of VLA scopes after alloca. clang lacks `__builtin_apply`, so b1-b3 give the hosts a direct call under `#ifdef __clang__`.
