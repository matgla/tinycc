# `-Wnull-dereference` (`tcc_ir_null_deref_check`): `NULL + offset` (`p->b`, `p[1]`) silently disappears at `-O1`+

**Status:** open · **Severity:** correctness (missing diagnostic: level-dependent) · **Found:** 2026-12-16 (review of `tcc_ir_null_deref_check`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Dereferencing a struct member or positive array element through a `NULL` pointer (`struct S *p = NULL; return p->b;` or `int *p = NULL; return p[1];`) is reported as `-Wnull-dereference` at `-O0`. At `-O1`, `-O2`, and `-Os`, constant propagation folds `0 + 4` into `T0 <-- #4 [ASSIGN]; T1 <-- T0***DEREF*** [LOAD]`, and `nd_null` / `tcc_ir_null_deref_check` only recognizes literal `0` (`addr == 0`), so both warnings vanish.

## Reproducer
`out/l6a_null_deref.c` (judge verdict `hit`):
```c
// diag: -Wnull-dereference
#include <stddef.h>

struct S { int a; int b; };

__attribute__((noinline)) int f_null_const(void)
{
  return *(volatile int *)0; // expect-warning: null pointer is dereferenced
}

__attribute__((noinline)) int f_mmio_ok(void)
{
  volatile int *r = (volatile int *)0x40;
  return r[1];
}

__attribute__((noinline)) int f_null_member(void)
{
  struct S *p = NULL;
  return p->b; // expect-warning: null pointer is dereferenced
}

__attribute__((noinline)) int f_null_var(void)
{
  int *p = NULL;
  return p[1]; // expect-warning: null pointer is dereferenced
}

int main(void)
{
  return 0;
}
```
`armv8m-tcc -ccompat -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Wnull-dereference -c`:

| compiler / level | line 8 (`*0`) | line 14 (`0x40[1]`) | line 20 (`p->b`) | line 26 (`p[1]`) |
|---|---|---|---|---|
| tcc -O0 | warning | nothing | warning | warning |
| tcc -O1, -O2, -Os | warning | nothing | nothing | nothing |

## Root cause
Pass: `cprop` / constant folding collapses `0 + 4` to immediate `4` before `tcc_ir_null_deref_check` runs at `source/backend/generators/function.c:1370`.
- `source/ir/lifetime.c:tcc_ir_null_deref_check` (line 14934-14935) and `nd_null` (lines 14848-14852): immediate operands are only treated as null-based when `irop_get_imm64_ex(ir, op) == 0` (to avoid false positives on MMIO literals like `(volatile int *)0x40`). Once optimization folds `0 + 4` into `#4`, `nd_null` returns 0 and the provenance from `NULL` is lost.

Missing condition: a pointer dereference derived from `NULL + offset` (`< 4096`) must either be checked before constant folding erases the `0 + offset` origin, or constant folding / IR must preserve null-derived provenance separately from MMIO integer-to-pointer casts.

## Regression lock
none

## Likely fix
Run the null-offset tracking (or record a flag/bit on `0 + offset` ops) before `cprop` folds `0 + off` to `#off`, or mark literal MMIO casts `(T *)CONST` in the frontend so `tcc_ir_null_deref_check` can safely warn on any non-MMIO immediate `< 4096`.

**Fix complexity:** M
