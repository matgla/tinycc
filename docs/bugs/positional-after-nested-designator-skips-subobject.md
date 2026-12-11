# A positional initializer after a nested designator goes to the next outer element

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `decl_initializer`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After a designator of more than one step (`[0][1] = 5`, `.a[0] = 1`), C11 6.7.9p17-18 continues the next positional
initializer with the subobject after the designated one, inside the same subaggregate. tcc continues with the next
element of the outermost list.

## Reproducer
`out/f.c`:

```c
#include <stdio.h>
int g[2][3] = { [0][1] = 5, 6 };
struct S { int a[3]; int z; };
struct S s = { .a[0] = 1, 2 };
int main(void)
{
  printf("%d %d\n", g[0][2], g[1][0]);
  printf("%d %d\n", s.a[1], s.z);
  return 0;
}
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `6 0` / `2 0` |
| tcc -O0, -O1, -O2, -Os | `0 6` / `0 2` |

Judge verdict `o0`; -O1/-O2/-Os run with `tcc_run`.

## Root cause
Pass: none (front end).
source/frontend/gen/init/initializer.c:840-880 (`decl_designator`): the designator loop stores only the first step
into `*cur_field` (index at line 858, field at 874) and sets `cur_field = NULL` after it (line 880), so the inner steps
leave no position behind. The list loop in source/frontend/gen/init/alloc.c:249-274 then advances `f` / the index at
the outer level.

Missing condition: the current-object position must keep the whole designator path; the remaining members of each
inner subobject on the path are initialized before the outer list moves on.

## Regression lock
none

## Likely fix
After a multi-step designator, continue the positional elements inside the innermost designated aggregate (recursing
like brace elision does) before returning to the outer list.

**Fix complexity:** M
