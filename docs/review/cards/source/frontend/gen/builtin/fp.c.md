# source/frontend/gen/builtin/fp.c

## `unary_builtin_fp`

- hash: af3505255d
- status: draft
- report: isinff-fold-double-not-narrowed.md, islessgreater-integer-operand-not-converted.md, get-const-double-ignores-unsigned.md, float16-operand-to-fp-classify-builtins-not-converted.md, isnanl-isinfl-integer-argument-not-converted.md, copysign-float-magnitude-returns-float.md, islessgreater-static-initializer-crashes.md, builtin-nan-requires-single-string-literal.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: fact

**Says.**  Parses the FP builtins signbit, isinf, copysign, isnan, inf, nan, huge_val and the is* comparisons and leaves their result on vtop, as a constant or as emitted code.

**Needs.**
1. Each operand is converted to the builtin's parameter or common real type, whatever its own type, on both the constant and the runtime path.
2. The result type is the one the builtin declares.
3. Constant operands give the run-time answer and emit no code (usable in static initializers).
4. A constant substituted for an inlined parameter is still the parameter's value.
5. Constant extraction reads the union member the constant was stored in.
6. NaN operands make every ordered comparison false, and signed zero and NaN sign are kept by signbit and copysign.
7. A valid argument form is accepted (nan strings).
8. Operands of islessgreater are evaluated once, although they are used by two calls.
9. The signbit temp is not reused while its value is still to be read.

**Checked by.**
1. fp.c:296-312, 435-448, 581-587, 494-519, 801-816, 880-896, only for float/double. NOTHING for _Float16 and integers (reports).
2. copysign: NOTHING (fp.c:461 takes the argument's type). Others: fp.c:418, 567, 773, 450, 589.
3. fp.c:232, 359, 463, 538, 763; isless family: gen_op (fp.c:862). islessgreater: NOTHING (report). isinff narrowing: NOTHING (known report).
4. call.c: inline_body_writes_ident test before recording inline_const_args (incomplete: see Open).
5. ARM: VT_LDOUBLE_T is (VT_DOUBLE | VT_LONG) per tcc.h:3239, so c.d is what was stored. x86_64 long double: NOTHING at fp.c:761-770 (reads c.d), see Open.
6. gen_op and the __aeabi_*cmpun calls (fp.c:819, 903); fp.c:237-256.
7. NOTHING (fp.c:653, report).
8. fp.c:899-908 reuses the SValues; no re-parse, but a volatile or memory lvalue is read twice (see Open).
9. get_temp_local_var (not reviewed); the '&' at fp.c:343 reads the temp before the next builtin stores.

**Tried.**
- 1: out/j.c, out/n.c (_Float16): o0, float16-operand-to-fp-classify-builtins-not-converted.md. out/d.c (integers): o0, isnanl-isinfl-integer-argument-not-converted.md.
- 2: out/c.c: o0, copysign-float-magnitude-returns-float.md.
- 3: out/g.c, out/m.c (file scope: crash), out/l.c (local static: refused): error, islessgreater-static-initializer-crashes.md.
- 7: out/f.c, out/o.c: error, builtin-nan-requires-single-string-literal.md.
- 1, 2, 3, 5, 6: out/p.c, out/q.c (added at verification): every builtin with float, double, long double and mixed operands, constant and
  runtime: same (p.c ran 273 of the 314 lines).
- isunordered of long double constants (nanl, (long double)nan): same on ARM (hardly covered the function).
- signbit of constant negative NaN, -0.0L, copysign(nan, -1): same.
- isless family and islessgreater with runtime NaN, compare results mixed with x > y, signbit, isnan: same (123 of 314 lines).
- isless / isgreater / isunordered in static initializers: same.
- Inlined constants: float parameter given 1e300 / int, double given int / unsigned, then isinf, signbit, isunordered, isnan, copysignf: same.
- nan/nanf payloads, huge_val, infl (out/k.c): judged o0, not a bug: the one difference, nanl("017") cast to double, is the host's 80-bit long double.
- isinf(-inf) (out/e.c): unclean, constant and runtime give -1 or 1 and the hosts disagree; only "nonzero" is portable.

**Open.**
- No counted program ran 260, 403-407, 638, 665, 701, 746 (the VT_LDOUBLE arms: on ARM long double is VT_DOUBLE | VT_LONG) and 445-447, 513-515.
- x86_64-tcc was not run: isunordered of constant long doubles reads c.d of an x87 constant (fp.c:769-770), which looks wrong from the code but is unconfirmed. TYPE_IS_X87_LDOUBLE paths were not judged.
- islessgreater reads a volatile operand twice (same family as abs-builtin-volatile-operand-read-twice.md); no observable program.
- inline_const_args after a parenthesised write `(x) = v` (inline-body-writes-ident-misses-parenthesised-write.md, reported for asm only) would also feed these folds; not run.
- gen_cast, get_temp_local_var and gen_builtin_libcall's handling of pending compares were not reviewed in depth.

## `unary_builtin_alloca`

- hash: aa35f013fa
- status: draft
- report: alloca-pending-compare-not-materialized.md, builtin-apply-drops-stack-args.md, builtin-return-only-int-register.md, inline-alloca-body-in-caller-frame.md, apply-args-hard-float-vfp-args-not-saved.md, builtin-return-in-inlined-body-returns-from-caller.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-15
- kind: rewrites+reports

**Says.**  Parses `alloca`/`__builtin_alloca`, `__builtin_apply_args`, `__builtin_apply`, `__builtin_return`; emits VLA_ALLOC + SP save (alloca) or the BUILTIN_APPLY IR and pushes a void* (return: a return of the block's value).

**Needs.**
1. The size is converted to size_t and materialized as a value (not a raw compare/float); the result is a `void *` in every context, file scope included.
2. The block lives until the function returns; SP restores must not free it.
3. An inlined copy of a body with alloca releases it at the end of the inlined body (or such a body is not inlined), on every inline route.
4. The frame pointer is forced and the stack protector is told.
5. The result slot is distinct from every other local.
6. `__builtin_apply` forwards the stack args per `size` and keeps all result registers.
7. `__builtin_apply_args` block is saved before the argument registers (r0-r3, and s0-s15 under hard float) are clobbered and has room (20 bytes).
8. `__builtin_return` returns from the function that contains it, also when that function is expanded inline.

**Checked by.**
1. fp.c:53 ("l" conversion) — but compare operands are not, and without `tcc_state->ir` (file scope) the size stays on vtop as the result (fp.c:54 skips the push; open report alloca-pending-compare-not-materialized.md)
2. NOTHING (vla-scope-exit-frees-alloca is open)
3. NOTHING (inline-alloca-body-in-caller-frame.md; the always_inline route `call.c:2584-2598` is its second way)
4. fp.c:47-48, 56
5. fp.c:79
6. NOTHING (open reports builtin-apply-drops-stack-args, builtin-return-only-int-register)
7. fp.c:113-115 for r0-r3; NOTHING for VFP registers (apply-args-hard-float-vfp-args-not-saved.md)
8. NOTHING: the inline gates test `inline_body_has_apply_args` (inline/analysis.c:229-250), which does not look for `__builtin_return`

**Tried.**
- al_st.c, al_in.c (static / inline callee in a loop): hit -O2/-Os, known inline-alloca-body-in-caller-frame.md; al_ai.c, alloca_inl.c (always_inline): hit -O1/-O2/-Os, second way of the same report (alloca-in-inlined-callee-never-released.md)
- ret_inl2.c (`__builtin_return` inside a static inline callee): hit -O2/-Os, the caller returns: new report builtin-return-in-inlined-body-returns-from-caller.md
- hf_apply.c (hard float apply_args after a float call): o0, known apply-args-hard-float-vfp-args-not-saved.md
- gen_file.c (file-scope `_Generic(__builtin_alloca(4), ...)`): o0 (2 vs 1), known alloca-pending-compare-not-materialized.md (its file-scope part)
- ret_mid.c, two_args.c, slot_reuse.c, glob_apply.c, ret_inl.c: same (67 of 99 lines)
- args_mix.c, file_apply.c: rejected (clang has no `alloca` declaration / `__builtin_apply_args`): prove nothing

**Open.**  No program ran: the `-b` path (fp.c:60-75) and objsize_alloca_result's effect, `-Walloca` (49-50), the stack protector note (47-48). Carried over from the 12-08 card: `apply_args` in variadic or struct-returning functions, `__builtin_return` with cleanups, struct results through apply, `goto` out of VLA scopes after alloca.

