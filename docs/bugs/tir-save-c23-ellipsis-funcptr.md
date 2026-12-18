# TCC_IR_SAVE writes a C23 `(...)` function pointer as `(, ...)` and the loader rejects it

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a function pointer or pointer-to-function type has `FUNC_ELLIPSIS` with zero fixed parameters (`int (*fp)(...)`), `tir_decl_str` falls into its `else` branch and delegates to `type_to_str`. `type_to_str` unconditionally prints `", ..."` when `s->f.func_type == FUNC_ELLIPSIS` even when the parameter list `sa` is empty, producing invalid C `int (*fp)(, ...)`. The loader rejects the saved IR file at all optimization levels.

## Reproducer
`out/b_c23_ellipsis_fp.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

__attribute__((noinline)) int g(int a, ...)
{
  return a + 1;
}

static int (*fp)(...) = (int (*)(...))g;

__attribute__((noinline)) int f(int x)
{
  return fp(x);
}

int main(void)
{
  printf("%d\n", f(10));
  return 0;
}
```
Saved `f.c` line 2: `static int (*fp)(, ...) __attribute__((used)) = {0};`
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:2: error: identifier expected`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_decl_str` (lines 300-324) handles `VT_FUNC` itself only when the outermost type is `VT_FUNC && name && c.ref`; pointer-to-function types delegate to `source/frontend/gen/type/compare.c:type_to_str` (lines 211-212), which emits `", ..."` unconditionally without checking whether any parameter preceded it.
Missing condition: when formatting `FUNC_ELLIPSIS` with zero parameters (`sa == NULL`), the ellipsis must be written as `"..."` rather than `", ..."`.

## Regression lock
none

## Likely fix
In `source/frontend/gen/type/compare.c:type_to_str` (lines 201-212), track whether any parameter was emitted (or handle `VT_PTR` to `VT_FUNC` inside `tir_decl_str`) and emit `"..."` instead of `", ..."` when `sa` was initially `NULL`.

**Fix complexity:** S
