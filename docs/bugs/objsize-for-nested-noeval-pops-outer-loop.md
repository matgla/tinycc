# `-Warray-bounds`: nested `for` inside `sizeof` (`NOEVAL_WANTED`) pops the outer `AbLoop` and silences its warnings

**Status:** open · **Severity:** wrong diagnostic (missing warning at `-Warray-bounds`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a `for` loop appears inside `sizeof(({ ... }))` (or under `#pragma GCC diagnostic ignored "-Warray-bounds"`) nested inside an outer `for` loop, `objsize_for_begin` returns early without pushing an `AbLoop`, while `objsize_ab_watch` remains non-zero from the outer loop. `block.c` therefore still calls `objsize_for_phase` and `objsize_for_end` on the outer `AbLoop`, freeing `ab_top` prematurely and missing out-of-bounds warnings in the outer loop body after the `sizeof`.

## Reproducer
`out/t13_nested_sizeof_miss.c` (`// diag: -Warray-bounds`, judge verdict `o0`):
```c
// diag: -Warray-bounds
void test_nested_sizeof_miss(void) {
  int a[10];
  for (int i = 0; i <= 10; i++) {
    (void)sizeof(({ for (int j = 0; j < 2; j++) ; 0; }));
    a[i] = i; // expect-warning: above array bounds
  }
}
```
| compiler / level | output (`-Warray-bounds`) |
|---|---|
| host (`gcc` / `clang`) | `6: warning: above array bounds` |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | *(no warning)* |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c` and `source/frontend/gen/stmt/block.c`, every `-O` level).
`objsize_for_begin` (line 1842) skips allocation when `!tcc_warn_wanted(warn_array_bounds) || NOEVAL_WANTED || pp_expr`, leaving `objsize_ab_watch > 0` and `ab_top` pointing to the outer loop. The inner `for` in `block.c` (lines 1103-1146) sees `objsize_ab_watch != 0` and calls `objsize_for_phase` and `objsize_for_end` (lines 1907-1924), mutating and freeing the outer `AbLoop`.

Missing condition: each `objsize_for_begin` must pair 1-to-1 with `objsize_for_phase` and `objsize_for_end` for that `for` statement (e.g., returning a handle or pushing a dummy/inactive `AbLoop`, or only calling `objsize_for_phase`/`objsize_for_end` when `objsize_for_begin` pushed a loop).

## Regression lock
none

## Likely fix
Have `objsize_for_begin` return an `int` (whether a loop was pushed) stored in a local in `block.c` to guard `objsize_for_phase` and `objsize_for_end` for that `for` statement (or push an inactive `AbLoop` node).

**Fix complexity:** S
