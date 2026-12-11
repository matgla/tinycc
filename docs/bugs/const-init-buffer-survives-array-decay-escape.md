# A local array's const_init buffer stays valid after the array decays to a pointer and is written through it

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer_alloc`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`decl_initializer_alloc` gives a local array or vector of at most 256 bytes with an initializer a const_init buffer
(init/alloc.c:927-937) that vector constant folding reads (`find_sv_const_init`, op/vector.c:66) while
`const_init_valid` is set. The buffer is invalidated by `gaddrof` (value/load.c:112-135) and by an overlapping direct
store (store/vstore.c:275-297). The plain array name decays to its address without `gaddrof`: the identifier is pushed as
`VT_LOCAL` without `VT_LVAL` (expr/primary.c:2142). So `w((int*)arr, x)` or `memcpy(arr, src, 16)` lets the array be
written while the buffer stays valid, and a later vector add/multiply of `arr[0]` folds the stale initializer bytes.
`w((int*)&arr[0], x)` goes through `gaddrof` and is right.

## Reproducer
```c
#include <stdio.h>
typedef int v4 __attribute__((vector_size(16)));
__attribute__((noinline)) void w(int *p, int x){ p[1] = x; }
__attribute__((noinline)) void t(int x){
  v4 arr[1] = {{1,2,3,4}};
  w((int*)arr, x);
  v4 r = arr[0] + arr[0];
  printf("%d %d\n", r[0], r[1]);
}
__attribute__((noinline)) void u(int x){
  int a[4] = {1,2,3,4};
  w(a, x);
  v4 r = *(v4*)a + *(v4*)a;
  printf("%d %d\n", r[0], r[1]);
}
int main(void){ t(50); u(9); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2 100` / `2 18` |
| tcc -O0, -O1 | `2 4` / `2 4` |

Judge verdict `o0` (out/k.c). out/j.c shows the same with `memcpy(arr, src, sizeof arr)` then `arr[0] * arr[0]`: hosts
`81 81`, tcc -O0/-O1 `1 4`. Control: the same `t` with `w((int*)&arr[0], x)` prints `2 100` at -O0 and -O1.

## Root cause
Pass: none (front end vector constant folding).
- init/alloc.c:927-937 sets up the buffer; op/vector.c:66-78 (`find_sv_const_init`) returns it whenever
  `const_init_valid` is set.
- value/load.c:119-135: only `gaddrof` of a `VT_LOCAL|VT_LVAL` value invalidates it; expr/primary.c:2142 pushes a local
  array name as its address (no `VT_LVAL`, arrays are not lvalues), so its decay to a pointer never reaches `gaddrof`.
Missing condition: the address of a tracked array escaping through array-to-pointer decay must clear
`const_init_valid` (the `&arr[0]` control shows `gaddrof` alone suffices; the decay path is inferred from the source).

## Regression lock
none

## Likely fix
Clear `const_init_valid` for the matching local when an array identifier (`VT_LOCAL` without `VT_LVAL`, array type) is
pushed outside a subscript-and-read, or more simply whenever its address value is used other than as the base of an
immediate lvalue; the conservative form is to invalidate at the decay itself.

**Fix complexity:** S
