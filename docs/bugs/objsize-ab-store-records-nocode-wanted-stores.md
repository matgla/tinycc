# `-Warray-bounds`: `objsize_ab_store` records dead/unevaluated stores (`nocode_wanted`) and emits false positives

**Status:** open · **Severity:** wrong diagnostic (false warning at `-Warray-bounds` and `-Warray-bounds=2`) · **Found:** 2026-12-16 (review of `source/frontend/gen/builtin/objsize.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`vstore` invokes `objsize_ab_store` even when `nocode_wanted` is nonzero (both `CODE_OFF_BIT` from short-circuiting like `0 && ...` and `NOEVAL_MASK` from `sizeof(...)`), and `objsize_ab_store` does not check `nocode_wanted`. Unevaluated stores in `AB_INIT` (`for (0 && (i = 0); ...)` when `i = 20`) or `AB_STEP` (`for (int i = 0; i <= 10; 0 && i++)` or `(void)sizeof(i++)`) are recorded as real initialization or step increments, producing false `-Warray-bounds` warnings at every `-O` level.

## Reproducer
`out/t03_cond_store.c` (`test_dead_init_store`) and `out/t15_step_nocode.c` (`// diag: -Warray-bounds`, judge verdict `o0`; also `out/t18_lvl2_fp.c` at `-Warray-bounds=2`, verdict `o0`):
```c
// diag: -Warray-bounds
volatile int sink;
void test_dead_init_store(void) {
  int a[10];
  int i = 20;
  for (0 && (i = 0); i <= 10; i++) {
    a[i] = i;
  }
}

void test_step_dead(void) {
  int a[10];
  for (int i = 0; i <= 10; 0 && i++) {
    a[i] = i;
    sink = a[i];
  }
}

void test_step_sizeof(void) {
  int a[10];
  for (int i = 0; i <= 10; (void)sizeof(i++)) {
    a[i] = i;
    sink = a[i];
  }
}
```
| compiler / level | output (`-Warray-bounds` / `-Warray-bounds=2`) |
|---|---|
| host (`gcc` / `clang`) | *(no warning)* |
| `armv8m-tcc` `-O0`, `-O1`, `-O2`, `-Os` | `t03:13`, `t15:6, 7, 14, 15`: `warning: array subscript 10 is above array bounds of 'int[10]'` |

## Root cause
Pass: none (front end diagnostic, `source/frontend/gen/builtin/objsize.c`, every `-O` level).
`vstore.c` lines 1745-1746 and 1826-1827 call `objsize_ab_store` unconditionally when `objsize_ab_watch` is set, and `objsize_ab_store` (line 1974) does not guard on `nocode_wanted` (nor `objsize_ab_op` at line 1943). Thus `0 && (i = 0)` records `init_val = 0` in `AB_INIT`, and `0 && i++` / `sizeof(i++)` records `step_ok = 1` in `AB_STEP`.

Missing condition: `objsize_ab_store` (and `objsize_ab_op`) must ignore operations parsed while `nocode_wanted` is nonzero.

## Regression lock
none

## Likely fix
Return early in `objsize_ab_store` (and `objsize_ab_op` / `objsize_ab_inc`) when `nocode_wanted` is nonzero.

**Fix complexity:** S
