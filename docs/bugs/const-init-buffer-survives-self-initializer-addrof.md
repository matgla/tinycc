# Taking `&a[0]` inside a local array's own initializer leaves its `const_init` buffer valid

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-16 (review of `source/frontend/gen/value/load.c:gaddrof`) · **Reported by:** Antigravity, 2026-12-16

## Summary
A local array of at most 256 bytes with an initializer gets a `const_init` buffer (`source/frontend/gen/init/alloc.c:927-937`) that vector constant folding reads while `const_init_valid` is set. When the address of the array's first element `&a[0]` is taken inside `a`'s own initializer expression (e.g. `{ (p = &a[0], 1), 2, 3, 4 }`), `gaddrof` sees `f->const_init_in_progress == 1` and skips clearing `f->const_init_valid`. A later write `*p = x` modifies `a[0]`, and vector folding still reads the stale initializer `{1, 2, 3, 4}`.

## Reproducer
`out/p11_const_init_self_addr.c` (judge verdict `o0`):
```c
#include <stdio.h>

typedef int v4 __attribute__((vector_size(16)));

__attribute__((noinline)) int test(int x)
{
  int *p = 0;
  int a[4] __attribute__((aligned(16))) = { (p = &a[0], 1), 2, 3, 4 };
  *p = x;
  v4 r = *(v4 *)a + *(v4 *)a;
  return r[0] + r[1] + r[2] + r[3];
}

int main(void)
{
  printf("%d\n", test(50));
  return 0;
}
```

| build | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `118` |
| tcc -O0 | `20` |
| tcc -O1, -O2 (from IR dump) | returns `#20` |

## Root cause
Pass: none (front end).
- `source/frontend/gen/value/load.c:128-129` (`gaddrof`): `if (f->const_init_in_progress) continue;` skips clearing `const_init_valid` while `decl_initializer` is running, even when user code takes `&a[0]` (`(int)s->c == off`).
- Missing condition: an address taken via `gaddrof` from a user `&` expression (even during the object's own initializer) can be used after initialization finishes and must clear `const_init_valid` (or mark it to be cleared once initialization ends).

Related open reports (different missing conditions): `const-init-buffer-survives-interior-address-escape.md` (`off != s->c`), `const-init-buffer-survives-array-decay-escape.md` (decay bypassing `gaddrof`).

## Regression lock
none

## Likely fix
Track whether a user address-of or decay escaped during `const_init_in_progress` (e.g. a flag cleared by clearing `const_init_valid` at `alloc.c:1346`, or distinguish internal initializer `gaddrof`/`vstore` calls from user address-taking).

**Fix complexity:** S
