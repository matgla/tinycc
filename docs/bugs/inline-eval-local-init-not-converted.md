# try_inline_const_eval keeps a narrow local's initializer unconverted to the local's type

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
In a folded `static inline` body, `unsigned char c = 300; return c + x;` gives 300 (the constant was never narrowed to the type of `c`); the same for `signed char`, `short`, `_Bool`. Real execution (and every host) gives 44, -56, 4464, 1.

## Reproducer
`out/a1.c` (judge: hit).
```c
static inline int f1(int x){ unsigned char c = 300; return c + x; }
static inline int f4(int x){ _Bool b = 5; return b + x; }
/* run(k): printf("%d\n", f1(0)+k); ... f4(0)+k */
```
Expected `44 -56 4464 1 ...`; tcc -O0: correct; -O1/-O2/-Os: `300 200 70000 5`.

## Root cause
source/frontend/gen/inline/const_eval.c: try_inline_const_eval, lines 532-553. After `expr_eq()` the value is checked for VT_CONST and pushed with `sym_push(name, &type, VT_CONST, (int)vtop->c.i)` (or `sym_set_enum_val(s, vtop->c.i)`), with no `gen_cast(&type)` first. Missing condition: the initializer value is converted to the declared type of the local (as the parameters are by inline_eval_cast_arg_to_param and the return value by gen_cast at line 583).

## Likely fix
Before line 540, `gen_cast(&type)` on vtop (or call inline_eval_cast_arg_to_param on a copy of *vtop with &type) and then re-check VT_CONST.

**Fix complexity:** S
