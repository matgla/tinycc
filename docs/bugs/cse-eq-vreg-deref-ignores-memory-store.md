# `cmp_expr_fold`: two `isnan(*p)` calls separated by `*q = NaN` fold to equal (`ir_opt_pure_expr_equal_impl` skips memory stability for vreg derefs)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `ir_opt_pure_expr_equal_impl`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When `ir_opt_pure_expr_equal_impl` compares two `IROP_TAG_VREG` lvalue (deref) operands at different instruction indices (`*p` at `a_use_idx` and `*p` at `b_use_idx`), it recurses into the pointer vreg definitions without checking `ir_opt_pure_def_memory_stable(ir, a_use_idx, b_use_idx)`. In `ir_opt_pure_def_equal`'s `TCCIR_OP_FUNCCALLVAL` arm, `ir_opt_pure_def_has_memory_read` inspects only the `FUNCCALLVAL` instruction's own operands and misses memory reads on `FUNCPARAMVAL` arguments, so two calls to a pure helper such as `__isnanf(*p)` / `isnan(*p)` / `isnan((double)*p)` separated by an aliasing store fold to equal.

## Reproducer
`out/t10_isnan_deref_store.c`:

```c
#include <stdio.h>
#include <math.h>

extern int __isnanf(float x);

__attribute__((noinline)) int f_isnanf_deref(float *p, float *q)
{
  int a = __isnanf(*p);
  *q = 0.0f / 0.0f;
  int b = __isnanf(*p);
  return a == b;
}

__attribute__((noinline)) int f_isnan_deref(double *p, double *q)
{
  int a = isnan(*p);
  *q = 0.0 / 0.0;
  int b = isnan(*p);
  return a == b;
}

__attribute__((noinline)) int f_isnan_call(float *p, float *q)
{
  int a = isnan((double)*p);
  *q = 0.0f / 0.0f;
  int b = isnan((double)*p);
  return a == b;
}

int main(void)
{
  float f = 1.0f;
  double d = 1.0;
  float f2 = 1.0f;
  printf("%d\n", f_isnanf_deref(&f, &f));
  printf("%d\n", f_isnan_deref(&d, &d));
  printf("%d\n", f_isnan_call(&f2, &f2));
  return 0;
}
```

| run | output |
|---|---|
| hosts (clang ASan+UBSan, clang -O2, gcc -O2) | `0\n0\n0\n` |
| tcc -O0 | `0\n0\n0\n` |
| tcc -O1, -O2, -Os | `1\n1\n1\n` |
| tcc -O1/-O2/-Os, `TCC_DISABLE_PASS=cmp_expr_fold` | `0\n0\n0\n` |

## Root cause
Pass: `cmp_expr_fold` (`source/opt/flat/scalar/cmp_expr_fold.c:368` calls `ir_opt_pure_def_equal`).
In `f_isnanf_deref` at `-O1` before `cmp_expr_fold`:
```
0000: T0 <-- P0 [ASSIGN]
0001: PARAM0[call_0] T0***DEREF***
0002: CALL GlobalSym(1737) --> V0
0003: T1 <-- P1 [ASSIGN]
0004: T2 <-- #0 FDIV #0
0005: T1***DEREF*** <-- T2 [STORE]
0006: T3 <-- P0 [ASSIGN]
0007: PARAM0[call_1] T3***DEREF***
0008: CALL GlobalSym(1737) --> V1
0009: CMP V0,V1
0010: T4 <-- (cond=0x94)
0011: RETURNVALUE T4
```
After `cmp_expr_fold`, `0009` becomes `NOP` and `0010` becomes `T4 <-- #1 [ASSIGN]`.

In `source/opt/util/expr_equal.c`:
1. `ir_opt_pure_def_equal` (`191-195`) skips `ir_opt_pure_def_memory_stable(ir, a_def_idx, b_def_idx)` because `ir_opt_pure_def_has_memory_read` (`159-168`) checks only `FUNCCALLVAL`'s own `src1`/`src2` (callee symbol and argc), not its `FUNCPARAMVAL` operands.
2. The `TCCIR_OP_FUNCCALLVAL` arm (`287`) passes `a_arg = T0***DEREF***` (`a_use_idx = 2`) and `b_arg = T3***DEREF***` (`b_use_idx = 8`) to `ir_opt_pure_expr_equal_impl`.
3. In `ir_opt_pure_expr_equal_impl` (`423-462`), unlike the non-vreg path (`417-419`), the `IROP_TAG_VREG` path never calls `ir_opt_pure_def_memory_stable(ir, a_use_idx, b_use_idx)` when `a.is_lval` is set (and `462` recurses on `a_def_idx` and `b_def_idx` with `ASSIGN P0`, returning `1`).

Missing condition: two `IROP_TAG_VREG` lvalue (deref) operands at distinct indices `a_use_idx != b_use_idx` may compare equal only if memory is stable between `a_use_idx` and `b_use_idx` (and neither deref is volatile).

## Regression lock
none

## Likely fix
In `source/opt/util/expr_equal.c`, `ir_opt_pure_expr_equal_impl` right after `if (a.is_lval != b.is_lval) return 0;` (line 425): if `a.is_lval`, check `!irop_access_is_volatile(a) && !irop_access_is_volatile(b)` and, when `a_use_idx >= 0 && b_use_idx >= 0 && a_use_idx != b_use_idx`, require `ir_opt_pure_def_memory_stable(ir, a_use_idx, b_use_idx)` (and similarly check `irop_access_is_volatile` on the non-vreg and `ir_opt_load_temp_addr` paths). Also check `FUNCPARAMVAL` lvalue reads in `ir_opt_pure_def_has_memory_read` / `ir_opt_collect_var_read_ids` or rely on the `ir_opt_pure_expr_equal_impl` guard.

**Fix complexity:** S
