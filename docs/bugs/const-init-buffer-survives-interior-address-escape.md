# Taking the address of an interior element of a const-init local array leaves its const_init buffer valid

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gaddrof`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A local array of at most 256 bytes with an initializer gets a const_init buffer that vector constant folding reads
(`find_sv_const_init`, op/vector.c:66) while `const_init_valid` is set. `gaddrof` invalidates the buffer only when the
address taken is the array's first byte (`s->c == off`). `&a[1]` has offset `s->c + 4`, so the buffer stays valid, the
callee writes `a[1]` through the pointer, and a later vector add of the whole array folds the stale initializer.
`&a[0]` (offset equal to `s->c`) is right.

## Reproducer
```c
#include <stdio.h>
typedef int v4 __attribute__((vector_size(16)));
__attribute__((noinline)) void w(int *p, int x) { *p = x; }
__attribute__((noinline)) void t(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[1], x);
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("%d %d\n", r[0], r[1]);
}
int main(void) { t(50); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `2 100` |
| tcc -O0, -O1, -O2, -Os | `2 4` |

Judge verdict `o0` (also the pack's out/a.c and out/e.c). Control in out/e.c: the same function with `w(&a[0], x)`
prints the right value (`100`).

## Root cause
Pass: none (front end vector constant folding).
- source/frontend/gen/value/load.c:119-135 (`gaddrof`): the loop over `local_stack` clears `const_init_valid` only
  for a sym with `(int)s->c == off` (line 130).
- store/vstore.c:293-294 already uses the correct range test for direct stores
  (`dst_off + dst_size > base && dst_off < base + f->const_init_size`).
Missing condition: an address taken anywhere inside `[s->c, s->c + const_init_size)` must invalidate the buffer.

Related but a different missing condition: docs/bugs/const-init-buffer-survives-array-decay-escape.md (the array
name decays without reaching `gaddrof` at all).

## Regression lock
none

## Likely fix
In `gaddrof`, test `off >= (int)s->c && off < (int)s->c + f->const_init_size` and do not `break` after the first
match (overlapping tracked syms must all be cleared), as vstore.c:294 does.

**Fix complexity:** S
