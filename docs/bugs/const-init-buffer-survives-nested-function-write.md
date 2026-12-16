# A nested function's write to a const-init local leaves its const_init buffer valid

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `decl_initializer_alloc`) · **Reported by:** claude-sonnet-5-5

## Summary
`decl_initializer_alloc` records the initializer bytes of a local array or vector (at most 256 bytes) for vector
constant folding. A GNU nested function that writes the variable does not clear the buffer, so a later fold in the
parent reads the initializer values.

## Reproducer
`out/nestvec3.c` (clang has no nested functions; gcc's output is stated):
```c
// expect: 40 30 20 10
#include <stdio.h>
typedef int v4 __attribute__((vector_size(16)));
__attribute__((noinline)) void f(v4 v, int k)
{
  v4 m = {0, 1, 2, 3};
  auto void set(void);
  void set(void) { m[0] = k; m[1] = k - 1; m[2] = k - 2; m[3] = k - 3; }
  set();
  v4 r = __builtin_shuffle(v, m);
  printf("%d %d %d %d\n", r[0], r[1], r[2], r[3]);
}
int main(void) { v4 v = {10, 20, 30, 40}; f(v, 3); return 0; }
```

| | output |
|---|---|
| expected | `40 30 20 10` |
| tcc -O0, -O1 | `10 20 30 40` |
| tcc -O2, -Os | `40 30 20 10` (why these levels are right was not examined) |

Judge verdict `o0`. The same with an array (`out/nestadd.c`: `int a[4] = {1,2,3,4}`, the nested function stores
`a[0] = 100`, then `*(v4 *)a + *(v4 *)a`): expected `200 4`, tcc -O0 `2 4` (-O1, -O2, -Os print `200 4`). Control without the initializer
(`out/nestctl.c`, elements assigned one by one) is `same`.

## Root cause
Pass: none (front end vector constant folding).
- source/frontend/gen/init/alloc.c:927-937: the buffer is created for any such local.
- source/frontend/gen/store/vstore.c:275-297 and value/load.c:119-135 (`gaddrof`) clear it only for writes and
  addresses seen as `VT_LOCAL` of the function being parsed. The nested function reaches the variable through the static
  chain and its body is compiled apart, so neither runs for the parent's buffer (inference from the source; no
  disabling run or dump).

Missing condition: a variable that a nested function captures and may write must have no valid const_init buffer in the
parent.

Related, other missing conditions: const-init-buffer-survives-array-decay-escape.md,
const-init-buffer-survives-interior-address-escape.md.

## Regression lock
none

## Likely fix
When a nested function's body captures a parent local, clear `const_init_valid` for it (or never set it for a captured
variable).

**Fix complexity:** S
