# A designator that overrides an aggregate or string in a static initializer keeps the earlier bytes

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In static storage, initializing a subobject again with a shorter list or a shorter string leaves the earlier
initializer's bytes in the section where the new one implies zeros. (The local case clears them: `decl_designator`
drops DIF_CLEAR and `init_putz` stores zeros.)

## Reproducer
`out/a.c`:

```c
#include <stdio.h>
#include <string.h>
struct S { int a, b, c; };
struct T { char s[8]; };
static struct S g[1] = { [0] = {1, 2, 3}, [0] = {4} };
static struct T t = { .s = "abcdef", .s = "x" };
int main(void)
{
  printf("%d %d %d\n", g[0].a, g[0].b, g[0].c);
  printf("%d %d %d\n", t.s[0], t.s[1], t.s[2]);
  return 0;
}
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `4 0 0` / `120 0 0` |
| tcc -O0, -O1, -O2, -Os | `4 2 3` / `120 98 99` |

Judge verdict `o0`; -O1/-O2/-Os run with `tcc_run`.

## Root cause
Pass: none (front end).
- source/frontend/gen/init/initializer.c:933-937 (`decl_designator`): on a re-initialized range it only deletes the
  relocations (`decl_design_delrels`) and drops DIF_CLEAR.
- source/frontend/gen/init/initializer.c:350-356 (`init_putz`) does nothing when `p->sec` is set ("globals are already
  set to zero"), so the clear of the struct (alloc.c:240) leaves `2, 3`.
- source/frontend/gen/init/alloc.c:154-158: the static char-array path copies only `nb` = 1 byte of `"x"`, no
  terminator and no tail, so `"bcdef"` stays.

Missing condition: when `decl_designator` re-initializes bytes already written in a section, those bytes (not only
the relocations) must be zeroed before the new value.

## Regression lock
none

## Likely fix
In `decl_designator`, where `c - corig < al` and `p->sec` (and not NOSTATIC_WANTED), memset the element range of
`p->sec->data`, keeping bit-field neighbours that share the bytes; or make `init_putz` memset the section data when
DIF_CLEAR was dropped.

**Fix complexity:** S
