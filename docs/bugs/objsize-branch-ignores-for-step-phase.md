# `-Warray-bounds`: conditional step in `for` header (`AB_STEP`) triggers false positive warnings

**Status:** open · **Severity:** wrong diagnostic (false warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`objsize_branch()` only sets `l->branchy = 1` when `l->phase == AB_BODY`, ignoring short-circuit and ternary operators (`&&`, `||`, `?:`) during `AB_STEP`. A `for` loop with a conditional step such as `(i < 5) && i++` or `(flag && i < 5) ? i++ : 0` stops incrementing `i` at `5`, never reaching `10`, yet `objsize_ab_store` sees a single `i++` store, sets `l->step_ok = 1`, and emits a false `-Warray-bounds` warning at every `-O` level.

## Reproducer
`out/t09_step_branch.c` (`// diag: -Warray-bounds`, judge verdict `o0`; also `out/t18_lvl2_fp.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
volatile int sink;
void test_step_cond(void) {
  int a[10];
  for (int i = 0; i <= 10; (i < 5) && i++) {
    a[i] = i;
    sink = a[i];
  }
}

void test_step_ternary(int flag) {
  int a[10];
  for (int i = 0; i <= 10; (flag && i < 5) ? i++ : 0) {
    a[i] = i;
    sink = a[i];
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | *(no warning)* |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | `6, 7, 14, 15: warning: array subscript 10 is above array bounds of 'int[10]'` |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
`objsize_branch` (line 1931) checks `l->phase == AB_BODY`, so branches in `AB_STEP` never mark the loop as conditional. `objsize_ab_store` (line 2009) sees one store of `i + 1` to `i` and unconditionally sets `l->step_ok = 1`, and `objsize_for_phase` (line 1899) keeps `l->ok = 1`.

Missing condition: a loop step executed under conditional control flow (`AB_STEP` hitting `objsize_branch`, or `AB_INIT`/`AB_STEP` branching) must invalidate `l->step_ok` / `l->ok` rather than assuming unconditional increment on every iteration.

## Regression lock
none

## Likely fix
In `objsize_branch`, also handle `l->phase == AB_STEP` (for `l == ab_top`) by setting a flag (or clearing `l->ok = 0` / rejecting `step_ok`), and ensure `objsize_for_phase(AB_BODY)` clears `l->ok` if `AB_STEP` branched.

**Fix complexity:** S
