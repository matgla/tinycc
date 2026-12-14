# source/frontend/gen/inline/const_eval.c

## `try_inline_const_eval`

- hash: 4094d27f3f
- status: draft
- report: inline-eval-local-init-not-converted.md
- by: claude-sonnet-5-5, 2026-12-03
- kind: reports

**Says.**  For a call of a small pure inline/auto-inline function with all-constant integer/pointer args, replays the saved body `{ locals; if(false) ...; return expr; }` speculatively under nocode_wanted and, if the result is a plain constant, pushes it instead of the call.

**Needs.**
1. Every arg is a plain constant (VT_CONST, no lvalue); a VT_SYM arg only for a pointer param.
2. Param values are converted to the param type (narrow, signedness) before use.
3. Body has no side effects, calls, or FP; caller-scope names cannot leak in.
4. Reads of globals fold only if the object can never change.
5. Each local's initializer is converted to the local's declared type.
6. Skipped `if (false) stmt` really is dead and skipping the tokens is syntactically right; a taken or else path bails.
7. Result is converted to the return type, constant, and not symbol-tagged.
8. Compiler state (vtop, tok, scope, error handler, overlay, pack) is restored on every exit incl. error longjmp.
9. Params beyond the 8-entry overlay keep the same value/type as overlay ones.

**Checked by.**
1. const_eval.c:163 and :260.
2. :332 and :352 (inline_eval_cast_arg_to_param).
3. :196, :206, :287-309 (FP tokens), :250-257.
4. indir.c: sym_is_const_object (only const objects fold), :127.
5. NOTHING (lines 532-553 take vtop->c.i unconverted; report inline-eval-local-init-not-converted.md).
6. :435-501 (cond must be constant, cond true or else bails).
7. :579-596.
8. :608-645 (error_jmp_buf, vtop, nocode_wanted, scope restored).
9. :371 (sym_push with (int)c.i; value already normalised by :352).

**Tried.**  Nothing is left with NOTHING without a report.

**Open.**  Not reviewed in depth: inline_body_has_side_effects / inline_body_has_unsafe_shadowed_ident token scans (helpers), VT_SYM pointer params at index >= 8 (sym_push without sym; only tried 9 integer params: same, a2.c), nested inline-eval via overlay. Attacked, not guarded and judged same: pointer comparison/difference of symbol args (a3.c), unsigned/narrow params (a2.c, b1.c), const table reads through pointer params (b2.c), non-const global read after a runtime write (c1.c), dead/taken if, division, shifts, casts (c1.c, c2.c).

## `inline_eval_suppress_error`

- hash: 23921cb846
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Error callback that discards the message during speculative inline evaluation (trivial).

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  c.c (`static inline` bodies with constant arguments that take `&x`, index `(&x)[0]`, use a VLA sizeof, struct / array locals; judged same): the speculative evaluation raised an error and this callback swallowed it (2 of 2 lines ran); the caller then compiled the call normally.

**Open.**  nothing

## `inline_eval_cast_arg_to_param`

- hash: cf8b066f86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Converts a plain integer-constant SValue to the integer/bool parameter type (truncate/extend c.i) and retags its type; leaves anything else untouched.

**Needs.**
1. sv is a plain integer constant (no lval, no symbol), else nothing is changed.
2. c.i holds an integer (not a float/double bit pattern) when param type is integer.
3. For VT_LLONG/VT_PTR the value is already correctly extended from the argument's own type.
4. Float/struct/other param types are converted elsewhere (retag=0).

**Checked by.**
1. const_eval.c:41 (early return).
2. NOTHING in this function: callers' saved_args are already converted by the call's argument typing (call.c gfunc_param_typed path) before the function runs.
3. NOTHING in this function: relies on the c.i convention (signed sign-extended, unsigned zero-extended) of the producer.
4. const_eval.c:62-63 (default retag=0).

**Tried.**  a.c and b.c (judged same): double/float/int/long long/unsigned constants passed to int, float, double, long long, unsigned char, _Bool, short, unsigned short, signed char, unsigned, pointer params, via always_inline and plain static callees; values -3.9, 2.5f, 4294967295u, 300, -1, 65535, 40000, 200, 512, 4294967296LL+5. All matched the hosts.

**Open.**  The float-constant (2) path was exercised only through the caller conversions, not directly (line 39/42 never ran); a pointer-to-int-typed constant with c.i wider than the type was not tried.

## `inline_arg_is_constant_like`

- hash: 8189a789a1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns true when the SValue is a plain constant (VT_CONST, not an lvalue); VT_SYM is not excluded (trivial).

**Needs.**
none beyond the types

**Checked by.**
none

**Tried.**  n/a (the caller at call.c:2976 uses it only to record an inline constant arg; a symbol-address constant passed through ptr(&g) in b.c behaved correctly)

**Open.**  nothing.
