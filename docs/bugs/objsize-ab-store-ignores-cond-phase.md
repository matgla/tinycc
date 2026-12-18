# `-Warray-bounds`: `objsize_ab_store` ignores loop-counter writes in `AB_COND` and emits false positives

**Status:** open · **Severity:** wrong diagnostic (false warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`objsize_ab_store` only inspects stores in `AB_INIT`, `AB_STEP`, and `AB_BODY`, completely ignoring stores during `AB_COND`. When a `for` loop condition writes to the loop counter before comparing it (e.g., `for (int i = 0; (i = 20, i <= 10); i++)`), `objsize_ab_store` keeps the stale `AB_INIT` constant `0` and `objsize_for_phase` marks the loop as reaching `10`, emitting a false `-Warray-bounds` warning on a 0-trip loop at every `-O` level.

## Reproducer
`out/t03_cond_store.c` (`test_cond_store`, `// diag: -Warray-bounds`, judge verdict `o0`; also `out/t16_warray_bounds_2.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
void test_cond_store(void) {
  int a[10];
  for (int i = 0; (i = 20, i <= 10); i++) {
    a[i] = i;
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | *(no warning)* |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | `5: warning: array subscript 10 is above array bounds of 'int[10]'` |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
`objsize_ab_store` (lines 1980-2013) handles `AB_INIT`, `AB_STEP`, and `AB_BODY`, doing nothing when `l->phase == AB_COND`. Consequently, `i = 20` inside `(i = 20, i <= 10)` does not invalidate the recorded initial value `0` or mark the loop variable as modified outside `AB_STEP`, and `objsize_for_phase` (line 1897) sets `l->ok = 1`.

Missing condition: any store to the loop variable (or any store during `AB_COND` before `AB_STEP` selects `l->ivr`) must invalidate the `AB_INIT` bound / mark `l->nstores++` so `objsize_for_end` does not emit warnings assuming `c0`..`l->max`.

## Regression lock
none

## Likely fix
Track stores during `AB_COND` in `objsize_ab_store` (e.g., clear `l->init_const[n]` for `dst->vr` when `l->phase == AB_COND`, or set a `cond_stores` / `l->nstores++` flag checked in `objsize_for_phase`/`objsize_for_end`).

**Fix complexity:** S
