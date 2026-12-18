# `vt_step_store` skips `addrtaken` invalidation on a store through an untracked `TEMP` pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (function review) · **Reported by:** Antigravity, 2026-12-16
**Fix complexity:** S

## Summary
When `vt_step_store` processes a `STORE` whose destination is `*T_ptr` (`addr_vr` is a `TCCIR_VREG_TYPE_TEMP` not present in `lea_map`), it enters the `TEMP` branch, sees `lea_map[tmp_pos].gen != c->vt_lea_gen`, and exits without running the `else { vt_invalidate_addrtaken_consts(c); }` branch. Any address-taken variable currently tracked as a constant in `addrtaken_list` keeps its stale constant value across the store.

## Reproducer
Program: `out/t09_vt_store3.c`.

```c
#include <stdio.h>

__attribute__((noinline)) int *hide_ptr(int *p) { return p; }

__attribute__((noinline)) int test_unknown_temp_store(void)
{
  int x = 0;
  int *p = hide_ptr(&x);
  *(volatile int *)&x = 10;
  *p = 20;
  return x;
}

__attribute__((noinline)) int test_lea_kills_null_const(void)
{
  int y = 7;
  int *p = 0;
  int **pp = &p;
  *pp = &y;
  return p == 0 ? 100 : *p;
}

int main(void)
{
  printf("%d %d\n",
         test_unknown_temp_store(),
         test_lea_kills_null_const());
  return 0;
}
```

- Hosts (`clang` ASan/UBSan, `clang -O2`, `gcc -O2`) and `tcc -O0`: `20 7`
- `tcc -O1`, `-O2`, `-Os`: `10 7` (`irexec` blames `value_tracking`)

IR of `test_unknown_temp_store` before and after `value_tracking`:
```
0004: T1 <-- &V0                      0004: T1 <-- &V0
0005: T1***DEREF*** <-- #10 [STORE]   0005: T1***DEREF*** <-- #10 [STORE]
0006: T2 <-- V1 [ASSIGN]              0006: T2 <-- V1 [ASSIGN]
0007: T2***DEREF*** <-- #20 [STORE]   0007: T2***DEREF*** <-- #20 [STORE]
0008: T3 <-- V0 [LOAD]                0008: T3 <-- #10 [ASSIGN]
0009: RETURNVALUE T3                  0009: RETURNVALUE #10
```

## Root cause
Pass: `value_tracking`.
In `source/opt/flat/scalar/value_tracking.c`: `vt_step_store` (lines 1270–1349) uses an `if / else if / else` chain:
- Lines 1271–1298 handle `TCCIR_VREG_TYPE_TEMP` destinations, updating `var_pos` only when `tmp_pos <= c->max_tmp && c->lea_map[tmp_pos].gen == c->vt_lea_gen`.
- Lines 1346–1349 (`else`) call `vt_invalidate_addrtaken_consts(c)`.
When `dest` is `*T2` (`TCCIR_VREG_TYPE_TEMP`) and `T2` is not in `lea_map` (`0006: T2 <-- V1 [ASSIGN]`), the first `if` is taken, its inner `if` is false, and neither `else if` nor `else` executes, so `V0` (tracked as `10` in `addrtaken_list` from `0005`) is never invalidated.

Missing condition: a store through an indirect `TEMP` pointer not known to point to a single `lea_map` variable must invalidate all tracked address-taken constants (`vt_invalidate_addrtaken_consts(c)`).

## Regression lock
None.

## Likely fix
In `vt_step_store`, call `vt_invalidate_addrtaken_consts(c)` whenever the `TCCIR_VREG_TYPE_TEMP` branch does not resolve `tmp_pos` to a valid `lea_map` entry (i.e. in an `else` inside lines 1271–1298).
